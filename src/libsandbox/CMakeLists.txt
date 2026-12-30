project(sandbox_not_system)

set(DYLIB_INSTALL_NAME "/usr/lib/libsandbox.1.dylib")
set(DYLIB_COMPAT_VERSION "1.0.0")
set(DYLIB_CURRENT_VERSION "1.0.0")

include_directories(
    ${CMAKE_SOURCE_DIR}/src/external/darlingserver/include
    include
)

add_darling_library(sandbox_not_system SHARED
    src/sandbox.c
    src/sbpl.c
    ${CMAKE_SOURCE_DIR}/src/external/darlingserver/src/sandbox-regex.c
)
set_target_properties(sandbox_not_system PROPERTIES OUTPUT_NAME sandbox.1)
make_fat(sandbox_not_system)
target_link_libraries(sandbox_not_system system)
install(TARGETS sandbox_not_system DESTINATION libexec/darling/usr/lib)
InstallSymlink(libsandbox.1.dylib ${CMAKE_INSTALL_PREFIX}/libexec/darling/usr/lib/libsandbox.dylib)

add_darling_executable(sandbox-exec src/sandbox-exec.c)
target_link_libraries(sandbox-exec sandbox_not_system)
install(TARGETS sandbox-exec DESTINATION libexec/darling/usr/bin)

install(FILES profiles/system.sb DESTINATION libexec/darling/System/Library/Sandbox/Profiles)
