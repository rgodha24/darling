/*
 * proc_pidinfo(PROC_PIDREGIONINFO) and mach_vm_region(VM_REGION_EXTENDED_INFO)
 * describe the region that contains an address, or else the next one, with the
 * number of its pages in memory (fill_procregioninfo() in osfmk/vm/bsd_vm.c).
 * A walk from address 0 meets every region once and ends with EINVAL.
 */
#include <errno.h>
#include <fcntl.h>
#include <libproc.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/proc_info.h>
#include <sys/wait.h>
#include <unistd.h>

#define PAGES 8
static int failures;
#define CHECK(c, ...) do { if (!(c)) { printf("line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

static void check(pid_t pid, char *memory, char *shared) {
	const uint64_t page = getpagesize();
	struct proc_regioninfo info;

	// three of the pages are touched; the guards beside them are regions of their own
	int ret = proc_pidinfo(pid, PROC_PIDREGIONINFO, (uint64_t)memory + page + 5, &info, sizeof(info));
	CHECK(ret == sizeof(info), "returned %d, errno %d", ret, errno);
	CHECK(info.pri_address == (uint64_t)memory + page && info.pri_size == PAGES * page, "%#llx + %#llx", info.pri_address, info.pri_size);
	CHECK(info.pri_protection == (VM_PROT_READ | VM_PROT_WRITE), "protection %#x", info.pri_protection);
	CHECK(info.pri_pages_resident == 3 && info.pri_pages_dirtied == 3, "%u resident, %u dirtied", info.pri_pages_resident, info.pri_pages_dirtied);
	CHECK(info.pri_private_pages_resident + info.pri_shared_pages_resident == 3, "%u private, %u shared", info.pri_private_pages_resident, info.pri_shared_pages_resident);
	CHECK((info.pri_flags & PROC_REGION_SHARED) == 0 && info.pri_share_mode != SM_SHARED, "flags %#x, mode %u", info.pri_flags, info.pri_share_mode);

	ret = proc_pidinfo(pid, PROC_PIDREGIONINFO, (uint64_t)shared, &info, sizeof(info));
	CHECK(ret == sizeof(info) && info.pri_address <= (uint64_t)shared && info.pri_address + info.pri_size > (uint64_t)shared, "shared: %d", ret);
	CHECK((info.pri_flags & PROC_REGION_SHARED) != 0 && info.pri_share_mode == SM_SHARED, "shared: flags %#x, mode %u", info.pri_flags, info.pri_share_mode);

	uint64_t address = 0;
	int regions = 0, found = 0;
	errno = 0;
	while (proc_pidinfo(pid, PROC_PIDREGIONINFO, address, &info, sizeof(info)) == sizeof(info)) {
		CHECK(info.pri_address >= address && info.pri_size > 0, "%#llx + %#llx after %#llx", info.pri_address, info.pri_size, address);
		found += info.pri_address == (uint64_t)memory + page;
		address = info.pri_address + info.pri_size;
		regions++;
	}
	CHECK(errno == EINVAL && found == 1 && regions > 5, "%d regions, found %d times, errno %d", regions, found, errno);

	errno = 0;
	CHECK(proc_pidinfo(pid, PROC_PIDREGIONINFO, 0, &info, sizeof(info) - 1) <= 0 && errno == ENOMEM, "a small buffer: errno %d", errno);
}

int main(void) {
	const size_t page = getpagesize();
	char *memory = mmap(NULL, (PAGES + 2) * page, PROT_NONE, MAP_ANON | MAP_PRIVATE, -1, 0);
	mprotect(memory + page, PAGES * page, PROT_READ | PROT_WRITE);
	memory[page] = memory[2 * page] = memory[5 * page] = 1;
	char *shared = mmap(NULL, page, PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED, -1, 0);
	shared[0] = 1;

	check(getpid(), memory, shared);
	pid_t child = fork();
	if (child == 0) {
		memory[page] = memory[2 * page] = memory[5 * page] = 2;
		shared[0] = 2;
		for (;;)
			pause();
	}
	while (*(volatile char *)shared != 2)
		usleep(1000);
	check(child, memory, shared);

	// A private file mapping is private to the process whether the touched page is still the file page or a COW copy.
	char filepath[64];
	snprintf(filepath, sizeof(filepath), "/tmp/proc-regioninfo.%d", getpid());
	int file = open(filepath, O_CREAT | O_TRUNC | O_RDWR, 0600);
	CHECK(file >= 0 && ftruncate(file, page) == 0, "private file: %s", strerror(errno));
	char *filemap = mmap(NULL, page, PROT_READ, MAP_PRIVATE, file, 0);
	CHECK(filemap != MAP_FAILED, "private file map: %s", strerror(errno));
	volatile char first = filemap[0];
	(void)first;
	struct proc_regioninfo fileinfo;
	int file_ret = proc_pidinfo(getpid(), PROC_PIDREGIONINFO, (uint64_t)filemap, &fileinfo, sizeof(fileinfo));
	CHECK(file_ret == sizeof(fileinfo) && fileinfo.pri_address == (uint64_t)filemap && fileinfo.pri_size == page, "file region: %d, %#llx + %#llx", file_ret, fileinfo.pri_address, fileinfo.pri_size);
	CHECK(fileinfo.pri_pages_resident == 1 && fileinfo.pri_private_pages_resident == 1 && fileinfo.pri_shared_pages_resident == 0,
		"file read-only: %u resident, %u private, %u shared", fileinfo.pri_pages_resident, fileinfo.pri_private_pages_resident, fileinfo.pri_shared_pages_resident);
	mprotect(filemap, page, PROT_READ | PROT_WRITE);
	filemap[0] = 2;
	file_ret = proc_pidinfo(getpid(), PROC_PIDREGIONINFO, (uint64_t)filemap, &fileinfo, sizeof(fileinfo));
	CHECK(file_ret == sizeof(fileinfo) && fileinfo.pri_pages_resident == 1 && fileinfo.pri_private_pages_resident == 1 && fileinfo.pri_shared_pages_resident == 0,
		"file written: %u resident, %u private, %u shared", fileinfo.pri_pages_resident, fileinfo.pri_private_pages_resident, fileinfo.pri_shared_pages_resident);
	munmap(filemap, page);
	close(file);
	unlink(filepath);

	mach_vm_address_t address = (mach_vm_address_t)memory + page;
	mach_vm_size_t size = 0;
	vm_region_extended_info_data_t extended;
	mach_msg_type_number_t count = VM_REGION_EXTENDED_INFO_COUNT;
	mach_port_t object;
	kern_return_t kr = mach_vm_region(mach_task_self(), &address, &size, VM_REGION_EXTENDED_INFO, (vm_region_info_t)&extended, &count, &object);
	CHECK(kr == KERN_SUCCESS && count == VM_REGION_EXTENDED_INFO_COUNT && address == (mach_vm_address_t)memory + page && size == PAGES * page,
		"VM_REGION_EXTENDED_INFO: %d, %#llx + %#llx", kr, address, size);
	CHECK(extended.protection == (VM_PROT_READ | VM_PROT_WRITE) && extended.pages_resident == 3, "protection %#x, %u resident", extended.protection, extended.pages_resident);
	count = VM_REGION_EXTENDED_INFO_COUNT - 1;
	kr = mach_vm_region(mach_task_self(), &address, &size, VM_REGION_EXTENDED_INFO, (vm_region_info_t)&extended, &count, &object);
	CHECK(kr == KERN_INVALID_ARGUMENT, "a small count: %d", kr);

	kill(child, SIGKILL);
	waitpid(child, NULL, 0);
	errno = 0;
	struct proc_regioninfo info;
	CHECK(proc_pidinfo(child, PROC_PIDREGIONINFO, 0, &info, sizeof(info)) <= 0 && errno == ESRCH, "a process that has ended: errno %d", errno);
	puts(failures ? "FAIL" : "PASS regions of a process");
	return failures != 0;
}
