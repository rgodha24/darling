# SPDX-License-Identifier: Apache-2.0
# Copyright (C) 2026 Lubos Dolezel

add_darling_swift_library(OSLog INTERFACE
	SOURCES "${CMAKE_CURRENT_LIST_DIR}/OSLog.swift"
	MODULES os Foundation CoreGraphics Dispatch CoreFoundation ObjectiveC Darwin XPC
	WEAK_MODULES Combine
	# The class os.OSLog has the name of this module: the aliases in the interface keep them apart.
	FLAGS ${overlay_shims} -Xfrontend -alias-module-names-in-module-interface
	LIBRARIES OSLog Foundation)
