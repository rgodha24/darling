#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <limits.h>
#include <sys/stat.h>
#include <stdbool.h>
#include "xcselect.h"
#include "host_sdk.h"

static int tryTool(const char* path, char** arguments, int findOnly, int searchPath)
{
	if (!findOnly)
	{
		arguments[0] = (char*) path;
		if (searchPath)
			execvp(path, arguments);
		else if (access(path, X_OK) == 0)
			execv(path, arguments);
		return 0;
	}

	struct stat info;
	char resolved[PATH_MAX];
	if (stat(path, &info) != 0 || !S_ISREG(info.st_mode) ||
	    access(path, X_OK) != 0 || realpath(path, resolved) == NULL)
		return 0;

	puts(resolved);
	return 1;
}

enum action { ACTION_RUN, ACTION_FIND, ACTION_SDK_PATH, ACTION_SDK_VERSION };

static bool isOption(const char* argument, const char* longName, const char* shortName)
{
	// xcrun takes its long options with one dash too
	if (argument[0] == '-' && argument[1] == '-' && strcmp(argument + 2, longName) == 0)
		return true;
	return argument[0] == '-' && (strcmp(argument + 1, longName) == 0 ||
		(shortName != NULL && strcmp(argument + 1, shortName) == 0));
}

// An SDK is given as a path, or as a name with or without a version (macosx, macosx10.13)
static bool findSDK(const char* name, char* path, size_t size)
{
	static const char prefix[] = "macosx";
	struct stat info;

	if (name[0] == '/')
		return strlcpy(path, name, size) < size && stat(path, &info) == 0 && S_ISDIR(info.st_mode);
	if (strncmp(name, prefix, sizeof(prefix) - 1) != 0)
		return false;

	name += sizeof(prefix) - 1;
	return host_sdk_find(0, *name ? name : NULL, path, size);
}

int main(int argc, char** argv)
{
	enum action action = ACTION_RUN;
	const char* sdkName = NULL;
	char sdk[PATH_MAX];
	bool haveSDK;
	int toolIndex;

	for (toolIndex = 1; toolIndex < argc && argv[toolIndex][0] == '-'; toolIndex++)
	{
		const char* option = argv[toolIndex];

		if (isOption(option, "find", "f"))
			action = ACTION_FIND;
		else if (isOption(option, "run", "r"))
			action = ACTION_RUN;
		else if (isOption(option, "show-sdk-path", NULL))
			action = ACTION_SDK_PATH;
		else if (isOption(option, "show-sdk-version", NULL))
			action = ACTION_SDK_VERSION;
		else if (isOption(option, "sdk", NULL))
		{
			if (++toolIndex == argc)
			{
				fprintf(stderr, "xcrun: error: %s needs the name of an SDK\n", option);
				return 1;
			}
			sdkName = argv[toolIndex];
		}
		else if (isOption(option, "no-cache", "n") || isOption(option, "kill-cache", "k"))
			continue; // lookups are not cached
		else
		{
			fprintf(stderr, "xcrun: error: unsupported option '%s'\n", option);
			return 1;
		}
	}

	if (sdkName == NULL)
	{
		sdkName = getenv("SDKROOT");
		if (sdkName == NULL || sdkName[0] == '\0')
			sdkName = "macosx";
		haveSDK = findSDK(sdkName, sdk, sizeof(sdk));
	}
	else
	{
		haveSDK = findSDK(sdkName, sdk, sizeof(sdk));
		if (!haveSDK)
		{
			fprintf(stderr, "xcrun: error: SDK \"%s\" cannot be located\n", sdkName);
			return 1;
		}
	}

	if (action == ACTION_SDK_PATH || action == ACTION_SDK_VERSION)
	{
		char version[64];

		if (!haveSDK)
		{
			fprintf(stderr, "xcrun: error: SDK \"%s\" cannot be located\n", sdkName);
			return 1;
		}
		if (action == ACTION_SDK_VERSION && !host_sdk_version(sdk, version, sizeof(version)))
		{
			fprintf(stderr, "xcrun: error: cannot read the version of SDK \"%s\"\n", sdk);
			return 1;
		}
		puts(action == ACTION_SDK_PATH ? sdk : version);
		return 0;
	}

	if (toolIndex >= argc)
	{
		fprintf(stderr, "xcrun: error: no tool specified\n");
		return 1;
	}

	const int findOnly = action == ACTION_FIND;

	// the tool gets the path of the SDK, see xcrun(1)
	if (!findOnly && haveSDK)
		setenv("SDKROOT", sdk, 1);

	const char* toolName = argv[toolIndex];
	char** arguments = &argv[toolIndex];

	int prefixLength = 0;
	char* lastSlash = strrchr(argv[0], '/');
	if (lastSlash != NULL)
	{
		prefixLength = (int)(lastSlash - argv[0] + 1);
	}

	char *toolPath = calloc(prefixLength + strlen(toolName) + 1, sizeof(char));
	if (!toolPath)
	{
		fprintf(stderr, "xcrun: error: out of memory\n");
		return 1;
	}
	if (prefixLength > 0)
	{
		strncpy(toolPath, argv[0], prefixLength);
	}
	strcpy(toolPath + prefixLength, toolName);

	if ((!findOnly || prefixLength > 0) && tryTool(toolPath, arguments, findOnly, 1))
	{
		free(toolPath);
		return 0;
	}
	free(toolPath);

	// Lookups never enter a tool or a shim, so only execution needs the
	// recursion guard when falling back from the active tool directory.
	if (!findOnly)
	{
		if (getenv("__XCRUN_FALLBACK") != NULL)
		{
			fprintf(stderr, "xcrun: error: tool '%s' not found (recursion prevented)\n", toolName);
			return 1;
		}
		setenv("__XCRUN_FALLBACK", "1", 1);
	}

	if (strchr(toolName, '/') != NULL && tryTool(toolName, arguments, findOnly, 0))
		return 0;

	const char* pathEnv = getenv("PATH");
	if (pathEnv != NULL)
	{
		char* pathCopy = strdup(pathEnv);
		if (pathCopy != NULL)
		{
			char* dir = strtok(pathCopy, ":");
			while (dir != NULL)
			{
				// Skip directories that contain xcrun-shims or recursion targets
				if (strcmp(dir, "/usr/bin") != 0 &&
				    strcmp(dir, "/bin") != 0 &&
				    strcmp(dir, "/usr/sbin") != 0 &&
				    strcmp(dir, "/sbin") != 0 &&
				    strncmp(dir, "/Library/Developer", 18) != 0)
				{
					char candidate[PATH_MAX];
					int written = snprintf(candidate, sizeof(candidate), "%s/%s", dir, toolName);
					if (written > 0 && (size_t)written < sizeof(candidate))
					{
						if (tryTool(candidate, arguments, findOnly, 0))
						{
							free(pathCopy);
							return 0;
						}
					}
				}
				dir = strtok(NULL, ":");
			}
			free(pathCopy);
		}
	}

	// Also check /usr/libexec/DeveloperTools if available
	char devToolsPath[PATH_MAX];
	int written = snprintf(devToolsPath, sizeof(devToolsPath), "/usr/libexec/DeveloperTools/%s", toolName);
	if (written > 0 && (size_t)written < sizeof(devToolsPath) &&
	    tryTool(devToolsPath, arguments, findOnly, 0))
		return 0;

	fprintf(stderr, "xcrun: error: cannot find tool '%s'\n", toolName);
	return 1;
}

