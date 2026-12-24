#!/bin/sh
# A class that includes N modules of the top level and holds a class that names
# its superclass by a name that a module mixed in elsewhere nests too, beside a
# class with both missing-method hooks: the superclass is looked up through
# the N includes, and each include's module through those ahead of it.
N=${1:-4}
awk -v N="$N" 'BEGIN {
  for (i = 0; i < N; i++) printf "module T%d; end\n", i
  print "module Other; class Array; end; end\nclass Taker; include Other; end"
  print "class Host"
  for (i = 0; i < N; i++) printf "  include T%d\n", i
  print "  class Kid < Array; end\nend"
  print "class Hook"
  print "  def method_missing(n, *a) = n == :to_ary ? [1, 2] : super"
  print "  def respond_to_missing?(n, p = false) = n == :to_ary"
  print "end"
  print "a, b = Hook.new\np a, b"
}'
