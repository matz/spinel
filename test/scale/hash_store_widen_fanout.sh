#!/bin/sh
# A store through a block parameter widens the Hashes its calls hand it, and
# the walk to them follows a local to each of its writes. Three locals, each
# written N times from the one below, and a Hash store at the top: the walk
# met each local's writes by every path to them, N cubed visits (more than
# a minute and a half of analysis at N=640), until each value was walked
# once per store (widen_boxed_store_hash_sources). Compiled with -c under a
# CPU-time limit.
n=${1:-640}
echo 'def pick(i) = [{a: 1}, [1, 2]][i]'
echo 'a0 = pick(ARGV.size)'
for l in 1 2 3; do
  echo "a$l = nil"
  i=1
  while [ "$i" -le "$n" ]; do
    echo "a$l = a$((l - 1)) if ARGV.size < $i"
    i=$((i + 1))
  done
done
echo 'set = proc { |t| t[:k] = 5 }'
echo 'set.call(a3) if a3.is_a?(Hash)'
echo 'p a0'
