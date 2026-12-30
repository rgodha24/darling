/*
 This file is part of Darling.

 Copyright (C) 2026 Lubos Dolezel

 Darling is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.
*/

#include "od_record_store.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

extern char** environ;
extern int __darling_assume_ids(unsigned int uid, unsigned int gid);

static void closeOtherFds(int first)
{
	struct rlimit limit;
	int maximum = 1024;
	for (int fd = first; fd < maximum; fd++)
		close(fd);
	if (getrlimit(RLIMIT_NOFILE, &limit) == 0 && limit.rlim_cur > (rlim_t) maximum)
	{
		rlim_t end = limit.rlim_cur < 65536 ? limit.rlim_cur : 65536;
		for (int fd = maximum; (rlim_t) fd < end; fd++)
			close(fd);
	}
}

static bool validName(const char* name)
{
	return od_store_valid_name(name) && strstr(name, "..") == NULL && name[0] != '.';
}

static bool recordType(const char* type, bool* user)
{
	if (strcmp(type, "users") == 0)
	{
		*user = true;
		return true;
	}
	if (strcmp(type, "groups") == 0)
	{
		*user = false;
		return true;
	}
	return false;
}

static bool writeAll(int fd, const void* data, size_t length)
{
	const char* bytes = data;
	while (length > 0)
	{
		ssize_t n = write(fd, bytes, length);
		if (n < 0 && errno == EINTR)
			continue;
		if (n <= 0)
			return false;
		bytes += n;
		length -= (size_t) n;
	}
	return true;
}

static char* readPassword(size_t* length)
{
	size_t capacity = 256, used = 0;
	char* buffer = malloc(capacity);
	if (buffer == NULL)
		return NULL;
	for (;;)
	{
		if (used == capacity)
		{
			if (capacity >= 4096)
			{
				memset(buffer, 0, capacity);
				free(buffer);
				return NULL;
			}
			char* grown = realloc(buffer, capacity * 2);
			if (grown == NULL)
			{
				memset(buffer, 0, capacity);
				free(buffer);
				return NULL;
			}
			buffer = grown;
			capacity *= 2;
		}
		ssize_t n = read(STDIN_FILENO, buffer + used, capacity - used);
		if (n < 0 && errno == EINTR)
			continue;
		if (n < 0)
		{
			memset(buffer, 0, capacity);
			free(buffer);
			return NULL;
		}
		if (n == 0)
			break;
		if (memchr(buffer + used, '\0', (size_t) n) != NULL)
		{
			memset(buffer, 0, capacity);
			free(buffer);
			return NULL;
		}
		used += (size_t) n;
	}
	char* terminated = realloc(buffer, used + 1);
	if (terminated == NULL)
	{
		memset(buffer, 0, capacity);
		free(buffer);
		return NULL;
	}
	terminated[used] = '\0';
	*length = used;
	return terminated;
}

int main(int argc, char** argv)
{
	for (char** entry = environ; entry != NULL && *entry != NULL; entry++)
	{
		if (strncmp(*entry, "DYLD_", 5) == 0 || strncmp(*entry, "LD_LIBRARY_PATH=", 16) == 0)
			return 126;
	}
	chdir("/");
	umask(077);
	closeOtherFds(3);

	uid_t caller = getuid();
	if (__darling_assume_ids(0, getegid()) != 0 || setreuid(caller, 0) != 0)
		return 1;

	if (argc == 4 && strcmp(argv[1], "read") == 0)
	{
		bool user;
		if (!recordType(argv[2], &user) || !validName(argv[3]))
			return 2;
		CFMutableDictionaryRef stored = od_store_copy_raw(user, argv[3]);
		CFMutableDictionaryRef publicRecord = od_store_public_copy(stored);
		CFDataRef data = CFPropertyListCreateData(kCFAllocatorDefault, publicRecord, kCFPropertyListBinaryFormat_v1_0, 0, NULL);
		bool ok = data != NULL && writeAll(STDOUT_FILENO, CFDataGetBytePtr(data), CFDataGetLength(data));
		if (data != NULL)
			CFRelease(data);
		CFRelease(publicRecord);
		CFRelease(stored);
		return ok ? 0 : 1;
	}
	if (argc == 3 && strcmp(argv[1], "list") == 0)
	{
		bool user;
		if (!recordType(argv[2], &user))
			return 2;
		CFArrayRef names = od_store_copy_names(user);
		bool ok = true;
		for (CFIndex i = 0; i < CFArrayGetCount(names) && ok; i++)
		{
			char name[NAME_MAX + 1];
			if (!CFStringGetCString(CFArrayGetValueAtIndex(names, i), name, sizeof(name), kCFStringEncodingUTF8)
				|| !writeAll(STDOUT_FILENO, name, strlen(name)) || !writeAll(STDOUT_FILENO, "\n", 1))
				ok = false;
		}
		CFRelease(names);
		return ok ? 0 : 1;
	}
	if (argc == 3 && strcmp(argv[1], "verify") == 0)
	{
		if (!validName(argv[2]))
			return 2;
		size_t length;
		char* password = readPassword(&length);
		if (password == NULL)
			return 2;
		int result = od_store_verify_user(argv[2], password, NULL);
		memset(password, 0, length);
		free(password);
		const char* response;
		if (result == OD_STORE_VERIFY_RIGHT)
			response = "right\n";
		else if (result == OD_STORE_VERIFY_NO_USER)
			response = "no such user\n";
		else
		{
			struct timespec pause = { .tv_sec = 0, .tv_nsec = 250000000 };
			while (nanosleep(&pause, &pause) != 0 && errno == EINTR)
				;
			response = "wrong\n";
		}
		return writeAll(STDOUT_FILENO, response, strlen(response)) ? 0 : 1;
	}
	return 2;
}
