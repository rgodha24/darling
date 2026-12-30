#include <darling/emulation/xnu_syscall/bsd/impl/unistd/readlinkat.h>

#include <darling/emulation/other/mach/lkm.h>
#include <darling/emulation/xnu_syscall/bsd/impl/unistd/readlink.h>
#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/conversion/common_at.h>
#include <darling/emulation/linux_premigration/vchroot_expand.h>

extern __SIZE_TYPE__ strlen(const char* str);
extern char* strcpy(char* dst, const char* src);
extern int strncmp(const char* s1, const char* s2, __SIZE_TYPE__ n);
extern void* memcpy(void* dest, const void* src, __SIZE_TYPE__ n);

// The links of /proc that name a file (cwd, exe, fd/N) hold a path of the host. Returns that path as the guest names the
// file, or 0 if `path` is not such a link.
static long readlink_proc(const char* path, char* buf, size_t count)
{
	struct vchroot_unexpand_args host;

	strcpy(host.path, path);
	if (vchroot_unexpand(&host) < 0 || (strncmp(host.path, "/proc/", 6) != 0 && strncmp(path, "/proc/", 6) != 0))
		return 0;

	long length = LINUX_SYSCALL(__NR_readlinkat, LINUX_AT_FDCWD, path, host.path, sizeof(host.path) - 1);
	if (length < 2 || length == sizeof(host.path) - 1)
		return 0;
	host.path[length] = '\0';
	if (vchroot_unexpand(&host) < 0)
		return 0;
	length = strlen(host.path);
	if (length > (long)count)
		length = count;
	memcpy(buf, host.path, length);
	return length;
}

long sys_readlinkat(int fd, const char* path, char* buf, size_t count)
{
	long ret;
	struct vchroot_expand_args vc;

	vc.flags = 0;
	vc.dfd = atfd(fd);
	
	vchroot_copy_path(&vc.path, path);

	ret = vchroot_expand(&vc);
	if (ret < 0)
		return errno_linux_to_bsd(ret);

	ret = LINUX_SYSCALL(__NR_readlinkat, vc.dfd, vc.path, buf, count);
	if (ret < 0)
		return errno_linux_to_bsd(ret);

	if (ret > 1 && buf[0] == '/')
	{
		long length = readlink_proc(vc.path, buf, count);
		if (length > 0)
			return length;
	}

	return ret;
}
