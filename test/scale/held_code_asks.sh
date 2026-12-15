#!/bin/sh
# N class methods, each calling `size` (a name an attr_reader makes, which
# a builtin may answer by running a block the program stored) and holding
# a block, and a class-body call of a method that calls them all: the load
# record asks what each body may define while the call is asked. The
# answer for `size` is what the program's stored and held code may do, a
# walk of every block (lr_held_code_defines, lr_stored_code_defines); a
# to_s that writes makes what the runtime may call back an answer too
# (lr_callbacks_define). Either asked again for each body grows as N^2.
N=${1:-10}
awk -v N="$N" 'BEGIN {
  print  "class Stat"
  print  "  attr_reader :size"
  print  "  def initialize(n) = @size = n"
  print  "  def to_s = (@s ||= @size.to_s)"
  print  "end"
  print  "class Work"
  for (i = 0; i < N; i++) printf "  def self.w%d(x) = [x].map { |v| v.size + %d }.first\n", i, i
  print  "end"
  print  "class Todo"
  print  "  def self.setup"
  print  "    s = Stat.new(1)"
  for (i = 0; i < N; i++) printf "    Work.w%d(s)\n", i
  print  "  end"
  print  "  setup"
  print  "end"
  print  "p Work.w1(Stat.new(2)), Stat.new(3).to_s"
}'
