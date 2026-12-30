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

#include "od_passwd_file.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static bool valueIsValid(const char* value)
{
	return strpbrk(value, ":\n\r") == NULL;
}

// Splits a line without its newline in place; returns the number of fields
static int splitFields(char* line, char* fields[ODPW_MAX_FIELDS])
{
	int count = 0;
	char* p = line;

	for (;;)
	{
		if (count == ODPW_MAX_FIELDS + 1)
			return count;
		if (count < ODPW_MAX_FIELDS)
			fields[count] = p;
		count++;
		p = strchr(p, ':');
		if (p == NULL)
			return count;
		*p++ = '\0';
	}
}

// Whether the line is the entry for `name`. *copy is a buffer the caller frees, `fields` are strings in it
static int parseEntry(const char* line, size_t length, enum odpw_format format, const char* name, char** copy,
		char* fields[ODPW_MAX_FIELDS], bool* matches)
{
	*matches = false;
	*copy = NULL;
	if (line[0] == '#' || line[0] == '\n')
		return 0;
	*copy = strdup(line);
	if (*copy == NULL)
		return ENOMEM;
	if (length > 0 && (*copy)[length - 1] == '\n')
		(*copy)[length - 1] = '\0';
	*matches = splitFields(*copy, fields) == (int) format && strcmp(fields[0], name) == 0;
	return 0;
}

int odpw_copy_entry(const char* path, enum odpw_format format, const char* name, char** result,
		char* fields[ODPW_MAX_FIELDS])
{
	FILE* in = fopen(path, "r");
	char* line = NULL;
	size_t lineSize = 0;
	ssize_t length;
	int err = 0;

	*result = NULL;
	if (in == NULL)
		return errno;
	while (*result == NULL && err == 0 && (length = getline(&line, &lineSize, in)) != -1)
	{
		char* copy;
		bool matches;

		err = parseEntry(line, length, format, name, &copy, fields, &matches);
		if (matches)
			*result = copy;
		else
			free(copy);
	}
	free(line);
	fclose(in);
	return err;
}

static int writeEntry(FILE* out, const char* const* fields, int count, bool newline)
{
	for (int i = 0; i < count; i++)
	{
		if ((i > 0 && fputc(':', out) == EOF) || fputs(fields[i], out) == EOF)
			return EOF;
	}
	return newline ? fputc('\n', out) : 0;
}

int odpw_set_entry(const char* path, enum odpw_format format, const char* name, const char* const* fields)
{
	FILE* in = NULL;
	FILE* out = NULL;
	char* tmpPath = NULL;
	char* line = NULL;
	size_t lineSize = 0;
	int err = 0;
	int tmpFd = -1;
	bool found = false;
	bool endsWithNewline = true;
	struct stat st;

	if (!valueIsValid(name))
		return EINVAL;
	for (int i = 0; fields != NULL && i < (int) format; i++)
	{
		if (!valueIsValid(fields[i]))
			return EINVAL;
	}

	in = fopen(path, "r");
	if (in == NULL)
		return errno;
	if (fstat(fileno(in), &st) != 0)
	{
		err = errno;
		goto done;
	}

	size_t pathLen = strlen(path);
	tmpPath = malloc(pathLen + sizeof(".XXXXXX"));
	if (tmpPath == NULL)
	{
		err = ENOMEM;
		goto done;
	}
	memcpy(tmpPath, path, pathLen);
	strcpy(tmpPath + pathLen, ".XXXXXX");
	tmpFd = mkstemp(tmpPath);
	if (tmpFd == -1)
	{
		err = errno;
		free(tmpPath);
		tmpPath = NULL;
		goto done;
	}
	out = fdopen(tmpFd, "w");
	if (out == NULL)
	{
		err = errno;
		goto done;
	}
	tmpFd = -1;

	// Ownership is restored only as far as we may; permissions always
	if (fchown(fileno(out), st.st_uid, st.st_gid) != 0 && errno != EPERM)
	{
		err = errno;
		goto done;
	}
	if (fchmod(fileno(out), st.st_mode & 07777) != 0)
	{
		err = errno;
		goto done;
	}

	ssize_t length;
	while ((length = getline(&line, &lineSize, in)) != -1)
	{
		char* parsed[ODPW_MAX_FIELDS];
		char* copy = NULL;
		bool matches = false;

		endsWithNewline = length > 0 && line[length - 1] == '\n';
		if (!found)
			err = parseEntry(line, length, format, name, &copy, parsed, &matches);
		free(copy);
		if (err != 0)
			goto done;
		if (matches)
		{
			found = true;
			if (fields != NULL && writeEntry(out, fields, format, endsWithNewline) == EOF)
				err = errno ? errno : EIO;
		}
		else if (fwrite(line, 1, length, out) != (size_t) length)
		{
			err = errno ? errno : EIO;
		}
		if (err != 0)
			goto done;
	}

	if (!found)
	{
		if (fields == NULL)
			goto done;
		if ((!endsWithNewline && fputc('\n', out) == EOF) || writeEntry(out, fields, format, true) == EOF)
		{
			err = errno ? errno : EIO;
			goto done;
		}
	}

	if (fflush(out) == EOF || fsync(fileno(out)) != 0 || fclose(out) == EOF)
	{
		err = errno ? errno : EIO;
		out = NULL;
		goto done;
	}
	out = NULL;

	if (rename(tmpPath, path) != 0)
	{
		err = errno;
		goto done;
	}
	free(tmpPath);
	tmpPath = NULL;

done:
	if (tmpFd != -1)
		close(tmpFd);
	if (out != NULL)
		fclose(out);
	if (tmpPath != NULL)
	{
		unlink(tmpPath);
		free(tmpPath);
	}
	if (in != NULL)
		fclose(in);
	free(line);
	return err;
}
