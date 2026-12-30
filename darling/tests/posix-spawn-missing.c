// posix_spawn() of a file that is not there fails with the lookup's error at once, however large the caller is, and
// file actions keep their meaning: they run before the lookup, and an action's error comes first.
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
static int failures;
#define CHECK(what, ok) do { int o = (ok); printf("%s %s\n", o ? "ok  " : "FAIL", what); failures += !o; } while (0)
static double now(void) { struct timeval t; gettimeofday(&t, 0); return t.tv_sec * 1e3 + t.tv_usec / 1e3; }
static int run(const char* path, posix_spawn_file_actions_t* a)
{
	pid_t p; int st; char* argv[] = { "x", NULL };
	int e = posix_spawn(&p, path, a, NULL, argv, environ);
	if (e == 0) { waitpid(p, &st, 0); return st ? -WEXITSTATUS(st) : 0; }
	return e;
}
int main(void)
{
	posix_spawn_file_actions_t a;
	char dir[64], file[96];
	snprintf(dir, sizeof(dir), "/tmp/spawn-missing.%d", getpid());
	mkdir(dir, 0755);
	CHECK("missing: ENOENT", run("/usr/bin/no-such-program", NULL) == ENOENT);
	CHECK("a file as a directory: ENOTDIR", run("/etc/hosts/x", NULL) == ENOTDIR);
	CHECK("empty path: ENOENT", run("", NULL) == ENOENT);
	CHECK("no child is left", waitpid(-1, NULL, WNOHANG) == -1 && errno == ECHILD);

	posix_spawn_file_actions_init(&a);
	posix_spawn_file_actions_adddup2(&a, 777, 1);
	CHECK("a bad descriptor comes before the lookup", run("/usr/bin/no-such-program", &a) == EBADF);
	posix_spawn_file_actions_destroy(&a);

	snprintf(file, sizeof(file), "%s/made", dir);
	posix_spawn_file_actions_init(&a);
	posix_spawn_file_actions_addopen(&a, 1, file, O_CREAT | O_WRONLY, 0600);
	CHECK("an open action runs before the lookup", run("/usr/bin/no-such-program", &a) == ENOENT && access(file, F_OK) == 0);
	posix_spawn_file_actions_destroy(&a);
	unlink(file);

	snprintf(file, sizeof(file), "%s/prog", dir);
	int fd = open(file, O_CREAT | O_WRONLY, 0755);
	write(fd, "#!/bin/sh\nexit 0\n", 17); close(fd);
	posix_spawn_file_actions_init(&a);
	posix_spawn_file_actions_addchdir_np(&a, dir);
	CHECK("a relative path is looked up after chdir", run("./prog", &a) == 0);
	CHECK("an absolute one that is missing, with chdir", run("/usr/bin/no-such-program", &a) == ENOENT);
	posix_spawn_file_actions_destroy(&a);

	size_t big = 512u << 20;
	char* m = mmap(NULL, big, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
	for (size_t i = 0; i < big; i += 4096) m[i] = 1;
	double t = now();
	for (int i = 0; i < 50; i++) run("/usr/bin/no-such-program", NULL);
	t = (now() - t) / 50;
	printf("%.2f ms per failed spawn with 512 MB in use\n", t);
	CHECK("under 1 ms", t < 1);
	unlink(file); rmdir(dir);
	puts(failures ? "FAIL" : "ok");
	return failures != 0;
}
