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

#ifndef _LIBSANDBOX_SBPL_H_
#define _LIBSANDBOX_SBPL_H_

#include <stddef.h>

struct sbpl_parameter {
	struct sbpl_parameter* next;
	char* name;
	char* value;
};

/* Compiles a sandbox profile, a Scheme program whose allow and deny forms are the rules, into
 * the format of <darlingserver/sandbox-profile.h>. Returns 0 and a malloc()ed profile, or -1
 * and a malloc()ed message. `name` is what messages call the text. */
int sbpl_compile(const char* text, const char* name, const struct sbpl_parameter* parameters,
	void** data, size_t* size, char** error);

/* Reads a whole file; NULL with errno set on failure */
char* sbpl_read_file(const char* path);

/* The path of the profile called `name` in the system's profile folders, or NULL */
char* sbpl_find_profile(const char* name);

#endif /* _LIBSANDBOX_SBPL_H_ */
