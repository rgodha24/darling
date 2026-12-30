// Copyright (C) 2026 Lubos Dolezel
//
// Host test of the passwd/master.passwd rewriting the CFOpenDirectory local
// node uses to store account changes (od_passwd_file.c).
//
// Pinned behavior: only the named entry changes, is added or goes; every other
// line, comments, blank lines and a missing final newline
// stay as they were; the file keeps its mode; no temporary file is left; a
// missing file or an unusable value changes nothing.
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <dirent.h>

#include "od_passwd_file.h"

static int failures;

#define CHECK(cond) do { if (!(cond)) { printf("FAIL %d: %s\n", __LINE__, #cond); failures++; } } while (0)

static char dir[] = "/tmp/odpw-test.XXXXXX";
static char path[256];

static void put(const char* text, mode_t mode)
{
	FILE* f = fopen(path, "w");
	fputs(text, f);
	fclose(f);
	chmod(path, mode);
}

static char* get(void)
{
	static char buffer[4096];
	FILE* f = fopen(path, "r");
	size_t n = f ? fread(buffer, 1, sizeof(buffer) - 1, f) : 0;
	buffer[n] = '\0';
	if (f)
		fclose(f);
	return buffer;
}

static int entries(void)
{
	int n = 0;
	DIR* d = opendir(dir);
	struct dirent* e;
	while ((e = readdir(d)) != NULL)
		if (e->d_name[0] != '.')
			n++;
	closedir(d);
	return n;
}

int main(void)
{
	char* line;
	char* got[ODPW_MAX_FIELDS];

	if (mkdtemp(dir) == NULL)
		return 2;
	snprintf(path, sizeof(path), "%s/passwd", dir);

	// an entry is replaced in place, the rest is kept
	put("# a comment\n\nroot:*:0:0:System Administrator:/var/root:/bin/sh\n"
		"joe:*:501:20:Joe:/Users/joe:/bin/zsh\n"
		"joey:*:502:20:Joey:/Users/joey:/bin/zsh\n", 0640);
	const char* joe[] = { "joe", "*", "501", "20", "Joe Doe,Room 1", "/Users/joe", "/bin/bash" };
	CHECK(odpw_set_entry(path, ODPW_PASSWD, "joe", joe) == 0);
	CHECK(strcmp(get(), "# a comment\n\nroot:*:0:0:System Administrator:/var/root:/bin/sh\n"
		"joe:*:501:20:Joe Doe,Room 1:/Users/joe:/bin/bash\n"
		"joey:*:502:20:Joey:/Users/joey:/bin/zsh\n") == 0);
	struct stat st;
	CHECK(stat(path, &st) == 0 && (st.st_mode & 07777) == 0640);
	CHECK(entries() == 1);
	CHECK(odpw_copy_entry(path, ODPW_PASSWD, "joe", &line, got) == 0 && line != NULL
		&& strcmp(got[4], "Joe Doe,Room 1") == 0 && strcmp(got[6], "/bin/bash") == 0);
	free(line);
	CHECK(odpw_set_entry(path, ODPW_PASSWD, "joe", NULL) == 0);
	CHECK(strcmp(get(), "# a comment\n\nroot:*:0:0:System Administrator:/var/root:/bin/sh\n"
		"joey:*:502:20:Joey:/Users/joey:/bin/zsh\n") == 0);

	// master.passwd format, last line without a newline
	put("root:*:0:0::0:0:System Administrator:/var/root:/bin/sh\n"
		"joe:$1$x:501:20::0:0:Joe:/Users/joe:/bin/zsh", 0600);
	const char* master[] = { "joe", "$1$x", "501", "20", "", "0", "0", "", "/Users/joe", "/bin/sh" };
	CHECK(odpw_set_entry(path, ODPW_MASTER, "joe", master) == 0);
	CHECK(strcmp(get(), "root:*:0:0::0:0:System Administrator:/var/root:/bin/sh\n"
		"joe:$1$x:501:20::0:0::/Users/joe:/bin/sh") == 0);
	CHECK(stat(path, &st) == 0 && (st.st_mode & 07777) == 0600);

	// a new entry goes to the end, also after such a line
	master[0] = "ann";
	CHECK(odpw_set_entry(path, ODPW_MASTER, "ann", master) == 0);
	CHECK(strcmp(get(), "root:*:0:0::0:0:System Administrator:/var/root:/bin/sh\n"
		"joe:$1$x:501:20::0:0::/Users/joe:/bin/sh\nann:$1$x:501:20::0:0::/Users/joe:/bin/sh\n") == 0);

	// a line of another format is not an entry; removing an unknown one changes nothing
	char before[4096];
	strcpy(before, get());
	CHECK(odpw_copy_entry(path, ODPW_PASSWD, "joe", &line, got) == 0 && line == NULL);
	CHECK(odpw_set_entry(path, ODPW_MASTER, "nobody", NULL) == 0 && strcmp(get(), before) == 0 && entries() == 1);

	// values that would corrupt the file
	master[9] = "/bin/sh:x";
	CHECK(odpw_set_entry(path, ODPW_MASTER, "ann", master) == EINVAL && strcmp(get(), before) == 0);
	master[9] = "/bin/sh\nx";
	CHECK(odpw_set_entry(path, ODPW_MASTER, "ann", master) == EINVAL && strcmp(get(), before) == 0);

	put("wheel:*:0:root\nstaff:*:20:root,joe\n", 0644);
	const char* staff[] = { "staff", "*", "20", "" };
	CHECK(odpw_set_entry(path, ODPW_GROUP, "staff", staff) == 0 && strcmp(get(), "wheel:*:0:root\nstaff:*:20:\n") == 0);

	// missing file
	unlink(path);
	CHECK(odpw_set_entry(path, ODPW_GROUP, "staff", staff) == ENOENT && entries() == 0);

	rmdir(dir);
	if (failures == 0)
		printf("PASS\n");
	return failures != 0;
}
