#!/bin/sh
# A 5-way local-assignment diamond of depth n holding a nested integer Array,
# indexed through a[0] into a local. Without memoization in
# nested_elem_nilable / nullable_int_elem_expr, each level multiplies the
# walk by 5 (5^n up to the depth limit).
n=${1:-6}
printf 'a0 = [[1, 2]]\n'
i=1
while [ "$i" -le "$n" ]; do
  j=$((i - 1))
  printf 'a%d = a%d; a%d = a%d; a%d = a%d; a%d = a%d; a%d = a%d\n' "$i" "$j" "$i" "$j" "$i" "$j" "$i" "$j" "$i" "$j"
  i=$((i + 1))
done
printf 'row = a%d[0]\np row[0]\n' "$n"
