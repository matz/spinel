#!/bin/sh
# n distinct chains of container reads (`b0 = a[0]; c0 = b0[0]; d = c0[0]; e = d[0]`, then the same with b1, c1...),
# then n copies of the chain `b = a[0]; c = b[0]; d = c[0]; e = d[0]` ending in a send of `e[0]`. Each send
# searched all 2n containers, and each search walked every write, so the compile took a time that grew as the
# cube of n (26 s at 100, 136 s at 150); the writes of a local come off the index by name, and the containers one
# query has searched are a hash set.
n=${1:-8}
printf 'class O; def foo = :ok; end\no = O.new\na = [[[[[:foo]]]]]\n'
i=0
while [ "$i" -lt "$n" ]; do
  printf 'b%d = a[0]\nc%d = b%d[0]\nd = c%d[0]\ne = d[0]\n' "$i" "$i" "$i" "$i"
  i=$((i + 1))
done
i=0
while [ "$i" -lt "$n" ]; do
  printf 'b = a[0]\nc = b[0]\nd = c[0]\ne = d[0]\np(o.send(e[0])) if ARGV.size > 99\n'
  i=$((i + 1))
done
