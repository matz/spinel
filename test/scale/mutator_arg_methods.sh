#!/bin/sh
# N classes of one body: an ivar a String, a method that appends to it what
# a call of the class's own method answers, and that method calling a
# second, and the second a third, none of them assigning the ivar.
# desugar_mutator_recv_rebind asks of each append whether a method its
# argument calls assigns the ivar, by name, to a depth of two calls; each
# name has N methods, and asked again at each call of a name the pass
# visited N^3 bodies per append, N^4 in all. Compiled to C at N=40 and
# N=80: the pass's counted work grows linearly in N.
N=${1:-10}
awk -v N="$N" 'BEGIN {
  for (i = 0; i < N; i++) {
    printf "class C%d\n", i
    print "  def initialize = @s = +\"\""
    print "  def s = @s"
    printf "  def add(x) = @s << one(x + %d)\n", i
    print "  def one(x) = two(x + 1)"
    print "  def two(x) = three(x + 1)"
    print "  def three(x) = x.to_s"
    print "end"
  }
  print "t = 0"
  for (i = 0; i < N; i++) printf "c = C%d.new; c.add(%d); t += c.s.size\n", i, i
  print "p t"
}'
