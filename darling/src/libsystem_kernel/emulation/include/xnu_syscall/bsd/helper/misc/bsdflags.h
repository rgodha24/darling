#ifndef DARLING_BSDFLAGS_H
#define DARLING_BSDFLAGS_H
// BSD file flags (chflags(2): UF_NODUMP, UF_HIDDEN, UF_TRACKED, ...) kept in the Linux extended attribute
// "user.darling.bsdflags" (a native-endian u32; absent = 0), and reported as st_flags by stat and ATTR_CMN_FLAGS by
// getattrlist. Linux has no such flags (its FS_IOC_SETFLAGS ones are different and mostly need root), so chflags
// used to fail with ENOTSUP. Nothing acts on a flag (UF_IMMUTABLE does not stop writes): they are bookkeeping, as on
// a file system that stores but does not enforce them. Only regular files and directories can carry a user xattr on
// Linux; a symlink, or a file system without user xattrs, reports 0 and refuses a change.
// The attribute is hidden from listxattr (xattr_utils.h).
//
// The creation time that setattrlist(2) sets (ATTR_CMN_CRTIME) is kept there, too, because Linux cannot change the birth
// time of a file: the value is then a struct darling_file_attributes, not only its flags. The owner, group and permissions
// of a file that belongs to another guest user (helper/misc/ownership.h) follow them. One attribute for all keeps stat at
// one more system call.
#include <stdint.h>
#include <darling/emulation/common/simple.h>
#include <darling/emulation/conversion/fcntl/open.h>
#include <darling/emulation/conversion/stat/common.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/xnu_syscall/bsd/impl/unistd/close.h>
#include <darling/emulation/xnu_syscall/bsd/impl/unistd/getuid.h>

#include <darling/emulation/xnu_syscall/bsd/helper/stat/birthtime.h>

#define DARLING_BSDFLAGS_XATTR "user.darling.bsdflags"

// UF_ and SF_ immutable and append flags of xnu's bsd/sys/stat.h
#define DARLING_BSDFLAGS_IMMUTABLE 0x00020002u
#define DARLING_BSDFLAGS_APPEND 0x00040004u

struct darling_file_attributes
{
	uint32_t flags;
	uint32_t birth_nanoseconds;
	int64_t birth_seconds;
	uint32_t uid, gid, mode;
	uint32_t known; // DARLING_ATTRIBUTES_*; a value without the last four fields has a creation time and no owner
};
#define DARLING_ATTRIBUTES_BIRTH 1
#define DARLING_ATTRIBUTES_OWNER 2
#define DARLING_ATTRIBUTES_SIZE_BIRTH __builtin_offsetof(struct darling_file_attributes, uid)

// helper/misc/ownership.c: the attribute of a file the host does not let its owner read, and writing one with an owner
long darling_file_attributes_unreadable(const char* lpath, int nofollow, struct darling_file_attributes* attributes);
long darling_file_attributes_store_owned(const char* lpath, const struct darling_file_attributes* attributes);

// a stored value of `size` bytes (or an error); returns 1 if it has a creation time
static inline int darling_file_attributes_check(struct darling_file_attributes* attributes, long size)
{
	if (size == sizeof(*attributes))
		return attributes->known & DARLING_ATTRIBUTES_BIRTH;
	attributes->known = size == DARLING_ATTRIBUTES_SIZE_BIRTH ? DARLING_ATTRIBUTES_BIRTH : 0;
	if (size != sizeof(attributes->flags) && !attributes->known)
		attributes->flags = 0;
	return attributes->known;
}

// Linux path of fd (works for O_PATH descriptors too), in buf (>= 32 bytes)
static inline const char* darling_bsdflags_fd_path(int fd, char* buf)
{
	__simple_sprintf(buf, "/proc/self/fd/%d", fd);
	return buf;
}

// These return 1 if the file has a creation time that was set.
static inline int darling_file_attributes_get(const char* lpath, int nofollow, struct darling_file_attributes* attributes)
{
	long r = LINUX_SYSCALL(nofollow ? __NR_lgetxattr : __NR_getxattr, lpath, DARLING_BSDFLAGS_XATTR, attributes,
		sizeof(*attributes));
	if (r == -13 /* EACCES */)
		r = darling_file_attributes_unreadable(lpath, nofollow, attributes);
	return darling_file_attributes_check(attributes, r);
}

// path relative to dfd (Linux AT_FDCWD = -100 or a descriptor), as fstatat takes it
static inline int darling_file_attributes_get_at(int dfd, const char* path, int nofollow, struct darling_file_attributes* attributes)
{
	if (path[0] == '/' || dfd == -100)
		return darling_file_attributes_get(path, nofollow, attributes);
	char buf[1100];
	__simple_snprintf(buf, sizeof(buf), "/proc/self/fd/%d/%s", dfd, path);
	return darling_file_attributes_get(buf, nofollow, attributes);
}

// fgetxattr does no path walk, which keeps fstat cheap; an O_PATH descriptor refuses it (EBADF) and is read through
// its /proc/self/fd path instead
static inline int darling_file_attributes_get_fd(int fd, struct darling_file_attributes* attributes)
{
	long r = LINUX_SYSCALL(__NR_fgetxattr, fd, DARLING_BSDFLAGS_XATTR, attributes, sizeof(*attributes));
	if (r == -9 /* EBADF */ || r == -13 /* EACCES */)
	{
		char buf[32];
		return darling_file_attributes_get(darling_bsdflags_fd_path(fd, buf), 0, attributes);
	}
	return darling_file_attributes_check(attributes, r);
}

static inline uint32_t darling_bsdflags_get(const char* lpath, int nofollow)
{
	struct darling_file_attributes attributes;
	darling_file_attributes_get(lpath, nofollow, &attributes);
	return attributes.flags;
}

// only regular files and directories can carry a user xattr on Linux; asking for any other type is a wasted syscall
static inline int darling_bsdflags_applies(unsigned int linux_mode)
{
	unsigned int fmt = linux_mode & 0170000;
	return fmt == 0100000 || fmt == 0040000;
}

// whether the last component of the path is a symbolic link
static inline int darling_bsdflags_is_link(const char* lpath)
{
	struct linux_stat st;
#ifdef __NR_newfstatat
	long r = LINUX_SYSCALL(__NR_newfstatat, -100, lpath, &st, 0x100 /* AT_SYMLINK_NOFOLLOW */);
#else
	long r = LINUX_SYSCALL(__NR_fstatat64, -100, lpath, &st, 0x100 /* AT_SYMLINK_NOFOLLOW */);
#endif
	return r >= 0 && (st.st_mode & 0170000) == 0120000;
}

// Writes the attribute, or removes it when there is nothing in it.
static inline long darling_file_attributes_store(const char* lpath, const struct darling_file_attributes* attributes)
{
	if (attributes->flags == 0 && !attributes->known)
	{
		long r = LINUX_SYSCALL(__NR_removexattr, lpath, DARLING_BSDFLAGS_XATTR);
		// nothing to clear when there is no attribute (ENODATA) or the file system has no user xattrs (ENOTSUP)
		return (r == 0 || r == -61 /* ENODATA */ || r == -95 /* EOPNOTSUPP */) ? 0 : r;
	}
	return LINUX_SYSCALL(__NR_setxattr, lpath, DARLING_BSDFLAGS_XATTR, attributes,
		attributes->known & DARLING_ATTRIBUTES_OWNER ? sizeof(*attributes) :
		attributes->known ? DARLING_ATTRIBUTES_SIZE_BIRTH : sizeof(attributes->flags), 0);
}

// Changes the flags or the creation time, whichever is not NULL, and keeps the rest.
static inline long darling_file_attributes_write(const char* lpath, const uint32_t* flags, const struct darling_birthtime* birth)
{
	struct darling_file_attributes attributes;
	darling_file_attributes_get(lpath, 0, &attributes);
	if (attributes.known & DARLING_ATTRIBUTES_OWNER)
	{
		int32_t uid;
		__getuidgid(&uid, NULL);
		if (uid != 0 && (uint32_t) uid != attributes.uid)
			return -1; // EPERM
	}
	if (flags)
		attributes.flags = *flags;
	if (birth)
	{
		attributes.birth_seconds = birth->seconds;
		attributes.birth_nanoseconds = birth->nanoseconds;
		attributes.known |= DARLING_ATTRIBUTES_BIRTH;
	}
	return attributes.known & DARLING_ATTRIBUTES_OWNER ? darling_file_attributes_store_owned(lpath, &attributes) :
		darling_file_attributes_store(lpath, &attributes);
}

// returns 0 or a negative Linux errno
static inline long darling_file_attributes_set(const char* lpath, const uint32_t* flags, const struct darling_birthtime* birth)
{
	long r = darling_file_attributes_write(lpath, flags, birth);
	if (r != -13 /* EACCES */)
		return r;
	// Linux wants write permission for a user xattr, chflags(2) and setattrlist(2) only ownership, so add it for the call. Go through one
	// descriptor, so that a rename cannot redirect a chmod; chmod by a non-member of its group drops a setgid bit
	int fd = LINUX_SYSCALL(__NR_openat, -100 /* AT_FDCWD */, lpath, 010000000 /* O_PATH */ | LINUX_O_CLOEXEC, 0);
	if (fd < 0)
		return r;
	char buf[32];
	const char* path = darling_bsdflags_fd_path(fd, buf);
	struct linux_stat st;
#ifdef __NR_geteuid32
	const int nr_geteuid = __NR_geteuid32; // the plain i386 one has 16-bit ids
#else
	const int nr_geteuid = __NR_geteuid;
#endif
#ifdef __NR_newfstatat
	if (LINUX_SYSCALL(__NR_newfstatat, -100, path, &st, 0) >= 0)
#else
	if (LINUX_SYSCALL(__NR_fstatat64, -100, path, &st, 0) >= 0)
#endif
	{
		if (flags && *flags == 0 && (uint32_t) st.st_uid == (uint32_t) LINUX_SYSCALL(nr_geteuid)
				&& LINUX_SYSCALL(__NR_getxattr, path, DARLING_BSDFLAGS_XATTR, NULL, 0) == -61 /* ENODATA */)
			r = 0;
		else if (darling_bsdflags_applies(st.st_mode) && !(st.st_mode & 02200 /* S_ISGID | S_IWUSR */)
				&& LINUX_SYSCALL(__NR_fchmodat, -100, path, (st.st_mode & 07777) | 0200) >= 0)
		{
			r = darling_file_attributes_write(path, flags, birth);
			LINUX_SYSCALL(__NR_fchmodat, -100, path, st.st_mode & 07777);
		}
	}
	close_internal(fd);
	return r;
}

static inline long darling_bsdflags_set(const char* lpath, uint32_t v)
{
	return darling_file_attributes_set(lpath, &v, NULL);
}

#endif
