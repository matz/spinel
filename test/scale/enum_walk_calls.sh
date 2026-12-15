#!/bin/sh
# One breaking Enumerator#map call (splicing __enumw_map) beside a short
# fixpoint chain and N unrelated calls. Scanning every CallNode in
# desugar_enum_walk_calls on every fixpoint round grows linearly with all
# unrelated calls in the program; indexing by LR_ENUM_WALK names and caching
# candidates by AST stamp keeps it O(matching calls).
N=${1:-200}
awk -v N="$N" 'BEGIN {
  print "def f0(x); x; end"
  for (i = 1; i <= 8; i++) printf "def f%d(x); f%d(x); end\n", i, i - 1
  print "def run_enum"
  print "  e = [1, 2, 3].each"
  print "  e.map { |x| break x if x == 2; x }"
  print "end"
  print "def pad(a); a + 1; end"
  print "def work"
  print "  s = 0"
  for (i = 0; i < N; i++) {
    printf "  s += pad(%d)\n", i
  }
  print "  s"
  print "end"
  print "p [run_enum, f8(1), work]"
}'
