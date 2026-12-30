#include <darling/emulation/xnu_syscall/bsd/helper/xattr/filesec_store.h>
#include <darling/emulation/xnu_syscall/bsd/impl/xattr/xattr_utils.h>

#include <sys/types.h>
// kauth.h gives the filesec structures to the kernel and to <sys/acl.h>, which is of a layer above this one
#define _SYS_ACL_H
#include <sys/kauth.h>
#undef _SYS_ACL_H
#include <sys/stat.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/conversion/stat/common.h>
#include <darling/emulation/conversion/common_at.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/opath_fd.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/ownership.h>

#define FILESEC_LINUX_XATTR XATTR_LINUX_NAMESPACE KAUTH_FILESEC_XATTR
_Static_assert(FILESEC_SIZE_MAX == KAUTH_FILESEC_SIZE(KAUTH_ACL_MAX_ENTRIES), "FILESEC_SIZE_MAX");
#define FILESEC_PATH_MAX 4128

#ifdef __NR_newfstatat
#	define FS_STATAT __NR_newfstatat
#else
#	define FS_STATAT __NR_fstatat64
#endif
#ifdef __NR_fstat64
#	define FS_FSTAT __NR_fstat64
#else
#	define FS_FSTAT __NR_fstat
#endif

union filesec_buffer
{
	struct kauth_filesec fsec;
	unsigned char bytes[FILESEC_SIZE_MAX];
};

static unsigned int fs_swap(unsigned int v)
{
	return __builtin_bswap32(v);
}

static int fs_entries(const struct kauth_filesec* fsec)
{
	return fsec->fsec_entrycount == KAUTH_FILESEC_NOACL ? 0 : (int) fsec->fsec_entrycount;
}

// between the host order of the system calls and the big-endian one of the attribute
static void fs_swap_all(struct kauth_filesec* fsec, unsigned int entries)
{
	fsec->fsec_magic = fs_swap(fsec->fsec_magic);
	fsec->fsec_entrycount = fs_swap(fsec->fsec_entrycount);
	fsec->fsec_flags = fs_swap(fsec->fsec_flags);
	for (unsigned int i = 0; i < entries; i++)
	{
		fsec->fsec_ace[i].ace_flags = fs_swap(fsec->fsec_ace[i].ace_flags);
		fsec->fsec_ace[i].ace_rights = fs_swap(fsec->fsec_ace[i].ace_rights);
	}
}

static long fs_getxattr_once(const struct xattr_target* t, void* value, unsigned long size)
{
	if (t->fd >= 0)
	{
		char link[32];
		long ret = LINUX_SYSCALL(__NR_fgetxattr, t->fd, FILESEC_LINUX_XATTR, value, size);
		if (ret == -LINUX_EBADF && darling_opath_proc_path(t->fd, link, sizeof(link)))
			ret = LINUX_SYSCALL(__NR_getxattr, link, FILESEC_LINUX_XATTR, value, size);
		return ret;
	}
	return LINUX_SYSCALL(t->nofollow ? __NR_lgetxattr : __NR_getxattr, t->path, FILESEC_LINUX_XATTR, value, size);
}

static long fs_getxattr(const struct xattr_target* t, void* value, unsigned long size)
{
	char link[32];
	long ret;
	OWNERSHIP_CALL(ret, fs_getxattr_once(t, value, size), LINUX_AT_FDCWD,
		t->fd >= 0 ? darling_bsdflags_fd_path(t->fd, link) : t->path, OWNERSHIP_READ);
	return ret;
}

static int xs_descriptor_is_open(int fd)
{
	return LINUX_SYSCALL(__NR_fcntl, fd, 1 /* F_GETFD */) >= 0;
}

// The filesec of the file in host order and its size, 0 if it has none. One that is not valid is ignored, as in xnu.
static long fs_load(const struct xattr_target* t, union filesec_buffer* buf)
{
	long size = fs_getxattr(t, buf, sizeof(*buf));

	// Linux gives user attributes only to who may read the file: then the list is not known, and reported as none.
	// The descriptor of a symbolic link, which has no list, refuses the call with EBADF (it is an O_PATH one).
	if (size == -LINUX_EBADF && xs_descriptor_is_open(t->fd))
		return 0;
	if (size == -LINUX_ENODATA || size == -LINUX_EOPNOTSUPP || size == -LINUX_EACCES || size == -LINUX_EPERM ||
		size == -LINUX_ERANGE)
		return 0;
	if (size < 0)
		return errno_linux_to_bsd(size);
	if (size < (long) KAUTH_FILESEC_SIZE(0) || fs_swap(buf->fsec.fsec_magic) != KAUTH_FILESEC_MAGIC)
		return 0;

	unsigned int entries = fs_swap(buf->fsec.fsec_entrycount);
	if (entries == KAUTH_FILESEC_NOACL)
		return 0;
	if (entries > KAUTH_ACL_MAX_ENTRIES || (long) KAUTH_FILESEC_SIZE(entries) > size)
		return 0;
	fs_swap_all(&buf->fsec, entries);
	return KAUTH_FILESEC_SIZE(entries);
}

static long fs_fstat(const struct xattr_target* t, struct linux_stat* st)
{
	if (t->fd >= 0)
		return LINUX_SYSCALL(FS_FSTAT, t->fd, st);
	return LINUX_SYSCALL(FS_STATAT, LINUX_AT_FDCWD, t->path, st, t->nofollow ? LINUX_AT_SYMLINK_NOFOLLOW : 0);
}

static long fs_chmod(const struct xattr_target* t, unsigned int mode)
{
	if (t->fd >= 0)
		return LINUX_SYSCALL(__NR_fchmod, t->fd, mode);
	return LINUX_SYSCALL(__NR_fchmodat, LINUX_AT_FDCWD, t->path, mode, 0);
}

// NULL removes the attribute
static long fs_change(const struct xattr_target* t, const void* value, unsigned long size)
{
	if (t->fd >= 0)
		return value ? LINUX_SYSCALL(__NR_fsetxattr, t->fd, FILESEC_LINUX_XATTR, value, size, 0) :
			LINUX_SYSCALL(__NR_fremovexattr, t->fd, FILESEC_LINUX_XATTR);
	return value ? LINUX_SYSCALL(__NR_setxattr, t->path, FILESEC_LINUX_XATTR, value, size, 0) :
		LINUX_SYSCALL(__NR_removexattr, t->path, FILESEC_LINUX_XATTR);
}

// takes `buf` in host order and leaves it in the order of the attribute
static long fs_save(const struct xattr_target* t, union filesec_buffer* buf)
{
	struct linux_stat st;
	struct xattr_target by_path = { .fd = -1, .dfd = -1, .nofollow = 0 };
	char link[32];
	if (t->fd >= 0 && darling_opath_proc_path(t->fd, link, sizeof(link)))
	{
		by_path.path = link;
		t = &by_path;
	}
	unsigned long size = 0;
	long r = fs_fstat(t, &st);

	if (r < 0)
		return errno_linux_to_bsd(r);
	// the owner may change the list, as the mode; user attributes ask for write access instead
	if (st.st_uid != (unsigned int) LINUX_SYSCALL0(__NR_geteuid))
		return -EPERM;

	unsigned int type = st.st_mode & S_IFMT;
	if (type != S_IFREG && type != S_IFDIR)
		return buf ? -ENOTSUP : 0;

	if (buf)
	{
		unsigned int entries = buf->fsec.fsec_entrycount;
		size = KAUTH_FILESEC_SIZE(entries);
		fs_swap_all(&buf->fsec, entries);
	}
	r = fs_change(t, buf, size);
	if (r == -LINUX_EACCES && !(st.st_mode & S_IWUSR))
	{
		r = fs_chmod(t, (st.st_mode & ALLPERMS) | S_IWUSR);
		if (r >= 0)
		{
			r = fs_change(t, buf, size);
			long back = fs_chmod(t, st.st_mode & ALLPERMS);
			if (r >= 0)
				r = back;
		}
	}
	if (!buf && (r == -LINUX_ENODATA || r == -LINUX_EOPNOTSUPP))
		return 0;
	if (r == -LINUX_EOPNOTSUPP)
		return -ENOTSUP;
	return r < 0 ? errno_linux_to_bsd(r) : 0;
}

long filesec_check(const void* xsec)
{
	const struct kauth_filesec* fsec = (const struct kauth_filesec*) xsec;

	if (fsec->fsec_magic != KAUTH_FILESEC_MAGIC ||
		(fsec->fsec_entrycount != KAUTH_FILESEC_NOACL && fsec->fsec_entrycount > KAUTH_ACL_MAX_ENTRIES))
		return -EINVAL;
	return 0;
}

long filesec_store_set(const struct xattr_target* t, const void* xsec)
{
	const struct kauth_filesec* fsec = (const struct kauth_filesec*) xsec;
	union filesec_buffer buf;

	if (xsec == FILESEC_REMOVE_ACL)
		return fs_save(t, NULL);
	long r = filesec_check(xsec);
	if (r < 0)
		return r;
	if (fsec->fsec_entrycount == KAUTH_FILESEC_NOACL)
		return fs_save(t, NULL);
	__builtin_memcpy(&buf, fsec, KAUTH_FILESEC_SIZE(fsec->fsec_entrycount));
	return fs_save(t, &buf);
}

long filesec_store_get(const struct xattr_target* t, void* xsec, unsigned long* size)
{
	union filesec_buffer buf;
	long r = fs_load(t, &buf);

	if (r < 0)
		return r;
	if (size == NULL)
		return -EFAULT;
	if (r > 0 && xsec != NULL && *size >= (unsigned long) r)
		__builtin_memcpy(xsec, &buf, r);
	*size = r;
	return 0;
}

static int fs_parent(const char* path, char* parent)
{
	unsigned long len = __builtin_strlen(path);

	while (len > 0 && path[len - 1] == '/')
		len--;
	while (len > 0 && path[len - 1] != '/')
		len--;
	if (len == 0 || len >= FILESEC_PATH_MAX)
		return -1;
	__builtin_memcpy(parent, path, len);
	parent[len] = '\0';
	return 0;
}

int filesec_parent_has_acl(int dfd, const char* path)
{
	char parent[FILESEC_PATH_MAX];
	struct xattr_target dir = { .fd = -1, .dfd = dfd, .path = parent, .nofollow = 0 };

	return fs_parent(path, parent) == 0 && fs_getxattr(&dir, NULL, 0) > 0;
}

// the rules of kauth_acl_inherit() in bsd/kern/kern_authorization.c
long filesec_inherit(const struct xattr_target* t, int dfd, const char* path, int is_directory, const void* xsec)
{
	const struct kauth_filesec* initial = (const struct kauth_filesec*) xsec;
	const unsigned int wanted = is_directory ? KAUTH_ACE_DIRECTORY_INHERIT : KAUTH_ACE_FILE_INHERIT;
	char parent[FILESEC_PATH_MAX];
	struct xattr_target dir = { .fd = -1, .dfd = dfd, .path = parent, .nofollow = 0 };
	union filesec_buffer from, to;
	unsigned int count = 0;

	__builtin_memset(&to, 0, KAUTH_FILESEC_SIZE(0));
	to.fsec.fsec_magic = KAUTH_FILESEC_MAGIC;
	if (initial != NULL)
	{
		for (int i = 0; i < fs_entries(initial); i++)
		{
			if (!(initial->fsec_ace[i].ace_flags & KAUTH_ACE_INHERITED))
				to.fsec.fsec_ace[count++] = initial->fsec_ace[i];
		}
	}
	if ((initial == NULL || initial->fsec_entrycount == KAUTH_FILESEC_NOACL ||
			!(initial->fsec_flags & KAUTH_ACL_NO_INHERIT)) && fs_parent(path, parent) == 0)
	{
		long r = fs_load(&dir, &from);
		if (r < 0)
			return r;
		for (int i = 0; r > 0 && i < fs_entries(&from.fsec); i++)
		{
			if (!(from.fsec.fsec_ace[i].ace_flags & wanted))
				continue;
			if (count == KAUTH_ACL_MAX_ENTRIES)
				return -ENOSPC;
			struct kauth_ace* ace = &to.fsec.fsec_ace[count++];
			*ace = from.fsec.fsec_ace[i];
			ace->ace_flags |= KAUTH_ACE_INHERITED;
			ace->ace_flags &= ~KAUTH_ACE_ONLY_INHERIT;
			if ((ace->ace_flags & KAUTH_ACE_LIMIT_INHERIT) || !is_directory)
				ace->ace_flags &= ~KAUTH_ACE_INHERIT_CONTROL_FLAGS;
		}
	}
	// no list at all, unless the creator asked for an empty one
	if (count == 0 && (initial == NULL || initial->fsec_entrycount == KAUTH_FILESEC_NOACL))
		return 0;
	to.fsec.fsec_entrycount = count;
	return fs_save(t, &to);
}
