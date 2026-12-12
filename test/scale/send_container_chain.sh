#!/bin/sh
# n copies of a chain of container reads ending in a send of the last one:
# `b = a[0]; c = b[0]; d = c[0]; e = d[0]; o.send(e[0])` over one table.
# The search for a computed name met each container again by every write of
# the local that reads it, which took a time that grew as a power of n
# (13 s at 20 copies, 192 s at 30); each container is searched once now.
n=${1:-8}
printf 'class O; def foo = :ok; end\no = O.new\na = [[[[[:foo]]]]]\n'
i=1
while [ "$i" -le "$n" ]; do
  printf 'b = a[0]\nc = b[0]\nd = c[0]\ne = d[0]\np o.send(e[0])\n'
  i=$((i + 1))
done
