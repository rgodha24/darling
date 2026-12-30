# Copyright (C) 2026 Lubos Dolezel
#
# XCTest for command-line packages: the framework, its Swift module and library, the xctest(1) runner and the helper that
# `swift test` asks for the names of the tests. macOS has them in the platform directory of the developer tools, so they
# are installed into Darling's own developer directory (src/clt).

project(xctest)

set(XCTEST_CLT /Library/Developer/DarlingCLT)
set(XCTEST_PLATFORM ${XCTEST_CLT}/Platforms/MacOSX.platform/Developer)
set(XCTEST_INCLUDE ${CMAKE_CURRENT_SOURCE_DIR}/include)

add_compile_options(-fobjc-arc -fobjc-arc-exceptions -Wall -Wno-objc-designated-initializers)

file(GLOB XCTEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.m)
add_framework(XCTest
	CURRENT_VERSION
	VERSION A
	PARENT_DIR ${XCTEST_PLATFORM}/Library/Frameworks
	SOURCES ${XCTEST_SOURCES}
	DEPENDENCIES system objc CoreFoundation Foundation)
target_include_directories(XCTest PRIVATE ${XCTEST_INCLUDE} src)
# A test bundle, xctest and Xcode all find the framework through their run path.
set_property(TARGET XCTest PROPERTY DYLIB_INSTALL_NAME "@rpath/XCTest.framework/Versions/A/XCTest")

# SwiftPM builds test bundles for the oldest macOS that XCTest's load commands name; the toolchain's Testing needs 13.
set_property(TARGET XCTest APPEND_STRING PROPERTY LINK_FLAGS " -mmacosx-version-min=13.0")
set(XCTEST_FRAMEWORK libexec/darling${XCTEST_PLATFORM}/Library/Frameworks/XCTest.framework)
install(DIRECTORY include/XCTest/ DESTINATION ${XCTEST_FRAMEWORK}/Versions/A/Headers)
install(FILES include/module.modulemap DESTINATION ${XCTEST_FRAMEWORK}/Versions/A/Modules)
InstallSymlink(Versions/Current/Headers ${CMAKE_INSTALL_PREFIX}/${XCTEST_FRAMEWORK}/Headers)
InstallSymlink(Versions/Current/Modules ${CMAKE_INSTALL_PREFIX}/${XCTEST_FRAMEWORK}/Modules)

add_darling_executable(xctest_tool tools/xctest.m)
target_include_directories(xctest_tool PRIVATE ${XCTEST_INCLUDE} src)
target_link_libraries(xctest_tool system objc CoreFoundation Foundation XCTest)
set_target_properties(xctest_tool PROPERTIES OUTPUT_NAME xctest)
set_property(TARGET xctest_tool APPEND_STRING PROPERTY LINK_FLAGS
	" -Wl,-rpath,@executable_path/../../Platforms/MacOSX.platform/Developer/Library/Frameworks")
install(TARGETS xctest_tool DESTINATION libexec/darling${XCTEST_CLT}/usr/bin)

add_darling_executable(swiftpm-xctest-helper tools/swiftpm-xctest-helper.m)
target_include_directories(swiftpm-xctest-helper PRIVATE ${XCTEST_INCLUDE} src)
target_link_libraries(swiftpm-xctest-helper system objc CoreFoundation Foundation XCTest)
set_property(TARGET swiftpm-xctest-helper APPEND_STRING PROPERTY LINK_FLAGS
	" -Wl,-rpath,@executable_path/../../../../../../Platforms/MacOSX.platform/Developer/Library/Frameworks")
install(TARGETS swiftpm-xctest-helper
	DESTINATION libexec/darling${XCTEST_CLT}/Toolchains/XcodeDefault.xctoolchain/usr/libexec/swift/pm)
# SwiftPM asks xcrun for tools in Toolchains/XcodeDefault.xctoolchain/usr/bin and SourceKitten reads the
# sourcekitd framework under usr/lib of the toolchain xcrun finds there. Link only the Swift command line
# tools, not the whole toolchain directories: xcrun must still find clang, ld and the other tools here.
set(XCTEST_TOOLCHAIN_USR libexec/darling${XCTEST_CLT}/Toolchains/XcodeDefault.xctoolchain/usr)
install(DIRECTORY DESTINATION ${XCTEST_TOOLCHAIN_USR}/bin)
install(DIRECTORY DESTINATION ${XCTEST_TOOLCHAIN_USR}/lib)
foreach(tool swift swiftc swift-build swift-test swift-run swift-package swift-format sourcekit-lsp
		swift-symbolgraph-extract swift-autolink-extract)
	InstallSymlink("../../../../../Toolchains/swift-latest.xctoolchain/usr/bin/${tool}"
		${CMAKE_INSTALL_PREFIX}/${XCTEST_TOOLCHAIN_USR}/bin/${tool})
endforeach()
# The driver looks for its libraries (lib/swift/host) next to the link it was started from.
foreach(library swift clang swift_static swift-6.2 sourcekitdInProc.framework)
	InstallSymlink("../../../../../Toolchains/swift-latest.xctoolchain/usr/lib/${library}"
		${CMAKE_INSTALL_PREFIX}/${XCTEST_TOOLCHAIN_USR}/lib/${library})
endforeach()

# The Swift module: XCTest's assertions and refinements are Swift functions in libXCTestSwiftSupport.dylib, which every
# file that imports the module links (its link name).
if (NOT SWIFT_TOOLCHAIN_FOUND OR NOT BUILD_TARGET_64BIT OR NOT TARGET swiftFoundation)
	return()
endif()
set(DARLING_SWIFT_STDLIB_MODULES "${CMAKE_SOURCE_DIR}/src/external/swift/stdlib-modules")
set(DARLING_SWIFT_RUNTIME_DIR "${CMAKE_SOURCE_DIR}/src/external/swift")

# -import-underlying-module looks for the framework.
set(XCTEST_FRAMEWORKS ${CMAKE_CURRENT_BINARY_DIR}/frameworks)
file(MAKE_DIRECTORY ${XCTEST_FRAMEWORKS}/XCTest.framework/Modules)
file(CREATE_LINK ${XCTEST_INCLUDE}/XCTest ${XCTEST_FRAMEWORKS}/XCTest.framework/Headers SYMBOLIC)
configure_file(include/module.modulemap ${XCTEST_FRAMEWORKS}/XCTest.framework/Modules/module.modulemap COPYONLY)
file(GLOB_RECURSE XCTEST_HEADERS CONFIGURE_DEPENDS ${XCTEST_INCLUDE}/*.h ${CMAKE_CURRENT_SOURCE_DIR}/src/*.h)

file(GLOB XCTEST_SWIFT_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/swift/*.swift)
_darling_swift_resource_dir(resource_dir)
_darling_swift_archs(swift_archs)
foreach(arch IN LISTS swift_archs)
	_darling_swift_cpu_flags(cpu_flags ${arch})
	set(module_dir ${DARLING_SWIFT_MODULE_DIR}/${arch})
	set(output_dir ${CMAKE_CURRENT_BINARY_DIR}/${arch})
	file(MAKE_DIRECTORY ${output_dir})
	_darling_swift_interface(interface XCTest ${arch})
	_darling_swift_compile(XCTestSwiftSupport.${arch} objects_${arch} ${interface}
		OBJECT ${output_dir}/XCTest.swift.o
		MODULE ${output_dir}/XCTest.swiftmodule
		SOURCES ${XCTEST_SWIFT_SOURCES}
		DEPENDS ${module_dir}/Foundation.swiftmodule ${XCTEST_HEADERS}
		COMMON
			-target ${arch}-apple-macosx13.0
			-sdk ${DARLING_SWIFT_SDK} -resource-dir ${resource_dir}
			-F ${XCTEST_FRAMEWORKS} -I ${CMAKE_CURRENT_SOURCE_DIR}/src
			-I ${module_dir} -I ${DARLING_SWIFT_STDLIB_MODULES}
			-module-cache-path ${DARLING_SWIFT_MODULE_CACHE}
			-swift-version 5 -module-name XCTest -module-link-name XCTestSwiftSupport -import-underlying-module
			-enable-library-evolution -parse-as-library -O
			# the class XCTest has the name of the module
			-Xfrontend -alias-module-names-in-module-interface
			${DARLING_SWIFT_SDK_SUBFRAMEWORKS} ${cpu_flags}
		COMMENT "Compiling the Swift module XCTest for ${arch}")
endforeach()
_darling_swift_fat_objects(XCTestSwiftSupport objects objects ${swift_archs})
set_source_files_properties(${objects} PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)

set(DARLING_LIB_ARCHS ${swift_archs})
set(DYLIB_INSTALL_NAME "@rpath/libXCTestSwiftSupport.dylib")
add_darling_library(XCTestSwiftSupport SHARED ${objects})
set_target_properties(XCTestSwiftSupport PROPERTIES LINKER_LANGUAGE C)
set_property(TARGET XCTestSwiftSupport APPEND_STRING PROPERTY LINK_FLAGS
	" -mmacosx-version-min=13.0 -Wl,-L,\"${CMAKE_BINARY_DIR}/src/external/swift\" -Wl,-L,\"${DARLING_SWIFT_RUNTIME_DIR}\"")
target_link_libraries(XCTestSwiftSupport system objc CoreFoundation Foundation XCTest swiftFoundation
	"${DARLING_SWIFT_RUNTIME_DIR}/libswiftCore.dylib" "${DARLING_SWIFT_RUNTIME_DIR}/libswift_Concurrency.dylib")
install(TARGETS XCTestSwiftSupport DESTINATION libexec/darling${XCTEST_PLATFORM}/usr/lib)
install(DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/swift-interfaces/XCTest.swiftmodule
	DESTINATION libexec/darling${XCTEST_PLATFORM}/usr/lib)
