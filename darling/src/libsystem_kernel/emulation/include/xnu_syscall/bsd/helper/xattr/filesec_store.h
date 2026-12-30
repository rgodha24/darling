/*
 * The access control list of a file, as the _extended system calls carry it (struct kauth_filesec).
 *
 * It is kept the way xnu keeps it on a volume without ACLs of its own (vnode_get_filesec and vnode_set_filesec in
 * bsd/vfs/kpi_vfs.c): in the extended attribute KAUTH_FILESEC_XATTR, big-endian, which the extended attribute calls
 * neither list nor give out. It is a host attribute only, so a file system without user attributes has no ACLs
 * (ENOTSUP), and neither has a file that is not a regular file or a directory.
 *
 * The list is kept, reported, and handed down to new files and directories. It takes no part in access checks: those
 * are the host's, by owner and mode.
 */
#ifndef DARLING_EMULATION_FILESEC_STORE_H
#define DARLING_EMULATION_FILESEC_STORE_H

#include <stddef.h>

#include <darling/emulation/xnu_syscall/bsd/helper/xattr/xattr_store.h>

// what chmodx_np() passes to remove the list (_FILESEC_REMOVE_ACL in <sys/stat.h>)
#define FILESEC_REMOVE_ACL ((const void*) 1)

// the size of a filesec with as many entries as there can be (KAUTH_ACL_MAX_ENTRIES)
#define FILESEC_SIZE_MAX (44 + 128 * 24)

// Sets the list to that of the caller's `xsec`, or removes it for FILESEC_REMOVE_ACL. 0 or a negative BSD errno.
long filesec_store_set(const struct xattr_target* t, const void* xsec);

// Copies the filesec out as fstat64_extended() does: *size becomes the size of the whole of it, 0 if there is none,
// and `xsec` is written if *size was large enough. 0 or a negative BSD errno.
long filesec_store_get(const struct xattr_target* t, void* xsec, unsigned long* size);

// 0 if the caller's filesec is one filesec_store_set() takes, or the error with which it does not
long filesec_check(const void* xsec);

// whether the directory of `path` (a host path) has a list that new files in it may inherit from
int filesec_parent_has_acl(int dfd, const char* path);

// Gives the new file `t` the entries it inherits from the directory of `path`, after those of `xsec`, the list its
// creator asked for (or NULL). 0 or a negative BSD errno.
long filesec_inherit(const struct xattr_target* t, int dfd, const char* path, int is_directory, const void* xsec);

#endif
