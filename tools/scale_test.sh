#!/bin/sh
# Scaling regression suite (`make scale-test`).
#
# Measures compiler work counts (build/spinel-work) at N and 2N/4N across
# synthetic generators in test/scale/*.sh and asserts every ratio stays below
# its *_LIMIT ceiling. Any limit may be overridden via the environment or
# `make scale-test FOO_LIMIT=...`.

set -u

SPINEL_WORK="${SPINEL_WORK:-build/spinel-work}"
RBS_INC="${RBS_INC:-vendor/rbs/include}"
SPINEL_INT_BITS="${SPINEL_INT_BITS:-64}"
TMPBASE="${TMPDIR:-/tmp}"
TMPBASE="${TMPBASE%/}"

if [ -z "${SPINEL_WORK_RUN:-}" ]; then
  if setarch "$(uname -m)" -R true >/dev/null 2>&1; then
    SPINEL_WORK_RUN="setarch $(uname -m) -R $SPINEL_WORK"
  else
    SPINEL_WORK_RUN="$SPINEL_WORK"
  fi
fi

# The front end's scaling, measured as work rather than time: the counting
# compiler analyzes one generated program at K units and at 4K, and the ratio
# of the two work counts is compared with a limit. A linear front end gives 4;
# a pass that rescans the node table per node, the regression that came back
# four times before anyone profiled it (rubys/roundhouse#72), pushes it well
# past. The count is deterministic, so the test does not depend on the
# machine or its load. The pair is K=100 and K=400: at 25 -> 100 most of
# what is still superlinear is too small to show, and real applications are
# larger than either (rubys in #5035; lobsters is ~78K lines as emitted).
# The limit sits just above today's ratio (4.68, down from 5.61 before the
# #5035 fixes; 5.00 with the class facts; 5.21 since Strings are shared by
# reference, #6765: the share walk, once measured only in a -c leg of its
# own, now runs in every compile and adds about 0.2 at 4x, the next
# superlinear pass to profile). Lower it as the remaining passes are fixed.
: "${SCALE_LIMIT:=5.4}"
# Not a timed test: the #5718 per-hop rescan gave ~450x here, and a work count cannot drift with the machine.
: "${IE_FORWARD_LIMIT:=2.5}"
# The code generator's scaling: the same two programs compiled to C (-c), where
# the leg above stops after the analysis (--emit-rbs), so the count also holds
# every pass the emission runs. gen.sh's C grows linearly (4.03x at 4x the
# program) but the emission's work does not: the emission alone read 13.9x
# and the whole compile 6.39x. Sampled every 4,096 units, about 470M of the
# 1.16G units above 4x were walks of the program repeated per call site or per
# method: singleton_def_of under arity_violation, whose table was cached but
# rebuilt, a walk of the node table, whenever the emission had added a node
# since the last call (401 rebuilds for 1,200 calls at 400 units; it is now
# rebuilt from the declarations alone, which moved this leg's 6.51x to 6.33x),
# fi_fiber_stack_risk under emit_method_signature (now scanning only
# NK_ConstantReadNode and NK_CallNode and cached on Compiler as
# fiber_risk_memo, with method_inline_force fixing its set once per program),
# and scope_has_return's scan of NK_ReturnNode (now cached per scope on
# Compiler as scope_ret_has, keyed on nt_kind_gen(NK_ReturnNode) and the scope
# table). One walk of the node table per emitted method reads 7.66x. The count
# does not see a scan that compares ids before names: scope_is_shadowed's scan
# of every later scope, per class at every poly dispatch, was 11% of gen.sh
# 400's instructions, and answering it from a table (285b5a8ba) moved this leg
# from 6.40x to 6.39x. Dropping the share rule's wait rounds (#10325) cut the
# work at both sizes (100: -7.5%, 400: -5.3%) and so raised the ratio from
# 6.77x to 6.93x before those walks went. Today's ratio is 5.91x (605.2M ->
# 3,576.7M units); the limit sits ~5% above to lock in the improvement.
: "${SCALE_CODEGEN_LIMIT:=6.2}"
# The argument binder's and the block-parameter typing's scaling: the call
# shapes they plan site by site (test/scale/call_shapes.sh), compiled to C at
# N=25 and N=100 units. A buffer method a whole name group defines behind a
# POLY seed, Strings lent to a parameter that appends, poly dispatch with
# arguments that run, splat and keyword plans, yield(*row) into block
# parameters, nullable locals, escaping blocks and writes past an array's
# end: gen.sh has none of them, so a pass that walks the program per call
# site of one costs it nothing. #6135's first an_local_has_alias, a walk of
# the node table per call site of a lent parameter, leaves gen.sh at 6.39x
# and reads 5.40x here (5.20x against 4.32x on its own base); a walk per
# argument the binder runs first reads 4.98x. Today's 4.28x is what is left
# once a diverging yield's typing stopped walking the table per yield (4.55x
# before); the limit sits about 5% above, and the same two walks, put back on
# top of that, read 5.19x and 4.73x. The count sees node accesses and name
# compares, not a pass's scan of its own side table: #6183's handle registry,
# scanned per lookup, took 4,798 steps at N=100 against a billion, which no
# count or clock sees at a test's size.
: "${CALL_SHAPES_LIMIT:=4.5}"
# A String built by a chain of appends and another by a chain of bangs
# (test/scale/str_chain.sh), analyzed at 100 and 400 links. A pass that asks
# infer_type of every node re-inferred the chain below each one, and the
# ratio read 16.04x until an answer could outlive its query (#8852); 4.38x
# since. The limit sits about 5% above. Since --emit-rbs runs the emission
# too (#15070: a program the compile refuses writes no RBS), the count holds
# the C emission's: each link diagnosed the receiver chain below it
# (diagnose_unsupported_call), 7.50x, until a chain walked clean was kept
# (cplan_limits_cleared); 4.17x since.
: "${STR_CHAIN_LIMIT:=4.6}"
# Engine checks a desugar folds by id (test/scale/engine_folds.sh), at 4,000
# and 8,000 checks, each fold retyping nodes in place. The kind index counts
# the ids it copies and merges: moving a retyped node's id by shifting its
# kind's ids, once per node, read 2.50x here; one merge per kind at the next
# ask reads 2.00x.
: "${ENGINE_FOLDS_LIMIT:=2.2}"
# A chain of N methods, each answering one of three calls of the one below,
# and one store into a row of the table read through the top of the chain
# (test/scale/answer_call_chain.sh), compiled to C at N=6 and N=12. The walk
# from the store to the table's literals (container_literals) follows the
# values each method answers; following a call again by every path to it
# tripled the walk per link, 160x here (and a compile of more than a minute
# at N=16). With each call followed once per walk (container_call_seen) the
# ratio is 1.80x.
: "${ANSWER_CALL_CHAIN_LIMIT:=2.0}"
# A class with an each and a map of its own, and a chain of 2N calls with a
# block of those names on an Array (test/scale/block_call_chain.sh), compiled
# to C at N=10 and N=20. Whether a call's block becomes a proc for an override
# further down (a_call_lifts_block) reads the type of the chain below the
# call. Read with no memo, each link read the links below it several times
# over, exponential in the chain's length: N=4 took 2480 times the work of
# N=2, and N=5 more than a minute, so N=20 is compiled under a CPU-time limit
# first. With the answers kept (g_prmemo) the ratio is 2.70x.
: "${BLOCK_CALL_CHAIN_LIMIT:=3.1}"
# A chain of N methods, each answering one of eight calls of the one below,
# down to an object-Array ivar, with a nil push through the top of the chain
# (test/scale/nil_elem_mark_chain.sh), compiled to C at N=4 and N=8. Without
# value-origin deduplication in nf_elem_mark_back, revisiting each call per
# path explodes by 8^N across the depth cap; with vo_walk_run the ratio stays
# linear.
: "${NIL_ELEM_MARK_LIMIT:=2.2}"
# A chain of N methods, each answering one of ten calls of the one below, down
# to `false`, feeding the left operand of `||` under an inline RBS return
# signature (test/scale/seed_value_chain.sh), compiled to C at N=3 and N=6.
# Without VoMemo deduplication in seed_value_only, revisiting each callee per
# path explodes by 10^N across the depth cap; with VoMemo the ratio stays linear.
: "${SEED_VALUE_CHAIN_LIMIT:=2.2}"
# A method whose case expression has N nil arms and one Array arm, assigned
# into a local N times before an element widening store
# (test/scale/method_leaves_alias.sh), compiled to C at N=200 and N=400.
# Without caching per-scope return leaves (comp_method_leaves), every call
# site re-walks the N-arm body and reads 2.97x here; with the cache it reads
# 1.97x. Later passes (an_method_backstops at 2.94x, an_post_fixpoint at
# 3.30x) brought master to 2.29x; cutting an_cls_facts work by ~77-80%
# (619k->143k at N=200, 1.19M->241k at N=400; 1.92x->1.69x) reduces total
# work at both sizes (5.36M->4.88M, 12.27M->11.32M) and nudges the ratio to
# 2.32x.
: "${METHOD_LEAVES_LIMIT:=2.4}"
# K methods on Object, each called from its own reopening of Array
# (test/scale/object_overrides.sh), compiled to C at K=200 and K=400. With a
# walk of the program per Object def and reopening the ratio reads 7.6x; with
# the reopenings indexed once it reads 2.4x.
: "${OBJECT_OVERRIDES_LIMIT:=3.0}"
# A chain of N local reassignments, each selecting the previous local across
# six case arms, down to two lambda literals passed as &p
# (test/scale/proc_reach_dag.sh), compiled to C at N=4 and N=8. Without
# value-origin deduplication in proc_literals_reaching, the work ratio explodes
# past 160x; with vo_walk_run it stays linear.
: "${PROC_REACH_DAG_LIMIT:=2.2}"
# A chain of N methods, each answering one of sixteen calls of the one below,
# down to a boxed Array[Integer] / Integer union under an inline Array[Integer]
# return signature (test/scale/arr_box_seed_dag.sh), compiled to C at N=2 and
# N=4. Without VoWalk memoization in arr_box_other_form, revisiting each callee
# per path explodes by 16^N across the depth cap; with vo_walk_run the ratio
# stays linear.
: "${ARR_BOX_SEED_DAG_LIMIT:=2.2}"
# A chain of N methods, each answering one of sixteen calls of the one below,
# down to a non-nil Integer Array literal (test/scale/nullable_elem_dag.sh),
# compiled to C at N=2 and N=4. Without VoWalk memoization in
# nullable_int_elem_expr, revisiting each callee per path explodes by 16^N
# across the depth cap; with vo_walk_run the ratio stays linear.
: "${NULLABLE_ELEM_DAG_LIMIT:=2.3}"
# A chain of N methods, each answering one of sixteen calls of the one below,
# down to an Integer Array literal pushed with a String
# (test/scale/src_walk_dag.sh), compiled to C at N=2 and N=4. Without VoMemo
# deduplication in SrcWalk, array_src_walk revisits each callee 16^N times in
# check and apply passes; with VoMemo the ratio stays linear.
: "${SRC_WALK_DAG_LIMIT:=2.2}"
# N copies of a chain of container reads ending in a send of the last
# (test/scale/send_container_chain.sh), compiled at N=12 and N=24. The search
# for a computed name (container_read_holds_computed_at) met each container
# again by every write of the local that reads it: 13 s at 20 copies, 192 s at
# 30. With each container searched once per query (g_crh_seen) the work is
# linear in the copies.
: "${SEND_CONTAINER_CHAIN_LIMIT:=2.6}"
# N distinct chains of container reads and N sends through copies of one chain
# (test/scale/send_container_fanout.sh), compiled at N=50 and N=100. Each send
# searched every container and each search walked every write, so the compile
# grew as the cube of N (26 s at 100); the answer for a container is kept for
# the pass.
: "${SEND_CONTAINER_FANOUT_LIMIT:=3.0}"
# N receiver uses of a constant that aliases a class, among N classes of other
# code (test/scale/alias_receivers.sh), compiled at 400 and 800 uses. Each use
# asks the load record for the class its node names (const_node_class_index).
# A pass that renamed each use to the class once asked after the previous
# use's rename, which rebuilt the record's point map over the whole program
# each time (799 rebuilds at 800 uses): 2.35x here, against 2.07x for the same
# program with the class named directly.
: "${ALIAS_RECEIVERS_LIMIT:=2.2}"
# The wrappers of boxed Method objects a run-time name asks for (test/scale/boxed_method_wrappers.sh): 58 names, at 50
# and 200 classes. A wrapper is a def, so making one aged the load record and the names a method may take, and the next
# capture read the whole program for both again, and asked every class for its method_missing: 10.5x. Asked once,
# 4.9x; the rest is the dispatch of 58 methods over every class.
: "${BOXED_METHOD_WRAPPERS_LIMIT:=5.4}"
# N `rescue Alias` sites, each with a `raise Alias`, among N classes of other
# code (test/scale/alias_raise_targets.sh), at 400 and 800 sites: the same
# question, asked by the raise and the rescue arm (const_node_match_class).
: "${ALIAS_RAISE_LIMIT:=2.2}"
# N yielding `self.new` calls beside N classes each made with and without a
# block (test/scale/new_block_sites.sh), at 100 and 200: 3.2x, 7.3x where each
# site's ask walked the program's calls again.
: "${NEW_BLOCK_SITES_LIMIT:=4.5}"
# Computed sends nested in each other's arguments (test/scale/nested_sends.sh),
# at 2 and 4 deep: with the argument under each arm of the send, the walks
# met the innermost one once for each way to it, 585x.
: "${NESTED_SENDS_LIMIT:=1.6}"
# Calls of a class's own `map` nested in each other's blocks, on values that may
# be the class or an Array (test/scale/class_value_blocks.sh), at 4 and 8 deep:
# such a call is written for each of the two, its block with it, and calls in a
# copied block go through one helper: 1.71x.
: "${CLASS_VALUE_BLOCKS_LIMIT:=1.9}"
# The same with a splat in each call (test/scale/class_value_splat_blocks.sh): 1.22x.
: "${CLASS_VALUE_SPLAT_BLOCKS_LIMIT:=1.4}"
# Open method histories (test/scale/cond_defs.sh), compiled to C at K=200 and
# K=400: K define_methods under a run-time condition and K defs in one
# iterator's block of one class, and K classes with one of each. Each history
# gets its entry and each version's statement its cell's write; the writes of
# one statement list are placed in one rebuild of it, where one copy of the
# list per write grew as K^2.
: "${COND_DEFS_LIMIT:=2.2}"
# N methods made twice and called after each version, in a class with a
# definer nothing calls (test/scale/uncalled_definer.sh), at N=200 and N=400.
# (Commit c2d3d83d06 reused uda/udb with singleton_defs below, masking this
# leg's own 2.53x ratio until each check ran in isolation.)
: "${UNCALLED_DEFINER_LIMIT:=2.7}"
# `...` forwarders of one name (test/scale/dot_forwarders.sh) in 200 and 400
# classes: each walked the program for the def around each sibling's call,
# 7.4x.
: "${DOT_FORWARDERS_LIMIT:=2.3}"
# The same program at K=800 and K=3200, by the whole compile's work: a
# parent map of the whole program rebuilt per history (nt_parents counts
# its walk) read 13.5x by CPU time, where the program reads 5.8x to 6.7x
# (the rest of the compiler grows faster than linearly in the K classes).
# It was timed until the count saw the walk; a time ratio moved with the
# machine's cores and load (#12183).
: "${COND_DEFS_CPU_LIMIT:=6.5}"
# N classes each unrolling a loop over its own constant list
# (test/scale/table_loop_consts.sh), compiled at N=200 and N=400.
: "${TABLE_LOOP_CONSTS_LIMIT:=2.8}"
# N classes each with a method of one name that asks block_given? and is
# reached by super (test/scale/yield_super_calls.sh), at N=200 and N=400.
: "${YIELD_SUPER_CALLS_LIMIT:=2.6}"
# A Base with N subclasses and 200 methods calling two methods on one of
# them, at N=400 and N=800 (test/scale/face_landings.sh), by the work of
# the pre-fixpoint phase: the face each class a call may land on asks
# (ct_face_for) looked up Object's method_missing and the top-level methods
# once per class (3.27x; 1.97x without). Those lookups scan the scopes
# (sm_scan counts each scope it reads); the line was timed until the count
# saw them, and a time ratio moved with the machine's cores and load
# (#12183).
: "${FACE_LANDINGS_LIMIT:=2.2}"
# N classes under a chain of six, each calling four class methods the
# chain's root defines in its body (test/scale/inherited_class_calls.sh), at
# N=200 and N=800, by the class structure phase's work: before the scope
# index is frozen each lookup of a call's name up the class's chain scanned
# every scope (specialize_inherited_cls_new, comp_name_answered): 13.85x at
# 4x the classes, linear with the incremental (name, class) hash index
# (smx). smx_scan counts each entry it reads; the line was timed until
# work counting covered those lookups, and a time ratio moved with the
# machine's cores and load (#12183).
: "${INHERITED_CLASS_CALLS_LIMIT:=4.4}"
# N `x = begin; k; rescue => e; 0; end` in one scope, every arm binding the
# same name (test/scale/rescue_shared_name.sh), at N=200 and N=800, by the
# class structure phase's work: type_rescue_bindings asked at every arm
# whether an ordinary write reaches the name, over every binding of it and
# each against every arm, and walked every begin to find a bare arm's own
# (cubic: 800 arms took seconds, 1600 twenty): 61.43x at 4x the arms, and
# 4.00x with the answer asked once per name and the begins read once.
: "${RESCUE_SHARED_NAME_LIMIT:=4.4}"
# N nested classes, each of a leaf name of its own (test/scale/class_qualification.sh),
# and ten calls per class, at N=400 and N=800: the work of the nested program
# less the work of the same program with the classes at the top level, which
# is what the classes cost, since the calls and the classes are the same.
# qualify_colliding_classes looked for a native_struct declaration among every
# call for each nested class; that extra work read 3.82x at 2x the classes
# (27.6 M units at 800 classes, 1.95 M now), and reads 2.39x with the
# declarations collected once. The limit sits between them. (The pairwise
# comparison of the classes' leaves is the same in both programs and cancels,
# so this leg does not measure it.)
: "${CLASS_QUAL_LIMIT:=3.1}"
# N singleton defs on one class and sixteen arity-checked calls per def
# (test/scale/singleton_defs.sh), compiled to C at N=400 and N=800. The check
# of each call asks singleton_def_of whether the program defines the method on
# the constant's singleton, sixteen times per call (fifteen inference passes
# and the emission), and the list of the defs was scanned for each ask: 2.35x at 2x the defs (327 M of 1.2 G units
# at 800), and 2.04x with the defs hashed. The other change to singleton_def_of,
# rebuilding its table from the declarations and not from every node, is what
# the codegen leg above sees (6.51x to 6.33x); this leg does not.
: "${SINGLETON_DEFS_LIMIT:=2.2}"
: "${UNPLACED_DEFINERS_LIMIT:=2.3}"
# N Struct.new blocks of 128 calls each, beside sixteen top-level defs per
# block (test/scale/struct_blocks.sh), analyzed at N=100 and N=200. The pass
# that marks a block's class anonymous asks of every call in a block whether
# the program defines a method of that name: a scan of the defs per call and
# a node-table-sized buffer per block read 2.49x; the names hashed once and
# one buffer for the pass, 2.13x, as a compiler without the asks reads. The
# limit sits between them.
: "${STRUCT_BLOCKS_LIMIT:=2.3}"
# N classes with method_missing against N plain ones (test/scale/mm_conversions.sh),
# compiled to C at N=20 and N=40: the work of the 20 more classes with method_missing
# over that of the 20 more plain ones. Each such class takes a helper for each
# conversion (desugar_conv_method_missing), whose call of method_missing widens its
# __send__ to each conversion's name: 0.62x without the helpers, 8.77x with them
# called (not spliced, which read more), 9.83x with the to_ary of desugar_missing_to_ary
# beside them, 8.71x once dsend_mm_param_names passes a send of a method_missing's own
# name without asking the callers. Linear in N either way, so no ratio at 2x N sees them.
# (At N=10 the classes without helpers read more than at N=20.)
: "${MM_CONVERSIONS_LIMIT:=10}"
# Splices into one class (test/scale/splices.sh), compiled to C at K=200 and
# K=400: an included hook whose class_eval block runs K class_eval texts in
# its includer, and K texts in the class's own body, K over a constant list
# and K over a literal list. The graft asked, per constant-list site, whether
# a read of the constant changes it by scanning every constant and call of
# the program, and read 2.09x; asked of an index kept for the step
# (SceConsts), 2.03x. A whole-program rebuild per splice reads as K^2 here.
: "${SPLICES_LIMIT:=2.2}"
# K modules that extend one Concern, each with a def in its included block, a
# class for each and one that includes them all (test/scale/concern_hooks.sh),
# compiled to C at K=100 and K=200. Each hook's edits rebuilt the call-name
# index, and each spliced send was resolved before its name was read: 3.09x,
# and 2.42x with the index mended and the name read first.
: "${CONCERN_HOOKS_LIMIT:=2.7}"
# Classes that each write and read one instance variable name, on the class
# and on an instance (test/scale/class_ivars.sh), at N=100 and N=200: 2.02x,
# and 2.43x when a reader's variable was followed by its bare name over each
# class's writes and a call on a named class was bound to each class.
: "${CLASS_IVARS_LIMIT:=2.2}"
# A table of stored blocks run by instance_exec, and methods that each fill a
# local Array and Hash of their own (test/scale/ie_table_storers.sh), at N=200
# and N=400: 1.99x, and 2.34x when the trace of the stored blocks read every
# local write of the program for each storing call's receiver.
: "${IE_TABLE_STORERS_LIMIT:=2.2}"
# A bare gets beside stringio below N defs that each call the one below twice
# (test/scale/bare_gets_callers.sh), at N=7 and N=14: 1.03x, and 40.59x when
# the callers of a def were asked again for each path to it.
: "${BARE_GETS_CALLERS_LIMIT:=1.2}"
# Class-body macros (test/scale/class_macros.sh), compiled to C at N=100
# and N=200 classes of ten calls each to a
# superclass's define_method macro: the walk runs each call at its point and
# splices the method it makes (ct_macro_form, host_splice). The pair reads
# 2.00x; a per-splice rebuild of a parent map, the kind lists or the load
# record reads as N^2.
: "${CLASS_MACROS_LIMIT:=2.2}"
# One class of 2,000 such calls (test/scale/class_macros_one.sh) against the
# same 4,000 define_methods written out, both under graph at one size: the
# walk splices each call into the one body, and a row that visited the whole
# body per splice cost the macro program 1.46x the written one; visited once
# per body (lower_later), 1.03x. (K methods in one class cost more than
# linearly in the analysis whichever way they are written, so the pair is
# not K against 2K.)
: "${CLASS_MACROS_ONE_LIMIT:=1.2}"
# One class of K macro calls that set per-class state and K that read it
# (test/scale/class_macro_state.sh), under graph at K = 200 and 400: each
# reading call follows the state from where the last call stood
# (ct_class_state), so the body is followed once; from the body's start
# at each call it reads as K^2.
: "${CLASS_MACRO_STATE_LIMIT:=2.2}"
# N classes whose method keeps a block and N macro calls that leave a call
# as written (test/scale/class_macro_left_calls.sh), compiled at N = 100 and
# 200: what the code such a call may run touches is asked of a table made
# once for the program (ct_macro_touches), 2.00x; walked again after each
# expansion, 2.65x (3.00x at the next doubling).
: "${CLASS_MACRO_LEFT_CALLS_LIMIT:=2.2}"
# One class of K instance variable writes and K macro calls in turn
# (test/scale/class_macro_ivars.sh), under graph at K = 200 and 400: a
# call's copy of the state that searched itself for each name read 5.7x.
: "${CLASS_MACRO_IVARS_LIMIT:=2.3}"
# N classes that each write and read a constant SIZE and nest a class In
# (test/scale/const_collisions.sh), at N = 400 and 800: the work of the
# constant steps alone (prepare_class_headers, elab_prov_apply,
# elab_header_owner, qualify_colliding_reads, elab_const_keys), which
# spinel-work prints per step. The whole compile's work hid them, being more
# than a hundred times theirs. The load record keys each write and read after
# the walk from its entity (elab_const_keys), so they grow with N. A builder
# B<i> = Class.new beside a header class B<i> is checked against the headers
# and writes of its name (qc_refuse_conditional_builder): a scan of every one
# for each builder is N^2. A class String::H<i> under a builtin parent is
# checked against the other writes of its name (qualify_colliding_classes): a
# scan of every write for each is N^2. The parent map's walk counts a unit per
# node (an_parent_map), so a pass that rebuilds the map once per node reads
# N^2 here too. The walk's lookup of a header's owner under a builtin's path
# (elab_header_entity, counted as elab_header_owner) reads the classes
# registered so far by name (LoadRecord) for each such header, not every class.
# The read of that class (String::H<i>.h) asks the load record for it by the
# Ruby path it spells (lr_class_by_core_path, lr_class_by_written_path_at),
# and the class pass renames the reads it asks about
# (qualify_colliding_reads): each of those was N^2, and each is an index or a
# rename after the questions.
: "${CONST_COLLISIONS_LIMIT:=2.2}"
# N methods that each read a constant an inner module writes under a condition
# (test/scale/const_fall_out.sh), compiled to C at N=200 and N=400. Each read
# rewritten before the next was asked rebuilt the load record per read; all
# asked first, the whole compile's work is 2.00x (desugar_const_fall_out).
: "${CONST_FALL_OUT_LIMIT:=2.25}"
# Module functions (test/scale/module_functions.sh), compiled to C at N=100
# and N=200, in both load models: N modules of ten functions after a bare
# `module_function`, N of ten copied by name, a class per pair that extends
# both and defines a name on its singleton, and a loop that calls them. Each
# copy is a singleton version the load record holds and the call plan maps to
# the def's scope (ct_def_version); a pass that walks the record, the scopes
# or the copies per copy or per call reads as N^2. The pair reads 2.28x at
# N=100 and N=200 before copies are mapped (the rest of the compiler grows
# faster than linearly in the classes, as COND_DEFS_CPU_LIMIT says); the
# limit sits about 5% above. The same pair with each class reading both
# names before its own defs (`read`) keeps each extend's copy behind the own
# def, and the record asks every call of the name whether it meets the
# module's version (elab_version_met): it reads 2.29x to 2.33x, against
# 2.26x before those questions, so it takes the same limit. sm_scan counts
# each scope it reads (#12183), which showed register_extends' copies
# looking the class methods up by a scan of every scope, before the scope
# index is frozen: 2.51x and 2.63x. Those lookups read the scopes of the
# name now (smx, compiler.c), and the pairs read 2.20x and 2.24x.
# Subsequent passes (notably an_class_structure at 3.54x) brought master to
# 2.39x; cutting linear fixpoint work (-15M/-30M, 2.00x) nudges the ratio
# to 2.404x even as total work drops at both sizes. Skipping settled call
# sites in an_cls_facts (42.6M to 15.8M and 98.3M to 39.9M) takes 7 to 8%
# off both sizes of the `read` pair and moves it from 2.444x to 2.466x: what
# is left of its growth is an_class_structure's, where register_extends asks
# the load record about every history of a name for each copy (lr_span_live).
: "${MODULE_FUNCTIONS_LIMIT:=2.5}"
# N classes that each extend one module, read its method in the body and
# then define it on their own singleton (test/scale/shadowed_extends.sh), at
# N=400 and N=800: the work of that program less the work of the same
# classes extending nothing and reading no method (`plain`), which is what
# the extends, their copies and the shadowing questions cost. A question
# that read every call of the name (elab_version_met before its readers
# were filed by the classes their self may be, lr_readers) read 2.52x at 2x
# the classes; filed, 2.21x, as the copies alone read without the
# questions. The limit sits between them.
: "${SHADOWED_EXTENDS_LIMIT:=2.35}"
# N classes, each given a module by `K.include(M)` at the top level, a
# singleton module by `singleton_class.prepend(S)` in its body and a module
# that extends itself (test/scale/explicit_mixins.sh), compiled to C at N=200
# and N=400: the work of that program less the work of the same classes with
# the modules' methods their own (`plain`), which is what the mixins and
# their copies cost. The load record's cells, rewritten after each copy, read
# 3.03x at 2x the classes, and 2.70x with the mixin passes held (elab_hold);
# a walk of every node per top-level mixin (erm_declared_as) was most of
# the rest: 2.42x with the names indexed once a pass, about what the plain
# program itself grows by (2.36x). The limit sits between them.
: "${EXPLICIT_MIXINS_LIMIT:=2.55}"
# N classes that each include a shared module and one of their own
# (test/scale/include_copies.sh), compiled to C at N=200 and N=400: the work
# of that program less the work of the same classes with the modules'
# methods their own (`plain`), which is what the includes and their copies
# cost. The rebound marks (ie_rebound_marks), asked after each method an
# include copies, walked every call of the program again, as the table grew
# with each copy: 3.08x at 2x the classes; 2.49x walking the instance_eval
# and instance_exec calls alone (ie_rb_scan). The limit sits between them.
: "${INCLUDE_COPIES_LIMIT:=2.8}"
# test/scale/dispatch_table_local.sh: a local stored at each of N table sites
# costs over the same stores without it 1.11x at N=1000 and 1.23x at 2000
# (growth 1.10, as master); walking the local's writes per store grew it 1.85.
: "${DISPATCH_TABLE_LOCAL_LIMIT:=1.4}"
# N writes of one local, each the value of a call of another of the
# program's N methods (test/scale/own_method_writes.sh), compiled to C at
# N=400 and N=800: whether a called name is one def alone defines walked the
# whole program per write, 2.76x; 2.03x with the names other forms define
# read once (nb_other_names_fill).
: "${OWN_METHOD_WRITES_LIMIT:=2.2}"
# N methods that each test their own block parameter as an if's condition
# (test/scale/block_conditions.sh), compiled to C at N=200 and N=400: the
# work of that program less the work of the same methods testing an
# instance variable (`plain`), which is what the block_given? rewrite of
# the class structure phase costs. The rewrite walked the whole table for
# the method's writes and reads of the parameter, for each method: 4.00x at
# 2x the methods; 2.00x with each scope's locals indexed once.
: "${BLOCK_CONDITIONS_LIMIT:=2.2}"
# N call sites desugar_missing_method_calls asks of String's chain, N/2
# mixins long, or splits (test/scale/missing_method_sites.sh), compiled to C
# at N=400 and N=800: the pass's counted work (node accesses and name
# compares; the relowering counts each listed send it visits). 3.76x at 2x
# the sites where each split of a String arm rebuilt the load record's map
# at the next site's undef ask, outside the plan frame; 2.37x with the
# asks in the frame (#12542). 2.46x where each lookup along String's chain
# asked every entry and each constant search walked every mixin; 2.25x
# with the lookups reading the per-name index of the histories. The limit
# sits just above.
: "${MISSING_METHOD_SITES_LIMIT:=2.35}"
# N call sites asking String's chain, N/2 reopenings long, for a name only
# String's method_missing answers, the modules holding other names
# (test/scale/long_chain_asks.sh), compiled to C at N=400 and N=800:
# desugar_missing_method_calls's counted work. 2.16x where the lookups
# asked every chain entry and mixin, 2.05x with the per-name index.
: "${LONG_CHAIN_ASKS_LIMIT:=2.1}"
# ...and the desugaring and registration steps' counted work on the same
# programs (an_desugar_register), N/2 reopenings of String each including a
# module: 3.56x where passes over a builtin's reopenings walked the table
# or every reopening once per reopening, 2.17x with each found once.
: "${DESUGAR_REGISTER_REOPENS_LIMIT:=2.27}"
# N classes with a method_missing that falls back to super, which makes the
# run-time method_defined? table (test/scale/refl_method_table.sh), compiled
# to C at N=200 and N=400: the table's own counted work
# (cg_refl_method_defined). 3.74x at 2x the classes where every class was
# asked for every name of every class; 2.40x where a class is asked only
# for the names its chain may answer (#14182). The limit sits between them.
: "${REFL_METHOD_TABLE_LIMIT:=3.0}"
# N classes without constants, each asked by const_get and const_defined?
# with a computed name (test/scale/const_get_classes.sh), compiled to C at
# N=100: the whole compile's counted work over that of the same calls on one
# class. 7.73x where each class's calls had arms of their own, 1.00x where
# the classes share one set.
: "${CONST_GET_CLASSES_LIMIT:=1.3}"
# K layers of two class methods calling both of the next layer bare, the
# last calling the first (test/scale/cmethod_cycles.sh), compiled to C at
# K=20 and K=40: the whole compile's counted work, 1.98x where each group
# of such calls is decided once (cm_self_cls_visit); a walk that worked a
# method out again on each path into it grew as 2^K. Each compile runs
# under a CPU-time limit, as the fan-out cases do, so such a walk fails the
# case instead of running on.
: "${CMETHOD_CYCLES_LIMIT:=2.20}"
# N classes whose each hands its block on to the each of what a method of
# theirs answers, before that has a type, and a program `[]=` as the last
# statement of a block of one of them (test/scale/block_forward_cycles.sh),
# compiled to C at N=20 and N=40: the whole compile's counted work. Whether
# the iterator throws the block's values away asks every each of the
# program from each; a method whose answer rested on one still being asked
# was searched again on each path into it, which grew as N! (a minute at
# N=12); 2.18x with such a method held for the rest of the ask
# (cplan_block_value_ignored). Each compile runs under a CPU-time limit.
: "${BLOCK_FORWARD_CYCLES_LIMIT:=2.6}"
# N calls that each hand a local proc on as `&blk`
# (test/scale/local_proc_forwards.sh), compiled to C at N=800 and N=1600: the
# whole compile's counted work. Asked after each rewrite, the local's closure
# writes and nils indexed the program again (see fwa_fill).
: "${LOCAL_PROC_FORWARDS_LIMIT:=2.3}"
# N classes whose merge answers the merge of what it holds or an Array
# literal, and a String pushed into what the outermost answers
# (test/scale/merge_answer_cycles.sh), compiled to C at N=20 and N=40: the
# whole compile's counted work. Every merge is a source of every merge call,
# a cycle through all N; a boxed-Array source walk that kept no record for a
# visit that came back to one still running walked the cycle again on each
# path into it (152M at N=20, N=40 past a minute); 2.82x with the record
# kept (widen_boxed_array_sources). Each compile runs under a CPU-time limit.
: "${MERGE_ANSWER_CYCLES_LIMIT:=3.5}"
# Doubling the nesting of equal? arguments from 6 to 12 grew method
# emission work 65x when both visibility arms emitted each subtree,
# 1.8x with the receiver and arguments shared.
: "${ROOT_WORD_ARGS_LIMIT:=3.0}"
# N methods each reading `row[0]` off the elements of an Array local that
# may hold a Struct class, an Array, or a class with its own `[]`, beside N
# constants of a 300-element literal that grow the table
# (test/scale/boxed_class_aref.sh), compiled to C at N=100 and N=200: the
# methods' emission's counted work (cg_methods). The boxed `[]`
# (emit_boxed_class_aref) re-enters its call under the name `new` and puts
# the name and index_ctor back; the next boxed call then walked the whole
# table to ask whether the program names BasicObject
# (program_has_basic_object) and whether the Array's local is handed on
# (pivs_local_escapes): 3.43x at 2x the methods, 3.02x and 3.20x with one
# of the two kept across the re-entry, 2.08x with both. The limit sits
# between them.
: "${BOXED_CLASS_AREF_LIMIT:=2.5}"
# N instance methods of a class a subclass inherits, each reading `row[i]`
# three times off a block parameter that may hold a Struct class, an Array
# or a class with its own `[]`, each read beside a call of a method of its
# own that the subclass overrides (test/scale/boxed_aref_self_calls.sh),
# compiled to C at N=100 and N=200: the methods' emission's counted work
# (cg_methods). The boxed `[]` re-enters its call under the name `new` and
# puts it back; the dispatch on self after it asked
# cplan_scope_runs_only_inherited, whose facts (self_only_facts) walked
# every method's body again after any call's rename: 2.62x at 2x the
# methods, 2.00x with the renames of names the facts do not read kept.
: "${BOXED_AREF_SELF_CALLS_LIMIT:=2.3}"
# N classes of one body whose method appends to an ivar what a call of the
# class's own method answers, that method calling a second and the second
# a third (test/scale/mutator_arg_methods.sh), compiled to C at N=40 and
# N=80: desugar_mutator_recv_rebind's counted work. It asks whether a
# method the argument calls assigns the ivar, by name, to a depth of two
# calls, and each name has N methods: 15.59x at 2x the classes
# where each call of a name asked every method of the name again (N^3
# bodies per append), 2.00x with a name's answer kept for the run
# of the pass (mrr_callee_assigns). Each compile runs under a CPU-time limit.
: "${MUTATOR_ARG_METHODS_LIMIT:=2.6}"
# N classes under one base with class methods named like Enumerable's, a
# lookup answering any of them as a Class value, and N methods calling
# select, find and count with a block on a boxed value that may hold one
# (test/scale/boxed_class_enum_calls.sh), compiled to C at N=80 and N=160:
# desugar_builtin_enum_calls' counted work. Each call it split into a
# Module arm and the builtin's copy added nodes and moved the block, and
# the next call's question whether its receiver may hold such a Class value
# (poly_recv_cmethod_answers) built the receiver walk's indexes for the
# whole program again: 3.75x at 2x the classes and methods; 2.22x with the
# calls yet to come all asked at the first ask after a rewrite. Each call
# then asked every class whether it takes an arm of its own, which was most
# of the pass once its other steps were indexed: 2.87x; 1.95x with the
# classes that may listed once per name (enum_arm_classes). The limit sits
# between them.
: "${BOXED_CLASS_ENUM_CALLS_LIMIT:=2.8}"
# N classes, each with a class method making ten calls through other
# classes' constants, in a program that requires the ffi package and has a
# module extending FFI::Library (test/scale/ffi_library_calls.sh), compiled
# to C at N=400 and N=800: the work of the desugar-register and class
# structure phases less the work of the same classes without the package
# and the module (`plain`). Each question whether a name is such a module,
# asked for each class definition and each call on a constant, walked the
# whole table (ffi_library_module): 2.90x at 2x the classes; 1.77x with the
# names found once for each state of the table. The limit sits between
# them. Both FFI legs run where the counting compiler's C links
# packages/ffi/sp_ffi.o (its link marker), whatever the header probe above
# found, and a line names the reason where they don't.
: "${FFI_LIBRARY_CALLS_LIMIT:=2.3}"
# N bare calls of a function a module extending FFI::Library attaches under
# a name it computes, from a method of a class that includes the module
# (test/scale/ffi_dynamic_calls.sh "N bare"), compiled to C at N=512 and
# N=1024: the class structure phase's work. Each call the pass rewrites adds
# nodes, and a question whether a class is such a module asked after it
# walked the grown table: 2.26x at 2x the calls, or 1.88x where each class on
# the reach was asked with a walk of its own; 1.30x with each class's answer
# found once for the pass (rewrite_ffi_dynamic_calls). The limit sits
# between them. (Calls on the module itself, `Dyn.abs(-1)`, also walk the
# table in ffi_sclass_defines, as both did, so their ratio tells neither.)
: "${FFI_DYNAMIC_CALLS_LIMIT:=1.6}"
# N methods exercising nullable-key/value Hash widening across literals,
# local index stores (with a copy), and returned Hash literals
# (test/scale/widen_nullable_hashes.sh), compiled to C at N=50 and N=100:
# the reconcile-check phase's work. Rescanning escapes, writes, copies,
# block parameters, and reads per Hash site grew as 3.53x at 2x the methods;
# 2.00x with batched WnhSlots passes and indexed call/write/parent lookups.
# The limit sits between them.
: "${WIDEN_NULLABLE_HASHES_LIMIT:=2.5}"
# N live methods each appending to a String local with `<<`
# (test/scale/string_shl_storage.sh), compiled to C at N=200 and N=400:
# the storage phase's work. Checking each `<<` site walked the whole table
# for the local's writes and earlier `<<` sites: 3.71x at 2x the methods;
# 2.00x with an_calls_named_first("<<"), comp_lvw_first_sc, and a seen set.
# The limit sits between them.
: "${STRING_SHL_STORAGE_LIMIT:=2.5}"
# N classes whose ivar widens to poly under --int-overflow=promote while their
# <=> reader widens in an_phase_reconcile_check
# (test/scale/reconcile_widening.sh), compiled to C at N=100 and N=200: the
# reconcile-check phase's work. Scanning all CallNodes per widened scope grew
# as 3.11x at 2x N; walking each widened name's calls once per round with a
# widened_sc[] bitmap keeps it linear (2.13x at 2x N).
: "${RECONCILE_WIDENING_LIMIT:=2.5}"
# N methods each binding its own parameter to a row of one ivar's Arrays
# (test/scale/container_literal_binds.sh), compiled to C at N=200 and N=400:
# the method-backstops phase's work, where the bindings ask the literals the
# rows may be. Kept only until the next binding that set a parameter's type,
# their walks were asked again after each: 2.96x at 2x the methods; 2.00x
# kept while what the walk reads stands (container_kept). Each method's
# `x.size` on a boxed value also asks whether the program makes an endless
# Range or an Enumerator of no fixed size: 3.82x where each ask walked every
# call of the program for the nodes that may (an_open_range_sites).
: "${CONTAINER_LITERAL_BINDS_LIMIT:=2.3}"
# N exclusive-arm `unless defined?(C_i)` guards
# (test/scale/engine_absent_guards.sh), compiled to C at N=100 and N=200:
# the desugar-register phase's work. Scanning the full table with
# nt_subtree_contains per guard grew as 3.34x at 2x N; nt_parents / nt_within
# and the lazy EngineAbsIx index keep it linear (2.10x at 2x N).
: "${ENGINE_ABSENT_GUARDS_LIMIT:=2.6}"
# N class methods that each call `size`, a name an attr_reader makes, in a
# block, and a class-body call of a method that calls them all, beside a
# to_s that writes (test/scale/held_code_asks.sh), compiled to C at N=100
# and N=200: the desugar-register phase's work. The load record asks what
# each body may define while the call is asked; a builtin `size` may run the
# program's stored code, a walk of every block (lr_held_code_defines), and
# each dispatching node asks what the runtime may call back
# (lr_callbacks_define). Each kept only while no def was asked, they were
# asked again for each body and each node: 7.75x at 2x the methods; 1.97x
# kept until the outermost def ask ends (lr_asked_drop). The limit sits
# between them.
: "${HELD_CODE_ASKS_LIMIT:=2.3}"
# N methods of five `k.class_eval { }` each, k a class only the run knows
# (test/scale/class_value_class_evals.sh), compiled to C at N=200 and N=400:
# each call asks whether the program defines a class_eval of its own, in every
# round. Read off every node of the program that made the whole compile's work
# 2.50x; asked once for a name in a pass it is 2.02x (program_defines_eval).
: "${CLASS_VALUE_CLASS_EVALS_LIMIT:=2.25}"
# A flat_map on a receiver only the run knows, N classes with one #each and a
# flat_map defined after an object was made (test/scale/late_own_enum_method.sh),
# compiled to C at N=20 and N=40: the call has an arm per class. Each arm's
# call as written was split by every class again, which made the pass's work
# 3.67x; split once it is 2.38x (bec_keep_split_marks).
: "${LATE_OWN_ENUM_METHOD_LIMIT:=2.9}"
# N classes with a method `score` each (half on a parent class with a
# subclass) and N reading calls of another class's `score`
# (test/scale/unread_name_sites.sh), compiled to C at N=200 and N=400: the
# unread-returns phase's work. Each reading call asks of each `score`
# whether its receiver may reach it, so the work is quadratic (3.80x at 2x
# N); scanning every class for the method's class family per ask made it
# cubic (7.75x, 20 s at N=2000), where its parent chain and subclass tree
# are enough (cplan_value_may_reach).
: "${UNREAD_NAME_SITES_LIMIT:=5.0}"
# N classes, 40 methods another class defines twice and 40 calls of
# `k.method_defined?(m)` with k and m known only at run time
# (test/scale/method_defined_readers.sh), compiled to C at N=200 and N=400:
# the work before the fixpoint, where the presence survey asks which classes
# hold a version of each name. Walking every class for each call and name
# made it 1.78x; one kept list a name is 1.36x (ver_next_class).
: "${METHOD_DEFINED_READERS_LIMIT:=1.6}"
# N classes that each call a macro of Module whose method_defined? takes a
# name known only at run time (test/scale/class_method_defined.sh), compiled
# to C at N=200 and N=400. Each class's copy of the call asked each versioned
# name of the program, 2.67x at 2x the classes; the names that the class's
# chain may hold (ver_names_of_class) are 2.01x.
: "${CLASS_METHOD_DEFINED_LIMIT:=2.3}"
# N class-body macros, each a define_method of a computed name with a block
# that calls nothing, each called once (test/scale/computed_definer_macros.sh),
# compiled to C at N=200 and N=400: the desugar-register phase's work. The
# scope walk makes each such define_method in a method body a NameError in
# place, and the next one asks where the program defines a method of its
# name (an_user_method_kinds), a table kept while the node table holds:
# built again after each edit, 2.63x at 2x the macros; kept across an edit
# that cuts nothing it holds (umk_edit_begin), 2.13x. The limit sits
# between them.
: "${COMPUTED_DEFINER_MACROS_LIMIT:=2.4}"
# N classes each handing a parameter to define_method
# (test/scale/definer_param_names.sh), compiled at N=200 and N=400.
: "${DEFINER_PARAM_NAMES_LIMIT:=2.7}"
# N classes that each define a method of one name, call it on a bare `new` in a
# class method and define it again (test/scale/bare_new_versions.sh), compiled
# to C at N=200 and N=400. Asking each such call of each class that defines the
# name made it 5.8x; asking the class it stands in and those below it is 2.05x.
: "${BARE_NEW_VERSIONS_LIMIT:=2.5}"
# N classes each writing its own ivar in initialize and calling NilClass
# methods on a typed object local and ivar reader
# (test/scale/nilable_object_nil_methods.sh), compiled to C at N=100 and N=200:
# desugar_nilable_object_nil_methods' counted work. Scanning all AST nodes per
# round and scanning all local writes, ivar writes, and `new` calls per
# candidate grew as 3.08x at 2x N; indexing candidates by name, local writes by
# (scope, name), ivar writes by name, and `new` calls by class keeps it linear
# (1.99x at 2x N). The limit sits between them.
: "${NILABLE_OBJECT_NIL_METHODS_LIMIT:=2.5}"
# One breaking Enumerator#map call (splicing __enumw_map) beside a short
# fixpoint chain and N unrelated calls (test/scale/enum_walk_calls.sh),
# compiled to C at N=200 and N=800: desugar_enum_walk_calls' counted work.
# Scanning every CallNode per fixpoint round grew as 2.58x at 4x unrelated
# calls; indexing LR_ENUM_WALK names and stamp-caching candidates keeps it
# constant (1.00x). The limit sits between them.
: "${ENUM_WALK_CALLS_LIMIT:=1.8}"
# A program defining its own `print` beside a 0-arg `print` call, a short
# fixpoint chain, and N unrelated calls (test/scale/print_last_line.sh),
# compiled to C at N=200 and N=800: desugar_print_last_line's counted work.
# Scanning the whole AST in program_may_define_print per round grew as 3.83x
# at 4x unrelated calls; indexing definer calls and stamp-caching the answer
# keeps it constant (1.00x). The limit sits between them.
: "${PRINT_LAST_LINE_LIMIT:=1.8}"
# N defs in one class (test/scale/alias_runtime_names.sh), and the same beside
# an alias_method whose new name is known only at run time, compiled to C at
# N=800 and N=1600: desugar_alias_runtime_names's counted work. Gathering the
# names in a list searched per def grew as 3.9x at 2x; returning at once
# without such a call, and hashing the names with one, grow as 2.00x. The
# limit sits between them.
: "${ALIAS_RUNTIME_NAMES_LIMIT:=2.8}"
# One slice_before(proc) call beside a short fixpoint chain and N unrelated
# calls (test/scale/slice_callable_pattern.sh), compiled to C at N=200 and
# N=800: desugar_slice_callable_pattern's counted work. Scanning every CallNode
# per round grew as 3.77x at 4x unrelated calls; indexing slice_before and
# slice_after via an_calls_named_first keeps it constant (1.00x). The limit
# sits between them.
: "${SLICE_CALLABLE_PATTERN_LIMIT:=1.8}"
# N exception classes with attribute writers and a method per class that writes
# them on a rescued value (test/scale/exc_attr_writers.sh), compiled to C at
# N=100 and N=200. Asking each class at each call whether the write reaches its
# writer, over the program's call names again, grew as 6.40x at 2x the classes;
# kept per name (exc_writer_classes) it is 2.78x. The limit sits between them.
: "${EXC_ATTR_WRITERS_LIMIT:=3.5}"
# StandardError reopened with a method, N subclasses that make it private and
# N respond_to? of its name on a rescued value
# (test/scale/exc_private_responds.sh), compiled to C at N=100 and N=200.
# Asking each class at each call, over the class bodies again, grew as 5.21x
# at 2x the classes and calls; kept per name (cplan_exc_respond) it is 2.97x.
# The limit sits between them.
: "${EXC_PRIVATE_RESPONDS_LIMIT:=3.9}"
# N classes of a class method each, a respond_to? of a name only the run knows
# on their class objects, and one class that extends a module
# (test/scale/extended_class_responds.sh), compiled to C at N=400 and N=800.
# The extend made every class a candidate for every name, each asked for the
# versions its class side holds, 2.49x at 2x the classes; one class answers for
# all whose chain reads only the shared tail (ver_cside_steps), 2.22x. The
# counts repeat exactly, so the limit sits between them.
: "${EXTENDED_CLASS_RESPONDS_LIMIT:=2.35}"
# N classes under two modules, each read four times through a path from the
# top (test/scale/const_path_reads.sh), compiled to C at N=250 and N=500:
# desugar_dyn_parent_class_leaf's counted work. Counting every class's name
# for each name of each path, before asking whether the path's root holds a
# value, grew as 3.96x at 2x the classes and paths; with the root asked first
# (dyn_path_value_root) it is 2.00x. The limit sits between them.
: "${CONST_PATH_READS_LIMIT:=2.8}"
# A chain of forty bangs over a String a method answers, compiled to C with
# under a CPU-time limit, as the hash-literal fan-out is:
# strbuf_bang_self_local asked each link once per path that reaches it,
# exponential in the chain's length (25 links took more than ten minutes;
# 40 take a fraction of a second once each link is answered once per query).
# A chain of a hundred String appends, past the 64 links one emission
# flattens, is compiled the same way: repr_of of each outer link asked
# repr_of of the one below twice, so the compile doubled per link (more than
# a minute at 65; a fraction of a second now).
# A chain of sixty `concat` calls is compiled the same way, in both builds:
# emit_recv_snapshot rendered each link's receiver (the whole chain below it)
# to see whether its slot could be named, though that only matters when an
# argument rebinds the receiver, and the call was then emitted with the
# receiver again, so the compile doubled per link (ten seconds at 20 links,
# more than a minute at 25; a fraction of a second now).
# Each count is taken only from a compile that succeeded (sw): spinel-work
# prints its count from an atexit handler, also when the compile fails, so
# reading it alone would accept the ratio of a program that did not build.

if [ -z "${SCALE_JOBS:-}" ]; then
  SCALE_JOBS=$(getconf _NPROCESSORS_ONLN 2>/dev/null || nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)
fi
case "$SCALE_JOBS" in
  ''|*[!0-9]*) SCALE_JOBS=4 ;;
  *) [ "$SCALE_JOBS" -ge 1 ] || SCALE_JOBS=4 ;;
esac

tmp=$(mktemp -d "${TMPBASE}/spinel-scale.XXXXXX") || exit 1
worker_pids=
kill_tree() {
  _root=$1
  _kids=$(ps -A -o pid= -o ppid= 2>/dev/null | awk -v r="$_root" '
    { c[$2] = c[$2] " " $1 }
    function walk(x,  a, n, i) {
      n = split(c[x], a, " ")
      for (i = 1; i <= n; i++) if (a[i] != "") { print a[i]; walk(a[i]) }
    }
    END { walk(r) }')
  kill -TERM $_kids "$_root" 2>/dev/null || :
}
cleanup_pool() {
  if [ -n "$worker_pids" ]; then
    for _wp in $worker_pids; do
      kill_tree "$_wp"
    done
    wait $worker_pids 2>/dev/null || :
  fi
  for _pf in "$tmp"/j_*.pid; do
    [ -f "$_pf" ] || continue
    read -r _jp 2>/dev/null < "$_pf" || continue
    [ -n "$_jp" ] && kill_tree "$_jp"
  done
  rm -rf "$tmp"
}
trap 'cleanup_pool' EXIT
trap 'cleanup_pool; trap - EXIT; exit 130' INT
trap 'cleanup_pool; trap - EXIT; exit 143' TERM

gen() {
  sh "test/scale/$1.sh" $2 > "$jdir/$3" && test -s "$jdir/$3" || {
    echo "scale-test: FAIL (test/scale/$1.sh $2 failed or wrote no program)"
    return 1
  }
}

sw() {
  o=$($SPINEL_WORK_RUN "$@" 2>&1)
  r=$?
  if [ "$r" -ne 0 ]; then
    echo "scale-test: FAIL (spinel-work exited $r: $*)" >&2
    printf '%s\n' "$o" | tail -n 3 >&2
    return 1
  fi
  w=$(printf '%s\n' "$o" | sed -n 's/^spinel-work: \([1-9]\)/\1/p')
  if [ -z "$w" ]; then
    echo "scale-test: FAIL (the counting compiler reported no work count)" >&2
    return 1
  fi
  printf '%s\n' "$w"
}

sws_extract() {
  _st=$1
  _out=$2
  _t=$(printf '%s\n' "$_out" | awk -v st=" $_st " '
    $1 == "spinel-work-step:" && index(st, " " $2 " ") { t += $3; seen[$2] = 1 }
    END {
      n = split(st, w, " ")
      for (i = 1; i <= n; i++) if (!(w[i] in seen)) { print w[i]; exit 1 }
      print t
    }') || {
    echo "scale-test: FAIL (spinel-work printed no step $_t)" >&2
    return 1
  }
  printf '%s\n' "$_t"
}

sws() {
  _st=$1; shift
  o=$($SPINEL_WORK_RUN "$@" 2>&1)
  r=$?
  if [ "$r" -ne 0 ]; then
    echo "scale-test: FAIL (spinel-work exited $r: $*)" >&2
    printf '%s\n' "$o" | tail -n 3 >&2
    return 1
  fi
  sws_extract "$_st" "$o"
}

# check_ratio <a> <b> <limit> <desc> <fail_msg> [extra_info]
# extra_info: optional prefix before "limit %.2f" (e.g. "linear 4.00, ")
check_ratio() {
  awk -v a="$1" -v b="$2" -v lim="$3" -v desc="$4" -v extra="${6:-}" 'BEGIN {
    if (a == "" || b == "" || a <= 0 || b <= 0) {
      printf "scale-test: FAIL (invalid work count for %s: %s, %s)\n", desc, a, b
      exit 2
    }
    r = b / a
    printf "scale-test: %s %.2fx (%d, %d units; %slimit %.2f)\n", desc, r, a, b, extra, lim
    exit (r > lim)
  }'
  _rc=$?
  if [ "$_rc" -eq 1 ]; then
    echo "scale-test: FAIL ($5)"
    return 1
  fi
  return "$_rc"
}

# case_ratio [opts] <gen> <arg1> <arg2> <limit> <desc> <fail_msg>
#   -s <steps>  measure named spinel-work-step(s) instead of total count
#   -f <flags>  compiler flags (default: -c)
#   -t <secs>   enforce ulimit -t <secs> on each compile (timeout uses fail_msg)
#   -g <pat>    assert grep -q <pat> on arg2's output
#   -m <msg>    failure message if -g does not match
#   -L <val>    include "linear <val>, " in summary line
case_ratio() {
  _steps= _flags=-c _tlim= _gpat= _gmsg= _lin=
  while [ $# -gt 0 ]; do
    case "$1" in
      -s) _steps=$2; shift 2 ;;
      -f) _flags=$2; shift 2 ;;
      -t) _tlim=$2; shift 2 ;;
      -g) _gpat=$2; shift 2 ;;
      -m) _gmsg=$2; shift 2 ;;
      -L) _lin="linear $2, "; shift 2 ;;
      *) break ;;
    esac
  done
  _gen=$1 _a1=$2 _a2=$3 _lim=$4 _desc=$5 _fail=$6
  gen "$_gen" "$_a1" a.rb || return 1
  gen "$_gen" "$_a2" b.rb || return 1
  if [ -n "$_steps" ]; then
    if [ -n "$_tlim" ]; then
      _wa=$(ulimit -t "$_tlim"; sws "$_steps" $_flags -o "$jdir/a.out" "$jdir/a.rb") || { echo "scale-test: FAIL ($_fail)"; return 1; }
      _wb=$(ulimit -t "$_tlim"; sws "$_steps" $_flags -o "$jdir/b.out" "$jdir/b.rb") || { echo "scale-test: FAIL ($_fail)"; return 1; }
    else
      _wa=$(sws "$_steps" $_flags -o "$jdir/a.out" "$jdir/a.rb") || return 1
      _wb=$(sws "$_steps" $_flags -o "$jdir/b.out" "$jdir/b.rb") || return 1
    fi
  else
    if [ -n "$_tlim" ]; then
      _wa=$(ulimit -t "$_tlim"; sw $_flags -o "$jdir/a.out" "$jdir/a.rb") || { echo "scale-test: FAIL ($_fail)"; return 1; }
      _wb=$(ulimit -t "$_tlim"; sw $_flags -o "$jdir/b.out" "$jdir/b.rb") || { echo "scale-test: FAIL ($_fail)"; return 1; }
    else
      _wa=$(sw $_flags -o "$jdir/a.out" "$jdir/a.rb") || return 1
      _wb=$(sw $_flags -o "$jdir/b.out" "$jdir/b.rb") || return 1
    fi
  fi
  if [ -n "$_gpat" ]; then
    grep -q "$_gpat" "$jdir/b.out" || { echo "scale-test: ${_gmsg:-FAIL (missing expected pattern $_gpat)}"; return 1; }
  fi
  check_ratio "$_wa" "$_wb" "$_lim" "$_desc" "$_fail" "$_lin"
}

# case_diff [-f <flags>] [-c] <gen> <n1> <n2> <p1> <p2> <limit> <desc> <noun> <fail_msg>
# Measures (work(n2) - work(p2)) / (work(n1) - work(p1)). With -c, clamps a < 1 to 1.
case_diff() {
  _flags=-c _clamp=0
  while [ $# -gt 0 ]; do
    case "$1" in
      -f) _flags=$2; shift 2 ;;
      -c) _clamp=1; shift ;;
      *) break ;;
    esac
  done
  _gen=$1 _n1=$2 _n2=$3 _p1=$4 _p2=$5 _lim=$6 _desc=$7 _noun=$8 _fail=$9
  gen "$_gen" "$_n1" n1.rb || return 1
  gen "$_gen" "$_n2" n2.rb || return 1
  gen "$_gen" "$_p1" p1.rb || return 1
  gen "$_gen" "$_p2" p2.rb || return 1
  _na=$(sw $_flags -o "$jdir/n1.out" "$jdir/n1.rb") || return 1
  _nb=$(sw $_flags -o "$jdir/n2.out" "$jdir/n2.rb") || return 1
  _ta=$(sw $_flags -o "$jdir/p1.out" "$jdir/p1.rb") || return 1
  _tb=$(sw $_flags -o "$jdir/p2.out" "$jdir/p2.rb") || return 1
  awk -v na="$_na" -v nb="$_nb" -v ta="$_ta" -v tb="$_tb" -v lim="$_lim" \
      -v desc="$_desc" -v noun="$_noun" -v gen="$_gen" -v clamp="$_clamp" 'BEGIN {
    a = na - ta; b = nb - tb
    if (clamp) {
      r = b / (a < 1 ? 1 : a)
    } else {
      if (a <= 0 || b <= 0) {
        printf "scale-test: FAIL (%s cost no more than the plain ones, %d - %d and %d - %d: the difference measures nothing; see test/scale/%s.sh)\n", noun, na, ta, nb, tb, gen
        exit 2
      }
      r = b / a
    }
    printf "scale-test: %s %.2fx (%d, %d units; limit %.2f)\n", desc, r, a, b, lim
    exit (r > lim)
  }'
  _rc=$?
  if [ "$_rc" -eq 1 ]; then
    echo "scale-test: FAIL ($_fail)"
    return 1
  fi
  return "$_rc"
}

# case_timeout [-g <gen> <arg>] [-s <stack_kb>] [-d <max_depth>] <src_or_tag> <fail_msg>
case_timeout() {
  _gen= _garg= _stack= _depth=
  while [ $# -gt 0 ]; do
    case "$1" in
      -g) _gen=$2; _garg=$3; shift 3 ;;
      -s) _stack=$2; shift 2 ;;
      -d) _depth=$2; shift 2 ;;
      *) break ;;
    esac
  done
  _src=$1 _fail=$2
  if [ -n "$_gen" ]; then
    gen "$_gen" "$_garg" in.rb || return 1
    _src="$jdir/in.rb"
  fi
  if [ -n "$_stack" ]; then
    ( ulimit -t 20; ulimit -s "$_stack" && "$SPINEL_WORK" -c -o "$jdir/out.c" "$_src" ) >"$jdir/run.log" 2>&1 || {
      _r=$?
      tail -n 5 "$jdir/run.log"
      echo "scale-test: FAIL ($_fail, exit $_r; 139 is SIGSEGV, possibly a stack overflow from a walk that takes a frame per link of a receiver chain, see nn_visit_call_chain)"
      return 1
    }
  else
    ( ulimit -t 20; "$SPINEL_WORK" -c -o "$jdir/out.c" "$_src" ) >/dev/null 2>&1 || {
      echo "scale-test: FAIL ($_fail)"
      return 1
    }
  fi
  if [ -n "$_depth" ]; then
    _d=$(awk '{ d = 0; m = 0; n = split($0, ch, ""); for (i = 1; i <= n; i++) { if (ch[i] == "(" || ch[i] == "{") { d++; if (d > m) m = d } else if (ch[i] == ")" || ch[i] == "}") d-- } if (m > mx) mx = m } END { print mx + 0 }' "$jdir/out.c")
    [ "$_d" -le "$_depth" ] || {
      echo "scale-test: FAIL (a hundred-link append chain nests $_d levels deep in its C: the links past the 64th nested one inside the next, which clang's parser refuses, see str_append_chain)"
      return 1
    }
  fi
}

case_mixin_dag() {
  sh test/scale/mixin_dag.sh "$SPINEL_WORK"
}

case_gen_front_and_cg() {
  gen gen 100 a.rb || return 1
  gen gen 400 b.rb || return 1
  _wa=$(sw --emit-rbs -o "$jdir/a.rbs" "$jdir/a.rb") || return 1
  _wb=$(sw --emit-rbs -o "$jdir/b.rbs" "$jdir/b.rb") || return 1
  _ca=$(sw -c -o "$jdir/a.c" "$jdir/a.rb") || return 1
  _cb=$(sw -c -o "$jdir/b.c" "$jdir/b.rb") || return 1
  check_ratio "$_wa" "$_wb" "$SCALE_LIMIT" \
    "work at 4x the program is" \
    "the front end grew superlinearly: some pass rescans per node; profile per pass, see rubys/roundhouse#72" \
    "linear 4.00, " || return 1
  check_ratio "$_ca" "$_cb" "$SCALE_CODEGEN_LIMIT" \
    "work at 4x the program, compiled to C, is" \
    "the C emission grew superlinearly: some pass rescans per method or call site; compare the -c and --emit-rbs counts"
}

case_long_chain_asks() {
  gen long_chain_asks 400 lk4.rb || return 1
  gen long_chain_asks 800 lk8.rb || return 1
  _o4=$($SPINEL_WORK_RUN -c -o "$jdir/lk4.c" "$jdir/lk4.rb" 2>&1) || {
    echo "scale-test: FAIL (spinel-work failed on long_chain_asks 400)"
    printf '%s\n' "$_o4" | tail -n 3
    return 1
  }
  _o8=$($SPINEL_WORK_RUN -c -o "$jdir/lk8.c" "$jdir/lk8.rb" 2>&1) || {
    echo "scale-test: FAIL (spinel-work failed on long_chain_asks 800)"
    printf '%s\n' "$_o8" | tail -n 3
    return 1
  }
  _lka=$(sws_extract desugar_missing_method_calls "$_o4") || return 1
  _lkb=$(sws_extract desugar_missing_method_calls "$_o8") || return 1
  _drga=$(sws_extract an_desugar_register "$_o4") || return 1
  _drgb=$(sws_extract an_desugar_register "$_o8") || return 1
  check_ratio "$_lka" "$_lkb" "$LONG_CHAIN_ASKS_LIMIT" \
    "lookups along a long chain at 2x the sites is" \
    "a lookup along a chain asked every entry or mixin for a name it does not hold: see lr_chain_holders and lr_mixins_plain" || return 1
  check_ratio "$_drga" "$_drgb" "$DESUGAR_REGISTER_REOPENS_LIMIT" \
    "desugar and register work at 2x the reopenings of a builtin is" \
    "a pass over a builtin's reopenings walked the table or every reopening once per reopening: see mo_def_is_toplevel, engine_lexically_nested and desugar_builtin_reopen_self_calls_at"
}

case_arr_box_seed_dag() {
  if [ ! -f "$RBS_INC/rbs/parser.h" ]; then
    echo "scale-test: arr_box_seed_dag skipped (no rbs parser)"
    return 0
  fi
  gen arr_box_seed_dag 2 abs2.rb || return 1
  gen arr_box_seed_dag 4 abs4.rb || return 1
  _absa=$(sw -c -o "$jdir/abs2.c" "$jdir/abs2.rb") || return 1
  grep -q 'sp_IntArray \* sp_top(' "$jdir/abs2.c" || {
    echo "scale-test: FAIL (counting compiler did not apply inline RBS seed for arr_box_seed_dag)"
    return 1
  }
  _absb=$(sw -c -o "$jdir/abs4.c" "$jdir/abs4.rb") || return 1
  grep -q 'sp_IntArray \* sp_top(' "$jdir/abs4.c" || {
    echo "scale-test: FAIL (counting compiler did not keep inline RBS seed for arr_box_seed_dag N=4)"
    return 1
  }
  check_ratio "$_absa" "$_absb" "$ARR_BOX_SEED_DAG_LIMIT" \
    "the array-seed box-source walk through 2x the methods is" \
    "arr_box_other_form revisited nodes exponentially across paths: see vo_walk_run"
}

case_mm_conversions() {
  gen mm_conversions "20 mm" mcx2.rb || return 1
  gen mm_conversions "40 mm" mcx4.rb || return 1
  gen mm_conversions "20 plain" mcy2.rb || return 1
  gen mm_conversions "40 plain" mcy4.rb || return 1
  _ma=$(sw -c -o "$jdir/mcx2.c" "$jdir/mcx2.rb") || return 1
  _mb=$(sw -c -o "$jdir/mcx4.c" "$jdir/mcx4.rb") || return 1
  _pa=$(sw -c -o "$jdir/mcy2.c" "$jdir/mcy2.rb") || return 1
  _pb=$(sw -c -o "$jdir/mcy4.c" "$jdir/mcy4.rb") || return 1
  awk -v ma="$_ma" -v mb="$_mb" -v pa="$_pa" -v pb="$_pb" -v lim="$MM_CONVERSIONS_LIMIT" 'BEGIN {
    a = mb - ma; b = pb - pa
    if (a <= 0 || b <= 0) {
      printf "scale-test: FAIL (no growth measured for test/scale/mm_conversions.sh: %d, %d, %d, %d)\n", ma, mb, pa, pb
      exit 2
    }
    r = a / b
    printf "scale-test: method_missing class work over a plain class is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim
    exit (r > lim)
  }'
  _rc=$?
  if [ "$_rc" -eq 1 ]; then
    echo "scale-test: FAIL (a class with method_missing took more work for its conversions: see desugar_conv_method_missing)"
    return 1
  fi
  return "$_rc"
}

case_dispatch_table_local() {
  gen dispatch_table_local 1000 dt1.rb || return 1
  gen dispatch_table_local 2000 dt2.rb || return 1
  gen dispatch_table_local "1000 plain" dp1.rb || return 1
  gen dispatch_table_local "2000 plain" dp2.rb || return 1
  _na=$(sw -c -o "$jdir/dt1.c" "$jdir/dt1.rb") || return 1
  _nb=$(sw -c -o "$jdir/dt2.c" "$jdir/dt2.rb") || return 1
  _ta=$(sw -c -o "$jdir/dp1.c" "$jdir/dp1.rb") || return 1
  _tb=$(sw -c -o "$jdir/dp2.c" "$jdir/dp2.rb") || return 1
  awk -v na="$_na" -v nb="$_nb" -v ta="$_ta" -v tb="$_tb" -v lim="$DISPATCH_TABLE_LOCAL_LIMIT" 'BEGIN {
    if (na == "" || nb == "" || ta <= 0 || tb <= 0) {
      print "scale-test: FAIL (no work measured for test/scale/dispatch_table_local.sh)"
      exit 2
    }
    r = (nb / tb) / (na / ta)
    printf "scale-test: dispatch-table local overhead at 2x the stores grows %.2fx (%d/%d, %d/%d units; limit %.2f)\n", r, na, ta, nb, tb, lim
    exit (r > lim)
  }'
  _rc=$?
  if [ "$_rc" -eq 1 ]; then
    echo "scale-test: FAIL (each store of a local into a dispatch table walked the local's every write: see table_local_int_returning)"
    return 1
  fi
  return "$_rc"
}

case_alias_runtime_names() {
  gen alias_runtime_names 800 arn1.rb || return 1
  gen alias_runtime_names 1600 arn2.rb || return 1
  gen alias_runtime_names "800 run" arr1.rb || return 1
  gen alias_runtime_names "1600 run" arr2.rb || return 1
  _a=$(sws desugar_alias_runtime_names -c -o "$jdir/arn1.c" "$jdir/arn1.rb") || return 1
  _b=$(sws desugar_alias_runtime_names -c -o "$jdir/arn2.c" "$jdir/arn2.rb") || return 1
  _c=$(sws desugar_alias_runtime_names -c -o "$jdir/arr1.c" "$jdir/arr1.rb") || return 1
  _d=$(sws desugar_alias_runtime_names -c -o "$jdir/arr2.c" "$jdir/arr2.rb") || return 1
  grep -q '__al_stale' "$jdir/arr2.c" || {
    echo "scale-test: missing alias_method run-time name flags"
    return 1
  }
  awk -v a="$_a" -v b="$_b" -v c="$_c" -v d="$_d" -v lim="$ALIAS_RUNTIME_NAMES_LIMIT" 'BEGIN {
    if (a <= 0 || c <= 0) exit 1
    r = b / a; s = d / c
    printf "scale-test: run-time alias_method work at 2x the defs is %.2fx without one, %.2fx with one (limit %.2f)\n", r, s, lim
    exit (r > lim || s > lim)
  }' || {
    echo "scale-test: FAIL (desugar_alias_runtime_names gathered names without a run-time alias_method, or searched them in a list)"
    return 1
  }
}

case_ffi() {
  if [ "$SPINEL_INT_BITS" = 32 ]; then
    echo "scale-test: the FFI legs skipped (a 32-bit target: the ffi package lays out pointers and long as 64-bit)"
    return 0
  fi
  gen ffi_library_calls 400 lc4.rb || return 1
  _lcs="an_desugar_register an_class_structure"
  _lca=$(sws "$_lcs" -c -o "$jdir/lc4.c" "$jdir/lc4.rb") || return 1
  if ! grep -q '^/\* SPINEL_LINK_OBJ: .*packages/ffi/sp_ffi\.o \*/$' "$jdir/lc4.c"; then
    echo "scale-test: the FFI legs skipped (the counting compiler's C has no FFI link marker: the builtin FFI DSL answered)"
    return 0
  fi
  gen ffi_library_calls 800 lc8.rb || return 1
  gen ffi_library_calls "400 plain" lp4.rb || return 1
  gen ffi_library_calls "800 plain" lp8.rb || return 1
  _lcb=$(sws "$_lcs" -c -o "$jdir/lc8.c" "$jdir/lc8.rb") || return 1
  _lpa=$(sws "$_lcs" -c -o "$jdir/lp4.c" "$jdir/lp4.rb") || return 1
  _lpb=$(sws "$_lcs" -c -o "$jdir/lp8.c" "$jdir/lp8.rb") || return 1
  awk -v na="$_lca" -v nb="$_lcb" -v ta="$_lpa" -v tb="$_lpb" -v lim="$FFI_LIBRARY_CALLS_LIMIT" 'BEGIN {
    a = na - ta; b = nb - tb
    if (a <= 0 || b <= 0) {
      printf "scale-test: FAIL (the FFI programs cost no more than the plain ones, %d - %d and %d - %d: the difference measures nothing; see test/scale/ffi_library_calls.sh)\n", na, ta, nb, tb
      exit 2
    }
    r = b / a
    printf "scale-test: FFI library module work at 2x the classes is %.2fx (%d, %d units; limit %.2f)\n", r, a, b, lim
    exit (r > lim)
  }'
  _rc=$?
  if [ "$_rc" -eq 1 ]; then
    echo "scale-test: FAIL (each question whether a name is an FFI library module walked the whole table: see ffi_library_module)"
    return 1
  elif [ "$_rc" -ne 0 ]; then
    return "$_rc"
  fi
  case_ratio -s an_class_structure ffi_dynamic_calls "512 bare" "1024 bare" "$FFI_DYNAMIC_CALLS_LIMIT" \
    "dynamic FFI call work at 2x the calls is" \
    "a question whether a class is an FFI library module, asked after each rewrite, walked the table again: see rewrite_ffi_dynamic_calls"
}

shquote() {
  case "$1" in
    *"'"*)
      _sq=$(printf '%sX\n' "$1" | sed "s/'/'\\\\''/g")
      printf "'%s'" "${_sq%X}"
      ;;
    *) printf "'%s'" "$1" ;;
  esac
}

njobs=0
add_job() {
  njobs=$((njobs + 1))
  _f="$tmp/job_$njobs.sh"
  : > "$_f"
  for _arg in "$@"; do
    printf '%s ' "$(shquote "$_arg")" >> "$_f"
  done
  printf '\n' >> "$_f"
}

# Register all scaling checks (slowest whole-compile checks first so parallel
# workers saturate immediately and minimize tail latency).
add_job case_gen_front_and_cg
add_job case_ratio -L 4.00 call_shapes 25 100 "$CALL_SHAPES_LIMIT" \
  "call-shape work at 4x the units, compiled to C, is" \
  "a binding or block-typing pass grew superlinearly: it rescans per call site or argument, see test/scale/call_shapes.sh"
add_job case_ratio cond_defs 800 3200 "$COND_DEFS_CPU_LIMIT" \
  "open method history work at 4x the histories is" \
  "the open histories' asks or makes did work the count does not see once per history, such as a whole-program map: see ver_entries_build"
add_job case_ratio class_macros_one "2000 written" 2000 "$CLASS_MACROS_ONE_LIMIT" \
  "one class of macro calls against its methods written out is" \
  "a row visited the whole class body per macro call: see lower_later and lower_span"
add_job case_mixin_dag
add_job case_ratio output_block_calls 200 400 2.30 \
  "output-call block work at 2x the calls is" \
  "each output call with a block walked the program's calls: see program_names_read"
add_job case_ratio hash_store_boxed 64 128 2.20 \
  "boxed Hash store work at 2x the methods is" \
  "a boxed Hash store rescanned unrelated method bodies"
add_job case_ratio pivs_aliases 64 128 2.20 \
  "boxed-receiver alias work at 2x the writes is" \
  "the boxed-receiver walk revisited local writes along every alias path"
add_job case_timeout test/scale/hash_literal_sources_fanout.rb \
  "the hash-literal source walk revisited call sites along every path"
add_job case_timeout -g symbol_walk_mutations 3000 symbol_walk_mutations \
  "a Symbol walk read every container-changing call for each local it reached, see psb_mutations"
add_job case_timeout test/share/bang_chain_held_receiver.rb \
  "a bang chain over a held receiver was asked once per path to each link, see strbuf_bang_self_local"
add_job case_timeout -d 64 test/string_append_chain_long.rb \
  "repr_of of a link of an append chain asked repr_of of the link below it twice, see repr_recv_boxed and strh_handle_call"
add_job case_timeout test/string_concat_chain_long.rb \
  "a concat chain's receiver was emitted twice per link, see emit_recv_snapshot"
add_job case_timeout -g shovel_chain 3000 -s 8192 shovel_chain \
  "a 3000-link << chain did not compile with an 8 MiB stack"
add_job case_timeout test/poly_user_operator_nested_arg.rb \
  "repeated inference of nested builtin arguments in poly_user_operator_nested_arg"
add_job case_timeout test/builtin_arm_results.rb \
  "repeated inference of nested builtin arguments in builtin_arm_results"
add_job case_ratio ie_forward_chain 2 4 "$IE_FORWARD_LIMIT" \
  "instance_eval forwarding work at 2x the wrappers is" \
  "the instance_eval forwarding walk grew superlinearly in the wrapper classes, see build_ie_map"
add_job case_ratio boxed_method_wrappers 50 200 "$BOXED_METHOD_WRAPPERS_LIMIT" \
  "boxed method wrappers" "a wrapper of a boxed Method walks the program again"
add_job case_ratio alias_receivers 400 800 "$ALIAS_RECEIVERS_LIMIT" \
  "alias receiver work at 2x the uses is" \
  "an alias receiver's ask rebuilt the load record, see const_node_class_index"
add_job case_ratio alias_raise_targets 400 800 "$ALIAS_RAISE_LIMIT" \
  "alias raise and rescue work at 2x the sites is" \
  "a raised or rescued alias's ask rebuilt the load record, see const_node_match_class"
add_job case_ratio new_block_sites 100 200 "$NEW_BLOCK_SITES_LIMIT" \
  "new-with-a-block work at 2x the sites is" \
  "a site's ask walked the program's calls again, see an_new_keeps_return"
add_job case_ratio -f --emit-rbs -L 4.00 str_chain 100 400 "$STR_CHAIN_LIMIT" \
  "the analysis of a String chain at 4x the links is" \
  "the analysis grew superlinearly in the length of a chain: infer_type re-inferred the chain per node, see infer_memo_boundary and SPINEL_IMEMO=shadow, #8852"
add_job case_ratio engine_folds 4000 8000 "$ENGINE_FOLDS_LIMIT" \
  "engine-check folds at 2x the checks are" \
  "retyping nodes grew superlinearly: the kind index moved ids per retyped node, see nki_apply_moves"
add_job case_ratio answer_call_chain 6 12 "$ANSWER_CALL_CHAIN_LIMIT" \
  "the walk from a row store through 2x the methods answering calls is" \
  "the walk from a row store followed a call once per path to it: see container_call_seen"
add_job case_ratio -t 20 block_call_chain 10 20 "$BLOCK_CALL_CHAIN_LIMIT" \
  "a chain of block calls of names a class defines at 2x the links is" \
  "a chain of block calls read the links below each link again, see g_prmemo and a_call_lifts_block"
add_job case_ratio nil_elem_mark_chain 4 8 "$NIL_ELEM_MARK_LIMIT" \
  "the nil-element back-mark walk through 2x the methods is" \
  "nf_elem_mark_back revisited nodes exponentially across paths: see vo_walk_run"
add_job case_ratio seed_value_chain 3 6 "$SEED_VALUE_CHAIN_LIMIT" \
  "the seed value-only walk through 2x the methods is" \
  "seed_value_only revisited nodes exponentially across paths: see VoMemo"
add_job case_ratio method_leaves_alias 200 400 "$METHOD_LEAVES_LIMIT" \
  "whole-compile work at 2x method arms and callers is" \
  "whole-compile work grew superlinearly, e.g. method_value_leaves rescanning per call site: see comp_method_leaves"
add_job case_ratio object_overrides 200 400 "$OBJECT_OVERRIDES_LIMIT" \
  "whole-compile work at 2x Object methods and Array reopenings is" \
  "whole-compile work grew superlinearly, e.g. the program walked per Object def and reopening: see mo_index_build"
add_job case_ratio proc_reach_dag 4 8 "$PROC_REACH_DAG_LIMIT" \
  "proc_literals_reaching through 2x the local-reassignment chain is" \
  "proc_literals_reaching revisited locals exponentially across paths: see vo_walk_run"
add_job case_arr_box_seed_dag
add_job case_ratio nullable_elem_dag 2 4 "$NULLABLE_ELEM_DAG_LIMIT" \
  "the nullable-element expression walk through 2x the methods is" \
  "nullable_int_elem_expr revisited nodes exponentially across paths: see vo_walk_run"
add_job case_ratio src_walk_dag 2 4 "$SRC_WALK_DAG_LIMIT" \
  "the container-source widening walk through 2x the methods is" \
  "SrcWalk revisited nodes exponentially across paths: see VoMemo"
add_job case_ratio send_container_chain 12 24 "$SEND_CONTAINER_CHAIN_LIMIT" \
  "the search for a computed send name at 2x the container chains is" \
  "the search for a computed name searched a container once per path to it: see g_crh_seen"
add_job case_ratio send_container_fanout 50 100 "$SEND_CONTAINER_FANOUT_LIMIT" \
  "the search for a computed send name at 2x the fanned-out container chains is" \
  "the search for a computed name walked every container again for each send: see container_read_holds_computed"
add_job case_ratio splices 200 400 "$SPLICES_LIMIT" \
  "splice work at 2x the splices is" \
  "a splice or a class_eval graft rescanned the program: see host_splice, lower_span and SceConsts"
add_job case_ratio concern_hooks 100 200 "$CONCERN_HOOKS_LIMIT" \
  "Concern hook work at 2x the modules is" \
  "an expanded hook read the program again: see desugar_class_value_class_eval, an_calls_named_first and lr_feat_name_called"
add_job case_ratio ie_table_storers 200 400 "$IE_TABLE_STORERS_LIMIT" \
  "stored-block trace work at 2x the storing methods is" \
  "a receiver's table key read every local write of the program: see ie_local_table_key and an_local_writes_named_first"
add_job case_ratio class_ivars 100 200 "$CLASS_IVARS_LIMIT" \
  "instance variable work at 2x the classes is" \
  "a reader of an instance variable read the writes of each class: see ivar_owner_write_ids"
add_job case_ratio bare_gets_callers 7 14 "$BARE_GETS_CALLERS_LIMIT" \
  "bare gets work at 2x the callers is" \
  "a def's callers were asked again for each path to it: see bare_def_on_main"
add_job case_ratio class_macros 100 200 "$CLASS_MACROS_LIMIT" \
  "class-body macro work at 2x the calls is" \
  "a class-body macro's splice rebuilt a whole-program fact: see ct_macro_form and host_splice"
add_job case_ratio -s "prepare_class_headers elab_prov_apply elab_header_owner qualify_colliding_reads elab_const_keys" \
  const_collisions 400 800 "$CONST_COLLISIONS_LIMIT" \
  "colliding constant work at 2x the classes is" \
  "the colliding constants' steps grew superlinearly: see prepare_class_headers, elab_prov_apply, elab_header_owner, qualify_colliding_reads and elab_const_keys"
add_job case_ratio const_fall_out 200 400 "$CONST_FALL_OUT_LIMIT" \
  "constant fall-out work at 2x the reads is" \
  "desugar_const_fall_out rebuilt the load record for each read it rewrote"
add_job case_ratio class_macro_state 200 400 "$CLASS_MACRO_STATE_LIMIT" \
  "class-body macro state work at 2x the calls is" \
  "a macro call followed the class's state from the body's start: see ct_class_state"
add_job case_ratio class_macro_ivars 200 400 "$CLASS_MACRO_IVARS_LIMIT" \
  "class-body macro work at 2x the instance variables is" \
  "a macro call's copy of the class's state was searched for each name: see ct_ivs_copy"
add_job case_ratio class_macro_left_calls 100 200 "$CLASS_MACRO_LEFT_CALLS_LIMIT" \
  "class-body macro left call work at 2x the classes and calls is" \
  "a macro call walked the program for what a call left as written touches: see ct_macro_touches"
add_job case_ratio dot_forwarders 200 400 "$DOT_FORWARDERS_LIMIT" \
  "same-name forwarder work at 2x the classes is" \
  "each forwarder read the program again for its callers: see fwd_call_counts_but"
add_job case_ratio nested_sends 2 4 "$NESTED_SENDS_LIMIT" \
  "nested computed send work at 2x the depth is" \
  "the arms of a send shared an argument that is a send itself: see desugar_nested_sends"
add_job case_ratio class_value_blocks 4 8 "$CLASS_VALUE_BLOCKS_LIMIT" \
  "nested class value block work at 2x the depth is" \
  "a copied block held calls that were copied again: see desugar_cls_value_blocks"
add_job case_ratio class_value_splat_blocks 4 8 "$CLASS_VALUE_SPLAT_BLOCKS_LIMIT" \
  "nested class value block work with splats at 2x the depth is" \
  "a splatted call in a copied block has no helper: see csb_argc"
add_job case_ratio cond_defs 200 400 "$COND_DEFS_LIMIT" \
  "open method history work at 2x the histories is" \
  "the open histories' entries or their cell writes grew superlinearly: see ver_named_one and ver_cells_write"
add_job case_ratio uncalled_definer 200 400 "$UNCALLED_DEFINER_LIMIT" \
  "method versions beside an uncalled definer at 2x the methods is" \
  "each call of a class body asked the defs of its callees again: see lr_opaque_unread"
add_job case_diff -f --emit-rbs -c class_qualification "400 nested" "800 nested" "400 top" "800 top" "$CLASS_QUAL_LIMIT" \
  "nested class qualification work at 2x the classes is" \
  "the nested classes" \
  "the work of the nested classes grew superlinearly: qualify_colliding_classes asked every call about each class's native_struct declaration, see qc_native_leaf_declared"
add_job case_ratio singleton_defs 400 800 "$SINGLETON_DEFS_LIMIT" \
  "singleton def check work at 2x the defs, compiled to C, is" \
  "the arity check of a call scanned the singleton defs: see singleton_def_of"
add_job case_ratio unplaced_definers 200 400 "$UNPLACED_DEFINERS_LIMIT" \
  "unplaced definer work at 2x the bodies is" \
  "the extents of the bodies without a load point, or a run predicate over them, grew superlinearly: see lr_extents and lr_in_body"
add_job case_ratio -f --emit-rbs struct_blocks 100 200 "$STRUCT_BLOCKS_LIMIT" \
  "Struct block anonymity work at 2x the blocks is" \
  "the anonymity pass scanned the program per call of a Struct block: see block_only_declares"
add_job case_mm_conversions
add_job case_ratio module_functions 100 200 "$MODULE_FUNCTIONS_LIMIT" \
  "module function work at 2x the modules is" \
  "a module function's copy or its mapping to the def grew superlinearly: see ct_def_version and mf_copy_entries"
add_job case_ratio module_functions "100 read" "200 read" "$MODULE_FUNCTIONS_LIMIT" \
  "kept extend copy work at 2x the modules is" \
  "the calls that meet an extend's version were asked superlinearly: see elab_version_met"
add_job case_diff shadowed_extends 400 800 "400 plain" "800 plain" "$SHADOWED_EXTENDS_LIMIT" \
  "shadowed extend work at 2x the classes is" \
  "the shadowing classes" \
  "each shadowing question read every call of the name: see lr_readers"
add_job case_diff explicit_mixins 200 400 "200 plain" "400 plain" "$EXPLICIT_MIXINS_LIMIT" \
  "explicit mixin work at 2x the classes is" \
  "the mixed-in classes" \
  "the mixins grew superlinearly: a walk of the program per mixin statement, see erm_declared_as, or the load record's cells rewritten per copy, see elab_hold"
add_job case_diff include_copies 200 400 "200 plain" "400 plain" "$INCLUDE_COPIES_LIMIT" \
  "include copy work at 2x the classes is" \
  "the including classes" \
  "the rebound marks walked every call of the program once per method an include copies: see ie_rb_scan"
add_job case_dispatch_table_local
add_job case_ratio own_method_writes 400 800 "$OWN_METHOD_WRITES_LIMIT" \
  "own-method write work at 2x the writes is" \
  "each write of a local from a method of the program walked every call for what may define the name: see nb_name_def_only"
add_job case_diff block_conditions 200 400 "200 plain" "400 plain" "$BLOCK_CONDITIONS_LIMIT" \
  "block condition work at 2x the methods is" \
  "the block conditions" \
  "the block_given? rewrite walked the whole table for each method's block parameter: see an_phase_class_structure"
add_job case_ratio table_loop_consts 200 400 "$TABLE_LOOP_CONSTS_LIMIT" \
  "table loop constant work at 2x the classes is" \
  "each loop over a constant table walked the whole program for the constant: see dmu_name_clear"
add_job case_ratio yield_super_calls 200 400 "$YIELD_SUPER_CALLS_LIMIT" \
  "yielding methods reached by super at 2x the classes is" \
  "each yielding method walked the calls of its name or the supers: see pf_calls_want and yvt_sup_index"
add_job case_ratio -s an_pre_fixpoint face_landings 400 800 "$FACE_LANDINGS_LIMIT" \
  "visibility face work at 2x the landing classes is" \
  "each class a call may land on asked lookups that answer the same for every class: see ct_face_for"
add_job case_ratio -s an_class_structure inherited_class_calls 200 800 "$INHERITED_CLASS_CALLS_LIMIT" \
  "inherited class method lookup work at 4x the classes is" \
  "each class-body call scanned every scope per ancestor for its name: see smx_scan"
add_job case_ratio -s an_class_structure rescue_shared_name 200 800 "$RESCUE_SHARED_NAME_LIMIT" \
  "rescue binding work at 4x the arms of one name is" \
  "each rescue arm asked again what its name's arms share, or walked every begin for its own: see type_rescue_bindings"
add_job case_ratio -s desugar_missing_method_calls missing_method_sites 400 800 "$MISSING_METHOD_SITES_LIMIT" \
  "missing-method split work at 2x the call sites is" \
  "desugar_missing_method_calls's counted work grew faster than its call sites, as where an undef ask rebuilt the map per site outside the plan frame: see cplan_undef_at and cplan_undef_before"
add_job case_long_chain_asks
add_job case_ratio -s cg_refl_method_defined refl_method_table 200 400 "$REFL_METHOD_TABLE_LIMIT" \
  "method_defined? table work at 2x the classes is" \
  "emit_refl_method_defined asked every class for every name of the table: see md_chain_class"
add_job case_ratio const_get_classes "100 one" 100 "$CONST_GET_CLASSES_LIMIT" \
  "computed const_get work on N classes over one class is" \
  "computed const_get calls on classes without constants had arms of their own: see cg_plain"
add_job case_ratio -s desugar_mutator_recv_rebind -t 20 mutator_arg_methods 40 80 "$MUTATOR_ARG_METHODS_LIMIT" \
  "mutator receiver rebind work at 2x the classes of one body is" \
  "desugar_mutator_recv_rebind asked every method of a name again at each call of the name: see mrr_callee_assigns"
add_job case_ratio local_proc_forwards 800 1600 "$LOCAL_PROC_FORWARDS_LIMIT" \
  "work at 2x the local-proc block passes is" \
  "a question about a forwarded local indexed the program again after each rewrite: see fwa_fill"
add_job case_ratio -s desugar_builtin_enum_calls boxed_class_enum_calls 80 160 "$BOXED_CLASS_ENUM_CALLS_LIMIT" \
  "boxed Enumerable call split work at 2x the classes and call sites is" \
  "desugar_builtin_enum_calls asked whether a boxed receiver holds a Class value between its rewrites, each ask building the receiver walk's indexes again, or asked every class for an arm at each call: see poly_recv_cmethod_answers and enum_arm_classes"
add_job case_ratio -s an_reconcile_check widen_nullable_hashes 50 100 "$WIDEN_NULLABLE_HASHES_LIMIT" \
  "nullable Hash widening work at 2x the methods is" \
  "widen_nullable_keyed_hash_literals rescanned the program per Hash site: see WnhSlots"
add_job case_ratio -s an_storage string_shl_storage 200 400 "$STRING_SHL_STORAGE_LIMIT" \
  "frozen-string << check work at 2x the methods is" \
  "an_phase_storage scanned the whole table per << call: see warn_frozen_string_shl"
add_job case_ratio -s an_reconcile_check -f "--int-overflow=promote -c" reconcile_widening 100 200 "$RECONCILE_WIDENING_LIMIT" \
  "reconcile-check widening work at 2x the classes is" \
  "an_phase_reconcile_check rescanned all CallNodes per widened scope"
add_job case_ratio -s an_method_backstops container_literal_binds 200 400 "$CONTAINER_LITERAL_BINDS_LIMIT" \
  "container-literal work at 2x the parameter bindings is" \
  "the container literals a binding asks were walked again after each parameter type set, see container_kept"
add_job case_ratio -s make_type_clones -g 'pick119_ts1(' -m 'missing type clone' type_clone_sites 60 120 2.30 \
  "type clone work at 2x the methods is" \
  "make_type_clones scanned unrelated calls per method"
add_job case_ratio -s an_desugar_register engine_absent_guards 100 200 "$ENGINE_ABSENT_GUARDS_LIMIT" \
  "engine-absent guard work at 2x the guards is" \
  "desugar_engine_branches rescanned the table per guard: see EngineAbsIx"
add_job case_ratio -s an_desugar_register held_code_asks 100 200 "$HELD_CODE_ASKS_LIMIT" \
  "held-code ask work at 2x the methods is" \
  "the load record walked the program's stored code, or asked what the runtime calls back, again for each body a def ask reads: see lr_asked_drop"
add_job case_ratio class_value_class_evals 200 400 "$CLASS_VALUE_CLASS_EVALS_LIMIT" \
  "class_eval on a class value work at 2x the methods is" \
  "program_defines_name scanned every node for each class_eval on a class value"
add_job case_ratio -s desugar_builtin_enum_calls late_own_enum_method 20 40 "$LATE_OWN_ENUM_METHOD_LIMIT" \
  "a late Enumerable method's call work at 2x the classes is" \
  "an arm of a split Enumerable call was split again by every class: see bec_keep_split_marks"
add_job case_ratio -s an_unread_returns unread_name_sites 200 400 "$UNREAD_NAME_SITES_LIMIT" \
  "unread-returns work at 2x the methods of a name and its reading calls is" \
  "cplan_value_may_reach scanned every class for a method's class family per reading call"
add_job case_ratio -s an_pre_fixpoint method_defined_readers 200 400 "$METHOD_DEFINED_READERS_LIMIT" \
  "method_defined? survey work at 2x the classes is" \
  "the presence survey walked every class for each method_defined? of a class value and each name: see ver_next_class"
add_job case_ratio class_method_defined 200 400 "$CLASS_METHOD_DEFINED_LIMIT" \
  "work at 2x the classes that ask their own method_defined? of a run-time name is" \
  "each class asked each versioned name of the program: see ver_names_of_class"
add_job case_ratio -s an_desugar_register computed_definer_macros 200 400 "$COMPUTED_DEFINER_MACROS_LIMIT" \
  "computed definer macro work at 2x the macros is" \
  "the scope walk scanned the program again for each define_method of a computed name it made a NameError: see umk_edit_begin"
add_job case_ratio definer_param_names 200 400 "$DEFINER_PARAM_NAMES_LIMIT" \
  "definer parameter name work at 2x the classes is" \
  "each definer named by a parameter walked the whole program: see ct_names_build"
add_job case_ratio bare_new_versions 200 400 "$BARE_NEW_VERSIONS_LIMIT" \
  "bare-new version work at 2x the classes is" \
  "a call on a bare new in a class method was asked of each class that defines its name: see ct_self_new_class"
add_job case_ratio -s desugar_nilable_object_nil_methods nilable_object_nil_methods 100 200 "$NILABLE_OBJECT_NIL_METHODS_LIMIT" \
  "nilable-object nil-method work at 2x the classes is" \
  "desugar_nilable_object_nil_methods rescanned all AST nodes or local/ivar/new writes per candidate"
add_job case_ratio -s desugar_enum_walk_calls -g '__enumw_map' -m 'missing __enumw_map rewrite' enum_walk_calls 200 800 "$ENUM_WALK_CALLS_LIMIT" \
  "enum-walk desugar work at 4x unrelated calls is" \
  "desugar_enum_walk_calls rescanned all CallNodes per fixpoint round"
add_job case_ratio -s desugar_print_last_line print_last_line 200 800 "$PRINT_LAST_LINE_LIMIT" \
  "print-last-line desugar work at 4x unrelated calls is" \
  "desugar_print_last_line rescanned the AST in program_may_define_print per round"
add_job case_alias_runtime_names
add_job case_ratio -s desugar_slice_callable_pattern slice_callable_pattern 200 800 "$SLICE_CALLABLE_PATTERN_LIMIT" \
  "slice-callable-pattern desugar work at 4x unrelated calls is" \
  "desugar_slice_callable_pattern scanned all CallNodes per fixpoint round"
add_job case_ratio exc_attr_writers 100 200 "$EXC_ATTR_WRITERS_LIMIT" \
  "rescued-value attribute write work at 2x the exception classes is" \
  "a write on a rescued value asked each exception class for its writer again, see exc_writer_classes"
add_job case_ratio exc_private_responds 100 200 "$EXC_PRIVATE_RESPONDS_LIMIT" \
  "rescued-value respond_to? work at 2x the classes that make the method private is" \
  "a respond_to? on a rescued value asked each exception class and class body again, see cplan_exc_respond"
add_job case_ratio extended_class_responds 400 800 "$EXTENDED_CLASS_RESPONDS_LIMIT" \
  "run-time respond_to? work at 2x the classes beside an extended one is" \
  "an extend anywhere had every class asked for the versions of every name on its class side, see ver_cside_steps"
add_job case_ratio -s desugar_dyn_parent_class_leaf const_path_reads 250 500 "$CONST_PATH_READS_LIMIT" \
  "constant path reads at 2x the classes and paths are" \
  "each constant path counted every class's name before its root was asked, see dyn_path_value_root"
add_job case_ratio -t 20 cmethod_cycles 20 40 "$CMETHOD_CYCLES_LIMIT" \
  "receiving-class work at 2x a cycle of bare class-method calls is" \
  "a class method in a cycle of bare calls was worked out again on each path into it: see cm_self_cls_visit"
add_job case_ratio -t 20 block_forward_cycles 20 40 "$BLOCK_FORWARD_CYCLES_LIMIT" \
  "block-value work at 2x a cycle of each methods handing their block on is" \
  "a method whose block-value answer rested on a cycle was searched again on each path into it: see cplan_block_value_ignored"
add_job case_ratio -t 20 merge_answer_cycles 20 40 "$MERGE_ANSWER_CYCLES_LIMIT" \
  "boxed-Array source work at 2x a cycle of merge methods answering each other is" \
  "a boxed-Array source walk kept no record for a visit that came back to one still running and walked the cycle again on each path into it: see widen_boxed_array_sources"
add_job case_ratio -s cg_methods root_word_args 6 12 "$ROOT_WORD_ARGS_LIMIT" \
  "method emission work at 2x the conditional private calls nested in arguments is" \
  "both arms of a visibility guard emitted the nested argument: see emit_root_word_refusal"
add_job case_ratio -s cg_methods boxed_class_aref 100 200 "$BOXED_CLASS_AREF_LIMIT" \
  "boxed [] emission work at 2x the methods is" \
  "a boxed [] re-entry made the next boxed call walk the whole table: see program_has_basic_object and pivs_local_escapes"
add_job case_ratio -s cg_methods boxed_aref_self_calls 100 200 "$BOXED_AREF_SELF_CALLS_LIMIT" \
  "boxed [] beside a dispatch on self at 2x the methods is" \
  "a call renamed by a boxed [] re-entry made the dispatch on self walk every method body: see self_only_facts"
add_job case_ffi

# Spawn SCALE_JOBS workers, each claiming a job by creating its file (noclobber opens it exclusively). Not by mkdir:
# uutils' mkdir looks first and can answer success to two callers, and a job run twice at once fails on its own files.
w=0
while [ "$w" -lt "$SCALE_JOBS" ] && [ "$w" -lt "$njobs" ]; do
  w=$((w + 1))
  (
    child_pid=
    trap '[ -n "$child_pid" ] && { kill_tree "$child_pid"; wait "$child_pid" 2>/dev/null || :; rm -f "$tmp/j_$i.pid"; }; exit 143' TERM
    trap '[ -n "$child_pid" ] && { kill_tree "$child_pid"; wait "$child_pid" 2>/dev/null || :; rm -f "$tmp/j_$i.pid"; }; exit 130' INT
    i=1
    while [ "$i" -le "$njobs" ]; do
      [ -f "$tmp/abort" ] && break
      if ( set -C; : >"$tmp/claim_$i" ) 2>/dev/null; then
        jdir="$tmp/j_$i"
        mkdir -p "$jdir"
        ( . "$tmp/job_$i.sh" ) >"$tmp/j_$i.out" 2>&1 &
        child_pid=$!
        printf '%s\n' "$child_pid" > "$tmp/j_$i.pid"
        if wait "$child_pid"; then
          : >"$tmp/j_$i.ok"
        else
          printf '%s\n' "$?" >"$tmp/j_$i.fail"
          : >"$tmp/abort"
        fi
        rm -f "$tmp/j_$i.pid"
        child_pid=
      fi
      i=$((i + 1))
    done
  ) &
  worker_pids="$worker_pids $!"
done

wait $worker_pids
worker_pids=

# Emit results in deterministic registration order, stopping at the first
# failure so the last two `scale-test:` lines name the failing check and reason
# (relied on by .github/workflows/scale-test.yml). If no job recorded .fail,
# still require every job to have written .ok so killed workers never pass.
has_fail=0
i=1
while [ "$i" -le "$njobs" ]; do
  if [ -f "$tmp/j_$i.fail" ]; then
    has_fail=1
    break
  fi
  i=$((i + 1))
done

i=1
while [ "$i" -le "$njobs" ]; do
  [ -f "$tmp/j_$i.out" ] && cat "$tmp/j_$i.out"
  if [ -f "$tmp/j_$i.fail" ]; then
    if ! grep -Eq '^scale-test: (FAIL|missing )' "$tmp/j_$i.out" 2>/dev/null; then
      _frc=$(cat "$tmp/j_$i.fail" 2>/dev/null)
      echo "scale-test: FAIL (job $i exited ${_frc:-1} without diagnostic)"
    fi
    exit 1
  fi
  if [ "$has_fail" -eq 0 ] && [ ! -f "$tmp/j_$i.ok" ]; then
    echo "scale-test: FAIL (job $i did not complete)"
    exit 1
  fi
  i=$((i + 1))
done
