/*
This file is part of Darling.

Darling is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Darling is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Darling.  If not, see <http://www.gnu.org/licenses/>.
*/
#include "host_sdk.h"
#include "xcselect.h"
#include <CoreFoundation/CoreFoundation.h>
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool host_sdk_version(const char* sdk, char* version, size_t size)
{
	char path[PATH_MAX];
	bool found = false;

	if (snprintf(path, sizeof(path), "%s/SDKSettings.plist", sdk) >= sizeof(path))
		return false;

	CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8*) path, strlen(path), false);
	if (url == NULL)
		return false;

	CFReadStreamRef stream = CFReadStreamCreateWithFile(NULL, url);
	CFRelease(url);
	if (stream == NULL)
		return false;

	if (CFReadStreamOpen(stream))
	{
		CFPropertyListRef settings = CFPropertyListCreateWithStream(NULL, stream, 0, kCFPropertyListImmutable, NULL, NULL);

		if (settings != NULL && CFGetTypeID(settings) == CFDictionaryGetTypeID())
		{
			CFTypeRef value = CFDictionaryGetValue(settings, CFSTR("Version"));

			found = value != NULL && CFGetTypeID(value) == CFStringGetTypeID() &&
				CFStringGetCString(value, version, size, kCFStringEncodingUTF8);
		}
		if (settings != NULL)
			CFRelease(settings);
		CFReadStreamClose(stream);
	}
	CFRelease(stream);
	return found;
}

static int compare_versions(const char* a, const char* b)
{
	while (*a || *b)
	{
		char* a_end;
		char* b_end;
		const long difference = strtol(a, &a_end, 10) - strtol(b, &b_end, 10);

		if (difference != 0)
			return difference < 0 ? -1 : 1;
		if (a_end == a && b_end == b)
			return 0;
		a = *a_end == '.' ? a_end + 1 : a_end;
		b = *b_end == '.' ? b_end + 1 : b_end;
	}
	return 0;
}

static bool find_in(const char* directory, int major, const char* exact, char* path, size_t size)
{
	char best[64] = "";
	bool best_is_link = false;
	struct dirent* entry;
	DIR* dir = opendir(directory);

	if (dir == NULL)
		return false;

	while ((entry = readdir(dir)) != NULL)
	{
		static const char prefix[] = "MacOSX", suffix[] = ".sdk";
		const size_t length = strlen(entry->d_name);
		char candidate[PATH_MAX], version[64];

		if (length < sizeof(prefix) + sizeof(suffix) - 2 || strncmp(entry->d_name, prefix, sizeof(prefix) - 1) != 0 ||
				strcmp(entry->d_name + length - (sizeof(suffix) - 1), suffix) != 0)
			continue;
		if (snprintf(candidate, sizeof(candidate), "%s/%s", directory, entry->d_name) >= sizeof(candidate) ||
				strlen(candidate) >= size || !host_sdk_version(candidate, version, sizeof(version)))
			continue;
		if ((major != 0 && atoi(version) != major) || (exact != NULL && compare_versions(version, exact) != 0))
			continue;

		// MacOSX.sdk and the names with versions can be links to each other; the directory itself goes first
		const int order = best[0] ? compare_versions(version, best) : 1;
		if (order > 0 || (order == 0 && best_is_link && entry->d_type == DT_DIR))
		{
			strlcpy(best, version, sizeof(best));
			best_is_link = entry->d_type == DT_LNK;
			strlcpy(path, candidate, size);
		}
	}
	closedir(dir);
	return best[0] != '\0';
}

bool host_sdk_find(int major, const char* exact, char* path, size_t size)
{
	static const char* const subdirectories[] = { "Platforms/MacOSX.platform/Developer/SDKs", "SDKs" };
	char developer[1024], directory[PATH_MAX];
	bool is_command_line;

	if (xcselect_get_developer_dir_path(developer, sizeof(developer), &is_command_line))
	{
		for (size_t i = 0; i < sizeof(subdirectories) / sizeof(subdirectories[0]); i++)
		{
			if (snprintf(directory, sizeof(directory), "%s%s", developer, subdirectories[i]) < sizeof(directory) &&
					find_in(directory, major, exact, path, size))
				return true;
		}
	}
	return find_in("/Library/Developer/CommandLineTools/SDKs", major, exact, path, size);
}
