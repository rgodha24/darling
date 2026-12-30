// execve() and posix_spawn() refuse a file that is not regular or has no execute bit with EACCES, whatever is in it.
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
static int failures;
static void check(const char* what, const char* path, int want)
{
	char* argv[] = { (char*) path, NULL };
	pid_t pid;
	int status, spawned = posix_spawn(&pid, path, NULL, NULL, argv, environ);
	if (spawned == 0) waitpid(pid, &status, 0);
	if ((pid = fork()) == 0) { execve(path, argv, environ); _exit(100 + errno); }
	waitpid(pid, &status, 0);
	int executed = WEXITSTATUS(status) >= 100 ? WEXITSTATUS(status) - 100 : 0;
	int ok = spawned == want && executed == want;
	printf("%s %s: posix_spawn %d, execve %d, expected %d\n", ok ? "ok  " : "FAIL", what, spawned, executed, want);
	failures += !ok;
}
static void copy(const char* from, const char* to)
{
	char buf[65536]; ssize_t n; int in = open(from, O_RDONLY), out = open(to, O_CREAT | O_TRUNC | O_WRONLY, 0755);
	while ((n = read(in, buf, sizeof(buf))) > 0) write(out, buf, n);
	close(in); close(out);
}
int main(void)
{
	char path[64], other[64];
	snprintf(path, sizeof(path), "/tmp/exec-permission.%d", getpid());
	snprintf(other, sizeof(other), "/tmp/exec-permission-link.%d", getpid());
	int fd = open(path, O_CREAT | O_WRONLY, 0755);
	write(fd, "#!/bin/sh\nexit 3\n", 17); close(fd);
	symlink(path, other);
	check("script, 0755", path, 0);
	check("script, through a link", other, 0);
	chmod(path, 0644); check("script, 0644", path, EACCES);
	check("script, 0644, through a link", other, EACCES);
	truncate(path, 0); check("empty, 0644", path, EACCES);
	chmod(path, 0755); check("empty, 0755", path, ENOEXEC);
	copy("/usr/bin/true", path);
	check("program, 0755", path, 0);
	chmod(path, 0644); check("program, 0644", path, EACCES);
	check("directory", "/tmp", EACCES);
	check("missing", "/tmp/exec-permission-none", ENOENT);
	unlink(path); unlink(other);
	puts(failures ? "FAIL" : "ok");
	return failures != 0;
}
