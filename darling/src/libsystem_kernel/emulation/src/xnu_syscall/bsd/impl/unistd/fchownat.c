#include <darling/emulation/xnu_syscall/bsd/impl/unistd/geteuid.h>
#include <darling/emulation/xnu_syscall/bsd/impl/unistd/fchownat.h>

#include <sys/errno.h>

#include <darling/emulation/other/mach/lkm.h>
#include <darling/emulation/xnu_syscall/bsd/impl/unistd/chown.h>
#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/conversion/common_at.h>
#include <darling/emulation/linux_premigration/vchroot_expand.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/opath_fd.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/ownership.h>

extern char* strcpy(char* dst, const char* src);

// The user ID of the guest is Darling's own (see getuid.c): its superuser is an ordinary user to the host, which refuses
// to give files away. The guest's superuser may: the file gets a record of its owner (helper/misc/ownership.h). For a file
// that can have none (a link, a file of the host's root) the change is accepted; the file keeps the owner the host has for
// it. For everybody else the host's refusal is what chown(2) documents: EPERM.
long chown_result(long ret)
{
	if (ret == -LINUX_EPERM && sys_geteuid() == 0)
		return 0;
	return ret < 0 ? errno_linux_to_bsd(ret) : 0;
}

long sys_chown_expanded(int fd, int dfd, const char* path, unsigned int uid, unsigned int gid, int linux_flags)
{
	long ret = ownership_check_flags(fd, dfd, path, (linux_flags & LINUX_AT_SYMLINK_NOFOLLOW) != 0, 0);
	if (ret < 0)
		return errno_linux_to_bsd(ret);
	ret = ownership_chown(fd, dfd, path, (linux_flags & LINUX_AT_SYMLINK_NOFOLLOW) != 0, uid, gid);
	if (ret != 0)
		return ret < 0 ? errno_linux_to_bsd(ret) : 0;
	if (fd < 0)
		return chown_result(LINUX_SYSCALL(__NR_fchownat, dfd, path, uid, gid, linux_flags));
#ifdef __NR_fchown32
	ret = LINUX_SYSCALL3(__NR_fchown32, fd, uid, gid);
#else
	ret = LINUX_SYSCALL3(__NR_fchown, fd, uid, gid);
#endif
	char link[32];
	if (ret == -LINUX_EBADF && darling_opath_proc_path(fd, link, sizeof(link)))
		ret = LINUX_SYSCALL(__NR_fchownat, LINUX_AT_FDCWD, link, uid, gid, 0);
	return chown_result(ret);
}

long sys_fchownat(int fd, const char* path, int uid, int gid, int flag)
{
	int ret;
	struct vchroot_expand_args vc;
	int linux_flags;

	if (!path)
		return -EFAULT;

	linux_flags = atflags_bsd_to_linux(flag);
	if (linux_flags == LINUX_AT_INVALID)
		return -EINVAL;

	vc.flags = (linux_flags & LINUX_AT_SYMLINK_NOFOLLOW) ? 0 : VCHROOT_FOLLOW;
	vc.dfd = atfd(fd);

	vchroot_copy_path(&vc.path, path);

	ret = vchroot_expand(&vc);
	if (ret < 0)
		return errno_linux_to_bsd(ret);

	return sys_chown_expanded(-1, vc.dfd, vc.path, uid, gid, linux_flags);
}
