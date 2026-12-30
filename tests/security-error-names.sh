#!/bin/bash
# An untrusted certificate is reported with the name of the reason. Run in the guest; needs the openssl command.
work=$(mktemp -d /tmp/error-names.XXXXXX); keychain=$work/k.keychain-db
trap 'security delete-keychain "$keychain"; rm -rf "$work"' EXIT
openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj "/CN=Error Names" -addext extendedKeyUsage=critical,codeSigning -keyout "$work/k" -out "$work/c" 2>/dev/null
openssl pkcs12 -export -passout pass:x -inkey "$work/k" -in "$work/c" -out "$work/p.p12" -keypbe PBE-SHA1-3DES -certpbe PBE-SHA1-3DES -macalg sha1
security create-keychain -p x "$keychain" && security import "$work/p.p12" -k "$keychain" -P x -A >/dev/null
out=$(security find-identity -p codesigning "$keychain"; security error -2147409622; security error -25300)
echo "$out"
[[ $out == *'"Error Names" (CSSMERR_TP_NOT_TRUSTED)'* && $out == *"could not be found in the keychain"* ]] && echo PASS || { echo FAIL; exit 1; }
