#!/bin/sh
# A method whose case expression has n nil arms and one global Array arm,
# assigned into a local n times before widening an element. Alias analysis
# asks method_value_leaves_or_nil at every call site; re-walking the n-arm
# body each time is quadratic in n, while caching per-scope return leaves
# keeps compile work linear.
n=${1:-200}
printf '$g = [1, 2]\ndef pick(x)\n  case x\n'
i=0
while [ "$i" -lt "$n" ]; do
  printf '  when %d then nil\n' "$((i + 1000))"
  i=$((i + 1))
done
printf '  else $g\n  end\nend\nx = ARGV.size\na = $g\n'
i=0
while [ "$i" -lt "$n" ]; do
  printf 'a = pick(x)\n'
  i=$((i + 1))
done
printf 'a[0] = 1.5\np $g\n'
