// PT_STEP: the first thread of a traced process runs one instruction and stops again (ptrace(2); bsd/kern/mach_process.c).
//
//   1. attached with PT_ATTACHEXC, exception port for every exception, as debuggers do: the step raises EXC_BREAKPOINT with
//      the codes EXC_ARM_BREAKPOINT (EXC_I386_SGL on Intel) and 0. The debugger refuses it (KERN_FAILURE); the exception then
//      becomes a SIGTRAP, which the tracer gets as EXC_SOFTWARE with EXC_SOFT_SIGNAL and the signal number, like every other
//      signal (issignal_locked() in bsd/kern/kern_sig.c). It accepts that (KERN_SUCCESS): the process never sees the signal.
//      After ten steps PT_CONTINUE lets it run to its end.
//   2. PT_TRACE_ME and exec: waitpid() reports each step as a stop by SIGTRAP.
//
// Needs the right to get a child's task port, as debugger-session.c.
#include <errno.h>
#include <mach-o/dyld.h>
#include <mach/exception.h>
#include <mach/mach.h>
#include <mach/mach_error.h>
#include <signal.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <unistd.h>

#if defined(__arm64__)
typedef arm_thread_state64_t regs_t;
#define REGS ARM_THREAD_STATE64
#define REGS_COUNT ARM_THREAD_STATE64_COUNT
#define PC(r) arm_thread_state64_get_pc(r)
#define STEP_CODE 1 /* EXC_ARM_BREAKPOINT */
#define LONGEST 4
#else
typedef x86_thread_state64_t regs_t;
#define REGS x86_THREAD_STATE64
#define REGS_COUNT x86_THREAD_STATE64_COUNT
#define PC(r) ((r).__rip)
#define STEP_CODE 1 /* EXC_I386_SGL */
#define LONGEST 15
#endif

#pragma pack(4)
typedef struct {
	mach_msg_header_t head;
	mach_msg_body_t body;
	mach_msg_port_descriptor_t thread, task;
	NDR_record_t ndr;
	exception_type_t exception;
	mach_msg_type_number_t code_count;
	int64_t code[2];
	mach_msg_trailer_t trailer;
} request_t;
typedef struct {
	mach_msg_header_t head;
	NDR_record_t ndr;
	kern_return_t ret;
} reply_t;
#pragma pack()

extern char** environ;
static char self[4096];
static int failures;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); ++failures; } } while (0)

static mach_port_t port;

static int receive(request_t* req) {
	kern_return_t kr = mach_msg(&req->head, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof *req, port, 5000, MACH_PORT_NULL);
	CHECK(kr == KERN_SUCCESS, "no exception: %s", mach_error_string(kr));
	return kr == KERN_SUCCESS;
}

static void answer(const request_t* req, kern_return_t ret) {
	reply_t rep = { .ndr = NDR_record, .ret = ret };
	rep.head.msgh_bits = MACH_MSGH_BITS(MACH_MSGH_BITS_REMOTE(req->head.msgh_bits), 0);
	rep.head.msgh_size = sizeof rep;
	rep.head.msgh_remote_port = req->head.msgh_remote_port;
	rep.head.msgh_id = req->head.msgh_id + 100;
	kern_return_t kr = mach_msg(&rep.head, MACH_SEND_MSG, sizeof rep, 0, MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	CHECK(kr == KERN_SUCCESS, "reply: %s", mach_error_string(kr));
	mach_port_deallocate(mach_task_self(), req->thread.name);
	mach_port_deallocate(mach_task_self(), req->task.name);
}

static uint64_t pc_of(mach_port_t thread) {
	regs_t regs;
	mach_msg_type_number_t count = REGS_COUNT;
	kern_return_t kr = thread_get_state(thread, REGS, (thread_state_t)&regs, &count);
	CHECK(kr == KERN_SUCCESS, "thread_get_state: %s", mach_error_string(kr));
	return kr == KERN_SUCCESS ? PC(regs) : 0;
}

static void with_exceptions(void) {
	char* args[] = { self, "child", NULL };
	posix_spawnattr_t attr;
	posix_spawnattr_init(&attr);
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_START_SUSPENDED);
	pid_t pid;
	int err = posix_spawn(&pid, self, NULL, &attr, args, environ);
	CHECK(err == 0, "posix_spawn: %s", strerror(err));
	if (err)
		return;

	task_t task;
	kern_return_t kr = task_for_pid(mach_task_self(), pid, &task);
	CHECK(kr == KERN_SUCCESS, "task_for_pid: %s", mach_error_string(kr));
	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &port);
	mach_port_insert_right(mach_task_self(), port, port, MACH_MSG_TYPE_MAKE_SEND);
	kr = task_set_exception_ports(task, EXC_MASK_ALL, port, EXCEPTION_DEFAULT | MACH_EXCEPTION_CODES, THREAD_STATE_NONE);
	CHECK(kr == KERN_SUCCESS, "task_set_exception_ports: %s", mach_error_string(kr));
	CHECK(ptrace(PT_ATTACHEXC, pid, 0, 0) == 0, "PT_ATTACHEXC: %s", strerror(errno));

	request_t req;
	if (!receive(&req))
		goto done;
	CHECK(req.exception == EXC_SOFTWARE && req.code[0] == EXC_SOFT_SIGNAL && req.code[1] == SIGSTOP,
	      "attach: exception %d, codes %#llx %#llx", req.exception, req.code[0], req.code[1]);

	errno = 0;
	CHECK(ptrace(PT_STEP, pid, 0, 0) == -1 && errno == ENOTSUP, "PT_STEP with another address: %s", strerror(errno));
	errno = 0;
	CHECK(ptrace(PT_STEP, pid, (caddr_t)1, 1000) == -1 && errno == EINVAL, "PT_STEP with a bad signal: %s", strerror(errno));

	int moved = 0;
	for (int i = 0; i < 10; i++) {
		const uint64_t before = pc_of(req.thread.name);
		CHECK(ptrace(PT_STEP, pid, (caddr_t)1, 0) == 0, "PT_STEP: %s", strerror(errno));
		answer(&req, KERN_SUCCESS);
		if (!receive(&req))
			goto done;
		CHECK(req.exception == EXC_BREAKPOINT && req.code_count == 2 && req.code[0] == STEP_CODE && req.code[1] == 0,
		      "step %d: exception %d, codes %#llx %#llx", i, req.exception, req.code[0], req.code[1]);
		const uint64_t after = pc_of(req.thread.name);
		moved += after > before && after <= before + LONGEST;
		answer(&req, KERN_FAILURE);
		if (!receive(&req))
			goto done;
		CHECK(req.exception == EXC_SOFTWARE && req.code[0] == EXC_SOFT_SIGNAL && req.code[1] == SIGTRAP,
		      "step %d, refused: exception %d, codes %#llx %#llx", i, req.exception, req.code[0], req.code[1]);
		CHECK(pc_of(req.thread.name) == after, "step %d: the pc is not where the step ended", i);
	}
	CHECK(moved >= 5, "only %d of 10 steps went to the next instruction", moved);

	CHECK(ptrace(PT_CONTINUE, pid, (caddr_t)1, 0) == 0, "PT_CONTINUE: %s", strerror(errno));
	answer(&req, KERN_SUCCESS);
	int status = 0;
	while (waitpid(pid, &status, 0) == pid && WIFSTOPPED(status)) {}
	CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 7, "wait status %#x", status);
	return;
done:
	kill(pid, SIGKILL);
	waitpid(pid, NULL, 0);
}

static void with_signals(void) {
	pid_t pid = fork();
	if (pid == 0) {
		ptrace(PT_TRACE_ME, 0, 0, 0);
		execl(self, self, "child", NULL);
		_exit(1);
	}
	int status = 0;
	CHECK(waitpid(pid, &status, 0) == pid && WIFSTOPPED(status) && WSTOPSIG(status) == SIGTRAP, "exec: wait status %#x", status);
	for (int i = 0; i < 10 && WIFSTOPPED(status); i++) {
		CHECK(ptrace(PT_STEP, pid, (caddr_t)1, 0) == 0, "PT_STEP: %s", strerror(errno));
		status = 0;
		CHECK(waitpid(pid, &status, 0) == pid && WIFSTOPPED(status) && WSTOPSIG(status) == SIGTRAP, "step %d: wait status %#x", i, status);
	}
	CHECK(ptrace(PT_CONTINUE, pid, (caddr_t)1, 0) == 0, "PT_CONTINUE: %s", strerror(errno));
	CHECK(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 7, "exit: wait status %#x", status);
}

static void timed_out(int sig) {
	static const char msg[] = "FAIL: timed out\nFAIL PT_STEP\n";
	write(1, msg, sizeof(msg) - 1);
	_exit(1);
}

int main(int argc, char** argv) {
	if (argc > 1)
		return 7;
	setvbuf(stdout, NULL, _IONBF, 0);
	uint32_t size = sizeof(self);
	_NSGetExecutablePath(self, &size);
	signal(SIGALRM, timed_out);
	alarm(20);
	with_exceptions();
	with_signals();
	printf("%s PT_STEP\n", failures ? "FAIL" : "PASS");
	return failures != 0;
}
