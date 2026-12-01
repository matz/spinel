#!/bin/sh
# A 2500-arm if / elsif ladder in a method compiles under an 8 MiB stack,
# the default on Linux and macOS: the nullable-int analysis (nn_visit)
# walks an elsif chain arm by arm in one C frame. Run from the Spinel root.
set -eu
SPINEL=${SPINEL:-bin/spinel}
mkdir -p build
tmp=$(mktemp -d build/nn-ladder-stack.XXXXXX)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

awk 'BEGIN {
  print "def pick(x)"; print "  if x == 0"; print "    0"
  for (i = 1; i < 2500; i++) { print "  elsif x == " i; print "    " i " * 2" }
  print "  else"; print "    -1"; print "  end"; print "end"
  print "p pick(1234), pick(9999)"
}' > "$tmp/ladder.rb"

if ! (ulimit -s 8192 && exec "$SPINEL" "$tmp/ladder.rb" -c -o "$tmp/out.c") > "$tmp/out.log" 2>&1; then
  tail -5 "$tmp/out.log"
  echo "nn-ladder-stack-test: FAIL (a 2500-arm elsif ladder did not compile with an 8192 KiB stack)"
  exit 1
fi
[ -s "$tmp/out.c" ] || { echo "nn-ladder-stack-test: FAIL (no C written)"; exit 1; }
echo "nn-ladder-stack-test: pass"
