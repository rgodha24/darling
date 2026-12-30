// Every Mach call gets its own reply: threads send each other messages, wait, end and start while nested signals run Mach
// calls in their handlers and the parent changes the task's memory. The emulation aborts on a wrong reply. The handlers
// run on the thread's own stack, and one never runs inside itself.
// Run inside Darling: cc signal-mach-calls.c -o t && ./t [seconds]
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <mach/semaphore.h>
#include <mach/task.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
extern mach_port_t mach_reply_port(void);
#define N 6
static time_t end;
static mach_port_t ports[N];
static pthread_t threads[N];
static pthread_rwlock_t alive = PTHREAD_RWLOCK_INITIALIZER;
static atomic_long received, sent, handled, bad, born, nested, elsewhere;
static __thread mach_port_t me;
static __thread int inside[2];
struct msg { mach_msg_header_t h; int value; };
struct rmsg { mach_msg_header_t h; int value; mach_msg_trailer_t t; };

static void check(void)
{
	mach_port_t self = mach_thread_self();
	if (me && self != me)
		bad++;
	mach_port_deallocate(mach_task_self(), self);
}
static void handler(int s)
{
	int which = s == SIGUSR2;
	char* top = pthread_get_stackaddr_np(pthread_self());
	if (inside[which]++)
		nested++;
	if ((char*)&which > top || (char*)&which < top - pthread_get_stacksize_np(pthread_self()))
		elsewhere++;
	check();
	struct rmsg m;
	mach_port_t p = mach_reply_port();
	if (mach_msg(&m.h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof m, p, handled % 3 == 0, 0) != MACH_RCV_TIMED_OUT)
		bad++;
	mach_port_mod_refs(mach_task_self(), p, MACH_PORT_RIGHT_RECEIVE, -1);
	check();
	inside[which]--;
	handled++;
}
static void* worker(void* arg)
{
	int i = (int)(long)arg;
	semaphore_t s;
	semaphore_create(mach_task_self(), &s, SYNC_POLICY_FIFO, 0);
	me = mach_thread_self();
	int rounds = 200 + arc4random_uniform(400);
	while (time(NULL) < end && rounds--) {
		int to = arc4random_uniform(N);
		struct msg m = { { MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND, 0), sizeof m, ports[to], 0, 0, 77 }, to };
		if (mach_msg(&m.h, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof m, 0, 0, 0, 0) == KERN_SUCCESS)
			sent++;
		check();
		struct rmsg r;
		kern_return_t kr = mach_msg(&r.h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof r, ports[i], arc4random_uniform(4), 0);
		if (kr == KERN_SUCCESS) {
			received++;
			if (r.h.msgh_id != 77 || r.value != i)
				bad++;
		} else if (kr != MACH_RCV_TIMED_OUT && kr != MACH_RCV_INTERRUPTED)
			bad++;
		mach_timespec_t w = { 0, (int)arc4random_uniform(1000000) };
		kr = semaphore_timedwait(s, w);
		if (kr != KERN_OPERATION_TIMED_OUT && kr != KERN_ABORTED)
			bad++;
		check();
	}
	semaphore_destroy(mach_task_self(), s);
	return NULL;
}
static void* keeper(void* arg)
{
	int i = (int)(long)arg;
	while (time(NULL) < end) {
		pthread_rwlock_wrlock(&alive);
		pthread_create(&threads[i], NULL, worker, arg);
		pthread_t t = threads[i];
		pthread_rwlock_unlock(&alive);
		born++;
		pthread_join(t, NULL);
		pthread_rwlock_wrlock(&alive);
		threads[i] = 0;
		pthread_rwlock_unlock(&alive);
	}
	return NULL;
}
static int run(void)
{
	pthread_t keepers[N];
	struct sigaction sa = { .sa_handler = handler, .sa_flags = SA_RESTART };
	sigaction(SIGUSR1, &sa, NULL);
	sigaction(SIGUSR2, &sa, NULL);
	for (int i = 0; i < N; i++) {
		mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &ports[i]);
		pthread_create(&keepers[i], NULL, keeper, (void*)(long)i);
	}
	while (time(NULL) < end) {
		pthread_rwlock_rdlock(&alive);
		int i = arc4random_uniform(N);
		if (threads[i])
			pthread_kill(threads[i], arc4random_uniform(2) ? SIGUSR1 : SIGUSR2);
		pthread_rwlock_unlock(&alive);
		usleep(arc4random_uniform(200));
	}
	for (int i = 0; i < N; i++)
		pthread_join(keepers[i], NULL);
	printf("%ld sent, %ld received, %ld handlers, %ld threads, %ld wrong replies, %ld handlers inside themselves, %ld on another stack\n",
		sent, received, handled, born, bad, nested, elsewhere);
	return bad || nested || elsewhere;
}
int main(int argc, char** argv)
{
	int status;
	long changes = 0;
	end = time(NULL) + (argc > 1 ? atoi(argv[1]) : 10);
	pid_t child = fork();
	if (child == 0)
		exit(run());
	task_t task;
	usleep(100000);
	if (task_for_pid(mach_task_self(), child, &task))
		return 9;
	alarm(end - time(NULL) + 20);
	while (time(NULL) < end) {
		mach_vm_address_t a = 0;
		if (mach_vm_allocate(task, &a, 65536, VM_FLAGS_ANYWHERE) == KERN_SUCCESS && mach_vm_deallocate(task, a, 65536) == KERN_SUCCESS)
			changes++;
		usleep(arc4random_uniform(1000));
	}
	waitpid(child, &status, 0);
	printf("%s: %ld memory changes, status %#x\n", status ? "not ok" : "ok", changes, status);
	return status != 0;
}
