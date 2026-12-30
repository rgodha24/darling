#include <darling/emulation/xnu_syscall/bsd/helper/misc/ownership.h>
#include <darling/emulation/xnu_syscall/bsd/helper/xattr/xattr_store.h>

#include <stdint.h>
#include <sys/stat.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/common/simple.h>
#include <darling/emulation/conversion/duct_errno.h>
#include <darling/emulation/conversion/common_at.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/bsdflags.h>
#include <darling/emulation/xnu_syscall/bsd/impl/unistd/getuid.h>
#include <darling/emulation/conversion/stat/common.h>

#define HOST_CWD (-100)
#define HOST_PATH 010000000
#define HOST_NOFOLLOW 0x100
#define HOST_PATH_MAX 4200

#ifdef __NR_newfstatat
#	define HOST_STATAT __NR_newfstatat
#else
#	define HOST_STATAT __NR_fstatat64
#endif
#ifdef __NR_geteuid32
#	define HOST_GETEUID __NR_geteuid32
#	define HOST_GETEGID __NR_getegid32
#else
#	define HOST_GETEUID __NR_geteuid
#	define HOST_GETEGID __NR_getegid
#endif

// The groups the container's user is in by default: everyone, staff, localaccounts, admin and the ones of an administrator
static const unsigned int user_groups[] = { 12, 20, 61, 80, 98, 100 };

struct identity
{
	unsigned int uid, gid;           // the caller
	unsigned int user, group;        // the user of the container, for the guest
	unsigned int host_uid, host_gid; // and for the host
};

static void identify(struct identity* who)
{
	static unsigned int ids[4];
	static int ready;
	int32_t uid, gid;

	if (!__atomic_load_n(&ready, __ATOMIC_ACQUIRE))
	{
		ids[0] = LINUX_SYSCALL(HOST_GETEUID);
		ids[1] = LINUX_SYSCALL(HOST_GETEGID);
		ids[2] = stat_uid_linux_to_bsd(ids[0]);
		ids[3] = stat_gid_linux_to_bsd(ids[1]);
		__atomic_store_n(&ready, 1, __ATOMIC_RELEASE);
	}
	__getuidgid(&uid, &gid);
	*who = (struct identity) { uid, gid, ids[2], ids[3], ids[0], ids[1] };
}

static int is_user_group_id(unsigned int gid, unsigned int group)
{
	if (gid == group)
		return 1;
	for (unsigned int i = 0; i < sizeof(user_groups) / sizeof(user_groups[0]); i++)
	{
		if (user_groups[i] == gid)
			return 1;
	}
	return 0;
}

static int is_user_group(const struct identity* who, unsigned int gid)
{
	return is_user_group_id(gid, who->group);
}

// the permissions of the host for a file with this owner, group and mode
static unsigned int host_mode(const struct identity* who, unsigned int uid, unsigned int gid, unsigned int mode, int directory)
{
	if (uid == who->user)
		return mode & 07777;
	const unsigned int right = is_user_group(who, gid) ? mode >> 3 : mode;
	if (directory)
		return (mode & 07077) | 0500 | (right & 2) << 6;
	return (mode & 07077) | (right & 6) << 6 | (mode & 0111 ? 0500 : 0);
}

static const char* absolute(char buffer[HOST_PATH_MAX], int fd, int dfd, const char* path)
{
	if (fd >= 0)
		__simple_sprintf(buffer, "/proc/self/fd/%d", fd);
	else if (path[0] == '/' || dfd == HOST_CWD)
		return path;
	else
		__simple_snprintf(buffer, HOST_PATH_MAX, "/proc/self/fd/%d/%s", dfd, path);
	return buffer;
}

static long host_stat(const char* path, int nofollow, struct linux_stat* st)
{
	return LINUX_SYSCALL(HOST_STATAT, HOST_CWD, path, st, nofollow ? HOST_NOFOLLOW : 0);
}

// the record of a file; 0 if there is none
static int get_record(const char* path, int nofollow, struct darling_file_attributes* record)
{
	darling_file_attributes_get(path, nofollow, record);
	return (record->known & DARLING_ATTRIBUTES_OWNER) != 0;
}

// the bsdflags xattr name as the guest sees it; xattr_store adds the host "user." namespace and uses the
// AppleDouble sidecar on a link
static const char record_xattr_name[] = "darling.bsdflags";

static int symlink_record_get(const char* path, struct darling_file_attributes* record)
{
	struct xattr_target target = { .fd = -1, .dfd = LINUX_AT_FDCWD, .path = path, .nofollow = 1 };
	long r = xattr_store_get(&target, record_xattr_name, record, sizeof(*record), 0, 0);

	if (r < 0)
	{
		record->flags = 0;
		record->known = 0;
		return 0;
	}
	return darling_file_attributes_check(record, r);
}

static long symlink_record_set(const char* path, const struct darling_file_attributes* record)
{
	struct xattr_target target = { .fd = -1, .dfd = LINUX_AT_FDCWD, .path = path, .nofollow = 1 };
	long r = xattr_store_set(&target, record_xattr_name, record, sizeof(*record), 0, 0);

	if (r >= 0)
		return 0;
	if (r == -EPERM)
		return -LINUX_EPERM;
	if (r == -EACCES)
		return -LINUX_EACCES;
	if (r == -ENOSPC)
		return -LINUX_ENOSPC;
	if (r == -EOPNOTSUPP)
		return -LINUX_EOPNOTSUPP;
	return -LINUX_EIO;
}

int ownership_attributes_get_at(int dfd, const char* path, int nofollow, unsigned int linux_mode,
	struct darling_file_attributes* attributes)
{
	if (nofollow && (linux_mode & 0170000) == 0120000)
	{
		char buffer[HOST_PATH_MAX];
		return symlink_record_get(absolute(buffer, -1, dfd, path), attributes);
	}
	return darling_file_attributes_get_at(dfd, path, nofollow, attributes);
}

int ownership_is_foreign(void)
{
	struct identity who;
	identify(&who);
	return who.uid != who.user;
}

// Linux wants read permission for the value of a user attribute, but not for the list of names. So a file that is
// unreadable to the user of the container has its record in the name of a second attribute, too.
#define RECORD_NAME DARLING_BSDFLAGS_XATTR "="
#define RECORD_NAME_LENGTH (sizeof(RECORD_NAME) - 1)
#define NAMES_MAX 2048

// the name with a record in a list of `length` bytes
static const char* record_name(const char* names, long length)
{
	for (const char* name = names; name < names + length; name += __simple_strlen(name) + 1)
	{
		if (__builtin_strncmp(name, RECORD_NAME, RECORD_NAME_LENGTH) == 0 &&
				__simple_strlen(name) == (int) (RECORD_NAME_LENGTH + 2 * sizeof(struct darling_file_attributes)))
			return name;
	}
	return NULL;
}

long __attribute__((noinline)) darling_file_attributes_unreadable(const char* path, int nofollow, struct darling_file_attributes* record)
{
	char names[NAMES_MAX];
	unsigned char* bytes = (unsigned char*) record;
	const long length = LINUX_SYSCALL(nofollow ? __NR_llistxattr : __NR_listxattr, path, names, sizeof(names));
	const char* name = length > 0 ? record_name(names, length) : NULL;

	if (name == NULL)
		return -LINUX_EACCES;
	name += RECORD_NAME_LENGTH;
	for (unsigned int i = 0; i < 2 * sizeof(*record); i++)
	{
		const unsigned int digit = name[i] <= '9' ? name[i] - '0' : name[i] - 'a' + 10;
		bytes[i / 2] = i % 2 ? bytes[i / 2] | digit : digit << 4;
	}
	return sizeof(*record);
}

static __attribute__((noinline)) void remove_record_name(const char* path)
{
	char names[NAMES_MAX];
	const char* name;
	long length;

	while ((length = LINUX_SYSCALL(__NR_listxattr, path, names, sizeof(names))) > 0 && (name = record_name(names, length)) != NULL)
	{
		if (LINUX_SYSCALL(__NR_removexattr, path, name) < 0)
			break;
	}
}

static long set_record_name(const char* path, const struct darling_file_attributes* record)
{
	char name[RECORD_NAME_LENGTH + 2 * sizeof(*record) + 1] = RECORD_NAME;
	const unsigned char* bytes = (const unsigned char*) record;

	for (unsigned int i = 0; i < 2 * sizeof(*record); i++)
		name[RECORD_NAME_LENGTH + i] = "0123456789abcdef"[i % 2 ? bytes[i / 2] & 15 : bytes[i / 2] >> 4];
	name[sizeof(name) - 1] = '\0';
	return LINUX_SYSCALL(__NR_setxattr, path, name, "", 0, 0);
}

// Writes the attribute with the record and gives the file the permissions that go with it. A file that has no owner in
// `record` gets `mode`.
static long store_record(const struct identity* who, const char* path, const struct linux_stat* st,
	const struct darling_file_attributes* record, unsigned int mode)
{
	const int directory = (st->st_mode & S_IFMT) == S_IFDIR;
	const unsigned int before = st->st_mode & 07777;
	const unsigned int after = record->known & DARLING_ATTRIBUTES_OWNER ?
		host_mode(who, record->uid, record->gid, record->mode, directory) : mode & 07777;
	const unsigned int writable = before | (directory ? 0700 : 0600);
	long ret = 0;

	// the host wants write permission for an attribute
	if (writable != before)
		ret = LINUX_SYSCALL(__NR_fchmodat, HOST_CWD, path, writable);
	if (ret < 0)
		return ret;
	if (!(before & 0400))
		remove_record_name(path);
	ret = darling_file_attributes_store(path, record);
	if (ret >= 0 && !(after & 0400) && (record->known & DARLING_ATTRIBUTES_OWNER))
		ret = set_record_name(path, record);
	if (ret < 0)
	{
		if (writable != before)
			LINUX_SYSCALL(__NR_fchmodat, HOST_CWD, path, before);
		return ret;
	}
	return after == writable ? 0 : LINUX_SYSCALL(__NR_fchmodat, HOST_CWD, path, after);
}

long darling_file_attributes_store_owned(const char* path, const struct darling_file_attributes* record)
{
	struct identity who;
	struct linux_stat st;
	long ret = host_stat(path, 0, &st);

	if (ret < 0)
		return ret;
	identify(&who);
	return store_record(&who, path, &st, record, 0);
}

static long set_record(const struct identity* who, const char* path, const struct linux_stat* st, unsigned int uid,
	unsigned int gid, unsigned int mode)
{
	struct darling_file_attributes record;

	get_record(path, 0, &record);
	record.uid = uid;
	record.gid = gid;
	record.mode = mode & 07777;
	record.known |= DARLING_ATTRIBUTES_OWNER;
	return store_record(who, path, st, &record, mode);
}

long ownership_set(int fd, int dfd, const char* path, unsigned int uid, unsigned int gid, unsigned int mode)
{
	char buffer[HOST_PATH_MAX];
	struct identity who;
	struct linux_stat st;

	path = absolute(buffer, fd, dfd, path);
	long ret = host_stat(path, 0, &st);
	if (ret < 0)
		return ret;
	identify(&who);
	return set_record(&who, path, &st, uid, gid, mode);
}

// the path of the directory a path is in
static const char* parent_of(char buffer[HOST_PATH_MAX], int dfd, const char* path)
{
	const char* at = absolute(buffer, -1, dfd, path);
	unsigned int length = 0, end = 0;

	for (; at[length] != '\0' && length < HOST_PATH_MAX - 1; length++)
	{
		if (at != buffer)
			buffer[length] = at[length];
		if (at[length] == '/' && at[length + 1] != '\0' && at[length + 1] != '/')
			end = length;
	}
	buffer[length] = '\0';
	if (end == 0)
	{
		buffer[1] = '\0';
		if (at[0] != '/')
			buffer[0] = '.';
	}
	else
		buffer[end] = '\0';
	return buffer;
}

static long check_flags(const char* path, int nofollow, int append_ok, struct darling_file_attributes* attributes)
{
	struct darling_file_attributes local;

	if (!attributes)
		attributes = &local;
	darling_file_attributes_get(path, nofollow, attributes);
	if (attributes->flags & DARLING_BSDFLAGS_IMMUTABLE)
		return -LINUX_EPERM;
	if (!append_ok && (attributes->flags & DARLING_BSDFLAGS_APPEND))
		return -LINUX_EPERM;
	return 0;
}

// vnode_authorize_checkimmutable() in bsd/vfs/vfs_subr.c, for operations that do not pass an authorization list.
long ownership_check_flags(int fd, int dfd, const char* path, int nofollow, int append_ok)
{
	char buffer[HOST_PATH_MAX];

	path = absolute(buffer, fd, dfd, path);
	// /proc/self/fd/<fd> is a link to the file itself
	return check_flags(path, fd >= 0 ? 0 : nofollow, append_ok, NULL);
}

// The directory holding path: its bsd flags and, if its owner is recorded, its write bit. The host
// mode of the prefix root stays writable for the server's control files and bind directories, so
// the recorded permissions have to refuse the write here; the other recorded directories repeat
// what their host mode says.
static long check_parent_directory(int dfd, const char* path, int append_ok, int require_dir)
{
	char buffer[HOST_PATH_MAX];
	struct darling_file_attributes attributes;
	const char* parent = parent_of(buffer, dfd, path);
	int32_t uid, gid;
	unsigned int right;

	if (require_dir)
	{
		struct linux_stat st;
		long r = host_stat(parent, 0, &st);
		if (r < 0)
			return r;
		if ((st.st_mode & 0170000) != 0040000)
			return -LINUX_ENOTDIR;
	}
	long ret = check_flags(parent, 0, append_ok, &attributes);
	if (ret < 0 || !(attributes.known & DARLING_ATTRIBUTES_OWNER))
		return ret;
	__getuidgid(&uid, &gid);
	if (uid == 0)
		return 0;
	if ((uint32_t) uid == attributes.uid)
		right = attributes.mode >> 6;
	else if (is_user_group_id(attributes.gid, gid))
		right = attributes.mode >> 3;
	else
		right = attributes.mode;
	return (right & 2) ? 0 : -LINUX_EACCES;
}

long ownership_check_create(int dfd, const char* path, int nofollow)
{
	char buffer[HOST_PATH_MAX];
	struct linux_stat st;
	const char* target = absolute(buffer, -1, dfd, path);
	long r = host_stat(target, nofollow, &st);

	if (r == 0)
		return -LINUX_EEXIST;
	if (r != -LINUX_ENOENT)
		return r;
	return check_parent_directory(dfd, path, 1, 1);
}

long ownership_check_delete(int dfd, const char* path)
{
	char buffer[HOST_PATH_MAX];
	struct linux_stat st;
	const char* target = absolute(buffer, -1, dfd, path);
	long r = host_stat(target, 1, &st);

	if (r < 0)
		return r;
	r = check_flags(target, 1, 0, NULL);
	if (r < 0)
		return r;
	return check_parent_directory(dfd, path, 0, 0);
}

long ownership_check_rename(int dfd1, const char* path1, int dfd2, const char* path2)
{
	char buffer1[HOST_PATH_MAX], buffer2[HOST_PATH_MAX];
	struct linux_stat st;
	const char* source = absolute(buffer1, -1, dfd1, path1);
	const char* target = absolute(buffer2, -1, dfd2, path2);

	// rename1() looks both names up before it authorizes anything: a missing source, target folder or
	// intermediate non-directory is ENOENT/ENOTDIR first.
	long r = host_stat(source, 1, &st);
	if (r < 0)
		return r;
	r = host_stat(target, 1, &st);
	int exists = r == 0;
	if (r < 0 && r != -LINUX_ENOENT)
		return r;
	if (!exists)
	{
		char pbuf[HOST_PATH_MAX];
		const char* parent2 = parent_of(pbuf, dfd2, path2);
		r = host_stat(parent2, 0, &st);
		if (r < 0)
			return r;
		if ((st.st_mode & 0170000) != 0040000)
			return -LINUX_ENOTDIR;
	}
	r = check_flags(source, 1, 0, NULL);
	if (r < 0)
		return r;
	r = check_parent_directory(dfd1, path1, 0, 0);
	if (r < 0)
		return r;
	if (exists)
	{
		r = check_flags(target, 1, 0, NULL);
		if (r < 0)
			return r;
	}
	return check_parent_directory(dfd2, path2, exists ? 0 : 1, 0);
}

static __attribute__((noinline)) unsigned int parent_group(const struct identity* who, int dfd, const char* path)
{
	char buffer[HOST_PATH_MAX];
	struct darling_file_attributes record;
	struct linux_stat st;

	path = parent_of(buffer, dfd, path);
	if (get_record(path, 0, &record))
		return record.gid;
	if (host_stat(path, 0, &st) < 0)
		return who->gid;
	return st.st_gid == who->host_gid ? who->group : stat_gid_linux_to_bsd(st.st_gid);
}

long ownership_created(int fd, int dfd, const char* path)
{
	char buffer[HOST_PATH_MAX];
	struct identity who;
	struct linux_stat st;

	identify(&who);
	if (who.uid == who.user)
		return 0;
	const char* file = absolute(buffer, fd, dfd, path);
	long ret = host_stat(file, 1 & (fd < 0), &st);
	if (ret < 0)
		return ret;
	if (st.st_uid != who.host_uid)
		return 0;
	if ((st.st_mode & S_IFMT) == S_IFLNK)
	{
		if (fd >= 0)
			return 0;
		struct darling_file_attributes record;
		symlink_record_get(file, &record);
		record.uid = who.uid;
		record.gid = parent_group(&who, dfd, path);
		record.mode = st.st_mode & 07777;
		record.known |= DARLING_ATTRIBUTES_OWNER;
		ret = symlink_record_set(file, &record);
		return ret < 0 ? ret : 0;
	}
	if (!darling_bsdflags_applies(st.st_mode))
		return 0;
	ret = set_record(&who, file, &st, who.uid, parent_group(&who, dfd, path), st.st_mode);
	// a file system without extended attributes has the owner it has
	return ret == -LINUX_EOPNOTSUPP ? 0 : ret;
}

long ownership_chown(int fd, int dfd, const char* path, int nofollow, unsigned int uid, unsigned int gid)
{
	char buffer[HOST_PATH_MAX];
	struct darling_file_attributes record;
	struct identity who;
	struct linux_stat st;

	path = absolute(buffer, fd, dfd, path);
	identify(&who);
	if (host_stat(path, nofollow, &st) < 0 || st.st_uid != who.host_uid)
		return 0;
	const int symlink = nofollow && (st.st_mode & S_IFMT) == S_IFLNK;
	if (!symlink && !darling_bsdflags_applies(st.st_mode))
		return 0;
	const int recorded = symlink ? symlink_record_get(path, &record) : get_record(path, nofollow, &record);
	const unsigned int owner = recorded ? record.uid : who.user, group = recorded ? record.gid :
		st.st_gid == who.host_gid ? who.group : stat_gid_linux_to_bsd(st.st_gid);
	const unsigned int new_owner = uid == (unsigned int) -1 ? owner : uid, new_group = gid == (unsigned int) -1 ? group : gid;

	if (who.uid != 0)
	{
		// only root gives files away; the owner changes the group to one of the owner's (chown(2))
		if (!recorded)
			return 0;
		if (owner != who.uid || new_owner != owner)
			return new_owner == owner && new_group == group ? 1 : -LINUX_EPERM;
		if (new_group != group && new_group != who.gid && !(who.uid == who.user && is_user_group(&who, new_group)))
			return -LINUX_EPERM;
	}
	if (recorded && new_owner == owner && new_group == group)
		return 1;
	if (symlink)
	{
		record.uid = new_owner;
		record.gid = new_group;
		record.mode = recorded ? record.mode : (st.st_mode & 07777);
		record.known |= DARLING_ATTRIBUTES_OWNER;
		long ret = symlink_record_set(path, &record);
		return ret < 0 ? ret : 1;
	}
	long ret = set_record(&who, path, &st, new_owner, new_group, recorded ? record.mode : st.st_mode);
	return ret == -LINUX_EOPNOTSUPP ? 0 : ret < 0 ? ret : 1;
}

long ownership_chmod(int fd, int dfd, const char* path, int nofollow, unsigned int mode)
{
	char buffer[HOST_PATH_MAX];
	struct darling_file_attributes record;
	struct identity who;
	struct linux_stat st;

	path = absolute(buffer, fd, dfd, path);
	if (!get_record(path, nofollow, &record))
		return 0;
	identify(&who);
	if (who.uid != 0 && who.uid != record.uid)
		return -LINUX_EPERM;
	long ret = host_stat(path, nofollow, &st);
	if (ret >= 0)
		ret = set_record(&who, path, &st, record.uid, record.gid, mode);
	return ret < 0 ? ret : 1;
}

long ownership_check_owner(int fd, int dfd, const char* path, int nofollow)
{
	char buffer[HOST_PATH_MAX];
	struct darling_file_attributes record;
	struct identity who;

	identify(&who);
	if (who.uid == 0 || !get_record(absolute(buffer, fd, dfd, path), nofollow, &record))
		return 0;
	return record.uid == who.uid ? 0 : -LINUX_EPERM;
}

long ownership_check_times(int fd, int dfd, const char* path, int now)
{
	char buffer[HOST_PATH_MAX];
	long ret = ownership_check_owner(fd, dfd, path, 0);

	if (ret == -LINUX_EPERM && now)
		ret = LINUX_SYSCALL(__NR_faccessat, HOST_CWD, absolute(buffer, fd, dfd, path), OWNERSHIP_WRITE);
	return ret;
}

static __attribute__((noinline)) long check_sticky_directory(const struct identity* who, int dfd, const char* path)
{
	char buffer[HOST_PATH_MAX];
	struct darling_file_attributes record;
	struct linux_stat st;

	path = parent_of(buffer, dfd, path);
	if (host_stat(path, 0, &st) < 0)
		return 0;
	const int recorded = get_record(path, 0, &record);
	if (!((recorded ? record.mode : st.st_mode) & S_ISVTX))
		return 0;
	const unsigned int owner = recorded ? record.uid : st.st_uid == who->host_uid ? who->user : stat_uid_linux_to_bsd(st.st_uid);
	return owner == who->uid ? 0 : -LINUX_EACCES;
}

// vnode_authorize_delete() in bsd/vfs/vfs_subr.c of xnu
long ownership_check_sticky(int dfd, const char* path)
{
	char buffer[HOST_PATH_MAX];
	struct darling_file_attributes record;
	struct identity who;

	identify(&who);
	if (who.uid == 0 || !get_record(absolute(buffer, -1, dfd, path), 1, &record) || record.uid == who.uid)
		return 0;
	return check_sticky_directory(&who, dfd, path);
}

static __attribute__((noinline)) int grant_one(struct ownership_grant* grant, const struct identity* who, const char* path, unsigned int access)
{
	struct darling_file_attributes record;
	struct linux_stat st;
	char link[32];

	if (grant->count == sizeof(grant->fd) / sizeof(grant->fd[0]) || host_stat(path, 0, &st) < 0 ||
			st.st_uid != who->host_uid || (st.st_mode & S_IFMT) == S_IFLNK)
		return 0;
	const unsigned int wanted = st.st_mode | access << 6 | ((st.st_mode & S_IFMT) == S_IFDIR ? 0700 : 0);
	if (who->uid != 0)
	{
		if (!get_record(path, 0, &record))
			return 0;
		const unsigned int right = record.uid == who->uid ? record.mode >> 6 :
			record.gid == who->gid ? record.mode >> 3 : record.mode;
		if ((right & access) != access)
			return 0;
	}
	// somebody else's grant is there at the moment
	if (wanted == st.st_mode)
		return 1;
	const int fd = LINUX_SYSCALL(__NR_openat, HOST_CWD, path, HOST_PATH | LINUX_O_CLOEXEC, 0);
	if (fd < 0)
		return 0;
	__simple_sprintf(link, "/proc/self/fd/%d", fd);
	if (LINUX_SYSCALL(__NR_fchmodat, HOST_CWD, link, wanted & 07777) < 0)
	{
		LINUX_SYSCALL(__NR_close, fd);
		return 0;
	}
	grant->fd[grant->count] = fd;
	grant->mode[grant->count++] = st.st_mode & 07777;
	return 1;
}

int ownership_grant_more(struct ownership_grant* grant, int dfd, const char* path, int access)
{
	char buffer[HOST_PATH_MAX];
	struct identity who;
	int some = 0;

	identify(&who);
	if (access & OWNERSHIP_PARENT)
		some |= grant_one(grant, &who, parent_of(buffer, dfd, path), OWNERSHIP_WRITE);
	if (access & (OWNERSHIP_READ | OWNERSHIP_WRITE))
		some |= grant_one(grant, &who, absolute(buffer, -1, dfd, path), access & (OWNERSHIP_READ | OWNERSHIP_WRITE));
	return some;
}

int ownership_grant_begin(struct ownership_grant* grant, int dfd, const char* path, int access)
{
	grant->count = 0;
	return ownership_grant_more(grant, dfd, path, access);
}

// In the reverse order. The mode to go back to is that of the record, because the one that was there can be from the grant of
// another process.
void ownership_grant_end(struct ownership_grant* grant)
{
	struct darling_file_attributes record;
	struct identity who;
	struct linux_stat st;
	char link[32];

	if (grant->count > 0)
		identify(&who);

	while (grant->count > 0)
	{
		const int fd = grant->fd[--grant->count];
		__simple_sprintf(link, "/proc/self/fd/%d", fd);
		unsigned int mode = grant->mode[grant->count];
		if (get_record(link, 0, &record) && host_stat(link, 0, &st) >= 0)
			mode = host_mode(&who, record.uid, record.gid, record.mode, (st.st_mode & S_IFMT) == S_IFDIR);
		LINUX_SYSCALL(__NR_fchmodat, HOST_CWD, link, mode);
		LINUX_SYSCALL(__NR_close, fd);
	}
}
