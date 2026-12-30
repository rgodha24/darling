// A traced process is killed when its tracer exits (exit1() in bsd/kern/kern_exit.c: "Traced processes are killed"), unless
// the tracer detached before; and a process that is already traced cannot be attached to (EBUSY, cantrace() in
// bsd/kern/mach_process.c, ptrace(2)).
//
// The tracee holds the write end of a pipe: the pipe ends when the tracee has.
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <unistd.h>

static int failures;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); ++failures; } } while (0)

// whether the tracee is gone after a tracer attached to it with `request` and exited
static void trace_and_exit(const char* name, int request, int detach) {
	int alive[2], ready[2];
	pipe(alive);
	pipe(ready);
	pid_t tracee = fork();
	if (tracee == 0) {
		close(alive[0]);
		write(ready[1], "", 1);
		for (;;)
			pause();
	}
	close(alive[1]);
	char byte;
	read(ready[0], &byte, 1);

	pid_t tracer = fork();
	if (tracer == 0) {
		if (ptrace(request, tracee, 0, 0) != 0)
			_exit(errno);
		int status;
		if (waitpid(tracee, &status, 0) != tracee || !WIFSTOPPED(status))
			_exit(200);
		pid_t second = fork();
		if (second == 0)
			_exit(ptrace(request, tracee, 0, 0) == 0 ? 0 : errno);
		waitpid(second, &status, 0);
		if (!WIFEXITED(status) || WEXITSTATUS(status) != EBUSY)
			_exit(201);
		if (detach && ptrace(PT_DETACH, tracee, (caddr_t)1, 0) != 0)
			_exit(202);
		_exit(0);
	}
	int status = 0;
	waitpid(tracer, &status, 0);
	CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0, "%s: the tracer's wait status is %#x", name, status);

	struct pollfd end = { .fd = alive[0], .events = POLLIN };
	const int gone = poll(&end, 1, detach ? 500 : 5000) == 1;
	CHECK(gone == !detach, "%s: the tracee %s", name, gone ? "was killed" : "lives on");
	if (!gone)
		kill(tracee, SIGKILL);
	waitpid(tracee, &status, 0);
	CHECK(WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL, "%s: the tracee's wait status is %#x", name, status);
	close(alive[0]);
	close(ready[0]);
	close(ready[1]);
}

static void timed_out(int sig) {
	static const char msg[] = "FAIL: timed out\nFAIL a tracer that exits\n";
	write(1, msg, sizeof(msg) - 1);
	_exit(1);
}

int main(void) {
	setvbuf(stdout, NULL, _IONBF, 0);
	signal(SIGALRM, timed_out);
	alarm(25);
	trace_and_exit("PT_ATTACHEXC", PT_ATTACHEXC, 0);
	trace_and_exit("PT_ATTACH", PT_ATTACH, 0);
	trace_and_exit("PT_ATTACHEXC, detached", PT_ATTACHEXC, 1);
	trace_and_exit("PT_ATTACH, detached", PT_ATTACH, 1);
	printf("%s a tracer that exits\n", failures ? "FAIL" : "PASS");
	return failures != 0;
}
