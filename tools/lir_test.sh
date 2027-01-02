#!/bin/sh
# The programs of test/lir, compiled with --lir: each prints what CRuby does
# (its .rb.expected) in both overflow modes and under GC stress, and the exact
# methods its .steps names -- no others -- go through typed LIR steps, each
# carrying a bisect decision key (src/decide.c) that an empty allow-list denies.
# UPDATE=1 refreshes the .steps files.
cd "$(dirname "$0")/.." || exit 1
unset SPINEL_DECISIONS SPINEL_DECISIONS_LOG
tmp=$(mktemp -d "${TMPDIR:-/tmp}/spinel-lir.XXXXXX") || exit 1
trap 'rm -rf "$tmp"' EXIT
bad=0 n=0
fail() { echo "lir-test: FAIL $1"; bad=1; }
for rb in test/lir/*.rb; do
  base=${rb%.rb} n=$((n + 1))
  bin/spinel --dump-lir -c "$rb" -o "$tmp/p.c" > "$tmp/dump" 2>&1 || { fail "$rb: no C"; continue; }
  sed -nE 's/^([^ ]+): [a-zA-Z_].*$/\1/p' "$tmp/dump" > "$tmp/all"
  grep -E '^[^ ]+: [a-zA-Z_]' "$tmp/dump" | grep -v ': refused: ' | sed -E 's/^([^ ]+): .*$/\1/' | LC_ALL=C sort > "$tmp/steps"
  [ -n "$UPDATE" ] && cp "$tmp/steps" "$base.steps"
  diff -u "$base.steps" "$tmp/steps" || fail "$rb: other methods go through steps"

  bin/spinel --lir --decisions-log="$tmp/log.keys" -c "$rb" -o "$tmp/p.c" > "$tmp/log" 2>&1 || fail "$rb: no C with a log"
  sed -nE 's/^typed-steps@#?(.*)$/\1/p' "$tmp/log.keys" | LC_ALL=C sort | diff -u "$base.steps" - || fail "$rb: the log names other methods"

  : > "$tmp/none"
  if bin/spinel --dump-lir --decisions="$tmp/none" "$rb" -o "$tmp/p" > "$tmp/dump" 2>&1 && "$tmp/p" > "$tmp/out" 2>&1; then
    diff -u "$rb.expected" "$tmp/out" || fail "$rb, every decision denied"
  else
    fail "$rb, every decision denied (build or exit status)"
  fi
  [ "$(grep -c ': refused: ' "$tmp/dump")" = "$(wc -l < "$tmp/all" | tr -d ' ')" ] || fail "$rb: a denied method went through steps"

  for mode in raise wrap; do
    bin/spinel --lir --int-overflow=$mode "$rb" -o "$tmp/p" > "$tmp/log" 2>&1 || { cat "$tmp/log"; fail "$rb $mode: does not build"; continue; }
    if "$tmp/p" > "$tmp/out" 2>&1; then
      diff -u "$rb.expected" "$tmp/out" || fail "$rb $mode"
    else
      fail "$rb $mode: non-zero exit"
    fi
    if SPINEL_GC_STRESS=2 "$tmp/p" > "$tmp/out" 2>&1; then
      diff -u "$rb.expected" "$tmp/out" || fail "$rb $mode, collecting often"
    else
      fail "$rb $mode, collecting often: non-zero exit"
    fi
  done
done
[ $bad = 0 ] && echo "lir-test: pass ($n programs)"
exit $bad
