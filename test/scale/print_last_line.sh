#!/bin/sh
# A program defining its own `print` beside a 0-arg `print` call, a short
# fixpoint chain, and N unrelated calls. Calling program_may_define_print(nt)
# with a full-AST scan on every fixpoint round grows with all unrelated nodes;
# indexing definer calls and caching by AST stamp keeps it O(1) across rounds.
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
  print "def print(*a); a.size; end"
  print "p [print, f8(1), work]"
}'
