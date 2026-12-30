/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 Lubos Dolezel */
#include <darling/emulation/xnu_syscall/bsd/helper/network/interface_config.h>

#include <stddef.h>
#include <stdint.h>
#include <sys/errno.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/sockio.h>
#include <net/if.h>
#include <netinet/in.h>
#include <netinet/in_var.h>
#include <netinet6/in6_var.h>
#include <netinet6/nd6.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/common/linux_abi.h>
#include <darling/emulation/common/simple.h>
#include <darling/emulation/conversion/duct_errno.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/conversion/network/ifname.h>
#include <darling/emulation/conversion/network/ifreq.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/xnu_syscall/bsd/impl/ioctl/ioctl.h>
#include <darling/emulation/xnu_syscall/bsd/impl/mman/mman.h>
#include <darling/emulation/xnu_syscall/bsd/impl/time/gettimeofday.h>
#include <darling/emulation/conversion/time/gettimeofday.h>
#include <darling/emulation/xnu_syscall/bsd/impl/unistd/geteuid.h>

extern void* memcpy(void* destination, const void* source, size_t n);

// SIOCPROTOATTACH and its kind are private in xnu's bsd/sys/sockio.h.
#ifndef SIOCPROTOATTACH
#	define SIOCPROTOATTACH _IOWR('i', 80, struct ifreq)
#endif
#ifndef SIOCPROTOATTACH_IN6
#	define SIOCPROTOATTACH_IN6 _IOWR('i', 110, struct in6_aliasreq)
#endif

// <linux/sockios.h>, <linux/if.h>, <linux/netlink.h>, <linux/rtnetlink.h>, <linux/if_addr.h>
enum
{
	HOST_SIOCSIFFLAGS = 0x8914, HOST_SIOCGIFADDR = 0x8915, HOST_SIOCSIFADDR = 0x8916, HOST_SIOCGIFDSTADDR = 0x8917,
	HOST_SIOCSIFDSTADDR = 0x8918, HOST_SIOCSIFBRDADDR = 0x891a, HOST_SIOCSIFNETMASK = 0x891c, HOST_SIOCSIFMTU = 0x8922,
	HOST_IFF_UP = 0x1, HOST_IFF_BROADCAST = 0x2, HOST_IFF_POINTOPOINT = 0x10, HOST_IFF_NOARP = 0x80,
	HOST_AF_INET = 2, HOST_AF_INET6 = 10, HOST_AF_NETLINK = 16,
	HOST_SOCK_RAW_CLOEXEC = 3 | 02000000,
	HOST_REQUEST = 0x1, HOST_ACK = 0x4, HOST_REPLACE = 0x100, HOST_CREATE = 0x400,
	HOST_DUMP = 0x300, HOST_NLMSG_ERROR = 2, HOST_NLMSG_DONE = 3, HOST_NEWADDR = 20, HOST_DELADDR = 21, HOST_GETADDR = 22, HOST_NEWROUTE = 24,
	HOST_IFA_ADDRESS = 1, HOST_IFA_LOCAL = 2, HOST_IFA_BROADCAST = 4, HOST_IFA_CACHEINFO = 6, HOST_IFA_FLAGS = 8,
	HOST_IFA_NODAD = 0x02, HOST_IFA_PERMANENT = 0x80, HOST_IFA_NOPREFIXROUTE = 0x200,
	HOST_RTA_DST = 1, HOST_RTA_OIF = 4, HOST_RTA_PREFSRC = 7,
	HOST_MSG_TRUNC = 0x20, HOST_RT_TABLE_MAIN = 254, HOST_RTPROT_BOOT = 3, HOST_RT_SCOPE_LINK = 253, HOST_RTN_UNICAST = 1,
};

LINUX_ABI_BEGIN
struct host_message
{
	uint32_t length;
	uint16_t type, flags;
	uint32_t sequence, port;
	union
	{
		struct { uint8_t family, prefix, flags, scope; uint32_t index; } address;
		struct { uint8_t family, destination, source, tos, table, protocol, scope, type; uint32_t flags; } route;
		int32_t error;
		unsigned char bytes[300];
	};
};
struct host_netlink_address
{
	uint16_t family, pad;
	uint32_t port, groups;
};
LINUX_ABI_END

void host_network_refused(const char* what)
{
	__simple_kprintf("%s: the host refuses it. Darling must be started with CAP_NET_ADMIN and CAP_NET_RAW in the inheritable "
		"set, as by: setpriv --inh-caps +net_admin,+net_raw", what);
}

static void add_attribute(struct host_message* message, int type, const void* data, unsigned int size)
{
	unsigned char* at = (unsigned char*) message + message->length;
	const uint16_t header[2] = { (uint16_t) (4 + size), (uint16_t) type };
	memcpy(at, header, 4);
	memcpy(at + 4, data, size);
	message->length += 4 + ((size + 3) & ~3u);
}

// Sends one request to the host's kernel and returns its answer, a BSD error or 0.
static int host_request(struct host_message* message)
{
	const struct host_netlink_address kernel = { .family = HOST_AF_NETLINK };
	struct host_message answer;
	long ret = LINUX_SYSCALL(__NR_socket, HOST_AF_NETLINK, HOST_SOCK_RAW_CLOEXEC, 0);

	if (ret < 0)
		return errno_linux_to_bsd(ret);
	const int fd = ret;
	message->flags |= HOST_REQUEST | HOST_ACK;
	ret = LINUX_SYSCALL(__NR_sendto, fd, message, message->length, 0, &kernel, sizeof(kernel));
	if (ret >= 0)
	{
		do
			ret = LINUX_SYSCALL(__NR_recvfrom, fd, &answer, sizeof(answer), 0, NULL, NULL);
		while (ret == -LINUX_EINTR);
	}
	LINUX_SYSCALL(__NR_close, fd);
	if (ret >= 0)
		ret = ret >= 20 && answer.type == HOST_NLMSG_ERROR ? answer.error : -LINUX_EIO;
	if (ret == -LINUX_EPERM)
		host_network_refused("network interface settings");
	return ret < 0 ? errno_linux_to_bsd(ret) : 0;
}

long host_addresses(int family, char* buffer, unsigned long capacity)
{
	const struct host_netlink_address kernel = { .family = HOST_AF_NETLINK };
	struct host_message message = { .length = 24, .type = HOST_GETADDR, .flags = HOST_REQUEST | HOST_DUMP, .sequence = 1 };
	unsigned long size = 0;
	long ret = LINUX_SYSCALL(__NR_socket, HOST_AF_NETLINK, HOST_SOCK_RAW_CLOEXEC, 0);

	if (ret < 0)
		return errno_linux_to_bsd(ret);
	const int fd = ret;
	message.address.family = family == AF_INET ? HOST_AF_INET : HOST_AF_INET6;
	ret = LINUX_SYSCALL(__NR_sendto, fd, &message, message.length, 0, &kernel, sizeof(kernel));
	while (ret >= 0)
	{
		ret = LINUX_SYSCALL(__NR_recvfrom, fd, buffer + size, capacity - size, HOST_MSG_TRUNC, NULL, NULL);
		if (ret == -LINUX_EINTR)
		{
			ret = 0;
			continue;
		}
		if (ret < 0)
			break;
		if ((unsigned long) ret > capacity - size)
		{
			ret = -LINUX_EOVERFLOW;
			break;
		}
		const struct host_message* first = (const struct host_message*) (buffer + size);
		if (ret < 16 || first->type == HOST_NLMSG_ERROR)
		{
			ret = ret < 20 || first->error == 0 ? -LINUX_EIO : first->error;
			break;
		}
		// the end can be a message of its own or the last one of a full answer
		int done = 0;
		for (long at = 0; at + 16 <= ret;)
		{
			const struct host_message* part = (const struct host_message*) (buffer + size + at);
			done |= part->type == HOST_NLMSG_DONE;
			if (part->length < 16)
				break;
			at += (part->length + 3) & ~3u;
		}
		size += (ret + 3) & ~3l;
		if (done)
			break;
	}
	LINUX_SYSCALL(__NR_close, fd);
	return ret < 0 ? errno_linux_to_bsd(ret) : (long) size;
}

int host_next_address(const char* buffer, long size, long* at, struct host_address* address)
{
	while (*at + 24 <= size)
	{
		const struct host_message* message = (const struct host_message*) (buffer + *at);
		if (message->length < 16 || *at + message->length > size)
			return 0;
		const long end = *at + message->length;
		long item = *at + 24;
		*at += (message->length + 3) & ~3u;
		if (message->type != HOST_NEWADDR)
			continue;

		__builtin_memset(address, 0, sizeof(*address));
		address->index = message->address.index;
		address->prefix = message->address.prefix;
		address->valid = address->preferred = 0xffffffff;
		const unsigned int length = message->address.family == HOST_AF_INET ? 4 : 16;
		int has_local = 0;
		while (item + 4 <= end)
		{
			uint16_t header[2];
			memcpy(header, buffer + item, 4);
			if (header[0] < 4 || item + header[0] > end)
				break;
			const char* data = buffer + item + 4;
			const unsigned int data_length = header[0] - 4;
			if (header[1] == HOST_IFA_ADDRESS && data_length == length)
				memcpy(address->other, data, length);
			else if (header[1] == HOST_IFA_LOCAL && data_length == length)
			{
				memcpy(address->local, data, length);
				has_local = 1;
			}
			else if (header[1] == HOST_IFA_BROADCAST && data_length == length)
				memcpy(address->broadcast, data, length);
			else if (header[1] == HOST_IFA_CACHEINFO && data_length >= 8)
			{
				memcpy(&address->preferred, data, 4);
				memcpy(&address->valid, data + 4, 4);
			}
			item += (header[0] + 3) & ~3;
		}
		if (!has_local)
			memcpy(address->local, address->other, length);
		return 1;
	}
	return 0;
}

struct interface
{
	struct linux_ifreq request; // with the name
	uint32_t index;
	unsigned int flags;
};

static int host_ioctl(int fd, unsigned int request, void* argument)
{
	int ret = __real_ioctl(fd, request, argument);
	// xnu's ifioctl() has ENXIO for an interface that does not exist
	return ret == -ENODEV ? -ENXIO : ret;
}

static int find_interface(int fd, const char* name, struct interface* found)
{
	__builtin_memset(found, 0, sizeof(*found));
	interface_name_to_host(found->request.lifr_name, name);
	int ret = host_ioctl(fd, LINUX_SIOCGIFFLAGS, &found->request);
	if (ret < 0)
		return ret;
	found->flags = (unsigned short) found->request.lifr_flags;
	ret = host_ioctl(fd, LINUX_SIOCGIFINDEX, &found->request);
	found->index = found->request.lifr_ifindex;
	return ret < 0 ? ret : 0;
}

static unsigned int mask_length(const void* mask, unsigned int size)
{
	const unsigned char* bytes = mask;
	unsigned int length = 0;
	while (length < size * 8 && (bytes[length / 8] & (0x80 >> (length % 8))))
		length++;
	return length;
}

// the mask of the address's class, which in_ifinit() takes if there is none
static unsigned int class_length(uint32_t address)
{
	const unsigned char first = ((const unsigned char*) &address)[0];
	return first < 128 ? 8 : first < 192 ? 16 : 24;
}

static int set_flags(int fd, struct interface* interface, const struct ifreq* request)
{
	unsigned int flags = interface->flags & ~(HOST_IFF_UP | HOST_IFF_NOARP);
	if (request->ifr_flags & IFF_UP)
		flags |= HOST_IFF_UP;
	if (request->ifr_flags & IFF_NOARP)
		flags |= HOST_IFF_NOARP;
	if (flags == interface->flags)
		return 0;
	interface->request.lifr_flags = flags;
	return host_ioctl(fd, HOST_SIOCSIFFLAGS, &interface->request);
}

static int get_address(int fd, struct interface* interface, unsigned int host_command, struct ifreq* request)
{
	int ret = host_ioctl(fd, host_command, &interface->request);
	if (ret < 0)
		return ret;
	__builtin_memset(&request->ifr_addr, 0, sizeof(request->ifr_addr));
	request->ifr_addr.sa_len = sizeof(struct sockaddr_in);
	request->ifr_addr.sa_family = AF_INET;
	memcpy(request->ifr_addr.sa_data, interface->request.lifr_addr.sa_data, 6);
	return 0;
}

static int set_address(int fd, struct interface* interface, unsigned int host_command, const struct ifreq* request)
{
	__builtin_memset(&interface->request.lifr_addr, 0, sizeof(interface->request.lifr_addr));
	interface->request.lifr_addr.sa_family = HOST_AF_INET;
	memcpy(interface->request.lifr_addr.sa_data, request->ifr_addr.sa_data, 6);
	return host_ioctl(fd, host_command, &interface->request);
}

static int add_ipv4(const struct interface* interface, const struct in_aliasreq* request)
{
	struct host_message message = { .length = 24, .type = HOST_NEWADDR, .flags = HOST_CREATE | HOST_REPLACE, .sequence = 1 };
	const uint32_t address = request->ifra_addr.sin_addr.s_addr;
	const uint32_t other = request->ifra_dstaddr.sin_len ? request->ifra_dstaddr.sin_addr.s_addr : 0;
	const int has_peer = (interface->flags & HOST_IFF_POINTOPOINT) && other && other != address;
	uint32_t flags = HOST_IFA_PERMANENT;

	if (request->ifra_addr.sin_family != AF_INET && request->ifra_addr.sin_family != AF_UNSPEC)
		return -EAFNOSUPPORT;
	message.address.family = HOST_AF_INET;
	message.address.prefix = request->ifra_mask.sin_len ? mask_length(&request->ifra_mask.sin_addr, 4) : class_length(address);
	message.address.index = interface->index;
	add_attribute(&message, HOST_IFA_LOCAL, &address, 4);
	add_attribute(&message, HOST_IFA_ADDRESS, has_peer ? &other : &address, 4);
	if ((interface->flags & HOST_IFF_BROADCAST) && other)
		add_attribute(&message, HOST_IFA_BROADCAST, &other, 4);
	// On a point-to-point interface the mask makes no route; the one to the other end is a host route (in_ifinit()).
	if (interface->flags & HOST_IFF_POINTOPOINT)
		flags |= HOST_IFA_NOPREFIXROUTE;
	add_attribute(&message, HOST_IFA_FLAGS, &flags, 4);
	int ret = host_request(&message);
	if (ret < 0 || !has_peer || !(interface->flags & HOST_IFF_UP))
		return ret;

	struct host_message route = { .length = 28, .type = HOST_NEWROUTE, .flags = HOST_CREATE | HOST_REPLACE, .sequence = 1 };
	route.route.family = HOST_AF_INET;
	route.route.destination = 32;
	route.route.table = HOST_RT_TABLE_MAIN;
	route.route.protocol = HOST_RTPROT_BOOT;
	route.route.scope = HOST_RT_SCOPE_LINK;
	route.route.type = HOST_RTN_UNICAST;
	add_attribute(&route, HOST_RTA_DST, &other, 4);
	add_attribute(&route, HOST_RTA_OIF, &interface->index, 4);
	add_attribute(&route, HOST_RTA_PREFSRC, &address, 4);
	return host_request(&route);
}

static int delete_ipv4(int fd, struct interface* interface, const struct ifreq* request)
{
	struct host_message message = { .length = 24, .type = HOST_DELADDR, .sequence = 1 };
	uint32_t address;

	if (request->ifr_addr.sa_family == AF_INET)
		memcpy(&address, request->ifr_addr.sa_data + 2, 4);
	else
	{
		int ret = host_ioctl(fd, HOST_SIOCGIFADDR, &interface->request); // the first one
		if (ret < 0)
			return ret;
		memcpy(&address, interface->request.lifr_addr.sa_data + 2, 4);
	}
	message.address.family = HOST_AF_INET;
	message.address.index = interface->index;
	add_attribute(&message, HOST_IFA_LOCAL, &address, 4);
	return host_request(&message);
}

// KAME's zone in the second 16 bits of a link-local address is not a part of it for the host.
static void plain_ipv6(unsigned char out[16], const struct sockaddr_in6* address)
{
	memcpy(out, &address->sin6_addr, 16);
	if (out[0] == 0xfe && (out[1] & 0xc0) == 0x80)
		out[2] = out[3] = 0;
}

static int add_ipv6(const struct interface* interface, const struct in6_aliasreq* request)
{
	struct host_message message = { .length = 24, .type = HOST_NEWADDR, .flags = HOST_CREATE | HOST_REPLACE, .sequence = 1 };
	unsigned char address[16], other[16];
	static const unsigned char none[16];
	uint32_t flags = 0;
	uint32_t lifetime[4] = { request->ifra_lifetime.ia6t_pltime, request->ifra_lifetime.ia6t_vltime, 0, 0 };

	if (request->ifra_addr.sin6_family != AF_INET6)
		return -EAFNOSUPPORT;
	plain_ipv6(address, &request->ifra_addr);
	plain_ipv6(other, &request->ifra_dstaddr);
	message.address.family = HOST_AF_INET6;
	message.address.prefix = request->ifra_prefixmask.sin6_len ? mask_length(&request->ifra_prefixmask.sin6_addr, 16) : 128;
	message.address.index = interface->index;
	const int has_peer = (interface->flags & HOST_IFF_POINTOPOINT) && request->ifra_dstaddr.sin6_family == AF_INET6 &&
		__builtin_memcmp(other, none, 16) != 0 && __builtin_memcmp(other, address, 16) != 0;
	add_attribute(&message, HOST_IFA_LOCAL, address, 16);
	add_attribute(&message, HOST_IFA_ADDRESS, has_peer ? other : address, 16);
	if ((request->ifra_flags & IN6_IFF_NODAD) || (interface->flags & HOST_IFF_POINTOPOINT))
		flags |= HOST_IFA_NODAD;
	add_attribute(&message, HOST_IFA_FLAGS, &flags, 4);
	add_attribute(&message, HOST_IFA_CACHEINFO, lifetime, sizeof(lifetime));
	return host_request(&message);
}

static int find_ipv6(uint32_t index, const unsigned char address[16], struct host_address* found)
{
	char* buffer = sys_mmap(NULL, HOST_ADDRESSES_MAX, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
	if ((unsigned long) buffer > -4096ul)
		return -ENOMEM;
	long size = host_addresses(AF_INET6, buffer, HOST_ADDRESSES_MAX), at = 0;
	int ret = size < 0 ? size : -EADDRNOTAVAIL;
	while (ret == -EADDRNOTAVAIL && host_next_address(buffer, size, &at, found))
	{
		if (found->index == index && __builtin_memcmp(found->local, address, 16) == 0)
			ret = 0;
	}
	sys_munmap(buffer, HOST_ADDRESSES_MAX);
	return ret;
}

// in6ifa_getlifetime() of xnu: a lifetime in seconds from now, and when it ends as a calendar time, 0 for never
static int get_ipv6_lifetime(const struct interface* interface, struct in6_ifreq* request)
{
	struct host_address found;
	unsigned char address[16];
	struct bsd_timeval now = { 0 };

	plain_ipv6(address, &request->ifr_ifru.ifru_addr);
	int ret = find_ipv6(interface->index, address, &found);
	if (ret < 0)
		return ret;
	sys_gettimeofday(&now, NULL, NULL);
	__builtin_memset(&request->ifr_ifru, 0, sizeof(request->ifr_ifru));
	struct in6_addrlifetime* lifetime = &request->ifr_ifru.ifru_lifetime;
	lifetime->ia6t_vltime = found.valid;
	lifetime->ia6t_pltime = found.preferred;
	lifetime->ia6t_expire = found.valid == ND6_INFINITE_LIFETIME ? 0 : now.tv_sec + found.valid;
	lifetime->ia6t_preferred = found.preferred == ND6_INFINITE_LIFETIME ? 0 : now.tv_sec + found.preferred;
	return 0;
}

static int delete_ipv6(const struct interface* interface, const struct in6_ifreq* request)
{
	struct host_message message = { .length = 24, .type = HOST_DELADDR, .sequence = 1 };
	unsigned char address[16];

	plain_ipv6(address, &request->ifr_ifru.ifru_addr);
	struct host_address found;
	int ret = find_ipv6(interface->index, address, &found);
	if (ret < 0)
		return ret;
	message.address.family = HOST_AF_INET6;
	message.address.prefix = found.prefix;
	message.address.index = interface->index;
	add_attribute(&message, HOST_IFA_LOCAL, address, 16);
	return host_request(&message);
}

int interface_config_ioctl(int fd, unsigned int cmd, void* argument, int* result)
{
	struct interface interface;
	int changes = 1;

	switch (cmd)
	{
		case SIOCGIFADDR:
		case SIOCGIFDSTADDR:
		case SIOCGIFBRDADDR:
		case SIOCGIFNETMASK:
		case SIOCGIFALIFETIME_IN6:
			changes = 0;
			break;
		case SIOCSIFFLAGS:
		case SIOCSIFMTU:
		case SIOCSIFADDR:
		case SIOCSIFDSTADDR:
		case SIOCSIFBRDADDR:
		case SIOCSIFNETMASK:
		case SIOCAIFADDR:
		case SIOCDIFADDR:
		case SIOCAIFADDR_IN6:
		case SIOCDIFADDR_IN6:
		case SIOCPROTOATTACH:
		case SIOCPROTOATTACH_IN6:
			break;
		default:
			return 0;
	}
	if (argument == NULL)
		*result = -EFAULT;
	else
		*result = find_interface(fd, argument, &interface);
	if (*result < 0)
		return 1;
	if (changes && sys_geteuid() != 0)
	{
		*result = -EPERM;
		return 1;
	}

	switch (cmd)
	{
		case SIOCGIFADDR:
			*result = get_address(fd, &interface, HOST_SIOCGIFADDR, argument);
			break;
		case SIOCGIFDSTADDR:
			*result = interface.flags & HOST_IFF_POINTOPOINT ? get_address(fd, &interface, HOST_SIOCGIFDSTADDR, argument) : -EINVAL;
			break;
		case SIOCGIFBRDADDR:
			*result = interface.flags & HOST_IFF_BROADCAST ? get_address(fd, &interface, LINUX_SIOCGIFBRDADDR, argument) : -EINVAL;
			break;
		case SIOCGIFNETMASK:
			*result = get_address(fd, &interface, LINUX_SIOCGIFNETMASK, argument);
			break;
		case SIOCGIFALIFETIME_IN6:
			*result = get_ipv6_lifetime(&interface, argument);
			break;
		case SIOCSIFFLAGS:
			*result = set_flags(fd, &interface, argument);
			break;
		case SIOCSIFMTU:
			interface.request.lifr_mtu = ((const struct ifreq*) argument)->ifr_mtu;
			*result = host_ioctl(fd, HOST_SIOCSIFMTU, &interface.request);
			break;
		case SIOCSIFADDR:
			*result = set_address(fd, &interface, HOST_SIOCSIFADDR, argument);
			break;
		case SIOCSIFDSTADDR:
			*result = interface.flags & HOST_IFF_POINTOPOINT ? set_address(fd, &interface, HOST_SIOCSIFDSTADDR, argument) : -EINVAL;
			break;
		case SIOCSIFBRDADDR:
			*result = interface.flags & HOST_IFF_BROADCAST ? set_address(fd, &interface, HOST_SIOCSIFBRDADDR, argument) : -EINVAL;
			break;
		case SIOCSIFNETMASK:
			*result = set_address(fd, &interface, HOST_SIOCSIFNETMASK, argument);
			break;
		case SIOCAIFADDR:
			*result = add_ipv4(&interface, argument);
			break;
		case SIOCDIFADDR:
			*result = delete_ipv4(fd, &interface, argument);
			break;
		case SIOCAIFADDR_IN6:
			*result = add_ipv6(&interface, argument);
			break;
		case SIOCDIFADDR_IN6:
			*result = delete_ipv6(&interface, argument);
			break;
		default: // the host's interfaces have both protocols from the start
			*result = 0;
			break;
	}
	if (*result == -EPERM)
		host_network_refused(interface.request.lifr_name);
	return 1;
}
