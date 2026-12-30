#ifndef LINUX_MKDIR_EXTENDED_H
#define LINUX_MKDIR_EXTENDED_H

long sys_mkdir_extended(const char* path, int uid, int gid, int mode, const void* xsec);

#endif // LINUX_MKDIR_EXTENDED_H
