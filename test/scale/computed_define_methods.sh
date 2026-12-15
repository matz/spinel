#!/bin/sh
# N class-body macros, each a define_method of a name made of its argument
# (a computed name) with a block of its own, N class methods that each call
# a method so made, and a class-body call of a method that calls them all:
# the load record asks what each body may define while the call is asked,
# and a call of a name a define_method of a computed name may make is what
# those blocks may do, a walk of all N (lr_anon_defines). Asked again for
# each call of each body, it grows as N^2.
N=${1:-10}
awk -v N="$N" 'BEGIN {
  print  "class Item"
  for (i = 0; i < N; i++) printf "  def self.mk%d(n) = define_method(\"d#{n}\") { |x| x + %d }\n", i, i
  for (i = 0; i < N; i++) printf "  mk%d %d\n", i, i
  print  "end"
  print  "class Work"
  for (i = 0; i < N; i++) printf "  def self.w%d(it) = it.d%d(%d)\n", i, i, i
  print  "end"
  print  "class Todo"
  print  "  def self.setup"
  print  "    it = Item.new"
  for (i = 0; i < N; i++) printf "    Work.w%d(it)\n", i
  print  "  end"
  print  "  setup"
  print  "end"
  print  "p Work.w1(Item.new), Item.new.d2(5)"
}'
