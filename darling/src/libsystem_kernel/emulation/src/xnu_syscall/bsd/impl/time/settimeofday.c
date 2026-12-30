#include <darling/emulation/xnu_syscall/bsd/impl/time/settimeofday.h>

#include <stddef.h>
#include <sys/errno.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/conversion/time/gettimeofday.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/xnu_syscall/bsd/impl/unistd/geteuid.h>

// XNU settimeofday (bsd/kern/kern_time.c) checks the settime entitlement,
// mac_system_check_settime and suser() before looking at the arguments; an
// ordinary user gets EPERM.
long sys_settimeofday(struct bsd_timeval* tv, struct timezone* tz)
{
	if (sys_geteuid() != 0)
		return -EPERM;

	struct linux_timeval ltv;
	if (tv)
	{
		if ((long) tv->tv_sec < 0 || tv->tv_usec < 0 || tv->tv_usec >= 1000000)
			return -EPERM;
		ltv.tv_sec = tv->tv_sec;
		ltv.tv_usec = tv->tv_usec;
	}

	long ret = LINUX_SYSCALL(__NR_settimeofday, tv ? &ltv : NULL, tz);
	return ret < 0 ? errno_linux_to_bsd(ret) : 0;
}
