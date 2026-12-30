/* sysadminctl(8): the options that manage local accounts. */
#include <CFOpenDirectory/CFOpenDirectory.h>
#include <CoreFoundation/CoreFoundation.h>
#include <errno.h>
#include <pwd.h>
#include <removefile.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "homedir.h"

/* libsystem_kernel: takes on ids as a program with a set-user-ID bit does */
extern int __darling_assume_ids(uid_t uid, gid_t gid);

#define FIRST_PERSON 501
#define STAFF 20

enum { ADD_USER, DELETE_USER, RESET_PASSWORD, NEW_PASSWORD, OLD_PASSWORD, PASSWORD_HINT, FULL_NAME, USER_ID, GROUP_ID, SHELL,
	PASSWORD, HINT, HOME, PICTURE, ADMIN_USER, ADMIN_PASSWORD, ADMIN, ROLE_ACCOUNT, SECURE, KEEP_HOME, OPTION_COUNT };

static const struct
{
	const char* name;
	bool has_value;
} options[OPTION_COUNT] = {
	[ADD_USER] = { "-addUser", true },
	[DELETE_USER] = { "-deleteUser", true },
	[RESET_PASSWORD] = { "-resetPasswordFor", true },
	[NEW_PASSWORD] = { "-newPassword", true },
	[OLD_PASSWORD] = { "-oldPassword", true },
	[PASSWORD_HINT] = { "-passwordHint", true },
	[FULL_NAME] = { "-fullName", true },
	[USER_ID] = { "-UID", true },
	[GROUP_ID] = { "-GID", true },
	[SHELL] = { "-shell", true },
	[PASSWORD] = { "-password", true },
	[HINT] = { "-hint", true },
	[HOME] = { "-home", true },
	[PICTURE] = { "-picture", true },
	[ADMIN_USER] = { "-adminUser", true },
	[ADMIN_PASSWORD] = { "-adminPassword", true },
	[ADMIN] = { "-admin", false },
	[ROLE_ACCOUNT] = { "-roleAccount", false },
	[SECURE] = { "-secure", false },
	[KEEP_HOME] = { "-keepHome", false },
};

static const char* values[OPTION_COUNT];

static void usage(void)
{
	fputs("usage: sysadminctl\n"
		"\t-addUser <user name> [-fullName <full name>] [-UID <user ID>] [-GID <group ID>] [-shell <path to shell>]\n"
		"\t\t[-password <user password>] [-hint <user hint>] [-home <full path to home>] [-admin] [-roleAccount]\n"
		"\t\t[-picture <full path to user image>]\n"
		"\t-deleteUser <user name> [-secure || -keepHome]\n"
		"\t-resetPasswordFor <local user name> -newPassword <new password> [-passwordHint <password hint>]\n"
		"\t-newPassword <new password> -oldPassword <old password> [-passwordHint <password hint>]\n"
		"\tRun as root, or add -adminUser <administrator user name> -adminPassword <administrator password>\n"
		"\tPass '-' instead of a password to be asked for it.\n"
		"\tRole accounts need a name starting with _ and a UID in the 200-400 range.\n", stderr);
	exit(EXIT_FAILURE);
}

static void fail(const char* what, CFErrorRef error)
{
	char text[256] = "";

	if (error != NULL)
	{
		CFStringRef description = CFErrorCopyDescription(error);
		if (description != NULL)
			CFStringGetCString(description, text, sizeof(text), kCFStringEncodingUTF8);
	}
	fprintf(stderr, "sysadminctl: %s%s%s\n", what, text[0] ? ": " : "", text);
	exit(EXIT_FAILURE);
}

static CFStringRef string(const char* text)
{
	CFStringRef result = CFStringCreateWithCString(NULL, text, kCFStringEncodingUTF8);

	if (result == NULL)
		fail("an argument is not UTF-8", NULL);
	return result;
}

static CFStringRef password(int option, const char* prompt)
{
	const char* text = values[option];

	if (text != NULL && strcmp(text, "-") == 0 && (text = getpass(prompt)) == NULL)
		fail("no password was entered", NULL);
	return text != NULL ? string(text) : NULL;
}

static uid_t number(int option, const char* what)
{
	char* end;
	unsigned long result;

	errno = 0;
	result = strtoul(values[option], &end, 10);
	if (values[option][0] < '0' || values[option][0] > '9' || *end != '\0' || errno != 0 || result > INT32_MAX)
		fail(what, NULL);
	return (uid_t) result;
}

static ODNodeRef open_node(void)
{
	CFErrorRef error = NULL;
	ODNodeRef node = ODNodeCreateWithNodeType(NULL, kODSessionDefault, kODNodeTypeLocalNodes, &error);

	if (node == NULL)
		fail("the local directory is not available", error);
	if (values[ADMIN_USER] != NULL)
	{
		CFStringRef secret = password(ADMIN_PASSWORD, "Administrator password:");
		if (secret == NULL)
			fail("-adminUser needs -adminPassword", NULL);
		if (!ODNodeSetCredentials(node, kODRecordTypeUsers, string(values[ADMIN_USER]), secret, &error))
			fail("the administrator could not be authenticated", error);

		ODRecordRef admins = ODNodeCopyRecord(node, kODRecordTypeGroups, CFSTR("admin"), NULL, &error);
		ODRecordRef caller = ODNodeCopyRecord(node, kODRecordTypeUsers, string(values[ADMIN_USER]), NULL, &error);
		if (admins == NULL || caller == NULL || !ODRecordContainsMember(admins, caller, &error))
			fail("-adminUser is not an administrator", error);
		/* The home directories belong to other accounts, which takes root, as macOS has in a daemon. */
		if (__darling_assume_ids(0, 0) != 0)
			fail(strerror(errno), NULL);
	}
	else if (geteuid() != 0)
		fail("this needs root, or -adminUser and -adminPassword", NULL);
	return node;
}

static ODRecordRef find_user(ODNodeRef node, const char* name)
{
	CFErrorRef error = NULL;
	ODRecordRef record = ODNodeCopyRecord(node, kODRecordTypeUsers, string(name), NULL, &error);

	if (record == NULL)
		fail("no such user", error);
	return record;
}

static void set(CFMutableDictionaryRef attributes, CFStringRef key, const char* value)
{
	CFStringRef text = string(value);
	CFArrayRef list = CFArrayCreate(NULL, (const void**) &text, 1, &kCFTypeArrayCallBacks);

	CFDictionarySetValue(attributes, key, list);
	CFRelease(list);
	CFRelease(text);
}

static void set_hint(ODRecordRef record, int option)
{
	CFErrorRef error = NULL;

	if (values[option] != NULL && !ODRecordSetValue(record, kODAttributeTypeAuthenticationHint, string(values[option]), &error))
		fail("the password hint could not be set", error);
}

static void add_user(void)
{
	const char* name = values[ADD_USER];
	const char* home = values[HOME];
	char default_home[1024], user_id[16], group_id[16];
	uid_t uid = FIRST_PERSON;
	gid_t gid = values[GROUP_ID] != NULL ? number(GROUP_ID, "-GID needs a group ID") : STAFF;
	CFErrorRef error = NULL;

	if (getpwnam(name) != NULL)
		fail("a user with this name exists already", NULL);
	if (values[USER_ID] != NULL)
	{
		uid = number(USER_ID, "-UID needs a user ID");
		if (getpwuid(uid) != NULL)
			fail("a user with this ID exists already", NULL);
	}
	else
		while (getpwuid(uid) != NULL)
			uid++;
	if (values[ROLE_ACCOUNT] != NULL && (name[0] != '_' || uid < 200 || uid > 400))
		fail("a role account needs a name starting with _ and a UID in the 200-400 range", NULL);
	if (home == NULL)
	{
		if (snprintf(default_home, sizeof(default_home), "/Users/%s", name) >= (int) sizeof(default_home))
			fail("the name is too long", NULL);
		home = values[ROLE_ACCOUNT] != NULL ? "/var/empty" : default_home;
	}

	ODNodeRef node = open_node();
	CFStringRef secret = password(PASSWORD, "Password:");
	CFMutableDictionaryRef attributes =
		CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);

	snprintf(user_id, sizeof(user_id), "%u", uid);
	snprintf(group_id, sizeof(group_id), "%u", gid);
	set(attributes, kODAttributeTypeUniqueID, user_id);
	set(attributes, kODAttributeTypePrimaryGroupID, group_id);
	set(attributes, kODAttributeTypeFullName, values[FULL_NAME] != NULL ? values[FULL_NAME] : name);
	set(attributes, kODAttributeTypeNFSHomeDirectory, home);
	set(attributes, kODAttributeTypeUserShell, values[SHELL] != NULL ? values[SHELL] : "/bin/zsh");
	if (values[PICTURE] != NULL)
		set(attributes, kODAttributeTypePicture, values[PICTURE]);

	fprintf(stderr, "Creating user record...\nAssigning UID: %s GID: %s\n", user_id, group_id);
	ODRecordRef record = ODNodeCreateRecord(node, kODRecordTypeUsers, string(name), attributes, &error);
	if (record == NULL)
		fail("the user could not be created", error);
	if (secret == NULL)
		fprintf(stderr, "No password was given: the user cannot log in with one.\n");
	else if (!ODRecordChangePassword(record, NULL, secret, &error))
		fail("the password could not be set", error);
	set_hint(record, HINT);
	if (values[ADMIN] != NULL)
	{
		ODRecordRef admin = ODNodeCopyRecord(node, kODRecordTypeGroups, CFSTR("admin"), NULL, &error);
		if (admin == NULL || !ODRecordAddMember(admin, record, &error))
			fail("the user could not be made an administrator", error);
	}

	if (values[ROLE_ACCOUNT] == NULL)
	{
		struct passwd account = { .pw_name = (char*) name, .pw_uid = uid, .pw_gid = gid, .pw_dir = (char*) home };
		fprintf(stderr, "Creating home directory at %s\n", home);
		if (make_home_directory(&account) != 0 && errno != EEXIST)
			fail(strerror(errno), NULL);
	}
}

static void delete_user(void)
{
	const char* name = values[DELETE_USER];
	struct passwd* account = getpwnam(name);
	char* home = account != NULL ? strdup(account->pw_dir) : NULL;
	CFErrorRef error = NULL;
	ODNodeRef node = open_node();

	if (!ODRecordDelete(find_user(node, name), &error))
		fail("the user could not be deleted", error);
	fprintf(stderr, "Deleting record for %s\n", name);

	/* Only a directory of its own under /Users: other accounts share theirs, such as /var/empty. */
	if (values[KEEP_HOME] == NULL && home != NULL && strncmp(home, "/Users/", 7) == 0 && strcmp(home + 7, "Shared") != 0 &&
		home[7] != '\0' && home[7] != '.' && strchr(home + 7, '/') == NULL && access(home, F_OK) == 0)
	{
		fprintf(stderr, "Removing %s's home at %s\n", name, home);
		if (removefile(home, NULL, REMOVEFILE_RECURSIVE | (values[SECURE] != NULL ? REMOVEFILE_SECURE_1_PASS : 0)) != 0)
			fail(strerror(errno), NULL);
	}
	free(home);
}

static void reset_password(void)
{
	CFErrorRef error = NULL;
	ODRecordRef record = find_user(open_node(), values[RESET_PASSWORD]);

	if (values[NEW_PASSWORD] == NULL)
		usage();
	if (!ODRecordChangePassword(record, NULL, password(NEW_PASSWORD, "New password:"), &error))
		fail("the password could not be set", error);
	set_hint(record, PASSWORD_HINT);
}

static void change_password(void)
{
	struct passwd* account = getpwuid(getuid());
	CFErrorRef error = NULL;

	if (account == NULL)
		fail("no such user", NULL);
	ODNodeRef node = ODNodeCreateWithNodeType(NULL, kODSessionDefault, kODNodeTypeLocalNodes, &error);
	if (node == NULL)
		fail("the local directory is not available", error);

	ODRecordRef record = find_user(node, account->pw_name);
	CFStringRef old = password(OLD_PASSWORD, "Old password:");
	if (!ODRecordChangePassword(record, old, password(NEW_PASSWORD, "New password:"), &error))
		fail("the password could not be changed", error);
	set_hint(record, PASSWORD_HINT);
}

int main(int argc, char** argv)
{
	for (int i = 1; i < argc; i++)
	{
		int option = 0;

		while (option < OPTION_COUNT && strcasecmp(argv[i], options[option].name) != 0)
			option++;
		if (option == OPTION_COUNT)
		{
			fprintf(stderr, "sysadminctl: %s is not supported\n", argv[i]);
			usage();
		}
		if (options[option].has_value && ++i == argc)
			usage();
		values[option] = argv[i];
	}

	if (values[ADD_USER] != NULL)
		add_user();
	else if (values[DELETE_USER] != NULL)
		delete_user();
	else if (values[RESET_PASSWORD] != NULL)
		reset_password();
	else if (values[NEW_PASSWORD] != NULL && values[OLD_PASSWORD] != NULL)
		change_password();
	else
		usage();
	return EXIT_SUCCESS;
}
