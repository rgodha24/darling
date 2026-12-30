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
#include <os/security_config.h>
#include <mach/mach.h>
#include <mach/mach_traps.h>
#include <unistd.h>

// Darling's kernel layer enables none of these features for any process, whatever its entitlements ask for, so an
// empty set is the state of every process there is.
// Test: darling/tests/security-config.c

os_security_config_t os_security_config_get(void)
{
	return OS_SECURITY_CONFIG_NONE;
}

int os_security_config_get_for_proc(pid_t pid, os_security_config_t *config)
{
	if (pid <= 0 || getpgid(pid) == -1)
		return -1;
	*config = OS_SECURITY_CONFIG_NONE;
	return 0;
}

int os_security_config_get_for_task(task_t task, os_security_config_t *config)
{
	int pid = -1;

	if (pid_for_task(task, &pid) != KERN_SUCCESS)
		return -1;
	return os_security_config_get_for_proc(pid, config);
}
