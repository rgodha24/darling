/* passwd(1): change a local account password. */
#include <CFOpenDirectory/CFOpenDirectory.h>
#include <CoreFoundation/CoreFoundation.h>
#include <errno.h>
#include <pwd.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

extern char** environ;
extern int __darling_assume_ids(uid_t uid, gid_t gid);

static void usage(void)
{
	fprintf(stderr, "usage: passwd [name]\n");
	exit(2);
}

static bool safeEnvironment(void)
{
	for (char** entry = environ; entry != NULL && *entry != NULL; entry++)
	{
		if (strncmp(*entry, "DYLD_", 5) == 0 || strncmp(*entry, "LD_LIBRARY_PATH=", 16) == 0)
			return false;
	}
	return true;
}

static CFStringRef string(const char* text)
{
	return CFStringCreateWithCString(kCFAllocatorDefault, text, kCFStringEncodingUTF8);
}

static char* readSecret(const char* prompt)
{
	char* value = getpass(prompt);
	if (value == NULL)
		return NULL;
	char* copy = strdup(value);
	memset(value, 0, strlen(value));
	return copy;
}

int main(int argc, char** argv)
{
	if (!safeEnvironment())
	{
		fprintf(stderr, "passwd: environment is not safe\n");
		return 1;
	}
	if (argc > 2 || (argc == 2 && argv[1][0] == '-'))
		usage();

	uid_t caller = getuid();
	struct passwd* callerAccount = getpwuid(caller);
	const char* name = argc == 2 ? argv[1] : (callerAccount != NULL ? callerAccount->pw_name : NULL);
	if (name == NULL || name[0] == '\0')
	{
		fprintf(stderr, "passwd: unknown user\n");
		return 1;
	}
	if (caller != 0 && (callerAccount == NULL || strcmp(name, callerAccount->pw_name) != 0))
	{
		fprintf(stderr, "passwd: permission denied\n");
		return 1;
	}

	CFErrorRef error = NULL;
	ODNodeRef node = ODNodeCreateWithNodeType(NULL, kODSessionDefault, kODNodeTypeLocalNodes, &error);
	ODRecordRef record = node != NULL ? ODNodeCopyRecord(node, kODRecordTypeUsers, string(name), NULL, &error) : NULL;
	if (node != NULL)
		CFRelease(node);
	if (record == NULL)
	{
		fprintf(stderr, "passwd: unknown user %s\n", name);
		return 1;
	}

	if (caller != 0)
	{
		char* oldText = readSecret("Old password:");
		if (oldText == NULL)
		{
			CFRelease(record);
			return 1;
		}
		CFStringRef oldPassword = string(oldText);
		memset(oldText, 0, strlen(oldText));
		free(oldText);
		bool valid = oldPassword != NULL && ODRecordVerifyPassword(record, oldPassword, &error);
		if (oldPassword != NULL)
			CFRelease(oldPassword);
		if (!valid)
		{
			fprintf(stderr, "Sorry\n");
			CFRelease(record);
			return 1;
		}
	}

	char* newText = NULL;
	for (;;)
	{
		char* first = readSecret("New password:");
		if (first == NULL)
		{
			fprintf(stderr, "passwd: no password entered\n");
			CFRelease(record);
			return 1;
		}
		if (first[0] == '\0')
		{
			free(first);
			printf("Password unchanged.\n");
			CFRelease(record);
			return 0;
		}
		char* second = readSecret("Retype new password:");
		if (second != NULL && strcmp(first, second) == 0)
		{
			if (second != NULL)
			{
				memset(second, 0, strlen(second));
				free(second);
			}
			newText = first;
			break;
		}
		if (second != NULL)
		{
			memset(second, 0, strlen(second));
			free(second);
		}
		memset(first, 0, strlen(first));
		free(first);
		printf("Mismatch; try again, EOF to quit.\n");
	}

	if (caller != 0 && (__darling_assume_ids(0, getegid()) != 0 || setreuid(caller, 0) != 0))
	{
		fprintf(stderr, "passwd: %s\n", strerror(errno));
		return 1;
	}
	CFStringRef newPassword = string(newText);
	memset(newText, 0, strlen(newText));
	free(newText);
	bool changed = newPassword != NULL && ODRecordChangePassword(record, NULL, newPassword, &error);
	if (newPassword != NULL)
		CFRelease(newPassword);
	CFRelease(record);
	if (!changed)
	{
		fprintf(stderr, "passwd: the password could not be changed\n");
		return 1;
	}
	printf("Password changed.\n");
	return 0;
}
