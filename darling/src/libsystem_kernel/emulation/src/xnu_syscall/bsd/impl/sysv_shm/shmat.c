#include <darling/emulation/xnu_syscall/bsd/impl/sysv_shm/shmat.h>
#include <darling/emulation/xnu_syscall/bsd/impl/sysv_shm/shmctl.h>
#include <darling/emulation/xnu_syscall/bsd/impl/mman/mman.h>

#include <mach/vm_page_size.h>
#include <darling/emulation/conversion/mman/duct_mman.h>
#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/conversion/duct_errno.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>

#define SHM_RDONLY 010000
#define SHM_RND 020000
#define LINUX_SHM_REMAP 040000

long sys_shmat(int shmid, const void* addr, int flags)
{
	struct linux_shmid_ds ds = {0};
	unsigned long page = vm_page_size;
	unsigned long wanted = (unsigned long) addr;
	unsigned long size, reserved;
	void* range;
	long ret;

	ret = __darling_shm_stat(shmid, &ds);
	if (ret)
		return ret;

	if (flags & SHM_RND)
		wanted &= ~(page - 1);
	else if (wanted & (page - 1))
		return -EINVAL;

	size = (ds.shm_segsz + page - 1) & ~(page - 1);

	// Take the range from sys_mmap(), which knows where Darwin programs can have memory, and put the segment over it.
	// Linux places at its own page size, which can be smaller than the program's.
	reserved = addr ? size : size + page;
	range = sys_mmap((void*) wanted, reserved, PROT_NONE,
			MAP_ANON | MAP_PRIVATE | (addr ? MAP_FIXED_NOREPLACE : 0), -1, 0);
	if ((unsigned long) range > (unsigned long) -4096)
		return addr && (long) range == -EEXIST ? -ENOMEM : (long) range;

	if (!addr)
	{
		unsigned long start = (unsigned long) range;

		wanted = (start + page - 1) & ~(page - 1);
		if (wanted > start)
			sys_munmap(range, wanted - start);
		if (wanted < start + page)
			sys_munmap((void*) (wanted + size), start + page - wanted);
	}

	ret = LINUX_SYSCALL(__NR_shmat, shmid, wanted, (flags & SHM_RDONLY) | LINUX_SHM_REMAP);
	if ((unsigned long) ret > (unsigned long) -4096)
	{
		sys_munmap((void*) wanted, size);
		return errno_linux_to_bsd(ret);
	}
	return ret;
}
