#include <darling/emulation/xnu_syscall/bsd/impl/unistd/settid.h>

#include <stddef.h>
#include <sys/errno.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/xnu_syscall/bsd/impl/unistd/getuid.h>

#include <darlingserver/rpc.h>

int __identity_assumed = 0;

long sys_settid(int uid, int gid)
{
	const bool give_up = uid == -101; // KAUTH_UID_NONE
	if (give_up && !__identity_assumed)
		return -EPERM;
	long ret = __setassumedid(uid, gid, give_up);
	if (ret >= 0)
		__identity_assumed = !give_up;
	return ret;
}
