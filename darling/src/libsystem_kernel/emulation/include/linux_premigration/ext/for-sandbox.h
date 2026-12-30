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

#ifndef _DARLING_EMULATION_FOR_SANDBOX_H_
#define _DARLING_EMULATION_FOR_SANDBOX_H_

#include <darling/emulation/common/base.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <darlingserver/sandbox-profile.h>

CPP_EXTERN_BEGIN

// The sandbox of a process, for libsandbox, libsystem_sandbox and the parts of the emulation that serve what is no
// object of the Linux kernel (a sysctl name, for one). darlingserver has the policy; Linux and the broker of the
// sandbox enforce it on every system call (see darlingserver's sandbox-filter.cpp and sandbox-broker.cpp).

/**
 * Holds the calling process, all its threads and everything it starts from now on to a compiled profile
 * (<darlingserver/sandbox-profile.h>). This cannot be undone. Returns 0 or a BSD errno value; when it fails, nothing
 * is enforced and the process must not go on as if it were. `EPERM`: it is in a sandbox already.
 */
VISIBLE
int __darling_sandbox_apply(const void* profile, size_t size);

/**
 * Asks darlingserver whether the sandbox of a process (0: the caller) denies an operation. The keys say what the
 * string and the number are (dserver_sandbox_key_...); a string key below 0 and a number key of 0 mean none.
 * Returns 0 or a BSD errno value.
 */
VISIBLE
int __darling_sandbox_check(int32_t pid, const char* operation, int string_key, const char* string,
	int number_key, uint64_t number, bool* denied);

/** Whether the caller may be in a sandbox. Costs no call to darlingserver. */
bool __darling_sandboxed(void);

/** 0 when the caller may do this, otherwise a negative BSD errno value: `EPERM` when its sandbox denies it. */
long __darling_sandbox_require(const char* operation, int string_key, const char* string, int number_key, uint64_t number);
/** The same for a file that a Linux path names. */
long __darling_sandbox_require_path(const char* operation, const char* linux_path);
long __darling_sandbox_require_fcntl(int command);

/**
 * Sets @p applied to whether the process with ID @p pid, or one of the
 * processes it descends from, applied a sandbox profile. Fails with `ESRCH`
 * when there is no such process (including any `pid <= 0`).
 */
VISIBLE
int __darling_sandbox_is_applied(int32_t pid, bool* applied);

CPP_EXTERN_END

#endif // _DARLING_EMULATION_FOR_SANDBOX_H_
