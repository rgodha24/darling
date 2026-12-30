// A program's own `svc #0x80` makes the Darwin system call whose number is in x16: BSD calls (error in x0 with the
// carry flag), Mach traps (negative numbers) and the platform calls (0x80000000). Go's syscall.Syscall() does this.
// The caller's other registers, its signal mask and its small stack are left alone.
// cc -o svc-syscalls-arm64 svc-syscalls-arm64.c && ./svc-syscalls-arm64
#include <errno.h>
#include <fcntl.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

struct result { long x0, x1; int carry, clobbered; };
static struct result raw(long number, long a, long b, long c, long d)
{
	register long x0 __asm__("x0") = a, x1 __asm__("x1") = b, x2 __asm__("x2") = c, x3 __asm__("x3") = d;
	register long x16 __asm__("x16") = number, x8 __asm__("x8") = 172 /* a Linux call */, x20 __asm__("x20") = 0x1234;
	register long x9 __asm__("x9") = 77;
	long carry;
	__asm__ volatile("svc #0x80\n\tcset %0, cs" : "=r"(carry), "+r"(x0), "+r"(x1), "+r"(x20), "+r"(x8), "+r"(x9), "+r"(x2)
		: "r"(x3), "r"(x16) : "memory", "cc", "x17");
	return (struct result){ x0, x1, (int) carry, x20 != 0x1234 || x8 != 172 || x9 != 77 || x2 != c };
}
static int failures;
#define CHECK(what, ok) do { if (!(ok)) { printf("FAIL %s\n", what); failures++; } } while (0)
static volatile sig_atomic_t alarms;
static void on_alarm(int s) { alarms++; }

static void* loop(void* arg)
{
	uint64_t me;
	pthread_threadid_np(NULL, &me);
	for (int i = 0; i < 5000; i++) {
		struct result r = raw(SYS_getpid, 0, 0, 0, 0);
		if (r.x0 != getpid() || r.carry || r.clobbered) return (void*) 1;
		if (raw(SYS_thread_selfid, 0, 0, 0, 0).x0 != (long) me) return (void*) 2;
	}
	return NULL;
}

// a call made on a stack with little room, as a goroutine's
static long small_result;
static char* small_stack;
__attribute__((naked)) static void on_stack(void* sp, void (*fn)(void))
{
	__asm__("stp x29, x30, [sp, #-16]!\n\tmov x29, sp\n\tmov sp, x0\n\tblr x1\n\tmov sp, x29\n\tldp x29, x30, [sp], #16\n\tret");
}
static void small_call(void) { small_result = raw(SYS_open, (long) "/etc/hosts", O_RDONLY, 0, 0).x0; }

int main(void)
{
	struct result r = raw(SYS_getpid, 0, 0, 0, 0);
	CHECK("getpid", r.x0 == getpid() && !r.carry && r.x1 == 0 && !r.clobbered);
	r = raw(SYS_close, 999, 0, 0, 0);
	CHECK("an error has the carry flag and the errno", r.x0 == EBADF && r.carry && r.x1 == 0);
	r = raw(0, SYS_close, 999, 0, 0);
	CHECK("syscall(): the number in x0", r.x0 == EBADF && r.carry);
	r = raw(SYS_getuid, 0, 0, 0, 0);
	CHECK("the flag is cleared again", r.x0 == getuid() && !r.carry);
	r = raw(9999, 0, 0, 0, 0);
	CHECK("no such call", r.x0 == ENOSYS && r.carry);
	r = raw(SYS_pipe, 0, 0, 0, 0);
	CHECK("pipe has two results", !r.carry && r.x0 > 2 && r.x1 > 2 && write((int) r.x1, "x", 1) == 1);
	close((int) r.x0), close((int) r.x1);
	CHECK("mach_task_self trap", raw(-28, 0, 0, 0, 0).x0 == mach_task_self());
	uint64_t t0 = mach_absolute_time(), t = (uint64_t) raw(-3, 0, 0, 0, 0).x0, t1 = mach_absolute_time();
	CHECK("absolute time trap", t0 <= t && t <= t1);

	r = raw(SYS_fork, 0, 0, 0, 0);
	if (r.x1 == 1)
		_exit(raw(SYS_getpid, 0, 0, 0, 0).x0 != getpid() ? 1 : 42);
	int st = 0;
	CHECK("fork", r.x0 > 0 && waitpid((pid_t) r.x0, &st, 0) == r.x0 && WEXITSTATUS(st) == 42);

	sigset_t block, now;
	sigemptyset(&block), sigaddset(&block, SIGUSR1);
	r = raw(SYS_sigprocmask, SIG_BLOCK, (long) &block, 0, 0);
	sigprocmask(0, NULL, &now);
	CHECK("a changed signal mask stays", !r.carry && sigismember(&now, SIGUSR1));

	struct sigaction sa = { .sa_handler = on_alarm };
	sigaction(SIGALRM, &sa, NULL);
	int fds[2]; char c;
	pipe(fds);
	setitimer(ITIMER_REAL, &(struct itimerval){ .it_value = { 0, 50000 } }, NULL);
	r = raw(SYS_read, fds[0], (long) &c, 1, 0);
	CHECK("a signal interrupts a call", r.carry && r.x0 == EINTR && alarms == 1);

	stack_t ss = { .ss_sp = malloc(65536), .ss_size = 65536 };
	sigaltstack(&ss, NULL);
	small_stack = mmap(NULL, 0x8000, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
	mprotect(small_stack, 0x4000, PROT_NONE);
	on_stack(small_stack + 0x4000 + 256, small_call);
	CHECK("a call with 256 bytes of stack", small_result > 2);

	pthread_t threads[4];
	for (int i = 0; i < 4; i++) pthread_create(&threads[i], NULL, loop, NULL);
	for (int i = 0; i < 4; i++) { void* bad; pthread_join(threads[i], &bad); CHECK("threads", bad == NULL); }
	puts(failures ? "FAIL" : "ok");
	return failures != 0;
}
