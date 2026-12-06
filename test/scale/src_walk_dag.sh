#!/bin/sh
# A chain of n methods each dispatching 10 ways to the one below, ending in an
# integer Array literal widened by pushing a String. Without per-walk
# deduplication on SrcWalk, each level multiplies the walk by 10.
n=${1:-5}
printf 'def m0(x) = [1, 2]\n'
i=1
while [ "$i" -le "$n" ]; do
  j=$((i - 1))
  printf 'def m%d(x); case x when 0 then m%d(x) when 1 then m%d(x) when 2 then m%d(x) when 3 then m%d(x) when 4 then m%d(x) when 5 then m%d(x) when 6 then m%d(x) when 7 then m%d(x) when 8 then m%d(x) else m%d(x) end; end\n' "$i" "$j" "$j" "$j" "$j" "$j" "$j" "$j" "$j" "$j" "$j"
  i=$((i + 1))
done
printf 'm%d(ARGV.size) << "s"\np m0(0)\n' "$n"
