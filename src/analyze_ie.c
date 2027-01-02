/* analyze_ie.c -- the instance_eval / instance_exec self map (c->ie_map):
   which class a block's body runs on, the forwards and stored blocks traced
   to find it, the literals a body rebinds, and build_ie_map with the
   readers of the map (ie_class_of, ie_poly_classes_at, self_is_main).
   Moved from analyze.c unchanged. */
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

/* Per-Compiler caches owned by analyze_ie.c (c->an_ie); allocated lazily on
   first use and released by analyze_ie_caches_free(c). */
typedef struct { int mi, key, val; } IeFwdMemoEntry;

typedef struct AnIeCaches {
  IeFwdMemoEntry *fwd_memo;
  int fwd_memo_cap, fwd_memo_n;
  struct {
    ANameHash yes, no;
    unsigned tgen, sgen, shape;
    int ncls, nscp;
    unsigned char init;
  } ab;
  ANameHash ief_names;
  int ief_ready;
} AnIeCaches;

static AnIeCaches *an_ie_get(Compiler *c) {
  if (!c->an_ie) c->an_ie = sp_xcalloc(1, sizeof *c->an_ie);
  return c->an_ie;
}

void analyze_ie_caches_free(Compiler *c) {
  AnIeCaches *ic = c->an_ie;
  if (!ic) return;
  free(ic->fwd_memo);
  anh_free_owned(&ic->ab.yes);
  anh_free_owned(&ic->ab.no);
  anh_free(&ic->ief_names);
  free(ic);
  c->an_ie = NULL;
}

/* The instance_eval/exec self map is c->ie_map (compiler.h): for nodes inside
   an instance_eval/exec block, the receiver's class id; -1 elsewhere. Lets
   bare calls/ivar refs in the block resolve against the receiver's class
   during inference (codegen mirrors this via an_ie_class_id). */
/* The parameters of the block whose body is `body`, whose defaults run on
   the receiver too: no outer walk reaches them once it stops at the block, so
   every mark of a body (mark_ie_own, the arm's retype) is theirs as well. */
static int ie_body_params(Compiler *c, int body) {
  return c->ie_map.prm && body >= 0 && body < c->ie_map.cap ? c->ie_map.prm[body] : -1;
}
static void mark_ie_own(Compiler *c, int body, int cls) {
  if (body >= 0 && body < c->ie_map.cap) c->ie_map.own[body] = cls;
  mark_ie_subtree(c, body, cls);
  mark_ie_subtree(c, ie_body_params(c, body), cls);
}
/* Is a child node the block a nested instance_eval/exec runs on a receiver
   of its own (ie_own_recv_block)? The markers below leave it to that call. */
static int ie_nested_own_block(Compiler *c, int node) {
  /* (a literal a call hands on to another receiver too: a typed arm's retype of
     the block it sits in would mark it, and its parameters, with that arm's self) */
  return node >= 0 && node < c->ie_map.cap && (c->ie_map.rb[node] & (IE_RB_ROOT | IE_RB_FWD));
}
/* Set a per-node ie_map flag (nonobj, pending) over a block's subtree, short
   of the defs, classes and modules in it, whose self is their own. */
static void mark_ie_flag(Compiler *c, unsigned char *flag, int node) {
  if (node < 0 || node >= c->ie_map.cap) return;
  NodeKind k = nt_kind(c->nt, node);
  if (nt_is_class_mod_def_kind(k)) return;
  if (!flag[node]) { flag[node] = 1; comp_touch_node(c, node); }
  int nr = nt_num_refs(c->nt, node);
  for (int i = 0; i < nr; i++)
    if (!ie_nested_own_block(c, nt_ref_at(c->nt, node, i))) mark_ie_flag(c, flag, nt_ref_at(c->nt, node, i));
  int na = nt_num_arrs(c->nt, node);
  for (int i = 0; i < na; i++) {
    int n = 0; const int *ids = nt_arr_at(c->nt, node, i, &n);
    for (int j = 0; j < n; j++) if (!ie_nested_own_block(c, ids[j])) mark_ie_flag(c, flag, ids[j]);
  }
}
int ie_nonobj_node(Compiler *c, int node) {
  return c->ie_map.nonobj && node >= 0 && node < c->ie_map.cap && c->ie_map.nonobj[node];
}
/* Does a node run on a self other than its scope's (IE_RB_IN of
   ie_rebound_marks)? */
int ie_rebound_node(Compiler *c, int node) {
  return node >= 0 && node < c->ie_map.cap && (c->ie_map.rb[node] & IE_RB_IN);
}
int ie_pending_node(Compiler *c, int node) {
  return c->ie_map.pending && node >= 0 && node < c->ie_map.cap && c->ie_map.pending[node];
}

void mark_ie_subtree(Compiler *c, int node, int cls) {
  if (node < 0) return;
  NodeKind ty_k = nt_kind(c->nt, node);
  if (ty_k == NK_NONE) return;
  /* a nested def/class starts a fresh self; don't bleed the rebind into it */
  if (nt_is_class_mod_def_kind(ty_k)) return;
  if (c->ie_map.cls[node] != cls) { c->ie_map.cls[node] = cls; c->ie_map.cls_ver++; comp_touch_node(c, node); }
  /* ... nor into the block a nested instance_eval/exec runs on a receiver
     of its own, a `&` proc's too: that call marks it (build_ie_map) */
  int nr = nt_num_refs(c->nt, node);
  for (int i = 0; i < nr; i++)
    if (!ie_nested_own_block(c, nt_ref_at(c->nt, node, i))) mark_ie_subtree(c, nt_ref_at(c->nt, node, i), cls);
  int na = nt_num_arrs(c->nt, node);
  for (int i = 0; i < na; i++) {
    int n = 0; const int *ids = nt_arr_at(c->nt, node, i, &n);
    for (int k = 0; k < n; k++) if (!ie_nested_own_block(c, ids[k])) mark_ie_subtree(c, ids[k], cls);
  }
}

/* For a receiverless instance_eval/exec CallNode with a literal block inside
   an instance method, the receiver is self (CRuby resolves it to
   self.instance_exec). Return that class index, else -1. The literal-block
   requirement (a BlockNode, not a `&b` BlockArgumentNode) keeps this distinct
   from a trampoline body's `instance_exec(args, &b)`, which codegen lowers via
   its own trampoline detector. */
int ie_implicit_self_class(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (nt_ref(nt, id, "receiver") >= 0) return -1;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || (!sp_streq(nm, "instance_eval") && !sp_streq(nm, "instance_exec"))) return -1;
  int blk = nt_ref(nt, id, "block");
  if (blk < 0) return -1;
  NodeKind bk = nt_kind(nt, blk);
  /* A literal block, or a `&b` forward of the enclosing method's block (which
     resolves to the literal active where the method inlines). */
  if (bk != NK_BlockNode && bk != NK_BlockArgumentNode) return -1;
  Scope *s = comp_scope_of(c, id);
  if (!s || s->class_id < 0 || s->is_cmethod) return -1;
  /* (one that a remove_method, an undef or a later def changes for the class's instances is not known to run) */
  if (!cplan_ie_plain(c, id) && cplan_ie_own_class(c, id, s->class_id) && elab_instance_settled(c, s->class_id, nm, 1)) return -1;
  return s->class_id;
}

/* The names an instance_eval/exec body calls on its self, each once, into names[n..max); the first call node of each
   into nodes (when given), the node a question of the name is asked at. */
static int ie_self_call_names(Compiler *c, int node, const char **names, int *nodes, int n, int max) {
  const NodeTable *nt = c->nt;
  if (node < 0) return n;
  NodeKind k = nt_kind(nt, node);
  if (nt_is_scope_owner_kind(k)) return n;
  int skip = -1;
  if (k == NK_CallNode) {
    int r = nt_ref(nt, node, "receiver");
    const char *nm = nt_str(nt, node, "name");
    int self_call = r < 0 || nt_kind(nt, r) == NK_SelfNode;
    if (nm && self_call) {
      int seen = 0;
      for (int i = 0; i < n; i++) if (sp_streq(names[i], nm)) seen = 1;
      if (!seen && n < max) { if (nodes) nodes[n] = node; names[n++] = nm; }
    }
    if (self_call || (nm && (is_instance_eval_family(nm))))
      skip = nt_ref(nt, node, "block");
  }
  int nr = nt_num_refs(nt, node);
  for (int i = 0; i < nr; i++) {
    int ch = nt_ref_at(nt, node, i);
    if (ch != skip) n = ie_self_call_names(c, ch, names, nodes, n, max);
  }
  int na = nt_num_arrs(nt, node);
  for (int i = 0; i < na; i++) {
    int m = 0; const int *ids = nt_arr_at(nt, node, i, &m);
    for (int j = 0; j < m; j++) n = ie_self_call_names(c, ids[j], names, nodes, n, max);
  }
  return n;
}

/* The ivars an instance_eval/exec body reads or writes on its self, outside
   nested defs and nested self-rebinding blocks. */
static int ie_ivar_names(Compiler *c, int node, const char **names, int n, int max) {
  const NodeTable *nt = c->nt;
  if (node < 0) return n;
  NodeKind k = nt_kind(nt, node);
  if (nt_is_scope_owner_kind(k)) return n;
  if (nt_is_ivar_kind(k)) {
    const char *nm = nt_str(nt, node, "name");
    int seen = 0;
    for (int i = 0; nm && i < n; i++) if (sp_streq(names[i], nm)) seen = 1;
    if (nm && !seen && n < max) names[n++] = nm;
  }
  int skip = -1;
  if (k == NK_CallNode) {
    const char *cn = nt_str(nt, node, "name");
    if (cn && (is_instance_eval_family(cn))) skip = nt_ref(nt, node, "block");
  }
  int nr = nt_num_refs(nt, node);
  for (int i = 0; i < nr; i++) {
    int ch = nt_ref_at(nt, node, i);
    if (ch != skip) n = ie_ivar_names(c, ch, names, n, max);
  }
  int na = nt_num_arrs(nt, node);
  for (int i = 0; i < na; i++) {
    int m = 0; const int *ids = nt_arr_at(nt, node, i, &m);
    for (int j = 0; j < m; j++) n = ie_ivar_names(c, ids[j], names, n, max);
  }
  return n;
}

static int ie_poly_class_ok(Compiler *c, int k) {
  return !c->classes[k].is_native_class && c->classes[k].ctor_reachable &&
         (c->classes[k].core_slot < 0 || builtin_class_id(c->classes[k].name) == 0);
}

/* Does an instance_exec or instance_eval call run its block on main, written at main? The block's self is then the one it
   is written in, its ivars are main's, and no class of the program's is a candidate for it. A call inside the block of
   another on a receiver of its own runs on that one: the nesting says so in every round, before the marks do. */
int ie_on_main(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, call, "receiver"), n;
  if (recv < 0 || nt_kind(nt, recv) != NK_SelfNode || !self_is_main(c, recv) || ie_rebound_node(c, call)) return 0;
  const int *par = elab_node_parents(c, &n);
  for (int at = call; at >= 0 && at < n && !nt_is_class_mod_def_kind(nt_kind(nt, at)); at = par[at]) {
    /* (one on a class, spliced where its call was) */
    if (nt_kind(nt, at) == NK_ParenthesesNode && nt_pass_flag(nt, at, NT_PF_SELF_REBOUND)) return 0;
    if (at == call || nt_kind(nt, at) != NK_CallNode || !is_instance_eval_family(nt_str(nt, at, "name"))) continue;
    int r = nt_ref(nt, at, "receiver");
    if (r >= 0 && nt_kind(nt, r) != NK_SelfNode) return 0;
  }
  return 1;
}
/* The classes the poly receiver of call (an instance_eval/exec, or a
   method that runs body as one) can run body as: those
   answering every self call that some class, and no top-level def, answers
   (*need: the first). 0 when the body makes no such call. */
int ie_poly_self_classes(Compiler *c, int call, const char *name, int body, int *out, int max,
                         const char **need) {
  if (ie_on_main(c, call)) return 0;
  const char *names[64];
  int nodes[64];
  int nn = ie_self_call_names(c, body, names, nodes, 0, 64);
  nn = ie_self_call_names(c, ie_body_params(c, body), names, nodes, nn, 64);
  if (nn == 64) return 0;
  int ask[64], nask = 0;
  int kask[64], nkask = 0;
  for (int i = 0; i < nn; i++) {
    /* (a top-level def or a module the top level includes answers the call, or main's own method does where the call
       runs on main: either way the name tells nothing of the receiver's class) */
    MethodLookup tl = { .def_class = -1 };
    if (call_target(c, nodes[i], -1, names[i], CT_TOP, &tl) >= 0 || tl.kind == ML_SINGLETON || tl.kind == ML_OBJECT ||
        cplan_object_include_method(c, names[i]) >= 0)
      continue;
    int kg = ie_kernel_global(names[i]);
    for (int k = 0; k < c->nclasses; k++) {
      if (ie_poly_class_ok(c, k) && call_answers(c, nodes[i], k, names[i], 0, NULL)) {
        if (kg) kask[nkask++] = i; else ask[nask++] = i;
        break;
      }
    }
  }
  /* A body that makes no non-Kernel self call may still call a Kernel method
     overridden by a reachable class (nkask > 0), or read/write ivars on its
     self (`object.instance_exec { @content = block }`). In either case set
     *need = name so emit_ie_poly retains the non-object / Kernel fallback arm
     for receivers whose class does not override the Kernel method. */
  const char *ivs[64]; int niv = 0;
  if (nask == 0) {
    niv = ie_ivar_names(c, body, ivs, 0, 64);
    niv = ie_ivar_names(c, ie_body_params(c, body), ivs, niv, 64);
    if (niv == 64) return 0;
    if (nkask == 0 && niv == 0) return 0;
    if (need) *need = name;
  }
  else if (need) *need = names[ask[0]];
  int n = 0, nrc = 0;
  const int *rc = nask == 0 ? poly_recv_classes(c, call, &nrc) : NULL;
  /* (where the receiver's origins are not followed, `emi_id(st).instance_eval { @w = 1 }` through a method returning its
     argument, the classes its class facts bound it to: the ivars the block names are theirs, which no class may own
     yet) */
  int fk[64];
  if (nask == 0 && !rc && niv > 0) {
    int r = nt_ref(c->nt, call, "receiver");
    const ClsSet *cs = r >= 0 ? cls_fact_node(c, r) : NULL;
    if (cs && !cs->all && cs->n > 0) {
      int nf = 0, ok = 1;
      for (int m = cls_set_next(cs, -1); m >= 0 && ok; m = cls_set_next(cs, m)) {
        if (m >= c->cls_fact_ncls || nf == 64) ok = 0;
        else fk[nf++] = m;
      }
      if (ok) { rc = fk; nrc = nf; }
    }
  }
  if (rc) {
    for (int i = 0; i < nrc && n < max; i++) {
      if (!ie_poly_class_ok(c, rc[i]) || call_target(c, call, rc[i], name, CT_METHODS, NULL) >= 0) continue;
      if (niv > 0) { out[n++] = rc[i]; continue; }
      for (int j = 0; j < nkask; j++)
        if (call_answers(c, nodes[kask[j]], rc[i], names[kask[j]], 0, NULL)) { out[n++] = rc[i]; break; }
    }
    return n;
  }
  for (int k = 0; k < c->nclasses && n < max; k++) {
    if (!ie_poly_class_ok(c, k) || call_target(c, call, k, name, CT_METHODS, NULL) >= 0) continue;
    int ok = 1;
    if (nask > 0) {
      for (int i = 0; i < nask && ok; i++) ok = call_answers(c, nodes[ask[i]], k, names[ask[i]], 0, NULL);
    } else {
      int kmatch = 0;
      for (int i = 0; i < nkask && !kmatch; i++) kmatch = call_answers(c, nodes[kask[i]], k, names[kask[i]], 0, NULL);
      int imatch = niv > 0;
      for (int i = 0; i < niv && imatch; i++) imatch = comp_ivar_index(&c->classes[k], ivs[i]) >= 0;
      ok = kmatch || imatch;
    }
    if (ok) out[n++] = k;
  }
  return n;
}

static int ie_poly_mark(Compiler *c, int id, TyKind rt) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  int blk = nt_ref(nt, id, "block");
  if (rt != TY_POLY || !nm || blk < 0 || nt_kind(nt, blk) != NK_BlockNode || !is_instance_eval_family(nm)) return -1;
  /* (a split call's block is a Proc of the class's own method too, whose
     self no one class is: ie_own_split_blocks) */
  if (nt_int(nt, id, "ie_own_split", 0) == 1) return -2 - id;
  int k[2];
  const char *need = NULL;
  int n = ie_poly_self_classes(c, id, nm, nt_ref(nt, blk, "body"), k, 2, &need);
  /* One class only when the receiver can be nothing else: a builtin value,
     any value where the analysis does not bound it (poly_recv_builtin), or a
     body with only Kernel/ivar triggers (need == nm, where other classes run
     the fallback arm) keeps self rebound to the boxed receiver. */
  return n == 1 && need != nm && !poly_recv_builtin(c, id) ? k[0] : -2 - id;
}
/* The class an instance_eval/exec call's block runs on, for a receiver typed rt: its object's class, else the poly
   receiver's (ie_poly_mark). A module's object names none: no value is an instance of a module, and the self of a
   module's own method (a top-level include's, which main calls) is main or the caller's */
int ie_recv_mark(Compiler *c, int id, TyKind rt) {
  if (!ty_is_object(rt)) return ie_poly_mark(c, id, rt);
  int k = ty_object_class(rt);
  return k >= 0 && k < c->nclasses && comp_class_is_module(c, &c->classes[k]) ? -1 : k;
}

/* In a call-site KeywordHashNode (`k: 9, j: 2`), the value node bound to the
   keyword `name`, as the program wrote it -- the last when the key is written
   twice, as CRuby binds it -- or -1. Used to match keyword block params. */
int ie_kwhash_value(Compiler *c, int kwhash, const char *name) {
  const NodeTable *nt = c->nt;
  if (kwhash < 0 || !name) return -1;
  int en = 0, v = -1; const int *els = nt_arr(nt, kwhash, "elements", &en);
  for (int i = 0; i < en; i++) {
    NodeKind ek = nt_kind(nt, els[i]);
    if (ek != NK_AssocNode) continue;
    int key = nt_ref(nt, els[i], "key");
    NodeKind kk = nt_kind(nt, key);
    if (kk != NK_SymbolNode) continue;
    const char *kn = nt_str(nt, key, "value");
    if (kn && sp_streq(kn, name)) v = nt_ref(nt, els[i], "value");
  }
  return v;
}

/* The value of keyword hash element el when its key is an expression
   (`k(1) => v`), which may name any keyword, or -1. */
int ie_kwhash_computed_value(const NodeTable *nt, int el) {
  if (nt_kind(nt, el) != NK_AssocNode) return -1;
  int key = nt_ref(nt, el, "key");
  if (key < 0 || nt_kind(nt, key) == NK_SymbolNode || nt_kind(nt, key) == NK_StringNode) return -1;
  return nt_ref(nt, el, "value");
}

/* The type the values of `kwhash` whose key is an expression carry
   (ie_kwhash_computed_value): such a key may name any keyword, so each
   keyword parameter takes it too. TY_UNKNOWN when every key is a literal. */
TyKind ie_kwhash_computed_type(Compiler *c, int kwhash) {
  const NodeTable *nt = c->nt;
  TyKind t = TY_UNKNOWN;
  int en = 0; const int *els = kwhash >= 0 ? nt_arr(nt, kwhash, "elements", &en) : NULL;
  for (int i = 0; i < en; i++) {
    int v = ie_kwhash_computed_value(nt, els[i]);
    if (v < 0) continue;
    TyKind vt = infer_type(c, v);
    if (vt == TY_UNKNOWN || vt == TY_NIL) vt = TY_POLY; /* see bind_call_params */
    t = t == TY_UNKNOWN ? vt : ty_unify(t, vt);
  }
  return t;
}

/* The trailing KeywordHashNode of a call's arguments (`k: 1`), or -1. */
int ie_call_kwhash(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int ac; const int *av = nt_call_args(nt, id, &ac);
  return nt_argv_kwh(nt, av, ac);
}

/* For a call `recv.m(cargs) { ... }` to an instance_exec trampoline
   `def m(p..., &b); instance_exec(tbody..., &b); end`, the node to bind/emit
   for the block's p-th parameter: the p-th trampoline-body arg, with a read of
   one of the trampoline's own positional params rewritten to the matching
   caller argument, or to its default where the caller passed none. Returns -1 when
   out of range, when not such a trampoline, or
   when tbody uses a splat (the existing 1:1 forwarding path handles that).
   ie_tramp_effective_argc returns the tbody arg count (or -1 to bail). */
static int ie_tramp_body_args(Compiler *c, int caller_id, const int **tav_out, Scope **ms_out) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, caller_id, "receiver");
  if (recv < 0) return -1;
  TyKind rt = infer_type(c, recv);
  if (!ty_is_object(rt)) return -1;
  const char *nm = nt_str(nt, caller_id, "name");
  int mi = nm ? call_target(c, caller_id, ty_object_class(rt), nm, 0, NULL) : -1;
  if (mi < 0) return -1;
  Scope *ms = &c->scopes[mi];
  if (ms->body < 0) return -1;
  int bn = 0; const int *bb = nt_arr(nt, ms->body, "body", &bn);
  if (bn != 1 || !bb) return -1;
  int tac; const int *tav = nt_call_args(nt, bb[0], &tac);
  if (nt_argv_has_splat(nt, tav, tac)) return -1;  /* forwarding path handles splat */
  if (tav_out) *tav_out = tav;
  if (ms_out) *ms_out = ms;
  return tac;
}

int ie_tramp_effective_argc(Compiler *c, int caller_id) {
  return ie_tramp_body_args(c, caller_id, NULL, NULL);
}

int ie_tramp_effective_arg(Compiler *c, int caller_id, int p) {
  const NodeTable *nt = c->nt;
  const int *tav = NULL; Scope *ms = NULL;
  int tac = ie_tramp_body_args(c, caller_id, &tav, &ms);
  if (tac < 0 || p < 0 || p >= tac) return -1;
  int arg = tav[p];
  NodeKind ak = nt_kind(nt, arg);
  if (ak == NK_LocalVariableReadNode) {
    const char *an = nt_str(nt, arg, "name");
    for (int j = 0; j < ms->nparams; j++) {
      if (ms->pnames[j] && an && sp_streq(ms->pnames[j], an)) {
        int cac; const int *cav = nt_call_args(nt, caller_id, &cac);
        if (j < cac) return cav[j];
        return ms->pdefault ? ms->pdefault[j] : -1;
      }
    }
  }
  return arg;  /* ivar / literal / other: evaluated in the rebound-self context */
}

static int ie_forward_target(Compiler *c, int call, int cls, int cm, const char *name, int receiverless, int *rb);
/* ie_forward_target's answer for a forward to `X.instance_eval/exec(&blk)` on a boxed X at site: IE_FWD_POLY - 2 * site - rebound */
#define IE_FWD_POLY  (-(1 << 29))
#define IE_FWD_CLASS (-(1 << 28))
#define IE_FWD_AMBIG (-2)
static int ie_fwd_mark(int t, int rb) { int v = IE_FWD_POLY - t; return IE_FWD_POLY - (v | (rb ? 1 : 0)); }
static int ie_fwd_resolve(Compiler *c, int call_id, int t, int blk, int *rb, int *cls_ie_out);
/* A method supplied by the program can yield without rebinding self.
   Its body, not the spelling of the call, determines the target. */
static int ie_class_runner_target(Compiler *c, int id, int sci, MethodLookup *ml) {
  return sci < 0 ? -1 : call_target(c, id, sci, nt_str(c->nt, id, "name"), CT_CMETHOD, ml);
}
static int ie_class_value_target(Compiler *c, int id, int recv, TyKind rt, int blk, int *rb, int *cls_ie_out);
static int ie_forward_hops;
static int ie_forward_split;    /* the forward depends on block.arity <= 0 */
static int ie_forward_object;   /* the trace went through a method of Object's */

/* Not re-walked per call: a poly receiver re-walks every class's method at every hop, exponential in the hop depth. */
static void ie_forward_memo_reset(Compiler *c) {
  AnIeCaches *ic = c->an_ie;
  if (!ic) return;
  free(ic->fwd_memo);
  ic->fwd_memo = NULL;
  ic->fwd_memo_cap = ic->fwd_memo_n = 0;
}

static unsigned ie_forward_memo_hash(int mi, int key, int cap) {
  return ((unsigned)mi * 2654435761u ^ (unsigned)key * 40503u) & (unsigned)(cap - 1);
}

static int *ie_forward_memo_slot(Compiler *c, int mi, int key) {
  AnIeCaches *ic = an_ie_get(c);
  if (ic->fwd_memo_n * 2 >= ic->fwd_memo_cap) {
    int cap = ic->fwd_memo_cap ? ic->fwd_memo_cap * 2 : 1024;
    IeFwdMemoEntry *grown = sp_xmalloc(sizeof(*grown) * (size_t)cap);
    for (int i = 0; i < cap; i++) grown[i].mi = -1;
    for (int i = 0; i < ic->fwd_memo_cap; i++) {
      if (ic->fwd_memo[i].mi < 0) continue;
      unsigned h = ie_forward_memo_hash(ic->fwd_memo[i].mi, ic->fwd_memo[i].key, cap);
      while (grown[h].mi >= 0) h = (h + 1) & (unsigned)(cap - 1);
      grown[h] = ic->fwd_memo[i];
    }
    free(ic->fwd_memo);
    ic->fwd_memo = grown;
    ic->fwd_memo_cap = cap;
  }
  unsigned h = ie_forward_memo_hash(mi, key, ic->fwd_memo_cap);
  while (ic->fwd_memo[h].mi >= 0) {
    if (ic->fwd_memo[h].mi == mi && ic->fwd_memo[h].key == key) return &ic->fwd_memo[h].val;
    h = (h + 1) & (unsigned)(ic->fwd_memo_cap - 1);
  }
  ic->fwd_memo[h].mi = mi;
  ic->fwd_memo[h].key = key;
  ic->fwd_memo[h].val = INT_MIN;
  ic->fwd_memo_n++;
  return &ic->fwd_memo[h].val;
}

/* Joins class-target encodings from sibling forwards. The same class stays
   static; different classes give the dynamic Class target (-1). */
static int ie_join_class_fwd(int acc, int f) {
  if (acc == -1) return f;
  int ea = IE_FWD_CLASS - acc, eb = IE_FWD_CLASS - f;
  int tca = (ea >> 1) - 1, tcb = (eb >> 1) - 1;
  int tc = tca == tcb ? tca : -1;
  return IE_FWD_CLASS - (2 * (tc + 1) + ((ea | eb) & 1));
}

/* A builder can run a block of nonpositive arity on itself and pass
   itself to a block of positive arity. Match the two arms together. */
static int ie_arity_arm(const NodeTable *nt, int node, const char *blk) {
  int pred = nt_ref(nt, node, "predicate");
  if (pred < 0 || nt_kind(nt, pred) != NK_CallNode || !sp_streq(nt_str(nt, pred, "name"), "<=")) return -1;
  int n, r = nt_ref(nt, pred, "receiver");
  const int *args = nt_call_args(nt, pred, &n);
  if (n != 1 || nt_kind(nt, args[0]) != NK_IntegerNode || nt_int(nt, args[0], "value", -1) != 0 ||
      r < 0 || nt_kind(nt, r) != NK_CallNode || !sp_streq(nt_str(nt, r, "name"), "arity")) return -1;
  int b = nt_ref(nt, r, "receiver");
  if (b < 0 || nt_kind(nt, b) != NK_LocalVariableReadNode || !sp_streq(nt_str(nt, b, "name"), blk)) return -1;
  int sub = nt_ref(nt, node, "subsequent"), st = nt_ref(nt, node, "statements");
  if (sub < 0 || nt_kind(nt, sub) != NK_ElseNode || st < 0) return -1;
  const int *body = nt_arr(nt, st, "body", &n);
  if (n != 1 || nt_kind(nt, body[0]) != NK_CallNode || !sp_streq(nt_str(nt, body[0], "name"), "instance_eval")) return -1;
  int eval = body[0], es = nt_ref(nt, sub, "statements");
  int arg = nt_ref(nt, eval, "block");
  if (es < 0 || arg < 0 || nt_kind(nt, arg) != NK_BlockArgumentNode) return -1;
  int expr = nt_ref(nt, arg, "expression");
  if (expr < 0 || nt_kind(nt, expr) != NK_LocalVariableReadNode || !sp_streq(nt_str(nt, expr, "name"), blk)) return -1;
  body = nt_arr(nt, es, "body", &n);
  if (n != 1) return -1;
  int y = body[0];
  if (nt_kind(nt, y) == NK_CallNode && sp_streq(nt_str(nt, y, "name"), "call")) {
    int recv = nt_ref(nt, y, "receiver");
    if (recv < 0 || nt_kind(nt, recv) != NK_LocalVariableReadNode || !sp_streq(nt_str(nt, recv, "name"), blk)) return -1;
  } else if (nt_kind(nt, y) != NK_YieldNode) return -1;
  args = nt_call_args(nt, y, &n);
  return n == 1 && nt_kind(nt, args[0]) == NK_SelfNode ? eval : -1;
}

/* (*rb set when a hop hands the block to a receiver other than its own self) */
static int ie_forward_find(Compiler *c, int node, const Scope *s, int self_cls, int depth, int *rb, int *yielded) {
  const NodeTable *nt = c->nt;
  if (node < 0 || depth > 64) return -1;
  NodeKind k = nt_kind(nt, node);
  if (nt_is_class_mod_def_kind(k)) return -1;
  if (k == NK_IfNode && !yielded && s->blk_param[0]) {
    int arm = ie_arity_arm(nt, node, s->blk_param);
    if (arm >= 0) {
      ie_forward_split = 1;
      return ie_forward_find(c, arm, s, self_cls, depth + 1, rb, yielded);
    }
  }
  /* An ordinary yield invokes the same block with its lexical self.
     A sibling instance_exec cannot supply self for both invocations. */
  if (k == NK_YieldNode) {
    if (!yielded) return IE_FWD_AMBIG;
    *yielded = 1;
    return -1;
  }
  /* A class's own instance_eval which hands the block on by `super` rebinds it
     as the parent's method does, the builtin where no parent defines one. */
  if ((k == NK_SuperNode || k == NK_ForwardingSuperNode) && s->name && is_instance_eval_family(s->name) &&
      !s->is_cmethod && s->class_id >= 0 && self_cls >= 0) {
    int barg = nt_ref(nt, node, "block");
    int bexpr = barg >= 0 && nt_kind(nt, barg) == NK_BlockArgumentNode ? nt_ref(nt, barg, "expression") : -1;
    const char *bvn = bexpr >= 0 ? nt_str(nt, bexpr, "name") : NULL;
    if (barg < 0 || (nt_kind(nt, barg) == NK_BlockArgumentNode &&
                     (bexpr < 0 || (bvn && s->blk_param && sp_streq(bvn, s->blk_param))))) {
      int mi = cplan_super_target(c, node, (Scope *)s, NULL);
      if (mi < 0) return self_cls;
      return ie_forward_find(c, c->scopes[mi].body, &c->scopes[mi], self_cls, depth + 1, rb, yielded);
    }
  }
  if (k == NK_CallNode) {
    const char *cn = nt_str(nt, node, "name");
    int barg = nt_ref(nt, node, "block");
    if (cn && barg >= 0 && nt_kind(nt, barg) == NK_BlockArgumentNode) {
      int bexpr = nt_ref(nt, barg, "expression");
      const char *bvn = bexpr >= 0 ? nt_str(nt, bexpr, "name") : NULL;
      if (bexpr < 0 ? !s->blk_param[0] : (bvn && sp_streq(bvn, s->blk_param))) {
        int r = nt_ref(nt, node, "receiver");
        TyKind rt = r >= 0 ? infer_type(c, r) : TY_UNKNOWN;
        int cm = r < 0 ? s->is_cmethod : rt == TY_CLASS;
        int rcls = r < 0 ? self_cls
                 : ty_is_object(rt) ? ty_object_class(rt)
                 : cm ? class_recv_static_ci(c, r) : -1;
        if (cm && rcls < 0 && r >= 0 && nt_kind(nt, r) == NK_SelfNode && s->is_cmethod) rcls = self_cls;
        int other = r >= 0 && nt_kind(nt, r) != NK_SelfNode;
        if (is_instance_eval_family(cn) &&
            !(rcls >= 0 && (cm ? call_target(c, node, rcls, cn, CT_CMETHOD, NULL) >= 0
                               : cplan_ie_own_class(c, node, rcls) && elab_instance_settled(c, rcls, cn, 1)))) {
          if (!cm && (r < 0 || rcls >= 0)) { *rb |= other; return rcls; }
          if (cm) {
            int tc = rcls >= 0 ? rcls
                   : ((r < 0 || nt_kind(nt, r) == NK_SelfNode) && s->is_cmethod ? self_cls : -1);
            return IE_FWD_CLASS - (2 * (tc + 1) + (other ? 1 : 0));
          }
          /* (the literal's own self calls say which classes it runs on: the caller asks, ie_fwd_resolve) */
          if (!cm && rt == TY_POLY) return IE_FWD_POLY - (2 * node + other);
        }
        else if (ie_forward_hops < 8) {
          int hop = 0;
          ie_forward_hops++;
          int t = ie_forward_target(c, node, rcls, cm, cn, r < 0, &hop);
          if (t < 0 && rt == TY_POLY) t = ie_class_value_target(c, node, r, rt, barg, &hop, NULL);
          ie_forward_hops--;
          if (t <= IE_FWD_POLY) return ie_fwd_mark(t, other | hop);
          if (t <= IE_FWD_CLASS) {
            int enc = IE_FWD_CLASS - t;
            return IE_FWD_CLASS - (enc | ((other | hop) ? 1 : 0));
          }
          if (t >= 0) { *rb |= other | hop; return t; }
        }
      }
    }
  }
  /* (a forward to a boxed receiver answers only where no later one names a
     class; a mixed forwarder with both an object target and a class target is
     ambiguous so neither branch silently overrides the other) */
  int obj = -1, cls_t = -1, poly = -1, nr = nt_num_refs(nt, node);
  for (int i = 0; i < nr; i++) {
    int f = ie_forward_find(c, nt_ref_at(nt, node, i), s, self_cls, depth + 1, rb, yielded);
    if (f == IE_FWD_AMBIG) return IE_FWD_AMBIG;
    if (f >= 0) { if (cls_t != -1) return IE_FWD_AMBIG; if (obj < 0) obj = f; }
    else if (f <= IE_FWD_POLY) { if (poly == -1) poly = f; }
    else if (f <= IE_FWD_CLASS) { if (obj >= 0) return IE_FWD_AMBIG; cls_t = ie_join_class_fwd(cls_t, f); }
  }
  int na = nt_num_arrs(nt, node);
  for (int i = 0; i < na; i++) {
    int n = 0; const int *ids = nt_arr_at(nt, node, i, &n);
    for (int j = 0; j < n; j++) {
      int f = ie_forward_find(c, ids[j], s, self_cls, depth + 1, rb, yielded);
      if (f == IE_FWD_AMBIG) return IE_FWD_AMBIG;
      if (f >= 0) { if (cls_t != -1) return IE_FWD_AMBIG; if (obj < 0) obj = f; }
      else if (f <= IE_FWD_POLY) { if (poly == -1) poly = f; }
      else if (f <= IE_FWD_CLASS) { if (obj >= 0) return IE_FWD_AMBIG; cls_t = ie_join_class_fwd(cls_t, f); }
    }
  }
  return obj >= 0 ? obj : cls_t != -1 ? cls_t : poly;
}

/* Has a class below cls a method of the name? Read once for a class and a
   name, and kept while the tables of classes and methods stand. */
static int ie_answered_below(Compiler *c, int cls, const char *name) {
  AnIeCaches *ic = an_ie_get(c);
  if (!ic->ab.init || ic->ab.tgen != comp_table_gen || ic->ab.sgen != comp_scope_index_gen() ||
      ic->ab.shape != comp_class_shape_gen() || ic->ab.ncls != c->nclasses || ic->ab.nscp != c->nscopes) {
    anh_free_owned(&ic->ab.yes);
    anh_free_owned(&ic->ab.no);
    ic->ab.init = 1;
    ic->ab.tgen = comp_table_gen; ic->ab.sgen = comp_scope_index_gen(); ic->ab.shape = comp_class_shape_gen();
    ic->ab.ncls = c->nclasses; ic->ab.nscp = c->nscopes;
  }
  char num[16]; snprintf(num, sizeof num, "%d ", cls);
  size_t nl = strlen(num), l = strlen(name);
  char *key = sp_xmalloc(nl + l + 1);
  memcpy(key, num, nl); memcpy(key + nl, name, l + 1);
  if (anh_has(&ic->ab.yes, key) || anh_has(&ic->ab.no, key)) { int r = anh_has(&ic->ab.yes, key); free(key); return r; }
  int n = 0, below = 0;
  const int *r = comp_name_responders_nodep(c, name, 0, &n);
  if (n >= 0) for (int i = 0; i < n && !below; i++) below = r[2 * i] != cls && is_descendant(c, r[2 * i], cls);
  else {
    int nd = 0; const int *ds = comp_descendants(c, cls, &nd);
    for (int i = 0; i < nd && !below; i++) below = comp_method_in_chain(c, ds[i], name, NULL) >= 0;
  }
  anh_add(below ? &ic->ab.yes : &ic->ab.no, key);
  return below;
}

static int ie_forward_method(Compiler *c, int call, int cls, int cm, const char *name, int receiverless) {
  if (!name) return -1;
  int mi = cls < 0 ? -1 : call_target(c, call, cls, name, cm ? CT_CMETHOD : 0, NULL);
  if (mi < 0 && cm && cls >= 0 && is_new_name(name)) mi = cplan_hook_target(c, call, cls, "initialize", NULL);
  if (mi < 0 && receiverless) {
    mi = call_target(c, call, -1, name, CT_TOP, NULL);
    if (mi >= 0 && c->scopes[mi].class_id >= 0) mi = -1;
  }
  /* (an object of the program's runs Object's own method last; one of a
     class below may run its own there, so no one method takes the block) */
  if (mi < 0 && !cm && cls >= 0 && (mi = an_object_method_reached(c, call, name)) >= 0) {
    if (ie_answered_below(c, cls, name)) mi = -1;
    else ie_forward_object = 1;
  }
  return mi;
}

/* Has the tree at n a call with no receiver and a block of its own to a
   method of Object's class t (-1: not known) has none of? Run on t, the
   call is refused. */
static int ie_calls_object_block(Compiler *c, int n, int t) {
  const NodeTable *nt = c->nt;
  if (n < 0) return 0;
  if (nt_kind(nt, n) == NK_CallNode && nt_ref(nt, n, "receiver") < 0 && nt_kind(nt, nt_ref(nt, n, "block")) == NK_BlockNode) {
    const char *nm = nt_str(nt, n, "name");
    if (nm && !is_instance_eval_family(nm) && (t < 0 || call_target(c, n, t, nm, 0, NULL) < 0) && an_object_method_reached(c, n, nm) >= 0) return 1;
  }
  int ch;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); ) if (ie_calls_object_block(c, ch, t)) return 1;
  return 0;
}
/* A method on `cls` that hands its own block to `X.instance_eval/exec(&blk)`
   runs a call site's literal block with self = X: the class of X, or -1.
   `name` is what call `call` runs on `cls`. *rb is set when X is not the
   method's own self, or a hop on the way hands the block to another. */
static int ie_forward_target_at(Compiler *c, int call, int cls, int cm, const char *name, int receiverless, int *rb) {
  int mi = ie_forward_method(c, call, cls, cm, name, receiverless);
  if (mi < 0) return -1;
  const Scope *s = &c->scopes[mi];
  if (!s->blk_param || s->body < 0) return -1;
  /* (memoized as the target and the rebind together, 2 * t + other) */
  int *memo = ie_forward_memo_slot(c, mi, (cls + 1) * 16 + ie_forward_hops);
  if (*memo != INT_MIN) {
    int val = *memo, *by = ie_forward_memo_slot(c, mi, -1 - ((cls + 1) * 16 + ie_forward_hops));
    if (*by > 0) { ie_forward_object |= *by & 1; ie_forward_split |= *by >> 1; }
    if (val >= 0) *rb |= val & 1;
    return val < 0 ? val : val >> 1;
  }
  int other = 0, object = ie_forward_object, split = ie_forward_split;
  ie_forward_object = ie_forward_split = 0;
  int t = ie_forward_find(c, s->body, s, cls, 0, &other, NULL);
  if (t == IE_FWD_AMBIG) t = -1;
  int flags = ie_forward_object | (ie_forward_split << 1);
  if (flags) *ie_forward_memo_slot(c, mi, -1 - ((cls + 1) * 16 + ie_forward_hops)) = flags;
  ie_forward_split |= split;
  ie_forward_object |= object;
  *ie_forward_memo_slot(c, mi, (cls + 1) * 16 + ie_forward_hops) = t < 0 ? t : 2 * t + other;
  if (t >= 0) *rb |= other;
  return t;
}
/* ...as the block of call `call` takes it. A block a method of Object's
   leaves on the receiver of a call that names one runs there untraced, its
   self boxed; so does one that ie_calls_object_block tells of. */
static int ie_forward_target(Compiler *c, int call, int cls, int cm, const char *name, int receiverless, int *rb) {
  if (ie_forward_hops > 0) return ie_forward_target_at(c, call, cls, cm, name, receiverless, rb);
  int other = 0;
  ie_forward_object = ie_forward_split = 0;
  int t = ie_forward_target_at(c, call, cls, cm, name, receiverless, &other);
  if (t != -1 && ie_forward_split) {
    int blk = nt_ref(c->nt, call, "block"), body = blk >= 0 ? ie_block_body(c, blk) : -1;
    int bp = ie_body_params(c, body);
    if (bp >= 0 && (nt_kind(c->nt, bp) != NK_BlockParametersNode ||
                    an_each_parameter(c->nt, nt_ref(c->nt, bp, "parameters"), 0, NULL, NULL) > 0)) return -1;
  }
  if (t != -1 && ie_forward_object) {
    int recv = nt_ref(c->nt, call, "receiver"), blk = nt_ref(c->nt, call, "block");
    int rebound = t >= 0 ? other : ((t <= IE_FWD_POLY ? IE_FWD_POLY : IE_FWD_CLASS) - t) & 1;
    if (recv >= 0 && nt_kind(c->nt, recv) != NK_SelfNode && !rebound) return -1;
    if (blk >= 0 && ie_calls_object_block(c, ie_block_body(c, blk), t)) return -1;
  }
  *rb |= other;
  return t;
}

static int ie_receiverless_self_class(Compiler *c, int id) {
  int v = ie_class_of(c, id);
  if (v >= 0) return v;
  if (v < -1) return -1;
  Scope *s = comp_scope_of(c, id);
  return (s && s->class_id >= 0 && !s->is_cmethod) ? s->class_id : -1;
}
/* (desugar_missing_method_calls: the class a receiverless call's self is, in a method or an instance_eval block) */
int ie_receiverless_self_class_of(Compiler *c, int id) { return ie_receiverless_self_class(c, id); }
int ie_block_self_class_of(Compiler *c, int id) { return ie_class_of(c, id); }

/* Does the proc of local vn of scope sc run anywhere but in one
   instance_eval or instance_exec: called as it is (`pr.call`, `pr.()`,
   `pr[]`, `pr.yield`, `pr === x`), passed as another call's block
   (`[1].map(&pr)`, `run(&pr)`), or held where it goes on (an argument, an
   element, a Hash value, another local), or run by a second instance_eval?
   It then runs on another self as well, and is no literal of one
   receiver's class: it reads its self at run time, as an untraced one
   does. A method of the Proc's own that reads it (`pr.arity`) does not run
   it; any other may (`pr.curry`). */
/* Does call node `call` reach a method the program defines (by its name,
   on any class)? */
static int ie_call_reaches_user_method(Compiler *c, int call) {
  const char *nm = nt_str(c->nt, call, "name");
  if (!nm) return 0;
  for (int s = 0; s < c->nscopes; s++)
    if (c->scopes[s].name && sp_streq(comp_scope_def_name(c, &c->scopes[s]), nm)) return 1;
  return 0;
}
static int ie_local_read_elsewhere(Compiler *c, const Scope *sc, const char *vn) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int ie = 0;
  NT_FOREACH_KIND(nt, NK_LocalVariableReadNode, x) {
    if (!sp_streq(nt_str(nt, x, "name"), vn) || comp_scope_of(c, x) != sc) continue;
    int p = par ? par[x] : -1;
    NodeKind pk = p >= 0 ? nt_kind(nt, p) : NK_NilNode;
    if (pk == NK_BlockArgumentNode) {
      int call = par[p];
      const char *nm = call >= 0 && nt_kind(nt, call) == NK_CallNode ? nt_str(nt, call, "name") : NULL;
      if (nm && is_instance_eval_family(nm)) { ie++; continue; }
      /* (a method of the program's may hand it on to an instance_eval of
         its own, which the walk follows; a builtin's runs it as it is) */
      if (nm && (sp_streq(nm, "new") || ie_call_reaches_user_method(c, call))) continue;
      return 1;
    }
    if (pk == NK_CallNode && nt_ref(nt, p, "receiver") == x) {
      /* (only a method that reads the Proc without running it or making one
         that does: `pr.curry`, `pr >> f`, `pr.to_proc`, `pr.dup` run it later) */
      static const char *const reads[] = { "arity", "lambda?", "parameters", "source_location", "inspect", "to_s",
        "hash", "==", "!=", "eql?", "equal?", "frozen?", "nil?", "class", "is_a?", "kind_of?", "instance_of?",
        "respond_to?", "object_id", "freeze", NULL };
      const char *nm = nt_str(nt, p, "name");
      int r = 0;
      for (int k = 0; nm && reads[k] && !r; k++) r = sp_streq(nm, reads[k]);
      if (!r) return 1;
      continue;
    }
    /* (a read whose value is dropped, or a test of it, keeps it here) */
    if (pk == NK_StatementsNode || pk == NK_IfNode || pk == NK_UnlessNode || pk == NK_DefinedNode) continue;
    /* (an argument of a method of the program's: the walk follows it there) */
    if (pk == NK_ArgumentsNode && par[p] >= 0 && nt_kind(nt, par[p]) == NK_CallNode && ie_call_reaches_user_method(c, par[p])) continue;
    return 1;
  }
  return ie > 1;
}

/* The block (a BlockNode, or a LambdaNode) of the proc literal local read x
   holds: the value of its one write in its scope, -1 for another local. */
static int ie_local_proc_block(Compiler *c, int x) {
  const NodeTable *nt = c->nt;
  Scope *sc = comp_scope_of(c, x);
  const char *vn = nt_str(nt, x, "name");
  int pb = -1;
  if (!sc || !vn) return -1;
  for (int w = comp_lvw_first_sc(c, (int)(sc - c->scopes), vn); w >= 0; w = comp_lvw_next_sc(c, w)) {
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, vn) || comp_scope_of(c, w) != sc) continue;
    int v = nt_ref(nt, w, "value");
    if (pb >= 0 || !is_proc_create(c, v)) return -1;
    pb = nt_kind(nt, v) == NK_LambdaNode ? v : nt_ref(nt, v, "block");
  }
  if (pb >= 0 && ie_local_read_elsewhere(c, sc, vn)) return -1;
  return pb;
}
int ie_block_body(Compiler *c, int blk) {
  const NodeTable *nt = c->nt;
  int x = nt_kind(nt, blk) == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -1;
  if (x < 0 || nt_kind(nt, x) != NK_LocalVariableReadNode) return nt_ref(nt, blk, "body");
  int pb = ie_local_proc_block(c, x);
  return pb >= 0 ? nt_ref(nt, pb, "body") : -1;
}
/* See analyze_internal.h. */
int ie_own_recv_block(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, call, "name");
  int recv = nt_ref(nt, call, "receiver"), blk = nt_ref(nt, call, "block");
  if (!nm || !is_instance_eval_family(nm) || recv < 0 || nt_kind(nt, recv) == NK_SelfNode || blk < 0) return -1;
  /* a receiver whose class writes its own instance_exec runs that method,
     which yields as any method does: the block keeps its self */
  if (cplan_ie_has_own(c, nm)) {
    TyKind rt = infer_type(c, recv);
    if ((ty_is_object(rt) || !cplan_ie_plain(c, call)) && cplan_ie_recv(c, call, recv, rt) == IE_RUN_OWN) return -1;
  }
  if (nt_kind(nt, blk) != NK_BlockArgumentNode) return blk;
  int x = nt_ref(nt, blk, "expression");
  if (x < 0) return -1;
  if (is_proc_create(c, x)) return nt_kind(nt, x) == NK_LambdaNode ? x : nt_ref(nt, x, "block");
  return nt_kind(nt, x) == NK_LocalVariableReadNode ? ie_local_proc_block(c, x) : -1;
}

/* The literal blocks a `&x` handed to instance_eval / instance_exec can be,
   where `x` reads one back through a method that stores its block in an ivar
   and answers it when called without one (OmniAuth's `uid do ... end`, read as
   `ancestor.uid` in `context.instance_eval(&ancestor.uid)`): each `case` / `if`
   arm, each such reader, and each call of the reader's name given a literal
   block. Their count into out (at most cap), or -1 for an expression whose
   blocks are not all such. */
static int ie_stored_reader_ivar(Compiler *c, const Scope *s) {
  const NodeTable *nt = c->nt;
  if (!s->blk_param || !s->blk_param[0] || s->body < 0) return -1;
  int found = -1;
  NT_FOREACH_KIND(nt, NK_InstanceVariableWriteNode, w) {
    if (comp_scope_of(c, w) != s) continue;
    int v = nt_ref(nt, w, "value");
    if (v < 0 || nt_kind(nt, v) != NK_LocalVariableReadNode || !sp_streq(nt_str(nt, v, "name"), s->blk_param)) continue;
    const char *iv = nt_str(nt, w, "name");
    if (!iv || (found >= 0 && !sp_streq(nt_str(nt, found, "name"), iv))) return -1;
    found = w;
  }
  return found;
}
static int ie_calls_into(Compiler *c, const int *readers, int nreaders, int *out, int cap);
/* The locals a traced sequence wrote ahead of the part being traced
   (`__mm_r = <table>; if ... else __mm_r[k] end`, a split's hold): a read of
   one stands for its value */
static struct { const char *name; int value; } g_ie_held[8];
static int g_ie_nheld;
/* The instance variable a table read or write `T[k]` is keyed on, and in
   *owner the class that holds it, for matching a read with the writes into
   the same table: T an instance variable, or a reader call with no
   argument (`bodies`, `self.class.bodies`) whose one method answers one;
   NULL otherwise */
/* Are owners a and b (class_id * 2 + class side) one table's: the same
   side of the same class or of one a descendant of the other? */
#define IE_CONST_OWNER (1 << 30)   /* (a table a constant holds: its one write names it) */
static int ie_owner_related(Compiler *c, int a, int b) {
  if (a == IE_CONST_OWNER || b == IE_CONST_OWNER) return a == b;
  if (a < 0 || b < 0 || (a & 1) != (b & 1)) return 0;
  int ka = a / 2, kb = b / 2;
  return ka == kb || is_descendant(c, ka, kb) || is_descendant(c, kb, ka);
}
static const char *ie_table_key(Compiler *c, int t, int *owner);
/* The table a local reads, where its method writes it once (`mapping,
   @map = @map, nil` too), or it is a positional parameter of its def,
   written nowhere, that the calls of the def's name pass one table:
   generate_map(default_app, mapping), called with @map. A call whose
   argument has no key (a send's `*args` forward) marks nothing, and a
   proc it passes keeps the run-time check; two tables are none. */
/* Does a subtree name pn (a block's parameters declaring it)? */
static int ie_names_local(const NodeTable *nt, int n, const char *pn) {
  if (n < 0) return 0;
  const char *nm = nt_str(nt, n, "name");
  if (nm && sp_streq(nm, pn)) return 1;
  /* (a default value reads, it binds nothing) */
  if (nt_kind(nt, n) == NK_OptionalParameterNode || nt_kind(nt, n) == NK_OptionalKeywordParameterNode) return 0;
  for (int i = 0, nr = nt_num_refs(nt, n); i < nr; i++) if (ie_names_local(nt, nt_ref_at(nt, n, i), pn)) return 1;
  for (int i = 0, na = nt_num_arrs(nt, n); i < na; i++) {
    int m = 0; const int *ids = nt_arr_at(nt, n, i, &m);
    for (int j = 0; j < m; j++) if (ie_names_local(nt, ids[j], pn)) return 1;
  }
  return 0;
}
/* Is node n, below def, inside a block or lambda that binds its own pn? */
static int ie_local_shadowed(const NodeTable *nt, const int *par, int n, int def, const char *pn) {
  for (int u = par[n]; u >= 0 && u != def; u = par[u]) {
    NodeKind k = nt_kind(nt, u);
    if ((nt_is_block_kind(k)) && ie_names_local(nt, nt_ref(nt, u, "parameters"), pn)) return 1;
  }
  return 0;
}
static const char *ie_local_table_key(Compiler *c, int t, int *owner) {
  static int depth;
  NodeTable *nt = (NodeTable *)c->nt;
  const char *pn = nt_str(nt, t, "name"), *key = NULL;
  const int *par = nt_parents(nt);
  int def = par[t];
  while (def >= 0 && nt_kind(nt, def) != NK_DefNode) def = par[def];
  if (!pn || def < 0 || depth >= 4) return NULL;
  /* (a block's own binding of the name is another local) */
  if (ie_local_shadowed(nt, par, t, def, pn)) return NULL;
  /* (the writes of the name only, from the index of local writes: a walk
     of every write of the program per ask was most of build_ie_map's time
     in a large program, which asks once per storing call and table read) */
  int one = -1, writes = 0;
  for (int w = an_local_writes_named_first(c, pn); w >= 0; w = an_local_writes_named_next(w)) {
    if (ie_local_shadowed(nt, par, w, def, pn)) continue;
    int d = par[w];
    while (d >= 0 && nt_kind(nt, d) != NK_DefNode) d = par[d];
    if (d == def) { writes++; one = nt_ref(nt, w, "value"); }
  }
  for (int s = an_local_stores_first(c, pn); s >= 0; s = an_local_stores_next(c, pn, s)) {
    NodeKind sk = nt_kind(nt, s);
    if (sk == NK_LocalVariableWriteNode) continue;
    int w = par[s];
    if (sk == NK_LocalVariableTargetNode && w >= 0 && nt_kind(nt, w) == NK_MultiWriteNode) {
      /* a target of a multiple assignment's own list: its value by position */
      int ln = 0, en = 0, rn = 0, v = nt_ref(nt, w, "value"), spread = 0;
      const int *ls = nt_arr(nt, w, "lefts", &ln), *rs = nt_arr(nt, w, "rights", &rn);
      const int *es = v >= 0 && nt_kind(nt, v) == NK_ArrayNode ? nt_arr(nt, v, "elements", &en) : NULL;
      int d = par[w];
      while (d >= 0 && nt_kind(nt, d) != NK_DefNode) d = par[d];
      if (d != def || ie_local_shadowed(nt, par, w, def, pn)) continue;
      /* (a value list with a splat matches no target by position) */
      for (int i = 0; i < en; i++) spread |= nt_kind(nt, es[i]) == NK_SplatNode;
      for (int i = 0; i < ln; i++)
        if (ls[i] == s) { writes++; one = es && !spread && i < en && en == ln ? es[i] : -1; }
      /* (a target after the list's splat takes no one value) */
      for (int i = 0; i < rn; i++)
        if (rs[i] == s) { writes += 2; one = -1; }
      continue;
    }
    /* (any other write, `||=` or a target outside such a list, is no one value) */
    if (ie_local_shadowed(nt, par, s, def, pn)) continue;
    int d = w;
    while (d >= 0 && nt_kind(nt, d) != NK_DefNode) d = par[d];
    if (d == def) { writes += 2; one = -1; }
  }
  int pos = -1, at = 0, params = nt_ref(nt, def, "parameters");
  static const char *const lists[] = { "requireds", "optionals" };
  int nreq = 0, nposts = 0;
  if (params >= 0) { nt_arr(nt, params, "requireds", &nreq); nt_arr(nt, params, "posts", &nposts); }
  for (int l = 0; l < 2 && params >= 0 && pos < 0; l++) {
    int n = 0; const int *ps = nt_arr(nt, params, lists[l], &n);
    for (int i = 0; i < n; i++, at++) if (sp_streq(nt_str(nt, ps[i], "name"), pn)) { pos = at; break; }
  }
  /* (the def's own scope, the one call_target must answer for a call) */
  int dsi = -1;
  for (int i = 0; i < c->nscopes && dsi < 0; i++) if (c->scopes[i].def_node == def) dsi = i;
  depth++;
  if (pos < 0 && writes == 1 && one >= 0) key = ie_table_key(c, one, owner);
  else if (pos >= 0 && !writes) {
    const char *dn = nt_str(nt, def, "name");
    int calls = 0, bad = 0;
    for (int u = dn && dsi >= 0 ? an_calls_named_first(c, dn) : -1; u >= 0 && !bad; u = an_calls_named_next(u)) {
      if (nt_kind(nt, u) != NK_CallNode) continue;
      /* (only a call that reaches this def: receiverless or on self in a
         method of the class line, or on the class for a class method) */
      int cr = nt_ref(nt, u, "receiver"), ucls = -1, uside = 0;
      const Scope *us = comp_scope_of(c, u);
      if ((cr < 0 || nt_kind(nt, cr) == NK_SelfNode) && us && us->class_id >= 0) ucls = us->class_id, uside = us->is_cmethod;
      else if (cr >= 0 && nt_kind(nt, cr) == NK_ConstantReadNode) ucls = comp_class_at_ruby_path(c, nt_str(nt, cr, "name")), uside = 1;
      if (ucls < 0 || call_target(c, u, ucls, dn, uside ? CT_CMETHOD : CT_METHODS, NULL) != dsi) continue;
      int args = nt_ref(nt, u, "arguments"), an = 0, o = -1;
      const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
      /* (an optional parameter takes an argument only past the trailing requireds) */
      int fits = pos < an && (pos < nreq || pos < an - nposts);
      const char *k = !nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_KEYWORDS) && fits ? ie_table_key(c, av[pos], &o) : NULL;
      if (!k) continue;
      if (calls && (!sp_streq(k, key) || !ie_owner_related(c, o, *owner))) { bad = 1; continue; }
      key = k; *owner = o; calls++;
    }
    if (bad) key = NULL;
  }
  depth--;
  return key;
}
static const char *ie_table_key(Compiler *c, int t, int *owner) {
  const NodeTable *nt = c->nt;
  NodeKind k = t >= 0 ? nt_kind(nt, t) : NK_NONE;
  if (k == NK_LocalVariableReadNode)
    for (int i = g_ie_nheld - 1; i >= 0; i--)
      if (sp_streq(g_ie_held[i].name, nt_str(nt, t, "name"))) return ie_table_key(c, g_ie_held[i].value, owner);
  if (k == NK_LocalVariableReadNode) return ie_local_table_key(c, t, owner);
  /* (the scope an instance variable is read in owns it: its class, the
     class side apart, as class_id * 2 + is_cmethod) */
  if (k == NK_InstanceVariableReadNode) {
    const Scope *s = comp_scope_of(c, t);
    if (!s || s->class_id < 0) return NULL;
    *owner = s->class_id * 2 + (s->is_cmethod ? 1 : 0);
    return nt_str(nt, t, "name");
  }
  /* a constant (`PAGES`, `App::PAGES`) that one write in the program
     names: the table it holds, whatever scope reads it */
  if (nt_is_const_ref_kind(k)) {
    const char *cn = nt_str(nt, t, "name");
    int nw = 0;
    NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w) if (sp_streq(nt_str(nt, w, "name"), cn)) nw++;
    NT_FOREACH_KIND(nt, NK_ConstantPathWriteNode, w) {
      int tg = nt_ref(nt, w, "target");
      if (tg >= 0 && sp_streq(nt_str(nt, tg, "name"), cn)) nw++;
    }
    if (!cn || nw != 1) return NULL;
    *owner = IE_CONST_OWNER;
    return cn;
  }
  if (k != NK_CallNode || nt_ref(nt, t, "arguments") >= 0 || nt_ref(nt, t, "block") >= 0) return NULL;
  /* a reader call: the instance variable the one method of its name
     answers (`def self.bodies = @bodies ||= {}`), as a write through the
     reader reads once it is inlined; a name more than one method has is
     no one table */
  const char *nm = nt_str(nt, t, "name"), *iv = NULL;
  int own = -1;
  /* (where the read names the class whose reader it calls -- `self.class.bodies`
     or `bodies` in an instance method, `bodies` or `self.bodies` in a class
     method -- only readers of that class's line count) */
  int ctx = -1, tr = nt_ref(nt, t, "receiver");
  const Scope *ts = comp_scope_of(c, t);
  if (ts && ts->class_id >= 0 && ts->def_node >= 0) {
    NodeKind trk = tr >= 0 ? nt_kind(nt, tr) : NK_NONE;
    int self_class = trk == NK_CallNode && nt_name_is(nt, tr, SYM_CLASS) && nt_ref(nt, tr, "arguments") < 0 &&
                     (nt_ref(nt, tr, "receiver") < 0 || nt_kind(nt, nt_ref(nt, tr, "receiver")) == NK_SelfNode);
    if (!ts->is_cmethod && self_class) ctx = ts->class_id * 2 + 1;
    else if (tr < 0 || trk == NK_SelfNode) ctx = ts->class_id * 2 + (ts->is_cmethod ? 1 : 0);
  }
  for (int si = 0; nm && si < c->nscopes; si++) {
    const Scope *s = &c->scopes[si];
    if (!s->name || !sp_streq(s->name, nm) || s->body < 0) continue;
    if (ctx >= 0 && (s->class_id < 0 || !ie_owner_related(c, ctx, s->class_id * 2 + (s->is_cmethod ? 1 : 0)))) continue;
    /* (the body's one statement, through parentheses: `def self.bodies = (@bodies ||= {})`) */
    int e = s->body;
    for (int d = 0; e >= 0 && d < 4; d++) {
      NodeKind ek = nt_kind(nt, e);
      if (ek == NK_ParenthesesNode) { e = nt_ref(nt, e, "body"); continue; }
      if (ek != NK_StatementsNode) break;
      int n = 0; const int *st = nt_arr(nt, e, "body", &n);
      e = n == 1 ? st[0] : -1;
    }
    NodeKind lk = e >= 0 ? nt_kind(nt, e) : NK_NONE;
    const char *v = lk == NK_InstanceVariableReadNode || lk == NK_InstanceVariableOrWriteNode ? nt_str(nt, e, "name") : NULL;
    if (!v || s->class_id < 0 || (iv && !sp_streq(iv, v))) return NULL;
    /* (a subclass's copy of the method reads the same table: the class
       that holds it is the one the others descend from) */
    int o = s->class_id * 2 + (s->is_cmethod ? 1 : 0);
    if (iv && !ie_owner_related(c, own, o)) return NULL;
    if (!iv || is_descendant(c, own / 2, o / 2)) own = o;
    iv = v;
  }
  *owner = own;
  return iv;
}
/* The scope whose own &block a stored value v is, through at most one
   method that takes it as a positional parameter (`def self.define(name,
   block) = bodies[name] = block`, called as `define(name, block)` by a
   method that hands on its &block): into scopes (at most cap), their
   count; -1 for any other value, or a call of such a method that hands it
   something else. */
static int ie_block_param_storers(Compiler *c, const Scope *s, int v, int *scopes, int cap, int depth) {
  const NodeTable *nt = c->nt;
  if (v < 0 || nt_kind(nt, v) != NK_LocalVariableReadNode || !s || !s->name) return -1;
  const char *vn = nt_str(nt, v, "name");
  if (s->blk_param && s->blk_param[0] && sp_streq(vn, s->blk_param)) {
    if (cap < 1) return -1;
    scopes[0] = (int)(s - c->scopes);
    return 1;
  }
  int pi = -1;
  for (int i = 0; i < s->nparams; i++) if (s->pnames[i] && sp_streq(s->pnames[i], vn)) pi = i;
  if (depth > 0 || pi < 0 || pi >= s->nrequired || s->rest_idx >= 0 || s->def_node < 0 || s->class_id < 0) return -1;
  /* (a parameter the method writes is no longer what it was handed) */
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if ((nt_is_lvar_write_kind(k)) &&
        sp_streq(nt_str(nt, id, "name"), vn) && comp_scope_of(c, id) == s) return -1;
  }
  int si = (int)(s - c->scopes), n = 0, any = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, call) {
    const char *cn = nt_str(nt, call, "name");
    if (!cn || !sp_streq(cn, s->name)) continue;
    int cr = nt_ref(nt, call, "receiver");
    const Scope *cs = comp_scope_of(c, call);
    if ((cr >= 0 && nt_kind(nt, cr) != NK_SelfNode) || !cs || cs->def_node < 0 || cs->class_id < 0) return -1;
    if (call_target(c, call, cs->class_id, cn, cs->is_cmethod ? CT_CMETHOD : CT_METHODS, NULL) != si) continue;
    int an; const int *av = nt_call_args(nt, call, &an);
    if (an != s->nparams) return -1;
    int k = ie_block_param_storers(c, cs, av[pi], scopes + n, cap - n, depth + 1);
    if (k < 0) return -1;
    n += k; any = 1;
  }
  return any ? n : -1;
}
/* The value a table read finds, where the write stores a Hash literal of
   Symbol keys (`bodies[name] = { body: block }`, read as
   `bodies[name][:body]`): the element of key ikey; v itself when ikey is NULL */
static int ie_store_value_at(const NodeTable *nt, int v, const char *ikey) {
  if (!ikey) return v;
  if (v < 0 || nt_kind(nt, v) != NK_HashNode) return -1;
  int n = 0, found = -1; const int *els = nt_arr(nt, v, "elements", &n);
  for (int i = 0; i < n; i++) {
    if (nt_kind(nt, els[i]) != NK_AssocNode) return -1;
    int k = nt_ref(nt, els[i], "key");
    if (k < 0 || nt_kind(nt, k) != NK_SymbolNode) return -1;
    if (sp_streq(nt_str(nt, k, "value"), ikey)) found = nt_ref(nt, els[i], "value");
  }
  return found;
}
/* Is local `name` written anywhere under node root (`=`, `||=`, `&&=`,
   `+=`, a multiple assignment's target)? */
static int ie_local_written_in(Compiler *c, const char *name, int root) {
  NodeTable *nt = (NodeTable *)c->nt;
  const int *par = nt_parents(nt);
  for (int w = an_local_stores_first(c, name); w >= 0; w = an_local_stores_next(c, name, w))
    for (int u = par[w]; u >= 0; u = par[u]) if (u == root) return 1;
  return 0;
}
/* A value an assignment to a table's ivar may store and keep it a table
   of stored blocks only: nil, or an empty literal (`@map ||= {}`) */
static int ie_table_reset_value(const NodeTable *nt, int v) {
  NodeKind k = v >= 0 ? nt_kind(nt, v) : NK_NONE;
  int n = 0;
  if (k == NK_NilNode) return 1;
  if (k == NK_ArrayNode) { nt_arr(nt, v, "elements", &n); return n == 0; }
  if (k == NK_HashNode) { nt_arr(nt, v, "elements", &n); return n == 0; }
  return 0;
}
/* The literal blocks table `key` can hold, where only methods storing
   their own &block fill it (`T[k] = block` in a Hash, `T << block` in an
   Array), never writing it, and its ivar is only ever set to nil or an
   empty literal: those their callers pass (the element ikey of a stored
   Hash literal where ikey is given). -1 for any other fill. */
static int ie_table_stored_literals(Compiler *c, const char *key, int kown, int hash, const char *ikey, int *out, int cap) {
  const NodeTable *nt = c->nt;
  static const char *const other[] = { "unshift", "prepend", "insert", "concat", "replace", "fill", "merge!", "update", "map!", "collect!",
                                       "delete", "delete_at", "delete_if", "reject!", "select!", "filter!", "keep_if", "clear", "pop",
                                       "shift", "slice!", "compact!", "transform_values!", NULL };
  /* (an assignment to the ivar of anything but nil or an empty literal) */
  static const NodeKind ivw[] = { NK_InstanceVariableWriteNode, NK_InstanceVariableOrWriteNode, NK_InstanceVariableAndWriteNode,
                                  NK_InstanceVariableOperatorWriteNode, NK_InstanceVariableTargetNode };
  const int *par = nt_parents((NodeTable *)nt);
  for (int i = 0; i < 5; i++)
    NT_FOREACH_KIND(nt, ivw[i], w) {
      const char *wn = nt_str(nt, w, "name");
      const Scope *ws = comp_scope_of(c, w);
      if (!wn || !sp_streq(wn, key) || !ws || ws->class_id < 0 ||
          !ie_owner_related(c, ws->class_id * 2 + (ws->is_cmethod ? 1 : 0), kown)) continue;
      int v = -1;
      if (i == 4) {
        int mw = par[w], ln = 0, en = 0;
        const int *ls = mw >= 0 && nt_kind(nt, mw) == NK_MultiWriteNode ? nt_arr(nt, mw, "lefts", &ln) : NULL;
        int mv = ls ? nt_ref(nt, mw, "value") : -1;
        const int *es = mv >= 0 && nt_kind(nt, mv) == NK_ArrayNode ? nt_arr(nt, mv, "elements", &en) : NULL;
        int spread = 0;
        for (int j = 0; j < en; j++) spread |= nt_kind(nt, es[j]) == NK_SplatNode;
        for (int j = 0; j < ln && es && en == ln && !spread; j++) if (ls[j] == w) v = es[j];
      }
      else if (i != 3) v = nt_ref(nt, w, "value");
      if (!ie_table_reset_value(nt, v)) return -1;
    }
  /* (an element write in place, `T[i] ||= x`, `&&=`, `+=` or a target) */
  static const NodeKind ixw[] = { NK_IndexOrWriteNode, NK_IndexAndWriteNode, NK_IndexOperatorWriteNode, NK_IndexTargetNode };
  for (int i = 0; i < 4; i++)
    NT_FOREACH_KIND(nt, ixw[i], w) {
      int wown = -1;
      const char *wkey = ie_table_key(c, nt_ref(nt, w, "receiver"), &wown);
      if (wkey && sp_streq(wkey, key) && ie_owner_related(c, wown, kown)) return -1;
    }
  /* (the calls of those names only, ascending, as a walk of every call met them) */
  static const char *const changers[] = { "[]=", "store", "<<", "push", "append", "unshift", "prepend", "insert", "concat", "replace",
                                          "fill", "merge!", "update", "map!", "collect!", "delete", "delete_at", "delete_if", "reject!",
                                          "select!", "filter!", "keep_if", "clear", "pop", "shift", "slice!", "compact!",
                                          "transform_values!", NULL };
  int storers[16], ns = 0, *cw = NULL, ncw = an_calls_named_any(c, changers, nt->count, &cw), res = 0;
  for (int ci = 0; ci < ncw && !res; ci++) {
    int w = cw[ci];
    const char *wn = nt_str(nt, w, "name");
    if (!wn) continue;
    int keyed = sp_streq(wn, "[]=") || sp_streq(wn, "store"), listed = sp_streq(wn, "<<") || sp_streq(wn, "push") || sp_streq(wn, "append");
    int changes = keyed || listed;
    for (int o = 0; other[o] && !changes; o++) changes = sp_streq(wn, other[o]);
    if (!changes) continue;
    int wown = -1;
    const char *wkey = ie_table_key(c, nt_ref(nt, w, "receiver"), &wown);
    if (!wkey || !sp_streq(wkey, key) || !ie_owner_related(c, wown, kown)) continue;
    if (keyed != hash || listed == hash) { res = -1; break; }
    int wn2; const int *wv = nt_call_args(nt, w, &wn2);
    const Scope *s = comp_scope_of(c, w);
    int v = ie_store_value_at(nt, wn2 == (hash ? 2 : 1) ? wv[wn2 - 1] : -1, ikey);
    /* (a write of anything but a storing method's own block, one the
       method never writes, makes the table's content unknown) */
    int found[16], nf = ie_block_param_storers(c, s, v, found, 16, 0);
    if (nf < 0) { res = -1; break; }
    for (int f = 0; f < nf; f++) {
      int si = found[f], seen = 0;
      const Scope *fs = &c->scopes[si];
      if (fs->blk_param && fs->blk_param[0] && fs->def_node >= 0 && ie_local_written_in(c, fs->blk_param, fs->def_node)) { res = -1; break; }
      for (int q = 0; q < ns; q++) seen |= storers[q] == si;
      if (seen) continue;
      if (ns >= 16) { res = -1; break; }
      storers[ns++] = si;
    }
  }
  free(cw);
  if (res) return res;
  return ns ? ie_calls_into(c, storers, ns, out, cap) : -1;
}
/* The literal blocks a table read `T[k]` handed to instance_eval /
   instance_exec can be (ie_table_stored_literals: a framework's
   `def self.body(name, &block) = bodies[name] = block`, read back as
   `instance_exec(&self.class.bodies[name])`) */
static int ie_trace_index_store(Compiler *c, int x, int *out, int cap) {
  const NodeTable *nt = c->nt;
  int a = nt_ref(nt, x, "arguments"), an = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
  /* (`T[k][:sym]`: the element sym of the Hash literal each write stores) */
  const char *ikey = NULL;
  int tx = x, xr = nt_ref(nt, x, "receiver");
  if (an == 1 && nt_kind(nt, av[0]) == NK_SymbolNode && xr >= 0 && nt_kind(nt, xr) == NK_CallNode &&
      nt_name_is(nt, xr, SYM_AREF)) {
    int ra = nt_ref(nt, xr, "arguments"), rn = 0;
    if (ra >= 0) nt_arr(nt, ra, "arguments", &rn);
    int rown = -1;
    if (rn == 1 && ie_table_key(c, nt_ref(nt, xr, "receiver"), &rown)) { ikey = nt_str(nt, av[0], "value"); tx = xr; }
  }
  if (tx != x) { a = nt_ref(nt, tx, "arguments"); av = nt_arr(nt, a, "arguments", &an); }
  int kown = -1;
  const char *key = ie_table_key(c, nt_ref(nt, tx, "receiver"), &kown);
  if (an != 1 || !key) return -1;
  return ie_table_stored_literals(c, key, kown, 1, ikey, out, cap);
}
/* The literal blocks parameter x of a block iterating a table can be:
   `T.each { |b| }` or map over an Array, `T.each { |k, b| }`, each_pair,
   map or each_value over a Hash, x written nowhere in the block */
static int ie_trace_element(Compiler *c, int x, int *out, int cap) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *pn = nt_str(nt, x, "name");
  const int *par = nt_parents(nt);
  int blk = -1, idx = -1;
  for (int u = par[x]; pn && u >= 0 && blk < 0; u = par[u]) {
    NodeKind uk = nt_kind(nt, u);
    if (uk == NK_DefNode || uk == NK_LambdaNode || uk == NK_ClassNode || uk == NK_ModuleNode) return -1;
    if (uk != NK_BlockNode) continue;
    for (int k = 0; k < 3; k++) {
      const char *bn = block_param_name(c, u, k);
      if (bn && sp_streq(bn, pn)) { blk = u; idx = k; break; }
    }
  }
  int call = blk >= 0 ? par[blk] : -1;
  if (call < 0 || nt_kind(nt, call) != NK_CallNode || nt_ref(nt, call, "block") != blk ||
      nt_ref(nt, call, "arguments") >= 0 || block_param_name(c, blk, 2)) return -1;
  const char *cn = nt_str(nt, call, "name");
  int two = block_param_name(c, blk, 1) != NULL, hash;
  if (cn && sp_streq(cn, "each_value") && !two && idx == 0) hash = 1;
  else if (cn && (sp_streq(cn, "each") || sp_streq(cn, "map")) && !two && idx == 0) hash = 0;
  else if (cn && (sp_streq(cn, "each") || sp_streq(cn, "each_pair") || sp_streq(cn, "map")) && two && idx == 1) hash = 1;
  else return -1;
  if (ie_local_written_in(c, pn, blk)) return -1;
  int kown = -1;
  const char *key = ie_table_key(c, nt_ref(nt, call, "receiver"), &kown);
  return key ? ie_table_stored_literals(c, key, kown, hash, NULL, out, cap) : -1;
}
/* Is call x one with a literal block whose every method of its name
   answers that &block and nothing else (`def keep(&block) = block`)? */
static int ie_block_identity_call(Compiler *c, int x) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, x, "name");
  int b = nt_ref(nt, x, "block");
  if (!nm || b < 0 || nt_kind(nt, b) != NK_BlockNode) return 0;
  int any = 0;
  for (int si = 0; si < c->nscopes; si++) {
    const Scope *s = &c->scopes[si];
    if (!s->name || !sp_streq(s->name, nm) || s->def_node < 0) continue;
    if (!s->blk_param || !s->blk_param[0] || s->body < 0) return 0;
    int e = s->body;
    for (int d = 0; e >= 0 && d < 4; d++) {
      NodeKind ek = nt_kind(nt, e);
      if (ek == NK_ParenthesesNode) { e = nt_ref(nt, e, "body"); continue; }
      if (ek != NK_StatementsNode) break;
      int n = 0; const int *st = nt_arr(nt, e, "body", &n);
      e = n == 1 ? st[0] : -1;
    }
    if (e < 0 || nt_kind(nt, e) != NK_LocalVariableReadNode || !sp_streq(nt_str(nt, e, "name"), s->blk_param)) return 0;
    any = 1;
  }
  return any;
}
/* A local read x stands for: the value of the one write of it in its
   scope (`b = self.class.bodies[name]`), or, for a required parameter of
   a method, the argument at its place in each call that reaches the
   method (`run_body(self.class.bodies[name])`). Traced into out as
   ie_trace_bodies does; -1 where a write or a call is of another shape. */
int ie_trace_bodies(Compiler *c, int x, int *out, int cap, int depth);
static int ie_trace_local(Compiler *c, int x, int *out, int cap, int depth) {
  const NodeTable *nt = c->nt;
  const char *ln = nt_str(nt, x, "name");
  const Scope *s = comp_scope_of(c, x);
  if (!ln || !s) return -1;
  int si = (int)(s - c->scopes);
  int w = -1;
  for (int id = comp_lvw_first_sc(c, si, ln); id >= 0; id = comp_lvw_next_sc(c, id)) {
    NodeKind k = nt_kind(nt, id);
    if (!nt_is_lvar_write_kind(k)) continue;
    if (!sp_streq(nt_str(nt, id, "name"), ln) || comp_scope_of(c, id) != s) continue;
    if (k != NK_LocalVariableWriteNode || w >= 0) return -1;
    w = id;
  }
  int pi = -1;
  for (int i = 0; i < s->nparams; i++) if (s->pnames[i] && sp_streq(s->pnames[i], ln)) pi = i;
  if (w >= 0) return pi >= 0 ? -1 : ie_trace_bodies(c, nt_ref(nt, w, "value"), out, cap, depth + 1);
  /* a parameter: a method's required positional one, before any optional or rest */
  if (pi < 0 || s->def_node < 0 || !s->name || s->class_id < 0 || pi >= s->nrequired || s->rest_idx >= 0 ||
      (s->pdefault && s->pdefault[pi] >= 0)) return -1;
  int total = 0, any = 0;
  for (int call = an_calls_named_first(c, s->name); call >= 0; call = an_calls_named_next(call)) {
    if (nt_kind(nt, call) != NK_CallNode) continue;
    const char *cn = nt_str(nt, call, "name");
    if (!cn || !sp_streq(cn, s->name)) continue;
    /* (a call that may reach the method: receiverless or on self in a
       method of its class line, which call_target answers; any other is
       one whose block no trace follows) */
    int cr = nt_ref(nt, call, "receiver");
    const Scope *cs = comp_scope_of(c, call);
    if ((cr >= 0 && nt_kind(nt, cr) != NK_SelfNode) || !cs || cs->def_node < 0 || cs->class_id < 0 ||
        cs->is_cmethod != s->is_cmethod) return -1;
    if (call_target(c, call, cs->class_id, cn, s->is_cmethod ? CT_CMETHOD : CT_METHODS, NULL) != si) continue;
    int an; const int *av = nt_call_args(nt, call, &an);
    if (an != s->nparams || nt_ref(nt, call, "block") >= 0) return -1;
    for (int i = 0; i < an; i++) { NodeKind ak = nt_kind(nt, av[i]); if (ak == NK_SplatNode || ak == NK_KeywordHashNode) return -1; }
    int k = ie_trace_bodies(c, av[pi], out + total, cap - total, depth + 1);
    if (k < 0) return -1;
    total += k; any = 1;
  }
  return any ? total : -1;
}
int ie_trace_bodies(Compiler *c, int x, int *out, int cap, int depth) {
  const NodeTable *nt = c->nt;
  if (x < 0 || depth > 8) return -1;
  switch (nt_kind(nt, x)) {
    case NK_LocalVariableReadNode: {
      /* (an iteration's element, ie_trace_element, else ie_trace_local's) */
      int te = ie_trace_element(c, x, out, cap);
      return te >= 0 ? te : ie_trace_local(c, x, out, cap, depth);
    }
    case NK_ParenthesesNode: return ie_trace_bodies(c, nt_ref(nt, x, "body"), out, cap, depth + 1);
    case NK_StatementsNode: {
      int n = 0; const int *st = nt_arr(nt, x, "body", &n);
      if (n <= 0) return -1;
      /* (a sequence that reads back a local it wrote ahead, as the operand
         order holds a block argument, `(__bo = <expr>; __bo)`: that value) */
      int last = st[n - 1];
      if (nt_kind(nt, last) == NK_LocalVariableReadNode)
        for (int i = n - 2; i >= 0; i--)
          if (nt_kind(nt, st[i]) == NK_LocalVariableWriteNode && sp_streq(nt_str(nt, st[i], "name"), nt_str(nt, last, "name")))
            return ie_trace_bodies(c, nt_ref(nt, st[i], "value"), out, cap, depth + 1);
      /* (and the locals written ahead stand for their values below) */
      int held0 = g_ie_nheld;
      for (int i = 0; i < n - 1 && g_ie_nheld < 8; i++)
        if (nt_kind(nt, st[i]) == NK_LocalVariableWriteNode) {
          g_ie_held[g_ie_nheld].name = nt_str(nt, st[i], "name");
          g_ie_held[g_ie_nheld++].value = nt_ref(nt, st[i], "value");
        }
      int r = ie_trace_bodies(c, last, out, cap, depth + 1);
      g_ie_nheld = held0;
      return r;
    }
    case NK_IfNode: case NK_UnlessNode: {
      int a = ie_trace_bodies(c, nt_ref(nt, x, "statements"), out, cap, depth + 1);
      if (a < 0) return -1;
      int els = nt_ref(nt, x, nt_kind(nt, x) == NK_IfNode ? "subsequent" : "else_clause");
      if (els < 0) return a;
      if (nt_kind(nt, els) == NK_ElseNode) els = nt_ref(nt, els, "statements");
      int b = ie_trace_bodies(c, els, out + a, cap - a, depth + 1);
      return b < 0 ? -1 : a + b;
    }
    case NK_CaseNode: {
      int nw = 0, total = 0; const int *arms = nt_arr(nt, x, "conditions", &nw);
      for (int i = 0; i < nw; i++) {
        int k = ie_trace_bodies(c, nt_ref(nt, arms[i], "statements"), out + total, cap - total, depth + 1);
        if (k < 0) return -1;
        total += k;
      }
      int els = nt_ref(nt, x, "else_clause");
      if (els >= 0 && nt_kind(nt, els) == NK_ElseNode) els = nt_ref(nt, els, "statements");
      if (els >= 0) {
        int k = ie_trace_bodies(c, els, out + total, cap - total, depth + 1);
        if (k < 0) return -1;
        total += k;
      }
      return total;
    }
    case NK_CallNode:
      /* an arm that raises hands no block on */
      if (nt_ref(nt, x, "receiver") < 0 && nt_name_is(nt, x, SYM_RAISE)) return 0;
      /* (nor does the method_missing arm of a split: it runs only on an
         instance of a class whose method_missing the program defines, and
         answers no literal block) */
      if (nt_name_is(nt, x, SYM_METHOD_MISSING) && nt_ignore_visibility(nt, x)) return 0;
      if (nt_name_is(nt, x, SYM_AREF)) return ie_trace_index_store(c, x, out, cap);
      /* a literal block handed to a method that answers its own &block
         (`def keep(&block) = block`, `body = keep { id }`): that block */
      if (ie_block_identity_call(c, x)) {
        if (cap < 1) return -1;
        out[0] = nt_ref(nt, nt_ref(nt, x, "block"), "body");
        return 1;
      }
      break;
    default: return -1;
  }
  const char *nm = nt_str(nt, x, "name");
  if (!nm || nt_ref(nt, x, "arguments") >= 0 || nt_ref(nt, x, "block") >= 0) return -1;
  int readers[16], nreaders = 0;
  for (int si = 0; si < c->nscopes; si++) {
    const Scope *s = &c->scopes[si];
    /* (a method of the name that takes no block, or one that does not store it, answers no
       block a literal gave it: `def uid` on the instance, Logger#info; a value of another
       class reaching the instance_eval is refused there, by the proc's own class) */
    if (!s->name || !sp_streq(s->name, nm) || !s->blk_param || !s->blk_param[0]) continue;
    if (ie_stored_reader_ivar(c, s) < 0) continue;
    if (nreaders >= 16) return -1;
    readers[nreaders++] = si;
  }
  if (!nreaders) return -1;
  return ie_calls_into(c, readers, nreaders, out, cap);
}
/* The bodies of the literal blocks the program hands to the methods
   readers[0..n) (scopes that each keep their block): each call of one's
   name that reaches it, receiverless in a class body or on a constant or
   self; -1 where such a call's block is not a literal or past cap */
static int ie_calls_into(Compiler *c, const int *readers, int nreaders, int *out, int cap) {
  const NodeTable *nt = c->nt;
  int total = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, call) {
    const char *cn = nt_str(nt, call, "name");
    int b = nt_ref(nt, call, "block");
    int named = 0;
    for (int r = 0; cn && r < nreaders && !named; r++) named = sp_streq(cn, c->scopes[readers[r]].name);
    if (!named || b < 0) continue;
    const char *nm = cn;
    /* (a call that reaches a reader: a receiverless one in a class body, or on a constant) */
    int cr = nt_ref(nt, call, "receiver");
    const Scope *cs = comp_scope_of(c, call);
    int in_body = cs && cs->def_node < 0 && call < c->node_cap && c->node_cbody[call] >= 0;
    /* (or a receiverless one in a block the map already runs on a class) */
    int on_ie = cr < 0 && !in_body && ie_class_of(c, call) >= 0;
    if (!(cr < 0 ? in_body || on_ie : nt_kind(nt, cr) == NK_ConstantReadNode || nt_kind(nt, cr) == NK_SelfNode)) continue;
    /* Not a call of the name the reader is not what it reaches (`self.info { }` in
       Logger#report): its block runs on Logger, not on the instance_eval receiver */
    int cls = -1, cside = 1;
    if (cr >= 0 && nt_kind(nt, cr) == NK_ConstantReadNode) cls = comp_class_at_ruby_path(c, nt_str(nt, cr, "name"));
    else if (on_ie) cls = ie_class_of(c, call), cside = 0;
    else if (cs && cs->def_node >= 0) cls = cs->class_id, cside = cs->is_cmethod;
    else if (in_body) cls = c->node_cbody[call];
    int mi = cls < 0 ? -1 : call_target(c, call, cls, nm, cside ? CT_CMETHOD : CT_METHODS, NULL);
    int reaches = 0;
    for (int r = 0; r < nreaders && !reaches; r++) reaches = readers[r] == mi;
    if (!reaches) continue;
    if (nt_kind(nt, b) != NK_BlockNode) return -1;
    if (total >= cap) return -1;
    out[total++] = nt_ref(nt, b, "body");
  }
  return total;
}

/* The names a method that takes a block can be reached by: its own, and
   any alias (method lookup resolves one to another name). Listed once per
   build_ie_map, whose walk alone asks; a name in neither forwards nothing
   on any class, so a boxed receiver's call need not ask each class. `new`
   reaches an initialize and is always asked. */
static int ie_name_may_forward(Compiler *c, const char *nm) {
  if (!nm) return 0;
  if (sp_streq(nm, "new")) return 1;
  AnIeCaches *ic = an_ie_get(c);
  if (!ic->ief_ready) {
    anh_free(&ic->ief_names); memset(&ic->ief_names, 0, sizeof ic->ief_names);
    for (int s = 0; s < c->nscopes; s++)
      if (c->scopes[s].name && c->scopes[s].blk_param && c->scopes[s].body >= 0 &&
          !anh_has(&ic->ief_names, c->scopes[s].name))
        anh_add(&ic->ief_names, c->scopes[s].name);
    for (int k = 0; k < c->nclasses; k++)
      for (int a = 0; a < c->classes[k].naliases; a++)
        if (!anh_has(&ic->ief_names, c->classes[k].alias_new[a]))
          anh_add(&ic->ief_names, c->classes[k].alias_new[a]);
    ic->ief_ready = 1;
  }
  return anh_has(&ic->ief_names, nm);
}
/* (*rb as ie_forward_target's, for the targets taken) */
/* A forward to a boxed receiver's instance_eval/exec runs literal blk on the
   one class its self calls pick (ie_poly_self_classes), the proc checked
   there at run time (emit_ie_proc); when they pick none or several, on a
   self of no one class (-2 - call_id) where the method the call names does
   nothing else with the block, and so runs it in place, else -1. */
static int ie_fwd_resolve(Compiler *c, int call_id, int t, int blk, int *rb, int *cls_ie_out) {
  if (t <= IE_FWD_CLASS && t > IE_FWD_POLY) {
    int enc = IE_FWD_CLASS - t;
    *rb |= enc & 1;
    if (cls_ie_out) *cls_ie_out = (enc >> 1) - 1;
    return -2 - call_id;
  }
  if (t > IE_FWD_POLY) return t;
  int site = (IE_FWD_POLY - t) >> 1, body = blk >= 0 && nt_kind(c->nt, blk) == NK_BlockNode ? nt_ref(c->nt, blk, "body") : -1, k[2];
  if (body < 0) return -1;
  int one = ie_poly_self_classes(c, site, nt_str(c->nt, site, "name"), body, k, 2, NULL) == 1;
  /* (a receiver that may be a builtin value as well is of no one class: ie_poly_mark) */
  if (!one || poly_recv_known_builtin(c, site)) {
    const Scope *fs = comp_scope_of(c, site);
    const char *nm = nt_str(c->nt, call_id, "name");
    if (fs && fs->name && nm && sp_streq(fs->name, nm) && fs->blk_param && fs->blk_param[0] &&
        ie_blk_only_evaled(c, fs->body, fs->blk_param, 0)) k[0] = -2 - call_id;
    else if (!one) return -1;
  }
  *rb |= (IE_FWD_POLY - t) & 1;
  return k[0];
}
static int ie_untraced_site(Compiler *c, int id);
static int ie_class_value_target(Compiler *c, int id, int recv, TyKind rt, int blk, int *rb, int *cls_ie_out) {
  const char *nm = nt_str(c->nt, id, "name");
  int arg = nt_kind(c->nt, blk) == NK_BlockArgumentNode, cls = -1;
  if (rt == TY_CLASS) {
    /* (`self.class` naming one class too: Rack::Builder's self.class.new) */
    int sci = class_recv_static_ci(c, recv);
    if (sci < 0) sci = self_class_static_ci(c, recv);
    if (is_instance_eval_family(nm) && ie_class_runner_target(c, id, sci, NULL) < 0) {
      if (arg) return -1;
      if (cls_ie_out) *cls_ie_out = sci;
      return -2 - id;
    }
    if (sci >= 0)
      return ie_fwd_resolve(c, id, ie_forward_target(c, id, sci, 1, nm, 0, rb), blk, rb, cls_ie_out);
    /* Dynamic TY_CLASS receiver calling a forwarding class method (`k.configure { ... }`). */
    int ncc = 0; const PolyCand *cc = comp_cmethod_candidates(c, nm, &ncc);
    int saw_cls = 0;
    for (int i = 0; i < ncc; i++) {
      int t = ie_forward_target(c, id, cc[i].cls, 1, nm, 0, rb);
      if (t <= IE_FWD_CLASS && t > IE_FWD_POLY) { saw_cls = 1; *rb |= (IE_FWD_CLASS - t) & 1; }
      else if (t >= 0) cls = cls == -1 || cls == t ? t : -2 - id;
    }
    if (saw_cls) {
      if (cls_ie_out) *cls_ie_out = -1;
      return -2 - id;
    }
    return cls;
  }
  int may = rt == TY_POLY && ie_name_may_forward(c, nm);
  /* The classes whose chain answers the name, on each side, in place of
     every class on both: a class whose chain does not answer forwards
     nothing (ie_forward_target: no method, no target), `new` aside, which
     reaches an initialize and so asks every class. Asked class by class,
     a boxed call with a block cost a chain lookup per class and side,
     2,600 on a Rails application, every round: half of build_ie_map. The
     answer is the one target every class agrees on, or the ambiguity,
     whichever order the classes come in. The lists are copied out: a
     forward's walk may ask the chain memo, which keeps them. */
  int listed = may && !sp_streq(nm, "new");
  for (int side = 0; listed && cls >= -1 && side < 2; side++) {
    int n = 0; const int *rs = comp_name_responders(c, nm, side, &n);
    if (n < 0) { listed = 0; break; }
    int *ks = n > 0 ? sp_xmalloc(sizeof(int) * (size_t)n) : NULL;
    if (n > 0 && !ks) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    for (int i = 0; i < n; i++) ks[i] = rs[2 * i];
    for (int i = 0; i < n && cls >= -1; i++) {
      int t = ie_forward_target(c, id, ks[i], side, nm, 0, rb);
      if (t >= 0) cls = cls == -1 || cls == t ? t : -2 - id;
    }
    free(ks);
  }
  for (int k = 0; may && !listed && cls >= -1 && k < 2 * c->nclasses; k++) {
    int t = ie_forward_target(c, id, k / 2, k % 2, nm, 0, rb);
    if (t >= 0) cls = cls == -1 || cls == t ? t : -2 - id;
  }
  const char *names[64];
  /* (a target whose own method_missing answers every name has none it misses) */
  int mm = cls >= 0 && call_target(c, id, cls, "method_missing", 0, NULL) >= 0;
  int nn = rt == TY_POLY && cls >= 0 && !mm ? ie_self_call_names(c, ie_block_body(c, blk), names, NULL, 0, 64) : 0;
  for (int i = 0; i < nn; i++)
    for (int k = 0; k < c->nclasses && !call_answers(c, -1, cls, names[i], 0, NULL) && call_target(c, id, -1, names[i], CT_TOP, NULL) < 0; k++)
      if (ie_poly_class_ok(c, k) && call_answers(c, -1, k, names[i], 0, NULL)) return -1;
  return cls < -1 && !arg && sp_streq(nm, "new") ? -1 : cls;
}

/* `recv.instance_exec(args, &pr)` where `pr` is a positional or keyword
   parameter of the enclosing def: the proc literals its call sites hand
   that parameter are the blocks run with self = `cls`, so their bodies are
   marked (#7213). Answers 1 when every call site passes a proc literal, nil
   or nothing there, 0 when one passes anything else (which this cannot
   trace), -1 when `pr` is not such a parameter. */
/* applied after the enclosing blocks' own marks, which would cover them */
static int ie_param_marks[256][2], ie_param_n;
static int ie_param_literals(Compiler *c, int blk, int cls) {
  const NodeTable *nt = c->nt;
  int x = nt_ref(nt, blk, "expression");
  if (x < 0 || nt_kind(nt, x) != NK_LocalVariableReadNode) return -1;
  const char *pn = nt_str(nt, x, "name");
  Scope *sc = comp_scope_of(c, x);
  if (!pn || !sc || sc->def_node < 0 || nt_kind(nt, sc->def_node) != NK_DefNode || !sc->name) return -1;
  if (sc->blk_param && sp_streq(sc->blk_param, pn)) return -1;
  int def = sc->def_node, params = nt_ref(nt, def, "parameters");
  if (params < 0) return -1;
  /* its position among the positionals, or its keyword */
  int pos = -1, kw = 0, at = 0;
  static const char *const pos_lists[] = { "requireds", "optionals" };
  for (int l = 0; l < 2 && pos < 0; l++) {
    int n = 0; const int *ps = nt_arr(nt, params, pos_lists[l], &n);
    for (int i = 0; i < n; i++, at++)
      if (sp_streq(nt_str(nt, ps[i], "name"), pn)) { pos = at; break; }
  }
  if (pos < 0) {
    int n = 0; const int *ks = nt_arr(nt, params, "keywords", &n);
    for (int i = 0; i < n && !kw; i++) if (sp_streq(nt_str(nt, ks[i], "name"), pn)) kw = 1;
    if (!kw) return -1;
  }
  /* a write to it in the body could hand instance_exec another proc */
  if (comp_lvw_any_sc(c, (int)(sc - c->scopes), pn)) return 0;
  int traced = 1;
  NT_FOREACH_KIND(nt, NK_CallNode, u) {
    if (!sp_streq(nt_str(nt, u, "name"), sc->name)) continue;
    int an; const int *av = nt_call_args(nt, u, &an);
    int npos = an, kh = nt_argv_kwh(nt, av, an);
    if (kh >= 0) npos--;
    if (nt_argv_has_splat(nt, av, npos)) { traced = 0; npos = 0; }
    int v = -1;
    if (!kw) v = pos < npos ? av[pos] : -1;
    else if (kh >= 0) {
      int en = 0; const int *el = nt_arr(nt, kh, "elements", &en);
      for (int i = 0; i < en; i++) {
        if (nt_kind(nt, el[i]) != NK_AssocNode) { traced = 0; continue; }
        int k = nt_ref(nt, el[i], "key");
        if (nt_kind(nt, k) == NK_SymbolNode && sp_streq(nt_str(nt, k, "value"), pn)) v = nt_ref(nt, el[i], "value");
      }
    }
    if (v < 0 || nt_kind(nt, v) == NK_NilNode) continue;
    if (!is_proc_create(c, v)) { traced = 0; continue; }
    int body = nt_ref(nt, nt_kind(nt, v) == NK_LambdaNode ? v : nt_ref(nt, v, "block"), "body");
    if (body >= 0 && cls >= 0 && ie_param_n < (int)(sizeof ie_param_marks / sizeof ie_param_marks[0])) {
      ie_param_marks[ie_param_n][0] = body;
      ie_param_marks[ie_param_n++][1] = cls;
    }
  }
  return traced;
}

/* (a boxed receiver among them: objects of several classes handed to one
   parameter. No one class is the proc's self there, so no literal is marked
   to run on one (ie_param_literals marks for a class), and the site binds
   the receiver at run time as a builtin's does) */
static int ie_builtin_recv(Compiler *c, int recv) {
  TyKind t = infer_type(c, recv);
  return t != TY_UNKNOWN && t != TY_VOID && !ty_is_object(t);
}

static int ie_untraced_site(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  /* (a Proc value a define_method made a method of: run on the method's receiver, dmp_runtime_proc) */
  if (nt_ref(nt, id, "receiver") < 0 && nt_name_is(nt, id, SYM_U_IE_BIND)) return 1;
  int blk = nt_ref(nt, id, "block");
  if (!nt_name_is2(nt, id, SYM_INSTANCE_EVAL, SYM_INSTANCE_EXEC) || nt_ref(nt, id, "receiver") < 0 ||
      blk < 0 || nt_kind(nt, blk) != NK_BlockArgumentNode) return 0;
  int x = nt_ref(nt, blk, "expression");
  NodeKind k = x >= 0 ? nt_kind(nt, x) : NK_NONE;
  if (k == NK_LocalVariableReadNode) {
    Scope *sc = comp_scope_of(c, x);
    const char *pn = nt_str(nt, x, "name");
    int params = sc && sc->def_node >= 0 ? nt_ref(nt, sc->def_node, "parameters") : -1;
    if (!pn) return 0;
    /* (the method's own block handed on to a class value: its callers'
       literals run on the class at run time, the forward no trace follows) */
    if (sc && sc->blk_param && sp_streq(sc->blk_param, pn)) {
      /* (...or to a String, an Array, an Integer: no class of the program
         is the block's self there. So is the boxed self of a method added
         to Object, which a builtin's value may be; another boxed receiver
         is dispatched by class, each class's body the block's). A boxed
         receiver a class_eval tested is a class value (cvce_block_arg) */
      if (nt_int(nt, id, "ie_on_module", 0)) return 1;
      int r = nt_ref(nt, id, "receiver");
      TyKind rt = infer_type(c, r);
      return rt == TY_CLASS || (rt == TY_POLY ? nt_kind(nt, r) == NK_SelfNode : ie_builtin_recv(c, r));
    }
    if (ie_block_body(c, blk) >= 0) return ie_builtin_recv(c, nt_ref(nt, id, "receiver"));
    static const char *const lists[] = { "requireds", "optionals", "keywords" };
    for (int l = 0; l < 3 && params >= 0; l++) {
      int n = 0; const int *ps = nt_arr(nt, params, lists[l], &n);
      for (int i = 0; i < n; i++) if (sp_streq(nt_str(nt, ps[i], "name"), pn)) return ie_builtin_recv(c, nt_ref(nt, id, "receiver"));
    }
    return 1;
  }
  return k == NK_InstanceVariableReadNode || k == NK_CallNode || nt_is_const_ref_kind(k) ||
         k == NK_GlobalVariableReadNode || k == NK_ClassVariableReadNode;
}

static int ie_rself_name_selfish(Compiler *c, const char *nm) {
  static const char *const kn[] = { "send", "__send__", "public_send", "instance_variable_get", "instance_variable_set",
    "instance_variable_defined?", "instance_variables", "method", "methods", "public_method", "respond_to?",
    "singleton_class", "define_singleton_method", "extend", "is_a?", "kind_of?", "instance_of?", "class", "frozen?",
    "freeze", "object_id", "hash", "inspect", "to_s", "dup", "clone", "tap", "then", "itself", "display",
    "instance_eval", "instance_exec", "binding", NULL };
  for (int i = 0; kn[i]; i++) if (sp_streq(nm, kn[i])) return 1;
  for (int s = 0; s < c->nscopes; s++)
    if (c->scopes[s].name && c->scopes[s].class_id >= 0 && !c->scopes[s].is_cmethod && sp_streq(c->scopes[s].name, nm)) return 1;
  for (int k = 0; k < c->nclasses; k++) {
    const ClassInfo *ci = &c->classes[k];
    for (int a = 0; a < ci->naliases; a++)
      if (!(ci->alias_sg && ci->alias_sg[a]) && ci->alias_new[a] && sp_streq(ci->alias_new[a], nm)) return 1;
  }
  return comp_name_reader_any(c, nm);
}

/* A name a method_missing may answer: the program defines an instance
   method_missing and no def or Kernel function has the name. An unrelated
   builtin can have it (Thread.list). A receiverless call to it in a literal an
   untraced instance_exec runs (`blocks << b`, then `instance_exec(&blk)` in
   an iteration) is the bound self's, whose method_missing CRuby calls; as
   written it raised NameError for the literal's own self. */
static int ie_rself_name_missing(Compiler *c, const char *nm) {
  if (!nm || ie_kernel_global(nm) || is_kernel_module_function(nm) ||
      bop_kernel_internal(nm) || is_codegen_intrinsic_name(nm)) return 0;
  int mm = 0;
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *sc = &c->scopes[s];
    if (!sc->name) continue;
    if (sp_streq(sc->name, nm)) return 0;
    mm |= sc->class_id >= 0 && !sc->is_cmethod && sc->def_node >= 0 && sp_streq(sc->name, "method_missing");
  }
  return mm;
}

/* A name no method of the program answers but one of a builtin class does
   (`size`, `reverse`): a receiverless call to it is self's too, a String's
   or an Array's an instance_eval binds. This includes calls inside builtin
   iterators that share the invocation's self. */
static int ie_rself_name_builtin(Compiler *c, const char *nm) {
  return !ie_kernel_global(nm) && !is_kernel_module_function(nm) && !ie_rself_name_selfish(c, nm) &&
         builtin_some_class_answers_ahead_of(nm, "Object");
}

/* A call is copied into two arms only without a block, which would be two literals. */
static int ie_rself_has_block(const NodeTable *nt, int n) {
  return nt_subtree_has_kind(nt, n, NK_BlockNode) || nt_subtree_has_kind(nt, n, NK_LambdaNode) ||
         nt_subtree_has_kind(nt, n, NK_BlockArgumentNode);
}

/* Is receiverless call n to nm self's for a class-side reader (`class << self; attr_accessor :config; end`)?
   Beside a top-level def of the name the form asks self.respond_to?(:nm) (ie_rself_give_self): a call that holds
   a block has no such form, and a reader that is not public answers false there, so both keep the def. */
static int ie_rself_reader_asked(Compiler *c, int n, const char *nm) {
  const NodeTable *nt = c->nt;
  int reader = 0, closed = 0;
  for (int k = 0; k < c->nclasses; k++) {
    const ClassInfo *ci = &c->classes[k];
    reader |= comp_is_sg_reader(&c->classes[k], nm);
    /* (each class's own declarations, an extend's too: every class is asked) */
    for (int i = 0; i < ci->ncm_vis; i++) closed |= sp_streq(ci->cm_vis_names[i], nm) && ci->cm_vis_kinds[i] != SP_VIS_PUBLIC;
    for (int i = 0; i < ci->nxcm_vis; i++) closed |= sp_streq(ci->xcm_vis_names[i], nm) && ci->xcm_vis_kinds[i] != SP_VIS_PUBLIC;
  }
  if (!reader || call_target(c, n, -1, nm, CT_TOP | CT_INCLUDED, NULL) < 0) return reader;
  return !closed && !ie_rself_has_block(nt, n);
}

/* Does only a top-level def that is no method of Object answer call n beside the classes' methods? A module included
   at the top level, or a def that reads self (desugar_top_public_object), is Object's, which any object reaches. */
static int ie_rself_top_only(Compiler *c, int n) {
  const char *nm = nt_str(c->nt, n, "name");
  if (call_target(c, n, -1, nm, CT_TOP, NULL) < 0) return 0;
  for (int si = 1; si < c->nscopes; si++) {
    const Scope *sc = &c->scopes[si];
    if (!sc->is_cmethod && sc->class_id >= 0 && sc->class_id != c->toplevel_class && sp_streq(sc->name, nm) &&
        is_object_root(c->classes[sc->class_id].name)) return 0;
  }
  return 1;
}

/* Does a class of the program keep a method of the name private or protected? respond_to? denies such a method. */
static int ie_rself_name_hidden(Compiler *c, const char *nm) {
  for (int k = 0; k < c->nclasses; k++)
    if (k != c->toplevel_class && comp_method_vis(&c->classes[k], nm) != SP_VIS_PUBLIC) return 1;
  return 0;
}

/* The self_call marker tracks receiver identity through rebinding, rather
   than private-call permission (nt_ignore_visibility).
   A call whose receiver is the block's self though no SelfNode spells it: a
   receiverless call to a name only a class method answers, or a class body's
   `self.m` / `m` the body desugar gave its class as the receiver. It rebinds
   with the block's self, so it takes a `self.` receiver before marking. */
static int ie_rself_cmethod_call(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, n) != NK_CallNode) return 0;
  int r = nt_ref(nt, n, "receiver");
  if (r >= 0) return nt_int(nt, n, "self_call", 0) &&
                     (nt_is_const_ref_kind(nt_kind(nt, r)));
  const char *nm = nt_str(nt, n, "name");
  /* (a top-level def of the name answers where the block runs on its
     maker's self: ie_rself_give_self keeps that call beside self's) */
  if (!nm || is_kernel_module_function(nm) || nt_pass_flag(nt, n, NT_PF_RSELF_MAKER)) return 0;
  for (int s = 0; s < c->nscopes; s++)
    if (c->scopes[s].name && c->scopes[s].class_id >= 0 && c->scopes[s].is_cmethod && sp_streq(c->scopes[s].name, nm)) return 1;
  /* (and a class-side alias's new name: `class << self; alias saved orig; end`) */
  for (int k = 0; k < c->nclasses; k++) {
    const ClassInfo *ci = &c->classes[k];
    for (int a = 0; a < ci->naliases; a++)
      if (ci->alias_sg && ci->alias_sg[a] && ci->alias_new[a] && sp_streq(ci->alias_new[a], nm)) return 1;
  }
  return ie_rself_reader_asked(c, n, nm);
}

/* Is the call's name a class-side reader's and no class method's? */
static int ie_rself_reader_only(Compiler *c, int n) {
  const char *nm = nt_str(c->nt, n, "name");
  int reader = 0;
  for (int k = 0; nm && k < c->nclasses; k++) reader |= comp_is_sg_reader(&c->classes[k], nm);
  for (int s = 0; reader && s < c->nscopes; s++)
    if (c->scopes[s].name && c->scopes[s].class_id >= 0 && sp_streq(c->scopes[s].name, nm)) return 0;
  return reader;
}

/* A builtin iterator's block can read the self of its surrounding
   invocation. Do not cross a call that can rebind or retain its block. */
static int ie_rself_iterator(Compiler *c, int block) {
  int n;
  const int *parents = elab_node_parents(c, &n);
  int call = block >= 0 && block < n ? parents[block] : -1;
  if (call < 0 || nt_kind(c->nt, call) != NK_CallNode) return 0;
  const char *name = nt_str(c->nt, call, "name");
  if (!iter_row_named(name) || is_eval_exec_family(name)) return 0;
  int runs = elab_block_runs(c, call);
  return runs == ELAB_BLK_NOW || (runs == ELAB_BLK_ASSUMED && !elab_program_may_take(c, name));
}
static int ie_rself_boundary(Compiler *c, int n) {
  NodeKind k = nt_kind(c->nt, n);
  return k == NK_LambdaNode || (k == NK_BlockNode && !ie_rself_iterator(c, n));
}

/* A literal created in an instance_exec block already has a bound
   receiver on an ordinary call. A bare builtin needs no alternate
   dispatch on the lexical class, whose self may have a different type. */
static int ie_rself_bound_maker(Compiler *c, int lit) {
  int count;
  const int *parents = elab_node_parents(c, &count);
  for (int n = lit; n >= 0 && n < count; ) {
    n = parents[n];
    if (n < 0 || n >= count) break;
    NodeKind k = nt_kind(c->nt, n);
    if (nt_is_class_mod_def_kind(k) || k == NK_LambdaNode) break;
    if (k != NK_BlockNode || ie_rself_iterator(c, n)) continue;
    int call = parents[n];
    return nt_kind(c->nt, call) == NK_CallNode && elab_ie_runs_block_now(c, nt_str(c->nt, call, "name"));
  }
  return 0;
}

static void ie_rself_give_self(Compiler *c, int n, int bound) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (n < 0) return;
  if (ie_rself_boundary(c, n)) return;
  int bare = nt_kind(nt, n) == NK_CallNode && nt_ref(nt, n, "receiver") < 0 && nt_str(nt, n, "name") &&
             !nt_pass_flag(nt, n, NT_PF_RSELF_MAKER) && !ie_call_stays_bare(c, n);
  /* (a builtin's name: the call as written where no binding is, which
     answers there as it did, a NameError on main among the answers) */
  int builtin = bare && !ie_rself_cmethod_call(c, n) && ie_rself_name_builtin(c, nt_str(nt, n, "name"));
  int selfish = bare && (builtin || ie_rself_name_selfish(c, nt_str(nt, n, "name")) ||
                         ie_rself_name_missing(c, nt_str(nt, n, "name")));
  /* (on main with arguments or parentheses it answers nothing as written,
     and is self's alone: main's NoMethodError where no binding is) */
  int main_only = builtin && !nt_vcall(nt, n) && self_is_main_raw(c, n) &&
                  call_target(c, n, -1, nt_str(nt, n, "name"), CT_TOP | CT_INCLUDED, NULL) < 0;
  /* A name a top-level def answers too is that def's where the block runs
     on its maker's self (`yield`, `call`), and self's where an
     instance_eval or instance_exec binds another: the call becomes
     `__rself_bound ? self.m(..) : m(..)`, the first read off the binding
     at run time (sp_ie_rself_bound). A call that holds a block of its own
     keeps the one form, self's. */
  /* A stored inner block called later has no fresh binding but its default
     self can already be the outer block's rebound self. A variable-like
     call with no maker method must ask that object even on this path. */
  int ask_self = builtin && nt_vcall(nt, n) && ie_rself_name_missing(c, nt_str(nt, n, "name"));
  if ((selfish || ie_rself_cmethod_call(c, n)) && nt_ref(nt, n, "receiver") < 0 && !ask_self &&
      !main_only && ((!bound && builtin) || call_target(c, n, -1, nt_str(nt, n, "name"), CT_TOP | CT_INCLUDED, NULL) >= 0) &&
      !ie_rself_has_block(nt, n)) {
    int base = nt->count;
    int on_self = nt_clone_subtree(nt, n), on_maker = nt_clone_subtree(nt, n);
    int pred = nt_new_node(nt, "CallNode"), st1 = nt_new_node(nt, "StatementsNode");
    int st2 = nt_new_node(nt, "StatementsNode"), els = nt_new_node(nt, "ElseNode");
    int sn = nt_new_node(nt, "SelfNode");
    /* (a builtin's name a top-level def answers too is self's where the
       bound self answers it, a String's `size`, and the def's on an object
       of the program with no method of the name, as it was: the test is
       `__rself_bound && self.respond_to?(:m)`; so is a class-side reader's.
       So is a name some class of the program has: an object of another class
       reaches the def. Where a class may hide its method, which respond_to?
       then denies, self's is called) */
    int asks = builtin || ie_rself_reader_only(c, n)
                 ? call_target(c, n, -1, nt_str(nt, n, "name"), CT_TOP | CT_INCLUDED, NULL) >= 0
                 : ie_rself_top_only(c, n) && !ie_rself_name_hidden(c, nt_str(nt, n, "name"));
    int ask[5] = { -1, -1, -1, -1, -1 };
    static const char *const ask_kinds[5] = { "AndNode", "CallNode", "SelfNode", "ArgumentsNode", "SymbolNode" };
    for (int i = 0; asks && i < 5; i++) if ((ask[i] = nt_new_node(nt, ask_kinds[i])) < 0) asks = 0;
    if (on_self >= 0 && on_maker >= 0 && pred >= 0 && st1 >= 0 && st2 >= 0 && els >= 0 && sn >= 0) {
      comp_stamp_scope_from(c, base, n);
      if (asks) {
        nt_node_set_str(nt, ask[4], "value", nt_str(nt, on_self, "name"));
        comp_sym_intern(c, nt_str(nt, on_self, "name"));
        nt_node_set_arr(nt, ask[3], "arguments", &ask[4], 1);
        nt_node_set_str(nt, ask[1], "name", "respond_to?");
        nt_node_set_ref(nt, ask[1], "receiver", ask[2]);
        nt_node_set_ref(nt, ask[1], "arguments", ask[3]);
        nt_node_set_ref(nt, ask[1], "block", -1);
        nt_node_set_ref(nt, ask[0], "left", pred);
        nt_node_set_ref(nt, ask[0], "right", ask[1]);
        for (int i = 0; i < 5; i++) nt_copy_loc(nt, ask[i], n);
      }
      if (c->node_cbody) for (int i = base; i < nt->count && i < c->node_cap; i++) c->node_cbody[i] = n < c->node_cap ? c->node_cbody[n] : -1;
      nt_node_set_str(nt, pred, "name", "__rself_bound");
      nt_pass_flag_set(nt, pred, NT_PF_RSELF_MAKER);
      nt_node_set_ref(nt, pred, "receiver", -1);
      nt_node_set_ref(nt, pred, "arguments", -1);
      nt_node_set_ref(nt, pred, "block", -1);
      nt_set_self_receiver(nt, on_self, sn);
      /* (a self that answers none raises CRuby's NameError for the bare name, emit_poly_last_default) */
      if (nt_vcall(nt, n)) nt_pass_flag_set(nt, on_self, NT_PF_RSELF_VCALL);
      nt_set_vcall(nt, on_self, 0);
      nt_pass_flag_set(nt, on_maker, NT_PF_RSELF_MAKER);
      nt_node_set_arr(nt, st1, "body", &on_self, 1);
      nt_node_set_arr(nt, st2, "body", &on_maker, 1);
      nt_node_set_ref(nt, els, "statements", st2);
      nt_node_reset_keep_loc(nt, n, "IfNode");
      nt_node_set_ref(nt, n, "predicate", asks ? ask[0] : pred);
      nt_node_set_ref(nt, n, "statements", st1);
      nt_node_set_ref(nt, n, "subsequent", els);
      int made[5] = { pred, st1, st2, els, sn };
      for (int i = 0; i < 5; i++) nt_copy_loc(nt, made[i], n);
    }
  }
  else if (selfish || ie_rself_cmethod_call(c, n)) {
    int sn = nt_new_node(nt, "SelfNode");
    if (sn >= 0) {
      comp_grow_node_arrays(c);
      c->nscope[sn] = c->nscope[n];
      if (c->node_cbody && n < c->node_cap && sn < c->node_cap) c->node_cbody[sn] = c->node_cbody[n];
      nt_set_self_receiver(nt, n, sn);
      if (nt_vcall(nt, n)) nt_pass_flag_set(nt, n, NT_PF_RSELF_VCALL);
      else if (bare && ie_rself_name_missing(c, nt_str(nt, n, "name")))
        nt_node_set_int(nt, n, "rself_missing", 1);
      nt_set_vcall(nt, n, 0);
    }
  }
  for (int i = 0, nr = nt_num_refs(nt, n); i < nr; i++) ie_rself_give_self(c, nt_ref_at(nt, n, i), bound);
  for (int i = 0, na = nt_num_arrs(nt, n); i < na; i++) {
    int m = 0; const int *ids = nt_arr_at(nt, n, i, &m);
    for (int j = 0; j < m; j++) { ie_rself_give_self(c, ids[j], bound); ids = nt_arr_at(nt, n, i, &m); }
  }
}

static int ie_new_takes_block(Compiler *c, int id, int recv);
/* Is call's block one that runs on the self of the code around it, as an
   iterator's does: no instance_eval or instance_exec, no lambda or proc
   literal, and no method of the name that takes a block, which may keep it
   for another instance_exec (ie_rself_mark_literals) */
static int ie_rself_plain_block_call(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, call, "name");
  /* (`Array.new(n) { }` runs its block at once, where no initialize or self.new of the program's takes it) */
  int r = nt_ref(nt, call, "receiver");
  if (r >= 0 && nt_kind(nt, r) == NK_ConstantReadNode && is_array_new(nt_str(nt, r, "name"), nm) &&
      ie_new_takes_block(c, call, r) <= 0) return 1;
  if (!nm || is_instance_eval_family(nm) || sp_streq(nm, "lambda") || sp_streq(nm, "proc") || sp_streq(nm, "new") ||
      sp_streq(nm, "define_method") || sp_streq(nm, "define_singleton_method") || sp_streq(nm, "method_missing") ||
      sp_streq(nm, "send") || sp_streq(nm, "__send__") || sp_streq(nm, "public_send"))
    return 0;
  if (nt_int(nt, call, "ie_runs_block", 0)) return 1;
  for (int s = 0; s < c->nscopes; s++)
    if (c->scopes[s].name && c->scopes[s].blk_param && sp_streq(c->scopes[s].name, nm)) return 0;
  return 1;
}
/* Keep the two receiver paths distinct. An iterator's ivars and missing calls can use a
   local in the enclosing body. A lambda takes the receiver when created
   and can outlive that body. 1 is a direct use and 2 an unsupported one. */
enum { IE_ITER_IVAR = 4, IE_SELF_NESTED = 8 };
enum { IE_DIRECT, IE_IN_BLOCK, IE_IN_LAMBDA, IE_IN_ITERATOR, IE_INLINE_ITERATOR };
static int ie_rself_use(Compiler *c, int n, int nested, int mark) {
  const NodeTable *nt = c->nt;
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  /* A proven inline iterator can read self and call its methods directly.
     Its ivars still follow the nested-block rewrite, including defined?. */
  int direct = nested == IE_DIRECT || nested == IE_INLINE_ITERATOR;
  /* (in a block the code around it runs, `self` is the holder's: ie_rself_nested_uses) */
  if (k == NK_SelfNode && nested == IE_IN_ITERATOR) { if (mark) nt_node_set_int((NodeTable *)nt, n, "ie_nested_self", 1); return IE_ITER_IVAR; }
  if (k == NK_SelfNode) return nested == IE_IN_LAMBDA ? IE_SELF_NESTED : direct ? 1 : 2;
  /* An ivar read or plain write is the rebound self's, through
     instance_variable_get / _set (ie_rself_ivars); so is `@x op= v`, `@x
     ||= v` or `@x &&= v`, which ie_rself_literal spells as that read and
     write first (cbi_lower_op_writes) */
  /* (a `defined?` of an ivar in a nested block asks after the ivar, which the call the rewrite makes is not) */
  if (k == NK_DefinedNode && nested) {
    int ur = ie_rself_use(c, nt_ref(nt, n, "value"), nested, mark);
    return ur & IE_ITER_IVAR ? ur | 2 : ur;
  }
  /* (a class body's block: its `@x` is the class's accessor already, and is
     written back as the ivar where the literal takes a self of its own) */
  int acc = cbi_rewritten_access(nt, n);
  if (acc >= 0) {
    int read = acc != 1;
    if (nested == IE_IN_LAMBDA) return read ? IE_SELF_NESTED : 2;
    int own = nested == IE_IN_BLOCK ? 2 : nested == IE_DIRECT ? 1 : IE_ITER_IVAR;
    if (acc == 2) return own & IE_ITER_IVAR ? own | 2 : own;
    return read ? own : own | ie_rself_use(c, nt_ref(nt, n, "arguments"), nested, mark);
  }
  if (k == NK_InstanceVariableReadNode || k == NK_InstanceVariableWriteNode || nt_is_ivar_compound_write(k)) {
    if (nested == IE_IN_LAMBDA) return k == NK_InstanceVariableReadNode ? IE_SELF_NESTED : 2;
    int own = nested == IE_IN_BLOCK ? 2 : nested == IE_DIRECT ? 1 : IE_ITER_IVAR;
    if (k != NK_InstanceVariableReadNode) return own | ie_rself_use(c, nt_ref(nt, n, "value"), nested, mark);
    return own;
  }
  if (k == NK_DefNode && nt_int(nt, n, "hook_home_def", 0)) return 0;   /* (run on the maker's self alone: desugar_hook_defs) */
  if (k == NK_SuperNode || k == NK_ForwardingSuperNode || k == NK_DefNode || k == NK_ClassNode || k == NK_ModuleNode ||
      nt_is_ivar_kind(k)) return 2;
  /* A receiverless call to a method self answers (`title`, `respond_to?(m)`)
     takes self as its receiver (ie_rself_give_self) and so dispatches on the
     rebound self, as `self.title` does. An iterator block can use this
     receiver too. A Kernel function (`raise`,
     `puts`) is dispatched globally whatever self is, so it is no use of self
     even when a class of the program defines a method of its name: give_self
     leaves it receiverless, and a body whose only such call is one of these
     would be marked as running on a runtime self yet hold no self to read. */
  /* (its arguments are classified too: a block among them may hold a use of its own) */
  int selfish = (k == NK_CallNode && nt_ref(nt, n, "receiver") < 0 && nt_str(nt, n, "name") &&
                 !ie_call_stays_bare(c, n) && ie_rself_name_selfish(c, nt_str(nt, n, "name"))) ||
                ie_rself_cmethod_call(c, n);
  /* A bare builtin in a lambda needs the same capture as explicit self,
     even when it is the only use and has a lexical fallback. */
  int builtin = (direct || nested == IE_IN_LAMBDA) && k == NK_CallNode &&
                nt_ref(nt, n, "receiver") < 0 && nt_str(nt, n, "name") &&
                !nt_pass_flag(nt, n, NT_PF_RSELF_MAKER) && ie_rself_name_builtin(c, nt_str(nt, n, "name"));
  /* An iterator reads the outer holder. A saved block captures the
     current receiver and can still be rebound when called. */
  int missing = k == NK_CallNode && nt_ref(nt, n, "receiver") < 0 &&
                (direct || nested == IE_IN_ITERATOR || nt_vcall(nt, n)) && ie_rself_name_missing(c, nt_str(nt, n, "name"));
  if (mark && missing && nested == IE_IN_ITERATOR) nt_node_set_int((NodeTable *)nt, n, "ie_nested_missing", 1);
  /* A call of a protected method on another receiver is open where self is kind_of its owner: the test is of the
     rebound self, which the call reads at run time (protected_rself_cond) */
  int prot = direct && k == NK_CallNode && nt_ref(nt, n, "receiver") >= 0 &&
             nt_kind(nt, nt_ref(nt, n, "receiver")) != NK_SelfNode && nt_str(nt, n, "name") &&
             elab_method_may_be_protected(c, nt_str(nt, n, "name"));
  /* A method of the rebound object called in an iterator's block goes through the holder too. (`binding` is the
     block's own and takes no receiver; a name a top-level def answers too asks the object first, ie_rself_nested_ask;
     one that only class methods have is not held, one that a class method has beside an object's is) */
  int held = selfish && nested == IE_IN_ITERATOR && !nt_pass_flag(nt, n, NT_PF_RSELF_MAKER) &&
             (!ie_rself_cmethod_call(c, n) || (nt_ref(nt, n, "receiver") < 0 && ie_rself_name_selfish(c, nt_str(nt, n, "name")))) &&
             !sp_streq(nt_str(nt, n, "name"), "binding");
  int held_top = held && ie_rself_top_only(c, n);
  if (held_top && (ie_rself_name_hidden(c, nt_str(nt, n, "name")) || ie_rself_has_block(nt, n))) held = 0;
  if (mark && held) nt_node_set_int((NodeTable *)nt, n, "ie_nested_call", held_top ? 2 : 1);
  int r0 = held ? IE_ITER_IVAR :
           missing && direct ? 1 : missing ? (nested == IE_IN_ITERATOR ? IE_ITER_IVAR : IE_SELF_NESTED) :
           selfish ? (direct ? 1 : 2) : builtin && nested == IE_IN_LAMBDA ? IE_SELF_NESTED : builtin || prot;
  int in = nested, r = r0;
  if (k == NK_LambdaNode)
    in = direct || nested == IE_IN_LAMBDA ? IE_IN_LAMBDA : IE_IN_BLOCK;
  else if (k == NK_BlockNode && nested == IE_DIRECT && !ie_rself_iterator(c, n)) in = IE_IN_BLOCK;
  /* (a call's block: as the call runs it, ahead of the walk below that reads it as any child) */
  int cblk = k == NK_CallNode ? nt_ref(nt, n, "block") : -1;
  /* (a selfish call's own block that a method of the name may keep is left as it was, and ie_rself_nested_uses passes
     it by too: it may be run on another self, as the block of a `describe` in a `describe` is. One that every method
     of the name only runs is an iterator's, unless something in it has no way through the holder: a call that a
     top-level def of the name takes on any self, as that `describe` is) */
  if (cblk >= 0 && nt_kind(nt, cblk) == NK_BlockNode && selfish && !nt_int(nt, n, "ie_runs_block", 0)) {
    if (mark) nt_node_set_int((NodeTable *)nt, n, "ie_rself_skipblk", 1);
  }
  else if (direct && cblk >= 0 && nt_kind(nt, cblk) == NK_BlockNode &&
           (is_method_missing_method(nt_str(nt, n, "name")) || nt_int(nt, n, "ie_kept_block", 0))) {
    /* The forwarded block is marked separately by the literal walk.
       Keep the outer self available when the inner call yields. */
    int u = ie_rself_use(c, nt_ref(nt, cblk, "body"), IE_DIRECT, 0) |
            ie_rself_use(c, nt_ref(nt, cblk, "parameters"), IE_DIRECT, 0);
    if (mark) nt_node_set_int((NodeTable *)nt, n, "ie_rself_skipblk", 1);
    if (u) r |= (u & 2) ? 2 : 1;
  }
  else if (cblk >= 0 && nt_kind(nt, cblk) == NK_BlockNode) {
    int scope = IE_IN_BLOCK;
    if (ie_rself_iterator(c, cblk)) scope = direct ? IE_INLINE_ITERATOR : nested;
    else if ((direct || nested == IE_IN_ITERATOR) && ie_rself_plain_block_call(c, n))
      scope = IE_IN_ITERATOR;
    int in_blk = ie_rself_use(c, cblk, scope, mark), left = selfish && (in_blk & 2);
    if (mark && selfish) nt_node_set_int((NodeTable *)nt, n, "ie_rself_skipblk", left);
    if (!left) r |= in_blk;
  }
  for (int i = 0, nr = nt_num_refs(nt, n); i < nr; i++) {
    int ch = nt_ref_at(nt, n, i);
    if (ch == cblk && cblk >= 0 && nt_kind(nt, cblk) == NK_BlockNode) continue;
    /* proc_binding_selves attaches the maker's self even to an iterator.
       It is captured at creation, not read by the block's statements. */
    if (k == NK_BlockNode && nested == IE_IN_ITERATOR && ch >= 0 && ch == nt_ref(nt, n, "binding_self")) {
      r |= IE_SELF_NESTED;
      continue;
    }
    r |= ie_rself_use(c, ch, in, mark);
  }
  for (int i = 0, na = nt_num_arrs(nt, n); i < na; i++) {
    int m = 0; const int *ids = nt_arr_at(nt, n, i, &m);
    for (int j = 0; j < m; j++) r |= ie_rself_use(c, ids[j], in, mark);
  }
  return r;
}

/* A receiver used for runtime dispatch stays boxed. A value read
   through an inline iterator can inherit a class forward from its
   enclosing invocation. Never reuse that read for the maker's self. */
static int ie_rself_mark(Compiler *c, NodeTable *nt, int n, int iter, int recv) {
  if (n < 0 || ie_rself_boundary(c, n)) return -1;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_SelfNode) {
    int inherited = iter && !recv;
    nt_node_set_int(nt, n, "ie_rself", inherited ? IE_RSELF_INHERITED : IE_RSELF_BOXED);
    /* A class fact made before the mark is the maker's self alone. */
    if (c->cls_fact && n < c->cls_fact_n) c->cls_fact[n] = 0;
    return inherited ? -1 : n;
  }
  if (k == NK_BlockNode) iter = 1;
  int at = -1, r = k == NK_CallNode ? nt_ref(nt, n, "receiver") : -1;
  for (int i = 0, nr = nt_num_refs(nt, n); i < nr; i++) {
    int ch = nt_ref_at(nt, n, i);
    int x = ie_rself_mark(c, nt, ch, iter, ch == r);
    if (at < 0) at = x;
  }
  for (int i = 0, na = nt_num_arrs(nt, n); i < na; i++) {
    int m = 0; const int *ids = nt_arr_at(nt, n, i, &m);
    for (int j = 0; j < m; j++) {
      int x = ie_rself_mark(c, nt, ids[j], iter, 0);
      if (at < 0) at = x;
    }
  }
  return at;
}

/* `@x` becomes `self.instance_variable_get(:@x)` and `@x = v`
   `self.instance_variable_set(:@x, v)`, in place: the ivar is the rebound
   self's when an instance_exec runs the literal, and its own scope's when it
   is called as written, as Ruby's is. */
static int ie_rself_new_self(Compiler *c, int like) {
  NodeTable *nt = (NodeTable *)c->nt;
  int sn = nt_new_node(nt, "SelfNode");
  if (sn < 0) return -1;
  comp_grow_node_arrays(c);
  c->nscope[sn] = c->nscope[like];
  if (c->node_cbody && like < c->node_cap && sn < c->node_cap) c->node_cbody[sn] = c->node_cbody[like];
  return sn;
}
static void ie_rself_ivar_call(Compiler *c, int n, int presence) {
  NodeTable *nt = (NodeTable *)c->nt;
  NodeKind k = nt_kind(nt, n);
  const char *iv = nt_str(nt, n, "name");
  if (!iv) return;
  char *name = sp_xstrdup(iv);
  int value = k == NK_InstanceVariableWriteNode ? nt_ref(nt, n, "value") : -1;
  int sn = ie_rself_new_self(c, n);
  int sym = nt_new_node(nt, "SymbolNode");
  int args = nt_new_node(nt, "ArgumentsNode");
  if (!name || sn < 0 || sym < 0 || args < 0) { free(name); return; }
  comp_grow_node_arrays(c);
  c->nscope[sym] = c->nscope[n];
  c->nscope[args] = c->nscope[n];
  nt_node_set_str(nt, sym, "value", name);
  int av[2] = { sym, value };
  nt_node_set_arr(nt, args, "arguments", av, value >= 0 ? 2 : 1);
  /* (a write may land on a class value or a builtin one, whose arms of the
     boxed set the runtime's ivar map backs: emit_class_ivar_arm) */
  if (value >= 0) c->bivar_table = 1;
  nt_node_set_type(nt, n, "CallNode");
  nt_node_set_str(nt, n, "name", presence ? "instance_variable_defined?" : value >= 0 ? "instance_variable_set" : "instance_variable_get");
  nt_node_set_ref(nt, n, "receiver", sn);
  nt_node_set_ref(nt, n, "arguments", args);
  nt_node_set_ref(nt, n, "block", -1);
  nt_set_vcall(nt, n, 0);
  /* (the ivar itself, as `@x` is: a class's own instance_variable_get or _set is not what it reaches) */
  nt_mark_builtin_call(nt, n);
  nt_node_set_int(nt, n, "ie_ivar", 1);
  free(name);
}

/* The accessors a class body's `@x` was made of, back as the ivar, in what
   ie_rself_use read of a literal: a lambda inside is a literal of its own.
   1 when there was one. */
static int ie_rself_restore_ivars(Compiler *c, int n) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_LambdaNode || nt_is_class_mod_def_kind(k)) return 0;
  int had = cbi_rewritten_access(nt, n) >= 0;
  int skip = k == NK_CallNode && nt_int(nt, n, "ie_rself_skipblk", 0) ? nt_ref(nt, n, "block") : -1;
  for (int i = 0, nr = nt_num_refs(nt, n); i < nr; i++)
    if (nt_ref_at(nt, n, i) != skip) had |= ie_rself_restore_ivars(c, nt_ref_at(nt, n, i));
  for (int i = 0, na = nt_num_arrs(nt, n); i < na; i++) {
    int m = 0; const int *ids = nt_arr_at(nt, n, i, &m);
    for (int j = 0; j < m; j++) { had |= ie_rself_restore_ivars(c, ids[j]); ids = nt_arr_at(nt, n, i, &m); }
  }
  cbi_restore_access(nt, n);
  return had;
}

static void ie_rself_ivars(Compiler *c, int n) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (n < 0) return;
  NodeKind k = nt_kind(nt, n);
  if (nt_is_block_kind(k) || nt_is_class_mod_def_kind(k)) return;
  /* Test the ivar on the captured self before rewriting its operand
     as a read: defined? of that call would answer "method". */
  int v = k == NK_DefinedNode ? cbi_defined_ivar_node(nt, n) : -1;
  if (v >= 0) {
    ie_rself_ivar_call(c, v, 1);
    int base = nt->count;
    cbi_ivar_presence_result(nt, n, v);
    comp_stamp_nodes_from(c, base, n);
    return;
  }
  for (int i = 0, nr = nt_num_refs(nt, n); i < nr; i++) ie_rself_ivars(c, nt_ref_at(nt, n, i));
  for (int i = 0, na = nt_num_arrs(nt, n); i < na; i++) {
    int m = 0; const int *ids = nt_arr_at(nt, n, i, &m);
    for (int j = 0; j < m; j++) { ie_rself_ivars(c, ids[j]); ids = nt_arr_at(nt, n, i, &m); }
  }
  if (k != NK_InstanceVariableReadNode && k != NK_InstanceVariableWriteNode) return;
  ie_rself_ivar_call(c, n, 0);
}

/* A read of the local that holds the literal's self. */
static int ie_rself_holder_read(Compiler *c, int like, const char *holder) {
  NodeTable *nt = (NodeTable *)c->nt;
  int rd = nt_new_node(nt, "LocalVariableReadNode");
  if (rd < 0) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  comp_grow_node_arrays(c);
  c->nscope[rd] = c->nscope[like];
  if (c->node_cbody) c->node_cbody[rd] = c->node_cbody[like];
  nt_copy_loc(nt, rd, like);
  nt_node_set_str(nt, rd, "name", holder);
  nt_node_set_int(nt, rd, "depth", 0);
  nt_node_set_int(nt, rd, "ie_rself_holder", 1);
  return rd;
}

/* `m(..)` in a nested block, where a class of the program and a top-level def both have m, becomes
   `holder.respond_to?(:m) ? holder.m(..) : m(..)`: an object with no method of its own reaches the def. */
static void ie_rself_nested_ask(Compiler *c, int n, const char *holder) {
  NodeTable *nt = (NodeTable *)c->nt;
  int base = nt->count;
  int own = nt_clone_subtree(nt, n), top = nt_clone_subtree(nt, n);
  int ask = nt_new_node(nt, "CallNode"), args = nt_new_node(nt, "ArgumentsNode"), sym = nt_new_node(nt, "SymbolNode");
  int st1 = nt_new_node(nt, "StatementsNode"), st2 = nt_new_node(nt, "StatementsNode"), els = nt_new_node(nt, "ElseNode");
  if (own < 0 || top < 0 || ask < 0 || args < 0 || sym < 0 || st1 < 0 || st2 < 0 || els < 0) {
    fprintf(stderr, "spinel: out of memory\n"); exit(1);
  }
  comp_stamp_scope_from(c, base, n);
  if (c->node_cbody) for (int i = base; i < nt->count && i < c->node_cap; i++) c->node_cbody[i] = c->node_cbody[n];
  const char *nm = nt_str(nt, own, "name");
  nt_node_set_str(nt, sym, "value", nm);
  comp_sym_intern(c, nm);
  nt_node_set_arr(nt, args, "arguments", &sym, 1);
  nt_node_set_str(nt, ask, "name", "respond_to?");
  nt_node_set_ref(nt, ask, "receiver", ie_rself_holder_read(c, n, holder));
  nt_node_set_ref(nt, ask, "arguments", args);
  nt_node_set_ref(nt, ask, "block", -1);
  nt_set_self_receiver(nt, own, ie_rself_holder_read(c, n, holder));
  if (nt_vcall(nt, own)) nt_pass_flag_set(nt, own, NT_PF_RSELF_VCALL);
  nt_set_vcall(nt, own, 0);
  nt_pass_flag_set(nt, top, NT_PF_RSELF_MAKER);
  nt_node_set_arr(nt, st1, "body", &own, 1);
  nt_node_set_arr(nt, st2, "body", &top, 1);
  nt_node_set_ref(nt, els, "statements", st2);
  nt_node_reset_keep_loc(nt, n, "IfNode");
  nt_node_set_ref(nt, n, "predicate", ask);
  nt_node_set_ref(nt, n, "statements", st1);
  nt_node_set_ref(nt, n, "subsequent", els);
  int made[6] = { ask, args, sym, st1, st2, els };
  for (int i = 0; i < 6; i++) nt_copy_loc(nt, made[i], n);
}

/* In a block nested in such a literal, ivars, missing calls and calls of the object's
   methods are the literal's self's, which the nested block's own self is not: they read and write it
   through local `holder`, which the literal's body sets to its self first
   (ie_rself_literal). A def, class or module inside starts a self of its
   own. */
static void ie_rself_nested_uses(Compiler *c, int n, int in_nested, const char *holder) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (n < 0) return;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_LambdaNode || nt_is_class_mod_def_kind(k)) return;
  int in = in_nested || k == NK_BlockNode;
  int skip = k == NK_CallNode && nt_int(nt, n, "ie_rself_skipblk", 0) ? nt_ref(nt, n, "block") : -1;
  for (int i = 0, nr = nt_num_refs(nt, n); i < nr; i++)
    if (nt_ref_at(nt, n, i) != skip) ie_rself_nested_uses(c, nt_ref_at(nt, n, i), in, holder);
  for (int i = 0, na = nt_num_arrs(nt, n); i < na; i++) {
    int m = 0; const int *ids = nt_arr_at(nt, n, i, &m);
    for (int j = 0; j < m; j++) { ie_rself_nested_uses(c, ids[j], in, holder); ids = nt_arr_at(nt, n, i, &m); }
  }
  if (in_nested && k == NK_CallNode && nt_ref(nt, n, "receiver") < 0 &&
      (nt_int(nt, n, "ie_nested_missing", 0) || nt_int(nt, n, "ie_nested_call", 0))) {
    if (nt_int(nt, n, "ie_nested_call", 0) == 2) { ie_rself_nested_ask(c, n, holder); return; }
    nt_set_self_receiver(nt, n, ie_rself_holder_read(c, n, holder));
    if (nt_vcall(nt, n)) nt_pass_flag_set(nt, n, NT_PF_RSELF_VCALL);
    else if (nt_int(nt, n, "ie_nested_missing", 0)) nt_node_set_int(nt, n, "rself_missing", 1);
    nt_set_vcall(nt, n, 0);
    return;
  }
  if (in_nested && k == NK_SelfNode && nt_int(nt, n, "ie_nested_self", 0)) {
    nt_node_reset_keep_loc(nt, n, "LocalVariableReadNode");
    nt_node_set_str(nt, n, "name", holder);
    nt_node_set_int(nt, n, "depth", 0);
    nt_node_set_int(nt, n, "ie_rself_holder", 1);
    return;
  }
  if (!in_nested || (k != NK_InstanceVariableReadNode && k != NK_InstanceVariableWriteNode)) return;
  const char *iv = nt_str(nt, n, "name");
  if (!iv) return;
  char *name = sp_xstrdup(iv);
  int value = k == NK_InstanceVariableWriteNode ? nt_ref(nt, n, "value") : -1;
  int rd = nt_new_node(nt, "LocalVariableReadNode");
  int sym = nt_new_node(nt, "SymbolNode");
  int args = nt_new_node(nt, "ArgumentsNode");
  if (!name || rd < 0 || sym < 0 || args < 0) { free(name); return; }
  comp_grow_node_arrays(c);
  int made[3] = { rd, sym, args };
  for (int i = 0; i < 3; i++) {
    c->nscope[made[i]] = c->nscope[n];
    if (c->node_cbody && n < c->node_cap && made[i] < c->node_cap) c->node_cbody[made[i]] = c->node_cbody[n];
    nt_copy_loc(nt, made[i], n);
  }
  nt_node_set_str(nt, rd, "name", holder);
  nt_node_set_int(nt, rd, "depth", 0);
  nt_node_set_str(nt, sym, "value", name);
  int av[2] = { sym, value };
  nt_node_set_arr(nt, args, "arguments", av, value >= 0 ? 2 : 1);
  if (value >= 0) c->bivar_table = 1;
  nt_node_set_type(nt, n, "CallNode");
  nt_node_set_str(nt, n, "name", value >= 0 ? "instance_variable_set" : "instance_variable_get");
  nt_node_set_ref(nt, n, "receiver", rd);
  nt_node_set_ref(nt, n, "arguments", args);
  nt_node_set_ref(nt, n, "block", -1);
  nt_set_vcall(nt, n, 0);
  nt_mark_builtin_call(nt, n);
  nt_node_set_int(nt, n, "ie_ivar", 1);
  free(name);
}

static void ie_map_fit(Compiler *c);
static void ie_rself_literal(Compiler *c, int lit) {
  NodeTable *nt = (NodeTable *)c->nt;
  int body = nt_ref(nt, lit, "body"), params = nt_ref(nt, lit, "parameters");
  /* (a nested block's ivar in a parameter's default runs ahead of the body, which sets the local it would read) */
  int up = ie_rself_use(c, params, 0, 1);
  if (up & IE_ITER_IVAR) up |= 2;
  int u = ie_rself_use(c, body, 0, 1) | up;
  if (body < 0 || !u) return;
  /* (a nested block's ivars go through a local the body's statements set first: a body of another shape has none) */
  if ((u & IE_ITER_IVAR) && nt_kind(nt, body) != NK_StatementsNode) u |= 2;
  nt_node_set_int(nt, body, "ie_rself_lit", u & 2 ? 2 : 1);
  if (u & 2) return;
  if (u & IE_SELF_NESTED) nt_node_set_int(nt, body, "ie_nested_receiver", 1);
  /* (an op-write as its read and write: the nodes it adds are the body's
     scope's) */
  int n0 = nt->count;
  if (ie_rself_restore_ivars(c, params) | ie_rself_restore_ivars(c, body)) nt_node_set_int(nt, body, "ie_body_ivars", 1);
  cbi_lower_op_writes(nt, params); cbi_lower_op_writes(nt, body);
  if (nt->count != n0) {
    comp_grow_node_arrays(c);
    for (int i = n0; i < nt->count; i++) {
      c->nscope[i] = c->nscope[body];
      if (c->node_cbody && i < c->node_cap && body < c->node_cap) c->node_cbody[i] = c->node_cbody[body];
    }
  }
  int bound = ie_rself_bound_maker(c, lit);
  ie_rself_give_self(c, params, bound); ie_rself_give_self(c, body, bound);
  ie_rself_ivars(c, params); ie_rself_ivars(c, body);
  if (u & IE_ITER_IVAR) {
    /* `__ie_rself_N = self` ahead of the body: its self, which the nested blocks' ivars go through */
    char holder[48];
    snprintf(holder, sizeof holder, "__ie_rself_%d", lit);
    int sn = ie_rself_new_self(c, body), w = nt_new_node(nt, "LocalVariableWriteNode");
    if (sn < 0 || w < 0) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    comp_grow_node_arrays(c);
    c->nscope[w] = c->nscope[body];
    if (c->node_cbody && body < c->node_cap && w < c->node_cap) c->node_cbody[w] = c->node_cbody[body];
    nt_copy_loc(nt, w, body);
    nt_copy_loc(nt, sn, body);
    nt_node_set_str(nt, w, "name", holder);
    nt_node_set_int(nt, w, "depth", 0);
    nt_node_set_ref(nt, w, "value", sn);
    int nb = 0; const int *old_b = nt_arr(nt, body, "body", &nb);
    int *nbv = sp_xmalloc(sizeof(int) * ((size_t)nb + 1));
    nbv[0] = w;
    for (int i = 0; i < nb; i++) nbv[i + 1] = old_b[i];
    ie_rself_nested_uses(c, body, 0, holder);
    nt_node_set_arr(nt, body, "body", nbv, nb + 1);
    free(nbv);
    scope_local_intern(comp_scope_of(c, body), holder);
  }
  int at = ie_rself_mark(c, nt, params, 0, 0), bt = ie_rself_mark(c, nt, body, 0, 0);
  /* A body that only passes self to a lambda or reads it in an iterator
     needs a separate ordinary-call fallback in its own scope. */
  if (at < 0 && bt < 0) {
    at = ie_rself_new_self(c, body);
    if (at >= 0) nt_node_set_int(nt, at, "ie_rself", IE_RSELF_BOXED);
  }
  nt_node_set_int(nt, body, "ie_rself_at", (at >= 0 ? at : bt) + 1);
  /* (build_ie_map may ask for the rewrite partway through, and then marks
     the body, the nodes added here included: the self map fits them) */
  if (c->ie_map.cls) ie_map_fit(c);
}

static int ie_new_takes_block(Compiler *c, int id, int recv) {
  const NodeTable *nt = c->nt;
  NodeKind rk = nt_kind(nt, recv);
  int ci = nt_is_const_ref_kind(rk) ? const_node_class_index(c, recv) : -1;
  if (ci < 0) return -1;
  int mi = cplan_user_new(c, id, ci);
  if (mi < 0) mi = cplan_hook_target(c, id, ci, "initialize", NULL);
  return mi >= 0 && c->scopes[mi].blk_param;
}

/* `<expr>.binding.receiver`, where <expr> is not self (`binding` alone, or
   on self, is Kernel#binding): the self the proc's block was made in. A
   Binding has no other use the compiler gives it (a local's slot is no
   name at run time), so only this chain is taken; a `binding` kept apart
   from its `.receiver` stays refused. Marks the chain's two calls and, in
   a program that has one, gives every block and lambda literal its maker's
   self (a SelfNode in the maker's scope, the literal's `binding_self`),
   which the literal stamps on the proc it builds (emit_proc_literal_here).
   A literal nested in another block makes that block take its self too,
   as a self the body reads would. */
static unsigned char *ie_live_nodes(const NodeTable *nt);
void proc_binding_selves(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int any = 0, n0 = nt->count;
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_CallNode || !nt_name_is(nt, id, SYM_RECEIVER) ||
        nt_ref(nt, id, "arguments") >= 0 || nt_ref(nt, id, "block") >= 0) continue;
    int b = nt_ref(nt, id, "receiver");
    if (b < 0 || nt_kind(nt, b) != NK_CallNode || !nt_name_is(nt, b, SYM_BINDING) ||
        nt_ref(nt, b, "arguments") >= 0 || nt_ref(nt, b, "block") >= 0) continue;
    int pr = nt_ref(nt, b, "receiver");
    if (pr < 0 || nt_kind(nt, pr) == NK_SelfNode) continue;
    nt_node_set_int(nt, id, "proc_binding_recv", 1);
    nt_node_set_int(nt, b, "proc_binding", 1);
    any = 1;
  }
  if (!any) return;
  unsigned char *live = ie_live_nodes(nt);
  for (int id = 0; id < n0; id++) {
    if (!live[id]) continue;
    NodeKind k = nt_kind(nt, id);
    int lit = k == NK_LambdaNode ? id : k == NK_CallNode ? nt_ref(nt, id, "block") : -1;
    if (lit < 0 || (nt_kind(nt, lit) != NK_LambdaNode && nt_kind(nt, lit) != NK_BlockNode) ||
        nt_ref(nt, lit, "binding_self") >= 0) continue;
    /* (the parser's block for `&:name` is Symbol#to_proc's, no block of
       the program's: its proc keeps no self, and the read raises) */
    if (nt_pass_flag(nt, lit, NT_PF_SYM_PROC_BLOCK)) continue;
    int sn = ie_rself_new_self(c, lit);
    if (sn < 0) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    nt_node_set_ref(nt, lit, "binding_self", sn);
  }
  free(live);
}

static void ie_rself_mark_literals(Compiler *c);
/* Is body, a literal's, one of the n a class value's instance_eval or
   instance_exec of `&x` may run (bodies)? */
static int ie_body_on_class_value(Compiler *c, const int *bodies, int n, int body) {
  (void)c;
  for (int i = 0; body >= 0 && i < n; i++) if (bodies[i] == body) return 1;
  return 0;
}
/* A receiverless instance_exec or instance_eval of `&x`, x a Proc no trace
   follows to its literals (a global's, a class variable's, a local no
   literal or parameter gives): self is the receiver, written out so the
   site binds it at run time as an explicit receiver's (ie_untraced_site) */
static void ie_self_recv_untraced(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int blk = nt_ref(nt, id, "block");
  if (nt_ref(nt, id, "receiver") >= 0 || !nt_name_is2(nt, id, SYM_INSTANCE_EVAL, SYM_INSTANCE_EXEC) ||
      blk < 0 || nt_kind(nt, blk) != NK_BlockArgumentNode) return;
  int x = nt_ref(nt, blk, "expression");
  NodeKind k = x >= 0 ? nt_kind(nt, x) : NK_NONE;
  if (k == NK_LocalVariableReadNode) {
    Scope *sc = comp_scope_of(c, x);
    const char *pn = nt_str(nt, x, "name");
    if (!pn || !sc || (sc->blk_param && sp_streq(sc->blk_param, pn)) || ie_block_body(c, blk) >= 0) return;
    for (int i = 0; i < sc->nparams; i++) if (sc->pnames[i] && sp_streq(sc->pnames[i], pn)) return;
    /* (a local the class body or the top level holds, which a define_method
       block reads: its value is the run's) */
  }
  else if (k != NK_GlobalVariableReadNode && k != NK_ClassVariableReadNode) return;
  int sn = nt_new_node(nt, "SelfNode");
  if (sn < 0) return;
  comp_grow_node_arrays(c);
  c->nscope[sn] = c->nscope[id];
  if (c->node_cbody && id < c->node_cap && sn < c->node_cap) c->node_cbody[sn] = c->node_cbody[id];
  nt_copy_loc(nt, sn, id);
  nt_set_self_receiver(nt, id, sn);
}

/* A builder can yield to its block or run it on self, depending on
   state kept from an earlier call. The block's self is then dynamic. */
static int ie_own_block_both_ways(Compiler *c, int id, const unsigned char *yields) {
  const NodeTable *nt = c->nt;
  if (!nt_name_is(nt, id, SYM_INSTANCE_EVAL)) return 0;
  int blk = nt_ref(nt, id, "block"), r = nt_ref(nt, id, "receiver");
  if ((r >= 0 && nt_kind(nt, r) != NK_SelfNode) || blk < 0 || nt_kind(nt, blk) != NK_BlockArgumentNode) return 0;
  int x = nt_ref(nt, blk, "expression");
  Scope *sc = comp_scope_of(c, id);
  return sc && sc->class_id >= 0 && !sc->is_cmethod && yields[sc - c->scopes] && sc->blk_param &&
         x >= 0 && nt_kind(nt, x) == NK_LocalVariableReadNode && sp_streq(sc->blk_param, nt_str(nt, x, "name"));
}

void mark_ie_rebindable_literals(Compiler *c) {
  const NodeTable *nt = c->nt;
  int any = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) ie_self_recv_untraced(c, id);
  /* A forwarded block also sets Scope.yields. Count explicit yields only. */
  unsigned char *yields = sp_xcalloc((size_t)c->nscopes + 1, 1);
  NT_FOREACH_KIND(nt, NK_YieldNode, y) yields[comp_scope_of(c, y) - c->scopes] = 1;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    if (!ie_untraced_site(c, id) && !ie_own_block_both_ways(c, id, yields)) continue;
    if (!nt_pass_flag(nt, id, NT_PF_IE_USITE)) {
      nt_pass_flag_set((NodeTable *)nt, id, NT_PF_IE_USITE);
      an_ie_usite_ver++;
    }
    any = 1;
  }
  free(yields);
  if (any) ie_rself_mark_literals(c);
}

/* The nodes the program's trees reach, by id: a step that lifts statements
   out of a container (the Kernel reopening's hoist, an included hook's
   splice) can leave the container behind, detached but still naming them.
   A walk of every node of a kind reaches it there; a walk of the tree does
   not. */
static unsigned char *ie_live_nodes(const NodeTable *nt) {
  int nr = nt_nroots(nt), nlive = 0;
  int *roots = sp_xmalloc(sizeof(int) * (size_t)(nr > 0 ? nr : 1));
  for (int i = 0; i < nr; i++) roots[i] = nt_root(nt, i);
  int *ids = nt_subtree_ids((NodeTable *)nt, roots, nr, &nlive);
  unsigned char *live = sp_xcalloc((size_t)nt->count + 1, 1);
  for (int i = 0; i < nlive; i++) if (ids[i] >= 0 && ids[i] < nt->count) live[ids[i]] = 1;
  free(roots); free(ids);
  return live;
}

/* A builtin that runs a block it is handed and keeps none of it: a block
   forwarded to one (`@body.each(&block)`) still runs on its maker's self. */
static int ie_blk_iter_name(const char *nm) {
  static const char *const names[] = { "each", "each_with_index", "each_with_object", "each_pair", "each_key",
    "each_value", "each_char", "each_byte", "each_line", "each_slice", "each_cons", "each_entry", "reverse_each",
    "map", "map!", "collect", "flat_map", "filter_map", "select", "select!", "filter", "reject", "reject!",
    "find", "detect", "find_index", "index", "any?", "all?", "none?", "one?", "count", "sum", "min_by",
    "max_by", "sort_by", "sort", "group_by", "partition", "inject", "reduce", "times", "upto", "downto", "step",
    "tap", "then", "yield_self", "take_while", "drop_while", "uniq", "zip", "delete_if", "keep_if",
    "chunk_while", "slice_when", "each_index", NULL };
  for (int i = 0; nm && names[i]; i++) if (sp_streq(nm, names[i])) return 1;
  return 0;
}
/* Is scope s a method a call of name nm may run: its own name, or an
   alias of its class (`alias keep store`) that names it? An alias has no
   scope under its own name. */
static int ie_scope_answers(const Compiler *c, int s, const char *nm) {
  const Scope *sc = &c->scopes[s];
  if (!sc->name || !nm) return 0;
  if (sp_streq(sc->name, nm)) return 1;
  if (sc->class_id < 0) return 0;
  const ClassInfo *ci = &c->classes[sc->class_id];
  for (int i = 0; i < ci->naliases; i++)
    if (ci->alias_new[i] && ci->alias_old[i] && sp_streq(ci->alias_new[i], nm) &&
        sp_streq(ci->alias_old[i], sc->name) && !!(ci->alias_sg && ci->alias_sg[i]) == !!sc->is_cmethod) return 1;
  return 0;
}
/* Does a method of the program take a block under the name: by a `&block` parameter, or by yielding to it? One that
   only yields keeps nothing of it, but for a `super` that hands it on: 0 where a method of the name may. */
static int ie_blk_user_named(Compiler *c, const char *nm) {
  int named = 0;
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *sc = &c->scopes[s];
    if ((!sc->blk_param && !sc->yields) || !ie_scope_answers(c, s, nm)) continue;
    if (!sc->blk_param && (nt_subtree_has_kind(c->nt, sc->body, NK_ForwardingSuperNode) ||
                           nt_subtree_has_kind(c->nt, sc->body, NK_SuperNode))) return 0;
    named = 1;
  }
  return named;
}
/* Do methods of the program have the name nm, of which none takes a block? One handed to a call of it goes to a
   method_missing (`guard { ready }` on a proxy, beside another class's `def guard`), or nowhere. */
static int ie_name_takes_no_block(const Compiler *c, const char *nm) {
  int named = 0;
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *sc = &c->scopes[s];
    if (!ie_scope_answers(c, s, nm)) continue;
    if (sc->blk_param || sc->yields || sc->def_node < 0 || nt_subtree_has_kind(c->nt, sc->body, NK_ForwardingSuperNode) ||
        nt_subtree_has_kind(c->nt, sc->body, NK_SuperNode)) return 0;
    named = 1;
  }
  return named;
}
/* The uses of method si's `&block` parameter in node n (parent p, its
   parent gp): 1 where it may leave as a value -- kept, returned, handed to
   a rebinding call or to a method that may keep it (esc) -- else 0. Calling
   it, asking after it and forwarding it to an iterator that only runs it
   keep it in the method. */
static int ie_blk_escapes_in(Compiler *c, int si, const char *bp, int n, int p, int gp, const unsigned char *esc) {
  const NodeTable *nt = c->nt;
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_DefNode || k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode) return 0;
  /* `super` and `super()` hand the method's block on without naming it */
  if ((k == NK_ForwardingSuperNode || k == NK_SuperNode) && nt_ref(nt, n, "block") < 0) return 1;
  if (k == NK_LocalVariableReadNode && nt_str(nt, n, "name") && sp_streq(nt_str(nt, n, "name"), bp)) {
    NodeKind pk = p >= 0 ? nt_kind(nt, p) : NK_NONE;
    if (pk == NK_BlockArgumentNode && gp >= 0 && nt_kind(nt, gp) == NK_CallNode) {
      const char *gn = nt_str(nt, gp, "name");
      if (!gn || is_instance_eval_family(gn) || sp_streq(gn, "class_eval") || sp_streq(gn, "module_eval") ||
          sp_streq(gn, "class_exec") || sp_streq(gn, "module_exec") || sp_streq(gn, "define_method") ||
          sp_streq(gn, "define_singleton_method")) return 1;
      /* `Klass.new(&b)` runs the constructor of the class the receiver
         names (ie_new_takes_block's), not every `new` or `initialize` of
         the program: an unrelated one that only runs its block said
         nothing of Klass's, and a builtin's (`Proc.new`, `Enumerator.new`)
         keeps the block. A receiver known only at run time may be any. */
      if (is_new_name(gn)) {
        int gr = nt_ref(nt, gp, "receiver");
        int ci = gr >= 0 && nt_is_const_ref_kind(nt_kind(nt, gr)) ? const_node_class_index(c, gr) : -1;
        if (ci < 0) return 1;
        int mi = cplan_user_new(c, gp, ci);
        if (mi < 0) mi = cplan_hook_target(c, gp, ci, "initialize", NULL);
        if (mi < 0) return 1;
        return c->scopes[mi].blk_param ? mi != si && esc[mi] : 0;
      }
      /* a call on self runs the method its class's chain answers, or a
         builtin when none does (`proc(&b)` beside an unrelated user
         `proc` that only runs its block) */
      int gr = nt_ref(nt, gp, "receiver");
      if (gr < 0 || nt_kind(nt, gr) == NK_SelfNode) {
        const Scope *ss = &c->scopes[si];
        int mi = ss->class_id >= 0 ? call_target(c, gp, ss->class_id, gn, ss->is_cmethod ? CT_CMETHOD : 0, NULL)
                                   : call_target(c, gp, -1, gn, CT_TOP, NULL);
        if (mi < 0) return !ie_blk_iter_name(gn);
        if (c->scopes[mi].blk_param && mi != si && esc[mi]) return 1;
        /* (self may be an instance of a subclass, whose own method of the name runs instead) */
        for (int s = 0; s < c->nscopes; s++) {
          const Scope *o = &c->scopes[s];
          if (s != si && o->blk_param && esc[s] && o->class_id >= 0 && ss->class_id >= 0 &&
              !!o->is_cmethod == !!ss->is_cmethod && o->class_id != ss->class_id &&
              is_descendant(c, o->class_id, ss->class_id) && ie_scope_answers(c, s, gn)) return 1;
        }
        return 0;
      }
      /* another receiver may run any method of the name: a user one that may
         keep the block, or a builtin that does (`Kernel.proc(&b)`) beside a
         user one that only runs it */
      for (int s = 0; s < c->nscopes; s++)
        if (s != si && c->scopes[s].blk_param && esc[s] && ie_scope_answers(c, s, gn)) return 1;
      return !ie_blk_iter_name(gn) && (builtin_method_known_any(gn) || builtin_cmethod_known_any(gn) ||
                                       !ie_blk_user_named(c, gn));
    }
    if (pk == NK_CallNode && nt_ref(nt, p, "receiver") == n) {
      const char *pn = nt_str(nt, p, "name");
      return !(pn && (sp_streq(pn, "call") || sp_streq(pn, "()") || sp_streq(pn, "yield") || sp_streq(pn, "[]") ||
                      sp_streq(pn, "arity") || sp_streq(pn, "lambda?") || sp_streq(pn, "parameters") ||
                      sp_streq(pn, "nil?") || sp_streq(pn, "!")));
    }
    if ((pk == NK_IfNode || pk == NK_UnlessNode) && nt_ref(nt, p, "predicate") == n) return 0;
    if (pk == NK_AndNode && nt_ref(nt, p, "left") == n) return 0;
    return 1;
  }
  for (int i = 0, nr = nt_num_refs(nt, n); i < nr; i++)
    if (ie_blk_escapes_in(c, si, bp, nt_ref_at(nt, n, i), n, p, esc)) return 1;
  for (int i = 0, na = nt_num_arrs(nt, n); i < na; i++) {
    int m = 0; const int *ids = nt_arr_at(nt, n, i, &m);
    for (int j = 0; j < m; j++) if (ie_blk_escapes_in(c, si, bp, ids[j], n, p, esc)) return 1;
  }
  return 0;
}
/* Per scope: may its `&block` parameter leave it (ie_blk_escapes_in), to a
   fixpoint over the methods it is forwarded to. A parameter with no name
   (`&`, forwarded where the walk does not follow it) may. The flags only
   rise, so the loop ends within nscopes rounds; a fixed round cap would
   leave the head of a long forwarding chain marked as keeping nothing. */
static unsigned char *ie_blk_escape_table(Compiler *c) {
  const NodeTable *nt = c->nt;
  unsigned char *esc = sp_xcalloc((size_t)c->nscopes + 1, 1);
  for (int more = 1; more;) {
    more = 0;
    for (int s = 0; s < c->nscopes; s++) {
      Scope *sc = &c->scopes[s];
      if (esc[s] || !sc->blk_param) continue;
      int body = sc->def_node >= 0 ? nt_ref(nt, sc->def_node, "body") : -1;
      int e = !sc->blk_param[0] || sc->def_node < 0 || ie_blk_escapes_in(c, s, sc->blk_param, body, -1, -1, esc);
      if (e) { esc[s] = 1; more = 1; }
    }
  }
  return esc;
}

/* Is call id in a block that class_eval, class_exec or instance_eval runs on a class or module named there? */
static int ie_in_named_class_block(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int count;
  const int *par = elab_node_parents(c, &count);
  for (int n = id; n >= 0 && n < count; n = par[n]) {
    if (nt_is_class_mod_def_kind(nt_kind(nt, n)) || nt_kind(nt, n) == NK_LambdaNode) return 0;
    int call = nt_kind(nt, n) == NK_BlockNode ? par[n] : -1;
    int r = call >= 0 && nt_kind(nt, call) == NK_CallNode ? nt_ref(nt, call, "receiver") : -1;
    if (r >= 0 && is_eval_exec_family(nt_str(nt, call, "name")) && class_recv_static_ci(c, r) >= 0) return 1;
  }
  return 0;
}

static void ie_rself_mark_literals(Compiler *c) {
  const NodeTable *nt = c->nt;
  if (c->an.ie_rself_done++) return;
  unsigned char *esc = ie_blk_escape_table(c);
  /* the live tree's literals only: through a detached container's
     `class_eval do ... end` (its statements now a class body's own) the
     body's ivar write became another self's reflective set */
  unsigned char *live = ie_live_nodes(nt);
  int nlive = nt->count;   /* (a rewrite below adds nodes, which live does not cover) */
  SpBitset kept_blk = {0};
  int missing = 0;
  for (int s = 0; s < c->nscopes; s++)
    if (esc[s] && is_method_missing_method(c->scopes[s].name)) { missing = 1; break; }
  /* Classify the inner calls before rewriting an enclosing literal. */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    if (!live[id]) continue;
    int blk = nt_ref(nt, id, "block"), r = nt_ref(nt, id, "receiver");
    const char *nm = nt_str(nt, id, "name");
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode || !nm) continue;
    int mm = 0, take = r < 0 && (sp_streq(nm, "lambda") || sp_streq(nm, "proc"));
    take |= r >= 0 && sp_streq(nm, "new") && nt_kind(nt, r) == NK_ConstantReadNode && nt_name_is(nt, r, SYM_PROC);
    int known = !take && r >= 0 && is_new_name(nm) ? ie_new_takes_block(c, id, r) : -1;
    if (!take && known < 0 && r >= 0 && is_instance_eval_family(nm)) {
      int sci = class_recv_static_ci(c, r);
      if (sci >= 0 && call_target(c, id, sci, nm, CT_CMETHOD, NULL) < 0) known = 0;
    }
    if (known >= 0) take = known;
    /* (a method of the name that may keep the block it is handed: one that only runs it leaves it on its maker's self) */
    for (int s = 0; s < c->nscopes && !take && known < 0; s++)
      take = c->scopes[s].blk_param && esc[s] && ie_scope_answers(c, s, sp_streq(nm, "new") ? "initialize" : nm);
    /* A call may still have its original name here, on a held receiver or
       on self (`guard { hi }` in a block a proxy's instance_eval runs).
       Mark a block that only method_missing can take before the outer
       proc turns its ivars into reads on the proc's own receiver. */
    if (missing && !take && known < 0 && !builtin_some_class_answers_ahead_of(nm, NULL) &&
        (ie_rself_name_missing(c, nm) || ie_name_takes_no_block(c, nm)) && !ie_in_named_class_block(c, id))
      take = mm = 1;
    if (take) {
      sp_bits_set(&kept_blk, blk);
      if ((r >= 0 || mm) && !is_new_name(nm) && !is_instance_eval_family(nm))
        nt_node_set_int((NodeTable *)nt, id, "ie_kept_block", 1);
    }
    else if (known < 0) nt_node_set_int((NodeTable *)nt, id, "ie_runs_block", 1);
  }
  NT_FOREACH_KIND(nt, NK_LambdaNode, l) if (l < nlive && live[l]) ie_rself_literal(c, l);
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    if (id >= nlive || !live[id]) continue;
    int blk = nt_ref(nt, id, "block");
    if (blk >= 0 && sp_bits_test(&kept_blk, blk)) ie_rself_literal(c, blk);
  }
  sp_bits_free(&kept_blk);
  free(live);
  free(esc);
}

/* Does the block of call id, whose body is body, call on its self a method the self it is written in has not, and some
   class of the program's has? */
static int ie_calls_another_self(Compiler *c, int id, int body) {
  const Scope *s = comp_scope_of(c, id);
  int own = s ? s->class_id : -1, side = s && s->is_cmethod ? CT_CMETHOD : 0;
  if (own < 0 && c->node_cbody && id < c->node_cap && c->node_cbody[id] >= 0) { own = c->node_cbody[id]; side = CT_CMETHOD; }
  const char *names[64];
  int n = ie_self_call_names(c, body, names, NULL, 0, 64);
  for (int i = 0; i < n; i++)
    if (an_scopes_named_first(c, names[i]) >= 0 && call_target(c, id, -1, names[i], CT_TOP, NULL) < 0 &&
        (own < 0 || !call_answers(c, -1, own, names[i], side, NULL))) return 1;
  return 0;
}

/* See analyze_internal.h. */
void ie_rself_mark_mm_literals(Compiler *c) {
  const NodeTable *nt = c->nt;
  int takes = 0;
  for (int s = 0; s < c->nscopes && !takes; s++)
    takes = c->scopes[s].name && c->scopes[s].blk_param && sp_streq(c->scopes[s].name, "method_missing");
  if (!takes) return;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int blk = nt_ref(nt, id, "block");
    const char *nm = nt_str(nt, id, "name");
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode || !nm || !sp_streq(nm, "method_missing") ||
        nt_int(nt, blk, "ie_rself_mm", 0)) continue;
    /* (with no site that runs a block it cannot trace, only a block the self it is written in cannot run) */
    if (!c->an.ie_rself_done && !ie_calls_another_self(c, id, nt_ref(nt, blk, "body"))) continue;
    nt_node_set_int((NodeTable *)nt, blk, "ie_rself_mm", 1);
    if (nt_ref(nt, blk, "body") >= 0 && nt_int(nt, nt_ref(nt, blk, "body"), "ie_rself_lit", 0)) continue;
    ie_rself_literal(c, blk);
  }
}

/* Grow the instance_eval/exec self map to the node table's size, the new
   entries answering "no instance_eval receiver" (-1, 0, -1), which is what a
   node of its own is until a build marks it. The node table grows after the
   build too (mid-analysis, when forwarded callables are desugared into
   synthetic blocks; at emission, for a node the emitter makes), so the
   per-node reads and writes below fit it first. */
static void ie_map_fit(Compiler *c) {
  const NodeTable *nt = c->nt;
  if (c->ie_map.cap >= nt->count) return;
  int *gc = realloc(c->ie_map.cls, sizeof(int) * (size_t)nt->count);
  unsigned char *gn = gc ? sp_xrealloc(c->ie_map.nonobj, (size_t)nt->count) : NULL;
  int *go = gn ? sp_xrealloc(c->ie_map.own, sizeof(int) * (size_t)nt->count) : NULL;
  unsigned char *gp = go ? sp_xrealloc(c->ie_map.pending, (size_t)nt->count) : NULL;
  unsigned char *gr = gp ? sp_xrealloc(c->ie_map.rb, (size_t)nt->count) : NULL;
  int *gq = gr ? sp_xrealloc(c->ie_map.prm, sizeof(int) * (size_t)nt->count) : NULL;
  int *gx = gq ? sp_xrealloc(c->ie_map.ccls, sizeof(int) * (size_t)nt->count) : NULL;
  if (!gx) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  for (int i = c->ie_map.cap; i < nt->count; i++) { gc[i] = -1; gn[i] = 0; go[i] = -1; gp[i] = 0; gr[i] = 0; gq[i] = -1; gx[i] = 0; }
  c->ie_map.ccls = gx;
  c->ie_map.prm = gq;
  c->ie_map.cls = gc;
  c->ie_map.nonobj = gn;
  c->ie_map.own = go;
  c->ie_map.pending = gp;
  c->ie_map.rb = gr;
  c->ie_map.cap = nt->count;
}

/* Flag node's subtree, short of a def, class or module, in rebound marks rb
   (of n entries). */
static void ie_rb_mark(const NodeTable *nt, unsigned char *rb, int n, int node, unsigned char flags) {
  if (node < 0 || node >= n || (rb[node] & flags) == flags) return;
  NodeKind k = nt_kind(nt, node);
  if (nt_is_scope_owner_kind(k)) return;
  rb[node] |= flags;
  for (int i = 0, nr = nt_num_refs(nt, node); i < nr; i++) ie_rb_mark(nt, rb, n, nt_ref_at(nt, node, i), flags);
  for (int i = 0, na = nt_num_arrs(nt, node); i < na; i++) {
    int m = 0; const int *ids = nt_arr_at(nt, node, i, &m);
    for (int j = 0; j < m; j++) ie_rb_mark(nt, rb, n, ids[j], flags);
  }
}
/* The rebound marks the block structure gives: each block an instance_eval /
   exec on a receiver of its own runs (ie_own_recv_block) is a ROOT, its nodes
   OWN and IN. (the block itself, so its parameters' defaults count, which run
   on the receiver too) */
static void ie_rb_scan(Compiler *c, unsigned char *rb, int n) {
  /* (only a call named instance_eval or instance_exec has such a block, so
     the walk is of those calls, by name: ie_rebound_marks scans again each
     time the table grows, which register_includes does once per method it
     copies into an includer, and a walk of every call per copy made that
     phase quadratic in the program. The marks are a union, so the order
     the calls come in does not matter.) */
  static const char *const fam[] = { "instance_eval", "instance_exec" };
  for (int f = 0; f < 2; f++)
    for (int call = an_calls_named_first(c, fam[f]); call >= 0; call = an_calls_named_next(call)) {
      if (nt_kind(c->nt, call) != NK_CallNode) continue;
      int b = ie_own_recv_block(c, call);
      if (b < 0 || b >= n) continue;
      rb[b] |= IE_RB_ROOT;
      ie_rb_mark(c->nt, rb, n, b, IE_RB_IN | IE_RB_OWN);
    }
}
/* See analyze_internal.h. */
const unsigned char *ie_rebound_marks(Compiler *c) {
  if (c->ie_map.rb_scan != c->nt->count) {
    ie_map_fit(c);
    ie_rb_scan(c, c->ie_map.rb, c->ie_map.cap);
    c->ie_map.rb_scan = c->nt->count;
    c->ie_map.rb_ver++;
  }
  return c->ie_map.rb;
}

static int ie_program_has_eval(Compiler *c) {
  static const char *const fam[] = { "instance_eval", "instance_exec" };
  for (int f = 0; f < 2; f++)
    if (an_calls_named_first(c, fam[f]) >= 0) return 1;
  for (int k = 0; k < c->nclasses; k++)
    for (int a = 0; a < c->classes[k].naliases; a++)
      if (is_instance_eval_family(c->classes[k].alias_old[a])) return 1;
  return 0;
}

static int ie_rb_stops_ccls(const unsigned char *rb_arr, int rb_n, int node) {
  return rb_arr && node >= 0 && node < rb_n && (rb_arr[node] & (IE_RB_ROOT | IE_RB_FWD));
}
static void ie_mark_ccls_tree(Compiler *c, int node, int enc, const unsigned char *rb_arr, int rb_n, int touch, int depth) {
  const NodeTable *nt = c->nt;
  if (node < 0 || node >= c->ie_map.cap || !c->ie_map.ccls || depth > 200) return;
  NodeKind k = nt_kind(nt, node);
  if (nt_is_scope_owner_kind(k)) return;
  int cur = c->ie_map.ccls[node];
  int next = (cur == 0 || cur == enc) ? enc : 1;
  if (cur != next) { c->ie_map.ccls[node] = next; c->ie_map.cls_ver++; if (touch) comp_touch_node(c, node); }
  int skip = (k == NK_CallNode && nt_name_is2(nt, node, SYM_INSTANCE_EVAL, SYM_INSTANCE_EXEC)) ? nt_ref(nt, node, "block") : -1;
  for (int i = 0, nr = nt_num_refs(nt, node); i < nr; i++) {
    int ch = nt_ref_at(nt, node, i);
    if (ch != skip && !ie_rb_stops_ccls(rb_arr, rb_n, ch))
      ie_mark_ccls_tree(c, ch, enc, rb_arr, rb_n, touch, depth + 1);
  }
  for (int i = 0, na = nt_num_arrs(nt, node); i < na; i++) {
    int n = 0; const int *ids = nt_arr_at(nt, node, i, &n);
    for (int j = 0; j < n; j++)
      if (!ie_rb_stops_ccls(rb_arr, rb_n, ids[j]))
        ie_mark_ccls_tree(c, ids[j], enc, rb_arr, rb_n, touch, depth + 1);
  }
}
static void ie_mark_ccls(Compiler *c, int body, int tc, const unsigned char *rb_arr, int rb_n, int touch) {
  if (body < 0 || body >= c->ie_map.cap || !c->ie_map.ccls) return;
  int enc = tc >= 0 ? tc + 2 : 1;
  ie_mark_ccls_tree(c, body, enc, rb_arr, rb_n, touch, 0);
  int prm = ie_body_params(c, body);
  if (prm >= 0) ie_mark_ccls_tree(c, prm, enc, rb_arr, rb_n, touch, 0);
}
static void ie_pend_ccls(int *ccls_pend, int pend_n, int body, int tc, int *has_out) {
  if (body < 0 || body >= pend_n) return;
  int enc = tc >= 0 ? tc + 2 : 1;
  int cur = ccls_pend[body];
  ccls_pend[body] = (cur == 0 || cur == enc) ? enc : 1;
  *has_out = 1;
}
/* Does a builtin value a boxed receiver can hold answer nm by reading its
   block? An Enumerable method, or one of the iterators and block readers
   the builtin names list; a name a builtin answers without a block it
   reads (Array#size, TracePoint#event) is none. */
static int ie_builtin_runs_block(const char *nm) {
  if (builtin_read_ignores_block(nm)) return 0;
  return is_tap_alias(nm) || is_block_value_dropped_iter(nm) || is_stop_walk(nm) || is_int_step(nm) ||
         is_range_member_walk(nm) || is_str_string_yield(nm) || is_scan_name(nm) || is_zip_name(nm) ||
         is_fallback_block_call(nm) || builtin_answers_ahead_of("Enumerable", nm, NULL);
}
/* Boxed-receiver call id of nm, its block literal lit run by instance_eval
   or instance_exec in some class's method of the name (ie_class_value_target):
   can it also run as written? A builtin class answers the name and yields,
   or a class of the program's does and hands its block to no instance_eval.
   The literal has two selves then, and no class is marked on it: it reads
   its self at run time (ie_rself_literal), which the instance_eval binds.
   Asked of a literal that uses self; one that does not runs the same on
   either. Once answered yes it stands, the literal being rewritten. */
static int ie_two_selves(Compiler *c, int id, const char *nm, int lit) {
  const NodeTable *nt = c->nt;
  int body = nt_ref(nt, lit, "body");
  if (body < 0) return 0;
  if (nt_int(nt, body, "ie_two_selves", 0)) return 1;
  if (is_instance_eval_family(nm) || sp_streq(nm, "new")) return 0;
  int two = ie_builtin_runs_block(nm);
  for (int side = 0; side < 2 && !two; side++) {
    int n = 0; const int *rs = comp_name_responders(c, nm, side, &n);
    int *ks = n > 0 ? sp_xmalloc(sizeof(int) * (size_t)n) : NULL;
    for (int i = 0; i < n; i++) ks[i] = rs[2 * i];
    for (int i = 0, rb = 0; i < n && !two; i++) two = ie_forward_target(c, id, ks[i], side, nm, 0, &rb) == -1;
    free(ks);
    /* (no list while the index is unfrozen: class by class) */
    for (int k = 0, rb = 0; n < 0 && k < c->nclasses && !two; k++)
      two = call_target(c, id, k, nm, side ? CT_CMETHOD : 0, NULL) >= 0 && ie_forward_target(c, id, k, side, nm, 0, &rb) == -1;
  }
  /* (a literal found to use no self is not walked again until the node
     table grows: each round asks every such call) */
  if (!two || nt_int(nt, body, "ie_no_self_at", 0) == nt->count) return 0;
  if (!ie_rself_use(c, body, 0, 0) && !ie_rself_use(c, nt_ref(nt, lit, "parameters"), 0, 0)) {
    nt_node_set_int((NodeTable *)nt, body, "ie_no_self_at", nt->count);
    return 0;
  }
  nt_node_set_int((NodeTable *)nt, body, "ie_two_selves", 1);
  if (!nt_int(nt, body, "ie_rself_lit", 0)) ie_rself_literal(c, lit);
  return 1;
}
/* Does a block nested under n use self? ie_rself_use stops at a
   receiverless call that takes self (`title { self }`) and so does not
   read that call's block. */
static int ie_rself_nested_use(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  if (n < 0) return 0;
  if (nt_is_block_kind(nt_kind(nt, n))) return ie_rself_use(c, n, IE_IN_BLOCK, 0) != 0;
  for (int i = 0, nr = nt_num_refs(nt, n); i < nr; i++) if (ie_rself_nested_use(c, nt_ref_at(nt, n, i))) return 1;
  for (int i = 0, na = nt_num_arrs(nt, n); i < na; i++) {
    int m = 0; const int *ids = nt_arr_at(nt, n, i, &m);
    for (int j = 0; j < m; j++) if (ie_rself_nested_use(c, ids[j])) return 1;
  }
  return 0;
}
/* A split call's block written in an instance method of class mk: where
   the block runs on its maker's self, that self is the method's, and the
   runtime self defaults to it. A receiverless call mk answers is then
   self's on either self, so it takes `self` as its receiver here, ahead of
   ie_rself_give_self, whose maker form calls a top-level def of the name.
   A literal that was made a runtime-self one before the split was decided
   (mark_ie_rebindable_literals, for a program with an untraced
   `o.instance_exec(&@b)`) has that maker form already, `__rself_bound ?
   self.m : m`: its maker call takes a copy of the other's self. */
static void ie_own_maker_calls(Compiler *c, int n, int mk) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (n < 0 || nt_is_block_kind(nt_kind(nt, n))) return;
  int pred = nt_kind(nt, n) == NK_IfNode ? nt_ref(nt, n, "predicate") : -1;
  if (pred >= 0 && nt_kind(nt, pred) == NK_CallNode && nt_str(nt, pred, "name") &&
      sp_streq(nt_str(nt, pred, "name"), "__rself_bound")) {
    int st = nt_ref(nt, n, "statements"), els = nt_ref(nt, n, "subsequent");
    int es = els >= 0 ? nt_ref(nt, els, "statements") : -1, ns = 0, ne = 0;
    const int *sb = st >= 0 ? nt_arr(nt, st, "body", &ns) : NULL;
    int on_self = sb && ns == 1 ? sb[0] : -1;
    const int *eb = es >= 0 ? nt_arr(nt, es, "body", &ne) : NULL;
    int on_maker = eb && ne == 1 ? eb[0] : -1;
    int sr = on_self >= 0 && nt_kind(nt, on_self) == NK_CallNode ? nt_ref(nt, on_self, "receiver") : -1;
    const char *mn = on_maker >= 0 && nt_kind(nt, on_maker) == NK_CallNode && nt_ref(nt, on_maker, "receiver") < 0 ?
                     nt_str(nt, on_maker, "name") : NULL;
    if (mn && sr >= 0 && nt_kind(nt, sr) == NK_SelfNode && call_target(c, on_maker, mk, mn, 0, NULL) >= 0) {
      int base = nt->count, sn = nt_clone_subtree(nt, sr);
      if (sn >= 0) {
        comp_stamp_scope_from(c, base, on_maker);
        if (c->node_cbody) for (int i = base; i < nt->count && i < c->node_cap; i++) c->node_cbody[i] = on_maker < c->node_cap ? c->node_cbody[on_maker] : -1;
        nt_set_self_receiver(nt, on_maker, sn);
        nt_set_vcall(nt, on_maker, 0);
      }
    }
  }
  const char *nm = nt_kind(nt, n) == NK_CallNode && nt_ref(nt, n, "receiver") < 0 ? nt_str(nt, n, "name") : NULL;
  if (nm && !nt_pass_flag(nt, n, NT_PF_RSELF_MAKER) && !ie_call_stays_bare(c, n) && call_target(c, n, mk, nm, 0, NULL) >= 0) {
    int sn = nt_new_node(nt, "SelfNode");
    if (sn >= 0) {
      comp_grow_node_arrays(c);
      c->nscope[sn] = c->nscope[n];
      if (c->node_cbody && n < c->node_cap && sn < c->node_cap) c->node_cbody[sn] = c->node_cbody[n];
      nt_set_self_receiver(nt, n, sn);
      if (nt_vcall(nt, n)) nt_pass_flag_set(nt, n, NT_PF_RSELF_VCALL);
      nt_set_vcall(nt, n, 0);
    }
  }
  for (int i = 0, nr = nt_num_refs(nt, n); i < nr; i++) ie_own_maker_calls(c, nt_ref_at(nt, n, i), mk);
  for (int i = 0, na = nt_num_arrs(nt, n); i < na; i++) {
    int m = 0; const int *ids = nt_arr_at(nt, n, i, &m);
    for (int j = 0; j < m; j++) { ie_own_maker_calls(c, ids[j], mk); ids = nt_arr_at(nt, n, i, &m); }
  }
}
/* Is call n, without a receiver, of a name that nothing in the program or the runtime has? */
int ie_call_unknown(Compiler *c, int n) {
  const char *nm = nt_str(c->nt, n, "name");
  return nm && !ie_call_stays_bare(c, n) && an_scopes_named_first(c, nm) < 0 && !is_kernel_module_function(nm) &&
         !bop_kernel_internal(nm) && !is_codegen_intrinsic_name(nm) && !ie_rself_name_selfish(c, nm) &&
         !ie_rself_name_builtin(c, nm) && !builtin_object_method_known(nm);
}
/* A split call's receiverless call of a name that nothing in the program or the runtime has raises for the self the
   block runs on, which the literal reads at run time: it takes `self` as its receiver. 1 when it gave one. */
static int ie_own_unknown_calls(Compiler *c, int n, int lit) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (n < 0 || nt_is_block_kind(nt_kind(nt, n)) || ie_rself_boundary(c, n)) return 0;
  int gave = 0;
  if (nt_kind(nt, n) == NK_CallNode && nt_ref(nt, n, "receiver") < 0 && !nt_pass_flag(nt, n, NT_PF_RSELF_MAKER) &&
      ie_call_unknown(c, n)) {
    int sn = ie_rself_new_self(c, n);
    if (sn >= 0) {
      /* (a literal marked before is not marked again: ie_rself_literal) */
      if (lit) nt_node_set_int(nt, sn, "ie_rself", IE_RSELF_BOXED);
      nt_set_self_receiver(nt, n, sn);
      if (nt_vcall(nt, n)) nt_pass_flag_set(nt, n, NT_PF_RSELF_VCALL);
      nt_set_vcall(nt, n, 0);
      gave = 1;
    }
  }
  for (int i = 0, nr = nt_num_refs(nt, n); i < nr; i++) gave |= ie_own_unknown_calls(c, nt_ref_at(nt, n, i), lit);
  for (int i = 0, na = nt_num_arrs(nt, n); i < na; i++) {
    int m = 0; const int *ids = nt_arr_at(nt, n, i, &m);
    for (int j = 0; j < m; j++) { gave |= ie_own_unknown_calls(c, ids[j], lit); ids = nt_arr_at(nt, n, i, &m); }
  }
  return gave;
}
/* A boxed receiver's `o.instance_exec(v) { }` or `o.instance_eval { }`
   where a class of the program defines the method itself and takes the
   block (cplan_ie_own_any): the call is split by class (emit_ie_own_split),
   and that class's method is handed the block as a Proc. The method may
   yield to it, which runs it on its maker's self, or hand it to the
   builtin, which runs it on the receiver, so the literal reads its self at
   run time (ie_rself_literal). A block whose self no binding reaches (a
   nested block reading self) is not split (ie_own_split 2). Decided once
   per call. */
static void ie_own_split_blocks(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int *ids = NULL, n = 0, cap = 0, own = 0;
  /* (no class of the program's has a method or an alias of the names:
     nothing to ask) */
  static const char *const runners[2] = { "instance_eval", "instance_exec" };
  for (int w = 0; w < 2 && !own; w++) (void)cplan_ie_own_cands(c, runners[w], &own);
  if (!own) return;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int blk = nt_ref(nt, id, "block"), recv = nt_ref(nt, id, "receiver");
    const char *nm = nt_str(nt, id, "name");
    if (blk < 0 || recv < 0 || !nm || nt_kind(nt, blk) != NK_BlockNode || !is_instance_eval_family(nm) ||
        nt_int(nt, id, "ie_own_split", 0)) continue;
    SP_VEC_ENSURE(ids, cap, n + 1, 8);
    ids[n++] = id;
  }
  for (int i = 0; i < n; i++) {
    int id = ids[i], blk = nt_ref(nt, id, "block"), takes = 0;
    int recv = nt_ref(nt, id, "receiver");
    TyKind rt = infer_type(c, recv);
    /* (a local that has held nil alone so far, or an Integer that may outgrow the machine's, is boxed once the types
       settle) */
    if (!cplan_ie_plain(c, id) && (rt == TY_NIL || (rt == TY_INT && g_promote_mode)) && nt_kind(nt, recv) == NK_LocalVariableReadNode) rt = TY_POLY;
    if ((rt != TY_POLY && !cplan_ie_typed_split(c, id, nt_str(nt, id, "name"), recv, rt)) ||
        !cplan_ie_own_any(c, id, &takes) || !takes) continue;
    /* (a class's method that may pass the block on yet has no parameter for
       it: not split, the splice runs for every value) */
    if (takes & 2) { nt_node_set_int(nt, id, "ie_own_split", 2); continue; }
    int u = ie_rself_use(c, nt_ref(nt, blk, "body"), 0, 0) | ie_rself_use(c, nt_ref(nt, blk, "parameters"), 0, 0);
    if (ie_rself_nested_use(c, nt_ref(nt, blk, "body")) || ie_rself_nested_use(c, nt_ref(nt, blk, "parameters"))) u |= 2;
    nt_node_set_int(nt, id, "ie_own_split", u & (2 | IE_SELF_NESTED) ? 2 : 1);
    if (u & (2 | IE_SELF_NESTED)) continue;
    nt_node_set_int(nt, blk, "ie_own_proc", 1);
    c->an.ie_own_procs = 1;
    if (!cplan_ie_plain(c, id)) {
      int lit = nt_ref(nt, blk, "body") >= 0 && nt_int(nt, nt_ref(nt, blk, "body"), "ie_rself_lit", 0);
      u |= ie_own_unknown_calls(c, nt_ref(nt, blk, "body"), lit) | ie_own_unknown_calls(c, nt_ref(nt, blk, "parameters"), lit);
    }
    if (u) {
      /* (the body and the parameters' defaults, whether or not the literal
         was made a runtime-self one earlier) */
      int ms = id < c->node_cap ? c->nscope[id] : -1;
      if (ms >= 0 && c->scopes[ms].class_id >= 0 && !c->scopes[ms].is_cmethod) {
        ie_own_maker_calls(c, nt_ref(nt, blk, "body"), c->scopes[ms].class_id);
        ie_own_maker_calls(c, nt_ref(nt, blk, "parameters"), c->scopes[ms].class_id);
      }
      if (!nt_int(nt, nt_ref(nt, blk, "body"), "ie_rself_lit", 0)) ie_rself_literal(c, blk);
    }
  }
  free(ids);
}
/* (Re)build the instance_eval/exec node→class map from current receiver types. */
void build_ie_map(Compiler *c) {
  const NodeTable *nt = c->nt;
  ie_map_fit(c);
  /* the rebound marks are read afresh, into their own table until the end
     (a walk the build asks reads the last ones, under their version): the
     structure's, then each resolved call's that hands a block to a receiver
     other than self (rb) */
  ie_rebound_marks(c);
  if (!ie_program_has_eval(c)) {
    int had = 0;
    for (int i = 0; i < c->ie_map.cap; i++) {
      if (c->ie_map.cls[i] != -1) { c->ie_map.cls[i] = -1; c->ie_map.cls_ver++; comp_touch_node(c, i); had = 1; }
      if (c->ie_map.nonobj[i]) { c->ie_map.nonobj[i] = 0; comp_touch_node(c, i); had = 1; }
      if (c->ie_map.pending[i]) { c->ie_map.pending[i] = 0; comp_touch_node(c, i); had = 1; }
      c->ie_map.own[i] = -1;
      c->ie_map.ccls[i] = 0;
      if (c->ie_map.rb[i]) { c->ie_map.rb[i] = 0; had = 1; }
    }
    if (had) c->ie_map.rb_ver++;
    return;
  }
  ie_own_split_blocks(c);
  /* (ie_own_maker_calls adds SelfNodes even when ie_rself_literal already ran) */
  ie_map_fit(c);
  /* (the parameters of each block, by its body) */
  for (int i = 0; i < c->ie_map.cap; i++) c->ie_map.prm[i] = -1;
  NT_FOREACH_KIND(nt, NK_BlockNode, bl) { int bd = nt_ref(nt, bl, "body"); if (bd >= 0 && bd < c->ie_map.cap) c->ie_map.prm[bd] = nt_ref(nt, bl, "parameters"); }
  NT_FOREACH_KIND(nt, NK_LambdaNode, bl) { int bd = nt_ref(nt, bl, "body"); if (bd >= 0 && bd < c->ie_map.cap) c->ie_map.prm[bd] = nt_ref(nt, bl, "parameters"); }
  int rb_n = c->ie_map.cap;
  unsigned char *rb_new = sp_xcalloc((size_t)rb_n, 1);
  ie_rb_scan(c, rb_new, rb_n);
  /* (each entry that changes moves its node's scope: the build runs
     inferences of its own, which read the map as it stands) */
  for (int i = 0; i < c->ie_map.cap; i++) {
    if (c->ie_map.nonobj[i]) { c->ie_map.nonobj[i] = 0; comp_touch_node(c, i); }
    if (c->ie_map.pending[i]) { c->ie_map.pending[i] = 0; comp_touch_node(c, i); }
  }
  int *pend = malloc(sizeof(int) * (size_t)nt->count);
  if (!pend) { free(rb_new); return; }
  int pend_n = nt->count;
  int *ccls_old = sp_xmalloc(sizeof(int) * (size_t)pend_n);
  int *ccls_pend = sp_xcalloc((size_t)pend_n, sizeof(int));
  int has_ccls_pend = 0;
  ie_forward_memo_reset(c);
  if (c->an_ie) c->an_ie->ief_ready = 0;
  for (int i = 0; i < nt->count; i++) {
    pend[i] = -1;
    c->ie_map.own[i] = -1;
    ccls_old[i] = c->ie_map.ccls[i];
    c->ie_map.ccls[i] = 0;
    if (c->ie_map.cls[i] != -1) { c->ie_map.cls[i] = -1; c->ie_map.cls_ver++; comp_touch_node(c, i); }
  }
  ie_param_n = 0;
  int dfr_n = 0;
  int *dfr = sp_xmalloc(sizeof(int) * 4 * (size_t)nt->count);
  int *cands = NULL, ncands = 0, ccands = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int blk = nt_ref(nt, id, "block");
    if (blk < 0) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || (!is_instance_eval_family(nm) && !ie_name_may_forward(c, nm))) continue;
    SP_VEC_ENSURE(cands, ccands, ncands + 1, 32);
    cands[ncands++] = id;
  }
  /* (the literal bodies a class value's instance_eval or instance_exec of
     `&x` may run: ie_body_on_class_value) */
  int ncl_n = 0, *ncl = sp_xmalloc(sizeof(int) * (size_t)(ncands + 1));
  for (int i = 0; i < ncands; i++) {
    int id = cands[i], blk = nt_ref(nt, id, "block"), r = nt_ref(nt, id, "receiver");
    if (r < 0 || nt_kind(nt, blk) != NK_BlockArgumentNode || !nt_name_is2(nt, id, SYM_INSTANCE_EVAL, SYM_INSTANCE_EXEC) ||
        infer_type(c, r) != TY_CLASS || (!cplan_ie_plain(c, id) && cplan_ie_recv(c, id, r, TY_CLASS) == IE_RUN_OWN)) continue;
    int b = ie_block_body(c, blk);
    if (b >= 0) ncl[ncl_n++] = b;
  }
  for (int pass = 0; pass < 2; pass++)
  for (int ci_cand = 0; ci_cand < ncands; ci_cand++) {
    int id = cands[ci_cand];
    const char *nm = nt_str(nt, id, "name");
    int blk = nt_ref(nt, id, "block");
    if (!pass && nt_kind(nt, blk) != NK_BlockArgumentNode) continue;
    int recv = nt_ref(nt, id, "receiver");
    int cls, cls_ie = -2, rb = recv >= 0 && nt_kind(nt, recv) != NK_SelfNode;
    if (nt_kind(nt, blk) == NK_BlockNode && is_instance_eval_family(nm) && ie_on_main(c, id)) continue;
    if (recv < 0) {
      /* receiverless instance_eval/exec inside an instance method: self. */
      cls = ie_implicit_self_class(c, id);
      if (cls == -1) cls = ie_fwd_resolve(c, id, ie_forward_target(c, id, ie_receiverless_self_class(c, id), 0, nm, 1, &rb), blk, &rb, &cls_ie);
      if (cls == -1 && id < c->node_cap) cls = ie_fwd_resolve(c, id, ie_forward_target(c, id, c->node_cbody[id], 1, nm, 0, &rb), blk, &rb, &cls_ie);
      if (cls == -1) {
        Scope *sc_cm = comp_scope_of(c, id);
        if (sc_cm && sc_cm->is_cmethod && sc_cm->class_id >= 0)
          cls = ie_fwd_resolve(c, id, ie_forward_target(c, id, sc_cm->class_id, 1, nm, 1, &rb), blk, &rb, &cls_ie);
      }
      if (cls == -1) continue;
    }
    else {
      TyKind rt = infer_type(c, recv);
      /* (a block that reads its self at run time keeps its mark) */
      if (!ty_is_object(rt) && !cplan_ie_plain(c, id) && nt_int(nt, id, "ie_own_split", 0) != 1 && cplan_ie_recv(c, id, recv, rt) == IE_RUN_OWN) continue;
      /* (a Proc literal a class value's instance_eval runs as well runs on
         its receiver at run time here too: an untraced site, whose literal
         no class is marked on) */
      if (ty_is_object(rt) && nt_kind(nt, blk) == NK_BlockArgumentNode && is_instance_eval_family(nm) &&
          ie_body_on_class_value(c, ncl, ncl_n, ie_block_body(c, blk))) {
        if (!pass && !nt_pass_flag(nt, id, NT_PF_IE_USITE)) { nt_pass_flag_set((NodeTable *)nt, id, NT_PF_IE_USITE); an_ie_usite_ver++; ie_rself_mark_literals(c); }
        continue;
      }
      cls = ie_recv_mark(c, id, rt);
      /* (`self.m { }` in a block the map runs on one class, its self typed boxed: that class's m forwards it) */
      if (cls == -1 && nt_kind(nt, recv) == NK_SelfNode && !ty_is_object(rt) && !is_instance_eval_family(nm) && ie_class_of(c, id) >= 0)
        cls = ie_fwd_resolve(c, id, ie_forward_target(c, id, ie_class_of(c, id), 0, nm, 1, &rb), blk, &rb, &cls_ie);
      if (cls == -1 && !ty_is_object(rt)) cls = ie_class_value_target(c, id, recv, rt, blk, &rb, &cls_ie);
      if (cls != -1 && rt == TY_POLY && nt_kind(nt, blk) == NK_BlockNode && ie_two_selves(c, id, nm, blk)) continue;
      /* (a boxed receiver no class of the program's can be -- Object.new --
         counts too: ie_poly_mark found none, or found the self rebound with
         no class it must be, -2 - id; either way its ivars can read nil.
         The mark is the nil question's alone, so it only widens.) */
      if (cls < 0 && pass && rt != TY_UNKNOWN && !ty_is_object(rt) &&
          (is_instance_eval_family(nm) || cls_ie >= -1) && nt_kind(nt, blk) == NK_BlockNode)
        mark_ie_flag(c, c->ie_map.nonobj, blk);
      /* (a receiver this round has not typed yet -- a local the round
         assigns after the build -- still runs the block on itself, never on
         the scope's self: its ivars wait for the receiver's class) */
      if (pass && rt == TY_UNKNOWN && is_instance_eval_family(nm) && nt_kind(nt, blk) == NK_BlockNode)
        mark_ie_flag(c, c->ie_map.pending, blk);
      if ((cls == -1 || cls_ie >= -1) && !pass && !nt_pass_flag(nt, id, NT_PF_IE_USITE) && ie_untraced_site(c, id)) {
        nt_pass_flag_set((NodeTable *)nt, id, NT_PF_IE_USITE); an_ie_usite_ver++;
        ie_rself_mark_literals(c);
      }
      if (cls == -1) continue;
      /* (an instance_eval or instance_exec the receiver's class writes
         itself is such a method too: its yield keeps the block's self) */
      if (ty_is_object(rt) && (!is_instance_eval_family(nm) || cplan_ie_recv(c, id, recv, rt) == IE_RUN_OWN)) {
        /* not a direct instance_eval/exec: maybe a trampoline method on `cls`? */
        if (!comp_trampoline_kind(c, call_target(c, id, cls, nm, 0, NULL))) {
          cls = ie_fwd_resolve(c, id, ie_forward_target(c, id, cls, 0, nm, 0, &rb), blk, &rb, &cls_ie);
          if (cls == -1) continue;
        }
      }
    }
    int body = ie_block_body(c, blk);
    if (body < 0 && !pass && nt_kind(nt, blk) == NK_BlockArgumentNode && is_instance_eval_family(nm)) {
      int was = ie_param_n;
      int tr = ie_param_literals(c, blk, cls);
      /* (a call site handing the parameter a value no trace follows to a
         literal, a proc read out of an Array or held in a local: the site
         is an untraced one, whose literals read their self at run time and
         which binds the receiver to the proc it is handed, so no literal
         is marked to run on cls alone) */
      if (tr == 0) {
        ie_param_n = was;
        if (!nt_pass_flag(nt, id, NT_PF_IE_USITE)) { nt_pass_flag_set((NodeTable *)nt, id, NT_PF_IE_USITE); an_ie_usite_ver++; ie_rself_mark_literals(c); }
      }
      if (tr >= 0) nt_node_set_int((NodeTable *)nt, id, "ie_param_traced", tr + 1);
      for (int i = was; rb && i < ie_param_n; i++) ie_rb_mark(nt, rb_new, rb_n, ie_param_marks[i][0], IE_RB_IN);
    }
    if (body < 0 && pass && nt_kind(nt, blk) == NK_BlockArgumentNode && is_instance_eval_family(nm)) {
      int traced[16];
      int tn = ie_trace_bodies(c, nt_ref(nt, blk, "expression"), traced, 16, 0);
      for (int t = 0; t < tn; t++) {
        int tb = traced[t];
        if (tb < 0) continue;
        /* (a class body's block that names an ivar: the class's own where
           the block is called, so it reads its self at run time) */
        if (nt_pass_flag(nt, id, NT_PF_IE_USITE) && nt_int(nt, tb, "ie_body_ivars", 0)) continue;
        pend[tb] = pend[tb] == -1 || pend[tb] == cls ? cls : -2 - id;
        mark_ie_own(c, tb, pend[tb]);
        if (cls_ie >= -1) {
          ie_pend_ccls(ccls_pend, pend_n, tb, cls_ie, &has_ccls_pend);
          ie_mark_ccls(c, tb, cls_ie, rb_new, rb_n, 1);
          mark_ie_flag(c, c->ie_map.nonobj, tb);
        }
        if (rb) {
          ie_rb_mark(nt, rb_new, rb_n, tb, IE_RB_IN);
          ie_rb_mark(nt, rb_new, rb_n, ie_body_params(c, tb), IE_RB_IN);
        }
      }
    }
    /* (a `&x` handed on to a method running it on cls: traced below) */
    if (body < 0 && pass && nt_kind(nt, blk) == NK_BlockArgumentNode && !is_instance_eval_family(nm)) {
      dfr[4 * dfr_n] = id; dfr[4 * dfr_n + 1] = cls; dfr[4 * dfr_n + 2] = rb; dfr[4 * dfr_n + 3] = cls_ie; dfr_n++;
    }
    if (body < 0) continue;
    if (cls_ie >= -1 && pass) {
      ie_pend_ccls(ccls_pend, pend_n, body, cls_ie, &has_ccls_pend);
      ie_mark_ccls(c, body, cls_ie, rb_new, rb_n, 1);
    }
    if (rb) ie_rb_mark(nt, rb_new, rb_n, nt_kind(nt, blk) == NK_BlockNode ? blk : body, IE_RB_IN);
    if (rb && !is_instance_eval_family(nm)) {
      if (nt_kind(nt, blk) == NK_BlockNode && blk < rb_n) rb_new[blk] |= IE_RB_FWD;
      else if (body >= 0 && body < rb_n) {
        rb_new[body] |= IE_RB_FWD;
        int prm = ie_body_params(c, body);
        if (prm >= 0 && prm < rb_n) rb_new[prm] |= IE_RB_FWD;
      }
    }
    if (pass) pend[body] = pend[body] == -1 || pend[body] == cls ? cls : -2 - id;
    mark_ie_own(c, body, pass ? pend[body] : cls);
  }
  /* The literals each handed-on `&x` can be, marked to run on its cls; a
     trace may read through a literal this step marked (a map in a mapped
     block), so it runs again while it marks more, four rounds at most. */
  for (int round = 0, more = dfr_n > 0; more && round < 4; round++) {
    more = 0;
    for (int d = 0; d < dfr_n; d++) {
      int id = dfr[4 * d], cls = dfr[4 * d + 1], rb = dfr[4 * d + 2], cls_ie = dfr[4 * d + 3], traced[16];
      int tn = ie_trace_bodies(c, nt_ref(nt, nt_ref(nt, id, "block"), "expression"), traced, 16, 0);
      for (int t = 0; t < tn; t++) {
        int tb = traced[t], was;
        if (tb < 0) continue;
        was = pend[tb];
        pend[tb] = pend[tb] == -1 || pend[tb] == cls ? cls : -2 - id;
        if (cls_ie >= -1) {
          ie_pend_ccls(ccls_pend, pend_n, tb, cls_ie, &has_ccls_pend);
          ie_mark_ccls(c, tb, cls_ie, rb_new, rb_n, 1);
          mark_ie_flag(c, c->ie_map.nonobj, tb);
        }
        if (rb) {
          ie_rb_mark(nt, rb_new, rb_n, tb, IE_RB_IN);
          ie_rb_mark(nt, rb_new, rb_n, ie_body_params(c, tb), IE_RB_IN);
          if (tb < rb_n) rb_new[tb] |= IE_RB_FWD;
          int prm = ie_body_params(c, tb);
          if (prm >= 0 && prm < rb_n) rb_new[prm] |= IE_RB_FWD;
        }
        if (pend[tb] == was) continue;
        more = 1;
        mark_ie_own(c, tb, pend[tb]);
      }
    }
  }
  free(cands);
  free(ncl);
  free(dfr);
  if (memcmp(rb_new, c->ie_map.rb, (size_t)rb_n)) {
    memcpy(c->ie_map.rb, rb_new, (size_t)rb_n);
    c->ie_map.rb_ver++;
  }
  free(rb_new);
  int ccls_ch = 0;
  if (has_ccls_pend) {
    int *ccls_mid = sp_xmalloc(sizeof(int) * (size_t)pend_n);
    memcpy(ccls_mid, c->ie_map.ccls, sizeof(int) * (size_t)pend_n);
    memset(c->ie_map.ccls, 0, sizeof(int) * (size_t)pend_n);
    for (int i = 0; i < pend_n; i++)
      if (ccls_pend[i]) ie_mark_ccls(c, i, ccls_pend[i] - 2, c->ie_map.rb, rb_n, 0);
    for (int i = 0; i < pend_n; i++)
      if (c->ie_map.ccls[i] != ccls_old[i] || c->ie_map.ccls[i] != ccls_mid[i]) {
        comp_touch_node(c, i);
        ccls_ch = 1;
      }
    free(ccls_mid);
  }
  else {
    for (int i = 0; i < pend_n; i++)
      if (c->ie_map.ccls[i] != ccls_old[i]) { comp_touch_node(c, i); ccls_ch = 1; }
  }
  if (ccls_ch) c->ie_map.cls_ver++;
  free(ccls_old);
  free(ccls_pend);
  for (int i = 0; i < pend_n; i++) if (pend[i] != -1) mark_ie_own(c, i, pend[i]);
  for (int i = 0; i < ie_param_n; i++) mark_ie_own(c, ie_param_marks[i][0], ie_param_marks[i][1]);
  ie_param_n = 0;
  free(pend);
}

/* The receiver class for a node inside an instance_eval/exec block, or -1. */
int ie_class_of(Compiler *c, int node) {
  /* the map is sized to nt->count per fixpoint iteration; a node
     synthesized mid-iteration (id >= cap) has no instance_eval receiver yet. */
  return (c->ie_map.cls && node >= 0 && node < c->ie_map.cap)
           ? c->ie_map.cls[node] : -1;
}

/* The class a block body's own instance_eval/exec runs it on, or -1. */
int ie_own_class_of(Compiler *c, int node) {
  return (c->ie_map.own && node >= 0 && node < c->ie_map.cap) ? c->ie_map.own[node] : -1;
}

/* Before build_ie_map has visited a literal block, use the same
   forwarding analysis to find a class-side runner. A normal yield
   leaves self unchanged, even for a method named instance_exec. */
static int ie_class_block_caller(Compiler *c, int call, int blk) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, call, "receiver");
  int own = recv < 0 || nt_kind(nt, recv) == NK_SelfNode;
  int sci = own ? ie_caller_class_value(c, call) : class_recv_static_ci(c, recv);
  const char *name = nt_str(nt, call, "name");
  if (sci < 0) return own || is_eval_exec_family(name) ? -1 : -2;
  if (is_instance_eval_family(name)) {
    MethodLookup ml = { .def_class = -1 };
    int mi = ie_class_runner_target(c, call, sci, &ml);
    if (ml.unsure) return -1;
    if (mi < 0) return sci;
  }
  int rb = 0, target = -1;
  int t = ie_forward_target(c, call, sci, 1, name, recv < 0, &rb);
  if (t == -1) return own ? sci : -2;
  ie_fwd_resolve(c, call, t, blk, &rb, &target);
  return target;
}

/* A literal can be invoked both by yield and on a known class. Keep
   its lexical caller for yield and report the other binding separately.
   Do not assign either one to the whole block in the instance_eval map. */
int ie_mixed_class_target(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int n;
  const int *par = elab_node_parents(c, &n);
  for (int at = id; at >= 0 && at < n; at = par[at]) {
    NodeKind k = nt_kind(nt, at);
    if (nt_is_class_mod_def_kind(k) || k == NK_LambdaNode) break;
    if (k != NK_BlockNode) continue;
    int call = par[at];
    if (nt_kind(nt, call) != NK_CallNode || nt_ref(nt, call, "block") != at) break;
    int recv = nt_ref(nt, call, "receiver");
    int own = recv < 0 || nt_kind(nt, recv) == NK_SelfNode;
    int cls = own ? ie_caller_class_value(c, call) : class_recv_static_ci(c, recv);
    int mi = ie_forward_method(c, call, cls, 1, nt_str(nt, call, "name"), recv < 0);
    if (mi < 0 || !c->scopes[mi].blk_param) break;
    int rb = 0, yielded = 0;
    const Scope *s = &c->scopes[mi];
    int t = ie_forward_find(c, s->body, s, cls, 0, &rb, &yielded);
    if (yielded && t <= IE_FWD_CLASS && t > IE_FWD_POLY) return ((IE_FWD_CLASS - t) >> 1) - 1;
    break;
  }
  return -1;
}

/* Protected singleton access is relative to the effective self. A
   resolved target, including an unknown class value, takes precedence. */
int ie_caller_class_value(Compiler *c, int id) {
  int target = ie_class_eval_target(c, id);
  if (target >= -1) return target;
  int icl = ie_class_of(c, id);
  /* (a block the map runs on the self of a call of its own whose class it did not tell, `instance_exec { }` with
     no receiver: that call's self, where the call is the builtin's, as the walk below reads it) */
  if (icl <= -2) {
    int call = -2 - icl, blk = call < c->nt->count && nt_kind(c->nt, call) == NK_CallNode ? nt_ref(c->nt, call, "block") : -1;
    int recv = blk >= 0 ? nt_ref(c->nt, call, "receiver") : -2;
    if (blk >= 0 && nt_kind(c->nt, blk) == NK_BlockNode && (recv < 0 || nt_kind(c->nt, recv) == NK_SelfNode) &&
        is_instance_eval_family(nt_str(c->nt, call, "name"))) {
      target = ie_class_block_caller(c, call, blk);
      if (target >= -1) return target;
    }
  }
  if (icl != -1) return -1;
  int n;
  const int *par = elab_node_parents(c, &n);
  for (int at = id; at >= 0 && at < n; at = par[at]) {
    if (nt_is_class_mod_def_kind(nt_kind(c->nt, at))) break;
    /* (an instance_eval block spliced where its call was, `(body).itself`: self there is the class the splice
       names, an unknown one where it names none) */
    if (nt_kind(c->nt, at) == NK_ParenthesesNode && nt_pass_flag(c->nt, at, NT_PF_SELF_REBOUND))
      return nt_int(c->nt, at, "self_rebound_cls", 0) - 1;
    if (nt_kind(c->nt, at) != NK_BlockNode && nt_kind(c->nt, at) != NK_LambdaNode) continue;
    int call = par[at];
    /* Creating a Proc does not invoke its block. For a single-use &pr,
       the rebound map below identifies the call that supplies self. */
    if (nt_kind(c->nt, call) == NK_CallNode && nt_ref(c->nt, call, "block") == at && !is_proc_create(c, call)) {
      target = ie_class_block_caller(c, call, at);
      if (target >= -1) return target;
    }
    if (at >= c->ie_map.cap || !(c->ie_map.rb[at] & IE_RB_ROOT)) continue;
    /* A proc passed by & has a different lexical parent. */
    static const char *const names[] = { "instance_eval", "instance_exec" };
    for (int f = 0; f < 2; f++)
      for (int v = an_calls_named_first(c, names[f]); v >= 0; v = an_calls_named_next(v))
        if (nt_kind(c->nt, v) == NK_CallNode && ie_own_recv_block(c, v) == at) {
          target = ie_class_block_caller(c, v, at);
          if (target >= -1) return target;
        }
  }
  const Scope *cm;
  return cplan_site_self_class(c, id, &cm);
}

int ie_class_eval_target(Compiler *c, int body) {
  if (!c->ie_map.ccls || body < 0 || body >= c->ie_map.cap || !c->ie_map.ccls[body]) return -2;
  return c->ie_map.ccls[body] - 2;
}

static int *ie_body_snapshot(Compiler *c, int body, int cls) {
  int n = c->nt->count;
  /* a node made since the build (the emitter's) has no entry yet: fit the map
     rather than decline, or the body keeps the analysis's self class */
  if (body < 0 || !c->ie_map.cls) return NULL;
  ie_map_fit(c);
  if (c->ie_map.cls[body] == cls && !c->ie_map.poly_else) return NULL;
  int *snap = sp_xmalloc(sizeof(int) * (2 * (size_t)n + 1));
  snap[0] = n;
  for (int i = 0; i < n; i++) { snap[1 + i] = (int)comp_ntype_settled(c, i); snap[1 + n + i] = c->ie_map.cls[i]; }
  mark_ie_subtree(c, body, cls);
  mark_ie_subtree(c, ie_body_params(c, body), cls);
  return snap;
}

/* The boxed fallback sees nil for this receiver's missing ivars. An
   ordinary value splice only changes self, including in its defaults. */
IeBody ie_body_retype(Compiler *c, int body, int cls, int fallback) {
  IeBody state = { NULL, c->ie_map.poly_else };
  if (fallback) {
    c->ie_map.poly_else = -1 - cls;
    infer_memo_boundary();
  }
  state.snapshot = ie_body_snapshot(c, body, cls);
  if (state.snapshot && (cls >= 0 || fallback)) {
    infer_subtree(c, body);
    if (cls >= 0) infer_subtree(c, ie_body_params(c, body));
  }
  return state;
}

void ie_body_restore(Compiler *c, IeBody state) {
  if (state.poly_else != c->ie_map.poly_else) {
    c->ie_map.poly_else = state.poly_else;
    infer_memo_boundary();
  }
  int *snap = state.snapshot;
  if (!snap) return;
  int n = snap[0];
  for (int i = 0; i < n; i++) {
    /* (a node past the arrays was kept as unset and has no slot to put back) */
    if (comp_node_in(c, i)) comp_set_ntype(c, i, (TyKind)snap[1 + i]);
    if (c->ie_map.cls[i] != snap[1 + n + i]) { c->ie_map.cls[i] = snap[1 + n + i]; c->ie_map.cls_ver++; comp_touch_node(c, i); }
  }
  free(snap);
}

int ie_poly_classes_at(Compiler *c, int node, int *out, int max) {
  int v = ie_class_of(c, node);
  if (v >= -1) return 0;
  int call = -2 - v;
  if (c->ie_map.poly_else == call + 1) return 0;
  int blk = nt_ref(c->nt, call, "block");
  return ie_poly_self_classes(c, call, nt_str(c->nt, call, "name"), nt_ref(c->nt, blk, "body"), out, max, NULL);
}

/* Whether `self` at node is top-level self, the main object (#4926): no
   enclosing class and no instance_eval/exec receiver rebinding it. */
int self_is_main(Compiler *c, int node) {
  return !nt_int(c->nt, node, "ie_rself", 0) && self_is_main_raw(c, node);
}
int self_is_main_raw(Compiler *c, int node) {
  /* (a split on self names main itself: desugar_bare_main_split) */
  if (nt_int(c->nt, node, "main_self", 0)) return 1;
  if (sclass_self_target(c, node) >= 0) return 0;
  Scope *s = comp_scope_of(c, node);
  return s && s->class_id < 0 && an_ie_class_id < 0 && ie_class_of(c, node) == -1 &&
         self_class_body(c, node) < 0;
}

/* The class whose body `self` at node sits in -- a statement of a class or
   module body (or a block there), outside any def and not rebound by an
   instance_eval/exec -- where `self` is that class object: cgi/escape.rb's
   `target = defined?(CGI::EscapeExt) && ... ? CGI::EscapeExt : self` in the
   body of CGI::Escape. -1 elsewhere (a method, top level, a rebound self). */
int self_class_body(Compiler *c, int node) {
  Scope *s = comp_scope_of(c, node);
  if (!s || s->class_id >= 0) return -1;
  if (!c->node_cbody || node < 0 || node >= c->node_cap || c->node_cbody[node] < 0) return -1;
  if (an_ie_class_id >= 0 || ie_class_of(c, node) != -1 || ie_rebound_node(c, node) ||
      ie_nonobj_node(c, node) || ie_pending_node(c, node)) return -1;
  return c->node_cbody[node];
}

/* The target class of `self` inside a `class << X` body (marked with
   NT_PF_SCLASS_VALUE by desugar_singleton_body_self). For a static constant
   target (`class << K` or `class << M::D`), resolves the enclosing singleton
   node's expression directly so it works inside methods as well as class and
   top-level bodies; for `class << self`, falls back to self_class_body. */
int sclass_self_target(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (node < 0 || !nt_pass_flag(nt, node, NT_PF_SCLASS_VALUE)) return -1;
  const int *par = comp_parent_map(c);
  if (par) {
    for (int p = par[node], hops = 0; p >= 0 && hops < nt->count; p = par[p], hops++) {
      NodeKind k = nt_kind(nt, p);
      if (k == NK_SingletonClassNode) {
        int sexpr = nt_ref(nt, p, "expression");
        if (sexpr >= 0 && nt_is_static_const_ref(nt, sexpr))
          return const_node_class_index(c, sexpr);
        break;
      }
      if (k == NK_DefNode || class_def_opens_frame(nt, p)) return -1;
    }
  }
  return self_class_body(c, node);
}

/* A receiver-less private / protected / public / module_function in a class
   or module body (private and public also at top level), bare or naming its methods by Symbol or String literals,
   `def`s or one Array of Symbols. Its value is nil bare (VIS_DECL_NIL), the
   argument for one Symbol or the name for one def (VIS_DECL_SYM), the
   argument for one String as given (VIS_DECL_STR: `private "m"` answers
   "m"), and the Array of those otherwise (VIS_DECL_ARRAY). private_class_method / public_class_method naming
   Symbols, Strings or `def self.m`s answer the class itself (VIS_DECL_SELF). 0 when
   `id` is not one of these. A method body's word counts where the record
   reads the class self is there (elab_body_word): vis_decl_class, the
   class a class body's or a body's word acts on, -1 for none. A sent
   word, `send(:private, :m)`, is the word (vis_word_call); one on another
   receiver, `K.send(:private, :m)` or `K.private_class_method :m`, is
   none: the plan answers a word placed outside its class's body wrong
   where a method body reads it before and after it (as it does a class
   body's word: a gap of the placed words). */
int vis_decl_class(Compiler *c, int id) {
  int cls = self_class_body(c, id);
  if (cls < 0 && !elab_body_word(c, id, &cls)) cls = -1;
  return cls;
}
int vis_decl_call(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int skip = 0, rv = id >= 0 ? nt_ref(nt, id, "receiver") : -1;
  const char *nm = id >= 0 ? vis_word_call(nt, id, &skip) : NULL;
  if (!nm || (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode) || nt_ref(nt, id, "block") >= 0) return 0;
  int cm = class_method_vis_of_name(nm) != 0, vis = visibility_of_name(nm);
  /* (top-level code, and blocks outside any def, where self is lexically
     main, answers private and public alone: the other three are
     NoMethodError on main. In a top-level def self is the receiver, which
     self_is_main does not tell apart. A method body's word on the class
     self is there, as the record reads it, answers as a class body's.) */
  if (vis_decl_class(c, id) < 0) {
    Scope *ms = comp_scope_of(c, id);
    if (!(ms && ms->def_node < 0 && self_is_main(c, id) && (vis == BVIS_PRIVATE || vis == BVIS_PUBLIC))) return 0;
  }
  int an; const int *av = nt_call_args(nt, id, &an);
  if (av) av += skip, an -= skip;
  if (an == 0) return cm || skip ? 0 : VIS_DECL_NIL;
  /* (a class-method word's names may be Strings too: its value is the class, whatever names it takes) */
  if (an == 1 && nt_kind(nt, av[0]) == NK_ArrayNode) {
    int en = 0; const int *ev = nt_arr(nt, av[0], "elements", &en);
    for (int i = 0; i < en; i++)
      if (nt_kind(nt, ev[i]) != NK_SymbolNode && !(cm && nt_kind(nt, ev[i]) == NK_StringNode)) return 0;
    return cm ? VIS_DECL_SELF : VIS_DECL_ARRAY;
  }
  if (an == 1 && !cm && attr_decl_call(c, av[0])) return VIS_DECL_ARRAY;
  for (int i = 0; i < an; i++) {
    NodeKind k = nt_kind(nt, av[i]);
    if (nt_is_str_or_sym_kind(k)) continue;
    if (k == NK_DefNode && (nt_ref(nt, av[i], "receiver") >= 0) == cm) continue;
    if (!cm && dm_decl_call(c, av[i])) continue;
    return 0;
  }
  return cm ? VIS_DECL_SELF : an == 1 ? (nt_kind(nt, av[0]) == NK_StringNode ? VIS_DECL_STR : VIS_DECL_SYM) : VIS_DECL_ARRAY;
}

/* A receiver-less attr_reader / attr_writer / attr_accessor / attr in a class
   body whose names are all Symbol literals: its value is the Array of the
   method names it defines. 1 when `id` is one. */
int attr_decl_call(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0 || nt_kind(nt, id) != NK_CallNode || nt_ref(nt, id, "receiver") >= 0) return 0;
  if (nt_ref(nt, id, "block") >= 0) return 0;
  /* (the program's own class method runs there: nothing is declared) */
  if (nt_int(nt, id, "attr_own_call", 0)) return 0;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || (!sp_streq(nm, "attr_reader") && !sp_streq(nm, "attr_writer") &&
              !sp_streq(nm, "attr_accessor") && !sp_streq(nm, "attr")))
    return 0;
  int an; const int *av = nt_call_args(nt, id, &an);
  if (an < 1) return 0;
  for (int i = 0; i < an; i++) {
    if (nt_kind(nt, av[i]) != NK_SymbolNode) return 0;
  }
  return self_class_body(c, id) >= 0;
}

/* A registered define_method call whose value is read (e.g.
   `c && define_method(:m) { }`, `x = define_method(:m) { }`): returns
   the defined method's name, or NULL. */
const char *dm_decl_call(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0 || nt_kind(nt, id) != NK_CallNode) return NULL;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || !is_define_method_name(nm)) return NULL;
  if (nt_int(nt, id, "define_method_name", 0) || nt_str(nt, id, "dm_name")) return NULL;
  if (c->ie_map.cls && id < c->ie_map.cap && c->ie_map.cls[id] != -1) return NULL;
  int si = elab_def_scope_of(c, id);
  if (si <= 0 || cplan_main_singleton_call(c, id) || call_target(c, id, -1, nm, CT_TOP, NULL) >= 0) return NULL;
  int recv = nt_ref(nt, id, "receiver");
  if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) return NULL;
  int an = 0; const int *av = nt_call_args(nt, id, &an);
  if (an < 1) return NULL;
  const char *mname = an_literal_name(nt, av[0]);
  if (!mname) return NULL;
  /* (a user override on the enclosing class runs instead, matching
     emit_invocation_stmt) */
  int cls = self_class_body(c, id);
  const Scope *sc = cls < 0 ? comp_scope_of(c, id) : NULL;
  if (recv >= 0 && (c->scopes[si].class_id < 0 || (cls < 0 && !(sc && sc->is_cmethod)))) return NULL;
  int dcls = cls >= 0 ? cls : (sc ? sc->class_id : -1);
  int is_inst = cls < 0 && sc && !sc->is_cmethod;
  if (dcls >= 0 && call_target(c, id, dcls, "define_method", is_inst ? CT_METHODS : CT_CMETHOD, NULL) >= 0) return NULL;
  if (dcls >= 0 && sc && sc->is_cmethod) {
    int nd = 0; const int *ds = comp_descendants(c, dcls, &nd);
    for (int i = 0; i < nd; i++)
      if (call_target(c, id, ds[i], "define_method", CT_CMETHOD, NULL) >= 0) return NULL;
  }
  return mname;
}

/* Register an ivar first assigned inside an instance_exec/instance_eval block on
   the block's receiver class. register_locals only interns ivar writes whose
   enclosing scope is a class body or method; an ivar written solely inside a
   lifted iexec block has no such scope, so without this it gets no struct slot
   (and any read of it fails to resolve). Runs in the fixpoint right after
   build_ie_map; returns 1 when it adds a new slot so the fixpoint re-runs and
   infers the new ivar's type from its assignment. */
int register_ie_block_ivars(Compiler *c) {
  const NodeTable *nt = c->nt;
  if (!c->ie_map.cls) return 0;
  int changed = 0;
  for (int id = 0; id < nt->count; id++) {
    int cls = c->ie_map.cls[id];
    if (cls < 0) continue;
    const char *ty = nt_type(nt, id);
    NodeKind k = nt_kind(nt, id);
    if (!ty) continue;
    if (k != NK_InstanceVariableWriteNode &&
        k != NK_InstanceVariableOperatorWriteNode &&
        k != NK_InstanceVariableOrWriteNode &&
        k != NK_InstanceVariableAndWriteNode) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm) continue;
    ClassInfo *ci = &c->classes[cls];
    int iv = comp_ivar_index(ci, nm);
    if (iv < 0) { iv = comp_ivar_intern(ci, nm, IVS_INST); changed = 1; }
    /* Type the slot from the assignment value. The general ivar-write inference
       keys on the write's enclosing scope class_id, which for a lifted iexec
       block is the toplevel/method, not the receiver -- so it never types this
       slot. An ivar written only inside iexec blocks has no competing writer, so
       widening it here from the value type is safe. */
    int v = nt_ref(nt, id, "value");
    if (v >= 0 && !class_ivar_pinned(ci, nm)) {  /* --rbs seed pins are authoritative */
      TyKind vt = infer_type(c, v);
      if (vt != TY_UNKNOWN && vt != TY_NIL) {
        TyKind cur = ci->ivar_types[iv];
        TyKind nu = (cur == TY_UNKNOWN) ? vt : ty_unify(cur, vt);
        if (nu != cur) { ivar_set_type(ci, iv, nu); changed = 1; }
      }
    }
  }
  return changed;
}
