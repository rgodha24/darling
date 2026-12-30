#ifndef __DYLD_SYSTEM_LIBRARY_ALIASES_H__
#define __DYLD_SYSTEM_LIBRARY_ALIASES_H__

#include <string.h>

// Since macOS 11 the linker names of libSystem (libc.dylib, libm.dylib, ...) are in the SDK and in the dyld shared
// cache, which records them as aliases, but not in the file system. Programs load them by these names and also use
// their absence from /usr/lib to tell such a system. Without a shared cache dyld has to know the aliases itself.
// The names are those of create_dylib_symlinks.sh in Apple's Libsystem project.
// Returns the path of the library, or nullptr if the path is not an alias.
static inline const char* systemLibraryAlias(const char* path)
{
	static const char prefix[] = "/usr/lib/lib";
	static const char* const names[] = {
		"System.dylib", "c.dylib", "dbm.dylib", "dl.dylib", "info.dylib", "m.dylib", "mx.A.dylib", "mx.dylib",
		"poll.dylib", "proc.dylib", "pthread.dylib"
	};
	if ( strncmp(path, prefix, sizeof(prefix) - 1) != 0 )
		return nullptr;
	for (const char* name : names) {
		if ( strcmp(path + sizeof(prefix) - 1, name) == 0 )
			return "/usr/lib/libSystem.B.dylib";
	}
	return nullptr;
}

#endif
