/* SPDX-License-Identifier: GPL-3.0-only */

#include "code.h"

#include <Security/SecBase.h>
#include <Security/cssmapple.h>
#include <Security/SecCodePriv.h>
#include <Security/SecStaticCode.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <mach-o/arch.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void print_detail(const char* label, CFTypeRef value) {
	char text[PATH_MAX];
	if (CFGetTypeID(value) == CFArrayGetTypeID()) {
		for (CFIndex i = 0; i < CFArrayGetCount(value); ++i)
			print_detail(label, CFArrayGetValueAtIndex(value, i));
	} else if (CFGetTypeID(value) == CFURLGetTypeID()) {
		if (CFURLGetFileSystemRepresentation(value, true, (UInt8*)text, sizeof(text)))
			fprintf(stderr, "%s: %s\n", label, text);
	} else if (CFGetTypeID(value) == CFStringGetTypeID()) {
		if (CFStringGetCString(value, text, sizeof(text), kCFStringEncodingUTF8))
			fprintf(stderr, "%s: %s\n", label, text);
	}
}

void report_status(const char* subject, OSStatus status, CFErrorRef error) {
	const struct { CFStringRef key; const char* label; } details[] = {
		{ kSecCFErrorResourceAdded, "file added" },
		{ kSecCFErrorResourceAltered, "file modified" },
		{ kSecCFErrorResourceMissing, "file missing" },
		{ kSecCFErrorResourceSideband, "Disallowed xattr found on" },
		{ kSecCFErrorPath, "In subcomponent" },
		{ kSecCFErrorArchitecture, "In architecture" },
	};

	if (status > errSecErrnoBase && status <= errSecErrnoLimit) {
		fprintf(stderr, "%s: %s\n", subject, strerror(status - errSecErrnoBase));
	} else {
		char message[256];
		CFStringRef description = SecCopyErrorMessageString(status, NULL);
		if (!description || !CFStringGetCString(description, message, sizeof(message), kCFStringEncodingUTF8))
			snprintf(message, sizeof(message), "OSStatus %d", (int)status);
		if (description)
			CFRelease(description);
		fprintf(stderr, "%s: %s\n", subject, message);
	}
	CFDictionaryRef info = error ? CFErrorCopyUserInfo(error) : NULL;
	for (size_t i = 0; info && i < sizeof(details) / sizeof(*details); ++i) {
		CFTypeRef value = CFDictionaryGetValue(info, details[i].key);
		if (value)
			print_detail(details[i].label, value);
	}
	if (info)
		CFRelease(info);
}

CFDataRef read_file(const char* path) {
	CFMutableDataRef data = CFDataCreateMutable(NULL, 0);
	uint8_t buffer[16384];
	int fd = strcmp(path, "-") == 0 ? dup(STDIN_FILENO) : open(path, O_RDONLY);
	ssize_t length = -1;
	if (fd >= 0) {
		while ((length = read(fd, buffer, sizeof(buffer))) > 0 || (length < 0 && errno == EINTR)) {
			if (length > 0)
				CFDataAppendBytes(data, buffer, length);
		}
		int saved = errno;
		close(fd);
		errno = saved;
	}
	if (length < 0) {
		fprintf(stderr, "%s: %s\n", path, strerror(errno));
		CFRelease(data);
		return NULL;
	}
	return data;
}

static CFStringRef bundle_version;

void set_bundle_version(const char* version) {
	bundle_version = CFStringCreateWithCString(NULL, version, kCFStringEncodingUTF8);
}

OSStatus open_code(const char* path, const char* architecture, SecStaticCodeRef* code) {
	CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const uint8_t*)path, (CFIndex)strlen(path), false);
	CFMutableDictionaryRef attributes = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	OSStatus status = errSecParam;
	struct stat st;
	if (!url)
		goto done;
	if (stat(path, &st) != 0) {
		status = errSecErrnoBase + errno;
		goto done;
	}
	if (architecture) {
		const NXArchInfo* arch = NXGetArchInfoFromName(architecture);
		char* end;
		int type = arch ? arch->cputype : (int)strtol(architecture, &end, 10);
		if (!arch && (!*architecture || *end)) {
			status = errSecCSInvalidAttributeValues;
			goto done;
		}
		CFNumberRef number = CFNumberCreate(NULL, kCFNumberIntType, &type);
		CFDictionarySetValue(attributes, kSecCodeAttributeArchitecture, number);
		CFRelease(number);
		if (arch) {
			CFNumberRef subtype = CFNumberCreate(NULL, kCFNumberIntType, &arch->cpusubtype);
			CFDictionarySetValue(attributes, kSecCodeAttributeSubarchitecture, subtype);
			CFRelease(subtype);
		}
	}
	if (bundle_version)
		CFDictionarySetValue(attributes, kSecCodeAttributeBundleVersion, bundle_version);
	status = SecStaticCodeCreateWithPathAndAttributes(url, kSecCSDefaultFlags, attributes, code);

done:
	if (url)
		CFRelease(url);
	CFRelease(attributes);
	return status;
}

static CFDictionaryRef copy_information(SecStaticCodeRef code) {
	CFDictionaryRef info = NULL;
	return SecCodeCopySigningInformation(code, kSecCSInternalInformation | kSecCSSkipResourceDirectory, &info) == errSecSuccess ? info : NULL;
}

bool code_is_signed(SecStaticCodeRef code, uint32_t* flags) {
	CFDictionaryRef info = copy_information(code);
	CFNumberRef number = info ? CFDictionaryGetValue(info, kSecCodeInfoFlags) : NULL;
	bool result = number && CFNumberGetValue(number, kCFNumberSInt32Type, flags);
	if (info)
		CFRelease(info);
	return result;
}

bool code_is_within(SecStaticCodeRef code, const char* root) {
	char executable[PATH_MAX], resolved[PATH_MAX];
	struct stat st;
	if (stat(root, &st) != 0 || !S_ISDIR(st.st_mode))
		return true;
	CFDictionaryRef info = copy_information(code);
	CFURLRef url = info ? CFDictionaryGetValue(info, kSecCodeInfoMainExecutable) : NULL;
	size_t length = strlen(root);
	bool within = !url || !CFURLGetFileSystemRepresentation(url, true, (UInt8*)executable, sizeof(executable)) || !realpath(executable, resolved) ||
		(strncmp(resolved, root, length) == 0 && resolved[length] == '/');
	if (info)
		CFRelease(info);
	return within;
}

static uint32_t big_endian(const uint8_t* bytes) {
	return (uint32_t)bytes[0] << 24 | (uint32_t)bytes[1] << 16 | (uint32_t)bytes[2] << 8 | bytes[3];
}

bool code_has_constraints(SecStaticCodeRef code) {
	/*
	 * cs_blobs.h of XNU: the hashes of the special slots are before hashOffset, slot 1 last; 8 to 11 are the launch
	 * constraints of the code, its parent and its responsible process, and the library constraint
	 */
	enum { HASH_OFFSET = 16, SPECIAL_SLOTS = 24, HASH_SIZE = 36, FIRST_CONSTRAINT = 8, LAST_CONSTRAINT = 11 };
	CFDictionaryRef info = copy_information(code);
	CFDataRef data = info ? CFDictionaryGetValue(info, kSecCodeInfoCodeDirectory) : NULL;
	bool found = false;
	if (data && CFDataGetLength(data) > HASH_SIZE) {
		const uint8_t* directory = CFDataGetBytePtr(data);
		size_t length = (size_t)CFDataGetLength(data), hash_size = directory[HASH_SIZE];
		size_t hashes = big_endian(directory + HASH_OFFSET), slots = big_endian(directory + SPECIAL_SLOTS);
		for (size_t slot = FIRST_CONSTRAINT; slot <= LAST_CONSTRAINT && slot <= slots; ++slot) {
			if (hashes > length || slot * hash_size > hashes)
				break;
			for (size_t i = 0; i < hash_size; ++i)
				found |= directory[hashes - slot * hash_size + i] != 0;
		}
	}
	if (info)
		CFRelease(info);
	return found;
}
