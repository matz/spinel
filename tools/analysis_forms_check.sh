#!/usr/bin/env bash
# analysis_forms_check.sh -- the analysis' compile-time forms.
#
#   tools/analysis_forms_check.sh [SPINEL]
#
# The analysis runs a class body's loop over a constant table with its
# compile-time evaluator (analyze_ct.c), and a class body's call to a macro
# its class defines at the call's point (ct_macro_form). This checks them:
#
# - test/analysis-forms/*.rb, test/class_table_loop_*.rb and the corpus
#   programs the macro form answers (MACRO_FORMS), compiled and run plain,
#   under --int-overflow=promote and under SPINEL_GC_STRESS=1, each against
#   its .expected;
# - test/reject/table_loop_*.rb and test/reject/*macro*.rb, which must be
#   refused;
# - every other test/class_macro_*.rb and test/define_method_*.rb is refused,
#   or answers its .expected and exits 0;
# - test/analysis-forms/declines/*.rb, one program per reason the form
#   leaves a call as written: the program is refused, or its loop runs as
#   written and answers its .expected (CRuby's answer), plain and under
#   --int-overflow=promote, or ends in a NotImplementedError with nothing
#   else printed. A form that took the call answers from the table as
#   written, which is another answer.
#
# The programs are checked side by side, ANALYSIS_FORMS_JOBS at a time
# (default: every core); each one's lines are printed in the list's order,
# as one after another printed them.
#
# Exit status: 0 all pass, 1 a failure.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
. "$ROOT/tools/lib_test.sh"
cd "$ROOT" || exit 1

MACRO_FORMS="test/class_macro_through_superclass.rb test/define_method_computed_name_implicit_rescue.rb
  test/class_macro_called_from_another_macro.rb test/class_macro_keyword_param_attr_reader.rb
  test/class_method_attr_macro.rb test/class_method_define_method_macro.rb test/class_macro_self_name.rb
  test/class_macro_name_of_an_attr_reader.rb test/class_body_call_reaches_generated_class_method.rb"

# One program: tools/analysis_forms_check.sh --one SPINEL KIND PROGRAM, in a
# directory of its own; prints its failures and exits 1 on one.
if [ "${1:-}" = --one ]; then
  SP=$2; kind=$3; t=$4
  TIMEOUT=$ROOT/build/spinel-timeout
  [ -x "$TIMEOUT" ] && TO="$TIMEOUT 60" || TO=
  tmp=$(mktemp -d "${TMPDIR:-/tmp}/spinel-aforms.XXXXXX") || exit 1
  trap 'rm -rf "$tmp"' EXIT
  ok=1; b=$(basename "$t" .rb)
  case $kind in
    # compiled plain and under promote, each run, and the plain build run
    # under GC stress, against its .expected
    form)
      for mode in plain promote; do
        fl=; [ $mode = promote ] && fl=--int-overflow=promote
        if ! "$SP" $fl "$t" -o "$tmp/$b.$mode" >"$tmp/$b.cc" 2>&1; then
          echo "analysis-forms-test: FAIL ($t: $mode compile)"; sed -n 1,5p "$tmp/$b.cc"; ok=0; continue
        fi
        $TO "$tmp/$b.$mode" >"$tmp/$b.out" 2>&1; rc=$?
        [ $rc -eq 0 ] || { echo "analysis-forms-test: FAIL ($t: $mode run exits $rc)"; ok=0; }
        cmp -s "$tmp/$b.out" "$t.expected" ||
          { echo "analysis-forms-test: FAIL ($t: $mode output)"; diff -u "$t.expected" "$tmp/$b.out" | head -10; ok=0; }
        if [ $mode = plain ]; then
          SPINEL_GC_STRESS=1 $TO "$tmp/$b.$mode" >"$tmp/$b.out" 2>&1; rc=$?
          [ $rc -eq 0 ] || { echo "analysis-forms-test: FAIL ($t: run under SPINEL_GC_STRESS=1 exits $rc)"; ok=0; }
          cmp -s "$tmp/$b.out" "$t.expected" ||
            { echo "analysis-forms-test: FAIL ($t: output under SPINEL_GC_STRESS=1)"; diff -u "$t.expected" "$tmp/$b.out" | head -10; ok=0; }
        fi
      done ;;
    # must be refused
    refuse)
      if "$SP" "$t" -c --no-line-map -o "$tmp/r.c" >"$tmp/r.out" 2>&1; then
        echo "analysis-forms-test: FAIL ($t: compiled)"; ok=0
      fi ;;
    # refused, or answers its .expected and exits 0
    macro)
      if "$SP" "$t" -o "$tmp/m.bin" >"$tmp/m.cc" 2>&1; then
        $TO "$tmp/m.bin" >"$tmp/m.out" 2>&1; rc=$?
        [ $rc -eq 0 ] || { echo "analysis-forms-test: FAIL ($t: run exits $rc)"; ok=0; }
        cmp -s "$tmp/m.out" "$t.expected" ||
          { echo "analysis-forms-test: FAIL ($t: wrong output)"; diff -u "$t.expected" "$tmp/m.out" | head -10; ok=0; }
      fi ;;
    # one reason the form leaves a call as written: refused, or run as
    # written, to CRuby's answer or a NotImplementedError
    decline)
      for mode in plain promote; do
        fl=; [ $mode = promote ] && fl=--int-overflow=promote
        "$SP" $fl "$t" -o "$tmp/d.$mode" >"$tmp/d.cc" 2>&1 || continue
        $TO "$tmp/d.$mode" >"$tmp/d.out" 2>"$tmp/d.err"; rc=$?
        [ $rc -eq 0 ] && cmp -s "$tmp/d.out" "$t.expected" && continue
        [ $rc -ne 0 ] && [ ! -s "$tmp/d.out" ] && grep -q '(NotImplementedError)$' "$tmp/d.err" && continue
        echo "analysis-forms-test: FAIL ($t: $mode run exits $rc with another answer: did the form take it?)"
        diff -u "$t.expected" "$tmp/d.out" | head -10; sed -n 1,3p "$tmp/d.err"; ok=0
      done ;;
  esac
  [ $ok = 1 ]; exit
fi

SP=${1:-$ROOT/bin/spinel}
JOBS=${ANALYSIS_FORMS_JOBS:-$(sp_nproc)}
out=$(mktemp -d "${TMPDIR:-/tmp}/spinel-aforms-out.XXXXXX") || exit 1
trap 'rm -rf "$out"' EXIT

# the list: "<index> <kind> <program>", one per line
{
  for t in test/analysis-forms/*.rb test/class_table_loop_*.rb $MACRO_FORMS; do
    [ -f "$t" ] && echo "form $t"
  done
  for t in test/reject/table_loop_*.rb; do [ -f "$t" ] && echo "refuse $t"; done
  for t in test/class_macro_*.rb test/define_method_*.rb; do
    [ -f "$t" ] || continue
    case " $(echo $MACRO_FORMS) " in *" $t "*) continue ;; esac
    echo "macro $t"
  done
  for t in test/reject/*macro*.rb; do [ -f "$t" ] && echo "refuse $t"; done
  for t in test/analysis-forms/declines/*.rb; do [ -f "$t" ] && echo "decline $t"; done
} | awk '{ printf "%06d %s\n", NR, $0 }' > "$out/list"
n=$(wc -l < "$out/list" | tr -d ' ')

# each program's lines go to its own file (the jobs' lines must not
# interleave) and its status to another
xargs -P "$JOBS" -L 1 sh -c '
  bash "$0" --one "$1" "$3" "$4" > "$2/$5.out" 2>&1; echo $? > "$2/$5.rc"
' "$ROOT/tools/analysis_forms_check.sh" "$SP" "$out" < <(awk '{ print $2, $3, $1 }' "$out/list")
ok=1
while read -r i kind t; do
  [ -f "$out/$i.out" ] && cat "$out/$i.out"
  [ "$(cat "$out/$i.rc" 2>/dev/null)" = 0 ] || ok=0
done < "$out/list"

if [ $ok = 1 ]; then echo "analysis-forms-test: pass ($n programs)"; exit 0; fi
exit 1
