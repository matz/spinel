#!/bin/sh
# StandardError reopened with a method, N subclasses that each make it
# private, and N respond_to? of its name on a rescued value. Each asks which
# classes hide the method, and whether each body that touches the name runs
# ahead of the query: kept per name (cplan_exc_respond), the classes are
# asked once a name; asked at each call, over the class bodies again, it
# grows as N^3.
N=${1:-10}
awk -v N="$N" 'BEGIN {
  print "class StandardError\n  def tag = 1\nend"
  for (i = 0; i < N; i++) printf "class E%d < StandardError\n  private def tag = %d\nend\n", i, i
  print "def f\n  raise E1\nrescue => e"
  for (i = 0; i < N; i++) print "  p e.respond_to?(:tag)"
  print "end\nf"
}'
