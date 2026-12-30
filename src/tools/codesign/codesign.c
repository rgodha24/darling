/* SPDX-License-Identifier: GPL-3.0-only */

/*
 * codesign: signs, checks and displays code: Mach-O files, bundles, disk images and any other file. The signature of a file
 * that has no place for one is kept in its extended attributes.
 *
 * As on macOS, this program is a command line over the code signing part of Security.framework, which makes and checks the
 * signatures (<Security/SecCodeSigner.h>, SecStaticCode.h, SecCode.h). The options are those of the manual page codesign(1).
 * Any other option is an error rather than ignored.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <Security/CSCommonPriv.h>
#include <Security/SecCode.h>
#include <Security/SecCodePriv.h>
#include <Security/SecCodeSigner.h>
#include <Security/SecStaticCode.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fts.h>
#include <getopt.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/xattr.h>

#include "certificate.h"
#include "code.h"
#include "display.h"

enum mode {
	MODE_NONE,
	MODE_SIGN,
	MODE_REMOVE,
	MODE_VERIFY,
	MODE_DISPLAY,
};

struct options {
	enum mode mode;
	int verbosity;
	const char* architecture;
	bool keep_going;                /* --continue */

	/* signing */
	const char* identity;
	const char* keychain;
	const char* entitlements;       /* also where to write them when displaying */
	bool force;
	bool strip_disallowed_xattrs;
	bool preserve_constraints;      /* launch-constraints or library-constraints was listed */
	SecCSFlags signer_flags;
	CFMutableDictionaryRef signer_parameters;

	/* verifying */
	SecCSFlags verify_flags;
	SecRequirementRef requirement;

	struct display_options display;

	/* an option of one operation is an error with another one */
	const char* sign_only;
	const char* verify_only;
	const char* display_only;
};

static void usage(void) {
	fprintf(stderr,
	        "usage: codesign -s <identity> [-fv] [-o <flags>] [-r <requirements>] [-i <identifier>] [--entitlements <file>] [--deep] <path>...\n"
	        "       codesign --remove-signature <path>...\n"
	        "       codesign -v [-v] [-R <requirement>|-R=<requirement>] [--deep] [--strict] [--all-architectures] <path>|[+]<pid>...\n"
	        "       codesign -d [-v] [-r <file>] [--entitlements <file>] [--extract-certificates[=<prefix>]] [--file-list <file>] <path>|[+]<pid>...\n");
	exit(2);
}

static void unsupported(const char* option) {
	fprintf(stderr, "codesign: the option %s is not supported\n", option);
	exit(2);
}

/* stands for the launch and library constraints in the field table; the signer has no bit for them */
#define PRESERVE_CONSTRAINTS 0x80000000u

static uint32_t parse_preserved_metadata(const char* list, bool* constraints) {
	static const struct {
		const char* name;
		uint32_t value;
	} fields[] = {
		{ "identifier", kSecCodeSignerPreserveIdentifier },
		{ "entitlements", kSecCodeSignerPreserveEntitlements },
		{ "flags", kSecCodeSignerPreserveFlags },
		{ "requirements", kSecCodeSignerPreserveRequirements },
		{ "resource-rules", kSecCodeSignerPreserveResourceRules },
		{ "runtime", kSecCodeSignerPreserveRuntime },
		{ "launch-constraints", PRESERVE_CONSTRAINTS },
		{ "library-constraints", PRESERVE_CONSTRAINTS },
	};
	*constraints = false;
	if (!list) {
		uint32_t bits = 0;
		for (size_t i = 0; i < sizeof(fields) / sizeof(*fields); ++i)
			bits |= fields[i].value;
		*constraints = true;
		return bits & ~PRESERVE_CONSTRAINTS;
	}
	/* QUIRK: An explicit empty list preserves only the identifier. Observed
	 * on macOS 26.7.3 by guest-preserve-metadata-test.sh. */
	if (!*list)
		return kSecCodeSignerPreserveIdentifier;

	uint32_t bits = 0;
	while (list) {
		const char* comma = strchr(list, ',');
		size_t length = comma ? (size_t)(comma - list) : strlen(list);
		size_t index = 0;
		while (index < sizeof(fields) / sizeof(*fields) && strncmp(list, fields[index].name, length) != 0)
			++index;
		if (!length || index == sizeof(fields) / sizeof(*fields))
			unsupported("--preserve-metadata field");
		bits |= fields[index].value;
		list = comma ? comma + 1 : NULL;
	}
	*constraints = (bits & PRESERVE_CONSTRAINTS) != 0;
	return bits & ~PRESERVE_CONSTRAINTS;
}

static uint32_t parse_code_flags(const char* list) {
	uint32_t bits = 0;
	if (*list >= '0' && *list <= '9') {
		char* end;
		errno = 0;
		unsigned long long number = strtoull(list, &end, 0);
		if (*end || errno == ERANGE || number > UINT32_MAX)
			unsupported("--options flag word");
		return (uint32_t)number;
	}
	while (list) {
		const char* comma = strchr(list, ',');
		size_t length = comma ? (size_t)(comma - list) : strlen(list);
		const SecCodeDirectoryFlagTable* flag = kSecCodeDirectoryFlagTable;
		while (flag->name && (!flag->signable || strlen(flag->name) != length || strncmp(list, flag->name, length) != 0))
			++flag;
		if (!flag->name)
			unsupported("--options flag");
		bits |= flag->value;
		list = comma ? comma + 1 : NULL;
	}
	return bits;
}

static void parse_strict(struct options* options, const char* list) {
	const SecCSFlags all = kSecCSStrictValidate | kSecCSRestrictSymlinks | kSecCSRestrictSidebandData;
	if (!list) {
		options->verify_flags |= all;
		return;
	}
	while (list) {
		const char* comma = strchr(list, ',');
		size_t length = comma ? (size_t)(comma - list) : strlen(list);
		if (length == 3 && strncmp(list, "all", length) == 0)
			options->verify_flags |= all;
		else if (length == 8 && strncmp(list, "symlinks", length) == 0)
			options->verify_flags |= kSecCSStrictValidate | kSecCSRestrictSymlinks;
		else if (length == 8 && strncmp(list, "sideband", length) == 0)
			options->verify_flags |= kSecCSStrictValidate | kSecCSRestrictSidebandData;
		else
			unsupported("--strict restriction");
		list = comma ? comma + 1 : NULL;
	}
}

static void set_string(CFMutableDictionaryRef parameters, CFStringRef key, const char* option, const char* value) {
	CFStringRef string = CFStringCreateWithCString(NULL, value, kCFStringEncodingUTF8);
	if (!string) {
		fprintf(stderr, "codesign: the value of %s is not valid UTF-8\n", option);
		exit(2);
	}
	CFDictionarySetValue(parameters, key, string);
	CFRelease(string);
}

static void set_number(CFMutableDictionaryRef parameters, CFStringRef key, int64_t value) {
	CFNumberRef number = CFNumberCreate(NULL, kCFNumberSInt64Type, &value);
	CFDictionarySetValue(parameters, key, number);
	CFRelease(number);
}

/* ---- signing ---- */

/* the entitlements blob of the signature for a property list: a header in network order, then the XML as it is in the file */
static CFDataRef create_entitlements_blob(const char* path) {
	CFDataRef contents = read_file(path);
	if (!contents)
		return NULL;
	const uint8_t* bytes = CFDataGetBytePtr(contents);
	CFIndex length = CFDataGetLength(contents);
	if (length >= 8 && memcmp(bytes, "\xfa\xde\x71\x71", 4) == 0)
		return contents;

	CFErrorRef error = NULL;
	CFPropertyListFormat format = 0;
	CFPropertyListRef plist = CFPropertyListCreateWithData(NULL, contents, kCFPropertyListImmutable, &format, &error);
	bool usable = plist && format == kCFPropertyListXMLFormat_v1_0 && CFGetTypeID(plist) == CFDictionaryGetTypeID();
	if (plist)
		CFRelease(plist);
	if (error)
		CFRelease(error);
	if (!usable || length > INT_MAX) {
		fprintf(stderr, "%s: cannot read entitlement data: not an XML property list with a dictionary\n", path);
		CFRelease(contents);
		return NULL;
	}
	uint32_t header[2] = { htonl(0xfade7171), htonl((uint32_t)length + 8) };
	CFMutableDataRef blob = CFDataCreateMutable(NULL, 0);
	CFDataAppendBytes(blob, (const UInt8*)header, sizeof(header));
	CFDataAppendBytes(blob, bytes, length);
	CFRelease(contents);
	return blob;
}

static SecCodeSignerRef create_signer(const struct options* options) {
	CFMutableDictionaryRef parameters = options->signer_parameters;
	SecCodeSignerRef signer = NULL;
	if (options->mode == MODE_SIGN) {
		CFTypeRef identity = strcmp(options->identity, "-") == 0 ? CFRetain(kCFNull) : certificate_copy_identity(options->identity, options->keychain);
		if (!identity)
			return NULL;
		CFDictionarySetValue(parameters, kSecCodeSignerIdentity, identity);
		CFRelease(identity);
		if (options->entitlements) {
			CFDataRef entitlements = create_entitlements_blob(options->entitlements);
			if (!entitlements)
				return NULL;
			CFDictionarySetValue(parameters, kSecCodeSignerEntitlements, entitlements);
			CFRelease(entitlements);
		}
	}
	OSStatus status = SecCodeSignerCreate(parameters, options->signer_flags, &signer);
	if (status != errSecSuccess)
		report_status("codesign", status, NULL);
	return signer;
}

static int strip_disallowed_attributes(const char* path) {
	static const char* const names[] = { XATTR_FINDERINFO_NAME, XATTR_RESOURCEFORK_NAME };

	for (size_t i = 0; i < sizeof(names) / sizeof(*names); ++i) {
		if (getxattr(path, names[i], NULL, 0, 0, XATTR_NOFOLLOW) < 0) {
			if (errno == ENOATTR || errno == ENOTSUP)
				continue;
		} else if (removexattr(path, names[i], XATTR_NOFOLLOW) == 0 || errno == ENOATTR) {
			continue;
		}
		fprintf(stderr, "%s: cannot strip %s: %s\n", path, names[i], strerror(errno));
		return -1;
	}
	return 0;
}

static int strip_signing_attributes(const char* path) {
	char* const paths[] = { (char*)path, NULL };
	FTS* walk = fts_open(paths, FTS_PHYSICAL | FTS_NOCHDIR, NULL);
	if (!walk) {
		fprintf(stderr, "%s: cannot walk bundle for signing: %s\n", path, strerror(errno));
		return -1;
	}

	int result = 0;
	FTSENT* entry;
	while (result == 0 && (errno = 0, entry = fts_read(walk))) {
		if (entry->fts_info == FTS_ERR || entry->fts_info == FTS_DNR || entry->fts_info == FTS_NS) {
			fprintf(stderr, "%s: cannot walk bundle for signing: %s\n", entry->fts_path, strerror(entry->fts_errno));
			result = -1;
		} else if (entry->fts_info == FTS_F || (entry->fts_info == FTS_D && entry->fts_level == 0)) {
			/* sideband data matters on the bundle root and on regular files */
			result = strip_disallowed_attributes(entry->fts_accpath);
		}
	}
	if (result == 0 && errno) {
		fprintf(stderr, "%s: cannot walk bundle for signing: %s\n", path, strerror(errno));
		result = -1;
	}
	fts_close(walk);
	return result;
}

static int sign_path(const char* argument, SecCodeSignerRef signer, const struct options* options) {
	char path[PATH_MAX];
	SecStaticCodeRef code = NULL;
	CFErrorRef error = NULL;

	/* what a link leads to is signed, and stripped of attributes */
	if (!realpath(argument, path)) {
		fprintf(stderr, "%s: %s\n", argument, strerror(errno));
		return -1;
	}
	OSStatus status = open_code(path, options->architecture, &code);
	if (status != errSecSuccess) {
		report_status(argument, status, NULL);
		return -1;
	}

	uint32_t flags = 0;
	bool is_signed = code_is_signed(code, &flags);
	int result = -1;
	/* CFBundleExecutable can have a path in it: what is outside of the bundle is not this program's to change */
	if (!code_is_within(code, path)) {
		fprintf(stderr, "%s: the main executable is outside of the bundle\n", argument);
		goto done;
	}
	if (is_signed && options->mode == MODE_SIGN) {
		/* the signature that the linker makes is meant to be replaced: SecCodeSigner never keeps it either */
		if (!(flags & kSecCodeSignatureLinkerSigned)) {
			if (!options->force) {
				fprintf(stderr, "%s: is already signed\n", argument);
				goto done;
			}
			fprintf(stderr, "%s: replacing existing signature\n", argument);
		} else if (options->force) {
			fprintf(stderr, "%s: replacing existing signature\n", argument);
		}
		if (options->preserve_constraints && code_has_constraints(code)) {
			fprintf(stderr, "%s: this signer cannot preserve launch or library constraints\n", argument);
			goto done;
		}
	}
	if (options->strip_disallowed_xattrs && strip_signing_attributes(path) != 0)
		goto done;
	status = SecCodeSignerAddSignatureWithErrors(signer, code, kSecCSDefaultFlags, &error);
	if (status != errSecSuccess) {
		report_status(argument, status, error);
		goto done;
	}
	if (options->verbosity > 0 && options->mode == MODE_SIGN)
		display_signed(argument, path, options->architecture);
	result = 0;

done:
	if (error)
		CFRelease(error);
	CFRelease(code);
	return result;
}

/* ---- verifying ---- */

#define REQUIREMENT_FAILED 3   /* the documented exit status when only a requirement is not satisfied */

/* 0, REQUIREMENT_FAILED, or -1; the last two after a message */
static int verify_path(const char* path, const struct options* options) {
	pid_t pid = process_argument(path);
	if (pid) {
		/*
		 * On macOS a '+' leaves out the file and checks the signature in the memory of the process. The kernel layer does not
		 * hand that out here, so the file is checked in both cases.
		 */
		int valid = certificate_verify_process(path, pid, options->verbosity > 0, options->requirement);
		return valid == 0 ? REQUIREMENT_FAILED : valid < 0 ? -1 : 0;
	}

	SecStaticCodeRef code = NULL;
	SecRequirementRef designated = NULL;
	CFErrorRef error = NULL;
	SecCSFlags flags = options->verify_flags;
	int result = -1;
	if (options->architecture)
		flags &= ~kSecCSCheckAllArchitectures;
	OSStatus status = open_code(path, options->architecture, &code);
	if (status == errSecSuccess)
		status = SecStaticCodeCheckValidityWithErrors(code, flags, NULL, &error);
	if (status != errSecSuccess) {
		report_status(path, status, error);
		goto done;
	}
	result = 0;
	if (options->verbosity > 0) {
		fprintf(stderr, "%s: valid on disk\n", path);
		status = SecCodeCopyDesignatedRequirement(code, kSecCSDefaultFlags, &designated);
		if (status == errSecSuccess)
			status = SecStaticCodeCheckValidity(code, (flags & kSecCSCheckAllArchitectures) | kSecCSBasicValidateOnly, designated);
		if (status == errSecCSReqFailed) {
			fprintf(stderr, "%s: does not satisfy its designated Requirement\n", path);
			result = REQUIREMENT_FAILED;
		} else if (status != errSecSuccess) {
			report_status(path, status, NULL);
			result = -1;
			goto done;
		} else {
			fprintf(stderr, "%s: satisfies its Designated Requirement\n", path);
		}
	}
	if (options->requirement) {
		status = SecStaticCodeCheckValidity(code, (flags & kSecCSCheckAllArchitectures) | kSecCSBasicValidateOnly, options->requirement);
		if (status == errSecCSReqFailed) {
			fprintf(stderr, "test-requirement: code failed to satisfy specified code requirement(s)\n");
			result = REQUIREMENT_FAILED;
		} else if (status != errSecSuccess) {
			report_status(path, status, NULL);
			result = -1;
		} else if (options->verbosity > 0) {
			fprintf(stderr, "%s: explicit requirement satisfied\n", path);
		}
	}

done:
	if (error)
		CFRelease(error);
	if (designated)
		CFRelease(designated);
	if (code)
		CFRelease(code);
	return result;
}

/* ---- the command line ---- */

enum long_option {
	OPT_ALL_ARCHITECTURES = 256,
	OPT_BUNDLE_VERSION,
	OPT_CONTINUE,
	OPT_DEEP,
	OPT_DER,
	OPT_DIGEST_ALGORITHM,
	OPT_DRYRUN,
	OPT_ENTITLEMENTS,
	OPT_EXTRACT_CERTIFICATES,
	OPT_FILE_LIST,
	OPT_GENERATE_ENTITLEMENT_DER,
	OPT_GENERATE_PRE_ENCRYPT_HASHES,
	OPT_IGNORE_RESOURCES,
	OPT_KEYCHAIN,
	OPT_NO_STRICT,
	OPT_PREFIX,
	OPT_PRESERVE_METADATA,
	OPT_REMOVE_SIGNATURE,
	OPT_RUNTIME_VERSION,
	OPT_STRICT,
	OPT_STRIP_DISALLOWED_XATTRS,
	OPT_TIMESTAMP,
	OPT_XML,
};

static const struct option long_options[] = {
	{ "all-architectures", no_argument, NULL, OPT_ALL_ARCHITECTURES },
	{ "architecture", required_argument, NULL, 'a' },
	{ "bundle-version", required_argument, NULL, OPT_BUNDLE_VERSION },
	{ "continue", no_argument, NULL, OPT_CONTINUE },
	{ "deep", no_argument, NULL, OPT_DEEP },
	{ "der", no_argument, NULL, OPT_DER },
	{ "digest-algorithm", required_argument, NULL, OPT_DIGEST_ALGORITHM },
	{ "display", no_argument, NULL, 'd' },
	{ "dryrun", no_argument, NULL, OPT_DRYRUN },
	{ "entitlements", required_argument, NULL, OPT_ENTITLEMENTS },
	{ "extract-certificates", optional_argument, NULL, OPT_EXTRACT_CERTIFICATES },
	{ "file-list", required_argument, NULL, OPT_FILE_LIST },
	{ "force", no_argument, NULL, 'f' },
	{ "generate-entitlement-der", no_argument, NULL, OPT_GENERATE_ENTITLEMENT_DER },
	{ "generate-pre-encrypt-hashes", no_argument, NULL, OPT_GENERATE_PRE_ENCRYPT_HASHES },
	{ "identifier", required_argument, NULL, 'i' },
	{ "ignore-resources", no_argument, NULL, OPT_IGNORE_RESOURCES },
	{ "keychain", required_argument, NULL, OPT_KEYCHAIN },
	{ "no-strict", no_argument, NULL, OPT_NO_STRICT },
	{ "options", required_argument, NULL, 'o' },
	{ "pagesize", required_argument, NULL, 'P' },
	{ "prefix", required_argument, NULL, OPT_PREFIX },
	{ "preserve-metadata", optional_argument, NULL, OPT_PRESERVE_METADATA },
	{ "remove-signature", no_argument, NULL, OPT_REMOVE_SIGNATURE },
	{ "requirements", required_argument, NULL, 'r' },
	{ "runtime-version", required_argument, NULL, OPT_RUNTIME_VERSION },
	{ "sign", required_argument, NULL, 's' },
	{ "strict", optional_argument, NULL, OPT_STRICT },
	{ "strip-disallowed-xattrs", no_argument, NULL, OPT_STRIP_DISALLOWED_XATTRS },
	{ "test-requirement", required_argument, NULL, 'R' },
	{ "timestamp", optional_argument, NULL, OPT_TIMESTAMP },
	{ "verbose", optional_argument, NULL, 'v' },
	{ "verify", no_argument, NULL, 'V' },
	{ "xml", no_argument, NULL, OPT_XML },
	{ NULL, 0, NULL, 0 },
};

static void set_mode(struct options* options, enum mode mode) {
	if (options->mode != MODE_NONE && options->mode != mode)
		usage();
	options->mode = mode;
}

static int64_t parse_number(const char* option, const char* text) {
	char* end;
	errno = 0;
	long number = strtol(text, &end, 0);
	if (!*text || *end || errno || number < 0 || number > INT_MAX) {
		fprintf(stderr, "codesign: %s: invalid number %s\n", option, text);
		exit(2);
	}
	return number;
}

/* internal requirements for signing: text after a '=', or a file with them as text or compiled */
static CFTypeRef create_requirements(const char* value) {
	if (*value == '=')
		return CFStringCreateWithCString(NULL, value + 1, kCFStringEncodingUTF8);
	CFDataRef contents = read_file(value);
	if (!contents)
		return NULL;
	if (CFDataGetLength(contents) >= 4 && memcmp(CFDataGetBytePtr(contents), "\xfa\xde\x0c\x01", 4) == 0)
		return contents;
	CFStringRef text = CFStringCreateFromExternalRepresentation(NULL, contents, kCFStringEncodingUTF8);
	CFRelease(contents);
	return text;
}

#define SIGN_ONLY(name) (options.sign_only = options.sign_only ? options.sign_only : (name))
#define VERIFY_ONLY(name) (options.verify_only = options.verify_only ? options.verify_only : (name))
#define DISPLAY_ONLY(name) (options.display_only = options.display_only ? options.display_only : (name))

int main(int argc, char** argv) {
	struct options options = {
		/*
		 * Nested code is always checked in full, which the manual page leaves open without --deep.
		 * QUIRK: the structure of bundles and the targets of links are checked without --strict too. Observed on macOS 26.7.3 by
		 * guest-bundle-test.sh.
		 */
		.verify_flags = kSecCSCheckAllArchitectures | kSecCSCheckNestedCode | kSecCSStrictValidate | kSecCSRestrictSymlinks,
		.signer_flags = kSecCSSignGenerateEntitlementDER,
		.signer_parameters = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks),
	};
	CFMutableDictionaryRef parameters = options.signer_parameters;
	const char* requirement = NULL;
	const char* requirements = NULL;
	bool deep = false;
	int option;

	while ((option = getopt_long(argc, argv, "a:dfi:o:P:r:R:s:v", long_options, NULL)) != -1) {
		switch (option) {
			case 'a':
				options.architecture = optarg;
				break;
			case 'd':
				set_mode(&options, MODE_DISPLAY);
				break;
			case 'f':
				options.force = true;
				SIGN_ONLY("--force");
				break;
			case 'i':
				set_string(parameters, kSecCodeSignerIdentifier, "--identifier", optarg);
				SIGN_ONLY("--identifier");
				break;
			case 'o': {
				uint32_t flags = parse_code_flags(optarg);
				/* QUIRK: A zero option word allows inherited flags. Observed on
				 * macOS 26.7.3 by guest-preserve-metadata-test.sh. */
				if (flags)
					set_number(parameters, kSecCodeSignerFlags, flags);
				SIGN_ONLY("--options");
				break;
			}
			case 'P':
				set_number(parameters, kSecCodeSignerPageSize, parse_number("--pagesize", optarg));
				SIGN_ONLY("--pagesize");
				break;
			case 'r':
				requirements = optarg;
				break;
			case 'R':
				requirement = optarg;
				VERIFY_ONLY("--test-requirement");
				break;
			case 's':
				set_mode(&options, MODE_SIGN);
				options.identity = optarg;
				break;
			case 'v':
				if (optarg)
					options.verbosity = (int)parse_number("--verbose", optarg);
				else if (options.verbosity < INT_MAX)
					++options.verbosity;
				break;
			case 'V':
				set_mode(&options, MODE_VERIFY);
				break;
			case OPT_ALL_ARCHITECTURES:
				options.verify_flags |= kSecCSCheckAllArchitectures;
				break;
			case OPT_BUNDLE_VERSION:
				set_bundle_version(optarg);
				break;
			case OPT_CONTINUE:
				options.keep_going = true;
				break;
			case OPT_DEEP:
				deep = true;
				break;
			case OPT_DER:
				options.display.entitlements_format = ENTITLEMENTS_DER;
				DISPLAY_ONLY("--der");
				break;
			case OPT_DIGEST_ALGORITHM: {
				static const struct { const char* name; int64_t value; } digests[] = {
					{ "sha1", kSecCodeSignatureHashSHA1 }, { "sha256", kSecCodeSignatureHashSHA256 },
					{ "sha384", kSecCodeSignatureHashSHA384 }, { "sha512", kSecCodeSignatureHashSHA512 },
				};
				CFMutableArrayRef chosen = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
				char* list = optarg;
				for (char* name; (name = strsep(&list, ",")) != NULL;) {
					size_t i = 0;
					while (i < sizeof(digests) / sizeof(*digests) && strcmp(name, digests[i].name) != 0)
						++i;
					if (i == sizeof(digests) / sizeof(*digests))
						unsupported("--digest-algorithm value");
					CFNumberRef number = CFNumberCreate(NULL, kCFNumberSInt64Type, &digests[i].value);
					CFArrayAppendValue(chosen, number);
					CFRelease(number);
				}
				CFDictionarySetValue(parameters, kSecCodeSignerDigestAlgorithm, chosen);
				CFRelease(chosen);
				SIGN_ONLY("--digest-algorithm");
				break;
			}
			case OPT_DRYRUN:
				CFDictionarySetValue(parameters, kSecCodeSignerDryRun, kCFBooleanTrue);
				SIGN_ONLY("--dryrun");
				break;
			case OPT_ENTITLEMENTS:
				options.entitlements = optarg;
				break;
			case OPT_EXTRACT_CERTIFICATES:
				options.display.certificate_prefix = optarg ? optarg : "codesign";
				DISPLAY_ONLY("--extract-certificates");
				break;
			case OPT_FILE_LIST:
				options.display.file_list = optarg;
				break;
			case OPT_GENERATE_ENTITLEMENT_DER:
				SIGN_ONLY("--generate-entitlement-der");
				break;
			case OPT_GENERATE_PRE_ENCRYPT_HASHES:
				options.signer_flags |= kSecCSSignGeneratePEH;
				SIGN_ONLY("--generate-pre-encrypt-hashes");
				break;
			case OPT_IGNORE_RESOURCES:
				options.verify_flags |= kSecCSDoNotValidateResources;
				VERIFY_ONLY("--ignore-resources");
				break;
			case OPT_KEYCHAIN:
				options.keychain = optarg;
				SIGN_ONLY("--keychain");
				break;
			case OPT_NO_STRICT:
				options.verify_flags &= ~(kSecCSStrictValidate | kSecCSRestrictSymlinks | kSecCSRestrictSidebandData);
				VERIFY_ONLY("--no-strict");
				break;
			case OPT_PREFIX:
				set_string(parameters, kSecCodeSignerIdentifierPrefix, "--prefix", optarg);
				SIGN_ONLY("--prefix");
				break;
			case OPT_PRESERVE_METADATA:
				set_number(parameters, kSecCodeSignerPreserveMetadata, parse_preserved_metadata(optarg, &options.preserve_constraints));
				SIGN_ONLY("--preserve-metadata");
				break;
			case OPT_REMOVE_SIGNATURE:
				set_mode(&options, MODE_REMOVE);
				break;
			case OPT_RUNTIME_VERSION:
				set_string(parameters, kSecCodeSignerRuntimeVersion, "--runtime-version", optarg);
				SIGN_ONLY("--runtime-version");
				break;
			case OPT_STRICT:
				parse_strict(&options, optarg);
				break;
			case OPT_STRIP_DISALLOWED_XATTRS:
				options.strip_disallowed_xattrs = true;
				SIGN_ONLY("--strip-disallowed-xattrs");
				break;
			case OPT_TIMESTAMP:
				if (optarg && strcmp(optarg, "none") != 0) {
					CFURLRef url = CFURLCreateWithBytes(NULL, (const UInt8*)optarg, (CFIndex)strlen(optarg), kCFStringEncodingUTF8, NULL);
					if (!url) {
						fprintf(stderr, "codesign: --timestamp: invalid URL %s\n", optarg);
						return 2;
					}
					CFDictionarySetValue(parameters, kSecCodeSignerTimestampServer, url);
					CFRelease(url);
				}
				CFDictionarySetValue(parameters, kSecCodeSignerRequireTimestamp,
					optarg && strcmp(optarg, "none") == 0 ? kCFBooleanFalse : kCFBooleanTrue);
				SIGN_ONLY("--timestamp");
				break;
			case OPT_XML:
				options.display.entitlements_format = ENTITLEMENTS_XML;
				DISPLAY_ONLY("--xml");
				break;
			default:
				usage();
		}
	}
	argc -= optind;
	argv += optind;

	/* -v without another operation asks to verify; each further one, and each one with another operation, asks for more output */
	if (options.mode == MODE_NONE && options.verbosity > 0) {
		options.mode = MODE_VERIFY;
		--options.verbosity;
	}
	if (options.mode == MODE_NONE || argc == 0)
		usage();
	const struct { const char* option; bool wrong; const char* operation; } misplaced[] = {
		{ options.sign_only, options.mode != MODE_SIGN, "signing" },
		{ options.verify_only, options.mode != MODE_VERIFY, "verifying" },
		{ options.display_only, options.mode != MODE_DISPLAY, "displaying" },
		{ options.entitlements ? "--entitlements" : NULL, options.mode != MODE_SIGN && options.mode != MODE_DISPLAY, "signing" },
		{ requirements ? "--requirements" : NULL, options.mode != MODE_SIGN && options.mode != MODE_DISPLAY, "signing" },
		{ options.display.file_list ? "--file-list" : NULL, options.mode != MODE_SIGN && options.mode != MODE_DISPLAY, "signing" },
	};
	for (size_t i = 0; i < sizeof(misplaced) / sizeof(*misplaced); ++i) {
		if (misplaced[i].option && misplaced[i].wrong) {
			fprintf(stderr, "codesign: %s only goes with %s\n", misplaced[i].option, misplaced[i].operation);
			return 2;
		}
	}
	if (options.keychain && strcmp(options.identity, "-") == 0) {
		fprintf(stderr, "codesign: --keychain requires a certificate identity\n");
		return 2;
	}

	SecCodeSignerRef signer = NULL;
	if (options.mode == MODE_SIGN || options.mode == MODE_REMOVE) {
		if (options.mode == MODE_REMOVE)
			options.signer_flags = kSecCSRemoveSignature;
		if (deep)
			options.signer_flags |= kSecCSSignNestedCode | (options.force || options.mode == MODE_REMOVE ? 0 : kSecCSSignPreserveSignature);
		if (requirements) {
			CFTypeRef value = create_requirements(requirements);
			if (!value) {
				fprintf(stderr, "codesign: invalid requirements %s\n", requirements);
				return 1;
			}
			CFDictionarySetValue(parameters, kSecCodeSignerRequirements, value);
			CFRelease(value);
		}
		signer = create_signer(&options);
		if (!signer)
			return 1;
	} else if (options.mode == MODE_VERIFY && requirement) {
		options.requirement = certificate_create_requirement(requirement);
		if (!options.requirement)
			return 1;
	} else if (options.mode == MODE_DISPLAY) {
		options.display.verbosity = options.verbosity;
		options.display.architecture = options.architecture;
		options.display.requirements = requirements;
		options.display.entitlements = options.entitlements;
	}

	int status = 0;
	for (int i = 0; i < argc; ++i) {
		int result;
		if (options.mode == MODE_VERIFY)
			result = verify_path(argv[i], &options);
		else if (options.mode == MODE_DISPLAY)
			result = display_path(argv[i], &options.display);
		else
			result = sign_path(argv[i], signer, &options);
		if (result == 0 && options.mode == MODE_SIGN && options.display.file_list)
			result = display_file_list(argv[i], &options.display);

		if (result == REQUIREMENT_FAILED && status == 0)
			status = REQUIREMENT_FAILED;
		else if (result != 0 && result != REQUIREMENT_FAILED)
			status = 1;
		if (status == 1 && !options.keep_going)
			break;
	}
	return status;
}
