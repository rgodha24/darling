#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
#
# Makes disk images with hdiutil create and convert, attaches them and compares what is in them. Run in a Darling guest.
# With a third argument the raw images are kept there, so that fsck.hfsplus can check their volumes on the host.
#
# usage: hdiutil-create.sh <Mach-O executable> <empty scratch directory> [<directory for raw images>]

PROGRAM=${1:?usage: $0 <Mach-O executable> <scratch directory> [<directory for raw images>]}
WORK=${2:?usage: $0 <Mach-O executable> <scratch directory> [<directory for raw images>]}
KEEP=$3
failures=0
pass() { echo "ok: $1"; }
fail() { echo "FAIL: $1"; failures=$((failures + 1)); }
# ok NAME CMD...: the command succeeds
OUT=out.txt
ok() { name=$1; shift; if "$@" > "$OUT" 2>&1; then pass "$name"; else fail "$name: $(tail -3 "$OUT")"; fi; }
# no NAME PATTERN CMD...: the command fails and says PATTERN
no() { name=$1; pattern=$2; shift 2; if "$@" > out.txt 2>&1; then fail "$name: succeeded"; elif grep -q -- "$pattern" out.txt; then pass "$name"; else fail "$name: said $(tail -3 out.txt)"; fi; }

mkdir -p "$WORK" && cd "$WORK" || exit 2
trap 'for m in "$WORK"/m-*; do [ -d "$m" ] && hdiutil detach -quiet -force "$m"; done' EXIT

# the files to copy
mkdir -p tree/dir/sub tree/many tree/empty
echo hello > tree/a.txt
: > tree/dir/zero
head -c 3000000 /dev/urandom > tree/dir/big
head -c 4096 /dev/urandom > tree/dir/block
cp "$PROGRAM" tree/dir/program
chmod 4711 tree/dir/program
chmod 700 tree/empty
ln -s ../a.txt tree/dir/link
ln -s /nowhere tree/dangling
printf 'x' > "tree/dir/colon:name"
for name in zebra Zulu apple Ärger ärmel ßtrasse Été 日本語 'with space' _under .hidden ǅ ⓐ; do echo "$name" > "tree/dir/sub/$name"; done
long=$(printf 'n%.0s' $(seq 1 250))
echo long > "tree/dir/sub/$long"
i=0; while [ $i -lt 1500 ]; do echo $i > "tree/many/File $i"; i=$((i + 1)); done
xattr -w org.test.small value tree/a.txt
xattr -w org.test.dir value tree/dir
head -c 20000 /dev/urandom | xxd -p | tr -d '\n' > large.hex
xattr -wx org.test.large "$(cat large.hex)" tree/a.txt
xattr -w com.apple.ResourceFork 'resource fork data' tree/dir/block
xattr -wx com.apple.FinderInfo 5445585474747874000000000000000000000000000000000000000000000000 tree/dir/block
touch -t 200102030405.06 tree/dir/zero

# same NAME MOUNTPOINT: the volume has what the tree has
same() {
	# what the host has no room for in its own attributes is in a ._ file
	# names are decomposed in the volume, so diff and find would not match these
	for name in Ärger ärmel Été; do cmp -s "tree/dir/sub/$name" "$2/dir/sub/$name" || fail "$1: the file $name"; done
	if diff -r -x dangling -x '._*' -x '*rger' -x '*rmel' -x $'\xc3\x89t\xc3\xa9' -x $'E\xcc\x81te\xcc\x81' tree "$2" > "diff-$1" 2>&1; then pass "$1: same files"; else fail "$1: $(grep -v 'nowhere\|dangling' "diff-$1" | head -3)"; fi
	(cd tree && find . ! -name '._*' ! -name '*rger' ! -name '*rmel' ! -name $'\xc3\x89t\xc3\xa9' ! -name $'E\xcc\x81te\xcc\x81' | sort) > "want-$1"; (cd "$2" && find . ! -name '._*' ! -name '*rger' ! -name '*rmel' ! -name $'\xc3\x89t\xc3\xa9' ! -name $'E\xcc\x81te\xcc\x81' | sort) > "got-$1"
	cmp -s "want-$1" "got-$1" && pass "$1: same names" || fail "$1: names: $(diff "want-$1" "got-$1" | head -3)"
	[ "$(readlink "$2/dangling") $(readlink "$2/dir/link")" = "/nowhere ../a.txt" ] && pass "$1: links" || fail "$1: links"
	[ "$(stat -f '%p %z %m' "$2/dir/program" "$2/empty" "$2/dir/zero" | tr '\n' ' ')" = "$(stat -f '%p %z %m' tree/dir/program tree/empty tree/dir/zero | tr '\n' ' ')" ] \
		|| [ "$(stat -f '%p' "$2/dir/program" "$2/empty")$(stat -f %m "$2/dir/zero")" = "$(stat -f '%p' tree/dir/program tree/empty)$(stat -f %m tree/dir/zero)" ] && pass "$1: modes and times" || fail "$1: modes and times"
	[ "$(xattr -p org.test.small "$2/a.txt") $(xattr -p org.test.dir "$2/dir")" = "value value" ] && pass "$1: attributes" || fail "$1: attributes"
	[ "$(xattr -px org.test.large "$2/a.txt" | tr -d ' \n' | tr A-F a-f)" = "$(cat large.hex)" ] && pass "$1: large attribute" || fail "$1: large attribute"
	[ "$(cat "$2/dir/block/..namedfork/rsrc" 2> /dev/null || xattr -p com.apple.ResourceFork "$2/dir/block")" = "resource fork data" ] && pass "$1: resource fork" || fail "$1: resource fork"
	[ "$(xattr -px com.apple.FinderInfo "$2/dir/block" | tr -d ' \n' | cut -c1-16)" = 5445585474747874 ] && pass "$1: Finder information" || fail "$1: Finder information"
}
# check NAME IMAGE: attaches the image, compares it and detaches it
check() {
	OUT=out-$1.txt
	mkdir -p "m-$1"
	ok "$1: attach" hdiutil attach -nobrowse -mountpoint "$PWD/m-$1" "$2"
	same "$1" "m-$1"
	ok "$1: detach" hdiutil detach "$PWD/m-$1"
}

ok "UDZO from a folder" hdiutil create -volname 'My Volume' -srcfolder tree -ov -format UDZO udzo.dmg
grep -q "^created: .*/udzo.dmg$" out.txt && pass "prints the image" || fail "printed $(cat out.txt)"
ok "UDRW, name first" hdiutil create udrw.dmg -srcfolder tree -volname 'My Volume' -fs HFS+ -format UDRW
check udzo udzo.dmg > udzo.log &
check udrw udrw.dmg > udrw.log &
(
	OUT=out-back
	ok "convert to a raw image" hdiutil convert udzo.dmg -format UDRW -o back.dmg
	for format in UDZO UDBZ ULFO ULMO UDRO; do
		(
			OUT=out-$format
			ok "convert to $format" hdiutil convert udrw.dmg -format $format -o "conv-$format"
			ok "$format verifies" hdiutil verify "conv-$format.dmg"
			ok "$format back to raw" hdiutil convert "conv-$format.dmg" -format UDRW -o "raw-$format.dmg"
			cmp -s "raw-$format.dmg" udrw.dmg && pass "$format has the same disk" || fail "$format has another disk"
		) > "conv-$format.log" 2>&1 &
	done
	wait
	cat conv-*.log
) > conv.log &
wait
cat udzo.log udrw.log conv.log
failures=$(cat udzo.log conv.log udrw.log | grep -c '^FAIL')

no "an image that exists" "create failed - File exists" hdiutil create -srcfolder tree udzo.dmg
no "too small" "No space left on device" hdiutil create -srcfolder tree -size 1m small.dmg
[ ! -e small.dmg ] && pass "nothing is left of it" || fail "a failed create left a file"
no "a folder that is not there" "No such file" hdiutil create -srcfolder none none.dmg
no "a file system that is not supported" "the file system FAT32 is not supported" hdiutil create -srcfolder tree -fs FAT32 none.dmg
no "a raw image has no checksum" "no checksum" hdiutil verify udrw.dmg
cp udzo.dmg damaged.dmg
printf 'XXXX' | dd of=damaged.dmg bs=1 seek=2000000 conv=notrunc 2> /dev/null
no "a damaged image" "is INVALID" hdiutil verify damaged.dmg

mkdir -p My.app/Contents/MacOS
cp "$PROGRAM" My.app/Contents/MacOS/my
printf '<plist version="1.0"><dict><key>CFBundleExecutable</key><string>my</string><key>CFBundleIdentifier</key><string>org.test.my</string><key>CFBundlePackageType</key><string>APPL</string></dict></plist>' > My.app/Contents/Info.plist
printf '#!/bin/sh\n' > My.app/Contents/MacOS/script.sh
codesign -f --deep -s - My.app 2> /dev/null
ok "a bundle as the source" hdiutil create -srcfolder My.app -format ULFO app.dmg
ok "attach it under /Volumes" hdiutil attach app.dmg
volume=$(sed -n 's,.*\(/Volumes/.*\),\1,p' out.txt)
[ "$volume" = /Volumes/My ] && pass "the volume has the name of the bundle" || fail "the volume is $volume"
ok "the signature in the volume verifies, also the one in attributes" codesign --verify --deep --strict "$volume/My.app"
ok "detach it" hdiutil detach "$volume"
ok "several sources" hdiutil create -srcfolder My.app -srcfolder tree/dir -volname Two two.dmg
mkdir -p m-two && hdiutil attach -quiet -mountpoint "$PWD/m-two" two.dmg
[ "$(ls m-two | tr '\n' ' ')" = "My.app dir " ] && pass "both are items of the volume" || fail "the volume has $(ls m-two)"
hdiutil detach -quiet "$PWD/m-two"

ok "an empty image" hdiutil create -size 10m -volname Empty empty.dmg
[ "$(stat -f %z empty.dmg)" = 10485760 ] && pass "its size" || fail "its size is $(stat -f %z empty.dmg)"
mkdir case1 case2 && echo a > case1/name && echo b > case2/NAME
no "names that differ in case only" "have the same name" hdiutil create -srcfolder case1/name -srcfolder case2/NAME case.dmg
ok "case-sensitive and journaled" hdiutil create -srcfolder case1/name -srcfolder case2/NAME -fs 'Case-sensitive Journaled HFS+' -format UDRW case.dmg
mkdir -p m-case && hdiutil attach -quiet -mountpoint "$PWD/m-case" case.dmg
[ "$(cat m-case/name m-case/NAME | tr '\n' ' ')" = "a b " ] && pass "both files" || fail "both files: $(ls m-case)"
hdiutil detach -quiet "$PWD/m-case"
ok "journaled, without a map" hdiutil create -srcfolder tree -fs HFS+J -layout NONE -format UDRW plain.dmg
check plain plain.dmg
OUT=out.txt
ok "a disk image is signed" codesign -s - udzo.dmg
ok "and verifies" codesign --verify --strict udzo.dmg
ok "a signed image has right checksums" hdiutil verify udzo.dmg

[ -n "$KEEP" ] && cp udrw.dmg empty.dmg case.dmg plain.dmg back.dmg "$KEEP/"
[ $failures -eq 0 ] && echo PASS || { echo "$failures failures"; exit 1; }
