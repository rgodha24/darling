#include <darling/emulation/xnu_syscall/bsd/impl/misc/sysctl.h>

#include <sys/errno.h>
#include <stddef.h>
#include <limits.h>

#include <darling/emulation/common/base.h>
#include <darling/emulation/conversion/errno.h>
#include <darling/emulation/common/simple.h>
#include <darling/emulation/linux_premigration/ext/for-sandbox.h>
#include <darling/emulation/conversion/misc/sysctl_inc.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/sysctl_hw.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/sysctl_unspec.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/sysctl_kern.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/sysctl_machdep.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/sysctl_sysctl.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/sysctl_net.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/sysctl_vm.h>
#include <darling/emulation/xnu_syscall/bsd/helper/misc/sysctl_security.h>

extern char *strchr(const char *s, int c);
extern int strncmp(const char *s1, const char *s2, __SIZE_TYPE__ n);
extern int strcmp(const char *s1, const char *s2);
extern int strlcpy(char* dst, const char* src, __SIZE_TYPE__ n);
extern __SIZE_TYPE__ strlen(const char* src);
extern void* memcpy(void* dst, const void* src, __SIZE_TYPE__ n);
extern char* strtok_r(char* str, const char* delim, char** saveptr);

#define _CTL_SYSCTL	100
// XNU's "security" node is OID_AUTO; any number no other top-level node uses
#define _CTL_SECURITY	0x7000

const struct known_sysctl sysctls_global[] = {
	{ .oid = CTL_UNSPEC, .type = CTLTYPE_NODE, .exttype = "", .name = "unspec", .subctls = sysctls_unspec },
	{ .oid = CTL_HW, .type = CTLTYPE_NODE, .exttype = "", .name = "hw", .subctls = sysctls_hw },
	{ .oid = CTL_KERN, .type = CTLTYPE_NODE, .exttype = "", .name = "kern", .subctls = sysctls_kern },
	{ .oid = CTL_MACHDEP, .type = CTLTYPE_NODE, .exttype = "", .name = "machdep", .subctls = sysctls_machdep },
	{ .oid = _CTL_SYSCTL, .type = CTLTYPE_NODE, .exttype = "", .name = "sysctl", .subctls = sysctls_sysctl },
	{ .oid = CTL_NET, .type = CTLTYPE_NODE, .exttype = "", .name = "net", .subctls = sysctls_net },
	{ .oid = CTL_VM, .type = CTLTYPE_NODE, .exttype = "", .name = "vm", .subctls = sysctls_vm },
	{ .oid = _CTL_SECURITY, .type = CTLTYPE_NODE, .exttype = "", .name = "security", .subctls = sysctls_security },
	{ .oid = -1 }, /* terminating entry */
};

const struct known_sysctl sysctls_root = {
	.oid = 0, .type = CTLTYPE_NODE, .exttype = "", .name = "", .subctls = sysctls_global
};

long copyout_string(const char* str, char* out, unsigned long* out_len)
{
	// as on XNU, the reported length includes the terminating NUL
	unsigned long len = strlen(str) + 1;

	if (out != NULL && out_len != NULL)
	{
		// sysctl(3): a buffer too small for the value is ENOMEM
		if (*out_len < len)
			return -ENOMEM;
		memcpy(out, str, len);
	}

	if (out_len != NULL)
		*out_len = len;
	return 0;
}

long copyout_string_truncated(const char* str, char* out, unsigned long* out_len)
{
	// kern.hostname and kern.domainname truncate instead (as XNU does for
	// them); gethostname() relies on that
	unsigned long len = strlen(str) + 1;

	if (out != NULL && out_len != NULL)
	{
		strlcpy(out, str, *out_len);
		if (len > *out_len)
			len = *out_len;
	}

	if (out_len != NULL)
		*out_len = len;
	return 0;
}

static long sandbox_allows(const char* name, bool writes)
{
	long error = __darling_sandbox_require("sysctl-read", dserver_sandbox_key_sysctl_name, name, 0, 0);
	if (error == 0 && writes)
		error = __darling_sandbox_require("sysctl-write", dserver_sandbox_key_sysctl_name, name, 0, 0);
	return error;
}

// The name that a sandbox profile knows a sysctl by: as sysctl_root() in XNU's kern_newsysctl.c makes it, the names of
// the nodes and then the numbers that are arguments of the handler.
static long sandbox_allows_numbers(const int* name, unsigned int nlen, bool writes)
{
	// <sys/sysctl.h>, KERN_PROC_*
	static const char* const selectors[] = { "all", "pid", "pgrp", "session", "tty", "uid", "ruid", "lcid" };
	const struct known_sysctl* current = &sysctls_root;
	char text[256];
	size_t used = 0;

	// libc's sysctlbyname() asks for the numbers of a name first. That gives nothing away, and profiles that only allow the
	// name itself (OpenAI Codex's seatbelt_base_policy.sbpl for kern.sysv.semmns, tested with getconf) work on macOS.
	if (nlen == 2 && name[0] == CTL_UNSPEC && name[1] == 3 /* name to number */)
		return 0;

	text[0] = '\0';
	for (unsigned int i = 0; i < nlen; i++)
	{
		const struct known_sysctl* next = NULL;
		const char* part = NULL;
		char number[12];

		for (int j = 0; current != NULL && current->type == CTLTYPE_NODE && current->subctls[j].oid != -1; j++)
		{
			if (current->subctls[j].oid == name[i])
				next = &current->subctls[j];
		}
		if (next != NULL)
			part = next->name;
		else if (i == 2 && name[0] == CTL_KERN && name[1] == KERN_PROC && name[2] >= 0 && name[2] < 8)
			part = selectors[name[2]];
		if (part == NULL)
		{
			__simple_snprintf(number, sizeof(number), "%d", name[i]);
			part = number;
		}
		current = next;
		used += __simple_snprintf(text + used, sizeof(text) - used, i == 0 ? "%s" : ".%s", part);
		if (used >= sizeof(text) - 1)
			return -ENAMETOOLONG;
	}
	long error = sandbox_allows(text, writes);

	// In XNU's kern_mib.c these numbers belong to nodes of their own, hw.pagesize_compat and so on, next to the ones
	// that only have a name. Chromium's common.sb allows just the former. Here a name and its number are one node, so
	// either is enough.
	if (error != 0 && nlen == 2 && name[0] == CTL_HW)
	{
		switch (name[1])
		{
			case HW_PAGESIZE: case HW_BUS_FREQ: case HW_CPU_FREQ: case HW_CACHELINE: case HW_L1ICACHESIZE:
			case HW_L1DCACHESIZE: case HW_L2CACHESIZE: case HW_L3CACHESIZE: case HW_TB_FREQ:
				if (strlcpy(text + used, "_compat", sizeof(text) - used) < sizeof(text) - used)
					error = sandbox_allows(text, writes);
				break;
		}
	}
	return error;
}

long sys_sysctl(int* name, unsigned int nlen, void* old,
		unsigned long* oldlen, void* _new, unsigned long newlen)
{
	int i;
	const struct known_sysctl* current = &sysctls_root;

	// __simple_printf("sysctl %d,%d\n", name[0], name[1]);

	for (i = 0; i < nlen; i++)
	{
		int j;
		const struct known_sysctl* next = NULL;

		for (j = 0; current->subctls[j].oid != -1; j++)
		{
			if (current->subctls[j].oid == name[i])
			{
				next = &current->subctls[j];
				break;
			}
		}

		if (!next)
		{
			// __simple_printf("%d not found in %s\n", name[i], current->name);
			return -ENOENT;
		}

		current = next;
		if (next->type != CTLTYPE_NODE)
			break;
	}

	if (current->type == CTLTYPE_NODE)
	{
		// __simple_printf("-->ISDIR: %s\n", current->name);
		return -EISDIR;
	}

	if (__darling_sandboxed())
	{
		long error = sandbox_allows_numbers(name, nlen, _new != NULL);
		if (error < 0)
			return error;
	}

	long rv = current->handler(name, nlen, old, oldlen, _new, newlen);
	// __simple_printf("sysctl rv %d\n", rv);
	return rv;
}


long sys_sysctlbyname(const char* name, unsigned long namelen, void* old, unsigned long* oldlen, void* _new, unsigned long newlen)
{
	const struct known_sysctl* current = &sysctls_root;
	char* saveptr;
	const char* token;
	char name_copy[128];
	// __simple_printf("sysctlbyname: %s\n", name);

	// Used by launchd, assumed to succeed
	if (strcmp(name, "vfs.generic.noremotehang") == 0)
		return 0;
	
	strlcpy(name_copy, name, sizeof(name_copy));
	token = strtok_r(name_copy, ".", &saveptr);

	while (token != NULL)
	{
		const struct known_sysctl* next = NULL;
		int i;

		if (current->type != CTLTYPE_NODE)
			return -ENOTDIR;

		for (i = 0; current->subctls[i].oid != -1; i++)
		{
			if (strcmp(current->subctls[i].name, token) == 0)
			{
				next = &current->subctls[i];
				break;
			}
		}

		if (next == NULL)
			return -ENOENT;

		current = next;
		token = strtok_r(NULL, ".", &saveptr);
	}

	if (current->type == CTLTYPE_NODE)
		return -EISDIR;

	if (__darling_sandboxed())
	{
		long error = sandbox_allows(name, _new != NULL);
		if (error < 0)
			return error;
	}

	return current->handler(NULL, 0, old, oldlen, _new, newlen);
}
