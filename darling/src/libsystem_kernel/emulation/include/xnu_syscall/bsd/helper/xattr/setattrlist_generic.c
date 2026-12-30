#include <sys/errno.h>
#include <stddef.h>
#include <stdint.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/conversion/common_at.h>
#include <darling/emulation/conversion/time/utimes.h>
#include <darling/emulation/linux_premigration/vchroot_expand.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/bsdflags.h>
#include <darling/emulation/xnu_syscall/bsd/helper/xattr/appledouble.h>
#include <darling/emulation/xnu_syscall/bsd/helper/xattr/filesec_store.h>
#include <darling/emulation/xnu_syscall/bsd/helper/xattr/xattr_store.h>
#include <darling/emulation/xnu_syscall/bsd/impl/xattr/xattr_utils.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/opath_fd.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/ownership.h>
#include <darling/emulation/xnu_syscall/bsd/impl/unistd/fchmod.h>
#include <darling/emulation/xnu_syscall/bsd/impl/unistd/fchownat.h>

extern char *strcpy(char *dest, const char *src);
extern void *memcpy(void *dest, const void *src, __SIZE_TYPE__ n);
extern int do_linux_fchmodat(int fd, const char* path, int mode, int flag);

#define ATTR_BIT_MAP_COUNT 5

#define ATTR_CMN_CRTIME 0x200
#define ATTR_CMN_MODTIME 0x400
#define ATTR_CMN_CHGTIME 0x800
#define ATTR_CMN_ACCTIME 0x1000
#define ATTR_CMN_FNDRINFO 0x4000
#define ATTR_CMN_OWNERID 0x8000
#define ATTR_CMN_GRPID 0x10000
#define ATTR_CMN_ACCESSMASK 0x20000
#define ATTR_CMN_FLAGS 0x40000
#define ATTR_CMN_EXTENDED_SECURITY 0x400000
#define ATTR_CMN_UUID 0x800000
#define ATTR_CMN_GRPUUID 0x1000000
#define ATTR_CMN_DATA_PROTECT_FLAGS 0x40000000

// Only what is applied is accepted, everything else is EINVAL like an attribute that cannot be set: the access mask,
// the modification and access times, the owner and group (applied as chown(2) applies them here), the BSD flags (kept
// as chflags(2) keeps them, see bsdflags.h), the data protection class (accepted
// and not kept: Linux files have no protection class, and nothing is protected by one here), the file's ACL (see
// filesec_store.h), and its owner/group GUIDs as far as there is nothing to set: Linux files have no GUIDs, so
// "no GUID" is already what the file has (see setattrlist_check_security()).
// The creation time is kept in an extended attribute (see bsdflags.h), where stat and getattrlist read it: Linux cannot
// set a file's birth time. Where there is no such attribute (a symbolic link, some file systems) it is accepted and not
// kept, as XNU does on a file system that cannot store one: its vnode_setattr() leaves an attribute the file system does
// not support unset and still succeeds (only the extended security items have a fallback).
// The Finder info (32 bytes) is kept as the com.apple.FinderInfo extended attribute, where getattrlist and getxattr
// read it; all-zero Finder info removes the attribute, as on macOS 26.7.3 (see setattrlist-finder-info.c).
// The other attributes macOS can set (change time, backup time) are not applied.
#define COMMON_SUPPORTED (ATTR_CMN_CRTIME|ATTR_CMN_MODTIME|ATTR_CMN_ACCTIME|ATTR_CMN_FNDRINFO|ATTR_CMN_OWNERID|\
	ATTR_CMN_GRPID|ATTR_CMN_ACCESSMASK|ATTR_CMN_FLAGS|ATTR_CMN_EXTENDED_SECURITY|ATTR_CMN_UUID|ATTR_CMN_GRPUUID|\
	ATTR_CMN_DATA_PROTECT_FLAGS)
#define FINDER_INFO_SIZE 32
#define VOLUME_SUPPORTED 0
#define DIR_SUPPORTED 0
#define FILE_SUPPORTED 0
#define FORK_SUPPORTED 0

#define FSOPT_NOFOLLOW 1

#define LINUX_UTIME_OMIT	((1l << 30) - 2l)

// the values in the caller's buffer, in its own layout
struct timespec
{
	long tv_sec;
	long tv_nsec;
};

// struct kauth_filesec of the ATTR_CMN_EXTENDED_SECURITY value: a magic number, the GUIDs of the owner and the group
// (null: not set), and the ACL: the number of entries (KAUTH_FILESEC_NOACL: none) and flags, then the entries
// of 24 bytes each (a GUID, flags and rights).
#define KAUTH_FILESEC_MAGIC 0x012CC16DU
#define KAUTH_FILESEC_NOACL 0xffffffffU
#define KAUTH_FILESEC_HEADER_SIZE 44
#define KAUTH_ACE_SIZE 24

static int setattrlist_guid_is_null(const unsigned char* guid)
{
	for (int i = 0; i < 16; i++)
		if (guid[i])
			return 0;
	return 1;
}

// Checks an ATTR_CMN_EXTENDED_SECURITY, ATTR_CMN_UUID or ATTR_CMN_GRPUUID value that is still to be set. macOS 26.7.3
// accepts a filesec without an ACL (KAUTH_FILESEC_NOACL or no entries), with entries, and null GUIDs; it refuses with
// EINVAL a wrong magic number, an empty or too short reference, a reference that does not lie in the buffer, and more
// entries than the data holds, and a GUID that is not null with EPERM (not as root). A file here has no
// GUIDs, which is what a null GUID asks for, so that is accepted; GUIDs in a filesec cannot be kept: ENOTSUP.
static int setattrlist_check_security(const char* value, int is_reference, const char* buffer, __SIZE_TYPE__ bufferSize)
{
	if (!is_reference)
		return setattrlist_guid_is_null((const unsigned char*) value) ? 0 : -EPERM;

	int32_t offset;
	uint32_t length;
	memcpy(&offset, value, 4);
	memcpy(&length, value + 4, 4);
	if (length < KAUTH_FILESEC_HEADER_SIZE)
		return -EINVAL;
	// the reference's offset is from the reference itself
	long start = (value - buffer) + (long) offset;
	if (start < 0 || (unsigned long) start > bufferSize || length > bufferSize - (unsigned long) start)
		return -EINVAL;

	const unsigned char* filesec = (const unsigned char*) buffer + start;
	uint32_t magic, entries;
	memcpy(&magic, filesec, 4);
	memcpy(&entries, filesec + 36, 4);
	if (magic != KAUTH_FILESEC_MAGIC)
		return -EINVAL;
	if (entries != KAUTH_FILESEC_NOACL && entries > (length - KAUTH_FILESEC_HEADER_SIZE) / KAUTH_ACE_SIZE)
		return -EINVAL;
	if (!setattrlist_guid_is_null(filesec + 4) || !setattrlist_guid_is_null(filesec + 20))
		return -ENOTSUP;
	return filesec_check(filesec);
}

long
FUNC_NAME(int fd,

#if HAS_PATH
const char* path,
#endif

struct xnu_attrlist* alist, void *attributeBuffer, __SIZE_TYPE__ bufferSize, unsigned long options)
{
	int rv;
	char* next;
	int linux_at_flag = 0;

	if (options & FSOPT_NOFOLLOW)
		linux_at_flag |= LINUX_AT_SYMLINK_NOFOLLOW;

	if (!alist)
		return -EFAULT;

#if HAS_PATH
	if (!path)
		return -EFAULT;

	struct vchroot_expand_args vc;
	vc.flags = (options & FSOPT_NOFOLLOW) ? 0 : VCHROOT_FOLLOW;
	vc.dfd = atfd(fd);

	strcpy(vc.path, path);
	rv = vchroot_expand(&vc);
	
	if (rv < 0)
		return errno_linux_to_bsd(rv);
#endif

	if (alist->bitmapcount < ATTR_BIT_MAP_COUNT)
		return -EINVAL;

	if ((alist->commonattr & COMMON_SUPPORTED) != alist->commonattr)
		return -EINVAL;
	if ((alist->volattr & VOLUME_SUPPORTED) != alist->volattr)
		return -EINVAL;
	if ((alist->dirattr & DIR_SUPPORTED) != alist->dirattr)
		return -EINVAL;
	if ((alist->fileattr & FILE_SUPPORTED) != alist->fileattr)
		return -EINVAL;
	if ((alist->forkattr & FORK_SUPPORTED) != alist->forkattr)
		return -EINVAL;

	next = (char*) attributeBuffer;

	// Look at everything that will not be applied before changing anything. The attributes follow each other in the
	// order of their bits; the ones that are applied come first.
	{
		const char* value = next;
		if (alist->commonattr & ATTR_CMN_CRTIME)
			value += sizeof(struct timespec);
		if (alist->commonattr & ATTR_CMN_MODTIME)
			value += sizeof(struct timespec);
		if (alist->commonattr & ATTR_CMN_ACCTIME)
			value += sizeof(struct timespec);
		if (alist->commonattr & ATTR_CMN_FNDRINFO)
			value += FINDER_INFO_SIZE;
		if (alist->commonattr & ATTR_CMN_OWNERID)
			value += 4;
		if (alist->commonattr & ATTR_CMN_GRPID)
			value += 4;
		if (alist->commonattr & ATTR_CMN_ACCESSMASK)
			value += 4;
		if (alist->commonattr & ATTR_CMN_FLAGS)
			value += 4;
		__SIZE_TYPE__ size = bufferSize;
		if (alist->commonattr && !attributeBuffer)
			return -EFAULT;
		if ((__SIZE_TYPE__)(value - next) > size)
			return -EINVAL;
		if (alist->commonattr & ATTR_CMN_EXTENDED_SECURITY)
		{
			if ((__SIZE_TYPE__)(value - next) + 8 > size)
				return -EINVAL;
			rv = setattrlist_check_security(value, 1, next, size);
			if (rv < 0)
				return rv;
			value += 8;
		}
		if (alist->commonattr & ATTR_CMN_UUID)
		{
			if ((__SIZE_TYPE__)(value - next) + 16 > size)
				return -EINVAL;
			rv = setattrlist_check_security(value, 0, next, size);
			if (rv < 0)
				return rv;
			value += 16;
		}
		if (alist->commonattr & ATTR_CMN_GRPUUID)
		{
			if ((__SIZE_TYPE__)(value - next) + 16 > size)
				return -EINVAL;
			rv = setattrlist_check_security(value, 0, next, size);
			if (rv < 0)
				return rv;
			value += 16;
		}
		if ((alist->commonattr & ATTR_CMN_DATA_PROTECT_FLAGS) && (__SIZE_TYPE__)(value - next) + 4 > size)
			return -EINVAL;
	}

	// vnode_authorize() for setattrlist(): an immutable file refuses metadata changes; changing only
	// ATTR_CMN_FLAGS is allowed (chflags0() passes KAUTH_VNODE_NOIMMUTABLE for it).
	if (alist->commonattr & (COMMON_SUPPORTED & ~ATTR_CMN_FLAGS))
	{
#if HAS_PATH
		rv = ownership_check_flags(-1, LINUX_AT_FDCWD, vc.path, (options & FSOPT_NOFOLLOW) != 0, 0);
#else
		rv = ownership_check_flags(fd, -1, NULL, 0, 0);
#endif
		if (rv < 0)
			return errno_linux_to_bsd(rv);
	}

	if (alist->commonattr & ATTR_CMN_CRTIME)
	{
		struct timespec* ts = (struct timespec*) next;
		const struct darling_birthtime birth = { ts->tv_sec, ts->tv_nsec };
		struct linux_stat st;
		if (ts->tv_nsec < 0 || ts->tv_nsec >= 1000000000)
			return -EINVAL;
#if HAS_PATH
		const char* target = vc.path;
	#ifdef __NR_newfstatat
		rv = LINUX_SYSCALL(__NR_newfstatat, LINUX_AT_FDCWD, target, &st, linux_at_flag);
	#else
		rv = LINUX_SYSCALL(__NR_fstatat64, LINUX_AT_FDCWD, target, &st, linux_at_flag);
	#endif
#else
		char birth_path[32];
		const char* target = darling_bsdflags_fd_path(fd, birth_path);
	#ifdef __NR_fstat64
		rv = LINUX_SYSCALL(__NR_fstat64, fd, &st);
	#else
		rv = LINUX_SYSCALL(__NR_fstat, fd, &st);
	#endif
#endif
		if (rv >= 0 && darling_bsdflags_applies(st.st_mode))
			rv = darling_file_attributes_set(target, NULL, &birth);
		if (rv < 0 && rv != -95 /* EOPNOTSUPP: not kept, see COMMON_SUPPORTED */)
			return errno_linux_to_bsd(rv);
		next += sizeof(struct timespec);
	}
#if HAS_PATH
	rv = ownership_check_owner(-1, LINUX_AT_FDCWD, vc.path, (options & FSOPT_NOFOLLOW) != 0);
#else
	rv = ownership_check_owner(fd, -1, NULL, 0);
#endif
	if (rv < 0)
		return errno_linux_to_bsd(rv);
    if (alist->commonattr & ATTR_CMN_MODTIME)
	{
		struct timespec* ts = (struct timespec*) next;
		struct linux_utimensat_timespec times[2] = {
			{ 0, LINUX_UTIME_OMIT },
			{ ts->tv_sec, ts->tv_nsec }
		};
#if HAS_PATH
		rv = LINUX_SYSCALL(__NR_utimensat, LINUX_AT_FDCWD, vc.path, times, linux_at_flag);
#else
		rv = darling_fd_set_times(fd, times);
#endif
		if (rv < 0)
			return errno_linux_to_bsd(rv);
		next += sizeof(struct timespec);
	}
	if (alist->commonattr & ATTR_CMN_CHGTIME)
	{
		struct timespec* ts = (struct timespec*) next;
		next += sizeof(struct timespec);
	}
	if (alist->commonattr & ATTR_CMN_ACCTIME)
	{
		struct timespec* ts = (struct timespec*) next;
		struct linux_utimensat_timespec times[2] = {
			{ ts->tv_sec, ts->tv_nsec },
			{ 0, LINUX_UTIME_OMIT }
		};
#if HAS_PATH
		rv = LINUX_SYSCALL(__NR_utimensat, LINUX_AT_FDCWD, vc.path, times, linux_at_flag);
#else
		rv = darling_fd_set_times(fd, times);
#endif
		if (rv < 0)
			return errno_linux_to_bsd(rv);
		next += sizeof(struct timespec);
	}
	if (alist->commonattr & ATTR_CMN_FNDRINFO)
	{
		struct xattr_target target;
#if HAS_PATH
		target.fd = -1;
		target.dfd = LINUX_AT_FDCWD;
		target.path = vc.path;
		target.nofollow = (options & FSOPT_NOFOLLOW) != 0;
#else
		target.fd = fd;
		target.dfd = LINUX_AT_FDCWD;
		target.path = 0;
		target.nofollow = 0;
#endif
		int xattr_options = target.nofollow ? DARWIN_XATTR_NOFOLLOW : 0;
		int empty = 1;
		for (int i = 0; i < FINDER_INFO_SIZE; i++)
			if (next[i])
				empty = 0;
		if (empty)
		{
			rv = xattr_store_remove(&target, APPLEDOUBLE_FINDERINFO_NAME, xattr_options);
			if (rv == -ENOATTR)
				rv = 0;
		}
		else
			rv = xattr_store_set(&target, APPLEDOUBLE_FINDERINFO_NAME, next, FINDER_INFO_SIZE, 0, xattr_options);
		if (rv < 0)
			return rv;
		next += FINDER_INFO_SIZE;
	}
	if (alist->commonattr & ATTR_CMN_OWNERID)
	{
		unsigned int owner;
		memcpy(&owner, next, 4);
#if HAS_PATH
		rv = sys_chown_expanded(-1, LINUX_AT_FDCWD, vc.path, owner, -1, linux_at_flag);
#else
		rv = sys_chown_expanded(fd, -1, NULL, owner, -1, 0);
#endif
		if (rv < 0)
			return rv;
		next += 4;
	}
	if (alist->commonattr & ATTR_CMN_GRPID)
	{
		unsigned int group;
		memcpy(&group, next, 4);
#if HAS_PATH
		rv = sys_chown_expanded(-1, LINUX_AT_FDCWD, vc.path, -1, group, linux_at_flag);
#else
		rv = sys_chown_expanded(fd, -1, NULL, -1, group, 0);
#endif
		if (rv < 0)
			return rv;
		next += 4;
	}
    if (alist->commonattr & ATTR_CMN_ACCESSMASK)
	{
		int perms = *((int*) next);
#if HAS_PATH
		rv = do_linux_fchmodat(LINUX_AT_FDCWD, vc.path, perms, linux_at_flag);
		if (rv < 0)
			return errno_linux_to_bsd(rv);
#else
		rv = sys_fchmod(fd, perms);
		if (rv < 0)
			return rv;
#endif
		next += 4;
	}
	if (alist->commonattr & ATTR_CMN_FLAGS)
	{
		uint32_t flags;
		memcpy(&flags, next, 4);
#if HAS_PATH
		// a link itself has no flags, and none is what it can be set to
		if ((options & FSOPT_NOFOLLOW) && darling_bsdflags_is_link(vc.path))
			rv = flags ? -LINUX_EOPNOTSUPP : 0;
		else
			rv = darling_bsdflags_set(vc.path, flags);
#else
		char fdpath[32];
		rv = darling_bsdflags_set(darling_bsdflags_fd_path(fd, fdpath), flags);
#endif
		if (rv < 0)
			return errno_linux_to_bsd(rv);
		next += 4;
	}

	if (alist->commonattr & ATTR_CMN_EXTENDED_SECURITY)
	{
		int32_t offset;
		memcpy(&offset, next, 4);
#if HAS_PATH
		const struct xattr_target target = { .fd = -1, .dfd = LINUX_AT_FDCWD, .path = vc.path,
			.nofollow = (options & FSOPT_NOFOLLOW) != 0 };
#else
		const struct xattr_target target = { .fd = fd, .dfd = LINUX_AT_FDCWD, .path = 0, .nofollow = 0 };
#endif
		rv = filesec_store_set(&target, next + offset);
		if (rv < 0)
			return rv;
		next += 8;
	}

	return 0;
}
