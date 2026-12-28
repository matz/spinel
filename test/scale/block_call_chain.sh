#!/bin/sh
# A class with an each and a map of its own, and a chain of N calls with a
# block of those names on an Array. Whether a call's block becomes a proc
# for an override further down (a_call_lifts_block) needs the type of its
# receiver, the chain below it: inferred afresh at each link, every link
# walked the ones under it again.
n=${1:-10}
printf 'class Bag\n  def initialize(a)\n    @a = a\n  end\n'
printf '  def each(&b)\n    @a.each(&b)\n    self\n  end\n'
printf '  def map(&b) = Bag.new(@a.map(&b))\nend\n'
printf 'class Sack < Bag\n  def map(&b) = super\nend\n'
printf 'def run(list)\n  list'
i=0
while [ "$i" -lt "$n" ]; do
  printf '.map { |x| x + %d }.each { |x| x }' "$i"
  i=$((i + 1))
done
printf '\nend\np run([1, 2])\nSack.new([3]).map { |x| x + 1 }.each { |x| p x }\n'
