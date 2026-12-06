#!/bin/sh
# A chain of n methods, each answering one of three calls of the one below,
# down to one that answers a table, and one store into a row of the table
# read through the top of the chain. The walk from the store to the table's
# literals follows the values each method answers: met again by every path
# to it, a call was followed 3^n times (to the hand-on bound, 3^16).
n=${1:-8}
printf 'class Widget\n  def table_0(x) = [[0, 0], [0, 0]]\n'
i=1
while [ "$i" -le "$n" ]; do
  j=$((i - 1))
  printf '  def table_%d(x)\n    case x %% 3\n' "$i"
  printf '    when 0 then table_%d(x + 1)\n    when 1 then table_%d(x + 2)\n' "$j" "$j"
  printf '    else table_%d(x + 3)\n    end\n  end\n' "$j"
  i=$((i + 1))
done
printf 'end\nw = Widget.new\nw.table_%d(ARGV.size)[0][1] = 7\np w.table_%d(1)\n' "$n" "$n"
