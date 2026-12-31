#!/bin/sh
# Runs the tests, every file on its own and all at once. They get their own LOCALAPPDATA: otherwise they
# would overwrite the custom_menu.json of a running game, and the scripts would be gone from its menu.
# Only some: sh test.sh chase
# RUNNER = path to vise-mod-test.exe from the VISE Developer SDK
cd "$(dirname "$0")"
T="$(mktemp -d)"
[ $# -gt 0 ] || set -- $(cd tests && ls *.test.luau | sed "s/.test.luau//")
for n in "$@"; do
    f="tests/$n.test.luau"
    mkdir -p "$T/$n/mod/tests" "$T/$n/local"
    cp getaway_report.luau "$T/$n/mod/"; cp -r lib "$T/$n/mod/"; cp "$f" "$T/$n/mod/tests/"
    ( LOCALAPPDATA="$(cygpath -w "$T/$n/local")" "$RUNNER" "$(cygpath -w "$T/$n/mod")" --seconds 3500 $ARGS > "$T/$n/out" 2>&1; echo $? > "$T/$n/code" ) &
done
wait
bad=0
for d in "$T"/*/; do
    grep -vE '^PASS|^$' "$d/out"
    [ "$(cat "$d/code")" = 0 ] || bad=1
done
rm -r "$T"
exit $bad
