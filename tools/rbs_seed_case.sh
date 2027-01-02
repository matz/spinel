#!/bin/sh
# Per-case runner for `make rbs-seed-test` (build/rbs-seed-results/%.res).
# Usage: sh tools/rbs_seed_case.sh <case_name> <result_file>

CASE_NAME="$1"
OUT_FILE="$2"
SPINEL="${SPINEL:-bin/spinel}"
CC="${CC:-cc}"
CURDIR="${CURDIR:-$(pwd)}"
SP_RT_LIB="${SP_RT_LIB:-lib/libspinel_rt.a}"
RBS_SEED_STRICT="${RBS_SEED_STRICT--Werror=incompatible-pointer-types}"
LDFLAGS="${LDFLAGS:-}"
PLATFORM_LIBS="${PLATFORM_LIBS:-}"
TIMEOUT60="${TIMEOUT60:-build/spinel-timeout 60}"
TEST_HOST_OS="${TEST_HOST_OS:-$(uname -s)}"
case "$SPINEL" in
  /*|[A-Za-z]:/*) SPINEL_ABS="$SPINEL" ;;
  *)              SPINEL_ABS="${CURDIR}/$SPINEL" ;;
esac
TMPBASE="${TMPDIR:-/tmp}"
TMPBASE="${TMPBASE%/}"

out_dir=$(dirname "$OUT_FILE")
[ -d "$out_dir" ] || mkdir -p "$out_dir" || exit 1
tmp=$(mktemp -d "${TMPBASE}/spinel-rbsseed.XXXXXX") || exit 1
trap 'rm -rf "$tmp"' EXIT
trap 'rm -rf "$tmp"; trap - EXIT; exit 130' INT
trap 'rm -rf "$tmp"; trap - EXIT; exit 143' TERM
ok=1
{ case "$CASE_NAME" in
renarrow_reset_return_only)
calls=$("$SPINEL" test/rbs-seed/renarrow_reset_return_only.rb --rbs test/rbs-seed/sig --timing -c --no-line-map -o "$tmp/rro.c" 2>&1 | sed -n 's/^spinel-timing: pass=infer_param_types ms=[0-9.]* calls=\([0-9]*\).*/\1/p');
case "$calls" in ''|*[!0-9]*) echo "rbs-seed-test: FAIL (no infer_param_types call count for renarrow_reset_return_only)"; ok=0;;
  *) [ "$calls" -lt 32 ] || { echo "rbs-seed-test: FAIL (the re-narrow loop ran $calls binds: with only a return reset, its re-derivation kept the no-change exit from firing)"; ok=0; };;
esac;
;;
time_unknown_method_seeded_return)
"$SPINEL" test/rbs-seed/time_unknown_method_seeded_return.rb --rbs test/rbs-seed/sig --defer-refusals -o "$tmp/tums" >"$tmp/tums.err" 2>&1 &&
  "$tmp/tums" > "$tmp/tums.out" 2>/dev/null && cmp -s "$tmp/tums.out" test/rbs-seed/time_unknown_method_seeded_return.expected || { echo "rbs-seed-test: FAIL (a Time method nothing defines contradicted a seeded return)"; sed -n 1,3p "$tmp/tums.err"; ok=0; };
;;
promote_int_table_seed)
"$SPINEL" test/rbs-seed/promote_int_table_seed.rb --rbs test/rbs-seed/sig --int-overflow=promote -o "$tmp/pits" >"$tmp/pits.err" 2>&1 &&
  "$tmp/pits" > "$tmp/pits.out" 2>/dev/null && cmp -s "$tmp/pits.out" test/rbs-seed/promote_int_table_seed.expected || { echo "rbs-seed-test: FAIL (an Array[Array[Integer]] ivar seed under --int-overflow=promote, its rows holding boxed Integers)"; sed -n 1,3p "$tmp/pits.err"; ok=0; };
;;
attr_writer_poly_value)
"$SPINEL" test/rbs-seed/attr_writer_poly_value.rb --rbs test/rbs-seed/sig -o "$tmp/awp" >/dev/null 2>&1 &&
  "$tmp/awp" > "$tmp/awp.out" 2>/dev/null && cmp -s "$tmp/awp.out" test/rbs-seed/attr_writer_poly_value.expected || { echo "rbs-seed-test: FAIL (#4856 a boxed value into an --rbs Integer attr as a method's value)"; ok=0; };
;;
seed_param_through_untyped)
if "$SPINEL" test/rbs-seed/seed_param_through_untyped.rb --rbs test/rbs-seed/sig -o "$tmp/sptu" >/dev/null 2>"$tmp/sptu.err"; then
  echo "rbs-seed-test: FAIL (#10681 a String through untyped parameters into an Array[String] one compiled)"; ok=0;
else
  grep -q 'parameter value of as_array is declared Array\[String\] but this call passes String' "$tmp/sptu.err" &&
  grep -q 'The value is parameter value of wrap, which every call of wrap hands a String' "$tmp/sptu.err" ||
  { echo "rbs-seed-test: FAIL (#10681 the refusal of a String through untyped parameters)"; sed -n 1,4p "$tmp/sptu.err"; ok=0; };
fi;
;;
widen_aliased_container_refuse)
if "$SPINEL" test/rbs-seed/widen_aliased_container_refuse.rb --rbs test/rbs-seed/sig -o "$tmp/wacr" >/dev/null 2>"$tmp/wacr.err"; then
  echo "rbs-seed-test: FAIL (aliased container widening compiled instead of refusing)"; ok=0;
else
  SP_COLLECT_ERRORS=1 "$SPINEL" test/rbs-seed/widen_aliased_container_refuse.rb --rbs test/rbs-seed/sig -c -o "$tmp/wacr.c" >/dev/null 2>"$tmp/wacr.all";
  [ "$(grep -c 'a parameter default given a Array, which no conversion keeps in its sp_PolyArray \* slot' "$tmp/wacr.all")" = 2 ] &&
  [ "$(grep -c 'a parameter default given a Hash, which no conversion keeps in its sp_StrPolyHash \* slot' "$tmp/wacr.all")" = 3 ] &&
  grep -q 'an instance variable write given a Hash, which no conversion keeps in its sp_StrPolyHash \* slot' "$tmp/wacr.all" ||
  { echo "rbs-seed-test: FAIL (expected all 6 aliased/recursive container widening refusals)"; cat "$tmp/wacr.all"; ok=0; };
fi;
;;
dyn_send_arm_seed_contradiction)
"$SPINEL" test/rbs-seed/dyn_send_arm_seed_contradiction.rb --rbs test/rbs-seed/sig -o "$tmp/dasc" >/dev/null 2>&1 &&
  "$tmp/dasc" > "$tmp/dasc.out" 2>/dev/null && cmp -s "$tmp/dasc.out" test/rbs-seed/dyn_send_arm_seed_contradiction.expected || { echo "rbs-seed-test: FAIL (#6672 a runtime-name send arm contradicting a seeded parameter: refused, or did not raise TypeError when chosen)"; ok=0; };
;;
dyn_send_attr_writer_seed_contradiction)
"$SPINEL" test/rbs-seed/dyn_send_attr_writer_seed_contradiction.rb --rbs test/rbs-seed/sig -o "$tmp/dawc" >/dev/null 2>&1 &&
  "$tmp/dawc" > "$tmp/dawc.out" 2>/dev/null && cmp -s "$tmp/dawc.out" test/rbs-seed/dyn_send_attr_writer_seed_contradiction.expected || { echo "rbs-seed-test: FAIL (a runtime-name send arm of an attr writer contradicting the seeded ivar: did not build, or did not raise TypeError when chosen)"; ok=0; };
;;
sym_hash_seed_boxed_values)
"$SPINEL" test/rbs-seed/sym_hash_seed_boxed_values.rb --rbs test/rbs-seed/sig --emit-types -o "$tmp/shsb.json" >/dev/null 2>&1 || { echo "rbs-seed-test: FAIL (--emit-types on sym_hash_seed_boxed_values)"; ok=0; };
grep -E -q '"line":10,"col":4,[^}]*"sym_poly_hash"' "$tmp/shsb.json" || { echo "rbs-seed-test: FAIL (a Hash[Symbol, Integer] ivar seed did not reach the analyzer: the slot is not sym_poly_hash)"; ok=0; };
grep -E -q '"line":22,"col":12,[^}]*"sym_poly_hash"' "$tmp/shsb.json" || { echo "rbs-seed-test: FAIL (a Hash[Symbol, Integer] parameter seed did not reach the analyzer)"; ok=0; };
grep -E -q '"line":28,"col":12,[^}]*"sym_poly_hash"' "$tmp/shsb.json" || { echo "rbs-seed-test: FAIL (a Hash[Symbol, String] parameter seed did not reach the analyzer)"; ok=0; };
;;
seed_ret_instance_for_class)
"$SPINEL" test/rbs-seed/seed_ret_instance_for_class.rb --rbs test/rbs-seed/sig -o "$tmp/sric" >/dev/null 2>"$tmp/sric.err" &&
  "$tmp/sric" > "$tmp/sric.out" 2>/dev/null && cmp -s "$tmp/sric.out" test/rbs-seed/seed_ret_instance_for_class.expected || { echo "rbs-seed-test: FAIL (an instance return seed on a method returning the class itself)"; ok=0; };
[ "$(grep -c 'returns the class itself' "$tmp/sric.err")" = 2 ] || { echo "rbs-seed-test: FAIL (an instance return seed contradicting a class-valued body was not reported)"; ok=0; };
;;
seed_ret_singleton_union)
"$SPINEL" test/rbs-seed/seed_ret_singleton_union.rb --rbs test/rbs-seed/sig -o "$tmp/srsu" >/dev/null 2>"$tmp/srsu.err" &&
  "$tmp/srsu" > "$tmp/srsu.out" 2>/dev/null && cmp -s "$tmp/srsu.out" test/rbs-seed/seed_ret_singleton_union.expected || { echo "rbs-seed-test: FAIL (a singleton(...) return seed)"; ok=0; };
if grep -q 'returns the class itself' "$tmp/srsu.err"; then echo "rbs-seed-test: FAIL (a singleton(...) union return was reported as declaring an instance, #5036)"; ok=0; fi;
;;
hash_or_write_index_setter)
"$SPINEL" test/rbs-seed/hash_or_write_index_setter.rb --rbs test/rbs-seed/sig -o "$tmp/hos" >/dev/null 2>&1 &&
  "$tmp/hos" > "$tmp/hos.out" 2>/dev/null && cmp -s "$tmp/hos.out" test/rbs-seed/hash_or_write_index_setter.expected || { echo "rbs-seed-test: FAIL (#4889 an index write into (@h ||= {}) bound a user []=)"; ok=0; };
;;
poly_aset_strbuf_int_arm)
"$SPINEL" test/rbs-seed/poly_aset_strbuf_int_arm.rb --rbs test/rbs-seed/sig -o "$tmp/pas" >/dev/null 2>&1 &&
  "$tmp/pas" > "$tmp/pas.out" 2>/dev/null && cmp -s "$tmp/pas.out" test/rbs-seed/poly_aset_strbuf_int_arm.expected || { echo "rbs-seed-test: FAIL (#4929 a poly []= handed a String to an Integer-seeded arm)"; ok=0; };
;;
bare_call_override_unify)
"$SPINEL" test/rbs-seed/bare_call_override_unify.rb --rbs test/rbs-seed/sig -o "$tmp/bco" >/dev/null 2>&1 &&
  "$tmp/bco" > "$tmp/bco.out" 2>/dev/null && cmp -s "$tmp/bco.out" test/rbs-seed/bare_call_override_unify.expected || { echo "rbs-seed-test: FAIL (#4600 bare call to an overridden method under a declared return)"; ok=0; };
;;
declared_param_reassigned_poly)
"$SPINEL" test/rbs-seed/declared_param_reassigned_poly.rb --rbs test/rbs-seed/sig -o "$tmp/dpr" >/dev/null 2>&1 &&
  "$tmp/dpr" > "$tmp/dpr.out" 2>/dev/null && cmp -s "$tmp/dpr.out" test/rbs-seed/declared_param_reassigned_poly.expected || { echo "rbs-seed-test: FAIL (#4640 a declared parameter reassigned from a poly value)"; ok=0; };
;;
kw_nil_from_poly_hash)
"$SPINEL" test/rbs-seed/kw_nil_from_poly_hash.rb --rbs test/rbs-seed/sig -o "$tmp/knp" >/dev/null 2>&1 &&
  "$tmp/knp" > "$tmp/knp.out" 2>/dev/null && cmp -s "$tmp/knp.out" test/rbs-seed/kw_nil_from_poly_hash.expected || { echo "rbs-seed-test: FAIL (#5967 a nil keyword read out of a boxed ** into an --rbs Integer? or Float? parameter)"; ok=0; };
;;
inherited_class_keeps_narrowed_ivar)
"$SPINEL" test/rbs-seed/inherited_class_keeps_narrowed_ivar.rb --rbs test/rbs-seed/sig -o "$tmp/ick" >/dev/null 2>&1 &&
  "$tmp/ick" > "$tmp/ick.out" 2>/dev/null && cmp -s "$tmp/ick.out" test/rbs-seed/inherited_class_keeps_narrowed_ivar.expected || { echo "rbs-seed-test: FAIL (#4642 a subclass's narrowed ivar loses its pin in the layout rebuild)"; ok=0; };
;;
nested_ivar)
"$SPINEL" test/rbs-seed/nested_ivar.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/out.c" 2>/dev/null;
grep -Eq 'sp_String[[:space:]]*\*[[:space:]]*iv_label' "$tmp/out.c" || { echo "rbs-seed-test: FAIL (#1417: module-nested-class seed not applied)"; ok=0; };
if grep -Eq 'sp_RbVal[[:space:]]+iv_label' "$tmp/out.c"; then echo "rbs-seed-test: FAIL (#1417: ivar stayed poly)"; ok=0; fi;
$CC -fsyntax-only -Ilib "$tmp/out.c" 2>/dev/null || { echo "rbs-seed-test: FAIL (nested_ivar C invalid)"; ok=0; };
;;
seed_unknown_class_warns)
"$SPINEL" test/rbs-seed/seed_unknown_class_warns.rb --rbs test/rbs-seed/sig -o "$tmp/suc" 2>"$tmp/suc.err" >/dev/null;
grep -q 'warning: --rbs: Lane::Probe @bus: Bus names no class of the program; the seed is ignored' "$tmp/suc.err" || { echo "rbs-seed-test: FAIL (an ivar seed naming no class was dropped without a warning)"; ok=0; };
grep -q 'warning: --rbs: Lane::Probe#poke: Bus names no class of the program; the seed is ignored' "$tmp/suc.err" || { echo "rbs-seed-test: FAIL (a parameter seed naming no class was dropped without a warning)"; ok=0; };
[ "$(grep -c 'names no class' "$tmp/suc.err")" = 2 ] || { echo "rbs-seed-test: FAIL (a seed naming a builtin or a known class warned)"; sed -n 1,4p "$tmp/suc.err"; ok=0; };
"$tmp/suc" > "$tmp/suc.out" 2>/dev/null && cmp -s "$tmp/suc.out" test/rbs-seed/seed_unknown_class_warns.expected || { echo "rbs-seed-test: FAIL (seed_unknown_class_warns output mismatch)"; ok=0; };
;;
nested_array_ivar)
"$SPINEL" test/rbs-seed/nested_array_ivar.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/nai.c" 2>"$tmp/nai.err";
grep -Eq 'sp_PtrArray[[:space:]]+\*[[:space:]]*iv_ints' "$tmp/nai.c" || { echo "rbs-seed-test: FAIL (Array[Array[Integer]] seed did not reach the table)"; ok=0; };
grep -Eq 'sp_PtrArray[[:space:]]+\*[[:space:]]*iv_flts' "$tmp/nai.c" || { echo "rbs-seed-test: FAIL (Array[Array[Float]] seed did not reach the table)"; ok=0; };
if grep -q 'warning: --rbs' "$tmp/nai.err"; then echo "rbs-seed-test: FAIL (honoured nested seed still warned)"; sed -n 1,2p "$tmp/nai.err"; ok=0; fi;
if "$SPINEL" test/rbs-seed/nested_array_ivar.rb --rbs test/rbs-seed/sig -o "$tmp/nai" 2>/dev/null; then
  if "$tmp/nai" > "$tmp/nai.out" 2>/dev/null; then
    cmp -s "$tmp/nai.out" test/rbs-seed/nested_array_ivar.expected ||
      { echo "rbs-seed-test: FAIL (nested array seed output mismatch)"; diff -u test/rbs-seed/nested_array_ivar.expected "$tmp/nai.out" || true; ok=0; };
  else echo "rbs-seed-test: FAIL (nested array seed binary exited non-zero)"; ok=0; fi;
else echo "rbs-seed-test: FAIL (nested array seed binary did not build)"; ok=0; fi;
;;
nested_seed_row_reaches_extension)
if "$SPINEL" test/rbs-seed/nested_seed_row_reaches_extension.rb --rbs test/rbs-seed/sig -o "$tmp/nsre" >"$tmp/nsre.err" 2>&1 &&
   "$tmp/nsre" > "$tmp/nsre.out" 2>/dev/null && cmp -s "$tmp/nsre.out" test/rbs-seed/nested_seed_row_reaches_extension.expected; then
  ! grep -q 'did not converge' "$tmp/nsre.err" || { echo "rbs-seed-test: FAIL (a seeded table's row that may reach a C extension was widened and typed again every round)"; ok=0; };
else echo "rbs-seed-test: FAIL (nested_seed_row_reaches_extension did not build or printed other output)"; sed -n 1,5p "$tmp/nsre.err"; ok=0; fi;
;;
nested_array_empty_rows)
"$SPINEL" test/rbs-seed/nested_array_empty_rows.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/ner.c" 2>"$tmp/ner.err";
for iv in iv_a iv_b iv_c iv_d; do grep -Eq "sp_PtrArray[[:space:]]+\*[[:space:]]*$iv" "$tmp/ner.c" || { echo "rbs-seed-test: FAIL (#4484: nested seed did not supply the row kind for $iv)"; ok=0; }; done;
if grep -q 'warning: --rbs' "$tmp/ner.err"; then echo "rbs-seed-test: FAIL (#4484: empty-row table still warned)"; sed -n 1,2p "$tmp/ner.err"; ok=0; fi;
if "$SPINEL" test/rbs-seed/nested_array_empty_rows.rb --rbs test/rbs-seed/sig -o "$tmp/ner" 2>/dev/null; then
  if "$tmp/ner" > "$tmp/ner.out" 2>/dev/null; then
    cmp -s "$tmp/ner.out" test/rbs-seed/nested_array_empty_rows.expected ||
      { echo "rbs-seed-test: FAIL (#4484: empty-row table output mismatch)"; diff -u test/rbs-seed/nested_array_empty_rows.expected "$tmp/ner.out" || true; ok=0; };
  else echo "rbs-seed-test: FAIL (#4484: empty-row table binary exited non-zero)"; ok=0; fi;
else echo "rbs-seed-test: FAIL (#4484: empty-row table binary did not build)"; ok=0; fi;
;;
nested_array_seed_conflict)
if "$SPINEL" test/rbs-seed/nested_array_seed_conflict.rb --rbs test/rbs-seed/sig -o "$tmp/nsc" >"$tmp/nsc.err" 2>&1; then
  echo "rbs-seed-test: FAIL (#4484: a nested seed against rows of the other kind was not refused)"; ok=0;
elif ! grep -q 'seed contradicted' "$tmp/nsc.err"; then
  echo "rbs-seed-test: FAIL (#4484: nested seed conflict refused for another reason)"; sed -n 1,2p "$tmp/nsc.err"; ok=0; fi;
;;
nested_array_seed_conflict_computed_set)
if "$SPINEL" test/rbs-seed/nested_array_seed_conflict_computed_set.rb --rbs test/rbs-seed/sig -o "$tmp/nscc" >"$tmp/nscc.err" 2>&1; then
  echo "rbs-seed-test: FAIL (a nested seed against rows of the other kind in a class a computed instance_variable_set reaches was not refused)"; ok=0;
elif ! grep -q 'seed contradicted' "$tmp/nscc.err"; then
  echo "rbs-seed-test: FAIL (nested seed conflict with a computed instance_variable_set refused for another reason)"; sed -n 1,2p "$tmp/nscc.err"; ok=0; fi;
;;
nested_array_seed_conflict_insert)
if "$SPINEL" test/rbs-seed/nested_array_seed_conflict_insert.rb --rbs test/rbs-seed/sig -o "$tmp/nsci" >"$tmp/nsci.err" 2>&1; then
  echo "rbs-seed-test: FAIL (an Integer row inserted into an Array[Array[Float]] seed was not refused)"; ok=0;
elif ! grep -q 'seed contradicted' "$tmp/nsci.err"; then
  echo "rbs-seed-test: FAIL (the row inserted against a nested seed was refused for another reason)"; sed -n 1,2p "$tmp/nsci.err"; ok=0; fi;
;;
boxed_row_then_conflict)
if "$SPINEL" test/rbs-seed/boxed_row_then_conflict.rb --rbs test/rbs-seed/sig -o "$tmp/brc" >"$tmp/brc.err" 2>&1; then
  echo "rbs-seed-test: FAIL (an Integer row and a Float row after a boxed row met an Array[Array[Integer]] seed and were not refused)"; ok=0;
elif ! grep -q 'seed contradicted' "$tmp/brc.err"; then
  echo "rbs-seed-test: FAIL (the rows after a boxed row refused for another reason)"; sed -n 1,2p "$tmp/brc.err"; ok=0; fi;
;;
boxed_param_then_conflict)
if "$SPINEL" test/rbs-seed/boxed_param_then_conflict.rb --rbs test/rbs-seed/sig -o "$tmp/bpc" >"$tmp/bpc.err" 2>&1; then
  echo "rbs-seed-test: FAIL (a Float row after a boxed parameter met an Array[Array[Integer]] seed and was not refused)"; ok=0;
elif ! grep -q 'seed contradicted' "$tmp/bpc.err"; then
  echo "rbs-seed-test: FAIL (the row after a boxed parameter refused for another reason)"; sed -n 1,2p "$tmp/bpc.err"; ok=0; fi;
;;
seeded_param_behind_version_entry)
"$SPINEL" test/rbs-seed/seeded_param_behind_version_entry.rb --rbs test/rbs-seed/sig -o "$tmp/spve" >"$tmp/spve.err" 2>&1 &&
  "$tmp/spve" > "$tmp/spve.out" 2>/dev/null && cmp -s "$tmp/spve.out" test/rbs-seed/seeded_param_behind_version_entry.expected ||
  { echo "rbs-seed-test: FAIL (a declared Array parameter behind a version entry was widened for a C extension, and its caller's Array refused)"; sed -n 1,5p "$tmp/spve.err"; ok=0; };
;;
nested_array_literal_rows_conflict)
if "$SPINEL" test/rbs-seed/nested_array_literal_rows_conflict.rb --rbs test/rbs-seed/sig -o "$tmp/nlrc" >"$tmp/nlrc.err" 2>&1; then
  echo "rbs-seed-test: FAIL (the literal rows of a nested seed took a String and were not refused)"; ok=0;
elif ! grep -q 'an Array push given a String' "$tmp/nlrc.err" || grep -q 'did not converge' "$tmp/nlrc.err"; then
  echo "rbs-seed-test: FAIL (literal rows against a nested seed refused for another reason)"; sed -n 1,2p "$tmp/nlrc.err"; ok=0; fi;
;;
boundary)
"$SPINEL" test/rbs-seed/boundary.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/b.c" 2>/dev/null;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/b.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/b" 2>"$tmp/b.err"; then
  "$tmp/b" > "$tmp/b.out" 2>/dev/null;
  cmp -s "$tmp/b.out" test/rbs-seed/boundary.expected || { echo "rbs-seed-test: FAIL (#1417 boundary output mismatch)"; diff -u test/rbs-seed/boundary.expected "$tmp/b.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (#1417 boundary coercion C did not compile)"; ok=0; fi;
;;
module_clone_divergent)
"$SPINEL" test/rbs-seed/module_clone_divergent.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/mc.c" 2>/dev/null;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/mc.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/mc" 2>"$tmp/mc.err"; then
  "$tmp/mc" > "$tmp/mc.out" 2>/dev/null;
  cmp -s "$tmp/mc.out" test/rbs-seed/module_clone_divergent.expected || { echo "rbs-seed-test: FAIL (#2008 module-clone divergent-hash output mismatch)"; diff -u test/rbs-seed/module_clone_divergent.expected "$tmp/mc.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (#2008 module-clone divergent-hash C did not compile)"; ok=0; fi;
;;
nilable_return)
"$SPINEL" test/rbs-seed/nilable_return.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/nr.c" 2>/dev/null;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/nr.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/nr" 2>"$tmp/nr.err"; then
  "$tmp/nr" > "$tmp/nr.out" 2>/dev/null;
  cmp -s "$tmp/nr.out" test/rbs-seed/nilable_return.expected || { echo "rbs-seed-test: FAIL (#4250 nilable seed erased the nil arm)"; diff -u test/rbs-seed/nilable_return.expected "$tmp/nr.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (#4250 nilable_return C did not compile)"; ok=0; fi;
;;
boxed_key_hash_seed)
"$SPINEL" test/rbs-seed/boxed_key_hash_seed.rb --rbs test/rbs-seed/sig -o "$tmp/bkh" >/dev/null 2>"$tmp/bkh.err" &&
  "$tmp/bkh" > "$tmp/bkh.out" 2>/dev/null && cmp -s "$tmp/bkh.out" test/rbs-seed/boxed_key_hash_seed.expected &&
  SPINEL_GC_STRESS=1 "$tmp/bkh" > "$tmp/bkh.gc" 2>/dev/null && cmp -s "$tmp/bkh.gc" test/rbs-seed/boxed_key_hash_seed.expected || { echo "rbs-seed-test: FAIL (an --rbs Hash[String, Integer] slot given a Hash with a boxed key: refused, or not the caller's Hash)"; sed -n 1,5p "$tmp/bkh.err"; ok=0; };
rm -f "$tmp/bkh";
;;
hash_nil_tail_seed)
"$SPINEL" test/rbs-seed/hash_nil_tail_seed.rb --rbs test/rbs-seed/sig -o "$tmp/hnt" >/dev/null 2>"$tmp/hnt.err" &&
  "$tmp/hnt" > "$tmp/hnt.out" 2>/dev/null && cmp -s "$tmp/hnt.out" test/rbs-seed/hash_nil_tail_seed.expected &&
  SPINEL_GC_STRESS=1 "$tmp/hnt" > "$tmp/hnt.gc" 2>/dev/null && cmp -s "$tmp/hnt.gc" test/rbs-seed/hash_nil_tail_seed.expected || { echo "rbs-seed-test: FAIL (an --rbs '-> Hash[String, String]?' method answering its Hash beside a nil: refused, or its C does not build)"; sed -n 1,5p "$tmp/hnt.err"; ok=0; };
rm -f "$tmp/hnt";
;;
boxed_hash_into_sym_seed)
"$SPINEL" test/rbs-seed/boxed_hash_into_sym_seed.rb --rbs test/rbs-seed/sig -o "$tmp/bhs" >/dev/null 2>"$tmp/bhs.err" &&
  "$tmp/bhs" > "$tmp/bhs.out" 2>/dev/null && cmp -s "$tmp/bhs.out" test/rbs-seed/boxed_hash_into_sym_seed.expected &&
  SPINEL_GC_STRESS=1 "$tmp/bhs" > "$tmp/bhs.gc" 2>/dev/null && cmp -s "$tmp/bhs.gc" test/rbs-seed/boxed_hash_into_sym_seed.expected || { echo "rbs-seed-test: FAIL (an --rbs Hash[Symbol, untyped] slot given a box: refused, or not the caller's Hash)"; sed -n 1,5p "$tmp/bhs.err"; ok=0; };
rm -f "$tmp/bhs";
;;
boxed_key_hash_return_paths)
"$SPINEL" test/rbs-seed/boxed_key_hash_return_paths.rb --rbs test/rbs-seed/sig -o "$tmp/bkr" >/dev/null 2>"$tmp/bkr.err" &&
  "$tmp/bkr" > "$tmp/bkr.out" 2>/dev/null && cmp -s "$tmp/bkr.out" test/rbs-seed/boxed_key_hash_return_paths.expected &&
  SPINEL_GC_STRESS=1 "$tmp/bkr" > "$tmp/bkr.gc" 2>/dev/null && cmp -s "$tmp/bkr.gc" test/rbs-seed/boxed_key_hash_return_paths.expected || { echo "rbs-seed-test: FAIL (an --rbs Hash[String, Integer] return with boxed keys on one of its paths: refused, or C that did not compile)"; sed -n 1,5p "$tmp/bkr.err"; ok=0; };
rm -f "$tmp/bkr";
;;
masgn_boxed_string_ivar)
"$SPINEL" test/rbs-seed/masgn_boxed_string_ivar.rb --rbs test/rbs-seed/sig -o "$tmp/mbs" >/dev/null 2>"$tmp/mbs.err" &&
  "$tmp/mbs" > "$tmp/mbs.out" 2>/dev/null && cmp -s "$tmp/mbs.out" test/rbs-seed/masgn_boxed_string_ivar.expected &&
  SPINEL_GC_STRESS=1 "$tmp/mbs" > "$tmp/mbs.gc" 2>/dev/null && cmp -s "$tmp/mbs.gc" test/rbs-seed/masgn_boxed_string_ivar.expected || { echo "rbs-seed-test: FAIL (a multiple assignment of a boxed String into --rbs String or String? ivars: C that did not compile, or the wrong value)"; sed -n 1,5p "$tmp/mbs.err"; ok=0; };
rm -f "$tmp/mbs";
;;
shared_rbs_string_return_refused)
"$SPINEL" test/rbs-seed/shared_rbs_string_return_refused.rb --rbs test/rbs-seed/sig -c --no-line-map -o "$tmp/srsf.c" >/dev/null 2>"$tmp/srsf.err" ||
  { echo "rbs-seed-test: FAIL (a seeded String method whose tail is the handle was refused)"; sed -n 1,3p "$tmp/srsf.err"; ok=0; };
;;
byref_string_param)
"$SPINEL" test/rbs-seed/byref_string_param.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/br.c" 2>/dev/null;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/br.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/br" 2>"$tmp/br.err"; then
  "$tmp/br" > "$tmp/br.out" 2>/dev/null;
  cmp -s "$tmp/br.out" test/rbs-seed/byref_string_param.expected || { echo "rbs-seed-test: FAIL (a String seed on a mutated param dropped the caller's appends)"; diff -u test/rbs-seed/byref_string_param.expected "$tmp/br.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (byref_string_param C did not compile)"; ok=0; fi;
;;
shared_handle_nonunique_callee)
"$SPINEL" test/rbs-seed/shared_handle_nonunique_callee.rb --rbs test/rbs-seed/sig -o "$tmp/shn" >/dev/null 2>&1 &&
  "$tmp/shn" > "$tmp/shn.out" 2>/dev/null && cmp -s "$tmp/shn.out" test/rbs-seed/shared_handle_nonunique_callee.expected || { echo "rbs-seed-test: FAIL (#6065 an untyped seed's handle lost at a callee whose name two modules define)"; ok=0; };
;;
colliding_class_pin)
"$SPINEL" test/rbs-seed/colliding_class_pin.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/cp.c" 2>/dev/null;
grep -Eq 'sp_String[[:space:]]*\*[[:space:]]*iv_rtag' "$tmp/cp.c" || { echo "rbs-seed-test: FAIL (collision-renamed class seed not applied)"; ok=0; };
grep -Eq 'sp_RbVal[[:space:]]+sp_Blue__Base_btag' "$tmp/cp.c" || { echo "rbs-seed-test: FAIL (poly union return seed not pinned)"; ok=0; };
grep -Eq 'sp_String[[:space:]]*\*[[:space:]]*iv_itag' "$tmp/cp.c" || { echo "rbs-seed-test: FAIL (seed for class nested in a renamed class not applied)"; ok=0; };
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/cp.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/cp" 2>"$tmp/cp.err"; then
  "$tmp/cp" > "$tmp/cp.out" 2>/dev/null;
  cmp -s "$tmp/cp.out" test/rbs-seed/colliding_class_pin.expected || { echo "rbs-seed-test: FAIL (colliding_class_pin output mismatch)"; diff -u test/rbs-seed/colliding_class_pin.expected "$tmp/cp.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (colliding_class_pin C did not compile)"; ok=0; fi;
;;
return_hash_variant)
"$SPINEL" test/rbs-seed/return_hash_variant.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/rh.c" 2>/dev/null;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/rh.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/rh" 2>"$tmp/rh.err"; then
  "$tmp/rh" > "$tmp/rh.out" 2>/dev/null;
  cmp -s "$tmp/rh.out" test/rbs-seed/return_hash_variant.expected || { echo "rbs-seed-test: FAIL (#4095 declared-return hash variant output mismatch)"; diff -u test/rbs-seed/return_hash_variant.expected "$tmp/rh.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (#4095 declared-return hash variant C did not compile)"; ok=0; fi;
;;
writer_poly_narrowing)
"$SPINEL" test/rbs-seed/writer_poly_narrowing.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/wp.c" 2>/dev/null;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/wp.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/wp" 2>"$tmp/wp.err"; then
  "$tmp/wp" > "$tmp/wp.out" 2>/dev/null;
  cmp -s "$tmp/wp.out" test/rbs-seed/writer_poly_narrowing.expected || { echo "rbs-seed-test: FAIL (#4093 attr-writer poly narrowing output mismatch)"; diff -u test/rbs-seed/writer_poly_narrowing.expected "$tmp/wp.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (#4093 attr-writer poly narrowing C did not compile)"; ok=0; fi;
;;
nilable_scalar_hash_key)
"$SPINEL" test/rbs-seed/nilable_scalar_hash_key.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/nk.c" 2>/dev/null;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/nk.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/nk" 2>"$tmp/nk.err"; then
  "$tmp/nk" > "$tmp/nk.out" 2>/dev/null;
  cmp -s "$tmp/nk.out" test/rbs-seed/nilable_scalar_hash_key.expected || { echo "rbs-seed-test: FAIL (a nilable scalar seed's nil is a different Hash key than a literal nil)"; diff -u test/rbs-seed/nilable_scalar_hash_key.expected "$tmp/nk.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (nilable_scalar_hash_key C did not compile)"; ok=0; fi;
;;
void_block_tail)
"$SPINEL" test/rbs-seed/void_block_tail.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/v.c" 2>/dev/null;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/v.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/v" 2>"$tmp/v.err"; then
  "$tmp/v" > "$tmp/v.out" 2>/dev/null;
  cmp -s "$tmp/v.out" test/rbs-seed/void_block_tail.expected || { echo "rbs-seed-test: FAIL (void block tail output mismatch)"; diff -u test/rbs-seed/void_block_tail.expected "$tmp/v.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (void-returning call as proc tail: C did not compile)"; ok=0; fi;
;;
map_untyped_poly)
"$SPINEL" test/rbs-seed/map_untyped_poly.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/mu.c" 2>/dev/null;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/mu.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/mu" 2>"$tmp/mu.err"; then
  "$tmp/mu" > "$tmp/mu.out" 2>/dev/null;
  cmp -s "$tmp/mu.out" test/rbs-seed/map_untyped_poly.expected || { echo "rbs-seed-test: FAIL (untyped map-into-poly output mismatch)"; diff -u test/rbs-seed/map_untyped_poly.expected "$tmp/mu.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (untyped map result boxed as sp_box_int: C did not compile)"; ok=0; fi;
;;
nilable_elem_array_return)
"$SPINEL" test/rbs-seed/nilable_elem_array_return.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/nea.c" 2>/dev/null;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/nea.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/nea" 2>"$tmp/nea.err"; then
  "$tmp/nea" > "$tmp/nea.out" 2>/dev/null;
  cmp -s "$tmp/nea.out" test/rbs-seed/nilable_elem_array_return.expected || { echo "rbs-seed-test: FAIL (an Array[Integer] seed CAST a poly array whose element inferred Integer?)"; diff -u test/rbs-seed/nilable_elem_array_return.expected "$tmp/nea.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (nilable_elem_array_return C did not compile)"; ok=0; fi;
;;
int_grows_bignum)
"$SPINEL" test/rbs-seed/int_grows_bignum.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/ig.c" 2>/dev/null;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/ig.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/ig" 2>"$tmp/ig.err"; then
  "$tmp/ig" > "$tmp/ig.out" 2>/dev/null;
  cmp -s "$tmp/ig.out" test/rbs-seed/int_grows_bignum.expected || { echo "rbs-seed-test: FAIL (an RBS Integer return truncated a bignum body)"; diff -u test/rbs-seed/int_grows_bignum.expected "$tmp/ig.out" | head -20; ok=0; };
else echo "rbs-seed-test: FAIL (int_grows_bignum C did not compile)"; ok=0; fi;
;;
capture_civ_array)
"$SPINEL" test/rbs-seed/capture_civ_array.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/cca.c" 2>/dev/null;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/cca.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/cca" 2>"$tmp/cca.err"; then
  "$tmp/cca" > "$tmp/cca.out" 2>/dev/null;
  cmp -s "$tmp/cca.out" test/rbs-seed/capture_civ_array.expected || { echo "rbs-seed-test: FAIL (#1827 typed-array return pin output mismatch)"; diff -u test/rbs-seed/capture_civ_array.expected "$tmp/cca.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (#1827 Array[String] return pin: C did not compile)"; ok=0; fi;
;;
memo_civ_hash)
"$SPINEL" test/rbs-seed/memo_civ_hash.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/mh.c" 2>/dev/null;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/mh.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/mh" 2>"$tmp/mh.err"; then
  "$tmp/mh" > "$tmp/mh.out" 2>/dev/null;
  cmp -s "$tmp/mh.out" test/rbs-seed/memo_civ_hash.expected || { echo "rbs-seed-test: FAIL (#3779 memoized class-ivar hash pin output mismatch)"; diff -u test/rbs-seed/memo_civ_hash.expected "$tmp/mh.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (#3779 memoized class-ivar hash pin: C did not compile)"; ok=0; fi;
;;
block_param_hash_widen)
"$SPINEL" test/rbs-seed/block_param_hash_widen.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/bw.c" 2>/dev/null;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/bw.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/bw" 2>"$tmp/bw.err"; then
  "$tmp/bw" > "$tmp/bw.out" 2>/dev/null;
  cmp -s "$tmp/bw.out" test/rbs-seed/block_param_hash_widen.expected || { echo "rbs-seed-test: FAIL (#4100 block param over an untyped receiver widened the hash it writes into)"; diff -u test/rbs-seed/block_param_hash_widen.expected "$tmp/bw.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (#4100 widened block param: C did not compile)"; ok=0; fi;
;;
settle_drop_keeps_unrelated_pins)
"$SPINEL" test/rbs-seed/settle_drop_keeps_unrelated_pins.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/sdk.c" 2>/dev/null;
grep -q 'sp_SdkColumnSet_add(sp_SdkColumnSet \* *self, sp_FloatArray \* lv_col_tr' "$tmp/sdk.c" || { echo "rbs-seed-test: FAIL (a parameter seed dropped on the settled types boxed an unrelated method's parameters)"; ok=0; };
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/sdk.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/sdk" 2>"$tmp/sdk.err"; then
  "$tmp/sdk" > "$tmp/sdk.out" 2>/dev/null &&
    cmp -s "$tmp/sdk.out" test/rbs-seed/settle_drop_keeps_unrelated_pins.expected || { echo "rbs-seed-test: FAIL (settle_drop_keeps_unrelated_pins failed or output differs from CRuby)"; ok=0; };
else echo "rbs-seed-test: FAIL (settle_drop_keeps_unrelated_pins: C did not compile)"; ok=0; fi;
;;
array_ret_ivar_seed_transient_box)
"$SPINEL" test/rbs-seed/array_ret_ivar_seed_transient_box.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/rst.c" 2>/dev/null;
grep -q 'sp_IntArray \* sp_SeedBoxRetPlan_row(' "$tmp/rst.c" || { echo "rbs-seed-test: FAIL (an Array return seed gave way to a box that settled as its own form)"; ok=0; };
grep -q 'sp_IntArray \* iv_last;' "$tmp/rst.c" || { echo "rbs-seed-test: FAIL (an Array ivar pin gave way to a box that settled as its own form)"; ok=0; };
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/rst.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/rst" 2>"$tmp/rst.err"; then
  "$tmp/rst" > "$tmp/rst.out" 2>/dev/null &&
    cmp -s "$tmp/rst.out" test/rbs-seed/array_ret_ivar_seed_transient_box.expected || { echo "rbs-seed-test: FAIL (array_ret_ivar_seed_transient_box failed or output differs from CRuby)"; ok=0; };
else echo "rbs-seed-test: FAIL (array_ret_ivar_seed_transient_box: C did not compile)"; ok=0; fi;
;;
array_param_seed_transient_box)
"$SPINEL" test/rbs-seed/array_param_seed_transient_box.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/pst.c" 2>/dev/null;
grep -q 'sp_SeedBoxPair_s_combine(sp_IntArray \* lv_ci, sp_IntArray \* lv_cj)' "$tmp/pst.c" || { echo "rbs-seed-test: FAIL (an Array parameter seed gave way to a box that settled as its own form)"; ok=0; };
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/pst.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/pst" 2>"$tmp/pst.err"; then
  "$tmp/pst" > "$tmp/pst.out" 2>/dev/null &&
    cmp -s "$tmp/pst.out" test/rbs-seed/array_param_seed_transient_box.expected || { echo "rbs-seed-test: FAIL (array_param_seed_transient_box failed or output differs from CRuby)"; ok=0; };
else echo "rbs-seed-test: FAIL (array_param_seed_transient_box: C did not compile)"; ok=0; fi;
;;
hash_kind_arg_boundary)
"$SPINEL" test/rbs-seed/hash_kind_arg_boundary.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/hk.c" 2>/dev/null;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/hk.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/hk" 2>"$tmp/hk.err"; then
  "$tmp/hk" > "$tmp/hk.out" 2>/dev/null;
  cmp -s "$tmp/hk.out" test/rbs-seed/hash_kind_arg_boundary.expected || { echo "rbs-seed-test: FAIL (#3994 hash-kind argument boundary output mismatch)"; diff -u test/rbs-seed/hash_kind_arg_boundary.expected "$tmp/hk.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (#3994 hash-kind argument boundary: C did not compile)"; ok=0; fi;
;;
strbuf_ivar_write_value)
"$SPINEL" test/rbs-seed/strbuf_ivar_write_value.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/sw.c" 2>/dev/null;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/sw.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/sw" 2>"$tmp/sw.err"; then
  "$tmp/sw" > "$tmp/sw.out" 2>/dev/null;
  cmp -s "$tmp/sw.out" test/rbs-seed/strbuf_ivar_write_value.expected || { echo "rbs-seed-test: FAIL (#3993 strbuf ivar write-value output mismatch)"; diff -u test/rbs-seed/strbuf_ivar_write_value.expected "$tmp/sw.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (#3993 strbuf ivar write in value position: C did not compile)"; ok=0; fi;
;;
poly_array_ivar)
"$SPINEL" test/rbs-seed/poly_array_ivar.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/pa.c" 2>/dev/null;
grep -Eq 'sp_PolyArray[[:space:]]*\*[[:space:]]*iv_kids' "$tmp/pa.c" || { echo "rbs-seed-test: FAIL (poly_array ivar seed dropped)"; ok=0; };
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/pa.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/pa" 2>"$tmp/pa.err"; then
  "$tmp/pa" > "$tmp/pa.out" 2>/dev/null;
  cmp -s "$tmp/pa.out" test/rbs-seed/poly_array_ivar.expected || { echo "rbs-seed-test: FAIL (poly_array ivar output mismatch)"; ok=0; };
else echo "rbs-seed-test: FAIL (poly_array ivar: C did not compile)"; ok=0; fi;
;;
pinned_container)
"$SPINEL" test/rbs-seed/pinned_container.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/pc.c" 2>/dev/null;
grep -Eq 'sp_PolyArray[[:space:]]*\*[[:space:]]*iv_kids' "$tmp/pc.c" || { echo "rbs-seed-test: FAIL (ivar seed pin lost to fixpoint inference)"; ok=0; };
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/pc.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/pc" 2>"$tmp/pc.err"; then
  "$tmp/pc" > "$tmp/pc.out" 2>/dev/null;
  cmp -s "$tmp/pc.out" test/rbs-seed/pinned_container.expected || { echo "rbs-seed-test: FAIL (pinned container output mismatch)"; diff -u test/rbs-seed/pinned_container.expected "$tmp/pc.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (pinned container: C did not compile)"; ok=0; fi;
;;
nilable_arg_group_by)
"$SPINEL" test/rbs-seed/nilable_arg_group_by.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/gb.c" 2>/dev/null;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/gb.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/gb" 2>"$tmp/gb.err"; then
  "$tmp/gb" > "$tmp/gb.out" 2>/dev/null;
  cmp -s "$tmp/gb.out" test/rbs-seed/nilable_arg_group_by.expected || { echo "rbs-seed-test: FAIL (#2438 nilable-arg group_by output mismatch)"; diff -u test/rbs-seed/nilable_arg_group_by.expected "$tmp/gb.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (#2438 nilable-arg group_by: C did not compile)"; ok=0; fi;
;;
inherited_pin_conflict)
"$SPINEL" test/rbs-seed/inherited_pin_conflict.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/ipc.c" 2>"$tmp/ipc.warn";
grep -q "ivar pin @id dropped on Thing" "$tmp/ipc.warn" || { echo "rbs-seed-test: FAIL (#1871 conflicting inherited pin didn't warn)"; ok=0; };
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/ipc.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/ipc" 2>"$tmp/ipc.err"; then
  "$tmp/ipc" > "$tmp/ipc.out" 2>/dev/null;
  cmp -s "$tmp/ipc.out" test/rbs-seed/inherited_pin_conflict.expected || { echo "rbs-seed-test: FAIL (#1871 inherited-pin output mismatch)"; diff -u test/rbs-seed/inherited_pin_conflict.expected "$tmp/ipc.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (#1871 inherited pin conflict: C did not compile)"; ok=0; fi;
;;
override_family_ret)
"$SPINEL" test/rbs-seed/override_family_ret.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/ofr.c" 2>/dev/null;
$CC -fsyntax-only -Ilib "$tmp/ofr.c" 2>/dev/null || { echo "rbs-seed-test: FAIL (#3203 override-family return seed split decl/call-site repr)"; ok=0; };
;;
untyped_array_ret)
"$SPINEL" test/rbs-seed/untyped_array_ret.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/ua.c" 2>/dev/null;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/ua.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/ua" 2>"$tmp/ua.err"; then
  "$tmp/ua" > "$tmp/ua.out" 2>/dev/null;
  cmp -s "$tmp/ua.out" test/rbs-seed/untyped_array_ret.expected || { echo "rbs-seed-test: FAIL (#3279 untyped-array return output mismatch)"; diff -u test/rbs-seed/untyped_array_ret.expected "$tmp/ua.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (#3279 untyped-array return: C did not compile)"; ok=0; fi;
;;
yield_union_hash_obj)
"$SPINEL" test/rbs-seed/yield_union_hash_obj.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/yu.c" 2>/dev/null;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/yu.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/yu" 2>"$tmp/yu.err"; then
  "$tmp/yu" > "$tmp/yu.out" 2>/dev/null;
  cmp -s "$tmp/yu.out" test/rbs-seed/yield_union_hash_obj.expected || { echo "rbs-seed-test: FAIL (#3278 yield-union output mismatch)"; diff -u test/rbs-seed/yield_union_hash_obj.expected "$tmp/yu.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (#3278 yield-union: C did not compile)"; ok=0; fi;
;;
nilable_scalar_ivar)
"$SPINEL" test/rbs-seed/nilable_scalar_ivar.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/ns.c" 2>/dev/null;
grep -Eq 'sp_RbVal[[:space:]]+iv_f;' "$tmp/ns.c" || { echo "rbs-seed-test: FAIL (#3412: bool? pinned a slot with no nil)"; ok=0; };
grep -Eq 'sp_RbVal[[:space:]]+iv_y;' "$tmp/ns.c" || { echo "rbs-seed-test: FAIL (#3412: Symbol? pinned a slot with no nil)"; ok=0; };
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/ns.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/ns" 2>"$tmp/ns.err"; then
  "$tmp/ns" > "$tmp/ns.out" 2>/dev/null;
  cmp -s "$tmp/ns.out" test/rbs-seed/nilable_scalar_ivar.expected || { echo "rbs-seed-test: FAIL (#3412 nilable-scalar ivar output mismatch)"; diff -u test/rbs-seed/nilable_scalar_ivar.expected "$tmp/ns.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (#3412 nilable-scalar ivar: C did not compile)"; ok=0; fi;
;;
nilable_scalar_ret)
"$SPINEL" test/rbs-seed/nilable_scalar_ret.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/nr.c" 2>/dev/null;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/nr.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/nr" 2>"$tmp/nr.err"; then
  "$tmp/nr" > "$tmp/nr.out" 2>/dev/null;
  cmp -s "$tmp/nr.out" test/rbs-seed/nilable_scalar_ret.expected || { echo "rbs-seed-test: FAIL (#3458 nilable-scalar return output mismatch)"; diff -u test/rbs-seed/nilable_scalar_ret.expected "$tmp/nr.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (#3458 nilable-scalar return: C did not compile)"; ok=0; fi;
;;
nilable_scalar_arg)
"$SPINEL" test/rbs-seed/nilable_scalar_arg.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/na.c" 2>/dev/null;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/na.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/na" 2>"$tmp/na.err"; then
  "$tmp/na" > "$tmp/na.out" 2>/dev/null;
  cmp -s "$tmp/na.out" test/rbs-seed/nilable_scalar_arg.expected || { echo "rbs-seed-test: FAIL (#3465 nilable-scalar arg output mismatch)"; diff -u test/rbs-seed/nilable_scalar_arg.expected "$tmp/na.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (#3465 nilable-scalar arg: C did not compile)"; ok=0; fi;
;;
ancestor_into_subclass_ret)
if "$SPINEL" test/rbs-seed/ancestor_into_subclass_ret.rb --rbs test/rbs-seed/sig -o "$tmp/ais" >/dev/null 2>"$tmp/ais.err"; then
  echo "rbs-seed-test: FAIL (#7278 an ancestor returned under a subclass return seed compiled)"; ok=0; fi;
[ "$(grep -c 'AisRepo#restore is declared to return AisUser but this returns AisBase' "$tmp/ais.err")" = 1 ] || { echo "rbs-seed-test: FAIL (#7278 the ancestor-into-subclass return was not reported once)"; sed -n 1,5p "$tmp/ais.err"; ok=0; };
grep -q 'AisRepo#plain' "$tmp/ais.err" && { echo "rbs-seed-test: FAIL (#7278 a subclass into an ancestor return was reported)"; ok=0; };
;;
subclass_into_ancestor_slot)
"$SPINEL" test/rbs-seed/subclass_into_ancestor_slot.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/sa.c" 2>/dev/null;
if $CC -O0 -Ilib -Werror=incompatible-pointer-types "$tmp/sa.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/sa" 2>"$tmp/sa.err"; then
  "$tmp/sa" > "$tmp/sa.out" 2>/dev/null;
  cmp -s "$tmp/sa.out" test/rbs-seed/subclass_into_ancestor_slot.expected || { echo "rbs-seed-test: FAIL (#3418 ancestor-slot output mismatch)"; diff -u test/rbs-seed/subclass_into_ancestor_slot.expected "$tmp/sa.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (#3418: emitted C is not pointer-typeclean -- GCC 14+ rejects it outright)"; sed -n 1,20p "$tmp/sa.err"; ok=0; fi;
;;
seeded_param_converted_arg_rooted)
"$SPINEL" test/rbs-seed/seeded_param_converted_arg_rooted.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/cvr.c" 2>/dev/null;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/cvr.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/cvr" 2>"$tmp/cvr.err"; then
  for st in 0 2; do
    SPINEL_GC_STRESS=$st $TIMEOUT60 "$tmp/cvr" > "$tmp/cvr.out" 2>/dev/null &&
      cmp -s "$tmp/cvr.out" test/rbs-seed/seeded_param_converted_arg_rooted.expected || { echo "rbs-seed-test: FAIL (a boxed array converted for an --rbs Array[Float] parameter was not rooted across sp_<C>_new, SPINEL_GC_STRESS=$st)"; ok=0; };
  done;
else echo "rbs-seed-test: FAIL (seeded_param_converted_arg_rooted: C did not compile)"; sed -n 1,10p "$tmp/cvr.err"; ok=0; fi;
;;
seed_check)
"$SPINEL" test/rbs-seed/seed_check.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/sk.c" 2>/dev/null;
if $CC -O0 -Ilib $RBS_SEED_STRICT -DSP_RBS_CHECK "$tmp/sk.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/sk" 2>"$tmp/sk.err"; then
  "$tmp/sk" > "$tmp/sk.out" 2>&1;
  cmp -s "$tmp/sk.out" test/rbs-seed/seed_check.expected || { echo "rbs-seed-test: FAIL (seed check fired on an honest seed)"; diff -u test/rbs-seed/seed_check.expected "$tmp/sk.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (seed_check: C did not compile)"; ok=0; fi;
;;
seed_check_bad)
"$SPINEL" test/rbs-seed/seed_check_bad.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/skb.c" 2>/dev/null;
if $CC -O0 -Ilib $RBS_SEED_STRICT -DSP_RBS_CHECK "$tmp/skb.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/skb" 2>"$tmp/skb.err"; then
  if "$tmp/skb" > "$tmp/skb.out" 2>&1; then echo "rbs-seed-test: FAIL (a contradicted seed did NOT abort under -DSP_RBS_CHECK)"; ok=0;
  else grep -q "seed violated" "$tmp/skb.out" || { echo "rbs-seed-test: FAIL (contradicted seed aborted without naming the seed)"; sed -n 1,5p "$tmp/skb.out"; ok=0; }; fi;
else echo "rbs-seed-test: FAIL (seed_check_bad: C did not compile)"; ok=0; fi;
;;
seed_contradiction)
if "$SPINEL" test/rbs-seed/seed_contradiction.rb --rbs test/rbs-seed/sig \
     -c --no-line-map -o "$tmp/sx.c" >"$tmp/sx.out" 2>&1; then
  echo "rbs-seed-test: FAIL (a statically contradicted seed compiled)"; ok=0;
else grep -q "seed contradicted" "$tmp/sx.out" || { echo "rbs-seed-test: FAIL (contradicted seed rejected without saying why)"; sed -n 1,5p "$tmp/sx.out"; ok=0; }; fi;
;;
seed_contradiction_kwarg)
if "$SPINEL" test/rbs-seed/seed_contradiction_kwarg.rb --rbs test/rbs-seed/sig \
     -c --no-line-map -o "$tmp/sxk.c" >"$tmp/sxk.out" 2>&1; then
  echo "rbs-seed-test: FAIL (a contradicted seed on a KEYWORD argument compiled)"; ok=0;
else
  grep -q "parameter show_read of show is declared String but this call passes bool" "$tmp/sxk.out" || { echo "rbs-seed-test: FAIL (true into a String? keyword was not refused as a contradicted seed)"; sed -n 1,5p "$tmp/sxk.out"; ok=0; };
  grep -q "parameter feed_id of feed is declared Integer but this call passes String" "$tmp/sxk.out" || { echo "rbs-seed-test: FAIL (a String into an Integer? keyword was not refused as a contradicted seed)"; sed -n 1,5p "$tmp/sxk.out"; ok=0; };
fi;
;;
seed_decl_conflict)
if "$SPINEL" test/rbs-seed/seed_decl_conflict.rb --rbs test/rbs-seed/dup_sig \
     -c --no-line-map -o "$tmp/sdc.c" >"$tmp/sdc.out" 2>&1; then
  echo "rbs-seed-test: FAIL (two different declarations of one method compiled)"; ok=0;
else grep -q "declares DupPaths.path twice with different signatures" "$tmp/sdc.out" || { echo "rbs-seed-test: FAIL (a conflicting declaration was rejected without saying so)"; sed -n 1,4p "$tmp/sdc.out"; ok=0; }; fi;
;;
seed_contradiction_arg)
if "$SPINEL" test/rbs-seed/seed_contradiction_arg.rb --rbs test/rbs-seed/sig \
     -c --no-line-map -o "$tmp/sxa.c" >"$tmp/sxa.out" 2>&1; then
  echo "rbs-seed-test: FAIL (a contradicted seed on an ARGUMENT compiled)"; ok=0;
else grep -q "seed contradicted" "$tmp/sxa.out" || { echo "rbs-seed-test: FAIL (contradicted argument rejected without saying why)"; sed -n 1,5p "$tmp/sxa.out"; ok=0; }; fi;
;;
contradicted_returns)
for t in $(grep -l '^# spinel: rbs-seed-contradicted-return$' test/rbs-seed/*.rb | sed 's|^test/rbs-seed/||; s|\.rb$||'); do
  if "$SPINEL" test/rbs-seed/$t.rb --rbs test/rbs-seed/sig \
       -c --no-line-map -o "$tmp/$t.c" >"$tmp/$t.out" 2>&1; then
    echo "rbs-seed-test: FAIL (a contradicted RETURN seed compiled: $t)"; ok=0;
  else grep -q "seed contradicted" "$tmp/$t.out" || { echo "rbs-seed-test: FAIL ($t rejected without saying why)"; sed -n 1,5p "$tmp/$t.out"; ok=0; }; fi;
done;
;;
implicit_conv_no_method)
"$SPINEL" test/rbs-seed/implicit_conv_no_method.rb \
  -c --no-line-map -o "$tmp/icnm.c" >"$tmp/icnm.err" 2>&1;
if $CC -O0 -Ilib "$tmp/icnm.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/icnm" 2>>"$tmp/icnm.err"; then
  "$tmp/icnm" > "$tmp/icnm.out" 2>&1;
  grep -qx '"no implicit conversion of Inert into String"' "$tmp/icnm.out" || { echo "rbs-seed-test: FAIL (an object with no #to_str in a String slot did not raise CRuby's TypeError)"; sed -n 1,5p "$tmp/icnm.out"; ok=0; };
else echo "rbs-seed-test: FAIL (implicit_conv_no_method: C did not compile)"; sed -n 1,5p "$tmp/icnm.err"; ok=0; fi;
;;
typed_slot_block_key)
if "$SPINEL" test/rbs-seed/typed_slot_block_key.rb \
     -c --no-line-map -o "$tmp/tsbk.c" >"$tmp/tsbk.out" 2>&1; then
  echo "rbs-seed-test: FAIL (a foreign key reached a typed block parameter)"; ok=0;
else grep -q "a key of another class than the hash's keys" "$tmp/tsbk.out" || { echo "rbs-seed-test: FAIL (foreign block key rejected without saying why)"; sed -n 1,5p "$tmp/tsbk.out"; ok=0; }; fi;
;;
rest_slot_unseeded)
"$SPINEL" test/rbs-seed/rest_slot_unseeded.rb --rbs test/rbs-seed/sig -o "$tmp/rsu" >/dev/null 2>"$tmp/rsu.err" &&
  "$tmp/rsu" > "$tmp/rsu.out" 2>/dev/null && cmp -s "$tmp/rsu.out" test/rbs-seed/rest_slot_unseeded.expected &&
  SPINEL_GC_STRESS=1 "$tmp/rsu" > "$tmp/rsu.gc" 2>/dev/null && cmp -s "$tmp/rsu.gc" test/rbs-seed/rest_slot_unseeded.expected || { echo "rbs-seed-test: FAIL (an --rbs optional positional on a def that gathers its arguments in a rest or keyword rest: C that does not compile, or a wrong answer)"; sed -n 1,5p "$tmp/rsu.err"; ok=0; };
rm -f "$tmp/rsu";
;;
seed_partial_signature)
"$SPINEL" test/rbs-seed/seed_partial_signature.rb --rbs test/rbs-seed/sig --warn-widen -o "$tmp/sps" >/dev/null 2>"$tmp/sps.err" &&
  "$tmp/sps" > "$tmp/sps.out" 2>/dev/null && cmp -s "$tmp/sps.out" test/rbs-seed/seed_partial_signature.expected || { echo "rbs-seed-test: FAIL (a signature with an optional positional, a rest parameter, a self return or keywords out of hash order: a seed went to the wrong slot or the wrong type)"; sed -n 1,5p "$tmp/sps.err"; ok=0; };
[ "$(grep -c 'widened to untyped' "$tmp/sps.err")" = 1 ] || { echo "rbs-seed-test: FAIL (the rest parameter is the one slot that widens; another did: an optional positional, a self return or a rest parameter dropped the seeds beside it)"; grep 'widened' "$tmp/sps.err"; ok=0; };
;;
rbs_parse_failure_stops_build)
if "$SPINEL" test/rbs-seed/rbs_parse_failure_stops_build.rb --rbs test/rbs-seed/broken_sig -o "$tmp/rpf" >/dev/null 2>"$tmp/rpf.err"; then
  echo "rbs-seed-test: FAIL (#11323 a signature file that does not parse was dropped and the build went on)"; ok=0;
else
  grep -q 'parse failed in test/rbs-seed/broken_sig/broken_sig_box.rbs' "$tmp/rpf.err" &&
  grep -q 'a signature file above did not parse' "$tmp/rpf.err" ||
  { echo "rbs-seed-test: FAIL (#11323 the error for a signature file that does not parse)"; sed -n 1,4p "$tmp/rpf.err"; ok=0; };
fi;
"$SPINEL" test/rbs-seed/rbs_parse_failure_stops_build.rb -o "$tmp/rpf" >/dev/null 2>&1 && [ "$("$tmp/rpf")" = 42 ] ||
  { echo "rbs-seed-test: FAIL (#11323 the program without --rbs)"; ok=0; };
for d in 'sig$(touch ran)' 'sig`touch ran`' 'sig"x'; do
  case "$TEST_HOST_OS:$d" in MINGW*'"'*|MSYS*'"'*) continue ;; esac;
  mkdir "$tmp/$d" && cp test/rbs-seed/broken_sig/broken_sig_box.rbs "$tmp/$d/";
  (cd "$tmp" && "$SPINEL_ABS" "$CURDIR/test/rbs-seed/rbs_parse_failure_stops_build.rb" --rbs "$d" -o rpf) >/dev/null 2>"$tmp/rpf.err";
  grep -qF "parse failed in $d/broken_sig_box.rbs" "$tmp/rpf.err" ||
    { echo "rbs-seed-test: FAIL (--rbs $d did not reach the extractor as one path)"; sed -n 1,2p "$tmp/rpf.err"; ok=0; };
done;
[ ! -e "$tmp/ran" ] || { echo "rbs-seed-test: FAIL (the shell ran a command substitution in an --rbs path)"; ok=0; };
;;
strict_rbs_ok)
"$SPINEL" test/rbs-seed/strict_rbs_ok.rb --rbs test/rbs-seed/sig --strict-rbs \
  -c --no-line-map -o "$tmp/sro.c" 2>"$tmp/sro.err";
if grep -qE "warning:.*RBS|warning: --rbs" "$tmp/sro.err"; then echo "rbs-seed-test: FAIL (strict_rbs_ok dropped an annotation)"; cat "$tmp/sro.err"; ok=0; fi;
if $CC -O0 -Ilib $RBS_SEED_STRICT "$tmp/sro.c" "$SP_RT_LIB" $LDFLAGS $PLATFORM_LIBS -lm -o "$tmp/sro" 2>"$tmp/sro.cc"; then
  "$tmp/sro" > "$tmp/sro.out" 2>/dev/null &&
  cmp -s "$tmp/sro.out" test/rbs-seed/strict_rbs_ok.expected || { echo "rbs-seed-test: FAIL (strict_rbs_ok output mismatch)"; diff -u test/rbs-seed/strict_rbs_ok.expected "$tmp/sro.out" || true; ok=0; };
else echo "rbs-seed-test: FAIL (strict_rbs_ok: failed under --strict-rbs)"; sed -n 1,10p "$tmp/sro.err" "$tmp/sro.cc"; ok=0; fi;
;;
strict_rbs_const_object_index)
if "$SPINEL" test/rbs-seed/strict_rbs_const_object_index.rb --rbs test/rbs-seed/sig --strict-rbs \
     -o "$tmp/sci" >"$tmp/sci.err" 2>&1; then
  "$tmp/sci" > "$tmp/sci.out" 2>/dev/null &&
  cmp -s "$tmp/sci.out" test/rbs-seed/strict_rbs_const_object_index.expected || { echo "rbs-seed-test: FAIL (strict_rbs_const_object_index output mismatch)"; ok=0; };
else echo "rbs-seed-test: FAIL (strict_rbs_const_object_index: --strict-rbs took an object's [] for a Struct's)"; sed -n 1,5p "$tmp/sci.err"; ok=0; fi;
;;
strict_rbs_guarded_to_i)
if "$SPINEL" test/rbs-seed/strict_rbs_guarded_to_i.rb --rbs test/rbs-seed/sig --strict-rbs \
     -o "$tmp/sgt" >"$tmp/sgt.err" 2>&1; then
  "$tmp/sgt" > "$tmp/sgt.out" 2>/dev/null &&
  cmp -s "$tmp/sgt.out" test/rbs-seed/strict_rbs_guarded_to_i.expected || { echo "rbs-seed-test: FAIL (strict_rbs_guarded_to_i output mismatch)"; ok=0; };
else echo "rbs-seed-test: FAIL (strict_rbs_guarded_to_i: --strict-rbs refused to_i behind is_a?(Integer))"; sed -n 1,5p "$tmp/sgt.err"; ok=0; fi;
;;
strict_nested_tables)
src=test/rbs-seed/strict_nested_tables.rb
"$SPINEL" "$src" --rbs test/rbs-seed/sig --strict-rbs -o "$tmp/tables" >"$tmp/err" 2>&1 &&
  "$tmp/tables" >"$tmp/out" && cmp -s "$tmp/out" "${src%.rb}.expected" ||
  { echo "rbs-seed-test: FAIL (valid nested table signatures)"; head -3 "$tmp/err"; ok=0; }
for name in strings integers floats; do
  for site in parameter return; do
    if [ "$site" = parameter ]; then
      sed "s/StrictNestedTables\.$name(\[.*$/StrictNestedTables.$name(3)/" "$src" >"$tmp/bad.rb"
    else
      sed "s/$name(rows) = rows/$name(rows) = 3/" "$src" >"$tmp/bad.rb"
    fi
    if "$SPINEL" "$tmp/bad.rb" --rbs test/rbs-seed/sig --strict-rbs -c -o "$tmp/bad.c" >"$tmp/err" 2>&1 ||
       ! grep -q "seed contradicted: .*$site.*Integer" "$tmp/err"; then
      echo "rbs-seed-test: FAIL ($name $site contradicts the nested signature)"; head -3 "$tmp/err"; ok=0
    fi
  done
done
for target in '@rows' 'parameter rows'; do
  if [ "$target" = '@rows' ]; then
    sed 's/@rows = .*/@rows = 3/' "$src" >"$tmp/bad.rb"
  else
    sed 's/strings(rows) = rows/strings(rows); rows = 3; nil; end/' "$src" >"$tmp/bad.rb"
  fi
  if "$SPINEL" "$tmp/bad.rb" --rbs test/rbs-seed/sig --strict-rbs -c -o "$tmp/bad.c" >"$tmp/err" 2>&1 ||
     ! grep -q "seed contradicted: $target.*assigns Integer" "$tmp/err"; then
    echo "rbs-seed-test: FAIL ($target assigned an Integer)"; head -3 "$tmp/err"; ok=0
  fi
done
;;
strict_rbs_dynamic_new)
if "$SPINEL" test/rbs-seed/strict_rbs_dynamic_new.rb --rbs test/rbs-seed/sig --strict-rbs \
     -o "$tmp/sdn" >"$tmp/sdn.err" 2>&1; then
  "$tmp/sdn" > "$tmp/sdn.out" 2>/dev/null &&
  cmp -s "$tmp/sdn.out" test/rbs-seed/strict_rbs_dynamic_new.expected || { echo "rbs-seed-test: FAIL (strict_rbs_dynamic_new output mismatch)"; ok=0; };
else echo "rbs-seed-test: FAIL (strict_rbs_dynamic_new: --strict-rbs refused a speculative dynamic new)"; sed -n 1,5p "$tmp/sdn.err"; ok=0; fi;
for arg in '*[7]' '*[7], up: nil'; do
  sed "s/StrictDynNewJob.new(7)/StrictDynNewJob.new($arg)/" test/rbs-seed/strict_rbs_dynamic_new.rb > "$tmp/good.rb";
  if ! "$SPINEL" "$tmp/good.rb" --rbs test/rbs-seed/sig --strict-rbs -c -o "$tmp/good.c" > "$tmp/good.err" 2>&1; then
    echo "rbs-seed-test: FAIL (strict_rbs_dynamic_new: $arg rejected)"; cat "$tmp/good.err"; ok=0; fi;
done;
for arg in '"bad"' '*["bad"]' '*["bad"], up: nil'; do
  sed "s/StrictDynNewJob.new(7)/StrictDynNewJob.new($arg)/" test/rbs-seed/strict_rbs_dynamic_new.rb > "$tmp/direct.rb";
  if "$SPINEL" "$tmp/direct.rb" --rbs test/rbs-seed/sig --strict-rbs -c -o "$tmp/direct.c" > "$tmp/direct.err" 2>&1 ||
     ! grep -q 'parameter id of initialize is declared Integer but this call passes String' "$tmp/direct.err"; then
    echo "rbs-seed-test: FAIL (strict_rbs_dynamic_new: $arg went undiagnosed)"; ok=0; fi;
done;
;;
strict_rbs_contradictions)
if "$SPINEL" test/rbs-seed/strict_rbs_contradictions.rb --rbs test/rbs-seed/sig --strict-rbs \
     -c --no-line-map -o "$tmp/src.c" >"$tmp/src.out" 2>&1; then
  echo "rbs-seed-test: FAIL (strict_rbs_contradictions compiled under --strict-rbs)"; ok=0;
else
  grep -q 'strict_rbs_contradictions.rb:54: --strict-rbs:.*parameter h of send_headers is declared Hash\[String, String\] but this call passes Hash\[String, Integer\]' "$tmp/src.out" &&
  grep -q 'strict_rbs_contradictions.rb:55: --strict-rbs:.*parameter h of send_headers is declared Hash\[String, String\] but this call passes Hash\[String, untyped\]' "$tmp/src.out" &&
  grep -q 'strict_rbs_contradictions.rb:56: --strict-rbs:.*parameter h of send_headers is declared Hash\[String, String\] but this call passes Hash\[untyped, untyped\]' "$tmp/src.out" &&
  grep -q 'strict_rbs_contradictions.rb:57: --strict-rbs:.*parameter h of send_headers is declared Hash\[String, String\] but this call passes untyped' "$tmp/src.out" &&
  grep -q 'strict_rbs_contradictions.rb:35: --strict-rbs:.*StrictBadApi#mixed_return is declared to return Hash\[String, String\] but this returns Hash\[String, untyped\]' "$tmp/src.out" &&
  grep -q 'strict_rbs_contradictions.rb:39: --strict-rbs:.*@headers is declared Hash\[String, String\] but this assigns Hash\[String, Integer\]' "$tmp/src.out" &&
  grep -q 'strict_rbs_contradictions.rb:60: --strict-rbs: inline RBS annotation contradicted: parameter h of inline_send is declared Hash\[String, String\] at test/rbs-seed/strict_rbs_contradictions.rb:42 but this call passes Hash\[String, Integer\]' "$tmp/src.out" &&
  grep -q 'strict_rbs_contradictions.rb:61: --strict-rbs:.*parameter obj of initialize is declared StrictBadFoo but this call passes StrictBadBar' "$tmp/src.out" &&
  grep -q 'strict_rbs_contradictions.rb:15: --strict-rbs: ivar pin @id on StrictBadChild (declared Integer) dropped: ancestor StrictBadParent holds it as untyped' "$tmp/src.out" &&
  grep -q 'strict_rbs_contradictions.rb:84: --strict-rbs: inline RBS annotation contradicted: parameter s of take_s is declared String at test/rbs-seed/strict_rbs_contradictions.rb:70 but this call passes Symbol' "$tmp/src.out" &&
  grep -q 'strict_rbs_contradictions.rb:74: --strict-rbs: inline RBS annotation contradicted: StrictBoxSub#ret_s is declared to return String at test/rbs-seed/strict_rbs_contradictions.rb:73 but this returns Symbol' "$tmp/src.out" &&
  grep -q 'strict_rbs_contradictions.rb:78: --strict-rbs: inline RBS annotation contradicted: @s is declared String at test/rbs-seed/strict_rbs_contradictions.rb:68 but this assigns Symbol' "$tmp/src.out" ||
  { echo "rbs-seed-test: FAIL (strict_rbs_contradictions missing expected --strict-rbs diagnostics)"; cat "$tmp/src.out"; ok=0; };
fi;
"$SPINEL" test/rbs-seed/strict_rbs_contradictions.rb --rbs test/rbs-seed/sig \
  -c --no-line-map -o "$tmp/src_default.c" 2>"$tmp/src_default.err" ||
  { echo "rbs-seed-test: FAIL (strict_rbs_contradictions broke default --rbs mode)"; sed -n 1,5p "$tmp/src_default.err"; ok=0; };
;;
*) echo "rbs-seed-test: FAIL (no check named $CASE_NAME)"; ok=0 ;;
esac; } > "$tmp/log" 2>&1;
if [ ! -f "$tmp/log" ] || [ -s "$tmp/log" ]; then cat "$tmp/log" || ok=0; fi
rm -rf "$tmp"
trap - EXIT INT TERM
echo "$ok" > "$OUT_FILE"
