// Signals set to be ignored stay ignored across exec (POSIX exec, execve(2)); caught ones become default again.
// posix_spawn's POSIX_SPAWN_SETSIGDEF makes them default, and a failed exec changes nothing.
#include <errno.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;
static const int ign[] = { SIGHUP, SIGINT, SIGQUIT, SIGPIPE, SIGALRM, SIGTERM, SIGTSTP, SIGTTIN, SIGTTOU, SIGCHLD,
	SIGUSR1, SIGUSR2, SIGPROF, SIGXCPU, SIGSEGV };
#define N (sizeof(ign) / sizeof(*ign))
static int failures;
static void caught(int s) { (void)s; }

static void expect(const char* what, int sig, void (*want)(int))
{
	struct sigaction sa;
	sigaction(sig, NULL, &sa);
	if (sa.sa_handler != want)
		printf("FAIL %s: signal %d is %p, not %p\n", what, sig, (void*)sa.sa_handler, (void*)want), failures++;
}

static int wait_ok(pid_t p, const char* what)
{
	int st = -1;
	while (waitpid(p, &st, 0) < 0 && errno == EINTR) ;
	if (st) printf("FAIL %s: status 0x%x\n", what, st), failures++;
	return st;
}

int main(int argc, char** argv)
{
	if (argc > 1) {
		int def = !strcmp(argv[1], "default");
		for (size_t i = 0; i < N; i++) {
			expect(argv[1], ign[i], def ? SIG_DFL : SIG_IGN);
			if (!def && ign[i] != SIGSEGV) kill(getpid(), ign[i]); // must not end or stop us
		}
		expect("caught before exec", SIGWINCH, SIG_DFL);
		fflush(stdout);
		if (!strcmp(argv[1], "ignored")) execl(argv[0], argv[0], "ignored-twice", NULL);
		return failures != 0;
	}
	signal(SIGWINCH, caught);
	pid_t p = fork();
	if (p == 0) {
		for (size_t i = 0; i < N; i++) signal(ign[i], SIG_IGN);
		execl("/nonexistent", "x", NULL);
		for (size_t i = 0; i < N; i++) expect("after a failed exec", ign[i], SIG_IGN);
		kill(getpid(), SIGTERM);
		execl(argv[0], argv[0], failures ? "failed" : "ignored", NULL);
		_exit(99);
	}
	wait_ok(p, "exec");
	for (size_t i = 0; i < N; i++) if (ign[i] != SIGCHLD) signal(ign[i], SIG_IGN);
	posix_spawnattr_t a;
	sigset_t s;
	sigemptyset(&s);
	for (size_t i = 0; i < N; i++) sigaddset(&s, ign[i]);
	posix_spawnattr_init(&a);
	posix_spawnattr_setsigdefault(&a, &s);
	posix_spawnattr_setflags(&a, POSIX_SPAWN_SETSIGDEF);
	if (posix_spawn(&p, argv[0], NULL, &a, (char*[]){ argv[0], "default", NULL }, environ) == 0)
		wait_ok(p, "SETSIGDEF");
	else failures++;
	printf(failures ? "signal-ignore-exec: %d failures\n" : "signal-ignore-exec: ok\n", failures);
	return failures != 0;
}
