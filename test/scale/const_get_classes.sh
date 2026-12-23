#!/bin/sh
# N classes and N methods, each calling const_get and const_defined? with a
# computed name on a class of its own, or with a second argument all on the
# first class. The classes hold no constant, so each call reaches the same
# top-level ones. An arm per constant was made at each class's call, where
# the calls on one class share one set (cg_plain).
N=${1:-10}
awk -v N="$N" -v one="${2:+1}" 'BEGIN {
  for (i = 0; i < N; i++) printf "class Box%d\nend\n", i
  for (i = 0; i < N; i++) {
    k = one ? 0 : i
    printf "def get%d(n) = Box%d.const_get(n.reverse)\n", i, k
    printf "def has%d(n) = Box%d.const_defined?(n.reverse)\n", i, k
    printf "p get%d(\"0xoB\"), has%d(\"0xoB\")\n", i, i
  }
}'
