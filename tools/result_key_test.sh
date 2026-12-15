#!/bin/sh
# result_key_test.sh RESULT_KEY JOBS PROGRAM... -- tools/result_key.c's key
# against tools/result_cache.sh's, which defines it: the same key for a
# program that is cached, and no key for one that is not.
set -u
# gate-full runs every leg with GATE_CACHE=0, where result_key answers no key
# for any program; the comparison is of the keys themselves, so it runs with
# the cache on whatever the caller set.
unset GATE_CACHE
rk=$1; jobs=$2; shift 2
fp=0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef
if [ "${RESULT_KEY_TEST_ONE:-}" = 1 ]; then
  for f in "$@"; do
    set -- "$f" tools/result_cache.sh "$fp|cc -O1|-lm" "$f.expected" "$f.err.expected" "$f.args" "$f.stdin"
    want=$(tools/result_cache.sh key "$@"); wrc=$?
    got=$("$rk" key "$@"); grc=$?
    [ "$want" = "$got" ] && [ $wrc = $grc ] || echo "result-key-test: $f: result_cache.sh [$want] exit $wrc, result_key [$got] exit $grc"
    shift 7
  done
  exit 0
fi
tmp=$(mktemp -d "${TMPDIR:-/tmp}/spinel-result-key.XXXXXX") || exit 1
out="$tmp/out"; one="$tmp/one.rb"; two="$tmp/two.rb"
trap 'rm -f "$out" "$one" "$two"; rmdir "$tmp"' EXIT
printf '%s\n' "$@" | RESULT_KEY_TEST_ONE=1 xargs -P "$jobs" -n 50 sh "$0" "$rk" "$jobs" > "$out" 2>&1
# The rules on their own: an opt-out word, a comment, a name that only starts
# like one, and a file reached through a require.
printf 'puts Time.now\n' > "$two"
n=0
while IFS='|' read -r want body; do
  n=$((n + 1)); printf "$body\n" > "$one"
  a=$(tools/result_cache.sh key "$one" "$one" "$fp|x"); b=$("$rk" key "$one" "$one" "$fp|x")
  if [ -n "$b" ]; then got=key; else got=none; fi
  [ "$got" = "$want" ] || echo "result-key-test: case $n ($body): want $want, got $got" >> "$out"
  [ "$a" = "$b" ] || echo "result-key-test: case $n ($body): the two keys differ" >> "$out"
done <<'CASES'
key|puts 1
none|puts Time.now
key|# Time.now
key|puts Timer.new
none|x = rand(3)
key|x = operand(3)
none|puts `ls`
none|open("f")
key|Marshal.load(s)
key|reopen (x)
none|# spinel: no-cache
none|puts $$
none|s.read_nonblock(1)
none|require_relative "two"
key|require_relative "none"
none|a = "a\0b"; DATA.read
CASES
if [ -s "$out" ]; then head -20 "$out"; echo "result-key-test: FAIL"; exit 1; fi
echo "result-key-test: pass ($# programs)"
