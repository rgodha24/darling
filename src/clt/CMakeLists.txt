project(clt)

set(CLT_ROOT libexec/darling/Library/Developer/DarlingCLT)

install(DIRECTORY DESTINATION ${CLT_ROOT})

add_darling_executable(xcrun_clt xcrun.c ../xcselect/host_sdk.c)
target_include_directories(xcrun_clt PRIVATE ../xcselect ../xcselect/include)
target_link_libraries(xcrun_clt system xcselect CoreFoundation)
set_target_properties(xcrun_clt PROPERTIES OUTPUT_NAME xcrun)
install(TARGETS xcrun_clt DESTINATION ${CLT_ROOT}/usr/bin)
