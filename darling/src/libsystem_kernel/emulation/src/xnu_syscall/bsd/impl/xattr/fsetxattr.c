#include <darling/emulation/xnu_syscall/bsd/impl/xattr/fsetxattr.h>
#include <darling/emulation/xnu_syscall/bsd/impl/xattr/xattr_utils.h>
#include <darling/emulation/xnu_syscall/bsd/helper/xattr/xattr_store.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/ownership.h>

long sys_fsetxattr(int fd, const char* name, const void* value,
		unsigned long size, unsigned int pos, int options)
{
	if (xattr_is_protected(name))
		return -EPERM;

	struct xattr_target target;

	target.fd = fd;
	target.dfd = -100;
	target.path = NULL;
	target.nofollow = 0;

	long ret = ownership_check_flags(target.fd, target.dfd, target.path, target.nofollow, 1);
	if (ret < 0)
		return errno_linux_to_bsd(ret);
	return xattr_store_set(&target, name, value, size, pos, options);
}
