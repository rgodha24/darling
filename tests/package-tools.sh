#!/bin/bash
# pkgbuild, productbuild, productsign and the commands of pkgutil for package files: builds packages from a small app, takes them apart
# again, installs them, and signs them with a certificate made here. Run in the guest: darling shell tests/package-tools.sh
# The certificate needs the openssl command.
set -u
work=$(mktemp -d /tmp/package-tools.XXXXXX)
keychain=$work/test.keychain-db
id=org.example.package-tools.$$
place=/private/tmp/package-tools-installed.$$
ok=0; failed=0
pass() { ok=$((ok + 1)); }
fail() { failed=$((failed + 1)); echo "FAIL: $1"; [ ! -s "$work/log" ] || sed 's/^/    /' "$work/log" | tail -8; }
# runs a command that has to work, or, after "not", one that has to fail
check() { local name=$1; shift; "$@" >"$work/log" 2>&1 && pass || fail "$name"; }
refuse() { local name=$1; shift; "$@" >"$work/log" 2>&1 && fail "$name" || { [ $? -lt 128 ] && pass || fail "$name (crashed)"; }; }
has() { local name=$1; grep -qF -- "$2" "$3" 2>/dev/null && pass || fail "$name: no $2 in $3"; }
hasnt() { local name=$1; grep -qF -- "$2" "$3" && fail "$name: $2 is in $3" || pass; }
old_keychains=$(security list-keychains -d user 2>/dev/null | tr -d '"' | xargs)
cleanup() {
	cd /
	security list-keychains -d user -s $old_keychains >/dev/null 2>&1
	security delete-keychain "$keychain" >/dev/null 2>&1
	for part in "$id" "$id.app" "$id.root" "$id.scripts"; do pkgutil --forget "$part" >/dev/null 2>&1; done
	sudo rm -rf "$work" "$place" # an installed package belongs to root
}
trap cleanup EXIT
cd "$work" || exit 1

bundle() { # path identifier version executable
	mkdir -p "$1/Contents/MacOS"
	cat > "$1/Contents/Info.plist" <<-X
	<?xml version="1.0" encoding="UTF-8"?>
	<plist version="1.0"><dict><key>CFBundleIdentifier</key><string>$2</string><key>CFBundleShortVersionString</key><string>$3</string>
	<key>CFBundleVersion</key><string>7</string><key>CFBundlePackageType</key><string>APPL</string>
	<key>CFBundleExecutable</key><string>$4</string></dict></plist>
	X
	cp /usr/bin/true "$1/Contents/MacOS/$4"
}
root=$work/root; app=$root/Applications/Demo.app
bundle "$app" "$id.app" 1.2 demo
bundle "$app/Contents/PlugIns/Extra.appex" "$id.app.extra" 1.0 extra
mkdir -p "$app/Contents/Resources" "$root/share/empty dir" "$root/share/.svn"
echo "naïve & <text>" > "$app/Contents/Resources/ünïcode & more.txt"
head -c 3000000 /dev/urandom > "$app/Contents/Resources/data"
ln "$app/Contents/Resources/data" "$app/Contents/Resources/data.link"
ln -s ../Resources/data "$app/Contents/MacOS/link"
: > "$root/share/nothing"; echo x > "$root/share/.svn/x"; echo x > "$root/share/.DS_Store"
echo attr > "$root/share/attributes"; xattr -w org.example.key "a value" "$root/share/attributes"
chmod 4755 "$app/Contents/MacOS/demo"; chmod 600 "$root/share/nothing"
mkdir scripts; printf '#!/bin/sh\necho "$2" > "%s/log.pre"\n' "$work" > scripts/preinstall; printf '#!/bin/sh\ncat helper > "%s/log.post"\n' "$work" > scripts/postinstall
echo "from the helper" > scripts/helper; chmod 755 scripts/p*

# a component package of a directory
check "pkgbuild --root" pkgbuild --root root --identifier "$id.root" --version 3.4 --install-location "$place" --scripts scripts root.pkg
has "pkgbuild says what it wrote" "pkgbuild: Wrote package to root.pkg" log
check "expand" pkgutil --expand root.pkg expanded
info=expanded/PackageInfo
has "identifier" "identifier=\"$id.root\"" $info
has "version" 'version="3.4"' $info
has "install location" "install-location=\"$place\"" $info
has "the app is listed" "<bundle path=\"./Applications/Demo.app\" id=\"$id.app\" CFBundleShortVersionString=\"1.2\" CFBundleVersion=\"7\"/>" $info
has "the bundle in it is listed" 'path="./Applications/Demo.app/Contents/PlugIns/Extra.appex"' $info
has "scripts are listed" '<postinstall file="./postinstall"/>' $info
check "Scripts is a directory" cmp scripts/helper expanded/Scripts/helper
check "Payload is a file" test -f expanded/Payload

pkgutil --payload-files root.pkg | sort > files; lsbom -s "$(pkgutil --bom root.pkg)" | sort > listed
check "the bill of materials lists the payload" cmp files listed
has "names are kept" "ünïcode & more.txt" files
hasnt "no .svn" .svn files
hasnt "no .DS_Store" .DS_Store files
lsbom expanded/Bom > listed
has "owner and mode" "$(printf './Applications/Demo.app/Contents/MacOS/demo\t104755\t0/0')" listed
has "size and checksum" "$(cksum < "$app/Contents/Resources/data" | awk '{print $2 "\t" $1}')" listed
has "the count of files" "numberOfFiles=\"$(wc -l < files | tr -d ' ')\"" $info

check "expand-full" pkgutil --expand-full root.pkg full
rm -rf "$root/share/.svn" "$root/share/.DS_Store"
find full/Payload -name '._*' -delete
check "the payload is the same" diff -r root full/Payload
check "links stay links" test "$(readlink full/Payload/Applications/Demo.app/Contents/MacOS/link)" = ../Resources/data
check "flatten" pkgutil --flatten expanded flat.pkg
refuse "flatten keeps what is there" pkgutil --flatten expanded flat.pkg
check "flatten --force" pkgutil --force --flatten expanded flat.pkg
check "flatten-full" pkgutil --flatten-full full flat-full.pkg
check "expand the flattened one" pkgutil --expand-full flat-full.pkg full2
check "it is the same" diff -r full full2
refuse "expand into what is there" pkgutil --expand root.pkg expanded
refuse "expand something else" pkgutil --expand scripts/helper nothing
refuse "no identifier" pkgbuild --root root none.pkg
refuse "no such root" pkgbuild --root missing --identifier x none.pkg
refuse "unknown option" pkgbuild --frobnicate --root root --identifier x none.pkg
refuse "a script that is not executable" sh -c 'mkdir s2; echo x > s2/preinstall; pkgbuild --root root --identifier x --scripts s2 none.pkg'
refuse "root and component" pkgbuild --root root --component "$app" --identifier x none.pkg
check "nothing is written after an error" test ! -e none.pkg

# filters and components
check "pkgbuild --filter" pkgbuild --quiet --root root --identifier x --filter '\.txt$' --filter /data filtered.pkg
check "quiet" test ! -s log
pkgutil --payload-files filtered.pkg > files
hasnt "a filter" .txt files; hasnt "another filter" data files; has "the rest" MacOS/demo files
check "pkgbuild --component" pkgbuild --component "$app" component.pkg
check "expand it" pkgutil --expand component.pkg component
has "inferred identifier" "identifier=\"$id.app\"" component/PackageInfo
has "inferred location" 'install-location="/Applications"' component/PackageInfo
has "the default version" 'version="0"' component/PackageInfo
has "the path of the component" 'path="./Demo.app"' component/PackageInfo
check "pkgbuild --prior" pkgbuild --quiet --root root --prior root.pkg next.pkg
check "expand the next one" pkgutil --expand next.pkg next
has "next version" 'version="4"' next/PackageInfo; has "same location" "$place" next/PackageInfo
check "pkgbuild --nopayload" pkgbuild --nopayload --scripts scripts --identifier "$id.scripts" --min-os-version 11.0 scripts.pkg
check "expand it" pkgutil --expand scripts.pkg only-scripts
check "it has no payload" test ! -e only-scripts/Payload -a ! -e only-scripts/Bom

check "pkgbuild --analyze" pkgbuild --analyze --root root bundles.plist
check "the default is relocatable" test "$(plutil -extract 0.BundleIsRelocatable raw bundles.plist)" = true
check "bundles inside of others" test "$(plutil -extract 0.ChildBundles.0.RootRelativeBundlePath raw bundles.plist)" = Applications/Demo.app/Contents/PlugIns/Extra.appex
awk '/BundleIsRelocatable/ { r = 1 } r && /<true\/>/ { sub("true", "false"); r = 0 } /<string>upgrade/ { sub("upgrade", "update") } { print }' bundles.plist > edited.plist
mv edited.plist bundles.plist
check "pkgbuild --component-plist" pkgbuild --quiet --root root --component-plist bundles.plist --identifier x plist.pkg
check "expand it" pkgutil --expand plist.pkg plist
has "not relocatable" "<relocate/>" plist/PackageInfo; has "update" "<update-bundle>" plist/PackageInfo; has "not upgrade" "<upgrade-bundle/>" plist/PackageInfo
check "analyze again" pkgbuild --quiet --analyze --root root --component-plist bundles.plist again.plist
check "settings are kept" test "$(plutil -extract 0.BundleOverwriteAction raw again.plist)" = update

# products
check "productbuild --synthesize" productbuild --synthesize --package root.pkg --package scripts.pkg made.xml
has "refers to the package" "installKBytes=\"$(sed -n 's/.*installKBytes="\([0-9]*\)".*/\1/p' $info)\">#root.pkg</pkg-ref>" made.xml
has "needs the version of its package" '<os-version min="11.0"/>' made.xml
printf '%s\n' '<plist version="1.0"><dict><key>os</key><array><string>10.6.2</string><string>10.5.4</string></array><key>arch</key><array><string>arm64</string></array>
<key>home</key><true/><key>ram</key><real>2</real></dict></plist>' > needs.plist
check "productbuild --product" productbuild --synthesize --product needs.plist --package root.pkg needs.xml
has "several systems" '<os-version min="10.5.4" before="10.6"/>' needs.xml; has "architecture" 'hostArchitectures="arm64"' needs.xml; has "memory" 'min-gb="2"' needs.xml
mkdir resources; echo '<h1>Hello</h1>' > resources/welcome.html
sed 's/#root.pkg/root.pkg/; s/#scripts.pkg/sub%20dir%2Fscripts.pkg/; s|<choices-outline>|<title>Demo</title><welcome file="welcome.html"/>&|' made.xml > distribution.xml
mkdir -p "packages/sub dir"; cp scripts.pkg "packages/sub dir"
check "productbuild --distribution" productbuild --distribution distribution.xml --package-path packages --resources resources --identifier "$id" --version 9 product.pkg
check "expand the product" pkgutil --expand product.pkg product
check "resources" cmp resources/welcome.html product/Resources/welcome.html
has "the title stays" "<title>Demo</title>" product/Distribution; has "the reference" "#root.pkg" product/Distribution; has "the product" "<product id=\"$id\" version=\"9\"/>" product/Distribution
check "its packages" cmp expanded/Payload product/root.pkg/Payload
check "and their scripts" cmp scripts/helper product/scripts.pkg/Scripts/helper
refuse "a package that is missing" productbuild --distribution distribution.xml missing.pkg
check "productbuild --component" productbuild --component "$app" "$place/Applications" app.pkg
check "productbuild --root" productbuild --identifier "$id.root" --root root "$place" rooted.pkg
check "expand it" pkgutil --expand rooted.pkg rooted
has "its location" "install-location=\"$place\"" "rooted/$id.root.pkg/PackageInfo"

# installing them
export COMMAND_LINE_INSTALL=1
check "install the product" installer -pkg product.pkg -target /
check "what is installed is the same" diff -r "$app" "$place/Applications/Demo.app"
check "the script ran with its helper" cmp scripts/helper log.post
check "the receipt" test "$(pkgutil --pkg-info "$id.root" | sed -n 's/^version: //p')" = 3.4
check "extended attributes are installed" test "$(xattr -p org.example.key "$place/share/attributes")" = "a value"
check "and nothing else in their place" test ! -e "$place/share/._attributes"
sudo rm -rf "$place"
check "install the app" installer -pkg app.pkg -target /
check "the app is there" cmp "$app/Contents/Resources/data" "$place/Applications/Demo.app/Contents/Resources/data"

# signatures
pkgutil --check-signature root.pkg > log; [ $? -eq 1 ] && pass || fail "exit status for no signature"
has "no signature" "Status: no signature" log
for name in "Package Tools Test" "Package Tools Other"; do
	openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj "/CN=$name" -keyout key.pem -out cert.pem >/dev/null 2>&1
	openssl pkcs12 -export -passout pass:x -inkey key.pem -in cert.pem -name "$name" -out "$name.p12" -keypbe PBE-SHA1-3DES -certpbe PBE-SHA1-3DES -macalg sha1 >/dev/null 2>&1
done
security create-keychain -p x "$keychain" && security unlock-keychain -p x "$keychain" && security list-keychains -d user -s "$keychain" $old_keychains
check "import" security import "Package Tools Test.p12" -k "$keychain" -P x -A
check "import" security import "Package Tools Other.p12" -k "$keychain" -P x -A
security set-key-partition-list -S apple-tool:,apple: -s -k x "$keychain" >/dev/null 2>&1
check "pkgbuild --sign" pkgbuild --root root --identifier x --sign "Package Tools Test" --keychain "$keychain" signed.pkg
check "check the signature" pkgutil --check-signature signed.pkg
has "status" "Status: signed by untrusted certificate" log; has "the certificate" "1. Package Tools Test" log
has "its fingerprint" "$(openssl x509 -in cert.pem -noout -enddate >/dev/null; echo 'SHA256 Fingerprint:')" log
check "productbuild --sign" productbuild --distribution distribution.xml --package-path packages --sign "Package Tools Other" signed-product.pkg
check "check it" pkgutil --check-signature signed-product.pkg
check "the fingerprint is that of openssl" test "$(grep -A2 Fingerprint log | tail -2 | tr -d ' \n')" = "$(openssl x509 -in cert.pem -noout -fingerprint -sha256 | sed 's/.*=//' | tr -d ':\n')"
check "productsign" productsign --sign "Package Tools Test" product.pkg resigned.pkg
check "check it" pkgutil --check-signature resigned.pkg
check "productsign replaces a signature" productsign --sign "Package Tools Other" resigned.pkg replaced.pkg
check "check it" pkgutil --check-signature replaced.pkg
has "the new one" "1. Package Tools Other" log; hasnt "not the old one" "Package Tools Test" log
check "expand the signed one" pkgutil --expand resigned.pkg resigned
check "signing changes no file" diff -r product resigned
refuse "an unknown identity" productsign --sign "Nobody Has This" product.pkg none.pkg
refuse "two identities match" productsign --sign "Package Tools" product.pkg none.pkg
check "install a signed package" installer -pkg resigned.pkg -target / -allowUntrusted

# damage, in the content and in the table of contents
size=$(stat -f %z signed.pkg); cp signed.pkg damaged.pkg
printf 'XXXX' | dd of=damaged.pkg bs=1 seek=$((size - 1000)) conv=notrunc 2>/dev/null
refuse "a damaged package" pkgutil --check-signature damaged.pkg
has "is not valid" "Status: invalid signature" log
refuse "is not expanded" pkgutil --expand damaged.pkg damaged
cp signed.pkg damaged.pkg; printf 'XXXX' | dd of=damaged.pkg bs=1 seek=200 conv=notrunc 2>/dev/null
refuse "a damaged table of contents" pkgutil --check-signature damaged.pkg

# an archive cannot write outside of its directory
mkdir -p evil/inner; echo bad > "$work/evil/escaped"; (cd evil/inner && echo ../escaped | cpio -o 2>/dev/null | gzip) > evil.cpio
rm evil/escaped; cp -R only-scripts bad; rm -rf bad/Scripts; cp evil.cpio bad/Scripts
check "make a package with a bad path" pkgutil --flatten bad bad.pkg
refuse "a path that leaves the directory" pkgutil --expand bad.pkg bad-expanded
check "nothing is written there" test ! -e bad-expanded/escaped -a ! -e escaped

echo "$ok passed, $failed failed"
[ $failed -eq 0 ]
