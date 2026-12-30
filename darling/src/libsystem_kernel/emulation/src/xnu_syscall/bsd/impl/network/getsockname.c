#include <darling/emulation/xnu_syscall/bsd/impl/network/getsockname.h>

#include <sys/socket.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/xnu_syscall/bsd/helper/network/duct.h>
#include <darling/emulation/linux_premigration/vchroot_expand.h>

extern __SIZE_TYPE__ strlen(const char* src);
extern char* strcpy(char* dest, const char* src);
extern char *strncpy(char *dest, const char *src, __SIZE_TYPE__ n);

long sys_getsockname(int fd, void* asa, int* socklen)
{
	int ret;
	int capacity = *socklen;
	char local[SOCKADDR_FIXUP_LINUX_MAX];
	void* address = sockaddr_fixup_receive_buffer(asa, capacity, local);
	int length = address == local ? (int) sizeof(local) : capacity;

#ifdef __NR_socketcall
	ret = LINUX_SOCKETCALL(LINUX_SYS_GETSOCKNAME, fd, address, &length);
#else
	ret = LINUX_SYSCALL(__NR_getsockname, fd, address, &length);
#endif

	if (ret < 0)
		ret = errno_linux_to_bsd(ret);
	else
	{
		ret = *socklen = sockaddr_fixup_from_linux((struct sockaddr_fixup*) asa, address, length, capacity);
		if (ret > 0)
			ret = 0;
	}

	return ret;
}
