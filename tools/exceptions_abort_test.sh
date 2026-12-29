#!/bin/sh
# Host --exceptions=abort test suite (`make exceptions-abort-test`).

set -u

SPINEL="${SPINEL:-bin/spinel}"
TMPBASE="${TMPDIR:-/tmp}"
TMPBASE="${TMPBASE%/}"
tmp=$(mktemp -d "${TMPBASE}/spinel-exc-abort.XXXXXX") || exit 1
trap 'rm -rf "$tmp"' EXIT
trap 'rm -rf "$tmp"; trap - EXIT; exit 130' INT
trap 'rm -rf "$tmp"; trap - EXIT; exit 143' TERM

ok=1
t=test/exceptions_abort/raise_reports.rb

if ! "$SPINEL" --exceptions=abort "$t" -o "$tmp/a" >/dev/null 2>"$tmp/build"; then
  echo "exceptions-abort-test: FAIL (build)"
  head -n 3 "$tmp/build"
  ok=0
else
  "$tmp/a" >"$tmp/out" 2>"$tmp/err" </dev/null
  rc=$?
  { [ "$rc" -ne 0 ] && grep -qx 'before' "$tmp/out" && ! grep -q 'at_exit ran' "$tmp/out" && grep -qx 'ArgumentError: bad value 7' "$tmp/err"; } || {
    echo "exceptions-abort-test: FAIL (the raise did not print Class: message and trap, rc=$rc)"
    cat "$tmp/out" "$tmp/err" | head -n 4
    ok=0
  }
fi

if ! "$SPINEL" --exceptions=abort -g "$t" -o "$tmp/g" >/dev/null 2>"$tmp/build"; then
  echo "exceptions-abort-test: FAIL (build -g)"
  head -n 3 "$tmp/build"
  ok=0
else
  "$tmp/g" >"$tmp/out" 2>"$tmp/err" </dev/null
  rc=$?
  { [ "$rc" -ne 0 ] && grep -q 'at_exit ran' "$tmp/out" && grep -q 'bad value 7 (ArgumentError)' "$tmp/err"; } || {
    echo "exceptions-abort-test: FAIL (-g: no full report or no at_exit, rc=$rc)"
    cat "$tmp/out" "$tmp/err" | head -n 4
    ok=0
  }
fi

printf 'begin\n  raise "x"\nrescue\nend\n' > "$tmp/r.rb"
if "$SPINEL" --exceptions=abort "$tmp/r.rb" -o "$tmp/r" >/dev/null 2>"$tmp/build" || ! grep -q 'exceptions=abort' "$tmp/build"; then
  echo "exceptions-abort-test: FAIL (rescue was not refused naming the flag)"
  ok=0
fi

if [ "$ok" -eq 1 ]; then echo "exceptions-abort-test: pass"; else exit 1; fi
