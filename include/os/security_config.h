/*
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
#ifndef __OS_SECURITY_CONFIG__
#define __OS_SECURITY_CONFIG__

#include <Availability.h>
#include <os/base.h>
#include <stdint.h>
#include <sys/cdefs.h>
#include <sys/types.h>
#include <mach/mach_types.h>

__BEGIN_DECLS

// The security features that are enabled for a process. The values are those of Apple's published libplatform.
__API_AVAILABLE(macos(26.0), ios(26.0), tvos(26.0), watchos(26.0))
OS_OPTIONS(os_security_config, uint64_t,
	OS_SECURITY_CONFIG_NONE = 0x0,
	OS_SECURITY_CONFIG_HARDENED_HEAP OS_SWIFT_NAME(hardenedHeap) = 0x1,
	OS_SECURITY_CONFIG_TPRO OS_SWIFT_NAME(trustedPathReadOnly) = 0x2,
	OS_SECURITY_CONFIG_SCRIPT_RESTRICTIONS OS_SWIFT_NAME(scriptRestrictions) = 0x40,
	OS_SECURITY_CONFIG_GUARD_OBJECTS OS_SWIFT_NAME(guardObjects) = 0x100,
);

// The features of the calling process. Does not fail.
__API_AVAILABLE(macos(26.0), ios(26.0), tvos(26.0), watchos(26.0))
OS_EXPORT OS_NOTHROW
os_security_config_t os_security_config_get(void);

// The features of another process: 0 and *config on success, otherwise -1.
__API_AVAILABLE(macos(26.0), ios(26.0), tvos(26.0), watchos(26.0))
OS_EXPORT OS_NOTHROW OS_NONNULL_ALL
int os_security_config_get_for_proc(pid_t pid, os_security_config_t *config);

__API_AVAILABLE(macos(26.0), ios(26.0), tvos(26.0), watchos(26.0))
OS_EXPORT OS_NOTHROW OS_NONNULL_ALL
int os_security_config_get_for_task(task_t task, os_security_config_t *config);

__END_DECLS

#endif
