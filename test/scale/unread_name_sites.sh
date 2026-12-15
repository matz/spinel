#!/bin/sh
# N classes, each with a method `score` (half of them on a parent class
# with a subclass), each called once as a statement, and N reading calls
# of one other class's `score` on a typed receiver.
# an_unread_returns asks cplan_value_may_reach of each reading call and
# each `score`: mi's class family must be its parent chain and its
# subclass tree, not a scan of every class per call and method.
n=${1:-200}
i=0
while [ "$i" -lt "$n" ]; do
  if [ $((i % 2)) -eq 0 ]; then
    echo "class K$i; def initialize(v) = (@v = v); def score(x) = @v + x + $i; end"
  else
    echo "class P$i; def initialize(v) = (@v = v); def score(x) = @v + x + $i; end; class K$i < P$i; end"
  fi
  i=$((i + 1))
done
echo "class Worker; def initialize(v) = (@v = v); def score(x) = (@v * x); end"
echo "w = Worker.new(ARGV.size + 2)"
i=0
while [ "$i" -lt "$n" ]; do echo "K$i.new($i).score(1)"; i=$((i + 1)); done
echo "t = 0"
i=0
while [ "$i" -lt "$n" ]; do echo "t += w.score($i)"; i=$((i + 1)); done
echo "p t"
