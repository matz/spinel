#!/bin/sh
# Computed sends nested in each other's arguments: one method whose value is
# K sends deep, over a class of 20 methods. A send takes an arm per name it
# may be, and the arms share its argument: walked once per arm, the
# innermost send was met 20^K times.
K=${1:-3}
awk -v K="$K" 'BEGIN {
  print "class Box"
  for (i = 0; i < 20; i++) printf "  def m%d(x) = x + %d\n", i, i
  print "end"
  e = "1"
  for (i = 0; i < K; i++) e = "o.public_send(n, " e ")"
  printf "def deep(o, n) = %s\n", e
  print "names = (0...20).map { |i| \"m#{i}\" }"
  print "p deep(Box.new, names[3])"
}'
