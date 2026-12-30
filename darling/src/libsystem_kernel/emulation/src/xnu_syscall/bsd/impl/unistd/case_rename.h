/*
This file is part of Darling.

Copyright (C) 2026 Lubos Dolezel

Darling is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Darling is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Darling.  If not, see <http://www.gnu.org/licenses/>.
*/
#ifndef DARLING_EMULATION_HELPER_CASE_RENAME_H
#define DARLING_EMULATION_HELPER_CASE_RENAME_H

#include "../../../../linux_premigration/name_equivalence.h"

// rename(2) of a file to the same name with another case (or Unicode normalization) gives the entry the new spelling
// on a case-preserving volume. Expanding the new path finds the file itself and returns its present spelling, with which
// the rename would do nothing. XNU: renameat_internal(), bsd/vfs/vfs_syscalls.c, does nothing only when the two names are
// the same bytes, and lets RENAME_EXCL through as well.
//
// from and to are the expanded paths, name the new path as the program gave it. When both are the same directory entry,
// the last component of to becomes the one of name. size is the room in to.
static inline void darling_respell_case_rename(const char* from, char* to, unsigned long size, const char* name)
{
	unsigned long i = 0, start = 0, end = 0, first;

	for (; from[i] == to[i] && to[i]; i++)
		if (to[i] == '/')
			start = i + 1;
	if (from[i] != to[i])
		return;

	while (name[end])
		end++;
	while (end > 0 && name[end - 1] == '/')
		end--;
	for (first = end; first > 0 && name[first - 1] != '/'; first--)
		;
	if (first == end || start + (end - first) >= size || end - first > 255)
		return;

	char last[256];
	for (i = 0; i < end - first; i++)
		last[i] = name[first + i];
	last[i] = '\0';
	// a trailing slash follows a symbolic link: then the entry has another name altogether
	if (!darling_names_equivalent(to + start, last))
		return;
	for (i = 0; last[i]; i++)
		to[start + i] = last[i];
	to[start + i] = '\0';
}

#endif
