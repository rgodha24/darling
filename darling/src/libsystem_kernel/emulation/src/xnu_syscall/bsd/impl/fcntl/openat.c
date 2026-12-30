#include <darling/emulation/xnu_syscall/bsd/impl/fcntl/openat.h>

#include <sys/fcntl.h>
#include <sys/errno.h>

#include <darling/emulation/xnu_syscall/bsd/impl/fcntl/open.h>
#include <darling/emulation/xnu_syscall/bsd/helper/xattr/filesec_store.h>
#include <darling/emulation/common/base.h>
#include <darling/emulation/common/linux_abi.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/conversion/fcntl/open.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/conversion/common_at.h>
#include <darling/emulation/conversion/stat/common.h>
#include <darling/emulation/common/simple.h>
#include <darling/emulation/linux_premigration/vchroot_expand.h>
#include <darling/emulation/xnu_syscall/bsd/helper/bsdthread/cancelable.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/nofile_limit.h>
#include <darling/emulation/xnu_syscall/bsd/helper/bpf/bpf_device.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/ownership.h>

#include <darlingserver/rpc.h>

#ifndef O_NOFOLLOW
#	define O_NOFOLLOW 0x0100
#endif
#ifndef O_CLOEXEC
#	define O_CLOEXEC 0x1000000
#endif
#ifndef O_DIRECTORY
#	define O_DIRECTORY 0x100000
#endif

extern int strcmp(const char *s1, const char *s2);
extern __SIZE_TYPE__ strlen(const char* s);

#ifdef __NR_newfstatat
#	define OPENAT_STATAT __NR_newfstatat
#else
#	define OPENAT_STATAT __NR_fstatat64
#endif
extern char* strcpy(char* dst, const char* src);

// O_SYMLINK opens the object itself; unlike what its name suggests it only differs from a plain open when the object
// is a symlink (observed on macOS 26.7.3: a regular file or directory opened with O_SYMLINK can be read, written
// and fstat'ed as usual, a symlink can only be fstat'ed and read fails with EPERM). The O_PATH descriptor we need
// for a symlink can't be read, written or have its xattrs read (EBADF), so a regular file or directory is reopened
// through /proc/self/fd with the access asked for (O_PATH kept if that fails, e.g. EACCES or a directory opened for
// writing). Test: libsystem_kernel_path_flags.c.
// O_EXEC and O_SEARCH come here too: their descriptor stays O_PATH only if it cannot be opened as asked.
#ifndef LINUX_O_PATH
#	define LINUX_O_PATH 0x200000
#endif
static int host_file_stat(int fd, struct linux_stat* status)
{
#ifdef __NR_fstat64
	return LINUX_SYSCALL(__NR_fstat64, fd, status);
#else
	return LINUX_SYSCALL(__NR_fstat, fd, status);
#endif
}

static int reopen_non_symlink(int pfd, int linux_flags)
{
	struct linux_stat st;
	if (host_file_stat(pfd, &st) < 0)
		return pfd;
	unsigned int fmt = st.st_mode & 0170000;
	if (fmt != 0100000 && fmt != 0040000) // S_IFREG, S_IFDIR
		return pfd;
	char path[32];
	__simple_sprintf(path, "/proc/self/fd/%d", pfd);
	int nfd = LINUX_SYSCALL(__NR_openat, LINUX_AT_FDCWD, path, linux_flags & ~(LINUX_O_PATH | LINUX_O_NOFOLLOW), 0);
	if (nfd < 0)
		return pfd;
	// the caller must get the descriptor number open() chose (the lowest free one), so the new file replaces the
	// O_PATH descriptor in place
	// (if dup3 fails the O_PATH descriptor stays, as when the reopen fails)
	LINUX_SYSCALL(__NR_dup3, nfd, pfd, (linux_flags & LINUX_O_CLOEXEC) ? LINUX_O_CLOEXEC : 0);
	LINUX_SYSCALL(__NR_close, nfd);
	return pfd;
}

#define LINUX_RESOLVE_NO_SYMLINKS 0x04
#define LINUX_RESOLVE_BENEATH 0x08
#define LINUX_X_OK 1
#define LINUX_LOCK_SH 1
#define LINUX_LOCK_EX 2
#define LINUX_LOCK_NB 4

LINUX_ABI_BEGIN
struct linux_open_how { unsigned long long flags, mode, resolve; };
LINUX_ABI_END

// openat() of a path from a strict lookup. The lookup has resolved every link that may be followed, so a link the
// kernel meets now was put there since: openat2() refuses it, closing the gap between the check and the open.
static long open_resolved(bool cancelable, int dfd, const char* path, int linux_flags, unsigned int mode, bool beneath)
{
	struct linux_open_how how = {
		.flags = linux_flags,
		.mode = (linux_flags & LINUX_O_CREAT) ? (mode & 07777) : 0,
		// an absolute path is one the lookup could not keep on dfd (see vchroot_rebase_beneath)
		.resolve = LINUX_RESOLVE_NO_SYMLINKS | ((beneath && path[0] != '/') ? LINUX_RESOLVE_BENEATH : 0),
	};
	// openat() ignores the other flags of an O_PATH open, openat2() rejects them
	if (linux_flags & LINUX_O_PATH)
		how.flags &= LINUX_O_PATH | LINUX_O_DIRECTORY | LINUX_O_NOFOLLOW | LINUX_O_CLOEXEC;

	long ret;
	int tries = 0;
	do // EAGAIN: a rename or mount raced with a RESOLVE_BENEATH lookup
		ret = LINUX_SYSCALL_C(cancelable, __NR_openat2, dfd, path, &how, sizeof(how));
	while (ret == -LINUX_EAGAIN && ++tries < 8);
	// no openat2() (Linux before 5.6, or a seccomp filter): the lookup's answer stands, and only a final link put
	// there since is refused
	if (ret == -LINUX_ENOSYS || ret == -LINUX_EPERM)
		ret = LINUX_SYSCALL_C(cancelable, __NR_openat, dfd, path, linux_flags | LINUX_O_NOFOLLOW, mode);
	return ret;
}

// O_EXEC and O_SEARCH ask for execute (search) permission and nothing else, on a regular file or, with O_DIRECTORY,
// a directory (XNU's vn_authorize_open_existing). `pfd` is an O_PATH descriptor, which checks neither. Returns it,
// or a Linux error after closing it.
static int check_exec_only(int pfd, int flags)
{
	struct linux_stat st;
	int ret = host_file_stat(pfd, &st);
	if (ret == 0)
	{
		unsigned int fmt = st.st_mode & 0170000;
		if (fmt == 0120000 && !(flags & BSD_O_SYMLINK)) // S_IFLNK
			ret = -LINUX_ELOOP;
		else if (fmt == 0040000) // S_IFDIR
			ret = (flags & BSD_O_DIRECTORY) ? 0 : -LINUX_EISDIR;
		else if (fmt == 0140000) // S_IFSOCK
			ret = -LINUX_EOPNOTSUPP;
		else if (fmt != 0100000) // S_IFREG
			ret = -LINUX_EACCES;
	}
	if (ret == 0)
	{
		char path[32];
		__simple_sprintf(path, "/proc/self/fd/%d", pfd);
		ret = LINUX_SYSCALL(__NR_faccessat, LINUX_AT_FDCWD, path, LINUX_X_OK);
	}
	if (ret < 0)
	{
		LINUX_SYSCALL(__NR_close, pfd);
		return ret;
	}
	return pfd;
}

// O_EXLOCK and O_SHLOCK: open() takes the lock of flock(2), waiting for it unless O_NONBLOCK is given, and truncates only
// once it has it. O_EXLOCK wins if both are given. Test: darling/tests/open-lock.c
static long lock_opened(int fd, int flags, bool cancelable)
{
	int op = ((flags & BSD_O_EXLOCK) ? LINUX_LOCK_EX : LINUX_LOCK_SH) | ((flags & BSD_O_NONBLOCK) ? LINUX_LOCK_NB : 0);
	long ret = LINUX_SYSCALL_C(cancelable, __NR_flock, fd, op);
	if (ret == -LINUX_EBADF) // an O_PATH descriptor, i.e. a symbolic link itself (O_SYMLINK)
		ret = -LINUX_EOPNOTSUPP;
	if (ret == 0 && (flags & BSD_O_TRUNC))
	{
		ret = LINUX_SYSCALL(__NR_ftruncate, fd, 0);
		if (ret == -LINUX_EINVAL) // not open for writing (macOS truncates with O_RDONLY too) or not a regular file
		{
			char path[32];
			__simple_sprintf(path, "/proc/self/fd/%d", fd);
			ret = LINUX_SYSCALL(__NR_truncate, path, 0);
			if (ret == -LINUX_EINVAL) // not a regular file: O_TRUNC has no effect
				ret = 0;
		}
	}
	if (ret < 0)
	{
		LINUX_SYSCALL(__NR_close, fd);
		return errno_linux_to_bsd(ret);
	}
	return fd;
}

// The open of the host, strict for a strict lookup
static long open_once(bool cancelable, const struct vchroot_expand_args* vc, int linux_flags, unsigned int mode)
{
	if (vc->flags & VCHROOT_STRICT)
		return open_resolved(cancelable, vc->dfd, vc->path, linux_flags, mode, vc->flags & VCHROOT_RESOLVE_BENEATH);
	return LINUX_SYSCALL_C(cancelable, __NR_openat, vc->dfd, vc->path, linux_flags, mode);
}

static long open_expanded(bool cancelable, const struct vchroot_expand_args* vc, int linux_flags, unsigned int mode)
{
	const int write = (linux_flags & (LINUX_O_WRONLY | LINUX_O_RDWR | LINUX_O_TRUNC)) != 0;
	const int append_ok = (linux_flags & LINUX_O_APPEND) && !(linux_flags & LINUX_O_TRUNC);
	const int nofollow = (linux_flags & LINUX_O_EXCL) != 0;
	int created = 0;
	long ret = 0;

	// vn_open_auth() in bsd/vfs/vfs_vnops.c: O_CREAT looks the name up first. An existing name is either
	// EEXIST (with O_EXCL) or an open of that file (its own flags decide); only a missing name asks the
	// directory for permission to create it. An immutable directory refuses new names; an append directory
	// allows them. A file refuses a write open unless it only appends, and then only for an append flag.
	if (linux_flags & LINUX_O_CREAT)
	{
		ret = ownership_check_create(vc->dfd, vc->path, nofollow);
		if (ret == -LINUX_EEXIST)
		{
			if (linux_flags & LINUX_O_EXCL)
				return -LINUX_EEXIST;
		}
		else if (ret < 0)
			return ret;
		else
			created = 1;
	}
	if (write && !created)
	{
		ret = ownership_check_flags(-1, vc->dfd, vc->path, !(vc->flags & VCHROOT_FOLLOW), append_ok);
		if (ret < 0)
			return ret;
	}
	const int access = (linux_flags & 3) == LINUX_O_WRONLY ? OWNERSHIP_WRITE :
		(linux_flags & 3) == LINUX_O_RDWR ? OWNERSHIP_READ | OWNERSHIP_WRITE : OWNERSHIP_READ;
	OWNERSHIP_CALL(ret, open_once(cancelable, vc, linux_flags, mode), vc->dfd, vc->path,
		access | (linux_flags & LINUX_O_TRUNC ? OWNERSHIP_WRITE : 0) | (linux_flags & LINUX_O_CREAT ? OWNERSHIP_PARENT : 0));
	return ret;
}

// O_CREAT where the file, if this call is the one that makes it, gets an access control list: the one asked for
// (`xsec`, may be NULL) with what it inherits from its directory; and its owner, if that is not the container's user.
// *error is the BSD errno if one of them cannot be set.
static long create_with_acl(bool cancelable, const struct vchroot_expand_args* vc, int linux_flags, unsigned int mode,
	const void* xsec, long* error)
{
	long ret = open_expanded(cancelable, vc, linux_flags | LINUX_O_EXCL, mode);
	if (ret == -LINUX_EEXIST && !(linux_flags & LINUX_O_EXCL))
		return open_expanded(cancelable, vc, linux_flags, mode);
	if (ret < 0)
		return ret;

	const struct xattr_target target = { .fd = ret, .dfd = -1, .path = NULL, .nofollow = 0 };
	*error = filesec_inherit(&target, vc->dfd, vc->path, 0, xsec);
	if (*error >= 0)
		*error = errno_linux_to_bsd(ownership_created(ret, vc->dfd, vc->path));
	if (*error < 0)
	{
		LINUX_SYSCALL(__NR_unlinkat, vc->dfd, vc->path, 0);
		LINUX_SYSCALL(__NR_close, ret);
	}
	return ret;
}

long sys_openat(int fd, const char* filename, int flags, unsigned int mode)
{
	CANCELATION_POINT();
	return sys_openat_common(fd, filename, flags, mode, true);
}

long sys_openat_nocancel(int fd, const char* filename, int flags, unsigned int mode)
{
	return sys_openat_common(fd, filename, flags, mode, false);
}

long sys_openat_dprotected_np(int fd, const char* path, int flags, int protection_class,
                              int dpflags, int mode, int authfd)
{
	if (!(dpflags & O_DP_AUTHENTICATE)) {
		return sys_openat_nocancel(fd, path, flags, mode);
	}
	if ((flags & (O_CREAT | O_TRUNC)) || (flags & O_ACCMODE) != O_RDONLY) {
		return -EINVAL;
	}
	struct linux_stat reference;
	if (authfd != AUTH_OPEN_NOAUTHFD && host_file_stat(authfd, &reference) < 0) {
		return -EBADF;
	}

	int file = sys_openat_nocancel(fd, path, flags, 0);
	if (file < 0) {
		return file;
	}
	struct linux_stat opened;
	int result = host_file_stat(file, &opened);
	if (result < 0) {
		result = errno_linux_to_bsd(result);
	} else if (authfd != AUTH_OPEN_NOAUTHFD && opened.st_dev != reference.st_dev) {
		result = -EAUTH;
	}
	if (result < 0) {
		LINUX_SYSCALL(__NR_close, file);
		return result;
	}
	// Keep ordinary read-only opens working without a filesystem integrity backend.
	return file;
}

long sys_openat_common(int fd, const char* filename, int flags, unsigned int mode, bool cancelable)
{
	return sys_openat_filesec(fd, filename, flags, mode, NULL, cancelable);
}

long sys_openat_filesec(int fd, const char* filename, int flags, unsigned int mode, const void* xsec, bool cancelable)
{
	int ret, linux_flags;
	if (!filename)
		return -EFAULT;

	if ((flags & BSD_O_NOFOLLOW_ANY) && (flags & BSD_O_NOFOLLOW))
		return -EINVAL;
	// XNU takes O_EXEC (and so O_SEARCH) without an access mode only
	if ((flags & BSD_O_EXEC) && (flags & (BSD_O_WRONLY | BSD_O_RDWR)))
		return -EINVAL;
	// a file being created or truncated is opened as without O_EXEC
	if (flags & (BSD_O_CREAT | BSD_O_TRUNC))
	{
		if ((flags & BSD_O_EXEC) && (flags & BSD_O_CREAT) && (flags & BSD_O_DIRECTORY))
			return -EINVAL;
		flags &= ~BSD_O_EXEC;
	}

	linux_flags = oflags_bsd_to_linux(flags);
	// O_PATH first: the object's type and permission are checked before anything is opened for reading
	if (flags & BSD_O_EXEC)
		linux_flags |= LINUX_O_PATH;

	bool lock = flags & (BSD_O_EXLOCK | BSD_O_SHLOCK);
	if (lock)
		linux_flags &= ~LINUX_O_TRUNC;

	if (sizeof(void*) == 4)
	{
		linux_flags |= LINUX_O_LARGEFILE;
	}

	// XNU /dev/random behaves like Linux /dev/urandom
	if (strcmp(filename, "/dev/random") == 0)
		filename = "/dev/urandom";
	// Expected by launchd and CF
	else if (strcmp(filename, "/dev/autofs_nowait") == 0)
		filename = "/dev/null";
	// (with O_RESOLVE_BENEATH the lookup below refuses it, as any absolute path)
	else if (strcmp(filename, "/dev/console") == 0 && !(flags & BSD_O_RESOLVE_BENEATH)) {
		// redirect console output to darlingserver
		int err = dserver_rpc_console_open(&ret);
		if (err < 0) {
			__simple_printf("dserver_rpc_console_open failed internally: %d", err);
			__simple_abort();
		}
		if (err > 0) {
			ret = errno_linux_to_bsd(-err);
		}
		return nofile_limit_check_new(ret);
	}

	struct vchroot_expand_args vc;
	// O_EXCL together with O_CREAT never follows a final symbolic link: a dangling or live link
	// makes the call fail with EEXIST (POSIX open(2)) instead of creating or opening its target.
	// Resolving the link here would hide it from the kernel.
	bool exclusive_create = (flags & BSD_O_CREAT) && (flags & BSD_O_EXCL);
	vc.flags = (flags & BSD_O_SYMLINK || flags & BSD_O_NOFOLLOW || exclusive_create) ? 0 : VCHROOT_FOLLOW;
	if (flags & BSD_O_NOFOLLOW_ANY)
		vc.flags |= VCHROOT_NOFOLLOW_ANY;
	if (flags & BSD_O_RESOLVE_BENEATH)
		vc.flags |= VCHROOT_RESOLVE_BENEATH;
	vc.dfd = atfd(fd);

	// a strict open that meets a link the lookup did not see is looked up once more
	bool retried = false;
lookup:
	vchroot_copy_path(&vc.path, filename);
	ret = vchroot_expand(&vc);
	if (ret < 0) {
		return errno_vchroot_to_bsd(ret);
	}

	// /dev/bpfN has no Linux counterpart; it is emulated on packet sockets.
	int bpf_minor = bpf_device_minor(vc.path);
	if (bpf_minor >= 0)
		return bpf_device_open(bpf_minor, flags);

	// when we're given O_SYMLINK, `oflags_bsd_to_linux` translates it into
	// O_NOFOLLOW and O_PATH
	// this is the only way to open the symlink itself on Linux
	// unfortunately, this presents additional challenges
	// only a select few Linux syscalls support O_PATH descriptors, which means
	// that for other syscalls, we either have to check for this and use an
	// `l` variant (e.g. `llistxattr` instead of `listxatrr`) or we're screwed

	// No file is made under a name with a slash after it (lookup_validate_creation_path() in bsd/vfs/vfs_lookup.c):
	// ENOENT if there is no such directory. Linux answers EISDIR whether there is one or not.
	if ((flags & BSD_O_CREAT) && filename[0] != '\0' && filename[strlen(filename) - 1] == '/')
	{
		struct linux_stat st;
		if ((flags & BSD_O_EXCL) && LINUX_SYSCALL(OPENAT_STATAT, vc.dfd, vc.path, &st, 0) >= 0)
			return -EEXIST;
		flags &= ~(BSD_O_CREAT | BSD_O_EXCL);
		linux_flags &= ~(LINUX_O_CREAT | LINUX_O_EXCL);
	}

	const bool with_acl = (flags & BSD_O_CREAT) && (xsec != NULL || ownership_is_foreign() ||
		filesec_parent_has_acl(vc.dfd, vc.path));
	long acl_error = 0;
	if (vc.flags & VCHROOT_STRICT)
		vchroot_rebase_beneath(&vc);
	ret = with_acl ? create_with_acl(cancelable, &vc, linux_flags, mode, xsec, &acl_error) :
		open_expanded(cancelable, &vc, linux_flags, mode);
	if (acl_error < 0)
		return acl_error;
	if ((vc.flags & VCHROOT_STRICT) && ret == -LINUX_ELOOP && !retried)
	{
		retried = true;
		goto lookup;
	}
	if (ret == -LINUX_ENXIO)
	{
		// a socket: vn_authorize_open_existing() in bsd/vfs/vfs_subr.c
		struct linux_stat st;
		if (LINUX_SYSCALL(OPENAT_STATAT, vc.dfd, vc.path, &st, 0) >= 0 && (st.st_mode & 0170000) == 0140000 /* S_IFSOCK */)
			ret = -LINUX_EOPNOTSUPP;
	}
	if (ret >= 0 && (flags & BSD_O_EXEC))
		ret = check_exec_only(ret, flags);
	if (ret < 0)
		// under O_RESOLVE_BENEATH, EXDEV is openat2() refusing to leave dfd
		ret = (flags & BSD_O_RESOLVE_BENEATH) ? errno_vchroot_to_bsd(ret) : errno_linux_to_bsd(ret);
	// O_SEARCH/O_EXEC (through O_PATH) keep the O_PATH descriptor: like XNU, the vnode still allows
	// the descriptor calls that do not need read or write, while read/getdirentries fail with EBADF.
	else if ((linux_flags & LINUX_O_PATH) && !(flags & BSD_O_EXEC))
		ret = reopen_non_symlink(ret, linux_flags);

	ret = nofile_limit_check_new(ret);
	if (lock && ret >= 0)
		ret = lock_opened(ret, flags, cancelable);
	return ret;
}
