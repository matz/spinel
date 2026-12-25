#!/bin/sh
# A method of one name in N classes asks block_given? and is reached by
# super. A walk of the name's calls, or of the supers, for each of them
# grows as N^2.
N=${1:-10}
awk -v N="$N" 'BEGIN {
  for (i = 0; i < N; i++) {
    printf "class B%d\n", i
    print  "  def me = block_given? ? yield : 2"
    print  "end"
    printf "class I%d < B%d\n", i, i
    print  "  def me = super"
    print  "end"
    printf "p I%d.new.me\n", i
  }
}'
