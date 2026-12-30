#!/bin/bash
# A disk image that programs change while it is attached (UDRW): what they did is in the image after it is detached, and in a compressed copy.
# Run in the guest: darling shell tests/hdiutil-readwrite.sh
set -u
work=$(mktemp -d /tmp/hdiutil-readwrite.XXXXXX); ok=0; failed=0
cleanup() { cd /; for m in "$work"/m*; do hdiutil detach "$m" -force -quiet >/dev/null 2>&1; done; rm -rf "$work"; }
trap cleanup EXIT
check() { local name=$1; shift; "$@" >"$work/log" 2>&1 && ok=$((ok + 1)) || { failed=$((failed + 1)); echo "FAIL: $name"; tail -5 "$work/log"; }; }
refuse() { local name=$1; shift; "$@" >"$work/log" 2>&1 && { failed=$((failed + 1)); echo "FAIL: $name"; } || ok=$((ok + 1)); }
attach() { mkdir -p "$2"; hdiutil attach "$1" -mountpoint "$2" -nobrowse -noverify -noautoopen "${@:3}" >"$work/log" 2>&1 || { echo "FAIL: attach $1"; cat "$work/log"; failed=$((failed + 1)); }; }
cd "$work" && work=$(pwd -P) && cd "$work" || exit 1

mkdir -p src/dir/sub src/empty; echo old > src/keep; echo gone > src/delete; echo short > src/dir/grow; head -c 2000000 /dev/urandom > src/big
echo x > src/dir/sub/x; ln -s dir/grow src/link; chmod 640 src/keep; xattr -w org.example.old value src/keep; touch -t 202001020304 src/keep
cp /bin/echo src/tool

for kind in "GPTSPUD HFS+" "NONE HFS+" "GPTSPUD HFSX" "GPTSPUD Journaled HFS+"; do
	layout=${kind%% *}; fs=${kind#* }; n="$layout $fs"; rm -f rw.dmg; mkdir -p m
	check "$n: create" hdiutil create -srcfolder src -volname "Read Write" -format UDRW -fs "$fs" -layout "$layout" -size 20m rw.dmg
	attach rw.dmg m -readwrite
	check "$n: the content is there" diff -r src m
	rm -rf want; cp -Rp src want
	for d in m want; do
		echo new > $d/new; echo more >> $d/dir/grow; rm $d/delete; mv $d/dir/sub $d/moved; mkdir -p $d/a/b; cp /usr/bin/true $d/a/b/true; chmod 4755 $d/a/b/true
		ln -s /Applications $d/Applications; printf X | dd of=$d/big bs=1 seek=1000000 conv=notrunc 2>/dev/null; echo changed > $d/link; : > $d/dir/truncated
		mv $d/new $d/keep2; cp $d/keep2 $d/moved/x; xattr -w org.example.new "value 2" $d/keep2; xattr -d org.example.old $d/keep; rmdir $d/empty
	done
	check "$n: changes are seen" diff -r want m
	mkdir "m/ünïcode ü"; echo x > "m/ünïcode ü/x"
	check "$n: a changed program runs" m/a/b/true
	check "$n: codesign in the volume" codesign -f -s - m/tool
	check "$n: a file that is open is still there after it is removed" bash -c 'exec 3<>m/open; echo text >&3; rm m/open; exec 4</dev/fd/3; [ ! -e m/open ]'
	refuse "$n: detach while it is in use" bash -c 'cd m && hdiutil detach "$OLDPWD/m"'
	check "$n: detach" hdiutil detach m
	attach rw.dmg m -readonly
	refuse "$n: read only" touch m/no
	check "$n: the signature is in the image" codesign -v m/tool; cp m/tool want/tool
	check "$n: another name" test -f "m/ünïcode ü/x" # which HFS+ gives back decomposed
	check "$n: the image has the changes" diff -r -x "*code*" want m
	check "$n: modes" test "$(stat -f %Lp:%Lp m/keep)$(stat -f %p m/a/b/true)" = 640:640104755
	check "$n: times" test "$(stat -f %Sm -t %Y%m%d m/keep)" = 20200102
	check "$n: attributes" test "$(xattr -p org.example.new m/keep2)$(xattr m/keep)" = "value 2"
	check "$n: detach again" hdiutil detach m
	check "$n: convert" hdiutil convert rw.dmg -format UDZO -o "z $n.dmg"
	attach "z $n.dmg" m
	refuse "$n: a compressed image is read only" touch m/no
	check "$n: the copy has them too" diff -r -x "*code*" want m
	check "$n: detach the copy" hdiutil detach m
done

# without changes the image stays as it is
sum=$(cksum < rw.dmg); attach rw.dmg m; cat m/big >/dev/null; check "detach" hdiutil detach m
check "an image that nobody wrote to" test "$(cksum < rw.dmg)" = "$sum"

# a full volume
check "a small image" hdiutil create -size 2m -fs HFS+ -volname Small small.dmg
attach small.dmg m
refuse "more than fits" bash -c 'cp src/big m/1 && cp src/big m/2'
check "remove it" rm -f m/1 m/2 m/big
check "what fits" cp -R src/dir m/dir
check "detach" hdiutil detach m
attach small.dmg m; check "it is there" diff -r src/dir m/dir; check "detach" hdiutil detach m

# other ways to unmount
attach small.dmg m; echo 2 > m/two; check "diskutil eject" diskutil eject "$PWD/m"; mkdir -p m; attach small.dmg m; check "eject writes" test -f m/two; check "detach" hdiutil detach m
mkdir -p m; chmod 444 small.dmg; attach small.dmg m; refuse "an image that is read only" touch m/three; check "detach" hdiutil detach m

# the size of an image
size() { stat -f %z small.dmg; }
chmod 644 small.dmg; check "limits" hdiutil resize -limits small.dmg; read -r low now high < log
check "they make sense" test "$low" -le "$now" -a "$now" -lt "$high" -a "$((now * 512))" = "$(size)"
check "resize" hdiutil resize -size 8m small.dmg; check "the new size" test "$(size)" = $((8 * 1024 * 1024))
attach small.dmg m; check "the files are there" test "$(cat m/two)" = 2; check "and room" cp src/big m/big; hdiutil info > info; check "info" grep -q "$work/small.dmg" info
check "info has the device and the mount point" bash -c "awk '\$1 ~ /^.dev.disk[0-9]*s1/ { print \$3 }' info | grep -qx '$work/m'"
hdiutil info -plist > info; check "info -plist" plutil -lint info
refuse "resize while it is attached" hdiutil resize -size 9m small.dmg; check "detach" hdiutil detach m
refuse "too small" hdiutil resize -size 1m small.dmg; check "the smallest" hdiutil resize -sectors min small.dmg
attach small.dmg m; check "all is there" cmp src/big m/big; check "detach" hdiutil detach m

# the name of the volume, and the arguments for its file system
check "fsargs" hdiutil create -srcfolder src -volname "Read Write $$" -fs HFS+ -fsargs "-c c=64,a=16,e=16" -format UDRW named.dmg
check "attach" hdiutil attach named.dmg; echo x > "/Volumes/Read Write $$/x"; check "detach by name" hdiutil detach "/Volumes/Read Write $$"
check "attach again" hdiutil attach named.dmg -readonly; check "same name" test -f "/Volumes/Read Write $$/x"; check "detach" hdiutil detach "/Volumes/Read Write $$"

check "a size with a fraction" hdiutil create -size 2049.75K -ov -volname F f.dmg

# files that are only different in the case of their names can be read
check "HFSX" hdiutil create -size 3m -fs HFSX -volname Case case.dmg; attach case.dmg m; echo 1 > m/name; check "detach" hdiutil detach m
attach case.dmg m; check "a case-sensitive volume" test "$(cat m/name)" = 1; check "detach" hdiutil detach m

echo "$ok passed, $failed failed"; [ $failed -eq 0 ] && echo PASS
