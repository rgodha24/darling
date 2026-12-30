// KERN_PROCARGS2 has the number of arguments that the program was started with, those arguments, empty ones included, and
// then its environment (sysctl_procargsx() in bsd/kern/kern_sysctl.c).
#include <mach-o/dyld.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>
#include <unistd.h>

static char data[1 << 20];

int main(int argc, char** argv) {
	if (argc == 1) {
		char self[4096];
		uint32_t length = sizeof(self);
		_NSGetExecutablePath(self, &length);
		execle(self, self, "one", "", "three", "", NULL, (char*[]){ "FIRST=1", "LAST=2", NULL });
		return 1;
	}

	int failures = 0;
	#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); ++failures; } } while (0)
	size_t size = sizeof(data);
	int ret = sysctl((int[]){ CTL_KERN, KERN_PROCARGS2, getpid() }, 3, data, &size, NULL, 0);
	int count = *(int*)data;
	CHECK(ret == 0, "sysctl: %d", ret);
	CHECK(count == argc && argc == 5, "%d arguments, main() got %d", count, argc);

	const char* next = data + sizeof(int);
	next += strlen(next);
	while (next < data + size && *next == 0)
		++next;
	for (int i = 0; i < argc; i++, next += strlen(next) + 1)
		CHECK(strcmp(next, argv[i]) == 0, "argument %d is \"%s\"", i, next);
	CHECK(strcmp(next, "FIRST=1") == 0, "the first variable is \"%s\"", next);
	next += strlen(next) + 1;
	CHECK(strcmp(next, "LAST=2") == 0, "the last variable is \"%s\"", next);
	// XNU aligns the end and has more strings there: a reader that stops at an empty string or at the end finds all of them
	CHECK(next + strlen(next) + 1 < data + size, "nothing follows the last variable");

	printf("%s arguments and environment of a process\n", failures ? "FAIL" : "PASS");
	return failures != 0;
}
