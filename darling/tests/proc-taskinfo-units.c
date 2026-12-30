// The memory, time and scheduling fields of proc_pidinfo(PROC_PIDTASKINFO), against what the program itself does and what
// task_info(MACH_TASK_BASIC_INFO), task_info(TASK_VM_INFO), proc_pid_rusage() and getrusage() say. The sizes are in bytes
// (<sys/proc_info.h>, <mach/task_info.h>, getrusage(2)).
#include <libproc.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/sysctl.h>
#include <sys/wait.h>
#include <unistd.h>

#define MB (1024ull * 1024)
static int failures;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); ++failures; } } while (0)

static struct proc_taskinfo info(pid_t pid) {
	struct proc_taskinfo ti;
	memset(&ti, 0xff, sizeof(ti));
	int size = proc_pidinfo(pid, PROC_PIDTASKINFO, 0, &ti, sizeof(ti));
	CHECK(size == sizeof(ti), "proc_pidinfo(%d): %d", pid, size);
	return ti;
}

static void check_near(const char* what, uint64_t value, uint64_t expected) {
	CHECK(value > expected - 24 * MB && value < expected + 24 * MB, "%s: %llu, expected about %llu", what, value, expected);
}

static volatile int stop;
static void* spin(void* arg) {
	while (!stop) {}
	return NULL;
}

int main(void) {
	const uint64_t before = info(getpid()).pti_resident_size;
	const size_t size = 200 * MB;
	char* memory = malloc(size);
	memset(memory, 1, size);

	struct proc_taskinfo ti = info(getpid());
	check_near("pti_resident_size", ti.pti_resident_size, before + size);
	CHECK(ti.pti_virtual_size > size, "pti_virtual_size %llu", ti.pti_virtual_size);
	CHECK(ti.pti_policy == POLICY_TIMESHARE, "pti_policy %d", ti.pti_policy);
	CHECK(ti.pti_priority == 31, "pti_priority %d", ti.pti_priority);
	CHECK(ti.pti_faults > 0, "pti_faults %d", ti.pti_faults);

	mach_task_basic_info_data_t basic;
	mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
	CHECK(task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&basic, &count) == KERN_SUCCESS, "MACH_TASK_BASIC_INFO");
	check_near("MACH_TASK_BASIC_INFO resident_size", basic.resident_size, ti.pti_resident_size);
	CHECK(basic.resident_size_max >= basic.resident_size - MB, "resident_size_max %llu", basic.resident_size_max);
	task_vm_info_data_t vm;
	count = TASK_VM_INFO_COUNT;
	CHECK(task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&vm, &count) == KERN_SUCCESS, "TASK_VM_INFO");
	check_near("TASK_VM_INFO resident_size", vm.resident_size, ti.pti_resident_size);
	CHECK(vm.phys_footprint > size && vm.phys_footprint < ti.pti_resident_size + 24 * MB, "phys_footprint %llu", vm.phys_footprint);
	CHECK(vm.page_size == vm_page_size, "page_size %d", vm.page_size);
	struct rusage_info_v4 ri;
	CHECK(proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t*)&ri) == 0, "proc_pid_rusage");
	check_near("ri_resident_size", ri.ri_resident_size, ti.pti_resident_size);
	struct rusage ru;
	getrusage(RUSAGE_SELF, &ru);
	check_near("ru_maxrss", ru.ru_maxrss, ti.pti_resident_size);

	uint64_t memsize = 0;
	size_t length = sizeof(memsize);
	sysctlbyname("hw.memsize", &memsize, &length, NULL, 0);
	CHECK(memsize > 512 * MB && memsize >= (uint64_t)sysconf(_SC_PHYS_PAGES) * sysconf(_SC_PAGESIZE), "hw.memsize %llu", memsize);
	vm_statistics64_data_t vs;
	count = HOST_VM_INFO64_COUNT;
	CHECK(host_statistics64(mach_host_self(), HOST_VM_INFO64, (host_info64_t)&vs, &count) == KERN_SUCCESS, "HOST_VM_INFO64");
	const uint64_t pages = (uint64_t)vs.free_count + vs.active_count + vs.inactive_count + vs.wire_count + vs.compressor_page_count;
	CHECK(pages * vm_page_size > memsize / 2 && pages * vm_page_size < memsize * 5 / 4, "%llu pages of %lu for %llu bytes", pages, vm_page_size, memsize);

	const int32_t switches = info(getpid()).pti_csw;
	for (int i = 0; i < 20; i++)
		usleep(1000);
	ti = info(getpid());
	CHECK(ti.pti_csw >= switches + 20, "pti_csw %d, then %d", switches, ti.pti_csw);

	// two threads that run, and the time of one that has ended
	pthread_t threads[2];
	for (int i = 0; i < 2; i++)
		pthread_create(&threads[i], NULL, spin, NULL);
	usleep(300000);
	ti = info(getpid());
	CHECK(ti.pti_threadnum == 3, "pti_threadnum %d", ti.pti_threadnum);
	CHECK(ti.pti_numrunning >= 2, "pti_numrunning %d", ti.pti_numrunning);
	CHECK(ti.pti_threads_user > 0 && ti.pti_threads_user <= ti.pti_total_user, "pti_threads_user %llu of %llu", ti.pti_threads_user, ti.pti_total_user);
	stop = 1;
	for (int i = 0; i < 2; i++)
		pthread_join(threads[i], NULL);
	ti = info(getpid());
	mach_timebase_info_data_t tb;
	mach_timebase_info(&tb);
	getrusage(RUSAGE_SELF, &ru);
	const double user = (double)ti.pti_total_user * tb.numer / tb.denom / 1e9, expected = ru.ru_utime.tv_sec + ru.ru_utime.tv_usec / 1e6;
	CHECK(user > expected - 0.1 && user < expected + 0.1, "pti_total_user %f s, getrusage() %f s", user, expected);

	// another process
	pid_t child = fork();
	if (child == 0) {
		setpriority(PRIO_PROCESS, 0, 5);
		sleep(5);
		_exit(0);
	}
	usleep(100000);
	ti = info(child);
	CHECK(ti.pti_priority == 26, "pti_priority after nice 5: %d", ti.pti_priority);
	CHECK(ti.pti_virtual_size > size, "pti_virtual_size of the child %llu", ti.pti_virtual_size);
	kill(child, SIGKILL);
	waitpid(child, NULL, 0);

	printf("%s sizes and counts of a process\n", failures ? "FAIL" : "PASS");
	return failures != 0;
}
