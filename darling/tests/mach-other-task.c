// The Mach calls that debuggers, profilers and garbage collectors make about threads and memory, for the caller's own task
// and for another process: thread_get_state() and thread_set_state() with every arm64 flavor, thread_suspend() and
// thread_resume(), task_suspend(), task_threads(), thread_info(), mach_vm_region(), mach_vm_region_recurse(),
// mach_vm_read_overwrite(), mach_vm_write(), mach_vm_protect().
//
// Contracts: osfmk/kern/thread_act.c, osfmk/arm64/status.c, osfmk/kern/thread.c, osfmk/vm/vm_map.c and vm_user.c of XNU,
// <mach/thread_info.h>, <mach/arm/thread_status.h>.
#include <errno.h>
#include <mach/mach.h>
#include <mach/mach_error.h>
#include <mach/mach_vm.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

static int failures;
static const char* who;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: %s: ", who); printf(__VA_ARGS__); printf("\n"); ++failures; } } while (0)

struct shared {
	uint64_t spinner_id, counter, register_seen;
	char* pages; // one readable and writable, one read only
	int ready, leave, ended;
};
static struct shared* shared;

// Counts in x20 and in memory; x21 holds a mark until somebody changes it
static void* spin(void* arg) {
	pthread_threadid_np(NULL, &shared->spinner_id);
	pthread_setname_np("spinner");
	uint64_t seen;
	__asm__ volatile(
		"mov x20, #0\n mov x21, #0x1234\n"
		"1: add x20, x20, #1\n str x20, [%[counter]]\n ldr w22, [%[leave]]\n cbz w22, 1b\n"
		"mov %[seen], x21\n"
		: [seen] "=r"(seen) : [counter] "r"(&shared->counter), [leave] "r"(&shared->leave) : "x20", "x21", "x22", "memory", "cc");
	shared->register_seen = seen;
	__atomic_store_n(&shared->ended, 1, __ATOMIC_RELEASE);
	return NULL;
}

static void start(pthread_t* thread) {
	shared->pages = mmap(NULL, 2 * getpagesize(), PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
	strcpy(shared->pages, "first page");
	strcpy(shared->pages + getpagesize(), "second page");
	mprotect(shared->pages + getpagesize(), getpagesize(), PROT_READ);
	pthread_create(thread, NULL, spin, NULL);
	__atomic_store_n(&shared->ready, 1, __ATOMIC_RELEASE);
}

static int counts(void) {
	uint64_t before = __atomic_load_n(&shared->counter, __ATOMIC_RELAXED);
	usleep(20000);
	return __atomic_load_n(&shared->counter, __ATOMIC_RELAXED) != before;
}

static void check_task(task_t task) {
	const char* const pages = shared->pages;
	const mach_vm_size_t page = getpagesize();
	kern_return_t kr;
	mach_msg_type_number_t count;

	// the threads, and the spinner among them
	thread_act_array_t threads;
	mach_msg_type_number_t thread_count = 0;
	kr = task_threads(task, &threads, &thread_count);
	CHECK(kr == KERN_SUCCESS && thread_count == 2, "task_threads: %s, %u threads", mach_error_string(kr), thread_count);
	if (kr != KERN_SUCCESS)
		return;
	thread_t spinner = MACH_PORT_NULL;
	for (unsigned i = 0; i < thread_count; i++) {
		thread_identifier_info_data_t id;
		count = THREAD_IDENTIFIER_INFO_COUNT;
		kr = thread_info(threads[i], THREAD_IDENTIFIER_INFO, (thread_info_t)&id, &count);
		CHECK(kr == KERN_SUCCESS && id.thread_handle != 0, "THREAD_IDENTIFIER_INFO: %s", mach_error_string(kr));
		if (id.thread_id == shared->spinner_id)
			spinner = threads[i];
	}
	CHECK(spinner != MACH_PORT_NULL, "the spinner is not among the threads");
	if (spinner == MACH_PORT_NULL)
		return;

	thread_basic_info_data_t basic;
	count = THREAD_BASIC_INFO_COUNT;
	kr = thread_info(spinner, THREAD_BASIC_INFO, (thread_info_t)&basic, &count);
	CHECK(kr == KERN_SUCCESS && basic.run_state == TH_STATE_RUNNING && basic.suspend_count == 0, "THREAD_BASIC_INFO: %s, state %d, suspended %d", mach_error_string(kr), basic.run_state, basic.suspend_count);
	thread_extended_info_data_t extended;
	count = THREAD_EXTENDED_INFO_COUNT;
	kr = thread_info(spinner, THREAD_EXTENDED_INFO, (thread_info_t)&extended, &count);
	CHECK(kr == KERN_SUCCESS && strcmp(extended.pth_name, "spinner") == 0, "THREAD_EXTENDED_INFO: %s, \"%s\"", mach_error_string(kr), extended.pth_name);

	// a running thread: XNU stops it for the call, reads the registers and lets it go on
	arm_thread_state64_t regs;
	count = ARM_THREAD_STATE64_COUNT;
	kr = thread_get_state(spinner, ARM_THREAD_STATE64, (thread_state_t)&regs, &count);
	CHECK(kr == KERN_SUCCESS && regs.__x[21] == 0x1234 && regs.__x[20] != 0, "state of a running thread: %s, x20 %#llx, x21 %#llx", mach_error_string(kr), regs.__x[20], regs.__x[21]);
	CHECK(counts(), "the thread does not go on after thread_get_state()");

	// suspended twice, resumed twice
	CHECK((kr = thread_suspend(spinner)) == KERN_SUCCESS, "thread_suspend: %s", mach_error_string(kr));
	CHECK(!counts(), "the thread runs while it is suspended");
	CHECK((kr = thread_suspend(spinner)) == KERN_SUCCESS, "the second thread_suspend: %s", mach_error_string(kr));
	count = THREAD_BASIC_INFO_COUNT;
	thread_info(spinner, THREAD_BASIC_INFO, (thread_info_t)&basic, &count);
	CHECK(basic.suspend_count == 2, "suspend_count %d", basic.suspend_count);

	count = ARM_THREAD_STATE64_COUNT;
	kr = thread_get_state(spinner, ARM_THREAD_STATE64, (thread_state_t)&regs, &count);
	CHECK(kr == KERN_SUCCESS && count == ARM_THREAD_STATE64_COUNT, "ARM_THREAD_STATE64: %s, count %u", mach_error_string(kr), count);
	const uint64_t counter = __atomic_load_n(&shared->counter, __ATOMIC_RELAXED);
	CHECK(regs.__x[20] == counter || regs.__x[20] == counter + 1, "x20 %llu, in memory %llu", regs.__x[20], counter);

	arm_unified_thread_state_t unified;
	count = ARM_UNIFIED_THREAD_STATE_COUNT;
	kr = thread_get_state(spinner, ARM_THREAD_STATE, (thread_state_t)&unified, &count);
	CHECK(kr == KERN_SUCCESS && unified.ash.flavor == ARM_THREAD_STATE64 && unified.ash.count == ARM_THREAD_STATE64_COUNT
	      && memcmp(&unified.ts_64, &regs, sizeof(regs)) == 0, "ARM_THREAD_STATE: %s", mach_error_string(kr));
	arm_neon_state64_t neon;
	count = ARM_NEON_STATE64_COUNT;
	kr = thread_get_state(spinner, ARM_NEON_STATE64, (thread_state_t)&neon, &count);
	CHECK(kr == KERN_SUCCESS, "ARM_NEON_STATE64: %s", mach_error_string(kr));
	kr = thread_set_state(spinner, ARM_NEON_STATE64, (thread_state_t)&neon, count);
	CHECK(kr == KERN_SUCCESS, "set ARM_NEON_STATE64: %s", mach_error_string(kr));
	arm_exception_state64_t exception;
	count = ARM_EXCEPTION_STATE64_COUNT;
	kr = thread_get_state(spinner, ARM_EXCEPTION_STATE64, (thread_state_t)&exception, &count);
	CHECK(kr == KERN_SUCCESS && count == ARM_EXCEPTION_STATE64_COUNT, "ARM_EXCEPTION_STATE64: %s, count %u", mach_error_string(kr), count);
	arm_debug_state64_t debug;
	count = ARM_DEBUG_STATE64_COUNT;
	kr = thread_get_state(spinner, ARM_DEBUG_STATE64, (thread_state_t)&debug, &count);
	CHECK(kr == KERN_SUCCESS && debug.__mdscr_el1 == 0, "ARM_DEBUG_STATE64: %s", mach_error_string(kr));

	// flavors and counts that a 64-bit thread does not have
	natural_t raw[1024];
	const int refused[] = { ARM_THREAD_STATE32, ARM_EXCEPTION_STATE, ARM_DEBUG_STATE, ARM_DEBUG_STATE32, ARM_NEON_STATE, 1000, -1 };
	for (unsigned i = 0; i < sizeof(refused) / sizeof(refused[0]); i++) {
		count = THREAD_STATE_MAX;
		kr = thread_get_state(spinner, refused[i], raw, &count);
		CHECK(kr == KERN_INVALID_ARGUMENT, "flavor %d: %s", refused[i], mach_error_string(kr));
	}
	count = ARM_THREAD_STATE64_COUNT - 1;
	kr = thread_get_state(spinner, ARM_THREAD_STATE64, raw, &count);
	CHECK(kr == KERN_INVALID_ARGUMENT, "a count that is too small: %s", mach_error_string(kr));

	regs.__x[21] = 0x5678;
	kr = thread_set_state(spinner, ARM_THREAD_STATE64, (thread_state_t)&regs, ARM_THREAD_STATE64_COUNT);
	CHECK(kr == KERN_SUCCESS, "set ARM_THREAD_STATE64: %s", mach_error_string(kr));
	CHECK((kr = thread_resume(spinner)) == KERN_SUCCESS && !counts(), "resumed once of twice: %s", mach_error_string(kr));
	CHECK((kr = thread_resume(spinner)) == KERN_SUCCESS && counts(), "resumed twice of twice: %s", mach_error_string(kr));
	CHECK((kr = thread_resume(spinner)) == KERN_FAILURE, "a resume too many: %s", mach_error_string(kr));

	// the regions
	mach_vm_address_t address = (mach_vm_address_t)pages;
	mach_vm_size_t size = 0;
	vm_region_basic_info_data_64_t region;
	mach_port_t object;
	count = VM_REGION_BASIC_INFO_COUNT_64;
	kr = mach_vm_region(task, &address, &size, VM_REGION_BASIC_INFO_64, (vm_region_info_t)&region, &count, &object);
	CHECK(kr == KERN_SUCCESS && address <= (mach_vm_address_t)pages && address + size == (mach_vm_address_t)pages + page && region.protection == (VM_PROT_READ | VM_PROT_WRITE),
	      "mach_vm_region of the first page: %s, %#llx + %#llx, protection %d", mach_error_string(kr), address, size, region.protection);
	address = (mach_vm_address_t)pages + page;
	natural_t depth = 0;
	vm_region_submap_info_data_64_t submap;
	count = VM_REGION_SUBMAP_INFO_COUNT_64;
	kr = mach_vm_region_recurse(task, &address, &size, &depth, (vm_region_recurse_info_t)&submap, &count);
	CHECK(kr == KERN_SUCCESS && address == (mach_vm_address_t)pages + page && submap.protection == VM_PROT_READ,
	      "mach_vm_region_recurse of the second page: %s, %#llx + %#llx, protection %d", mach_error_string(kr), address, size, submap.protection);
	// all of them, in order and not empty
	mach_vm_address_t last = 0;
	int regions = 0;
	for (address = 0;; address += size) {
		count = VM_REGION_BASIC_INFO_COUNT_64;
		kr = mach_vm_region(task, &address, &size, VM_REGION_BASIC_INFO_64, (vm_region_info_t)&region, &count, &object);
		if (kr != KERN_SUCCESS)
			break;
		CHECK(address >= last && size > 0, "region %#llx + %#llx after %#llx", address, size, last);
		last = address + size;
		++regions;
	}
	CHECK(kr == KERN_INVALID_ADDRESS && regions > 5, "the walk ends after %d regions: %s", regions, mach_error_string(kr));

	// the memory
	char text[32];
	mach_vm_size_t got = 0;
	kr = mach_vm_read_overwrite(task, (mach_vm_address_t)pages + page, 12, (mach_vm_address_t)text, &got);
	CHECK(kr == KERN_SUCCESS && got == 12 && strcmp(text, "second page") == 0, "mach_vm_read_overwrite: %s", mach_error_string(kr));
	kr = mach_vm_read_overwrite(task, 8, 8, (mach_vm_address_t)text, &got);
	CHECK(kr == KERN_INVALID_ADDRESS, "a read of nothing: %s", mach_error_string(kr));
	vm_offset_t data;
	count = 0;
	kr = mach_vm_read(task, (mach_vm_address_t)pages, 2 * page, &data, &count);
	CHECK(kr == KERN_SUCCESS && count == 2 * page && strcmp((char*)data, "first page") == 0 && strcmp((char*)data + page, "second page") == 0, "mach_vm_read: %s, %u", mach_error_string(kr), count);
	if (kr == KERN_SUCCESS)
		mach_vm_deallocate(mach_task_self(), data, count);
	kr = mach_vm_write(task, (mach_vm_address_t)pages, (vm_offset_t)"FIRST", 5);
	CHECK(kr == KERN_SUCCESS, "mach_vm_write: %s", mach_error_string(kr));
	kr = mach_vm_write(task, (mach_vm_address_t)pages + page, (vm_offset_t)"SECOND", 6);
	CHECK(kr != KERN_SUCCESS, "mach_vm_write to a read-only page: %s", mach_error_string(kr));
	kr = mach_vm_protect(task, (mach_vm_address_t)pages + page, page, FALSE, VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY);
	CHECK(kr == KERN_SUCCESS, "mach_vm_protect: %s", mach_error_string(kr));
	kr = mach_vm_write(task, (mach_vm_address_t)pages + page, (vm_offset_t)"SECOND", 6);
	CHECK(kr == KERN_SUCCESS, "mach_vm_write after mach_vm_protect: %s", mach_error_string(kr));
	mach_vm_read_overwrite(task, (mach_vm_address_t)pages + page, 12, (mach_vm_address_t)text, &got);
	CHECK(strcmp(text, "SECOND page") == 0, "written: \"%s\"", text);
	mach_vm_read_overwrite(task, (mach_vm_address_t)pages, 11, (mach_vm_address_t)text, &got);
	CHECK(strcmp(text, "FIRST page") == 0, "written: \"%s\"", text);

	for (unsigned i = 0; i < thread_count; i++)
		mach_port_deallocate(mach_task_self(), threads[i]);
	vm_deallocate(mach_task_self(), (vm_address_t)threads, thread_count * sizeof(threads[0]));
}

static void check_end(void) {
	__atomic_store_n(&shared->leave, 1, __ATOMIC_RELEASE);
	for (int i = 0; i < 1000 && !__atomic_load_n(&shared->ended, __ATOMIC_ACQUIRE); i++)
		usleep(1000);
	CHECK(shared->register_seen == 0x5678, "x21 is %#llx after thread_set_state()", shared->register_seen);
}

static void timed_out(int sig) {
	static const char msg[] = "FAIL: timed out\nFAIL Mach calls about a task\n";
	write(1, msg, sizeof(msg) - 1);
	_exit(1);
}

int main(void) {
#if !defined(__arm64__)
	printf("SKIP: arm64 only\n");
	return 0;
#endif
	setvbuf(stdout, NULL, _IONBF, 0);
	signal(SIGALRM, timed_out);
	alarm(20);
	shared = mmap(NULL, getpagesize(), PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED, -1, 0);

	who = "another task";
	pid_t child = fork();
	if (child == 0) {
		pthread_t thread;
		start(&thread);
		for (;;)
			pause();
	}
	while (!__atomic_load_n(&shared->ready, __ATOMIC_ACQUIRE) || !__atomic_load_n(&shared->counter, __ATOMIC_ACQUIRE))
		usleep(1000);
	task_t task;
	kern_return_t kr = task_for_pid(mach_task_self(), child, &task);
	CHECK(kr == KERN_SUCCESS, "task_for_pid: %s", mach_error_string(kr));
	if (kr == KERN_SUCCESS) {
		check_task(task);
		CHECK((kr = task_suspend(task)) == KERN_SUCCESS && !counts(), "task_suspend: %s", mach_error_string(kr));
		CHECK((kr = task_resume(task)) == KERN_SUCCESS && counts(), "task_resume: %s", mach_error_string(kr));
		check_end();
	}
	kill(child, SIGKILL);
	waitpid(child, NULL, 0);
	CHECK((kr = task_suspend(task)) != KERN_SUCCESS, "task_suspend of a process that has ended");

	who = "own task";
	memset(shared, 0, sizeof(*shared));
	pthread_t thread;
	start(&thread);
	while (!__atomic_load_n(&shared->counter, __ATOMIC_ACQUIRE))
		usleep(1000);
	check_task(mach_task_self());
	check_end();
	pthread_join(thread, NULL);

	printf("%s Mach calls about a task\n", failures ? "FAIL" : "PASS");
	return failures != 0;
}
