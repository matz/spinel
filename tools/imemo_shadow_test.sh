#!/bin/sh
# Inference memoization shadow-mode check (`make imemo-shadow-test`).

set -u

SPINEL="${SPINEL:-bin/spinel}"
TMPBASE="${TMPDIR:-/tmp}"
TMPBASE="${TMPBASE%/}"
tmp=$(mktemp -d "${TMPBASE}/spinel-imemo.XXXXXX") || exit 1
trap 'rm -rf "$tmp"' EXIT
trap 'rm -rf "$tmp"; trap - EXIT; exit 130' INT
trap 'rm -rf "$tmp"; trap - EXIT; exit 143' TERM

ok=1
gen() {
  sh "test/scale/$1.sh" "$2" > "$tmp/$3" && test -s "$tmp/$3" || {
    echo "imemo-shadow-test: FAIL (test/scale/$1.sh $2 failed or wrote no program)"
    exit 1
  }
}

gen gen 100 g.rb
gen call_shapes 25 s.rb
gen str_chain 100 k.rb
gen hash_store_boxed 64 h.rb

set -- "$tmp/g.rb" "$tmp/s.rb" "$tmp/k.rb" "$tmp/h.rb" "$@"
[ -f build/optcarrot-single.rb ] && set -- "$@" build/optcarrot-single.rb

check_program() {
  f=$1
  shift
  o=$(SPINEL_IMEMO=shadow "$SPINEL" "$@" -c -o "$tmp/o.c" "$f" 2>&1)
  r=$(printf '%s\n' "$o" | sed -n 's/^imemo-shadow: [0-9]* kept answers, \([0-9]*\) differ$/\1/p')
  if [ "$r" != 0 ]; then
    echo "imemo-shadow-test: FAIL ($f: ${r:-no report})"
    printf '%s\n' "$o" | grep 'kept .*, fresh' | head -n 5
    ok=0
  fi
}
for file in "$@"; do check_program "$file"; done
check_program test/struct_dig_multi_key.rb --int-overflow=promote
if [ "$ok" -eq 1 ]; then echo "imemo-shadow-test: pass"; else exit 1; fi
