/*
 * This file is part of Darling.
 *
 * Copyright (C) 2026 Darling Developers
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

/*
 * Builds the dyld shared cache of a prefix out of the libraries installed in it, with dyld's own SharedCacheBuilder.
 *
 * The libraries stay on disk. Each one's inode and modification time are recorded in the cache, and dyld compares them
 * before it uses the cached copy, so a library that was replaced later is loaded from its file.
 */

#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mach-o/fat.h>
#include <mach-o/loader.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include <algorithm>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "ClosureFileSystemPhysical.h"
#include "DyldSharedCache.h"
#include "FileUtils.h"
#include "MachOAnalyzer.h"
#include "StringUtils.h"
#include "dyld_tsd_rewrite.h"

typedef DyldSharedCache::MappedMachO MappedMachO;

static const char* const kSearchDirs[] = { "/usr/lib", "/System/Library" };

static bool verbose = false;

// Whether the code has thread-specific data reads or system calls that dyld rewrites for each process when it loads the library from its file.
// Libraries built for Darling have none.
static bool needsRewrite(const dyld3::MachOAnalyzer* image)
{
	__block bool result = false;
#if __arm64__
	const uint64_t slide = (uint64_t) image - image->preferredLoadAddress();
	image->forEachSection(^(const dyld3::MachOAnalyzer::SectionInfo& section, bool malformed, bool& stop) {
		if (malformed || !(section.sectFlags & (S_ATTR_PURE_INSTRUCTIONS | S_ATTR_SOME_INSTRUCTIONS)))
			return;
		const uint32_t* insn = (const uint32_t*) (section.sectAddr + slide);
		const uint32_t* const end = insn + section.sectSize / sizeof(uint32_t);
		for (insn = dyld_tsd_next_read(insn, end); insn + 1 < end; insn = dyld_tsd_next_read(insn + 1, end)) {
			uint32_t dest;
			if (insn[0] == DYLD_A64_SVC_DARWIN || dyld_tsd_read_pair(insn[0], insn[1], &dest)) {
				result = true;
				stop = true;
				return;
			}
		}
	});
#endif
	return result;
}

static MappedMachO loadDylib(const dyld3::closure::FileSystem& fileSystem, const dyld3::GradedArchs& archs,
                             const std::string& path, const struct stat& info, Diagnostics& diag)
{
	char realerPath[MAXPATHLEN];
	dyld3::closure::LoadedFileInfo file = dyld3::MachOAnalyzer::load(diag, fileSystem, path.c_str(), archs,
	                                                                 dyld3::Platform::macOS, realerPath);
	const dyld3::MachOAnalyzer* image = (const dyld3::MachOAnalyzer*) file.fileContent;
	if (image == nullptr)
		return MappedMachO();
	const bool eligible = image->canBePlacedInDyldCache(path.c_str(), ^(const char* reason) {
		diag.error("%s", reason);
	});
	if (!eligible)
		return MappedMachO();
	if (needsRewrite(image)) {
		diag.error("reads the thread-specific data register or makes system calls itself");
		return MappedMachO();
	}
	return MappedMachO(path, image, file.sliceLen, false, false, file.sliceOffset, info.st_mtime, info.st_ino);
}

// A library without split seg info costs two more mappings in every program, so it is worth a place only when another cached
// library links it.
static void removeUnusedFixedLayoutDylibs(std::vector<MappedMachO>& dylibs)
{
	std::unordered_map<std::string, const dyld3::MachOAnalyzer*> fixedLayout;
	__block std::vector<const dyld3::MachOAnalyzer*> toVisit;
	for (const MappedMachO& dylib : dylibs) {
		if (dylib.mh->hasSplitSeg())
			toVisit.push_back(dylib.mh);
		else
			fixedLayout[dylib.runtimePath] = dylib.mh;
	}
	__block std::unordered_set<const dyld3::MachOAnalyzer*> used;
	const auto* usedDylibs = &used;
	const auto* fixedLayoutDylibs = &fixedLayout;
	while (!toVisit.empty()) {
		const dyld3::MachOAnalyzer* image = toVisit.back();
		toVisit.pop_back();
		image->forEachDependentDylib(^(const char* path, bool, bool, bool, uint32_t, uint32_t, bool&) {
			const auto found = fixedLayoutDylibs->find(path);
			if ((found != fixedLayoutDylibs->end()) && used.insert(found->second).second)
				toVisit.push_back(found->second);
		});
	}
	dylibs.erase(std::remove_if(dylibs.begin(), dylibs.end(), [usedDylibs](const MappedMachO& dylib) {
		return !dylib.mh->hasSplitSeg() && (usedDylibs->count(dylib.mh) == 0);
	}), dylibs.end());
}

static bool isMachO(const std::string& path)
{
	uint32_t magic = 0;
	const int fd = open(path.c_str(), O_RDONLY);
	if (fd == -1)
		return false;
	const bool complete = read(fd, &magic, sizeof(magic)) == sizeof(magic);
	close(fd);
	return complete && ((magic == MH_MAGIC_64) || (magic == FAT_CIGAM) || (magic == FAT_CIGAM_64));
}

// Whether the cache holds the libraries that are installed now: none of the ones in it was replaced or removed since, and no file
// was added or changed after it was built.
static bool isUpToDate(const std::string& cachePath)
{
	struct stat cacheInfo;
	const int fd = open(cachePath.c_str(), O_RDONLY);
	if (fd == -1)
		return false;
	const DyldSharedCache* cache = (const DyldSharedCache*) MAP_FAILED;
	if ((fstat(fd, &cacheInfo) == 0) && (cacheInfo.st_size > (off_t) sizeof(dyld_cache_header)))
		cache = (const DyldSharedCache*) mmap(nullptr, cacheInfo.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
	close(fd);
	if (cache == MAP_FAILED)
		return false;

	__block bool result = strncmp(cache->header.magic, "dyld_v1 ", 8) == 0;
	if (result) {
		cache->forEachImageEntry(^(const char* path, uint64_t mtime, uint64_t inode) {
			struct stat info;
			if (!result)
				return;
			if ((stat(path, &info) != 0) || (info.st_mtime != (time_t) mtime) || (info.st_ino != inode)) {
				if (verbose)
					fprintf(stderr, "%s was replaced\n", path);
				result = false;
			}
		});
	}
	munmap((void*) cache, cacheInfo.st_size);

	for (const char* searchDir : kSearchDirs) {
		if (!result)
			break;
		iterateDirectoryTree("", searchDir, ^(const std::string&) { return !result; },
			^(const std::string& path, const struct stat& info) {
				// Installing a file sets its change time, whatever its modification time says.
				if (!result || (info.st_ctime < cacheInfo.st_mtime) || (path == cachePath))
					return;
				if (isMachO(path)) {
					if (verbose)
						fprintf(stderr, "%s is newer than the cache\n", path.c_str());
					result = false;
				}
			});
	}
	return result;
}

static void usage()
{
	fprintf(stderr, "usage: update_dyld_shared_cache [-force] [-verbose] [-cache_dir directory]\n");
}

int main(int argc, char** argv)
{
	std::string cacheDir = MACOSX_DYLD_SHARED_CACHE_DIR;
	bool force = false;
	static const struct option options[] = {
		{ "cache_dir", required_argument, nullptr, 'd' },
		{ "force", no_argument, nullptr, 'f' },
		{ "verbose", no_argument, nullptr, 'v' },
		{},
	};
	int option;
	while ((option = getopt_long_only(argc, argv, "", options, nullptr)) != -1) {
		switch (option) {
			case 'd':
				cacheDir = optarg;
				break;
			case 'f':
				force = true;
				break;
			case 'v':
				verbose = true;
				break;
			default:
				usage();
				return 1;
		}
	}
	if (optind != argc) {
		usage();
		return 1;
	}

#if __arm64__
	const dyld3::GradedArchs& archs = dyld3::GradedArchs::forName("arm64", false);
#else
	const dyld3::GradedArchs& archs = dyld3::GradedArchs::forName("x86_64", false);
#endif
	// The builder refuses to write through a symbolic link.
	char resolvedDir[PATH_MAX];
	mkpath_np(cacheDir.c_str(), 0755);
	if (realpath(cacheDir.c_str(), resolvedDir) == nullptr) {
		fprintf(stderr, "update_dyld_shared_cache: could not use %s: %s\n", cacheDir.c_str(), strerror(errno));
		return 1;
	}
	cacheDir = resolvedDir;

	// One at a time: launchd may be running another one.
	const int cacheDirFD = open(cacheDir.c_str(), O_RDONLY);
	if (cacheDirFD == -1 || flock(cacheDirFD, LOCK_EX) != 0) {
		fprintf(stderr, "update_dyld_shared_cache: could not lock %s: %s\n", cacheDir.c_str(), strerror(errno));
		return 1;
	}

	const std::string outputPath = cacheDir + "/" DYLD_SHARED_CACHE_BASE_NAME + archs.name();
	if (!force && isUpToDate(outputPath)) {
		if (verbose)
			fprintf(stderr, "%s is up to date\n", outputPath.c_str());
		return 0;
	}

	struct timeval scanTime[2];
	gettimeofday(&scanTime[0], nullptr);
	scanTime[1] = scanTime[0];
	dyld3::closure::FileSystemPhysical fileSystem;

	__block std::vector<MappedMachO> dylibs;
	for (const char* searchDir : kSearchDirs) {
		iterateDirectoryTree("", searchDir, ^(const std::string&) { return false; },
			^(const std::string& path, const struct stat& info) {
				if (!S_ISREG(info.st_mode) || (info.st_size < 0x2000))
					return;
				Diagnostics diag;
				MappedMachO dylib = loadDylib(fileSystem, archs, path, info, diag);
				if (dylib.mh != nullptr)
					dylibs.push_back(dylib);
				else if (verbose && diag.hasError())
					fprintf(stderr, "skipped %s: %s\n", path.c_str(), diag.errorMessage().c_str());
			});
	}

	removeUnusedFixedLayoutDylibs(dylibs);

	// Everything a cached library links has to be cached as well.
	std::vector<std::pair<MappedMachO, std::set<std::string>>> rejected;
	std::unordered_set<std::string> badZippered;
	DyldSharedCache::verifySelfContained(dylibs, badZippered, ^(const std::string&, Diagnostics&) {
		return MappedMachO();
	}, rejected);
	if (verbose) {
		for (const auto& entry : rejected)
			fprintf(stderr, "skipped %s: %s\n", entry.first.runtimePath.c_str(), entry.second.rbegin()->c_str());
	}

	const std::string temporaryPath = outputPath + ".new";
	DyldSharedCache::CreateOptions create = {};
	create.outputFilePath = temporaryPath;
	create.archs = &archs;
	create.platform = dyld3::Platform::macOS;
	create.localSymbolMode = DyldSharedCache::LocalSymbolsMode::keep;
	create.optimizeStubs = false;
	create.optimizeDyldDlopens = false;
	create.optimizeDyldLaunches = false;
	create.codeSigningDigestMode = DyldSharedCache::SHA256only;
	create.dylibsRemovedDuringMastering = false;
	create.inodesAreSameAsRuntime = true;
	// There is no kernel to slide the cache lazily, so its pointers are final and data pages stay shared until written.
	create.cacheSupportsASLR = false;
	create.isLocallyBuiltCache = true;
	create.verbose = verbose;
	create.evictLeafDylibsOnOverflow = true;

	DyldSharedCache::CreateResults results = DyldSharedCache::create(create, fileSystem, dylibs, {}, {});
	if (verbose) {
		for (const std::string& warning : results.warnings)
			fprintf(stderr, "warning: %s\n", warning.c_str());
	}
	if (!results.errorMessage.empty()) {
		fprintf(stderr, "update_dyld_shared_cache: %s\n", results.errorMessage.c_str());
		unlink(temporaryPath.c_str());
		return 1;
	}
	// A file added since the libraries were looked for is newer than the cache. Running programs keep the file they mapped.
	if (utimes(temporaryPath.c_str(), scanTime) != 0 || rename(temporaryPath.c_str(), outputPath.c_str()) != 0) {
		fprintf(stderr, "update_dyld_shared_cache: could not write %s: %s\n", outputPath.c_str(), strerror(errno));
		unlink(temporaryPath.c_str());
		return 1;
	}
	if (verbose)
		fprintf(stderr, "%zu libraries in %s\n", dylibs.size(), outputPath.c_str());
	return 0;
}
