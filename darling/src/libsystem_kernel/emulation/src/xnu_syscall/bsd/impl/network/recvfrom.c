#include <darling/emulation/xnu_syscall/bsd/impl/network/recvfrom.h>

#include <stddef.h>
#include <sys/uio.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/conversion/network/duct.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/xnu_syscall/bsd/impl/network/socket.h>
#include <darling/emulation/xnu_syscall/bsd/helper/network/duct.h>
#include <darling/emulation/xnu_syscall/bsd/helper/network/icmp_socket.h>
#include <darling/emulation/xnu_syscall/bsd/helper/bsdthread/cancelable.h>

extern void *memcpy(void *dest, const void *src, __SIZE_TYPE__ n);

static long sys_recvfrom_common(int fd, void* buf, unsigned long len,
		int flags, void* from, int* socklen, bool cancelable);

long sys_recvfrom(int fd, void* buf, unsigned long len,
		int flags, void* from, int* socklen)
{
	CANCELATION_POINT();
	return sys_recvfrom_common(fd, buf, len, flags, from, socklen, true);
}

long sys_recvfrom_nocancel(int fd, void* buf, unsigned long len,
		int flags, void* from, int* socklen)
{
	return sys_recvfrom_common(fd, buf, len, flags, from, socklen, false);
}

static long sys_recvfrom_common(int fd, void* buf, unsigned long len,
		int flags, void* from, int* socklen, bool cancelable)
{
	int ret, linux_flags;
	int capacity = (from != NULL && socklen != NULL) ? *socklen : 0;
	char local[SOCKADDR_FIXUP_LINUX_MAX];
	void* address = socklen != NULL ? sockaddr_fixup_receive_buffer(from, capacity, local) : from;
	int length = address == local ? (int) sizeof(local) : capacity;
	int* linux_socklen = socklen != NULL ? &length : NULL;

	if (icmp_socket_is(fd))
	{
		struct iovec iov = { buf, len };
		struct bsd_msghdr msg = { .msg_name = from, .msg_namelen = capacity, .msg_iov = &iov, .msg_iovlen = 1 };
		long received = icmp_socket_recvmsg(fd, &msg, flags, cancelable);
		if (received >= 0 && socklen != NULL)
			*socklen = msg.msg_namelen;
		return received;
	}

	linux_flags = msgflags_bsd_to_linux(flags);

	do
#ifdef __NR_socketcall
		ret = LINUX_SOCKETCALL_C(cancelable, LINUX_SYS_RECVFROM, fd, buf, len,
				linux_flags, address, linux_socklen);
#else
		ret = LINUX_SYSCALL_C(cancelable, __NR_recvfrom, fd, buf, len, linux_flags, address, linux_socklen);
#endif
	while (local_stream_was_reset(fd, ret));
	if (datagram_read_side_is_shut(fd, ret))
		ret = length = 0;

	if (ret < 0)
		ret = errno_linux_to_bsd(ret);
	else if (from != NULL && socklen != NULL)
		*socklen = sockaddr_fixup_from_linux((struct sockaddr_fixup*) from, address, length, capacity);

	return ret;
}
