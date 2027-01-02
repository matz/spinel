# Where a change goes

Each decision the compiler makes about a program has one home: a layer that
decides it once, in the analysis and representation layer, and that the
emitters read (#7100, #8328). A fix that does not know those homes tends to
land as a special case at one call site: a name test in one emitter, a fact
re-derived where it is needed, a layout read off a type. It answers the
program that found the bug and leaves the next one wrong, and review sends
it back. This page lists the layers, the question each one answers, its
entry points, and how the old way looks in a diff.

Three rules follow from it:

1. **Put a fact in the layer that owns it.** Find the layer in the table
   below before writing code, and make the fix there.
2. **Convert old-style code on the lines you touch.** A line the change
   edits anyway asks the layer, not the old test beside it.
3. **When the right layer lacks the fact, add it there.** Extend the row,
   the plan or the predicate rather than special-casing one call site. A
   fact that needs new analysis is its own change, made first.

## The layers

| A change answers...                                                                                               | Layer                                              | Entry points                                                                                                                                                | The old way, in a diff                                                                                                                                                                                                                                                                                                 |
| ----------------------------------------------------------------------------------------------------------------- | -------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| what a builtin call answers, its arity, its block form, how it is emitted                                         | builtin-op rows                                    | `builtin_ops.c:bop_find`, `bop_find_arg`, `bop_result_args`; inference `analyze_infer.c:an_bop_find`, `an_bop_result`; emission `codegen_ops.c`; Kernel's hand-lowered functions are rows of a second table, `bop_kernel_fn_named`, `bop_kernel_fn` (it joins `bop_rows` when the dispatch default renders it), rendered by `codegen_ops.c:emit_kernel_fn` at stages 0-4 of the emission chain (arms, flow, raise, Complex/Rational, require)             | an `sp_streq(name, ...)` arm in inference or an emitter that a row could state; inference computing a result beside the row it found                                                                                                                                                                                   |
| which of its values a builtin call answers, and where its arguments end up                                        | builtin-op share rows                              | `builtin_ops.c:bop_share` (`BSH_*`)                                                                                                                         | a name test for a builtin's keep-or-answer contract inside a walk                                                                                                                                                                                                                                                      |
| whether a builtin call may answer nil, keeps nil elements, or runs a runtime callback                             | builtin-op nil metadata                            | `builtin_ops.c:bop_nil_kind`, `bop_elem_nil_kind`, `bop_runtime_callback` (`BOPF_MAY_NIL`, `BOPF_TAKEN_NIL`, `BOPF_KEEP_ELEMS`, `BOPF_ELEM_NIL`)             | a hardcoded method-name list in `analyze_nil.c` for nullable builtin calls, Array element-nilness propagation, or unseen runtime callbacks                                                                                                                                                                             |
| which user method a call reaches, its refusal, its poly dispatch, its nil test                                    | the call plan                                      | `call_plan.c:cplan_user`, `cplan_user_in`, `cplan_refuse`, `cplan_poly_arms`, `cplan_targets`, `cplan_nil`; `codegen_util.c:refuse_from_plan`               | a read of the method tables (`comp_method_in_chain`, `comp_reader_in_chain` and the like) outside `call_target` in a pass or an emitter; method-chain resolution or rebuilt dispatch arms in an emitter; a refusal keyed on a name alone; a nil test written by an emitter                                             |
| where a definition, constant write, class body or require stands in load order, and whether it has run at a point | the load record                                    | `analyze_elab.c:elab_point_of`, `elab_order`, `elab_const_at`, `elab_written_before`, `elab_method_at`                                                      | an order read from node ids; a walk over every write of a name to decide whether one ran first; a write in a branch taken as sure; `ELAB_UNKNOWN` read as no                                                                                                                                                           |
| which version of a method a call reaches where it runs, and how a pass that appends or edits nodes asks it        | `call_target` and the call plan's frame            | `call_plan.c:call_target`; `analyze_elab.c:elab_plan_enter`, `elab_plan_leave`                                                                              | the record's map asked for a call's version per node by a pass that edits between its asks; a method found by name where `call_target` binds the version; a method-table read (`comp_method_in_chain`, `comp_reader_in_chain` and the like) in a pass or an emitter, where `call_target` or `call_attr_target` answers |
| which class side owns a def, attr, visibility, alias, undef or mixin                                              | the registrations from the load record             | `analyze_elab.c:elab_entries`, `elab_class_surface`, `elab_class_mixins`, `elab_class_bodies`, `elab_defines`, `elab_def_applied`                           | a walk over class bodies' statements for a definition form; a shape (a wrapper, a condition's arm) taught to that walk rather than to the record                                                                                                                                                                       |
| what a module method's, or a class's, `super` reaches: the owner after a def at each position                     | the load record                                    | `analyze_elab.c:elab_module_super_owners`, `elab_class_super_owner`; the builtin side `builtin_names.c:builtin_ancestor_at`, `builtin_owns_instance_method` | a scan of every node per forwarder; a name list standing for "a builtin may answer"; a second reading of the class bodies for their mixins and defs                                                                                                                                                                    |
| which classes a value can hold                                                                                    | the class facts                                    | `analyze_cls.c:cls_fact_node`; `compiler.c:comp_poly_candidates_at`                                                                                         | every class that defines the method's name taken as a target                                                                                                                                                                                                                                                           |
| which builtin classes a value can hold, and which of them a boxed send tests                                      | the class facts' builtin part                      | `analyze_cls.c:cls_fact_may_hold_builtin`; `call_plan.c:cplan_send_split_owners`                                                                            | every builtin class that answers the name taken as an owner                                                                                                                                                                                                                                                            |
| whether a scope or protected body may raise or non-locally unwind, and whether a `begin` or rescue modifier elides `setjmp` | the raise facts                                    | `analyze_raise.c:an_raise_facts`, `an_expr_may_raise`, `an_begin_elides_setjmp`, `an_rescue_mod_elides_setjmp`, `an_rescue_elided`    | a `begin` emitter and `is_setjmp_construct` deciding separately whether a handler emits `setjmp`                                                                                                                                                                                                                       |
| which operands of a call, literal or interpolation run code or must be held ahead of a later sibling              | the operand-order record                           | `order_plan.c:op_order_of`, `op_slot_of`, `op_order_visited`, `order_runs_code`, `order_may_drop_state`                                                     | a per-emitter AST walk (`subtree_has_side_effect`, `read_rebound_by`, `subtree_may_reassign_state`) recomputing whether an operand runs code or can be changed by a later operand                                                                                                                                     |
| a String handle from a call or held operand | `Repr` and operand views | `repr_native_call_handle`, `emit_strbuf_handle_of` | reading bytes before a later operand runs |
| layout in codegen: boxed, scalar, sentinel, handle, struct                                                        | `Repr` and the type traits                         | `repr.c:repr_of`, `repr_of_slot`; `holder.c:holder_of_node`; `types.h:ty_traits_of`; `codegen_util.c:emit_coerce`                                           | layout decided from `comp_ntype`; hand-written boxing or nil tests; a cast into a slot instead of `emit_coerce`                                                                                                                                                                                                        |
| where a value comes from, how its parent uses it, a Prism flag; which loop, block, method or rescue a `break`, `next`, `redo`, `retry` or `return` leaves | the value-position walkers and the node predicates | `value_pos.c:for_each_value_position`, `vp_one`, `vp_climb`; the jump fact `vp_each_jump`, `vp_first_jump`, `vp_first_exit`, `vp_jump_leaves`; `node_table.h:nt_paren_single`, `nt_safe_nav` | recursion over `elsif` or `rescue` with a depth limit; `sp_streq(op, "&.")`; a raw flag bit; a walk with its own stop set for a body's jumps |
| a fact about one emission, or one poly arm's state                                                                | views and `ArmCtx`                                 | `codegen_view.c:view_push`, `view_push_repr`, `view_bind`, `view_push_arm`                                                                                  | a node's type, flag or name overwritten and restored around an emitter call; a new `g_*` global                                                                                                                                                                                                                        |
| membership in a family of names                                                                                   | the name predicates                                | `builtin_names.c:is_call_alias`, `is_then_alias`, ...                                                                                                       | the same inline `sp_streq` chain in inference and in codegen                                                                                                                                                                                                                                                           |
| when a pass runs, and what inference reads                                                                        | the phase driver and the counted setters           | `analyze.c:analyze_program`; `comp_set_ntype`, `lv_set_type`, `ivar_set_type`                                                                               | a loop appended to `analyze_program`; a direct write to a table `infer_type` reads                                                                                                                                                                                                                                     |

The load record's rows are described in [load-model.md](load-model.md):
what the record holds, what its answers mean, and what keeps it cheap for
a pass that edits the tree.

Per-subsystem behavioral and representation invariants (String handles,
container coercion, call dispatch, constant fallbacks, comparisons, and
control flow) live in [invariants.md](invariants.md).

Codegen reads decisions, not types. A `comp_ntype` read in an emitter
answers one of two questions, and both have a layer:

- how the value is laid out (boxed, nullable, a handle): `repr_of`;
- what to do with it (this receiver is an Array, so the Array emitter;
  this call reaches that method; this arm is that class): the call plan
  and the builtin-op rows, which hand the emitter the kind, the row and
  the target to switch on.

Reads of the second kind are many today and go as the plan and the rows
take over each emitter. A read stays only where the type is itself the
data, such as a class name in a diagnostic.

## Views

The analysis decides one answer per node: its type, its representation flags,
which method a call reaches. Codegen often emits the same node more than once
under different assumptions: inside each arm of a poly dispatch, where the
receiver is one class; as a temp a receiver was materialized into; with a
flag lifted for one re-entry; as the text of a hoisted argument.

A view says that for one nested emission only. `view_push` (a type),
`view_push_repr` (a representation flag), `view_bind` (the text written for
a node) and `view_push_arm` (a dispatch arm's context) record the previous
answer and install the new one; `view_pop` restores it. Everything that
reads the node in between (`comp_ntype`, `repr_of`, `emit_expr`) sees the
view, and nothing outside it does.

When a comparison delegates to `==`, `view_push_target` selects that
method for the nested call. A delegate keeps the original dispatch,
including any subclass overrides. A replacement such as Hash's `<=>`
asks for the version of `==` live at that call. Dispatch reads
`view_call_name`. The original operator stays on the node, including
when a refusal unwinds the view.

A program method named `at` can keep analysis from lowering Array's
`at` to `[]`. The builtin arm then delegates to `[]` under the same
call view. The written name still identifies the user method and the
error for a receiver without `at`. After the boxed receiver check,
Array takes exactly one integer index. A Range cannot select a slice
and an unrelated user `[]` cannot intercept the read.

They are one stack rather than ad hoc overrides because each of these went
wrong by hand:

- **An early exit leaves the override behind.** A refusal unwinds every
  view, binding and arm context opened since its `view_mark()`
  (`view_unwind`).
- **Nested overrides restore out of order.** A pop out of order is an
  internal error, not a silent wrong answer.
- **A cache keeps a temporary answer.** Anything that memoizes per node
  caches only with no view open, or keys on `view_epoch()`.
- **An override is invisible.** Every one is on the stack, and `repr_of`
  stays a pure read of it, which `--repr-check` relies on.

Use a view when a node needs a different answer during one emission.
Some older paths still edit and
restore the node table. Move those edits to views as the paths change.

## Reading a diff for the old way

A change that does any of these is asking a question one of the layers
already answers, or should:

- a new `comp_ntype` read in codegen, whether it decides layout or which
  emitter, builtin or target runs (a read whose type is the data, such as
  a diagnostic, is fine; say so);
- a call-plan or row change that records a decision for `--plan-check`
  while the emitter beside it still decides on its own;
- an inline `sp_streq(name, "...")` where a row or a predicate fits;
- a renderer that reconstructs a String result from its source slot after a callback;
- a special case keyed on one method name;
- hand recursion over node kinds where a walker exists;
- a fact re-derived at one call site that a layer already answers;
- an order of two nodes read from their ids, or a walk over every write of
  a name to decide whether one ran before a point, where the load record
  answers (`elab_order`, `elab_const_at`, `elab_written_before`);
- a pass that appends or edits nodes and asks the load record between its
  edits: each ask after an edit rebuilds the record's map, which makes the
  pass quadratic in the program (#10422, #10490);
- a list of names, or a walk over class bodies, collected for a fact the
  load record holds (`elab_names_method`, `elab_defines`, `elab_entries`).

## Methods written through typed LIR steps (`--lir`)

With `--lir`, eligible top-level methods and plain user-class instance methods
are lowered to typed SSA steps in basic blocks (`src/lir.h`) before any C is
printed. Every other method goes to the legacy emitters whole, and without
`--lir` every method does.

The LIR core (`src/lir.c`, `src/lir_plan.c`, `src/lir_emit.c`) is strictly
compiler-free: it depends only on `sp_buf.h` and `sp_xalloc.h`, enforced at
build time by linking `make lir-unit-test` without `types.o`, `analyze*.o`, or
`codegen*.o`. The core owns ordering, temporary home assignment, checked GC
root frame placement, and an independent post-collection root verifier
(`lir_check_plan`). It decides nothing about Ruby.

Layer 2 lowering (`src/codegen_lir_lower.{h,c}`) asks every Ruby semantic question of
Layer 1 (`call_plan.h`, `repr.h`, `builtin_ops.h`, `poll_plan.h`, `holder.h`)
without raw Ruby method-name string comparisons and without Layer 1 queries
read only by LIR (`make lir-boundaries-check`). Post-verification opaque compiler text
(frozen String literal handles, integer division raise sites) and `#line`
directives are attached via callbacks only after verification and planning
succeed. `--dump-lir` prints each method's LIR and root frame plan, or why it
was refused.

## Measuring remaining emission work

`make arch-kpi-check` runs in `gate-props` and enforces the 17 bypass and
legacy ceilings in `tools/arch_kpi.baseline`. `make arch-kpi-report` shows
all 20 source counts, their ceilings and the files with the most occurrences,
including the three report-only indicators (`cg_repr_as_ty`, `cg_view_push`
and `cg_view_bind`).
The following counters cover `src/codegen*.c`.

- `cg_settled` counts direct reads through `comp_ntype_settled`.
  `cg_repr_as_ty` counts both the cheap `repr_as_ty` projection and reads
  of the `as_ty` field. Review what the caller does with the type. A
  diagnostic can need the type itself. An emitter choosing a target
  needs a plan.
- `cg_node_create` counts calls that construct, clone or import nodes.
  `cg_node_mut` counts calls to node editing helpers, including both a
  swap and its restore. A shared unwind path can restore several swaps.

The counts measure occurrences in the source. A single occurrence can
run many times or belong to an unused path.

## The verifiers

Each layer has a check that compares what it decided with what the
emitted C does. A change to a layer keeps its check at zero, or lowers
the count it reports.

| Verifier               | What it compares                                                                                                                                                                                                                                                                   | How it runs                                                                                                                                                            |
| ---------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `--plan-check`         | the builtin-op row, the user method and the dispatch arms codegen emitted a call through, against the ones inference answered it with                                                                                                                                              | `tools/plan_check.sh` over the corpus; a conflict fails                                                                                                                |
| `--method-table-check` | each read of the method tables made outside `call_target`, by family (call, implied, presence, super, send, lists, other, pass), and each answer of `call_target` that is the table's last definition for want of a proof (`table <why>`; an unasked one with where its ask comes from, `table unasked:<origin>`)                                          | `make method-table-check`, `tools/method_table_check.sh` over the corpus; a read in any family, a program that fails only under the flag, or a bracket left open fails |
| `--repr-check`         | codegen asks `repr_of` of every node it emits; the C must not change                                                                                                                                                                                                               | `make repr-check-test`                                                                                                                                                 |
| `--check-traits`       | every column of the type traits table, rendered from the function it summarizes                                                                                                                                                                                                    | `make traits-check-test`                                                                                                                                               |
| `--check-stores`       | each value written raw into a C slot of another C type                                                                                                                                                                                                                             | `make check-stores-test`                                                                                                                                               |
| value edges            | the generated table of how each node kind's parent uses its value, against its source                                                                                                                                                                                              | `make value-edges-check`                                                                                                                                               |
| counted setters        | the tables `infer_type` reads are written only through their setters                                                                                                                                                                                                               | `make ty-setter-check`                                                                                                                                                 |
| `SPINEL_ELAB_CHECK=1`  | the load record's order against `prog_order` and `prog_sort`, the map and the record the walk made against ones made after it, class headers, def owners, the class tables against the record's surface, and each call's version in the call plan's frame against the map as it is | set on any compile: `spinel-elab-check:` lines on stderr, each family's counts last                                                                                    |
| `SPINEL_ELAB_MOVE=1`   | the call plan's frame moves its parent map at every node it places; a question may hold the map across a placement, so the ones it moved from must stay readable until the frame ends                                                                                              | `make elab-move-san-test`: its programs compiled by `build/spinel-san`, failing on a sanitizer report                                                                  |
| LIR core unit tests    | the compiler-free LIR representation, verifier, simplifier, planner, checked frame placement, independent root checker, and C printer against valid and deliberately broken graphs                                                                                                 | `make lir-unit-test` (part of `make gate`), linked standalone without compiler objects (includes `nm -u` symbol check)                                                           |
| LIR boundary checks    | the core header air gap, zero raw Ruby method-name string comparisons in `src/codegen_lir_lower.c`, zero LIR-only Layer 1 decisions, and the monotonic C-text rewrite pass ceiling (`cg_text_passes`)                                                                                      | `make lir-boundaries-check` (part of `make gate`)                                                                                                                                |
| `--lir` end-to-end     | `test/lir/*.rb` against CRuby output, exact `.steps` lowered-method lists, `typed-steps` bisect decision logs, both integer-overflow modes, and GC stress                                                                                                                          | `make lir-test` (part of `make gate`)                                                                                                                                            |
| load-graph test        | each test/load_graph program's output, and its `--dump-load-record` against its `.load-record`                                                                                                                                                                                    | `make load-graph-test` (part of `make test`)                                                                                                                           |
| load-record oracle     | the load record's definitions, constant writes, class bodies and mixins against those CRuby's load phase runs, traced                                                                                                                                                              | `ruby tools/load_record_oracle.rb PROGRAM...`                                                                                                                          |
| `SPINEL_TAG_CHECK=1`   | the tags names are made from (comp_node_tag): each parsed node's and each appended node's, after the C is made, against one another; two nodes with one tag would give two values one name                                                                                                 | set on any compile: a `spinel-tag-check:` line with the counts on stderr, and one per tag given twice                                                                 |
| incremental-test       | an incremental build's binary against a from-scratch build's, and the misses of a local edit against a bound                                                                                                                                                                       | `tools/incremental_test.sh` (`make incremental-test`)                                                                                                                  |

The checks report; they do not decide. When a check and the C disagree
and the C is right, the layer's answer is what to fix, so the two agree.
