#!/bin/sh
# A bare gets beside stringio in f0, and f1 to fN that each call the one below
# from two places: whether a StringIO may be the self of the gets is asked of
# the callers of each def, up to the main program (bare_def_on_main).
n=${1:-8}
awk -v n="$n" 'BEGIN {
  print "require \"stringio\""
  print "def f0\n  gets\nend"
  for (i = 1; i <= n; i++) printf "def f%d\n  f%d\n  f%d\nend\n", i, i - 1, i - 1
  printf "p f%d if ARGV.size == 99\n", n
  print "p StringIO.new(\"a\\n\").gets"
}'
