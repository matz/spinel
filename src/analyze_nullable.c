/* analyze_nullable.c -- nullability, non-nil fact propagation, nil-free arrays,
 * and nullable seed marking, split out of analyze.c. */
#include <limits.h>
#include <stdint.h>
#include "analyze_nullable.h"
#include "builtin_names.h"
#include "builtin_ops.h"
#include "call_plan.h"
#include "decide.h"
#include "holder.h"
#include "implicit_calls.h"
#include "method_table_check.h"
#include "value_origin.h"
#include "value_pos.h"

/* Names whose miss answers nil while the type stays TY_INT (a search index, a
   pop off an empty array): the slot they leave holds nil. */
/* A File::Stat field on an IO (or a boxed value the call reaches one
   through), `File.size?` and `File.world_readable?` / `world_writable?`
   answer nil where the stat fails, the file is empty or others may not read
   or write it: the runtime's sp_stat_field / sp_file_size_q /
   sp_file_world_* answer an sp_oint. */
int file_stat_nil_call(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  if (v < 0 || nt_kind(nt, v) != NK_CallNode) return 0;
  /* (a block the builtin leaves unused is none: `v.size { }` and `v.size(&b)` are the blockless call, as their
     emission reads them) */
  if (nt_ref(nt, v, "block") >= 0) {
    const char *bn = nt_str(nt, v, "name");
    if (!bn || !builtin_ignores_block_at(c, v, bn)) return 0;
  }
  const char *nm = nt_str(nt, v, "name");
  int rc = nt_ref(nt, v, "receiver");
  if (!nm || rc < 0) return 0;
  int args = nt_ref(nt, v, "arguments"), argc = 0;
  if (args >= 0) nt_arr(nt, args, "arguments", &argc);
  /* File.size? / File.world_readable? / File.world_writable?: sp_oint too
     (sp_file_size_q, sp_file_world_readable / _writable), nil where the
     file is missing or empty / others may not read or write it */
  if ((sp_streq(nm, "size?") || sp_streq(nm, "world_readable?") || sp_streq(nm, "world_writable?")) &&
      argc == 1 && nt_kind(nt, rc) == NK_ConstantReadNode) {
    const char *cn = nt_str(nt, rc, "name");
    return cn && (sp_streq(cn, "File") || sp_streq(cn, "FileTest"));
  }
  /* `size` on a boxed value: a Range of non-numbers answers nil (sp_poly_size) */
  if (sp_streq(nm, "size") && argc == 0 && infer_type(c, rc) == TY_POLY) return 1;
  /* a stat's numeric fields and size?, each of which can read nil */
  if (argc != 0 || (stat_field_slot(nm) < 0 && !sp_streq(nm, "size?"))) return 0;
  TyKind rt = infer_type(c, rc);
  if (rt == TY_IO) return 1;
  if (rt != TY_POLY) return 0;
  /* a boxed receiver: only where no class of the program answers the name
     (its dispatch is the IO's) */
  for (int k = 0; k < c->nclasses; k++)
    if (call_answers(c, v, k, nm, 0, NULL)) return 0;
  return 1;
}

/* Is a `new` on recv a run-time switch over every class of the program: a
   class value no analysis names (`Object.const_get(x).new`, `o.class.new`),
   not a constant, self, an inline `Struct.new(...)`, a `self.class` naming
   one class or a local holding one? (#9093) */
int new_recv_every_class(Compiler *c, int recv) {
  if (recv < 0) return 0;
  NodeKind rk = nt_kind(c->nt, recv);
  /* (a constant that names a class is that class; one of no fixed kind, `S =
     k.new(:x)` with k a Class value, holds what its writes hold) */
  if (((rk == NK_ConstantReadNode || rk == NK_ConstantPathNode) && const_node_class_index(c, recv) >= 0) ||
      rk == NK_SelfNode) return 0;
  /* (a constant a Class value of no known class names, `B = y(Data) { |v| v }.define(:x)`, is one: its dispatch
     builds each record the call plan finds it may hold, whose members take the arguments) */
  if (rk == NK_ConstantReadNode || rk == NK_ConstantPathNode) {
    TyKind ct = infer_type(c, recv);
    if (ct != TY_POLY && ct != TY_CLASS) return 0;
    /* A qualified constant can hold a class value too (Box::K = Foo).
       Leave builtin constants and direct record definitions to their own constructors. */
    if (ct == TY_CLASS && rk == NK_ConstantPathNode) {
      LocalVar *lv = comp_const_at(c, recv);
      if (!lv || (lv->type != TY_CLASS && lv->type != TY_POLY) || const_node_builtin_name(c, recv)) return 0;
    } else if (ct == TY_CLASS) {
      int w = const_writes_single(c, nt_str(c->nt, recv, "name"));
      if (w < 0 || class_def_record(c->nt, w) >= 0) return 0;
    }
  }
  if (rk == NK_CallNode && class_def_is_record_call(c->nt, recv)) return 0;
  if (self_class_static_ci(c, recv) >= 0 || class_var_static_ci(c, recv) >= 0) return 0;
  TyKind rt = infer_type(c, recv);
  return rt == TY_CLASS || rt == TY_POLY;
}
/* The classes a `new` receiver can be: a local holding one class, a
   constant, or a class value chosen at run time -- each branch of a `?:`,
   an `if`, an `unless`, a `case`, a `case`/`in`, a `begin`, a rescue
   modifier, either side of a `||` or the right side of a `&&`, a
   parenthesized one, or an element of a literal Array of them
   (`[A, B][i]`). Up to cap of them, in *out; answers the count, or 0 when
   some value the receiver can be names no class here (a call, a local no
   class is known to hold, a branch that is missing) or the classes do not
   all fit: the caller then takes the receiver for a class value no analysis
   names, and builds every class. A partial set built only the classes it
   named, and a class outside it, chosen at run time, was read as another. */
typedef struct {
  Compiler *c;
  int *out;
  int cap, n, ok;
} NewRecvArms;
static int new_recv_arm(const VpLeaf *leaf, void *ud) {
  NewRecvArms *a = ud;
  int k = leaf->kind == VPK_EXPR && a->cap - a->n > 0 ? new_recv_classes(a->c, leaf->node, a->out + a->n, a->cap - a->n) : 0;
  if (k <= 0) {
    a->ok = 0;
    return 1;
  }
  a->n += k;
  return 0;
}
/* The iterators whose block's first parameter is each element in turn */
static int elem_block_iter(const char *nm) {
  static const char *const IT[] = { "each", "map", "collect", "flat_map", "collect_concat", "select",
    "filter", "reject", "find", "detect", "each_with_index", "filter_map", "any?", "all?", "none?",
    "one?", "sum", "count", "min_by", "max_by", "sort_by", "group_by", "partition", "find_index",
    "each_entry", "take_while", "drop_while", NULL };
  return nm && str_in(nm, IT);
}

/* A read of a block's first parameter where the block walks a literal
   Array (`[A, B].map { |k| k.new(v) }`) and nothing in it writes the
   parameter: the classes the literal's elements name, as new_recv_classes
   answers for `[A, B][i]`. 0 otherwise. */
static int new_recv_block_param_classes(Compiler *c, int recv, int *out, int cap) {
  const NodeTable *nt = c->nt;
  const char *vn = nt_str(nt, recv, "name");
  if (!vn) return 0;
  const int *par = comp_parent_map(c);
  int blk = -1;
  for (int p = par[recv]; p >= 0 && blk < 0; p = par[p]) {
    NodeKind pk = nt_kind(nt, p);
    if (pk == NK_DefNode || pk == NK_ClassNode || pk == NK_ModuleNode || pk == NK_LambdaNode) return 0;
    if (pk != NK_BlockNode) continue;
    int bp = nt_ref(nt, p, "parameters");
    int ps = bp >= 0 ? nt_ref(nt, bp, "parameters") : -1;
    int rn = 0; const int *rq = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL;
    for (int i = 0; i < rn; i++) {
      const char *pn = nt_str(nt, rq[i], "name");
      if (pn && sp_streq(pn, vn)) {
        if (i != 0 || nt_kind(nt, rq[i]) != NK_RequiredParameterNode) return 0;
        blk = p;
      }
    }
    /* a block that declares the name among its locals otherwise shadows it */
    if (blk < 0 && nt_block_local_node(nt, p, vn) >= 0) return 0;
  }
  if (blk < 0) return 0;
  int call = par[blk];
  if (call < 0 || nt_kind(nt, call) != NK_CallNode || nt_ref(nt, call, "block") != blk ||
      !elem_block_iter(nt_str(nt, call, "name")))
    return 0;
  int ar = nt_ref(nt, call, "receiver");
  if (ar < 0 || nt_kind(nt, ar) != NK_ArrayNode) return 0;
  /* the parameter keeps the element: no write of the name inside the block */
  Scope *sc = comp_scope_of(c, recv);
  if (!sc) return 0;
  for (int w = comp_lvw_first_sc(c, (int)(sc - c->scopes), vn); w >= 0; w = comp_lvw_next_sc(c, w)) {
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, vn)) continue;
    for (int p = par[w]; p >= 0; p = par[p]) if (p == blk) return 0;
  }
  int en = 0; const int *ev = nt_arr(nt, ar, "elements", &en);
  int n = 0;
  for (int e = 0; e < en; e++) {
    int k = n < cap ? new_recv_classes(c, ev[e], out + n, cap - n) : 0;
    if (k <= 0) return 0;
    n += k;
  }
  return n;
}

int new_recv_classes(Compiler *c, int recv, int *out, int cap) {
  const NodeTable *nt = c->nt;
  if (recv < 0 || cap <= 0) return 0;
  NodeKind rk = nt_kind(nt, recv);
  if (rk == NK_LocalVariableReadNode) {
    int k = class_var_static_ci(c, recv);
    if (k < 0) return new_recv_block_param_classes(c, recv, out, cap);
    out[0] = k; return 1;
  }
  if (nt_is_const_ref_kind(rk)) {
    int k = const_node_class_index(c, recv);
    if (k < 0) return 0;
    out[0] = k; return 1;
  }
  if (rk == NK_ParenthesesNode || rk == NK_IfNode || rk == NK_UnlessNode || rk == NK_CaseNode ||
      rk == NK_CaseMatchNode || rk == NK_OrNode || rk == NK_AndNode || rk == NK_BeginNode ||
      rk == NK_RescueModifierNode || rk == NK_ElseNode || rk == NK_StatementsNode) {
    NewRecvArms a = { c, out, cap, 0, 1 };
    for_each_value_position(nt, recv, VPS_ALL, new_recv_arm, &a);
    return a.ok ? a.n : 0;
  }
  /* `self.class` in a method of a class none inherits from */
  int own = self_class_static_ci(c, recv);
  if (own >= 0) { out[0] = own; return 1; }
  /* `Struct.new(:a).new(v)` */
  int made = rk == NK_CallNode ? class_var_static_ci(c, recv) : -1;
  if (made >= 0) { out[0] = made; return 1; }
  /* `[A, B][i]`: every element of the literal */
  if (rk == NK_CallNode && nt_name_is(nt, recv, SYM_AREF)) {
    int ar = nt_ref(nt, recv, "receiver");
    if (ar < 0 || nt_kind(nt, ar) != NK_ArrayNode) return 0;
    int en = 0; const int *ev = nt_arr(nt, ar, "elements", &en);
    int n = 0;
    for (int e = 0; e < en; e++) {
      int k = n < cap ? new_recv_classes(c, ev[e], out + n, cap - n) : 0;
      if (k <= 0) return 0;
      n += k;
    }
    return n;
  }
  return 0;
}

/* Can a Bignum value be nil by its form? Not a literal, nor the answer of an
   operator. No nil fact is kept for a Bignum (nil_fact_tracked). */
int nn_bigint_can_be_nil(const NodeTable *nt, int v) {
  v = nt_paren_single(nt, v);
  if (v < 0 || nt_kind(nt, v) == NK_IntegerNode) return 0;
  const char *nm = nt_kind(nt, v) == NK_CallNode ? nt_str(nt, v, "name") : NULL;
  return !nm || !(is_arith_op(nm) || is_int_bit_op(nm));
}
static int nullable_int_call_name(const char *nm) {
  if (!nm) return 0;
  static const char *const N[] = {
    "index", "rindex", "find_index", "byteindex", "byterindex", "delete_at", "slice!", "pop", "shift",
    "delete", "nonzero?", "infinite?", "getbyte", "bsearch", "bsearch_index", "unpack1",
    /* Process::Status: nil when the process did not exit / was not signaled */
    "exitstatus", "termsig", "stopsig",
    /* `a <=> b` answers nil when the two are not comparable, and the poly
       helper spells that with the nil flag like every other nullable int */
    "<=>", NULL };
  return str_in(nm, N);
}
/* Calls whose Integer or Float answer is a boxed value unboxed into the
   slot, and which can answer nil: the unbox sets the slot's nil flag, so
   the value is a nullable one. `r&.m` is nil when r is; `p x` hands back x
   (and a bare `p`, nil); a `catch` answers what a `throw` carried, nil by
   default; a Proc's call answers its body's value, which arrives boxed. */
static int nn_call_unboxes_nil(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, v, "name");
  if (!nm) return 0;
  if (comp_safe_nav(c, v)) return 1;
  int rcv = nt_ref(nt, v, "receiver");
  if (rcv < 0) {
    if (comp_self_call_mi(c, v, nm) >= 0) return 0;   /* the program's own p or catch */
    if (sp_streq(nm, "catch")) return 1;
    if (nt_ref(nt, v, "block") < 0 ? sp_streq(nm, "p") : is_inspect_print(nm) && an_output_block_ok(c, v)) {
      int ca = nt_ref(nt, v, "arguments"); int an = 0;
      const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
      return an == 0 || (an == 1 && nullable_int_value(c, av[0]));
    }
    return 0;
  }
  if (is_proc_invoke(nm) && infer_type(c, rcv) == TY_PROC) return 1;
  /* (...and a Method's, whose answer arrives boxed too: `0.method(:nonzero?).call` is nil) */
  if (is_proc_invoke(nm) && infer_type(c, rcv) == TY_METHOD) return 1;
  /* Reflection reads the same slot, and its nil byte, as an ivar reader.
     A boxed receiver can also lack the slot altogether. Keep that nil
     through boxing, scalar operations and assignments to other locals.
     remove_instance_variable answers the field it removes: the same read. */
  if (sp_streq(nm, "instance_variable_get") || sp_streq(nm, "remove_instance_variable")) {
    int an; const int *av = nt_call_args(nt, v, &an);
    if (an != 1) return 0;
    NodeKind ak = nt_kind(nt, av[0]);
    const char *sym = ak == NK_SymbolNode ? nt_str(nt, av[0], "value")
                    : ak == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
    if (!sym || sym[0] != '@') return 0;
    TyKind rt = infer_type(c, rcv);
    if (rt == TY_POLY) return 1;
    if (ty_is_object(rt)) {
      int cid = ty_object_class(rt);
      if (call_target(c, v, cid, nm, 0, NULL) >= 0) return 0;
      ClassInfo *ci = &c->classes[cid];
      int iv = comp_inst_ivar_index(ci, sym);
      return iv >= 0 && (!ci->is_struct || iv >= ci->nmembers) &&
             (ty_is_int_or_float(ci->ivar_types[iv]));
    }
  }
  return 0;
}

/* A method's own answer can be nil in an Integer or Float slot: its value is
   nil (`def m = nil`), or its scalar return can hold nil. */
static int method_answers_nil(const Scope *m) {
  return m->ret == TY_NIL || m->ret_nullable_int;
}

/* A scalar slot on a class the fixpoint could not pin to a receiver still
   dispatches at runtime: codegen emits a cls_id switch over every class that
   defines the name. Ask whether ANY of those targets can answer nil.
   Over-marking here only costs the boxing branch; missing one is the
   silent-wrong hash key of #3505, so the conservative direction is `yes`. */
/* The scopes named `cn` and the classes with a reader `cn` in their chain,
   per name: both are fixed once the program's methods and classes are, and
   a poly call asked for its nil scanned every scope and class per call --
   quadratic in the program, in codegen as well as in the rounds (scale-test). */
typedef struct { char *name; int *sc; int nsc; int *cls; int ncl; } PdnEnt;
static PdnEnt *pdn_tab = NULL;
static int pdn_cap = 0, pdn_used = 0, pdn_nscopes = -1, pdn_nclasses = -1;
static const Compiler *pdn_owner = NULL;
static unsigned pdn_hash(const char *s) { return sp_strhash(s); }
static void pdn_reset(void) {
  for (int i = 0; i < pdn_cap; i++) if (pdn_tab[i].name) { free(pdn_tab[i].name); free(pdn_tab[i].sc); free(pdn_tab[i].cls); }
  free(pdn_tab); pdn_tab = NULL; pdn_cap = pdn_used = 0;
}
static PdnEnt *pdn_slot(PdnEnt *tab, int cap, const char *cn) {
  unsigned i = pdn_hash(cn) & (unsigned)(cap - 1);
  while (tab[i].name && strcmp(tab[i].name, cn) != 0) i = (i + 1) & (unsigned)(cap - 1);
  return &tab[i];
}
static const PdnEnt *pdn_lookup(Compiler *c, const char *cn) {
  if (pdn_owner != c || pdn_nscopes != c->nscopes || pdn_nclasses != c->nclasses) {
    pdn_reset(); pdn_owner = c; pdn_nscopes = c->nscopes; pdn_nclasses = c->nclasses;
  }
  if (pdn_used * 2 >= pdn_cap) {
    int ncap = pdn_cap ? pdn_cap * 2 : 256;
    PdnEnt *nt2 = sp_xcalloc((size_t)ncap, sizeof *nt2);
    for (int i = 0; i < pdn_cap; i++) if (pdn_tab[i].name) *pdn_slot(nt2, ncap, pdn_tab[i].name) = pdn_tab[i];
    free(pdn_tab); pdn_tab = nt2; pdn_cap = ncap;
  }
  PdnEnt *e = pdn_slot(pdn_tab, pdn_cap, cn);
  if (e->name) return e;
  e->name = sp_xstrdup(cn);
  pdn_used++;
  /* (the scopes of the name from the table of them by name while the scope index is frozen, as
     an_scopes_named_first reads it, with no dependency noted: a scan of every scope per name asked grew as the
     names times the scopes) */
  if (comp_scope_index_is_frozen()) {
    for (int si = an_sbn_find(c, cn); si >= 0; si = si < c->nscopes ? an_sbn(c)->next[si] : -1) {
      e->sc = sp_xrealloc(e->sc, sizeof(int) * (size_t)(e->nsc + 1)); e->sc[e->nsc++] = si;
    }
  }
  else for (int si = 1; si < c->nscopes; si++)
    if (c->scopes[si].name && sp_streq(c->scopes[si].name, cn)) {
      e->sc = sp_xrealloc(e->sc, sizeof(int) * (size_t)(e->nsc + 1)); e->sc[e->nsc++] = si;
    }
  for (int ci = 0; ci < c->nclasses; ci++)
    /* (a candidate scan kept per name: the classes that may read it at any point) */
    if (call_attr_target(c, -1, ci, cn, CT_ATTR, NULL)) {
      e->cls = sp_xrealloc(e->cls, sizeof(int) * (size_t)(e->ncl + 1)); e->cls[e->ncl++] = ci;
    }
  return e;
}

static int poly_dispatch_nullable(Compiler *c, int v, const char *cn) {
  if (!cn) return 0;
  /* a target whose value is nil rides in the call's scalar slot as its nil
     too, when the call is typed Integer or Float (or nil) */
  TyKind vt = infer_type(c, v);
  int nil_rides = vt == TY_INT || vt == TY_FLOAT || vt == TY_NIL;
  const PdnEnt *pe = pdn_lookup(c, cn);
  /* only the methods the dispatch has arms for: a class the receiver's
     class fact rules out is no target (cplan_target_armed), as inference
     leaves it out of the call's type (comp_poly_candidates_at), and a
     class method only where the receiver can hold its class or module
     (cplan_target_reachable): `def self.arity` of a module is no arm of
     `listener.arity` on a Proc or a Method */
  for (int k = 0; k < pe->nsc; k++) {
    int si = pe->sc[k];
    if ((nil_rides ? method_answers_nil(&c->scopes[si]) : c->scopes[si].ret_nullable_int) &&
        cplan_target_armed(c, v, si) && cplan_target_reachable(c, v, si)) return 1;
  }
  /* ...and the method the plan binds on each candidate class where it is
     not the table's (cplan_cand_target): a version entry, under a name of
     its own, whose else arm may answer nil */
  for (int sg = 0; sg < 2; sg++) {
    int npc = 0;
    const PolyCand *pcs = sg ? comp_cmethod_candidates_at(c, v, cn, &npc) : comp_poly_candidates_at(c, v, cn, &npc);
    for (int k = 0; k < npc; k++) {
      int si = cplan_cand_target(c, v, cn, &pcs[k], sg ? CT_CMETHOD : 0);
      /* (an alias's method is filed under its own name, outside the table's) */
      if (si >= 0 && (si != pcs[k].mi || (c->scopes[si].name && !sp_streq(c->scopes[si].name, cn))) &&
          (nil_rides ? method_answers_nil(&c->scopes[si]) : c->scopes[si].ret_nullable_int)) return 1;
    }
  }
  /* an attr_reader over a scalar ivar: those slots start nil, their nil
     byte set (emit_ivar_nil_inits_from), so the read can answer nil like a
     `return nil` would -- the resolved-receiver twin of this lives in codegen's
     call_returns_nullable_int */
  int rcv = nt_ref(c->nt, v, "receiver");
  for (int k = 0; k < pe->ncl; k++) {
    int ci = pe->cls[k];
    if (cls_fact_excludes(c, rcv, ci)) continue;
    int iv = comp_attr_ivar_index(&c->classes[ci], comp_resolve_alias(c, ci, cn));
    if (iv >= 0 && (c->classes[ci].ivar_types[iv] == TY_INT ||
                    c->classes[ci].ivar_types[iv] == TY_FLOAT)) return 1;
    /* a boxed one (every Integer slot under --int-overflow=promote) starts
       nil too, and its nil rides in a scalar call's slot the same way */
    if (iv >= 0 && nil_rides && c->classes[ci].ivar_types[iv] == TY_POLY) return 1;
  }
  return 0;
}

/* The nil a poly call's own arms answer, apart from a `&.` guard's nil
   (repr.c's node_is_oint asks it on the safe-navigation re-entry, whose
   result slot still has to hold an arm's nil). */
int an_poly_dispatch_nullable(Compiler *c, int v, const char *cn) {
  return poly_dispatch_nullable(c, v, cn);
}

static int call_block_tail(Compiler *c, int call);
static int block_jumps_nil(Compiler *c, int blk);
/* Can the block call `call` hands to its method answer nil: the literal's
   tail or a jump of it, or, for the caller's own block passed on, that of a
   block written at one of the caller's calls? */
static int call_block_answers_nil(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  int blk = nt_ref(nt, call, "block"), tails[64], n = 0;
  if (blk < 0) return 0;
  if (nt_kind(nt, blk) == NK_BlockNode) {
    if (block_jumps_nil(c, blk) || (tails[0] = call_block_tail(c, call)) < 0) return 1;
    n = 1;
  }
  else {
    Scope *fs = call_forwards_own_block(c, call) ? comp_scope_of(c, call) : NULL;
    if (!fs) return 1;
    int sv_ybn = yield_block_tails_next; yield_block_tails_next = 1;
    n = yield_block_tails(c, (int)(fs - c->scopes), tails, (int)(sizeof tails / sizeof tails[0]));
    yield_block_tails_next = sv_ybn;
    if (n >= (int)(sizeof tails / sizeof tails[0])) return 1;
  }
  for (int i = 0; i < n; i++) {
    TyKind t = infer_type(c, tails[i]);
    if (ty_is_nil_void_or_unknown(t) || t == TY_POLY || nullable_int_value(c, tails[i])) return 1;
  }
  return 0;
}
int an_dispatch_hands_block_nil(Compiler *c, int call, int cid, int mi, const char *name) {
  if (cid < 0 || nt_ref(c->nt, call, "block") < 0) return 0;
  int nd = 0, over = 0, takes = mi >= 0 && c->scopes[mi].yields;
  const int *ds = comp_descendants(c, cid, &nd);
  for (int i = 0; i < nd && !(over && takes); i++) {
    if (cplan_kernel_def_unreached(c, ds[i], name)) continue;
    int kmi = call_target(c, call, ds[i], name, 0, NULL);
    if (kmi < 0 || kmi == mi) continue;
    over = 1;
    const Scope *k = &c->scopes[kmi];
    takes |= k->yields || k->entry || k->mixin_guarded || (k->blk_param && k->blk_param[0]);
  }
  return over && takes && call_block_answers_nil(c, call);
}

int an_scope_overrides(Compiler *c, int mi) {
  const Scope *s = &c->scopes[mi];
  if (!s->name || s->class_id < 0 || s->is_cmethod) return 0;
  int up = c->classes[s->class_id].parent;
  return (up >= 0 && call_target(c, -1, up, s->name, 0, NULL) >= 0) || cplan_root_method(c, -1, "Object", s->name, NULL) >= 0;
}
/* Does call v pass its method's block on to a method that yields, in an
   override? A switch may hand the override that block, whose call no walk of
   the override's own calls finds: its value, read out of a proc, may be nil. */
static int arm_passes_block_on(Compiler *c, int v) {
  if (!call_forwards_own_block(c, v)) return 0;
  const Scope *s = comp_scope_of(c, v);
  if (!s) return 0;
  int to = cplan_user_fresh(c, v).mi;
  if (to < 0 || !c->scopes[to].yields) return 0;
  return an_scope_overrides(c, (int)(s - c->scopes));
}
/* The same question of the switch between Object's method or a top-level def
   and the overrides below the receiver's class (cplan_plan_root_switch),
   whose arms the plan names. */
static int root_switch_nullable(Compiler *c, int v, const CallPlan *p, const char *cn) {
  TyKind vt = infer_type(c, v);
  int nil_rides = vt == TY_INT || vt == TY_FLOAT || vt == TY_NIL, nd = 0;
  const int *ds = comp_descendants(c, p->owner_ci, &nd);
  if (nil_rides && an_dispatch_hands_block_nil(c, v, p->owner_ci, p->mi, cn)) return 1;
  for (int i = -1; i < nd; i++) {
    int si = i < 0 ? p->mi : call_target(c, v, ds[i], cn, 0, NULL);
    /* (a nil-answering one whatever the call is typed: a `break` of another kind boxes the call, not the switch) */
    if (si >= 0 && (c->scopes[si].ret == TY_NIL || (nil_rides ? method_answers_nil(&c->scopes[si]) : c->scopes[si].ret_nullable_int))) return 1;
  }
  return 0;
}

/* Call `call` on class `cid` dispatches over the method `name` resolves to
   there and every descendant's override, which is how inference typed it
   (dispatch_ret_over): a nil-answering target among them rides in the call's
   scalar slot as its nil. Only the method the name resolved to was
   asked, and only for a scalar return, so a nil method beside an Integer one
   (`def nop = nil` in C, `def nop = 7` in D, or `c ? z : 1` over `def z =
   nil`) left the value unmarked, and nil's own methods (`to_a`, `to_h`,
   `=~`) raised Integer's NoMethodError. */
static int dispatch_answers_nil(Compiler *c, int call, int cid, const char *name, int cmeth) {
  if (cid < 0 || !name) return 0;
  int mi = call_target(c, call, cid, name, cmeth ? CT_CMETHOD : 0, NULL);
  if (mi >= 0 && method_answers_nil(&c->scopes[mi])) return 1;
  int nd = 0;
  const int *ds = comp_descendants(c, cid, &nd);
  for (int i = 0; i < nd; i++) {
    if (cplan_kernel_def_unreached(c, ds[i], name)) continue;
    int kmi = call_target(c, call, ds[i], name, cmeth ? CT_CMETHOD : 0, NULL);
    if (kmi >= 0 && kmi != mi && method_answers_nil(&c->scopes[kmi])) return 1;
  }
  return 0;
}

/* The int/float-array local `nm` is read or written at `at`, and is a candidate
   for the element marking: NULL when it is not one, or is already marked. */
static LocalVar *nullable_elem_local(Compiler *c, int at, const char *nm) {
  Scope *sc = nm ? comp_scope_of(c, at) : NULL;
  LocalVar *lv = sc ? scope_local(sc, nm) : NULL;
  if (!lv || (lv->nullable_int_elem & NIE_MARKED)) return NULL;
  return (ty_is_num_array(lv->type)) ? lv : NULL;
}

static LocalVar *elem_global(Compiler *c, int id) {
  const char *name = nt_str(c->nt, id, "name");
  const char *rn = name ? comp_resolve_gvar(c, name + 1) : NULL;
  return rn ? comp_gvar(c, rn) : NULL;
}

/* An array method whose result elements are the receiver's own, so element
   nilability passes straight through it. `compact` is deliberately absent: it
   is what REMOVES the nils. */
static int elem_preserving_call(const char *nm) {
  static const char *const N[] = { "select", "filter", "reject", "sort", "sort_by",
                                   "uniq", "reverse", "rotate", "take", "drop",
                                   "take_while", "drop_while", "shuffle", "to_a",
                                   "dup", "clone", "freeze", "slice",
                                   "flatten", "first", "last", "sample", "slice!", "*", "-",
                                   "&", "difference", "intersection", NULL };
  return str_in(nm, N);
}

/* A method that hands back one ELEMENT of its receiver. */
static int elem_returning_call(const char *nm) {
  static const char *const N[] = { "[]", "at", "first", "last", "min", "max",
                                   "sample", "pop", "shift", "fetch", "dig", NULL };
  return str_in(nm, N);
}

/* `a[i, n]` / `a[r]`: an index read answering a sub-array. */
int slice_read_call(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  int ca = nt_ref(nt, call, "arguments"); int an = 0;
  const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
  if (!av) return 0;
  return an == 2 || (an == 1 && an_range_index(c, av[0]));
}

/* The tail expression of a literal block attached to `call`, or -1. */
static int call_block_tail(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  int blk = nt_ref(nt, call, "block");
  if (blk < 0) return -1;
  int body = nt_ref(nt, blk, "body");
  if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) return -1;
  int n = 0; const int *st = nt_arr(nt, body, "body", &n);
  return st && n > 0 ? st[n - 1] : -1;
}

/* `arr.map.with_index(off) { }` (or collect): a map whose block is
   handed to with_index */
static int map_with_index_call(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, call, "name");
  int r = nt_ref(nt, call, "receiver");
  if (!nm || !sp_streq(nm, "with_index") || r < 0 || nt_kind(nt, r) != NK_CallNode ||
      nt_ref(nt, r, "block") >= 0) return 0;
  const char *rn = nt_str(nt, r, "name");
  return rn && is_map_alias(rn);
}

/* Can a `next` of call's block (its own, not a nested block's) answer nil:
   a bare `next`, or one whose value can be nil? Too many to read is a yes:
   an_block_nexts stops at a full buffer, so one slot past the 32 read tells
   a block with more `next`s (whose rest went unread) from one with 32. */
static int map_next_may_be_nil_w(Compiler *c, int call, VoWalk *flat, int depth) {
  const NodeTable *nt = c->nt;
  int blk = nt_ref(nt, call, "block");
  int body = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode ? nt_ref(nt, blk, "body") : -1;
  if (body < 0) return 0;
  enum { NX_READ = 32 };
  int nx[NX_READ + 1];
  int nn = an_block_nexts(nt, body, nx, NX_READ + 1);
  if (nn > NX_READ) return 1;
  for (int k = 0; k < nn; k++) {
    int an; const int *av = nt_call_args(nt, nx[k], &an);
    if (an == 0 || (an == 1 && nullable_int_value(c, av[0]))) return 1;
    if (flat && an == 1 && ty_is_array(infer_type(c, av[0])) && vo_walk_node(flat, av[0], depth + 1)) return 1;
  }
  return 0;
}

static int map_next_may_be_nil(Compiler *c, int call) {
  return map_next_may_be_nil_w(c, call, NULL, 0);
}

/* Can an ELEMENT of this array-valued expression be nil? A slot
   answers from its own marking; an expression that builds or forwards an array
   answers from what it was built out of, which is what lets a chain with no
   local in it (`[r].map { |x| x.p_ }[0]`) be seen at all (#3505). */
static int nullable_int_elem_expr_at(Compiler *c, int v, int start_depth);
static int nullable_int_elem_expr(Compiler *c, int v);

static int cvar_slot(Compiler *c, int id, ClassInfo **cio);
static int struct_member_slot(Compiler *c, int cid, const char *name, ClassInfo **out);
/* What an object call (`k.arr`) hands out: *mi is the method the receiver's
   class chain resolves, whose tail decides, or else the answer is the ivar an
   attr_reader reads, found by its alias-resolved name in the class that
   declares it. A method whose tail reads an ivar names that one too, so a
   mutation through `k.grab` marks the slot `k.grab` returns. -1 when no ivar
   is named. */
static int object_call_ivar(Compiler *c, int call, ClassInfo **out, int *mi) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, call, "name");
  int rc = nt_ref(nt, call, "receiver");
  *mi = -1;
  int cid = -1, defc = -1;
  if (!nm) return -1;
  if (rc >= 0 && ty_is_object(infer_type(c, rc))) cid = ty_object_class(infer_type(c, rc));
  else if (rc < 0) {
    /* a receiverless reader in an instance method: self's class (`bottom[x] = v`
       inside the Struct's own method marks the member) */
    Scope *cs = comp_scope_of(c, call);
    if (cs && cs->class_id >= 0 && !cs->is_cmethod) cid = cs->class_id;
  }
  if (cid < 0) return -1;
  MethodLookup ml = { .def_class = -1 };
  *mi = call_target(c, call, cid, nm, 0, &ml);
  if (*mi > 0) {
    int tail = scope_body_last(c, *mi);
    return tail >= 0 && nt_kind(nt, tail) == NK_InstanceVariableReadNode ?
           nullable_elem_ivar(c, tail, out) : -1;
  }
  defc = ml.def_class;
  if (ml.kind != ML_ATTR || defc < 0) {
    if (sp_streq(nm, "instance_variable_get") || is_ivar_remove_name(nm)) {
      int an; const int *av = nt_call_args(nt, call, &an);
      if (an == 1) return nullable_elem_ivar_in(c, cid, an_literal_name(nt, av[0]), out);
    }
    /* a Struct / Data member's reader */
    ClassInfo *sci = NULL;
    int siv = struct_member_slot(c, cid, nm, &sci);
    if (siv >= 0 && sci) { *out = sci; return siv; }
    return -1;
  }
  const char *ivb = NULL;
  ivb = ivar_name_of(comp_resolve_alias(c, cid, nm));
  return nullable_elem_ivar_in(c, defc, ivb, out);
}

/* An array mutator that answers its receiver, so `a.push(v)` is `a`. */
static int self_mutator_call(const char *nm) {
  static const char *const N[] = { "<<", "push", "append", "unshift", "prepend", "insert",
                                   "fill", "concat", "replace", NULL };
  return str_in(nm, N);
}

/* An index write that can land past the end, where CRuby fills the gap with
   nil and the typed array sets nil bits: `a[a.size + k] = v` for a
   literal k >= 1, or a literal index beyond the shortest array literal the
   local receiver is ever assigned (`a = [1, 2]; a[5] = v`). Only what can be
   shown: an index computed some other way is taken as in range, or every
   `a[i] = v` in a typed-array loop would box through the nil check. The gap
   such a write can still leave is not lost: the runtime sets the array's
   may_nil where it fills one (sp_IntArray_set_slow), and the whole-array
   reads ask that flag, so this mark only types the elements read out. */
static int index_gap_past_len(Compiler *c, int recv, long long k, int depth);
static int index_write_gaps(Compiler *c, int call, int ix) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, call, "receiver");
  if (recv < 0) return 0;
  if (nt_kind(nt, ix) == NK_CallNode && nt_name_is(nt, ix, SYM_PLUS)) {
    int l = nt_ref(nt, ix, "receiver"), ca = nt_ref(nt, ix, "arguments"); int an = 0;
    const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
    const char *ln = l >= 0 && nt_kind(nt, l) == NK_CallNode ? nt_str(nt, l, "name") : NULL;
    int lr = ln ? nt_ref(nt, l, "receiver") : -1;
    if (!ln || !is_len_alias(ln) || lr < 0 ||
        !av || an != 1 || nt_kind(nt, av[0]) != NK_IntegerNode || nt_int(nt, av[0], "value", 0) < 1)
      return 0;
    /* the same local or ivar on both sides */
    if (nt_kind(nt, lr) != nt_kind(nt, recv) ||
        (nt_kind(nt, recv) != NK_LocalVariableReadNode && nt_kind(nt, recv) != NK_InstanceVariableReadNode))
      return 0;
    const char *a = nt_str(nt, lr, "name"), *b = nt_str(nt, recv, "name");
    return a && b && sp_streq(a, b);
  }
  if (nt_kind(nt, ix) != NK_IntegerNode) return 0;
  long long k = nt_int(nt, ix, "value", 0);
  return k >= 1 && index_gap_past_len(c, recv, k, 0);
}
/* Can the array `recv` names be shorter than k+1 elements, by its sources?
   A local's array literals (the shortest one), another name it was
   assigned or bound from, and the array a reader's instance variable holds
   (`Box.new(b).v[2] = v`), followed while they are names of an array;
   any other value is taken as long enough. */
static int index_gap_past_len(Compiler *c, int recv, long long k, int depth) {
  const NodeTable *nt = c->nt;
  if (recv < 0 || depth > 6) return 0;
  recv = nt_paren_single(nt, recv);
  NodeKind rk = nt_kind(nt, recv);
  if (rk == NK_ArrayNode) { int en = 0; nt_arr(nt, recv, "elements", &en); return k > en; }
  if (rk == NK_InstanceVariableReadNode) {
    const char *iv = nt_str(nt, recv, "name");
    int nw = 0; const int *ws = nt_nodes_of_kind(nt, NK_InstanceVariableWriteNode, &nw);
    for (int i = 0; i < nw && iv; i++) {
      const char *wn = nt_str(nt, ws[i], "name");
      if (wn && sp_streq(wn, iv) && index_gap_past_len(c, nt_ref(nt, ws[i], "value"), k, depth + 1)) return 1;
    }
    return 0;
  }
  if (rk == NK_CallNode) {
    int rr = nt_ref(nt, recv, "receiver");
    /* (a method of the program's that answers a positional parameter, the
       argument the call passes: `def id(a) = a; id(b)[2] = v`) */
    { int mi = cplan_user(c, recv).mi;
      int b = mi >= 0 && mi < c->nscopes ? scope_body_last(c, mi) : -1;
      Scope *ms = mi >= 0 && mi < c->nscopes ? &c->scopes[mi] : NULL;
      const char *pn = b >= 0 && nt_kind(nt, b) == NK_LocalVariableReadNode && nt_int(nt, b, "depth", 0) == 0 ?
                       nt_str(nt, b, "name") : NULL;
      int pi = -1;
      for (int q = 0; pn && ms && q < ms->nparams; q++)
        if (ms->pnames[q] && sp_streq(ms->pnames[q], pn)) { pi = q; break; }
      if (pi >= 0 && !(ms->rest_idx >= 0 && pi >= ms->rest_idx) && !(ms->kwrest_idx >= 0 && pi >= ms->kwrest_idx)) {
        int an = 0; const int *av = nt_call_args(nt, recv, &an);
        return pi < an && !nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK | NT_ARG_FORWARDING) &&
               index_gap_past_len(c, av[pi], k, depth + 1);
      } }
    /* (a builtin's Array that a String or a Range spells out, `s.bytes`,
       `(1..n).to_a`: its length is the receiver's, which nothing here
       knows, so a literal index past 0 can miss it) */
    if (rr >= 0 && nt_ref(nt, recv, "arguments") < 0 && cplan_user(c, recv).mi < 0) {
      const char *bn = nt_str(nt, recv, "name");
      static const char *const SPELL[] = { "bytes", "chars", "codepoints", "to_a", "entries", NULL };
      TyKind rt = comp_ntype(c, rr);
      if (bn && str_in(bn, SPELL) && (rt == TY_STRING || ty_is_range(rt))) return 1;
    }
    /* (a reader: `def v = @v`) */
    if (nt_ref(nt, recv, "arguments") >= 0 || rr < 0 || !ty_is_object(comp_ntype(c, rr))) return 0;
    int mi = call_target(c, recv, ty_object_class(comp_ntype(c, rr)), nt_str(nt, recv, "name"), 0, NULL);
    int b = mi >= 0 && mi < c->nscopes ? scope_body_last(c, mi) : -1;
    return b >= 0 && nt_kind(nt, b) == NK_InstanceVariableReadNode && index_gap_past_len(c, b, k, depth + 1);
  }
  if (rk != NK_LocalVariableReadNode) return 0;
  Scope *sc = comp_scope_of(c, recv);
  const char *nm = nt_str(nt, recv, "name");
  if (k < 1 || !sc || !nm) return 0;
  for (int id = comp_lvw_first_valued(c, (int)(sc - c->scopes), nm); id >= 0; id = comp_lvw_next_valued(c, id, (int)(sc - c->scopes), nm)) {
    if (nt_kind(nt, id) != NK_LocalVariableWriteNode) continue;
    int wv = nt_ref(nt, id, "value");
    if (wv < 0) continue;
    NodeKind wk = nt_kind(nt, nt_paren_single(nt, wv));
    if ((wk == NK_ArrayNode || wk == NK_LocalVariableReadNode || wk == NK_InstanceVariableReadNode || wk == NK_CallNode) &&
        index_gap_past_len(c, wv, k, depth + 1)) return 1;
  }
  /* (a parameter: the arguments its calls pass, a keyword's by its name,
     an initialize's those of new) */
  LocalVar *lv = scope_local(sc, nm);
  int pi = -1;
  if (lv && lv->is_param && sc->name && sc->def_node >= 0)
    for (int q = 0; q < sc->nparams; q++)
      if (sc->pnames[q] && sp_streq(sc->pnames[q], nm)) { pi = q; break; }
  int kw = pi >= 0 && callee_param_is_declared_kwarg(c, sc, nm);
  if (pi < 0 || (!kw && ((sc->rest_idx >= 0 && pi >= sc->rest_idx) || (sc->kwrest_idx >= 0 && pi >= sc->kwrest_idx)))) return 0;
  const char *cnames[2] = { sc->name, sp_streq(sc->name, "initialize") ? "new" : NULL };
  for (int ci = 0; ci < 2 && cnames[ci]; ci++)
    for (int id = an_calls_named_first(c, cnames[ci]); id >= 0; id = an_calls_named_next(id)) {
      int an = 0; const int *av = nt_call_args(nt, id, &an);
      if (kw) {
        int kwh = nt_argv_kwh(nt, av, an), a = kwh >= 0 ? ie_kwhash_value(c, kwh, nm) : -1;
        if (index_gap_past_len(c, a, k, depth + 1)) return 1;
        continue;
      }
      if (pi < an && !nt_is_nonpos_arg_kind(nt_kind(nt, av[pi])) && index_gap_past_len(c, av[pi], k, depth + 1)) return 1;
    }
  return 0;
}

/* `n` reads the size of the array `recv` writes into: `a.size` / `a.length`
   on the same local or ivar. */
static int reads_own_size(Compiler *c, int recv, int n) {
  const NodeTable *nt = c->nt;
  const char *ln = n >= 0 && nt_kind(nt, n) == NK_CallNode ? nt_str(nt, n, "name") : NULL;
  int lr = ln ? nt_ref(nt, n, "receiver") : -1;
  if (!ln || !is_len_alias(ln) || lr < 0 || nt_ref(nt, n, "arguments") >= 0 ||
      nt_kind(nt, lr) != nt_kind(nt, recv) ||
      (nt_kind(nt, recv) != NK_LocalVariableReadNode && nt_kind(nt, recv) != NK_InstanceVariableReadNode))
    return 0;
  const char *a = nt_str(nt, lr, "name"), *b = nt_str(nt, recv, "name");
  return a && b && sp_streq(a, b);
}

/* A write start that provably opens no gap: none at all, a literal at or
   below 0 (a negative start counts from the end and raises past the front),
   or the receiver's own size (`a[a.size, 0] = v` appends) or less
   (`a.size - k`). Anything else may land past the end, where the runtime
   pads with nil, so the array has to be marked (#6208). */
static int index_write_in_range(Compiler *c, int call, int ix) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, call, "receiver");
  if (ix < 0) return 1;
  ix = nt_paren_single(nt, ix);
  if (nt_kind(nt, ix) == NK_IntegerNode) return nt_int(nt, ix, "value", 1) <= 0;
  if (recv < 0 || nt_kind(nt, ix) != NK_CallNode) return 0;
  if (reads_own_size(c, recv, ix)) return 1;
  const char *op = nt_str(nt, ix, "name");
  int ca = nt_ref(nt, ix, "arguments"); int an = 0;
  const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
  return op && sp_streq(op, "-") && av && an == 1 && nt_kind(nt, av[0]) == NK_IntegerNode &&
         nt_int(nt, av[0], "value", -1) >= 0 && reads_own_size(c, recv, nt_ref(nt, ix, "receiver"));
}

/* The start a range argument writes from: its first, or -1 (0) for a
   beginless one. A range held in a variable has no start to read, so it
   answers the range node itself, which no proof accepts. */
static int range_write_start(Compiler *c, int r) {
  const NodeTable *nt = c->nt;
  int u = nt_paren_single(nt, r);
  return u >= 0 && nt_kind(nt, u) == NK_RangeNode ? nt_ref(nt, u, "left") : r;
}

/* How many leading parameters of call `call`'s block are bound to elements
   of the array it iterates, which goes in *recv (past the enumerators a
   blockless call hands on): 0 for none. A lone parameter is one whatever
   the iterator, a numbered one and `it` too; `reduce`/`inject` and a
   comparing block (`sort { |a, b| }`, `min`, `max`, `minmax`) take an
   element in both. An iterator whose block takes the element first binds
   only that one -- the second is `each_with_index`'s index,
   `each_with_object`'s memo -- through an enumerator chain as well
   (`map.with_index`, `each.with_object`). Anything else with two
   (`|k, v|`) has a non-element slot. */
int elem_block_params(Compiler *c, int call, int *recv_out) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, call, "receiver"), blk = nt_ref(nt, call, "block");
  const char *rnm2 = nt_str(nt, call, "name");
  *recv_out = -1;
  if (recv < 0 || blk < 0 || !rnm2) return 0;
  /* a block handed the index (or the missing one) binds no element:
     `fetch(i) { |i| }`, `fetch_values`, `each_index`, `fill { |i| }` */
  if (sp_streq(rnm2, "fetch") || sp_streq(rnm2, "fetch_values") || sp_streq(rnm2, "each_index") ||
      sp_streq(rnm2, "fill")) return 0;
  int both = is_reduce_alias(rnm2) || is_sort_family(rnm2) || is_extrema_family(rnm2) ||
             sp_streq(rnm2, "slice_when") || sp_streq(rnm2, "chunk_while");
  int first = strbuf_elem_first_iterator(rnm2) || is_enumerator_with(rnm2);
  /* the enumerator a blockless call hands on yields the same elements */
  for (int guard = 0; first && guard < 4 && nt_kind(nt, recv) == NK_CallNode &&
                      nt_ref(nt, recv, "block") < 0; guard++) {
    const char *cn = nt_str(nt, recv, "name");
    int ca = nt_ref(nt, recv, "arguments");
    if (!cn || !(strbuf_elem_first_iterator(cn) || is_enumerator_with(cn) || is_lazy_name(cn))) break;
    if (ca >= 0 && !is_enumerator_with(cn) && !is_with_object_alias(cn)) break;
    recv = nt_ref(nt, recv, "receiver");
    if (recv < 0) break;
  }
  if (recv < 0) return 0;
  int rn = 0;
  while (rn < 9 && block_param_name(c, blk, rn)) rn++;
  if (rn < 1 || (rn > 2 && both)) return 0;
  if (rn > 1 && !both && !first) return 0;
  *recv_out = recv;
  return rn == 1 || !both ? 1 : 2;
}

static int splat_elem_nilable(Compiler *c, VoWalk *w, int v, int depth) {
  if (nt_kind(c->nt, v) != NK_SplatNode) return 0;
  int e = nt_ref(c->nt, v, "expression");
  if (e < 0 || !ty_is_array(infer_type(c, e))) return 0;
  return w ? vo_walk_node(w, e, depth + 1) : nullable_int_elem_expr_at(c, e, depth + 1);
}

/* What array mutation `call` (`<<`, push, append, unshift, prepend,
   insert, `[]=`, fill, concat, replace) stores: -1 when it is none of them, 1 when
   it can leave a nil gap, else 0. Both writes store the operands in
   [*from, *to) -- each an Array whose elements land when *elems (concat, replace, a
   slice's `[]=` given an Array), each one value otherwise. A splice, a
   range write, insert and fill pad a gap before a start past the end with
   nil, so they count unless the start is provably in range: a computed
   start (`a[i, 0] = v`) is taken as able to miss. These forms are rare in
   a hot loop, unlike a one-index `a[i] = v`, which counts only where a gap
   can be shown (index_write_gaps) unless `strict` asks for the same proof
   of it (index_write_in_range): an Integer or Float Array's runtime may_nil
   flag catches the gap the mark misses, a pointer Array has none. */
int array_mutation_stores(Compiler *c, int call, int strict, int *from, int *to, int *elems) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, call, "name");
  int ca = nt_ref(nt, call, "arguments"); int an = 0;
  const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
  int gap = 0;
  *from = 0; *to = an; *elems = 0;
  if (!nm || !av || (!self_mutator_call(nm) && !is_index_assign(nm))) return -1;
  if (sp_streq(nm, "insert")) {
    gap = !index_write_in_range(c, call, av[0]);
    *from = 1;
  }
  else if (is_index_assign(nm)) {
    /* where the write starts: the index, a slice's start (`a[s, n] = v`) or
       a range's first (`a[s..e] = v`). Past the end, CRuby nil-fills up to it
       whatever the value is, and so does the typed splice. */
    int rng = an == 2 && an_range_index(c, av[0]);
    if (an == 3 || rng) {
      gap = !index_write_in_range(c, call, rng ? range_write_start(c, av[0]) : av[0]);
    }
    else if (an == 2) gap = strict ? !index_write_in_range(c, call, av[0]) : index_write_gaps(c, call, av[0]);
    TyKind vt = infer_type(c, av[an - 1]);
    *elems = ty_is_array(vt) || ty_is_obj_array(vt);
    *from = an - 1;
  }
  else if (sp_streq(nm, "fill")) {
    /* fill(v, start, n) / fill(v, s..e), or fill(start, n) / fill(s..e) with
       a block: a start past the end leaves a nil gap before the filled run.
       With no length (`fill(v, start)`) nothing is written past the end.
       The block's values are the caller's to read. */
    int blk = nt_ref(nt, call, "block") >= 0;
    int fa = 1 - blk, fx = an > fa ? av[fa] : -1;
    int frng = an_range_index(c, fx);
    gap = (frng || an > fa + 1) && !index_write_in_range(c, call, frng ? range_write_start(c, fx) : fx);
    *to = blk ? 0 : 1;
  }
  else if (is_concat_name(nm) || sp_streq(nm, "replace")) *elems = 1;
  return gap;
}

static int block_store_nilable(Compiler *c, int call) {
  const char *nm = nt_str(c->nt, call, "name");
  if (!is_map_bang_alias(nm) && !(nm && sp_streq(nm, "fill"))) return 0;
  int tail = call_block_tail(c, call);
  return tail >= 0 && (infer_type(c, tail) == TY_POLY || nullable_int_value(c, tail) ||
                       map_next_may_be_nil(c, call));
}

/* What the splice sources of a marking round ask, gathered once per round
   since walking the writes for each splice grew with the square of the
   program. head holds the `@x = v` writes of each ivar, in node order, at
   off[ci] + iv. ans holds splice_src_may_be_nil's answer (0 not asked, 1 no,
   2 yes) for a source that is an ivar (the same slots), a local (at loff[s]
   after them) or a call of one method (at meth after those): the walk of
   such a source from the root depends on nothing but which one it is. */
static struct {
  const NodeTable *nt; int count; unsigned version;
  int *off, *head, *next, *node, *loff, meth, nscopes, nans;
  signed char *ans;
} ivsw;
static void ivsw_reset(void) {
  free(ivsw.off); free(ivsw.head); free(ivsw.next); free(ivsw.node); free(ivsw.loff); free(ivsw.ans);
  memset(&ivsw, 0, sizeof ivsw);
}
/* (a local found maybe-unset during the round changes what a walk answers) */
static void ivsw_forget(void) { if (ivsw.ans) memset(ivsw.ans, 0, (size_t)ivsw.nans); }
static void ivsw_build(Compiler *c) {
  const NodeTable *nt = c->nt;
  ivsw_reset();
  ivsw.nt = nt; ivsw.count = nt->count; ivsw.version = nt->version;
  ivsw.off = sp_xmalloc(sizeof(int) * (size_t)(c->nclasses + 1));
  int slots = 0, n = 0, cap = 0, *slot = NULL;
  for (int i = 0; i < c->nclasses; i++) { ivsw.off[i] = slots; slots += c->classes[i].nivars; }
  NT_FOREACH_KIND(nt, NK_InstanceVariableWriteNode, id) {
    ClassInfo *ci = NULL;
    int iv = nullable_elem_ivar(c, id, &ci);
    if (iv < 0) continue;
    if (n == cap) {
      cap = cap ? cap * 2 : 64;
      slot = sp_xrealloc(slot, sizeof(int) * (size_t)cap);
      ivsw.node = sp_xrealloc(ivsw.node, sizeof(int) * (size_t)cap);
    }
    slot[n] = ivsw.off[ci - c->classes] + iv; ivsw.node[n++] = id;
  }
  ivsw.head = sp_xmalloc(sizeof(int) * (size_t)(slots + 1));
  ivsw.next = sp_xmalloc(sizeof(int) * (size_t)(n + 1));
  for (int i = 0; i < slots; i++) ivsw.head[i] = -1;
  while (n-- > 0) { ivsw.next[n] = ivsw.head[slot[n]]; ivsw.head[slot[n]] = n; }
  free(slot);
  ivsw.nscopes = c->nscopes;
  ivsw.loff = sp_xmalloc(sizeof(int) * (size_t)(c->nscopes + 1));
  for (int i = 0; i < c->nscopes; i++) { ivsw.loff[i] = slots; slots += c->scopes[i].nlocals; }
  ivsw.loff[c->nscopes] = ivsw.meth = slots;
  ivsw.nans = slots + c->nscopes;
  ivsw.ans = sp_xmalloc((size_t)ivsw.nans + 1);
  ivsw_forget();
}
static void ivsw_sync(Compiler *c) {
  if (ivsw.nt != c->nt || ivsw.count != c->nt->count || ivsw.version != c->nt->version) ivsw_build(c);
}

/* Can the array `v` a slice's `[]=` takes be nil itself, by what the code
   shows: a nil it writes, a slice that starts past the end (`b[i..]`), a
   local or an ivar given either, a method that answers either? The splice
   stores that nil as one element. */
static int splice_src_is_slice(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, v, "name");
  int rc = nt_ref(nt, v, "receiver");
  return nm && rc >= 0 && ty_is_array(infer_type(c, rc)) && (is_slice_alias(nm) || sp_streq(nm, "slice!")) &&
         slice_read_call(c, v);
}
static VoAction splice_nil_on_node(VoWalk *w, int v, int depth, void *ud) {
  Compiler *c = ud;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, v);
  if (k == NK_NilNode) return VO_STOP_1;
  if (k == NK_LocalVariableReadNode) {
    Scope *s = comp_scope_of(c, v);
    const char *n = nt_str(nt, v, "name");
    LocalVar *lv = n && s ? scope_local(s, n) : NULL;
    return lv && (lv->nil_passed || lv->maybe_unset) ? VO_STOP_1 : VO_CONT;
  }
  if (k == NK_InstanceVariableReadNode) {
    ClassInfo *ci = NULL;
    int iv = nullable_elem_ivar(c, v, &ci);
    if (iv < 0) return VO_STOP_0;
    ivsw_sync(c);
    for (int r = ivsw.head[ivsw.off[ci - c->classes] + iv]; r >= 0; r = ivsw.next[r])
      if (vo_walk_node(w, nt_ref(nt, ivsw.node[r], "value"), depth + 1)) return VO_STOP_1;
    return VO_STOP_0;
  }
  if (k == NK_CallNode) {
    if (comp_safe_nav(c, v)) return VO_STOP_1;
    if (splice_src_is_slice(c, v)) {
      int n = 0;
      const int *args = nt_call_args(nt, v, &n);
      if (n == 2 && (nt_kind(nt, args[1]) != NK_IntegerNode || nt_int(nt, args[1], "value", -1) < 0)) return VO_STOP_1;
      int a0 = n == 1 ? range_write_start(c, args[0]) : args[0];
      return a0 >= 0 && nt_kind(nt, a0) == NK_IntegerNode && nt_int(nt, a0, "value", -1) == 0 ? VO_STOP_0 : VO_STOP_1;
    }
  }
  return VO_CONT;
}
/* Where ivsw.ans keeps the answer for source v, or NULL for one it does not keep. */
static signed char *splice_src_answer(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, v);
  int at = -1;
  if (k == NK_InstanceVariableReadNode) {
    ClassInfo *ci = NULL;
    int iv = nullable_elem_ivar(c, v, &ci);
    if (iv < 0) return NULL;
    ivsw_sync(c);
    at = ivsw.off[ci - c->classes] + iv;
  }
  else if (k == NK_LocalVariableReadNode) {
    Scope *s = comp_scope_of(c, v);
    const char *n = nt_str(nt, v, "name");
    LocalVar *lv = n && s ? scope_local(s, n) : NULL;
    if (!lv) return NULL;
    ivsw_sync(c);
    int si = (int)(s - c->scopes), li = (int)(lv - s->locals);
    if (si >= ivsw.nscopes || li >= ivsw.loff[si + 1] - ivsw.loff[si]) return NULL;
    at = ivsw.loff[si] + li;
  }
  else if (k == NK_CallNode && !comp_safe_nav(c, v) && !splice_src_is_slice(c, v)) {
    int mi[CPT_MAX];
    if (cplan_targets(c, v, mi, CPT_MAX) != 1) return NULL;
    ivsw_sync(c);
    if (mi[0] < 0 || mi[0] >= ivsw.nscopes) return NULL;
    at = ivsw.meth + mi[0];
  }
  return at >= 0 && at < ivsw.nans ? &ivsw.ans[at] : NULL;
}
static int splice_src_may_be_nil(Compiler *c, int v) {
  /* on the last marking round the nil fact is what codegen wraps by, also for a source with no write to follow
     (a parameter, a global, a reader) */
  if (c->nil_fact && ty_is_array(infer_type(c, v)) && repr_of(c, v).may_nil) return 1;
  signed char *ans = splice_src_answer(c, v);
  if (ans && *ans) return *ans - 1;
  VoConfig cfg = {
    .flags = VO_FOLLOW_VP | VO_FOLLOW_WRITES | VO_FOLLOW_LOCALS | VO_FOLLOW_CALLS | VO_CALLS_NIL_OK,
    .max_depth = 8,
    .is_pred = 1,
    .absorb = 1,
    .capped_val = 0,
    .cycle_val = 0,
    .on_node = splice_nil_on_node,
    .on_vp_special = vo_special_nil,
  };
  int r = vo_walk_run(c, &cfg, v, c);
  if (ans) *ans = (signed char)(r + 1);
  return r;
}

/* An array mutation that can leave a nil in its receiver: `<<`,
   push, append, unshift, prepend, insert (past its index), `[]=` and a
   fill with a nil-able value, a map! or fill block returning nil, or
   concat and a slice's `[]=` given an array whose elements can be nil. */
static int nullable_elem_mutation_w(Compiler *c, VoWalk *w, int call, int depth) {
  const NodeTable *nt = c->nt;
  int from, to, elems;
  /* strict: a one-index write the in-range proof does not cover can leave
     a nil gap, which a plain slot reading it would see as a silent 0 (nil
     out of band) */
  int g = array_mutation_stores(c, call, 1, &from, &to, &elems);
  if (block_store_nilable(c, call)) return 1;
  if (g) return g > 0;
  int ca = nt_ref(nt, call, "arguments"); int an = 0;
  const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
  for (int k = from; k < to; k++) {
    int hit = elems ? (w ? vo_walk_node(w, av[k], depth + 1) : nullable_int_elem_expr_at(c, av[k], depth + 1))
                    : nullable_int_value(c, av[k]) || splat_elem_nilable(c, w, av[k], depth);
    if (hit || (elems && is_index_assign(nt_str(nt, call, "name")) && splice_src_may_be_nil(c, av[k]))) return 1;
  }
  return 0;
}
static int nullable_elem_mutation(Compiler *c, int call) {
  return nullable_elem_mutation_w(c, NULL, call, 0);
}
/* ...one that is shown to leave a nil: a nil-able value stored, or a write
   index_write_gaps shows lands past the end (array_mutation_stores, not
   strict), where a write the in-range proof only fails to cover is not */
static int nullable_elem_gap_shown(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  int from, to, elems;
  int g = array_mutation_stores(c, call, 0, &from, &to, &elems);
  if (block_store_nilable(c, call)) return 1;
  if (g) return g > 0;
  int ca = nt_ref(nt, call, "arguments"); int an = 0;
  const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
  for (int k = from; k < to; k++)
    if (elems ? nullable_int_elem_expr_at(c, av[k], 1) ||
                (is_index_assign(nt_str(nt, call, "name")) && splice_src_may_be_nil(c, av[k]))
              : nullable_int_value(c, av[k]) || splat_elem_nilable(c, NULL, av[k], 0)) return 1;
  return 0;
}

/* The array a mutation lands in, past the calls chained before it that
   answer their receiver: the mutators (`(a << 1) << v`, `a.push(1).push(v)`)
   and every builtin whose row says so (bop_answers_recv: `a.each { }`,
   `a.tap { }`, `a.sort!`, `a.map! { }`), whose value is that array under
   another name. */
int mutated_array(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  for (int d = 0; d < 8; d++) {
    /* (the array is the one the receiver's value comes from: `(a; b)`'s is b) */
    int one;
    if (vp_one(nt, recv, VPS_NONE, &one) != VP1_NODE) return -1;
    recv = one;
    if (nt_kind(nt, recv) != NK_CallNode || nt_ref(nt, recv, "receiver") < 0) break;
    const char *rn = nt_str(nt, recv, "name");
    int rr = nt_ref(nt, recv, "receiver");
    int ra = nt_ref(nt, recv, "arguments"), ran = 0;
    if (ra >= 0) nt_arr(nt, ra, "arguments", &ran);
    if (!self_mutator_call(rn) && !bop_answers_recv(infer_type(c, rr), rn, ran, nt_ref(nt, recv, "block") >= 0))
      break;
    recv = rr;
  }
  return recv;
}

/* The node whose array the k-th parameter of call's block is, by its
   iterator row: the receiver (YS_RECV: `a.tap { |x| }`, `then`) or the one
   argument (YS_MEMO given one: `each_with_object(b) { |e, m| }`,
   `inject(b)`), so a nil stored through the parameter is in that array;
   -1 for an element, an index, or no row. */
static int block_param_alias(Compiler *c, int call, int k) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, call, "receiver"), blk = nt_ref(nt, call, "block");
  if (recv < 0 || blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return -1;
  int an; const int *av = nt_call_args(nt, call, &an);
  const IterRow *r = iter_row_of(infer_type(c, recv), nt_str(nt, call, "name"), an);
  if (!r || k >= r->nyield) return -1;
  if (r->yield[k] == YS_RECV) return recv;
  if (r->yield[k] == YS_MEMO && an == 1) return av[0];
  return -1;
}

/* The values a `yield` answers: the tails of the blocks its method is
   called with (a `next v` too), every one of them -- a full buffer may have
   left some out, so it grows until they fit. A malloc'd array (the caller
   frees it), its length into *np. */
static int *yield_value_tails(Compiler *c, int y, int *np) {
  Scope *ys = comp_scope_of(c, y);
  int ymi = ys ? (int)(ys - c->scopes) : -1;
  int *out = NULL, n = 0;
  if (ymi >= 0) {
    int sv_ybn = yield_block_tails_next; yield_block_tails_next = 1;
    for (int max = 64;; max *= 2) {
      out = sp_xrealloc(out, (size_t)max * sizeof *out);
      n = yield_block_tails(c, ymi, out, max);
      if (n < max) break;
    }
    yield_block_tails_next = sv_ybn;
  }
  *np = n;
  return out;
}

/* The nil mark is the array's, not a name's: an int/float array expression
   `v` denotes the array of a local, an ivar, or the ivar an object call hands
   out (`k.arr`), and a user method's answer or a `yield`'s value is the array
   its tail reads (`b = same(a)` reaches what `same` returns: its parameter,
   and through it a). fn sees each such slot's NIE_ bits (`bits`, with `node`
   the slot's read) and each expression on the way (`bits` NULL, `node` the
   expression); `tail` is set past a method's or block's tail. The OR of what
   fn answers. */
typedef int (*ElemSlotFn)(Compiler *c, int *bits, int node, int tail, void *ud);
/* What fn is handed for a value the walk cannot follow to its end (a chain
   past the value-position budget or the depth limit). Asked, it answers
   yes; marked, it sets nie_gave_up, after which every Integer or Float
   array of the program counts as one a nil can reach: the proof gives up
   rather than read an element it lost track of untested. */
#define ELEM_SLOT_UNKNOWN (-2)
static int nie_gave_up;
static int elem_slots_d(Compiler *c, int v, int tail, int depth, ElemSlotFn fn, void *ud);
/* Each value an expression of several arms can be (an if's arms, a
   begin's body and rescue) is a name of the array; for a method's answer
   (call >= 0), `self` is the call's receiver. */
typedef struct { Compiler *c; int call, tail, depth; ElemSlotFn fn; void *ud; int r; } SlotArms;
static int slot_arm(const VpLeaf *leaf, void *ud) {
  SlotArms *a = (SlotArms *)ud;
  if (leaf->kind == VPK_GAVE_UP) a->r |= a->fn(a->c, NULL, ELEM_SLOT_UNKNOWN, a->tail, a->ud);
  if (leaf->kind != VPK_EXPR) return 0;
  int v = leaf->node;
  if (a->call >= 0 && nt_kind(a->c->nt, v) == NK_SelfNode) v = nt_ref(a->c->nt, a->call, "receiver");
  /* (a Ruby-written builtin's __enum_each_answer is its receiver, __self, the copy's first argument, or an
     Enumerator's walk's result) */
  else if (a->call >= 0 && nt_kind(a->c->nt, v) == NK_CallNode && nt_ref(a->c->nt, v, "receiver") < 0 &&
           nt_str(a->c->nt, v, "name") && sp_streq(nt_str(a->c->nt, v, "name"), "__enum_each_answer")) {
    int ac = 0; const int *av = nt_call_args(a->c->nt, a->call, &ac);
    v = ac > 0 ? av[0] : nt_ref(a->c->nt, a->call, "receiver");
  }
  if (v >= 0) a->r |= elem_slots_d(a->c, v, a->tail, a->depth + 1, a->fn, a->ud);
  return 0;
}
static int elem_slots_arms(Compiler *c, int v, int call, int tail, int depth, ElemSlotFn fn, void *ud) {
  SlotArms a = { c, call, tail, depth, fn, ud, 0 };
  if (v >= 0) for_each_value_position(c->nt, v, VPS_ALL, slot_arm, &a);
  return a.r;
}
/* The `next` or `break` nodes (kind k) that leave the block whose body is
   `id`: not those of a block, lambda, def or loop inside it. A `return`
   leaves its method from inside a block or a loop too. Into a grown
   *out; how many, or -1 when the body is too deep to walk. */
int block_jumps_d(const NodeTable *nt, int id, NodeKind k, int **out, int *n, int *cap, int depth) {
  if (id < 0) return 0;
  if (depth > 200) return -1;
  NodeKind nk = nt_kind(nt, id);
  if (nk == k) {
    SP_VEC_ENSURE(*out, *cap, *n + 1, 16);
    (*out)[(*n)++] = id;
    /* An argument can leave the block before the outer jump runs. */
    return block_jumps_d(nt, nt_ref(nt, id, "arguments"), k, out, n, cap, depth + 1);
  }
  /* A for evaluates its collection before entering the loop. A next
     there still leaves the enclosing block. */
  if (nk == NK_ForNode && k == NK_NextNode)
    return block_jumps_d(nt, nt_ref(nt, id, "collection"), k, out, n, cap, depth + 1);
  if (nk == NK_DefNode || nk == NK_ClassNode || nk == NK_ModuleNode || nk == NK_LambdaNode) return 0;
  if (k != NK_ReturnNode &&
      (nk == NK_WhileNode || nk == NK_UntilNode || nk == NK_ForNode || nk == NK_BlockNode)) return 0;
  { int _ch; for (NtChildIter _ci = nt_children(nt, id); nt_child_next(nt, &_ci, &_ch); ) if (block_jumps_d(nt, _ch, k, out, n, cap, depth + 1) < 0) return -1; }
  return 0;
}
/* A `next` or `break` hands on nil: a bare one, or one whose value can be */
static int jump_value_nil(Compiler *c, int j) {
  const NodeTable *nt = c->nt;
  int ja = nt_ref(nt, j, "arguments"), jn = 0;
  const int *jav = ja >= 0 ? nt_arr(nt, ja, "arguments", &jn) : NULL;
  return jn == 0 || (jn == 1 && (nt_kind(nt, jav[0]) == NK_NilNode || nullable_int_value(c, jav[0])));
}
/* Can a `next` or `break` that leaves block blk hand on nil: a bare one, or
   one whose value can be nil (a body too deep to walk: it may) */
static int block_jump_kind_nil(Compiler *c, int blk, NodeKind k) {
  const NodeTable *nt = c->nt;
  int *jv = NULL, n = 0, cap = 0;
  int r = block_jumps_d(nt, nt_ref(nt, blk, "body"), k, &jv, &n, &cap, 0) < 0;
  for (int j = 0; j < n && !r; j++) r = jump_value_nil(c, jv[j]);
  free(jv);
  return r;
}

int block_next_value_nullable(Compiler *c, int blk) {
  return block_jump_kind_nil(c, blk, NK_NextNode);
}

static int block_jumps_nil(Compiler *c, int blk) {
  return block_next_value_nullable(c, blk) || block_jump_kind_nil(c, blk, NK_BreakNode);
}
/* The `return` nodes of def `def`, as block_jumps_d finds them, into a grown
   *out the caller frees; how many, or -1 when the body is too deep to walk.
   A walk asks them at every call of the method, so each def's body is gone
   over once while the tree stands. */
static struct { const NodeTable *nt; int count, cap; unsigned version; unsigned long edits; int **v, *n; } dret;
static void dret_free(void) {
  for (int i = 0; i < dret.cap; i++) free(dret.v[i]);
  free(dret.v); free(dret.n);
  memset(&dret, 0, sizeof dret);
}
int def_returns(const NodeTable *nt, int def, int **out) {
  unsigned long edits = nt->edits - nt->int_edits;
  *out = NULL;
  if (dret.nt != nt || dret.count != nt->count || dret.version != nt->version || dret.edits != edits) {
    dret_free();
    dret.cap = nt->count;
    dret.v = sp_xcalloc((size_t)(dret.cap ? dret.cap : 1), sizeof *dret.v);
    dret.n = sp_xcalloc((size_t)(dret.cap ? dret.cap : 1), sizeof *dret.n);   /* (0: not asked yet, else the count + 2) */
    dret.nt = nt; dret.count = nt->count; dret.version = nt->version; dret.edits = edits;
  }
  if (!dret.n[def]) {
    int n = 0, cap = 0;
    int deep = block_jumps_d(nt, nt_ref(nt, def, "body"), NK_ReturnNode, &dret.v[def], &n, &cap, 0) < 0;
    dret.n[def] = (deep ? -1 : n) + 2;
  }
  int n = dret.n[def] - 2;
  if (n > 0) {
    *out = sp_xmalloc(sizeof **out * (size_t)n);
    memcpy(*out, dret.v[def], sizeof **out * (size_t)n);
  }
  return n;
}
/* Each value a jump of kind k out of block blk hands on is the array's */
static int elem_slots_jumps(Compiler *c, int blk, NodeKind k, int tail, int depth, ElemSlotFn fn, void *ud) {
  const NodeTable *nt = c->nt;
  int *jv = NULL, n = 0, cap = 0, r = 0, deep;
  if (k == NK_ReturnNode && nt_kind(nt, blk) == NK_DefNode) deep = (n = def_returns(nt, blk, &jv)) < 0;
  else deep = block_jumps_d(nt, nt_ref(nt, blk, "body"), k, &jv, &n, &cap, 0) < 0;
  if (deep) r |= fn(c, NULL, ELEM_SLOT_UNKNOWN, 1, ud);
  for (int i = 0; i < n; i++) r |= elem_slots_d(c, jv[i], tail, depth + 1, fn, ud);
  free(jv);
  return r;
}
/* What one outermost walk has already walked, by value and tail. The walk
   reaches the same value along many paths -- each arm of a value of several
   arms, each target of a call, each tail of a yield, a method's tail through
   every call of it -- and walked it again in full from each, within its
   depth budget: on a Rails-sized program the boxed-array marking of one
   round did not end (an hour inside one walk, where the program's analysis
   took two minutes before #9960's review fixes let the walk follow calls,
   jumps and yields). A value walked again, no shallower than before,
   answers what it answered: its marks are made, and the asking walk's
   answer is the same; one still being walked is a cycle, adding nothing.
   The entries are dropped when the outermost walk returns. */
typedef struct { int v, tail, depth, res, done; unsigned gen; } EsSeen;
static EsSeen *es_seen; static int es_seen_cap, es_seen_n, es_nest; static unsigned es_gen = 1;
static EsSeen *es_slot(int v, int tail) {
  if (es_seen_n * 2 >= es_seen_cap) {
    int oc = es_seen_cap; EsSeen *old = es_seen;
    es_seen_cap = oc ? oc * 2 : 1024;
    es_seen = sp_xcalloc((size_t)es_seen_cap, sizeof *es_seen);
    for (int i = 0; i < oc; i++)
      if (old[i].gen == es_gen) *es_slot(old[i].v, old[i].tail) = old[i];
    free(old);
  }
  unsigned h = ((unsigned)v * 2654435761u + (unsigned)tail * 40503u) & (unsigned)(es_seen_cap - 1);
  while (es_seen[h].gen == es_gen && !(es_seen[h].v == v && es_seen[h].tail == tail))
    h = (h + 1) & (unsigned)(es_seen_cap - 1);
  return &es_seen[h];
}
/* What the marking walks (mark_slot_fn) have marked since the last reset: by
   value, tail and the bits asked, the depth the value was reached at. The
   slots a value denotes are the node table's and the types' to decide,
   which no mark changes, and a slot's bits only grow: a value marked with
   the bits once, from no deeper, is marked, and a walk from it again would
   set no bit, so it is not made. The table above keeps that rule within one
   outermost walk; this one keeps it across them. mark_nullable_int_locals
   asks it per round: a round marks the array every boxed argument of every
   call denotes, and the method tails those reach are the same from each
   call of the method -- a Rails application's round walked each in full
   from every call, most of its reconcile phase. Reset as a round starts
   (em_reset), and by itself when a type or a node has changed since. */
typedef struct { int v, tail, bits, depth; unsigned gen; } EmSeen;
static EmSeen *em_seen; static int em_seen_cap, em_seen_n; static unsigned em_gen = 1;
static unsigned long em_ty_edits, em_nt_edits; static const NodeTable *em_nt;
static void em_reset(void) {
  em_seen_n = 0;
  if (++em_gen == 0) { if (em_seen) memset(em_seen, 0, sizeof *em_seen * (size_t)em_seen_cap); em_gen = 1; }
}
static EmSeen *em_slot(int v, int tail, int bits) {
  if (em_seen_n * 2 >= em_seen_cap) {
    int oc = em_seen_cap; EmSeen *old = em_seen;
    em_seen_cap = oc ? oc * 2 : 4096;
    em_seen = sp_xcalloc((size_t)em_seen_cap, sizeof *em_seen);
    for (int i = 0; i < oc; i++)
      if (old[i].gen == em_gen) *em_slot(old[i].v, old[i].tail, old[i].bits) = old[i];
    free(old);
  }
  unsigned h = ((unsigned)v * 2654435761u + (unsigned)tail * 40503u + (unsigned)bits * 97u) & (unsigned)(em_seen_cap - 1);
  while (em_seen[h].gen == em_gen && !(em_seen[h].v == v && em_seen[h].tail == tail && em_seen[h].bits == bits))
    h = (h + 1) & (unsigned)(em_seen_cap - 1);
  return &em_seen[h];
}
static int mark_slot_fn(Compiler *c, int *bits, int node, int tail, void *ud);
static int is_ivar_write_kind(NodeKind k) {
  return k == NK_InstanceVariableWriteNode || k == NK_InstanceVariableOrWriteNode || k == NK_InstanceVariableAndWriteNode;
}
/* A method can return the array at its tail or through an explicit return. */
static int elem_method_slots(Compiler *c, int mi, int call, int tail, int depth, ElemSlotFn fn, void *ud) {
  int r = elem_slots_arms(c, scope_body_last(c, mi), call, tail, depth, fn, ud);
  if (c->scopes[mi].def_node >= 0)
    r |= elem_slots_jumps(c, c->scopes[mi].def_node, NK_ReturnNode, tail, depth, fn, ud);
  return r;
}

static int elem_slots_walk(Compiler *c, int v, int tail, int depth, ElemSlotFn fn, void *ud);
static int elem_slots_d(Compiler *c, int v, int tail, int depth, ElemSlotFn fn, void *ud) {
  if (v < 0) return 0;
  if (depth >= 16) return fn(c, NULL, ELEM_SLOT_UNKNOWN, tail, ud);
  int mbits = fn == mark_slot_fn ? *(const int *)ud : -1;
  if (mbits >= 0) {
    if (em_nt != c->nt || em_nt_edits != c->nt->edits || em_ty_edits != comp_ty_edits) {
      em_reset(); em_nt = c->nt; em_nt_edits = c->nt->edits; em_ty_edits = comp_ty_edits;
    }
    EmSeen *m = em_slot(v, tail, mbits);
    if (m->gen == em_gen && m->depth <= depth) return 0;
  }
  EsSeen *s = es_slot(v, tail);
  if (s->gen == es_gen) {
    if (s->depth <= depth) return s->done ? s->res : 0;
    s->depth = depth; s->done = 0;
  }
  else { s->gen = es_gen; s->v = v; s->tail = tail; s->depth = depth; s->res = 0; s->done = 0; es_seen_n++; }
  es_nest++;
  int r = fn(c, NULL, v, tail, ud);
  int w = (mbits < 0 && r) ? 0 : elem_slots_walk(c, v, tail, depth, fn, ud);
  es_nest--;
  if (es_nest == 0) {
    es_seen_n = 0;
    if (++es_gen == 0) { memset(es_seen, 0, sizeof *es_seen * (size_t)es_seen_cap); es_gen = 1; }
  }
  else { s = es_slot(v, tail); s->res = r | w; s->done = 1; }   /* found again: the table may have grown */
  if (mbits >= 0) {
    EmSeen *m = em_slot(v, tail, mbits);   /* (found again: the table may have grown) */
    if (m->gen != em_gen) { m->gen = em_gen; m->v = v; m->tail = tail; m->bits = mbits; m->depth = depth; em_seen_n++; }
    else if (depth < m->depth) m->depth = depth;
  }
  return r | w;
}
static int elem_slots_walk(Compiler *c, int v, int tail, int depth, ElemSlotFn fn, void *ud) {
  const NodeTable *nt = c->nt;
  int r = 0;
  if (nt_kind(nt, v) == NK_ClassVariableReadNode) {
    ClassInfo *ci = NULL;
    int cv = cvar_slot(c, v, &ci);
    if (cv < 0 || !ty_is_num_array(ci->cvar_types[cv])) return 0;
    int bits = ci->cvar_nullable_int_elem[cv];
    r = fn(c, &bits, v, tail, ud);
    ci->cvar_nullable_int_elem[cv] = (unsigned char)bits;
    return r;
  }
  /* an ivar write answers the Array its slot then holds: `@l ||= [1]` */
  if (is_ivar_write_kind(nt_kind(nt, v))) {
    ClassInfo *wc = NULL;
    int wiv = nullable_elem_ivar(c, v, &wc);
    if (wiv >= 0 && ty_is_num_array(wc->ivar_types[wiv])) {
      int bits = wc->ivar_nullable_int_elem[wiv];
      r |= fn(c, &bits, v, tail, ud);
      wc->ivar_nullable_int_elem[wiv] = (unsigned char)bits;
    }
    return r | elem_slots_d(c, nt_ref(nt, v, "value"), tail, depth + 1, fn, ud);
  }
  /* `next v` / `break v` / `return v` hand on v */
  if (nt_kind(nt, v) == NK_NextNode || nt_kind(nt, v) == NK_BreakNode || nt_kind(nt, v) == NK_ReturnNode) {
    int jn; const int *jav = nt_call_args(nt, v, &jn);
    return jn == 1 && nt_kind(nt, jav[0]) != NK_SplatNode ? r | elem_slots_d(c, jav[0], tail, depth + 1, fn, ud) : r;
  }
  /* A fresh thread or fiber can return the array held by its block. */
  if (nt_kind(nt, v) == NK_CallNode) {
    int task = nt_ref(nt, v, "receiver");
    const char *nm = nt_str(nt, v, "name");
    if (task >= 0 && nt_kind(nt, task) == NK_CallNode && is_new_name(nt_str(nt, task, "name")) &&
        nm && ((sp_streq(nm, "value") && infer_type(c, task) == TY_THREAD) ||
               (sp_streq(nm, "resume") && infer_type(c, task) == TY_FIBER))) {
      int blk = nt_ref(nt, task, "block");
      if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) {
        r |= elem_slots_arms(c, nt_ref(nt, blk, "body"), -1, tail, depth, fn, ud);
        r |= elem_slots_jumps(c, blk, NK_NextNode, tail, depth, fn, ud);
      }
    }
  }
  /* a call with a block also answers what a `break` in the block hands on
     (`b = xs.each { break a }`) */
  { int one, cv = vp_one(nt, v, VPS_NONE, &one) == VP1_NODE ? one : -1;
    int cb = cv >= 0 && nt_kind(nt, cv) == NK_CallNode ? nt_ref(nt, cv, "block") : -1;
    if (cb >= 0 && nt_kind(nt, cb) == NK_BlockNode) r |= elem_slots_jumps(c, cb, NK_BreakNode, 1, depth, fn, ud); }
  /* A begin with ensure can have a single value inside the body. */
  int one;
  if (vp_one(nt, v, VPS_ALL, &one) == VP1_MANY)
    return r | elem_slots_arms(c, v, -1, tail, depth, fn, ud);
  if (one < 0) return r;
  int recv = mutated_array(c, one);
  if (recv < 0) return r;
  /* Both a.itself and Array(a) can hand back the original numeric array. */
  if (nt_kind(nt, recv) == NK_CallNode) {
    const char *nm = nt_str(nt, recv, "name");
    int rc = nt_ref(nt, recv, "receiver");
    if ((is_itself_name(nm) && rc >= 0) || (nm && sp_streq(nm, "Array") && rc < 0)) {
      int an, tg[CPT_MAX]; const int *av = nt_call_args(nt, recv, &an);
      int src = rc >= 0 ? (an == 0 ? rc : -1) : (an == 1 ? av[0] : -1);
      if (src >= 0 && ty_is_num_array(infer_type(c, src)) && cplan_targets(c, recv, tg, CPT_MAX) == 0)
        return r | elem_slots_d(c, src, tail, depth + 1, fn, ud);
    }
  }
  if (nt_kind(nt, recv) == NK_YieldNode) {
    YieldAsk ask;
    if (!yield_ask_enter(&ask, c->nscope[recv], YA_ELEMS)) return r;
    int n, *tails = yield_value_tails(c, recv, &n);
    for (int k = 0; k < n; k++) r |= elem_slots_d(c, tails[k], 1, depth + 1, fn, ud);
    yield_ask_leave(&ask);
    free(tails);
    return r;
  }
  if (nt_kind(nt, recv) == NK_LocalVariableReadNode || nt_kind(nt, recv) == NK_LocalVariableWriteNode) {
    const char *nm = nt_str(nt, recv, "name");
    Scope *sc = nm ? comp_scope_of(c, recv) : NULL;
    LocalVar *lv = sc ? scope_local(sc, nm) : NULL;
    if (lv && ty_is_num_array(lv->type))
      r |= fn(c, &lv->nullable_int_elem, recv, tail, ud);
    if (nt_kind(nt, recv) == NK_LocalVariableWriteNode)
      r |= elem_slots_d(c, nt_ref(nt, recv, "value"), tail, depth + 1, fn, ud);
    return r;
  }
  if (nt_kind(nt, recv) == NK_GlobalVariableReadNode) {
    LocalVar *g = elem_global(c, recv);
    return g && ty_is_num_array(g->type) ? fn(c, &g->nullable_int_elem, recv, tail, ud) : 0;
  }
  /* a builtin iterator that answers its block's value (`a.then { |x| x }`)
     or its memo (`each_with_object(b) { }`, `inject(b) { }`): the array is
     the block's tail's, or the argument's */
  int vblk = nt_kind(nt, recv) == NK_CallNode ? nt_ref(nt, recv, "block") : -1;
  if (vblk >= 0 && nt_kind(nt, vblk) == NK_BlockNode && nt_ref(nt, recv, "receiver") >= 0) {
    int van; const int *vav = nt_call_args(nt, recv, &van);
    const IterRow *ir = iter_row_of(infer_type(c, nt_ref(nt, recv, "receiver")), nt_str(nt, recv, "name"), van);
    if (ir && (ir->answer == IA_BLOCKVAL || ir->answer == IA_MEMO)) {
      if (ir->answer == IA_MEMO && van == 1) r |= elem_slots_d(c, vav[0], 1, depth + 1, fn, ud);
      /* the block's value: its tail's arms, and each `next v` */
      r |= elem_slots_arms(c, nt_ref(nt, vblk, "body"), -1, 1, depth, fn, ud);
      r |= elem_slots_jumps(c, vblk, NK_NextNode, 1, depth, fn, ud);
      return r;
    }
  }
  if (nt_kind(nt, recv) == NK_SuperNode || nt_kind(nt, recv) == NK_ForwardingSuperNode) {
    Scope *sc = comp_scope_of(c, recv);
    int mi = sc && sc->class_id >= 0 && sc->name ? cplan_super_target(c, recv, sc, NULL) : -1;
    return mi < 0 ? r : r | elem_method_slots(c, mi, -1, tail, depth, fn, ud);
  }
  ClassInfo *ci = NULL; int mi = -1, iv = -1;
  if (nt_kind(nt, recv) == NK_InstanceVariableReadNode) iv = nullable_elem_ivar(c, recv, &ci);
  else if (nt_kind(nt, recv) == NK_CallNode) iv = object_call_ivar(c, recv, &ci, &mi);
  if (iv < 0 && nt_kind(nt, recv) == NK_CallNode) {
    int tg[CPT_MAX], ntg = cplan_targets(c, recv, tg, CPT_MAX);
    /* A setter assignment and instance_variable_set return the assigned value. */
    int setter = call_is_setter_assign(nt, recv);
    if (setter || (!ntg && is_ivar_set_name(nt_str(nt, recv, "name")))) {
      int an; const int *av = nt_call_args(nt, recv, &an);
      if (an == (setter ? 1 : 2) && nt_kind(nt, av[an - 1]) != NK_SplatNode)
        return r | elem_slots_d(c, av[an - 1], tail, depth + 1, fn, ud);
    }
    for (int k = 0; k < ntg; k++) {
      /* (the call is a name of what its method answers, as a reader is) */
      r |= elem_method_slots(c, tg[k], recv, tail, depth, fn, ud);
    }
    return r;
  }
  /* (an ivar's bits are a byte: fn sees them as an int, written back) */
  if (iv >= 0 && (ty_is_num_array(ci->ivar_types[iv]))) {
    int bits = ci->ivar_nullable_int_elem[iv];
    r |= fn(c, &bits, recv, tail, ud);
    ci->ivar_nullable_int_elem[iv] = (unsigned char)bits;
  }
  return r;
}

/* Mark the array `v` denotes, through every slot of it: a store marks its
   own name (NIE_MARKED, which types its reads) and sets NIE_STORED |
   NIE_REACH, which the slots past a tail get without the typing mark. The
   other names of the array -- the local a mutation's receiver was assigned
   from, the argument a parameter was bound to -- are marked through this
   too (mark_nullable_params_of_call, the alias arms of the fixpoint), or the
   proved loop read through the unmarked name took the nil for an Integer.
   1 when a bit was added. */
static int mark_slot_fn(Compiler *c, int *bits, int node, int tail, void *ud) {
  (void)c;
  if (node == ELEM_SLOT_UNKNOWN && !nie_gave_up) { nie_gave_up = 1; return 1; }
  int add = *(const int *)ud & (tail ? ~NIE_MARKED : ~0);
  if (!bits || (*bits & add) == add) return 0;
  *bits |= add;
  return 1;
}
static int mark_elem_slot(Compiler *c, int v, int bits) { return elem_slots_d(c, v, 0, 0, mark_slot_fn, &bits); }
/* What a name a nil was stored through hands the array it is another name
   of (a local assigned from it, a parameter bound to it, an ivar a reader
   hands out): the nil can be in that array (NIE_STORED | NIE_REACH). When
   the store shown leaves one (NIE_GAP: `c = b; c[2] = 1`), that array's own
   reads are typed for it too (NIE_MARKED), as the store through its own name
   types them; a write the in-range proof only fails to cover does not type
   them, which the proved loop read answers (NIE_REACH). */
static int nie_alias_bits(int name_bits) {
  return NIE_STORED | NIE_REACH | ((name_bits & NIE_GAP) ? NIE_MARKED | NIE_GAP : 0);
}

/* Can a nil be in the array `v` denotes at run time, through any name of it
   (NIE_REACH, or the typing mark itself)? */
static int reach_slot_fn(Compiler *c, int *bits, int node, int tail, void *ud) {
  (void)tail; (void)ud;
  if (node == ELEM_SLOT_UNKNOWN || nie_gave_up) return 1;
  return bits ? (*bits & (NIE_MARKED | NIE_REACH)) != 0 : nullable_int_elem_expr(c, node);
}
int elem_nil_reach_expr(Compiler *c, int v) { return elem_slots_d(c, v, 0, 0, reach_slot_fn, NULL); }

/* A typed Array whose value lands in a boxed slot -- an element of a mixed
   literal, a mixed local, ivar or parameter, a push onto a mixed Array -- is
   the same array behind the box, so a nil a mutation through a boxed
   receiver stores (`[a, "x"].each { |x| x << h[k] }`) can be in it: each
   such array, wherever its value comes from (value positions), is marked
   as one a nil reaches. Only a program with such a mutation marks any
   (boxed_nil_store), and the mark asks only the proved loop read. */
typedef struct { Compiler *c; int changed, depth; } BoxMark;
static int nie_boxed_store;   /* (boxed_nil_store) */
static int mark_boxed_value_d(Compiler *c, int v, int depth);
static int box_mark_leaf(const VpLeaf *leaf, void *ud) {
  BoxMark *m = (BoxMark *)ud;
  if (leaf->kind != VPK_EXPR) return 0;
  /* a `yield` boxes what its blocks answer (`def each = (@got = yield)`);
     past the depth limit, every array counts as one a nil can reach */
  if (nt_kind(m->c->nt, leaf->node) == NK_YieldNode) {
    YieldAsk ask;
    if (!yield_ask_enter(&ask, m->c->nscope[leaf->node], YA_BOXED)) return 0;
    if (m->depth >= 8) {
      if (!nie_gave_up) { nie_gave_up = 1; m->changed = 1; }
      yield_ask_leave(&ask);
      return 0;
    }
    int n, *tails = yield_value_tails(m->c, leaf->node, &n);
    for (int k = 0; k < n; k++) m->changed |= mark_boxed_value_d(m->c, tails[k], m->depth + 1);
    yield_ask_leave(&ask);
    free(tails);
    return 0;
  }
  /* the value is an array, or another name of one (`xs.each { break a }`,
     `a.tap { }`): every array it can be */
  m->changed |= mark_elem_slot(m->c, leaf->node, NIE_STORED | NIE_REACH | (nie_boxed_store > 1 ? NIE_MARKED | NIE_GAP : 0));
  return 0;
}
static int mark_boxed_value_d(Compiler *c, int v, int depth) {
  BoxMark m = { c, 0, depth };
  if (v >= 0) for_each_value_position(c->nt, v, VPS_ALL, box_mark_leaf, &m);
  return m.changed;
}
static int mark_boxed_value(Compiler *c, int v) { return mark_boxed_value_d(c, v, 0); }
/* Does the program mutate a boxed receiver in a way that can store a nil
   element (a typed Array behind the box takes it)? Asked once a round of
   mark_nullable_int_locals, into nie_boxed_store: 2 when one is shown to
   store a nil (nullable_elem_gap_shown: a nil-able value, a write past the
   end), which then types the elements read out of every array a box can
   hold, else 1 when one can. */
static int boxed_nil_store(Compiler *c) {
  const NodeTable *nt = c->nt;
  int any = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int r = nt_ref(nt, id, "receiver");
    if (r >= 0 && infer_type(c, r) == TY_POLY && nullable_elem_mutation(c, id)) {
      if (nullable_elem_gap_shown(c, id)) return 2;
      any = 1;
    }
  }
  return any;
}
static int is_poly_container(TyKind t) {
  return t == TY_POLY_ARRAY || t == TY_SYM_POLY_HASH || t == TY_STR_POLY_HASH || t == TY_POLY_POLY_HASH;
}
/* The boxing places a typed Array's value can reach, for mark_boxed_value. */
static int mark_boxed_arrays(Compiler *c) {
  const NodeTable *nt = c->nt;
  if (!nie_boxed_store) return 0;
  int changed = 0;
  NT_FOREACH_KIND(nt, NK_ArrayNode, id) {
    if (infer_type(c, id) != TY_POLY_ARRAY) continue;
    int en = 0; const int *els = nt_arr(nt, id, "elements", &en);
    for (int k = 0; els && k < en; k++) changed |= mark_boxed_value(c, els[k]);
  }
  NT_FOREACH_KIND(nt, NK_HashNode, id) {
    if (!is_poly_container(infer_type(c, id))) continue;
    int en = 0; const int *els = nt_arr(nt, id, "elements", &en);
    for (int k = 0; els && k < en; k++) changed |= mark_boxed_value(c, nt_ref(nt, els[k], "value"));
  }
  NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, id) {
    Scope *ws = comp_scope_of(c, id);
    LocalVar *wl = ws && nt_str(nt, id, "name") ? scope_local(ws, nt_str(nt, id, "name")) : NULL;
    if (wl && wl->type == TY_POLY) changed |= mark_boxed_value(c, nt_ref(nt, id, "value"));
  }
  NT_FOREACH_KIND(nt, NK_InstanceVariableWriteNode, id)
    if (infer_type(c, id) == TY_POLY) changed |= mark_boxed_value(c, nt_ref(nt, id, "value"));
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    int r = nt_ref(nt, id, "receiver");
    if (!nm || r < 0 || !is_poly_container(infer_type(c, r)) || !(self_mutator_call(nm) || sp_streq(nm, "[]=") || sp_streq(nm, "store")))
      continue;
    int an; const int *av = nt_call_args(nt, id, &an);
    for (int k = 0; av && k < an; k++) changed |= mark_boxed_value(c, av[k]);
  }
  return changed;
}

/* One level further in: can an element of a container HELD BY `v` be nil?
   `v` is the outer container -- an array of arrays, a hash whose
   values are arrays, or a slot holding one -- so `v[k][j]` reaches the scalar. */
static int nested_elem_nilable_w(Compiler *c, VoWalk *w, int v, int depth) {
  const NodeTable *nt = c->nt;
  if (v < 0) return 0;
  VoMemo *memo = vo_walk_memo(w);
  VoFrame fr;
  VoProbe pr = vo_pred_enter(memo, vo_key_elem(v, 1), depth, &fr);
  if (pr != VOR_EXPLORE) return (int)pr;
  int res = 0;
  if (nt_kind(nt, v) == NK_ArrayNode || nt_kind(nt, v) == NK_HashNode) {
    int en = 0; const int *els = nt_arr(nt, v, "elements", &en);
    int hash = nt_kind(nt, v) == NK_HashNode;
    for (int k = 0; els && k < en; k++) {
      int e = hash ? nt_ref(nt, els[k], "value") : els[k];
      if (vo_walk_node(w, e, depth + 1)) { res = 1; break; }
    }
  } else if (nt_kind(nt, v) == NK_LocalVariableReadNode) {
    Scope *sc = comp_scope_of(c, v);
    const char *nm = nt_str(nt, v, "name");
    if (sc && nm) {
      int si = (int)(sc - c->scopes);
      VoFrame lfr;
      VoProbe lpr = vo_pred_enter(memo, vo_key_local(si, nm), depth, &lfr);
      if (lpr != VOR_EXPLORE) {
        res = (int)lpr;
      } else {
        int lres = 0;
        for (int id = comp_lvw_first_valued(c, si, nm); id >= 0; id = comp_lvw_next_valued(c, id, si, nm)) {
          if (nt_kind(nt, id) != NK_LocalVariableWriteNode) continue;
          if (nested_elem_nilable_w(c, w, nt_ref(nt, id, "value"), depth + 1)) { lres = 1; break; }
        }
        res = vo_pred_leave(memo, &lfr, lres);
      }
    }
  }
  return vo_pred_leave(memo, &fr, res);
}

/* Can the Array method `mi` answers, at its tail or a `return`, hold a nil? */
static int method_elem_nilable(Compiler *c, VoWalk *w, int mi, int depth) {
  if (vo_walk_node(w, scope_body_last(c, mi), depth + 1)) return 1;
  int def = c->scopes[mi].def_node, *jv = NULL;
  int n = def >= 0 ? def_returns(c->nt, def, &jv) : 0, r = n < 0;
  for (int i = 0; i < n && !r; i++) r = vo_walk_node(w, jv[i], depth + 1);
  free(jv);
  return r;
}

static VoAction nullable_elem_on_node(VoWalk *w, int v, int depth, void *ud) {
  Compiler *c = ud;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, v);
  if (k == NK_ArrayNode) {
    int en = 0; const int *els = nt_arr(nt, v, "elements", &en);
    for (int i = 0; els && i < en; i++)
      if (nullable_int_value(c, els[i]) || splat_elem_nilable(c, w, els[i], depth)) return VO_STOP_1;
    return VO_STOP_0;
  }
  if (k == NK_LocalVariableReadNode) {
    Scope *s = comp_scope_of(c, v);
    const char *n = nt_str(nt, v, "name");
    LocalVar *lv = n && s ? scope_local(s, n) : NULL;
    return (lv && (lv->nullable_int_elem & NIE_MARKED)) ? VO_STOP_1 : VO_STOP_0;
  }
  if (k == NK_GlobalVariableReadNode) {
    LocalVar *g = elem_global(c, v);
    return (g && (g->nullable_int_elem & NIE_MARKED)) ? VO_STOP_1 : VO_STOP_0;
  }
  if (k == NK_InstanceVariableReadNode) {
    ClassInfo *ci = NULL;
    int iv = nullable_elem_ivar(c, v, &ci);
    return (iv >= 0 && (ci->ivar_nullable_int_elem[iv] & NIE_MARKED)) ? VO_STOP_1 : VO_STOP_0;
  }
  if (k == NK_ClassVariableReadNode) {
    ClassInfo *ci = NULL;
    int cv = cvar_slot(c, v, &ci);
    return (cv >= 0 && (ci->cvar_nullable_int_elem[cv] & NIE_MARKED)) ? VO_STOP_1 : VO_STOP_0;
  }
  if (is_ivar_write_kind(k)) {
    ClassInfo *ci = NULL;
    int iv = nullable_elem_ivar(c, v, &ci);
    if (iv >= 0 && (ci->ivar_nullable_int_elem[iv] & NIE_MARKED)) return VO_STOP_1;
    return vo_walk_node(w, nt_ref(nt, v, "value"), depth + 1) ? VO_STOP_1 : VO_STOP_0;
  }
  if (k == NK_ReturnNode) {
    int an; const int *av = nt_call_args(nt, v, &an);
    return an == 1 && vo_walk_node(w, av[0], depth + 1) ? VO_STOP_1 : VO_STOP_0;
  }
  /* A conditional's value is one of its arms, as nullable_int_value walks
     them: the array is marked if any arm's array is. An absent arm is a nil,
     not an array holding one. Handled by VO_FOLLOW_VP. */
  switch (k) {
  case NK_ParenthesesNode: case NK_StatementsNode: case NK_ElseNode: case NK_IfNode: case NK_UnlessNode:
  case NK_CaseNode: case NK_CaseMatchNode: case NK_BeginNode: case NK_RescueModifierNode:
  case NK_OrNode: case NK_AndNode:
    return VO_CONT;
  default:
    break;
  }
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, v, "name");
    int tail = call_block_tail(c, v);
    /* flat_map also spreads the elements of arrays returned from the
       block, including in a per-site Enumerable copy. */
    char iter[32];
    const char *fn = nm;
    if (nm && tail >= 0 && nt_ref(nt, v, "receiver") < 0 && pivs_enum_iter(nm, iter, sizeof iter)) fn = iter;
    if (fn && tail >= 0 && (sp_streq(fn, "flat_map") || sp_streq(fn, "collect_concat")))
      return (nullable_int_value(c, tail) || map_next_may_be_nil_w(c, v, w, depth) ||
              (ty_is_array(infer_type(c, tail)) && vo_walk_node(w, tail, depth + 1))) ? VO_STOP_1 : VO_STOP_0;
    if (nm && tail >= 0 && (is_map_alias(nm) || map_with_index_call(c, v)))
      return (nullable_int_value(c, tail) || map_next_may_be_nil(c, v)) ? VO_STOP_1 : VO_STOP_0;
    int rc = nt_ref(nt, v, "receiver");
    /* the values of a typed Integer-valued Hash that may hold a nil (D3b-ii) */
    if (nm && (sp_streq(nm, "values") || sp_streq(nm, "values_at") || sp_streq(nm, "fetch_values")) &&
        hash_vals_nullable(c, rc))
      return VO_STOP_1;
    /* `str.unpack("CC")`: a slot past the end of the String is nil */
    if (nm && sp_streq(nm, "unpack") && rc >= 0 && comp_ntype(c, v) == TY_INT_ARRAY &&
        infer_type(c, rc) == TY_STRING) {
      int ca = nt_ref(nt, v, "arguments"); int an = 0;
      const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
      if (an == 1 && an_unpack_lit_may_pad(nt, av[0])) return VO_STOP_1;
    }
    /* `m.offset(i)` / `m.byteoffset(i)`: [nil, nil] for a group that did
       not take part in the match (sp_MatchData_offset); group 0, the whole
       match, always does */
    if (nm && (sp_streq(nm, "offset") || sp_streq(nm, "byteoffset")) && rc >= 0 &&
        infer_type(c, rc) == TY_MATCHDATA) {
      int ca = nt_ref(nt, v, "arguments"); int an = 0;
      const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
      return !(an == 1 && nt_kind(nt, av[0]) == NK_IntegerNode && nt_int(nt, av[0], "value", -1) == 0)
               ? VO_STOP_1 : VO_STOP_0;
    }
    /* `Array.new(n) { ... }` / `Array.new(n, v)` builds its elements here */
    if (nm && sp_streq(nm, "new") && rc >= 0 && nt_kind(nt, rc) == NK_ConstantReadNode) {
      const char *rn = nt_str(nt, rc, "name");
      if (rn && sp_streq(rn, "Array")) {
        if (tail >= 0) return nullable_int_value(c, tail) ? VO_STOP_1 : VO_STOP_0;
        int ca = nt_ref(nt, v, "arguments"); int an = 0;
        const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
        if (an == 1 && ty_is_array(infer_type(c, av[0])))
          return vo_walk_node(w, av[0], depth + 1) ? VO_STOP_1 : VO_STOP_0;
        return (an >= 2 && nullable_int_value(c, av[1])) ? VO_STOP_1 : VO_STOP_0;
      }
    }
    /* The array-method rules below go by name alone, so they hold only for a
       receiver that is not a user object: `Maker.new.fill` or `k.to_a` runs
       the class's own method, whose tail decides (the object-receiver case
       at the end). Read as Array#fill, the receiver was asked instead and
       the array the method builds went unmarked. */
    int obj_rc = rc >= 0 && ty_is_object(infer_type(c, rc));
    /* a slice (`a[1..]`, `a[i, n]`) is a run of the receiver's own elements,
       as `slice` is; a one-index read is one element, below */
    if (!obj_rc && nm && sp_streq(nm, "[]") && slice_read_call(c, v))
      return vo_walk_node(w, rc, depth + 1) ? VO_STOP_1 : VO_STOP_0;
    /* With a count, pop and shift return a slice of the receiver. */
    if (is_pop_shift(nm) && rc >= 0 && nt_ref(nt, v, "arguments") >= 0 && ty_is_num_array(infer_type(c, rc)))
      return vo_walk_node(w, rc, depth + 1) ? VO_STOP_1 : VO_STOP_0;
    if (!obj_rc && elem_preserving_call(nm))
      return vo_walk_node(w, rc, depth + 1) ? VO_STOP_1 : VO_STOP_0;
    /* `a.values_at(i, j)`: an index outside the Array is a nil element of
       the Array it answers, whatever the receiver holds */
    if (!obj_rc && nm && sp_streq(nm, "values_at") && rc >= 0 && ty_is_array(infer_type(c, rc)))
      return VO_STOP_1;
    /* `a + b`, `a | b`, `a.union(b)`: the elements of either side, and
       Kernel#Array(a) is `a` itself */
    if (!obj_rc && nm && (sp_streq(nm, "+") || sp_streq(nm, "|") || sp_streq(nm, "union") ||
                          (sp_streq(nm, "Array") && rc < 0))) {
      int ca = nt_ref(nt, v, "arguments"); int an = 0;
      const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
      if (rc >= 0 && vo_walk_node(w, rc, depth + 1)) return VO_STOP_1;
      for (int i = 0; av && i < an; i++) if (vo_walk_node(w, av[i], depth + 1)) return VO_STOP_1;
      return VO_STOP_0;
    }
    /* a mutator answers its receiver, which may hold one already or now */
    if (rc >= 0 && !obj_rc && self_mutator_call(nm))
      return (nullable_elem_mutation_w(c, w, v, depth + 1) || vo_walk_node(w, rc, depth + 1))
               ? VO_STOP_1 : VO_STOP_0;
    /* the value is one ELEMENT of the receiver, and that element is itself the
       container being indexed into (`t[i][j]`, `h[:a][0]`) */
    if (!obj_rc && elem_returning_call(nm))
      return nested_elem_nilable_w(c, w, rc, depth + 1) ? VO_STOP_1 : VO_STOP_0;
    /* a method returning such an array: its own tail decides */
    if (nm && rc < 0) {
      int mi = call_target(c, v, -1, nm, CT_TOP, NULL);
      if (mi > 0) return method_elem_nilable(c, w, mi, depth) ? VO_STOP_1 : VO_STOP_0;
    }
    /* the same through an object receiver (`k.arr`): the method the class
       chain resolves, or the ivar an attr_reader hands out */
    if (nm) {
      ClassInfo *ci = NULL; int mi = -1;
      int iv = object_call_ivar(c, v, &ci, &mi);
      if (mi > 0) return method_elem_nilable(c, w, mi, depth) ? VO_STOP_1 : VO_STOP_0;
      if (iv >= 0) return (ci->ivar_nullable_int_elem[iv] & NIE_MARKED) ? VO_STOP_1 : VO_STOP_0;
      /* (a class method, a reader of self's class or a subclass's) */
      int tg[CPT_MAX], ntg = cplan_targets(c, v, tg, CPT_MAX);
      for (int i = 0; i < ntg; i++)
        if (method_elem_nilable(c, w, tg[i], depth)) return VO_STOP_1;
    }
    return VO_STOP_0;
  }
  return VO_STOP_0;
}

static int nullable_int_elem_expr_at(Compiler *c, int v, int start_depth) {
  if (start_depth > 8) return 0;
  VoConfig cfg = {
    .flags = VO_FOLLOW_VP | VO_VP_AND_LEFT | VO_VP_BEGIN_BOTH,
    .max_depth = 8 - start_depth,
    .is_pred = 1,
    .absorb = 1,
    .capped_val = 0,
    .cycle_val = 0,
    .exact_cap = 1,
    .on_node = nullable_elem_on_node,
    .on_vp_special = vo_special_gave_up,
  };
  return vo_walk_run(c, &cfg, v, c);
}

static int nullable_int_elem_expr(Compiler *c, int v) {
  return nullable_int_elem_expr_at(c, v, 0);
}

/* The receiver-side question for codegen: did analyze see a nil stored into
   this Integer or Float array expression? A marked array's whole-array reads
   take the path that reads each slot's nil bit outright; an unmarked one asks
   its run-time may_nil (whether it has a nil bitmap at all) for the nils only
   the runtime sees (a gap, a conversion). */
int nullable_int_elem_array(Compiler *c, int node) {
  return nullable_int_elem_expr(c, node);
}

/* ---- constant arrays of a known length ----
   A constant bound to an Array literal with no splat (`LUT = [4, 8, 16]`,
   also `[..].freeze` and `[..].map { }`) that nothing can change has the
   literal's length: a read at an index proven below it is no miss, and a
   multiple assignment from it fills that many targets. Constants are
   interned by their last name (`DMC::LUT` and a `LUT` elsewhere share one),
   so every definition of the name is asked, and every read of the name must
   be the receiver of a call that leaves the array as it is, or a value
   position of the value a multiple assignment takes apart. */
typedef struct { const char *name; int len; int nlit; int lit[8]; int blk[8]; } CArr;
typedef struct {
  CArr r;
  int wid[8];
  unsigned hash;
  unsigned char bad, checked;
} CArrSlot;
static CArrSlot *carr_ht;
static int carr_cap, carr_used, carr_count = -1, carr_global_bad;
static const NodeTable *carr_nt;
static NtStamp carr_stamp;
static unsigned long carr_edits;

static CArrSlot *carr_slot_get(const char *name, int insert) {
  unsigned h = sp_strhash(name);
  if (insert && (carr_used + 1) * 3 > carr_cap) {
    int ncap = carr_cap ? carr_cap * 2 : 128;
    CArrSlot *ntab = sp_xcalloc((size_t)ncap, sizeof *ntab);
    unsigned nmask = (unsigned)(ncap - 1);
    for (int i = 0; i < carr_cap; i++) {
      if (!carr_ht[i].r.name) continue;
      unsigned j = carr_ht[i].hash & nmask;
      while (ntab[j].r.name) j = (j + 1) & nmask;
      ntab[j] = carr_ht[i];
    }
    free(carr_ht); carr_ht = ntab; carr_cap = ncap;
  }
  if (!carr_cap) return NULL;
  unsigned mask = (unsigned)(carr_cap - 1), j = h & mask;
  while (carr_ht[j].r.name) {
    if (carr_ht[j].hash == h && (carr_ht[j].r.name == name || sp_streq(carr_ht[j].r.name, name)))
      return &carr_ht[j];
    j = (j + 1) & mask;
  }
  if (!insert) return NULL;
  carr_ht[j].r.name = name;
  carr_ht[j].r.len = -1;
  carr_ht[j].hash = h;
  carr_used++;
  return &carr_ht[j];
}

static int carr_lit(const NodeTable *nt, int v, int *blk);
static void carr_add_write(const NodeTable *nt, const char *wn, int id, int v, int is_plain) {
  if (!wn) return;
  CArrSlot *s = carr_slot_get(wn, 1);
  if (s->bad) return;
  int blk, lit = is_plain ? carr_lit(nt, v, &blk) : -1;
  if (lit < 0 || s->r.nlit >= 8) { s->bad = 1; s->r.len = -1; return; }
  int en = 0; nt_arr(nt, lit, "elements", &en);
  if (s->r.len < 0 || en < s->r.len) s->r.len = en;
  int pos = s->r.nlit;
  while (pos > 0 && s->wid[pos - 1] > id) {
    s->wid[pos] = s->wid[pos - 1];
    s->r.lit[pos] = s->r.lit[pos - 1];
    s->r.blk[pos] = s->r.blk[pos - 1];
    pos--;
  }
  s->wid[pos] = id; s->r.lit[pos] = lit; s->r.blk[pos] = blk; s->r.nlit++;
}

static int carr_has_const_mutation(const NodeTable *nt) {
  NT_FOREACH_KIND(nt, NK_CallNode, cl) {
    const char *cn = nt_str(nt, cl, "name");
    if (cn && (sp_streq(cn, "const_set") || sp_streq(cn, "remove_const"))) return 1;
  }
  return 0;
}

static void carr_sync(Compiler *c) {
  const NodeTable *nt = c->nt;
  if (carr_nt == nt && nt_stamp_holds(nt, carr_stamp) &&
      nt->count >= carr_count &&
      nt->edits == carr_edits + (unsigned long)(nt->version - carr_stamp.version) &&
      nt_appended_only_local_reads(nt, carr_count)) {
    carr_count = nt->count; carr_stamp = nt_stamp(nt); carr_edits = nt->edits;
    return;
  }
  if (carr_ht && carr_cap) memset(carr_ht, 0, sizeof *carr_ht * (size_t)carr_cap);
  carr_used = 0; carr_nt = nt; carr_count = nt->count; carr_stamp = nt_stamp(nt); carr_edits = nt->edits;
  carr_global_bad = carr_has_const_mutation(nt);
  if (carr_global_bad) return;
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, id)
    carr_add_write(nt, key_name(c, id), id, nt_ref(nt, id, "value"), 1);
  NT_FOREACH_KIND(nt, NK_ConstantPathWriteNode, id) {
    int tg = nt_ref(nt, id, "target");
    carr_add_write(nt, tg >= 0 ? nt_str(nt, tg, "name") : NULL, id, nt_ref(nt, id, "value"), 1);
  }
  static const NodeKind bad_direct[] = {
    NK_ConstantOrWriteNode, NK_ConstantAndWriteNode, NK_ConstantOperatorWriteNode,
    NK_ConstantTargetNode, NK_ConstantPathTargetNode
  };
  for (int ki = 0; ki < 5; ki++) {
    NT_FOREACH_KIND(nt, bad_direct[ki], id)
      carr_add_write(nt, nt_str(nt, id, "name"), id, -1, 0);
  }
  static const NodeKind bad_path[] = {
    NK_ConstantPathOrWriteNode, NK_ConstantPathAndWriteNode, NK_ConstantPathOperatorWriteNode
  };
  for (int ki = 0; ki < 3; ki++) {
    NT_FOREACH_KIND(nt, bad_path[ki], id) {
      int tg = nt_ref(nt, id, "target");
      carr_add_write(nt, tg >= 0 ? nt_str(nt, tg, "name") : NULL, id, -1, 0);
    }
  }
}
static int carr_lit(const NodeTable *nt, int v, int *blk) {
  *blk = -1;
  if (v >= 0 && nt_kind(nt, v) == NK_CallNode && nt_str(nt, v, "name") && nt_ref(nt, v, "arguments") < 0) {
    const char *nm = nt_str(nt, v, "name");
    int b = nt_ref(nt, v, "block"), frozen = freeze_receiver(nt, v);
    if (frozen >= 0) v = frozen;
    else if ((is_map_alias(nm)) && b >= 0 && nt_kind(nt, b) == NK_BlockNode) {
      *blk = b; v = nt_ref(nt, v, "receiver");
    }
  }
  if (v < 0 || nt_kind(nt, v) != NK_ArrayNode) return -1;
  int en = 0; const int *ev = nt_arr(nt, v, "elements", &en);
  for (int e = 0; e < en; e++) if (nt_kind(nt, ev[e]) == NK_SplatNode) return -1;
  return v;
}
static int carr_is_read(const NodeTable *nt, int n, const char *name) {
  NodeKind k = n >= 0 ? nt_kind(nt, n) : NK_NONE;
  return (nt_is_const_ref_kind(k)) && nt_key_name(nt, n) &&
         sp_streq(nt_key_name(nt, n), name);
}
/* the reads a multiple assignment's value takes apart: each value position of
   the value, by the iterator's `if` and `unless` shapes, that reads the
   constant. A walk that gave up leaves the marks made before it, and the
   reads it did not reach unmarked, which fail the constant's check. */
typedef struct { const NodeTable *nt; const char *name; unsigned char *ok; } CarrMasgn;
static int carr_masgn_leaf(const VpLeaf *leaf, void *ud) {
  CarrMasgn *m = ud;
  if (leaf->kind == VPK_EXPR && carr_is_read(m->nt, leaf->node, m->name)) m->ok[leaf->node] = 1;
  return 0;
}
static void carr_mark_masgn_value(const NodeTable *nt, int v, const char *name, unsigned char *ok) {
  CarrMasgn m = { nt, name, ok };
  for_each_value_position(nt, v, VPS_ALL, carr_masgn_leaf, &m);
}
static int carr_keeps(const char *nm) {
  static const char *const K[] = {
    "[]", "at", "slice", "first", "last", "size", "length", "count", "empty?", "any?", "all?", "none?",
    "include?", "index", "find_index", "each", "each_with_index", "each_index", "map", "collect", "select",
    "filter", "reject", "find", "detect", "min", "max", "sum", "inject", "reduce", "sort", "sort_by",
    "reverse", "each_slice", "each_cons", "zip", "join", "inspect", "to_s", "hash", "==", "!=", "eql?",
    "frozen?", "dig", "fetch", "values_at", "take", "drop", "uniq", "flatten", "+", "-", "*", "&", "|", NULL };
  return str_in(nm, K);
}
static int carr_has_unapproved_read(const NodeTable *nt, const char *name, const unsigned char *ok) {
  NT_FOREACH_KIND(nt, NK_ConstantReadNode, id)
    if (!ok[id] && carr_is_read(nt, id, name)) return 1;
  NT_FOREACH_KIND(nt, NK_ConstantPathNode, id)
    if (!ok[id] && carr_is_read(nt, id, name)) return 1;
  return 0;
}
static const CArr *const_array(Compiler *c, const char *name) {
  const NodeTable *nt = c->nt;
  if (!name) return NULL;
  carr_sync(c);
  if (carr_global_bad) return NULL;
  CArrSlot *s = carr_slot_get(name, 0);
  if (!s || s->bad || s->r.nlit == 0) return NULL;
  if (!s->checked) {
    s->checked = 1;
    unsigned char *ok = sp_xcalloc((size_t)nt->count + 1, 1);
    NT_FOREACH_KIND(nt, NK_CallNode, cl) {
      int rc = nt_ref(nt, cl, "receiver");
      if (carr_is_read(nt, rc, name) && nt_str(nt, cl, "name") && carr_keeps(nt_str(nt, cl, "name")) &&
          !nt_call_has_block_arg(nt, cl)) ok[rc] = 1;
    }
    NT_FOREACH_KIND(nt, NK_MultiWriteNode, mw) carr_mark_masgn_value(nt, nt_ref(nt, mw, "value"), name, ok);
    int bad = carr_has_unapproved_read(nt, name, ok);
    free(ok);
    if (bad) { s->bad = 1; s->r.len = -1; }
  }
  return !s->bad && s->r.len >= 0 ? &s->r : NULL;
}
/* `CONST[i]` with i proven in 0...len (or -len...0): a literal, or `x & K`
   with 0 <= K < len */
static int const_array_index_in_range(Compiler *c, int recv, int idx) {
  const NodeTable *nt = c->nt;
  if (!carr_is_read(nt, recv, key_name(c, recv))) return 0;
  const CArr *ca = const_array(c, key_name(c, recv));
  if (!ca || idx < 0) return 0;
  if (nt_kind(nt, idx) == NK_IntegerNode && !nt_str(nt, idx, "bigval")) {
    long long k = (long long)nt_int(nt, idx, "value", 0);
    return k < ca->len && k >= -(long long)ca->len;
  }
  if (nt_kind(nt, idx) == NK_CallNode && nt_str(nt, idx, "name") && sp_streq(nt_str(nt, idx, "name"), "&") &&
      infer_type(c, nt_ref(nt, idx, "receiver")) == TY_INT) {
    int an; const int *av = nt_call_args(nt, idx, &an);
    if (an == 1 && nt_kind(nt, av[0]) == NK_IntegerNode && !nt_str(nt, av[0], "bigval")) {
      long long k = (long long)nt_int(nt, av[0], "value", 0);
      return k >= 0 && k < ca->len;
    }
  }
  return 0;
}

/* Is position `pos` of a multiple assignment's value, read from the constant
   Array `value` of a proven length, within it and no nil? The element is then
   no miss and holds no nil (masgn_const_pos_may_nil: a literal's nil, a nil a
   `map` block can answer). A position from the end is not asked. */
static int masgn_const_pos_may_nil(Compiler *c, int v, int pos);
int masgn_const_elem_in_range(Compiler *c, int value, long long pos) {
  const NodeTable *nt = c->nt;
  const char *nm = value >= 0 ? nt_str(nt, value, "name") : NULL;
  if (!nm || !carr_is_read(nt, value, nm) || pos < 0) return 0;
  const CArr *ca = const_array(c, nm);
  return ca && pos < ca->len && !masgn_const_pos_may_nil(c, value, (int)pos);
}

/* Can position `pos` of a multiple assignment's value be nil, where the
   value is a constant Array of a known length, or a conditional or a
   sequence whose value positions are such (1 when any is anything else)?
   An element past the length is nil; one within it is the literal's
   element, or the value the `map` block gives it. Every value
   position of the value, by the iterator's `if` and `unless` shapes, is
   asked; a missing one, or a walk that gave up, is nil. */
typedef struct { Compiler *c; int pos; } MasgnPos;
static int masgn_leaf_may_nil(const VpLeaf *leaf, void *ud) {
  MasgnPos *m = ud;
  Compiler *c = m->c;
  const NodeTable *nt = c->nt;
  int v = leaf->node;
  if (leaf->kind != VPK_EXPR || !carr_is_read(nt, v, nt_str(nt, v, "name"))) return 1;
  const CArr *ca = const_array(c, nt_str(nt, v, "name"));
  if (!ca || m->pos >= ca->len) return 1;
  for (int i = 0; i < ca->nlit; i++) {
    if (ca->blk[i] >= 0) {
      int bd = nt_ref(nt, ca->blk[i], "body"), bn = 0;
      const int *bs = bd >= 0 ? nt_arr(nt, bd, "body", &bn) : NULL;
      if (!bs || bn == 0 || nt_kind(nt, bs[bn - 1]) == NK_NilNode || nullable_int_value(c, bs[bn - 1])) return 1;
      continue;
    }
    int en = 0; const int *ev = nt_arr(nt, ca->lit[i], "elements", &en);
    if (m->pos >= en || nt_kind(nt, ev[m->pos]) == NK_NilNode || nullable_int_value(c, ev[m->pos])) return 1;
  }
  return 0;
}
static int masgn_const_pos_may_nil(Compiler *c, int v, int pos) {
  MasgnPos m = { c, pos };
  return for_each_value_position(c->nt, v, VP_AND_LEFT | VPS_ALL, masgn_leaf_may_nil, &m);
}

/* An Array literal with an element and no splat: it is never empty. */
int array_literal_filled(const NodeTable *nt, int v) {
  if (nt_kind(nt, v) != NK_ArrayNode) return 0;
  int en = 0; const int *el = nt_arr(nt, v, "elements", &en);
  for (int e = 0; e < en; e++)
    if (nt_kind(nt, el[e]) == NK_SplatNode) return 0;
  return en > 0;
}

/* A call that answers one element of its receiver, or nil when there is none
   (`a[i]`, `h[k]`, `[].max`, `a.find { }`), plus `Integer(s, exception: false)`. */
static int elem_miss_call(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, v, "name");
  if (!nm) return 0;
  int recv = nt_ref(nt, v, "receiver");
  int argc; const int *argv = nt_call_args(nt, v, &argc);
  int blk = nt_ref(nt, v, "block");
  if (recv < 0) {
    if ((is_numeric_class_name(nm)) && argc >= 2 && nt_argv_kwh(nt, argv, argc) >= 0) return 1;
    return 0;
  }
  /* the element a multiple assignment hands one of its targets, read back
     only as type evidence (desugar_masgn_store_evidence): it is no more a
     miss there than it is for the assignment's local and ivar targets,
     except past the end of a constant Array of a known length, which
     leaves nil in the slot the target stores through */
  if (nt_int(nt, v, "masgn_elem", LLONG_MIN) != LLONG_MIN) {
    if (argc != 1) return 0;
    /* a receiver typed at run time dispatches to the writer of whichever
       class it holds, and the element may be missing from any Array: the nil
       is evidence for each such writer's parameter, which would otherwise
       be a plain Integer that takes 0 */
    if (!carr_is_read(nt, recv, nt_str(nt, recv, "name"))) {
      long long tr = nt_int(nt, v, "masgn_recv", -1);
      return tr >= 0 && infer_type(c, (int)tr) == TY_POLY;
    }
    /* a target after the splat, counted from the end: the j-th of the rights
       takes the element at max(len - rights + j, lefts + j), nil when that is
       past the end, which is when lefts + j >= len */
    const CArr *ca = const_array(c, nt_str(nt, recv, "name"));
    long long pos = nt_int(nt, v, "masgn_elem", 0);
    if (ca && pos < 0)
      return nt_int(nt, v, "masgn_left", 0) + pos + nt_int(nt, v, "masgn_right", 0) >= ca->len;
    return !const_array_index_in_range(c, recv, argv[0]);
  }
  /* Integer#[] reads a bit (0 or 1), never nil */
  if (sp_streq(nm, "[]")) { TyKind brt = infer_type(c, recv); if (brt == TY_INT || brt == TY_BIGINT) return 0; }
  /* (a block given to them goes unused, as in CRuby: `a.at(i, &b)` misses
     as `a.at(i)` does) */
  if (sp_streq(nm, "[]") || sp_streq(nm, "at") || sp_streq(nm, "slice"))
    return argc == 1 && (blk < 0 || call_unused_block(c, v) >= 0) && !const_array_index_in_range(c, recv, argv[0]);
  if (sp_streq(nm, "dig")) return argc >= 1;
  if (is_element_pick(nm))
    return argc == 0 && blk < 0;
  /* a literal with an element and no splat always has an extreme. The
     nil of an element is a separate question (nullable_int_elem_expr). */
  if (is_minmax_query(nm)) return argc == 0 && !(blk < 0 && array_literal_filled(nt, recv));
  if (is_find_alias(nm)) return blk >= 0;
  /* a fold without an initial value answers nil on an empty receiver:
     `inject(:+)` and `inject { |s, x| ... }`, not `inject(0) { ... }` */
  if (is_reduce_alias(nm)) return argc == 0 || (argc == 1 && blk < 0);
  return 0;
}

/* A call of one of the names nil answers and neither Integer nor Float has,
   on a receiver of type rt: to_a, to_h and =~ (with !~, which is =~
   negated), and on a Float the boolean operators &, | and ^. On a slot that
   can hold nil it has a value -- CRuby's [], {}, nil and a
   boolean -- rather than only the NoMethodError the receiver's class gives,
   so it is typed boxed. Integer's own &, | and ^ are typed Integer, a slot
   nil's boolean cannot ride in, so they are not here. */
int scalar_nil_only_call(Compiler *c, int id, TyKind rt) {
  const NodeTable *nt = c->nt;
  if (id < 0 || nt_kind(nt, id) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (!nm || recv < 0 || nt_ref(nt, id, "block") >= 0) return 0;
  if (nt_safe_nav(nt, id)) return 0;
  int argc; const int *argv = nt_call_args(nt, id, &argc);
  if (nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK)) return 0;
  /* (a String's to_a and to_h, which String lacks too: a String slot can hold nil, its NULL, the emitter's test;
     String's own & | ^ on nil are emit_unresolved_call's) */
  if (rt == TY_STRING)
    return argc == 0 && (sp_streq(nm, "to_a") || sp_streq(nm, "to_h")) && !an_builtin_reopen_answers(c, id, nm, recv, rt, 0);
  if (!ty_is_int_or_float(rt)) return 0;
  int hit = argc == 0 ? (sp_streq(nm, "to_a") || sp_streq(nm, "to_h"))
          : argc == 1 ? (is_match_operator(nm) ||
                         (rt == TY_FLOAT && is_bit_op(nm)))
          : 0;
  /* an Integer or Float reopening's method of the name answers a receiver
     that cannot be nil instead, as infer_user_method_call types it and the
     emitter calls it. (A receiver that can be nil keeps this rule: nil's
     method and the reopening's would need a branch on the value.) */
  return hit && (nullable_int_value(c, recv) || !an_builtin_reopen_answers(c, id, nm, recv, rt, 0));
}

/* `=~` on an object, which may be nil, whose class has no method of the name: nil's answers nil. Run boxed, the
   dispatch runs nil's and raises the class's NoMethodError for an object */
int nil_object_match_call(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0 || nt_kind(nt, id) != NK_CallNode || nt_safe_nav(nt, id) || nt_ref(nt, id, "block") >= 0) return 0;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (!nm || recv < 0 || !sp_streq(nm, "=~")) return 0;
  int argc; const int *argv = nt_call_args(nt, id, &argc);
  if (argc != 1 || nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK)) return 0;
  TyKind rt = comp_ntype(c, recv);
  if (!ty_is_object(rt) || comp_ty_value_obj(c, rt)) return 0;
  int cid = ty_object_class(rt);
  if (call_target(c, id, cid, nm, 0, NULL) >= 0 || call_target(c, id, -1, nm, CT_TOP, NULL) >= 0) return 0;
  if (comp_subclass_answers(c, cid, nm) || comp_chain_builtin_answers(c, cid, nm)) return 0;
  return call_target(c, id, cid, "method_missing", 0, NULL) < 0;
}

/* ... on a receiver that can hold nil: the call answers nil's value. The
   receiver's settled type, not its type here: the analysis decides this
   once for the call, over every site of a yield, and
   emit_nullable_scalar_nil_only asks again inside a spliced block, where
   comp_ntype answers that site's type. The two answers must be one. */
/* A conversion or a boolean operator of nil's own on an object, which may be nil, whose class has no method of the
   name: nil has a value there, and an object raises its class's NoMethodError */
int nil_object_own_call(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0 || nt_kind(nt, id) != NK_CallNode || nt_safe_nav(nt, id) || nt_ref(nt, id, "block") >= 0) return 0;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  /* (self is no nil: a bare name keeps its NameError) */
  if (!nm || recv < 0 || nt_kind(nt, recv) == NK_SelfNode) return 0;
  int argc; const int *argv = nt_call_args(nt, id, &argc);
  if (nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK)) return 0;
  static const char *const conv[] = { "to_a", "to_h", "to_i", "to_f", "to_c", "to_r", NULL };
  int hit = sp_streq(nm, "rationalize") ? argc <= 1 : is_bit_op(nm) ? argc == 1 : argc == 0 && str_in(nm, conv);
  if (!hit) return 0;
  TyKind rt = comp_ntype(c, recv);
  if (!ty_is_object(rt) || comp_ty_value_obj(c, rt)) return 0;
  int cid = ty_object_class(rt), nil = comp_builtin_class_named(c, "NilClass");
  if (nil >= 0 && call_target(c, id, nil, nm, 0, NULL) >= 0) return 0;
  /* (one of a reopened Object or Kernel is the object's too, also where its class descends from a builtin's) */
  int ob = comp_builtin_class_named(c, "Object"), kn = comp_builtin_class_named(c, "Kernel");
  if ((ob >= 0 && call_target(c, id, ob, nm, 0, NULL) >= 0) || (kn >= 0 && call_target(c, id, kn, nm, 0, NULL) >= 0)) return 0;
  if (call_target(c, id, cid, nm, 0, NULL) >= 0 || call_target(c, id, -1, nm, CT_TOP, NULL) >= 0) return 0;
  if (call_attr_target(c, id, cid, nm, CT_ATTR, NULL)) return 0;
  if (comp_subclass_answers(c, cid, nm) || comp_chain_builtin_answers(c, cid, nm)) return 0;
  return call_target(c, id, cid, "method_missing", 0, NULL) < 0;
}

int nullable_scalar_nil_only_call(Compiler *c, int id) {
  int recv = id >= 0 && nt_kind(c->nt, id) == NK_CallNode ? nt_ref(c->nt, id, "receiver") : -1;
  if (recv < 0) return 0;
  TyKind rt = comp_ntype_settled(c, recv);
  return scalar_nil_only_call(c, id, rt) && (rt == TY_STRING || nullable_int_value(c, recv));
}

/* Can this expression leave nil in an int slot? */
/* Whether an unconditional write of ivar `ivn` is among the top-level
   statements of class k's initialize, or of the initialize it inherits. */
/* Does the subtree at `n` read `ivn` (a nested def or class excluded)? */
static int ivs_subtree_reads(const NodeTable *nt, int n, const char *ivn, int depth) {
  if (n < 0 || depth > 400) return 0;
  NodeKind k = nt_kind(nt, n);
  if (nt_is_class_mod_def_kind(k)) return 0;
  if ((k == NK_InstanceVariableReadNode || k == NK_InstanceVariableOrWriteNode ||
       k == NK_InstanceVariableAndWriteNode || k == NK_InstanceVariableOperatorWriteNode) &&
      nt_str(nt, n, "name") && sp_streq(nt_str(nt, n, "name"), ivn)) return 1;
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) if (ivs_subtree_reads(nt, _ch, ivn, depth + 1)) return 1; }
  return 0;
}

/* Statement `w` of a body the constructor runs on every path writes `ivn`
   (1), certainly does not let anything read it first (0), or may read it
   before any write (-1): a write, `super` into a parent initialize that
   writes it, or a call to one of the class's own methods (`reset`) whose
   own body writes it before reading it. */
static int ivs_body_writes(Compiler *c, int k, int defcls, int body, const char *ivn, int depth);
static int iai_written(Compiler *c, int k, const char *ivn);
/* is class k's initialize defined after the one of class sub's that super `w` is in, in one stretch of the load?
   (each version of sub's is asked for itself: k's may stand between two of them) */
static int ivs_init_defined_after(Compiler *c, int k, int sub, int w) {
  int a = call_target(c, -1, k, "initialize", CT_METHODS, NULL);
  const Scope *in = comp_scope_of(c, w);
  int b = in && in->name && is_initialize_name(in->name) ? (int)(in - c->scopes) : call_target(c, -1, sub, "initialize", CT_METHODS, NULL);
  if (a <= 0 || b <= 0 || c->scopes[a].def_node < 0 || c->scopes[b].def_node < 0) return 0;
  LoadPoint p = elab_point_of(c, c->scopes[a].def_node), q = elab_point_of(c, c->scopes[b].def_node);
  return p.region >= 0 && p.region == q.region && p.seq > q.seq;
}
static int ivs_stmt_writes(Compiler *c, int k, int defcls, int w, const char *ivn, int depth) {
  const NodeTable *nt = c->nt;
  /* `def initialize = (@v = 7; ...)`: the parenthesized sequence, in order */
  if (nt_kind(nt, w) == NK_ParenthesesNode) return ivs_body_writes(c, k, defcls, nt_ref(nt, w, "body"), ivn, depth);
  /* `@a = @b = 0` assigns both */
  for (int x = w; x >= 0 && nt_kind(nt, x) == NK_InstanceVariableWriteNode; x = nt_ref(nt, x, "value")) {
    const char *wn = nt_str(nt, x, "name");
    if (wn && sp_streq(wn, ivn)) return 1;
  }
  /* a `super` statement runs the parent's initialize, every path of it; one defined after this class's own
     may not be there yet when the super runs (told by the load order: elab_scope_late's answer is made once, and this
     is too early for it) */
  if ((nt_is_super_kind(nt_kind(nt, w))) &&
      defcls >= 0 && c->classes[defcls].parent >= 0 && c->classes[defcls].parent != defcls &&
      !ivs_init_defined_after(c, c->classes[defcls].parent, defcls, w) &&
      iai_written(c, c->classes[defcls].parent, ivn)) return 1;
  if (nt_kind(nt, w) == NK_MultiWriteNode) {
    int ln = 0; const int *ls = nt_arr(nt, w, "lefts", &ln);
    for (int j = 0; j < ln; j++)
      if (nt_kind(nt, ls[j]) == NK_InstanceVariableTargetNode &&
          nt_str(nt, ls[j], "name") && sp_streq(nt_str(nt, ls[j], "name"), ivn)) return 1;
  }
  /* an unconditional call of the object's own method (`reset`, `self.reset`)
     with no block: its body, as this class resolves the name */
  if (nt_kind(nt, w) == NK_CallNode && nt_ref(nt, w, "block") < 0 && depth < 4) {
    int r = nt_ref(nt, w, "receiver");
    const char *nm = nt_str(nt, w, "name");
    if (nm && (r < 0 || nt_kind(nt, r) == NK_SelfNode) && !sp_streq(nm, "initialize")) {
      int an; const int *av = nt_call_args(nt, w, &an);
      for (int j = 0; av && j < an; j++) if (ivs_subtree_reads(nt, av[j], ivn, 0)) return -1;
      MethodLookup ml = { .def_class = -1 };
      int mi = call_target(c, w, k, nm, 0, &ml);
      if (mi >= 0 && !c->scopes[mi].is_cmethod && c->scopes[mi].body >= 0)
        return ivs_body_writes(c, k, ml.def_class, c->scopes[mi].body, ivn, depth + 1);
    }
  }
  return 0;
}
static int ivs_body_writes(Compiler *c, int k, int defcls, int body, const char *ivn, int depth) {
  const NodeTable *nt = c->nt;
  if (body < 0) return 0;
  int n = 0; const int *st = nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : &body;
  if (nt_kind(nt, body) != NK_StatementsNode) n = 1;
  for (int i = 0; i < n; i++) {
    int r = ivs_stmt_writes(c, k, defcls, st[i], ivn, depth);
    if (r != 0) return r;
    /* inside a called method only: a statement that reads the ivar (or
       whose effect is unknown) ahead of its write sees the nil */
    if (depth > 0 && ivs_subtree_reads(nt, st[i], ivn, 0)) return -1;
  }
  return 0;
}

/* The calls of Class#allocate that may make an object past its initialize:
   `K.allocate` (own: K), a bare or `self.allocate` in a class method (below:
   that class and those under it), or one on a Class value, whose class facts
   hold the Class objects of `own` (any class when the value is typed a Class
   and the facts do not bound it). A call on another receiver is no
   Class#allocate, and a class whose own `def self.allocate` the program
   writes is left out in allocated_without. A `super` in a class's own
   `def self.allocate` that reaches Class#allocate (allocate_super_reaches_class)
   is a site too (`super`: below is that class, and its own allocate is no
   exclusion). `via`/`via_def`: the name and the def of the instance method
   a `self.class.allocate` is in. `next` is the statement after
   `o = allocate` that calls a method on o, or -1; `stmts` is the
   Statements node holding both, with `next` at index `at`. */
typedef struct { int node, next, below, any, super; unsigned char *own; const char *via; int via_def; int stmts, at; } AllocSite;
static AllocSite *g_alloc_sites = NULL;
static int g_nalloc_sites = 0;
static struct {
  const Compiler *owner;
  const NodeTable *nt;
  const int *fact;
  int ncls, count, factn;
} g_alloc_stamp = { NULL, NULL, NULL, -1, -1, -1 };
/* the program can run a def under another name or on another class than
   lookup finds (an alias or a method object: a Symbol or String naming
   the via, or instance_method, bind, bind_call or super_method) */
static unsigned char g_alloc_via_loose;
/* 1 when the program defines instance_variable_set, or names it in a Symbol
   or String (alias, alias_method, define_method): a run of it after an
   allocate then sets nothing the proof can credit (alloc_run_writes) */
static unsigned char g_alloc_ivset_own;
static const char *alloc_via_names[64];
static int alloc_nvia_names;
/* Is r `self.class` (or a bare `class` call), with no arguments or block? */
static int alloc_recv_self_class(const NodeTable *nt, int r) {
  if (nt_kind(nt, r) != NK_CallNode || nt_ref(nt, r, "block") >= 0) return 0;
  const char *rn = nt_str(nt, r, "name");
  int rr = nt_ref(nt, r, "receiver"), ra = 0;
  nt_call_args(nt, r, &ra);
  return rn && sp_streq(rn, "class") && ra == 0 && (rr < 0 || nt_kind(nt, rr) == NK_SelfNode);
}
static void alloc_sites_reset(void) {
  g_alloc_via_loose = 0; g_alloc_ivset_own = 0; alloc_nvia_names = 0;
  for (int i = 0; i < g_nalloc_sites; i++) free(g_alloc_sites[i].own);
  free(g_alloc_sites); g_alloc_sites = NULL; g_nalloc_sites = 0;
}
static void alloc_sites_build(Compiler *c) {
  const NodeTable *nt = c->nt;
  int mn = c->nclasses;
  if (g_alloc_stamp.owner == c && g_alloc_stamp.nt == nt && g_alloc_stamp.ncls == mn &&
      g_alloc_stamp.fact == c->cls_fact && g_alloc_stamp.count == nt->count &&
      g_alloc_stamp.factn == c->cls_fact_n) return;
  g_alloc_stamp.owner = c; g_alloc_stamp.nt = nt; g_alloc_stamp.ncls = mn;
  g_alloc_stamp.fact = c->cls_fact; g_alloc_stamp.count = nt->count; g_alloc_stamp.factn = c->cls_fact_n;
  alloc_sites_reset();
  int cap = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, u) {
    const char *nm = nt_str(nt, u, "name");
    int an = 0;
    if (!nm || !sp_streq(nm, "allocate")) continue;
    nt_call_args(nt, u, &an);
    if (an != 0) continue;
    AllocSite st = { u, -1, -1, 0, 0, NULL, NULL, -1, -1, 0 };
    int r = nt_ref(nt, u, "receiver");
    if (r < 0 || nt_kind(nt, r) == NK_SelfNode) {
      Scope *sc = comp_scope_of(c, u);
      if (!sc || !sc->is_cmethod || sc->class_id < 0 || sc->class_id >= mn) continue;
      st.below = sc->class_id;
    } else if (alloc_recv_self_class(nt, r)) {
      /* `self.class.allocate` in an instance method: that class or one under
         it whose method of the name is this one (via) */
      Scope *sc = comp_scope_of(c, u);
      if (!sc || sc->is_cmethod || sc->class_id < 0 || sc->class_id >= mn || !sc->name) continue;
      st.below = sc->class_id;
      st.via = comp_scope_user_name(sc);
      st.via_def = sc->def_node;
    } else if (class_reopen_cmethod(c, u, r, "allocate") >= 0) {
      continue;   /* the program's own Class#allocate */
    } else {
      int rc = nt_is_const_ref_kind(nt_kind(nt, r)) ? const_node_class_index(c, r) : -1;
      const ClsSet *cs = rc >= 0 ? NULL : cls_fact_node(c, r);
      if (rc >= 0) {
        if (rc >= mn) continue;
        st.own = sp_xcalloc((size_t)mn, 1);
        st.own[rc] = 1;
      } else if (!cs || cs->all) {
        if (infer_type(c, r) != TY_CLASS) continue;
        st.any = 1;
      } else {
        /* a set holds class k's Class object as member k + cls_fact_ncls */
        int nf = c->cls_fact_ncls, hit = 0;
        st.own = sp_xcalloc((size_t)(mn > 0 ? mn : 1), 1);
        for (int j = cls_set_next(cs, nf - 1); j >= nf && j - nf < mn && j - nf < nf; j = cls_set_next(cs, j)) {
          st.own[j - nf] = 1;
          hit = 1;
        }
        if (!hit) { free(st.own); continue; }
      }
    }
    SP_VEC_ENSURE(g_alloc_sites, cap, g_nalloc_sites + 1, 16);
    g_alloc_sites[g_nalloc_sites++] = st;
  }
  /* `def self.allocate = super()` whose super reaches Class#allocate: an
     object of that class or of one under it (the method is copied for each) */
  static const NodeKind sk[] = { NK_SuperNode, NK_ForwardingSuperNode };
  for (int q = 0; q < 2; q++) NT_FOREACH_KIND(nt, sk[q], u) {
    if (!allocate_super_reaches_class(c, u)) continue;
    Scope *sc = comp_scope_of(c, u);
    if (!sc || sc->class_id < 0 || sc->class_id >= mn) continue;
    AllocSite st = { u, -1, sc->class_id, 0, 1, NULL, NULL, -1, -1, 0 };
    SP_VEC_ENSURE(g_alloc_sites, cap, g_nalloc_sites + 1, 16);
    g_alloc_sites[g_nalloc_sites++] = st;
  }
  /* `[]` on a Class value builds an Array or Hash subclass without its initialize (emit_class_value_aref) */
  if (c->has_arysub) {
    for (int u = an_calls_named_first(c, "[]"); u >= 0; u = an_calls_named_next(u)) {
      if (!nt_name_is(nt, u, SYM_AREF)) continue;
      int cv = cplan_cv_ctor(c, u) == CVC_AREF;
      AllocSite st = { u, -1, -1, 0, 1, NULL, NULL, -1, -1, 0 };
      int hit = 0;
      st.own = sp_xcalloc((size_t)(mn > 0 ? mn : 1), 1);
      for (int j = 0; j < mn; j++) if (cv ? cplan_cv_ctor_builds(c, u, j) : cplan_boxed_aref_builds(c, u, j)) st.own[j] = hit = 1;
      if (!hit) { free(st.own); continue; }
      SP_VEC_ENSURE(g_alloc_sites, cap, g_nalloc_sites + 1, 16);
      g_alloc_sites[g_nalloc_sites++] = st;
    }
  }
  /* String subclass +@, -@, dedup and encode create a fresh instance via
     sp_X__dup modes 4 and 5, bypassing initialize. */
  if (c->has_arysub) {
    NT_FOREACH_KIND(nt, NK_CallNode, u) {
      const char *nm = nt_str(nt, u, "name");
      if (!nm || !(is_unary_plus(nm) || is_unary_minus(nm) || sp_streq(nm, "dedup") || sp_streq(nm, "encode"))) continue;
      int r = nt_ref(nt, u, "receiver");
      if (r < 0) continue;
      TyKind rt = infer_type(c, r);
      int cid = -1;
      if (ty_is_object(rt)) {
        cid = ty_object_class(rt);
        if (!comp_ary_is_str(c, cid)) continue;
      }
      else if (rt != TY_POLY && rt != TY_UNKNOWN) continue;
      AllocSite st = { u, -1, cid, 0, 1, NULL, NULL, -1, -1, 0 };
      if (cid < 0) {
        int hit = 0;
        st.own = sp_xcalloc((size_t)(mn > 0 ? mn : 1), 1);
        for (int j = 0; j < mn; j++)
          if (comp_ary_is_str(c, j)) { st.own[j] = 1; hit = 1; }
        if (!hit) { free(st.own); continue; }
      }
      SP_VEC_ENSURE(g_alloc_sites, cap, g_nalloc_sites + 1, 16);
      g_alloc_sites[g_nalloc_sites++] = st;
    }
  }
  if (!g_nalloc_sites) return;
  /* what can run a via's def past lookup (allocated_without) */
  int *site_by_node = sp_xcalloc((size_t)nt->count, sizeof *site_by_node);
  for (int q = 0; q < g_nalloc_sites; q++) {
    site_by_node[g_alloc_sites[q].node] = q + 1;
    if (g_alloc_sites[q].via && alloc_nvia_names < 64) alloc_via_names[alloc_nvia_names++] = g_alloc_sites[q].via;
  }
  if (alloc_nvia_names) {
    NT_FOREACH_KIND(nt, NK_CallNode, u) {
      const char *nm = nt_str(nt, u, "name");
      if (nm && (sp_streq(nm, "instance_method") || sp_streq(nm, "public_instance_method") || sp_streq(nm, "bind") ||
                 sp_streq(nm, "bind_call") || sp_streq(nm, "super_method"))) g_alloc_via_loose = 1;
    }
    static const NodeKind lk[] = { NK_SymbolNode, NK_StringNode };
    for (int q = 0; q < 2 && !g_alloc_via_loose; q++) NT_FOREACH_KIND(nt, lk[q], y) {
      const char *v = nt_str(nt, y, q == 0 ? "value" : "content");
      for (int i = 0; v && i < alloc_nvia_names; i++) if (sp_streq(v, alloc_via_names[i])) g_alloc_via_loose = 1;
    }
  }
  NT_FOREACH_KIND(nt, NK_DefNode, u) {
    const char *nm = nt_str(nt, u, "name");
    if (nm && sp_streq(nm, "instance_variable_set")) g_alloc_ivset_own = 1;
  }
  {
    static const NodeKind ik[] = { NK_SymbolNode, NK_StringNode };
    for (int q = 0; q < 2 && !g_alloc_ivset_own; q++) NT_FOREACH_KIND(nt, ik[q], y) {
      const char *v = nt_str(nt, y, q == 0 ? "value" : "content");
      if (v && sp_streq(v, "instance_variable_set")) g_alloc_ivset_own = 1;
    }
  }
  /* `o = allocate` and, next, a call on o */
  NT_FOREACH_KIND(nt, NK_StatementsNode, sn) {
    int n = 0; const int *b = nt_arr(nt, sn, "body", &n);
    for (int i = 0; i + 1 < n; i++) {
      if (nt_kind(nt, b[i]) != NK_LocalVariableWriteNode) continue;
      int v = nt_ref(nt, b[i], "value"), nx = b[i + 1];
      const char *ln = nt_str(nt, b[i], "name");
      int nr = nt_kind(nt, nx) == NK_CallNode ? nt_ref(nt, nx, "receiver") : -1;
      if (!ln || nt_kind(nt, nr) != NK_LocalVariableReadNode || !sp_streq(nt_str(nt, nr, "name"), ln) ||
          nt_ref(nt, nx, "block") >= 0) continue;
      int site = v >= 0 ? site_by_node[v] : 0;
      if (site) {
        AllocSite *st = &g_alloc_sites[site - 1];
        st->next = nx; st->stmts = sn; st->at = i + 1;
      }
    }
  }
  free(site_by_node);
}

/* Is expression `n` one whose evaluation runs no code of the program's and
   reads no ivar: a literal, `self`, a local, a constant, or an Array or
   parenthesized sequence of those (no call, operator, yield, super,
   interpolation, splat or Hash, whose keys run #hash) */
static int alloc_pure_expr(const NodeTable *nt, int n, const char *allocated, int depth) {
  if (n < 0 || depth > 32) return 0;
  NodeKind k = nt_kind(nt, n);
  if (nt_is_simple_literal_kind(k) || k == NK_RationalNode || k == NK_ImaginaryNode || k == NK_SelfNode)
    return 1;
  switch (k) {
    case NK_LocalVariableReadNode:
      return !allocated || !sp_streq(nt_str(nt, n, "name"), allocated);
    case NK_ConstantReadNode:
      return !allocated;  /* argument lookup can raise before the write */
    case NK_ArrayNode: case NK_StatementsNode: {
      int m = 0; const int *el = nt_arr(nt, n, nt_kind(nt, n) == NK_ArrayNode ? "elements" : "body", &m);
      for (int i = 0; i < m; i++) if (!alloc_pure_expr(nt, el[i], allocated, depth + 1)) return 0;
      return 1;
    }
    case NK_ParenthesesNode:
      return alloc_pure_expr(nt, nt_ref(nt, n, "body"), allocated, depth + 1);
    default:
      return 0;
  }
}
/* Does the straight-line prefix of statements at `n` write ivn: 1 at a
   plain `@x = <pure>` of ivn, 0 to go on past one of another ivar, -1 at
   the first statement of any other kind (a call, a branch, a return, a
   raise, a super, a begin, a block), where the proof stops */
static int alloc_prefix_writes(const NodeTable *nt, int n, const char *ivn, int depth) {
  if (n < 0 || depth > 32) return -1;
  NodeKind nk = nt_kind(nt, n);
  if (nk == NK_StatementsNode || nk == NK_ParenthesesNode) {
    int b = nk == NK_StatementsNode ? n : nt_ref(nt, n, "body");
    if (b < 0) return 0;
    if (nt_kind(nt, b) != NK_StatementsNode) return alloc_prefix_writes(nt, b, ivn, depth + 1);
    int m = 0; const int *st = nt_arr(nt, b, "body", &m);
    for (int i = 0; i < m; i++) {
      int r = alloc_prefix_writes(nt, st[i], ivn, depth + 1);
      if (r != 0) return r;
    }
    return 0;
  }
  if (nk != NK_InstanceVariableWriteNode) return -1;
  /* `@a = @b = v` writes each, after v */
  int x = n, hit = 0;
  for (; x >= 0 && nt_kind(nt, x) == NK_InstanceVariableWriteNode; x = nt_ref(nt, x, "value")) {
    const char *wn = nt_str(nt, x, "name");
    if (wn && sp_streq(wn, ivn)) hit = 1;
  }
  if (!alloc_pure_expr(nt, x, NULL, 0)) return -1;
  return hit ? 1 : 0;
}
/* Does every default an omitted argument of def `dn` may run evaluate
   without code of the program's or an ivar read (alloc_pure_expr)? */
static int alloc_defaults_pure(const NodeTable *nt, int dn) {
  int pn = dn >= 0 ? nt_ref(nt, dn, "parameters") : -1;
  if (pn < 0) return 1;
  static const char *const lists[] = { "optionals", "keywords" };
  for (int l = 0; l < 2; l++) {
    int m = 0; const int *ps = nt_arr(nt, pn, lists[l], &m);
    for (int i = 0; i < m; i++) {
      int v = nt_ref(nt, ps[i], "value");
      if (v >= 0 && !alloc_pure_expr(nt, v, NULL, 0)) return 0;
    }
  }
  return 1;
}

/* Can retaining a definition add a call to another body, including
   through an omitted argument? Use the same proof as for fresh objects. */
int an_def_value_only(const NodeTable *nt, int def) {
  int body = nt_ref(nt, def, "body");
  return alloc_defaults_pure(nt, def) && (body < 0 || alloc_pure_expr(nt, body, NULL, 0));
}

/* Does the call `nx` on an object of class k just allocated set ivn before
   anything can read it: a send of :initialize whose initialize does, or a
   method of k's whose body starts with a straight line of plain ivar
   writes (alloc_prefix_writes) that writes it, with defaults that run no
   code and arguments that evaluate without raising or reading the object. Anything else leaves ivn unproven, and so nilable. */
static int alloc_next_writes(Compiler *c, int nx, int k, const char *ivn) {
  const NodeTable *nt = c->nt;
  if (nx < 0) return 0;
  const char *nm = nt_str(nt, nx, "name");
  int an = 0; const int *av = nt_call_args(nt, nx, &an);
  if (!nm) return 0;
  if (sp_streq(nm, "send") || sp_streq(nm, "__send__")) {
    if (an < 1 || nt_kind(nt, av[0]) != NK_SymbolNode || !nt_str(nt, av[0], "value") ||
        !sp_streq(nt_str(nt, av[0], "value"), "initialize")) return 0;
    nm = "initialize";
  }
  int rv = nt_ref(nt, nx, "receiver");
  const char *ln = rv >= 0 ? nt_str(nt, rv, "name") : NULL;
  if (!ln || nt_ref(nt, nx, "block") >= 0) return 0;
  for (int j = 0; av && j < an; j++) if (!alloc_pure_expr(nt, av[j], ln, 0)) return 0;
  MethodLookup ml = { .def_class = -1 };
  int mi = call_target(c, nx, k, nm, 0, &ml);
  if (mi < 0 || c->scopes[mi].is_cmethod || c->scopes[mi].body < 0) return 0;
  if (!alloc_defaults_pure(nt, c->scopes[mi].def_node)) return 0;
  return alloc_prefix_writes(nt, c->scopes[mi].body, ivn, 0) == 1;
}

/* Is class j under class k (k itself excluded)? */
static int alloc_class_under(Compiler *c, int j, int k) {
  if (j < 0 || j >= c->nclasses || j == k) return 0;
  for (int p = c->classes[j].parent, hop = 0; p >= 0 && p < c->nclasses && hop < 64; p = c->classes[p].parent, hop++) {
    if (p == k) return 1;
    if (p == c->classes[p].parent) break;
  }
  return 0;
}
/* Is there a super under def `dn` (outside a nested def or class)? */
static int alloc_def_supers(const NodeTable *nt, int n, int depth) {
  if (n < 0 || depth > 400) return 0;
  NodeKind k = nt_kind(nt, n);
  if (nt_is_super_kind(k)) return 1;
  if (depth > 0 && nt_is_class_mod_def_kind(k)) return 0;
  int ch;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); ) if (alloc_def_supers(nt, ch, depth + 1)) return 1;
  return 0;
}

/* May an object of class k come out of an `allocate` with ivn unset: one
   that runs no initialize, and whose next statement does not set it. */
/* Does the run of statements after a site's `o = allocate` set ivn before
   anything can read it: a straight line of `o.instance_variable_set(:@x, v)`
   (Kernel#instance_variable_set, in a program with no def or alias of the
   name, g_alloc_ivset_own; a Symbol name, and v as an argument of the next
   call, alloc_pure_expr) whose name is ivn, or else the first other
   statement as alloc_next_writes takes it. */
static int alloc_run_writes(Compiler *c, const AllocSite *st, int k, const char *ivn) {
  const NodeTable *nt = c->nt;
  int n = 0; const int *b = st->stmts >= 0 ? nt_arr(nt, st->stmts, "body", &n) : NULL;
  int ln_w = b && st->at > 0 ? b[st->at - 1] : -1;
  const char *ln = ln_w >= 0 ? nt_str(nt, ln_w, "name") : NULL;
  int i = st->at;
  for (; b && ln && !g_alloc_ivset_own && i < n; i++) {
    int x = b[i];
    if (nt_kind(nt, x) != NK_CallNode || nt_ref(nt, x, "block") >= 0) break;
    const char *nm = nt_str(nt, x, "name");
    int rv = nt_ref(nt, x, "receiver");
    if (!nm || !sp_streq(nm, "instance_variable_set") || nt_kind(nt, rv) != NK_LocalVariableReadNode ||
        !sp_streq(nt_str(nt, rv, "name"), ln)) break;
    int an = 0; const int *av = nt_call_args(nt, x, &an);
    if (an != 2 || nt_kind(nt, av[0]) != NK_SymbolNode || !ivar_name_ok(nt_str(nt, av[0], "value"))) break;
    if (!alloc_pure_expr(nt, av[1], ln, 0)) break;
    if (sp_streq(nt_str(nt, av[0], "value"), ivn)) return 1;
  }
  if (!b || !ln || i >= n) return 0;
  if (i == st->at) return alloc_next_writes(c, st->next, k, ivn);
  int x = b[i], rv = nt_kind(nt, x) == NK_CallNode ? nt_ref(nt, x, "receiver") : -1;
  if (nt_kind(nt, rv) != NK_LocalVariableReadNode || !sp_streq(nt_str(nt, rv, "name"), ln)) return 0;
  return alloc_next_writes(c, x, k, ivn);
}

int allocated_without(Compiler *c, int k, const char *ivn) {
  alloc_sites_build(c);
  if (!g_nalloc_sites || k < 0 || k >= c->nclasses) return 0;
  int ndesc = 0;
  const int *desc = comp_descendants(c, k, &ndesc);
  for (int q = 0; q < g_nalloc_sites; q++) {
    const AllocSite *st = &g_alloc_sites[q];
    /* The receiver of the write is the allocated class, including when
       the slot is read through a method inherited from k. */
    for (int i = -1; i < ndesc; i++) {
      int cls = i < 0 ? k : desc[i];
      if (!st->any && !(st->own && st->own[cls]) &&
          !(st->below >= 0 && (cls == st->below || alloc_class_under(c, cls, st->below)))) continue;
      if (!st->super && cplan_own_allocate(c, st->node, cls)) continue;
      if (st->via && !g_alloc_via_loose) {
        int vm = call_target(c, -1, cls, st->via, 0, NULL);
        if (vm < 0 || (c->scopes[vm].def_node != st->via_def &&
                       !alloc_def_supers(c->nt, c->scopes[vm].def_node, 0))) continue;
      }
      if (!alloc_run_writes(c, st, cls, ivn)) return 1;
    }
  }
  return 0;
}

/* An object of class k has ivn set once it is made: every initialize its
   `new` may run writes it, and no `allocate` makes one past them (an
   allocated object reads nil there until a write). */
int ivar_assigned_in_initialize(Compiler *c, int k, const char *ivn) {
  if (ivn && k >= 0 && k < c->nclasses && c->classes[k].never_made) return 1;   /* (no object of it lacks one) */
  return ivn && iai_written(c, k, ivn) && !allocated_without(c, k, ivn);
}

static unsigned iai_memo_hash(int k, const char *ivn) {
  unsigned h = (unsigned)k * 2654435761u;
  for (const char *p = ivn; *p; p++) h = (h ^ (unsigned char)*p) * 16777619u;
  return h;
}

static int iai_written(Compiler *c, int k, const char *ivn) {
  if (!ivn) return 0;
  AnMainCaches *am = an_main_get(c);
  if (am->iai_memo.ncls != c->nclasses || am->iai_memo.nsc != c->nscopes) {
    iai_memo_free(am);
    am->iai_memo.ncls = c->nclasses; am->iai_memo.nsc = c->nscopes;
  }
  unsigned h = iai_memo_hash(k, ivn);
  if (am->iai_memo.cap) {
    for (unsigned i = h & (unsigned)(am->iai_memo.cap - 1); am->iai_memo.tab[i].ivn; i = (i + 1) & (unsigned)(am->iai_memo.cap - 1))
      if (am->iai_memo.tab[i].k == k && strcmp(am->iai_memo.tab[i].ivn, ivn) == 0) return am->iai_memo.tab[i].v;
  }
  /* every initialize a `new` of k may run writes it (the table's first, as
     its class finds it; a version as the class it is a method of) */
  MethodLookup iml = { .def_class = -1 };
  int ms[VER_MAX_ARMS], whole, n = cplan_new_initializers(c, k, ms, VER_MAX_ARMS, &whole), v = n > 0 && whole;
  if (n > 0) cplan_hook_target(c, -1, k, "initialize", &iml);
  int defcls = iml.def_class;
  for (int i = 0; i < n && v; i++)
    v = ivs_body_writes(c, k, i ? c->scopes[ms[i]].class_id : defcls, c->scopes[ms[i]].body, ivn, 0) == 1;
  if (am->iai_memo.used * 2 >= am->iai_memo.cap) {
    int ncap = am->iai_memo.cap ? am->iai_memo.cap * 2 : 256;
    IaiMemoSlot *nt2 = sp_xcalloc((size_t)ncap, sizeof *nt2);
    for (int i = 0; i < am->iai_memo.cap; i++) if (am->iai_memo.tab[i].ivn) {
      unsigned hh = iai_memo_hash(am->iai_memo.tab[i].k, am->iai_memo.tab[i].ivn);
      unsigned j = hh & (unsigned)(ncap - 1);
      while (nt2[j].ivn) j = (j + 1) & (unsigned)(ncap - 1);
      nt2[j] = am->iai_memo.tab[i];
    }
    free(am->iai_memo.tab); am->iai_memo.tab = nt2; am->iai_memo.cap = ncap;
  }
  unsigned i = h & (unsigned)(am->iai_memo.cap - 1);
  while (am->iai_memo.tab[i].ivn) i = (i + 1) & (unsigned)(am->iai_memo.cap - 1);
  am->iai_memo.tab[i].k = k; am->iai_memo.tab[i].ivn = sp_xstrdup(ivn); am->iai_memo.tab[i].v = v;
  am->iai_memo.used++;
  return v;
}

/* An argument whose boxing must allow nil though its typed reads need no
   nil check: an int ivar read nothing has to assign first, or a parameter
   already bound from one. */
int box_nullable_arg(Compiler *c, int v) {
  return repr_box_nullable_arg(c, v);   /* repr.c */
}

/* The class variable a read or write of `@@x` names in the class it is
   looked up from (holder_cvar_class): the cref's, else Toplevel. -1 when
   there is none. */
static int cvar_slot(Compiler *c, int id, ClassInfo **cio) {
  const char *nm = nt_str(c->nt, id, "name");
  int cid = comp_scope_of(c, id) ? holder_cvar_class(c, id, holder_cbody(c, id)) : -1;
  if (cid < 0 || cid >= c->nclasses || !nm) return -1;
  *cio = &c->classes[cid];
  return comp_cvar_index(*cio, nm);
}

/* The member slot `name` names on class cid's Struct or Data, which its
   generated constructor and accessors read and write rather than an ivar
   node or an attr_reader: -1 when the chain has no such member. */
static int struct_member_slot(Compiler *c, int cid, const char *name, ClassInfo **out) {
  if (!name) return -1;
  for (; cid >= 0 && cid < c->nclasses; cid = c->classes[cid].parent) {
    if (!c->classes[cid].is_struct) continue;
    int iv = comp_attr_ivar_index(&c->classes[cid], name);
    if (iv >= 0) { *out = &c->classes[cid]; return iv; }
  }
  return -1;
}

/* Nil narrowing: flow-sensitive non-nil facts for single reads.

   A local is typed once for its whole life, so one nil written to it anywhere
   makes LocalVar.nullable_int 1, and every read of it then pays the nil
   flag's test, its `_or_nil` boxing, its arm in a type test -- and hands the
   mark on to every local, parameter and block parameter it is copied into.
   This pass proves single READS non-nil, and nullable_int_value answers 0 for
   them, so every consumer of that question follows.

   The facts come from:
   - a guard on the variable itself: `if x`, `x.nil?` and `x == nil` in their
     false arm, `!`, `x && ...`, `x.nil? || ...`, `return/next/break/raise ...
     if x.nil?`;
   - a write: `x = v` with v non-nil, `x op= v` (the arithmetic raised on nil),
     `x ||= v` with v non-nil;
   - an operator that raised on nil: after `x < y` or `x + y` on an Integer
     or Float, x and y (nn_operands_nonnil);
   - a flag set together with the variable's non-nil writes (`found = true`
     beside `lo = x`, every nil written to lo beside `found = false`): under
     `if found`, lo is non-nil (nn_corr);
   - an index read `a[i]` inside `while i < a.size` with i >= 0 (or
     `while i < n` after `n = a.size`), or in the block of Integer's own
     `a.size.times { |i| }` (`n.times` after `n = a.size`; nn_times_block),
     of an Integer or Float array no nil can be in at run time (the static
     nil mark, elem_nil_reach_expr). A builtin that can only grow an array
     (nn_growth_call) keeps the bound. In a program with a trap handler or
     a finalizer, which can run at a loop's poll, a loop's entry keeps no
     bound (nn_polls_run_code): only a read its pass tests before it is.

   The walk follows statement lists in evaluation order (Spinel has no CFG):
   a condition yields the facts of its truthy and its falsy arm, and arms meet
   by intersection; `return`/`next`/`break`/`raise` make the rest of a list
   unreachable; a loop first drops what its body writes, so its entry facts
   hold throughout it; a block or lambda body starts with none, except
   Integer's own times, whose block is such a loop (nn_times_block). A call drops
   the facts a closure it may run can break (nn_exposed), and so does a node
   that runs a method of the program's without naming it (nn_runs_unnamed)
   or sends by its shape (nn_shape_send). Anything the walk does not follow
   keeps no facts inside and replays its kills outside. */

#define NN_MAXF 24
#define NN_MAXR 6

/* `i < a.size`: i a local, a an array slot (nn_slot_of) */
typedef struct { LocalVar *i; int slot; } NNRel;
/* `n = a.size`: n is no more than the length of the array in slot, while
   neither is written and no call that can shrink an array has run (a
   growth-only builtin keeps it: nn_growth_call) */
typedef struct { LocalVar *n; int slot; } NNLen;
/* `lo <= hi` between two Integer locals (from `lo <= hi`, `lo < hi`, their
   mirrored forms, or the falsy arm of the converse): hi - lo >= 0 while
   neither is written */
typedef struct { LocalVar *lo, *hi; } NNLe;
typedef struct {
  int bot;                 /* unreachable: every fact holds */
  int n; LocalVar *v[NN_MAXF];         /* locals known non-nil */
  int nn; LocalVar *nonneg[NN_MAXF];   /* integer locals known >= 0 */
  int nr; NNRel r[NN_MAXR];
  int nl; NNLen len[NN_MAXR];         /* `n = a.size` locals */
  int nle; NNLe le[NN_MAXR];          /* `lo <= hi` Integer locals */
  int ni; int iv[NN_MAXF];             /* self's ivars (nn_ivar) known non-nil */
} NNF;

static Compiler *nn_c;
/* per node, the answers the walk recorded (one byte, a bit each) */
enum {
  NNB_NONNIL = 1,   /* a local or ivar read proven non-nil */
  NNB_INB    = 2,   /* an `a[i]` proven to read an element */
  NNB_IVWOK  = 4,   /* an `@x = v` of a non-nil v where @x was non-nil */
  NNB_SIGN   = 8    /* a local read known >= 0, or a `hi - lo` of ordered locals (an_int_nonneg) */
};
static unsigned char *nn_flags;
static int *nn_cand;               /* per node: an in-bounds `a[i]`, slot + 1 */
static uint32_t *nn_frame_gen;     /* per frame root: nn_part_gen when computed lazily */
static int *nn_fcand; static int nn_nfcand, nn_cfcand;
static int nn_cap;
static int nn_ready;               /* the bitmaps describe the current state */
static int nn_busy;                /* the facts are being recomputed */
static int nn_inferring;           /* recomputed during type inference */
static unsigned nn_epoch = 1, nn_done_epoch;
static uint32_t nn_part_gen = 1;
static unsigned nn_part_epoch;
static const Compiler *nn_part_c;
static const NodeTable *nn_part_nt;
static int nn_part_count = -1;
static unsigned nn_part_ver;
static unsigned long nn_part_edits;

static void nn_compute_now(Compiler *c, int reuse);
static int nn_ensure_node(int id);
static void nn_mark(int id, unsigned char bit) { nn_flags[id] |= bit; }

/* The two questions the rest of the compiler asks of the facts. Each fact
   used is a decision (src/decide.c), keyed by the read's position and, for a
   local, the name it was written with: a refused one leaves the read as
   possibly nil, which is what it was before the fact was proven. */
static int nn_marked(int id, unsigned char bit) {
  return id >= 0 && nn_ensure_node(id) && id < nn_cap && (nn_flags[id] & bit);
}
static int nn_read_nonnil(Compiler *c, int id) {
  if (!nn_marked(id, NNB_NONNIL)) return 0;
  if (!g_decide_on) return 1;
  return decide_node(c->nt, id, "nn-read", nt_wname(c->nt, id));
}
static int nn_index_inbounds(Compiler *c, int id) {
  return nn_marked(id, NNB_INB) && decide_node(c->nt, id, "nn-inb", NULL);
}
/* `a[i]` on an array of pointers that the facts show reads within it: an
   element, never the nil past the end (whether the element itself can be
   nil is the nil fact's NFW_ELEM_NIL, asked apart) */
int an_elem_read_in_bounds(Compiler *c, int id) {
  return id >= 0 && nn_ensure_node(id) && id < nn_cap && nn_cand[id] &&
         ty_is_ptr_array(comp_ntype(c, nt_ref(c->nt, id, "receiver"))) &&
         decide_node(c->nt, id, "nn-inb-ptr", NULL);
}
/* An ivar read after a use that raised on its nil, with no write of it and
   no call that could make one between (nn_visit): its nil was tested */
static int nn_ivar_read_nonnil(Compiler *c, int id) {
  return nn_marked(id, NNB_NONNIL) && decide_node(c->nt, id, "nn-ivread", nt_str(c->nt, id, "name"));
}
/* `@x = v`: v is non-nil and so was @x, so its nil byte is already clear */
int nn_ivar_write_keeps_clear(Compiler *c, int id) {
  return nn_marked(id, NNB_IVWOK) && decide_node(c->nt, id, "nn-ivwok", nt_str(c->nt, id, "name"));
}
/* nullable_int_value as the slot's own marks answer it, without the facts:
   what the variable can hold anywhere, rather than at this read. */
int nullable_int_value_raw(Compiler *c, int id) {
  int sv = nn_busy; nn_busy = 1;
  int r = nullable_int_value(c, id);
  nn_busy = sv;
  return r;
}

/* ---- per-variable summary ---- */
typedef struct {
  LocalVar *lv;
  int owner;        /* outermost context it occurs in: a block node, or -1 */
  int owner_set;
  int *w; int nw, cw;   /* the writes that can leave it nil */
  int *occ; int nocc, cocc;   /* every node naming it */
  int bad_flag;     /* as a flag: a write other than `= true` / `= false` */
  int has_true;     /* as a flag: some `= true` */
  int param;        /* a method or block parameter */
  int iter_index;   /* a block parameter an index iterator binds (nn_iter_index) */
  LocalVar **corr; int ncorr, ccorr;  /* as a flag: the locals it vouches for */
  int cache_ctx, cache_val;
  int allw_ctx;     /* the one context every write is in, or -2 */
  int allw_set;
} NNVar;
static NNVar *nn_vars; static int nn_nvars, nn_cvars;
static int *nn_vhash; static int nn_vhcap;

/* ivar slots, by name across every class: a block run by instance_exec, or a
   method a subclass inherits, reads the name on another class's object */
typedef struct { const char *name; } NNIvar;
static NNIvar *nn_ivars; static int nn_nivars, nn_civars;
static int *nn_ihash; static int nn_ihcap;

/* per node, from the pre-walk */
static int *nn_par;        /* parent node, or -1 */
static int *nn_ctx;        /* innermost block/lambda node, -1 for the frame */
static int *nn_seq;        /* visit order */
static int *nn_send;       /* last seq inside the node */
static int *nn_ctxpar;     /* (block nodes) the enclosing context */
static int *nn_ctxdep;     /* (block nodes) nesting depth */
static int *nn_stlist;     /* (statements) the StatementsNode holding it */
static int *nn_stidx;      /* (statements) its index there */
static int *nn_loopout;    /* outermost loop around the node in its own context */
static unsigned char *nn_retry;  /* (a block, or a frame's root) a retry or redo in it */
static int *nn_frame;      /* the root of the frame the node is in */
static int nn_cur_frame;
static unsigned char *nn_jump;   /* (blocks) a next or break of its own; (loops) a redo */
static unsigned char *nn_defbody;  /* a method's body: 1, initialize's: 2 */
static const char **nn_attrs; static int nn_nattrs, nn_cattrs;   /* names attr_* hands out */
static int nn_seqc;
static int nn_no_ivar_slots;     /* reflection or a reopened Array: no ivar is nil-free */
static int nn_unmarked;          /* asked before the nil marks (widen_nil_keyed_stores) */
/* ... with the parameters known non-nil at each bare super, which reads them unseen */
typedef struct { int su; LocalVar *lv; } NNZsuper;
static NNZsuper *nn_zs; static int nn_nzs, nn_czs;
static int nn_no_ivar_facts;     /* ... or code that can run between two statements: no ivar fact */
static int nn_polls_run_code;    /* a trap handler or a finalizer can run at a poll: a loop keeps no i < a.size */
static int nn_hash_procs;        /* a Hash may hold a default proc (Hash.new with a block, default_proc=) */
static int nn_no_local_slots;    /* binding's local_variable_set, or a reopened Array */
static int nn_numeric_reopened;  /* a class a number's or nil's operator may come from is reopened */
static int nn_operators_open;    /* ... and may answer an operator nn_used or nn_operands_nonnil reads (nn_operators_answered), or the record holds no class of it */
static unsigned nn_user_named;   /* bits of nn_named[] the program defines a method for */

static LocalVar *nn_local_of(Compiler *c, int id) {
  const char *nm = nt_str(c->nt, id, "name");
  Scope *s = nm ? comp_scope_of(c, id) : NULL;
  return s ? scope_local(s, nm) : NULL;
}

static int nn_var(LocalVar *lv) {
  if (!lv) return -1;
  if (nn_nvars * 2 >= nn_vhcap) {
    int ncap = nn_vhcap ? nn_vhcap * 2 : 256;
    int *nh = sp_xmalloc(sizeof(int) * (size_t)ncap);
    for (int k = 0; k < ncap; k++) nh[k] = -1;
    for (int k = 0; k < nn_nvars; k++) {
      unsigned h = (unsigned)(((uintptr_t)nn_vars[k].lv >> 4) * 2654435761u) & (unsigned)(ncap - 1);
      while (nh[h] >= 0) h = (h + 1) & (unsigned)(ncap - 1);
      nh[h] = k;
    }
    free(nn_vhash); nn_vhash = nh; nn_vhcap = ncap;
  }
  unsigned h = (unsigned)(((uintptr_t)lv >> 4) * 2654435761u) & (unsigned)(nn_vhcap - 1);
  while (nn_vhash[h] >= 0) {
    if (nn_vars[nn_vhash[h]].lv == lv) return nn_vhash[h];
    h = (h + 1) & (unsigned)(nn_vhcap - 1);
  }
  SP_VEC_ENSURE(nn_vars, nn_cvars, nn_nvars + 1, 128);
  NNVar *v = &nn_vars[nn_nvars];
  memset(v, 0, sizeof *v);
  v->lv = lv; v->owner = -1; v->cache_ctx = -3; v->allw_ctx = -2;
  nn_vhash[h] = nn_nvars;
  return nn_nvars++;
}

static unsigned nn_strhash(const char *p) { return sp_strhash(p); }
static int nn_ivar(const char *name) {
  if (!name) return -1;
  if (nn_nivars * 2 >= nn_ihcap) {
    int ncap = nn_ihcap ? nn_ihcap * 2 : 64;
    int *nh = sp_xmalloc(sizeof(int) * (size_t)ncap);
    for (int k = 0; k < ncap; k++) nh[k] = -1;
    for (int k = 0; k < nn_nivars; k++) {
      unsigned h = nn_strhash(nn_ivars[k].name) & (unsigned)(ncap - 1);
      while (nh[h] >= 0) h = (h + 1) & (unsigned)(ncap - 1);
      nh[h] = k;
    }
    free(nn_ihash); nn_ihash = nh; nn_ihcap = ncap;
  }
  unsigned h = nn_strhash(name) & (unsigned)(nn_ihcap - 1);
  while (nn_ihash[h] >= 0) {
    if (sp_streq(nn_ivars[nn_ihash[h]].name, name)) return nn_ihash[h];
    h = (h + 1) & (unsigned)(nn_ihcap - 1);
  }
  nn_ihash[h] = nn_nivars;
  SP_VEC_ENSURE(nn_ivars, nn_civars, nn_nivars + 1, 32);
  memset(&nn_ivars[nn_nivars], 0, sizeof(NNIvar));
  nn_ivars[nn_nivars].name = name;
  return nn_nivars++;
}

static void nn_push(int **a, int *n, int *cap, int x) {
  SP_VEC_ENSURE(*a, *cap, *n + 1, 4);
  (*a)[(*n)++] = x;
}

/* An array slot an index read can name: a local (2k) or an ivar (2k + 1). */
static int nn_slot_of(Compiler *c, int id) {
  if (id < 0) return -1;
  NodeKind k = nt_kind(c->nt, id);
  if (k == NK_LocalVariableReadNode) { int v = nn_var(nn_local_of(c, id)); return v < 0 ? -1 : 2 * v; }
  if (k == NK_InstanceVariableReadNode) { int v = nn_ivar(nt_str(c->nt, id, "name")); return v < 0 ? -1 : 2 * v + 1; }
  return -1;
}

static int nn_lca(int a, int b) {
  while (a != b) {
    int da = a >= 0 ? nn_ctxdep[a] : 0, db = b >= 0 ? nn_ctxdep[b] : 0;
    if (da >= db) a = a >= 0 ? nn_ctxpar[a] : -1;
    else b = b >= 0 ? nn_ctxpar[b] : -1;
  }
  return a;
}

static void nn_occur(Compiler *c, int id, int ctx) {
  int k = nn_var(nn_local_of(c, id));
  if (k < 0) return;
  NNVar *v = &nn_vars[k];
  if (!v->owner_set) { v->owner = ctx; v->owner_set = 1; }
  else v->owner = nn_lca(v->owner, ctx);
  nn_push(&v->occ, &v->nocc, &v->cocc, id);
}

static int nn_is_loop(NodeKind k) { return nt_is_loop_kind(k); }
static int nn_is_local_node(NodeKind k) {
  return nt_is_lvar_kind(k);
}
static int nn_is_ivar_node(NodeKind k) {
  return k == NK_InstanceVariableReadNode || k == NK_InstanceVariableWriteNode ||
         k == NK_InstanceVariableOrWriteNode || k == NK_InstanceVariableAndWriteNode ||
         k == NK_InstanceVariableOperatorWriteNode || k == NK_InstanceVariableTargetNode;
}
static int nn_is_param_node(NodeKind k) {
  return k == NK_RequiredParameterNode || k == NK_OptionalParameterNode || k == NK_RestParameterNode ||
         k == NK_OptionalKeywordParameterNode || k == NK_KeywordRestParameterNode || k == NK_BlockParameterNode;
}

/* Pre-walk: parents, contexts, order, statement positions, loops, and every
   occurrence of each local and ivar. */
static void nn_pre(Compiler *c, int id, int par, int ctx, int loopout, int dep) {
  const NodeTable *nt = c->nt;
  if (id < 0 || id >= nn_cap) return;
  NodeKind k = nt_kind(nt, id);
  if (nt_is_scope_owner_kind(k)) return;
  nn_flags[id] = 0;
  nn_cand[id] = 0;
  nn_retry[id] = 0;
  nn_jump[id] = 0;
  nn_ctxpar[id] = -1;
  nn_ctxdep[id] = 0;
  nn_par[id] = par;
  nn_frame[id] = nn_cur_frame;
  nn_seq[id] = nn_seqc++;
  nn_send[id] = 0;
  nn_ctx[id] = ctx;
  nn_loopout[id] = loopout;
  if (par < 0 || nt_kind(nt, par) != NK_StatementsNode) { nn_stlist[id] = -1; nn_stidx[id] = 0; }
  int cctx = ctx, cloop = loopout, cdep = dep;
  if (nt_is_block_kind(k)) {
    nn_ctxpar[id] = ctx; nn_ctxdep[id] = dep + 1;
    cctx = id; cloop = -1; cdep = dep + 1;
  }
  else if (nn_is_loop(k) && loopout < 0) cloop = id;
  if (k == NK_RetryNode || k == NK_RedoNode) nn_retry[ctx >= 0 ? ctx : nn_cur_frame] = 1;
  if ((k == NK_NextNode || k == NK_BreakNode) && ctx >= 0) nn_jump[ctx] = 1;
  /* a redo runs again the body of the loop or block it is in */
  if (k == NK_RedoNode)
    for (int p = par; p >= 0; p = nn_par[p]) {
      NodeKind pk = nt_kind(nt, p);
      if (nt_is_while_or_until_kind(pk)) { nn_jump[p] = 1; break; }
      if (pk == NK_ForNode || pk == NK_BlockNode || pk == NK_LambdaNode) break;
    }
  if (nn_is_local_node(k)) nn_occur(c, id, ctx);
  if (nn_is_ivar_node(k)) (void)nn_ivar(nt_str(nt, id, "name"));
  if (nn_is_param_node(k)) {
    nn_occur(c, id, ctx);
    int kv = nn_var(nn_local_of(c, id));
    if (kv >= 0) nn_vars[kv].param = 1;
  }
  if (k == NK_StatementsNode) {
    int n = 0; const int *st = nt_arr(nt, id, "body", &n);
    for (int i = 0; i < n; i++) if (st[i] >= 0 && st[i] < nn_cap) { nn_stlist[st[i]] = id; nn_stidx[st[i]] = i; }
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, id); nt_child_next(nt, &_ci, &_ch); ) nn_pre(c, _ch, id, cctx, cloop, cdep); }
  nn_send[id] = nn_seqc - 1;
}

/* Is the write `w` of a variable owned by `owner` unable to run while
   context `ctx` is suspended in a call? */
static int nn_write_safe(int w, int owner, int ctx) {
  int wc = nn_ctx[w];
  /* in ctx itself: another activation of ctx has its own copy, and this one
     is busy in the call */
  if (wc == ctx) return owner == ctx;
  /* in an ancestor context that owns the variable: it must come before the
     block leading down to ctx is made, and no loop or retry may run it again
     while that block is alive (a stored proc, a Fiber) */
  int b = ctx;
  while (b >= 0 && nn_ctxpar[b] != wc) b = nn_ctxpar[b];
  if (b < 0 || owner != wc) return 0;
  if (nn_retry[wc >= 0 ? wc : nn_frame[w]]) return 0;
  if (nn_seq[w] >= nn_seq[b]) return 0;
  int lo = nn_loopout[w];
  if (lo >= 0 && nn_seq[b] >= nn_seq[lo] && nn_seq[b] <= nn_send[lo]) return 0;
  return 1;
}

/* Can a call made in context `ctx` leave variable k nil? */
static int nn_exposed(int k, int ctx) {
  NNVar *v = &nn_vars[k];
  if (v->cache_ctx == ctx) return v->cache_val;
  int ex = 0;
  for (int i = 0; i < v->nw && !ex; i++) if (!nn_write_safe(v->w[i], v->owner, ctx)) ex = 1;
  v->cache_ctx = ctx; v->cache_val = ex;
  return ex;
}

/* ---- facts ---- */
static int nn_has(const NNF *f, LocalVar *lv) {
  if (f->bot) return 1;
  for (int i = 0; i < f->n; i++) if (f->v[i] == lv) return 1;
  return 0;
}
static void nn_add(NNF *f, LocalVar *lv) {
  if (f->bot || !lv || nn_has(f, lv) || f->n == NN_MAXF) return;
  f->v[f->n++] = lv;
}
static int nn_hasnn(const NNF *f, LocalVar *lv) {
  if (f->bot) return 1;
  for (int i = 0; i < f->nn; i++) if (f->nonneg[i] == lv) return 1;
  return 0;
}
static void nn_addnn(NNF *f, LocalVar *lv) {
  if (f->bot || !lv || nn_hasnn(f, lv) || f->nn == NN_MAXF) return;
  f->nonneg[f->nn++] = lv;
}
static int nn_hasiv(const NNF *f, int iv) {
  if (f->bot) return 1;
  for (int i = 0; i < f->ni; i++) if (f->iv[i] == iv) return 1;
  return 0;
}
static void nn_addiv(NNF *f, int iv) {
  if (f->bot || iv < 0 || nn_no_ivar_facts || nn_hasiv(f, iv) || f->ni == NN_MAXF) return;
  f->iv[f->ni++] = iv;
}
static void nn_killiv(NNF *f, int iv) {
  if (f->bot) return;
  for (int i = 0; i < f->ni; i++) if (f->iv[i] == iv) { f->iv[i] = f->iv[--f->ni]; break; }
}
static void nn_kill_rel_slot(NNF *f, int slot) {
  for (int i = 0; i < f->nr; ) { if (f->r[i].slot == slot) f->r[i] = f->r[--f->nr]; else i++; }
  for (int i = 0; i < f->nl; ) { if (f->len[i].slot == slot) f->len[i] = f->len[--f->nl]; else i++; }
}
static void nn_kill(NNF *f, LocalVar *lv) {
  if (f->bot) return;
  for (int i = 0; i < f->n; i++) if (f->v[i] == lv) { f->v[i] = f->v[--f->n]; break; }
  for (int i = 0; i < f->nn; i++) if (f->nonneg[i] == lv) { f->nonneg[i] = f->nonneg[--f->nn]; break; }
  int k = nn_var(lv);
  for (int i = 0; i < f->nr; ) {
    if (f->r[i].i == lv || (k >= 0 && f->r[i].slot == 2 * k)) f->r[i] = f->r[--f->nr]; else i++;
  }
  for (int i = 0; i < f->nl; ) {
    if (f->len[i].n == lv || (k >= 0 && f->len[i].slot == 2 * k)) f->len[i] = f->len[--f->nl]; else i++;
  }
  for (int i = 0; i < f->nle; ) {
    if (f->le[i].lo == lv || f->le[i].hi == lv) f->le[i] = f->le[--f->nle]; else i++;
  }
}
static int nn_hasle(const NNF *f, LocalVar *lo, LocalVar *hi) {
  if (f->bot) return 1;
  for (int i = 0; i < f->nle; i++) if (f->le[i].lo == lo && f->le[i].hi == hi) return 1;
  return 0;
}
static void nn_addle(NNF *f, LocalVar *lo, LocalVar *hi) {
  if (f->bot || !lo || !hi || lo == hi || nn_hasle(f, lo, hi) || f->nle == NN_MAXR) return;
  f->le[f->nle].lo = lo; f->le[f->nle].hi = hi; f->nle++;
}
static void nn_meet(NNF *a, const NNF *b) {
  if (b->bot) return;
  if (a->bot) { *a = *b; return; }
  for (int i = 0; i < a->n; ) { if (!nn_has(b, a->v[i])) a->v[i] = a->v[--a->n]; else i++; }
  for (int i = 0; i < a->nn; ) { if (!nn_hasnn(b, a->nonneg[i])) a->nonneg[i] = a->nonneg[--a->nn]; else i++; }
  for (int i = 0; i < a->ni; ) { if (!nn_hasiv(b, a->iv[i])) a->iv[i] = a->iv[--a->ni]; else i++; }
  for (int i = 0; i < a->nr; ) {
    int keep = 0;
    for (int j = 0; j < b->nr; j++) if (b->r[j].i == a->r[i].i && b->r[j].slot == a->r[i].slot) keep = 1;
    if (!keep) a->r[i] = a->r[--a->nr]; else i++;
  }
  for (int i = 0; i < a->nl; ) {
    int keep = 0;
    for (int j = 0; j < b->nl; j++) if (b->len[j].n == a->len[i].n && b->len[j].slot == a->len[i].slot) keep = 1;
    if (!keep) a->len[i] = a->len[--a->nl]; else i++;
  }
  for (int i = 0; i < a->nle; ) {
    if (!nn_hasle(b, a->le[i].lo, a->le[i].hi)) a->le[i] = a->le[--a->nle]; else i++;
  }
}

/* The kill log the generic walk and the loop entry replay: a variable
   written (incr: by `+= <literal >= 0>`), an ivar slot written, or a call. */
enum { NN_LOG_VAR, NN_LOG_IVAR, NN_LOG_CALL };
typedef struct { int kind; LocalVar *lv; int slot; int incr; } NNLog;
static NNLog *nn_log; static int nn_nlog, nn_clog;
static int nn_dry;        /* a loop's dry walk: collect the kills, mark nothing */
static void nn_logpush(int kind, LocalVar *lv, int slot, int incr) {
  SP_VEC_ENSURE(nn_log, nn_clog, nn_nlog + 1, 256);
  nn_log[nn_nlog].kind = kind; nn_log[nn_nlog].lv = lv;
  nn_log[nn_nlog].slot = slot; nn_log[nn_nlog].incr = incr;
  nn_nlog++;
}

static void nn_call_kill(NNF *f, int ctx, int pure) {
  if (f->bot) return;
  for (int i = 0; i < f->n; ) {
    int k = nn_var(f->v[i]);
    if (k >= 0 && nn_exposed(k, ctx)) f->v[i] = f->v[--f->n]; else i++;
  }
  if (pure) return;
  /* the call may shrink an array, write a local through a closure, or run
     a method that writes one of self's ivars */
  f->nr = 0; f->nl = 0; f->ni = 0;
  for (int i = 0; i < f->nn; ) {
    int k = nn_var(f->nonneg[i]);
    if (k < 0 || nn_vars[k].allw_ctx != ctx || nn_vars[k].owner != ctx) f->nonneg[i] = f->nonneg[--f->nn]; else i++;
  }
  /* an ordered pair holds across the call by the same rule, for both locals */
  for (int i = 0; i < f->nle; ) {
    int a = nn_var(f->le[i].lo), b = nn_var(f->le[i].hi);
    if (a < 0 || b < 0 || nn_vars[a].allw_ctx != ctx || nn_vars[a].owner != ctx ||
        nn_vars[b].allw_ctx != ctx || nn_vars[b].owner != ctx) f->le[i] = f->le[--f->nle]; else i++;
  }
}

static void nn_write_kill(NNF *f, LocalVar *lv, int incr) {
  nn_kill(f, lv);
  nn_logpush(NN_LOG_VAR, lv, -1, incr);
}

/* A numeric slot, or during inference one not typed yet. */
static int nn_numeric(TyKind t) {
  return ty_is_int_or_float(t) || (nn_inferring && t == TY_UNKNOWN);
}
/* An Integer slot, or during inference one not typed yet. */
static int nn_int_ty(TyKind t) { return t == TY_INT || (nn_inferring && t == TY_UNKNOWN); }
static int nn_int_array(TyKind t) {
  return ty_is_num_array(t) || (nn_inferring && t == TY_UNKNOWN);
}
/* An array whose length the facts follow: a numeric one, or one of
   pointers (objects, rows), whose element read in range is an element
   rather than the nil past the end (an_elem_read_in_bounds) */
static int nn_len_array(TyKind t) {
  return nn_int_array(t) || ty_is_ptr_array(t);
}

static int nn_name_in(const char *nm, const char *const *set) {
  if (!nm) return 0;
  return str_in(nm, set);
}

static int nn_array_reopened;    /* the program reopens Array: its builtins may run its code */
/* Node `id` makes CRuby call a method of the program's that the program does
   not name there (an interpolation's to_s, a when's ===, the operator of an
   op-assign, coerce of a number operator's argument, a builtin's callback;
   ic_node_may_call_program): a call as far as the facts go. Before the
   reachability pass has read the names the program defines, any node may. */
static int nn_runs_unnamed(Compiler *c, int id) {
  return !c->ic || ic_node_may_call_program(c, id);
}
/* A core class value of type t whose methods are the builtin's: not an
   object of the program's, and its class not reopened */
static int nn_builtin_value(Compiler *c, TyKind t) {
  int core = core_of_type(t);
  if (t == TY_BOOL && (comp_core_class(c, CORE_TRUECLASS) >= 0 || comp_core_class(c, CORE_FALSECLASS) >= 0)) return 0;
  return cr_ty_builtin_value(c, t) && !nn_numeric_reopened && (core < 0 || comp_core_class(c, core) < 0);
}
/* Does test `id` (`!x`, `x.nil?`, `x == nil`, `x != nil`), which nn_cond
   reads for its facts rather than walking as a call, run a method of the
   program's: one of that name the program defines, on a receiver that may
   be its object? The nil facts the test gives still hold -- nil answers
   them with NilClass's own -- but the call may shrink an array. */
static int nn_test_runs_code(Compiler *c, int id) {
  const char *nm = nt_str(c->nt, id, "name");
  int recv = nt_ref(c->nt, id, "receiver");
  if (!nm || recv < 0) return 1;
  /* BasicObject#!= answers the receiver's ==, and Comparable#== its <=> */
  if (c->ic && !ic_defined(c, nm) && !(is_eq_or_ne(nm) && (ic_defined(c, "==") || ic_defined(c, "<=>")))) return 0;
  return !nn_builtin_value(c, comp_ntype(c, recv));
}
/* A send the node makes by its shape rather than as a call node: an index's
   or an attribute's op-assign, ||= or &&= runs [] / []= or the reader and the
   writer, and a Hash's [] its default proc. None that runs the program's
   code: `a[i] op= <number>` on a number array with an Integer index; an op-
   write or ||= on a Hash with no default proc in the program
   (nn_hash_procs) at a builtin key; an attribute's whose reader and writer
   are no methods of the program's (attr_accessor's). */
static int nn_shape_send(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, id);
  int recv = nt_ref(nt, id, "receiver");
  int v = nt_ref(nt, id, "value");
  TyKind rt = recv >= 0 ? comp_ntype(c, recv) : TY_UNKNOWN;
  int opw = k == NK_IndexOperatorWriteNode || k == NK_CallOperatorWriteNode;
  /* the operator of an op-write on numbers is the builtin's */
  #define NN_OP_ON_NUMBERS(vt) (!opw || (nn_numeric(vt) && v >= 0 && nn_numeric(comp_ntype(c, v))))
  if (k == NK_CallOperatorWriteNode || k == NK_CallOrWriteNode || k == NK_CallAndWriteNode) {
    /* an attribute's reader and writer the program does not define as
       methods (attr_accessor's) run nothing */
    const char *rn = nt_str(nt, id, "name");
    const char *wn = nt_str(nt, id, "write_name");
    int plain = c->ic && rn && wn && recv >= 0 && ty_is_object(rt) && !nt_safe_nav(nt, id) &&
                !ic_defined(c, rn) && !ic_defined(c, wn) && !ic_defined(c, "method_missing") &&
                !nn_runs_unnamed(c, id);
    return !plain;
  }
  if (k != NK_IndexOperatorWriteNode && k != NK_IndexOrWriteNode && k != NK_IndexAndWriteNode) return 0;
  int ca = nt_ref(nt, id, "arguments"); int an = 0;
  const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
  if (recv < 0 || nt_ref(nt, id, "block") >= 0 || an != 1 ||
      nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK)) return 1;
  TyKind kt = comp_ntype(c, av[0]);
  /* `a[i] op= <number>` on a number array */
  if (ty_is_num_array(rt))
    return nn_array_reopened || kt != TY_INT || !opw || !NN_OP_ON_NUMBERS(ty_array_elem(rt));
  /* `h[k] op= v`, `h[k] ||= v` on a Hash with no default proc and a key of a
     builtin class (whose hash and eql? are the builtin's) */
  if (ty_is_hash(rt))
    return nn_hash_procs || !nn_builtin_value(c, rt) || !nn_builtin_value(c, kt) || !NN_OP_ON_NUMBERS(ty_hash_val(rt));
  #undef NN_OP_ON_NUMBERS
  return 1;
}
/* A builtin call on an Integer or Float array that can only grow it --
   `<<` / push / append, a one-index `[]=` -- and runs none of the
   program's code: an `i < a.size` or `n = a.size` known before it still
   holds after it, whichever array it grows, and it writes no local. */
static int nn_growth_call(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (!nm || recv < 0 || nn_array_reopened || nt_ref(nt, id, "block") >= 0 ||
      !nn_len_array(comp_ntype(c, recv))) return 0;
  int ca = nt_ref(nt, id, "arguments"); int an = 0;
  const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
  if (nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK)) return 0;
  if (is_push_alias(nm)) return an >= 1;
  return sp_streq(nm, "[]=") && an == 2 && comp_ntype(c, av[0]) == TY_INT;
}

/* Every argument of call `id` is an Integer (int_only) or a number, or
   during inference one not typed yet: no coerce or to_int of the program's
   runs on it. A number's == and != also take true, false, nil, a String and
   a Symbol, whose builtin == they ask (eq_lits) */
static int nn_number_args(Compiler *c, int id, int int_only, int eq_lits) {
  const NodeTable *nt = c->nt;
  int ca = nt_ref(nt, id, "arguments"); int an = 0;
  const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
  if (nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK)) return 0;
  for (int i = 0; i < an; i++) {
    TyKind t = comp_ntype(c, av[i]);
    /* an element read also takes an Integer Range, which converts nothing */
    if (eq_lits && (t == TY_BOOL || t == TY_NIL || ty_is_string(t) || t == TY_SYMBOL) && nn_builtin_value(c, t))
      continue;
    if (!(int_only ? nn_int_ty(t) || t == TY_RANGE : nn_numeric(t))) return 0;
  }
  return 1;
}

static int nn_name_at(const char *nm, const char *const *set, int from) {
  for (int i = from; set[i]; i++) if (sp_streq(nm, set[i])) return i;
  return -1;
}
/* Does the program define a method nm, on any class or side? Asked of the methods themselves: the facts can be
   computed while the analysis derives a builtin-only answer, under which an_user_defines_method answers no. A
   class's singleton methods (`def self.raise`) count too: a receiverless call in a class method finds them first. */
static int nn_program_defines(Compiler *c, const char *nm) {
  if (comp_method_index(c, nm) >= 0) return 1;
  int n0 = -1, n1 = -1, own = 0;
  comp_name_responders_nodep(c, nm, 0, &n0);
  if (n0 > 0) return 1;
  comp_name_responders_nodep(c, nm, 1, &n1);
  if (n1 > 0) return 1;
  for (int k = 0; (n0 < 0 || n1 < 0) && k < c->nclasses && !own; k++)
    own = (n0 < 0 && comp_method_in_chain(c, k, nm, NULL) >= 0) ||
          (n1 < 0 && comp_cmethod_in_chain(c, k, nm, NULL) >= 0);
  return own;
}
/* The methods of String nil has none of, called with no argument: on a nil each raises NoMethodError, so a local
   String it was called on is not nil once it has returned, and it runs none of the program's code. Then the tests
   of a Hash's key, which run none either where the key is a builtin's. Read only for the keys a store may write
   (nn_unmarked). */
static const char *const nn_plain_names[] = {
  "downcase!", "upcase!", "capitalize!", "swapcase!", "strip!", "lstrip!", "rstrip!", "chomp!", "chop!", "squeeze!",
  "succ!", "next!", "reverse!", "downcase", "upcase", "capitalize", "swapcase", "strip", "lstrip", "rstrip", "chomp",
  "chop", "squeeze", "succ", "next", "reverse", "size", "length", "bytesize", "empty?", "to_sym", "intern",
  "has_key?", "key?", "include?", "member?", NULL };
#define NN_PLAIN_KEY 32   /* the first of the key tests */
/* Does the program have a class for builtin slot that the record holds as no reopening (elab_core_class_unrecorded),
   whose singleton may give its values a method no def shows? Not one made only for singleton methods written `def
   Kernel.URI(x) = URI.of(x)`, none of which calls on self, or reads the class by its name, to define one. */
static int nn_core_may_define(Compiler *c, int slot) {
  if (!elab_core_class_unrecorded(c, slot)) return 0;
  const NodeTable *nt = c->nt;
  static const NodeKind on_self[] = { NK_SelfNode, NK_CallNode, NK_SuperNode, NK_ForwardingSuperNode, NK_YieldNode, NK_ConstantReadNode, NK_ConstantPathNode };
  int k = comp_core_class(c, slot), defs = 0;
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *m = &c->scopes[s];
    if (m->class_id != k) continue;
    if (!m->is_cmethod || nt_kind(nt, m->def_node) != NK_DefNode || !nt_is_const_ref_kind(nt_kind(nt, nt_ref(nt, m->def_node, "receiver")))) return 1;
    defs++;
  }
  for (size_t q = 0; defs && q < sizeof on_self / sizeof on_self[0]; q++)
    NT_FOREACH_KIND(nt, on_self[q], id) {
      const Scope *m = comp_scope_of(c, id);
      if (!m || m->class_id != k) continue;
      if (on_self[q] == NK_CallNode ? nt_ref(nt, id, "receiver") < 0 :
          !nt_is_const_ref_kind(on_self[q]) || (sp_streq(nt_str(nt, id, "name"), c->classes[k].name) && nt_ref(nt, m->def_node, "receiver") != id)) return 1;
    }
  return !defs;
}
/* May the program answer nm on a value of builtin class cls, on nil among them: by a method of that name anywhere, by
   method_missing, or by a class of these the record does not hold? */
static int nn_name_answered(Compiler *c, const char *nm, const char *cls, int slot) {
  const int above[] = { CORE_NILCLASS, CORE_OBJECT, CORE_KERNEL, CORE_BASIC_OBJECT, slot };
  for (size_t i = 0; i < sizeof above / sizeof above[0]; i++) if (nn_core_may_define(c, above[i])) return 1;
  const char *const asked[] = { nm, METHOD_MISSING_NAME };
  for (int i = 0; i < 2; i++)
    if (elab_main_answers(c, asked[i]) || elab_reopen_answers(c, "NilClass", asked[i]) || elab_reopen_answers(c, cls, asked[i])) return 1;
  return nn_program_defines(c, nm);
}
static signed char nn_plain_ans[sizeof nn_plain_names / sizeof nn_plain_names[0]];   /* 0 not asked, 1 yes, -1 the program may answer it */
static int nn_name_plain(Compiler *c, const char *nm, int from) {
  int i = nn_name_at(nm, nn_plain_names, from);
  if (i < 0) return 0;
  if (!nn_plain_ans[i]) {
    int dep = imemo_dep_on;
    imemo_dep_on = 0;
    int str = i < NN_PLAIN_KEY;
    nn_plain_ans[i] = nn_name_answered(c, nm, str ? "String" : "Hash", str ? CORE_STRING : CORE_HASH) ? -1 : 1;
    imemo_dep_on = dep;
  }
  return nn_plain_ans[i] > 0;
}
/* `s.downcase!` on a local String: the call returns only where s is not nil */
static int nn_string_call(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  return nn_unmarked && nt_kind(nt, recv) == NK_LocalVariableReadNode && comp_ntype(c, recv) == TY_STRING &&
         nt_ref(nt, id, "arguments") < 0 && nt_ref(nt, id, "block") < 0 && !nt_safe_nav(nt, id) &&
         nn_name_plain(c, nt_str(nt, id, "name"), 0);
}
/* `h.has_key?(k)`, the keys Strings, Symbols or Integers of a class the program does not reopen */
static int nn_key_test(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  TyKind ht = comp_ntype(c, nt_ref(nt, id, "receiver"));
  if (!nn_unmarked || !ty_is_hash(ht) || nt_ref(nt, id, "block") >= 0) return 0;
  TyKind kt = ty_hash_key(ht);
  int an, core = core_of_type(kt); const int *av = nt_call_args(nt, id, &an);
  if (an != 1 || (kt != TY_STRING && kt != TY_SYMBOL && kt != TY_INT) || core < 0 || comp_core_class(c, core) >= 0) return 0;
  LocalVar *lv = nt_kind(nt, av[0]) == NK_LocalVariableReadNode ? nn_local_of(c, av[0]) : NULL;
  return (lv ? lv->type : comp_ntype(c, av[0])) == kt && nn_name_plain(c, nt_str(nt, id, "name"), NN_PLAIN_KEY);
}

/* A call that cannot run Ruby code or change an array's length: an
   operator on numbers with numbers, an element read at Integers, a size. */
static int nn_pure_call(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (!nm || recv < 0 || nt_ref(nt, id, "block") >= 0) return 0;
  TyKind rt = comp_ntype(c, recv);
  if (nn_unmarked && (nn_string_call(c, id) || nn_key_test(c, id))) return 1;
  if (ty_is_int_or_float(rt)) {
    static const char *const ops[] = { "+", "-", "*", "/", "<", "<=", ">", ">=", "==", "!=", "<=>",
                                       "&", "|", "^", "%", "~", "<<", ">>", "nil?", "!", "-@", "abs", NULL };
    return nn_name_in(nm, ops) && nn_number_args(c, id, 0, is_eq_or_ne(nm));
  }
  if (ty_is_num_array(rt) || ty_is_ptr_array(rt))
    return !nn_array_reopened && ((sp_streq(nm, "[]") && nn_number_args(c, id, 1, 0)) ||
                                  (is_len_alias(nm) && nt_ref(nt, id, "arguments") < 0));
  /* an attribute reader the class does not define a method for: it reads
     its ivar and runs nothing */
  if (ty_is_object(rt) && nt_ref(nt, id, "arguments") < 0) {
    int k = ty_object_class(rt);
    return call_attr_target(c, id, k, nm, 0, NULL);
  }
  return 0;
}

/* The calls the walk takes by their name for Kernel's or a builtin
   iterator's: raise, exit and abort do not come back (the first three), and
   the iterators throw their block's value away. A method the program
   defines by the name may do neither (`def raise(msg) = nil` in a class,
   `def each = (@got = yield)`), so nn_structure notes the names it
   defines. */
static const char *const nn_named[] = { "raise", "exit", "abort",
                                        "each", "each_with_index", "each_index", "times", "upto", "downto",
                                        "step", "loop", "each_slice", "each_cons", "reverse_each", "tap", NULL };
#define NN_NAMED_ITER 3
static void nn_visit(Compiler *c, int id, NNF *f, int ctx);

/* A slot read directly at node r, whose nil a use has just raised on: an
   ivar of self, or a local or parameter */
static void nn_used_slot(Compiler *c, int r, NNF *f) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, r);
  if (k == NK_InstanceVariableReadNode) nn_addiv(f, nn_ivar(nt_str(nt, r, "name")));
  else if (k == NK_LocalVariableReadNode) nn_add(f, nn_local_of(c, r));
}
/* The operators on a number that raise on a nil receiver, and on a nil
   operand (nn_used) */
static const char *const nn_recv_raises[] = { "+", "-", "*", "/", "%", "**", "<<", ">>", "<", "<=", ">", ">=",
                                              "-@", "~", NULL };
static const char *const nn_opnd_raises[] = { "+", "-", "*", "/", "%", "**", "&", "|", "^", "<<", ">>", "<", "<=",
                                              ">", ">=", NULL };
/* May the program's reopenings answer one of nn_used's operators, on nil or on a
   number, ahead of the builtin's method (elab_reopen_answers)? So may the
   methods an operator or an index calls on a nil it is handed, and
   method_missing. A reopening that holds other names only leaves the nil's
   raise as it is. A def at main's top level or a module it includes gives
   nil the method too, which elab_reopen_answers does not read
   (elab_main_answers). */
static int nn_operators_answered(Compiler *c) {
  static const char *const hooks[] = { "coerce", "to_int", METHOD_MISSING_NAME, NULL };
  static const char *const *const names[] = { nn_recv_raises, nn_opnd_raises, hooks };
  static const char *const classes[] = { "NilClass", "Integer", "Float" };
  for (int k = 0; k < 3; k++)
    for (int s = 0; s < 3; s++)
      for (int i = 0; names[s][i]; i++)
        if (elab_reopen_answers(c, classes[k], names[s][i])) return 1;
  for (int s = 0; s < 3; s++)
    for (int i = 0; names[s][i]; i++)
      if (elab_main_answers(c, names[s][i])) return 1;
  return 0;
}
/* A call that raises on a nil it is handed: the receiver of an arithmetic
   or ordering operator on a number (nil answers & | ^, so not those), an
   operand of one, or an Integer or Float array's index. A slot read
   directly there is non-nil once the call has returned. `&.` answers nil
   for a nil receiver instead of raising, and a program that reopens a
   class nil's or a number's operator can come from may answer for a nil
   too (nn_operators_open): neither proves anything. */
static void nn_used(Compiler *c, int call, NNF *f, int ctx, int amark) {
  const NodeTable *nt = c->nt;
  /* a local operand of these is nn_operands_nonnil's */
  static const char *const local_ops[] = { "<", "<=", ">", ">=", "+", "-", "*", "/", NULL };
  const char *nm = nt_str(nt, call, "name");
  int recv = nt_ref(nt, call, "receiver");
  if (recv >= 0 && nn_string_call(c, call)) { nn_used_slot(c, recv, f); return; }
  if (!nm || recv < 0 || nt_ref(nt, call, "block") >= 0 || nt_safe_nav(nt, call) || nn_operators_open)
    return;
  TyKind rt = comp_ntype(c, recv);
  int num = ty_is_int_or_float(rt);
  int lops = nn_name_in(nm, local_ops);
  if (num && nn_name_in(nm, nn_recv_raises)) {
    /* the receiver was read before the arguments ran: a write of it there,
       or a call that may write it, means the slot no longer holds the
       value read (the kill log from amark on tells) */
    NodeKind rk = nt_kind(nt, recv);
    if (rk == NK_LocalVariableReadNode && !lops) {
      LocalVar *rl = nn_local_of(c, recv);
      int k = nn_var(rl);
      for (int i = amark; rl && i < nn_nlog; i++)
        if ((nn_log[i].kind == NN_LOG_VAR && nn_log[i].lv == rl) ||
            (nn_log[i].kind == NN_LOG_CALL && k >= 0 && nn_exposed(k, ctx)))
          rl = NULL;
      if (rl) nn_add(f, rl);
    }
    else if (rk == NK_InstanceVariableReadNode) {
      int iv = nn_ivar(nt_str(nt, recv, "name")), keep = iv >= 0;
      for (int i = amark; keep && i < nn_nlog; i++)
        if ((nn_log[i].kind == NN_LOG_IVAR && nn_log[i].slot == 2 * iv + 1) || nn_log[i].kind == NN_LOG_CALL) keep = 0;
      if (keep) nn_used_slot(c, recv, f);
    }
  }
  int idx = (ty_is_num_array(rt)) && sp_streq(nm, "[]");
  if (!(num && nn_name_in(nm, nn_opnd_raises)) && !idx) return;
  int an; const int *av = nt_call_args(nt, call, &an);
  if (an != 1) return;
  TyKind at = comp_ntype(c, av[0]);
  if (!ty_is_int_or_float(at)) return;
  if (num && lops && nt_kind(nt, av[0]) == NK_LocalVariableReadNode) return;
  nn_used_slot(c, av[0], f);
}

/* The value is an Integer or a Float the marks call non-nil. A value of
   another static type gets no mark to ask: a parameter or a local that only
   nil is ever written to is typed nil, not Integer-or-nil, and written to an
   Integer local it is that local's nil. */
static int nn_nonnil_value(Compiler *c, int v) {
  /* (no mark is set yet: only a literal is known, or a guard) */
  if (nn_unmarked && v >= 0 && nt_kind(c->nt, v) != NK_IntegerNode && nt_kind(c->nt, v) != NK_FloatNode) return 0;
  return v >= 0 && nn_numeric(comp_ntype(c, v)) && !nullable_int_value(c, v);
}

/* `a.size` (or `.length`) on an Integer or Float array slot: the slot, or -1 */
static int nn_size_slot(Compiler *c, int sz) {
  const NodeTable *nt = c->nt;
  if (sz < 0 || nt_kind(nt, sz) != NK_CallNode) return -1;
  const char *sn = nt_str(nt, sz, "name");
  int arr = nt_ref(nt, sz, "receiver");
  if (!sn || arr < 0 || !is_len_alias(sn) ||
      nt_ref(nt, sz, "arguments") >= 0 || nt_ref(nt, sz, "block") >= 0) return -1;
  if (!nn_len_array(comp_ntype(c, arr))) return -1;
  return nn_slot_of(c, arr);
}

/* The array slot whose length `sz` is: `a.size` (nn_size_slot), or a local
   f knows holds one (`n = a.size`); -1 for none */
static int nn_len_slot_of(Compiler *c, int sz, const NNF *f) {
  const NodeTable *nt = c->nt;
  if (sz < 0) return -1;
  int slot = nn_size_slot(c, sz);
  if (slot < 0 && nt_kind(nt, sz) == NK_LocalVariableReadNode && !f->bot) {
    LocalVar *n = nn_local_of(c, sz);
    for (int i = 0; n && i < f->nl; i++) if (f->len[i].n == n) { slot = f->len[i].slot; break; }
  }
  return slot;
}

/* `i < a.size` (or `a.size > i`, `.length`) on an Integer or Float array
   slot, or `i < n` where f knows `n = a.size`: the relation, or 0 */
static int nn_rel_of(Compiler *c, int cond, const NNF *f, NNRel *out) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, cond) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, cond, "name");
  int recv = nt_ref(nt, cond, "receiver");
  int ca = nt_ref(nt, cond, "arguments"); int an = 0;
  const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
  if (!nm || recv < 0 || an != 1) return 0;
  int lhs, sz;
  if (sp_streq(nm, "<")) { lhs = recv; sz = av[0]; }
  else if (sp_streq(nm, ">")) { lhs = av[0]; sz = recv; }
  else return 0;
  if (nt_kind(nt, lhs) != NK_LocalVariableReadNode) return 0;
  int slot = nn_len_slot_of(c, sz, f);
  LocalVar *iv = nn_local_of(c, lhs);
  if (slot < 0 || !iv) return 0;
  out->i = iv; out->slot = slot;
  return 1;
}

/* `a[i]` naming slot and index i the facts relate */
static int nn_index_in_range(Compiler *c, int id, const NNF *f) {
  const NodeTable *nt = c->nt;
  if (f->bot) return 0;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  int ca = nt_ref(nt, id, "arguments"); int an = 0;
  const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
  if (!nm || recv < 0 || !is_aref_name(nm) || an != 1 ||
      nt_ref(nt, id, "block") >= 0 || nt_kind(nt, av[0]) != NK_LocalVariableReadNode) return 0;
  LocalVar *iv = nn_local_of(c, av[0]);
  int slot = nn_slot_of(c, recv);
  if (!iv || slot < 0) return 0;
  for (int i = 0; i < f->nr; i++) if (f->r[i].i == iv && f->r[i].slot == slot) return slot + 1;
  return 0;
}

/* `x < y`, `x + y` and the rest of `< <= > >= + - * /` on an Integer or
   Float: once the call returns, neither local operand was nil. On a nil
   receiver it is a NoMethodError, and given a nil the number's method
   raises (the comparison's ArgumentError, the arithmetic's TypeError), as
   `x op= v` raised on a nil. `==` answers false for a nil and `&.` answers
   nil, so neither proves anything, and a program that reopens a class the
   operator could come from may answer for a nil too. The receiver was read
   before the argument ran, so a local the argument wrote since
   (`x + (x = nil; 1)`), or a call in it may have, is not the value read:
   the kill log from amark on tells. */
static void nn_operands_nonnil(Compiler *c, int id, NNF *f, int ctx, int amark) {
  const NodeTable *nt = c->nt;
  static const char *const ops[] = { "<", "<=", ">", ">=", "+", "-", "*", "/", NULL };
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  int ca = nt_ref(nt, id, "arguments"); int an = 0;
  const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
  if (f->bot || nn_operators_open || !nn_name_in(nm, ops) || recv < 0 || an != 1 ||
      nt_ref(nt, id, "block") >= 0 || nt_safe_nav(nt, id))
    return;
  TyKind rt = comp_ntype(c, recv), at = comp_ntype(c, av[0]);
  if (!ty_is_int_or_float(rt)) return;
  LocalVar *rl = nt_kind(nt, recv) == NK_LocalVariableReadNode ? nn_local_of(c, recv) : NULL;
  int k = nn_var(rl);
  for (int i = amark; rl && i < nn_nlog; i++)
    if ((nn_log[i].kind == NN_LOG_VAR && nn_log[i].lv == rl) ||
        (nn_log[i].kind == NN_LOG_CALL && k >= 0 && nn_exposed(k, ctx)))
      rl = NULL;
  if (rl) nn_add(f, rl);
  if ((ty_is_int_or_float(at)) && nt_kind(nt, av[0]) == NK_LocalVariableReadNode)
    nn_add(f, nn_local_of(c, av[0]));
}

/* `lo <= hi`, `lo < hi`, `hi >= lo`, `hi > lo` on two Integer locals: the
   pair the truthy arm orders (the falsy arm orders it the other way). A
   `<` or `<=` the program defines on Integer gives no fact. */
static int nn_le_of(Compiler *c, int cond, LocalVar **lo, LocalVar **hi) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, cond, "name");
  int recv = nt_ref(nt, cond, "receiver");
  int ca = nt_ref(nt, cond, "arguments"); int an = 0;
  const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
  if (!nm || recv < 0 || an != 1 || nt_safe_nav(nt, cond) || !is_order_op(nm) ||
      comp_builtin_kind_reopen_mi(c, cond, TY_INT, nm) >= 0) return 0;
  int asc = is_ascending_order_op(nm);
  int l = asc ? recv : av[0], h = asc ? av[0] : recv;
  if (nt_kind(nt, l) != NK_LocalVariableReadNode || nt_kind(nt, h) != NK_LocalVariableReadNode) return 0;
  if (!nn_int_ty(comp_ntype(c, l)) || !nn_int_ty(comp_ntype(c, h))) return 0;
  *lo = nn_local_of(c, l); *hi = nn_local_of(c, h);
  return *lo && *hi;
}

/* Visit a condition: the facts that hold when it is truthy (t) and falsy (e). */
static void nn_cond(Compiler *c, int id, const NNF *in, NNF *t, NNF *e, int ctx) {
  const NodeTable *nt = c->nt;
  NodeKind k = id >= 0 ? nt_kind(nt, id) : NK_NilNode;
  if (nt_is_logical_op_kind(k)) {
    NNF lt, le, rt, re;
    nn_cond(c, nt_ref(nt, id, "left"), in, &lt, &le, ctx);
    if (k == NK_AndNode) {
      nn_cond(c, nt_ref(nt, id, "right"), &lt, &rt, &re, ctx);
      *t = rt; *e = le; nn_meet(e, &re);
    }
    else {
      nn_cond(c, nt_ref(nt, id, "right"), &le, &rt, &re, ctx);
      *t = lt; nn_meet(t, &rt); *e = re;
    }
    return;
  }
  int unwrapped = nt_paren_single(nt, id);
  if (unwrapped != id) { nn_cond(c, unwrapped, in, t, e, ctx); return; }
  if (k == NK_CallNode && nt_ref(nt, id, "block") < 0) {
    const char *nm = nt_str(nt, id, "name");
    int recv = nt_ref(nt, id, "receiver");
    int ca = nt_ref(nt, id, "arguments");
    int an = 0; const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
    if (nm && recv >= 0 && ca < 0 && !nt_safe_nav(nt, id) && sp_streq(nm, "!") &&
        !an_nil_pred_reopened(c, "!")) {
      nn_cond(c, recv, in, e, t, ctx);
      if (nn_test_runs_code(c, id)) {
        nn_call_kill(t, ctx, 0); nn_call_kill(e, ctx, 0); nn_logpush(NN_LOG_CALL, NULL, -1, 0);
      }
      return;
    }
    /* `x.nil?`, `x == nil`, `x != nil`, `nil == x`, `nil != x`, `x.is_a?(K)` */
    int var = -1;
    int pol = an_nil_test_atom(c, id, 0, &var);
    if (pol != 0) {
      *t = *in;
      nn_visit(c, recv, t, ctx);
      int amark = nn_nlog;
      for (int i = 0; i < an; i++) nn_visit(c, av[i], t, ctx);
      LocalVar *vl = nn_local_of(c, var);
      if (var == recv || nt_paren_single(nt, recv) == var) {
        int vk = nn_var(vl);
        for (int i = amark; vl && i < nn_nlog; i++)
          if ((nn_log[i].kind == NN_LOG_VAR && nn_log[i].lv == vl) ||
              (nn_log[i].kind == NN_LOG_CALL && vk >= 0 && nn_exposed(vk, ctx)))
            vl = NULL;
      }
      *e = *t;
      if (vl) nn_add(pol > 0 ? t : e, vl);
      if (nn_test_runs_code(c, id)) {
        nn_call_kill(t, ctx, 0); nn_call_kill(e, ctx, 0); nn_logpush(NN_LOG_CALL, NULL, -1, 0);
      }
      return;
    }
    NNRel r;
    LocalVar *lo = NULL, *hi = NULL;
    int ordered = nn_le_of(c, id, &lo, &hi);
    int rel = nn_rel_of(c, id, in, &r);
    if (rel || ordered) {
      *t = *in; nn_visit(c, id, t, ctx);
      *e = *t;
      if (rel && !t->bot && nn_hasnn(t, r.i) && t->nr < NN_MAXR) t->r[t->nr++] = r;
      if (ordered) { nn_addle(t, lo, hi); nn_addle(e, hi, lo); }
      return;
    }
  }
  if (k == NK_LocalVariableReadNode) {
    *t = *in; nn_visit(c, id, t, ctx);
    *e = *t;
    LocalVar *lv = nn_local_of(c, id);
    nn_add(t, lv);
    int kv = nn_var(lv);
    if (kv >= 0) for (int i = 0; i < nn_vars[kv].ncorr; i++) nn_add(t, nn_vars[kv].corr[i]);
    return;
  }
  if (k == NK_LocalVariableWriteNode) {
    *t = *in; nn_visit(c, id, t, ctx);
    *e = *t;
    nn_add(t, nn_local_of(c, id));
    return;
  }
  *t = *in; nn_visit(c, id, t, ctx);
  *e = *t;
}

static void nn_replay(NNF *f, int mark, int ctx) {
  for (int i = mark; i < nn_nlog; i++) {
    if (nn_log[i].kind == NN_LOG_VAR) nn_kill(f, nn_log[i].lv);
    else if (nn_log[i].kind == NN_LOG_IVAR) { nn_kill_rel_slot(f, nn_log[i].slot); nn_killiv(f, (nn_log[i].slot - 1) / 2); }
    else nn_call_kill(f, ctx, 0);
  }
}

static void nn_visit_children_generic(Compiler *c, int id, NNF *f, int ctx) {
  const NodeTable *nt = c->nt;
  int mark = nn_nlog;
  { int _ch; for (NtChildIter _ci = nt_children(nt, id); nt_child_next(nt, &_ci, &_ch); ) { NNF e; memset(&e, 0, sizeof e); nn_visit(c, _ch, &e, ctx); } }
  nn_replay(f, mark, ctx);
}

static int nn_ptr_cmp(const void *a, const void *b) {
  uintptr_t x = (uintptr_t)*(LocalVar *const *)a, y = (uintptr_t)*(LocalVar *const *)b;
  return (x > y) - (x < y);
}

/* The kills of a loop, replayed on the facts at its entry: a dry walk
   collects every write and call in it. `i += 1` keeps i non-nil and
   non-negative when every write of i in the loop is one. */
static void nn_loop_entry(Compiler *c, int id, NNF *f, int ctx) {
  const NodeTable *nt = c->nt;
  int mark = nn_nlog;
  int sv = nn_dry; nn_dry = 1;
  int nr = nt_num_refs(nt, id);
  for (int i = 0; i < nr; i++) { NNF x; memset(&x, 0, sizeof x); nn_visit(c, nt_ref_at(nt, id, i), &x, ctx); }
  nn_dry = sv;
  /* each pass polls at its back edge, where a trap handler or a finalizer
     can shrink any array: what was known of a length before the poll is
     gone (a nested loop's entry ends the enclosing pass's, too) */
  if (nn_polls_run_code) { f->nr = 0; f->nl = 0; }
  /* the locals some write in the loop does not increment, gathered once:
     asked again for every write, a long loop body cost its writes squared */
  LocalVar **plain = (LocalVar **)sp_xmalloc(sizeof(LocalVar *) * (size_t)(nn_nlog - mark + 1));
  int np = 0;
  for (int j = mark; j < nn_nlog; j++)
    if (nn_log[j].kind == NN_LOG_VAR && !nn_log[j].incr) plain[np++] = nn_log[j].lv;
  qsort(plain, (size_t)np, sizeof(LocalVar *), nn_ptr_cmp);
  for (int i = mark; i < nn_nlog; i++) {
    if (nn_log[i].kind == NN_LOG_CALL) { nn_call_kill(f, ctx, 0); continue; }
    if (nn_log[i].kind == NN_LOG_IVAR) { nn_kill_rel_slot(f, nn_log[i].slot); nn_killiv(f, (nn_log[i].slot - 1) / 2); continue; }
    LocalVar *lv = nn_log[i].lv;
    int incr = !bsearch(&lv, plain, (size_t)np, sizeof(LocalVar *), nn_ptr_cmp);
    int had = nn_has(f, lv), hadnn = nn_hasnn(f, lv);
    nn_kill(f, lv);
    if (incr && had) nn_add(f, lv);
    if (incr && hadnn) nn_addnn(f, lv);
  }
  free(plain);
  nn_nlog = mark;
}

/* `n.times { |i| ... }` reaching Integer's own times: its iterator row
   runs the block as many times as the receiver's value (IR_COUNT_RECV), at
   once and in a row, as `i = 0; while i < n; ...; i += 1; end` would. Not
   where the call plan binds a method of the program's (an Integer#times it
   defines) or the call is `&.`: then the block is a method's, which may run
   it later or never, and it starts with no facts. */
static int nn_builtin_times(Compiler *c, int call, const NNF *f) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, call, "name");
  int recv = nt_ref(nt, call, "receiver");
  if (f->bot || !nm || recv < 0 || nt_ref(nt, call, "arguments") >= 0 || nt_safe_nav(nt, call) ||
      comp_ntype(c, recv) != TY_INT || iter_row_runs(TY_INT, nm, 0) != IR_COUNT_RECV) return 0;
  CallPlan plan = c->repr_sealed ? cplan_user(c, call) : cplan_user_fresh(c, call);
  return plan.dispatch == CP_NONE;
}

/* The block's first parameter, a plain one: the pass's count. */
static LocalVar *nn_block_index(Compiler *c, int blk) {
  const NodeTable *nt = c->nt;
  int bp = nt_ref(nt, blk, "parameters");
  int pn = bp >= 0 && nt_kind(nt, bp) == NK_BlockParametersNode ? nt_ref(nt, bp, "parameters") : -1;
  int rn = 0; const int *reqs = pn >= 0 ? nt_arr(nt, pn, "requireds", &rn) : NULL;
  if (rn < 1 || nt_kind(nt, reqs[0]) != NK_RequiredParameterNode) return NULL;
  return nn_local_of(c, reqs[0]);
}

/* The entry facts of a builtin times block (nn_builtin_times), as a while
   loop's (NK_WhileNode): the facts at the call, less what a pass writes or
   a call in it may break (nn_loop_entry). The count i is non-nil and >= 0;
   where n is a's length (`a.size.times`, `.length`, or a local f knows
   holds it: `n = a.size; n.times`), read once at the call, i is below it
   too, until a pass that may shrink a or writes a or i drops that at the
   entry, as it drops any fact. The same facts hold after the call: after
   zero passes and after every pass, and a `break` leaves with no fewer. */
static void nn_times_block(Compiler *c, int call, int blk, const NNF *f, NNF *in) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, call, "receiver");
  *in = *f;
  LocalVar *iv = nn_block_index(c, blk);
  if (iv) {
    nn_add(in, iv); nn_addnn(in, iv);
    int slot = nn_len_slot_of(c, recv, f);
    if (slot >= 0 && in->nr < NN_MAXR) { in->r[in->nr].i = iv; in->r[in->nr].slot = slot; in->nr++; }
  }
  nn_loop_entry(c, blk, in, blk);
}

static int nn_nonneg_lit(Compiler *c, int v) {
  return v >= 0 && nt_kind(c->nt, v) == NK_IntegerNode && nt_int(c->nt, v, "value", -1) >= 0;
}

static void nn_visit_args(Compiler *c, int ca, NNF *f, int ctx) {
  const NodeTable *nt = c->nt;
  int an = 0; const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
  for (int i = 0; i < an; i++) {
    NodeKind ak = nt_kind(nt, av[i]);
    if (nt_is_nonpos_arg_kind(ak))
      nn_visit_children_generic(c, av[i], f, ctx);
    else nn_visit(c, av[i], f, ctx);
  }
}

/* `hi - lo` on two Integer locals the facts order */
static int nn_diff_ordered(Compiler *c, int id, const NNF *f) {
  const NodeTable *nt = c->nt;
  if (f->bot || nt_ref(nt, id, "block") >= 0 || nt_safe_nav(nt, id)) return 0;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  int ca = nt_ref(nt, id, "arguments"); int an = 0;
  const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
  if (!nm || !is_minus_op(nm) || recv < 0 || an != 1 || comp_builtin_kind_reopen_mi(c, id, TY_INT, nm) >= 0 ||
      nt_kind(nt, recv) != NK_LocalVariableReadNode || nt_kind(nt, av[0]) != NK_LocalVariableReadNode) return 0;
  return nn_hasle(f, nn_local_of(c, av[0]), nn_local_of(c, recv));
}

/* An Integer expression the facts show is >= 0: a literal, a local read the
   walk knew non-negative, a `hi - lo` of ordered locals, a sum or product of
   such, an abs, a builtin container's size. Asked of a `**` exponent (the
   decision pass), where a negative one makes the power a Rational. An
   operator the program defines on Integer proves nothing. The leaf answers
   nonzero when it cannot show the value non-negative. */
static int an_int_nonneg_leaf(const VpLeaf *leaf, void *ud) {
  Compiler *c = ud;
  const NodeTable *nt = c->nt;
  int id = leaf->node;
  if (leaf->kind != VPK_EXPR) return 1;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_IntegerNode) return nt_str(nt, id, "bigval") || nt_int(nt, id, "value", -1) < 0;
  if (k == NK_LocalVariableReadNode) return !nn_marked(id, NNB_SIGN);
  if (k != NK_CallNode || nt_ref(nt, id, "block") >= 0 || nt_safe_nav(nt, id)) return 1;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  int ca = nt_ref(nt, id, "arguments"); int an = 0;
  const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
  if (!nm || recv < 0) return 1;
  TyKind rt = infer_type(c, recv);
  /* (during inference an operand not typed yet counts as the kind asked: the
     answer can then only be withdrawn in a later round, which widens) */
  if (an == 0 && is_len_alias(nm) && (ty_is_array(rt) || ty_is_hash(rt) || rt == TY_STRING ||
                                      (nn_inferring && rt == TY_UNKNOWN)) &&
      !an_user_defines_or_reads(c, nm)) return 0;
  if (!nn_int_ty(rt) || comp_builtin_kind_reopen_mi(c, id, TY_INT, nm) >= 0) return 1;
  if (an == 0 && is_abs_name(nm)) return 0;
  if (an != 1 || !nn_int_ty(infer_type(c, av[0]))) return 1;
  if (is_minus_op(nm)) return !nn_marked(id, NNB_SIGN);
  if (is_plus_op(nm) || is_mul_op(nm)) return !an_int_nonneg(c, recv) || !an_int_nonneg(c, av[0]);
  return 1;
}
int an_int_nonneg(Compiler *c, int id) {
  if (id < 0) return 0;
  return !for_each_value_position(c->nt, id, VPS_ALL, an_int_nonneg_leaf, c);
}

/* An Integer power's exponent: an Integer that is no literal (a literal one
   is typed by its own sign, infer_int_pow_type). Marks the power when the
   facts do not show the exponent >= 0 (or the decision is denied): its result
   is then boxed and answered by the exponent's sign (a Rational for a
   negative one, CRuby's answer; the plain Integer path raised RangeError). */
static int pow_exp_marks(Compiler *c, int id, int exp) {
  const NodeTable *nt = c->nt;
  if (exp < 0 || nt_kind(nt, exp) == NK_IntegerNode || infer_type(c, exp) != TY_INT) return 0;
  if (comp_pow_signed(c, id) || nn_busy || (!nn_ready && !(nn_inferring && nn_c))) return 0;
  if (an_int_nonneg(c, exp) && decide_node(nt, id, "pow-int", NULL)) return 0;
  comp_set_pow_signed(c, id, 1);
  return 1;
}
/* Does the operator write `id` hold an Integer to raise: its holder's slot? */
static int pow_write_base_int(Compiler *c, int id) {
  HolderRef h;
  return holder_of_node(c, id, &h) && h.r.as_ty == TY_INT;
}
/* The fixpoint pass that decides the mark for every Integer power
   (`b ** e`, `b.pow(e)`, `x **= e`). The fact cannot be asked from the
   `**` inference rule itself: the nil-narrowing facts are computed lazily
   during inference and read the powers' types (nullable_int_value), so the
   rule asking them would see the facts busy in one query and finished in
   the next, and the node's type would flip inside a round. The mark only
   ever gets set, so the types it drives only widen and the fixpoint still
   converges. It is read by infer_int_pow_type. Nothing is marked under
   --int-overflow=promote, where every power not both constants is already
   boxed, nor before the round's facts exist. Linear in the powers and the
   operator writes (their operator is the first test). */
int mark_int_pow_signed(Compiler *c) {
  const NodeTable *nt = c->nt;
  if (g_promote_mode) return 0;
  int ch = 0;
  for (int pass = 0; pass < 2; pass++) {
    for (int id = an_calls_named_first(c, pass ? "pow" : "**"); id >= 0; id = an_calls_named_next(id)) {
      int recv = nt_ref(nt, id, "receiver");
      int ca = nt_ref(nt, id, "arguments"); int an = 0;
      const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
      /* (a Bignum's `**` too: its negative power is a Rational as well) */
      if (recv < 0 || an != 1 || nt_ref(nt, id, "block") >= 0) continue;
      TyKind prt = infer_type(c, recv);
      if (prt != TY_INT && !(prt == TY_BIGINT && !pass)) continue;
      ch |= pow_exp_marks(c, id, av[0]);
    }
  }
  const NodeKind writes[] = { NK_LocalVariableOperatorWriteNode, NK_InstanceVariableOperatorWriteNode,
                              NK_GlobalVariableOperatorWriteNode, NK_ClassVariableOperatorWriteNode };
  for (size_t k = 0; k < sizeof writes / sizeof *writes; k++) {
    for (int id = comp_kind_first(c, writes[k]); id >= 0; id = comp_kind_next(c, id)) {
      if (!is_pow_op(nt_str(nt, id, "binary_operator")) || !pow_write_base_int(c, id)) continue;
      ch |= pow_exp_marks(c, id, nt_ref(nt, id, "value"));
    }
  }
  return ch;
}

/* An if (or unless) and the elsif chain under it, walked arm by arm in
   one frame, since a ladder nests one IfNode per arm. Each arm's facts are
   met into acc as they come, which equals the nested meet, as nn_meet is an
   intersection. Out of line, so nn_visit's own frame stays as small. */
/* The if or unless an else holds as its only statement, through parentheses (`a ? b : (c ? d : e)`), or -1 */
static int nn_else_sole_if(const NodeTable *nt, int els) {
  int at = els >= 0 && els < nn_cap && nt_kind(nt, els) == NK_ElseNode ? nt_ref(nt, els, "statements") : -1;
  for (int hops = 0; at >= 0 && at < nn_cap && hops < 8; hops++) {
    NodeKind k = nt_kind(nt, at);
    if (k == NK_IfNode || k == NK_UnlessNode) return at;
    if (k == NK_ParenthesesNode) { at = nt_ref(nt, at, "body"); continue; }
    if (k != NK_StatementsNode) return -1;
    int n = 0; const int *st = nt_arr(nt, at, "body", &n);
    if (n != 1) return -1;
    at = st[0];
  }
  return -1;
}
__attribute__((noinline)) static void nn_visit_if_chain(Compiler *c, int id, NNF *f, int ctx) {
  const NodeTable *nt = c->nt;
  NNF t, e, acc, in = *f;
  memset(&acc, 0, sizeof acc); acc.bot = 1;
  for (int cur = id;;) {
    NodeKind ck = nt_kind(nt, cur);
    nn_cond(c, nt_ref(nt, cur, "predicate"), &in, &t, &e, ctx);
    if (ck == NK_UnlessNode) { NNF x = t; t = e; e = x; }
    nn_visit(c, nt_ref(nt, cur, "statements"), &t, ctx);
    nn_meet(&acc, &t);
    int sub = nt_ref(nt, cur, ck == NK_IfNode ? "subsequent" : "else_clause");
    if (ck == NK_IfNode && sub >= 0 && sub < nn_cap && nt_kind(nt, sub) == NK_IfNode) { in = e; cur = sub; continue; }
    /* (not left to nn_visit, a frame per arm: a class-value split nests one else-if per class; nor an unreachable else's, walked with no facts) */
    int nested = e.bot ? -1 : nn_else_sole_if(nt, sub);
    if (nested >= 0) { in = e; cur = nested; continue; }
    nn_visit(c, sub, &e, ctx);
    nn_meet(&acc, &e);
    break;
  }
  *f = acc;
}
/* A call, past its receiver: its arguments and block, then what the call
   does to the facts. (Inlined into nn_visit: a call nested in an argument
   takes no more stack than it did) */
static inline __attribute__((always_inline)) void nn_visit_call_rest(Compiler *c, int id, NNF *f, int ctx) {
  const NodeTable *nt = c->nt;
  int amark = nn_nlog;
  nn_visit_args(c, nt_ref(nt, id, "arguments"), f, ctx);
  if (!nn_dry) {
    int s = nn_index_in_range(c, id, f);
    if (s) {
      if (!nn_cand[id]) nn_push(&nn_fcand, &nn_nfcand, &nn_cfcand, id);
      nn_cand[id] = s;
    }
    if (nn_diff_ordered(c, id, f)) nn_mark(id, NNB_SIGN);
  }
  int blk = nt_ref(nt, id, "block");
  if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) {
    NNF e; memset(&e, 0, sizeof e);
    /* Integer's own times runs its block as a loop: see nn_times_block */
    int tb = nn_builtin_times(c, id, f);
    NNF in;
    if (tb && !nn_dry) { nn_times_block(c, id, blk, f, &in); e = in; }
    nn_visit(c, nt_ref(nt, blk, "parameters"), &e, blk);
    nn_visit(c, nt_ref(nt, blk, "body"), &e, blk);
    if (tb) {
      if (!nn_dry) { *f = in; LocalVar *iv = nn_block_index(c, blk); if (iv) nn_kill(f, iv); }
      nn_operands_nonnil(c, id, f, ctx, amark);
      return;
    }
  }
  else if (blk >= 0) nn_visit_children_generic(c, blk, f, ctx);
  nn_operands_nonnil(c, id, f, ctx, amark);
  if (!nn_pure_call(c, id) && !nn_growth_call(c, id)) { nn_call_kill(f, ctx, 0); nn_logpush(NN_LOG_CALL, NULL, -1, 0); }
  else nn_used(c, id, f, ctx, amark);
  /* Kernel's raise, exit and abort do not come back */
  const char *nm = nt_str(nt, id, "name");
  int ex = nm && nt_ref(nt, id, "receiver") < 0 ? nn_name_at(nm, nn_named, 0) : -1;
  if (ex >= 0 && ex < NN_NAMED_ITER && !(nn_user_named & (1u << ex))) {
    memset(f, 0, sizeof *f); f->bot = 1;
  }
}
/* A call whose receiver is a call, and that chain of call receivers (`s <<
   "a" << "b" ...`, `a + b + c ...`), innermost receiver first as the
   recursion took them, but without a frame of nn_visit per call: its frame
   holds several facts, and a chain of a few thousand calls overflowed the
   stack. */
__attribute__((noinline)) static void nn_visit_call_chain(Compiler *c, int id, NNF *f, int ctx) {
  const NodeTable *nt = c->nt;
  int one[16], *spine = one, n = 0, cap = 16;
  int r = id;
  for (; r >= 0 && r < nn_cap && nt_kind(nt, r) == NK_CallNode; r = nt_ref(nt, r, "receiver")) {
    if (n == cap) {
      int *grown = sp_xmalloc(sizeof *grown * (size_t)cap * 2);
      memcpy(grown, spine, sizeof *spine * (size_t)n);
      if (spine != one) free(spine);
      spine = grown; cap *= 2;
    }
    spine[n++] = r;
  }
  nn_visit(c, r, f, ctx);
  for (int i = n - 1; i >= 0; i--) nn_visit_call_rest(c, spine[i], f, ctx);
  if (spine != one) free(spine);
}
static void nn_visit(Compiler *c, int id, NNF *f, int ctx) {
  const NodeTable *nt = c->nt;
  if (id < 0 || id >= nn_cap) return;
  NodeKind k = nt_kind(nt, id);
  switch (k) {
  case NK_DefNode: case NK_ClassNode: case NK_ModuleNode: case NK_SingletonClassNode:
    return;
  case NK_LocalVariableReadNode: {
    LocalVar *lv = nn_local_of(c, id);
    if (!nn_dry && lv && nn_has(f, lv)) nn_mark(id, NNB_NONNIL);
    if (!nn_dry && lv && !f->bot && nn_hasnn(f, lv)) nn_mark(id, NNB_SIGN);
    return;
  }
  case NK_IntegerNode: case NK_FloatNode: case NK_NilNode: case NK_TrueNode: case NK_FalseNode:
  case NK_StringNode: case NK_SymbolNode: case NK_SelfNode:
    return;
  case NK_InstanceVariableReadNode: {
    int iv = nn_ivar(nt_str(nt, id, "name"));
    if (!nn_dry && iv >= 0 && f->ni && nn_hasiv(f, iv)) nn_mark(id, NNB_NONNIL);
    return;
  }
  case NK_InstanceVariableWriteNode: {
    int v = nt_ref(nt, id, "value");
    nn_visit(c, v, f, ctx);
    int iv = nn_ivar(nt_str(nt, id, "name"));
    if (iv >= 0) {
      int nonnil = !nn_no_ivar_facts && nn_nonnil_value(c, v);
      if (!nn_dry && nonnil && !f->bot && nn_hasiv(f, iv)) nn_mark(id, NNB_IVWOK);
      nn_kill_rel_slot(f, 2 * iv + 1); nn_killiv(f, iv); nn_logpush(NN_LOG_IVAR, NULL, 2 * iv + 1, 0);
      if (nonnil) nn_addiv(f, iv);
    }
    return;
  }
  case NK_LocalVariableWriteNode: {
    int v = nt_ref(nt, id, "value");
    nn_visit(c, v, f, ctx);
    LocalVar *lv = nn_local_of(c, id);
    if (!lv) return;
    nn_write_kill(f, lv, 0);
    if (nn_nonnil_value(c, v)) nn_add(f, lv);
    if (nn_nonneg_lit(c, v)) nn_addnn(f, lv);
    /* `n = a.size` */
    int ls = nn_size_slot(c, v);
    if (ls >= 0 && ls != 2 * nn_var(lv) && !f->bot && f->nl < NN_MAXR) {
      f->len[f->nl].n = lv; f->len[f->nl].slot = ls; f->nl++;
    }
    return;
  }
  case NK_LocalVariableOperatorWriteNode: {
    int v = nt_ref(nt, id, "value");
    nn_visit(c, v, f, ctx);
    LocalVar *lv = nn_local_of(c, id);
    if (!lv) return;
    if (!(nn_numeric(lv->type) && nn_numeric(comp_ntype(c, v))) && nn_runs_unnamed(c, id)) {
      nn_call_kill(f, ctx, 0); nn_logpush(NN_LOG_CALL, NULL, -1, 0);
    }
    int wasnn = nn_hasnn(f, lv);
    const char *op = nt_str(nt, id, "binary_operator");
    int incr = op && sp_streq(op, "+") && nn_nonneg_lit(c, v);
    nn_write_kill(f, lv, incr);
    /* the arithmetic raised on a nil */
    if (ty_is_int_or_float(lv->type)) nn_add(f, lv);
    if (wasnn && incr) nn_addnn(f, lv);
    return;
  }
  case NK_LocalVariableOrWriteNode: case NK_LocalVariableAndWriteNode: {
    int v = nt_ref(nt, id, "value");
    LocalVar *lv = nn_local_of(c, id);
    NNF fv = *f;
    if (lv && k == NK_LocalVariableAndWriteNode) nn_add(&fv, lv);
    nn_visit(c, v, &fv, ctx);
    nn_meet(f, &fv);
    if (!lv) return;
    int had = nn_has(f, lv);
    nn_write_kill(f, lv, 0);
    int nonnil = nn_nonnil_value(c, v);
    if (k == NK_LocalVariableOrWriteNode ? nonnil : (had && nonnil)) nn_add(f, lv);
    return;
  }
  case NK_LocalVariableTargetNode: {
    LocalVar *lv = nn_local_of(c, id);
    if (lv) nn_write_kill(f, lv, 0);
    return;
  }
  case NK_StatementsNode: {
    int n = 0; const int *st = nt_arr(nt, id, "body", &n);
    for (int i = 0; i < n; i++) {
      if (f->bot) { NNF e; memset(&e, 0, sizeof e); nn_visit(c, st[i], &e, ctx); continue; }
      nn_visit(c, st[i], f, ctx);
    }
    return;
  }
  case NK_ParenthesesNode:
    nn_visit(c, nt_ref(nt, id, "body"), f, ctx);
    return;
  case NK_IfNode: case NK_UnlessNode:
    nn_visit_if_chain(c, id, f, ctx);
    return;
  case NK_ElseNode:
    nn_visit(c, nt_ref(nt, id, "statements"), f, ctx);
    return;
  case NK_AndNode: case NK_OrNode: {
    NNF t, e;
    nn_cond(c, id, f, &t, &e, ctx);
    *f = t; nn_meet(f, &e);
    return;
  }
  case NK_WhileNode: case NK_UntilNode: {
    /* a nested loop in a dry walk is walked as any other node */
    if (nn_dry) { nn_visit_children_generic(c, id, f, ctx); return; }
    int post = nt_loop_post(nt, id);
    NNF in = *f;
    nn_loop_entry(c, id, &in, ctx);
    NNF t, e;
    if (post) {
      NNF b = in;
      nn_visit(c, nt_ref(nt, id, "statements"), &b, ctx);
      if (b.bot) b = in;
      nn_cond(c, nt_ref(nt, id, "predicate"), &b, &t, &e, ctx);
      if (k == NK_UntilNode) { NNF x = t; t = e; e = x; }
    }
    else {
      nn_cond(c, nt_ref(nt, id, "predicate"), &in, &t, &e, ctx);
      if (k == NK_UntilNode) { NNF x = t; t = e; e = x; }
      /* a redo runs the body again without the condition, so the body
         starts with the loop's invariant facts only */
      NNF b = nn_jump[id] ? in : t;
      nn_visit(c, nt_ref(nt, id, "statements"), &b, ctx);
    }
    /* a break leaves with the loop's invariant facts only */
    *f = e; nn_meet(f, &in);
    return;
  }
  case NK_ReturnNode: case NK_NextNode: case NK_BreakNode: case NK_RedoNode: case NK_RetryNode:
    nn_visit_args(c, nt_ref(nt, id, "arguments"), f, ctx);
    memset(f, 0, sizeof *f); f->bot = 1;
    return;
  case NK_CallNode: {
    int recv = nt_ref(nt, id, "receiver");
    if (recv >= 0 && recv < nn_cap && nt_kind(nt, recv) == NK_CallNode) { nn_visit_call_chain(c, id, f, ctx); return; }
    nn_visit(c, recv, f, ctx);
    nn_visit_call_rest(c, id, f, ctx);
    return;
  }
  case NK_YieldNode: case NK_SuperNode: {
    nn_visit_args(c, nt_ref(nt, id, "arguments"), f, ctx);
    int blk = nt_ref(nt, id, "block");
    if (blk >= 0) nn_visit_children_generic(c, blk, f, ctx);
    nn_call_kill(f, ctx, 0); nn_logpush(NN_LOG_CALL, NULL, -1, 0);
    return;
  }
  case NK_ForwardingSuperNode:
    if (nn_unmarked && !nn_dry) {
      Scope *s = comp_scope_of(c, id);
      for (int i = 0; s && i < s->nparams; i++) {
        LocalVar *lv = s->pnames[i] ? scope_local(s, s->pnames[i]) : NULL;
        if (!lv || !nn_has(f, lv)) continue;
        SP_VEC_ENSURE(nn_zs, nn_czs, nn_nzs + 1, 16);
        nn_zs[nn_nzs].su = id; nn_zs[nn_nzs++].lv = lv;
      }
    }
    nn_visit_children_generic(c, id, f, ctx);
    nn_call_kill(f, ctx, 0); nn_logpush(NN_LOG_CALL, NULL, -1, 0);
    return;
  case NK_LambdaNode: {
    NNF e; memset(&e, 0, sizeof e);
    nn_visit(c, nt_ref(nt, id, "parameters"), &e, id);
    nn_visit(c, nt_ref(nt, id, "body"), &e, id);
    return;
  }
  case NK_ArgumentsNode:
    nn_visit_args(c, id, f, ctx);
    return;
  default: {
    nn_visit_children_generic(c, id, f, ctx);
    if (nn_shape_send(c, id) || nn_runs_unnamed(c, id)) { nn_call_kill(f, ctx, 0); nn_logpush(NN_LOG_CALL, NULL, -1, 0); }
    /* control flow the walk does not follow: nothing survives it */
    if (k == NK_BeginNode || k == NK_CaseNode || k == NK_CaseMatchNode || k == NK_ForNode ||
        k == NK_RescueModifierNode) {
      f->n = 0; f->nr = 0; f->nl = 0; f->nn = 0; f->ni = 0; f->nle = 0;
    }
    /* an ivar written other than by `@x = v` (`@x op= v`, `||=`, a
       multiple-assignment target): what was known of it is gone */
    if (nn_is_ivar_node(k) && k != NK_InstanceVariableReadNode) {
      int iv = nn_ivar(nt_str(nt, id, "name"));
      if (iv >= 0) { nn_kill_rel_slot(f, 2 * iv + 1); nn_killiv(f, iv); nn_logpush(NN_LOG_IVAR, NULL, 2 * iv + 1, 0); }
    }
    return;
  }
  }
}

/* ---- the flag rule ----
   `f = true` beside `x = <non-nil>`, and every nil written to x beside
   `f = false`, with only simple statements between: then f true means x
   non-nil everywhere outside those call-free windows, and at entry too (f is
   nil until written). */
static int nn_simple_stmt(Compiler *c, int s) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, s) != NK_LocalVariableWriteNode) return 0;
  int v = nt_ref(nt, s, "value");
  NodeKind vk = v >= 0 ? nt_kind(nt, v) : NK_NilNode;
  return vk == NK_NilNode || vk == NK_TrueNode || vk == NK_FalseNode || vk == NK_IntegerNode ||
         vk == NK_FloatNode || vk == NK_LocalVariableReadNode;
}

/* `f = false` beside statement s, with only simple statements between. The
   nearest write of f on each side decides: a `f = true` between s and a
   `f = false` leaves f true while x holds the nil. */
static int nn_beside_false(Compiler *c, int s, LocalVar *flag) {
  const NodeTable *nt = c->nt;
  int l = nn_stlist[s];
  if (l < 0) return 0;
  int n = 0; const int *st = nt_arr(nt, l, "body", &n);
  for (int d = -1; d <= 1; d += 2)
    for (int j = nn_stidx[s] + d; j >= 0 && j < n; j += d) {
      if (nt_kind(nt, st[j]) == NK_LocalVariableWriteNode && nn_local_of(c, st[j]) == flag) {
        int v = nt_ref(nt, st[j], "value");
        if (v >= 0 && nt_kind(nt, v) == NK_FalseNode) return 1;
        break;
      }
      if (!nn_simple_stmt(c, st[j])) break;
    }
  return 0;
}

static void nn_corr(Compiler *c) {
  const NodeTable *nt = c->nt;
  for (int k = 0; k < nn_nvars; k++) {
    NNVar *fv = &nn_vars[k];
    if (fv->param || fv->lv->is_param || fv->bad_flag || !fv->has_true) continue;
    /* candidates: the non-nil writes ahead of every `f = true` */
    LocalVar *cand[NN_MAXF]; int nc = 0, first = 1, ok = 1;
    for (int o = 0; o < fv->nocc && ok; o++) {
      int w = fv->occ[o];
      if (nt_kind(nt, w) != NK_LocalVariableWriteNode) continue;
      int v = nt_ref(nt, w, "value");
      if (v < 0 || nt_kind(nt, v) != NK_TrueNode) continue;
      int l = nn_stlist[w];
      if (l < 0) { ok = 0; break; }
      int n = 0; const int *st = nt_arr(nt, l, "body", &n);
      /* only each local's last write before `f = true` counts: `x = v; x =
         nil; f = true` leaves x nil */
      LocalVar *here[NN_MAXF]; int nh = 0;
      LocalVar *seen[NN_MAXF]; int ns = 0;
      for (int j = nn_stidx[w] - 1; j >= 0 && j < n && nn_simple_stmt(c, st[j]); j--) {
        LocalVar *xl = nn_local_of(c, st[j]);
        if (!xl || xl == fv->lv) continue;
        int dup = 0;
        for (int i = 0; i < ns; i++) if (seen[i] == xl) dup = 1;
        if (dup) continue;
        if (ns == NN_MAXF) break;
        seen[ns++] = xl;
        if (nn_nonnil_value(c, nt_ref(nt, st[j], "value")) && nh < NN_MAXF) here[nh++] = xl;
      }
      if (first) { for (int i = 0; i < nh; i++) cand[nc++] = here[i]; first = 0; }
      else for (int i = 0; i < nc; ) {
        int in = 0;
        for (int j = 0; j < nh; j++) if (here[j] == cand[i]) in = 1;
        if (!in) cand[i] = cand[--nc]; else i++;
      }
      if (nc == 0) ok = 0;
    }
    if (!ok || first) continue;
    for (int i = 0; i < nc; i++) {
      int xk = nn_var(cand[i]);
      if (xk < 0) continue;
      NNVar *xv = &nn_vars[xk];
      if (xv->owner != nn_vars[k].owner) continue;
      int good = 1;
      for (int j = 0; j < xv->nw && good; j++) {
        int w = xv->w[j];
        if (nt_kind(nt, w) != NK_LocalVariableWriteNode || nn_stlist[w] < 0 ||
            !nn_beside_false(c, w, nn_vars[k].lv)) good = 0;
      }
      if (!good) continue;
      fv = &nn_vars[k];
      SP_VEC_ENSURE(fv->corr, fv->ccorr, fv->ncorr + 1, 4);
      fv->corr[fv->ncorr++] = cand[i];
    }
  }
}

/* ---- nil-free arrays ----
   An in-bounds read of an array can still meet a nil: one a write left in it,
   or the gap a write past the end fills with nil. The static mark sees the
   first only where the array is reached by name, and not through a callee
   (`def add(x) = x << nil`). So an in-bounds read is narrowed only for a slot
   -- a local, or an ivar by name across every class -- whose array never
   escapes: every write builds a fresh array of values that cannot be nil,
   and every read is a call that only reads, or a mutation that can leave
   neither a nil nor a hole. Anything else, and the slot keeps its reads as
   they were. */

/* A block parameter an index iterator binds: `n.times { |i| }`,
   `Array.new(n) { |i| }`, `(a..b).each { |i| }`, `upto`/`downto`,
   `each_index`, and `each_with_index`'s second. */
static int nn_iter_index(Compiler *c, int param) {
  const NodeTable *nt = c->nt;
  int pl = nn_par[param];
  int ps = pl >= 0 ? nn_par[pl] : -1;          /* BlockParametersNode */
  int blk = ps >= 0 ? nn_par[ps] : -1;
  if (pl < 0 || ps < 0 || blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return 0;
  int call = nn_par[blk];
  if (call < 0 || nt_kind(nt, call) != NK_CallNode || nt_ref(nt, call, "block") != blk) return 0;
  int rn = 0; const int *reqs = nt_arr(nt, pl, "requireds", &rn);
  int pos = -1;
  for (int i = 0; reqs && i < rn; i++) if (reqs[i] == param) pos = i;
  if (pos < 0) return 0;
  const char *nm = nt_str(nt, call, "name");
  int recv = nt_ref(nt, call, "receiver");
  if (!nm || recv < 0) return 0;
  NodeKind rk = nt_kind(nt, recv);
  if (rk == NK_ParenthesesNode) {
    int b = nt_ref(nt, recv, "body"); int n = 0;
    const int *st = b >= 0 && nt_kind(nt, b) == NK_StatementsNode ? nt_arr(nt, b, "body", &n) : NULL;
    if (st && n == 1) { recv = st[0]; rk = nt_kind(nt, recv); }
  }
  TyKind rt = comp_ntype(c, recv);
  if (pos == 0 && is_int_step(nm) &&
      nn_int_ty(rt)) return 1;
  if (pos == 0 && sp_streq(nm, "each_index")) return 1;
  if (pos == 1 && sp_streq(nm, "each_with_index")) return 1;
  if (pos == 0 && rk == NK_RangeNode && (sp_streq(nm, "each") || is_map_alias(nm)))
    return 1;
  if (pos == 0 && sp_streq(nm, "new") && rk == NK_ConstantReadNode) {
    const char *cn = nt_str(nt, recv, "name");
    return cn && sp_streq(cn, "Array");
  }
  return 0;
}

static void nn_reset(void) {
  for (int k = 0; k < nn_nvars; k++) { free(nn_vars[k].w); free(nn_vars[k].corr); free(nn_vars[k].occ); }
  nn_nvars = 0;
  if (nn_vhash) for (int k = 0; k < nn_vhcap; k++) nn_vhash[k] = -1;
  nn_nivars = 0;
  if (nn_ihash) for (int k = 0; k < nn_ihcap; k++) nn_ihash[k] = -1;
}

static int nn_alloc_cap = 0;
static void nn_alloc(int cap) {
  nn_cap = cap;
  if (cap <= nn_alloc_cap && nn_flags) return;
  int ncap = nn_alloc_cap ? nn_alloc_cap * 2 : cap;
  while (ncap < cap) ncap *= 2;
  nn_alloc_cap = ncap;
  free(nn_flags); free(nn_cand); free(nn_frame_gen); free(nn_par); free(nn_ctx);
  free(nn_seq); free(nn_send); free(nn_ctxpar); free(nn_ctxdep); free(nn_stlist); free(nn_stidx);
  free(nn_loopout); free(nn_retry); free(nn_jump); free(nn_defbody); free(nn_frame);
  size_t n = (size_t)ncap + 1;
  nn_flags = sp_xcalloc(n, 1); nn_retry = sp_xcalloc(n, 1);
  nn_jump = sp_xcalloc(n, 1); nn_defbody = sp_xcalloc(n, 1); nn_frame = sp_xmalloc(sizeof(int) * n);
  nn_cand = sp_xcalloc(n, sizeof(int)); nn_frame_gen = sp_xcalloc(n, sizeof(uint32_t));
  nn_par = sp_xmalloc(sizeof(int) * n); nn_ctx = sp_xmalloc(sizeof(int) * n);
  nn_seq = sp_xmalloc(sizeof(int) * n); nn_send = sp_xmalloc(sizeof(int) * n); nn_ctxpar = sp_xmalloc(sizeof(int) * n);
  nn_ctxdep = sp_xmalloc(sizeof(int) * n); nn_stlist = sp_xmalloc(sizeof(int) * n);
  nn_stidx = sp_xmalloc(sizeof(int) * n); nn_loopout = sp_xmalloc(sizeof(int) * n);
  nn_part_gen = 1;
  nn_done_epoch = 0;
}

/* Whole-program flags read by nn_visit: cached separately from the per-frame
   pre-walk so single-frame lazy inference never walks all 5,000 roots. */
static const Compiler *nn_gflag_c;
static const NodeTable *nn_gflag_nt;
static int nn_gflag_count = -1, nn_gflag_nclasses = -1, nn_gflag_nscopes = -1;
static unsigned nn_gflag_ver, nn_gflag_sgen, nn_gflag_shape, nn_gflag_tgen, nn_gflag_sc_edit;
static unsigned long nn_gflag_edits;
static int nn_hash_procs_static;

static void nn_global_flags_sync(Compiler *c) {
  const NodeTable *nt = c->nt;
  unsigned sgen = comp_scope_index_gen(), shape = comp_class_shape_gen(), tgen = comp_table_gen;
  int moving = comp_scope_move_depth() != 0;
  if (moving || nn_gflag_c != c || nn_gflag_nt != nt || nn_gflag_count != nt->count ||
      nn_gflag_ver != nt->version || nn_gflag_edits != nt->edits ||
      nn_gflag_nclasses != c->nclasses || nn_gflag_nscopes != c->nscopes ||
      nn_gflag_sgen != sgen || nn_gflag_shape != shape || nn_gflag_tgen != tgen ||
      nn_gflag_sc_edit != c->scope_edit_gen) {
    if (!moving) {
      nn_gflag_c = c; nn_gflag_nt = nt;
      nn_gflag_count = nt->count; nn_gflag_ver = nt->version; nn_gflag_edits = nt->edits;
      nn_gflag_nclasses = c->nclasses; nn_gflag_nscopes = c->nscopes;
      nn_gflag_sgen = sgen; nn_gflag_shape = shape; nn_gflag_tgen = tgen;
      nn_gflag_sc_edit = c->scope_edit_gen;
    } else {
      nn_gflag_c = NULL;
    }
    /* Pause imemo dependency recording: comp_name_responders_nodep calls
       imemo_dep_global() on a miss, which would taint an enclosing infer_type. */
    int saved_imemo_dep = imemo_dep_on;
    imemo_dep_on = 0;
    nn_user_named = 0;
    for (int i = 0; nn_named[i]; i++) if (nn_program_defines(c, nn_named[i])) nn_user_named |= 1u << i;
    memset(nn_plain_ans, 0, sizeof nn_plain_ans);
    imemo_dep_on = saved_imemo_dep;
    /* reflection that reads or writes an ivar by name, or an Array reopened by
       the program, leaves no ivar slot to reason about */
    nn_no_ivar_slots = nn_no_local_slots = nn_array_reopened = comp_core_class(c, CORE_ARRAY) >= 0;
    /* ... and a reopened Integer, Float or class above them can give `<` or
       `+` a method that takes a nil (nn_operands_nonnil) */
    static const int reopen[] = { CORE_NILCLASS, CORE_INTEGER, CORE_FLOAT, CORE_NUMERIC, CORE_COMPARABLE,
                                  CORE_OBJECT, CORE_KERNEL, CORE_BASIC_OBJECT, -1 };
    nn_numeric_reopened = nn_operators_open = 0;
    for (int i = 0; reopen[i] >= 0; i++) {
      if (comp_core_class(c, reopen[i]) >= 0) nn_numeric_reopened = 1;
      if (elab_core_class_unrecorded(c, reopen[i])) nn_operators_open = 1;
    }
    if (!nn_operators_open) nn_operators_open = nn_operators_answered(c);
    nn_nattrs = 0;
    nn_polls_run_code = 0;
    nn_hash_procs_static = 0;
    NT_FOREACH_KIND(nt, NK_CallNode, a) {
      const char *an = nt_str(nt, a, "name");
      if (!an) continue;
      switch (an[0]) {
      case 'a':
        if (strncmp(an, "attr", 4) == 0) {
          int ca = nt_ref(nt, a, "arguments"); int na = 0;
          const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &na) : NULL;
          for (int i = 0; i < na; i++) {
            SP_VEC_ENSURE(nn_attrs, nn_cattrs, nn_nattrs + 1, 16);
            /* a name not spelled as a symbol could be any */
            nn_attrs[nn_nattrs++] = nt_kind(nt, av[i]) == NK_SymbolNode ? nt_str(nt, av[i], "value") : NULL;
          }
        }
        break;
      case 'd':
        if (sp_streq(an, "define_finalizer")) nn_polls_run_code = 1;
        else if (sp_streq(an, "default_proc=")) nn_hash_procs_static = 1;
        break;
      case 'i':
        if (strncmp(an, "instance_variable", 17) == 0) nn_no_ivar_slots = 1;
        break;
      case 'l':
        if (strncmp(an, "local_variable_", 15) == 0) nn_no_local_slots = 1;
        break;
      case 'n':
        if (!nn_hash_procs_static && sp_streq(an, "new") && nt_ref(nt, a, "block") >= 0) {
          int r = nt_ref(nt, a, "receiver");
          if (r >= 0 && nt_is_const_ref_kind(nt_kind(nt, r)) && sp_streq(key_name(c, r), "Hash"))
            nn_hash_procs_static = 1;
        }
        break;
      case 'r':
        if (sp_streq(an, "remove_instance_variable")) nn_no_ivar_slots = 1;
        break;
      case 't':
        if (sp_streq(an, "trap")) nn_polls_run_code = 1;
        break;
      default:
        break;
      }
    }
    /* ... or names it to send or method */
    NT_FOREACH_KIND(nt, NK_SymbolNode, y) {
      const char *sv = nt_str(nt, y, "value");
      if (!sv) continue;
      char c0 = sv[0];
      if (c0 == 'i' && strncmp(sv, "instance_variable", 17) == 0) nn_no_ivar_slots = 1;
      else if (c0 == 'r' && sp_streq(sv, "remove_instance_variable")) nn_no_ivar_slots = 1;
      else if (c0 == 'l' && strncmp(sv, "local_variable_", 15) == 0) nn_no_local_slots = 1;
      else if (c0 == 'd' && sp_streq(sv, "default_proc=")) nn_hash_procs_static = 1;
    }
    /* An ivar fact holds from a test to the next write or call; code that can
       run between two statements (another thread, a signal handler, a
       finalizer) could write the ivar in between */
    nn_no_ivar_facts = nn_no_ivar_slots || nn_polls_run_code;
    if (!nn_no_ivar_facts) {
      static const char *const async[] = { "Thread", "Queue", "SizedQueue", "Mutex", "Monitor", "ConditionVariable",
                                           "Signal", "ObjectSpace", NULL };
      NT_FOREACH_KIND(nt, NK_ConstantReadNode, k)
        if (nn_name_in(key_name(c, k), async)) { nn_no_ivar_facts = 1; break; }
      if (!nn_no_ivar_facts)
        NT_FOREACH_KIND(nt, NK_ConstantPathNode, k)
          if (nn_name_in(key_name(c, k), async)) { nn_no_ivar_facts = 1; break; }
    }
  }
  /* A Hash's [] runs the program's code only through a default proc: one
     Hash.new with a block (Hash's own or through a constant naming it), or
     default_proc= (named or sent), can make any Hash's do. The typed-hash
     check depends on comp_ntype(c, a) which settles during inference. */
  nn_hash_procs = nn_hash_procs_static;
  if (!nn_hash_procs) {
    for (int a = an_calls_named_first(c, "new"); a >= 0; a = an_calls_named_next(a)) {
      if (nt_ref(nt, a, "block") >= 0 && nt_ref(nt, a, "receiver") >= 0 && ty_is_hash(comp_ntype(c, a))) {
        nn_hash_procs = 1;
        break;
      }
    }
  }
}

/* Per-variable structural properties (flag shapes, write contexts, index iterators). */
static void nn_vars_shape(Compiler *c) {
  const NodeTable *nt = c->nt;
  for (int k = 0; k < nn_nvars; k++) {
    NNVar *v = &nn_vars[k];
    for (int o = 0; o < v->nocc; o++) {
      int w = v->occ[o];
      NodeKind wk = nt_kind(nt, w);
      if (wk == NK_LocalVariableReadNode || nn_is_param_node(wk)) {
        if (nn_is_param_node(wk) && nn_iter_index(c, w)) v->iter_index = 1;
        continue;
      }
      int wc = nn_ctx[w];
      if (!v->allw_set) { v->allw_ctx = wc; v->allw_set = 1; } else if (v->allw_ctx != wc) v->allw_ctx = -2;
      int val = nt_ref(nt, w, "value");
      NodeKind vk = val >= 0 ? nt_kind(nt, val) : NK_NilNode;
      if (wk != NK_LocalVariableWriteNode || (vk != NK_TrueNode && vk != NK_FalseNode)) v->bad_flag = 1;
      if (wk == NK_LocalVariableWriteNode && vk == NK_TrueNode) v->has_true = 1;
    }
    /* a parameter bound to an iterator's index is no other parameter */
    if (v->iter_index) for (int o = 0; o < v->nocc; o++)
      if (nn_is_param_node(nt_kind(nt, v->occ[o])) && !nn_iter_index(c, v->occ[o])) v->iter_index = 0;
  }
}

/* Per-variable nullable write lists + flag correlations. */
static void nn_vars_facts(Compiler *c) {
  const NodeTable *nt = c->nt;
  for (int k = 0; k < nn_nvars; k++) {
    NNVar *v = &nn_vars[k];
    v->nw = 0; v->ncorr = 0; v->cache_ctx = -3;
    for (int o = 0; o < v->nocc; o++) {
      int w = v->occ[o];
      NodeKind wk = nt_kind(nt, w);
      if (wk == NK_LocalVariableReadNode || nn_is_param_node(wk)) continue;
      int nullable = wk == NK_LocalVariableTargetNode ||
                     (wk != NK_LocalVariableOperatorWriteNode && !nn_nonnil_value(c, nt_ref(nt, w, "value")));
      if (nullable) nn_push(&v->w, &v->nw, &v->cw, w);
    }
  }
  nn_corr(c);
}

static void nn_mark_fcands(Compiler *c) {
  const NodeTable *nt = c->nt;
  /* an in-bounds read of a nil-free array reads an element that is one. A
     candidate's array is an Integer or Float one (nn_rel_of), whose
     nil-freeness the static nil mark answers for every name of it, a
     parameter's and an ivar's too: no nil, and no gap a write past the
     end left, can be in it at run time (elem_nil_reach_expr) */
  for (int i = 0; i < nn_nfcand; i++) {
    int id = nn_fcand[i];
    if (!nn_cand[id] || !nn_int_array(comp_ntype(c, nt_ref(nt, id, "receiver")))) continue;
    if (!elem_nil_reach_expr(c, nt_ref(nt, id, "receiver"))) nn_mark(id, NNB_INB);
  }
}

/* The program's shape, which the facts' rounds share: parents, contexts,
   statement positions, loops, every occurrence of each local and ivar. */
static int *nn_roots; static int nn_nroots, nn_croots;
static const Compiler *nn_struct_c;
static const NodeTable *nn_struct_nt;
static int nn_struct_count = -1, nn_struct_nclasses = -1, nn_struct_nscopes = -1;
static unsigned nn_struct_ver, nn_struct_sgen, nn_struct_shape, nn_struct_sc_edit, nn_struct_lgen;
static unsigned long nn_struct_edits;
static int nn_struct_full;
static void nn_structure(Compiler *c) {
  const NodeTable *nt = c->nt;
  if (nn_cap != nt->count) nn_alloc(nt->count);
  nn_struct_c = c; nn_struct_nt = nt;
  nn_struct_count = nt->count; nn_struct_ver = nt->version; nn_struct_edits = nt->edits;
  nn_struct_nclasses = c->nclasses; nn_struct_nscopes = c->nscopes;
  nn_struct_sgen = comp_scope_index_gen(); nn_struct_shape = comp_class_shape_gen();
  nn_struct_sc_edit = c->scope_edit_gen; nn_struct_lgen = comp_locals_gen();
  nn_struct_full = 1;
  size_t n = (size_t)nn_cap + 1;
  memset(nn_retry, 0, n); memset(nn_jump, 0, n); memset(nn_defbody, 0, n);
  memset(nn_ctxdep, 0, sizeof(int) * n); memset(nn_seq, 0, sizeof(int) * n); memset(nn_send, 0, sizeof(int) * n);
  for (size_t i = 0; i < n; i++) { nn_stlist[i] = -1; nn_ctxpar[i] = -1; nn_loopout[i] = -1; nn_ctx[i] = -1; nn_par[i] = -1; }
  nn_reset();
  nn_seqc = 0;
  /* frames: every program body, class body and method body, once each */
  unsigned char *done = sp_xcalloc(n, 1);
  nn_nroots = 0;
#define NN_ROOT(b) do { int _b = (b); if (_b >= 0 && _b < nn_cap && !done[_b]) { done[_b] = 1; \
    nn_push(&nn_roots, &nn_nroots, &nn_croots, _b); } } while (0)
  NT_FOREACH_KIND(nt, NK_ProgramNode, p) NN_ROOT(nt_ref(nt, p, "statements"));
  NT_FOREACH_KIND(nt, NK_ClassNode, p) NN_ROOT(nt_ref(nt, p, "body"));
  NT_FOREACH_KIND(nt, NK_ModuleNode, p) NN_ROOT(nt_ref(nt, p, "body"));
  NT_FOREACH_KIND(nt, NK_SingletonClassNode, p) NN_ROOT(nt_ref(nt, p, "body"));
  NT_FOREACH_KIND(nt, NK_DefNode, p) {
    int pr = nt_ref(nt, p, "parameters");
    if (pr >= 0 && pr < nn_cap && !done[pr]) { done[pr] = 1; nn_cur_frame = pr; nn_pre(c, pr, -1, -1, -1, 0); }
    int body = nt_ref(nt, p, "body");
    const char *dn = nt_str(nt, p, "name");
    if (body >= 0 && body < nn_cap) nn_defbody[body] = dn && sp_streq(dn, "initialize") ? 2 : 1;
    NN_ROOT(body);
  }
#undef NN_ROOT
  free(done);
  for (int i = 0; i < nn_nroots; i++) { nn_cur_frame = nn_roots[i]; nn_pre(c, nn_roots[i], -1, -1, -1, 0); }
  nn_vars_shape(c);
  nn_global_flags_sync(c);
}

/* The facts themselves, which depend on the marks: the writes that can leave
   each local nil, the flags, the walk, the nil-free arrays. */
static void nn_facts(Compiler *c) {
  size_t n = (size_t)nn_cap + 1;
  memset(nn_flags, 0, n);
  memset(nn_cand, 0, sizeof(int) * n);
  nn_nfcand = 0;
  nn_vars_facts(c);
  for (int i = 0; i < nn_nroots; i++) {
    NNF f; memset(&f, 0, sizeof f);
    nn_nlog = 0;
    nn_visit(c, nn_roots[i], &f, -1);
  }
  nn_mark_fcands(c);
}

static void nn_compute_now(Compiler *c, int reuse) {
  const NodeTable *nt = c->nt;
  nn_busy = 1;
  mtab_enter(c);   /* (whole-program facts) */
  int struct_ok = nn_struct_full && nn_struct_c == c && nn_struct_nt == nt &&
                  nn_struct_count == nt->count && nn_struct_ver == nt->version &&
                  nn_struct_edits == nt->edits && nn_struct_nclasses == c->nclasses &&
                  nn_struct_nscopes == c->nscopes && nn_struct_sgen == comp_scope_index_gen() &&
                  nn_struct_shape == comp_class_shape_gen() && nn_struct_sc_edit == c->scope_edit_gen &&
                  nn_struct_lgen == comp_locals_gen();
  if (!(reuse && nn_struct_full && nn_struct_count == nt->count) && !struct_ok) nn_structure(c);
  else nn_global_flags_sync(c);
  nn_facts(c);
  mtab_leave(c);
  nn_done_epoch = nn_epoch;
  nn_busy = 0;
  nn_ready = 1;
}

/* Compute nil/sign facts for one frame (DefNode, or a local-free Class/Module/
   SingletonClass/Program body) during lazy inference, avoiding whole-program
   nn_structure + nn_visit across thousands of unrelated methods. */
static int nn_ensure_node(int id) {
  if (nn_busy) return 0;
  if (!nn_inferring) return nn_ready;
  if (!nn_c) return 0;
  if (nn_done_epoch == nn_epoch) return nn_ready;
  Compiler *c = nn_c;
  const NodeTable *nt = c->nt;
  if (id < 0 || id >= nt->count) return 0;
  if (nn_cap != nt->count) nn_alloc(nt->count);
  if (nn_part_c != c || nn_part_nt != nt || nn_part_epoch != nn_epoch ||
      nn_part_count != nt->count || nn_part_ver != nt->version || nn_part_edits != nt->edits) {
    nn_part_c = c; nn_part_nt = nt; nn_part_epoch = nn_epoch;
    nn_part_count = nt->count; nn_part_ver = nt->version; nn_part_edits = nt->edits;
    if (++nn_part_gen == 0) {
      memset(nn_frame_gen, 0, sizeof(uint32_t) * ((size_t)nn_alloc_cap + 1));
      nn_part_gen = 1;
    }
  }
  const int *par = nt_parents((NodeTable *)nt);
  const int *nref = nt->par_nref;
  int fr = id, owner = -1, shared = 0;
  for (int p = id, steps = 0; p >= 0 && p < nt->count && steps <= nt->count; steps++) {
    NodeKind pk = nt_kind(nt, p);
    if (nt_is_scope_owner_kind(pk) || pk == NK_ProgramNode) { owner = p; break; }
    if (nref && nref[p] > 1) { shared = 1; break; }
    fr = p;
    p = par[p];
  }
  if (!shared && owner >= 0) {
    NodeKind ok = nt_kind(nt, owner);
    int pr = -1, body = -1;
    if (ok == NK_DefNode) {
      pr = nt_ref(nt, owner, "parameters");
      body = nt_ref(nt, owner, "body");
      if (fr == pr) return 0;   /* nn_visit never walks DefNode parameters */
    } else if (ok == NK_ClassNode || ok == NK_ModuleNode || ok == NK_SingletonClassNode) {
      body = nt_ref(nt, owner, "body");
    } else if (ok == NK_ProgramNode) {
      body = nt_ref(nt, owner, "statements");
    }
    if (fr == body && fr >= 0 && fr < nn_cap) {
      if (nn_frame_gen[fr] == nn_part_gen) return 1;
      nn_busy = 1;
      nn_struct_full = 0;
      mtab_enter(c);
      nn_global_flags_sync(c);
      nn_reset();
      nn_seqc = 0;
      nn_nfcand = 0;
      if (pr >= 0 && pr < nn_cap) { nn_cur_frame = pr; nn_pre(c, pr, -1, -1, -1, 0); }
      const char *dn = ok == NK_DefNode ? nt_str(nt, owner, "name") : NULL;
      nn_defbody[fr] = ok == NK_DefNode ? (dn && sp_streq(dn, "initialize") ? 2 : 1) : 0;
      nn_cur_frame = fr;
      nn_pre(c, fr, -1, -1, -1, 0);
      if (ok != NK_DefNode && nn_nvars > 0) {
        /* Non-DefNode frame has locals that may share c->scopes[0] across
           frames: fall back to full nn_compute_now for exactness. */
        mtab_leave(c);
        nn_busy = 0;
        nn_compute_now(c, 0);
        return nn_ready;
      }
      nn_vars_shape(c);
      nn_vars_facts(c);
      NNF f; memset(&f, 0, sizeof f);
      nn_nlog = 0;
      nn_visit(c, fr, &f, -1);
      nn_mark_fcands(c);
      nn_frame_gen[fr] = nn_part_gen;
      mtab_leave(c);
      nn_busy = 0;
      return 1;
    }
  }
  nn_compute_now(c, 0);
  return nn_ready;
}

/* The facts for a round of the nullable marking. The tree does not change
   across its rounds, so only the first one walks its shape. */
void nn_compute(Compiler *c, int round) {
  nn_c = c;
  nn_inferring = 0;
  nn_epoch++;
  nn_compute_now(c, round > 0);
}

/* A new round of type inference: the facts are recomputed when first asked. */
void nn_inference_round(Compiler *c) {
  nn_c = c;
  nn_inferring = 1;
  nn_epoch++;
}

/* a String operand that is never nil: a literal */
static int nn_str_literal(const NodeTable *nt, int n) {
  NodeKind k = n >= 0 ? nt_kind(nt, n) : NK_NONE;
  return k == NK_StringNode || k == NK_InterpolatedStringNode;
}

/* Is call v a native class's method (a package's native_method) declared
   to answer a plain Integer or Float? */
int native_call_ret_plain_num(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  if (v < 0 || nt_kind(nt, v) != NK_CallNode) return 0;
  int r = nt_ref(nt, v, "receiver");
  const char *nm = nt_str(nt, v, "name");
  if (r < 0 || !nm) return 0;
  TyKind rt = comp_ntype(c, r);
  if (!ty_is_object(rt)) return 0;
  int cid = ty_object_class(rt);
  if (cid < 0 || cid >= c->nclasses || !c->classes[cid].is_native_class) return 0;
  int a = nt_ref(nt, v, "arguments"), an = 0;
  if (a >= 0) nt_arr(nt, a, "arguments", &an);
  int nmi = comp_native_method_find(c, cid, nm, an, 0);
  if (nmi < 0 || !c->native_methods[nmi].ret) return 0;
  return sp_streq(c->native_methods[nmi].ret, "int") || sp_streq(c->native_methods[nmi].ret, "float");
}

/* Is call v a class-level accessor's reader (`class << self; attr_reader
   :x; end`) reading a class-level @x that holds an Integer or a Float? Such
   a slot starts nil and may be set to nil by its writer, which no flow the
   analysis follows rules out: its read is nil where CRuby's is. The
   receivers sg_accessor_type answers: the class's constant, self in a class
   method or body, and self.class in an instance method of a class with no
   subclass. */
static int sg_civ_reader_call(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, v, "name");
  int r = nt_ref(nt, v, "receiver");
  if (!nm || r < 0 || nt_ref(nt, v, "arguments") >= 0) return 0;
  int ci = -1;
  NodeKind rk = nt_kind(nt, r);
  if (nt_is_const_ref_kind(rk)) {
    ci = const_node_class_index(c, r);
  }
  else {
    Scope *s = comp_scope_of(c, v);
    if (!s || s->class_id < 0) return 0;
    if (rk == NK_SelfNode && s->is_cmethod) ci = s->class_id;
    else if (rk == NK_CallNode && nt_name_is(nt, r, SYM_CLASS) &&
             nt_ref(nt, r, "receiver") >= 0 && nt_kind(nt, nt_ref(nt, r, "receiver")) == NK_SelfNode &&
             !s->is_cmethod && !class_has_subclass(c, s->class_id))
      ci = s->class_id;
  }
  if (ci < 0) return 0;
  ClassInfo *cls = &c->classes[ci];
  const char *rn = comp_resolve_cm_alias_at(c, ci, nm, NULL);
  if (!rn) rn = nm;
  if (!comp_is_sg_reader(cls, rn) || !comp_is_sg_civ(cls, rn)) return 0;
  const char *ivn = ivar_name_of(rn);
  int ivi = comp_ivar_index(cls, ivn);
  return ivi >= 0 && (ty_is_int_or_float(cls->ivar_types[ivi]));
}

static inline TyKind nn_node_type(Compiler *c, int id);
typedef struct { Compiler *c; int root; } NilIntWalk;
/* a value position of nullable_int_value: an absent arm is nil, a walk that
   gave up may be, and the left side of `||` only answers when truthy. */
static int nullable_int_leaf(const VpLeaf *leaf, void *ud) {
  NilIntWalk *w = ud;
  if (leaf->reach & VPR_TRUTHY) return 0;
  if (leaf->kind == VPK_NIL || leaf->kind == VPK_GAVE_UP) return 1;
  if (leaf->kind == VPK_JUMP || leaf->node == w->root) return 0;
  /* (an arm that raises gives no value: cplan_diverges) */
  if (cplan_diverges(w->c, leaf->node, -1, -1)) return 0;
  if (leaf->parent >= 0 && nt_is_logical_op_kind(nt_kind(w->c->nt, leaf->parent)) &&
      ty_is_nil_or_void(nn_node_type(w->c, leaf->node))) return 1;
  return nullable_int_value(w->c, leaf->node);
}
/* Once repr_seal() has run, settled (and view-overridden) node types are
   already in c->ntype / view stack, so nullable_int_value reads comp_ntype
   directly instead of re-entering infer_type(). */
static inline TyKind nn_node_type(Compiler *c, int id) {
  return c->repr_sealed ? comp_ntype(c, id) : infer_type(c, id);
}
/* Under promote an Integer that may grow past 63 bits is boxed: `o.to_i` (or
   to_int) of a boxed o, where no class of the program defines the name, is
   such an Integer, never nil, as the default mode's sp_int is. */
static int nn_promote_integer(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  if (!g_promote_mode || v < 0 || nt_kind(nt, v) != NK_CallNode || nt_ref(nt, v, "arguments") >= 0 ||
      nt_ref(nt, v, "receiver") < 0 || nt_ref(nt, v, "block") >= 0 || nt_safe_nav(nt, v)) return 0;
  const char *nm = nt_str(nt, v, "name");
  if (!nm || !(sp_streq(nm, "to_i") || sp_streq(nm, "to_int")) || an_user_defines_method(c, nm)) return 0;
  return nn_node_type(c, v) == TY_POLY;
}
/* A MatchData offset can carry nil regardless of its selector's form. A
   boxed call reaches that builtin when its name and arity select this face
   and the receiver can reach its builtin arm. The rows own the result contract. */
int an_matchdata_opt_int(Compiler *c, int call, TyKind rt, const char *name, int argc) {
  if (rt != TY_MATCHDATA && (rt != TY_POLY || ty_poly_handle_face_args(name, argc) != TY_MATCHDATA))
    return 0;
  const BuiltinOp *op = bop_find(TY_MATCHDATA, name, argc, nt_ref(c->nt, call, "block") >= 0);
  if (!op || op->result != TY_INT || !(op->flags & BOPF_MAY_NIL)) return 0;
  CallPlan plan = c->repr_sealed ? cplan_user(c, call) : cplan_user_fresh(c, call);
  if (plan.dispatch == CP_NONE) return 1;
  return rt == TY_POLY && (plan.dispatch == CP_SWITCH || plan.dispatch == CP_PER_ARM) &&
         cls_fact_may_hold_builtin(c, nt_ref(c->nt, call, "receiver"), CORE_MATCHDATA);
}
int nullable_int_value(Compiler *c, int v) {
  return nullable_int_value_for(c, v, -1);
}
static int niv_ivar_read(Compiler *c, const NodeTable *nt, int v) {
  Scope *s = comp_scope_of(c, v);
  int cid = s ? s->class_id : -1;
  /* inside an instance_eval / exec splice the ivar is the receiver's;
     a receiver of no class of the program's has none: nil */
  if (ie_nonobj_node(c, v)) return 1;
  if (ie_class_of(c, v) >= 0) cid = ie_class_of(c, v);
  const char *ivname = nt_str(nt, v, "name");
  /* a class or module body's own ivar, nil until its first write */
  int bcid = -1;
  if (cid < 0 && s && !s->is_cmethod && holder_ivar_side(c, v, &bcid) == IVS_CLASS &&
      bcid >= 0 && bcid != c->toplevel_class) {
    int biv = comp_ivar_index(&c->classes[bcid], ivname);
    return biv >= 0 && (ty_is_int_or_float(c->classes[bcid].ivar_types[biv]) ||
                        c->classes[bcid].ivar_types[biv] == TY_POLY) &&
           !nn_ivar_read_nonnil(c, v);
  }
  if (cid < 0) cid = c->toplevel_class;
  if (cid < 0 || cid >= c->nclasses) return 0;
  ClassInfo *ci = &c->classes[cid];
  int iv = comp_ivar_index(ci, ivname);
  /* a splice's receiver class that never writes the ivar reads it nil */
  if (iv < 0 && ie_class_of(c, v) >= 0) {
    int has = 0;
    for (int k = cid, hop = 0; k >= 0 && !has && hop < 64; k = c->classes[k].parent, hop++)
      has = comp_ivar_index(&c->classes[k], ivname) >= 0;
    if (!has) return 1;
  }
  /* a class method's read is the class object's own ivar, nil until its first write */
  if (iv >= 0 && s && s->is_cmethod && ie_class_of(c, v) < 0 && cid != c->toplevel_class &&
      comp_ivar_on(ci, iv, IVS_CLASS) && comp_ivar_on(ci, iv, IVS_INST) &&
      ty_is_int_or_float(ci->ivar_types[iv]) && !nn_ivar_read_nonnil(c, v))
    return 1;
  /* the main object's ivar, read at the top level: nil until a load-phase write */
  if (iv >= 0 && cid == c->toplevel_class && s && prog_is_top_scope(c, s) && ie_class_of(c, v) < 0 &&
      ty_is_int_or_float(ci->ivar_types[iv]) && !nn_ivar_read_nonnil(c, v)) {
    LoadPoint p = elab_point_of(c, v);
    if (p.region < 0 || elab_written_before(c, ELAB_MAIN_IVAR, ivname, p) != ELAB_YES) return 1;
  }
  /* ...and in a method of main's: nil where the method may run ahead of one */
  if (iv >= 0 && cid == c->toplevel_class && s && !prog_is_top_scope(c, s) && ie_class_of(c, v) < 0 &&
      ci->ivar_types[iv] == TY_INT && !nn_ivar_read_nonnil(c, v) && !main_ivar_seeded_before_methods(c, ivname))
    return 1;
  return iv >= 0 && (ci->ivar_nullable_int[iv] || ci->ivar_types[iv] == TY_POLY) &&
         !nn_ivar_read_nonnil(c, v);
}

static int niv_const_writes_nullable(Compiler *c, const NodeTable *nt, int head, int only_write) {
  int nw = 0;
  for (int w = head; w >= 0; w = const_writes_next(c, w))
    if (!only_write || nt_kind(nt, w) == NK_ConstantWriteNode) nw++;
  if (nw == 0) return 0;
  int wb[16], *ws = nw <= 16 ? wb : sp_xmalloc(sizeof(int) * (size_t)nw);
  int at = nw;
  for (int w = head; w >= 0; w = const_writes_next(c, w))
    if (!only_write || nt_kind(nt, w) == NK_ConstantWriteNode) ws[--at] = w;
  int r = 0;
  for (int i = 0; i < nw && !r; i++) r = nullable_int_value(c, nt_ref(nt, ws[i], "value"));
  if (ws != wb) free(ws);
  return r;
}

static int niv_const_read(Compiler *c, const NodeTable *nt, int v) {
  const char *cn = const_key_at(c, v);
  LocalVar *k = cn ? comp_const(c, cn) : NULL;
  if (!k) return 0;
  if (k->type == TY_NIL && const_path_reaches_leaf_const(c, v)) return 1;
  if (k->type != TY_INT && k->type != TY_FLOAT && k->type != TY_POLY) return 0;
  /* (`MAX = Other::MAX` reads the constant it writes: cap recursion depth) */
  static int deep;
  if (deep > 8) return 0;
  deep++;
  int r = niv_const_writes_nullable(c, nt, const_writes_head(c, cn), 1);
  if (!r) r = niv_const_writes_nullable(c, nt, const_path_writes_head(c, cn), 0);
  deep--;
  return r;
}

static int niv_super_call(Compiler *c, const NodeTable *nt, int v) {
  Scope *ss = comp_scope_of(c, v);
  int tmi = ss ? cplan_super_target(c, v, ss, NULL) : -1;
  if (tmi >= 0 && c->scopes[tmi].ret_nullable_int) return 1;
  int blk = nt_ref(nt, v, "block"), bb = -1;
  if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) bb = nt_ref(nt, blk, "body");
  else if (blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode) {
    int e = nt_ref(nt, blk, "expression");
    if (e >= 0 && nt_kind(nt, e) == NK_LambdaNode) bb = nt_ref(nt, e, "body");
    else if (e >= 0 && nt_kind(nt, e) == NK_CallNode && nt_ref(nt, e, "receiver") < 0 &&
             nt_name_is2(nt, e, SYM_PROC_M, SYM_LAMBDA)) {
      int pb = nt_ref(nt, e, "block");
      if (pb >= 0 && nt_kind(nt, pb) == NK_BlockNode) bb = nt_ref(nt, pb, "body");
    }
  }
  if (bb >= 0 && tmi >= 0 && c->scopes[tmi].yields) {
    int n = 1;
    const int *st = nt_kind(nt, bb) == NK_StatementsNode ? nt_arr(nt, bb, "body", &n) : &bb;
    if (n <= 0) return 1;
    if (nullable_int_value(c, st[n - 1])) return 1;
  }
  return 0;
}

static int niv_cmp_call(Compiler *c, const NodeTable *nt, int v) {
  int cr = nt_ref(nt, v, "receiver"), can = 0;
  const int *cav = nt_call_args(nt, v, &can);
  if (cr >= 0 && cav && can == 1) {
    TyKind lt = nn_node_type(c, cr), at = nn_node_type(c, cav[0]);
    int num_l = lt == TY_INT || lt == TY_FLOAT || lt == TY_BIGINT || lt == TY_RATIONAL || nn_promote_integer(c, cr);
    int num_r = at == TY_INT || at == TY_FLOAT || at == TY_BIGINT || at == TY_RATIONAL || nn_promote_integer(c, cav[0]);
    int flo = lt == TY_FLOAT || at == TY_FLOAT;
    int str_lit = nn_str_literal(nt, cr) && nn_str_literal(nt, cav[0]);
    if (num_l && num_r && (nullable_int_value(c, cr) || nullable_int_value(c, cav[0]))) return 1;
    if ((lt == TY_BIGINT && at == TY_RATIONAL && nt_kind(nt, cr) != NK_IntegerNode) ||
        (at == TY_BIGINT && lt == TY_RATIONAL && nt_kind(nt, cav[0]) != NK_IntegerNode)) return 1;
    if (num_l && num_r && ((lt == TY_BIGINT && nn_bigint_can_be_nil(nt, cr)) ||
                           (at == TY_BIGINT && nn_bigint_can_be_nil(nt, cav[0])))) return 1;
    if ((num_l && num_r && !flo) || (lt == TY_STRING && at == TY_STRING && str_lit) ||
        (lt == TY_SYMBOL && at == TY_SYMBOL) || (lt == TY_TIME && at == TY_TIME)) return 0;
  }
  return 1;
}

static int niv_attr_reader_nullable(Compiler *c, int v, int cid, const char *cn, int *matched_attr) {
  MethodLookup rml = { .def_class = -1 };
  if (cid < 0 || !call_attr_target(c, v, cid, cn, 0, &rml)) {
    if (matched_attr) *matched_attr = 0;
    return 0;
  }
  if (matched_attr) *matched_attr = 1;
  int k = rml.def_class >= 0 ? rml.def_class : cid;
  SP_NAME(ivbn);
  const char *ivb = sp_namef(&ivbn, "@%s", comp_resolve_alias(c, cid, cn));
  int iv = comp_ivar_index(&c->classes[k], ivb);
  TyKind ivt = iv >= 0 ? c->classes[k].ivar_types[iv] : TY_UNKNOWN;
  if (ty_is_int_or_float(ivt) && (c->classes[k].ivar_nullable_int[iv] || allocated_without(c, k, ivb))) return 1;
  /* Struct/Data members are populated by their constructor, not `def initialize`. */
  if (ivt == TY_FLOAT && !((c->classes[k].is_struct || c->classes[k].is_data) && iv < c->classes[k].nmembers) &&
      !ivar_assigned_in_initialize(c, k, ivb)) return 1;
  return 0;
}

static int niv_call_block_nullable(Compiler *c, const NodeTable *nt, int v,
                                   const char *cn, int rcv) {
  /* Array#fetch / Hash#fetch answers its default arg or block value on miss (#12223) */
  if (rcv >= 0 && cn && sp_streq(cn, "fetch") &&
      (ty_is_array(nn_node_type(c, rcv)) || ty_is_hash(nn_node_type(c, rcv)))) {
    int fn; const int *fav = nt_call_args(nt, v, &fn);
    if (fn == 2 && nullable_int_value(c, fav[1])) return 1;
    int ft = call_block_tail(c, v);
    if (fn == 1 && ft >= 0 && nullable_int_value(c, ft)) return 1;
  }
  /* reduce/inject, Mutex#synchronize, and File.open answer their block's value */
  if (cn && is_reduce_alias(cn)) {
    int ft = call_block_tail(c, v);
    if (ft >= 0 && nullable_int_value(c, ft)) return 1;
  }
  if (cn && sp_streq(cn, "synchronize") && rcv >= 0 && nt_ref(nt, v, "arguments") < 0 &&
      (nn_node_type(c, rcv) == TY_MUTEX || nn_node_type(c, rcv) == TY_POLY)) {
    int ft = call_block_tail(c, v);
    if (ft >= 0 && nullable_int_value(c, ft)) return 1;
  }
  if (file_open_answer_block(c, v) >= 0) {
    int ft = call_block_tail(c, v);
    if (ft >= 0 && nullable_int_value(c, ft)) return 1;
  }
  /* then/yield_self and instance_eval/instance_exec answer their block or forwarded &b */
  if (cn && (is_then_alias(cn) || is_instance_eval_family(cn))) {
    int ft = call_block_tail(c, v);
    if (ft >= 0 && nullable_int_value(c, ft)) return 1;
    int lb = nt_ref(nt, v, "block");
    if (lb >= 0 && nt_kind(nt, lb) == NK_BlockNode && block_jumps_nil(c, lb)) return 1;
    Scope *fs = ft < 0 && call_forwards_own_block(c, v) ? comp_scope_of(c, v) : NULL;
    YieldAsk ask;
    if (fs && yield_ask_enter(&ask, (int)(fs - c->scopes), YA_NIL)) {
      int tails[64], null = 0;
      int sv_ybn = yield_block_tails_next;
      yield_block_tails_next = is_instance_eval_family(cn) ? 2 : 1;
      int n = yield_block_tails(c, (int)(fs - c->scopes), tails, (int)(sizeof tails / sizeof tails[0]));
      yield_block_tails_next = sv_ybn;
      if (n >= (int)(sizeof tails / sizeof tails[0])) null = 1;
      for (int i = 0; i < n && !null; i++)
        null = nt_kind(nt, tails[i]) == NK_BreakNode ? jump_value_nil(c, tails[i])
                                                     : nullable_int_value(c, tails[i]);
      yield_ask_leave(&ask);
      if (null) return 1;
    }
  }
  if (rcv >= 0 && cn && is_find_alias(cn) && nullable_int_elem_expr(c, rcv)) return 1;
  return 0;
}

static int niv_call_target_nullable(Compiler *c, const NodeTable *nt, int v,
                                    const char *cn, int rcv, int builtin_call) {
  int mi = !cn ? -1 : rcv < 0 ? comp_self_call_mi(c, v, cn) : cplan_reopen_binding(cplan_user_fresh(c, v));
  if (v == builtin_call || cplan_builtin_call(c, v)) return 0;
  if (mi < 0 && cn && rcv >= 0) {
    TyKind rt = nn_node_type(c, rcv);
    if (ty_is_object(rt)) {
      int ocid = ty_object_class(rt), matched_attr = 0;
      if (niv_attr_reader_nullable(c, v, ocid, cn, &matched_attr)) return 1;
      if (!matched_attr && call_target(c, v, ocid, cn, 0, NULL) < 0) {
        ClassInfo *sci = NULL;
        int sm = struct_member_slot(c, ocid, cn, &sci);
        if (sm >= 0 && (sci->ivar_nullable_int[sm] ||
                        (ty_is_int_or_float(sci->ivar_types[sm]) &&
                         allocated_without(c, (int)(sci - c->classes), sci->ivars[sm]))))
          return 1;
      }
      mi = call_target(c, v, ocid, cn, 0, NULL);
      if (mi < 0 && cplan_subclass_dispatch(c, v, ocid, cn)) {
        const CallPlan sp = cplan_user_fresh(c, v);
        return cplan_plan_root_switch(c, &sp, ocid) ? root_switch_nullable(c, v, &sp, cn) : poly_dispatch_nullable(c, v, cn);
      }
    } else if (nt_is_const_ref_kind(nt_kind(nt, rcv))) {
      int rci = const_node_class_index(c, rcv);
      if (rci >= 0) mi = call_target(c, v, rci, cn, CT_CMETHOD, NULL);
      if (mi < 0) mi = class_reopen_cmethod(c, v, rcv, cn);
    } else if (rt == TY_POLY && !cplan_builtin_call(c, v)) {
      return poly_dispatch_nullable(c, v, cn);
    } else if (rt == TY_EXCEPTION) {
      int argc; nt_call_args(nt, v, &argc);
      if (exc_attr_written(c, cn, argc)) return poly_dispatch_nullable(c, v, cn);
    } else if (rt == TY_CLASS) {
      int argc, n, has_arm = 0;
      const int *argv = nt_call_args(nt, v, &argc);
      int splat = nt_argv_splat_count(nt, argv, argc);
      const PolyCand *arms = comp_self_class_root(c, rcv) >= 0 ? comp_cmethod_candidates_at(c, v, cn, &n)
                                                               : comp_cmethod_candidates(c, cn, &n);
      for (int i = 0; i < n; i++) {
        if (!comp_cv_arm_class(c, arms[i].cls)) continue;
        int kmi = cplan_cand_target(c, v, cn, &arms[i], CT_CMETHOD);
        if (kmi < 0) continue;
        has_arm = 1;
        if (c->scopes[kmi].ret_nullable_int && cplan_cls_arm_takes(c, v, kmi, argc, splat)) return 1;
      }
      if (has_arm && class_recv_is_dynamic(c, rcv) && nt_ref(nt, v, "block") < 0) {
        CplanClsFallback f = cplan_cls_value_fallback(c, v, cn, argc, splat);
        if (f.kind == CF_CALL && c->scopes[f.mi].ret_nullable_int) return 1;
      }
    } else if (rt == TY_BOOL) {
      int btm, bfm;
      if (cplan_bool_sides(c, v, &btm, &bfm) &&
          ((btm >= 0 && c->scopes[btm].ret_nullable_int) ||
           (bfm >= 0 && c->scopes[bfm].ret_nullable_int))) return 1;
    }
  }
  if (mi < 0 && rcv >= 0 && cn && nt_kind(nt, rcv) == NK_SelfNode)
    mi = call_target(c, v, -1, cn, CT_TOP, NULL);
  if (mi >= 0 && c->scopes[mi].ret_nullable_int) return 1;
  /* Re-derive bare attr_reader nullability directly from ivar_nullable_int (K-017). */
  if (rcv < 0 && cn) {
    Scope *cs = comp_scope_of(c, v);
    if (cs && cs->class_id >= 0 && niv_attr_reader_nullable(c, v, cs->class_id, cn, NULL)) return 1;
  }
  if (arm_passes_block_on(c, v)) return 1;
  TyKind vt = nn_node_type(c, v);
  if (vt != TY_INT && vt != TY_FLOAT && vt != TY_NIL) return 0;
  if (rcv < 0) {
    if (mi >= 0 && method_answers_nil(&c->scopes[mi])) return 1;
    Scope *ss = comp_scope_of(c, v);
    if (ss && ss->class_id >= 0 && !ss->is_cmethod && an_dispatch_hands_block_nil(c, v, ss->class_id, mi, cn)) return 1;
    return ss && ss->class_id >= 0 &&
           dispatch_answers_nil(c, v, ss->class_id, cn, ss->is_cmethod && mi >= 0 && c->scopes[mi].is_cmethod);
  }
  TyKind rt = nn_node_type(c, rcv);
  if (ty_is_object(rt)) return an_dispatch_hands_block_nil(c, v, ty_object_class(rt), mi, cn) || dispatch_answers_nil(c, v, ty_object_class(rt), cn, 0);
  if (nt_is_const_ref_kind(nt_kind(nt, rcv)))
    return dispatch_answers_nil(c, v, const_node_class_index(c, rcv), cn, 1);
  if (nt_kind(nt, rcv) == NK_CallNode && nt_name_is(nt, rcv, SYM_CLASS) &&
      nt_ref(nt, rcv, "arguments") < 0) {
    int x = nt_ref(nt, rcv, "receiver");
    Scope *ss = x < 0 || nt_kind(nt, x) == NK_SelfNode ? comp_scope_of(c, v) : NULL;
    if (ss && !ss->is_cmethod && ss->class_id >= 0) return dispatch_answers_nil(c, v, ss->class_id, cn, 1);
  }
  return 0;
}

static int niv_call(Compiler *c, const NodeTable *nt, int v, int builtin_call) {
  const char *cn = nt_str(nt, v, "name");
  int rcv = nt_ref(nt, v, "receiver");
  int argc = 0;
  const int *argv = nt_call_args(nt, v, &argc);
  /* `a[i] = v` answers v */
  if (cn && sp_streq(cn, "[]=") && argc >= 2 && rcv >= 0) {
    int sv2 = argv[argc - 1];
    TyKind st2 = nn_node_type(c, sv2);
    return st2 == TY_POLY || st2 == TY_NIL || nullable_int_value(c, sv2);
  }
  /* a present entry of a typed Integer-valued Hash that may hold nil (D3b-ii) */
  if (cn && (sp_streq(cn, "[]") || sp_streq(cn, "fetch") || sp_streq(cn, "dig") || sp_streq(cn, "delete")) &&
      hash_vals_nullable(c, rcv))
    return 1;
  /* Only [] can acquire NNB_INB. Asking on other calls can force a whole-program walk. */
  if (is_aref_name(cn) && nn_index_inbounds(c, v)) return 0;
  if (ty_is_nil_or_void(nn_node_type(c, v))) return 1;
  if (cn && is_bind_call(cn) && rcv >= 0 && nn_node_type(c, rcv) == TY_METHOD) {
    CallPlan bp = cplan_method_call(c, v);
    if (bp.dispatch != CP_SWITCH && bp.mi >= 0 && c->scopes[bp.mi].ret_nullable_int) return 1;
  }
  if (native_call_ret_plain_num(c, v)) return 0;
  if (nt_name_is(nt, v, SYM_CMP)) return niv_cmp_call(c, nt, v);
  if (nullable_int_call_name(cn)) return 1;
  if (nt_name_is(nt, v, SYM_INSTANCE_VARIABLE_SET) && rcv >= 0 && argc == 2 &&
      nullable_int_value(c, argv[1]))
    return 1;
  if (file_stat_nil_call(c, v)) return 1;
  if (rcv >= 0 && cn && nt_ref(nt, v, "arguments") < 0 && (sp_streq(cn, "begin") || sp_streq(cn, "end"))) {
    TyKind brt = nn_node_type(c, rcv);
    int lit = nt_paren_single(nt, rcv);
    int lo = lit >= 0 && nt_kind(nt, lit) == NK_RangeNode ? nt_ref(nt, lit, "left") : -1;
    int hi = lit >= 0 && nt_kind(nt, lit) == NK_RangeNode ? nt_ref(nt, lit, "right") : -1;
    if (lo >= 0) lo = nt_paren_single(nt, lo);
    if (hi >= 0) hi = nt_paren_single(nt, hi);
    int both = lo >= 0 && nt_kind(nt, lo) != NK_NilNode && hi >= 0 && nt_kind(nt, hi) != NK_NilNode;
    if ((brt == TY_RANGE || brt == TY_FLOAT_RANGE) && !both) return 1;
  }
  if (rcv >= 0 && cn && nt_ref(nt, v, "arguments") >= 0 &&
      an_matchdata_opt_int(c, v, nn_node_type(c, rcv), cn, argc))
    return 1;
  if (nn_call_unboxes_nil(c, v) || sg_civ_reader_call(c, v)) return 1;
  if (call_is_setter_assign(nt, v) && argc == 1) return nullable_int_value(c, argv[0]);
  if (elem_miss_call(c, v)) return 1;
  if (rcv >= 0 && elem_returning_call(cn) && nullable_int_elem_expr(c, rcv)) return 1;
  if (rcv >= 0 && cn && is_self_copy(cn) && nt_ref(nt, v, "arguments") < 0 &&
      nt_ref(nt, v, "block") < 0 && cplan_reopen_binding(cplan_user_fresh(c, v)) < 0 &&
      nullable_int_value(c, rcv)) return 1;
  if (rcv >= 0 && cn && sp_streq(cn, "sum") && nt_ref(nt, v, "block") < 0 &&
      argc == 1 && ty_is_num_array(nn_node_type(c, rcv)) && nullable_int_value(c, argv[0]))
    return 1;
  if (rcv >= 0 && cn && is_tap_name(cn) && nt_ref(nt, v, "arguments") < 0 && nt_ref(nt, v, "block") >= 0 &&
      cplan_reopen_binding(cplan_user_fresh(c, v)) < 0 && nullable_int_value(c, rcv))
    return 1;
  if (niv_call_block_nullable(c, nt, v, cn, rcv)) return 1;
  return niv_call_target_nullable(c, nt, v, cn, rcv, builtin_call);
}

int nullable_int_value_for(Compiler *c, int v, int builtin_call) {
  const NodeTable *nt = c->nt;
  if (v < 0) return 0;
  IMEMO_DEP_GLOBAL();
  NodeKind k = nt_kind(nt, v);
  if (k == NK_NilNode) return 1;
  if (k == NK_CallNode && cplan_diverges(c, v, -1, -1)) return 0;
  if (loop_answers_nil(c, v)) return 1;
  switch (k) {
  case NK_ParenthesesNode: case NK_StatementsNode: case NK_ElseNode:
  case NK_IfNode: case NK_UnlessNode: case NK_CaseNode: case NK_CaseMatchNode:
  case NK_BeginNode: case NK_RescueModifierNode: case NK_OrNode: case NK_AndNode:
  case NK_ReturnNode: case NK_NextNode: {
    NilIntWalk w = { c, v };
    return for_each_value_position(nt, v, VP_FOLLOW_RETURN | VP_FOLLOW_NEXT | VP_AND_LEFT | VP_BEGIN_BOTH | VPS_ALL,
                                   nullable_int_leaf, &w);
  }
  case NK_InstanceVariableReadNode:
    return niv_ivar_read(c, nt, v);
  case NK_ClassVariableReadNode:
  case NK_ClassVariableAndWriteNode: {
    ClassInfo *ci = NULL;
    int cv = cvar_slot(c, v, &ci);
    return cv >= 0 && (ci->cvar_nullable_int[cv] || ci->cvar_types[cv] == TY_POLY || ci->cvar_types[cv] == TY_NIL);
  }
  case NK_GlobalVariableReadNode:
  case NK_GlobalVariableAndWriteNode: {
    const char *gn = nt_str(nt, v, "name");
    const char *rn = gn ? comp_resolve_gvar(c, gn + 1) : NULL;
    LocalVar *g = rn ? comp_gvar(c, rn) : NULL;
    if (g && (g->nullable_int || g->type == TY_POLY || g->type == TY_NIL)) return 1;
    return g && (g->type == TY_FLOAT || g->type == TY_INT) && !gvar_seeded_before_read(c, rn);
  }
  case NK_ConstantReadNode:
  case NK_ConstantPathNode:
    return niv_const_read(c, nt, v);
  case NK_YieldNode: {
    Scope *ys = comp_scope_of(c, v);
    int ymi = ys ? (int)(ys - c->scopes) : -1;
    YieldAsk ask;
    if (ymi < 0 || !yield_ask_enter(&ask, ymi, YA_NIL)) return 0;
    int few[64], *tails = few, null = 0;
    int sv_ybn = yield_block_tails_next; yield_block_tails_next = 1;
    int n = yield_block_tails_all(c, ymi, &tails, 64);
    yield_block_tails_next = sv_ybn;
    /* no literal block in sight (an escaping &blk called through the proc ABI):
       its value arrives boxed, so nothing unboxed carries a nil */
    for (int i = 0; i < n && !null; i++) null = nullable_int_value(c, tails[i]);
    yield_ask_leave(&ask);
    if (tails != few) free(tails);
    return null;
  }
  case NK_CallNode:
    return niv_call(c, nt, v, builtin_call);
  case NK_LocalVariableReadNode: {
    const char *rn = nt_str(nt, v, "name");
    Scope *rs = rn ? comp_scope_of(c, v) : NULL;
    LocalVar *rv = rs ? scope_local(rs, rn) : NULL;
    if (rv && rv->nil_only) return 1;
    return rv && rv->nullable_int && !nn_read_nonnil(c, v);
  }
  case NK_LocalVariableAndWriteNode: {
    const char *rn = nt_str(nt, v, "name");
    Scope *rs = rn ? comp_scope_of(c, v) : NULL;
    LocalVar *rv = rs ? scope_local(rs, rn) : NULL;
    return rv && ty_is_int_or_float(rv->type) && rv->nullable_int;
  }
  case NK_InstanceVariableAndWriteNode:
  case NK_IndexAndWriteNode:
  case NK_CallAndWriteNode:
    return 1;
  case NK_CallOrWriteNode: {
    int ov = nt_ref(nt, v, "value");
    return ov < 0 || nullable_int_value(c, ov);
  }
  case NK_LocalVariableOrWriteNode:
  case NK_InstanceVariableOrWriteNode:
  case NK_IndexOrWriteNode:
  case NK_GlobalVariableOrWriteNode:
  case NK_ClassVariableOrWriteNode:
  case NK_ConstantOrWriteNode:
  case NK_ConstantPathOrWriteNode:
  case NK_LocalVariableWriteNode:
  case NK_ClassVariableWriteNode:
  case NK_InstanceVariableWriteNode:
  case NK_GlobalVariableWriteNode:
    return nullable_int_value(c, nt_ref(nt, v, "value"));
  default:
    if (nt_is_super_kind(k)) return niv_super_call(c, nt, v);
    return 0;
  }
}

/* A boxed input can carry nil into an Integer or Float slot even
   when the source has no nullable scalar flag of its own. */
static int scalar_input_may_be_nil(Compiler *c, int v) {
  return comp_ntype(c, v) == TY_POLY || nullable_int_value(c, v);
}

/* Can one of the values a block site passes be an Integer's or a Float's
   nil? Asked of every site before its block is typed again below, so the
   common program -- no site passes one -- pays for this walk alone. */
/* Under --int-overflow=promote an Integer variable that can hold nil is
   widened to the box (an ivar, a local, a parameter, a global, a class
   variable): such a read handed to a block parameter, which keeps its
   Integer type, can be nil. */
int promote_boxed_var_read(Compiler *c, int v) {
  if (v < 0) return 0;
  switch (nt_kind(c->nt, v)) {
  case NK_InstanceVariableReadNode: case NK_GlobalVariableReadNode: case NK_ClassVariableReadNode:
    return comp_ntype(c, v) == TY_POLY;
  case NK_LocalVariableReadNode: {
    /* (by the name's symbol: asked of every value of every block site each round, the name's hash is the table's) */
    SpSymId sym = nt_name_sym(c->nt, v);
    const char *nm = sym ? NULL : nt_str(c->nt, v, "name");
    Scope *s = sym || nm ? comp_scope_of(c, v) : NULL;
    LocalVar *lv = !s ? NULL : sym ? scope_local_sym(c->nt, s, sym) : scope_local(s, nm);
    return (lv && lv->type == TY_POLY) || comp_ntype(c, v) == TY_POLY;
  }
  case NK_CallNode: {
    /* the ivar read through its reader (`yield low`, `yield self.low`) */
    const char *nm = nt_str(c->nt, v, "name");
    int recv = nt_ref(c->nt, v, "receiver"), cid = -1;
    if (!nm || nt_ref(c->nt, v, "arguments") >= 0) return 0;
    if (recv < 0 || nt_kind(c->nt, recv) == NK_SelfNode) {
      Scope *s = comp_scope_of(c, v);
      if (s && !s->is_cmethod) cid = s->class_id;
    }
    else if (ty_is_object(infer_type(c, recv))) cid = ty_object_class(infer_type(c, recv));
    TyKind t;
    return cid >= 0 && attr_reader_ty(c, v, cid, nm, &t) && t == TY_POLY;
  }
  default: return 0;
  }
}

static int site_args_may_be_nil(Compiler *c, const int *av, int an) {
  const NodeTable *nt = c->nt;
  for (int k = 0; k < an; k++) {
    int v = av[k];
    if (v >= 0 && nt_kind(nt, v) == NK_SplatNode) {
      int x = nt_ref(nt, v, "expression");
      int en = 0; const int *el = x >= 0 && nt_kind(nt, x) == NK_ArrayNode ? nt_arr(nt, x, "elements", &en) : NULL;
      if (el && site_args_may_be_nil(c, el, en)) return 1;
      continue;
    }
    TyKind t = comp_ntype(c, v);
    if ((ty_is_int_or_float(t)) && nullable_int_value(c, v)) return 1;
    /* under promote a boxed ivar (an Integer member) can hand its nil too */
    if (g_promote_mode && promote_boxed_var_read(c, v)) return 1;
  }
  return 0;
}

/* The marks a call's arguments hand the parameters of method `mi` it binds:
   an object parameter handed nil, an array one handed an array holding a
   nil, an Integer or Float one handed a value that can be nil -- a
   keyword parameter by the value its key names (`k: nil`). Returns 1 if any
   mark was set. */
/* Is argument `a` a read of a parameter whose default is nil (`port: nil`)?
   The value it hands on can be that nil. */
int arg_reads_nil_default_param(Compiler *c, int a) {
  const NodeTable *nt = c->nt;
  if (a < 0 || nt_kind(nt, a) != NK_LocalVariableReadNode) return 0;
  const char *n = nt_str(nt, a, "name");
  Scope *s = comp_scope_of(c, a);
  for (int k = 0; n && s && s->pdefault && k < s->nparams; k++)
    if (s->pnames[k] && sp_streq(s->pnames[k], n))
      return s->pdefault[k] >= 0 && nt_kind(nt, s->pdefault[k]) == NK_NilNode &&
             /* (a type clone's default is taken only where one of its calls leaves it out) */
             !(s->ts_source && !nil_default_maybe_taken(c, s, k));
  return 0;
}
/* Is argument a (-1: none) a nil an object parameter takes: a literal nil,
   a read of an ivar nothing sets (typed nil from the first round, which no
   later round changes, as a nil a round passes through would), or a
   parameter already holding one (#5088)? */
static int obj_nil_arg(Compiler *c, int a) {
  const NodeTable *nt = c->nt;
  if (a < 0) return 0;
  if (nt_kind(nt, a) == NK_NilNode) return 1;
  if (nt_kind(nt, a) == NK_InstanceVariableReadNode) return infer_type(c, a) == TY_NIL;
  if (nt_kind(nt, a) != NK_LocalVariableReadNode) return 0;
  Scope *as = comp_scope_of(c, a);
  const char *an = nt_str(nt, a, "name");
  LocalVar *al = as && an ? scope_local(as, an) : NULL;
  return al && al->is_param && al->obj_nilable;
}
/* Is every write of local `name` of scope s a nil, or a read of another local of s that holds only that (`t = x;
   x = t`)? 1 when so and one of them writes nil, 0 when another value is written, 2 for copies alone */
static int local_holds_nil_or_copies(Compiler *c, Scope *s, const char *name, int depth) {
  const NodeTable *nt = c->nt;
  static const char *chain[6];   /* (the locals being asked: a copy back into one of them adds nothing) */
  if (!s || !name || depth > 4) return 0;
  for (int i = 0; i < depth; i++) if (sp_streq(chain[i], name)) return 2;
  chain[depth] = name;
  int nil = 0, seen = 0;
  NT_FOREACH_KIND(nt, NK_LocalVariableOrWriteNode, w)
    if (comp_scope_of(c, w) == s && sp_streq(nt_str(nt, w, "name"), name)) return 0;
  NT_FOREACH_KIND(nt, NK_LocalVariableAndWriteNode, w)
    if (comp_scope_of(c, w) == s && sp_streq(nt_str(nt, w, "name"), name)) return 0;
  NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, w) {
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, name) || comp_scope_of(c, w) != s) continue;
    int v = nt_ref(nt, w, "value");
    seen = 1;
    if (v >= 0 && nt_kind(nt, v) == NK_NilNode) { nil = 1; continue; }
    const char *vn = v >= 0 && nt_kind(nt, v) == NK_LocalVariableReadNode ? nt_str(nt, v, "name") : NULL;
    if (!vn || comp_scope_of(c, v) != s) return 0;
    if (sp_streq(vn, name)) continue;
    int r = local_holds_nil_or_copies(c, s, vn, depth + 1);
    if (!r) return 0;
    if (r == 1) nil = 1;
  }
  return !seen ? 0 : nil ? 1 : 2;
}

static int mark_array_param(Compiler *c, LocalVar *p, int a) {
  int changed = 0;
  /* A boxed Array argument converts into the typed parameter
     (sp_poly_as_int_array and its kin), a nil element carried as the
     slot's nil, and nothing marks a box's elements. Only a late widening
     makes the two differ: --int-overflow=promote boxes `[f(1), f(-1)]`
     once f answers poly, after the copy min_by runs in took its
     parameter's type from it, and the nil element read as an Integer. */
  if (!(p->nullable_int_elem & NIE_MARKED) &&
      (nullable_int_elem_expr(c, a) || infer_type(c, a) == TY_POLY_ARRAY || infer_type(c, a) == TY_POLY))
    { p->nullable_int_elem |= NIE_MARKED; changed = 1; }
  /* a nil some other name put into the argument's array is in the
     parameter's: the proved loop read asks (NIE_REACH) */
  if (!(p->nullable_int_elem & NIE_REACH) &&
      elem_nil_reach_expr(c, a))
    { p->nullable_int_elem |= NIE_REACH; changed = 1; }
  /* ... and the other way: the parameter IS the caller's array, so a nil
     the method stores into it (`def add(x, k) = x << h[k]`) is in the
     argument's array too */
  if (p->nullable_int_elem & NIE_STORED)
    changed |= mark_elem_slot(c, a, nie_alias_bits(p->nullable_int_elem));
  return changed;
}
/* Can a splat among the arguments av[0..an) put a nil of an Integer or Float Array in a parameter? `plain`: a nil
   argument that is no splat counts too. */
static int args_spread_nil(Compiler *c, const int *av, int an, int plain) {
  for (int i = 0; i < an; i++) {
    int e = nt_kind(c->nt, av[i]) == NK_SplatNode ? nt_ref(c->nt, av[i], "expression") : -1;
    if (e >= 0 ? ty_is_num_array(infer_type(c, e)) && elem_nil_reach_expr(c, e) : plain && nullable_int_value(c, av[i])) return 1;
  }
  return 0;
}

int mark_nullable_params_of_args(Compiler *c, const int *av, int an, int mi) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  Scope *m = &c->scopes[mi];
  ArgLayout L;
  call_layout(c, m, av, an, &L);
  for (int k = 0; k < m->nparams; k++) {
    int a = layout_plain_arg(c, m, av, &L, k);
    LocalVar *p = m->pnames[k] ? scope_local(m, m->pnames[k]) : NULL;
    /* an element of a splat (`m(*a)`), or of all the arguments gathered: a nil one of them can hold is the parameter's */
    if (a < 0 && p && ty_is_int_or_float(p->type) && !p->nullable_int && (L.from[k] == ARG_ELEM || L.from[k] == ARG_GATHERED) &&
        args_spread_nil(c, av, L.pos_argc, L.gather) && !param_strict(c, mi, k, NULL, NULL)) { p->nullable_int = 1; changed = 1; }
    if (a < 0 || !p) continue;
    /* an object parameter handed nil, or handed one that was (#5088) */
    if (ty_is_object(p->type) && !p->obj_nilable && obj_nil_arg(c, a)) { p->obj_nilable = 1; changed = 1; }
    /* ...or a box, which may hold nil, for a parameter an RBS signature
       types as the class: the boundary check lets nil through, and a call
       on the parameter raises CRuby's NoMethodError for it, where it read
       the nil as the object */
    if (ty_is_object(p->type) && !p->obj_nilable && p->rbs_seeded && infer_type(c, a) == TY_POLY) {
      p->obj_nilable = 1; changed = 1;
    }
    if (ty_is_num_array(p->type)) changed |= mark_array_param(c, p, a);
    /* a mixed parameter boxes the argument's array (mark_boxed_arrays) */
    if (p->type == TY_POLY && nie_boxed_store) changed |= mark_boxed_value(c, a);
    if ((!ty_is_int_or_float(p->type)) || p->nullable_int) continue;
    /* a strict parameter's nil raises at the call: its slot stays plain */
    if (param_strict(c, mi, k, NULL, NULL)) continue;
    if (nullable_int_value(c, a) || arg_reads_nil_default_param(c, a)) { p->nullable_int = 1; changed = 1; continue; }
    /* (a boxed argument the parameter's type took no class from, a local that only ever holds nil copied out and
       back: its nil is the parameter's, as a nil-only local's is) */
    if (infer_type(c, a) == TY_POLY && nt_kind(c->nt, a) == NK_LocalVariableReadNode &&
        local_holds_nil_or_copies(c, comp_scope_of(c, a), nt_str(c->nt, a, "name"), 0) == 1)
      { p->nullable_int = 1; changed = 1; continue; }
    /* an ivar that can be read before anything assigned it, or a parameter
       already carrying one: boxing the parameter has to answer nil (#5085) */
    if (!p->box_nullable && box_nullable_arg(c, a)) { p->box_nullable = 1; changed = 1; }
  }
  /* a keyword parameter takes the value its key names (`k: nil`): an
     Integer or Float one its nil, an object one the nil as the positional
     ones above do */
  int kwh = nt_argv_kwh(nt, av, an);
  for (int k = 0; kwh >= 0 && k < m->nparams; k++) {
    const char *pk = m->pnames[k];
    LocalVar *p = pk ? scope_local(m, pk) : NULL;
    if (!p || !callee_param_is_declared_kwarg(c, m, pk)) continue;
    if (ty_is_num_array(p->type)) {
      int a = ie_kwhash_value(c, kwh, lv_wname(nt, p));
      if (a >= 0) changed |= mark_array_param(c, p, a);
      continue;
    }
    if (p->type == TY_POLY) {
      int a = ie_kwhash_value(c, kwh, lv_wname(nt, p));
      if (a >= 0 && nie_boxed_store) changed |= mark_boxed_value(c, a);
      continue;
    }
    if (ty_is_object(p->type)) {
      if (!p->obj_nilable && obj_nil_arg(c, ie_kwhash_value(c, kwh, lv_wname(c->nt, p)))) { p->obj_nilable = 1; changed = 1; }
      continue;
    }
    if ((!ty_is_int_or_float(p->type)) || p->nullable_int) continue;
    if (nullable_int_value(c, ie_kwhash_value(c, kwh, lv_wname(c->nt, p)))) { p->nullable_int = 1; changed = 1; }
  }
  arg_layout_free(&L);
  return changed;
}

static int mark_nullable_params_of_call(Compiler *c, int id, int mi) {
  int an; const int *av = nt_call_args(c->nt, id, &an);
  return mark_nullable_params_of_args(c, av, an, mi);
}

/* Can an argument of call id, or a keyword's value, be nil, as
   mark_nullable_params_of_call would take it? */
static int nil_arg_value(Compiler *c, int a) {
  return a >= 0 && (obj_nil_arg(c, a) || nullable_int_value(c, a) ||
                    arg_reads_nil_default_param(c, a) || box_nullable_arg(c, a));
}
static int call_has_nil_arg(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int an; const int *av = nt_call_args(nt, id, &an);
  if (args_spread_nil(c, av, an, 0)) return 1;
  for (int i = 0; i < an; i++) {
    if (nil_arg_value(c, av[i])) return 1;
    if (nt_kind(nt, av[i]) != NK_KeywordHashNode) continue;
    int en = 0; const int *els = nt_arr(nt, av[i], "elements", &en);
    for (int e = 0; e < en; e++)
      if (nt_kind(nt, els[e]) == NK_AssocNode && nil_arg_value(c, nt_ref(nt, els[e], "value"))) return 1;
  }
  return 0;
}
/* A builtin `new` at call id binds each initialize the call plan lists for
   the site (cplan_entries): `new(...)` or `self.new(...)` in a class method
   and `self.class.new(...)` in an instance method (a `dup` handing a nil
   on) build the method's class or, run for a subclass, that subclass's; a
   Class value the class facts bound, each class it may hold. Each takes the
   nil an argument can be. The caller's lookup names a constant's class's
   initialize only (mi, skipped here), and the nil reached a parameter left
   plain: refused at emission, or its class's arm left out of a Class-value
   dispatch (ctor_arm_incompat). */
static int mark_nullable_params_of_new(Compiler *c, int id, int mi) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || !is_new_name(nm) || nt_ref(nt, id, "arguments") < 0) return 0;
  int ent[CPT_MAX], ne = cplan_entries(c, id, ent, CPT_MAX), changed = 0;
  for (int j = 0; j < ne; j++)
    if (ent[j] >= 0 && ent[j] != mi) changed |= mark_nullable_params_of_call(c, id, ent[j]);
  /* A Class value the plan cannot list (`k = [A, B][i]; k.new(nil)`) is
     dispatched over every class it may hold, an arm per class whose
     initialize takes the arguments (codegen_call_class.c's boxed `new`):
     each of those initializes takes the nil too, or its arm is left out
     (ctor_arm_incompat) and the class raises NoMethodError `new` */
  int recv = nt_ref(nt, id, "receiver");
  if (ne != CPT_UNKNOWN || recv < 0 || !call_has_nil_arg(c, id)) return changed;
  for (int ci = 0; ci < c->nclasses; ci++) {
    /* the classes the dispatch builds a constructor arm for */
    if (!cplan_new_arm_class(c, recv, ci) || !c->classes[ci].instantiated ||
        comp_class_is_module(c, &c->classes[ci])) continue;
    int initm = cplan_new_arm_initialize(c, id, ci);
    if (initm >= 0 && initm != mi) changed |= mark_nullable_params_of_call(c, id, initm);
  }
  return changed;
}

/* A bare `super` hands each parameter of the method on as the argument of
   the parent's matching one, so a parameter that can hold nil (`b = nil`)
   makes the parent's Integer or Float slot hold its nil too, as the same
   call spelled `super(a, b)` does through mark_nullable_params_of_call. So
   does one only ever given nil, which is boxed by now (nil_only). */
static int zsuper_param_nilable(Scope *s, int idx) {
  LocalVar *src = idx >= 0 && s->pnames[idx] ? scope_local(s, s->pnames[idx]) : NULL;
  return src && (src->nullable_int || src->nil_only);
}
static int mark_nullable_params_of_zsuper(Compiler *c, int id, int mi) {
  Scope *s = comp_scope_of(c, id), *m = &c->scopes[mi];
  int changed = 0, srest = s->rest_idx, opt_seen = 0;
  int gather = srest >= 0 && s->pnames[srest];
  for (int k = 0; k < m->nparams; k++) {
    int own = zsuper_param_source(c, s, m, k);
    int nil = zsuper_param_nilable(s, own);
    /* A method with a rest passes its positionals as one gathered list, and
       which of them a parameter of the parent takes depends on how many
       there are: the layout the types follow (bind_zsuper_params). With
       the rest empty, the last fixed parameters are the ones a parameter
       counted from the end takes, and a parent's parameter after an
       optional takes any of them. */
    if (gather && k != m->rest_idx && k != m->kwrest_idx && m->pnames[k] &&
        !callee_param_is_declared_kwarg(c, m, m->pnames[k])) {
      int optional = m->pdefault && m->pdefault[k] >= 0;
      if (own > srest) opt_seen |= optional;
      else if ((m->rest_idx >= 0 && k > m->rest_idx) || (opt_seen && !optional)) {
        for (int j = 0; j < srest; j++) nil |= zsuper_param_nilable(s, j);
      }
      else {
        opt_seen |= optional;
        if (k < srest && (m->rest_idx < 0 || k < m->rest_idx)) nil |= zsuper_param_nilable(s, k);
      }
    }
    LocalVar *p = m->pnames[k] ? scope_local(m, m->pnames[k]) : NULL;
    if (p && ty_is_num_array(p->type) && own >= 0 && s->pnames[own]) {
      LocalVar *src = scope_local(s, s->pnames[own]);
      if (src && ty_is_num_array(src->type)) {
        int add = src->nullable_int_elem & (NIE_MARKED | NIE_REACH);
        if (add & ~p->nullable_int_elem) { p->nullable_int_elem |= add; changed = 1; }
        if (p->nullable_int_elem & NIE_STORED) {
          int back = nie_alias_bits(p->nullable_int_elem);
          if (back & ~src->nullable_int_elem) { src->nullable_int_elem |= back; changed = 1; }
        }
      }
    }
    if (!nil || !p || (!ty_is_int_or_float(p->type)) ||
        p->nullable_int || param_strict(c, mi, k, NULL, NULL)) continue;
    p->nullable_int = 1; changed = 1;
  }
  return changed;
}

/* A constructor super hands the arguments to initialize on each
   possible receiver. Follow the same targets as parameter inference. */
static int mark_nullable_super_params(Compiler *c, int id, int (*mark)(Compiler *, int, int)) {
  Scope *s = comp_scope_of(c, id);
  if (!s || s->class_id < 0 || !s->name) return 0;
  if (comp_super_is_class_new(c, id)) return visit_super_new_initializers(c, id, s, 0, mark);
  int mi = cplan_super_target(c, id, s, NULL);
  return mi >= 0 ? mark(c, id, mi) : 0;
}

/* Mark the int locals that can hold nil, so codegen gives them a nil flag (an
   oint) and boxes them as nil rather than as a number. Boxing every int
   through the nil check costs ~8% on optcarrot -- every pixel goes through
   it -- so the marking is static and the hot path keeps the plain box. */
/* The instance methods of a program, by name: a boxed receiver's call binds
   every one of its name (mark_nullable_int_locals), looked up once per call
   in every round, so they are sorted once rather than scanned per call. */
typedef struct { const char *name; int mi; } NamedMethod;

static int named_method_cmp(const void *a, const void *b) {
  const NamedMethod *x = a, *y = b;
  int r = strcmp(x->name, y->name);
  return r ? r : x->mi - y->mi;
}

static NamedMethod *instance_methods_by_name(Compiler *c, int *count) {
  NamedMethod *v = sp_xmalloc(sizeof *v * (size_t)(c->nscopes + 1));
  int n = 0;
  for (int k = 1; v && k < c->nscopes; k++)
    if (c->scopes[k].name && !c->scopes[k].is_cmethod && c->scopes[k].class_id >= 0) {
      v[n].name = c->scopes[k].name;
      v[n].mi = k;
      n++;
    }
  if (v) qsort(v, (size_t)n, sizeof *v, named_method_cmp);
  *count = v ? n : 0;
  return v;
}

/* the first entry of `v` (sorted) named `name`, or n */
static int named_method_first(const NamedMethod *v, int n, const char *name) {
  int lo = 0, hi = n;
  while (lo < hi) {
    int mid = lo + (hi - lo) / 2;
    if (strcmp(v[mid].name, name) < 0) lo = mid + 1;
    else hi = mid;
  }
  return lo;
}

/* A5: a Hash literal whose Integer or Float key or value can be nil is
   the boxed-keyed / boxed-valued kind, as a literal nil makes it. The nil
   marks settle after the types, so the literal (and a local it is written
   to, with that local's reads) widens here; a typed key or value slot has no
   nil (nil out of band). */
static int *wnh_bodies, wnh_n, wnh_cap;
static void wnh_note(int body) {
  SP_VEC_ENSURE(wnh_bodies, wnh_cap, wnh_n + 1, 256);
  wnh_bodies[wnh_n++] = body;
}
/* Does a read of local `name` in scope sc hand the hash on whole -- a
   statement list's last value (a method's or block's answer), a `return`,
   another variable's write, an argument of a call other than an output one?
   Its type then reaches slots the late widening cannot retype. */
static int wnh_last_stmt(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int st = id >= 0 && id < nt->count ? par[id] : -1;
  /* not a statement: its value is used */
  if (st < 0 || nt_kind(nt, st) != NK_StatementsNode) return 1;
  if (!vp_is_value_edge(nt, st, id, VPS_NONE)) return 0;
  /* the last statement of the program's own body is run for its effect */
  return !prog_is_root_stmts(c, st);
}
/* Is node n method mi's answer: its body's last statement, or the last
   statement of an `if` / `unless` / `else` arm in that place, or of a `case`
   or `case`/`in` clause, or of a `begin` (its body, each rescue clause, or its
   else, which replaces the body), or the value of a rescue modifier, or an
   operand of an `||` or `&&` (the right operand of an `&&`: its left is the
   value only when falsy, which a Hash is not)? Read through the iterator with
   every shape. */
static int wnh_answer_arm(const VpLeaf *leaf, void *ud) {
  return leaf->kind == VPK_EXPR && leaf->node == *(int *)ud;
}
static int wnh_answer_in(Compiler *c, int at, int n) {
  return at >= 0 && for_each_value_position(c->nt, at, VPS_ALL, wnh_answer_arm, &n);
}
static int wnh_is_answer(Compiler *c, Scope *sc, int n) {
  if (!sc || sc->def_node < 0 || sc->body < 0) return 0;
  return wnh_answer_in(c, sc->body, n);
}
/* A read of `name` that is a value position of sc's body answers the method,
   whether or not it ends a list: an operand of `||`, the expression of a rescue
   modifier. Asked only where the method's return is a Hash, the one the
   widening has to follow; a return of another kind (`seen || {}`) widens the
   local alone. */
typedef struct { Compiler *c; Scope *sc; const char *name; } WnhReads;
static int wnh_answering_read(const VpLeaf *leaf, void *ud) {
  WnhReads *r = ud;
  const NodeTable *nt = r->c->nt;
  if (leaf->kind != VPK_EXPR || nt_kind(nt, leaf->node) != NK_LocalVariableReadNode) return 0;
  const char *rn = nt_str(nt, leaf->node, "name");
  return rn && sp_streq(rn, r->name) && comp_scope_of(r->c, leaf->node) == r->sc;
}
/* Is the variable the write `w` stores into a box (a local or an ivar of the
   poly kind)? */
static int wnh_boxed_target(Compiler *c, int w) {
  const NodeTable *nt = c->nt;
  const char *wn = nt_str(nt, w, "name");
  Scope *ws = comp_scope_of(c, w);
  if (!wn || !ws) return 0;
  if (nt_kind(nt, w) == NK_LocalVariableWriteNode) {
    LocalVar *lv = scope_local(ws, wn);
    return lv && lv->type == TY_POLY;
  }
  if (nt_kind(nt, w) == NK_InstanceVariableWriteNode) {
    int cid = ws->class_id >= 0 ? ws->class_id : c->toplevel_class;
    int iv = cid >= 0 ? comp_ivar_index(&c->classes[cid], wn) : -1;
    return iv >= 0 && c->classes[cid].ivar_types[iv] == TY_POLY;
  }
  return 0;
}
/* Is the write `w` a copy of local `name` into a local of the same scope
   typed as the Hash is (`h = seen`)? Whether the copy itself escapes is
   decided in one batched escape scan across all copy candidates. */
static int wnh_copy_shape(Compiler *c, int w, const char *name, Scope *sc, const char **out_wn) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, w) != NK_LocalVariableWriteNode || !an_value_dropped(c, comp_parent_map(c), w)) return 0;
  int v = nt_paren_single(nt, nt_ref(nt, w, "value"));
  const char *wn = nt_str(nt, w, "name");
  if (v < 0 || nt_kind(nt, v) != NK_LocalVariableReadNode ||
      comp_scope_of(c, w) != sc || !wn || sp_streq(wn, name) || !sp_streq(nt_str(nt, v, "name"), name)) return 0;
  LocalVar *y = scope_local(sc, wn);
  if (!y || y->is_param || y->rbs_seeded || y->type != comp_ntype(c, v) || !ty_is_hash(y->type)) return 0;
  if (out_wn) *out_wn = wn;
  return 1;
}
/* The locals the late widening asks about, sorted by (scope, name), so that a
   walk of the program answers for all of them at once. */
typedef struct {
  Scope *sc;
  const char *name;
  TyKind ht, want;
  int src_idx, checked_mi;
  unsigned char escapes, checked_ok, go, answered, kn, vn;
} WnhSlot;
typedef struct { WnhSlot *v; int n, cap; } WnhSlots;
typedef struct { int w, slot_idx; Scope *sc; const char *name; } WnhCopy;
typedef struct { WnhCopy *v; int n, cap; } WnhCopies;
static int wnh_slot_cmp(const void *a, const void *b) {
  const WnhSlot *x = a, *y = b;
  if (x->sc != y->sc) return x->sc < y->sc ? -1 : 1;
  return strcmp(x->name, y->name);
}
static WnhSlot *wnh_slot_find(const WnhSlots *s, const Scope *sc, const char *name) {
  if (!s->n || !name || !sc) return NULL;
  WnhSlot key = { (Scope *)sc, name, TY_UNKNOWN, TY_UNKNOWN, -1, -1, 0, 0, 0, 0, 0, 0 };
  return bsearch(&key, s->v, (size_t)s->n, sizeof(WnhSlot), wnh_slot_cmp);
}
static void wnh_slots_add_ex(WnhSlots *s, Scope *sc, const char *name, TyKind ht, TyKind want, int kn, int vn) {
  SP_VEC_ENSURE(s->v, s->cap, s->n + 1, 16);
  s->v[s->n++] = (WnhSlot){ sc, name, ht, want, -1, -1, 0, 0, 0, 0, (unsigned char)(kn != 0), (unsigned char)(vn != 0) };
}
static void wnh_slots_add(WnhSlots *s, Scope *sc, const char *name) {
  wnh_slots_add_ex(s, sc, name, TY_UNKNOWN, TY_UNKNOWN, 0, 0);
}
/* Sorts the slots and merges repeats (ORing kn/vn so multiple nullable stores
   to the same local widen both key and value together). */
static void wnh_slots_seal(WnhSlots *s) {
  if (s->n > 1) qsort(s->v, (size_t)s->n, sizeof(WnhSlot), wnh_slot_cmp);
  int k = 0;
  for (int i = 0; i < s->n; i++) {
    if (k == 0 || wnh_slot_cmp(&s->v[k - 1], &s->v[i])) s->v[k++] = s->v[i];
    else { s->v[k - 1].kn |= s->v[i].kn; s->v[k - 1].vn |= s->v[i].vn; }
  }
  s->n = k;
}
static TyKind wnh_widened_kind(TyKind ht, int kn, int vn) {
  TyKind kt = ty_hash_key(ht), vt = ty_hash_val(ht);
  TyKind nk = kn ? TY_POLY : kt, nv = vn ? TY_POLY : vt;
  TyKind want = nk == TY_SYMBOL ? TY_SYM_POLY_HASH : ty_hash_of(nk, nv);
  if (!ty_is_hash(want)) want = nk == TY_STRING ? TY_STR_POLY_HASH : TY_POLY_POLY_HASH;
  return want;
}
/* A leaf of the value written by `w` that reads a slot hands the Hash on
   whole, unless the write is a copy the widening can retype with it. */
typedef struct { Compiler *c; WnhSlots *slots; WnhCopies *copies; int w; } WnhScan;
static int wnh_scan_write_leaf(const VpLeaf *leaf, void *ud) {
  WnhScan *r = ud;
  const NodeTable *nt = r->c->nt;
  if (leaf->kind != VPK_EXPR || nt_kind(nt, leaf->node) != NK_LocalVariableReadNode) return 0;
  Scope *rs = comp_scope_of(r->c, leaf->node);
  const char *rn = nt_str(nt, leaf->node, "name");
  WnhSlot *sl = wnh_slot_find(r->slots, rs, rn);
  if (!sl || sl->escapes) return 0;
  const char *cwn = NULL;
  if (r->copies && wnh_copy_shape(r->c, r->w, rn, rs, &cwn)) {
    SP_VEC_ENSURE(r->copies->v, r->copies->cap, r->copies->n + 1, 16);
    r->copies->v[r->copies->n++] = (WnhCopy){ r->w, (int)(sl - r->slots->v), rs, cwn };
    return 0;
  }
  sl->escapes = 1;
  return 0;
}
/* Marks each of the slots a read of which hands the hash on whole.
   `allow_answer`, when nonzero, lets a read that is its scope's own answer
   (the method's last value, wnh_is_answer; a `return` still escapes) pass, and
   sets `sl->answered` so the caller widens the method's return with the local.
   `copies_out`, when non-NULL, recognizes local copy writes (`h = seen`) and
   resolves all of them in a single second escape pass (no copy chaining),
   returning accepted copies in `*copies_out` so callers retype them with
   their widened sources. */
static void wnh_escape_scan(Compiler *c, WnhSlots *slots, int allow_answer, WnhCopies *copies_out) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  WnhCopies *cp = copies_out;
  NT_FOREACH_KIND(nt, NK_StatementsNode, st) {
    int n = 0; const int *b = nt_arr(nt, st, "body", &n);
    if (n <= 0 || nt_kind(nt, b[n - 1]) != NK_LocalVariableReadNode) continue;
    Scope *rs = comp_scope_of(c, b[n - 1]);
    WnhSlot *sl = wnh_slot_find(slots, rs, nt_str(nt, b[n - 1], "name"));
    if (!sl || sl->escapes) continue;
    if (allow_answer && wnh_is_answer(c, rs, b[n - 1])) { sl->answered = 1; continue; }
    /* a read whose value is dropped (the body of a begin with an `else`, which
       the else's value replaces) hands nothing on */
    if (an_value_dropped(c, par, b[n - 1])) continue;
    /* or one a box takes: `keep = (seen) || {}` with `keep` a box */
    VpUp up;
    if (vp_climb(nt, par, b[n - 1], VP_AND_LEFT | VPS_ALL, &up) == VPU_ENDED && up.parent >= 0 &&
        wnh_boxed_target(c, up.parent)) continue;
    sl->escapes = 1;
  }
  static const NodeKind wk[] = { NK_ReturnNode, NK_LocalVariableWriteNode, NK_InstanceVariableWriteNode,
                                 NK_GlobalVariableWriteNode, NK_ClassVariableWriteNode, NK_CallNode };
  for (size_t q = 0; q < sizeof wk / sizeof wk[0]; q++) {
    NT_FOREACH_KIND(nt, wk[q], w) {
      const int *av = NULL; int an = 0;
      if (wk[q] == NK_ReturnNode || wk[q] == NK_CallNode) {
        if (wk[q] == NK_CallNode) {
          const char *cn = nt_str(nt, w, "name");
          if (cn && (sp_streq(cn, "puts") || sp_streq(cn, "print"))) continue;
          /* `p` and `pp` answer their argument: a statement's, but not a
             method's or block's answer (its last statement) */
          if (cn && is_inspect_print(cn) && !wnh_last_stmt(c, w)) continue;
        }
        int a = nt_ref(nt, w, "arguments");
        av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
      }
      else { int v = nt_ref(nt, w, "value"); an = 0;
        /* a write of the Hash itself or of a join with it (`keep = (seen) || {}`)
           keeps it typed, unless the variable is a box, which takes the
           widened Hash as the read now types it */
        if (v >= 0 && !wnh_boxed_target(c, w)) {
          WnhScan r = { c, slots, cp, w };
          for_each_value_position(nt, v, VP_AND_LEFT | VPS_ALL, wnh_scan_write_leaf, &r);
        }
      }
      for (int k = 0; k < an; k++)
        if (nt_kind(nt, av[k]) == NK_LocalVariableReadNode) {
          WnhSlot *sl = wnh_slot_find(slots, comp_scope_of(c, av[k]), nt_str(nt, av[k], "name"));
          if (sl) sl->escapes = 1;
        }
    }
  }
  if (cp && cp->n > 0) {
    WnhSlots cslots = { NULL, 0, 0 };
    for (int i = 0; i < cp->n; i++) wnh_slots_add(&cslots, cp->v[i].sc, cp->v[i].name);
    wnh_slots_seal(&cslots);
    /* A copy local written from two different widened sources cannot widen
       cleanly with both; reject it as an escape. */
    for (int i = 0; i < cp->n; i++) {
      WnhSlot *csl = wnh_slot_find(&cslots, cp->v[i].sc, cp->v[i].name);
      if (!csl) continue;
      if (csl->src_idx < 0) csl->src_idx = cp->v[i].slot_idx;
      else if (csl->src_idx != cp->v[i].slot_idx) csl->escapes = 1;
    }
    wnh_escape_scan(c, &cslots, 0, NULL);
    /* Every write to the copy local in its scope must be a copy of the same
       source local, otherwise widening the copy leaves non-copy writes narrow. */
    for (int i = 0; i < cslots.n; i++) {
      WnhSlot *csl = &cslots.v[i];
      if (csl->escapes || csl->src_idx < 0) continue;
      const char *src_name = slots->v[csl->src_idx].name;
      int si = (int)(csl->sc - c->scopes);
      for (int ow = comp_lvw_first_sc(c, si, csl->name); ow >= 0; ow = comp_lvw_next_sc(c, ow)) {
        NodeKind owk = nt_kind(nt, ow);
        if (!nt_is_lvar_write_kind(owk)) continue;
        const char *own = nt_str(nt, ow, "name");
        if (!own || !sp_streq(own, csl->name) || comp_scope_of(c, ow) != csl->sc) continue;
        int ov = owk == NK_LocalVariableWriteNode ? nt_paren_single(nt, nt_ref(nt, ow, "value")) : -1;
        if (ov < 0 || nt_kind(nt, ov) != NK_LocalVariableReadNode ||
            comp_scope_of(c, ov) != csl->sc || !sp_streq(nt_str(nt, ov, "name"), src_name)) {
          csl->escapes = 1;
          break;
        }
      }
    }
    for (int i = 0; i < cp->n; i++) {
      WnhSlot *csl = wnh_slot_find(&cslots, cp->v[i].sc, cp->v[i].name);
      if (csl && csl->escapes) {
        slots->v[cp->v[i].slot_idx].escapes = 1;
        cp->v[i].w = -1;
      }
    }
    free(cslots.v);
  }
  if (allow_answer) {
    for (int i = 0; i < slots->n; i++) {
      WnhSlot *sl = &slots->v[i];
      if (!sl->escapes && !sl->answered && sl->sc->def_node >= 0 && sl->sc->body >= 0 && ty_is_hash(sl->sc->ret)) {
        WnhReads r = { c, sl->sc, sl->name };
        if (for_each_value_position(nt, sl->sc->body, VPS_ALL, wnh_answering_read, &r)) sl->answered = 1;
      }
    }
  }
}
/* The block parameters of a key/value iteration over a local the widening
   retyped (`g.each { |k, v| }`) were bound from the typed kind: a key or
   value that can be nil is now boxed, so is the parameter. */
static void wnh_widen_block_params_of(Compiler *c, const WnhSlots *slots) {
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_CallNode, call) {
    int r = nt_ref(nt, call, "receiver"), blk = nt_ref(nt, call, "block");
    if (r < 0 || blk < 0 || nt_kind(nt, r) != NK_LocalVariableReadNode || nt_kind(nt, blk) != NK_BlockNode) continue;
    const char *rn = nt_str(nt, r, "name"), *nm = nt_str(nt, call, "name");
    WnhSlot *sl = rn && nm ? wnh_slot_find(slots, comp_scope_of(c, r), rn) : NULL;
    if (!sl) continue;
    int pk = -1, pv = -1;
    if (sp_streq(nm, "each_key")) pk = 0;
    else if (sp_streq(nm, "each_value")) pv = 0;
    else if (sp_streq(nm, "each") || sp_streq(nm, "each_pair") || sp_streq(nm, "select") || sp_streq(nm, "filter") ||
             sp_streq(nm, "reject") || is_map_alias(nm) || sp_streq(nm, "any?") ||
             sp_streq(nm, "all?") || sp_streq(nm, "none?") || sp_streq(nm, "count") || sp_streq(nm, "delete_if") ||
             sp_streq(nm, "keep_if") || sp_streq(nm, "select!") || sp_streq(nm, "reject!") || sp_streq(nm, "filter!")) {
      if (!block_param_name(c, blk, 1)) continue;   /* a solo parameter is the boxed pair */
      pk = 0; pv = 1;
    }
    else continue;
    Scope *bs = comp_scope_of(c, blk);
    for (int w = 0; w < 2; w++) {
      int idx = w == 0 ? pk : pv;
      if (idx < 0 || !(w == 0 ? sl->kn : sl->vn)) continue;
      const char *pn = block_param_name(c, blk, idx);
      LocalVar *plv = pn && bs ? scope_local(bs, pn) : NULL;
      if (plv && (ty_is_int_or_float(plv->type))) lv_set_type(plv, TY_POLY);
    }
    if (bs && bs->body >= 0) wnh_note(bs->body);
  }
}
static void wnh_retype_reads(Compiler *c, const WnhSlots *slots) {
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_LocalVariableReadNode, r) {
    WnhSlot *sl = wnh_slot_find(slots, comp_scope_of(c, r), nt_str(nt, r, "name"));
    if (sl) comp_set_ntype(c, r, sl->want);
  }
}
/* Retype non-escaping local copies (`h = seen`) alongside their widened
   sources, then widen block params and retype reads for every widened slot. */
static void wnh_finish_go(Compiler *c, const WnhSlots *slots, const WnhCopies *copies, WnhSlots *go) {
  for (int i = 0; i < copies->n; i++) {
    if (copies->v[i].w < 0) continue;
    const WnhSlot *src = &slots->v[copies->v[i].slot_idx];
    if (!src->go) continue;
    LocalVar *y = scope_local(copies->v[i].sc, copies->v[i].name);
    if (!y) continue;
    if (y->type == src->ht) {
      lv_set_type(y, src->want);
      wnh_slots_add_ex(go, copies->v[i].sc, copies->v[i].name, src->ht, src->want, src->kn, src->vn);
      if (copies->v[i].sc->body >= 0) wnh_note(copies->v[i].sc->body);
    }
    if (y->type == src->want) comp_set_ntype(c, copies->v[i].w, src->want);
  }
  if (go->n > 0) {
    wnh_slots_seal(go);
    wnh_widen_block_params_of(c, go);
    wnh_retype_reads(c, go);
  }
}
/* The method a call resolves to statically, or -1 (a boxed receiver: -2) */
static int wnh_call_target(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  const char *cn = nt_str(nt, call, "name");
  int r = nt_ref(nt, call, "receiver");
  if (!cn) return -1;
  if (r < 0) return comp_self_call_mi(c, call, cn);
  if (nt_is_const_ref_kind(nt_kind(nt, r))) {
    int rc = const_node_class_index(c, r);
    return rc >= 0 ? call_target(c, call, rc, cn, CT_CMETHOD, NULL) : -1;
  }
  TyKind rt = infer_type(c, r);
  if (ty_is_untyped(rt)) return -2;
  return ty_is_object(rt) ? call_target(c, call, ty_object_class(rt), cn, 0, NULL) : -1;
}
/* Can value v be a nil the program writes: a nil leaf of it, a call of a
   method that has a path answering nil, a local one of whose writes is such a
   value, or a parameter a call or a yield passes one? What only a builtin may answer (an
   element read past the end) says no: a Hash is not boxed for that. Asked
   before the nil marks settle.
   The methods (by scope) and the locals already walked are not walked again,
   which ends a cycle; a walk that found no nil leaves them marked for the next
   key, one that found some starts over. */
typedef struct { Compiler *c; unsigned char *mseen; struct { const LocalVar *lv; int elems; } *lseen; int nl, lcap; int (*iseen)[2]; int ni, icap;
  int elems;   /* asked of an Array: can an element of it be such a nil? */
} NilKeyWalk;
enum { NIL_KEY_VP = VPS_ALL | VP_AND_LEFT | VP_WRITES };
static int nil_key_leaf(const VpLeaf *leaf, void *ud);
/* May Array v, whose elements a splat or a block takes apart, hold a nil? Asked before the nil marks settle, so a
   value that is no literal of values without one, or a local of such, may: a Hash keyed by the element is boxed. */
typedef struct { Compiler *c; int depth; } SpreadNil;
static int spread_may_hold_nil(Compiler *c, int v, int depth);
/* ...and may a plain value, an element of such a literal or an argument beside a splat, be one? Not a number, what
   arithmetic and the counts answer, or a local of such alone. */
static int plain_may_be_nil(Compiler *c, int v, int depth);
static int plain_nil_leaf(const VpLeaf *leaf, void *ud) {
  static const char *const num_answers[] = { "+", "-", "*", "/", "%", "**", "<<", ">>", "&", "|", "^", "~", "-@", "+@", "to_i", "to_f",
                                             "size", "length", "count", "abs", "succ", "pred", "ord", "hash", "object_id", NULL };
  const SpreadNil *s = ud;
  Compiler *c = s->c;
  const NodeTable *nt = c->nt;
  if (leaf->kind != VPK_EXPR || leaf->node < 0) return leaf->kind == VPK_NIL;
  int v = leaf->node;
  NodeKind k = nt_kind(nt, v);
  if (k == NK_IntegerNode || k == NK_FloatNode) return 0;
  if (k == NK_CallNode) {
    int r = nt_ref(nt, v, "receiver");
    const char *nm = nt_str(nt, v, "name");
    if (r < 0 || !nm || nt_safe_nav(nt, v) || ty_is_object(infer_type(c, r)) || wnh_call_target(c, v) >= 0) return 1;
    for (int i = 0; num_answers[i]; i++) if (sp_streq(nm, num_answers[i])) return 0;
    return 1;
  }
  if (k != NK_LocalVariableReadNode || s->depth > 3) return 1;
  const char *nm = nt_str(nt, v, "name");
  Scope *sc = comp_scope_of(c, v);
  LocalVar *lv = nm ? scope_local(sc, nm) : NULL;
  if (!lv || lv->is_param || lv->is_block_param) return 1;
  for (int w = comp_lvw_first_sc(c, (int)(sc - c->scopes), nm); w >= 0; w = comp_lvw_next_sc(c, w))
    if (comp_scope_of(c, w) == sc && sp_streq(nt_str(nt, w, "name"), nm) && nt_kind(nt, w) != NK_LocalVariableOperatorWriteNode &&
        (nt_kind(nt, w) != NK_LocalVariableWriteNode || plain_may_be_nil(c, nt_ref(nt, w, "value"), s->depth + 1))) return 1;
  return 0;
}
static int plain_may_be_nil(Compiler *c, int v, int depth) {
  SpreadNil s = { c, depth };
  return v >= 0 && for_each_value_position(c->nt, v, VPS_ALL, plain_nil_leaf, &s);
}
static int spread_nil_leaf(const VpLeaf *leaf, void *ud) {
  const SpreadNil *s = ud;
  Compiler *c = s->c;
  const NodeTable *nt = c->nt;
  if (leaf->kind != VPK_EXPR || leaf->node < 0) return 0;
  int v = leaf->node;
  if (nt_kind(nt, v) == NK_ArrayNode) {
    int n = 0; const int *ev = nt_arr(nt, v, "elements", &n);
    for (int i = 0; i < n; i++) if (nt_kind(nt, ev[i]) == NK_SplatNode || plain_may_be_nil(c, ev[i], s->depth + 1)) return 1;
    return elem_nil_reach_expr(c, v);
  }
  if (nt_kind(nt, v) != NK_LocalVariableReadNode || s->depth > 3) return 1;
  const char *nm = nt_str(nt, v, "name");
  Scope *sc = comp_scope_of(c, v);
  LocalVar *lv = nm ? scope_local(sc, nm) : NULL;
  if (!lv || lv->is_param || lv->is_block_param) return 1;
  /* (each read of it only spreads it: no store through the name or another one) */
  const int *par = comp_parent_map(c);
  NT_FOREACH_KIND(nt, NK_LocalVariableReadNode, r)
    if (sp_streq(nt_str(nt, r, "name"), nm) && comp_scope_of(c, r) == sc && nt_kind(nt, par[r]) != NK_SplatNode) return 1;
  for (int w = comp_lvw_first_sc(c, (int)(sc - c->scopes), nm); w >= 0; w = comp_lvw_next_sc(c, w))
    if (comp_scope_of(c, w) == sc && sp_streq(nt_str(nt, w, "name"), nm) &&
        (nt_kind(nt, w) != NK_LocalVariableWriteNode || spread_may_hold_nil(c, nt_ref(nt, w, "value"), s->depth + 1))) return 1;
  return 0;
}
static int spread_may_hold_nil(Compiler *c, int v, int depth) {
  SpreadNil s = { c, depth };
  return v >= 0 && ty_is_num_array(infer_type(c, v)) && for_each_value_position(c->nt, v, VPS_ALL, spread_nil_leaf, &s);
}
/* A value a yield, a block's call or a Proc's binds a block parameter to. */
static int nil_key_bound(Compiler *c, int v, int how, void *ctx) {
  if (how == BV_ELEM) return spread_may_hold_nil(c, v, 0);
  return how == BV_WHOLE && v >= 0 && for_each_value_position(c->nt, v, NIL_KEY_VP, nil_key_leaf, ctx);
}
/* ...or an element of Array v: one its literal lists, or the answer of a map's block */
static int nil_key_elems(Compiler *c, int v, void *ud) {
  NilKeyWalk *k = ud;
  int was = k->elems;
  k->elems = 1;
  int hit = for_each_value_position(c->nt, v, NIL_KEY_VP, nil_key_leaf, k);
  k->elems = was;
  return hit;
}
/* *out: whether v is one that decides, a literal, a map or a call that hands its receiver's elements on */
static int nil_key_elems_leaf(NilKeyWalk *k, int v, int *out) {
  Compiler *c = k->c;
  const NodeTable *nt = c->nt;
  static const char *const same[] = { "select", "filter", "find_all", "reject", "sort_by", "reverse", "uniq", "to_a", "entries", "dup",
                                      "take", "drop", "take_while", "drop_while", "rotate", "shuffle", "freeze", "each", NULL };
  int hit = 0, en = 0, tail = -1;
  *out = 1;
  if (nt_kind(nt, v) == NK_ArrayNode) {
    const int *ev = nt_arr(nt, v, "elements", &en);
    k->elems = 0;
    for (int i = 0; i < en && !hit; i++) hit = for_each_value_position(nt, ev[i], NIL_KEY_VP, nil_key_leaf, k);
    k->elems = 1;
    return hit;
  }
  const char *nm = nt_kind(nt, v) == NK_CallNode && nt_ref(nt, v, "receiver") >= 0 && cplan_user(c, v).mi < 0 ? nt_str(nt, v, "name") : NULL;
  if (nm && is_map_alias(nm) && (tail = call_block_tail(c, v)) >= 0) {
    k->elems = 0;
    hit = for_each_value_position(nt, tail, NIL_KEY_VP, nil_key_leaf, k);
    k->elems = 1;
    return hit;
  }
  if (nm && str_in(nm, same) && ty_is_array(infer_type(c, nt_ref(nt, v, "receiver"))))
    return for_each_value_position(nt, nt_ref(nt, v, "receiver"), NIL_KEY_VP, nil_key_leaf, k);
  *out = 0;
  return 0;
}
static int nil_key_method(NilKeyWalk *k, int mi) {
  Compiler *c = k->c;
  const NodeTable *nt = c->nt;
  if (k->mseen[mi] & (k->elems ? 4 : 1)) return 0;
  k->mseen[mi] |= k->elems ? 4 : 1;
  if (c->scopes[mi].body < 0 ||
      for_each_value_position(nt, c->scopes[mi].body, NIL_KEY_VP | VP_FOLLOW_RETURN, nil_key_leaf, k)) return 1;
  NT_FOREACH_KIND(nt, NK_ReturnNode, r)
    if (comp_scope_of(c, r) == &c->scopes[mi] &&
        for_each_value_position(nt, r, NIL_KEY_VP | VP_FOLLOW_RETURN, nil_key_leaf, k)) return 1;
  return 0;
}
/* What a call gives parameter pi of method m, as its layout binds it: the
   argument, or the parameter's default where the call leaves it out. -1 where
   a splat or a `**` hides it (nil_key_splat_gives). */
static int nil_key_call_arg(Compiler *c, int call, Scope *m, int pi) {
  const NodeTable *nt = c->nt;
  int an; const int *av = nt_call_args(nt, call, &an);
  ArgLayout L;
  call_layout(c, m, av, an, &L);
  int dflt = m->pdefault ? m->pdefault[pi] : -1, a = -1;
  ArgFrom from = pi < L.n ? L.from[pi] : ARG_REST;
  if (from == ARG_DEFAULT) a = dflt;
  else if (from != ARG_BY_NAME) a = layout_plain_arg(c, m, av, &L, pi);
  else {
    int en = 0; const int *ev = L.kwh >= 0 ? nt_arr(nt, L.kwh, "elements", &en) : NULL;
    a = L.kw.spread || L.kw.computed ? -1 : dflt;
    for (int e = 0; e < en; e++) {
      int key = nt_kind(nt, ev[e]) == NK_AssocNode ? nt_ref(nt, ev[e], "key") : -1;
      if (key >= 0 && nt_kind(nt, key) == NK_SymbolNode && sp_streq(nt_str(nt, key, "value"), m->pnames[pi]))
        a = nt_ref(nt, ev[e], "value");
    }
  }
  arg_layout_free(&L);
  return a;
}
/* Is parameter pi of method m an element of a splat of the call that can be nil, or, where the call gathers its
   arguments, may it be a plain one that can (mark_nullable_params_of_args)? */
static int nil_key_splat_gives(Compiler *c, int call, Scope *m, int pi) {
  int an; const int *av = nt_call_args(c->nt, call, &an);
  ArgLayout L;
  call_layout(c, m, av, an, &L);
  ArgFrom from = pi < L.n ? L.from[pi] : ARG_REST;
  int gives = 0;
  for (int i = 0; i < an && !gives && (from == ARG_ELEM || from == ARG_GATHERED); i++)
    gives = nt_kind(c->nt, av[i]) == NK_SplatNode ? spread_may_hold_nil(c, nt_ref(c->nt, av[i], "expression"), 0)
            : L.gather && i < L.pos_argc && plain_may_be_nil(c, av[i], 0);
  arg_layout_free(&L);
  return gives;
}
static int nil_key_local(NilKeyWalk *k, Scope *s, const char *nm, LocalVar *lv);
/* Does the bare super su hand parameter pi of method m such a nil: the
   parameter of its own method that m's takes, or m's default? */
static int nil_key_zsuper_gives(NilKeyWalk *k, int su, Scope *m, int pi) {
  Scope *s = comp_scope_of(k->c, su);
  int from = zsuper_param_source(k->c, s, m, pi);
  if (from < 0) {
    int dflt = m->pdefault ? m->pdefault[pi] : -1;
    return dflt >= 0 && for_each_value_position(k->c->nt, dflt, NIL_KEY_VP, nil_key_leaf, k);
  }
  LocalVar *lv = s->pnames[from] ? scope_local(s, s->pnames[from]) : NULL;
  if (!lv || !nn_ensure_node(su)) return 0;
  for (int i = 0; i < nn_nzs; i++) if (nn_zs[i].su == su && nn_zs[i].lv == lv) return 0;   /* (one a guard cleared) */
  return nil_key_local(k, s, s->pnames[from], lv);
}
/* Does call `call` (or a super), where it enters method m, give its parameter
   pi such a nil? */
static int nil_key_call_gives(NilKeyWalk *k, int call, Scope *m, int pi) {
  int targets[CPT_MAX], n = cplan_entries(k->c, call, targets, CPT_MAX), hit = 0;
  for (int q = 0; q < n; q++) hit |= targets[q] == (int)(m - k->c->scopes);
  if (hit && nt_kind(k->c->nt, call) == NK_ForwardingSuperNode) return nil_key_zsuper_gives(k, call, m, pi);
  int a = hit ? nil_key_call_arg(k->c, call, m, pi) : -1;
  if (hit && a < 0 && nil_key_splat_gives(k->c, call, m, pi)) return 1;
  return a >= 0 && for_each_value_position(k->c->nt, a, NIL_KEY_VP, nil_key_leaf, k);
}
/* Does a call of a Method or a Proc made from one (`method(:m).call(v)`) hand parameter pi of its method m such a nil? */
static int nil_key_method_obj_gives(NilKeyWalk *k, Scope *m, int pi) {
  Compiler *c = k->c;
  const NodeTable *nt = c->nt;
  static const char *const takes[] = { "method", "instance_method", "public_method", "public_instance_method" };
  int mi = (int)(m - c->scopes), gives = 0, held = 0;
  for (size_t i = 0; i < sizeof takes / sizeof takes[0] && !held; i++)
    for (int mn = an_calls_named_first(c, takes[i]); mn >= 0 && !held; mn = an_calls_named_next(mn))
      held = is_method_obj_call(c, mn) && method_obj_target_mi(c, mn) == mi && !method_call_param_shift(c, mn, mi);
  if (!held) return 0;
  NT_FOREACH_KIND(nt, NK_CallNode, call) {
    int recv = nt_ref(nt, call, "receiver");
    const char *nm = nt_str(nt, call, "name");
    if (recv < 0 || !nm || !is_proc_invoke(nm) || nt_ref(nt, call, "arguments") < 0) continue;
    TyKind rt = infer_type(c, recv);
    if (rt != TY_METHOD && rt != TY_PROC && rt != TY_POLY) continue;
    int *mns = NULL, hit = 0;
    int n = rt == TY_METHOD ? method_recv_nodes(c, recv, &mns) : rt == TY_PROC ? proc_to_proc_method_nodes(c, recv, &mns) : 0;
    for (int i = 0; i < n && !hit; i++) hit = method_obj_target_mi(c, mns[i]) == mi;
    if (!n) hit = (rt != TY_PROC || !sb_proc_only_literal(c, recv, 0)) && method_takes_call_args(c, m, call);
    free(mns);
    if (!hit) continue;
    int a = nil_key_call_arg(c, call, m, pi);
    if ((gives = a >= 0 ? for_each_value_position(nt, a, NIL_KEY_VP, nil_key_leaf, k) : nil_key_splat_gives(c, call, m, pi))) break;
  }
  return gives;
}
static int nil_key_local(NilKeyWalk *k, Scope *s, const char *nm, LocalVar *lv) {
  Compiler *c = k->c;
  const NodeTable *nt = c->nt;
  for (int i = 0; i < k->nl; i++) if (k->lseen[i].lv == lv && k->lseen[i].elems == k->elems) return 0;
  SP_VEC_ENSURE(k->lseen, k->lcap, k->nl + 1, 16);
  k->lseen[k->nl].lv = lv;
  k->lseen[k->nl++].elems = k->elems;
  int si = (int)(s - c->scopes);
  for (int w = comp_lvw_first_sc(c, si, nm); w >= 0; w = comp_lvw_next_sc(c, w))
    if ((nt_kind(nt, w) == NK_LocalVariableWriteNode || nt_kind(nt, w) == NK_LocalVariableOrWriteNode ||
         nt_kind(nt, w) == NK_LocalVariableAndWriteNode) && comp_scope_of(c, w) == s && sp_streq(nt_str(nt, w, "name"), nm) &&
        for_each_value_position(nt, w, NIL_KEY_VP, nil_key_leaf, k)) return 1;
  if (lv->is_block_param && block_param_index_values(c, s, nm, 0, ELEM_ANY, nil_key_bound, k)) return 1;
  if (lv->is_block_param && !k->elems && block_param_element_sources(c, s, nm, nil_key_elems, k)) return 1;
  if (!lv->is_param || !s->name) return 0;
  int pi = 0;
  while (pi < s->nparams && !(s->pnames[pi] && sp_streq(s->pnames[pi], nm))) pi++;
  if (pi >= s->nparams || pi == s->rest_idx || pi == s->kwrest_idx) return 0;
  /* (`C.new(nil)` hands initialize its arguments) */
  const char *by = sp_streq(s->name, "initialize") ? "new" : s->name;
  for (int call = an_calls_named_first(c, by); call >= 0; call = an_calls_named_next(call))
    if (nt_kind(nt, call) == NK_CallNode && nil_key_call_gives(k, call, s, pi)) return 1;
  if (an_program_builds_methods(c) && nil_key_method_obj_gives(k, s, pi)) return 1;
  NT_FOREACH_KIND(nt, NK_SuperNode, su)
    if (nil_key_call_gives(k, su, s, pi)) return 1;
  NT_FOREACH_KIND(nt, NK_ForwardingSuperNode, zs)
    if (nil_key_call_gives(k, zs, s, pi)) return 1;
  return 0;
}
/* ...or an instance variable or a Struct's member, read as itself or through its reader, that the program gives one
   (ivar_given_values; a member left out is nil, which has no elements) */
static int nil_key_given(Compiler *c, int v, void *ud) {
  return v < 0 ? !((NilKeyWalk *)ud)->elems : for_each_value_position(c->nt, v, NIL_KEY_VP, nil_key_leaf, ud);
}
/* ...or a String one (iv) that no `initialize` sets, which is nil until the program writes it. A Struct's member is
   given (nil_key_given) */
static int nil_key_ivar_unset(Compiler *c, int cls, int iv, const char *ivn) {
  const ClassInfo *ci = &c->classes[cls];
  return ci->ivar_types[iv] == TY_STRING && !ci->is_struct && !ci->is_data && !comp_class_is_module(c, ci) && !ivar_assigned_in_initialize(c, cls, ivn);
}
static int nil_key_ivar(NilKeyWalk *k, int v) {
  Compiler *c = k->c;
  const char *ivn = NULL;
  IvarSlots sl;
  int n = ivar_src_slots(c, v, &ivn, &sl), hit = 0;
  for (int i = 0; i < n && !hit; i++) {
    int cls = sl.cls[i], iv = cls >= 0 ? comp_ivar_index(&c->classes[cls], ivn) : -1, seen = iv < 0;
    for (int q = 0; q < k->ni && !seen; q++) seen = k->iseen[q][0] == cls && k->iseen[q][1] == 2 * iv + k->elems;
    if (seen) continue;
    SP_VEC_ENSURE(k->iseen, k->icap, k->ni + 1, 16);
    k->iseen[k->ni][0] = cls;
    k->iseen[k->ni++][1] = 2 * iv + k->elems;
    hit = (!k->elems && nil_key_ivar_unset(c, cls, iv, ivn)) || ivar_given_values(c, cls, ivn, nil_key_given, k);
  }
  ivar_slots_free(&sl);
  return hit;
}
/* A read of the builtin classes' that answers nil as a matter of course: a Hash's `h[k]` and a String's `s[/re/]`. Not
   `a[i]` or `s[i]`: a Hash keyed by a column of a row is not boxed for an index that is rarely out of range. */
static int nil_key_missed_read(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, v, "name");
  int r = nt_ref(nt, v, "receiver"), an;
  const int *av = nt_call_args(nt, v, &an);
  if (!nm || r < 0 || an < 1 || !(sp_streq(nm, "[]") || sp_streq(nm, "slice")) || cplan_user(c, v).mi >= 0) return 0;
  TyKind rt = infer_type(c, r);
  if (ty_is_hash(rt)) return an == 1 && sp_streq(nm, "[]") && ty_hash_val(rt) == TY_STRING && recv_hash_default_value_ty(c, r) == TY_UNKNOWN;
  return rt == TY_STRING && infer_type(c, av[0]) == TY_REGEX;
}
static int nil_key_leaf(const VpLeaf *leaf, void *ud) {
  NilKeyWalk *k = ud;
  Compiler *c = k->c;
  const NodeTable *nt = c->nt;
  if ((leaf->reach & VPR_TRUTHY) && !k->elems) return 0;   /* the left of `||` */
  if (leaf->kind == VPK_NIL) return !k->elems;
  if (leaf->kind != VPK_EXPR || leaf->node < 0) return 0;
  int v = leaf->node;
  if (nt_kind(nt, v) == NK_NilNode) return !k->elems;
  int told = 0, el = k->elems ? nil_key_elems_leaf(k, v, &told) : 0;
  if (told) return el;
  if (nt_kind(nt, v) == NK_InstanceVariableReadNode) return nil_key_ivar(k, v);
  if (nt_kind(nt, v) == NK_YieldNode) {   /* (what the blocks of its method's calls answer) */
    Scope *ys = comp_scope_of(c, v);
    int mi = ys ? (int)(ys - c->scopes) : -1, few[64], *tails = few, hit = 0;
    if (mi < 0 || (k->mseen[mi] & (k->elems ? 8 : 2))) return 0;
    k->mseen[mi] |= k->elems ? 8 : 2;
    int n = yield_block_tails_all(c, mi, &tails, 64);
    for (int i = 0; i < n && !hit; i++) hit = tails[i] >= 0 && for_each_value_position(nt, tails[i], NIL_KEY_VP, nil_key_leaf, k);
    if (tails != few) free(tails);
    return hit;
  }
  if (nt_kind(nt, v) == NK_CallNode) {
    int mi = wnh_call_target(c, v);
    return mi >= 0 && mi < c->nscopes ? nil_key_method(k, mi) : nil_key_ivar(k, v) || (!k->elems && nil_key_missed_read(c, v));
  }
  if (nt_kind(nt, v) == NK_SuperNode || nt_kind(nt, v) == NK_ForwardingSuperNode) {
    int targets[CPT_MAX], n = cplan_entries(c, v, targets, CPT_MAX);
    for (int q = 0; q < n; q++) if (targets[q] >= 0 && targets[q] < c->nscopes && nil_key_method(k, targets[q])) return 1;
    return 0;
  }
  if (nt_kind(nt, v) != NK_LocalVariableReadNode) return 0;
  const char *nm = nt_str(nt, v, "name");
  Scope *s = nm ? comp_scope_of(c, v) : NULL;
  LocalVar *lv = s ? scope_local(s, nm) : NULL;
  if (!lv || nn_read_nonnil(c, v)) return 0;   /* (one a guard cleared) */
  return nil_key_local(k, s, nm, lv);
}
/* Is v a Hash literal, or a local given one, with a key that can be such a nil (`h.merge!({ k => 1 })`)? */
static int nil_keyed_literal(NilKeyWalk *k, int v, int depth) {
  Compiler *c = k->c;
  const NodeTable *nt = c->nt;
  NodeKind kind = v >= 0 ? nt_kind(nt, v) : NK_NONE;
  if (kind == NK_HashNode || kind == NK_KeywordHashNode) {
    int en = 0; const int *ev = nt_arr(nt, v, "elements", &en);
    for (int i = 0; i < en; i++)
      if (nt_kind(nt, ev[i]) == NK_AssocNode && for_each_value_position(nt, nt_ref(nt, ev[i], "key"), NIL_KEY_VP, nil_key_leaf, k)) return 1;
    return 0;
  }
  if (kind != NK_LocalVariableReadNode || depth > 2) return 0;
  const char *nm = nt_str(nt, v, "name");
  Scope *sc = comp_scope_of(c, v);
  for (int w = comp_lvw_first_sc(c, (int)(sc - c->scopes), nm); w >= 0; w = comp_lvw_next_sc(c, w))
    if (comp_scope_of(c, w) == sc && sp_streq(nt_str(nt, w, "name"), nm) && nt_kind(nt, w) == NK_LocalVariableWriteNode &&
        nil_keyed_literal(k, nt_ref(nt, w, "value"), depth + 1)) return 1;
  return 0;
}
/* A store whose Integer, Float or String key can be a nil the program writes, into a
   Hash typed by that key: the Hash is one that holds a nil key, wherever it is
   built. widen_nullable_keyed_hash_literals does this for a local that stays
   in its method, after the types; a Hash an instance variable, a parameter or
   a block's outer local holds reaches other code, so the rounds run again.
   Returns 1 if a Hash changed. */
int widen_nil_keyed_stores(Compiler *c) {
  const NodeTable *nt = c->nt;
  static const NodeKind sk[] = { NK_CallNode, NK_IndexOperatorWriteNode, NK_IndexOrWriteNode, NK_IndexAndWriteNode,
                                 NK_IndexTargetNode };   /* (`h[k], x = pair`) */
  NilKeyWalk k = { c, sp_xcalloc((size_t)c->nscopes, 1), NULL, 0, 0, NULL, 0, 0, 0 };
  int changed = 0;
  nn_unmarked = 1; nn_nzs = 0;
  nn_inference_round(c);
  for (size_t q = 0; q < sizeof sk / sizeof sk[0]; q++)
    NT_FOREACH_KIND(nt, sk[q], id) {
      int merges = 0;
      if (q == 0) {
        const char *nm = nt_str(nt, id, "name");
        merges = nm && (sp_streq(nm, "merge!") || sp_streq(nm, "update") || sp_streq(nm, "replace"));
        if (!nm || !(merges || sp_streq(nm, "[]=") || sp_streq(nm, "store"))) continue;
      }
      int r = nt_ref(nt, id, "receiver");
      TyKind ht = r >= 0 ? infer_type(c, r) : TY_UNKNOWN;
      if (!ty_is_hash(ht) || (!ty_is_int_or_float(ty_hash_key(ht)) && ty_hash_key(ht) != TY_STRING)) continue;
      int an; const int *av = nt_call_args(nt, id, &an);
      if (!merges && an != (q == 0 ? 2 : 1)) continue;
      int nil = 0;
      for (int i = 0; i < an && merges && !nil; i++) nil = nil_keyed_literal(&k, av[i], 0);
      if (!nil && (merges || !for_each_value_position(nt, av[0], NIL_KEY_VP, nil_key_leaf, &k))) continue;
      memset(k.mseen, 0, (size_t)c->nscopes);
      k.nl = k.ni = 0;
      changed |= widen_hash_arg_for_store(c, r, TY_POLY, TY_UNKNOWN);
    }
  free(k.mseen); free(k.lseen); free(k.iseen);
  nn_unmarked = 0;
  nn_inference_round(c);   /* (the next question is answered afresh) */
  return changed;
}
/* A value of a local the widening retypes is a call of method `mi` or an empty
   Hash literal (`h = first_seen(a) || {}`): the literal is built at the kind
   the local takes. Answers nonzero for a leaf that is neither. */
typedef struct { Compiler *c; int mi; TyKind want; } WnhSlotLeaf;
static int wnh_slot_leaf_other(const VpLeaf *leaf, void *ud) {
  WnhSlotLeaf *s = ud;
  const NodeTable *nt = s->c->nt;
  if (leaf->kind != VPK_EXPR) return 1;
  if (nt_kind(nt, leaf->node) == NK_HashNode) { int en = 0; nt_arr(nt, leaf->node, "elements", &en); return en != 0; }
  return nt_kind(nt, leaf->node) != NK_CallNode || wnh_call_target(s->c, leaf->node) != s->mi;
}
static int wnh_slot_retype_leaf(const VpLeaf *leaf, void *ud) {
  WnhSlotLeaf *s = ud;
  if (leaf->kind == VPK_EXPR && nt_kind(s->c->nt, leaf->node) == NK_HashNode) {
    comp_set_ntype(s->c, leaf->node, s->want);
    if (s->c->hash_want && leaf->node < s->c->node_cap) comp_set_hash_want(s->c, leaf->node, s->want);
  }
  return 0;
}
/* The slot (a local of a scope) a call is a value of (`h = first_seen(a)`,
   or `h = first_seen(a) || {}`), or NULL when it is no local write's value or
   the slot is not among the facts. */
static WnhSlot *wnh_call_write_slot(Compiler *c, int call, const WnhSlots *facts) {
  const NodeTable *nt = c->nt;
  VpUp up;
  if (vp_climb(nt, comp_parent_map(c), call, VP_AND_LEFT | VPS_ALL, &up) != VPU_ENDED || up.parent < 0 ||
      nt_kind(nt, up.parent) != NK_LocalVariableWriteNode) return NULL;
  return wnh_slot_find(facts, comp_scope_of(c, up.parent), nt_str(nt, up.parent, "name"));
}
/* The local a call of method `mi` is a value of (`h = first_seen(a)`, or
   `h = first_seen(a) || {}`), when that local holds only calls of `mi` and
   empty literals and hands nothing on whole: it is retyped with the method's
   return. Result is cached per slot so K calls writing the same local check
   its writes once. */
static WnhSlot *wnh_call_slot(Compiler *c, int mi, TyKind ht, int call, const WnhSlots *facts) {
  const NodeTable *nt = c->nt;
  WnhSlot *sl = wnh_call_write_slot(c, call, facts);
  if (!sl || sl->escapes) return NULL;
  if (sl->checked_mi == mi) return sl->checked_ok ? sl : NULL;
  if (sl->checked_mi >= 0) return NULL;
  sl->checked_mi = mi;
  LocalVar *lv = scope_local(sl->sc, sl->name);
  if (!lv || lv->is_param || lv->rbs_seeded || lv->type != ht) return NULL;
  WnhSlotLeaf lf = { c, mi, TY_UNKNOWN };
  int si = (int)(sl->sc - c->scopes);
  for (int o = comp_lvw_first_sc(c, si, sl->name); o >= 0; o = comp_lvw_next_sc(c, o)) {
    NodeKind ok = nt_kind(nt, o);
    if (!nt_is_lvar_write_kind(ok)) continue;
    const char *on = nt_str(nt, o, "name");
    if (!on || !sp_streq(on, sl->name) || comp_scope_of(c, o) != sl->sc) continue;
    if (ok != NK_LocalVariableWriteNode) return NULL;
    int ov = nt_ref(nt, o, "value");
    if (ov < 0 || for_each_value_position(nt, ov, VP_AND_LEFT | VPS_ALL, wnh_slot_leaf_other, &lf)) return NULL;
  }
  sl->checked_ok = 1;
  return sl;
}
/* The CallNode whose argument list directly holds `call` (past single-expr
   parentheses), or -1. */
static int wnh_arg_owner_call(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int cur = call;
  while (cur >= 0 && cur < nt->count) {
    int p = par[cur];
    if (p < 0) return -1;
    if (nt_kind(nt, p) == NK_StatementsNode) {
      int pp = par[p];
      if (pp >= 0 && nt_kind(nt, pp) == NK_ParenthesesNode && nt_ref(nt, pp, "body") == p) {
        int cnt = 0; const int *stmts = nt_arr(nt, p, "body", &cnt);
        if (cnt == 1 && stmts[0] == cur) { cur = pp; continue; }
      }
      return -1;
    }
    int pc = par[p];
    if (pc >= 0 && nt_kind(nt, pc) == NK_CallNode && nt_ref(nt, pc, "arguments") == p) {
      int an; const int *av = nt_call_args(nt, pc, &an);
      for (int i = 0; i < an; i++) if (av[i] == cur) return pc;
    }
    return -1;
  }
  return -1;
}
typedef struct { int mi, id; TyKind ht, want; unsigned char ok; } WnhRetCand;
typedef struct { const char *nm; int u; } WnhNmOrd;
static int wnh_nm_ord_cmp(const void *a, const void *b) {
  const WnhNmOrd *x = a, *y = b;
  int d = strcmp(x->nm, y->nm);
  return d ? d : (x->u < y->u ? -1 : x->u > y->u);
}

/* Widen a batch of method returns (and each call / caller-local / local-copy
   that holds them) using a single call-chain scan per distinct method name
   and a single shared escape, block-param, and read-retype pass across all
   candidates. Sets cand->ok = 1 for each widened method. */
static void wnh_widen_rets(Compiler *c, WnhRetCand *cands, int ncands) {
  if (ncands <= 0) return;
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  typedef struct { int mi, head; const char *nm; TyKind ht, want; unsigned char blocked, ok; } WnhRetUnit;
  typedef struct { int call, next; } WnhRetCall;
  WnhRetUnit *units = sp_xmalloc((size_t)ncands * sizeof(WnhRetUnit));
  int *cand_u = sp_xmalloc((size_t)ncands * sizeof(int));
  int *mi_to_u = sp_xmalloc((size_t)c->nscopes * sizeof(int));
  for (int i = 0; i < c->nscopes; i++) mi_to_u[i] = -1;
  int nu = 0;
  for (int k = 0; k < ncands; k++) {
    int mi = cands[k].mi;
    const char *nm = mi >= 0 && mi < c->nscopes ? c->scopes[mi].name : NULL;
    /* Aliased or shadow-named methods can be reached under another call name,
       so leave their return typed rather than missing calls in an_calls_named. */
    if (!nm || c->scopes[mi].shadow_user || an_aliases_name(c, nm, NULL) || c->scopes[mi].ret != cands[k].ht) {
      cand_u[k] = -1;
      continue;
    }
    if (mi_to_u[mi] >= 0) {
      int u = mi_to_u[mi];
      cand_u[k] = (units[u].ht == cands[k].ht && units[u].want == cands[k].want) ? u : -1;
      continue;
    }
    int u = nu++;
    units[u] = (WnhRetUnit){ mi, -1, nm, cands[k].ht, cands[k].want, 0, 0 };
    mi_to_u[mi] = u;
    cand_u[k] = u;
  }
  if (nu == 0) { free(mi_to_u); free(cand_u); free(units); return; }
  WnhNmOrd *ord = sp_xmalloc((size_t)nu * sizeof(WnhNmOrd));
  for (int u = 0; u < nu; u++) ord[u] = (WnhNmOrd){ units[u].nm, u };
  if (nu > 1) qsort(ord, (size_t)nu, sizeof(WnhNmOrd), wnh_nm_ord_cmp);
  WnhRetCall *calls = NULL;
  int ncalls = 0, ccap = 0;
  WnhSlots facts = { NULL, 0, 0 };
  for (int i = 0; i < nu; ) {
    int j = i + 1;
    while (j < nu && sp_streq(ord[j].nm, ord[i].nm)) j++;
    const char *nm = ord[i].nm;
    int untyped = 0;
    for (int call = an_calls_named_first(c, nm); call >= 0; call = an_calls_named_next(call)) {
      if (nt_kind(nt, call) != NK_CallNode) continue;
      int t = wnh_call_target(c, call);
      if (t == -2) { untyped = 1; break; }
      if (t < 0 || t >= c->nscopes || mi_to_u[t] < 0) continue;
      int u = mi_to_u[t];
      SP_VEC_ENSURE(calls, ccap, ncalls + 1, 16);
      calls[ncalls] = (WnhRetCall){ call, units[u].head };
      units[u].head = ncalls++;
      VpUp up;
      if (vp_climb(nt, par, call, VP_AND_LEFT | VPS_ALL, &up) != VPU_ENDED || up.parent < 0 ||
          nt_kind(nt, up.parent) != NK_LocalVariableWriteNode) continue;
      const char *ln = nt_str(nt, up.parent, "name");
      if (ln) wnh_slots_add(&facts, comp_scope_of(c, up.parent), ln);
    }
    if (untyped)
      for (int m = i; m < j; m++) units[ord[m].u].blocked = 1;
    i = j;
  }
  free(ord);
  free(mi_to_u);
  wnh_slots_seal(&facts);
  WnhCopies copies = { NULL, 0, 0 };
  if (facts.n) wnh_escape_scan(c, &facts, 0, &copies);
  WnhSlots go = { NULL, 0, 0 };
  for (int u = 0; u < nu; u++) {
    if (units[u].blocked) continue;
    int mi = units[u].mi;
    TyKind ht = units[u].ht, want = units[u].want;
    int ok = 1;
    for (int ci = units[u].head; ci >= 0; ci = calls[ci].next) {
      int call = calls[ci].call;
      if (comp_value_dropped(c, call)) continue;
      /* A call whose value lands in a TY_POLY local (a box) is already
         compatible once the call's node type updates to `want`. */
      WnhSlot *wsl = wnh_call_write_slot(c, call, &facts);
      LocalVar *wlv = wsl ? scope_local(wsl->sc, wsl->name) : NULL;
      if (wlv && wlv->type == TY_POLY) continue;
      if (wnh_call_slot(c, mi, ht, call, &facts)) continue;
      int rp = comp_recv_parent(c, call);
      if (rp >= 0) {
        int rt = wnh_call_target(c, rp);
        if (rt >= 0 || rt == -2) { ok = 0; break; }
        continue;
      }
      /* an argument of a builtin call */
      int owner = wnh_arg_owner_call(c, call);
      int ot = owner >= 0 ? wnh_call_target(c, owner) : -1;
      if (owner < 0 || ot >= 0 || ot == -2) { ok = 0; break; }
    }
    if (!ok) continue;
    units[u].ok = 1;
    scope_set_ret(&c->scopes[mi], want);
    int kn = ty_hash_key(want) == TY_POLY, vn = ty_hash_val(want) == TY_POLY;
    WnhSlotLeaf slf = { c, mi, want };
    for (int ci = units[u].head; ci >= 0; ci = calls[ci].next) {
      int call = calls[ci].call;
      comp_set_ntype(c, call, want);
      Scope *cs = comp_scope_of(c, call); if (cs && cs->body >= 0) wnh_note(cs->body);
      /* the local the call is written to is the Hash the caller holds */
      WnhSlot *sl = wnh_call_slot(c, mi, ht, call, &facts);
      LocalVar *lv = sl ? scope_local(sl->sc, sl->name) : NULL;
      if (!lv || lv->type == want) continue;
      sl->ht = lv->type;
      sl->want = want;
      sl->kn = (unsigned char)kn;
      sl->vn = (unsigned char)vn;
      lv_set_type(lv, want);
      sl->go = 1;
      wnh_slots_add_ex(&go, sl->sc, sl->name, sl->ht, want, kn, vn);
      int si = (int)(sl->sc - c->scopes);
      for (int o = comp_lvw_first_sc(c, si, sl->name); o >= 0; o = comp_lvw_next_sc(c, o)) {
        if (nt_kind(nt, o) != NK_LocalVariableWriteNode) continue;
        if (comp_scope_of(c, o) != sl->sc || !sp_streq(nt_str(nt, o, "name"), sl->name)) continue;
        comp_set_ntype(c, o, want);
        int ov = nt_ref(nt, o, "value");   /* the join and its empty literals are the Hash the local is */
        if (ov >= 0) { comp_set_ntype(c, ov, want); for_each_value_position(nt, ov, VP_AND_LEFT | VPS_ALL, wnh_slot_retype_leaf, &slf); }
      }
    }
  }
  for (int k = 0; k < ncands; k++)
    if (cand_u[k] >= 0 && units[cand_u[k]].ok) cands[k].ok = 1;
  wnh_finish_go(c, &facts, &copies, &go);
  free(go.v);
  free(copies.v);
  free(facts.v);
  free(calls);
  free(cand_u);
  free(units);
}
/* Check whether every write to local (sc, ln) can be rebuilt at a widened
   hash kind: an empty Hash literal, a Hash literal already of kind `ht`, or
   a bare `Hash.new` / `Hash.new(default)`. */
static int wnh_writes_rebuildable(Compiler *c, Scope *sc, const char *ln, TyKind ht) {
  const NodeTable *nt = c->nt;
  int si = (int)(sc - c->scopes);
  for (int w = comp_lvw_first_sc(c, si, ln); w >= 0; w = comp_lvw_next_sc(c, w)) {
    NodeKind wk = nt_kind(nt, w);
    if (!nt_is_lvar_write_kind(wk)) continue;
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, ln) || comp_scope_of(c, w) != sc) continue;
    if (wk != NK_LocalVariableWriteNode) return 0;
    int v = nt_ref(nt, w, "value");
    NodeKind vk = v >= 0 ? nt_kind(nt, v) : NK_NilNode;
    int en = 0;
    if (vk == NK_HashNode) nt_arr(nt, v, "elements", &en);
    int bare_new = vk == NK_CallNode && nt_name_is(nt, v, SYM_NEW) && nt_ref(nt, v, "block") < 0;
    if (bare_new && nt_ref(nt, v, "arguments") >= 0) {
      int na = 0; const int *nav = nt_call_args(nt, v, &na);
      int nr = nt_ref(nt, v, "receiver");
      const char *rcn = nr >= 0 && nt_kind(nt, nr) == NK_ConstantReadNode ? nt_str(nt, nr, "name") : NULL;
      bare_new = rcn && sp_streq(rcn, "Hash") && nav && na == 1 &&
                 nt_kind(nt, nav[0]) != NK_SplatNode && nt_kind(nt, nav[0]) != NK_KeywordHashNode;
    }
    if (!((vk == NK_HashNode && (en == 0 || comp_ntype(c, v) == ht)) || bare_new)) return 0;
  }
  return 1;
}
static void wnh_collect_store_cand(Compiler *c, int id, int is_call, NodeKind sk, WnhSlots *slots) {
  const NodeTable *nt = c->nt;
  int r = nt_ref(nt, id, "receiver");
  if (r < 0 || nt_kind(nt, r) != NK_LocalVariableReadNode) return;
  TyKind ht = comp_ntype(c, r);
  if (!ty_is_hash(ht)) return;
  int a = nt_ref(nt, id, "arguments"), an = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
  if (!av || an != (is_call ? 2 : 1)) return;
  /* (an op-write stores the operator's answer, a value of the Hash's kind) */
  int kv = av[0], vv = is_call ? av[1] : sk == NK_IndexOperatorWriteNode ? -1 : nt_ref(nt, id, "value");
  TyKind kt = ty_hash_key(ht), vt = ty_hash_val(ht);
  int kn = ((ty_is_int_or_float(kt)) && scalar_input_may_be_nil(c, kv)) ||
           (kt == TY_STRING && nil_fact_string_key(c, kv));
  int vn = vv >= 0 && (ty_is_int_or_float(vt)) && scalar_input_may_be_nil(c, vv);
  if (!kn && !vn) return;
  TyKind want = wnh_widened_kind(ht, kn, vn);
  if (want == ht) return;
  const char *ln = nt_str(nt, r, "name");
  Scope *sc = comp_scope_of(c, r);
  LocalVar *lv = ln && sc ? scope_local(sc, ln) : NULL;
  if (!lv || lv->type != ht || lv->is_param || lv->rbs_seeded) return;
  wnh_slots_add_ex(slots, sc, ln, ht, want, kn, vn);
}
void widen_nullable_keyed_hash_literals(Compiler *c) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  typedef struct { int id, w; Scope *sc; const char *wn; TyKind ht, want; unsigned char kn, vn; } WnhLitCand;
  WnhLitCand *p1 = NULL;
  int p1_n = 0, p1_cap = 0;
  WnhRetCand *p1_rets = NULL;
  int p1_rn = 0, p1_rcap = 0;
  WnhSlots p1_slots = { NULL, 0, 0 };
  int *unset_ids = NULL;
  int unset_n = 0, unset_cap = 0;
  NT_FOREACH_KIND(nt, NK_HashNode, id) {
    TyKind ht = comp_ntype(c, id);
    if (!ty_is_hash(ht)) continue;
    TyKind kt = ty_hash_key(ht), vt = ty_hash_val(ht);
    int kn = 0, vn = 0, unset = 0;   /* (unset: the key's nil is only an unwritten ivar) */
    int n = 0; const int *els = nt_arr(nt, id, "elements", &n);
    for (int j = 0; j < n; j++) {
      if (nt_kind(nt, els[j]) != NK_AssocNode) continue;
      int k = nt_ref(nt, els[j], "key"), v = nt_ref(nt, els[j], "value");
      /* (a boxed key or value -- a promote-widened local -- can be nil too) */
      if ((ty_is_int_or_float(kt)) && scalar_input_may_be_nil(c, k)) kn = 1;
      if (kt == TY_STRING && nil_fact_written(c, k)) kn = 1;
      else if (kt == TY_STRING && nil_fact_string_key(c, k)) unset = 1;
      if ((ty_is_int_or_float(vt)) && scalar_input_may_be_nil(c, v)) vn = 1;
    }
    int written = kn || vn;
    if (unset) kn = 1;
    if (!kn && !vn) continue;
    TyKind want = wnh_widened_kind(ht, kn, vn);
    if (want == ht) continue;
    comp_set_ntype(c, id, want);
    if (unset) {
      SP_VEC_ENSURE(unset_ids, unset_cap, unset_n + 1, 8);
      unset_ids[unset_n++] = id;
    }
    /* the literal a method answers (`def f(v) = { "k" => v }`): queue for
       one batched return widening pass; any rejected literal reverts below */
    { Scope *ms = comp_scope_of(c, id);
      int mi = ms ? (int)(ms - c->scopes) : -1;
      if (ms && ms->def_node >= 0 && ms->ret == ht && nt_paren_single(nt, scope_body_last(c, mi)) == id) {
        SP_VEC_ENSURE(p1_rets, p1_rcap, p1_rn + 1, 16);
        p1_rets[p1_rn++] = (WnhRetCand){ mi, id, ht, want, 0 };
        continue;
      }
    }
    /* the local it is written to, resolved in one batched escape/read pass */
    int w = id < nt->count ? par[id] : -1;
    if (w >= 0 && nt_kind(nt, w) == NK_LocalVariableWriteNode && nt_ref(nt, w, "value") == id) {
      const char *wn = nt_str(nt, w, "name");
      Scope *sc = comp_scope_of(c, w);
      LocalVar *lv = wn && sc ? scope_local(sc, wn) : NULL;
      if (lv && lv->type == ht) {
        SP_VEC_ENSURE(p1, p1_cap, p1_n + 1, 16);
        p1[p1_n++] = (WnhLitCand){ id, w, sc, wn, ht, want, (unsigned char)kn, (unsigned char)vn };
        wnh_slots_add(&p1_slots, sc, wn);
        continue;
      }
    }
    if (!written && !nil_fact_printed(c, id) && !nil_fact_block_value(c, id)) { comp_set_ntype(c, id, ht); continue; }
    { Scope *ls = comp_scope_of(c, id); if (ls && ls->body >= 0) wnh_note(ls->body); }
  }
  if (p1_rn > 0) {
    wnh_widen_rets(c, p1_rets, p1_rn);
    for (int i = 0; i < p1_rn; i++) {
      if (!p1_rets[i].ok) comp_set_ntype(c, p1_rets[i].id, p1_rets[i].ht);
      else if (c->scopes[p1_rets[i].mi].body >= 0) wnh_note(c->scopes[p1_rets[i].mi].body);
    }
  }
  free(p1_rets);
  if (p1_n > 0) {
    wnh_slots_seal(&p1_slots);
    WnhCopies p1_copies = { NULL, 0, 0 };
    wnh_escape_scan(c, &p1_slots, 0, &p1_copies);
    WnhSlots p1_go = { NULL, 0, 0 };
    for (int i = 0; i < p1_n; i++) {
      LocalVar *lv = scope_local(p1[i].sc, p1[i].wn);
      WnhSlot *sl = wnh_slot_find(&p1_slots, p1[i].sc, p1[i].wn);
      if (!lv || (sl && sl->escapes)) { comp_set_ntype(c, p1[i].id, p1[i].ht); continue; }
      if (lv->type == p1[i].want) {
        comp_set_ntype(c, p1[i].w, p1[i].want);
        if (p1[i].sc->body >= 0) wnh_note(p1[i].sc->body);
        if (sl && sl->go) { sl->kn |= p1[i].kn; sl->vn |= p1[i].vn; }
        wnh_slots_add_ex(&p1_go, p1[i].sc, p1[i].wn, p1[i].ht, p1[i].want, p1[i].kn, p1[i].vn);
        continue;
      }
      if (lv->type != p1[i].ht) { comp_set_ntype(c, p1[i].id, p1[i].ht); continue; }
      lv_set_type(lv, p1[i].want);
      comp_set_ntype(c, p1[i].w, p1[i].want);
      if (p1[i].sc->body >= 0) wnh_note(p1[i].sc->body);
      if (sl) {
        sl->ht = p1[i].ht;
        sl->want = p1[i].want;
        sl->kn = p1[i].kn;
        sl->vn = p1[i].vn;
        sl->go = 1;
      }
      wnh_slots_add_ex(&p1_go, p1[i].sc, p1[i].wn, p1[i].ht, p1[i].want, p1[i].kn, p1[i].vn);
    }
    wnh_finish_go(c, &p1_slots, &p1_copies, &p1_go);
    free(p1_go.v);
    free(p1_copies.v);
  }
  free(p1);
  free(p1_slots.v);
  /* (the ones still widened, not put back above) */
  for (int i = 0; i < unset_n; i++) {
    int id = unset_ids[i];
    if (ty_hash_key(comp_ntype(c, id)) != TY_POLY || id >= c->nil_fact_n) continue;
    if (!c->unset_key_lit) c->unset_key_lit = sp_xcalloc((size_t)c->nil_fact_n, 1);
    c->unset_key_lit[id] = 1;
  }
  free(unset_ids);
  /* A method answering a Hash literal of a boxed kind its declared return
     is not (a parameter boxed by --int-overflow=promote after the types
     settled): the return follows the literal, as above */
  {
    WnhRetCand *p2_rets = NULL;
    int p2_rn = 0, p2_rcap = 0;
    for (int mi = 1; mi < c->nscopes; mi++) {
      Scope *ms = &c->scopes[mi];
      if (ms->def_node < 0 || !ty_is_hash(ms->ret)) continue;
      int last = nt_paren_single(nt, scope_body_last(c, mi));
      if (last < 0 || nt_kind(nt, last) != NK_HashNode || comp_scope_of(c, last) != ms) continue;
      TyKind lt = comp_ntype(c, last);
      if (!ty_is_hash(lt) || lt == ms->ret || ty_hash_val(lt) != TY_POLY || ty_hash_val(ms->ret) == TY_POLY) continue;
      if (ty_hash_key(lt) != ty_hash_key(ms->ret) && ty_hash_key(lt) != TY_POLY) continue;
      SP_VEC_ENSURE(p2_rets, p2_rcap, p2_rn + 1, 16);
      p2_rets[p2_rn++] = (WnhRetCand){ mi, last, ms->ret, lt, 0 };
    }
    if (p2_rn > 0) {
      wnh_widen_rets(c, p2_rets, p2_rn);
      for (int i = 0; i < p2_rn; i++)
        if (p2_rets[i].ok && c->scopes[p2_rets[i].mi].body >= 0) wnh_note(c->scopes[p2_rets[i].mi].body);
    }
    free(p2_rets);
  }
  /* ... and a local Hash a `[]=` / `store` stores such a key or value into
     (`h = Hash.new; h["k"] = a[1]`), or an index op-write (`h[x] += 1`,
     `h[x] ||= v`) stores under such a key: the local, its reads, and its
     writes whose value is an empty literal, a bare Hash.new, or a literal or
     a Hash.new(default) already of its kind, each built at the kind */
  WnhSlots p3_slots = { NULL, 0, 0 };
  static const char *const store_names[] = { "[]=", "store" };
  for (int si = 0; si < 2; si++) {
    for (int id = an_calls_named_first(c, store_names[si]); id >= 0; id = an_calls_named_next(id)) {
      if (nt_kind(nt, id) != NK_CallNode) continue;
      const char *nm = nt_str(nt, id, "name");
      if (!nm || !sp_streq(nm, store_names[si])) continue;
      wnh_collect_store_cand(c, id, 1, NK_CallNode, &p3_slots);
    }
  }
  static const NodeKind idx_sk[] = { NK_IndexOperatorWriteNode, NK_IndexOrWriteNode, NK_IndexAndWriteNode };
  for (size_t q = 0; q < sizeof idx_sk / sizeof idx_sk[0]; q++)
    NT_FOREACH_KIND(nt, idx_sk[q], id)
      wnh_collect_store_cand(c, id, 0, idx_sk[q], &p3_slots);
  if (p3_slots.n > 0) {
    wnh_slots_seal(&p3_slots);
    WnhCopies p3_copies = { NULL, 0, 0 };
    wnh_escape_scan(c, &p3_slots, 1, &p3_copies);
    WnhSlots p3_go = { NULL, 0, 0 };
    WnhRetCand *p3_rets = NULL;
    int p3_rn = 0, p3_rcap = 0;
    for (int i = 0; i < p3_slots.n; i++) {
      WnhSlot *sl = &p3_slots.v[i];
      if (sl->escapes) continue;
      LocalVar *lv = scope_local(sl->sc, sl->name);
      if (!lv || lv->type != sl->ht || lv->is_param || lv->rbs_seeded) continue;
      TyKind want = wnh_widened_kind(sl->ht, sl->kn, sl->vn);
      if (want == sl->ht) continue;
      if (!wnh_writes_rebuildable(c, sl->sc, sl->name, sl->ht)) continue;
      int kn = sl->kn, vn = sl->vn;
      /* the method answers the local (`counts = {}; ...; counts`, tally in
         builtins/): its return widens with it, and each call of it, where
         wnh_ret_widenable allows; else the local stays typed and the store
         refuses, as before */
      if (sl->answered) {
        /* only for a key that can be nil: a nil value is the typed hash's own
           (its per-entry value nil bits), not a reason to widen the return */
        if (!kn) continue;
        if (vn) {
          want = ty_hash_of(TY_POLY, ty_hash_val(sl->ht));
          if (!ty_is_hash(want)) want = TY_POLY_POLY_HASH;
          vn = 0;
        }
        if (ty_is_hash(sl->sc->ret)) {
          if (sl->sc->ret != sl->ht) continue;
          sl->want = want;
          sl->kn = (unsigned char)kn;
          sl->vn = (unsigned char)vn;
          int mi = (int)(sl->sc - c->scopes);
          SP_VEC_ENSURE(p3_rets, p3_rcap, p3_rn + 1, 16);
          p3_rets[p3_rn++] = (WnhRetCand){ mi, i, sl->ht, want, 0 };
          continue;
        }
        if (sl->sc->ret != TY_POLY) continue;
      }
      sl->want = want;
      sl->kn = (unsigned char)kn;
      sl->vn = (unsigned char)vn;
      sl->go = 1;
    }
    if (p3_rn > 0) {
      wnh_widen_rets(c, p3_rets, p3_rn);
      for (int r = 0; r < p3_rn; r++)
        if (p3_rets[r].ok) p3_slots.v[p3_rets[r].id].go = 1;
    }
    free(p3_rets);
    for (int i = 0; i < p3_slots.n; i++) {
      WnhSlot *sl = &p3_slots.v[i];
      if (!sl->go) continue;
      LocalVar *lv = scope_local(sl->sc, sl->name);
      if (!lv) continue;
      lv_set_type(lv, sl->want);
      int si = (int)(sl->sc - c->scopes);
      for (int w = comp_lvw_first_sc(c, si, sl->name); w >= 0; w = comp_lvw_next_sc(c, w)) {
        if (nt_kind(nt, w) != NK_LocalVariableWriteNode) continue;
        const char *wn = nt_str(nt, w, "name");
        if (!wn || !sp_streq(wn, sl->name) || comp_scope_of(c, w) != sl->sc) continue;
        comp_set_ntype(c, w, sl->want);
        int v = nt_ref(nt, w, "value");
        if (v >= 0) {
          comp_set_ntype(c, v, sl->want);
          if (nt_kind(nt, v) == NK_HashNode && c->hash_want && v < c->node_cap) comp_set_hash_want(c, v, sl->want);
        }
      }
      wnh_slots_add_ex(&p3_go, sl->sc, sl->name, sl->ht, sl->want, sl->kn, sl->vn);
      if (sl->sc->body >= 0) wnh_note(sl->sc->body);
    }
    wnh_finish_go(c, &p3_slots, &p3_copies, &p3_go);
    free(p3_go.v);
    free(p3_copies.v);
  }
  free(p3_slots.v);
  /* A constant written from an Integer / Float that can be nil (`X =
     define_method(:c) { next 3 if f; 4 }` over a method answering its proc's
     value) holds it boxed: a constant has no nil flag of its own. Its reads,
     anywhere, re-infer against the box. */
  int const_widened = 0;
  static const NodeKind cw[] = { NK_ConstantWriteNode, NK_ConstantPathWriteNode };   /* (`K::X = v` too) */
  for (int k = 0; k < 2; k++)
  NT_FOREACH_KIND(nt, cw[k], id) {
    int v = nt_ref(nt, id, "value"), at = k == 1 ? nt_ref(nt, id, "target") : id;
    LocalVar *cv = at >= 0 ? comp_const_at(c, at) : NULL;   /* (a path's by its target, as the slot's type is) */
    if (!cv || v < 0 || (!ty_is_int_or_float(cv->type))) continue;
    /* (under promote a path write's value may be boxed already) */
    if (!nullable_int_value(c, v) && !(k == 1 && infer_type(c, v) == TY_POLY)) continue;
    lv_set_type(cv, TY_POLY); const_widened = 1;
    comp_set_ntype(c, id, TY_POLY);
  }
  /* ...and a constant that is only another's name (`TEXT = Theme::TEXT`)
     holds the same box: its own type came from the read before the
     widening, and a plain slot assigned the box did not build (#8575) */
  for (int again = const_widened; again; ) {
    again = 0;
    for (int k = 0; k < 2; k++)
    NT_FOREACH_KIND(nt, cw[k], id) {
      int v = nt_paren_single(nt, nt_ref(nt, id, "value")), at = k == 1 ? nt_ref(nt, id, "target") : id;
      LocalVar *cv = at >= 0 ? comp_const_at(c, at) : NULL;
      if (!cv || v < 0 || (!ty_is_int_or_float(cv->type))) continue;
      NodeKind vk = nt_kind(nt, v);
      if (!nt_is_const_ref_kind(vk)) continue;
      LocalVar *src = comp_const_at(c, v);
      if (!src || src->type != TY_POLY) continue;
      lv_set_type(cv, TY_POLY); comp_set_ntype(c, id, TY_POLY); comp_set_ntype(c, v, TY_POLY);
      again = 1;
    }
  }
  if (const_widened)
    for (int si = 0; si < c->nscopes; si++) {
      if (c->scopes[si].body >= 0) wnh_note(c->scopes[si].body);
      /* a parameter default is outside the body, and may read the box too */
      for (int i = 0; c->scopes[si].pdefault && i < c->scopes[si].nparams; i++)
        if (c->scopes[si].pdefault[i] >= 0) wnh_note(c->scopes[si].pdefault[i]);
    }
  /* (and a class or module body, which no scope's body walk enters: a write's value form there, `(A = v)`, read
     the slot's type before the widening) */
  if (const_widened) {
    static const NodeKind bk[] = { NK_ClassNode, NK_ModuleNode, NK_SingletonClassNode };
    for (int q = 0; q < 3; q++)
      NT_FOREACH_KIND(nt, bk[q], id) {
        int body = nt_ref(nt, id, "body");
        if (body >= 0) wnh_note(body);
      }
  }
  /* the expressions over a widened hash (its reads' `[]`, a call it is an
     argument of) re-infer against it */
  if (wnh_n > 1) qsort(wnh_bodies, (size_t)wnh_n, sizeof(int), cmp_int_asc);
  for (int i = 0; i < wnh_n; i++)
    if (i == 0 || wnh_bodies[i] != wnh_bodies[i - 1]) infer_subtree(c, wnh_bodies[i]);
  /* (a local a widened constant's write gives its value, `x = (c ? (A = v) : 3)`, follows the box, and its reads
     re-infer against it) */
  if (const_widened && rejoin_local_writes(c)) {
    for (int i = 0; i < wnh_n; i++)
      if (i == 0 || wnh_bodies[i] != wnh_bodies[i - 1]) infer_subtree(c, wnh_bodies[i]);
  }
  wnh_n = 0;
}

/* A block or lambda reads its enclosing scope's variable through one cell
   (or a copy of it): the slot is one, so whether it holds a nil is one
   property -- the enclosing local's and the body's same-named local agree
   (the cell's C type is the owner's, the reads in the body ask theirs). */
void sync_captured_nullable(Compiler *c) {
  const NodeTable *nt = c->nt;
  for (int round = 0; round < 8; round++) {
    int changed = 0;
    static const NodeKind pk[] = { NK_LambdaNode, NK_BlockNode };
    for (int q = 0; q < 2; q++) {
      NT_FOREACH_KIND(nt, pk[q], id) {
        int body = nt_ref(nt, id, "body");
        if (body < 0) continue;
        Scope *bs = comp_scope_of(c, body), *encl = comp_scope_of(c, id);
        if (!bs || !encl || bs == encl) continue;
        for (int i = 0; i < bs->nlocals; i++) {
          LocalVar *in = &bs->locals[i];
          if (!in->name || in->is_param || in->is_block_param) continue;
          LocalVar *out = scope_local(encl, in->name);
          if (!out || out == in || out->type != in->type) continue;
          if (!ty_is_int_or_float(in->type)) continue;
          if (in->nullable_int != out->nullable_int) { in->nullable_int = out->nullable_int = 1; changed = 1; }
        }
      }
    }
    if (!changed) break;
  }
}

/* The per-kind flag of a typed Integer-valued Hash kind, or NULL */
static unsigned char *hash_vnil_flag(Compiler *c, TyKind t) {
  return t == TY_STR_INT_HASH ? &c->hash_vnil_str_int : t == TY_INT_INT_HASH ? &c->hash_vnil_int_int : NULL;
}
int hash_vals_nullable(Compiler *c, int node) {
  if (node < 0) return 0;
  TyKind t = comp_ntype_settled(c, node) != TY_UNKNOWN ? comp_ntype_settled(c, node) : infer_type(c, node);
  unsigned char *f = hash_vnil_flag(c, t);
  return f && *f;
}
/* A value a store hands an Integer-valued typed Hash that can be nil: a nil
   literal, an Integer that can be nil, or a boxed value (the store unboxes
   it with its nil) */
static int hash_store_val_may_nil(Compiler *c, int v) {
  if (v < 0) return 0;
  if (nt_kind(c->nt, nt_paren_single(c->nt, v)) == NK_NilNode) return 1;
  return nullable_int_value(c, v) || infer_type(c, v) == TY_POLY;
}
/* The block parameters a walk over a Hash binds its key and value to (-1:
   none), as `each { |k, v| }` / `each_value { |v| }`; 0 for a call that is
   no such walk, or binds the pair as one boxed parameter */
static int hash_walk_params(Compiler *c, int call, int *pk, int *pv) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, call, "name");
  int blk = nt_ref(nt, call, "block");
  *pk = *pv = -1;
  if (!nm || blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return 0;
  if (sp_streq(nm, "each_key")) { *pk = 0; return 1; }
  if (sp_streq(nm, "each_value") || sp_streq(nm, "transform_values") || sp_streq(nm, "transform_values!")) { *pv = 0; return 1; }
  static const char *const two[] = {
    "each", "each_pair", "select", "filter", "reject", "map", "collect", "flat_map", "filter_map", "any?", "all?",
    "none?", "count", "delete_if", "keep_if", "select!", "reject!", "filter!", "find", "detect", "find_all",
    "partition", "group_by", "sum", "sort_by", "min_by", "max_by", "to_h", "each_with_index"
  };
  for (size_t i = 0; i < sizeof two / sizeof two[0]; i++) {
    if (!sp_streq(nm, two[i])) continue;
    if (!block_param_name(c, blk, 1)) return 0;   /* a solo parameter is the boxed pair */
    if (sp_streq(nm, "each_with_index")) return 0;   /* |(k, v), i|: the pair is destructured */
    *pk = 0; *pv = 1;
    return 1;
  }
  return 0;
}
/* D3b-ii, W2: a store that can put a nil value into a typed Integer-valued
   Hash marks that kind program-wide (a first cut: per kind, not per slot),
   and every walk over a Hash of a marked kind binds its value parameter with
   the nil (an oint slot). 1 when something changed. */
static int mark_hash_nil_values(Compiler *c) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    /* A conflict stores the block's result just like h[key] = value.
       An empty block and a bare next both store a present nil. */
    if (nm && is_hash_merge_bang(nm)) {
      int block = nt_ref(nt, id, "block");
      if (nt_kind(nt, block) != NK_BlockNode) continue;
      int recv = nt_ref(nt, id, "receiver");
      if (recv < 0) continue;
      unsigned char *f = hash_vnil_flag(c, infer_type(c, recv));
      if (!f || *f || cplan_user(c, id).dispatch != CP_NONE) continue;
      int body = nt_ref(nt, block, "body");
      if (body < 0 || hash_store_val_may_nil(c, body) || block_next_value_nullable(c, block)) {
        *f = 1;
        changed = 1;
      }
      continue;
    }
    if (nm && is_hash_transform(nm)) {
      TyKind tt = infer_type(c, id);
      /* (a call whose block may break answers boxed, but the Hash it builds where none does is the kind its
         keys and values make: a key transform's values are the receiver's, a value transform's keys) */
      int tk = sp_streq(nm, "transform_keys");
      if (tt == TY_POLY && (tk || sp_streq(nm, "transform_values")) && nt_kind(nt, nt_ref(nt, id, "block")) == NK_BlockNode &&
          nt_ref(nt, id, "receiver") >= 0) {
        int bd = nt_ref(nt, nt_ref(nt, id, "block"), "body"), bn = 0;
        const int *bs = bd >= 0 && nt_kind(nt, bd) == NK_StatementsNode ? nt_arr(nt, bd, "body", &bn) : NULL;
        TyKind rt = infer_type(c, nt_ref(nt, id, "receiver"));
        if (bn > 0 && ty_is_hash(rt))
          tt = tk ? ty_hash_of(infer_type(c, bs[bn - 1]), ty_hash_val(rt)) : ty_hash_of(ty_hash_key(rt), infer_type(c, bs[bn - 1]));
      }
      unsigned char *f = hash_vnil_flag(c, tt);
      if (!f || *f) continue;
      int recv = nt_ref(nt, id, "receiver"), block = nt_ref(nt, id, "block");
      if (recv < 0 || nt_kind(nt, block) != NK_BlockNode) continue;
      const IterRow *row = iter_row_of(infer_type(c, recv), nm, call_plain_argc(c, id));
      if (!row || row->answer != IA_BLOCKVALS || cplan_user(c, id).dispatch != CP_NONE) continue;
      /* A key transform copies the receiver's value. A value transform
         collects the block's next or tail value. Break answers the call. */
      int may_nil = row->yield[0] == YS_PAIR_KEY ? hash_vals_nullable(c, recv)
                    : hash_store_val_may_nil(c, nt_ref(nt, block, "body")) ||
                      block_jump_kind_nil(c, block, NK_NextNode);
      if (may_nil) {
        *f = 1;
        changed = 1;
      }
      continue;
    }
    if (!nm || (!sp_streq(nm, "[]=") && !sp_streq(nm, "store"))) continue;
    unsigned char *f = hash_vnil_flag(c, infer_type(c, nt_ref(nt, id, "receiver")));
    if (!f || *f) continue;
    int a = nt_ref(nt, id, "arguments"), an = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
    if (av && an == 2 && hash_store_val_may_nil(c, av[1])) { *f = 1; changed = 1; }
  }
  /* `h[k] ||= v` / `h[k] &&= v` store v (an op-write stores the op's Integer) */
  for (int q = 0; q < 2; q++) {
    NodeKind wk = q ? NK_IndexAndWriteNode : NK_IndexOrWriteNode;
    NT_FOREACH_KIND(nt, wk, id) {
      unsigned char *f = hash_vnil_flag(c, infer_type(c, nt_ref(nt, id, "receiver")));
      if (f && !*f && hash_store_val_may_nil(c, nt_ref(nt, id, "value"))) { *f = 1; changed = 1; }
    }
  }
  if (!c->hash_vnil_str_int && !c->hash_vnil_int_int) return changed;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int recv = nt_ref(nt, id, "receiver"), pk, pv;
    if (recv < 0 || !hash_vals_nullable(c, recv)) continue;
    int blk = nt_ref(nt, id, "block");
    int pis[2] = { -1, -1 };
    const char *nm = nt_str(nt, id, "name");
    /* merge / update with a block: |key, old, new| are both hashes' values */
    if (nm && blk >= 0 && nt_kind(nt, blk) == NK_BlockNode &&
        (sp_streq(nm, "merge") || sp_streq(nm, "merge!") || sp_streq(nm, "update"))) { pis[0] = 1; pis[1] = 2; }
    else if (hash_walk_params(c, id, &pk, &pv) && pv >= 0) pis[0] = pv;
    else continue;
    Scope *bs = comp_scope_of(c, blk);
    for (int q = 0; q < 2; q++) {
      const char *pn = pis[q] >= 0 ? block_param_name(c, blk, pis[q]) : NULL;
      LocalVar *plv = pn && bs ? scope_local(bs, pn) : NULL;
      if (!plv || plv->type != TY_INT || plv->nullable_int) continue;
      plv->nullable_int = 1; changed = 1;
    }
  }
  return changed;
}

/* The block parameters that are another name of an array -- the receiver
   or the memo by the iterator row (`a.tap { |x| }`, `each_with_object(b) {
   |e, m| }`), or the argument a method's `yield` passes (`def give(a) =
   yield(a)`) -- marked as a local assigned from it is: a nil stored through
   the parameter marks the array, and the array's NIE_REACH reaches the
   parameter. For mark_nullable_int_locals' rounds; 1 when a mark changed. */
static int mark_block_param_arrays(Compiler *c) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  /* `a.tap { |x| x << v }`, `each_with_object(b) { |e, m| m[i] = v }`: the
     block parameter IS the receiver or the argument (block_param_alias),
     another name of that array, as a local assigned from it is */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int blk = nt_ref(nt, id, "block");
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
    Scope *bsc = comp_scope_of(c, blk);
    for (int pk = 0; pk < 3; pk++) {
      int src = block_param_alias(c, id, pk);
      const char *pnm = src >= 0 ? block_param_name(c, blk, pk) : NULL;
      LocalVar *plv = pnm && bsc ? scope_local(bsc, pnm) : NULL;
      if (!plv || (!ty_is_num_array(plv->type))) continue;
      if (plv->nullable_int_elem & NIE_STORED) changed |= mark_elem_slot(c, src, nie_alias_bits(plv->nullable_int_elem));
      if (!(plv->nullable_int_elem & NIE_REACH) && elem_nil_reach_expr(c, src)) { plv->nullable_int_elem |= NIE_REACH; changed = 1; }
    }
  }
  /* `def give(a) = yield(a)` with `give(b) { |m| m << v }`: a block
     parameter bound by a yield's argument is that argument's array */
  NT_FOREACH_KIND(nt, NK_YieldNode, y) {
    Scope *ys = comp_scope_of(c, y);
    int ymi = ys ? (int)(ys - c->scopes) : -1;
    int yan; const int *yav = nt_call_args(nt, y, &yan);
    int *sites = NULL, ns = 0;
    for (int max = 64; ymi > 0 && yan > 0; max *= 2) {
      sites = sp_xrealloc(sites, sizeof(int) * (size_t)max);
      ns = yield_block_calls(c, ymi, sites, max);
      if (ns < max) break;
    }
    /* a list not known to be complete: every array counts as one a nil can reach */
    if (ns < 0) { if (!nie_gave_up) { nie_gave_up = 1; changed = 1; } ns = 0; }
    for (int si = 0; si < ns; si++) {
      int blk = nt_ref(nt, sites[si], "block");
      if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
      Scope *bsc = comp_scope_of(c, blk);
      /* a lone Array spread over the block, or a splat: its nil is an optional's or a trailing parameter's too, and a
         leading one's (block_settle_types marks those for a missing value, which a literal of known length has not) */
      if (args_spread_nil(c, yav, yan, 0) || (yan == 1 && ty_is_num_array(infer_type(c, yav[0])) && elem_nil_reach_expr(c, yav[0])))
        for (int q = 0; q < 3; q++)
          for (int k = 0; ; k++) {
            const char *pn = q == 2 ? block_param_name(c, blk, k) : q ? block_post_name(c, blk, k) : block_opt_name(c, blk, k);
            if (!pn) break;
            LocalVar *pl = bsc ? scope_local(bsc, pn) : NULL;
            if (pl && ty_is_int_or_float(pl->type) && !pl->nullable_int) { pl->nullable_int = 1; changed = 1; }
          }
      /* past a splat (`yield(*xs, a)`) a parameter can be bound to any of
         the arguments from it on */
      int sp = -1;
      for (int k = 0; k < yan && sp < 0; k++) if (nt_kind(nt, yav[k]) == NK_SplatNode) sp = k;
      for (int pk = 0; ; pk++) {
        const char *pnm = block_param_name(c, blk, pk);
        if (!pnm) break;
        LocalVar *plv = bsc ? scope_local(bsc, pnm) : NULL;
        int typed = plv && (ty_is_num_array(plv->type));
        int lo = sp >= 0 && pk >= sp ? sp : pk, hi = sp >= 0 && pk >= sp ? yan : pk + 1;
        for (int k = lo; plv && k < hi && k < yan; k++) {
          int av = yav[k];
          if (nt_kind(nt, av) == NK_SplatNode) {
            /* an element of the splatted array is bound: an array of
               numbers holds none of an array, anything else may */
            TyKind st = infer_type(c, nt_ref(nt, av, "expression")), et = ty_array_elem(st);
            int scalars = ty_is_array(st) && (et == TY_INT || et == TY_FLOAT || et == TY_STRING || et == TY_SYMBOL || et == TY_BOOL);
            if (typed && !scalars && !nie_gave_up) { nie_gave_up = 1; changed = 1; }
            continue;
          }
          /* a mixed parameter boxes the argument's array (mark_boxed_arrays) */
          if (plv->type == TY_POLY && nie_boxed_store) changed |= mark_boxed_value(c, av);
          if (!typed) continue;
          if (plv->nullable_int_elem & NIE_STORED) changed |= mark_elem_slot(c, av, nie_alias_bits(plv->nullable_int_elem));
          if (!(plv->nullable_int_elem & NIE_REACH) && elem_nil_reach_expr(c, av)) { plv->nullable_int_elem |= NIE_REACH; changed = 1; }
        }
      }
    }
    free(sites);
  }
  return changed;
}

/* `[[1, 2], [3]].each { |a, b| }`: a literal table whose row is shorter
   than the block's parameters (or is no literal row) leaves the
   parameters past it nil. A table of typed rows built any
   other way can hold a row of any length, or a nil row. */
static int nullable_table_row_params(Compiler *c) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *rn2 = nt_str(nt, id, "name");
    int recv = nt_ref(nt, id, "receiver");
    int blk = nt_ref(nt, id, "block");
    if (!rn2 || recv < 0 || blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
    TyKind rtt = infer_type(c, recv);
    int built = nt_kind(nt, recv) != NK_ArrayNode && ty_is_row_table(rtt);
    if (nt_kind(nt, recv) != NK_ArrayNode && !built) continue;
    if (!sp_streq(rn2, "each") && !sp_streq(rn2, "each_entry") && !sp_streq(rn2, "map") &&
        !sp_streq(rn2, "collect") && !sp_streq(rn2, "flat_map") && !sp_streq(rn2, "select") &&
        !sp_streq(rn2, "filter") && !sp_streq(rn2, "reject") && !sp_streq(rn2, "each_with_object") &&
        !sp_streq(rn2, "filter_map") && !sp_streq(rn2, "sum") && !sp_streq(rn2, "count")) continue;
    int bp = nt_ref(nt, blk, "parameters");
    int params = bp >= 0 ? nt_ref(nt, bp, "parameters") : -1;
    int pn = 0; const int *reqs = params >= 0 ? nt_arr(nt, params, "requireds", &pn) : NULL;
    if (!reqs || pn < 2) continue;
    int en = 0; const int *els = built ? NULL : nt_arr(nt, recv, "elements", &en);
    int minlen = built ? 0 : 1 << 30;
    for (int e = 0; els && e < en; e++) {
      if (nt_kind(nt, els[e]) != NK_ArrayNode) { minlen = 0; break; }
      int rl = 0; const int *rel = nt_arr(nt, els[e], "elements", &rl);
      for (int q = 0; rel && q < rl; q++) if (nt_kind(nt, rel[q]) == NK_SplatNode) rl = 0;
      if (rl < minlen) minlen = rl;
    }
    if (minlen >= pn) continue;
    Scope *bsc = comp_scope_of(c, blk);
    for (int pk = minlen; pk < pn; pk++) {
      const char *pnm = nt_kind(nt, reqs[pk]) == NK_RequiredParameterNode ? nt_str(nt, reqs[pk], "name") : NULL;
      LocalVar *plv = pnm && bsc ? scope_local(bsc, pnm) : NULL;
      if (!plv || (!ty_is_int_or_float(plv->type)) || plv->nullable_int) continue;
      plv->nullable_int = 1; changed = 1;
    }
  }
  return changed;
}

/* a value position that reads a local holding only nil (for_each_value_position) */
static int nn_nil_only_leaf(const VpLeaf *leaf, void *ud) {
  Compiler *c = ud;
  if (leaf->kind != VPK_EXPR || nt_kind(c->nt, leaf->node) != NK_LocalVariableReadNode) return 0;
  const char *nm = nt_str(c->nt, leaf->node, "name");
  Scope *sc = nm ? comp_scope_of(c, leaf->node) : NULL;
  LocalVar *lv = sc ? scope_local(sc, nm) : NULL;
  return lv && lv->nil_only;
}
/* Member `mn` of the copy a `with` builds takes a nil: an Integer or Float
   one gets its nil bit. The copy is of class `cid`, or for cid < 0 of any
   Data a boxed receiver's `with` (sp_obj_with) can copy; NULL names every
   member. 1 when one changed. */
/* Mark nullable Integer/Float keyword parameters of a Data's custom
   initialize `wimi` reached from `Data#with` call `id` (with keyword hash
   `kwh`): both nil arguments given in `kwh` and nullable/nil members copied
   from the receiver. */
static int mark_with_init_nullable(Compiler *c, int id, ClassInfo *sci, int kwh, int wimi) {
  const NodeTable *nt = c->nt;
  int changed = mark_nullable_params_of_call(c, id, wimi);
  Scope *wm = &c->scopes[wimi];
  for (int k = 0; k < wm->nparams; k++) {
    const char *pk = wm->pnames[k];
    LocalVar *p = pk ? scope_local(wm, pk) : NULL;
    if (!p || (!ty_is_int_or_float(p->type)) || p->nullable_int ||
        !callee_param_is_declared_kwarg(c, wm, pk) || kwh_lookup(nt, kwh, pk) >= 0 ||
        param_strict(c, wimi, k, NULL, NULL)) continue;
    const char *ivb = ivar_name_of(pk);
    int m = comp_ivar_index(sci, ivb);
    if (m < 0 || m >= sci->nmembers || (!sci->ivar_nullable_int[m] && sci->ivar_types[m] != TY_NIL)) continue;
    p->nullable_int = 1; changed = 1;
  }
  return changed;
}

static int mark_with_member_nullable(Compiler *c, int cid, const char *mn) {
  int changed = 0;
  for (int k = cid < 0 ? 0 : cid; k < (cid < 0 ? c->nclasses : cid + 1); k++) {
    ClassInfo *sci = &c->classes[k];
    if (cid < 0 && (!sci->is_data || (cplan_hook_target(c, -1, k, "initialize", NULL) >= 0 && cplan_init_poly_entry(c, k) < 0))) continue;
    for (int m = 0; m < sci->nmembers; m++) {
      if (mn && !sp_streq(sci->ivars[m] + 1, mn)) continue;
      if (sci->ivar_nullable_int[m] || (!ty_is_int_or_float(sci->ivar_types[m]))) continue;
      sci->ivar_nullable_int[m] = 1; comp_touch_class(sci->idx); changed = 1;
    }
  }
  return changed;
}
/* A Thread.new block's Integer or Float parameter takes the nil its argument
   can be: infer_block_params typed it from the argument, and the body
   unboxes a nullable one with its nil (emit_fiber_new_here). For
   mark_nullable_int_locals' rounds; 1 when a mark changed. */
static int mark_nullable_thread_params(Compiler *c) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *tn = nt_str(nt, id, "name");
    int tr = nt_ref(nt, id, "receiver"), tb = nt_ref(nt, id, "block");
    if (!tn || !sp_streq(tn, "new") || !recv_is_const(c, nt, tr, "Thread") || tb < 0 || nt_kind(nt, tb) != NK_BlockNode) continue;
    int ta = nt_ref(nt, id, "arguments"), tac = 0;
    const int *tav = ta >= 0 ? nt_arr(nt, ta, "arguments", &tac) : NULL;
    Scope *tbs = comp_scope_of(c, tb);
    for (int k = 0; k < tac && tbs; k++) {
      const char *pn = block_param_name(c, tb, k);
      LocalVar *p = pn ? scope_local(tbs, pn) : NULL;
      if (!p || !p->is_block_param || (!ty_is_int_or_float(p->type)) || p->nullable_int) continue;
      if (nullable_int_value(c, tav[k])) { p->nullable_int = 1; changed = 1; }
    }
  }
  return changed;
}

/* An explicit `super(...)` su in a Struct's or Data's own initialize: the
   member it hands a value that can hold nil (`super(k: v)` the member k,
   whatever parameter it reads, as in `super(a: b, b: a)`; `super(x, y)` by
   position) can hold nil, and so can one it leaves out, which Struct's
   initialize sets nil (struct_super_omits). 1 on a change. */
static int mark_struct_super_nullable(Compiler *c, int su) {
  const NodeTable *nt = c->nt;
  Scope *is = comp_scope_of(c, su);
  if (!is || !is->name || !is_initialize_name(is->name) || is->is_cmethod || is->class_id < 0) return 0;
  int k = is->class_id, sc = -1;
  for (int hop = 0; k >= 0 && hop < 64; k = c->classes[k].parent, hop++)
    if (c->classes[k].is_struct || c->classes[k].is_data) { sc = k; break; }
  if (sc < 0) return 0;
  ClassInfo *sci = &c->classes[sc];
  int changed = 0;
  int sa = nt_ref(nt, su, "arguments"), san = 0;
  const int *sav = sa >= 0 ? nt_arr(nt, sa, "arguments", &san) : NULL;
  for (int x = 0; x < san; x++) {
    int one = sav[x], kn = 1;
    const int *kv = &one;
    if (nt_kind(nt, one) == NK_KeywordHashNode) kv = nt_arr(nt, one, "elements", &kn);
    else if (x >= sci->nmembers) continue;
    for (int e = 0; e < kn; e++) {
      int m = x, v = kv[e];
      if (kv != &one) {
        int key = nt_ref(nt, kv[e], "key");
        if (nt_kind(nt, kv[e]) != NK_AssocNode || key < 0 || nt_kind(nt, key) != NK_SymbolNode) continue;
        const char *ivb = ivar_name_of(nt_str(nt, key, "value"));
        m = comp_ivar_index(sci, ivb);
        v = nt_ref(nt, kv[e], "value");
      }
      if (m < 0 || m >= sci->nmembers || sci->ivar_nullable_int[m]) continue;
      if (sci->ivar_types[m] != TY_INT && sci->ivar_types[m] != TY_FLOAT) continue;
      if (!nullable_int_value(c, v)) continue;
      { sci->ivar_nullable_int[m] = 1; comp_touch_class(sci->idx); } changed = 1;
    }
  }
  for (int m = 0; m < sci->nmembers; m++) {
    if (sci->ivar_nullable_int[m] || (sci->ivar_types[m] != TY_INT && sci->ivar_types[m] != TY_FLOAT)) continue;
    if (!struct_super_omits(c, su, sci, m)) continue;
    { sci->ivar_nullable_int[m] = 1; comp_touch_class(sci->idx); } changed = 1;
  }
  return changed;
}

/* The keyword elements of a `with` (or of a `super` that reaches the
   builtin Data#with) that can give a member nil: a nil or nullable value
   under a Symbol key, or under the String key naming the member (byte for
   byte: one with a NUL in it names none), the same in a Hash literal under
   `**`; under a key the run computes it can give every member nil. On a
   boxed receiver (cid < 0) a `**` operand whose values can be nil can give
   every member nil; on a typed one such an operand widens the members
   instead (struct_with_types_members). */
static int mark_with_kw_nullable(Compiler *c, int cid, const int *ke, int kn) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  for (int e = 0; e < kn; e++) {
    int v = nt_ref(nt, ke[e], "value");
    if (v < 0) continue;
    if (nt_kind(nt, ke[e]) == NK_AssocSplatNode) {
      if (nt_kind(nt, v) == NK_HashNode) {
        int hn = 0; const int *he = nt_arr(nt, v, "elements", &hn);
        changed |= mark_with_kw_nullable(c, cid, he, hn);
        continue;
      }
      if (cid >= 0) continue;
      TyKind ht = infer_type(c, v);
      TyKind vt = ty_is_hash(ht) ? ty_hash_val(ht) : TY_POLY;
      /* a typed Integer-valued Hash can hold a nil value too
         (hash_vals_nullable) */
      if (vt == TY_POLY || vt == TY_NIL || hash_vals_nullable(c, v))
        changed |= mark_with_member_nullable(c, cid, NULL);
      continue;
    }
    if (nt_kind(nt, ke[e]) != NK_AssocNode) continue;
    int key = nt_ref(nt, ke[e], "key");
    if (key < 0 || (nt_kind(nt, v) != NK_NilNode && !nullable_int_value(c, v))) continue;
    NodeKind kk = nt_kind(nt, key);
    if (kk == NK_SymbolNode) changed |= mark_with_member_nullable(c, cid, nt_str(nt, key, "value"));
    else if (kk == NK_StringNode) {
      const char *kn = nt_str(nt, key, "content");
      if (kn && strlen(kn) == nt_str_len(nt, key, "content")) changed |= mark_with_member_nullable(c, cid, kn);
    }
    else changed |= mark_with_member_nullable(c, cid, NULL);
  }
  return changed;
}
/* An Integer or Float ivar slot that can hold nil keeps it in its nil byte:
   marked so, once. 1 when the slot changed. */
static int ivar_slot_mark_nullable(ClassInfo *ci, int iv) {
  if (ci->ivar_nullable_int[iv]) return 0;
  if (!ty_is_int_or_float(ci->ivar_types[iv])) return 0;
  ci->ivar_nullable_int[iv] = 1;
  comp_touch_class(ci->idx);
  return 1;
}
/* An ivar target of a multiple assignment that can land nil: its slot in each
   class it stores into (ivar_node_classes, a boxed receiver's too) holds the
   nil. 1 when a slot changed. */
static int ivar_target_nullable(Compiler *c, int t) {
  int cl[64], ncl = ivar_node_classes(c, t, cl, 64, NULL, NULL), changed = 0;
  for (int q = 0; q < ncl; q++) {
    ClassInfo *qc = &c->classes[cl[q]];
    int qiv = comp_ivar_index(qc, nt_str(c->nt, t, "name"));
    if (qiv >= 0) changed |= ivar_slot_mark_nullable(qc, qiv);
  }
  return changed;
}
/* A subclass shares its parent's ivars, so a nil the methods of one class
   leave in a slot is read by the methods of the other: a slot marked in
   either is marked in both. One generation per call; the fixpoint carries
   it on. 1 when a slot changed. */
static int ivar_nullable_across_parents(Compiler *c) {
  int changed = 0;
  for (int k = 0; k < c->nclasses; k++) {
    ClassInfo *ci = &c->classes[k];
    if (ci->parent < 0 || ci->parent >= c->nclasses) continue;
    ClassInfo *pci = &c->classes[ci->parent];
    for (int piv = 0; piv < pci->nivars; piv++) {
      if (!pci->ivars[piv] || !ty_is_int_or_float(pci->ivar_types[piv])) continue;
      int iv = comp_ivar_index(ci, pci->ivars[piv]);
      if (iv < 0) continue;
      if (pci->ivar_nullable_int[piv]) changed |= ivar_slot_mark_nullable(ci, iv);
      else if (ci->ivar_nullable_int[iv]) changed |= ivar_slot_mark_nullable(pci, piv);
    }
  }
  return changed;
}

/* Propagate nilable-scalar marks through ivar writes, setters, and Struct/Data paths. */
/* The ivar write `id` (`@x = v`, `@x &&= v`, `@x ||= v`) of a value that can be nil marks the slot. 1 when a
   slot changed. */
static int ivar_write_nullable(Compiler *c, int id) {
  int v = nt_ref(c->nt, id, "value");
  if (v < 0) return 0;
  Scope *s = comp_scope_of(c, id);
  int cid = s ? s->class_id : -1;
  /* inside `r.instance_eval { @x = nil }` the ivar is the receiver's */
  if (ie_class_of(c, id) >= 0) cid = ie_class_of(c, id);
  /* (a write in a block of a class body, `Struct.new(:a) do @v = nil end`, is that class's) */
  int bcid = -1;
  if (cid < 0 && s && !s->is_cmethod && holder_ivar_side(c, id, &bcid) == IVS_CLASS) cid = bcid;
  if (cid < 0) cid = c->toplevel_class;
  if (cid < 0 || cid >= c->nclasses) return 0;
  ClassInfo *ci = &c->classes[cid];
  int iv = comp_ivar_index(ci, nt_str(c->nt, id, "name"));
  if (iv < 0 || ci->ivar_nullable_int[iv]) return 0;
  if (!ty_is_int_or_float(ci->ivar_types[iv])) return 0;
  if (!nullable_int_value(c, v) && infer_type(c, v) != TY_POLY) return 0;
  ci->ivar_nullable_int[iv] = 1;
  comp_touch_class(ci->idx);
  return 1;
}

/* The array assigned through an attribute writer is shared with the reader. */
static int mark_array_writer(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  const char *base = setter_base(nm);
  if (!base && !is_ivar_set_name(nm)) return 0;
  int recv = nt_ref(nt, id, "receiver"), an;
  const int *av = nt_call_args(nt, id, &an);
  if (recv < 0 || an != (base ? 1 : 2) || !ty_is_num_array(infer_type(c, av[an - 1]))) return 0;
  TyKind rt = infer_type(c, recv);
  if (!ty_is_object(rt)) return 0;
  int cid = ty_object_class(rt);
  const char *name;
  if (base) {
    MethodLookup ml = { .def_class = -1 };
    if (!call_attr_target(c, id, cid, base, CT_WRITER, &ml)) return 0;
    name = ivar_name_of(comp_resolve_alias(c, cid, base));
    if (ml.def_class >= 0) cid = ml.def_class;
  } else {
    if (call_target(c, id, cid, nm, 0, NULL) >= 0) return 0;
    name = an_literal_name(nt, av[0]);
  }
  ClassInfo *ci = NULL;
  int iv = nullable_elem_ivar_in(c, cid, name, &ci);
  if (iv < 0 || !ty_is_num_array(ci->ivar_types[iv])) return 0;
  int v = av[an - 1], bits = ci->ivar_nullable_int_elem[iv];
  int changed = (bits & NIE_STORED) ? mark_elem_slot(c, v, nie_alias_bits(bits)) : 0;
  if (!(bits & NIE_REACH) && elem_nil_reach_expr(c, v)) bits |= NIE_REACH;
  if (!(bits & NIE_MARKED) && nullable_int_elem_expr(c, v)) bits |= NIE_MARKED;
  if (bits & ~ci->ivar_nullable_int_elem[iv]) { ci->ivar_nullable_int_elem[iv] |= bits; changed = 1; }
  return changed;
}

static int mark_nullable_ivar_struct_round(Compiler *c) {
  const NodeTable *nt = c->nt;
  MethodLookup ml = { .def_class = -1 };
  int changed = 0;
  /* An IVAR written from such a value hands its nil to every reader,
     including the attr_reader a caller goes through (`W.new(r.p_).v`). The
     slot keeps its scalar C type, its nil in its nil byte, so only the
     boxing has to know (#3505). */
  NT_FOREACH_KIND(nt, NK_InstanceVariableWriteNode, id) changed |= ivar_write_nullable(c, id);
  NT_FOREACH_KIND(nt, NK_InstanceVariableAndWriteNode, id) changed |= ivar_write_nullable(c, id);
  NT_FOREACH_KIND(nt, NK_InstanceVariableOrWriteNode, id) changed |= ivar_write_nullable(c, id);
  /* ... and through a multiple assignment: a target the right side can
     leave nil (`@@g, @@h = 7`, `bx.v, bx.w = nil, 6`, `o.x, o.y = 3`)
     holds that nil -- a class variable, an ivar, an attribute's ivar */
  NT_FOREACH_KIND(nt, NK_MultiWriteNode, mw) {
    int mv = nt_ref(nt, mw, "value");
    int ln = 0; const int *ls = nt_arr(nt, mw, "lefts", &ln);
    int rn2 = 0; const int *rs2 = nt_arr(nt, mw, "rights", &rn2);
    int mrest = nt_ref(nt, mw, "rest");
    int lit = mv >= 0 && nt_kind(nt, mv) == NK_ArrayNode;
    int en = 0; const int *ev = lit ? nt_arr(nt, mv, "elements", &en) : NULL;
    int has_splat = 0;
    for (int e = 0; e < en; e++) if (nt_kind(nt, ev[e]) == NK_SplatNode) has_splat = 1;
    TyKind mvt = mv >= 0 ? infer_type(c, mv) : TY_UNKNOWN;
    int scalar_rhs = !lit && mv >= 0 && !cplan_masgn_takes_apart(c, mw, mv, mvt);
    for (int pass = 0; pass < 2; pass++) {
      int n = pass ? rn2 : ln; const int *tg = pass ? rs2 : ls;
      for (int j = 0; j < n; j++) {
        int t = tg[j];
        NodeKind tk = nt_kind(nt, t);
        if (tk != NK_ClassVariableTargetNode && tk != NK_InstanceVariableTargetNode && tk != NK_CallTargetNode) continue;
        /* can this position be nil */
        int may_nil;
        if (lit && !has_splat) {
          /* a left takes element j; a right after the rest counts from the
             end, and an element the lefts took leaves it nil */
          int pos = pass ? (en - rn2 + j) : j;
          may_nil = (pos < 0 || pos >= en || (pass && pos < ln)) ? 1 : nullable_int_value(c, ev[pos]);
        }
        else if (scalar_rhs) may_nil = pass || j > 0 || nullable_int_value(c, mv);
        /* a constant Array of a known length (or a conditional of
           such): a left within it takes that element of each literal
           the constant can be */
        else if (!pass && mrest < 0) may_nil = masgn_const_pos_may_nil(c, mv, j);
        else may_nil = 1;   /* an array of unknown length, or a boxed value */
        if (!may_nil) continue;
        ClassInfo *ci = NULL; int iv = -1, is_cv = 0;
        if (tk == NK_ClassVariableTargetNode) { iv = cvar_slot(c, t, &ci); is_cv = 1; }
        else if (tk == NK_InstanceVariableTargetNode) {
          changed |= ivar_target_nullable(c, t);
          continue;
        }
        else {
          int trc = nt_ref(nt, t, "receiver");
          const char *wn = nt_str(nt, t, "name");
          size_t wl = wn ? strlen(wn) : 0;
          TyKind rt = trc >= 0 ? infer_type(c, trc) : TY_UNKNOWN;
          if (!ty_is_object(rt) || wl < 2) continue;
          int cid = ty_object_class(rt);
          const char *base = setter_base(wn);
          if (!base) base = wn;
          if (call_attr_target(c, -1, cid, base, CT_WRITER, &ml)) {
            const char *ivb = ivar_name_of(comp_resolve_alias(c, cid, base));
            ci = &c->classes[ml.def_class >= 0 ? ml.def_class : cid];
            iv = comp_ivar_index(ci, ivb);
          }
          else iv = struct_member_slot(c, cid, base, &ci);
        }
        if (iv < 0 || !ci) continue;
        if (is_cv) {
          if (ci->cvar_nullable_int[iv]) continue;
          if (!ty_is_int_or_float(ci->cvar_types[iv])) continue;
          ci->cvar_nullable_int[iv] = 1; changed = 1;
        }
        else changed |= ivar_slot_mark_nullable(ci, iv);
      }
    }
  }
  /* A writer shares an array with its reader. A send can also store a nil scalar. */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    changed |= mark_array_writer(c, id);
    const char *sn = nt_str(nt, id, "name");
    if (!sn || (!is_send_family(sn))) continue;
    int recv = nt_ref(nt, id, "receiver");
    int ca = nt_ref(nt, id, "arguments");
    int an = 0; const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
    if (recv < 0 || an != 2 || nt_kind(nt, av[0]) != NK_SymbolNode) continue;
    const char *wn = nt_str(nt, av[0], "value");
    const char *base = setter_base(wn);
    if (!base) continue;
    TyKind rt = infer_type(c, recv);
    if (!ty_is_object(rt)) continue;
    int cid = ty_object_class(rt);
    ClassInfo *ci = NULL; int iv = -1;
    if (call_attr_target(c, -1, cid, base, CT_WRITER, &ml)) {
      const char *ivb = ivar_name_of(comp_resolve_alias(c, cid, base));
      ci = &c->classes[ml.def_class >= 0 ? ml.def_class : cid];
      iv = comp_ivar_index(ci, ivb);
    }
    if (iv < 0 || !ci || ci->ivar_nullable_int[iv]) continue;
    if (!ty_is_int_or_float(ci->ivar_types[iv])) continue;
    if (nullable_int_value(c, av[1])) { { ci->ivar_nullable_int[iv] = 1; comp_touch_class(ci->idx); } changed = 1; }
  }
  /* ... and through a setter that is no ivar write in the program: an
     attr_writer's or a Struct member's `o.x = v` */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *wn = nt_str(nt, id, "name");
    int recv = nt_ref(nt, id, "receiver");
    const char *base = NULL;
    /* a writer called by name (`o.send(:x=, v)` desugars to it) as well
       as the assignment syntax; the comparison operators are no writers */
    if (recv < 0 || !(base = setter_base(wn))) continue;
    int ca = nt_ref(nt, id, "arguments");
    int an = 0; const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
    TyKind rt = infer_type(c, recv);
    if (an != 1 || (!ty_is_object(rt) && rt != TY_POLY && rt != TY_EXCEPTION)) continue;
    if (!nullable_int_value(c, av[0])) continue;
    /* a boxed receiver's write reaches the member of every class that
       takes it, as `s[:x] = v` below does (#8769) */
    for (int cid = ty_is_object(rt) ? ty_object_class(rt) : 0; cid < c->nclasses; cid++) {
      if (ty_is_object(rt) && cid != ty_object_class(rt)) break;
      if (rt == TY_EXCEPTION && !class_is_exc_subclass(c, cid)) continue;
      ClassInfo *ci = NULL; int iv = -1;
      if (call_attr_target(c, -1, cid, base, CT_WRITER, &ml)) {
        const char *ivb = ivar_name_of(comp_resolve_alias(c, cid, base));
        ci = &c->classes[ml.def_class >= 0 ? ml.def_class : cid];
        iv = comp_ivar_index(ci, ivb);
      }
      else if (call_target(c, id, cid, wn, 0, NULL) < 0) iv = struct_member_slot(c, cid, base, &ci);
      if (iv < 0 || ci->ivar_nullable_int[iv]) continue;
      if (!ty_is_int_or_float(ci->ivar_types[iv])) continue;
      { ci->ivar_nullable_int[iv] = 1; comp_touch_class(ci->idx); } changed = 1;
    }
  }
  /* A Struct's or Data's custom initialize forwarding its parameters
     through `super`: a parameter that can hold nil (a `song: nil`
     default) reaches the member of its name, or of its position */
  for (int si = 1; si < c->nscopes; si++) {
    Scope *is = &c->scopes[si];
    if (!is->name || !sp_streq(is->name, "initialize") || is->is_cmethod || is->class_id < 0) continue;
    int k = is->class_id, sc = -1;
    for (int hop = 0; k >= 0 && hop < 64; k = c->classes[k].parent, hop++)
      if (c->classes[k].is_struct || c->classes[k].is_data) { sc = k; break; }
    if (sc < 0) continue;
    ClassInfo *sci = &c->classes[sc];
    for (int pi = 0; pi < is->nparams; pi++) {
      const char *pn = is->pnames ? is->pnames[pi] : NULL;
      LocalVar *pv = pn ? scope_local(is, pn) : NULL;
      if (!pv || !pv->nullable_int) continue;
      const char *ivb = ivar_name_of(pn);
      int m = comp_ivar_index(sci, ivb);
      if (m < 0 || m >= sci->nmembers) m = pi < sci->nmembers ? pi : -1;
      if (m < 0 || sci->ivar_nullable_int[m]) continue;
      if (!ty_is_int_or_float(sci->ivar_types[m])) continue;
      { sci->ivar_nullable_int[m] = 1; comp_touch_class(sci->idx); } changed = 1;
    }
  }
  /* ... and an explicit `super(...)` (mark_struct_super_nullable) */
  NT_FOREACH_KIND(nt, NK_SuperNode, su) changed |= mark_struct_super_nullable(c, su);
  /* `super` from a Data's own `with` that no ancestor defines is the
     builtin Data#with (emit_super_data_with): `super(k: v)` hands member
     k the value v, and a bare super hands each keyword parameter that
     can hold nil to the member of its name */
  for (int pass = 0; pass < 2; pass++) {
    NT_FOREACH_KIND(nt, pass ? NK_ForwardingSuperNode : NK_SuperNode, su) {
      Scope *ws = comp_scope_of(c, su);
      if (!ws || !ws->name || !sp_streq(ws->name, "with") || ws->is_cmethod || ws->class_id < 0) continue;
      ClassInfo *sci = &c->classes[ws->class_id];
      if (!sci->is_struct || !sci->is_data ||
          (sci->parent >= 0 && call_target(c, -1, sci->parent, "with", CT_METHODS, NULL) >= 0)) continue;
      if (pass) {
        for (int pi = 0; pi < ws->nparams; pi++) {
          const char *pn = ws->pnames ? ws->pnames[pi] : NULL;
          LocalVar *pv = pn && pi != ws->kwrest_idx ? scope_local(ws, pn) : NULL;
          if (!pv || !pv->nullable_int || !callee_param_is_declared_kwarg(c, ws, pn)) continue;
          const char *ivb = ivar_name_of(pn);
          int m = comp_ivar_index(sci, ivb);
          if (m < 0 || m >= sci->nmembers || sci->ivar_nullable_int[m]) continue;
          if (!ty_is_int_or_float(sci->ivar_types[m])) continue;
          { sci->ivar_nullable_int[m] = 1; comp_touch_class(sci->idx); } changed = 1;
        }
        continue;
      }
      int sa = nt_ref(nt, su, "arguments"), san = 0;
      const int *sav = sa >= 0 ? nt_arr(nt, sa, "arguments", &san) : NULL;
      if (san != 1 || nt_kind(nt, sav[0]) != NK_KeywordHashNode) continue;
      int kn = 0; const int *kv = nt_arr(nt, sav[0], "elements", &kn);
      changed |= mark_with_kw_nullable(c, ws->class_id, kv, kn);
    }
  }
  /* `s[:x] = v` / `s["x"] = v` / `s[0] = v` on a Struct (or a boxed value
     that can be one): the member takes v, nil included */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *sn = nt_str(nt, id, "name");
    int srecv = nt_ref(nt, id, "receiver");
    if (!sn || !sp_streq(sn, "[]=") || srecv < 0) continue;
    int sa = nt_ref(nt, id, "arguments"); int san = 0;
    const int *sav = sa >= 0 ? nt_arr(nt, sa, "arguments", &san) : NULL;
    if (san != 2) continue;
    if (nt_kind(nt, sav[1]) != NK_NilNode && !nullable_int_value(c, sav[1])) continue;
    NodeKind kk = nt_kind(nt, sav[0]);
    if (kk != NK_SymbolNode && kk != NK_StringNode && kk != NK_IntegerNode) continue;
    TyKind srt = infer_type(c, srecv);
    int only = ty_is_object(srt) ? ty_object_class(srt) : -1;
    if (only < 0 && srt != TY_POLY) continue;
    for (int k = 0; k < c->nclasses; k++) {
      if (only >= 0 && k != only) continue;
      ClassInfo *sci = &c->classes[k];
      if (!sci->is_struct || sci->nmembers <= 0) continue;
      int m = -1;
      if (kk == NK_IntegerNode) {
        long long ix = nt_int(nt, sav[0], "value", 0);
        if (ix < 0) ix += sci->nmembers;
        if (ix >= 0 && ix < sci->nmembers) m = (int)ix;
      }
      else {
        const char *mn = kk == NK_SymbolNode ? nt_str(nt, sav[0], "value") : nt_str(nt, sav[0], "content");
        const char *ivb = ivar_name_of(mn ? mn : "");
        int iv = mn ? comp_ivar_index(sci, ivb) : -1;
        if (iv >= 0 && iv < sci->nmembers) m = iv;
      }
      if (m < 0 || sci->ivar_nullable_int[m]) continue;
      if (!ty_is_int_or_float(sci->ivar_types[m])) continue;
      { sci->ivar_nullable_int[m] = 1; comp_touch_class(sci->idx); } changed = 1;
    }
  }
  /* `d.with(x: v)` on a Struct or Data: the copy's member takes v, nil
     included (#8508) */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *wn = nt_str(nt, id, "name");
    int wrecv = nt_ref(nt, id, "receiver");
    if (!wn || !sp_streq(wn, "with") || wrecv < 0) continue;
    int wa = nt_ref(nt, id, "arguments"); int wan = 0;
    const int *wav = wa >= 0 ? nt_arr(nt, wa, "arguments", &wan) : NULL;
    if (wan != 1 || nt_kind(nt, wav[0]) != NK_KeywordHashNode) continue;
    TyKind wrt = infer_type(c, wrecv);
    if (wrt == TY_POLY) {
      int pn = 0; const int *pe = nt_arr(nt, wav[0], "elements", &pn);
      changed |= mark_with_kw_nullable(c, -1, pe, pn);
      for (int k = 0; k < c->nclasses; k++) {
        ClassInfo *sci = &c->classes[k];
        if (!sci->is_data || sci->nmembers <= 0 || call_target(c, -1, k, "with", CT_METHODS, NULL) >= 0) continue;
        int wimi = cplan_hook_target(c, -1, k, "initialize", NULL);
        if (wimi >= 0) changed |= mark_with_init_nullable(c, id, sci, wav[0], wimi);
      }
      continue;
    }
    if (!ty_is_object(wrt)) continue;
    ClassInfo *sci = &c->classes[ty_object_class(wrt)];
    if (!sci->is_struct || sci->nmembers <= 0) continue;
    /* with an initialize of its own the values are its keywords'
       (struct_with_binds_initialize): a given nil is the nil of the
       keyword it names, and so is a nil the copy takes from the receiver */
    int wimi = cplan_hook_target(c, id, sci->idx, "initialize", NULL);
    if (wimi >= 0 && call_target(c, -1, sci->idx, "with", CT_METHODS, NULL) < 0) {
      changed |= mark_with_init_nullable(c, id, sci, wav[0], wimi);
      if (c->scopes[wimi].entry == ENTRY_NONE) continue;
    }
    /* a Hash literal under `**` gives its members as literal keywords do */
    int kn = 0; const int *ke = nt_arr(nt, wav[0], "elements", &kn);
    changed |= mark_with_kw_nullable(c, sci->idx, ke, kn);
  }
  /* `o.instance_variable_set(:@x, v)` with a nil, or a nullable number,
     stores it in the ivar as a plain write would. */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *sn = nt_str(nt, id, "name");
    int srecv = nt_ref(nt, id, "receiver");
    if (!sn || !sp_streq(sn, "instance_variable_set") || srecv < 0) continue;
    int sa = nt_ref(nt, id, "arguments"); int san = 0;
    const int *sav = sa >= 0 ? nt_arr(nt, sa, "arguments", &san) : NULL;
    if (san != 2 || nt_kind(nt, sav[0]) != NK_SymbolNode) continue;
    TyKind srt = infer_type(c, srecv);
    int scid = ty_is_object(srt) ? ty_object_class(srt) : -1;
    if (scid < 0 && nt_kind(nt, srecv) == NK_SelfNode) { Scope *ss = comp_scope_of(c, id); scid = ss ? ss->class_id : -1; }
    const char *ivn0 = nt_str(nt, sav[0], "value");
    if (!ivn0 || !ivn0[0]) continue;
    SP_NAME(ivnn); const char *ivn = sp_namef(&ivnn, "%s%s", ivn0[0] == '@' ? "" : "@", ivn0);   /* the symbol's text, with or without its `@` */
    /* a boxed receiver can be an instance of any class: every class with
       an Integer or Float ivar of that name can be handed the nil */
    if (scid < 0 && srt == TY_POLY && (nt_kind(nt, sav[1]) == NK_NilNode || nullable_int_value(c, sav[1]))) {
      for (int k = 0; k < c->nclasses; k++) {
        ClassInfo *pci = &c->classes[k];
        int piv = comp_ivar_index(pci, ivn);
        if (piv < 0 || pci->ivar_nullable_int[piv]) continue;
        if (!ty_is_int_or_float(pci->ivar_types[piv])) continue;
        { pci->ivar_nullable_int[piv] = 1; comp_touch_class(pci->idx); } changed = 1;
      }
      continue;
    }
    if (scid < 0 || scid >= c->nclasses) continue;
    ClassInfo *sci = NULL; int siv = -1;
    for (int k = scid; k >= 0 && siv < 0; k = c->classes[k].parent) { sci = &c->classes[k]; siv = comp_ivar_index(sci, ivn); }
    if (siv < 0 || sci->ivar_nullable_int[siv]) continue;
    if (!ty_is_int_or_float(sci->ivar_types[siv])) continue;
    if (nt_kind(nt, sav[1]) == NK_NilNode || nullable_int_value(c, sav[1])) { { sci->ivar_nullable_int[siv] = 1; comp_touch_class(sci->idx); } changed = 1; }
  }
  /* A Struct's generated constructor sets its members: from a nil
     argument, or to nil when the construction does not supply one
     (`S.new(1)` of two members; a Data raises instead). */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int recv = nt_ref(nt, id, "receiver");
    int boxed_aref = recv >= 0 && c->has_record && nt_name_is(nt, id, SYM_AREF) &&
                     infer_type(c, recv) == TY_POLY;
    /* (a Class value's `[]` on a record builds as its `new`, cplan_as_new;
       a boxed value's `[]` builds any Struct/Data class via cplan_aref_builds) */
    if (!cplan_as_new(c, id, -1) && !boxed_aref) continue;
    NodeKind rk = recv >= 0 ? nt_kind(nt, recv) : NK_SelfNode;
    if (!boxed_aref && rk != NK_SelfNode) {
      int fan; const int *fav = nt_call_args(nt, id, &fan);
      const ClsSet *fwd_rec = forwarded_record_new_classes(c, recv, fav, fan, NULL);
      if (fwd_rec) {
        if (nullable_int_value(c, fav[0])) {
          for (int k = 0; k < c->nclasses; k++) {
            if (!cls_fact_names_record_class(c, fwd_rec, id, k)) continue;
            if (cplan_new_arm_initialize(c, id, k) >= 0) continue;
            ClassInfo *ci = &c->classes[k];
            if (ci->nmembers > 0 && !ci->ivar_nullable_int[0] && ty_is_int_or_float(ci->ivar_types[0])) {
              ci->ivar_nullable_int[0] = 1; comp_touch_class(ci->idx); changed = 1;
            }
          }
        }
        continue;
      }
    }
    /* the classes the receiver can be: a class value chosen at run time
       (`(c ? A : B).new`, `[A, B][i].new`) is each of them */
    int ks[8], nk = 0;
    if (rk == NK_SelfNode) {
      /* `new(...)` / `self.new(...)` in a class method of the Struct / Data
         itself (`def self.of(path, line = nil) = new(path:, line:)`) */
      Scope *ns = comp_scope_of(c, id);
      if (ns && ns->is_cmethod && ns->class_id >= 0) ks[nk++] = ns->class_id;
    }
    else nk = new_recv_classes(c, recv, ks, 8);
    /* a class value no analysis names (`Object.const_get(x).new`): the
       run-time switch constructs any Struct of the program with the
       arguments given and nil for the rest (#9093: a typed member got 0.0
       where CRuby has nil); an argument that may be nil makes its member
       nullable there too, as the arguments' types reach the members
       (struct_new_types_members_at) */
    int every = nk == 0 && new_recv_every_class(c, recv);
    int nloop = every ? c->nclasses : nk;
    for (int q = 0; q < nloop; q++) {
    int k = every ? q : ks[q];
    if (k < 0 || !(c->classes[k].is_struct || c->classes[k].is_data) ||
        (boxed_aref && (!cplan_aref_builds(c, id, k) || !dynamic_new_may_reach(c, id, k))) ||
        cplan_hook_target(c, rk == NK_SelfNode ? -1 : id, k, "initialize", NULL) >= 0) continue;
    ClassInfo *ci = &c->classes[k];
    int an; const int *av = nt_call_args(nt, id, &an);
    /* a splat or a `**` member is boxed (struct_new_types_members) */
    int plain = !nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_BLOCK);
    int kwh = an == 1 && nt_kind(nt, av[0]) == NK_KeywordHashNode && ci->kw_init != -1 ? av[0] : -1;
    /* (a keyword_init Struct takes a literal Hash, `k.new({n: nil})`, as its keywords) */
    if (an == 1 && kwh < 0 && nt_kind(nt, av[0]) == NK_HashNode && ci->is_struct && !ci->is_data && ci->kw_init > 0) kwh = av[0];
    /* (a keyword_init Struct's one positional is its keywords as a Hash, or raises: no member's value) */
    if (an == 1 && kwh < 0 && ci->is_struct && !ci->is_data && ci->kw_init > 0) continue;
    int kn = 0; const int *ke = kwh >= 0 ? nt_arr(nt, kwh, "elements", &kn) : NULL;
    for (int e = 0; e < kn && plain; e++) plain = nt_kind(nt, ke[e]) == NK_AssocNode;
    if (!plain) continue;
    for (int m = 0; m < ci->nivars; m++) {
      int array = m < ci->nmembers && ty_is_num_array(ci->ivar_types[m]);
      if (!array && (ci->ivar_nullable_int[m] || !ty_is_int_or_float(ci->ivar_types[m]))) continue;
      int vnode = kwh < 0 && m < an ? av[m] : -1, cnil = 0;
      for (int e = 0; e < kn; e++) {
        int key = nt_ref(nt, ke[e], "key");
        const char *kv = nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
        if (kv && sp_streq(kv, ci->ivars[m] + 1)) vnode = nt_ref(nt, ke[e], "value");
        /* (a computed key, or a String one, may name any member: its value may be this one's) */
        else if (!kv && scalar_input_may_be_nil(c, nt_ref(nt, ke[e], "value"))) cnil = 1;
      }
      if (array) {
        if (vnode < 0 || !ty_is_num_array(infer_type(c, vnode))) continue;
        unsigned char *bits = &ci->ivar_nullable_int_elem[m];
        if (*bits & NIE_STORED) changed |= mark_elem_slot(c, vnode, nie_alias_bits(*bits));
        if (!(*bits & NIE_REACH) && elem_nil_reach_expr(c, vnode)) { *bits |= NIE_REACH; changed = 1; }
        if (!(*bits & NIE_MARKED) && nullable_int_elem_expr(c, vnode)) { *bits |= NIE_MARKED; changed = 1; }
        continue;
      }
      if (cnil || (vnode < 0 ? !ci->is_data : scalar_input_may_be_nil(c, vnode))) {
        { ci->ivar_nullable_int[m] = 1; comp_touch_class(ci->idx); } changed = 1;
      }
    }
    }
  }
  changed |= ivar_nullable_across_parents(c);
  for (int k = 0; c->has_arysub && k < c->nclasses; k++) {
    if (!comp_ary_is_str(c, k)) continue;
    ClassInfo *ci = &c->classes[k];
    for (int iv = 0; iv < ci->nivars; iv++)
      if (ty_is_int_or_float(ci->ivar_types[iv]) && allocated_without(c, k, ci->ivars[iv]))
        changed |= ivar_slot_mark_nullable(ci, iv);
  }
  /* an ivar remove_instance_variable names reads nil after the removal */
  ANameHash removed = {0};
  for (int i = 0; i < c->pres.n; i++)
    if (c->pres.flags[i] & PRES_REMOVED) anh_add(&removed, c->pres.names[i]);
  for (int k = 0; removed.n && k < c->nclasses; k++)
    for (int iv = 0; iv < c->classes[k].nivars; iv++)
      if (anh_has(&removed, c->classes[k].ivars[iv])) changed |= ivar_slot_mark_nullable(&c->classes[k], iv);
  anh_free(&removed);
  return changed;
}
/* May pattern pat match nil? A number, a range or a number's class does not. */
static int pattern_matches_nil(const NodeTable *nt, int pat) {
  if (pat < 0) return 0;
  switch (nt_kind(nt, pat)) {
    case NK_IntegerNode: case NK_FloatNode: case NK_RangeNode: return 0;
    case NK_ConstantReadNode: {
      const char *cn = nt_str(nt, pat, "name");
      return !(cn && (sp_streq(cn, "Integer") || sp_streq(cn, "Float") || sp_streq(cn, "Numeric")));
    }
    case NK_AlternationPatternNode: return pattern_matches_nil(nt, nt_ref(nt, pat, "left")) || pattern_matches_nil(nt, nt_ref(nt, pat, "right"));
    case NK_CapturePatternNode: return pattern_matches_nil(nt, nt_ref(nt, pat, "value"));
    default: return 1;
  }
}
/* Pattern pat without its guard, or -1 */
static int pattern_unguarded(const NodeTable *nt, int pat) {
  if (pat >= 0 && (nt_kind(nt, pat) == NK_IfNode || nt_kind(nt, pat) == NK_UnlessNode)) {
    int n = 0;
    const int *b = nt_arr(nt, nt_ref(nt, pat, "statements"), "body", &n);
    pat = n == 1 ? b[0] : -1;
  }
  return pat;
}
/* The target an unguarded pattern (`x`, `P => x`) binds its whole subject
   to, or -1 */
static int pattern_whole_target(const NodeTable *nt, int pat) {
  if (pat >= 0 && nt_kind(nt, pat) == NK_CapturePatternNode) pat = nt_ref(nt, pat, "target");
  return pat >= 0 && nt_kind(nt, pat) == NK_LocalVariableTargetNode ? pat : -1;
}
static LocalVar *target_local(Compiler *c, int t) {
  Scope *s = comp_scope_of(c, t);
  const char *nm = nt_str(c->nt, t, "name");
  return s && nm ? scope_local(s, nm) : NULL;
}
/* A pattern that binds its whole subject binds the subject's nil: mark the
   local, where it has the subject's type. A pattern does not widen a
   parameter, so a parameter is marked only where each target of its name
   binds a whole subject of the parameter's type. */
static int mark_nullable_pattern_locals(Compiler *c) {
  const NodeTable *nt = c->nt;
  static const NodeKind kinds[] = { NK_CaseMatchNode, NK_MatchRequiredNode, NK_MatchPredicateNode };
  int changed = 0, np = 0, cp = 0, *params = NULL;
  for (int k = 0; k < 3; k++) NT_FOREACH_KIND(nt, kinds[k], id) {
    int is_case = kinds[k] == NK_CaseMatchNode, sub = nt_ref(nt, id, is_case ? "predicate" : "value"), nw = 1;
    const int *whens = is_case ? nt_arr(nt, id, "conditions", &nw) : NULL;
    TyKind st = sub >= 0 ? infer_type(c, sub) : TY_UNKNOWN;
    if (!ty_is_int_or_float(st) || !nullable_int_value(c, sub)) continue;
    for (int w = 0; w < nw; w++) {
      int pat = pattern_unguarded(nt, nt_ref(nt, is_case ? whens[w] : id, "pattern")), t = pattern_whole_target(nt, pat);
      LocalVar *tl = t >= 0 ? target_local(c, t) : NULL;
      if (!tl || tl->type != st || tl->nullable_int) continue;
      if (nt_kind(nt, pat) == NK_CapturePatternNode && !pattern_matches_nil(nt, pat)) continue;
      if (tl->is_param || tl->is_block_param) {
        SP_VEC_ENSURE(params, cp, np + 1, 8);
        params[np++] = t;
      }
      else { tl->nullable_int = 1; changed = 1; }
    }
  }
  if (!np) return changed;
  char *whole = sp_xcalloc((size_t)nt->count, 1);
  for (int k = 0; k < 3; k++) NT_FOREACH_KIND(nt, kinds[k], id) {
    int is_case = kinds[k] == NK_CaseMatchNode, sub = nt_ref(nt, id, is_case ? "predicate" : "value"), nw = 1;
    const int *whens = is_case ? nt_arr(nt, id, "conditions", &nw) : NULL;
    for (int w = 0; w < nw && sub >= 0; w++) {
      int t = pattern_whole_target(nt, pattern_unguarded(nt, nt_ref(nt, is_case ? whens[w] : id, "pattern")));
      LocalVar *tl = t >= 0 ? target_local(c, t) : NULL;
      if (tl && tl->type == infer_type(c, sub)) whole[t] = 1;
    }
  }
  NT_FOREACH_KIND(nt, NK_LocalVariableTargetNode, t) {
    LocalVar *tl = whole[t] ? NULL : target_local(c, t);
    if (tl) tl->pat_part = 1;
  }
  free(whole);
  for (int i = 0; i < np; i++) {
    LocalVar *tl = target_local(c, params[i]);
    if (!tl->pat_part && !tl->nullable_int) { tl->nullable_int = 1; changed = 1; }
  }
  free(params);
  return changed;
}

/* Propagate nilable-scalar marks through call arguments, block params, and destructuring. */
static int mark_nullable_param_block_round(Compiler *c, const NamedMethod *imeth, int nimeth,
                                           int **cm_cls_p, int *cm_cap_p) {
  const NodeTable *nt = c->nt;
  int *cm_cls = *cm_cls_p, cm_cap = *cm_cap_p;
  int *caps = NULL, ncaps = -1;
  int changed = 0;
  /* A PARAMETER bound from such a value carries nil into the callee,
     where boxing it (`other.inspect`, `x == other`) has the same problem the
     local marking exists to prevent. */
  /* (so does the value of a conditional attribute write, `o.n &&= nil`, which the writer takes: a call of no call
     node, infer_conditional_writer_param) */
  static const NodeKind cwk[] = { NK_CallAndWriteNode, NK_CallOrWriteNode };
  for (int q = 0; q < 2; q++)
    NT_FOREACH_KIND(nt, cwk[q], id) {
      int wr = nt_ref(nt, id, "receiver"), wv = nt_ref(nt, id, "value");
      const char *wn = nt_str(nt, id, "name");
      TyKind wrt = wr >= 0 ? infer_type(c, wr) : TY_UNKNOWN;
      if (wv < 0 || !wn || !ty_is_object(wrt)) continue;
      int wmi = call_target(c, id, ty_object_class(wrt), wn, CT_WRITER, NULL);
      if (wmi >= 0) changed |= mark_nullable_params_of_args(c, &wv, 1, wmi);
    }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int recv = nt_ref(nt, id, "receiver");
    int mi = recv < 0 ? comp_self_call_mi(c, id, nt_str(nt, id, "name")) : -1;
    /* a bare `new(...)` in a class method or a class body builds an
       instance of that class: initialize's parameters take the nil, as
       `W.new(k)`'s do below (#8572) */
    if (mi < 0 && recv < 0 && nt_name_is(nt, id, SYM_NEW)) {
      Scope *bs = comp_scope_of(c, id);
      int bk = bs->def_node >= 0 ? (bs->is_cmethod ? bs->class_id : -1)
             : (c->node_cbody && id < c->node_cap ? c->node_cbody[id] : -1);
      if (bk >= 0) mi = cplan_hook_target(c, bs->def_node >= 0 ? -1 : id, bk, "initialize", NULL);
    }
    changed |= mark_nullable_params_of_new(c, id, mi);
    if (mi < 0 && recv >= 0) {
      TyKind rt = infer_type(c, recv);
      if (ty_is_object(rt))
        mi = call_target(c, id, ty_object_class(rt), nt_str(nt, id, "name"), 0, NULL);
      /* a builtin-typed receiver calling a method the program adds to
         Object that no builtin row serves: codegen's Object fallback
         reaches it, so the nil its arguments carry marks it (`12.enc(nil)`) */
      else if (rt != TY_POLY && rt != TY_UNKNOWN && rt != TY_VOID &&
               !nt_is_const_ref_kind(nt_kind(nt, recv)) &&
               nt_str(nt, id, "name")) {
        int oci = comp_core_class(c, CORE_OBJECT);
        int omi = oci >= 0 ? call_target(c, id, oci, nt_str(nt, id, "name"), CT_OWN, NULL) : -1;
        int ba = nt_ref(nt, id, "arguments"); int bac = 0;
        if (ba >= 0) nt_arr(nt, ba, "arguments", &bac);
        if (omi >= 0 && !bop_find(rt, nt_str(nt, id, "name"), bac, nt_ref(nt, id, "block") >= 0)) mi = omi;
        /* ... and a method the program defines on the builtin class itself
           (`class Float; def <(other)`): the reopen answers the call, so
           the nil an argument can be reaches its parameter, which holds it
           beside the value */
        int bcn = builtin_class_of_type(rt) || rt == TY_ENUMERATOR ? core_of_type(rt) : -1;
        int bci = bcn >= 0 ? comp_core_class(c, bcn) : -1;
        int bmi = bci >= 0 ? call_target(c, id, bci, nt_str(nt, id, "name"), CT_OWN, NULL) : -1;
        if (bmi >= 0) mi = bmi;
        /* ... and a public NilClass method a nullable String, Integer or Float
           receiver may dispatch to at run time (cplan_nil_scalar_reach): its
           parameters take the nil an argument can carry too */
        int nmi = cplan_nil_scalar_target(c, id, cplan_call_name(nt, id), rt);
        if (nmi >= 0) changed |= mark_nullable_params_of_call(c, id, nmi);
      }
      /* `W.new(k)` binds initialize's parameters, and `W.build(k)` a class
         method's: neither receiver is an instance, so the arm above cannot
         see them and the nil stopped at the constructor (#3505). A
         scoped receiver (`Views::Inbox.label(@page)`) resolves by its leaf
         name, the key classes are indexed under (#5091). */
      else if (nt_is_const_ref_kind(nt_kind(nt, recv))) {
        const char *cnm = nt_str(nt, id, "name");
        int rci = const_node_class_index(c, recv);
        if (rci >= 0)
          mi = is_new_name(cnm) ? cplan_hook_target(c, id, rci, "initialize", NULL)
                                    : call_target(c, id, rci, cnm, CT_CMETHOD, NULL);
        /* a class method `new` the class has (`alias_method :new, :civil`
           in `class << self`, or a def) is what the call runs: its
           parameters take the nil too, as a call by the method's own name
           gives them */
        int nmi = rci >= 0 && is_new_name(cnm) ? call_target(c, id, rci, cnm, CT_CMETHOD, NULL) : -1;
        if (nmi >= 0 && nmi != mi) changed |= mark_nullable_params_of_call(c, id, nmi);
      }
    }
    /* (a top-level method of the name, where the receiver's class has none or is not known) */
    int top = recv >= 0 ? call_target(c, id, -1, nt_str(nt, id, "name"), CT_TOP, NULL) : -1;
    if (top >= 0 && mi < 0 && infer_type(c, recv) != TY_POLY) mi = top;
    else if (top >= 0 && top != mi) changed |= mark_nullable_params_of_call(c, id, top);
    /* `m.call(v)` on a Method, or on the Proc its to_proc made, is the only
       site of a method reached that way: it binds each method the receiver
       may hold (method_recv_nodes). A bound builtin's wrapper carries its
       receiver in the first parameter and is left alone. */
    const char *cn = nt_str(nt, id, "name");
    /* a boxed receiver binds whichever method of the name its class has:
       the dispatch's arms are every one of them, which the lookups above
       cannot name, and each takes the nil an argument can be */
    int kf = mi < 0 && recv >= 0 && cn && nt_ref(nt, id, "arguments") >= 0 ?
             named_method_first(imeth, nimeth, cn) : nimeth;
    if (kf < nimeth && sp_streq(imeth[kf].name, cn) && infer_type(c, recv) == TY_POLY) {
      /* a call with no arguments hands no parameter a nil, and a name no
         instance method has reaches no arm */
      for (int k = kf; k < nimeth && sp_streq(imeth[k].name, cn); k++)
        if (method_takes_call_args(c, &c->scopes[imeth[k].mi], id) &&   /* only a method that takes the call's arguments is its callee */
            !cls_fact_excludes(c, recv, c->scopes[imeth[k].mi].class_id))   /* ... of a class the receiver can hold (#8530) */
          changed |= mark_nullable_params_of_call(c, id, imeth[k].mi);
    }
    else if (mi >= 0) changed |= mark_nullable_params_of_call(c, id, mi);
    /* an object receiver's call, or a bare one in an instance method,
       dispatches over its class's subclasses, an arm per override
       (emit_dispatch_per_arm): each override takes the nil an argument can
       be, as the method the class answers with does */
    Scope *cs = recv < 0 ? comp_scope_of(c, id) : NULL;
    int rc = recv >= 0 ? (ty_is_object(infer_type(c, recv)) ? ty_object_class(infer_type(c, recv)) : -1)
           : cs && cs->def_node >= 0 && !cs->is_cmethod ? cs->class_id : -1;
    if (mi >= 0 && rc >= 0 && cn && call_has_nil_arg(c, id)) {
      for (int k = 0; class_has_subclass(c, rc) && k < c->nclasses; k++) {
        int kmi = k != rc && is_descendant(c, k, rc) ? call_target(c, id, k, cn, 0, NULL) : -1;
        if (kmi >= 0 && kmi != mi) changed |= mark_nullable_params_of_call(c, id, kmi);
      }
    }
    /* a bare call where self is main reaches the method of a module the
       top level includes, a copy of its own where that module took it
       from another (`include IM` in M, `include M` at the top): the first
       method of the name, which the line above marks, is not that copy,
       and the nil reached a parameter the call never binds (#9193) */
    if (recv < 0 && cn && nt_ref(nt, id, "arguments") >= 0 && self_is_main(c, id))
      for (int k = 0; k < c->ntoplevel_includes; k++) {
        int tmi = call_target(c, id, c->toplevel_includes[k], cn, 0, NULL);
        if (tmi >= 0 && tmi != mi) changed |= mark_nullable_params_of_call(c, id, tmi);
      }
    else if (recv >= 0 && cn && nt_ref(nt, id, "arguments") >= 0 && class_body_self_cmethod(c, id, recv, cn) >= 0)
      changed |= mark_nullable_params_of_call(c, id, class_body_self_cmethod(c, id, recv, cn));
    /* a class value, boxed or not (`[Q, R].each { |o| o.cm(k: nil) }`),
       binds the class method of the name any class has */
    /* (but a compiler-made ivar accessor on a constant is that class's alone, found above: every class has
       one of the name, a walk of them all for each call) */
    else if (recv >= 0 && cn && nt_ref(nt, id, "arguments") >= 0 &&
             !(mi >= 0 && is_class_ivar_accessor_name(cn) && nt_is_const_ref_kind(nt_kind(nt, recv))) &&
             (infer_type(c, recv) == TY_CLASS || infer_type(c, recv) == TY_POLY)) {
      /* (only a class with a class-side scope of the name, or a pin of the call, answers CT_OWN: asking every class for each such call was a twentieth of a large program's compile) */
      int rk = c->ver_built && !cplan_pinned(c, id) && nt_is_const_ref_kind(nt_kind(nt, recv)) ? const_node_class_index(c, recv) : -1;
      /* (a constant that names a class: that class and those above it) */
      if (rk >= 0)
        for (int k = rk; k >= 0; k = c->classes[k].parent) {
          int cmi = call_target(c, id, k, cn, CT_OWN | CT_CMETHOD, NULL);
          if (cmi >= 0) changed |= mark_nullable_params_of_call(c, id, cmi);
        }
      else if (!c->ver_built || cplan_pinned(c, id))
        for (int k = 0; k < c->nclasses; k++) {
          int cmi = call_target(c, id, k, cn, CT_OWN | CT_CMETHOD, NULL);   /* an inherited one is its definer's */
          if (cmi >= 0) changed |= mark_nullable_params_of_call(c, id, cmi);
        }
      else {
        int nk = 0;
        for (int s = an_scopes_named_first(c, cn); s >= 0; s = an_scopes_named_next(c, cn, s)) {
          int sk = c->scopes[s].class_id;
          if (!c->scopes[s].is_cmethod || sk < 0 || sk >= c->nclasses) continue;
          SP_VEC_ENSURE(cm_cls, cm_cap, nk + 1, 16);
          cm_cls[nk++] = sk;
        }
        if (nk > 1) qsort(cm_cls, (size_t)nk, sizeof(int), sp_int_cmp);
        for (int j = 0; j < nk; j++) {
          if (j > 0 && cm_cls[j] == cm_cls[j - 1]) continue;
          int cmi = call_target(c, id, cm_cls[j], cn, CT_OWN | CT_CMETHOD, NULL);   /* an inherited one is its definer's */
          if (cmi >= 0) changed |= mark_nullable_params_of_call(c, id, cmi);
        }
      }
    }
    /* UnboundMethod#bind_call puts self before the actual arguments.
       Use the same slice as bind_unbound_invocation, including self for
       a builtin wrapper whose first parameter receives it. */
    if (recv >= 0 && is_bind_call(cn) && infer_type(c, recv) == TY_METHOD) {
      int n; const int *args = nt_call_args(nt, id, &n);
      int *nodes, count = method_recv_nodes(c, recv, &nodes);
      for (int j = 0; n && j < count; j++) {
        int target = method_obj_target_mi(c, nodes[j]);
        if (target < 0) continue;
        int skip = method_call_param_shift(c, nodes[j], target) ? 0 : 1;
        changed |= mark_nullable_params_of_args(c, args + skip, n - skip, target);
      }
      free(nodes);
    }
    if (recv >= 0 && cn && is_proc_invoke(cn) && mi < 0) {
      TyKind rt = infer_type(c, recv);
      int *mns = NULL;
      int nmn = rt == TY_METHOD && is_method_invoke(cn) ? method_recv_nodes(c, recv, &mns)
              : rt == TY_PROC ? proc_to_proc_method_nodes(c, recv, &mns) : 0;
      /* A captured method called through a container can receive a
         nullable Integer or Float even if a direct call never passes nil. */
      int boxed = !nmn && an_program_builds_methods(c) &&
                  ((rt == TY_METHOD && is_method_invoke(cn)) ||
                   (rt == TY_PROC && !sb_proc_only_literal(c, recv, 0)) ||
                   (rt == TY_POLY && boxed_recv_may_be_callable(c, recv, cn)));
      if (boxed) {
        int n; const int *args = nt_call_args(nt, id, &n);
        int nilable = 0;
        for (int i = 0; i < n && !nilable; i++)
          nilable = nt_kind(nt, args[i]) == NK_KeywordHashNode || nullable_int_value(c, args[i]);
        if (!nilable) continue;
        if (ncaps < 0) caps = method_caps_boxed(c, &ncaps);
        nmn = ncaps;
      }
      for (int j = 0; j < nmn; j++) {
        int mn = boxed ? caps[j] : mns[j];
        int tmi = method_obj_target_mi(c, mn);
        if (tmi < 0) continue;
        if (!method_call_param_shift(c, mn, tmi)) {
          if (!boxed || method_takes_call_args(c, &c->scopes[tmi], id))
            changed |= mark_nullable_params_of_call(c, id, tmi);
        }
        else if (!boxed && nt_ref(nt, mn, "receiver") >= 0) {
          /* a builtin's wrapper takes the Method's receiver first, then what
             the call passes (`floats.method(:push).call(nil_or_float)`) */
          int n; const int *args = nt_call_args(nt, id, &n);
          int *wa = sp_xmalloc(sizeof(int) * (size_t)(n + 1));
          wa[0] = nt_ref(nt, mn, "receiver");
          for (int k = 0; k < n; k++) wa[k + 1] = args[k];
          changed |= mark_nullable_params_of_args(c, wa, n + 1, tmi);
          free(wa);
        }
      }
      free(mns);
    }
  }
  free(caps);
  /* ... and a Thread.new block's Integer or Float parameter takes the nil
     its argument can be */
  changed |= mark_nullable_thread_params(c);
  bind_case_callable_subjects(c, 1, &changed);
  NT_FOREACH_KIND(nt, NK_SuperNode, id)
    changed |= mark_nullable_super_params(c, id, mark_nullable_params_of_call);
  NT_FOREACH_KIND(nt, NK_ForwardingSuperNode, id)
    changed |= mark_nullable_super_params(c, id, mark_nullable_params_of_zsuper);
  /* A BLOCK parameter bound from such a value: the sites that bind the
     block -- each yield of the method the call reaches, or an
     instance_exec's own arguments -- typed again by the binding plan
     (block_site_types), which records a value that may be nil as BS_NIL.
     An Integer or a Float required or optional stays that type, its
     binders handing the nil through, so it is marked here as
     block_settle_types marks one during inference: a value the rounds above
     made nilable since (a local copied from a missed read) was not one yet
     then, and `yield(i == 0 ? nil : i)` left `Integer === a` true. */
  {
    char *hot = NULL;
    for (int si = 1; si < c->nscopes; si++) {
      /* (one an_phase_procs or an_lower_yielders made a function taking its block as a Proc yields as before) */
      if (!c->scopes[si].yields && !c->scopes[si].is_lowered_yield) continue;
      const int *sites = NULL;
      int ns = block_sites(c, si, &sites);
      for (int k = 0; k < ns; k++) {
        int a = nt_ref(nt, sites[k], "arguments"); int an = 0;
        const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
        if (!av || !site_args_may_be_nil(c, av, an)) continue;
        if (!hot) hot = sp_xcalloc((size_t)c->nscopes, 1);
        hot[si] = 1;
        break;
      }
    }
    NT_FOREACH_KIND(nt, NK_CallNode, u) {
      int blk = nt_ref(nt, u, "block");
      if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
      const char *un = nt_str(nt, u, "name");
      int iex = un && sp_streq(un, "instance_exec");
      int ia = iex ? nt_ref(nt, u, "arguments") : -1; int ian = 0;
      const int *iav = ia >= 0 ? nt_arr(nt, ia, "arguments", &ian) : NULL;
      if (iex ? !(iav && site_args_may_be_nil(c, iav, ian)) : !hot) continue;
      Scope *bs = comp_scope_of(c, blk);
      BlockSig bsig;
      block_sig(c, nt_ref(nt, blk, "parameters"), 0, &bsig);
      int np = bsig.P + bsig.O + bsig.Q;
      if (!bs || (np == 0 && bsig.nk == 0)) continue;
      TyKind *pos = sp_xcalloc((size_t)(np + bsig.nk + 1), sizeof(TyKind));
      char *absent = sp_xcalloc((size_t)np + 1, 1);
      if (iex) block_site_types(c, &bsig, iav, ian, pos, absent, pos + np);
      else for (int si = 1; si < c->nscopes; si++) {
        if (!hot[si] || !an_call_targets_scope(c, u, si, &c->scopes[si])) continue;
        const int *sites = NULL;
        int ns = block_sites(c, si, &sites);
        for (int k = 0; k < ns; k++) {
          int a = block_site_args(c, si, sites[k], u); int an = 0;
          const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
          block_site_types(c, &bsig, av, an, pos, absent, pos + np);
        }
      }
      /* the posts after a splat too: `|a, *r, b|` binds b from the last
         argument */
      for (int i = 0; i < np; i++) {
        if (!(absent[i] & BS_NIL)) continue;
        const char *pnm = block_sig_name(c, &bsig, i);
        LocalVar *pv = pnm ? scope_local(bs, pnm) : NULL;
        if (!pv || (!ty_is_int_or_float(pv->type)) || pv->nullable_int) continue;
        pv->nullable_int = 1; changed = 1;
      }
      /* a keyword the sites bind (`yield(k: a)`) from arguments that may
         be nil: the binding plan keeps no per-key nil, so the slot holds
         its nil beside the value whenever a site may pass one */
      for (int ki = 0; ki < bsig.nk; ki++) {
        const char *kn = block_keyword_name(c, blk, ki);
        LocalVar *pv = kn ? scope_local(bs, kn) : NULL;
        if (!pv || (!ty_is_int_or_float(pv->type)) || pv->nullable_int) continue;
        pv->nullable_int = 1; changed = 1;
      }
      free(pos); free(absent);
    }
    free(hot);
  }
  /* A destructuring target the right side cannot supply gets nil, through a
     target node rather than a write node of its own -- `a, b, *c, d, e = 1`
     leaves nil in every int slot after the first. */
  NT_FOREACH_KIND(nt, NK_MultiWriteNode, id) {
    int v = nt_ref(nt, id, "value");
    /* how many values the right side statically supplies: an array literal
       supplies its elements, a scalar supplies exactly one, and anything
       else (an array-valued call or local) is only known at runtime. */
    int supply = 0;
    if (masgn_tuple_rhs(nt, v)) nt_arr(nt, v, "elements", &supply);
    else if (v >= 0 && nt_kind(nt, v) != NK_NilNode && !ty_is_array(infer_type(c, v))) supply = 1;
    int tn2 = 0; const int *tv2 = nt_arr(nt, id, "lefts", &tn2);
    int en2 = 0; const int *ev2 = masgn_tuple_rhs(nt, v) ? nt_arr(nt, v, "elements", &en2) : NULL;
    for (int k = 0; tv2 && k < tn2; k++) {
      if (nt_kind(nt, tv2[k]) != NK_LocalVariableTargetNode) continue;
      /* A target the right side supplies takes that value, which can be
         nil as a plain write's can: `a, b = z, 0` with z an
         Integer that may be nil left `a >= 0` comparing it as a number. */
      if (k < supply) {
        int sv2 = ev2 ? (k < en2 ? ev2[k] : -1) : v;
        if (sv2 < 0 || !nullable_int_value(c, sv2)) continue;
      }
      const char *tn = nt_str(nt, tv2[k], "name");
      Scope *ts = tn ? comp_scope_of(c, tv2[k]) : NULL;
      LocalVar *tl = ts ? scope_local(ts, tn) : NULL;
      if (tl && (ty_is_int_or_float(tl->type)) && !tl->nullable_int) { tl->nullable_int = 1; changed = 1; }
    }
    /* a target after the splat is supplied only when the right side is long
       enough, which a static count almost never proves */
    int rn2 = 0; const int *rv2 = nt_arr(nt, id, "rights", &rn2);
    for (int k = 0; rv2 && k < rn2; k++) {
      if (nt_kind(nt, rv2[k]) != NK_LocalVariableTargetNode) continue;
      const char *tn = nt_str(nt, rv2[k], "name");
      Scope *ts = tn ? comp_scope_of(c, rv2[k]) : NULL;
      LocalVar *tl = ts ? scope_local(ts, tn) : NULL;
      if (tl && (ty_is_int_or_float(tl->type)) && !tl->nullable_int) { tl->nullable_int = 1; changed = 1; }
    }
  }
  changed |= mark_nullable_pattern_locals(c);
  *cm_cls_p = cm_cls;
  *cm_cap_p = cm_cap;
  return changed;
}

/* A singleton's override (an extend's copy, `def o.m`) runs the parent's
   method through its own C function until its statement has run
   (emit_method's early-call arm), so a parent of its type that answers nil
   makes it answer nil too. The parent is the one sg_delegate_scope asks
   for, with no site. Whether a return was marked. */
static int sg_override_nullable_rets(Compiler *c) {
  int changed = 0;
  for (int mi = 1; mi < c->nscopes; mi++) {
    Scope *s = &c->scopes[mi];
    if (s->ret_nullable_int || !ty_is_int_or_float(s->ret) || s->class_id < 0 || s->is_cmethod || !s->name) continue;
    const ClassInfo *k = &c->classes[s->class_id];
    if (!k->is_singleton_of || k->is_value_type || k->parent < 0) continue;
    int pm = call_target(c, -1, k->parent, s->name, CT_METHODS | CT_SHARED, NULL);
    if (pm < 0 || pm >= c->nscopes || pm == mi) continue;
    const Scope *ps = &c->scopes[pm];
    if (ps->ret == s->ret && ps->ret_nullable_int) { s->ret_nullable_int = 1; changed = 1; }
  }
  return changed;
}

/* The nil marks of each scope (its locals' and its return's), of each class's class variables, and of the globals, as
   counts: the marks are only ever set, so a count that moved is a slot marked since the last look. */
typedef struct { int *scope, *cls, gv, nscopes, nclasses; } NnMarkSig;
static int nn_scope_marks(const Scope *s) {
  int n = s->ret_nullable_int ? 1 : 0;
  for (int i = 0; i < s->nlocals; i++) n += (s->locals[i].nullable_int ? 1 : 0) + (s->locals[i].nullable_int_elem ? 1 : 0);
  return n;
}
static int nn_class_marks(const ClassInfo *ci) {
  int n = 0;
  for (int i = 0; ci->cvar_nullable_int && i < ci->ncvars; i++)
    n += (ci->cvar_nullable_int[i] ? 1 : 0) + ci->cvar_nullable_int_elem[i];
  return n;
}
static int nn_gvar_marks(const Compiler *c) {
  int n = 0;
  for (int i = 0; i < c->ngvars; i++) n += (c->gvars[i].nullable_int ? 1 : 0) + c->gvars[i].nullable_int_elem;
  return n;
}
static void nn_marks_take(Compiler *c, NnMarkSig *g) {
  g->nscopes = c->nscopes; g->nclasses = c->nclasses;
  g->scope = sp_xrealloc(g->scope, sizeof(int) * (size_t)(c->nscopes > 0 ? c->nscopes : 1));
  g->cls = sp_xrealloc(g->cls, sizeof(int) * (size_t)(c->nclasses > 0 ? c->nclasses : 1));
  for (int i = 0; i < c->nscopes; i++) g->scope[i] = nn_scope_marks(&c->scopes[i]);
  for (int k = 0; k < c->nclasses; k++) g->cls[k] = nn_class_marks(&c->classes[k]);
  g->gv = nn_gvar_marks(c);
}
/* A mark is a slot's change that inference reads (repr_has_opt, an_program_makes_open_range's nilable ends): the
   owner of each slot marked since the last look moves, as a setter's write would move it. An instance variable's
   mark moves its class where it is set. */
static void nn_marks_moved(Compiler *c, NnMarkSig *g) {
  if (c->nscopes != g->nscopes || c->nclasses != g->nclasses) { comp_touch_global(); nn_marks_take(c, g); return; }
  for (int i = 0; i < c->nscopes; i++) {
    int n = nn_scope_marks(&c->scopes[i]);
    if (n != g->scope[i]) { g->scope[i] = n; comp_touch_scope(i); }
  }
  for (int k = 0; k < c->nclasses; k++) {
    int n = nn_class_marks(&c->classes[k]);
    if (n != g->cls[k]) { g->cls[k] = n; comp_touch_class(k); }
  }
  int n = nn_gvar_marks(c);
  if (n != g->gv) { g->gv = n; comp_touch_global(); }
}
/* A mark set in a round: its owner moves now, as nn_marks_moved would move it at the round's end, so that an answer
   the round derives after it, reading the mark (nullable_int_value), is not kept on the slot as it was before */
static void nn_mark_now(Compiler *c, NnMarkSig *g, const Scope *s) {
  int i = s ? (int)(s - c->scopes) : -1;
  if (i >= 0 && i < c->nscopes && i < g->nscopes) { comp_touch_scope(i); g->scope[i] = nn_scope_marks(&c->scopes[i]); }
  else comp_touch_global();
}
/* A pattern that binds the whole subject (`in x`, `in P => x`) stores its nil
   as `x = subject` does: an Integer or Float slot it may reach is nullable. */
static int mark_pattern_nil_binds(Compiler *c, NnMarkSig *g) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  NT_FOREACH_KIND(nt, NK_CaseMatchNode, id) {
    int pred = nt_ref(nt, id, "predicate"), cn = 0, nil = -1;
    const int *conds = nt_arr(nt, id, "conditions", &cn);
    for (int k = 0; pred >= 0 && k < cn; k++) {
      int pat = nt_kind(nt, conds[k]) == NK_InNode ? nt_ref(nt, conds[k], "pattern") : -1;
      if (pat >= 0 && nt_is_cond_kind(nt_kind(nt, pat))) {   /* `in x if guard` wraps the pattern */
        int st = nt_ref(nt, pat, "statements"), bn = 0;
        const int *body = st >= 0 ? nt_arr(nt, st, "body", &bn) : NULL;
        pat = bn > 0 ? body[0] : -1;
      }
      if (pat >= 0 && nt_kind(nt, pat) == NK_CapturePatternNode) pat = nt_ref(nt, pat, "target");
      if (pat < 0 || nt_kind(nt, pat) != NK_LocalVariableTargetNode) continue;
      const char *nm = nt_str(nt, pat, "name");
      LocalVar *lv = nm ? scope_local(comp_scope_of(c, conds[k]), nm) : NULL;
      if (!lv || !ty_is_int_or_float(lv->type) || lv->nullable_int) continue;
      if (nil < 0) {
        TyKind t = infer_type(c, pred);
        nil = t == TY_POLY ? 2 : t == TY_NIL || nullable_int_value(c, pred);
      }
      /* (a parameter still unboxed beside a boxed subject is one the pattern does not widen: codegen refuses it) */
      if (nil && !(nil == 2 && pm_param_kept(comp_scope_of(c, conds[k]), lv))) {
        lv->nullable_int = 1; nn_mark_now(c, g, comp_scope_of(c, conds[k])); changed = 1;
      }
    }
  }
  return changed;
}

static int nn_ret_wants_mark(const Scope *s) {
  return !s->ret_nullable_int &&
         (ty_is_int_or_float(s->ret) || (ty_is_untyped(s->ret) && s->yields));
}

static int nn_lv_wants_mark(const LocalVar *lv, int allow_poly) {
  return lv && !lv->nullable_int &&
         (ty_is_int_or_float(lv->type) || (allow_poly && lv->type == TY_POLY));
}

static int nn_mark_lv(Compiler *c, NnMarkSig *sig, const Scope *sc, LocalVar *lv) {
  lv->nullable_int = 1;
  nn_mark_now(c, sig, sc);
  return 1;
}

static void mark_nullable_seeds(Compiler *c) {
  const NodeTable *nt = c->nt;
  /* A scalar local a read can reach before any write starts as its nil and
     carries it (du_read_maybe_unset); the rounds below spread the mark */
  {
    /* `x &&= v` and `x += v` read x before they write it: an unassigned x
       there is nil, which `&&=` keeps and `+=` raises on, where the zero
       start was truthy and counted */
    static const NodeKind rk[] = { NK_LocalVariableReadNode, NK_LocalVariableAndWriteNode,
                                   NK_LocalVariableOperatorWriteNode };
    for (int q = 0; q < 3; q++)
    for (int r = comp_kind_first(c, rk[q]); r >= 0; r = comp_kind_next(c, r)) {
      if (nt_kind(nt, r) != rk[q]) continue;
      const char *nm = nt_str(nt, r, "name");
      Scope *rs = nm ? comp_scope_of(c, r) : NULL;
      LocalVar *lv = rs ? scope_local(rs, nm) : NULL;
      if (!lv || lv->is_param || lv->is_block_param || lv->maybe_unset ||
          !ty_is_int_or_float(lv->type)) continue;
      if (du_read_maybe_unset(c, r, nm)) { lv->maybe_unset = 1; lv->nullable_int = 1; ivsw_forget(); }
    }
  }
  /* A method whose tail reads a local that only ever holds nil (nil_only,
     the late widening's boxed nil) returns nil: known before any round, so
     seeded here rather than found by the first round, which then ran one
     more to see nothing else change -- a round over every node, which the
     builtins' per-site helpers (__enum_find__N's `found`) cost every
     program (scale-test). The rule in the rounds would set the same. */
  for (int mi = 1; mi < c->nscopes; mi++) {
    Scope *s = &c->scopes[mi];
    if (!nn_ret_wants_mark(s)) continue;
    int tail = scope_body_last(c, mi);
    if (tail >= 0 && for_each_value_position(nt, tail, VPS_ALL, nn_nil_only_leaf, c))
      s->ret_nullable_int = 1;
  }
  /* An --rbs `Integer?` return is the seeded form of the same property the
     rounds below infer, so start the propagation from it. */
  for (int mi = 1; mi < c->nscopes; mi++)
    /* nullable_int is the SCALAR nil-flag property; a nilable string is
       recorded by ret_rbs_nilable alone (its nil is NULL, not a nil flag),
       so it must not seed this flag. */
    if (c->scopes[mi].ret_rbs_nilable && ty_is_int_or_float(c->scopes[mi].ret))
      c->scopes[mi].ret_nullable_int = 1;
  /* A Float ivar initialize need not assign holds the constructor's nil seed
     (its nil byte, emit_ivar_nil_inits) until its first write, so a local
     copied from it can hold nil too. */
  int toplevel_cid = c->toplevel_class;
  for (int k = 0; k < c->nclasses; k++) {
    ClassInfo *ci = &c->classes[k];
    if (ci->is_struct) continue;
    /* the top level has no initialize: its ivars are statics whose reads
       the nil marks of their writes decide */
    int is_toplevel = k == toplevel_cid;
    for (int iv = 0; iv < ci->nivars; iv++)
      /* an Integer one too: nil out of band, its read is nil until the
         first write (the nil bit), and "assigned in initialize" means on
         every path (a top-level statement of initialize) */
      if ((ci->ivar_types[iv] == TY_FLOAT || (ci->ivar_types[iv] == TY_INT && !is_toplevel)) &&
          !ivar_assigned_in_initialize(c, k, ci->ivars[iv]))
        { ci->ivar_nullable_int[iv] = 1; comp_touch_class(ci->idx); }
  }
}

static int mark_nullable_returns_and_writes(Compiler *c, NnMarkSig *sig) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  /* A method whose own return expression can be nil hands it to every
     caller. Without this, only an --rbs-seeded signature made a method
     nilable, so `def pass(x) = x.p_` silently laundered the nil into a
     plain int at the caller (#3505). */
  for (int mi = 1; mi < c->nscopes; mi++) {
    Scope *s = &c->scopes[mi];
    /* (a yielding method's boxed or untyped return too: a call site
       narrows it to a number, its block's, and asks this mark) */
    if (!nn_ret_wants_mark(s)) continue;
    int tail = scope_body_last(c, mi);
    /* a body with rescue / else / ensure clauses: any arm's value */
    if (tail < 0 && s->body >= 0 && nt_kind(nt, s->body) == NK_BeginNode) tail = s->body;
    if (tail >= 0 && nullable_int_value(c, tail)) {
      s->ret_nullable_int = 1; nn_mark_now(c, sig, s); changed = 1; continue;
    }
    /* A singleton override delegates to its parent on #dup or before the
       definition runs: if the parent returns a nullable Integer/Float of
       the same kind, the override must return sp_oint/sp_ofloat too. */
    if (ty_is_int_or_float(s->ret) && s->class_id >= 0 && !c->classes[s->class_id].is_value_type) {
      const Scope *ps = sg_override_parent(c, s);
      if (ps && ps->ret == s->ret && (ps->ret_nullable_int || ps->ret_rbs_nilable)) {
        s->ret_nullable_int = 1; nn_mark_now(c, sig, s); changed = 1;
      }
    }
  }
  /* an explicit `return e` exits the method just as its tail does. Blocks
     share the enclosing method's scope, so a `return` inside one attributes
     to the method it returns from. */
  NT_FOREACH_KIND(nt, NK_ReturnNode, id) {
    Scope *rs = comp_scope_of(c, id);
    int rmi = rs ? (int)(rs - c->scopes) : -1;
    if (rmi < 1 || rmi >= c->nscopes) continue;
    Scope *s = &c->scopes[rmi];
    if (!nn_ret_wants_mark(s)) continue;
    if (nullable_int_value(c, id)) { s->ret_nullable_int = 1; nn_mark_now(c, sig, s); changed = 1; }
  }
  if (sg_override_nullable_rets(c)) changed = 1;
  for (int id = 0; id < nt->count; id++) {
    NodeKind wk = nt_kind(nt, id);
    if (wk != NK_LocalVariableWriteNode && wk != NK_LocalVariableAndWriteNode &&
        wk != NK_LocalVariableOrWriteNode) continue;
    int v = nt_ref(nt, id, "value");
    const char *ln = nt_str(nt, id, "name");
    if (v < 0 || !ln) continue;
    Scope *sc = comp_scope_of(c, id);
    LocalVar *lv = sc ? scope_local(sc, ln) : NULL;
    if (!nn_lv_wants_mark(lv, 0)) continue;
    /* An outright `i = nil` on a slot the other writes make an int leaves
       nil in it just as a search miss does, and so does a local
       only nil is written to, here or through `&&=` / `||=`; a boxed value
       (`z = f(nil)` answering poly) can be nil too, and unboxes into the
       slot with it */
    if (nullable_int_value(c, v) || infer_type(c, v) == TY_POLY)
      changed |= nn_mark_lv(c, sig, sc, lv);
  }
  if (mark_pattern_nil_binds(c, sig)) changed = 1;
  /* A proc's Integer / Float parameter: a call with fewer arguments, or a
     nil one, binds nil, so the slot holds its nil beside the value (the
     proc function binds `(argc > k) ? ... : nil`). */
  for (int id = 0; id < nt->count; id++) {
    if (!is_proc_create(c, id)) continue;
    Scope *ps = comp_scope_of(c, id);
    for (int k = 0; k < 16; k++) {
      const char *pn = proc_param_name(c, id, k);
      if (!pn) break;
      LocalVar *plv = ps ? scope_local(ps, pn) : NULL;
      if (!nn_lv_wants_mark(plv, 0)) continue;
      changed |= nn_mark_lv(c, sig, ps, plv);
    }
  }
  /* A global written from such a value carries it to every reader, just as
     a local does: `$g = a[i]` boxed the sentinel as a number (a Float's
     printed NaN) wherever $g was read. */
  NT_FOREACH_KIND(nt, NK_GlobalVariableWriteNode, id) {
    int v = nt_ref(nt, id, "value");
    LocalVar *g = elem_global(c, id);
    if (v >= 0 && g && ty_is_num_array(g->type)) {
      if (g->nullable_int_elem & NIE_STORED) changed |= mark_elem_slot(c, v, nie_alias_bits(g->nullable_int_elem));
      if (!(g->nullable_int_elem & NIE_REACH) && elem_nil_reach_expr(c, v)) { g->nullable_int_elem |= NIE_REACH; changed = 1; }
      if (!(g->nullable_int_elem & NIE_MARKED) && nullable_int_elem_expr(c, v)) { g->nullable_int_elem |= NIE_MARKED; changed = 1; }
      continue;
    }
    if (v < 0 || !nn_lv_wants_mark(g, 0)) continue;
    if (nullable_int_value(c, v) || infer_type(c, v) == TY_POLY) {
      g->nullable_int = 1; comp_touch_global(); sig->gv = nn_gvar_marks(c); changed = 1;
    }
  }
  /* A PARAMETER whose DEFAULT is the nil literal carries nil on
     every defaulted call even when each explicit call site passes a real
     number -- the number is what narrowed the slot to sp_int, and the
     call-site propagation below never sees the default. `of(path,
     line = nil)` stored the old nil sentinel boxed as an Integer: truthy, non-nil?,
     class Integer, while inspect still said nil (#4212). Only the boxing
     has to know, as everywhere in this family. */
  for (int si2 = 1; si2 < c->nscopes; si2++) {
    Scope *sc2 = &c->scopes[si2];
    if (!sc2->pdefault) continue;
    for (int pk2 = 0; pk2 < sc2->nparams; pk2++) {
      int dv2 = sc2->pdefault[pk2];
      if (dv2 < 0) continue;
      LocalVar *p2 = sc2->pnames[pk2] ? scope_local(sc2, sc2->pnames[pk2]) : NULL;
      if (!nn_lv_wants_mark(p2, 0)) continue;
      /* ... and so does any default that can be nil (`b = xs.first`, an
         ivar initialize never assigns): the slot holds its nil beside the value */
      if (nt_kind(nt, dv2) != NK_NilNode && !nullable_int_value(c, dv2)) continue;
      changed |= nn_mark_lv(c, sig, sc2, p2);
    }
  }
  /* A block's optional or keyword parameter whose default can be nil
     (`|k: @d|` under an instance_exec whose receiver has no @d) binds
     that nil whenever the call leaves it out */
  for (int q = 0; q < 2; q++) {
    NodeKind pk = q ? NK_OptionalKeywordParameterNode : NK_OptionalParameterNode;
    NT_FOREACH_KIND(nt, pk, id) {
      int dv = nt_ref(nt, id, "value");
      const char *pn = nt_str(nt, id, "name");
      if (dv < 0 || !pn) continue;
      Scope *ps = comp_scope_of(c, id);
      LocalVar *pv = ps ? scope_local(ps, pn) : NULL;
      if (!nn_lv_wants_mark(pv, 0)) continue;
      if (nt_kind(nt, dv) != NK_NilNode && !nullable_int_value(c, dv)) continue;
      changed |= nn_mark_lv(c, sig, ps, pv);
    }
  }
  return changed;
}

static int mutator_method_ref(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, call, "name");
  if (!nm || !(is_method_ref_name(nm) || sp_streq(nm, PUBLIC_METHOD_NAME))) return 0;
  int an; const int *av = nt_call_args(nt, call, &an);
  if (an != 1) return 0;
  /* (a builtin's Method has a wrapper by now, whose name the Symbol holds) */
  const char *mn = bam_wrapper_symbol(nt, av[0]) ? nt_str(nt, av[0], "bam_sym") : an_literal_name(nt, av[0]);
  return !mn || self_mutator_call(mn) || is_index_assign(mn) || is_map_bang_alias(mn);
}

static int mark_nullable_array_elems(Compiler *c) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  /* A rest target takes a slice of the source array. */
  NT_FOREACH_KIND(nt, NK_MultiWriteNode, id) {
    int rest = nt_ref(nt, id, "rest");
    if (rest < 0 || nt_kind(nt, rest) != NK_SplatNode) continue;
    int t = nt_ref(nt, rest, "expression");
    if (t < 0 || nt_kind(nt, t) != NK_LocalVariableTargetNode) continue;
    LocalVar *lv = nullable_elem_local(c, t, nt_str(nt, t, "name"));
    int v = nt_ref(nt, id, "value");
    if (lv && v >= 0 && ty_is_num_array(infer_type(c, v)) && nullable_int_elem_expr(c, v)) {
      lv->nullable_int_elem |= NIE_MARKED;
      changed = 1;
    }
  }
  /* An int/float ARRAY local holding such a value hands it to every element
     read and to the block parameter of every iteration over it. The array's
     C element type is unchanged: only the boxing has to know (#3505). */
  static const NodeKind lv_writes[] = { NK_LocalVariableWriteNode, NK_LocalVariableOperatorWriteNode };
  for (int q = 0; q < 2; q++)
  NT_FOREACH_KIND(nt, lv_writes[q], id) {
    int v = nt_ref(nt, id, "value");
    if (v < 0) continue;
    const char *nm = nt_str(nt, id, "name");
    LocalVar *lv = nullable_elem_local(c, id, nm);
    /* the value is the array itself, however it was built: a literal, an
       alias of another marked local, a chain, a method that returns one */
    if (lv && nullable_int_elem_expr(c, v)) { lv->nullable_int_elem |= NIE_MARKED; changed = 1; }
    /* += and |= copy elements without aliasing the right side. */
    if (lv_writes[q] == NK_LocalVariableOperatorWriteNode) continue;
    /* ... and a marked local marks the array it was assigned from
       (`b = a; b << nil` puts the nil in a) */
    Scope *ws = comp_scope_of(c, id);
    LocalVar *wl = ws && nm ? scope_local(ws, nm) : NULL;
    if (wl && ty_is_num_array(wl->type)) {
      if (wl->nullable_int_elem & NIE_STORED) changed |= mark_elem_slot(c, v, nie_alias_bits(wl->nullable_int_elem));
      if (!(wl->nullable_int_elem & NIE_REACH) && elem_nil_reach_expr(c, v)) { wl->nullable_int_elem |= NIE_REACH; changed = 1; }
    }
  }
  /* the same slot written through an ivar, including compound assignments */
  static const NodeKind iv_writes[] = { NK_InstanceVariableWriteNode, NK_InstanceVariableOrWriteNode,
                                        NK_InstanceVariableAndWriteNode, NK_InstanceVariableOperatorWriteNode };
  for (int q = 0; q < 4; q++)
  NT_FOREACH_KIND(nt, iv_writes[q], id) {
    int v = nt_ref(nt, id, "value");
    if (v < 0) continue;
    ClassInfo *ci = NULL;
    int iv = nullable_elem_ivar(c, id, &ci);
    if (iv < 0) continue;
    if (!ty_is_num_array(ci->ivar_types[iv])) continue;
    if (!(ci->ivar_nullable_int_elem[iv] & NIE_MARKED) && nullable_int_elem_expr(c, v)) { ci->ivar_nullable_int_elem[iv] |= NIE_MARKED; changed = 1; }
    if (iv_writes[q] == NK_InstanceVariableOperatorWriteNode) continue;
    /* (a marked ivar marks the array it was assigned from, as a local does) */
    if (ci->ivar_nullable_int_elem[iv] & NIE_STORED) changed |= mark_elem_slot(c, v, nie_alias_bits(ci->ivar_nullable_int_elem[iv]));
    if (!(ci->ivar_nullable_int_elem[iv] & NIE_REACH) && elem_nil_reach_expr(c, v)) { ci->ivar_nullable_int_elem[iv] |= NIE_REACH; changed = 1; }
  }
  /* A mutation that stores such a value -- or copies in an array that can
     hold one -- marks the array it mutates, whether it names a local, an
     ivar or the ivar an object call hands out (`k.arr << v`, `k.arr[i] = v`). */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int recv = nt_ref(nt, id, "receiver");
    if (recv < 0) continue;
    /* A captured writer can store nil after the Method escapes. */
    if (mutator_method_ref(c, id) && ty_is_num_array(infer_type(c, recv)))
      changed |= mark_elem_slot(c, recv, NIE_MARKED | NIE_STORED | NIE_REACH | NIE_GAP);
    else if (nullable_elem_mutation(c, id))
      changed |= mark_elem_slot(c, recv, NIE_MARKED | NIE_STORED | NIE_REACH | (nullable_elem_gap_shown(c, id) ? NIE_GAP : 0));
  }
  /* Both conditional writes can store nil. Only ||= can extend the array. */
  static const NodeKind ix_writes[] = { NK_IndexOrWriteNode, NK_IndexAndWriteNode };
  for (int q = 0; q < 2; q++)
  NT_FOREACH_KIND(nt, ix_writes[q], id) {
    int recv = nt_ref(nt, id, "receiver"), an;
    const int *av = nt_call_args(nt, id, &an);
    if (recv < 0 || an != 1 || !ty_is_num_array(infer_type(c, recv))) continue;
    int val = nt_ref(nt, id, "value");
    if ((ix_writes[q] == NK_IndexOrWriteNode && !index_write_in_range(c, id, av[0])) ||
        infer_type(c, val) == TY_POLY || nullable_int_value(c, val))
      changed |= mark_elem_slot(c, recv, NIE_MARKED | NIE_STORED | NIE_REACH | NIE_GAP);
  }
  changed |= mark_boxed_arrays(c);
  return changed;
}

static int mark_nullable_iter_and_case(Compiler *c, NnMarkSig *sig) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  /* `ks.each { |k| h[k] = ... }`: the block parameter IS the element
     (elem_block_params). A poly parameter is marked too: the typed
     emitters (map, select, reject, inject, ...) shadow it with the
     element's type, which then holds the nil. */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int blk = nt_ref(nt, id, "block"), recv = -1;
    int np = elem_block_params(c, id, &recv);
    if (!np || !nullable_int_elem_expr(c, recv)) continue;
    Scope *bsc = comp_scope_of(c, blk);
    for (int pk = 0; pk < np; pk++) {
      const char *pnm = block_param_name(c, blk, pk);
      LocalVar *plv = pnm && bsc ? scope_local(bsc, pnm) : NULL;
      if (!nn_lv_wants_mark(plv, 1)) continue;
      changed |= nn_mark_lv(c, sig, bsc, plv);
    }
  }
  changed |= mark_block_param_arrays(c);
  /* `a.zip(b) { |x, y| }`: x is an element of a, y one of b; so are a
     product's `|x, y|` (product_block_binds_elems). A zip's y is also
     nil past b's end when b is shorter than a, which no type tells. */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *znm = nt_str(nt, id, "name");
    int blk = nt_ref(nt, id, "block"), recv = nt_ref(nt, id, "receiver");
    if (!znm || blk < 0 || recv < 0) continue;
    int zip = sp_streq(znm, "zip");
    if (!zip && !(sp_streq(znm, "product") && product_block_binds_elems(c, blk))) continue;
    int zn; const int *zv = nt_call_args(nt, id, &zn);
    Scope *bsc = comp_scope_of(c, blk);
    for (int pk = 0; pk <= zn; pk++) {
      const char *pnm = block_param_name(c, blk, pk);
      LocalVar *plv = pnm && bsc ? scope_local(bsc, pnm) : NULL;
      /* (a boxed array may hold nil anywhere: its element is read with
         its nil, as a boxed key or a tap's boxed receiver is) */
      int src = pk ? zv[pk - 1] : recv;
      if (!nn_lv_wants_mark(plv, 0) ||
          (!(zip && pk) && !nullable_int_elem_expr(c, src) && infer_type(c, src) != TY_POLY)) continue;
      changed |= nn_mark_lv(c, sig, bsc, plv);
    }
  }
  /* `h.fetch(k) { |key| }`, `h.delete(k) { |key| }`: a missing key is handed to the block, so a key
     that can be nil reaches it as nil (the typed slot unwrapped it with a
     TypeError) */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *fnm = nt_str(nt, id, "name");
    int blk = nt_ref(nt, id, "block"), recv = nt_ref(nt, id, "receiver");
    if (!fnm || !(sp_streq(fnm, "fetch") || sp_streq(fnm, "delete")) || blk < 0 || recv < 0 || nt_kind(nt, blk) != NK_BlockNode ||
        !ty_is_hash(infer_type(c, recv)))
      continue;
    int fn; const int *fv = nt_call_args(nt, id, &fn);
    /* (a boxed key can hold nil too: --int-overflow=promote boxes every
       Integer local) */
    if (fn != 1 || !(nullable_int_value(c, fv[0]) || infer_type(c, fv[0]) == TY_POLY)) continue;
    Scope *bsc = comp_scope_of(c, blk);
    const char *pnm = block_param_name(c, blk, 0);
    LocalVar *plv = pnm && bsc ? scope_local(bsc, pnm) : NULL;
    if (!nn_lv_wants_mark(plv, 0)) continue;
    changed |= nn_mark_lv(c, sig, bsc, plv);
  }
  /* a nil value stored into a typed Integer-valued Hash, and the walks that
     bind it (D3b-ii) */
  if (mark_hash_nil_values(c)) changed = 1;
  /* `x.then { |y| }`, `x.tap { |y| }`: the block parameter IS the receiver,
     nil included. A boxed receiver (every Integer local under
     --int-overflow=promote) is unboxed into it with its nil kept in the
     nil flag (emit_tap_then_expr), so it can leave one there too. */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *tn = nt_str(nt, id, "name");
    int recv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block");
    if (!tn || recv < 0 || blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
    if (!is_tap_alias(tn)) continue;
    /* (a numbered parameter or `it` is the parameter too) */
    const char *pnm = block_param_name(c, blk, 0);
    Scope *bsc = pnm ? comp_scope_of(c, blk) : NULL;
    LocalVar *plv = bsc ? scope_local(bsc, pnm) : NULL;
    if (!nn_lv_wants_mark(plv, 0)) continue;
    if (nullable_int_value(c, recv) || infer_type(c, recv) == TY_POLY)
      changed |= nn_mark_lv(c, sig, bsc, plv);
  }
  /* `for x in a` takes an element as `a.each { |x| }` does: a nil one of an Integer or Float Array is x's */
  NT_FOREACH_KIND(nt, NK_ForNode, id) {
    int idx = nt_ref(nt, id, "index"), coll = nt_ref(nt, id, "collection");
    if (idx < 0 || coll < 0) continue;
    /* (the first variable of `for x, y in a` takes the element) */
    if (nt_kind(nt, idx) == NK_MultiTargetNode) {
      int ln = 0; const int *lefts = nt_arr(nt, idx, "lefts", &ln);
      if (ln < 1) continue;
      idx = lefts[0];
    }
    const char *nm = nt_str(nt, idx, "name");
    Scope *fsc = nm ? comp_scope_of(c, idx) : NULL;
    LocalVar *lv = fsc ? scope_local(fsc, nm) : NULL;
    if (!nn_lv_wants_mark(lv, 0)) continue;
    coll = nt_paren_single(c->nt, coll);
    if (ty_is_num_array(infer_type(c, coll)) && nullable_int_elem_expr(c, coll))
      changed |= nn_mark_lv(c, sig, fsc, lv);
  }
  /* `case v when obj`: obj's === takes the subject, nil included, as a call's parameter takes its argument */
  NT_FOREACH_KIND(nt, NK_CaseNode, id) {
    int pred = nt_ref(nt, id, "predicate");
    if (pred < 0 || !nullable_int_value(c, pred)) continue;
    int nw = 0; const int *whens = nt_arr(nt, id, "conditions", &nw);
    for (int k = 0; k < nw; k++) {
      int wc = 0; const int *wconds = nt_arr(nt, whens[k], "conditions", &wc);
      for (int j = 0; j < wc; j++) {
        LocalVar *plv = when_eqq_param(c, whens[k], wconds[j]);
        if (!plv || plv->rbs_seeded || !nn_lv_wants_mark(plv, 0)) continue;
        changed |= nn_mark_lv(c, sig, NULL, plv);
      }
    }
  }
  /* `a.each_slice(n) { |w, x| }` and `a.each_cons(n) { |w, x| }` bind a
     row's elements: a parameter past a short last row or past n is nil,
     and so is any parameter when an element can be nil or the row is
     boxed (every element of a poly array can be). Only a literal n over a
     literal array it divides, with no parameter past n, has no nil. */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *rn2 = nt_str(nt, id, "name");
    int recv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block"), win = id;
    if (!rn2 || recv < 0 || blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
    /* ... and so does an iteration over the rows it hands on
       (`a.each_cons(2).map { |w, x| }`, `a.each_cons(2).with_index(1).map { |(w, x), i| }`) */
    int via_wi = 0;
    if (strbuf_elem_first_iterator(rn2) && !sp_streq(rn2, "each_with_index") &&
        !sp_streq(rn2, "each_with_object") && nt_kind(nt, recv) == NK_CallNode &&
        nt_ref(nt, recv, "block") < 0 && nt_str(nt, recv, "name")) {
      win = recv;
      rn2 = nt_str(nt, win, "name");
      recv = nt_ref(nt, win, "receiver");
      if (recv < 0) continue;
      if (sp_streq(rn2, "with_index") && nt_kind(nt, recv) == NK_CallNode &&
          nt_ref(nt, recv, "block") < 0 && nt_str(nt, recv, "name")) {
        via_wi = 1;
        win = recv;
        rn2 = nt_str(nt, win, "name");
        recv = nt_ref(nt, win, "receiver");
        if (recv < 0) continue;
      }
    }
    int cons = sp_streq(rn2, "each_cons");
    if (!cons && !sp_streq(rn2, "each_slice")) continue;
    int ca = nt_ref(nt, win, "arguments");
    int an = 0; const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
    if (an != 1) continue;
    int multi = block_param_is_multi(c, blk, 0);
    if (via_wi && !multi) continue;
    int pn = multi ? block_param_multi_count(c, blk, 0) : 0;
    if (!multi) while (block_param_name(c, blk, pn)) pn++;
    if (pn < 2 && !multi) continue;
    long long n = nt_kind(nt, av[0]) == NK_IntegerNode ? nt_int(nt, av[0], "value", 0) : 0;
    int en = -1;
    if (nt_kind(nt, recv) == NK_ArrayNode) {
      const int *els = nt_arr(nt, recv, "elements", &en);
      for (int e = 0; els && e < en; e++) if (nt_kind(nt, els[e]) == NK_SplatNode) en = -1;
    }
    int any_nil = nullable_int_elem_expr(c, recv) || infer_type(c, recv) == TY_POLY_ARRAY;
    int full_rows = n > 0 && (cons || (en >= 0 && en % n == 0));
    Scope *bsc = comp_scope_of(c, blk);
    for (int pk = 0; pk < pn; pk++) {
      const char *pnm = multi ? block_param_multi_leaf(c, blk, 0, pk) : block_param_name(c, blk, pk);
      LocalVar *plv = pnm && bsc ? scope_local(bsc, pnm) : NULL;
      if (!nn_lv_wants_mark(plv, 0)) continue;
      int past_n = n > 0 ? pk >= n : pk > 0;   /* a size not written out may be 1 */
      if (any_nil || past_n || (pk > 0 && !full_rows))
        changed |= nn_mark_lv(c, sig, bsc, plv);
    }
  }
  changed |= nullable_table_row_params(c);
  return changed;
}

static int mark_nullable_cvars(Compiler *c) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  /* ... and through a class variable */
  NT_FOREACH_KIND(nt, NK_ClassVariableWriteNode, id) {
    int v = nt_ref(nt, id, "value");
    ClassInfo *ci = NULL;
    int cv = v >= 0 ? cvar_slot(c, id, &ci) : -1;
    if (cv >= 0 && ty_is_num_array(ci->cvar_types[cv])) {
      unsigned char *bits = &ci->cvar_nullable_int_elem[cv];
      if (*bits & NIE_STORED) changed |= mark_elem_slot(c, v, nie_alias_bits(*bits));
      if (!(*bits & NIE_REACH) && elem_nil_reach_expr(c, v)) { *bits |= NIE_REACH; changed = 1; }
      if (!(*bits & NIE_MARKED) && nullable_int_elem_expr(c, v)) { *bits |= NIE_MARKED; changed = 1; }
      continue;
    }
    if (cv < 0 || ci->cvar_nullable_int[cv]) continue;
    if (!ty_is_int_or_float(ci->cvar_types[cv])) continue;
    if (nullable_int_value(c, v)) { ci->cvar_nullable_int[cv] = 1; changed = 1; }
  }
  /* ... and `K.class_variable_set(:@@x, v)` with the name written out
     (the slot infer_cvar_types declares for it) */
  for (int id = an_calls_named_first(c, "class_variable_set"); id >= 0; id = an_calls_named_next(id)) {
    int recv = nt_kind(nt, id) == NK_CallNode ? nt_ref(nt, id, "receiver") : -1;
    int cci = recv >= 0 && nt_kind(nt, recv) == NK_ConstantReadNode ? const_node_class_index(c, recv) : -1;
    int an; const int *av = nt_call_args(nt, id, &an);
    NodeKind ak = cci >= 0 && an == 2 && av ? nt_kind(nt, av[0]) : NK_NilNode;
    const char *cvn = ak == NK_SymbolNode ? nt_str(nt, av[0], "value")
                    : ak == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
    if (!cvn || !cvar_name_ok(cvn)) continue;
    ClassInfo *ci = &c->classes[comp_cvar_owner(c, cci, cvn)];
    int cv = comp_cvar_index(ci, cvn);
    if (cv < 0 || ci->cvar_nullable_int[cv] || !ty_is_int_or_float(ci->cvar_types[cv])) continue;
    if (nullable_int_value(c, av[1])) { ci->cvar_nullable_int[cv] = 1; changed = 1; }
  }
  /* `@@x ||= v` reads the slot before any write set it: that read is nil,
     so the slot holds a nil (the `||=` / `&&=` test is on it) */
  static const NodeKind cvar_op_writes[] = { NK_ClassVariableOrWriteNode, NK_ClassVariableAndWriteNode };
  for (int q = 0; q < 2; q++)
  NT_FOREACH_KIND(nt, cvar_op_writes[q], id) {
    ClassInfo *ci = NULL;
    int cv = cvar_slot(c, id, &ci);
    if (cv < 0 || ci->cvar_nullable_int[cv]) continue;
    if (!ty_is_int_or_float(ci->cvar_types[cv])) continue;
    ci->cvar_nullable_int[cv] = 1; changed = 1;
  }
  return changed;
}

void mark_nullable_int_locals(Compiler *c) {
  int *cm_cls = NULL, cm_cap = 0;
  NnMarkSig nn_sig = { 0 };
  nn_marks_take(c, &nn_sig);
  mark_nullable_seeds(c);
  /* Method returns propagate through this fixpoint too (a pass-through method
     is nilable because its callee is), so the cap has to clear a chain of
     them rather than the single hop the local marking used to need. Every
     sub-pass below skips what is already marked and only ever sets a flag, so
     `changed` is the real exit and the cap is a runaway backstop: measured over
     the 2636 test + benchmark programs, 2563 settle in one round, 72 in two and
     one in three. A chain deeper than the cap would stop early and silently
     under-mark -- the unsafe direction -- hence the did-not-converge check
     after the loop rather than a silent stop.

     Which is why the cap is derived from the program rather than fixed. A
     round that changes anything sets at least one of these flags and never
     clears one, so the rounds cannot outnumber the flags: methods propagate in
     definition order, so a chain of pass-through methods written in reverse
     advances one link per round, and a fixed cap of 32 refused to compile a
     legal 40-deep one. Past this bound the pass is not monotone, which is the
     only thing the check is here to catch. */
  long rounds_max = c->nscopes + 2 + c->ngvars;
  for (int s = 0; s < c->nscopes; s++) rounds_max += c->scopes[s].nlocals;
  /* a class variable's slot and an ivar's flip too: `@@a = @@b`, `@a = @b`
     and `class_variable_set` chains written in reverse order advance one slot
     per round */
  for (int k = 0; k < c->nclasses; k++)
    rounds_max += c->classes[k].ncvars + c->classes[k].nivars;
  int converged = 0;
  block_sites_index(c);   /* the block arm reads each method's yields */
  int nimeth = 0;
  NamedMethod *imeth = instance_methods_by_name(c, &nimeth);
  nn_marks_moved(c, &nn_sig);   /* (the seeds above) */
  for (long round = 0; round < rounds_max; round++) {
    int changed = 0;
    em_reset();   /* the marking walks' memo lasts a round */
    ivsw_reset();
    nn_compute(c, (int)round);
    nie_boxed_store = boxed_nil_store(c);
    changed |= mark_nullable_returns_and_writes(c, &nn_sig);
    changed |= mark_nullable_array_elems(c);
    changed |= mark_nullable_iter_and_case(c, &nn_sig);
    changed |= mark_nullable_ivar_struct_round(c);
    changed |= mark_nullable_cvars(c);
    changed |= mark_nullable_param_block_round(c, imeth, nimeth, &cm_cls, &cm_cap);
    nn_marks_moved(c, &nn_sig);
    if (!changed) { converged = 1; break; }
  }
  /* Running out of rounds means some slot that CAN hold nil is still
     unmarked, and codegen would box it as an ordinary number -- a Hash key no
     literal nil matches, with no error at compile or run time (#3505). That is
     the exact silent-wrong-output this pass exists to prevent, so refuse to
     emit rather than emit something quietly wrong. Unreachable for a monotone
     predicate whatever the program (the bound counts the flags themselves), so
     this firing means a marking arm that is not monotone -- worth a bug
     report. */
  free(nn_sig.scope); free(nn_sig.cls);
  free(imeth); free(cm_cls);
  if (!converged) {
    fprintf(stderr, "spinel: internal: nilable-scalar marking did not converge in "
                    "%ld rounds; refusing to emit (a slot that can hold nil would be "
                    "read as a plain number). Please report this with the source.\n",
            rounds_max);
    exit(1);
  }
}

void analyze_nullable_caches_free(void) {
  pdn_reset(); pdn_nscopes = pdn_nclasses = -1; pdn_owner = NULL;
  nie_gave_up = 0; nie_boxed_store = 0;
  ivsw_reset();
  dret_free();
  free(es_seen); es_seen = NULL; es_seen_cap = es_seen_n = 0; es_gen = 1;
  free(em_seen); em_seen = NULL; em_seen_cap = em_seen_n = 0; em_gen = 1; em_nt = NULL;
  free(carr_ht); carr_ht = NULL; carr_cap = carr_used = 0; carr_count = -1; carr_nt = NULL;
  alloc_sites_reset();
  g_alloc_stamp.owner = NULL; g_alloc_stamp.nt = NULL; g_alloc_stamp.fact = NULL;
  g_alloc_stamp.ncls = g_alloc_stamp.count = g_alloc_stamp.factn = -1;
  nn_reset();
  free(nn_vars); free(nn_vhash); nn_vars = NULL; nn_vhash = NULL; nn_cvars = nn_vhcap = 0;
  free(nn_ivars); free(nn_ihash); nn_ivars = NULL; nn_ihash = NULL; nn_civars = nn_ihcap = 0;
  free(nn_flags); free(nn_cand); free(nn_frame_gen); free(nn_fcand); free(nn_par); free(nn_ctx);
  free(nn_seq); free(nn_send); free(nn_ctxpar); free(nn_ctxdep);
  free(nn_stlist); free(nn_stidx); free(nn_loopout);
  free(nn_retry); free(nn_jump); free(nn_defbody); free(nn_frame);
  nn_flags = nn_retry = nn_jump = nn_defbody = NULL;
  nn_cand = nn_fcand = nn_par = nn_ctx = nn_seq = nn_send = nn_ctxpar = nn_ctxdep = NULL;
  nn_frame_gen = NULL; nn_nfcand = nn_cfcand = 0;
  nn_stlist = nn_stidx = nn_loopout = nn_frame = NULL;
  nn_cap = nn_alloc_cap = nn_ready = nn_inferring = 0; nn_c = NULL;
  nn_done_epoch = nn_part_epoch = 0; nn_part_gen = 1;
  nn_part_c = NULL; nn_part_nt = NULL; nn_part_count = -1;
  nn_gflag_c = NULL; nn_gflag_nt = NULL;
  nn_gflag_count = nn_gflag_nclasses = nn_gflag_nscopes = -1;
  nn_struct_full = 0;
  free(nn_attrs); nn_attrs = NULL; nn_nattrs = nn_cattrs = 0;
  free(nn_zs); nn_zs = NULL; nn_nzs = nn_czs = 0;
  memset(nn_plain_ans, 0, sizeof nn_plain_ans);
  free(nn_log); nn_log = NULL; nn_nlog = nn_clog = 0;
  free(nn_roots); nn_roots = NULL; nn_nroots = nn_croots = 0;
  nn_struct_c = NULL; nn_struct_nt = NULL;
  nn_struct_count = nn_struct_nclasses = nn_struct_nscopes = -1;
  free(wnh_bodies); wnh_bodies = NULL; wnh_n = wnh_cap = 0;
}
