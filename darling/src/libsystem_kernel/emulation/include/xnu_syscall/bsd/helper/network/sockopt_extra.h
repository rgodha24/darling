#ifndef DARLING_NETWORK_SOCKOPT_EXTRA_H
#define DARLING_NETWORK_SOCKOPT_EXTRA_H

// Socket options XNU answers itself that Linux has no direct counterpart for.
// The values are kept per descriptor and cleared when the descriptor is closed.

#define BSD_SO_TRAFFIC_CLASS 0x1086
#define BSD_SO_RECV_TRAFFIC_CLASS 0x1087
#define BSD_SO_NET_SERVICE_TYPE 0x1116
#define BSD_SO_RECV_ANYIF 0x1104
#define BSD_IP_RECVIF 20
#define BSD_IP_RECVDSTADDR_OPT 7
#define BSD_IP_DONTFRAG 28
#define BSD_IPV6_DONTFRAG 62

long sockopt_extra_set_tc(int fd, int optname, const void* optval, int optlen);
long sockopt_extra_get_tc(int fd, int optname, void* optval, int* optlen);

long sockopt_extra_set_flag(int fd, int level, int optname, const void* optval, int optlen);
long sockopt_extra_get_flag(int fd, int level, int optname, void* optval, int* optlen);

// IP_DONTFRAG (level 0) and IPV6_DONTFRAG (level 41)
long sockopt_extra_set_dontfrag(int fd, int level, const void* optval, int optlen);
long sockopt_extra_get_dontfrag(int fd, int level, void* optval, int* optlen);

// IPV6_USE_MIN_MTU (level 41): send at the 1280-byte minimum MTU by setting Linux's per-socket MTU
long sockopt_extra_set_use_min_mtu(int fd, const void* optval, int optlen);
long sockopt_extra_get_use_min_mtu(int fd, void* optval, int* optlen);

// ICMP6_FILTER (level 58), which Linux does not implement for ping sockets
long sockopt_extra_set_icmp6_filter(int fd, const void* optval, int optlen);
long sockopt_extra_get_icmp6_filter(int fd, void* optval, int* optlen);
int sockopt_extra_icmp6_filter_passes(int fd, int type);

// TCP_CONNECTION_INFO (<netinet/tcp.h>), filled in from Linux's TCP_INFO
long sockopt_extra_get_tcp_connection_info(int fd, void* optval, int* optlen);
// It can only be read: always an error
long sockopt_extra_set_tcp_connection_info(int fd, const void* optval, int optlen);

// Track the program's own IP_PKTINFO separately from the one enabled for IP_RECVIF/IP_RECVDSTADDR.
long sockopt_extra_set_fastopen(int fd, const void* optval, int optlen);
long sockopt_extra_get_fastopen(int fd, void* optval, int* optlen);

// Linux keeps the time of SO_LINGER in seconds: the ticks a program set, given those of the whole seconds
void sockopt_extra_note_linger(int fd, int ticks);
int sockopt_extra_linger(int fd, int ticks);

void sockopt_extra_note_pktinfo(int fd, int on);
int sockopt_extra_recvif(int fd);
int sockopt_extra_recvdst(int fd);
int sockopt_extra_pktinfo_user(int fd);
// An IPv6 socket that bind() made IPv6-only underneath (see bind.c): getsockopt(IPV6_V6ONLY) still says 0, as on Darwin
void sockopt_extra_note_v6only(int fd);
int sockopt_extra_v6only_hidden(int fd);

// SO_REUSEPORT of a Unix socket, which newer Linux kernels refuse. XNU keeps the option for any socket.
long sockopt_extra_set_local_reuseport(int fd, const void* optval, int optlen);
int sockopt_extra_local_reuseport(int fd);

void sockopt_extra_closed(int fd);

#endif // DARLING_NETWORK_SOCKOPT_EXTRA_H
