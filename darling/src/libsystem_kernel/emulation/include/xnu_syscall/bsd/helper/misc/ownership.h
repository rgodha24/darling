#ifndef DARLING_OWNERSHIP_H
#define DARLING_OWNERSHIP_H
// Owners of files other than the user of the container.
//
// To the host every guest process is the same user: sudo, setuid(2) and service accounts exist only in the guest, and
// the host lets nobody give a file away. So a regular file or directory that belongs to another guest user (one that
// root made, or that chown(2) gave to somebody) has a record with its owner, group and permissions in the attribute of
// helper/misc/bsdflags.h. stat(2) reports them, and the permissions the host has for its owner are those the user of
// the container has on it: a file of root's with mode 0644 is read-only on the host, so open(2), access(2), unlink(2) and
// the rest refuse it without another look. Root, and whoever else has the right, is given it for the time of the call
// (ownership_grant_begin). What is not covered: a directory can always be read and searched, a file that somebody
// may execute can always be read, and links, devices, FIFOs and sockets have no record.
// Test: darling/tests/file-ownership.sh
#include <darling/emulation/conversion/duct_errno.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/bsdflags.h>

struct darling_file_attributes;

// Whether the calling process is somebody else than the user of the container.
int ownership_is_foreign(void);

// After a file or directory was made. Returns 0 or a negative Linux errno. `fd` is its descriptor or -1; the path
// is used for its directory, and for itself without a descriptor.
long ownership_created(int fd, int dfd, const char* path);

// chown() and chmod() of a file by descriptor (fd >= 0) or path. They return 1 when they have done it, 0 when the host is
// to do it (there is no record and none is needed), or a negative Linux errno.
long ownership_chown(int fd, int dfd, const char* path, int nofollow, unsigned int uid, unsigned int gid);
long ownership_chmod(int fd, int dfd, const char* path, int nofollow, unsigned int mode);

// Makes `mode`, `uid` and `gid` the record of the file, or removes it if the container's user is the owner.
long ownership_set(int fd, int dfd, const char* path, unsigned int uid, unsigned int gid, unsigned int mode);

// -LINUX_EPERM if the caller is neither the owner in the record nor root, else 0
long ownership_check_owner(int fd, int dfd, const char* path, int nofollow);

// The same for utimes(2): whoever may write to the file may set its times to the current one. -LINUX_EACCES if not.
long ownership_check_times(int fd, int dfd, const char* path, int now);

// -LINUX_EACCES if the sticky bit of its directory keeps the caller from removing or renaming the file, else 0
long ownership_check_sticky(int dfd, const char* path);

#define OWNERSHIP_READ 4
#define OWNERSHIP_WRITE 2
#define OWNERSHIP_PARENT 8 // write to the directory of the path

struct ownership_grant
{
	int count;
	int fd[4];
	unsigned int mode[4];
};

// After the host refused a call with EACCES: opens up what the caller has a right to and returns 1 if there was something,
// so that the call is worth a second try. ownership_grant_end() closes it again.
int ownership_grant_begin(struct ownership_grant* grant, int dfd, const char* path, int access);
int ownership_grant_more(struct ownership_grant* grant, int dfd, const char* path, int access);
void ownership_grant_end(struct ownership_grant* grant);

// -LINUX_EPERM if the bsd file flags of fd or of path (relative to dfd) stop the operation
// (vnode_authorize_checkimmutable in xnu's bsd/vfs/vfs_subr.c). append_ok is set for operations XNU allows on
// an append-only file or directory: appending to a file, or adding an entry to a directory.
long ownership_check_flags(int fd, int dfd, const char* path, int nofollow, int append_ok);

// vn_authorize_create() for a name that does not exist yet: -LINUX_EEXIST if it does, -LINUX_ENOENT
// or -LINUX_ENOTDIR if its directory is missing or not a directory, or the flags and recorded
// permission of the directory that would hold it (append_ok: adding a name is allowed in an append
// directory). nofollow says whether a final symbolic link counts as existing.
long ownership_check_create(int dfd, const char* path, int nofollow);

// vn_authorize_unlink(): the flags of the file and its directory, and the directory's recorded
// write permission. A missing name is -LINUX_ENOENT before any authorization.
long ownership_check_delete(int dfd, const char* path);

// vnode_authorize_rename(): the source, its directory, the target's flags if it exists, and the
// target's directory (an append directory allows adding a missing target name).
long ownership_check_rename(int dfd1, const char* path1, int dfd2, const char* path2);

// The bsd flags and owner record of a path; for a symbolic link itself (nofollow and linux_mode S_IFLNK)
// it is in the AppleDouble sidecar, since Linux keeps no user attributes on a link.
int ownership_attributes_get_at(int dfd, const char* path, int nofollow, unsigned int linux_mode,
	struct darling_file_attributes* attributes);

// Another process that ends its grant in between takes this one's away.
#define OWNERSHIP_TRIES 16

// Makes a host call, again with a grant if it was refused.
#define OWNERSHIP_CALL(ret, call, dfd, path, access) do { \
		(ret) = (call); \
		if ((ret) == -LINUX_EACCES && ownership_is_foreign()) { \
			struct ownership_grant grant_; \
			for (int try_ = 0; try_ < OWNERSHIP_TRIES && (ret) == -LINUX_EACCES; try_++) { \
				if (!ownership_grant_begin(&grant_, dfd, path, access)) \
					break; \
				(ret) = (call); \
				ownership_grant_end(&grant_); \
			} \
		} \
	} while (0)

// The same for a call with two paths, both in directories it changes
#define OWNERSHIP_CALL2(ret, call, dfd1, path1, access1, dfd2, path2, access2) do { \
		(ret) = (call); \
		if ((ret) == -LINUX_EACCES && ownership_is_foreign()) { \
			struct ownership_grant grant_; \
			for (int try_ = 0; try_ < OWNERSHIP_TRIES && (ret) == -LINUX_EACCES; try_++) { \
				int some_ = ownership_grant_begin(&grant_, dfd1, path1, access1); \
				some_ |= ownership_grant_more(&grant_, dfd2, path2, access2); \
				if (!some_) \
					break; \
				(ret) = (call); \
				ownership_grant_end(&grant_); \
			} \
		} \
	} while (0)

// The owner and permissions of a record in a struct stat of either layout
#define OWNERSHIP_REPORT(attributes, stat) do { \
		if ((attributes)->known & DARLING_ATTRIBUTES_OWNER) { \
			(stat)->st_uid = (attributes)->uid; \
			(stat)->st_gid = (attributes)->gid; \
			(stat)->st_mode = ((stat)->st_mode & ~07777) | ((attributes)->mode & 07777); \
		} \
	} while (0)

#endif
