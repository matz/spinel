#!/usr/bin/env bash
# imemo_shadow_corpus.sh -- check infer_type's memo over the whole test corpus.
#
#   tools/imemo_shadow_corpus.sh [jobs]
#
# infer_type keeps an answer while the owners it read stand (#8852), which
# holds only if every write of a fact inference reads moves its owner
# (compiler.h, comp_touch_*). A write that does not leaves a kept answer
# standing after its inputs changed. SPINEL_IMEMO=shadow derives each kept
# answer afresh and counts the ones that differ; this runs it on every
# program of test/ (make imemo-shadow-test covers a handful) and fails if
# any program reports one. SPINEL_IMEMO_WHY=1 on that program names the
# owners the answer read and the owners written since.
#
# known: a program whose kept answer differs for a reason understood and left,
# so that the check still fails on any other. A name here that no longer
# differs fails it too: take it out.
#   yield_in_replaced_method_reopened_callee: a yield whose value is the
#   answer of the proc-form clone that holds the same yield. Where inference
#   cuts that circle, the type is poly_array or poly by the side it enters
#   from; the program answers right with either.
known="test/yield_in_replaced_method_reopened_callee.rb"
set -u
jobs=${1:-$(nproc)}
spinel=${SPINEL:-./bin/spinel}
out=$(mktemp -d "${TMPDIR:-/tmp}/spinel-imemo-corpus.XXXXXX")
trap 'rm -rf "${out:?}"' EXIT
export spinel
ls test/*.rb | xargs -P "$jobs" -n 1 sh -c '
  o=$(SPINEL_IMEMO=shadow timeout 300 "$spinel" -c -o /dev/null "$1" 2>&1)
  r=$(printf "%s\n" "$o" | sed -n "s/^imemo-shadow: [0-9]* kept answers, \([0-9]*\) differ$/\1/p")
  echo "$1 ${r:-none}"' sh > "$out/res"
n=$(wc -l < "$out/res")
# a program that reports no count is one the compiler stopped on before
# the report (a refusal exits early): it kept nothing to compare
all=$(awk '$2 != "0" && $2 != "none"' "$out/res" | sort)
bad=$(printf '%s\n' "$all" | awk -v k="$known" 'BEGIN { split(k, a); for (i in a) w[a[i]] = 1 } $1 != "" && !($1 in w)')
stale=$(for k in $known; do printf '%s\n' "$all" | grep -q "^$k " || echo "$k"; done)
nbad=$(printf '%s' "$bad" | grep -c . || true)
echo "imemo-shadow-corpus: $n programs, $nbad with a kept answer that differs"
if [ "$nbad" -gt 0 ]; then
  printf '%s\n' "$bad" | sed 's/^/imemo-shadow-corpus FAIL: /'
  exit 1
fi
if [ -n "$stale" ]; then
  printf '%s\n' "$stale" | sed 's/^/imemo-shadow-corpus FAIL: known, but its kept answers no longer differ (take it out of tools\/imemo_shadow_corpus.sh): /'
  exit 1
fi
