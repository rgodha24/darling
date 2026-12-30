#ifndef LINUX_MKDIRAT_H
#define LINUX_MKDIRAT_H

long sys_mkdirat(int fd, const char* path, unsigned int mode);
// with the access control list the creator asks for (a filesec), or NULL
long sys_mkdirat_filesec(int fd, const char* path, unsigned int mode, const void* xsec);

#endif // LINUX_MKDIRAT_H
