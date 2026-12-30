#include <darling/emulation/xnu_syscall/bsd/impl/process/getpriority.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/common/base.h>

long sys_getpriority(int which, id_t who)
{
	// Linux returns 20 - nice, so that no result looks like an error
	int ret = LINUX_SYSCALL(__NR_getpriority, which, who);
	if (ret < 0)
		return errno_linux_to_bsd(ret);

	// a negative nice value as an int in the lower half of the result: the error check looks at all of it
	return (unsigned int) (20 - ret);
}
