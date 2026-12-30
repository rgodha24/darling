# The linker of Darling's developer directory: the sources of ../src built to run inside the prefix.
# The linker built there runs on the host and cannot see the prefix's file system.
project(ld64_guest)

set(LD64_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../src)

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -fblocks -w")
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fblocks -std=c++11 -w")

include_directories(BEFORE
	${LD64_SRC}
	${LD64_SRC}/ld
	${LD64_SRC}/ld/parsers
	${LD64_SRC}/abstraction
	${LD64_SRC}/3rd
	${CMAKE_CURRENT_SOURCE_DIR}/../../include
)

add_definitions(-DPROGRAM_PREFIX="")

# The host of the linker is the machine that Darling runs on.
if (TARGET_arm64)
	add_definitions(-DEMULATED_HOST_CPU_TYPE=16777228 -DEMULATED_HOST_CPU_SUBTYPE=0)
else ()
	add_definitions(-DEMULATED_HOST_CPU_TYPE=16777223 -DEMULATED_HOST_CPU_SUBTYPE=3)
endif ()

add_darling_executable(ld64_guest
	${LD64_SRC}/ld/InputFiles.cpp
	${LD64_SRC}/ld/OutputFile.cpp
	${LD64_SRC}/ld/SymbolTable.cpp
	${LD64_SRC}/ld/code-sign-blobs/blob.cpp
	${LD64_SRC}/ld/parsers/lto_file.cpp
	${LD64_SRC}/ld/parsers/opaque_section_file.cpp
	${LD64_SRC}/ld/parsers/macho_relocatable_file.cpp
	${LD64_SRC}/ld/parsers/macho_dylib_file.cpp
	${LD64_SRC}/ld/parsers/textstub_dylib_file.cpp
	${LD64_SRC}/ld/parsers/archive_file.cpp
	${LD64_SRC}/ld/Options.cpp
	${LD64_SRC}/ld/Resolver.cpp
	${LD64_SRC}/ld/ld.cpp
	${LD64_SRC}/ld/Snapshot.cpp
	${LD64_SRC}/ld/passes/branch_island.cpp
	${LD64_SRC}/ld/passes/compact_unwind.cpp
	${LD64_SRC}/ld/passes/code_dedup.cpp
	${LD64_SRC}/ld/passes/got.cpp
	${LD64_SRC}/ld/passes/inits.cpp
	${LD64_SRC}/ld/passes/thread_starts.cpp
	${LD64_SRC}/ld/passes/tlvp.cpp
	${LD64_SRC}/ld/passes/branch_shim.cpp
	${LD64_SRC}/ld/passes/dtrace_dof.cpp
	${LD64_SRC}/ld/passes/order.cpp
	${LD64_SRC}/ld/passes/dylibs.cpp
	${LD64_SRC}/ld/passes/stubs/stubs.cpp
	${LD64_SRC}/ld/passes/huge.cpp
	${LD64_SRC}/ld/passes/bitcode_bundle.cpp
	${LD64_SRC}/ld/passes/objc.cpp
	${LD64_SRC}/ld/PlatformSupport.cpp
	${LD64_SRC}/3rd/md5.c
	${LD64_SRC}/3rd/helper.c
	${LD64_SRC}/3rd/qsort_r.c
	${LD64_SRC}/ld/debugline.c
)
target_link_libraries(ld64_guest system cxx)
set_target_properties(ld64_guest PROPERTIES OUTPUT_NAME ld)
install(TARGETS ld64_guest DESTINATION libexec/darling/Library/Developer/DarlingCLT/usr/bin)
