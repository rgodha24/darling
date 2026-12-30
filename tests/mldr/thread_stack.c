// Copyright (C) 2026 Lubos Dolezel
//
// Host-side test of the thread stacks mldr allocates. The guard below the stack is
// one guest page, it is inaccessible, and it ends exactly where the stack begins.
// The block is what libpthread frees when the thread ends, no more and no less,
// also where the guest's pages (16 KiB) are larger than the host's (4 KiB).
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include "thread_stack.h"
#if DARLING_EMU_GUEST_I386
#include "../emu/emu_guest_alloc32.h"
#endif

static int failures;

static void check(int ok, const char* what)
{
	printf("%s: %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok)
		failures++;
}

// Finds the mapping containing `addr` in /proc/self/maps and returns its
// bounds and whether it is readable. Returns 0 if there is none.
static int mapping_of(uintptr_t addr, uintptr_t* start, uintptr_t* end, int* readable)
{
	FILE* maps = fopen("/proc/self/maps", "r");
	char line[512];
	int found = 0;

	if (!maps)
		return 0;
	while (fgets(line, sizeof(line), maps))
	{
		unsigned long s, e;
		char perms[5];
		if (sscanf(line, "%lx-%lx %4s", &s, &e, perms) != 3)
			continue;
		if (addr >= s && addr < e)
		{
			*start = s;
			*end = e;
			*readable = perms[0] == 'r';
			found = 1;
			break;
		}
	}
	fclose(maps);
	return found;
}

// libpthread's PTHREAD_ALLOCADDR and PTHREAD_ALLOCSIZE (src/pthread.c)
static void check_guest_free(size_t page, size_t stack_size)
{
	void* stack_top = NULL;
	for (int i = 0; i < 8; i++) {
		// what the host maps next to it is not always aligned to a guest page
		mmap(NULL, sysconf(_SC_PAGESIZE), PROT_READ, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
		dthread_t dthread = dthread_structure_allocate(stack_size, page, &stack_top);
		uintptr_t top = (uintptr_t) stack_top;
		uintptr_t start = top - stack_size - page;
		uintptr_t end = ((top + page - 1) & -page) + ((sizeof(struct _dthread) + page - 1) & -page);

		if (!dthread || start != (uintptr_t) dthread->freeaddr || end != start + dthread->freesize) {
			check(0, "libpthread frees exactly what was allocated");
			return;
		}
	}
	check(1, "libpthread frees exactly what was allocated");
}

static void check_guard(size_t guard)
{
	size_t stack_size = 8 * guard;
	void* stack_top = NULL;

	printf("guest page %zu\n", guard);
	check_guest_free(guard, stack_size);

	dthread_t dthread = dthread_structure_allocate(stack_size, guard, &stack_top);
	check(dthread != NULL, "allocation succeeds");
	if (!dthread)
		return;

	uintptr_t base = (uintptr_t) dthread->freeaddr;
	uintptr_t stack_bottom = (uintptr_t) stack_top - stack_size;
	uintptr_t start, end;
	int readable;

	check(dthread->guardsize == guard, "the dthread records the guard size");
	check(stack_bottom == base + guard, "the stack starts right above the guard");

	check(mapping_of(base, &start, &end, &readable) && !readable
		&& start == base && end == base + guard,
		"exactly the guard is inaccessible");

	check(mapping_of(stack_bottom, &start, &end, &readable) && readable
		&& start == stack_bottom,
		"the lowest stack page is accessible");

	// Touch both ends of the stack
	*(volatile char*) stack_bottom = 1;
	*(volatile char*) ((char*) stack_top - 1) = 1;

	munmap(dthread->freeaddr, dthread->freesize);

#if DARLING_EMU_GUEST_I386
	void* stack32_top = NULL;
	dthread32_t d32 = dthread32_structure_allocate(stack_size, guard, &stack32_top);
	check(d32 != NULL && (uintptr_t)d32 + sizeof(*d32) <= EMU_GUEST32_TOP, "32-bit dthread allocated below 4 GiB");
	if (d32) {
		check(d32->tsd[DTHREAD_TSD_SLOT_PTHREAD_SELF] == (uint32_t)(uintptr_t)d32 &&
			d32->stackaddr == (uint32_t)(uintptr_t)stack32_top &&
			d32->stackbottom == (uint32_t)((uintptr_t)stack32_top - stack_size),
			"32-bit dthread records stack bounds and pthread_self TSD slot");
		*(volatile char*)(uintptr_t)d32->stackbottom = 1;
		*(volatile char*)((uintptr_t)stack32_top - 1) = 1;
		emu_guest32_host_munmap((void*)(uintptr_t)d32->freeaddr, d32->freesize);
	}
#endif
}

int main(void)
{
	size_t page = (size_t) sysconf(_SC_PAGESIZE);

	check_guard(page);
	if (page < 16384)
		check_guard(16384);

	if (failures)
	{
		printf("FAILED %d\n", failures);
		return 1;
	}
	printf("ALL PASSED\n");
	return 0;
}
