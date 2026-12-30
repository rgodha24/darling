if (DARLING_BUILD_MACHO)
	# Install the in-prefix SDK so clang inside a guest finds one under
	# CommandLineTools/SDKs. Preserve intra-SDK relative symlinks while
	# dereferencing external symlinks, exclude usr/lib (which contains build-tree
	# symlinks), and lay build-generated headers over the installed copy. The
	# libraries to link with are symlinks to the installed ones.
	set(DARLING_CLT_SDK_SRC "Developer/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk")
	set(DARLING_CLT_SDKS "${CMAKE_INSTALL_PREFIX}/libexec/darling/Library/Developer/CommandLineTools/SDKs")
	set(_darling_sdk_install_code [=[
		set(_sdk_dst "$ENV{DESTDIR}@DARLING_CLT_SDKS@/MacOSX.sdk")
		execute_process(
			COMMAND python3 "@DARLING_TOP_DIRECTORY@/tools/install-sdk.py"
				"${_sdk_dst}"
				"@CMAKE_SOURCE_DIR@/@DARLING_CLT_SDK_SRC@"
				--exclude-prefix usr/lib
				--runtime-root "$ENV{DESTDIR}@CMAKE_INSTALL_PREFIX@/libexec/darling"
				--overlay "@CMAKE_BINARY_DIR@/@DARLING_CLT_SDK_SRC@"
			RESULT_VARIABLE _sdk_rc)
		if(NOT _sdk_rc STREQUAL "0")
			message(FATAL_ERROR "Failed to install Darling SDK to ${_sdk_dst}: ${_sdk_rc}")
		endif()
	]=])
	string(CONFIGURE "${_darling_sdk_install_code}" _darling_sdk_install_code @ONLY)
	install(CODE "${_darling_sdk_install_code}")
	InstallSymlink("MacOSX.sdk" "${DARLING_CLT_SDKS}/MacOSX13.5.sdk")
	# Tools read the version of the system the SDK is for (xcrun --show-sdk-build-version) from here.
	InstallSymlink("../../../../../../../../System/Library/CoreServices/SystemVersion.plist"
		"${DARLING_CLT_SDKS}/MacOSX.sdk/System/Library/CoreServices/SystemVersion.plist")
endif()
