/*
 * sysctl.proc_cputype and sysctl.proc_native describe the caller when no
 * process ID follows the name, and another process when one does (bsd/kern/
 * kern_mib.c, bsd/kern/kern_sysctl.c: fetch_process_cputype).
 */
#include <errno.h>
#include <mach/machine.h>
#include <stdio.h>
#include <sys/sysctl.h>
#include <unistd.h>

static int failures;
#define CHECK(c) do { if (!(c)) { printf("line %d: %s\n", __LINE__, #c); failures++; } } while (0)

static int by_pid(const char *name, pid_t pid, int *value) {
	int mib[CTL_MAXNAME];
	size_t length = CTL_MAXNAME - 1, size = sizeof(*value);
	if (sysctlnametomib(name, mib, &length))
		return -1;
	mib[length] = pid;
	return sysctl(mib, (unsigned)length + 1, value, &size, NULL, 0);
}

int main(void) {
#if defined(__arm64__)
	const int own = CPU_TYPE_ARM64;
#else
	const int own = CPU_TYPE_X86_64;
#endif
	int value = 0;
	size_t size = sizeof(value);
	CHECK(sysctlbyname("sysctl.proc_cputype", &value, &size, NULL, 0) == 0);
	CHECK(value == own && size == sizeof(value));

	value = 0;
	CHECK(by_pid("sysctl.proc_cputype", getpid(), &value) == 0 && value == own);
	value = 0;
	CHECK(by_pid("sysctl.proc_cputype", getppid(), &value) == 0 && value == own);
	errno = 0;
	CHECK(by_pid("sysctl.proc_cputype", 99999999, &value) == -1 && errno == EINVAL);

	value = 0;
	size = sizeof(value);
	CHECK(sysctlbyname("sysctl.proc_native", &value, &size, NULL, 0) == 0 && value == 1);
	value = 0;
	CHECK(by_pid("sysctl.proc_native", getppid(), &value) == 0 && value == 1);

	puts(failures ? "FAIL" : "PASS sysctl.proc_cputype and proc_native");
	return failures != 0;
}
