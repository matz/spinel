#!/bin/sh
# N classes under two modules, each read four times through a path from the
# top (`::Top::Mid::Kn`). Asking, for each path, whether its root holds a run-
# time value counted every class's name for each name of the path first, the
# constant roots among them: N^2.
N=${1:-10}
awk -v N="$N" 'BEGIN {
  print "module Top\n  module Mid\n  end\nend"
  for (i = 0; i < N; i++) printf "class Top::Mid::K%d\n  def v = %d\nend\n", i, i
  print "s = 0"
  for (i = 0; i < N; i++) printf "s += ::Top::Mid::K%d.new.v\ns -= ::Top::Mid::K%d.new.v\ns += ::Top::Mid::K%d.new.v\ns -= ::Top::Mid::K%d.new.v\n", i, i, i, i
  print "p s"
}'
