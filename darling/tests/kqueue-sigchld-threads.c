// EVFILT_SIGNAL reports SIGCHLD when another thread does not block it, with the default disposition and with a
// handler, and stops being the only reason for the signal to be seen when the watch ends. A poll() of the other
// thread is not interrupted by a SIGCHLD that no handler takes.
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/event.h>
#include <sys/wait.h>
#include <unistd.h>
static volatile int interrupted, handled;
static void* idle(void* a) { for (;;) if (poll(0, 0, 3000) < 0 && errno == EINTR) interrupted++; return a; }
static void on_child(int s) { handled++; }
static int child(int kq)
{
	struct kevent ev;
	struct timespec ts = { 1, 0 };
	pid_t p = fork();
	if (p == 0) _exit(7);
	int n = kq < 0 ? 0 : kevent(kq, 0, 0, &ev, 1, &ts), st = 0;
	if (waitpid(p, &st, 0) != p || WEXITSTATUS(st) != 7) { printf("FAIL wait %d\n", errno); exit(1); }
	return n;
}
int main(void)
{
	int bad = 0, hits = 0;
	pthread_t t;
	pthread_create(&t, 0, idle, 0);
	usleep(20000);
	int kq = kqueue();
	struct kevent ev;
	EV_SET(&ev, SIGCHLD, EVFILT_SIGNAL, EV_ADD | EV_CLEAR, 0, 0, 0);
	kevent(kq, &ev, 1, 0, 0, 0);
	for (int i = 0; i < 5; i++) hits += child(kq);
	printf("default: %d of 5, poll interrupted %d%s\n", hits, interrupted, hits == 5 && !interrupted ? "" : " FAIL");
	bad |= hits != 5 || interrupted;

	signal(SIGCHLD, on_child);
	hits = 0;
	for (int i = 0; i < 5; i++) hits += child(kq);
	usleep(20000);
	printf("handler: %d of 5, ran %d%s\n", hits, handled, hits == 5 && handled ? "" : " FAIL");
	bad |= hits != 5 || !handled;

	signal(SIGCHLD, SIG_DFL);
	hits = interrupted = 0;
	for (int i = 0; i < 5; i++) hits += child(kq);
	struct sigaction sa;
	sigaction(SIGCHLD, 0, &sa);
	printf("default again: %d of 5, poll interrupted %d%s\n", hits, interrupted, hits == 5 && !interrupted ? "" : " FAIL");
	bad |= hits != 5 || interrupted;
	if (sa.sa_handler != SIG_DFL) { puts("FAIL disposition"); bad = 1; }

	close(kq);
	child(-1);
	signal(SIGCHLD, SIG_IGN);
	if (fork() == 0) _exit(0);
	if (wait(0) != -1 || errno != ECHILD) { puts("FAIL an ignored SIGCHLD leaves a zombie"); bad = 1; }
	puts(bad ? "FAIL" : "ok");
	return bad;
}
