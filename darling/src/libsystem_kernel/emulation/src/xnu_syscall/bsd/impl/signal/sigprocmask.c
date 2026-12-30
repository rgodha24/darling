#include <darling/emulation/xnu_syscall/bsd/impl/signal/sigprocmask.h>

#include <stddef.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/conversion/signal/duct_signals.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/linux_premigration/signal/sigexc.h>

static inline int spchow_bsd_to_linux(int how) { return how-1; }

long sys_sigprocmask(int how, const sigset_t* set, sigset_t* oldset)
{
	int ret, linux_how;
	linux_sigset_t in, out;
	const linux_sigset_t sigill = 1ull << (LINUX_SIGILL - 1);
	const bool was_blocked = sigexc_sigill_blocked();
	bool blocked = was_blocked;

	linux_how = spchow_bsd_to_linux(how);

	if (set != NULL)
	{
		sigset_bsd_to_linux(set, &in);
		const bool requested = (in & sigill) != 0;
		if (how == 1 /* SIG_BLOCK */)
			blocked = was_blocked || requested;
		else if (how == 2 /* SIG_UNBLOCK */)
			blocked = was_blocked && !requested;
		else if (how == 3 /* SIG_SETMASK */)
			blocked = requested;
		// never block SIGILL at the Linux level; see sigexc.h
		in &= ~sigill;
	}

	ret = LINUX_SYSCALL(__NR_rt_sigprocmask, linux_how,
			(set != NULL) ? &in : NULL, &out, sizeof(linux_sigset_t));
	if (ret < 0)
		ret = errno_linux_to_bsd(ret);
	else
	{
		if (set != NULL)
			sigexc_set_sigill_blocked(blocked);
		if (oldset != NULL)
		{
			out &= ~sigill;
			if (was_blocked)
				out |= sigill;
			sigset_linux_to_bsd(&out, oldset);
		}
	}

	return ret;
}
