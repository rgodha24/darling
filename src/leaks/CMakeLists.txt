project(leaks)

add_darling_executable(leaks leaks.c)

install(TARGETS leaks DESTINATION libexec/darling/usr/bin)
