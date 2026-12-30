project(update_dyld_shared_cache)

include(darling_exe)

set(dyld_dir ${CMAKE_CURRENT_SOURCE_DIR}/../..)
include_directories(BEFORE
	${dyld_dir}/include
	${dyld_dir}/include/mach-o
	${dyld_dir}/dyld3/shared-cache
	${dyld_dir}/dyld3
	${dyld_dir}/src
	${dyld_dir}
)
add_compile_options(-O2 -fno-strict-aliasing "$<$<COMPILE_LANGUAGE:CXX>:-std=c++17>" -Wno-vla-cxx-extension)
add_definitions(-nostdinc -D_LIBCPP_ENABLE_CXX17_REMOVED_UNARY_BINARY_FUNCTION=1 -DBUILDING_CACHE_BUILDER=1 -DBUILDING_UPDATE_DYLD_CACHE_BUILDER=1)

add_darling_executable(update_dyld_shared_cache
	update_dyld_shared_cache.cpp
	${dyld_dir}/dyld3/Closure.cpp
	${dyld_dir}/dyld3/ClosureBuilder.cpp
	${dyld_dir}/dyld3/ClosureFileSystemNull.cpp
	${dyld_dir}/dyld3/ClosureFileSystemPhysical.cpp
	${dyld_dir}/dyld3/ClosureWriter.cpp
	${dyld_dir}/dyld3/Diagnostics.cpp
	${dyld_dir}/dyld3/JSONReader.mm
	${dyld_dir}/dyld3/MachOAnalyzer.cpp
	${dyld_dir}/dyld3/MachOAnalyzerSet.cpp
	${dyld_dir}/dyld3/MachOFile.cpp
	${dyld_dir}/dyld3/MachOLoaded.cpp
	${dyld_dir}/dyld3/PathOverrides.cpp
	${dyld_dir}/dyld3/RootsChecker.cpp
	${dyld_dir}/dyld3/shared-cache/AdjustDylibSegments.cpp
	${dyld_dir}/dyld3/shared-cache/CacheBuilder.cpp
	${dyld_dir}/dyld3/shared-cache/DyldSharedCache.cpp
	${dyld_dir}/dyld3/shared-cache/FileUtils.cpp
	${dyld_dir}/dyld3/shared-cache/IMPCaches.cpp
	${dyld_dir}/dyld3/shared-cache/OptimizerBranches.cpp
	${dyld_dir}/dyld3/shared-cache/OptimizerLinkedit.cpp
	${dyld_dir}/dyld3/shared-cache/OptimizerObjC.cpp
	${dyld_dir}/dyld3/shared-cache/SharedCacheBuilder.cpp
)
target_link_libraries(update_dyld_shared_cache system cxx Foundation)
install(TARGETS update_dyld_shared_cache DESTINATION libexec/darling/usr/bin)

# Builds the cache of a new prefix in the background, and again when libraries were replaced. Not tried on x86 yet.
if (TARGET_ARM64)
	install(FILES org.darlinghq.update_dyld_shared_cache.plist DESTINATION libexec/darling/System/Library/LaunchDaemons)
endif (TARGET_ARM64)
