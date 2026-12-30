/* SPDX-License-Identifier: GPL-3.0-only */

#include "display.h"

#include <CoreFoundation/CoreFoundation.h>
#include <Security/CSCommonPriv.h>
#include <Security/SecCertificate.h>
#include <Security/SecCode.h>
#include <Security/SecCodePriv.h>
#include <Security/SecRequirement.h>
#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "certificate.h"
#include "code.h"

/*
 * The process that @p argument stands for, or 0 if it is a path. What begins with a decimal digit, or with a '+' and a digit, is always a process,
 * also if there is a file with that name; only 0 is not. Text after the number and numbers that are too large give a process that does not exist.
 */
pid_t process_argument(const char* argument) {
	const char* digits = argument + (*argument == '+');
	char* end;
	if (!isdigit((unsigned char)*digits))
		return 0;
	long number = strtol(digits, &end, 10);
	return number && (*end || number > INT_MAX) ? INT_MAX : (pid_t)number;
}

static bool c_string(CFStringRef string, char* buffer, size_t size) {
	return string && CFStringGetCString(string, buffer, (CFIndex)size, kCFStringEncodingUTF8);
}

static int64_t number_value(CFDictionaryRef dictionary, CFStringRef key, int64_t missing) {
	CFNumberRef number = dictionary ? CFDictionaryGetValue(dictionary, key) : NULL;
	int64_t value;
	return number && CFNumberGetValue(number, kCFNumberSInt64Type, &value) ? value : missing;
}

static void print_string(const char* label, CFStringRef string) {
	char text[1024];
	if (c_string(string, text, sizeof(text)))
		fprintf(stderr, "%s=%s\n", label, text);
}

static void print_date(const char* label, CFDateRef date) {
	if (!date)
		return;
	CFLocaleRef locale = CFLocaleCopyCurrent();
	CFDateFormatterRef formatter = CFDateFormatterCreate(NULL, locale, kCFDateFormatterMediumStyle, kCFDateFormatterMediumStyle);
	CFStringRef text = CFDateFormatterCreateStringWithDate(NULL, formatter, date);
	print_string(label, text);
	CFRelease(text);
	CFRelease(formatter);
	CFRelease(locale);
}

static void print_hash(const char* label, CFDataRef hash) {
	fprintf(stderr, "%s=", label);
	for (CFIndex i = 0; hash && i < CFDataGetLength(hash); ++i)
		fprintf(stderr, "%02x", CFDataGetBytePtr(hash)[i]);
	fputc('\n', stderr);
}

static const char* digest_name(int64_t type) {
	switch (type) {
		case kSecCodeSignatureHashSHA1: return "sha1";
		case kSecCodeSignatureHashSHA256: return "sha256";
		case kSecCodeSignatureHashSHA256Truncated: return "sha256t";
		case kSecCodeSignatureHashSHA384: return "sha384";
		case kSecCodeSignatureHashSHA512: return "sha512";
		default: return "unknown";
	}
}

static void print_flags(uint32_t flags) {
	fprintf(stderr, " flags=0x%x(", flags);
	bool first = true;
	for (const SecCodeDirectoryFlagTable* flag = kSecCodeDirectoryFlagTable; flag->name; ++flag) {
		if (flags & flag->value) {
			fprintf(stderr, "%s%s", first ? "" : ",", flag->name);
			first = false;
		}
	}
	fprintf(stderr, "%s)", first ? "none" : "");
}

static void print_version(const char* label, uint32_t version) {
	fprintf(stderr, "%s=%u.%u.%u\n", label, version >> 16, (version >> 8) & 0xff, version & 0xff);
}

/* a number in network order at an offset of the CodeDirectory; the fields are those of cs_blobs.h in XNU */
static uint64_t field(CFDataRef directory, size_t offset, size_t size) {
	uint64_t value = 0;
	for (size_t i = 0; i < size && offset + i < (size_t)CFDataGetLength(directory); ++i)
		value = value << 8 | CFDataGetBytePtr(directory)[offset + i];
	return value;
}

static void print_code_directory(CFDictionaryRef info, int verbosity) {
	CFDataRef directory = CFDictionaryGetValue(info, kSecCodeInfoCodeDirectory);
	char source[128];
	if (!directory || CFDataGetLength(directory) < 44)
		return;
	uint32_t version = (uint32_t)field(directory, 8, 4);
	fprintf(stderr, "CodeDirectory v=%x size=%ld", version, CFDataGetLength(directory));
	print_flags((uint32_t)number_value(info, kSecCodeInfoFlags, 0));
	fprintf(stderr, " hashes=%u+%u location=%s\n", (unsigned)field(directory, 28, 4), (unsigned)field(directory, 24, 4),
		c_string(CFDictionaryGetValue(info, kSecCodeInfoSource), source, sizeof(source)) ? source : "unknown");
	int64_t platform = number_value(info, kSecCodeInfoPlatformIdentifier, 0);
	if (platform)
		fprintf(stderr, "Platform identifier=%lld\n", platform);

	CFDictionaryRef image = CFDictionaryGetValue(info, kSecCodeInfoDiskRepInfo);
	if (verbosity > 3 && image && CFDictionaryContainsKey(image, kSecCodeInfoDiskRepVersionPlatform)) {
		fprintf(stderr, "VersionPlatform=%lld\n", number_value(image, kSecCodeInfoDiskRepVersionPlatform, 0));
		fprintf(stderr, "VersionMin=%lld\n", number_value(image, kSecCodeInfoDiskRepVersionMin, 0));
		fprintf(stderr, "VersionSDK=%lld\n", number_value(image, kSecCodeInfoDiskRepVersionSDK, 0));
	}
	if (verbosity > 2) {
		CFArrayRef digests = CFDictionaryGetValue(info, kSecCodeInfoDigestAlgorithms);
		CFDictionaryRef full = CFDictionaryGetValue(info, kSecCodeInfoCdHashesFull);
		fprintf(stderr, "Hash type=%s size=%u\n", digest_name(number_value(info, kSecCodeInfoDigestAlgorithm, 0)), (unsigned)field(directory, 36, 1));
		for (CFIndex i = 0; digests && full && i < CFArrayGetCount(digests); ++i) {
			CFNumberRef type = CFArrayGetValueAtIndex(digests, i);
			CFDataRef hash = CFDictionaryGetValue(full, type);
			int64_t value = 0;
			char label[64];
			if (!hash)
				continue;
			CFNumberGetValue(type, kCFNumberSInt64Type, &value);
			CFDataRef truncated = CFDataCreate(NULL, CFDataGetBytePtr(hash), CFDataGetLength(hash) < 20 ? CFDataGetLength(hash) : 20);
			snprintf(label, sizeof(label), "CandidateCDHash %s", digest_name(value));
			print_hash(label, truncated);
			CFRelease(truncated);
			snprintf(label, sizeof(label), "CandidateCDHashFull %s", digest_name(value));
			print_hash(label, hash);
		}
		fprintf(stderr, "Hash choices=");
		for (CFIndex i = 0; digests && i < CFArrayGetCount(digests); ++i) {
			int64_t value = 0;
			CFNumberGetValue(CFArrayGetValueAtIndex(digests, i), kCFNumberSInt64Type, &value);
			fprintf(stderr, "%s%s", i ? "," : "", digest_name(value));
		}
		fputc('\n', stderr);
		CFDataRef digest = CFDictionaryGetValue(info, kSecCodeInfoCMSDigest);
		if (digest) {
			print_hash("CMSDigest", digest);
			fprintf(stderr, "CMSDigestType=%lld\n", number_value(info, kSecCodeInfoCMSDigestHashType, 0));
		}
	}
	if (verbosity > 3 && version >= 0x20400) {
		fprintf(stderr, "Executable Segment base=%llu\nExecutable Segment limit=%llu\nExecutable Segment flags=0x%llx\n",
			field(directory, 64, 8), field(directory, 72, 8), field(directory, 80, 8));
	}
	if (verbosity > 3) {
		unsigned page = (unsigned)field(directory, 39, 1);
		if (page)
			fprintf(stderr, "Page size=%u\n", 1u << page);
		else
			fprintf(stderr, "Page size=none\n");
	}
	if (verbosity > 2)
		print_hash("CDHash", CFDictionaryGetValue(info, kSecCodeInfoUnique));
}

static void print_resources(CFDictionaryRef resources) {
	if (!resources) {
		fprintf(stderr, "Sealed Resources=none\n");
		return;
	}
	int version = CFDictionaryContainsKey(resources, CFSTR("files2")) ? 2 : 1;
	CFDictionaryRef rules = CFDictionaryGetValue(resources, version == 2 ? CFSTR("rules2") : CFSTR("rules"));
	CFDictionaryRef files = CFDictionaryGetValue(resources, version == 2 ? CFSTR("files2") : CFSTR("files"));
	fprintf(stderr, "Sealed Resources version=%d rules=%ld files=%ld\n", version, rules ? CFDictionaryGetCount(rules) : 0, files ? CFDictionaryGetCount(files) : 0);
}

static void print_signature(CFDictionaryRef info, int verbosity) {
	CFDataRef cms = CFDictionaryGetValue(info, kSecCodeInfoCMS);
	char text[1024];

	print_string("Identifier", CFDictionaryGetValue(info, kSecCodeInfoIdentifier));
	print_string("Format", CFDictionaryGetValue(info, kSecCodeInfoFormat));
	print_code_directory(info, verbosity);
	if (number_value(info, kSecCodeInfoFlags, 0) & kSecCodeSignatureAdhoc)
		fprintf(stderr, "Signature=adhoc\n");
	else
		fprintf(stderr, "Signature size=%ld\n", cms ? CFDataGetLength(cms) : 0);
	CFArrayRef chain = verbosity > 1 ? CFDictionaryGetValue(info, kSecCodeInfoCertificates) : NULL;
	for (CFIndex i = 0; chain && i < CFArrayGetCount(chain); ++i) {
		CFStringRef name = NULL;
		if (SecCertificateCopyCommonName((SecCertificateRef)CFArrayGetValueAtIndex(chain, i), &name) == errSecSuccess && name) {
			print_string("Authority", name);
			CFRelease(name);
		} else {
			fprintf(stderr, "Authority=(unavailable)\n");
		}
	}
	print_date("Timestamp", CFDictionaryGetValue(info, kSecCodeInfoTimestamp));
	if (!CFDictionaryContainsKey(info, kSecCodeInfoTimestamp))
		print_date("Signed Time", CFDictionaryGetValue(info, kSecCodeInfoTime));
	CFDictionaryRef plist = CFDictionaryGetValue(info, kSecCodeInfoPList);
	if (plist)
		fprintf(stderr, "Info.plist entries=%ld\n", CFDictionaryGetCount(plist));
	else
		fprintf(stderr, "Info.plist=not bound\n");
	fprintf(stderr, "TeamIdentifier=%s\n", c_string(CFDictionaryGetValue(info, kSecCodeInfoTeamIdentifier), text, sizeof(text)) ? text : "not set");
	int64_t runtime = number_value(info, kSecCodeInfoRuntimeVersion, 0);
	if (runtime)
		print_version("Runtime Version", (uint32_t)runtime);
	print_resources(CFDictionaryGetValue(info, kSecCodeInfoResourceDirectory));
	CFDataRef requirements = CFDictionaryGetValue(info, kSecCodeInfoRequirementData);
	if (requirements && CFDataGetLength(requirements) >= 12)
		fprintf(stderr, "Internal requirements count=%u size=%ld\n", (unsigned)field(requirements, 8, 4), CFDataGetLength(requirements));
	else
		fprintf(stderr, "Internal requirements=none\n");
}

/* ---- parts that go to a file ---- */

static FILE* open_output(const char* path, const char* mode) {
	if (strcmp(path, "-") == 0)
		return stdout;
	FILE* file = fopen(path, mode);
	if (!file)
		fprintf(stderr, "%s: %s\n", path, strerror(errno));
	return file;
}

static int close_output(const char* path, FILE* file) {
	bool failed = ferror(file);
	failed |= (file == stdout ? fflush(file) : fclose(file)) != 0;
	if (failed)
		fprintf(stderr, "%s: cannot write\n", path);
	return failed ? -1 : 0;
}

static void put_string(FILE* out, CFStringRef string) {
	CFDataRef text = CFStringCreateExternalRepresentation(NULL, string, kCFStringEncodingUTF8, '?');
	if (text) {
		fwrite(CFDataGetBytePtr(text), 1, (size_t)CFDataGetLength(text), out);
		CFRelease(text);
	}
}

static void indent(FILE* out, int depth) {
	while (depth-- > 0)
		fputc('\t', out);
}

/* the readable form of entitlements: one value on each line, after its type */
static void put_value(FILE* out, CFTypeRef value, int depth) {
	CFTypeID type = CFGetTypeID(value);
	indent(out, depth);
	if (type == CFDictionaryGetTypeID()) {
		CFIndex count = CFDictionaryGetCount(value);
		const void** keys = calloc((size_t)count + 1, sizeof(*keys));
		if (!keys)
			return;
		CFDictionaryGetKeysAndValues(value, keys, NULL);
		CFArrayRef names = CFArrayCreate(NULL, keys, count, &kCFTypeArrayCallBacks);
		CFMutableArrayRef sorted = CFArrayCreateMutableCopy(NULL, 0, names);
		CFArraySortValues(sorted, CFRangeMake(0, count), (CFComparatorFunction)CFStringCompare, NULL);
		fprintf(out, "[Dict]\n");
		for (CFIndex i = 0; i < count; ++i) {
			CFStringRef key = CFArrayGetValueAtIndex(sorted, i);
			indent(out, depth + 1);
			fprintf(out, "[Key] ");
			put_string(out, key);
			fputc('\n', out);
			indent(out, depth + 1);
			fprintf(out, "[Value]\n");
			put_value(out, CFDictionaryGetValue(value, key), depth + 2);
		}
		CFRelease(sorted);
		CFRelease(names);
		free(keys);
	} else if (type == CFArrayGetTypeID()) {
		fprintf(out, "[Array]\n");
		for (CFIndex i = 0; i < CFArrayGetCount(value); ++i)
			put_value(out, CFArrayGetValueAtIndex(value, i), depth + 1);
	} else if (type == CFBooleanGetTypeID()) {
		fprintf(out, "[Bool] %s\n", CFBooleanGetValue(value) ? "true" : "false");
	} else if (type == CFNumberGetTypeID()) {
		long long number = 0;
		CFNumberGetValue(value, kCFNumberLongLongType, &number);
		fprintf(out, "[Int] %lld\n", number);
	} else if (type == CFStringGetTypeID()) {
		fprintf(out, "[String] ");
		put_string(out, value);
		fputc('\n', out);
	} else {
		fprintf(out, "[Unknown]\n");
	}
}

static int write_entitlements(SecStaticCodeRef code, CFDictionaryRef info, const struct display_options* options) {
	/* a colon before the path asks for the XML too; macOS accepts it still and says that --xml is meant to be used */
	bool colon = options->entitlements[0] == ':';
	const char* path = options->entitlements + colon;
	enum entitlements_format format = colon ? ENTITLEMENTS_XML : options->entitlements_format;
	CFDataRef der = NULL;
	CFDataRef xml = CFDictionaryGetValue(info, kSecCodeInfoEntitlements);
	CFDictionaryRef dictionary = CFDictionaryGetValue(info, kSecCodeInfoEntitlementsDict);

	if (colon)
		fprintf(stderr, "warning: Specifying ':' in the path is deprecated and will not work in a future release\n");
	if (format == ENTITLEMENTS_DER) {
		/* the slot number is that of cs_blobs.h in XNU */
		enum { ENTITLEMENTS_DER_SLOT = 7 };
		der = SecCodeCopyComponent(code, ENTITLEMENTS_DER_SLOT, NULL);
	}
	FILE* out = open_output(path, "w");
	if (!out) {
		if (der)
			CFRelease(der);
		return -1;
	}
	/* both blobs begin with a header of 8 bytes: the magic number and the length */
	CFDataRef blob = format == ENTITLEMENTS_DER ? der : format == ENTITLEMENTS_XML ? xml : NULL;
	if (blob && CFDataGetLength(blob) > 8)
		fwrite(CFDataGetBytePtr(blob) + 8, 1, (size_t)CFDataGetLength(blob) - 8, out);
	else if (format == ENTITLEMENTS_TEXT && dictionary)
		put_value(out, dictionary, 0);
	if (der)
		CFRelease(der);
	return close_output(path, out);
}

static int write_requirements(CFDictionaryRef info, const char* path) {
	CFStringRef internal = CFDictionaryGetValue(info, kSecCodeInfoRequirements);
	SecRequirementRef designated = (SecRequirementRef)CFDictionaryGetValue(info, kSecCodeInfoDesignatedRequirement);
	CFTypeRef implicit = CFDictionaryGetValue(info, kSecCodeInfoImplicitDesignatedRequirement);
	FILE* out = open_output(path, "w");
	if (!out)
		return -1;
	if (internal)
		put_string(out, internal);
	/* a comment, so that the output can be given to --requirements again */
	CFStringRef text = NULL;
	if (designated && designated == implicit && SecRequirementCopyString(designated, kSecCSDefaultFlags, &text) == errSecSuccess) {
		fprintf(out, "# designated => ");
		put_string(out, text);
		fputc('\n', out);
		CFRelease(text);
	}
	return close_output(path, out);
}

static int write_certificates(CFDictionaryRef info, const char* prefix) {
	CFArrayRef chain = CFDictionaryGetValue(info, kSecCodeInfoCertificates);
	for (CFIndex i = 0; chain && i < CFArrayGetCount(chain); ++i) {
		char path[PATH_MAX];
		if (snprintf(path, sizeof(path), "%s%ld", prefix, i) >= (int)sizeof(path)) {
			fprintf(stderr, "%s: %s\n", prefix, strerror(ENAMETOOLONG));
			return -1;
		}
		CFDataRef der = SecCertificateCopyData((SecCertificateRef)CFArrayGetValueAtIndex(chain, i));
		FILE* out = der ? open_output(path, "w") : NULL;
		if (out)
			fwrite(CFDataGetBytePtr(der), 1, (size_t)CFDataGetLength(der), out);
		if (der)
			CFRelease(der);
		if (!out || close_output(path, out) != 0)
			return -1;
	}
	return 0;
}

static int write_file_list(CFDictionaryRef info, const char* path) {
	CFArrayRef files = CFDictionaryGetValue(info, kSecCodeInfoChangedFiles);
	FILE* out = open_output(path, "a");
	if (!out)
		return -1;
	for (CFIndex i = 0; files && i < CFArrayGetCount(files); ++i) {
		char name[PATH_MAX];
		if (CFURLGetFileSystemRepresentation(CFArrayGetValueAtIndex(files, i), true, (UInt8*)name, sizeof(name)))
			fprintf(out, "%s\n", name);
	}
	return close_output(path, out);
}

/* ---- operations ---- */

static CFDictionaryRef copy_information(const char* name, const char* path, const char* architecture, SecCSFlags flags, SecStaticCodeRef* code) {
	CFDictionaryRef info = NULL;
	OSStatus status = open_code(path, architecture, code);
	if (status == errSecSuccess) {
		status = SecCodeCopySigningInformation(*code, flags, &info);
		if (status == errSecSuccess && !CFDictionaryContainsKey(info, kSecCodeInfoIdentifier)) {
			CFRelease(info);
			status = errSecCSUnsigned;
		}
		if (status != errSecSuccess)
			CFRelease(*code);
	}
	if (status == errSecSuccess)
		return info;
	report_status(name, status, NULL);
	return NULL;
}

int display_path(const char* name, const struct display_options* options) {
	char process_path[PATH_MAX], executable[PATH_MAX];
	const char* path = name;
	pid_t pid = process_argument(name);

	if (pid) {
		/* a '+' asks for what is running, which the file only shows if it is still the same code */
		if (*name == '+' && certificate_verify_process(name, pid, false, NULL) < 0)
			return -1;
		if (certificate_process_path(name, pid, process_path) != 0)
			return -1;
		path = process_path;
	}

	SecStaticCodeRef code;
	CFDictionaryRef info = copy_information(name, path, options->architecture,
		kSecCSInternalInformation | kSecCSSigningInformation | kSecCSRequirementInformation | kSecCSContentInformation |
			(options->verbosity > 2 ? kSecCSCalculateCMSDigest : 0), &code);
	if (!info)
		return -1;
	CFURLRef url = CFDictionaryGetValue(info, kSecCodeInfoMainExecutable);
	if (url && CFURLGetFileSystemRepresentation(url, true, (UInt8*)executable, sizeof(executable)))
		fprintf(stderr, "Executable=%s\n", executable);
	if (options->verbosity > 0)
		print_signature(info, options->verbosity);

	int result = 0;
	if (options->requirements)
		result |= write_requirements(info, options->requirements);
	if (options->entitlements)
		result |= write_entitlements(code, info, options);
	if (options->certificate_prefix)
		result |= write_certificates(info, options->certificate_prefix);
	if (options->file_list)
		result |= write_file_list(info, options->file_list);
	CFRelease(info);
	CFRelease(code);
	return result;
}

int display_file_list(const char* path, const struct display_options* options) {
	SecStaticCodeRef code;
	CFDictionaryRef info = copy_information(path, path, options->architecture, kSecCSContentInformation, &code);
	if (!info)
		return -1;
	int result = write_file_list(info, options->file_list);
	CFRelease(info);
	CFRelease(code);
	return result;
}

void display_signed(const char* name, const char* path, const char* architecture) {
	SecStaticCodeRef code;
	CFDictionaryRef info = copy_information(name, path, architecture, kSecCSDefaultFlags, &code);
	char format[256], identifier[1024];
	if (!info)
		return;
	if (c_string(CFDictionaryGetValue(info, kSecCodeInfoFormat), format, sizeof(format)) &&
	    c_string(CFDictionaryGetValue(info, kSecCodeInfoIdentifier), identifier, sizeof(identifier)))
		fprintf(stderr, "%s: signed %s [%s]\n", name, format, identifier);
	CFRelease(info);
	CFRelease(code);
}
