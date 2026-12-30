#!/bin/sh
# Put the tools of an open toolchain that Darling does not build into the CommandLineTools
# directory, so xcrun(1) finds them the way it finds the toolchain of an installed developer
# tools package. Usage: clt-tools [bin-dir ...]. Without directories PATH is searched.
# The /usr/bin shims and the CommandLineTools directory itself are never used as sources.
tools="clang clang++ cc c++ gcc g++ git make swift swiftc"
dest=/Library/Developer/CommandLineTools/usr/bin
if [ "$#" -eq 0 ]; then
	oldifs=$IFS; IFS=:; set -- ${PATH:-/usr/bin:/bin}; IFS=$oldifs
fi
mkdir -p "$dest" || exit 1
linked=0
missing=
for tool in $tools; do
	found=
	for dir in "$@"; do
		[ -n "$dir" ] || continue
		case "$dir" in
			/usr/bin|/bin|/usr/sbin|/sbin|/Library/Developer/CommandLineTools/*|/Library/Developer/DarlingCLT/*) continue;;
		esac
		case "$dir" in
			/*) ;;
			*) dir=$(cd "$dir" 2>/dev/null && pwd) || continue;;
		esac
		if [ "$dir" = "$dest" ]; then
			continue
		fi
		if [ -f "$dir/$tool" ] && [ -x "$dir/$tool" ] && ln -sfn "$dir/$tool" "$dest/$tool"; then
			echo "$tool -> $dir/$tool"
			found=1
			linked=1
			# The driver looks for its libraries next to the link it was started from.
			if [ "$tool" = swift ] && [ -d "$dir/../lib/swift" ]; then
				mkdir -p "$dest/../lib" && ln -sfn "$(cd "$dir/../lib/swift" && pwd)" "$dest/../lib/swift"
			fi
			break
		fi
	done
	[ -n "$found" ] || missing="$missing $tool"
done
[ -z "$missing" ] || echo "clt-tools: not found:$missing" >&2
[ "$linked" -eq 1 ]
