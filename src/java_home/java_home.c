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

#include <CoreFoundation/CoreFoundation.h>
#include <dirent.h>
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <libkern/OSByteOrder.h>
#include <limits.h>
#include <mach-o/fat.h>
#include <mach-o/loader.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

// The keys are those of the JavaVM dictionary in a JDK bundle's Info.plist, see
// make/data/bundle/JDK-Info.plist.template of OpenJDK.

struct runtime
{
	char home[PATH_MAX];
	char version[64];
	char platform[64];
	char vendor[128];
	char name[128];
	char identifier[128];
	const char* arch;
	CFArrayRef capabilities;
};

static struct runtime* runtimes;
static size_t runtimeCount;

static void copyString(CFDictionaryRef dict, CFStringRef key, char* out, size_t size)
{
	CFTypeRef value = CFDictionaryGetValue(dict, key);

	out[0] = '\0';
	if (value != NULL && CFGetTypeID(value) == CFStringGetTypeID())
		CFStringGetCString(value, out, size, kCFStringEncodingUTF8);
}

static const char* archName(uint32_t cputype)
{
	switch (cputype)
	{
		case CPU_TYPE_ARM64: return "arm64";
		case CPU_TYPE_X86_64: return "x86_64";
		case CPU_TYPE_I386: return "i386";
		default: return NULL;
	}
}

// The architecture of a Mach-O file; of one with several, the one that runs here if it has that
static const char* fileArch(const char* path)
{
#if defined(__arm64__)
	const uint32_t native = CPU_TYPE_ARM64;
#elif defined(__x86_64__)
	const uint32_t native = CPU_TYPE_X86_64;
#else
	const uint32_t native = CPU_TYPE_I386;
#endif
	union
	{
		struct mach_header macho;
		struct fat_header fat;
		char bytes[sizeof(struct fat_header) + 16 * sizeof(struct fat_arch)];
	} head = { 0 };
	int fd = open(path, O_RDONLY | O_CLOEXEC);

	if (fd < 0)
		return NULL;
	ssize_t got = read(fd, &head, sizeof(head));
	close(fd);
	if (got < (ssize_t) sizeof(head.macho))
		return NULL;
	if (head.macho.magic == MH_MAGIC_64 || head.macho.magic == MH_MAGIC)
		return archName(head.macho.cputype);
	if (OSSwapBigToHostInt32(head.fat.magic) != FAT_MAGIC)
		return NULL;

	const struct fat_arch* arch = (const struct fat_arch*) (&head.fat + 1);
	const char* first = NULL;
	for (uint32_t i = 0; i < OSSwapBigToHostInt32(head.fat.nfat_arch) && (const char*) (arch + i + 1) <= head.bytes + got; i++)
	{
		uint32_t cputype = OSSwapBigToHostInt32(arch[i].cputype);
		if (cputype == native)
			return archName(cputype);
		if (first == NULL)
			first = archName(cputype);
	}
	return first;
}

static CFDictionaryRef copyInfo(const char* bundle)
{
	CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8*) bundle, strlen(bundle), true);
	CFDictionaryRef info = url != NULL ? CFBundleCopyInfoDictionaryInDirectory(url) : NULL;

	if (url != NULL)
		CFRelease(url);
	return info;
}

static void addRuntime(const char* bundle)
{
	struct runtime found = { 0 };
	char java[PATH_MAX];
	CFDictionaryRef info = copyInfo(bundle);
	CFDictionaryRef vm = info != NULL ? CFDictionaryGetValue(info, CFSTR("JavaVM")) : NULL;

	if (vm != NULL && CFGetTypeID(vm) == CFDictionaryGetTypeID())
	{
		copyString(vm, CFSTR("JVMVersion"), found.version, sizeof(found.version));
		copyString(vm, CFSTR("JVMPlatformVersion"), found.platform, sizeof(found.platform));
		copyString(vm, CFSTR("JVMVendor"), found.vendor, sizeof(found.vendor));
		copyString(info, CFSTR("CFBundleName"), found.name, sizeof(found.name));
		copyString(info, CFSTR("CFBundleIdentifier"), found.identifier, sizeof(found.identifier));
		CFTypeRef capabilities = CFDictionaryGetValue(vm, CFSTR("JVMCapabilities"));
		if (capabilities != NULL && CFGetTypeID(capabilities) == CFArrayGetTypeID())
			found.capabilities = CFRetain(capabilities);

		if (snprintf(found.home, sizeof(found.home), "%s/Contents/Home", bundle) < (int) sizeof(found.home)
			&& snprintf(java, sizeof(java), "%s/bin/java", found.home) < (int) sizeof(java)
			&& found.version[0] != '\0' && (found.arch = fileArch(java)) != NULL)
		{
			struct runtime* grown = realloc(runtimes, (runtimeCount + 1) * sizeof(*runtimes));
			if (grown == NULL)
				err(1, NULL);
			runtimes = grown;
			runtimes[runtimeCount++] = found;
		}
	}
	if (info != NULL)
		CFRelease(info);
}

static void addDirectory(const char* path)
{
	char bundle[PATH_MAX];
	DIR* dir = opendir(path);

	if (dir == NULL)
		return;
	for (struct dirent* entry; (entry = readdir(dir)) != NULL;)
	{
		if (entry->d_name[0] != '.' && snprintf(bundle, sizeof(bundle), "%s/%s", path, entry->d_name) < (int) sizeof(bundle))
			addRuntime(bundle);
	}
	closedir(dir);
}

// The next number of a version such as 17.0.1 or 1.8.0_292; -1 at its end
static long nextNumber(const char** version)
{
	char* end;

	while (**version != '\0' && (**version < '0' || **version > '9'))
		(*version)++;
	if (**version == '\0')
		return -1;
	long number = strtol(*version, &end, 10);
	*version = end;
	return number;
}

// Compares the numbers `filter` has; with `whole`, a version with more of them is newer
static int compareVersions(const char* version, const char* filter, bool whole)
{
	for (;;)
	{
		long left = nextNumber(&version), right = nextNumber(&filter);

		if (right < 0)
			return whole && left >= 0 ? 1 : 0;
		if (left != right)
			return left < right ? -1 : 1;
	}
}

static int newestFirst(const void* a, const void* b)
{
	const struct runtime* left = a;
	const struct runtime* right = b;
	int order = compareVersions(right->version, left->version, true);

	return order != 0 ? order : strcmp(left->home, right->home);
}

static bool matches(const struct runtime* runtime, const char* version, const char* arch, const char* task)
{
	if (version != NULL)
	{
		int order = compareVersions(runtime->version, version, false);
		if (order < 0 || (order > 0 && version[strlen(version) - 1] != '+'))
			return false;
	}
	if (arch != NULL && strcmp(arch, runtime->arch) != 0)
		return false;
	if (task != NULL)
	{
		CFStringRef wanted = CFStringCreateWithCString(NULL, task, kCFStringEncodingUTF8);
		bool has = wanted != NULL && runtime->capabilities != NULL
			&& CFArrayContainsValue(runtime->capabilities, CFRangeMake(0, CFArrayGetCount(runtime->capabilities)), wanted);
		if (wanted != NULL)
			CFRelease(wanted);
		return has;
	}
	return true;
}

static void setString(CFMutableDictionaryRef dict, CFStringRef key, const char* value)
{
	CFStringRef string = CFStringCreateWithCString(NULL, value, kCFStringEncodingUTF8);

	if (string == NULL)
		return;
	CFDictionarySetValue(dict, key, string);
	CFRelease(string);
}

static int printXML(void)
{
	CFMutableArrayRef list = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);

	for (size_t i = 0; i < runtimeCount; i++)
	{
		CFMutableDictionaryRef dict = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
		setString(dict, CFSTR("JVMArch"), runtimes[i].arch);
		setString(dict, CFSTR("JVMBundleID"), runtimes[i].identifier);
		setString(dict, CFSTR("JVMHomePath"), runtimes[i].home);
		setString(dict, CFSTR("JVMName"), runtimes[i].name);
		setString(dict, CFSTR("JVMPlatformVersion"), runtimes[i].platform);
		setString(dict, CFSTR("JVMVendor"), runtimes[i].vendor);
		setString(dict, CFSTR("JVMVersion"), runtimes[i].version);
		CFDictionarySetValue(dict, CFSTR("JVMEnabled"), kCFBooleanTrue);
		CFArrayAppendValue(list, dict);
		CFRelease(dict);
	}

	CFDataRef data = CFPropertyListCreateData(NULL, list, kCFPropertyListXMLFormat_v1_0, 0, NULL);
	if (data == NULL)
		return 1;
	fwrite(CFDataGetBytePtr(data), 1, CFDataGetLength(data), stdout);
	return fflush(stdout) == 0 ? 0 : 1;
}

static void usage(FILE* out)
{
	fprintf(out, "Usage: java_home [options...]\n"
		"    Prints a path to use as JAVA_HOME.\n"
		"Options:\n"
		"    [-v/--version   <version>]      Only runtimes of this version, for example 17, 1.8* or 11+\n"
		"    [-a/--arch      <architecture>] Only runtimes for this architecture\n"
		"    [-t/--task      <task>]         Only runtimes with this capability, for example CommandLine or JNI\n"
		"    [-F/--failfast]                 Fail if nothing matches, instead of printing the newest runtime\n"
		"    [   --exec      <command> ...]  Run a command from the bin directory of the runtime\n"
		"    [-X/--xml]                      Print the runtimes that match as a property list\n"
		"    [-V/--verbose]                  List the runtimes that match on the standard error\n"
		"    [-h/--help]                     This text\n");
}

int main(int argc, char** argv)
{
	static const struct option options[] = {
		{ "version", required_argument, NULL, 'v' },
		{ "arch", required_argument, NULL, 'a' },
		{ "task", required_argument, NULL, 't' },
		{ "failfast", no_argument, NULL, 'F' },
		{ "exec", no_argument, NULL, 'e' },
		{ "xml", no_argument, NULL, 'X' },
		{ "verbose", no_argument, NULL, 'V' },
		{ "help", no_argument, NULL, 'h' },
		{ NULL, 0, NULL, 0 },
	};
	const char *version = NULL, *arch = NULL, *task = NULL, *home = getenv("HOME");
	bool failfast = false, verbose = false, xml = false, run = false;
	char path[PATH_MAX];

	for (int c; !run && (c = getopt_long(argc, argv, "+v:a:t:FXVh", options, NULL)) != -1;)
	{
		switch (c)
		{
			case 'v': version = optarg[0] != '\0' ? optarg : NULL; break;
			case 'a': arch = optarg; break;
			case 't': task = optarg; break;
			case 'F': failfast = true; break;
			case 'X': xml = true; break;
			case 'V': verbose = true; break;
			case 'e': run = true; break;
			case 'h': usage(stdout); return 0;
			default: usage(stderr); return 1;
		}
	}
	if (run ? optind == argc : optind != argc)
	{
		usage(stderr);
		return 1;
	}

	if (home != NULL && snprintf(path, sizeof(path), "%s/Library/Java/JavaVirtualMachines", home) < (int) sizeof(path))
		addDirectory(path);
	addDirectory("/Library/Java/JavaVirtualMachines");
	if (runtimeCount == 0)
	{
		fprintf(stderr, "Unable to locate a Java Runtime.\n");
		return 1;
	}
	qsort(runtimes, runtimeCount, sizeof(*runtimes), newestFirst);

	const struct runtime newest = runtimes[0];
	size_t kept = 0;
	for (size_t i = 0; i < runtimeCount; i++)
	{
		if (matches(&runtimes[i], version, arch, task))
			runtimes[kept++] = runtimes[i];
	}
	runtimeCount = kept;

	if (verbose)
	{
		fprintf(stderr, "Matching Java Virtual Machines (%zu):\n", runtimeCount);
		for (size_t i = 0; i < runtimeCount; i++)
			fprintf(stderr, "    %s (%s) \"%s\" - \"%s\" %s\n", runtimes[i].version, runtimes[i].arch, runtimes[i].vendor, runtimes[i].name, runtimes[i].home);
	}
	if (runtimeCount == 0)
	{
		fprintf(stderr, "Unable to find any JVMs matching version \"%s\".\n", version != NULL ? version : "(null)");
		if (failfast)
			return 1;
	}
	if (xml)
		return printXML();

	const struct runtime* chosen = runtimeCount != 0 ? &runtimes[0] : &newest;
	if (!run)
	{
		puts(chosen->home);
		return 0;
	}
	if (snprintf(path, sizeof(path), "%s/bin/%s", chosen->home, argv[optind]) >= (int) sizeof(path))
		errno = ENAMETOOLONG;
	else
		execv(path, argv + optind);
	fprintf(stderr, "java_home: %s: %s\n", argv[optind], strerror(errno));
	return 1;
}
