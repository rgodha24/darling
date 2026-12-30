#ifndef DARLING_NETWORK_ICMP_SOCKET_H
#define DARLING_NETWORK_ICMP_SOCKET_H

#include <stdbool.h>

#include <darling/emulation/conversion/network/recvmsg.h>

// SOCK_DGRAM sockets for ICMP and ICMPv6, which a program can open without being root on both systems. They differ:
// - XNU delivers an IPv4 message with its IP header (unless IP_STRIPHDR is set), as a raw socket does, with ip_len and
//   ip_off in host order and ip_len without the header's length (bsd/netinet/raw_ip.c, ip_input.c). Linux delivers the
//   message alone.
// - XNU sends the identifier of an echo request as it is. Linux puts one of its own there, one per socket, and
//   delivers only the replies that have it.
// Which descriptors are such sockets is known for the ones this process or its parent before fork() created.
//
// Not carried over: errors from routers (Linux keeps them apart, so the program just gets no answer), replies to other
// sockets' requests, requests other than echo, and read(2), which gets the message as Linux delivers it.
// Linux lets only the groups in net.ipv4.ping_group_range open one: EACCES otherwise.

void icmp_socket_created(int fd, int domain, int type, int protocol);
void icmp_socket_dup(int oldfd, int newfd);
void icmp_socket_closed(int fd);
bool icmp_socket_is(int fd);

// Before a message is sent. `name` is a Darwin socket address, or NULL
void icmp_socket_sending(int fd, const struct iovec* iov, int iovlen, const void* name, int namelen);
long icmp_socket_recvmsg(int fd, struct bsd_msghdr* msg, int flags, bool cancelable);

// The options of IPPROTO_IP that are kept here. Return false for any other option and for other sockets
bool icmp_socket_setsockopt(int fd, int level, int optname, const void* optval, int optlen, long* result);
bool icmp_socket_getsockopt(int fd, int level, int optname, void* optval, int* optlen, long* result);

#endif // DARLING_NETWORK_ICMP_SOCKET_H
