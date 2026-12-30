#ifndef LINUX_SYSV_SHMCTL_H
#define LINUX_SYSV_SHMCTL_H

#include <darling/emulation/conversion/sysv_shm/shmctl.h>

long sys_shmctl(int shmid, int cmd, struct bsd_shmid_ds* buf);

// IPC_STAT. A removed segment is gone for shmat() and shmctl() on XNU (shm_find_segment_by_shmid()),
// while Linux keeps it usable until the last detach; it gives EINVAL here.
long __darling_shm_stat(int shmid, struct linux_shmid_ds* ds);

#endif // LINUX_SYSV_SHMCTL_H
