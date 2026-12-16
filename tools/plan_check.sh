#!/usr/bin/env bash
# plan_check.sh -- compile the corpus with --plan-check and count the calls
# codegen emitted through a builtin-op row that inference did not answer
# with (#7100).
#
#   tools/plan_check.sh [--from-results DIR] [-v]
#
# --from-results DIR: the gate's corpus leg compiled its programs with
# --plan-check already and left each one's report in DIR/<test>.plan
# (Makefile, TEST_PLAN_CHECK); those reports are read, and only the
# programs none of them covers (benchmarks, test/reject, test/collect, a
# test the corpus skips on this host) are compiled here.
#
# A "conflict" (inference answered the call from a different row of the
# same receiver kind) fails: the two halves of the compiler decided the
# call differently. An "unrecorded" call (inference answered without a
# row) and a "respecialized" one (the node is emitted per copy with its
# receiver typed per copy, compared with its own copy's row) fail too, as
# does a user call respecialized against its copy's method: all three were
# brought to 0 over the corpus (#9821, #9830), and a new one is fixed in its
# row, not counted. A poly dispatch's missing and extra arms (#9866) fail
# the same way. -v lists every kind; the counts that are not 0 yet
# (ucall-unrecorded) are reported, and join the failing set when they are.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT" || exit 2
FROM=""
if [ "${1-}" = "--from-results" ]; then FROM=${2-}; shift 2 || exit 2; fi
SP=$ROOT/bin/spinel
[ -x "$SP" ] || { echo "plan-check: build bin/spinel first" >&2; exit 2; }
JOBS=${PLAN_CHECK_JOBS:-$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)}
OUT=$(mktemp "${TMPDIR:-/tmp}/spinel-plan-check.XXXXXX") || exit 2
PARTS=$(mktemp -d "${TMPDIR:-/tmp}/spinel-plan-check-parts.XXXXXX") || { rm -f "$OUT"; exit 2; }
trap 'rm -rf "$PARTS"; rm -f "$OUT"' EXIT
# one file per program: the parallel jobs' lines must not interleave. The
# refused programs (test/reject, test/collect) are compiled too, for the
# refusal shadow (refuse-*)
# with --from-results, the reports the corpus leg wrote, and the programs
# they name left out of the list
if [ -n "$FROM" ]; then find "$FROM" -name "*.plan" -type f -exec cat {} + > "$PARTS/_results" || exit 2; fi
# Share one Bash startup across a few programs, keeping at most JOBS
# compilers active. A worker failure must not leave a partial report.
set -o pipefail
{
  # Keep the corpus in Bash: passing every name to ls can exceed ARG_MAX.
  shopt -s nullglob
  files=(test/*.rb benchmark/*.rb packages/*/test/*.rb test/reject/*.rb test/collect/*.rb)
  if [ -f build/optcarrot-single.rb ]; then files+=(build/optcarrot-single.rb); fi
  if [ "${#files[@]}" -gt 0 ]; then printf '%s\n' "${files[@]}"; fi
} |
  if [ -s "$PARTS/_results" ]; then awk -F": " 'NR == FNR { done[$1] = 1; next } !($0 in done)' "$PARTS/_results" -; else cat; fi |
  LC_ALL=C tr '\n' '\0' | xargs -0 -P "$JOBS" -n 8 bash -c '
    sp=$1 parts=$2
    shift 2
    for f do
      # Preserve a failing exit even after a partial diagnostic.
      out=$("$sp" -c --no-line-map --plan-check "$f" -o /dev/null 2>&1); rc=$?
      {
        while IFS= read -r line; do
          case "$line" in plan-check:*) printf "%s: %s\n" "$f" "$line" || exit 1;; esac
        done <<< "$out" || exit 1
        if [ "$rc" -ne 0 ]; then printf "%s: plan-check-exit: %s\n" "$f" "$rc"; fi
      } > "$parts/${f//\//_}" || exit 1
    done
  ' _ "$SP" "$PARTS" || exit 2
find "$PARTS" -type f -exec cat {} + > "$OUT" || exit 2
# The programs listed here each pin a row flagged BOPF_INFERRED (inference
# types the call in a rule of its own, so it records no row). Beside the
# corpus-wide unrecorded count above, a listed program must also compile:
# one that stops compiling would drop out of that count instead of failing.
#   test/rational_round_inferred_plan.rb: Rational#round, #truncate, #floor and
#   #ceil with a digit count (builtin_ops.c)
STRICT_PROGRAMS="test/rational_round_inferred_plan.rb"
# Emission trials must preserve the inferred user target of the real call.
STRICT_UCALL_PROGRAMS="test/call_plan_reflection_override.rb test/call_plan_literal_send.rb test/call_plan_conversion.rb test/call_plan_pinned_target.rb test/call_plan_class_target.rb test/call_plan_operator_target.rb test/call_plan_comparison_target.rb test/call_plan_reader_target.rb test/call_plan_break_target.rb
 test/call_plan_delegated_protocol.rb test/call_plan_builtin_object.rb test/call_plan_poly_operator_override.rb
 test/poly_dispatch_builtin_enum_arm.rb
 test/call_plan_descendant_targets.rb test/call_plan_descendant_string.rb
 test/call_plan_misc_targets.rb test/call_plan_native_block_value.rb
 test/call_plan_reader_block_override.rb test/call_plan_rebound_output.rb
 test/devirt_call_return_box.rb test/obj_class_cmethod_subclass_self.rb
 test/rational_complex_reopen_shared_name.rb test/object_spaceship_reopened_object.rb test/bool_reopen_sides.rb
 test/exception_accessor_dispatch_class.rb test/kernel_reopen_public_receiver.rb"
[ "${1-}" = "-v" ] && cat "$OUT"
export STRICT_PROGRAMS STRICT_UCALL_PROGRAMS
awk -f tools/plan_check.awk "$OUT"
