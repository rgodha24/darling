#include <darling/emulation/xnu_syscall/bsd/impl/unistd/setregid.h>

#include <darling/emulation/xnu_syscall/bsd/impl/unistd/getuid.h>

long sys_setregid(int rgid, int egid)
{
	return __setregroupid(rgid, egid);
}
