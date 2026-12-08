#!/bin/sh
# A chain of n methods, each answering one of sixteen calls of the one below,
# down to a boxed value that holds only the seeded Array form or a non-Array,
# returned from a method with an inline Array[Integer] RBS return signature.
# arr_box_other_form follows each callee to prove no other Array form can
# reach the seed; without VoWalk memoization it revisits each callee 16^n
# times across the depth cap.
n=${1:-4}
printf 'def mk_0(x) = x == 999 ? 42 : [1, 2]\n'
i=1
while [ "$i" -le "$n" ]; do
  j=$((i - 1))
  printf 'def mk_%d(x)\n  case x %% 16\n' "$i"
  b=0
  while [ "$b" -lt 15 ]; do
    printf '  when %d then mk_%d(x + %d)\n' "$b" "$j" "$((b + 1))"
    b=$((b + 1))
  done
  printf '  else mk_%d(x + 16)\n  end\nend\n' "$j"
  i=$((i + 1))
done
printf '#: (Integer x) -> Array[Integer]\ndef top(x)\n  mk_%d(x)\nend\np top(0)\n' "$n"
