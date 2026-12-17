#!/bin/sh
# main_body_split cuts a large top level into parts so that the C compiler
# sees small functions; GCC's constant propagation grows with calls times
# setjmps in one function. A `return` at the top level keeps it whole. A `return`
# in a method of a file required in a branch that analysis drops
# (`if defined?(X)`) is not one: that method is never defined, so its
# nodes keep scope 0. Checks that such a program is split and that a real
# top-level return, bare or in a block, still keeps it whole.
# Run from the Spinel root.
set -eu
SPINEL=${SPINEL:-bin/spinel}
mkdir -p build
tmp=$(mktemp -d build/main-split-required-return.XXXXXX)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

cat > "$tmp/lib.rb" <<'RB'
def pick(x)
  return x unless block_given?
  yield x
end
RB
stmts() {
  i=0
  while [ $i -lt 500 ]; do
    printf 'begin\n  puts "a%d"\n  raise ArgumentError, "x" if ARGV.size > 99\nrescue ArgumentError\n  puts "r%d"\nend\n' $i $i
    i=$((i + 1))
  done
}
{ printf 'if defined?(MAIN_SPLIT_FLAG)\n  require_relative "lib"\nelse\n  X = 1\nend\n'; stmts; } > "$tmp/dead.rb"
{ stmts; printf 'return if ARGV.size > 999\nputs "end"\n'; } > "$tmp/top.rb"
{ stmts; printf '[1].each { |x| return if ARGV.size > x + 999 }\nputs "end"\n'; } > "$tmp/block.rb"

parts() {
  if ! "$SPINEL" "$tmp/$1.rb" -c -o "$tmp/$1.c" > "$tmp/$1.log" 2>&1; then
    tail -n 5 "$tmp/$1.log" >&2
    echo "main-split-required-return-test: FAIL ($1.rb did not compile)" >&2
    exit 1
  fi
  awk '/_sp_main_part_[0-9]+[(]void[)][ ]*[{]/ { n++ } END { print n+0 }' "$tmp/$1.c"
}
n=$(parts dead)
[ "$n" -gt 1 ] || { echo "main-split-required-return-test: FAIL (dead.rb not split: $n parts)"; exit 1; }
for f in top block; do
  n=$(parts $f)
  [ "$n" -eq 0 ] || { echo "main-split-required-return-test: FAIL ($f.rb split into $n parts despite a top-level return)"; exit 1; }
done
echo "main-split-required-return-test: pass"
