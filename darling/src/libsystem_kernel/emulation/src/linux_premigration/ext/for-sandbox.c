/**
 * This file is part of Darling.
 *
 * Copyright (C) 2026 Lubos Dolezel
 *
 * Darling is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Darling is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Darling.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <darling/emulation/linux_premigration/ext/for-sandbox.h>

#include <stdbool.h>
#include <sys/errno.h>

#include <darling/emulation/conversion/duct_errno.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/conversion/common_at.h>
#include <darling/emulation/conversion/stat/common.h>
#include <darling/emulation/linux_premigration/linux-syscalls/linux.h>
#include <darling/emulation/linux_premigration/vchroot_expand.h>
#include <darling/emulation/xnu_syscall/bsd/impl/unistd/getpid.h>

#include <darlingserver/rpc.h>
#include <darlingserver/rpc-supplement.h>

// from the UAPI headers <linux/prctl.h>, <linux/seccomp.h> and <linux/landlock.h>
#define LINUX_PR_GET_SECCOMP 21
#define LINUX_PR_SET_NO_NEW_PRIVS 38

#define LINUX_SECCOMP_MODE_FILTER 2
#define LINUX_SECCOMP_SET_MODE_FILTER 1
#define LINUX_SECCOMP_FILTER_FLAG_TSYNC (1UL << 0)
#define LINUX_SECCOMP_FILTER_FLAG_NEW_LISTENER (1UL << 3)
#define LINUX_SECCOMP_FILTER_FLAG_TSYNC_ESRCH (1UL << 4)
#define LINUX_SECCOMP_FILTER_FLAG_WAIT_KILLABLE_RECV (1UL << 5)
#define LINUX_BPF_MAXINSNS 4096

// the same numbers on every Linux ABI
#define NR_LANDLOCK_CREATE_RULESET 444
#define NR_LANDLOCK_RESTRICT_SELF 446
#define LINUX_LANDLOCK_CREATE_RULESET_VERSION 1
#define LINUX_LANDLOCK_RESTRICT_SELF_TSYNC (1 << 3)
#define LANDLOCK_ABI_SCOPES 6
#define LANDLOCK_ABI_TSYNC 8

struct linux_landlock_ruleset_attr {
	uint64_t handled_access_fs;
	uint64_t handled_access_net;
	uint64_t scoped;
};

struct linux_sock_fprog {
	unsigned short len;
	void* filter;
};

#define LINUX_SOCK_FILTER_SIZE 8

static bool known_to_be_sandboxed;

// The answers for fcntl(), the only one of these calls that is made often. A policy never changes once it is applied,
// but a vfork()ed child writes to the memory of its parent, whose policy is another one.
static struct {
	int pid;
	uint32_t known[4];
	uint32_t denied[4];
} fcntl_answers;

// darlingserver calls return 0 or a negative Linux errno value
static int to_bsd_error(int result) {
	return (result < 0) ? -errno_linux_to_bsd(result) : 0;
};

static bool has_other_threads(void) {
	struct linux_stat st;
#ifdef __NR_newfstatat
	long result = LINUX_SYSCALL(__NR_newfstatat, LINUX_AT_FDCWD, "/proc/self/task", &st, 0);
#else
	long result = LINUX_SYSCALL(__NR_fstatat64, LINUX_AT_FDCWD, "/proc/self/task", &st, 0);
#endif
	// one link for each thread, "." and ".."
	return result < 0 || st.st_nlink != 3;
};

static long apply_landlock(uint64_t scopes) {
	struct linux_landlock_ruleset_attr attributes = { .scoped = scopes };
	long abi = LINUX_SYSCALL(NR_LANDLOCK_CREATE_RULESET, NULL, 0, LINUX_LANDLOCK_CREATE_RULESET_VERSION);
	long flags = 0;

	if (abi < LANDLOCK_ABI_SCOPES)
		return -LINUX_EOPNOTSUPP;
	if (has_other_threads()) {
		if (abi < LANDLOCK_ABI_TSYNC)
			return -LINUX_EOPNOTSUPP;
		flags = LINUX_LANDLOCK_RESTRICT_SELF_TSYNC;
	}

	long ruleset = LINUX_SYSCALL(NR_LANDLOCK_CREATE_RULESET, &attributes, sizeof(attributes), 0);
	if (ruleset < 0)
		return ruleset;
	long result = LINUX_SYSCALL(NR_LANDLOCK_RESTRICT_SELF, ruleset, flags);
	LINUX_SYSCALL(__NR_close, ruleset);
	return result;
};

int __darling_sandbox_apply(const void* profile, size_t size) {
#if __i386__
	// a filter is for one architecture, and this one's is not written
	return ENOTSUP;
#else
	uint64_t length = 0;
	uint64_t scopes = 0;
	const size_t capacity = LINUX_BPF_MAXINSNS * LINUX_SOCK_FILTER_SIZE;
	void* program = (void*) LINUX_SYSCALL(__NR_mmap, NULL, capacity, 3 /* PROT_READ | PROT_WRITE */, 0x22 /* MAP_PRIVATE | MAP_ANONYMOUS */, -1, 0);
	if ((unsigned long) program > -4096UL)
		return to_bsd_error((long) program);

	long result = dserver_rpc_sandbox_prepare(profile, size, program, LINUX_BPF_MAXINSNS, &length, &scopes);
	if (result >= 0 && length == 0) {
		// in a sandbox already, with nothing to change
		LINUX_SYSCALL(__NR_munmap, program, capacity);
		return 0;
	}
	if (result >= 0)
		result = LINUX_SYSCALL(__NR_prctl, LINUX_PR_SET_NO_NEW_PRIVS, 1UL, 0UL, 0UL, 0UL);
	if (result >= 0)
		result = apply_landlock(scopes);
	if (result >= 0) {
		struct linux_sock_fprog filter = { .len = length, .filter = program };
		result = LINUX_SYSCALL(__NR_seccomp, LINUX_SECCOMP_SET_MODE_FILTER,
			LINUX_SECCOMP_FILTER_FLAG_NEW_LISTENER | LINUX_SECCOMP_FILTER_FLAG_TSYNC | LINUX_SECCOMP_FILTER_FLAG_TSYNC_ESRCH | LINUX_SECCOMP_FILTER_FLAG_WAIT_KILLABLE_RECV,
			&filter);
	}
	if (result >= 0) {
		// Until darlingserver has taken the listener, every call that the filter does not decide by itself waits.
		const int listener = result;
		result = dserver_rpc_sandbox_enter(listener);
		LINUX_SYSCALL(__NR_close, listener);
		known_to_be_sandboxed = true;
	}
	LINUX_SYSCALL(__NR_munmap, program, capacity);
	return to_bsd_error(result);
#endif
};

int __darling_sandbox_is_applied(int32_t pid, bool* applied) {
	dserver_cs_state_t state;
	int error;

	// darlingserver takes 0 to mean the caller; here it is the kernel, which is no process of ours
	if (pid <= 0)
		return ESRCH;

	error = to_bsd_error(dserver_rpc_cs_get_state(pid, &state, sizeof(state)));
	if (error == 0)
		*applied = (state.darling_flags & DSERVER_CS_SANDBOXED) != 0;
	return error;
};

int __darling_sandbox_check(int32_t pid, const char* operation, int string_key, const char* string,
	int number_key, uint64_t number, bool* denied)
{
	return to_bsd_error(dserver_rpc_sandbox_check(pid, operation, string_key, string, number_key, number, denied));
};

bool __darling_sandboxed(void) {
	if (!known_to_be_sandboxed)
		known_to_be_sandboxed = LINUX_SYSCALL(__NR_prctl, LINUX_PR_GET_SECCOMP, 0UL, 0UL, 0UL, 0UL) == LINUX_SECCOMP_MODE_FILTER;
	return known_to_be_sandboxed;
};

long __darling_sandbox_require(const char* operation, int string_key, const char* string, int number_key, uint64_t number) {
	bool denied = false;

	if (!__darling_sandboxed())
		return 0;
	int error = __darling_sandbox_check(0, operation, string_key, string, number_key, number, &denied);
	return error != 0 ? -error : denied ? -EPERM : 0;
};

long __darling_sandbox_require_path(const char* operation, const char* linux_path) {
	struct vchroot_unexpand_args args;
	size_t length = 0;

	if (!__darling_sandboxed())
		return 0;
	for (; linux_path[length] != '\0'; length++) {
		if (length == sizeof(args.path) - 1)
			return -ENAMETOOLONG;
		args.path[length] = linux_path[length];
	}
	args.path[length] = '\0';

	int result = vchroot_unexpand(&args);
	if (result < 0)
		return errno_linux_to_bsd(result);
	return __darling_sandbox_require(operation, dserver_sandbox_key_path, args.path, 0, 0);
};

long __darling_sandbox_require_fcntl(int command) {
	const unsigned int word = (unsigned int) command / 32;
	const uint32_t bit = 1u << ((unsigned int) command % 32);

	if (!__darling_sandboxed())
		return 0;
	if (word >= sizeof(fcntl_answers.known) / sizeof(fcntl_answers.known[0]))
		return __darling_sandbox_require("system-fcntl", -1, NULL, dserver_sandbox_key_fcntl_command, (uint32_t) command);

	const int pid = sys_getpid();
	if (__atomic_load_n(&fcntl_answers.pid, __ATOMIC_ACQUIRE) != pid) {
		for (int i = 0; i < 4; i++)
			__atomic_store_n(&fcntl_answers.known[i], 0, __ATOMIC_RELAXED);
		__atomic_store_n(&fcntl_answers.pid, pid, __ATOMIC_RELEASE);
	}
	if ((__atomic_load_n(&fcntl_answers.known[word], __ATOMIC_ACQUIRE) & bit) == 0) {
		long error = __darling_sandbox_require("system-fcntl", -1, NULL, dserver_sandbox_key_fcntl_command, (uint32_t) command);
		if (error != 0 && error != -EPERM)
			return error;
		if (error != 0)
			__atomic_fetch_or(&fcntl_answers.denied[word], bit, __ATOMIC_RELAXED);
		else
			__atomic_fetch_and(&fcntl_answers.denied[word], ~bit, __ATOMIC_RELAXED);
		__atomic_fetch_or(&fcntl_answers.known[word], bit, __ATOMIC_RELEASE);
	}
	return (__atomic_load_n(&fcntl_answers.denied[word], __ATOMIC_RELAXED) & bit) != 0 ? -EPERM : 0;
};
