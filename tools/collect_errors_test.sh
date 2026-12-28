#!/bin/sh
# Error-collection and refusal-recovery test suite (`make collect-errors-test`).

set -u

SPINEL="${SPINEL:-bin/spinel}"
TMPBASE="${TMPDIR:-/tmp}"
TMPBASE="${TMPBASE%/}"
tmp=$(mktemp -d "${TMPBASE}/spinel-collect.XXXXXX") || exit 1
trap 'rm -rf "$tmp"' EXIT
trap 'rm -rf "$tmp"; trap - EXIT; exit 130' INT
trap 'rm -rf "$tmp"; trap - EXIT; exit 143' TERM

ok=1
src=test/collect/gap_inside_capturing_proc.rb
SP_COLLECT_ERRORS=1 "$SPINEL" "$src" -c --no-line-map -o "$tmp/g.c" >"$tmp/g.err" 2>&1
rc=$?
if [ "$rc" -ne 0 ]; then
  echo "collect-errors-test: FAIL (rc=$rc; a unit abandoned by the longjmp left a global pointing into its dead frame)"
  sed -n 1,3p "$tmp/g.err"
  exit 1
fi
grep -q 'unsupported class variable read' "$tmp/g.err" || {
  echo "collect-errors-test: FAIL (the gap was not reported at all, so nothing was recovered from)"
  ok=0
}
sed -n '/^static inline .* sp_b(.* lv_scheme) {/,/^}/p' "$tmp/g.c" >"$tmp/b.c"
[ -s "$tmp/b.c" ] || { echo "collect-errors-test: FAIL (the unit after the abandoned one was not emitted)"; ok=0; }
grep -q 'return ' "$tmp/b.c" || { echo "collect-errors-test: FAIL (the unit after the abandoned one lost its return)"; ok=0; }
! grep -q '_sp_proc_poly_ret' "$tmp/b.c" || { echo "collect-errors-test: FAIL (a plain method inherited the abandoned proc's return funnel)"; ok=0; }
! grep -q '_cap)->c_x' "$tmp/b.c" || { echo "collect-errors-test: FAIL (a plain method read its local through the abandoned proc's capture struct)"; ok=0; }

seed=test/collect/seed
SP_COLLECT_ERRORS=1 "$SPINEL" -c --rbs "$seed" "$seed/main.rb" -o "$tmp/s.c" >"$tmp/s.err" 2>&1
rc=$?
[ "$rc" -ne 0 ] || { echo "collect-errors-test: FAIL (a contradicted --rbs seed was collected and then emitted anyway)"; ok=0; }
n=$(grep -c 'seed contradicted' "$tmp/s.err")
[ "$n" -eq 2 ] || { echo "collect-errors-test: FAIL (collect mode reported $n of 2 contradicted seeds)"; ok=0; }

"$SPINEL" -c --rbs "$seed" "$seed/main.rb" -o "$tmp/s2.c" >"$tmp/s2.err" 2>&1
rc=$?
n=$(grep -c 'seed contradicted' "$tmp/s2.err")
[ "$n" -eq 2 ] || { echo "collect-errors-test: FAIL (without the flag the run reported $n of 2 contradictions: every compile collects)"; ok=0; }
[ "$rc" -ne 0 ] || { echo "collect-errors-test: FAIL (a contradicted seed was emitted without the flag)"; ok=0; }

"$SPINEL" "$src" -c --no-line-map -o "$tmp/g2.c" >"$tmp/g2.err" 2>&1
rc=$?
[ "$rc" -ne 0 ] || { echo "collect-errors-test: FAIL (a program with a gap compiled without the flag)"; ok=0; }
[ ! -f "$tmp/g2.c" ] || { echo "collect-errors-test: FAIL (a refused program's C was written)"; ok=0; }
grep -q 'refusal, nothing written' "$tmp/g2.err" || { echo "collect-errors-test: FAIL (the run did not close with the refusal count)"; ok=0; }

"$SPINEL" "$src" --emit-rbs -o "$tmp/g.rbs" >"$tmp/g3.err" 2>&1
rc=$?
[ "$rc" -eq 1 ] || { echo "collect-errors-test: FAIL (--emit-rbs on a refused program exited $rc, not 1)"; ok=0; }
[ ! -f "$tmp/g.rbs" ] || { echo "collect-errors-test: FAIL (--emit-rbs wrote a refused program's RBS)"; ok=0; }
grep -q 'unsupported class variable read' "$tmp/g3.err" || { echo "collect-errors-test: FAIL (--emit-rbs did not report the refusal)"; ok=0; }

tools/refusals.sh || ok=0
if [ "$ok" -eq 1 ]; then echo "collect-errors-test: pass"; else exit 1; fi
