#ifndef DARLING_OPATH_FD_H
#define DARLING_OPATH_FD_H

#include <stdbool.h>
#include <darling/emulation/common/simple.h>
#include <darling/emulation/conversion/duct_errno.h>
#include <darling/emulation/conversion/common_at.h>
#include <darling/emulation/conversion/stat/common.h>
#include <darling/emulation/conversion/time/utimes.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>

// Darwin has no O_PATH: an fd from O_SEARCH/O_EXEC is an ordinary vnode fd. Its Linux O_PATH descriptor
// refuses the descriptor calls that work on a vnode (fchmod, fchown, futimes, ...), so they go through
// /proc/self/fd/N instead. Only regular files and directories can be opened O_SEARCH/O_EXEC.
static inline bool darling_opath_proc_path(int fd, char* path, int path_size)
{
	long flags = LINUX_SYSCALL(__NR_fcntl, fd, 3 /* F_GETFL */, 0);
	if (flags < 0 || !(flags & 010000000 /* O_PATH */))
		return false;

	struct linux_stat st;
#ifdef __NR_fstat64
	if (LINUX_SYSCALL(__NR_fstat64, fd, &st) < 0)
#else
	if (LINUX_SYSCALL(__NR_fstat, fd, &st) < 0)
#endif
		return false;

	unsigned int fmt = st.st_mode & 0170000;
	if (fmt != 0100000 && fmt != 0040000)
		return false;

	__simple_snprintf(path, path_size, "/proc/self/fd/%d", fd);
	return true;
}

// utimensat() of the descriptor itself
static inline long darling_fd_set_times(int fd, const struct linux_utimensat_timespec* times)
{
	char path[32];
	long ret = LINUX_SYSCALL(__NR_utimensat, fd, NULL, times, 0);
	if (ret == -LINUX_EBADF && darling_opath_proc_path(fd, path, sizeof(path)))
		ret = LINUX_SYSCALL(__NR_utimensat, LINUX_AT_FDCWD, path, times, 0);
	return ret;
}

// The same file open for reading, for calls that Linux has only for such a descriptor; -EBADF if `fd` is not O_PATH.
// The caller closes it.
static inline long darling_opath_reopen(int fd)
{
	char path[32];
	if (!darling_opath_proc_path(fd, path, sizeof(path)))
		return -LINUX_EBADF;
	return LINUX_SYSCALL(__NR_openat, LINUX_AT_FDCWD, path, 02000000 /* O_RDONLY | O_CLOEXEC */, 0);
}

static inline long darling_fd_sync(int fd, bool data_only)
{
	long ret = LINUX_SYSCALL1(data_only ? __NR_fdatasync : __NR_fsync, fd);
	if (ret != -LINUX_EBADF)
		return ret;
	long opened = darling_opath_reopen(fd);
	if (opened < 0)
		return opened;
	ret = LINUX_SYSCALL1(data_only ? __NR_fdatasync : __NR_fsync, opened);
	LINUX_SYSCALL(__NR_close, opened);
	return ret;
}

#endif // DARLING_OPATH_FD_H
