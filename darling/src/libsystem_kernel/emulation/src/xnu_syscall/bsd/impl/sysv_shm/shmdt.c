#include <darling/emulation/xnu_syscall/bsd/impl/sysv_shm/shmdt.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/conversion/duct_errno.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>

long sys_shmdt(const void* addr)
{
	int ret = LINUX_SYSCALL(__NR_shmdt, addr);

	return ret < 0 ? errno_linux_to_bsd(ret) : 0;
}
