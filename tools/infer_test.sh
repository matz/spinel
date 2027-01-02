#!/bin/sh
# Inference property assertions (`make infer-test`).
#
# Every fixture in test/infer/*.rb and the nine assertion chunks (parts 1a-3c)
# run inside a single bounded worker pool (`INFER_JOBS`, defaulting to NPROC).
#
# Usage:
#   sh tools/infer_test.sh          # run fixtures + parts 1..3 in one pool
#   sh tools/infer_test.sh run      # run only test/infer/*.rb build+exec
#   sh tools/infer_test.sh 1|2|3    # run a single assertion part (3 chunks)

set -u

SPINEL="${SPINEL:-bin/spinel}"
CC="${CC:-cc}"
RBS_INC="${RBS_INC:-vendor/rbs/include}"
RBS_EXTRACT_TARGET="${RBS_EXTRACT_TARGET:-}"
SPINEL_INT_BITS="${SPINEL_INT_BITS:-64}"
FFI_AVAILABLE="${FFI_AVAILABLE:-}"
OPENSSL_AVAILABLE="${OPENSSL_AVAILABLE:-}"
JOBS="${INFER_JOBS:-${NPROC:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)}}"
case "$JOBS" in
  ''|*[!0-9]*) JOBS=4 ;;
  *) [ "$JOBS" -ge 1 ] || JOBS=4 ;;
esac

case "$SPINEL" in
  /*|[A-Za-z]:/*) SPINEL_ABS="$SPINEL" ;;
  *)              SPINEL_ABS="$(pwd)/$SPINEL" ;;
esac
SPINEL_DIR=$(dirname "$SPINEL")
TMPBASE="${TMPDIR:-/tmp}"
TMPBASE="${TMPBASE%/}"

compile_c() {
  _src=$1 _out=$2; shift 2
  "$SPINEL" "$_src" "$@" -c --no-line-map -o "$tmp/$_out" >/dev/null 2>&1 || {
    echo "infer-test: FAIL ($_src: -c)"
    ok=0
    return 1
  }
}

struct_body() {
  awk "/^struct sp_${1}_s \{/,/^\}/" "$tmp/$2"
}

assert_struct() {
  struct_body "$1" "$2" | grep -Fq "$3" || { echo "infer-test: FAIL ($4)"; ok=0; }
}

check_fp_converges() {
  _src=$1 _out=$2 _cap=$3 _nolbl=$4 _fail=$5
  _rounds=$(SP_FIXPOINT_LOG=1 "$SPINEL" "$_src" -c --no-line-map -o "$tmp/$_out" 2>&1 | sed -n 's/^\[fp\] rounds=\([0-9]*\).*/\1/p' | tail -1)
  case "$_rounds" in
    ''|*[!0-9]*) echo "infer-test: FAIL ($_nolbl)"; ok=0 ;;
    *) [ "$_rounds" -lt "$_cap" ] || { echo "infer-test: FAIL ($_fail: $_rounds rounds)"; ok=0; } ;;
  esac
}

run_fixture() {
  _f=$1
  "$SPINEL" "$_f" -o "$tmp/bin" >/dev/null 2>&1 || {
    echo "infer-test: FAIL ($_f: the emitted C does not compile)"
    return 1
  }
  "$tmp/bin" >/dev/null 2>&1 || {
    echo "infer-test: FAIL ($_f: the program does not run)"
    return 1
  }
}

part_1a() {
  "$SPINEL" test/infer/nil_fact_detached_read.rb --emit-types -o "$tmp/nfdr.json" >/dev/null 2>&1;
  grep -q '"line":10,"col":8,[^}]*"name":"n",[^}]*"nullable":false' "$tmp/nfdr.json" || { echo "infer-test: FAIL (a read of a local in arguments a lowering left outside the tree made the local nil: the definite-assignment walk found no statement around it)"; ok=0; };
  if [ -f "$RBS_INC/rbs/parser.h" ]; then
  compile_c test/getter_pending_receiver.rb gpr.c
  for cls in Response Entry; do
    struct_body "$cls" gpr.c | grep -Fq 'sp_StrStrHash * iv_headers;' || { echo "infer-test: FAIL (a pending getter receiver widened $cls headers)"; ok=0; };
  done;
  else echo "infer-test: getter_pending_receiver skipped (no rbs parser)"; fi;
  compile_c test/proc_form_unrun_block_param_read_in_place.rb pfu.c
  ! grep -q '_pf(' "$tmp/pfu.c" || { echo "infer-test: FAIL (a yielding method whose &blk only a block run in place reads got a proc form no call runs, its parameters boxed)"; ok=0; };
  compile_c test/getter_pending_receiver_fallback.rb gpf.c
  assert_struct Ring gpf.c 'sp_PolyPolyHash * iv_data;' "an unknown getter receiver lost its conservative write"
  compile_c test/getter_boxed_receiver_owners.rb gbo.c
  struct_body Left gbo.c | grep -Fq 'sp_PolyPolyHash * iv_letters;' && struct_body Right gbo.c | grep -Fq 'sp_PolyPolyHash * iv_numbers;' || { echo "infer-test: FAIL (a boxed getter receiver lost a possible owner)"; ok=0; };
  compile_c test/array_filled_by_callee_shapes.rb afs.c
  [ "$(struct_body Bag afs.c | grep -c 'sp_IntArray \* iv_[a-g];')" = 7 ] || { echo "infer-test: FAIL (an empty [] a helper only pushes into lost the helper's element kind)"; ok=0; };
  compile_c test/array_table_index_method.rb tim.c
  assert_struct Table tim.c 'sp_PtrArray * iv_rows;' "a table of Integer rows lost its kind where its class answers a row by a [] of its own"
  compile_c test/module_initialize_super_reach.rb mis.c
  assert_struct Table mis.c 'sp_PtrArray * iv_rows;' "a super in an unrelated module's initialize boxed a table's rows"
  compile_c test/array_table_built_in_argument.rb tba.c
  assert_struct Grid tba.c 'sp_PtrArray * iv_rows;' "a table a map builds right in a call's argument was boxed where one a local holds is not"
  SPINEL_CLS_FACTS=1 "$SPINEL" test/infer/open_receiver_beside_plain_self.rb -c -o "$tmp/orp.c" 2> "$tmp/orp.txt" >/dev/null || { echo "infer-test: FAIL (open_receiver_beside_plain_self: -c)"; ok=0; };
  grep -Eq "_self.rb:34 eat receiver: Apple( [+]|$)" "$tmp/orp.txt" && grep -Eq "_self.rb:35 eat receiver: Pear( [+]|$)" "$tmp/orp.txt" || { echo "infer-test: FAIL (a dup or a << on a value of any class joined the elements of every such receiver through a self that holds none)"; ok=0; };
  compile_c test/obj_array_reduce_narrows.rb oar.c || return 1
  assert_struct Bin oar.c 'sp_PtrArray * iv_cells;' "a reduce or an inject over an Array of one class kept it boxed"
  compile_c test/obj_array_chained_push.rb ocp.c || return 1
  grep -Fq 'static sp_PtrArray * cst_AS' "$tmp/ocp.c" && grep -Fq 'sp_PtrArray * iv_held' "$tmp/ocp.c" || { echo "infer-test: FAIL (a push called on a push's value kept an Array of one class boxed)"; ok=0; };
  compile_c test/obj_array_pushed_family.rb opf.c || return 1
  grep -Fq 'static sp_PtrArray * cst_SHAPES' "$tmp/opf.c" && grep -Fq 'static sp_PolyArray * cst_A3' "$tmp/opf.c" || { echo "infer-test: FAIL (an Array of one class's different subclasses stayed boxed, or one with an Integer beside them was narrowed)"; ok=0; };
  "$SPINEL" test/object_array_constant_copy.rb -c --no-line-map -o "$tmp/occ.c" >/dev/null 2> "$tmp/occ.err" || { echo "infer-test: FAIL (compile object_array_constant_copy)"; ok=0; };
  ! grep -q 'did not converge' "$tmp/occ.err" && grep -Fq 'static sp_PtrArray * cst_CELLS' "$tmp/occ.c" || { echo "infer-test: FAIL (a push to a copy of a constant's object table asked for its literal boxed every round: the fixpoint ran to its cap)"; ok=0; };
  compile_c test/object_array_constant_empty.rb oce.c || return 1
  grep -Fq 'static sp_PtrArray * cst_ONE' "$tmp/oce.c" && grep -Fq 'static sp_PolyArray * cst_AS4' "$tmp/oce.c" || { echo "infer-test: FAIL (a constant written [] and filled with one class's objects stayed boxed, or one of two unrelated classes was narrowed)"; ok=0; };
  compile_c test/dynamic_new_unreached_initialize.rb dnu.c
  assert_struct Holder dnu.c 'sp_Base * iv_model;' "a new on an unpinned receiver bound the initialize of a class it cannot reach"
  compile_c test/dynamic_new_unreached_initialize_any.rb dna.c
  assert_struct Holder dna.c 'sp_Base * iv_model;' "a new on a receiver the walk knows nothing of bound the initialize of a class it cannot reach"
  compile_c test/dynamic_new_class_in_local.rb dcl.c
  assert_struct Holder dcl.c 'sp_Base * iv_model;' "a class held in a local that is only inspected bound every initialize to a new on an unpinned receiver"
  compile_c test/dynamic_new_class_compared.rb dcc.c
  assert_struct Holder dcc.c 'sp_Base * iv_model;' "a class compared with another bound every initialize to a new on an unpinned receiver"
  compile_c test/dynamic_new_const_get_in_local.rb dcg.c
  grep -Eq 'sp_int lv_x\b' "$tmp/dcg.c" || { echo "infer-test: FAIL (a computed const_get whose class is only inspected boxed an Integer of the program's)"; ok=0; };
  compile_c test/dynamic_new_beside_json.rb dbj.c
  grep -Eq 'sp_int lv_x\b' "$tmp/dbj.c" || { echo "infer-test: FAIL (require \"json\" alone boxed an Integer of the program's)"; ok=0; };
  compile_c test/dynamic_new_class_methods.rb dcm.c
  grep -Eq 'sp_int lv_x\b' "$tmp/dcm.c" || { echo "infer-test: FAIL (a class method's def bound its class's initialize to a new on an unpinned receiver)"; ok=0; };
  compile_c test/dynamic_new_class_opened_by_self.rb dco.c
  assert_struct Step dco.c 'sp_int iv_size;' "a class that opens itself with class << self was built by a new on an unpinned receiver"
  compile_c test/dynamic_new_class_named_by_string.rb dcs.c
  grep -Eq 'sp_int lv_x\b' "$tmp/dcs.c" || { echo "infer-test: FAIL (a String spelling a class's name bound its initialize to a new on an unpinned receiver)"; ok=0; };
  compile_c test/dynamic_new_class_compared_redefined.rb dcr.c
  grep -Eq 'sp_int lv_x\b' "$tmp/dcr.c" || { echo "infer-test: FAIL (a class that defines its == again bound every initialize to a new on an unpinned receiver)"; ok=0; };
  compile_c test/never_returning_receiver_typed_store.rb nrts.c
  assert_struct Helper nrts.c 'sp_SymPolyHash * iv_options;' "a call no method answers boxed the ivar its method reads"
  [ "$(struct_body Helper nrts.c | grep -cE '^  (sp_StrArray \* iv_names|sp_String \* iv_label);')" = 2 ] || { echo "infer-test: FAIL (the value of a call no method answers boxed @names or @label, the slots it is stored into)"; ok=0; };
  compile_c test/builtin_part_unknown_method.rb bpu.c
  assert_struct Report bpu.c 'sp_int iv_depth;' "a call no builtin value answers loaded the contents of the receiver through its builtin part"
  compile_c test/builtin_part_unknown_method_files.rb bpf.c
  assert_struct Report bpf.c 'sp_int iv_depth;' "a library a program requires, or a module method of the name, made a call no builtin value answers one it may"
  compile_c test/builtin_part_own_load.rb bpl.c
  assert_struct Report bpl.c 'sp_int iv_depth;' "a class's own load, or a reopened Kernel, read as a load of a file no tree shows"
  compile_c test/builtin_part_inherited_load.rb bpi.c
  assert_struct Report bpi.c 'sp_int iv_depth;' "a super in a load no call without a constant receiver finds read as a load of a file"
  compile_c test/builtin_part_super_load.rb bps.c
  assert_struct Report bps.c 'sp_RbVal iv_depth;' "a load whose super runs Kernel's read as one that loads no file"
  compile_c test/obj_array_concat_operands.rb oacat.c
  [ "$(grep -E -o -w 'sp_PtrArray \*( ?volatile)? *lv_c[a-z]' "$tmp/oacat.c" | sed 's/.*[ *]//' | LC_ALL=C sort -u | tr '\n' ' ')" = "lv_ca lv_cl " ] && grep -Fq 'sp_int sp_total(sp_PtrArray * lv_a)' "$tmp/oacat.c" && struct_body Bag oacat.c | grep -Fq 'sp_PolyArray * iv_items;' || { echo "infer-test: FAIL (a concat whose value is thrown away kept the receiver boxed for a returned Array or a literal of one class, or one of another class, an empty [] or a concat whose value is read was narrowed)"; ok=0; };
  compile_c test/toplevel_def_block_override_nil.rb tbo.c
  awk '/^[a-z].* sp_A_first\(.*\{$/ { on = 1 } on { t = $0; while (match(t, /switch \(\(self\)->cls_id\)|sp_brk_push|[{}]/)) { w = substr(t, RSTART, RLENGTH); t = substr(t, RSTART + RLENGTH); if (w == "{") { d++; if (sw == 1) { sw = 2; at = d } } else if (w == "}") { if (sw == 2 && d == at) sw = 3; if (--d == 0) on = 0 } else if (w == "sp_brk_push") { n++; if (sw != 2) bad = 1 } else sw = 1 } } END { exit !(sw && n && !bad) }' "$tmp/tbo.c" || { echo "infer-test: FAIL (a break in the block of a call that a subclass overrides opened its setjmp scope around the switch, for the classes without an override too)"; ok=0; };
  compile_c test/obj_array_tail_dropped.rb oatd.c
  [ "$(grep -E -o -w 'sp_PtrArray \*( ?volatile)? *lv_t[a-k]' "$tmp/oatd.c" | sed 's/.*[ *]//' | LC_ALL=C sort -u | tr '\n' ' ')" = "lv_ta lv_tb lv_tc lv_td lv_te lv_tf lv_tg lv_th lv_ti lv_tj lv_tk " ] || { echo "infer-test: FAIL (a push or concat ending a block whose value is thrown away boxed its receiver: each_with_index, each.with_index, each_index, synchronize, a Thread, a program iterator, loop, step, zip, scan)"; ok=0; };
  compile_c test/obj_array_walk_late_typed_param.rb oawl.c
  ! grep -q 'sp_brk_push' "$tmp/oawl.c" || { echo "infer-test: FAIL (an object Array a walk on a late-typed parameter fills took its each_with_index onto the Enumerable copy with a setjmp scope: the walk's block value counted as read while the parameter was untyped)"; ok=0; };
  "$SPINEL" --int-overflow=promote test/obj_array_tail_dropped.rb -c --no-line-map -o "$tmp/oatdp.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (obj_array_tail_dropped under --int-overflow=promote: a walk on a boxed Integer parameter boxed its Array in the last round, and the each_with_index lowered onto the copy then failed)"; ok=0; };
  compile_c test/yield_write_value_kept.rb ywvk.c
  for v in ta ba ca; do grep -Eq "sp_PolyArray \* lv_$v( |;)" "$tmp/ywvk.c" || { echo "infer-test: FAIL (a yield stored in a local whose value is consumed by an implicit read, a captured read, or an assignment expression still narrowed its array: lv_$v)"; ok=0; }; done;
  compile_c test/ivar_never_set_reads_nil.rb insn.c
  struct_body Board insn.c | grep -Fq 'sp_int iv_size;' && grep -Eq '^static (inline SP_ALWAYS_INLINE )?void sp_Game_initialize\(sp_Game \*self, sp_oint lv_size' "$tmp/insn.c" && grep -q 'sp_int sp_Game_limit(sp_Game \*self)' "$tmp/insn.c" || { echo "infer-test: FAIL (an ivar nothing sets read untyped and boxed what it reached)"; ok=0; };
  compile_c test/infer/object_array_unnamed_method.rb oau.c || return 1
  assert_struct Store oau.c 'sp_PtrArray * iv_items;' "a select a method nothing names answers kept an Array of one class boxed"
  compile_c test/infer/object_array_dead_dynamic_read.rb oad.c
  assert_struct Store oad.c 'sp_PtrArray * iv_items;' "a reader a method nothing names calls on an untyped receiver kept an Array of one class boxed"
  compile_c test/infer/object_array_return_value_dropped.rb oav.c
  assert_struct Pool oav.c 'sp_PtrArray * iv_jobs;' "a call on a boxed receiver whose value is thrown away kept the Array of one class a method answers boxed"
  compile_c test/infer/object_array_yield_value_dropped.rb oay.c
  assert_struct Pool oay.c 'sp_PtrArray * iv_jobs;' "a call ending a block whose yield's value is thrown away kept the Array of one class a method answers boxed"
  compile_c test/infer/object_array_yield_class_side.rb oac.c
  assert_struct Pool oac.c 'sp_PolyArray * iv_jobs;' "a block value read by a yield of a class method was read as thrown away"
  compile_c test/is_a_user_class_guard_narrows.rb iug.c
  grep -q 'sp_Int_tag((sp_Int \*)(sp_Int \*)sp_poly_unbox_cls(lv_x' "$tmp/iug.c" || { echo "infer-test: FAIL (is_a?(Int) left a guarded call on a user class in boxed dispatch)"; ok=0; };
  "$SPINEL" test/obj_array_zip_narrows.rb -c --no-line-map -o "$tmp/oaz.c" >/dev/null 2>"$tmp/oaz.err" || { echo "infer-test: FAIL (compile obj_array_zip_narrows)"; return 1; };
  ! grep -q 'did not converge' "$tmp/oaz.err" || { echo "infer-test: FAIL (a zip's first parameter, pinned to its receiver's element class while the receiver still read boxed, was widened and pinned again every round: the fixpoint ran to its cap)"; ok=0; };
  [ "$(struct_body Layer oaz.c | grep -c 'sp_PtrArray \* iv_')" = 2 ] || { echo "infer-test: FAIL (a zip over an Array of one class, as receiver or operand, kept it boxed)"; ok=0; };
  compile_c test/object_method_ivar_receivers.rb oir.c
  grep -q 'static sp_PointValue sp_PointValue_new(' "$tmp/oir.c" && ! grep -q 'iv_unused;' "$tmp/oir.c" || { echo "infer-test: FAIL (an Object setter changes unrelated layouts)"; ok=0; };
  compile_c test/string_unpack_int_array.rb sui.c
  grep -Fq 'static inline sp_int sp_rb_sum(' "$tmp/sui.c" || { echo "infer-test: FAIL (a sum over unpack(\"V*\") kept the words boxed)"; ok=0; };
  compile_c test/yield_sites_agree_unboxed.rb ysa.c
  grep -Fq 'static inline sp_int sp_rb_last_of(' "$tmp/ysa.c" && grep -Fq 'static inline sp_int sp_Tree___enum_s_inject(' "$tmp/ysa.c" || { echo "infer-test: FAIL (a method whose sites' blocks all answer an Integer returned it boxed, for another method's blocks)"; ok=0; };
  compile_c test/subclass_only_method_answer.rb soma.c
  grep -Fq 'static inline sp_int sp_area_sum(' "$tmp/soma.c" || { echo "infer-test: FAIL (a method only the subclasses define, called on an object held as their base, answered its Integer boxed)"; ok=0; };
  compile_c test/subclass_only_reader_answer.rb sora.c
  grep -Fq 'static inline sp_float sp_rb_w_sum(' "$tmp/sora.c" || { echo "infer-test: FAIL (an attr_reader only the subclasses define, called on an object held as their base, answered its Float boxed)"; ok=0; };
  compile_c test/infer/hash_nonnil_key_stays_typed.rb hnk.c
  ! grep -q 'sp_PolyPolyHash_new' "$tmp/hnk.c" || { echo "infer-test: FAIL (a key a guard or an || keeps from nil boxed the Hash it is stored in)"; ok=0; };
  compile_c test/hash_store_boxed_unbounded.rb hbu.c
  ! grep -q 'sp_PolyPolyHash_new' "$tmp/hbu.c" || { echo "infer-test: FAIL (an unbounded boxed store widened a known Hash)"; ok=0; };
  compile_c test/infer/method_capture_push_keeps_int_array.rb mcp.c
  { ! grep -q 'sp_PolyArray_new' "$tmp/mcp.c" && grep -q 'sp_IntArray \* lv_out' "$tmp/mcp.c" && grep -q 'sp_IntArray \* lv_t' "$tmp/mcp.c"; } || { echo "infer-test: FAIL (an Integer store through a Method of << or push boxed the Array of Integers it fits)"; ok=0; };
  compile_c test/hash_key_walk_param_same_name.rb hkw.c
  grep -Fq 'static inline sp_StrIntHash * sp_A_s_w(' "$tmp/hkw.c" && grep -Eq '^static inline sp_Str[A-Za-z]*Hash \* sp_TodoApp_s_tag_counts\(' "$tmp/hkw.c" || { echo "infer-test: FAIL (a walk parameter boxed for a round keyed its empty Hash poly)"; ok=0; };
  compile_c test/container_alias_untracked_local.rb cau.c
  assert_struct Area cau.c 'sp_StrArray * iv_except;' "a local that may hold an untracked container joined an alias group and widened an Array[String]"
  compile_c test/ivar_push_unsettled_block_value.rb ipu.c
  assert_struct Jar ipu.c 'sp_StrStrHash * iv_values;' "a push of a block value not typed yet made an ivar the poly Array and widened a Hash[String, String]"
  compile_c test/struct_member_index_op_write_box.rb smo.c
  [ "$(struct_body Point smo.c | grep -c 'sp_int iv_[xy];')" = 2 ] && struct_body Pair smo.c | grep -q 'sp_RbVal iv_a;' && struct_body Cell smo.c | grep -q 'sp_String \* iv_v;' && struct_body Cell smo.c | grep -q 'sp_RbVal iv_w;' || { echo "infer-test: FAIL (an index op-write through a box typed a Struct the box cannot hold, or not one it can)"; ok=0; };
  compile_c test/ivar_op_write_numeric_promotes.rb iow.c
  [ "$(grep -E -o '(sp_float|sp_RbVal) iv_(f|g|wins|i|c|s|v|d);' "$tmp/iow.c" | LC_ALL=C sort -u | tr '\n' ' ')" = "sp_RbVal iv_c; sp_RbVal iv_i; sp_RbVal iv_s; sp_float iv_d; sp_float iv_f; sp_float iv_g; sp_float iv_v; sp_float iv_wins; " ] && [ "$(grep -E -c '^(static )?sp_ofloat civ_(Counter_total|toplevel_t)( =[^;]*)?;' "$tmp/iow.c")" = 2 ] || { echo "infer-test: FAIL (a Float ivar's arithmetic op-write with an Integer operand boxed the slot, or a mixed, boxed-operand or shift op-write narrowed one)"; ok=0; };
  compile_c test/attr_reader_float_ivar_unset_stays_float.rb arf.c
  [ "$(awk '/^struct sp_[A-Za-z]+_s \{/ { c = $2 } /^\}/ { c = "" } c && /iv_(v|w|t|b|f);/ { print c, $1, $NF }' "$tmp/arf.c" | tr '\n' ' ')" = "sp_NoInit_s sp_float iv_v; sp_Acc_s sp_float iv_w; sp_NilInit_s sp_float iv_t; sp_Base_s sp_float iv_b; sp_Kid_s sp_float iv_b; sp_Fill_s sp_float iv_f; sp_Seven_s sp_int iv_v; " ] || { echo "infer-test: FAIL (an attr_reader's Float ivar no initialize assigns boxed its slot)"; ok=0; };
  compile_c test/boxed_string_only_transforms.rb bst.c
  ! grep -q 'sp_RbVal lv_r_' "$tmp/bst.c" || { echo "infer-test: FAIL (a String-only transform on a boxed String answered boxed)"; ok=0; };
  compile_c test/boxed_string_own_method_answers.rb bso.c
  [ "$(grep -o 'sp_RbVal lv_r_[a-z_]*' "$tmp/bso.c" | sort -u | tr '\n' ' ')" = "sp_RbVal lv_r_b sp_RbVal lv_r_strip " ] || { echo "infer-test: FAIL (a program class's own b or strip answering a non-String lost its answer, or its to_str answering a String boxed the call)"; ok=0; };
  compile_c test/tuple_taken_apart_keeps_table.rb tak.c
  [ "$(grep -E -o -w 'sp_PtrArray \*( ?volatile)? *(lv_(tw_a|tw_b|gr_m|pt_a|pt_b|lp_a|en_a)|cst_(COLS|SIZES))' "$tmp/tak.c" | sed 's/.*[ *]//' | LC_ALL=C sort -u | tr '\n' ' ')" = "cst_COLS cst_SIZES lv_en_a lv_gr_m lv_lp_a lv_pt_a lv_pt_b lv_tw_a lv_tw_b " ] && ! grep -E -q -w 'sp_PtrArray \*( ?volatile)? *lv_(sh_a|sh_b|kp_a|se_a|sp_a|sp_rest|ea_a|ea_c)' "$tmp/tak.c" || { echo "infer-test: FAIL (a table handed out in a tuple taken apart where it lands lost its kind, or one whose tuple goes elsewhere was narrowed)"; ok=0; };
  compile_c test/tuple_taken_apart_in_branch_or_walk.rb tbw.c
  [ "$(grep -E -o -w 'sp_PtrArray \*( ?volatile)? *lv_[a-z]+_a' "$tmp/tbw.c" | sed 's/.*[ *]//' | LC_ALL=C sort -u | tr '\n' ' ')" = "lv_ar_a lv_wk_a " ] || { echo "infer-test: FAIL (a tuple taken apart in a thrown-away arm or a walk block lost its table, or one whose value is read was narrowed)"; ok=0; };
  compile_c test/tuple_taken_apart_redefined_walk.rb trw.c
  ! grep -E -q -w 'sp_PtrArray \*( ?volatile)? *lv_(tm_a|ew_a)' "$tmp/trw.c" || { echo "infer-test: FAIL (a tuple taken apart in the block of a walk the program redefines was narrowed)"; ok=0; };
  compile_c test/identity_helper_arg_dropped.rb iha.c
  [ "$(grep -E -o -w 'sp_PtrArray \*( ?volatile)? *(cst_SH_TBL|lv_(sh_loc|sh_flt|lp_t|cd_t|eb_t|ls_t))' "$tmp/iha.c" | sed 's/.*[ *]//' | LC_ALL=C sort -u | tr '\n' ' ')" = "cst_SH_TBL lv_cd_t lv_eb_t lv_lp_t lv_ls_t lv_sh_flt lv_sh_loc " ] && ! grep -E -q -w 'sp_PtrArray \*( ?volatile)? *lv_(kp_t|kd_t|an_t|ld_t|yl_t|dm_t|ho_t)' "$tmp/iha.c" || { echo "infer-test: FAIL (a table handed to a helper that only answers it back, the answer dropped, stayed boxed, or one the helper keeps was narrowed)"; ok=0; };
  if [ -f "$RBS_INC/rbs/parser.h" ]; then
  ! grep -E -q -w 'sp_PtrArray \*( ?volatile)? *lv_rb_t' "$tmp/iha.c" || { echo "infer-test: FAIL (a table handed to a parameter an RBS signature types as an Array was narrowed)"; ok=0; };
  else echo "infer-test: identity_helper_arg_dropped's RBS-typed parameter skipped (no rbs parser)"; fi;
  compile_c test/index_read_unsettled_local.rb iru.c
  ! grep -q -w 'sp_RbVal lv_line' "$tmp/iru.c" || { echo "infer-test: FAIL (an index read guessed a settling local a Hash and boxed a block parameter)"; ok=0; };
  compile_c test/table_row_join_keeps_kind.rb trj.c
  for v in IntArray:r1 IntArray:r2 IntArray:r3 IntArray:r4 FloatArray:f1 Item:it; do
    grep -q "sp_${v%%:*} \* lv_${v#*:} = NULL;" "$tmp/trj.c" || { echo "infer-test: FAIL (a local joined from a table's rows or elements boxed them: $v)"; ok=0; };
  done;
  compile_c test/kwsplat_forward_keeps_positional_types.rb kfp.c
  for v in 'sp_Img \* iv_src;' 'sp_int iv_scale;' 'sp_String \* iv_name;'; do
    struct_body Enc kfp.c | grep -q "$v" || { echo "infer-test: FAIL (a ** argument boxed a positional parameter: $v)"; ok=0; };
  done;
  compile_c test/empty_array_arm_takes_sibling_kind.rb eat.c
  for v in IntArray:x1 IntArray:x2 IntArray:x3 IntArray:x4 FloatArray:x5 StrArray:x6 FloatArray:q4 FloatArray:q5; do
    grep -q "sp_${v%%:*} \* lv_${v#*:} = NULL;" "$tmp/eat.c" || { echo "infer-test: FAIL (an empty [] beside an Integer, Float or String Array is not that Array: $v)"; ok=0; };
  done;
  compile_c test/range_index_unbounded_receiver.rb riu.c
  ! grep -q 'sp_RbVal sp_Regs__lb_rb(' "$tmp/riu.c" || { echo "infer-test: FAIL (a Range on a receiver of no known class boxed every [] method's element read)"; ok=0; };
  compile_c test/poly_aref_struct_class_beside_instance_new.rb pas.c
  ! awk '/^static.*sp_get2\(.*\) \{/,/^}/' "$tmp/pas.c" | grep -q 'expected 0)' || { echo "infer-test: FAIL (a boxed x[a, b] that may be a Data class kept the instance dispatch of new under its class test, every class's constructor in dead code, #10325)"; ok=0; };
  compile_c test/class_value_new_builtin_part.rb cvn.c
  setting_body() { b=$(awk '/^static.*sp_setting\(.*\) \{/,/^}/' "$1"); [ -n "$b" ] || return 1; printf '%s\n' "$b";
    for h in $(printf '%s\n' "$b" | grep -o 'sp_pd_[A-Za-z0-9_]*' | sort -u); do
      awk -v h="$h" 'index($0, "static") == 1 && index($0, " " h "(") && !/;$/ { print; on = /\{$/; next } on { print } on && /^}/ { on = 0 }' "$1"; done; };
  if b=$(setting_body "$tmp/cvn.c"); then
    ! printf '%s\n' "$b" | grep -q 'sp_Money_to_i' || { echo "infer-test: FAIL (new on a builtin part made every class, and a parsed setting's to_i dispatched to Money, #10303)"; ok=0; };
  else echo "infer-test: FAIL (class_value_new_builtin_part: no sp_setting in its C to check)"; ok=0; fi;
  compile_c test/native_func_answer_own.rb nfa.c
  if b=$(setting_body "$tmp/nfa.c"); then
    ! printf '%s\n' "$b" | grep -q 'sp_Money_to_i' || { echo "infer-test: FAIL (a native_func's twin answered what another call handed it, and a parsed setting's to_i dispatched to Money, #10303)"; ok=0; };
  else echo "infer-test: FAIL (native_func_answer_own: no sp_setting in its C to check)"; ok=0; fi;
  compile_c test/range_index_anything_receiver.rb ria.c
  ! grep -q 'sp_RbVal sp_Regs__lb_rb(' "$tmp/ria.c" || { echo "infer-test: FAIL (a Range on a value from anywhere boxed every [] method's element read)"; ok=0; };
  compile_c test/poly_cmp_typed_len_in_place.rb pctl.c
  awk '/^[a-z].* sp_walk\(.*\{$/,/^}/' "$tmp/pctl.c" | grep -q '= lv_pc;$' && { echo "infer-test: FAIL (a boxed comparison against a typed Array's size held its receiver in the frame on every pass)"; ok=0; };
  [ "$(awk '/^[a-z].* sp_ordered\(.*\{$/,/^}/' "$tmp/pctl.c" | grep -cE '_gcf\.v\[[0-9]+\] = lv_[xy];')" -ge 2 ] || { echo "infer-test: FAIL (a boxed comparison whose argument writes its receiver no longer reads the receiver first)"; ok=0; };
  compile_c test/poly_reader_box_key.rb prk.c
  grep -q 'sp_PolyPolyHash_get(lv_env, ({' "$tmp/prk.c" || { echo "infer-test: FAIL (a boxed receiver's String reader was unboxed and boxed again as a boxed Hash key, #10302)"; ok=0; };
  compile_c test/ivar_table_reader_name_elsewhere.rb itn.c
  [ "$(struct_body Grid itn.c | grep -c 'sp_PtrArray \* iv_[br];')" = 2 ] || { echo "infer-test: FAIL (a Struct member or another class's reader of the name boxed a class's ivar table it has no reader for)"; ok=0; };
  [ "$(struct_body Ledger itn.c | grep -c 'sp_PolyArray \* iv_[cd];')" = 2 ] || { echo "infer-test: FAIL (an ivar table a reader hands to a dynamic call or a send narrowed)"; ok=0; };
  compile_c test/ivar_table_reader_record_member.rb irm.c
  [ "$(struct_body Shelf irm.c | grep -cE 'sp_PtrArray \* iv_(items|tags);')" = 2 ] || { echo "infer-test: FAIL (a Struct or Data member, its constructor keyword or its each_pair boxed another class's ivar table of the name)"; ok=0; };
  [ "$(struct_body Crate irm.c | grep -cE 'sp_PolyArray \* iv_(boxes|lids);')" = 2 ] || { echo "infer-test: FAIL (an ivar table send or a computed name reaches narrowed)"; ok=0; };
  compile_c test/ivar_table_with_subclasses.rb its.c
  [ "$(awk '/^struct sp_(Grid|Scaled|Deep)_s \{/,/^\}/' "$tmp/its.c" | grep -c 'sp_PtrArray \* iv_t;')" = 3 ] || { echo "infer-test: FAIL (an ivar table stayed boxed because its class has subclasses)"; ok=0; };
  [ "$(awk '/^struct sp_(Counts|Labeled|Shared|Exposed|Store|OpenStore)_s \{/,/^\}/' "$tmp/its.c" | grep -c 'sp_PolyArray \* iv_t;')" = 6 ] || { echo "infer-test: FAIL (a subclass's other rows, reader or writer narrowed its ancestor's ivar table)"; ok=0; };
  compile_c test/ivar_table_element_pick_receiver.rb iep.c
  struct_body Reader iep.c | grep -q 'sp_PtrArray \* iv_items;' && struct_body Scan iep.c | grep -q 'sp_PolyArray \* iv_items;' || { echo "infer-test: FAIL (a call on t.first or t.last of a narrowing table boxed every ivar table its name's readers hand out, or narrowed the one it reads)"; ok=0; };
  compile_c test/poly_operator_param_held_classes.rb pph.c
  "$SPINEL" packages/csv/test/csv_parse_struct_members_typed.rb -c --no-line-map -o "$tmp/cps.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (csv_parse_struct_members_typed: -c)"; ok=0; };
  [ "$(struct_body Point cps.c | grep -c 'sp_float iv_[xy];')" = 2 ] || { echo "infer-test: FAIL (a store in a method no call reaches typed every Struct's members, #10489)"; ok=0; };
  compile_c test/class_facts_row_of_table.rb crt.c
  [ "$(struct_body Cell crt.c | grep -c 'sp_int iv_[xy];')" = 2 ] || { echo "infer-test: FAIL (a key stored into a row of a table reached the table's every read and typed a Struct's members, #10520)"; ok=0; };
  grep -q 'sp_Vec__plus(sp_Vec \*self, sp_Vec \* lv_o)' "$tmp/pph.c" || { echo "infer-test: FAIL (an operator on a boxed value that holds no Vec boxed Vec#+'s parameter)"; ok=0; };
  grep -q 'sp_Money__plus(sp_Money \*self, sp_RbVal lv_other)' "$tmp/pph.c" || { echo "infer-test: FAIL (an operator on a boxed value that can be a Money left Money#+'s parameter narrow, #3511)"; ok=0; };
  compile_c test/loop_cobounded_reads.rb lcb.c
  [ "$(awk '/^static inline [^(]* sp_(rb_)?(w_dot|t_sum|ei_sum|r_sum|u_sum|zip_dot)\(.*\{$/,/^\}/' "$tmp/lcb.c" | grep -c '_hcvr[0-9]*_[0-9]* >= ')" -ge 6 ] ||
    { echo "infer-test: FAIL (a while, times, each_index, Range each, upto or zip over two arrays no longer reads the second one in place behind one test: hcv_end)"; ok=0; };
  [ "$(awk '/^static inline [^(]* sp_(rb_)?(w_store|t_reindex)\(.*\{$/,/^\}/' "$tmp/lcb.c" | grep -c '_hcvr')" = 0 ] ||
    { echo "infer-test: FAIL (a loop that stores an element or reassigns its index was emitted twice)"; ok=0; };
  compile_c test/each_with_index_chain_walks_array.rb ewc.c
  [ "$(grep -cE '^static [^(]* sp_(rb_)?(dot|ints)\(.*\{$' "$tmp/ewc.c")" = 2 ] || { echo "infer-test: FAIL (each_with_index_chain_walks_array: dot or ints not found)"; ok=0; };
  [ "$(awk '/^static [^(]* sp_(rb_)?(dot|ints)\(.*\{$/,/^\}/' "$tmp/ewc.c" | grep -c 'sp_Enumerator')" = 0 ] ||
    { echo "infer-test: FAIL (a statement arr.each.with_index { } drained an Enumerator copy instead of walking the array)"; ok=0; };
  compile_c test/array_fill_span.rb afs.c
  [ "$(grep -cE 'sp_(Int|Float)Array_fill_span\(' "$tmp/afs.c")" -ge 20 ] && [ "$(grep -cE 'sp_(Int|Float)Array_set(_nilable)?\(' "$tmp/afs.c")" = 0 ] ||
    { echo "infer-test: FAIL (fill on an Integer or Float Array stores slot by slot again instead of its span: sp_<K>Array_fill_span)"; ok=0; };
  compile_c test/each_counter_reads_in_place.rb ecr.c
  [ "$(grep -cE '^static [^(]* sp_(rb_)?(dot_ewi|idot_ewi|dot_count)\(.*\{$' "$tmp/ecr.c")" = 3 ] || { echo "infer-test: FAIL (each_counter_reads_in_place: dot_ewi, idot_ewi or dot_count not found)"; ok=0; };
  [ "$(awk '/^static [^(]* sp_(rb_)?dot_ewi\(.*\{$/,/^}$/' "$tmp/ecr.c" | grep -oE '_hcv[0-9]+_[0-9]+\[' | sort -u | wc -l | tr -d ' ')" = 2 ] ||
    { echo "infer-test: FAIL (an each_with_index no longer reads its element and the other array at the counter in place: hcv_begin_walk, dot_ewi)"; ok=0; };
  [ "$(awk '/^static [^(]* sp_(rb_)?idot_ewi\(.*\{$/,/^}$/' "$tmp/ecr.c" | grep -oE '_hcv[0-9]+_[0-9]+\[' | sort -u | wc -l | tr -d ' ')" = 2 ] ||
    { echo "infer-test: FAIL (an each_with_index no longer reads its element and the other array at the counter in place: hcv_begin_walk, idot_ewi)"; ok=0; };
  [ "$(awk '/^static [^(]* sp_(rb_)?dot_count\(.*\{$/,/^\}/' "$tmp/ecr.c" | grep -oE '_hcv[0-9]+_[0-9]+\[' | sort -u | wc -l | tr -d ' ')" = 2 ] ||
    { echo "infer-test: FAIL (a counted each no longer reads its element and the other array at the counter in place: hcv_begin_walk, dot_count)"; ok=0; };
  compile_c test/each_with_index_map_typed.rb ewm.c
  [ "$(grep -cE '^static [^(]*sp_(Float|Int)Array \* sp_(rb_)?(fmap|imap|wmap|wmap1)\(.*\{$' "$tmp/ewm.c")" = 4 ] ||
    { echo "infer-test: FAIL (each_with_index_map_typed: each_with_index.map / each.with_index.map no longer answers a typed Array: infer_indexed_each_terminal)"; ok=0; };
  [ "$(awk '/^static [^(]* sp_(rb_)?(fmap|imap|wmap|wmap1)\(.*\{$/,/^\}/' "$tmp/ewm.c" | grep -c 'Array_new_fresh')" = 4 ] ||
    { echo "infer-test: FAIL (each_with_index_map_typed: each_with_index.map no longer fills its result at the receiver length: map_fills_fresh)"; ok=0; };
  compile_c test/inlined_cell_made_at_capture.rb icc.c
  for f in ewi_sum pair_sum register; do
    [ "$(grep -cE "^static [^(]* sp_(rb_)?$f\\(.*\\{\$" "$tmp/icc.c")" = 1 ] ||
      { echo "infer-test: FAIL (inlined_cell_made_at_capture: $f is no longer one function under its name, so the checks below read nothing)"; ok=0; };
  done;
  [ "$(awk '/^static [^(]* sp_(rb_)?ewi_sum\(.*\{$/,/^\}/' "$tmp/icc.c" | grep -c 'sp_gc_alloc')" = 0 ] ||
    { echo "infer-test: FAIL (a block each_with_index makes the cell its blockless arm's Enumerator captures at every call: emit_inlined_local_decl, cdefer_finish)"; ok=0; };
  [ "$(awk '/^static [^(]* sp_(rb_)?pair_sum\(.*\{$/,/^\}/' "$tmp/icc.c" | grep -c 'sp_gc_alloc')" = 0 ] ||
    { echo "infer-test: FAIL (an inlined user method makes the cell its other arm's closure captures at every call: emit_inlined_local_decl, cdefer_finish)"; ok=0; };
  [ "$(awk '/^static [^(]* sp_(rb_)?register\(.*\{$/,/^\}/' "$tmp/icc.c" | grep -c 'if (!_cellh__y')" -ge 1 ] ||
    { echo "infer-test: FAIL (an inlined method's cell whose closure runs is no longer made where the closure takes it: emit_inlined_local_decl, cdefer_finish)"; ok=0; };
  for t in aset push opw; do
    compile_c test/transient_box_${t}_keeps_float_array.rb tb_$t.c
    [ "$(grep -c 'sp_FloatArray \* iv_pr;' "$tmp/tb_$t.c")" = 1 ] ||
      { echo "infer-test: FAIL (transient_box_${t}_keeps_float_array: a value boxed only until the re-narrow widened @pr for good through the local aliasing it: propagate_alias_widening, alias_ivar_widened)"; ok=0; };
  done;
  compile_c test/loop_block_value_while_reads.rb lbv.c
  [ "$(awk '/^static inline [^(]* sp_(rb_)?(dots|dots_int|dots_from_one)\(.*\{$/,/^\}/' "$tmp/lbv.c" | grep -c '_hcvr[0-9]*_[0-9]* >= ')" -ge 3 ] ||
    { echo "infer-test: FAIL (a while in a map block's value no longer sees the start ahead of it and reads the second row in place: hc_prev_stmt)"; ok=0; };
  [ "$(awk '/^static inline [^(]* sp_(rb_)?(stepped|not_ahead|param_start)\(.*\{$/,/^\}/' "$tmp/lbv.c" | grep -c '_hcvr')" = 0 ] ||
    { echo "infer-test: FAIL (a while in a block whose index the block also steps, or whose start is not the statement ahead of it, was read in place)"; ok=0; };
  compile_c test/loop_stop_iteration_sources.rb lss.c
  [ "$(grep -cE '^static inline sp_o?int sp_(count_to|first_square_over|halvings)\(sp_int lv_n\) \{' "$tmp/lss.c")" = 3 ] || { echo "infer-test: FAIL (loop_stop_iteration_sources: count_to, first_square_over or halvings not found)"; ok=0; };
  [ "$(awk '/^static inline sp_o?int sp_(count_to|first_square_over|halvings)\(sp_int lv_n\) \{/,/^\}/' "$tmp/lss.c" | grep -c 'setjmp')" = 0 ] || { echo "infer-test: FAIL (a loop whose body cannot raise StopIteration opened a handler)"; ok=0; };
  [ "$(grep -c 'setjmp(sp_exc_stack' "$tmp/lss.c")" = 7 ] || { echo "infer-test: FAIL (a loop whose body can raise StopIteration lost its handler)"; ok=0; };
  compile_c test/nothrow_setjmp_elision.rb nse.c
  [ "$(grep -cE '^static inline [^;]* sp_(pure_rescue_else_ensure|pure_def_rescue|pure_rescue_mod|pure_ensure_local_return|pure_break_with_begin|div_safe_literal)\(.*\{$' "$tmp/nse.c")" = 6 ] || { echo "infer-test: FAIL (nothrow_setjmp_elision: pure functions not found)"; ok=0; };
  [ "$(awk '/^static inline [^;]* sp_(pure_rescue_else_ensure|pure_def_rescue|pure_rescue_mod|pure_ensure_local_return|pure_break_with_begin|div_safe_literal)\(.*\{$/,/^\}/' "$tmp/nse.c" | grep -cE 'setjmp|volatile|sp_brk_push')" = 0 ] || { echo "infer-test: FAIL (a nothrow begin/rescue/ensure still emitted setjmp, volatile or sp_brk_push)"; ok=0; };
  [ "$(awk '/^static inline [^;]* sp_(rb_)?(nonlocal_proc_return_ensure|caller_nonlocal_yield_return|caught_transitive_raise|div_may_raise|mod_float_may_raise|type_error_unbox|nomethod_nil_recv|nomethod_boxed_recv|frozen_ivar_write)\(.*\{$/,/^\}/' "$tmp/nse.c" | grep -c 'setjmp')" -ge 10 ] || { echo "infer-test: FAIL (a may-raise or non-local-unwind begin lost its setjmp handler)"; ok=0; };
  compile_c test/poly_each_struct_elsewhere.rb pse.c
  [ "$(grep -cE '^static inline [^(;]* sp_(run|count)\(sp_RbVal lv_ops[^;]*\{$' "$tmp/pse.c")" = 2 ] || { echo "infer-test: FAIL (poly_each_struct_elsewhere: run or count not found)"; ok=0; };
  [ "$(awk '/^static inline [^(;]* sp_(run|count)\(sp_RbVal lv_ops[^;]*\{$/,/^\}/' "$tmp/pse.c" | grep -c 'sp_proc_new')" = 0 ] || { echo "infer-test: FAIL (a block over a boxed Array became a proc because a Struct the receiver cannot hold has an each)"; ok=0; };
}

part_1b() {
  compile_c test/poly_each_struct_reaches.rb pesr.c
  [ "$(awk '/ sp_show_all\(.*\) \{$/,/^\}/' "$tmp/pesr.c" | grep -c 'sp_proc_new')" -ge 1 ] || { echo "infer-test: FAIL (a block over a boxed value that may be a Struct lost its dispatch)"; ok=0; };
  compile_c test/poly_each_split_builtin_inline.rb psb.c
  [ "$(grep -cE '^static inline sp_RbVal sp_(total|first_big)\(sp_RbVal lv_v\) \{$' "$tmp/psb.c")" = 2 ] || { echo "infer-test: FAIL (poly_each_split_builtin_inline: total or first_big not found)"; ok=0; };
  [ "$(awk '/^static inline sp_RbVal sp_(total|first_big)\(sp_RbVal lv_v\) \{$/,/^\}/' "$tmp/psb.c" | grep -c 'sp_poly_iter_walk')" = 2 ] || { echo "infer-test: FAIL (a block over a boxed Array went only through the dispatch beside a class with its own each)"; ok=0; };
  [ "$(awk '/^static [^;]*_proc_nest3_[0-9]+\(.*\) \{$/,/^\}/' "$tmp/psb.c" | grep -c 'sp_poly_iter_walk')" = 0 ] || { echo "infer-test: FAIL (a boxed each in a split's dispatch arm split again in the arm's proc)"; ok=0; };
  compile_c test/loop_stop_iteration_kept_blocks.rb lsk.c
  [ "$(grep -c 'setjmp(sp_exc_stack' "$tmp/lsk.c")" = 4 ] || { echo "infer-test: FAIL (a kept block that may raise StopIteration left a loop without its handler)"; ok=0; };
  compile_c test/loop_stop_iteration_kept_yield.rb lky.c
  [ "$(grep -c 'setjmp(sp_exc_stack' "$tmp/lky.c")" = 1 ] || { echo "infer-test: FAIL (a block a kept proc yields to left a loop without its handler)"; ok=0; };
  compile_c test/object_array_element_receiver.rb oer.c
  grep -q 'sp_Body_step(sp_Body \*self, sp_PtrArray \* lv_bodies, sp_float lv_dt)' "$tmp/oer.c" || { echo "infer-test: FAIL (a table handed to a method of its own element stayed boxed)"; ok=0; };
  grep -q 'sp_Rod_advance(sp_Rod \*self, sp_PolyArray \* lv_rods)' "$tmp/oer.c" || { echo "infer-test: FAIL (a call on a reassigned block parameter narrowed the table it was handed)"; ok=0; };
  compile_c test/typed_seed_call_arg.rb tsa.c
  grep -q 'sp_M_s_node(sp_String \* lv_name, sp_PtrArray \* lv_attrs)' "$tmp/tsa.c" && grep -q 'sp_M_s_grow(sp_PtrArray \* lv_attrs, sp_int lv_k)' "$tmp/tsa.c" && grep -q 'sp_M_s_total(sp_PtrArray \* lv_attrs)' "$tmp/tsa.c" || { echo "infer-test: FAIL (an empty \`[]\` or an \`Array.new(n) { W.new }\` passed as an argument boxed its parameter)"; ok=0; };
  grep -q 'sp_M_s_mixed(sp_PolyArray \* lv_xs)' "$tmp/tsa.c" || { echo "infer-test: FAIL (an argument of another class or a subclass narrowed a parameter to one class's Array)"; ok=0; };
  compile_c test/default_seed_param.rb dsp.c
  grep -q 'sp_M_s_node(sp_String \* lv_name, sp_PtrArray \* lv_attrs)' "$tmp/dsp.c" && grep -q 'sp_M_s_lit(sp_PtrArray \* lv_attrs)' "$tmp/dsp.c" && grep -q 'sp_M_s_grow(sp_int lv_k, sp_PtrArray \* lv_attrs)' "$tmp/dsp.c" && grep -q 'sp_M_s_rows(sp_PtrArray \* lv_rs)' "$tmp/dsp.c" && grep -q 'sp_Holder_pick(sp_Holder \*self, sp_PtrArray \* lv_attrs)' "$tmp/dsp.c" || { echo "infer-test: FAIL (a call that leaves an Array parameter to its default boxed the parameter)"; ok=0; };
  grep -q 'sp_M_s_mixed(sp_PolyArray \* lv_xs)' "$tmp/dsp.c" || { echo "infer-test: FAIL (a default of one class narrowed a parameter another class is passed to)"; ok=0; };
  compile_c test/ivar_table_dynamic_call_held_classes.rb idc.c
  [ "$(awk '/^struct sp_(Reader|Ledger|Board)_s \{/,/^\}/' "$tmp/idc.c" | grep -cE 'sp_PtrArray \* iv_(items|rows);')" = 3 ] && grep -q 'sp_Ranker_pick(sp_Ranker \*self, sp_PtrArray \* lv_t)' "$tmp/idc.c" || { echo "infer-test: FAIL (a call on a boxed value boxed a table of a class the value never holds)"; ok=0; };
  [ "$(awk '/^struct sp_(Scan|Shelf)_s \{/,/^\}/' "$tmp/idc.c" | grep -c 'sp_PolyArray \* iv_items;')" = 2 ] && grep -q 'sp_Sorter_pick(sp_Sorter \*self, sp_PolyArray \* lv_t)' "$tmp/idc.c" && grep -q 'sp_Press_s_pick(sp_PolyArray \* lv_rows)' "$tmp/idc.c" || { echo "infer-test: FAIL (a table a call on a boxed value reaches narrowed)"; ok=0; };
  compile_c test/object_array_constant.rb oac.c
  [ "$(grep -cE '^static sp_PtrArray \* cst_(PLANETS|STARS|RING) = NULL;' "$tmp/oac.c")" = 3 ] || { echo "infer-test: FAIL (a constant table of objects stayed boxed)"; ok=0; };
  grep -q '^static sp_PolyArray \* cst_NAMED = NULL;' "$tmp/oac.c" || { echo "infer-test: FAIL (a constant reached through const_get narrowed)"; ok=0; };
  compile_c test/elem_reader_table_escape.rb ert.c
  struct_body Scan ert.c | grep -q 'sp_PolyArray \* iv_items;' || { echo "infer-test: FAIL (a table read through a reader on an element of a narrowing table narrowed unvetted)"; ok=0; };
  struct_body Reader ert.c | grep -q 'sp_PtrArray \* iv_scans;' || { echo "infer-test: FAIL (the table whose element a reader reads stopped narrowing)"; ok=0; };
  compile_c test/poly_receiver_cmethod_kwarg_unbound.rb pck.c
  grep -q 'sp_StrArray \* sp_Restore_s_apply(sp_Table \* lv_table, sp_StrArray \* lv_names)' "$tmp/pck.c" || { echo "infer-test: FAIL (a keyword-only call bound a keyword hash into a keyword method's positional parameter)"; ok=0; };
  compile_c test/poly_receiver_cmethod_kwarg_name_unbound.rb pcn.c
  grep -q 'sp_IntArray \* sp_Restore_s_apply(sp_Table \* lv_table, sp_IntArray \* lv_names)' "$tmp/pcn.c" || { echo "infer-test: FAIL (a call naming a keyword a method lacks bound its positional parameters)"; ok=0; };
  compile_c test/poly_dispatch_type_receiver_classes.rb pdt.c
  grep -q 'sp_int sp_as_int(sp_int lv_i) {' "$tmp/pdt.c" && grep -q 'sp_oint sp_count(sp_int lv_i) {' "$tmp/pdt.c" && grep -q 'sp_int sp_area_of(sp_int lv_i) {' "$tmp/pdt.c" || { echo "infer-test: FAIL (a boxed call was typed from a class its receiver never holds)"; ok=0; };
  for f in type join; do
    compile_c test/native_class_subclass_dispatch_$f.rb ncsd.c
    grep -Eq 'sp_IntArray \*( ?volatile)? *lv_f[lj][ ;]' "$tmp/ncsd.c" || { echo "infer-test: FAIL (native_class_subclass_dispatch_$f: an IO::Buffer the receiver never holds stayed an arm of a base class's dispatch and typed its subclasses' answer poly)"; ok=0; };
  done;
  for sup in LoadError NoMemoryError SystemCallError SystemStackError; do
    sed "s/^class NotFound < LoadError; end/class NotFound < $sup; end/" test/exception_superclass_name_answer.rb > "$tmp/esn.rb";
    "$SPINEL" "$tmp/esn.rb" -c --no-line-map -o "$tmp/esn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (exception_superclass_name_answer under $sup: -c)"; ok=0; };
    grep -q 'sp_int sp_width(sp_Exception \* lv_e)' "$tmp/esn.c" || { echo "infer-test: FAIL (a class under $sup counted as a NameError, and a rescued NameError's name answered any value)"; ok=0; };
  done;
  "$SPINEL" -e 'def run = 0' -e 'p run' -c --no-line-map -o "$tmp/dfn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (a statement def: -c)"; ok=0; };
  grep -q 'SP_TU_NO_POLY_RENDER' "$tmp/dfn.c" || { echo "infer-test: FAIL (a statement def made its name a Symbol of the program)"; ok=0; };
  compile_c test/no_poly_values_unrun_code.rb npu.c
  grep -q 'SP_TU_NO_POLY_VALUES' "$tmp/npu.c" || { echo "infer-test: FAIL (code the program never runs counted as a poly value)"; ok=0; };
  compile_c test/no_poly_values_dropped.rb npd.c
  grep -q 'SP_TU_NO_POLY_VALUES' "$tmp/npd.c" || { echo "infer-test: FAIL (a value the program throws away counted as a poly value)"; ok=0; };
  compile_c test/no_poly_values_program_tail.rb npt.c
  grep -q 'SP_TU_NO_POLY_VALUES' "$tmp/npt.c" && grep -q 'static sp_Box sp_Box_new(' "$tmp/npt.c" || { echo "infer-test: FAIL (the program's last statement counted as a value it answers)"; ok=0; };
  "$SPINEL" -e 'module Host' -e '  ffi_func :abs, [:int], :int' -e 'end' -e 'module Fn' -e '  def self.run = Host.abs(-3)' -e 'end' -e 'p Fn.run' -c --no-line-map -o "$tmp/npf.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (an ffi_func program: -c)"; ok=0; };
  grep -q 'SP_TU_NO_POLY_VALUES' "$tmp/npf.c" || { echo "infer-test: FAIL (an ffi_func's argument list counted as a poly value)"; ok=0; };
  for t in $(find test -maxdepth 1 -name '*.rb' -type f | sort | xargs env LC_ALL=C grep -l '^# spinel: infer-ivar-get$' /dev/null | sed 's|^test/||; s|\.rb$||'); do
    compile_c test/$t.rb ivg.c
    ! grep -Eq 'else if \(_t[0-9]+.tag == SP_TAG_CLASS\)' "$tmp/ivg.c" || { echo "infer-test: FAIL ($t: an instance-only getter boxes class ivars)"; ok=0; };
  done;
  compile_c test/poly_length_unbuilt_class.rb plu.c
  grep -q 'sp_int sp_count(sp_RbVal lv_x) {' "$tmp/plu.c" || { echo "infer-test: FAIL (a class nothing constructs widened a poly receiver's return)"; ok=0; };
  compile_c test/builtin_class_const_call_skips_class_method.rb bcs.c
  ! grep -Eq 'sp_Registry_(basename|join|sqrt|note_name|note_root)' "$tmp/bcs.c" || { echo "infer-test: FAIL (a call on a core class's constant kept a program class's method of the same name, and all it calls)"; ok=0; };
  compile_c test/builtin_class_const_call_keeps_marking.rb bck.c
  grep -q 'sp_Cell_s_new__m(' "$tmp/bck.c" && grep -q 'sp_Cell_s_seed(' "$tmp/bck.c" && grep -q 'sp_Array_s_zeros(' "$tmp/bck.c" || { echo "infer-test: FAIL (a class value of no known class, or a reopened core class, lost the class method its call reaches)"; ok=0; };
  compile_c test/builtin_numeric_operator_reaches_coerce.rb bnc.c
  grep -q 'sp_Meters__plus(' "$tmp/bnc.c" && grep -q 'sp_Meters__minus(' "$tmp/bnc.c" && grep -q 'sp_Meters__star(' "$tmp/bnc.c" && grep -q 'sp_Meters__slash(' "$tmp/bnc.c" && grep -q 'sp_Meters__star_star(' "$tmp/bnc.c" || { echo "infer-test: FAIL (a Rational's operator with an operand that has coerce lost the operator coerce hands the call to)"; ok=0; };
  compile_c test/builtin_value_kinds_skip_program_method.rb bvk.c
  ! grep -Eq 'sp_Probe_(helper_|freeze|source|to_a|year|numerator|real|pre_match)' "$tmp/bvk.c" || { echo "infer-test: FAIL (a call on a Regexp, Range, Time, Rational, Complex or MatchData kept a program class's method of the same name, and all it calls)"; ok=0; };
  "$SPINEL" test/infer/p_self_inherited_run_time_class.rb -o "$tmp/psi" >/dev/null 2>&1 && "$tmp/psi" | grep '@' | sed 's/0x[0-9a-f]*/XX/' | cmp -s - test/infer/p_self_inherited_run_time_class.rb.expected || { echo "infer-test: FAIL (p self in a method a class inherits did not print the object by its own class)"; ok=0; };
  compile_c test/unreferenced_class_no_object_machinery.rb unr.c
  ! grep -Eq 'sp_obj_(inspect|to_s)_sw|sp_insp_|sp_Never[A-Za-z]*_new\(' "$tmp/unr.c" || { echo "infer-test: FAIL (classes nothing builds got the object switches, their hooks or a constructor)"; ok=0; };
  compile_c test/byref_string_selective_volatile.rb bsv.c
  for m in rb_plain_append unrelated_begin; do
    grep -q "sp_$m(sp_String \* lv_s) {" "$tmp/bsv.c" || { echo "infer-test: FAIL (an ordinary borrowed String gained volatile: $m)"; ok=0; };
  done;
  for m in leaf relay forward mixed block_leaf rb_kw_block_leaf; do
    grep -q "sp_$m(sp_String \* lv_s) {" "$tmp/bsv.c" || { echo "infer-test: FAIL (a borrowed setjmp-live String is not the shared handle, which a longjmp cannot clobber: $m)"; ok=0; };
  done;
  for cls in Parent Child Explicit; do
    grep -q "sp_${cls}_decorate(sp_$cls \*self, sp_String \* lv_s) {" "$tmp/bsv.c" || { echo "infer-test: FAIL (a setjmp-live String handed through super is not the shared handle: $cls)"; ok=0; };
  done;
  for param in optional post; do
    grep -Eq "sp_String \* lv__y[0-9]+_B[0-9]+_[A-Za-z0-9_]+_${param} =" "$tmp/bsv.c" || { echo "infer-test: FAIL (a yielded block alias of a setjmp-live String is not the shared handle: $param)"; ok=0; };
  done;
  grep -q 'sp_rb_kw_leaf(sp_String \* lv_s, sp_String \* lv_suffix) {' "$tmp/bsv.c" &&
  grep -q 'sp_two_slots(sp_String \* lv_plain, sp_String \* lv_guarded) {' "$tmp/bsv.c" || { echo "infer-test: FAIL (the shared handle of a setjmp-live String is not selective per parameter or through keywords)"; ok=0; };
  compile_c test/gc_root_stmt_local_arg.rb rsl.c
  grep -A1 -E 'sp_Vec \* _t[0-9]+ = lv_ray;' "$tmp/rsl.c" | head -2 | grep -q 'lv_isect;' || { echo "infer-test: FAIL (a local nothing in its statement rebinds is copied into a rooted argument temp)"; ok=0; };
  grep -A1 -E 'sp_Vec \* _t[0-9]+ = lv_isect;' "$tmp/rsl.c" | grep -qE '(SP_GC_ROOT\(|_gcf\.v\[[0-9]+\] = SP_GC_SLOT_PTR\()_t' || { echo "infer-test: FAIL (a local its statement rebinds lost its argument temp's root)"; ok=0; };
  for cap in fib proc; do
    grep -q "typedef struct { sp_String \* \*c_s; } _${cap}_cap_" "$tmp/bsv.c" || { echo "infer-test: FAIL (an owned $cap capture became a borrowed volatile slot)"; ok=0; };
  done;
  grep -q 'sp_handle_bound(sp_String \* lv_s) {' "$tmp/bsv.c" || { echo "infer-test: FAIL (a bound Method lost its shared String handle ABI)"; ok=0; };
  compile_c test/gc_root_fixed_param_arg.rb rfp.c
  awk '/ sp_Interp_visit\(sp_Interp \*self, .*\) \{/,/^}/' "$tmp/rfp.c" > "$tmp/rfp_v.c";
  awk '/ sp_Interp_walk\(sp_Interp \*self, .*\) \{/,/^}/' "$tmp/rfp.c" > "$tmp/rfp_w.c";
  grep -Eq '_t[0-9]+ = lv_env;' "$tmp/rfp_v.c" && ! grep -A1 -E '_t[0-9]+ = lv_env;' "$tmp/rfp_v.c" | grep -qE 'SP_GC_ROOT|SP_GC_SLOT_PTR' || { echo "infer-test: FAIL (a parameter the method never reassigns is copied into a rooted argument temp)"; ok=0; };
  grep -A1 -E '_t[0-9]+ = lv_env;' "$tmp/rfp_w.c" | grep -qE '(SP_GC_ROOT\(|_gcf\.v\[[0-9]+\] = SP_GC_SLOT_PTR\()_t' || { echo "infer-test: FAIL (a reassigned parameter's argument temp lost its root)"; ok=0; };
  compile_c test/proc_param_reassigned_root.rb ppr.c
  grep -A1 -E 'sp_Box \* lv_B[0-9]+_[0-9]+_box = \(argc > 0\)' "$tmp/ppr.c" | grep -qE 'SP_GC_ENTRY_PTR\(lv_B[0-9]+_[0-9]+_box\)' || { echo "infer-test: FAIL (a lambda parameter its body reassigns is not rooted)"; ok=0; };
  grep -qE 'sp_Box \* lv_B[0-9]+_[0-9]+_kept = \(argc > 0\)' "$tmp/ppr.c" &&
  ! grep -A1 -E 'sp_Box \* lv_B[0-9]+_[0-9]+_kept = \(argc > 0\)' "$tmp/ppr.c" | grep -qE 'SP_GC_ENTRY_PTR\(lv_B[0-9]+_[0-9]+_kept\)' || { echo "infer-test: FAIL (a lambda parameter its body never reassigns is rooted)"; ok=0; };
  compile_c test/subdispatch_box_unrooted.rb sbu.c
  grep -qE 'sp_RbVal _t[0-9]+ = sp_box_nullable_obj_dyn\(\(void \*\)\(lv_B[0-9]+_[0-9]+_fast\), 0\);' "$tmp/sbu.c" &&
  ! grep -qE '_gcf\.v\[[0-9]+\] = sp_box_nullable_obj_dyn\(\(void \*\)\(lv_B[0-9]+_[0-9]+_fast\)' "$tmp/sbu.c" || { echo "infer-test: FAIL (a subclass dispatch's box of a local nothing in its statement rebinds is rooted)"; ok=0; };
  grep -qE '_gcf\.v\[[0-9]+\] = _t[0-9]+; (sp_RbVal|sp_int) _t[0-9]+ = (sp_box_nil\(\)|0); switch \(_gcf\.v\[[0-9]+\]\.cls_id\) \{ case [0-9]+: _t[0-9]+ = (sp_box_int\()?sp_Circle_moved_area' "$tmp/sbu.c" || { echo "infer-test: FAIL (a subclass dispatch's box of a local its arguments rebind lost its root)"; ok=0; };
  compile_c test/subdispatch_box_in_call.rb sbc.c
  grep -qE '\(\{ sp_RbVal _t[0-9]+ = sp_box_nullable_obj_dyn\(\(void \*\)\(lv_B[0-9]+_[0-9]+_shape\), 0\); sp_int _t[0-9]+ = lv_B[0-9]+_[0-9]+_i;' "$tmp/sbc.c" &&
  ! grep -qE '_gcf\.v\[[0-9]+\] = sp_box_nullable_obj_dyn\(\(void \*\)\(lv_B[0-9]+_[0-9]+_(shape|s)\)' "$tmp/sbc.c" || { echo "infer-test: FAIL (a subclass dispatch's receiver, a local its call leaves bound, is boxed into the frame's roots ahead of the call)"; ok=0; };
  "$SPINEL" test/gc_roots_cannot_collect.rb -c --no-line-map -o "$tmp/box_root.c" >/dev/null 2>&1 &&
  grep -q 'sp_Box_new(); SP_GC_ROOT(_t' "$tmp/box_root.c" || { echo "infer-test: FAIL (boxing a Rational can collect the attribute writer receiver)"; ok=0; };
  compile_c test/subdispatch_copy_unrooted.rb scu.c
  grep -qE '_gcf\.v\[[0-9]+\] = sp_box_nullable_obj_dyn\(\(void \*\)\(\(lv_a\)->iv_shape\), 0\);' "$tmp/scu.c" || { echo "infer-test: FAIL (a subclass dispatch's box of a call's answer lost its root)"; ok=0; };
  grep -qE '\(\{ sp_RbVal _t[0-9]+ = _gcf\.v\[[0-9]+\]; sp_int _t[0-9]+ = lv_B[0-9]+_[0-9]+_i; sp_int _t[0-9]+ = 0; switch \(_t[0-9]+\.cls_id\)' "$tmp/scu.c" || { echo "infer-test: FAIL (a subclass dispatch roots its copy of a box its hold already rooted)"; ok=0; };
  compile_c test/each_with_index_dead_enum_arm.rb ewde.c
  awk '/ sp_weighted\(sp_FloatArray \* lv_a\) \{ *$/,/^}/' "$tmp/ewde.c" > "$tmp/ewde_w.c";
  grep -qE 'lv_s \+= ' "$tmp/ewde_w.c" &&
  ! grep -qE '_cell[vh]?__y[0-9]+_recv|qeach_with_index_[0-9]+_y\b|SP_GC_ROOT_RBVAL' "$tmp/ewde_w.c" || { echo "infer-test: FAIL (the block form of each_with_index declares and roots the locals of the Enumerator arm it leaves out)"; ok=0; };
  compile_c test/each_with_index_dead_cell_rescue.rb ewdr.c
  for f in w_rescue w_ensure w_catch w_loop w_sync w_before; do
    awk "/^static [^(]* sp_(rb_)?$f\\(.*\\{\$/,/^}/" "$tmp/ewdr.c" > "$tmp/ewdr_f.c";
    grep -qE 'lv_s \+= ' "$tmp/ewdr_f.c" &&
    ! grep -qE '_cell[vh]?__y[0-9]+_recv' "$tmp/ewdr_f.c" || { echo "infer-test: FAIL (each_with_index in $f, beside a setjmp, makes the cell of the Enumerator arm it leaves out: cdefer_finish)"; ok=0; };
  done;
  for f in kept kept_inside; do
    awk "/^static [^(]* sp_(rb_)?$f\\(.*\\{\$/,/^}/" "$tmp/ewdr.c" > "$tmp/ewdr_k.c";
    for v in s a; do
      awk -v v="$v" 'index($0, "_cell_" v " = _cellh_" v " = (") && /sp_gc_alloc\(/ && !index($0, "if (!_cellh_") && !sj { m = 1 } /setjmp\(/ { sj = 1 } END { exit !(m && sj) }' "$tmp/ewdr_k.c" ||
        { echo "infer-test: FAIL (each_with_index_dead_cell_rescue: $v, which a lambda in $f takes under a rescue, is no longer made on entry ahead of the setjmp)"; ok=0; };
    done;
  done;
  compile_c test/frame_slot_pointer_temp.rb fsp.c
  grep -qE 'sp_Node \* _t[0-9]+ = sp_pick\(lv_i\); _gcf\.v\[[0-9]+\] = SP_GC_SLOT_PTR\(_t[0-9]+\);' "$tmp/fsp.c" &&
  ! grep -qE 'sp_Node \* _t[0-9]+ = sp_pick\(lv_i\); SP_GC_ROOT\(' "$tmp/fsp.c" || { echo "infer-test: FAIL (a pointer temporary's root inside a loop is a push and a pop where a frame slot can hold it)"; ok=0; };
  grep -qE 'sp_Acc \* _t[0-9]+ = lv_x; SP_GC_ROOT\(_t[0-9]+\);' "$tmp/fsp.c" &&
  ! grep -qE 'sp_Acc \* _t[0-9]+ = lv_x; _gcf\.v\[[0-9]+\] = SP_GC_SLOT_PTR' "$tmp/fsp.c" || { echo "infer-test: FAIL (a frame slot holds a temporary whose scope a break leaves past the slot's clear)"; ok=0; };
  ! grep -qE '[^(]\{ *_gcf\.v\[[0-9]+\] = SP_GC_SLOT_PTR\(NULL\);' "$tmp/fsp.c" || { echo "infer-test: FAIL (a frame slot is cleared where its block opens: one clear a pass, where the block closes, matches the root's push and pop)"; ok=0; };
  grep -qE '_gcf\.v\[[0-9]+\] = SP_GC_SLOT_PTR\(NULL\); break;' "$tmp/fsp.c" || { echo "infer-test: FAIL (a case arm in a loop keeps its roots: its closing break is no jump past the slot's clear, which goes before it)"; ok=0; };
  awk '/ sp_(rb_)?cold\(sp_int lv_i.*\{ *$/,/^}/' "$tmp/fsp.c" > "$tmp/fsp_cold.c";
  grep -q 'SP_GC_ROOT(_t' "$tmp/fsp_cold.c" && ! grep -q 'SP_GC_SLOT_PTR(_t' "$tmp/fsp_cold.c" || { echo "infer-test: FAIL (a root outside any loop takes a frame slot the frame lacks: the frame is zeroed on every call, where the root is pushed only when its branch runs)"; ok=0; };
  awk '/ sp_(rb_)?cold_loop\(sp_int lv_i.*\{ *$/,/^}/' "$tmp/fsp.c" > "$tmp/fsp_cl.c";
  grep -q 'SP_GC_ROOT(_t' "$tmp/fsp_cl.c" && ! grep -q 'SP_GC_SLOT_PTR(_t' "$tmp/fsp_cl.c" || { echo "infer-test: FAIL (a loop under a branch takes a frame slot the frame lacks: every call pays for the zeroing, only the calls taking the branch for the loop's passes)"; ok=0; };
  awk '/ sp_(rb_)?tern_loop\(sp_int lv_i.*\{ *$/,/^}/' "$tmp/fsp.c" > "$tmp/fsp_tl.c";
  grep -q 'SP_GC_ROOT(_t' "$tmp/fsp_tl.c" && ! grep -q 'SP_GC_SLOT_PTR(_t' "$tmp/fsp_tl.c" || { echo "infer-test: FAIL (a loop in a conditional expression's arm takes a frame slot the frame lacks: every call pays for the zeroing, only the calls taking the arm for the loop's passes)"; ok=0; };
  grep -A1 'sp_Maker \* _t[0-9]* = SP_FENCED(sp_Maker_new(lv_k));' "$tmp/fsp.c" | grep -q 'SP_GC_ROOT(_t' || { echo "infer-test: FAIL (a frame slot holds a temporary in a rescued body: a raise leaves it past the slot's clear, where the landing drops a root)"; ok=0; };
  compile_c test/frame_slot_string_temp.rb fst.c
  grep -qE 'const char \* ?_t[0-9]+ = [^;]*; _gcf\.v\[[0-9]+\] = SP_GC_SLOT_STR\(_t[0-9]+\);' "$tmp/fst.c" &&
  ! grep -qE 'const char \* ?_t[0-9]+ = [^;]*; _gcf\.v\[[0-9]+\] = SP_GC_SLOT_PTR\(_t' "$tmp/fst.c" || { echo "infer-test: FAIL (a String temporary's root is no frame slot marked as a String)"; ok=0; };
  compile_c test/infer/hash_one_class_each_value.rb hoc.c
  grep -q 'sp_Item \* lv_B[0-9]*_[A-Za-z0-9_]*_it' "$tmp/hoc.c" && grep -q 'sp_Item_describe((sp_Item \*)lv_B[0-9]*_[A-Za-z0-9_]*_it)' "$tmp/hoc.c" || { echo "infer-test: FAIL (#4846 a one-class hash's each_value is not typed)"; ok=0; };
  compile_c test/hc_store_targeted_refresh.rb hstr.c
  grep -Eq 'sp_IntArray_set\(lv_a, _t[0-9]+, _t[0-9]+\), _SP_HCRI[0-9]+\(lv_a\)' "$tmp/hstr.c" || { echo "infer-test: FAIL (a store's slow path in a cached loop reads every cached header again, not its receiver's)"; ok=0; };
  grep -Eq 'sp_FloatArray_set\(lv_f, _t[0-9]+, _t[0-9]+\), _SP_HCRF[0-9]+\(lv_f\)' "$tmp/hstr.c" || { echo "infer-test: FAIL (a Float store's slow path in a cached loop reads every cached header again, not its receiver's)"; ok=0; };
  grep -Eq '\), _SP_HCRI[0-9]+\(_t[0-9]+\); \}' "$tmp/hstr.c" || { echo "infer-test: FAIL (an op-write's slow path in a cached loop reads every cached header again, not its receiver's)"; ok=0; };
  compile_c test/hash_one_class_value_unbox.rb hcu.c
  awk '/^static inline void \*sp_poly_unbox_cls\(.*\)\{/,/^}/' "$tmp/hcu.c" > "$tmp/hcu_u.c";
  grep -Eq 'sp_poly_unbox_cls\(sp_StrPolyHash_get\(lv_h, (lv_B[0-9]*_[A-Za-z0-9_]*_key|\(lv_B[0-9]*_[A-Za-z0-9_]*_key \? sp_String_cstr\(lv_B[0-9]*_[A-Za-z0-9_]*_key\) : NULL\)|sp_strbuf_read\(lv_B[0-9]*_[A-Za-z0-9_]*_key\))\), 0,' "$tmp/hcu.c" && grep -q 'v.cls_id==cls))return v.v.p;' "$tmp/hcu_u.c" && ! grep -q 'sp_class_le' "$tmp/hcu_u.c" || { echo "infer-test: FAIL (a one-class Hash's object read walks the class chain instead of checking the class id inline)"; ok=0; };
  compile_c test/block_param_walk_name_collision.rb bpc.c
  grep -q 'sp_Pt \* lv_B[0-9]*_[A-Za-z0-9_]*_pt = NULL;' "$tmp/bpc.c" || { echo "infer-test: FAIL (a write to a local whose name hashes alike boxed an object walk's block parameter)"; ok=0; };
  compile_c test/obj_array_self_ref_walk.rb osr.c
  grep -q 'sp_PtrArray \* iv_kids;' "$tmp/osr.c" && grep -q 'sp_PtrArray \* lv_q = NULL;' "$tmp/osr.c" && grep -q 'sp_PolyArray \* iv_items;' "$tmp/osr.c" || { echo "infer-test: FAIL (a tree walk ending in each made an object Array polymorphic)"; ok=0; };
  compile_c test/boxed_recv_class_set_binding.rb bcs.c
  grep -q 'sp_int sp_Seq_output(sp_Seq \*self, sp_int lv_col, sp_int lv_shift)' "$tmp/bcs.c" || { echo "infer-test: FAIL (#8530 a call on a boxed receiver bound the parameters of a class it never holds)"; ok=0; };
  compile_c test/class_ancestor_tests_dynamic.rb cat.c
  awk '/^static int sp_class_le_mod\(/,/}$/' "$tmp/cat.c" > "$tmp/cat_le.c";
  grep -q 'sp_class_tab_le(' "$tmp/cat_le.c" && ! grep -q 'sp_class_ancestors(' "$tmp/cat_le.c" || { echo "infer-test: FAIL (a module-aware class test builds the ancestors array)"; ok=0; };
  compile_c test/infer/hash_or_write_index_setter.rb hos.c
  grep -q 'sp_PolyPolyHash \* iv_traps;' "$tmp/hos.c" && grep -q 'sp_PolyPolyHash \* iv_hooks;' "$tmp/hos.c" || { echo "infer-test: FAIL (#4889 an index write into (@h ||= {}) left @h boxed)"; ok=0; };
  grep -q 'sp_OrwMem_poke(sp_OrwMem \*self, sp_int lv_addr, sp_int lv_value)' "$tmp/hos.c" || { echo "infer-test: FAIL (#4889 a Hash index write widened an unrelated user []=)"; ok=0; };
  compile_c test/empty_array_default_takes_caller_kind.rb ead.c
  grep -q 'sp_IntArray \* iv_storage;' "$tmp/ead.c" && grep -q 'sp_StrArray \* iv_list;' "$tmp/ead.c" || { echo "infer-test: FAIL (an empty [] default left the ivar its callers type boxed)"; ok=0; };
  grep -q 'sp_push_other(sp_PolyArray \* lv_a)' "$tmp/ead.c" && grep -q 'sp_untouched(sp_PolyArray \* lv_xs)' "$tmp/ead.c" || { echo "infer-test: FAIL (an empty [] default no longer widens, or lost its poly-array default)"; ok=0; };
  "$SPINEL" test/frozen_literal_warning_op_write.rb -c --no-line-map -o "$tmp/flw.c" 2> "$tmp/flw.err" >/dev/null || { echo "infer-test: FAIL (frozen_literal_warning_op_write: -c)"; ok=0; };
  grep -q '`text` only ever holds frozen string literals' "$tmp/flw.err" && ! grep -Eq '`(s|m)` only ever holds frozen string literals' "$tmp/flw.err" || { echo "infer-test: FAIL (the frozen-literal << warning is wrong about a local an op-write or and-write assigns)"; ok=0; };
  compile_c test/infer/define_method_literal_names_next.rb dmr.c
  grep -q 'sp_sym sp_Maker_s_make(' "$tmp/dmr.c" && grep -q 'sp_int sp_Maker_s_count(' "$tmp/dmr.c" && grep -q 'sp_sym sp_Maker_s_mixed(' "$tmp/dmr.c" || { echo "infer-test: FAIL (a next in a define_method block is read as the enclosing method's return)"; ok=0; };
  compile_c test/string_append_interp_int.rb sai.c
  grep -q 'sp_String_append_n(lv_out, _d[0-9]* + 1, (size_t)(sp_w_int(_d[0-9]* + 1, _t[0-9]*)' "$tmp/sai.c" && ! grep -q 'sp_int_to_s(' "$tmp/sai.c" || { echo "infer-test: FAIL (an appended interpolation builds a String for each Integer part)"; ok=0; };
  SPINEL_SPLIT_STRICT=1 "$SPINEL" --jobs=3 test/dispatch_override_param_list.rb -o "$tmp/split" >/dev/null 2>&1 && "$tmp/split" | cmp -s - test/dispatch_override_param_list.rb.expected || { echo "infer-test: FAIL (#4847 --jobs=3 split build)"; ok=0; };
  SPINEL_SPLIT_STRICT=1 "$SPINEL" --jobs=4 test/instance_method_capture_conditional.rb -o "$tmp/splithm" >/dev/null 2>&1 && "$tmp/splithm" >"$tmp/splithm.out" 2>/dev/null && cmp -s "$tmp/splithm.out" test/instance_method_capture_conditional.rb.expected || { echo "infer-test: FAIL (a split build does not find the method an UnboundMethod held in a variable is of)"; ok=0; };
  "$SPINEL" --int-overflow=promote test/infer/rational_quotient_promote.rb -o "$tmp/ratquo" >/dev/null 2>&1 && [ "$("$tmp/ratquo" 2>&1 | tr '\n' ' ')" = "(9223372036854775808/3) (3/9223372036854775808) (18446744073709551614/1) (18446744073709551616/3) (0/1) (0/1) (1/1) (18446744073709551614/1) 9223372036854775809 (3/2) " ] || { echo "infer-test: FAIL (rational_quotient_promote: under --int-overflow=promote Kernel#Rational's quotient past sp_int is not the big Rational)"; ok=0; };
  "$SPINEL" --int-overflow=promote test/infer/rational_string_subclass_promote.rb -o "$tmp/rssp" >/dev/null 2>&1 && [ "$("$tmp/rssp" 2>&1 | tr '\n' ' ')" = "(9223372036854775808/1) nil (1/3) " ] || { echo "infer-test: FAIL (Rational(x, exception: false) of a String subclass's text past an sp_int is not the big Rational under promote)"; ok=0; };
  "$SPINEL" --int-overflow=promote test/infer/shift_by_float_frozen_promote.rb -o "$tmp/sbff" >/dev/null 2>&1 && "$tmp/sbff" >"$tmp/sbff.out" 2>&1 && [ "$(tr '\n' ' ' <"$tmp/sbff.out")" = "object no v yet object no v yet own nil 2 4 " ] || { echo "infer-test: FAIL (shift_by_float_frozen_promote: an Integer shifted by a Float is no Float)"; ok=0; };
  SP_TIMING=1 SPINEL_SPLIT_STRICT=1 "$SPINEL" --jobs=1 --split-parts=3 test/dispatch_override_param_list.rb -o "$tmp/split1" >/dev/null 2>"$tmp/split1.err" && grep -q "jobs=1 parts=3" "$tmp/split1.err" && "$tmp/split1" | cmp -s - test/dispatch_override_param_list.rb.expected || { echo "infer-test: FAIL (--split-parts with --jobs=1 does not cut the unit)"; return 1; };
  SPINEL_SPLIT_STRICT=1 "$SPINEL" --int-overflow=promote --jobs=3 test/infer/split_build_overflow_mode.rb -o "$tmp/splitov" >/dev/null 2>&1 && [ "$("$tmp/splitov" 2>&1 | tr '\n' ' ')" = "18446744073709551623 36893488147419103232 " ] || { echo "infer-test: FAIL (a split build's parts are not compiled in --int-overflow=promote)"; ok=0; };
  SPINEL_SPLIT_STRICT=1 "$SPINEL" --int-overflow=wrap --jobs=3 test/infer/split_build_overflow_mode.rb -o "$tmp/splitov" >/dev/null 2>&1 && [ "$("$tmp/splitov" 2>&1 | tr '\n' ' ')" = "7 0 " ] || { echo "infer-test: FAIL (a split build's parts are not compiled in --int-overflow=wrap)"; ok=0; };
  SPINEL_SPLIT_STRICT=1 "$SPINEL" --jobs=3 test/infer/split_build_sdk_decls.rb -o "$tmp/splitsdk" >/dev/null 2>&1 && [ "$("$tmp/splitsdk" 2>&1)" = "42" ] || { echo "infer-test: FAIL (a split build refuses an empty declaration, or a struct whose ; follows a #pragma line, as the macOS 27 SDK headers hold)"; ok=0; };
  SPINEL_SPLIT_STRICT=1 "$SPINEL" --jobs=3 test/infer/split_build_long_names.rb -o "$tmp/splitln" >/dev/null 2>&1 && [ "$("$tmp/splitln" 2>&1)" = "42" ] || { echo "infer-test: FAIL (a split build declines a C name of 128 bytes or more: a function, prototype, variable or pointer to function, or a Ruby method's)"; ok=0; };
  SPINEL_SPLIT_STRICT=1 "$SPINEL" --jobs=3 test/dedit_unresolved_call_typed_slot.rb -o "$tmp/splitde" >/dev/null 2>&1 && "$tmp/splitde" > "$tmp/splitde.out" && cmp -s "$tmp/splitde.out" test/dedit_unresolved_call_typed_slot.rb.expected || { echo "infer-test: FAIL (a split build of a program that edits visibility at run time: a part that looks a name up takes the size of sp_dedit_names, declared there without one)"; ok=0; };
  SPINEL_INCREMENTAL_STRICT=1 SPINEL_CACHE_DIR="$tmp/inc_ln" "$SPINEL" --incremental test/infer/split_build_long_names.rb -o "$tmp/splitlni" >/dev/null 2>&1 && [ "$("$tmp/splitlni" 2>&1)" = "42" ] || { echo "infer-test: FAIL (an --incremental build declines a C name of 128 bytes or more)"; ok=0; };
  SPINEL_SPLIT_STRICT=1 SPINEL_KEEP_SPLIT=1 "$SPINEL" --jobs=2 test/dispatch_override_param_list.rb -o "$tmp/splitm" >/dev/null 2>"$tmp/splitm.err"; d=$(sed -n 's/^spinel: split kept at //p' "$tmp/splitm.err");
  { [ -n "$d" ] && cat "$d"/sp_sys_h*.h | grep -q '^# [0-9][0-9]* ".*" 3' && grep -q '^# [0-9][0-9]* "test/dispatch_override_param_list.rb"$' "$d"/sp_part*.c; } || { echo "infer-test: FAIL (#8579 a split build's parts lost the line markers: system headers and the .rb are unmarked)"; ok=0; };
  ! grep -q 'Wnullability-completeness' "$tmp/splitm.err" || { echo "infer-test: FAIL (#8579 a split build's system headers share a file with the program, and Apple clang warns -Wnullability-completeness on its pointers)"; ok=0; };
  { [ -n "$d" ] && grep -q 'SP_CSPLIT_HIDDEN' "$d/sp_split.h"; } || { echo "infer-test: FAIL (split header does not mark promoted static symbols hidden)"; ok=0; };
  case "$d" in "${TMPDIR:-/tmp}"/spinel_split_*) rm -rf "$d";; esac;
  SPINEL_INCREMENTAL_STRICT=1 SPINEL_CACHE_DIR="$tmp/inc_vis" "$SPINEL" --incremental test/dispatch_override_param_list.rb -o "$tmp/splitinc" >/dev/null 2>&1 && "$tmp/splitinc" | cmp -s - test/dispatch_override_param_list.rb.expected || { echo "infer-test: FAIL (--incremental build of split visibility test)"; ok=0; };
  case "$(uname -s)" in
    MINGW*|MSYS*|CYGWIN*) ;;
    Darwin) if command -v nm >/dev/null 2>&1; then
      { nm -g "$tmp/split" >"$tmp/split.sym" && ! grep -Eq ' (_?sp_[A-F][1-7]_|_?_fzl_)' "$tmp/split.sym"; } || { echo "infer-test: FAIL (--jobs split exported promoted static symbols)"; ok=0; };
      { nm -g "$tmp/splitinc" >"$tmp/splitinc.sym" && ! grep -Eq ' (_?sp_[A-F][1-7]_|_?_fzl_)' "$tmp/splitinc.sym"; } || { echo "infer-test: FAIL (--incremental split exported promoted static symbols)"; ok=0; };
    fi ;;
    *) if command -v readelf >/dev/null 2>&1; then
      readelf -sW "$tmp/split" >"$tmp/split.sym" && awk '$5 == "GLOBAL" && $6 == "DEFAULT" && $7 != "UND" && $8 ~ /^(sp_[A-F][1-7]_|_fzl_)/ { bad=1 } END { exit bad+0 }' "$tmp/split.sym" || { echo "infer-test: FAIL (--jobs split exported promoted static symbols)"; ok=0; };
      readelf -sW "$tmp/splitinc" >"$tmp/splitinc.sym" && awk '$5 == "GLOBAL" && $6 == "DEFAULT" && $7 != "UND" && $8 ~ /^(sp_[A-F][1-7]_|_fzl_)/ { bad=1 } END { exit bad+0 }' "$tmp/splitinc.sym" || { echo "infer-test: FAIL (--incremental split exported promoted static symbols)"; ok=0; };
    fi ;;
  esac;
  "$SPINEL" --int-overflow=wrap test/infer/wrap_signed_overflow.rb -o "$tmp/wso" >/dev/null 2>&1 && [ "$("$tmp/wso" 2>&1 | tr '\n' ' ')" = "true true true false " ] || { echo "infer-test: FAIL (--int-overflow=wrap arithmetic is signed C, whose overflow the C compiler may assume away)"; ok=0; };
  compile_c test/infer/file_foreach_block_streams.rb ffbs.c
  grep -q 'sp_file_readlines(' "$tmp/ffbs.c" && { echo "infer-test: FAIL (File.foreach with a block reads the whole file through readlines)"; ok=0; };
  compile_c test/io_each_block_param_typed.rb iebp.c
  for v in lines viaeach chomped chars; do grep -q "sp_StrArray \* lv_$v = " "$tmp/iebp.c" || { echo "infer-test: FAIL (an array a File's each_line/each/each_char block pushes into is not a String array: $v)"; ok=0; }; done;
  for v in bytes cps; do grep -q "sp_IntArray \* lv_$v = " "$tmp/iebp.c" || { echo "infer-test: FAIL (an array a File's each_byte/each_codepoint block pushes into is not an Integer array: $v)"; ok=0; }; done;
  "$SPINEL" test/io_buffer_set_value_boxed.rb -c --no-line-map -o "$tmp/iob.c" >/dev/null 2>&1 && $CC -fsyntax-only -Werror=implicit-function-declaration -Ilib "$tmp/iob.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (the emitted C calls an IO::Buffer function it does not declare)"; ok=0; };
  compile_c test/poly_array_break_no_setjmp.rb pab.c
  awk '/^static .*sp_Board_[a-z_]*\(.*\) \{$/ {b=1} b {print} b && /^}/ {b=0}' "$tmp/pab.c" > "$tmp/pab_board.c";
  [ -s "$tmp/pab_board.c" ] && ! grep -q 'sp_brk_push' "$tmp/pab_board.c" || { echo "infer-test: FAIL (#4916 a break out of a walk over an object array pays a setjmp)"; ok=0; };
  compile_c test/infer/poly_dispatch_out_of_line.rb pdl.c
  [ "$(grep -c '^static .*sp_pd_[0-9a-f_]*(sp_RbVal _t0) {' "$tmp/pdl.c")" = 1 ] && [ "$(grep -o '= sp_pd_[0-9a-f_]*(' "$tmp/pdl.c" | wc -l | tr -d ' ')" = 2 ] || { echo "infer-test: FAIL (#4847 a poly dispatch is not one shared out-of-line function)"; ok=0; };
  grep -q '^static SP_UNUSED SP_NOINLINE .*sp_pd_[0-9a-f_]*(sp_RbVal _t0);' "$tmp/pdl.c" || { echo "infer-test: FAIL (a poly dispatch two sites share is left to the C compiler to copy into each)"; ok=0; };
  compile_c test/infer/poly_dispatch_one_site.rb pd1.c
  [ "$(grep -o '= sp_pd_[0-9a-f_]*(' "$tmp/pd1.c" | wc -l | tr -d ' ')" = 1 ] && grep -q '^static SP_UNUSED sp_[A-Za-z]* sp_pd_[0-9a-f_]*(sp_RbVal _t0, sp_int _t1);' "$tmp/pd1.c" || { echo "infer-test: FAIL (a poly dispatch with one site is kept out of line, though nothing shares it)"; ok=0; };
  compile_c test/infer/poly_dispatch_one_site_kept_out.rb pd1k.c
  for m in finish_the_model_at_last:NOINLINE measure_the_model_again:NOINLINE advance_the_model_once:; do
    f=$(awk -v m="sp_Forest_${m%%:*}(" '/^static .*sp_pd_[0-9a-f_]*\(.*\{/ && index($0, m) {match($0, /sp_pd_[0-9a-f_]*/); print substr($0, RSTART, RLENGTH)}' "$tmp/pd1k.c")
    k=$(grep "^static SP_UNUSED .*$f(.*);" "$tmp/pd1k.c" | grep -c SP_NOINLINE)
    [ -n "$f" ] && [ "$k" = "$([ -n "${m#*:}" ] && echo 1 || echo 0)" ] || { echo "infer-test: FAIL (the one site of ${m%%:*}: out of line outside a loop or on a thread's stack, else the C compiler's to inline)"; ok=0; };
  done
  compile_c test/infer/poly_dispatch_one_site_library.rb pd1l.c
  grep -q '^static SP_UNUSED sp_[A-Za-z]* sp_pd_[0-9a-f_]*(' "$tmp/pd1l.c" || { echo "infer-test: FAIL (a poly dispatch with one site in a method's loop is kept out of line)"; ok=0; };
  "$SPINEL" test/infer/poly_dispatch_one_site_library.rb -c --no-line-map --ext-init init_pd1 --ext-entry Runner.run -o "$tmp/pd1x.c" >/dev/null 2>&1 && grep -q '^static SP_UNUSED SP_NOINLINE .*sp_pd_[0-9a-f_]*(' "$tmp/pd1x.c" && ! grep -q '^static SP_UNUSED sp_[A-Za-z]* sp_pd_[0-9a-f_]*(' "$tmp/pd1x.c" || { echo "infer-test: FAIL (in a library a method's poly dispatch may join the frame of a recursion on its host's small stack)"; ok=0; };
  { for k in Forest Learner; do echo "class $k"; i=0; while [ $i -lt 40 ]; do echo "  def advance_the_model_step_$i(x) = (x * 7 + $i) & 1048575"; i=$((i+1)); done; echo end; done
    echo "h = [Forest.new, Learner.new][ARGV.size]"; echo "x = 1"; i=0; while [ $i -lt 40 ]; do echo "2.times { x = h.advance_the_model_step_$i(x) }"; i=$((i+1)); done; echo "p x"; } > "$tmp/pd40.rb"
  compile_c "$tmp/pd40.rb" pd40.c
  [ "$(grep -c '^static SP_UNUSED sp_[A-Za-z]* sp_pd_[0-9a-f_]*(' "$tmp/pd40.c")" = 32 ] && [ "$(grep -c '^static SP_UNUSED SP_NOINLINE .*sp_pd_[0-9a-f_]*(' "$tmp/pd40.c")" = 8 ] || { echo "infer-test: FAIL (the poly dispatches one body may take in are not bounded)"; ok=0; };
  "$SPINEL" test/infer/poly_dispatch_one_site.rb -c --no-line-map --incremental -o "$tmp/pd1i" >/dev/null 2>&1 && grep -q '^static SP_UNUSED SP_NOINLINE .*sp_pd_[0-9a-f_]*(sp_RbVal _t0, sp_int _t1);' "$tmp/pd1i/program.c" || { echo "infer-test: FAIL (under --incremental the prototype of a poly dispatch depends on how many sites call it)"; ok=0; };
  "$SPINEL" test/infer/poly_dispatch_one_site.rb -c --no-line-map --target=wasm32-wasi -o "$tmp/pd1w.c" >/dev/null 2>&1 && grep -q '^static SP_UNUSED SP_NOINLINE .*sp_pd_[0-9a-f_]*(sp_RbVal _t0, sp_int _t1);' "$tmp/pd1w.c" || { echo "infer-test: FAIL (on wasm a poly dispatch may be inlined into a function with a setjmp)"; ok=0; };
  "$SPINEL" test/infer/poly_dispatch_out_of_line.rb -c -o "$tmp/pdl_lm.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (poly_dispatch_out_of_line: -c with line map)"; ok=0; };
  awk '/^#line /{seen=1; d=1; next} seen && !d && !c && !/^#/ {bad++} {d=0; c=/\\$/} END{exit bad>0}' "$tmp/pdl_lm.c" || { echo "infer-test: FAIL (#4940 a C line after a statement's first is not re-anchored to its Ruby line)"; ok=0; };
  grep -B1 '^static .*sp_pd_[0-9a-f_]*(sp_RbVal _t0) {' "$tmp/pdl_lm.c" | grep -q '^#line 12 "test/infer/poly_dispatch_out_of_line.rb"' || { echo "infer-test: FAIL (#4928 an out-of-line dispatch function does not name the call site it came from)"; ok=0; };
  compile_c test/infer/poly_dispatch_out_of_line_array_subclass.rb pdla.c
  [ "$(grep -c '^static .*sp_pd_[0-9a-f_]*(sp_RbVal _t0) {' "$tmp/pdla.c")" = 1 ] && [ "$(grep -o '= sp_pd_[0-9a-f_]*(' "$tmp/pdla.c" | wc -l | tr -d ' ')" = 2 ] || { echo "infer-test: FAIL (a poly dispatch in a program that subclasses Array is not one shared out-of-line function)"; ok=0; };
}

part_1c() {
  compile_c test/infer/const_get_sites_shared.rb cgs.c
  [ "$(grep -c 'strcmp(_t[0-9]*, "K7")' "$tmp/cgs.c")" = 1 ] && [ "$(grep -o '= sp_pd_[0-9a-f_]*(' "$tmp/cgs.c" | wc -l | tr -d ' ')" = 3 ] || { echo "infer-test: FAIL (#12511 the arms of a run-time const_get are copied at each site, not one shared function)"; ok=0; };
  [ "$(grep -c 'sp_K7_s_v()' "$tmp/cgs.c")" = 1 ] || { echo "infer-test: FAIL (#12511 a class method called on the Class a const_get answers is dispatched at each site, not in one shared function)"; ok=0; };
  compile_c test/infer/class_method_args_sites_shared.rb cms.c
  [ "$(grep -o '? sp_pd_[0-9a-f_]*(' "$tmp/cms.c" | wc -l | tr -d ' ')" = 3 ] && [ "$(grep -o '? sp_pd_[0-9a-f_]*(' "$tmp/cms.c" | sort -u | wc -l | tr -d ' ')" = 1 ] || { echo "infer-test: FAIL (#12511 a class method called with arguments on the Class a const_get answers is dispatched at each site, not in one shared function)"; ok=0; };
  compile_c test/infer/const_get_self_sites_shared.rb cgself.c
  [ "$(grep -c 'strcmp(_t[0-9]*, "K7")' "$tmp/cgself.c")" = 1 ] && [ "$(grep -o '= sp_pd_[0-9a-f_]*(_t[0-9]*, _t[0-9]*)' "$tmp/cgself.c" | wc -l | tr -d ' ')" = 3 ] || { echo "infer-test: FAIL (#12511 the arms of a run-time const_get on self in a class method are copied at each site, not one shared function)"; ok=0; };
  compile_c test/infer/string_handle_initialize_reader.rb shi.c
  grep -q 'sp_Count_initialize(sp_Count \*self, sp_String \* lv_s)' "$tmp/shi.c" && grep -q 'sp_Name_initialize(sp_Name \*self, sp_String \* lv_s)' "$tmp/shi.c" && grep -q 'sp_String \* lv_line = NULL;' "$tmp/shi.c" && grep -q 'sp_Grow_initialize(sp_Grow \*self, sp_String \* lv_s)' "$tmp/shi.c" || { echo "infer-test: FAIL (#6179 an initialize that only reads or keeps its String took the shared handle)"; ok=0; };
  compile_c test/infer/tally_typed.rb tly.c
  grep -q '^static inline sp_IntIntHash \* sp___enum_tally__[0-9]*(' "$tmp/tly.c" && grep -q '^static inline sp_StrIntHash \* sp___enum_tally__[0-9]*(' "$tmp/tly.c" || { echo "infer-test: FAIL (tally over a typed array answers a boxed hash)"; ok=0; };
  compile_c test/infer/enum_omitted_nil_default.rb eond.c
  grep -q '^static inline sp_int sp_first_above(sp_IntArray \* lv_a, sp_int lv_t) {' "$tmp/eond.c" && grep -q 'sp_oint lv__y[0-9]*_found' "$tmp/eond.c" && ! grep -q 'no_false' "$tmp/eond.c" || { echo "infer-test: FAIL (find or max_by without its optional argument kept the arm that argument takes: a boxed find, a __no_false call)"; ok=0; };
  compile_c test/infer/param_narrow_super_route.rb psr.c
  grep -q 'sp_Holder_initialize(sp_Holder \*self, sp_RbVal lv_v)' "$tmp/psr.c" || { echo "infer-test: FAIL (a parameter reached by super was narrowed from the visible calls alone)"; ok=0; };
  grep -Eq 'sp_Plain_initialize\(sp_Plain \*self, sp_o?int lv_v\)' "$tmp/psr.c" || { echo "infer-test: FAIL (the super guard stopped an unrelated parameter narrowing)"; ok=0; };
  compile_c test/infer/ivar_typed_array_meets_boxed_array.rb tmb.c
  grep -q 'sp_PolyArray \* iv_xs;' "$tmp/tmb.c" || { echo "infer-test: FAIL (#5521 a slot holding only Arrays widened to a boxed value)"; ok=0; };
  grep -q 'sp_RbVal iv_ys;' "$tmp/tmb.c" || { echo "infer-test: FAIL (#4196 two typed array kinds no longer box)"; ok=0; };
  [ "$(grep -c 'sp_PolyArray \* iv_items;' "$tmp/tmb.c")" = 3 ] || { echo "infer-test: FAIL (#5521 a transplanted copy of a module's array ivar widened to a boxed value)"; ok=0; };
  compile_c test/infer/ivar_setter_unrelated_class_same_name.rb isu.c
  grep -A2 '^struct sp_State_s {' "$tmp/isu.c" | grep -q 'sp_PtrArray \* iv_t;' || { echo "infer-test: FAIL (a setter called on another class kept a same-named ivar's table boxed)"; ok=0; };
  grep -A2 '^struct sp_Ctx_s {' "$tmp/isu.c" | grep -q 'sp_FloatArray \* iv_t;' || { echo "infer-test: FAIL (a row of a boxed same-named table widened the setter's ivar)"; ok=0; };
  grep -A2 '^struct sp_Memo_s {' "$tmp/isu.c" | grep -q 'sp_FloatArray \* iv_t;' || { echo "infer-test: FAIL (a memoized same-named ivar in another class is not its own Float array)"; ok=0; };
  compile_c test/reader_read_only_no_copy.rb rro.c
  grep -Eq 'sp_strbuf_read\(_t|\? sp_String_cstr\(_t' "$tmp/rro.c" || { echo "infer-test: FAIL (a read-only reader read still copies the whole String)"; ok=0; };
  [ "$(grep -c 'sp_str_concat(sp_String_cstr' "$tmp/rro.c")" -le 2 ] || { echo "infer-test: FAIL (a read-only reader read copies where it need not)"; ok=0; };
  compile_c test/setbyte_handle_in_place.rb sbh.c
  grep -qE 'sp_str_setbyte_cow\(_p|sp_String_setbyte\(' "$tmp/sbh.c" || { echo "infer-test: FAIL (setbyte on a handle still reads the whole String out)"; ok=0; };
  awk '/while \\(\\(lv_i < 16LL\\)\\)/{f=1} f{print} f&&/^  }/{exit}' "$tmp/sbh.c" | grep -q 'sp_str_concat' && { echo "infer-test: FAIL (a setbyte loop copies the String per write)"; ok=0; };
  compile_c test/renarrow_resets_return.rb rrr.c
  grep -q 'sp_int sp_Rng_next_u32(' "$tmp/rrr.c" || { echo "infer-test: FAIL (a self-referential ivar through a return stayed boxed)"; ok=0; };
  grep -q 'sp_float sp_Rng_uniform(' "$tmp/rrr.c" || { echo "infer-test: FAIL (the Float built from it stayed boxed)"; ok=0; };
  compile_c test/infer/io_buffer_get_value_unbound_offset.rb gvu.c
  grep -q 'sp_int sp_Machine_twice(sp_Machine \*self, sp_int lv_x) {' "$tmp/gvu.c" && grep -q 'sp_int sp_Machine_step(sp_Machine \*self, sp_int lv_a) {' "$tmp/gvu.c" || { echo "infer-test: FAIL (a get_value read before its offset was bound boxed a call cycle)"; ok=0; };
  if [ "$SPINEL_INT_BITS" != 32 ]; then
    compile_c test/io_buffer_get_value_s64_word.rb s64w.c
    grep -qE '^static [^(]* sp_int sp_s_at\(' "$tmp/s64w.c" && grep -qE '^static [^(]* sp_int sp_max_s\(' "$tmp/s64w.c" && ! grep -qE 'sp_IOBuffer_get_x\([^,]*, 1[13],' "$tmp/s64w.c" || { echo "infer-test: FAIL (an IO::Buffer :s64/:S64 read, a machine word, read boxed)"; ok=0; };
    grep -qE 'return sp_IOBuffer_load_i\(lv_b, 11, ' "$tmp/s64w.c" && grep -qE 'return sp_IOBuffer_load_i\(lv_b, 13, ' "$tmp/s64w.c" && ! grep -qE 'sp_IOBuffer_get_i\([^,]*, 1[13],' "$tmp/s64w.c" || { echo "infer-test: FAIL (an IO::Buffer :s64/:S64 read is not the inline load)"; ok=0; };
    grep -qE '^static [^(]* sp_RbVal sp_u_at\(' "$tmp/s64w.c" || { echo "infer-test: FAIL (an IO::Buffer :u64 read, which can be past the word, no longer reads boxed)"; ok=0; };
  fi;
  compile_c test/index_opassign_fused.rb iof.c
  grep -qE 'sp_IntArray \* _t[0-9]+ = lv_counts; .*(->frozen && \(unsigned long long\)|\(unsigned long long\)_t[0-9]+ < \(unsigned long long\)_hcwn?[0-9_]+\))' "$tmp/iof.c" || { echo "infer-test: FAIL (an Integer slot's op-assign still reads and writes through two bounds checks)"; ok=0; };
  grep -qE 'sp_FloatArray \* _t[0-9]+ = lv_zsum; .*(->frozen && \(unsigned long long\)|\(unsigned long long\)_t[0-9]+ < \(unsigned long long\)_hcwn?[0-9_]+\))' "$tmp/iof.c" || { echo "infer-test: FAIL (a Float slot's op-assign with a typed-array RHS is not folded in place)"; ok=0; };
  grep -E 'sp_IntArray \* _t[0-9]+ = lv_g;' "$tmp/iof.c" | grep -q -- '->frozen &&' && { echo "infer-test: FAIL (an op-assign whose RHS runs code was folded through an element pointer)"; ok=0; };
  grep -q 'sp_IntArray \* _t\([0-9][0-9]*\) = self->iv_a; SP_GC_ROOT(_t\1)' "$tmp/iof.c" || { echo "infer-test: FAIL (an op-assign's receiver is unrooted while a key that can reassign it runs)"; ok=0; };
  compile_c test/ivar_index_opassign_builtin_key.rb iobk.c
  awk '/^[a-z].* sp_(Hist_by_buffer|Hist_by_string|Hist_by_number|by_reader)\(.*\{$/,/^}/' "$tmp/iobk.c" | grep -qE '_t[0-9]+ = (self|\(lv_h\))->iv_(hz|cnt); (SP_GC_ROOT\(|_gcf\.v\[[0-9]+\] = SP_GC_SLOT_PTR\()' && { echo "infer-test: FAIL (an ivar's or a reader's op-assign receiver is rooted per pass beside a key that only reads)"; ok=0; };
  awk '/^[a-z].* sp_Hist_by_value\(.*\{$/,/^}/' "$tmp/iobk.c" | grep -qE 'SP_GC_ENTRY_PTR\(_t[0-9]+\)|SP_GC_ROOT\(_t[0-9]+\)|SP_GC_SLOT_PTR\(_t[0-9]+\)' || { echo "infer-test: FAIL (a value-form op-assign's receiver is unrooted while the parent expression's call can replace it)"; ok=0; };
  compile_c test/ivar_index_opassign_reopened_key.rb iork.c
  test "$(grep -cE '_t[0-9]+ = (self|\(lv_h\))->iv_hz; SP_GC_ROOT' "$tmp/iork.c")" -ge 5 || { echo "infer-test: FAIL (an op-assign's receiver lost its root beside a key whose builtin name the program redefines)"; ok=0; };
  compile_c test/float_opassign_nil_marked.rb fonm.c
  awk '/^[a-z].* sp_zero_then_add\(.*\{$/,/^}/' "$tmp/fonm.c" | grep -qE 'SP_LIKELY\(\(unsigned long long\)_t[0-9]+ < \(unsigned long long\)_hcwn[0-9_]+\)' || { echo "infer-test: FAIL (a Float op-assign in a cached loop is not folded below the nil-free length of an array analyze marks as able to hold nil)"; ok=0; };
  awk '/^[a-z].* sp_tail_mul\(.*\{$/,/^}/' "$tmp/fonm.c" | grep -qE '!SP_MAY_NIL\(_t[0-9]+\) && ' || { echo "infer-test: FAIL (a Float op-assign outside a cached loop is not folded for an array analyze marks as able to hold nil)"; ok=0; };
  compile_c test/loop_array_header_cache.rb lahc.c
  grep -qE '^#define _SP_HCR[0-9]+\(\) .*lv_bins.*lv_counts.*lv_vals.*lv_sums' "$tmp/lahc.c" || { echo "infer-test: FAIL (a loop that only indexes typed arrays still reads their headers at every access)"; ok=0; };
  grep -E '^#define _SP_HCR' "$tmp/lahc.c" | grep -q -w 'lv_cur' && { echo "infer-test: FAIL (an array local the loop reassigns was read through a cached header)"; ok=0; };
  grep -E '^#define _SP_HCR' "$tmp/lahc.c" | grep -q -w 'self->iv_v' && { echo "infer-test: FAIL (an ivar the loop writes was read through a cached header)"; ok=0; };
  compile_c test/array_push_header_cache.rb aphc.c
  awk '/^[a-z].* sp_score\(.*\{$/,/^}/' "$tmp/aphc.c" | grep -qE 'sp_IntArray_push\(lv_cf, lv_t\); _SP_HCRI[0-9]+\(lv_cf\);' || { echo "infer-test: FAIL (a push in a loop drops the cached headers of the arrays the loop reads)"; ok=0; };
  awk '/^[a-z].* sp_bfs\(.*\{$/,/^}/' "$tmp/aphc.c" | grep -qE '_SP_HCRI[0-9]+\(lv_q\);' && awk '/^[a-z].* sp_bfs\(.*\{$/,/^}/' "$tmp/aphc.c" | grep -qE '_hcd[0-9]+_[0-9]+\[lv_i\]' || { echo "infer-test: FAIL (a queue loop that pushes onto the array it walks is not cached, or does not read its header again after the push)"; ok=0; };
  awk '/^[a-z].* sp_paren_split\(.*\{$/,/^}/' "$tmp/aphc.c" | grep -qE '_SP_HCRI[0-9]+\(lv_evens\);' && awk '/^[a-z].* sp_paren_split\(.*\{$/,/^}/' "$tmp/aphc.c" | grep -qE '_SP_HCRI[0-9]+\(lv_odds\);' || { echo "infer-test: FAIL (a parenthesized push in a cached loop does not read its header again)"; ok=0; };
  for f in value_if value_ternary two_values; do awk "/^[a-z].* sp_$f\\(.*\\{\$/,/^}/" "$tmp/aphc.c" | grep -q '^#define _SP_HCR' && { echo "infer-test: FAIL (a push whose value is read, or of two values, was cached: $f)"; ok=0; }; done;
  grep -qE '^#define _SP_HCR[0-9]+\(\) .*lv_qv.*lv_qk.*lv_qs' "$tmp/lahc.c" || { echo "infer-test: FAIL (a class test on a scalar kept a loop from caching its arrays' headers)"; ok=0; };
  compile_c test/range_step_header_cache.rb rshc.c
  awk '/^[a-z].* sp_sieve\(.*\{$/,/^}/' "$tmp/rshc.c" | grep -qE '_hcd[0-9]+_[0-9]+\[_t[0-9]+\] = _t[0-9]+; else sp_IntArray_set\(lv_primes' || { echo "infer-test: FAIL (an Integer Range's step(k) { } still reads its array's header at every store, and the upto around it lost its cache)"; ok=0; };
  awk '/^[a-z].* sp_swaps\(.*\{$/,/^}/' "$tmp/rshc.c" | grep -q '^#define _SP_HCR' && { echo "infer-test: FAIL (a step loop that reassigns its array local read it through a cached header)"; ok=0; };
  compile_c test/loop_string_getbyte_unheld.rb lsgu.c
  for f in total edges uncached; do awk "/^[a-z].* sp_$f\\(.*\\{\$/,/^}/" "$tmp/lsgu.c" | grep -qE 'getbyte_opt\((sp_String_cstr|sp_strbuf_read)\(lv_rows\), ' || { echo "infer-test: FAIL (String#getbyte with an arithmetic index does not read its receiver where the call needs it: $f)"; ok=0; }; done;
  awk '/^[a-z].* sp_(total|edges|uncached)\(.*\{$/,/^}/' "$tmp/lsgu.c" | grep -qE 'SP_GC_ROOT\(_t|SP_GC_SLOT_PTR\(_t' && { echo "infer-test: FAIL (String#getbyte with an arithmetic index fetches and roots its receiver's bytes ahead of the index)"; ok=0; };
  awk '/^[a-z].* sp_built\(.*\{$/,/^}/' "$tmp/lsgu.c" | grep -qE 'sp_int _t([0-9]+) = [^;]*; sp_str_getbyte_opt\((sp_String_cstr|sp_strbuf_read)\(lv_rows\), _t\1\)' || { echo "infer-test: FAIL (String#getbyte with an index that allocates does not run the index ahead of the receiver's read)"; ok=0; };
  compile_c test/begin_while_locals_not_volatile.rb bwv.c
  grep -qE 'volatile .* lv_(sum|v|f|n) ' "$tmp/bwv.c" && { echo "infer-test: FAIL (a local a handler-less begin ... end while writes was declared volatile)"; ok=0; };
  grep -qE 'volatile sp_int lv_x ' "$tmp/bwv.c" || { echo "infer-test: FAIL (a local a begin with a rescue writes lost its volatile)"; ok=0; };
  compile_c test/poly_user_relop_no_coerce.rb urn.c
  grep -q 'SP_INSTALL_HOOK(sp_user_binop_hook, sp_user_binop_dispatch);' "$tmp/urn.c" || { echo "infer-test: FAIL (a class ordering itself with < and no coerce has no binop table for a boxed comparison)"; ok=0; };
  compile_c test/loop_bounded_index_read.rb lbi.c
  grep -qE '_hcd[0-9]+_[0-9]+\[lv_i\]' "$tmp/lbi.c" && grep -qE '_hcd[0-9]+_[0-9]+\[lv_j\]' "$tmp/lbi.c" || { echo "infer-test: FAIL (a read bounded by its loop's own i < a.length test still tests its index)"; ok=0; };
  grep -qE '_hcd[0-9]+_[0-9]+\[lv_(m|q|r|w|x|y|z)\]' "$tmp/lbi.c" && { echo "infer-test: FAIL (a read whose index the loop does not keep in range lost its bounds test)"; ok=0; };
  grep -qE 'while \((\(\{ .*; )?\(lv_i < _hcl[0-9]+_[0-9]+\)' "$tmp/lbi.c" || { echo "infer-test: FAIL (a loop that reads a[i] untested does not test i against the cached length)"; ok=0; };
  compile_c test/hc_user_call_quiet.rb ucq.c
  awk '/^[a-z].* sp_best\(.*\{$/,/^}/' "$tmp/ucq.c" | grep -qE '_hcd[0-9]+_[0-9]+\[lv_i\]' && awk '/^[a-z].* sp_best\(.*\{$/,/^}/' "$tmp/ucq.c" | grep -q 'lv_v = sp_leaf(' || { echo "infer-test: FAIL (a loop that calls a method which only reads and computes lost its cached headers)"; ok=0; };
  compile_c test/gc_root_elide_ptr_param.rb grp.c
  awk '/^[a-z].* sp_weight\(.*\{$/,/^}/' "$tmp/grp.c" | grep -q 'return' && ! awk '/^[a-z].* sp_weight\(.*\{$/,/^}/' "$tmp/grp.c" | grep -q '_gcf' || { echo "infer-test: FAIL (a method whose body cannot collect still builds a GC frame for its Array parameter)"; ok=0; };
  awk '/^[a-z].* sp_rb_at\(.*\{$/,/^}/' "$tmp/grp.c" | grep -q 'SP_GC_ENTRY_PTR(lv_a)' || { echo "infer-test: FAIL (a parameter read ahead of an allocating argument in one call lost its root)"; ok=0; };
  compile_c test/each_cached_elem_in_place.rb ecp.c
  awk '/^[a-z].* sp_rb_fill_hist\(.*\{$/,/^}/' "$tmp/ecp.c" | grep -qE '_k = _hcd[0-9]+_[0-9]+\[_t[0-9]+\];' || { echo "infer-test: FAIL (an Integer array's each in a cached loop tests each element against its nil-free length)"; ok=0; };
  awk '/^[a-z].* sp_dot_rows\(.*\{$/,/^}/' "$tmp/ecp.c" | grep -qE '_w = _hcd[0-9]+_[0-9]+\[_t[0-9]+\];' || { echo "infer-test: FAIL (a Float array's each in a cached loop tests each element against its nil-free length)"; ok=0; };
  compile_c test/gc_root_elide_two_ptr_params.rb grp2.c
  awk '/^[a-z].* sp_lml\(.*\{$/,/^}/' "$tmp/grp2.c" | grep -q 'return' && ! awk '/^[a-z].* sp_lml\(.*\{$/,/^}/' "$tmp/grp2.c" | grep -q '_gcf' || { echo "infer-test: FAIL (a method that reads two Array parameters and cannot collect still builds a GC frame)"; ok=0; };
  awk '/^[a-z].* sp_lmlb\(.*\{$/,/^}/' "$tmp/grp2.c" | grep -q 'return' && ! awk '/^[a-z].* sp_lmlb\(.*\{$/,/^}/' "$tmp/grp2.c" | grep -q '_gcf' || { echo "infer-test: FAIL (a block parameter's root ahead of two Array parameters' kept their GC frame)"; ok=0; };
  awk '/^[a-z].* sp_mix\(.*\{$/,/^}/' "$tmp/grp2.c" | grep -q 'SP_GC_ENTRY_PTR(lv_a)' && awk '/^[a-z].* sp_mix\(.*\{$/,/^}/' "$tmp/grp2.c" | grep -q 'SP_GC_ENTRY_PTR(lv_b)' || { echo "infer-test: FAIL (two Array parameters read ahead of an allocating argument lost a root)"; ok=0; };
  compile_c test/hc_user_call_grows.rb ucg.c
  awk '/^[a-z].* sp_rb_read_while_shrinking\(.*\{$/,/^}/' "$tmp/ucg.c" | grep -q 'sp_shrink(lv_a)' && ! awk '/^[a-z].* sp_rb_read_while_shrinking\(.*\{$/,/^}/' "$tmp/ucg.c" | grep -q '_hcd' || { echo "infer-test: FAIL (a loop that calls a method which may change an array keeps cached headers: the region takes only quiet methods)"; ok=0; };
  compile_c test/hc_user_call_proofs.rb ucp.c
  awk '/^[a-z].* sp_rb_read_after_cut\(.*\{$/,/^}/' "$tmp/ucp.c" | grep -q 'sp_cut(' && ! awk '/^[a-z].* sp_rb_read_after_cut\(.*\{$/,/^}/' "$tmp/ucp.c" | grep -qE '_hcd[0-9]+_[0-9]+\[lv_i\]' || { echo "infer-test: FAIL (a loop read a[i] untested past a call to a method that can cut the array)"; ok=0; };
  grep -qE 'lv_(m|q|r|w|y|z) < _hcl' "$tmp/lbi.c" && { echo "infer-test: FAIL (a loop whose index is not kept in range tests it against the cached length)"; ok=0; };
  compile_c test/index_read_under_size_local.rb irs.c
  grep -q 'sp_int lv_kk = 0;' "$tmp/irs.c" && grep -q 'sp_int lv_sx = 0;' "$tmp/irs.c" || { echo "infer-test: FAIL (a read under n = a.size, or under a loop that only grows an array, is still nil-capable)"; ok=0; };
  compile_c test/loop_bounded_index_polls.rb lbp.c
  grep -F 'while (({ if (SP_UNLIKELY(SP_SAFEPOINT_POLL())) sp_safepoint(), _SP_HCR' "$tmp/lbp.c" | grep -qF 'sp_fin_run_pending(), _SP_HCR' && grep -qE '_hcd[0-9]+_[0-9]+\[lv_i\]' "$tmp/lbp.c" || { echo "infer-test: FAIL (a loop that reads a[i] untested does not poll ahead of its i < a.length test)"; ok=0; };
  awk '/^[a-z].* sp_total\(.*\{$/,/^}/' "$tmp/lbp.c" | awk 'f { print; exit } /while \(\(\{/ { f = 1 }' | grep -qE 'SP_SAFEPOINT_POLL|SP_FIN_POLL|sp_fin_run_pending' && { echo "infer-test: FAIL (a loop that reads a[i] untested polls between its test and the read)"; ok=0; };
  awk '/^[a-z].* sp_back\(.*\{$/,/^}/' "$tmp/lbp.c" | grep -qE 'sp_fin_run_pending\(\), _SP_HCR' || { echo "infer-test: FAIL (a cached loop does not read its headers again after a finalizer runs)"; ok=0; };
  compile_c test/loop_chunked_polls.rb lcr.c
  compile_c test/loop_slow_pass_trap.rb lst.c
  awk '/^[a-z].* sp_W_top_map\(.*\{$/,/^}/' "$tmp/lst.c" | grep -q 'sp_sig_' || { echo "infer-test: FAIL (a map whose pass reads what a String holds takes no signal poll at its step)"; ok=0; };
  awk '/^[a-z].* sp_tight_sum\(.*\{$/,/^}/' "$tmp/lst.c" | grep -q 'sp_sig_' && { echo "infer-test: FAIL (a map whose pass reads no String's characters takes a signal poll at each step)"; ok=0; };
  compile_c test/slow_pass_safepoint.rb sps.c
  [ "$(awk '/^[a-z].* sp_nested_walk\(.*\{$/,/^}/' "$tmp/sps.c" | grep -c 'SP_SAFEPOINT_POLL')" -ge 2 ] || { echo "infer-test: FAIL (a nested walk whose pass reads what a String holds leaves its safepoint poll to the enclosing loop)"; ok=0; };
  awk '/^[a-z].* sp_slow_map\(.*\{$/,/^}/' "$tmp/sps.c" | grep -q 'SP_SAFEPOINT_POLL' || { echo "infer-test: FAIL (a map whose pass reads what a String holds takes no safepoint poll at its step)"; ok=0; };
  awk '/^[a-z].* sp_tight_map\(.*\{$/,/^}/' "$tmp/sps.c" | grep -qE 'SP_SAFEPOINT_POLL|sp_fin_pending|sp_sig_' && { echo "infer-test: FAIL (a map whose pass reads no String's characters polls at each step)"; ok=0; };
  awk '/^[a-z].* sp_psum\(.*\{$/,/^}/' "$tmp/lcr.c" | grep -qE '\} while \(SP_CHUNK_MORE\(lv_[ij], <, _pr[0-9]+\)\);' || { echo "infer-test: FAIL (a proved loop in a threaded program polls at each pass, not once per run)"; ok=0; };
  awk '/^[a-z].* sp_Box_sum_to\(.*\{$/,/^}/' "$tmp/lcr.c" | grep -qE '\} while \(SP_CHUNK_MORE\(lv_[ij], <, _pr[0-9]+\)\);' || { echo "infer-test: FAIL (a loop counted to an instance variable's bound polls at each pass, not once per run)"; ok=0; };
  awk '/^[a-z].* sp_Box_sum_lowered\(.*\{$/,/^}/' "$tmp/lcr.c" | grep -q '_pr[0-9]* = ' && { echo "infer-test: FAIL (a loop whose body lowers its bound with &&= runs in chunks to the old bound)"; ok=0; };
  awk '/^[a-z].* sp_(rb_)?char_count\(.*\{$/,/^}/' "$tmp/lcr.c" | grep -q '_pr[0-9]* = ' && { echo "infer-test: FAIL (a loop whose pass counts a String's characters runs 1024 of them between polls)"; ok=0; };
  awk '/^[a-z].* sp_(rb_)?char_rows\(.*\{$/,/^}/' "$tmp/lcr.c" | grep -qF 'while (({ if (SP_UNLIKELY(SP_SAFEPOINT_POLL())) sp_safepoint(), _SP_HCR' || { echo "infer-test: FAIL (a nested loop whose pass counts a String's characters leaves its polls to the enclosing loop)"; ok=0; };
  for f in yield_chars yield_grow; do awk "/^[a-z].* sp_(rb_)?$f\\(.*\\{\$/,/^}/" "$tmp/lcr.c" | grep -qF 'while (({ if (SP_UNLIKELY(SP_SAFEPOINT_POLL())) sp_safepoint(), ' || { echo "infer-test: FAIL (a nested loop whose yield splices in a block that counts characters or grows its array leaves its polls to the enclosing loop: $f)"; ok=0; }; done;
  "$SPINEL" test/loop_chunked_polls.rb --int-overflow=wrap -c --no-line-map -o "$tmp/lcw.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (loop_chunked_polls: -c wrap)"; ok=0; };
  awk '/^[a-z].* sp_Box_sum_to\(.*\{$/,/^}/' "$tmp/lcw.c" | grep -qF '= SP_CHUNK_RUN(lv_j, self->iv_n, 1024, 1LL, 1, 0);' || { echo "infer-test: FAIL (a chunked loop's run is not SP_CHUNK_RUN, whose wrap form counts its passes so a variable that wraps past its bound reaches a poll)"; ok=0; };
  compile_c test/iter_chunked_polls.rb icp.c
  for f in isum wsum byte_total; do awk "/^[a-z].* sp_$f\\(.*\\{\$/,/^}$/" "$tmp/icp.c" | grep -q 'sp_chunk_run_end(' || { echo "infer-test: FAIL (a block loop the region holds polls at each pass, not once per run: $f)"; ok=0; }; done;
  awk '/^[a-z].* sp_lens\(.*\{$/,/^}/' "$tmp/icp.c" | grep -q 'sp_chunk_run_end(' && { echo "infer-test: FAIL (a block loop whose pass counts a String's characters runs 1024 of them between polls)"; ok=0; };
  awk '/^[a-z].* sp_(rb_)?fill\(.*\{$/,/^}/' "$tmp/icp.c" | grep -q 'SP_CHUNK_FITS(' || { echo "infer-test: FAIL (a times whose block stores into an array has no plain loop, though no store grows its count)"; ok=0; };
  awk '/^[a-z].* sp_(rb_)?copy\(.*\{$/,/^}$/' "$tmp/icp.c" | grep -q 'sp_chunk_run_end(' || { echo "infer-test: FAIL (an each_with_index whose block stores into an array polls at each pass)"; ok=0; };
  awk '/^[a-z].* sp_(rb_)?copy\(.*\{$/,/^}$/' "$tmp/icp.c" | grep -q 'SP_CHUNK_FITS(' && { echo "infer-test: FAIL (an each_with_index whose block stores into an array runs a plain loop with no poll, though the store may grow the length it walks)"; ok=0; };
  awk '/^[a-z].* sp_until_zero\(.*\{$/,/^}/' "$tmp/icp.c" | grep -q 'sp_chunk_run_end(' || { echo "infer-test: FAIL (a block loop whose pass may raise polls at each pass, so a raise mid-run is not tested)"; ok=0; };
  compile_c test/range_each_chunked_polls.rb rcp.c
  for f in rsum revens rfill runtil_zero; do awk "/^[a-z].* sp_$f\\(.*\\{\$/,/^}/" "$tmp/rcp.c" | grep -q 'sp_chunk_run_end(' || { echo "infer-test: FAIL (an Integer Range's each in a block loop's region polls at each pass, not once per run: $f)"; ok=0; }; done;
  awk '/^[a-z].* sp_rfill\(.*\{$/,/^}/' "$tmp/rcp.c" | grep -q 'SP_CHUNK_FITS(' || { echo "infer-test: FAIL (a Range's each whose block stores into an array has no plain loop, though no store moves the Range's end)"; ok=0; };
  compile_c test/int_walks_chunked_polls.rb iwc.c
  for f in isum lsum pcount usum dsum ssum ievens ufill iuntil_zero; do awk "/^[a-z].* sp_$f\\(.*\\{\$/,/^}/" "$tmp/iwc.c" | grep -q 'sp_chunk_run_end(' || { echo "infer-test: FAIL (an inclusive Range's each, upto, downto or a Range's step in a block loop's region polls at each pass, not once per run: $f)"; ok=0; }; done;
  awk '/^[a-z].* sp_ufill\(.*\{$/,/^}/' "$tmp/iwc.c" | grep -q 'SP_CHUNK_FITS(' || { echo "infer-test: FAIL (an upto whose block stores into an array has no plain loop, though no store moves its limit)"; ok=0; };
  compile_c test/range_local_other_scope_param.rb rlo.c
  awk '/^[a-z].* sp_walk_lit\(.*\{$/,/^}/' "$tmp/rlo.c" | grep -q 'sp_chunk_run_end(' || { echo "infer-test: FAIL (another method's parameter of the same name keeps a Range local from reading as its literal: its each polls at each pass)"; ok=0; };
  awk '/^[a-z].* sp_take_lit\(.*\{$/,/^}/' "$tmp/rlo.c" | grep -q 'sp_range_first_n(' || { echo "infer-test: FAIL (another method's parameter of the same name keeps a Range local from reading as its literal: its take leaves the literal's prefix)"; ok=0; };
  grep -q '/\*@CP' "$tmp/icp.c" "$tmp/lcr.c" "$tmp/lcw.c" "$tmp/rcp.c" "$tmp/iwc.c" "$tmp/rlo.c" && { echo "infer-test: FAIL (a block loop's poll marks were left in the C)"; ok=0; };
  "$SPINEL" test/iter_chunked_polls.rb -c -o "$tmp/icl.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (iter_chunked_polls: -c with the line map)"; ok=0; };
  for f in isum wsum byte_total; do awk "/^[a-z].* sp_$f\\(.*\\{\$/,/^}$/" "$tmp/icl.c" | grep -q 'sp_chunk_run_end(' || { echo "infer-test: FAIL (with the line map's #line directives in its body, a block loop polls at each pass: $f)"; ok=0; }; done;
  "$SPINEL" test/iter_chunked_polls.rb --int-overflow=promote -c --no-line-map -o "$tmp/icpp.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (iter_chunked_polls: -c promote)"; ok=0; };
  awk '/^[a-z].* sp_fsum\(.*\{$/,/^}/' "$tmp/icpp.c" | grep -q '_hcl' || { echo "infer-test: FAIL (a Float Array's walk under promote is not held by a region)"; ok=0; };
  awk '/^[a-z].* sp_fsum\(.*\{$/,/^}/' "$tmp/icpp.c" | grep -q 'sp_chunk_run_end(' && { echo "infer-test: FAIL (a block loop under promote, where no region loop takes runs (hc_subtree_slow), runs 1024 passes between polls)"; ok=0; };
  compile_c test/loop_bounded_index_nested.rb lbn.c
  grep -qE '_hcd[0-9]+_[0-9]+\[lv_e\]' "$tmp/lbn.c" && grep -qE '_hcd[0-9]+_[0-9]+\[lv_ie\]' "$tmp/lbn.c" && grep -qE '_hcd[0-9]+_[0-9]+\[lv_B[0-9]*_[A-Za-z0-9_]*_wi\]' "$tmp/lbn.c" || { echo "infer-test: FAIL (a while nested in a cached loop is not proved by its own i < a.length test)"; ok=0; };
  grep -qE 'while \(\(lv_e < _hcl[0-9]+_[0-9]+\)\) \{' "$tmp/lbn.c" || { echo "infer-test: FAIL (a nested loop proved by its i < a.length test that stores no element polls in its own condition)"; ok=0; };
  compile_c test/loop_bounded_index_nested_quiet.rb lbq.c
  awk '/^[a-z].* sp_quiet_hist\(.*\{$/,/^}/' "$tmp/lbq.c" | grep -qE '^ +if \(SP_UNLIKELY\(SP_SAFEPOINT_POLL\(\)\)\) sp_safepoint\(\), _SP_HCR' || { echo "infer-test: FAIL (the loop enclosing a quiet nested loop does not poll at its back-edge)"; ok=0; };
  grep -F 'while (({ if (SP_UNLIKELY(SP_SAFEPOINT_POLL())) sp_safepoint(), _SP_HCR' "$tmp/lbq.c" | grep -qE '\(lv_se < _hcl[0-9]+_[0-9]+\)' || { echo "infer-test: FAIL (a nested loop that stores an element does not poll ahead of its i < a.length test)"; ok=0; };
  grep -qE '_hcd[0-9]+_[0-9]+\[lv_(o|ob|oi|mi)\]' "$tmp/lbn.c" && { echo "infer-test: FAIL (a loop read a[i] untested after a nested loop polled, where the array can have shrunk)"; ok=0; };
  compile_c test/times_len_index_read.rb tli.c
  for v in 'int lv_B[0-9]*_p[0-9]*sum_len_[0-9]*_k' 'int lv_B[0-9]*_p[0-9]*sum_size_local_[0-9]*_v' 'float lv_B[0-9]*_p[0-9]*scale_floats_[0-9]*_x' 'int lv_B[0-9]*_p[0-9]*skip_one_[0-9]*_w' 'int lv_B[0-9]*_p[0-9]*grow_each_[0-9]*_g'; do
    grep -q "^    sp_$v = " "$tmp/tli.c" || { echo "infer-test: FAIL (an element a.length.times reads at its count is still nil-capable: $v)"; ok=0; }; done;
  for v in 'shrinking_[0-9]*_x' 'shrinking_call_[0-9]*_y' 'moved_[0-9]*_z' 'stale_length_[0-9]*_q' 'with_gap_[0-9]*_h'; do
    grep -q "^    sp_oint lv_B[0-9]*_p[0-9]*$v = " "$tmp/tli.c" || { echo "infer-test: FAIL (a read a.length.times may not keep in range lost its nil: $v)"; ok=0; }; done;
  compile_c test/times_len_inner_loop.rb tlo.c
  for f in fill weigh first_over; do
    body=$(awk "/^[a-z].* sp_(rb_)?$f\\(.*\\{\$/,/^}/" "$tmp/tlo.c");
    [ "$(printf '%s\n' "$body" | grep -c 'SP_SAFEPOINT_POLL')" = 1 ] || { echo "infer-test: FAIL (an inner a.length.times polls at each pass: $f)"; ok=0; };
    printf '%s\n' "$body" | grep -qE '_hcd[0-9]+_[0-9]+\[lv_B[0-9]+_[A-Za-z0-9_]*_e\]' || { echo "infer-test: FAIL (an inner a.length.times still tests a[e]: $f)"; ok=0; }; done;
  for f in popping shifted pairs; do
    body=$(awk "/^[a-z].* sp_(rb_)?$f\\(.*\\{\$/,/^}/" "$tmp/tlo.c");
    [ "$(printf '%s\n' "$body" | grep -c 'SP_SAFEPOINT_POLL')" -ge 2 ] || { echo "infer-test: FAIL (an inner a.length.times that may shrink a, moves e or holds a block left its poll: $f)"; ok=0; };
    printf '%s\n' "$body" | grep -qE '_hcd[0-9]+_[0-9]+\[lv_B[0-9]+_[A-Za-z0-9_]*_e\]' && { echo "infer-test: FAIL (an inner a.length.times that may shrink a or moves e reads a[e] untested: $f)"; ok=0; }; done;
  compile_c test/array_new_fill_sized.rb anf.c
  grep -q 'sp_IntArray_new_fill(' "$tmp/anf.c" && grep -q 'sp_FloatArray_new_fill(' "$tmp/anf.c" || { echo "infer-test: FAIL (Array.new(n, v) on an Integer or Float array grows by n pushes instead of allocating n)"; ok=0; };
  compile_c test/reader_operands_pure_read.rb rop.c
  awk '/^[a-z].* sp_total\(/,/^}/' "$tmp/rop.c" | grep -qE 'SP_GC_ROOT\(_t|SP_GC_SLOT_PTR\(_t' && { echo "infer-test: FAIL (operands that are all pure reads were bound to rooted temps)"; ok=0; };
  grep -qE 'sp_IntArray \* _t[0-9]+ = sp_Loud_vals\(\(sp_Loud \*\)lv_B[0-9]*_[A-Za-z0-9_]*_l\); (SP_GC_ROOT\(|_gcf\.v\[[0-9]+\] = SP_GC_SLOT_PTR\()' "$tmp/rop.c" || { echo "infer-test: FAIL (a def overriding a reader was taken for a pure field read)"; ok=0; };
  grep -qE '= \(lv_B[0-9]*_[A-Za-z0-9_]*_h\)->iv_data; (SP_GC_ROOT\(|_gcf\.v\[[0-9]+\] = SP_GC_SLOT_PTR\()_t' "$tmp/rop.c" || { echo "infer-test: FAIL (a reader next to a call that reassigns it lost its ordering)"; ok=0; };
  compile_c test/infer/typed_array_elem_arg_types_param.rb tae.c
  grep -Eq 'sp_Plan_write_column\(sp_Plan \*self, sp_o?int lv_wcol\)' "$tmp/tae.c" || { echo "infer-test: FAIL (an int-array element passed as an argument left the parameter boxed)"; ok=0; };
  grep -q 'sp_Plan_shout(sp_Plan \*self, sp_String \* lv_s)' "$tmp/tae.c" || { echo "infer-test: FAIL (a String-array element passed as an argument left the parameter boxed)"; ok=0; };
  grep -q 'sp_Mixed_take(sp_Mixed \*self, sp_RbVal lv_v)' "$tmp/tae.c" || { echo "infer-test: FAIL (a parameter whose call sites pass two element kinds must keep the boxed slot)"; ok=0; };
  compile_c test/infer/array_new_default_push_narrows.rb and.c
  grep -q 'sp_FloatArray \* iv_f;' "$tmp/and.c" && grep -q 'sp_StrArray \* iv_s;' "$tmp/and.c" || { echo "infer-test: FAIL (an Array.new(n, default) slot pushed a parameter stayed boxed)"; ok=0; };
  grep -q 'sp_PolyArray \* iv_m;' "$tmp/and.c" || { echo "infer-test: FAIL (a slot whose pushes disagree must stay boxed)"; ok=0; };
  grep -q 'sp_PolyArray \* iv_banks;' "$tmp/and.c" || { echo "infer-test: FAIL (a table stored a boxed row must stay boxed)"; ok=0; };
  grep -q 'sp_IntArray \* iv_alias_i;' "$tmp/and.c" && grep -q 'sp_FloatArray \* iv_alias_f;' "$tmp/and.c" && grep -q 'sp_StrArray \* iv_seed_s;' "$tmp/and.c" || { echo "infer-test: FAIL (an ivar written another ivar and pushed its own kind stayed boxed)"; ok=0; };
  grep -q 'sp_PolyArray \* iv_seed_w;' "$tmp/and.c" || { echo "infer-test: FAIL (an ivar whose alias was pushed another kind kept its typed Array)"; ok=0; };
  grep -q 'sp_IntArray \* iv_kept_r;' "$tmp/and.c" && grep -q 'sp_IntArray \* iv_kept_m;' "$tmp/and.c" && grep -q 'sp_IntArray \* lv_kept_a = NULL;' "$tmp/and.c" || { echo "infer-test: FAIL (an Array read out of a reader, a Struct member or an element and pushed its own kind stayed boxed)"; ok=0; };
  compile_c test/array_filled_by_callee_types.rb afc.c
  grep -qE 'sp_o?float iv_x;' "$tmp/afc.c" || { echo "infer-test: FAIL (an attribute read out of an empty array a method fills left the attribute boxed)"; ok=0; };
  compile_c test/hc_frozen_store.rb hfs.c
  for fn in store_ints store_floats; do
    awk "/^[a-z].* sp_${fn}\\(.*\\{\$/,/^}/" "$tmp/hfs.c" | grep -qE 'SP_LIKELY\(\(unsigned long long\)_t[0-9]+ < \(unsigned long long\)_hcw[0-9_]+\)\) _hcd' || { echo "infer-test: FAIL ($fn: a cached store did not test its index against the write length)"; ok=0; };
  done;
  awk '/^[a-z].* sp_store_maybe\(.*\{$/,/^}/' "$tmp/hfs.c" | grep -qE 'SP_LIKELY\(!_t[0-9]+\.nil && \(unsigned long long\)_t[0-9]+ < \(unsigned long long\)_hcw[0-9_]+\)\)' || { echo "infer-test: FAIL (store_maybe: a cached store of a value that can be nil did not test the write length)"; ok=0; };
  awk '/^[a-z].* sp_add_local\(.*\{$/,/^}/' "$tmp/hfs.c" | grep -qE 'SP_LIKELY\(\(unsigned long long\)_t[0-9]+ < \(unsigned long long\)_hcwn[0-9_]+\)\) \{' || { echo "infer-test: FAIL (add_local: a guarded op-assign fold did not test _hcwn)"; ok=0; };
  ! awk '/^[a-z].* sp_freeze_midway\(.*\{$/,/^}/' "$tmp/hfs.c" | grep -q '_SP_HCR' || { echo "infer-test: FAIL (freeze_midway: a loop that calls freeze kept a cached header)"; ok=0; };
  ! grep -qE '_hcwn?[0-9]+_[0-9]+ &&' "$tmp/hfs.c" || { echo "infer-test: FAIL (a cached array store tested a writable flag beside its bound instead of its write length)"; ok=0; };
  compile_c test/infer/index_op_write_int_operand_float_elem.rb iow.c
  grep -q 'sp_FloatArray \* iv_acc;' "$tmp/iow.c" && grep -q 'sp_FloatArray \* lv_acc = ' "$tmp/iow.c" || { echo "infer-test: FAIL (a Float Array written a[i] op= <Integer> widened to a boxed PolyArray)"; ok=0; };
  grep -q 'sp_PolyArray \* lv_ia = ' "$tmp/iow.c" || { echo "infer-test: FAIL (an Integer Array written a[i] /= <Float> must widen)"; ok=0; };
  compile_c test/infer/float_elem_fast_paths.rb fefp.c
  grep -qE '__typeof__\(4LL\) _t[0-9]+ = 4LL; if \(SP_LIKELY\(\(unsigned long long\)_t[0-9]+ < \(unsigned long long\)_hcwn?[0-9_]+\)' "$tmp/fefp.c" || { echo "infer-test: FAIL (a[i] += <constant> on a Float array missed the in-place fold)"; ok=0; };
  compile_c test/const_literal_read.rb clr.c
  grep -q 'sp_int_mul(lv_k, 8LL)' "$tmp/clr.c" || { echo "infer-test: FAIL (a loop's read of a constant bound to a literal loaded its global)"; ok=0; };
  ! grep -wE 'cst_(W|SCALE|NEG)' "$tmp/clr.c" | grep -qvE '^static |^ *cst_(W|SCALE|NEG) = ' || { echo "infer-test: FAIL (an arithmetic read of a constant bound to a literal loaded its global)"; ok=0; };
  grep -q 'cst_SIZE__set ? (void)0 : sp_raise_cls([^)]*)), 16LL' "$tmp/clr.c" || { echo "infer-test: FAIL (a flagged read of a literal constant lost its presence test)"; ok=0; };
  grep -q 'sp_ofloat_val(({ sp_int _t[0-9]* = lv_i; .*sp_FloatArray_oget(lv_a, ' "$tmp/fefp.c" && ! grep -q 'SP_FLOAT_NIL_CK(' "$tmp/fefp.c" || { echo "infer-test: FAIL (a Float array element in a binary + - * / took the up-front nil check instead of the nil-free read)"; ok=0; };
  grep -q 'sp_ofloat_cmp_opnd(sp_FloatArray_oget(lv_a, ' "$tmp/fefp.c" && ! grep -q 'SP_FLOAT_NIL_CMP_CK(' "$tmp/fefp.c" || { echo "infer-test: FAIL (a Float array element in a comparison took the up-front nil check of both operands instead of the nil-free read)"; ok=0; };
  compile_c test/infer/object_array_map.rb oam.c
  grep -q 'sp_PtrArray \* iv_list;' "$tmp/oam.c" || { echo "infer-test: FAIL (#4846 an array of one class walked by map stayed boxed)"; ok=0; };
  grep -q '(lv_B[0-9]*_[A-Za-z0-9_]*_x)->iv_name' "$tmp/oam.c" || { echo "infer-test: FAIL (#4846 an element call is not a direct read)"; ok=0; };
  check_fp_converges test/infer/object_array_each.rb oae.c 128 "no fixpoint round count for object_array_each" "an each walk's parameter pin and its boxed binding traded the parameter every round: the fixpoint ran to its cap"
  grep -q 'sp_PtrArray \* iv_pts;' "$tmp/oae.c" || { echo "infer-test: FAIL (an array of one class whose class defines each stayed boxed through a walk)"; ok=0; };
  [ "$(grep -oE '\(lv_B[0-9]*_[A-Za-z0-9_]*_pt\)->iv_x' "$tmp/oae.c" | sort -u | wc -l | tr -d ' ')" = 3 ] || { echo "infer-test: FAIL (an each, reverse_each or each_with_index walk over an array of one class bound its parameter boxed)"; ok=0; };
  compile_c test/dispatch_fact_arms.rb dfa.c
  grep -qE -- '->cls_id\) \{ case [0-9]+: \{ _t[0-9]+ = sp_Bcf_score\([^}]*\} case [0-9]+: \{ _t[0-9]+ = sp_TLearner_score\(' "$tmp/dfa.c" || { echo "infer-test: FAIL (a dispatch on a base-held object took an arm for the base, whose objects never reach it)"; ok=0; };
  grep -qE -- '->cls_id\) \{ case [0-9]+: \{ _t[0-9]+ = sp_Late_score\([^}]*\} default: sp_cold_path\(\); (switch \(|\{ sp_Model \*_t[0-9]+ = \(sp_Model \*\)\([^)]*\); sp_int _t[0-9]+ = sp_pd_)' "$tmp/dfa.c" || { echo "infer-test: FAIL (a dispatch whose one reaching class has its arm kept the other classes' arms on its hot path)"; ok=0; };
  grep -qE -- '->cls_id\) \{ case [0-9]+: \{ _t[0-9]+ = sp_Model_score\([^}]*\} case [0-9]+: \{ _t[0-9]+ = sp_Bcf_score\([^}]*\} case [0-9]+: \{ _t[0-9]+ = sp_Bcf__sg' "$tmp/dfa.c" || { echo "infer-test: FAIL (a dispatch the base's own objects reach lost the base's arm, or kept a class that never reaches it)"; ok=0; };
  compile_c test/typed_dispatch_cold_shared.rb tdc.c
  [ "$(grep -oE 'sp_cold_path\(\); \{ sp_Shape \*_t[0-9]+ = \(sp_Shape \*\)\([^)]*\); sp_int _t[0-9]+ = sp_pd_[0-9a-f_]+\(' "$tmp/tdc.c" | wc -l | tr -d ' ')" = 4 ] &&
  [ "$(grep -oE 'sp_cold_path\(\); \{ sp_Shape \*_t[0-9]+ = \(sp_Shape \*\)\([^)]*\); sp_int _t[0-9]+ = sp_pd_[0-9a-f_]+\(' "$tmp/tdc.c" | grep -oE 'sp_pd_[0-9a-f_]+' | sort -u | wc -l | tr -d ' ')" = 1 ] &&
  ! grep -q 'sp_cold_path(); switch' "$tmp/tdc.c" || { echo "infer-test: FAIL (each call on a base-held object wrote its own cold switch over the other classes below the base, where the sites share one, written once as a function)"; ok=0; };
  compile_c test/super_param_unrelated.rb spu.c
  for sig in 'sp_Bag_initialize(sp_Bag \*self, sp_PtrArray \* lv_xs)' 'sp_Other_via(sp_Other \*self, sp_PtrArray \* lv_xs)' 'sp_Calc_via(sp_Calc \*self, sp_PolyArray \* lv_xs)' 'sp_Keep_initialize(sp_Keep \*self, sp_PtrArray \* lv_xs)' 'sp_Root1_initialize(sp_Root1 \*self, sp_PtrArray \* lv_xs)' 'sp_Root3_initialize(sp_Root3 \*self, sp_PtrArray \* lv_xs)' 'sp_Root4_initialize(sp_Root4 \*self, sp_PtrArray \* lv_xs)' 'sp_Root5_initialize(sp_Root5 \*self, sp_PtrArray \* lv_xs)' 'sp_AlLeaf_initialize(sp_AlLeaf \*self, sp_PolyArray \* lv_xs)'; do
    grep -q "$sig" "$tmp/spu.c" || { echo "infer-test: FAIL (a super kept boxed a parameter it cannot reach, or left one it reaches narrowed: $sig)"; ok=0; };
  done;
}

part_2a() {
  compile_c test/object_array_map_identity.rb oai.c
  assert_struct Store oai.c 'sp_PtrArray * iv_items;' "a map answering its element kept an Array of one class boxed"
  compile_c test/allocate_own_def_keeps_ivar_types.rb aod.c
  assert_struct Pool aod.c 'sp_bool iv_f;' "a program's own def allocate, called on an instance, boxed the ivars of its class as if Class#allocate left them unset"
  assert_struct Slab aod.c 'sp_int iv_size;' "a class's own allocate boxed its Integer ivar"
  compile_c test/allocate_send_setup_writes_first.rb assw.c
  assert_struct Sets assw.c 'sp_bool iv_on;' "a __send__ of a method that writes the ivar first, after allocate, boxed the ivar as if it were left unset"
  compile_c test/allocate_ivar_set_run_unset_ivar.rb aisr.c
  struct_body Flag aisr.c | grep -Fq 'sp_bool iv_on;' && struct_body Leaf aisr.c | grep -Fq 'sp_sym iv_tag_class;' || { echo "infer-test: FAIL (a run of instance_variable_set right after allocate, with Symbol names, boxed the ivars it sets as if they were left unset)"; ok=0; };
  "$SPINEL" packages/date/test/datetime_and_time.rb -c --no-line-map -o "$tmp/dtt.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (datetime_and_time: -c)"; ok=0; };
  [ "$(awk '/^struct sp_(Date|DateTime)_s \{/ { c = 1 } c && /^\}/ { c = 0 } c && / iv____sp_(jd|start|of|hour|min|sec);/ { print $1 }' "$tmp/dtt.c" | tr '\n' ' ')" = "sp_int sp_float sp_int sp_float sp_int sp_int sp_int sp_int " ] || { echo "infer-test: FAIL (Date's or DateTime's Integer and Float fields went boxed: a conversion bound back to its own parameter takes the parameter's kind)"; ok=0; };
  compile_c test/object_array_push_element_read.rb oap.c
  [ "$(awk '/^struct sp_(Node|Ring|Bin)_s \{/ { c = $2 } c && /iv_(links|members|items)/ { print c, $1; c = "" }' "$tmp/oap.c" | tr '\n' ' ')" = "sp_Node_s sp_PtrArray sp_Ring_s sp_PtrArray sp_Bin_s sp_PolyArray " ] || { echo "infer-test: FAIL (an element read of an Array of one class stored into another gave it no class, or one of a mixed Array narrowed it)"; ok=0; };
  "$SPINEL" test/ptr_array_push_poly_value.rb -c --no-line-map -o "$tmp/pap.c" >/dev/null 2>&1 && "$SPINEL" test/ptr_array_push_poly_foreign_value.rb -c --no-line-map -o "$tmp/paf.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (ptr_array_push_poly_value, ptr_array_push_poly_foreign_value: -c)"; ok=0; };
  [ "$(grep -oE '^ +sp_[A-Za-z]+Array \* lv_(nodes|holes|a|b) = NULL;' "$tmp/pap.c" | tr '\n' ' ' | tr -s ' ')" = " sp_PtrArray * lv_nodes = NULL; sp_PtrArray * lv_holes = NULL; sp_PtrArray * lv_a = NULL; sp_PtrArray * lv_b = NULL; " ] && [ "$(grep -oE '^ +sp_[A-Za-z]+Array \* lv_(nodes|floats|later|stored) = NULL;' "$tmp/paf.c" | tr '\n' ' ' | tr -s ' ')" = " sp_PolyArray * lv_nodes = NULL; sp_PolyArray * lv_floats = NULL; sp_PolyArray * lv_later = NULL; sp_PolyArray * lv_stored = NULL; " ] || { echo "infer-test: FAIL (a boxed value that may be the class kept an Array of one class boxed, or one that is no object of the program narrowed it)"; ok=0; };
  compile_c test/object_array_walk_ends_branch.rb oaw.c
  [ "$(awk '/^struct sp_(Bag|Box|Crate|Tray|Shelf)_s \{/ { c = $2 } c && /iv_items/ { print c, $1; c = "" }' "$tmp/oaw.c" | tr '\n' ' ')" = "sp_Bag_s sp_PtrArray sp_Box_s sp_PtrArray sp_Crate_s sp_PtrArray sp_Tray_s sp_PtrArray sp_Shelf_s sp_PolyArray " ] || { echo "infer-test: FAIL (a walk ending a branch of an if, unless or case whose value is thrown away kept its Array boxed, or one whose value is read narrowed it)"; ok=0; };
  compile_c test/object_array_tail_walk_return.rb oat.c
  [ "$(awk '/^struct sp_(Cell|Spot|Tile|Knot)_s \{/ { c = $2 } c && /iv_links/ { print c, $1; c = "" }' "$tmp/oat.c" | tr '\n' ' ')" = "sp_Cell_s sp_PtrArray sp_Spot_s sp_PtrArray sp_Tile_s sp_PtrArray sp_Knot_s sp_PtrArray " ] || { echo "infer-test: FAIL (a method ending in a walk, after an early return, kept an Array of one class boxed)"; ok=0; };
  grep -qE '^static inline sp_PtrArray \* sp_Grid_open\(.*\);$' "$tmp/oat.c" && [ "$(grep -cE '^static inline void sp_Grid_(visit|mark)\(.*\);$' "$tmp/oat.c")" = 2 ] && grep -q '^static inline void sp_Grid_first_far(' "$tmp/oat.c" && grep -q '^static inline sp_RbVal sp_Grid_first_peg(' "$tmp/oat.c" && grep -qE 'sp_PtrArray \* sp_pick\(sp_PtrArray \* lv_xs' "$tmp/oat.c" || { echo "infer-test: FAIL (a method ending in a walk, or with a bare return, answered its Array boxed, or a walk that breaks answered it narrowed)"; ok=0; };
  compile_c test/narrow_walk_value_in_tail_branch.rb nwv.c
  grep -qE '^  sp_PtrArray \* iv_roots;$' "$tmp/nwv.c" || { echo "infer-test: FAIL (narrow_walk_value_in_tail_branch: a call in a branch at a method's end counted as read though its method is not, and an object array its walk hands on stayed boxed)"; ok=0; };
  compile_c test/int_table_own_row_moves.rb itm.c
  [ "$(awk '/^struct sp_(Heap|Plain)_s \{/ { c = $2 } c && /iv_heap/ { print c, $1; c = "" }' "$tmp/itm.c" | tr '\n' ' ')" = "sp_Heap_s sp_PtrArray sp_Plain_s sp_PtrArray " ] || { echo "infer-test: FAIL (a table of Integer rows that moves its own rows stayed boxed under a signature)"; ok=0; };
  compile_c test/int_table_row_through_second_table.rb irt.c
  [ "$(awk '/^struct sp_(Through|AllRows)_s \{/ { c = $2 } c && /iv_rows/ { print c, $1; c = "" }' "$tmp/irt.c" | tr '\n' ' ')" = "sp_Through_s sp_PolyArray sp_AllRows_s sp_PtrArray " ] || { echo "infer-test: FAIL (a table filled from a boxed Array's element through a second table narrowed, or one whose every row is an Integer Array stayed boxed)"; ok=0; };
  compile_c test/param_int_table_literal.rb pitl.c
  [ "$(awk '/^struct sp_(Grid|Holder)_s \{/ { c = $2 } c && /iv_rows/ { print c, $1; c = "" }' "$tmp/pitl.c" | tr '\n' ' ')" = "sp_Grid_s sp_PtrArray sp_Holder_s sp_PtrArray " ] && grep -qE '^static inline .*sp_int sp_row_sum\(sp_PtrArray \* lv_src\);$' "$tmp/pitl.c" && grep -qE '^static inline .*sp_int sp_corner\(sp_PtrArray \* lv_t\);$' "$tmp/pitl.c" && grep -qE '^static inline .*sp_describe\(sp_PolyArray \* lv_t\);$' "$tmp/pitl.c" && grep -qE '^static inline .*sp_push_odd\(sp_PolyArray \* lv_t\);$' "$tmp/pitl.c" && grep -qE '^static inline .*sp_rb_float_sum\(sp_PtrArray \* lv_rows\);$' "$tmp/pitl.c" || { echo "infer-test: FAIL (a literal of Integer or Float rows passed to a method kept its parameter boxed, or one with a String row or a String pushed narrowed it)"; ok=0; };
  compile_c test/nested_table_clear_stays_typed.rb ntc.c
  [ "$(awk '/^struct sp_[A-Za-z]+_s \{/ { c = $2 } /^\}/ { c = "" } c && /iv_(columns|rows);/ { print c, $1, $NF }' "$tmp/ntc.c" | tr '\n' ' ')" = "sp_Columns_s sp_PtrArray iv_columns; sp_Bins_s sp_PtrArray iv_rows; " ] && grep -qE '^static inline sp_float sp_local_clear\(sp_int lv_n\)' "$tmp/ntc.c" || { echo "infer-test: FAIL (clear on a table of Float or Integer rows made it a general Array)"; ok=0; };
  compile_c test/table_empty_row_literal.rb terl.c
  [ "$(grep -oE '^ +sp_[A-Za-z]+Array \* lv_[xyfwzt] = NULL;' "$tmp/terl.c" | tr '\n' ' ' | tr -s ' ')" = " sp_PolyArray * lv_x = NULL; sp_PolyArray * lv_y = NULL; sp_PolyArray * lv_f = NULL; sp_PtrArray * lv_w = NULL; sp_PtrArray * lv_z = NULL; sp_PtrArray * lv_t = NULL; " ] && struct_body Grid terl.c | grep -q 'sp_PolyArray \* iv_rows;' || { echo "infer-test: FAIL (a table whose empty row was built as a general Array narrowed, or one whose empty rows are built as rows stayed boxed)"; ok=0; };
  if [ -f "$RBS_INC/rbs/parser.h" ]; then
  "$SPINEL" test/rbs-seed/nested_array_literal_rows.rb --rbs test/rbs-seed/sig -c --no-line-map -o "$tmp/nalr.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (nested_array_literal_rows: -c)"; ok=0; };
  [ "$(struct_body Table nalr.c | grep -cE 'sp_PtrArray \* iv_(ints|floats);')" = 2 ] || { echo "infer-test: FAIL (a seeded table whose empty rows are pushed into stayed boxed)"; ok=0; };
  else echo "infer-test: nested_array_literal_rows skipped (no rbs parser)"; fi;
  if [ -f "$RBS_INC/rbs/parser.h" ]; then
  "$SPINEL" test/renarrow_param_fed_return.rb --strict-rbs -c --no-line-map -o "$tmp/rpf.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (renarrow_param_fed_return: refused under --strict-rbs)"; ok=0; };
  struct_body Node rpf.c | grep -q 'sp_float iv_value;' && grep -qE '^static inline .*sp_float sp_Rng_draw\(sp_Rng \*self, sp_float lv_mean, sp_float lv_sd\);$' "$tmp/rpf.c" || { echo "infer-test: FAIL (a return boxed through a parameter the re-narrow re-binds stayed boxed)"; ok=0; };
  "$SPINEL" test/renarrow_store_fed_site_floor.rb --strict-rbs -c --no-line-map -o "$tmp/rsf.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (renarrow_store_fed_site_floor: refused under --strict-rbs)"; ok=0; };
  [ "$(awk '/^struct sp_(Ctx|Forest)_s \{/ { c = $2 } c && /iv_(resid|pr_buf)/ { print c, $1; c = "" }' "$tmp/rsf.c" | tr '\n' ' ')" = "sp_Ctx_s sp_FloatArray sp_Forest_s sp_FloatArray " ] || { echo "infer-test: FAIL (an alias group's site floor set through a store of a value the re-narrow resets stayed general)"; ok=0; };
  "$SPINEL" test/array_index_answer_never_nil_bit_recv.rb --strict-rbs -c --no-line-map -o "$tmp/ainn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (array_index_answer_never_nil_bit_recv: a bit operation on a receiver never nil boxed the index answers, refused under --strict-rbs)"; ok=0; };
  "$SPINEL" test/array_index_answer_never_nil_builtin_recv.rb --strict-rbs -c --no-line-map -o "$tmp/ainb.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (array_index_answer_never_nil_builtin_recv: a bit operation on a builtin's never-nil Integer answer boxed the index answers, refused under --strict-rbs)"; ok=0; };
  "$SPINEL" test/array_index_answer_never_nil_method_recv.rb --strict-rbs -c --no-line-map -o "$tmp/ainm.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (array_index_answer_never_nil_method_recv: a bit operation on a method's never-nil answer boxed the index answers, refused under --strict-rbs)"; ok=0; };
  "$SPINEL" test/array_index_answer_never_nil_method_tail_return.rb --strict-rbs -c --no-line-map -o "$tmp/aint.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (array_index_answer_never_nil_method_tail_return: a bit operation on a method's never-nil tail return boxed the index answers, refused under --strict-rbs)"; ok=0; };
  { "$SPINEL" test/array_index_answer_or_default.rb --strict-rbs -c --no-line-map -o "$tmp/aino.c" >/dev/null 2>&1 && ! grep -q 'sp_poly_truthy(_t' "$tmp/aino.c"; } || { echo "infer-test: FAIL (array_index_answer_or_default: an index answer whose nil an || replaces was boxed for a bit operation elsewhere)"; ok=0; };
  { "$SPINEL" test/array_index_answer_bitwise_or_nil.rb --strict-rbs -o "$tmp/aion" >/dev/null 2>&1 && "$tmp/aion" 2>/dev/null | cmp -s - test/array_index_answer_bitwise_or_nil.rb.expected; } || { echo "infer-test: FAIL (array_index_answer_bitwise_or_nil: under --strict-rbs, a nil beside an index answer's || default was not dispatched as nil by a bit operation)"; ok=0; };
  { "$SPINEL" test/param_default_rbs_pinned.rb --strict-rbs -o "$tmp/pdrp" >/dev/null 2>&1 && "$tmp/pdrp" >"$tmp/pdrp.out" 2>/dev/null && cmp -s "$tmp/pdrp.out" test/param_default_rbs_pinned.rb.expected; } || { echo "infer-test: FAIL (param_default_rbs_pinned: under --strict-rbs, a default of a method with an RBS signature was moved into its body and refused)"; ok=0; };
  if "$SPINEL" test/array_index_answer_or_default_nilable.rb --strict-rbs -o "$tmp/aionn" >/dev/null 2>"$tmp/aionn.err"; then "$tmp/aionn" 2>/dev/null | cmp -s - test/array_index_answer_or_default_nilable.rb.expected; else grep -q 'strict-rbs: inline RBS annotation contradicted: pick is declared' "$tmp/aionn.err"; fi || { echo "infer-test: FAIL (array_index_answer_or_default_nilable: under --strict-rbs, a method declared Integer? was neither refused for its boxed answer nor was its nil dispatched as nil by a bit operation)"; ok=0; };
  else echo "infer-test: renarrow_param_fed_return, renarrow_store_fed_site_floor skipped (no rbs parser)"; fi;
  for t in rbs_seed_param_shares_caller_array; do
    rm -rf "$tmp/rtsig" && mkdir -p "$tmp/rtsig" && "$SPINEL" test/infer/$t.rb --emit-rbs -o "$tmp/rtsig/$t.rbs" >/dev/null 2>&1 &&
    "$SPINEL" test/infer/$t.rb --rbs "$tmp/rtsig" -o "$tmp/rt" >/dev/null 2>&1 && "$tmp/rt" > "$tmp/rt.out" 2>&1 && cmp -s "$tmp/rt.out" test/infer/$t.rb.expected || { echo "infer-test: FAIL (--rbs with $t's own --emit-rbs did not run as the program: a seeded parameter copied the caller's Array)"; ok=0; };
  done;
  compile_c test/while_tail_answers_nil.rb wtn.c
  for m in load_row scale drain pad; do
  grep -qE "^static inline void sp_Loader_s_$m\(" "$tmp/wtn.c" || { echo "infer-test: FAIL (while_tail_answers_nil: Loader.$m, ending in a loop no caller reads, returns a boxed value rather than nothing)"; ok=0; };
  done;
  compile_c test/while_tail_nil_values.rb wtv.c
  grep -qE '^static inline sp_oint sp_ret_or_while\(sp_int lv_n\);$' "$tmp/wtv.c" && grep -qE '^static inline sp_ofloat sp_ret_or_until_f\(sp_int lv_n\);$' "$tmp/wtv.c" &&
  grep -qE '^static inline sp_Pt \* sp_rb_obj_or_while\(sp_int lv_n\);$' "$tmp/wtv.c" || { echo "infer-test: FAIL (while_tail_nil_values: a method that returns a number or an object early and ends in a loop boxed its value or lost the nil)"; ok=0; };
  compile_c test/while_tail_nil_object.rb wto.c
  grep -qE '^static inline sp_Hit \* sp_rb_scan\(sp_String \* lv_s, sp_String \* lv_ch\);$' "$tmp/wto.c" && grep -qE '^static inline sp_Mark \* sp_rb_mark\(sp_int lv_n\);$' "$tmp/wto.c" &&
  grep -qE '^static inline sp_Cell \* sp_rb_cell\(sp_int lv_n\);$' "$tmp/wto.c" || { echo "infer-test: FAIL (while_tail_nil_object: a method that returns an object early and ends in a loop boxed its value or took it by value, losing the nil)"; ok=0; };
  for t in cmethod_copy_folded_override_arms cmethod_copy_folded_tail_new cmethod_copy_fold_receiver_classes cmethod_copy_folded_ctor_types cmethod_copy_folded_local_new cmethod_copy_folded_self_value; do
  SPINEL_CM_FOLD=1 "$SPINEL" test/$t.rb -o "$tmp/cmf" >/dev/null 2>&1 && "$tmp/cmf" 2>/dev/null | cmp -s - test/$t.rb.expected || { echo "infer-test: FAIL ($t: with every class-method copy that can fold folded, it answered another value)"; ok=0; };
  done;
  compile_c test/file_open_block_value.rb fob.c
  grep -qE '^static (inline |[A-Z_]+ )*void sp_PredWriter_s_write_scalar\(.*\);$' "$tmp/fob.c" && grep -qE '^static (inline |[A-Z_]+ )*sp_int sp_line_count\(.*\);$' "$tmp/fob.c" && grep -qE '^static (inline |[A-Z_]+ )*sp_oint sp_maybe\(.*\);$' "$tmp/fob.c" || { echo "infer-test: FAIL (file_open_block_value: File.open with a block boxed its block's value)"; ok=0; };
  rm -rf "$tmp/rfsig" && mkdir -p "$tmp/rfsig" && "$SPINEL" test/infer/rbs_seed_ivar_fresh_array.rb --emit-rbs -o "$tmp/rfsig/rf.rbs" >/dev/null 2>&1 &&
    "$SPINEL" test/infer/rbs_seed_ivar_fresh_array.rb --rbs "$tmp/rfsig" -o "$tmp/rf" >/dev/null 2>&1 && "$tmp/rf" > "$tmp/rf.out" 2>&1 && cmp -s "$tmp/rf.out" test/infer/rbs_seed_ivar_fresh_array.rb.expected || { echo "infer-test: FAIL (--rbs with rbs_seed_ivar_fresh_array's own --emit-rbs refused a new typed Array stored into an Array[untyped] ivar)"; ok=0; };
  compile_c test/abstract_raise_by_value.rb arv.c
  grep -qE '^static inline .*sp_Dflt  sp_One_defaults\(sp_One \*self\);$' "$tmp/arv.c" || { echo "infer-test: FAIL (abstract_raise_by_value: an abstract method that only raises counted as answering nil, so its subclasses' object lost its by-value struct)"; ok=0; };
  compile_c test/unread_return_void.rb urv.c
  [ "$(grep -cE '^static (inline )?(SP_ALWAYS_INLINE )?void sp_(Md_put_pair|Rows_fill_rows|Meta_s_(modif|unless_end|if_end|by_kind|by_pattern|early|early_value|pair_out|pair_guarded|relay|save_rows))\(.*\);$' "$tmp/urv.c")" = 13 ] || { echo "infer-test: FAIL (unread_return_void: a method whose value nothing reads, ending in a conditional, a case, an early return or a block call, kept a C result)"; ok=0; };
  compile_c test/unread_return_read.rb urr.c
  urr='sp_(Exp_s_(meta|wrap|ret|sent|made)|Md_add|Kid_go|Oops_message|Log_(write|cur|first_big)|Counter_bump)\(.*\);$';
  [ "$(grep -cE "^static .* $urr" "$tmp/urr.c")" = 12 ] && ! grep -qE "^static .*void $urr" "$tmp/urr.c" || { echo "infer-test: FAIL (unread_return_read: a method whose value a call, a return, a block, a super, a send, a Method or the runtime reads, or that the runtime may call, lost its C result)"; ok=0; };
  compile_c test/unread_return_receiver.rb urx.c
  [ "$(grep -cE '^static (inline |[A-Z_]+ )*void sp_(Columns_emit|Lookups_emit|Tag_mark|Layer_lay)\(.*\);$' "$tmp/urx.c")" = 4 ] && [ "$(grep -cE '^static .* sp_(Decision_s_emit|Pen_mark|Ink_mark|Plan_s_lay)\(.*\);$' "$tmp/urx.c")" = 4 ] && ! grep -qE '^static .*void sp_(Decision_s_emit|Pen_mark|Ink_mark|Plan_s_lay)\(' "$tmp/urx.c" || { echo "infer-test: FAIL (unread_return_receiver: a method a kept call's receiver cannot reach stayed read by its name, or one it may reach lost its C result)"; ok=0; };
  compile_c test/unread_return_core_named.rb urn.c
  [ "$(grep -cE '^static (inline |[A-Z_]+ )*void sp_(Job_s_run|Job_s_exec|Batch_s_push|Batch_s_append)\(.*\);$' "$tmp/urn.c")" = 4 ] && [ "$(grep -E '^static .* \*?sp_(Kept_s_store|Held_s_update|Captured_s_fill|Listed_s_insert|Shown_s_write)\(.*\);$' "$tmp/urn.c" | grep -cvE '^static .*void sp_')" = 5 ] || { echo "infer-test: FAIL (unread_return_core_named: a class method named as a core method, of a class no code holds as a value, kept a value nothing reads, or one that is read, called back or whose module is a value lost it)"; ok=0; };
  compile_c test/unread_return_block_tail.rb ubt.c
  [ "$(grep -cE '^static (inline |[A-Z_]+ )*void sp_Fit_(record_draw|note_row)\(.*\);$' "$tmp/ubt.c")" = 2 ] && [ "$(grep -cE '^static .* sp_Fit_(fed|gen_fed|mapped)\(.*\);$' "$tmp/ubt.c")" = 3 ] && ! grep -qE '^static .*void sp_Fit_(fed|gen_fed|mapped)\(' "$tmp/ubt.c" || { echo "infer-test: FAIL (unread_return_block_tail: a block's last call whose answer the C drops kept its value, or one whose answer the C holds lost it)"; ok=0; };
  compile_c test/unread_return_block_proc.rb ubp.c
  grep -qE '^static (inline |[A-Z_]+ )*void sp_Fit_tallied\(.*\);$' "$tmp/ubp.c" || { echo "infer-test: FAIL (unread_return_block_proc: a block's last call kept its value where the block runs as a proc whose answers Ruby throws away)"; ok=0; };
  compile_c test/unread_return_super_in_copy.rb usc.c
  grep -qE '^static (inline |[A-Z_]+ )*void sp_Acc_note_it\(.*\);$' "$tmp/usc.c" || { echo "infer-test: FAIL (unread_return_super_in_copy: a super in a proc form's copy of a body, which hangs from no def, read every method of the program)"; ok=0; };
  if [ -f "$RBS_INC/rbs/parser.h" ]; then
  grep -qE '^static .* sp_Exp_s_seeded\(.*\);$' "$tmp/urr.c" && ! grep -qE '^static .*void sp_Exp_s_seeded\(' "$tmp/urr.c" || { echo "infer-test: FAIL (unread_return_read: a declared container return the run time checks lost its C result)"; ok=0; };
  compile_c test/symbol_data_return_narrow.rb sdr.c
  struct_body Graph sdr.c | grep -Fq 'sp_PtrArray * iv_inits;' && grep -qE '^static inline SP_ALWAYS_INLINE sp_PtrArray \* sp_Graph_int64\(' "$tmp/sdr.c" || { echo "infer-test: FAIL (symbol_data_return_narrow: a Symbol held as data kept boxed the declared Array a method of its name pushes to)"; ok=0; };
  else echo "infer-test: unread_return_read seeded and symbol_data_return_narrow skipped (no rbs parser)"; fi;
  compile_c test/dropped_nil_value_by_value.rb dnv.c
  grep -qE '^static inline .*sp_D  sp_mk\(sp_int lv_n\);$' "$tmp/dnv.c" && grep -qE '^static inline .*sp_E \* sp_mke\(sp_int lv_n\);$' "$tmp/dnv.c" &&
  grep -qE '^static inline .*sp_F \* sp_mkf\(sp_int lv_n\);$' "$tmp/dnv.c" || { echo "infer-test: FAIL (dropped_nil_value_by_value: a statement's thrown-away nil took a class off its by-value struct, or a used or parenthesized one did not)"; ok=0; };
  for t in renarrow_site_floor_alias_holds renarrow_site_floor_store_holds renarrow_site_floor_poly_recv_holds renarrow_site_floor_getter_poly_recv_holds renarrow_site_floor_reader_combination_holds renarrow_site_floor_reader_permutation_holds renarrow_site_floor_reader_permutation_all_holds renarrow_site_floor_reader_repeated_combination_holds renarrow_site_floor_reader_repeated_permutation_holds; do
  compile_c test/$t.rb $t.c
  [ "$(awk '/^struct sp_(Ctx|Forest)_s \{/ { c = $2 } c && /iv_(resid|buf);/ { print c, $1; c = "" }' "$tmp/$t.c" | tr '\n' ' ')" = "sp_Ctx_s sp_PolyArray sp_Forest_s sp_PolyArray " ] || { echo "infer-test: FAIL ($t: a site floor that holds for a reason of its own was reset, or what took the site's Array lost its kind)"; ok=0; };
  done;
  for t in renarrow_site_floor_reader_local renarrow_site_floor_reader_local_iter renarrow_site_floor_getter_local renarrow_site_floor_reader_elems renarrow_site_floor_reader_blocks renarrow_site_floor_reader_enum renarrow_site_floor_reader_args; do
  compile_c test/$t.rb $t.c
  [ "$(awk '/^struct sp_(Ctx|Forest)_s \{/ { c = $2 } c && /iv_(resid|buf);/ { print c, $1; c = "" }' "$tmp/$t.c" | tr '\n' ' ')" = "sp_Ctx_s sp_FloatArray sp_Forest_s sp_FloatArray " ] || { echo "infer-test: FAIL ($t: a site floor whose Array a reader hands to a local kept the general Array)"; ok=0; };
  done;
  compile_c test/renarrow_site_floor_empty_literal_writer.rb rsfe.c
  [ "$(awk '/^struct sp_(Ctx|Forest)_s \{/ { c = $2 } /^\}/ { c = "" } c && /iv_(fit_r|resid|pr_buf);/ { print c, $1 }' "$tmp/rsfe.c" | tr '\n' ' ')" = "sp_Ctx_s sp_FloatArray sp_Ctx_s sp_FloatArray sp_Forest_s sp_FloatArray " ] || { echo "infer-test: FAIL (renarrow_site_floor_empty_literal_writer: an empty [] another writer stores into a slot the site's Array goes into kept the site floor general)"; ok=0; };
  for t in renarrow_site_floor_getter_self renarrow_site_floor_getter_stmts renarrow_site_floor_getter_enum; do
  compile_c test/$t.rb $t.c
  struct_body Forest $t.c | grep -q 'sp_FloatArray \* iv_buf;' || { echo "infer-test: FAIL ($t: a site floor whose Array a getter of the object's own hands to a local kept the general Array)"; ok=0; };
  done;
  for t in renarrow_site_floor_reader_enum_holds renarrow_site_floor_getter_enum_holds renarrow_site_floor_reader_args_holds; do
  compile_c test/$t.rb $t.c
  struct_body Forest $t.c | grep -q 'sp_PolyArray \* iv_buf;' || { echo "infer-test: FAIL ($t: a site floor that a builtin's answer, a container or an element's == keeps the Array of was reset)"; ok=0; };
  done;
  for t in renarrow_param_elem_write renarrow_param_elem_write_ivar; do
  compile_c test/$t.rb $t.c
  grep -qE '^static inline (sp_int|void) sp_Tree_s_fill\(sp_Ctx \* lv_ctx, sp_FloatArray \* lv_hz, sp_int lv_n\);$' "$tmp/$t.c" &&
  struct_body Forest $t.c | grep -q 'sp_FloatArray \* iv_hr;' || { echo "infer-test: FAIL ($t: an element write of a value boxed until the fixpoint settled made the parameter or the caller's Array general)"; ok=0; };
  done;
  compile_c test/renarrow_param_elem_write_boxed.rb rpeb.c
  struct_body Holder rpeb.c | grep -q 'sp_PolyArray \* iv_a;' && grep -qE '^static inline SP_ALWAYS_INLINE sp_int sp_Tool_s_put\(sp_PolyArray \* lv_a, sp_RbVal lv_v\);$' "$tmp/rpeb.c" &&
  grep -qE '^ +sp_PolyArray \* lv_buf = NULL;$' "$tmp/rpeb.c" || { echo "infer-test: FAIL (an element write of a value that stays boxed, held until the re-narrow, left the parameter or the caller's Array typed)"; ok=0; };
  for t in renarrow_param_elem_write_builtin renarrow_param_elem_write_chain; do
  "$SPINEL" --int-overflow=promote test/$t.rb -o "$tmp/$t.pr" >/dev/null 2>&1 && "$tmp/$t.pr" 2>&1 | cmp -s - test/$t.rb.expected || { echo "infer-test: FAIL ($t: under --int-overflow=promote a builtin call rewritten while a held store kept its receiver typed stayed on the Integer copy)"; ok=0; };
  done;
  compile_c test/renarrow_param_elem_write_chain.rb rpec.c
  ! grep -q 'sp_sum_step' "$tmp/rpec.c" || { echo "infer-test: FAIL (renarrow_param_elem_write_chain: a store held until the re-narrow decided after it, and the guard in the sum block no longer narrowed)"; ok=0; };
  compile_c test/table_row_to_mutating_param.rb trm.c
  grep -qE '^ +sp_PolyArray \* lv_t1 = NULL;$' "$tmp/trm.c" && grep -qE '^ +sp_PtrArray \* lv_t10 = NULL;$' "$tmp/trm.c" || { echo "infer-test: FAIL (a table whose walked row a method stores another kind into narrowed, or one whose rows go to no such method stayed boxed)"; ok=0; };
  compile_c test/table_printed_narrows.rb tpn.c
  [ "$(grep -oE '^ +sp_[A-Za-z]+Array \* lv_([xyfbezw]|errs|pts) = NULL;' "$tmp/tpn.c" | tr '\n' ' ' | tr -s ' ')" = " sp_PtrArray * lv_x = NULL; sp_PtrArray * lv_y = NULL; sp_PtrArray * lv_f = NULL; sp_PtrArray * lv_b = NULL; sp_PtrArray * lv_e = NULL; sp_PolyArray * lv_z = NULL; sp_PolyArray * lv_w = NULL; sp_PolyArray * lv_errs = NULL; sp_PolyArray * lv_pts = NULL; " ] && grep -qE '^static inline sp_PtrArray \* sp_bump\(sp_PtrArray \* lv_t\);$' "$tmp/tpn.c" && struct_body Grid tpn.c | grep -q 'sp_PtrArray \* iv_rows;' || { echo "infer-test: FAIL (a table handed to a printer stayed boxed, or one whose p value is used or an Array of objects narrowed)"; ok=0; };
  compile_c test/flat_map_concat_int_rows_narrow.rb fmc.c
  [ "$(grep -oE '^ +sp_[A-Za-z]+Array \* lv_(pal|rng|np|cat|cat2|self_cat|mixed|strs) = NULL;' "$tmp/fmc.c" | tr '\n' ' ' | tr -s ' ')" = " sp_PtrArray * lv_pal = NULL; sp_PtrArray * lv_rng = NULL; sp_PtrArray * lv_np = NULL; sp_PtrArray * lv_cat = NULL; sp_PtrArray * lv_cat2 = NULL; sp_PtrArray * lv_self_cat = NULL; sp_PolyArray * lv_mixed = NULL; sp_PolyArray * lv_strs = NULL; " ] || { echo "infer-test: FAIL (a table of Integer rows built by flat_map or concat stayed boxed, or one with other rows narrowed)"; ok=0; };
  compile_c test/late_ivar_widen_keeps_shared_param.rb lrp.c
  grep -qE '^ +sp_FloatArray \* lv_x = NULL;$' "$tmp/lrp.c" && grep -qE 'sp_F_total\(sp_F \*self, sp_FloatArray \* lv_a\);$' "$tmp/lrp.c" || { echo "infer-test: FAIL (a parameter an ivar widened after the fixpoint and a caller's typed local are both bound into, or that local, was made the general Array or boxed)"; ok=0; };
  compile_c test/table_printed_user_puts.rb tpu.c
  grep -qE '^ +sp_PolyArray \* lv_x = NULL;$' "$tmp/tpu.c" || { echo "infer-test: FAIL (a table handed to the program's own puts narrowed)"; ok=0; };
  compile_c test/json_csv_class_table.rb jct.c
  grep -qE ' \*?sp_Single_new\(sp_int\);$' "$tmp/jct.c" && grep -qE ' \*?sp_Scale_new\(sp_float\);$' "$tmp/jct.c" || { echo "infer-test: FAIL (json and csv box the constructor of a class the program keeps in a table)"; ok=0; };
  compile_c test/json_csv_unheld_class.rb juc.c
  grep -qE ' \*?sp_Coded_new\(sp_IntArray \*, sp_int\);$' "$tmp/juc.c" && grep -qE ' \*?sp_Cell_new\(sp_bool\);$' "$tmp/juc.c" || { echo "infer-test: FAIL (json's to_proc of a boxed value hides that no code takes a class as a value)"; ok=0; };
  compile_c test/exception_on_boxed_value.rb ebv.c
  grep -qE ' \*?sp_Single_new\(sp_int\);$' "$tmp/ebv.c" && grep -qE ' \*?sp_Own_new\(sp_RbVal, sp_' "$tmp/ebv.c" || { echo "infer-test: FAIL (x.exception(m) on a boxed x binds m to a class that is no exception, or not to one that is)"; ok=0; };
  compile_c test/boxed_symbol_to_proc_error_key.rb bsn.c
  grep -qE ' sp_Gauge_receiver\(sp_Gauge \*self, sp_int lv_k\);$' "$tmp/bsn.c" || { echo "infer-test: FAIL (the to_proc of a boxed value calls a method only the receiver: of a pass's own error names)"; ok=0; };
  compile_c test/table_walk_row_each_proc.rb twr.c
  awk '/^static inline sp_PolyArray \* sp_run\(sp_PtrArray \* lv_xs\) \{$/ { f = 1 } f && /^}/ { exit } f' "$tmp/twr.c" | grep -qE '^ +sp_IntArray \* lv_B[0-9]*_[A-Za-z0-9_]*_row = NULL;$' || { echo "infer-test: FAIL (a walk over a parameter's table of Integer rows kept its row boxed)"; ok=0; };
  awk '/^static inline sp_RbVal sp_floats\(sp_PtrArray \* lv_xs\) \{$/ { f = 1 } f && /^}/ { exit } f' "$tmp/twr.c" | grep -qE '^ +sp_FloatArray \* lv_B[0-9]*_[A-Za-z0-9_]*_row = NULL;$' || { echo "infer-test: FAIL (a walk over a parameter's table of Float rows kept its row boxed)"; ok=0; };
  compile_c test/object_array_reader_boxed_receiver.rb orb.c
  [ "$(awk '/^struct sp_(Node|Box|Crate|Pile|Bin)_s \{/ { c = $2 } c && /iv_(links|items|first|slots)/ { print c, $1; c = "" }' "$tmp/orb.c" | tr '\n' ' ')" = "sp_Node_s sp_PtrArray sp_Box_s sp_PolyArray sp_Crate_s sp_PolyArray sp_Pile_s sp_PolyArray sp_Bin_s sp_PolyArray " ] || { echo "infer-test: FAIL (a reader called on a boxed value of one class kept its list boxed, or one that another class, a builtin or a foreign element could reach narrowed it)"; ok=0; };
  compile_c test/one_class_hash_read_local.rb ohr.c
  [ "$(awk '/^struct sp_(Lru|Nd)_s \{/ { c = $2 } /^\}/ { c = "" } c && /^ +[a-zA-Z_]+ \*? ?iv_(h|head|nxt);/ { print c, $1, $NF }' "$tmp/ohr.c" | tr '\n' ' ')" = "sp_Nd_s sp_Nd iv_nxt; sp_Lru_s sp_StrPolyHash iv_h; sp_Lru_s sp_Nd iv_head; " ] || { echo "infer-test: FAIL (a one-class hash read kept in a local boxed what it reached)"; ok=0; };
  [ "$(grep -c 'sp_Nd \* lv_n = NULL;' "$tmp/ohr.c")" = 2 ] && grep -q 'sp_Lru_touch(sp_Lru \*self, sp_Nd \* lv_n) {' "$tmp/ohr.c" && grep -q 'sp_RbVal lv_B[0-9]*_[A-Za-z0-9_]*_v = sp_box_nil();' "$tmp/ohr.c" || { echo "infer-test: FAIL (a one-class hash read's local stayed boxed, or a mixed hash's read narrowed)"; ok=0; };
  compile_c test/field_from_unpassed_nil_param.rb fnp.c
  [ "$(awk '/^struct sp_[A-Za-z]+_s \{/ { c = $2 } /^\}/ { c = "" } c && /^ +[a-zA-Z_]+ \*? ?iv_(prev|next|last|flag);/ { print c, $1, $NF }' "$tmp/fnp.c" | tr '\n' ' ')" = "sp_Node_s sp_Node iv_prev; sp_Node_s sp_Node iv_next; sp_BySend_s sp_String iv_prev; sp_ByAliasMethod_s sp_String iv_prev; sp_BySuper_s sp_String iv_prev; sp_BySuperKid_s sp_String iv_prev; sp_ByZsuper_s sp_String iv_prev; sp_ByZsuperKid_s sp_String iv_prev; sp_ByBind_s sp_String iv_prev; sp_Rewritten_s sp_String iv_prev; sp_BySelfNew_s sp_String iv_prev; sp_ByCoerce_s sp_RbVal iv_last; sp_ExecTarget_s sp_RbVal iv_flag; sp_BaseInit_s sp_String iv_prev; sp_ChildNew_s sp_String iv_prev; sp_ExecA_s sp_RbVal iv_flag; sp_ExecB_s sp_RbVal iv_flag; sp_Plain_s sp_Plain iv_prev; sp_PlainKid_s sp_Plain iv_prev; " ] || { echo "infer-test: FAIL (a field written from a never-supplied nil parameter stayed boxed, or one a call can supply narrowed)"; ok=0; };
  compile_c test/infer/obj_array_literal_arg.rb oal.c
  grep -q 'sp_PtrArray \* iv_steps;' "$tmp/oal.c" && grep -q 'sp_total(sp_PtrArray \* lv_parts' "$tmp/oal.c" || { echo "infer-test: FAIL (an object Array literal passed as an argument stayed boxed)"; ok=0; };
  compile_c test/obj_array_removals.rb oar.c
  grep -q 'sp_PtrArray \* iv_jobs;' "$tmp/oar.c" && grep -q 'sp_PtrArray_pop(' "$tmp/oar.c" && grep -q 'sp_PtrArray_shift(' "$tmp/oar.c" && grep -q 'sp_PtrArray_delete_at(' "$tmp/oar.c" && grep -q 'sp_PtrArray_clear(' "$tmp/oar.c" || { echo "infer-test: FAIL (pop, shift, delete_at or clear left an array of one class boxed)"; ok=0; };
  compile_c test/obj_array_searches.rb oas.c
  grep -q 'sp_PtrArray \* iv_wires;' "$tmp/oas.c" && grep -q 'sp_PtrArray \* iv_points;' "$tmp/oas.c" && grep -q 'sp_PtrArray_delete_obj(' "$tmp/oas.c" && grep -q 'sp_PtrArray_index_obj(' "$tmp/oas.c" && grep -q 'sp_PtrArray_count_obj(' "$tmp/oas.c" || { echo "infer-test: FAIL (delete, include?, index, count, delete_if or keep_if left an array of one class boxed)"; ok=0; };
  compile_c test/array_new_fill_object_array.rb anf.c
  grep -q 'sp_PtrArray \* iv_items;' "$tmp/anf.c" && grep -q 'sp_bump(sp_Foo \* lv_f)' "$tmp/anf.c" && grep -q 'sp_rb_sum_bytes(sp_IOBuffer \* lv_b' "$tmp/anf.c" && grep -q 'sp_PtrArray \* sp_mk(' "$tmp/anf.c" || { echo "infer-test: FAIL (an Array.new(n, obj) fill left an array of one class boxed)"; ok=0; };
  compile_c test/obj_array_walk_method_tail.rb owt.c
  for v in herd flock pack; do
    grep -q "sp_PtrArray \\* iv_$v;" "$tmp/owt.c" || { echo "infer-test: FAIL (obj_array_walk_method_tail: a walk at a method's end left @$v boxed)"; ok=0; };
  done;
  compile_c test/obj_array_filters.rb oaf.c
  for v in iv_herd iv_arrows iv_eggs iv_pen lv_babies lv_adults; do
    grep -q -w "sp_PtrArray \\* $v" "$tmp/oaf.c" || { echo "infer-test: FAIL (obj_array_filters: a filter left $v boxed)"; ok=0; };
  done;
  compile_c test/obj_array_self_answering_filters.rb osa.c
  for cls in Shelf Bin Queue2; do
    struct_body "$cls" osa.c | grep -Fq 'sp_PtrArray * iv_items;' || { echo "infer-test: FAIL (a read of delete_if, keep_if, sort! or sort_by!'s value left $cls's @items boxed)"; ok=0; };
  done;
  compile_c test/obj_array_pick_narrowed.rb opn.c
  for v in by_max by_min cmp_max cmp_min pool empty one bad shrink grow; do
    grep -q -w "sp_PtrArray \\* lv_$v" "$tmp/opn.c" || { echo "infer-test: FAIL (obj_array_pick_narrowed: max_by, min_by, a comparator's max or min, or sample left $v boxed)"; ok=0; };
  done;
  compile_c test/opassign_poly_slot_class_facts.rb opc.c
  grep -q "sp_Vec__plus(sp_Vec \*self, sp_Vec \* lv_other)" "$tmp/opc.c" || { echo "infer-test: FAIL (opassign_poly_slot_class_facts: a boxed sum of no Vec boxed Vec#+ other)"; ok=0; };
  grep -A3 "struct sp_Vec_s {" "$tmp/opc.c" | grep -q "sp_float iv_x;" || { echo "infer-test: FAIL (opassign_poly_slot_class_facts: Vec @x boxed)"; ok=0; };
  compile_c test/inject_empty_seed_typed.rb ies.c
  for m in evens squares kept nested small; do
    grep -q "^static inline sp_IntArray \\* sp_$m(" "$tmp/ies.c" || { echo "infer-test: FAIL (inject_empty_seed_typed: an empty [] seed the block pushes Integers into left $m boxed)"; ok=0; };
  done;
  grep -q "^static inline sp_FloatArray \\* sp_odd_halves(" "$tmp/ies.c" || { echo "infer-test: FAIL (inject_empty_seed_typed: an empty [] seed the block pushes Floats into left odd_halves boxed)"; ok=0; };
  compile_c test/obj_array_nested_block.rb onb.c
  for v in arrows pts; do
    grep -q "sp_PtrArray \\* iv_$v;" "$tmp/onb.c" || { echo "infer-test: FAIL (obj_array_nested_block: a block in a walk's block left @$v boxed)"; ok=0; };
  done;
  compile_c test/array_literal_minmax_float.rb amf.c
  for f in sp_rb_box_distance2 sp_Air_refill sp_Air_spend sp_floor_at_zero sp_Count_add; do
    body=$(awk "/^static.* $f\\(.*\\{\$/,/^}/" "$tmp/amf.c");
    [ -n "$body" ] || { echo "infer-test: FAIL (array_literal_minmax_float: no $f)"; ok=0; };
    ! echo "$body" | grep -q -e 'Array_new' -e 'sp_ofloat' -e 'sp_oint' || { echo "infer-test: FAIL (array_literal_minmax_float: $f builds an array or a nilable Float or Integer)"; ok=0; };
  done;
  compile_c test/array_tuple_destructure.rb atd.c
  for f in sp_map_range sp_map_array sp_from_literal sp_from_map sp_from_push sp_each_literal sp_each_map sp_each_push sp_map_pairs sp_rb_float_pairs sp_strike_cell; do
    body=$(awk "/^static.* $f\\(.*\\{\$/,/^}/" "$tmp/atd.c");
    [ -n "$body" ] || { echo "infer-test: FAIL (array_tuple_destructure: no $f)"; ok=0; };
    ! echo "$body" | grep -v 'sp_gc_frame_hdr' | sed 's/sp_nil_recv_raise_args([^;]*;//g' | grep -q -e 'sp_RbVal' -e 'sp_box' || { echo "infer-test: FAIL (array_tuple_destructure: $f boxes an element of a pair)"; ok=0; };
  done;
  ! grep -q "^static.* sp_PolyArray \\* sp_targets(" "$tmp/atd.c" || { echo "infer-test: FAIL (array_tuple_destructure: targets returns a boxed Array of pairs)"; ok=0; };
  compile_c test/infer/struct_cmethod_bare_new.rb sn.c
  for m in 'sp_sym iv_op;' 'sp_int iv_n;' 'sp_int iv_a;' 'sp_String \* iv_b;' 'sp_int iv_v;'; do
    grep -q "$m" "$tmp/sn.c" || { echo "infer-test: FAIL (struct_cmethod_bare_new: member not typed: $m)"; ok=0; };
  done;
}

part_2b() {
  "$SPINEL" test/object_list_beside_own_each.rb --emit-types -o "$tmp/olbe.json" >/dev/null 2>&1 &&
    grep -q '"line":27,.*"kind":"RequiredParameterNode","name":"child","type":"obj_Child"' "$tmp/olbe.json" || { echo "infer-test: FAIL (a list of one class lost its element type to another class's yielding each: oa_program_yields_under)"; ok=0; };
  "$SPINEL" test/infer/emit_types_fields.rb --emit-types -o "$tmp/et.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on emit_types_fields)"; return 1; };
  grep -q '"line":13,"col":5,"end_line":13,"end_col":8,"kind":"LocalVariableReadNode","name":"pts"' "$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: a node's span, kind and name)"; ok=0; };
  grep -q '"line":13,"col":5,"end_line":13,"end_col":36,"kind":"CallNode","name":"map"' "$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: the enclosing call span)"; ok=0; };
  grep -q '"line":6,"col":12,.*"method":"dist2","slot":"param","param":"o"' "$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: the widened parameter is named and placed)"; ok=0; };
  grep -q '"method":"widen","slot":"return"' "$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: the widened return is named)"; ok=0; };
  grep -q '"line":13,"col":19,.*"kind":"CallNode","name":"dist2","dispatch":"switch"' "$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: a class switch is reported as one)"; ok=0; };
  grep -q '"line":13,"col":13,.*"kind":"BlockNode","inlined":true' "$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: an inlined block is reported as one)"; ok=0; };
  grep -q '"line":16,"col":4,.*"kind":"CallNode","name":"widen","dispatch":"direct"' "$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: a direct call is reported as one)"; ok=0; };
  grep -q '"line":6,"col":12,"end_line":6,"end_col":13,"kind":"RequiredParameterNode","name":"o","type":"poly","rbs":"untyped"' "$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: a parameter has a record carrying the slot type)"; ok=0; };
  grep -q '"line":4,"col":17,.*"kind":"RequiredParameterNode","name":"x","type":"int","rbs":"Integer"' "$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: a typed parameter record)"; ok=0; };
  "$SPINEL" test/infer/emit_types_nullable.rb --emit-types -o "$tmp/etn.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on emit_types_nullable)"; return 1; };
  grep -q '"line":16,"col":2,"end_line":16,"end_col":13,"kind":"CallNode","name":"\[\]","type":"string","rbs":"String","nullable":true' "$tmp/etn.json" || { echo "infer-test: FAIL (--emit-types: a String a pick can miss is nullable)"; ok=0; };
  grep -q '"line":19,"col":3,.*"kind":"StringNode","type":"string","rbs":"String","nullable":false' "$tmp/etn.json" || { echo "infer-test: FAIL (--emit-types: a String literal is not nullable)"; ok=0; };
  grep -q '"line":13,"col":2,.*"kind":"LocalVariableReadNode","name":"s","type":"int","rbs":"Integer","nullable":false' "$tmp/etn.json" || { echo "infer-test: FAIL (--emit-types: an Integer local no nil reaches is not nullable)"; ok=0; };
  grep -q '"line":15,"col":0,.*"kind":"DefNode","name":"first_name",.*"return_nullable":true' "$tmp/etn.json" || { echo "infer-test: FAIL (--emit-types: a method whose value a pick can miss has return_nullable)"; ok=0; };
  grep -q '"line":10,"col":0,.*"kind":"DefNode","name":"total",.*"return_nullable":false' "$tmp/etn.json" || { echo "infer-test: FAIL (--emit-types: an Integer-returning method no nil reaches has return_nullable false)"; ok=0; };
  grep -q '"line":6,"col":0,.*"kind":"DefNode","name":"find",.*"rbs":"Symbol","owner":"Object","signature":"[^"]*","widened":true}' "$tmp/etn.json" || { echo "infer-test: FAIL (--emit-types: an untyped return carries no return_nullable)"; ok=0; };
  grep -q '"line":6,"col":12,.*"kind":"RequiredParameterNode","name":"k","type":"int","rbs":"Integer","nullable":false' "$tmp/etn.json" || { echo "infer-test: FAIL (--emit-types: a parameter record answers for its slot)"; ok=0; };
  "$SPINEL" test/infer/emit_types_owner.rb --emit-types -o "$tmp/eto.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on emit_types_owner)"; return 1; };
  grep -q '"line":8,"col":14,.*"name":"by","type":"int",.*"owner":"Ticks"}' "$tmp/eto.json" || { echo "infer-test: FAIL (--emit-types: an includer's analysis of a module method names its owner)"; ok=0; };
  grep -q '"line":8,"col":14,.*"name":"by","type":"float",.*"owner":"Meter"}' "$tmp/eto.json" || { echo "infer-test: FAIL (--emit-types: each includer's analysis has its own record)"; ok=0; };
  grep -q '"line":24,"col":8,.*"name":"x","type":"string",.*"owner":"B","singleton":true}' "$tmp/eto.json" || { echo "infer-test: FAIL (--emit-types: a subclass's analysis of a class method names its owner)"; ok=0; };
  grep -q '"line":7,"col":11,.*"name":"by","type":"int","rbs":"Integer","nullable":false}' "$tmp/eto.json" || { echo "infer-test: FAIL (--emit-types: a record alone at its place has no owner)"; ok=0; };
  "$SPINEL" test/infer/emit_types_owner_path.rb --emit-types -o "$tmp/etp.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on emit_types_owner_path)"; return 1; };
  grep -q '"line":7,.*"kind":"DefNode","name":"v",.*"owner":"A::Item"' "$tmp/etp.json" && grep -q '"line":15,.*"kind":"DefNode","name":"v",.*"owner":"B::Item"' "$tmp/etp.json" && grep -q '"line":10,.*"kind":"DefNode","name":"n",.*"owner":"A::Box"' "$tmp/etp.json" || { echo "infer-test: FAIL (--emit-types: a def's owner is its class's Ruby path)"; ok=0; };
  grep -q '"line":18,.*"kind":"CallNode","name":"v",.*"callee":"A::Item#v"' "$tmp/etp.json" && grep -q '"line":19,.*"kind":"CallNode","name":"v",.*"callee":"B::Item#v"' "$tmp/etp.json" && grep -q '"line":20,.*"kind":"CallNode","name":"n",.*"callee":"A::Box#n"' "$tmp/etp.json" || { echo "infer-test: FAIL (--emit-types: a call's callee is its class's Ruby path)"; ok=0; };
  "$SPINEL" test/infer/emit_types_rbs_version_entry.rb --emit-types -o "$tmp/eve.json" >/dev/null 2>&1 && "$SPINEL" test/infer/emit_types_rbs_version_entry.rb --emit-rbs -o "$tmp/eve.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types or --emit-rbs on emit_types_rbs_version_entry)"; return 1; };
  grep -qx '  def self.s_on: () -> Integer' "$tmp/eve.rbs" && grep -qx '  def rest: (untyped, \*untyped) -> Array\[untyped\] # spinel: widened to untyped (slow path)' "$tmp/eve.rbs" && [ "$(grep -cx '  def q: () -> Symbol' "$tmp/eve.rbs")" = 2 ] || { echo "infer-test: FAIL (--emit-rbs wrote the entry over a method's versions as one of them)"; cat "$tmp/eve.rbs"; ok=0; };
  for m in C:9:self.s_on C:10:rest K:15:q L:32:a; do
    o=${m%%:*}; r=${m#*:}; l=${r%%:*}; n=${r#*:};
    sig=$(awk -v c="$o" -v d="  def $n: " '/^(class|module) /{k=$2} k==c && index($0,d)==1{s=substr($0,length(d)+1); sub(/ # spinel:.*/,"",s); print s}' "$tmp/eve.rbs");
    [ -n "$sig" ] && grep -F "\"line\":$l," "$tmp/eve.json" | grep -F '"kind":"DefNode"' | grep -F "\"owner\":\"$o\"" | grep -Fq "\"signature\":\"$sig\"" || { echo "infer-test: FAIL (--emit-types gave $o's $n at line $l another signature than --emit-rbs's $sig)"; ok=0; };
  done;
  "$SPINEL" test/infer/emit_types_const_write.rb --emit-types -o "$tmp/etc.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on emit_types_const_write)"; return 1; };
  grep -q '"kind":"ConstantWriteNode","name":"P1","type":"obj_Pt","rbs":"Pt"' "$tmp/etc.json" || { echo "infer-test: FAIL (--emit-types: a constant assigned an object has its record)"; ok=0; };
  grep -q '"kind":"ConstantWriteNode","name":"S2","type":"obj_S1","rbs":"S1"' "$tmp/etc.json" || { echo "infer-test: FAIL (--emit-types: a constant assigned a Struct instance has its record)"; ok=0; };
  grep -q '"kind":"ConstantWriteNode","name":"S1","type":"class"' "$tmp/etc.json" && grep -q '"kind":"ConstantWriteNode","name":"K1","type":"class"' "$tmp/etc.json" || { echo "infer-test: FAIL (--emit-types: a Struct.new or Class.new constant has its record)"; ok=0; };
  grep -q '"kind":"ConstantWriteNode","name":"N1","type":"int"' "$tmp/etc.json" || { echo "infer-test: FAIL (--emit-types: a scalar constant keeps its record)"; ok=0; };
  "$SPINEL" test/poly_attr_writer_distinct_family_override.rb --emit-types -o "$tmp/paf.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on distinct poly attr-writer families)"; ok=0; };
  grep -q '"line":17,"col":4,.*"kind":"InstanceVariableReadNode","name":"@params","type":"str_str_hash"' "$tmp/paf.json" &&
  grep -q '"line":35,"col":4,.*"kind":"InstanceVariableReadNode","name":"@params","type":"str_str_hash"' "$tmp/paf.json" || { echo "infer-test: FAIL (an unknown writer merged distinct @params families)"; ok=0; };
  "$SPINEL" test/obj_join_shared_base.rb --emit-types -o "$tmp/ojsb.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_shared_base)"; ok=0; };
  grep -q '"kind":"DefNode","name":"fit",.*"signature":"(Symbol, Float) -> Model"' "$tmp/ojsb.json" || { echo "infer-test: FAIL (an answer of two subclasses of one class is typed that class)"; ok=0; };
  grep -q '"kind":"InstanceVariableWriteNode","name":"@model","type":"obj_Model"' "$tmp/ojsb.json" || { echo "infer-test: FAIL (an ivar that holds two subclasses of one class is typed that class)"; ok=0; };
  grep -q '"kind":"DefNode","name":"pair",.*"signature":"(Integer) -> Bcf"' "$tmp/ojsb.json" && grep -q '"kind":"DefNode","name":"far",.*"signature":"(Integer) -> Model"' "$tmp/ojsb.json" || { echo "infer-test: FAIL (two subclasses join at their nearest shared class)"; ok=0; };
  grep -q '"kind":"DefNode","name":"shape",.*"signature":"(Integer) -> Shape"' "$tmp/ojsb.json" || { echo "infer-test: FAIL (subclasses with an initialize the class lacks are not typed that class)"; ok=0; };
  "$SPINEL" test/obj_join_struct_family.rb --emit-types -o "$tmp/ojsf.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_struct_family)"; ok=0; };
  grep -q '"line":10,"col":4,.*"kind":"ArrayNode","type":"poly_array"' "$tmp/ojsf.json" || { echo "infer-test: FAIL (two subclasses of one Struct joined: a Struct family stays boxed)"; ok=0; };
  "$SPINEL" test/obj_join_counter_param.rb --emit-types -o "$tmp/ojcp.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_counter_param)"; ok=0; };
  grep -q '"kind":"InstanceVariableWriteNode","name":"@model","type":"obj_Model"' "$tmp/ojcp.json" || { echo "infer-test: FAIL (a counter's op-write beside a parameter of its name in another method denied the join)"; ok=0; };
  "$SPINEL" test/obj_join_unread_block_param.rb --emit-types -o "$tmp/ojub.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_unread_block_param)"; ok=0; };
  grep -q '"kind":"InstanceVariableWriteNode","name":"@model","type":"obj_Model"' "$tmp/ojub.json" || { echo "infer-test: FAIL (a block parameter nothing reads, of an iterator on a constant, denied every join)"; ok=0; };
  "$SPINEL" test/obj_join_scalar_op_write.rb --emit-types -o "$tmp/ojso.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_scalar_op_write)"; ok=0; };
  grep -q '"kind":"InstanceVariableWriteNode","name":"@model","type":"obj_Model"' "$tmp/ojso.json" || { echo "infer-test: FAIL (an operator write on a scalar slot the class facts do not follow denied every join)"; ok=0; };
  "$SPINEL" test/obj_join_field_io_names.rb --emit-types -o "$tmp/ojio.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_field_io_names)"; ok=0; };
  grep -q '"kind":"InstanceVariableWriteNode","name":"@model","type":"obj_Model"' "$tmp/ojio.json" || { echo "infer-test: FAIL (ordinary read and write calls boxed the model field)"; ok=0; };
  "$SPINEL" test/obj_join_scalar_elem_store.rb --emit-types -o "$tmp/ojse.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_scalar_elem_store)"; ok=0; };
  grep -q '"kind":"InstanceVariableWriteNode","name":"@model","type":"obj_Model"' "$tmp/ojse.json" || { echo "infer-test: FAIL (a scalar stored into an element or a variable the class facts do not follow denied every join)"; ok=0; };
  "$SPINEL" test/obj_join_respond_to_module_method.rb --emit-types -o "$tmp/ojrm.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_respond_to_module_method)"; ok=0; };
  grep -q '"kind":"InstanceVariableWriteNode","name":"@model","type":"obj_Model"' "$tmp/ojrm.json" || { echo "infer-test: FAIL (a respond_to? or a method lookup on a module denied every join)"; ok=0; };
  "$SPINEL" test/obj_join_protocol_subclass.rb --emit-types -o "$tmp/ojps.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_protocol_subclass)"; ok=0; };
  grep -q '"kind":"DefNode","name":"weight",.*"signature":"(Integer) -> untyped"' "$tmp/ojps.json" && grep -q '"kind":"DefNode","name":"tag",.*"signature":"(Integer) -> untyped"' "$tmp/ojps.json" && grep -q '"kind":"DefNode","name":"rank",.*"signature":"(Integer) -> untyped"' "$tmp/ojps.json" || { echo "infer-test: FAIL (two subclasses answering a run-time protocol were joined at their class)"; ok=0; };
  "$SPINEL" test/obj_join_object_method_subclass.rb --emit-types -o "$tmp/ojom.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_object_method_subclass)"; ok=0; };
  grep -q '"kind":"DefNode","name":"mk",.*"signature":"(Integer) -> untyped"' "$tmp/ojom.json" || { echo "infer-test: FAIL (a subclass's own nil? was joined away at its class)"; ok=0; };
  "$SPINEL" test/obj_join_element_local.rb --emit-types -o "$tmp/ojel.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_element_local)"; ok=0; };
  grep -q '"kind":"DefNode","name":"mk",.*"signature":"(Integer) -> Coin"' "$tmp/ojel.json" || { echo "infer-test: FAIL (an element read written into a local denied the join of its Array's classes)"; ok=0; };
  grep -q '"line":16,"col":0,.*"kind":"LocalVariableWriteNode","name":"arr","type":"obj_array"' "$tmp/ojel.json" || { echo "infer-test: FAIL (an Array of two subclasses' objects read back into a local is no object Array)"; ok=0; };
  grep -q '"line":17,"col":0,.*"kind":"LocalVariableWriteNode","name":"x","type":"obj_Coin"' "$tmp/ojel.json" || { echo "infer-test: FAIL (an element read back into a local is not typed as the shared class)"; ok=0; };
  "$SPINEL" test/obj_join_scalar_elem_op_write.rb --emit-types -o "$tmp/ojeo.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_scalar_elem_op_write)"; ok=0; };
  grep -q '"kind":"InstanceVariableWriteNode","name":"@members","type":"obj_array"' "$tmp/ojeo.json" || { echo "infer-test: FAIL (an operator write on an element of a Float Array, an Integer Hash or a String Array denied every join)"; ok=0; };
  "$SPINEL" test/obj_join_apart_class_push.rb --emit-types -o "$tmp/ojap.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_apart_class_push)"; ok=0; };
  grep -q '"kind":"InstanceVariableWriteNode","name":"@members","type":"obj_array"' "$tmp/ojap.json" || { echo "infer-test: FAIL (an object of a class apart from the join pushed into another Array denied it)"; ok=0; };
  "$SPINEL" test/obj_join_box_push.rb --emit-types -o "$tmp/ojbp.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_box_push)"; ok=0; };
  grep -q '"kind":"InstanceVariableWriteNode","name":"@members","type":"obj_array"' "$tmp/ojbp.json" || { echo "infer-test: FAIL (a box pushed into another Array denied every join)"; ok=0; };
  "$SPINEL" test/obj_join_renarrowed_store.rb --emit-types -o "$tmp/ojrs.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_renarrowed_store)"; ok=0; };
  grep -q '"kind":"InstanceVariableWriteNode","name":"@members","type":"obj_array"' "$tmp/ojrs.json" || { echo "infer-test: FAIL (a store of a value boxed until the re-narrow denied every join)"; ok=0; };
  grep -q '"kind":"InstanceVariableWriteNode","name":"@all","type":"poly_array"' "$tmp/ojap.json" || { echo "infer-test: FAIL (an object of a class apart from the join pushed into the joined Array left it typed)"; ok=0; };
  grep -q '"kind":"InstanceVariableWriteNode","name":"@all","type":"poly_array"' "$tmp/ojbp.json" || { echo "infer-test: FAIL (a box pushed into the joined Array left it typed)"; ok=0; };
  "$SPINEL" test/obj_join_unbuilt_base_call.rb --emit-types -o "$tmp/ojub2.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_unbuilt_base_call)"; ok=0; };
  grep -q '"kind":"InstanceVariableWriteNode","name":"@model","type":"obj_Base"' "$tmp/ojub2.json" || { echo "infer-test: FAIL (a call only subclasses define, on an element read whose class no code builds, denied the join)"; ok=0; };
  "$SPINEL" test/obj_join_unrelated_subclass_call.rb --emit-types -o "$tmp/ojus.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on obj_join_unrelated_subclass_call)"; ok=0; };
  grep -q '"kind":"InstanceVariableWriteNode","name":"@model","type":"obj_Base"' "$tmp/ojus.json" || { echo "infer-test: FAIL (a subclass that never reaches the slot, without the call, denied the join of an element read)"; ok=0; };
  "$SPINEL" test/array_concat_to_ary_override.rb --emit-types -o "$tmp/concat.json" >/dev/null 2>&1 &&
  test "$(grep -c '"name":"concat","dispatch":"direct"}' "$tmp/concat.json")" = 2 || { echo "infer-test: FAIL (--emit-types: concat inherited its operand's to_ary dispatch)"; ok=0; };
  "$SPINEL" test/concat_to_ary_version.rb --emit-types -o "$tmp/nested_concat.json" >/dev/null 2>&1 &&
  test "$(grep -c '"line":28,.*"name":"concat","dispatch":"direct"}' "$tmp/nested_concat.json")" = 2 || { echo "infer-test: FAIL (--emit-types: nested concat inherited a conversion target)"; ok=0; };
  grep -q '"line":16,"col":4,.*"kind":"CallNode","name":"widen","dispatch":"direct","callee":"widen"' "$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: a direct call names its callee)"; ok=0; };
  grep -q '"line":13,"col":19,.*"kind":"CallNode","name":"dist2","dispatch":"switch","candidates":\["Point#dist2"\]' "$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: a switch lists its candidate defs)"; ok=0; };
  grep -q '"kind":"DefNode","name":"dist2",.*"owner":"Point","signature":"(untyped) -> Integer","widened":true' "$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: a def carries its owner and signature)"; ok=0; };
  grep -q '"kind":"DefNode","name":"widen",.*"owner":"Object","signature":"(untyped, Integer) -> untyped","widened":true' "$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: a top-level def is owned by Object)"; ok=0; };
  grep '"kind":"DefNode","name":"x",' "$tmp/et.json" | grep -q '"signature":"() -> Integer"' && ! grep '"kind":"DefNode","name":"x",' "$tmp/et.json" | grep -q '"widened"' || { echo "infer-test: FAIL (--emit-types: an unwidened def carries no widened flag)"; ok=0; };
  "$SPINEL" test/infer/emit_types_fields.rb --emit-types -o "$tmp/et2.json" -S > "$tmp/et2.c" 2>/dev/null || { echo "infer-test: FAIL (--emit-types -S)"; ok=0; };
  cmp -s "$tmp/et.json" "$tmp/et2.json" && grep -q 'sp_Point_dist2' "$tmp/et2.c" || { echo "infer-test: FAIL (--emit-types -S: the same JSON and the C in one run)"; ok=0; };
  "$SPINEL" test/infer/emit_types_fields.rb -S > "$tmp/et3.c" 2>/dev/null && cmp -s "$tmp/et2.c" "$tmp/et3.c" || { echo "infer-test: FAIL (--emit-types -S: the C is the one -S alone emits, not the debug compile's)"; ok=0; };
  "$SPINEL" test/infer/emit_types_fields.rb --no-line-map --emit-types -o "$tmp/et4.json" >/dev/null 2>&1 && cmp -s "$tmp/et.json" "$tmp/et4.json" || { echo "infer-test: FAIL (--emit-types: positions survive --no-line-map)"; ok=0; };
  printf 'def helper(x)\n  x +\nend\n' > "$tmp/pe_lib.rb"; printf 'require_relative "pe_lib"\nputs helper(1)\n' > "$tmp/pe.rb";
  (cd "$tmp" && "$SPINEL_ABS" pe.rb --emit-types -o pe.json 2> pe.err; test $? -eq 1) || { echo "infer-test: FAIL (a parse error still exits 1)"; ok=0; };
  grep -qx 'pe_lib.rb:3: syntax errors found' "$tmp/pe.err" && grep -qx '    | ^~~ unexpected .*' "$tmp/pe.err" || { echo "infer-test: FAIL (a parse error is placed, file:line and its underline, through the require map)"; cat "$tmp/pe.err"; ok=0; };
  grep -q '"types": \[' "$tmp/pe.json" && grep -q '{"file":"pe_lib.rb","line":3,"col":0,"end_line":3,"end_col":3,"severity":"error","message":"unexpected' "$tmp/pe.json" || { echo "infer-test: FAIL (--emit-types on a parse error writes the errors as diagnostics)"; ok=0; };
  "$SPINEL" test/infer/emit_types_sym_proc_columns.rb --emit-types -o "$tmp/spc.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on emit_types_sym_proc_columns)"; ok=0; };
  grep -q '"line":4,"col":34,"end_line":4,"end_col":35,"kind":"RequiredParameterNode","name":"s"' "$tmp/spc.json" &&
  grep -q '"line":4,"col":19,"end_line":4,"end_col":25,"kind":"BlockNode"' "$tmp/spc.json" || { echo "infer-test: FAIL (--emit-types: the nodes on a line with &:to_s keep their columns)"; ok=0; };
  printf 'p [1, 2].map(&:to_s).join(",") }\n' > "$tmp/pe2.rb";
  "$SPINEL" "$tmp/pe2.rb" -S >/dev/null 2> "$tmp/pe2.err";
  awk '/^> 1 \| /{a=index($0,"}")} /^    \| *\^ unexpected/{b=index($0,"^")} END{exit !(a && a==b)}' "$tmp/pe2.err" || { echo "infer-test: FAIL (a parse error after &:to_s is placed at its own column)"; cat "$tmp/pe2.err"; ok=0; };
  "$SPINEL" test/infer/emit_types_fields.rb --warn-widen -c -o "$tmp/ww.c" 2> "$tmp/ww.err" >/dev/null || { echo "infer-test: FAIL (--warn-widen compiles)"; ok=0; };
  test "$(grep -c ': warning: ' "$tmp/ww.err")" = 3 && grep -q '^spinel: test/infer/emit_types_fields.rb:6:13: warning: parameter `o` of `dist2` widened to untyped' "$tmp/ww.err" && grep -q '^spinel: test/infer/emit_types_fields.rb:11:1: warning: the return of `widen` widened' "$tmp/ww.err" || { echo "infer-test: FAIL (--warn-widen: one warning per widened slot, at the slot, 1-based column)"; cat "$tmp/ww.err"; ok=0; };
  "$SPINEL" test/infer/emit_types_fields.rb -c -o "$tmp/nw.c" 2>&1 >/dev/null | grep -q ': warning: ' && { echo "infer-test: FAIL (a plain compile stays quiet about widening)"; ok=0; };
  "$SPINEL" test/infer/warn_boxed_builtin.rb --warn-boxed-builtin -c -o "$tmp/wbb.c" 2> "$tmp/wbb.err" >/dev/null || { echo "infer-test: FAIL (--warn-boxed-builtin compiles)"; ok=0; };
  test "$(grep -c ': warning: ' "$tmp/wbb.err")" = 4 && grep -q '^spinel: test/infer/warn_boxed_builtin.rb:3:3: warning: builtin `values_at` called on a boxed receiver (nil | Array\[Integer\])' "$tmp/wbb.err" && grep -q '^spinel: test/infer/warn_boxed_builtin.rb:7:1: warning: builtin `step` called on a boxed receiver (Integer | Range\[String\])' "$tmp/wbb.err" && grep -q '^spinel: test/infer/warn_boxed_builtin.rb:10:1: warning: builtin `store` called on a boxed receiver (Hash\[untyped, untyped\] | Symbol)' "$tmp/wbb.err" && grep -q '^spinel: test/infer/warn_boxed_builtin.rb:2:5: note: written `nil` is nil' "$tmp/wbb.err" || { echo "infer-test: FAIL (--warn-boxed-builtin: one warning per boxed builtin call, at the call, with the receiver's kinds and why; none for a typed receiver or an Object method)"; cat "$tmp/wbb.err"; ok=0; };
  "$SPINEL" test/infer/warn_boxed_builtin.rb -c -o "$tmp/wbn.c" 2>&1 >/dev/null | grep -q ': warning: ' && { echo "infer-test: FAIL (a plain compile stays quiet about boxed builtin calls)"; ok=0; };
  cmp -s "$tmp/wbb.c" "$tmp/wbn.c" || { echo "infer-test: FAIL (--warn-boxed-builtin leaves the C as it was)"; ok=0; };
  "$SPINEL" test/infer/warn_boxed_builtin.rb --warn-boxed-builtin --emit-types -o "$tmp/wbb.json" >/dev/null 2>&1 && grep -q '"kind":"boxed_builtin","method":"values_at","receiver_kinds":\["nil","Array\[Integer\]"\]' "$tmp/wbb.json" || { echo "infer-test: FAIL (--warn-boxed-builtin: the same calls in the --emit-types diagnostics)"; ok=0; };
  "$SPINEL" test/infer/warn_conditional_def.rb --warn-conditional-def -c -o "$tmp/wcd.c" 2>&1 >/dev/null | grep "^spinel: " > "$tmp/wcd.err" || { echo "infer-test: FAIL (--warn-conditional-def compiles)"; ok=0; };
  cmp -s "$tmp/wcd.err" test/infer/warn_conditional_def.warnings || { echo "infer-test: FAIL (--warn-conditional-def: one warning per definition the run decides, at the definition, with what holds it; none for one that runs once as the program loads)"; diff test/infer/warn_conditional_def.warnings "$tmp/wcd.err"; ok=0; };
  "$SPINEL" test/infer/warn_conditional_def.rb -c -o "$tmp/wcn.c" 2>&1 >/dev/null | grep -q ': warning: ' && { echo "infer-test: FAIL (a plain compile stays quiet about conditional definitions)"; ok=0; };
  cmp -s "$tmp/wcd.c" "$tmp/wcn.c" || { echo "infer-test: FAIL (--warn-conditional-def leaves the C as it was)"; ok=0; };
  "$SPINEL" test/infer/warn_conditional_def.rb --warn-conditional-def --no-line-map -c -o "$tmp/wcl.c" 2>&1 >/dev/null | grep "^spinel: " | cmp -s - test/infer/warn_conditional_def.warnings && ! grep -q '^#line' "$tmp/wcl.c" || { echo "infer-test: FAIL (--warn-conditional-def places its warnings under --no-line-map and leaves it on)"; ok=0; };
  "$SPINEL" test/infer/warn_conditional_def.rb --warn-conditional-def --emit-types -o "$tmp/wcd.json" >/dev/null 2>&1 && awk -F'"' '$20 == "conditional_def" { sub(/^Spinel: /, "", $32); printf "spinel: %s:%d:%d: warning: %s: the run decides what it defines, not the compiler\n", $4, substr($7, 2), substr($9, 2) + 1, $32; if ($44 == "role") printf "spinel: %s:%d:%d: note: %s holds it\n", $38, substr($41, 2), substr($43, 2) + 1, $46 }' "$tmp/wcd.json" | cmp -s - test/infer/warn_conditional_def.warnings && grep -q '"kind":"conditional_def","when":"condition","definition":"class Late"' "$tmp/wcd.json" || { echo "infer-test: FAIL (--warn-conditional-def: the same definitions in the --emit-types diagnostics)"; ok=0; };
  "$SPINEL" test/infer/emit_types_fields.rb --warn-widen --no-line-map -c -o "$tmp/ww2.c" 2>&1 >/dev/null | grep -q '^spinel: test/infer/emit_types_fields.rb:6:13: warning' || { echo "infer-test: FAIL (--warn-widen places past --no-line-map)"; ok=0; };
  "$SPINEL" test/defined_guard_and_quiet.rb -c -o "$tmp/dgq.c" 2>&1 >/dev/null | grep -q 'defined nowhere' && { echo "infer-test: FAIL (a constant behind a false defined? guard on the left of && warned)"; ok=0; };
  printf 'Here = 1\np(defined?(::Here) && ::Lost)\n' > "$tmp/dgw.rb";
  "$SPINEL" "$tmp/dgw.rb" -c -o "$tmp/dgw.c" 2>&1 >/dev/null | grep -q 'uninitialized constant Lost: defined nowhere' || { echo "infer-test: FAIL (a missing constant behind a true defined? guard stays warned)"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_prepend_shadow.rb --emit-rbs -o "$tmp/eps.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_prepend_shadow)"; ok=0; };
  [ "$(grep -c 'def speak:' "$tmp/eps.rbs")" = 2 ] && ! grep -q 'def __prep [0-9]' "$tmp/eps.rbs" || { echo "infer-test: FAIL (--emit-rbs declared a prepend's hidden copy)"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_prepend_copy_name.rb --emit-rbs -o "$tmp/epc.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_prepend_copy_name)"; ok=0; };
  [ "$(grep -c 'def speak:' "$tmp/epc.rbs")" = 2 ] && grep -q 'def `__prep 0 speak`' "$tmp/epc.rbs" && ! grep -q 'def __prep 1 speak' "$tmp/epc.rbs" || { echo "infer-test: FAIL (--emit-rbs left out a method named like a prepend's hidden copy, or declared the copy)"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_synth_names.rb --emit-rbs -o "$tmp/esn.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_synth_names)"; ok=0; };
  ! grep -Eq '^  def (self\.)?(__|[^:]*[# ])' "$tmp/esn.rbs" && [ "$(grep -c '^  def ' "$tmp/esn.rbs")" = 8 ] || { echo "infer-test: FAIL (--emit-rbs declared a method the compiler made, or left out one of the program's)"; cat "$tmp/esn.rbs"; ok=0; };
  mkdir -p "$tmp/esnsig" && cp "$tmp/esn.rbs" "$tmp/esnsig/" && "$SPINEL" test/infer/emit_rbs_synth_names.rb --rbs "$tmp/esnsig" -c -o "$tmp/esn.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (--rbs refused emit_rbs_synth_names's own --emit-rbs)"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_struct_shape.rb --emit-rbs -o "$tmp/ess.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_struct_shape)"; ok=0; };
  grep -qF 'def self.new: (?Integer, ?Integer) -> instance | (?x: Integer, ?y: Integer) -> instance' "$tmp/ess.rbs" && grep -qF 'def self.new: (?name: String) -> instance' "$tmp/ess.rbs" && grep -qF 'def self.new: (Integer, Integer) -> instance | (l: Integer, r: Integer) -> instance' "$tmp/ess.rbs" && [ "$(grep -c 'def self.new' "$tmp/ess.rbs")" = 3 ] && ! grep -q 'def each' "$tmp/ess.rbs" || { echo "infer-test: FAIL (--emit-rbs left out a Struct's or a Data's new, or wrote the iterators it inherits from Struct)"; cat "$tmp/ess.rbs"; ok=0; };
  mkdir -p "$tmp/esssig" && cp "$tmp/ess.rbs" "$tmp/esssig/" && "$SPINEL" test/infer/emit_rbs_struct_shape.rb --rbs "$tmp/esssig" -o "$tmp/ess" >/dev/null 2>&1 && "$tmp/ess" > "$tmp/ess.out" 2>&1 && cmp -s "$tmp/ess.out" test/infer/emit_rbs_struct_shape.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_struct_shape's own --emit-rbs did not run as the program)"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_reads_back.rb --emit-rbs -o "$tmp/erb.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_reads_back)"; ok=0; };
  ! grep -q '::::' "$tmp/erb.rbs" && grep -qx 'class A::Item' "$tmp/erb.rbs" && grep -qx 'class B::Item' "$tmp/erb.rbs" && ! grep -q 'def __enum' "$tmp/erb.rbs" && [ "$(grep -c 'def add:' "$tmp/erb.rbs")" = 1 ] && grep -q 'self.@origin:' "$tmp/erb.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote A::::Item or left A::Item out, a helper method, a def per version, or a class object's ivar as an instance's)"; ok=0; };
  grep -q '^module A$' "$tmp/erb.rbs" && ! grep -q '^class A$' "$tmp/erb.rbs" || { echo "infer-test: FAIL (--emit-rbs declared a module as a class)"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_return_union_once.rb --emit-rbs -o "$tmp/ero.rbs" >/dev/null 2>&1 && grep -q '^  def run: () ?{ (Integer) -> untyped } -> untyped$' "$tmp/ero.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote a return of two kinds RBS spells alike as (untyped | untyped))"; cat "$tmp/ero.rbs"; ok=0; };
  mkdir -p "$tmp/erbsig" && cp "$tmp/erb.rbs" "$tmp/erbsig/" && "$SPINEL" test/infer/emit_rbs_reads_back.rb --rbs "$tmp/erbsig" -c -o "$tmp/erb.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (--rbs refused emit_rbs_reads_back's own --emit-rbs)"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_overload_shared_shape.rb --emit-rbs -o "$tmp/eos.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_overload_shared_shape)"; ok=0; };
  grep -qF 'def f: (Integer) -> String | (Integer) -> Integer' "$tmp/eos.rbs" || { echo "infer-test: FAIL (--emit-rbs dropped a version of a method whose shape another method has)"; cat "$tmp/eos.rbs"; ok=0; };
  mkdir -p "$tmp/eossig" && cp "$tmp/eos.rbs" "$tmp/eossig/" && "$SPINEL" test/infer/emit_rbs_overload_shared_shape.rb --rbs "$tmp/eossig" -o "$tmp/eos" >/dev/null 2>&1 && "$tmp/eos" | cmp -s - test/infer/emit_rbs_overload_shared_shape.rb.expected || { echo "infer-test: FAIL (--rbs read back emit_rbs_overload_shared_shape's own --emit-rbs to another answer)"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_keyed_classes.rb --emit-rbs -o "$tmp/ekc.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_keyed_classes)"; ok=0; };
  for k in A::Item B::Item A::String Http__Client; do grep -qx "class $k" "$tmp/ekc.rbs" || { echo "infer-test: FAIL (--emit-rbs left out $k, a class the compiler keys apart from its Ruby name)"; ok=0; }; done;
  mkdir -p "$tmp/ekcsig" && cp "$tmp/ekc.rbs" "$tmp/ekcsig/" && "$SPINEL" test/infer/emit_rbs_keyed_classes.rb --rbs "$tmp/ekcsig" -c -o "$tmp/ekc.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (--rbs refused emit_rbs_keyed_classes's own --emit-rbs)"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_core_superclass.rb --emit-rbs -o "$tmp/ecs.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_core_superclass)"; ok=0; };
  grep -q '^class AppError < RuntimeError$' "$tmp/ecs.rbs" && grep -q '^class Store::Missing < KeyError\[untyped, untyped\]$' "$tmp/ecs.rbs" && grep -q '^class Wrapped < StandardError$' "$tmp/ecs.rbs" && grep -q '^class Gone < Errno::ENOENT$' "$tmp/ecs.rbs" && grep -q '^class Late < AppError$' "$tmp/ecs.rbs" || { echo "infer-test: FAIL (--emit-rbs left out a core exception superclass)"; cat "$tmp/ecs.rbs"; ok=0; };
  mkdir -p "$tmp/ecssig" && cp "$tmp/ecs.rbs" "$tmp/ecssig/" && "$SPINEL" test/infer/emit_rbs_core_superclass.rb --rbs "$tmp/ecssig" -c -o "$tmp/ecs.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (--rbs refused emit_rbs_core_superclass's own --emit-rbs)"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_mixins.rb --emit-rbs -o "$tmp/emx.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_mixins)"; ok=0; };
  grep -q '^  include Comparable$' "$tmp/emx.rbs" && grep -q '^  include Shop::Named$' "$tmp/emx.rbs" && grep -q '^  prepend Loud$' "$tmp/emx.rbs" && grep -q '^  extend Maker$' "$tmp/emx.rbs" && grep -q '^  include Enumerable\[untyped\]$' "$tmp/emx.rbs" || { echo "infer-test: FAIL (--emit-rbs left out a module a class includes, prepends or extends)"; cat "$tmp/emx.rbs"; ok=0; };
  mkdir -p "$tmp/emxsig" && cp "$tmp/emx.rbs" "$tmp/emxsig/" && "$SPINEL" test/infer/emit_rbs_mixins.rb --rbs "$tmp/emxsig" -c -o "$tmp/emx.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (--rbs refused emit_rbs_mixins's own --emit-rbs)"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_module_copies.rb --emit-rbs -o "$tmp/emc.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_module_copies)"; ok=0; };
  grep -q '^  def run: (bool) -> Integer?$' "$tmp/emc.rbs" && grep -q '^  def name_of: (Integer) -> untyped$' "$tmp/emc.rbs" || { echo "infer-test: FAIL (--emit-rbs declared a module's method with its own body's type, not what its includers' copies run)"; cat "$tmp/emc.rbs"; ok=0; };
  mkdir -p "$tmp/emcsig" && cp "$tmp/emc.rbs" "$tmp/emcsig/" && "$SPINEL" test/infer/emit_rbs_module_copies.rb --rbs "$tmp/emcsig" -o "$tmp/emc" >/dev/null 2>&1 && "$tmp/emc" | cmp -s - test/infer/emit_rbs_module_copies.rb.expected || { echo "infer-test: FAIL (--rbs read back emit_rbs_module_copies's own --emit-rbs to another answer)"; ok=0; };
  rm -rf "$tmp/eacsig" && mkdir -p "$tmp/eacsig" && "$SPINEL" test/infer/emit_rbs_anon_class.rb --emit-rbs -o "$tmp/eacsig/eac.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_anon_class)"; ok=0; };
  grep -qx 'class Dyn' "$tmp/eacsig/eac.rbs" && grep -q '^class Record < Struct\[untyped\]$' "$tmp/eacsig/eac.rbs" && grep -q '^  def mk: () -> untyped' "$tmp/eacsig/eac.rbs" && ! grep -q 'SpinelAnonClass' "$tmp/eacsig/eac.rbs" || { echo "infer-test: FAIL (--emit-rbs declared a Class.new class by the compiler's SpinelAnonClass name, not the constant that names it)"; cat "$tmp/eacsig/eac.rbs"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_anon_class.rb --rbs "$tmp/eacsig" -o "$tmp/eac" >/dev/null 2>&1 && "$tmp/eac" > "$tmp/eac.out" 2>&1 && cmp -s "$tmp/eac.out" test/infer/emit_rbs_anon_class.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_anon_class's own --emit-rbs did not run as the program)"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_attrs.rb --emit-rbs -o "$tmp/eat.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_attrs)"; ok=0; };
  grep -q '^  attr_accessor x: Integer$' "$tmp/eat.rbs" && grep -q '^  attr_reader y: Float$' "$tmp/eat.rbs" && grep -q '^  attr_writer tag: String$' "$tmp/eat.rbs" && ! grep -q 'attr_reader size' "$tmp/eat.rbs" || { echo "infer-test: FAIL (--emit-rbs left out an attr, or wrote one the class also defs)"; cat "$tmp/eat.rbs"; ok=0; };
  mkdir -p "$tmp/eatsig" && cp "$tmp/eat.rbs" "$tmp/eatsig/" && "$SPINEL" test/infer/emit_rbs_attrs.rb --rbs "$tmp/eatsig" -c -o "$tmp/eat.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (--rbs refused emit_rbs_attrs's own --emit-rbs)"; ok=0; };
  if [ -f "$RBS_INC/rbs/parser.h" ]; then
  mkdir -p "$tmp/esd" && cp test/infer/emit_rbs_skips_declared/hand.rbs "$tmp/esd/" &&
  "$SPINEL" test/infer/emit_rbs_skips_declared.rb --rbs "$tmp/esd" --emit-rbs -o "$tmp/esd/generated.rbs" >/dev/null 2>&1 && cp "$tmp/esd/generated.rbs" "$tmp/esd1.rbs" &&
  "$SPINEL" test/infer/emit_rbs_skips_declared.rb --rbs "$tmp/esd" --emit-rbs -o "$tmp/esd/generated.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_skips_declared)"; ok=0; };
  ! grep -Eq '^  (def (twice|label|self\.origin)|@y|self\.@made|attr_(reader|accessor) x):' "$tmp/esd/generated.rbs" && grep -q '^  def half:' "$tmp/esd/generated.rbs" && grep -q '^  attr_writer x: Integer$' "$tmp/esd/generated.rbs" && grep -q '^  def sum:' "$tmp/esd/generated.rbs" && cmp -s "$tmp/esd1.rbs" "$tmp/esd/generated.rbs" || { echo "infer-test: FAIL (--emit-rbs declared a member a --rbs file declares, or left out one no file declares, or read its own earlier output as one)"; cat "$tmp/esd/generated.rbs"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_skips_declared.rb --rbs "$tmp/esd" -o "$tmp/esd.bin" >/dev/null 2>&1 && "$tmp/esd.bin" | cmp -s - test/infer/emit_rbs_skips_declared.rb.expected || { echo "infer-test: FAIL (--rbs refused emit_rbs_skips_declared's --emit-rbs beside the file it was generated with)"; ok=0; };
  else echo "infer-test: emit_rbs_skips_declared skipped (no rbs parser)"; fi;
  mkdir -p "$tmp/esasig" && "$SPINEL" test/infer/emit_rbs_singleton_attrs.rb --emit-rbs -o "$tmp/esasig/esa.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_singleton_attrs)"; ok=0; };
  grep -q '^  attr_accessor self.level: Integer$' "$tmp/esasig/esa.rbs" && grep -q '^  attr_reader self.mode: String$' "$tmp/esasig/esa.rbs" && grep -q '^  attr_writer self.tag: String$' "$tmp/esasig/esa.rbs" && ! grep -q 'attr_reader self.size' "$tmp/esasig/esa.rbs" && [ "$(grep -c 'attr_' "$tmp/esasig/esa.rbs")" = 3 ] || { echo "infer-test: FAIL (--emit-rbs left out a class << self attr, wrote one the class also defs, or wrote a subclass's inherited one)"; cat "$tmp/esasig/esa.rbs"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_singleton_attrs.rb --rbs "$tmp/esasig" -o "$tmp/esa" >/dev/null 2>&1 && "$tmp/esa" > "$tmp/esa.out" 2>&1 && cmp -s "$tmp/esa.out" test/infer/emit_rbs_singleton_attrs.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_singleton_attrs's own --emit-rbs did not run as the program)"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_builtin_superclass.rb --emit-rbs -o "$tmp/ebs.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_builtin_superclass)"; ok=0; };
  grep -q '^class Stack < Array\[untyped\]$' "$tmp/ebs.rbs" && grep -q '^class Table < Hash\[untyped, untyped\]$' "$tmp/ebs.rbs" && grep -q '^class Name < String$' "$tmp/ebs.rbs" && grep -q '^class Span < Range\[untyped\]$' "$tmp/ebs.rbs" && grep -q '^class Blank < BasicObject$' "$tmp/ebs.rbs" && grep -q '^class Box$' "$tmp/ebs.rbs" && grep -q '^class Point < Struct\[untyped\]$' "$tmp/ebs.rbs" && grep -q '^class Pair < Data$' "$tmp/ebs.rbs" || { echo "infer-test: FAIL (--emit-rbs left out a core superclass that is no exception)"; cat "$tmp/ebs.rbs"; ok=0; };
  rm -rf "$tmp/ebssig" && mkdir -p "$tmp/ebssig" && cp "$tmp/ebs.rbs" "$tmp/ebssig/" && "$SPINEL" test/infer/emit_rbs_builtin_superclass.rb --rbs "$tmp/ebssig" -o "$tmp/ebs" >/dev/null 2>&1 && "$tmp/ebs" > "$tmp/ebs.out" 2>&1 && cmp -s "$tmp/ebs.out" test/infer/emit_rbs_builtin_superclass.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_builtin_superclass's own --emit-rbs did not run as the program)"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_non_ascii_names.rb --emit-rbs -o "$tmp/ena.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_non_ascii_names)"; ok=0; };
  grep -q '^  def `caf' "$tmp/ena.rbs" && grep -q '^  def self.`th' "$tmp/ena.rbs" && ! grep -q '@' "$tmp/ena.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote a method name past ASCII bare, or an ivar RBS cannot spell)"; ok=0; };
  rm -rf "$tmp/einsig" && mkdir -p "$tmp/einsig" && "$SPINEL" test/infer/emit_rbs_ivar_names.rb --emit-rbs -o "$tmp/einsig/ein.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_ivar_names)"; ok=0; };
  ! grep -q '@ok' "$tmp/einsig/ein.rbs" && grep -q '^  @count: Integer$' "$tmp/einsig/ein.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote an ivar RBS cannot spell, @ok?, or left out one it can)"; cat "$tmp/einsig/ein.rbs"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_ivar_names.rb --rbs "$tmp/einsig" -o "$tmp/ein" >/dev/null 2>&1 && "$tmp/ein" > "$tmp/ein.out" 2>&1 && cmp -s "$tmp/ein.out" test/infer/emit_rbs_ivar_names.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_ivar_names's own --emit-rbs did not run as the program)"; ok=0; };
  grep -q '^  def initialize: (Integer) -> void$' "$tmp/erb.rbs" || { echo "infer-test: FAIL (--emit-rbs gave initialize the type of its last expression, not void)"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_program_helper_names.rb --emit-rbs -o "$tmp/eph.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_program_helper_names)"; ok=0; };
  [ "$(grep -Ec '^  def __(int|flt|cmp|mon|enum)_' "$tmp/eph.rbs")" = 6 ] && ! grep -q '__[0-9]' "$tmp/eph.rbs" || { echo "infer-test: FAIL (--emit-rbs left out a method of the program named like a helper, or declared a helper)"; cat "$tmp/eph.rbs"; ok=0; };
  mkdir -p "$tmp/enusig" && "$SPINEL" test/infer/emit_rbs_non_utf8_names.rb --emit-rbs -o "$tmp/enusig/enu.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_non_utf8_names)"; ok=0; };
  [ "$(grep -c '^  def ' "$tmp/enusig/enu.rbs")" = 1 ] && grep -q '^  def count: () -> Integer$' "$tmp/enusig/enu.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote a method name that is not UTF-8, or left out one that is)"; cat "$tmp/enusig/enu.rbs"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_non_utf8_names.rb --rbs "$tmp/enusig" -o "$tmp/enu" >/dev/null 2>&1 && "$tmp/enu" > "$tmp/enu.out" 2>&1 && cmp -s "$tmp/enu.out" test/infer/emit_rbs_non_utf8_names.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_non_utf8_names's own --emit-rbs did not run as the program)"; ok=0; };
  "$SPINEL" test/infer/poly_call_refused_arm_answers_nothing.rb --emit-rbs -o "$tmp/pra.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on poly_call_refused_arm_answers_nothing)"; ok=0; };
  grep -q '^  @value: Integer$' "$tmp/pra.rbs" || { echo "infer-test: FAIL (a poly call took the return of a method that cannot take its arguments: @value is not Integer)"; ok=0; };
  rm -rf "$tmp/eassig" && mkdir -p "$tmp/eassig" && "$SPINEL" test/infer/emit_rbs_anon_struct_type.rb --emit-rbs -o "$tmp/eassig/eas.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_anon_struct_type)"; ok=0; };
  grep -q '^  def mk: () -> untyped$' "$tmp/eassig/eas.rbs" && ! grep -q 'StructAnon' "$tmp/eassig/eas.rbs" || { echo "infer-test: FAIL (--emit-rbs named an anonymous Struct by the compiler's StructAnon_ name)"; cat "$tmp/eassig/eas.rbs"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_anon_struct_type.rb --rbs "$tmp/eassig" -o "$tmp/eas" >/dev/null 2>&1 && "$tmp/eas" > "$tmp/eas.out" 2>&1 && cmp -s "$tmp/eas.out" test/infer/emit_rbs_anon_struct_type.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_anon_struct_type's own --emit-rbs did not run as the program)"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_param_kinds.rb --emit-rbs -o "$tmp/epk.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_param_kinds)"; ok=0; };
  grep -q '^  def g: (Integer, ?Integer, \*untyped, k: Integer, ?j: String, \*\*untyped) ?{ (\*untyped) -> untyped } -> Integer' "$tmp/epk.rbs" && grep -q '^  def h: () ?{ (Integer) -> untyped } -> Integer$' "$tmp/epk.rbs" && grep -q '^  def lead: (?Integer, Integer) -> Integer$' "$tmp/epk.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote an optional, rest, keyword or block parameter as a required positional)"; cat "$tmp/epk.rbs"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_yield_types.rb --emit-rbs -o "$tmp/eyt.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_yield_types)"; ok=0; };
  grep -q '^  def run_twice: () ?{ (Integer) -> untyped } -> untyped$' "$tmp/eyt.rbs" && grep -q '^  def pair: (Hash\[String, Integer\]) ?{ (String, Integer) -> untyped } -> Hash\[String, Integer\]$' "$tmp/eyt.rbs" && grep -q '^  def same: () ?{ (Integer) -> untyped } -> Integer$' "$tmp/eyt.rbs" || { echo "infer-test: FAIL (--emit-rbs left out the types a method yields, or gave a method answering its block's value one call site's type)"; cat "$tmp/eyt.rbs"; ok=0; };
  rm -rf "$tmp/rtsig" && mkdir -p "$tmp/rtsig" && cp "$tmp/eyt.rbs" "$tmp/rtsig/" && "$SPINEL" test/infer/emit_rbs_yield_types.rb --rbs "$tmp/rtsig" -o "$tmp/rt" >/dev/null 2>&1 && "$tmp/rt" > "$tmp/rt.out" 2>&1 && cmp -s "$tmp/rt.out" test/infer/emit_rbs_yield_types.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_yield_types's own --emit-rbs did not run as the program)"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_quoted_names.rb --emit-rbs -o "$tmp/eqn.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_quoted_names)"; ok=0; };
  grep -q '^  def `foo-bar`:' "$tmp/eqn.rbs" && grep -q '^  def `9lives`:' "$tmp/eqn.rbs" && grep -q '^  def <=>:' "$tmp/eqn.rbs" && grep -q '^  def size=:' "$tmp/eqn.rbs" && grep -q '^  def ok?:' "$tmp/eqn.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote a name RBS cannot spell bare, or quoted one it can)"; cat "$tmp/eqn.rbs"; ok=0; };
  mkdir -p "$tmp/eunsig" && "$SPINEL" test/infer/emit_rbs_unquotable_names.rb --emit-rbs -o "$tmp/eunsig/eun.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_unquotable_names)"; ok=0; };
  [ "$(grep -c '^  def ' "$tmp/eunsig/eun.rbs")" = 2 ] && grep -q '^  def `a$' "$tmp/eunsig/eun.rbs" && grep -q '^  def count: () -> Integer$' "$tmp/eunsig/eun.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote a method name RBS cannot write, or left out one it can)"; cat "$tmp/eunsig/eun.rbs"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_unquotable_names.rb --rbs "$tmp/eunsig" -o "$tmp/eun" >/dev/null 2>&1 && "$tmp/eun" > "$tmp/eun.out" 2>&1 && cmp -s "$tmp/eun.out" test/infer/emit_rbs_unquotable_names.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_unquotable_names's own --emit-rbs did not run as the program)"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_object_once.rb --emit-rbs -o "$tmp/eoo.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_object_once)"; ok=0; };
  [ "$(grep -c '^class Object$' "$tmp/eoo.rbs")" = 1 ] && [ "$(grep -c 'def label:' "$tmp/eoo.rbs")" = 1 ] && [ "$(grep -c 'def shout:' "$tmp/eoo.rbs")" = 1 ] || { echo "infer-test: FAIL (--emit-rbs wrote Object's methods in two blocks, or a def of Object's twice)"; cat "$tmp/eoo.rbs"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_object_library_reopen.rb --emit-rbs -o "$tmp/eol.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_object_library_reopen)"; ok=0; };
  [ "$(grep -c '^class Object$' "$tmp/eol.rbs")" = 1 ] && [ "$(grep -c '^  def ' "$tmp/eol.rbs")" = 1 ] && grep -q '^  def fetch: (Integer) -> String$' "$tmp/eol.rbs" || { echo "infer-test: FAIL (--emit-rbs left out a top-level def where a library reopens Object, or wrote the library's)"; cat "$tmp/eol.rbs"; ok=0; };
  printf 'require "json"\ndef self.k = 1\np k\n' > "$tmp/eok.rb"; "$SPINEL" "$tmp/eok.rb" --emit-rbs -o "$tmp/eok.rbs" >/dev/null 2>&1 && ! grep -q 'class Object' "$tmp/eok.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote an empty class Object for main's own def self.k)"; cat "$tmp/eok.rbs"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_generic_reopen.rb --emit-rbs -o "$tmp/egr.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_generic_reopen)"; ok=0; };
  grep -q '^class Array\[unchecked out E\]$' "$tmp/egr.rbs" && grep -q '^class Hash\[unchecked out K, unchecked out V\]$' "$tmp/egr.rbs" && grep -q '^class Range\[out E\]$' "$tmp/egr.rbs" || { echo "infer-test: FAIL (--emit-rbs reopened a generic core class without the type parameters the core declares)"; cat "$tmp/egr.rbs"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_argf.rb --emit-rbs -o "$tmp/eag.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_argf)"; ok=0; };
  grep -q '^  def src: () -> RBS::Unnamed::ARGFClass$' "$tmp/eag.rbs" && ! grep -q 'ARGF$\|(ARGF)' "$tmp/eag.rbs" || { echo "infer-test: FAIL (--emit-rbs typed ARGF as ARGF, which RBS has no type of)"; cat "$tmp/eag.rbs"; ok=0; };
  mkdir -p "$tmp/emf" && "$SPINEL" test/infer/emit_rbs_module_file.rb --emit-rbs -o "$tmp/emf/emf.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_module_file)"; ok=0; };
  grep -q '^  def name_of: (Module) -> String$' "$tmp/emf/emf.rbs" && grep -q '^  def open_self: () -> File$' "$tmp/emf/emf.rbs" && grep -q '^  def out: (bool) -> IO$' "$tmp/emf/emf.rbs" || { echo "infer-test: FAIL (--emit-rbs typed a module as a Class, a File as an IO, or an IO as a File)"; cat "$tmp/emf/emf.rbs"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_module_file.rb --rbs "$tmp/emf" -o "$tmp/emf/rt" >/dev/null 2>&1 && "$tmp/emf/rt" 2>&1 | cmp -s - test/infer/emit_rbs_module_file.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_module_file's own --emit-rbs did not run as the program)"; ok=0; };
  mkdir -p "$tmp/ekt" && "$SPINEL" test/infer/emit_rbs_kind_two_classes.rb --emit-rbs -o "$tmp/ekt/ekt.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_kind_two_classes)"; ok=0; };
  grep -q '^  def st: () -> (IO | File::Stat)$' "$tmp/ekt/ekt.rbs" && grep -q '^  def err: () -> (IO | File::Stat)$' "$tmp/ekt/ekt.rbs" && grep -q '^  def um: () -> (Method | UnboundMethod)$' "$tmp/ekt/ekt.rbs" && grep -q '^  def bm: () -> (Method | UnboundMethod)$' "$tmp/ekt/ekt.rbs" || { echo "infer-test: FAIL (--emit-rbs typed a value that may be a File::Stat as an IO, or an UnboundMethod as a Method)"; cat "$tmp/ekt/ekt.rbs"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_kind_two_classes.rb --rbs "$tmp/ekt" -o "$tmp/ekt/rt" >/dev/null 2>&1 && "$tmp/ekt/rt" 2>&1 | cmp -s - test/infer/emit_rbs_kind_two_classes.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_kind_two_classes's own --emit-rbs did not run as the program)"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_nullable.rb --emit-rbs -o "$tmp/enl.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_nullable)"; ok=0; };
  grep -q 'def find: (Array\[Integer\], Integer) -> Integer?$' "$tmp/enl.rbs" && grep -q 'def name_at: (Array\[String\], Integer) -> String?$' "$tmp/enl.rbs" && grep -q 'def size_of: (Array\[Integer\]) -> Integer$' "$tmp/enl.rbs" && grep -q 'def label: (?Integer?, ?k: Integer?) -> String$' "$tmp/enl.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote a value that may be nil without ?, or one that cannot be nil with it)"; cat "$tmp/enl.rbs"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_nullable_elements.rb --emit-rbs -o "$tmp/ene.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_nullable_elements)"; ok=0; };
  grep -q 'def total: (Array\[Float?\]) -> ' "$tmp/ene.rbs" && grep -q 'def count: (Array\[String?\]) -> Integer$' "$tmp/ene.rbs" && grep -q 'def holed: () -> Array\[Integer?\]$' "$tmp/ene.rbs" && grep -q 'def plain: (Array\[Integer\]) -> Integer$' "$tmp/ene.rbs" && grep -q '^  @names: Array\[String?\]$' "$tmp/ene.rbs" && grep -q 'attr_reader names: Array\[String?\]$' "$tmp/ene.rbs" && grep -q '^  attr_reader values: Array\[Integer?\]$' "$tmp/ene.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote an Array element that may be nil without ?, or one that cannot be nil with it)"; cat "$tmp/ene.rbs"; ok=0; };
  mkdir -p "$tmp/enesig" && cp "$tmp/ene.rbs" "$tmp/enesig/" && "$SPINEL" test/infer/emit_rbs_nullable_elements.rb --rbs "$tmp/enesig" -o "$tmp/ene" >/dev/null 2>&1 && "$tmp/ene" | cmp -s - test/infer/emit_rbs_nullable_elements.rb.expected || { echo "infer-test: FAIL (--rbs read back emit_rbs_nullable_elements's own --emit-rbs to another answer)"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_uncalled_methods.rb --emit-rbs -o "$tmp/eum.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_uncalled_methods)"; ok=0; };
  grep -q '^  def unused_reset: ' "$tmp/eum.rbs" && grep -q '^  def unused_scale: ' "$tmp/eum.rbs" && grep -q '^  def unused_helper: ' "$tmp/eum.rbs" && grep -q '^  def self.unused_build: ' "$tmp/eum.rbs" || { echo "infer-test: FAIL (--emit-rbs left out a method nothing calls)"; cat "$tmp/eum.rbs"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_uncalled_methods.rb --emit-types -o "$tmp/eum.json" >/dev/null 2>&1 && [ "$(grep -c '"kind":"DefNode"' "$tmp/eum.json")" = 6 ] || { echo "infer-test: FAIL (--emit-types left out the def of a method nothing calls)"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_range_float_end.rb --emit-rbs -o "$tmp/erf.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_range_float_end)"; ok=0; };
  grep -q 'def span: (Range\[Integer | Float\]) -> untyped$' "$tmp/erf.rbs" && grep -q 'def width: (Range\[Integer | Float\]) -> untyped' "$tmp/erf.rbs" && grep -q '^  @r: Range\[Integer | Float\]$' "$tmp/erf.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote a Range with a Float end as Range[Integer], or a value read from its end as Integer)"; cat "$tmp/erf.rbs"; ok=0; };
  mkdir -p "$tmp/erfsig" && cp "$tmp/erf.rbs" "$tmp/erfsig/" && "$SPINEL" test/infer/emit_rbs_range_float_end.rb --rbs "$tmp/erfsig" -o "$tmp/erf" >/dev/null 2>&1 && "$tmp/erf" | cmp -s - test/infer/emit_rbs_range_float_end.rb.expected || { echo "infer-test: FAIL (--rbs read back emit_rbs_range_float_end's own --emit-rbs to another answer)"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_range_constructor.rb --emit-rbs -o "$tmp/erc.rbs" >/dev/null 2>&1 &&
    grep -Fxq '  def endpoint: (Range[Integer | Float]) -> untyped' "$tmp/erc.rbs" &&
    grep -Fxq '  def extrema: (Range[Integer | Float]) -> untyped' "$tmp/erc.rbs" &&
    grep -Fxq '  def tail: (Range[Integer | Float]) -> Array[Integer]' "$tmp/erc.rbs" || { echo "infer-test: FAIL (--emit-rbs Range.new endpoint readers)"; ok=0; };
  if [ -x "${SPINEL_DIR%/}/spinel_rbs_extract" ]; then
    for t in emit_rbs_range_constructor emit_rbs_non_ascii_names emit_rbs_blockless_forward emit_rbs_param_kinds emit_rbs_program_helper_names emit_rbs_quoted_names emit_rbs_prepend_copy_name emit_rbs_object_once emit_rbs_object_library_reopen emit_rbs_generic_reopen emit_rbs_argf emit_rbs_nullable emit_rbs_uncalled_methods rbs_nested_vs_underscore; do
      rm -rf "$tmp/rtsig" && mkdir -p "$tmp/rtsig" && "$SPINEL" test/infer/$t.rb --emit-rbs -o "$tmp/rtsig/$t.rbs" >/dev/null 2>&1 &&
      "$SPINEL" test/infer/$t.rb --rbs "$tmp/rtsig" -o "$tmp/rt" >"$tmp/rt.err" 2>&1 && ! grep -Fq 'spinel_rbs_extract was not found' "$tmp/rt.err" && "$tmp/rt" > "$tmp/rt.out" 2>&1 && cmp -s "$tmp/rt.out" test/infer/$t.rb.expected || { echo "infer-test: FAIL (--rbs with $t's own --emit-rbs did not run as the program)"; ok=0; };
    done;
  elif [ -n "$RBS_EXTRACT_TARGET" ]; then echo "infer-test: FAIL (spinel_rbs_extract missing beside $SPINEL)"; ok=0;
  else echo "infer-test: --emit-rbs round-trip skipped (no rbs parser)"; fi;
  rm -rf "$tmp/eavsig" && mkdir -p "$tmp/eavsig" && "$SPINEL" test/infer/emit_rbs_alias_visibility_cvars.rb --emit-rbs -o "$tmp/eavsig/eav.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_alias_visibility_cvars)"; ok=0; };
  grep -q '^  alias label name$' "$tmp/eavsig/eav.rbs" && grep -q '^  alias title name$' "$tmp/eavsig/eav.rbs" && grep -q '^  alias self.build self.make$' "$tmp/eavsig/eav.rbs" && ! grep -q 'alias greet' "$tmp/eavsig/eav.rbs" && grep -q '^  private def secret: () -> Integer$' "$tmp/eavsig/eav.rbs" && grep -q '^  private def self.inner: () -> Float$' "$tmp/eavsig/eav.rbs" && grep -q '^  @@made: Integer$' "$tmp/eavsig/eav.rbs" && grep -q '^  @@ratio: Float$' "$tmp/eavsig/eav.rbs" || { echo "infer-test: FAIL (--emit-rbs left out an alias, a private or a class variable, or wrote an alias the class also defs)"; cat "$tmp/eavsig/eav.rbs"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_alias_visibility_cvars.rb --rbs "$tmp/eavsig" -o "$tmp/eav" >/dev/null 2>&1 && "$tmp/eav" > "$tmp/eav.out" 2>&1 && cmp -s "$tmp/eav.out" test/infer/emit_rbs_alias_visibility_cvars.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_alias_visibility_cvars's own --emit-rbs did not run as the program)"; ok=0; };
  rm -rf "$tmp/emisig" && mkdir -p "$tmp/emisig" && "$SPINEL" test/infer/emit_rbs_main_ivars.rb --emit-rbs -o "$tmp/emisig/emi.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_main_ivars)"; ok=0; };
  ! grep -q '[Tt]oplevel\|@' "$tmp/emisig/emi.rbs" && grep -q '^  def label: () -> String$' "$tmp/emisig/emi.rbs" || { echo "infer-test: FAIL (--emit-rbs declared main's ivars on a Toplevel class the program does not have)"; cat "$tmp/emisig/emi.rbs"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_main_ivars.rb --rbs "$tmp/emisig" -o "$tmp/emi" >/dev/null 2>&1 && "$tmp/emi" > "$tmp/emi.out" 2>&1 && cmp -s "$tmp/emi.out" test/infer/emit_rbs_main_ivars.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_main_ivars's own --emit-rbs did not run as the program)"; ok=0; };
  "$SPINEL" test/infer/emit_types_fields.rb --warn-widen --emit-rbs -o "$tmp/ww.rbs" 2>&1 >/dev/null | grep -q ': warning: parameter `o` of `dist2`' || { echo "infer-test: FAIL (--warn-widen warns under --emit-rbs too)"; ok=0; };
  rm -rf "$tmp/psosig" && mkdir -p "$tmp/psosig" && "$SPINEL" test/infer/emit_rbs_program_source_only.rb --emit-rbs -o "$tmp/psosig/pso.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_program_source_only)"; ok=0; };
  ! grep -Eq '^(module|class) (Process|Thread|Set::)' "$tmp/psosig/pso.rbs" && [ "$(awk '/^class Set/,/^end/' "$tmp/psosig/pso.rbs" | grep -c '^  def ')" = 1 ] && grep -q '^  @x: Integer$' "$tmp/psosig/pso.rbs" && grep -q '^  def twice:' "$tmp/psosig/pso.rbs" || { echo "infer-test: FAIL (--emit-rbs declared a class or method of Spinel's own Ruby as the program's, or left out the program's own)"; cat "$tmp/psosig/pso.rbs"; ok=0; };
  "$SPINEL" test/infer/emit_rbs_program_source_only.rb --rbs "$tmp/psosig" -o "$tmp/pso" >/dev/null 2>&1 && "$tmp/pso" 2>&1 | cmp -s - test/infer/emit_rbs_program_source_only.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_program_source_only's own --emit-rbs did not run as the program)"; ok=0; };
  grep -q '^spinel: test/infer/emit_types_fields.rb:13:28: note: passed `pts\[0\]` is untyped' "$tmp/ww.err" && grep -q '^spinel: test/infer/emit_types_fields.rb:12:7: note: from `\[Point.new(1, 2), Point.new(3, 4)\]` is Array\[untyped\] -- born here' "$tmp/ww.err" || { echo "infer-test: FAIL (--warn-widen: why: an inherited poly is followed to the expression it was born at)"; cat "$tmp/ww.err"; ok=0; };
  grep -q '^spinel: test/infer/emit_types_fields.rb:15:7: note: passed `"s"` is String, where the slot was Integer (two kinds meet: untyped)' "$tmp/ww.err" && grep -q '^spinel: test/infer/emit_types_fields.rb:14:7: note: and `1` is Integer' "$tmp/ww.err" || { echo "infer-test: FAIL (--warn-widen: why: two kinds meeting name both call sites)"; cat "$tmp/ww.err"; ok=0; };
  grep -q '"param":"a",.*"why":\[{"file":"test/infer/emit_types_fields.rb","line":15,"col":6,"end_line":15,"end_col":9,"role":"passed","rbs":"String","note":", where the slot was Integer (two kinds meet: untyped)"},{"file":"test/infer/emit_types_fields.rb","line":14,"col":6,"end_line":14,"end_col":7,"role":"and","rbs":"Integer"}\]' "$tmp/et.json" || { echo "infer-test: FAIL (--emit-types: the widening diagnostic carries its why)"; ok=0; };
}

part_2c() {
  if [ -x "${SPINEL_DIR%/}/spinel_rbs_extract" ]; then
    "$SPINEL" test/infer/emit_types_declared.rb --rbs test/infer/emit_types_declared_sig --emit-types -o "$tmp/etd.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-types on emit_types_declared)"; ok=0; }
    for p in value flag; do grep -q "\"param\":\"$p\".*\"note\":\"declared: the type in the signature is boxed\"" "$tmp/etd.json" || { echo "infer-test: FAIL (--emit-types: $p, boxed by its signature, is declared, not untraced)"; ok=0; }; done
  fi
  "$SPINEL" test/infer/emit_types_declared.rb --emit-types -o "$tmp/etd.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (emit_types_declared without signatures)"; ok=0; }
  grep -q '"name":"unused".*"compiled":false' "$tmp/etd.json" && ! grep -q '"name":"initialize".*"compiled":false' "$tmp/etd.json" || { echo "infer-test: FAIL (--emit-types: only the method no call reaches says it is not compiled)"; ok=0; }
  if grep -q '"method":"title".*"note":"declared:' "$tmp/etd.json"; then echo "infer-test: FAIL (boxed String return reported as declared untyped)"; ok=0; fi
  [ "$(grep -c '"kind":"BlockNode".*"inlined":' "$tmp/etd.json")" = 2 ] || { echo "infer-test: FAIL (expected only the compiled method and top-level blocks)"; ok=0; }
  "$SPINEL" test/infer/emit_rbs_main_singleton.rb --emit-rbs -o "$tmp/ems.rbs" >/dev/null 2>&1 || { echo "infer-test: FAIL (--emit-rbs on emit_rbs_main_singleton)"; ok=0; };
  [ "$(grep -c 'def k:' "$tmp/ems.rbs")" = 1 ] && grep -q '^  def k: () -> String$' "$tmp/ems.rbs" && ! grep -q 'helper' "$tmp/ems.rbs" || { echo "infer-test: FAIL (--emit-rbs wrote main's def self.k as an Object#k)"; cat "$tmp/ems.rbs"; ok=0; };
  mkdir -p "$tmp/emssig" && cp "$tmp/ems.rbs" "$tmp/emssig/" && "$SPINEL" test/infer/emit_rbs_main_singleton.rb --rbs "$tmp/emssig" -o "$tmp/ems" >/dev/null 2>&1 && "$tmp/ems" | cmp -s - test/infer/emit_rbs_main_singleton.rb.expected || { echo "infer-test: FAIL (--rbs with emit_rbs_main_singleton's own --emit-rbs did not run as the program)"; ok=0; };
  "$SPINEL" test/while_mul_keeps_local_kind.rb --warn-widen -c -o "$tmp/wml.c" 2> "$tmp/wml.err" >/dev/null || { echo "infer-test: FAIL (compile while_mul_keeps_local_kind)"; cat "$tmp/wml.err"; ok=0; };
  if grep -q ': warning: ' "$tmp/wml.err"; then echo "infer-test: FAIL (--warn-widen: a local a while multiplies keeps the kind its writes give it)"; cat "$tmp/wml.err"; ok=0; fi;
  "$SPINEL" test/array_self_copy_keeps_int.rb --warn-widen -c --no-line-map -o "$tmp/asc.c" 2> "$tmp/asc.err" >/dev/null || { echo "infer-test: FAIL (compile array_self_copy_keeps_int)"; cat "$tmp/asc.err"; ok=0; };
  if grep -q ': warning: ' "$tmp/asc.err" || ! grep -q 'sp_IntArray \* iv_entries;' "$tmp/asc.c"; then echo "infer-test: FAIL (--warn-widen: an Array ivar of Integers that an element copy of itself writes stays Array[Integer])"; cat "$tmp/asc.err"; ok=0; fi;
  "$SPINEL" test/io_write_nonblock_guard_narrow.rb --warn-widen -c --no-line-map -o "$tmp/iwn.c" 2> "$tmp/iwn.err" >/dev/null || { echo "infer-test: FAIL (compile io_write_nonblock_guard_narrow)"; cat "$tmp/iwn.err"; ok=0; };
  if grep -q ': warning: ' "$tmp/iwn.err" || ! grep -q 'sp_int sp_Writer_send_some(' "$tmp/iwn.c"; then echo "infer-test: FAIL (--warn-widen: IO#write_nonblock guarded against :wait_writable narrows to Integer)"; cat "$tmp/iwn.err"; ok=0; fi;
  "$SPINEL" test/io_write_nonblock_wrapper_narrow.rb --warn-widen -c --no-line-map -o "$tmp/iww.c" 2> "$tmp/iww.err" >/dev/null || { echo "infer-test: FAIL (compile io_write_nonblock_wrapper_narrow)"; cat "$tmp/iww.err"; ok=0; };
  if [ "$(grep -c ': warning: ' "$tmp/iww.err")" != 1 ] || ! grep -q 'warning: the return of `write_piece` widened' "$tmp/iww.err"; then echo "infer-test: FAIL (--warn-widen: a guarded read of a write_nonblock wrapper's result narrows to Integer, so the parameter it is passed to stays Integer)"; cat "$tmp/iww.err"; ok=0; fi;
  "$SPINEL" packages/openssl/test/openssl_write_nonblock_narrow.rb --warn-widen -c --no-line-map -o "$tmp/iws.c" 2> "$tmp/iws.err" >/dev/null || { echo "infer-test: FAIL (compile openssl_write_nonblock_narrow)"; cat "$tmp/iws.err"; ok=0; };
  if grep -q 'openssl_write_nonblock_narrow.rb.*: warning: ' "$tmp/iws.err"; then echo "infer-test: FAIL (--warn-widen: a guarded read of an SSLSocket#write_nonblock result narrows to Integer, so the parameter it is passed to stays Integer)"; cat "$tmp/iws.err"; ok=0; fi;
  "$SPINEL" test/io_write_nonblock_guard_one_marker.rb --warn-widen -c --no-line-map -o "$tmp/iwm.c" 2> "$tmp/iwm.err" >/dev/null || { echo "infer-test: FAIL (compile io_write_nonblock_guard_one_marker)"; cat "$tmp/iwm.err"; ok=0; };
  if grep -q ': warning: ' "$tmp/iwm.err" || ! grep -q 'sp_int sp_Sub_send_some(' "$tmp/iwm.c"; then echo "infer-test: FAIL (--warn-widen: a guard on :wait_writable alone narrows an IO#write_nonblock result)"; cat "$tmp/iwm.err"; ok=0; fi;
  for t in io_write_nonblock_guard_no_exit:send_some io_write_nonblock_guard_reassigned:send_some io_write_nonblock_guard_reopened_eq:send_some io_write_nonblock_guard_safe_nav:send_some io_write_nonblock_guard_safe_nav_nilable:go io_write_nonblock_guard_reopen_case_eq:t io_write_nonblock_guard_reopen_def_self_eq:t io_write_nonblock_guard_reopen_is_a:t io_write_nonblock_guard_reopen_integer_eq:t; do
    "$SPINEL" test/${t%%:*}.rb --warn-widen -c --no-line-map -o "$tmp/iwk.c" 2> "$tmp/iwk.err" >/dev/null || { echo "infer-test: FAIL (compile ${t%%:*})"; cat "$tmp/iwk.err"; ok=0; };
    grep -q "the return of \`${t##*:}\` widened to untyped" "$tmp/iwk.err" || { echo "infer-test: FAIL (an IO#write_nonblock result with no guard that leaves, a second write, a reopened ==, ===, or is_a?, or a nilable receiver stays boxed; ${t%%:*})"; cat "$tmp/iwk.err"; ok=0; };
  done;
  "$SPINEL" test/array_alias_shl_user_class.rb --warn-widen -c --no-line-map -o "$tmp/aasu.c" 2> "$tmp/aasu.err" >/dev/null || { echo "infer-test: FAIL (compile array_alias_shl_user_class)"; cat "$tmp/aasu.err"; ok=0; };
  if grep -q ': warning: ' "$tmp/aasu.err" || ! grep -q 'sp_IntArray \* iv_ids;' "$tmp/aasu.c"; then echo "infer-test: FAIL (--warn-widen: << through a local alias of an empty Array keeps Array[Integer] beside a user <<)"; cat "$tmp/aasu.err"; ok=0; fi;
  "$SPINEL" test/masgn_call_tuple_local_targets.rb --warn-widen -c --no-line-map -o "$tmp/mctl.c" 2> "$tmp/mctl.err" >/dev/null || { echo "infer-test: FAIL (compile masgn_call_tuple_local_targets)"; cat "$tmp/mctl.err"; ok=0; };
  if grep -q ': warning: ' "$tmp/mctl.err"; then echo "infer-test: FAIL (--warn-widen: a method's [a, b] of Integer Arrays that only a multiple assignment takes apart is widened)"; cat "$tmp/mctl.err"; ok=0; fi;
  "$SPINEL" test/array_or_write_paren_push.rb --warn-widen -c --no-line-map -o "$tmp/aowp.c" 2> "$tmp/aowp.err" >/dev/null || { echo "infer-test: FAIL (compile array_or_write_paren_push)"; cat "$tmp/aowp.err"; ok=0; };
  if grep -q ': warning: ' "$tmp/aowp.err" || ! grep -q 'sp_StrArray \* iv_chunks;' "$tmp/aowp.c"; then echo "infer-test: FAIL (--warn-widen: a push through (@x ||= []) fills @x as Array[String] beside a user <<)"; cat "$tmp/aowp.err"; ok=0; fi;
  "$SPINEL" test/return_tail_array_values.rb --warn-widen -c --no-line-map -o "$tmp/rtav.c" 2> "$tmp/rtav.err" >/dev/null || { echo "infer-test: FAIL (compile return_tail_array_values)"; cat "$tmp/rtav.err"; ok=0; };
  if grep -q ': warning: ' "$tmp/rtav.err"; then echo "infer-test: FAIL (--warn-widen: a method whose last statement is an explicit return of Array values widens)"; cat "$tmp/rtav.err"; ok=0; fi;
  "$SPINEL" test/return_tail_nested_array.rb --warn-widen -c --no-line-map -o "$tmp/rtn.c" 2> "$tmp/rtn.err" >/dev/null || { echo "infer-test: FAIL (compile return_tail_nested_array)"; cat "$tmp/rtn.err"; ok=0; };
  if grep -q ': warning: ' "$tmp/rtn.err"; then echo "infer-test: FAIL (--warn-widen: an explicit return that ends a method and answers nested Integer arrays widened)"; cat "$tmp/rtn.err"; ok=0; fi;
  compile_c test/array_self_copy_slice.rb asl.c
  if grep -q 'sp_IntArray \* iv_a;' "$tmp/asl.c" || ! grep -q 'sp_PolyArray \* iv_a;' "$tmp/asl.c"; then echo "infer-test: FAIL (an Array ivar that a splat or a non-Integer index copies from itself stays Array of untyped)"; ok=0; fi;
  compile_c test/array_self_copy_writers.rb asw.c
  if [ "$(grep -c 'sp_PolyArray \* iv_[a-e];' "$tmp/asw.c")" != 5 ] || ! grep -q 'sp_IntArray \* iv_f;' "$tmp/asw.c"; then echo "infer-test: FAIL (an Array ivar that unshift, prepend, insert or concat gives a String stays Array of untyped; Integers from the same writers keep Array[Integer])"; ok=0; fi;
  for t in array_self_copy_reopen_index array_self_copy_reopen_push array_self_copy_prepend_index; do
    "$SPINEL" test/$t.rb -c --no-line-map -o "$tmp/asr.c" >/dev/null 2>&1 && grep -q 'sp_PolyArray \* iv_a;' "$tmp/asr.c" || { echo "infer-test: FAIL ($t: an Array that the program reopens for [] or push stays Array of untyped)"; ok=0; };
  done;
  compile_c test/array_self_copy_returns_self.rb asy.c
  if [ "$(grep -c 'sp_PolyArray \* iv_[a-c];' "$tmp/asy.c")" != 3 ] || ! grep -q 'sp_IntArray \* iv_d;' "$tmp/asy.c"; then echo "infer-test: FAIL (an Array ivar whose to_a, itself, to_ary or tap answer is appended to stays Array of untyped; a dropped each, reverse! or clear keeps Array[Integer])"; ok=0; fi;
  rm -rf "$tmp/uhsig" && mkdir -p "$tmp/uhsig" && "$SPINEL" test/infer/rbs_untyped_hash_reads_back.rb --emit-rbs -o "$tmp/uhsig/uh.rbs" >/dev/null 2>&1 &&
    "$SPINEL" test/infer/rbs_untyped_hash_reads_back.rb --rbs "$tmp/uhsig" -o "$tmp/uh" >/dev/null 2>&1 && "$tmp/uh" > "$tmp/uh.out" 2>&1 && cmp -s "$tmp/uh.out" test/infer/rbs_untyped_hash_reads_back.rb.expected &&
    "$SPINEL" test/infer/rbs_untyped_hash_reads_back.rb --rbs "$tmp/uhsig" --emit-rbs -o "$tmp/uh2.rbs" >/dev/null 2>&1 && cmp -s "$tmp/uhsig/uh.rbs" "$tmp/uh2.rbs" || { echo "infer-test: FAIL (--rbs read rbs_untyped_hash_reads_back's own Hash[untyped, untyped] as no Hash: refused, or the next --emit-rbs wrote another signature)"; ok=0; };
  "$SPINEL" test/array_or_write_beside_user_shl.rb --warn-widen -c --no-line-map -o "$tmp/aowu.c" 2> "$tmp/aowu.err" >/dev/null || { echo "infer-test: FAIL (compile array_or_write_beside_user_shl)"; cat "$tmp/aowu.err"; ok=0; };
  if grep -q ': warning: ' "$tmp/aowu.err" || ! grep -q 'sp_StrArray \* iv_chunks;' "$tmp/aowu.c"; then echo "infer-test: FAIL (--warn-widen: @x ||= [] is the Array write that makes @x << v a push beside a user <<)"; cat "$tmp/aowu.err"; ok=0; fi;
  "$SPINEL" test/object_array_ivar_dup.rb --warn-widen -c --no-line-map -o "$tmp/oad.c" 2> "$tmp/oad.err" >/dev/null || { echo "infer-test: FAIL (compile object_array_ivar_dup)"; cat "$tmp/oad.err"; ok=0; };
  if grep -q ': warning: ' "$tmp/oad.err" || ! grep -q 'sp_PtrArray \* iv_jobs;' "$tmp/oad.c"; then echo "infer-test: FAIL (an Array[Transport] instance variable with dup among its uses is an array of pointers)"; cat "$tmp/oad.err"; ok=0; fi;
  "$SPINEL" test/object_array_ivar_dup_dest.rb --warn-widen -c --no-line-map -o "$tmp/oadd.c" 2> "$tmp/oadd.err" >/dev/null || { echo "infer-test: FAIL (compile object_array_ivar_dup_dest)"; cat "$tmp/oadd.err"; ok=0; };
  if grep -q ': warning: ' "$tmp/oadd.err" || ! grep -q 'sp_PtrArray \* iv_snap;' "$tmp/oadd.c" || ! grep -q 'sp_PtrArray \* iv_last;' "$tmp/oadd.c"; then echo "infer-test: FAIL (an Array[Transport] instance variable that holds a dup of another is an array of pointers)"; cat "$tmp/oadd.err"; ok=0; fi;
  "$SPINEL" test/object_array_param_empty_literal.rb -c --no-line-map -o "$tmp/oape.c" >/dev/null 2> "$tmp/oape.err" || { echo "infer-test: FAIL (compile object_array_param_empty_literal)"; cat "$tmp/oape.err"; ok=0; };
  if grep -q 'did not converge' "$tmp/oape.err" || ! grep -q 'sp_PtrArray \* iv_nets;' "$tmp/oape.c"; then echo "infer-test: FAIL (an empty [] argument beside a changed dup leaves the parameter an array of pointers, and the inference settles)"; cat "$tmp/oape.err"; ok=0; fi;
  for t in warn_widen_inject_answered_natively warn_widen_minmax_answered_natively warn_widen_clamp_unemitted_copy warn_widen_initialize_nil_last warn_widen_mutex_synchronize_value warn_widen_include_in_reopening warn_widen_inline_rbs_thread_primitives warn_widen_module_ivar_array warn_widen_empty_module_method warn_widen_socket_module_listen; do
    "$SPINEL" test/$t.rb --warn-widen -c -o "$tmp/wwn.c" 2> "$tmp/wwn.err" >/dev/null || { echo "infer-test: FAIL (compile $t)"; cat "$tmp/wwn.err"; ok=0; };
    if grep -q ': warning: ' "$tmp/wwn.err"; then echo "infer-test: FAIL (--warn-widen named a slot the C does not hold: a builtin's body no function or splice has, a void initialize's return, a hidden method the program did not write, or a module method copied into its users; $t)"; cat "$tmp/wwn.err"; ok=0; fi;
    "$SPINEL" test/$t.rb --emit-types -o "$tmp/wwn.json" >/dev/null 2>&1 && ! grep -q 'widened to untyped' "$tmp/wwn.json" || { echo "infer-test: FAIL (--emit-types named a slot the C does not hold; $t)"; ok=0; };
  done;
  if [ "$OPENSSL_AVAILABLE" = yes ]; then
    "$SPINEL" packages/openssl/test/warn_widen_socket_openssl_listen.rb --warn-widen -c -o "$tmp/wwn.c" 2> "$tmp/wwn.err" >/dev/null || { echo "infer-test: FAIL (compile warn_widen_socket_openssl_listen)"; cat "$tmp/wwn.err"; ok=0; };
    if grep -q ': warning: ' "$tmp/wwn.err"; then echo "infer-test: FAIL (--warn-widen named a slot the C does not hold; warn_widen_socket_openssl_listen)"; cat "$tmp/wwn.err"; ok=0; fi;
    "$SPINEL" packages/openssl/test/warn_widen_socket_openssl_listen.rb --emit-types -o "$tmp/wwn.json" >/dev/null 2>&1 && ! grep -q 'widened to untyped' "$tmp/wwn.json" || { echo "infer-test: FAIL (--emit-types named a slot the C does not hold; warn_widen_socket_openssl_listen)"; ok=0; };
  fi;
  "$SPINEL" test/warn_widen_module_method_once.rb --warn-widen -c -o "$tmp/wmo.c" 2> "$tmp/wmo.err" >/dev/null || { echo "infer-test: FAIL (compile warn_widen_module_method_once)"; cat "$tmp/wmo.err"; ok=0; };
  test "$(grep -c ': warning: ' "$tmp/wmo.err")" = 2 || { echo "infer-test: FAIL (--warn-widen warned about a module method once for each including class: one warning per slot, at the def)"; cat "$tmp/wmo.err"; ok=0; };
  "$SPINEL" test/warn_widen_module_method_once.rb --emit-types -o "$tmp/wmo.json" >/dev/null 2>&1 && test "$(grep -o '"severity":"warning"' "$tmp/wmo.json" | wc -l | tr -d ' ')" = 2 || { echo "infer-test: FAIL (--emit-types listed a module method's slot once for each including class)"; ok=0; };
  "$SPINEL" test/warn_widen_unreached_method_local.rb --warn-widen -c -o "$tmp/wur.c" 2> "$tmp/wur.err" >/dev/null || { echo "infer-test: FAIL (compile warn_widen_unreached_method_local)"; cat "$tmp/wur.err"; ok=0; };
  if grep -q ': warning: ' "$tmp/wur.err" || ! grep -q 'sp_int sp_sq(sp_int lv_x)' "$tmp/wur.c"; then echo "infer-test: FAIL (a call in a method no call reaches does not widen the method it names, and --warn-widen names no slot of a method the C does not hold)"; cat "$tmp/wur.err"; ok=0; fi;
  compile_c test/abstract_raise_override_ret.rb aro.c
  grep -qE '^static inline SP_ALWAYS_INLINE sp_float sp_Shape_area\(sp_Shape \*self\) \{$' "$tmp/aro.c" && grep -qE '^static inline SP_ALWAYS_INLINE sp_float sp_area_of\(' "$tmp/aro.c" || { echo "infer-test: FAIL (an abstract method whose body only raises made its override family's Float return nilable)"; ok=0; };
  compile_c test/poly_table_boxed_row_index.rb ptb.c
  grep -A2 -E '^static .* sp_(Mem|Picked|Kept)_fetch\(sp_(Mem|Picked|Kept) \*self, sp_int lv_a\) \{$' "$tmp/ptb.c" | grep -c 'sp_poly_index_o\?int(' | grep -qx 3 || { echo "infer-test: FAIL (a table of Methods and Integer Arrays, an entry picked by a conditional among them too, is read as an Integer, through a local or a chained write too)"; ok=0; };
  compile_c test/ivar_table_module_singleton_store.rb ims.c
  grep -A1 -E '^static .* sp_Tab_g\(sp_Tab \*self, sp_int lv_j\) \{$' "$tmp/ims.c" | grep -q 'sp_poly_index_oint(' || { echo "infer-test: FAIL (a module singleton method's store into the module's own ivar counted as a store into a class's dispatch table of the same name, which then read boxed)"; ok=0; };
  compile_c test/recursive_return_renarrow.rb rrn.c
  grep -qE '^static inline sp_FloatArray \* sp_Grower_s_leaf_stats\(sp_Node \* lv_node\) \{$' "$tmp/rrn.c" && grep -qE '^static inline sp_FloatArray \* sp_Grower_s_leaf_pair\(' "$tmp/rrn.c" && grep -qE '^static .*sp_float sp_Forest_draw_leaf_variance\(' "$tmp/rrn.c" || { echo "infer-test: FAIL (a self-recursive method kept the boxed return its parameter's first, general binding gave it)"; ok=0; };
}

part_3a() {
  for t in file_open_block_typed_each_user_each file_open_block_typed_each_io_buffer file_open_block_typed_each_mapped_io_buffer file_open_block_typed_each_copied_io_buffer file_open_block_typed_each_selected_io_buffer file_open_block_typed_each_filled_io_buffer file_open_block_typed_each_abstract_raise file_open_block_typed_each_native_raise file_open_block_typed_each_index_walk; do
  compile_c test/$t.rb $t.c
  awk '/^static[^;]* sp_write_values\(.*\{$/,/^\}/' "$tmp/$t.c" | grep -q 'lv_values' || { echo "infer-test: FAIL ($t: write_values not found in the C)"; ok=0; };
  ! awk '/^static[^;]* sp_write_values\(.*\{$/,/^\}/' "$tmp/$t.c" | grep -q 'sp_proc_call(' || { echo "infer-test: FAIL ($t: a typed Array's each in File.open's block lifted the block to a Proc because some class has a yielding each)"; ok=0; };
  done;
  if [ -f "$RBS_INC/rbs/parser.h" ]; then
  "$SPINEL" test/inline_rbs_nested_table_signature.rb -c --no-line-map -o "$tmp/nts.c" 2> "$tmp/nts.err" >/dev/null || { echo "infer-test: FAIL (compile inline_rbs_nested_table_signature)"; cat "$tmp/nts.err"; ok=0; };
  ! grep -q 'not applied' "$tmp/nts.err" && grep -q '^static inline sp_float sp_total(' "$tmp/nts.c" || { echo "infer-test: FAIL (an inline signature naming Array[Array[Float]] was dropped, its other types with it)"; cat "$tmp/nts.err"; ok=0; };
  else echo "infer-test: inline_rbs_nested_table_signature skipped (no rbs parser)"; fi;
  if [ -f "$RBS_INC/rbs/parser.h" ]; then
  "$SPINEL" test/inline_rbs_table_row_moved.rb -c --no-line-map -o "$tmp/trm.c" 2> "$tmp/trm.err" >/dev/null || { echo "infer-test: FAIL (compile inline_rbs_table_row_moved)"; cat "$tmp/trm.err"; ok=0; };
  ! grep -q 'not applied' "$tmp/trm.err" && grep -q 'sp_PtrArray \* iv_cols;' "$tmp/trm.c" && grep -q 'sp_PtrArray \* iv_rows;' "$tmp/trm.c" || { echo "infer-test: FAIL (a row moved within its declared table, or an insert or unshift into it, boxed the table)"; cat "$tmp/trm.err"; ok=0; };
  else echo "infer-test: inline_rbs_table_row_moved skipped (no rbs parser)"; fi;
  if [ -f "$RBS_INC/rbs/parser.h" ]; then
  "$SPINEL" test/inline_rbs_class_union_join.rb -c --no-line-map -o "$tmp/cuj.c" 2> "$tmp/cuj.err" >/dev/null || { echo "infer-test: FAIL (compile inline_rbs_class_union_join)"; cat "$tmp/cuj.err"; ok=0; };
  for cls in Holder Keeper Aliased; do
    struct_body "$cls" cuj.c | grep -Fq 'sp_Base * iv_model;' || { echo "infer-test: FAIL (a field declared as a union of classes under one base stayed boxed in $cls)"; ok=0; };
  done;
  grep -Fq 'sp_int sp_score(sp_Base * lv_m)' "$tmp/cuj.c" && grep -Fq 'sp_Base * sp_pick(sp_int lv_i)' "$tmp/cuj.c" || { echo "infer-test: FAIL (a parameter or a return declared as a union of classes under one base stayed boxed)"; ok=0; };
  for cls in Pair Mixed; do
    struct_body "$cls" cuj.c | grep -Fq 'sp_RbVal iv_x;' || { echo "infer-test: FAIL (a field declared as a union of unrelated classes or with a builtin was not boxed in $cls)"; ok=0; };
  done;
  ! grep -q 'not applied' "$tmp/cuj.err" || { echo "infer-test: FAIL (a union of classes was reported as not applied)"; cat "$tmp/cuj.err"; ok=0; };
  else echo "infer-test: inline_rbs_class_union_join skipped (no rbs parser)"; fi;
  "$SPINEL" test/nested_table_insert_unshift.rb -c --no-line-map -o "$tmp/tiu.c" >/dev/null 2>"$tmp/tiu.err" || { echo "infer-test: FAIL (compile nested_table_insert_unshift)"; ok=0; };
  ! grep -q 'did not converge' "$tmp/tiu.err" || { echo "infer-test: FAIL (a block parameter the first round narrowed as a plain local kept its pin, and the walk's boxed element unpinned it every round: the fixpoint ran to its cap)"; ok=0; };
  [ "$(grep -c 'sp_PtrArray_insert_n(' "$tmp/tiu.c")" -ge 6 ] && ! grep -q 'sp_PolyArray_insert' "$tmp/tiu.c" || { echo "infer-test: FAIL (insert or unshift boxed a table of rows or an object array)"; ok=0; };
  "$SPINEL" test/warn_widen_include_in_reopening.rb --emit-types -o "$tmp/wwi.json" >/dev/null 2>&1 &&
    [ "$(grep -c '"kind":"RequiredParameterNode","name":"byte"' "$tmp/wwi.json")" = 1 ] && grep -q '"kind":"RequiredParameterNode","name":"byte","type":"int"' "$tmp/wwi.json" || { echo "infer-test: FAIL (--emit-types gave a record of the hidden method behind an include's copy at the module method's parameter)"; ok=0; };
  "$SPINEL" test/warn_widen_find_ifnone_spliced.rb --warn-widen -c -o "$tmp/wwf.c" 2> "$tmp/wwf.err" >/dev/null || { echo "infer-test: FAIL (compile warn_widen_find_ifnone_spliced)"; cat "$tmp/wwf.err"; ok=0; };
  grep -q 'warning: parameter `ifnone` of `__enum_find__0` widened' "$tmp/wwf.err" || { echo "infer-test: FAIL (--warn-widen: a builtin a call site splices is still named once emission has run)"; cat "$tmp/wwf.err"; ok=0; };
  "$SPINEL" test/warn_widen_version_entry.rb --warn-widen -c -o "$tmp/wwv.c" 2> "$tmp/wwv.err" >/dev/null || { echo "infer-test: FAIL (compile warn_widen_version_entry)"; cat "$tmp/wwv.err"; ok=0; };
  grep -q 'warning: parameter `buffer` of `length` widened' "$tmp/wwv.err" && ! grep -q '__cond\|a splat parameter' "$tmp/wwv.err" || { echo "infer-test: FAIL (--warn-widen: a version entry's own parameters are not the program's)"; cat "$tmp/wwv.err"; ok=0; };
  "$SPINEL" test/warn_widen_version_entry.rb --emit-types -o "$tmp/wwv.json" >/dev/null 2>&1 && [ "$(grep -c '"method":"length","slot":"param","param":"buffer"' "$tmp/wwv.json")" = 1 ] && ! grep -q '__cond' "$tmp/wwv.json" || { echo "infer-test: FAIL (--emit-types named a version entry's parameter)"; ok=0; };
  "$SPINEL" test/warn_widen_reopened_method_entry.rb --warn-widen -c -o "$tmp/wwo.c" 2> "$tmp/wwo.err" >/dev/null || { echo "infer-test: FAIL (compile warn_widen_reopened_method_entry)"; cat "$tmp/wwo.err"; ok=0; };
  grep -q 'entry.rb:8:10: warning: parameter `a` of `go` widened' "$tmp/wwo.err" && grep -q 'entry.rb:14:12: warning: parameter `a` of `go` widened' "$tmp/wwo.err" && grep -q 'note: by construction: a method with more than one definition' "$tmp/wwo.err" && ! grep -q '__cond\|a splat parameter' "$tmp/wwo.err" || { echo "infer-test: FAIL (--warn-widen: a reopened method's versions are named as the program names them, and its entry is the reason)"; cat "$tmp/wwo.err"; ok=0; };
  "$SPINEL" test/warn_widen_reopened_method_entry.rb --emit-types -o "$tmp/wwo.json" >/dev/null 2>&1 && [ "$(grep -c '"method":"go","slot":"param","param":"a"' "$tmp/wwo.json")" = 2 ] && [ "$(grep -c '"kind":"DefNode","name":"go"' "$tmp/wwo.json")" = 2 ] && ! grep -q '__cond' "$tmp/wwo.json" || { echo "infer-test: FAIL (--emit-types named a conditional def's temp)"; ok=0; };
  "$SPINEL" test/emit_types_cond_named_source.rb --emit-types -o "$tmp/etc.json" >/dev/null 2>&1 && [ "$(grep -c '"kind":"GlobalVariableWriteNode","name":"[$]__cond_def1"' "$tmp/etc.json")" = 1 ] && [ "$(grep -c '"kind":"GlobalVariableReadNode","name":"[$]__cond_def1"' "$tmp/etc.json")" = 1 ] && [ "$(grep -c '"name":"__condition"' "$tmp/etc.json")" = 2 ] && [ "$(grep -c '"name":"[$]__cond_default"' "$tmp/etc.json")" = 2 ] || { echo "infer-test: FAIL (--emit-types: a source name that begins with __cond has its records)"; ok=0; };
  "$SPINEL" test/infer/why_widen_chain.rb --warn-widen -c -o "$tmp/wwc.c" 2> "$tmp/wwc.err" >/dev/null || { echo "infer-test: FAIL (compile why_widen_chain)"; cat "$tmp/wwc.err"; return 1; };
  grep -q '^spinel: test/infer/why_widen_chain.rb:10:16: note: returned `v.to_s` is untyped (a candidate of the send, `Bad#to_s`, returns untyped)' "$tmp/wwc.err" && grep -q '^spinel: test/infer/why_widen_chain.rb:7:14: note: returned `@v` is untyped' "$tmp/wwc.err" || { echo "infer-test: FAIL (--warn-widen: why: a send on a poly receiver follows the candidate whose return degraded, not the receiver)"; cat "$tmp/wwc.err"; ok=0; };
  grep -q '^spinel: test/infer/why_widen_chain.rb:15:13: note: written `\[\]` is untyped (no type of its own) (no type of its own: an empty literal); the Foo pushed into it makes an Array of objects, which has no typed form: Array\[untyped\] by representation' "$tmp/wwc.err" || { echo "infer-test: FAIL (--warn-widen: why: an empty literal filled with objects is untyped by representation, not by the round)"; cat "$tmp/wwc.err"; ok=0; };
  grep -q '^spinel: test/infer/why_widen_chain.rb:26:3: note: returned `return nil if n > 5…` is Symbol, where a `return` gives nil (two kinds meet: untyped)' "$tmp/wwc.err" && grep -q '^spinel: test/infer/why_widen_chain.rb:26:10: note: and `nil` is nil' "$tmp/wwc.err" || { echo "infer-test: FAIL (--warn-widen: why: a return that met two kinds names the return of the other kind)"; cat "$tmp/wwc.err"; ok=0; };
  "$SPINEL" test/infer/why_widen_chain.rb -c --no-line-map -o "$tmp/wwc2.c" 2> "$tmp/wwc2.err" >/dev/null || { echo "infer-test: FAIL (plain compile why_widen_chain)"; cat "$tmp/wwc2.err"; ok=0; };
  "$SPINEL" test/infer/why_widen_arm.rb --warn-widen --emit-types -o "$tmp/wwa.json" 2> "$tmp/wwa.err" >/dev/null &&
    grep -Fq 'note: passed `item` is untyped (a parameter of the block on:)' "$tmp/wwa.err" &&
    grep -q '"param":"value",.*"role":"passed".*"role":"from".*"role":"passed","rbs":"Hash' "$tmp/wwa.json" || { echo "infer-test: FAIL (a temporary arm lost the block parameter widening trace)"; ok=0; };
  "$SPINEL" test/infer/why_widen_rules.rb --warn-widen --emit-types -o "$tmp/wwr.json" 2> "$tmp/wwr.err" >/dev/null || { echo "infer-test: FAIL (compile why_widen_rules)"; cat "$tmp/wwr.err"; return 1; };
  grep -q '^spinel: test/infer/why_widen_rules.rb:5:16: note: by `nil` is nil -- a `= nil` default and no call site typing it' "$tmp/wwr.err" && grep -q '^spinel: test/infer/why_widen_rules.rb:6:13: note: by `{}` is untyped (no type of its own) -- an empty literal default' "$tmp/wwr.err" || { echo "infer-test: FAIL (--warn-widen: a rule that widened a parameter says so in its words, at its subject)"; cat "$tmp/wwr.err"; ok=0; };
  grep -q '^spinel: note: by construction: a splat parameter' "$tmp/wwr.err" && grep -q '^spinel: note: never bound: no call site gives it a type' "$tmp/wwr.err" || { echo "infer-test: FAIL (--warn-widen: a splat and a never-bound parameter say so)"; cat "$tmp/wwr.err"; ok=0; };
  grep -q '^spinel: test/infer/why_widen_rules.rb:5:36: note: from `b` is untyped' "$tmp/wwr.err" && test "$(grep -c 'a `= nil` default and no call site' "$tmp/wwr.err")" = 2 || { echo "infer-test: FAIL (--warn-widen: a chain reaching a rule-widened parameter ends in its words)"; cat "$tmp/wwr.err"; ok=0; };
  grep -q '"param":"xs",.*"why":\[{"role":"rule","note":"by construction: a splat parameter holds the extra arguments of every call, untyped"}\]' "$tmp/wwr.json" && grep -q '"param":"b",.*"why":\[{"file":"test/infer/why_widen_rules.rb","line":5,"col":15,"end_line":5,"end_col":18,"role":"by","rbs":"nil","note":" -- a `= nil` default' "$tmp/wwr.json" || { echo "infer-test: FAIL (--emit-types: a rule is a why hop, with its subject when it has one)"; ok=0; };
  grep -q ': note: ' "$tmp/wwc2.err" && { echo "infer-test: FAIL (a plain compile derives no origin)"; ok=0; };
  compile_c test/infer/class_of_known_receiver_reach.rb ckr.c || return 1
  grep -Eq 'sp_Digest_initialize\(sp_Digest \*self, sp_String \* lv_raw_hash\)' "$tmp/ckr.c" || { echo "infer-test: FAIL (a handed-on .class of a known receiver let a class-value new reach every class)"; grep -E 'sp_Digest_initialize\(' "$tmp/ckr.c" | head -1; ok=0; };
  compile_c test/infer/const_get_literal_reach.rb cgl.c || return 1
  grep -Eq 'sp_Digest_initialize\(sp_Digest \*self, sp_String \* lv_raw_hash\)' "$tmp/cgl.c" || { echo "infer-test: FAIL (a literal const_get let a class-value new reach every class's initialize)"; grep -E 'sp_Digest_initialize\(' "$tmp/cgl.c" | head -1; ok=0; };
  compile_c test/class_method_self_is_no_escape.rb cms.c || return 1
  grep -Eq 'sp_Digest_initialize\(sp_Digest \*self, sp_String \* lv_raw_hash\)' "$tmp/cms.c" || { echo "infer-test: FAIL (the self of def self.m let a class-value new reach every class with a class method)"; grep -E 'sp_Digest_initialize\(' "$tmp/cms.c" | head -1; ok=0; };
  compile_c test/infer/unsettled_index_write.rb u.c || return 1
  grep -Eq 'static (inline )?((__attribute__\(\(always_inline\)\)|SP_ALWAYS_INLINE) )?sp_int sp_M_s_mul\(sp_o?int [A-Za-z_]+, sp_o?int [A-Za-z_]+\)' "$tmp/u.c" || { echo "infer-test: FAIL (an int-keyed []= on an unsettled slot poisoned the call graph)"; grep -E 'sp_M_s_mul\(' "$tmp/u.c" | head -1; ok=0; };
  grep -Eq 'sp_IntArray \* *lv_xs' "$tmp/u.c" || { echo "infer-test: FAIL (the mapped array did not settle to an int array)"; ok=0; };
  compile_c test/infer/int_keyed_hash.rb k.c || return 1
  grep -Eq 'sp_IntIntHash \* *lv_h' "$tmp/k.c" || { echo "infer-test: FAIL (a slot with no array evidence lost its int-keyed hash)"; ok=0; };
  compile_c test/infer/int_table_ivar_param.rb t.c || return 1
  grep -Eq 'static (inline )?((__attribute__\(\(always_inline\)\)|SP_ALWAYS_INLINE) )?sp_int sp_F_s_add\(sp_o?int [A-Za-z_]+, sp_o?int [A-Za-z_]+\)' "$tmp/t.c" || { echo "infer-test: FAIL (an int table on an ivar poisoned the helper it feeds)"; grep -E 'sp_F_s_add\(' "$tmp/t.c" | head -1; ok=0; };
  grep -Eq 'sp_PtrArray \* *iv_t;' "$tmp/t.c" || { echo "infer-test: FAIL (the ivar table lost its typed representation)"; ok=0; };
  grep -Eq 'sp_IntArray \* *lv_row' "$tmp/t.c" || { echo "infer-test: FAIL (a row read out of the table stayed boxed)"; ok=0; };
  compile_c test/infer/ivar_table_nil_only_store.rb tn.c || return 1
  for v in loc par ret; do grep -Eq "sp_PtrArray \* *iv_$v;" "$tmp/tn.c" || { echo "infer-test: FAIL (an ivar table that stores a nil-only value lost its typed representation: @$v)"; ok=0; }; done;
  compile_c test/infer/class_method_table_arg.rb m.c || return 1
  grep -Eq 'sp_PtrArray \* *lv_rows' "$tmp/m.c" || { echo "infer-test: FAIL (a table passed to a class method lost its typed representation)"; grep -E 'sp_M_s_consume\(' "$tmp/m.c" | head -1; ok=0; };
  grep -Eq 'static (inline )?((__attribute__\(\(always_inline\)\)|SP_ALWAYS_INLINE) )?sp_int sp_F_s_mul\(sp_o?int [A-Za-z_]+, sp_o?int [A-Za-z_]+\)' "$tmp/m.c" || { echo "infer-test: FAIL (a helper reading an element of the table bound a boxed parameter)"; grep -E 'sp_F_s_mul\(' "$tmp/m.c" | head -1; ok=0; };
  compile_c test/infer/class_beside_unreached_package.rb cup.c || return 1
  grep -A4 'struct sp_Base_s {' "$tmp/cup.c" | grep -Eq '^ +sp_int iv_n;' || { echo "infer-test: FAIL (a package method nothing reaches boxed what the program's own initialize takes)"; grep -A4 'struct sp_Base_s {' "$tmp/cup.c"; ok=0; };
  compile_c test/infer/boxed_eq_beside_unreached_package.rb beq.c || return 1
  grep -Eq 'sp_bool sp_Box_same_p\(' "$tmp/beq.c" || { echo "infer-test: FAIL (the == of a package class nothing builds boxed a program's own comparison)"; grep -E 'sp_Box_same_p\(' "$tmp/beq.c" | head -1; ok=0; };
  compile_c test/infer/header_hash_beside_unsent_request.rb hdr.c || return 1
  grep -A3 '^struct sp_Headers_s {' "$tmp/hdr.c" | grep -Eq 'sp_StrPolyHash \* *iv_header;' || { echo "infer-test: FAIL (a request never sent boxed the headers of a program's own class)"; grep -A3 '^struct sp_Headers_s {' "$tmp/hdr.c"; ok=0; };
  compile_c test/infer/const_float_table_arg.rb cft.c || return 1
  grep -Eq 'sp_Curve_s_land\(sp_PtrArray \* *lv_table,' "$tmp/cft.c" || { echo "infer-test: FAIL (a constant table of Float rows passed to a class method stayed a boxed poly array)"; grep -E 'sp_Curve_s_land\(' "$tmp/cft.c" | head -1; ok=0; };
  grep -Eq 'sp_o?float sp_Curve_s_spline\(sp_FloatArray \* *lv_xs, sp_FloatArray \* *lv_ys, sp_float lv_v\)' "$tmp/cft.c" || { echo "infer-test: FAIL (a row of a constant Float table bound a boxed parameter or return)"; grep -E 'sp_Curve_s_spline\(' "$tmp/cft.c" | head -1; ok=0; };
  compile_c test/const_int_table_rows.rb cit.c || return 1
  grep -Eq 'sp_Grid_s_cell\(sp_PtrArray \* *lv_table,' "$tmp/cit.c" || { echo "infer-test: FAIL (a constant table of Integer rows passed to a class method stayed a boxed poly array)"; grep -E 'sp_Grid_s_cell\(' "$tmp/cit.c" | head -1; ok=0; };
  compile_c test/infer/return_table_across_methods.rb r.c || return 1
  grep -Eq 'static (inline )?((__attribute__\(\(always_inline\)\)|SP_ALWAYS_INLINE) )?sp_PtrArray \* *sp_T_s_build\(' "$tmp/r.c" || { echo "infer-test: FAIL (a method returning a table of int arrays stayed a boxed poly array)"; grep -E 'sp_T_s_build\(' "$tmp/r.c" | head -1; ok=0; };
  grep -Eq 'sp_PtrArray \* *lv_rows' "$tmp/r.c" || { echo "infer-test: FAIL (the caller's table did not follow the callee's return type)"; ok=0; };
  grep -Eq 'static (inline )?((__attribute__\(\(always_inline\)\)|SP_ALWAYS_INLINE) )?sp_int sp_F_s_mul\(sp_o?int [A-Za-z_]+, sp_o?int [A-Za-z_]+\)' "$tmp/r.c" || { echo "infer-test: FAIL (the narrowing was not visible while the helper's parameters bound)"; grep -E 'sp_F_s_mul\(' "$tmp/r.c" | head -1; ok=0; };
  compile_c test/infer/ctor_table_arg.rb ca.c || return 1
  grep -Eq 'sp_PtrArray \* *lv_rows' "$tmp/ca.c" || { echo "infer-test: FAIL (a table handed to a constructor lost its typed representation)"; grep -oE 'sp_[A-Za-z]+Array \* *lv_rows' "$tmp/ca.c" | head -1; ok=0; };
  grep -Eq 'sp_PtrArray \* *iv_t;' "$tmp/ca.c" || { echo "infer-test: FAIL (the ivar the constructor stored the table in stayed boxed)"; ok=0; };
  grep -Eq 'sp_IntArray \* *lv_row' "$tmp/ca.c" || { echo "infer-test: FAIL (a row read out of the constructor-assigned table stayed boxed)"; ok=0; };
  grep -Eq 'static (inline )?((__attribute__\(\(always_inline\)\)|SP_ALWAYS_INLINE) )?sp_int sp_F_s_mul\(sp_o?int [A-Za-z_]+, sp_o?int [A-Za-z_]+\)' "$tmp/ca.c" || { echo "infer-test: FAIL (a helper reading an element of the constructor-assigned table bound a boxed parameter)"; grep -E 'sp_F_s_mul\(' "$tmp/ca.c" | head -1; ok=0; };
  grep -Eq 'sp_PtrArray \* *lv_bare' "$tmp/ca.c" || { echo "infer-test: FAIL (a table handed to a RECEIVERLESS new(...) lost its typed representation)"; grep -oE 'sp_[A-Za-z]+Array \* *lv_bare' "$tmp/ca.c" | head -1; ok=0; };
  grep -Eq 'sp_PtrArray \* *iv_u;' "$tmp/ca.c" || { echo "infer-test: FAIL (the ivar a receiverless new(...) stored the table in stayed boxed)"; ok=0; };
  grep -Eq 'sp_IntArray \* *lv_urow' "$tmp/ca.c" || { echo "infer-test: FAIL (a row read out of the receiverless-constructed table stayed boxed)"; ok=0; };
  compile_c test/nested_empty_rows_push_evidence.rb nerp.c
  grep -q 'sp_PtrArray \* iv_adj;' "$tmp/nerp.c" && grep -q 'sp_PtrArray \* lv_t = NULL;' "$tmp/nerp.c" && grep -q 'sp_PtrArray \* lv_f = NULL;' "$tmp/nerp.c" || { echo "infer-test: FAIL (a table of empty rows pushed only Integers or only Floats stayed boxed)"; ok=0; };
  for v in lv_a lv_b lv_c lv_d lv_e lv_h lv_k lv_l lv_m lv_n; do grep -q "sp_PolyArray \* $v = NULL;" "$tmp/nerp.c" || { echo "infer-test: FAIL (a table of empty rows whose row escapes or takes another kind narrowed: $v)"; ok=0; }; done;
  grep -q 'sp_PolyArray \* iv_rows;' "$tmp/nerp.c" && grep -q 'sp_PolyArray \* iv_cells;' "$tmp/nerp.c" || { echo "infer-test: FAIL (a table whose row a method's read value hands on narrowed)"; ok=0; };
  [ "$(grep -A2 'sp_IntArray \*_t[0-9]* = sp_IntArray_new();' "$tmp/nerp.c" | grep -c 'sp_PtrArray_push')" -ge 2 ] && [ "$(grep -A2 'sp_FloatArray \*_t[0-9]* = sp_FloatArray_new();' "$tmp/nerp.c" | grep -c 'sp_PtrArray_push')" -ge 1 ] || { echo "infer-test: FAIL (a narrowed table of empty rows built its rows boxed)"; ok=0; };
  compile_c test/super_value_read_narrows.rb svr.c || return 1
  assert_struct Net svr.c 'sp_PtrArray * iv_b;' "a super in another class's initialize kept the Array a walk ending initialize answers boxed"
  assert_struct Shelf svr.c 'sp_PolyArray * iv_items;' "the Array a super whose value is used answers narrowed"
  compile_c test/infer/map_table_rows.rb mtr.c || return 1
  grep -Eq 'sp_PtrArray \* *lv_picked' "$tmp/mtr.c" || { echo "infer-test: FAIL (a table of rows built by map lost its typed representation)"; grep -oE 'sp_[A-Za-z]+Array \* *lv_picked' "$tmp/mtr.c" | head -1; ok=0; };
  grep -Eq 'sp_PtrArray \* *iv_rows;' "$tmp/mtr.c" || { echo "infer-test: FAIL (the ivar holding a mapped table stayed boxed)"; ok=0; };
  grep -Eq 'sp_IntArray \* *lv_row ' "$tmp/mtr.c" || { echo "infer-test: FAIL (a row read out of a mapped table stayed boxed)"; ok=0; };
  grep -Eq 'sp_PolyArray \* *lv_rows' "$tmp/mtr.c" || { echo "infer-test: FAIL (a table mapped from a HASH must stay boxed -- its emitter cannot build a pointer array, and narrowing it stops the program running)"; grep -oE 'sp_[A-Za-z]+Array \* *lv_rows' "$tmp/mtr.c" | head -1; ok=0; };
  grep -Eq 'static (inline )?((__attribute__\(\(always_inline\)\)|SP_ALWAYS_INLINE) )?sp_int sp_F_s_mul\(sp_o?int [A-Za-z_]+, sp_o?int [A-Za-z_]+\)' "$tmp/mtr.c" || { echo "infer-test: FAIL (a helper reading an element of a mapped table bound a boxed parameter)"; grep -E 'sp_F_s_mul\(' "$tmp/mtr.c" | head -1; ok=0; };
  compile_c test/map_object_block_narrows.rb mob.c || return 1
  grep -Eq 'sp_PtrArray \* *lv_a = NULL;' "$tmp/mob.c" && grep -Eq 'sp_PtrArray \* *iv_cells;' "$tmp/mob.c" || { echo "infer-test: FAIL (a map whose block answers one class built a boxed Array)"; ok=0; };
  for f in nexts mixed boxed from_hash; do grep -Eq "^static (inline )?((__attribute__\(\(always_inline\)\)|SP_ALWAYS_INLINE) )?sp_PolyArray \* sp_$f\(" "$tmp/mob.c" || { echo "infer-test: FAIL (a map with a next, two classes, a boxed tail or a Hash receiver narrowed: $f)"; ok=0; }; done;
  compile_c test/capture_wrap_walk_narrows.rb cww.c || return 1
  assert_struct Net cww.c 'sp_PtrArray * iv_output;' "a walk ending a capture-wrapped block whose value is thrown away kept its Array boxed"
  assert_struct Mapped cww.c 'sp_PolyArray * iv_output;' "the walk ending a capture-wrapped block whose value map reads narrowed"
  assert_struct Mapped cww.c 'sp_PtrArray * iv_hidden;' "the Array a map walks without handing it on stayed boxed"
  assert_struct OuterRead cww.c 'sp_PolyArray * iv_hidden;' "an each whose own value is read narrowed its receiver"
  assert_struct OuterRead cww.c 'sp_PtrArray * iv_output;' "the inner walk of an each whose own value is read stayed boxed"
  assert_struct OwnEach cww.c 'sp_PtrArray * iv_output;' "the walk ending the block of a program's own each that drops the block's value stayed boxed"
  assert_struct OwnKeep cww.c 'sp_PolyArray * iv_output;' "the walk ending the block of a program's own each that keeps the block's value narrowed"
  compile_c test/nested_table_iter.rb nti.c || return 1
  grep -Eq 'sp_mul\(sp_PtrArray \* *lv_a, sp_PtrArray \* *lv_b\)' "$tmp/nti.c" || { echo "infer-test: FAIL (a nested table passed as a method argument stayed boxed)"; grep -E 'sp_mul\(' "$tmp/nti.c" | head -1; ok=0; };
  grep -Eq 'sp_FloatArray \* *lv_B[0-9]*_[A-Za-z0-9_]*_bj' "$tmp/nti.c" || { echo "infer-test: FAIL (each_with_index on that argument did not yield a float row)"; ok=0; };
  grep -Eq 'sp_FloatArray_o?get\(lv_B[0-9]*_[A-Za-z0-9_]*_bj,' "$tmp/nti.c" || { echo "infer-test: FAIL (the zip read the yielded row through the poly accessor)"; ok=0; };
  grep -Eq 'sp_PtrArray \* *lv_c' "$tmp/nti.c" || { echo "infer-test: FAIL (each_with_index on the result table left it boxed)"; ok=0; };
  grep -Eq 'sp_FloatArray \* *lv_B[0-9]*_[A-Za-z0-9_]*_ci' "$tmp/nti.c" || { echo "infer-test: FAIL (each_with_index on the result table did not yield a float row)"; ok=0; };
  grep -Eq 'sp_PtrArray \* *lv_other' "$tmp/nti.c" || { echo "infer-test: FAIL (a nested table passed as zip'\''s other operand stayed boxed)"; ok=0; };
  grep -Eq 'sp_IntArray \* *lv_B[0-9]*_[A-Za-z0-9_]*_o' "$tmp/nti.c" || { echo "infer-test: FAIL (zip did not yield an int row from that operand)"; ok=0; };
  grep -q 'sp_poly_arr_get' "$tmp/nti.c" && grep -v -E 'lv_B[0-9]+_[A-Za-z0-9_]+_[abc] = sp_poly_arr_get\(' "$tmp/nti.c" | grep -q 'sp_poly_arr_get' && { echo "infer-test: FAIL (a nested-table iterator still read through sp_poly_arr_get)"; ok=0; };
  grep -Eq 'sp_PtrArray \* *lv_rows' "$tmp/nti.c" || { echo "infer-test: FAIL (the int table walked by each lost its typed representation)"; ok=0; };
  grep -Eq 'sp_PtrArray \* *lv_frows' "$tmp/nti.c" || { echo "infer-test: FAIL (the float table walked by each lost its typed representation)"; ok=0; };
  grep -Eq 'lv_B[0-9]+_[A-Za-z0-9_]+_[abc] = sp_PtrArray_get' "$tmp/nti.c" && { echo "infer-test: FAIL (a row pointer was assigned to a parameter of a split block)"; ok=0; };
  compile_c test/infer/nested_row_poly_param.rb nrp.c || return 1
  grep -Eq 'lv_B[0-9]*_[A-Za-z0-9_]*_r = sp_box_nullable_obj\(\(void \*\)\((sp_PtrArray_get\(lv_rows,|lv_P_B[0-9]*_[A-Za-z0-9_]*_r\))' "$tmp/nrp.c" || { echo "infer-test: FAIL (a boxed block parameter over a nested table was not given the row pointer)"; ok=0; };
  grep -q 'lv_r = sp_PtrArray_get' "$tmp/nrp.c" && { echo "infer-test: FAIL (a void * row was assigned straight into the boxed parameter)"; ok=0; };
  compile_c test/infer/generator_element_cycle.rb g.c || return 1
  grep -Eq 'static (inline )?((__attribute__\(\(always_inline\)\)|SP_ALWAYS_INLINE) )?sp_int sp_F_s_add\(sp_o?int [A-Za-z_]+, sp_o?int [A-Za-z_]+\)' "$tmp/g.c" || { echo "infer-test: FAIL (a generator whose element feeds back into its own operands latched a poly array)"; grep -E 'sp_F_s_add\(' "$tmp/g.c" | head -1; ok=0; };
  grep -Eq 'static (inline )?((__attribute__\(\(always_inline\)\)|SP_ALWAYS_INLINE) )?sp_IntArray \* *sp_E_s_add\(sp_IntArray \*' "$tmp/g.c" || { echo "infer-test: FAIL (the extension-field add did not settle on the Integer array)"; grep -E 'sp_E_s_add\(' "$tmp/g.c" | head -1; ok=0; };
}

part_3b() {
  compile_c test/infer/hash_new_method_value.rb hn.c || return 1
  grep -Eq 'sp_StrStrHash \* *lv_s' "$tmp/hn.c" || { echo "infer-test: FAIL (a returned Hash.new lost the variant its caller narrowed it to)"; grep -oE 'sp_[A-Za-z]+Hash \* *lv_s' "$tmp/hn.c" | head -1; ok=0; };
  grep -Eq 'sp_StrIntHash \* *lv_i' "$tmp/hn.c" || { echo "infer-test: FAIL (a returned Hash.new lost its narrowed value type)"; grep -oE 'sp_[A-Za-z]+Hash \* *lv_i' "$tmp/hn.c" | head -1; ok=0; };
  grep -Eq 'sp_PolyPolyHash \* *sp_free_hash' "$tmp/hn.c" || { echo "infer-test: FAIL (a returned Hash.new that nothing narrows lost the widest variant)"; ok=0; };
  compile_c test/infer/method_capture_dispatch_int.rb mcd.c || return 1
  grep -Eq 'sp_Bus_poke_ram\(sp_Bus \*self, sp_int lv_addr, sp_int lv_data\)' "$tmp/mcd.c" || { echo "infer-test: FAIL (a captured method called only with Integers through a dispatch table lost its sp_int parameters)"; grep -E 'sp_Bus_poke_ram\(' "$tmp/mcd.c" | head -1; ok=0; };
  if "$SPINEL" test/infer/method_capture_container_int.rb -c --no-line-map -o "$tmp/mci.c" >/dev/null 2>&1; then
  grep -Eq 'sp_int sp_Counter_add\(sp_Counter \*self, sp_int lv_amount\)' "$tmp/mci.c" || { echo "infer-test: FAIL (a captured method a direct call typed Integer, handed only Integers the compiler names through a container, lost its sp_int parameter or return)"; grep -E 'sp_Counter_add\(' "$tmp/mci.c" | head -1; ok=0; };
  else echo "infer-test: FAIL (compile method_capture_container_int)"; ok=0; fi;
  if "$SPINEL" test/infer/method_capture_same_name_uncaptured.rb -c --no-line-map -o "$tmp/msn.c" >/dev/null 2>&1; then
  grep -Eq 'sp_int sp_Kept_echo\(sp_Kept \*self, sp_int lv_value\)' "$tmp/msn.c" && grep -Eq 'sp_int sp_Item_echo\(sp_Item \*self, sp_int lv_value\)' "$tmp/msn.c" && grep -Eq 'sp_int sp_Shape_s_echo\(sp_int lv_value\)' "$tmp/msn.c" || { echo "infer-test: FAIL (a method nothing captures lost its sp_int lane to a boxed argument meant for a captured method of the same name)"; grep -E 'sp_(Kept|Item|Shape_s)_echo\(' "$tmp/msn.c" | head -3; ok=0; };
  grep -Eq 'sp_Captured_echo\(sp_Captured \*self, sp_RbVal lv_value\)' "$tmp/msn.c" || { echo "infer-test: FAIL (a captured method a container call hands a boxed argument kept the parameter its direct call typed)"; ok=0; };
  else echo "infer-test: FAIL (compile method_capture_same_name_uncaptured)"; ok=0; fi;
  if "$SPINEL" test/infer/method_capture_other_callee_int.rb -c --no-line-map -o "$tmp/moc.c" >/dev/null 2>&1; then
  grep -Eq 'sp_int sp_Policy_s_check\(sp_int lv_value\)' "$tmp/moc.c" && grep -Eq 'sp_int sp_Third_s_pass\(sp_int lv_value\)' "$tmp/moc.c" || { echo "infer-test: FAIL (a captured method lost its sp_int lane to a boxed argument of a call that cannot run it: a class own call, an index, or a Method local written other methods)"; grep -E 'sp_(Policy_s_check|Third_s_pass)\(' "$tmp/moc.c" | head -2; ok=0; };
  else echo "infer-test: FAIL (compile method_capture_other_callee_int)"; ok=0; fi;
  if "$SPINEL" test/infer/method_capture_arity_int.rb -c --no-line-map -o "$tmp/mar.c" >/dev/null 2>&1; then
  grep -Eq 'sp_int sp_Pair_s_sum\(sp_int lv_a, sp_int lv_b\)' "$tmp/mar.c" || { echo "infer-test: FAIL (a captured method of two parameters lost its sp_int lane to a one-argument call that cannot enter it)"; grep -E 'sp_Pair_s_sum\(' "$tmp/mar.c" | head -1; ok=0; };
  else echo "infer-test: FAIL (compile method_capture_arity_int)"; ok=0; fi;
  if "$SPINEL" test/method_capture_boxed_arg_hash_param.rb -c --no-line-map -o "$tmp/mhp.c" >/dev/null 2>"$tmp/mhp.err"; then
  ! grep -q 'did not converge' "$tmp/mhp.err" && grep -Eq 'sp_(rb_)?put\(sp_RbVal lv_hash\)' "$tmp/mhp.c" || { echo "infer-test: FAIL (a captured method's Hash parameter that a Method call hands a boxed argument was narrowed and boxed again every round, or ended narrowed)"; ok=0; };
  else echo "infer-test: FAIL (compile method_capture_boxed_arg_hash_param)"; ok=0; fi;
  "$SPINEL" test/builtin_reopen_yield_tap.rb -c --no-line-map -o "$tmp/ryt.c" >/dev/null 2>"$tmp/ryt.err" || { echo "infer-test: FAIL (compile builtin_reopen_yield_tap)"; ok=0; };
  ! grep -q 'did not converge' "$tmp/ryt.err" || { echo "infer-test: FAIL (a tap or then of a String, Symbol, Float or Range reopen typed its block parameter as the receiver and as the method's yield on alternate rounds: the fixpoint ran to its cap)"; ok=0; };
  "$SPINEL" test/user_tap_then_literal_block.rb -c --no-line-map -o "$tmp/utb.c" >/dev/null 2>"$tmp/utb.err" || { echo "infer-test: FAIL (compile user_tap_then_literal_block)"; ok=0; };
  ! grep -q 'did not converge' "$tmp/utb.err" || { echo "infer-test: FAIL (a user-defined tap, then or yield_self did not settle its block parameter type)"; ok=0; };
  SP_FIXPOINT_LOG=1 "$SPINEL" test/infer/mutator_rebind_in_proc_converges.rb -c --no-line-map -o "$tmp/mrr.c" >/dev/null 2>"$tmp/mrr.err" || { echo "infer-test: FAIL (compile mutator_rebind_in_proc_converges)"; ok=0; };
  ! grep -q 'did not converge' "$tmp/mrr.err" || { echo "infer-test: FAIL (a String mutator's receiver snapshot inside a proc was rebound to a fresh snapshot every round: the fixpoint ran to its cap)"; ok=0; };
  "$SPINEL" test/param_object_index_write_converges.rb -c --no-line-map -o "$tmp/poi.c" >/dev/null 2>"$tmp/poi.err" || { echo "infer-test: FAIL (compile param_object_index_write_converges)"; ok=0; };
  ! grep -q 'did not converge' "$tmp/poi.err" || { echo "infer-test: FAIL (a parameter two classes with their own []= reach was narrowed to a Hash by its String-keyed writes and met the objects again every round: the fixpoint ran to its cap)"; ok=0; };
  "$SPINEL" test/array_boxed_push_conditional_alias_converges.rb -c --no-line-map -o "$tmp/bpc.c" >/dev/null 2>"$tmp/bpc.err" || { echo "infer-test: FAIL (compile array_boxed_push_conditional_alias_converges)"; ok=0; };
  ! grep -q 'did not converge' "$tmp/bpc.err" || { echo "infer-test: FAIL (a boxed push into a local that is one of two other locals' Arrays pinned them again every round: the fixpoint ran to its cap)"; ok=0; };
  "$SPINEL" test/empty_hash_default_any_key_group_converges.rb -c --no-line-map -o "$tmp/ehd.c" >/dev/null 2>"$tmp/ehd.err" || { echo "infer-test: FAIL (compile empty_hash_default_any_key_group_converges)"; ok=0; };
  ! grep -q 'did not converge' "$tmp/ehd.err" || { echo "infer-test: FAIL (a parameter with an empty Hash default was narrowed and joined with its group's Hash of any key again every round: the fixpoint ran to its cap)"; ok=0; };
  for f in defined_bare_builtin_method defined_on_basic_object_subclass boxed_string_each_char_in_place instance_exec_block_params_builtin_receiver block_self_boxed_receiver_two_arms forward_dots_empty_after_leading_param param_container_row_store; do
    "$SPINEL" test/$f.rb -c --no-line-map -o "$tmp/cvg.c" >/dev/null 2>"$tmp/cvg.err" || { echo "infer-test: FAIL (compile $f)"; ok=0; };
    ! grep -q 'did not converge' "$tmp/cvg.err" || { echo "infer-test: FAIL ($f: two passes undid each other's work every round: the fixpoint ran to its cap)"; ok=0; };
  done;
  compile_c test/infer/when_boxed_keeps_capture_typed.rb wbk.c
  grep -q 'sp_int sp_sq(sp_int lv_x)' "$tmp/wbk.c" || { echo "infer-test: FAIL (a boxed when operand widened a Method capture held in a Method local and only called: sq's parameter went boxed)"; ok=0; };
  compile_c test/infer/dead_constructor_no_arm.rb dc.c || return 1
  grep -q 'sp_poly_add' "$tmp/dc.c" && { echo "infer-test: FAIL (a class constructed only in dead code widened a poly receiver's field read to poly)"; ok=0; };
  grep -Eq '(sp_int_add\(|sp_o?int _t[0-9]+ = )\(\{ sp_RbVal _t[0-9]+ = lv_d; sp_o?int _t[0-9]+ = (0|sp_oint_nil\(\)); switch' "$tmp/dc.c" || { echo "infer-test: FAIL (the field read of a boxed receiver did not stay an int switch, or its receiver is rooted for an arm that cannot run)"; ok=0; };
  compile_c test/infer/folded_arm_reads_not_nil.rb fan.c || return 1
  ! grep -q 'sp_nomethod_msg(' "$tmp/fan.c" || { echo "infer-test: FAIL (a read in an arm a fold blanked made a local that cannot be nil test for nil)"; grep -o 'sp_nomethod_msg("[^"]*"' "$tmp/fan.c" | sort -u; ok=0; };
  check_fp_converges test/infer/fixpoint_converges.rb fp.c 128 "no fixpoint round count -- SP_FIXPOINT_LOG gone?" "the inference fixpoint ran to its cap: it stopped mid-oscillation, and where it stops decides which typing is emitted"
  check_fp_converges test/dynamic_send_name_conversion_converges.rb dnc.c 128 "no fixpoint round count for dynamic_send_name_conversion_converges" "a send's to_sym was split on method_missing and the send lowered again every round: the fixpoint ran to its cap"
  SP_FIXPOINT_LOG=1 "$SPINEL" test/computed_ivar_set_object_array_converges.rb -c --no-line-map -o "$tmp/cso.c" >"$tmp/cso.log" 2>&1 || { echo "infer-test: FAIL (compile computed_ivar_set_object_array_converges)"; ok=0; };
  rounds=$(sed -n 's/^\[fp\] rounds=\([0-9]*\).*/\1/p' "$tmp/cso.log" | tail -1);
  case "$rounds" in ''|*[!0-9]*) echo "infer-test: FAIL (no fixpoint round count for computed_ivar_set_object_array_converges)"; ok=0;;
    *) [ "$rounds" -lt 128 ] && ! grep -q 'CAP' "$tmp/cso.log" || { echo "infer-test: FAIL (a computed instance_variable_set boxed an object-array ivar and its pin narrowed it back every round: the fixpoint ran to its cap)"; ok=0; };;
  esac;
  check_fp_converges test/infer/module_ivar_object_array_converges.rb mio.c 128 "no fixpoint round count for module_ivar_object_array_converges" "a module's ivar write widened the includer's narrowed object array every round: the fixpoint ran to its cap"
  compile_c test/push_through_alias_types_empty.rb pta.c
  [ "$(grep -c 'sp_PolyArray \* lv_' "$tmp/pta.c")" = 2 ] && [ "$(grep -c 'sp_IntArray \* lv_ek = ' "$tmp/pta.c")" = 2 ] && grep -q 'sp_IntArray \* iv_elig;' "$tmp/pta.c" && grep -q 'sp_StrArray \* lv_c = ' "$tmp/pta.c" || { echo "infer-test: FAIL (push_through_alias_types_empty: a push through a local naming an empty [] left it the general Array)"; ok=0; };
  check_fp_converges test/infer/const_array_new_object_table_converges.rb cao.c 128 "no fixpoint round count for const_array_new_object_table_converges" "a constant written Array.new(n) { Obj.new } was widened back to the general Array every round: the fixpoint ran to its cap"
  compile_c test/push_through_param_fills_reader_ivar.rb pfr.c
  grep -q 'sp_IntArray \* iv_elig;' "$tmp/pfr.c" && grep -q 'sp_PtrArray \* iv_pts;' "$tmp/pfr.c" || { echo "infer-test: FAIL (push_through_param_fills_reader_ivar: a reader's empty ivar a callee pushes into stayed the general Array)"; ok=0; };
  compile_c test/array_fill_param_beside_rest.rb fbr.c
  grep -q 'sp_IntArray \* lv_ys' "$tmp/fbr.c" && grep -q 'sp_IntArray \* lv_zs' "$tmp/fbr.c" || { echo "infer-test: FAIL (array_fill_param_beside_rest: an empty [] pushed into through a parameter ahead of a rest parameter stayed the general Array)"; ok=0; };
  compile_c test/array_fill_through_param_each.rb fpe.c
  grep -q 'sp_IntArray \* lv_xs' "$tmp/fpe.c" || { echo "infer-test: FAIL (array_fill_through_param_each: an empty [] a callee pushes into and walks with each { } stayed the general Array)"; ok=0; };
  compile_c test/reader_fill_each_walk.rb rfe.c
  grep -q 'sp_IntArray \* iv_items;' "$tmp/rfe.c" || { echo "infer-test: FAIL (reader_fill_each_walk: a reader's empty ivar a callee pushes into, walked with each { }, stayed the general Array)"; ok=0; };
  compile_c test/array_fill_answered_read_only.rb aro.c
  grep -q 'sp_IntArray \* lv_xs' "$tmp/aro.c" || { echo "infer-test: FAIL (array_fill_answered_read_only: an empty [] a callee pushes into, handed back only to be summed, stayed the general Array)"; ok=0; };
  compile_c test/array_fill_walk_lambda_block.rb wlb.c
  grep -q 'sp_IntArray \* lv_xs' "$tmp/wlb.c" || { echo "infer-test: FAIL (array_fill_walk_lambda_block: an empty [] a callee pushes into and walks with a lambda block stayed the general Array)"; ok=0; };
  compile_c test/array_fill_answer_kept_in_local.rb akl.c
  grep -q 'sp_IntArray \* lv_ys' "$tmp/akl.c" || { echo "infer-test: FAIL (array_fill_answer_kept_in_local: a pusher's answer kept in a local only summed stayed the general Array)"; ok=0; };
  check_fp_converges test/infer/const_row_table_push_converges.rb crp.c 128 "no fixpoint round count for const_row_table_push_converges" "a push into a constant table of Integer or Float rows widened it to the general Array every round: the fixpoint ran to its cap"
  compile_c test/mm_writer_hold_declined.rb mwh.c
  ! grep -q 'lv___mm_v\([A-Za-z0-9_][A-Za-z0-9_]*\) = ({[^;]*lv___mm_v\1 = ' "$tmp/mwh.c" || { echo "infer-test: FAIL (a method_missing writer's value was held again on each run of the pass, nesting the hold)"; ok=0; };
  compile_c test/infer/module_source_call_binds_nothing.rb msc.c || return 1
  grep -Eq 'sp_int sp_Seq_output\(sp_Seq \*self, sp_int lv_col, sp_int lv_shift\)' "$tmp/msc.c" && grep -Eq 'sp_int sp_Port_output\(sp_Port \*self, sp_int lv_port, sp_int lv_value\)' "$tmp/msc.c" || { echo "infer-test: FAIL (a call in a module method an include copied away boxed the parameters of every method of its name)"; grep -E 'sp_(Seq|Port)_output\(' "$tmp/msc.c" | head -2; ok=0; };
  compile_c test/infer/poly_candidate_arity.rb pca.c || return 1
  grep -Eq 'sp_int sp_Seq_output\(sp_Seq \*self, sp_int lv_col, sp_int lv_shift\)' "$tmp/pca.c" || { echo "infer-test: FAIL (a call on an untyped receiver bound a method of its name that cannot take its argument count)"; grep -E 'sp_Seq_output\(' "$tmp/pca.c" | head -1; ok=0; };
  calls=$("$SPINEL" test/infer/renarrow_reset_return_cycle.rb --timing -c --no-line-map -o "$tmp/rrc.c" 2>&1 | sed -n 's/^spinel-timing: pass=infer_param_types ms=[0-9.]* calls=\([0-9]*\).*/\1/p');
  case "$calls" in ''|*[!0-9]*) echo "infer-test: FAIL (no infer_param_types call count for renarrow_reset_return_cycle)"; ok=0;;
    *) [ "$calls" -lt 32 ] || { echo "infer-test: FAIL (the re-narrow loop ran $calls binds: a reset return re-derived every iteration kept its fixed-cycle exit from firing)"; ok=0; };;
  esac;
  check_fp_converges test/infer/default_empty_array_object_rows.rb dea.c 128 "no fixpoint round count for default_empty_array_object_rows" "an empty [] default widened an object-array parameter every round: the fixpoint ran to its cap"
  check_fp_converges test/default_object_array_param_converges.rb doa.c 128 "no fixpoint round count for default_object_array_param_converges" "a [Info.new] default joined its poly array into an object-array parameter every round: the fixpoint ran to its cap"
  check_fp_converges test/class_value_new_object_array_param_converges.rb cvn.c 128 "no fixpoint round count for class_value_new_object_array_param_converges" "a new on a Class value joined its argument into an object-array parameter of an initialize every round: the fixpoint ran to its cap"
  check_fp_converges test/infer/reopen_implicit_self_converges.rb ris.c 128 "no fixpoint round count for reopen_implicit_self_converges" "a bare call in a Time reopen was tried on a new self node every round, and the types moved: the fixpoint ran to its cap"
  check_fp_converges test/infer/nested_array_boxed_row_converges.rb nab.c 128 "no fixpoint round count for nested_array_boxed_row_converges" "a table of Integer rows given a boxed row: the narrowing restored its own rejected pin, the write pass re-asserted it, and the fixpoint ran to its cap"
  check_fp_converges test/infer/self_feeding_write_converges.rb sfw.c 128 "no fixpoint round count for self_feeding_write_converges" "a local written from a call on itself widened and narrowed every other round: the fixpoint ran to its cap"
  compile_c test/tail_builtin_unbound_arg_narrows.rb tbu.c
  for m in sp_step sp_acc sp_Power_mul; do grep -qE "^static [^(]*[^A-Za-z0-9_]$m\([^)]*sp_FloatArray \* lv_u" "$tmp/tbu.c" || { echo "infer-test: FAIL (a builtin's call on an argument no call had bound yet typed its method's return boxed, and a loop through it stayed boxed: $m)"; ok=0; }; done;
  check_fp_converges test/infer/builder_param_write_converges.rb bpw.c 128 "no fixpoint round count for builder_param_write_converges" "a builder block parameter's prepended write, numbered after the body, fed its reads a round late: the fixpoint ran to its cap"
  check_fp_converges test/infer/index_op_write_temp_converges.rb iow.c 128 "no fixpoint round count for index_op_write_temp_converges" "an index op-write spelled as temp writes read its temps still reset every other round: the fixpoint ran to its cap"
  check_fp_converges test/infer/nested_paren_temp_writes_converge.rb npt.c 128 "no fixpoint round count for nested_paren_temp_writes_converge" "a temp nested in a temp's parenthesized value was read still reset every other round: the fixpoint ran to its cap"
}

part_3c() {
  compile_c test/infer/own_method_of_builtin_name.rb omb.c || return 1
  for m in 'sp_Forest_step(sp_Forest \*self, sp_int lv_x)' 'sp_Ones_pow(sp_Ones \*self, sp_int lv_x)' 'sp_Bag_include_p(sp_Bag \*self, sp_IntArray \* lv_x)' 'sp_Pea_pop(sp_Pea \*self, sp_String \* lv_s)'; do
    grep -q "$m" "$tmp/omb.c" || { echo "infer-test: FAIL (a call every class of its receiver defines joined the answer of a builtin of the name, and stayed boxed: $m)"; ok=0; };
  done;
  compile_c test/infer/own_method_of_builtin_name_partial.rb omp.c || return 1
  grep -q 'sp_Has_sample(sp_Has \*self, sp_RbVal lv_x)' "$tmp/omp.c" || { echo "infer-test: FAIL (a call one class of its receiver does not define left out the answer of the builtin of the name)"; ok=0; };
  compile_c test/infer/inline_force_fanout.rb iff.c || return 1
  grep -q 'SP_ALWAYS_INLINE [^(]* sp_f4(' "$tmp/iff.c" && { echo "infer-test: FAIL (forced inlining copied a small-method chain past the size budget)"; ok=0; };
  compile_c test/infer/inline_force_send_arms.rb ifa.c || return 1
  grep -qE 'SP_ALWAYS_INLINE [^(]* sp_arm[0-9]+\(' "$tmp/ifa.c" && { echo "infer-test: FAIL (forced inlining copied a method into each computed send that may reach it)"; ok=0; };
  grep -qE 'SP_ALWAYS_INLINE [^(]* sp_both\(' "$tmp/ifa.c" || { echo "infer-test: FAIL (a method with a call site of its own lost the forced inline)"; ok=0; };
  compile_c test/infer/block_kept_through_or.rb bko.c || return 1
  grep -q 'sp_RbVal lv_B[0-9]*_[A-Za-z0-9_]*_okaa' "$tmp/bko.c" || { echo "infer-test: FAIL (a block kept through the left of a || did not widen its parameters)"; ok=0; };
  grep -q 'sp_int lv_B[0-9]*_[A-Za-z0-9_]*_alaa' "$tmp/bko.c" || { echo "infer-test: FAIL (the left of an && widened a block parameter it does not let go)"; ok=0; };
  grep -q 'sp_int lv_B[0-9]*_[A-Za-z0-9_]*_opaa' "$tmp/bko.c" || { echo "infer-test: FAIL (a || a predicate reads widened a block parameter it does not let go)"; ok=0; };
  grep -q 'sp_int lv_B[0-9]*_[A-Za-z0-9_]*_onaa' "$tmp/bko.c" || { echo "infer-test: FAIL (a || nested in the left of an && widened a block parameter it does not let go)"; ok=0; };
  grep -q 'sp_int lv_B[0-9]*_[A-Za-z0-9_]*_oraa' "$tmp/bko.c" || { echo "infer-test: FAIL (the right of a || a predicate reads widened a block parameter it does not let go)"; ok=0; };
  grep -q 'sp_RbVal lv_B[0-9]*_[A-Za-z0-9_]*_orkaa' "$tmp/bko.c" || { echo "infer-test: FAIL (a block kept through the right of a parenthesized || did not widen its parameters)"; ok=0; };
  compile_c test/infer/yield_splat_int_params.rb ysi.c || return 1
  for m in 'sp_oint lv_B[0-9]*_[A-Za-z0-9_]*_e = ' 'sp_oint lv_B[0-9]*_[A-Za-z0-9_]*_f = ' 'sp_int_mul(sp_oint_val(lv_B[0-9]*_[A-Za-z0-9_]*_e, "\*"), sp_oint_opnd(lv_B[0-9]*_[A-Za-z0-9_]*_f))'; do
    grep -q "$m" "$tmp/ysi.c" || { echo "infer-test: FAIL (yield(*xs) of an Integer array left a block parameter boxed: $m)"; ok=0; };
  done;
  grep -q 'sp_oint lv_B[0-9]*_[A-Za-z0-9_]*_a = ' "$tmp/ysi.c" && grep -q 'sp_oint lv_B[0-9]*_[A-Za-z0-9_]*_b = ' "$tmp/ysi.c" || { echo "infer-test: FAIL (a yield(*xs) reached before xs is typed boxed its block parameters for good)"; ok=0; };
  grep -q 'sp_box_oint(lv_B[0-9]*_[A-Za-z0-9_]*_h)' "$tmp/ysi.c" || { echo "infer-test: FAIL (a block parameter yield(*xs) may leave without a value is not marked nullable)"; ok=0; };
  grep -q 'sp_box_int(lv_B[0-9]*_[A-Za-z0-9_]*_d)' "$tmp/ysi.c" || { echo "infer-test: FAIL (the parameters of yield(*[i, i + 1]) test for a nil they cannot hold)"; ok=0; };
  compile_c test/infer/yield_nil_int_params.rb yni.c || return 1
  for m in 'sp_oint lv_B[0-9]*_[A-Za-z0-9_]*_a = ' 'sp_oint lv_B[0-9]*_[A-Za-z0-9_]*_d = ' 'sp_oint lv_B[0-9]*_[A-Za-z0-9_]*_f = ' 'sp_oint lv_B[0-9]*_[A-Za-z0-9_]*_g = '; do
    grep -q "$m" "$tmp/yni.c" || { echo "infer-test: FAIL (a block parameter bound an Integer and nil is boxed: $m)"; ok=0; };
  done;
  grep -q 'lv_B[0-9]*_[A-Za-z0-9_]*_a = sp_oint_nil();' "$tmp/yni.c" && grep -q 'lv_B[0-9]*_[A-Za-z0-9_]*_f = sp_oint_nil();' "$tmp/yni.c" || { echo "infer-test: FAIL (a nil yielded into an Integer block parameter is not its sentinel)"; ok=0; };
  grep -q 'lv_B[0-9]*_[A-Za-z0-9_]*_d = (1 < .*sp_unbox_oint(' "$tmp/yni.c" || { echo "infer-test: FAIL (a nil element of yield(*[i, nil]) is not unboxed to the sentinel)"; ok=0; };
  grep -q 'sp_oint lv_B[0-9]*_[A-Za-z0-9_]*_g = (argc > 0) ? (_sp_proc_poly_args\[0\].tag == SP_TAG_NIL ? sp_oint_nil() : sp_oint_of(args\[0\]))' "$tmp/yni.c" || { echo "infer-test: FAIL (a proc prologue reads a nil argument as 0)"; ok=0; };
  compile_c test/infer/yield_nil_float_params.rb ynf.c || return 1
  for m in 'sp_ofloat lv_B[0-9]*_[A-Za-z0-9_]*_a = ' 'sp_ofloat lv_B[0-9]*_[A-Za-z0-9_]*_b = ' 'sp_ofloat lv_B[0-9]*_[A-Za-z0-9_]*_c = ' 'sp_ofloat lv_B[0-9]*_[A-Za-z0-9_]*_g = ' 'sp_ofloat lv_B[0-9]*_[A-Za-z0-9_]*_k = ' 'sp_ofloat lv_B[0-9]*_[A-Za-z0-9_]*_m = '; do
    grep -q "$m" "$tmp/ynf.c" || { echo "infer-test: FAIL (a Float block parameter bound nothing or nil is boxed: $m)"; ok=0; };
  done;
  grep -q 'sp_box_ofloat(lv_B[0-9]*_[A-Za-z0-9_]*_f)' "$tmp/ynf.c" || { echo "infer-test: FAIL (a Float block parameter yield(*xs) may leave without a value is not marked nullable)"; ok=0; };
  grep -q 'lv_B[0-9]*_[A-Za-z0-9_]*_c = sp_ofloat_nil();' "$tmp/ynf.c" && grep -q 'lv_B[0-9]*_[A-Za-z0-9_]*_k = sp_ofloat_nil();' "$tmp/ynf.c" || { echo "infer-test: FAIL (a nil yielded into a Float block parameter is not its sentinel)"; ok=0; };
  grep -q 'lv_B[0-9]*_[A-Za-z0-9_]*_g = (1 < .*sp_unbox_ofloat(' "$tmp/ynf.c" || { echo "infer-test: FAIL (a nil element of yield(*[x, nil]) is not unboxed to the Float sentinel)"; ok=0; };
  grep -q 'sp_ofloat lv_B[0-9]*_[A-Za-z0-9_]*_m = (argc > 0) ? sp_unbox_ofloat(_sp_proc_poly_args\[0\])' "$tmp/ynf.c" || { echo "infer-test: FAIL (a proc prologue reads a nil Float argument as 0.0)"; ok=0; };
  compile_c test/infer/yield_splat_rows_sure.rb ysr.c || return 1
  for m in 'sp_oint lv_B[0-9]*_[A-Za-z0-9_]*_a = ' 'sp_oint lv_B[0-9]*_[A-Za-z0-9_]*_b = ' 'sp_oint lv_B[0-9]*_[A-Za-z0-9_]*_c = ' 'sp_int_mul(sp_oint_val(lv_B[0-9]*_[A-Za-z0-9_]*_b, "\*"), sp_oint_opnd(lv_B[0-9]*_[A-Za-z0-9_]*_c))'; do
    grep -q "$m" "$tmp/ysr.c" || { echo "infer-test: FAIL (yield(*row) of an Integer table's row left a block parameter boxed: $m)"; ok=0; };
  done;
  grep -q 'sp_box_oint(lv_B[0-9]*_[A-Za-z0-9_]*_d)' "$tmp/ysr.c" || { echo "infer-test: FAIL (a block parameter a short row may leave without a value is not marked nullable)"; ok=0; };
  grep -q 'lv_B[0-9]*_[A-Za-z0-9_]*_g = _t[0-9]*->data\[_t[0-9]*->start+0\];' "$tmp/ysr.c" && grep -q 'lv_B[0-9]*_[A-Za-z0-9_]*_h = _t[0-9]*->data\[_t[0-9]*->start+1\];' "$tmp/ysr.c" || { echo "infer-test: FAIL (yield(*pair) of a literal local no one changes tests a length it cannot lack)"; ok=0; };
  grep -q 'sp_int_mul(lv_B[0-9]*_[A-Za-z0-9_]*_g, lv_B[0-9]*_[A-Za-z0-9_]*_h)' "$tmp/ysr.c" && grep -q 'sp_box_int(lv_B[0-9]*_[A-Za-z0-9_]*_g)' "$tmp/ysr.c" || { echo "infer-test: FAIL (yield(*pair) of a literal local no one changes binds a nil it cannot hold)"; ok=0; };
  compile_c test/infer/array_nil_flag_plain_store.rb anf.c
  ! grep -qE 'sp_IntArray_set_nilable\(lv_a, |sp_IntArray_push_nilable\(lv_b, |sp_FloatArray_set_nilable\(lv_f, ' "$tmp/anf.c" && grep -q '\] = _t[0-9]*; else sp_IntArray_set(lv_a, ' "$tmp/anf.c" && grep -q 'sp_IntArray_push(lv_b, ' "$tmp/anf.c" && grep -q 'sp_FloatArray_set(lv_f, ' "$tmp/anf.c" || { echo "infer-test: FAIL (a loop storing numbers into a typed array took the nil-flag-setting store)"; ok=0; };
  grep -qE 'sp_IntArray_push_nilable\(lv_c, .*sp_IntArray_oget\(lv_a, ' "$tmp/anf.c" && grep -q 'sp_IntArray_push_nilable(lv_q, sp_IntArray_pop_o(lv_b))' "$tmp/anf.c" && grep -qE 'sp_IntArray_push\(_t[0-9]*, self->iv_v\)|sp_IntArray_push\(lv_out, self(->|\.)iv_v\)' "$tmp/anf.c" || { echo "infer-test: FAIL (copying an element or an ivar into a typed array took the nil-flag-setting store)"; ok=0; };
  grep -q 'sp_IntArray_sum(sp_IntArray_nil_sum_if_flagged(lv_a, 0), 0)' "$tmp/anf.c" && grep -q 'sp_IntArray_max_o(sp_IntArray_nil_cmp_if_flagged(lv_b))' "$tmp/anf.c" || { echo "infer-test: FAIL (a whole-array sum or max does not ask the nil flag)"; ok=0; };
  grep -q 'sp_IntArray_sum(sp_IntArray_nil_sum_if_flagged(lv_m, 0), 0)' "$tmp/anf.c" || { echo "infer-test: FAIL (the sum of an array that can hold nil does not ask its nil bitmap)"; ok=0; };
  compile_c test/infer/nil_narrowing_reads.rb nnr.c
  grep -q 'if ((lv_w.v > 2LL))' "$tmp/nnr.c" && grep -q 'if ((lv_v > lv_k))' "$tmp/nnr.c" || { echo "infer-test: FAIL (a read a guard or an in-bounds index proves non-nil still tests for nil)"; ok=0; };
  grep -q '_t[0-9]*_r = lv_best.v; _t[0-9]* > _t[0-9]*_r; })' "$tmp/nnr.c" && grep -q '_t[0-9]*_r = lv_lo.v; _t[0-9]* < _t[0-9]*_r; })' "$tmp/nnr.c" || { echo "infer-test: FAIL (a narrowed read of a nilable local does not keep the other operand's half of the test)"; ok=0; };
  grep -q 'sp_int _t[0-9]* = sp_oint_val(lv_gv, ">"), _t[0-9]*_r = 0LL;' "$tmp/nnr.c" || { echo "infer-test: FAIL (an in-bounds read of an array a write past the end can leave a nil in lost its test)"; ok=0; };
  compile_c test/infer/fetch_block_raise_keeps_element.rb fbr.c || return 1
  for m in 'sp_int sp_At_hash_at(' 'sp_int sp_At_array_at(' 'sp_String \* sp_At_name_at(' 'sp_int sp_At_or_zero(' 'sp_String \* sp_At_env_at('; do
    grep -q "$m" "$tmp/fbr.c" || { echo "infer-test: FAIL (the block of \`fetch(k) { raise ... }\`, which gives no value, boxed the element: $m)"; ok=0; };
  done;
  for m in 'sp_RbVal sp_At_next_at(' 'sp_RbVal sp_At_break_at(' 'sp_RbVal sp_Own_own_at('; do
    grep -q "$m" "$tmp/fbr.c" || { echo "infer-test: FAIL (a fetch whose block gives a value of another kind was typed as the element: $m)"; ok=0; };
  done;
  compile_c test/infer/zip_walk_keeps_numbers.rb zwk.c || return 1
  grep -q 'sp_int sp_dot(' "$tmp/zwk.c" && grep -q 'sp_int sp_same(' "$tmp/zwk.c" && grep -q 'sp_int sp_Vec__star(' "$tmp/zwk.c" && ! grep -q 'sp_IntArray_box_elem' "$tmp/zwk.c" || { echo "infer-test: FAIL (\`a.zip(b).sum { |x, y| ... }\` over two Arrays of numbers built its pairs)"; ok=0; };
  compile_c test/zip_walk.rb zwa.c || return 1
  [ "$(grep -cE '^ *sp_int lv___zw_[A-Za-z0-9_]*_i = 0;' "$tmp/zwa.c")" -eq 22 ] || { echo "infer-test: FAIL (the number of calls in test/zip_walk.rb that walk their Arrays by index is no longer 22)"; ok=0; };
  for t in each own hidden enumerable prepend; do
    compile_c test/zip_walk_$t.rb zwg.c || return 1
    ! grep -q 'lv___zw_' "$tmp/zwg.c" || { echo "infer-test: FAIL (test/zip_walk_$t.rb walks by index past a method the program gives a builtin)"; ok=0; };
  done
  compile_c test/infer/nil_narrowing_operands.rb nno.c
  grep -q 'lv_s = (lv_a.v > 1LL);' "$tmp/nno.c" || { echo "infer-test: FAIL (a local an Integer operator took still tests for nil)"; ok=0; };
  grep -q 'sp_int _t[0-9]* = sp_oint_val(lv_b, ">"), _t[0-9]*_r = 1LL;' "$tmp/nno.c" || { echo "infer-test: FAIL (a local after == lost its nil test)"; ok=0; };
  compile_c test/nil_narrowing_operands_unrelated_reopen.rb nur.c
  grep -q '^ *sp_int lv_B[0-9]*_[A-Za-z0-9_]*fill_[0-9]*_k = 0;' "$tmp/nur.c" || { echo "infer-test: FAIL (a reopened Kernel, Object, Integer or NilClass that holds no operator kept the nil test of a number an operator took)"; ok=0; };
  compile_c test/nil_narrowing_operands_top_level_coerce.rb ntc.c
  grep -q '^ *sp_oint lv_B[0-9]*_[A-Za-z0-9_]*fill_[0-9]*_k = ' "$tmp/ntc.c" || { echo "infer-test: FAIL (an operator proved a number non-nil where a top-level coerce may take the nil)"; ok=0; };
  compile_c test/nil_narrowing_operands_block_include.rb nbi.c
  grep -q '^ *sp_oint lv_B[0-9]*_[A-Za-z0-9_]*fill_[0-9]*_k = ' "$tmp/nbi.c" || { echo "infer-test: FAIL (an operator proved a number non-nil where a module included in a block answers it for nil)"; ok=0; };
  compile_c test/const_early_builtin_new_names.rb cen.c
  grep -q 'cst_[A-Za-z0-9_]*STRIDE' "$tmp/cen.c" && ! grep -q 'STRIDE__set' "$tmp/cen.c" || { echo "infer-test: FAIL (a def of a new name in a builtin made later constants test whether they are assigned)"; ok=0; };
  compile_c test/const_early_singleton_def_on_path.rb ces.c
  grep -q 'cst_[A-Za-z0-9_]*CESP_K' "$tmp/ces.c" && ! grep -q 'CESP_K__set' "$tmp/ces.c" || { echo "infer-test: FAIL (a def on a path of the program's own classes made later constants test whether they are assigned)"; ok=0; };
  compile_c test/singleton_def_leaves_nested_array_typed.rb sna.c
  assert_struct Grid sna.c 'sp_PtrArray * iv_rows;' "a def on the class Array boxed the rows of a nested array"
  compile_c test/gc_root_hoisted_arg_once.rb rha.c
  awk '/ sp_make_tree\(sp_int lv_depth\) \{/,/^}/' "$tmp/rha.c" > "$tmp/rha_mt.c";
  grep -q 'sp_make_tree(' "$tmp/rha_mt.c" && ! grep -Eq '_gcf\.v\[[0-9]+\] = _gcf\.v\[[0-9]+\];|_t[0-9]+ = _t[0-9]+;' "$tmp/rha_mt.c" || { echo "infer-test: FAIL (an argument the call hoisted into a rooted temp is copied into a second rooted one)"; ok=0; };
  "$SPINEL" test/builtin_prepended_initialize_defaults.rb -c --no-line-map --no-root-frame -o "$tmp/preres.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (builtin_prepended_initialize_defaults: -c)"; ok=0; };
  grep -q 'sp_poly_replace_any(' "$tmp/preres.c" && ! grep -Eq 'sp_PolyArray \* *_t[0-9]+ = _t[0-9]+; SP_GC_ROOT\(' "$tmp/preres.c" || { echo "infer-test: FAIL (nil dispatch copied an already rooted Array.new result)"; ok=0; };
  compile_c test/block_on_user_call_receiver_once.rb bur.c
  n=$(grep -Ec '^static .* _proc_[A-Za-z0-9_]+\(.*\{$' "$tmp/bur.c"); [ "$n" -eq 2 ] || { echo "infer-test: FAIL (a block on a call-valued receiver of a user class left a dead copy of its proc: $n proc functions, want 2)"; ok=0; };
  compile_c test/poll_dynamic_call_reacher.rb pdc.c
  awk '/^[a-z].* sp_Device_peek\(.*\{$/,/^}/' "$tmp/pdc.c" | grep -q 'sp_sig_poll_raise()' && awk '/^[a-z].* sp_Bus_sum\(.*\{$/,/^}/' "$tmp/pdc.c" | grep -q 'sp_sig_poll_raise()' || { echo "infer-test: FAIL (a method making a proc's call, or the caller of a yielder making one, does not poll at its entry)"; ok=0; };
  awk '/^[a-z].* sp_Bus_read\(.*\{$/,/^}/' "$tmp/pdc.c" | grep -q 'sp_sig_poll_raise()' && { echo "infer-test: FAIL (a method that only reaches a proc's call polls at its entry)"; ok=0; };
  compile_c test/included_hook_copy_calls_class_method.rb ihc.c
  ! grep -q '_s_record_entry(' "$tmp/ihc.c" && grep -q 'sp_Order_s_record(sp_sym lv_event)' "$tmp/ihc.c" || { echo "infer-test: FAIL (a call in a method an include copied away made a version entry that no copy calls, and widened the method it arms)"; ok=0; };
  if [ "$FFI_AVAILABLE" = yes ]; then
    "$SPINEL" --dump-repr packages/fiddle/test/fiddle_importer.rb > "$tmp/fi.repr" 2>/dev/null || { echo "infer-test: FAIL (fiddle_importer)"; ok=0; };
    for cls in Importer LibC Bad; do
      grep -Fq "ivar $cls @func_map: ptr ty=str_poly_hash" "$tmp/fi.repr" || { echo "infer-test: FAIL (Fiddle $cls function table lost its String-keyed Hash)"; ok=0; };
    done;
    grep -Fq 'local LibC.__ffi_call(extend) fns: ptr ty=str_poly_hash' "$tmp/fi.repr" || { echo "infer-test: FAIL (Fiddle function-table read became boxed)"; ok=0; };
    "$SPINEL" packages/ffi/test/ffi_pointer_address_word.rb -c --no-line-map -o "$tmp/paw.c" >/dev/null 2>&1 || { echo "infer-test: FAIL (ffi_pointer_address_word: -c)"; ok=0; };
    assert_struct AbstractMemory paw.c 'sp_int iv_address;' "ffi_pointer_address_word: an FFI pointer's address became a box"
    if [ -f "$RBS_INC/rbs/parser.h" ]; then
    grep -qE '^static inline SP_ALWAYS_INLINE sp_int sp_Addr_s_at\(sp_Pointer \* lv_ptr, sp_int lv_off\);$' "$tmp/paw.c" || { echo "infer-test: FAIL (ffi_pointer_address_word: an FFI pointer's address became a box, so a method declared to answer an Integer from it answers one)"; ok=0; };
    else echo "infer-test: ffi_pointer_address_word signature skipped (no rbs parser)"; fi;
  fi;
  compile_c test/object_array_sort_by.rb oas.c
  assert_struct Store oas.c 'sp_PtrArray * iv_items;' "a sort_by or a sort with a comparator kept an Array of one class boxed"
  compile_c test/bignum_bit_length_direct.rb bbl.c
  grep -q 'sp_bigint_bit_length(' "$tmp/bbl.c" && ! grep -q '__int_bit_length__[0-9]*(sp_Bigint \*' "$tmp/bbl.c" || { echo "infer-test: FAIL (bit_length of a Bignum shifts the receiver in builtins/integer.rb's loop)"; ok=0; };
  "$SPINEL" test/infer/ie_class_value_mixed_forward_order.rb --emit-types -o "$tmp/iemf.json" >/dev/null 2>&1 || { echo "infer-test: FAIL (ie_class_value_mixed_forward_order: --emit-types)"; ok=0; };
  grep -q '"line":16,.*"kind":"SelfNode","type":"class","rbs":"Module"' "$tmp/iemf.json" && grep -q '"line":31,.*"kind":"SelfNode","type":"class","rbs":"Module"' "$tmp/iemf.json" || { echo "infer-test: FAIL (ie_class_value_target stopped before class-forward candidate after conflicting object targets)"; ok=0; };
  for t in object_array_seed_alias_ewi object_array_seed_alias_each; do
    "$SPINEL" test/$t.rb -c --no-line-map -o "$tmp/oasa.c" >/dev/null 2>&1 || { echo "infer-test: FAIL ($t: -c)"; ok=0; continue; };
    grep -qE '^static [^(]*sp_FloatArray \* sp_Member_fit\(' "$tmp/oasa.c" || { echo "infer-test: FAIL ($t: an Array of objects from Array.new(0) { C.new } grouped with a Float Array its block reads boxed that Float Array)"; ok=0; };
  done;
  compile_c test/float_table_row_alias_opassign.rb ftra.c
  grep -qE '^static [^(]*sp_PtrArray \* sp_build\(' "$tmp/ftra.c" && grep -qE '^static [^(]*sp_float sp_total\(sp_PtrArray \*' "$tmp/ftra.c" || { echo "infer-test: FAIL (float_table_row_alias_opassign: row = t[i] beside an op-assign through each's row grouped the table with its rows and boxed both)"; ok=0; };
  compile_c test/int_table_row_alias_opassign.rb itra.c
  grep -qE '^static [^(]*sp_int sp_widths\(sp_PtrArray \*' "$tmp/itra.c" || { echo "infer-test: FAIL (int_table_row_alias_opassign: a top-level table read as the general Array decided the table's site kind and boxed it with its rows)"; ok=0; };
  "$SPINEL" --dump-repr test/infer/symbol_may_nil.rb > "$tmp/smn.repr" 2>/dev/null || { echo "infer-test: FAIL (symbol_may_nil: --dump-repr)"; ok=0; };
  grep -Fqx 'ivar SymBox @s: scalar ty=symbol may_nil' "$tmp/smn.repr" &&
  grep -Fqx 'ivar SymBox @t: scalar ty=symbol' "$tmp/smn.repr" &&
  grep -Fqx 'local sym_maybe_nil s: scalar ty=symbol may_nil' "$tmp/smn.repr" &&
  grep -Fqx 'local sym_maybe_nil x: scalar ty=symbol may_nil' "$tmp/smn.repr" &&
  grep -Fqx 'local sym_maybe_nil_calls s: scalar ty=symbol may_nil' "$tmp/smn.repr" &&
  grep -Fqx 'local sym_maybe_nil_calls y: scalar ty=symbol may_nil' "$tmp/smn.repr" &&
  grep -Fqx 'local sym_maybe_nil_calls z: scalar ty=symbol may_nil' "$tmp/smn.repr" &&
  grep -Fqx 'local sym_never_nil s: scalar ty=symbol' "$tmp/smn.repr" &&
  grep -Fqx 'local sym_never_nil x: scalar ty=symbol' "$tmp/smn.repr" &&
  grep -Fqx 'local sym_never_nil y: scalar ty=symbol' "$tmp/smn.repr" || { echo "infer-test: FAIL (symbol_may_nil: Repr.may_nil missed nilable Symbol or over-marked definite Symbol)"; ok=0; };
  compile_c test/oa_elem_call_on_narrowed_slot.rb oec.c
  [ "$(grep -c 'sp_PtrArray \* lv_bt = ' "$tmp/oec.c")" = 4 ] && grep -q 'sp_Store_sum(sp_Store \*self, sp_IOBuffer \* lv_buf' "$tmp/oec.c" || { echo "infer-test: FAIL (oa_elem_call_on_narrowed_slot: an Array of what a method answers on an element of a one-class Array stayed boxed)"; ok=0; };
  compile_c test/oa_elem_call_beside_open_box.rb oeb.c
  grep -q 'sp_PolyArray \* lv_bt = ' "$tmp/oeb.c" || { echo "infer-test: FAIL (oa_elem_call_beside_open_box: a call's class narrowed an Array beside a box its facts leave open)"; ok=0; };
  compile_c test/infer/complex_check_float_sqrt.rb ccf.c
  ! grep -qE 'sp_poly_math_sqrt\(|sp_poly_fdiv_v\(' "$tmp/ccf.c" && [ "$(grep -c 'sp_float_opt_to_s(' "$tmp/ccf.c")" -ge 2 ] || { echo "infer-test: FAIL (complex_check_float_sqrt: Integer exponents, a modular pow or Integer#fdiv's is_a?(Complex) arm counted as making a Complex, so a boxed Math.sqrt or fdiv stayed boxed)"; ok=0; };
  compile_c test/infer/complex_check_pow_spread.rb ccp.c
  grep -q 'sp_poly_math_sqrt(' "$tmp/ccp.c" || { echo "infer-test: FAIL (complex_check_pow_spread: pow(0.5, *spread) read as a modular pow made no Complex, so a boxed Math.sqrt answered a Float)"; ok=0; };
  for f in packages/openssl/test/ffi_offload_with_openssl_*.rb; do
    "$SPINEL" "$f" -c --no-line-map -o "$tmp/oso.c" >/dev/null 2>&1 || { echo "infer-test: FAIL ($f: -c)"; ok=0; continue; };
    want=0; case "$f" in *_set_params.rb) want=1;; esac;
    got=0; grep -qE 'sp_ssl_set_(alpn|sni|verify)_dispatcher\(&' "$tmp/oso.c" && got=1;
    [ $got = $want ] || { echo "infer-test: FAIL ($f: a call registering an OpenSSL callback is written: $got, want $want. The callback is package_only, so a setter reached by mistake no longer refuses the test's offload: true)"; ok=0; };
  done;
  compile_c test/infer/or_raise_keeps_left.rb ork.c || return 1
  for m in 'sp_int sp_At_at(' 'sp_String \* sp_Named_at(' 'sp_Conn \* sp_Pool_conn(' 'sp_int sp_Chain_at('; do
    grep -q "$m" "$tmp/ork.c" || { echo "infer-test: FAIL (the right side of \`v || raise(...)\`, which gives no value, boxed it: $m)"; ok=0; };
  done;
  grep -q 'sp_RbVal sp_Own_at(' "$tmp/ork.c" || { echo "infer-test: FAIL (a raise the class defines was taken for Kernel's, which gives no value)"; ok=0; };
  compile_c test/infer/or_write_raise_keeps_slot.rb owk.c || return 1
  for m in 'sp_oint sp_Reg_local_at(' 'sp_int sp_Reg_ivar_at(' 'sp_int sp_Reg_hash_at(' 'sp_int sp_Reg_elem_at(' 'sp_int sp_Reg_attr_at('; do
    grep -q "$m" "$tmp/owk.c" || { echo "infer-test: FAIL (the right side of \`x ||= raise(...)\`, which is never written, boxed the slot: $m)"; ok=0; };
  done;
  grep -q 'sp_RbVal sp_Own_own_at(' "$tmp/owk.c" || { echo "infer-test: FAIL (a raise the class defines was taken for Kernel's, and its value not written)"; ok=0; };
}

# Unified atomic-mkdir bounded worker pool.
# Each queued task runs in its own isolated `$tmp` directory with output
# captured to `$pool/j_$i.out`, printed in deterministic order after all
# workers complete.
# Return all live (non-zombie) descendants of one or more root PIDs.
# Returns non-zero if `ps` fails so callers can fall back to direct signalling.
descendants_of() {
  _ps_out=$(ps -A -o pid= -o ppid= -o stat= 2>/dev/null) || return 1
  printf '%s\n' "$_ps_out" | awk -v roots="$*" '
    BEGIN { nr = split(roots, r, " ") }
    { c[$2] = c[$2] " " $1; st[$1] = $3 }
    function walk(x,  a, n, i, k) {
      n = split(c[x], a, " ")
      for (i = 1; i <= n; i++) {
        k = a[i]
        if (k != "" && !seen[k]++) {
          if (substr(st[k], 1, 1) != "Z") print k
          walk(k)
        }
      }
    }
    END { for (i = 1; i <= nr; i++) if (r[i] != "") walk(r[i]) }'
}

# Filter a list of PIDs down to unique, currently live (non-zombie) PIDs.
# Falls back to `kill -0` per PID if `ps` is unavailable or fails.
live_pids() {
  [ "$#" -gt 0 ] || return 0
  if _ps_out=$(ps -A -o pid= -o stat= 2>/dev/null); then
    printf '%s\n' "$_ps_out" | awk -v want="$*" '
      BEGIN { n = split(want, a, " "); for (i = 1; i <= n; i++) if (a[i] != "") w[a[i]] = 1 }
      ($1 in w) && substr($2, 1, 1) != "Z" && !seen[$1]++ { print $1 }'
    return 0
  fi
  for _p in "$@"; do
    kill -0 "$_p" 2>/dev/null && printf '%s\n' "$_p"
  done | awk '!seen[$1]++'
}

# Terminate one or more root PIDs and all of their descendants.
# Stops the discovered tree until no new descendants appear (closing the
# snapshot-to-TERM fork window), sends TERM+CONT, waits briefly, and escalates
# remaining PIDs to SIGKILL. Returns non-zero if any tracked process remains
# alive or if descendant discovery (`ps`) fails so callers retain scratch state.
kill_tree() {
  _roots="$*"
  [ -n "$_roots" ] || return 0
  _all=$(live_pids $_roots)
  [ -n "$_all" ] || return 0
  _ps_failed=0
  _stopped=0
  if _kids=$(descendants_of $_roots); then
    _all=$(live_pids $_all $_kids)
    if [ -n "$_all" ]; then
      kill -STOP $_all 2>/dev/null || :
      _stopped=1
      _rounds=0
      while [ "$_rounds" -lt 10 ]; do
        if ! _more=$(descendants_of $_roots); then
          _ps_failed=1
          break
        fi
        _next=$(live_pids $_all $_more)
        [ "$_next" = "$_all" ] && break
        kill -STOP $_next 2>/dev/null || :
        _all="$_next"
        _rounds=$((_rounds + 1))
      done
    fi
  else
    _ps_failed=1
  fi
  kill -TERM $_all 2>/dev/null || :
  [ "$_stopped" -eq 1 ] && kill -CONT $_all 2>/dev/null || :
  _tries=0
  while [ "$_tries" -lt 20 ]; do
    if ! _kids=$(descendants_of $_roots 2>/dev/null); then
      _ps_failed=1
      _kids=
    fi
    _all=$(live_pids $_all $_kids)
    [ -n "$_all" ] || break
    [ -n "$_kids" ] && kill -TERM $_kids 2>/dev/null || :
    _tries=$((_tries + 1))
    sleep 0.1 2>/dev/null || sleep 1
  done
  if [ -n "$_all" ]; then
    if ! _kids=$(descendants_of $_roots 2>/dev/null); then
      _ps_failed=1
      _kids=
    fi
    _all=$(live_pids $_all $_kids)
    if [ -n "$_all" ]; then
      kill -KILL $_all 2>/dev/null || :
      _tries=0
      while [ "$_tries" -lt 20 ]; do
        if ! _kids=$(descendants_of $_roots 2>/dev/null); then
          _ps_failed=1
          _kids=
        fi
        _all=$(live_pids $_all $_kids)
        [ -n "$_all" ] || break
        kill -KILL $_all 2>/dev/null || :
        _tries=$((_tries + 1))
        sleep 0.1 2>/dev/null || sleep 1
      done
    fi
  fi
  [ -z "$_all" ] && [ "$_ps_failed" -eq 0 ]
}

run_pool() {
  if [ "$#" -eq 0 ]; then
    echo "infer-test: FAIL (no tasks queued)" >&2
    return 1
  fi
  pool=$(mktemp -d "${TMPBASE}/spinel-infer.XXXXXX") || return 1
  worker_pids=
  cleanup_pool() {
    if [ -n "$worker_pids" ]; then
      if ! kill_tree $worker_pids; then
        echo "infer-test: FAIL (processes still running or unverifiable; scratch kept at $pool)" >&2
        return 1
      fi
      wait $worker_pids 2>/dev/null || :
    fi
    rm -rf "$pool"
  }
  trap 'cleanup_pool' EXIT
  trap 'cleanup_pool; trap - EXIT; exit 130' INT
  trap 'cleanup_pool; trap - EXIT; exit 143' TERM

  njobs=0
  for _spec in "$@"; do
    njobs=$((njobs + 1))
    if ! printf '%s\n' "$_spec" > "$pool/spec_$njobs"; then
      echo "infer-test: FAIL (could not write task spec $njobs)" >&2
      return 1
    fi
  done

  w=0
  while [ "$w" -lt "$JOBS" ] && [ "$w" -lt "$njobs" ]; do
    w=$((w + 1))
    (
      child_pid=
      trap '[ -n "$child_pid" ] && { kill_tree "$child_pid"; wait "$child_pid" 2>/dev/null || :; }; exit 143' TERM
      trap '[ -n "$child_pid" ] && { kill_tree "$child_pid"; wait "$child_pid" 2>/dev/null || :; }; exit 130' INT
      i=1
      while [ "$i" -le "$njobs" ]; do
        # (one worker creates the file: some mkdirs, uutils' for one, tell several callers at once that they made it)
        if ( set -C; : > "$pool/claim_$i" ) 2>/dev/null; then
          if ! IFS= read -r _spec < "$pool/spec_$i"; then
            _spec=
          fi
          (
            tmp="$pool/j_$i"
            mkdir -p "$tmp" || exit 1
            ok=1
            case "$_spec" in
              fn:*)
                "${_spec#fn:}" || ok=0
                ;;
              rb:*)
                run_fixture "${_spec#rb:}" || ok=0
                ;;
              *)
                echo "infer-test: FAIL (invalid or unreadable task spec: '$_spec')"
                ok=0
                ;;
            esac
            rm -rf "$tmp"
            [ "$ok" -eq 1 ]
          ) >"$pool/j_$i.out" 2>&1 &
          child_pid=$!
          if wait "$child_pid"; then
            : >"$pool/j_$i.ok"
          else
            : >"$pool/j_$i.fail"
          fi
          child_pid=
        fi
        i=$((i + 1))
      done
    ) &
    worker_pids="$worker_pids $!"
  done

  wait $worker_pids
  worker_pids=

  rc=0
  i=1
  while [ "$i" -le "$njobs" ]; do
    [ -s "$pool/j_$i.out" ] && cat "$pool/j_$i.out"
    if [ ! -f "$pool/j_$i.ok" ]; then
      [ -f "$pool/j_$i.fail" ] || echo "infer-test: FAIL (task $i did not complete)"
      rc=1
    fi
    i=$((i + 1))
  done

  rm -rf "$pool"
  trap - EXIT INT TERM
  return "$rc"
}

run_part_chunks() {
  _n=$1; shift
  if run_pool "$@"; then
    echo "infer-test: pass ($_n of 3)"
  else
    return 1
  fi
}

case "${1:-all}" in
  run)
    set --
    for _f in test/infer/*.rb; do
      [ -f "$_f" ] || continue
      set -- "$@" "rb:$_f"
    done
    run_pool "$@"
    ;;
  1) run_part_chunks 1 fn:part_1a fn:part_1b fn:part_1c ;;
  2) run_part_chunks 2 fn:part_2a fn:part_2b fn:part_2c ;;
  3) run_part_chunks 3 fn:part_3a fn:part_3b fn:part_3c ;;
  all)
    # Queue the nine assertion chunks first so they start immediately alongside
    # test/infer/*.rb fixtures within the single JOBS-bounded worker pool.
    set -- fn:part_1a fn:part_1b fn:part_1c \
           fn:part_2a fn:part_2b fn:part_2c \
           fn:part_3a fn:part_3b fn:part_3c
    _nfix=0
    for _f in test/infer/*.rb; do
      [ -f "$_f" ] || continue
      set -- "$@" "rb:$_f"
      _nfix=$((_nfix + 1))
    done
    if [ "$_nfix" -eq 0 ]; then
      echo "infer-test: FAIL (no test/infer/*.rb fixtures found)" >&2
      exit 1
    fi
    if run_pool "$@"; then
      echo "infer-test: pass (1 of 3)"
      echo "infer-test: pass (2 of 3)"
      echo "infer-test: pass (3 of 3)"
    else
      exit 1
    fi
    ;;
  *)
    echo "usage: $0 [all|run|1|2|3]" >&2
    exit 2
    ;;
esac
