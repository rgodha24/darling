#ifndef LINUX_SYSV_SHMDT_H
#define LINUX_SYSV_SHMDT_H

#include <stdint.h>

long sys_shmdt(const void* addr);

#endif // LINUX_SYSV_SHMDT_H
