// The process list of pkill.c for a system without the private libsysmon: it comes from the KERN_PROC_ALL and
// KERN_PROCARGS2 sysctls, as that of ps(1) does. The names are those pkill.c uses; the values of the attributes are
// positions in a row of this file and have nothing to do with libsysmon's.

#ifndef _PKILL_PROCESS_TABLE_H_
#define _PKILL_PROCESS_TABLE_H_

#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>
#include <sys/proc_info.h>
#include <xpc/xpc.h>

typedef xpc_object_t sysmon_table_t;
typedef xpc_object_t sysmon_row_t;

enum {
	SYSMON_ATTR_PROC_PID,
	SYSMON_ATTR_PROC_FLAGS,
	SYSMON_ATTR_PROC_UID,
	SYSMON_ATTR_PROC_COMM,
	SYSMON_ATTR_PROC_ARGUMENTS,
	SYSMON_ATTR_PROC_RUID,
	SYSMON_ATTR_PROC_RGID,
	SYSMON_ATTR_PROC_PPID,
	SYSMON_ATTR_PROC_PGID,
	SYSMON_ATTR_PROC_TDEV,
	SYSMON_ATTR_PROC_START,
	SYSMON_ATTR_PROC_COUNT
};

static inline size_t sysmon_table_get_count(sysmon_table_t table) { return xpc_array_get_count(table); }
static inline sysmon_row_t sysmon_table_get_row(sysmon_table_t table, size_t index) { return xpc_array_get_value(table, index); }
static inline void sysmon_release(xpc_object_t object) { xpc_release(object); }

static inline xpc_object_t sysmon_row_get_value(sysmon_row_t row, int attribute)
{
	xpc_object_t value = xpc_array_get_value(row, attribute);
	return xpc_get_type(value) == XPC_TYPE_NULL ? NULL : value;
}

// The arguments, or null for a process of another user or one that has ended.
static xpc_object_t copy_arguments(pid_t pid, char *buffer, size_t capacity)
{
	int mib[] = { CTL_KERN, KERN_PROCARGS2, pid };
	size_t size = capacity;
	int argc;
	if (sysctl(mib, 3, buffer, &size, NULL, 0) == -1 || size < sizeof(argc))
		return xpc_null_create();
	memcpy(&argc, buffer, sizeof(argc));

	// argc, the path of the executable, padding of zeroes, the arguments
	const char *p = buffer + sizeof(argc), *end = buffer + size;
	p += strnlen(p, end - p);
	while (p < end && *p == '\0')
		p++;
	xpc_object_t arguments = xpc_array_create(NULL, 0);
	for (int i = 0; i < argc && p < end; i++) {
		const size_t length = strnlen(p, end - p);
		if (p + length == end)
			break;
		xpc_array_set_string(arguments, XPC_ARRAY_APPEND, p);
		p += length + 1;
	}
	return arguments;
}

static void append(xpc_object_t row, xpc_object_t value)
{
	xpc_array_append_value(row, value);
	xpc_release(value);
}

static sysmon_table_t copy_process_info(void)
{
	int mib[] = { CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0 };
	struct kinfo_proc *processes = NULL;
	size_t size = 0;
	for (;;) {
		if (sysctl(mib, 4, NULL, &size, NULL, 0) == -1)
			return NULL;
		size += size / 8 + sizeof(*processes);
		processes = reallocf(processes, size);
		if (processes == NULL)
			return NULL;
		if (sysctl(mib, 4, processes, &size, NULL, 0) == 0)
			break;
		if (errno != ENOMEM) {
			free(processes);
			return NULL;
		}
	}

	int arg_max = 0;
	size_t int_size = sizeof(arg_max);
	int arg_mib[] = { CTL_KERN, KERN_ARGMAX };
	char *buffer = NULL;
	if (sysctl(arg_mib, 2, &arg_max, &int_size, NULL, 0) == -1 || (buffer = malloc(arg_max)) == NULL) {
		free(processes);
		return NULL;
	}

	sysmon_table_t table = xpc_array_create(NULL, 0);
	for (size_t i = 0; i < size / sizeof(*processes); i++) {
		const struct extern_proc *proc = &processes[i].kp_proc;
		const struct eproc *extra = &processes[i].kp_eproc;
		uint64_t flags = 0;
		if (proc->p_flag & P_SYSTEM)
			flags |= PROC_FLAG_SYSTEM;
		if (proc->p_flag & P_CONTROLT)
			flags |= PROC_FLAG_CONTROLT;

		// in the order of the attributes
		xpc_object_t row = xpc_array_create(NULL, 0);
		append(row, xpc_uint64_create(proc->p_pid));
		append(row, xpc_uint64_create(flags));
		append(row, xpc_uint64_create(extra->e_ucred.cr_uid));
		append(row, xpc_string_create(proc->p_comm));
		append(row, copy_arguments(proc->p_pid, buffer, arg_max));
		append(row, xpc_uint64_create(extra->e_pcred.p_ruid));
		append(row, xpc_uint64_create(extra->e_pcred.p_rgid));
		append(row, xpc_uint64_create(extra->e_ppid));
		append(row, xpc_uint64_create(extra->e_pgid));
		append(row, xpc_uint64_create(extra->e_tdev));
		append(row, xpc_date_create(proc->p_starttime.tv_sec * 1000000000LL + proc->p_starttime.tv_usec * 1000LL));
		append(table, row);
	}
	free(buffer);
	free(processes);
	return table;
}

#endif
