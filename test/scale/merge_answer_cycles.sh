#!/bin/sh
# N classes whose merge answers the merge of what it holds, or an Array
# literal, and a String pushed into the Array the outermost merge answers.
# The receiver of each inner merge is untyped while the sources are walked,
# so every merge of the program is a source of every merge call: a cycle
# through all N. A walk that kept no record for a visit that came back to
# one still running (widen_boxed_array_sources) walked the cycle again on
# each path into it, which grew as N^5 (9 s at N=26); compiled to C at N=20
# and N=40, the counted work is 2.82x.
N=${1:-20}
awk -v N="$N" 'BEGIN {
  for (i = 0; i < N; i++) {
    printf "class M%d\n", i
    print "  def initialize(o) = @o = o"
    printf "  def merge(d) = d > 0 ? @o.merge(d - 1) : [%d]\n", i
    print "end"
  }
  print "o = nil"
  for (i = 0; i < N; i++) printf "o = M%d.new(o)\n", i
  printf "x = o.merge(%d)\n", N - 1
  print "x << \"s\""
  print "p x"
}'
