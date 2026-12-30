#include <darling/emulation/xnu_syscall/bsd/impl/unistd/fsync.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/opath_fd.h>

long sys_fsync(int fd)
{
	return sys_fsync_nocancel(fd);
}

long sys_fsync_nocancel(int fd)
{
	int ret;

	ret = darling_fd_sync(fd, false);
	if (ret < 0)
		ret = errno_linux_to_bsd(ret);

	return ret;
}
