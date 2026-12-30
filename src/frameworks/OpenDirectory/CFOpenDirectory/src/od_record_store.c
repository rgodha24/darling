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
#include <CommonCrypto/CommonCrypto.h>
#include <CommonCrypto/CommonKeyDerivation.h>
#include <CommonCrypto/CommonRandom.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define NODE_DIRECTORY "/var/db/dslocal/nodes/Default"
#define SUFFIX ".plist"
#define SHADOW_HASH CFSTR("dsAttrTypeNative:ShadowHashData")
#define SHADOW_HASH_TYPE CFSTR("SALTED-SHA512-PBKDF2")

static const char* directoryOf(bool user)
{
	return user ? NODE_DIRECTORY "/users" : NODE_DIRECTORY "/groups";
}

bool od_store_valid_name(const char* name)
{
	return name != NULL && name[0] != '\0' && name[0] != '.' && strpbrk(name, "/:\n\r") == NULL
		&& strstr(name, "..") == NULL
		&& strlen(name) + sizeof(SUFFIX ".XXXXXX") <= NAME_MAX;
}

static bool pathOf(bool user, const char* name, char path[PATH_MAX])
{
	if (!od_store_valid_name(name))
		return false;
	snprintf(path, PATH_MAX, "%s/%s" SUFFIX, directoryOf(user), name);
	return true;
}

bool od_store_attribute_is_private(CFStringRef key)
{
	return CFEqual(key, CFSTR("dsAttrTypeNative:ShadowHashData"))
		|| CFEqual(key, CFSTR("dsAttrTypeNative:KerberosKeys"))
		|| CFEqual(key, CFSTR("dsAttrTypeNative:HeimdalSRPKey"))
		|| CFEqual(key, CFSTR("dsAttrTypeStandard:AuthenticationAuthority"))
		|| CFEqual(key, CFSTR("dsAttrTypeNative:AuthenticationAuthority"));
}

static void copyPublicAttribute(const void* key, const void* value, void* context)
{
	if (CFGetTypeID(key) == CFStringGetTypeID() && CFGetTypeID(value) == CFArrayGetTypeID()
		&& !od_store_attribute_is_private(key))
		CFDictionarySetValue(context, key, value);
}

CFMutableDictionaryRef od_store_public_copy(CFDictionaryRef attributes)
{
	CFMutableDictionaryRef result = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
		&kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	if (attributes != NULL)
		CFDictionaryApplyFunction(attributes, copyPublicAttribute, result);
	return result;
}

static CFDataRef copyFile(const char* path, int* error)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	struct stat st;
	CFMutableDataRef data = NULL;

	*error = 0;
	if (fd == -1)
	{
		*error = errno;
		return NULL;
	}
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

static CFMutableDictionaryRef copyFromData(CFDataRef data)
{
	CFPropertyListRef plist = NULL;

	if (data != NULL)
		plist = CFPropertyListCreateWithData(kCFAllocatorDefault, data, kCFPropertyListMutableContainers, NULL, NULL);
	if (plist != NULL && CFGetTypeID(plist) == CFDictionaryGetTypeID())
		return (CFMutableDictionaryRef) plist;
	if (plist != NULL)
		CFRelease(plist);
	return CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}

CFMutableDictionaryRef od_store_copy_raw(bool user, const char* name)
{
	char path[PATH_MAX];
	int error;
	CFDataRef data = pathOf(user, name, path) ? copyFile(path, &error) : NULL;
	CFMutableDictionaryRef result = copyFromData(data);
	if (data != NULL)
		CFRelease(data);
	return result;
}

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

static CFDataRef runHelper(char* const argv[], const char* input, size_t inputLength, int* result)
{
	int inputPipe[2], outputPipe[2];
	pid_t pid;
	CFMutableDataRef output;

	*result = -1;
	if (pipe(inputPipe) != 0)
		return NULL;
	if (pipe(outputPipe) != 0)
	{
		close(inputPipe[0]);
		close(inputPipe[1]);
		return NULL;
	}
	pid = fork();
	if (pid == -1)
	{
		close(inputPipe[0]);
		close(inputPipe[1]);
		close(outputPipe[0]);
		close(outputPipe[1]);
		return NULL;
	}
	if (pid == 0)
	{
		char* const environment[] = { "PATH=/usr/bin:/bin", NULL };
		int null = open("/dev/null", O_WRONLY);

		dup2(inputPipe[0], STDIN_FILENO);
		dup2(outputPipe[1], STDOUT_FILENO);
		if (null != -1)
			dup2(null, STDERR_FILENO);
		close(inputPipe[0]);
		close(inputPipe[1]);
		close(outputPipe[0]);
		close(outputPipe[1]);
		if (null > STDERR_FILENO)
			close(null);
		closeOtherFds(STDERR_FILENO + 1);
		chdir("/");
		execve(OD_STORE_HELPER, argv, environment);
		_exit(127);
	}
	close(inputPipe[0]);
	close(outputPipe[1]);
	fcntl(inputPipe[1], F_SETNOSIGPIPE, 1); // the helper may end before it has read the password
	if (inputLength > 0)
	{
		size_t written = 0;
		while (written < inputLength)
		{
			ssize_t n = write(inputPipe[1], input + written, inputLength - written);
			if (n <= 0)
				break;
			written += (size_t) n;
		}
	}
	close(inputPipe[1]);
	output = CFDataCreateMutable(kCFAllocatorDefault, 0);
	for (;;)
	{
		unsigned char buffer[4096];
		ssize_t n = read(outputPipe[0], buffer, sizeof(buffer));
		if (n > 0)
		{
			if (CFDataGetLength(output) > 4 * 1024 * 1024)
				break;
			CFDataAppendBytes(output, buffer, n);
		}
		else if (n == 0 || errno != EINTR)
			break;
	}
	close(outputPipe[0]);
	int status = 0;
	while (waitpid(pid, &status, 0) == -1 && errno == EINTR)
		;
	if (WIFEXITED(status) && WEXITSTATUS(status) == 0)
		*result = 0;
	if (*result != 0)
	{
		CFRelease(output);
		output = NULL;
	}
	return output;
}

static CFDataRef helperRead(bool user, const char* name)
{
	char* argv[] = { "od_record_helper", "read", (char*) (user ? "users" : "groups"), (char*) name, NULL };
	CFDataRef output = NULL;
	int result;
	output = runHelper(argv, NULL, 0, &result);
	return output;
}

static CFDataRef helperList(bool user)
{
	char* argv[] = { "od_record_helper", "list", (char*) (user ? "users" : "groups"), NULL };
	int result;
	return runHelper(argv, NULL, 0, &result);
}

CFMutableDictionaryRef od_store_copy(bool user, const char* name)
{
	char path[PATH_MAX];
	int error = 0;
	CFDataRef data = NULL;
	CFMutableDictionaryRef result;

	if (!pathOf(user, name, path))
		return copyFromData(NULL);
	data = copyFile(path, &error);
	if (data == NULL && error == EACCES && geteuid() != 0)
		data = helperRead(user, name);
	result = copyFromData(data);
	if (data != NULL)
		CFRelease(data);
	if (geteuid() != 0)
	{
		CFMutableDictionaryRef publicCopy = od_store_public_copy(result);
		CFRelease(result);
		result = publicCopy;
	}
	return result;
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
		int fd = mkstemp(temporary);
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

	if (directory == NULL && errno == EACCES && geteuid() != 0)
	{
		int result;
		CFDataRef data = helperList(user);
		if (data != NULL)
		{
			const char* bytes = (const char*) CFDataGetBytePtr(data);
			CFIndex length = CFDataGetLength(data);
			CFIndex start = 0;
			(void) result;
			for (CFIndex i = 0; i <= length; i++)
			{
				if (i == length || bytes[i] == '\n')
				{
					if (i > start)
					{
						CFStringRef name = CFStringCreateWithBytes(kCFAllocatorDefault, (const UInt8*) bytes + start,
							i - start, kCFStringEncodingUTF8, false);
						if (name != NULL)
						{
							CFArrayAppendValue(names, name);
							CFRelease(name);
						}
					}
					start = i + 1;
				}
			}
			CFRelease(data);
		}
		return names;
	}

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

static CFDataRef createHash(CFStringRef password, CFDataRef salt, long rounds, CFIndex length)
{
	if (password == NULL)
		return NULL;
	CFIndex capacity = CFStringGetMaximumSizeForEncoding(CFStringGetLength(password), kCFStringEncodingUTF8) + 1;
	char* text = malloc(capacity);
	if (text == NULL)
		return NULL;
	if (!CFStringGetCString(password, text, capacity, kCFStringEncodingUTF8))
	{
		free(text);
		return NULL;
	}
	size_t textLength = strlen(text);
	CFMutableDataRef hash = CFDataCreateMutable(kCFAllocatorDefault, length);
	CFDataSetLength(hash, length);
	bool ok = CCKeyDerivationPBKDF(kCCPBKDF2, text, textLength, CFDataGetBytePtr(salt), CFDataGetLength(salt),
			kCCPRFHmacAlgSHA512, (unsigned) rounds, CFDataGetMutableBytePtr(hash), length) == kCCSuccess;
	memset(text, 0, capacity);
	free(text);
	if (!ok)
	{
		CFRelease(hash);
		return NULL;
	}
	return hash;
}

CFArrayRef od_store_create_shadow_hash(CFStringRef password)
{
	enum { saltLength = 32, hashLength = 128, rounds = 100000 };
	CFMutableDataRef salt = CFDataCreateMutable(kCFAllocatorDefault, saltLength);
	CFDataRef hash = NULL;
	CFArrayRef values = NULL;

	CFDataSetLength(salt, saltLength);
	if (CCRandomGenerateBytes(CFDataGetMutableBytePtr(salt), saltLength) == kCCSuccess)
		hash = createHash(password, salt, rounds, hashLength);
	if (hash != NULL)
	{
		int count = rounds;
		CFNumberRef iterations = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &count);
		const void* keys[] = { CFSTR("entropy"), CFSTR("iterations"), CFSTR("salt") };
		const void* parameters[] = { hash, iterations, salt };
		CFDictionaryRef inner = CFDictionaryCreate(kCFAllocatorDefault, keys, parameters, 3, &kCFTypeDictionaryKeyCallBacks,
				&kCFTypeDictionaryValueCallBacks);
		const void* type = SHADOW_HASH_TYPE;
		CFDictionaryRef outer = CFDictionaryCreate(kCFAllocatorDefault, &type, (const void**) &inner, 1,
				&kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
		CFDataRef data = CFPropertyListCreateData(kCFAllocatorDefault, outer, kCFPropertyListBinaryFormat_v1_0, 0, NULL);
		values = CFArrayCreate(kCFAllocatorDefault, (const void**) &data, 1, &kCFTypeArrayCallBacks);
		CFRelease(data);
		CFRelease(outer);
		CFRelease(inner);
		CFRelease(iterations);
		CFRelease(hash);
	}
	CFRelease(salt);
	return values;
}

static pthread_mutex_t cryptLock = PTHREAD_MUTEX_INITIALIZER;

static bool constantTimeEquals(const char* a, const char* b)
{
	size_t la = strlen(a), lb = strlen(b);
	unsigned char diff = (la != lb);

	for (size_t i = 0; i < la && i < lb; i++)
		diff |= (unsigned char) (a[i] ^ b[i]);
	return diff == 0;
}

static bool verifyShadowHash(CFDictionaryRef stored, const char* password, bool* matches)
{
	CFTypeRef values = CFDictionaryGetValue(stored, SHADOW_HASH);
	CFTypeRef data = values != NULL && CFGetTypeID(values) == CFArrayGetTypeID() && CFArrayGetCount(values) > 0
		? CFArrayGetValueAtIndex(values, 0) : NULL;
	CFPropertyListRef plist = data != NULL && CFGetTypeID(data) == CFDataGetTypeID()
		? CFPropertyListCreateWithData(kCFAllocatorDefault, data, kCFPropertyListImmutable, NULL, NULL) : NULL;
	CFTypeRef parameters = plist != NULL && CFGetTypeID(plist) == CFDictionaryGetTypeID()
		? CFDictionaryGetValue(plist, SHADOW_HASH_TYPE) : NULL;
	bool found = false;

	if (parameters != NULL && CFGetTypeID(parameters) == CFDictionaryGetTypeID())
	{
		CFTypeRef hash = CFDictionaryGetValue(parameters, CFSTR("entropy"));
		CFTypeRef salt = CFDictionaryGetValue(parameters, CFSTR("salt"));
		CFTypeRef iterations = CFDictionaryGetValue(parameters, CFSTR("iterations"));
		int rounds = 0;

		found = hash != NULL && CFGetTypeID(hash) == CFDataGetTypeID() && CFDataGetLength(hash) > 0
			&& salt != NULL && CFGetTypeID(salt) == CFDataGetTypeID()
			&& iterations != NULL && CFGetTypeID(iterations) == CFNumberGetTypeID()
			&& CFNumberGetValue(iterations, kCFNumberIntType, &rounds) && rounds > 0;
		if (found)
		{
			CFStringRef text = CFStringCreateWithCString(kCFAllocatorDefault, password, kCFStringEncodingUTF8);
			CFDataRef computed = text != NULL ? createHash(text, salt, rounds, CFDataGetLength(hash)) : NULL;
			unsigned char difference = computed == NULL;
			for (CFIndex i = 0; computed != NULL && i < CFDataGetLength(hash); i++)
				difference |= CFDataGetBytePtr(hash)[i] ^ CFDataGetBytePtr(computed)[i];
			*matches = difference == 0;
			if (computed != NULL)
				CFRelease(computed);
			if (text != NULL)
				CFRelease(text);
		}
	}
	if (plist != NULL)
		CFRelease(plist);
	return found;
}

int od_store_verify_user(const char* name, const char* password, bool* hasHash)
{
	CFDictionaryRef stored = od_store_copy_raw(true, name);
	bool matches = false;
	bool foundHash = verifyShadowHash(stored, password, &matches);
	bool foundUser = false;

	CFRelease(stored);
	for (size_t size = 4096; size <= 1024 * 1024; size *= 2)
	{
		char* buffer = malloc(size);
		struct passwd pw, *result = NULL;
		int err;

		if (buffer == NULL)
			break;
		err = getpwnam_r(name, &pw, buffer, size, &result);
		if (err == 0 && result != NULL)
		{
			foundUser = true;
			const char* hash = result->pw_passwd;
			if (!foundHash && hash != NULL && strlen(hash) > 2 && hash[0] != '*' && hash[0] != '!')
			{
				foundHash = true;
				pthread_mutex_lock(&cryptLock);
				const char* computed = crypt(password, hash);
				matches = computed != NULL && constantTimeEquals(computed, hash);
				pthread_mutex_unlock(&cryptLock);
			}
		}
		memset(buffer, 0, size);
		free(buffer);
		if (err != ERANGE || size >= 1024 * 1024)
			break;
	}
	if (hasHash != NULL)
		*hasHash = foundHash;
	if (!foundUser)
		return OD_STORE_VERIFY_NO_USER;
	return matches && foundHash ? OD_STORE_VERIFY_RIGHT : OD_STORE_VERIFY_WRONG;
}

int od_store_verify_password(const char* name, const char* password, bool* hasHash)
{
	if (geteuid() == 0)
		return od_store_verify_user(name, password, hasHash);

	char* argv[] = { "od_record_helper", "verify", (char*) name, NULL };
	int result = -1;
	CFDataRef output = runHelper(argv, password, strlen(password), &result);
	int verification = OD_STORE_VERIFY_WRONG;

	if (output != NULL)
	{
		char text[32] = "";
		CFIndex length = CFDataGetLength(output);
		if (length > 0 && length < (CFIndex) sizeof(text))
		{
			memcpy(text, CFDataGetBytePtr(output), length);
			text[length] = '\0';
			if (strcmp(text, "right\n") == 0)
				verification = OD_STORE_VERIFY_RIGHT;
			else if (strcmp(text, "no such user\n") == 0)
				verification = OD_STORE_VERIFY_NO_USER;
		}
		CFRelease(output);
	}
	if (hasHash != NULL)
		*hasHash = verification != OD_STORE_VERIFY_NO_USER;
	return verification;
}
