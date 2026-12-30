project(libsandbox)

# <darlingserver/sandbox-profile.h>
include_directories(${CMAKE_SOURCE_DIR}/src/external/darlingserver/include)

set(DYLIB_INSTALL_NAME "/usr/lib/system/libsystem_sandbox.dylib")
add_circular(system_sandbox FAT
	SOURCES
	sandbox.c

	SIBLINGS
		system_dyld
	DEPENDENCIES
		system_c
		system_kernel
		system_malloc
		platform
)

install(TARGETS system_sandbox DESTINATION libexec/darling/usr/lib/system)
