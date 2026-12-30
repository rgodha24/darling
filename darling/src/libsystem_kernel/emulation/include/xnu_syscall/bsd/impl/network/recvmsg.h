#ifndef LINUX_RECVMSG_H
#define LINUX_RECVMSG_H

#include <stdbool.h>

#include <darling/emulation/conversion/network/recvmsg.h>

long sys_recvmsg(int socket, struct bsd_msghdr* msg, int flags);
long sys_recvmsg_nocancel(int socket, struct bsd_msghdr* msg, int flags);

// Without what icmp_socket.h does for its sockets
long recvmsg_plain(int socket, struct bsd_msghdr* msg, int flags, bool cancelable);

#endif // LINUX_RECVMSG_H
