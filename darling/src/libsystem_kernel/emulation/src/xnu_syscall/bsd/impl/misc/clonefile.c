#include <darling/emulation/xnu_syscall/bsd/impl/misc/clonefile.h>

#include <stddef.h>
#include <stdint.h>
#include <sys/errno.h>
#include <sys/mman.h>
#include <sys/stat.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/common/linux_abi.h>
#include <darling/emulation/common/simple.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/conversion/duct_errno.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/linux_premigration/vchroot_expand.h>
#include <darling/emulation/conversion/common_at.h>
#include <darling/emulation/conversion/fcntl/open.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/bsdflags.h>
#include <darling/emulation/xnu_syscall/bsd/helper/stat/guest_mount.h>
#include <darling/emulation/xnu_syscall/bsd/helper/stat/linux_statfs.h>
#include <darling/emulation/xnu_syscall/bsd/helper/xattr/appledouble.h>
#include <darling/emulation/xnu_syscall/bsd/helper/xattr/filesec_store.h>
#include <darling/emulation/xnu_syscall/bsd/impl/mman/mman.h>
#include <darling/emulation/xnu_syscall/bsd/impl/unistd/fchown.h>
#include <darling/emulation/xnu_syscall/bsd/impl/unistd/fchownat.h>
#include <darling/emulation/xnu_syscall/bsd/impl/unistd/getuid.h>
#include <darling/emulation/xnu_syscall/bsd/impl/xattr/xattr_utils.h>
#include <darling/emulation/conversion/stat/common.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/ownership.h>

// clonefile(2) promises a copy that is independent of its source, that appears whole or not at all, and that has the
// data, attributes and extended attributes of the source. Sharing the blocks is how APFS does it, not something a
// program can see, so a host file system that cannot share them (ext4 has no FICLONE) gets a copy of the data.
// The rules around it are those of clonefile_internal() in bsd/vfs/vfs_syscalls.c of xnu and the clonefile(2) page.
// Test: darling/tests/clonefile-copy.c

// The Linux values are the same on every architecture unless they are chosen below.
#define LINUX_FICLONE 0x40049409UL // _IOW(0x94, 9, int) in <linux/fs.h>
#ifndef LINUX_O_PATH
#	define LINUX_O_PATH 010000000
#endif
#define LINUX_O_TMPFILE (020000000 | LINUX_O_DIRECTORY)
#define LINUX_AT_NOFOLLOW 0x100
#define LINUX_AT_FOLLOW 0x400
#define LINUX_AT_EMPTY 0x1000
#define LINUX_AT_RMDIR 0x200
#define LINUX_NOREPLACE 1
#define LINUX_DATA 3
#define LINUX_HOLE 4
#define LINUX_STATX_MNT_ID 0x1000
#define LINUX_STATX_ATTR_MOUNT_ROOT 0x2000

#ifdef __NR_newfstatat
#	define HOST_STATAT __NR_newfstatat
#else
#	define HOST_STATAT __NR_fstatat64
#endif

#ifdef __NR_sendfile64
#	define HOST_SENDFILE __NR_sendfile64
#else
#	define HOST_SENDFILE __NR_sendfile
#endif

#define CLONE_KNOWN_FLAGS (XNU_CLONE_NOFOLLOW | XNU_CLONE_NOOWNERCOPY | XNU_CLONE_ACL | \
	XNU_CLONE_NOFOLLOW_ANY | XNU_CLONE_RESOLVE_BENEATH)

// the flags a clone does not take from its source: UF_DATAVAULT and SF_RESTRICTED of <sys/stat.h>
#define FLAGS_NOT_CLONED (0x00000080u | 0x00080000u)

#define ATTRIBUTE_BUFFER 65536UL // XATTR_SIZE_MAX and XATTR_LIST_MAX of Linux
#define DIRECTORY_BUFFER 32768UL

LINUX_ABI_BEGIN
struct clone_statx
{
	uint32_t mask;
	uint32_t block_size;
	uint64_t attributes;
	unsigned char before_mount[128];
	uint64_t mount_id;
	unsigned char remainder[104];
};
struct clone_dirent
{
	uint64_t ino;
	int64_t offset;
	unsigned short length;
	unsigned char type;
	char name[];
};
LINUX_ABI_END
_Static_assert(sizeof(struct clone_statx) == 256, "Linux statx size");
_Static_assert(offsetof(struct clone_statx, mount_id) == 144, "Linux statx mount ID offset");

struct clone
{
	uint32_t flags;
	int copy_owner;     // the caller is root and did not ask for its own ownership
	int parent_acl;     // the new files may inherit an access control list
	int no_reflink;     // the host said that it cannot share blocks
	char* attributes;   // two buffers of ATTRIBUTE_BUFFER bytes, once they are needed
	int has_self;       // the directory being made, which can be inside the one being cloned
	unsigned long long self_dev, self_ino;
};

static long host_stat(int dfd, const char* path, struct linux_stat* st)
{
	return LINUX_SYSCALL(HOST_STATAT, dfd, path, st, LINUX_AT_NOFOLLOW | (path[0] == '\0' ? LINUX_AT_EMPTY : 0));
}

static long host_open(int dfd, const char* path, int flags)
{
	return LINUX_SYSCALL(__NR_openat, dfd, path, flags | LINUX_O_CLOEXEC, 0600);
}

// for the caller only, whatever the umask
static long host_mkdir(int dfd, const char* name)
{
	long ret = LINUX_SYSCALL(__NR_mkdirat, dfd, name, 0700);
	return ret < 0 ? ret : LINUX_SYSCALL(__NR_fchmodat, dfd, name, 0700);
}

static void host_close(int fd)
{
	if (fd >= 0)
		LINUX_SYSCALL(__NR_close, fd);
}

static long long host_seek(int fd, long long offset, int whence)
{
#ifdef __NR__llseek
	long long result;
	long ret = LINUX_SYSCALL(__NR__llseek, fd, (long) (offset >> 32), (long) offset, &result, whence);
	return ret < 0 ? ret : result;
#else
	return LINUX_SYSCALL(__NR_lseek, fd, offset, whence);
#endif
}

static long host_truncate(int fd, long long size)
{
#ifdef __NR_ftruncate64
	return LINUX_SYSCALL(__NR_ftruncate64, fd, (long) size, (long) (size >> 32));
#else
	return LINUX_SYSCALL(__NR_ftruncate, fd, size);
#endif
}

static char* buffer_map(unsigned long size)
{
	void* p = sys_mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
	return (unsigned long) p > (unsigned long) -4096 ? NULL : p;
}

static long copy_range(int from, int to, long long offset, long long end)
{
	long long in = offset, out = offset;

	while (in < end)
	{
		unsigned long part = end - in > 0x40000000 ? 0x40000000UL : (unsigned long) (end - in);
		long n = LINUX_SYSCALL(__NR_copy_file_range, from, &in, to, &out, part, 0);
		if (n == -LINUX_EINTR || n == -LINUX_EAGAIN)
			continue;
		if (n < 0 && n != -LINUX_EIO && n != -LINUX_ENOSPC && n != -LINUX_EDQUOT && n != -LINUX_EFBIG)
			break; // this pair of files, or this kernel, does not have it
		if (n <= 0)
			return n; // 0: the source got shorter
	}
	if (in >= end)
		return 0;

	if (host_seek(to, in, 0) < 0)
		return -LINUX_EIO;
	while (in < end)
	{
		unsigned long part = end - in > 0x40000000 ? 0x40000000UL : (unsigned long) (end - in);
		long n = LINUX_SYSCALL(HOST_SENDFILE, to, from, &in, part);
		if (n == -LINUX_EINTR || n == -LINUX_EAGAIN)
			continue;
		if (n <= 0)
			return n;
	}
	return 0;
}

// `own` tells that nobody else uses the file position of `from`. Returns a Linux errno.
static long copy_data(struct clone* c, int from, int to, const struct linux_stat* st, int own)
{
	const long long size = st->st_size;
	long long offset = 0;
	long ret;

	if (size == 0)
		return 0;
	if (!c->no_reflink)
	{
		ret = LINUX_SYSCALL(__NR_ioctl, to, LINUX_FICLONE, from);
		if (ret >= 0)
			return 0;
		if (ret == -LINUX_ENOSPC || ret == -LINUX_EDQUOT || ret == -LINUX_EIO)
			return ret;
		if (ret != -LINUX_EINVAL) // EINVAL is about these two files
			c->no_reflink = 1;
	}

	if (!own || (long long) st->st_blocks * 512 >= size)
		return copy_range(from, to, 0, size);
	while (offset < size)
	{
		long long data = host_seek(from, offset, LINUX_DATA);
		if (data == -LINUX_ENXIO)
			break;
		long long hole = data < 0 ? data : host_seek(from, data, LINUX_HOLE);
		if (hole < 0)
			return copy_range(from, to, offset, size);
		if (hole > size)
			hole = size;
		ret = copy_range(from, to, data, hole);
		if (ret < 0)
			return ret;
		offset = hole;
	}
	return host_truncate(to, size);
}

static int has_prefix(const char* text, const char* prefix)
{
	while (*prefix != '\0' && *text == *prefix)
	{
		text++;
		prefix++;
	}
	return *prefix == '\0';
}

// The attributes the host file system has for the file. Returns a Linux errno.
static long copy_attributes(struct clone* c, int from, int to)
{
	long length = LINUX_SYSCALL(__NR_flistxattr, from, NULL, 0);

	if (length == -LINUX_EOPNOTSUPP || length == 0)
		return 0;
	if (length < 0)
		return length;
	if (c->attributes == NULL && (c->attributes = buffer_map(2 * ATTRIBUTE_BUFFER)) == NULL)
		return -LINUX_ENOMEM;
	length = LINUX_SYSCALL(__NR_flistxattr, from, c->attributes, ATTRIBUTE_BUFFER);
	if (length < 0)
		return length;

	char* value = c->attributes + ATTRIBUTE_BUFFER;
	for (const char* name = c->attributes; name < c->attributes + length; name += __builtin_strlen(name) + 1)
	{
		// the flags and the access control list have their own rules
		if (!has_prefix(name, XATTR_LINUX_NAMESPACE) || has_prefix(name, DARLING_BSDFLAGS_XATTR) ||
				__builtin_strcmp(name, XATTR_LINUX_NAMESPACE "com.apple.system.Security") == 0)
			continue;
		char link[32];
		long size;
		OWNERSHIP_CALL(size, LINUX_SYSCALL(__NR_fgetxattr, from, name, value, ATTRIBUTE_BUFFER), LINUX_AT_FDCWD,
			darling_bsdflags_fd_path(from, link), OWNERSHIP_READ);
		if (size == -LINUX_ENODATA)
			continue;
		if (size >= 0)
			size = LINUX_SYSCALL(__NR_fsetxattr, to, name, value, size, 0);
		if (size < 0)
			return size;
	}
	return 0;
}

// The list the clone gets: what it inherits from its directory, after the source's own one with CLONE_ACL. `name` is
// the name it has or will have in `dfd`.
static __attribute__((noinline)) long copy_acl(const struct clone* c, int from, int to, int dfd, const char* name,
	int is_directory)
{
	unsigned char list[FILESEC_SIZE_MAX];
	char path[32 + 256];
	unsigned long size = 0;

	if (c->flags & XNU_CLONE_ACL)
	{
		const struct xattr_target source = { .fd = from, .dfd = -1, .path = NULL, .nofollow = 0 };
		size = sizeof(list);
		long ret = filesec_store_get(&source, list, &size);
		if (ret < 0)
			return ret;
	}
	if (size == 0 && !c->parent_acl)
		return 0;
	__simple_snprintf(path, sizeof(path), "/proc/self/fd/%d/%s", dfd, name);
	const struct xattr_target target = { .fd = to, .dfd = -1, .path = NULL, .nofollow = 0 };
	return filesec_inherit(&target, LINUX_AT_FDCWD, path, is_directory, size ? list : NULL);
}

static long set_times(int fd, const char* path, const struct linux_stat* st)
{
	const long times[4] = { st->st_atime, st->st_atime_nsec, st->st_mtime, st->st_mtime_nsec };
	return LINUX_SYSCALL(__NR_utimensat, fd, path, times, path ? LINUX_AT_NOFOLLOW : 0);
}

// Everything but the data and the access control list. The times come last.
static long copy_metadata(struct clone* c, int from, int to, const struct linux_stat* st, int dfd, const char* name)
{
	const int is_directory = (st->st_mode & S_IFMT) == S_IFDIR;
	struct darling_file_attributes own;
	struct darling_birthtime birth;
	long ret;

	ret = copy_attributes(c, from, to);
	if (ret < 0)
		return errno_linux_to_bsd(ret);

	int has_birth = darling_file_attributes_get_fd(from, &own);
	const int has_owner = own.known & DARLING_ATTRIBUTES_OWNER;
	const unsigned int uid = own.uid, gid = own.gid, mode = has_owner ? own.mode : st->st_mode;
	own.known &= ~DARLING_ATTRIBUTES_OWNER;
	own.flags &= ~FLAGS_NOT_CLONED;
	if (!has_birth && darling_birthtime_at(from, "", LINUX_AT_EMPTY, &birth))
	{
		own.birth_seconds = birth.seconds;
		own.birth_nanoseconds = birth.nanoseconds;
		own.known |= DARLING_ATTRIBUTES_BIRTH;
	}
	if (own.known || own.flags)
	{
		char link[32];
		ret = darling_file_attributes_store(darling_bsdflags_fd_path(to, link), &own);
		// as chflags() on a file system that keeps no attributes: only a flag that is lost is an error
		if (ret < 0 && (ret != -LINUX_EOPNOTSUPP || own.flags))
			return errno_linux_to_bsd(ret);
	}

	if (c->copy_owner)
	{
		ret = sys_fchown(to, stat_uid_linux_to_bsd(st->st_uid), stat_gid_linux_to_bsd(st->st_gid));
		if (ret < 0)
			return ret;
	}
	// "setuid and setgid bits are turned off in the mode bits for regular files", clonefile(2)
	ret = LINUX_SYSCALL(__NR_fchmod, to, mode & (is_directory ? 07777 : 01777));
	if (ret >= 0 && c->copy_owner && has_owner)
		ret = ownership_set(to, -1, NULL, uid, gid, mode & (is_directory ? 07777 : 01777));
	else if (ret >= 0)
		ret = ownership_created(to, dfd, name);
	if (ret >= 0)
		ret = set_times(to, NULL, st);
	return ret < 0 ? errno_linux_to_bsd(ret) : 0;
}

static __attribute__((noinline)) long clone_link(const struct clone* c, int sfd, const char* source, int dfd,
	const char* name, const struct linux_stat* st)
{
	char target[4097];
	long ret = LINUX_SYSCALL(__NR_readlinkat, sfd, source, target, sizeof(target) - 1);

	if (ret >= 0)
	{
		target[ret] = '\0';
		OWNERSHIP_CALL(ret, LINUX_SYSCALL(__NR_symlinkat, target, dfd, name), dfd, name, OWNERSHIP_PARENT);
	}
	if (ret < 0)
		return errno_linux_to_bsd(ret);
	if (c->copy_owner)
	{
		ret = chown_result(LINUX_SYSCALL(__NR_fchownat, dfd, name, st->st_uid, st->st_gid, LINUX_AT_NOFOLLOW));
		if (ret < 0)
			goto fail;
	}
	ret = set_times(dfd, name, st);
	if (ret >= 0)
		return 0;
	ret = errno_linux_to_bsd(ret);
fail:
	LINUX_SYSCALL(__NR_unlinkat, dfd, name, 0);
	return ret;
}

static int wants_acl(const struct clone* c)
{
	return c->parent_acl || (c->flags & XNU_CLONE_ACL);
}

static long fill_file(struct clone* c, int from, int to, const struct linux_stat* st, int own, int dfd,
	const char* name)
{
	long ret = copy_data(c, from, to, st, own);
	if (ret < 0)
		return errno_linux_to_bsd(ret);
	ret = wants_acl(c) ? copy_acl(c, from, to, dfd, name, 0) : 0;
	return ret < 0 ? ret : copy_metadata(c, from, to, st, dfd, name);
}

static long clone_tree(struct clone* c, int from, int to);

static long fill_directory(struct clone* c, int from, int to, const struct linux_stat* st, int dfd, const char* name)
{
	// first the list, which the entries inherit from
	long ret = wants_acl(c) ? copy_acl(c, from, to, dfd, name, 1) : 0;
	if (ret >= 0)
		ret = clone_tree(c, from, to);
	return ret < 0 ? ret : copy_metadata(c, from, to, st, dfd, name);
}

static long clone_entry(struct clone* c, int sfd, int dfd, const char* name)
{
	struct linux_stat st;
	int from = -1, to = -1;
	long ret = host_stat(sfd, name, &st);

	if (ret < 0)
		return errno_linux_to_bsd(ret);
	switch (st.st_mode & S_IFMT)
	{
		case S_IFLNK:
			return clone_link(c, sfd, name, dfd, name, &st);
		case S_IFREG:
			OWNERSHIP_CALL(ret, host_open(sfd, name, LINUX_O_NOFOLLOW | LINUX_O_NONBLOCK), sfd, name, OWNERSHIP_READ);
			from = ret;
			if (ret >= 0)
				to = ret = host_open(dfd, name, LINUX_O_WRONLY | LINUX_O_CREAT | LINUX_O_EXCL);
			ret = ret < 0 ? errno_linux_to_bsd(ret) : fill_file(c, from, to, &st, 1, dfd, name);
			break;
		case S_IFDIR:
			if (c->has_self && st.st_dev == c->self_dev && st.st_ino == c->self_ino)
				return 0;
			from = ret = host_open(sfd, name, LINUX_O_DIRECTORY | LINUX_O_NOFOLLOW);
			if (ret >= 0)
				ret = host_mkdir(dfd, name);
			if (ret >= 0)
				to = ret = host_open(dfd, name, LINUX_O_DIRECTORY | LINUX_O_NOFOLLOW);
			ret = ret < 0 ? errno_linux_to_bsd(ret) : fill_directory(c, from, to, &st, dfd, name);
			break;
		default:
			ret = LINUX_SYSCALL(__NR_mknodat, dfd, name, st.st_mode & (S_IFMT | 07777), (unsigned int) st.st_rdev);
			if (ret >= 0)
				ret = LINUX_SYSCALL(__NR_fchmodat, dfd, name, st.st_mode & 07777);
			if (ret >= 0)
				ret = set_times(dfd, name, &st);
			return ret < 0 ? errno_linux_to_bsd(ret) : 0;
	}
	host_close(from);
	host_close(to);
	return ret;
}

// Calls `visit` for every entry of `dir` but "." and ".."; stops at its first error, a BSD errno.
static long each_entry(struct clone* c, int dir, int to, long (*visit)(struct clone*, int, int, const char*))
{
	char* buffer = buffer_map(DIRECTORY_BUFFER);
	long ret, length;

	if (buffer == NULL)
		return -ENOMEM;
	do
	{
		length = LINUX_SYSCALL(__NR_getdents64, dir, buffer, DIRECTORY_BUFFER);
		ret = length < 0 ? errno_linux_to_bsd(length) : 0;
		for (long at = 0; ret == 0 && at < length;)
		{
			const struct clone_dirent* entry = (const struct clone_dirent*) (buffer + at);
			const char* name = entry->name;
			at += entry->length;
			if (name[0] == '.' && (name[1] == '\0' || (name[1] == '.' && name[2] == '\0')))
				continue;
			ret = visit(c, dir, to, name);
		}
	}
	while (ret == 0 && length > 0);
	sys_munmap(buffer, DIRECTORY_BUFFER);
	return ret;
}

static long clone_tree(struct clone* c, int from, int to)
{
	return each_entry(c, from, to, clone_entry);
}

// Takes a half-made directory away again.
static long remove_entry(struct clone* c, int dfd, int unused, const char* name)
{
	(void) unused;
	long ret;
	OWNERSHIP_CALL(ret, LINUX_SYSCALL(__NR_unlinkat, dfd, name, 0), dfd, name, OWNERSHIP_PARENT);
	if (ret >= 0)
		return 0;
	int fd = host_open(dfd, name, LINUX_O_DIRECTORY | LINUX_O_NOFOLLOW);
	if (fd >= 0)
	{
		LINUX_SYSCALL(__NR_fchmod, fd, 0700);
		each_entry(c, fd, -1, remove_entry);
		host_close(fd);
	}
	OWNERSHIP_CALL(ret, LINUX_SYSCALL(__NR_unlinkat, dfd, name, LINUX_AT_RMDIR), dfd, name, OWNERSHIP_PARENT);
	return 0;
}

// The whole directory is made under another name and then takes its own, so nobody sees a part of it.
static long clone_directory(struct clone* c, int from, const struct linux_stat* st, int dfd, const char* name)
{
	char temporary[32];
	struct linux_stat self;
	uint32_t random[2];
	long ret;

	do
	{
		ret = LINUX_SYSCALL(__NR_getrandom, random, sizeof(random), 0);
		if (ret < 0)
			return errno_linux_to_bsd(ret);
		__simple_sprintf(temporary, ".clone-%x%x", random[0], random[1]);
		OWNERSHIP_CALL(ret, host_mkdir(dfd, temporary), dfd, name, OWNERSHIP_PARENT);
	}
	while (ret == -LINUX_EEXIST);
	if (ret < 0)
		return errno_linux_to_bsd(ret);

	const int to = ret = host_open(dfd, temporary, LINUX_O_DIRECTORY | LINUX_O_NOFOLLOW);
	if (ret >= 0)
		ret = host_stat(to, "", &self);
	if (ret >= 0)
	{
		c->has_self = 1;
		c->self_dev = self.st_dev;
		c->self_ino = self.st_ino;
		ret = fill_directory(c, from, to, st, dfd, temporary);
	}
	else
		ret = errno_linux_to_bsd(ret);
	host_close(to);
	if (ret >= 0)
	{
		OWNERSHIP_CALL(ret, LINUX_SYSCALL(__NR_renameat2, dfd, temporary, dfd, name, LINUX_NOREPLACE), dfd, temporary,
			OWNERSHIP_PARENT | OWNERSHIP_WRITE);
		if (ret < 0)
			ret = errno_linux_to_bsd(ret);
	}
	if (ret < 0)
		remove_entry(c, dfd, -1, temporary);
	return ret;
}

// The file gets its name when it is complete, where the host has files without one.
static long clone_file(struct clone* c, int from, const struct linux_stat* st, int own, int dfd, const char* name)
{
	char link[32];
	int named = 0;
	long ret;

	OWNERSHIP_CALL(ret, host_open(dfd, ".", LINUX_O_WRONLY | LINUX_O_TMPFILE), dfd, name, OWNERSHIP_PARENT);

	if (ret == -LINUX_EOPNOTSUPP || ret == -LINUX_EISDIR || ret == -LINUX_EINVAL)
	{
		named = 1;
		OWNERSHIP_CALL(ret, host_open(dfd, name, LINUX_O_WRONLY | LINUX_O_CREAT | LINUX_O_EXCL), dfd, name, OWNERSHIP_PARENT);
	}
	if (ret < 0)
		return errno_linux_to_bsd(ret);

	const int to = ret;
	ret = fill_file(c, from, to, st, own, dfd, name);
	if (ret >= 0 && !named)
	{
		__simple_sprintf(link, "/proc/self/fd/%d", to);
		OWNERSHIP_CALL(ret, LINUX_SYSCALL(__NR_linkat, LINUX_AT_FDCWD, link, dfd, name, LINUX_AT_FOLLOW), dfd, name, OWNERSHIP_PARENT);
		if (ret < 0)
			ret = errno_linux_to_bsd(ret);
	}
	host_close(to);
	if (ret < 0 && named)
		remove_entry(c, dfd, -1, name);
	return ret;
}

// The attributes that are kept beside the source because its own file system has no room for them.
static __attribute__((noinline)) long copy_sidecar(struct clone* c, int from, int dfd, const char* name)
{
	char link[32], path[4097];
	unsigned long names_size, value_size = 0;
	char *names, *value = NULL;
	long ret;

	__simple_sprintf(link, "/proc/self/fd/%d", from);
	ret = LINUX_SYSCALL(__NR_readlinkat, LINUX_AT_FDCWD, link, path, sizeof(path) - 1);
	if (ret <= 0 || path[0] != '/')
		return 0;
	path[ret] = '\0';
	ret = appledouble_list(LINUX_AT_FDCWD, path, NULL, 0);
	if (ret <= 0)
		return 0;
	names_size = ret;
	names = buffer_map(names_size);
	if (names == NULL)
		return -ENOMEM;
	ret = appledouble_list(LINUX_AT_FDCWD, path, names, names_size);
	if (ret > (long) names_size)
		ret = names_size;
	for (const char *entry = names, *end = names + ret; ret >= 0 && entry < end; entry += __builtin_strlen(entry) + 1)
	{
		if (!(c->flags & XNU_CLONE_ACL) && xattr_is_protected(entry))
			continue;
		long size = appledouble_get(LINUX_AT_FDCWD, path, entry, NULL, 0, 0);
		if (size == -ENOATTR)
			continue;
		ret = size;
		if (size > (long) value_size)
		{
			if (value != NULL)
				sys_munmap(value, value_size);
			value_size = size;
			value = buffer_map(value_size);
			if (value == NULL)
				ret = -ENOMEM;
		}
		if (ret >= 0)
			ret = size = appledouble_get(LINUX_AT_FDCWD, path, entry, value, value_size, 0);
		if (ret >= 0)
			ret = appledouble_set(dfd, name, entry, value, size, 0);
	}
	sys_munmap(names, names_size);
	if (value != NULL)
		sys_munmap(value, value_size);
	return ret == APPLEDOUBLE_UNUSABLE ? 0 : ret;
}

// Whether the volume is one that has clones, which is what VOL_CAP_INT_CLONE says about it: an APFS one.
static __attribute__((noinline)) long check_volume(int fd)
{
	struct linux_statfs64 host;
	struct bsd_statfs64 volume;
	char link[32], path[4097];
	unsigned long long fsid = 0;
	long ret = linux_statfs_fd(fd, &host);

	if (ret < 0)
		return errno_linux_to_bsd(ret);
	switch ((unsigned int) host.f_type)
	{
		case 0xef53:     // ext2, ext3, ext4
		case 0x58465342: // xfs
		case 0x9123683e: // btrfs
		case 0xf2f52010: // f2fs
		case 0x794c7630: // overlay
			return 0;
	}
	__simple_sprintf(link, "/proc/self/fd/%d", fd);
	ret = LINUX_SYSCALL(__NR_readlinkat, LINUX_AT_FDCWD, link, path, sizeof(path) - 1);
	if (ret < 0)
		return errno_linux_to_bsd(ret);
	path[ret] = '\0';
	ret = guest_mount_describe(path, fsid, &volume);
	if (ret < 0)
		return ret;
	return __builtin_strcmp(volume.f_fstypename, "apfs") == 0 ? 0 : -ENOTSUP;
}

static long host_statx(int fd, struct clone_statx* st)
{
#ifdef __NR_statx
	long ret = LINUX_SYSCALL(__NR_statx, fd, "", LINUX_AT_EMPTY, LINUX_STATX_MNT_ID, st);
	return ret < 0 ? errno_linux_to_bsd(ret) : 0;
#else
	return -ENOTSUP;
#endif
}

// `opened` is the caller's descriptor of the source, or -1. `source` is an O_PATH one of ours.
static long clone_source(int source, int opened, int dfd, const char* name, uint32_t flags, int parent_acl)
{
	struct clone c = { .flags = flags, .parent_acl = parent_acl };
	struct linux_stat st, existing;
	struct clone_statx source_volume, volume;
	char link[32];
	int32_t uid;
	int from = -1;
	long ret = host_stat(source, "", &st);

	if (ret < 0)
		return errno_linux_to_bsd(ret);
	const unsigned int type = st.st_mode & S_IFMT;
	if (type != S_IFREG && type != S_IFDIR && type != S_IFLNK)
		return -EINVAL;
	ret = host_statx(source, &source_volume);
	if (ret < 0)
		return ret;
	if (type == S_IFDIR && (source_volume.attributes & LINUX_STATX_ATTR_MOUNT_ROOT))
		return -EINVAL;
	if (host_stat(dfd, name, &existing) >= 0)
		return -EEXIST;
	ret = host_statx(dfd, &volume);
	if (ret < 0)
		return ret;
	if (volume.mount_id != source_volume.mount_id)
		return -EXDEV;
	ret = check_volume(source);
	if (ret < 0)
		return ret;

	__getuidgid(&uid, NULL);
	c.copy_owner = uid == 0 && !(flags & XNU_CLONE_NOOWNERCOPY);
	__simple_sprintf(link, "/proc/self/fd/%d", source);
	if (type == S_IFLNK)
		ret = clone_link(&c, source, "", dfd, name, &st);
	else
	{
		OWNERSHIP_CALL(ret, host_open(LINUX_AT_FDCWD, link, LINUX_O_NONBLOCK), LINUX_AT_FDCWD, link, OWNERSHIP_READ);
		from = ret;
		if (from < 0 && opened < 0)
			ret = errno_linux_to_bsd(from);
		else if (type == S_IFDIR)
			ret = from < 0 ? errno_linux_to_bsd(from) : clone_directory(&c, from, &st, dfd, name);
		else
			ret = clone_file(&c, from < 0 ? opened : from, &st, from >= 0, dfd, name);
		host_close(from);
	}
	if (ret >= 0)
	{
		ret = copy_sidecar(&c, source, dfd, name);
		if (ret < 0)
			remove_entry(&c, dfd, -1, name);
	}
	if (c.attributes != NULL)
		sys_munmap(c.attributes, 2 * ATTRIBUTE_BUFFER);
	return ret < 0 ? ret : 0;
}

static __attribute__((noinline)) long resolve(struct vchroot_expand_args* vc, int dfd, const char* path, uint32_t flags, int follow)
{
	if (path == NULL)
		return -EFAULT;
	if (path[0] == '\0')
		return -ENOENT;
	vc->flags = (follow ? VCHROOT_FOLLOW : 0) | ((flags & XNU_CLONE_NOFOLLOW_ANY) ? VCHROOT_NOFOLLOW_ANY : 0) |
		((flags & XNU_CLONE_RESOLVE_BENEATH) ? VCHROOT_RESOLVE_BENEATH : 0);
	vc->dfd = atfd(dfd);
	vchroot_copy_path(&vc->path, path);
	int ret = vchroot_expand(vc);
	if (ret < 0)
		return errno_vchroot_to_bsd(ret);
	vchroot_rebase_beneath(vc);
	return 0;
}

static __attribute__((noinline)) long clone_to(int source, int opened, int dfd, const char* path, uint32_t flags)
{
	struct vchroot_expand_args vc;
	struct linux_stat st;
	long ret = resolve(&vc, dfd, path, flags, 0);

	if (ret < 0)
		return ret;
	ret = host_stat(vc.dfd, vc.path, &st);
	if (ret >= 0)
	{
		// the source's kind counts before the destination's existence
		ret = host_stat(source, "", &st);
		const unsigned int type = ret < 0 ? 0 : st.st_mode & S_IFMT;
		return type == S_IFREG || type == S_IFDIR || type == S_IFLNK ? -EEXIST : -EINVAL;
	}
	if (ret != -LINUX_ENOENT)
		return errno_linux_to_bsd(ret);
	if (path[__builtin_strlen(path) - 1] == '/')
		return -ENOENT;
	ret = ownership_check_create(vc.dfd, vc.path, 1);
	if (ret < 0)
		return errno_linux_to_bsd(ret);

	const int parent_acl = filesec_parent_has_acl(vc.dfd, vc.path);
	char* name = vc.path;
	for (char* p = vc.path; *p; p++)
	{
		if (*p == '/')
			name = p + 1;
	}
	int parent;
	if (name == vc.path)
		parent = host_open(vc.dfd, ".", LINUX_O_PATH | LINUX_O_DIRECTORY);
	else if (name == vc.path + 1)
		parent = host_open(LINUX_AT_FDCWD, "/", LINUX_O_PATH | LINUX_O_DIRECTORY);
	else
	{
		name[-1] = '\0';
		parent = host_open(vc.dfd, vc.path, LINUX_O_PATH | LINUX_O_DIRECTORY);
	}
	if (parent < 0)
		return errno_linux_to_bsd(parent);
	ret = clone_source(source, opened, parent, name, flags, parent_acl);
	host_close(parent);
	return ret;
}

static __attribute__((noinline)) int open_source(int dfd, const char* path, uint32_t flags)
{
	struct vchroot_expand_args vc;
	long ret = resolve(&vc, dfd, path, flags, !(flags & XNU_CLONE_NOFOLLOW));

	if (ret < 0)
		return ret;
	ret = host_open(vc.dfd, vc.path, LINUX_O_PATH | LINUX_O_NOFOLLOW);
	return ret < 0 ? errno_linux_to_bsd(ret) : ret;
}

long sys_clonefileat(int src_fd, const char* src_path, int dest_fd, const char* dest_path, uint32_t flags)
{
	if (flags & ~CLONE_KNOWN_FLAGS)
		return -EINVAL;
	const int source = open_source(src_fd, src_path, flags);
	if (source < 0)
		return source;
	long ret = clone_to(source, -1, dest_fd, dest_path, flags);
	host_close(source);
	return ret;
}

long sys_fclonefileat(int src_fd, int dest_fd, const char* dest_path, uint32_t flags)
{
	char link[32];

	if (flags & ~CLONE_KNOWN_FLAGS)
		return -EINVAL;
	long mode = LINUX_SYSCALL(__NR_fcntl, src_fd, 3 /* F_GETFL */, 0);
	if (mode < 0)
		return errno_linux_to_bsd(mode);
	if ((mode & 3) == LINUX_O_WRONLY)
		return -EBADF;
	__simple_sprintf(link, "/proc/self/fd/%d", src_fd);
	const int source = host_open(LINUX_AT_FDCWD, link, LINUX_O_PATH);
	if (source < 0)
		return errno_linux_to_bsd(source);
	long ret = clone_to(source, src_fd, dest_fd, dest_path, flags);
	host_close(source);
	return ret;
}
