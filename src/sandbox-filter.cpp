/**
 * This file is part of Darling.
 *
 * Copyright (C) 2026 Darling Developers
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

#include <darlingserver/sandbox-policy.hpp>

#include <cerrno>
#include <cstddef>
#include <fcntl.h>
#include <linux/audit.h>
#include <linux/landlock.h>
#include <linux/net.h>
#include <linux/sched.h>
#include <linux/seccomp.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <termios.h>
#include <unistd.h>

// The kernel decides what it can from the call number and the values of the arguments. Whatever
// depends on memory (a path, a socket address) is left to the broker, which carries the call out
// itself: a check followed by the process' own call could be raced by another thread that
// changes the memory in between.
//
// A call that is not listed at all does not exist in a sandbox (ENOSYS), so that a new kernel
// adds no way out.

#if __aarch64__
	#define SANDBOX_AUDIT_ARCH AUDIT_ARCH_AARCH64
#elif __x86_64__
	#define SANDBOX_AUDIT_ARCH AUDIT_ARCH_X86_64
#endif

namespace {
	using DarlingServer::SandboxPolicy;

	constexpr uint32_t ALLOW = SECCOMP_RET_ALLOW;
	constexpr uint32_t BROKER = SECCOMP_RET_USER_NOTIF;
	constexpr uint32_t error(int number) {
		return SECCOMP_RET_ERRNO | (number & SECCOMP_RET_DATA);
	}

	constexpr uint32_t NAMESPACES = CLONE_NEWNS | CLONE_NEWCGROUP | CLONE_NEWUTS | CLONE_NEWIPC | CLONE_NEWUSER | CLONE_NEWPID | CLONE_NEWNET;

	class Program {
	public:
		std::vector<struct sock_filter> code;

		void statement(uint16_t op, uint32_t k) {
			code.push_back(BPF_STMT(op, k));
		}

		void jump(uint16_t op, uint32_t k, uint8_t yes, uint8_t no) {
			code.push_back(BPF_JUMP(op, k, yes, no));
		}

		void result(uint32_t action) {
			statement(BPF_RET | BPF_K, action);
		}

		// the call number is in the accumulator before and after
		void on(long number, uint32_t action) {
			jump(BPF_JMP | BPF_JEQ | BPF_K, number, 0, 1);
			result(action);
		}

		// `body` must end with a result
		template<typename Body>
		void on(long number, Body body) {
			Program inner;
			body(inner);
			// longer than a conditional jump reaches
			jump(BPF_JMP | BPF_JEQ | BPF_K, number, 1, 0);
			statement(BPF_JMP | BPF_JA, inner.code.size());
			code.insert(code.end(), inner.code.begin(), inner.code.end());
		}

		void loadArgument(int index, bool high = false) {
			// both supported architectures are little-endian
			statement(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, args) + index * 8 + (high ? 4 : 0));
		}

		void whenAnyBit(uint32_t bits, uint32_t action) {
			jump(BPF_JMP | BPF_JSET | BPF_K, bits, 0, 1);
			result(action);
		}

		void whenEqual(uint32_t value, uint32_t action) {
			jump(BPF_JMP | BPF_JEQ | BPF_K, value, 0, 1);
			result(action);
		}
	};
}

DarlingServer::SandboxFilter DarlingServer::makeSandboxFilter(const SandboxPolicy& policy) {
	Program p;
	SandboxFilter filter;

	auto brokerUnless = [](bool allowed) {
		return allowed ? ALLOW : BROKER;
	};
	auto constant = [&](std::string_view operation) {
		switch (policy.constant(operation)) {
			case SandboxPolicy::Constant::Allowed: return ALLOW;
			case SandboxPolicy::Constant::Denied: return error(EPERM);
			default: return BROKER;
		}
	};

	const bool stat = policy.always("file-read-metadata") && policy.always("file-test-existence");
	const bool read = stat && policy.always("file-read-data");

	p.statement(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, arch));
	p.jump(BPF_JMP | BPF_JEQ | BPF_K, SANDBOX_AUDIT_ARCH, 1, 0);
	p.result(SECCOMP_RET_KILL_PROCESS);
	p.statement(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, nr));
#if __x86_64__
	// the x32 calls
	p.jump(BPF_JMP | BPF_JGE | BPF_K, 0x40000000, 0, 1);
	p.result(SECCOMP_RET_KILL_PROCESS);
#endif

	// Calls that reach nothing but the process itself or what it has open already.
	static const long harmless[] = {
#define CALLS(X) \
		X(read) X(write) X(readv) X(writev) X(pread64) X(pwrite64) X(preadv) X(pwritev) X(preadv2) X(pwritev2) \
		X(close) X(close_range) X(lseek) X(dup) X(dup2) X(dup3) X(fcntl) X(flock) X(fsync) X(fdatasync) X(sync) X(syncfs) \
		X(sync_file_range) X(fallocate) X(ftruncate) X(fadvise64) X(readahead) X(sendfile) X(splice) X(tee) X(vmsplice) \
		X(copy_file_range) X(getdents) X(getdents64) X(fstat) X(fstatfs) X(fgetxattr) X(flistxattr) X(getcwd) X(chdir) X(fchdir) \
		X(umask) X(pipe) X(pipe2) X(eventfd) X(eventfd2) X(epoll_create) X(epoll_create1) X(epoll_ctl) X(epoll_wait) X(epoll_pwait) \
		X(epoll_pwait2) X(poll) X(ppoll) X(select) X(pselect6) X(signalfd) X(signalfd4) X(timerfd_create) X(timerfd_settime) \
		X(timerfd_gettime) X(inotify_init) X(inotify_init1) X(inotify_rm_watch) \
		X(mmap) X(munmap) X(mremap) X(mprotect) X(madvise) X(mincore) X(msync) X(mlock) X(mlock2) X(munlock) X(mlockall) \
		X(munlockall) X(brk) X(memfd_create) X(membarrier) X(mseal) X(pkey_alloc) X(pkey_free) X(pkey_mprotect) X(remap_file_pages) \
		X(cachestat) X(map_shadow_stack) \
		X(futex) X(futex_waitv) X(futex_wake) X(futex_wait) X(futex_requeue) X(set_robust_list) X(get_robust_list) X(set_tid_address) \
		X(restart_syscall) X(rseq) X(nanosleep) X(clock_nanosleep) X(clock_gettime) X(clock_getres) X(gettimeofday) X(time) X(times) \
		X(getitimer) X(setitimer) X(alarm) X(pause) X(timer_create) X(timer_settime) X(timer_gettime) X(timer_getoverrun) X(timer_delete) \
		X(rt_sigaction) X(rt_sigprocmask) X(rt_sigpending) X(rt_sigtimedwait) X(rt_sigsuspend) X(rt_sigreturn) X(sigaltstack) \
		X(exit) X(exit_group) X(wait4) X(waitid) X(getpid) X(gettid) X(getppid) X(getpgid) X(getpgrp) X(setpgid) X(getsid) X(setsid) \
		X(getuid) X(geteuid) X(getgid) X(getegid) X(getresuid) X(getresgid) X(getgroups) X(setuid) X(setgid) X(setreuid) X(setregid) \
		X(setresuid) X(setresgid) X(setfsuid) X(setfsgid) X(setgroups) X(capget) X(capset) X(prctl) X(arch_prctl) X(personality) \
		X(getrlimit) X(setrlimit) X(getrusage) X(getpriority) X(sched_yield) X(sched_getaffinity) X(sched_getscheduler) \
		X(sched_getparam) X(sched_getattr) X(sched_get_priority_max) X(sched_get_priority_min) X(sched_rr_get_interval) X(getcpu) \
		X(get_mempolicy) X(set_mempolicy) X(mbind) X(ioprio_get) X(uname) X(sysinfo) X(getrandom) X(adjtimex) \
		X(socketpair) X(getsockname) X(getpeername) X(getsockopt) X(setsockopt) X(shutdown) X(recvfrom) X(recvmsg) \
		X(recvmmsg) X(pidfd_open) X(landlock_create_ruleset) X(landlock_add_rule) X(landlock_restrict_self) X(seccomp) \
		/* on another process, only what a debugger may do: Landlock keeps the ones outside of the sandbox out of reach */ \
		X(ptrace) X(process_vm_readv) X(process_vm_writev) X(pidfd_getfd) X(process_madvise)
#define X(name) SYS_##name,
#if __aarch64__
		// the calls with a different name or none at all in the generic table
		#undef SYS_getdents
		#define SYS_getdents -1
		#define SYS_dup2 -1
		#define SYS_pipe -1
		#define SYS_eventfd -1
		#define SYS_epoll_create -1
		#define SYS_epoll_wait -1
		#define SYS_poll -1
		#define SYS_select -1
		#define SYS_signalfd -1
		#define SYS_inotify_init -1
		#define SYS_time -1
		#define SYS_alarm -1
		#define SYS_pause -1
		#define SYS_getpgrp -1
		#define SYS_arch_prctl -1
#endif
#ifndef SYS_map_shadow_stack
		#define SYS_map_shadow_stack 453
#endif
#ifndef SYS_mseal
		#define SYS_mseal 462
#endif
#ifndef SYS_futex_wake
		#define SYS_futex_wake 454
		#define SYS_futex_wait 455
		#define SYS_futex_requeue 456
#endif
#ifndef SYS_cachestat
		#define SYS_cachestat 451
#endif
		CALLS(X)
#undef X
#undef CALLS
	};
	for (long number: harmless) {
		if (number >= 0) {
			p.on(number, ALLOW);
		}
	}

	// Files. A descriptor that is open for reading only can still change the file's attributes.
	p.on(SYS_openat, [&](Program& q) {
		if (read) {
			q.loadArgument(2);
			q.whenAnyBit(O_ACCMODE | O_CREAT | O_TRUNC | (O_TMPFILE & ~O_DIRECTORY), BROKER);
			q.result(ALLOW);
		} else {
			q.result(BROKER);
		}
	});
	// its flags are in memory; without it, callers use openat and look at each part of a path
	p.on(SYS_openat2, stat ? error(ENOSYS) : BROKER);
	p.on(SYS_newfstatat, brokerUnless(stat));
	p.on(SYS_statx, brokerUnless(stat));
	p.on(SYS_statfs, brokerUnless(stat));
	p.on(SYS_readlinkat, brokerUnless(stat));
	p.on(SYS_name_to_handle_at, stat ? ALLOW : error(EPERM));
	for (long number: { long(SYS_faccessat), long(SYS_faccessat2) }) {
		p.on(number, [&](Program& q) {
			if (read) {
				q.loadArgument(2);
				q.whenAnyBit(W_OK | X_OK, BROKER);
				q.result(ALLOW);
			} else {
				q.result(BROKER);
			}
		});
	}
	p.on(SYS_getxattr, brokerUnless(policy.always("file-read-xattr")));
	p.on(SYS_lgetxattr, brokerUnless(policy.always("file-read-xattr")));
	p.on(SYS_listxattr, brokerUnless(policy.always("file-read-xattr")));
	p.on(SYS_llistxattr, brokerUnless(policy.always("file-read-xattr")));
	p.on(SYS_inotify_add_watch, brokerUnless(read));
	p.on(SYS_mkdirat, brokerUnless(policy.always("file-write-create")));
	p.on(SYS_symlinkat, brokerUnless(policy.always("file-write-create")));
	p.on(SYS_mknodat, brokerUnless(policy.always("file-write-create") && policy.always("file-mknod")));
	p.on(SYS_unlinkat, brokerUnless(policy.always("file-write-unlink")));
	// always, because the broker keeps track of the sockets that lead out of the sandbox
#ifdef SYS_renameat
	p.on(SYS_renameat, BROKER);
#endif
	p.on(SYS_renameat2, BROKER);
	p.on(SYS_linkat, BROKER);
	p.on(SYS_truncate, brokerUnless(policy.always("file-write-data")));
	const bool mode = policy.always("file-write-mode") && policy.always("file-write-setugid");
	p.on(SYS_fchmod, brokerUnless(mode));
	p.on(SYS_fchmodat, brokerUnless(mode));
#ifdef SYS_fchmodat2
	p.on(SYS_fchmodat2, brokerUnless(mode));
#endif
	p.on(SYS_fchown, brokerUnless(policy.always("file-write-owner")));
	p.on(SYS_fchownat, brokerUnless(policy.always("file-write-owner")));
	p.on(SYS_utimensat, brokerUnless(policy.always("file-write-times")));
	for (long number: { long(SYS_setxattr), long(SYS_lsetxattr), long(SYS_fsetxattr), long(SYS_removexattr), long(SYS_lremovexattr), long(SYS_fremovexattr) }) {
		p.on(number, brokerUnless(policy.always("file-write-xattr") && policy.always("file-write-flags") && policy.always("file-write-acl")));
	}
#if __x86_64__
	for (long number: { long(SYS_open), long(SYS_creat), long(SYS_mkdir), long(SYS_rmdir), long(SYS_unlink), long(SYS_rename), long(SYS_link),
			long(SYS_symlink), long(SYS_mknod), long(SYS_chmod), long(SYS_chown), long(SYS_lchown) }) {
		p.on(number, BROKER);
	}
	for (long number: { long(SYS_stat), long(SYS_lstat), long(SYS_readlink) }) {
		p.on(number, brokerUnless(stat));
	}
	p.on(SYS_access, BROKER);
#endif

	p.on(SYS_ioctl, [&](Program& q) {
		q.loadArgument(1);
		// Typing into a terminal has no other use than to get out of a sandbox.
		SandboxPolicy::Subject subject;
		subject.setNumber(dserver_sandbox_key_ioctl_command, 0x80017472 /* TIOCSTI on Darwin */);
		if (!policy.always("file-ioctl") && !policy.check("file-ioctl", subject).allowed) {
			q.whenEqual(TIOCSTI, error(EPERM));
		}
		for (uint32_t command: std::initializer_list<uint32_t> { FIONREAD, FIONBIO, FIOASYNC, FIOCLEX, FIONCLEX, FIOQSIZE }) {
			q.whenEqual(command, ALLOW);
		}
		// of a socket (0x89..), which is no file
		q.statement(BPF_ALU | BPF_AND | BPF_K, 0xff00);
		q.whenEqual(0x8900, ALLOW);
		q.result(brokerUnless(policy.always("file-ioctl") && policy.always("file-write-flags") && policy.always("file-clone")));
	});

	// Programs and processes
	const auto exec = policy.always("process-exec") && policy.always("process-exec-interpreter") ? ALLOW :
		policy.never("process-exec") ? error(EPERM) : BROKER;
	p.on(SYS_execve, exec);
	p.on(SYS_execveat, exec == ALLOW ? ALLOW : error(EPERM));
	p.on(SYS_clone, [&](Program& q) {
		q.loadArgument(0);
		q.whenAnyBit(NAMESPACES, error(EPERM));
		const auto fork = policy.check("process-fork", {}).allowed;
		if (!fork) {
			q.statement(BPF_ALU | BPF_AND | BPF_K, CLONE_THREAD);
			q.whenEqual(0, error(EPERM));
		}
		q.result(ALLOW);
	});
	// its flags are in memory; the C libraries fall back to clone
	p.on(SYS_clone3, error(ENOSYS));
#if __x86_64__
	for (long number: { long(SYS_fork), long(SYS_vfork) }) {
		p.on(number, policy.check("process-fork", {}).allowed ? ALLOW : error(EPERM));
	}
#endif
	p.on(SYS_unshare, [&](Program& q) {
		q.loadArgument(0);
		q.whenAnyBit(NAMESPACES | 0x80 /* CLONE_NEWTIME */, error(EPERM));
		q.result(ALLOW);
	});

	// Signals. Landlock keeps them inside the sandbox; anything finer goes to the broker.
	auto signals = [&](std::initializer_list<int> targets) {
		SandboxPolicy::Subject subject;
		for (int target: targets) {
			subject.targets |= 1u << target;
		}
		return policy.check("signal", subject).allowed;
	};
	const bool signalSelf = signals({ dserver_sandbox_target_self, dserver_sandbox_target_same_sandbox });
	const bool signalSandbox = signals({ dserver_sandbox_target_same_sandbox });
	const bool signalOthers = signals({ dserver_sandbox_target_others });
	if (!signalOthers) {
		filter.landlockScopes |= LANDLOCK_SCOPE_SIGNAL;
	}
	const uint32_t signal = signalSelf && signalSandbox && signals({ dserver_sandbox_target_same_sandbox, dserver_sandbox_target_children }) &&
		(signalOthers || !signals({ dserver_sandbox_target_others, dserver_sandbox_target_children })) ? ALLOW : BROKER;
	for (long number: { long(SYS_kill), long(SYS_tkill), long(SYS_tgkill), long(SYS_rt_sigqueueinfo), long(SYS_rt_tgsigqueueinfo) }) {
		p.on(number, signal);
	}
	p.on(SYS_pidfd_send_signal, signal == ALLOW ? ALLOW : error(EPERM));

	// Settings of a process: its own (0) freely, another one's if it is in the sandbox.
	for (long number: { long(SYS_prlimit64), long(SYS_sched_setaffinity), long(SYS_sched_setscheduler), long(SYS_sched_setparam), long(SYS_sched_setattr) }) {
		p.on(number, [&](Program& q) {
			q.loadArgument(0);
			q.whenEqual(0, ALLOW);
			q.result(BROKER);
		});
	}
	for (long number: { long(SYS_setpriority), long(SYS_ioprio_set) }) {
		p.on(number, [&](Program& q) {
			q.loadArgument(0);
			q.jump(BPF_JMP | BPF_JEQ | BPF_K, number == SYS_setpriority ? int(PRIO_PROCESS) : 1 /* IOPRIO_WHO_PROCESS */, 1, 0);
			q.result(error(EPERM));
			q.loadArgument(1);
			q.whenEqual(0, ALLOW);
			q.result(BROKER);
		});
	}

	// Sockets. Creating one reaches nothing: connecting, binding and sending do. Each thread has
	// a socket to darlingserver, so AF_UNIX always works here; the policy's system-socket is
	// checked where the program's own sockets are made.
	p.on(SYS_socket, [&](Program& q) {
		q.loadArgument(0);
		q.whenEqual(AF_UNIX, ALLOW);
		q.whenEqual(AF_INET, ALLOW);
		q.whenEqual(AF_INET6, ALLOW);
		q.jump(BPF_JMP | BPF_JEQ | BPF_K, AF_NETLINK, 0, 3);
		q.loadArgument(2);
		q.whenEqual(0 /* NETLINK_ROUTE */, ALLOW);
		q.result(error(EPERM));
	});
	p.on(SYS_connect, BROKER);
	p.on(SYS_bind, BROKER);
	p.on(SYS_listen, brokerUnless(policy.always("network-inbound")));
	p.on(SYS_accept, brokerUnless(policy.always("network-inbound")));
	p.on(SYS_accept4, brokerUnless(policy.always("network-inbound")));
	p.on(SYS_sendto, [&](Program& q) {
		if (!policy.always("network-outbound")) {
			// with an address
			q.loadArgument(4);
			q.whenAnyBit(0xffffffff, BROKER);
			q.loadArgument(4, true);
			q.whenAnyBit(0xffffffff, BROKER);
		}
		q.result(ALLOW);
	});
	p.on(SYS_sendmsg, brokerUnless(policy.always("network-outbound")));
	p.on(SYS_sendmmsg, policy.always("network-outbound") ? ALLOW : error(ENOSYS));

	// System V IPC: names are numbers that no filter of the language can tell apart.
	for (long number: { long(SYS_shmget), long(SYS_shmat), long(SYS_shmdt), long(SYS_shmctl) }) {
		p.on(number, constant("ipc-sysv-shm"));
	}
	for (long number: { long(SYS_semget), long(SYS_semop), long(SYS_semtimedop), long(SYS_semctl) }) {
		p.on(number, constant("ipc-sysv-sem"));
	}
	for (long number: { long(SYS_msgget), long(SYS_msgsnd), long(SYS_msgrcv), long(SYS_msgctl) }) {
		p.on(number, constant("ipc-sysv-msg"));
	}

	// Calls that callers expect to fail when they may not make them.
	for (long number: { long(SYS_mount), long(SYS_umount2), long(SYS_pivot_root), long(SYS_chroot), long(SYS_setns), long(SYS_open_by_handle_at),
			long(SYS_fanotify_init), long(SYS_fanotify_mark), long(SYS_bpf), long(SYS_perf_event_open), long(SYS_userfaultfd), long(SYS_syslog),
			long(SYS_sethostname), long(SYS_setdomainname), long(SYS_settimeofday), long(SYS_clock_settime), long(SYS_reboot), long(SYS_swapon),
			long(SYS_swapoff), long(SYS_acct), long(SYS_quotactl), long(SYS_keyctl), long(SYS_add_key), long(SYS_request_key) }) {
		p.on(number, error(EPERM));
	}

	p.result(error(ENOSYS));

	filter.landlockScopes |= LANDLOCK_SCOPE_ABSTRACT_UNIX_SOCKET;
	filter.program = std::move(p.code);
	return filter;
}
