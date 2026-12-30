// proc_pidinfo() with PROC_PIDLISTTHREADS gives the handles of the threads, each of which PROC_PIDTHREADINFO takes, and
// with PROC_PIDLISTTHREADIDS their IDs, which pthread_threadid_np() returns and PROC_PIDTHREADID64INFO takes
// (proc_pidlistthreads() in bsd/kern/proc_info.c, fill_taskthreadlist() in osfmk/kern/bsd_kern.c).
#include <errno.h>
#include <libproc.h>
#include <mach/mach.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/proc_info.h>
#include <unistd.h>

#ifndef PROC_PIDLISTTHREADIDS
#define PROC_PIDLISTTHREADIDS 28 // bsd/sys/proc_info_private.h
#endif

#define THREADS 3
static int failures;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); ++failures; } } while (0)

static uint64_t ids[THREADS + 1], handles[THREADS + 1];
static int started, stop;
static void* run(void* arg) {
	int i = (int)(intptr_t)arg;
	char name[16];
	snprintf(name, sizeof(name), "worker %d", i);
	pthread_setname_np(name);
	pthread_threadid_np(NULL, &ids[i]);
	thread_identifier_info_data_t info;
	mach_msg_type_number_t count = THREAD_IDENTIFIER_INFO_COUNT;
	thread_info(pthread_mach_thread_np(pthread_self()), THREAD_IDENTIFIER_INFO, (thread_info_t)&info, &count);
	handles[i] = info.thread_handle;
	__atomic_add_fetch(&started, 1, __ATOMIC_ACQ_REL);
	while (i != 0 && !__atomic_load_n(&stop, __ATOMIC_ACQUIRE))
		usleep(1000);
	return NULL;
}

static int has(const uint64_t* list, int count, uint64_t value) {
	int found = 0;
	for (int i = 0; i < count; i++)
		found += list[i] == value;
	return found;
}

static void check_list(pid_t pid) {
	uint64_t list[16];
	struct proc_threadinfo info;

	int size = proc_pidinfo(pid, PROC_PIDLISTTHREADS, 0, list, sizeof(list));
	CHECK(size == (THREADS + 1) * 8, "PROC_PIDLISTTHREADS: %d bytes, errno %d", size, errno);
	for (int i = 0; i <= THREADS; i++) {
		CHECK(has(list, size / 8, handles[i]) == 1, "the handle of thread %d is not in the list once", i);
		memset(&info, 0, sizeof(info));
		int ret = proc_pidinfo(pid, PROC_PIDTHREADINFO, i < size / 8 ? list[i] : 0, &info, sizeof(info));
		CHECK(ret == sizeof(info) && strncmp(info.pth_name, "worker ", 7) == 0, "PROC_PIDTHREADINFO of entry %d: %d, \"%s\"", i, ret, info.pth_name);
	}

	size = proc_pidinfo(pid, PROC_PIDLISTTHREADIDS, 0, list, sizeof(list));
	CHECK(size == (THREADS + 1) * 8, "PROC_PIDLISTTHREADIDS: %d bytes, errno %d", size, errno);
	for (int i = 0; i <= THREADS; i++) {
		CHECK(has(list, size / 8, ids[i]) == 1, "the ID of thread %d is not in the list once", i);
		CHECK(proc_pidinfo(pid, PROC_PIDTHREADID64INFO, ids[i], &info, sizeof(info)) == sizeof(info), "PROC_PIDTHREADID64INFO of thread %d", i);
	}

	size = proc_pidinfo(pid, PROC_PIDLISTTHREADS, 0, list, 2 * sizeof(list[0]));
	CHECK(size == 16, "a list of two: %d bytes", size);
	errno = 0;
	size = proc_pidinfo(pid, PROC_PIDLISTTHREADS, 0, list, 4);
	CHECK(size <= 0 && errno == ENOMEM, "a buffer for less than one: %d, errno %d", size, errno);
}

int main(void) {
	pthread_t threads[THREADS];
	run(NULL);
	for (int i = 0; i < THREADS; i++)
		pthread_create(&threads[i], NULL, run, (void*)(intptr_t)(i + 1));
	while (__atomic_load_n(&started, __ATOMIC_ACQUIRE) <= THREADS)
		usleep(1000);

	check_list(getpid());
	__atomic_store_n(&stop, 1, __ATOMIC_RELEASE);
	for (int i = 0; i < THREADS; i++)
		pthread_join(threads[i], NULL);
	printf("%s lists of the threads of a process\n", failures ? "FAIL" : "PASS");
	return failures != 0;
}
