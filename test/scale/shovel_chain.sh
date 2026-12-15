#!/bin/sh
# shovel_chain.sh N: a Ruby program that is one String append chain of N
# links, `s << "x0" << "x1" << ...`, as a statement. Emission flattens the
# chain, but the analysis walks it link by link, and the nil-facts walk
# (nn_visit) took a stack frame per link: 3000 links overflowed the stack.
# CRuby runs it.
N=${1:-100}
awk -v N="$N" 'BEGIN {
  print "s = +\"\""
  line = "s"
  for (i = 0; i < N; i++) line = line " << \"x" i "\""
  print line
  print "puts s.size"
}'
