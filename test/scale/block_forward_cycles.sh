#!/bin/sh
# N classes whose each hands its block on to the each of what a method of
# theirs answers (`def each(&blk) = to_a.each(&blk)`, as a record relation
# does), and a `[]=` of a program class as the last statement of a block of
# one of them. Whether the iterator throws the block's values away
# (cplan_block_value_ignored) is asked before the receivers have types, so
# every each forwards to every each of the program (cplan_bvi_named): a cycle
# through all N. A walk that searched a method that rested on a cycle again
# on each path into it grew as N!; compiled to C at N=20 and N=40, the
# counted work grows as N^2.
N=${1:-20}
awk -v N="$N" 'BEGIN {
  for (i = 0; i < N; i++) {
    printf "class Rel%d\n", i
    print "  def initialize(a) = @a = a"
    printf "  def to_a = @a.map { |x| x + %d }\n", i
    print "  def each(&blk) = to_a.each(&blk)"
    print "end"
  }
  print "class Box"
  print "  def initialize = @h = {}"
  print "  def []=(k, v)"
  print "    @h[k] = v"
  print "  end"
  print "  def [](k) = @h[k]"
  print "end"
  print "b = Box.new"
  print "[Rel0.new([3])].each { |r| r.each { |x| b[x] = x } }"
  print "p b[3]"
}'
