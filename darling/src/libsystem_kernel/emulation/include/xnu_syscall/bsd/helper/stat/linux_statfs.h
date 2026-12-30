// Copyright (C) 2026 Lubos Dolezel
#ifndef DARLING_LINUX_STATFS_H
#define DARLING_LINUX_STATFS_H

#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/stat/common.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>

// The Linux statfs of a host path or descriptor, with the 64-bit counts on every architecture. The i386 kernel
// has a separate statfs64 call that takes the size of the structure as well; the 64-bit kernels' statfs already
// has 64-bit counts.

static inline long linux_statfs_path(const char* host_path, struct linux_statfs64* lbuf)
{
#if defined(__i386__) || defined(__ppc__)
	return LINUX_SYSCALL3(__NR_statfs64, host_path, sizeof(*lbuf), lbuf);
#else
	return LINUX_SYSCALL2(__NR_statfs, host_path, lbuf);
#endif
}

static inline long linux_statfs_fd(int fd, struct linux_statfs64* lbuf)
{
#if defined(__i386__) || defined(__ppc__)
	return LINUX_SYSCALL3(__NR_fstatfs64, fd, sizeof(*lbuf), lbuf);
#else
	return LINUX_SYSCALL2(__NR_fstatfs, fd, lbuf);
#endif
}

// Linux reports an anonymous pipe as a FIFO, like macOS does. It is told apart from a named FIFO by living on the
// kernel's pipe filesystem (PIPEFS_MAGIC, <linux/magic.h>).
static inline int fd_is_anonymous_pipe(int fd)
{
	struct linux_statfs64 lbuf;

	return linux_statfs_fd(fd, &lbuf) >= 0 && (unsigned long)lbuf.f_type == 0x50495045UL;
}

#endif // DARLING_LINUX_STATFS_H
