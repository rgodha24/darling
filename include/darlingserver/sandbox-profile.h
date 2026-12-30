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

#ifndef _DARLINGSERVER_SANDBOX_PROFILE_H_
#define _DARLINGSERVER_SANDBOX_PROFILE_H_

#include <stdint.h>

/*
 * A compiled sandbox profile: what libsandbox makes of the profile language and
 * darlingserver enforces. The format is Darling's own (macOS documents none).
 *
 *   header | rules | nodes | strings
 *
 * Every string is an offset into the string area and is NUL-terminated there.
 * A node's children follow each other and come after the node itself.
 * Rules are in the order of the profile; the last one that matches decides.
 */

#define DSERVER_SANDBOX_MAGIC      0x31425344u /* "DSB1" */
#define DSERVER_SANDBOX_NO_NODE    0xffffffffu
#define DSERVER_SANDBOX_MAX_SIZE   (4u << 20)
#define DSERVER_SANDBOX_MAX_DEPTH  64

typedef struct dserver_sandbox_header {
	uint32_t magic;
	uint32_t rule_count;
	uint32_t node_count;
	uint32_t string_size;
} dserver_sandbox_header_t;

enum { dserver_sandbox_allow = 0, dserver_sandbox_deny = 1 };

typedef struct dserver_sandbox_rule {
	uint32_t operation; /* string: a name, a name ending in '*', or "default" */
	uint8_t action;
	uint8_t signal;     /* Darwin signal sent to a process that is denied, or 0 */
	uint16_t reserved;
	uint32_t node;      /* DSERVER_SANDBOX_NO_NODE: no filter */
} dserver_sandbox_rule_t;

enum {
	dserver_sandbox_node_all = 0, /* a: first child, b: child count */
	dserver_sandbox_node_any,
	dserver_sandbox_node_not,
	dserver_sandbox_node_string,  /* key, match, a: string */
	dserver_sandbox_node_number,  /* key, a: low half, b: high half */
	dserver_sandbox_node_address, /* key: end, match: protocol, a: host, b: port */
};

typedef struct dserver_sandbox_node {
	uint8_t type;
	uint8_t key;
	uint8_t match;
	uint8_t reserved;
	uint32_t a;
	uint32_t b;
} dserver_sandbox_node_t;

enum {
	dserver_sandbox_match_literal = 0,
	dserver_sandbox_match_prefix,
	dserver_sandbox_match_subpath,
	dserver_sandbox_match_ancestor,
	dserver_sandbox_match_regex,
};

enum {
	dserver_sandbox_remote = 0,
	dserver_sandbox_local = 1,
};

enum {
	dserver_sandbox_ip = 0,
	dserver_sandbox_tcp = 1,
	dserver_sandbox_udp = 2,
	dserver_sandbox_unix = 3,
	dserver_sandbox_ip4 = 0x10, /* added to one of the above */
	dserver_sandbox_ip6 = 0x20,
};

#define DSERVER_SANDBOX_ANY_PORT 0xffffffffu
enum { dserver_sandbox_any_host = 0, dserver_sandbox_localhost = 1 };

/* What a string or a number is compared with */
enum {
	dserver_sandbox_key_path = 0,
	dserver_sandbox_key_extension,
	dserver_sandbox_key_global_name,
	dserver_sandbox_key_local_name,
	dserver_sandbox_key_xpc_service_name,
	dserver_sandbox_key_ipc_posix_name,
	dserver_sandbox_key_sysctl_name,
	dserver_sandbox_key_iokit_class,
	dserver_sandbox_key_iokit_property,
	dserver_sandbox_key_preference_domain,
	dserver_sandbox_key_mac_policy_name,
	dserver_sandbox_key_right_name,
	dserver_sandbox_key_control_name,
	dserver_sandbox_key_iokit_connection,
	dserver_sandbox_key_system_attribute,
	dserver_sandbox_string_key_count,

	dserver_sandbox_key_vnode_type = 32,
	dserver_sandbox_key_target,
	dserver_sandbox_key_socket_domain,
	dserver_sandbox_key_socket_type,
	dserver_sandbox_key_socket_protocol,
	dserver_sandbox_key_ioctl_command,
	dserver_sandbox_key_fcntl_command,
	dserver_sandbox_key_fsctl_command,
	dserver_sandbox_key_mac_syscall_number,
	dserver_sandbox_key_file_mode,
	dserver_sandbox_number_key_end,
};

enum {
	dserver_sandbox_vnode_regular = 1,
	dserver_sandbox_vnode_directory,
	dserver_sandbox_vnode_block_device,
	dserver_sandbox_vnode_character_device,
	dserver_sandbox_vnode_symlink,
	dserver_sandbox_vnode_socket,
	dserver_sandbox_vnode_fifo,
	dserver_sandbox_vnode_tty,
};

/* Who the other process of an operation is. Self is also in the same sandbox. */
enum {
	dserver_sandbox_target_self = 1,
	dserver_sandbox_target_same_sandbox,
	dserver_sandbox_target_others,
	dserver_sandbox_target_children,
};

/* A number of dserver_sandbox_key_socket_domain in a check has the type and the protocol as well */
#define DSERVER_SANDBOX_SOCKET(domain, type, protocol) \
	((uint64_t) (uint16_t) (domain) | (uint64_t) (uint16_t) (type) << 16 | (uint64_t) (uint32_t) (protocol) << 32)

/* The fifth argument of an fstatat() that is a step of a path walk (see vchroot_userspace.c) */
#define DSERVER_SANDBOX_PATH_WALK 0x4b4c4157

/*
 * The operations. Flags:
 *   E  only a rule that names the operation (or a wildcard of it) decides about it; "default"
 *      does not. Public evidence for system-fcntl: OpenAI Codex's seatbelt.rs ("Even
 *      deny-default needs this explicit deny"). The same file denies file-link and file-clone by
 *      name on top of (deny default), and cargo and pnpm make hard links under its (deny default)
 *      policy, which allows neither. The others are the ones published profiles with (deny
 *      default) deny by name (WebKit's com.apple.WebProcess.sb.in).
 *      mach-per-user-lookup is the way to the launchd of the user, which makes the mach-lookup check
 *      itself: Chromium's common.sb has (deny default), allows names with mach-lookup and never this.
 *   U  Darling has the facility but nothing here can hold a process back from it, so a profile
 *      that denies it by name does not compile.
 *   A  Darling has no such facility (or it needs a privilege that a sandboxed process can never
 *      have), so there is nothing to deny.
 */
#define DSERVER_SANDBOX_OP_EXPLICIT      1
#define DSERVER_SANDBOX_OP_UNENFORCEABLE 2
#define DSERVER_SANDBOX_OP_ABSENT        4

#define DSERVER_SANDBOX_OPERATIONS(X) \
	X("file-read-data", 0) \
	X("file-read-metadata", 0) \
	X("file-read-xattr", 0) \
	X("file-test-existence", 0) \
	X("file-write-acl", 0) \
	X("file-write-create", 0) \
	X("file-write-data", 0) \
	X("file-write-flags", 0) \
	X("file-write-mode", 0) \
	X("file-write-mount", DSERVER_SANDBOX_OP_ABSENT) \
	X("file-write-owner", 0) \
	X("file-write-setugid", 0) \
	X("file-write-times", 0) \
	X("file-write-umount", DSERVER_SANDBOX_OP_ABSENT) \
	X("file-write-unlink", 0) \
	X("file-write-xattr", 0) \
	X("file-chroot", DSERVER_SANDBOX_OP_ABSENT) \
	X("file-clone", DSERVER_SANDBOX_OP_EXPLICIT) \
	X("file-ioctl", 0) \
	X("file-issue-extension", 0) \
	X("file-link", DSERVER_SANDBOX_OP_EXPLICIT) \
	X("file-map-executable", DSERVER_SANDBOX_OP_EXPLICIT | DSERVER_SANDBOX_OP_UNENFORCEABLE) \
	X("file-mknod", 0) \
	X("file-mount", DSERVER_SANDBOX_OP_ABSENT) \
	X("file-mount-update", DSERVER_SANDBOX_OP_ABSENT) \
	X("file-revoke", DSERVER_SANDBOX_OP_ABSENT) \
	X("file-search", DSERVER_SANDBOX_OP_ABSENT) \
	X("file-unmount", DSERVER_SANDBOX_OP_ABSENT) \
	X("process-exec", 0) \
	X("process-exec-interpreter", 0) \
	X("process-fork", 0) \
	X("process-info-codesignature", 0) \
	X("process-info-dirtycontrol", 0) \
	X("process-info-listpids", 0) \
	X("process-info-pidfdinfo", 0) \
	X("process-info-pidfileportinfo", 0) \
	X("process-info-pidinfo", 0) \
	X("process-info-rusage", 0) \
	X("process-info-setcontrol", 0) \
	X("signal", 0) \
	X("sysctl-read", 0) \
	X("sysctl-write", 0) \
	X("mach-lookup", 0) \
	X("mach-register", 0) \
	X("mach-per-user-lookup", DSERVER_SANDBOX_OP_EXPLICIT) \
	X("mach-cross-domain-lookup", DSERVER_SANDBOX_OP_ABSENT) \
	X("mach-priv-host-port", DSERVER_SANDBOX_OP_ABSENT) \
	X("mach-priv-task-port", 0) \
	X("mach-task-name", 0) \
	X("mach-issue-extension", 0) \
	X("mach-host-exception-port-set", DSERVER_SANDBOX_OP_EXPLICIT | DSERVER_SANDBOX_OP_UNENFORCEABLE) \
	X("mach-host-special-port-set", DSERVER_SANDBOX_OP_EXPLICIT | DSERVER_SANDBOX_OP_UNENFORCEABLE) \
	X("mach-message-send", DSERVER_SANDBOX_OP_EXPLICIT | DSERVER_SANDBOX_OP_UNENFORCEABLE) \
	X("network-bind", 0) \
	X("network-inbound", 0) \
	X("network-outbound", 0) \
	X("system-socket", 0) \
	X("ipc-posix-issue-extension", DSERVER_SANDBOX_OP_ABSENT) \
	X("ipc-posix-sem-create", 0) \
	X("ipc-posix-sem-open", 0) \
	X("ipc-posix-sem-post", 0) \
	X("ipc-posix-sem-unlink", 0) \
	X("ipc-posix-sem-wait", 0) \
	X("ipc-posix-shm-read-data", 0) \
	X("ipc-posix-shm-read-metadata", 0) \
	X("ipc-posix-shm-write-create", 0) \
	X("ipc-posix-shm-write-data", 0) \
	X("ipc-posix-shm-write-unlink", 0) \
	X("ipc-sysv-msg", 0) \
	X("ipc-sysv-sem", 0) \
	X("ipc-sysv-shm", 0) \
	X("job-creation", 0) \
	X("pseudo-tty", 0) \
	X("iokit-get-properties", DSERVER_SANDBOX_OP_EXPLICIT) \
	X("iokit-open", 0) \
	X("iokit-open-service", 0) \
	X("iokit-open-user-client", 0) \
	X("iokit-issue-extension", 0) \
	X("iokit-set-properties", DSERVER_SANDBOX_OP_ABSENT) \
	X("user-preference-read", 0) \
	X("user-preference-write", 0) \
	X("managed-preference-read", 0) \
	X("system-fcntl", DSERVER_SANDBOX_OP_EXPLICIT) \
	X("system-fsctl", 0) \
	X("system-mac-syscall", DSERVER_SANDBOX_OP_EXPLICIT) \
	X("generic-issue-extension", 0) \
	X("appleevent-send", 0) \
	X("lsopen", 0) \
	X("distributed-notification-post", 0) \
	X("authorization-right-obtain", 0) \
	X("darwin-notification-post", DSERVER_SANDBOX_OP_EXPLICIT | DSERVER_SANDBOX_OP_UNENFORCEABLE) \
	X("dynamic-code-generation", DSERVER_SANDBOX_OP_EXPLICIT | DSERVER_SANDBOX_OP_UNENFORCEABLE) \
	X("socket-ioctl", DSERVER_SANDBOX_OP_EXPLICIT | DSERVER_SANDBOX_OP_UNENFORCEABLE) \
	X("socket-option-get", DSERVER_SANDBOX_OP_EXPLICIT | DSERVER_SANDBOX_OP_UNENFORCEABLE) \
	X("socket-option-set", DSERVER_SANDBOX_OP_EXPLICIT | DSERVER_SANDBOX_OP_UNENFORCEABLE) \
	X("syscall-unix", DSERVER_SANDBOX_OP_EXPLICIT | DSERVER_SANDBOX_OP_UNENFORCEABLE) \
	X("syscall-mach", DSERVER_SANDBOX_OP_EXPLICIT | DSERVER_SANDBOX_OP_UNENFORCEABLE) \
	X("syscall-mig", DSERVER_SANDBOX_OP_EXPLICIT | DSERVER_SANDBOX_OP_UNENFORCEABLE) \
	X("xpc-message-send", DSERVER_SANDBOX_OP_EXPLICIT | DSERVER_SANDBOX_OP_UNENFORCEABLE) \
	X("boot-arg-set", DSERVER_SANDBOX_OP_ABSENT) \
	X("device-camera", DSERVER_SANDBOX_OP_ABSENT) \
	X("device-microphone", DSERVER_SANDBOX_OP_EXPLICIT | DSERVER_SANDBOX_OP_UNENFORCEABLE) \
	X("fs-snapshot-create", DSERVER_SANDBOX_OP_ABSENT) \
	X("fs-snapshot-delete", DSERVER_SANDBOX_OP_ABSENT) \
	X("fs-snapshot-mount", DSERVER_SANDBOX_OP_ABSENT) \
	X("fs-snapshot-revert", DSERVER_SANDBOX_OP_ABSENT) \
	X("hid-control", DSERVER_SANDBOX_OP_ABSENT) \
	X("load-unsigned-code", DSERVER_SANDBOX_OP_EXPLICIT | DSERVER_SANDBOX_OP_UNENFORCEABLE) \
	X("nvram-delete", DSERVER_SANDBOX_OP_ABSENT) \
	X("nvram-get", DSERVER_SANDBOX_OP_ABSENT) \
	X("nvram-set", DSERVER_SANDBOX_OP_ABSENT) \
	X("qtn-download", DSERVER_SANDBOX_OP_ABSENT) \
	X("qtn-sandbox", DSERVER_SANDBOX_OP_ABSENT) \
	X("qtn-user", DSERVER_SANDBOX_OP_ABSENT) \
	X("system-acct", DSERVER_SANDBOX_OP_ABSENT) \
	X("system-audit", DSERVER_SANDBOX_OP_ABSENT) \
	X("system-automount", DSERVER_SANDBOX_OP_ABSENT) \
	X("system-chud", DSERVER_SANDBOX_OP_ABSENT) \
	X("system-debug", DSERVER_SANDBOX_OP_ABSENT) \
	X("system-info", DSERVER_SANDBOX_OP_ABSENT) \
	X("system-kext-load", DSERVER_SANDBOX_OP_ABSENT) \
	X("system-kext-query", DSERVER_SANDBOX_OP_ABSENT) \
	X("system-kext-unload", DSERVER_SANDBOX_OP_ABSENT) \
	X("system-lcid", DSERVER_SANDBOX_OP_ABSENT) \
	X("system-nfssvc", DSERVER_SANDBOX_OP_ABSENT) \
	X("system-package-check", DSERVER_SANDBOX_OP_ABSENT) \
	X("system-privilege", DSERVER_SANDBOX_OP_ABSENT) \
	X("system-reboot", DSERVER_SANDBOX_OP_ABSENT) \
	X("system-sched", 0) \
	X("system-set-time", DSERVER_SANDBOX_OP_ABSENT) \
	X("system-suspend-resume", DSERVER_SANDBOX_OP_ABSENT) \
	X("system-swap", DSERVER_SANDBOX_OP_ABSENT) \
	X("system-write-bootstrap", DSERVER_SANDBOX_OP_ABSENT)

#endif /* _DARLINGSERVER_SANDBOX_PROFILE_H_ */
