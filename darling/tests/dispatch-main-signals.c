// After dispatch_main() the main thread is gone and libdispatch's workers block process signals, so
// those must still reach (a) a dispatch signal source, (b) an application handler, (c) the default action.
#include <dispatch/dispatch.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static void handler(int s) { (void)s; _exit(42); }
static void source_fired(void* c) { (void)c; _exit(43); }
static void busy(void* c) { (void)c; for (;;) usleep(10000); }

int main(int argc, char** argv)
{
	static const struct { const char* name; int sig, status; } cases[] = {
		{ "source", SIGTERM, 43 << 8 }, { "handler", SIGUSR1, 42 << 8 }, { "default", SIGTERM, SIGTERM } };
	if (argc > 1) {
		if (!strcmp(argv[1], "source")) {
			signal(SIGTERM, SIG_IGN);
			dispatch_source_t s = dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, SIGTERM, 0,
				dispatch_get_global_queue(0, 0));
			dispatch_source_set_event_handler_f(s, source_fired);
			dispatch_resume(s);
		} else if (!strcmp(argv[1], "handler"))
			signal(SIGUSR1, handler);
		dispatch_async_f(dispatch_get_global_queue(0, 0), NULL, busy);
		dispatch_main();
	}
	int failures = 0;
	for (int i = 0; i < 3; i++) {
		pid_t p = fork();
		if (p == 0) { execl(argv[0], argv[0], cases[i].name, NULL); _exit(99); }
		usleep(700000);
		kill(p, cases[i].sig);
		int st = -1, n = 0;
		while (waitpid(p, &st, WNOHANG) == 0 && n++ < 50) usleep(100000);
		if (n > 50) { kill(p, SIGKILL); waitpid(p, &st, 0); st = -1; }
		int ok = st == cases[i].status; failures += !ok;
		printf("%s %s: status 0x%x\n", ok ? "ok  " : "FAIL", cases[i].name, st);
	}
	return failures != 0;
}
