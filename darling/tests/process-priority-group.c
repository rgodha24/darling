// getpriority() returns the nice value and setpriority() reports errors (getpriority(2)), and the kinfo_proc of a process
// has its effective group as the first of its groups (<sys/ucred.h>).
#include <errno.h>
#include <stdio.h>
#include <sys/resource.h>
#include <sys/sysctl.h>
#include <sys/wait.h>
#include <unistd.h>

static int failures;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); ++failures; } } while (0)

static void check_priority(void) {
	errno = 0;
	CHECK(getpriority(PRIO_PROCESS, 0) == 0 && errno == 0, "getpriority: %d, errno %d", getpriority(PRIO_PROCESS, 0), errno);
	pid_t child = fork();
	if (child == 0) {
		int ok = setpriority(PRIO_PROCESS, 0, 7) == 0 && getpriority(PRIO_PROCESS, getpid()) == 7;
		errno = 0;
		ok = ok && setpriority(PRIO_PROCESS, 0, 3) == -1 && errno == EACCES;
		_exit(!ok);
	}
	int status;
	waitpid(child, &status, 0);
	CHECK(status == 0, "nice value 7: %#x", status);
	errno = 0;
	CHECK(getpriority(PRIO_PROCESS, 99998) == -1 && errno == ESRCH, "getpriority of no process: errno %d", errno);
	errno = 0;
	CHECK(getpriority(99, 0) == -1 && errno == EINVAL, "getpriority(99): errno %d", errno);
}

static void check_groups(void) {
	struct kinfo_proc info;
	size_t size = sizeof(info);
	int ret = sysctl((int[]){ CTL_KERN, KERN_PROC, KERN_PROC_PID, getpid() }, 4, &info, &size, NULL, 0);
	CHECK(ret == 0 && info.kp_eproc.e_ucred.cr_groups[0] == getegid(), "kinfo_proc: group %d, getegid() %d", info.kp_eproc.e_ucred.cr_groups[0], getegid());
}

int main(void) {
	check_priority();
	check_groups();
	printf("%s priority and group of a process\n", failures ? "FAIL" : "PASS");
	return failures != 0;
}
