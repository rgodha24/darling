#!/bin/sh
# Builds the compiler plugin of SwiftUI's macros (@Entry, #Preview) for a swift.org toolchain, from the sources next to
# this script: build-swiftui-macros.sh <toolchain>/usr
# A plugin has to use the swift-syntax libraries of the compiler that loads it, so it is built where the toolchain is.
# The compiler searches usr/local/lib/swift/host/plugins of its toolchain by itself.
set -e
usr=$(cd "$1" && pwd)
sources=$(cd "$(dirname "$0")" && pwd)
host=$usr/lib/swift/host
plugins=$usr/local/lib/swift/host/plugins
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
case $(uname) in
Darwin)
	library=libOpenSwiftUIMacros.dylib
	set -- -sdk "$(xcrun --show-sdk-path)" -Xlinker -install_name -Xlinker "@rpath/$library" \
		-Xlinker -rpath -Xlinker @loader_path/../../../../../lib/swift/host ;;
*)
	library=libOpenSwiftUIMacros.so
	set -- -Xlinker -rpath -Xlinker '$ORIGIN/../../../../../lib/swift/host' ;;
esac
"$usr/bin/swiftc" "$@" -O -parse-as-library -emit-library -module-name OpenSwiftUIMacros -package-name OpenSwiftUI \
	-I "$host" -L "$host" -lSwiftSyntax -lSwiftSyntaxBuilder -lSwiftSyntaxMacros -lSwiftSyntaxMacroExpansion \
	-lSwiftParser -lSwiftOperators -lSwiftDiagnostics -lSwiftBasicFormat \
	-o "$work/$library" "$sources"/*.swift
mkdir -p "$plugins"
cp "$work/$library" "$plugins/"
