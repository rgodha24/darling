#include <darling/emulation/xnu_syscall/bsd/impl/sysv_shm/shmctl.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/iovec.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/conversion/duct_errno.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>

// the same values on both systems
#define IPC_RMID 0
#define IPC_SET 1
#define IPC_STAT 2

// Copies to or from the caller's buffer, giving EFAULT for a bad one instead of crashing
static long copy_user(int nr, void* local, void* user, unsigned long size)
{
	struct linux_iovec from = { (LINUX_PTR(void*)) local, size };
	struct linux_iovec to = { (LINUX_PTR(void*)) user, size };
	long ret = LINUX_SYSCALL(nr, LINUX_SYSCALL0(__NR_getpid), &from, 1, &to, 1, 0);

	if (ret < 0)
		return errno_linux_to_bsd(ret);
	return ret == (long) size ? 0 : -EFAULT;
}

long __darling_shm_stat(int shmid, struct linux_shmid_ds* ds)
{
	int ret = LINUX_SYSCALL(__NR_shmctl, shmid, IPC_STAT, ds);

	if (ret < 0)
		return errno_linux_to_bsd(ret);
	return (ds->shm_perm.mode & LINUX_SHM_DEST) ? -EINVAL : 0;
}

long sys_shmctl(int shmid, int cmd, struct bsd_shmid_ds* buf)
{
	struct linux_shmid_ds linux_ds = {0};
	struct bsd_shmid_ds bsd_ds = {0};
	long err;

	if (cmd != IPC_RMID && cmd != IPC_SET && cmd != IPC_STAT)
		return -EINVAL;

	// IPC_RMID and IPC_SET need ownership, not read permission
	err = __darling_shm_stat(shmid, &linux_ds);
	if (err && (cmd == IPC_STAT || err != -EACCES))
		return err;

	if (cmd == IPC_STAT)
	{
		bsd_ds.shm_perm.uid = linux_ds.shm_perm.uid;
		bsd_ds.shm_perm.gid = linux_ds.shm_perm.gid;
		bsd_ds.shm_perm.cuid = linux_ds.shm_perm.cuid;
		bsd_ds.shm_perm.cgid = linux_ds.shm_perm.cgid;
		bsd_ds.shm_perm.mode = linux_ds.shm_perm.mode;
		bsd_ds.shm_perm._seq = linux_ds.shm_perm.seq;
		bsd_ds.shm_perm._key = linux_ds.shm_perm.key;
		bsd_ds.shm_segsz = linux_ds.shm_segsz;
		bsd_ds.shm_lpid = linux_ds.shm_lpid;
		bsd_ds.shm_cpid = linux_ds.shm_cpid;
		bsd_ds.shm_nattch = linux_ds.shm_nattch;
		bsd_ds.shm_atime = linux_ds.shm_atime;
		bsd_ds.shm_dtime = linux_ds.shm_dtime;
		bsd_ds.shm_ctime = linux_ds.shm_ctime;

		return copy_user(__NR_process_vm_writev, &bsd_ds, buf, sizeof(bsd_ds));
	}

	if (cmd == IPC_SET)
	{
		err = copy_user(__NR_process_vm_readv, &bsd_ds, buf, sizeof(bsd_ds));
		if (err)
			return err;

		linux_ds.shm_perm.uid = bsd_ds.shm_perm.uid;
		linux_ds.shm_perm.gid = bsd_ds.shm_perm.gid;
		linux_ds.shm_perm.mode = bsd_ds.shm_perm.mode;
	}

	int ret = LINUX_SYSCALL(__NR_shmctl, shmid, cmd, &linux_ds);

	return ret < 0 ? errno_linux_to_bsd(ret) : 0;
}
