#include <darling/emulation/xnu_syscall/bsd/impl/unistd/fchown.h>
#include <darling/emulation/xnu_syscall/bsd/impl/unistd/fchownat.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>

long sys_fchown(int fd, int uid, int gid)
{
#ifdef __NR_fchown32
	return chown_result(LINUX_SYSCALL3(__NR_fchown32, fd, uid, gid));
#else
	return chown_result(LINUX_SYSCALL3(__NR_fchown, fd, uid, gid));
#endif
}
