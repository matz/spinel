#!/bin/sh
# A chain of n methods, each answering one of ten calls of the one below, down
# to `false`, used as the left operand of `||` in a method with an inline RBS
# return signature. seed_value_only walks each answered method body to prove
# the left operand is always falsy; without memoization it revisits each callee
# 10^n times across the depth cap.
n=${1:-6}
printf 'def f_0(x) = false\n'
i=1
while [ "$i" -le "$n" ]; do
  j=$((i - 1))
  printf 'def f_%d(x)\n  case x %% 10\n' "$i"
  b=0
  while [ "$b" -lt 9 ]; do
    printf '  when %d then f_%d(x + %d)\n' "$b" "$j" "$((b + 1))"
    b=$((b + 1))
  done
  printf '  else f_%d(x + 10)\n  end\nend\n' "$j"
  i=$((i + 1))
done
printf '#: (Integer x) -> String\ndef top(x)\n  f_%d(x) || "ok"\nend\np top(ARGV.size)\n' "$n"
