# ar and ranlib of Darling's command line tools: the cctools-port sources built to run inside the prefix, like
# ld64/guest. A host build cannot see the prefix's file system or temporary directory.
project(cctools_ar_guest)

set(AR_SRC ${CMAKE_SOURCE_DIR}/src/external/cctools-port/cctools/ar)
set(MISC_SRC ${CMAKE_SOURCE_DIR}/src/external/cctools-port/cctools/misc)
set(LIBSTUFF_SRC ${CMAKE_SOURCE_DIR}/src/external/cctools-port/cctools/libstuff)
set(LIBSTUFF_INCLUDE ${CMAKE_SOURCE_DIR}/src/external/cctools-port/cctools/include)

include_directories(BEFORE ${AR_SRC} ${LIBSTUFF_INCLUDE})
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wno-everything")

add_definitions(
	-DHAVE_BCMP=1 -DHAVE_BCOPY=1
	-D__STDC_LIMIT_MACROS=1 -D__STDC_CONSTANT_MACROS=1
	-DHAVE_EXECINFO_H=1 -D__DARWIN_UNIX03
	-DSTDC_HEADERS=1 -DHAVE_SYS_TYPES_H=1 -DHAVE_SYS_STAT_H=1 -DHAVE_STDLIB_H=1
	-DHAVE_STRING_H=1 -DHAVE_MEMORY_H=1 -DHAVE_STRINGS_H=1 -DHAVE_INTTYPES_H=1
	-DHAVE_STDINT_H=1 -DHAVE_UNISTD_H=1 -DHAVE_DLFCN_H=1
	-DPROGRAM_PREFIX=""
)

include(${CMAKE_SOURCE_DIR}/src/external/cctools-port/cctools/emulated_host.cmake)
if (NOT CCTOOLS_EMULATED_HOST_ARM)
	add_definitions(-DEMULATED_HOST_CPU_TYPE=16777223 -DEMULATED_HOST_CPU_SUBTYPE=3)
else ()
	add_definitions(-DEMULATED_HOST_CPU_TYPE=16777228 -DEMULATED_HOST_CPU_SUBTYPE=0)
endif ()

add_darling_executable(ar_guest
	${AR_SRC}/append.c
	${AR_SRC}/ar.c
	${AR_SRC}/archive.c
	${AR_SRC}/contents.c
	${AR_SRC}/delete.c
	${AR_SRC}/extract.c
	${AR_SRC}/misc.c
	${AR_SRC}/move.c
	${AR_SRC}/print.c
	${AR_SRC}/replace.c
	${LIBSTUFF_SRC}/unix_standard_mode.c
	${LIBSTUFF_SRC}/execute.c
	${LIBSTUFF_SRC}/port.c
	${LIBSTUFF_SRC}/fatals.c
	${LIBSTUFF_SRC}/allocate.c
)
set_target_properties(ar_guest PROPERTIES OUTPUT_NAME ar)
install(TARGETS ar_guest DESTINATION libexec/darling/Library/Developer/DarlingCLT/usr/bin)

add_darling_executable(ranlib_guest
	${MISC_SRC}/libtool.c
	${LIBSTUFF_SRC}/fatals.c
	${LIBSTUFF_SRC}/bytesex.c
	${LIBSTUFF_SRC}/allocate.c
	${LIBSTUFF_SRC}/errors.c
	${LIBSTUFF_SRC}/arch.c
	${LIBSTUFF_SRC}/arch_usage.c
	${LIBSTUFF_SRC}/port.c
	${LIBSTUFF_SRC}/apple_version.c
	${LIBSTUFF_SRC}/execute.c
	${LIBSTUFF_SRC}/rnd.c
	${LIBSTUFF_SRC}/ofile.c
	${LIBSTUFF_SRC}/ofile_error.c
	${LIBSTUFF_SRC}/unix_standard_mode.c
	${LIBSTUFF_SRC}/version_number.c
	${LIBSTUFF_SRC}/print.c
	${LIBSTUFF_SRC}/swap_headers.c
	${LIBSTUFF_SRC}/get_arch_from_host.c
	${LIBSTUFF_SRC}/set_arch_flag_name.c
	${LIBSTUFF_SRC}/get_toc_byte_sex.c
	${LIBSTUFF_SRC}/args.c
	${LIBSTUFF_SRC}/write64.c
	${LIBSTUFF_SRC}/breakout.c
	${LIBSTUFF_SRC}/writeout.c
	${LIBSTUFF_SRC}/checkout.c
	${LIBSTUFF_SRC}/hash_string.c
	${LIBSTUFF_SRC}/reloc.c
	${LIBSTUFF_SRC}/crc32.c
	${LIBSTUFF_SRC}/lto.c
	${LIBSTUFF_SRC}/best_arch.c
	${LIBSTUFF_SRC}/guess_short_name.c
	${LIBSTUFF_SRC}/symbol_list.c
	${LIBSTUFF_SRC}/fatal_arch.c
	${LIBSTUFF_SRC}/ofile_get_word.c
)
target_compile_definitions(ranlib_guest PRIVATE RANLIB=1 PACKAGE_NAME="lipo" PACKAGE_VERSION="1.0")
set_target_properties(ranlib_guest PROPERTIES OUTPUT_NAME ranlib)
install(TARGETS ranlib_guest DESTINATION libexec/darling/Library/Developer/DarlingCLT/usr/bin)
