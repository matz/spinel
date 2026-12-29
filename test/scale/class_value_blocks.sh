#!/bin/sh
# Calls of a class's own `map` nested in each other's blocks, K deep, on values
# that may be the class or an Array. Such a call is written for each of the
# two, its block with it: with the calls in the block written so too, the
# innermost one was there 2^K times.
K=${1:-4}
awk -v K="$K" 'BEGIN {
  print "class Own\n  def self.map = [yield(1), yield(2)]\nend"
  p = "t0"; b = "x0"; e = ""
  for (i = 1; i < K; i++) { p = p ", t" i; b = b " + x" i }
  s = "[" b "]"
  for (i = K - 1; i >= 0; i--) s = "t" i ".map { |x" i "| " s " }"
  printf "def deep(%s) = %s\n", p, s
  own = "Own"; ary = "[3]"
  for (i = 1; i < K; i++) { own = own ", Own"; ary = ary ", [3]" }
  printf "p deep(%s).flatten.size, deep(%s).flatten.size\n", own, ary
}'
