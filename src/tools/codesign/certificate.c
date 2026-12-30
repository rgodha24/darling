/* SPDX-License-Identifier: GPL-3.0-only */
/* Copyright (C) 2026 Lubos Dolezel */

#include "certificate.h"

#include <CommonCrypto/CommonDigest.h>
#include <Security/SecBase.h>
#include <Security/SecCode.h>
#include <Security/SecCertificate.h>
#include <Security/SecIdentity.h>
#include <Security/SecItem.h>
#include <Security/SecKeychain.h>
#include <Security/SecStaticCode.h>
#include <errno.h>
#include <libproc.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/codesign.h>

#include "code.h"

#ifndef PROC_PIDREGIONPATHINFO2
#define PROC_PIDREGIONPATHINFO2 22   /* <sys/proc_info.h> has it only for PRIVATE: the next region that is a mapped file */
#endif

static bool fingerprint_query(const char* selector) {
	return strlen(selector) == CC_SHA1_DIGEST_LENGTH * 2 &&
	       strspn(selector, "0123456789abcdefABCDEF") == CC_SHA1_DIGEST_LENGTH * 2;
}

static int match_certificate(SecCertificateRef certificate, CFStringRef selector, const char* fingerprint) {
	if (fingerprint) {
		CFDataRef der = SecCertificateCopyData(certificate);
		if (!der)
			return 0;

		unsigned char digest[CC_SHA1_DIGEST_LENGTH];
		char encoded[CC_SHA1_DIGEST_LENGTH * 2 + 1];
		CFIndex length = CFDataGetLength(der);
		bool valid_length = length >= 0 && (uint64_t)length <= UINT32_MAX;
		if (valid_length)
			CC_SHA1(CFDataGetBytePtr(der), (CC_LONG)length, digest);
		CFRelease(der);
		if (!valid_length)
			return 0;

		for (size_t i = 0; i < sizeof(digest); ++i)
			snprintf(encoded + i * 2, 3, "%02x", (unsigned)digest[i]);
		return strcasecmp(encoded, fingerprint) == 0 ? 2 : 0;
	}

	CFStringRef common_name = NULL;
	if (SecCertificateCopyCommonName(certificate, &common_name) != errSecSuccess || !common_name)
		return 0;

	int match = 0;
	if (CFEqual(common_name, selector))
		match = 2;
	else if (CFStringFind(common_name, selector, 0).location != kCFNotFound)
		match = 1;
	CFRelease(common_name);
	return match;
}

SecIdentityRef certificate_copy_identity(const char* selector, const char* keychain_path) {
	SecKeychainRef keychain = NULL;
	CFArrayRef search_list = NULL;
	CFTypeRef matches = NULL;
	SecCertificateRef selected_certificate = NULL;
	SecIdentityRef selected = NULL;
	CFStringRef name = CFStringCreateWithCString(NULL, selector, kCFStringEncodingUTF8);
	if (!name || CFStringGetLength(name) == 0) {
		fprintf(stderr, "codesign: invalid signing identity\n");
		if (name)
			CFRelease(name);
		return NULL;
	}

	const void* keys[] = { kSecClass, kSecMatchLimit, kSecReturnRef, kSecMatchSearchList };
	const void* values[] = { kSecClassIdentity, kSecMatchLimitAll, kCFBooleanTrue, NULL };
	if (keychain_path) {
		OSStatus status = SecKeychainOpen(keychain_path, &keychain);
		if (status != errSecSuccess) {
			report_status(keychain_path, status, NULL);
			goto done;
		}
		const void* keychains[] = { keychain };
		search_list = CFArrayCreate(NULL, keychains, 1, &kCFTypeArrayCallBacks);
		if (!search_list)
			goto done;
		values[3] = search_list;
	}

	CFDictionaryRef query = CFDictionaryCreate(NULL, keys, values, keychain_path ? 4 : 3,
		&kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	if (!query)
		goto done;
	OSStatus status = SecItemCopyMatching(query, &matches);
	CFRelease(query);
	if (status == errSecItemNotFound) {
		fprintf(stderr, "%s: no identity found\n", selector);
		goto done;
	}
	if (status != errSecSuccess || !matches || CFGetTypeID(matches) != CFArrayGetTypeID()) {
		report_status(selector, status != errSecSuccess ? status : errSecInternalComponent, NULL);
		goto done;
	}

	const char* fingerprint = fingerprint_query(selector) ? selector : NULL;
	int best = 0;
	bool ambiguous = false;
	for (CFIndex i = 0; i < CFArrayGetCount(matches); ++i) {
		SecIdentityRef identity = (SecIdentityRef)CFArrayGetValueAtIndex(matches, i);
		SecCertificateRef certificate = NULL;
		if (CFGetTypeID(identity) != SecIdentityGetTypeID() ||
		    SecIdentityCopyCertificate(identity, &certificate) != errSecSuccess)
			continue;

		int match = match_certificate(certificate, name, fingerprint);
		if (match > best) {
			best = match;
			ambiguous = false;
			if (selected_certificate)
				CFRelease(selected_certificate);
			selected_certificate = certificate;
			selected = identity;
		} else {
			if (match != 0 && match == best && !CFEqual(certificate, selected_certificate))
				ambiguous = true;
			CFRelease(certificate);
		}
	}

	if (ambiguous) {
		fprintf(stderr, "%s: ambiguous signing identity, specify the certificate SHA-1 fingerprint\n", selector);
		selected = NULL;
	} else if (!selected) {
		fprintf(stderr, "%s: no identity found\n", selector);
	} else {
		CFRetain(selected);
	}

done:
	if (selected_certificate)
		CFRelease(selected_certificate);
	if (matches)
		CFRelease(matches);
	if (search_list)
		CFRelease(search_list);
	if (keychain)
		CFRelease(keychain);
	CFRelease(name);
	return selected;
}

SecRequirementRef certificate_create_requirement(const char* value) {
	CFDataRef source = *value == '=' ? CFDataCreate(NULL, (const uint8_t*)value + 1, (CFIndex)strlen(value) - 1) : read_file(value);
	if (!source) {
		fprintf(stderr, "invalid requirement specification\n");
		return NULL;
	}
	const uint8_t* bytes = CFDataGetBytePtr(source);
	CFIndex length = CFDataGetLength(source);

	static const uint8_t compiled[] = { 0xfa, 0xde, 0x0c, 0x00 };
	SecRequirementRef requirement = NULL;
	CFErrorRef errors = NULL;
	if (length >= (CFIndex)sizeof(compiled) && memcmp(bytes, compiled, sizeof(compiled)) == 0) {
		SecRequirementCreateWithData(source, kSecCSDefaultFlags, &requirement);
	} else {
		CFStringRef text = CFStringCreateWithBytes(NULL, bytes, length, kCFStringEncodingUTF8, false);
		if (text) {
			SecRequirementCreateWithStringAndErrors(text, kSecCSDefaultFlags, &errors, &requirement);
			CFRelease(text);
		}
	}
	CFRelease(source);
	if (!requirement) {
		fprintf(stderr, "error: invalid or corrupted code requirement(s)\n");
		CFDictionaryRef info = errors ? CFErrorCopyUserInfo(errors) : NULL;
		CFStringRef syntax = info ? CFDictionaryGetValue(info, kSecCFErrorRequirementSyntax) : NULL;
		char message[1024];
		if (syntax && CFStringGetCString(syntax, message, sizeof(message), kCFStringEncodingUTF8))
			fprintf(stderr, "Requirement syntax error(s):\n%s", message);
		if (info)
			CFRelease(info);
	}
	if (errors)
		CFRelease(errors);
	return requirement;
}

static OSStatus open_process(pid_t pid, SecCodeRef* code) {
	OSStatus status = errSecAllocate;
	CFNumberRef number = CFNumberCreate(NULL, kCFNumberIntType, &pid);
	const void* key = kSecGuestAttributePid;
	const void* value = number;
	CFDictionaryRef attributes = CFDictionaryCreate(NULL, &key, &value, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	if (attributes) {
		status = SecCodeCopyGuestWithAttributes(NULL, attributes, kSecCSDefaultFlags, code);
		CFRelease(attributes);
	}
	CFRelease(number);
	return status;
}

static int report_process(const char* name, OSStatus status) {
	report_status(name, status, NULL);
	return -1;
}

int certificate_process_path(const char* name, pid_t pid, char path[PATH_MAX]) {
	SecCodeRef code = NULL;
	CFURLRef url = NULL;
	OSStatus status = open_process(pid, &code);
	if (status == errSecSuccess) {
		status = SecCodeCopyPath(code, kSecCSDefaultFlags, &url);
		CFRelease(code);
	}
	if (status == errSecSuccess && !CFURLGetFileSystemRepresentation(url, true, (UInt8*)path, PATH_MAX))
		status = errSecParam;
	if (url)
		CFRelease(url);
	return status == errSecSuccess ? 0 : report_process(name, status);
}

/* whether process @p pid still runs from the file that is at its path now: the name of a mapping follows the file when that is renamed or removed */
static bool runs_current_file(pid_t pid) {
	char path[PROC_PIDPATHINFO_MAXSIZE];
	struct proc_regionwithpathinfo region;
	uint64_t address = 0;
	if (proc_pidpath(pid, path, sizeof(path)) <= 0)
		return false;
	while (proc_pidinfo(pid, PROC_PIDREGIONPATHINFO2, address, &region, sizeof(region)) == sizeof(region)) {
		if (strcmp(region.prp_vip.vip_path, path) == 0)
			return true;
		address = region.prp_prinfo.pri_address + region.prp_prinfo.pri_size;
	}
	return false;
}

int certificate_verify_process(const char* name, pid_t pid, bool full, SecRequirementRef requirement) {
	SecCodeRef code = NULL;
	SecStaticCodeRef file = NULL;
	SecRequirementRef designated = NULL;
	uint8_t cdhash[CS_CDHASH_LEN];
	int result = 1;
	OSStatus status = open_process(pid, &code);

	/*
	 * A process has no recorded hash if its code was not signed when it started. The framework then has nothing to compare the file
	 * with, and a valid file that has taken the place of the unsigned one would pass.
	 */
	if (status == errSecSuccess && csops(pid, CS_OPS_CDHASH, cdhash, sizeof(cdhash)) != 0)
		status = errno == EBADEXEC ? errSecCSUnsigned : errSecErrnoBase + errno;
	if (status == errSecSuccess)
		status = SecCodeCheckValidity(code, kSecCSDefaultFlags, NULL);
	/*
	 * The recorded hash is that of the CodeDirectory. The code pages need not have been checked against it when they were loaded, so check
	 * those of the file; that says something about the process only if it runs from this file and not from one with other pages.
	 */
	if (status == errSecSuccess)
		status = SecCodeCopyStaticCode(code, kSecCSDefaultFlags, &file);
	if (status == errSecSuccess)
		status = SecStaticCodeCheckValidity(file, kSecCSDoNotValidateResources, NULL);
	if (status == errSecSuccess && !runs_current_file(pid)) {
		fprintf(stderr, "%s: the program was replaced after it started, so the code that is running cannot be checked\n", name);
		result = -1;
		goto done;
	}
	if (status == errSecSuccess && full) {
		CFErrorRef error = NULL;
		status = SecStaticCodeCheckValidityWithErrors(file, kSecCSCheckAllArchitectures | kSecCSCheckNestedCode, NULL, &error);
		if (status != errSecSuccess) {
			report_status(name, status, error);
			if (error)
				CFRelease(error);
			result = -1;
			goto done;
		}
		status = SecCodeCopyDesignatedRequirement(file, kSecCSDefaultFlags, &designated);
	}
	if (status == errSecSuccess && full) {
		fprintf(stderr, "%s: dynamically valid\n%s: valid on disk\n", name, name);
		status = SecCodeCheckValidity(code, kSecCSDefaultFlags, designated);
		if (status == errSecSuccess) {
			fprintf(stderr, "%s: satisfies its Designated Requirement\n", name);
		} else if (status == errSecCSReqFailed) {
			fprintf(stderr, "%s: does not satisfy its designated Requirement\n", name);
			status = errSecSuccess;
			result = 0;
		}
	}
	if (status == errSecSuccess && requirement) {
		status = SecCodeCheckValidity(code, kSecCSDefaultFlags, requirement);
		if (status == errSecSuccess && full) {
			fprintf(stderr, "%s: explicit requirement satisfied\n", name);
		} else if (status == errSecCSReqFailed) {
			fprintf(stderr, "test-requirement: code failed to satisfy specified code requirement(s)\n");
			status = errSecSuccess;
			result = 0;
		}
	}
	if (status != errSecSuccess)
		result = report_process(name, status);

done:
	if (designated)
		CFRelease(designated);
	if (file)
		CFRelease(file);
	if (code)
		CFRelease(code);
	return result;
}
