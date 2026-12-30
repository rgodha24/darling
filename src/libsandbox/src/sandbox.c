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


#include <sandbox/sandbox.h>

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <darling/emulation/linux_premigration/ext/for-sandbox.h>

#include "sbpl.h"

/* Open-source clients (WebKit's SandboxSPI.h) read the fields of a profile. */
struct sandbox_profile {
	char* builtin;
	unsigned char* data;
	size_t size;
};

struct sandbox_params {
	struct sbpl_parameter* first;
};

static void set_error(char** errorbuf, char* message)
{
	if (errorbuf)
		*errorbuf = message;
	else
		free(message);
}

static void* compile(const char* text, const char* name, struct sandbox_params* params, char** errorbuf)
{
	struct sandbox_profile* profile = calloc(1, sizeof(*profile));
	void* data = NULL;
	char* error = NULL;

	if (errorbuf)
		*errorbuf = NULL;
	if (!profile) {
		set_error(errorbuf, strdup("out of memory"));
		return NULL;
	}
	if (sbpl_compile(text, name, params ? params->first : NULL, &data, &profile->size, &error) != 0) {
		set_error(errorbuf, error);
		free(profile);
		errno = EINVAL;
		return NULL;
	}
	profile->data = data;
	return profile;
}

void* sandbox_compile_string(const char* text, void* params, char** errorbuf)
{
	return compile(text, "<input string>", params, errorbuf);
}

void* sandbox_compile_file(const char* path, void* params, char** errorbuf)
{
	char* text = sbpl_read_file(path);
	if (!text) {
		const int error = errno;
		char* message = NULL;
		asprintf(&message, "%s: %s", path, strerror(error));
		set_error(errorbuf, message);
		errno = error;
		return NULL;
	}
	void* profile = compile(text, path, params, errorbuf);
	free(text);
	return profile;
}

/* What sandbox_init(3) and <sandbox.h> say about the profiles that every system has. Names are compared
 * with '-' and '_' alike: <sandbox.h> has the constants, sandbox-exec(1) takes names. */
static const struct {
	const char* name;
	const char* text;
} builtin_profiles[] = {
	{ "no-internet",
		"(version 1) (allow default)"
		"(deny network-outbound (remote ip)) (deny network-bind (local ip)) (deny network-inbound (local ip))" },
	{ "no-network", "(version 1) (allow default) (deny network*)" },
	/* writing to these changes no file system */
	{ "no-write",
		"(version 1) (allow default) (deny file-write*)"
		"(allow file-write-data file-ioctl (literal \"/dev/null\") (literal \"/dev/zero\") (literal \"/dev/dtracehelper\"))" },
	{ "no-write-except-temporary",
		"(version 1) (allow default) (deny file-write*)"
		"(allow file-write-data file-ioctl (literal \"/dev/null\") (literal \"/dev/zero\") (literal \"/dev/dtracehelper\"))"
		"(allow file-write* (subpath \"/private/var/tmp\") (subpath (param \"DARWIN_USER_TEMP_DIR\")))" },
	{ "pure-computation", "(version 1) (deny default)" },
};

static int same_name(const char* a, const char* b)
{
	for (; *a && *b; a++, b++) {
		if ((*a == '_' ? '-' : *a) != (*b == '_' ? '-' : *b))
			return 0;
	}
	return *a == *b;
}

void* sandbox_compile_named(const char* name, void* params, char** errorbuf)
{
	for (size_t i = 0; i < sizeof(builtin_profiles) / sizeof(builtin_profiles[0]); i++) {
		if (!same_name(name, builtin_profiles[i].name))
			continue;

		char folder[PATH_MAX], resolved[PATH_MAX];
		if (confstr(_CS_DARWIN_USER_TEMP_DIR, folder, sizeof(folder)) == 0 || !realpath(folder, resolved))
			strcpy(resolved, "/private/var/tmp");
		struct sbpl_parameter temporary = { NULL, "DARWIN_USER_TEMP_DIR", resolved };
		struct sandbox_params own = { &temporary };
		return compile(builtin_profiles[i].text, builtin_profiles[i].name, &own, errorbuf);
	}

	char* path = sbpl_find_profile(name);
	if (!path) {
		char* message = NULL;
		asprintf(&message, "%s: profile not found", name);
		set_error(errorbuf, message);
		errno = ENOENT;
		return NULL;
	}
	void* profile = sandbox_compile_file(path, params, errorbuf);
	free(path);
	return profile;
}

/* What a profile made from entitlements allows is not documented. */
void* sandbox_compile_entitlements(void* entitlements, void* params, char** errorbuf)
{
	set_error(errorbuf, strdup("profiles made from entitlements are not supported"));
	errno = ENOTSUP;
	return NULL;
}

int sandbox_apply(void* handle)
{
	const struct sandbox_profile* profile = handle;
	int error = profile && profile->data ? __darling_sandbox_apply(profile->data, profile->size) : EINVAL;
	if (error != 0) {
		errno = error;
		return -1;
	}
	return 0;
}

void sandbox_free_profile(void* handle)
{
	struct sandbox_profile* profile = handle;
	if (profile) {
		free(profile->builtin);
		free(profile->data);
		free(profile);
	}
}

void* sandbox_create_params(void)
{
	return calloc(1, sizeof(struct sandbox_params));
}

void sandbox_free_params(void* handle)
{
	struct sandbox_params* params = handle;
	while (params && params->first) {
		struct sbpl_parameter* parameter = params->first;
		params->first = parameter->next;
		free(parameter->name);
		free(parameter->value);
		free(parameter);
	}
	free(params);
}

int sandbox_set_param(void* handle, const char* key, const char* value)
{
	struct sandbox_params* params = handle;
	if (!params || !key || !value) {
		errno = EINVAL;
		return -1;
	}
	struct sbpl_parameter* parameter = calloc(1, sizeof(*parameter));
	if (!parameter || !(parameter->name = strdup(key)) || !(parameter->value = strdup(value))) {
		if (parameter)
			free(parameter->name);
		free(parameter);
		errno = ENOMEM;
		return -1;
	}
	/* the first of the list is the one that counts: the last one set */
	parameter->next = params->first;
	params->first = parameter;
	return 0;
}

void* sandbox_apply_container(void)
{
	if (getenv("STUB_VERBOSE"))
		puts("STUB: sandbox_apply_container called");
	return NULL;
}

void* sandbox_container_paths_iterate_items(void)
{
	if (getenv("STUB_VERBOSE"))
		puts("STUB: sandbox_container_paths_iterate_items called");
	return NULL;
}

void* sandbox_inspect_pid(void)
{
	if (getenv("STUB_VERBOSE"))
		puts("STUB: sandbox_inspect_pid called");
	return NULL;
}

void* sandbox_inspect_smemory(void)
{
	if (getenv("STUB_VERBOSE"))
		puts("STUB: sandbox_inspect_smemory called");
	return NULL;
}

void* sandbox_set_user_state_item(void)
{
	if (getenv("STUB_VERBOSE"))
		puts("STUB: sandbox_set_user_state_item called");
	return NULL;
}

void* sandbox_user_state_item_buffer_create(void)
{
	if (getenv("STUB_VERBOSE"))
		puts("STUB: sandbox_user_state_item_buffer_create called");
	return NULL;
}

void* sandbox_user_state_item_buffer_destroy(void)
{
	if (getenv("STUB_VERBOSE"))
		puts("STUB: sandbox_user_state_item_buffer_destroy called");
	return NULL;
}

void* sandbox_user_state_item_buffer_send(void)
{
	if (getenv("STUB_VERBOSE"))
		puts("STUB: sandbox_user_state_item_buffer_send called");
	return NULL;
}

void* sandbox_user_state_iterate_items(void)
{
	if (getenv("STUB_VERBOSE"))
		puts("STUB: sandbox_user_state_iterate_items called");
	return NULL;
}
