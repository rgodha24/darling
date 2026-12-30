#include <darling/emulation/xnu_syscall/bsd/impl/unistd/lchown.h>
#include <darling/emulation/xnu_syscall/bsd/impl/unistd/fchownat.h>

#include <darling/emulation/other/mach/lkm.h>
#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/linux_premigration/vchroot_expand.h>
#include <darling/emulation/common/bsdthread/per_thread_wd.h>

long sys_lchown(const char* path, int uid, int gid)
{
	return sys_fchownat(get_perthread_wd(), path, uid, gid, BSD_AT_SYMLINK_NOFOLLOW);
}
