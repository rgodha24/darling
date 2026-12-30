// hw.tbfrequency is the number of ticks per second of mach_absolute_time(), 64 bits wide, and the older HW_TB_FREQ the same
// as an int; hw.byteorder is the byte order of <machine/endian.h> (bsd/kern/kern_mib.c, sysctl(3)).
#include <mach/mach_time.h>
#include <machine/endian.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/sysctl.h>

static int failures;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); ++failures; } } while (0)

int main(void) {
	mach_timebase_info_data_t tb;
	mach_timebase_info(&tb);
	const uint64_t expected = 1000000000ull * tb.denom / tb.numer;

	uint64_t frequency = 0;
	size_t size = sizeof(frequency);
	int ret = sysctlbyname("hw.tbfrequency", &frequency, &size, NULL, 0);
	CHECK(ret == 0 && size == 8 && frequency == expected, "hw.tbfrequency: %d, %zu bytes, %llu, expected %llu", ret, size, frequency, expected);

	int value = 0;
	size = sizeof(value);
	ret = sysctl((int[]){ CTL_HW, HW_TB_FREQ }, 2, &value, &size, NULL, 0);
	CHECK(ret == 0 && size == 4 && value == (int)expected, "HW_TB_FREQ: %d, %zu bytes, %d", ret, size, value);

	size = sizeof(value);
	ret = sysctlbyname("hw.byteorder", &value, &size, NULL, 0);
	CHECK(ret == 0 && size == 4 && value == BYTE_ORDER, "hw.byteorder: %d, %zu bytes, %d", ret, size, value);
	ret = sysctl((int[]){ CTL_HW, HW_BYTEORDER }, 2, &value, &size, NULL, 0);
	CHECK(ret == 0 && value == BYTE_ORDER, "HW_BYTEORDER: %d, %d", ret, value);

	printf("%s hw.tbfrequency and hw.byteorder\n", failures ? "FAIL" : "PASS");
	return failures != 0;
}
