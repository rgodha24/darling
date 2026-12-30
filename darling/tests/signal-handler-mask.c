// While a signal handler runs, the signals blocked before it, its sa_mask and its own signal are blocked (sigaction(2),
// POSIX), also when another handler was interrupted. Run inside Darling: cc signal-handler-mask.c -o t && ./t
#include <signal.h>
#include <stdio.h>

static int depth, deepest, raised, failed;

static void expect(const char* what, const sigset_t* set, int s, int member)
{
	int ok = sigismember(set, s) == member;
	printf("%s: %s\n", ok ? "ok" : "not ok", what);
	failed |= !ok;
}
static void second(int s)
{
	sigset_t now;
	sigprocmask(SIG_BLOCK, NULL, &now);
	expect("the interrupted handler's signal stays blocked", &now, SIGUSR1, 1);
	expect("a signal the program blocked stays blocked", &now, SIGURG, 1);
	expect("a signal of the interrupted handler's sa_mask stays blocked", &now, SIGWINCH, 1);
	expect("the handler's own signal is blocked", &now, SIGUSR2, 1);
	expect("a signal nobody blocked is not", &now, SIGHUP, 0);
	raise(SIGUSR1);
}
static void first(int s)
{
	if (++depth > deepest)
		deepest = depth;
	if (!raised++)
		raise(SIGUSR2);
	depth--;
}
int main(void)
{
	struct sigaction a = { .sa_handler = first }, b = { .sa_handler = second };
	sigset_t blocked, now;

	sigemptyset(&blocked);
	sigaddset(&blocked, SIGURG);
	sigprocmask(SIG_BLOCK, &blocked, NULL);
	sigaddset(&a.sa_mask, SIGWINCH);
	sigaction(SIGUSR1, &a, NULL);
	sigaction(SIGUSR2, &b, NULL);
	raise(SIGUSR1);
	sigprocmask(SIG_BLOCK, NULL, &now);
	expect("afterwards only what the program blocked is", &now, SIGURG, 1);
	expect("afterwards the handlers' signals are not", &now, SIGUSR1, 0);
	printf("%s: a handler ran %d deep in itself, %d times\n", deepest == 1 && raised == 2 ? "ok" : "not ok", deepest, raised);
	return failed || deepest != 1 || raised != 2;
}
