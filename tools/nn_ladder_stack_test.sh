#!/bin/sh
# A 2500-arm if / elsif ladder in a method compiles under an 8 MiB stack,
# the default on Linux and macOS: the nullable-int analysis (nn_visit)
# walks an elsif chain arm by arm in one C frame. Run from the Spinel root.
set -eu
. "$(dirname "$0")/lib_test.sh"
SPINEL=${SPINEL:-bin/spinel}
sp_mktemp_dir tmp nn-ladder-stack build

awk 'BEGIN {
  print "def pick(x)"; print "  if x == 0"; print "    0"
  for (i = 1; i < 2500; i++) { print "  elsif x == " i; print "    " i " * 2" }
  print "  else"; print "    -1"; print "  end"; print "end"
  print "p pick(1234), pick(9999)"
}' > "$tmp/ladder.rb"

sp_stack_compile nn-ladder-stack-test 8192 "$tmp/ladder.rb" "$tmp/out.c" "$tmp/out.log" \
  "a 2500-arm elsif ladder did not compile with an 8192 KiB stack"
echo "nn-ladder-stack-test: pass"
