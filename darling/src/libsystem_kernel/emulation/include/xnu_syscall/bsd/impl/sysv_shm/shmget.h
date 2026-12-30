#ifndef LINUX_SYSV_SHMGET_H
#define LINUX_SYSV_SHMGET_H

#include <stdint.h>

long sys_shmget(int32_t key, unsigned long size, int flags);

#endif // LINUX_SYSV_SHMGET_H
