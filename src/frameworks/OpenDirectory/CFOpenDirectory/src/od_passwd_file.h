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

#ifndef _OD_PASSWD_FILE_H
#define _OD_PASSWD_FILE_H

#include <stdbool.h>

// Reading and rewriting of one entry in passwd(5), master.passwd(5) and
// group(5) files, used by the local directory node to store accounts. This is
// plain C without CoreFoundation so that it can be tested on the host.
//
// Formats (fields separated by ':'):
//   ODPW_PASSWD  name:passwd:uid:gid:gecos:dir:shell
//   ODPW_MASTER  name:passwd:uid:gid:class:change:expire:gecos:dir:shell
//   ODPW_GROUP   name:passwd:gid:members

enum odpw_format
{
	ODPW_PASSWD = 7,
	ODPW_MASTER = 10,
	ODPW_GROUP = 4,
};

#define ODPW_MAX_FIELDS 10

// Replaces the entry for `name` in the file at `path` by these fields (as many
// as the format has), adds it at the end if there is none, or removes it if
// `fields` is NULL. Every other line is kept as it was (including comments,
// blank lines and a missing final newline). The new file is written next to
// the old one with the old one's permissions and ownership (the ownership as
// far as the caller is allowed to set it), flushed to disk and renamed over
// it, so readers see either the old or the new file.
//
// Returns 0 or an errno value: EINVAL when a field contains ':' or a line
// break, ENOENT when the file does not exist, otherwise what the failing
// system call reported. The file is untouched after an error.
int odpw_set_entry(const char* path, enum odpw_format format, const char* name, const char* const* fields);

// Finds the well-formed entry for `name`. Sets *line to a buffer the caller
// frees and `fields` to strings in it, or *line to NULL if there is none.
int odpw_copy_entry(const char* path, enum odpw_format format, const char* name, char** line,
		char* fields[ODPW_MAX_FIELDS]);

#endif
