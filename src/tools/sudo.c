/*
 This file is part of Darling.

 Copyright (C) 2019 Lubos Dolezel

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

#include <stdlib.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <errno.h>
#include <ctype.h>
#include <getopt.h>
#include <limits.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <paths.h>
#include <pwd.h>
#include <grp.h>

extern char **environ;

struct sudo_request
{
	unsigned int target_uid;
	unsigned int target_gid;
	int list_mode;
	int login; /* -i */
	int shell; /* -s */
	int set_home; /* -H */
	int preserve_env; /* -E */
	char *preserve_names; /* --preserve-env=names, separated by commas */
	const char *caller_shell;
	const char *directory; /* -D */
	char **command_argv;
	char **env_assignments;
};

/* libsystem_kernel: setuid() alone can't do this, as there is no set-user-ID bit for this program. */
extern int __darling_assume_ids(uid_t uid, gid_t gid);

static int parse_arguments(int argc, char **argv, char **env_assignments,
	struct sudo_request *request);
static int print_usage(void);

static int parse_numeric_id(const char *value, unsigned int *id)
{
	char *end;
	unsigned long number;

	if (*value < '0' || *value > '9')
		return 1;
	errno = 0;
	number = strtoul(value, &end, 10);
	if (errno == ERANGE || *end != '\0' || number > UINT_MAX)
		return 1;
	*id = (unsigned int)number;
	return 0;
}

/* sudo(8) names the target user or group by name, or by numeric ID after '#'.
 * A bare number is accepted as an ID too, as Darling's sudo always did. */
static int parse_account(const char *value, int is_user, unsigned int *id)
{
	if (value[0] == '#')
		return parse_numeric_id(value + 1, id);
	if (!parse_numeric_id(value, id))
		return 0;
	if (!value[0])
		return 1;
	if (is_user)
	{
		struct passwd *user = getpwnam(value);
		if (!user)
			return 1;
		*id = user->pw_uid;
	}
	else
	{
		struct group *group = getgrnam(value);
		if (!group)
			return 1;
		*id = group->gr_gid;
	}
	return 0;
}

static int apply_env_assignments(char **env_assignments)
{
	for (; *env_assignments; env_assignments++)
	{
		char *equals = strchr(*env_assignments, '=');
		int result;

		*equals = '\0';
		result = setenv(*env_assignments, equals + 1, 1);
		*equals = '=';
		if (result != 0)
		{
			perror("Setting sudo environment failed");
			return 1;
		}
	}
	return 0;
}

/* The variables that reach the command without -E: those of sudo's own list (initial_keepenv_table and
 * initial_checkenv_table in plugins/sudoers/env.c) and of the /etc/sudoers that macOS comes with, in Apple's published
 * sudo. LC_* stands for all with that prefix. The last two are Darling's own. */
static const char *const kept_variables[] = {
	"COLORS", "DISPLAY", "HOSTNAME", "KRB5CCNAME", "LS_COLORS", "PATH", "PS1", "PS2", "XAUTHORITY", "XAUTHORIZATION",
	"XDG_CURRENT_DESKTOP", "BLOCKSIZE", "COLORFGBG", "__CF_USER_TEXT_ENCODING", "CHARSET", "LINES", "COLUMNS", "LSCOLORS",
	"SSH_AUTH_SOCK", "TZ", "EDITOR", "VISUAL", "HOME", "MAIL", "__darling_*", "__mldr_*",
};

/* These only with a value that cannot be a path or a format: no '/' and no '%'. */
static const char *const checked_variables[] = {
	"COLORTERM", "LANG", "LANGUAGE", "LC_*", "LINGUAS", "TERM",
};

static int name_matches(const char *pattern, const char *name, size_t length)
{
	size_t pattern_length = strlen(pattern);

	if (pattern[pattern_length - 1] == '*')
		return length >= pattern_length - 1 && !strncmp(pattern, name, pattern_length - 1);
	return length == pattern_length && !strncmp(pattern, name, length);
}

static int keeps_variable(const struct sudo_request *request, const char *name, size_t length, const char *value)
{
	for (const char *listed = request->preserve_names; listed && *listed; )
	{
		size_t listed_length = strcspn(listed, ",");
		if (listed_length == length && !strncmp(listed, name, length))
			return 1;
		listed += listed_length + (listed[listed_length] == ',');
	}
	for (size_t i = 0; i < sizeof(checked_variables) / sizeof(checked_variables[0]); i++)
	{
		if (name_matches(checked_variables[i], name, length))
			return !strpbrk(value, "/%");
	}
	for (size_t i = 0; i < sizeof(kept_variables) / sizeof(kept_variables[0]); i++)
	{
		if (name_matches(kept_variables[i], name, length))
			return 1;
	}
	return 0;
}

/* The env_reset of sudoers(5), which is on by default. */
static void reset_environment(const struct sudo_request *request)
{
	char **out = environ;

	for (char **in = environ; *in; in++)
	{
		const char *equals = strchr(*in, '=');
		if (equals && keeps_variable(request, *in, equals - *in, equals + 1))
			*out++ = *in;
	}
	*out = NULL;
}

static int is_executable_file(const char *path)
{
	struct stat status;

	/* Directories can pass access(X_OK), but cannot be listed as commands. */
	return stat(path, &status) == 0 && S_ISREG(status.st_mode) &&
		access(path, X_OK) == 0;
}

/*
 * Find an accessible command path for listing. PATH component handling
 * follows Darling libc's execvPe().
 *
 * TODO: Move PATH iteration and candidate construction into a shared Darling
 * libc component used by execvPe() and sudo -l. Keep access checks here and
 * execution/error handling in execvPe().
 * Reference:
 * https://github.com/darlinghq/darling-Libc/blob/9f761b94f48513692bb0dd7c30b948ceb7bd6843/gen/FreeBSD/exec.c
 *
 * Returns 0 when resolved, 1 when not found, and -1 on allocation failure.
 */
static int find_command_path(const char *command, const char *lookup_path,
	char *resolved_path, size_t resolved_path_size)
{
	char *path_copy, *path_entry, *directory;
	size_t command_len;

	if (!command[0])
		return 1;

	command_len = strlen(command);
	if (strchr(command, '/'))
	{
		if (command_len >= resolved_path_size)
			return 1;
		memcpy(resolved_path, command, command_len + 1);
		return is_executable_file(resolved_path) ? 0 : 1;
	}

	path_copy = strdup(lookup_path);
	if (!path_copy)
		return -1;

	path_entry = path_copy;
	while ((directory = strsep(&path_entry, ":")) != NULL)
	{
		size_t directory_len, prefix_len;
		int add_slash;

		/* Match execvPe(): an empty component means the current directory. */
		if (!directory[0])
			directory = ".";
		directory_len = strlen(directory);
		add_slash = directory[directory_len - 1] != '/';

		if (directory_len >= resolved_path_size ||
			(add_slash && directory_len == resolved_path_size - 1))
			continue;
		prefix_len = directory_len + add_slash;
		if (command_len >= resolved_path_size - prefix_len)
			continue;

		memcpy(resolved_path, directory, directory_len);
		if (add_slash)
			resolved_path[directory_len] = '/';
		memcpy(resolved_path + prefix_len, command, command_len + 1);

		if (is_executable_file(resolved_path))
		{
			free(path_copy);
			return 0;
		}
	}

	free(path_copy);
	return 1;
}

static int print_command_listing(const char *program_name, char **command_argv,
	const char *lookup_path)
{
	char command_path[MAXPATHLEN];
	int result, i;

	if (!command_argv[0])
	{
		printf("List mode without command not supported yet.\n");
		return EXIT_SUCCESS;
	}

	/* Resolve the command without modifying the saved lookup PATH. */
	result = find_command_path(command_argv[0], lookup_path,
		command_path, sizeof(command_path));
	if (result < 0)
	{
		perror("Resolving sudo command failed");
		return EXIT_FAILURE;
	}
	if (result > 0)
	{
		fprintf(stderr, "%s: %s: command not found\n", program_name, command_argv[0]);
		return EXIT_FAILURE;
	}

	printf("%s", command_path);
	for (i = 1; command_argv[i]; i++)
		printf(" %s", command_argv[i]);
	putchar('\n');
	return EXIT_SUCCESS;
}

/* The command and its arguments as one line. For `shell -c`, sudo(8) escapes all but letters, digits, '_', '-' and '$'. */
static char *join_command(char **command_argv, int escape)
{
	size_t size = 1;
	char *line, *out;

	for (char **argument = command_argv; *argument; argument++)
		size += 2 * strlen(*argument) + 1;
	line = out = malloc(size);
	if (!line)
		return NULL;
	for (char **argument = command_argv; *argument; argument++)
	{
		if (argument != command_argv)
			*out++ = ' ';
		for (const char *in = *argument; *in; in++)
		{
			if (escape && !isalnum((unsigned char)*in) && !strchr("_-$", *in))
				*out++ = '\\';
			*out++ = *in;
		}
	}
	*out = '\0';
	return line;
}

static int set_id_variable(const char *name, unsigned int id)
{
	char text[16];

	snprintf(text, sizeof(text), "%u", id);
	return setenv(name, text, 1);
}

/* The variables sudo(8) describes for the command: who called, and the target user's own. */
static int set_command_environment(const struct sudo_request *request,
	const struct passwd *caller, const struct passwd *target)
{
	char *command = join_command(request->command_argv, 0);
	int failed = !command;

	if (request->command_argv[0])
		failed = failed || setenv("SUDO_COMMAND", command, 1);
	free(command);
	failed = failed || set_id_variable("SUDO_UID", getuid()) || set_id_variable("SUDO_GID", getgid());
	if (caller)
		failed = failed || setenv("SUDO_USER", caller->pw_name, 1);
	if (target && (!request->preserve_env || request->login))
		failed = failed || setenv("USER", target->pw_name, 1) || setenv("LOGNAME", target->pw_name, 1);
	if (target && (request->set_home || request->login))
		failed = failed || setenv("HOME", target->pw_dir, 1);
	if (target && (request->login || !request->preserve_env))
		failed = failed || setenv("SHELL", target->pw_shell, 1);
	if (failed)
		perror("Setting sudo environment failed");
	return failed;
}

/* Runs the shell of -i or -s, with the command if there is one. */
static void execute_shell(const struct sudo_request *request, const struct passwd *target)
{
	const char *shell = request->shell ? request->caller_shell : NULL;
	char *arguments[4] = {NULL};
	const char *base;

	if (!shell || !shell[0])
		shell = target && target->pw_shell && target->pw_shell[0] ? target->pw_shell : _PATH_BSHELL;
	base = strrchr(shell, '/');
	base = base ? base + 1 : shell;
	arguments[0] = malloc(strlen(base) + 2);
	if (!arguments[0])
		return;
	/* The leading dash is what makes it a login shell. */
	strcpy(arguments[0], request->login ? "-" : "");
	strcat(arguments[0], base);
	if (request->command_argv[0])
	{
		arguments[1] = "-c";
		arguments[2] = join_command(request->command_argv, 1);
		if (!arguments[2])
			return;
	}
	execv(shell, arguments);
}

static struct passwd *copy_account(uid_t uid)
{
	static struct passwd copies[2];
	static int used;
	struct passwd *account = getpwuid(uid);
	struct passwd *copy = &copies[used];

	if (!account)
		return NULL;
	copy->pw_name = strdup(account->pw_name);
	copy->pw_dir = strdup(account->pw_dir);
	copy->pw_shell = strdup(account->pw_shell);
	if (!copy->pw_name || !copy->pw_dir || !copy->pw_shell)
		return NULL;
	used++;
	return copy;
}

static int execute_sudo_request(const char *program_name,
	const struct sudo_request *request, char *lookup_path)
{
	struct passwd *caller = NULL, *target = NULL;

	if (!request->list_mode)
	{
		caller = copy_account(getuid());
		target = copy_account(request->target_uid);
		if (!request->preserve_env)
			reset_environment(request);
		if (set_command_environment(request, caller, target) ||
			apply_env_assignments(request->env_assignments))
			return EXIT_FAILURE;
	}

	if (__darling_assume_ids(request->target_uid, request->target_gid) != 0)
	{
		perror(program_name);
		return EXIT_FAILURE;
	}

	if (request->list_mode)
		return print_command_listing(program_name, request->command_argv, lookup_path);
	if (request->login && target && chdir(target->pw_dir) != 0)
		fprintf(stderr, "%s: unable to change directory to %s: %s\n", program_name, target->pw_dir, strerror(errno));
	if (request->directory && chdir(request->directory) != 0)
	{
		perror(request->directory);
		return EXIT_FAILURE;
	}
	if (request->login || request->shell)
	{
		execute_shell(request, target);
		perror("Running the shell failed");
		return EXIT_FAILURE;
	}
	if (!request->command_argv[0])
		return EXIT_SUCCESS;

	/* Command assignments change the child environment, not lookup. */
	execvP(request->command_argv[0], lookup_path, request->command_argv);
	perror("Running sudo failed");
	return EXIT_FAILURE;
}

int main(int argc, char **argv)
{
	const char *inherited_path = getenv("PATH");
	char *lookup_path = strdup(inherited_path ? inherited_path : _PATH_DEFPATH);
	char **env_assignments = calloc(argc, sizeof(*env_assignments));
	struct sudo_request request;
	int status = EXIT_FAILURE;

	if (!lookup_path || !env_assignments)
		perror("Preparing sudo environment failed");
	else if (!parse_arguments(argc, argv, env_assignments, &request))
		status = execute_sudo_request(argv[0], &request, lookup_path);

	free(env_assignments);
	free(lookup_path);
	return status;
}

/* The request borrows argv and the caller's argc-sized env_assignments buffer.
 * Parsing does not change the arguments, environment, or process identity.
 * The assignment buffer is scratch until parsing succeeds; only a successful
 * parse writes the request. Errors and usage are printed to stderr. */
static int parse_arguments(int argc, char **argv, char **env_assignments,
	struct sudo_request *request)
{
	struct sudo_request parsed_request = {0};
	unsigned int assignment_count = 0;
	int uid_given = 0, gid_given = 0;
	int argument_index;

	enum { OPTION_HELP = 256, OPTION_PRESERVE_ENV };
	static const struct option long_options[] = {
		{"askpass", no_argument, NULL, 'A'},
		{"chdir", required_argument, NULL, 'D'},
		{"group", required_argument, NULL, 'g'},
		{"help", no_argument, NULL, OPTION_HELP},
		{"list", no_argument, NULL, 'l'},
		{"login", no_argument, NULL, 'i'},
		{"no-update", no_argument, NULL, 'N'},
		{"non-interactive", no_argument, NULL, 'n'},
		{"preserve-env", optional_argument, NULL, OPTION_PRESERVE_ENV},
		{"preserve-groups", no_argument, NULL, 'P'},
		{"prompt", required_argument, NULL, 'p'},
		{"remove-timestamp", no_argument, NULL, 'K'},
		{"reset-timestamp", no_argument, NULL, 'k'},
		{"set-home", no_argument, NULL, 'H'},
		{"shell", no_argument, NULL, 's'},
		{"stdin", no_argument, NULL, 'S'},
		{"user", required_argument, NULL, 'u'},
		{"validate", no_argument, NULL, 'v'},
		{NULL, 0, NULL, 0}
	};

#ifdef __APPLE__
	optreset = 1;
	optind = 1;
#else
	optind = 0;
#endif
	for (;;)
	{
		int previous = optind;
		int option = getopt_long(argc, argv, "+AD:Eg:hHiKklNnPp:Ssu:v", long_options, NULL);

		switch (option)
		{
		case 'u':
		case 'g':
			if (parse_account(optarg, option == 'u',
				option == 'u' ? &parsed_request.target_uid : &parsed_request.target_gid))
			{
				fprintf(stderr, "-%c requires a known %s name or a numeric ID\n", option,
					option == 'u' ? "user" : "group");
				return 1;
			}
			if (option == 'u')
				uid_given = 1;
			else
				gid_given = 1;
			continue;
		case 'l':
			parsed_request.list_mode = 1;
			continue;
		case 'i':
			parsed_request.login = 1;
			continue;
		case 's':
			parsed_request.shell = 1;
			continue;
		case 'H':
			parsed_request.set_home = 1;
			continue;
		case 'D':
			parsed_request.directory = optarg;
			continue;
		case 'E':
		case OPTION_PRESERVE_ENV:
			/* All of the environment, without a list of names, includes USER and LOGNAME. */
			if (option == 'E' || !optarg)
				parsed_request.preserve_env = 1;
			else
				parsed_request.preserve_names = optarg;
			continue;
		case 'A': case 'K': case 'k': case 'N': case 'n': case 'P': case 'p': case 'S': case 'v':
			/* No password is ever asked for, and no group is dropped. */
			continue;
		case 'h':
		case OPTION_HELP:
		case '?':
			return print_usage();
		}

		/* The end of the options: the command, "--", or an assignment, which more options can follow. */
		argument_index = optind;
		if (argument_index > (previous ? previous : 1) || argument_index == argc)
			break;

		char *equals = strchr(argv[argument_index], '=');
		char *slash = strchr(argv[argument_index], '/');

		/* An '=' in a command path is part of the command. */
		if (!equals || (slash && slash < equals))
			break;
		if (equals == argv[argument_index])
		{
			fprintf(stderr, "Environment assignment requires a name\n");
			return 1;
		}
		env_assignments[assignment_count++] = argv[argument_index];
		optind++;
	}
	if (parsed_request.login && parsed_request.shell)
	{
		fprintf(stderr, "-i and -s cannot be used together\n");
		return 1;
	}
	if (assignment_count && argument_index == argc && !parsed_request.login && !parsed_request.shell)
		return print_usage();
	env_assignments[assignment_count] = NULL;
	/* Without -g the command runs with the target user's primary group. */
	if (uid_given && !gid_given)
	{
		struct passwd *user = getpwuid(parsed_request.target_uid);
		if (user)
			parsed_request.target_gid = user->pw_gid;
	}
	parsed_request.caller_shell = getenv("SHELL");
	parsed_request.env_assignments = env_assignments;
	parsed_request.command_argv = &argv[argument_index];
	*request = parsed_request;
	return 0;
}

static int print_usage(void)
{
	fprintf(stderr, "This is a fake 'sudo' implementation, intended for use in Darling.\n"
				"Processes will think they are run as UID/GID 0, but they are still run as your original UID/GID.\n"
				"One purpose of this program is to convince some tools that they can write into '/'.\n"
				"Another is to enable you to talk to certain system daemons.\n"
				"\nUsage:\n"
				"  sudo [-EHnS] [-D directory] [-g group|#GID] [-u user|#UID] [NAME=value ...] [--] COMMAND [ARG ...]\n"
				"  sudo [-EHnS] [-u user|#UID] -i | -s [--] [COMMAND [ARG ...]]\n"
				"  sudo -l [--] COMMAND [ARG ...]\n");
	return 1;
}
