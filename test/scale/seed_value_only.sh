#!/bin/sh
# A chain of n methods each dispatching 6 ways to the one below, ending in
# false, used on the left of `||` in a method declared to return String.
# Without per-query memoization in seed_value_only, each link multiplies the
# walk by 6 (6^n up to the depth limit).
n=${1:-7}
printf 'class S\n  def b0; false; end\n'
i=1
while [ "$i" -le "$n" ]; do
  j=$((i - 1))
  printf '  def b%d; case ARGV.size when 0 then b%d when 1 then b%d when 2 then b%d when 3 then b%d when 4 then b%d else b%d end; end\n' "$i" "$j" "$j" "$j" "$j" "$j" "$j"
  i=$((i + 1))
done
printf '  #: () -> String\n  def top; b%d || "ok"; end\nend\np S.new.top\n' "$n"
