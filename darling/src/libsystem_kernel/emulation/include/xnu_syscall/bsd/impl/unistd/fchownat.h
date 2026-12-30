#ifndef LINUX_FCHOWNAT_H
#define LINUX_FCHOWNAT_H

// the BSD result of a chown call of the host
long chown_result(long linux_ret);
// chown() of a descriptor, or of a path of the host if fd is -1
long sys_chown_expanded(int fd, int dfd, const char* path, unsigned int uid, unsigned int gid, int linux_flags);
long sys_fchownat(int fd, const char* path, int uid, int gid, int flag);

#endif // LINUX_FCHOWNAT_H
