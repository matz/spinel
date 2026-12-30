#!/bin/sh
# As class_value_blocks.sh, with a splat in each call: its helper takes a rest.
K=${1:-4}
awk -v K="$K" 'BEGIN {
  print "class Own\n  def self.each_slice(*a) = yield(a)\nend"
  s = "r << x0.size"
  for (i = K - 1; i >= 0; i--) s = "t.each_slice(*n) { |x" i "| " s " }"
  printf "def deep(t, n, r) = (%s; r.size)\n", s
  print "p deep(Own, [2], []), deep([1, 2, 3], [2], [])"
}'
