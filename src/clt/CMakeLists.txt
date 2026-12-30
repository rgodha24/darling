project(clt)

# Darling's own developer directory: xcode-select names it when no other developer tools are installed.
set(CLT_ROOT libexec/darling/Library/Developer/DarlingCLT)
set(CLT_PLATFORM ${CLT_ROOT}/Platforms/MacOSX.platform)

install(DIRECTORY DESTINATION ${CLT_ROOT})
install(FILES platform/Info.plist DESTINATION ${CLT_PLATFORM})
install(DIRECTORY DESTINATION ${CLT_PLATFORM}/Developer/SDKs)
foreach(sdk MacOSX.sdk MacOSX13.sdk MacOSX13.5.sdk)
	InstallSymlink(../../../../../CommandLineTools/SDKs/MacOSX.sdk
		${CMAKE_INSTALL_PREFIX}/${CLT_PLATFORM}/Developer/SDKs/${sdk})
endforeach()

add_darling_executable(xcrun_clt xcrun.c)
target_link_libraries(xcrun_clt system CoreFoundation)
set_target_properties(xcrun_clt PROPERTIES OUTPUT_NAME xcrun)
install(TARGETS xcrun_clt DESTINATION ${CLT_ROOT}/usr/bin)
