project(OpenDirectory-opendirectoryd)

include_directories(
	include/
	${CMAKE_SOURCE_DIR}/src/frameworks/OpenDirectory/CFOpenDirectory/src
)

add_darling_executable(opendirectoryd
	src/main.c
	src/rpc.c
	${CMAKE_SOURCE_DIR}/src/frameworks/OpenDirectory/CFOpenDirectory/src/od_record_store.c
)
target_link_libraries(opendirectoryd CoreFoundation)

install(TARGETS opendirectoryd DESTINATION libexec/darling/usr/libexec)
install(FILES com.apple.opendirectoryd.plist DESTINATION libexec/darling/System/Library/LaunchDaemons)
