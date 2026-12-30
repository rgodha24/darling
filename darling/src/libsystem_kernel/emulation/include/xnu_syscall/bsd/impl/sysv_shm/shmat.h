#ifndef LINUX_SYSV_SHMAT_H
#define LINUX_SYSV_SHMAT_H

#include <stdint.h>

long sys_shmat(int shmid, const void* addr, int flags);

#endif // LINUX_SYSV_SHMAT_H
