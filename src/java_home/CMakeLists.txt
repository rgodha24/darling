project(java_home)

add_darling_executable(java_home
	java_home.c
)

target_link_libraries(java_home CoreFoundation)

install(TARGETS java_home DESTINATION libexec/darling/usr/libexec)

install(FILES java_home.1 DESTINATION libexec/darling/usr/share/man/man1)
