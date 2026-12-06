#!/bin/sh
# A 3-way local-assignment diamond of depth n leading from a pair of proc
# literals to a `&p` block argument. Without memoization in
# proc_literals_reaching, each level triples the walk (3^n up to depth 16).
n=${1:-12}
printf 'def run_blk; yield "ok"; end\n'
printf 'p0 = ARGV.size == 0 ? ->(s) { s.size } : ->(s) { s.length }\n'
i=1
while [ "$i" -le "$n" ]; do
  j=$((i - 1))
  printf 'p%d = p%d; p%d = p%d; p%d = p%d\n' "$i" "$j" "$i" "$j" "$i" "$j"
  i=$((i + 1))
done
printf 'p run_blk(&p%d)\n' "$n"
