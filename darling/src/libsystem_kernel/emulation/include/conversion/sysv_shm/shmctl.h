#ifndef DARLING_CONVERSION_SYSV_SHM_SHMCTL
#define DARLING_CONVERSION_SYSV_SHM_SHMCTL

#include <darling/emulation/common/linux_abi.h>
#include <darling/emulation/conversion/sysv_sem/semctl.h>

#include <stddef.h>
#include <stdint.h>

// The mode bit of a removed segment that still has attachments (SHM_DEST).
#define LINUX_SHM_DEST 01000

// The kernel's struct shmid64_ds. The 32-bit one has the upper half after each time.
LINUX_ABI_BEGIN
struct linux_shmid_ds
{
	struct linux_ipc_perm shm_perm;
	unsigned long shm_segsz;
	long shm_atime;
#if __SIZEOF_LONG__ == 4
	unsigned long shm_atime_high;
#endif
	long shm_dtime;
#if __SIZEOF_LONG__ == 4
	unsigned long shm_dtime_high;
#endif
	long shm_ctime;
#if __SIZEOF_LONG__ == 4
	unsigned long shm_ctime_high;
#endif
	int32_t shm_cpid;
	int32_t shm_lpid;
	unsigned long shm_nattch;
	unsigned long unused[2];
};
LINUX_ABI_END

// struct __shmid_ds_new from <sys/shm.h>. The system call takes it on every architecture:
// Libc converts the legacy structure itself.
#pragma pack(push, 4)
struct bsd_shmid_ds
{
	struct bsd_ipc_perm shm_perm;
	unsigned long shm_segsz;
	int32_t shm_lpid;
	int32_t shm_cpid;
	unsigned short shm_nattch;
	long shm_atime;
	long shm_dtime;
	long shm_ctime;
	unsigned long shm_internal;
};
#pragma pack(pop)

_Static_assert(sizeof(struct linux_shmid_ds) == (sizeof(long) == 8 ? 112 : 84), "linux shmid64_ds");
_Static_assert(sizeof(struct bsd_shmid_ds) == (sizeof(long) == 8 ? 76 : 56), "Darwin shmid_ds");
_Static_assert(offsetof(struct bsd_shmid_ds, shm_atime) == (sizeof(long) == 8 ? 44 : 40), "Darwin shm_atime");

#endif // DARLING_CONVERSION_SYSV_SHM_SHMCTL
