#include <darling/emulation/xnu_syscall/bsd/impl/unistd/flock.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/opath_fd.h>

long sys_flock(int fd, int op)
{
	int ret;

	ret = LINUX_SYSCALL(__NR_flock, fd, op);
	if (ret == -LINUX_EBADF)
	{
		// Linux keeps the lock with the open file, which an O_PATH descriptor has none of: from here on this one
		// has it (and can be read, unlike on macOS)
		long flags = LINUX_SYSCALL(__NR_fcntl, fd, 1 /* F_GETFD */, 0);
		long opened = darling_opath_reopen(fd);
		if (opened >= 0)
		{
			ret = LINUX_SYSCALL(__NR_flock, opened, op);
			if (ret == 0)
				ret = LINUX_SYSCALL(__NR_dup3, opened, fd, (flags & 1 /* FD_CLOEXEC */) ? 02000000 /* O_CLOEXEC */ : 0);
			LINUX_SYSCALL(__NR_close, opened);
			if (ret > 0)
				ret = 0;
		}
		else
			ret = opened;
	}
	if (ret < 0)
		ret = errno_linux_to_bsd(ret);

	return ret;
}
