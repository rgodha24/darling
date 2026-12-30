#ifndef LINUX_OPEN_EXTENDED_H
#define LINUX_OPEN_EXTENDED_H

long sys_open_extended(const char* path, int flags, int uid, int gid, int mode, const void* xsec);

#endif // LINUX_OPEN_EXTENDED_H
