#include <darling/emulation/xnu_syscall/bsd/impl/stat/fstat64_extended.h>

#include <stddef.h>

#include <darling/emulation/xnu_syscall/bsd/helper/xattr/filesec_store.h>
#include <darling/emulation/xnu_syscall/bsd/impl/stat/fstat.h>
#include <darling/emulation/conversion/stat/common.h>
#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>

long sys_fstat64_extended(int fd, darling_stat64_t* stat, void* xsec, unsigned long* xsec_size)
{
	long ret = sys_fstat64(fd, stat);
	if (ret < 0 || xsec == NULL)
		return ret;

	const struct xattr_target target = { .fd = fd, .dfd = -1, .path = NULL, .nofollow = 0 };
	return filesec_store_get(&target, xsec, xsec_size);
}
