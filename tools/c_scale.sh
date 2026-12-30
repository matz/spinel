#!/usr/bin/env bash
# c_scale.sh -- does one line more make the generated C many times larger?
#
#   tools/c_scale.sh [SPINEL] [SHAPES...]
#
# `make scale-test` checks that the compiler's work grows with the program;
# this checks the size of the C it writes, against a line that should cost
# next to nothing. Each shape under test/c_scale/ gives the largest ratio on
# its first line:
#
#   # c-scale: MAX RATIO
#
# and is compiled to C twice: as it is, and without its lines that end in
# `#+`. The check fails when the first C is larger than the second by more
# than the ratio, or when either does not compile. The programs still answer
# as CRuby when an analysis widens a send to every name of the program, so
# no other test sees it, and an application's C doubled that way more than
# once before anyone compiled one. A ratio of the same compiler's two
# outputs moves with neither the runtime nor the machine. One line per
# shape, and the failures again at the end.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SP=${1:-$ROOT/bin/spinel}
[ $# -gt 0 ] && shift
[ -x "$SP" ] || { echo "c-scale: build bin/spinel first" >&2; exit 2; }
case $SP in /*) ;; *) SP=$PWD/$SP ;; esac   # (each shape is compiled from its own directory)
SHAPES=("$@")
[ ${#SHAPES[@]} -gt 0 ] || SHAPES=("$ROOT"/test/c_scale/*.rb)
T=$(mktemp -d "${TMPDIR:-/tmp}/spinel-c-scale.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT
fail=0; failed=
for p in "${SHAPES[@]}"; do
  n=$(basename "$p" .rb)
  max=$(sed -n '1s/^# c-scale: *//p' "$p")
  [[ $max =~ ^[0-9]+(\.[0-9]+)?$ ]] || { echo "c-scale: $n has no '# c-scale: MAX' line, MAX a number" >&2; fail=1; failed="$failed $n"; continue; }
  grep -q '#+$' "$p" || { echo "c-scale: $n has no line that ends in '#+'" >&2; fail=1; failed="$failed $n"; continue; }
  # (one name for both, which the C holds)
  rm -rf "$T/without" "$T/with"; mkdir "$T/without" "$T/with"
  sed '/#+$/d' "$p" > "$T/without/$n.rb"
  cp "$p" "$T/with/$n.rb"
  ok=1
  for w in without with; do
    (cd "$T/$w" && "$SP" --no-line-map "$n.rb" -c -o "$n.c") > "$T/$n.cc" 2>&1 && [ -s "$T/$w/$n.c" ] || { ok=0; break; }
  done
  if [ $ok = 0 ]; then
    echo "c-scale: $n FAIL (does not compile $w the lines)"; fail=1; failed="$failed $n"; continue
  fi
  a=$(($(wc -c < "$T/without/$n.c"))); b=$(($(wc -c < "$T/with/$n.c")))
  verdict=$(awk -v a="$a" -v b="$b" -v m="$max" 'BEGIN { r = b / a; printf "%.2f %s", r, (r <= m ? "ok" : "FAIL") }')
  echo "c-scale: $n $a -> $b bytes of C, ratio ${verdict% *} (limit $max) ${verdict#* }"
  case $verdict in *" ok") ;; *) fail=1; failed="$failed $n";; esac
done
[ $fail = 0 ] && echo "c-scale: all ${#SHAPES[@]} shapes within their limits" || echo "c-scale: FAILED:$failed"
exit $fail
