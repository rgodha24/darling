#include <darling/emulation/xnu_syscall/bsd/impl/fcntl/open_extended.h>

#include <sys/errno.h>
#include <sys/types.h>
#include <sys/kauth.h>

#include <darling/emulation/xnu_syscall/bsd/helper/xattr/filesec_store.h>
#include <darling/emulation/xnu_syscall/bsd/impl/fcntl/openat.h>
#include <darling/emulation/common/base.h>
#include <darling/emulation/common/bsdthread/per_thread_wd.h>
#include <darling/emulation/conversion/fcntl/open.h>

long sys_open_extended(const char* path, int flags, int uid, int gid, int mode, const void* xsec)
{
	if (xsec != NULL)
	{
		long ret = filesec_check(xsec);
		if (ret < 0)
			return ret;
	}
	// a new file belongs to its creator
	if ((flags & BSD_O_CREAT) && (uid != KAUTH_UID_NONE || gid != KAUTH_GID_NONE))
		return -EPERM;
	return sys_openat_filesec(get_perthread_wd(), path, flags, mode & 0777, xsec, true);
}
