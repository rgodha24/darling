#include <darling/emulation/xnu_syscall/bsd/impl/stat/stat64_extended.h>

#include <stddef.h>

#include <darling/emulation/xnu_syscall/bsd/helper/xattr/filesec_store.h>
#include <darling/emulation/xnu_syscall/bsd/impl/stat/stat.h>
#include <darling/emulation/conversion/stat/common.h>
#include <darling/emulation/common/base.h>
#include <darling/emulation/common/simple.h>
#include <darling/emulation/common/bsdthread/per_thread_wd.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/linux_premigration/vchroot_expand.h>

long sys_stat64_extended(const char* path, darling_stat64_t* stat, void* xsec, unsigned long* xsec_size)
{
	long ret = sys_stat64(path, stat);
	if (ret < 0 || xsec == NULL)
		return ret;

	struct vchroot_expand_args vc;
	vc.flags = VCHROOT_FOLLOW;
	vc.dfd = get_perthread_wd();
	__simple_snprintf(vc.path, sizeof(vc.path), "%s", path);
	ret = vchroot_expand(&vc);
	if (ret < 0)
		return errno_linux_to_bsd(ret);

	const struct xattr_target target = { .fd = -1, .dfd = vc.dfd, .path = vc.path, .nofollow = 0 };
	return filesec_store_get(&target, xsec, xsec_size);
}
