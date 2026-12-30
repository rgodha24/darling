#include <darling/emulation/xnu_syscall/bsd/helper/network/icmp_socket.h>

#include <stddef.h>
#include <stdint.h>
#include <sys/errno.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <netinet/in.h>
#include <netinet/ip.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/iovec.h>
#include <darling/emulation/conversion/network/duct.h>
#include <darling/emulation/conversion/network/getsockopt.h>
#include <darling/emulation/xnu_syscall/bsd/impl/network/bind.h>
#include <darling/emulation/xnu_syscall/bsd/impl/network/getsockname.h>
#include <darling/emulation/xnu_syscall/bsd/impl/network/recvmsg.h>
#include <darling/emulation/xnu_syscall/bsd/impl/network/setsockopt.h>

extern void* memcpy(void* dest, const void* src, __SIZE_TYPE__ n);
extern void* memset(void* dest, int c, __SIZE_TYPE__ n);
extern void* malloc(__SIZE_TYPE__ size);
extern void free(void* ptr);

#define MAX_FDS 8192
#define BSD_IP_STRIPHDR 23
#define ECHO_HEADER 8 // type, code, checksum (2), identifier (2), sequence number (2)
#define ICMP4_ECHOREPLY 0
#define ICMP4_ECHO 8
#define ICMP6_ECHO 128
#define ICMP6_ECHOREPLY 129

enum
{
	IS_V4 = 1,
	IS_V6 = 2,
	// the program's own settings
	STRIP_HEADER = 4,
	WANTS_TTL = 8,
	WANTS_PKTINFO = 16,
};

static unsigned char sockets[MAX_FDS];

// The last echo requests: which identifier the program gave the one that Linux sent with `sent_id`.
// Requests of other descriptors of the same socket count too, so they are found by that and not by the descriptor.
#define REQUESTS 1024
static struct request
{
	uint32_t address; // of the destination, see fold_address()
	uint16_t sent_id, sequence, id;
	uint16_t used;
} requests[REQUESTS];
static unsigned int next_request;

static unsigned char kind(int fd)
{
	return fd >= 0 && fd < MAX_FDS ? __atomic_load_n(&sockets[fd], __ATOMIC_RELAXED) : 0;
}

bool icmp_socket_is(int fd)
{
	return kind(fd) != 0;
}

void icmp_socket_created(int fd, int domain, int type, int protocol)
{
	if (fd < 0 || fd >= MAX_FDS || type != SOCK_DGRAM)
		return;
	if (domain == PF_INET6 && protocol == IPPROTO_ICMPV6)
		sockets[fd] = IS_V6;
	else if (domain == PF_INET && protocol == IPPROTO_ICMP)
	{
		// the header that the program gets has these two
		const int on = 1;
		sys_setsockopt(fd, IPPROTO_IP, BSD_IP_RECVTTL, &on, sizeof(on));
		sys_setsockopt(fd, IPPROTO_IP, BSD_IP_RECVPKTINFO, &on, sizeof(on));
		sockets[fd] = IS_V4;
	}
}

void icmp_socket_dup(int oldfd, int newfd)
{
	if (oldfd != newfd && newfd >= 0 && newfd < MAX_FDS)
		sockets[newfd] = kind(oldfd);
}

void icmp_socket_closed(int fd)
{
	if (kind(fd))
		sockets[fd] = 0;
}

static int option_flag(int fd, int level, int optname)
{
	if (level != IPPROTO_IP || !(kind(fd) & IS_V4))
		return 0;
	return optname == BSD_IP_STRIPHDR ? STRIP_HEADER : optname == BSD_IP_RECVTTL ? WANTS_TTL :
		optname == BSD_IP_RECVPKTINFO ? WANTS_PKTINFO : 0;
}

bool icmp_socket_setsockopt(int fd, int level, int optname, const void* optval, int optlen, long* result)
{
	const int flag = option_flag(fd, level, optname);
	if (!flag)
		return false;
	if (optlen < (int)sizeof(int))
		*result = -EINVAL;
	else if (optval == NULL)
		*result = -EFAULT;
	else
	{
		if (*(const int*)optval)
			sockets[fd] |= flag;
		else
			sockets[fd] &= ~flag;
		*result = 0;
	}
	return true;
}

bool icmp_socket_getsockopt(int fd, int level, int optname, void* optval, int* optlen, long* result)
{
	const int flag = option_flag(fd, level, optname);
	if (!flag)
		return false;
	const int value = (sockets[fd] & flag) != 0;
	if (optlen == NULL || (optval == NULL && *optlen != 0))
		*result = -EFAULT;
	else
	{
		if (*optlen < 0 || *optlen > (int)sizeof(value))
			*optlen = sizeof(value);
		memcpy(optval, &value, *optlen);
		*result = 0;
	}
	return true;
}

// Copies between a buffer and the bytes from `offset` on of a vector. Returns how many there were
static size_t copy_vector(const struct iovec* iov, int count, size_t offset, void* buffer, size_t length, bool to_vector)
{
	size_t done = 0;
	for (int i = 0; i < count && done < length; i++)
	{
		if (offset >= iov[i].iov_len)
		{
			offset -= iov[i].iov_len;
			continue;
		}
		size_t part = iov[i].iov_len - offset;
		if (part > length - done)
			part = length - done;
		char* at = (char*)iov[i].iov_base + offset;
		if (to_vector)
			memcpy(at, (char*)buffer + done, part);
		else
			memcpy((char*)buffer + done, at, part);
		done += part;
		offset = 0;
	}
	return done;
}

static uint16_t get16(const unsigned char* bytes)
{
	return (uint16_t)(bytes[0] << 8 | bytes[1]);
}

static void put16(unsigned char* bytes, uint16_t value)
{
	bytes[0] = value >> 8;
	bytes[1] = (unsigned char)value;
}

static uint32_t fold_address(const void* name, int namelen)
{
	uint32_t words[4] = { 0 };
	if (name != NULL && namelen >= (int)sizeof(struct sockaddr_in) && ((const struct sockaddr*)name)->sa_family == AF_INET)
		memcpy(words, &((const struct sockaddr_in*)name)->sin_addr, 4);
	else if (name != NULL && namelen >= (int)sizeof(struct sockaddr_in6) - 4 &&
		((const struct sockaddr*)name)->sa_family == AF_INET6)
		memcpy(words, &((const struct sockaddr_in6*)name)->sin6_addr, 16);
	return words[0] ^ words[1] ^ words[2] ^ words[3];
}

// The identifier Linux uses for this socket, which is its port number, or 0. A socket gets one when it is bound
static uint16_t linux_id(int fd, bool v6)
{
	for (int attempt = 0; attempt < 2; attempt++)
	{
		union
		{
			struct sockaddr_in v4;
			struct sockaddr_in6 v6;
		} own;
		int length = sizeof(own);
		memset(&own, 0, sizeof(own));
		if (sys_getsockname(fd, &own, &length) < 0)
			return 0;
		const uint16_t port = v6 ? own.v6.sin6_port : own.v4.sin_port;
		if (port != 0)
			return get16((const unsigned char*)&port);
		// Linux would do the same when it sends, but then the answer can be there before we know the identifier
		if (attempt == 0 && sys_bind(fd, &own, length) < 0)
			return 0;
	}
	return 0;
}

void icmp_socket_sending(int fd, const struct iovec* iov, int iovlen, const void* name, int namelen)
{
	unsigned char header[ECHO_HEADER];
	const bool v6 = kind(fd) & IS_V6;
	if (copy_vector(iov, iovlen, 0, header, sizeof(header), false) < sizeof(header) ||
		header[0] != (v6 ? ICMP6_ECHO : ICMP4_ECHO))
		return;
	const uint16_t sent_id = linux_id(fd, v6);
	if (sent_id == 0)
		return;
	struct request* request = &requests[__atomic_fetch_add(&next_request, 1, __ATOMIC_RELAXED) % REQUESTS];
	__atomic_store_n(&request->used, 0, __ATOMIC_RELEASE);
	request->address = fold_address(name, namelen);
	request->sent_id = sent_id;
	request->id = get16(header + 4);
	request->sequence = get16(header + 6);
	__atomic_store_n(&request->used, 1, __ATOMIC_RELEASE);
}

// Puts the program's identifier into an echo reply and corrects the checksum (RFC 1624)
static bool restore_id(unsigned char* header, uint32_t from)
{
	const uint16_t sent_id = get16(header + 4), sequence = get16(header + 6);
	const unsigned int newest = __atomic_load_n(&next_request, __ATOMIC_ACQUIRE);
	const struct request* found = NULL;
	for (unsigned int age = 1; age <= REQUESTS; age++)
	{
		const struct request* request = &requests[(newest - age) % REQUESTS];
		if (!__atomic_load_n(&request->used, __ATOMIC_ACQUIRE) || request->sent_id != sent_id || request->sequence != sequence)
			continue;
		// a request to a broadcast address, or on a connected socket, is answered by an address that is not in it
		if (found == NULL)
			found = request;
		if (request->address == from)
		{
			found = request;
			break;
		}
	}
	if (found == NULL)
		return false;
	uint32_t sum = (uint16_t)~get16(header + 2) + (uint16_t)~sent_id + found->id;
	sum = (sum & 0xffff) + (sum >> 16);
	sum = (sum & 0xffff) + (sum >> 16);
	put16(header + 2, (uint16_t)~sum);
	put16(header + 4, found->id);
	return true;
}

long icmp_socket_recvmsg(int fd, struct bsd_msghdr* msg, int flags, bool cancelable)
{
	const unsigned char socket = kind(fd);
	const size_t skip = (socket & IS_V4) && !(socket & STRIP_HEADER) ? sizeof(struct ip) : 0;
	char control[1024] __attribute__((aligned(8)));
	struct sockaddr_in6 name;
	struct iovec stack[16], *iov = stack;
	size_t space = 0;

	if (msg->msg_iovlen < 0 || msg->msg_iovlen > LINUX_UIO_MAXIOV)
		return -EMSGSIZE;
	if (msg->msg_iovlen > sizeof(stack) / sizeof(stack[0]) && (iov = malloc(msg->msg_iovlen * sizeof(*iov))) == NULL)
		return -ENOMEM;

	// the message goes behind the room for the header
	size_t left = skip;
	for (int i = 0; i < msg->msg_iovlen; i++)
	{
		const size_t part = msg->msg_iov[i].iov_len < left ? msg->msg_iov[i].iov_len : left;
		iov[i].iov_base = (char*)msg->msg_iov[i].iov_base + part;
		iov[i].iov_len = msg->msg_iov[i].iov_len - part;
		left -= part;
		space += msg->msg_iov[i].iov_len;
	}

	struct bsd_msghdr inner;
	long received;
	for (;;)
	{
		memset(&inner, 0, sizeof(inner));
		memset(&name, 0, sizeof(name));
		inner.msg_name = &name;
		inner.msg_namelen = sizeof(name);
		inner.msg_iov = iov;
		inner.msg_iovlen = msg->msg_iovlen;
		inner.msg_control = control;
		inner.msg_controllen = sizeof(control);
		received = recvmsg_plain(fd, &inner, flags, cancelable);
		if (received < 0)
			break;
		if (socket & IS_V6)
		{
			unsigned char type;
			if (received >= 1 && copy_vector(msg->msg_iov, msg->msg_iovlen, skip, &type, 1, false) == 1 &&
				!sockopt_extra_icmp6_filter_passes(fd, type))
			{
				if (flags & MSG_PEEK)
				{
					// MSG_PEEK would leave the blocked message at the head of the queue forever.
					char discard;
					struct iovec discard_iov = { &discard, 1 };
					struct bsd_msghdr discard_msg;
					memset(&discard_msg, 0, sizeof(discard_msg));
					discard_msg.msg_iov = &discard_iov;
					discard_msg.msg_iovlen = 1;
					recvmsg_plain(fd, &discard_msg, (flags & ~MSG_PEEK) | MSG_DONTWAIT, cancelable);
				}
				continue;
			}
		}
		break;
	}
	if (iov != stack)
		free(iov);
	if (received < 0)
		return received;

	unsigned char header[ECHO_HEADER];
	if (copy_vector(msg->msg_iov, msg->msg_iovlen, skip, header, sizeof(header), false) == sizeof(header) &&
		received >= sizeof(header) && header[0] == (socket & IS_V6 ? ICMP6_ECHOREPLY : ICMP4_ECHOREPLY) &&
		restore_id(header, fold_address(&name, inner.msg_namelen)))
		copy_vector(msg->msg_iov, msg->msg_iovlen, skip, header, sizeof(header), true);

	struct ip ip;
	memset(&ip, 0, sizeof(ip));
	ip.ip_v = 4;
	ip.ip_hl = sizeof(ip) >> 2;
	ip.ip_len = (unsigned short)received;
	ip.ip_p = IPPROTO_ICMP;
	ip.ip_src = ((struct sockaddr_in*)&name)->sin_addr;

	msg->msg_flags = inner.msg_flags;
	size_t used = 0;
	for (size_t at = 0; at + sizeof(struct cmsghdr) <= inner.msg_controllen;)
	{
		const struct cmsghdr* cmsg = (const struct cmsghdr*)(control + at);
		const size_t length = (cmsg->cmsg_len + 3) & ~(size_t)3;
		if (cmsg->cmsg_len < sizeof(*cmsg) || at + cmsg->cmsg_len > inner.msg_controllen)
			break;
		at += length;
		if ((socket & IS_V4) && cmsg->cmsg_level == IPPROTO_IP && cmsg->cmsg_type == BSD_IP_RECVTTL)
		{
			ip.ip_ttl = *(const unsigned char*)(cmsg + 1);
			if (!(socket & WANTS_TTL))
				continue;
		}
		else if ((socket & IS_V4) && cmsg->cmsg_level == IPPROTO_IP && cmsg->cmsg_type == BSD_IP_RECVPKTINFO)
		{
			ip.ip_dst = ((const struct in_pktinfo*)(cmsg + 1))->ipi_addr;
			if (!(socket & WANTS_PKTINFO))
				continue;
		}
		if (msg->msg_control == NULL || msg->msg_controllen - used < length)
		{
			msg->msg_flags |= msg->msg_control != NULL ? MSG_CTRUNC : 0;
			continue;
		}
		memcpy((char*)msg->msg_control + used, cmsg, length);
		used += length;
	}
	msg->msg_controllen = used;

	if (msg->msg_name != NULL)
	{
		const int length = inner.msg_namelen < msg->msg_namelen ? inner.msg_namelen : msg->msg_namelen;
		memcpy(msg->msg_name, &name, length);
		msg->msg_namelen = inner.msg_namelen;
	}
	else
		msg->msg_namelen = 0;

	if (skip != 0 && copy_vector(msg->msg_iov, msg->msg_iovlen, 0, &ip, sizeof(ip), true) < sizeof(ip))
	{
		msg->msg_flags |= MSG_TRUNC;
		return space;
	}
	return skip + received;
}
