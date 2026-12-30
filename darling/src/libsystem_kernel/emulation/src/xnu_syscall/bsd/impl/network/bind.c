#include <darling/emulation/xnu_syscall/bsd/impl/network/bind.h>

#include <sys/errno.h>
#include <sys/socket.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/common/simple.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/conversion/duct_errno.h>
#include <darling/emulation/conversion/common_at.h>
#include <darling/emulation/conversion/fcntl/open.h>
#include <darling/emulation/conversion/signal/duct_signals.h>
#include <darling/emulation/conversion/network/duct.h>
#include <darling/emulation/conversion/network/getsockopt.h>
#include <darling/emulation/xnu_syscall/bsd/impl/network/setsockopt.h>
#include <darling/emulation/linux_premigration/elfcalls_wrapper.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/linux_premigration/resources/dserver-rpc-defs.h>
#include <darling/emulation/xnu_syscall/bsd/helper/network/duct.h>
#include <darling/emulation/xnu_syscall/bsd/helper/network/sockopt_extra.h>

extern void *memcpy(void *dest, const void *src, __SIZE_TYPE__ n);
extern __SIZE_TYPE__ strlen(const char* src);
extern char* strcpy(char* dest, const char* src);
extern char* strrchr(const char* str, int character);
extern int strcmp(const char* a, const char* b);
extern char *strncpy(char *dest, const char *src, __SIZE_TYPE__ n);

// Must be included after strncpy
#include <darling/emulation/linux_premigration/vchroot_expand.h>
#include <darling/emulation/common/bsdthread/per_thread_wd.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/ownership.h>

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

__attribute__((visibility("hidden")))
int linux_bind_in_directory(int directory, int fd, const void* addr, int len, int* result);

// Binds with `link`, a link to `target`, in the working directory, which is one made for this next to darlingserver's
// socket: a place on the host that is the user's and out of the guest's sight.
static long bind_through_link(int fd, const struct sockaddr_fixup* addr, int len, const char* link, const char* target)
{
	const char* server = ((const struct linux_sockaddr_un*) dserver_rpc_hooks_get_server_address())->sun_path;
	char path[SOCKADDR_FIXUP_LINUX_PATH_MAX * 2 + 64];
	const int root = (int) (strrchr(server, '/') - server);
	const int tid = (int) LINUX_SYSCALL0(__NR_gettid);
	int directory, result;
	long ret;

	memcpy(path, server, root);
	// one left by a thread that was killed halfway has the name
	for (int i = 0; i < 64; i++)
	{
		__simple_snprintf(path + root, sizeof(path) - root, "/.bind.%d.%d", tid, i);
		ret = LINUX_SYSCALL(__NR_mkdirat, LINUX_AT_FDCWD, path, 0700);
		if (ret != -LINUX_EEXIST)
			break;
	}
	if (ret < 0)
		return ret;
	// mkdirat obeys the host umask, which is the guest's: the mode the socket itself gets must keep it, not this directory
	ret = LINUX_SYSCALL(__NR_fchmodat, LINUX_AT_FDCWD, path, 0700, 0);
	if (ret < 0)
		return ret;

	directory = LINUX_SYSCALL(__NR_openat, LINUX_AT_FDCWD, path, LINUX_O_PATH | LINUX_O_DIRECTORY | LINUX_O_CLOEXEC, 0);
	ret = directory;
	if (directory >= 0)
	{
		ret = LINUX_SYSCALL(__NR_symlinkat, target, directory, link);
		if (ret >= 0)
		{
			ret = linux_bind_in_directory(directory, fd, addr, len, &result);
			if (ret >= 0)
				ret = result;
			LINUX_SYSCALL(__NR_unlinkat, directory, link, 0);
		}
		LINUX_SYSCALL(__NR_close, directory);
	}
	LINUX_SYSCALL(__NR_unlinkat, LINUX_AT_FDCWD, path, LINUX_AT_REMOVEDIR);
	return ret;
}

// See sockaddr_fixup_encode_local_name() for the name the kernel gets, and why.
// Test: darling/tests/unix-socket-names.c
static long bind_local(int fd, const struct sockaddr_fixup* bsd, int socklen)
{
	const int path_off = (int) offsetof(struct sockaddr_fixup, sun_path);
	const int given = socklen - path_off;
	char name[SOCKADDR_FIXUP_LOCAL_NAME_MAX + 1], link[SOCKADDR_FIXUP_LINUX_PATH_MAX + 1];
	struct sockaddr_fixup addr;
	struct vchroot_expand_args vc;
	int length = 0;

	if (given <= 0)
		return -EINVAL;
	while (length < given && bsd->bsd_sun_path[length] != '\0')
	{
		if (length == SOCKADDR_FIXUP_LOCAL_NAME_MAX)
			return -ENAMETOOLONG;
		name[length] = bsd->bsd_sun_path[length];
		length++;
	}
	name[length] = '\0';

	const char* slash = strrchr(name, '/');
	const char* last = slash == NULL ? name : slash + 1;
	if (*last == '\0')
		return -ENOENT;

	vc.flags = VCHROOT_FOLLOW;
	vc.dfd = get_perthread_wd();
	strcpy(vc.path, name);
	long ret = vchroot_expand(&vc);
	if (ret < 0)
		return errno_linux_to_bsd(ret);
	char* host_slash = strrchr(vc.path, '/');
	// the lookup changes the last component only to that of a file that is there
	if (host_slash == NULL || strcmp(host_slash + 1, last) != 0)
		return -EADDRINUSE;
	*host_slash = '\0';

	sockaddr_fixup_encode_local_name(link, name, length,
		(given < SOCKADDR_FIXUP_BSD_PATH_MAX ? given : SOCKADDR_FIXUP_BSD_PATH_MAX) - length);
	const int linux_length = strlen(link);
	addr.linux_family = linux_le16(LINUX_PF_LOCAL);
	memcpy(addr.sun_path, link, linux_length);
	*strrchr(link, '/') = '\0';

	// also keeps a handler from leaving the directory behind with longjmp()
	linux_sigset_t all = ~(linux_sigset_t) 0, saved;
	LINUX_SYSCALL(__NR_rt_sigprocmask, 0 /* SIG_BLOCK */, &all, &saved, sizeof(all));
	OWNERSHIP_CALL(ret, bind_through_link(fd, &addr, path_off + linux_length, link, host_slash == vc.path ? "/" : vc.path), LINUX_AT_FDCWD,
		host_slash == vc.path ? "/" : vc.path, OWNERSHIP_WRITE);
	LINUX_SYSCALL(__NR_rt_sigprocmask, 2 /* SIG_SETMASK */, &saved, NULL, sizeof(saved));
	return ret < 0 ? errno_linux_to_bsd(ret) : 0;
}

long sys_bind(int fd, const void* name, int socklen)
{
	int ret;
	struct sockaddr_fixup* fixed;

	if (socklen > 512)
		return -EINVAL;

#if !defined(__ppc__)
	if (socklen >= 2 && ((const struct sockaddr_fixup*) name)->bsd_family == PF_LOCAL)
		return bind_local(fd, name, socklen);
#endif

	fixed = __builtin_alloca(sockaddr_fixup_size_from_bsd(name, socklen));
	int dir_fd;
	ret = sockaddr_fixup_from_bsd_for_call(fixed, name, socklen, &dir_fd);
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
