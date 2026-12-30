#include <darling/emulation/xnu_syscall/bsd/impl/stat/mkdir_extended.h>

#include <sys/errno.h>

#include <darling/emulation/xnu_syscall/bsd/helper/xattr/filesec_store.h>
#include <darling/emulation/xnu_syscall/bsd/impl/stat/mkdirat.h>
#include <darling/emulation/common/base.h>
#include <darling/emulation/common/bsdthread/per_thread_wd.h>

// xnu takes an owner and a group here and does nothing with them
long sys_mkdir_extended(const char* path, int uid, int gid, int mode, const void* xsec)
{
	if (xsec != NULL)
	{
		long ret = filesec_check(xsec);
		if (ret < 0)
			return ret;
	}
	return sys_mkdirat_filesec(get_perthread_wd(), path, mode & 0777, xsec);
}
