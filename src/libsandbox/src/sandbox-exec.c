/**
 * This file is part of Darling.
 *
 * Copyright (C) 2026 Darling Developers
 *
 * Darling is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Darling is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Darling.  If not, see <http://www.gnu.org/licenses/>.
 */


#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sysexits.h>
#include <unistd.h>

#include "../include/sandbox/sandbox.h"

static void usage(void)
{
	fprintf(stderr,
		"Usage: sandbox-exec [options] command [args]\n"
		"Options:\n"
		"  -f profile-file        Read profile from file.\n"
		"  -n profile-name        Use pre-defined profile.\n"
		"  -p profile-string      Specify profile on the command line.\n"
		"  -D key=value           Set a profile parameter.\n"
		"Exactly one of -f, -n, -p must be specified.\n");
	exit(EX_USAGE);
}

int main(int argc, char** argv)
{
	void* (*compile)(const char*, void*, char**) = NULL;
	const char* source = NULL;
	char* error = NULL;
	void* params = sandbox_create_params();
	int option;

	/* the options end at the command: it has its own */
	while ((option = getopt(argc, argv, "+f:n:p:D:")) != -1) {
		void* (*chosen)(const char*, void*, char**) = NULL;
		char* equals;

		switch (option) {
			case 'f': chosen = sandbox_compile_file; break;
			case 'n': chosen = sandbox_compile_named; break;
			case 'p': chosen = sandbox_compile_string; break;
			case 'D':
				equals = strchr(optarg, '=');
				if (!equals || equals == optarg)
					usage();
				*equals = '\0';
				if (sandbox_set_param(params, optarg, equals + 1) != 0) {
					fprintf(stderr, "sandbox-exec: %s\n", strerror(errno));
					return EX_OSERR;
				}
				*equals = '=';
				continue;
			default: usage();
		}
		if (compile)
			usage();
		compile = chosen;
		source = optarg;
	}
	if (!compile || optind >= argc)
		usage();

	void* profile = compile(source, params, &error);
	if (!profile) {
		fprintf(stderr, "sandbox-exec: %s\n", error ? error : strerror(errno));
		return EX_DATAERR;
	}
	if (sandbox_apply(profile) != 0) {
		fprintf(stderr, "sandbox-exec: sandbox_apply: %s\n", strerror(errno));
		return EX_OSERR;
	}
	sandbox_free_profile(profile);
	sandbox_free_params(params);

	execvp(argv[optind], argv + optind);
	fprintf(stderr, "sandbox-exec: execvp() of '%s' failed: %s\n", argv[optind], strerror(errno));
	return EX_OSERR;
}
