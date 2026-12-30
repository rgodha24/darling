// A thread that waits in the server is asked to change the memory of its task (by another process) while signals arrive.
// Every wait must end, with its own result. Run inside Darling: cc signal-during-s2c.c -o t && ./t [seconds]
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <mach/semaphore.h>
#include <mach/task.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static time_t end;
static pid_t child;
static long sent, changes;
static volatile sig_atomic_t signals;

static void handler(int s)
{
	mach_port_deallocate(mach_task_self(), mach_thread_self());
	signals++;
}

static int run(void)
{
	mach_port_t me = mach_thread_self();
	semaphore_t semaphore;
	long rounds = 0, bad = 0;
	struct sigaction sa = { .sa_handler = handler, .sa_flags = SA_RESTART };

	sigaction(SIGUSR1, &sa, NULL);
	semaphore_create(mach_task_self(), &semaphore, SYNC_POLICY_FIFO, 0);
	while (time(NULL) < end) {
		rounds++;
		mach_port_t self = mach_thread_self();
		if (self != me)
			bad++;
		mach_port_deallocate(mach_task_self(), self);
		mach_timespec_t wait = { 0, 3000000 };
		kern_return_t kr = semaphore_timedwait(semaphore, wait);
		if (kr != KERN_OPERATION_TIMED_OUT && kr != KERN_ABORTED)
			bad++;
	}
	printf("%ld waits, %ld signals, %ld wrong\n", rounds, (long)signals, bad);
	return bad != 0;
}

static void* interrupt(void* arg)
{
	while (time(NULL) < end) {
		kill(child, SIGUSR1);
		sent++;
		usleep(arc4random_uniform(500));
	}
	return NULL;
}

static void* watch(void* arg)
{
	sleep(end - time(NULL) + 15);
	printf("not ok: hang after %ld changes, %ld signals\n", changes, sent);
	fflush(stdout);
	kill(child, SIGKILL);
	_exit(1);
}

int main(int argc, char** argv)
{
	task_t task;
	pthread_t watcher, sender;
	int status;

	end = time(NULL) + (argc > 1 ? atoi(argv[1]) : 10);
	signal(SIGUSR1, SIG_IGN);
	child = fork();
	if (child == 0)
		exit(run());
	usleep(300000);
	if (task_for_pid(mach_task_self(), child, &task)) {
		printf("cannot get the child's task\n");
		kill(child, SIGKILL);
		return 9;
	}
	pthread_create(&watcher, NULL, watch, NULL);
	pthread_create(&sender, NULL, interrupt, NULL);
	while (time(NULL) < end) {
		mach_vm_address_t address = 0;
		if (mach_vm_allocate(task, &address, 65536, VM_FLAGS_ANYWHERE) == KERN_SUCCESS && mach_vm_deallocate(task, address, 65536) == KERN_SUCCESS)
			changes++;
		usleep(arc4random_uniform(1000));
	}
	waitpid(child, &status, 0);
	pthread_join(sender, NULL);
	printf("%s: %ld changes, %ld signals sent\n", status ? "not ok" : "ok", changes, sent);
	return status != 0;
}
