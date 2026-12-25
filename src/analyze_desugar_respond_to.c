/* analyze_desugar_respond_to.c -- lower respond_to? and its respond_to_missing? probes. */
#include "analyze_internal.h"
#include "call_plan.h"
#include "builtin_names.h"
#include "method_table_check.h"

/* the first argument of a `respond_to?` call names the method at run time:
   not a literal and not a splat */
static int rto_runtime_name(const NodeTable *nt, int id) {
  int args = nt_ref(nt, id, "arguments"); if (args < 0) return 0;
  int argc = 0; const int *argv = nt_arr(nt, args, "arguments", &argc);
  if (argc < 1 || !argv) return 0;
  NodeKind k0 = nt_kind(nt, argv[0]);
  return k0 != NK_SymbolNode && k0 != NK_StringNode && k0 != NK_SplatNode;
}

/* a class of CID's line (an ancestor, CID itself or a subclass) undefs a
   method: the `self.` check does not see an undef, so the arms answer */
static int rto_undef_in_line(Compiler *c, int cid) {
  for (int k = 0; k < c->nclasses; k++) {
    if (c->classes[k].nundefs == 0) continue;
    for (int a = k; a >= 0; a = c->classes[a].parent) if (a == cid) return 1;
    for (int a = cid; a >= 0; a = c->classes[a].parent) if (a == k) return 1;
  }
  return 0;
}

/* `recv.respond_to?(name)` with a NAME known only at run time (`respond_to?(
   args.first)` in activesupport's Object#try): the answer is decided at the
   dispatch, over the same closed set of names a runtime send resolves over,
   one synthesized `recv.respond_to?(:m)` arm per candidate for the literal
   fold to answer against the receiver's class (a boxed receiver's arms are
   its own runtime test). The arm ids are stashed under "dyn_rto_arms" and
   codegen emits `name == :m1 ? arm1 : ... : false`. A receiverless call in a
   class's instance method becomes the `self.` form, whose run-time check
   covers every method of the class; elsewhere (a module, a class method, a
   class body) it stays receiverless and the fold resolves it against the
   enclosing class. A name in none of the arms answers false -- the set is the
   program's literals and definitions, so a builtin method named only at run
   time is the shape it does not cover. Before this a user object raised
   NoMethodError for respond_to? itself and the receiverless form was
   refused. */
/* Can a respond_to? the program defines answer call id, a respond_to? on
   self (receiverless or `self.`)? Self is an instance of a class whose
   chain has one: the enclosing class, a class below it, or for a module's
   method a class whose instances answer the method's name; main where
   Object's chain has one; a class object where the class or a class below
   it has one on its class side. */
/* Does the program give Object, Kernel or a module they include a respond_to?? Every object answers through it. */
static int rto_object_side_answers(Compiler *c, int id) {
  static const int roots[] = { CORE_OBJECT, CORE_KERNEL, -1 };
  for (int u = 0; roots[u] >= 0; u++) {
    int r = comp_core_class(c, roots[u]);
    if (r >= 0 && call_target(c, id, r, RESPOND_TO_NAME, CT_METHODS, NULL) >= 0) return 1;
  }
  return 0;
}
static int rto_user_answers_self(Compiler *c, int id, int any_user) {
  if (!any_user) return 0;
  Scope *es = comp_scope_of(c, id);
  if (!es) return 1;
  /* a block run by instance_eval or instance_exec has the receiver's class for self: the program's respond_to? of
     that class, a class it inherits from or one below it answers, and so does Object's */
  int iec = ie_class_of(c, id);
  if (iec >= 0) {
    if (rto_object_side_answers(c, id)) return 1;
    for (int k = 0; k < c->nclasses; k++)
      if ((k == iec || is_descendant(c, k, iec) || is_descendant(c, iec, k)) &&
          call_target(c, id, k, RESPOND_TO_NAME, CT_METHODS, NULL) >= 0) return 1;
    return 0;
  }
  /* self is the class itself in a class method and in a class body: a class is an Object, so the instance chain of
     Object answers, and so does a respond_to? the class, a superclass or a subclass (whose own it may be) defines on
     the class side */
  int body = self_class_body(c, id), cls = body >= 0 ? body : es->class_id;
  if (body < 0 && (es->class_id < 0 || self_is_main(c, id))) return rto_object_side_answers(c, id);
  if (es->is_cmethod || body >= 0) {
    if (rto_object_side_answers(c, id)) return 1;
    for (int k = 0; k < c->nclasses; k++)
      if ((k == cls || is_descendant(c, k, cls) || is_descendant(c, cls, k)) &&
          call_target(c, id, k, RESPOND_TO_NAME, CT_CMETHOD, NULL) >= 0) return 1;
    return 0;
  }
  int module = comp_class_is_module(c, &c->classes[es->class_id]);
  for (int k = 0; k < c->nclasses; k++) {
    if (call_target(c, id, k, RESPOND_TO_NAME, CT_METHODS, NULL) < 0) continue;
    if (k == es->class_id || is_descendant(c, k, es->class_id)) return 1;
    if (module && es->name && call_target(c, id, k, es->name, CT_METHODS, NULL) >= 0) return 1;
  }
  return 0;
}
static int rtm_may_reach(Compiler *c, int cid, int k);
/* Beside a respond_to? of the program's own: may the self of respond_to? call id reach a respond_to_missing? the
   program defines? desugar_respond_to_missing rewrites such a call to ask it (rtm_or marks the rewritten call);
   until it has, the call is left as written. */
static int rto_missing_may_reach(Compiler *c, int id) {
  Scope *es = comp_scope_of(c, id);
  int cid = es && es->class_id >= 0 && !self_is_main(c, id) ? es->class_id : comp_core_class(c, CORE_OBJECT);
  for (int s = an_scopes_named_first(c, RESPOND_TO_MISSING_NAME); s >= 0;
       s = an_scopes_named_next(c, RESPOND_TO_MISSING_NAME, s)) {
    const Scope *sc = &c->scopes[s];
    if (sc->def_node < 0 || sc->is_cmethod) continue;
    if (sc->class_id < 0 || rtm_may_reach(c, cid, sc->class_id)) return 1;
  }
  return 0;
}
/* Is respond_to? call id on self left as written beside a respond_to? of the program's own? */
static int rto_left_as_written(Compiler *c, int id, int any_user) {
  if (rto_user_answers_self(c, id, any_user)) return 1;
  if (!any_user) return 0;
  /* (a splat argument: the lowered call takes one name and one include_all) */
  int argc = 0; const int *argv = nt_call_args(c->nt, id, &argc);
  for (int i = 0; argv && i < argc; i++) if (nt_kind(c->nt, argv[i]) == NK_SplatNode) return 1;
  return !nt_int(c->nt, id, "rtm_or", 0) && rto_missing_may_reach(c, id);
}
int desugar_dynamic_respond_to(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count;
  int changed = 0;
  static const char *const calls_of[] = { "respond_to?", NULL };
  int *calls, ncalls = an_calls_named_any(c, calls_of, n0, &calls);
  if (ncalls == 0) { free(calls); return 0; }
  /* a user-defined respond_to? resolves normally on its own class's
     instances, whose calls are left as written; the others lower (one
     such definition used to leave every receiverless call in the program
     unrouted) */
  int any_user = 0;
  for (int s = 0; s < c->nscopes && !any_user; s++) { const char *sn = c->scopes[s].name;
    if (sn && sp_streq(sn, "respond_to?")) any_user = 1; }
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    if (nt_kind(nt, id) != NK_CallNode || nt_ref(nt, id, "receiver") >= 0) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !sp_streq(nm, "respond_to?") || nt_int(nt, id, "dyn_arm", 0)) continue;
    if (rto_left_as_written(c, id, any_user)) continue;
    /* in a `def self.m` and in a class or module body self is the class: a
       name the run gives is asked of that class value, as `K.respond_to?(n)`
       is (the Class and Module surface, `new` among it, answers too) */
    int cls_self = rto_runtime_name(nt, id) && (an_in_def_self(c, id) || self_class_body(c, id) >= 0);
    if (cls_self) ;
    else if (!self_is_main(c, id)) {
      Scope *es = comp_scope_of(c, id);
      if (!es || es->class_id < 0 || es->is_cmethod || ie_class_of(c, id) != -1) continue;
      if (comp_class_is_module(c, &c->classes[es->class_id])) continue;
      if (rto_undef_in_line(c, es->class_id)) continue;
      if (!rto_runtime_name(nt, id)) continue;
    }
    int sn = nt_new_node(nt, "SelfNode");
    if (sn < 0) continue;
    comp_grow_node_arrays(c);
    c->nscope[sn] = c->nscope[id];
    if (cls_self) c->node_cbody[sn] = c->node_cbody[id];   /* a class body's self is its class */
    nt_set_self_receiver(nt, id, sn);
    changed = 1;
  }
  int any = 0;
  for (int q = 0; q < ncalls && !any; q++) {
    int id = calls[q];
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !sp_streq(nm, "respond_to?")) continue;
    if (nt_int(nt, id, "dyn_arm", 0)) continue;
    { int dn = 0; nt_arr(nt, id, "dyn_rto_arms", &dn); if (dn > 0) continue; }
    if (nt_ref(nt, id, "receiver") >= 0) continue;
    if (!rto_runtime_name(nt, id) || rto_left_as_written(c, id, any_user)) continue;
    any = 1;
  }
  if (!any) { free(calls); return changed; }
  int ncand = 0;
  char **cand = dsend_candidates(c, &ncand);
  if (ncand == 0) { free(cand); free(calls); return changed; }
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !sp_streq(nm, "respond_to?")) continue;
    if (nt_int(nt, id, "dyn_arm", 0)) continue;
    { int dn = 0; nt_arr(nt, id, "dyn_rto_arms", &dn); if (dn > 0) continue; }
    int recv = nt_ref(nt, id, "receiver");
    /* an explicit receiver takes the runtime name check at the call (the
       name is type-checked and matched against the receiver's methods);
       the receiverless form has no such emission, so it lowers here */
    if (recv >= 0) continue;
    int args = nt_ref(nt, id, "arguments");
    if (args < 0) continue;
    int argc = 0; const int *argv = nt_arr(nt, args, "arguments", &argc);
    if (argc < 1 || argc > 2 || !argv) continue;
    if (!rto_runtime_name(nt, id) || rto_left_as_written(c, id, any_user)) continue;
    int extra = argc == 2 ? argv[1] : -1;                    /* include_all */
    int base = nt->count;
    int *arms = (int *)malloc(sizeof(int) * (size_t)ncand);
    if (!arms) break;
    int narm = 0;
    for (int k = 0; k < ncand; k++) {
      int sym = nt_new_node(nt, "SymbolNode"); if (sym < 0) break;
      nt_node_set_str(nt, sym, "value", cand[k]);
      int na = nt_new_node(nt, "ArgumentsNode"); if (na < 0) break;
      int aa[2]; aa[0] = sym; int nn = 1;
      if (extra >= 0) aa[nn++] = extra;
      nt_node_set_arr(nt, na, "arguments", aa, nn);
      int call = nt_new_node(nt, "CallNode"); if (call < 0) break;
      nt_node_set_ref(nt, call, "receiver", recv);
      nt_node_set_str(nt, call, "name", "respond_to?");
      nt_set_ignore_visibility(nt, call, nt_ignore_visibility(nt, id));
      nt_node_set_int(nt, call, "dyn_arm", 1);
      nt_node_set_ref(nt, call, "arguments", na);
      nt_node_set_ref(nt, call, "block", -1);
      comp_sym_intern(c, cand[k]);           /* the dispatch key, see desugar_dynamic_send */
      arms[narm++] = call;
    }
    nt_node_set_arr(nt, id, "dyn_rto_arms", arms, narm);
    free(arms);
    comp_stamp_scope_from(c, base, id);
    changed = 1;
  }
  for (int k = 0; k < ncand; k++) free(cand[k]);
  free(cand);
  free(calls);
  return changed;
}

/* `recv.respond_to?(:m)` where the program defines respond_to_missing?:
   CRuby's Object#respond_to? answers true for a method it finds and else
   returns respond_to_missing?(:m, include_all) as a true or false. The
   method-table answer (the fold and its arms) never asked the program's
   respond_to_missing?, so `R.new.respond_to?(:dyn)` printed false. The call
   becomes
     (t = recv; t.respond_to?(:m, ia) || (t.respond_to_missing?(:m, ia ? true : false) ? true : false))
   on a temp, the second call visibility-blind as CRuby's own call is (a
   private respond_to_missing? answers too). A builtin value reaches
   Kernel's respond_to_missing? row (false) unless the program reopens a
   root. Left alone: a call that may run where a respond_to_missing? is not
   defined (rtm_live_at), a call that may run a respond_to? of the program's
   own (its own answer, whose super is Object's), a safe-navigation
   call, and a splat or block argument. */
/* Does the program give some class a respond_to? of its own, by def or
   define_method (a scope named so) or by alias? Its calls answer through
   that method, which takes the include_all argument itself. */
static int program_own_respond_to(Compiler *c) {
  if (an_scopes_named_first(c, RESPOND_TO_NAME) >= 0) return 1;
  for (int k = 0; k < c->nclasses; k++) {
    const char *al = comp_resolve_alias(c, k, RESPOND_TO_NAME);
    if (al && !is_respond_to_name(al)) return 1;
  }
  return 0;
}
/* v as it is where reading it runs nothing (a literal, a frozen String
   included, self: a literal
   receiver keeps its own reading, a temp would widen an Integer under
   --int-overflow=promote), else held in
   temp tname of id's scope (*wr the write) */
static int rtm_hold(Compiler *c, NodeTable *nt, int id, int v, const char *tname, int *wr) {
  NodeKind k = nt_kind(nt, v);
  *wr = -1;
  if (k == NK_TrueNode || k == NK_FalseNode || k == NK_NilNode || k == NK_SelfNode ||
      k == NK_IntegerNode || k == NK_FloatNode || k == NK_SymbolNode || k == NK_StringNode) return 0;
  *wr = an_temp_node(nt, comp_scope_of(c, id), tname, v);
  return 1;
}
static int rtm_read(Compiler *c, NodeTable *nt, int id, int lit, const char *tname, int temp) {
  return temp ? an_temp_node(nt, comp_scope_of(c, id), tname, -1) : nt_clone_subtree(nt, lit);
}
static int rtm_bool_of(NodeTable *nt, int pred) {
  int t = nt_new_node(nt, "TrueNode"), f = nt_new_node(nt, "FalseNode");
  int ys = nt_new_node(nt, "StatementsNode"), ns = nt_new_node(nt, "StatementsNode");
  int el = nt_new_node(nt, "ElseNode"), ifn = nt_new_node(nt, "IfNode");
  if (t < 0 || f < 0 || ys < 0 || ns < 0 || el < 0 || ifn < 0) return -1;
  nt_node_set_arr(nt, ys, "body", &t, 1);
  nt_node_set_arr(nt, ns, "body", &f, 1);
  nt_node_set_ref(nt, el, "statements", ns);
  nt_node_set_ref(nt, ifn, "predicate", pred);
  nt_node_set_ref(nt, ifn, "statements", ys);
  nt_node_set_ref(nt, ifn, "subsequent", el);
  return ifn;
}
/* May a call whose receiver is an instance of class cid (-1: any value)
   reach a respond_to_missing? of class or module k: is k on the chain of
   cid or of a class under it, as the call plan's by-name lookup records it? */
static int rtm_may_reach(Compiler *c, int cid, int k) {
  if (cid < 0) return 1;
  int hit = 0;
  mtab_enter(c);   /* (the candidate owner of respond_to_missing? over cid and the classes under it: it asks every class by design, no call's question) */
  for (int j = 0; j < c->nclasses && !hit; j++) {
    if (j != cid && !is_descendant(c, j, cid)) continue;
    MethodLookup lookup = { .def_class = -1 };
    hit = call_target(c, -1, j, RESPOND_TO_MISSING_NAME, CT_METHODS, &lookup) >= 0 && lookup.def_class == k;
  }
  mtab_leave(c);
  return hit;
}
/* May a call at p run on an instance of class k or of a class under it? A
   module's holders are not followed: 1. */
static int rtm_holders_live(Compiler *c, int k, LoadPoint p) {
  if (comp_class_is_module(c, &c->classes[k])) return 1;
  for (int j = 0; j < c->nclasses; j++)
    if ((j == k || is_descendant(c, j, k)) && elab_class_live_at(c, j, 0, p)) return 1;
  return 0;
}
/* Is call id's receiver a class object: typed a class value, or self (or
   no receiver) in a class method or a class body? */
static int rtm_class_side(Compiler *c, int id, int recv) {
  if (recv >= 0 && nt_kind(c->nt, recv) != NK_SelfNode) return infer_type(c, recv) == TY_CLASS;
  Scope *es = comp_scope_of(c, id);
  if (!es) return 1;
  if (es->def_node >= 0) return es->is_cmethod;
  return c->node_cbody && id < c->node_cap && c->node_cbody[id] >= 0;
}
/* May an exception value (TY_EXCEPTION, a rescued one) be an instance of
   class k, or of a class k is mixed into? An exception class of the
   program's, a reopened builtin exception or core class, or a module. */
static int rtm_exc_may_reach(Compiler *c, int k) {
  const ClassInfo *ci = &c->classes[k];
  return comp_class_is_module(c, ci) || ci->core_slot >= 0 || class_has_exc_name(c, k) || class_is_exc_subclass(c, k);
}
/* Is every version of class k's respond_to_missing? on its chain a def, one at least a def a method body makes
   (LrDef.body: a class_eval's block in a method, say), and none of a body the walk does not place? A body's version
   has no load point, so the window over a call answers any version (ELAB_SPAN_ANY); the rewritten call dispatches
   through the version entry, whose cells tell which def has run, and whose else arm, before any has, is Kernel's
   false, as for a held def (cond_lone). A def at a point on the chain (a subclass's own, in its body) has its cell
   in the entry too. */
static int rtm_body_versions_only(Compiler *c, int k) {
  ElabVersion vs[16];
  int n = elab_chain_versions(c, k, 0, RESPOND_TO_MISSING_NAME, vs, 16), body = 0;
  if (n < 1) return 0;
  for (int i = 0; i < n; i++) {
    if (!vs[i].v || vs[i].v->kind != LR_DEF || vs[i].v->unplaced) return 0;
    body |= vs[i].v->body != 0;
  }
  return body;
}
/* Does every respond_to_missing? the program defines that call id may
   reach stand where it runs: its def applied whenever its body runs (not
   under a run-time condition), and the version live at the call's point,
   or every version over the window it may run in one of the program's
   (none absent)? Not yet defined there is fine while no object it answers
   for can exist yet (a class opened later). A call ahead of the def (`p
   r.respond_to?(:x); class R; def respond_to_missing?`) leaves the call to
   the method-table answer, as before, and so does a def under a condition,
   unless it is a lone one the record holds (cond_lone): the call asks its
   entry, which tests the def's cell where the call runs and answers
   Kernel's false when the def did not; so do defs that method bodies
   make alone (rtm_body_versions_only), and any versions of a name a call
   may meet ahead of its def (elab_method_late), whose entry has a cell
   for each. A version entry is no def of the
   program's, and is asked of none. So do
   a class object's call (a class's own `def self.respond_to_missing?` is
   not asked), a top-level def and an extend's. One on an object's
   singleton (`def o.respond_to_missing?`, not an extend's copy) is asked:
   it answers once a def on the object has run, as the object's other
   methods do. */
static int rtm_live_at(Compiler *c, int id, int *hook, int *guard) {
  int recv = nt_ref(c->nt, id, "receiver");
  /* (a Method wrapper's call, `o.method(:respond_to?)`'s, runs after the capture that made the Method: what is
     defined there is, where the wrapper's own def, placed ahead of the program, says nothing) */
  Scope *ws = comp_scope_of(c, id);
  int site = ws && ws->def_node >= 0 && nt_str(c->nt, ws->def_node, "bam_sym") ? (int)nt_int(c->nt, ws->def_node, "bam_site", 0) - 1 : -1;
  int at = site >= 0 && site < c->nt->count ? site : id;
  if (rtm_class_side(c, id, recv)) return 0;
  int cid = -1, exc = 0, exc_reach = 0;
  if (recv >= 0 && nt_kind(c->nt, recv) != NK_SelfNode) {
    TyKind rt = infer_type(c, recv);
    if (ty_is_object(rt)) cid = ty_object_class(rt);
    exc = rt == TY_EXCEPTION;
  }
  else {
    Scope *es = comp_scope_of(c, id);
    if (es && es->class_id >= 0) cid = es->class_id;
  }
  int candidate = -1, cell = 0;
  for (int s = an_scopes_named_first(c, RESPOND_TO_MISSING_NAME); s >= 0;
       s = an_scopes_named_next(c, RESPOND_TO_MISSING_NAME, s)) {
    const Scope *sc = &c->scopes[s];
    if (sc->def_node < 0 || sc->is_cmethod || sc->entry) continue;   /* (a class's own: asked of no instance; a version entry is no def of the program's) */
    int held = nt_int(c->nt, sc->def_node, "cond_lone", 0);   /* (a held def's entry tests its cell where the call runs, and its else arm is Kernel's false) */
    if (sc->class_id < 0 || (!held && !elab_def_applied(c, sc->def_node))) return 0;
    if (exc && !rtm_exc_may_reach(c, sc->class_id)) continue;
    exc_reach = 1;
    /* The per-class table can end before Object's reopening. */
    if (sc->class_id != comp_core_class(c, CORE_OBJECT) && !rtm_may_reach(c, cid, sc->class_id)) continue;
    /* Only a unique target can guard the whole probe. A held definition
       or a dispatch among several hooks tests its own entries. */
    candidate = !held && candidate == -1 ? s : -2;
    ElabMeet m; const LrDef *out[8];
    elab_call_meet(c, at, sc->class_id, RESPOND_TO_MISSING_NAME, 0, 0, &m, out, 8);
    if (m.at == ELAB_YES && m.d) continue;
    if (m.at == ELAB_NO && !rtm_holders_live(c, sc->class_id, elab_point_of(c, at))) continue;
    if (m.at != ELAB_UNKNOWN || m.win != ELAB_YES) return 0;
    /* (an object's own, or an extend's copy on an object, which answers Kernel's false where the extend has not run:
       the copy's guard, codegen) */
    if (held || c->classes[sc->class_id].is_singleton_of) continue;
    if (m.n == ELAB_SPAN_ANY && rtm_body_versions_only(c, sc->class_id)) continue;
    int late = m.n == ELAB_SPAN_ANY && elab_method_late(c, RESPOND_TO_MISSING_NAME);
    /* (one def whose place on the chain the record cannot order, in a module first opened under a condition, say: its
       cell tells whether it has run, below) */
    /* (not where an object's extend put the def in its singleton class: the module's cell does not tell whether the
       extend ran) */
    int by_extend = c->classes[sc->class_id].is_singleton_of && sc->origin_module_ci > 0;
    if (late || (m.n == ELAB_SPAN_ANY && cid >= 0 && !by_extend)) { cell |= late ? 2 : 1; continue; }
    if (m.n < 1 || m.n > 8) return 0;
    for (int i = 0; i < m.n; i++) if (!out[i]) {
      /* (none made yet: the late entry's else arm is Kernel's false, elab_method_late) */
      if (elab_method_late(c, RESPOND_TO_MISSING_NAME)) continue;
      /* A call can straddle the installation of one placed definition.
         The version cell distinguishes it from the absent arm. */
      if (cid < 0 || m.n != 2 || !out[1 - i] || out[1 - i]->node != sc->def_node) return 0;
      *guard = 1;
    }
  }
  /* (the cell, also of a def the record puts before the call; where all are late ones, only if there is one) */
  if (cell && (candidate < 0 || cid < 0)) { if (cell & 1) return 0; }
  else if (cell) *guard = cell & 1 ? 2 : 3;
  /* (Exception's own respond_to_missing? returns false: with no def an
     exception may reach, respond_to? is the method table's answer) */
  if (*guard) *hook = candidate;
  return !exc || exc_reach;
}
/* May respond_to? on class k itself run one of the program's: a class method on k's chain, wherever it is defined, or
   one of Class, Module or Object, which every class has? */
static int rtm_class_has_respond_to(Compiler *c, int id, int k) {
  static const int roots[] = { CORE_CLASS, CORE_CLASS_REOPEN, CORE_MODULE };
  MethodLookup ml = { .def_class = -1 };
  if (call_target(c, id, k, RESPOND_TO_NAME, CT_CMETHOD, &ml) >= 0 || ml.unsure ||
      call_target(c, -1, k, RESPOND_TO_NAME, CT_CMETHOD, NULL) >= 0 || rto_object_side_answers(c, id)) return 1;
  for (int i = 0; i < 3; i++) {
    int r = comp_core_class(c, roots[i]);
    if (r >= 0 && call_target(c, id, r, RESPOND_TO_NAME, CT_METHODS, NULL) >= 0) return 1;
  }
  return call_target(c, id, -1, RESPOND_TO_NAME, CT_TOP, NULL) >= 0;
}
/* Is call id's receiver written as a constant naming a class of the program whose class side has a
   respond_to_missing? of the program's own (`def self.respond_to_missing?`, one in a `class << self`, an extended
   module's)? CRuby's respond_to? on the class asks it. One whose body may not run where the call does (a `class Class`
   under a run-time condition) sets guard: the rewritten call tests its version cell. */
static int rtm_class_own(Compiler *c, int id, int *hook, int *guard) {
  int recv = nt_ref(c->nt, id, "receiver");
  if (recv < 0 || !nt_is_const_ref_kind(nt_kind(c->nt, recv))) return 0;
  int k = const_node_class_index(c, recv);
  MethodLookup ml = { .def_class = -1 };
  int mi = -1;
  if (k < 0 || k >= c->nclasses || c->classes[k].is_native_class || c->classes[k].core_slot >= 0) {
    /* (a builtin class or module, `Integer`, `Comparable`: its reopening's own, then the first of the program's
       instance methods of Class, Module, Object, Kernel and BasicObject its class object's chain meets) */
    const char *rn = nt_str(c->nt, recv, "name");
    int core = rn ? builtin_core_class_slot(rn) : -1;
    if (core < 0 || (k >= c->nclasses || (k >= 0 && c->classes[k].is_native_class))) return 0;
    int is_mod = is_builtin_module_name(rn);
    if (k >= 0) mi = call_target(c, id, k, RESPOND_TO_MISSING_NAME, CT_CMETHOD, &ml);
    if (ml.unsure) return 0;
    static const int owners[] = { CORE_CLASS_REOPEN, CORE_CLASS, CORE_MODULE, CORE_OBJECT, CORE_KERNEL, CORE_BASIC_OBJECT };
    for (int i = 0; i < 6 && mi < 0; i++) {
      if (is_mod && (owners[i] == CORE_CLASS || owners[i] == CORE_CLASS_REOPEN)) continue;
      int ok = comp_core_class(c, owners[i]);
      if (ok >= 0) mi = call_target(c, id, ok, RESPOND_TO_MISSING_NAME, CT_OWN, &ml);
      if (ml.unsure) return 0;
    }
    /* (only where every def of the program's there is applied whenever its body runs: the call on a builtin class
       value binds the first directly, past the cells of any) */
    int sure = mi >= 0 && !c->scopes[mi].entry;
    for (int s = an_scopes_named_first(c, RESPOND_TO_MISSING_NAME); sure && s >= 0; s = an_scopes_named_next(c, RESPOND_TO_MISSING_NAME, s)) {
      const Scope *sc = &c->scopes[s];
      int own = 0;
      for (int i = 0; i < 6 && sc->class_id >= 0; i++)
        own |= !(is_mod && (owners[i] == CORE_CLASS || owners[i] == CORE_CLASS_REOPEN)) && sc->class_id == comp_core_class(c, owners[i]);
      if (own && !sc->is_cmethod && (sc->entry || sc->def_node < 0 || nt_int(c->nt, sc->def_node, "cond_lone", 0) ||
                                     !elab_def_applied(c, sc->def_node))) sure = 0;
    }
    if (mi >= 0 && !sure) return 0;
  }
  else {
    mi = call_target(c, id, k, RESPOND_TO_MISSING_NAME, CT_CMETHOD, &ml);
    /* Class-side method tables stop before the instance-method tail.
       A definition there can still answer for the class object. */
    if (mi >= 0 || ml.unsure) k = -1;
  }
  if (k >= 0) {
    const LrDef *v = NULL;
    int o = elab_method_at(c, k, RESPOND_TO_MISSING_NAME, 1, elab_point_of(c, id), &v);
    if (o == ELAB_YES && v && v->kind == LR_DEF && v->scope > 0) mi = v->scope;
  }
  /* (a version entry, of a held def's history: it tests the cells where the call runs, and its else arm is Kernel's
     false, ver_named_kind) */
  if (mi >= 0 && !ml.unsure && c->scopes[mi].entry) {
    *hook = -1;
    return 1;
  }
  int d = mi >= 0 && !ml.unsure ? c->scopes[mi].def_node : -1;
  /* (a held def, cond_lone, is asked through its entry, which tests its cell where the call runs and answers Kernel's
     false when the def did not run, as rtm_live_at's; one whose body may not run where the call does, its cell) */
  if (d < 0 || nt_int(c->nt, d, "cond_dispatch", 0)) return 0;
  if (!nt_int(c->nt, d, "cond_lone", 0) && !elab_def_applied(c, d)) *guard = 1;
  *hook = mi;
  return 1;
}
/* Is call id's receiver a class value, whose class only the run knows (a parameter, say), with a class of the program
   it may hold whose class side has a respond_to_missing? of its own? The rewritten call dispatches by the class, and
   one with no such hook answers Kernel's false. Left to the method table: a hook under a run-time condition, one the
   call may meet before its def has run, and a program where Object's side has one, which every class answers. */
static int rtm_class_value(Compiler *c, int id) {
  static const int roots[] = { CORE_CLASS, CORE_CLASS_REOPEN, CORE_MODULE, CORE_OBJECT, CORE_KERNEL, CORE_BASIC_OBJECT };
  int recv = nt_ref(c->nt, id, "receiver"), any = 0, n = 0;
  if (recv < 0 || nt_kind(c->nt, recv) == NK_SelfNode || nt_is_const_ref_kind(nt_kind(c->nt, recv)) ||
      infer_type(c, recv) != TY_CLASS) return 0;
  for (int i = 0; i < 6; i++) {
    int r = comp_core_class(c, roots[i]);
    if (r >= 0 && call_target(c, id, r, RESPOND_TO_MISSING_NAME, CT_METHODS, NULL) >= 0) return 0;
  }
  if (call_target(c, id, -1, RESPOND_TO_MISSING_NAME, CT_TOP, NULL) >= 0) return 0;
  const PolyCand *cands = comp_cmethod_candidates(c, RESPOND_TO_MISSING_NAME, &n);
  for (int q = 0; q < n; q++) {
    int k = cands[q].cls;
    if (!comp_cv_arm_class(c, k)) continue;
    MethodLookup ml = { .def_class = -1 };
    int mi = call_target(c, id, k, RESPOND_TO_MISSING_NAME, CT_CMETHOD, &ml);
    if (mi < 0 && !ml.unsure) continue;
    int d = mi >= 0 && !ml.unsure && !c->scopes[mi].entry ? c->scopes[mi].def_node : -1;
    if (d < 0 || nt_int(c->nt, d, "cond_lone", 0) || nt_int(c->nt, d, "cond_dispatch", 0) || !elab_def_applied(c, d)) return 0;
    ElabMeet m; const LrDef *out[1];
    elab_call_meet(c, id, k, RESPOND_TO_MISSING_NAME, 1, 0, &m, out, 1);
    if (!(m.at == ELAB_YES && m.d) && !(m.at == ELAB_UNKNOWN && m.win == ELAB_YES && m.n == 1 && out[0]) &&
        !elab_cmethod_before_call(c, id, k, RESPOND_TO_MISSING_NAME)) return 0;
    any = 1;
  }
  return any;
}
/* The classes of the program whose class side has a respond_to? of its own, into out[0..RTM_OWN): a call on one runs
   that method as written, and asks no respond_to_missing? after it (rtm_own_first). One call id cannot meet is left
   out. How many; -1 where there are more, or where the call may meet the class before its respond_to? is made. */
enum { RTM_OWN = 8 };
static int rtm_own_classes(Compiler *c, int id, int *out) {
  int n = 0;
  for (int k = 0; k < c->nclasses; k++) {
    MethodLookup ml = { .def_class = -1 };
    int mi = call_target(c, id, k, RESPOND_TO_NAME, CT_CMETHOD, &ml);
    if (mi < 0 || elab_class_after_call(c, id, k)) continue;
    if (n == RTM_OWN || ml.unsure || c->scopes[mi].entry || !c->classes[k].name || c->classes[k].core_slot >= 0 ||
        !elab_cmethod_before_call(c, id, k, RESPOND_TO_NAME)) return -1;
    out[n++] = k;
  }
  return n;
}
/* `call`, the call as written, where the receiver (a copy of it, recv) is one of the classes ks, else `ask` */
static int rtm_own_first(Compiler *c, NodeTable *nt, int recv, const int *ks, int n, int call, int ask) {
  int any = -1;
  for (int i = 0; i < n; i++) {
    int kc = ast_const_read(nt, c->classes[ks[i]].name);
    comp_node_set_class(c, kc, ks[i]);
    int same = ast_call_args(nt, nt_clone_subtree(nt, recv), "equal?", &kc, 1);
    nt_mark_builtin_call(nt, same);
    if (any >= 0) {
      int orn = nt_new_node(nt, "OrNode");
      nt_node_set_ref(nt, orn, "left", any);
      nt_node_set_ref(nt, orn, "right", same);
      same = orn;
    }
    any = same;
  }
  int ifn = nt_new_node(nt, "IfNode"), el = nt_new_node(nt, "ElseNode");
  nt_node_set_ref(nt, ifn, "predicate", any);
  nt_node_set_ref(nt, ifn, "statements", ast_stmts(nt, &call, 1));
  nt_node_set_ref(nt, el, "statements", ast_stmts(nt, &ask, 1));
  nt_node_set_ref(nt, ifn, "subsequent", el);
  return ifn;
}
/* Beside a respond_to? of the program's own: may respond_to? call id run one? A call on self asks
   rto_user_answers_self. A receiver typed as an instance of class k runs one where k's chain or the chain of a
   class below k has one. A receiver of another kind (a class) may. A boxed value runs one only where its class
   has one: the rewrite asks that one first (the call it keeps), and its respond_to_missing? half answers false
   for a class whose chain defines none, so a boxed receiver stays rewritable while no class with its own
   respond_to? reaches a respond_to_missing? of the program's. */
static int rtm_user_respond_to_runs(Compiler *c, int id) {
  int recv = nt_ref(c->nt, id, "receiver");
  if (recv < 0 || nt_kind(c->nt, recv) == NK_SelfNode) return rto_user_answers_self(c, id, 1);
  if (nt_is_const_ref_kind(nt_kind(c->nt, recv))) {   /* (a class written as a constant: its own) */
    int k = const_node_class_index(c, recv);
    if (k >= 0) return rtm_class_has_respond_to(c, id, k);
  }
  TyKind rt = infer_type(c, recv);
  if (rt == TY_POLY) {
    for (int j = 0; j < c->nclasses; j++)
      if (call_target(c, id, j, RESPOND_TO_NAME, CT_METHODS, NULL) >= 0 &&
          call_target(c, id, j, RESPOND_TO_MISSING_NAME, CT_METHODS, NULL) >= 0) return 1;
    return 0;
  }
  /* (a class value: as a boxed one, on the class side) */
  if (rt == TY_CLASS && !nt_is_const_ref_kind(nt_kind(c->nt, recv))) {
    int ks[RTM_OWN];
    return rto_object_side_answers(c, id) || rtm_own_classes(c, id, ks) < 0;
  }
  if (!ty_is_object(rt)) return 1;
  int k = ty_object_class(rt);
  for (int j = 0; j < c->nclasses; j++)
    if ((j == k || is_descendant(c, j, k)) && call_target(c, id, j, RESPOND_TO_NAME, CT_METHODS, NULL) >= 0) return 1;
  return 0;
}
/* `a&.respond_to?(x)`: call id becomes `(t = a; t.nil? ? nil : t.respond_to?(x))`, and the call of the other arm,
   which the rewrite below takes, is returned. */
static int rtm_under_defined(const NodeTable *nt, int id) {
  NT_FOREACH_KIND(nt, NK_DefinedNode, d) {
    int v = nt_ref(nt, d, "value");
    if (v >= 0 && nt_paren_single(nt, v) == id) return 1;
  }
  return 0;
}
static int rtm_split_safe_nav(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int base = nt->count, wr = -1, recv = nt_ref(nt, id, "receiver");
  char t[64];
  snprintf(t, sizeof t, "__rtm_q%s", comp_node_tag(c, id));
  int temp = rtm_hold(c, nt, id, recv, t, &wr);
  if (temp < 0) return -1;
  int call = nt_clone_subtree(nt, id);
  nt_set_safe_nav(nt, call, 0);
  nt_node_set_ref(nt, call, "receiver", rtm_read(c, nt, id, recv, t, temp));
  /* (nil.equal?(t): the receiver's own nil? is not run) */
  int arg = rtm_read(c, nt, id, recv, t, temp);
  int q = ast_call_args(nt, nt_new_node(nt, "NilNode"), "equal?", &arg, 1);
  nt_mark_builtin_call(nt, q);
  int nil = nt_new_node(nt, "NilNode");
  int ys = nt_new_node(nt, "StatementsNode"), ns = nt_new_node(nt, "StatementsNode");
  int el = nt_new_node(nt, "ElseNode"), iff = nt_new_node(nt, "IfNode");
  nt_node_set_arr(nt, ys, "body", &nil, 1);
  nt_node_set_arr(nt, ns, "body", &call, 1);
  nt_node_set_ref(nt, el, "statements", ns);
  nt_node_set_ref(nt, iff, "predicate", q);
  nt_node_set_ref(nt, iff, "statements", ys);
  nt_node_set_ref(nt, iff, "subsequent", el);
  int stm[2], sn = 0;
  if (wr >= 0) stm[sn++] = wr;
  stm[sn++] = iff;
  int body = ast_stmts(nt, stm, sn);
  long long line = nt_int(nt, id, "node_line", 0), file = nt_int(nt, id, "node_file", 0);
  nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", body);
  comp_grow_node_arrays(c);
  for (int j = base; j < nt->count; j++) {
    c->nscope[j] = c->nscope[id];
    c->node_cbody[j] = c->node_cbody[id];
    if (!nt_int(nt, j, "node_line", 0)) nt_node_set_int(nt, j, "node_line", line);
    if (!nt_int(nt, j, "node_file", 0)) nt_node_set_int(nt, j, "node_file", file);
  }
  return call;
}
int desugar_respond_to_missing(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  /* (a program's own respond_to?, by def, alias or define_method, answers
     itself: beside one, a call is rewritten where its self or its typed
     receiver runs none of them, rtm_user_respond_to_runs) */
  if (an_scopes_named_first(c, RESPOND_TO_MISSING_NAME) < 0) return 0;
  int own_rto = program_own_respond_to(c);
  int changed = 0, n0 = nt->count;
  static const char *const calls_of[] = { "respond_to?", NULL };
  int *calls, ncalls = an_calls_named_any(c, calls_of, n0, &calls);
  if (ncalls == 0) { free(calls); return 0; }
  elab_hold(c, 1);
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(nt, id, "name");
    /* (a send's arm too, `k.__send__(name, :m, true)`, made after the program's own calls were rewritten: it keeps
       the marks the dispatch finds it by, sd_reset_keeping_arm) */
    if (!nm || !sp_streq(nm, "respond_to?") || nt_int(nt, id, "rtm_or", 0) ||
        nt_ref(nt, id, "block") >= 0) continue;
    if (own_rto && rtm_user_respond_to_runs(c, id)) continue;
    int argc; const int *argv = nt_call_args(nt, id, &argc);
    if (argc < 1 || argc > 2 || !argv) continue;
    NodeKind k0 = nt_kind(nt, argv[0]);
    const char *sym = k0 == NK_SymbolNode ? nt_str(nt, argv[0], "value")
                    : k0 == NK_StringNode ? nt_str(nt, argv[0], "content") : NULL;
    /* Both the table lookup and respond_to_missing? use the same
       symbol. Convert once, after evaluating the optional argument. */
    int computed = !sym && !nt_is_nonpos_arg_kind(k0);
    int hook = -1, guard = 0;
    if ((sym ? !*sym : !computed) ||
        !(rtm_live_at(c, id, &hook, &guard) || rtm_class_own(c, id, &hook, &guard) || rtm_class_value(c, id))) continue;
    if (argc == 2 && (nt_kind(nt, argv[1]) == NK_SplatNode || nt_kind(nt, argv[1]) == NK_BlockArgumentNode)) continue;
    char cell[32];
    int version = hook >= 0 ? cplan_hook_definition_cell(c, id, hook, guard >= 2, cell) : 0;
    if (guard && guard != 3 && !version) continue;
    char sbuf[256];
    if (sym && strlen(sym) >= sizeof sbuf) continue;
    snprintf(sbuf, sizeof sbuf, "%s", sym ? sym : "");   /* copy before realloc */
    if (nt_safe_nav(nt, id)) {
      if (rtm_under_defined(nt, id)) continue;   /* (defined? reads the call as written) */
      id = rtm_split_safe_nav(c, id);
      if (id < 0) continue;
      argv = nt_call_args(nt, id, &argc);
    }
    int recv = nt_ref(nt, id, "receiver"), a1 = argc == 2 ? argv[1] : -1, a0 = argv[0];
    char tr[64], ti[64], tn[64];
    snprintf(tr, sizeof tr, "__rtm_r%s", comp_node_tag(c, id));
    snprintf(ti, sizeof ti, "__rtm_i%s", comp_node_tag(c, id));
    snprintf(tn, sizeof tn, "__rtm_n%s", comp_node_tag(c, id));
    TyKind recv_t = recv >= 0 ? infer_type(c, recv) : TY_NIL;
    int recv_const = recv >= 0 && nt_is_const_ref_kind(nt_kind(nt, recv));
    int base = nt->count;
    int rw = -1, iw = -1, nw = -1;
    int rtemp = recv >= 0 ? rtm_hold(c, nt, id, recv, tr, &rw) : 0;
    int ntemp = computed ? rtm_hold(c, nt, id, a0, tn, &nw) : 0;
    int itemp = a1 >= 0 ? rtm_hold(c, nt, id, a1, ti, &iw) : 0;
    if (rtemp < 0 || ntemp < 0 || itemp < 0) continue;
    /* the method-table answer: the call as written, on the temps */
    char ts[64];
    int sw = -1;
    if (computed) {
      snprintf(ts, sizeof ts, "__rtm_s%s", comp_node_tag(c, id));
      int key = rtm_read(c, nt, id, a0, tn, ntemp);
      int conv = ast_call_args(nt, -1, "__rtm_method_name", &key, 1);
      nt_mark_builtin_call(nt, conv);
      sw = an_temp_node(nt, comp_scope_of(c, id), ts, conv);
    }
    int keep = c->has_cm_builtin_alias ? an_record_alias_pred(c, id, 1) : -1;
    if (keep < 0) {
      keep = nt_clone_subtree(nt, id);
      nt_node_set_int(nt, keep, "rtm_or", 1);
      if (recv >= 0) nt_node_set_ref(nt, keep, "receiver", rtm_read(c, nt, id, recv, tr, rtemp));
      { int ka = nt_new_node(nt, "ArgumentsNode"), kv[2];
        kv[0] = computed ? an_temp_node(nt, comp_scope_of(c, id), ts, -1) : nt_clone_subtree(nt, a0);
        if (a1 >= 0) kv[1] = rtm_read(c, nt, id, a1, ti, itemp);
        nt_node_set_arr(nt, ka, "arguments", kv, a1 >= 0 ? 2 : 1);
        nt_node_set_ref(nt, keep, "arguments", ka); }
    }
    /* respond_to_missing?(:m, include_all as true or false) */
    int rr = recv >= 0 ? rtm_read(c, nt, id, recv, tr, rtemp) : nt_new_node(nt, "SelfNode");
    int sn;
    if (computed) sn = an_temp_node(nt, comp_scope_of(c, id), ts, -1);
    else {
      sn = nt_new_node(nt, "SymbolNode");
      nt_node_set_str(nt, sn, "value", sbuf);
    }
    int ia = a1 >= 0 ? rtm_bool_of(nt, rtm_read(c, nt, id, a1, ti, itemp)) : nt_new_node(nt, "FalseNode");
    int mc = nt_new_node(nt, "CallNode"), ma = nt_new_node(nt, "ArgumentsNode");
    { int mv[2] = { sn, ia }; nt_node_set_arr(nt, ma, "arguments", mv, 2); }
    nt_node_set_ref(nt, mc, "receiver", rr);
    nt_node_set_str(nt, mc, "name", "respond_to_missing?");
    nt_node_set_ref(nt, mc, "arguments", ma);
    nt_node_set_ref(nt, mc, "block", -1);
    nt_set_ignore_visibility(nt, mc, 1);
    nt_node_set_str(nt, mc, "send_blind", "1");
    int orn = nt_new_node(nt, "OrNode");
    nt_node_set_ref(nt, orn, "left", keep);
    int answer = rtm_bool_of(nt, mc), ks[RTM_OWN], nks = 0;
    /* (a class value or a boxed one: one of a class with a respond_to? of its own runs that. Where these can't be
       told, a class with no hook raises, as before) */
    if (own_rto && rtemp && (recv_t == TY_POLY || (recv_t == TY_CLASS && !recv_const))) nks = rtm_own_classes(c, id, ks);
    if (nks < 0) nt_node_set_int(nt, mc, "rtm_both_unsure", 1);
    if (version) {
      int want = ast_int(nt, version);
      int live = ast_call_args(nt, ast_gvar_read(nt, cell), "==", &want, 1);
      nt_mark_builtin_call(nt, live);
      int guarded = nt_new_node(nt, "AndNode");
      nt_node_set_ref(nt, guarded, "left", live);
      nt_node_set_ref(nt, guarded, "right", answer);
      answer = guarded;
    }
    nt_node_set_ref(nt, orn, "right", answer);
    int whole = orn;
    if (nks > 0) {
      int own = nt_clone_subtree(nt, id), oa = nt_new_node(nt, "ArgumentsNode"), ov[2];
      nt_node_set_int(nt, own, "rtm_or", 1);
      nt_node_set_ref(nt, own, "receiver", rtm_read(c, nt, id, recv, tr, rtemp));
      ov[0] = computed ? rtm_read(c, nt, id, a0, tn, ntemp) : nt_clone_subtree(nt, a0);
      if (a1 >= 0) ov[1] = rtm_read(c, nt, id, a1, ti, itemp);
      nt_node_set_arr(nt, oa, "arguments", ov, a1 >= 0 ? 2 : 1);
      nt_node_set_ref(nt, own, "arguments", oa);
      whole = rtm_own_first(c, nt, rr, ks, nks, own, orn);
    }
    int stm[5], ns = 0;
    if (rw >= 0) stm[ns++] = rw;
    if (nw >= 0) stm[ns++] = nw;
    if (iw >= 0) stm[ns++] = iw;
    if (sw >= 0) stm[ns++] = sw;
    stm[ns++] = whole;
    int body = ast_stmts(nt, stm, ns);
    long long line = nt_int(nt, id, "node_line", 0), file = nt_int(nt, id, "node_file", 0);
    sd_reset_keeping_arm(nt, id, "ParenthesesNode", 1);
    nt_node_set_ref(nt, id, "body", body);
    if (!computed) comp_sym_intern(c, sbuf);
    comp_grow_node_arrays(c);
    for (int j = base; j < nt->count; j++) {
      c->nscope[j] = c->nscope[id];
      if (!nt_int(nt, j, "node_line", 0)) nt_node_set_int(nt, j, "node_line", line);
      if (!nt_int(nt, j, "node_file", 0)) nt_node_set_int(nt, j, "node_file", file);
    }
    changed = 1;
  }
  elab_hold(c, 0);
  free(calls);
  return changed;
}

/* `recv.respond_to?(:m, flag)` where flag is no literal: CRuby answers by the
   flag's truthiness, which is one of the two answers the literals give. The
   call becomes
     (t0 = recv; flag ? t0.respond_to?(:m, true) : t0.respond_to?(:m, false))
   so every arm of the plan answers a literal include_all, which each already
   does, and the receiver and the flag run once, in that order. The flag is
   read once, as the test. The receiver is held in a temp only where the
   receiver or the flag can act (the flag may rebind a local the receiver
   reads), and a literal or self is never held (rtm_hold); without a temp each
   arm holds its own copy of the receiver, and only one runs. Left alone: a
   program with its own respond_to? (by def, define_method or alias), which
   takes the flag itself; a name known only at run time, whose dispatch reads
   the flag there (desugar_dynamic_respond_to); a call under defined?, where
   nothing runs; a safe-navigation call, whose nil receiver evaluates no
   operand; a call with a block or a splat; and the calls this family made
   (dyn_arm, rtm_or). */
int desugar_respond_to_flag(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0, own = -1;
  static const char *const calls_of[] = { "respond_to?", NULL };
  int *calls, ncalls = an_calls_named_any(c, calls_of, n0, &calls);
  if (ncalls == 0) { free(calls); return 0; }
  unsigned char *dfd = NULL;
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    if (nt_kind(nt, id) != NK_CallNode || nt_ref(nt, id, "block") >= 0) continue;
    if (!is_respond_to_name(nt_str(nt, id, "name"))) continue;
    if (nt_safe_nav(nt, id) || nt_int(nt, id, "dyn_arm", 0) || nt_int(nt, id, "rtm_or", 0)) continue;
    int an; const int *av = nt_call_args(nt, id, &an);
    if (an != 2) continue;
    NodeKind nk = nt_kind(nt, av[0]), fk = nt_kind(nt, av[1]);
    if (!nt_is_str_or_sym_kind(nk)) continue;
    if (fk == NK_TrueNode || fk == NK_FalseNode || fk == NK_NilNode || fk == NK_SplatNode ||
        fk == NK_KeywordHashNode || fk == NK_ForwardingArgumentsNode) continue;
    if (own < 0) own = program_own_respond_to(c);
    if (own) break;
    if (!dfd) {
      dfd = sp_xcalloc((size_t)n0 + 1, 1);
      /* the calls a defined? asks of, through the parentheses it looks through */
      NT_FOREACH_KIND(nt, NK_DefinedNode, d) {
        int v = nt_ref(nt, d, "value");
        if (v >= 0 && (v = nt_paren_single(nt, v)) < n0) dfd[v] = 1;
      }
    }
    if (dfd[id] || !comp_scope_of(c, id)) continue;
    int recv = nt_ref(nt, id, "receiver"), base = nt->count, rw = -1;
    char tr[64];
    snprintf(tr, sizeof tr, "__rf_r%s", comp_node_tag(c, id));
    int rtemp = recv >= 0 && (bo_may_act(c, recv) || bo_may_act(c, av[1])) ? rtm_hold(c, nt, id, recv, tr, &rw) : 0;
    int arm[2];
    for (int v = 0; v < 2; v++) {
      int cp = bo_shallow_copy(nt, id), na = nt_new_node(nt, "ArgumentsNode");
      int pair[2] = { nt_clone_subtree(nt, av[0]), nt_new_node(nt, v ? "TrueNode" : "FalseNode") };
      nt_node_set_arr(nt, na, "arguments", pair, 2);
      nt_node_set_ref(nt, cp, "arguments", na);
      if (recv >= 0) nt_node_set_ref(nt, cp, "receiver", rtm_read(c, nt, id, recv, tr, rtemp));
      arm[v] = cp;
    }
    int ys = nt_new_node(nt, "StatementsNode"), ns = nt_new_node(nt, "StatementsNode");
    int el = nt_new_node(nt, "ElseNode"), iff = nt_new_node(nt, "IfNode");
    nt_node_set_arr(nt, ys, "body", &arm[1], 1);
    nt_node_set_arr(nt, ns, "body", &arm[0], 1);
    nt_node_set_ref(nt, el, "statements", ns);
    nt_node_set_ref(nt, iff, "predicate", av[1]);
    nt_node_set_ref(nt, iff, "statements", ys);
    nt_node_set_ref(nt, iff, "subsequent", el);
    int stm[2], sn = 0;
    if (rw >= 0) stm[sn++] = rw;
    stm[sn++] = iff;
    int body = ast_stmts(nt, stm, sn);
    /* the node keeps its id, line and file: the parentheses */
    long long line = nt_int(nt, id, "node_line", 0), file = nt_int(nt, id, "node_file", 0);
    nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
    nt_node_set_ref(nt, id, "body", body);
    comp_grow_node_arrays(c);
    for (int j = base; j < nt->count; j++) {
      c->nscope[j] = c->nscope[id];
      c->node_cbody[j] = c->node_cbody[id];
      if (!nt_int(nt, j, "node_line", 0)) nt_node_set_int(nt, j, "node_line", line);
      if (!nt_int(nt, j, "node_file", 0)) nt_node_set_int(nt, j, "node_file", file);
    }
    changed = 1;
  }
  free(dfd);
  free(calls);
  return changed;
}

/* `recv.respond_to?(:m)` with an explicit receiver and a literal method name:
   synthesize a probe `recv.m` call. The analyze fixpoint types the probe with
   the ordinary resolver, so its inferred type tells codegen whether spinel can
   actually dispatch `m` on that receiver (UNKNOWN = it cannot). The probe id is
   stashed on the respond_to? node under "rt_probes" and is analysis-only -- it is
   never emitted. The codegen fold reads it for primitive/builtin receivers,
   deriving the answer from the real dispatch instead of a hand-maintained method
   list; user-object receivers keep their visibility-aware chain resolution. The
   probe carries no arguments: builtin method inference keys on the receiver type
   and name (not arity), so an arg-taking method like `+`/`[]` still types. */
int desugar_respond_to_probe(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count;
  static const char *const calls_of[] = { "respond_to?", NULL };
  int *calls, ncalls = an_calls_named_any(c, calls_of, n0, &calls);
  if (ncalls == 0) { free(calls); return 0; }
  /* a user-defined respond_to? resolves normally on its own class's
     instances; the other receivers keep their probes (one such definition --
     activesupport's TimeWithZone -- used to switch every probe in the program
     off, and a `respond_to?` on an exception or a String was then refused) */
  int user_rto = 0;
  for (int s = 0; s < c->nscopes; s++) { const char *sn = c->scopes[s].name;
    if (sn && sp_streq(sn, "respond_to?")) { user_rto = 1; break; } }
  int changed = 0;
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !sp_streq(nm, "respond_to?")) continue;
    int recv = nt_ref(nt, id, "receiver");
    if (recv < 0) continue;                         /* implicit self handled in the fold */
    /* a literal receiver is a builtin value whatever its elements are --
       an empty `[]` has no element type yet here, and went unprobed */
    NodeKind rk = nt_kind(nt, recv);
    int lit_recv = rk == NK_ArrayNode || rk == NK_HashNode || rk == NK_StringNode ||
                   rk == NK_InterpolatedStringNode || rk == NK_SymbolNode || rk == NK_IntegerNode ||
                   rk == NK_FloatNode || rk == NK_RangeNode || rk == NK_RegularExpressionNode;
    if (user_rto && !lit_recv) {
      TyKind rt = infer_type(c, recv);
      if (ty_is_untyped(rt)) continue;
      if (ty_is_object(rt) && call_target(c, id, ty_object_class(rt), RESPOND_TO_NAME, CT_METHODS, NULL) >= 0) continue;
    }
    { int pn = 0; nt_arr(nt, id, "rt_probes", &pn); if (pn > 0) continue; }  /* already probed */
    int args = nt_ref(nt, id, "arguments");
    if (args < 0) continue;
    int argc = 0; const int *argv = nt_arr(nt, args, "arguments", &argc);
    if (argc < 1 || !argv) continue;
    NodeKind ak = nt_kind(nt, argv[0]);
    const char *qm = NULL;
    if (ak == NK_SymbolNode) qm = nt_str(nt, argv[0], "value");
    else if (ak == NK_StringNode) {
      qm = nt_str(nt, argv[0], "content");
      if (!qm) qm = nt_str(nt, argv[0], "unescaped");
    }
    if (!qm || !*qm) continue;                      /* non-literal name: not foldable */
    int base = nt->count;
    /* Probe two call shapes and let codegen answer true if EITHER types, since a
       single shape cannot satisfy every method: a block method (`each`, `map`)
       rejects a positional argument but needs a block, while an operator (`+`,
       `[]`) needs an argument. One probe carries an empty block (no arg), the
       other one dummy argument (the receiver, always type-available). A plain
       no-arg method (`upcase`) types under either. Builtin method inference keys
       on the receiver type and name, so a recognized method types by name; an
       unrecognized one is UNKNOWN under both. */
    int probes[3]; int np = 0;
    /* shape 0: recv.m  -- no argument, no block. Resolves the blockless
       enumerator forms (`each`, `reverse_each` infer TY_ENUMERATOR) and plain
       no-arg methods, using only codegen-safe inference. Every probe carries
       the rt_probe flag: it is analysis-only, and the param-binding passes
       must not let its dummy shapes type real lambda/method parameters. */
    {
      int na = nt_new_node(nt, "ArgumentsNode");
      int probe = nt_new_node(nt, "CallNode");
      if (na >= 0 && probe >= 0) {
        nt_node_set_ref(nt, probe, "receiver", recv);
        nt_node_set_str(nt, probe, "name", qm);
        nt_node_set_ref(nt, probe, "arguments", na);
        nt_node_set_int(nt, probe, "rt_probe", 1);
        probes[np++] = probe;
      }
    }
    /* shape 1: recv.m { }  -- block, no argument */
    {
      int na = nt_new_node(nt, "ArgumentsNode");
      int blkbody = nt_new_node(nt, "StatementsNode");
      int blk = nt_new_node(nt, "BlockNode");
      int probe = nt_new_node(nt, "CallNode");
      if (na >= 0 && blkbody >= 0 && blk >= 0 && probe >= 0) {
        nt_node_set_ref(nt, blk, "body", blkbody);
        nt_node_set_ref(nt, probe, "receiver", recv);
        nt_node_set_str(nt, probe, "name", qm);
        nt_node_set_ref(nt, probe, "arguments", na);
        nt_node_set_ref(nt, probe, "block", blk);
        nt_node_set_int(nt, probe, "rt_probe", 1);
        probes[np++] = probe;
      }
    }
    /* shape 2: recv.m(recv)  -- one dummy argument, no block */
    {
      int dummy_args[1] = { recv };
      int na = nt_new_node(nt, "ArgumentsNode");
      int probe = nt_new_node(nt, "CallNode");
      if (na >= 0 && probe >= 0) {
        nt_node_set_arr(nt, na, "arguments", dummy_args, 1);
        nt_node_set_ref(nt, probe, "receiver", recv);
        nt_node_set_str(nt, probe, "name", qm);
        nt_node_set_ref(nt, probe, "arguments", na);
        nt_node_set_int(nt, probe, "rt_probe", 1);
        probes[np++] = probe;
      }
    }
    /* a writer name's probes stand for its assignment, as `recv.m = v` is
       written */
    if (name_is_plain_setter(qm))
      for (int k = 0; k < np; k++) nt_set_attr_write(nt, probes[k], 1);
    /* Sync the parallel arrays for every node allocated in this iteration --
       even a partial shape (an allocation failed mid-shape, so no probe was
       added) leaves nodes past `base` whose c->nscope would otherwise stay
       uninitialized, desyncing the arrays from nt->count for later passes. */
    if (nt->count > base) {
      comp_stamp_scope_from(c, base, id);
    }
    if (np == 0) continue;
    nt_node_set_arr(nt, id, "rt_probes", probes, np);
    changed = 1;
  }
  free(calls);
  return changed;
}
