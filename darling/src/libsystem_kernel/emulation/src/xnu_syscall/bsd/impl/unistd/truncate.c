#include <darling/emulation/xnu_syscall/bsd/impl/unistd/truncate.h>

#include <darling/emulation/other/mach/lkm.h>
#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/common/bsdthread/per_thread_wd.h>
#include <darling/emulation/linux_premigration/vchroot_expand.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/ownership.h>

long sys_truncate(const char* path, long long length)
{
	int ret;
	struct vchroot_expand_args vc;

	vc.flags = VCHROOT_FOLLOW;
	vc.dfd = get_perthread_wd();
	
	vchroot_copy_path(&vc.path, path);

	ret = vchroot_expand(&vc);
	if (ret < 0)
		return errno_linux_to_bsd(ret);

	ret = ownership_check_flags(-1, vc.dfd, vc.path, 0, 0);
	if (ret < 0)
		return errno_linux_to_bsd(ret);

#ifdef __NR_truncate64
	OWNERSHIP_CALL(ret, LINUX_SYSCALL(__NR_truncate64, vc.path, LL_ARG(length)), vc.dfd, vc.path, OWNERSHIP_WRITE);
#else
	OWNERSHIP_CALL(ret, LINUX_SYSCALL(__NR_truncate, vc.path, LL_ARG(length)), vc.dfd, vc.path, OWNERSHIP_WRITE);
#endif
	if (ret < 0)
		ret = errno_linux_to_bsd(ret);

	return ret;
}
