#include <darling/emulation/xnu_syscall/bsd/impl/unistd/setreuid.h>

#include <darling/emulation/xnu_syscall/bsd/impl/unistd/getuid.h>

long sys_setreuid(int ruid, int euid)
{
	return __setreid(ruid, euid);
}
