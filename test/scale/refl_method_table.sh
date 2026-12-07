#!/bin/sh
# N classes, each with a few methods of its own and a method_missing that
# falls back to super, which makes the run-time method_defined? table
# (refl_md_dynamic_used). The table's rows asked every class for every
# name of every class, and the call plan's memo kept each answer, so the
# work and the memory of emit_refl_method_defined grew as N^2 (#14182).
N=${1:-10}
awk -v N="$N" 'BEGIN {
  for (i = 0; i < N; i++) {
    sup = (i > 0 && i % 2 == 1) ? sprintf(" < Box%d", i - 1) : ""
    printf "class Box%d%s\n", i, sup
    printf "  attr_reader :items%d\n", i
    printf "  def add%d(x) = x + %d\n", i, i
    printf "  def total%d = %d\n", i, i
    printf "  def method_missing(m, *a) = m.to_s.start_with?(\"dyn\") ? %d : super\n", i
    printf "end\n"
  }
  for (i = 0; i < N; i++) printf "p Box%d.new.dyn_%d\n", i, i
}'
