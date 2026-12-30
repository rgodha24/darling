/*
 * An arm64 program sees 16 KB pages whatever the page size of the Linux kernel is.
 * Contracts: getpagesize(3), mmap(2), munmap(2), mprotect(2), mincore(2); XNU bsd/kern/kern_mman.c and
 * osfmk/vm/vm_user.c for the rounding. Build: cc -o t mman-guest-page-size.c && ./t
 */
#include <errno.h>
#include <fcntl.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/sysctl.h>
#include <unistd.h>

#define P 16384ul
static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %d: %s (errno %d)\n", __LINE__, #c, errno); } } while (0)

static sigjmp_buf jump;
static void on_signal(int s) { siglongjmp(jump, s); }
/* the byte at p, or -1 if it can't be read */
static int peek(const char* p) { if (sigsetjmp(jump, 1)) return -1; return *(volatile const unsigned char*) p; }
static int poke(char* p) { if (sigsetjmp(jump, 1)) return -1; *(volatile char*) p = 1; return 0; }

static int file_with(size_t size)
{
	char name[] = "/tmp/pagesizeXXXXXX";
	int fd = mkstemp(name);
	unlink(name);
	char* b = malloc(size);
	for (size_t i = 0; i < size; i++) b[i] = 1 + i / 4096;
	CHECK(write(fd, b, size) == (ssize_t) size);
	free(b);
	return fd;
}

int main(void)
{
	signal(SIGBUS, on_signal);
	signal(SIGSEGV, on_signal);

	int hw = 0; size_t l = sizeof(hw);
	sysctlbyname("hw.pagesize", &hw, &l, NULL, 0);
	vm_size_t host = 0;
	host_page_size(mach_host_self(), &host);
	CHECK(getpagesize() == P); CHECK(sysconf(_SC_PAGESIZE) == P); CHECK(hw == P); CHECK(host == P); CHECK(vm_page_size == P);

	/* whole pages */
	for (int i = 0; i < 100; i++) {
		char* p = mmap(NULL, 1 + i * 4096, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
		CHECK(((uintptr_t) p & (P - 1)) == 0);
		if (poke(p + ((1 + i * 4096 + P - 1) & ~(P - 1)) - 1) != 0) { CHECK(!"whole pages mapped"); break; }
	}
	char* p = mmap(NULL, 4 * P, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
	char* hinted = mmap(p + 64 * P + 4096, P, PROT_READ, MAP_ANON | MAP_PRIVATE, -1, 0);
	CHECK(((uintptr_t) hinted & (P - 1)) == 0);
	CHECK(munmap(p + 4096, 4096) == -1 && errno == EINVAL);
	CHECK(mprotect(p + 4096, 4096, PROT_READ) == -1 && errno == EINVAL);
	CHECK(mmap(p + 4096, P, PROT_READ, MAP_ANON | MAP_PRIVATE | MAP_FIXED, -1, 0) == MAP_FAILED && errno == EINVAL);
	CHECK(mprotect(p, 1, PROT_READ) == 0);
	CHECK(poke(p + P - 1) == -1); CHECK(poke(p + P) == 0);
	CHECK(munmap(p + P, 1) == 0);
	CHECK(peek(p + 2 * P - 1) == -1); CHECK(peek(p + 2 * P) == 0); CHECK(peek(p + P - 1) == 0);
	unsigned char vec[8]; memset(vec, 0xee, sizeof(vec));
	CHECK(poke(p + 3 * P + 12288) == 0);
	CHECK(mincore(p + 2 * P, 2 * P, (void*) vec) == 0);
	CHECK((vec[1] & 1) && vec[2] == 0xee);

	/* the end of a file's last page is zero */
	size_t sizes[] = { 5000, 4096, 12288, 16384, 20000 };
	for (int i = 0; i < 5; i++) for (int shared = 0; shared < 2; shared++) {
		size_t size = sizes[i], end = (size + P - 1) & ~(P - 1);
		int fd = file_with(size);
		char* f = mmap(NULL, size, PROT_READ | PROT_WRITE, shared ? MAP_SHARED : MAP_PRIVATE, fd, 0);
		CHECK(f != MAP_FAILED);
		CHECK(peek(f + size - 1) == (int) (1 + (size - 1) / 4096));
		for (size_t at = size; at < end; at += 1000) if (peek(f + at) != 0) { CHECK(!"zero past the end"); break; }
		CHECK(munmap(f, size) == 0);
		CHECK(peek(f + end - 1) == -1);
		close(fd);
	}
	/* a mapping longer than the file sees it grow */
	int fd = file_with(5000);
	char* f = mmap(NULL, 4 * P, PROT_READ, MAP_SHARED, fd, 0);
	char more[20000]; memset(more, 9, sizeof(more));
	CHECK(pwrite(fd, more, sizeof(more), 5000) == sizeof(more));
	CHECK(peek(f + 9000) == 9); CHECK(peek(f + 20000) == 9);
	/* an offset inside a page */
	close(fd); fd = file_with(20000);
	f = mmap(NULL, 100, PROT_READ, MAP_PRIVATE, fd, 4096);
	CHECK(f != MAP_FAILED && peek(f) == 2 && ((uintptr_t) f & (P - 1)) == 4096);
	close(fd);

	/* Mach */
	task_t me = mach_task_self();
	mach_vm_address_t a = 0;
	CHECK(mach_vm_allocate(me, &a, 3 * P, VM_FLAGS_ANYWHERE) == 0 && (a & (P - 1)) == 0);
	CHECK(mach_vm_deallocate(me, a + P + 5, 1) == 0);
	CHECK(peek((char*) a + P) == -1 && peek((char*) a + 2 * P - 1) == -1 && peek((char*) a + P - 1) == 0 && peek((char*) a + 2 * P) == 0);
	mach_vm_address_t fixed = a + P + 4096;
	CHECK(mach_vm_allocate(me, &fixed, 1, VM_FLAGS_FIXED) == 0 && fixed == a + P && peek((char*) a + 2 * P - 1) == 0);
	CHECK(mach_vm_protect(me, a + 5, 1, 0, VM_PROT_READ) == 0 && poke((char*) a + P - 1) == -1 && poke((char*) a + P) == 0);

	/* memory that darlingserver maps: entries, copies and out-of-line message data */
	memory_object_size_t size = 5000; mach_port_t entry = 0;
	CHECK(mach_make_memory_entry_64(me, &size, 0, MAP_MEM_NAMED_CREATE | VM_PROT_READ | VM_PROT_WRITE, &entry, 0) == 0 && size == P);
	mach_vm_address_t m[2] = { 0, 0 };
	for (int i = 0; i < 2; i++)
		CHECK(mach_vm_map(me, &m[i], 5000, 0, VM_FLAGS_ANYWHERE, entry, 0, FALSE, VM_PROT_READ | VM_PROT_WRITE, VM_PROT_READ | VM_PROT_WRITE, VM_INHERIT_NONE) == 0 && (m[i] & (P - 1)) == 0);
	CHECK(poke((char*) m[0] + P - 1) == 0 && peek((char*) m[1] + P - 1) == 1);
	mach_vm_address_t r = 0; vm_prot_t cur, max;
	CHECK(mach_vm_remap(me, &r, 100, 0, VM_FLAGS_ANYWHERE, me, a + 2 * P, FALSE, &cur, &max, VM_INHERIT_NONE) == 0 && (r & (P - 1)) == 0);
	CHECK(poke((char*) r + P - 1) == 0 && peek((char*) a + 3 * P - 1) == 1);
	vm_offset_t data; mach_msg_type_number_t count;
	CHECK(mach_vm_read(me, a + 2 * P, 5000, &data, &count) == 0 && (data & (P - 1)) == 0);
	CHECK(peek((char*) data + P - 1) >= 0);
	CHECK(mach_vm_deallocate(me, data, count) == 0 && peek((char*) data + P - 1) == -1);

	/* two receives in a row: freeing one leaves the other */
	struct { mach_msg_header_t h; mach_msg_body_t b; mach_msg_ool_descriptor_t d; char trailer[128]; } msg;
	mach_port_t port; mach_port_allocate(me, MACH_PORT_RIGHT_RECEIVE, &port); mach_port_insert_right(me, port, port, MACH_MSG_TYPE_MAKE_SEND);
	char* ool[4]; char source[5000]; memset(source, 7, sizeof(source));
	for (int i = 0; i < 4; i++) {
		memset(&msg, 0, sizeof(msg));
		msg.h.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0) | MACH_MSGH_BITS_COMPLEX;
		msg.h.msgh_size = sizeof(msg) - sizeof(msg.trailer); msg.h.msgh_remote_port = port; msg.b.msgh_descriptor_count = 1;
		msg.d = (mach_msg_ool_descriptor_t) { .address = source, .size = sizeof(source), .copy = MACH_MSG_VIRTUAL_COPY, .type = MACH_MSG_OOL_DESCRIPTOR };
		CHECK(mach_msg(&msg.h, MACH_SEND_MSG, msg.h.msgh_size, 0, 0, 0, 0) == 0);
		CHECK(mach_msg(&msg.h, MACH_RCV_MSG, 0, sizeof(msg), port, 0, 0) == 0);
		ool[i] = msg.d.address;
		CHECK(ool[i][4999] == 7);
	}
	CHECK(vm_deallocate(me, (vm_address_t) ool[1], 5000) == 0);
	CHECK(peek(ool[0]) == 7 && peek(ool[2]) == 7 && peek(ool[3]) == 7);

	/* counts of pages are of this size */
	vm_statistics64_data_t vm; mach_msg_type_number_t n = HOST_VM_INFO64_COUNT; int64_t mem = 0; l = sizeof(mem);
	sysctlbyname("hw.memsize", &mem, &l, NULL, 0);
	CHECK(host_statistics64(mach_host_self(), HOST_VM_INFO64, (host_info64_t) &vm, &n) == 0);
	CHECK(((uint64_t) vm.free_count + vm.active_count + vm.inactive_count + vm.wire_count) * P <= (uint64_t) mem + mem / 10);

	printf(failures ? "%d FAILED\n" : "ok\n", failures);
	return failures != 0;
}
