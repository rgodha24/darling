#include <darling/emulation/xnu_syscall/bsd/impl/unistd/fchmod_extended.h>

#include <darling/emulation/xnu_syscall/bsd/helper/xattr/filesec_store.h>

#include <sys/types.h>
#include <sys/kauth.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/ownership.h>
#include <darling/emulation/xnu_syscall/bsd/impl/unistd/fchmod.h>
#include <darling/emulation/xnu_syscall/bsd/impl/unistd/fchownat.h>

long sys_fchmod_extended(int fd, int uid, int gid, int mode, void* xsec)
{
	int ret;

	ret = ownership_check_flags(fd, -1, NULL, 0, 0);
	if (ret < 0)
		return errno_linux_to_bsd(ret);

	ret = ownership_check_owner(fd, -1, NULL, 0);
	if (ret < 0)
		return errno_linux_to_bsd(ret);

	// unlike chmod_extended(), xnu takes NULL for a request to remove the list and -1 for one to leave it
	if (xsec != (void*) -1)
	{
		const struct xattr_target target = { .fd = fd, .dfd = -1, .path = NULL, .nofollow = 0 };
		ret = filesec_store_set(&target, xsec == NULL ? FILESEC_REMOVE_ACL : xsec);
		if (ret < 0)
			return ret;
	}

	// fchmodx_np() passes these values for everything the caller did not set, for example with only an ACL.
	// The owner first: Linux fchown() clears set-ID bits, which the mode may set.
	if (uid != KAUTH_UID_NONE || gid != KAUTH_GID_NONE) {
		if (uid == KAUTH_UID_NONE)
			uid = -1;
		if (gid == KAUTH_GID_NONE)
			gid = -1;

		ret = sys_chown_expanded(fd, -1, NULL, uid, gid, 0);
		if (ret < 0)
			return ret;
	}

	if (mode != -1) {
		ret = sys_fchmod(fd, mode);
		if (ret < 0)
			return ret;
	} else if (uid == KAUTH_UID_NONE && gid == KAUTH_GID_NONE) {
		// nothing to change: still fail for a bad descriptor
		ret = LINUX_SYSCALL(__NR_fcntl, fd, 1 /* F_GETFD */);
		if (ret < 0)
			return errno_linux_to_bsd(ret);
	}

	return 0;
}
