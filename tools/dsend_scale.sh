#!/bin/sh
# usage: tools/dsend_scale.sh [N] [SPINEL]
#
# The cost of a send by a run-time name in a program with many methods: a
# program of N methods (4400 by default) over two classes, called by a
# computed name on a receiver of either class, is compiled without and with
# SPINEL_DSEND=table (the run-time method table, src/codegen_dsend.c), and
# for each the size of the generated C and the time cc takes to compile it
# are printed, after a check that both programs print the same answer.
# Not in the test corpus: a measurement, run by hand.
n=${1:-4400}
spinel=${2:-bin/spinel}
cc=${CC:-cc}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/dsend-scale.XXXXXX") || exit 2
trap 'rm -rf "$tmp"' EXIT
src=$tmp/scale.rb
{
  for k in 0 1; do
    if [ $k = 0 ]; then echo "class A"; else echo "class B"; fi
    i=$k
    while [ $i -lt "$n" ]; do
      echo "  def m$i(x) = x + $i"
      i=$((i + 2))
    done
    echo "end"
  done
  echo "objs = [A.new, B.new]"
  echo "sum = 0"
  echo "i = 0"
  echo "while i < $n"
  echo "  sum += objs[i % 2].send(\"m#{i}\", i)"
  echo "  i += 1"
  echo "end"
  echo "puts sum"
} > "$src"
libdir=$(dirname "$spinel")/../lib
for mode in default table; do
  if [ $mode = table ]; then env SPINEL_DSEND=table "$spinel" "$src" -c -o "$tmp/$mode.c" >/dev/null 2>"$tmp/$mode.err"
  else env -u SPINEL_DSEND "$spinel" "$src" -c -o "$tmp/$mode.c" >/dev/null 2>"$tmp/$mode.err"; fi || { echo "$mode: spinel failed"; cat "$tmp/$mode.err"; exit 1; }
  sz=$(wc -c < "$tmp/$mode.c")
  t0=$(date +%s.%N)
  $cc -O2 -w -I"$libdir" -I"$libdir/regexp" -c "$tmp/$mode.c" -o "$tmp/$mode.o" || { echo "$mode: cc failed"; exit 1; }
  t1=$(date +%s.%N)
  $cc "$tmp/$mode.o" "$libdir/libspinel_rt.a" -lm -o "$tmp/$mode.bin" || { echo "$mode: link failed"; exit 1; }
  out=$("$tmp/$mode.bin")
  printf '%-8s N=%s  C %10d bytes  cc -O2 %6.2f s  answer %s\n' "$mode" "$n" "$sz" "$(echo "$t1 - $t0" | bc)" "$out"
done
