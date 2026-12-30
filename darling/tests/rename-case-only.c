// rename(2) to the same name spelled with another case, on a case-insensitive, case-preserving volume:
// the entry takes the new spelling (public XNU, bsd/vfs/vfs_syscalls.c renameat_internal(): the same vnode in the
// same directory is "nothing to do" only when the names are the same bytes; RENAME_EXCL allows it too).
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s (errno %d)\n", __LINE__, #x, errno); failures++; } } while (0)

static int listed(const char* dir, const char* name)
{
	DIR* d = opendir(dir);
	int n = 0;
	for (struct dirent* e; d && (e = readdir(d));)
		n += !strcmp(e->d_name, name);
	if (d) closedir(d);
	return n;
}

int main(void)
{
	char dir[] = "/tmp/rename-case.XXXXXX";
	struct stat st;
	CHECK(mkdtemp(dir) && chdir(dir) == 0);
	close(open("qUUx", O_CREAT | O_RDWR, 0600));
	if (stat("QuuX", &st) != 0) { printf("skip: case-sensitive volume\n"); return 0; }

	CHECK(rename("quux", "Quux") == 0 && listed(".", "Quux") && !listed(".", "qUUx"));
	CHECK(rename("QUUX", "Quux") == 0 && listed(".", "Quux"));
	CHECK(renamex_np("Quux", "quuX", RENAME_EXCL) == 0 && listed(".", "quuX"));
	CHECK(renamex_np("quuX", "quuX", RENAME_EXCL) == -1 && errno == EEXIST);

	CHECK(mkdir("Dir", 0700) == 0 && rename("Dir", "dIR") == 0 && listed(".", "dIR") && !listed(".", "Dir"));
	CHECK(rename("dir", "DIR/") == 0 && listed(".", "DIR"));
	int fd = open(".", O_RDONLY);
	CHECK(renameat(fd, "DIR", fd, "dir") == 0 && listed(".", "dir"));

	// a link and the file it names are two names; hard links to one file stay both
	CHECK(symlink("quuX", "ln") == 0 && rename("ln", "LN") == 0 && listed(".", "LN") && listed(".", "quuX"));
	CHECK(link("quuX", "hard") == 0 && rename("quuX", "hard") == 0 && listed(".", "quuX") && listed(".", "hard"));

	unlink("quuX"); unlink("hard"); unlink("LN"); rmdir("dir"); chdir("/"); CHECK(rmdir(dir) == 0);
	printf(failures ? "rename-case-only: %d failures\n" : "rename-case-only: ok\n", failures);
	return failures != 0;
}
