#!/bin/sh
# Definers named by a parameter: N classes, each with a class method of its
# own that hands its parameter to define_method. A walk of the program for
# each such name grows as N^2.
N=${1:-10}
awk -v N="$N" 'BEGIN {
  for (i = 0; i < N; i++) {
    printf "class C%d\n", i
    printf "  def self.make%d(n)\n", i
    print  "    define_method(n) { 1 }"
    print  "  end"
    printf "  make%d(:x_a)\n", i
    print  "end"
    printf "p C%d.new.x_a\n", i
  }
}'
