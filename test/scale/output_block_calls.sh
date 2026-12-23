#!/bin/sh
# N methods that each print with a block. Inference asks of each such call,
# at each round, whether the program takes the name away; a walk of the
# program's calls per ask grew as the square of the methods.
N=${1:-200}
awk -v N="$N" 'BEGIN {
  for (i = 0; i < N; i++) printf "def m%d(s) = p(s) { 1 }\np m%d(%d)\n", i, i, i
}'
