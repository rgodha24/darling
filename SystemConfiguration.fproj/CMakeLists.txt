project(SystemConfiguration)

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -nostdinc -Wno-gcc-compat -Wno-ignored-attributes -DMODULES_SUPPORTED=1")
set(CMAKE_CXX_STANDARD 11)

include(darling_framework)
include(darling_exe)

include_directories(
	${CMAKE_CURRENT_SOURCE_DIR}
	${CMAKE_CURRENT_SOURCE_DIR}/../IPMonitorControl
	${CMAKE_CURRENT_SOURCE_DIR}/../common
	${CMAKE_CURRENT_SOURCE_DIR}/helper
	${CMAKE_CURRENT_BINARY_DIR}
	${CMAKE_CURRENT_BINARY_DIR}/helper
	${CMAKE_CURRENT_SOURCE_DIR}/../Plugins/common
)

add_definitions(-DPRIVATE)

mig(config.defs)
mig(helper/helper.defs)

set(sc_sources
	../darling/src/configd/read-store.c
	../darling/src/SystemConfiguration.fproj/stubs.c
	../darling/src/SystemConfiguration.fproj/stubs.cpp
	SCP.c
	SCPAdd.c
	SCPApply.c
	SCPCommit.c
	SCPGet.c
	SCPList.c
	SCPLock.c
	SCPOpen.c
	SCPPath.c
	SCPRemove.c
	SCPSet.c
	SCPUnlock.c
	SCPreferencesKeychainPrivate.c
	SCNetworkConfigurationInternal.c
	SCNetworkConfigurationPrivate.c
	SCNetworkProtocol.c
	SCNetworkService.c
	SCNetworkSet.c
	SCNetworkInterface.c
	SCPreferencesPathKey.c
	SCD.c
	SCDPrivate.c
	../IPMonitorControl/IPMonitorControl.c
	helper/SCHelper_client.c
	BondConfiguration.c
	BridgeConfiguration.c
	VLANConfiguration.c
	CaptiveNetwork.c
	DHCP.c
	LinkConfiguration.c
	SCNetwork.c
	SCNetworkMigration.c
	VPNService.c
	SCNetworkConnectionPrivate.c
	SCProxies.c
	${CMAKE_CURRENT_BINARY_DIR}/configUser.c
	${CMAKE_CURRENT_BINARY_DIR}/helper/helperUser.c
	SCDKeys.c
	SCSchemaDefinitions.c
)

set(FRAMEWORK_VERSION "A")

remove_sdk_framework(SystemConfiguration)

generate_sdk_framework(SystemConfiguration
    VERSION ${FRAMEWORK_VERSION}
    HEADER "../darling/include/SystemConfiguration"
)

add_framework(SystemConfiguration
	FAT
	CURRENT_VERSION
	SOURCES
		${sc_sources}
	VERSION ${FRAMEWORK_VERSION}
	DEPENDENCIES
		system
		CoreFoundation
		cxx
		IOKit
		xpc
)

# The ppc slice (Mac OS X 10.5 code): the same sources, without the MIG clients, which have no server in
# Darling (there is no configd: the store and the proxies are answered in the process)
if (DARLING_PPC)
	set(cf_ppc_mirror_dir "${CMAKE_BINARY_DIR}/src/external/corefoundation/ppc-mirror")
	set(sc_ppc_sources ${sc_sources})
	list(FILTER sc_ppc_sources EXCLUDE REGEX "User\\.c$")
	set_property(SOURCE ../darling/src/SystemConfiguration.fproj/stubs.cpp APPEND_STRING PROPERTY PPC_COMPILE_FLAGS " -std=gnu++17")
	darling_ppc_library(SystemConfiguration
		SOURCES ${sc_ppc_sources}
		COMPILE_DEPENDS "${cf_ppc_mirror_dir}/corefoundation.stamp"
		DEFINITIONS PRIVATE
		INCLUDE_DIRECTORIES
			"${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/../darling/include"
			"${cf_ppc_mirror_dir}/corefoundation" "${cf_ppc_mirror_dir}/corefoundation/include"
		OUTPUT_NAME SystemConfiguration
		INSTALL_NAME /System/Library/Frameworks/SystemConfiguration.framework/Versions/A/SystemConfiguration
		COMPATIBILITY_VERSION 1.0.0
		CURRENT_VERSION 0.0.0
		# libgcc_s.1: the unwinder of C++ code for Mac OS X 10.5 (_Unwind_Resume)
		LIBRARIES system cxx CoreFoundation gcc_s_1
		STATIC_LIBGCC)
	add_dependencies(SystemConfiguration_ppc cf_ppc_mirror)
	darling_ppc_merge(SystemConfiguration SystemConfiguration)
endif ()

# Host network state has the same provider in the local framework and the
# dynamic-store daemon. Build the read subset with the existing MIG numbers.
set(MIG_NO_XTRACE 1)
mig(config-read.defs)
unset(MIG_NO_XTRACE)
add_darling_executable(darling_configd
	../darling/src/configd/read-server.c
	../darling/src/configd/read-store.c
	${CMAKE_CURRENT_BINARY_DIR}/config-readServer.c
)
set_target_properties(darling_configd PROPERTIES OUTPUT_NAME configd)
target_link_libraries(darling_configd CoreFoundation)
install(TARGETS darling_configd DESTINATION libexec/darling/usr/libexec)

add_darling_executable(scutil ../darling/src/scutil/scutil.c)
target_include_directories(scutil PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../dnsinfo)
target_link_libraries(scutil SystemConfiguration CoreFoundation)
install(TARGETS scutil DESTINATION libexec/darling/usr/sbin)

install(FILES ../configd.tproj/com.apple.configd.plist
	DESTINATION libexec/darling/System/Library/LaunchDaemons)
