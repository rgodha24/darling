project(tools)

if (COMPONENT_cli)
	set(CMAKE_INSTALL_DEFAULT_COMPONENT_NAME "cli")

	add_darling_executable(sw_vers sw_vers.c)
	add_darling_executable(system_profiler system_profiler.c)
	add_darling_executable(sudo sudo.c)
	add_darling_executable(codesign
		codesign/codesign.c
		codesign/certificate.c
		codesign/code.c
		codesign/display.c)
	add_darling_executable(dsmemberutil dsmemberutil.c)
	add_darling_executable(softwareupdate softwareupdate.c)
	add_darling_executable(spctl spctl.c)
	add_darling_executable(darpath darpath.c darpath-map.c)
	add_darling_executable(uuidgen uuidgen.c)
	add_darling_executable(createhomedir createhomedir.c homedir.c)
	add_darling_executable(sysadminctl sysadminctl.c homedir.c)
	add_darling_executable(passwd passwd.c)
	add_darling_executable(derq derq.c entitlements/entitlements-der.c entitlements/entitlements-plist.c)

	install(TARGETS sw_vers sudo codesign dsmemberutil darpath derq uuidgen DESTINATION libexec/darling/usr/bin)
	install(TARGETS softwareupdate spctl system_profiler createhomedir sysadminctl DESTINATION libexec/darling/usr/sbin)
	install(TARGETS passwd DESTINATION libexec/darling/usr/bin
		PERMISSIONS SETUID OWNER_READ OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)

	target_link_libraries(sw_vers CoreFoundation)
	target_link_libraries(system_profiler CoreFoundation IOKit)
	target_link_libraries(derq CoreFoundation)
	target_link_libraries(sysadminctl CoreFoundation CFOpenDirectory)
	target_link_libraries(passwd CoreFoundation CFOpenDirectory)
	target_link_libraries(codesign CoreFoundation Security)

	add_darling_executable(systemsetup systemsetup.c)
	install(TARGETS systemsetup DESTINATION libexec/darling/usr/sbin)

	add_darling_executable(networksetup networksetup.c)
	target_link_libraries(networksetup CoreFoundation SystemConfiguration)
	install(TARGETS networksetup DESTINATION libexec/darling/usr/sbin)

	add_darling_executable(sips sips.c)
	target_link_libraries(sips CoreFoundation CoreGraphics ImageIO)
	install(TARGETS sips DESTINATION libexec/darling/usr/bin)

	add_darling_executable(iconutil iconutil.c)
	target_link_libraries(iconutil CoreFoundation CoreGraphics ImageIO)
	install(TARGETS iconutil DESTINATION libexec/darling/usr/bin)
endif()

if (COMPONENT_gui)
	set(CMAKE_INSTALL_DEFAULT_COMPONENT_NAME "gui")

	add_darling_executable(open open.m)
	target_link_libraries(open CoreServices Foundation AppKit)
	install(TARGETS open DESTINATION libexec/darling/usr/bin)
endif()
