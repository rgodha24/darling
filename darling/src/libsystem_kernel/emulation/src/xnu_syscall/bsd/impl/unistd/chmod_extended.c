#include <darling/emulation/xnu_syscall/bsd/impl/unistd/chmod_extended.h>

#include <darling/emulation/xnu_syscall/bsd/helper/xattr/filesec_store.h>

#include <sys/types.h>
#include <sys/kauth.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/common/bsdthread/per_thread_wd.h>
#include <darling/emulation/linux_premigration/vchroot_expand.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/ownership.h>
#include <darling/emulation/xnu_syscall/bsd/impl/unistd/fchownat.h>

long sys_chmod_extended(const char* path, int uid, int gid, int mode, void* xsec)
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

	ret = ownership_check_owner(-1, LINUX_AT_FDCWD, vc.path, 0);
	if (ret < 0)
		return errno_linux_to_bsd(ret);

	if (xsec != NULL)
	{
		const struct xattr_target target = { .fd = -1, .dfd = vc.dfd, .path = vc.path, .nofollow = 0 };
		ret = filesec_store_set(&target, xsec);
		if (ret < 0)
			return ret;
	}

	// chmodx_np() passes these values for everything the caller did not set, for example with only an ACL
	int set_owner = uid != KAUTH_UID_NONE || gid != KAUTH_GID_NONE;
	if (mode == -1 && !set_owner) {
		ret = LINUX_SYSCALL(__NR_faccessat, LINUX_AT_FDCWD, vc.path, 0, 0);
		return ret < 0 ? errno_linux_to_bsd(ret) : 0;
	}

	// The owner first: Linux chown() clears set-ID bits, which the mode may set
	if (set_owner) {
		if (uid == KAUTH_UID_NONE)
			uid = -1;
		if (gid == KAUTH_GID_NONE)
			gid = -1;

		// not chown(): on 32-bit architectures that is the 16-bit ID call
		ret = sys_chown_expanded(-1, LINUX_AT_FDCWD, vc.path, uid, gid, 0);
		if (ret < 0)
			return ret;
	}

	if (mode != -1) {
		ret = ownership_chmod(-1, LINUX_AT_FDCWD, vc.path, 0, mode);
		if (ret != 0)
			return ret < 0 ? errno_linux_to_bsd(ret) : 0;
	#if defined(__NR_chmod)
		ret = LINUX_SYSCALL(__NR_chmod, vc.path, mode);
	#else
		ret = LINUX_SYSCALL(__NR_fchmodat, LINUX_AT_FDCWD, vc.path, mode, 0);
	#endif
		if (ret < 0)
			return errno_linux_to_bsd(ret);
	}
	return 0;
}
