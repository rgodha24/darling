/* createhomedir(8): makes the home directories of accounts that have none. */
#include <err.h>
#include <errno.h>
#include <pwd.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "homedir.h"

static void usage(void)
{
	fprintf(stderr, "usage: createhomedir [-scbal] [-i filename] [-u username]\n");
	exit(EXIT_FAILURE);
}

/* The accounts of people have ids from 501; `all` leaves the system's own accounts out. */
#define FIRST_PERSON 501

static bool make_home(const struct passwd* account)
{
	struct stat status;

	if (stat(account->pw_dir, &status) == 0)
		return true;
	printf("creating home directory for %s\n", account->pw_name);
	if (make_home_directory(account) != 0)
	{
		warn("%s", account->pw_dir);
		return false;
	}
	printf("created (%s)\n", account->pw_dir);
	return true;
}

static bool make_named_home(const char* name)
{
	struct passwd* account = getpwnam(name);

	if (account == NULL)
	{
		warnx("%s: no such user", name);
		return false;
	}
	return make_home(account);
}

int main(int argc, char** argv)
{
	const char* list = NULL;
	const char* user = NULL;
	bool all = false, ok = true;

	/* -s, -c and -b choose between home directories on a server and on this computer. Every home here is a local path. */
	for (int option; (option = getopt(argc, argv, "scbali:u:")) != -1; )
	{
		switch (option)
		{
			case 's':
			case 'c':
			case 'b':
				break;
			case 'a':
			case 'l':
				all = true;
				break;
			case 'i':
				list = optarg;
				break;
			case 'u':
				user = optarg;
				break;
			default:
				usage();
		}
	}
	if (optind != argc || (!all && list == NULL && user == NULL))
		usage();
	if (geteuid() != 0)
		errx(EXIT_FAILURE, "must be run as root");

	if (user != NULL)
		ok = make_named_home(user);

	if (list != NULL)
	{
		FILE* file = fopen(list, "r");
		char* line = NULL;
		size_t capacity = 0;

		if (file == NULL)
			err(EXIT_FAILURE, "%s", list);
		while (getline(&line, &capacity, file) > 0)
		{
			line[strcspn(line, "\r\n")] = '\0';
			if (line[0] != '\0')
				ok = make_named_home(line) && ok;
		}
		free(line);
		fclose(file);
	}

	if (all)
	{
		setpwent();
		for (struct passwd* account; (account = getpwent()) != NULL; )
			if (account->pw_uid >= FIRST_PERSON && account->pw_uid < (uid_t) -2)
				ok = make_home(account) && ok;
		endpwent();
	}
	return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
