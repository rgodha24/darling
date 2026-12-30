#ifndef LINUX_GETUID_H
#define LINUX_GETUID_H

#include <stdbool.h>
#include <stdint.h>

long sys_getuid(void);

void __getuidgid(int32_t* uid, int32_t* gid);
int32_t __getrealid(bool group);
long __setassumedid(int32_t uid, int32_t gid, bool give_up);
long __setid(int32_t uid);
long __setreid(int32_t real, int32_t effective);
long __setregroupid(int32_t real, int32_t effective);
long __seteid(int32_t uid);
long __setgroupid(int32_t gid);
long __setegroupid(int32_t gid);

#endif // LINUX_GETUID_H
