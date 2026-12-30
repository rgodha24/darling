project(system_coreservices)

cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -nostdinc -D__DARWIN_UNIX03 -fPIC -w")

set(DYLIB_INSTALL_NAME "/usr/lib/system/libsystem_coreservices.dylib")
add_circular(system_coreservices FAT
	SOURCES
		dirhelper.c
		NSSystemDirectories.c
		sysdir.c
	DEPENDENCIES
		system_c
		system_dyld
		platform
		system_pthread
		system_kernel
		system_info
		launch
)

# The ppc slice (opt-in, see cmake/darling_ppc.cmake); NSSystemDirectories is part of libSystem on Mac OS X 10.5
if (DARLING_PPC)
	darling_ppc_library(system_coreservices
		SOURCES dirhelper.c NSSystemDirectories.c sysdir.c
		INSTALL_NAME /usr/lib/system/libsystem_coreservices.dylib
		LIBRARIES system_c system_dyld platform system_pthread system_kernel system_info)
	darling_ppc_merge(system_coreservices system_coreservices)
endif ()

install(TARGETS system_coreservices DESTINATION libexec/darling/usr/lib/system)

add_darling_executable(dirhelper dirhelperd.c)
target_link_libraries(dirhelper bsm.0)
install(TARGETS dirhelper DESTINATION libexec/darling/usr/libexec)
install(FILES com.apple.bsd.dirhelper.plist DESTINATION libexec/darling/System/Library/LaunchDaemons)
