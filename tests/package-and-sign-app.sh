#!/bin/bash
# What a release job does, from start to end: makes an app with a framework, a helper and a plain file in Contents/MacOS, signs it with a
# certificate made here, packs it into a disk image and an installer package, then opens both and checks what comes out.
# Run in the guest: darling shell tests/package-and-sign-app.sh. Needs the openssl command.
set -eu
work=$(mktemp -d /tmp/package-and-sign-app.XXXXXX)
keychain=$work/build.keychain-db
identity="Release Test $$"
id=org.example.release-test.$$
before=$(security list-keychains -d user | tr -d '"' | xargs)
finish() {
	status=$?
	cd /
	[ ! -d "$work/mount" ] || hdiutil detach "$work/mount" -quiet >/dev/null 2>&1 || true
	security list-keychains -d user -s $before
	security delete-keychain "$keychain" || true
	pkgutil --forget "$id" >/dev/null 2>&1 || true
	sudo rm -rf "$work" "/private/tmp/$id"
	[ $status -eq 0 ] && echo "PASS" || echo "FAIL: exit status $status after: $step"
}
trap finish EXIT
step() { step=$1; echo "== $1"; }
cd "$work"

step "make an app"
app=stage/Demo.app
framework=$app/Contents/Frameworks/Kit.framework
mkdir -p $app/Contents/{MacOS,Resources/en.lproj} $framework/Versions/A/Resources
cat > $app/Contents/Info.plist <<X
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict><key>CFBundleIdentifier</key><string>$id</string><key>CFBundleExecutable</key><string>demo</string>
<key>CFBundlePackageType</key><string>APPL</string><key>CFBundleShortVersionString</key><string>2.5</string><key>CFBundleVersion</key><string>25</string></dict></plist>
X
sed "s/$id/$id.kit/; s/>demo</>Kit</; s/APPL/FMWK/" $app/Contents/Info.plist > $framework/Versions/A/Resources/Info.plist
cp /usr/bin/true $app/Contents/MacOS/demo; cp /bin/echo $app/Contents/MacOS/helper; cp /usr/lib/libz.1.dylib $framework/Versions/A/Kit
chmod -R u+w stage; chmod 755 $app/Contents/MacOS/*
ln -s A $framework/Versions/Current; ln -s Versions/Current/Kit $framework/Kit; ln -s Versions/Current/Resources $framework/Resources
printf '#!/bin/sh\necho tool\n' > $app/Contents/MacOS/tool; chmod 755 $app/Contents/MacOS/tool
echo '"hello" = "hello";' > $app/Contents/Resources/en.lproj/Localizable.strings
cat > entitlements.plist <<X
<plist version="1.0"><dict><key>com.apple.security.cs.allow-jit</key><true/></dict></plist>
X

step "make a certificate and a keychain"
openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj "/CN=$identity" -addext "extendedKeyUsage=critical,codeSigning" -addext "keyUsage=critical,digitalSignature" \
	-keyout key.pem -out certificate.pem 2>/dev/null
openssl pkcs12 -export -passout pass:secret -inkey key.pem -in certificate.pem -name "$identity" -out certificate.p12 -keypbe PBE-SHA1-3DES -certpbe PBE-SHA1-3DES -macalg sha1
security create-keychain -p password "$keychain"
security set-keychain-settings -lut 21600 "$keychain"
security unlock-keychain -p password "$keychain"
security import certificate.p12 -k "$keychain" -P secret -T /usr/bin/codesign -T /usr/bin/pkgbuild -T /usr/bin/productbuild
security list-keychains -d user -s "$keychain" $before
security set-key-partition-list -S apple-tool:,apple:,codesign: -s -k password "$keychain" >/dev/null
security find-identity -p codesigning "$keychain" | grep "$identity"

step "sign the app"
codesign --force --deep --options runtime --timestamp=none --entitlements entitlements.plist --sign "$identity" $app
codesign --verify --deep --strict --verbose=2 $app
codesign -d --verbose=4 $app 2>&1 | grep -E "^Authority=$identity\$"
codesign -d --verbose=4 $app 2>&1 | grep -E "flags=0x10000\(runtime\)"
codesign -d --entitlements - --xml $app 2>/dev/null | grep -q com.apple.security.cs.allow-jit
codesign --verify --strict $app/Contents/MacOS/tool $framework
$app/Contents/MacOS/demo

step "make a disk image"
ln -s /Applications stage/Applications
hdiutil create -volname "Demo 2.5" -srcfolder stage -format UDZO -ov demo.dmg
codesign --sign "$identity" --timestamp=none demo.dmg
hdiutil verify demo.dmg
codesign --verify --strict demo.dmg

step "make a package"
pkgbuild --component $app --install-location "/private/tmp/$id" component.pkg
productbuild --synthesize --package component.pkg distribution.xml
productbuild --distribution distribution.xml --package-path . --sign "$identity" --keychain "$keychain" demo.pkg

step "check the disk image"
mkdir mount
hdiutil attach demo.dmg -nobrowse -readonly -mountpoint "$work/mount"
diff -r stage/Demo.app mount/Demo.app
test "$(readlink mount/Applications)" = /Applications
codesign --verify --deep --strict mount/Demo.app
mount/Demo.app/Contents/MacOS/helper "runs from the disk image"
hdiutil detach "$work/mount"

step "check the package"
pkgutil --check-signature demo.pkg | tee signature
grep -q "1. $identity" signature
pkgutil --expand-full demo.pkg expanded
find expanded/component.pkg/Payload -name '._*' | head -3
codesign --verify --deep --strict expanded/component.pkg/Payload/Demo.app

step "install the package"
sudo installer -pkg demo.pkg -target / -allowUntrusted
diff -r $app "/private/tmp/$id/Demo.app"
codesign --verify --deep --strict --verbose=2 "/private/tmp/$id/Demo.app"
