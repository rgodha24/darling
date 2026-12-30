#include <darling/emulation/xnu_syscall/bsd/impl/stat/mkdirat.h>

#include <darling/emulation/xnu_syscall/bsd/helper/xattr/filesec_store.h>

#include <sys/errno.h>

#include <darling/emulation/conversion/stat/common.h>
#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/conversion/common_at.h>
#include <darling/emulation/linux_premigration/vchroot_expand.h>
#include <darling/emulation/other/mach/lkm.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/ownership.h>

extern char* strcpy(char* dst, const char* src);

long sys_mkdirat(int fd, const char* path, unsigned int mode)
{
	return sys_mkdirat_filesec(fd, path, mode, NULL);
}

long sys_mkdirat_filesec(int fd, const char* path, unsigned int mode, const void* xsec)
{
	int ret;
	struct vchroot_expand_args vc;

	if (!path)
		return -EFAULT;

	vc.flags = 0;
	vc.dfd = atfd(fd);
	
	vchroot_copy_path(&vc.path, path);

	ret = vchroot_expand(&vc);
	if (ret < 0)
		return errno_linux_to_bsd(ret);

	ret = ownership_check_create(vc.dfd, vc.path, 1);
	if (ret < 0)
		return errno_linux_to_bsd(ret);

	OWNERSHIP_CALL(ret, LINUX_SYSCALL(__NR_mkdirat, vc.dfd, vc.path, mode), vc.dfd, vc.path, OWNERSHIP_PARENT);

	if (ret < 0)
		return errno_linux_to_bsd(ret);

	if (xsec != NULL || filesec_parent_has_acl(vc.dfd, vc.path))
	{
		const struct xattr_target target = { .fd = -1, .dfd = vc.dfd, .path = vc.path, .nofollow = 0 };
		ret = filesec_inherit(&target, vc.dfd, vc.path, 1, xsec);
		if (ret < 0)
		{
			LINUX_SYSCALL(__NR_unlinkat, vc.dfd, vc.path, LINUX_AT_REMOVEDIR);
			return ret;
		}
	}

	ret = ownership_created(-1, vc.dfd, vc.path);
	if (ret < 0)
	{
		LINUX_SYSCALL(__NR_unlinkat, vc.dfd, vc.path, LINUX_AT_REMOVEDIR);
		return errno_linux_to_bsd(ret);
	}

	return 0;
}
