#include <darling/emulation/xnu_syscall/bsd/impl/stat/fstat.h>

#include <sys/stat.h>

#include <darling/emulation/conversion/stat/common.h>
#include <darling/emulation/xnu_syscall/bsd/helper/stat/birthtime.h>
#include <darling/emulation/xnu_syscall/bsd/helper/stat/linux_statfs.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/bsdflags.h>
#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/xnu_syscall/bsd/helper/bpf/bpf_device.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/ownership.h>

// An open /dev/bpfN is a packet socket underneath; report the character
// device it stands for.
static void bpf_fstat_fixup(int fd, struct linux_stat* lstat)
{
	unsigned int bpf_mode;
	int bpf_rdev;

	if (bpf_device_fd_count && bpf_device_stat(fd, &bpf_mode, &bpf_rdev)) {
		lstat->st_mode = bpf_mode;
		lstat->st_rdev = bpf_rdev;
		lstat->st_size = 0;
	}
}

// XNU fills in the stat of a pipe or a socket itself (bsd/kern/sys_pipe.c, pipe_stat(); bsd/kern/sys_socket.c,
// soo_stat()): neither is on a file system, so st_dev and st_nlink are 0. A FIFO opened by its name is a file and keeps
// its link count, and programs tell the two apart by that.
static void pipe_fstat_fixup(int fd, struct linux_stat* lstat)
{
	if (S_ISFIFO(lstat->st_mode)) {
		int waiting = 0;

		if (!fd_is_anonymous_pipe(fd))
			return;
		lstat->st_mode = (lstat->st_mode & ~0777) | 0660;
		if (LINUX_SYSCALL(__NR_ioctl, fd, 0x541B /* FIONREAD */, &waiting) == 0)
			lstat->st_size = waiting;
	} else if (!S_ISSOCK(lstat->st_mode)) {
		return;
	}
	lstat->st_dev = 0;
	lstat->st_nlink = 0;
}

long sys_fstat(int fd, struct stat* stat)
{
	int ret;
	struct linux_stat lstat;

#ifdef __NR_fstat64
	ret = LINUX_SYSCALL(__NR_fstat64, fd, &lstat);
#else
	ret = LINUX_SYSCALL(__NR_fstat, fd, &lstat);
#endif

	if (ret < 0)
		return errno_linux_to_bsd(ret);

	bpf_fstat_fixup(fd, &lstat);
	pipe_fstat_fixup(fd, &lstat);
	stat_linux_to_bsd(&lstat, stat);
#if defined(__aarch64__) || defined(__arm64__)
	struct darling_birthtime birth;
	darling_birthtime_at(fd, "", 0x1000 /* AT_EMPTY_PATH */, &birth);
	stat_set_birthtime64(stat, birth.seconds, birth.nanoseconds);
#endif
	if (darling_bsdflags_applies(lstat.st_mode))
	{
		struct darling_file_attributes attributes;
		int has_birth = darling_file_attributes_get_fd(fd, &attributes);
#if defined(__aarch64__) || defined(__arm64__)
		if (has_birth)
			stat_set_birthtime64(stat, attributes.birth_seconds, attributes.birth_nanoseconds);
#else
		(void) has_birth;
#endif
		stat_set_flags(stat, attributes.flags);
		OWNERSHIP_REPORT(&attributes, stat);
	}

	return 0;
}

long sys_fstat64(int fd, darling_stat64_t* stat)
{
	int ret;
	struct linux_stat lstat;

#ifdef __NR_fstat64
	ret = LINUX_SYSCALL(__NR_fstat64, fd, &lstat);
#else
	ret = LINUX_SYSCALL(__NR_fstat, fd, &lstat);
#endif

	if (ret < 0)
		return errno_linux_to_bsd(ret);

	bpf_fstat_fixup(fd, &lstat);
	pipe_fstat_fixup(fd, &lstat);
	stat_linux_to_bsd64(&lstat, stat);
	struct darling_birthtime birth;
	darling_birthtime_at(fd, "", 0x1000 /* AT_EMPTY_PATH */, &birth);
	stat_set_birthtime64(stat, birth.seconds, birth.nanoseconds);
	if (darling_bsdflags_applies(lstat.st_mode))
	{
		struct darling_file_attributes attributes;
		if (darling_file_attributes_get_fd(fd, &attributes))
			stat_set_birthtime64(stat, attributes.birth_seconds, attributes.birth_nanoseconds);
		stat_set_flags64(stat, attributes.flags);
		OWNERSHIP_REPORT(&attributes, stat);
	}

	return 0;
}
