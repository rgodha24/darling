// A thread that has SIGILL blocked can change its alternate signal stack, as Ruby does when it starts.
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>

static volatile int on_stack;
static char* stack;
static void handler(int signum) { char here; on_stack = &here > stack && &here < stack + SIGSTKSZ; }

int main(void)
{
	sigset_t all, none;
	stack_t set = { .ss_sp = stack = malloc(SIGSTKSZ), .ss_size = SIGSTKSZ }, old = { 0 }, off = { .ss_size = SIGSTKSZ, .ss_flags = SS_DISABLE };
	struct sigaction action = { .sa_handler = handler, .sa_flags = SA_ONSTACK };
	sigfillset(&all);
	sigemptyset(&none);
	sigaction(SIGUSR1, &action, NULL);
	sigprocmask(SIG_SETMASK, &all, NULL);
	int bad = sigaltstack(&set, NULL) || sigaltstack(NULL, &old) || old.ss_sp != stack || sigaltstack(&off, NULL) ||
		sigaltstack(NULL, &old) || !(old.ss_flags & SS_DISABLE) || sigaltstack(&set, NULL);
	raise(SIGUSR1);
	sigprocmask(SIG_SETMASK, &none, NULL);
	sigaltstack(&off, NULL);
	bad |= !on_stack;
	puts(bad ? "FAILED" : "ok");
	return bad;
}
