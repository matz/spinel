#!/bin/sh
# A 2500-arm if / elsif ladder, in a method and at the top level, compiles
# under a 6 MiB stack: qc_resolve_walk, qc_collect_writes,
# qc_collect_class_writes, cr_collect_calls and cdef_walk walk the tree
# with their own stack on the heap. With a C frame per level, the ladder
# needed 7312 KiB on Linux aarch64. The compile needs about 4.2 MiB on
# Linux aarch64 and 2.3 MiB on macOS arm64, set by walk_scope_in, which
# recurses per level. Run from the Spinel root.
set -eu
. "$(dirname "$0")/lib_test.sh"
SPINEL=${SPINEL:-bin/spinel}
sp_mktemp_dir tmp tree-walk-stack build

awk 'BEGIN {
  print "def pick(x)"; print "  if x == 0"; print "    0"
  for (i = 1; i < 2500; i++) { print "  elsif x == " i; print "    " i " * 2" }
  print "  else"; print "    -1"; print "  end"; print "end"
  print "p pick(1234), pick(9999)"
}' > "$tmp/method.rb"
awk 'BEGIN {
  print "x = ARGV.size + 1234"; print "if x == 0"; print "  p 0"
  for (i = 1; i < 2500; i++) { print "elsif x == " i; print "  p " i " * 2" }
  print "else"; print "  p(-1)"; print "end"
}' > "$tmp/top.rb"

for f in method top; do
  sp_stack_compile tree-walk-stack-test 6144 "$tmp/$f.rb" "$tmp/$f.c" "$tmp/$f.log" \
    "a 2500-arm elsif ladder ($f.rb) did not compile with a 6144 KiB stack" "no C written for $f.rb"
done
echo "tree-walk-stack-test: pass"
