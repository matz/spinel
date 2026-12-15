#!/bin/sh
# One slice_before(proc) call beside a short fixpoint chain and N unrelated
# calls. Scanning all CallNodes in desugar_slice_callable_pattern on every
# fixpoint round grows with all unrelated calls; indexing via
# an_calls_named_first("slice_before" / "slice_after") keeps it O(1).
N=${1:-200}
awk -v N="$N" 'BEGIN {
  print "def f0(x); x; end"
  for (i = 1; i <= 8; i++) printf "def f%d(x); f%d(x); end\n", i, i - 1
  print "def pad(a); a + 1; end"
  print "def work"
  print "  s = 0"
  for (i = 0; i < N; i++) {
    printf "  s += pad(%d)\n", i
  }
  print "  s"
  print "end"
  print "pr = ->(x) { x > 2 }"
  print "p [[1, 2, 3, 4].slice_before(pr).to_a, f8(1), work]"
}'
