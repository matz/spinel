#!/bin/sh
# A chain of n local reassignments, each selecting the previous local across
# six case arms, down to a choice between two lambda literals, passed as `&p`.
# Without value-origin deduplication, proc_literals_reaching revisits each
# local 6^n times across the depth cap.
n=${1:-8}
printf 'def run(&blk)\n  blk.call("hi")\nend\nx = ARGV.size\n'
printf 'p1 = x == 0 ? lambda { |s| s.upcase } : lambda { |s| s.downcase }\n'
i=2
while [ "$i" -le "$n" ]; do
  j=$((i - 1))
  printf 'p%d = case x %% 6\n' "$i"
  b=0
  while [ "$b" -lt 5 ]; do
    printf 'when %d then p%d\n' "$b" "$j"
    b=$((b + 1))
  done
  printf 'else p%d\nend\n' "$j"
  i=$((i + 1))
done
printf 'puts run(&p%d)\n' "$n"
