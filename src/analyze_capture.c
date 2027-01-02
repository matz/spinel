/* analyze_capture.c -- proc capture detection: the locals a block or lambda
   closes over (mark_proc_captures, mark_env_captures), which blocks are
   lifted to a Proc or kept by their callee (a_call_lifts_block,
   an_mark_kept_blocks), and the bigint loop-variable detection that runs
   beside it. Moved from analyze.c unchanged. */
#include "cext_bridge.h"
#include "method_table_check.h"
#include <assert.h>
#include <stdint.h>
#include <limits.h>
#include <ctype.h>
#include "analyze_internal.h"
#include "implicit_calls.h"
#include "builtin_ops.h"
#include "repr.h"
#include "order_plan.h"
#include "decide.h"
#include "call_plan.h"
#include "timing.h"
#include "value_origin.h"
#include "value_pos.h"
#include "builtin_names.h"
#include "holder.h"

/* ---- proc capture detection (closures) ----
   A local read inside a proc body that isn't bound by the proc (param or a
   local the body itself writes) is a captured/free variable; its enclosing
   local must live in a heap cell so the closure and the enclosing scope share
   mutable storage. Mark those enclosing locals is_cell. */
/* ANameSet: moved to analyze_internal.h */
int aname_has(ANameSet *s, const char *nm) {
  return !nm || sp_namelist_has(s, nm);
}
void aname_add(ANameSet *s, const char *nm) {
  sp_namelist_add(s, nm, 8);
}
/* Mark every node id in the subtree (crossing nested blocks: a node inside an
   inner block is still "inside a proc"). */
void a_mark_subtree(Compiler *c, int id, char *inproc) {
  if (id < 0) return;
  inproc[id] = 1;
  int nr = nt_num_refs(c->nt, id);
  for (int i = 0; i < nr; i++) { int ch = nt_ref_at(c->nt, id, i); if (ch >= 0) a_mark_subtree(c, ch, inproc); }
  int na = nt_num_arrs(c->nt, id);
  for (int i = 0; i < na; i++) { int n = 0; const int *ids = nt_arr_at(c->nt, id, i, &n); for (int k = 0; k < n; k++) if (ids[k] >= 0) a_mark_subtree(c, ids[k], inproc); }
}
/* Count this subtree's nodes into `cnt` (one pass per proc body gives every
   node the number of proc bodies covering it, i.e. its nesting depth). */
static void a_count_subtree(Compiler *c, int id, int *cnt, int depth) {
  if (id < 0 || depth > 400) return;
  cnt[id]++;
  { int _ch; for (NtChildIter _ci = nt_children(c->nt, id); nt_child_next(c->nt, &_ci, &_ch); ) a_count_subtree(c, _ch, cnt, depth + 1); }
}

/* Stamp every node in the subtree with `owner` (a proc-create node id). */
static void a_stamp_subtree(Compiler *c, int id, int *owner_of, int owner, int depth) {
  if (id < 0 || depth > 400) return;
  owner_of[id] = owner;
  { int _ch; for (NtChildIter _ci = nt_children(c->nt, id); nt_child_next(c->nt, &_ci, &_ch); ) a_stamp_subtree(c, _ch, owner_of, owner, depth + 1); }
}

/* Names used (read or written) anywhere in the proc/fiber body, INCLUDING
   nested blocks. A nested block (`Fiber.new { 3.times { |i| acc += i } }`) is
   inlined into the same flat C function as the body, so a use of an enclosing
   local there must still be seen as a capture. A nested block's own params /
   locals are collected too, but the caller's `owned` test (which requires a
   non-proc write in the enclosing scope) classifies them as block-local, not
   captures, so they are harmless. */
void a_collect_used(Compiler *c, int id, ANameSet *out) {
  if (id < 0) return;
  NodeKind ty_k = nt_kind(c->nt, id);
  if (ty_k == NK_NONE) return;
  if (nt_is_lvar_kind(ty_k)) aname_add(out, nt_str(c->nt, id, "name"));
  /* Yield and block_given? read the forwarded block without a local read,
     so a lifted body needs an explicit capture of that parameter. */
  if (an_reads_implicit_block(c->nt, id)) {
    Scope *ys = comp_scope_of(c, id);
    if (ys && scope_yields_by_proc(ys) && ys->blk_param && ys->blk_param[0])
      aname_add(out, ys->blk_param);
  }
  int zs = ty_k == NK_ForwardingSuperNode;
  Scope *fs = zs || ty_k == NK_SuperNode ? comp_scope_of(c, id) : NULL;
  for (int i = 0; zs && fs && i < fs->nparams; i++) aname_add(out, fs->pnames[i]);
  if (fs && fs->blk_param && fs->blk_param[0]) aname_add(out, fs->blk_param);
  { int _ch; for (NtChildIter _ci = nt_children(c->nt, id); nt_child_next(c->nt, &_ci, &_ch); ) a_collect_used(c, _ch, out); }
}
/* Index exactly the slots the frame can share with a nested closure.
   Each binding goes straight into the index, including those past the
   64th parameter. Only first-class Procs bind the call's &block here. */
static void a_index_frame_params(MpIx *ix, const NodeTable *nt, int q, int pn, int all, int proc) {
  if (pn < 0) return;
  const char *lists[] = { "requireds", "optionals", "posts", "keywords" };
  for (int l = 0; l < (all ? 4 : 1); l++) {
    int n = 0;
    const int *ids = nt_arr(nt, pn, lists[l], &n);
    for (int k = 0; k < n; k++) {
      const char *name = nt_str(nt, ids[k], "name");
      if (name) mp_add(ix, name, -1, q);
    }
  }
  const char *refs[] = { "rest", "keyword_rest", "block" };
  for (int r = 0; all && r < (proc ? 3 : 2); r++) {
    int id = nt_ref(nt, pn, refs[r]);
    const char *name = id >= 0 ? nt_str(nt, id, "name") : NULL;
    if (name) mp_add(ix, name, -1, q);
  }
}

/* The names a closure's body reads through a lazy chain held in a local it
   reads (lazy_alias_chain): a force there fuses the chain into the body,
   which then reads what the chain reads, its blocks' own parameters aside
   (those the fused walk binds in the closure's frame). So the scan that
   cells captured locals counts them as read in the body. */
static void a_collect_block_params(Compiler *c, int id, ANameSet *out) {
  const NodeTable *nt = c->nt;
  if (id < 0) return;
  if (nt_kind(nt, id) == NK_BlockNode) {
    int bp = nt_ref(nt, id, "parameters"), pn = bp >= 0 ? nt_ref(nt, bp, "parameters") : -1;
    int rn = 0; const int *reqs = pn >= 0 ? nt_arr(nt, pn, "requireds", &rn) : NULL;
    for (int k = 0; k < rn; k++) aname_add(out, nt_str(nt, reqs[k], "name"));
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, id); nt_child_next(nt, &_ci, &_ch); ) a_collect_block_params(c, _ch, out); }
}
void a_collect_alias_used(Compiler *c, int id, ANameSet *out, int depth) {
  const NodeTable *nt = c->nt;
  if (id < 0 || depth > 8) return;
  if (nt_kind(nt, id) == NK_LocalVariableReadNode) {
    int chain = lazy_alias_chain(c, id);
    if (chain >= 0) {
      ANameSet all = {0}, own = {0};
      a_collect_used(c, chain, &all);
      a_collect_block_params(c, chain, &own);
      for (int k = 0; k < all.n; k++) if (!aname_has(&own, all.v[k])) aname_add(out, all.v[k]);
      free(all.v); free(own.v);
      a_collect_alias_used(c, chain, out, depth + 1);
    }
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, id); nt_child_next(nt, &_ci, &_ch); ) a_collect_alias_used(c, _ch, out, depth); }
}
int a_proc_params_node(Compiler *c, int create) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, create);
  if (k == NK_LambdaNode) return nt_ref(nt, create, "parameters");
  int block = k == NK_BlockNode ? create : nt_ref(nt, create, "block");
  int bp = block >= 0 ? nt_ref(nt, block, "parameters") : -1;
  return bp < 0 ? -1 : nt_ref(nt, bp, "parameters");
}
int a_proc_body(Compiler *c, int create) {
  NodeKind k = nt_kind(c->nt, create);
  int block = k == NK_LambdaNode || k == NK_BlockNode ? create : nt_ref(c->nt, create, "block");
  return block >= 0 ? nt_ref(c->nt, block, "body") : -1;
}
static int a_call_forwards_blk_param(const NodeTable *nt, int nid, const Scope *m) {
  int blk = nt_call_block_arg(nt, nid);
  if (blk < 0) return 0;
  int fwd = nt_ref(nt, blk, "expression");
  if (fwd >= 0) {   /* named `&blk`: only THIS method's block param counts */
    NodeKind fk = nt_kind(nt, fwd);
    const char *fn = fk == NK_LocalVariableReadNode ? nt_str(nt, fwd, "name") : NULL;
    if (!fn || !m->blk_param[0] || !sp_streq(fn, m->blk_param)) return 0;
  }
  return 1;
}
/* A name used inside a proc is captured iff it belongs to the enclosing scope:
   it is an enclosing parameter, or it is assigned somewhere in the enclosing
   scope OUTSIDE any proc body. (A name assigned only inside the proc is a
   proc-local, not a capture -- Ruby's block-local rule.) Captured enclosing
   locals get a heap cell. */
/* A plain block `m(args) { ... }` passed to a method that keeps a real &block
   parameter (not yield-inlined) is lifted to a standalone proc function, so it
   captures enclosing variables exactly like a proc literal. */
/* Does this method hand its own block on to a POLY receiver? The dispatch
   there materializes whatever block reaches it as a real proc, so even though
   the method itself is yield-inlined (its `&blk` calls are spliced at the call
   site), the block passed to it still escapes into that proc and its captures
   need cells. */
static int a_scope_forwards_block_to_poly(Compiler *c, int mi) {
  const NodeTable *nt = c->nt;
  Scope *m = &c->scopes[mi];
  if (!m->blk_param) return 0;
  /* (the scope's calls off the calls-by-scope chain: this and the two walks
     below read every node of the program for each method a block is handed
     to, 2.3 million per ask on a Rails application, half of a sample inside
     the post-fixpoint phase) */
  for (int nid = comp_scall_first(c, mi); nid >= 0; nid = comp_scall_next(c, nid)) {
    if (c->nscope[nid] != mi) continue;
    NodeKind k = nt_kind(nt, nid);
    if (k != NK_CallNode) continue;
    if (!a_call_forwards_blk_param(nt, nid, m)) continue;
    int recv = nt_ref(nt, nid, "receiver");
    if (recv < 0) continue;
    TyKind rt = infer_type(c, recv);
    /* (a class value, `klass.new(&blk)`: its class is the run time's, and the
       initialize it runs may keep the block) */
    if (rt == TY_POLY || (rt == TY_CLASS && !nt_is_const_ref_kind(nt_kind(nt, recv)))) return 1;
    /* Proc and Method calls likewise materialize a forwarded block. */
    if (rt == TY_PROC || (rt == TY_METHOD && is_method_block_call(nt_str(nt, nid, "name")))) return 1;
  }
  return 0;
}

/* The method proc form `s` was cloned from, or -1. */
int proc_form_source(Compiler *c, int s) {
  const Scope *pf = &c->scopes[s];
  return pf->is_proc_form ? pf->pf_source - 1 : -1;
}
/* Is `new` call `id`, which runs yielding initialize `initm`, a step of a
   cycle of constructors (mark_ctor_cycles)? Its own scope, or the method a
   clone holding it was made from, is on the same cycle as initm. */
int ctor_site_on_cycle(Compiler *c, int id, int initm) {
  if (initm < 0 || initm >= c->nscopes || !c->scopes[initm].ctor_cycle) return 0;
  int s = id >= 0 && id < c->nt->count ? c->nscope[id] : -1;
  if (s >= 0 && s < c->nscopes && c->scopes[s].is_proc_form) s = proc_form_source(c, s);
  return s >= 0 && s < c->nscopes && c->scopes[s].ctor_cycle == c->scopes[initm].ctor_cycle;
}

static int a_block_call_target(Compiler *c, int id, int roots, int *cls, int *class_recv,
                               int *have_rt, TyKind *rt_out);
static int a_self_call_override_takes_block(Compiler *c, int id, const char *name, int mi);
static int a_top_def_takes_block(Compiler *c, int id, const char *name);

/* A merge block handed to the runtime sees every source, including
   the values it stored at earlier conflicts. */
int an_hash_merge_source_list(const NodeTable *nt, int id) {
  const char *name = nt_str(nt, id, "name");
  if (!name || (!is_hash_merge_bang(name) && !sp_streq(name, "merge"))) return 0;
  int argc;
  nt_call_args(nt, id, &argc);
  return argc > 1 || nt_args_has_splat(nt, nt_ref(nt, id, "arguments"));
}

static int a_hash_lifts_conflict(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int many = an_hash_merge_source_list(nt, id);
  const char *name = nt_str(nt, id, "name");
  if (!name || (!is_hash_merge_bang(name) && !sp_streq(name, "merge"))) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return 0;
  TyKind rt = infer_type(c, recv);
  if (rt == TY_POLY) return 1;
  if (!many && sp_streq(name, "merge")) return 0;
  if (!ty_is_hash(rt)) return 0;
  if (many || (rt == TY_POLY_POLY_HASH && nt_call_has_block_arg(nt, id))) return 1;
  int argc;
  const int *argv = nt_call_args(nt, id, &argc);
  return argc == 1 && hash_update_layout(rt, infer_type(c, argv[0])) == HASH_UPDATE_RUNTIME;
}

/* Does call id run on an object of a program class other than Object? */
static int a_call_on_object(Compiler *c, int id) {
  int recv = nt_ref(c->nt, id, "receiver"), oc = comp_core_class(c, CORE_OBJECT);
  if (recv < 0 || nt_kind(c->nt, recv) == NK_SelfNode) {
    Scope *ss = comp_scope_of(c, id);
    return ss && ss->class_id >= 0 && ss->class_id != oc && !ss->is_cmethod;
  }
  return ty_is_object(infer_type(c, recv));
}
/* Does scope `mi` hand its block param on to a method that takes a REAL &block
   -- one lowered out of yield-inlining because it recurses (or yields from
   inside a lifted body)? Such a target cannot have the block spliced into it,
   so the block has to be materialized as a proc, and a forwarder in front of
   it cannot splice either. The forwarder is still marked `yields` (forwarding
   is what earns that mark), which is exactly what made a_block_is_lifted call
   the literal block unlifted and leave its captures without cells (#4145). */
static int a_scope_forwards_block_to_lowered(Compiler *c, int mi) {
  const NodeTable *nt = c->nt;
  if (!c->scopes[mi].blk_param) return 0;
  /* Visit each forwarding scope once, even in a cycle. Keep short
     chains local and use the per-scope call index throughout. */
  int local[8] = {mi}, *work = local, n = 1, lifted = 0;
  for (int q = 0; q < n && !lifted; q++) {
    mi = work[q];
    Scope *m = &c->scopes[mi];
    for (int nid = comp_scall_first(c, mi); nid >= 0; nid = comp_scall_next(c, nid)) {
      if (c->nscope[nid] != mi) continue;
      if (nt_kind(nt, nid) != NK_CallNode) continue;
      if (!a_call_forwards_blk_param(nt, nid, m)) continue;
      const char *tn = nt_str(nt, nid, "name");
      if (!tn) continue;
      /* The forwarder's caller owns the conflict Proc's captures and return. */
      if (a_hash_lifts_conflict(c, nid)) { lifted = 1; break; }
      /* Resolve the same target as a literal block, including class
         methods and user-defined new. A boxed send chooses at run time. */
      int tmi = -1;
      int recv = nt_ref(nt, nid, "receiver");
      if (is_new_name(tn) && nt_is_const_ref_kind(nt_kind(nt, recv))) {
        /* A custom new can hand the block to initialize via super.
           Use the same target set as block parameter inference. */
        int several;
        tmi = an_new_block_target(c, nid, &several);
        if (several || ctor_site_on_cycle(c, nid, tmi)) { lifted = 1; break; }
      }
      /* A constant may also hold an instance whose method is named new. */
      if (tmi < 0) {
        int cls, have_rt;
        TyKind rt = TY_UNKNOWN;
        tmi = a_block_call_target(c, nid, 0, &cls, NULL, &have_rt, &rt);
        if (have_rt && rt == TY_POLY && an_user_defines_method(c, tn)) { lifted = 1; break; }
      }
      /* (a method of Object's runs in its proc form, a_call_lifts_block; `class A < Object` finds it on A's own chain) */
      if ((tmi < 0 || (c->scopes[tmi].class_id >= 0 && c->scopes[tmi].class_id == comp_core_class(c, CORE_OBJECT) &&
                       c->scopes[mi].class_id != c->scopes[tmi].class_id)) && a_call_on_object(c, nid) && an_object_method_reached(c, nid, tn) >= 0) { lifted = 1; break; }
      /* (a top-level def a subclass of self's overrides takes it as a proc) */
      if (tmi >= 0 && recv < 0 && c->scopes[tmi].class_id < 0 && a_self_call_override_takes_block(c, nid, tn, tmi)) { lifted = 1; break; }
      if (recv >= 0 && a_top_def_takes_block(c, nid, tn)) { lifted = 1; break; }
      if (tmi < 0 || tmi == mi) continue;
      if (c->scopes[tmi].is_lowered_yield) { lifted = 1; break; }
      if (!c->scopes[tmi].blk_param) continue;
      /* one that keeps its &block and splices nothing takes a proc too: a
         `send(name, &b)` arm, which the forwarder is spliced around */
      if (!c->scopes[tmi].yields && c->scopes[tmi].blk_param[0]) { lifted = 1; break; }
      int seen = 0;
      for (int i = 0; i < n && !seen; i++) seen = work[i] == tmi;
      if (seen) continue;
      if (work == local && n == (int)(sizeof local / sizeof *local)) {
        work = sp_xmalloc((size_t)c->nscopes * sizeof *work);
        memcpy(work, local, sizeof local);
      }
      work[n++] = tmi;
    }
  }
  if (work != local) free(work);
  return lifted;
}

/* Is a block handed to a builtin receiver's reopened yielding method run as
   a real proc? The reopen arms (emit_call_reopen_arms) reach a String's,
   Integer's, Float's, Symbol's, Random's, Fiber's, Thread's, Range's or
   Time's own reopening, then a Hash's, NilClass's, Numeric's, Array's and Object's,
   through the method's proc-form clone with the block as a proc
   (emit_reopen_block_call), not spliced. Its writes to enclosing locals
   need cells: without them `total` in `1.5.twice { |v| total += v }`
   stayed 0, and on an Array or a Hash the block read a nil of its own. */
/* (a method with a named `&b` takes the block as a proc too) */
static int a_scope_takes_block(const Scope *m) {
  return m->yields || (m->blk_param && m->blk_param[0]);
}
static int a_reopen_yielder_takes_block(Compiler *c, int id, TyKind rt, const char *name) {
  if (rt == TY_IO) {
    CplanIOBlock io = cplan_io_block(c, id, name);
    if (io.present) return io.takes;
  }
  int xpf;
  if (cplan_exc_block_arms(c, id, rt, name, &xpf)) return 1;
  int own = core_of_type(rt), oci = own >= 0 ? comp_core_class(c, own) : -1;
  int omi = oci >= 0 ? call_target(c, id, oci, name, 0, NULL) : -1;
  if (omi >= 0 && core_reopen_calls_proc_form(own)) return a_scope_takes_block(&c->scopes[omi]);
  /* true and false: either value's own class's method (cplan_bool_sides) */
  int tmi, fmi;
  if (rt == TY_BOOL && cplan_bool_sides(c, id, &tmi, &fmi))
    return (tmi >= 0 && a_scope_takes_block(&c->scopes[tmi])) || (fmi >= 0 && a_scope_takes_block(&c->scopes[fmi]));
  /* (an Enumerator's or Class's own reopening is called, or spliced,
     without one) */
  if (omi >= 0 && (rt == TY_ENUMERATOR || rt == TY_CLASS))
    return 0;
  int cores[2], n = 0;
  if (ty_is_hash(rt)) cores[n++] = CORE_HASH;
  else if (rt == TY_NIL) cores[n++] = CORE_NILCLASS;
  else if (cplan_numeric_reach(c, id, rt, name)) cores[n++] = CORE_NUMERIC;
  else if (ty_is_array(rt)) cores[n++] = CORE_ARRAY;
  /* (Object's only for a name the builtin itself has no method of: the
     builtin arms take `[x].each { }` ahead of the fallback) */
  const char *bcn = builtin_class_of_type(rt);
  if (!bcn || !builtin_instance_method_known(bcn, name)) cores[n++] = CORE_OBJECT;
  for (int k = 0; k < n; k++) {
    int ci = comp_core_class(c, cores[k]);
    int mi = ci >= 0 ? call_target(c, id, ci, name, 0, NULL) : -1;
    if (mi >= 0) return a_scope_takes_block(&c->scopes[mi]);
  }
  return 0;
}

/* The method of the program's that call id hands its block to, its
   typed target: a bare call's self's (comp_self_call_mi: a class method
   inside one, a top-level def after the class chain), and a bare `new`
   there the class's initialize; a constant naming a class, its class
   method, and with no `def self.new` its initialize for `new`, as for
   `self.new` in a class method (*class_recv then 1, when not NULL); an
   explicit receiver's typed class's; and, with roots, where none answers,
   a method of the root classes every receiver reaches (the plan's). -1 for
   none. *cls is the instance class asked, -1 for a class method or none. */
static int a_node_has_ver_pin(const Compiler *c, int id);

/* Conservative, side-effect-free check for whether cplan_root_reopen_call can
   find a user method for `name` on NilClass/Numeric/Object/Kernel/BasicObject
   or top-level (avoiding call_target with a live node id). */
static int a_root_reopen_may_define(Compiler *c, int id, const char *name) {
  if (!name || cplan_builtin_call(c, id)) return 0;
  if (a_node_has_ver_pin(c, id) || an_alias_first(c, name) >= 0 || ct_version_named(c, name)) return 1;
  if (an_scopes_named_first(c, name) < 0) return 0;
  static const int roots[5] = { CORE_NILCLASS, CORE_NUMERIC, CORE_OBJECT, CORE_KERNEL, CORE_BASIC_OBJECT };
  int chain[32], nc = 0;
  for (int i = 0; i < 5; i++) {
    for (int rc = comp_core_class(c, roots[i]), d = 0; rc >= 0 && d < 32; d++, rc = c->classes[rc].parent) {
      int dup = 0;
      for (int j = 0; j < nc && !dup; j++) dup = chain[j] == rc;
      if (!dup) {
        if (nc == 32) return 1;
        chain[nc++] = rc;
      }
    }
  }
  for (int si = an_scopes_named_first(c, name); si >= 0; si = an_scopes_named_next(c, name, si)) {
    const Scope *sc = &c->scopes[si];
    if (sc->is_cmethod) continue;
    int cid = sc->class_id;
    if (cid < 0) return 1;
    for (int j = 0; j < nc; j++) if (chain[j] == cid) return 1;
  }
  return 0;
}

static int a_block_call_target(Compiler *c, int id, int roots, int *cls, int *class_recv,
                               int *have_rt, TyKind *rt_out) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver"), mi = -1;
  *cls = -1;
  if (class_recv) *class_recv = 0;
  if (have_rt) *have_rt = 0;
  if (recv < 0) {
    mi = comp_self_call_mi(c, id, name);
    Scope *self = comp_scope_of(c, id);
    if (self && self->class_id >= 0 && !self->is_cmethod) *cls = self->class_id;
    if (mi < 0 && self && self->class_id >= 0 && self->is_cmethod && is_new_name(name))
      mi = cplan_hook_target(c, -1, self->class_id, "initialize", NULL);
    return mi;
  }
  NodeKind rk = nt_kind(nt, recv);
  int ci = nt_is_const_ref_kind(rk) ? const_node_class_index(c, recv) : -1;
  Scope *cs = comp_scope_of(c, id);
  if (ci >= 0) {
    mi = call_target(c, id, ci, name, CT_CMETHOD, NULL);
    if (mi < 0 && is_new_name(name)) mi = cplan_hook_target(c, id, ci, "initialize", NULL);
  }
  else if (rk == NK_SelfNode && is_new_name(name) && cs && cs->is_cmethod && cs->class_id >= 0 &&
           cplan_user_new(c, -1, cs->class_id) < 0) {
    ci = cs->class_id;
    mi = cplan_hook_target(c, -1, ci, "initialize", NULL);
  }
  else {
    TyKind rt = infer_type(c, recv);
    if (have_rt && rt_out) { *have_rt = 1; *rt_out = rt; }
    if (ty_is_object(rt)) mi = call_target(c, id, *cls = ty_object_class(rt), name, 0, NULL);
    /* an Array, a Hash or a Range whose class the program reopens with
       the method: the reopen's def is the target */
    else if (ty_is_array(rt) || ty_is_hash(rt) || ty_range_reopened(rt))
      mi = an_reopen_owner(c, id, ty_is_hash(rt) ? CORE_HASH : ty_range_reopened(rt) ? CORE_RANGE : CORE_ARRAY);
  }
  if (class_recv) *class_recv = ci >= 0;
  if (mi < 0 && roots && a_root_reopen_may_define(c, id, name)) {
    CallPlan rp = cplan_user_fresh(c, id);
    if (cplan_root_reopen_call(c, id, &rp)) mi = rp.mi;
  }
  return mi;
}


/* The Array block that becomes part of a first-class run Enumerator
   (chunk_while, slice_when, chunk, and slice_before and slice_after with a
   block and no pattern). */
int an_adjacent_predicate_mode(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (!is_run_grouping(nt_str(nt, id, "name")) || nt_ref(nt, id, "arguments") >= 0 ||
      nt_kind(nt, nt_ref(nt, id, "block")) != NK_BlockNode) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || an_chunk_family_to_a(c, id) || an_reopen_owner(c, id, CORE_ARRAY) >= 0) return 0;
  TyKind rt = infer_type(c, recv), kind;
  /* (an Array subclass instance is walked as the Array it embeds, emit_arysub_call's view) */
  if (ty_is_object(rt) && comp_arysub_call(c, id, rt, &kind)) rt = kind;
  switch (rt) {
    case TY_INT_ARRAY: case TY_FLOAT_ARRAY: case TY_POLY_ARRAY: case TY_STR_ARRAY: return 1;
    case TY_RANGE: return range_enum_redispatch(c, id);
    case TY_ENUMERATOR: case TY_POLY: return 1;
    default: return 0;
  }
}

int a_block_is_lifted(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  NodeKind ty_k = nt_kind(nt, id);
  /* `super(...) { }` into a method that keeps its block as a real &blk
     parameter -- among them a proc-form clone's super, which reaches the
     parent's clone (a constructor cycle's subclass, mark_ctor_cycles) --
     hands it the block as a proc (emit_super_block_arg) */
  if (nt_is_super_kind(nt_kind(nt, id))) {
    int blk = nt_ref(nt, id, "block"), s = c->nscope[id], to[VER_MAX_ARMS], lifted = 0;
    if (nt_kind(nt, blk) != NK_BlockNode || s < 0 || s >= c->nscopes || c->scopes[s].class_id < 0) return 0;
    /* (any method the super may run: cplan_super_runs) */
    int n = cplan_super_runs(c, &c->scopes[s], to);
    if (!n) return cplan_exc_super_takes_block(c, &c->scopes[s]);
    for (int k = 0; k < n; k++)
      lifted |= c->scopes[to[k]].blk_param && c->scopes[to[k]].blk_param[0] && !c->scopes[to[k]].yields;
    return lifted;
  }
  if (ty_k != NK_CallNode) return 0;
  int blk = nt_ref(nt, id, "block");
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return 0;
  return an_adjacent_predicate_mode(c, id) || a_call_lifts_block(c, id);
}

static inline int a_node_has_ver_pin(const Compiler *c, int id) {
  return id >= 0 && id < c->ver_pin_bits_cap && (c->ver_pin_bits[id >> 3] & (1u << (id & 7)));
}

static int a_any_cmethod_takes_block(Compiler *c, int id, const char *name) {
  int nr = -1;
  const int *resp = !a_node_has_ver_pin(c, id) ? comp_name_responders_nodep(c, name, 1, &nr) : NULL;
  if (nr >= 0) {
    for (int i = 0; i < nr; i++) {
      int ck = call_target(c, id, resp[2 * i], name, CT_CMETHOD, NULL);
      if (ck >= 0 && a_scope_takes_block(&c->scopes[ck])) return 1;
    }
    return 0;
  }
  for (int k = 0; k < c->nclasses; k++) {
    int ck = call_target(c, id, k, name, CT_CMETHOD, NULL);
    if (ck >= 0 && a_scope_takes_block(&c->scopes[ck])) return 1;
  }
  return 0;
}

/* Does yielding method mi hand its caller's block, by a super with none of its own or by its `&blk`, to a method that
   keeps it as a real &blk parameter? The super makes a proc of the literal block spliced into mi's body
   (emit_super_block_arg). A parent that yields too is asked the same in its turn. */
static int a_super_keeps_block(Compiler *c, int mi, int depth) {
  const NodeTable *nt = c->nt;
  const Scope *m = &c->scopes[mi];
  static const NodeKind sk[] = { NK_ForwardingSuperNode, NK_SuperNode };
  if (m->class_id < 0 || depth > 16) return 0;
  for (int j = 0; j < 2; j++)
    NT_FOREACH_KIND(nt, sk[j], id) {
      if (c->nscope[id] != mi) continue;
      int blk = nt_ref(nt, id, "block");
      if (blk >= 0) {
        int fwd = nt_kind(nt, blk) == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -1;
        const char *fn = nt_kind(nt, fwd) == NK_LocalVariableReadNode ? nt_str(nt, fwd, "name") : NULL;
        if (nt_kind(nt, blk) != NK_BlockArgumentNode ||
            (fwd >= 0 && (!fn || !m->blk_param || !sp_streq(fn, m->blk_param)))) continue;
      }
      int to[VER_MAX_ARMS], n = cplan_super_runs(c, &c->scopes[mi], to);
      for (int k = 0; k < n; k++) {
        const Scope *p = &c->scopes[to[k]];
        if (p->yields ? to[k] != mi && a_super_keeps_block(c, to[k], depth + 1) : p->blk_param && p->blk_param[0]) return 1;
      }
    }
  return 0;
}

/* The method of Object's (a reopening's, a top-level def's that reads self,
   or a module's it includes) that call id reaches where the class of its
   receiver has none, or -1. */
int an_object_method_reached(Compiler *c, int id, const char *name) {
  int oc = comp_core_class(c, CORE_OBJECT);
  int mi = oc >= 0 ? call_target(c, id, oc, name, 0, NULL) : -1;
  return mi >= 0 && c->scopes[mi].class_id == oc ? mi : -1;
}

/* Does bare call id, whose method is mi, hand its block to an override?
   self may be an instance of a subclass whose override of the method
   takes the block (a Phlex component's view_template): the call then
   dispatches on the runtime class and the block becomes a real proc,
   which needs cells for what it captures even when the method resolved
   here ignores its block (#5381). A spurious cell is only a missed
   optimization. */
static int a_self_call_override_takes_block(Compiler *c, int id, const char *name, int mi) {
  Scope *sself = comp_scope_of(c, id);
  if (!sself || sself->class_id < 0 || sself->is_cmethod) return 0;
  int nr = -1;
  const int *resp = !a_node_has_ver_pin(c, id) ? comp_name_responders_nodep(c, name, 0, &nr) : NULL;
  if (nr >= 0) {
    for (int i = 0; i < nr; i++) {
      int k = resp[2 * i];
      if (k == sself->class_id || !is_descendant(c, k, sself->class_id)) continue;
      int mk = call_target(c, id, k, name, 0, NULL);
      if (mk >= 0 && mk != mi && (a_scope_takes_block(&c->scopes[mk]) || (mi >= 0 && c->scopes[mi].class_id < 0))) return 1;
    }
    int oc = comp_core_class(c, CORE_OBJECT);
    if (oc >= 0 && oc != sself->class_id && is_descendant(c, oc, sself->class_id)) {
      int mk = call_target(c, id, oc, name, 0, NULL);
      if (mk >= 0 && mk != mi && a_scope_takes_block(&c->scopes[mk])) return 1;
    }
    return 0;
  }
  for (int k = 0; k < c->nclasses; k++) {
    if (k == sself->class_id || !is_descendant(c, k, sself->class_id)) continue;
    int mk = call_target(c, id, k, name, 0, NULL);
    if (mk >= 0 && mk != mi && a_scope_takes_block(&c->scopes[mk])) return 1;
  }
  return 0;
}

/* Does call id, on another receiver than self, run a top-level def that takes its block (cplan_root_top_def)? The def
   runs as its proc form, so a literal block is a real proc. */
static int a_top_def_takes_block(Compiler *c, int id, const char *name) {
  int recv = nt_ref(c->nt, id, "receiver");
  if (nt_kind(c->nt, recv) == NK_SelfNode) return 0;
  int tm = call_target(c, id, -1, name, CT_TOP, NULL);
  if (tm < 0 || c->scopes[tm].class_id >= 0 || c->scopes[tm].is_cmethod || !a_scope_takes_block(&c->scopes[tm])) return 0;
  const CallPlan p = cplan_user_fresh(c, id);
  if (p.via == UC_REOPEN && p.mi >= 0 && c->scopes[p.mi].class_id < 0) return 1;
  /* (only where the receiver is known to have no method of the name ahead of Object's: `[x].each { }` is the Array's,
     an object's may be its class's or a builtin's it stands on, and a type not inferred yet may turn out to be one) */
  TyKind rt = infer_type(c, recv);
  const char *bcn = root_receiver_class(rt);
  if (ty_is_object(rt)) {
    int k = ty_object_class(rt), mi = call_target(c, id, k, name, 0, NULL);
    bcn = comp_super_builtin_root(c, k, NULL);
    if (!bcn || (mi >= 0 && c->scopes[mi].class_id >= 0) || comp_chain_core_answers(c, k, name)) return 0;
    if (sp_streq(bcn, "Object")) bcn = NULL;
  }
  if (rt == TY_UNKNOWN || (bcn && builtin_instance_method_known(bcn, name))) return 0;
  return cplan_root_top_default(c, id, name) >= 0;
}
int a_call_lifts_block(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!name) return 0;
  if (cls_side_name(name)) return 1;   /* (the dispatch on class methods takes it as a proc) */
  int recv = nt_ref(nt, id, "receiver");
  /* (not left to the program-method checks below: the boxed dispatch makes a forward's block a proc though no class defines the name) */
  { int fb = nt_ref(nt, id, "block");
    if (recv >= 0 && fb >= 0 && nt_int(nt, fb, "fwd_made", 0)) {
      TyKind frt = infer_type(c, recv);
      /* (and a split arm's receiver may settle on an object, whose Object method takes the block as a proc) */
      if (frt == TY_POLY || (ty_is_object(frt) && nt_int(nt, id, "fwd_bi_arm", 0))) return 1;
    } }
  /* a literal block on a first-class proc's .call is lifted onto the
     _sp_proc_blk side-channel as a real proc (#2648), so its captures need
     cells exactly like any other escaping block */
  if (recv >= 0 && is_method_block_call(name)) {
    TyKind rt = infer_type(c, recv);
    if (rt == TY_PROC && is_call_alias(name)) return 1;
    /* Method invocation also materializes its literal block, including when
       the Method is held in a local. The capture pass revisits this query
       after inference settles, before storage is consumed by codegen. */
    if (rt == TY_METHOD) return 1;
    /* and so does a Method or a Proc read out of a slot that holds other
       values (sp_poly_callable_call_blk) */
    if (rt == TY_POLY && is_call_alias(name)) return 1;
  }
  /* `k.new { }` where k may hold a builtin class: the run time builds its
     Thread, Fiber, Enumerator, Proc, Array or Hash of the block's proc
     (sp_class_value_new_fallback_blk, sp_builtin_class_new) */
  if (recv >= 0 && is_new_name(name) && !nt_is_const_ref_kind(nt_kind(nt, recv)) && nt_kind(nt, recv) != NK_SelfNode) {
    int lb = nt_ref(nt, id, "block");
    TyKind rt = infer_type(c, recv);
    if (lb >= 0 && nt_kind(nt, lb) == NK_BlockNode && (rt == TY_CLASS || rt == TY_POLY) &&
        cls_fact_may_be_builtin_class(c, recv)) return 1;
  }
  /* a builtin's name a class below the receiver's overrides is the boxed
     dispatch's (cplan_sub_over_builtin), its block one proc for every arm.
     (Once the analysis is over, a pure read: the dispatch asks here with the receiver viewed boxed. Until then the
     answer the inference keeps, so that a chain of block calls is not read again from its start at each link.) */
  if (recv >= 0 && nt_ref(nt, id, "block") >= 0 && an_user_defines_or_reads(c, name)) {
    if (g_scopes_settled) an_pure_read_begin();
    int over = cplan_sub_over_builtin_rt(c, id, infer_type(c, recv));
    if (g_scopes_settled) an_pure_read_end();
    if (over) return 1;
  }
  if (a_hash_lifts_conflict(c, id)) return 1;
  /* and delete(key)'s, which the dispatch hands to sp_poly_delete_key_blk
     as a proc for a key the receiver misses */
  if (recv >= 0 && sp_streq(name, "delete") && infer_type(c, recv) == TY_POLY) {
    int dn; const int *dv = nt_call_args(nt, id, &dn);
    if (dn == 1 && !nt_argv_has_splat(nt, dv, dn)) return 1;
  }
  /* so is Fiber.blocking { }'s, which sp_Fiber_blocking_proc calls */
  if (sp_streq(name, "blocking") && recv >= 0 && nt_kind(nt, recv) == NK_ConstantReadNode &&
      nt_name_is(nt, recv, SYM_FIBER)) return 1;
  /* ...and Thread.handle_interrupt(mask) { }'s, which
     sp_Thread_handle_interrupt_proc calls */
  if (sp_streq(name, "handle_interrupt") && recv >= 0 && nt_is_const_ref_kind(nt_kind(nt, recv)) &&
      nt_str(nt, recv, "name") && sp_streq(nt_str(nt, recv, "name"), "Thread")) return 1;
  /* (an implicit-self call inside a class method resolves to a CLASS
     method, ahead of a same-named instance method or top-level def, and a
     bare `new` there to the class's initialize; its literal block is lifted
     all the same, #2444. `Klass.cmeth { }` / `Mod::Sub.cmeth { }`: a
     class/module method keeps a real &block the same way an instance method
     does, so its block is lifted and captures enclosing locals; `Klass.new
     { }` with no `def self.new` hands it to initialize, which lifts it like
     any method keeping a real &block: a_block_call_target) */
  if (recv >= 0 && a_top_def_takes_block(c, id, name)) return 1;
  int cls, class_recv, have_rt = 0;
  TyKind cached_rt = TY_UNKNOWN;
  int mi = a_block_call_target(c, id, 0, &cls, &class_recv, &have_rt, &cached_rt);
  /* (an object whose class has none runs Object's or Kernel's method) */
  if (mi < 0 && recv >= 0 && have_rt && ty_is_object(cached_rt)) mi = a_block_call_target(c, id, 1, &cls, &class_recv, &have_rt, &cached_rt);
  if (recv < 0) {
    if (a_self_call_override_takes_block(c, id, name, mi)) return 1;
  }
  else {
    /* A constant that names no class is an ordinary VALUE (`CONFIG.each { }`),
       so it is typed like any other receiver -- including poly, whose dispatch
       lifts the block. Reading it as a class name and stopping there left such
       a block unlifted and its captures without storage. */
    if (!class_recv) {
      TyKind rt = have_rt ? cached_rt : (have_rt = 1, cached_rt = infer_type(c, recv));
      /* (an object's target is a_block_call_target's) A Class value known
         only at run time dispatches on it to the class methods, which take
         the block as a real proc the same way */
      if (rt == TY_CLASS && class_recv_is_dynamic(c, recv)) {
        if (a_any_cmethod_takes_block(c, id, name)) return 1;
      }
      /* A reopened exception method takes a real proc. Its nearest
         definer is picked at runtime, so check every planned arm for
         captures and non-local returns. */
      else if (rt == TY_EXCEPTION || (ty_is_object(rt) && class_is_exc_subclass(c, ty_object_class(rt)))) {
        int n, takes = 0;
        CplanExcArm *arms = cplan_exc_arms(c, id, name, EXC_CALL, -1, &n);
        for (int i = 0; i < n && !takes; i++)
          takes = a_scope_takes_block(&c->scopes[arms[i].mi]);
        free(arms);
        if (takes) return 1;
      }
      /* a String reopening's yielding method runs its
         block through the method's proc-form clone (emit_reopen_block_call,
         and a builtin's name with a literal block, reopen_override_block_ok):
         the block is a real proc, and its captures need cells. A spurious
         cell, where the method is spliced instead, is a missed optimization. */
      else if (ty_is_string(rt)) {
        int sc = comp_core_class(c, CORE_STRING);
        int sm = sc >= 0 ? call_target(c, id, sc, name, 0, NULL) : -1;
        if (sm >= 0 && c->scopes[sm].yields) return 1;
        if (a_reopen_yielder_takes_block(c, id, rt, name)) return 1;
      }
      /* (a Range of Strings, Floats, Times or objects runs the reopening's yielding method with self boxed, through the
         same proc form as an Integer Range's: a `return` in the block leaves for the method around the call) */
      else if (!ty_is_untyped(rt) && !ty_is_object(rt) &&
               root_receiver_class(rt) && a_reopen_yielder_takes_block(c, id, rt, name))
        return 1;
      /* A program Array#concat owns its block too. The reopening's proc
         form receives it, so captured writes need cells. */
      else if ((ty_is_array(rt) || ty_is_obj_array(rt)) && sp_streq(name, "concat")) {
        int cm = an_reopen_owner(c, id, CORE_ARRAY);
        if (cm >= 0 && a_scope_takes_block(&c->scopes[cm])) return 1;
      }
      /* A poly receiver dispatches on the runtime class, and the dispatch
         materializes the block as a real proc once, ahead of the switch, for
         any candidate that takes a real &block or is served by a proc-form
         clone. That proc is as escaping as any other, so its captures need
         cells -- which nothing here decided, because no single `mi` names the
         target. Codegen then met a capture with no storage and refused the
         whole call. Reachable only since a yielding method became
         poly-dispatchable at all (#3408). */
      else if (rt == TY_POLY) {
        /* A bound builtin's wrapper (desugar_builtin_method_obj) hands its `&__bam_b` on, and the forward made a
           block calling it (desugar_value_callable_forwards): the dispatch materializes that block whether or not
           a program class's method of the name takes one, so the wrapper's block parameter needs its cell (#13962) */
        { Scope *ws = comp_scope_of(c, id);
          if (ws && ws->def_node >= 0 && nt_str(nt, ws->def_node, "bam_sym")) return 1; }
        /* not filtered by `instantiated`: that is decided after this runs, and
           a spurious cell is only a missed optimization */
        /* a Class in the union reaches its class method the same way */
        if (a_any_cmethod_takes_block(c, id, name)) return 1;
        int bargs = nt_ref(nt, id, "arguments"), bn2 = 0;
        if (bargs >= 0) nt_arr(nt, bargs, "arguments", &bn2);
        /* the builtin arm of a dispatch over the program's methods of the name hands a Hash's fetch, and
           an Enumerable's sum, the block as a proc (emit_poly_default_blk_arm), whether or not a program
           method takes one */
        if (nt_ref(nt, id, "block") >= 0 && bn2 == 1 && (sp_streq(name, "fetch") || is_sum_name(name))) {
          int npc = 0;
          comp_poly_candidates(c, name, &npc);
          if (npc > 0) return 1;
        }
        int prearm = bn2 == 0 && (poly_blk_prearm_name(name) || sp_streq(name, "split"));
        /* ...and with no program method of the name, a walk no earlier pass spliced (the receiver may be an
           object of a program class) hands its block to the run time as a proc (emit_enum_proc_call) */
        if (prearm && !nt_safe_nav(nt, id) &&
            (sp_streq(name, "max_by") || sp_streq(name, "min_by") || sp_streq(name, "find_index") || sp_streq(name, "count")))
          return 1;
        int nim = -1;
        const int *rim = !a_node_has_ver_pin(c, id) ? comp_name_responders_nodep(c, name, 0, &nim) : NULL;
        if (nim >= 0) {
          for (int i = 0; i < nim; i++) {
            int ci2 = call_target(c, id, rim[2 * i], name, 0, NULL);
            if (ci2 < 0) continue;
            if (a_scope_takes_block(&c->scopes[ci2]) || prearm) return 1;
          }
          int oc = comp_core_class(c, CORE_OBJECT);
          if (oc >= 0) {
            int ci2 = call_target(c, id, oc, name, 0, NULL);
            if (ci2 >= 0 && (a_scope_takes_block(&c->scopes[ci2]) || prearm)) return 1;
          }
        }
        else {
          for (int k = 0; k < c->nclasses; k++) {
            int ci2 = call_target(c, id, k, name, 0, NULL);
            if (ci2 < 0) continue;
            if (a_scope_takes_block(&c->scopes[ci2]) || prearm) return 1;
          }
        }
        /* A class that has the name only as a reader (`attr_reader :min`) opens the dispatch as well, and
           its builtin pre-arm stages the same proc (emit_poly_dispatch_block): the name's candidates count
           a reader, where the loop above sees only a method. Asked of every class, as the loop is, not of
           the classes this receiver holds: the pre-arm is staged whichever class opened the dispatch. */
        if (prearm) {
          int npc = 0;
          comp_poly_candidates(c, name, &npc);
          if (npc > 0) return 1;
        }
      }
      /* An object typed a class whose chain lacks the name, where a class
         below defines it (a method's answer declared as the base class):
         the call dispatches on the runtime class the same way, to the
         subclass's proc-form clone (pf_wanted), with the block as a real proc */
      else if (ty_is_object(rt) && mi < 0 && !comp_chain_builtin_answers(c, ty_object_class(rt), name)) {
        int rci = ty_object_class(rt);
        for (int k = 0; k < c->nclasses; k++) {
          if (k == rci || !is_descendant(c, k, rci)) continue;
          int mk = call_target(c, id, k, name, 0, NULL);
          if (mk >= 0 && !c->scopes[mk].is_cmethod && a_scope_takes_block(&c->scopes[mk])) return 1;
        }
      }
    }
  }
  /* A method of Object's that yields, or takes a named `&b`, is not spliced
     where an object of a program class runs it: the call goes to its
     proc-form clone with the block as a real proc (emit_root_reopen_call,
     emit_reopen_block_call), so the block's captures need cells. A spurious
     cell is a missed optimization. */
  {
    int oc = comp_core_class(c, CORE_OBJECT);
    Scope *ss = comp_scope_of(c, id);
    int on_obj = recv < 0 || nt_kind(nt, recv) == NK_SelfNode
                     ? ss && ss->class_id >= 0 && ss->class_id != oc
                     : !class_recv && ty_is_object(have_rt ? cached_rt : infer_type(c, recv));
    int om = on_obj ? an_object_method_reached(c, id, name) : -1;
    if (om >= 0 && a_scope_takes_block(&c->scopes[om]) && (mi < 0 || mi == om)) return 1;
    /* (so is one a class has from the builtin above it that the program reopened, `class Span < Range`'s each: self
       is boxed there, infer_builtin_self) */
    int mc = mi >= 0 && on_obj && !c->scopes[mi].is_cmethod ? c->scopes[mi].class_id : -1;
    if (mc >= 0 && a_scope_takes_block(&c->scopes[mi]) && class_is_builtin_class_reopen(c, mc) &&
        infer_builtin_self(c, mc) == TY_POLY && mc != (recv < 0 || nt_kind(nt, recv) == NK_SelfNode ? ss->class_id : ty_object_class(infer_type(c, recv)))) return 1;
  }
  if (mi < 0) return 0;
  Scope *m = &c->scopes[mi];
  /* `Y.new { }` on a cycle of constructors (`Y.new` in Y's own yielding
     initialize, or in its clone) hands its block to the clone as a proc
     (ctor_site_on_cycle, emit_ctor_new_with_proc), the body not being
     spliced there */
  if (m->yields && sp_streq(name, "new") && m->name && sp_streq(comp_scope_user_name(m), "initialize") &&
      ctor_site_on_cycle(c, id, mi)) return 1;
  if (m->yields && a_super_keeps_block(c, mi, 0)) return 1;
  /* A lowered yielding method also receives its block as a real proc, so a
     block passed to it is lifted and captures enclosing locals like any other. */
  if (!m->blk_param || !m->blk_param[0]) return 0;
  /* A yielding method has its block SPLICED into it, so nothing escapes and
     the block needs no cells -- unless the block does not stop here. A
     forwarder is marked `yields` too, and if what it forwards to is a lowered
     yielder taking a real &block, the block is materialized as a proc after
     all. Its captures need storage like any other proc's (#4145). */
  if (m->yields && !a_scope_forwards_block_to_lowered(c, mi)) return 0;
  /* instance_eval/exec trampolines splice their block at the call site rather
     than lifting it to a proc, so they are not lifted-block captures. */
  if (m->class_id >= 0 && !m->is_cmethod && m->name && sp_streq(m->name, name) &&
      comp_trampoline_kind(c, mi)) return 0;
  return 1;
}

/* `Fiber.new { }` / `Enumerator.new { }` / `Thread.new { }` run their block on a
   fiber stack, so -- like an escaping proc -- an enclosing local they mutate must
   live in a shared heap cell rather than be captured by value. */
int a_is_fiber_or_gen_create(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, id);
  if (k != NK_CallNode) return 0;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || !sp_streq(nm, "new") || nt_ref(nt, id, "block") < 0) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return 0;
  NodeKind rk = nt_kind(nt, recv);
  if (!nt_is_const_ref_kind(rk)) return 0;
  const char *rn = nt_str(nt, recv, "name");
  return rn && (sp_streq(rn, "Fiber") || sp_streq(rn, "Enumerator") || sp_streq(rn, "Thread"));
}

/* Does frame `q` (a proc, or a call with a block) make a cell for each of
   its parameters that a proc inside it captures, as it binds them? A proc
   literal's prologue does (emit_proc_param_cell), and so does a Fiber or
   Thread body; a block a call inlines binds its requireds into their cells
   but its other parameters into plain slots, so only its requireds are
   celled for a capture (the capture is refused otherwise). */
static int a_frame_cells_params(Compiler *c, int q, int is_proc) {
  if (is_proc) return 1;
  if (!a_is_fiber_or_gen_create(c, q)) return 0;
  const char *rn = nt_str(c->nt, nt_ref(c->nt, q, "receiver"), "name");
  return rn && !sp_streq(rn, "Enumerator");
}

/* every arm counts: the dispatch makes one proc for all of them, so the resolved method ignoring the block proves nothing */
static int a_dispatch_arm_takes_block(Compiler *c, int call, int cls, const char *name) {
  if (dispatch_impl_count(c, call, cls, name) < 2) return 0;
  int takes = 0;
  int nr = -1;
  const int *resp = comp_name_responders_nodep(c, name, 0, &nr);
  if (nr >= 0) {
    for (int i = 0; i < nr && !takes; i++) {
      int k = resp[2 * i], mk = resp[2 * i + 1];
      if (mk < 0 || c->scopes[mk].is_cmethod || !is_descendant(c, k, cls)) continue;
      takes = scope_proc_form_of(c, mk) >= 0 || (c->scopes[mk].blk_param && c->scopes[mk].blk_param[0]);
    }
    return takes;
  }
  mtab_enter(c);   /* (the candidate owner of the dispatch's arms: every class under cls is asked by design, no call's question) */
  for (int k = 0; k < c->nclasses && !takes; k++) {
    if (!is_descendant(c, k, cls)) continue;
    int mk = comp_method_in_chain(c, k, name, NULL);
    if (mk < 0 || c->scopes[mk].is_cmethod) continue;
    takes = scope_proc_form_of(c, mk) >= 0 || (c->scopes[mk].blk_param && c->scopes[mk].blk_param[0]);
  }
  mtab_leave(c);
  return takes;
}

/* Does call id hand its literal block to a method a subclass overrides? It is
   not spliced then: the cls_id switch calls the proc-form clones with the
   block as a real proc, whatever the receiver is, self or an object. */
int a_block_taken_by_class_switch(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (nt_kind(nt, id) != NK_CallNode || !name || nt_kind(nt, nt_ref(nt, id, "block")) != NK_BlockNode) return 0;
  int cls, mi = a_block_call_target(c, id, 1, &cls, NULL, NULL, NULL);
  return mi >= 0 && cls >= 0 && !c->scopes[mi].is_cmethod && a_dispatch_arm_takes_block(c, id, cls, name);
}

/* Does a call node forwarding a block argument (`&b` or `&`) hand that block
   to a builtin keeper whose stored closure can outlive the call (Hash.new,
   Proc.new, proc, lambda, Fiber.new, Enumerator.new, Thread.new, at_exit,
   trap, Signal.trap, fork, ENV.select!)? */
static int a_forwarded_builtin_keeps_block(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (is_proc_literal(c, id) || a_is_fiber_or_gen_create(c, id) ||
      is_handler_proc_block(c, id))
    return 1;
  const char *tn = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (!tn || recv < 0 || !nt_is_const_ref_kind(nt_kind(nt, recv))) return 0;
  const char *rn = nt_str(nt, recv, "name");
  if (!rn) return 0;
  if (is_new_name(tn) && sp_streq(rn, "Hash")) return 1;
  if (sp_streq(tn, "trap") && sp_streq(rn, "Signal")) return 1;
  if (sp_streq(rn, "Kernel") &&
      (is_proc_constructor(tn) || sp_streq(tn, "at_exit") ||
       sp_streq(tn, "trap") || sp_streq(tn, "fork")))
    return 1;
  return 0;
}

/* Does yield-inlined scope `mi` hand its block on to a method or builtin that
   KEEPS it -- one taking a real named &block that it is not spliced into, or a
   builtin keeper (Hash.new, Proc.new, at_exit, Fiber.new, ...)? An anonymous
   `&` is always inlined (it has no name to escape through), so a literal block
   at its call site is spliced onto the forward and lands on the keeper's call,
   which materializes it as a proc that outlives the call. A named `&blk`
   forward straight into a user keeper is not inlined (#3772), while one into a
   builtin keeper or another yield-inlined forwarder is, so inlined forwarders
   are followed across the call graph with each scope visited once. */
static int a_scope_forwards_block_to_keeper(Compiler *c, int mi) {
  const NodeTable *nt = c->nt;
  if (mi < 0 || mi >= c->nscopes || !c->scopes[mi].blk_param || !c->scopes[mi].yields) return 0;
  int local[8] = { mi }, *work = local, n = 1, kept = 0;
  for (int q = 0; q < n && !kept; q++) {
    int cur = work[q];
    Scope *m = &c->scopes[cur];
    for (int nid = comp_scall_first(c, cur); nid >= 0; nid = comp_scall_next(c, nid)) {
      if (c->nscope[nid] != cur) continue;
      if (nt_kind(nt, nid) != NK_CallNode) continue;
      if (!a_call_forwards_blk_param(nt, nid, m)) continue;
      const char *tn = nt_str(nt, nid, "name");
      if (!tn) continue;
      if (a_forwarded_builtin_keeps_block(c, nid)) { kept = 1; break; }
      int cls = -1, class_recv = 0, have_rt = 0;
      TyKind rt = TY_UNKNOWN;
      int tmi = a_block_call_target(c, nid, 1, &cls, &class_recv, &have_rt, &rt);
      int recv = nt_ref(nt, nid, "receiver");
      if (tmi < 0 && recv >= 0 && nt_kind(nt, recv) == NK_SelfNode &&
          m->is_cmethod && m->class_id >= 0)
        tmi = call_target(c, nid, m->class_id, tn, CT_CMETHOD, NULL);
      if (tmi < 0) {
        if (recv >= 0) {
          if (!have_rt) rt = infer_type(c, recv);
          if (rt == TY_POLY || (rt == TY_CLASS && !nt_is_const_ref_kind(nt_kind(nt, recv))) ||
              rt == TY_PROC || (rt == TY_METHOD && is_method_block_call(tn))) {
            kept = 1; break;
          }
        }
        continue;
      }
      if (tmi == cur) continue;
      Scope *t = &c->scopes[tmi];
      if (cls >= 0 && !t->is_cmethod && a_dispatch_arm_takes_block(c, nid, cls, tn)) { kept = 1; break; }
      if (!t->blk_param) continue;
      if (!t->yields && t->blk_param[0]) { kept = 1; break; }
      if (a_scope_forwards_block_to_poly(c, tmi)) { kept = 1; break; }
      if (!t->yields) continue;
      int seen = 0;
      for (int i = 0; i < n && !seen; i++) seen = work[i] == tmi;
      if (seen) continue;
      if (work == local && n == (int)(sizeof local / sizeof *local)) {
        work = sp_xmalloc((size_t)c->nscopes * sizeof *work);
        memcpy(work, local, sizeof local);
      }
      work[n++] = tmi;
    }
  }
  if (work != local) free(work);
  return kept;
}

/* Does the program name Dir (a constant read or path ending in Dir)? Only
   then can a boxed value be a Dir, and a boxed one-argument `seek` answer
   the Dir rather than IO#seek's Integer. */
/* Does the program name LoadError, SyntaxError or ScriptError? Such an
   exception can be read beside an IO for #path, so a boxed #path is
   boxed too (LoadError#path answers nil or what the program set). */
int an_program_names_path_exc(Compiler *c) {
  static const NodeTable *memo_nt = NULL;
  static int memo_n = -1, memo = 0;
  const NodeTable *nt = c->nt;
  if (memo_nt == nt && memo_n == nt->count) return memo;
  memo = 0;
  for (int id = 0; id < nt->count && !memo; id++) {
    if (!nt_is_const_ref_kind(nt_kind(nt, id))) continue;
    const char *nm = key_name(c, id);
    if (nm && (sp_streq(nm, "LoadError") || sp_streq(nm, "SyntaxError") || sp_streq(nm, "ScriptError"))) memo = 1;
  }
  memo_nt = nt; memo_n = nt->count;
  return memo;
}
/* Can the program tell that a boxed Enumerator's walk was left open? Only by an `ensure` that a
   generator's body runs, so it takes one and something that makes a generator. */
int an_program_sees_close(Compiler *c) {
  static const NodeTable *memo_nt = NULL;
  static int memo_n = -1, memo = 0;
  const NodeTable *nt = c->nt;
  if (memo_nt == nt && memo_n == nt->count) return memo;
  int ens = 0, gen = an_calls_named_first(c, "to_enum") >= 0 || an_calls_named_first(c, "enum_for") >= 0;
  for (int id = 0; id < nt->count && !(ens && gen); id++) {
    NodeKind k = nt_kind(nt, id);
    if (k == NK_EnsureNode) ens = 1;
    else if (nt_is_const_ref_kind(k)) {
      const char *nm = key_name(c, id);
      if (nm && sp_streq(nm, "Enumerator")) gen = 1;
    }
  }
  memo = ens && gen;
  memo_nt = nt; memo_n = nt->count;
  return memo;
}
int an_program_makes_dir(Compiler *c) {
  static const NodeTable *memo_nt = NULL;
  static int memo_n = -1, memo = 0;
  const NodeTable *nt = c->nt;
  if (memo_nt == nt && memo_n == nt->count) return memo;
  memo = 0;
  for (int id = 0; id < nt->count && !memo; id++) {
    NodeKind k = nt_kind(nt, id);
    if (!nt_is_const_ref_kind(k)) continue;
    const char *nm = key_name(c, id);
    if (nm && sp_streq(nm, "Dir")) memo = 1;
  }
  memo_nt = nt; memo_n = nt->count;
  return memo;
}

/* Can the program make a bsearch Enumerator (Array#bsearch without a
   block, or a bsearch it names by Symbol)? Only then does `e.each { }` over
   an Enumerator hand its block on as a proc, to the walk a bsearch one
   takes (codegen's sp_enum_bsearch_each_proc arm). */
int an_program_makes_bsearch_enum(Compiler *c) {
  static const NodeTable *memo_nt = NULL;
  static int memo_n = -1, memo = 0;
  const NodeTable *nt = c->nt;
  if (memo_nt == nt && memo_n == nt->count) return memo;
  memo = 0;
  for (int id = 0; id < nt->count && !memo; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k == NK_CallNode) {
      const char *nm = nt_str(nt, id, "name");
      if (nm && sp_streq(nm, "bsearch") && nt_ref(nt, id, "block") < 0) memo = 1;
    }
    else if (k == NK_SymbolNode) {
      const char *v = nt_str(nt, id, "value");
      if (v && sp_streq(v, "bsearch")) memo = 1;
    }
  }
  memo_nt = nt; memo_n = nt->count;
  return memo;
}

/* Can the program make a blockless collector's Enumerator (`a.map`,
   `a.select`, `a.index`: one of sp_enum_collector_op's names, with neither
   a block nor an argument, or a gsub or gsub! of one pattern)? Only then does a boxed receiver's `each { }`
   hand its block on as a proc to the collector such an Enumerator runs
   (codegen's sp_enum_collector_each arm). */
int an_program_makes_collector_enum(Compiler *c) {
  static const NodeTable *memo_nt = NULL;
  static int memo_n = -1, memo = 0;
  static const char *const names[] = { "map", "collect", "select", "filter", "find_all", "reject",
                                       "sort_by", "index", "find_index", "rindex", "find", "detect",
                                       "min_by", "max_by", "minmax_by", "flat_map", "collect_concat",
                                       "filter_map", "group_by", "partition", "bsearch_index", "chunk",
                                       "take_while", "drop_while", NULL };
  const NodeTable *nt = c->nt;
  if (memo_nt == nt && memo_n == nt->count) return memo;
  memo = 0;
  for (int id = 0; id < nt->count && !memo; id++) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(nt, id, "name");
    /* (a send copy of a builtin, `__enum_partition__send`, stands for a name
       the program calls -- a method_missing that sends its name on -- and
       makes the Enumerator with or without the forward of the caller's
       block, which may be absent) */
    size_t nml = nm ? strlen(nm) : 0;
    int send_copy = nml > 13 && strncmp(nm, "__enum_", 7) == 0 && sp_streq(nm + nml - 6, "__send");
    int sblk = nt_ref(nt, id, "block");
    int fwd_blk = sblk >= 0 && nt_kind(nt, sblk) == NK_BlockNode && nt_pass_flag(nt, sblk, NT_PF_FWD_YIELD);
    int ba_blk = sblk >= 0 && nt_kind(nt, sblk) == NK_BlockArgumentNode;
    /* (a dynamic send's arm, one per name a send may reach, makes none the program spelled) */
    if (!send_copy && ((sblk >= 0 && !ba_blk) || nt_int(nt, id, "dyn_arm", 0))) continue;
    if (send_copy && sblk >= 0 && !fwd_blk) continue;
    int argc = 0; const int *argv = call_args(nt, id, &argc);
    int splat_only = argc == 1 && nt_kind(nt, argv[0]) == NK_SplatNode;
    /* (gsub and gsub! take their pattern, find its ifnone) */
    if (nm && argc == 1 && (sp_streq(nm, "gsub") || sp_streq(nm, "gsub!") || sp_streq(nm, "find") || sp_streq(nm, "detect"))) { memo = 1; break; }
    /* (a call of an Enumerable method builtins/ defines is renamed to its
       copy, `__enum_flat_map__0(recv)`, which takes the receiver first) */
    char base[64];
    if (nm && strncmp(nm, "__enum_", 7) == 0 && nt_ref(nt, id, "receiver") < 0) {
      const char *sfx = strstr(nm + 7, "__");
      size_t n = sfx ? (size_t)(sfx - (nm + 7)) : 0;
      if (!n || n >= sizeof base || argc < 1) continue;
      memcpy(base, nm + 7, n); base[n] = 0;
      nm = base; argc--;
      splat_only = argc == 1 && nt_kind(nt, argv[1]) == NK_SplatNode;
    }
    /* (each_with_object takes its memo) */
    if (nm && argc == 1 && (sp_streq(nm, "each_with_object") || sp_streq(nm, "find"))) { memo = 1; break; }
    if (argc && !splat_only) continue;
    if (an_blockless_bang_enum_name(nm)) { memo = 1; break; }
    for (int i = 0; nm && names[i]; i++)
      if (sp_streq(nm, names[i])) { memo = 1; break; }
  }
  memo_nt = nt; memo_n = nt->count;
  return memo;
}
/* Does the program read what a generator's `y.yield(v)` answers (the
   value of the block its Enumerator's each is given)? A `yield` call on a
   receiver whose value is not thrown away as a statement before its list's
   last (an_def_value_used's climb). Only then does a boxed receiver's
   `each { }` hand its block on as a proc to a generator's run
   (sp_enum_gen_each), which feeds the block's value back. */
static int an_program_reads_yielder_yield(Compiler *c) {
  static const NodeTable *memo_nt = NULL;
  static int memo_n = -1, memo = 0;
  const NodeTable *nt = c->nt;
  if (memo_nt == nt && memo_n == nt->count) return memo;
  memo = 0;
  const int *par = NULL;
  for (int id = 0; id < nt->count && !memo; id++) {
    int r = nt_kind(nt, id) == NK_CallNode ? nt_ref(nt, id, "receiver") : -1;
    if (r < 0 || !nt_name_is(nt, id, SYM_YIELD)) continue;
    /* (a Yielder is a value: `Fiber.yield v` names a class, and its value
       is what the fiber's next resume hands in, no Enumerator's block) */
    if (nt_is_const_ref_kind(nt_kind(nt, r))) continue;
    if (!par) par = comp_parent_map(c);
    if (an_def_value_used(nt, par, id)) memo = 1;
  }
  memo_nt = nt; memo_n = nt->count;
  return memo;
}
/* Can a method that an Enumerator of the program's runs (to_enum's, whose block is an enum_tramp) read the shape of the
   block it is given: does the program call arity, parameters or lambda? on a value? The Enumerator's each then hands its
   block on as a proc, whose shape the method reads (sp_proc_take_shape). */
int an_program_reads_enum_block_shape(Compiler *c) {
  static const NodeTable *memo_nt = NULL;
  static int memo_n = -1, memo = 0;
  const NodeTable *nt = c->nt;
  if (memo_nt == nt && memo_n == nt->count) return memo;
  int tramp = 0, reads = 0;
  for (int id = 0; id < nt->count && !(tramp && reads); id++) {
    NodeKind k = nt_kind(nt, id);
    if (k == NK_BlockNode) tramp |= nt_str(nt, id, "enum_tramp") != NULL;
    else if (k == NK_CallNode && nt_ref(nt, id, "receiver") >= 0) {
      const char *nm = nt_str(nt, id, "name");
      reads |= nm && (sp_streq(nm, "arity") || sp_streq(nm, "parameters") || sp_streq(nm, "lambda?"));
    }
  }
  memo = tramp && reads;
  memo_nt = nt; memo_n = nt->count;
  return memo;
}
/* The in-place calls whose blockless form answers an Enumerator holding
   the receiver (sp_enum_bang_new), whose each with a block changes it */
int an_blockless_bang_enum_name(const char *nm) {
  static const char *const names[] = { "map!", "collect!", "select!", "filter!", "reject!", "keep_if",
                                       "delete_if", "sort_by!", "transform_values", "transform_keys",
                                       "transform_values!", "transform_keys!", NULL };
  for (int i = 0; nm && names[i]; i++)
    if (sp_streq(nm, names[i])) return 1;
  return 0;
}
/* A destructive Hash transform can return a stored Enumerator. The
   runtime checks the boxed receiver when it builds that Enumerator.
   Non-destructive transforms have their own route. Other methods need
   a direct consumer such as each, with_index or size. */
int an_boxed_bang_enum(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  if (is_hash_transform_bang(nm)) return !an_user_defines_or_reads(c, nm);
  if (!nm || is_hash_transform(nm)) return 0;
  /* (one that only drops items stores no value of the block's into the receiver: held, it is the same Enumerator
     the typed receiver's is, and a boxed receiver of no class that has the name raises where it is built) */
  if ((sp_streq(nm, "select!") || sp_streq(nm, "filter!") || sp_streq(nm, "reject!") || sp_streq(nm, "keep_if") ||
       sp_streq(nm, "delete_if")) && !an_user_defines_or_reads(c, nm))
    return 1;
  int p = comp_recv_parent(c, id);
  if (p < 0 || nt_kind(nt, p) != NK_CallNode) return 0;
  const char *pn = nt_str(nt, p, "name");
  int blk = nt_ref(nt, p, "block"), argc = 0;
  call_args(nt, p, &argc);
  int lit = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode;
  if (pn && sp_streq(pn, "with_index")) return lit && argc <= 1;
  if (pn && sp_streq(pn, "each")) return lit && argc == 0;
  return pn && sp_streq(pn, "size") && blk < 0 && argc == 0;
}
/* Is call id a chunk_while or slice_when with no block on a builtin
   collection (an Array, a Hash, a Range, an Enumerator) or on a boxed value
   no program class answers the name for? Both make their block a Proc
   first, so without one they raise CRuby's ArgumentError (a boxed value
   that is no collection, NoMethodError): codegen's
   emit_blockless_enumerator. */
int an_blockless_chunk_raises(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_CallNode || nt_ref(nt, id, "block") >= 0) return 0;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || !(sp_streq(nm, "chunk_while") || sp_streq(nm, "slice_when"))) return 0;
  int recv = nt_ref(nt, id, "receiver"), argc = 0;
  call_args(nt, id, &argc);
  if (recv < 0 || argc) return 0;
  TyKind rt = infer_type(c, recv);
  if (ty_is_array(rt) || ty_is_hash(rt) || rt == TY_RANGE || rt == TY_STR_RANGE || rt == TY_ENUMERATOR) return 1;
  return rt == TY_POLY && !an_user_recv_defines_method(c, nm);
}
/* Is recv, what call id of a builtin's Ruby copy walks, the copy's own receiver: self, `__self`, or the local that holds
   it where the walk was split by the classes it may be of (enum_stream_split's last arm)? */
static int enum_copy_self_read(const NodeTable *nt, int id, int recv) {
  NodeKind rk = nt_kind(nt, recv);
  const char *rn = rk == NK_LocalVariableReadNode ? nt_str(nt, recv, "name") : NULL;
  return rk == NK_SelfNode || (rn && (sp_streq(rn, "__self") || (!strncmp(rn, "__enumsr_", 9) && nt_int(nt, id, "enum_in_copy", -1) >= 0)));
}
/* The name a walk over a value that is no collection reports. Inside one of
   builtins/enumerable.rb's definitions (`v.minmax` is `__enum_minmax(v)`),
   the walk of its own receiver is that method's: CRuby says
   "undefined method 'minmax' for an instance of Integer", where the walk
   named `each`. A call written as a block `index` runs find_index's copy
   and raises with `index`. Anything else keeps its own name. */
const char *enum_walk_name(Compiler *c, int id, int recv, const char *name) {
  Scope *s = id >= 0 ? comp_scope_of(c, id) : NULL;
  if (!s || !s->name || strncmp(s->name, "__enum_", 7) != 0) return name;
  if (recv >= 0 && !enum_copy_self_read(c->nt, id, recv)) return name;
  /* a block index runs find_index's copy, and its walk raises with index */
  const char *wa = s->def_node >= 0 ? nt_str(c->nt, s->def_node, "enum_walk_as") : NULL;
  if (wa) return wa;
  static char buf[4][96];
  static int k;
  char *o = buf[k++ & 3];
  snprintf(o, 96, "%s", s->name + 7);
  /* a clone's name carries `__<n>` (`__enum_any?__12`) */
  char *cut = strstr(o + 1, "__");
  if (cut) *cut = 0;
  return o[0] ? o : name;
}
/* The Enumerator that `e.each { }` on receiver recv walks: the one behind the to_a hop (enum_each_wrap), or recv itself
   where it is a Ruby-written builtin's own receiver (`__self`), whose type settled on an Enumerator after the pass that
   makes the hop; -1 for none */
int an_enum_each_source(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, recv) == NK_CallNode && nt_str(nt, recv, "enum_each_wrap")) return nt_ref(nt, recv, "receiver");
  return nt_kind(nt, recv) == NK_LocalVariableReadNode && nt_name_is(nt, recv, SYM_U_SELF) &&
         infer_type(c, recv) == TY_ENUMERATOR ? recv : -1;
}
/* A collector reads the result of its each block. Enumerable's internal
   walks normally only consume elements, but each_with_object passes the
   user's block result back to each and returns the memo separately. */
int an_each_collector_arm(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_CallNode || !nt_name_is(nt, id, SYM_EACH)) return 0;
  int blk = nt_ref(nt, id, "block"), recv = nt_ref(nt, id, "receiver");
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode || recv < 0) return 0;
  /* (an Enumerator's each reads through its enum_each_wrap hop) */
  if (nt_kind(nt, recv) == NK_CallNode && nt_str(nt, recv, "enum_each_wrap") && nt_ref(nt, recv, "receiver") >= 0)
    recv = nt_ref(nt, recv, "receiver");
  if (enum_copy_self_read(nt, id, recv) &&
      !is_with_object_alias(enum_walk_name(c, id, recv, NULL))) return 0;
  return an_program_makes_collector_enum(c) || an_program_reads_yielder_yield(c) || an_program_reads_enum_block_shape(c);
}

/* Can a boxed value in the program be an IO? A conservative syntactic
   test: the program names an IO class or stream constant (File, IO, the
   STD streams, ARGF, Pathname, Tempfile, a *Socket or *Server class),
   reads $stdin / $stdout / $stderr, or calls Kernel#open. Without one, a
   boxed iterator keeps its String-only forms. */
static int an_io_const_name(const char *nm) {
  static const char *const names[] = { "File", "IO", "STDIN", "STDOUT", "STDERR", "ARGF",
                                       "Pathname", "Tempfile" };
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
    if (sp_streq(nm, names[i])) return 1;
  size_t n = strlen(nm);
  return (n >= 6 && sp_streq(nm + n - 6, "Socket")) || (n >= 6 && sp_streq(nm + n - 6, "Server"));
}
int an_program_makes_io(Compiler *c) {
  static const NodeTable *memo_nt = NULL;
  static int memo_n = -1, memo = 0;
  const NodeTable *nt = c->nt;
  if (memo_nt == nt && memo_n == nt->count) return memo;
  memo = 0;
  for (int id = 0; id < nt->count && !memo; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *nm = nt_str(nt, id, "name");
    if (!nm) continue;
    if (nt_is_const_ref_kind(k)) memo = an_io_const_name(nm);
    else if (k == NK_GlobalVariableReadNode)
      memo = sp_streq(nm, "$stdin") || sp_streq(nm, "$stdout") || sp_streq(nm, "$stderr");
    else if (k == NK_CallNode)
      memo = sp_streq(nm, "open") && nt_ref(nt, id, "receiver") < 0;
  }
  memo_nt = nt; memo_n = nt->count;
  return memo;
}

/* Does call id's literal block also run as a proc beside its inline walk?
   `e.each { }` on a boxed receiver, which may hold a blockless collector's
   Enumerator, hands the block to the collector as a proc
   (an_each_collector_arm), and so does an Enumerator's each, whose walk
   reads one value at a time (is_enum_stream_walk). A `return` or a `yield`
   in that proc leaves it for the method around the call. */
int an_block_in_collector_arm(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (!an_each_collector_arm(c, id)) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (infer_type(c, recv) == TY_POLY) return 1;
  int er = an_enum_each_source(c, recv);
  return er >= 0 && infer_type(c, er) == TY_ENUMERATOR;
}

/* Does Ruby throw away every value the literal block of call id answers:
   its call drops them (cplan_block_value_ignored: each, times, a method
   whose yields drop them) and the block does not also run as the proc a
   collector's Enumerator reads (an_block_in_collector_arm)? */
int an_block_value_dropped(Compiler *c, int id) {
  return id >= 0 && cplan_block_value_ignored(c, id) && !an_block_in_collector_arm(c, id);
}

/* The block of a call whose target hands the block on to a poly receiver, or
   to a method that keeps it. The target is yield-inlined, so the block is
   spliced into its body -- and lands on the dispatch or the keeper's call
   there, which materializes it as a real proc. Only the capture marking needs
   this: the target itself keeps no &block, so the inlining decision (which
   reads a_proc_create_or_lifted) must not see it. */
int a_block_forwarded_to_proc(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, id);
  /* `super(x) { }` in a proc-form clone reaches the yielding parent's clone,
     which takes the literal block as a real proc */
  if (nt_is_super_kind(k)) {
    int sblk = nt_ref(nt, id, "block");
    if (sblk < 0 || nt_kind(nt, sblk) != NK_BlockNode) return 0;
    Scope *s = comp_scope_of(c, id);
    if (!s || !s->is_proc_form || s->class_id < 0 || !s->name) return 0;
    int tmi = cplan_super_target(c, id, s, NULL);
    /* (a reopened builtin exception's yielding method is called through its clone too) */
    return tmi >= 0 && (c->scopes[tmi].is_proc_form ||
                        (c->scopes[tmi].yields && c->scopes[tmi].class_id >= 0 && class_is_exc_reopen(c, c->scopes[tmi].class_id)));
  }
  if (k != NK_CallNode) return 0;
  int blk = nt_ref(nt, id, "block");
  NodeKind bk = nt_kind(nt, blk);
  if (bk != NK_BlockNode) return 0;
  const char *name = nt_str(nt, id, "name");
  if (!name) return 0;
  int recv = nt_ref(nt, id, "receiver");
  /* `e.each { }` over an Enumerator (the walk behind the to_a hop) in a
     program that can make a bsearch one, whose walk takes the block as a
     proc */
  if (sp_streq(name, "each") && recv >= 0 && nt_kind(nt, recv) == NK_CallNode &&
      nt_str(nt, recv, "enum_each_wrap") && nt_ref(nt, recv, "receiver") >= 0 &&
      infer_type(c, nt_ref(nt, recv, "receiver")) == TY_ENUMERATOR && an_program_makes_bsearch_enum(c))
    return 1;
  if (an_block_in_collector_arm(c, id)) return 1;
  /* (a boxed value's `to_h { }`, which the runtime walks with the block as a proc, sp_poly_to_h_blk) */
  if (sp_streq(name, "__to_h#blk")) return 1;
  int cls, mi = a_block_call_target(c, id, 1, &cls, NULL, NULL, NULL);
  /* a `new` on a boxed receiver, a Class value read out of a container: its dispatch hands the block to the
     class's initialize as a real proc, which may keep it or run it as the object's (`instance_eval(&)`) */
  if (mi < 0 && recv >= 0 && sp_streq(name, "new") && infer_type(c, recv) == TY_POLY) return 1;
  if (mi < 0) return 0;
  /* (a subclass overrides it: a_block_taken_by_class_switch) */
  if (cls >= 0 && !c->scopes[mi].is_cmethod && a_dispatch_arm_takes_block(c, id, cls, name)) return 1;
  return a_scope_forwards_block_to_poly(c, mi) || a_scope_forwards_block_to_keeper(c, mi);
}

/* (does method scope mi's body keep the block it is given, by the
   record's reading?) */
static int a_def_keeps_block(Compiler *c, int mi) {
  return mi >= 0 && c->scopes[mi].def_node >= 0 && elab_def_keeps_block(c, c->scopes[mi].def_node);
}
/* (does a method call id may run with its block keep it: its typed
   target, or, once its receiver is typed, any of the call's targets
   (an_call_targets_of: an override in a class under the receiver's, every
   method of the name on a receiver of more than one class)? A receiver
   not typed yet is asked again in a later round: the mark is never taken
   back, and the targets of an untyped receiver are every method of the
   name) */
static int a_block_target_keeps(Compiler *c, int id) {
  if (!c->lrec) return 0;
  const char *name = nt_str(c->nt, id, "name");
  if (!name) return 0;
  if (!is_new_name(name) && !a_node_has_ver_pin(c, id) && !nt_str(c->nt, id, "orig_name") &&
      an_scopes_named_first(c, name) < 0 && an_alias_first(c, name) < 0)
    return 0;
  int cls, have_rt = 0, recv = nt_ref(c->nt, id, "receiver");
  TyKind rt = TY_UNKNOWN;
  if (a_def_keeps_block(c, a_block_call_target(c, id, 1, &cls, NULL, &have_rt, &rt))) return 1;
  if (recv >= 0 && nt_kind(c->nt, recv) != NK_SelfNode &&
      (have_rt ? rt : infer_type(c, recv)) == TY_UNKNOWN) return 0;
  return an_call_target_any(c, id, a_def_keeps_block);
}

int a_proc_create_or_lifted(Compiler *c, int id) {
  return is_proc_create(c, id) || a_block_is_lifted(c, id) ||
         a_is_fiber_or_gen_create(c, id) || is_handler_proc_block(c, id);
}


/* The blocks the load record places at their call's point whose typed
   call target keeps them: `blk_kept` on the call, so that the call plan
   answers a call in one for any time after its point
   (elab_in_kept_block). One the record takes to run at once
   (ELAB_BLK_ASSUMED: an iterator's name, class_eval and kin) is kept
   where the target makes it a proc that may outlive the call, as the
   capture marking reads it (mark_proc_captures); one given to a method of
   the program's (ELAB_BLK_UNKNOWN) where the record reads that method's
   body as keeping it for certain (elab_def_keeps_block): one that only
   yields to it, or also runs it at once, is not. Marked in the fixpoint
   as the targets settle; a block once kept stays so. Changed when it
   marked one. */
int an_mark_kept_blocks(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  const int *par = comp_parent_map(c);
  int *cids = NULL, nc = 0, cap = 0, sorted = 1, shared = !par;
  if (par) {
    NT_FOREACH_KIND(nt, NK_BlockNode, blk) {
      if (nt->par_nref && nt->par_nref[blk] > 1) { shared = 1; break; }
      int id = par[blk];
      if (id < 0 || nt_kind(nt, id) != NK_CallNode || nt_ref(nt, id, "block") != blk ||
          nt_int(nt, id, "blk_kept", 0)) continue;
      SP_VEC_ENSURE(cids, cap, nc + 1, 256);
      if (nc > 0 && id < cids[nc - 1]) sorted = 0;
      cids[nc++] = id;
    }
  }
  if (shared) {
    nc = 0; sorted = 1;
    NT_FOREACH_KIND(nt, NK_CallNode, id) {
      int blk = nt_ref(nt, id, "block");
      if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode || nt_int(nt, id, "blk_kept", 0)) continue;
      SP_VEC_ENSURE(cids, cap, nc + 1, 256);
      cids[nc++] = id;
    }
  }
  else if (!sorted && nc > 1)
    qsort(cids, (size_t)nc, sizeof(int), cmp_int_asc);
  /* Batch `blk_kept` writes until after the scan so mid-pass `nt->edits`
     bumps do not wipe infer_memo / parent / load-record caches per hit. */
  int nmark = 0;
  for (int i = 0; i < nc; i++) {
    int id = cids[i];
    int runs = elab_block_runs(c, id);
    if (runs == ELAB_BLK_ASSUMED ? !(a_proc_create_or_lifted(c, id) || a_block_forwarded_to_proc(c, id))
                                 : runs != ELAB_BLK_UNKNOWN || !a_block_target_keeps(c, id))
      continue;
    cids[nmark++] = id;
  }
  for (int i = 0; i < nmark; i++)
    nt_node_set_int(nt, cids[i], "blk_kept", 1);
  if (nmark) ver_memo_drop_kept(c, cids, nmark);   /* (the versions kept before are asked again) */
  free(cids);
  return nmark > 0;
}

/* Does this method's RETURN VALUE come out of a `yield`? For a lowered
   recursive yielder that matters to the C type: the emitted tail reads the
   block's answer out of the poly side-channel as a raw slot
   (`_sp_proc_poly_ret.v.i`), so the function has to be typed to receive it.
   A yield whose value is discarded -- a bare `yield` statement -- says nothing
   about the return, and typing on it made `walk` answer Integer where it
   answers nil, and a body ending in a String emit `return char *` from a
   function typed sp_int (#4145). A yield in a block
   the value's call takes (`1.then { yield }`) is left out: the call answers
   what it answers, and the return follows the body (lowered_ret_open). */
int a_scope_returns_a_yield(Compiler *c, int mi) {
  const NodeTable *nt = c->nt;
  Scope *m = &c->scopes[mi];
  /* an explicit `return yield ...` anywhere in the body */
  NT_FOREACH_KIND(nt, NK_ReturnNode, id) {
    if (id >= c->node_cap || c->nscope[id] != mi) continue;
    if (nt_subtree_yields(nt, nt_ref(nt, id, "arguments"), 0)) return 1;
  }
  /* the body's tail, which is the value a method without `return` answers */
  if (m->body >= 0) {
    int bn = 0; const int *bb = nt_arr(nt, m->body, "body", &bn);
    if (bb && bn > 0 && nt_subtree_yields(nt, bb[bn - 1], 0)) return 1;
  }
  return 0;
}

/* 1 when the local write w may run after the Thread, Fiber or Enumerator
   block of the call `create` is made. 0 for a write that is done by then: w
   is in a statement before the one with `create`, in the same statement list,
   and that list runs once (under if/unless arms only, up to the method or
   program body). A write inside `create`, inside a block or lambda (it may be
   called later), or under a loop or a rescue that holds both is 1. */
static int a_write_may_follow(Compiler *c, int create, int w) {
  const int *par = comp_parent_map(c);
  const NodeTable *nt = c->nt;
  int wbranch = w;
  for (int a = w; a >= 0; wbranch = a, a = par[a]) {
    if (a == create) return 1;
    NodeKind k = nt_kind(nt, a);
    if (a != w && (nt_is_callable_kind(k))) return 1;
    int cbranch = create;
    for (int b = par[create]; b >= 0 && b != a; cbranch = b, b = par[b]) ;
    if (cbranch < 0 || par[cbranch] != a) continue;   /* a does not hold create */
    if (k != NK_StatementsNode) return 1;
    int n = 0; const int *st = nt_arr(nt, a, "body", &n);
    int wi = -1, ci = -1;
    for (int i = 0; i < n; i++) { if (st[i] == wbranch) wi = i; if (st[i] == cbranch) ci = i; }
    if (wi < 0 || ci < 0 || wi >= ci) return 1;
    for (int u = par[a]; u >= 0; u = par[u]) {
      NodeKind uk = nt_kind(nt, u);
      if (uk == NK_DefNode || uk == NK_ProgramNode) return 0;
      if (uk != NK_StatementsNode && uk != NK_IfNode && uk != NK_UnlessNode && uk != NK_ElseNode) return 1;
    }
    return 0;
  }
  return 1;
}

/* A proc literal's named &block param binds an sp_Proc* from the block
   side-channel: typed so `b.call(...)` rides the TY_PROC dispatch (#2648),
   and so a builtin handed `&b` takes the forward
   (desugar_value_callable_forwards). The parameter's name, or NULL. */
const char *a_type_proc_block_param(Compiler *c, int create, int pn) {
  const NodeTable *nt = c->nt;
  int bpar = pn >= 0 ? nt_ref(nt, pn, "block") : -1;
  if (nt_kind(nt, bpar) != NK_BlockParameterNode) return NULL;
  const char *bpn = nt_str(nt, bpar, "name");
  Scope *pbs = comp_scope_of(c, create);
  LocalVar *blv = (bpn && pbs) ? scope_local_intern(pbs, bpn) : NULL;
  if (blv) {
    blv->is_block_param = 1;
    /* A reassignment can store a non-Proc alongside the incoming block.
       Keep the slot boxed through the write pass, including in a cell. */
    if (subtree_writes_var(c, create, bpn, VW_LOCAL)) {
      lv_set_type(blv, TY_POLY);
      blv->rbs_seeded = 1;
    }
    else if (blv->type == TY_UNKNOWN) lv_set_type(blv, TY_PROC);
  }
  return bpn;
}

/* The def locals a define_method or define_singleton_method block closes over (Scope.env_host) live in heap cells,
   as a proc's captures do: the definer's statement stores the cells in an environment (emit_env_store) and the method
   it defines reads and writes them there. The environment outlives the def's run, and a write through it is one the
   def's own code cannot see where it falls, as for a proc's (proc_rebinds). */
static void mark_env_captures(Compiler *c) {
  for (int si = 1; si < c->nscopes; si++) {
    const Scope *dm = &c->scopes[si];
    if (!dm->env_host) continue;
    Scope *host = &c->scopes[dm->env_host - 1];
    for (int i = 0; i < dm->nenv_names; i++) {
      LocalVar *lv = scope_local(host, dm->env_names[i]);
      if (!lv) continue;
      { lv->is_cell = 1; comp_touch_scope(lv->owner); }
      lv->cell_outlives = 1;
      lv->proc_rebinds = 1;
      /* an iteration block's parameter is bound by the loop writing the plain C slot (cell_shadow): the slot stays,
         and the loop publishes it to the cell */
      if (lv->is_block_param && !lv->is_param) lv->cell_shadow = 1;
    }
  }
}

/* The nodes of a block's body, walked once and sorted (mark_proc_captures): whether the body holds a node is a
   binary search, where it was a walk of the body per question -- per proc, per name it captures, per block
   that binds the name. A common block parameter name (`v`, `x`) over a large program made those walks some
   7% of its analysis. */
typedef struct { int *v; int n, cap; } McBody;
static NtWalkAction mc_body_collect(const NodeTable *nt, int id, int depth, void *ud) {
  (void)nt; (void)depth;
  McBody *s = ud;
  SP_VEC_ENSURE(s->v, s->cap, s->n + 1, 64);
  s->v[s->n++] = id;
  return NT_WALK_CONTINUE;
}
/* Does the body rooted at `root` hold node `target` (nt_subtree_contains)? `bidx` maps a root to its entry in
   `bodies` (-1: not walked yet), for the `nroots` roots the table had. */
static int mc_body_contains(const NodeTable *nt, int root, int target, int *bidx, int nroots,
                            McBody **bodies, int *nbodies, int *capbodies) {
  if (target < 0) return 0;
  if (root < 0 || root >= nroots) return nt_subtree_contains(nt, root, target);
  if (bidx[root] < 0) {
    SP_VEC_ENSURE(*bodies, *capbodies, *nbodies + 1, 16);
    McBody *nb = &(*bodies)[*nbodies];
    memset(nb, 0, sizeof *nb);
    nt_walk_preorder(nt, root, mc_body_collect, nb);
    if (nb->n > 1) qsort(nb->v, (size_t)nb->n, sizeof(int), sp_int_cmp);
    bidx[root] = (*nbodies)++;
  }
  const McBody *b = &(*bodies)[bidx[root]];
  int lo = 0, hi = b->n;
  while (lo < hi) {
    int mid = (lo + hi) / 2;
    if (b->v[mid] < target) lo = mid + 1; else hi = mid;
  }
  return lo < b->n && b->v[lo] == target;
}

void mark_proc_captures(Compiler *c) {
  const NodeTable *nt = c->nt;
  char *inproc = (char *)calloc((size_t)nt->count, 1);
  if (!inproc) return;
  /* (each block body the binding-site walk below asks about, walked once: mc_body_contains) */
  int mc_nroots = nt->count, mc_nbodies = 0, mc_capbodies = 0;
  int *mc_bidx = sp_xmalloc(sizeof(int) * (size_t)(mc_nroots ? mc_nroots : 1));
  for (int i = 0; i < mc_nroots; i++) mc_bidx[i] = -1;
  McBody *mc_bodies = NULL;
  for (int id = 0; id < nt->count; id++)
    if (a_proc_create_or_lifted(c, id) || a_block_forwarded_to_proc(c, id)) {
      int body = a_proc_body(c, id), pn = a_proc_params_node(c, id);
      if (body >= 0) a_mark_subtree(c, body, inproc);
      if (pn >= 0) a_mark_subtree(c, pn, inproc);
    }

  /* Which proc frame each node belongs to: the INNERMOST proc whose body
     contains it, or -1 for the enclosing scope's own code. A local written in
     the body of the proc that encloses this one lives in that frame and is
     capturable from here, so asking only "is it inside some proc" refused a
     lambda nested in another proc -- including the wrapper that
     desugar_block_capture_wrap builds around an iteration block, which is why
     a lambda capturing a block local alongside the block parameter was
     rejected (#3912). Stamping outer procs first lets each inner one overwrite
     its own region. */
  int *procof = (int *)sp_xmalloc(sizeof(int) * (size_t)nt->count);
  int *pdepth = (int *)sp_xcalloc((size_t)nt->count, sizeof(int));
  if (procof && pdepth) {
    for (int id = 0; id < nt->count; id++) procof[id] = -1;
    /* nesting depth of each proc = how many proc bodies cover it, counted by
       stamping every proc body once (O(nodes) per proc, not O(nodes) per pair) */
    for (int id = 0; id < nt->count; id++) {
      if (!a_proc_create_or_lifted(c, id) && !a_block_forwarded_to_proc(c, id)) continue;
      int body = a_proc_body(c, id);
      if (body >= 0) a_count_subtree(c, body, pdepth, 0);
      int pn = a_proc_params_node(c, id);
      if (pn >= 0) a_count_subtree(c, pn, pdepth, 0);
    }
    int maxd = 0;
    for (int id = 0; id < nt->count; id++) {
      if (!a_proc_create_or_lifted(c, id) && !a_block_forwarded_to_proc(c, id)) continue;
      pdepth[id] += 1;                /* 0 means "not a proc" */
      if (pdepth[id] > maxd) maxd = pdepth[id];
    }
    for (int d = 1; d <= maxd; d++)
      for (int id = 0; id < nt->count; id++) {
        if (pdepth[id] != d) continue;
        int body = a_proc_body(c, id);
        if (body >= 0) a_stamp_subtree(c, body, procof, id, 0);
        int pn = a_proc_params_node(c, id);
        if (pn >= 0) a_stamp_subtree(c, pn, procof, id, 0);
      }
  }
  free(pdepth);

  /* The two walks per captured name below read only two kinds of node: the
     writes, and the procs and block calls that may bind the name. Listed
     once, in node order, they were whole-table walks per name per proc. */
  int *wl = sp_xmalloc(sizeof(int) * (size_t)(nt->count + 1));
  int *ql = sp_xmalloc(sizeof(int) * (size_t)(nt->count + 1));
  char *qproc = sp_xcalloc((size_t)nt->count + 1, 1);
  int nwl = 0, nql = 0;
  if (wl && ql && qproc)
    for (int q = 0; q < nt->count; q++) {
      if (nt_is_lvar_write_kind(nt_kind(nt, q))) wl[nwl++] = q;
      int qp = is_proc_create(c, q);
      int qb = 0;
      if (!qp && (nt_kind(nt, q) == NK_CallNode || nt_is_super_kind(nt_kind(nt, q)))) {
        int qblk = nt_ref(nt, q, "block");
        qb = qblk >= 0 && nt_kind(nt, qblk) == NK_BlockNode;
      }
      if (qp || qb) { qproc[q] = (char)qp; ql[nql++] = q; }
    }
  MpIx wix = {0}, qix = {0};
  for (int wi = 0; wi < nwl; wi++) {
    const char *wn = nt_str(nt, wl[wi], "name");
    if (wn) mp_add(&wix, wn, c->nscope[wl[wi]], wl[wi]);
  }
  for (int qi = 0; qi < nql; qi++) {
    int q = ql[qi];
    a_index_frame_params(&qix, nt, q, a_proc_params_node(c, q),
                         a_frame_cells_params(c, q, qproc[q]), qproc[q]);
  }

  for (int id = 0; id < nt->count; id++) {
    if (!a_proc_create_or_lifted(c, id) && !a_block_forwarded_to_proc(c, id)) continue;
    /* A fiber/generator only needs a cell for a *value-type* capture, where a
       by-value copy would drop the write. A captured heap object (string, array,
       hash, ...) is already shared by pointer -- in-place mutation reaches the
       enclosing scope -- and the cell machinery does not handle some of those
       types (e.g. a mutable-string buffer), so leave them by value. */
    int fib_create = a_is_fiber_or_gen_create(c, id);
    /* a lifted iteration block is consumed while its call runs; everything
       else here may hold its cells past the call (see LocalVar.cell_outlives) */
    int outlives = !(a_block_is_lifted(c, id) && !an_adjacent_predicate_mode(c, id) &&
                     !is_proc_create(c, id) && !fib_create &&
                     !is_handler_proc_block(c, id) && !a_block_forwarded_to_proc(c, id));
    /* ...nor does the capture-wrap lambda (desugar_block_capture_wrap): it is
       called where it is made and returns inside the iteration, so its cells
       end with the call. Counted as outliving, a parameter it captured lost
       the by-reference ABI, and every append to lobsters' `io` in show_into
       landed in a copy the caller never saw (#5087). */
    if (nt_int(nt, id, "cap_iife", 0)) outlives = 0;
    int body = a_proc_body(c, id);
    if (body < 0) continue;
    int encl = c->nscope[id];
    ANameSet params = {0}, used = {0};
    int pn = a_proc_params_node(c, id);
    /* keyword params bind BOXED (extracted from the call-site kwargs hash),
       so their static type is poly -- an untyped one lets the body's tail
       mis-derive (a `[a, k]` settled INT_ARRAY and misread the PolyArray,
       #2728). Seeded: the write pass's reset must not wipe it. */
    {
      int kn2 = 0; const int *kws2 = pn >= 0 ? nt_arr(nt, pn, "keywords", &kn2) : NULL;
      Scope *pbs2 = kn2 > 0 ? comp_scope_of(c, id) : NULL;
      for (int k2 = 0; k2 < kn2 && pbs2; k2++) {
        const char *kname2 = nt_str(nt, kws2[k2], "name");
        LocalVar *klv2 = kname2 ? scope_local_intern(pbs2, kname2) : NULL;
        if (klv2 && klv2->type == TY_UNKNOWN) { lv_set_type(klv2, TY_POLY); klv2->rbs_seeded = 1; }
      }
      /* `**kw` binds the whole boxed kwargs hash: poly likewise */
      int kwrest2 = pn >= 0 ? nt_ref(nt, pn, "keyword_rest") : -1;
      NodeKind kwrty2_k = nt_kind(nt, kwrest2);
      if (kwrty2_k == NK_KeywordRestParameterNode) {
        const char *krn2 = nt_str(nt, kwrest2, "name");
        Scope *pbs3 = comp_scope_of(c, id);
        LocalVar *krv2 = (krn2 && pbs3) ? scope_local_intern(pbs3, krn2) : NULL;
        if (krv2 && krv2->type == TY_UNKNOWN) { lv_set_type(krv2, TY_POLY); krv2->rbs_seeded = 1; }
      }
    }
    /* ENV's block mutators (delete_if/keep_if/...) pass (key, value) string
       pairs; seed the params so the proc binds them as strings (#2832) */
    {
      const char *cnm2 = nt_str(nt, id, "name");
      int crecv2 = nt_ref(nt, id, "receiver");
      if (cnm2 && crecv2 >= 0 && nt_kind(nt, crecv2) == NK_ConstantReadNode &&
          nt_name_is(nt, crecv2, SYM_ENV)) {
        int ern = 0; const int *ereqs = pn >= 0 ? nt_arr(nt, pn, "requireds", &ern) : NULL;
        Scope *epbs = comp_scope_of(c, id);
        for (int ek = 0; ek < ern && ek < 2 && epbs; ek++) {
          const char *ernm = nt_str(nt, ereqs[ek], "name");
          LocalVar *erlv = ernm ? scope_local_intern(epbs, ernm) : NULL;
          if (erlv && (erlv->type == TY_UNKNOWN || erlv->type == TY_INT)) {
            lv_set_type(erlv, TY_STRING);
            erlv->rbs_seeded = 1;
          }
        }
      }
    }
    /* Fiber.blocking { |fiber| } passes the running fiber */
    {
      const char *fbn = nt_str(nt, id, "name");
      int fbr = nt_ref(nt, id, "receiver");
      if (fbn && sp_streq(fbn, "blocking") && fbr >= 0 && nt_kind(nt, fbr) == NK_ConstantReadNode &&
          nt_name_is(nt, fbr, SYM_FIBER)) {
        int frn = 0; const int *freqs = pn >= 0 ? nt_arr(nt, pn, "requireds", &frn) : NULL;
        Scope *fbs = frn > 0 ? comp_scope_of(c, id) : NULL;
        const char *fpn = fbs ? nt_str(nt, freqs[0], "name") : NULL;
        LocalVar *flv = fpn ? scope_local_intern(fbs, fpn) : NULL;
        if (flv && flv->type == TY_UNKNOWN) { lv_set_type(flv, TY_FIBER); flv->rbs_seeded = 1; }
      }
    }
    { const char *bpn = a_type_proc_block_param(c, id, pn); if (bpn) aname_add(&params, bpn); }
    if (pn >= 0) { int rn = 0; const int *reqs = nt_arr(nt, pn, "requireds", &rn); for (int k = 0; k < rn; k++) aname_add(&params, nt_str(nt, reqs[k], "name")); }
    /* an optional is the proc's own too: a later default that writes it
       (`|a = 1, b = (a = 4)|`) is no capture of an enclosing local */
    if (pn >= 0) { int on = 0; const int *opts = nt_arr(nt, pn, "optionals", &on); for (int k = 0; k < on; k++) aname_add(&params, nt_str(nt, opts[k], "name")); }
    a_collect_used(c, body, &used);
    a_collect_alias_used(c, body, &used, 0);
    /* an optional or keyword default is evaluated in the proc's frame */
    a_collect_used(c, pn, &used);
    Scope *es = &c->scopes[encl];
    for (int u = 0; u < used.n; u++) {
      const char *nm = used.v[u];
      if (aname_has(&params, nm)) continue;          /* the proc's own param */
      LocalVar *lv = scope_local(es, nm);
      if (!lv) continue;                              /* not an enclosing local */
      int owned = lv->is_param || lv->is_lastline == LL_DEF;
      int myframe = procof ? procof[id] : -1;
      /* (a thread's or fiber's block owns the $_ that only a proc in it reads) */
      for (int f = myframe; f >= 0 && !owned && lv->is_lastline == LL_BLOCK; f = procof[f]) {
        int fb = nt_is_block_kind(nt_kind(nt, f)) ? f : nt_ref(nt, f, "block");
        owned = nt_scope_has_local(nt, fb, nm);
      }
      int nwn = 0; const int *wns = mp_get(&wix, nm, encl, &nwn);
      for (int wi = 0; wi < nwn && !owned; wi++) {
        int w = wns[wi];
        if (c->nscope[w] != encl) continue;
        const char *wn = nt_str(nt, w, "name");
        if (!wn || !sp_streq(wn, nm)) continue;
        if (!procof) { if (!inproc[w]) owned = 1; continue; }
        /* The write's frame is this proc's own, or one that ENCLOSES it. An
           enclosing frame's write is just as capturable: a_collect_used is
           deep, so every proc between that write and this reader has the name
           in its own used set and cells it too, and the chain of cells is what
           this proc reads through. Accepting only myframe refused a block
           nested inside a Thread whose body never names the variable directly
           -- the write sat in the outermost frame, two levels up, and the
           compiler reported an uncaptured outer variable (#4349). */
        int wf = procof[w], f = myframe;
        for (;;) {
          if (wf == f) { owned = 1; break; }
          if (f < 0) break;
          f = procof[f];
        }
      }
      /* a param of an ENCLOSING proc: it lives in that proc's frame (a "later
         slice"), and this proc closes over it -- the enclosing proc's prologue
         materializes the cell (#2648). Only proc-fn enclosers: an inlined
         iterator block's params bind in the loop, where no cell exists yet. */
      /* The binding-site walk below runs whether or not a write already
         settled `owned`: a param of an INLINED iteration block that the body
         also REASSIGNS is owned by the write, but the loop still binds it by
         writing the plain C slot, so it needs the shadow slot all the same
         (the cell alone left `lv_i` undeclared, and the C build failed). */
      int shadow = 0;
      {
        int owned_q = 0;
        int nqn = 0; const int *qns = mp_get(&qix, nm, -1, &nqn);
        for (int qi = 0; qi < nqn && !owned_q; qi++) {
          int q = qns[qi];
          if (q == id) continue;
          /* An INLINED iteration block binds its params in the loop, where the
             emitters write the plain C slot -- so celling one needs the slot
             kept alongside the cell (LocalVar.cell_shadow) and copied in at the
             top of the body. Refusing instead left a proc lifted out of a
             nested block with nowhere to read the enclosing loop variable, and
             the emitter had to reject the whole program. */
          int q_is_proc = qproc[q];
          /* The index already established that q binds nm. A closure
             in a default sees earlier slots of this same frame too. */
          int qb = a_proc_body(c, q);
          int pnq = q_is_proc ? a_proc_params_node(c, q) : -1;
          if ((qb >= 0 && mc_body_contains(nt, qb, id, mc_bidx, mc_nroots, &mc_bodies, &mc_nbodies, &mc_capbodies)) ||
              (pnq >= 0 && mc_body_contains(nt, pnq, id, mc_bidx, mc_nroots, &mc_bodies, &mc_nbodies, &mc_capbodies))) {
            owned_q = 1; shadow = !q_is_proc;
          }
        }
        if (owned_q) owned = 1;
      }
      if (owned) {
        /* A fiber/generator now cells a captured heap object too (string /
           array / hash / object), via a typed-pointer cell, so a reassignment
           in the body reaches the enclosing scope. In-place mutation of a
           non-reassigned capture stays by pointer (the var isn't `owned`, so it
           never reaches here). Value-type objects have no stable pointer. */
        /* an sp_Proc* is a heap pointer with a stable identity, so a fiber or
           thread body can hold it in a typed cell -- which is what a lowered
           method's forwarded block needs to reach a yield inside such a body */
        int heap_ptr = (ty_is_string(lv->type) ||
                        lv->type == TY_PROC ||
                        /* `f = Fiber.new { f.resume }` reads its own handle */
                        lv->type == TY_FIBER || lv->type == TY_THREAD ||
                        ty_is_array(lv->type) ||
                        ty_is_hash(lv->type) || ty_is_object(lv->type)) &&
                       !comp_ty_value_obj(c, lv->type);
        /* Another kind (a File, a Symbol, a Range, a Queue) is copied into
           the body while its writes are done before the body is made, and
           shares the cell once a write may run after that. A kind with no
           cell of its own (repr_cell_capturable) is copied in both cases. */
        if (fib_create && lv->type != TY_INT && lv->type != TY_BOOL &&
            lv->type != TY_FLOAT && lv->type != TY_POLY && !heap_ptr) {
          int late = 0;
          if (!repr_cell_capturable(c, lv)) continue;
          for (int wi = 0; wi < nwn && !late; wi++)
            if (c->nscope[wns[wi]] == encl) late = a_write_may_follow(c, id, wns[wi]);
          if (!late) continue;
        }
        { lv->is_cell = 1; comp_touch_scope(lv->owner); }
        if (outlives) lv->cell_outlives = 1;
        if (shadow) lv->cell_shadow = 1;
        /* A write in this proc's body, its own frame's or a block's nested
           in it, assigns the cell wherever the proc is later called from. A
           block the call consumes counts too: one bound to a `&b` parameter
           may be kept and called after it (`def keep(&b) = $kept = b`). So
           does a write in a parameter's default, which runs in the proc's
           frame when a call leaves the parameter out
           (`->(q = (v = 0)) { 5 }`); procof stamps only the body. */
        for (int wi = 0; wi < nwn && !lv->proc_rebinds; wi++) {
          int w = wns[wi];
          const char *wn = nt_str(nt, w, "name");
          if (c->nscope[w] != encl || !wn || !sp_streq(wn, nm)) continue;
          if (pn >= 0 && nt_subtree_contains(nt, pn, w)) { lv->proc_rebinds = 1; continue; }
          if (!procof) { lv->proc_rebinds = nt_subtree_contains(nt, body, w); continue; }
          for (int f = procof[w]; f >= 0; f = procof[f])
            if (f == id) { lv->proc_rebinds = 1; break; }
        }
      }
    }
    free(params.v); free(used.v);
  }
  free(procof);
  free(inproc); free(wl); free(ql); free(qproc);
  for (int i = 0; i < mc_nbodies; i++) free(mc_bodies[i].v);
  free(mc_bodies); free(mc_bidx);
  mp_free(&wix); mp_free(&qix);
  mark_env_captures(c);
}

/* ---- bigint loop-variable detection ---- */
/* Scan a while-loop body for `x = x * y` or `x *= y` patterns and collect
   the variable names in a heap-allocated array. Returns the count; caller
   must free the returned array. */
static void bigint_scan_body(const NodeTable *nt, int id, char ***names, int *n, int *cap) {
  if (id < 0) return;
  NodeKind ty_k = nt_kind(nt, id);
  if (ty_k == NK_NONE) return;
  /* x *= y  (LocalVariableOperatorWriteNode with * or **) */
  if (ty_k == NK_LocalVariableOperatorWriteNode) {
    const char *op = nt_str(nt, id, "binary_operator");
    if (op && (is_mul_or_pow(op))) {
      const char *nm = nt_str(nt, id, "name");
      if (nm) {
        for (int k = 0; k < *n; k++) if (sp_streq((*names)[k], nm)) goto skip_mul;
        if (*n >= *cap) { *cap = (*cap * 2) + 4; *names = (char **)sp_xrealloc(*names, (size_t)*cap * sizeof(char *)); }
        (*names)[(*n)++] = (char *)nm;
        skip_mul:;
      }
    }
  }
  /* x = x * y  (LocalVariableWriteNode where value is CallNode * with recv = x) */
  if (ty_k == NK_LocalVariableWriteNode) {
    const char *nm = nt_str(nt, id, "name");
    int val = nt_ref(nt, id, "value");
    if (nm && val >= 0 && nt_kind(nt, val) == NK_CallNode) {
      const char *op2 = nt_str(nt, val, "name");
      int recv2 = nt_ref(nt, val, "receiver");
      if (op2 && (is_mul_or_pow(op2)) && recv2 >= 0 &&
          nt_kind(nt, recv2) == NK_LocalVariableReadNode &&
          sp_streq(nt_str(nt, recv2, "name") ? nt_str(nt, recv2, "name") : "", nm)) {
        for (int k = 0; k < *n; k++) if (sp_streq((*names)[k], nm)) goto skip_lv;
        if (*n >= *cap) { *cap = (*cap * 2) + 4; *names = (char **)sp_xrealloc(*names, (size_t)*cap * sizeof(char *)); }
        (*names)[(*n)++] = (char *)nm;
        skip_lv:;
      }
    }
  }
  /* Recurse into body / stmts / subsequent */
  bigint_scan_body(nt, nt_ref(nt, id, "body"), names, n, cap);
  int sn = 0; const int *stmts2 = nt_arr(nt, id, "body", &sn);
  for (int k = 0; k < sn; k++) bigint_scan_body(nt, stmts2[k], names, n, cap);
  bigint_scan_body(nt, nt_ref(nt, id, "subsequent"), names, n, cap);
}

void detect_bigint_loop_vars(Compiler *c) {
  if (g_wrap_mode || g_no_bigint) return;   /* (see infer_bigint_loop_locals) */
  const NodeTable *nt = c->nt;
  for (int id = 0; id < nt->count; id++) {
    NodeKind ty_k = nt_kind(nt, id);
    if (ty_k != NK_WhileNode) continue;
    int body = nt_ref(nt, id, "statements");
    if (body < 0) continue;
    char **cands = NULL; int ncands = 0, cap = 0;
    bigint_scan_body(nt, body, &cands, &ncands, &cap);
    /* Promote matching TY_INT locals to TY_BIGINT */
    for (int k = 0; k < ncands; k++) {
      Scope *s = comp_scope_of(c, id);
      LocalVar *lv = s ? scope_local(s, cands[k]) : NULL;
      if (lv && lv->type == TY_INT && !lv->rbs_seeded) lv_set_type(lv, TY_BIGINT);
    }
    free(cands);
  }
}

/* The value a write actually CARRIES, looking through a chain. infer_type of
   a write node answers the target's slot type, which is right for the
   expression's value (`a = (b = x)` evaluates to b's slot) but wrong as
   evidence about this assignment: `a = b = 0` puts 0 in both, and b widening
   to Bignum later says nothing about a. Reading the slot promoted a through
   the chain, and a return of `[a]` then declared a typed array while the body
   built a poly one -- a C function whose result type is not what it returns
   (#4686). */
static int bigint_cascade_value_node(const NodeTable *nt, int id) {
  int v = nt_ref(nt, id, "value");
  for (int guard = 0; v >= 0 && guard < 64; guard++) {
    NodeKind k = nt_kind(nt, v);
    if (k != NK_LocalVariableWriteNode) break;
    v = nt_ref(nt, v, "value");
  }
  return v;
}

/* After detect_bigint_loop_vars promotes some locals to TY_BIGINT, cascade
   the promotion to variables assigned from bigint-typed expressions. */
void propagate_bigint_cascade(Compiler *c) {
  const NodeTable *nt = c->nt;
  int changed = 1;
  while (changed) {
    changed = 0;
    for (int id = 0; id < nt->count; id++) {
      NodeKind k = nt_kind(nt, id);
      if (k == NK_NONE) continue;
      if (k == NK_LocalVariableWriteNode) {
        const char *nm = nt_str(nt, id, "name");
        Scope *s = comp_scope_of(c, id);
        LocalVar *lv = nm ? scope_local(s, nm) : NULL;
        if (!lv || lv->type != TY_INT || lv->rbs_seeded) continue;
        TyKind vt = infer_type(c, bigint_cascade_value_node(nt, id));
        if (vt == TY_BIGINT) { lv_set_type(lv, TY_BIGINT); changed = 1; }
      }
      else if (k == NK_LocalVariableOperatorWriteNode) {
        const char *nm = nt_str(nt, id, "name");
        Scope *s = comp_scope_of(c, id);
        LocalVar *lv = nm ? scope_local(s, nm) : NULL;
        if (!lv || lv->type != TY_INT || lv->rbs_seeded) continue;
        TyKind vt = infer_type(c, nt_ref(nt, id, "value"));
        if (vt == TY_BIGINT) { lv_set_type(lv, TY_BIGINT); changed = 1; }
      }
    }
  }
}
