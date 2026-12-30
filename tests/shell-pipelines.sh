#!/bin/sh
# Run in the guest, best with the host's CPUs busy: every pipeline of many shells started at once works.
# Usage: shell-pipelines.sh [seconds]
d=$(mktemp -d) || exit 1
end=$(($(date +%s) + ${1:-40}))
for lane in 1 2 3 4 5 6; do
	(while [ "$(date +%s)" -lt "$end" ]; do
		sh -c 'dd if=/dev/zero bs=1024 count=64 2>/dev/null | tr "\\0" a | fold -w 80 | cat >/dev/null' 2>>"$d/err" && echo >>"$d/runs"
	done) &
done
wait
bad=$(grep -c . "$d/err")
echo "$(grep -c '' "$d/runs") pipelines, $bad error lines"
sort "$d/err" | uniq -c | head -3
rm -r "$d"
[ "$bad" -eq 0 ] && echo PASS
