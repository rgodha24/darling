#ifndef DARLING_OPATH_FD_H
#define DARLING_OPATH_FD_H

#include <stdbool.h>
#include <darling/emulation/common/simple.h>
#include <darling/emulation/conversion/duct_errno.h>
#include <darling/emulation/conversion/common_at.h>
#include <darling/emulation/conversion/stat/common.h>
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

#endif // DARLING_OPATH_FD_H
