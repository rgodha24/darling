/*
This file is part of Darling.

Copyright (C) 2026 Lubos Dolezel

Darling is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Darling is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Darling.  If not, see <http://www.gnu.org/licenses/>.
*/

#include <darling/emulation/linux_premigration/signal/svc_trap.h>

#if defined(__aarch64__) || defined(__arm64__)

#include <stddef.h>
#include <sys/errno.h>
#include <sys/syscall.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/linux_premigration/signal/sigexc.h>
#include <darling/emulation/xnu_syscall/bsd/bsd_syscall_table.h>

extern uint64_t mach_absolute_time(void);
extern uint64_t mach_continuous_time(void);

// The numbers XNU's handle_svc() takes itself (osfmk/arm64/sleh.c, osfmk/mach/arm/syscall_sw.h).
#define MACH_ARM_TRAP_ABSTIME (-3)
#define MACH_ARM_TRAP_CONTTIME (-4)
#define PLATFORM_SYSCALL_TRAP_NO ((int) 0x80000000)
#define PLATFORM_SYSCALL_CODES 4
#define MACH_TRAP_TABLE_SIZE 128

#define PSTATE_C (1ull << 29)

struct svc_registers
{
	uint64_t x[8];
	uint64_t number;
	void* entry;
};

// Enters one of the dispatchers with the registers a program has at its system call; x0 comes back in regs->x.
extern void svc_trap_dispatch(struct svc_registers* regs);
__asm__(
	".text\n"
	".p2align 2\n"
	".private_extern _svc_trap_dispatch\n"
	"_svc_trap_dispatch:\n"
	"	stp x29, x30, [sp, #-32]!\n"
	"	mov x29, sp\n"
	"	str x19, [sp, #16]\n"
	"	mov x19, x0\n"
	"	ldp x16, x17, [x19, #64]\n"
	"	ldp x2, x3, [x19, #16]\n"
	"	ldp x4, x5, [x19, #32]\n"
	"	ldp x6, x7, [x19, #48]\n"
	"	ldp x0, x1, [x19]\n"
	"	blr x17\n"
	"	str x0, [x19]\n"
	"	ldr x19, [sp, #16]\n"
	"	ldp x29, x30, [sp], #32\n"
	"	ret\n"
);
_Static_assert(offsetof(struct svc_registers, number) == 64 && offsetof(struct svc_registers, entry) == 72,
	"as svc_trap_dispatch() loads them");

extern char __darling_bsd_syscall_entry_point[] __asm__("__darling_bsd_syscall");
extern char __darling_mach_syscall_entry_point[] __asm__("__darling_mach_syscall");
extern char __darling_machdep_syscall_entry_point[] __asm__("__darling_machdep_syscall");

static void bsd_call(struct linux_gregset* regs, struct svc_registers* call, unsigned int number)
{
	// syscall(): the number is the first argument
	if (number == 0)
	{
		number = (unsigned short) call->x[0];
		for (int i = 0; i < 7; i++)
			call->x[i] = call->x[i + 1];
	}

	// The kernel call takes no argument and returns both descriptors in registers; sys_pipe() stores them.
	int ends[2];
	if (number == SYS_pipe)
		call->x[0] = (uint64_t) ends;

	long result = -ENOSYS;
	if (number < BSD_SYSCALL_TABLE_SIZE && __bsd_syscall_table[number] != NULL)
	{
		call->number = number;
		call->entry = __darling_bsd_syscall_entry_point;
		svc_trap_dispatch(call);
		result = (long) call->x[0];
	}

	// as XNU's arm_prepare_u64_syscall_return() (bsd/dev/arm/systemcalls.c)
	if (result < 0 && result >= -4095)
	{
		regs->regs[0] = (uint64_t) -result;
		regs->regs[1] = 0;
		regs->pstate |= PSTATE_C;
		return;
	}
	regs->regs[0] = number == SYS_pipe ? (uint64_t) ends[0] : (uint64_t) result;
	regs->regs[1] = number == SYS_pipe ? (uint64_t) ends[1] : 0;
	// the child knows itself by x1, and x0 is its parent (thread_set_child(), osfmk/arm/status.c)
	if (number == SYS_fork && result == 0)
	{
		regs->regs[0] = (uint64_t) LINUX_SYSCALL0(__NR_getppid);
		regs->regs[1] = 1;
	}
	regs->pstate &= ~PSTATE_C;
}

struct svc_trap_work
{
	struct linux_gregset* regs;
	struct svc_registers* call;
	int number;
};

static void svc_trap_execute(void* arg)
{
	struct svc_trap_work* work = (struct svc_trap_work*) arg;
	struct linux_gregset* regs = work->regs;
	struct svc_registers* call = work->call;
	const int number = work->number;

	if (number == PLATFORM_SYSCALL_TRAP_NO)
	{
		if (regs->regs[3] < PLATFORM_SYSCALL_CODES)
		{
			call->number = regs->regs[3];
			call->entry = __darling_machdep_syscall_entry_point;
			svc_trap_dispatch(call);
			regs->regs[0] = call->x[0];
		}
	}
	else if (number == MACH_ARM_TRAP_ABSTIME)
		regs->regs[0] = mach_absolute_time();
	else if (number == MACH_ARM_TRAP_CONTTIME)
		regs->regs[0] = mach_continuous_time();
	else if (number < 0)
	{
		regs->regs[0] = 4; // KERN_INVALID_ARGUMENT, XNU's kern_invalid()
		if (number > -MACH_TRAP_TABLE_SIZE)
		{
			call->number = (uint64_t) (int64_t) number;
			call->entry = __darling_mach_syscall_entry_point;
			svc_trap_dispatch(call);
			regs->regs[0] = call->x[0];
		}
	}
	else
		bsd_call(regs, call, (unsigned short) number);
}

void darling_svc_trap(struct linux_ucontext* ctxt)
{
	struct linux_gregset* regs = &ctxt->uc_mcontext.gregs;
	struct svc_registers call;
	for (int i = 0; i < 8; i++)
		call.x[i] = regs->regs[i];
	const int number = (int) regs->regs[16];

	regs->pc += sizeof(uint32_t);
	struct svc_trap_work work = { regs, &call, number };
	int dispatched = number == 0 ? (int) call.x[0] : number;
	bool exits_thread = dispatched == SYS_bsdthread_terminate;
	sigexc_run_trapped_syscall(ctxt, svc_trap_execute, &work, exits_thread);
}

#endif
