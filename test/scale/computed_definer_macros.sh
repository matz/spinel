#!/bin/sh
# N class-body macros, each a define_method of a name made of its argument
# (a computed name) whose block calls nothing, each called once. The scope
# walk makes each such define_method in a method body a NameError in place,
# and the next define_method it meets asks where the program defines a
# method of that name (an_user_method_kinds): a table built by a scan of
# the program, kept while the node table holds. Built again after each such
# edit, it grows as N^2.
N=${1:-10}
awk -v N="$N" 'BEGIN {
  print  "class Item"
  for (i = 0; i < N; i++) printf "  def self.mk%d(n) = define_method(\"d#{n}\") { %d }\n", i, i
  for (i = 0; i < N; i++) printf "  mk%d %d\n", i, i
  print  "end"
  print  "p Item.new.d1, Item.new.d2"
}'
