#!/usr/bin/env bash
# siteless_readers_check.sh -- the static rule beside method_table_check.sh (#10866, step 2, siteless readers): the
# dispatchers and predicates that no call stands behind (the per-class switches of the generated C, the passes'
# surveys of "does any class define X") ask the method tables with no site, through the plan's no-site ask
# (call_target, call_answers and call_attr_target with id -1; CT_SHARED marks the asks of the readers the call sites share; a literal -1 passed as a reader's `site` parameter is the same ask for an implied name: a survey of the program's classes, a table switch or a memo, each with no call behind it), and name no table
# primitive themselves. The dynamic check lists a versioned answer of such an ask as an `unasked` table answer.
#
#   tools/siteless_readers_check.sh
#
# Two directions. Fails, naming file:function:line, when the body of one of the functions below names a primitive of
# the method tables (comp_method_in_chain and its kin, comp_reader_in_chain, comp_main_method, comp_method_index ...).
# And fails, naming file:function, when a function that is not on the list makes a no-site ask for a method scope
# (CT_SHARED, or a literal -1 passed in the position of a parameter named `site` of any function that declares one: cplan_implied_target and the readers that ask it): a new reader of that kind joins the list, so that none drops its reads from --method-table-check
# unseen. The rule checks this named list, not the callees: a helper they call is covered by the dynamic check
# (method_table_check.sh, whose `pass` family counts a read made with no node open).
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT" || exit 2
# Entries added by the S2-ASKS PR, in three groups. The program-level dispatchers, each emitted once per program for
# every class (a switch on the class id): emit_user_coerce_dispatch and emit_obj_succ_dispatch (the numeric hooks),
# emit_cls_answers_dispatch (Struct's members and keyword_init?) and cls_record_obj_fallback (whether Object has a
# method of either name the other class values answer), emit_exc_text_tail (the exception text hooks),
# emit_display_overrides (the object display hooks), emit_obj_to_str_bridge (implicit String conversion),
# emit_exc_reinit_dispatch (the initializer for errors the runtime raises), and user_aset_absent (the `[]=` hook's
# NoMethodError arm for a class with neither `[]=` nor method_missing). No call
# stands behind an arm: the switch is the class's, so its question is the table's with no site, asked for every class
# of the program, as the others of this list are. The readers of the compiler's own synthesized helpers: obj_each_elems_text,
# obj_each_gen_text (its `__to_enum_each`)
# and an_phase_procs, for every class an `__enum_to_a` call may reach (its `each` and `__enum_to_a`), whose call is a
# synthesized node that names no method of the program's. The singleton-override readers (sg_delegate_scope,
# sg_override_ret, sg_override_nullable_rets, sg_override_parent, sg_object_default_ret, sg_body_guards,
# sg_over_builtin, sg_own_respond_to_missing and emit_method's early-call arm): the delegate they build answers a call that runs on an object
# without the override (a dup, or the object before its def ran), after any later redefinition of the parent's method, so
# no point of the load is that call's own; the table's method is the answer until the entries of step 4.
# The stream writer's reader (widen_stream_writer_params): the write of an object stored into
# $stdout or $stderr is reached by every bare puts or print, through the stream, at run time (sp_poly_puts_to and its
# sp_user_write_hook), so its dispatch is one switch for every class, as emit_user_to_io_dispatch's is, and no call
# names `write`; the widening of its parameters takes the same no-site answer, so the arm the switch emits finds the
# slots it hands its boxed arguments to.
# object_cmp_ops_dispatched: whether Object's reopening opens only the comparisons the binop table's Object arms
# dispatch, a survey of the program's Object asked once per program with no call behind it.
# pf_implied_version_wanted: a yielding deconstruct can also run through the program-wide array dispatcher
# (user_deconstruct_scope). Hash patterns call deconstruct_keys at their own site with the requested keys.
# cr_live_reach_as: the liveness survey's reach of the parent method a singleton class's method delegates to, the
# same no-site ask sg_delegate_scope makes (the singleton-override readers above), so that the delegate it names is
# emitted. an_enum_stream_behind is both readers' ask where that parent method is Enumerable's, by its helper;
# an_mixin_behind, by the hidden def that runs the mixin's method.
# root_conv_arm_method: the roots' conversion method (top-level or Object's) an implicit-conversion bridge's arm calls
# for a class whose chain has none, asked once per class of the bridge's switch with no call behind it.
# root_conv_class_arm: the same for the #to_int and #to_path bridges' class arms, a top-level def under a condition among them
# cls_names_itself: whether a class answers a class method `name` of its own, which the runtime's NoMethodError text
# asks wherever the error is raised (sp_class_user_name_fn); no call names it, so the raise sites ask with no site.
# comp_proc_method_redefined: whether the program's own `call`, `[]` or `===` answers on a Proc, a survey the passes and emitters ask
# ahead of any one call (the block splice, a renamed yield, the boxed callable arm).
# desugar_conv_to_hash_question: whether a class may be without its to_hash and what it is asked then, for the question
# Hash#== asks an operand, a survey of the program's classes with no call behind it.
# cycle_size_arm, emit_cycle_size_arm: the size a boxed blockless cycle's is made of (sp_obj_size_hook), one switch for
# every class with Enumerable, asked when the Enumerator's size is; no call names the object's size.
# emit_obj_size_dispatch: the size of an object a chain holds (Enumerator::Chain#size), one switch for every class that
# answers size, asked when the chain's size is; no call names the object's size.
# desugar_conv_method_missing: whether a class with a method_missing defines a conversion (to_int, to_str, ...), its
# respond_to_missing?, or the helper it synthesized in an earlier round, a survey of the program's classes for the
# conversion bridges' switch, which no call names.
# root_display_mi: Object's to_s or inspect for the builtin values that have none of their own, the last arm of the
# boxed display hook (sp_builtin_display), beside builtin_display_mi's arms; no call names the conversion.
# class_or_below_defines: whether a class or one below it has a method of an aliased name, for the Enumerator an alias of
# Enumerable's method makes, a survey of the subclasses with no call behind it.
# class_eq_arm_scope: the scope of a class's own class method `==`, one arm of the boxed class-value equality
# switch (sp_class_eq_dispatch), asked once for every class of the program with no call behind it; no call names the
# class's `==`.
FUNCS="
src/call_plan.c:comp_proc_method_redefined
src/compiler.c:cls_names_itself
src/analyze.c:an_enum_stream_behind
src/analyze.c:an_behind_on
src/analyze.c:an_own_behind
src/analyze_reach.c:cr_live_reach_as
src/analyze_infer.c:class_any_cmethod_eqq
src/analyze_util.c:class_coerce_emittable
src/codegen.c:emit_class_user_dispatch
src/codegen.c:emit_builtin_cls_reopen_display
src/codegen.c:emit_exc_reinit_dispatch
src/codegen.c:emit_struct_default_inspect
src/codegen.c:obj_arm_calls_own_inspect1
src/codegen.c:pp_prints_by_rt
src/codegen.c:user_deconstruct_scope
src/compiler.c:prog_has_cls_user_display
src/analyze_nullable.c:pdn_lookup
src/analyze.c:synth_enum_to_a
src/analyze.c:synth_enum_stream
src/analyze.c:synth_state_dumps
src/analyze.c:synth_struct_each
src/analyze.c:struct_iter_written
src/analyze.c:synth_to_enum_generators
src/analyze.c:class_or_below_defines
src/analyze_method_obj.c:bsu_own_method
src/analyze_method_obj.c:desugar_builtin_method_obj
src/analyze_method_obj.c:bam_desugar_receiverless
src/analyze_method_obj.c:bam_make_kernel_wrapper
src/analyze_desugar.c:desugar_array_at
src/analyze_desugar.c:desugar_array_first_last
src/analyze_desugar.c:range_leaving_walk
src/analyze_desugar.c:desugar_zip_splat_args
src/analyze_desugar_builtins.c:desugar_enum_walk_calls
src/analyze_desugar_builtins.c:enum_walk_mark_sum_steps
src/analyze_desugar_builtins.c:enum_walk_reserves_zip
src/analyze.c:srange_walk_leaves
src/analyze.c:desugar_str_range_methods
src/analyze_desugar.c:desugar_unpack_block
src/analyze_desugar.c:desugar_interp_reopened_to_s
src/analyze_desugar.c:interp_reopened_to_s_owners
src/analyze_desugar.c:desugar_interp_elided_to_s
src/analyze_pass.c:widen_shared_cmp_params
src/analyze_pass.c:boxed_store_hash_subclass_evidence
src/analyze_pass.c:propagate_prep_params
src/codegen.c:class_has_user_binop
src/codegen.c:class_gen_valeq
src/codegen.c:class_eq_arm_scope
src/codegen.c:emit_obj_cmp_dispatch
src/codegen.c:emit_class_cmp_user_dispatch
src/codegen.c:prepare_obj_cmp_dispatch
src/codegen.c:emit_struct_display_decls
src/codegen.c:range_rat_walk_own_def
src/codegen.c:user_aset_scope
src/codegen.c:class_is_hashkey
src/codegen.c:emit_user_to_io_dispatch
src/analyze_pass.c:widen_stream_writer_params
src/codegen.c:class_is_hashonly_key
src/codegen.c:class_is_valuekey
src/codegen.c:emit_user_op_dispatch
src/codegen.c:program_has_user_eql
src/codegen.c:emit_obj_valeq_dispatch
src/codegen.c:emit_obj_hashkey_dispatch
src/codegen.c:emit_obj_inspect_dispatch
src/codegen.c:emit_display_overrides
src/codegen.c:emit_obj_to_str_bridge
src/call_plan.c:root_reopen_defines
src/compiler.c:mixin_answers_first
src/compiler.c:toplevel_mod_method
src/compiler.c:comp_poly_arm_reader_any
src/codegen.c:emit_user_coerce_dispatch
src/codegen.c:emit_obj_succ_dispatch
src/codegen.c:emit_cls_answers_dispatch
src/codegen.c:cls_record_obj_fallback
src/codegen.c:user_aset_absent
src/codegen.c:emit_exc_text_tail
src/codegen.c:sg_delegate_scope
src/codegen_stmt.c:sg_body_guards
src/analyze.c:sg_over_builtin
src/analyze.c:sg_own_respond_to_missing
src/codegen.c:emit_method
src/analyze_pass.c:sg_override_ret
src/analyze_nullable.c:sg_override_nullable_rets
src/analyze_pass.c:sg_override_parent
src/analyze_pass.c:sg_object_default_ret
src/codegen.c:obj_each_elems_text
src/codegen.c:obj_each_gen_text
src/analyze_obj_array.c:oa_copy_name
src/analyze_util.c:builtin_display_mi
src/codegen.c:root_display_mi
src/codegen_call_class.c:emit_refl_im_params
src/analyze_util.c:class_value_bind_call_target
src/call_plan.c:cplan_bind_attr_helper
src/call_plan.c:cplan_to_ary_entries
src/call_plan.c:cplan_value_to_ary
src/codegen.c:emit_kconv_bridge
src/codegen.c:emit_kconv_row
src/codegen_call.c:emit_poly_enum_for
src/analyze.c:an_phase_procs
src/analyze_desugar.c:send_split_by_owner
src/analyze_desugar.c:reduce_sym_split_by_owner
src/analyze_pass.c:bare_call_on_class
src/analyze_desugar.c:dsend_class_aliases
src/analyze_desugar.c:dsend_class_names
src/codegen.c:object_cmp_ops_dispatched
src/codegen.c:cycle_size_arm
src/codegen.c:emit_cycle_size_arm
src/codegen.c:emit_obj_size_dispatch
src/codegen.c:root_conv_arm_method
src/codegen.c:root_conv_class_arm
src/analyze_method_obj.c:desugar_conv_to_hash_question
src/analyze.c:pf_implied_version_wanted
src/analyze_desugar_builtins.c:desugar_quant_callable_pattern
src/analyze_method_obj.c:desugar_conv_method_missing
"
PRIM='comp_(method_in_class|cmethod_in_class|method_in_chain|cmethod_in_chain|self_method_in_chain|method_index|main_method|included_method_index|reader_in_chain|writer_in_chain|is_undeffed_in_chain|method_vis_in_chain)[[:space:]]*([(]|$)'
. "$ROOT/tools/lib_test.sh"
bad=0
sp_check_c_funcs siteless-readers-check "$FUNCS" "$PRIM" || bad=1
# the other direction: every function that asks the plan for a method scope with no site is on the list: by CT_SHARED, or
# structurally, by a literal -1 passed in the position of a parameter named `site` (the reader's site node) of any
# function that declares one (cplan_implied_target, the display and conversion readers, ...)
rbout=$(ruby -Eascii-8bit:ascii-8bit -e '
  files = Dir["src/*.c"].sort
  texts = (files + Dir["src/*.h"]).map { |f| [f, File.read(f)] }
  decl = {}   # name => index of its `site` parameter
  texts.each do |f, t|
    t.scan(/\b(\w+)\s*\(([^()]*\bint\s+site\b[^()]*)\)\s*[;{]/m) do |name, params|
      i = params.split(",").index { |q| q =~ /\bsite\s*\z/ }
      decl[name] = i if i
    end
  end
  call = /\b(#{decl.keys.map { |n| Regexp.escape(n) }.join("|")})\s*\(/
  head = /^[a-zA-Z_][^;=\n]*?(\w+)\(.*$/
  texts.each do |f, t|
    next unless f.end_with?(".c")
    heads = []   # [offset, function] of each definition header, in file order
    t.scan(head) do
      m = $~
      heads << [m.begin(0), m[1]] unless m[0] =~ /\A(typedef|return|else|if|for|while|switch)\b/ || m[0] =~ /;\s*\z/
    end
    t.scan(call) do
      name = $1; at = $~.end(0)
      depth = 0; arg = +""; args = []
      i = at
      while i < t.size
        ch = t[i]
        if ch == "(" then depth += 1; arg << ch
        elsif ch == ")" then break if depth == 0; depth -= 1; arg << ch
        elsif ch == "," && depth == 0 then args << arg; arg = +""
        else arg << ch end
        i += 1
      end
      args << arg
      a = args[decl[name]]
      next unless a && a.gsub(%r{/\*.*?\*/}m, "").strip == "-1"
      cur = heads.reverse.find { |o, _| o < at }
      puts "#{f}:#{cur[1]}" if cur && cur[1] != name
    end
  end
') || { echo "siteless-readers-check: the site-parameter scan failed"; exit 2; }
missing=$(
{
printf "%s\n" "$rbout"
for f in src/*.c; do
  [ "$f" = src/call_plan.c ] && continue
  awk -v f="$f" '
    /^[a-zA-Z_][^;=]*[(]/ && !/^(typedef|return|else|if|for|while|switch|#)/ && !/;[ \t]*$/ { x = $0; sub(/[(].*/, "", x); n = split(x, w, /[ *]+/); fn = w[n] }
    /CT_SHARED/ && fn != "" { print f ":" fn }' "$f"
done
} | sed -e "/^\$/d" | sort -u | while IFS= read -r ent; do
  printf '%s\n' $FUNCS | grep -Fxq -- "$ent" || echo "siteless-readers-check: $ent asks the plan with no site and is not on the readers' list"
done)
if [ -n "$missing" ]; then printf '%s\n' "$missing"; bad=1; fi
[ $bad -eq 0 ] && echo "siteless-readers-check: ok"
exit $bad
