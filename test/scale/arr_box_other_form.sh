#!/bin/sh
# An RBS-seeded Array[Integer] method returning a boxed local written from a
# 3-way diamond of local assignments of depth n. Without a visited set in
# arr_box_other_form, each level triples the walk (3^n up to the depth cap).
n=${1:-10}
printf '# @rbs () -> Array[Integer]\ndef f\n'
printf "  a0 = ARGV.size == 0 ? [1] : 'x'\n"
i=1
while [ "$i" -le "$n" ]; do
  j=$((i - 1))
  printf '  a%d = a%d; a%d = a%d; a%d = a%d\n' "$i" "$j" "$i" "$j" "$i" "$j"
  i=$((i + 1))
done
printf '  a%d\nend\np f\n' "$n"
