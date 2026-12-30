// Signal mask of workqueue threads (libdispatch workers).
//
// XNU (bsd/kern/kern_fork.c, bsd/pthread/pthread_workqueue.c, bsd/sys/signal.h): a workqueue thread does
// not inherit the mask of the thread that asked for it. It starts with every signal blocked except the
// ones a thread raises itself and SIGPROF (~workq_threadmask), and gets that mask back each time it
// returns to the kernel. So a signal sent to the process never runs its handler on a worker.
#include <dispatch/dispatch.h>
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <unistd.h>

static int failures;
static volatile sig_atomic_t on_worker, handled;
static pthread_t main_thread;

static void handler(int sig)
{
	(void)sig;
	handled++;
	if (!pthread_equal(pthread_self(), main_thread))
		on_worker++;
}

static const int blocked[] = { SIGHUP, SIGINT, SIGQUIT, SIGABRT, SIGALRM, SIGTERM, SIGURG, SIGTSTP, SIGCONT, SIGCHLD,
	SIGTTIN, SIGTTOU, SIGIO, SIGXCPU, SIGXFSZ, SIGVTALRM, SIGWINCH, SIGINFO, SIGUSR1, SIGUSR2 };
static const int open_[] = { SIGILL, SIGTRAP, SIGFPE, SIGBUS, SIGSEGV, SIGSYS, SIGPIPE, SIGPROF };

static void check_mask(void* what)
{
	sigset_t m;
	pthread_sigmask(SIG_BLOCK, NULL, &m);
	for (size_t i = 0; i < sizeof(blocked) / sizeof(*blocked); i++)
		if (!sigismember(&m, blocked[i]))
			printf("FAIL %s: signal %d is not blocked\n", (char*)what, blocked[i]), failures++;
	for (size_t i = 0; i < sizeof(open_) / sizeof(*open_); i++)
		if (sigismember(&m, open_[i]))
			printf("FAIL %s: signal %d is blocked\n", (char*)what, open_[i]), failures++;
}

static void change_mask(void* unused)
{
	sigset_t m;
	(void)unused;
	sigemptyset(&m);
	sigaddset(&m, SIGPROF);
	pthread_sigmask(SIG_SETMASK, &m, NULL);
}

static void hold(void* sem)
{
	usleep(300000);
	dispatch_semaphore_signal(sem);
}

int main(void)
{
	dispatch_queue_t q = dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0);
	dispatch_group_t g = dispatch_group_create();
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	sigset_t usr1, old;
	struct sigaction sa = { .sa_handler = handler };

	main_thread = pthread_self();
	sigaction(SIGUSR1, &sa, NULL);

	dispatch_group_async_f(g, q, "new worker", check_mask);
	dispatch_group_wait(g, DISPATCH_TIME_FOREVER);

	dispatch_group_async_f(g, q, NULL, change_mask);
	dispatch_group_wait(g, DISPATCH_TIME_FOREVER);
	usleep(100000); // the worker goes back to the kernel
	dispatch_group_async_f(g, q, "reused worker", check_mask);
	dispatch_group_wait(g, DISPATCH_TIME_FOREVER);

	// a process signal that the main thread blocks stays pending although a worker is running
	sigemptyset(&usr1);
	sigaddset(&usr1, SIGUSR1);
	dispatch_async_f(q, sem, hold);
	usleep(100000);
	pthread_sigmask(SIG_BLOCK, &usr1, &old);
	kill(getpid(), SIGUSR1);
	dispatch_semaphore_wait(sem, DISPATCH_TIME_FOREVER);
	if (handled)
		printf("FAIL the handler ran while the main thread blocked the signal\n"), failures++;
	pthread_sigmask(SIG_SETMASK, &old, NULL);
	if (handled != 1 || on_worker)
		printf("FAIL handled %d times, %d on a worker\n", (int)handled, (int)on_worker), failures++;

	printf(failures ? "workq-sigmask: %d failures\n" : "workq-sigmask: ok\n", failures);
	return failures != 0;
}
