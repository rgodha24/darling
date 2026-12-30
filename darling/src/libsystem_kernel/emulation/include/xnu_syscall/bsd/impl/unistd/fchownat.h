#ifndef LINUX_FCHOWNAT_H
#define LINUX_FCHOWNAT_H

// the BSD result of a chown call of the host
long chown_result(long linux_ret);
long sys_fchownat(int fd, const char* path, int uid, int gid, int flag);

#endif // LINUX_FCHOWNAT_H
