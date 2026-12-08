#!/bin/sh
# A chain of n methods, each answering one of sixteen calls of the one below,
# down to a non-nil Integer Array literal. nullable_int_elem_expr follows each
# answered method body to determine whether any element may be nil; without
# VoWalk memoization it revisits each callee 16^n times across the depth cap.
n=${1:-4}
printf 'def arr_0(x) = [x, x + 1]\n'
i=1
while [ "$i" -le "$n" ]; do
  j=$((i - 1))
  printf 'def arr_%d(x)\n  case x %% 16\n' "$i"
  b=0
  while [ "$b" -lt 15 ]; do
    printf '  when %d then arr_%d(x + %d)\n' "$b" "$j" "$((b + 1))"
    b=$((b + 1))
  done
  printf '  else arr_%d(x + 16)\n  end\nend\n' "$j"
  i=$((i + 1))
done
printf 'a = arr_%d(ARGV.size)\np a[0]\n' "$n"
