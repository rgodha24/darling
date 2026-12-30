#include <darling/emulation/xnu_syscall/bsd/impl/unistd/fchmod.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/opath_fd.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/ownership.h>

long sys_fchmod(int fd, int mode)
{
	int ret;

	ret = ownership_check_flags(fd, -1, NULL, 0, 0);
	if (ret < 0)
		return errno_linux_to_bsd(ret);

	ret = ownership_chmod(fd, -1, NULL, 0, mode);
	if (ret == 0)
	{
		char path[32];
		ret = LINUX_SYSCALL2(__NR_fchmod, fd, mode);
		if (ret == -LINUX_EBADF && darling_opath_proc_path(fd, path, sizeof(path)))
			ret = LINUX_SYSCALL(__NR_fchmodat, LINUX_AT_FDCWD, path, mode);
	}
	else if (ret > 0)
		ret = 0;
	if (ret < 0)
		ret = errno_linux_to_bsd(ret);

	return ret;
}
