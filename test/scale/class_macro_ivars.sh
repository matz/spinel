#!/bin/sh
# Class-body macro calls between instance variables: one class of K pairs of
# `@vI = I` and a macro call, compiled. Each call starts with a copy of the
# class's state (ct_class_state), K names at most; a search of the copy for
# each name put in it makes K^3 name compares.
K=${1:-10}
awk -v K="$K" 'BEGIN {
  print  "class Base"
  print  "  def self.tagged(n, v) = class_eval(\"def self.#{n} = #{v}\")"
  print  "end"
  print  "class C < Base"
  for (i = 0; i < K; i++) { printf "  @v%d = %d\n", i, i; printf "  tagged :a%d, %d\n", i, i }
  print  "end"
  printf "p C.a0, C.a%d\n", K - 1
}'
