#!/bin/sh
# Table loops over a constant: N classes, each with its own LIST and a
# class_eval per entry. A question asked of the constant by a walk of the
# program for each loop grows as N^2 or N^3.
N=${1:-10}
awk -v N="$N" 'BEGIN {
  for (i = 0; i < N; i++) {
    printf "class C%d\n", i
    print  "  LIST = [:a, :b].freeze"
    print  "  LIST.each { |n| class_eval \"def #{n} = 1\" }"
    print  "end"
    printf "p C%d.new.a\n", i
  }
}'
