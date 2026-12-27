#!/bin/sh
# N calls that each hand a local proc on as `&blk`. Whether a closure writes
# the local, and whether it may be nil, was asked after the call ahead of it
# had been rewritten, so each ask indexed the whole program again and the
# pass grew as N^2. Compiled to C at N=200 and N=400, its counted work grows
# as N.
N=${1:-20}
awk -v N="$N" 'BEGIN {
  print "blk = proc { }"
  print "x = [1, 2]"
  for (i = 0; i < N; i++) print "x.each_slice(2, &blk) if ARGV.size > 0"
}'
