/*
 This file is part of Darling.

 Copyright (C) 2026 Lubos Dolezel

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

#include "od_record_store.h"

#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#define NODE_DIRECTORY "/var/db/dslocal/nodes/Default"
#define SUFFIX ".plist"

static const char* directoryOf(bool user)
{
	return user ? NODE_DIRECTORY "/users" : NODE_DIRECTORY "/groups";
}

bool od_store_valid_name(const char* name)
{
	return name != NULL && name[0] != '\0' && name[0] != '.' && strpbrk(name, "/:\n\r") == NULL
		&& strlen(name) + sizeof(SUFFIX ".XXXXXX") <= NAME_MAX;
}

static bool pathOf(bool user, const char* name, char path[PATH_MAX])
{
	if (!od_store_valid_name(name))
		return false;
	snprintf(path, PATH_MAX, "%s/%s" SUFFIX, directoryOf(user), name);
	return true;
}

static CFDataRef copyFile(const char* path)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	struct stat st;
	CFMutableDataRef data = NULL;

	if (fd == -1)
		return NULL;
	if (fstat(fd, &st) == 0 && st.st_size > 0 && st.st_size < INT_MAX)
	{
		data = CFDataCreateMutable(kCFAllocatorDefault, st.st_size);
		CFDataSetLength(data, st.st_size);
		if (read(fd, CFDataGetMutableBytePtr(data), st.st_size) != st.st_size)
		{
			CFRelease(data);
			data = NULL;
		}
	}
	close(fd);
	return data;
}

CFMutableDictionaryRef od_store_copy(bool user, const char* name)
{
	char path[PATH_MAX];
	CFDataRef data = pathOf(user, name, path) ? copyFile(path) : NULL;
	CFPropertyListRef plist = NULL;

	if (data != NULL)
	{
		plist = CFPropertyListCreateWithData(kCFAllocatorDefault, data, kCFPropertyListMutableContainers, NULL, NULL);
		CFRelease(data);
	}
	if (plist != NULL && CFGetTypeID(plist) == CFDictionaryGetTypeID())
		return (CFMutableDictionaryRef) plist;
	if (plist != NULL)
		CFRelease(plist);
	return CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}

static int makeDirectories(void)
{
	static const char* const directories[] = { "/var/db/dslocal", "/var/db/dslocal/nodes", NODE_DIRECTORY,
		NODE_DIRECTORY "/users", NODE_DIRECTORY "/groups" };

	for (size_t i = 0; i < sizeof(directories) / sizeof(directories[0]); i++)
	{
		if (mkdir(directories[i], 0700) != 0 && errno != EEXIST)
			return errno;
	}
	return 0;
}

int od_store_write(bool user, const char* name, CFDictionaryRef attributes)
{
	char path[PATH_MAX];
	char temporary[PATH_MAX + 8];
	int err;

	if (!pathOf(user, name, path))
		return EINVAL;
	if (CFDictionaryGetCount(attributes) == 0)
		return unlink(path) == 0 || errno == ENOENT ? 0 : errno;

	CFDataRef data = CFPropertyListCreateData(kCFAllocatorDefault, attributes, kCFPropertyListBinaryFormat_v1_0, 0, NULL);
	if (data == NULL)
		return EINVAL;
	err = makeDirectories();
	if (err == 0)
	{
		snprintf(temporary, sizeof(temporary), "%s.XXXXXX", path);
		int fd = mkstemp(temporary); // with mode 0600
		if (fd == -1)
			err = errno;
		else
		{
			errno = 0;
			if (write(fd, CFDataGetBytePtr(data), CFDataGetLength(data)) != CFDataGetLength(data) || fsync(fd) != 0)
				err = errno ? errno : EIO;
			close(fd);
			if (err == 0 && rename(temporary, path) != 0)
				err = errno;
			if (err != 0)
				unlink(temporary);
		}
	}
	CFRelease(data);
	return err;
}

CFArrayRef od_store_copy_names(bool user)
{
	CFMutableArrayRef names = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
	DIR* directory = opendir(directoryOf(user));
	struct dirent* entry;

	while (directory != NULL && (entry = readdir(directory)) != NULL)
	{
		size_t length = strlen(entry->d_name);
		if (entry->d_name[0] == '.' || length <= strlen(SUFFIX) || strcmp(entry->d_name + length - strlen(SUFFIX), SUFFIX) != 0)
			continue;
		CFStringRef name = CFStringCreateWithBytes(kCFAllocatorDefault, (const UInt8*) entry->d_name, length - strlen(SUFFIX),
				kCFStringEncodingUTF8, false);
		if (name != NULL)
		{
			CFArrayAppendValue(names, name);
			CFRelease(name);
		}
	}
	if (directory != NULL)
		closedir(directory);
	return names;
}

int od_store_lock(void)
{
	int err = makeDirectories();
	if (err != 0)
	{
		errno = err;
		return -1;
	}
	int fd = open(NODE_DIRECTORY "/.lock", O_RDWR | O_CREAT | O_CLOEXEC, 0600);
	while (fd != -1 && flock(fd, LOCK_EX) != 0)
	{
		if (errno == EINTR)
			continue;
		err = errno;
		close(fd);
		errno = err;
		return -1;
	}
	return fd;
}

void od_store_unlock(int lock)
{
	close(lock);
}

void od_store_default_uuid(bool user, uint32_t id, uuid_t uuid)
{
	static const uuid_t prefixes[] = {
		{ 0xab, 0xcd, 0xef, 0xab, 0xcd, 0xef, 0xab, 0xcd, 0xef, 0xab, 0xcd, 0xef, 0, 0, 0, 0 },
		{ 0xff, 0xff, 0xee, 0xee, 0xdd, 0xdd, 0xcc, 0xcc, 0xbb, 0xbb, 0xaa, 0xaa, 0, 0, 0, 0 },
	};
	uint32_t networkOrder = htonl(id);

	uuid_copy(uuid, prefixes[user]);
	memcpy(&uuid[sizeof(uuid_t) - sizeof(networkOrder)], &networkOrder, sizeof(networkOrder));
}

bool od_store_copy_uuid(bool user, const char* name, uuid_t uuid)
{
	CFDictionaryRef attributes = od_store_copy(user, name);
	CFTypeRef values = CFDictionaryGetValue(attributes, OD_STORE_GUID);
	uuid_string_t text;
	bool found = values != NULL && CFGetTypeID(values) == CFArrayGetTypeID() && CFArrayGetCount(values) > 0
		&& CFGetTypeID(CFArrayGetValueAtIndex(values, 0)) == CFStringGetTypeID()
		&& CFStringGetCString(CFArrayGetValueAtIndex(values, 0), text, sizeof(text), kCFStringEncodingUTF8)
		&& uuid_parse(text, uuid) == 0;

	CFRelease(attributes);
	return found;
}

char* od_store_name_of_uuid(bool user, const uuid_t uuid)
{
	CFArrayRef names = od_store_copy_names(user);
	char* found = NULL;

	for (CFIndex i = 0; i < CFArrayGetCount(names) && found == NULL; i++)
	{
		char name[NAME_MAX + 1];
		uuid_t candidate;

		if (CFStringGetCString(CFArrayGetValueAtIndex(names, i), name, sizeof(name), kCFStringEncodingUTF8)
			&& od_store_copy_uuid(user, name, candidate) && uuid_compare(candidate, uuid) == 0)
			found = strdup(name);
	}
	CFRelease(names);
	return found;
}
