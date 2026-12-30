/*
This file is part of Darling.

Copyright (C) 2026 Darling Developers

Darling is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Darling is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Darling.  If not, see <http://www.gnu.org/licenses/>.
*/

// leaks(1): reports the malloc blocks of a process that nothing in it refers to. The blocks come from the enumerators of
// the process's malloc zones (malloc/malloc.h). A block is in use if a word in a thread's registers, in readable memory
// that is not malloc's, or in a block in use, holds an address inside the block. Every other block is a leak.
//
// Output format and exit status (0 no leaks, 1 leaks, more than 1 an error) are those of the leaks(1) manual page.

#include <dlfcn.h>
#include <errno.h>
#include <getopt.h>
#include <limits.h>
#include <libproc.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <mach-o/dyld_images.h>
#include <mach-o/loader.h>
#include <malloc/malloc.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/param.h>
#include <unistd.h>

extern kern_return_t malloc_get_all_zones(task_t task, memory_reader_t reader, vm_address_t** addresses, unsigned* count);

#define EXIT_LEAKS 1
#define EXIT_ERROR 2

#define CHUNK (1024 * 1024)
// The bits of a pointer that are not a tag or a signature.
#define ADDRESS_MASK 0x00007fffffffffffULL

struct ranges {
	vm_range_t* items;
	size_t count, capacity;
};

struct found {
	struct ranges blocks; // in use, as the zones see it
	struct ranges malloc_memory; // malloc's own regions and tables
	struct ranges zones; // the public part of the zones, which refers to blocks (the zone's name)
};

static struct found found;
static bool* reached;
static size_t* pending;
static size_t pending_count;
static size_t live_bytes;
static task_t target = MACH_PORT_NULL;
static bool suspended;

static void release_target(void) {
	if (suspended) {
		suspended = false;
		task_resume(target);
	}
}

static void handle_signal(int number) {
	release_target();
	_exit(EXIT_ERROR);
}

static void* checked(void* memory) {
	if (memory == NULL) {
		fprintf(stderr, "leaks: out of memory\n");
		exit(EXIT_ERROR);
	}
	return memory;
}

static void add_range(struct ranges* ranges, vm_range_t range) {
	if (range.size == 0)
		return;
	if (ranges->count == ranges->capacity) {
		ranges->capacity = ranges->capacity ? ranges->capacity * 2 : 1024;
		ranges->items = checked(realloc(ranges->items, ranges->capacity * sizeof(vm_range_t)));
	}
	ranges->items[ranges->count++] = range;
}

static int compare_ranges(const void* a, const void* b) {
	const vm_address_t left = ((const vm_range_t*)a)->address, right = ((const vm_range_t*)b)->address;
	return (left > right) - (left < right);
}

// Sorts, and merges ranges that overlap or were recorded twice. Blocks never overlap, so this only drops duplicates.
static void normalize(struct ranges* ranges) {
	if (ranges->count == 0)
		return;
	qsort(ranges->items, ranges->count, sizeof(vm_range_t), compare_ranges);
	size_t last = 0;
	for (size_t i = 1; i < ranges->count; i++) {
		vm_range_t* previous = &ranges->items[last];
		const vm_range_t range = ranges->items[i];
		if (range.address < previous->address + previous->size) {
			if (range.address + range.size > previous->address + previous->size)
				previous->size = range.address + range.size - previous->address;
		} else {
			ranges->items[++last] = range;
		}
	}
	ranges->count = last + 1;
}

// The index of the range that contains the address, or -1.
static ssize_t find_range(const struct ranges* ranges, vm_address_t address) {
	size_t low = 0, high = ranges->count;
	while (low < high) {
		const size_t middle = (low + high) / 2;
		const vm_range_t* range = &ranges->items[middle];
		if (address < range->address)
			high = middle;
		else if (address - range->address >= range->size)
			low = middle + 1;
		else
			return middle;
	}
	return -1;
}

// The enumerators keep pointers into what they read, so nothing is freed before the end. They also look at the entry
// before the first one of an array (libmalloc's depot magazines), so this reads whole pages, as XNU's vm_read() does.
static kern_return_t read_memory(task_t task, vm_address_t address, vm_size_t size, void** local) {
	vm_offset_t data = 0;
	mach_msg_type_number_t count = 0;
	if (size == 0) {
		*local = NULL;
		return KERN_SUCCESS;
	}
	const vm_address_t start = trunc_page(address);
	const kern_return_t result = vm_read(task, start, round_page(address + size) - start, &data, &count);
	*local = (void*)(data + (address - start));
	return result;
}

static void record(task_t task, void* context, unsigned type, vm_range_t* ranges, unsigned count) {
	struct ranges* list = (type & MALLOC_PTR_IN_USE_RANGE_TYPE) ? &found.blocks : &found.malloc_memory;
	for (unsigned i = 0; i < count; i++)
		add_range(list, ranges[i]);
}

// Where libsystem_malloc is in this process, and how far from there it is in the other one.
static vm_range_t malloc_image;
static intptr_t malloc_offset;

static bool locate_malloc(void) {
	Dl_info info;
	if (dladdr(dlsym(RTLD_DEFAULT, "malloc_get_all_zones"), &info) == 0)
		return false;
	const struct mach_header_64* header = info.dli_fbase;
	const struct load_command* command = (const void*)(header + 1);
	uint64_t text = 0, end = 0;
	for (uint32_t i = 0; i < header->ncmds; i++) {
		const struct segment_command_64* segment = (const void*)command;
		if (command->cmd == LC_SEGMENT_64) {
			if (strcmp(segment->segname, SEG_TEXT) == 0)
				text = segment->vmaddr;
			if (segment->vmaddr + segment->vmsize > end)
				end = segment->vmaddr + segment->vmsize;
		}
		command = (const void*)((const char*)command + command->cmdsize);
	}
	malloc_image = (vm_range_t){(vm_address_t)header, end - text};

	struct task_dyld_info dyld;
	mach_msg_type_number_t count = TASK_DYLD_INFO_COUNT;
	struct dyld_all_image_infos* images;
	struct dyld_image_info* list;
	if (task_info(target, TASK_DYLD_INFO, (task_info_t)&dyld, &count) != KERN_SUCCESS ||
		read_memory(target, dyld.all_image_info_addr, sizeof(*images), (void**)&images) != KERN_SUCCESS ||
		read_memory(target, (vm_address_t)images->infoArray, images->infoArrayCount * sizeof(*list), (void**)&list) != KERN_SUCCESS)
		return false;
	for (uint32_t i = 0; i < images->infoArrayCount; i++) {
		char path[1024];
		mach_vm_size_t size = 0;
		// a path can end close to the end of its mapping
		for (size_t length = sizeof(path); length >= 64 && size == 0; length /= 2) {
			if (mach_vm_read_overwrite(target, (mach_vm_address_t)list[i].imageFilePath, length, (mach_vm_address_t)path, &size) != KERN_SUCCESS)
				size = 0;
		}
		if (size != 0 && strnlen(path, size) < size && strcmp(path, info.dli_fname) == 0) {
			malloc_offset = (intptr_t)list[i].imageLoadAddress - (intptr_t)header;
			return true;
		}
	}
	return false;
}

static bool in_malloc_image(vm_address_t address) {
	return address - malloc_image.address < malloc_image.size;
}

// malloc_get_all_zones() reads the variables of libmalloc at the addresses they have in this process.
static kern_return_t read_malloc_variables(task_t task, vm_address_t address, vm_size_t size, void** local) {
	return read_memory(task, in_malloc_image(address) ? address + malloc_offset : address, size, local);
}

static bool enumerate_zones(void) {
	vm_address_t* zones = NULL;
	unsigned count = 0;
	if (!locate_malloc()) {
		fprintf(stderr, "leaks: cannot find the malloc library of the process\n");
		return false;
	}
	kern_return_t result = malloc_get_all_zones(target, read_malloc_variables, &zones, &count);
	if (result != KERN_SUCCESS) {
		fprintf(stderr, "leaks: cannot find the malloc zones: %s\n", mach_error_string(result));
		return false;
	}
	for (unsigned i = 0; i < count; i++) {
		malloc_zone_t* zone;
		malloc_introspection_t* introspection;
		typeof(introspection->enumerator) enumerator = NULL;
		result = read_memory(target, zones[i], sizeof(*zone), (void**)&zone);
		if (result == KERN_SUCCESS && zone->introspect != NULL)
			result = read_memory(target, (vm_address_t)zone->introspect, sizeof(*introspection), (void**)&introspection);
		if (result == KERN_SUCCESS && zone->introspect != NULL)
			enumerator = (void*)((vm_address_t)introspection->enumerator - malloc_offset);
		if (result == KERN_SUCCESS && (enumerator == NULL || !in_malloc_image((vm_address_t)enumerator))) {
			// Only the process itself has the code that knows this zone. Its memory is searched for references, like
			// any other memory.
			fprintf(stderr, "leaks: the malloc zone at %#lx is not one of the system's; its blocks are not checked\n",
				(unsigned long)zones[i]);
			continue;
		}
		if (result == KERN_SUCCESS) {
			add_range(&found.malloc_memory, (vm_range_t){zones[i], sizeof(*zone)});
			add_range(&found.zones, (vm_range_t){zones[i], sizeof(*zone)});
			const unsigned types[] = {
				MALLOC_PTR_IN_USE_RANGE_TYPE, MALLOC_PTR_REGION_RANGE_TYPE, MALLOC_ADMIN_REGION_RANGE_TYPE};
			for (int type = 0; type < 3 && result == KERN_SUCCESS; type++)
				result = enumerator(target, NULL, types[type], zones[i], read_memory, record);
		}
		if (result != KERN_SUCCESS) {
			fprintf(stderr, "leaks: cannot enumerate the malloc zone at %#lx: %s\n", (unsigned long)zones[i],
				mach_error_string(result));
			return false;
		}
	}
	return true;
}

static void visit(uint64_t value) {
	const ssize_t block = find_range(&found.blocks, value & ADDRESS_MASK);
	if (block >= 0 && !reached[block]) {
		reached[block] = true;
		pending[pending_count++] = block;
	}
}

// Structures packed to 4 bytes (__res_state in resolv.h) have pointers at addresses that are not multiples of 8.
#define POINTER_STEP 4

static void visit_words(const char* data, size_t size) {
	for (size_t i = 0; i + sizeof(uint64_t) <= size; i += POINTER_STEP) {
		uint64_t word;
		memcpy(&word, data + i, sizeof(word));
		if (word != 0)
			visit(word);
	}
}

static char buffer[CHUNK] __attribute__((aligned(8)));

static bool read_buffer(vm_address_t address, vm_size_t size) {
	mach_vm_size_t got = 0;
	return mach_vm_read_overwrite(target, address, size, (mach_vm_address_t)buffer, &got) == KERN_SUCCESS && got == size;
}

static void search(vm_address_t address, vm_size_t size) {
	const vm_address_t end = address + size;
	address = (address + POINTER_STEP - 1) & ~(vm_address_t)(POINTER_STEP - 1);
	while (address < end) {
		const vm_size_t wanted = end - address < CHUNK ? end - address : CHUNK;
		if (read_buffer(address, wanted)) {
			visit_words(buffer, wanted);
		} else {
			// some page cannot be read (past the end of a mapped file, for one): take those that can
			for (vm_address_t page = address, next; page < address + wanted; page = next) {
				next = (page & ~(vm_address_t)(vm_page_size - 1)) + vm_page_size;
				if (next > address + wanted)
					next = address + wanted;
				if (read_buffer(page, next - page))
					visit_words(buffer, next - page);
			}
		}
		address += wanted;
	}
}

// Most blocks are small and close to each other, and a read of the other process is a system call. So the aligned
// chunk of memory around a small block is kept.
#define KEPT_CHUNK (64 * 1024)
#define KEPT_COUNT 4096

static void search_block(const vm_range_t* block) {
	static struct {
		vm_address_t address;
		char* data;
	} kept[KEPT_COUNT];

	const vm_address_t start = block->address & ~(vm_address_t)(KEPT_CHUNK - 1);
	if (block->address + block->size <= start + KEPT_CHUNK) {
		typeof(&kept[0]) chunk = &kept[start / KEPT_CHUNK % KEPT_COUNT];
		if (chunk->address != start) {
			if (chunk->data == NULL)
				chunk->data = checked(malloc(KEPT_CHUNK));
			mach_vm_size_t got = 0;
			chunk->address = 0;
			if (mach_vm_read_overwrite(target, start, KEPT_CHUNK, (mach_vm_address_t)chunk->data, &got) == KERN_SUCCESS && got == KEPT_CHUNK)
				chunk->address = start;
		}
		if (chunk->address == start) {
			visit_words(chunk->data + (block->address - start), block->size);
			return;
		}
	}
	search(block->address, block->size);
}

// Searches what malloc does not own of a range.
static void search_outside_malloc(vm_address_t address, vm_size_t size) {
	const vm_address_t end = address + size;
	for (size_t i = 0; i < found.malloc_memory.count && address < end; i++) {
		const vm_range_t* range = &found.malloc_memory.items[i];
		if (range->address + range->size <= address)
			continue;
		if (range->address >= end)
			break;
		if (range->address > address)
			search(address, range->address - address);
		address = range->address + range->size;
	}
	if (address < end)
		search(address, end - address);
}

static bool search_registers(void) {
	thread_act_array_t threads;
	mach_msg_type_number_t count = 0;
	if (task_threads(target, &threads, &count) != KERN_SUCCESS)
		return false;
	for (mach_msg_type_number_t i = 0; i < count; i++) {
#if defined(__arm64__)
		arm_thread_state64_t state;
		mach_msg_type_number_t words = ARM_THREAD_STATE64_COUNT;
		const thread_state_flavor_t flavor = ARM_THREAD_STATE64;
#else
		x86_thread_state64_t state;
		mach_msg_type_number_t words = x86_THREAD_STATE64_COUNT;
		const thread_state_flavor_t flavor = x86_THREAD_STATE64;
#endif
		// a thread that has just ended has no state
		if (thread_get_state(threads[i], flavor, (thread_state_t)&state, &words) == KERN_SUCCESS) {
			for (size_t r = 0; r < sizeof(state) / sizeof(uint64_t); r++)
				visit(((const uint64_t*)&state)[r]);
		}
		mach_port_deallocate(mach_task_self(), threads[i]);
	}
	return true;
}

static void search_regions(void) {
	mach_vm_address_t address = 0;
	natural_t depth = 0;
	for (;;) {
		mach_vm_size_t size;
		vm_region_submap_info_data_64_t info;
		mach_msg_type_number_t count = VM_REGION_SUBMAP_INFO_COUNT_64;
		if (mach_vm_region_recurse(target, &address, &size, &depth, (vm_region_recurse_info_t)&info, &count) != KERN_SUCCESS)
			break;
		if (info.is_submap) {
			depth++;
			continue;
		}
		// Memory that was never writable has no pointers to blocks. Data made read-only later has.
		if ((info.protection & VM_PROT_READ) && (info.max_protection & VM_PROT_WRITE))
			search_outside_malloc(address, size);
		address += size;
	}
}

static size_t check(void) {
	normalize(&found.blocks);
	normalize(&found.malloc_memory);
	reached = checked(calloc(found.blocks.count + 1, sizeof(*reached)));
	pending = checked(calloc(found.blocks.count + 1, sizeof(*pending)));
	if (!search_registers()) {
		fprintf(stderr, "leaks: cannot list the threads of the process\n");
		exit(EXIT_ERROR);
	}
	search_regions();
	for (size_t i = 0; i < found.zones.count; i++)
		search(found.zones.items[i].address, found.zones.items[i].size);
	while (pending_count != 0) {
		search_block(&found.blocks.items[pending[--pending_count]]);
	}
	size_t leaks = 0;
	for (size_t i = 0; i < found.blocks.count; i++) {
		live_bytes += found.blocks.items[i].size;
		leaks += !reached[i];
	}
	return leaks;
}

static pid_t find_process(const char* argument) {
	char* end;
	errno = 0;
	const long number = strtol(argument, &end, 10);
	if (*argument != '\0' && *end == '\0')
		return (errno == 0 && number > 0 && number <= INT_MAX) ? (pid_t)number : -1;

	const int capacity = proc_listallpids(NULL, 0) + 64;
	pid_t* pids = checked(calloc(capacity, sizeof(*pids)));
	const int count = proc_listallpids(pids, capacity * sizeof(*pids));
	pid_t match = -1;
	for (int i = 0; i < count; i++) {
		char name[2 * MAXCOMLEN + 1];
		if (pids[i] == getpid() || proc_name(pids[i], name, sizeof(name)) <= 0 || strstr(name, argument) == NULL)
			continue;
		if (match != -1) {
			fprintf(stderr, "leaks: more than one process matches '%s'\n", argument);
			exit(EXIT_ERROR);
		}
		match = pids[i];
	}
	free(pids);
	return match;
}

int main(int argc, char** argv) {
	static const struct option options[] = {{"quiet", no_argument, NULL, 'q'}, {NULL, 0, NULL, 0}};
	bool quiet = false;
	int option;
	while ((option = getopt_long_only(argc, argv, "q", options, NULL)) != -1) {
		if (option != 'q')
			goto usage;
		quiet = true;
	}
	if (argc - optind != 1)
		goto usage;

	const pid_t pid = find_process(argv[optind]);
	if (pid == -1) {
		fprintf(stderr, "leaks: cannot find process '%s'\n", argv[optind]);
		return EXIT_ERROR;
	}
	char name[2 * MAXCOMLEN + 1] = "";
	proc_name(pid, name, sizeof(name));
	kern_return_t result = task_for_pid(mach_task_self(), pid, &target);
	if (result != KERN_SUCCESS) {
		fprintf(stderr, "leaks: cannot examine process %d: %s\n", pid, mach_error_string(result));
		return EXIT_ERROR;
	}

	// a process must not stay suspended when this one ends early
	atexit(release_target);
	const int signals[] = {SIGHUP, SIGINT, SIGQUIT, SIGPIPE, SIGTERM};
	for (size_t i = 0; i < sizeof(signals) / sizeof(*signals); i++)
		signal(signals[i], handle_signal);
	result = task_suspend(target);
	if (result != KERN_SUCCESS) {
		fprintf(stderr, "leaks: cannot suspend process %d: %s\n", pid, mach_error_string(result));
		return EXIT_ERROR;
	}
	suspended = true;
	if (!enumerate_zones())
		return EXIT_ERROR;
	const size_t leaks = check();
	release_target();

	if (!quiet)
		printf("Process:         %s [%d]\n\n", name, pid);
	size_t leaked_bytes = 0;
	for (size_t i = 0; i < found.blocks.count; i++)
		leaked_bytes += reached[i] ? 0 : found.blocks.items[i].size;
	printf("Process %d: %zu nodes malloced for %zu KB\n", pid, found.blocks.count, (live_bytes + 1023) / 1024);
	printf("Process %d: %zu leak%s for %zu total leaked bytes.\n", pid, leaks, leaks == 1 ? "" : "s", leaked_bytes);
	if (leaks != 0 && !quiet) {
		putchar('\n');
		for (size_t i = 0; i < found.blocks.count; i++) {
			if (!reached[i])
				printf("Leak: 0x%lx  size=%lu\n", (unsigned long)found.blocks.items[i].address, (unsigned long)found.blocks.items[i].size);
		}
	}
	return leaks == 0 ? 0 : EXIT_LEAKS;

usage:
	fprintf(stderr, "usage: leaks [-quiet] pid | partial-executable-name\n");
	return EXIT_ERROR;
}
