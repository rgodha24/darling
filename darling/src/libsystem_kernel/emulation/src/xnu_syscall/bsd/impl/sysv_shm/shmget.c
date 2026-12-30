#include <darling/emulation/xnu_syscall/bsd/impl/sysv_shm/shmget.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/conversion/duct_errno.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>

#define ACCESSPERMS 0777
#define IPC_CREAT 01000
#define IPC_EXCL 02000

long sys_shmget(int32_t key, unsigned long size, int flags)
{
	// The bits have the same values on Linux. XNU looks at no others, and Linux has some of its own
	// (SHM_HUGETLB is the value of IPC_NOWAIT).
	int ret = LINUX_SYSCALL(__NR_shmget, key, size, flags & (ACCESSPERMS | IPC_CREAT | IPC_EXCL));

	return ret < 0 ? errno_linux_to_bsd(ret) : ret;
}
