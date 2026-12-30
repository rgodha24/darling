#include <darling/emulation/xnu_syscall/bsd/impl/network/bind.h>

#include <sys/errno.h>
#include <sys/socket.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/common/simple.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/conversion/duct_errno.h>
#include <darling/emulation/conversion/fcntl/open.h>
#include <darling/emulation/conversion/network/duct.h>
#include <darling/emulation/conversion/network/getsockopt.h>
#include <darling/emulation/xnu_syscall/bsd/impl/network/setsockopt.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/xnu_syscall/bsd/helper/network/duct.h>
#include <darling/emulation/xnu_syscall/bsd/helper/network/sockopt_extra.h>

extern void *memcpy(void *dest, const void *src, __SIZE_TYPE__ n);
extern __SIZE_TYPE__ strlen(const char* src);
extern char* strcpy(char* dest, const char* src);
extern char *strncpy(char *dest, const char *src, __SIZE_TYPE__ n);

// Must be included after strncpy
#include <darling/emulation/linux_premigration/vchroot_expand.h>
#include <darling/emulation/common/bsdthread/per_thread_wd.h>

static long linux_bind(int fd, const void* addr, int len)
{
#ifdef __NR_socketcall
	return LINUX_SOCKETCALL(LINUX_SYS_BIND, fd, addr, len);
#else
	return LINUX_SYSCALL(__NR_bind, fd, addr, len);
#endif
}

static long linux_v6only(int fd, int set, int* value)
{
	unsigned int len = sizeof(*value);
	int linux_value = set ? *value : 0;
	long ret;
#ifdef __NR_socketcall
	if (set)
		ret = LINUX_SOCKETCALL(LINUX_SYS_SETSOCKOPT, fd, 41 /* IPPROTO_IPV6 */, LINUX_IPV6_V6ONLY, &linux_value, sizeof(*value));
	else
		ret = LINUX_SOCKETCALL(LINUX_SYS_GETSOCKOPT, fd, 41 /* IPPROTO_IPV6 */, LINUX_IPV6_V6ONLY, &linux_value, &len);
#else
	if (set)
		ret = LINUX_SYSCALL(__NR_setsockopt, fd, 41 /* IPPROTO_IPV6 */, LINUX_IPV6_V6ONLY, &linux_value, sizeof(*value));
	else
		ret = LINUX_SYSCALL(__NR_getsockopt, fd, 41 /* IPPROTO_IPV6 */, LINUX_IPV6_V6ONLY, &linux_value, &len);
#endif
	if (!set && ret >= 0)
		*value = linux_value;
	return ret;
}

// An IPv6 wildcard socket left at IPV6_V6ONLY=0 takes the IPv4 port too on Linux, so [::]:P after 0.0.0.0:P is
// EADDRINUSE. Darwin keeps the two apart (observed on macOS 26.7.3 and 10.14.4): the IPv4 socket gets IPv4 and
// [::] gets IPv6, and getsockopt(IPV6_V6ONLY) of the IPv6 socket still answers 0. So when such a bind clashes, bind
// it again IPv6-only; a real IPv6 clash fails that too and keeps EADDRINUSE. A [::] bound alone stays dual-stack.
// getsockopt(IPV6_V6ONLY) keeps saying 0 (sockopt_extra.c). Differences from Darwin: [::] gets no IPv4 once the IPv4
// socket closes (Darwin then hands it IPv4 connections; Linux cannot make a bound socket dual-stack again), and
// [::]:P after a socket bound to 127.0.0.1:P succeeds here but is EADDRINUSE on Darwin (the clash cannot be told
// from the one with 0.0.0.0, and permissive is the safer answer).
// Test: darling/tests/bind-ipv6-wildcard-after-ipv4.c
static int v6_wildcard(const struct sockaddr_fixup* a, int len)
{
	const unsigned char* b = (const unsigned char*) a;
	if (len < 24 || linux_le16(a->linux_family) != LINUX_PF_INET6)
		return 0;
	for (int i = 8; i < 24; i++) // sin6_addr
		if (b[i])
			return 0;
	return 1;
}

#ifndef LINUX_O_PATH
#	define LINUX_O_PATH 0x200000
#endif

// Binds to a path whose last component does not fit a Linux socket address even below its directory's descriptor: under
// a short name, which is then changed to the real one. The kernel keeps the inode, not the name, for connect().
static long bind_long_name(int fd, const void* name, int socklen)
{
	const struct sockaddr_fixup* bsd = (const struct sockaddr_fixup*) name;
	const int path_off = (int) offsetof(struct sockaddr_fixup, sun_path);
	struct vchroot_expand_args vc;
	struct sockaddr_fixup addr;
	int len = socklen - path_off;

	if (len <= 0 || bsd->bsd_family != PF_LOCAL)
		return -ENOENT;
	if (len > (int) sizeof(bsd->sun_path))
		len = sizeof(bsd->sun_path);
	memcpy(vc.path, bsd->sun_path, len);
	vc.path[len] = '\0';
	vc.flags = VCHROOT_FOLLOW;
	vc.dfd = get_perthread_wd();
	long ret = vchroot_expand(&vc);
	if (ret < 0)
		return errno_linux_to_bsd(ret);

	char* slash = strrchr(vc.path, '/');
	if (slash == NULL || strlen(slash + 1) < 64)
		return -ENOENT;
	*slash = '\0';
	int dfd = LINUX_SYSCALL(__NR_openat, LINUX_AT_FDCWD, slash == vc.path ? "/" : vc.path,
		LINUX_O_PATH | LINUX_O_DIRECTORY | LINUX_O_CLOEXEC, 0);
	if (dfd < 0)
		return errno_linux_to_bsd(dfd);

	int prefix = __simple_snprintf(addr.sun_path, sizeof(addr.sun_path), "/proc/self/fd/%d/", dfd);
	__simple_snprintf(addr.sun_path + prefix, sizeof(addr.sun_path) - prefix, ".sock.%d.%d",
		(int) LINUX_SYSCALL0(__NR_getpid), fd);
	addr.linux_family = linux_le16(LINUX_PF_LOCAL);
	ret = linux_bind(fd, &addr, path_off + strlen(addr.sun_path) + 1);
	if (ret >= 0)
	{
		ret = LINUX_SYSCALL(__NR_renameat2, dfd, addr.sun_path + prefix, dfd, slash + 1, 1 /* RENAME_NOREPLACE */);
		if (ret == -LINUX_EEXIST)
			ret = -LINUX_EADDRINUSE;
		if (ret < 0)
			LINUX_SYSCALL(__NR_unlinkat, dfd, addr.sun_path + prefix, 0);
	}
	LINUX_SYSCALL(__NR_close, dfd);
	return ret < 0 ? errno_linux_to_bsd(ret) : 0;
}

long sys_bind(int fd, const void* name, int socklen)
{
	int ret;
	struct sockaddr_fixup* fixed;

	if (socklen > 512)
		return -EINVAL;

	fixed = __builtin_alloca(sockaddr_fixup_size_from_bsd(name, socklen));
	int dir_fd;
	ret = sockaddr_fixup_from_bsd_for_call(fixed, name, socklen, &dir_fd);
	if (ret == -ENOENT)
		return bind_long_name(fd, name, socklen);
	if (ret < 0)
		return ret;
	socklen = ret;

	ret = linux_bind(fd, fixed, socklen);
	if (ret == -LINUX_EADDRINUSE && v6_wildcard(fixed, socklen))
	{
		int v = 0;
		if (linux_v6only(fd, 0, &v) == 0 && v == 0)
		{
			v = 1;
			if (linux_v6only(fd, 1, &v) == 0 && linux_bind(fd, fixed, socklen) == 0)
			{
				ret = 0;
				sockopt_extra_note_v6only(fd);
			}
			else
			{
				v = 0;
				linux_v6only(fd, 1, &v);
			}
		}
	}
	sockaddr_fixup_release(dir_fd);

	if (ret < 0)
		ret = errno_linux_to_bsd(ret);

	return ret;
}
