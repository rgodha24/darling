// A path of any length is an argument like others: a system call fails with ENAMETOOLONG and does not crash.
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
extern char** environ;
static int failures;
static void check(const char* what, long r, int e)
{
	if (r != -1 || e != ENAMETOOLONG) { printf("FAIL %s = %ld, errno %d\n", what, r, e); failures++; }
}
#define T(x) do { errno = 0; long r = (long)(x); check(#x, r, errno); } while (0)
int main(void)
{
	static char n[70000];
	static const int lengths[] = { 1024, 4095, 4096, 8192, 69999 };
	struct stat s; struct statfs fs; char b[8]; pid_t p; char* argv[] = { n, NULL };
	for (int i = 0; i < 5; i++) {
		memset(n, 0, sizeof(n));
		for (int j = 0; j < lengths[i]; j++) n[j] = j % 100 ? 'a' : '/';
		T(open(n, O_RDONLY)); T(unlink(n)); T(rmdir(n)); T(mkdir(n, 0700)); T(stat(n, &s)); T(lstat(n, &s));
		T(statfs(n, &fs)); T(rename("/etc/hosts", n)); T(rename(n, "/tmp/x")); T(access(n, 0)); T(chdir(n));
		T(readlink(n, b, 8)); T(link(n, "/tmp/y")); T(link("/etc/hosts", n)); T(symlink("x", n)); T(chmod(n, 0700));
		T(truncate(n, 0)); T(chown(n, -1, -1)); T(utimes(n, NULL)); T(mkfifo(n, 0600)); T(chflags(n, 0));
		T(execve(n, argv, environ));
		int e = posix_spawn(&p, n, NULL, NULL, argv, environ);
		check("posix_spawn", e ? -1 : 0, e);
	}
	puts(failures ? "FAIL" : "ok");
	return failures != 0;
}
