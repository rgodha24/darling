#!/bin/sh
# Guest test: local account plists stay 0600 root-only; /usr/libexec/od_record_helper gives ordinary users
# public records, listing and delayed password results, and refuses misuse.
# Usage: dslocal-auth-helper.sh   (run inside the guest)
fails=0
pass() { echo "ok   $1"; }
fail() { echo "FAIL $1"; fails=$((fails + 1)); }
is() { if [ "$2" = "$3" ]; then pass "$1"; else fail "$1: got '$2', want '$3'"; fi; }
user=dtpriv$$
other=dtpriv2$$
tmp=/tmp/dslocal-helper-$$
cleanup() {
    sudo sysadminctl -deleteUser "$user" >/dev/null 2>&1
    sudo sysadminctl -deleteUser "$other" >/dev/null 2>&1
    rm -rf "$tmp"
}
trap cleanup EXIT
cleanup
mkdir -p "$tmp"
sudo sysadminctl -addUser "$user" -password "pw 1" -shell /bin/sh >/dev/null 2>&1 || fail "create user"
sudo sysadminctl -addUser "$other" -password "other pw" -shell /bin/sh >/dev/null 2>&1 || fail "create other user"
plist=/var/db/dslocal/nodes/Default/users/$user.plist
helper=/usr/libexec/od_record_helper

ls -l "$helper" | awk '$1 ~ /^-r-sr-xr-x$/ && $3 == "root" { ok=1 } END { exit !ok }' && pass "helper is setuid root" || fail "helper is setuid root"
mode=$(ls -l "$plist" 2>/dev/null | awk '{ print $1 " " $3 }')
is "plist is root-only" "$mode" "-rw------- root"
if cat "$plist" >/dev/null 2>&1; then fail "ordinary user cannot read the plist"; else pass "ordinary user cannot read the plist"; fi
if sudo grep -aq ShadowHashData "$plist"; then pass "root sees the single stored hash"; else fail "root sees the single stored hash"; fi

is "dscl reads UserShell" "$(dscl . -read /Users/$user UserShell 2>/dev/null)" "UserShell: /bin/sh"
dscl . -list /Users >"$tmp/list" 2>/dev/null
if grep -qx "$user" "$tmp/list"; then pass "dscl lists users"; else fail "dscl lists users"; fi
if dscl . -read /Users/$user 2>&1 | grep -qE 'ShadowHashData|KerberosKeys|HeimdalSRPKey|AuthenticationAuthority'; then
    fail "dscl hides private attributes"
else
    pass "dscl hides private attributes"
fi
is "dscl says a private key is missing" "$(dscl . -read /Users/$user ShadowHashData 2>&1)" "No such key: ShadowHashData"

if "$helper" read users "$user" >"$tmp/record" 2>/dev/null &&
    grep -aq 'dsAttrTypeStandard:GeneratedUID' "$tmp/record" &&
    ! grep -aqE 'ShadowHashData|KerberosKeys|HeimdalSRPKey|AuthenticationAuthority' "$tmp/record"; then
    pass "helper read returns public attributes only"
else
    fail "helper read returns public attributes only"
fi
if "$helper" read users "$other" >"$tmp/other" 2>/dev/null &&
    ! grep -aqE 'ShadowHashData|KerberosKeys|HeimdalSRPKey|AuthenticationAuthority' "$tmp/other"; then
    pass "helper read hides another user's private attributes"
else
    fail "helper read hides another user's private attributes"
fi

before=$(sudo cksum "$plist")
is "helper verify right" "$(printf 'pw 1' | "$helper" verify "$user" 2>/dev/null)" "right"
is "helper verify wrong" "$(printf 'bad' | "$helper" verify "$user" 2>/dev/null)" "wrong"
is "helper verify no such user" "$(printf 'bad' | "$helper" verify no_such_user_$$ 2>/dev/null)" "no such user"
after=$(sudo cksum "$plist")
is "helper never writes" "$after" "$before"
is "dscl authonly right" "$(dscl . -authonly "$user" "pw 1" >/dev/null 2>&1; echo $?)" 0
dscl . -authonly "$user" wrong >/dev/null 2>&1; [ $? != 0 ] && pass "dscl authonly wrong fails" || fail "dscl authonly wrong fails"
start=$(date +%s)
for i in 1 2 3 4 5 6; do dscl . -authonly "$user" wrong >/dev/null 2>&1; done
end=$(date +%s)
[ $((end - start)) -ge 1 ] && pass "wrong password is delayed" || fail "wrong password is delayed"

for bad in "../$user" ".." ".hidden" "a/b" "users/../$user" ""; do
    "$helper" read users "$bad" >"$tmp/out" 2>&1
    rc=$?
    [ $rc -ne 0 ] && [ ! -s "$tmp/out" ] || fail "rejects name '$bad'"
done
"$helper" list ../users >"$tmp/out" 2>&1; [ $? -ne 0 ] && [ ! -s "$tmp/out" ] && pass "rejects path tricks in list" || fail "rejects path tricks in list"
printf 'pw 1' | "$helper" verify "../$user" >"$tmp/out" 2>&1; [ $? -ne 0 ] && [ ! -s "$tmp/out" ] && pass "rejects path tricks in verify" || fail "rejects path tricks in verify"
"$helper" verify "$user" "pw 1" </dev/null >"$tmp/out" 2>&1; [ $? -ne 0 ] && [ ! -s "$tmp/out" ] && pass "rejects password in argv" || fail "rejects password in argv"
FOO=bar HOME=/nonexistent "$helper" read users "$user" >"$tmp/out" 2>/dev/null &&
    grep -aq GeneratedUID "$tmp/out" && pass "ignores benign environment" || fail "ignores benign environment"
DYLD_PRINT_LIBRARIES=1 "$helper" read users "$user" >"$tmp/out" 2>/dev/null; rc=$?; [ $rc -ne 0 ] && [ ! -s "$tmp/out" ] && pass "rejects DYLD_PRINT_LIBRARIES" || fail "rejects DYLD_PRINT_LIBRARIES"
DYLD_LIBRARY_PATH=/tmp "$helper" read users "$user" >"$tmp/out" 2>/dev/null; rc=$?; [ $rc -ne 0 ] && [ ! -s "$tmp/out" ] && pass "rejects DYLD_LIBRARY_PATH" || fail "rejects DYLD_LIBRARY_PATH"
DYLD_INSERT_LIBRARIES=/tmp/nope.dylib "$helper" read users "$user" >"$tmp/out" 2>/dev/null; rc=$?; [ $rc -ne 0 ] && [ ! -s "$tmp/out" ] && pass "rejects DYLD_INSERT_LIBRARIES" || fail "rejects DYLD_INSERT_LIBRARIES"
(cd /tmp && "$helper" read users "$user" >"$tmp/out" 2>/dev/null) && grep -aq GeneratedUID "$tmp/out" && pass "ignores cwd" || fail "ignores cwd"
(exec 9</etc/passwd; DYLD_PRINT_LIBRARIES=1 dscl . -read /Users/$user UserShell 2>/dev/null) >"$tmp/out"
is "client gives helper a safe environment" "$(cat "$tmp/out")" "UserShell: /bin/sh"

cat >"$tmp/pw.py" <<'P'
import os, pty, sys
pid, fd = pty.fork()
if pid == 0:
    os.execv('/usr/bin/sudo', ['sudo', '-u', sys.argv[1], '/usr/bin/passwd'])
answers = [sys.argv[2].encode() + b'\n', sys.argv[3].encode() + b'\n', sys.argv[3].encode() + b'\n']
out = b''
i = 0
while True:
    try:
        data = os.read(fd, 1000)
    except OSError:
        break
    if not data:
        break
    out += data
    if i < len(answers) and b'assword:' in out:
        os.write(fd, answers[i]); i += 1; out = b''
_, status = os.waitpid(pid, 0)
print(os.WEXITSTATUS(status))
P
is "passwd prompts and succeeds" "$(python "$tmp/pw.py" "$user" "pw 1" "pw 2")" 0
is "passwd changed own password" "$(dscl . -authonly "$user" "pw 2" >/dev/null 2>&1; echo $?)" 0
is "passwd wrong old fails" "$(python "$tmp/pw.py" "$user" "bad" "pw 3")" 1
is "passwd leaves password on wrong old" "$(dscl . -authonly "$user" "pw 2" >/dev/null 2>&1; echo $?)" 0
mode=$(ls -l "$plist" 2>/dev/null | awk '{ print $1 " " $3 }')
is "plist stays root-only after passwd" "$mode" "-rw------- root"

[ "$fails" -eq 0 ] && echo "all passed" || { echo "$fails failed"; exit 1; }
