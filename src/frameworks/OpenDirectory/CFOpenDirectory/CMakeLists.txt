project(CFOpenDirectory)

# CFOpenDirectory is a subframework of OpenDirectory, and is added before it
remove_sdk_framework(OpenDirectory)

set(DYLIB_COMPAT_VERSION "1.0.0")
set(DYLIB_CURRENT_VERSION "1.0.0")

set(FRAMEWORK_VERSION "A")

get_path_preframework(opendirectory_developer_path)
append_path_sdk_subframework(${opendirectory_developer_path} opendirectory_developer_path OpenDirectory
    VERSION ${FRAMEWORK_VERSION}
)

generate_sdk_subframework(CFOpenDirectory
    VERSION ${FRAMEWORK_VERSION}
    HEADER "include/CFOpenDirectory"
	BASE_PATH ${opendirectory_developer_path}
)

add_framework(CFOpenDirectory
	FAT
	CURRENT_VERSION
	VERSION ${FRAMEWORK_VERSION}

	SOURCES
		src/CFOpenDirectory.c
		src/CFOpenDirectoryLocal.c
		src/od_passwd_file.c
		src/od_record_store.c
		src/constants.c
		src/legacy_errors.c

	DEPENDENCIES
		system
		CoreFoundation
)

add_darling_executable(od_record_helper
	src/od_record_helper.c
	src/od_record_store.c
)
target_include_directories(od_record_helper PRIVATE src)
target_link_libraries(od_record_helper CoreFoundation)
install(TARGETS od_record_helper DESTINATION libexec/darling/usr/libexec
	PERMISSIONS SETUID OWNER_READ OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
