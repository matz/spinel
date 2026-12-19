#!/bin/sh
# Receiver chains of 2500 links compile under an 8 MiB stack, the default on
# Linux and macOS: an Array append chain (`a << 0 << 1 ...`), an Integer and
# a String `+` chain, a chain of method calls (`c.f.f ...`), and an Integer
# chain with another as long in an argument. Emission
# took about eleven C frames, some 4 KiB, a link: each overflowed at 1600 to
# 1900 links on macOS arm64. Run from the Spinel root.
set -eu
SPINEL=${SPINEL:-bin/spinel}
mkdir -p build
tmp=$(mktemp -d build/emit-chain-stack.XXXXXX)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

N=2500
fail=0
for k in arr iplus splus meth nest; do
  awk -v N="$N" -v K="$k" 'BEGIN {
    if (K == "arr")   { print "a = []"; l = "a"; for (i = 0; i < N; i++) l = l " << " i; print l; print "puts a.size" }
    if (K == "iplus") { l = "x = 0"; for (i = 0; i < N; i++) l = l " + " i; print l; print "puts x" }
    if (K == "splus") { l = "x = \"\""; for (i = 0; i < N; i++) l = l " + \"y" i "\""; print l; print "puts x.size" }
    if (K == "meth")  { print "class C; def f = self; end"; l = "c = C.new"; for (i = 0; i < N; i++) l = l ".f"; print l; print "p c.class" }
    if (K == "nest")  { m = "y"; for (i = 0; i < N; i++) m = m " + " i; l = "x = 0"; for (i = 0; i < N; i++) l = l " + " (i == 150 ? "(" m ")" : i); print "y = 1"; print l; print "puts x" }
  }' > "$tmp/$k.rb"
  if ! (ulimit -s 8192 && exec "$SPINEL" "$tmp/$k.rb" -c -o "$tmp/$k.c") > "$tmp/$k.log" 2>&1; then
    tail -5 "$tmp/$k.log"
    echo "emit-chain-stack-test: FAIL ($k: a $N-link chain did not compile with an 8192 KiB stack)"
    fail=1
  elif [ ! -s "$tmp/$k.c" ]; then
    echo "emit-chain-stack-test: FAIL ($k: no C written)"
    fail=1
  fi
done
[ "$fail" = 0 ] || exit 1
echo "emit-chain-stack-test: pass"
