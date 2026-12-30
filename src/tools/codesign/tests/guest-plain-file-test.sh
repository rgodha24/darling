#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
#
# Signs files that have no place for a signature, whose signatures are kept in extended attributes, and checks what the options
# for displaying print. Run in a Darling guest.
#
# usage: guest-plain-file-test.sh <Mach-O executable> <empty scratch directory>

PROGRAM=${1:?usage: $0 <Mach-O executable> <scratch directory>}
WORK=${2:?usage: $0 <Mach-O executable> <scratch directory>}
codesign=${CODESIGN:-codesign}
failures=0

# expect NAME STATUS PATTERN ARGUMENTS...: codesign ends with STATUS and says PATTERN (empty: says nothing)
expect() {
	name=$1; status=$2; pattern=$3; shift 3
	"$codesign" "$@" > out.txt 2>&1
	got=$?
	if [ $got -eq "$status" ] && { [ -n "$pattern" ] && grep -q -- "$pattern" out.txt || [ -z "$pattern$(cat out.txt)" ]; }; then
		echo "ok: $name"
	else
		echo "FAIL: $name: status $got: $(head -3 out.txt)"
		failures=$((failures + 1))
	fi
}
check() { name=$1; shift; if "$@"; then echo "ok: $name"; else echo "FAIL: $name"; failures=$((failures + 1)); fi; }

mkdir -p "$WORK" && cd "$WORK" || exit 2
cp "$PROGRAM" program

echo 'some text' > text
printf '#!/bin/sh\necho hi\n' > script
: > empty
printf '\177ELF' > elf
expect "an unsigned file" 1 "code object is not signed at all" --verify text
for file in text script empty elf; do
	cp $file $file.before
	expect "$file signs" 0 "" -s - $file
	check "the content of $file stays" cmp $file $file.before
	check "the signature of $file is an attribute" test "$(xattr $file | grep -c '^com.apple.cs.Code')" -ge 2
	expect "$file verifies" 0 "" --verify --strict $file
done
expect "signing again needs --force" 1 "is already signed" -s - text
expect "signing again with --force" 0 "replacing existing signature" --force -s - text
expect "the options in one word, as many build scripts have them" 0 "replacing existing signature" -fs - text
expect "options after the path" 0 "replacing existing signature" text --force --sign -
expect "-v reports what was signed" 0 "^text: signed generic \[text\]\$" -v -f -s - -i text text
expect "display" 0 "^Format=generic\$" -dv text
echo 'SOME text' > text
expect "changed content" 1 "^text: invalid signature (code or signature have been modified)\$" --verify text
echo more >> text
expect "added content" 1 "^text: invalid" --verify text
cp -p script copy
expect "a copy with its attributes" 0 "" --verify copy
expect "the signature is removed" 0 "" --remove-signature script
expect "no signature is left" 1 "not signed at all" --verify script
expect "a file that is not there" 1 "^none: No such file or directory\$" -s - none
expect "the first failure ends the work" 1 "^none: No such file" -s - none script
expect "nothing after it was signed" 1 "not signed at all" --verify script
expect "--continue goes on after a failure" 1 "^none: No such file" --continue -s - none script
expect "the rest was signed" 0 "" --verify script

cat > ent.plist <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>org.test.list</key><array><string>one</string><integer>2</integer></array>
<key>org.test.flag</key><true/>
</dict></plist>
PLIST
expect "entitlements and the hardened runtime" 0 "replacing" -f -s - -o runtime --entitlements ent.plist program
expect "they verify" 0 "" --verify --strict --deep program
expect "the runtime flag" 0 "flags=0x10002(adhoc,runtime)" -dv program
"$codesign" -d --entitlements - program > readable 2> /dev/null
printf '[Dict]\n\t[Key] org.test.flag\n\t[Value]\n\t\t[Bool] true\n\t[Key] org.test.list\n\t[Value]\n\t\t[Array]\n\t\t\t[String] one\n\t\t\t[Int] 2\n' > wanted
check "entitlements as text" cmp wanted readable
"$codesign" -d --entitlements - --xml program > xml 2> /dev/null
check "entitlements as XML" cmp ent.plist xml
"$codesign" -d --entitlements :- program > xml 2> /dev/null
check "entitlements as XML, the old way" cmp ent.plist xml
"$codesign" -d --entitlements out.der --der program 2> /dev/null
check "entitlements as DER" grep -q org.test.flag out.der
"$codesign" -f -s - program 2> /dev/null
"$codesign" -d --entitlements - program > readable 2> /dev/null
check "no entitlements" test ! -s readable
expect "something that is not a property list" 1 "^script: cannot read entitlement data" -f -s - --entitlements script program

expect "a designated requirement" 0 "replacing" -f -s - -r '=designated => identifier "org.test.own"' -i org.test.own program
expect "it is displayed" 0 '^designated => identifier "org.test.own"$' -d -r - program
expect "it is satisfied" 0 "satisfies its Designated Requirement" -vv program
expect "a designated requirement that the code does not satisfy" 0 "replacing" -f -s - -r '=designated => identifier other' -i org.test.own program
expect "verifying says so" 3 "does not satisfy its designated Requirement" -vv program
"$codesign" -f -s - program 2> /dev/null
expect "the implicit designated requirement" 0 '^# designated => cdhash H"' -d -r- program
expect "--prefix" 0 "replacing" -f -s - --prefix org.test. program
expect "the prefix is used" 0 "^Identifier=org.test.program" -dv program

[ $failures -eq 0 ] && echo PASS || { echo "$failures failures"; exit 1; }
