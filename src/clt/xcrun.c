/*
 * xcrun for a developer directory of Darling: finds or runs developer tools and answers questions about
 * SDKs. The options, the environment variables and what each prints are those of the xcrun(1) manual page.
 *
 * The developer directory is the one this program is in (<developer directory>/usr/bin/xcrun). Its SDKs are in
 * Platforms/<platform>.platform/Developer/SDKs, or, in a command line tools directory, in SDKs.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <dirent.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define DEFAULT_SDK "macosx"
#define USER_TOOLCHAINS "/Library/Developer/Toolchains"

struct sdk
{
	char path[PATH_MAX];
	char platform[PATH_MAX]; // empty when the SDK does not belong to a platform
};

static char developer_dir[PATH_MAX];
static bool verbose;

static void fail(const char* format, ...) __attribute__((noreturn, format(printf, 1, 2)));
static void fail(const char* format, ...)
{
	va_list args;

	fputs("xcrun: error: ", stderr);
	va_start(args, format);
	vfprintf(stderr, format, args);
	va_end(args);
	fputc('\n', stderr);
	exit(EXIT_FAILURE);
}

static void note(const char* format, ...) __attribute__((format(printf, 1, 2)));
static void note(const char* format, ...)
{
	va_list args;

	if (!verbose)
		return;
	fputs("xcrun: note: ", stderr);
	va_start(args, format);
	vfprintf(stderr, format, args);
	va_end(args);
	fputc('\n', stderr);
}

static bool join(char* out, const char* dir, const char* name)
{
	int written = snprintf(out, PATH_MAX, "%s/%s", dir, name);
	return written > 0 && written < PATH_MAX;
}

static bool is_dir(const char* path)
{
	struct stat st;
	return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static bool env_flag(const char* name)
{
	const char* value = getenv(name);
	return value != NULL && strcasecmp(value, "YES") == 0;
}

static CFDictionaryRef read_plist(const char* dir, const char* name)
{
	char path[PATH_MAX];
	CFDictionaryRef result = NULL;

	if (!join(path, dir, name))
		return NULL;

	FILE* file = fopen(path, "r");
	if (file == NULL)
		return NULL;

	CFMutableDataRef data = CFDataCreateMutable(NULL, 0);
	UInt8 buffer[4096];
	size_t length;
	while ((length = fread(buffer, 1, sizeof(buffer), file)) > 0)
		CFDataAppendBytes(data, buffer, length);
	fclose(file);

	CFPropertyListRef plist = CFPropertyListCreateWithData(NULL, data, kCFPropertyListImmutable, NULL, NULL);
	CFRelease(data);
	if (plist != NULL && CFGetTypeID(plist) == CFDictionaryGetTypeID())
		result = plist;
	else if (plist != NULL)
		CFRelease(plist);
	return result;
}

static bool copy_string(CFTypeRef value, char* out, size_t size)
{
	return value != NULL && CFGetTypeID(value) == CFStringGetTypeID() &&
		CFStringGetCString(value, out, size, kCFStringEncodingUTF8);
}

static bool plist_string(const char* dir, const char* name, CFStringRef key, char* out, size_t size)
{
	CFDictionaryRef plist = read_plist(dir, name);
	if (plist == NULL)
		return false;
	bool found = copy_string(CFDictionaryGetValue(plist, key), out, size);
	CFRelease(plist);
	return found;
}

// Calls the function with each entry of the directory that has the suffix, in name order, until it returns true.
static bool each_entry(const char* dir, const char* suffix, bool (*function)(const char* path, void* context), void* context)
{
	struct dirent** entries;
	bool done = false;
	int count = scandir(dir, &entries, NULL, alphasort);

	for (int i = 0; i < count; i++)
	{
		const char* name = entries[i]->d_name;
		size_t length = strlen(name), suffix_length = strlen(suffix);
		char path[PATH_MAX];

		if (!done && length > suffix_length && strcasecmp(name + length - suffix_length, suffix) == 0 &&
			join(path, dir, name))
			done = function(path, context);
		free(entries[i]);
	}
	if (count >= 0)
		free(entries);
	return done;
}

// Fills in the platform of an SDK that is in <platform>.platform/Developer/SDKs.
static void set_platform(struct sdk* sdk)
{
	char path[PATH_MAX];

	sdk->platform[0] = '\0';
	strlcpy(path, sdk->path, sizeof(path));
	for (int i = 0; i < 3; i++)
	{
		char* slash = strrchr(path, '/');
		if (slash == NULL)
			return;
		*slash = '\0';
	}
	size_t length = strlen(path);
	if (length > strlen(".platform") && strcmp(path + length - strlen(".platform"), ".platform") == 0)
		strlcpy(sdk->platform, path, sizeof(sdk->platform));
}

struct sdk_search
{
	const char* name;
	struct sdk* result;
};

// An SDK is named by its canonical name (macosx13.5), or without the version, or by the name of its directory.
static bool match_sdk(const char* path, void* context)
{
	struct sdk_search* search = context;
	const char* base = strrchr(path, '/') + 1;
	size_t length = strlen(search->name);
	char canonical[256];

	bool matches = strcasecmp(base, search->name) == 0 ||
		(strncasecmp(base, search->name, length) == 0 && strcasecmp(base + length, ".sdk") == 0);
	if (!matches && plist_string(path, "SDKSettings.plist", CFSTR("CanonicalName"), canonical, sizeof(canonical)))
	{
		matches = strcasecmp(canonical, search->name) == 0 ||
			(strncasecmp(canonical, search->name, length) == 0 &&
				strspn(canonical + length, "0123456789.") == strlen(canonical + length));
	}
	if (!matches)
		return false;

	strlcpy(search->result->path, path, sizeof(search->result->path));
	set_platform(search->result);
	return true;
}

static bool match_platform(const char* path, void* context)
{
	char sdks[PATH_MAX];
	return join(sdks, path, "Developer/SDKs") && each_entry(sdks, ".sdk", match_sdk, context);
}

static bool find_sdk(const char* name, struct sdk* sdk)
{
	struct sdk_search search = { name, sdk };
	char dir[PATH_MAX];

	if (strchr(name, '/') != NULL)
	{
		if (!is_dir(name) || realpath(name, sdk->path) == NULL)
			return false;
		// The path as given: an SDK of a platform can be a link to one outside of it.
		strlcpy(sdk->path, name, sizeof(sdk->path));
		for (size_t length = strlen(sdk->path); length > 1 && sdk->path[length - 1] == '/'; length--)
			sdk->path[length - 1] = '\0';
		set_platform(sdk);
		return true;
	}
	return (join(dir, developer_dir, "Platforms") && each_entry(dir, ".platform", match_platform, &search)) ||
		(join(dir, developer_dir, "SDKs") && each_entry(dir, ".sdk", match_sdk, &search));
}

struct toolchain_search
{
	const char* name;
	size_t length;
	char* result;
};

static bool matches_toolchain_name(const struct toolchain_search* search, const char* name)
{
	return strlen(name) == search->length && strncasecmp(name, search->name, search->length) == 0;
}

// A toolchain is named by its bundle identifier, by one of its aliases, or by the name of its directory.
static bool match_toolchain(const char* path, void* context)
{
	struct toolchain_search* search = context;
	char value[256];

	strlcpy(value, strrchr(path, '/') + 1, sizeof(value));
	bool matches = matches_toolchain_name(search, value);
	*strrchr(value, '.') = '\0';
	matches = matches || matches_toolchain_name(search, value);

	CFDictionaryRef info = matches ? NULL : read_plist(path, "Info.plist");
	if (info != NULL)
	{
		matches = (copy_string(CFDictionaryGetValue(info, CFSTR("CFBundleIdentifier")), value, sizeof(value)) &&
				matches_toolchain_name(search, value)) ||
			(copy_string(CFDictionaryGetValue(info, CFSTR("Identifier")), value, sizeof(value)) &&
				matches_toolchain_name(search, value));
		CFArrayRef aliases = CFDictionaryGetValue(info, CFSTR("Aliases"));
		if (!matches && aliases != NULL && CFGetTypeID(aliases) == CFArrayGetTypeID())
		{
			for (CFIndex i = 0; i < CFArrayGetCount(aliases) && !matches; i++)
				matches = copy_string(CFArrayGetValueAtIndex(aliases, i), value, sizeof(value)) &&
					matches_toolchain_name(search, value);
		}
		CFRelease(info);
	}
	if (matches)
		strlcpy(search->result, path, PATH_MAX);
	return matches;
}

static bool find_toolchain(const char* name, size_t length, char* result)
{
	struct toolchain_search search = { name, length, result };
	char dir[PATH_MAX];

	if (length == 0 || length >= PATH_MAX)
		return false;
	if (memchr(name, '/', length) != NULL)
	{
		snprintf(result, PATH_MAX, "%.*s", (int) length, name);
		return is_dir(result);
	}
	if (join(dir, developer_dir, "Toolchains") && each_entry(dir, ".xctoolchain", match_toolchain, &search))
		return true;
	const char* home = getenv("HOME");
	if (home != NULL && join(dir, home, USER_TOOLCHAINS) && each_entry(dir, ".xctoolchain", match_toolchain, &search))
		return true;
	return each_entry(USER_TOOLCHAINS, ".xctoolchain", match_toolchain, &search);
}

static bool find_in_dir(const char* dir, const char* tool, char* result)
{
	struct stat st;

	if (dir[0] == '\0' || !join(result, dir, tool))
		return false;
	note("looking for '%s' in '%s'", tool, dir);
	return stat(result, &st) == 0 && S_ISREG(st.st_mode) && access(result, X_OK) == 0;
}

static bool find_in_root(const char* root, const char* tool, char* result)
{
	char dir[PATH_MAX];
	return root[0] != '\0' && join(dir, root, "usr/bin") && find_in_dir(dir, tool, result);
}

// The tools of the system's directories include the shims that call this program.
static bool may_be_shim(const char* path)
{
	static const char* const system_dirs[] = { "/usr/bin/", "/bin/", "/usr/sbin/", "/sbin/" };
	char resolved[PATH_MAX];

	if (realpath(path, resolved) == NULL)
		return true;
	for (size_t i = 0; i < sizeof(system_dirs) / sizeof(system_dirs[0]); i++)
	{
		if (strncmp(resolved, system_dirs[i], strlen(system_dirs[i])) == 0)
			return true;
	}
	return false;
}

// Darling's tools are in two developer directories next to each other. The other one completes the selected one.
static bool find_other_developer_dir(char* result)
{
	static const char* const names[] = { "CommandLineTools", "DarlingCLT" };
	const char* name = strrchr(developer_dir, '/');

	for (size_t i = 0; name != NULL && i < sizeof(names) / sizeof(names[0]); i++)
	{
		if (strcmp(name + 1, names[i]) != 0)
			continue;
		int written = snprintf(result, PATH_MAX, "%.*s/%s", (int) (name - developer_dir), developer_dir, names[1 - i]);
		return written > 0 && written < PATH_MAX && is_dir(result);
	}
	return false;
}

static bool find_tool(const char* tool, const struct sdk* sdk, const char* toolchains, char* result)
{
	char dir[PATH_MAX], other[PATH_MAX];

	if (strchr(tool, '/') != NULL)
	{
		strlcpy(result, tool, PATH_MAX);
		return access(result, X_OK) == 0 && !is_dir(result);
	}

	if (sdk != NULL && find_in_root(sdk->path, tool, result))
		return true;
	if (sdk != NULL && sdk->platform[0] != '\0' &&
		((join(dir, sdk->platform, "Developer") && find_in_root(dir, tool, result)) ||
		find_in_root(sdk->platform, tool, result)))
		return true;

	// TOOLCHAINS and --toolchain take a list separated by spaces.
	for (const char* name = toolchains; *name != '\0';)
	{
		size_t length = strcspn(name, " ");
		if (find_toolchain(name, length, dir) && find_in_root(dir, tool, result))
			return true;
		name += length;
		name += strspn(name, " ");
	}
	if (find_toolchain("XcodeDefault", strlen("XcodeDefault"), dir) && find_in_root(dir, tool, result))
		return true;
	if (find_in_root(developer_dir, tool, result))
		return true;
	if (find_other_developer_dir(other) && ((join(dir, other, "Toolchains/XcodeDefault.xctoolchain") &&
		find_in_root(dir, tool, result)) || find_in_root(other, tool, result)))
		return true;

	const char* path = getenv("PATH");
	while (path != NULL && *path != '\0')
	{
		size_t length = strcspn(path, ":");
		if (length > 0 && length < sizeof(dir))
		{
			strlcpy(dir, path, length + 1);
			if (find_in_dir(dir, tool, result) && !may_be_shim(result))
				return true;
		}
		path += length;
		path += *path == ':';
	}
	return find_in_dir("/usr/libexec/DeveloperTools", tool, result);
}

static void usage(FILE* out)
{
	fputs("Usage: xcrun [options] <tool name> ... arguments ...\n"
		"\n"
		"Find and execute the named command line tool from the active developer\n"
		"directory.\n"
		"\n"
		"  -h, --help                  show this help message and exit\n"
		"  --version                   show the xcrun version\n"
		"  -v, --verbose               show verbose logging output\n"
		"  --sdk <sdk name>            find the tool for the given SDK name\n"
		"  --toolchain <name>          find the tool for the given toolchain\n"
		"  -l, --log                   show commands to be executed (with --run)\n"
		"  -f, --find                  only find and print the tool path\n"
		"  -r, --run                   find and execute the tool (the default behavior)\n"
		"  -n, --no-cache              do not use the lookup cache\n"
		"  -k, --kill-cache            invalidate all existing cache entries\n"
		"  --show-sdk-path             show selected SDK install path\n"
		"  --show-sdk-version          show selected SDK version\n"
		"  --show-sdk-build-version    show selected SDK build version\n"
		"  --show-sdk-platform-path    show selected SDK platform path\n"
		"  --show-sdk-platform-version show selected SDK platform version\n", out);
}

static bool set_developer_dir(const char* program)
{
	strlcpy(developer_dir, program, sizeof(developer_dir));
	for (int i = 0; i < 3; i++)
	{
		char* slash = strrchr(developer_dir, '/');
		if (slash == NULL)
			return false;
		*slash = '\0';
	}
	char dir[PATH_MAX];
	return (join(dir, developer_dir, "SDKs") && is_dir(dir)) || (join(dir, developer_dir, "Platforms") && is_dir(dir));
}

// The program is a link in CommandLineTools: the directory it was started from comes before the one it is in.
static void find_developer_dir(void)
{
	char path[PATH_MAX], resolved[PATH_MAX];
	uint32_t size = sizeof(path);

	if (_NSGetExecutablePath(path, &size) != 0 ||
		(!(path[0] == '/' && set_developer_dir(path)) && !(realpath(path, resolved) != NULL && set_developer_dir(resolved))))
		fail("cannot find the developer directory");
}

static void print_plist_string(const char* dir, const char* name, CFStringRef key, const char* item, const char* sdk_name)
{
	char value[256];

	if (!plist_string(dir, name, key, value, sizeof(value)))
		fail("unable to lookup item '%s' in SDK '%s'", item, sdk_name);
	puts(value);
}

int main(int argc, char** argv)
{
	enum { RUN, FIND, SDK_PATH, SDK_VERSION, SDK_BUILD_VERSION, PLATFORM_PATH, PLATFORM_VERSION } mode = RUN;
	const char* sdk_name = NULL;
	const char* toolchains = getenv("TOOLCHAINS");
	bool log = env_flag("xcrun_log"), other_action = false;
	int index = 1;

	verbose = env_flag("xcrun_verbose");
	for (; index < argc && argv[index][0] == '-'; index++)
	{
		const char* option = argv[index];
		// Options may be written with one dash.
		const char* name = option + 1 + (option[1] == '-');

		if (strcmp(name, "h") == 0 || strcmp(name, "help") == 0)
		{
			usage(stdout);
			return EXIT_SUCCESS;
		}
		else if (strcmp(name, "version") == 0)
		{
			puts("xcrun (Darling)");
			return EXIT_SUCCESS;
		}
		else if (strcmp(name, "sdk") == 0 || strcmp(name, "toolchain") == 0)
		{
			if (++index == argc)
				fail("'%s' requires an argument", option);
			*(strcmp(name, "sdk") == 0 ? &sdk_name : &toolchains) = argv[index];
		}
		else if (strcmp(name, "v") == 0 || strcmp(name, "verbose") == 0)
			verbose = true;
		else if (strcmp(name, "l") == 0 || strcmp(name, "log") == 0)
			log = true;
		else if (strcmp(name, "r") == 0 || strcmp(name, "run") == 0)
			mode = RUN;
		else if (strcmp(name, "f") == 0 || strcmp(name, "find") == 0)
			mode = FIND;
		else if (strcmp(name, "n") == 0 || strcmp(name, "no-cache") == 0)
			; // every lookup reads the file system
		else if (strcmp(name, "k") == 0 || strcmp(name, "kill-cache") == 0)
			other_action = true; // there are no cached lookups to drop
		else if (strcmp(name, "show-sdk-path") == 0)
			mode = SDK_PATH;
		else if (strcmp(name, "show-sdk-version") == 0)
			mode = SDK_VERSION;
		else if (strcmp(name, "show-sdk-build-version") == 0)
			mode = SDK_BUILD_VERSION;
		else if (strcmp(name, "show-sdk-platform-path") == 0)
			mode = PLATFORM_PATH;
		else if (strcmp(name, "show-sdk-platform-version") == 0)
			mode = PLATFORM_VERSION;
		else
			fail("unknown option '%s'", option);
	}

	find_developer_dir();
	note("developer directory is '%s'", developer_dir);
	if (toolchains == NULL)
		toolchains = "";

	const char* sdk_root = getenv("SDKROOT");
	if (sdk_name == NULL && sdk_root != NULL && *sdk_root != '\0')
		sdk_name = sdk_root;

	struct sdk sdk;
	bool named_sdk = sdk_name != NULL;
	if (!named_sdk)
		sdk_name = DEFAULT_SDK;
	bool has_sdk = find_sdk(sdk_name, &sdk);
	if (!has_sdk && (named_sdk || mode > FIND))
		fail("SDK \"%s\" cannot be located", sdk_name);
	if (has_sdk && sdk.platform[0] == '\0')
	{
		char other[PATH_MAX];
		if (find_other_developer_dir(other) && (!join(sdk.platform, other, "Platforms/MacOSX.platform") || !is_dir(sdk.platform)))
			sdk.platform[0] = '\0';
	}
	if (has_sdk)
		note("SDK '%s' is '%s'", sdk_name, sdk.path);

	char value[PATH_MAX];
	switch (mode)
	{
		case SDK_PATH:
			puts(sdk.path);
			return EXIT_SUCCESS;
		case SDK_VERSION:
			print_plist_string(sdk.path, "SDKSettings.plist", CFSTR("Version"), "SDKVersion", sdk_name);
			return EXIT_SUCCESS;
		case SDK_BUILD_VERSION:
			print_plist_string(sdk.path, "System/Library/CoreServices/SystemVersion.plist", CFSTR("ProductBuildVersion"),
				"SDKBuildVersion", sdk_name);
			return EXIT_SUCCESS;
		case PLATFORM_PATH:
		case PLATFORM_VERSION:
			if (sdk.platform[0] == '\0')
				fail("unable to lookup item 'PlatformPath' from command line tools installation");
			if (mode == PLATFORM_PATH)
				puts(sdk.platform);
			else
				print_plist_string(sdk.platform, "Info.plist", CFSTR("CFBundleShortVersionString"), "PlatformVersion", sdk_name);
			return EXIT_SUCCESS;
		case FIND:
		case RUN:
			break;
	}

	if (index == argc)
	{
		if (other_action)
			return EXIT_SUCCESS;
		usage(stderr);
		return EXIT_FAILURE;
	}

	const char* tool = argv[index];
	if (!find_tool(tool, has_sdk ? &sdk : NULL, toolchains, value))
		fail("unable to find utility \"%s\", not a developer tool or in PATH", tool);
	if (mode == FIND)
	{
		puts(value);
		return EXIT_SUCCESS;
	}

	// The tools take the SDK from SDKROOT. The build tools choose one themselves unless the caller named it.
	if (has_sdk && (named_sdk || (strcmp(tool, "make") != 0 && strcmp(tool, "gnumake") != 0 && strcmp(tool, "xcodebuild") != 0)))
		setenv("SDKROOT", sdk.path, 1);
	if (log)
	{
		if (has_sdk)
			printf("env SDKROOT=%s ", sdk.path);
		printf("%s", value);
		for (int i = index + 1; i < argc; i++)
			printf(" %s", argv[i]);
		putchar('\n');
		fflush(stdout);
	}
	argv[index] = value;
	execv(value, &argv[index]);
	perror(value);
	fail("cannot execute '%s'", value);
}
