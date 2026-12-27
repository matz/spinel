#include "codegen_internal.h"
#include "call_plan.h"
#include "repr.h"
#include "holder.h"
#include "value_pos.h"
#include "value_origin.h"
#include "builtin_ops.h"
#include "implicit_calls.h"
#include "codegen_call_arms.h"
#include "method_table_check.h"
#include "order_plan.h"
#include <ctype.h>

Buf expr_buf(Compiler *c, int node) {
  Buf b; memset(&b, 0, sizeof b);
  emit_expr(c, node, &b);
  return b;
}

Buf *g_pre = NULL;

/* SP_COLLECT_ERRORS recovery: in collect mode a codegen gap longjmps back to a
   per-unit recovery point armed by the output driver (codegen.c), so one run
   surfaces every unsupported construct instead of aborting on the first. */
CgUnsupState g_unsup = { .armed = 0 };
/* Collection is how every compile runs: a refusal stopped the run at the
   first one, and a program brought over from CRuby learned its gaps one
   compile at a time. Now each unit's refusals are reported and the next
   unit is emitted; the run still fails at the end (codegen_program), and
   nothing is written. SP_COLLECT_ERRORS keeps its old meaning on top: the
   gaps are dropped and the rest is emitted anyway, which is what the
   collect-errors gate and a reduction want. */
int collect_mode(void) { return 1; }
/* --defer-refusals: a refused statement compiles to a raise of
   NotImplementedError (naming the refusal) where it stands, and a method
   refused outside its statements to one that raises when it is called; the
   build goes on. */
int defer_refusals(void) {
  static int v = -1;
  if (v < 0) v = g_opt_defer_refusals;
  return v;
}
/* ...and for one node: under the switch, or in a file whose
   `# spinel: defer-refusals` magic comment defers its own refusals
   (spinel_parse.c, sp_src_file_note_defers): a vendored library's line
   Spinel does not compile raises where it runs, and the program that never
   runs it builds. g_deferred_diags counts the refusals a deferral took
   (one per deferred statement, method or check); the rest stop the build
   (codegen_program). */
/* A define_method by a computed name in a method_added or singleton_method_added hook: marked by the scope walk, or in
   a copy of a module's method, which is a hook in the class that extends it */
static int hook_define_method(const Compiler *c, int node) {
  if (!c || !c->nt || node < 0 || node >= c->node_cap || nt_int(c->nt, node, "define_method_name", 0) != 1) return 0;
  if (nt_int(c->nt, node, "dm_hook", 0)) return 1;
  int sc = c->nscope[node];
  const char *nm = sc > 0 ? c->scopes[sc].name : NULL;
  return nm && c->scopes[sc].is_cmethod && (sp_streq(nm, "method_added") || sp_streq(nm, "singleton_method_added"));
}
int defer_refusals_at(const Compiler *c, int node) {
  /* (an argument the compiler refuses defers the statement whole, as the call by itself does) */
  if (defer_refusals() || hook_define_method(c, node)) return 1;
  return c && c->nt && node >= 0 && nt_file_defers(c->nt, (int)nt_int(c->nt, node, "node_file", -1));
}
int collect_emit_anyway(void) {
  static int v = -1;
  if (v < 0) v = getenv("SP_COLLECT_ERRORS") ? 1 : 0;
  return v;
}
/* 1 under --emit-types (g_opt_emit_types: the JSON's path). */
int emit_types_on(void) {
  static int v = -1;
  if (v < 0) v = g_opt_emit_types != NULL;
  return v;
}
/* 1 when a check that can go on past a refusal (the seal's) goes on to
   the next one instead of leaving: under SP_COLLECT_ERRORS, and under
   --emit-types, whose JSON carries every refusal of the run and is
   written at the end of the compile (emit-types.md). The seal runs
   before the output driver arms its per-unit recovery, so a refusal that
   left there left the process, and the JSON was never written. */
int refusals_go_on(void) { return collect_emit_anyway() || emit_types_on(); }
/* What codegen decided at a node, for --emit-types (#4522): how a call was
   dispatched, whether a block was inlined. Kept only under --emit-types;
   a stamp anywhere else is a no-op, so the emitters say what they did
   without paying for it. */
CgNdState g_nd = { .call_id = -1 };
void nd_stamp(int id, int kind) {
  static int on = -1;
  if (on < 0) on = g_opt_emit_types != NULL;
  if (!on || id < 0) return;
  if (id >= g_nd.decide_cap) {
    int ncap = g_nd.decide_cap ? g_nd.decide_cap : 1024;
    while (ncap <= id) ncap *= 2;
    g_nd.decide = sp_xrealloc(g_nd.decide, (size_t)ncap);
    memset(g_nd.decide + g_nd.decide_cap, 0, (size_t)(ncap - g_nd.decide_cap));
    g_nd.decide_cap = ncap;
  }
  g_nd.decide[id] = (unsigned char)kind;
}
/* --plan-check for user-method calls (#7100): the method codegen bound a
   call to, compared with the one inference bound it to (c->ucall_inf), per
   node. A node's observations accumulate (a switch stamps one per arm, a
   body emitted more than once stamps again) and are classified once, at
   the end (ucall_report):
     conflict       codegen bound another method where nothing re-reads the
                    node: view depth 0, no instance_exec scope move or
                    class, no inline splice, the emitting class the node's
                    own scope's class, not a lowered or proc-form body
     respecialized  another method, but only where the node is re-read
                    (any of the above)
     virtual        a dispatch switch, one of whose arms is inference's
     unrecorded     codegen bound a method inference bound none for
     unobserved     inference bound a method, codegen emitted the call and
                    stamped nothing
     unemitted      inference bound a method, codegen never emitted the call
                    (dead code, or a call folded to its value)
     refused        inference bound a method, codegen emitted the
                    NoMethodError its visibility gives the call instead
     dynamic        inference typed a boxed receiver's call over its
                    candidates, codegen emitted it through the run-time
                    dispatch, which binds nothing statically
   The resolver's plan (call_plan.c) is the third reading, compared with
   both: a per-program ucall-resolver line counts agreement with codegen's
   binding (agree, differ, respecialized as above, none: the resolver found
   no method) and with inference's record (agree, differ, none), and each
   disagreement outside a re-read context is listed. */
typedef struct { int mi; short owner; unsigned char seen, flags; int rmi; unsigned char rflags; } UcallObs;
enum { UO_MATCH = 1, UO_ARM = 2, UO_MISS_PLAIN = 4, UO_MISS_RESPEC = 8 };
/* the resolver's plan (cplan_user) against codegen's binding */
enum { UR_AGREE = 1, UR_DIFF_PLAIN = 2, UR_DIFF_RESPEC = 4, UR_NONE = 8,
       UR_ARM_HIT = 16, UR_ARM_MISS = 32 };   /* a switch: some arm is the plan's, some is not */
static UcallObs *g_ucobs = NULL;
static int g_ucobs_cap = 0;
/* the call nodes codegen emitted at all (emit_call, emit_super, a splice):
   an inference binding at a node never emitted -- a method no code reaches,
   a call folded away -- has nothing to compare with */
static unsigned char *g_ucemit = NULL;
static int g_ucemit_cap = 0;
/* ... and outside a probe: a call a probe tried and dropped was not
   emitted, and its refusal was never reported (the refusal shadow) */
static unsigned char *g_ucemit_np = NULL;

void ucall_emitted(int id) {
  if (id < 0) return;
  if (id >= g_ucemit_cap) {
    int ncap = g_ucemit_cap ? g_ucemit_cap : 1024;
    while (ncap <= id) ncap *= 2;
    g_ucemit = sp_xrealloc(g_ucemit, (size_t)ncap);
    g_ucemit_np = sp_xrealloc(g_ucemit_np, (size_t)ncap);
    memset(g_ucemit + g_ucemit_cap, 0, (size_t)(ncap - g_ucemit_cap));
    memset(g_ucemit_np + g_ucemit_cap, 0, (size_t)(ncap - g_ucemit_cap));
    g_ucemit_cap = ncap;
  }
  if (!g_ucemit[id]) g_ucemit[id] = 1;
  if (!g_unsup.probe) g_ucemit_np[id] = 1;
}
void ucall_refused(int id) {
  ucall_emitted(id);
  g_ucemit[id] = 2;
}

static int ucall_respec_ctx(Compiler *c, int id) {
  if (view_depth() > 0 || comp_scope_move_depth() > 0 || g_cg.self.ie_class_id >= 0 ||
      inline_splice_depth() > 0 || g_cg.fn.current_scope_is_lowered)
    return 1;
  Scope *s = comp_scope_of(c, id);
  int scls = s ? s->class_id : -1;
  if (g_cg.self.emitting_class_id >= 0 && g_cg.self.emitting_class_id != scls) return 1;
  if (s && scope_proc_form_of(c, (int)(s - c->scopes)) >= 0) return 1;
  return 0;
}

static int g_ucall_arm_depth = 0;
void ucall_arm_push(void) { g_ucall_arm_depth++; }
void ucall_arm_pop(void) { if (g_ucall_arm_depth > 0) g_ucall_arm_depth--; }

void ucall_observe(Compiler *c, int id, int mi, int owner_ci, int add) {
  /* (the call emit_dedit_site makes a public one's runs the method itself, past the entry the plan binds: its
     other emission is the plan's, g_dedit_open) */
  if (id >= 0 && id == g_dedit_open) return;
  if (g_ucall_arm_depth > 0) add = 1;
  const CallPlan *conversion = view_conversion(c, &id);
  if (conversion) {
    int member = cplan_virtual_member(c, id, conversion, mi, NULL);
    fprintf(stderr, "plan-check: conversion-%s: node %d %s: plan %d, codegen %d\n",
            member ? "agree" : "conflict", id, conversion->delegate, conversion->mi, mi);
    return;
  }
  if (id < 0 || id >= c->node_cap || mi < 0 || mi >= c->nscopes) return;
  if (id >= g_ucobs_cap) {
    int ncap = g_ucobs_cap ? g_ucobs_cap : 1024;
    while (ncap <= id) ncap *= 2;
    g_ucobs = sp_xrealloc(g_ucobs, (size_t)ncap * sizeof *g_ucobs);
    memset(g_ucobs + g_ucobs_cap, 0, (size_t)(ncap - g_ucobs_cap) * sizeof *g_ucobs);
    g_ucobs_cap = ncap;
  }
  UcallObs *o = &g_ucobs[id];
  /* (a bare call the owner says misses on every self it lists runs no method there: cplan_bare_misses; an arm of a
     switch over the runtime self runs only on the class it names, cplan_bare_self_runs) */
  if (!o->seen && cplan_bare_misses(c, id) && (!add || cplan_bare_self_runs(c, id, mi)))
    fprintf(stderr, "plan-check: cplan-conflict: bare-arm node %d %s: codegen %s where every self raises\n", id,
            nt_str(c->nt, id, "name"), c->scopes[mi].name ? c->scopes[mi].name : "?");
  if (!o->seen) { o->seen = 1; o->mi = mi; o->owner = (short)owner_ci; }
  if (add) o->flags |= UO_ARM;
  /* the resolver: its method, an arm of the switch it plans, or the
     proc-form clone of its method agrees */
  { CallPlan method = cplan_user(c, id);
    if (method.mi < 0) method = cplan_method_call(c, id);
    if (method.mi < 0) method = cplan_send_arm(c, id);
    const CallPlan *pl = &method;
    int member = pl->mi >= 0 &&
                 (cplan_virtual_member(c, id, pl, mi, NULL) || (add && pl->dispatch >= CP_SWITCH) ||
                  (c->scopes[mi].is_proc_form && scope_proc_form_of(c, pl->mi) == mi));
    if (pl->mi < 0) o->rflags |= UR_NONE;
    /* a switch's arms: agreement is the plan's method among them, decided
       once every arm is in (the report) */
    else if (add) {
      o->rflags |= member ? UR_ARM_HIT : UR_ARM_MISS;
      if (!member && !o->rmi) o->rmi = mi + 1;
    }
    else if (member) o->rflags |= UR_AGREE;
    else {
      o->rflags |= ucall_respec_ctx(c, id) ? UR_DIFF_RESPEC : UR_DIFF_PLAIN;
      if (!o->rmi || !(o->rflags & UR_DIFF_PLAIN)) o->rmi = mi + 1;
    } }
  const UCallInf *inf = &c->ucall_inf[id];
  if (inf->via == UC_NONE) return;
  /* a boxed receiver's union: any of its candidates is one of its arms, and so is the root method its default arm
     runs (cplan_root_default) */
  if (inf->via == UC_POLY) {
    const char *pnm = nt_str(c->nt, id, "name"), *ahead[CPLAN_ROOT_AHEAD];
    int nahead = 0;
    if (pnm && (cplan_cand_arm(c, id, pnm, mi, 1) ||
                (nt_ref(c->nt, id, "receiver") >= 0 && cplan_root_default(c, id, ahead, NULL, CPLAN_ROOT_AHEAD, &nahead) == mi))) {
      o->flags |= UO_MATCH | UO_ARM;
      return;
    }
  }
  /* a yielding method's proc-form clone is that method, taken as a function
     with its block as a proc */
  if (inf->mi == mi || (c->scopes[mi].is_proc_form && scope_proc_form_of(c, inf->mi) == mi)) {
    o->flags |= UO_MATCH; return;
  }
  /* a base method copied away into its subclasses (a Struct base's into each
     member layout) has no callable arm of its own in a dispatch switch: an arm
     of a descendant class agrees with inference's base method */
  if (add && inf->via == UC_INST && inf->mi >= 0 && comp_scope_copied_away(c, inf->mi) &&
      inf->owner_ci >= 0 && owner_ci >= 0 && is_descendant(c, owner_ci, inf->owner_ci)) {
    const char *cnm = nt_str(c->nt, id, "name");
    int tmi = cnm ? cplan_method_target(c, id, owner_ci, cnm, 0, NULL) : -1;
    if (tmi == mi || (tmi >= 0 && c->scopes[mi].is_proc_form && scope_proc_form_of(c, tmi) == mi)) {
      o->flags |= UO_MATCH; return;
    }
  }
  int respec = ucall_respec_ctx(c, id);
  /* A call emitted once per copy resolves in its copy's class: a call on a
     yield's value in its site's class, an implicit-self call of a spliced
     method in the class it is emitted into. Inference keeps one copy's
     method; the copy agrees when its class finds the method it was emitted
     with. */
  if (respec) {
    int yv = nt_ref(c->nt, id, "receiver"), ccls = -1;
    TyKind sk;
    if (yv < 0) ccls = g_cg.self.ie_class_id >= 0 ? g_cg.self.ie_class_id : g_cg.self.emitting_class_id;
    else if (sp_yield_site_type(c, yv, &sk) && ty_is_object(sk)) ccls = ty_object_class(sk);
    const char *cnm = nt_str(c->nt, id, "name");
    if (ccls >= 0 && cnm && cplan_method_target(c, id, ccls, cnm, 0, NULL) == mi) {
      o->flags |= UO_MATCH; return;
    }
  }
  int miss = respec ? UO_MISS_RESPEC : UO_MISS_PLAIN;
  if (!(o->flags & (UO_MISS_PLAIN | UO_MISS_RESPEC)) || miss == UO_MISS_PLAIN) {
    o->mi = mi; o->owner = (short)owner_ci;
  }
  o->flags |= miss;
}

static void ucall_scope_name(Compiler *c, int mi, char *out, size_t n) {
  if (mi < 0 || mi >= c->nscopes) { snprintf(out, n, "?"); return; }
  Scope *m = &c->scopes[mi];
  int ci = m->class_id;
  if (ci >= 0 && ci < c->nclasses)
    snprintf(out, n, "%s%s%s", c->classes[ci].name, m->is_cmethod ? "." : "#", m->name ? m->name : "?");
  else snprintf(out, n, "%s", m->name ? m->name : "?");
}

static void ucall_resolver_report(Compiler *c) {
  int ac = 0, dc = 0, rc = 0, nc = 0, ai = 0, di = 0, ni = 0;
  for (int id = 0; id < c->node_cap; id++) {
    const UCallInf *inf = &c->ucall_inf[id];
    const UcallObs *o = id < g_ucobs_cap ? &g_ucobs[id] : NULL;
    int seen = o && o->seen;
    if (inf->via == UC_NONE && !seen) continue;
    CallPlan method = cplan_user(c, id);
    if (method.mi < 0) method = cplan_method_call(c, id);
    if (method.mi < 0) method = cplan_send_arm(c, id);
    const CallPlan *pl = &method;
    const char *nm = nt_str(c->nt, id, "name");
    char rs[256], xs[256];
    ucall_scope_name(c, pl->mi, rs, sizeof rs);
    if (seen) {
      /* a switch with the plan's method among its arms agrees; one without
         it differs like a plain binding would */
      int arm_diff = (o->rflags & UR_ARM_MISS) && !(o->rflags & UR_ARM_HIT);
      if ((o->rflags & UR_DIFF_PLAIN) || arm_diff) {
        dc++;
        ucall_scope_name(c, o->rmi - 1, xs, sizeof xs);
        fprintf(stderr, "plan-check: ucall-resolver-differ: node %d %s: resolver %s, codegen %s\n",
                id, nm ? nm : "?", rs, xs);
      }
      else if (o->rflags & UR_DIFF_RESPEC) rc++;
      else if (o->rflags & (UR_AGREE | UR_ARM_HIT)) ac++;
      else {
        nc++;
        ucall_scope_name(c, o->mi, xs, sizeof xs);
        fprintf(stderr, "plan-check: ucall-resolver-none: node %d %s: codegen %s\n", id, nm ? nm : "?", xs);
      }
    }
    if (inf->via != UC_NONE) {
      if (pl->mi < 0) {
        ni++;
        ucall_scope_name(c, inf->mi, xs, sizeof xs);
        fprintf(stderr, "plan-check: ucall-resolver-none-inference: node %d %s: inference %s (%s)\n", id,
                nm ? nm : "?", xs, inf->via < 10 ? (const char *[]){ "none", "top", "inst", "cmeth", "super",
                "send_blind", "ie", "included", "reopen", "poly" }[inf->via] : "?");
      }
      else if (cplan_virtual_member(c, id, pl, inf->mi, NULL) ||
               (inf->via == UC_POLY && pl->via == UC_POLY)) ai++;
      else {
        di++;
        ucall_scope_name(c, inf->mi, xs, sizeof xs);
        fprintf(stderr, "plan-check: ucall-resolver-differ-inference: node %d %s: resolver %s, inference %s\n",
                id, nm ? nm : "?", rs, xs);
      }
    }
  }
  fprintf(stderr, "plan-check: ucall-resolver: codegen %d agree %d differ %d respecialized %d none;"
                  " inference %d agree %d differ %d none\n", ac, dc, rc, nc, ai, di, ni);
}

/* --plan-check for refusals (#7100, CP_REFUSE): each refusal codegen
   reports outside a probe (unsup_leave), at the node it names, held against
   the call plan's (cplan_refuse). Classified once, at the end:
     ok         both refuse the node, in the same words
     wrong      the plan refuses the node and codegen says something else,
                or emits the call
     codegen    codegen refuses a node the plan decides nothing for: its own
                state decided it. Counted by what is left: call (the final
                fall-through's dump: which emitter declined), shape (any other
                internal dump: a statement or value shape, a poly splat),
                nomethod (CRuby's NoMethodError/NameError words, a rewording
                of a refusal codegen decided), feature (any other
                documented limit)
     unreached  the plan refuses a call codegen never emitted outside a
                probe (dead code, the rest of a unit a refusal abandoned, an
                arm a probe dropped)
   A refusal raised while analysis runs is not codegen's and is not held.
   The report is printed by ucall_report, or at exit for a refused run. */
/* The parser's stand-in for a Prism node kind it has no case for. */
static int unsup_stand_in(const NodeTable *nt, int id) {
  return nt_kind(nt, id) == NK_UnsupportedNode;
}

typedef struct { int id; char *msg; } RefuseObs;
static RefuseObs *g_rfobs = NULL;
static int g_nrfobs = 0, g_rfobs_cap = 0;
static Compiler *g_rfc = NULL;   /* the compiler, once codegen refuses */
static int g_rf_node = -1;       /* the node the refusal being reported names */
static int g_rf_done = 0;

static void refuse_report(Compiler *c) {
  if (g_rf_done || !c) return;
  g_rf_done = 1;
  int ok = 0, wrong = 0, call = 0, shape = 0, nom = 0, feat = 0, unr = 0;
  int n = c->nt->count;
  unsigned char *seen = sp_xcalloc((size_t)n + 1, 1);
  for (int i = 0; i < g_nrfobs; i++) {
    int id = g_rfobs[i].id;
    const char *m = g_rfobs[i].msg;
    if (id >= 0 && id < n) seen[id] = 1;
    const CallPlan p = cplan_refuse(c, id);
    if (p.dispatch == CP_REFUSE) {
      if (sp_streq(p.msg, m)) ok++;
      else {
        wrong++;
        fprintf(stderr, "plan-check: refuse-wrong: node %d: plan \"%s\", codegen \"%s\"\n", id, p.msg, m);
      }
    }
    else if (!strncmp(m, "unsupported call: node ", 23)) call++;
    else if (!strncmp(m, "unsupported ", 12) &&
             (strstr(m, ": node ") || (id >= 0 && id < n && unsup_stand_in(c->nt, id)))) shape++;
    else if (strstr(m, "(NoMethodError)") || strstr(m, "(NameError)")) nom++;
    else feat++;
  }
  for (int id = 0; id < n; id++) {
    if (seen[id] || nt_kind(c->nt, id) != NK_CallNode) continue;
    const CallPlan p = cplan_refuse(c, id);
    if (p.dispatch != CP_REFUSE) continue;
    if (id < g_ucemit_cap && g_ucemit_np[id]) {
      wrong++;
      fprintf(stderr, "plan-check: refuse-wrong: node %d: plan \"%s\", codegen emitted the call\n", id, p.msg);
    }
    else unr++;
  }
  free(seen);
  fprintf(stderr, "plan-check: refuse: %d ok, %d wrong, %d codegen (%d call, %d shape, %d nomethod,"
                  " %d feature), %d unreached\n",
          ok, wrong, call + shape + nom + feat, call, shape, nom, feat, unr);
}
/* a refused run: the plan readers that served it too (ucall_report's) */
static void refuse_report_at_exit(void) {
  if (g_rf_done) return;
  refuse_report(g_rfc);
  cplan_served_report();
}

/* unsupported / unsupported_feature: the node a codegen refusal names */
static void refuse_at(Compiler *c, int id) {
  if (!g_plan_check || !g_scopes_settled) return;
  if (!g_rfc) { g_rfc = c; atexit(refuse_report_at_exit); }
  g_rf_node = id;
}
static void refuse_observe(const char *msg) {
  if (!g_rfc || g_rf_node < 0) return;
  SP_VEC_ENSURE(g_rfobs, g_rfobs_cap, g_nrfobs + 1, 16);
  g_rfobs[g_nrfobs].id = g_rf_node;
  g_rfobs[g_nrfobs++].msg = sp_xstrdup(msg);
  g_rf_node = -1;
}

/* --plan-check: codegen raises the planned refusal of call `id` where it
   runs, which is the plan served. */
void refuse_served_in_place(Compiler *c, int id, const char *msg) {
  refuse_at(c, id);
  refuse_observe(msg);
}

void ucall_report(Compiler *c) {
  refuse_report(c);
  ucall_resolver_report(c);
  cplan_served_report();
  iter_rows_check();
  pa_report();
  static const char *const via_name[] = { "none", "top", "inst", "cmeth", "super",
                                          "send_blind", "ie", "included", "reopen", "poly" };
  for (int id = 0; id < c->node_cap; id++) {
    const UCallInf *inf = &c->ucall_inf[id];
    const UcallObs *o = id < g_ucobs_cap ? &g_ucobs[id] : NULL;
    int seen = o && o->seen;
    if (inf->via == UC_NONE && !seen) continue;
    /* (a call in the value of a constant the C does not build, cg_prune_unread_pure_consts) */
    if (!seen && cg_const_node_pruned(id)) continue;
    const char *nm = nt_str(c->nt, id, "name");
    char cg[256], in[256];
    ucall_scope_name(c, seen ? o->mi : -1, cg, sizeof cg);
    ucall_scope_name(c, inf->via != UC_NONE ? inf->mi : -1, in, sizeof in);
    const char *vn = inf->via < sizeof via_name / sizeof via_name[0] ? via_name[inf->via] : "?";
    if (inf->via == UC_NONE)
      fprintf(stderr, "plan-check: ucall-unrecorded: node %d %s: codegen %s%s\n", id, nm ? nm : "?", cg,
              (o->flags & UO_ARM) ? " (switch)" : "");
    else if (!seen && inf->via == UC_POLY && id < g_ucemit_cap && g_ucemit[id] == 1)
      fprintf(stderr, "plan-check: ucall-dynamic: node %d %s: inference %s (%s)\n", id, nm ? nm : "?", in, vn);
    else if (!seen && id < g_ucemit_cap && g_ucemit[id] == 2)
      fprintf(stderr, "plan-check: ucall-refused: node %d %s: inference %s (%s)\n", id, nm ? nm : "?", in, vn);
    else if (!seen && !(id < g_ucemit_cap && g_ucemit[id]))
      fprintf(stderr, "plan-check: ucall-unemitted: node %d %s: inference %s (%s)\n", id, nm ? nm : "?", in, vn);
    else if (!seen)
      fprintf(stderr, "plan-check: ucall-unobserved: node %d %s: inference %s (%s)\n", id, nm ? nm : "?", in, vn);
    else if (!(o->flags & (UO_MISS_PLAIN | UO_MISS_RESPEC))) continue;
    else if ((o->flags & UO_ARM) && (o->flags & UO_MATCH))
      fprintf(stderr, "plan-check: ucall-virtual: node %d %s: codegen switch, inference %s (%s)\n", id, nm ? nm : "?", in, vn);
    else if (o->flags & UO_MISS_PLAIN)
      fprintf(stderr, "plan-check: ucall-conflict: node %d %s: codegen %s, inference %s (%s)\n", id, nm ? nm : "?", cg, in, vn);
    else
      fprintf(stderr, "plan-check: ucall-respecialized: node %d %s: codegen %s, inference %s (%s)\n", id, nm ? nm : "?", cg, in, vn);
  }
}

void nd_callee(Compiler *c, int id, int mi, int owner_ci, int add) {
  if (g_plan_check) ucall_observe(c, id, mi, owner_ci, add);
  static int on = -1;
  if (on < 0) on = g_opt_emit_types != NULL;
  if (!on || id < 0 || mi < 0 || mi >= c->nscopes) return;
  Scope *m = &c->scopes[mi];
  if (!m->name || !*m->name) return;
  char ent[256];
  if (owner_ci >= 0 && owner_ci < c->nclasses)
    snprintf(ent, sizeof ent, "%s%s%s", class_ruby_name(c, owner_ci), m->is_cmethod ? "." : "#", m->name);
  else snprintf(ent, sizeof ent, "%s", m->name);
  if (id >= g_nd.target_cap) {
    int ncap = g_nd.target_cap ? g_nd.target_cap : 1024;
    while (ncap <= id) ncap *= 2;
    g_nd.target = sp_xrealloc(g_nd.target, (size_t)ncap * sizeof *g_nd.target);
    memset(g_nd.target + g_nd.target_cap, 0, (size_t)(ncap - g_nd.target_cap) * sizeof *g_nd.target);
    g_nd.target_cap = ncap;
  }
  char *cur = g_nd.target[id];
  if (add && cur) {
    /* a body emitted once per specialization stamps its calls again: one
       entry per arm */
    size_t el = strlen(ent);
    for (const char *p = cur; p; ) {
      const char *q = strchr(p, ',');
      size_t l = q ? (size_t)(q - p) : strlen(p);
      if (l == el && !strncmp(p, ent, el)) return;
      p = q ? q + 1 : NULL;
    }
    size_t cl = strlen(cur);
    cur = sp_xrealloc(cur, cl + 1 + el + 1);
    cur[cl] = ','; memcpy(cur + cl + 1, ent, el + 1);
    g_nd.target[id] = cur;
    return;
  }
  free(cur);
  g_nd.target[id] = sp_xstrdup(ent);
}
/* Every refusal of this run, for --emit-types and the count at the end. */
CgDiagList g_diag;
int g_unsup_mute_lo, g_unsup_mute_hi;
static int unsup_muted(const char *file, int line, const char *msg) {
  for (int i = g_unsup_mute_lo; i < g_unsup_mute_hi && i < g_diag.n; i++) {
    const SpDiag *d = &g_diag.items[i];
    if (d->line == line && !strcmp(d->msg, msg) && (!d->file == !file) && (!file || !strcmp(d->file, file))) return 1;
  }
  return 0;
}
static void diag_record(const char *file, int line, const char *msg) {
  SP_VEC_ENSURE(g_diag.items, g_diag.cap, g_diag.n + 1, 16);
  g_diag.items[g_diag.n].file = file ? sp_xstrdup(file) : NULL;
  g_diag.items[g_diag.n].line = line;
  g_diag.items[g_diag.n].msg = sp_xstrdup(msg);
  g_diag.n++;
}
/* A deferred method or statement reports the most recent refusal of its
   own attempt. A failed retry can also leave no new diagnostic. */
void format_refusal_since(int first, char *msg, size_t cap) {
  if (g_diag.n <= first) { snprintf(msg, cap, "refused at compile time"); return; }
  const SpDiag *d = &g_diag.items[g_diag.n - 1];
  if (d->line > 0) snprintf(msg, cap, "%s:%d: %s", d->file ? d->file : "?", d->line, d->msg);
  else snprintf(msg, cap, "%s", d->msg);
}

/* Drop [first, end), keeping any diagnostics of a successful finer retry. */
void discard_refusals(int first, int end) {
  if (first == end) return;
  for (int i = first; i < end; i++) {
    free((char *)g_diag.items[i].file);
    free((char *)g_diag.items[i].msg);
  }
  if (end < g_diag.n)
    memmove(g_diag.items + first, g_diag.items + end, sizeof *g_diag.items * (size_t)(g_diag.n - end));
  g_diag.n -= end - first;
}
/* Report one refusal and leave: back to the driver's recovery point when one
   is armed (the unit is abandoned), else out of the process. */
static __attribute__((noreturn)) void unsup_leave(const char *file, int line, const char *msg) {
  diag_record(file, line, msg);
  if (g_unsup.quiet && collect_mode() && g_unsup.armed) longjmp(g_unsup.recover, 1);
  if (!unsup_muted(file, line, msg)) {
    refuse_observe(msg);
    if (line > 0) fprintf(stderr, "spinel: %s:%d: %s\n", file, line, msg);
    else fprintf(stderr, "spinel: %s\n", msg);
  }
  if (collect_mode() && g_unsup.armed) longjmp(g_unsup.recover, 1);
  exit(1);
}
/* The .rb position the parser stamped on `id`, or line 0. */
const char *unsup_pos(Compiler *c, int id, int *line) {
  *line = (int)nt_int(c->nt, id, "node_line", 0);
  int fid = (int)nt_int(c->nt, id, "node_file", 0);
  const char *file = nt_file_path(c->nt, fid);
  if (!file || !*file) file = c->nt->source_file;
  if (!file || !*file) file = "source.rb";
  return file;
}

/* The compile-time warning of a call CRuby answers that no route of the
   compiler took (cplan_unrouted): `what` names the CRuby method. Once per
   node, and never while a silent probe tries an emission -- the probe's text
   is dropped, and the emission that is kept warns. A node the compiler made
   with no position of its own (a hidden method's call behind a mixin's
   copies) warns at the def its method was made from, the user's site that
   caused it, and where that has none either, with the bare text, so every
   such call warns; a site's warning (the bare text's, by what) is printed
   once, however many copies of its call warn. */
void warn_unrouted_call(Compiler *c, int id, const char *what) {
  if (g_unsup.probe || id < 0) return;
  if (id >= c->unrouted_warned_n) {
    int n = c->nt->count > id ? c->nt->count : id + 1;
    unsigned char *g = sp_xrealloc(c->unrouted_warned, (size_t)n);
    memset(g + c->unrouted_warned_n, 0, (size_t)(n - c->unrouted_warned_n));
    c->unrouted_warned = g;
    c->unrouted_warned_n = n;
  }
  if (c->unrouted_warned[id]) return;
  c->unrouted_warned[id] = 1;
  int ln; const char *file = unsup_pos(c, id, &ln);
  const Scope *sc = ln > 0 ? NULL : comp_scope_of(c, id);
  if (sc && sc->def_node >= 0) file = unsup_pos(c, sc->def_node, &ln);
  int len = ln > 0 ? snprintf(NULL, 0, "%s:%d: %s", file, ln, what) : (int)strlen(what);
  char *site = sp_xmalloc((size_t)len + 1);
  if (ln > 0) snprintf(site, (size_t)len + 1, "%s:%d: %s", file, ln, what);
  else memcpy(site, what, (size_t)len + 1);
  for (int i = 0; i < c->unrouted_nsites; i++)
    if (!strcmp(c->unrouted_sites[i], site)) { free(site); return; }
  char **g = sp_xrealloc(c->unrouted_sites, sizeof *g * (size_t)(c->unrouted_nsites + 1));
  c->unrouted_sites = g;
  c->unrouted_sites[c->unrouted_nsites++] = site;
  if (ln > 0) fprintf(stderr, "spinel: %s:%d: warning: %s is not supported (raises NotImplementedError when reached)\n", file, ln, what);
  else fprintf(stderr, "spinel: warning: %s is not supported (raises NotImplementedError when reached)\n", what);
}

/* An override can be an expression or an unrooted temporary. Reuse an
   owner only for an unchanged read of its live slot. A conversion can
   allocate a new object even if the original receiver is held. */
static int recv_read_held(Compiler *c, int recv, const char *text) {
  const char *held = view_held_text(recv);
  return (held && text && sp_streq(held, text)) || head_held_read(c, recv, text) >= 0;
}

/* Open a statement expression around a call that needs its receiver
   across the arguments. Keep receiver preludes in their original order. */
int hold_recv_open(Compiler *c, int recv, TyKind type, Buf *b, Buf *rb) {
  Buf rx = {0};
  if (type == TY_POLY) emit_boxed(c, recv, &rx); else emit_expr(c, recv, &rx);
  if (recv_read_held(c, recv, rx.p)) {
    *rb = rx;
    return 0;
  }
  int t = ++g_tmp;
  buf_puts(b, "({ ");
  emit_ctype(c, type, b);
  buf_printf(b, " _t%d = %s; ", t, rx.p ? rx.p : "");
  emit_gc_root_tmp_refs(c, type, t, b);
  buf_puts(b, " ");
  free(rx.p);
  *rb = (Buf){0};
  buf_printf(rb, "_t%d", t);
  return 1;
}

static void buf_grow(Buf *b, size_t need) {
  size_t nc = b->cap ? b->cap * 2 : 256;
  while (nc < need) nc *= 2;
  b->p = sp_xrealloc(b->p, nc);
  b->cap = nc;
}
void buf_reserve(Buf *b, size_t extra) {
  size_t need = b->len + extra + 1;
  if (need > b->cap) buf_grow(b, need);
}
void buf_putn(Buf *b, const char *s, size_t n) {
  if (b->len + n + 1 > b->cap) buf_grow(b, b->len + n + 1);
  if (n) memcpy(b->p + b->len, s, n);
  b->len += n;
  b->p[b->len] = '\0';
}
void buf_puts(Buf *b, const char *s) { buf_putn(b, s, strlen(s)); }
/* Remove `n` bytes at `off`. Used to take back a prologue line the emitter had
   to write before it could know whether the body would need it. */
void buf_erase(Buf *b, size_t off, size_t n) {
  if (off > b->len || n == 0) return;
  if (off + n > b->len) n = b->len - off;
  memmove(b->p + off, b->p + off + n, b->len - off - n);
  b->len -= n;
  b->p[b->len] = '\0';
}
/* Remove the n ranges r (each at most once, in any order; overlapping or
   repeated ranges count as one span) in one pass: the text between them
   moves once, however many ranges come before it. */
static int buf_range_cmp(const void *x, const void *y) {
  size_t a = ((const BufRange *)x)->off, b = ((const BufRange *)y)->off;
  return a < b ? -1 : a > b ? 1 : 0;
}
void buf_erase_ranges(Buf *b, BufRange *r, int n) {
  if (n <= 0 || !b->p) return;
  if (n > 1) qsort(r, (size_t)n, sizeof *r, buf_range_cmp);
  size_t w = r[0].off < b->len ? r[0].off : b->len, rd = w;
  for (int i = 0; i < n; i++) {
    size_t lo = r[i].off < b->len ? r[i].off : b->len;
    size_t hi = r[i].len > b->len - lo ? b->len : lo + r[i].len;
    if (lo > rd) { memmove(b->p + w, b->p + rd, lo - rd); w += lo - rd; rd = lo; }
    if (hi > rd) rd = hi;
  }
  if (rd < b->len) { memmove(b->p + w, b->p + rd, b->len - rd); w += b->len - rd; }
  b->len = w;
  b->p[b->len] = '\0';
}
/* Insert `text` into `b` at byte offset `at` (at most its length). */
void buf_insert_at(Buf *b, size_t at, const char *text) {
  if (!text || !text[0]) return;
  if (at > b->len) at = b->len;
  size_t tlen = strlen(text);
  if (b->p && text >= b->p && text < b->p + b->cap) {
    char *copy = sp_xmalloc(tlen + 1);
    memcpy(copy, text, tlen + 1);
    buf_insert_at(b, at, copy);
    free(copy);
    return;
  }
  if (b->len + tlen + 1 > b->cap) buf_grow(b, b->len + tlen + 1);
  memmove(b->p + at + tlen, b->p + at, b->len - at);
  memcpy(b->p + at, text, tlen);
  b->len += tlen;
  b->p[b->len] = '\0';
}
/* Fast direct formatter for the specifiers codegen uses almost exclusively
   (%s, %d, %u, %c, %%, %lld, %ld, %zu, %.*s); rolls back and falls back to
   vsnprintf on anything else (width, flags, floats, hex, NULL, self-alias). */
static void buf_vappendf(Buf *b, const char *fmt, va_list ap) {
  va_list aq;
  va_copy(aq, ap);
  size_t start_len = b->len;
  const char *p = fmt;
  while (*p) {
    const char *q = p;
    while (*q && *q != '%') q++;
    if (q > p) {
      size_t n = (size_t)(q - p);
      if (b->len + n + 1 > b->cap) buf_grow(b, b->len + n + 1);
      memcpy(b->p + b->len, p, n);
      b->len += n;
    }
    if (!*q) break;
    p = q + 1;
    char ch = *p++;
    if (ch == 's') {
      const char *s = va_arg(ap, const char *);
      if (!s || (b->p && s >= b->p && s < b->p + b->cap)) goto fallback;
      size_t n = strlen(s);
      if (b->len + n + 1 > b->cap) buf_grow(b, b->len + n + 1);
      memcpy(b->p + b->len, s, n);
      b->len += n;
    } else if (ch == 'd') {
      int v = va_arg(ap, int);
      char num[24];
      unsigned int u = v < 0 ? (0u - (unsigned int)v) : (unsigned int)v;
      int k = 0;
      do { num[k++] = (char)('0' + (u % 10u)); u /= 10u; } while (u);
      if (v < 0) num[k++] = '-';
      if (b->len + (size_t)k + 1 > b->cap) buf_grow(b, b->len + (size_t)k + 1);
      char *dst = b->p + b->len;
      for (int i = 0; i < k; i++) dst[i] = num[k - 1 - i];
      b->len += (size_t)k;
    } else if (ch == 'c') {
      char c = (char)va_arg(ap, int);
      if (b->len + 2 > b->cap) buf_grow(b, b->len + 2);
      b->p[b->len++] = c;
    } else if (ch == '%') {
      if (b->len + 2 > b->cap) buf_grow(b, b->len + 2);
      b->p[b->len++] = '%';
    } else if (ch == 'u') {
      unsigned int u = va_arg(ap, unsigned int);
      char num[24];
      int k = 0;
      do { num[k++] = (char)('0' + (u % 10u)); u /= 10u; } while (u);
      if (b->len + (size_t)k + 1 > b->cap) buf_grow(b, b->len + (size_t)k + 1);
      char *dst = b->p + b->len;
      for (int i = 0; i < k; i++) dst[i] = num[k - 1 - i];
      b->len += (size_t)k;
    } else if (ch == 'l' && p[0] == 'l' && p[1] == 'd') {
      p += 2;
      long long v = va_arg(ap, long long);
      char num[32];
      unsigned long long u = v < 0 ? (0ULL - (unsigned long long)v) : (unsigned long long)v;
      int k = 0;
      do { num[k++] = (char)('0' + (u % 10ULL)); u /= 10ULL; } while (u);
      if (v < 0) num[k++] = '-';
      if (b->len + (size_t)k + 1 > b->cap) buf_grow(b, b->len + (size_t)k + 1);
      char *dst = b->p + b->len;
      for (int i = 0; i < k; i++) dst[i] = num[k - 1 - i];
      b->len += (size_t)k;
    } else if (ch == 'l' && p[0] == 'd') {
      p += 1;
      long v = va_arg(ap, long);
      char num[32];
      unsigned long u = v < 0 ? (0UL - (unsigned long)v) : (unsigned long)v;
      int k = 0;
      do { num[k++] = (char)('0' + (u % 10UL)); u /= 10UL; } while (u);
      if (v < 0) num[k++] = '-';
      if (b->len + (size_t)k + 1 > b->cap) buf_grow(b, b->len + (size_t)k + 1);
      char *dst = b->p + b->len;
      for (int i = 0; i < k; i++) dst[i] = num[k - 1 - i];
      b->len += (size_t)k;
    } else if (ch == 'z' && p[0] == 'u') {
      p += 1;
      size_t u = va_arg(ap, size_t);
      char num[32];
      int k = 0;
      do { num[k++] = (char)('0' + (u % 10u)); u /= 10u; } while (u);
      if (b->len + (size_t)k + 1 > b->cap) buf_grow(b, b->len + (size_t)k + 1);
      char *dst = b->p + b->len;
      for (int i = 0; i < k; i++) dst[i] = num[k - 1 - i];
      b->len += (size_t)k;
    } else if (ch == '.' && p[0] == '*' && p[1] == 's') {
      p += 2;
      int prec = va_arg(ap, int);
      const char *s = va_arg(ap, const char *);
      if (!s || prec < 0 || (b->p && s >= b->p && s < b->p + b->cap)) goto fallback;
      size_t n = strnlen(s, (size_t)prec);
      if (b->len + n + 1 > b->cap) buf_grow(b, b->len + n + 1);
      if (n) memcpy(b->p + b->len, s, n);
      b->len += n;
    } else {
      goto fallback;
    }
  }
  if (!b->p) buf_grow(b, 1);
  b->p[b->len] = '\0';
  va_end(aq);
  return;

fallback:
  b->len = start_len;
  if (b->p) b->p[start_len] = '\0';
  {
    char tmp[512];
    va_list ar;
    va_copy(ar, aq);
    int n = vsnprintf(tmp, sizeof(tmp), fmt, ar);
    va_end(ar);
    if (n >= 0) {
      if ((size_t)n < sizeof(tmp)) {
        buf_putn(b, tmp, (size_t)n);
      } else {
        char *big = sp_xmalloc((size_t)n + 1);
        vsnprintf(big, (size_t)n + 1, fmt, aq);
        buf_putn(b, big, (size_t)n);
        free(big);
      }
    }
  }
  va_end(aq);
}
/* Replace `b`'s text with the formatted one, reusing its storage. */
void buf_vsetf(Buf *b, const char *fmt, va_list ap) {
  b->len = 0;
  buf_vappendf(b, fmt, ap);
}
void buf_setf(Buf *b, const char *fmt, ...) {
  va_list ap; va_start(ap, fmt);
  buf_vsetf(b, fmt, ap);
  va_end(ap);
}
void buf_printf(Buf *b, const char *fmt, ...) {
  va_list ap; va_start(ap, fmt);
  buf_vappendf(b, fmt, ap);
  va_end(ap);
}
int  g_indent = 0;
/* Node id whose safe-nav (&.) guard is already emitted; the re-entrant
   emit_call skips the guard block for exactly this node. */
/* g_sn_skip lives in g_cg.arm (codegen_internal.h) */
/* poly-dispatch builtin-arm re-entry marker: the call node whose dispatch is
   currently emitting its builtin-container arm, so the re-entered emission
   does not build the same dispatch again (#3459). */
/* Node whose Class-tag dispatch is emitting its non-Class arm, so the
   re-entered emission takes the ordinary path instead of rebuilding it. */
/* True if evaluating the subtree at `id` may allocate (and so may trigger
   a GC): any call, container literal, lambda, string, symbol or regexp
   interpolation, or a read of the last match qualifies -- `$~` builds its
   MatchData, $` and $' their String; $& and $+ are reads, counted with
   them. Operand ordering also uses this walk: even a call that cannot
   collect can raise before the next operand runs. */
static NtWalkAction subtree_allocates_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  Compiler *c = ud;
  if (!nt_type(nt, id)) return NT_WALK_SKIP;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_CallNode || k == NK_ArrayNode ||
      nt_is_hash_kind(k) ||
      k == NK_InterpolatedStringNode || k == NK_InterpolatedSymbolNode ||
      k == NK_InterpolatedRegularExpressionNode || k == NK_BackReferenceReadNode ||
      k == NK_LambdaNode || k == NK_SuperNode ||
      k == NK_ForwardingSuperNode || k == NK_YieldNode)
    return NT_WALK_STOP;
  /* A heap Range allocates even when both ends are bare reads. For a
     by-value Range, keep walking its ends for allocations of their own. */
  if (k == NK_RangeNode) {
    Repr r = repr_of(c, id);
    if (r.kind == RK_PTR || r.kind == RK_BOXED) return NT_WALK_STOP;
  }
  /* Prism reads the match globals as plain globals as often as not. */
  if (k == NK_GlobalVariableReadNode) {
    const char *nm = nt_str(nt, id, "name");
    return (nm && (sp_streq(nm, "$~") || sp_streq(nm, "$`") || sp_streq(nm, "$'")))
           ? NT_WALK_STOP : NT_WALK_SKIP;
  }
  /* A NUL-containing (binary) string literal does not lower to an immortal
     rodata pointer: it allocates a heap string via sp_str_from_bytes (every
     evaluation when unfrozen, or once to fill a call-site cache when frozen).
     Either path can trigger a GC, so it must count as an allocating sibling
     so the operand-rooting logic protects a fresh operand next to it. A plain
     (NUL-free) literal is rodata: a frozen one's handle is its static object,
     and an unfrozen one read as bytes allocates nothing. An unfrozen literal
     read as a handle does allocate a new String at each evaluation, which
     this answer, asked without the slot that reads it, does not see; the
     compiler's own literals that are operands are frozen for that reason. */
  if (k == NK_StringNode) {
    const char *sc = nt_str(nt, id, "content");
    return (sc && nt_str_len(nt, id, "content") > strlen(sc)) ? NT_WALK_STOP : NT_WALK_SKIP;
  }
  /* A Rational literal past sp_int is built as the big Rational each time it
     is read (sp_box_brat); any other is an sp_Rational value, boxed each
     time it is read where --int-overflow=promote holds it boxed
     (sp_promote_rat_box): `x - 0.5r` left x's fresh Rational unrooted. */
  if (k == NK_RationalNode)
    return (nt_int(nt, id, "rat_big", 0) != 0 || (g_promote_mode && an_rat_boxed(id)))
           ? NT_WALK_STOP : NT_WALK_SKIP;
  return NT_WALK_CONTINUE;
}
int subtree_allocates(Compiler *c, int id) {
  return nt_walk_preorder(c->nt, id, subtree_allocates_cb, c);
}
/* The same question as the callers ask it. "Cannot allocate" is what lets a
   caller leave a sibling temp unrooted, so that answer is a decision
   (src/decide.c), keyed at the operand: a refused one is treated as
   allocating, which every caller answers with the root or the ordered temp
   it gives an operand that does allocate. */
int subtree_may_allocate(Compiler *c, int id) {
  if (subtree_allocates(c, id)) return 1;
  return id >= 0 && !decide_node(c->nt, id, "no-alloc", NULL);
}
/* subtree_may_allocate, excluding a node the binder already ran into a temp:
   reading its temp allocates nothing, though its evaluation did. Reading a
   String handle slot (sp_strbuf_read) borrows the live buffer and allocates
   nothing either. */
int operand_may_allocate(Compiler *c, int id) {
  int inner = nt_paren_single(c->nt, id);
  /* a node the binder ran into a temp first is read as that temp, which
     allocates nothing, whatever its subtree does */
  if (view_ran_first(id) || (inner >= 0 && view_ran_first(inner))) return 0;
  return subtree_may_allocate(c, id);
}
/* True if evaluating the subtree at `id` can be observed by, or can observe,
   a sibling argument's evaluation: any call (a user method, a mutating builtin,
   or an index read of a container someone else may write) or an assignment.
   Ruby fixes argument evaluation to left-to-right; C leaves a call's operand
   order unspecified, so such arguments have to be sequenced into temps. */
/* A builtin operator over scalars (`x + i`, `n < 3`) computes a value and
   touches nothing reachable, so no sibling argument can observe when it ran.
   It is a CallNode all the same, and counting it as an effect sequenced
   `cell_get(cells, x + ix, y + iy)` into temps for an ordering nobody can
   see -- 12% on the life benchmark. Gated on both the result and the
   receiver being scalar, so a user class's own `+` and `Array#<<` are
   effects as before. */
int call_is_scalar_op(Compiler *c, int id) {
  static const char *const OPS[] = {
    "+","-","*","/","%","**","<",">","<=",">=","==","!=","<=>","&","|","^","<<",">>", NULL };
  const char *nm = nt_str(c->nt, id, "name");
  if (!nm) return 0;
  int hit = 0;
  for (int i = 0; OPS[i] && !hit; i++) if (sp_streq(nm, OPS[i])) hit = 1;
  if (!hit) return 0;
  if (nt_ref(c->nt, id, "block") >= 0) return 0;
  int recv = nt_ref(c->nt, id, "receiver");
  if (recv < 0) return 0;
  TyKind rt = repr_as_ty(c, recv), vt = repr_as_ty(c, id);
  int scalar_r = (rt == TY_INT || rt == TY_FLOAT || rt == TY_BOOL);
  int scalar_v = (vt == TY_INT || vt == TY_FLOAT || vt == TY_BOOL);
  return scalar_r && scalar_v;
}
/* call_is_scalar_op asks the receiver and the result, not the operand. An
   Integer's or a Float's operator hands an operand of another class to that
   operand's own coerce, to_int or ==, the program's code, so a reader asks
   one of these too. */
/* ...whose one operand is a number or a boolean: what a plain C value and a
   format argument take, with no conversion that could allocate. */
int scalar_op_over_scalars(Compiler *c, int id) {
  int ac = 0;
  const int *av = call_args(c->nt, id, &ac);
  TyKind t = ac == 1 ? repr_as_ty(c, av[0]) : TY_UNKNOWN;
  return call_is_scalar_op(c, id) && (t == TY_INT || t == TY_FLOAT || t == TY_BOOL);
}
/* ...of Integers and Floats alone, the receiver and every operand: the
   operators the pure-argument walks take (arg_runs_nothing). */
int scalar_op_over_numbers(Compiler *c, int id) {
  if (!call_is_scalar_op(c, id) || repr_as_ty(c, nt_ref(c->nt, id, "receiver")) == TY_BOOL) return 0;
  int ac = 0;
  const int *av = call_args(c->nt, id, &ac);
  for (int i = 0; i < ac; i++)
    if (repr_as_ty(c, av[i]) != TY_INT && repr_as_ty(c, av[i]) != TY_FLOAT) return 0;
  return 1;
}
/* ...whose operand reaches no method of the program's: `1 << obj` runs
   obj.to_int and `1 | obj` obj.coerce, the calls the implicit-call table
   names, when the program defines one and the operand may be its object
   (ic_node_may_call_program). What the operand-order record and the pure
   walk take. */
int scalar_op_runs_no_code(Compiler *c, int id) {
  return call_is_scalar_op(c, id) && !ic_node_may_call_program(c, id);
}
/* Can a builtin operator over scalars (call_is_scalar_op) raise? A
   quotient of two Integers and any modulo (a Float one too) raise
   ZeroDivisionError at a divisor that may be zero, which only a nonzero
   literal rules out; an Integer power raises for an exponent too large
   (ArgumentError) and for 0 ** -1; any operator but == and != raises for
   an operand that can be nil. The rest (+, -, * and the comparisons and
   bit operators) answer for every Integer and Float. */
int scalar_op_may_raise(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver"), ac = 0;
  const int *av = call_args(nt, id, &ac);
  int arg = ac == 1 ? av[0] : -1;
  if (!is_eq_or_ne(nm) && (node_may_be_nil(c, recv) || node_may_be_nil(c, arg))) return 1;
  TyKind rt = repr_as_ty(c, recv), at = arg >= 0 ? repr_as_ty(c, arg) : TY_UNKNOWN;
  int fl = rt == TY_FLOAT || at == TY_FLOAT;
  if (is_pow_op(nm)) return !fl;
  if (!is_div_or_mod(nm) || (fl && !is_mod_operator(nm))) return 0;
  NodeKind k = arg >= 0 ? nt_kind(nt, arg) : NK_NilNode;
  if (k == NK_IntegerNode) return !nt_str(nt, arg, "bigval") && nt_int(nt, arg, "value", 0) == 0;
  if (k == NK_FloatNode) return strtod(nt_content(nt, arg) ? nt_content(nt, arg) : "0", NULL) == 0.0;
  return 1;
}

/* Does a subtree hold an operator over scalars that can raise
   (scalar_op_may_raise: `1 / n`, `x % 0.0`, `2 ** e`)? */
static NtWalkAction operand_op_may_raise_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  Compiler *c = (Compiler *)ud;
  if (nt_kind(nt, id) == NK_CallNode && call_is_scalar_op(c, id) && scalar_op_may_raise(c, id))
    return NT_WALK_STOP;
  return NT_WALK_CONTINUE;
}
int operand_op_may_raise(Compiler *c, int id) {
  return nt_walk_preorder(c->nt, id, operand_op_may_raise_cb, c);
}
/* ...or, for an argument of sub and gsub, a class variable, constant or Range literal that may raise too */
static NtWalkAction sub_operand_may_raise_cb(const NodeTable *nt, int id, int depth, void *ud) {
  Compiler *c = (Compiler *)ud;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_ClassVariableReadNode && cvar_read_may_raise(c, id))
    return NT_WALK_STOP;
  if (nt_kind_is_constant(k))
    return an_const_read_may_raise(c, id) ? NT_WALK_STOP : NT_WALK_SKIP;
  if (k == NK_RangeNode && !nt_range_lit_builds(nt, id)) {
    int l = nt_ref(nt, id, "left"), r = nt_ref(nt, id, "right");
    TyKind lt = l >= 0 ? repr_as_ty(c, l) : TY_NIL;
    TyKind rt = r >= 0 ? repr_as_ty(c, r) : TY_NIL;
    if (lt != TY_NIL && rt != TY_NIL && !(lt == TY_INT && rt == TY_INT) && !(ty_is_string(lt) && ty_is_string(rt)))
      return NT_WALK_STOP;
  }
  return operand_op_may_raise_cb(nt, id, depth, ud);
}
int sub_operand_may_raise(Compiler *c, int id) {
  return nt_walk_preorder(c->nt, id, sub_operand_may_raise_cb, c);
}
/* The block of a call to a builtin that leaves it unused (Array#slice), so
   the call is typed and emitted as the one without it: a literal block, or
   a forwarded `&b` whose operand runs nothing. -1 for any other. */
int call_unused_block(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int blk = nt_ref(nt, id, "block");
  if (blk < 0) return -1;
  if (nt_kind(nt, blk) == NK_BlockNode) return blk;
  return nt_kind(nt, blk) == NK_BlockArgumentNode && !subtree_has_side_effect(c, blk) ? blk : -1;
}

/* Does a `case` test its subject against a Regexp (`when /x/`, `when PAT`
 of a Regexp)? The test writes the match state ($~ and its kin), which a
 later sibling reads (`def m(a = (case s when /x/ then 1 end), b = $~)`):
 an effect with no call in the tree. */
static int case_tests_regexp(Compiler *c, int id) {
const NodeTable *nt = c->nt;
int nw = 0; const int *whens = nt_arr(nt, id, "conditions", &nw);
for (int w = 0; w < nw; w++) {
  int wc = 0; const int *conds = nt_arr(nt, whens[w], "conditions", &wc);
  for (int i = 0; i < wc; i++) {
    NodeKind ck = nt_kind(nt, conds[i]);
    if (ck == NK_RegularExpressionNode || ck == NK_InterpolatedRegularExpressionNode ||
        repr_as_ty(c, conds[i]) == TY_REGEX)
      return 1;
  }
}
return 0;
}

/* See codegen_internal.h. */
static int node_has_side_effect(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_NONE) return 0;
  if (view_const_read_done(c, id)) return 0;
  ConstReadEffect ce = an_const_read_effect(c, id);
  if (ce.class_presence || ce.mixin_guard) return 1;
  if (k == NK_ConstantPathNode && an_const_read_effect(c, nt_ref(nt, id, "parent")).presence != NULL) return 1;
  if (nt_is_super_kind(k) ||
      k == NK_YieldNode || nt_is_write_kind(k))
    return 1;
  /* A bare constructor is unobservable only when lookup cannot
     raise for visibility. A builtin operator over
     scalars is none where its operand's implicit call (to_int, coerce)
     reaches no method of the program's (scalar_op_runs_no_code) */
  if (k == NK_CallNode && !scalar_op_runs_no_code(c, id) &&
      (!node_is_empty_container(c, id) || !cplan_builtin_new_fast(c, id, nt_ref(c->nt, id, "receiver")))) return 1;
  if (k == NK_CaseNode && case_tests_regexp(c, id)) return 1;
  return -1;
}
static NtWalkAction subtree_has_side_effect_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)nt; (void)depth;
  int own = node_has_side_effect((Compiler *)ud, id);
  if (own > 0) return NT_WALK_STOP;
  return own == 0 ? NT_WALK_SKIP : NT_WALK_CONTINUE;
}
int subtree_has_side_effect(Compiler *c, int id) {
  return nt_walk_preorder(c->nt, id, subtree_has_side_effect_cb, c);
}
/* A value that is no Array or Hash, and whose methods run no code of the
   program's. */
static int node_is_plain_scalar(Compiler *c, int id) {
  TyKind t = repr_as_ty(c, id);
  return repr_of(c, id).kind != RK_BOXED && ty_runs_no_code(t) && !ty_is_array(t);
}
/* A builtin's method, handed only plain values, that leaves every Array and
   Hash as it is: any on a scalar, a read of an Array of scalars, or a
   lookup in a Hash with such keys and no default block to run. */
static int builtin_call_keeps_objects(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (!nm || recv < 0 || nt_ref(nt, id, "block") >= 0 || is_send_family(nm)) return 0;
  TyKind rt = repr_as_ty(c, recv);
  if (repr_of(c, recv).kind == RK_BOXED) return 0;
  if (ty_is_hash(rt)) {
    static const char *const LOOKUP[] = { "fetch", "key?", "has_key?", "include?", "member?", "size", "length", "empty?", "keys", NULL };
    if (!ty_runs_no_code(ty_hash_key(rt)) ||
        !(is_aref_name(nm) ? !prog_has_hash_default_block(c) : str_in(nm, LOOKUP))) return 0;
  }
  else if (!ty_runs_no_code(rt) || (ty_is_array(rt) && !bop_name_has_reader(nm, BOP_READ_ARRAY_INTACT))) return 0;
  if (cplan_has_method(c, id, -1, nm, CT_TOP) || any_class_defines(c, nm)) return 0;
  int ac;
  const int *av = nt_call_args(nt, id, &ac);
  for (int i = 0; i < ac; i++)
    if (nt_is_nonpos_arg_kind(nt_kind(nt, av[i])) || nt_kind(nt, av[i]) == NK_SplatNode ||
        !ty_runs_no_code(repr_as_ty(c, av[i]))) return 0;
  return 1;
}
static NtWalkAction subtree_may_change_object_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  Compiler *c = ud;
  NodeKind k = nt_kind(nt, id);
  /* (a value that ran ahead runs no more, and a lambda's body not yet) */
  if (k == NK_LambdaNode || view_ran_first(id)) return NT_WALK_SKIP;
  if (ic_node_may_call_program(c, id)) return NT_WALK_STOP;
  int own = node_has_side_effect(c, id);
  if (own <= 0) return own == 0 ? NT_WALK_SKIP : NT_WALK_CONTINUE;
  if (nt_is_var_write_kind(k)) {
    /* `x <<= v` appends to the Array x holds */
    const char *op = nt_str(nt, id, "binary_operator");
    return op && sp_streq(op, "<<") && !node_is_plain_scalar(c, id) ? NT_WALK_STOP : NT_WALK_CONTINUE;
  }
  if (k == NK_CallNode && (order_call_runs_no_code(c, id) || builtin_call_keeps_objects(c, id))) return NT_WALK_CONTINUE;
  return NT_WALK_STOP;
}
/* See codegen_internal.h. */
int subtree_may_change_object(Compiler *c, int id) {
  return nt_walk_preorder(c->nt, id, subtree_may_change_object_cb, c);
}
/* See analyze_internal.h. */
static NtWalkAction subtree_may_raise_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  Compiler *c = (Compiler *)ud;
  NodeKind k = nt_kind(nt, id);
  /* (a constant's own implied call is the const_missing of a miss) */
  if (nt_kind_is_constant(k)) return an_const_read_may_raise(c, id) ? NT_WALK_STOP : NT_WALK_SKIP;
  if (k == NK_ClassVariableReadNode || nt_implied_calls(nt, id, NULL, 0) > 0) return NT_WALK_STOP;
  if (k == NK_CallNode && call_is_scalar_op(c, id) && scalar_op_may_raise(c, id)) return NT_WALK_STOP;
  if (k == NK_RangeNode && !nt_range_lit_builds(nt, id)) return NT_WALK_STOP;
  return NT_WALK_CONTINUE;
}
int subtree_may_raise(Compiler *c, int id) {
  return nt_walk_preorder(c->nt, id, subtree_may_raise_cb, c);
}
/* See compiler.h. A write names the variable; a call on self follows the
   one method the classes from `cls` down define for it, up to a few calls
   deep; anything else that runs code of the program's -- a call on another
   object, a yield, a super, a block, a scalar operator over an operand whose
   to_int or coerce is the program's (scalar_op_runs_no_code) -- may write
   any. */
int node_ivar_writes(Compiler *c, int id, int cls, int depth, IvarWriteFn add, void *ctx) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_NONE) return 0;
  if (nt_is_ivar_assign_kind(k)) {
    const char *wn = nt_str(nt, id, "name");
    if (!wn || add(ctx, wn)) return 1;
  }
  if (k == NK_SuperNode || k == NK_ForwardingSuperNode || k == NK_YieldNode ||
      k == NK_BlockNode || k == NK_LambdaNode || k == NK_BlockArgumentNode)
    return 1;
  if (k == NK_CallNode && !scalar_op_runs_no_code(c, id)) {
    int recv = nt_ref(nt, id, "receiver");
    const char *nm = nt_str(nt, id, "name");
    if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) return 1;
    int mi = cls >= 0 && nm && depth < 3 ? cplan_method_target(c, id, cls, nm, 0, NULL) : -1;
    if (mi < 0 || c->scopes[mi].def_node < 0 || dispatch_impl_count(c, id, cls, nm) != 1) return 1;
    /* the body, and the parameters' defaults, which run in the callee for
       an argument the call leaves out (`def nxt(step = set(6))`) */
    if (subtree_ivar_writes(c, nt_ref(nt, c->scopes[mi].def_node, "parameters"), cls, depth + 1, add, ctx)) return 1;
    if (subtree_ivar_writes(c, nt_ref(nt, c->scopes[mi].def_node, "body"), cls, depth + 1, add, ctx)) return 1;
  }
  return -1;
}
typedef struct { Compiler *c; int cls, depth; IvarWriteFn add; void *ctx; } IvarWriteWalkCtx;
static NtWalkAction subtree_ivar_writes_cb(const NodeTable *nt, int id, int d, void *ud) {
  (void)nt; (void)d;
  IvarWriteWalkCtx *u = (IvarWriteWalkCtx *)ud;
  int own = node_ivar_writes(u->c, id, u->cls, u->depth, u->add, u->ctx);
  if (own > 0) return NT_WALK_STOP;
  return own == 0 ? NT_WALK_SKIP : NT_WALK_CONTINUE;
}
int subtree_ivar_writes(Compiler *c, int id, int cls, int depth, IvarWriteFn add, void *ctx) {
  IvarWriteWalkCtx u = { c, cls, depth, add, ctx };
  return nt_walk_preorder(c->nt, id, subtree_ivar_writes_cb, &u);
}
/* the one name asked: stop at its write */
static int ivar_write_is(void *iv, const char *wn) {
  return sp_streq(wn, (const char *)iv);
}
int subtree_may_write_ivar(Compiler *c, int id, const char *iv, int cls, int depth) {
  return subtree_ivar_writes(c, id, cls, depth, ivar_write_is, (void *)iv);
}
int  g_tmp = 0;

/* The unit tag and the names it hands out (codegen_internal.h). */
char g_unit_tag[UNIT_TAG_MAX] = "prog";
static int unit_local;                 /* uid_new's count in the current unit */
static char **unit_tags; static int unit_tags_n, unit_tags_cap;   /* every tag begun */
static int *unit_tag_slot; static int unit_tag_slots;             /* open addressing over it */
static char **uid_names; static int uid_n, uid_cap;

static unsigned unit_fnv(const char *s) { return sp_strhash(s); }
static int unit_tag_find(const char *t) {
  if (!unit_tag_slots) return -1;
  for (int i = (int)(unit_fnv(t) & (unsigned)(unit_tag_slots - 1)); unit_tag_slot[i] >= 0; i = (i + 1) & (unit_tag_slots - 1))
    if (sp_streq(unit_tags[unit_tag_slot[i]], t)) return unit_tag_slot[i];
  return -1;
}
static void unit_tag_add(const char *t) {
  if ((unit_tags_n + 1) * 2 > unit_tag_slots) {
    int ns = unit_tag_slots ? unit_tag_slots * 2 : 256;
    free(unit_tag_slot);
    unit_tag_slot = sp_xmalloc(sizeof(int) * (size_t)ns);
    for (int i = 0; i < ns; i++) unit_tag_slot[i] = -1;
    unit_tag_slots = ns;
    for (int k = 0; k < unit_tags_n; k++) {
      int i = (int)(unit_fnv(unit_tags[k]) & (unsigned)(ns - 1));
      while (unit_tag_slot[i] >= 0) i = (i + 1) & (ns - 1);
      unit_tag_slot[i] = k;
    }
  }
  SP_VEC_ENSURE(unit_tags, unit_tags_cap, unit_tags_n + 1, 256);
  unit_tags[unit_tags_n] = sp_xstrdup(t);
  int i = (int)(unit_fnv(t) & (unsigned)(unit_tag_slots - 1));
  while (unit_tag_slot[i] >= 0) i = (i + 1) & (unit_tag_slots - 1);
  unit_tag_slot[i] = unit_tags_n++;
}
void unit_reset(void) {
  for (int k = 0; k < unit_tags_n; k++) free(unit_tags[k]);
  free(unit_tags); unit_tags = NULL; unit_tags_n = unit_tags_cap = 0;
  free(unit_tag_slot); unit_tag_slot = NULL; unit_tag_slots = 0;
  for (int k = 0; k < uid_n; k++) free(uid_names[k]);
  free(uid_names); uid_names = NULL; uid_n = uid_cap = 0;
  unit_begin("prog");
}
void unit_begin(const char *tag) {
  char t[UNIT_TAG_MAX];
  size_t o = 0;
  for (const char *p = tag; *p && o < sizeof t - 12; p++) {
    char ch = *p;
    int ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_';
    t[o++] = ok ? ch : '_';
  }
  /* a name too long to keep whole keeps its head and a hash of all of it, so
     two names that differ only past the cut get two tags, not `_d1` by order */
  if (strlen(tag) > o) {
    o = sizeof t - 32;
    o += (size_t)snprintf(t + o, sizeof t - o, "_h%08x", unit_fnv(tag));
  }
  t[o] = 0;
  for (int d = 1; unit_tag_find(t) >= 0; d++) snprintf(t + o, sizeof t - o, "_d%d", d);
  unit_tag_add(t);
  snprintf(g_unit_tag, sizeof g_unit_tag, "%s", t);
  unit_local = 0;
  g_tmp = 0;
}
const char *uid_new(void) {
  char nm[UNIT_TAG_MAX + 16];
  snprintf(nm, sizeof nm, "%s_%d", g_unit_tag, ++unit_local);
  SP_VEC_ENSURE(uid_names, uid_cap, uid_n + 1, 256);
  uid_names[uid_n] = sp_xstrdup(nm);
  return uid_names[uid_n++];
}

/* --incremental (codegen_internal.h). A setter rather than an environment
   variable, so nothing of the flag reaches the environment of cc or of a
   program run under -E. */
int g_incremental = 0;
void unit_incremental_set(int on) { g_incremental = on; }

/* s with every byte outside [A-Za-z0-9_] made `_`, as unit_begin spells a
   tag, cut to fit out: a pragma's words must lex as identifiers */
static void unit_sanitize(const char *s, char *out, size_t sz) {
  size_t o = 0;
  for (; *s && o < sz - 1; s++) {
    char ch = *s;
    int ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_';
    out[o++] = ok ? ch : '_';
  }
  out[o] = 0;
}
void unit_begin_in(Buf *dst, const char *tag, const char *group) {
  unit_begin(tag);
  if (!g_incremental) return;
  char g[UNIT_TAG_MAX];
  unit_sanitize(group, g, sizeof g);
  /* g_unit_tag, not tag: a tag begun twice carries its _dN here too */
  buf_printf(dst, "#pragma spinel unit %s %s\n", g_unit_tag, g);
  buf_printf(&g_pbuf.procs, "#pragma spinel unit %s %s\n", g_unit_tag, g);
  buf_printf(&g_pbuf.proc_protos, "#pragma spinel unit %s %s\n", g_unit_tag, g);
}
void unit_pragma_reset(Buf *dst) {
  if (g_incremental) buf_puts(dst, "#pragma spinel unit prog prog\n");
}
/* --file-prefix-map OLD=NEW (any number of times, as the C compiler's
   -ffile-prefix-map): every source path the C holds -- a raise frame, a
   Proc's or a Method's location, __FILE__, __dir__, a #line, the backtrace's
   file table -- goes through codegen_out_path, which replaces a leading OLD
   with NEW; the last OLD given that matches is the one taken. With none
   given the path is written as it is. */
typedef struct { char *old_p; char *new_p; } FilePrefixMap;
static FilePrefixMap *g_fpm = NULL;
static int g_fpm_n = 0;
int codegen_file_prefix_map(const char *spec) {
  const char *eq = spec ? strchr(spec, '=') : NULL;
  if (!eq || eq == spec) return 0;
  g_fpm = sp_xrealloc(g_fpm, sizeof(*g_fpm) * (size_t)(g_fpm_n + 1));
  g_fpm[g_fpm_n].old_p = sp_xstrdup(spec);
  g_fpm[g_fpm_n].old_p[eq - spec] = '\0';
  g_fpm[g_fpm_n].new_p = sp_xstrdup(eq + 1);
  g_fpm_n++;
  return 1;
}
int codegen_file_prefix_map_at(int i, const char **old_p, const char **new_p) {
  if (i < 0 || i >= g_fpm_n) return 0;
  *old_p = g_fpm[i].old_p;
  *new_p = g_fpm[i].new_p;
  return 1;
}
const char *codegen_out_path(const char *path, char *buf, size_t sz) {
  if (!path || !g_fpm_n) return path;
  for (int i = g_fpm_n - 1; i >= 0; i--) {
    size_t ol = strlen(g_fpm[i].old_p);
    if (strncmp(path, g_fpm[i].old_p, ol) != 0) continue;
    snprintf(buf, sz, "%s%s", g_fpm[i].new_p, path + ol);
    return buf;
  }
  return path;
}

/* A required file is spelled as the main file's directory joined with the
   require path (`main.rb`, `sub/helper.rb`; or `/abs/main.rb`,
   `/abs/sub/helper.rb`), so the path past that directory is the same
   however the main file was named, and a unit's group with it. */
void unit_file_key(const NodeTable *nt, int node, char *out, size_t sz) {
  const char *path = nt_file_path(nt, (int)nt_int(nt, node, "node_file", 0));
  if (!path || !*path) path = nt->source_file ? nt->source_file : "";
  const char *main_file = nt->source_file ? nt->source_file : "";
  const char *ms = strrchr(main_file, '/');
  size_t dl = ms ? (size_t)(ms - main_file) + 1 : 0;
  const char *rel = path;
  if (!strncmp(path, main_file, dl)) rel = path + dl;
  else if (strrchr(path, '/')) rel = strrchr(path, '/') + 1;
  const char *base = strrchr(rel, '/') ? strrchr(rel, '/') + 1 : rel;
  char stem[UNIT_TAG_MAX];
  snprintf(stem, sizeof stem, "%s", base);
  char *dot = strrchr(stem, '.');
  if (dot && dot > stem) *dot = 0;
  char clean[UNIT_TAG_MAX];
  unit_sanitize(stem, clean, sizeof clean - 8);
  snprintf(out, sz, "%s_%06x", clean, unit_fnv(rel) & 0xffffffu);
}
/* A rename-table slot keeps its Buf when the table is cut back below it,
   and the next entry there rewrites it (buf_setf), so a name of any length
   fits and no site that cuts g_nren back has anything to free. */
CgRenames g_ren;

/* Grow the table to hold `need` entries, the new slots empty Bufs. */
void ren_reserve(int need) {
  if (need <= g_ren.cap) return;
  int old = g_ren.cap, cap = old;
  SP_VEC_ENSURE(g_ren.from, cap, need, 128);
  cap = old;
  SP_VEC_ENSURE(g_ren.to, cap, need, 128);
  memset(g_ren.from + old, 0, sizeof *g_ren.from * (size_t)(cap - old));
  memset(g_ren.to + old, 0, sizeof *g_ren.to * (size_t)(cap - old));
  g_ren.cap = cap;
}

/* Push the entry renaming `from` to the formatted name; returns that name. */
const char *ren_push(const char *from, const char *to_fmt, ...) {
  ren_reserve(g_ren.n + 1);
  buf_setf(&g_ren.from[g_ren.n], "%s", from);
  va_list ap; va_start(ap, to_fmt);
  buf_vsetf(&g_ren.to[g_ren.n], to_fmt, ap);
  va_end(ap);
  return g_ren.to[g_ren.n++].p;
}

/* Copy entries [from, from + n) aside, replacing an earlier copy in `k`
   (a spliced block's parameters are copied out each time its body emits). */
void ren_copy_out(RenCopy *k, int from, int n) {
  if (n < 0) n = 0;
  if (k->f && k->n != n) ren_copy_free(k);
  if (!k->f && n > 0) {
    k->f = sp_xcalloc((size_t)n, sizeof *k->f);
    k->t = sp_xcalloc((size_t)n, sizeof *k->t);
  }
  k->n = n;
  for (int i = 0; i < n; i++) {
    free(k->f[i]); free(k->t[i]);
    const char *f = g_ren.from[from + i].p, *t = g_ren.to[from + i].p;
    k->f[i] = sp_xstrdup(f ? f : "");
    k->t[i] = sp_xstrdup(t ? t : "");
  }
}
/* Write the copied entries back into slots [from, from + k->n). */
void ren_copy_in(const RenCopy *k, int from) {
  ren_reserve(from + k->n);
  for (int i = 0; i < k->n; i++) {
    buf_setf(&g_ren.from[from + i], "%s", k->f[i]);
    buf_setf(&g_ren.to[from + i], "%s", k->t[i]);
  }
}
void ren_copy_free(RenCopy *k) {
  for (int i = 0; i < k->n; i++) { free(k->f[i]); free(k->t[i]); }
  free(k->f); free(k->t);
  k->f = NULL; k->t = NULL; k->n = 0;
}

RenPark ren_park(int from) {
  RenPark p = { g_ren.n, from, { NULL, NULL, 0 }, -1 };
  /* from 0: a C function body of its own. It is not inside the poly
     dispatch arm its call site may sit in either: the arm context (g_arm) is the
     call's, under which no user class owns a name, and a proc body
     emitted there -- the `&block` a dispatch's default arm hands on to a
     Class value's method -- took every builtin shortcut for its own calls
     while the inference had typed them by the program's classes
     (`h.keys` on a boxed receiver came out as a raw sp_PolyArray * into
     an sp_RbVal slot, and the C did not compile). The body starts from
     the plain context, as a function of its own does. */
  if (from == 0) {
    p.arm = view_push_arm(-1, -1, 0);
    g_arm.send_split = -1;
  }
  ren_copy_out(&p.k, from, g_ren.n - from);
  g_ren.n = from;
  return p;
}

void ren_unpark(RenPark *p) {
  if (p->arm >= 0) view_pop(NULL, p->arm);
  g_ren.n = p->sv;
  ren_copy_in(&p->k, p->from);
  ren_copy_free(&p->k);
}
/* comp_ntype's yield hook: while a literal block is spliced, a YieldNode's
   value is THAT block's tail, not the union the node cache holds over every
   call site -- a second site whose block answers another class was compiled
   as the first one's (#3784). Installed by codegen_main; NULL elsewhere. */
int (*sp_yield_site_type_hook)(const Compiler *c, int id, TyKind *out) = NULL;
/* `blk.call(...)` on the enclosing method's own block parameter, which the
   inliner splices exactly as it splices a `yield`. Its cached type is the one
   the proc form has -- a Proc call answers poly -- but the spliced form
   computes whatever the caller's literal block computes, so the two emissions
   of the one node want different types (#3916). */
static int blk_param_call(const Compiler *c, int id) {
  if (!g_cg.yield.block_param_name || !g_cg.yield.block_param_name[0]) return 0;
  const char *nm = nt_str(c->nt, id, "name");
  if (!nm || !sp_streq(nm, "call")) return 0;
  int r = nt_ref(c->nt, id, "receiver");
  if (r < 0 || nt_kind(c->nt, r) != NK_LocalVariableReadNode) return 0;
  const char *rn = nt_str(c->nt, r, "name");
  return rn && sp_streq(rn, g_cg.yield.block_param_name);
}
/* An empty `[]` literal: splatting it contributes no elements. */
int is_empty_array_lit(const NodeTable *nt, int id) {
  if (id < 0 || nt_kind(nt, id) != NK_ArrayNode) return 0;
  int n = 0; nt_arr(nt, id, "elements", &n);
  return n == 0;
}
static int arith_op_call(const NodeTable *nt, int id) {
  const char *op = nt_kind(nt, id) == NK_CallNode ? nt_str(nt, id, "name") : NULL;
  return op && (is_add_sub_mul(op) || is_div_or_mod(op));
}
/* Whether the site's block decides the type of an operator's operand: a
   yield (in parentheses or not), a call of the block parameter spliced as
   one, or an operator on such an operand (`12 - yield + 1`). */
static int yield_operand(const Compiler *c, int id) {
  NodeKind k = nt_kind(c->nt, id);
  return k == NK_YieldNode || k == NK_ParenthesesNode || arith_op_call(c->nt, id) || blk_param_call(c, id);
}
/* A builtin arithmetic operator with a yield for an operand: its value is per
   call site too. The emitter lowers `yield + yield` from the operands' own
   per-site types (sp_str_plus at a site whose block answers a String, a C
   `+` at a Float one), so the node's cached type, the union over every site,
   does not describe what it emitted. A poly slot then took that concrete
   value unboxed and the C did not compile. Answer the type the lowering
   produces, for the scalar pairs it lowers directly; anything else keeps
   the cached type. On a String the lowering of `+`, `*` and `%` is a String
   expression whatever the argument: it converts the argument (`* 2.0` takes
   an Integer count), or raises CRuby's TypeError where it cannot (`+ 1`), and
   String#% formats anything. Under promote, Integer `+ - * /` take the boxed
   promotion path and may answer a Bignum, so they are left alone; Integer `%`
   still emits a raw Integer and is answered as one.
   With the yield as the right operand only (`12 / yield`), a pair of numbers
   is answered, and only where the analysis typed the operator boxed: where it
   kept one site's type, the value goes into a slot of that type.
   recv_at is the receiver's type at this site, TY_UNKNOWN where it has none
   of its own. */
static int yield_operator_site_type(const Compiler *c, int id, TyKind recv_at, TyKind *out) {
  const NodeTable *nt = c->nt;
  const char *op = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return 0;
  if (nt_ref(nt, id, "block") >= 0) return 0;
  int an = nt_ref(nt, id, "arguments"), ac = 0;
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &ac) : NULL;
  if (ac != 1 || !av) return 0;
  TyKind rt = recv_at, at;
  if (rt != TY_UNKNOWN && yield_operand(c, recv)) at = repr_as_ty(c, av[0]);
  else {
    TyKind own = comp_ntype_settled(c, id);
    if ((own != TY_POLY && !(g_promote_mode && own == TY_BIGINT)) || !yield_operand(c, av[0]) ||
        !sp_yield_site_type(c, av[0], &at)) return 0;
    /* a Bignum at another site, and a boxed Integer under promote at this one */
    if (own == TY_BIGINT) { if (at == TY_POLY) *out = TY_POLY; return at == TY_POLY; }
    if (rt == TY_UNKNOWN) rt = nt_kind(nt, recv) == NK_CallNode ? comp_ntype_settled(c, recv) : repr_as_ty(c, recv);
    if (ty_scalar_arith_result(op, rt, at) == TY_UNKNOWN) return 0;
  }
  /* a reopened operator answers its method's type, not the operands' */
  if (comp_number_op_reopened((Compiler *)c, id, rt, op)) return 0;
  if (ty_is_string(rt)) {
    if (sp_streq(op, "+") || sp_streq(op, "*") || sp_streq(op, "%")) {
      *out = TY_STRING; return 1;
    }
    return 0;
  }
  TyKind num = ty_scalar_arith_result(op, rt, at);
  if (num == TY_INT && g_promote_mode && (is_add_sub_mul(op) || sp_streq(op, "/"))) return 0;
  if (num != TY_UNKNOWN) { *out = num; return 1; }
  /* Array#*: a String argument joins (TY_STRING, same rule as the String
     receiver above); an Integer or Float count repeats, answering the
     receiver's own kind (analyze_infer.c's identical rule for a direct,
     non-yield call). Never answered here before (kilau K-035) -- the
     widening decision already recognized this site (the call reaches
     codegen typed poly at all only because of that), but this per-site
     recovery function had no Array arm, so the site's own array pointer
     got assigned into the shared poly slot unboxed, failing to compile.
     Every other arithmetic operator (+/-//'%) answers TY_STRING for an
     Array site already from the receiver == TY_STRING branch above
     (Array has no #+/#-/#// on an Integer or Float argument to collide
     with), so only `*` needs its own Array case. */
  /* Array#+ of an Array: the receiver's own kind where the elements agree,
     the boxed Array otherwise, as emit_op_array_plus builds it (a Float
     Array block's `yield + [0]` beside a mixed Array block's) */
  if (ty_is_array(rt) && sp_streq(op, "+") && ty_is_array(at)) {
    *out = rt != TY_POLY_ARRAY && ty_array_elem(at) == ty_array_elem(rt) ? rt : TY_POLY_ARRAY;
    return 1;
  }
  if (ty_is_array(rt) && sp_streq(op, "*")) {
    if (ty_is_string(at)) { *out = TY_STRING; return 1; }
    if (ty_is_int_or_float(at)) { *out = rt; return 1; }
    return 0;
  }
  return 0;
}

/* The builtin names that answer true or false on a value of every builtin kind that has them, but for a Class's
   orderings, which answer nil too. */
static int yield_site_test_name(const char *op, int ac, TyKind rt) {
  static const char *const none[] = { "!", NULL };
  static const char *const one[] = { "==", "!=", "===", "<", "<=", ">", ">=", "is_a?", "kind_of?", "instance_of?", NULL };
  const char *const *t = ac == 0 ? none : ac == 1 ? one : NULL;
  if (ac == 2) return sp_streq(op, "between?");
  if (rt == TY_CLASS && is_cmp_op(op) && !is_eq_op(op)) return 0;
  for (int k = 0; t && t[k]; k++) if (sp_streq(op, t[k])) return 1;
  return 0;
}

/* A builtin whose result follows its receiver's kind, called on a yield:
   yield.abs on an Integer block is an Integer, on a Float block a Float;
   yield.first on a String Array block is a String. The call is lowered from
   the current site's block type, so answer the type that lowering produces,
   from the table analyze_infer.c's YU_RECEIVER arm also reads
   (ty_recv_builtin_result): the analyzer made the yield poly exactly where
   every site's kind is in it, so each site's value is boxed into the slot.
   The receiver may itself be such a call (`yield.reverse.first`), typed per
   site the same way one link down. Only where the analyzer took that path,
   which it marks by typing the call poly: where some site's kind is not in
   the table the call keeps one site's type, and answering the other site's
   own kind here sent its value to the raise-tail arm, which dropped it for
   nil (`-"ab"` at one site, `-5` at another, printed nil for the second).
   recv_at is the receiver's type at this site where the caller has asked for
   it, else NULL. */
static int yield_builtin_method_site_type(const Compiler *c, int id, const TyKind *recv_at, TyKind *out) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_CallNode) return 0;
  const char *op = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (!op || recv < 0) return 0;
  if (nt_kind(nt, recv) != NK_YieldNode && nt_kind(nt, recv) != NK_CallNode) return 0;
  if (!yield_chain_block_unused((Compiler *)c, id)) return 0;
  if (comp_ntype_settled(c, id) != TY_POLY) return 0;
  int an = nt_ref(nt, id, "arguments"), ac = 0;
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &ac) : NULL;
  TyKind rt = TY_UNKNOWN;
  if (recv_at) rt = *recv_at; else if (!sp_yield_site_type(c, recv, &rt)) return 0;
  if (rt == TY_UNKNOWN) return 0;
  /* a site whose class reopens the name: the reopen's return type, for an
     Array or Hash as for a scalar (yield_recv_chain_kind says why) */
  { int rmi = cplan_builtin_call(c, id) ? -1 : comp_builtin_kind_reopen_mi((Compiler *)c, id, rt, op);
    if (rmi >= 0) {
      TyKind rr = c->scopes[rmi].ret;
      if (ty_is_unknown_or_void(rr)) return 0;
      *out = rr;
      return 1;
    } }
  { /* Same widening as ac==1 only, broadened to ac>=1 for clamp's 2-arg
       bounds -- matches yield_recv_chain_kind's own identical widening
       in analyze_infer.c, so both sides of the shared table agree on
       what arg0 means. */
    TyKind a0 = ac >= 1 && av ? repr_as_ty(c, av[0]) : TY_UNKNOWN;
    TyKind a1; int rhfb;
    ty_recv_call_extra_args(c, av, ac, &a1, &rhfb);
    if (ty_recv_builtin_result(op, ac, a0, a1, rhfb, rt, g_promote_mode, out, NULL)) return 1;
  }
  /* a site the table does not answer, beside a reopen on the chain: the
     answer the analysis recorded for this site's kind */
  if (an_yield_site_builtin_answer((Compiler *)c, id, rt, out)) return 1;
  /* inspect or to_s of a builtin value is its String, which the call emits
     at this site as it does for the value's own kind. The analysis answers
     a numeric site so; a String site, reached through a block that yields
     again (`t { yield }` over `tt { 1 }` and `tt { "x" }`), was left as the
     poly node, and its String went unboxed into a boxed slot. */
  if (ac == 0 && (sp_streq(op, "inspect") || sp_streq(op, "to_s")) && rt != TY_POLY &&
      !ty_is_object(rt) && !ty_is_unknown_or_void(rt)) {
    *out = TY_STRING;
    return 1;
  }
  /* a comparison or a test of a builtin value is a plain true or false, which the call emits at this site whatever
     the analysis joined over the others: the poly node read as a box, and `out = !yield(x)` stored a C int into a
     boxed slot (#18855) */
  if (rt != TY_POLY && !ty_is_object(rt) && !ty_is_unknown_or_void(rt) && yield_site_test_name(op, ac, rt)) {
    *out = TY_BOOL;
    return 1;
  }
  if (ac == 1 && sp_streq(op, "<=>") && (ty_is_int_or_float(rt) || ty_is_string(rt))) {
    *out = TY_INT;
    return 1;
  }
  return 0;
}

/* Is `id` an untyped call to a method that yields? Such a method has no
   function of its own; it is spliced where it is called, and the splice
   holds the result of an untyped call boxed (emit_inline_expr, #3716): the
   block that would answer it leaves by throw or exit instead. Asked once
   for a node, as comp_ntype asks on every read. */
static int untyped_call_held_boxed(const Compiler *c, int id) {
  static unsigned char *memo;   /* 0 not asked, 1 held, 2 not, 3 being asked */
  static const NodeTable *memo_nt;
  static int cap;
  if (comp_ntype_settled(c, id) != TY_UNKNOWN || nt_kind(c->nt, id) != NK_CallNode) return 0;
  if (memo_nt != c->nt) { if (cap) memset(memo, 0, (size_t)cap); memo_nt = c->nt; }
  if (id >= cap) {
    int n = c->nt->count > id ? c->nt->count : id + 1;
    unsigned char *m = realloc(memo, (size_t)n);
    if (!m) return 0;
    memset(m + cap, 0, (size_t)(n - cap));
    memo = m; cap = n;
  }
  if (!memo[id]) {
    memo[id] = 3;   /* the lookup reads types itself */
    memo[id] = call_targets_yielding_method((Compiler *)c, id) ? 1 : 2;
  }
  return memo[id] == 1;
}

/* The block whose own tail is the value of the yield spliced here: the
   yield's block, or, where that one ends in a yield again (`wrap { yield }`,
   or the `{ |__fwd| yield __fwd }` a named &block forwards as), the block a
   level further out that the splice runs (#4495). Each block passed on the
   way can also leave with a `next v`: *next is the join of those, the
   answering block's own included, and *carried whether the first block has
   one (its splice then ends in a carrier). -1 with no block here. */
int yield_answering_block(const Compiler *c, TyKind *next, int *carried) {
  const NodeTable *nt = c->nt;
  int blk = g_cg.yield.block_id;
  *next = TY_UNKNOWN; *carried = 0;
  for (int k = 1; blk >= 0; k++) {
    int body = nt_ref(nt, blk, "body"), n = 0;
    const int *st = body >= 0 ? nt_arr(nt, body, "body", &n) : NULL;
    TyKind nx = n > 0 ? block_next_value_ntype(c, body) : TY_UNKNOWN;
    if (!ty_is_unknown_or_void(nx)) {
      *next = *next == TY_UNKNOWN ? nx : ty_unify(*next, nx);
      if (k == 1) *carried = 1;
    }
    if (n <= 0 || nt_kind(nt, st[n - 1]) != NK_YieldNode || yield_block_out(k) < 0) break;
    blk = yield_block_out(k);
  }
  return blk;
}

int sp_yield_site_type(const Compiler *c, int id, TyKind *out) {
  /* an untyped call that is held boxed reads as the box: the emitters around
     it took an untyped value as it is, and the box went raw into a String
     element or an Integer operand (`out << t { throw :x, "v" }`) */
  if (id >= 0 && id < c->nt->count && untyped_call_held_boxed(c, id)) { *out = TY_POLY; return 1; }
  if (g_cg.yield.block_id < 0 || id < 0) return 0;
  /* A parenthesized yield answers its value at this inline site too. The
     cached union can still be nil when another copy yields another kind. */
  if (nt_kind(c->nt, id) == NK_ParenthesesNode) {
    int one;
    switch (vp_one(c->nt, id, VPS_NONE | VP_PARENS_ONLY, &one)) {
    case VP1_NODE:
      return nt_kind(c->nt, one) == NK_YieldNode && sp_yield_site_type(c, one, out);
    case VP1_NIL: return 0;
    case VP1_MANY: return 0;
    }
  }
  NodeKind ty_k = nt_kind(c->nt, id);
  if (ty_k == NK_NONE) return 0;
  /* an open type view on the node (a redispatched receiver or boxed-result
     view) is its type, ahead of any yield-site specialization */
  { TyKind vt; if (view_type_top(id, &vt)) { *out = vt; return 1; } }
  if (arith_op_call(c->nt, id)) {
    /* the receiver is asked once for both: asked by each, a chain of
       operators (`yield + yield + ...`) doubles the walk at every link */
    TyKind recv_at;
    int recv = nt_ref(c->nt, id, "receiver");
    if (recv < 0 || !sp_yield_site_type(c, recv, &recv_at)) recv_at = TY_UNKNOWN;
    if (yield_operator_site_type(c, id, recv_at, out) ||
        yield_builtin_method_site_type(c, id, &recv_at, out)) return 1;
  }
  else if (ty_k == NK_CallNode && yield_builtin_method_site_type(c, id, NULL, out)) return 1;
  if (ty_k != NK_YieldNode &&
      !(ty_k == NK_CallNode && (blk_param_call(c, id) || ie_forwards_block_tail((Compiler *)c, id)))) return 0;
  /* (a call of the block parameter whose own block breaks out of it answers
     the break wrapper's box, emit_brk_wrapped_call: its node's own type) */
  if (ty_k == NK_CallNode && call_breaks((Compiler *)c, id)) return 0;
  /* a yield pinned to one face kind (emit_face_arm) is read as that kind:
     answering the block's tail here, poly beside another site's block, kept
     the re-entered call on a boxed receiver, and it re-entered the face
     again until the compiler's stack ran out (`yield(v).reverse!` beside a
     second site giving another kind of Array). */
  { int fn; TyKind fk;
    if (view_face_top(&fn, &fk) && fn == id) return 0; }
  int bbody = nt_ref(c->nt, g_cg.yield.block_id, "body");
  int bn = 0;
  const int *bb = bbody >= 0 ? nt_arr(c->nt, bbody, "body", &bn) : NULL;
  if (bn <= 0 || !bb) return 0;
  int tail = bb[bn - 1];
  /* The answer is the tail of the block the splice runs last
     (yield_answering_block, as emit_boxed reads it): a tail yield's own
     cache is the union over every expansion. */
  TyKind nx; int carried;
  int ab = yield_answering_block(c, &nx, &carried);
  int abody = nt_ref(c->nt, ab, "body"), an = 0;
  const int *as = abody >= 0 ? nt_arr(c->nt, abody, "body", &an) : NULL;
  if (an > 0) tail = as[an - 1];
  TyKind bt = comp_ntype_settled(c, tail);
  /* a `next v` leaves the block with v: the value is the tail OR any next
     (`{ |i| next 7 if i == 1; nil }` is 7 or nil, not nil). A void tail (a
     `raise`) beside a `next v` joins as nil, as yield_value_type's does:
     the site's value is v's, not another site's. */
  if (bt == TY_VOID && !ty_is_unknown_or_void(nx)) bt = TY_NIL;
  /* only a CONCRETE per-site answer overrides the cache; an unresolved tail
     leaves the node's own (unified) type in place */
  if (ty_is_unknown_or_void(bt)) return 0;
  if (!ty_is_unknown_or_void(nx)) bt = ty_unify(bt, nx);
  *out = bt;
  return 1;
}

CgEmitState g_cg = {
  .fn = {
    .ret_type = TY_UNKNOWN,
    .fiber_body = -1,
    .proc_lost_yield_scope = -1,
    .res = { .ty = TY_UNKNOWN },
    .fn_ret_type = TY_UNKNOWN,
    .setter_stmt_id = -1,
    .cls_tag_skip = -1,
    .stmt_cur = -1,
    .stmt_prev = -1,
    .ivar_nil_guarded_id = -1,
    .hash_cap_inner = -1,
    .ctor_block = { -1, -1 },
  },
  .self = {
    .self = "self",
    .self_deref = "->",
    .emitting_class_id = -1,
    .class_body_id = -1,
    .ie_class_id = -1,
    .inline_recv_class = -1,
  },
  .loop = {
    .next_ty = TY_UNKNOWN,
    .brk_skip_id = -1,
    .brk_call = -1,
    .ljump_block = -1,
  },
  .yield = {
    .block_id = -1,
    .fallback = -1,
    .emitting_class_fallback = -1,
    .emitting_class_fallback2 = -1,
    .ie_class_fallback = -1,
    .ie_class_fallback2 = -1,
    .proc_expr = -1,
    .slot_ty = TY_UNKNOWN,
    .slot_ty_fallback = TY_UNKNOWN,
    .slot_ty_fallback2 = TY_UNKNOWN,
  },
  .arm = {
    .ie_poly_node = -1,
    .cls_value_recv = -1,
    .sn_proc_node = -1,
    .sn_skip = -1,
    .one_elem_raw = -1,
    .poly_new_skip = -1,
  },
};

/* rename-table depth at g_block_id's DEFINITION site: the spliced block body
   and its param names resolve against the entries below this mark only; the
   enclosing inline's renames above it must not capture same-named block
   locals (#3281). Paired with g_block_id / g_yield_block_fallback. */
/* see codegen_internal.h */
/* The (g_self, g_self_deref) that were active when the current g_block_id
   was captured -- i.e. the caller context of the innermost yield-method
   inline. A block spliced at a `yield` is caller code: emit_block_invoke
   emits its body under these instead of the inlined method's rebound self
   (`@map.vertices[...]` inside a block passed to an inlined method must
   read the CALLER's @map). Maintained by the inliners exactly like
   g_yield_block_fallback. */
/* The same three for the block one level further out (g_yield_block_fallback):
   when a spliced block's own `yield` chains to that block, its body runs
   under THIS self, not the spliced block's. Recorded at every inline from
   the level-one values it replaces, and moved down a level as the splice
   moves g_block_id out (emit_block_invoke). Without it a block passed
   through a forwarding method into an inlined callee resolved its bare
   calls against the intermediate receiver's class: `r.cnt { |i| big?(i) }`
   with `def cnt(&) = @items.count(&)` folded `big?` to NoMethodError. */
/* Companion to g_yield_self_fallback: the CALLER's emitting-class, so a
   block body spliced into an inlined callee resolves its implicit-self
   calls against the caller's class (the block is caller code). */
/* Inside an Enumerator.new { |y| ... } generator body, the name of the yielder
   block param. A `y << v` / `y.yield(v)` on it lowers to a Fiber.yield. */
/* Member-access operator for `self`: "->" when self is a pointer (the usual
   heap object), "." when emitting a value-type method body (self is a value). */
/* When set, emit_inline_call_x binds self from this pre-hoisted expression
   instead of re-emitting the receiver node -- used by the poly-receiver block
   dispatch to bind self to a per-arm cast of the boxed receiver (#2448). */

int emit_self_class_body(Compiler *c, int id) {
  if (g_cg.self.class_body_id < 0 || g_cg.self.ie_class_id >= 0 || g_cg.self.ie_nil_ivars || g_cg.self.ie_rself_on) return -1;
  return self_class_body(c, id) == g_cg.self.class_body_id ? g_cg.self.class_body_id : -1;
}
int ie_nil_ivar_read(Compiler *c, int node) {
  return g_cg.self.ie_nil_ivars && ie_class_of(c, node) < 0;
}
CgRedoState g_redo;
CgRestart restart_target(int label) {
  return (CgRestart){ label, g_cg.fn.exc_frame_depth, g_cg.fn.rescue_save_depth, g_cg.fn.ensure_depth };
}

int redo_label_push(int owner) {
  if (g_cg.fn.redo_depth >= (int)(sizeof g_redo.stack / sizeof g_redo.stack[0])) return 0;
  int i = g_cg.fn.redo_depth++;
  g_redo.owner[i] = owner;
  g_redo.stack[i] = restart_target(++g_tmp);
  return g_redo.stack[i].label;
}

/* Leave one protected region at a time. A retry stays inside the ensure
   of its own begin, but crosses any ensure opened in the rescue body. */
static void emit_restart(Buf *b, CgRestart target, int retry) {
  EnsureCtx *region = g_cg.fn.ensure_depth > target.ensure_base ? &g_eh.ensure[g_cg.fn.ensure_depth - 1] : NULL;
  if (region) {
    if (retry) region->has_retry = 1;
    else region->has_redo = 1;
    buf_printf(b, "_%sf%d = 1; ", retry ? "retry" : "redo", region->lid);
  }
  emit_frame_unwind(b, region ? region->exc_base : target.exc_base,
                    region ? region->rescue_base : target.rescue_base, NULL);
  if (region) buf_printf(b, "goto _ensure%d;", region->lid);
  else {
    if (!retry) emit_loop_latch_poll(b, " ");
    buf_printf(b, "goto _%s_%d;", retry ? "retry" : "redo", target.label);
  }
}

void emit_retry_jump(Compiler *c, int id, Buf *b) {
  if (!g_cg.fn.retry.label) { unsupported(c, id, "retry (outside rescue)"); return; }
  emit_restart(b, g_cg.fn.retry, 1);
}
void emit_redo_transfer(Buf *b) {
  emit_restart(b, g_redo.stack[g_cg.fn.redo_depth - 1], 0);
}

void emit_restart_region_open(Buf *b, int label, int indent) {
  if (g_cg.fn.redo_depth > 0) {
    emit_indent(b, indent);
    buf_printf(b, "int _redof%d = 0; (void)_redof%d;\n", label, label);
  }
  if (g_cg.fn.retry.label) {
    emit_indent(b, indent);
    buf_printf(b, "int _retryf%d = 0; (void)_retryf%d;\n", label, label);
  }
}

void emit_restart_region_close(Buf *b, const EnsureCtx *region, int indent) {
  if (region->has_redo) {
    emit_indent(b, indent);
    buf_printf(b, "if (_redof%d) { ", region->lid);
    emit_redo_transfer(b);
    buf_puts(b, " }\n");
  }
  if (region->has_retry) {
    emit_indent(b, indent);
    buf_printf(b, "if (_retryf%d) { ", region->lid);
    emit_restart(b, g_cg.fn.retry, 1);
    buf_puts(b, " }\n");
  }
}
/* When a direct instance_exec/eval splice is wrapped in a do{}while(0), this
   holds the C result temp so a top-level `next <v>` captures its value before
   continuing out of the splice (mirrors g_loop_break_var for `break`). */
/* C-loop nesting depth within the current function body: `next` emits a plain
   `continue` only when inside a C loop; at depth 0 inside a proc function it
   is the proc's own return (Ruby block semantics), not a loop control. */
/* A `yield` of a method spliced into a caller that gave it a block, met in a
   block of that method that became a proc of its own: the caller's block is
   not in that function, so the emitted raise would answer LocalJumpError
   where CRuby runs the block. The analysis emits such a method as a function
   taking its block as a proc (an_phase_procs); a shape it did not catch is
   refused here rather than raising at run time. */
void refuse_yield_lost_block(Compiler *c, int id) {
  if (!g_cg.fn.in_proc_body || g_cg.fn.proc_lost_yield_scope < 0) return;
  Scope *s = comp_scope_of(c, id);
  if (!s || (int)(s - c->scopes) != g_cg.fn.proc_lost_yield_scope) return;
  unsupported_feature(c, id, "`yield` in a block that becomes a Proc, inside a method spliced into a caller that passes it a block");
}
/* Keep argument effects and their preludes inside the yield, before
   staging the LocalJumpError reason. No argument arrays are needed. */
void emit_yield_no_block_key(Compiler *c, int id, Buf *b) {
  int args = nt_ref(c->nt, id, "arguments") >= 0;
  buf_puts(b, "sp_exc_stage_key(");
  if (args) {
    buf_puts(b, "({ ");
    emit_raise_operands(c, id, 0, 0, b);
  }
  buf_puts(b, "sp_box_sym(sp_sym_intern(\"noreason\"))");
  if (args) buf_puts(b, "; })");
  buf_puts(b, ")");
}
/* A block of a method spliced with its caller's block leaves that block
   behind; a proc nested in this one inherits what its parent left. */
int proc_lost_yield_enter(Compiler *c, int outer_block, Scope *bs) {
  int sv = g_cg.fn.proc_lost_yield_scope;
  if (outer_block >= 0 && !g_cg.yield.proc_ref && !g_cg.fn.current_scope_is_lowered && bs && bs->yields)
    g_cg.fn.proc_lost_yield_scope = (int)(bs - c->scopes);
  return sv;
}
/* Set while emitting an instance_exec/eval splice whose result temp is poly:
   a `break <v>` / `next <v>` carrying a scalar value must box it to match. */
/* Set while emitting a block body wrapped in a valued-break setjmp scope:
   the C lvalue holding the enclosing scope's SERIAL, so a top-level
   `break <v>` lowers to sp_brk_throw(<serial>, v) rather than a C `break`.
   NULLed when entering a nested C loop (while/for/until/loop) or another
   emission context (method/proc/fiber body, instance_exec splice) whose own
   `break` must not target this scope. Non-lambda procs capture its value at
   creation as their break home. */
/* g_ensure_depth at the enclosing wrapper: a break at the SAME depth has no
   intervening ensure bodies and delivers by same-function `goto` (register-
   safe: a longjmp would roll back register-allocated locals mutated since
   the setjmp -- the known hazard of the catch/throw machinery); a deeper
   break longjmps via sp_brk_throw so the ensures run. */
/* The break-scope serial var bound to the CURRENT block (g_block_id): saved
   at the call site when a yielding method is inlined, re-installed while the
   block body is spliced at a yield site -- so a `break` in the block targets
   the call that received it even when the yield sits inside the method's own
   loops or nested iterators. Paired with g_yield_block_fallback the same way
   g_block_id is. */
/* Proc-literal body context: 1 = lambda (break returns from the lambda),
   2 = non-lambda proc with a break (targets its captured home scope). */
/* C expression for the non-lambda proc's captured break-home serial. */
/* The CallNode id currently being emitted as the inner (unwrapped) call of its
   own break wrapper, so the wrapper is not re-entered recursively. */
CgFaceLive g_face_live = { .recv = -1 };
/* The TyKind of the slot g_result_var names, so a tail value can be checked
   against it (a diverging call may carry an unrelated C type). */
/* Non-lambda proc `return` support. While emitting a method that owns a
   proc-return frame, g_method_pr_label / g_method_pr_var name the single-exit
   goto label and the value var, so an explicit `return` funnels there (popping
   the frame once) instead of returning directly. While emitting a returning
   proc's body, g_proc_return_home is the C expression for the home frame index
   (read from the proc capture), so `return` longjmps to the home method. */
/* While a constructor's omitted defaults are emitted: the C text of the object
   being built, so a default that reads self (`def initialize(n = config_val)`)
   resolves against the new instance rather than the caller's self. */
/* While a dispatch arm binds its method's arguments: the receiver, cast to the
   arm's class, that method's scope, and the expression depth of the arm's call.
   A default the arm itself omits reads self (`def m(x, y = @extra)`) against
   the receiver, not the caller's self; a call nested in an argument sits
   deeper and binds its own. */
ArmDflt g_arm_dflt = { .depth = -1 };
/* While an inliner binds one parameter of the method it splices: that method's
   scope, the rename depth at which its own locals (the parameters bound so
   far) resolve, and the receiver its body runs on (NULL keeps the caller's).
   A default is callee code, so it reads the earlier parameters under their
   inlined names and self as the receiver. A call nested in an argument sits
   deeper than the binding and is not this one. */
InlDflt g_inl_dflt = { .cls = -1, .depth = -1 };
/* Emitting the body of a non-lambda proc created at top level: a `return`
   there is a TOP-LEVEL return, which ends the script (#3663). */
/* Number of live setjmp exception frames (begin/rescue) enclosing the
   current emission point. A `return` from inside a try body must pop them
   (sp_exc_top -= N) before leaving -- a stale frame's jmp_buf points into
   a dead C stack frame, and the next raise longjmps into it (doom's
   SoundManager#[] early returns corrupted the stack this way).
   g_method_pr_exc_depth snapshots the depth at the return-funnel target so
   funnel gotos pop only the frames they actually exit. */
/* ... and the ENSURE depth at that target. A `return` inside a yielding
   method's body inlined under a caller's begin..ensure was routed through
   the caller's frame (the frame route fired on any open ensure), which made
   the CALLER return: a Logger#add early-out spliced under Dir.mktmpdir's
   ensure ended the whole program silently. The funnel wins unless an ensure
   opened INSIDE the spliced body since the label was installed. */
/* Loop-invariant string-length hoisting: while a loop whose receiver string is
   not mutated in its body is being emitted, g_hoist_len_recv holds that
   receiver's AST local name and g_hoist_len_var the C temp caching its length;
   a matching `s.length`/`s.size` then emits the temp instead of strlen. */
/* The C function being emitted returns void, whatever g_ret_type says the
   Ruby body's value type is. A fiber/thread body is that case: it is
   `static void _fiber_body_N(sp_Fiber *)` and publishes its value through
   _fb->yielded_value, while g_ret_type is TY_POLY so the body's own
   expressions type. `return <value>` emitted into it is a C constraint
   violation, and GCC 14 rejects it. */
/* The body of the Fiber.new / Thread.new / Enumerator.new block whose C
   function is being emitted, or -1. A `next` this body owns leaves that
   function (emit_next_leaving_body). */
/* Mirror of the REAL enclosing function's return funnel: yield-method inlining
   overrides g_method_pr_label/-_var/g_ret_type with a per-inline funnel, and a
   spliced block body (which lexically belongs to the real function, so its
   `return` exits that method) restores from these. Set wherever a fresh
   function context installs (or clears) its funnel. */
/* The slot the proc body being emitted answers through, or NULL when the C
   function being emitted is not a value-carrying proc's (a method, a fiber
   body, a proc whose value is nil). An exit that leaves the proc writes
   here: a `next`, a lambda's `return`, either one deferred through an
   `ensure`. g_result_var does not name it for them: a `begin`, an `if` or a
   `case` in value position inside the body puts its own temp there while
   its arms are emitted. */
const char *proc_ret_slot(void) {
  return g_cg.fn.in_proc_body && !g_cg.fn.c_ret_void && g_cg.fn.fn_ret_type == TY_POLY ? "_sp_proc_poly_ret" : NULL;
}
/* the scope being emitted has an --rbs-seeded return type (#3412) */
/* The block-param name of the lowered method currently being emitted (its
   declared &block name, or "__yblk__" when the lowering synthesized one);
   NULL outside a lowered-method emission. Read by emit_yblk_ref. */
/* Set while emitting a lifted Thread/Fiber body that reaches the lowered
   method's block: the block lives in a cell the frame carries. */
/* The enclosing lowered context parked across an inline: an inlined callee's
   own yields splice the call-site block, so emit_inline_call_x clears the
   lowered pair for the callee body and parks it here; emit_block_invoke
   restores it around spliced CALLER code (whose yields do belong to the
   lowered method) -- the same discipline as g_yield_self_fallback. */
/* When a yielding method is inlined and its block is a forwarded REAL proc
   (the caller nil-checks its &block, so the block can't be an inlined literal),
   this holds the C expression for that proc; the inlined `yield` calls it via
   sp_proc_call instead of splicing a block body. NULL otherwise. */
/* The block argument's value behind g_yield_proc_ref, when the inline that
   set it could name one (`run(s, &method(:m))`, `run(s, &pr)`), and the ref
   it was named for: a yield checks the pair still matches before it trusts
   the node, since the ref is swapped in more places than this is. -1 when
   unknown. */
/* The inlined call's return-slot type while g_yield_proc_ref is set: sp_proc_call
   yields poly, but the slot may be concrete (the analyzer typed this forwarding
   context), so a value-position yield unboxes its result to this. */
/* One level further out still, paired with g_yield_self_fallback2: see
   codegen_internal.h. */
CgEnsureStacks g_eh;

/* Both throw and a block break can skip a rescue operand or body.
   Only an ensure can also have a cause in flight at the landing. */
void emit_jump_handler_save(Buf *b, int indent, int t) {
  emit_indent(b, indent);
  buf_printf(b, "int _handlers%d = sp_rescue_sp;", t);
  if (g_cgp.uses_ensure) buf_printf(b, " void *_cause%d = sp_inflight_cause;", t);
  buf_puts(b, "\n");
}
void emit_jump_handler_restore(Buf *b, int indent, int t) {
  emit_indent(b, indent);
  buf_printf(b, "sp_rescue_sp = _handlers%d;", t);
  if (g_cgp.uses_ensure) buf_printf(b, " sp_inflight_cause = _cause%d;", t);
  buf_puts(b, "\n");
}
/* Pop the handlers of the rescue bodies entered since `rescue_base` (the
   g_rescue_save_depth an ensure or a loop recorded on entry). The frame
   depth alone cannot tell them from one entered before at the same depth:
   a `next` in a block inside a rescue cleared that rescue's $! (#8208). */
void emit_rescue_pops_to(Buf *b, int rescue_base) {
  int k = g_cg.fn.rescue_save_depth - rescue_base;
  if (k > 0) buf_printf(b, "sp_rescue_sp -= %d; ", k);
}
/* A break or next leaving the innermost C loop: the frames and the rescue
   handlers opened inside its body. */
void emit_loop_unwind(Buf *b) {
  emit_frame_unwind(b, g_cg.loop.exc_base, g_cg.loop.rescue_base, NULL);
}
int emit_frame_unwind(Buf *b, int exc_base, int rescue_base, const char *guard) {
  int pops = g_cg.fn.exc_frame_depth - exc_base;
  if (pops <= 0 && g_cg.fn.rescue_save_depth <= rescue_base) return 0;
  if (guard) buf_printf(b, "if (%s) { ", guard);
  if (pops > 0) buf_printf(b, "SP_EXC_POP(%d); ", pops);
  emit_rescue_pops_to(b, rescue_base);
  if (guard) buf_puts(b, "}");
  return 1;
}
CgProcBufs g_pbuf;
CgRegexTable g_re;
static int re_engine_flags(int pf) {
  int f = 0;
  if (pf & NT_RE_IGNORE_CASE) f |= 1;
  if (pf & NT_RE_EXTENDED) f |= 8;
  if (pf & NT_RE_MULTI_LINE) f |= 6;
  if (pf & NT_RE_UTF_8) f |= 16;
  if (pf & NT_RE_EUC_JP) f |= 16 | 64;
  if (pf & NT_RE_WINDOWS_31J) f |= 16 | 128;
  if (pf & NT_RE_ASCII_8BIT) f |= 32;
  return f;
}
/* The RegularExpressionNode behind `nid`, or -1 when the pattern is only
   knowable at run time. A bare literal, a constant bound to one
   (`PAT = /re/[.freeze]`, possibly namespaced) and a regex-typed local bound to
   one all resolve.

   One resolver for every caller. re_lit_index, re_lit_src and re_lit_flags each
   carried their own copy and they disagreed about names: re_lit_src did not
   follow a local, so codegen picked the capturing `scan` emit for a pattern
   named by a constant while typing the same call from the non-capturing shape,
   and dropped the capture groups for one named by a local (#3391). */
/* ---- whole-program indexes for codegen (#4966) ----
   Several emit-time questions were answered by walking every node, once per
   method, per scope or per call site: quadratic in program size. The answers
   depend only on the node table, which codegen extends in two places (each
   setting the new node's scope right away) and otherwise only renames call
   names in place, so the indexes are keyed on the table and its counts. */
static const NodeTable *sn_nt; static int sn_count = -1, sn_nscopes = -1;
static int **sn_lists, *sn_len, *sn_cap;
static int **sn_ret, sn_nret, sn_cret;
static int sn_empty_dummy;
static void sn_retire_arr(int *arr) {
  if (!arr) return;
  SP_VEC_ENSURE(sn_ret, sn_cret, sn_nret + 1, 64);
  sn_ret[sn_nret++] = arr;
}
static void sn_push(int si, int id) {
  if (sn_len[si] == sn_cap[si]) {
    int nc = sn_cap[si] ? sn_cap[si] * 2 : 8;
    int *nw = sp_xmalloc(sizeof(int) * (size_t)nc);
    if (sn_len[si]) memcpy(nw, sn_lists[si], sizeof(int) * (size_t)sn_len[si]);
    sn_retire_arr(sn_lists[si]);
    sn_lists[si] = nw;
    sn_cap[si] = nc;
  }
  sn_lists[si][sn_len[si]++] = id;
}
static void sn_build(Compiler *c) {
  const NodeTable *nt = c->nt;
  int ns = c->nscopes, n = nt->count;
  if (sn_nt == nt && sn_nscopes == ns && sn_count >= 0 && n >= sn_count) {
    for (int id = sn_count; id < n; id++) {
      int si = id < c->node_cap ? c->nscope[id] : -1;
      if (si >= 0 && si < ns) sn_push(si, id);
    }
    sn_count = n;
    return;
  }
  for (int i = 0; i < sn_nret; i++) free(sn_ret[i]);
  sn_nret = 0;
  if (sn_lists) {
    for (int si = 0; si < sn_nscopes; si++) sn_retire_arr(sn_lists[si]);
    free(sn_lists); free(sn_len); free(sn_cap);
  }
  int nalloc = ns > 0 ? ns : 1;
  sn_lists = sp_xcalloc((size_t)nalloc, sizeof(int *));
  sn_len = sp_xcalloc((size_t)nalloc, sizeof(int));
  sn_cap = sp_xcalloc((size_t)nalloc, sizeof(int));
  if (!sn_lists || !sn_len || !sn_cap) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  for (int id = 0; id < n; id++) {
    int si = id < c->node_cap ? c->nscope[id] : -1;
    if (si >= 0 && si < ns) sn_cap[si]++;
  }
  for (int si = 0; si < ns; si++)
    if (sn_cap[si] > 0) sn_lists[si] = sp_xmalloc(sizeof(int) * (size_t)sn_cap[si]);
  for (int id = 0; id < n; id++) {
    int si = id < c->node_cap ? c->nscope[id] : -1;
    if (si >= 0 && si < ns) sn_lists[si][sn_len[si]++] = id;
  }
  sn_nt = nt; sn_count = n; sn_nscopes = ns;
}
const int *cg_scope_nodes(Compiler *c, int si, int *n) {
  if (sn_nt != c->nt || sn_count != c->nt->count || sn_nscopes != c->nscopes) sn_build(c);
  if (si < 0 || si >= sn_nscopes || !sn_lists[si]) { *n = 0; return &sn_empty_dummy; }
  *n = sn_len[si];
  return sn_lists[si];
}

static const NodeTable *bo_nt; static int bo_count = -1;
static int *bo_owner;
int cg_block_owner(Compiler *c, int blk) {
  const NodeTable *nt = c->nt;
  /* nodes codegen appends only extend the map: each is above every node
     already in it, so the lowest owner of an older block cannot change */
  if (bo_nt == nt && bo_count >= 0 && nt->count > bo_count) {
    int *nb = realloc(bo_owner, sizeof(int) * (size_t)nt->count);
    if (nb) {
      bo_owner = nb;
      for (int i = bo_count; i < nt->count; i++) bo_owner[i] = -1;
      for (int o = bo_count; o < nt->count; o++) {
        int b = nt_ref(nt, o, "block");
        if (b >= 0 && b < nt->count && bo_owner[b] < 0) bo_owner[b] = o;
      }
      bo_count = nt->count;
    }
  }
  if (bo_nt != nt || bo_count != nt->count) {
    free(bo_owner);
    bo_owner = sp_xmalloc(sizeof(int) * (size_t)(nt->count > 0 ? nt->count : 1));
    for (int i = 0; i < nt->count; i++) bo_owner[i] = -1;
    for (int o = nt->count - 1; o >= 0; o--) {   /* descending: the lowest owner wins */
      int b = nt_ref(nt, o, "block");
      if (b >= 0 && b < nt->count) bo_owner[b] = o;
    }
    bo_nt = nt; bo_count = nt->count;
  }
  return (blk >= 0 && blk < bo_count) ? bo_owner[blk] : -1;
}

struct CgMemoEnt { char *key; int tag; int val; CgMemoEnt *next; };
#define CG_MEMO_BUCKETS 1024
static unsigned cg_memo_hash(const char *s, int tag) {
  return sp_strhash(s) ^ ((unsigned)tag * 2654435761u);
}
int cg_memo_get(Compiler *c, CgMemo *m, const char *key, int tag, int *val) {
  /* appended nodes the answers do not depend on (codegen's own to_s calls)
     keep the memo */
  if (m->tab && m->touches && m->nt == c->nt && m->nscopes == c->nscopes && c->nt->count > m->count) {
    int hit = 0;
    for (int id = m->count; id < c->nt->count && !hit; id++) hit = m->touches(c, id);
    if (!hit) m->count = c->nt->count;
  }
  if (m->tab && (m->nt != c->nt || m->count != c->nt->count || m->nscopes != c->nscopes)) {
    for (int b = 0; b < CG_MEMO_BUCKETS; b++)
      for (CgMemoEnt *e = m->tab[b]; e; ) { CgMemoEnt *nx = e->next; free(e->key); free(e); e = nx; }
    free(m->tab); m->tab = NULL;
  }
  if (!m->tab) {
    m->tab = sp_xcalloc(CG_MEMO_BUCKETS, sizeof *m->tab);
    m->nt = c->nt; m->count = c->nt->count; m->nscopes = c->nscopes;
  }
  for (CgMemoEnt *e = m->tab[cg_memo_hash(key, tag) % CG_MEMO_BUCKETS]; e; e = e->next)
    if (e->tag == tag && sp_streq(e->key, key)) { *val = e->val; return 1; }
  return 0;
}
void cg_memo_put(CgMemo *m, const char *key, int tag, int val) {
  if (!m->tab) return;
  CgMemoEnt *e = sp_xmalloc(sizeof *e);
  e->key = sp_xstrdup(key); e->tag = tag; e->val = val;
  unsigned b = cg_memo_hash(key, tag) % CG_MEMO_BUCKETS;
  e->next = m->tab[b]; m->tab[b] = e;
}

static int re_lit_write_node(Compiler *c, int id) {
  NodeKind k = nt_kind(c->nt, id);
  return k == NK_ConstantWriteNode || k == NK_ConstantPathWriteNode || k == NK_LocalVariableWriteNode ||
         k == NK_LocalVariableOrWriteNode || k == NK_LocalVariableAndWriteNode ||
         k == NK_LocalVariableOperatorWriteNode || k == NK_LocalVariableTargetNode;
}
int re_lit_node(Compiler *c, int nid) {
  if (nid < 0) return -1;
  const NodeTable *nt = c->nt;
  NodeKind ty_k = nt_kind(nt, nid);
  if (ty_k == NK_NONE) return -1;
  if (ty_k == NK_RegularExpressionNode) return nid;
  int want_const = nt_kind_is_constant(ty_k);
  int want_local = ty_k == NK_LocalVariableReadNode && repr_as_ty(c, nid) == TY_REGEX;
  if (!want_const && !want_local) return -1;
  const char *nm = want_const ? const_key_at(c, nid) : nt_str(nt, nid, "name");
  if (!nm) return -1;
  /* a constant's answer is fixed by its name, a local's by its scope and
     name: one scan per key, not per use */
  static CgMemo memo = { .touches = re_lit_write_node };
  Scope *sc = want_local ? comp_scope_of(c, nid) : NULL;
  int tag = want_const ? 1 : sc ? 2 + (int)(sc - c->scopes) : 0;
  int got;
  if (cg_memo_get(c, &memo, nm, tag, &got)) return got;
  int found = -1;
  if (want_local) found = an_regex_local_lit(c, nid);
  /* (the first write of the name in node order whose value is a literal:
     the table's kind index, not a walk of every node per name, which made
     a program of N constants N^2) */
  for (int w = 0, at = -1, nk = 0; want_const && w < 2; w++) {
    /* (the ids ascend, so a write past the one found ends the kind's search; the body reads the table alone, so
       its id array stands while the loop reads it, and a break leaves the loop) */
    const int *ks = nt_nodes_of_kind(nt, w ? NK_ConstantPathWriteNode : NK_ConstantWriteNode, &nk);
    for (int i = 0; i < nk; i++) {
      int k = ks[i];
      if (at >= 0 && k > at) break;
      const char *kn = const_key_at(c, k);
      if (!kn || !sp_streq(kn, nm)) continue;
      int v = nt_ref(nt, k, "value");
      const char *vn = v >= 0 && nt_kind(nt, v) == NK_CallNode ? nt_str(nt, v, "name") : NULL;
      if (vn && is_freeze_name(vn)) v = nt_ref(nt, v, "receiver");
      if (v >= 0 && nt_kind(nt, v) == NK_RegularExpressionNode) { found = v; at = k; break; }
    }
  }
  cg_memo_put(&memo, nm, tag, found);
  return found;
}
int re_lit_index(Compiler *c, int nid) {
  nid = re_lit_node(c, nid);
  if (nid < 0) return -1;
  const char *src = nt_str(c->nt, nid, "unescaped");
  if (!src) return -1;
  int flg = re_engine_flags(nt_regexp_opts(c->nt, nid));
  for (int i = 0; i < g_re.count; i++)
    if (g_re.flg[i] == flg && sp_streq(g_re.src[i], src)) return i;
  /* A literal is two constants, the pattern and its flags, so whether the
     engine can read it is known here rather than at the program's startup,
     where it used to surface as a RegexpError from a build that had reported
     nothing. CRuby reports it from the parse, as a SyntaxError. Checked once
     per distinct literal, after the table lookup above. */
  {
    const char *err = sp_re_literal_error(src, (int)strlen(src), flg);
    if (err) unsupported_feature(c, nid, err);
  }
  if (g_re.count >= g_re.cap) {
    g_re.cap = g_re.cap ? g_re.cap * 2 : 8;
    g_re.src = sp_xrealloc(g_re.src, sizeof(char *) * (size_t)g_re.cap);
    g_re.flg = sp_xrealloc(g_re.flg, sizeof(int) * (size_t)g_re.cap);
    g_re.name = sp_xrealloc(g_re.name, sizeof(char *) * (size_t)g_re.cap);
    g_re.call = sp_xrealloc(g_re.call, sizeof(char *) * (size_t)g_re.cap);
  }
  g_re.src[g_re.count] = (char *)src;
  g_re.flg[g_re.count] = flg;
  /* named by what it matches, as a frozen string literal is (`_fzl_<hash>`),
     not by its place in the table: a literal added to one method moved the
     number of every literal the C met after it, and renamed it in each
     function that used it. The table holds each (source, flags) pair once;
     two pairs whose hash is the same take `_<n>` by the order they came in */
  {
    unsigned hv = 2166136261u;
    for (const char *q = src; *q; q++) hv = (hv ^ (unsigned char)*q) * 16777619u;
    hv = (hv ^ (unsigned)flg) * 16777619u;
    char nm[48], call[52];
    int n = snprintf(nm, sizeof nm, "sp_re_pat_%08x", hv), k = 0;
    for (int i = 0; i < g_re.count; i++)
      if (!strncmp(g_re.name[i], nm, (size_t)n) && (g_re.name[i][n] == '\0' || g_re.name[i][n] == '_')) k++;
    if (k) snprintf(nm + n, sizeof nm - (size_t)n, "_%d", k);
    g_re.name[g_re.count] = sp_xstrdup(nm);
    snprintf(call, sizeof call, "%s()", nm);
    g_re.call[g_re.count] = sp_xstrdup(call);
  }
  return g_re.count++;
}
/* The C call expression for regex table entry i (re_lit_index): a pointer into
   the table, which lives until the next program is emitted */
const char *re_pat_name(int i) {
  static char bad[32];
  if (i < 0 || i >= g_re.count) { snprintf(bad, sizeof bad, "sp_re_pat_%d()", i); return bad; }
  return g_re.call[i];
}
const char *re_lit_src(Compiler *c, int nid) {
  nid = re_lit_node(c, nid);
  return nid < 0 ? NULL : nt_str(c->nt, nid, "unescaped");
}

static void re_once_intern(int nid) {
  for (int i = 0; i < g_re.once_count; i++) if (g_re.once_nid[i] == nid) return;
  SP_VEC_ENSURE(g_re.once_nid, g_re.once_cap, g_re.once_count + 1, 8);
  g_re.once_nid[g_re.once_count++] = nid;
}
/* Emit a regex pattern expression to `b`, handling both static literals and
   interpolated patterns. For interpolated patterns, setup is emitted to
   g_pre and a temp mrb_regexp_pattern* variable name is written to `b`.
   Returns 1 if handled, 0 if nid is not a recognizable regex. */
int emit_regex_pat_to_buf(Compiler *c, int nid, Buf *b) {
  int ri = re_lit_index(c, nid);
  if (ri >= 0) { buf_printf(b, "%s", re_pat_name(ri)); return 1; }
  NodeKind k = nt_kind(c->nt, nid);
  /* one a `&.` guard ran into its temp: its `#{}` does not run again */
  int ran = k == NK_InterpolatedRegularExpressionNode ? ran_first_temp_of(nid) : -1;
  if (ran >= 0) { buf_printf(b, "_t%d", ran); return 1; }
  if (k == NK_InterpolatedRegularExpressionNode && (nt_regexp_opts(c->nt, nid) & NT_RE_ONCE)) {
    /* `/#{x}/o`: interpolated and compiled the first time it runs, the same
       Regexp every time after, as CRuby's once flag does (the pattern is
       the engine's own allocation, never freed, so a static holds it).
       One TU-scope slot per AST node shares the cache when the node is
       emitted on more than one path (nil/non-nil receiver, inlined call). */
    int flg = re_engine_flags(nt_regexp_opts(c->nt, nid));
    int ts = ++g_tmp;
    re_once_intern(nid);
    Buf pre; memset(&pre, 0, sizeof pre);
    Buf pv; memset(&pv, 0, sizeof pv);
    CgPre sv_pre = cg_pre_enter(&pre, g_indent + 1);
    emit_interp(c, nid, &pv);
    cg_pre_leave(sv_pre);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "if (!sp_re_once_%d) {\n", nid);
    buf_drain_to(&pre, g_pre);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "const char *_t%d = %s;\n", ts, pv.p ? pv.p : "\"\"");
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "sp_re_once_%d = re_compile(_t%d, (int64_t)sp_str_byte_len(_t%d), %d);\n", nid, ts, ts, flg);
    emit_indent(g_pre, g_indent);
    buf_puts(g_pre, "}\n");
    free(pv.p);
    buf_printf(b, "sp_re_once_%d", nid);
    return 1;
  }
  if (k == NK_InterpolatedRegularExpressionNode) {
    int flg = re_engine_flags(nt_regexp_opts(c->nt, nid));
    int ts = ++g_tmp, tp = ++g_tmp;
    /* Emit the interpolated pattern into a local buffer: an embedded call that
       roots its own args pushes those decls to g_pre, which must land as whole
       statements before this temp's decl, not inside its initializer (#1498). */
    Buf pv; memset(&pv, 0, sizeof pv);
    emit_interp(c, nid, &pv);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "const char *_t%d = %s;\n", ts, pv.p ? pv.p : "\"\"");
    free(pv.p);
    emit_indent(g_pre, g_indent);
    /* the pattern text may hold a NUL (Regexp.new("a\0b")), and strlen would
       compile only the part before it */
    buf_printf(g_pre, "mrb_regexp_pattern *_t%d = re_compile(_t%d, (int64_t)sp_str_byte_len(_t%d), %d);\n", tp, ts, ts, flg);
    buf_printf(b, "_t%d", tp);
    return 1;
  }
  return 0;
}
int nameset_has(NameSet *s, const char *nm) {
  return sp_namelist_has(s, nm);
}
void nameset_add(NameSet *s, const char *nm) {
  sp_namelist_add(s, nm, 8);
}
/* The distinct out-of-int64 integer LITERALS of this TU. Each was emitted as
   its own sp_bigint_new_str(...) at every use, so one `0xFFFFFFFF00000000`
   written in forty places parsed a decimal string and allocated a Bignum
   forty times over, every time the line ran. An Integer is immutable, so the
   value can be built once per distinct literal and shared: these hold the
   strings, the emitter names slot i, and the slot is filled on first use and
   marked with the other TU globals. */
CgBiglTable g_bigl;
int bigl_intern(const char *v) {
  if (!v) return -1;
  for (int i = 0; i < g_bigl.n; i++) if (sp_streq(g_bigl.val[i], v)) return i;
  SP_VEC_ENSURE(g_bigl.val, g_bigl.cap, g_bigl.n + 1, 16);
  g_bigl.val[g_bigl.n] = sp_xstrdup(v);
  return g_bigl.n++;
}
int bigl_lookup(const char *v) {
  if (!v) return -1;
  for (int i = 0; i < g_bigl.n; i++) if (sp_streq(g_bigl.val[i], v)) return i;
  return -1;
}
void bigl_int_text(Compiler *c, int lit, char out[32]) {
  snprintf(out, 32, "%lld", (long long)nt_int(c->nt, lit, "value", 0));
}
int bigl_shift_text(Compiler *c, int call, char *out, size_t cap) {
  const NodeTable *nt = c->nt;
  if (call < 0 || nt_kind(nt, call) != NK_CallNode || !nt_name_is(nt, call, SYM_LSHIFT)) return 0;
  int recv = nt_ref(nt, call, "receiver"), argc = 0;
  const int *argv = call_args(nt, call, &argc);
  if (recv < 0 || argc != 1 || nt_kind(nt, recv) != NK_IntegerNode || nt_kind(nt, argv[0]) != NK_IntegerNode) return 0;
  if (nt_str(nt, recv, "bigval") || nt_str(nt, argv[0], "bigval") || !repr_of(c, call).big) return 0;
  long long v = (long long)nt_int(nt, recv, "value", 0), n = (long long)nt_int(nt, argv[0], "value", 0);
  if (n < 0 || n > 1024 || v == 0) return 0;
  /* |v| * 2**n in decimal, least significant digit first, by doubling */
  unsigned long long u = v < 0 ? 0ULL - (unsigned long long)v : (unsigned long long)v;
  char dig[400]; int len = 0;
  while (u) { dig[len++] = (char)(u % 10); u /= 10; }
  for (long long k = 0; k < n; k++) {
    int carry = 0;
    for (int i = 0; i < len; i++) { int d = dig[i] * 2 + carry; dig[i] = (char)(d % 10); carry = d / 10; }
    if (carry) { if (len >= (int)sizeof dig) return 0; dig[len++] = (char)carry; }
  }
  size_t need = (size_t)len + (v < 0) + 1;
  if (need > cap) return 0;
  size_t o = 0;
  if (v < 0) out[o++] = '-';
  for (int i = len - 1; i >= 0; i--) out[o++] = (char)('0' + dig[i]);
  out[o] = 0;
  return 1;
}
CgProgFlags g_cgp = { .tu_poly_values = 1 };
/* A value written into a TYPED array's element slot. A value decided at
   run time (poly) goes through the element check, which stores its own kind
   and refuses a foreign one with TypeError rather than coercing it (#4481);
   a statically typed value is emitted as it is (the emitter's own
   int/float/string forms already convert between the numeric kinds). An
   element slot takes nil, so a nilable Integer passes its nil, as `<<`
   and `[]=` store it, rather than the strict slot's TypeError: analyze marks
   the array it lands in (unshift, insert, fill) as able to hold one.

   How the element is held is the container's ty_traits row (rt, the
   Array's kind, or the Hash's whose value it is): its elem_held column
   names the kind, and its elem_sfx the suffix of the runtime entries that
   store it. A String Array, and a Hash of String values, hold the String's
   handle (sp_strelem), stored through the `_e` entries: the value is taken
   as its handle where it is written (emit_typed_elem_hold), so a String in
   hand is stored as itself rather than handed over as its bytes for the
   runtime to find the handle again. */
void emit_typed_elem_value(Compiler *c, int node, TyKind rt, Buf *b) {
  TyKind et = typed_elem_kind(rt);
  Repr vr = repr_of(c, node);
  TyKind vt = vr.as_ty;
  Buf v; memset(&v, 0, sizeof v);
  int is_held = 0;
  if (vr.kind == RK_BOXED && (et == TY_INT || et == TY_FLOAT || et == TY_STRING)) {
    if (et == TY_STRING && typed_elem_is_handle(rt)) {
      buf_puts(&v, ty_is_hash(rt) ? "sp_poly_hval_e(" : "sp_poly_elem_e(");
      emit_expr(c, node, &v);
      buf_puts(&v, ")");
      is_held = 1;
    }
    else {
      buf_printf(&v, "sp_poly_elem_%s(", et == TY_INT ? "i" : et == TY_FLOAT ? "f" : "s");
      emit_expr(c, node, &v);
      buf_puts(&v, ")");
    }
  }
  /* An untyped value that never arrives -- an unresolved call's raise token,
     a call to a method that answers no value -- is coerced for its raise, as
     in the other typed slots. The numeric forms discard the token already. */
  else if (vt == TY_UNKNOWN && (et == TY_STRING || call_answers_no_value(c, node)))
    emit_unresolved_coerced(c, node, et, &v);
  else if (et == TY_INT) emit_int_expr_nilable(c, node, &v);
  else if (et == TY_FLOAT) emit_float_expr(c, node, &v);
  else is_held = emit_typed_elem_coerce(c, node, rt, ty_is_hash(rt) ? "a Hash element store" : "an Array element", &v);
  if (is_held) buf_puts(b, v.p ? v.p : "");
  else emit_typed_elem_hold(c, node, rt, v.p ? v.p : "", b);
  free(v.p);
}
/* The push entry's suffix for the Array kind rt (or element kind name k, where only the name is in hand)
   where nil_store_sfx chose sfx: the row's (typed_elem_store_sfx: `_e` for an Array that holds the handle)
   where the nil store chose none */
static const char *elem_push_sfx(TyKind rt, const char *sfx) {
  return sfx[0] ? sfx : typed_elem_store_sfx(rt);
}
const char *array_push_sfx(const char *k, const char *sfx) {
  return elem_push_sfx(array_kind_ty(k), sfx);
}
/* The ONE formatter of the name of a typed container's store or search entry: `sp_<cname>Array_<op><sfx>`
   (hash: `sp_<cname>Hash_<op><sfx>`) for the operation `op` (push, set, insert, index, rindex, has_value, ...)
   on the container of kind rt. The suffix is the container row's (typed_elem_store_sfx: `_e` for a
   container that holds the handle, so no name for a deleted bytes entry is ever formatted), or the nil store
   the caller chose (nil_sfx, "" when it chose none: `_nilable`, `_o`). tools/entry_names_check.rb fails a
   store or search name formatted anywhere else in src/. */
void emit_elem_entry(Buf *b, int hash, TyKind rt, const char *cname, const char *op, const char *nil_sfx) {
  buf_printf(b, "sp_%s%s_%s%s", cname ? cname : "", hash ? "Hash" : "Array", op, elem_push_sfx(rt, nil_sfx));
}
void emit_array_entry(Buf *b, const char *k, const char *op) { emit_elem_entry(b, 0, array_kind_ty(k), k, op, ""); }
void emit_hash_entry(Buf *b, TyKind hrt, const char *op) { emit_elem_entry(b, 1, hrt, ty_hash_cname(hrt), op, ""); }
/* `sp_<k>Array_push(_t<t>, <text>)` for an element kind k: the text as the kind's push takes it
   (a String Array: its handle). No semicolon. */
void emit_kind_push(Compiler *c, Buf *b, const char *k, int t, const char *text) {
  emit_array_entry(b, k, "push"); buf_printf(b, "(_t%d, ", t);
  emit_typed_elem_hold(c, -1, array_kind_ty(k), text, b);
  buf_puts(b, ")");
}
/* Render only the physical store. Callers supply stable operands in Ruby
   order, including a String handle or a box for a checked store. */
void emit_array_push_call(Buf *b, ArrayPushPlan p, const char *recv, const char *value) {
  const char *k = repr_array_cname(p.array);
  int opt = p.input == AP_OPTIONAL ||
            ((p.input == AP_CHECK || p.input == AP_UNRESOLVED) && ty_is_int_or_float(p.element));
  emit_elem_entry(b, 0, p.array, k, "push", opt ? "_nilable" : "");
  buf_printf(b, "(%s, ", recv);
  if (p.input == AP_CHECK)
    buf_printf(b, "sp_poly_elem_%c(%s)", p.element == TY_INT ? 'i' : p.element == TY_FLOAT ? 'f' : 'e', value);
  else buf_puts(b, value);
  buf_puts(b, ")");
}
/* Can a value of an Integer-valued typed Hash (kind rt, receiver recv) be
   nil? Where analyze marked the Hash as able to hold one (hash_vals_nullable,
   D3b-ii) its values are read through `_vget`, with the nil. */
int hash_int_vals_nil(Compiler *c, int recv, TyKind rt) {
  return (rt == TY_STR_INT_HASH || rt == TY_INT_INT_HASH) && hash_vals_nullable(c, recv);
}
/* text, an element (or value) read from a typed container as the container
   holds it (typed_elem_held), boxed: a String one, held as the handle, boxes
   as the handle's own box (SP_SEBOX, nil for NULL), which keeps its
   identity; any other as emit_boxed_text boxes its kind. */
void emit_held_boxed_text(Compiler *c, TyKind held, const char *text, Buf *b) {
  if (held == TY_STRING) buf_printf(b, "SP_SEBOX(%s)", text);
  else emit_boxed_text(c, held, text, b);
}
/* Value node into an element of typed Array kind rt, as its slot converts
   or refuses it (emit_coerce), the face aside: where the element is held as
   the handle, a String of either face, which that slot takes as it is
   (CF_FIT, its text under sp_strbuf_read), is written as it is, for
   emit_typed_elem_hold to take its handle. An element another String
   container answers (one_str_elem_call) is written as the handle that
   container holds (strh_elem_handle_text), the element as it is held
   already: the answer is 1 then, and the text is not handed to
   emit_typed_elem_hold; 0 for every other text. */
int emit_typed_elem_coerce(Compiler *c, int node, TyKind rt, const char *what, Buf *b) {
  TyKind et = typed_elem_kind(rt), from = TY_UNKNOWN;
  if (typed_elem_is_handle(rt) && repr_coerce_plan(c, node, et, CO_HOLD, &from) == CF_FIT &&
      (ty_is_string(from))) {
    emit_strbuf_handle_of(c, node, b);
    return 1;
  }
  emit_coerce(c, node, et, CO_HOLD, what, b);
  return 0;
}
/* A converted element is already rendered as bytes. Its owner (including
   a frozen literal's static object) comes from the runtime byte view. */
void emit_typed_elem_hold(Compiler *c, int node, TyKind rt, const char *text, Buf *b) {
  if (!typed_elem_is_handle(rt)) { buf_puts(b, text); return; }
  if (node >= 0 && nt_kind(c->nt, node) == NK_NilNode) { buf_puts(b, "NULL"); return; }
  buf_printf(b, "sp_strface_h_bytes(%s)", text);
}
/* Whether value node, written into an element of rt, may be given a new
   handle on its way in (emit_typed_elem_hold). Nil is stored as NULL, and
   a variable's read that yields the handle its slot holds (repr_of's handle
   face, as operand_may_allocate asks it) is the slot's String itself,
   rooted by the slot: neither is new. Any other value may be, and is held
   by nothing until the store, so an operand of the store that allocates
   (the receiver, the index) is read, and rooted, ahead of it. A value's
   type does not say which face its text comes in (a String call on a
   handle local can be typed the handle and answer bytes), so only the
   read's own answer is taken. */
int typed_elem_hold_may_make(Compiler *c, int node, TyKind rt) {
  if (!typed_elem_is_handle(rt)) return 0;
  node = nt_paren_single(c->nt, node);
  if (node < 0) return 0;
  NodeKind k = nt_kind(c->nt, node);
  if (k == NK_NilNode) return 0;
  /* a frozen literal is held as its own static object */
  if (k == NK_StringNode && repr_frozen_literal(c, node)) return 0;
  return 1;
}
void emit_local_ref(Compiler *c, int scope_node, const char *name, Buf *b) {
  emit_scope_local_ref(c, scope_node >= 0 ? comp_scope_of(c, scope_node) : NULL, name, b);
}
/* The name the held chain's shim (emit_held_self_answer_shim) gives its shadow copy of a String. A Ruby local cannot
   start with an uppercase letter, so `lv_Sh<T>` is no program local's C
   name, where `lv__sh1`, the old spelling, was the C name of a program
   local `_sh1`. A shadow read is known by its view (VR_STR_SHADOW 2),
   not by its name. */
ShimShadow sb_held_shadow_cname(int tH) {
  ShimShadow n;
  snprintf(n.s, sizeof n.s, "lv_Sh%d", tH);
  return n;
}
void emit_scope_local_ref(Compiler *c, Scope *s, const char *name, Buf *b) {
  const char *rn = rename_local(name);
  /* A name renamed inside the proc body is the renaming's local, not the
     capture: a proc body starts with no renames (ren_park), so a rename
     here is one the body pushed, such as a default argument's binding of
     the callee's parameter (`text v.to_s` in a block that captured an
     outer `obj`, where text's default is `obj.length`, #9263) */
  if (rn == name && cg_is_captured(name)) {
    /* A TY_PROC capture is stored as (sp_int)(uintptr_t)sp_Proc* in the cell.
       Cast it back to sp_Proc* so call sites work. A heap-object cell is a real
       typed pointer, so its deref is already the right lvalue (no cast). */
    LocalVar *clv = s ? scope_local(s, name) : NULL;
    if (clv && clv->type == TY_PROC)
      buf_printf(b, "(sp_Proc *)(uintptr_t)(*((%s *)_cap)->c_%s)", g_cg.fn.cap_struct, name);
    else
      buf_printf(b, "(*((%s *)_cap)->c_%s)", g_cg.fn.cap_struct, name);
    return;
  }
  LocalVar *lv = s ? scope_local(s, name) : NULL;
  if (lv && lv->is_cell) {
    /* Through the rename map, exactly as the plain form below: a method
       INLINED at its call site renames its locals, and the cell form did not
       follow -- the prologue declared `lv__y1_n` while the body read
       `(*_cell_n)`, which nothing declared (#4088). Outside an inline the map
       is empty and this is the name itself. */
    if (lv->type == TY_PROC) buf_printf(b, "(sp_Proc *)(uintptr_t)(*_cell_%s)", rn);
    else buf_printf(b, "(*_cell_%s)", rn);
    return;
  }
  buf_printf(b, "lv_%s", rn);
}
void emit_yblk_ref(Buf *b) {
  /* The lowered method's block param: the declared &block name when the def
     has one, else the synthetic __yblk__. */
  const char *nm =
      (g_cg.fn.lowered_blk_name && g_cg.fn.lowered_blk_name[0]) ? g_cg.fn.lowered_blk_name : "__yblk__";
  if (cg_is_captured(nm)) {
    buf_printf(b, "(sp_Proc *)(uintptr_t)(*(((%s *)_cap)->c_%s))", g_cg.fn.cap_struct, nm);
  }
  /* A yield inside a lifted Thread/Fiber body reaches the forwarded block
     through the shared cell the body's frame carries, not a local (#3355). */
  else if (g_cg.fn.yblk_celled) {
    buf_printf(b, "(sp_Proc *)(uintptr_t)(*_cell_%s)", nm);
  }
  else {
    buf_printf(b, "lv_%s", nm);
  }
}
void emit_tail_lead(Buf *b) {
  if (g_cg.fn.res.var) buf_printf(b, "%s = ", g_cg.fn.res.var);
  else buf_puts(b, "return ");
}
/* The C representation of Ruby `nil` for a concretely-typed slot (vs
   default_value's zero-value): a fresh block-local starts nil, and several
   types have a nil of their own (NULL string, the oint's flag for a number,
   (sp_sym)-1). Types with none fall back to the zero value. */
const char *nil_value(TyKind t) {
  /* a builtin kind's nil is its ty_traits row's (types.c): a String, an
     Integer, a Float and a boxed value have one; any other kind, none */
  const TyTraits *tr = ty_traits_of(t);
  return tr ? tr->nil : NULL;
}

/* Conditional and operator writes read the slot. A previous assignment
   may not have run or its frozen check may have raised. */
static int cvar_has_read_modify_write(Compiler *c, const char *nm) {
  const NodeTable *nt = c->nt;
  if (!nm) return 0;
  NT_FOREACH_KIND(nt, NK_ClassVariableOperatorWriteNode, id)
    if (sp_streq(nt_str(nt, id, "name"), nm)) return 1;
  NT_FOREACH_KIND(nt, NK_ClassVariableAndWriteNode, id)
    if (sp_streq(nt_str(nt, id, "name"), nm)) return 1;
  NT_FOREACH_KIND(nt, NK_ClassVariableOrWriteNode, id)
    if (sp_streq(nt_str(nt, id, "name"), nm)) return 1;
  return 0;
}

/* Is the write or assignment target `id` a statement of a class or module
   body that runs when the program loads, under no condition? */
static int cvar_write_in_body(Compiler *c, const int *par, int id) {
  const NodeTable *nt = c->nt;
  int in_class = 0;
  while (par[id] >= 0 && (nt_kind(nt, par[id]) == NK_MultiWriteNode || nt_kind(nt, par[id]) == NK_MultiTargetNode ||
                          nt_kind(nt, par[id]) == NK_SplatNode))
    id = par[id];
  for (int p = par[id]; p >= 0; p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_ProgramNode) return in_class;
    if (k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode) in_class = 1;
    else if (k != NK_StatementsNode) return 0;
  }
  return 0;
}

static int cvar_name_cmp(const void *a, const void *b) {
  return strcmp(*(const char *const *)a, *(const char *const *)b);
}

/* Is each class variable `nm` of the program set by such a statement? A
   read of one that is takes no check. The names that are not are listed
   once, at the first question (all asked while emitting C). */
static int cvar_surely_set(Compiler *c, const char *nm) {
  if (!c->cvar_unset.built) {
    const NodeTable *nt = c->nt;
    const int *par = comp_parent_map(c);
    unsigned char **set = sp_xcalloc((size_t)c->nclasses + 1, sizeof *set);
    for (int i = 0; i < c->nclasses; i++) set[i] = sp_xcalloc((size_t)c->classes[i].ncvars + 1, 1);
    for (int pass = 0; pass < 2; pass++) {
      NodeKind wk = pass ? NK_ClassVariableTargetNode : NK_ClassVariableWriteNode;
      NT_FOREACH_KIND(nt, wk, id) {
        HolderRef h;
        if (!cvar_write_in_body(c, par, id) || !holder_of_node(c, id, &h) || h.cid < 0) continue;
        if (h.idx >= 0) set[h.cid][h.idx] = 1;
      }
    }
    int cap = 0;
    for (int i = 0; i < c->nclasses; i++) {
      for (int j = 0; j < c->classes[i].ncvars; j++) {
        const char *cv = c->classes[i].cvars[j];
        if (set[i][j] || comp_cvar_owner(c, i, cv) != i) continue;
        SP_VEC_ENSURE(c->cvar_unset.names, cap, c->cvar_unset.n + 1, 8);
        c->cvar_unset.names[c->cvar_unset.n++] = cv;
      }
      free(set[i]);
    }
    free(set);
    if (c->cvar_unset.n) qsort(c->cvar_unset.names, (size_t)c->cvar_unset.n, sizeof *c->cvar_unset.names, cvar_name_cmp);
    c->cvar_unset.built = 1;
  }
  return !c->cvar_unset.n ||
         !bsearch(&nm, c->cvar_unset.names, (size_t)c->cvar_unset.n, sizeof *c->cvar_unset.names, cvar_name_cmp);
}

/* Does the program ask whether class variable `nm` ("@@x") is set yet --
   `defined?(@@x)`, `class_variable_defined?(:@@x)`, or
   `class_variable_get(:@@x)`, which raises while it is not? Only such a
   cvar carries a cvar_<C>_<x>__set flag, so every other program's writes
   stay plain stores. */
static int probed_name_cmp(const void *a, const void *b) { return strcmp(*(const char *const *)a, *(const char *const *)b); }
static const char cvar_probed_any[] = "";
/* the name node k asks about, cvar_probed_any for a computed one, or NULL */
static const char *cvar_probed_at(const NodeTable *nt, int k) {
  NodeKind kk = nt_kind(nt, k);
  if (kk == NK_ClassVariableOperatorWriteNode || kk == NK_ClassVariableAndWriteNode || kk == NK_ClassVariableOrWriteNode)
    return nt_str(nt, k, "name");
  /* an access two holders may overtake asks both holders' flags */
  if (nt_is_cvar_kind(kk)) return nt_int(nt, k, "cvo_front", 0) ? nt_str(nt, k, "name") : NULL;
  if (kk == NK_DefinedNode) {
    int v = nt_ref(nt, k, "value");
    return nt_kind(nt, v) == NK_ClassVariableReadNode ? nt_str(nt, v, "name") : NULL;
  }
  if (kk != NK_CallNode || !is_cvar_reflection_name(nt_str(nt, k, "name")) || is_cvar_set_name(nt_str(nt, k, "name"))) return NULL;
  int an = 0; int aa = nt_ref(nt, k, "arguments");
  const int *av = aa >= 0 ? nt_arr(nt, aa, "arguments", &an) : NULL;
  if (an < 1) return NULL;
  NodeKind ak = nt_kind(nt, av[0]);
  return ak == NK_SymbolNode ? nt_str(nt, av[0], "value") : ak == NK_StringNode ? nt_str(nt, av[0], "content") : cvar_probed_any;
}
int cvar_defined_probed(Compiler *c, const char *nm) {
  /* the names asked about, sorted: read once, until the table changes */
  static const char **names;
  static int n, cap, k_count, any;
  static const NodeTable *k_nt;
  static NtStamp k_st;
  static unsigned long k_edits;
  const NodeTable *nt = c->nt;
  if (!nm) return 0;
  if (cvar_may_be_missing(c, nm)) return 1;   /* (one updated in place is among the names asked about) */
  /* (class_variables lists the ones set) */
  if (an_calls_named_first(c, "class_variables") >= 0) return 1;
  if (k_nt != nt || k_count != nt->count || k_edits != nt->edits || !nt_stamp_holds(nt, k_st, 0)) {
    n = any = 0;
    for (int k = 0; k < nt->count; k++) {
      const char *s = cvar_probed_at(nt, k);
      if (!s) continue;
      if (s == cvar_probed_any) any = 1;
      if (n == cap) {
        cap = cap ? cap * 2 : 16;
        names = sp_xrealloc(names, sizeof *names * (size_t)cap);
      }
      names[n++] = s;
    }
    if (n > 1) qsort(names, (size_t)n, sizeof *names, probed_name_cmp);
    k_nt = nt; k_count = nt->count; k_edits = nt->edits; k_st = nt_stamp(nt);
  }
  return any || (n > 0 && bsearch(&nm, names, (size_t)n, sizeof *names, probed_name_cmp) != NULL);
}

/* May a read of `nm` find it unset: no class body surely assigns it, or a
   call may remove it? */
int cvar_may_be_missing(Compiler *c, const char *nm) {
  const NodeTable *nt = c->nt;
  if (!nm) return 0;
  if (!cvar_surely_set(c, nm)) return 1;
  for (int k = an_calls_named_first(c, "remove_class_variable"); k >= 0; k = an_calls_named_next(k)) {
    int an = 0; int aa = nt_ref(nt, k, "arguments");
    const int *av = aa >= 0 ? nt_arr(nt, aa, "arguments", &an) : NULL;
    if (an != 1) continue;
    NodeKind ak = nt_kind(nt, av[0]);
    const char *s = ak == NK_SymbolNode ? nt_str(nt, av[0], "value") : ak == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
    if (s && sp_streq(s, nm)) return 1;
  }
  return 0;
}

/* An unassigned or removed variable raises NameError on read. */
int cvar_may_be_unset(Compiler *c, const char *nm) {
  return nm && (cvar_has_read_modify_write(c, nm) || cvar_may_be_missing(c, nm));
}

/* Is class variable read `id` one Ruby does not run: its value is dropped,
   as a statement's is, or a braced Hash's or a Range's it is written in? (An
   Array literal or an interpolation reads what it holds even so.) The value
   of a `begin` that rescues, of a rescue clause and of either side of a
   `rescue` modifier is read even when unused. */
static int cvar_read_dropped(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int n = id;
  for (int p = par[n]; p >= 0; p = par[n]) {
    NodeKind k = nt_kind(nt, p);
    if (k != NK_HashNode && k != NK_AssocNode && k != NK_RangeNode) break;
    n = p;
  }
  /* (the left of `||` or `&&` is run for its test) */
  for (int q = n, p = par[n]; p >= 0; q = p, p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if ((k == NK_OrNode || k == NK_AndNode) && nt_ref(nt, p, "left") == q) return 0;
  }
  VpUp up;
  VpUpKind u = vp_climb(nt, par, n, 0, &up);
  /* (a class body's `begin` is run as a statement with no list above it) */
  if (u != VPU_DROPPED && !(u == VPU_ROOT && nt_kind(nt, up.node) == NK_BeginNode) &&
      !(u == VPU_ENDED && (vp_up_effect_clause(nt, &up) || vp_up_loop(nt, &up) >= 0))) return 0;
  for (int q = n, p = par[n]; p >= 0; q = p, p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_RescueModifierNode) return 0;
    if (k == NK_RescueNode && nt_ref(nt, p, "statements") == q) return 0;
    if (k == NK_BeginNode && nt_ref(nt, p, "statements") == q && nt_ref(nt, p, "rescue_clause") >= 0 &&
        nt_ref(nt, p, "else_clause") < 0) return 0;
    if (p == up.parent) break;
  }
  return 1;
}

/* Does read `id` of class variable `nm` check that it is set? */
int cvar_read_checked(Compiler *c, int id, const char *nm) {
  return cvar_may_be_unset(c, nm) && !cvar_read_dropped(c, id);
}

/* Mark class `cid`'s cvar `nm` as assigned ahead of a store to it: a
   statement (`cvar_C_x__set = 1; `) or, with as_expr, the head of a comma
   expression (`cvar_C_x__set = 1, `). Nothing when nothing probes it. */
void emit_cvar_set_flag(Compiler *c, int cid, const char *nm, int as_expr, Buf *b) {
  if (cid < 0 || !nm || !cvar_defined_probed(c, nm)) return;
  buf_printf(b, "cvar_%s_%s__set = 1%s", comp_class_sym(&c->classes[cid]), nm + 2, as_expr ? ", " : "; ");
}

/* Does the program ask `defined?($g)` of global `canon` ("g"), where the
   answer turns on whether a write has run, and can each write of the global
   mark that it ran? A plain write, an op-write, `||=` and a multiple
   assignment's target can (a rescue's `=> $g` and a `for $g`, which the
   desugar rewrites into plain writes, leave their targets detached); a
   global that any other target writes keeps the answer of whether some
   write exists (emit_defined_value). The names an `alias $a $b` joins
   share one flag: the global's own, which a write through either name
   sets and defined? of either name reads (an alias with a name outside
   the program's globals, `alias $m $~`, keeps the old answer). Only such
   a global carries a gvdef_<g> flag, so every other program's writes stay
   plain stores. */
int is_c_ident(const char *s);
/* Is `nm` ("$g") a name of the global whose own name is `canon` (no `$`)? */
static int gvar_names_canon(Compiler *c, const char *nm, const char *canon) {
  return nm && nm[0] == '$' && nm[1] && sp_streq(comp_resolve_gvar(c, nm + 1), canon);
}
int gvar_defined_probed(Compiler *c, const char *canon) {
  const NodeTable *nt = c->nt;
  if (gvar_name_runtime_owned(canon)) return 0;
  int asked = 0;
  NT_FOREACH_KIND(nt, NK_DefinedNode, k) {
    int v = nt_ref(nt, k, "value");
    if (v >= 0 && nt_kind(nt, v) == NK_GlobalVariableReadNode &&
        gvar_names_canon(c, nt_str(nt, v, "name"), canon)) { asked = 1; break; }
  }
  if (!asked) return 0;
  NT_FOREACH_KIND(nt, NK_AliasGlobalVariableNode, k) {
    int nn = nt_ref(nt, k, "new_name"), on = nt_ref(nt, k, "old_name");
    const char *nw = nn >= 0 ? nt_str(nt, nn, "name") : NULL, *old = on >= 0 ? nt_str(nt, on, "name") : NULL;
    int joined = nw && old && nw[0] == '$' && old[0] == '$' && is_c_ident_u8(nw + 1) && is_c_ident_u8(old + 1);
    if (!joined && (gvar_names_canon(c, nw, canon) || gvar_names_canon(c, old, canon))) return 0;
  }
  const int *par = NULL;
  NT_FOREACH_KIND(nt, NK_GlobalVariableTargetNode, k) {
    const char *tn = nt_str(nt, k, "name");
    if (!gvar_names_canon(c, tn, canon)) continue;
    if (!par) par = comp_parent_map(c);
    int p = par[k];
    while (p >= 0 && (nt_kind(nt, p) == NK_MultiTargetNode || nt_kind(nt, p) == NK_SplatNode)) p = par[p];
    if (p >= 0 && nt_kind(nt, p) != NK_MultiWriteNode) return 0;
  }
  return 1;
}
/* The gvdef_<g> flag of the global write or multiple assignment `id` sets
   once the write has run: a statement (`gvdef_g = 1; `) for each global it
   writes that gvar_defined_probed holds. `$g &&= v` sets none: it writes
   only a global that holds a true value, which a write gave it already. */
static void gvar_set_flags_rec(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_GlobalVariableWriteNode || k == NK_GlobalVariableOperatorWriteNode ||
      k == NK_GlobalVariableOrWriteNode || k == NK_GlobalVariableTargetNode) {
    HolderRef h;
    if (holder_of_node_in(c, id, g_cg.self.class_body_id, &h) && h.lv && !h.runtime_owned &&
        gvar_defined_probed(c, h.lv->name))
      buf_printf(b, "gvdef_%s = 1; ", h.lv->name);
    return;
  }
  if (k != NK_MultiWriteNode && k != NK_MultiTargetNode) return;
  static const char *const lists[] = { "lefts", "rights" };
  for (int l = 0; l < 2; l++) {
    int n = 0; const int *xs = nt_arr(nt, id, lists[l], &n);
    for (int i = 0; i < n; i++) gvar_set_flags_rec(c, xs[i], b);
  }
  int r = nt_ref(nt, id, "rest");
  if (r >= 0 && nt_kind(nt, r) == NK_SplatNode) r = nt_ref(nt, r, "expression");
  if (r >= 0) gvar_set_flags_rec(c, r, b);
}
/* The flags statement `id` sets after it runs, or NULL for none */
char *gvar_set_flags(Compiler *c, int id) {
  NodeKind k = nt_kind(c->nt, id);
  if (k != NK_GlobalVariableWriteNode && k != NK_GlobalVariableOperatorWriteNode &&
      k != NK_GlobalVariableOrWriteNode && k != NK_MultiWriteNode) return NULL;
  Buf f = {0};
  gvar_set_flags_rec(c, id, &f);
  return f.p;
}

/* CRuby's NameError for class variable `nm` that class `cid` neither
   declares nor has set yet, "uninitialized class variable @@x in C", its
   receiver (the class) and name staged inside the message argument, so
   the text still opens with the raise the tail emitters recognize */
static void emit_cvar_name_error_staged(Compiler *c, int cid, const char *nm, const char *stage, Buf *b) {
  buf_printf(b, "sp_raise_cls(\"NameError\", (sp_exc_stage_recv(sp_box_class((sp_Class){%d})), "
                "%s(\"%s\"), \"uninitialized class variable %s in %s\"))",
             cid, stage, nm, nm, class_ruby_name(c, cid) ? class_ruby_name(c, cid) : c->classes[cid].name);
}

void emit_cvar_name_error(Compiler *c, int cid, const char *nm, Buf *b) {
  emit_cvar_name_error_staged(c, cid, nm, "sp_exc_stage_name", b);
}

static int cvar_written_cmp(const void *a, const void *b) {
  return strcmp(*(const char *const *)a, *(const char *const *)b);
}

/* Does the program write a Symbol of class variable name `nm`, as the
   variable or as `:nm`? The names are listed once, at the first question. */
static int cvar_name_written(Compiler *c, const char *nm) {
  if (!c->cvar_written.built) {
    int cap = 0;
    for (int i = 0; i < c->nclasses; i++)
      for (int j = 0; j < c->classes[i].ncvars; j++) {
        SP_VEC_ENSURE(c->cvar_written.names, cap, c->cvar_written.n + 1, 8);
        c->cvar_written.names[c->cvar_written.n++] = c->classes[i].cvars[j];
      }
    NT_FOREACH_KIND(c->nt, NK_SymbolNode, s) {
      const char *v = nt_str(c->nt, s, "value");
      if (!v || v[0] != '@' || v[1] != '@') continue;
      SP_VEC_ENSURE(c->cvar_written.names, cap, c->cvar_written.n + 1, 8);
      c->cvar_written.names[c->cvar_written.n++] = v;
    }
    if (c->cvar_written.n) qsort(c->cvar_written.names, (size_t)c->cvar_written.n, sizeof *c->cvar_written.names, cvar_written_cmp);
    c->cvar_written.built = 1;
  }
  return c->cvar_written.n &&
         bsearch(&nm, c->cvar_written.names, (size_t)c->cvar_written.n, sizeof *c->cvar_written.names, cvar_written_cmp);
}

/* NameError#name is the Symbol of the name where there is one, else the
   String the call was given, as CRuby's is */
void emit_cvar_name_error_given(Compiler *c, int cid, const char *nm, int given_string, Buf *b) {
  emit_cvar_name_error_staged(c, cid, nm,
                              given_string && !cvar_name_written(c, nm) ? "sp_exc_stage_name_str" : "sp_exc_stage_name", b);
}

/* CRuby's RuntimeError for an access mark_overtaken_class_vars marked,
   where both holders of its class variable are set (and an include that
   mixes a module holder in has run, cvar_mixin_cells): the condition and the
   raise, `(<both set> ? (sp_raise_cls(...), 0) : 0)`. Nothing for an
   unmarked node. */
int emit_cvar_overtaken_check(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  int f = (int)nt_int(nt, id, "cvo_front", 0) - 1, t = (int)nt_int(nt, id, "cvo_target", 0) - 1;
  const char *nm = nt_str(nt, id, "name");
  if (f < 0 || t < 0 || f >= c->nclasses || t >= c->nclasses || !nm) return 0;
  const char *fn = class_ruby_name(c, f), *tn = class_ruby_name(c, t);
  buf_printf(b, "((cvar_%s_%s__set && cvar_%s_%s__set", comp_class_sym(&c->classes[f]), nm + 2, comp_class_sym(&c->classes[t]), nm + 2);
  /* (and, for a module holder, one of the includes that mix it in has run) */
  int k = (int)nt_int(nt, id, "cvo_cref", 0) - 1, holders[2] = { f, t };
  for (int h = 0; h < 2; h++) {
    int cells[16], nc = cvar_mixin_cells(c, k, holders[h], cells, 16);
    for (int i = 0; i < nc; i++) {
      buf_puts(b, i ? " || " : " && (");
      emit_mixin_cell_test(c, cells[i], b);
    }
    if (nc > 0) buf_puts(b, ")");
  }
  buf_printf(b, ") ? (sp_raise_cls(\"RuntimeError\", \"class variable %s of %s is overtaken by %s\"), 0) : 0)",
             nm, fn ? fn : c->classes[f].name, tn ? tn : c->classes[t].name);
  return 1;
}

/* The flag set after the store, in value position: `(cvar = rhs` + this +
   `)` keeps the cvar's value as the expression's, and the right-hand side
   still sees the cvar unset. */
void emit_cvar_set_flag_after(Compiler *c, int cid, const char *nm, Buf *b) {
  if (cid < 0 || !nm || !cvar_defined_probed(c, nm)) return;
  buf_printf(b, ", cvar_%s_%s__set = 1, cvar_%s_%s", comp_class_sym(&c->classes[cid]), nm + 2,
             comp_class_sym(&c->classes[cid]), nm + 2);
}

static int subtree_has_param_named(const Compiler *c, int id, const char *nm);
int subtree_has_param_named_pub(const Compiler *c, int id, const char *nm) {
  return subtree_has_param_named(c, id, nm);
}
typedef struct { const Compiler *c; const char *nm; } ParamNamedCtx;
static NtWalkAction subtree_has_param_named_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  ParamNamedCtx *u = (ParamNamedCtx *)ud;
  NodeKind k = nt_kind(nt, id);
  /* numbered params (_1.._9): the NumberedParametersNode carries no child
     parameter nodes, yet the block's locals list contains the names. */
  if (k == NK_NumberedParametersNode) {
    int max = (int)nt_int(nt, id, "maximum", 0);
    for (int q = 0; q < max; q++)
      if (sp_streq(u->nm, numbered_param_name((Compiler *)u->c, id, q))) return NT_WALK_STOP;
  }
  if (k == NK_ItParametersNode && sp_streq(u->nm, "it")) return NT_WALK_STOP;
  if (nt_is_param_kind(k) || k == NK_LocalVariableTargetNode) {
    const char *pn = nt_str(nt, id, "name");
    if (pn && sp_streq(pn, u->nm)) return NT_WALK_STOP;
  }
  return NT_WALK_CONTINUE;
}
static int subtree_has_param_named(const Compiler *c, int id, const char *nm) {
  ParamNamedCtx u = { c, nm };
  return nt_walk_preorder(c->nt, id, subtree_has_param_named_cb, &u);
}

/* A FRESH cell for a captured block variable, at the top of an invocation:
   the capture struct copies the current cell pointer at proc creation, so
   per-iteration closures each keep their own binding. `cellv` names the
   cell variable -- the frame's `_cell_x`, or the capture slot when the body
   is inlined inside a proc function (#4127). */
static void emit_fresh_cell(Compiler *c, LocalVar *lv, const char *cellv, Buf *b, int indent) {
  emit_indent(b, indent);
  /* an Integer or Float slot holding its nil beside the value: a cell of the oint */
  if (oint_kind(lv->type) && slot_is_oint(lv)) {
    const char *ot = oint_ctype(lv->type);
    buf_printf(b, "%s = (%s *)sp_gc_alloc(sizeof(%s), NULL, NULL); *%s = %s;\n", cellv, ot, ot, cellv, oint_nil(lv->type));
  }
  else if (lv->type == TY_FLOAT) {
    buf_printf(b, "%s = (sp_float *)sp_gc_alloc(sizeof(sp_float), NULL, NULL); *%s = SP_FLT(0.0);\n", cellv, cellv);
  }
  else if (lv->type == TY_POLY) {
    buf_printf(b, "%s = (sp_RbVal *)sp_gc_alloc(sizeof(sp_RbVal), NULL, sp_cell_scan_rbval); *%s = sp_box_nil();\n", cellv, cellv);
  }
  else if (cell_value_struct(lv->type)) {
    /* a by-value struct rides a cell of its own type, as the two cell
       prologues already say; without this arm the reset fell through to
       the sp_int else and assigned an sp_int * to an sp_Class * */
    const char *vs = cell_value_struct(lv->type);
    buf_printf(b, "%s = (%s *)sp_gc_alloc(sizeof(%s), NULL, %s); *%s = %s;\n",
               cellv, vs, vs, cell_value_struct_scan(lv->type), cellv,
               cell_value_struct_empty(lv->type));
  }
  else if (lv->type != TY_PROC && lv->type != TY_INT && lv->type != TY_BOOL &&
           lv->type != TY_SYMBOL && lv->type != TY_UNKNOWN && cell_is_typed_ptr(c, lv)) {
    Repr lr = repr_of_slot(c, lv);
    const char *cell_scan = cell_scan_fn_h(lr.as_ty, lr.handle);
    buf_printf(b, "%s = (", cellv); emit_repr_ctype(c, lr, b);
    buf_puts(b, " *)sp_gc_alloc(sizeof(");
    emit_repr_ctype(c, lr, b);
    buf_printf(b, "), NULL, %s); *%s = NULL;\n", cell_scan, cellv);
  }
  else if (lv->type == TY_PROC) {
    /* an int cell holding a collectable Proc still needs a scan (#4077) */
    buf_printf(b, "%s = (sp_int *)sp_gc_alloc(sizeof(sp_int), NULL, sp_cell_scan_procint); *%s = 0;\n", cellv, cellv);
  }
  else {
    buf_printf(b, "%s = (sp_int *)sp_gc_alloc(sizeof(sp_int), NULL, NULL); *%s = 0;\n", cellv, cellv);
  }
  /* The fresh cell is young and the capture struct it was just stored
     into can be old (the enclosing proc outlived a promotion), so the
     store is recorded -- after it, since the allocation above can
     collect and clear a record made before it. The `_cell_x` form is
     a frame local and needs nothing. */
  if (cellv[0] == '(') {
    emit_indent(b, indent);
    buf_puts(b, "sp_gc_wb((void *)_cap);\n");
  }
}
/* Which C expression names a scope's cell variable from here. */
static const char *cell_var_name(const char *rn, char *buf, size_t cap) {
  if (cg_is_captured(rn))
    snprintf(buf, cap, "((%s *)_cap)->c_%s", g_cg.fn.cap_struct, rn);
  else
    snprintf(buf, cap, "_cell_%s", rn);
  return buf;
}
/* A block parameter an emitter binds by writing its plain C slot `lv_<p>`
   (File.open's handle), published into a fresh cell when a proc captures
   it: every read in the body, and the proc's, goes through the cell, which
   otherwise still held nil (`File.open(f) { |io| tx { io.each_line ... } }`,
   with `tx(&block)` a real proc, read a closed stream). Inside a proc
   function where the name is a capture of the proc itself, the capture fill
   is the publish, as for the loop emitters' parameters below. */
void emit_param_cell_publish(Compiler *c, int blk, const char *pname, Buf *b, int indent) {
  Scope *psc = blk >= 0 ? comp_scope_of(c, blk) : NULL;
  LocalVar *plv = psc ? scope_local(psc, pname) : NULL;
  if (!plv || !plv->is_cell) return;
  const char *prn = rename_local(pname);
  if (cg_is_captured(prn)) return;
  char pcell_buf[SP_NAMES_BUF];
  emit_fresh_cell(c, plv, cell_var_name(prn, pcell_buf, sizeof pcell_buf), b, indent);
  emit_indent(b, indent);
  if (plv->type == TY_PROC)
    buf_printf(b, "*_cell_%s = (sp_int)(uintptr_t)lv_%s;\n", prn, prn);
  else
    buf_printf(b, "*_cell_%s = lv_%s;\n", prn, prn);
}
/* A fresh cell for a captured block parameter about to be bound again: each
   call of the receiving block keeps its own binding for readers that outlive
   the call, as emit_param_cell_publish's callers do for ordinary parameters. */
void emit_param_cell_fresh(Compiler *c, int blk, const char *pname, Buf *b, int indent) {
  Scope *psc = blk >= 0 ? comp_scope_of(c, blk) : NULL;
  LocalVar *plv = psc ? scope_local(psc, pname) : NULL;
  if (!plv || !plv->is_cell) return;
  const char *prn = rename_local(pname);
  if (cg_is_captured(prn)) return;
  char pcell_buf[SP_NAMES_BUF];
  emit_fresh_cell(c, plv, cell_var_name(prn, pcell_buf, sizeof pcell_buf), b, indent);
}
/* The local a Symbol's to_proc or `&s` binds the Symbol to where it is
   evaluated (__svs_N, __svq_N) is one per evaluation, not one per method: a
   proc made at each pass of a while kept the cell the next pass wrote, and
   every one sent the last Symbol. */
void emit_symbol_bind_cell_fresh(Compiler *c, LocalVar *lv, const char *name, Buf *b, int indent) {
  if (!lv || !lv->is_cell || !name || (strncmp(name, "__svs_", 6) != 0 && strncmp(name, "__svq_", 6) != 0)) return;
  char cellv_buf[SP_NAMES_BUF];
  emit_fresh_cell(c, lv, cell_var_name(rename_local(name), cellv_buf, sizeof cellv_buf), b, indent);
}
void emit_block_locals_reset(Compiler *c, int blk, Buf *b, int indent) {
  if (blk < 0) return;
  int nloc = 0;
  const char *const *locs = nt_scope_locals(c->nt, blk, &nloc);
  for (int li = 0; li < nloc; li++) {
    const char *tmpn = locs[li];
    /* Skip every name bound by the block's parameter list, including
       destructured, optional and rest parameters -- collected straight
       from the parameters subtree, since block_param_name only covers
       plain leading params. A block-local (`; x`) binds no parameter, and
       is reset. */
    int is_param = subtree_has_param_named(c, nt_ref(c->nt, blk, "parameters"), tmpn);

    if (is_param) {
      /* A cell_shadow param is bound by the loop emitters WRITING THE PLAIN C
         SLOT, while every read in the body already goes through the cell. The
         publish used to sit at the capture fill -- the point the lifted proc
         is built -- so every read before that read a cell still holding the
         previous iteration's value, or nil on the first pass. Two nested
         blocks and a `next` were enough to arrange it: doom's build_composite
         saw `pref` as nil on the first patch of every texture and drew
         nothing. The slot is current from the moment the loop writes it, so
         publish here, at the top of the body, which is where the LocalVar
         doc has always said the copy belongs. */
      Scope *psc = comp_scope_of(c, blk);
      LocalVar *plv = psc ? scope_local(psc, tmpn) : NULL;
      if (plv && plv->is_cell && plv->cell_shadow) {
        const char *prn = rename_local(tmpn);
        /* Inlined inside a real proc function the cell is reachable only
           through the capture struct, and the slot is not this frame's at
           all -- there the capture fill is still the only publish. */
        if (!(cg_is_captured(prn))) {
          /* A fresh cell first, as a captured block-local gets below: the
             parameter is bound anew by every iteration too, and one shared
             cell had every proc a `&blk` callee stored answer the last
             value the parameter took (#4462). */
          char pcell_buf[SP_NAMES_BUF];
          emit_fresh_cell(c, plv, cell_var_name(prn, pcell_buf, sizeof pcell_buf), b, indent);
          emit_indent(b, indent);
          if (plv->type == TY_PROC)
            buf_printf(b, "*_cell_%s = (sp_int)(uintptr_t)lv_%s;\n", prn, prn);
          else
            buf_printf(b, "*_cell_%s = lv_%s;\n", prn, prn);
        }
      }
    }
    else {
      Scope *sc = comp_scope_of(c, blk);
      LocalVar *lv = sc ? scope_local(sc, tmpn) : NULL;
      /* A captured (cell-backed) block-local gets a FRESH cell each
         invocation: the capture struct copies the current cell pointer at
         proc creation, so per-iteration closures each keep their own
         binding -- one shared cell made every closure observe the final
         iteration's value (#3230). The prologue's SP_GC_ROOT registered
         the cell VARIABLE's address, so the reassignment stays rooted;
         earlier cells stay live through their captures' scans. */
      if (lv && lv->is_cell) {
        const char *rn2 = rename_local(tmpn);
        /* The cell VARIABLE is declared in the frame that owns the scope. A
           block body is not always emitted into that frame: when an
           enclosing block became a real proc function, this one is inlined
           INSIDE it, and there the cell is reachable only through the
           capture struct -- `_cell_terms` named nothing the function
           declared and the C build stopped (#4127). Refreshing the capture
           slot is also the right per-iteration semantics: a proc created in
           this iteration copies the slot at creation, so it keeps this
           iteration's binding. */
        char cellv_buf[SP_NAMES_BUF];
        const char *cellv = cell_var_name(rn2, cellv_buf, sizeof cellv_buf);
        emit_fresh_cell(c, lv, cellv, b, indent);
      }
      else if (lv && lv->type != TY_UNKNOWN && !lv->is_cell) {
        emit_indent(b, indent);
        /* A value-type object is stored inline (sp_X, not sp_X*), so its
           empty/nil reset is a zeroed struct -- default_value_from_compiler(c, )'s blanket
           "NULL" would assign a pointer to a struct lvalue (#3267). */
        if (ty_is_object(lv->type) && c->classes[ty_object_class(lv->type)].is_value_type) {
          buf_printf(b, "lv_%s = (sp_%s){0};\n", rename_local(tmpn),
                     c->classes[ty_object_class(lv->type)].c_name);
        }
        else {
          /* a block-local starts every iteration nil: an oint slot's nil,
             a plain scalar's zero */
          const char *nv = slot_is_oint(lv) ? oint_nil(lv->type) : nil_value(lv->type);
          if (!nv) nv = lv->type == TY_RANGE ? "(sp_Range){0}" : default_value_from_compiler(c, lv->type);
          buf_printf(b, "lv_%s = %s;\n", rename_local(tmpn), nv);
        }
      }
    }
  }
}
/* A listing of a ranked class's ivars (IVAR_ORD_RANKS) walks those assigned in
   the order they were first: `case <index>:` per ivar between these, the
   index its place among the object's fields (ivar_listing_order_new's), with
   _ixk the position in the walk (0 for the first). obj is the object. */
void emit_ivar_order_open(Compiler *c, int cid, const char *obj, Buf *b) {
  ClassInfo *ci = &c->classes[cid];
  /* (a class no object of which can exist has no such functions: its listing walks nothing) */
  if (!ivar_order_fns_emitted(c, cid)) {
    buf_printf(b, "{ int _ixv[1] = { 0 }; int _ixn = 0; (void)(%s); "
                  "for (int _ixk = 0; _ixk < _ixn; _ixk++) switch (_ixv[_ixk]) { ", obj);
    return;
  }
  buf_printf(b, "{ int _ixv[%d]; int _ixn = sp_%s_ivar_order(%s, _ixv); "
                "for (int _ixk = 0; _ixk < _ixn; _ixk++) switch (_ixv[_ixk]) { ",
             ci->nivars > 0 ? ci->nivars : 1, ci->c_name, obj);
}
/* A ranked class's order and renumbering functions are emitted only where an
   object of it may exist: of its own (class_has_ctor), or of a descendant,
   which the methods it inherits read through the class's own type. */
int ivar_order_fns_emitted(Compiler *c, int cid) {
  const ClassInfo *ci = &c->classes[cid];
  return ivar_order(c, cid) == IVAR_ORD_RANKS && (class_has_ctor(ci) || ci->inst_below);
}
void emit_ivar_order_close(Buf *b) {
  buf_puts(b, "} }");
}
/* The order the listings of class cid walk its object's ivars in, ord[0..*n)
   with *n its instance fields (a class-level ivar is the class object's):
   the proven order (IVAR_ORD_PROVEN), else the layout's, which a ranked
   family (IVAR_ORD_RANKS) sorts at run time by its ranks. */
int *ivar_listing_order_new(Compiler *c, int cid, int *n) {
  ClassInfo *ci = &c->classes[cid];
  size_t sz = sizeof(int) * (size_t)(ci->nivars > 0 ? ci->nivars : 1);
  int *copy = sp_xmalloc(sz);
  if (ivar_order(c, cid) == IVAR_ORD_PROVEN) {
    if (c->pres.ord[cid]) memcpy(copy, c->pres.ord[cid], sz);
    else ivar_order_proven(c, cid, copy);   /* (an answer given in flight is not kept) */
  }
  else
    for (int j = 0, k = 0; j < ci->nivars; j++)
      if (comp_ivar_on(ci, j, IVS_INST)) copy[k++] = j;
  *n = comp_inst_ivar_count(ci);
  return copy;
}
/* The C test that ivar `ivn` (of class `cid`, read as `expr`) is set, for
   an ivar of kind 1 or 3; NULL when it is always reported as set. */
/* A boxed (poly) instance field whose writes may store nil (ivar_set_kind
   2): set or unset cannot be read off the value, so the constructor seeds
   it with a nil carrying SP_IVAR_UNSET_MARK in its cls_id. */
int poly_ivar_unset_marked(Compiler *c, int cid, int iv) {
  if (cid < 0 || cid >= c->nclasses || !comp_ivar_on(&c->classes[cid], iv, IVS_INST)) return 0;
  ClassInfo *ci = &c->classes[cid];
  if (ci->ivar_types[iv] != TY_POLY || (ci->is_struct && iv < ci->nmembers)) return 0;
  return ivar_set_kind(c, cid, ci->ivars[iv]) == 2;
}
const char *ivar_set_test(Compiler *c, int cid, const char *ivn, const char *expr, char *buf, size_t cap) {
  int kind = ivar_set_kind(c, cid, ivn);
  if (kind == 3) {
    size_t n = strlen(expr) - strlen(iv_c(ivn + 1)) - 3;
    snprintf(buf, cap, "(%.*s_sp_set_%s)", (int)n, expr, iv_c(ivn + 1));
    return buf;
  }
  if (kind != 1 && kind != 2) return NULL;
  /* a boxed slot a nil can be written into: the object starts it with
     the unset mark (a nil whose cls_id says never written), which any
     write replaces (poly_ivar_unset_marked) */
  HolderRef h;
  int iv = holder_ivar_slot(c, cid, ivn, IVS_INST | IVS_CLASS, &h) ? h.idx : -1;
  if (kind == 2 && poly_ivar_unset_marked(c, cid, iv)) {
    snprintf(buf, cap, "((%s).cls_id != 0x%x)", expr, SP_IVAR_UNSET_MARK);
    return buf;
  }
  if (kind != 1) return NULL;
  TyKind t = c->classes[cid].ivar_types[iv];
  if (oint_kind(t)) {
    /* set when its nil bit is clear; a field with no bit is always set */
    if (!ivar_has_nilbit(c, cid, iv)) return NULL;
    size_t n = strlen(expr) - strlen(iv_c(ivn + 1)) - 3;
    char obj[256]; snprintf(obj, sizeof obj, "%.*s", (int)n, expr);
    char bt[320]; ivar_nilbit_test(c, cid, iv, obj, bt, sizeof bt);
    snprintf(buf, cap, "(!%s)", bt);
  }
  else if (t == TY_POLY) snprintf(buf, cap, "((%s).tag != SP_TAG_NIL)", expr);
  else snprintf(buf, cap, "(%s != NULL)", expr);
  return buf;
}
/* The generated renumbering a ranked class's mark calls on rollover: an
   exception's cls_id is the runtime's class table index, so its own entry
   finds the class as a boxed dispatch does. */
const char *ivar_renumber_fn(Compiler *c, int cid) {
  return class_is_exc_subclass(c, cid) ? "sp_ivar_renumber_exc" : "sp_ivar_renumber";
}
/* The C statement that marks ivar `ivn` (of class `cid`, whose object reads
   as `obj` through `acc`) assigned, for the end of a store into an ivar of
   kind 3; NULL for any other. */
const char *ivar_set_mark(Compiler *c, int cid, const char *ivn, const char *obj, const char *acc,
                          char *buf, size_t cap) {
  if (ivar_set_kind(c, cid, ivn) != 3) return NULL;
  /* The ranked form names the object four times, and a boxed receiver's
     is a cast spelling the class: a long class name outgrew the caller's
     buffer, and the cut text went into the C (#8406). A mark that does not
     fit is made on the heap, whole. */
  const char *iv = iv_c(ivn + 1);
  int rk = ivar_order(c, cid) == IVAR_ORD_RANKS;
  const char *renum = ivar_renumber_fn(c, cid);
  int need = rk ? snprintf(NULL, 0, "sp_ivar_rank(&%s%s_sp_set_%s, &%s%s_sp_ord, %s, %s%scls_id, %s);",
                           obj, acc, iv, obj, acc, renum, obj, acc, obj)
                : snprintf(NULL, 0, "%s%s_sp_set_%s = TRUE;", obj, acc, iv);
  if (need < 0) return NULL;
  if ((size_t)need >= cap) {
    cap = (size_t)need + 1;
    buf = sp_xmalloc(cap);
  }
  if (rk)
    snprintf(buf, cap, "sp_ivar_rank(&%s%s_sp_set_%s, &%s%s_sp_ord, %s, %s%scls_id, %s);",
             obj, acc, iv, obj, acc, renum, obj, acc, obj);
  else snprintf(buf, cap, "%s%s_sp_set_%s = TRUE;", obj, acc, iv);
  return buf;
}
/* Does the program ask `defined?(@x)` of ivar `nm` ("@x") anywhere, or
   `instance_variable_defined?(:@x)`? Only such a name's class-level slots
   (civ_<C>_<x>) carry a civ_<C>_<x>__set flag: a class-level slot starts
   nil and can be stored nil, so set or not is not in its value. The names
   are gathered once per node table. */
int civ_defined_probed(Compiler *c, const char *nm) {
  static const NodeTable *seen_nt;
  static int seen_count = -1;
  static char **names;
  static int nnames;
  static int any_dynamic;
  const NodeTable *nt = c->nt;
  if (!nm) return 0;
  if (seen_nt != nt || seen_count != nt->count) {
    for (int i = 0; i < nnames; i++) free(names[i]);
    free(names);
    names = NULL; nnames = 0; any_dynamic = 0;
    int cap = 0;
    for (int d = 0; d < nt->count; d++) {
      NodeKind dk = nt_kind(nt, d);
      const char *vn = NULL;
      if (dk == NK_DefinedNode) {
        int v = nt_ref(nt, d, "value");
        vn = v >= 0 && nt_kind(nt, v) == NK_InstanceVariableReadNode ? nt_str(nt, v, "name") : NULL;
      }
      else if (dk == NK_CallNode && nt_str(nt, d, "name") && sp_streq(nt_str(nt, d, "name"), "instance_variable_defined?")) {
        int ac; const int *av = nt_call_args(nt, d, &ac);
        NodeKind ak = av && ac == 1 ? nt_kind(nt, av[0]) : NK_NONE;
        vn = ak == NK_SymbolNode ? nt_str(nt, av[0], "value") : ak == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
        if (!vn) any_dynamic = 1;
      }
      else if (nt_is_super_kind(dk)) {
        Scope *sc = comp_scope_of(c, d);
        if (sc && sc->is_cmethod && sc->class_id >= 0 && sc->name) {
          const Scope *st = comp_super_site(c, sc);
          const char *un = comp_super_name(c, cplan_super_start(c, st), st);
          if (un && sp_streq(un, "instance_variable_defined?")) any_dynamic = 1;
        }
      }
      if (!vn) continue;
      int dup = 0;
      for (int i = 0; i < nnames && !dup; i++) dup = sp_streq(names[i], vn);
      if (dup) continue;
      SP_VEC_ENSURE(names, cap, nnames + 1, 8);
      names[nnames++] = sp_xstrdup(vn);
    }
    seen_nt = nt; seen_count = nt->count;
  }
  if (any_dynamic) return 1;
  for (int i = 0; i < nnames; i++) if (sp_streq(names[i], nm)) return 1;
  return 0;
}
/* Does class `cid`'s class-level slot for `nm` carry the assigned flag? */
int civ_slot_flagged(Compiler *c, int cid, const char *nm) {
  return civ_defined_probed(c, nm) || (cid >= 0 && cid == c->toplevel_class && main_ivars_ordered(c));
}
/* The C statement that marks class `cid`'s class-level ivar `nm` assigned
   (`civ_C_x__set = 1;`), for after a store into its civ_ slot; NULL when
   nothing asks (civ_defined_probed). */
const char *civ_set_mark(Compiler *c, int cid, const char *nm, char *buf, size_t cap) {
  if (cid < 0 || cid >= c->nclasses || !nm || nm[0] != '@' || nm[1] == '@') return NULL;
  if (!holder_ivar_slot(c, cid, nm, IVS_CLASS, NULL) || !civ_slot_flagged(c, cid, nm)) return NULL;
  /* a long class name outgrows the caller's buffer: as ivar_set_mark, a
     mark that does not fit is made on the heap, whole */
  const char *cn = comp_class_sym(&c->classes[cid]), *iv = iv_c(nm + 1);
  int ord = cid == c->toplevel_class && main_ivars_ordered(c);
  int need = ord ? snprintf(NULL, 0, "civ_%s_%s__set = civ_%s_%s__set ? civ_%s_%s__set : ++sp_main_ivars_n;", cn, iv, cn, iv, cn, iv)
                 : snprintf(NULL, 0, "civ_%s_%s__set = 1;", cn, iv);
  if (need < 0) return NULL;
  if ((size_t)need >= cap) {
    cap = (size_t)need + 1;
    buf = sp_xmalloc(cap);
  }
  if (ord) snprintf(buf, cap, "civ_%s_%s__set = civ_%s_%s__set ? civ_%s_%s__set : ++sp_main_ivars_n;", cn, iv, cn, iv, cn, iv);
  else snprintf(buf, cap, "civ_%s_%s__set = 1;", cn, iv);
  return buf;
}
/* The declaration of class `cid`'s civ_ slot for `nm` (C type `ctype`, or
   kind t's when NULL, starting as `init`), and beside it that flag, when
   the program asks defined? of the name */
/* See codegen_internal.h. */
int civ_slot_per_builtin(Compiler *c, int cid) {
  return cid >= 0 && (cid == comp_core_class(c, CORE_CLASS_REOPEN) || cid == module_reopen_class(c));
}
/* What the per-builtin slots' declarations read (emit_civ_slot_decl), ahead
   of the first: how many slots, the slot of a class value (its id's below
   zero; sp_class_civ_slot for one the value names), and the class a slot's
   name reads through outside a method that has its own. */
void emit_civ_slot_prelude(Buf *b) {
  buf_printf(b, "#define SP_CIV_NB %d\n#define SP_CIV_NSLOT (SP_CIV_NB + SP_CIV_NAMED_SLOTS)\n"
                "#define SP_CIV_SLOT(k) (!(k).name && (k).cls_id < 0 && (k).cls_id > -SP_CIV_NB ? -(k).cls_id : sp_class_civ_slot((k), SP_CIV_NB))\n"
                "static const sp_Class _sp_cls = {0, NULL};\n", 1 - builtin_class_id_lowest());
}
void emit_civ_slot_decl(Compiler *c, int cid, const char *nm, const char *ctype, TyKind t,
                        const char *init, Buf *b) {
  /* a method of a `class Class` or `class Module` reopening runs on every
     builtin class and module, each with class-level ivars of its own: a
     slot per builtin, which the name reads through the class the method
     runs on (its `_sp_cls`; outside such a method, the reopening's own) */
  if (civ_slot_per_builtin(c, cid)) {
    const char *cn = c->classes[cid].name, *iv = iv_c(nm + 1);
    /* (a class is a module: where Module's reopening holds the name too,
       in the same form, the two are one variable of the class) */
    int mm = holder_shared_module_ivar(c, cid, nm);
    if (mm >= 0) buf_printf(b, "#define civ_%s_%s__tab civ_%s_%s__tab\n", cn, iv, comp_class_sym(&c->classes[mm]), iv);
    else {
      buf_puts(b, "static ");
      if (ctype) buf_puts(b, ctype); else emit_storage_ctype(c, t, b);
      buf_printf(b, " civ_%s_%s__tab[SP_CIV_NSLOT] = { [0 ... SP_CIV_NSLOT - 1] = %s };\n", cn, iv, init);
    }
    buf_printf(b, "#define civ_%s_%s (civ_%s_%s__tab[SP_CIV_SLOT(_sp_cls)])\n", cn, iv, cn, iv);
    if (civ_defined_probed(c, nm)) {
      if (mm >= 0) buf_printf(b, "#define civ_%s_%s__set__tab civ_%s_%s__set__tab\n", cn, iv, comp_class_sym(&c->classes[mm]), iv);
      else buf_printf(b, "static int civ_%s_%s__set__tab[SP_CIV_NSLOT];\n", cn, iv);
      buf_printf(b, "#define civ_%s_%s__set (civ_%s_%s__set__tab[SP_CIV_SLOT(_sp_cls)])\n", cn, iv, cn, iv);
    }
    return;
  }
  buf_puts(b, "static ");
  if (ctype) buf_puts(b, ctype); else emit_storage_ctype(c, t, b);
  buf_printf(b, " civ_%s_%s = %s;\n", comp_class_sym(&c->classes[cid]), iv_c(nm + 1), init);
  if (civ_slot_flagged(c, cid, nm))
    buf_printf(b, "static int civ_%s_%s__set = 0;\n", comp_class_sym(&c->classes[cid]), iv_c(nm + 1));
}
/* The statement that marks ivar write node `w`'s slot assigned after its
   store (holder_ivar_side): an object's field's flag (ivar_set_mark), or a
   class-level ivar's civ_ slot's set flag (civ_set_mark). */
const char *ivar_write_mark(Compiler *c, int w, char *buf, size_t cap) {
  const char *nm = nt_str(c->nt, w, "name");
  int cid, side = nm ? holder_ivar_side(c, w, &cid) : 0;
  if (side == IVS_CLASS) return civ_set_mark(c, cid, nm, buf, cap);
  if (side != IVS_INST || !g_cg.self.self) return NULL;
  return ivar_set_mark(c, cid, nm, g_cg.self.self, g_cg.self.self_deref, buf, cap);
}
/* The parent map for asking about node, or NULL when node is out of range. */
const int *codegen_node_parents(Compiler *c, int node) {
  return node >= 0 && node < c->nt->count ? comp_parent_map(c) : NULL;
}
/* Emit-side lvalue for a shared-mutable string receiver: lv_<x> for a
   strbuf local, <self>-><iv_x> (or civ_Toplevel_x) for a strbuf ivar.
   Returns 1 and fills `out`, or 0 when the receiver is neither (#3227). */
/* An empty `[]` / `{}` assigned into a typed slot has to be built at the SLOT's
   representation, not at the literal's own default: the literal carries no
   element or key type, so emit_expr answers an IntArray / StrPolyHash and the
   store lands on a slot of a different C type (#4054). */
int emit_empty_container_at_slot(Compiler *c, int v, TyKind slot, Buf *b) {
  const NodeTable *nt = c->nt;
  if (v < 0) return 0;
  NodeKind vk = nt_kind(nt, v);
  if (vk == NK_NONE) return 0;
  int n = 0;
  if (vk == NK_ArrayNode) {
    nt_arr(nt, v, "elements", &n);
    if (n != 0) return 0;
    if (slot == TY_POLY_ARRAY) { buf_puts(b, "sp_PolyArray_new()"); return 1; }
    if (array_kind(slot)) { buf_printf(b, "sp_%sArray_new()", array_kind(slot)); return 1; }
    return 0;
  }
  if (nt_is_hash_kind(vk)) {
    nt_arr(nt, v, "elements", &n);
    if (n != 0) return 0;
    const char *hcn = ty_is_hash(slot) ? ty_hash_cname(slot) : NULL;
    if (!hcn) return 0;
    buf_printf(b, "sp_%sHash_new()", hcn);
    return 1;
  }
  /* `Hash.new` (bare, with a default or a capacity) and a bare `Array.new` are the same
     empty producers, and the typed slot needs the same fresh container rather
     than the boxed value the untyped call would emit (the global write says
     this too). */
  if (vk == NK_CallNode && nt_ref(nt, v, "block") < 0) {
    if (!nt_name_is(nt, v, SYM_NEW)) return 0;
    int r = nt_ref(nt, v, "receiver");
    if (r < 0 || !nt_kind_is_constant(nt_kind(nt, r))) return 0;
    int an;
    const int *av = nt_call_args(nt, v, &an);
    if (!an && const_recv_core_class(c, r) == CORE_ARRAY &&
        !cplan_builtin_new_closed(c, v, r) && cplan_const_user(c, v, r, 0).mi < 0) {
      if (slot == TY_POLY_ARRAY) { buf_puts(b, "sp_PolyArray_new()"); return 1; }
      if (ty_is_ptr_array(slot)) { buf_puts(b, ptr_array_new_c(slot)); return 1; }
      if (array_kind(slot)) { buf_printf(b, "sp_%sArray_new()", array_kind(slot)); return 1; }
      return 0;
    }
    const char *hcn = ty_is_hash(slot) ? ty_hash_cname(slot) : NULL;
    if (!hcn) return 0;
    if (!cplan_hash_new(c, v, 0))
      return const_recv_core_class(c, r) == CORE_HASH && emit_constructor_refusal(c, v, slot, b);
    if (an > 1) return 0;
    if (nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_FORWARDING)) return 0;
    /* a `capacity:` value with something to run runs after the Hash is
       built (emit_hash_new_capacity_wrap) */
    int cap = nt_ref(nt, v, "hash_capacity");
    if (cap >= 0 && g_cg.fn.hash_cap_inner != v) {
      int save = g_cg.fn.hash_cap_inner;
      g_cg.fn.hash_cap_inner = v;
      Buf in; memset(&in, 0, sizeof in);
      int ok = emit_empty_container_at_slot(c, v, slot, &in);
      g_cg.fn.hash_cap_inner = save;
      if (!ok) { free(in.p); return 0; }
      int t = ++g_tmp;
      buf_puts(b, "({ "); emit_root_ptr_kind(b, hcn, "Hash", t, in.p, " ");
      free(in.p);
      emit_hash_new_capacity_check(c, cap, b);
      buf_printf(b, "_t%d; })", t);
      return 1;
    }
    if (an == 1 && nt_kind(nt, av[0]) == NK_KeywordHashNode) {
      /* `capacity:` sizes nothing here, but its value is still evaluated;
         any other keyword or `**` falls through to emit_hash_new_arg_guard. */
      int en = 0; const int *el = nt_arr(nt, av[0], "elements", &en);
      for (int i = 0; i < en; i++) {
        int ek = nt_kind(nt, el[i]) == NK_AssocNode ? nt_ref(nt, el[i], "key") : -1;
        const char *kn = ek >= 0 && nt_kind(nt, ek) == NK_SymbolNode ? nt_str(nt, ek, "value") : NULL;
        if (!kn || !sp_streq(kn, "capacity")) return 0;
      }
      buf_puts(b, "(");
      for (int i = 0; i < en; i++) {
        int ev = nt_ref(nt, el[i], "value");
        buf_puts(b, "(void)("); emit_expr_for_effect(c, ev, b); buf_puts(b, "), ");
      }
      buf_printf(b, "sp_%sHash_new())", hcn);
      return 1;
    }
    if (an == 1 && nt_kind(nt, av[0]) == NK_NilNode) an = 0;
    if (an == 0) { buf_printf(b, "sp_%sHash_new()", hcn); return 1; }
    TyKind hv = ty_hash_val(slot), dt = repr_of(c, av[0]).as_ty;
    if (hv != TY_POLY && dt != TY_UNKNOWN && dt != hv && !(hv == TY_FLOAT && dt == TY_INT))
      unsupported(c, v, "a Hash.new default of another type than the typed hash slot's values");
    emit_hash_new_with_default(c, slot, av[0], b);
    return 1;
  }
  return 0;
}

static int emit_empty_container_value(Compiler *c, int v, TyKind slot, Buf *b) {
  if (slot != TY_UNKNOWN && emit_guarded_builtin_new(c, v, slot, b)) return 1;
  return emit_empty_container_at_slot(c, v, slot, b);
}

/* A typed store folds away the constructor's receiver. Keep a fallible
   alias lookup ahead of the default or capacity, including their setup. */
int emit_empty_container_for_slot(Compiler *c, int v, TyKind slot, Buf *b) {
  int r = v >= 0 && nt_kind(c->nt, v) == NK_CallNode ? nt_ref(c->nt, v, "receiver") : -1;
  if (r < 0 || !nt_kind_is_constant(nt_kind(c->nt, r)) || view_const_read_done(c, r) ||
      !an_const_read_may_raise(c, r))
    return emit_empty_container_value(c, v, slot, b);
  Buf pre = {0}, val = {0};
  CgPre saved = cg_pre_enter(&pre, 0);
  int ok = emit_empty_container_value(c, v, slot, &val);
  cg_pre_leave(saved);
  if (ok) {
    buf_puts(b, "({ ");
    /* A private path needs the ordinary read's NameError as well
       as any presence check on its parent. */
    if (const_path_is_private(c, r)) {
      buf_puts(b, "(void)(");
      emit_expr_for_effect(c, r, b);
      buf_puts(b, "); ");
    } else emit_const_read_stmt(c, r, b, 0);
    buf_drain_to(&pre, b);
    buf_puts(b, val.p);
    buf_puts(b, "; })");
  }
  free(pre.p);
  free(val.p);
  return ok;
}
/* `Hash.new(d)` built as typed Hash kind ht, by the kind's own
   new_with_default entry: the default d held as the Hash holds a value --
   boxed for a Hash of boxed values, the handle for a Hash of String values
   (elem_held, through the _e entry), else as it is */
void emit_hash_new_with_default(Compiler *c, TyKind ht, int d, Buf *b) {
  buf_printf(b, "sp_%sHash_new_with_default%s(", ty_hash_cname(ht), typed_elem_store_sfx(ht));
  if (ty_hash_val(ht) == TY_POLY) emit_boxed(c, d, b);
  else if (typed_elem_is_handle(ht)) emit_typed_elem_value(c, d, ht, b);
  else emit_expr(c, d, b);
  buf_puts(b, ")");
}

/* emit_poly_rhs_coerced's conversion of a boxed value into a scalar or a
   String slot (a String slot takes sp_poly_arg_str instead where the
   program defines a #to_str); NULL for any other slot */
const char *poly_rhs_unbox_fn(TyKind slot) {
  const TyTraits *tr = ty_traits_of(slot);   /* the unbox_rhs column (types.c) */
  return tr ? tr->unbox_rhs : NULL;
}
/* emit_typed_sink_text's conversion of a boxed value into a typed element */
const char *poly_sink_unbox_fn(TyKind slot) {
  const TyTraits *tr = ty_traits_of(slot);   /* the unbox_sink column (types.c) */
  return tr ? tr->unbox_sink : NULL;
}

int emit_poly_rhs_coerced(Compiler *c, TyKind slot, int v, Buf *b) {
  /* yield_site_type, not comp_ntype: a `yield` carries the union over every
     call site, and the block spliced HERE may already hand back the scalar
     this slot wants. Coercing that would unbox a value that is not boxed. */
  if (v < 0 || yield_site_type(c, v) != TY_POLY) return 0;
  /* int and string carry the implicit conversion protocol: this narrowing is
     the moment a boxed user object enters a typed slot, and reading it as 0 or
     as its #to_s rendering is the silent wrong answer. bool keeps the plain
     form -- an object in a bool slot is truthy, not a number. */
  /* The int slot needs nothing here: sp_poly_to_i carries the conversion
     protocol in its cold half, so a narrowing is correct for free. The string
     slot cannot -- sp_poly_to_s renders an object through #to_s, which is
     right for interpolation -- so it takes the protocol form, and only where
     the program defines a #to_str to reach: a narrowing lands wherever the
     analysis put it, including a hot loop, and the test is not free there.
     bool keeps the plain form: an object in a bool slot is truthy. */
  /* A nil narrowed into an Integer or Float slot is the slot's own nil (a
     slot that can hold one is an oint), never the 0 under the tag (#4288).
     TY_BOOL keeps the plain form: nil in a bool slot is false. */
  /* A class-typed slot (a parameter an RBS declaration pinned to its class)
     reassigned from a boxed value (`comment = subtree.shift` over a poly
     array) took the raw sp_RbVal and the C did not compile (#4640). The
     checked unbox: the tag and class are verified, nil stays NULL. */
  if (ty_is_object(slot)) {
    Buf e; memset(&e, 0, sizeof e);
    emit_expr(c, v, &e);
    emit_unbox_text(c, slot, e.p ? e.p : "sp_box_nil()", b);
    free(e.p);
    return 1;
  }
  const char *fn = slot == TY_STRING
                   ? (prog_has_conv_method(c, v, "to_str", TY_STRING) ? "sp_poly_arg_str" : "sp_poly_to_s")
                   : poly_rhs_unbox_fn(slot);
  if (!fn) return 0;
  buf_printf(b, "%s(", fn); emit_expr(c, v, b); buf_puts(b, ")");
  return 1;
}

/* Emit a shared-mutable string receiver for an operation that only READS its
   bytes: the live buffer, as an ordinary value read gives. Answers 0 when
   the receiver is not such a slot, so the caller falls back to emit_expr. A narrowed box is not a handle slot: its ordinary
   expression reads the bytes without allocating a handle first. A slot that
   can be nil (an ivar no write has set yet, which ivar_nil_recv_guard leaves
   untested) reads as NULL for it, as the copying read does, and the call
   answers as for a nil String receiver. */
int emit_strbuf_read_ref(Compiler *c, int recv, Buf *b) {
  Buf sref; memset(&sref, 0, sizeof sref);
  int is_sb = strbuf_slot_text(c, recv, &sref);
  if (!is_sb) return 0;
  buf_printf(b, "sp_strbuf_read(%s)", sref.p);
  free(sref.p);
  return 1;
}
/* A non-handle String receiver (e.g. a poly-face shadow copy) for a String
   mutator (bang methods, replace/insert/...) needs an lvalue holding the
   string: a local or ivar, and equally a global, a class
   variable or a constant (gv_X, cvar_C_X, cst_X). A constant qualifies when
   its read is the plain slot -- the Class.new-guarded read is a conditional
   expression, not an lvalue, and a `klass::NAME` path whose owner is a run-time
   value reads through a switch. Any other receiver has nowhere to put the new
   string. */
int str_mut_var_recv(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  switch (nt_kind(nt, recv)) {
  case NK_LocalVariableReadNode: case NK_InstanceVariableReadNode:
  case NK_GlobalVariableReadNode: case NK_ClassVariableReadNode:
    return 1;
  case NK_ConstantReadNode: {
    HolderRef ch;
    return holder_const(c, -1, nt_str(nt, recv, "name"), &ch) &&
           ch.r.as_ty != TY_UNKNOWN && !ch.lv->init_guarded;
  }
  case NK_ConstantPathNode: {
    /* a call on the slot of a constant read through a receiver that runs: the
       slot's pointer is held (emit_const_recv_wrap), and the node reads it */
    if (view_const_slot(c, recv)) return 1;
    /* the path's read resolves through several tables; ask it for its text */
    if (repr_as_ty(c, recv) != TY_STRING) return 0;
    int save = g_tmp;
    Buf rb = expr_buf(c, recv);
    g_tmp = save;
    const char *t = rb.p ? rb.p : "";
    int ok = strncmp(t, "cst_", 4) == 0 && t[4];
    for (const char *q = t + 4; ok && *q; q++)
      if (!(isalnum((unsigned char)*q) || *q == '_')) ok = 0;
    /* a constant with a presence flag reads as `*(test, &cst_NAME)`: still the slot */
    if (!ok && strncmp(t, "(*((cst_", 8) == 0) ok = 1;
    free(rb.p);
    return ok;
  }
  default:
    return 0;
  }
}
/* A String receiver read as a copy of a handle's bytes that its mutator
   writes back to (view_str_shadow, a view around the call): the value arms
   may rebind it as they would a local. */
int sb_shadowed_reader(const Compiler *c, int node) {
  return view_str_shadow(c, node) != 0;
}
/* The arguments of the String mutator `id` that a shim re-runs on its
   shadow copy, run ahead of the copy into rooted temps the arm reads
   (emit_args_run): CRuby evaluates them before the method reads the String,
   and one that changes the String through another name (an alias, a
   captured cell, a method) changed the handle after the shim had copied it,
   so the shadow's write-back undid the change. The temps go to `pre`, for
   the caller to emit between its read of the handle and the copy; answers
   the override mark to unbind at once the arm is emitted. */
int sb_shim_args_first(Compiler *c, int id, Buf *pre, int indent) {
  int mark = g_argov.n;
  int argc; const int *argv = nt_call_args(c->nt, id, &argc);
  if (argc == 0) return mark;
  CgPre sv_pre = cg_pre_enter(pre, indent);
  emit_args_run(c, argv, argc);
  cg_pre_leave(sv_pre);
  return mark;
}
/* The handle call v (an element read or a
   pop or shift of a String Array of handles, strh_call_op) answers, as the
   C expression of the sp_String * */
void strh_elem_handle_text(Compiler *c, int v, Buf *b) {
  /* (one representation: the typed container's own read answers the handle;
     emit_expr reads it as bytes unless the node is named here) */
  int save = g_cg.arm.one_elem_raw;
  int call = nt_paren_single(c->nt, v);
  int recv = call >= 0 && nt_kind(c->nt, call) == NK_CallNode ? nt_ref(c->nt, call, "receiver") : -1;
  /* (a read an emitter has bound to a temp of its own is that temp, in the
     face its binder chose; the binder names the node it was handed, the
     read or the parentheses around it) */
  int bound = -1;
  for (int i = g_argov.n - 1; i >= 0 && bound < 0; i--)
    if (g_argov.node[i] == call || g_argov.node[i] == v) bound = i;
  if (bound >= 0) {
    emit_argov_handle(bound, b);
  }
  else if (recv >= 0 && typed_elem_is_handle(repr_as_ty(c, recv)) &&
      one_str_elem_call(c, call, TY_UNKNOWN)) {
    /* a read of an Array, or of a Hash's value, that holds the handle is the
       element as the container holds it: the read's own text (typed_elem_read_raw) */
    g_cg.arm.one_elem_raw = call;
    emit_expr(c, call, b);
  }
  else {
    g_cg.arm.one_elem_raw = v;
    buf_puts(b, "sp_strface_h_bytes(");
    emit_expr(c, v, b);
    buf_puts(b, ")");
  }
  g_cg.arm.one_elem_raw = save;
}
/* Is node id's read of an element of typed container kind rt (an Array's
   element, a Hash's value) written as the handle the container holds
   (elem_held), sp_String *: the raw read
   g_one_elem_raw names, whose consumer (emit_expr, strh_elem_handle_text)
   takes the face it wants of it? Any other read of such an Array is the
   element's bytes. The one place an emitter asks which of the two C types
   its read has. */
int typed_elem_read_raw(TyKind rt, int id) {
  return typed_elem_is_handle(rt) && id == g_cg.arm.one_elem_raw;
}
/* An element read of typed Array kind rt, written by the emitters of node
   id as the entry `sp_<k>Array_<fn><typed_elem_store_sfx>(..)`: for an
   Array that holds the handle, the bytes of the handle that entry answers
   (sp_strbuf_read) unless the node is the raw read (typed_elem_read_raw). Opens
   the wrapper and answers whether it did; the caller closes it with ")". */
int typed_elem_read_open(TyKind rt, int id, Buf *b) {
  if (!typed_elem_is_handle(rt) || typed_elem_read_raw(rt, id)) return 0;
  buf_puts(b, "sp_strbuf_read(");
  return 1;
}
/* The read of an element of typed Array kind rt, whose runtime entries are
   sp_<k>Array_*, as the value a reader of its element takes: the entry
   `sp_<k>Array_get<typed_elem_store_sfx>(<args>)`, args the Array and the
   index as C text (printf-formatted), and for an Array that holds the
   handle the String's bytes, sp_strbuf_read of the handle that entry answers.
   Written to out. */
void typed_elem_getf(char *out, size_t n, TyKind rt, const char *k, const char *argfmt, ...) {
  int h = typed_elem_is_handle(rt);
  int len = snprintf(out, n, "%ssp_%sArray_get%s(", h ? "sp_strbuf_read(" : "", k, typed_elem_store_sfx(rt));
  va_list ap; va_start(ap, argfmt);
  if (len >= 0 && (size_t)len < n) len += vsnprintf(out + len, n - (size_t)len, argfmt, ap);
  va_end(ap);
  if (len >= 0 && (size_t)len < n) snprintf(out + len, n - (size_t)len, h ? "))" : ")");
}
/* g_one_elem_raw lives in g_cg.arm (codegen_internal.h) */
/* One representation: the temps held by face (__auto_type, a handle or
   bytes), which view_bind reads through sp_strbuf_read wherever the node held is
   bound to one: the binder writes `_t<n>` and the consumer takes bytes.
   Keyed on the temp and the node: a temp's number is reused (a declined
   rendering resets g_tmp, each function counts from its own start), and
   another node bound to the reused number holds what its own binder made
   (a box, a handle). */
static int *g_one_face_node;
static int g_one_face_cap;
void one_face_mark(int t, int node) {
  if (t < 0) return;
  if (t >= g_one_face_cap) {
    int nc = g_one_face_cap ? g_one_face_cap : 1024;
    while (nc <= t) nc *= 2;
    int *nb = sp_xrealloc(g_one_face_node, (size_t)nc * sizeof *nb);
    memset(nb + g_one_face_cap, 0, (size_t)(nc - g_one_face_cap) * sizeof *nb);
    g_one_face_node = nb; g_one_face_cap = nc;
  }
  g_one_face_node[t] = node + 1;
}
int one_face_is(int t, int node) { return t >= 0 && t < g_one_face_cap && g_one_face_node[t] == node + 1; }
void one_face_clear(int t) { if (t >= 0 && t < g_one_face_cap) g_one_face_node[t] = 0; }
static int strbuf_slot_into(Compiler *c, int recv, Buf *b) {
  HolderRef h;
  /* a class variable read two holders may overtake: its slot behind CRuby's
     RuntimeError, where both are set (`(*(check, &slot))`, still the slot) */
  { static int cvo_in = -1;
    if (b && recv >= 0 && recv != cvo_in && nt_kind(c->nt, recv) == NK_ClassVariableReadNode &&
        nt_int(c->nt, recv, "cvo_front", 0)) {
      Buf in = {0};
      int sv = cvo_in;
      cvo_in = recv;
      int fit = strbuf_slot_into(c, recv, &in);
      cvo_in = sv;
      if (fit && in.p) {
        buf_puts(b, "(*(");
        emit_cvar_overtaken_check(c, recv, b);
        buf_printf(b, ", &(%s)))", in.p);
      }
      free(in.p);
      return fit;
    } }
  /* an element of a String Array of handles is a slot of the Array */
  if (repr_string_element_slot(c, recv)) {
    if (!b) return 1;
    Buf t; memset(&t, 0, sizeof t);
    strh_elem_handle_text(c, recv, &t);
    int fit = t.p != NULL;
    if (fit) buf_puts(b, t.p);
    free(t.p);
    return fit;
  }
  if (repr_self_shared(c, recv)) {
    if (!g_cg.self.self) return 0;
    if (b) buf_puts(b, g_cg.self.self);
    return 1;
  }
  /* (a value route over a handle, `(+s)`, whose handle
     already ran into a temp (emit_bang_self_handle): that temp holds it,
     as a variable's slot does; a native reader a nil test ran ahead too,
     `io.string << x`) */
  if (recv >= 0 && ran_first_read_handle(recv) >= 0) {
    if (b) buf_printf(b, "_t%d", ran_first_read_handle(recv));
    return 1;
  }
  /* a native method answering the String its object keeps: its handle
     form's call */
  if (recv >= 0 && nt_kind(c->nt, recv) == NK_CallNode && nt_ref(c->nt, recv, "block") < 0 &&
      repr_native_string_reader(c, recv) && repr_native_call_handle(c, recv)) {
    if (!b) return 1;
    emit_native_string_handle(c, recv, b);
    return 1;
  }
  /* (an Object method's `@x` through its boxed self: the handle the box
     holds, read as the box) */
  if (!arg_ran_first(recv, 0) && repr_boxed_ivar_mutation(c, recv)) {
    if (!b) return 1;
    Buf rb3; memset(&rb3, 0, sizeof rb3);
    int vw = view_push(c, recv, TY_POLY);
    emit_expr(c, recv, &rb3);
    view_pop(c, vw);
    int fit = rb3.p != NULL;
    if (fit) buf_printf(b, "sp_strface_h_box(%s)", rb3.p);
    free(rb3.p);
    return fit;
  }
  /* a constant read off a Class value (`k::BUF`) holding the handle: the
     slot of whichever class the value carries (emit_constant_value's
     switch), read through its address */
  if (recv >= 0 && nt_kind(c->nt, recv) == NK_ConstantPathNode &&
      const_path_on_class_value(c, recv, repr_as_ty(c, nt_ref(c->nt, recv, "parent"))) &&
      repr_is_strbuf(repr_of(c, recv))) {
    /* inside the shim over it, the read is its plain shadow */
    if (sb_shadowed_reader(c, recv)) return 0;
    if (!b) return 1;
    Buf sb; memset(&sb, 0, sizeof sb);
    emit_constant_slot(c, recv, &sb);
    int fit = sb.p != NULL;
    if (fit) buf_printf(b, "(*%s)", sb.p);
    free(sb.p);
    return fit;
  }
  /* A single holder owns both the slot representation and its spelling,
     including captured locals and class-side ivars. */
  if (recv < 0) return 0;
  NodeKind k = nt_kind(c->nt, recv);
  if (!repr_var_read_kind(k) || (repr_static_read_kind(k) && sb_shadowed_reader(c, recv))) return 0;
  if (!holder_of_node(c, recv, &h) || !h.r.handle) return 0;
  if (h.kind == HK_CVAR && cvar_read_checked(c, recv, h.name)) {
    if (h.cid < 0) return 0;
    if (!b) return 1;
    buf_printf(b, "((cvar_%s_%s__set ? (void)0 : ", comp_class_sym(&c->classes[h.cid]), h.name + 2);
    emit_cvar_name_error(c, holder_cvar_class(c, recv, g_cg.self.class_body_id), h.name, b);
    buf_puts(b, "), ");
    holder_slot_buf(c, &h, b);
    buf_puts(b, ")");
    return 1;
  }
  return holder_slot_buf(c, &h, b);
}
int strbuf_slot_text(Compiler *c, int recv, Buf *b) { return strbuf_slot_into(c, recv, b); }
int strbuf_slot_has(Compiler *c, int recv) { return strbuf_slot_into(c, recv, NULL); }
/* Hide the renames from `base` up while a caller's expression is emitted
   (a provided argument reads none of the callee's parameters). A call in
   that expression pushes renames of its own into the same slots, so the
   hidden ones are kept aside and put back: truncating g_nren alone left an
   inner call's `r` where the outer default read its own (#8319). */
void ren_hide(RenHide *h, int base) {
  h->base = base; h->top = g_ren.n; h->k = (RenCopy){ NULL, NULL, 0 };
  ren_copy_out(&h->k, base, h->top - base);
  g_ren.n = base;
}
void ren_unhide(RenHide *h) {
  ren_copy_in(&h->k, h->base);
  ren_copy_free(&h->k);
  g_ren.n = h->top;
}
const char *rename_local(const char *nm) {
  /* Innermost first. A nested inline pushes its own locals above the caller's,
     and a same-named local belongs to the inner one -- scanning forward gave
     the parent's `yield a` the child's `a` in a super chain. The park
     mechanism bounds visibility by truncating g_nren, so a backward scan sees
     exactly the same entries. */
  for (int i = g_ren.n - 1; i >= 0; i--)
    if (sp_streq(g_ren.from[i].p, nm)) return g_ren.to[i].p;
  return nm;
}
/* Report a feature spinel deliberately does not support (docs/limitations.md).
   Unlike `unsupported`, which describes a codegen gap and dumps the node so the
   compiler can be debugged, this names the feature and stops: the internals are
   noise when the answer is "this is a documented limit". #2652 / #2667 / #2668 */
__attribute__((noreturn)) void unsupported_feature(Compiler *c, int id, const char *msg) {
  if (g_unsup.probe) longjmp(g_unsup.recover, 1);
  /* (the refusal is of node id, as the plan has it; the line printed is the one it is about) */
  refuse_at(c, id);
  int ln; const char *file = unsup_pos(c, cplan_refused_at(c, id), &ln);
  unsup_leave(file, ln, msg);
}
/* unsupported_feature for a check that can go on past a refusal (the
   seal's): under SP_COLLECT_ERRORS and under --emit-types (refusals_go_on)
   the refusal is reported and counted and the caller goes on to the next
   one, so a run lists every refusal of the check, not only the first, and
   the run fails at its end (codegen_program) with the JSON written;
   otherwise it leaves as unsupported_feature does. */
void unsupported_feature_collect(Compiler *c, int id, const char *msg) {
  if (!refusals_go_on() || g_unsup.probe) unsupported_feature(c, id, msg);
  refuse_at(c, id);
  int ln; const char *file = unsup_pos(c, id, &ln);
  diag_record(file, ln, msg);
  refuse_observe(msg);
  if (ln > 0) fprintf(stderr, "spinel: %s:%d: %s\n", file, ln, msg);
  else fprintf(stderr, "spinel: %s\n", msg);
}

/* A refusal under --defer-refusals whose emitter raises it in place itself (emit_super_unsupported, which runs
   the call's operands first): reported and counted as unsupported_feature's, without leaving the statement */
void unsupported_feature_in_place(Compiler *c, int id, const char *msg) {
  refuse_at(c, id);
  int ln; const char *file = unsup_pos(c, id, &ln);
  diag_record(file, ln, msg);
  /* (a deferral, as defer_rollback counts one: the unit is kept, its statement raising in place) */
  g_unsup.stmt_deferrals++;
  g_unsup.deferred_diags++;
  refuse_observe(msg);
  if (ln > 0) fprintf(stderr, "spinel: %s:%d: %s\n", file, ln, msg);
  else fprintf(stderr, "spinel: %s\n", msg);
}

/* A NoMethodError text that names a Class.new class `ci`: "<head><class>" as a C
   expression, appended to b. The class prints at run time (its constant may be
   assigned only after the program starts), so the text is built where it is
   raised and kept per raise site as a persistent string, because the raise
   stages it before anything roots it; it is rebuilt only when the class's
   display changes. In a program that uses Threads the site's cache is per
   worker, so no two workers read or write it at once. The object obj (C,
   NULL for none) names the class made at run time it was built for
   (emit_obj_class_id). A class whose own class method `name` answers is
   named by that, as CRuby's NoMethodError asks the class, a named class too:
   the answer may change, so it is asked at each raise
   (sp_nomethod_own_name_msg). 0 (nothing appended) for any other class. */
int anon_class_text(Compiler *c, int ci, const char *obj, const char *head, Buf *b) {
  if (cls_names_itself(c, ci)) {
    buf_printf(b, "sp_nomethod_own_name_msg(SPL(\"%s\"), sp_box_class((sp_Class){", head);
    emit_obj_class_id(c, ci, obj, b);
    buf_puts(b, "}))");
    return 1;
  }
  if (!comp_class_anonymous(c, ci)) return 0;
  int t = ++g_tmp;
  /* in a program that uses Threads each worker keeps its own pair (SP_TLS), so
     two workers running this site never share it */
  buf_printf(b, "({ static %sconst char *_nd%d, *_nm%d; const char *_d%d = sp_class_display((sp_Class){", g_cgp.uses_threads ? "SP_TLS " : "", t, t, t);
  emit_obj_class_id(c, ci, obj, b);
  buf_printf(b, "}); if (_d%d != _nd%d || !_nm%d) { const char *_m%d = sp_anon_text(\"%s\", _d%d); _nm%d = _m%d; _nd%d = _d%d; } _nm%d; })",
             t, t, t, t, head, t, t, t, t, t, t);
  return 1;
}

/* A NoMethodError's words up to the class of the instance `name` was called
   on, vis what refused the call (public: no such method), as C literal text
   for anon_class_text. The caller frees it. */
char *nomethod_instance_head(int vis, const char *name) {
  Buf h = {0};
  if (vis == SP_VIS_PUBLIC) buf_printf(&h, "undefined method '%s' for an instance of ", c_lit_text(name));
  else buf_printf(&h, "%s method '%s' called for an instance of ", vis == SP_VIS_PRIVATE ? "private" : "protected", c_lit_text(name));
  return h.p;
}

/* Does CRuby define no method m on a value of type t, one of the types here? An Enumerator may be a lazy one or an
   arithmetic sequence, which have methods of their own. No for a method of Comparable or Enumerable, which an include
   at the top level or in the reopened class gives the value. */
static int builtin_value_lacks_method(TyKind t, const char *m) {
  if (builtin_method_answers("Comparable", m, 0) || builtin_method_answers("Enumerable", m, 0)) return 0;
  switch (t) {
  case TY_BOOL:
    return !builtin_method_answers("TrueClass", m, 0) && !builtin_method_answers("FalseClass", m, 0);
  case TY_ENUMERATOR:
    return !builtin_method_answers("Enumerator", m, 0) && !builtin_method_answers("Enumerator::Lazy", m, 0) &&
           !builtin_method_answers("Enumerator::ArithmeticSequence", m, 0);
  case TY_METHOD:   /* (an UnboundMethod is of this type too) */
    return !builtin_method_answers("Method", m, 0) && !builtin_method_answers("UnboundMethod", m, 0);
  case TY_PROC: case TY_REGEX: case TY_MATCHDATA: case TY_RATIONAL: case TY_COMPLEX:
    return !builtin_method_answers(bop_spec_class(t), m, 0);
  default: return 0;
  }
}
/* The words `unsupported` refuses node id in, into msg; answers what the
   refusal says the call is (CplanRefuse). self_ci is the class whose body
   is being emitted (a bare name's NameError names it). Pure: the call plan
   asks it too (cplan_refuse). */
int unsup_message(Compiler *c, int id, const char *what, int self_ci, char *msg, size_t cap) {
  const char *ty = nt_type(c->nt, id);
  NodeKind k = nt_kind(c->nt, id);
  const char *mname = k == NK_CallNode ? nt_str(c->nt, id, "name") : NULL;
  if (mname) {
    /* a define_method handed a parameter of its method as the body: the
       words of the pass that refuses it ahead of emission, which
       --defer-refusals leaves to this site (reject_define_method_runtime_block) */
    const char *dm = define_method_param_body_refusal(c, id);
    if (dm) { snprintf(msg, cap, "%s", dm); return CR_FEATURE; }
    int recv = nt_ref(c->nt, id, "receiver");
    int args = nt_ref(c->nt, id, "arguments");
    int ac = 0; const int *av = args >= 0 ? nt_arr(c->nt, args, "arguments", &ac) : NULL;
    /* A bare unresolved identifier (Prism variable-call: no receiver, no
       parens, no args) is CRuby's NameError -- an undefined local that fell
       through to method lookup. Name the enclosing class the way CRuby does. */
    if (recv < 0 && ac == 0 && nt_ref(c->nt, id, "block") < 0 &&
        nt_vcall(c->nt, id)) {
      const char *cn = self_ci >= 0 ? class_ruby_name(c, self_ci) : NULL;
      snprintf(msg, cap, "undefined local variable or method '%s' for %s%s (NameError)",
               mname, cn ? "an instance of " : "main", cn ? cn : "");
      return CR_NAMEERROR;
    }
    /* A call on a typed user object whose class chain has no such method is
       not a compiler gap: it is the program's NoMethodError, caught ahead of
       time. Report it in CRuby's words instead of the internal node dump. */
    if (recv >= 0) {
      TyKind rvt = repr_as_ty(c, recv);
      /* Same for a typed BUILTIN receiver: when CRuby's own surface for that
         class does not carry the name either, the call is the program's
         NoMethodError, proved at compile time rather than left for run time --
         so say so in CRuby's words. A name CRuby *does* have is a spinel gap
         and keeps the internal report (#3715). */
      {
        const char *bcn = ty_is_string(rvt) ? "String"
                        : rvt == TY_INT ? "Integer" : rvt == TY_FLOAT ? "Float"
                        : rvt == TY_SYMBOL ? "Symbol"
                        : rvt == TY_RANGE || rvt == TY_FLOAT_RANGE || rvt == TY_STR_RANGE || rvt == TY_TIME_RANGE || rvt == TY_OBJ_RANGE ? "Range"
                        : rvt == TY_TIME ? "Time"
                        : ty_is_array(rvt) ? "Array" : ty_is_hash(rvt) ? "Hash" : NULL;
        if (bcn && !builtin_method_known(bcn, mname) &&
            !builtin_object_method_known(mname) &&
            !name_is_enumerable_module_method(mname) &&
            !an_user_defines_method(c, mname)) {
          snprintf(msg, cap, "undefined method '%s' for an instance of %s (NoMethodError)", mname, bcn);
          return CR_NOMETHOD;
        }
        if (!bcn && builtin_value_lacks_method(rvt, mname) && !an_user_defines_method(c, mname)) {
          if (rvt == TY_BOOL) snprintf(msg, cap, "undefined method '%s' for true or false (NoMethodError)", mname);
          else snprintf(msg, cap, "undefined method '%s' for an instance of %s (NoMethodError)", mname, bop_spec_class(rvt));
          return CR_NOMETHOD;
        }
      }
      /* A class method no class of the program is seen to define, which the
         call layer could not prove missing (cplan_const_cmethod_unanswered
         raises there): a builtin's (`remove_const`, `load`), or one the
         program may make while it runs (`define_singleton_method(name)`).
         The words name the gap, not a NoMethodError CRuby may not raise. */
      if (rvt == TY_CLASS) {
        static const char *const module_surface[] = {
          "new", "allocate", "superclass", "name", "to_s", "inspect", "ancestors",
          "instance_methods", "public_instance_methods", "private_instance_methods",
          "protected_instance_methods", "instance_method", "method_defined?", "public_method_defined?",
          "private_method_defined?", "protected_method_defined?", "const_get",
          "const_set", "const_defined?", "constants", "class_variable_get",
          "class_variable_set", "class_variables", "class_eval", "module_eval",
          "class_exec", "module_exec", "include?", "included_modules", "define_method",
          "alias_method", "attr_accessor", "attr_reader", "attr_writer", "subclasses",
          "attached_object", "private_constant", "module_function", "include",
          "extend", "prepend", "remove_method", "undef_method", "<", "<=", ">", ">=",
          "<=>", "==", "===", "hash", "freeze", NULL };
        int ncc = 0;
        comp_cmethod_candidates(c, mname, &ncc);
        if (ncc == 0 && !builtin_object_method_known(mname) && !str_in(mname, module_surface)) {
          if (cplan_class_builtin_answers(mname))
            snprintf(msg, cap, "calling '%s' on a class is not supported in this form: CRuby's own method answers it", mname);
          else
            snprintf(msg, cap, "a call of the class method '%s' is not supported here: no class is seen to define it at compile time, "
                               "and one the program makes while it runs cannot be ruled out", mname);
          return CR_NOMETHOD;   /* (a caller that can raise for the call does: arg_static_nomethod) */
        }
      }
      if (ty_is_object(rvt)) {
        int cid = ty_object_class(rvt);
        /* a name every object answers (`send`, `tap`, ...) is not the
           program's NoMethodError: that refusal is a spinel gap, and saying
           "undefined method 'send'" pointed at the wrong thing (#4850) */
        if (cid >= 0 && cid < c->nclasses && !c->classes[cid].is_native_class &&
            !cplan_has_method(c, id, cid, mname, 0) &&
            !builtin_object_method_known(mname)) {
          const char *cn = class_ruby_name(c, cid);
          snprintf(msg, cap, "undefined method '%s' for an instance of %s (NoMethodError)", mname, cn ? cn : "Object");
          return CR_NOMETHOD;
        }
      }
    }
    /* a class_eval of a String the graft did not take (analyze_desugar_sce.c), on a receiver that has the
       method */
    if (is_class_eval_text_name(mname) && ac >= 1 && ac <= 3 && nt_ref(c->nt, id, "block") < 0 &&
        (nt_kind(c->nt, av[0]) == NK_StringNode || nt_kind(c->nt, av[0]) == NK_InterpolatedStringNode)) {
      snprintf(msg, cap, "%s of a String is supported only where the text and the body it runs in are known at "
                         "compile time (see docs/limitations.md)", mname);
      return CR_FEATURE;
    }
    int n = snprintf(msg, cap, "unsupported %s: node %d (%s `%s`) recv=%s/ty%d argc=%d",
                     what, id, ty, mname,
                     recv >= 0 ? nt_type(c->nt, recv) : "-",
                     recv >= 0 ? (int)repr_as_ty(c, recv) : -1, ac);
    if (ac > 0 && av && n > 0 && (size_t)n < cap)
      snprintf(msg + n, cap - (size_t)n, " arg0ty%d", (int)repr_as_ty(c, av[0]));
  }
  /* The parser's stand-in for a Prism node kind it has no case for: the kind
     it carries and where it was written are what the user can act on, and
     the node id means nothing outside the compiler. The position is the
     mapped one (a required file and its own line) when the parser stamped
     it, else the line the stand-in kept. */
  else if (unsup_stand_in(c->nt, id)) {
    const char *kind = nt_str(c->nt, id, "kind");
    int ln; const char *file = unsup_pos(c, id, &ln);
    if (ln > 0)
      snprintf(msg, cap, "unsupported %s: %s at %s:%d:%d", what, kind ? kind : "?", file, ln,
               (int)nt_int(c->nt, id, "node_col", 0) + 1);
    else
      snprintf(msg, cap, "unsupported %s: %s at %s:%d", what, kind ? kind : "?", file,
               (int)nt_int(c->nt, id, "source_line", 0));
  }
  else
    snprintf(msg, cap, "unsupported %s: node %d (%s)", what, id, ty ? ty : "?");
  return CR_GAP;
}

/* The refusal analyze_scope marked on a `def recv.m` whose receiver is not
   one traced object, or NULL: one that needs a self, or one whose calls would
   never reach it. */
const char *sg_refused_msg(Compiler *c, int def) {
  if (def < 0 || def >= c->nt->count) return NULL;
  if (nt_int(c->nt, def, "sg_needs_self_refused", 0))
    return "singleton method that needs a self, on a receiver that is not one user-class instance";
  if (nt_pass_flag(c->nt, def, NT_PF_SG_UNTRACED_REFUSED))
    return "singleton method on a receiver spinel cannot trace to one `new` of a user class or Object "
           "(a String, an Array, a parameter, a value read out of a collection, a class held in a variable): "
           "no call on it would reach the method";
  return NULL;
}

void sg_refused_def(Compiler *c, int def) {
  const char *msg = sg_refused_msg(c, def);
  if (msg) unsupported_feature(c, def, msg);
}

/* A reader of the call plan's refusal (CP_REFUSE): the plan refuses node id
   by the decision `from`, so codegen raises it in the plan's words (site: the
   --plan-check reader name). Returns when the plan does not. */
void refuse_from_plan(Compiler *c, int id, int from, const char *site) {
  const CallPlan p = cplan_refuse(c, id);
  if (p.dispatch != CP_REFUSE || p.rfrom != from) return;
  if (g_plan_check && !g_unsup.probe) cplan_served(site);
  unsupported_feature(c, id, p.msg);
}

/* A send with a runtime name, a runtime const_get and a binding call are
   refused by passes that run ahead of emission (reject_runtime_send and
   its kin), outside the per-method probe --defer-refusals defers refusals
   in: so the flag still stopped the build of a program that only names one
   (actionpack's polymorphic route helpers), though it never runs the line.
   Under the flag those passes step aside and the same refusal, with the
   same words, is raised here, where the call is emitted. */
/* May the class value recv of a `new` hold a Struct or Data class (one the
   program builds, an anonymous one written at a call, or a subclass of
   one)? */
static int class_value_may_be_record(Compiler *c, int recv) {
  for (int k = 0; k < c->nclasses; k++)
    if ((c->classes[k].is_struct || c->classes[k].is_data || elab_record_class_of(c, k) >= 0) &&
        !cls_fact_excludes_class_value(c, recv, k)) return 1;
  return 0;
}

void refuse_prepass_at_emit(Compiler *c, int id) {
  /* `...` forwarded to `new` on a class value that could be a Struct or
     Data class while an initialize takes keywords: left to be refused here
     by the `...` desugar, with or without the flag */
  if (nt_int(c->nt, id, "fwd_new_class_value", 0) && class_value_may_be_record(c, nt_ref(c->nt, id, "receiver")))
    unsupported_feature(c, id, "`...` forwarded to `new` on a class value, where an initialize "
                               "takes keywords and a Struct or Data class could be constructed");
  /* an attr call whose splat the desugar could not spell out
     (desugar_attr_const_splat): refused where it is emitted, so a deferred
     refusal stands at its own statement */
  if (nt_int(c->nt, id, "attr_splat", 0) || nt_int(c->nt, id, "attr_name", 0)) diagnose_unsupported_call(c, id);
  if (!defer_refusals_at(c, id)) return;
  refuse_from_plan(c, id, CRF_SEND, "refuse-send");
  refuse_from_plan(c, id, CRF_CONST_GET, "refuse-const-get");
  refuse_from_plan(c, id, CRF_BINDING, "refuse-binding");
  refuse_from_plan(c, id, CRF_TOP_SELF, "refuse-top-self");
  refuse_from_plan(c, id, CRF_MAIN_CHAIN, "refuse-main-chain");
}

__attribute__((noreturn)) void unsupported(Compiler *c, int id, const char *what) {
  /* Silent emittability probe (dynamic-send arm selection): unwind without a
     diagnostic, the caller just drops this arm. */
  if (g_unsup.probe) longjmp(g_unsup.recover, 1);
  refuse_at(c, id);
  /* Ruby-map the diagnostic (#1338): a codegen gap reports against the source
     line the parser stamped (the same position the #line machinery uses), so
     the message is anchored to the .rb file instead of an opaque node id.
     Falls back to the bare form when the position wasn't stamped. */
  int ln; const char *file = unsup_pos(c, id, &ln);
  char msg[2400];
  unsup_message(c, id, what, g_cg.self.emitting_class_id, msg, sizeof msg);
  /* Back to the driver's per-unit recovery point (when armed), abandoning
     this unit's discarded output, so one run surfaces every gap; else out.
     `unsupported` thus never returns. */
  unsup_leave(file, ln, msg);
}

const char *c_type_name(TyKind t) {
  /* a builtin kind's C type is its ty_traits row's (types.c); an object
     array is the pointer array, a user object has none here */
  if (ty_is_obj_array(t)) return "sp_PtrArray *";
  const TyTraits *tr = ty_traits_of(t);
  return tr ? tr->ctype : NULL;
}
void emit_const_flag_set(const LocalVar *lv, const char *key, Buf *b, int indent) {
  if (!const_has_flag(lv)) return;
  emit_indent(b, indent);
  buf_printf(b, "cst_%s__set = 1;\n", key);
}
/* The name CRuby shows for the constant node id reads: a path as written, a
   bare name qualified by the class it is written in. A collision-qualified
   key (Outer__Inner) shows its leaf. */
const char *const_read_name(Compiler *c, int id, SpName *out) {
  const NodeTable *nt = c->nt;
  const char *segs[16]; int n = 0;
  for (int k = id; k >= 0 && n < 16; k = nt_kind(nt, k) == NK_ConstantPathNode ? nt_ref(nt, k, "parent") : -1) {
    /* a receiver that is no constant (a class held in a variable) has no name here */
    const char *nm = k == id || nt_kind_is_constant(nt_kind(nt, k))
                     ? key_name(c, k) : NULL;
    const char *us = nm ? strstr(nm, "__") : NULL;
    while (us && strstr(us + 2, "__")) us = strstr(us + 2, "__");
    if (nm) segs[n++] = us ? us + 2 : nm;
  }
  sp_namef(out, "%s", "");
  const char *cref = nt_kind(nt, id) == NK_ConstantReadNode ? nt_str(nt, id, "const_cref") : NULL;
  if (cref) {
    /* the class the analysis found it written in; "" at the top level */
    if (*cref) sp_namef(out, "%s::", cref);
  }
  else if (n == 1 && nt_kind(nt, id) != NK_ConstantPathNode) {
    Scope *s = comp_scope_of(c, id);
    int cls = s && s->class_id >= 0 ? s->class_id : g_cg.self.class_body_id;
    if (cls >= 0 && cls < c->nclasses && class_ruby_name(c, cls)) sp_namef(out, "%s::", class_ruby_name(c, cls));
  }
  for (int i = n - 1; i >= 0; i--) sp_namecat(out, "%s%s", segs[i], i ? "::" : "");
  return sp_name_str(out);
}
/* The receiver of constant path node id when it is a value (a class held in
   a variable, a call): -1 for a constant or no receiver. */
static int const_value_recv(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int par = nt_kind(nt, id) == NK_ConstantPathNode ? nt_ref(nt, id, "parent") : -1;
  if (par < 0 || nt_kind_is_constant(nt_kind(nt, par))) return -1;
  return repr_as_ty(c, par) == TY_CLASS || repr_as_ty(c, par) == TY_POLY ? par : -1;
}
/* ... and one whose evaluation is more than a read (a call): the read then
   evaluates it once, into a temp, and names the class in its error by that
   value. A read receiver (a variable, self) is named where the error is raised. */
static int const_recv_held(Compiler *c, int id) {
  int par = const_value_recv(c, id);
  return par >= 0 && !subtree_is_pure_read(c, par) ? par : -1;
}
static void emit_const_recv_class(Compiler *c, int par, Buf *b) {
  if (repr_of(c, par).kind == RK_BOXED) { buf_puts(b, "sp_unbox_class("); emit_boxed(c, par, b); buf_puts(b, ")"); }
  else emit_expr(c, par, b);
}
/* The presence test of class ci: its flag, or, for one whose autoload kept a LoadError, that too: the name stays
   registered, so defined? and const_defined? find it */
void emit_class_present(Compiler *c, int ci, Buf *b) {
  if (c->classes[ci].au_err) buf_printf(b, "(sp_class_present_%d || gv___spinel_au_err_%d)", ci, c->classes[ci].au_err);
  else buf_printf(b, "sp_class_present_%d", ci);
}
static void emit_const_read_open_checked(Compiler *c, int id, ConstReadEffect ce, Buf *b) {
  const LocalVar *lv = ce.presence;
  if (ce.mixin_guard) {
    SP_NAME(nmn); const char *nm = const_read_name(c, id, &nmn);
    buf_printf(b, "((sp_class_le((sp_Class){%d}, (sp_Class){%d}) ? (void)0 : sp_raise_cls(\"NameError\", \"uninitialized constant %s\")), ",
               ce.mixin_guard - 1, ce.mixin_mod, nm);
  }
  if (ce.class_presence) {
    SP_NAME(nmn); const char *nm = const_read_name(c, id, &nmn);
    int ae = c->classes[ce.class_presence - 1].au_err;
    /* (the LoadError its autoload's load raised, each time the constant is used) */
    if (ae) buf_printf(b, "((gv___spinel_au_err_%d ? sp_raise_exc((sp_Exception *)gv___spinel_au_err_%d) : (void)0), ", ae, ae);
    buf_printf(b, "((sp_class_present_%d ? (void)0 : sp_raise_cls(\"NameError\", \"uninitialized constant %s\")), ", ce.class_presence - 1, nm);
  }
  if (!lv) return;
  int par = const_value_recv(c, id);
  if (par >= 0) {
    const NodeTable *nt = c->nt;
    const char *leaf = nt_str(nt, id, "name");
    const char *us = leaf ? strstr(leaf, "__") : NULL;
    while (us && strstr(us + 2, "__")) us = strstr(us + 2, "__");
    int t = const_recv_held(c, id) >= 0 ? ++g_tmp : -1;
    if (t >= 0) { buf_printf(b, "({ sp_Class _t%d = ", t); emit_const_recv_class(c, par, b); buf_puts(b, "; "); }
    else buf_puts(b, "(");
    buf_printf(b, "(cst_%s__set ? (void)0 : sp_raise_cls(\"NameError\", sp_sprintf(\"uninitialized constant %%s::%s\", %s(",
               lv->name, us ? us + 2 : leaf, comp_class_display_fn(c));
    if (t >= 0) buf_printf(b, "_t%d", t);
    else emit_const_recv_class(c, par, b);
    buf_puts(b, ")))), ");
    return;
  }
  SP_NAME(nmn); const char *nm = const_read_name(c, id, &nmn);
  buf_printf(b, "((cst_%s__set ? (void)0 : sp_raise_cls(\"NameError\", \"uninitialized constant %s\")), ", lv->name, nm);
}
void emit_const_read_open(Compiler *c, int id, const LocalVar *lv, Buf *b) {
  if (view_const_read_done(c, id)) return;
  ConstReadEffect ce = an_const_read_effect(c, id);
  ce.presence = const_has_flag(lv) ? lv : NULL;
  emit_const_read_open_checked(c, id, ce, b);
}
static void emit_const_read_close_checked(Compiler *c, int id, ConstReadEffect ce, Buf *b) {
  if (ce.presence) buf_puts(b, const_recv_held(c, id) >= 0 ? "; })" : ")");
  if (ce.class_presence) buf_puts(b, c->classes[ce.class_presence - 1].au_err ? "))" : ")");
  if (ce.mixin_guard) buf_puts(b, ")");
}
void emit_const_read_close(Compiler *c, int id, const LocalVar *lv, Buf *b) {
  if (view_const_read_done(c, id)) return;
  ConstReadEffect ce = an_const_read_effect(c, id);
  ce.presence = const_has_flag(lv) ? lv : NULL;
  emit_const_read_close_checked(c, id, ce, b);
}
/* An optimized constant test still evaluates its constant before testing
   the subject. The ordinary read's decision (const_read_raises) distinguishes
   missing names from resolved aliases, FFI values and library classes, and
   owns the warning, path message and parent evaluation order. Keep this at
   the test, not in every constant-read prefix: native constructors and rescue
   matchers can resolve names that are not first-class constant values. A
   splatted constant (`when *Missing`) is its operand's read. */
int emit_undefined_const_test(Compiler *c, int id, TyKind result, Buf *b) {
  if (nt_kind(c->nt, id) == NK_SplatNode) id = nt_ref(c->nt, id, "expression");
  if (id < 0 || !const_read_raises(c, id)) return 0;
  buf_puts(b, "((void)(");
  emit_expr_for_effect(c, id, b);
  buf_printf(b, "), %s)", default_value_from_compiler(c, result));
  return 1;
}

/* The call at the root of constant path n (`own(x)` of `own(x)::Inner::B`) or -1: a path that names a class is a
   static value and does not run the call under it */
int const_path_root_call(const NodeTable *nt, int n) {
  if (n < 0 || nt_kind(nt, n) != NK_ConstantPathNode) return -1;
  int p = n;
  while (p >= 0 && nt_kind(nt, p) == NK_ConstantPathNode) p = nt_ref(nt, p, "parent");
  return p >= 0 && nt_kind(nt, p) == NK_CallNode ? p : -1;
}
/* The call at the root of a path that names a class, run as an effect: its value is the path's parent, so one that
   is no class or module raises CRuby's TypeError. (void)(...) */
void emit_path_root_effect(Compiler *c, int root, Buf *b) {
  buf_puts(b, "(void)(");
  if (repr_as_ty(c, root) == TY_CLASS) emit_expr_for_effect(c, root, b);
  else emit_boxed_path_parent(c, root, b);
  buf_puts(b, ")");
}
/* The class of a constant path's boxed parent: one that holds no class or module raises CRuby's TypeError
   (`xs[1]::Y` with xs[1] = "a"). An sp_Class expression. */
void emit_boxed_path_parent(Compiler *c, int par, Buf *b) {
  int t = ++g_tmp;
  buf_printf(b, "({ sp_RbVal _rc%d = ", t);
  emit_boxed(c, par, b);
  /* (the receiver of `v.const_get(:X)`: a value that is no class does not have the method) */
  if (nt_int(c->nt, par, "held_get", 0))
    buf_printf(b, "; if (_rc%d.tag != SP_TAG_CLASS) { sp_exc_stage_recv(_rc%d); sp_raise_nomethod(sp_sprintf(\"undefined method 'const_get' for %%s\", sp_nomethod_recv_desc(_rc%d))); } sp_unbox_class(_rc%d); })", t, t, t, t);
  else
    buf_printf(b, "; if (_rc%d.tag != SP_TAG_CLASS) sp_raise_cls(\"TypeError\", sp_sprintf(\"%%s is not a class/module\", sp_poly_inspect(_rc%d))); sp_unbox_class(_rc%d); })", t, t, t);
}
/* The effects of a statically resolved path, outermost parent first. The
   opening comma expression lets a caller retain the folded value or call. */
int emit_const_read_prefix(Compiler *c, int id, Buf *b) {
  NodeKind k = nt_kind(c->nt, id);
  if (!nt_kind_is_constant(k) || view_const_read_done(c, id)) return 0;
  int n = k == NK_ConstantPathNode ? emit_const_read_prefix(c, nt_ref(c->nt, id, "parent"), b) : 0;
  /* a call at the root of the path (`own(x)::Inner` in `own(x)::Inner::VALUE`): the path is a static value, so the
     call runs here, ahead of the read */
  if (k == NK_ConstantPathNode) {
    int root = nt_ref(c->nt, id, "parent");
    if (root >= 0 && nt_kind(c->nt, root) == NK_CallNode) {
      buf_puts(b, n ? "" : "(");
      emit_path_root_effect(c, root, b);
      buf_puts(b, ", ");
      n = 1;
    }
  }
  ConstReadEffect ce = an_const_read_effect(c, id);
  if (!an_const_effect_runs_nothing(ce)) {
    if (!n) buf_puts(b, "(");
    emit_const_read_open_checked(c, id, ce, b);
    buf_puts(b, "0");
    emit_const_read_close_checked(c, id, ce, b);
    buf_puts(b, ", ");
    n = 1;
  }
  return n;
}
/* A discarded read, retained as a statement before a folded consumer. */
int emit_const_read_stmt(Compiler *c, int id, Buf *b, int indent) {
  size_t mark = b->len;
  emit_indent(b, indent);
  if (emit_const_read_prefix(c, id, b)) { buf_puts(b, "0); "); return 1; }
  buf_erase(b, mark, b->len - mark);
  return 0;
}
/* A String constant read off a Class value that runs (`pick::BUF`) and
   call id changes it or freezes it: the slot of whichever class the value
   carries is a switch over the value (emit_constant_value), and the
   lowering of such a call names its receiver more than once (the nil test,
   the bytes, the handle it answers), so it would run the value again for
   each and could read two classes' slots. A call that only reads names it
   once. */
static int const_class_slot_held(Compiler *c, int id, int r);
/* Is call id's receiver a constant read off a Class value that
   const_recv_hold holds (not a flagged constant, which has its own hold)? */
static int const_recv_on_class(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int r = nt_kind(nt, id) == NK_CallNode ? nt_ref(nt, id, "receiver") : -1;
  if (r < 0 || nt_kind(nt, r) != NK_ConstantPathNode || view_const_slot(c, r)) return 0;
  const char *nm = key_name(c, r);
  HolderRef ch;
  return !(holder_const_slot(c, -1, nm, &ch) && const_has_flag(ch.lv)) && const_class_slot_held(c, id, r);
}
static int const_class_slot_held(Compiler *c, int id, int r) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  return nm && (an_str_changing_name(nm) || is_freeze_name(nm)) && const_recv_held(c, r) >= 0 &&
         const_path_on_class_value(c, r, repr_as_ty(c, nt_ref(nt, r, "parent"))) &&
         repr_is_strbuf(repr_of(c, r)) && !sb_shadowed_reader(c, r);
}
/* Is constant read r one of a constant that may be unset and that names one
   class wherever it is set (`CX = Leaf if cond`)? A call on it is planned
   on that class and names it without reading the constant, so the read's
   presence test runs ahead of the call (const_recv_hold); a constant of
   more than one class is read by its call, which tests it there. So does
   one that names one builtin class (`0.times { RF = Array }`), whose call
   the builtin's arms take. */
static int const_unset_alias_recv(Compiler *c, int r) {
  HolderRef ch;
  if (!holder_const_slot(c, r, const_key_at(c, r), &ch) || !const_has_flag(ch.lv)) return 0;
  if (const_node_class_index(c, r) < 0) return const_node_builtin_name(c, r) != NULL;
  int core = -1;
  return elab_class_ref_at(c, r, &core) >= 0 || elab_class_ref_one(c, r) >= 0;
}
/* A call on a flagged constant read through a receiver that runs (`pick::BUF
   << "y"`): the receiver and the flag test run once, into a pointer to the
   slot, and the call reads and writes through it (the lowering of a String
   mutator names its receiver twice). Declares the pointer in b and opens a
   view of the receiver's slot; the caller emits the call and pops the view.
   A folded Class read needs only its effects, with no slot held. Returns
   the view token, or -1 when neither form applies. */
static int const_recv_hold(Compiler *c, int id, Buf *b, int *holds_slot, int stmt, int local_pre) {
  const NodeTable *nt = c->nt;
  int r = nt_kind(nt, id) == NK_CallNode ? nt_ref(nt, id, "receiver") : -1;
  if (holds_slot) *holds_slot = 0;
  /* Class receivers can be folded away by constructors and reflection. */
  if (r >= 0 && an_const_read_keeps_class(c, r) && const_value_recv(c, r) < 0 &&
      !view_const_read_done(c, r) &&
      (!an_const_read_is_value(c, r) || cplan_const_user(c, id, r, 0).mi >= 0 || const_unset_alias_recv(c, r)) &&
      emit_const_read_stmt(c, r, b, 0)) {
    return view_push_const_read(c, r);
  }
  if (r < 0 || nt_kind(nt, r) != NK_ConstantPathNode || view_const_slot(c, r)) return -1;
  /* (a receiver the call's operands hoisted ahead of them, read once into a
     temp, is that temp: its scope does not run again) */
  if (view_value_slot(c, r) >= 0) return -1;
  const char *nm = key_name(c, r);
  HolderRef ch;
  LocalVar *lv = holder_const(c, -1, nm, &ch) ? ch.lv : NULL;
  /* (a call with a block holds only as a statement, where the block's loop
     reads the pointer from the statement's own scope) */
  int on_class = !const_has_flag(lv) && const_class_slot_held(c, id, r) && (stmt || nt_ref(nt, id, "block") < 0);
  if (!on_class && (!const_has_flag(lv) || const_recv_held(c, r) < 0)) return -1;
  int t = ++g_tmp;
  /* the receiver's own prelude (`l.class` holds l in a temp) goes ahead of
     the pointer; a statement has no prelude buffer of its own */
  Buf slot = {0}, own = {0};
  CgPre sv_pre = (!g_pre || local_pre) ? cg_pre_enter(&own, 0) : (CgPre){ g_pre, g_indent };
  emit_constant_slot(c, r, &slot);
  cg_pre_leave(sv_pre);
  if (own.p) buf_puts(b, own.p);
  if (on_class) buf_puts(b, "sp_String");
  else emit_repr_ctype(c, ch.r, b);
  buf_printf(b, " *%s_p%d = %s; ", on_class ? "*" : "", t, slot.p ? slot.p : "NULL");
  free(slot.p); free(own.p);
  if (holds_slot) *holds_slot = 1;
  return view_push_const_slot(c, r, t);
}
/* A class receiver can disappear before the ordinary call emitter is
   reached (a boxed constructor or a folded expression). */
int emit_const_class_call_wrap(Compiler *c, int id, Buf *b, void (*emit)(Compiler *, int, Buf *)) {
  if (nt_kind(c->nt, id) != NK_CallNode) return 0;
  if (view_slot_for(id) >= 0) return 0;
  int r = nt_ref(c->nt, id, "receiver");
  /* a private constant read through its scope, as a call's receiver: the
     read's NameError runs ahead of the call, which is emitted behind it for
     its type alone */
  {
    static int in_private;
    char pmsg[512];
    if (r >= 0 && !in_private && const_path_private(c, r, pmsg, sizeof pmsg)) {
      buf_puts(b, "({ sp_raise_cls(\"NameError\", \"");
      emit_c_escaped_n(b, pmsg, strlen(pmsg));
      buf_puts(b, "\"); ");
      in_private = 1;
      emit(c, id, b);
      in_private = 0;
      buf_puts(b, "; })");
      return 1;
    }
  }
  if (r < 0 || !an_const_read_keeps_class(c, r) || const_value_recv(c, r) >= 0 || view_const_read_done(c, r)) return 0;
  for (int i = g_argov.n - 1; i >= 0; i--)
    if (g_argov.node[i] == id || g_argov.node[i] == r) return 0;
  Buf pre = {0};
  int view = const_recv_hold(c, id, &pre, NULL, 1, 0);
  if (view < 0) { free(pre.p); return 0; }
  buf_puts(b, "({ "); buf_puts(b, pre.p); free(pre.p);
  Buf own = {0}, value = {0}; Buf *saved_pre = g_pre;
  g_pre = &own; emit(c, id, &value); g_pre = saved_pre;
  buf_drain_to(&own, b);
  buf_puts(b, value.p ? value.p : "0"); free(value.p);
  view_pop(c, view);
  buf_puts(b, "; })");
  return 1;
}
/* Holds the slot of call id's constant receiver where const_recv_hold finds
   one to hold, ahead of a lowering that names the receiver more than once.
   A flagged constant's pointer is declared in the prelude buffer when there
   is one (a call that hoists its loop into the prelude, `K::H.map { }`, reads
   it from there), else in a statement expression the lowering's text goes
   inside. A constant read off a Class value, held by a call without a block,
   always takes the statement expression, and the call gets a prelude buffer
   of its own, spliced in after the declaration: the value runs where the
   receiver is evaluated, after the operands Ruby evaluates first, and what
   the lowering hoists names the pointer from inside its scope. inline_only:
   the caller writes into the statement's prelude itself (a `&.` head) and
   holds only that form. Fills *h; returns the view token, or -1 when there is
   nothing to hold; const_recv_hold_close ends it. */
int const_recv_hold_open(Compiler *c, int id, Buf *b, ConstHold *h, int inline_only) {
  memset(h, 0, sizeof *h);
  int inl = const_recv_on_class(c, id) && nt_ref(c->nt, id, "block") < 0;
  if (inline_only && !inl) return -1;
  Buf pre; memset(&pre, 0, sizeof pre);
  int holds_slot;
  h->view = const_recv_hold(c, id, &pre, &holds_slot, 0, inl);
  if (h->view < 0) { free(pre.p); return -1; }
  h->inl = inl && holds_slot;
  if (h->inl) {
    buf_puts(b, "({ "); buf_puts(b, pre.p ? pre.p : "");
    h->at = b->len;
    h->sv_pre = g_pre;
    g_pre = &h->own;
  }
  else if (g_pre && holds_slot) {
    h->in_pre = 1;
    emit_indent(g_pre, g_indent); buf_puts(g_pre, pre.p ? pre.p : ""); buf_puts(g_pre, "\n");
  }
  else {
    buf_puts(b, "({ "); buf_puts(b, pre.p ? pre.p : "");
  }
  free(pre.p);
  return h->view;
}
void const_recv_hold_close(Compiler *c, ConstHold *h, Buf *b) {
  if (h->inl) {
    g_pre = h->sv_pre;
    if (h->own.p) {   /* what the call hoisted goes after the declaration, ahead of its text */
      buf_insert_at(b, h->at, h->own.p);
      free(h->own.p);
    }
  }
  view_pop(c, h->view);
  if (!h->in_pre) buf_puts(b, "; })");
}
int emit_const_recv_wrap(Compiler *c, int id, Buf *b) {
  ConstHold h;
  if (const_recv_hold_open(c, id, b, &h, 0) < 0) return 0;
  emit_call(c, id, b);
  const_recv_hold_close(c, &h, b);
  return 1;
}
/* For a call that is a statement, a held pointer gets a block of its own
   only in a non-tail statement. A class read emits only its checks, without
   a block: a spliced body may use an ordinary statement as its last expression.
   A tail keeps its value in the caller's statement expression. */
int emit_const_recv_stmt_wrap(Compiler *c, int id, Buf *b, int indent, int tail) {
  Buf pre; memset(&pre, 0, sizeof pre);
  int holds_slot;
  int view = const_recv_hold(c, id, &pre, &holds_slot, 1, 0);
  if (view < 0) { free(pre.p); return 0; }
  emit_indent(b, indent);
  int scoped = !tail && holds_slot;
  if (scoped) buf_puts(b, "{ ");
  buf_puts(b, pre.p ? pre.p : ""); buf_puts(b, "\n"); free(pre.p);
  if (tail) emit_stmt_tail(c, id, b, indent);
  else emit_stmt(c, id, b, indent + scoped);
  view_pop(c, view);
  if (scoped) { emit_indent(b, indent); buf_puts(b, "}\n"); }
  return 1;
}
/* The plain read of a constant's slot, or its address: behind its test the
   read stays an lvalue (a String mutator assigns to it), `*(test, &cst_NAME)`.
   The text may be emitted again by a caller that repeats it (the holder's), so
   asking it for no receiver (own 0) leaves a variable receiver unevaluated and
   unnamed. */
/* The literal a constant bound once reads as (LocalVar.const_lit), when it
   is held as the slot is; -1 for none. */
static int const_lit_read(Compiler *c, const LocalVar *lv) {
  int lit = lv ? lv->const_lit - 1 : -1;
  if (lit < 0) return -1;
  Repr s = repr_of_slot(c, lv), l = repr_of(c, lit);
  return s.kind == RK_SCALAR && l.kind == RK_SCALAR && !s.big && !l.big && s.as_ty == l.as_ty ? lit : -1;
}
static int const_bare_read_class(Compiler *c, int id) {
  int k = elab_cref_at(c, id);
  if (k < 0) {
    /* (a method's: the class its def was written in, not a copy's include or subclass) */
    const Scope *s = comp_scope_of(c, id);
    int src = s && s->def_node >= 0 ? comp_def_oldest(c, s->def_node) : -1;
    s = src >= 0 ? &c->scopes[src] : NULL;
    k = s && !s->is_include_copy && !s->is_extend_copy && !s->is_cmethod_copy && !s->origin_module_ci ? s->class_id : -1;
  }
  return k;
}
static void emit_const_slot_read_at(Compiler *c, int id, const LocalVar *lv, const char *key, int slot, int own, Buf *b);
/* Either branch of a constant read must supply the same stored form. */
static int const_fallback_matches(Compiler *c, const LocalVar *lv, const LocalVar *other) {
  if (lv == other || lv->type != other->type) return 0;
  Repr a = repr_of_slot(c, lv), b = repr_of_slot(c, other);
  return a.kind == b.kind && a.as_ty == b.as_ty && a.handle == b.handle && a.big == b.big;
}
static const LocalVar *const_resolved_value_slot(Compiler *c, int id, int owner, const char *nm) {
  int cls;
  const char *key = const_get_resolve_at(c, id, owner, nm, &cls);
  HolderRef h;
  return cls < 0 && holder_const_slot(c, -1, key, &h) ? h.lv : NULL;
}
/* Resolve the same sequence of holders for pruning and emission. A
   module can have an unconditional write but be absent at this read. */
typedef struct { const LocalVar *lv; int site, mod, compatible; } ConstFallback;
static ConstFallback *const_fallbacks(Compiler *c, int id, const LocalVar *lv, int *count) {
  *count = 0;
  if (!lv || id < 0 || nt_kind(c->nt, id) != NK_ConstantReadNode ||
      (!const_has_flag(lv) && !nt_int(c->nt, id, "cmx_mod", 0))) return NULL;
  int n;
  ElabConstFallback *owners = elab_const_fallbacks(c, id, lv->name, &n);
  ConstFallback *slots = n > 1 ? sp_xmalloc(sizeof *slots * (size_t)n) : NULL;
  int end = 0;
  for (int i = 0; slots && i < n; i++) {
    HolderRef alt;
    if (i && !holder_const_slot(c, id, owners[i].key, &alt)) break;
    const LocalVar *v = i ? alt.lv : lv;
    int compatible = !i || const_fallback_matches(c, lv, v);
    slots[i] = (ConstFallback){ v, owners[i].site, owners[i].mod, compatible };
    if (compatible && owners[i].site < 0) end = i + 1;
    if (!const_has_flag(v) && owners[i].site < 0) break;
  }
  free(owners);
  if (end < 2) { free(slots); return NULL; }
  *count = end;
  return slots;
}
static void emit_const_present(const ConstFallback *s, Buf *b) {
  if (s->site >= 0) {
    buf_printf(b, "sp_class_le((sp_Class){%d}, (sp_Class){%d})", s->site, s->mod);
    if (!const_has_flag(s->lv)) return;
    buf_puts(b, " && ");
  }
  buf_printf(b, "cst_%s__set", s->lv->name);
}
static int emit_const_fallbacks(Compiler *c, int id, const LocalVar *lv, int own, Buf *b) {
  int n;
  ConstFallback *slots = const_fallbacks(c, id, lv, &n);
  if (!slots) return 0;
  int guards = 0;
  for (int i = 0; i < n; i++) {
    const ConstFallback *s = &slots[i];
    if (i + 1 < n) {
      guards++;
      buf_puts(b, "(");
      emit_const_present(s, b);
      /* A set value of another representation blocks a more distant
         slot. Keep the checked read in that case. */
      while (i + 1 < n && !slots[i + 1].compatible) {
        buf_puts(b, " || ");
        emit_const_present(&slots[++i], b);
      }
      buf_puts(b, " ? ");
    }
    emit_const_slot_read_at(c, id, s->lv, s->lv->name, 0, own, b);
    if (i + 1 < n) buf_puts(b, " : ");
  }
  for (int i = 0; i < guards; i++) buf_puts(b, ")");
  free(slots);
  return 1;
}
/* A constant read can run on both sides of an include. Keep the two
   compatible slots and the ancestry edge that selects between them. */
typedef struct {
  int owner, mod, before;
  const LocalVar *candidate, *fallback;
} ConstMixinChoice;

/* A second include leaves an inherited module where it was. A prepend
   can put it ahead of the superclass, as can including it in the child
   first. Use the run's replay order for late edges, the constant lookup
   order for a fixed chain. */
static int const_mixin_order(Compiler *c, int id, int k, const char *nm, int mod, int before,
                             const LocalVar *candidate, const LocalVar *fallback, ConstMixinChoice *choice) {
  if (c->n_prepend_cells) {
    for (int j = k, n = 0; j >= 0 && j < c->nclasses && n < 64; j = c->classes[j].parent, n++) {
      int count = 0;
      const LrMixin *mx = elab_class_mixins(c, j, &count);
      for (int i = 0; i < count; i++) {
        const LrMixin *m = &mx[i];
        if ((m->kind == LR_INCLUDE || m->kind == LR_PREPEND) && elab_mixin_anc_late(c, j, m) &&
            m->node >= 0 && nt_int(c->nt, m->node, "mixin_anc_cell", 0)) {
          *choice = (ConstMixinChoice){k, mod, before, candidate, fallback};
          return 1;
        }
      }
    }
  }
  /* A read in the initial class body can precede its fixed include. */
  if (!const_has_flag(candidate) || const_resolved_value_slot(c, id, k, nm) != candidate) return 0;
  *choice = (ConstMixinChoice){k, -1, before, candidate, fallback};
  return 1;
}
static int const_mixin_choice(Compiler *c, int id, int k, const char *nm, const LocalVar *lv, ConstMixinChoice *choice) {
  if (k < 0 || k >= c->nclasses || !nm || strstr(nm, "::")) return 0;
  const char *mk = NULL;
  int before = -1;
  int mm = class_const_by_may_mixin_ahead(c, k, nm, &mk, &before);
  if (mm >= 0 && !const_has_flag(lv)) {
    HolderRef h;
    if (holder_const_slot(c, -1, mk, &h) && const_fallback_matches(c, lv, h.lv))
      return const_mixin_order(c, id, k, nm, mm, before, h.lv, lv, choice);
  }
  /* A module in the final ancestry can assign the name conditionally.
     Find the guaranteed superclass slot behind that one candidate. */
  const LocalVar *cand = NULL;
  int mod = -1;
  for (int j = k, n = 0; j >= 0 && j < c->nclasses && n < 64; j = c->classes[j].parent, n++) {
    const ClassInfo *ji = &c->classes[j];
    if (ji->is_builtin_const || ji->is_native_class || ji->nprepended_mods) return 0;
    if (const_owned_by_class(c, j, nm)) {
      if (!cand) return 0;
      const LocalVar *jv = const_resolved_value_slot(c, -1, j, nm);
      if (!jv || const_has_flag(jv) || !const_fallback_matches(c, jv, cand)) return 0;
      if (lv != jv && lv != cand) return 0;
      return const_mixin_order(c, id, k, nm, mod, j, cand, jv, choice);
    }
    /* (the modules j includes, the last included first, as CRuby looks them up) */
    for (int i = ji->nincluded_mods - 1; i >= 0; i--) {
      int m = ji->included_mods[i];
      if (m < 0 || m >= c->nclasses || !const_owned_by_class(c, m, nm)) continue;
      const LocalVar *mv = const_resolved_value_slot(c, -1, m, nm);
      if (!mv || !const_has_flag(mv) || cand) return 0;
      cand = mv;
      mod = m;
    }
  }
  return 0;
}
static int const_read_mixin_choice(Compiler *c, int id, const LocalVar *lv, ConstMixinChoice *choice) {
  const NodeTable *nt = c->nt;
  if (!lv || view_const_read_done(c, id)) return 0;
  if (nt_kind(nt, id) == NK_ConstantReadNode) {
    const char *nm = nt_str(nt, id, "name");
    int k = const_bare_read_class(c, id);
    if (k < 0 || k >= c->nclasses || !nm || const_resolved_value_slot(c, -1, k, nm) != lv) return 0;
    return const_mixin_choice(c, id, k, nm, lv, choice);
  }
  if (nt_kind(nt, id) != NK_ConstantPathNode) return 0;
  int par = nt_ref(nt, id, "parent");
  if (par < 0 || !nt_kind_is_constant(nt_kind(nt, par))) return 0;
  const char *leaf = nt_str(nt, id, "qc_orig_name");
  return const_mixin_choice(c, id, const_node_class_index(c, par), leaf ? leaf : nt_str(nt, id, "name"), lv, choice);
}

static void emit_const_mixin_choice(ConstMixinChoice choice, int bytes, Buf *b) {
  Buf ref = {0};
  Buf *out = bytes ? &ref : b;
  buf_puts(out, "(");
  if (const_has_flag(choice.candidate)) {
    buf_printf(out, "cst_%s__set", choice.candidate->name);
    if (choice.mod >= 0) buf_puts(out, " && ");
  }
  if (choice.mod >= 0)
    buf_printf(out, "sp_anc_replay_walk(%d,%d,(sp_Class){%d},NULL,%d,NULL)",
               choice.owner, choice.owner, choice.mod, choice.before);
  buf_printf(out, " ? cst_%s : cst_%s)", choice.candidate->name, choice.fallback->name);
  if (bytes) {
    str_read_handle(b, ref.p);
    free(ref.p);
  }
}

static const LocalVar *const_mixin_fallback_slot(Compiler *c, int id) {
  const char *key = elab_const_mixin_fallback(c, id);
  HolderRef alt;
  return key && holder_const_slot(c, id, key, &alt) ? alt.lv : NULL;
}
/* A held constant's read (holder_slot_buf, a String's handle) that names a constant a conditional include or
   prepend brings (elab_const_keys's cmx_mod, as emit_constant_expr reads it): the module's where the run made
   the class hold it; where it did not, the one later in the lookup (cmx_alt) where that one is held alike, and
   CRuby's NameError otherwise. The text stays an lvalue. 0 where the read is no such one. */
int emit_const_cmx_slot_read(Compiler *c, int id, const LocalVar *lv, Buf *b) {
  const NodeTable *nt = c->nt;
  if (!lv || id < 0 || nt_kind(nt, id) != NK_ConstantReadNode || const_has_flag(lv)) return 0;
  int cmod = (int)nt_int(nt, id, "cmx_mod", 0) - 1, ccls = (int)nt_int(nt, id, "cmx_cls", 0) - 1;
  if (cmod < 0 || ccls < 0 || cmod >= c->nclasses || ccls >= c->nclasses) return 0;
  const LocalVar *lb = const_mixin_fallback_slot(c, id);
  if (lb && (lb == lv || const_has_flag(lb) || lb->type != lv->type)) lb = NULL;
  if (lb) {
    Repr ra = repr_of_slot(c, lv), rb = repr_of_slot(c, lb);
    if (ra.kind != rb.kind || ra.as_ty != rb.as_ty || ra.handle != rb.handle || ra.big != rb.big) lb = NULL;
  }
  if (lb) {
    buf_printf(b, "(*(sp_class_le((sp_Class){%d}, (sp_Class){%d}) ? &cst_%s : &cst_%s))", ccls, cmod, lv->name, lb->name);
    return 1;
  }
  const char *cn = class_ruby_name(c, ccls), *nm = nt_str(nt, id, "name");
  buf_printf(b, "(*((sp_class_le((sp_Class){%d}, (sp_Class){%d}) || (sp_raise_cls(\"NameError\", \"uninitialized constant ", ccls, cmod);
  emit_c_escaped(b, cn ? cn : "");
  buf_puts(b, "::");
  emit_c_escaped(b, nm ? nm : "");
  buf_printf(b, "\"), 0)), &cst_%s))", lv->name);
  return 1;
}

int emit_const_get_mixin(Compiler *c, int id, int k, const char *nm, const LocalVar *lv, Buf *b) {
  ConstMixinChoice choice;
  if (!const_mixin_choice(c, id, k, nm, lv, &choice)) return 0;
  emit_const_mixin_choice(choice, repr_storage_is_handle(lv->type) && !native_handle_wanted(c, id), b);
  return 1;
}
static void emit_const_slot_value(Compiler *c, int id, const LocalVar *lv, const char *key, int slot, int own, Buf *b) {
  if (own && lv->init_guarded && nt_kind(c->nt, id) == NK_ConstantReadNode) {
    /* a read during the const's own Class.new init raises NameError */
    emit_const_read_open(c, id, lv, b);
    Buf ref = {0};
    buf_printf(&ref, "(sp_init_in_progress_%s ? (sp_raise_cls(\"NameError\","
                  " \"uninitialized constant %s\"), %scst_%s) : %scst_%s)",
               key, key, slot ? "&" : "", key, slot ? "&" : "", key);
    if (!slot && repr_storage_is_handle(lv->type)) str_read_handle(b, ref.p);
    else buf_puts(b, ref.p);
    free(ref.p);
    emit_const_read_close(c, id, lv, b);
    return;
  }
  ConstMixinChoice choice;
  if (!slot && const_read_mixin_choice(c, id, lv, &choice)) {
    emit_const_read_open(c, id, NULL, b);
    emit_const_mixin_choice(choice, own && repr_storage_is_handle(lv->type), b);
    emit_const_read_close(c, id, NULL, b);
    return;
  }
  emit_const_slot_read_at(c, id, lv, key, slot, own, b);
}
/* A conditional include or prepend supplies a bare constant only where
   the class took the module. Select the holder here so a String handle
   and a read of its bytes follow the same lookup as a scalar. */
void emit_const_slot_read(Compiler *c, int id, const LocalVar *lv, const char *key, int slot, int own, Buf *b) {
  if (!slot && lv && !lv->init_guarded && const_recv_held(c, id) < 0 &&
      emit_const_fallbacks(c, id, lv, own, b)) return;
  const NodeTable *nt = c->nt;
  int mod = (int)nt_int(nt, id, "cmx_mod", 0) - 1;
  int cls = (int)nt_int(nt, id, "cmx_cls", 0) - 1;
  /* (the builtin of the name where the write has not run, cmx_bi with no module: the slot boxed or a Class) */
  if (!slot && mod < 0 && lv && const_has_flag(lv) && nt_int(nt, id, "cmx_bi", 0) && (lv->type == TY_POLY || lv->type == TY_CLASS)) {
    buf_printf(b, "(cst_%s__set ? (", lv->name);
    emit_const_slot_value(c, id, lv, key, slot, own, b);
    buf_puts(b, lv->type == TY_POLY ? ") : sp_box_class(" : ") : (");
    emit_builtin_class_value(c, nt_str(nt, id, "name"), b);
    buf_puts(b, "))");
    return;
  }
  if (!slot && mod >= 0 && cls >= 0 && mod < c->nclasses && cls < c->nclasses) {
    const LocalVar *alt = const_mixin_fallback_slot(c, id);
    /* (the builtin class of the name where the class does not hold the module, cmx_bi: the slot boxed or a Class) */
    if (!alt && nt_int(nt, id, "cmx_bi", 0) && (lv->type == TY_POLY || lv->type == TY_CLASS)) {
      const char *bnm = nt_str(nt, id, "name");
      buf_printf(b, "(sp_class_le((sp_Class){%d}, (sp_Class){%d}) ? (", cls, mod);
      emit_const_slot_value(c, id, lv, key, slot, own, b);
      buf_puts(b, lv->type == TY_POLY ? ") : sp_box_class(" : ") : (");
      emit_builtin_class_value(c, bnm, b);
      buf_puts(b, "))");
      return;
    }
    if (alt && const_fallback_matches(c, lv, alt)) {
      buf_printf(b, "(sp_class_le((sp_Class){%d}, (sp_Class){%d}) ? (", cls, mod);
      emit_const_slot_value(c, id, lv, key, slot, own, b);
      buf_puts(b, ") : (");
      emit_const_slot_value(c, id, alt, alt->name, slot, own, b);
      buf_puts(b, "))");
      return;
    }
    const char *cn = class_ruby_name(c, cls), *nm = nt_str(nt, id, "name");
    buf_printf(b, "((sp_class_le((sp_Class){%d}, (sp_Class){%d}) || (sp_raise_cls(\"NameError\", \"uninitialized constant ", cls, mod);
    emit_c_escaped(b, cn ? cn : "");
    buf_puts(b, "::");
    emit_c_escaped(b, nm ? nm : "");
    buf_puts(b, "\"), 0)), ");
    emit_const_slot_value(c, id, lv, key, slot, own, b);
    buf_puts(b, ")");
    return;
  }
  emit_const_slot_value(c, id, lv, key, slot, own, b);
}
static void emit_const_slot_read_at(Compiler *c, int id, const LocalVar *lv, const char *key, int slot, int own, Buf *b) {
  /* Expression reads borrow bytes only after choosing the constant.
     A holder read keeps the selected handle. */
  if (own && !slot && repr_storage_is_handle(lv->type)) {
    emit_const_read_open(c, id, lv, b);
    str_read_named_handle(b, "cst_", key);
    emit_const_read_close(c, id, lv, b);
    return;
  }
  int lit = slot ? -1 : const_lit_read(c, lv);
  if (!const_has_flag(lv)) {
    /* (a constant only an include that may not run brings: asked of the run) */
    ConstReadEffect g = {0};
    if (!slot && !view_const_read_done(c, id)) {
      ConstReadEffect ce = an_const_read_effect(c, id);
      g.mixin_guard = ce.mixin_guard; g.mixin_mod = ce.mixin_mod;
    }
    if (g.mixin_guard) emit_const_read_open_checked(c, id, g, b);
    if (lit >= 0) emit_expr(c, lit, b);
    else buf_printf(b, "%scst_%s", slot ? "&" : "", key);
    if (g.mixin_guard) emit_const_read_close_checked(c, id, g, b);
    return;
  }
  int again = !own && const_recv_held(c, id) >= 0;
  if (again) {
    /* the name alone: the receiver is not this text's to run */
    buf_puts(b, slot ? "(" : "(*(");
    buf_printf(b, "(cst_%s__set ? (void)0 : sp_raise_cls(\"NameError\", \"uninitialized constant %s\")), &cst_%s)",
               lv->name, key, key);
    buf_puts(b, slot ? "" : ")");
    return;
  }
  if (lit >= 0) {
    emit_const_read_open(c, id, lv, b);
    emit_expr(c, lit, b);
    emit_const_read_close(c, id, lv, b);
    return;
  }
  buf_puts(b, slot ? "" : "(*");
  emit_const_read_open(c, id, lv, b);
  buf_printf(b, "&cst_%s", key);
  emit_const_read_close(c, id, lv, b);
  buf_puts(b, slot ? "" : ")");
}
/* native binding (Path B): map a spinel type spec to the C type at the ABI
   boundary. any -> the boxed value; string -> the runtime string; scalars
   pass by value. */
/* Kinds whose C representation is a struct passed BY VALUE (see c_type_name).
   A struct never implicitly converts to or from anything else in C, so a
   parameter and an argument that disagree here can never be the same call --
   unlike the numeric scalars, where int-into-float is an ordinary conversion. */
int ty_is_struct_valued(TyKind t) {
  /* a builtin kind's ty_traits row says (types.c); a user object's
     by-value class is asked of the class (comp_ty_value_obj) */
  const TyTraits *tr = ty_traits_of(t);
  return tr ? tr->struct_valued : 0;
}

const char *native_c_type(const char *spec) {
  if (!spec) return "void";
  if (sp_streq(spec, "any"))    return "sp_RbVal";
  if (sp_streq(spec, "ptr"))    return "void *";   /* raw pointer passthrough */
  if (sp_streq(spec, "string")) return "const char *";
  if (sp_streq(spec, "text"))   return "const char *";   /* write payload: the operand's #to_s */
  if (sp_streq(spec, "string?")) return "const char *";  /* nullable; call site wraps */
  if (sp_streq(spec, "nstring")) return "const char *";   /* NULL-able string, unboxed */
  if (sp_streq(spec, "cstring")) return "const char *";   /* borrowed C string; call site dups */
  if (sp_streq(spec, "cbinstr")) return "const char *";  /* borrowed C bytes; call site dups sp_ffi_bin_len of them */
  if (sp_streq(spec, "regexp")) return "mrb_regexp_pattern *";
  if (sp_streq(spec, "int"))    return "sp_int";
  if (sp_streq(spec, "float"))  return "double";
  /* sp_bool, NOT int: a package's C function returns sp_bool (_Bool, one
     byte), so prototyping it here as int is a mismatched declaration. The
     caller then reads a full register where the callee only wrote its low
     byte -- gcc happened to zero the rest, ubuntu clang did not, and
     StringIO.new("x").closed? answered true. */
  if (sp_streq(spec, "bool"))   return "sp_bool";
  if (sp_streq(spec, "nil") || sp_streq(spec, "void")) return "void";
  return "sp_RbVal";
}

const char *ffi_c_type(const char *spec) {
  const FfiSpecInfo *info = ffi_spec_lookup(spec);
  return info ? info->c_type : "void";
}

/* The C name an ffi_func's extern is declared and called under. The prototype
   is built from the spec types, which need not match a header that also
   declares the symbol (fopen's FILE * is our void *, strchr's char * our
   const char *), and C rejects two declarations of one name with different
   types. So the extern takes a private name per ffi_func and binds it to the
   real symbol with an asm label (SP_FFI_SYM in the emitted prologue): no
   header declaration, function-like macro or second module binding the same
   symbol under other specs can conflict with it. */
void ffi_extern_name(Compiler *c, int fi, Buf *out) {
  const FfiFunc *f = &c->ffi_funcs[fi];
  const char *sym = f->csym ? f->csym : f->name;
  if (!f->via_fp) { buf_printf(out, "sp_ffi_f%d_%s", fi, sym); return; }
  /* through the pointer the package's attach resolved (#11362), cast to the
     function type the specs declare */
  int ci = f->mod_cid;
  const char *rn = ci >= 0 ? class_ruby_name(c, ci) : NULL;
  buf_printf(out, "((%s (*)(", ffi_c_type(f->ret));
  for (int ai = 0; ai < f->nargs; ai++) buf_printf(out, "%s%s", ai ? ", " : "", ffi_c_type(f->args[ai]));
  buf_printf(out, "%s))sp_ffi_fp_live(", f->nargs ? "" : "void");
  ffi_fp_slot_name(c, fi, out);
  buf_printf(out, ", \"%s\", \"%s\"))", rn ? rn : f->mod, f->name);
}
/* The static pointer a via_fp entry calls through */
void ffi_fp_slot_name(Compiler *c, int fi, Buf *out) {
  const FfiFunc *f = &c->ffi_funcs[fi];
  buf_printf(out, "sp_ffi_fp%d_%s", fi, f->csym ? f->csym : f->name);
}

/* The C type of one ffi_callback argument, used to build the trampoline's own
   pointer type. A :ptr callback arg is `const void*` -- the near-universal shape
   of C comparator/visitor callbacks (qsort, bsearch, ...) -- so the generated
   trampoline's type matches the header's declaration exactly (no
   incompatible-function-pointer error). */
const char *ffi_cb_arg_ctype(const char *spec) {
  if (sp_streq(spec, "ptr")) return "const void *";
  return ffi_c_type(spec);
}
/* Write into `out` the C test for "local `en` currently holds nil", and answer
   1. Answers 0 when the slot has no nil representation: every value the type
   can hold is truthy, and its zero is indistinguishable from a real one, so
   `x ||= v` on it genuinely is a no-op.

   The pointer-shaped kinds are exactly the ones declare_local initialises to
   NULL, so a slot still holding NULL has never been assigned -- which is nil,
   not "already truthy". Reading it as truthy is what dropped the assignment in
   `text ||= [...].join(" ")` (#3388). */
/* The initial value of a local's slot: its type's zero, or the type's nil
   when a `||=` writes the local or a read can run before any write
   (#3388). */
const char *local_init_value(Compiler *c, LocalVar *lv) {
  /* an Integer or Float slot that holds its nil starts nil where a read can
     run before any write, its zero otherwise */
  if (slot_is_oint(lv)) {
    int unset = (lv->or_written || lv->maybe_unset) && !lv->is_param && !lv->is_block_param;
    return unset ? oint_nil(lv->type) : lv->type == TY_FLOAT ? "sp_ofloat_of(SP_FLT(0.0))" : "sp_oint_of(0)";
  }
  if ((lv->or_written || lv->maybe_unset) && !lv->is_param && !lv->is_block_param) {
    const char *nv = nil_value(lv->type);
    if (nv) return nv;
  }
  /* A value-type object is stored INLINE (sp_X, not sp_X *), so its zero is a
     zeroed struct. default_value answers the blanket "NULL" for every object
     type, which declares `sp_K lv_r = NULL;` -- an invalid initializer, and a
     C build that stops. declare_local has had this arm all along; the inlined
     path reached the shared helper instead. The shape that finds it is the
     resource idiom: `def self.open; r = new; begin; yield r; ensure; r.close;
     end; end` on a class small enough to be a value type. */
  if (comp_ty_value_obj(c, lv->type)) return "{0}";
  return lv->type == TY_RANGE ? "(sp_Range){0}" : default_value_from_compiler(c, lv->type);
}

static int emit_obj_upcast_open(Compiler *c, TyKind slot, TyKind from, Buf *b);
/* A value landing in a slot of type `slot`. An Integer or Float slot that
   also sees nil is a nullable scalar (ty_unify's nil join), an oint that
   holds its nil beside the value: a bare `nil`, or a nil-typed expression
   (a void call, an always-nil method), is spelled as the oint's nil, where
   emit_expr renders the numeric 0 that reads as a real value. Every other
   slot takes emit_expr, an object of a class below the slot's with the
   cast C needs spelled (emit_obj_upcast_open). */
void emit_expr_slot(Compiler *c, int node, TyKind slot, Buf *b) {
  if (node >= 0 && (ty_is_int_or_float(slot))) {
    const char *sent = oint_nil(slot);   /* a slot that takes nil is an sp_oint */
    if (nt_kind(c->nt, node) == NK_NilNode) { buf_puts(b, sent); return; }
    TyKind vt = repr_as_ty(c, node);
    if (ty_is_nil_or_void(vt)) {
      buf_puts(b, "({ (void)("); emit_expr_for_effect(c, node, b); buf_printf(b, "); %s; })", sent);
      return;
    }
  }
  /* (an Integer into a Bignum slot, the carrier of a block whose `next` answers one: `{ next 1 << 70 if c; 2 }`) */
  if (node >= 0 && slot == TY_BIGINT && repr_of(c, node).kind != RK_BOXED && repr_as_ty(c, node) == TY_INT) {
    buf_puts(b, "sp_bigint_new_int(");
    emit_int_expr(c, node, b);
    buf_puts(b, ")");
    return;
  }
  store_check(c, node, slot, "a value into a typed slot", b);
  int up = node >= 0 && repr_of(c, node).kind != RK_BOXED &&
           emit_obj_upcast_open(c, slot, repr_as_ty(c, node), b);
  emit_expr(c, node, b);
  if (up) buf_puts(b, "))");
}
/* A value written into a typed scalar slot -- an Integer or Float array's
   element, a typed accumulator -- from an expression the inference typed
   boxed: under --int-overflow=promote an arithmetic node whose operands are
   not constants is poly (it may promote), while the slot it lands in stays
   typed (a typed Array does not widen), so the value is converted at the
   sink; a Bignum that does not fit raises there. Any other expression is
   emitted as it is. `text` is the already-rendered expression. */
void emit_typed_sink_text(Compiler *c, int node, TyKind slot, const char *text, Buf *b) {
  Repr vr = repr_of(c, node);
  TyKind vt = vr.as_ty;
  if (vr.kind == RK_BOXED && poly_sink_unbox_fn(slot)) buf_printf(b, "%s(%s)", poly_sink_unbox_fn(slot), text);
  else if (vt == TY_BIGINT && slot == TY_INT) buf_printf(b, "sp_bigint_to_int(%s)", text);
  /* A block's value into a typed element (`fill { ... }`, a collect
     accumulator) is written as it is: where its class differs from the
     element's, the answer is the array widened by the inference, not a
     refusal here. The check reports it. */
  else {
    if (node >= 0 && slot != TY_UNKNOWN) store_check(c, node, slot, "a typed element sink", b);
    buf_puts(b, text);
  }
}
/* ---- The store check (--check-stores) ----

   Every value the emitter writes into a C slot -- a local, a temp, a field,
   an element, an argument, a return -- has a C type, and so does the slot.
   Where the two differ the store has to convert (box, unbox, a numeric
   conversion, a handle wrap), and each emitter decides that for itself. One
   that writes the value raw into a slot of another C type emits C that does
   not build, or, between two pointer types, reads one struct's memory as
   another's. --check-stores reports each such store at its Ruby line, with
   the two C types and the construct, and marks the spot in the C with a
   comment; it changes nothing else in the output. The stores report through
   store_check where they write the value as it is. */

/* The kind of the C value emit_expr renders for `node`: its inferred type --
   for a `yield`, the type at this call site, since the block spliced here
   answers its own (yield_site_type) -- except for the untyped nodes the
   emitter still renders in a definite C type. An empty `[]` with no element
   type is built as the method's array return kind, else as an Integer array
   (the ArrayNode arm of emit_expr), and an empty `{}` as a String-keyed
   boxed-value hash (its HashNode arm). */
TyKind store_value_kind(Compiler *c, int node) {
  if (node < 0) return TY_UNKNOWN;
  TyKind t = yield_site_type(c, node);
  /* a parenthesized value, `case ({})`, is rendered as its one statement */
  if (t == TY_UNKNOWN && nt_kind(c->nt, node) == NK_ParenthesesNode) {
    int in = nt_paren_single(c->nt, node);
    if (in != node) return store_value_kind(c, in);
  }
  NodeKind k = nt_kind(c->nt, node);
  if (t == TY_UNKNOWN && (k == NK_ArrayNode || k == NK_HashNode)) {
    int n = 0;
    nt_arr(c->nt, node, "elements", &n);
    if (n == 0 && k == NK_HashNode) return TY_STR_POLY_HASH;
    if (n == 0) return ty_is_array(g_cg.fn.ret_type) && array_kind(g_cg.fn.ret_type) ? g_cg.fn.ret_type : TY_INT_ARRAY;
  }
  return t;
}

/* The C value class of a kind, whether a store fits as it is: repr.c
   (repr_store_class, repr_store_fits) */
#define store_class(c, t) repr_store_class((c), (t))
int store_fits(Compiler *c, TyKind from, TyKind to) { return repr_store_fits(c, from, to); }

/* Report the raw store of `node` (rendered as a `from` value) into a slot of
   kind `slot`, when it does not fit: once per node and site, on stderr at the
   node's Ruby line, and as a comment in `b` where the value is about to be
   written. A silent emittability probe's output is thrown away, so it
   reports nothing. */
static void store_check_kind(Compiler *c, int node, TyKind from, TyKind slot, const char *what, Buf *b) {
  if (!g_check_stores || g_unsup.probe || store_fits(c, from, slot)) return;
  /* a nil literal is 0 as it is written: NULL, false or a carrier slot's
     zero, which no C compiler rejects; only another nil value is reported */
  if (from == TY_NIL && node >= 0 && nt_kind(c->nt, node) == NK_NilNode &&
      (store_class(c, slot) == SC_PTR || store_class(c, slot) == SC_ARITH)) return;
  static int *seen = NULL;
  static const char **seen_what = NULL;
  static int nseen = 0, capseen = 0;
  for (int k = 0; k < nseen; k++)
    if (seen[k] == node && seen_what[k] == what) goto mark;
  if (nseen == capseen) {
    capseen = capseen ? capseen * 2 : 64;
    seen = sp_xrealloc(seen, sizeof *seen * (size_t)capseen);
    seen_what = sp_xrealloc(seen_what, sizeof *seen_what * (size_t)capseen);
  }
  seen[nseen] = node; seen_what[nseen] = what; nseen++;
  {
    Buf fb, tb;
    memset(&fb, 0, sizeof fb); memset(&tb, 0, sizeof tb);
    emit_ctype(c, from, &fb); emit_ctype(c, slot, &tb);
    int ln; const char *file = unsup_pos(c, node, &ln);
    const char *fk = ty_is_object(from) ? class_ruby_name(c, ty_object_class(from)) : ty_name(from);
    fprintf(stderr, "spinel: %s:%d: warning: store check: %s: %s value (%s, %s) written as it is into a slot of %s\n",
            file, ln, what, fk ? fk : "?", fb.p ? fb.p : "void", nt_type(c->nt, node), tb.p ? tb.p : "void");
    free(fb.p); free(tb.p);
  }
mark:
  if (b) buf_printf(b, "/* store check: %s */", what);
}

void store_check(Compiler *c, int node, TyKind slot, const char *what, Buf *b) {
  if (!g_check_stores) return;
  store_check_kind(c, node, store_value_kind(c, node), slot, what, b);
}

/* ---- emit_coerce: a value into a typed slot ----

   The one place a store whose value may not fit its slot converts it, or
   refuses the program. A value that fits (store_fits) is written as it is,
   so a store that was right already emits the C it did. Otherwise the
   conversion depends on what the slot is to Ruby:

   CO_HOLD     the slot holds the Ruby value itself -- a Complex component,
               a Rational's numerator, a receiver -- so only its C
               representation may change (an Integer widens into a
               Bignum slot), never its class or its value;
   CO_CONVERT  the slot is a conversion Ruby makes itself -- the Float
               operand of a Float method, a duration -- so the value
               converts as Ruby converts it: an Integer past 64 bits or a
               Rational to its nearest double, any value to its truthiness
               for a boolean flag.

   A store no conversion keeps right is refused at compile time, naming the
   construct (`what`), the class it was given and the slot's C type. That is
   the rule of #6179: what Spinel compiles works, or it is refused; it never
   emits C that does not build, or a store that reads the wrong value. */
/* --repr-check (R6): each store emit_coerce makes records its form
   (CoerceForm), compared with repr_coerce_form's prediction. A store
   emit_coerce_text makes for emit_coerce's last arm hands its form up; one
   it makes on its own is compared with repr_coerce_text_form's. */
static int rcc_depth;
static int rcc_text_form = -1;
static void rcc_note(Compiler *c, int node, TyKind from, int from_h, TyKind slot, int slot_h, int how, int form, int text) {
  if (!g_repr_check || form < 0) return;
  int want = text ? repr_text_conversion(c, node, repr_rendered(c, from, from_h), repr_rendered(c, slot, slot_h), how)
                  : repr_plan_store(c, node, repr_rendered(c, slot, slot_h), how, NULL);
  if (want == form) return;
  const char *nty = node >= 0 ? nt_type(c->nt, node) : NULL;
  fprintf(stderr, "repr-check: %s: node %d %s %s->%s: emitted %s, predicted %s\n",
          view_depth() > 0 ? "coerce-view" : "coerce-conflict", node, nty ? nty : "?",
          ty_name(text ? from : store_value_kind(c, node)), ty_name(slot),
          repr_coerce_form_name(form), repr_coerce_form_name(want));
}
#define RCC(form) rcc_note(c, node, TY_UNKNOWN, 0, slot, slot_h, how, (form), 0)
#define RCCT(form) do { if (g_repr_check) { rcc_text_form = (form); \
    if (rcc_depth == 0) rcc_note(c, node, from, from_h, slot, slot_h, how, (form), 1); } } while (0)

/* An object of a class below the slot's fits it (repr_store_fits), and C
   needs the cast spelled (emit_obj_upcast_prefix): opens `((sp_Base *)(`,
   which the caller closes with `))`. 0: no cast, nothing written. */
static int emit_obj_upcast_open(Compiler *c, TyKind slot, TyKind from, Buf *b) {
  Buf u; memset(&u, 0, sizeof u);
  emit_obj_upcast_prefix(c, slot, from, &u);
  if (!u.p) return 0;
  buf_printf(b, "(%s(", u.p);
  free(u.p);
  return 1;
}

void emit_text_conversion(Compiler *c, int node, Repr source, Repr dest, int how,
                        const char *text, const char *what, Buf *b) {
  TyKind from = source.as_ty, slot = dest.as_ty;
  int from_h = source.handle, slot_h = dest.handle;
  switch (repr_text_conversion(c, node, source, dest, how)) {
  case CF_STRBUF_HANDLE:
    buf_printf(b, "sp_strface_h_bytes(%s)", text);
    RCCT(CF_STRBUF_HANDLE); return;
  case CF_STR_BYTES:
    buf_printf(b, "sp_strbuf_read(%s)", text);
    RCCT(CF_STR_BYTES); return;
  case CF_FIT:
    { int up = emit_obj_upcast_open(c, slot, from, b);
      buf_puts(b, text);
      if (up) buf_puts(b, "))"); }
    RCCT(CF_FIT);
    return;
  case CF_BOX:
    emit_boxed_repr(c, source, text, b);
    RCCT(CF_BOX); return;
  case CF_NIL_SENT:
    /* A value with no C type of its own -- a call that answers nothing, a
       raise -- is evaluated for its effect, and the slot takes its nil */
    buf_printf(b, "((void)(%s), %s)", text, raise_tail_value_c(c, slot));
    RCCT(CF_NIL_SENT);
    return;
  case CF_INT2BIG:
    if (emit_bigint_lit(c, node, b)) { RCCT(CF_INT2BIG); return; }
    buf_printf(b, "sp_bigint_new_int(%s)", text);
    RCCT(CF_INT2BIG);
    return;
  case CF_EXC_UP:
    /* Every program exception subclass lays out sp_Exception as its leading
       common initial sequence (ivar-less classes are typedef sp_Exception). */
    buf_printf(b, "((sp_Exception *)(%s))", text);
    RCCT(CF_EXC_UP);
    return;
  case CF_HASH_WIDEN:
    /* A narrower Hash widened into a poly-valued or general Hash slot:
       preserve NULL (nil) and frozen/default state via the runtime converters. */
    if (slot == TY_STR_POLY_HASH && (from == TY_STR_STR_HASH || from == TY_STR_INT_HASH)) {
      int t = ++g_tmp;
      const char *ct = from == TY_STR_STR_HASH ? "sp_StrStrHash *" : "sp_StrIntHash *";
      const char *fn = from == TY_STR_STR_HASH ? "sp_StrPolyHash_from_str_str_hash"
                                               : "sp_StrPolyHash_from_str_int_hash";
      buf_printf(b, "({ %s _t%d = (%s); _t%d ? %s(_t%d) : NULL; })", ct, t, text, t, fn, t);
    }
    else {
      buf_puts(b, "sp_poly_as_poly_poly_hash(");
      emit_boxed_text(c, from, text, b);
      buf_puts(b, ")");
    }
    RCCT(CF_HASH_WIDEN);
    return;
  case CF_ARRAY_WIDEN: {
    /* A typed Array widened into a general PolyArray slot, preserving NULL (nil). */
    int t = ++g_tmp;
    const char *ct = from == TY_INT_ARRAY ? "sp_IntArray *"
                   : from == TY_FLOAT_ARRAY ? "sp_FloatArray *" : "sp_StrArray *";
    const char *fn = repr_array_widen_fn(from);
    buf_printf(b, "({ %s _t%d = (%s); _t%d ? %s(_t%d) : NULL; })", ct, t, text, t, fn, t);
    RCCT(CF_ARRAY_WIDEN);
    return;
  }
  case CF_CONVERT:
    /* a Bignum or a Rational operand a Float slot converts, as Ruby does */
    buf_printf(b, "%s(%s)", from == TY_BIGINT ? "sp_bigint_to_double" : "sp_rational_to_f", text);
    RCCT(CF_CONVERT);
    return;
  default:
    break;
  }
  char msg[512];
  Buf tb; memset(&tb, 0, sizeof tb);
  emit_ctype(c, slot, &tb);
  const char *cn = from == TY_BIGINT ? "an Integer past 64 bits"
                 : from == TY_RATIONAL ? "a Rational" : from == TY_COMPLEX ? "a Complex"
                 : from == TY_EXCEPTION ? "an Exception" : from == TY_POLY ? "a value of any class"
                 : from == TY_BOOL ? "true or false" : NULL;
  const char *rn = cn ? NULL : conv_cls_name_of(c, from);
  snprintf(msg, sizeof msg, "%s given %s%s, which no conversion keeps in its %s slot",
           what, rn ? "a " : "", cn ? cn : rn ? rn : "a value of another class",
           tb.p ? tb.p : "C");
  free(tb.p);
  unsupported_feature(c, node, msg);
}

void emit_coerce_text(Compiler *c, int node, TyKind from, TyKind slot, int how,
                      const char *text, const char *what, Buf *b) {
  emit_text_conversion(c, node, repr_rendered(c, from, 0), repr_rendered(c, slot, 0), how, text, what, b);
}

/* `node` written into a temp an emitter declared with String type `t` and face `handle`.
   Under the one String representation a String node's text can be either
   face whatever its type says (a literal is bytes, a handle slot's read is
   the handle), so the text goes through the face macro of the declared
   type; anything else is the node as it is. */
void emit_expr_into(Compiler *c, int node, Repr dest, Buf *b) {
  TyKind t = dest.as_ty;
  int handle = dest.handle;
  if (t == TY_STRING && !arg_ran_first(node, 0) && repr_native_call_handle(c, node)) {
    if (handle) emit_native_string_handle(c, node, b);
    else emit_str_expr(c, node, b);
    return;
  }
  if (t == TY_STRING && handle) { emit_strbuf_handle_of(c, node, b); return; }
  emit_expr(c, node, b);
}
void emit_expr_face(Compiler *c, int node, TyKind t, Buf *b) {
  emit_expr_into(c, node, repr_rendered(c, t, 0), b);
}

void emit_coerce_into(Compiler *c, int node, Repr dest, int how, const char *what, Buf *b) {
  TyKind slot = dest.as_ty;
  int slot_h = dest.handle;
  /* repr_plan_store decides the form (repr.c), in this order: a boolean
     flag's truthiness, an untyped empty container built at the slot's kind,
     a value that fits written as it is (store_fits first, as cheap as it
     was: the hot path), a boxed slot, an empty literal of another kind, a
     nil literal as the slot's nil, an Integer widened into a Bignum, a
     boxed value unboxed, and the conversions emit_text_conversion makes or
     refuses. */
  TyKind from = TY_UNKNOWN;
  /* a node bound to a plain hoisted temp of the slot's kind is that temp:
     a strict parameter's argument, its nil raised at the call already
     (emit_strict_args) */
  if (oint_kind(slot))
    for (int i = g_argov.n - 1; i >= 0; i--)
      if (g_argov.node[i] == node) {
        if (!(g_argov.flag[i] & ARGOV_OINT) && nt_kind(c->nt, node) == NK_NilNode) { emit_expr(c, node, b); return; }
        break;
      }
  if (oint_kind(slot) && node_may_be_nil(c, node)) refuse_nil_store(c, node, slot, what);
  int plan = repr_plan_store(c, node, dest, how, &from);
  switch (plan) {
  case CF_FIT: ;   /* (a declaration follows: C99 takes one after a statement, not after a label) */
    /* a constant defined nowhere is untyped, so it fits any slot, and lowers
       to its NameError raise with a Class value behind it: into a slot of
       another kind (`Version = Version_C` beside `Version = "1.0"`) it
       answers that slot's zero instead */
    /* ...and so is a read of a class variable no class on its lookup chain
       declares, which lowers to its NameError raise with a boxed nil behind
       it (emit_cvar_undeclared_raise): `@@ready = @@missing` into a bool
       slot did not compile */
    NodeKind fit_k = nt_kind(c->nt, node);
    int cvar_read = fit_k == NK_ClassVariableReadNode;
    if ((nt_kind_is_constant(fit_k) || cvar_read) &&
        repr_as_ty(c, node) == TY_UNKNOWN && !ty_is_untyped(slot) &&
        (cvar_read || slot != TY_CLASS)) {
      Buf t; memset(&t, 0, sizeof t);
      emit_expr(c, node, &t);
      const char *tx = t.p ? t.p : "";
      if (strncmp(past_open_parens(tx), "sp_raise_cls(", 13) == 0)
        buf_printf(b, "({ (void)%s; %s; })", tx, default_value_from_compiler(c, slot));
      else buf_puts(b, tx);
      free(t.p);
      RCC(CF_FIT);
      return;
    }
    /* a call whose receiver raises (`raise("...").first`) is untyped too, and
       its text is the raise with a boxed nil behind it: into a slot of
       another kind it answers that slot's zero, as a bare raise does (#9879).
       The unresolved-call gate's token is coerced here, not only by the
       statement writes before they call this: a value-position write
       (`f = @h = a.undefined_call`) reaches this arm with it. */
    Repr fit_r = repr_of(c, node);
    if (!ty_is_untyped(slot) &&
        (fit_r.as_ty == TY_UNKNOWN ||
         (fit_k == NK_CallNode && fit_r.kind == RK_BOXED))) {
      Buf t; memset(&t, 0, sizeof t);
      emit_expr(c, node, &t);
      const char *tx = t.p ? t.p : "";
      if (emitted_no_method(past_open_parens(tx))) emit_unresolved_coerced_text(c, node, slot, tx, b);
      else if (strncmp(tx, "((void)(", 8) == 0 && text_diverges(tx))
        buf_printf(b, "({ (void)%s; %s; })", tx, default_value_from_compiler(c, slot));
      else buf_puts(b, tx);
      free(t.p);
      RCC(CF_FIT);
      return;
    }
    { int up = emit_obj_upcast_open(c, slot, from, b);
      emit_expr(c, node, b);
      if (up) buf_puts(b, "))"); }
    RCC(CF_FIT);
    return;
  case CF_CONVERT:
    /* A boolean a builtin takes as a flag (`report_on_exception = v`) is the
       value's truthiness, whatever its class: nil and false are false, 0 and
       "" are true (emit_cond) */
    if (how == CO_CONVERT && slot == TY_BOOL) { emit_cond(c, node, b); RCC(CF_CONVERT); return; }
    break;
  case CF_EMPTY_LIT:
    /* An untyped empty container (a bare Array.new / Hash.new) is built at
       the slot's kind ahead of the fit, which an untyped value always
       passes: the bare `Array.new` went into a Float array slot as the
       general Array it renders as; an empty `[]` or `{}` of another kind
       than the slot's is built at the slot's */
    if (emit_empty_literal_as(c, node, slot, b)) { RCC(CF_EMPTY_LIT); return; }
    break;
  case CF_BOX:
    /* A boxed slot takes any value boxed, as it is */
    if (slot == TY_POLY) { emit_boxed(c, node, b); RCC(CF_BOX); return; }
    break;
  case CF_NIL_SENT:
    /* nil literal into a slot with a nil of its own: the slot's nil itself
       (an Integer or Float slot here refuses it) */
    if (from == TY_NIL && nt_kind(c->nt, node) == NK_NilNode) {
      if (oint_kind(slot)) refuse_nil_store(c, node, slot, what);
      buf_puts(b, raise_tail_value_c(c, slot)); RCC(CF_NIL_SENT); return;
    }
    break;
  case CF_INT2BIG:
    /* An Integer into a Bignum slot is the same Ruby value in the wide
       representation, its nil flag kept as nil (emit_bigint_operand) */
    emit_bigint_operand_ext(c, node, b); RCC(CF_INT2BIG); return;
  case CF_POLY_RHS:
    /* A boxed value into a typed slot is unboxed, as the plain writes unbox
       it: a scalar or a String through its conversion (emit_poly_rhs_coerced,
       nil kept as the slot's nil) */
    if (emit_poly_rhs_coerced(c, slot, node, b)) { RCC(CF_POLY_RHS); return; }
    break;
  case CF_CHECKED_UNBOX: {
    /* a container, an object or a Bignum through the checked unbox, which
       converts or raises for a value of another class rather than reading
       its memory, a Class from its boxed form, and a Time through its own
       (sp_poly_as_time_chk, #9381). Another struct-valued or handle slot
       has no checked unbox, and is refused below. */
    Buf vb; memset(&vb, 0, sizeof vb);
    emit_expr(c, node, &vb);
    if (slot == TY_TIME) buf_printf(b, "sp_poly_as_time_chk(%s)", vb.p ? vb.p : "sp_box_nil()");
    else emit_unbox_nilable_repr(c, dest, vb.p ? vb.p : "sp_box_nil()", b);
    free(vb.p);
    RCC(CF_CHECKED_UNBOX);
    return;
  }
  case CF_STRBUF_HANDLE:
    /* a String into a shared handle slot is the handle the
       value is (a variable that is one) or a fresh handle around it; a
       variable that is no handle is refused rather than copied
       (emit_strbuf_ivar_store) */
    emit_strbuf_ivar_store(c, node, b);
    RCC(CF_STRBUF_HANDLE);
    return;
  default:
    break;
  }
  Buf vb; memset(&vb, 0, sizeof vb);
  emit_expr(c, node, &vb);
  rcc_depth++;
  emit_text_conversion(c, node, repr_rendered(c, from, 0), dest, how, vb.p ? vb.p : "", what, b);
  rcc_depth--;
  free(vb.p);
  RCC(rcc_text_form);
}
void emit_coerce(Compiler *c, int node, TyKind slot, int how, const char *what, Buf *b) {
  emit_coerce_into(c, node, repr_rendered(c, slot, 0), how, what, b);
}

int local_nil_test(Compiler *c, LocalVar *lv, const char *ref, Buf *out) {
  if (!lv) return 0;
  TyKind t = lv->type;
  /* sp_int 0 and 0.0 are real values, so the slot only distinguishes nil when
     it is an oint declared nil -- which declare_local does exactly when
     a `||=` writes the local (or_written). */
  int nil_init = (lv->or_written || lv->maybe_unset) && !lv->is_param && !lv->is_block_param;
  /* ...or when some write leaves nil in it (`a = nil; a ||= 10`): the nil
     join keeps such a slot an Integer, and its nil is the oint's nil flag */
  if (lv->nullable_int) nil_init = 1;
  if (ty_is_int_or_float(t)) {
    if (!nil_init || !slot_is_oint(lv)) return 0;
    buf_printf(out, "%s.nil", ref);
    return 1;
  }
  /* any other builtin kind: its ty_traits row's nil_test_local (types.c),
     NULL for a value kind with no in-band nil (and for POLY, BOOL and
     SYMBOL, whose callers test their own sentinel before reaching here) */
  const TyTraits *tr = ty_traits_of(t);
  if (tr) {
    if (!tr->nil_test_local) return 0;
    ty_traits_render(tr->nil_test_local, ref, out);
    return 1;
  }
  /* a user object is a pointer whose nil is NULL, unless its class is a
     value type; an object array is a pointer too */
  if (comp_ty_value_obj(c, t)) return 0;
  if (is_scalar_ret(t)) { buf_printf(out, "!%s", ref); return 1; }
  return 0;
}
/* The dead value closing a `({ ...; sp_raise_cls(...); V; })` arm. The raise
   never returns, so V only has to type-check in the slot: an UNKNOWN result
   flows as poly (default_value's "0" would not assign to sp_RbVal), and a
   Range wants its brace form. */
const char *raise_tail_value(TyKind t) {
  /* a builtin kind's ty_traits row's zero_tail (types.c): its zero, and a
     boxed nil for an untyped value; a user object's zero otherwise */
  const TyTraits *tr = ty_traits_of(t);
  return tr ? tr->zero_tail : default_value(t);
}

/* Write a ty_traits rendering (types.h) with `expr` for $e and, for $t, the
   one fresh temp the form takes, numbered on its first use. */
void ty_traits_render(const char *cell, const char *expr, Buf *b) {
  int tb = 0;
  for (const char *p = cell; *p; p++) {
    if (p[0] == '$' && p[1] == 'e') { buf_puts(b, expr); p++; continue; }
    if (p[0] == '$' && p[1] == 't') { if (!tb) tb = ++g_tmp; buf_printf(b, "%d", tb); p++; continue; }
    buf_printf(b, "%c", *p);
  }
}

/* Compiler-aware form: a by-value object class's C representation is a bare
   struct, where default_value's NULL would be ill-typed C. */
/* The TypeError Array#* raises for a count that is neither a String (join)
   nor convertible to an Integer (repeat), or NULL when the argument's type
   may be either. */
const char *array_times_type_error(TyKind at) {
  if (at == TY_NIL) return "no implicit conversion from nil to integer";
  if (ty_is_array(at) || ty_is_obj_array(at)) return "no implicit conversion of Array into Integer";
  if (ty_is_hash(at)) return "no implicit conversion of Hash into Integer";
  if (at == TY_SYMBOL) return "no implicit conversion of Symbol into Integer";
  if (at == TY_RANGE || at == TY_FLOAT_RANGE || at == TY_STR_RANGE)
    return "no implicit conversion of Range into Integer";
  return NULL;
}

const char *raise_tail_value_c(Compiler *c, TyKind t) {
  /* a value-type object's zero is its struct's (default_value_from_compiler) */
  if (ty_is_object(t) && comp_ty_value_obj(c, t)) return default_value_from_compiler(c, t);
  return raise_tail_value(t);
}

const char *raise_tail_value_node(Compiler *c, int id) {
  Repr rp = repr_of(c, id);
  if (rp.kind == RK_BOXED) return "sp_box_nil()";
  if (oint_kind(rp.as_ty) && (rp.kind == RK_OPT || repr_opt_producer(c, id))) return oint_nil(rp.as_ty);
  return raise_tail_value_c(c, rp.as_ty);
}

/* The value a typed slot holds when Ruby's answer is nil: a declared but
   unassigned local, a `next` with no value, an if with no else, a case no
   arm matched, a bare return. For an Integer or a Float that is its oint's
   nil, since the nil join of ty_unify makes such a slot a nullable scalar
   that holds its nil beside the value; 0 read as a truthy number there
   (the String's NULL was its nil already). A counter an emitter starts at
   zero writes the literal. */
/* default_value, for a caller that holds the Compiler: a value-type object is
   a struct, so its nil slot is the zeroed struct, where a pointer object's is
   NULL. default_value itself cannot tell the two apart from the TyKind alone. */
const char *default_value_from_compiler(Compiler *c, TyKind t) {
  int cid = ty_is_object(t) ? ty_object_class(t) : -1;
  if (cid >= 0 && cid < c->nclasses && comp_ty_value_obj(c, t)) {
    /* rotate: one static buffer would make two of these in a single
       buf_printf read the same text, and nothing in the signature says so */
    static char buf[4][128];
    static int slot;
    char *out = buf[slot++ & 3];
    snprintf(out, sizeof buf[0], "(sp_%s){0}", c->classes[cid].c_name);
    return out;
  }
  return default_value(t);
}

const char *default_value(TyKind t) {
  /* a builtin kind's zero is its ty_traits row's (types.c); a Hash, a user
     object and an object array are pointers, NULL */
  const TyTraits *tr = ty_traits_of(t);
  if (tr) return tr->zero;
  return (ty_is_hash(t) || ty_is_object(t) || ty_is_obj_array(t)) ? "NULL" : "0";
}
/* An Integer node that can never hold nil, by its shape alone: no
   analysis is trusted (the nil analysis misses some sources, and the nil
   tests the emitters used to make unconditionally were what hid
   that). A literal; the result of an arithmetic or bitwise operator, which
   raises on a nil operand and otherwise answers a number; a local whose every
   write is one of those. Printing it, testing it for nil or truthiness,
   converting it or asking it a predicate then needs no nil test:
   a plain Integer that equals INTPTR_MIN is that number (-2**63 in wrap mode,
   a bitboard's top square), not nil (#7612). A parameter, a return, an ivar,
   an element or any other source keeps the tests. Under
   --int-overflow=promote every Integer read is asked (repr_nil_scalar). */
static const char *const plain_int_ops[] = {
  "+", "-", "*", "/", "%", "&", "|", "^", "<<", ">>", NULL
};
static int plain_int_op(Compiler *c, int id, const char *nm) {
  for (int i = 0; plain_int_ops[i]; i++)
    if (!strcmp(nm, plain_int_ops[i])) {
      /* a program that reopens Integer with the operator owns its answer */
      int ci = comp_core_class(c, CORE_INTEGER);
      return ci < 0 || !cplan_has_method(c, id, ci, nm, 0);
    }
  return 0;
}
static int plain_expr_vp_special(VoWalk *w, const VpLeaf *leaf, int depth, void *ud) {
  (void)w; (void)leaf; (void)depth; (void)ud;
  return 0; /* VPK_NIL (missing else / empty branch) or VPK_GAVE_UP -> may be nil */
}

static int plain_local_walk(VoWalk *w, Compiler *c, Scope *s, const char *name, int depth) {
  LocalVar *lv = s && name ? scope_local(s, name) : NULL;
  if (!lv || lv->type != TY_INT || lv->is_param || lv->is_block_param || lv->rbs_seeded ||
      lv->nullable_int || lv->box_nullable || lv->maybe_unset || lv->or_written || lv->is_cell || g_promote_mode)
    return 0;
  if (lv->plain_int == 2) return 1;
  if (lv->plain_int == 3) return 0;
  int si = (lv->owner >= 0 && lv->owner < c->nscopes) ? lv->owner : (int)(s - c->scopes);
  VoMemo *m = vo_walk_memo(w);
  VoFrame fr;
  VoProbe pr = vo_pred_enter(m, vo_key_local(si, name), depth, &fr);
  if (pr != VOR_EXPLORE) return (int)pr;
  const NodeTable *nt = c->nt;
  int ok = 1, saw = 0;
  for (int wi = comp_lvw_first_sc(c, si, name); wi >= 0 && ok; wi = comp_lvw_next_sc(c, wi)) {
    const char *wn = nt_str(nt, wi, "name");
    if (!wn || !sp_streq(wn, name)) continue;
    Scope *ws = comp_scope_of(c, wi);
    if (!ws || scope_local(ws, wn) != lv) continue;
    saw = 1;
    NodeKind k = nt_kind(nt, wi);
    if (k == NK_LocalVariableWriteNode) {
      int val = nt_ref(nt, wi, "value");
      ok = val >= 0 && vo_walk_node(w, val, depth + 1);
    } else if (k == NK_LocalVariableOperatorWriteNode) {
      const char *op = nt_str(nt, wi, "binary_operator");
      ok = op && plain_int_op(c, wi, op) && repr_as_ty(c, wi) == TY_INT;
    } else {
      ok = 0;
    }
  }
  int r = vo_pred_leave(m, &fr, ok && saw);
  /* Persist only proven complete (non-capped, non-cycle-tainted) answers so
     SCC-internal or depth-capped probes cannot poison later queries. */
  unsigned char st = m->entries[fr.slot].state;
  if (st == VOS_TRUE_COMPLETE) lv->plain_int = 2;
  else if (st == VOS_FALSE_COMPLETE) lv->plain_int = 3;
  return r;
}

static VoAction plain_expr_node(VoWalk *w, int n, int depth, void *ud) {
  Compiler *c = ud;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_ParenthesesNode) {
    int inner = nt_paren_single(nt, n);
    if (inner != n) return (inner >= 0 && vo_walk_node(w, inner, depth)) ? VO_STOP_1 : VO_STOP_0;
  }
  if (repr_as_ty(c, n) != TY_INT) return VO_STOP_0;
  switch (k) {
  case NK_IntegerNode:
    return VO_STOP_1;
  case NK_LocalVariableReadNode: {
    const char *nm = nt_str(nt, n, "name");
    Scope *s = nm ? comp_scope_of(c, n) : NULL;
    return plain_local_walk(w, c, s, nm, depth) ? VO_STOP_1 : VO_STOP_0;
  }
  case NK_LocalVariableWriteNode: {
    int val = nt_ref(nt, n, "value");
    return (val >= 0 && vo_walk_node(w, val, depth + 1)) ? VO_STOP_1 : VO_STOP_0;
  }
  /* VP joins: plain when the join itself has TY_INT repr, every value position
     is a plain INT, and no branch implicitly yields nil (plain_expr_vp_special). */
  case NK_ParenthesesNode: case NK_StatementsNode: case NK_ElseNode:
  case NK_IfNode: case NK_UnlessNode: case NK_CaseNode: case NK_CaseMatchNode:
  case NK_BeginNode: case NK_RescueModifierNode: case NK_AndNode: case NK_OrNode:
    return VO_CONT;
  case NK_CallNode: {
    const char *nm = nt_str(nt, n, "name");
    int recv = nt_ref(nt, n, "receiver");
    /* An Integer sum either returns a number or raises, even at INTPTR_MIN. */
    if (nm && recv >= 0 && is_sum_name(nm) && ty_is_array(repr_as_ty(c, recv)) &&
        !nt_safe_nav(nt, n) && cplan_user(c, n).dispatch == CP_NONE) return VO_STOP_1;
    if (!nm || recv < 0 || nt_ref(nt, n, "block") >= 0) return VO_STOP_0;
    if (nt_safe_nav(nt, n)) return VO_STOP_0;   /* nil&.+(1) is nil */
    int argc; const int *argv = nt_call_args(nt, n, &argc);
    /* a collection's or String's size: a count, never nil (unless the program
       reopens the class with its own) */
    if (argc == 0 && (!strcmp(nm, "size") || !strcmp(nm, "length") || !strcmp(nm, "bytesize"))) {
      TyKind rk = repr_as_ty(c, recv);
      const char *cn = rk == TY_STRING ? "String" : ty_is_array(rk) ? "Array" : ty_is_hash(rk) ? "Hash" : NULL;
      if (!cn) return VO_STOP_0;
      int ci = comp_builtin_class_named(c, cn);
      return (ci < 0 || !cplan_has_method(c, n, ci, nm, 0)) ? VO_STOP_1 : VO_STOP_0;
    }
    if (repr_as_ty(c, recv) != TY_INT) return VO_STOP_0;
    if (argc == 0 && (!strcmp(nm, "~") || !strcmp(nm, "-@") || !strcmp(nm, "+@"))) {
      int ci = comp_core_class(c, CORE_INTEGER);
      if (ci >= 0 && cplan_has_method(c, n, ci, nm, 0)) return VO_STOP_0;
      /* ~ of any word is a number; + and - hand a nil operand's word on
         (+nil raises in CRuby, and in a C int is the identity), so they
         are plain when their operand is */
      return (!strcmp(nm, "~") || vo_walk_node(w, recv, depth + 1)) ? VO_STOP_1 : VO_STOP_0;
    }
    /* an Integer's own conversion and neighbours: to_i / to_int hand the word
       on (plain when the receiver is); abs, succ and pred compute a number */
    if (argc == 0 && (!strcmp(nm, "to_i") || !strcmp(nm, "to_int") || !strcmp(nm, "abs") ||
                      !strcmp(nm, "succ") || !strcmp(nm, "pred"))) {
      int ci = comp_core_class(c, CORE_INTEGER);
      if (ci >= 0 && cplan_has_method(c, n, ci, nm, 0)) return VO_STOP_0;
      return (nm[0] == 't' ? vo_walk_node(w, recv, depth + 1) : 1) ? VO_STOP_1 : VO_STOP_0;
    }
    return (plain_int_op(c, n, nm) && argc == 1 && repr_as_ty(c, argv[0]) == TY_INT) ? VO_STOP_1 : VO_STOP_0;
  }
  default:
    return VO_STOP_0;
  }
}

int int_value_plain(Compiler *c, int node) {
  if (g_promote_mode || node < 0) return 0;
  if (nt_kind(c->nt, node) == NK_IntegerNode) return repr_as_ty(c, node) == TY_INT;
  VoConfig cfg = {
    .flags = VO_FOLLOW_VP | VO_VP_AND_LEFT,
    .max_depth = 12,
    .is_pred = 1,
    .absorb = 0,
    .capped_val = 0,
    .cycle_val = 1,
    .on_node = plain_expr_node,
    .on_vp_special = plain_expr_vp_special
  };
  return vo_walk_run(c, &cfg, node, c);
}
/* Ruby truthiness of a slot `ref` of type `t`, as a C condition: the scalar
   kinds hold nil in a form C does not read as false (an Integer or Float
   oint's nil flag, a Symbol's (sp_sym)-1). */
void emit_slot_truthy(TyKind t, const char *ref, Buf *b) {
  switch (t) {
  /* an Integer or Float `ref` is its sp_oint (emit_sentinel_bind) */
  case TY_INT: case TY_FLOAT: buf_printf(b, "(!(%s).nil)", ref); break;
  case TY_SYMBOL: buf_printf(b, "(%s != (sp_sym)-1)", ref); break;
  case TY_POLY:   buf_printf(b, "(sp_poly_truthy(%s))", ref); break;
  default:        buf_printf(b, "(%s)", ref); break;
  }
}
/* Hold a nullable Integer or Float operand in a fresh temp -- `sp_oint _tN =
   <node>; ` -- so a read that has to ask for its nil (emit_slot_truthy)
   evaluates it once. `ref` receives the temp's name; the caller opens and
   closes the block or statement expression around it. */
void emit_sentinel_bind(Compiler *c, TyKind t, int node, char *ref, size_t cap, Buf *b) {
  snprintf(ref, cap, "_t%d", ++g_tmp);
  if (oint_kind(t)) { buf_printf(b, "%s %s = ", oint_ctype(t), ref); emit_oint_expr(c, node, t, b); }
  else { emit_ctype(c, t, b); buf_printf(b, " %s = ", ref); emit_expr(c, node, b); }
  buf_puts(b, "; ");
}
/* The box for an element an Integer or Float array hands to a poly container
   (a zip or product row, a splat into a mixed literal or a rest parameter, a
   lazy stream): sp_box_int_nf / sp_box_float_nf, whose first argument is the
   array's nilbits, read once ahead of the loop by the caller. Where an
   element's nil bit is set it boxes as the nil it is; an array a computed
   index wrote past the end holds one analyze cannot see, so the static mark
   no longer decides. */
/* The store an Integer or Float array (`k`, "Int" / "Float") takes the value
   `node` with: "_nilable" where a nil can land -- a literal nil, a boxed
   value (whose nil converts to the element's nil bit), an element a builtin
   copies, or a value with an oint form -- so the store takes an sp_oint and
   keeps the array's nil bitmap in step; "" for everything else, a plain
   value that is never nil. Any other kind of array has no flag. */
const char *nil_store_sfx(Compiler *c, const char *k, int node) {
  if (!k || (!sp_streq(k, "Int") && !sp_streq(k, "Float"))) return "";
  if (node == NIL_STORE_BOXED) return "_nilable";   /* a boxed element, converted */
  if (node < 0) return "";
  Repr r = repr_of(c, node);
  TyKind t = r.as_ty;
  if (t == TY_NIL || r.kind == RK_BOXED || t == TY_UNKNOWN) return "_nilable";
  if (!ty_is_int_or_float(t)) return "";
  /* a value with an oint form stores with its nil (the _nilable store takes
     an sp_oint: emit_elem_store_value) */
  return repr_has_opt(c, node) ? "_nilable" : "";
}
/* The value node `node` stored into an Integer / Float array (kind k) as
   the store nil_store_sfx picked takes it: an sp_oint for the `_nilable`
   store, the plain element otherwise. */
void emit_elem_store_value(Compiler *c, const char *k, int node, Buf *b) {
  TyKind et = sp_streq(k, "Float") ? TY_FLOAT : TY_INT;
  /* a boxed value is checked against the element's kind: nil is the kind's
     nil, anything else foreign is refused (sp_poly_elem_i / _f, #4481) */
  Repr sr = node >= 0 ? repr_of(c, node) : (Repr){0};
  if (node >= 0 && sr.kind == RK_BOXED) {
    buf_puts(b, et == TY_FLOAT ? "sp_poly_elem_f(" : "sp_poly_elem_i("); emit_boxed(c, node, b); buf_puts(b, ")");
    return;
  }
  if (nil_store_sfx(c, k, node)[0]) emit_oint_expr(c, node, et, b);
  else emit_coerce(c, node, et, CO_HOLD, "an Array element", b);
}
/* An array literal of Integers or Floats none of which can be nil at run
   time (no splat, no element nil_store_sfx would flag): it is born without
   may_nil, so a copy of it (`[0] * 8192`) has nothing to hand on. */
int typed_array_lit_flag_free(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (node >= 0) node = nt_paren_single(c->nt, node);
  if (node < 0 || nt_kind(nt, node) != NK_ArrayNode) return 0;
  int en = 0; const int *els = nt_arr(nt, node, "elements", &en);
  for (int k = 0; els && k < en; k++) {
    TyKind t = repr_as_ty(c, els[k]);
    if (nt_kind(nt, els[k]) == NK_SplatNode || (!ty_is_int_or_float(t)) || *nil_store_sfx(c, "Int", els[k]))
      return 0;
  }
  return 1;
}
/* A node in one of the Ruby builtins (builtins/enumerable.rb: take_while,
   partition, flat_map, ...). They copy their receiver's elements one by one,
   and an element read is typed as a number even where the receiver holds nil
   (a gap a computed index wrote past the end), so their stores take the
   flag-setting form and their boxes the _or_nil one, whatever the element. */
/* An explicit receiver that does not define a Kernel private method (or
   the program's alias of one every object has) gets
   "private method 'select' called for ...", not "undefined method". Answers
   the format's head, with the name and `for` in place. */
const char *nomethod_head(const char *name) {
  return kernel_private_method(name) || kernel_fn_alias_name(name) ? "private method '%s' called for"
                                                                   : "undefined method '%s' for";
}
int enum_builtin_node(Compiler *c, int node) {
  Scope *s = node >= 0 ? comp_scope_of(c, node) : NULL;
  return s && s->name && !strncmp(s->name, "__enum_", 7);
}
/* The walk of a builtin Enumerable definition's receiver (call `id` in a
   per-site copy, reporting `name`'s walk name), held in _t<t>: a String,
   Symbol, Integer or Float whose class defines that method at another
   count (String#partition takes one argument, Enumerable's none) is
   CRuby's ArgumentError for the count the call the copy serves passed,
   read off the instance arity table, where the walk raised NoMethodError.
   Tested only for a receiver that is no object, which the walk would
   reject anyway. */
void emit_walk_arity_raise(Compiler *c, int id, int recv, const char *name, int t, int indent, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *wn = enum_walk_name(c, id, recv, name);
  if (wn == name) return;
  Scope *s = comp_scope_of(c, id);
  int site = s && s->def_node >= 0 ? (int)nt_int(nt, s->def_node, "enum_site", -1) : -1;
  if (site < 0 || nt_kind(nt, site) != NK_CallNode) return;
  int a = nt_ref(nt, site, "arguments"), an = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
  /* the call rewritten onto the copy passes its receiver first */
  const char *sn = nt_str(nt, site, "name");
  if (sn && strncmp(sn, "__enum_", 7) == 0 && nt_ref(nt, site, "receiver") < 0) {
    if (an < 1) return;
    av++; an--;
  }
  if (nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK)) return;
  int has_blk = nt_ref(nt, site, "block") >= 0;
  const struct { const char *cls, *test; } kinds[] = {
    { "String", "sp_rbval_is_string(_t%d)" },
    { "Symbol", "_t%d.tag == SP_TAG_SYM" },
    { "Integer", "_t%d.tag == SP_TAG_INT || _t%d.tag == SP_TAG_BIGINT" },
    { "Float", "_t%d.tag == SP_TAG_FLT" },
  };
  Buf g; memset(&g, 0, sizeof g);
  for (size_t i = 0; i < sizeof kinds / sizeof kinds[0]; i++) {
    char exp[64];
    if (!builtin_arity_expected(kinds[i].cls, wn, has_blk, an, exp, sizeof exp)) continue;
    char test[160];
    snprintf(test, sizeof test, kinds[i].test, t, t);   /* a test names the temp once or twice */
    buf_printf(&g, " if (%s) sp_raise_cls(\"ArgumentError\", "
                   "\"wrong number of arguments (given %d, expected %s)\");", test, an, exp);
  }
  /* behind the walk's own rejection test, once per call before the loop:
     a receiver that walks (an object other than a String's handle) pays
     only that test */
  if (g.p) {
    emit_indent(b, indent);
    buf_printf(b, "if (SP_UNLIKELY(_t%d.tag != SP_TAG_OBJ || sp_rbval_is_string(_t%d))) {%s }\n", t, t, g.p);
  }
  free(g.p);
}
/* The C type of class `cid`'s instances. A `native_struct` carries the name
   its declaration gave -- which need not be derived from the Ruby class name
   (`native_struct "Store", "sp_X509_Store"`) -- and every other class is the
   `sp_<c_name>` struct the generator defines for it. Four rotating buffers so
   one format string can name two classes. */
const char *class_ctype(Compiler *c, int cid) {
  static char bufs[4][160];
  static int turn = 0;
  if (cid < 0 || cid >= c->nclasses) return "void";
  ClassInfo *ci = &c->classes[cid];
  if (ci->is_native_class && ci->c_struct) return ci->c_struct;
  char *out = bufs[turn++ & 3];
  snprintf(out, sizeof bufs[0], "sp_%s", ci->c_name ? ci->c_name : "");
  return out;
}
static void emit_named_ctype(Compiler *c, TyKind t, const char *name, Buf *b) {
  if (ty_is_object(t)) {
    int cid = ty_object_class(t);
    /* value-type classes are stored inline (sp_X); others are heap pointers */
    buf_printf(b, "%s %s", class_ctype(c, cid), c->classes[cid].is_value_type ? "" : "*");
  }
  else buf_puts(b, name ? name : "void");
}
void emit_repr_ctype(Compiler *c, Repr slot, Buf *b) {
  emit_named_ctype(c, slot.as_ty, c_repr_type_name(slot), b);
}
void emit_ctype(Compiler *c, TyKind t, Buf *b) {
  emit_named_ctype(c, t, c_bytes_type_name(t), b);
}
void emit_storage_ctype(Compiler *c, TyKind t, Buf *b) {
  emit_named_ctype(c, t, c_type_name(t), b);
}
/* The element stamp a pointer array is boxed with (#4486): the runtime's one
   cls_id for pointer arrays is type-erased, so the box carries what the
   elements are for the poly paths to read them back. */
/* The constructor of an empty pointer array of kind t */
const char *ptr_array_new_c(TyKind t) { return "sp_PtrArray_new()"; }
const char *ptr_array_stamp(Compiler *c, TyKind t) {
  static char buf[64];
  (void)c;
  if (t == TY_INT_ARRAY_ARRAY)   return "SP_PTR_ELEM_INT_ROWS, -1";
  if (t == TY_FLOAT_ARRAY_ARRAY) return "SP_PTR_ELEM_FLT_ROWS, -1";
  snprintf(buf, sizeof buf, "SP_PTR_ELEM_OBJ, %d", ty_obj_array_class(t));
  return buf;
}
/* comp_ntype through fold_seed_kind, which owns the rule (see types.c). */
TyKind fold_seed_ntype(Compiler *c, int node) {
  return fold_seed_kind(repr_as_ty(c, node), nt_type(c->nt, node));
}
/* sum(seed) through the boxed fold. The receiver is boxed into a ROOTED temp
   before the seed runs: a seed that allocates -- a Rational, a Bignum -- can
   collect a receiver array the same statement just built, and the fold then
   walked an empty one. Rooting also fixes the order, which is Ruby's: the
   receiver first, then the seed, each evaluated exactly once. Shared by the
   typed-array, Hash and poly-receiver call sites, which each had the hazard. */
void emit_poly_sum_seed(Compiler *c, int recv, int seed, Buf *b) {
  int tr = ++g_tmp, ts = ++g_tmp;
  buf_puts(b, "({ ");
  tr = hold_operand(c, recv, TY_POLY, 1, tr, 1, " ", b);
  if (seed >= 0) ts = hold_operand(c, seed, TY_POLY, 1, ts, 1, " ", b);
  else buf_printf(b, "sp_RbVal _t%d = sp_box_int(0); ", ts);
  buf_printf(b, "sp_poly_sum_seed(_t%d, _t%d); })", tr, ts);
}
/* A call that never hands back a value: a receiverless raise or fail, or a
   method the program defines whose every path raises, which the analyzer
   types void (`def version = raise NotImplementedError` in a base class no
   subclass overrides). Its value sits in a position that wants one --
   `"v#{m.version}"`, `m.version == v` -- only on paper: control leaves
   through the raise. TY_VOID
   alone does not say so, since a bare puts, print, p or warn is typed void
   too and does return (nil), so the call must reach a method whose return
   the analyzer settled as void. */
/* A call no class answers: untyped, on a boxed receiver (a nil a method
   returns, held in a local), on nil, or on another such call. Its boxed dispatch has
   no arm and raises NoMethodError, so its value is never read; emit_boxed
   emits it as the raise beside a nil (`a, b = lookup(n).pair`, `if
   account.work`, CRuby's NoMethodError for nil). */
int call_unanswered_boxed(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0 || nt_kind(nt, id) != NK_CallNode || repr_as_ty(c, id) != TY_UNKNOWN) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || nt_safe_nav(nt, id)) return 0;
  Repr rr = repr_of(c, recv);
  return rr.kind == RK_BOXED || rr.as_ty == TY_NIL || call_unanswered_boxed(c, recv);
}
/* Is mi's body exactly one statement, a call chain whose innermost receiver
   is a receiverless raise (`(raise "x").select { ... }.map { ... }`)? */
static int body_is_call_on_raise(Compiler *c, int mi) {
  const NodeTable *nt = c->nt;
  int body = c->scopes[mi].body;
  if (body < 0) return 0;
  /* nor one with a `return` anywhere, which may leave before the raise runs
     (`raise([1].each { return @x })`) */
  const Scope *s = &c->scopes[mi];
  for (int r = comp_ret_first(c, mi); r >= 0; r = comp_ret_next(c, r))
    if (nt_kind(c->nt, r) == NK_ReturnNode && comp_scope_of(c, r) == s) return 0;
  int n = body;
  if (nt_kind(nt, body) == NK_StatementsNode) {
    int cnt = 0;
    const int *stmts = nt_arr(nt, body, "body", &cnt);
    if (cnt != 1) return 0;
    n = stmts[0];
  }
  if (nt_kind(nt, n) != NK_CallNode || nt_ref(nt, n, "receiver") < 0) return 0;
  while (nt_kind(nt, n) == NK_CallNode) {
    int r = nt_ref(nt, n, "receiver");
    if (r < 0) {
      return cplan_kernel_raise(c, n, g_cg.self.ie_class_id, g_cg.self.emitting_class_id);
    }
    n = nt_paren_single(nt, r);
  }
  return 0;
}

/* Does a class below mi's own define `nm`, which a self call in mi's class may dispatch to? */
int overridden_below(Compiler *c, int id, int mi, const char *nm) {
  int owner = c->scopes[mi].class_id;
  if (owner < 0) return 0;
  for (int ci = 0; ci < c->nclasses; ci++) {
    if (ci == owner || !is_descendant(c, ci, owner)) continue;
    MethodLookup ml = { .def_class = -1 };
    int m = cplan_method_target(c, id, ci, nm, 0, &ml);
    if (m >= 0 && m != mi) return 1;
  }
  return 0;
}

int call_never_returns(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0 || nt_kind(nt, id) != NK_CallNode) return 0;
  int recv = nt_ref(nt, id, "receiver");
  /* a call on such a receiver never runs, whatever its own type
     (`m.version - 1 > 2`: the `-` raises before `>` is reached) */
  if (recv >= 0 && call_never_returns(c, recv)) return 1;
  const char *nm = nt_str(nt, id, "name");
  if (!nm) return 0;
  if (cplan_instance_lookup_closed(c, id)) return 1;
  /* nor an untyped self call to a method whose one statement is a call on a
     raise's value (`def engines = (raise "x").select { ... }`): the raise
     runs first, and the method never answers. Not one a subclass overrides
     (abstract_raise_override_return): dispatch may reach a body that
     returns. */
  if ((recv < 0 || nt_kind(nt, recv) == NK_SelfNode) && repr_as_ty(c, id) == TY_UNKNOWN) {
    int smi = comp_self_call_mi(c, id, nm);
    if (smi >= 0 && body_is_call_on_raise(c, smi) && !overridden_below(c, id, smi, nm)) return 1;
  }
  if (repr_as_ty(c, id) != TY_VOID) return 0;
  if (cplan_kernel_diverges(c, id, g_cg.self.ie_class_id, g_cg.self.emitting_class_id)) return 1;
  int mi = -1;
  if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) mi = comp_self_call_mi(c, id, nm);
  else {
    Repr rr = repr_of(c, recv);
    TyKind rt = rr.as_ty;
    if (ty_is_object(rt)) mi = cplan_method_target(c, id, ty_object_class(rt), nm, 0, NULL);
    else if (rr.kind == RK_BOXED) {
      /* a boxed receiver dispatches to whichever class defines the name;
         every one of them must raise (a builtin answering it would have
         given the call that builtin's type, not void) */
      int any = 0;
      for (int ci = 0; ci < c->nclasses; ci++) {
        MethodLookup ml = { .def_class = -1 };
        int m = cplan_method_target(c, id, ci, nm, 0, &ml);
        /* a method nothing reaches is no arm of the dispatch: the call's
           type left it out too (#10636) */
        if (m < 0 || ml.def_class != ci || !c->scopes[m].reachable) continue;
        if (c->scopes[m].ret != TY_VOID) return 0;
        any = 1;
      }
      return any;
    }
    else {
      CallPlan pl = cplan_user(c, id);
      if (pl.mi >= 0 && pl.dispatch == CP_DIRECT) mi = pl.mi;
    }
  }
  return mi >= 0 && c->scopes[mi].ret == TY_VOID;
}
/* An untyped call on a boxed receiver whose every arm is a method with no
   value (`[h, "x"][0].stop`, stop ending in a throw or an exit): the
   dispatch's text is its boxed nil, which a typed slot does not take */
int boxed_dispatch_no_value(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0 || nt_kind(nt, id) != NK_CallNode || repr_as_ty(c, id) != TY_UNKNOWN) return 0;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  /* (so has a self call dispatched to the subclasses' methods, every one
     with no value: `def run = area.tap { }` where only subclasses define
     area) */
  int self_recv = recv < 0 || nt_kind(nt, recv) == NK_SelfNode;
  if (!nm || nt_safe_nav(nt, id) || nt_ref(nt, id, "block") >= 0 ||
      (!self_recv && repr_of(c, recv).kind != RK_BOXED)) return 0;
  int any = 0;
  for (int ci = 0; ci < c->nclasses; ci++) {
    MethodLookup ml = { .def_class = -1 };
    int m = cplan_method_target(c, id, ci, nm, 0, &ml);
    if (m < 0 || ml.def_class != ci || !c->scopes[m].reachable) continue;
    if (c->scopes[m].yields || !method_is_void(&c->scopes[m])) return 0;
    any = 1;
  }
  return any;
}
/* The general Array a fresh typed Array becomes for a push or concat of
   another kind (an_push_widens_fresh), as an sp_PolyArray * expression: a
   copy of its elements that keeps its frozen flag (`s.split.freeze << 1`
   raises FrozenError, as CRuby does). */
void emit_fresh_lift_recv(Compiler *c, int recv, Buf *b) {
  int tv = ++g_tmp, tp = ++g_tmp;
  buf_puts(b, "({ "); emit_root_boxed_node(c, recv, tv, " ", b);
  buf_printf(b, "sp_PolyArray *_t%d = sp_poly_to_poly_array(_t%d); if (sp_poly_frozen(_t%d)) _t%d->frozen = 1; _t%d; })", tp, tv, tv, tp, tp);
}
void emit_array_frozen_checked(Compiler *c, int recv, TyKind rt, Buf *b) {
  const char *cls = array_frozen_cls(rt);
  if (!cls) { emit_expr(c, recv, b); return; }
  int t = ++g_tmp;
  buf_puts(b, "({ "); emit_ctype(c, rt, b); buf_printf(b, " _t%d = ", t);
  emit_expr(c, recv, b);
  buf_printf(b, "; if (_t%d && _t%d->frozen) sp_raise_frozen_array_at(_t%d, %s); _t%d; })",
             t, t, t, cls, t);
}
void emit_index_after_frozen(Compiler *c, int arg, int t, TyKind rt, int always, Buf *b) {
  int plain = !poly_index_converts(c, arg);
  if ((plain && !always) || !array_frozen_cls(rt)) { emit_int_expr(c, arg, b); return; }
  int tv = ++g_tmp;
  buf_printf(b, "({ %s _t%d = ", plain ? "sp_int" : "sp_RbVal", tv);
  if (plain) emit_int_expr(c, arg, b); else emit_boxed(c, arg, b);
  buf_printf(b, "; if (_t%d && _t%d->frozen) sp_raise_frozen_array_at(_t%d, %s); ",
             t, t, t, array_frozen_cls(rt));
  buf_printf(b, plain ? "_t%d; })" : "sp_poly_arg_int_chk(_t%d); })", tv);
}
void emit_c_escaped_n(Buf *b, const char *s, size_t len) {
  for (size_t i = 0; i < len; i++) {
    unsigned char ch = (unsigned char)s[i];
    if (ch == '\\' || ch == '"') buf_printf(b, "\\%c", ch);
    else if (ch == '\n') buf_puts(b, "\\n");
    else if (ch == '\t') buf_puts(b, "\\t");
    else if (ch == '\r') buf_puts(b, "\\r");
    else if (ch >= 0x20 && ch < 0x7f) buf_printf(b, "%c", ch);
    else buf_printf(b, "\\%03o", ch);
  }
}
void emit_c_escaped(Buf *b, const char *s) {
  if (s) emit_c_escaped_n(b, s, strlen(s));
}
/* b's text as a name kept for the compile, one copy per distinct text */
static const char *buf_keep(Buf *b) {
  const char *kept = sp_name_keep(b->p);
  free(b->p);
  return kept;
}
/* A name written into a printf'd literal, `"\"%s\""`: a method name from
   define_method or a Symbol passed to send may hold a quote or a backslash. */
const char *c_lit_text(const char *s) {
  if (!s) return s;
  const unsigned char *p = (const unsigned char *)s;
  while (*p && *p != '\\' && *p != '"' && *p >= 0x20 && *p < 0x7f) p++;
  if (!*p) return s;
  Buf b = {0};
  emit_c_escaped(&b, s);
  return buf_keep(&b);
}
/* The same for a name inside the format of a sp_sprintf the program runs:
   a `%` of the name (the method `%`, a name from define_method) is doubled,
   or the run read arguments that are not there. */
const char *c_fmt_text(const char *s) {
  if (!s || !strchr(s, '%')) return c_lit_text(s);
  Buf b = {0};
  for (const char *p = s; *p; p++) {
    if (*p == '%') buf_puts(&b, "%");
    emit_c_escaped_n(&b, p, 1);
  }
  return buf_keep(&b);
}
/* Marker byte before string-literal data: 0xff is an immutable rodata literal
   (frozen? false, value semantics); `frozen` -- set from the node's `fzl` flag
   when its file has `# frozen_string_literal: true` -- switches to 0xf1 so
   `frozen?` is true and mutation raises FrozenError. Synthesized strings
   (symbol names, ivar names, ...) go through emit_str_literal, which is never
   frozen: the pragma only affects literals written in the source. */
/* A frozen literal is one static object per distinct content, defined at
   file scope, so every occurrence of the same bytes is the same object: CRuby
   with frozen string literals gives `"x".equal?("x")` true, and a
   compare_by_identity Hash keyed by "x" in two methods has one entry.

   The 0xf1 marker promises a REAL sp_str_hdr immediately in front of the data
   (hash cache, mutation guards), so every frozen literal -- single or an
   adjacent-literal fold -- carries this header (#1749). `ascii7` says every
   byte is below 0x80, which is what lets the runtime index the literal by
   byte (sp_str_fixed_width wants the bit AND a known length, #4239); it is
   read off the escaped text, where a byte from 0x80 up is a `\2xx` or `\3xx`
   escape, so two spellings of the same bytes can never disagree on it.

   The pool keys definitions by escaped text. emit_c_escaped_n and the
   interpolation fold escape the same way. Only retained operands contribute
   to the definitions and runtime pool. */
typedef struct { char *esc; size_t esc_len, raw_len; unsigned hash; uint64_t str_hash; int ascii7, refs; char name[24]; } FzlLit;
static FzlLit *g_fzl;
static int g_fzl_n, g_fzl_cap;
static int *g_fzl_slot;            /* open addressing over g_fzl, -1 empty */
static int g_fzl_slots;

/* A literal is named by its content's hash (`_fzl_1a2b3c4d`), not by the
   order it was first met in: a literal added to one method then renames
   none in another. Two contents
   with one hash are told apart by `_<n>`, in the order they were met. */
static void fzl_name(FzlLit *f, int dup) {
  if (dup) snprintf(f->name, sizeof f->name, "%08x_%d", f->hash, dup);
  else snprintf(f->name, sizeof f->name, "%08x", f->hash);
}
static unsigned fzl_hash(const char *s, size_t n) { return sp_strnhash(s, (unsigned)n); }
static void fzl_rehash(void) {
  int ns = g_fzl_slots ? g_fzl_slots * 2 : 1024;
  free(g_fzl_slot);
  g_fzl_slot = sp_xmalloc(sizeof(int) * (size_t)ns);
  for (int i = 0; i < ns; i++) g_fzl_slot[i] = -1;
  g_fzl_slots = ns;
  for (int k = 0; k < g_fzl_n; k++) {
    int i = (int)(g_fzl[k].hash & (unsigned)(ns - 1));
    while (g_fzl_slot[i] >= 0) i = (i + 1) & (ns - 1);
    g_fzl_slot[i] = k;
  }
}
/* The runtime's String hash (sp_str_hash_n in lib/sp_str.h, which this must
   stay the same function as) and 7-bit ASCII flag over raw unescaped bytes
   directly (no reverse-decoding of C escape sequences). */
static uint64_t fzl_rd(const unsigned char *p, int k) {
  uint64_t w = 0;
  for (int i = k - 1; i >= 0; i--) w = w << 8 | p[i];
  return w;
}
uint64_t fzl_raw_hash(const char *raw, size_t n, int *ascii7) {
  const unsigned char *s = (const unsigned char *)raw;
  uint64_t h = 0xcbf29ce484222325ULL ^ (uint64_t)n, w;
#define FZL_STEP(w) (h = ((h << 5 | h >> 59) ^ (w)) * 0x517cc1b727220a95ULL)
  if (n >= 8) {
    for (size_t i = 0; i + 8 < n; i += 8) FZL_STEP(fzl_rd(s + i, 8));
    FZL_STEP(fzl_rd(s + n - 8, 8));
  } else if (n >= 4) {
    w = fzl_rd(s, 4) | fzl_rd(s + n - 4, 4) << 32;
    FZL_STEP(w);
  } else if (n) {
    w = (uint64_t)s[0] << 16 | (uint64_t)s[n >> 1] << 8 | s[n - 1];
    FZL_STEP(w);
  }
#undef FZL_STEP
  h ^= h >> 32; h *= 0x9e3779b97f4a7c15ULL; h ^= h >> 29;
  *ascii7 = 1;
  for (size_t i = 0; i < n; i++) if (s[i] >= 0x80) *ascii7 = 0;
  return h;
}
int fzl_intern(const char *esc, size_t esc_len, size_t raw_len, uint64_t str_hash, int ascii7) {
  if (!esc) esc = "";
  unsigned h = fzl_hash(esc, esc_len);
  if ((g_fzl_n + 1) * 2 > g_fzl_slots) fzl_rehash();
  int i = (int)(h & (unsigned)(g_fzl_slots - 1));
  for (; g_fzl_slot[i] >= 0; i = (i + 1) & (g_fzl_slots - 1)) {
    FzlLit *f = &g_fzl[g_fzl_slot[i]];
    if (f->hash == h && f->esc_len == esc_len && !memcmp(f->esc, esc, esc_len)) break;
  }
  int id = g_fzl_slot[i];
  if (id < 0) {
    /* another content with this hash, met before: this one's name gets a suffix */
    int dup = 0;
    for (int j = (int)(h & (unsigned)(g_fzl_slots - 1)); g_fzl_slot[j] >= 0; j = (j + 1) & (g_fzl_slots - 1))
      if (g_fzl[g_fzl_slot[j]].hash == h) dup++;
    SP_VEC_ENSURE(g_fzl, g_fzl_cap, g_fzl_n + 1, 256);
    id = g_fzl_n++;
    g_fzl[id].esc = sp_xmalloc(esc_len + 1);
    memcpy(g_fzl[id].esc, esc, esc_len);
    g_fzl[id].esc[esc_len] = 0;
    g_fzl[id].esc_len = esc_len; g_fzl[id].raw_len = raw_len; g_fzl[id].hash = h;
    g_fzl[id].str_hash = str_hash ? str_hash : 1;
    g_fzl[id].ascii7 = ascii7; g_fzl[id].refs = 0;
    fzl_name(&g_fzl[id], dup);
    g_fzl_slot[i] = id;
  }
  return id;
}
/* Interning only supplies identity and metadata. Record a use when we
   emit an operand. A declined trial removes its own uses, including a
   second reference to a literal that was live before the trial. */
static int *fzl_uses, fzl_nuses, fzl_cuses;
int fzl_mark(void) { return fzl_nuses; }
void fzl_unwind(int mark) {
  while (fzl_nuses > mark) g_fzl[fzl_uses[--fzl_nuses]].refs--;
}
void fzl_publish(int mark) {
  /* A file-scope body survives even if its enclosing arm is abandoned.
     Keep its counts and remove its uses from the enclosing undo log. */
  fzl_nuses = mark;
}
static const char *fzl_reference(int id) {
  SP_VEC_ENSURE(fzl_uses, fzl_cuses, fzl_nuses + 1, 256);
  fzl_uses[fzl_nuses++] = id;
  g_fzl[id].refs++;
  return g_fzl[id].name;
}
void emit_frozen_literal_bytes(Buf *b, int id) {
  buf_printf(b, "((char *)_fzl_%s.d)", fzl_reference(id));
}
void emit_frozen_literal_object(Buf *b, int id) {
  buf_printf(b, "(&_fzl_%s_o.s)", fzl_reference(id));
}
/* `sp_String_append_bin(sref, t)`, with a frozen literal's length and 7-bit
   bit written in as constants (sp_String_append_lit) */
void emit_str_append_text(Compiler *c, int source, Buf *b, const char *sref, const char *t) {
  /* A converted block result or a substitution need not have the
     literal's length. Always keep the operand's actual evaluation. */
  int id = source < 0 || arg_ran_first(source, 0) || arg_ran_first(nt_paren_single(c->nt, source), 0)
           ? -1 : frozen_literal_id(c, source);
  if (id >= 0) buf_printf(b, "sp_String_append_lit(%s, %s, %zu, %d)", sref, t, g_fzl[id].raw_len, g_fzl[id].ascii7);
  else buf_printf(b, "sp_String_append_bin(%s, %s)", sref, t);
}
/* --repr-check, with handles: a frozen literal built into a handle by a
   constructor that copies it. sp_String_new_shared answers the literal's own
   handle (sp_String_of_literal) and sp_String_new_unfrozen is the copy a
   `+"lit"` asks for; any other sp_String_new* taking the literal itself would
   make a new String per evaluation. Reported as a conflict, which the
   sharing verifier (tools/share_verify.rb) fails on. */
static int fzl_ctor_is(const char *s, size_t n, const char *name) {
  return strlen(name) == n && strncmp(s, name, n) == 0;
}
void repr_check_frozen_handles(const char *t) {
  static const char lit[] = "((char *)_fzl_";
  for (const char *p = t; p && (p = strstr(p, lit)); p += sizeof lit - 1) {
    if (p == t || p[-1] != '(') continue;
    const char *e = p - 1, *s = e;
    while (s > t && (isalnum((unsigned char)s[-1]) || s[-1] == '_')) s--;
    size_t n = (size_t)(e - s);
    if (strncmp(s, "sp_String_new", 13) != 0 || fzl_ctor_is(s, n, "sp_String_new_shared") ||
        fzl_ctor_is(s, n, "sp_String_new_unfrozen")) continue;
    const char *nm = p + sizeof lit - 1, *ne = nm;
    while (isxdigit((unsigned char)*ne) || *ne == '_') ne++;
    fprintf(stderr, "repr-check: conflict: frozen literal _fzl_%.*s is built into a new handle by %.*s\n",
            (int)(ne - nm), nm, (int)n, s);
  }
}
/* Emit live literals in first-encounter order and reset the pool.
   Each is one String object (sp_StringLiteral). The static handle `_fzl_N_o`
   links to itself. The header of the bytes `_fzl_N` links to the handle. Two
   statics, not one: bytes laid out right after their handle are what a
   handle with its payload inside its own object looks like
   (sp_fd_is_inline), which a literal is not. The bytes are const: what the
   runtime would cache in their header, the hash and the 7-bit bit, is
   written here, and nothing else writes a frozen String's header, so the C
   compiler may read them at compile time (a `putc "|"` is a putchar('|')). */
void fzl_emit_defs(Buf *out) {
  int nlit = 0;
  for (int k = 0; k < g_fzl_n; k++) {
    FzlLit *f = &g_fzl[k];
    if (!f->refs) continue;
    nlit++;
    buf_printf(out, "static sp_StringLiteral _fzl_%s_o;\n"
                    "static const struct { sp_str_hdr h; unsigned char m; char d[%zu]; } _fzl_%s = "
                    "{ { (sp_str_hdr *)((char *)&_fzl_%s_o.s + 1), %zu%s, %zu, 0x%llxULL }, 0xf1, \"%s\" };\n"
                    "static sp_StringLiteral _fzl_%s_o = SP_STRING_LITERAL_INIT(_fzl_%s_o, _fzl_%s.d, %zu);\n",
               f->name, f->raw_len + 1, f->name, f->name, f->raw_len + 1,
               f->ascii7 ? " | SP_STR_SIZE_ASCII7" : "",
               f->raw_len, (unsigned long long)f->str_hash, f->esc, f->name, f->name, f->name, f->raw_len);
  }
  /* Initialize the runtime's pending pool after the header, so literal
     presence does not change the precompiled header variant. */
  if (nlit) {
    buf_puts(out, "static const char *const sp_fzl_all[] = {");
    for (int k = 0; k < g_fzl_n; k++)
      if (g_fzl[k].refs) buf_printf(out, " _fzl_%s.d,", g_fzl[k].name);
    buf_puts(out, " NULL };\nstatic const char *const *sp_fzl_lits = sp_fzl_all;\n");
  }
  for (int k = 0; k < g_fzl_n; k++) free(g_fzl[k].esc);
  free(fzl_uses); fzl_uses = NULL; fzl_nuses = fzl_cuses = 0;
  free(g_fzl); g_fzl = NULL; g_fzl_n = g_fzl_cap = 0;
  free(g_fzl_slot); g_fzl_slot = NULL; g_fzl_slots = 0;
}
static int round_kw_elem(Compiler *c, const RoundKw *o, int e, int *is_splat, int *opaque) {
  const NodeTable *nt = c->nt;
  int n = 0;
  const int *els = nt_arr(nt, o->node, "elements", &n);
  if (e >= n) return -1;
  int key = nt_ref(nt, els[e], "key");
  NodeKind kk = nt_kind(nt, key);
  int kn_ok = (nt_is_str_or_sym_kind(kk));
  *is_splat = key < 0;
  *opaque = key >= 0 && !kn_ok;
  return nt_ref(nt, els[e], "value");
}

void round_kw_read(Compiler *c, int kwh, RoundKw *o) {
  const NodeTable *nt = c->nt;
  memset(o, 0, sizeof *o);
  o->node = kwh;
  o->half = -1;
  int n = 0;
  const int *els = nt_arr(nt, kwh, "elements", &n);
  char names[256]; names[0] = 0;
  for (int e = 0; e < n; e++) {
    int val = nt_ref(nt, els[e], "value");
    if (val < 0) continue;              /* nothing to evaluate and nothing to say */
    o->nelem = e + 1;
    int key = nt_ref(nt, els[e], "key");
    if (key < 0) { o->nsplat++; continue; }
    NodeKind kk = nt_kind(nt, key);
    const char *kn = (kk == NK_SymbolNode) ? nt_str(nt, key, "value") : NULL;
    if (kn && nt_str_is(nt, key, "value", "half")) { o->half = val; continue; }  /* a repeated key: the last wins */
    const char *ks = (!kn && kk == NK_StringNode) ? nt_str(nt, key, "content") : NULL;
    if (!kn && !ks) continue;           /* unreadable: claim nothing */
    char ki[sizeof names];
    kw_key_inspect_n(kn ? kn : ks, nt_str_len(nt, key, kn ? "value" : "content"), kn != NULL, ki, sizeof ki);
    size_t at = strlen(names);
    snprintf(names + at, sizeof names - at, "%s%s", o->nunknown ? ", " : "", ki);
    o->nunknown++;
  }
  if (n) o->nelem = n;
  if (o->nunknown)
    snprintf(o->unknown, sizeof o->unknown, "unknown keyword%s: %s",
             o->nunknown > 1 ? "s" : "", names);
}

/* Evaluate every keyword value for its side effects and say nothing else --
   the reject paths, where CRuby has still built the hash before deciding the
   call cannot be made. */
void emit_round_kw_effects(Compiler *c, const RoundKw *kw, Buf *b) {
  for (int e = 0; e < kw->nelem; e++) {
    int sp_, op_; int v = round_kw_elem(c, kw, e, &sp_, &op_);
    if (v < 0) continue;
    buf_puts(b, "(void)("); emit_boxed(c, v, b); buf_puts(b, "); ");
  }
}

/* Bind what CRuby evaluates before a `round`-family call decides anything --
   every keyword value, in source order -- then settle the tie-break mode and
   raise for an unknown keyword, which CRuby does only once the whole hash has
   been read. Emits into an already-open statement expression; answers the
   temp holding the mode, or -1 when the hash names none. */
int emit_round_kw_binds(Compiler *c, const RoundKw *kw, Buf *b) {
  int thalf = -1, has_splat = 0;
  int *kt = sp_xcalloc((size_t)kw->nelem + 1, sizeof *kt);
  for (int e = 0; e < kw->nelem; e++) {
    int is_splat, opaque; int v = round_kw_elem(c, kw, e, &is_splat, &opaque);
    int t = kt[e] = ++g_tmp;
    if (v < 0) { buf_printf(b, "sp_RbVal _t%d = sp_box_nil(); (void)_t%d; ", t, t); continue; }
    t = kt[e] = hold_operand(c, v, TY_POLY, 1, t, 1, " ", b);
    if (is_splat) has_splat = 1;
    else if (!opaque && v == kw->half) thalf = t;
  }
  if (kw->nunknown) {
    buf_puts(b, "sp_raise_cls(\"ArgumentError\", ");
    emit_str_literal(b, kw->unknown);
    buf_puts(b, "); ");
  }
  if (!has_splat) { free(kt); return thalf; }
  /* a `**` source is read in its place, so a `half:` on either side of it
     wins by being later, as it does in the hash the call really builds */
  int tm = ++g_tmp;
  emit_root_rbval(b, tm, NULL, " ");
  for (int e = 0; e < kw->nelem; e++) {
    int is_splat, opaque; int v = round_kw_elem(c, kw, e, &is_splat, &opaque);
    int t = kt[e];
    if (v < 0) continue;
    if (is_splat)
      buf_printf(b, "{ sp_RbVal _s%d = sp_round_half_kwsplat(_t%d);"
                    " if (_s%d.tag != SP_TAG_NIL) _t%d = _s%d; } ",
                 t, t, t, tm, t);
    else if (!opaque && v == kw->half)
      buf_printf(b, "_t%d = _t%d; ", tm, t);
  }
  free(kt);
  return tm;
}

int fzl_intern_raw(const char *content, size_t len) {
  Buf e = {0};
  if (len) emit_c_escaped_n(&e, content, len);
  int ascii7;
  uint64_t sh = fzl_raw_hash(content, len, &ascii7);
  int id = fzl_intern(e.p, e.len, len, sh, ascii7);
  free(e.p);
  return id;
}

void emit_str_literal_n(Buf *b, const char *content, size_t len, int frozen) {
  const char *mk = frozen ? "\\xf1" : "\\xff";
  /* A frozen literal must carry a REAL sp_str_hdr: the 0xf1 marker promises
     one immediately in front of the data (sp_str_hash caches the FNV hash
     through it, mutation guards and frozen? key off the marker). Baking the
     marker onto a bare rodata literal made that header read/write land in
     whatever rodata precedes the literal -- a garbage cached hash, so a
     Hash#[] with the literal key missed entries whose equal-content keys
     were built at runtime (#1749; ASAN: global-buffer-overflow). Emit a
     static header+marker+data object instead: the layout matches a heap
     string exactly (hdr | marker | bytes), the hash is in the header from
     the start, and next=NULL keeps it off the sweep list.
     Shared literal definitions use a tagged link to their String object
     (fzl_emit_defs). */
  if (frozen) {
    emit_frozen_literal_bytes(b, fzl_intern_raw(content ? content : "", content ? len : 0));
    return;
  }
  if (!content || len == 0) { buf_printf(b, "(&(\"%s\")[1])", mk); return; }
  /* A call-site frame can be a slice of a longer record. Only examine
     its bytes. Frozen literals, including binary ones, were interned above. */
  if (memchr(content, '\0', len)) {
    buf_puts(b, "sp_str_from_bytes(\"");
    emit_c_escaped_n(b, content, len);
    buf_printf(b, "\", %zu)", len);
    return;
  }
  buf_printf(b, "(&(\"%s\" \"", mk);
  emit_c_escaped_n(b, content, len);
  buf_puts(b, "\")[1])");
}
void emit_str_literal(Buf *b, const char *content) {
  if (!content) { buf_puts(b, "(&(\"\\xff\")[1])"); return; }
  emit_str_literal_n(b, content, strlen(content), 0);
}
/* Ruby-source string literal (a StringNode): unlike the internal-constant
   emitter above, each OCCURRENCE gets its own static array, so two textually
   equal literals are two distinct objects and `equal?` (pointer identity)
   answers like CRuby. The plain `("\xff" "abc")` form let the C compiler merge
   equal literals into one address, making `"abc".equal?("abc")` true. A
   re-evaluated occurrence (a literal in a loop) still yields one address --
   the frozen-string-literal semantics spinel's immutable strings already have.
   A frozen literal is one object per content (_fzl_N), and a NUL-containing
   one is built by sp_str_from_bytes. */
void emit_str_literal_src(Buf *b, const char *content, size_t len, int frozen) {
  static int g_slit_ctr = 0;
  if (frozen || (content && memchr(content, '\0', len))) {
    emit_str_literal_n(b, content, len, frozen);
    return;
  }
  int lid = g_slit_ctr++;
  buf_printf(b, "({ static const char _slit_%d[] = \"\\xff\" \"", lid);
  if (content && len) emit_c_escaped_n(b, content, len);
  buf_printf(b, "\"; &_slit_%d[1]; })", lid);
}
/* Emit a catch/throw tag expression; returns the tag KIND (0 = a Symbol,
   matched by name; 1 = an object, matched by pointer identity; 2 = a
   String, matched by its pointer; 3 = a shared String, matched by its
   handle). A String matches by identity, as equal? does: by content an
   equal copy met the original, where CRuby raises UncaughtThrowError. A
   literal is one object per content, as in CRuby. */
int emit_catch_tag(Compiler *c, int id, Buf *b) {
  NodeKind k = nt_kind(c->nt, id);
  if (k == NK_SymbolNode) { emit_str_literal(b, nt_str(c->nt, id, "value")); return 0; }
  Repr tr = repr_of(c, id);
  TyKind t = tr.as_ty;
  /* a parenthesised tag, `(o)` or `(f; o)`, is the tag its last statement
     is: a variable that holds the shared handle (an argumentless catch's
     own tag) is matched by the handle, after the statements before it
     ran. Read as a value the parentheses answer a copy, which matched
     nothing. */
  if (k == NK_ParenthesesNode && ty_is_string(t)) {
    int tail = -1;
    if (vp_one(c->nt, id, VPS_NONE | VP_PARENS_ONLY, &tail) == VP1_NODE && tail != id &&
        repr_var_read_kind(nt_kind(c->nt, tail)) && strbuf_slot_has(c, tail)) {
      if (nt_paren_single(c->nt, id) == tail) return emit_catch_tag(c, tail, b);
      Buf tb; memset(&tb, 0, sizeof tb);
      int tk = emit_catch_tag(c, tail, &tb);
      buf_puts(b, "((void)("); emit_expr_for_effect(c, id, b);
      buf_printf(b, "), %s)", tb.p ? tb.p : "NULL");
      free(tb.p);
      return tk;
    }
  }
  /* a variable holding the shared handle is that String, whichever face
     its read is typed as: a read of the handle hands out a copy */
  Buf href; memset(&href, 0, sizeof href);
  if ((ty_is_string(t)) && strbuf_slot_text(c, id, &href)) {
    buf_printf(b, "((const char *)(void *)%s)", href.p);
    free(href.p);
    return 3;
  }
  if (t == TY_STRING) {
    emit_expr(c, id, b);
    return 2;
  }
  if (t == TY_SYMBOL) {
    buf_puts(b, "sp_sym_to_s("); emit_expr(c, id, b); buf_puts(b, ")");
    return 0;
  }
  if (ty_is_object(t)) {
    /* a non-symbol object tag matches by identity: carry its pointer. An
       object that is nil (a NULL pointer) is the nil tag, so it meets a nil
       held in a boxed value */
    int tp = ++g_tmp;
    buf_printf(b, "({ const char *_t%d = (const char *)(void *)(", tp); emit_expr(c, id, b);
    buf_printf(b, "); _t%d ? _t%d : (const char *)&sp_catch_nil_tag; })", tp, tp);
    return 1;
  }
  if (tr.kind == RK_BOXED) {
    /* A boxed tag is whatever the value is: a Symbol or a String matches by
       name, an object by identity. The kind is the value's at run time, so
       the caller gets the sp_RbVal and -1, and asks sp_catch_tag_of for the
       tag and the kind together. Reading the payload as an object pointer
       made a Symbol element of an Array (`throw TAGS[1]`) a kind-1 tag whose
       pointer was the symbol's id, and it matched nothing (#4523). */
    emit_expr(c, id, b);
    return -1;
  }
  if (t == TY_INT) {
    /* an Integer tag: CRuby matches by identity, which for a Fixnum is value
       equality -- carry the value in the pointer slot and match by identity. */
    buf_puts(b, "(const char *)(intptr_t)("); emit_expr(c, id, b); buf_puts(b, ")");
    return 1;
  }
  /* nil, true and false are single objects in CRuby, so they match by
     identity: each is the address of its own marker. */
  if (t == TY_NIL) {
    buf_puts(b, "((void)("); emit_expr_for_effect(c, id, b); buf_puts(b, "), (const char *)&sp_catch_nil_tag)");
    return 1;
  }
  if (t == TY_BOOL) {
    buf_puts(b, "(("); emit_expr(c, id, b);
    buf_puts(b, ") ? (const char *)&sp_catch_true_tag : (const char *)&sp_catch_false_tag)");
    return 1;
  }
  /* A Float/Bignum tag would emit a non-pointer (or a struct) into the
     const char* tag slot -- invalid C. These are vanishingly rare as
     catch/throw tags; reject loudly rather than miscompile. */
  unsupported(c, id, "catch/throw with a Float or Bignum tag (use a Symbol, String, Integer, nil, boolean, or object tag)");
  return 0;
}
/* A key typed Bignum on an Integer-keyed table: the value may fit an sp_int
   (`2**64 - 2**64 + 5`), and CRuby's Integer is one class, so the lookup is
   decided at run time (sp_bigint_okey). */
int hash_bigint_key(Compiler *c, int key, TyKind kt) {
  return kt == TY_INT && repr_as_ty(c, key) == TY_BIGINT;
}
/* A key whose static kind can never be in a typed hash's table: a String
   or a user object looked up in an Integer-keyed Hash, a Float where
   1.eql?(1.0) is false, nil in any of them. Hash looks a key up by #hash and
   #eql? and converts nothing, so the lookup is a plain miss in CRuby, not a
   TypeError -- and not the raw pointer in the sp_int slot that stopped the C
   build ({1 => 2}.dig("a"), .fetch("a"), .except(obj)). The same kinds a
   poly key of another tag already misses on. A user object is a miss
   without asking whether its class defines #eql? and #hash: a typed table
   holds no objects, so nothing in it can be eql? to one. The by-value kinds
   (a Range, a Time, a Complex, a Rational...) are asked of their traits
   row: none is a String, a Symbol or an Integer, and Complex(1, 0).eql?(1)
   is false. */
/* a builtin value kept by its own handle (an exception, a Proc, a Time, a
   Thread...): never a key of a String, Symbol or Integer table */
static int hash_key_foreign_builtin(TyKind t) {
  switch (t) {
  case TY_RANGE: case TY_FLOAT_RANGE: case TY_STR_RANGE: case TY_TIME_RANGE: case TY_OBJ_RANGE:
  case TY_TIME: case TY_COMPLEX: case TY_RATIONAL: case TY_MATCHDATA: case TY_EXCEPTION:
  case TY_PROC: case TY_CURRY: case TY_FIBER: case TY_THREAD: case TY_QUEUE: case TY_MUTEX:
  case TY_CONDVAR: case TY_RANDOM: case TY_DIR: case TY_ADDRINFO: case TY_SOCKOPT: case TY_TMS:
  case TY_PROCESS_STATUS: case TY_OPENSTRUCT: case TY_METHOD: case TY_IO: case TY_ARGF:
  case TY_ENUMERATOR: case TY_CLASS:
    return 1;
  default:
    return 0;
  }
}

int hash_key_misses(Compiler *c, int key, TyKind kt) {
  TyKind actual = repr_as_ty(c, key);
  if (actual == TY_UNKNOWN) actual = store_value_kind(c, key);
  if (kt == TY_POLY || actual == kt || ty_is_untyped(actual)) return 0;
  if (hash_bigint_key(c, key, kt)) return 0;
  /* a String subclass instance is a String key */
  if (kt == TY_STRING && ty_is_object(actual) && comp_ary_is_str(c, ty_object_class(actual))) return 0;
  return actual == TY_NIL || actual == TY_BOOL || actual == TY_INT ||
         actual == TY_BIGINT || actual == TY_FLOAT || actual == TY_SYMBOL ||
         actual == TY_STRING || actual == TY_REGEX ||
         ty_is_struct_valued(actual) || ty_is_array(actual) || ty_is_hash(actual) ||
         ty_is_object(actual) || hash_key_foreign_builtin(actual);
}

/* a key the table's own key kind cannot carry to a block's parameter */
int hash_key_foreign(Compiler *c, int key, TyKind kt) {
  return hash_key_misses(c, key, kt) || hash_bigint_key(c, key, kt);
}

/* nil looked up in an Integer-keyed table as a stored key: never now. An
   Integer key that can be nil takes the _okey entry points, where nil is a
   key of its own, so no sp_int key stands for it. */
int hash_nil_key_stored(Compiler *c, int key, TyKind kt) {
  (void)c; (void)key; (void)kt;
  return 0;   /* an Integer key has no nil word any more (A5) */
}

/* An Integer-keyed table looked up with a key of another class
   (hash_key_misses): no sp_int names a key no entry has, so the lookup takes
   the table's _okey entry point with a nil sp_oint key, which matches no
   entry (the miss answers as each op does for a missing key). */
int hash_okey_miss(Compiler *c, int key, TyKind kt) {
  return kt == TY_INT && hash_key_misses(c, key, kt);
}
/* that key: evaluated for its effects, then the nil no entry matches */
static void emit_hash_okey(Compiler *c, int key, Buf *b) {
  buf_puts(b, "({ (void)("); emit_expr_for_effect(c, key, b); buf_puts(b, "); sp_oint_nil(); })");
}

/* ... and a key that may not be an Integer at run time -- a boxed one, or
   an Integer that can be nil -- takes the same entry points with a key
   that is nil where it matches no entry: a boxed key of another class, a
   nil key (CRuby looks nil up and misses; it is no TypeError) */
int hash_okey_form(Compiler *c, int key, TyKind kt) {
  if (kt != TY_INT) return 0;
  if (hash_key_foreign(c, key, kt)) return 1;
  Repr r = repr_of(c, key);
  if (r.kind == RK_BOXED) return 1;
  return r.opt_producer && r.as_ty == TY_INT;
}
/* a lookup site's three parts for such a key: the key temp's C type, the
   op's name suffix, and the key itself */
const char *hash_key_ctype(Compiler *c, int key, TyKind kt) {
  return hash_okey_form(c, key, kt) ? "sp_oint" : c_bytes_type_name(kt);
}
const char *hash_okey_sfx(Compiler *c, int key, TyKind kt) {
  return hash_okey_form(c, key, kt) ? "_okey" : "";
}
void emit_hash_key_o(Compiler *c, int key, TyKind kt, Buf *b) {
  if (!hash_okey_form(c, key, kt)) { emit_hash_key(c, key, kt, b); return; }
  if (hash_key_misses(c, key, kt)) { emit_hash_okey(c, key, b); return; }
  if (repr_of(c, key).kind == RK_BOXED) {
    buf_puts(b, "sp_poly_okey("); emit_boxed(c, key, b); buf_puts(b, ")");
    return;
  }
  if (hash_bigint_key(c, key, kt)) {
    buf_puts(b, "sp_bigint_okey("); emit_expr(c, key, b); buf_puts(b, ")");
    return;
  }
  emit_oint_expr(c, key, TY_INT, b);
}
/* An op-assign (`||=`, `&&=`, `op=`) on an Integer-keyed Hash with such a
   key: the key is held boxed. The read looks up the Integer it holds, so
   nil or a key of another class misses, as CRuby's lookup does. A store
   converts it as a plain store does (sp_poly_hkey_i), raising the typed
   Hash's TypeError for a key the hash was not widened to hold. */
int hash_opw_okey(Compiler *c, int key, TyKind rt) {
  return (rt == TY_INT_INT_HASH || rt == TY_INT_STR_HASH) && hash_okey_form(c, key, TY_INT);
}
/* that boxed key temp as the read's sp_oint key */
void emit_opw_okey_read(const char *t, Buf *b) {
  buf_printf(b, "sp_poly_okey(%s)", t);
}
/* Is block parameter lv, bound to an element of kind et, a slot the scope
   holds as an sp_String * handle over a String element? Then each element is
   bound into the slot, and no et-typed shadow declaration replaces it: the
   body's reads were settled against the handle. */
int elem_param_is_handle(Compiler *c, const LocalVar *lv, TyKind et) {
  return et == TY_STRING && repr_of_slot(c, lv).handle;
}
/* A variable name an ENV snapshot read takes (desugar_env_enum marks it,
   or its splat) raises CRuby's ArgumentError for an embedded NUL, as ENV[]
   does: the check's text around the name. */
const char *env_key_open(const NodeTable *nt, int n) { return nt_int(nt, n, "env_key", 0) ? "sp_env_chk(" : ""; }
const char *env_key_close(const NodeTable *nt, int n) { return nt_int(nt, n, "env_key", 0) ? ", 0)" : ""; }
static void emit_hash_key_value(Compiler *c, int key, TyKind kt, Buf *b);
void emit_hash_key(Compiler *c, int key, TyKind kt, Buf *b) {
  if (kt != TY_STRING) { emit_hash_key_value(c, key, kt, b); return; }
  buf_puts(b, env_key_open(c->nt, key));
  emit_hash_key_value(c, key, kt, b);
  buf_puts(b, env_key_close(c->nt, key));
}
static void emit_hash_key_value(Compiler *c, int key, TyKind kt, Buf *b) {
  int kboxed = repr_of(c, key).kind == RK_BOXED;
  if (hash_key_misses(c, key, kt) || (!kboxed && hash_bigint_key(c, key, kt))) {
    /* an Integer key no entry equals goes through the _okey entry points
       (hash_okey_miss), which each caller asks first: one that reaches here
       has none, and refuses at compile time rather than raise a TypeError
       CRuby would not */
    if (kt == TY_INT) {
      unsupported_feature(c, key, "a key of another class on an Integer-keyed Hash in this method");
      buf_puts(b, "0");
      return;
    }
    /* evaluate the key for its effects, then answer the value no key equals */
    buf_puts(b, "({ (void)(");
    emit_expr_for_effect(c, key, b);
    if (kt == TY_STRING)      buf_puts(b, "); (const char *)0; })");
    else                      buf_puts(b, "); (sp_sym)-1; })");
    return;
  }
  /* A Symbol key on a String-keyed hash used to coerce to its name, a
     leftover of an older Hash.new{} model (its hash is PolyPoly now): it
     made `h[:a]` find "a"'s entry and `h.delete(:a)` remove it (#4531).
     :a != "a", so it is a miss like any other kind mismatch above. */
  if (kboxed && kt != TY_POLY) {
    /* The union member is only valid when the tag agrees. A call site reached
       with a key of another kind -- the same method called with a String and
       with a Float -- read a Float's bits as a `const char *` and dereferenced
       them (#3810). A key of the wrong kind is simply not in the table, so
       answer a value no key can equal and let the lookup miss. */
    buf_puts(b, "({ sp_RbVal _hk = ");
    emit_boxed(c, key, b);
    /* A String box supplies a byte key. Other kinds miss. */
    if (kt == TY_STRING)      buf_puts(b, "; sp_rbval_string_bytes(_hk); })");
    else if (kt == TY_SYMBOL) buf_puts(b, "; _hk.tag == SP_TAG_SYM ? (sp_sym)_hk.v.i : (sp_sym)-1; })");
    else                      buf_puts(b, "; sp_poly_hkey_i(_hk); })");   /* another kind raises (A5) */
    return;
  }
  if (kt == TY_POLY && !kboxed) {
    /* PolyPolyHash key: box the typed value into sp_RbVal */
    emit_boxed(c, key, b);
    return;
  }
  /* Borrow the String's current bytes. The Hash owns any key it keeps. */
  TyKind at = repr_as_ty(c, key);
  if (kt == TY_STRING && ty_is_object(at) && comp_ary_is_str(c, ty_object_class(at))) emit_str_expr(c, key, b);
  else if (at == TY_UNKNOWN) {
    /* a call no method answers has no type of its own, and its raise is an sp_RbVal in C:
       kept for the raise, the key's own miss value after it */
    Buf raw; memset(&raw, 0, sizeof raw);
    emit_expr(c, key, &raw);
    const char *text = raw.p ? raw.p : "";
    const char *miss = kt == TY_STRING ? "(const char *)0" : kt == TY_SYMBOL ? "(sp_sym)-1" : "0";
    if (!coerce_const_raise(text, miss, b, key)) buf_puts(b, text);
    free(raw.p);
  }
  else emit_expr(c, key, b);
}
/* 1 when `kwh` is a keyword list made only of `**` spreads (`m(**a, **b)`).
   Such a list may be empty at run time, and an empty spread passes no
   argument at all (`m(1, **{})` is `m(1)`). */
int kwh_only_spreads(const NodeTable *nt, int kwh) {
  if (kwh < 0 || nt_kind(nt, kwh) != NK_KeywordHashNode) return 0;
  int en = 0; const int *el = nt_arr(nt, kwh, "elements", &en);
  if (en == 0) return 0;
  for (int e = 0; e < en; e++)
    if (nt_kind(nt, el[e]) != NK_AssocSplatNode) return 0;
  return 1;
}
/* Walk a String `<<` chain (`(s << a) << b`) down to its base, peeling
   parens. Stores in *chain an array (the caller's to free) of each link's
   argument, outermost first, of any length: a chain the walk stopped short
   of left its outer links nested one inside the next in the C, which a C
   compiler's parser refuses past a few hundred links (clang's stack check,
   #13877's neighbour). Stores the base node in *base. Returns the link
   count. */
int str_append_chain(Compiler *c, int recv, int **chain, int *base) {
  const NodeTable *nt = c->nt;
  int nchain = 0, cap = 0, cur = recv;
  *chain = NULL;
  for (;;) {
    cur = nt_paren_single(c->nt, cur);
    NodeKind ck = nt_kind(nt, cur);
    if (ck != NK_CallNode) break;
    const char *cnm = nt_str(nt, cur, "name");
    int crecv = nt_ref(nt, cur, "receiver");
    if (!cnm || !sp_streq(cnm, "<<") || crecv < 0 || repr_as_ty(c, crecv) != TY_STRING) break;
    int cac; const int *cav = nt_call_args(nt, cur, &cac);
    if (cac != 1) break;
    if (nchain == cap) { cap = cap ? cap * 2 : 64; *chain = (int *)sp_xrealloc(*chain, sizeof(int) * (size_t)cap); }
    (*chain)[nchain++] = cav[0];
    cur = crecv;
  }
  *base = cur;
  return nchain;
}

/* 1 when the receiver is a range whose begin endpoint is statically a Float
   -- directly a (possibly parenthesized) RangeNode or through a
   sole-assignment local. CRuby raises TypeError "can't iterate from Float"
   when enumerating such a range (an int begin with a float end iterates
   fine); the int-backed sp_Range would otherwise silently truncate. */
int range_float_begin(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  int rn = range_lit_node(c, recv);
  if (rn < 0) return 0;
  int lo = nt_ref(nt, rn, "left");
  return lo >= 0 && repr_as_ty(c, lo) == TY_FLOAT;
}
const char *int_arith_fn(const char *op) {
  if (sp_streq(op, "+"))  return "sp_int_add";
  if (sp_streq(op, "-"))  return "sp_int_sub";
  if (sp_streq(op, "*"))  return "sp_int_mul";
  if (sp_streq(op, "/"))  return "sp_idiv";
  if (sp_streq(op, "%"))  return "sp_imod";
  if (sp_streq(op, "**")) return "sp_int_pow";
  return NULL;
}
const char *bigint_arith_fn(const char *op) {
  if (sp_streq(op, "+"))  return "sp_bigint_add";
  if (sp_streq(op, "-"))  return "sp_bigint_sub";
  if (sp_streq(op, "*"))  return "sp_bigint_mul";
  if (sp_streq(op, "/"))  return "sp_bigint_div";
  if (sp_streq(op, "%"))  return "sp_bigint_mod";
  if (sp_streq(op, "&"))  return "sp_bigint_and";
  if (sp_streq(op, "|"))  return "sp_bigint_or";
  if (sp_streq(op, "^"))  return "sp_bigint_xor";
  return NULL;
}
/* True if any user exception subclass overrides #message or #to_s, so the
   default exception message/to_s path must dispatch to the user method rather
   than reporting the stored message (which defaults to the class name). Only
   an override reachability kept counts: the dispatcher has an arm for no
   other (cplan_exc_text_hook). */
int exc_has_user_msg_override(Compiler *c) {
  for (int i = 0; i < c->nclasses; i++) {
    if (!class_is_exc_subclass(c, i) && !class_is_exc_reopen(c, i)) continue;
    for (int k = 0; k < 2; k++) {
      if (cplan_exc_text_hook(c, i, k).mi >= 0) return 1;
    }
  }
  return 0;
}

/* Does an exception class of the program's, or its reopening of a builtin
   one, define #inspect (sp_user_exc_inspect)? */
int exc_has_user_inspect(Compiler *c) {
  for (int i = 0; i < c->nclasses; i++)
    if ((class_is_exc_subclass(c, i) || class_is_exc_reopen(c, i)) && cplan_exc_inspect_hook(c, i).mi >= 0) return 1;
  return 0;
}

/* An override that answers something other than a String: Exception#message
   is #to_s, so such a class carries a non-string value out of #message and the
   result must reach its caller in a box (#3868). This applies equally to a
   builtin exception reopened by the program. */
int exc_has_nonstring_msg_override(Compiler *c) {
  for (int i = 0; i < c->nclasses; i++) {
    if (!class_is_exc_subclass(c, i) && !class_is_exc_reopen(c, i)) continue;
    for (int k = 0; k < 2; k++) {
      int mi = cplan_method_target(c, -1, i, k ? "to_s" : "message", 0, NULL);
      if (mi < 0) continue;
      TyKind rk = (TyKind)c->scopes[mi].ret;
      if (rk != TY_STRING && rk != TY_UNKNOWN) return 1;
    }
  }
  return 0;
}

/* The class an index-taking Array method was handed instead of an index, or
   NULL when the argument can serve as one. Ruby converts a Float through
   #to_int and takes a Range where the method has a slice form; a String,
   Symbol, Array, Hash, nil or boolean is a TypeError. A poly argument stays on
   the runtime path: its class is not settled here (#3923, #3924, #3925). */
const char *array_index_bad_class(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int ir = nt_ref(nt, id, "receiver");
  const char *inm = nt_str(nt, id, "name");
  int ic; const int *iv = nt_call_args(nt, id, &ic);
  TyKind irt = ir >= 0 ? repr_as_ty(c, ir) : TY_UNKNOWN;
  if (ir < 0 || !inm || ic < 1 || !iv || iv[0] < 0) return NULL;
  if (!(ty_is_array(irt) || ty_is_obj_array(irt))) return NULL;
  if (user_defines_or_reads(c, inm)) return NULL;
  static const char *const IDX[] = { "at", "fetch", "first", "last", "take",
                                     "drop", "insert", "dig", "values_at",
                                     "rotate", "[]", "slice", "[]=", NULL };
  static const char *const SLICE_OK[] = { "[]", "slice", "[]=", "values_at", NULL };
  int is_idx = 0, range_ok = 0;
  for (int k = 0; IDX[k]; k++) if (sp_streq(inm, IDX[k])) { is_idx = 1; break; }
  if (!is_idx) return NULL;
  for (int k = 0; SLICE_OK[k]; k++) if (sp_streq(inm, SLICE_OK[k])) { range_ok = 1; break; }
  TyKind at4 = repr_as_ty(c, iv[0]);
  if (ty_is_string(at4)) return "String";
  if (at4 == TY_SYMBOL) return "Symbol";
  if (ty_is_array(at4) || ty_is_obj_array(at4)) return "Array";
  if (ty_is_hash(at4)) return "Hash";
  if (at4 == TY_NIL) return "nil";
  if (at4 == TY_BOOL) return "Boolean";
  if ((at4 == TY_RANGE || at4 == TY_FLOAT_RANGE || at4 == TY_STR_RANGE) && !range_ok)
    return "Range";
  return NULL;
}
/* A method on a REOPENED builtin whose composed C name would be a runtime
   function of the same spelling: sp_String is the shared-mutable String's own
   type, so `class String; def length` emitted an sp_String_length(const char *)
   beside the runtime's sp_String_length(sp_String *) and the program did not
   compile at all. A reopened method of one of those names takes an `_oc`
   suffix on the class stem instead. The names are C spellings (mc's), space
   separated; a Proc's methods are emitted on Object's stem. A name the builtin's
   own emitter answers in place of the program's method (Fiber#resume,
   Dir#read) is left off: the build fails there, where the suffix would run the
   builtin. */
static const struct { const char *cls, *fns; } sp_rt_method_fns[] = {
  { "Object", " ivar_defined ivar_get ivar_remove ivar_set ivars scan " },
  { "Fiber", " alive at attr_get attr_set blocking_proc init_opts new_callable resume_n storage_assign storage_clear "
    "storage_empty storage_from_hash storage_get storage_hash storage_hash_copy storage_key storage_len "
    "storage_put storage_replace storage_set storage_val transfer_catch transfer_n with_storage " },
  { "String", " adopt append append_bin append_enc append_lit append_n binary_copy bytesplice_vals concat_multi cstr "
    "cstr_nil dup dup_h encode_into fin force_encoding freeze from_cbinstr from_cstr init_embedded insert "
    "is_frozen is_immutable key_handle length new new_fresh new_inline_len new_len new_shared new_shared_make "
    "new_static1 new_unfrozen of_literal plus_cstr prepend replace set_bin set_bin_enc set_read_bytes setbyte "
    "splice_bytes splice_chars splice_match uplus " },
  { "Thread", " alive current get_abort get_abort_default get_name get_priority get_report get_report_default "
    "handle_interrupt handle_interrupt_proc join_timeout kill_m list_at list_count main pass "
    "pending_interrupt_p set_abort set_abort_default set_name set_priority set_report set_report_default "
    "spawn_fiber spawn_fiber_at spawn_internal stop tls_fetch tls_get tls_key tls_keys tls_set tvar_get "
    "tvar_key tvar_keys tvar_set " },
  { NULL, NULL } };
static int mc_mangle(const char *name, char *buf, size_t cap);
static int rt_method_name(const char *cls, const char *mname) {
  char m[64], key[68];
  if (!cls || !mname || !mc_mangle(mname, m, sizeof m)) return 0;
  snprintf(key, sizeof key, " %s ", m);
  for (int i = 0; sp_rt_method_fns[i].cls; i++)
    if (sp_streq(cls, sp_rt_method_fns[i].cls)) return strstr(sp_rt_method_fns[i].fns, key) != NULL;
  return 0;
}
const char *mc_reopen_cls(Compiler *c, int class_id, const char *mname) {
  static char buf[128];
  const char *stem = c->classes[class_id].c_name;
  /* The runtime owns dozens of sp_Range_* / sp_Time_* / sp_File_* /
     sp_Class_* / sp_Enumerator_* / sp_MatchData_* functions and grows more; rather than track the names, a
     reopen of these takes the `_oc` stem for every method. */
  {
    const char *rn = c->classes[class_id].name;
    if (rn && (is_range_or_time_class(rn) ||
               io_family_class(c, class_id) || sp_streq(rn, "Class") ||
               sp_streq(rn, "Enumerator") || sp_streq(rn, "MatchData"))) {
      snprintf(buf, sizeof buf, "%s_oc", stem);
      return buf;
    }
  }
  /* (and `pool_recycle` on any class, whose sp_<Class>_pool_recycle the collector's side generates) */
  if (rt_method_name(c->classes[class_id].name, mname) || (mname && sp_streq(mname, "pool_recycle"))) {
    snprintf(buf, sizeof buf, "%s_oc", stem);
    return buf;
  }
  return stem;
}

/* Names mc_resolve_clashes gave a method in place of mc's spelling. */
static char **mc_ren_name, **mc_ren_part; static int mc_ren_n, mc_ren_cap;

/* mc's spelling of name into out (cap bytes, at least 8): 0 when it does not
   fit */
static int mc_mangle(const char *name, char *buf, size_t cap) {
  int j = 0;
  const char *p = name;
  for (; *p && j < (int)cap - 8; p++) {
    char ch = *p;
    if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
        (ch >= '0' && ch <= '9') || ch == '_') { buf[j++] = ch; continue; }
    /* operator characters map to distinct tokens so that, e.g., `&` and `|`
       (or `<<` and `>>`) don't mangle to the same C identifier */
    const char *tok;
    switch (ch) {
      case '?': tok = "_p";     break;
      case '!': tok = "_bang";  break;
      case '=': tok = "_set";   break;
      case '+': tok = "_plus";  break;
      case '-': tok = "_minus"; break;
      case '*': tok = "_star";  break;
      case '/': tok = "_slash"; break;
      case '%': tok = "_pct";   break;
      case '<': tok = "_lt";    break;
      case '>': tok = "_gt";    break;
      case '&': tok = "_amp";   break;
      case '|': tok = "_bar";   break;
      case '^': tok = "_caret"; break;
      case '~': tok = "_tilde"; break;
      case '@': tok = "_at";    break;
      case '[': tok = "_lb";    break;
      case ']': tok = "_rb";    break;
      default:  tok = "_";      break;
    }
    size_t tl = strlen(tok);
    memcpy(buf + j, tok, tl); j += (int)tl;
  }
  buf[j] = '\0';
  return *p == '\0';
}

const char *mc(const char *name) {
  for (int i = 0; i < mc_ren_n; i++)
    if (sp_streq(mc_ren_name[i], name)) return mc_ren_part[i];
  static char sbuf[256];
  char *buf = sbuf;
  /* A long name keeps a head plus a hash of the whole name, as iv_c does:
     every method reference fits the buffers its callers format it into,
     and two long names that share their head stay two C names (cut short,
     they were one) */
  if (!mc_mangle(name, sbuf, sizeof sbuf) || strlen(sbuf) > MC_MAX) {
    unsigned long long h = 1469598103934665603ULL;
    for (const char *p = name; *p; p++) { h ^= (unsigned char)*p; h *= 1099511628211ULL; }
    snprintf(buf + MC_MAX - 17, 18, "_%016llx", h);
  }
  /* A method is emitted as sp_<Class>_<mc(name)>, and sp_<Class>_new is the
     generated constructor: an instance method named `new` redefined it, and
     the call bound to the zero-argument constructor (#4829). Every user of a
     method's C name goes through here, so the rename is seen consistently;
     the class-side `self.new` (sp_<Class>_s_new__m) moves with it. The GC
     scan function, the other generated helper a method name could hit, is
     named sp_<Class>__gc_scan for the same reason. */
  if (strcmp(buf, "new") == 0) return "new__m";
  return buf;
}

/* Two methods can spell one C name: sp_A_B_c is A#B_c and A_B#c, sp_A_s_make
   is A#s_make and A.make, sp_A_a_p is A#a? and A#a_p, and the program does
   not compile. Every site that names a method composes the class's c_name
   and mc(name), so a clash is settled here, once the analysis is done, by
   giving one of the two a new spelling that mc hands every site alike: the
   later method's name (`c__2`, for every class's `c`), or, when the two
   share a name, the later class's c_name. A program with no clash keeps
   every name. The names a site spells out itself (sp_%s_new, _initialize,
   _to_s ...) are never the one renamed, and a method never takes a helper
   a class is given (sp_A__alloc, _dup, _gc_scan): `def _gc_scan` is
   renamed instead. */
static const char *const mc_fixed_names[] = {
  "new", "initialize", "deconstruct_keys", "to_str", "to_hash", "coerce",
  "to_s", "inspect", "new_blk", NULL };
static int mc_name_fixed(const char *nm) {
  for (int i = 0; mc_fixed_names[i]; i++) if (sp_streq(nm, mc_fixed_names[i])) return 1;
  return 0;
}
/* The C function of method s: sp_<c_name> for one given a C symbol of its
   own, sp_<name> for a top-level method (mc_top), sp_<Class>_s_<name> for a
   class method, sp_<stem>_<name> for an instance method (mc_reopen_cls's
   stem). Every site that names a method's function spells it here, from
   the method, never from a name: two methods of one name are two
   functions. A replaced version (Scope.version_n) is spelled from its
   name and its number: `f__redef<n>` at the top level, `m#redef<n>` in a
   class (mc_number_versions); a version entry (Scope.entry) as
   `f__entry`, `m#entry`, or with the number mc_number_versions gives it,
   `f__entry1`; a method of main's own beside Object's of the name
   (main_n), `k__main<n>` (mc_number_versions). The answer stays valid
   for the next seven spellings. */
/* The name method s is spelled from: its own, or a replaced version's,
   an entry's or main's own method's with its number, in a buffer of its
   size the caller frees */
static char *mc_version_name(const Scope *s) {
  if (s->entry == ENTRY_TABLE || s->entry == ENTRY_NAMED) return sp_xstrdup(s->name);   /* the table answer keeps the name fixed callbacks call */
  const char *fmt = s->entry && !s->version_n ? (s->class_id < 0 ? "%s__entry" : "%s#entry")
                  : s->entry ? (s->class_id < 0 ? "%s__entry%d" : "%s#entry%d")
                  : s->main_n ? "%s__main%d"
                  : s->class_id < 0 ? "%s__redef%d" : "%s#redef%d";
  int num = !s->entry && s->main_n ? s->main_n : s->version_n, spelled = s->version_n || s->entry || s->main_n;
  int n = spelled ? snprintf(NULL, 0, fmt, s->name, num) : (int)strlen(s->name);
  char *v = n >= 0 ? sp_xmalloc((size_t)n + 1) : NULL;
  if (!v) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  if (spelled) snprintf(v, (size_t)n + 1, fmt, s->name, num);
  else memcpy(v, s->name, (size_t)n + 1);
  return v;
}
/* The name mc_method spells s from, which mc_resolve_clashes renames: a
   proc-form clone is spelled from the method it clones, as its own name
   is the plain `m#pf` -- the clones of two versions of m (an entry beside
   the table's method) were one C function, the second definition never
   written, and a constructor that ran one clone passed the other's
   arguments. */
static char *mc_spelled_name(Compiler *c, const Scope *s) {
  char *name = mc_version_name(s);
  if (!s->is_proc_form || s->pf_source <= 0 || s->pf_source > c->nscopes || s->version_n || s->entry || s->main_n)
    return name;
  const Scope *src = &c->scopes[s->pf_source - 1];
  if (!src->version_n && !src->entry && !src->main_n) return name;
  char *sn = mc_version_name(src);
  size_t n = strlen(sn) + 4;
  free(name);
  name = sp_xmalloc(n);
  snprintf(name, n, "%s#pf", sn);
  free(sn);
  return name;
}
/* A replaced version no call marked reachable has no number and no
   function: spelled from its name it would be the table's method */
int mc_version_unkept(const Scope *s) {
  return s->replaced && !s->reachable && !s->version_n && !s->main_n && !s->entry && !s->c_name;
}
/* The version entry a proc form is the clone of, or NULL: its function is
   spelled from the entry's C name (mc_method), which a clash may move.
   From the name alone, `m#pf`, it was the last version's clone, which the
   entry's arm calls, and two functions of one name did not build. */
static const Scope *mc_entry_pf_source(Compiler *c, const Scope *s) {
  if (!s->is_proc_form || s->pf_source <= 0 || s->pf_source > c->nscopes || s->c_name) return NULL;
  const Scope *src = &c->scopes[s->pf_source - 1];
  return src->entry == ENTRY_DISPATCH ? src : NULL;
}
const char *mc_method(Compiler *c, const Scope *s) {
  /* a call that names one would run the wrong version without a word */
  if (mc_version_unkept(s)) {
    fprintf(stderr, "spinel: internal error: a call names the replaced version %s#%s, which no call kept reachable\n",
            s->class_id >= 0 ? c->classes[s->class_id].name : "main", s->name ? s->name : "?");
    exit(1);
  }
  const Scope *es = mc_entry_pf_source(c, s);
  if (es) { const char *en = mc_method(c, es); return mc_ring_setf(c, "%s_pf", en); }
  char *name = mc_spelled_name(c, s);
  const char *out;
  if (s->c_name) out = mc_ring_setf(c, "sp_%s", s->c_name);
  else if (s->class_id < 0) out = mc_ring_setf(c, "sp_%s", mc_top(c, name));
  else if (s->is_cmethod) out = mc_ring_setf(c, "sp_%s_s_%s", c->classes[s->class_id].c_name, mc(name));
  else out = mc_ring_setf(c, "sp_%s_%s", mc_reopen_cls(c, s->class_id, name), mc(name));
  free(name);
  return out;
}
/* mc_method's answers live in eight slots, each grown to the name set in
   it: a name is as long as its class's, and a fixed slot cut a long
   class's methods short of the constructor's sp_<Class>_initialize, so
   the C did not build. */
const char *mc_ring_setf(Compiler *c, const char *fmt, ...) {
  int k = c->mc_ring_next++ & 7;
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(NULL, 0, fmt, ap);
  va_end(ap);
  if (n < 0) n = 0;
  if ((size_t)n + 1 > c->mc_ring_cap[k]) {
    c->mc_ring[k] = sp_xrealloc(c->mc_ring[k], (size_t)n + 1);
    c->mc_ring_cap[k] = (size_t)n + 1;
  }
  va_start(ap, fmt);
  vsnprintf(c->mc_ring[k], (size_t)n + 1, fmt, ap);
  va_end(ap);
  return c->mc_ring[k];
}
/* The program's def names, which a version's spelling must not meet
   (mc_def_named): gathered at the first ask into a name index, so a
   spelling is one probe (a scan of every def per spelling grew with the
   square of the program's versions) */
typedef struct { char **v; int n, built; NameIdx ix; } McDefNames;
/* Numbers the replaced method versions codegen emits, for their C names
   (mc_method). Top-level ones: those the main file's statements define, in
   statement order whether emitted or not, then the other emitted ones,
   each number skipping a `f__redef<n>` the program defines itself. A
   class's: the emitted ones, in scope order. A version entry, `f__entry`
   or `m#entry`, is numbered past the entries of its name its class has
   before it (one per parameter count the calls need), `m#entry1` on, and
   a top-level one past a `f__entry<n>` the program defines and past the
   entries of the name on the other side (main's own and Object's share the
   C namespace). Main's own methods beside Object's of the name: each, in
   scope order, skipping a `k__main<n>` the program defines. */
static int mc_def_named(Compiler *c, McDefNames *dn, const char *to) {
  if (!dn->built) {
    dn->built = 1;
    NT_FOREACH_KIND(c->nt, NK_DefNode, d) {
      const char *nm = nt_str(c->nt, d, "name");
      if (!nm) continue;
      if (!(dn->n & (dn->n - 1))) dn->v = sp_xrealloc(dn->v, sizeof *dn->v * (size_t)(dn->n ? 2 * dn->n : 1));
      dn->v[dn->n++] = (char *)nm;
    }
  }
  return name_idx_find(&dn->ix, dn->v, dn->n, to) >= 0;
}
static int mc_number_top(Compiler *c, McDefNames *dn, const Scope *s, const char *fmt, int *serial) {
  char to[300];
  do snprintf(to, sizeof to, fmt, s->name, ++*serial);
  while (mc_def_named(c, dn, to));
  return *serial;
}
/* (the entries before s of its name, through the scopes of the name) */
static void mc_number_entry(Compiler *c, McDefNames *dn, int s) {
  Scope *sc = &c->scopes[s];
  char to[300];
  int n = 0;
  for (int t = an_scopes_named_first(c, sc->name); t >= 1 && t < s; t = an_scopes_named_next(c, sc->name, t)) {
    const Scope *o = &c->scopes[t];
    if (o->entry && o->reachable && o->class_id == sc->class_id &&
        (sc->class_id < 0 || o->is_cmethod == sc->is_cmethod) && o->version_n >= n)
      n = o->version_n + 1;
  }
  for (; sc->class_id < 0; n++) {
    if (n) snprintf(to, sizeof to, "%s__entry%d", sc->name, n);
    else snprintf(to, sizeof to, "%s__entry", sc->name);
    if (!mc_def_named(c, dn, to)) break;
  }
  sc->version_n = n;
}
void mc_number_versions(Compiler *c) {
  const NodeTable *nt = c->nt;
  mtab_enter(c);   /* (construction: it reads the program's own defs to number or judge them, no call asks) */
  int top = 0, cls = 0, main = 0;
  McDefNames dn = { 0 };
  for (int s = 1; s < c->nscopes; s++) {
    Scope *sc = &c->scopes[s];
    int om = sc->class_id < 0 && sc->is_cmethod && !sc->entry && sc->name ? comp_method_index(c, sc->name) : -1;
    if (om >= 0 && !c->scopes[om].is_cmethod) sc->main_n = mc_number_top(c, &dn, sc, "%s__main%d", &main);
  }
  for (int f = 0; f < nt_nroots(nt); f++) {
    int body = nt_ref(nt, nt_root(nt, f), "statements"), n = 0;
    const int *st = body >= 0 ? nt_arr(nt, body, "body", &n) : NULL;
    for (int i = 0; i < n; i++) {
      if (nt_kind(nt, st[i]) != NK_DefNode || nt_ref(nt, st[i], "receiver") >= 0) continue;
      int s = comp_method_version(c, -1, nt_str(nt, st[i], "name"), 0, st[i], NULL);
      if (s >= 0 && c->scopes[s].replaced && !c->scopes[s].version_n && !c->scopes[s].main_n)
        c->scopes[s].version_n = mc_number_top(c, &dn, &c->scopes[s], "%s__redef%d", &top);
    }
  }
  for (int s = 1; s < c->nscopes; s++) {
    Scope *sc = &c->scopes[s];
    if (sc->entry && sc->entry != ENTRY_NAMED && sc->reachable) mc_number_entry(c, &dn, s);
    /* a replaced version's proc form (an initialize version's,
       make_yield_proc_forms) is spelled with its source's number: its
       source comes first in the table */
    if (sc->is_proc_form && sc->pf_source && !sc->version_n) sc->version_n = c->scopes[sc->pf_source - 1].version_n;
    if (!sc->replaced || !sc->reachable || sc->version_n || sc->main_n) continue;
    if (sc->class_id < 0) sc->version_n = mc_number_top(c, &dn, sc, "%s__redef%d", &top);
    else sc->version_n = ++cls;
  }
  mtab_leave(c);
  free(dn.v);
  free(dn.ix.slot);
}
static int mc_same_method(const Scope *a, const Scope *b) {
  return a->class_id == b->class_id && a->is_cmethod == b->is_cmethod && (a->entry == ENTRY_DISPATCH) == (b->entry == ENTRY_DISPATCH) && sp_streq(a->name, b->name);
}
/* The suffix of class helper i of MC_NHELPERS (`sp_<class>_<suffix>`).
   `_struct_inspect` is a Struct's default text where both inspect and to_s
   are the program's (struct_default_text_fn); `_new_members` its members
   constructor beside one that runs its initialize (emit_struct_members_ctor). */
enum { MC_NHELPERS = 5 };
static const char *mc_class_helper(int i) {
  switch (i) {
    case 0: return "_alloc";
    case 1: return "_dup";
    case 2: return "_gc_scan";
    case 3: return "_struct_inspect";
    default: return "_new_members";
  }
}
/* A method whose name another has, as *first and *later; *first is -1 when
   the name is a class's helper or typedef. A class helper's name that is
   another class's typedef (`class Y__gc_scan` beside Y's sp_Y__gc_scan) is
   *first -2 and *later that class, whose C name is to change. */
static int mc_find_clash(Compiler *c, int *first, int *later) {
  int cap = 64, nh = MC_NHELPERS * c->nclasses;
  c->class_cname_n = 0;
  while (cap < (c->nscopes + nh + c->nclasses) * 2) cap *= 2;
  char **key = sp_xcalloc((size_t)cap, sizeof *key);
  int *who = sp_xmalloc(sizeof(int) * (size_t)cap);
  int found = 0;
  /* each class's typedef, then its helpers, then the methods */
  for (int i = -nh - c->nclasses; i < c->nscopes && !found; i++) {
    const Scope *s = i >= 0 ? &c->scopes[i] : NULL;
    const char *nm;
    if (s) {
      if (!s->name || s->c_name || mc_version_unkept(s)) continue;   /* (a function nothing emits spells no name) */
      nm = mc_method(c, s);
    } else if (i < -nh) {
      const ClassInfo *ci = &c->classes[-i - 1 - nh];
      if (ci->is_builtin_const || !ci->c_name) continue;
      nm = mc_ring_setf(c, "sp_%s", ci->c_name);
    } else {
      const ClassInfo *ci = &c->classes[(-i - 1) / MC_NHELPERS];
      if (ci->is_builtin_const || !ci->c_name) continue;
      nm = mc_ring_setf(c, "sp_%s_%s", ci->c_name, mc_class_helper((-i - 1) % MC_NHELPERS));
    }
    unsigned h = sp_strhash(nm);
    int j = (int)(h & (unsigned)(cap - 1));
    while (key[j] && strcmp(key[j], nm)) j = (j + 1) & (cap - 1);
    if (!key[j]) { key[j] = sp_xstrdup(nm); who[j] = i; }
    else if (s && (who[j] < 0 || !mc_same_method(&c->scopes[who[j]], s))) { *first = who[j] < 0 ? -1 : who[j]; *later = i; found = 1; }
    else if (!s && who[j] < -nh) { *first = -2; *later = -who[j] - 1 - nh; found = 1; }
  }
  for (int j = 0; j < cap; j++) free(key[j]);
  free(key); free(who);
  return found;
}
static void mc_rename(const char *name, int n) {
  char part[300];
  snprintf(part, sizeof part, "%s__%d", mc(name), n);
  /* a name renamed before (c__2 met a method of that name) is renamed again */
  for (int i = 0; i < mc_ren_n; i++)
    if (sp_streq(mc_ren_name[i], name)) {
      free(mc_ren_part[i]);
      mc_ren_part[i] = sp_xstrdup(part);
      return;
    }
  if (mc_ren_n >= mc_ren_cap) {
    mc_ren_cap = mc_ren_cap ? mc_ren_cap * 2 : 8;
    mc_ren_name = sp_xrealloc(mc_ren_name, sizeof(char *) * (size_t)mc_ren_cap);
    mc_ren_part = sp_xrealloc(mc_ren_part, sizeof(char *) * (size_t)mc_ren_cap);
  }
  mc_ren_name[mc_ren_n] = sp_xstrdup(name);
  mc_ren_part[mc_ren_n] = sp_xstrdup(part);
  mc_ren_n++;
}
void mc_resolve_clashes(Compiler *c) {
  int a = -1, b = -1;
  /* each round renames one method or class; the bound only guards a loop */
  for (int round = 0, n = 2; round < 4096 && mc_find_clash(c, &a, &b); round++, n++) {
    if (a == -2) {
      /* the class whose typedef a helper's name is takes a C name of its own */
      char cn[300];
      snprintf(cn, sizeof cn, "%s__%d", c->classes[b].c_name, n);
      free(c->classes[b].c_name);
      c->classes[b].c_name = sp_xstrdup(cn);
      c->class_cname_n = 0;
      continue;
    }
    /* the name each is spelled from (mc_spelled_name), a replaced version's with its number
       (`f#redef1` meets a method `f_redef1`): renaming `f` would not move it */
    char *nb = mc_spelled_name(c, &c->scopes[b]), *na = NULL;
    int stop = 0;
    if (a < 0) {
      if (mc_name_fixed(nb)) stop = 1;
      else mc_rename(nb, n);
    }
    else {
      /* (an entry's clone moves with its entry: the other method takes the new name) */
      if (mc_entry_pf_source(c, &c->scopes[b]) && !mc_entry_pf_source(c, &c->scopes[a])) {
        int t = a; a = b; b = t;
        free(nb); nb = mc_spelled_name(c, &c->scopes[b]);
      }
      const Scope *sa = &c->scopes[a], *sb = &c->scopes[b];
      na = mc_spelled_name(c, sa);
      if (!sp_streq(na, nb) && !mc_name_fixed(nb)) mc_rename(nb, n);
      else if (!sp_streq(na, nb) && !mc_name_fixed(na)) mc_rename(na, n);
      else {
        int ci = sb->class_id >= 0 && !c->classes[sb->class_id].is_builtin_const ? sb->class_id : sa->class_id;
        if (ci < 0 || c->classes[ci].is_builtin_const) stop = 1;
        else {
          char cn[300];
          snprintf(cn, sizeof cn, "%s__%d", c->classes[ci].c_name, n);
          free(c->classes[ci].c_name);
          c->classes[ci].c_name = sp_xstrdup(cn);
          c->class_cname_n = 0;
        }
      }
    }
    free(na); free(nb);
    if (stop) break;
  }
}

/* The names a top-level Ruby method must not take: generated from the runtime
   sources by the Makefile (build/csrc/sp_rt_names.h), because the set is a fact
   about those sources and a hand-kept copy of it goes stale -- `def gcd` and
   `def gets` collided with sp_gcd and sp_gets while the list said nothing. */
#include "sp_rt_names.h"

/* The mangled name of a top-level method: `mc(name)`, with an `rb_` infix when
   the plain form would sit in the runtime's own namespace.

   The segment compared is the whole name when it carries no underscore. A
   prefix names both a runtime NAMESPACE (sp_sym_intern, sp_int_add) and, for
   about a dozen of them, a runtime IDENTIFIER of its own -- the typedefs
   sp_sym and sp_int, sp_raise, sp_thread. Looking only in front of an
   underscore protected the namespace and left the identifier open, so `def
   sym` collided with the typedef and the program failed to build on a C
   diagnostic that never mentions the name the author wrote. */
const char *mc_top(Compiler *c, const char *name) {
  static char buf[272];
  const char *m = mc(name);
  /* A class or module of the same name owns sp_<Name> as its typedef, and
     `def Foo` beside `class Foo` is ordinary Ruby -- URI(), Integer(),
     Array() are all a method sharing a name with a type. Without this the two
     collide and the program fails to build on a C diagnostic that never
     mentions either. Same remedy as the runtime clash below. */
  int cls_clash = c && (comp_class_c_name_exists(c, name) || comp_class_mangled_name_exists(c, m));
  if (cls_clash) {
    snprintf(buf, sizeof buf, "rb_%s", m);
    return buf;
  }
  const char *us = strchr(m, '_');
  size_t seg = (us && us > m) ? (size_t)(us - m) : strlen(m);
  if (seg > 0) {
    for (int i = 0; SP_RT_PREFIXES[i]; i++) {
      if (strlen(SP_RT_PREFIXES[i]) != seg) continue;
      if (strncmp(m, SP_RT_PREFIXES[i], seg) != 0) continue;
      snprintf(buf, sizeof buf, "rb_%s", m);
      return buf;
    }
  }
  return m;
}
/* Mangle an ivar/struct-member name (sans leading '@') to a valid C field
   identifier, so a Struct/Data member like `verbose?` becomes iv_verbose_p
   rather than the illegal iv_verbose? (#3110). Same character map as mc(), but
   a rotating buffer ring so the 2-4 uses of a field name on one buf_printf line
   don't clobber each other. A no-op for the usual all-identifier ivar names. */
const char *iv_c(const char *name) {
  static char bufs[8][256];
  static int which = 0;
  char *buf = bufs[(which++) & 7];
  int j = 0;
  for (const char *p = name; *p && j < (int)sizeof bufs[0] - 8; p++) {
    char ch = *p;
    if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
        (ch >= '0' && ch <= '9') || ch == '_') { buf[j++] = ch; continue; }
    const char *tok;
    switch (ch) {
      case '?': tok = "_p";     break;
      case '!': tok = "_bang";  break;
      case '=': tok = "_set";   break;
      default:  tok = "_";      break;
    }
    size_t tl = strlen(tok);
    memcpy(buf + j, tok, tl); j += (int)tl;
  }
  buf[j] = '\0';
  /* A long name keeps a prefix plus a hash of the whole name, so every field
     reference fits the fixed buffers its callers format it into and names
     sharing a long prefix stay distinct. */
  if (j > IV_C_MAX) {
    unsigned long long h = 1469598103934665603ULL;
    for (const char *p = name; *p; p++) { h ^= (unsigned char)*p; h *= 1099511628211ULL; }
    snprintf(buf + IV_C_MAX - 17, 18, "_%016llx", h);
  }
  return buf;
}
/* scope_is_shadowed asks every later scope, and emission asks it per method
   and per call site, which made the C emission grow with the square of the
   program (the scale test's codegen leg). Once analysis has settled the
   scopes (g_scopes_settled, set by codegen_program), the answers for all of
   them come from one backward pass, kept until the scope count changes. */
int g_scopes_settled = 0;
typedef struct { const char *name; int class_id, is_cm, used, any, d1, multi; } ShadowKey;
static unsigned shadow_hash(const char *nm, int cls, int cm) {
  return sp_strhash(nm) ^ ((unsigned)cls * 2654435761u) ^ (unsigned)cm;
}
static int scope_is_shadowed_scan(Compiler *c, int s);
/* A proc form is hidden from the by-name lookups as the method it clones
   is: the clone of an argument-specific version entry is no method of the
   class's table, and counted as one it shadowed the table method's clone
   of the same `m#pf` name, which then went unwritten. */
static int scope_name_hidden(const Compiler *c, const Scope *sc) {
  if (scope_by_name_hidden(sc)) return 1;
  return sc->is_proc_form && sc->pf_source > 0 && sc->pf_source <= c->nscopes &&
         scope_by_name_hidden(&c->scopes[sc->pf_source - 1]);
}
/* raw: by the class and the kind the scope has now, which is what the
   scan compares before the scopes settle; else by the scope's own class */
static void shadow_tab_build(Compiler *c, int raw) {
  int n = c->nscopes;
  free(c->shadow.tab);
  c->shadow.tab = sp_xcalloc((size_t)(n > 0 ? n : 1), 1);
  size_t cap = 16; while (cap < (size_t)n * 2 + 2) cap *= 2;
  ShadowKey *tab = sp_xcalloc(cap, sizeof(ShadowKey));
  for (int k = n - 1; k >= 0; k--) {
    Scope *sc = &c->scopes[k];
    if (!sc->name || scope_name_hidden(c, sc)) continue;   /* a hidden entry shadows no method; the public guard does */
    /* by the scope's own class, whatever an instance_exec block has moved
       (comp_scope_own_class): the move defines nothing in the class it
       moves to, and the table then reads the same whenever it is built */
    int cls, cm;
    if (raw) { cls = sc->class_id < 0 ? -1 : sc->class_id; cm = sc->is_cmethod; }
    else { int own_cm, own = comp_scope_own_class(c, k, &own_cm); cls = own < 0 ? -1 : own; cm = own_cm ? 1 : 0; }
    size_t i = shadow_hash(sc->name, cls, cm) & (cap - 1);
    while (tab[i].used && !(tab[i].class_id == cls && tab[i].is_cm == cm && sp_streq(tab[i].name, sc->name)))
      i = (i + 1) & (cap - 1);
    ShadowKey *e = &tab[i];
    if (!e->used) { e->used = 1; e->name = sc->name; e->class_id = cls; e->is_cm = cm; e->d1 = -1; }
    int def = sc->def_node >= 0 && nt_kind(c->nt, sc->def_node) == NK_DefNode ? sc->def_node : -1;
    if (cls >= 0) c->shadow.tab[k] = (unsigned char)e->any;
    else c->shadow.tab[k] = (unsigned char)(def >= 0 && e->d1 >= 0 && (e->d1 != def || e->multi));
    e->any = 1;
    if (cls < 0 && def >= 0) {
      if (e->d1 < 0) e->d1 = def;
      else if (e->d1 != def) e->multi = 1;
    }
  }
  free(tab);
  c->shadow.built = 1; c->shadow.n = n; c->shadow.raw = raw; c->shadow.gen = comp_scope_index_gen();
}
/* The table grown to scopes appended since it was built, when none of
   them shadows a method: each has no name, or is a hidden entry (the
   version entries the fixpoint makes, one per call's chain: a rebuild
   for each grew with the square of their number). The others' answers
   stand, and the new scopes' are 0, as the pass would answer. 0 when one
   may shadow: the pass is run again. */
static int shadow_tab_extend(Compiler *c) {
  int n = c->nscopes;
  if (!c->shadow.built || c->shadow.n > n) return 0;
  for (int k = c->shadow.n; k < n; k++)
    if (c->scopes[k].name && !scope_name_hidden(c, &c->scopes[k])) return 0;
  unsigned char *t = sp_xrealloc(c->shadow.tab, (size_t)(n > 0 ? n : 1));
  memset(t + c->shadow.n, 0, (size_t)(n - c->shadow.n));
  c->shadow.tab = t;
  c->shadow.n = n;
  return 1;
}
int scope_is_shadowed(Compiler *c, int s) {
  if (c->scopes[s].c_name) return 0;
  /* a replaced method version, and a version entry, is a function of its
     own while a call bound to it reaches it (compute_reachable) */
  if (c->scopes[s].replaced || c->scopes[s].entry) return !c->scopes[s].reachable;
  /* so is a replaced version's proc form (an initialize version's,
     make_yield_proc_forms) while its source is: the table's clone after it
     has its name but not its function */
  int src = proc_form_source(c, s);
  if (src >= 0 && c->scopes[src].replaced) return !c->scopes[src].reachable;
  /* Before the scopes settle, the scan's answer holds while the scope
     index is frozen (the inference fixpoint among others): a scope is then
     only appended, and the indexed ones keep their names and classes
     (sm_build), so one pass answers for all of them until the count or the
     index's epoch moves. Each ask scanned every later scope, and the call
     planner asks per arm of every dispatch it weighs, every round. */
  int raw = !g_scopes_settled;
  if (raw && !comp_scope_index_is_frozen() && !c->ver_asking) return scope_is_shadowed_scan(c, s);
  if (!c->shadow.built || c->shadow.raw != raw || (raw && c->shadow.gen != comp_scope_index_gen()) ||
      (c->shadow.n != c->nscopes && !shadow_tab_extend(c)))
    shadow_tab_build(c, raw);
  return c->shadow.tab[s];
}
void codegen_util_caches_free(const Compiler *c) {
  if (!c) return;
  if (sn_nt == c->nt) {
    for (int i = 0; i < sn_nret; i++) free(sn_ret[i]);
    free(sn_ret); sn_ret = NULL; sn_nret = sn_cret = 0;
    if (sn_lists) for (int si = 0; si < sn_nscopes; si++) free(sn_lists[si]);
    free(sn_lists); free(sn_len); free(sn_cap);
    sn_lists = NULL; sn_len = sn_cap = NULL;
    sn_nt = NULL; sn_count = sn_nscopes = -1;
  }
  if (bo_nt == c->nt) {
    free(bo_owner); bo_owner = NULL;
    bo_nt = NULL; bo_count = -1;
  }
  for (int i = 0; i < mc_ren_n; i++) { free(mc_ren_name[i]); free(mc_ren_part[i]); }
  free(mc_ren_name); free(mc_ren_part);
  mc_ren_name = mc_ren_part = NULL; mc_ren_n = mc_ren_cap = 0;
}
static int scope_is_shadowed_scan(Compiler *c, int s) {
  Scope *sc = &c->scopes[s];
  if (sc->c_name) return 0;
  if (!sc->name) return 0;
  /* a redefined top-level method: only a later `def` of the same name
     shadows it, and comp_method_index answers that one. Emitting both was
     a C redefinition when the signatures matched. */
  if (sc->class_id < 0) {
    if (sc->def_node < 0 || nt_kind(c->nt, sc->def_node) != NK_DefNode) return 0;
    for (int k = s + 1; k < c->nscopes; k++) {
      Scope *o = &c->scopes[k];
      if (o->class_id < 0 && o->is_cmethod == sc->is_cmethod && o->name && !o->entry &&
          sp_streq(o->name, sc->name) && o->def_node >= 0 && o->def_node != sc->def_node &&
          nt_kind(c->nt, o->def_node) == NK_DefNode) return 1;
    }
    return 0;
  }
  for (int k = s + 1; k < c->nscopes; k++) {
    Scope *o = &c->scopes[k];
    if (o->class_id == sc->class_id && o->is_cmethod == sc->is_cmethod &&
        o->name && !scope_name_hidden(c, o) && sp_streq(o->name, sc->name)) return 1;
  }
  return 0;
}
/* True when scope `s` is emitted as a standalone `sp_Class_method` function, so
   a poly-dispatch `case` arm may call it without dangling at link. Mirrors the
   emission gate in codegen.c exactly: a yielding method is inlined at each call
   site (no symbol exists), and a pruned/shadowed/transplanted method is never
   defined. A dispatch arm that targets a scope failing this test references an
   undefined symbol (issues #1583 yields, #1576 pruned). */
/* ---- proc forms of yielding methods (#3399) ----
   A yielding method has no symbol: it is inlined at each call site with the
   block spliced in. A poly dispatch has no call site to splice into, so the
   methods it names get a SECOND definition -- an ordinary function taking the
   block as an sp_Proc * -- and the dispatch points at that. The analyzer makes
   it (make_yield_proc_forms) as a clone scope; the helpers below find it. */

/* Is `node` a read of something that already holds its object (a local, an
   ivar, self, a constant)? Anything else -- a constructor, a method call --
   may hand back a fresh object whose only reference is the C temporary the
   caller keeps it in, and a call on it that allocates must root that
   temporary first. */
int expr_is_held_ref(Compiler *c, int node) {
  NodeKind k = nt_kind(c->nt, node);
  return nt_is_lvar_or_ivar_read_kind(k) ||
         k == NK_SelfNode || k == NK_ConstantReadNode;
}
/* Is `node` a read of an object that a root reaches where the read ends: a
   variable, a constant or self; a plain field read off such a read (an
   attr_reader's or a Struct member's slot), or a class's own reader called
   with no receiver; an element of such an Array, by an Integer index; a
   conditional, a `case` or a `begin` whose every arm is one such read of
   its own type, or an `||` or `&&` of two? Once its conditions and its
   index have run, such a read allocates nothing and calls nothing of the
   program's, so what it read is still held where it ends. `recv[i]` is an
   element read only while the program gives Array no `[]` of its own
   (cplan_array_index_is_own): that one is what the call reaches, and its answer
   is a call's result. An index that only reads leaves any receiver's Array
   where it was; one that runs code does too if the receiver is a variable
   that code cannot give another Array (read_rebound_by, which does not
   look at a constant). */
static int read_is_held(Compiler *c, int node);
/* one statement, a held read of type t */
static int arm_is_held(Compiler *c, int stmts, TyKind t) {
  int n = 0;
  const int *body = stmts >= 0 ? nt_arr(c->nt, stmts, "body", &n) : NULL;
  return n == 1 && repr_as_ty(c, body[0]) == t && read_is_held(c, body[0]);
}
static int else_is_held(Compiler *c, int els, TyKind t) {
  return els >= 0 && nt_kind(c->nt, els) == NK_ElseNode &&
         arm_is_held(c, nt_ref(c->nt, els, "statements"), t);
}
static int read_is_held(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  node = nt_paren_single(c->nt, node);
  if (node < 0) return 0;
  NodeKind k = nt_kind(nt, node);
  TyKind t = repr_as_ty(c, node);
  if (expr_is_held_ref(c, node) || k == NK_ConstantPathNode ||
      k == NK_GlobalVariableReadNode || k == NK_ClassVariableReadNode)
    return 1;
  if (k == NK_IfNode) {
    int sub = nt_ref(nt, node, "subsequent");
    if (!arm_is_held(c, nt_ref(nt, node, "statements"), t)) return 0;
    /* an elsif is the if of its own arm */
    if (sub >= 0 && nt_kind(nt, sub) == NK_IfNode) return repr_as_ty(c, sub) == t && read_is_held(c, sub);
    return else_is_held(c, sub, t);
  }
  if (k == NK_UnlessNode)
    return arm_is_held(c, nt_ref(nt, node, "statements"), t) &&
           else_is_held(c, nt_ref(nt, node, "else_clause"), t);
  if (k == NK_CaseNode) {
    int nw = 0;
    const int *whens = nt_arr(nt, node, "conditions", &nw);
    for (int w = 0; w < nw; w++)
      if (!arm_is_held(c, nt_ref(nt, whens[w], "statements"), t)) return 0;
    return nw > 0 && else_is_held(c, nt_ref(nt, node, "else_clause"), t);
  }
  if (k == NK_BeginNode)
    return nt_ref(nt, node, "rescue_clause") < 0 && nt_ref(nt, node, "ensure_clause") < 0 &&
           nt_ref(nt, node, "else_clause") < 0 && arm_is_held(c, nt_ref(nt, node, "statements"), t);
  if (nt_is_logical_op_kind(k)) {
    int l = nt_ref(nt, node, "left"), r = nt_ref(nt, node, "right");
    return l >= 0 && r >= 0 && repr_as_ty(c, l) == t && repr_as_ty(c, r) == t &&
           read_is_held(c, l) && read_is_held(c, r);
  }
  if (k == NK_CallNode) {
    int recv = nt_ref(nt, node, "receiver");
    if (recv < 0) return implicit_self_is_field_read(c, node);
    if (!read_is_held(c, recv)) return 0;
    if (call_is_field_read(c, node)) return 1;
    const char *nm = nt_str(nt, node, "name");
    int ac; const int *av = nt_call_args(nt, node, &ac);
    if (!nm || !sp_streq(nm, "[]") || ac != 1 || nt_ref(nt, node, "block") >= 0 ||
        !(ty_is_array(repr_as_ty(c, recv)) || ty_is_obj_array(repr_as_ty(c, recv))) ||
        repr_as_ty(c, av[0]) != TY_INT || cplan_array_index_is_own(c))
      return 0;
    if (subtree_is_pure_read(c, av[0])) return 1;
    recv = nt_paren_single(c->nt, recv);
    NodeKind rk = nt_kind(nt, recv);
    return (nt_is_lvar_or_ivar_read_kind(rk) ||
            rk == NK_GlobalVariableReadNode || rk == NK_ClassVariableReadNode) &&
           !read_rebound_by(c, recv, av[0]);
  }
  return 0;
}
/* Is `node` a typed Array that something else holds while sp_typed_to_poly
   boxes it? One a root reaches (read_is_held), or an Array literal, which
   sits in a rooted temp. Any other source is boxed by
   sp_typed_to_poly_unheld. */
int typed_array_src_held(Compiler *c, int node) {
  node = nt_paren_single(c->nt, node);
  if (node < 0) return 0;
  return read_is_held(c, node) || nt_kind(c->nt, node) == NK_ArrayNode;
}
/* The proc-form clone of scope `s`, or -1. Made in analyze (make_yield_proc_forms):
   a second scope on the same class holding an independently typed copy of the
   body whose yields answer poly, linked from `s` (Scope.pf_clone). */
int scope_proc_form_of(Compiler *c, int s) {
  if (s < 0 || s >= c->nscopes) return -1;
  Scope *sc = &c->scopes[s];
  return sc->yields ? comp_scope_pf_clone(c, sc) : -1;
}
/* The scope whose function a call of method mi with no block runs where the call is not spliced in (a runtime
   hook's dispatch switch): mi, or a yielding one's proc-form clone, which has the function and takes the block as its
   last parameter; -1 for a yielding one with no clone written out. */
int scope_unspliced_fn(Compiler *c, int mi) {
  if (mi < 0 || mi >= c->nscopes || !c->scopes[mi].yields) return mi;
  int pf = scope_proc_form_of(c, mi);
  return pf >= 0 && proc_form_live(c, pf) ? pf : -1;
}
/* See codegen_internal.h. */
const char *bsub_op_fn(Compiler *c, const char *op, const char *pf) {
  static const char *const T[][2] = {
    { "sp_poly_add", "sp_poly_bsub_add" }, { "sp_poly_sub", "sp_poly_bsub_sub" },
    { "sp_poly_mul", "sp_poly_bsub_mul" }, { "sp_poly_div", "sp_poly_bsub_div" },
    { "sp_poly_mod", "sp_poly_bsub_mod" }, { "sp_poly_pow_recv", "sp_poly_bsub_pow_recv" },
    { "sp_poly_shl", "sp_poly_bsub_shl" }, { "sp_poly_shr", "sp_poly_bsub_shr" },
    { "sp_poly_band", "sp_poly_bsub_band" }, { "sp_poly_bor", "sp_poly_bsub_bor" },
    { "sp_poly_bxor", "sp_poly_bsub_bxor" } };
  if (!pf || !op || !bsub_op_call(c, -1, op)) return pf;
  for (size_t k = 0; k < sizeof T / sizeof T[0]; k++)
    if (sp_streq(pf, T[k][0])) return T[k][1];
  return pf;
}
int bsub_op_call(Compiler *c, int id, const char *name) {
  if (!c->has_arysub || !name || g_arm.builtin_arm || (id >= 0 && cplan_builtin_call(c, id))) return 0;
  for (int k = 0; k < c->nclasses; k++) {
    if (c->classes[k].ary_root <= 0 || !c->classes[k].instantiated) continue;
    MethodLookup ml = { .def_class = -1 };
    if (cplan_method_target(c, id, k, name, 0, &ml) < 0) continue;
    /* (a method of the builtin's reopen is the builtin's, which the helper runs) */
    int ro = comp_arysub_reopen(c, k);
    if (ro < 0 || ml.def_class != ro) return 1;
  }
  return 0;
}
/* Is proc form `s` one some call can reach? The poly dispatch that names it
   is emitted after the reachability pass, so the clone's own flag cannot say;
   but its source method is reached by name wherever a call could take the
   clone, and a source nothing calls leaves the clone dead, with callees the
   pass rightly left out: emitted anyway, it named functions that were never
   written (#5117). */
int proc_form_live(Compiler *c, int s) {
  Scope *pf = &c->scopes[s];
  if (pf->pf_unrun) return 0;   /* (no call runs it: pf_settle_blk_cell_clones) */
  if (!pf->is_proc_form || pf->reachable) return 1;
  int si = proc_form_source(c, s);
  /* A block capture or recursive yield can turn the source into a
     callable function after cloning. Calls then use that function
     directly (scope_proc_form_of), including a forwarded block. */
  /* (but a prepend's or an include's copy, `__prep <n> m` or `__inc <n> m`: the super of the method in front of it
     names the clone, emit_super_shadow) */
  if (si < 0 || (c->scopes[si].reachable && (c->scopes[si].yields || c->scopes[si].shadow != SHADOW_NONE))) return 1;
  /* A version entry made for the arguments of some calls has no clone of its
     own and runs the one of the entry of its name (pf_by_name): a call it
     answers names that clone though nothing reaches the entry it was made
     from. */
  const Scope *src = &c->scopes[si];
  /* (a method a prepend's or an include's copy of its name may stand in front of, a late include's among them, whose
     copy is made after the call was planned: the copy's clone hands the block on by its super, emit_super_shadow) */
  if (src->reachable && src->name)
    for (int i = 0; i < c->nshadow_copies; i++) {
      const Scope *x = &c->scopes[c->shadow_copies[i]];
      if (x->reachable && x->shadow_user && sp_streq(x->shadow_user, src->name)) return 1;
    }
  if (src->entry && src->name)
    for (int e = an_scopes_named_first(c, src->name); e >= 0; e = an_scopes_named_next(c, src->name, e))
      if (c->scopes[e].entry && c->scopes[e].reachable && c->scopes[e].pf_by_name && comp_scope_pf_clone(c, &c->scopes[e]) == s) return 1;
  return 0;
}
/* Does the C write scope s out: kept by reachability, or a proc-form clone emission writes (proc_form_live)? Code in
   no scope, a file's top level, is written. The one answer of every reader that asks whether the C has a scope's body:
   a call in a body it does not write calls nothing, and a cell only such a body reads is read by none. Not
   Scope.unwritten, which marks a method the compiler wrote and the program did not (super_behind): such a method may
   well be written. */
int scope_written(Compiler *c, const Scope *s) {
  return !s || s->reachable || (s->is_proc_form && proc_form_live(c, (int)(s - c->scopes)));
}
/* Is s a version entry the C does not write (scope_written): one no call binds. The plan makes the entries before it
   knows which a call binds, so such an entry runs nothing: its arms call nothing, its name's method-edit row is its
   method's, and its cell reads are read by none but a Method's maker that captures it. A method the C does not write
   is no such entry: an undef by a run-time name still takes it away, and the readers that count its calls keep them,
   as they keep any code's of the program's. */
int scope_entry_unwritten(Compiler *c, const Scope *s) {
  return s && s->entry != ENTRY_NONE && !scope_written(c, s);
}
int scope_needs_proc_form(Compiler *c, int s) {
  int pf = scope_proc_form_of(c, s);
  return pf >= 0 && proc_form_live(c, pf);   /* a clone that is not emitted is not called */
}
/* A module whose instance methods a TOP-LEVEL `include` makes callable: the
   bare-call path emits a direct call to the module's own function, so that
   function has to exist even though including the module into a class also
   copied it away (#3795). */
/* Whether method `mi`'s own body reads or writes an instance variable, in any
   form: a multiple-assignment target and `&&=` included. The top-level
   include path asks it twice, to inline and to refuse, and the two lists it
   replaced drifted apart once already. */
int scope_uses_ivars(Compiler *c, int mi) {
  const NodeTable *nt = c->nt;
  for (int nid = 0; nid < nt->count; nid++) {
    if (c->nscope[nid] != mi) continue;
    switch (nt_kind(nt, nid)) {
      case NK_InstanceVariableReadNode: case NK_InstanceVariableWriteNode:
      case NK_InstanceVariableOperatorWriteNode: case NK_InstanceVariableOrWriteNode:
      case NK_InstanceVariableAndWriteNode: case NK_InstanceVariableTargetNode:
        return 1;
      default: break;
    }
  }
  return 0;
}

int scope_has_callable_symbol(Compiler *c, int s) {
  if (s < 0 || s >= c->nscopes) return 0;
  Scope *sc = &c->scopes[s];
  return comp_scope_may_run(c, s) && !sc->yields && !scope_is_shadowed(c, s);
}
/* What a keyword flag's value says at compile time: 1 for a literal Ruby
   treats as true (true, a number, a String, a Symbol, a container -- any
   literal but false and nil), 0 for false or nil, -1 when only the run time
   knows. A flag such as `chomp:` was read as true for the TrueNode kind
   alone, so `chomp: 1` did not chomp. */
static int kw_flag_static(Compiler *c, int node) {
  const char *t = node >= 0 ? nt_type(c->nt, node) : NULL;
  NodeKind k = nt_kind(c->nt, node);
  if (!t) return 0;
  if (k == NK_FalseNode || k == NK_NilNode) return 0;
  if (k == NK_TrueNode || k == NK_IntegerNode || k == NK_FloatNode ||
      k == NK_StringNode || k == NK_InterpolatedStringNode ||
      k == NK_SymbolNode || k == NK_ArrayNode || k == NK_HashNode ||
      k == NK_RegularExpressionNode || k == NK_RangeNode)
    return 1;
  return -1;
}
/* The C truth of a keyword flag into `out`: "1"/"0" from kw_flag_static, or
   the run-time test in parentheses. An absent flag is "0". */
void emit_kw_flag(Compiler *c, int node, Buf *out) {
  int f = kw_flag_static(c, node);
  if (f >= 0) { buf_printf(out, "%d", f); return; }
  buf_puts(out, "("); emit_cond(c, node, out); buf_puts(out, ")");
}
int struct_kwarg_value(Compiler *c, int kwh, const char *name) {
  const NodeTable *nt = c->nt;
  int n = 0;
  const int *els = nt_arr(nt, kwh, "elements", &n);
  for (int i = 0; i < n; i++) {
    if (nt_kind(nt, els[i]) != NK_AssocNode) continue;
    int key = nt_ref(nt, els[i], "key");
    if (key >= 0 && nt_kind(nt, key) == NK_SymbolNode) {
      if (nt_str_is(nt, key, "value", name)) return nt_ref(nt, els[i], "value");
    }
  }
  return -1;
}
int eq_family(TyKind t) {
  if (ty_is_numeric(t)) return 1;
  if (t == TY_STRING) return 2;
  if (t == TY_BOOL) return 3;
  if (t == TY_SYMBOL) return 4;
  if (t == TY_RANGE) return 5;
  if (t == TY_FLOAT_RANGE) return 6;
  if (t == TY_STR_RANGE) return 7;
  if (t == TY_TIME_RANGE) return 8;
  if (t == TY_OBJ_RANGE) return 9;
  return 0;
}
/* Is module `mod` included or prepended by class/module `k`, directly or
   through another mixed-in module? Consults the load record as well as
   analysis's included_mods / prepended_mods.
   Returns 1 (definitely), -1 (conditionally / may not run), or 0 (no). */
static int tmc_includes(const Compiler *c, int k, int mod) {
  if (k < 0 || k >= c->nclasses || mod < 0 || mod >= c->nclasses) return 0;
  unsigned char sbuf[256];
  int wbuf[512];
  unsigned char wsbuf[512];
  int nc = c->nclasses;
  unsigned char *seen = nc <= 256 ? (memset(sbuf, 0, (size_t)nc), sbuf) : sp_xcalloc((size_t)nc, 1);
  int *work = nc <= 256 ? wbuf : sp_xmalloc(sizeof(int) * (size_t)(2 * nc));
  unsigned char *wsure = nc <= 256 ? wsbuf : sp_xmalloc((size_t)(2 * nc));
  int top = 0, uncertain = 0, definite = 0;
  seen[k] = 2;
  work[top] = k; wsure[top++] = 1;
  while (top > 0 && !definite) {
    int cur = work[--top];
    int csure = wsure[top];
    int nmx = 0;
    const LrMixin *mx = elab_class_mixins((Compiler *)c, cur, &nmx);
    for (int i = 0; i < nmx; i++) {
      if (mx[i].kind != LR_INCLUDE && mx[i].kind != LR_PREPEND) continue;
      int x = elab_mixin_module((Compiler *)c, &mx[i]);
      int nsure = csure && mx[i].applied && !mx[i].cond && !mx[i].may && !mx[i].unplaced;
      /* (a builtin class's reopening that may not run: the class is there either way) */
      if (nsure && c->classes[cur].name && is_builtin_reopen_name(c->classes[cur].name) && elab_point_may((Compiler *)c, mx[i].node))
        nsure = 0;
      if (x == mod) {
        if (nsure) { definite = 1; break; }
        uncertain = 1;
      } else if (x >= 0 && x < nc) {
        unsigned char need = nsure ? 2 : 1;
        if (seen[x] < need) { seen[x] = need; work[top] = x; wsure[top++] = (unsigned char)nsure; }
      }
    }
    if (definite) break;
    const ClassInfo *ci = &c->classes[cur];
    for (int m = 0; m < ci->nincluded_mods; m++) {
      int x = ci->included_mods[m];
      int in_rec = 0;
      for (int i = 0; i < nmx; i++)
        if (mx[i].kind == LR_INCLUDE && elab_mixin_module((Compiler *)c, &mx[i]) == x) { in_rec = 1; break; }
      if (in_rec) continue;
      if (x == mod) {
        if (csure) { definite = 1; break; }
        uncertain = 1;
      } else if (x >= 0 && x < nc) {
        unsigned char need = csure ? 2 : 1;
        if (seen[x] < need) { seen[x] = need; work[top] = x; wsure[top++] = (unsigned char)csure; }
      }
    }
    if (definite) break;
    for (int m = 0; m < ci->nprepended_mods; m++) {
      int x = ci->prepended_mods[m];
      int in_rec = 0;
      for (int i = 0; i < nmx; i++)
        if (mx[i].kind == LR_PREPEND && elab_mixin_module((Compiler *)c, &mx[i]) == x) { in_rec = 1; break; }
      if (in_rec) continue;
      if (x == mod) {
        if (csure) { definite = 1; break; }
        uncertain = 1;
      } else if (x >= 0 && x < nc) {
        unsigned char need = csure ? 2 : 1;
        if (seen[x] < need) { seen[x] = need; work[top] = x; wsure[top++] = (unsigned char)csure; }
      }
    }
  }
  if (seen != sbuf) free(seen);
  if (work != wbuf) free(work);
  if (wsure != wsbuf) free(wsure);
  return definite ? 1 : (uncertain ? -1 : 0);
}
/* Is program module `cn` among the ancestors of the builtin class `self_cls`
   by way of a program reopening of it or of a builtin ancestor (`class Hash;
   include DeepMergeable; end`, `class Numeric; include M; end`, `module
   Enumerable; include M; end`)? Returns 1 (definitely), -1 (maybe), 0 (no). */
static int tmc_prog_module_in_builtin(Compiler *c, const char *self_cls, int mod) {
  if (mod < 0 || mod >= c->nclasses || !comp_class_is_module(c, &c->classes[mod])) return 0;
  const char *chain[8]; int n = 0;
  chain[n++] = self_cls;
  if (sp_streq(self_cls, "Integer") || sp_streq(self_cls, "Float") ||
      sp_streq(self_cls, "Complex") || sp_streq(self_cls, "Rational")) chain[n++] = "Numeric";
  if (sp_streq(self_cls, "Array") || sp_streq(self_cls, "Hash") || sp_streq(self_cls, "Range") ||
      sp_streq(self_cls, "Enumerator")) chain[n++] = "Enumerable";
  if (sp_streq(self_cls, "String") || sp_streq(self_cls, "Symbol") || sp_streq(self_cls, "Time") ||
      (n > 1 && sp_streq(chain[1], "Numeric"))) chain[n++] = "Comparable";
  chain[n++] = "Object";
  chain[n++] = "Kernel";
  int uncertain = 0;
  for (int i = 0; i < n; i++) {
    int k = comp_builtin_class_named(c, chain[i]);
    if (k < 0) continue;
    int r = tmc_includes(c, k, mod);
    if (r == 1) return 1;
    if (r < 0) uncertain = 1;
  }
  return uncertain ? -1 : 0;
}
/* Does class k mix in program module mod only through its prepends (the record's, or analysis's where the record
   does not hold the mixin)? 1 also where the record may not have run the mixin. */
static int class_prepends_module(Compiler *c, int k, int mod) {
  int nmx = 0;
  const LrMixin *mx = elab_class_mixins(c, k, &nmx);
  for (int i = 0; i < nmx; i++) {
    if (mx[i].kind != LR_PREPEND) continue;
    int x = elab_mixin_module(c, &mx[i]);
    if (x < 0 || x >= c->nclasses || x == mod || tmc_includes(c, x, mod) != 0) return 1;
  }
  const ClassInfo *ci = &c->classes[k];
  for (int i = 0; i < ci->nprepended_mods; i++) {
    int x = ci->prepended_mods[i];
    if (x < 0 || x >= c->nclasses || x == mod || tmc_includes(c, x, mod) != 0) return 1;
  }
  return 0;
}
/* See codegen_internal.h. */
int module_on_class_object_path(Compiler *c, int mod, int object_own, int module_recv) {
  if (mod < 0 || mod >= c->nclasses || !comp_class_is_module(c, &c->classes[mod])) return 0;
  int maybe = 0;
  for (int k = 0; k < c->nclasses; k++) {
    const char *n = c->classes[k].name;
    /* (Class's reopening is a module of its own, CLASS_REOPEN_NAME) */
    int creo = k == comp_core_class(c, CORE_CLASS_REOPEN);
    if (!n || (!creo && builtin_class_id(n) == 0 && !class_is_builtin_class_reopen(c, k))) continue;
    int inc = tmc_includes(c, k, mod);
    if (inc == 0) continue;
    int slot = creo ? CORE_CLASS_REOPEN : c->classes[k].core_slot;
    /* (a builtin no class object descends from, String or Array, is off the path) */
    int on = 0;
    if (slot == CORE_OBJECT) on = !object_own || class_prepends_module(c, k, mod);
    else if (slot == CORE_KERNEL || slot == CORE_BASIC_OBJECT) on = !object_own;
    /* (a module is no instance of Class) */
    else if ((slot == CORE_CLASS || slot == CORE_CLASS_REOPEN) && module_recv) continue;
    else on = slot < 0 || slot == CORE_CLASS || slot == CORE_MODULE || slot == CORE_CLASS_REOPEN;
    /* (a mixin into Class under a condition, `class Class; include Q if ...; end`, may not run: 2, unless another
       one places it. Under a condition into Object, Kernel or Module it counts as run, as before) */
    if (on && (inc > 0 || (slot != CORE_CLASS && slot != CORE_CLASS_REOPEN))) return 1;
    if (on) maybe = 1;
  }
  return maybe ? 2 : 0;
}
/* Is program module `mod` mixed into some builtin class (or builtin
   module) by a reopening of it, directly or through another module? */
int builtin_reopen_includes_module(Compiler *c, int mod) {
  if (mod < 0 || mod >= c->nclasses || !comp_class_is_module(c, &c->classes[mod])) return 0;
  for (int k = 0; k < c->nclasses; k++) {
    const char *n = c->classes[k].name;
    if (!n || (builtin_class_id(n) == 0 && !class_is_builtin_class_reopen(c, k))) continue;
    if (tmc_includes(c, k, mod) != 0) return 1;
  }
  return 0;
}
/* The ancestry cell a call's include or prepend writes, 0 for none. Once the load's mixins ran (sp_anc_left is 0) one
   that a hook asks about is as good as fixed: g_anc_form 1 leaves such a cell out, 2 is the form for the load itself. */
static int g_anc_form;
static int module_has_load_mixin(Compiler *c, int mod);
static int mixin_open_cell(Compiler *c, const LrMixin *m) {
  int cell = m->node >= 0 ? (int)nt_int(c->nt, m->node, "mixin_anc_cell", 0) : 0;
  return cell && g_anc_form == 1 && nt_int(c->nt, m->node, "mixin_anc_load", 0) ? 0 : cell;
}
/* A test of a value against module mod, written by emit(ud): where a mixin of the load brings mod, the fixed test behind
   the load's count, the cells' ahead of it. 0 where one form does (the caller writes it). */
int emit_anc_forms(Compiler *c, int mod, int (*emit)(Compiler *, void *, Buf *), void *ud, Buf *b, int *wrote) {
  if (g_anc_form || !module_has_guarded_mixin(c, mod) || !module_has_load_mixin(c, mod)) return 0;
  Buf t = {0};
  g_anc_form = 1;
  int ok = emit(c, ud, &t);
  g_anc_form = 2;
  if (ok) {
    buf_printf(b, "(SP_LIKELY(!sp_anc_left) ? (%s) : (", t.p ? t.p : "0");
    ok = emit(c, ud, b);
    buf_puts(b, "))");
  }
  g_anc_form = 0;
  free(t.p);
  *wrote = ok;
  return 1;
}
/* Is program module `mod` brought into any class by a guarded (conditional or
   method-body) include or prepend (with a mixin_anc_cell)? */
int module_has_guarded_mixin(Compiler *c, int mod) {
  if (!c->n_prepend_cells || mod < 0 || mod >= c->nclasses ||
      !comp_class_is_module(c, &c->classes[mod])) return 0;
  for (int ci = 0; ci < c->nclasses; ci++) {
    int nmx = 0;
    const LrMixin *mx = elab_class_mixins(c, ci, &nmx);
    for (int i = 0; i < nmx; i++) {
      if (mx[i].kind != LR_INCLUDE && mx[i].kind != LR_PREPEND) continue;
      if (!mixin_open_cell(c, &mx[i])) continue;
      int em = elab_mixin_module(c, &mx[i]);
      if (em >= 0 && cplan_mod_reaches(c, em, mod)) return 1;
    }
  }
  return 0;
}
/* ...by one of the load's ("mixin_anc_load")? */
static int module_has_load_mixin(Compiler *c, int mod) {
  for (int ci = 0; ci < c->nclasses; ci++) {
    int nmx = 0;
    const LrMixin *mx = elab_class_mixins(c, ci, &nmx);
    for (int i = 0; i < nmx; i++) {
      if (mx[i].node < 0 || (mx[i].kind != LR_INCLUDE && mx[i].kind != LR_PREPEND) || !nt_int(c->nt, mx[i].node, "mixin_anc_load", 0)) continue;
      int em = elab_mixin_module(c, &mx[i]);
      if (em >= 0 && cplan_mod_reaches(c, em, mod)) return 1;
    }
  }
  return 0;
}
/* ...into class k, or a superclass, so that whether an instance of k is one of `mod` is the run's to tell? */
int class_module_guarded(Compiler *c, int k, int mod) {
  if (!c->n_prepend_cells || !comp_class_is_module(c, &c->classes[mod])) return 0;
  for (int p = k, d = 0; p >= 0 && p < c->nclasses && d < c->nclasses; p = c->classes[p].parent, d++) {
    int nmx = 0;
    const LrMixin *mx = elab_class_mixins(c, p, &nmx);
    for (int i = 0; i < nmx; i++) {
      if ((mx[i].kind != LR_INCLUDE && mx[i].kind != LR_PREPEND) || !mixin_open_cell(c, &mx[i])) continue;
      int em = elab_mixin_module(c, &mx[i]);
      if (em >= 0 && cplan_mod_reaches(c, em, mod)) return 1;
    }
    if (p == c->classes[p].parent) break;
  }
  return 0;
}
/* Is class entry `cid` the program's reopening of a builtin module
   (`module Comparable; def m; end`)? A builtin value (an Integer, a
   String, an Array) carries no program class id, so an is_a? or a `when`
   on that entry must also ask the runtime, which knows the builtin
   classes that include the module. A program's own module of the same
   leaf name in another module (`Ns::Comparable`) is not one. */
int class_is_builtin_module_reopen(Compiler *c, int cid) {
  if (cid < 0 || cid >= c->nclasses || !comp_class_is_module(c, &c->classes[cid])) return 0;
  const char *qn = class_ruby_name(c, cid);
  return qn && is_builtin_module_name(qn) && builtin_class_id(qn) != 0;
}
/* Is class entry `cid` the program's reopening of a builtin class
   (`class Module; def m; end`, Method, BasicObject, Data)? Its values
   (String, a Method, 5) carry the builtin's own tag or id, never the
   entry's, so an is_a?, an instance_of? or a `when` on that entry must also
   ask the runtime, by the class's Ruby name (Process::Status, not Status),
   as for a builtin module (class_is_builtin_module_reopen). A program's own
   class of the same leaf name in another module (`Ns::Method`) is not one,
   and neither is a constant the program assigns (`Data = Struct.new(:a)`,
   `BasicObject = Class.new`): only a `class` header reopens. */
int class_is_builtin_class_reopen(Compiler *c, int cid) {
  if (cid < 0 || cid >= c->nclasses) return 0;
  int def = c->classes[cid].def_node;
  if (def >= 0 && nt_kind(c->nt, def) != NK_ClassNode) return 0;
  if (def < 0 && (comp_class_in_namespace(c, cid) || c->classes[cid].is_singleton_of ||
                  comp_class_is_module(c, &c->classes[cid]))) return 0;
  const char *qn = class_ruby_name(c, cid);
  return qn && is_builtin_class_name(qn);
}
int ty_matches_class(Compiler *c, TyKind t, const char *cn, int mod, int exact) {
  if (t == TY_METHOD) {
    if (mod >= 0 && mod < c->nclasses &&
        !class_is_builtin_class_reopen(c, mod) && !class_is_builtin_module_reopen(c, mod)) {
      if (exact) return 0;
      int m1 = tmc_prog_module_in_builtin(c, "Method", mod);
      int m2 = tmc_prog_module_in_builtin(c, "UnboundMethod", mod);
      return m1 == m2 ? m1 : -1;
    }
    if (cn && (sp_streq(cn, "Method") || sp_streq(cn, "UnboundMethod"))) return -1;
    if (exact) return 0;
    if (is_object_root(cn)) return 1;
    int m1 = tmc_prog_module_in_builtin(c, "Method", mod);
    int m2 = tmc_prog_module_in_builtin(c, "UnboundMethod", mod);
    return m1 == m2 ? m1 : -1;
  }
  const char *self_cls = NULL;
  switch (t) {
  case TY_STRING: self_cls = "String"; break;
  case TY_INT: case TY_BIGINT: self_cls = "Integer"; break;
  case TY_FLOAT: self_cls = "Float"; break;
  case TY_SYMBOL: self_cls = "Symbol"; break;
  case TY_RANGE: case TY_FLOAT_RANGE: case TY_STR_RANGE: case TY_TIME_RANGE: case TY_OBJ_RANGE: self_cls = "Range"; break;
  case TY_NIL: self_cls = "NilClass"; break;
  case TY_BOOL: self_cls = "Boolean"; break; /* true/false split handled at call site */
  case TY_FIBER: self_cls = "Fiber"; break;
  case TY_THREAD: self_cls = "Thread"; break;
  case TY_QUEUE: self_cls = "Queue"; break;
  case TY_MUTEX: self_cls = "Mutex"; break;
  case TY_CONDVAR: self_cls = "ConditionVariable"; break;
  case TY_ENUMERATOR: self_cls = "Enumerator"; break;
  case TY_TIME: self_cls = "Time"; break;
  case TY_COMPLEX: self_cls = "Complex"; break;
  case TY_RATIONAL: self_cls = "Rational"; break;
  case TY_REGEX: self_cls = "Regexp"; break;
  case TY_MATCHDATA: self_cls = "MatchData"; break;
  case TY_PROC: self_cls = "Proc"; break;
  case TY_RANDOM: self_cls = "Random"; break;
  case TY_IO: self_cls = "IO"; break;
  case TY_OPENSTRUCT: self_cls = "OpenStruct"; break;
  default: break;
  }
  if (ty_is_array(t)) self_cls = "Array";
  else if (ty_is_hash(t)) self_cls = "Hash";
  if (!self_cls) return -1;
  /* A program class/module that is not a top-level reopened builtin (e.g.
     `Box::String`, `N::Integer`, `BasicObject = Class.new`) must not match
     builtin scalar types by leaf name; only a program module actually mixed
     into `self_cls` can match. */
  if (mod >= 0 && mod < c->nclasses &&
      !class_is_builtin_class_reopen(c, mod) && !class_is_builtin_module_reopen(c, mod))
    return exact ? 0 : tmc_prog_module_in_builtin(c, self_cls, mod);
  if (cn && !strncmp(cn, "Thread::", 8) && is_thread_class_name(cn + 8)) cn += 8;
  /* one type, two classes told apart by the object: a Monitor is a Mutex
     with its reentrant flag on, a SizedQueue a Queue with a bound */
  if (t == TY_MUTEX && sp_feature_enabled("monitor") && (sp_streq(cn, "Mutex") || sp_streq(cn, "Monitor"))) return -1;
  if (t == TY_QUEUE && (sp_streq(cn, "SizedQueue") || (exact && sp_streq(cn, "Queue")))) return -1;
  if (sp_streq(cn, self_cls)) return 1;
  if (exact) return 0;
  if (is_object_root(cn)) return 1;
  if (sp_streq(cn, "Comparable") && (t == TY_STRING || t == TY_INT || t == TY_BIGINT ||
                                     t == TY_FLOAT || t == TY_SYMBOL || t == TY_TIME ||
                                     t == TY_COMPLEX || t == TY_RATIONAL)) return 1;
  if (sp_streq(cn, "Numeric") && (ty_is_numeric(t) ||
                                  t == TY_COMPLEX || t == TY_RATIONAL)) return 1;
  if (sp_streq(cn, "Enumerable") && (ty_is_array(t) || ty_is_hash(t) || t == TY_RANGE || t == TY_FLOAT_RANGE || t == TY_STR_RANGE ||
                                     t == TY_TIME_RANGE || t == TY_OBJ_RANGE ||
                                     t == TY_ENUMERATOR)) return 1;
  /* a program module the program mixed into this builtin by reopening it */
  int bm = tmc_prog_module_in_builtin(c, self_cls, mod);
  if (bm != 0) return bm;
  return 0;
}

/* `if (frozen) raise FrozenError` guard preceding an ivar store on a
   freeze-observed class ("can't modify frozen <Name>: <inspect>"); emits
   nothing when instances of the class are never frozen. `selfexpr` is a C
   expression for the instance pointer, evaluated twice (bind a temp first
   when it has effects). */
void emit_frozen_obj_guard(Compiler *c, int cid, const char *selfexpr, Buf *b) {
  if (cid < 0 || cid >= c->nclasses) return;
  if (c->classes[cid].is_value_type) return;
  /* a method a subclass inherits writes the subclass's instance too: one only
     the subclass freezes is frozen there (Base#memo on a frozen Child) */
  int below = 0, observed = c->classes[cid].freeze_observed;
  for (int j = 0; j < c->nclasses; j++)
    if (j != cid && is_descendant(c, j, cid)) { below = 1; observed |= c->classes[j].freeze_observed; }
  if (!observed) return;
  const char *rn = class_ruby_name(c, cid) ? class_ruby_name(c, cid) : c->classes[cid].name;
  /* an exception subclass's struct has no cls_id: its name is the cls_name the raise machinery reads,
     and the receiver is boxed as the sp_Exception it is, whose class that name gives
     (emit_obj_self_box): boxed as cid, a subclass's instance answered cid's class */
  if (below && class_is_exc_subclass(c, cid)) {
    buf_printf(b, "if (sp_gc_is_frozen((void *)%s)) sp_raise_frozen_obj(sp_box_obj((void *)%s, SP_BUILTIN_EXCEPTION), "
                  "sp_str_concat3((&(\"\\xff\" \"can't modify frozen \")[1]), ((sp_Exception *)(%s))->cls_name, (&(\"\\xff\" \"\")[1]))); ",
               selfexpr, selfexpr, selfexpr);
    return;
  }
  /* the receiver may be a subclass's: its own class names it, as CRuby's message does */
  if (below && c->classes[cid].ary_root <= 0) {
    buf_printf(b, "if (sp_gc_is_frozen((void *)%s)) sp_raise_frozen_obj(sp_box_obj((void *)%s, (int)(%s)->cls_id), "
                  "sp_str_concat3((&(\"\\xff\" \"can't modify frozen \")[1]), sp_class_to_s(((sp_Class){(int)(%s)->cls_id, NULL})), (&(\"\\xff\" \"\")[1]))); ",
               selfexpr, selfexpr, selfexpr, selfexpr);
    return;
  }
  /* an Array subclass instance is frozen as its Array is (#7449); a Hash
     subclass instance, as its Hash is, by the header bit, and a String
     subclass instance as its String handle is, by the same bit */
  if (c->classes[cid].ary_root > 0 && !c->classes[cid].ary_hash && !c->classes[cid].ary_str && !c->classes[cid].ary_time && !c->classes[cid].ary_range) buf_printf(b, "if ((%s)->ary.frozen) ", selfexpr);
  else buf_printf(b, "if (sp_gc_is_frozen((void *)%s)) ", selfexpr);
  buf_printf(b,
      "sp_raise_frozen_obj(sp_box_obj((void *)%s, %d), (&(\"\\xff\" \"can't modify frozen %s\")[1])); ",
      selfexpr, cid, rn);
}

/* `_t<tmp>` when the node was already evaluated into that temp, or the
   node itself when tmp is -1. */
void emit_node_or_tmp(Compiler *c, int node, int tmp, Buf *b) {
  if (tmp >= 0) buf_printf(b, "_t%d", tmp);
  else emit_expr(c, node, b);
}
/* Root a variable whose C type came from a TyKind. A boxed-poly variable is
   an sp_RbVal, whose first word is a tag rather than a pointer, so it has to
   be rooted through the rbval macro -- rooting it as a raw pointer hands the
   mark walker a small integer and segfaults under GC pressure. Sites that
   emit a temp from a type the inference chose keep getting this wrong one at
   a time, so they go through here; a site that names its variable takes the
   `_var` form, and one that emits around the root asks `ty_gc_rootable`
   first. */
void emit_gc_root_var_pfx_h(Compiler *c, TyKind t, int handle, const char *pfx,
                            const char *name, Buf *b) {
  if (!name || !ty_gc_rootable(c, t)) return;
  if (!pfx) pfx = "";
  /* a bytes String slot takes the string form: a builder's buffer (marker 0xfd)
     is kept alive by the handle in front of it, which only sp_mark_string
     reaches; a handle slot (sp_String *) is rooted directly as an object ptr. */
  if (t == TY_POLY) buf_printf(b, "SP_GC_ROOT_RBVAL(%s%s);", pfx, name);
  else if (t == TY_STRING && !handle) buf_printf(b, "SP_GC_ROOT_STR(%s%s);", pfx, name);
  else buf_printf(b, "SP_GC_ROOT(%s%s);", pfx, name);
}
void emit_gc_root_var_h(Compiler *c, TyKind t, int handle, const char *name, Buf *b) {
  emit_gc_root_var_pfx_h(c, t, handle, "", name, b);
}
void emit_gc_root_var(Compiler *c, TyKind t, const char *name, Buf *b) {
  emit_gc_root_var_h(c, t, 0, name, b);
}
/* stmt_may_rebind_local's walk over one statement: each local name the
   subtree at `id` writes, targets or takes as a block or method parameter
   goes into names[], each node reached is marked as the statement's, and the
   answer is 1 when it binds a local it cannot name: a numbered parameter, or
   a parameter-like node of a kind the node table does not list (an `it`
   parameter) with no name. A listed node is named by its kind; an unlisted
   one that carries a name counts as binding it. */
static int stmt_wr_walk(Compiler *c, int stmt, int id, const char ***names, int *n, int *cap) {
  const NodeTable *nt = c->nt;
  if (id < 0) return 0;
  if (id < c->stmt_wr.cap) c->stmt_wr.mark[id] = stmt;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_NumberedParametersNode || k == NK_ItParametersNode) return 1;
  int lv_bind = nt_is_lvar_write_kind(k);
  int param = k == NK_RequiredParameterNode || k == NK_OptionalParameterNode ||
              k == NK_RestParameterNode || k == NK_KeywordRestParameterNode ||
              k == NK_OptionalKeywordParameterNode || k == NK_BlockParameterNode;
  /* a kind read by its type name: NK_NONE, and the kinds that had no
     enumerator when this was written and carry a name (a block-local
     variable, an operator write's reader, a required keyword) or are a
     parameter with none (`...`, `**nil`) */
  if (k == NK_NONE || k == NK_BlockLocalVariableNode || k == NK_CallOperatorWriteNode ||
      k == NK_ForwardingParameterNode || k == NK_NoKeywordsParameterNode ||
      k == NK_RequiredKeywordParameterNode) {
    const char *ty = nt_type(nt, id);
    if (!ty) return 0;
    if (nt_str(nt, id, "name")) param = 1;
    else if (strstr(ty, "Parameter")) return 1;
  }
  if (lv_bind || param) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm && lv_bind) return 1;
    if (nm) {
      if (*n + 1 >= *cap) {
        *cap = *cap ? *cap * 2 : 8;
        *names = sp_xrealloc(*names, sizeof **names * (size_t)*cap);
      }
      (*names)[(*n)++] = nm;
    }
  }
  int opaque = 0;
  { int _ch; for (NtChildIter _ci = nt_children(nt, id); nt_child_next(nt, &_ci, &_ch); ) opaque |= stmt_wr_walk(c, stmt, _ch, names, n, cap); }
  return opaque;
}

/* See codegen_internal.h. The statement's names are collected on its first
   question and kept, so each statement is walked once however many temps
   ask about it. */
int stmt_may_rebind_local(Compiler *c, int stmt, int read, const char *name) {
  if (stmt < 0 || read < 0 || !name) return 1;
  int need = c->nt->count;
  if (stmt >= need || read >= need) return 1;
  if (need > c->stmt_wr.cap) {
    int cap = need + need / 2 + 64;
    c->stmt_wr.state = sp_xrealloc(c->stmt_wr.state, (size_t)cap);
    c->stmt_wr.names = sp_xrealloc(c->stmt_wr.names,
                                   sizeof *c->stmt_wr.names * (size_t)cap);
    c->stmt_wr.mark = sp_xrealloc(c->stmt_wr.mark,
                                  sizeof *c->stmt_wr.mark * (size_t)cap);
    for (int i = c->stmt_wr.cap; i < cap; i++) { c->stmt_wr.state[i] = 0; c->stmt_wr.names[i] = NULL; c->stmt_wr.mark[i] = -1; }
    c->stmt_wr.cap = cap;
  }
  if (!c->stmt_wr.state[stmt]) {
    const char **names = NULL; int n = 0, ncap = 0;
    int opaque = stmt_wr_walk(c, stmt, stmt, &names, &n, &ncap);
    if (!names) names = sp_xcalloc(1, sizeof *names);
    else names[n] = NULL;
    c->stmt_wr.names[stmt] = names;
    c->stmt_wr.state[stmt] = opaque ? 2 : 1;
  }
  if (c->stmt_wr.state[stmt] == 2) return 1;
  /* a read outside the statement (an inlined body spliced into it) is
     bound by code the walk did not see */
  if (c->stmt_wr.mark[read] != stmt) return 1;
  for (const char **q = c->stmt_wr.names[stmt]; q && *q; q++)
    if (sp_streq(*q, name)) return 1;
  return 0;
}

/* Append the root to an operand declaration. Report whether the binder
   can publish an owner for this storage, including embedded references. */
int emit_operand_root(Compiler *c, TyKind type, int handle, int tmp, Buf *b) {
  if (!ty_gc_holds_refs(c, type)) return 0;
  char name[24]; snprintf(name, sizeof name, "_t%d", tmp);
  buf_puts(b, " ");
  emit_gc_root_var_refs_h(c, type, handle, name, b);
  return 1;
}

void emit_gc_root_tmp_h(Compiler *c, TyKind t, int handle, int tmp, Buf *b) {
  char name[24]; snprintf(name, sizeof name, "_t%d", tmp);
  emit_gc_root_var_h(c, t, handle, name, b);
}
void emit_gc_root_tmp(Compiler *c, TyKind t, int tmp, Buf *b) {
  emit_gc_root_tmp_h(c, t, 0, tmp, b);
}
/* Whether a variable of this kind takes a root at all. A value-type object
   lives in the variable itself, not behind it: rooting one hands the mark
   walker the struct's first field. */
int ty_gc_rootable(Compiler *c, TyKind t) {
  return needs_root(t) && !comp_ty_value_obj(c, t);
}
/* Whether a temp of this kind holds a reference a collection has to see:
   one ty_gc_rootable takes, or one of the by-value kinds that carry
   Strings inside -- a String Range's two ends, a value object's String
   fields (a keyword value keeps the by-value layout). declare_local_named
   roots a local of those kinds field by field. */
int ty_gc_holds_refs(Compiler *c, TyKind t) {
  if (ty_gc_rootable(c, t) || t == TY_STR_RANGE) return 1;
  if (!comp_ty_value_obj(c, t)) return 0;
  ClassInfo *vc = &c->classes[ty_object_class(t)];
  for (int i = 0; i < vc->nivars; i++)
    if (comp_ivar_on(vc, i, IVS_INST) && vc->ivar_types[i] == TY_STRING) return 1;
  return 0;
}
/* Root a temp of a kind ty_gc_holds_refs answers: as emit_gc_root_tmp, or
   each String a by-value kind carries, the way declare_local_named roots
   a local of that kind. */
/* A by-value String Range owns two handle references. */
void emit_srange_marks(Compiler *c, const char *ref, Buf *b) {
  buf_printf(b, "  sp_gc_mark(%s.first);\n  sp_gc_mark(%s.last);\n", ref, ref);
}
static void emit_gc_root_var_refs_pfx_h(Compiler *c, TyKind t, int handle, const char *pfx,
                                        const char *name, Buf *b) {
  if (!name) return;
  if (!pfx) pfx = "";
  if (t == TY_STR_RANGE) {
    buf_printf(b, "SP_GC_ROOT_SRANGE(%s%s);", pfx, name);
    return;
  }
  if (!comp_ty_value_obj(c, t)) { emit_gc_root_var_pfx_h(c, t, handle, pfx, name, b); return; }
  ClassInfo *vc = &c->classes[ty_object_class(t)];
  const char *sep = "";
  for (int i = 0; i < vc->nivars; i++)
    if (comp_ivar_on(vc, i, IVS_INST) && (ty_is_string(vc->ivar_types[i]))) {
      buf_printf(b, "%sSP_GC_ROOT(%s%s.iv_%s);", sep, pfx, name, iv_c(vc->ivars[i] + 1));
      sep = " ";
    }
}
void emit_gc_root_var_refs_h(Compiler *c, TyKind t, int handle, const char *name, Buf *b) {
  emit_gc_root_var_refs_pfx_h(c, t, handle, "", name, b);
}
void emit_gc_root_tmp_refs_h(Compiler *c, TyKind t, int handle, int tmp, Buf *b) {
  char name[32]; snprintf(name, sizeof name, "_t%d", tmp);
  emit_gc_root_var_refs_pfx_h(c, t, handle, "", name, b);
}
void emit_gc_root_tmp_refs(Compiler *c, TyKind t, int tmp, Buf *b) {
  emit_gc_root_tmp_refs_h(c, t, 0, tmp, b);
}

static void emit_gc_root_lines_impl(Compiler *c, TyKind t, int handle, const char *pfx,
                                    const char *name, const char *indent_str, int indent_n, Buf *b) {
  if (!name || !ty_gc_holds_refs(c, t)) return;
  if (!pfx) pfx = "";
  if (comp_ty_value_obj(c, t)) {
    ClassInfo *vc = &c->classes[ty_object_class(t)];
    for (int i = 0; i < vc->nivars; i++)
      if (comp_ivar_on(vc, i, IVS_INST) && ty_is_string(vc->ivar_types[i])) {
        if (indent_str) buf_puts(b, indent_str); else emit_indent(b, indent_n);
        buf_printf(b, "SP_GC_ROOT(%s%s.iv_%s);\n", pfx, name, iv_c(vc->ivars[i] + 1));
      }
    return;
  }
  if (indent_str) buf_puts(b, indent_str); else emit_indent(b, indent_n);
  emit_gc_root_var_refs_pfx_h(c, t, handle, pfx, name, b);
  buf_puts(b, "\n");
}
void emit_gc_root_lv_lines(Compiler *c, TyKind t, int handle, const char *name,
                           const char *indent, Buf *b) {
  emit_gc_root_lines_impl(c, t, handle, "lv_", name, indent, 0, b);
}
void emit_gc_root_lv_lines_n(Compiler *c, TyKind t, int handle, const char *name,
                             int indent, Buf *b) {
  emit_gc_root_lines_impl(c, t, handle, "lv_", name, NULL, indent, b);
}
void emit_gc_root_tmp_lines_h(Compiler *c, TyKind t, int handle, int tmp, int indent, Buf *b) {
  char name[32]; snprintf(name, sizeof name, "_t%d", tmp);
  emit_gc_root_lines_impl(c, t, handle, "", name, NULL, indent, b);
}

void emit_root_new(Buf *b, const char *type, int t, const char *term) {
  buf_printf(b, "%s *_t%d = %s_new(); SP_GC_ROOT(_t%d);%s",
             type, t, type, t, term ? term : "");
}
void emit_root_new_kind(Buf *b, const char *kind, const char *suffix, int t, const char *term) {
  const char *suf = suffix ? suffix : "";
  buf_printf(b, "sp_%s%s *_t%d = sp_%s%s_new(); SP_GC_ROOT(_t%d);%s",
             kind, suf, t, kind, suf, t, term ? term : "");
}
void emit_root_ptr(Buf *b, const char *type, int t, const char *init, const char *term) {
  buf_printf(b, "%s *_t%d = %s; SP_GC_ROOT(_t%d);%s",
             type, t, init ? init : "NULL", t, term ? term : "");
}
void emit_root_ptr_kind(Buf *b, const char *kind, const char *suffix, int t, const char *init, const char *term) {
  const char *suf = suffix ? suffix : "";
  buf_printf(b, "sp_%s%s *_t%d = %s; SP_GC_ROOT(_t%d);%s",
             kind, suf, t, init ? init : "NULL", t, term ? term : "");
}
void emit_root_ptrf(Buf *b, const char *type, int t, const char *term, const char *init_fmt, ...) {
  buf_printf(b, "%s *_t%d = ", type, t);
  va_list ap; va_start(ap, init_fmt);
  buf_vappendf(b, init_fmt, ap);
  va_end(ap);
  buf_printf(b, "; SP_GC_ROOT(_t%d);%s", t, term ? term : "");
}
void emit_root_rbval(Buf *b, int t, const char *init, const char *term) {
  buf_printf(b, "sp_RbVal _t%d = %s; SP_GC_ROOT_RBVAL(_t%d);%s",
             t, init ? init : "sp_box_nil()", t, term ? term : "");
}
void emit_root_rbvalf(Buf *b, int t, const char *term, const char *init_fmt, ...) {
  buf_printf(b, "sp_RbVal _t%d = ", t);
  va_list ap; va_start(ap, init_fmt);
  buf_vappendf(b, init_fmt, ap);
  va_end(ap);
  buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d);%s", t, term ? term : "");
}
void emit_root_cstr(Buf *b, int t, const char *init, const char *term) {
  buf_printf(b, "const char *_t%d = %s; SP_GC_ROOT_STR(_t%d);%s",
             t, init ? init : "NULL", t, term ? term : "");
}
void emit_root_cstrf(Buf *b, int t, const char *term, const char *init_fmt, ...) {
  buf_printf(b, "const char *_t%d = ", t);
  va_list ap; va_start(ap, init_fmt);
  buf_vappendf(b, init_fmt, ap);
  va_end(ap);
  buf_printf(b, "; SP_GC_ROOT_STR(_t%d);%s", t, term ? term : "");
}
void emit_root_boxed_node(Compiler *c, int node, int t, const char *term, Buf *b) {
  buf_printf(b, "sp_RbVal _t%d = ", t);
  emit_boxed(c, node, b);
  buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d);%s", t, term ? term : "");
}
void emit_root_ptr_node(Compiler *c, const char *type, int node, int t, const char *term, Buf *b) {
  buf_printf(b, "%s *_t%d = ", type, t);
  emit_expr(c, node, b);
  buf_printf(b, "; SP_GC_ROOT(_t%d);%s", t, term ? term : "");
}
void emit_root_str_node(Compiler *c, int node, int path, int t, const char *term, Buf *b) {
  buf_printf(b, "const char *_t%d = ", t);
  if (path) emit_path_expr(c, node, b);
  else emit_str_expr(c, node, b);
  buf_printf(b, "; SP_GC_ROOT_STR(_t%d);%s", t, term ? term : "");
}

/* The arm has already declared _tN. Initialize it and keep it live
   until the end of the arm unless the binding owns this exact value. */
void emit_recv_rooted(Compiler *c, int recv, int t, TyKind type, Buf *b) {
  size_t mark = b->len;
  emit_expr(c, recv, b);
  int held = recv_read_held(c, recv, b->p ? b->p + mark : NULL);
  buf_puts(b, "; ");
  if (!held) {
    emit_gc_root_tmp_refs(c, type, t, b);
    buf_puts(b, " ");
  }
}

/* Keep each operand alive before the next operand's setup can allocate.
   A caller using contiguous temps needs a copy even for a held read.
   A caller accepting individual temps can use the owner's slot directly. */
int emit_rooted_arg_list(Compiler *c, const int *argv, int argc,
                         RootArgForm form, int *tmps, Buf *b) {
  TyKind storage = form == ROOT_ARG_BOXED ? TY_POLY : TY_STRING;
  void (*emit)(Compiler *, int, Buf *) = form == ROOT_ARG_BOXED ? emit_boxed :
                                        form == ROOT_ARG_PATH ? emit_path_expr : emit_str_expr;
  int first = g_tmp + 1;
  g_tmp += argc;
  for (int i = 0; i < argc; i++) {
    int node = argv[i], t = first + i;
    Buf pre = {0}, val = {0};
    emit_split_pre(c, node, emit, &pre, &val);
    if (pre.len) buf_puts(b, pre.p);
    const char *owner = view_held_text(node);
    int same = owner && val.p && sp_streq(owner, val.p);
    int reuse = tmps && same ? ran_first_temp_of(node) : -1;
    if (tmps) tmps[i] = reuse >= 0 ? reuse : t;
    if (reuse < 0) {
      emit_ctype(c, storage, b);
      buf_printf(b, " _t%d = %s; ", t, val.p);
      /* A conversion may allocate even when its input is held. */
      if (!same && !(owner && form == ROOT_ARG_BOXED && head_held_box(c, node))) {
        emit_gc_root_tmp(c, storage, t, b);
        buf_puts(b, " ");
      }
    }
    free(pre.p); free(val.p);
  }
  return first;
}

/* A fixed key list stays on the stack. Each key is held from the
   moment it is evaluated, including across all subsequent lookups. */
int emit_rooted_key_list(Compiler *c, const int *argv, int argc, Buf *b) {
  int keys = ++g_tmp;
  int *ta = sp_xcalloc((size_t)argc + 1, sizeof *ta);
  emit_rooted_arg_list(c, argv, argc, ROOT_ARG_BOXED, ta, b);
  buf_printf(b, "sp_RbVal _t%d[] = {", keys);
  for (int i = 0; i < argc; i++) buf_printf(b, "%s_t%d", i ? ", " : "", ta[i]);
  if (!argc) buf_puts(b, "sp_box_nil()");
  buf_puts(b, "}; ");
  free(ta);
  return keys;
}

/* Boxed key-list builtins also hold the receiver before their keys. */
void emit_rooted_key_call(Compiler *c, const char *fn, const char *recv,
                          const int *argv, int argc, Buf *b) {
  int tr = ++g_tmp;
  buf_puts(b, "({ ");
  emit_root_rbval(b, tr, recv, " ");
  int keys = emit_rooted_key_list(c, argv, argc, b);
  buf_printf(b, "%s(_t%d, %d, _t%d); })", fn, tr, argc, keys);
}

void emit_main_exit(Buf *b) {
  /* the helpers stay up through the hooks: a thread a hook starts needs one */
  if (g_cgp.uses_threads) buf_puts(b, "sp_sched_drain_runnable(); ");
  buf_puts(b, "_sp_main_rc = sp_at_exit_run(0); ");
  if (g_cgp.uses_threads) buf_puts(b, "sp_sched_drain(); ");
  buf_puts(b, "return; }\n");
}

BlockRetHome current_return_home(void) {
  return (BlockRetHome){
    .label = g_cg.fn.method_pr_label, .var = g_cg.fn.method_pr_var,
    .rt = g_cg.fn.ret_type, .rh = g_cg.fn.ret_handle, .ro = g_cg.fn.ret_oint,
    .exc = g_cg.fn.method_pr_exc_depth, .ens = g_cg.fn.method_pr_ensure_depth,
    .rsc = g_cg.fn.method_pr_rescue_depth, .set = 1
  };
}

void set_return_home(BlockRetHome home) {
  g_cg.fn.method_pr_label = home.label;
  g_cg.fn.method_pr_var = home.var;
  g_cg.fn.ret_type = home.rt;
  g_cg.fn.ret_handle = home.rh;
  g_cg.fn.ret_oint = home.ro;
  g_cg.fn.method_pr_exc_depth = home.exc;
  g_cg.fn.method_pr_ensure_depth = home.ens;
  g_cg.fn.method_pr_rescue_depth = home.rsc;
}

/* Whether an ensure region opened in the function being emitted (a
   begin..ensure, an inlined Mutex#synchronize, a select!/reject! loop) holds
   a deferred return value in its _retvN slot. A slot only exists for a kind
   with a C type to declare it with. VOID and UNKNOWN were excluded; TY_NIL
   was not, and emit_ctype has no name for it, so an ensure inside a
   nil-returning instantiation or a proc whose body ends in nil declared
   `void _retvN` and the build stopped (#4245). nil carries no value to
   defer, exactly like void. Object kinds are declared by emit_ctype through
   their class, which c_type_name does not name: asking it alone dropped
   every object-returning method to a bare `return;` out of a non-void C
   function, and the build stopped again. */
int ensure_region_has_retval(void) {
  return !ty_is_nil_void_or_unknown(g_cg.fn.ret_type) &&
         (ty_is_object(g_cg.fn.ret_type) || c_type_name(g_cg.fn.ret_type) != NULL);
}

void emit_retf_return(int eid, int has_retval, Buf *b) {
  if (g_cg.fn.c_ret_void && g_cg.fn.ret_type == TY_UNKNOWN && !g_cg.fn.in_file_top) { buf_printf(b, "if (_retf%d) { ", eid); emit_main_exit(b); }
  /* A fiber body is `static void`: returning the value there is a C
     constraint violation (GCC 14 rejects it), and the value had nowhere to
     go anyway -- a void function's caller cannot read it. Drop it and
     return, which is what the generated code already did in practice. */
  else if (has_retval && g_cg.fn.c_ret_void) buf_printf(b, "if (_retf%d) return;\n", eid);
  else if (has_retval) buf_printf(b, "if (_retf%d) return _retv%d;\n", eid, eid);
  else if (g_cg.fn.in_proc_body && g_cg.fn.res.var && g_cg.fn.res.poly)
    buf_printf(b, "if (_retf%d) { %s = sp_box_nil(); return 0; }\n", eid, g_cg.fn.res.var);
  else if (g_cg.fn.c_ret_void) buf_printf(b, "if (_retf%d) return;\n", eid);
  else if (g_cg.fn.ret_type == TY_POLY) buf_printf(b, "if (_retf%d) return sp_box_nil();\n", eid);
  else if (g_cg.fn.ret_type == TY_UNKNOWN) buf_printf(b, "if (_retf%d) return 0;\n", eid);
  /* a proc body's C function returns sp_int (the value rides
     _sp_proc_poly_ret), so a bare `return;` there is a mismatch the other
     way -- and leaves the returned int indeterminate. Its tail returns 0. */
  else if (g_cg.fn.in_proc_body) buf_printf(b, "if (_retf%d) return 0;\n", eid);
  else buf_printf(b, "if (_retf%d) return;\n", eid);
}

/* ---- The arity ArgumentError: one builder for every binder ----
   CRuby words a positional count its callee cannot take the same way
   whichever path bound the call (rb_arity_error_new): "wrong number of
   arguments (given G, expected E)", E being `N` for an exact count, `N..M`
   with optionals and `N+` past a rest -- and for a callee with required
   keywords argument_arity_error (vm_args.c) appends "; required keyword:
   k" / "; required keywords: k, j", naming every one of them whether the
   call supplied it or not. Each binder spelled its own copy, and the
   copies drifted: the splat and gather counts, lambdas and the poly arms
   left the keywords out. The counts the compiler knows are written here;
   those only the run time knows go through sp_raise_arity (lib/sp_exc.c),
   which takes the same suffix. max < 0 is no upper bound. */
void arity_expected(char *out, size_t n, int min, int max) {
  if (min == max) snprintf(out, n, "%d", min);
  else if (max < 0) snprintf(out, n, "%d+", min);
  else snprintf(out, n, "%d..%d", min, max);
}
void arity_message(char *out, size_t n, int given, int min, int max, const char *kw) {
  char exp[48];
  arity_expected(exp, sizeof exp, min, max);
  snprintf(out, n, "wrong number of arguments (given %d, expected %s%s)", given, exp, kw ? kw : "");
}
static int param_is_required_kw(const NodeTable *nt, int p) {
  return nt_kind(nt, p) == NK_RequiredKeywordParameterNode;
}
/* The required-keyword suffix of a parameter list: a def's ParametersNode or
   a block's BlockParametersNode. "" when it has none. */
void arity_kw_suffix(const Compiler *c, int params, char *out, size_t n) {
  const NodeTable *nt = c->nt;
  out[0] = 0;
  if (params >= 0 && nt_kind(nt, params) == NK_BlockParametersNode)
    params = nt_ref(nt, params, "parameters");
  if (params < 0) return;
  int nk = 0; const int *kws = nt_arr(nt, params, "keywords", &nk);
  int nreq = 0;
  for (int i = 0; i < nk; i++) if (param_is_required_kw(nt, kws[i])) nreq++;
  if (!nreq) return;
  size_t off = (size_t)snprintf(out, n, "; required keyword%s: ", nreq > 1 ? "s" : "");
  for (int i = 0, first = 1; i < nk && off < n; i++) {
    if (!param_is_required_kw(nt, kws[i])) continue;
    const char *kn = nt_str(nt, kws[i], "name") ? nt_wname(nt, kws[i]) : "?";
    off += (size_t)snprintf(out + off, n - off, "%s%s", first ? "" : ", ", kn);
    first = 0;
  }
}
/* The suffix of method (or block) scope `m`, read off its own definition. */
void scope_arity_kw_suffix(Compiler *c, const Scope *m, char *out, size_t n) {
  out[0] = 0;
  if (!m || m->def_node < 0) return;
  arity_kw_suffix(c, nt_ref(c->nt, m->def_node, "parameters"), out, n);
}
/* "missing keyword: :b" / "missing keywords: :b, :d" for method scope `m`
   called with no keyword: each required keyword of its definition. 0 when
   it has none. */
int scope_missing_kw_message(Compiler *c, const Scope *m, char *out, size_t n) {
  out[0] = 0;
  if (!m || m->def_node < 0) return 0;
  const NodeTable *nt = c->nt;
  int pn = nt_ref(nt, m->def_node, "parameters");
  if (pn >= 0 && nt_kind(nt, pn) == NK_BlockParametersNode) pn = nt_ref(nt, pn, "parameters");
  if (pn < 0) return 0;
  int nk = 0; const int *kws = nt_arr(nt, pn, "keywords", &nk);
  char names[400] = "";
  int count = 0;
  for (int i = 0; i < nk; i++) {
    if (!param_is_required_kw(nt, kws[i]) || !nt_str(nt, kws[i], "name")) continue;
    char ki[200];
    kw_key_inspect(nt_wname(nt, kws[i]), 1, ki, sizeof ki);
    kw_names_add(names, sizeof names, &count, ki);
  }
  if (!count) return 0;
  kw_error_message(out, n, "missing", count, names);
  return 1;
}
/* The raise of a count only the run time knows, the C expression `given`,
   as one statement. */
void emit_arity_raise(Buf *b, const char *given, int min, int max, const char *kw) {
  buf_printf(b, "sp_raise_arity(%s, %d, %d, ", given, min, max);
  if (kw && kw[0]) buf_printf(b, "\"%s\")", kw);
  else buf_puts(b, "NULL)");
}
/* The check and raise of such a count, as one statement. */
void emit_arity_check(Buf *b, const char *given, int min, int max, const char *kw) {
  buf_printf(b, "sp_arity_check(%s, %d, %d, ", given, min, max);
  if (kw && kw[0]) buf_printf(b, "\"%s\")", kw);
  else buf_puts(b, "NULL)");
}
/* Does method (or block) scope `m` say `**nil`? It refuses any keyword --
   CRuby's "no keywords accepted", ahead of its count -- where a method
   declaring no keyword parameter would take them as a positional Hash. */
int scope_refuses_keywords(Compiler *c, const Scope *m) {
  /* A `def w(...)` the __fwd_N model binds (a yielding parent reached by
     `super(...)` or `new(...)`) hands every keyword on to its target, which
     refuses them when it says `**nil`: the forwarder refuses them for it,
     as its synthesized keyword params would carry them nowhere. */
  for (int hops = 0; m && m->fwd_target1 > 0 && hops < 32; hops++) m = &c->scopes[m->fwd_target1 - 1];
  if (!m || m->def_node < 0) return 0;
  int pn = nt_ref(c->nt, m->def_node, "parameters");
  if (pn >= 0 && nt_kind(c->nt, pn) == NK_BlockParametersNode) pn = nt_ref(c->nt, pn, "parameters");
  int kr = pn >= 0 ? nt_ref(c->nt, pn, "keyword_rest") : -1;
  return kr >= 0 && nt_kind(c->nt, kr) == NK_NoKeywordsParameterNode;
}

/* ---- The keyword ArgumentErrors, one builder beside the arity one ----
   CRuby names the keywords a call gets wrong in one message each way
   (argument_kw_error, vm_args.c): "missing keyword: :a" / "missing
   keywords: :a, :b" for the required ones the call leaves out, and then
   "unknown keyword(s): ..." for the keys naming no parameter, every one as
   its #inspect writes it. `names` is that list, joined by ", ". The run
   time spells the same through sp_raise_kw_error. */
void kw_error_message(char *out, size_t n, const char *kind, int count, const char *names) {
  snprintf(out, n, "%s keyword%s: %s", kind, count > 1 ? "s" : "", names);
}
/* Is the Symbol key of element `at` of the n keyword elements ELS given again by a later one? (the last one stands) */
int kw_key_again(const NodeTable *nt, const int *els, int at, int n) {
  const char *kn = nt_str(nt, nt_ref(nt, els[at], "key"), "value");
  for (int i = at + 1; kn && i < n; i++) {
    int key = nt_kind(nt, els[i]) == NK_AssocNode ? nt_ref(nt, els[i], "key") : -1;
    if (key >= 0 && nt_kind(nt, key) == NK_SymbolNode && sp_streq(nt_str(nt, key, "value"), kn)) return 1;
  }
  return 0;
}
/* Appends one name, already inspected, to such a list. */
void kw_names_add(char *list, size_t n, int *count, const char *inspected) {
  size_t l = strlen(list);
  if (l < n) snprintf(list + l, n - l, "%s%s", *count ? ", " : "", inspected);
  (*count)++;
}
/* An identifier as a Symbol names one: a letter, `_` or a byte of a
   non-ASCII character first, then those or digits, and with `suffix` one
   trailing `?`, `!` or `=`. */
int sym_ident(const char *s, int suffix) {
  unsigned char ch = (unsigned char)*s;
  if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '_' || ch >= 0x80)) return 0;
  for (s++; (ch = (unsigned char)*s) != 0; s++)
    if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
          ch == '_' || ch >= 0x80)) break;
  if (suffix && (*s == '?' || *s == '!' || *s == '=')) s++;
  return *s == 0;
}

/* Does Symbol#inspect show `name` bare, as `:name`? The run time's rule
   (sp_sym_simple_p), which kw_key_inspect's messages have to match: an
   identifier with an optional trailing `?`, `!` or `=`, a `$`, `@` or `@@`
   name, or an operator method's name; anything else #inspect quotes. An
   operator was quoted, so `f(a: 1, "+": 2)` raised `unknown keyword: :"+"`
   where CRuby says `:+`. */
int sym_name_plain(const char *s) {
  if (!s || !*s) return 0;
  if (*s == '$') return sym_ident(s + 1, 0);
  if (*s == '@') return sym_ident(s + (s[1] == '@' ? 2 : 1), 0);
  if (sym_ident(s, 1)) return 1;
  static const char *const ops[] = {
    "+", "-", "*", "/", "%", "**", "==", "===", "!=", "=~", "!~",
    "<", "<=", ">", ">=", "<=>", "<<", ">>", "&", "|", "^", "~",
    "!", "+@", "-@", "[]", "[]=", "`", NULL };
  for (int i = 0; ops[i]; i++) if (!strcmp(s, ops[i])) return 1;
  return 0;
}
/* A literal key as #inspect writes it: a Symbol `:name`, quoted where the
   name is no identifier (`:"a b"`), a String quoted, with the escapes
   String#inspect makes. */
void kw_key_inspect(const char *kn, int is_sym, char *out, size_t n) {
  kw_key_inspect_n(kn, strlen(kn), is_sym, out, n);
}
/* ...of `len` bytes: a key with a NUL byte (`:"half\x00x"`) */
void kw_key_inspect_n(const char *kn, size_t len, int is_sym, char *out, size_t n) {
  size_t o = 0;
  int quote = !is_sym || strlen(kn) != len || !sym_name_plain(kn);
  o += (size_t)snprintf(out + o, n - o, "%s%s", is_sym ? ":" : "", quote ? "\"" : "");
  const unsigned char *end = (const unsigned char *)kn + len;
  int unicode = !is_sym;
  for (size_t i = 0; i < len && !unicode; i++) unicode = (unsigned char)kn[i] >= 0x80;
  for (const unsigned char *p = (const unsigned char *)kn; p < end && o < n; p++) {
    const char *esc = NULL; char hx[8];
    switch (*p) {
      case '"': esc = quote ? "\\\"" : NULL; break;
      case '\\': esc = "\\\\"; break;
      case '\n': esc = "\\n"; break;
      case '\t': esc = "\\t"; break;
      case '\r': esc = "\\r"; break;
      case '\f': esc = "\\f"; break;
      case '\v': esc = "\\v"; break;
      case '\b': esc = "\\b"; break;
      case '\a': esc = "\\a"; break;
      case 0x1b: esc = "\\e"; break;
      case '#': esc = (p[1] == '{' || p[1] == '$' || p[1] == '@') ? "\\#" : NULL; break;
      default:   /* (an all-ASCII Symbol is US-ASCII, a String or any other Symbol Unicode) */
        if (*p < 0x20 || *p == 0x7f) { snprintf(hx, sizeof hx, unicode ? "\\u%04X" : "\\x%02X", *p); esc = hx; }
    }
    if (esc) o += (size_t)snprintf(out + o, n - o, "%s", esc);
    else out[o++] = (char)*p;
  }
  if (o < n) snprintf(out + o, n - o, "%s", quote ? "\"" : "");
  else out[n - 1] = 0;
}

/* ...appended to b, whatever its length */
void buf_kw_key(Buf *b, const char *kn, size_t len, int is_sym) {
  size_t n = len * 6 + 4;   /* (every byte escaped, `:`, the quotes, the NUL) */
  char *t = sp_xmalloc(n);
  kw_key_inspect_n(kn, len, is_sym, t, n);
  buf_puts(b, t);
  free(t);
}

static size_t pre_line_start(const Buf *pre) {
  size_t ls = pre->len;
  while (ls > 0 && pre->p[ls - 1] != '\n') ls--;
  return ls;
}

/* splices `hoist` in where the line at `ls` starts, appends `val` to that
   line, and frees both */
static void pre_line_splice(Buf *pre, size_t ls, Buf *hoist, Buf *val) {
  if (hoist->len > 0) {
    size_t tail = pre->len - ls;
    char *saved = sp_xmalloc(tail + 1);
    memcpy(saved, pre->p + ls, tail); saved[tail] = 0;
    pre->len = ls; pre->p[ls] = 0;
    buf_puts(pre, hoist->p);
    if (pre->len > 0 && pre->p[pre->len - 1] != '\n') buf_puts(pre, "\n");
    buf_putn(pre, saved, tail);
    free(saved);
  }
  if (val->p) buf_puts(pre, val->p);
  free(val->p); free(hoist->p);
}

/* An emitter asked to write into g_pre itself, after a partial line
   (`buf_printf(g_pre, "sp_int _t3 = "); emit_int_expr(c, v, g_pre)`): what
   the expression hoists would land in the middle of that line -- an
   argument through a method with a default (`with_index(w(1))`), a value
   stored through a setter -- and the C did not build. The value is emitted
   into a side buffer, the hoisted statements are spliced in where the
   line starts, and the value is appended to the line. */
void emit_into_pre_line(Compiler *c, void (*fn)(Compiler *, int, Buf *), int node) {
  Buf *pre = g_pre;
  size_t ls = pre_line_start(pre);
  Buf val = {0}, hoist = {0};
  g_pre = &hoist;
  fn(c, node, &val);
  g_pre = pre;
  pre_line_splice(pre, ls, &hoist, &val);
}

/* ---- nil out of band: sp_oint / sp_ofloat (codegen_internal.h) ---- */

int oint_kind(TyKind t) { return ty_is_int_or_float(t); }
const char *oint_ctype(TyKind t) { return t == TY_FLOAT ? "sp_ofloat" : "sp_oint"; }
const char *oint_nil(TyKind t)   { return t == TY_FLOAT ? "sp_ofloat_nil()" : "sp_oint_nil()"; }
const char *oint_of(TyKind t)    { return t == TY_FLOAT ? "sp_ofloat_of" : "sp_oint_of"; }
const char *oint_val(TyKind t)   { return t == TY_FLOAT ? "sp_ofloat_val" : "sp_oint_val"; }
const char *oint_arg(TyKind t)   { return t == TY_FLOAT ? "sp_ofloat_arg" : "sp_oint_arg"; }
const char *oint_box(TyKind t)   { return t == TY_FLOAT ? "sp_box_ofloat" : "sp_box_oint"; }
const char *oint_unbox(TyKind t) { return t == TY_FLOAT ? "sp_unbox_ofloat" : "sp_unbox_oint"; }

void emit_slot_ctype(Compiler *c, const LocalVar *lv, Buf *b) {
  if (slot_is_oint(lv)) buf_puts(b, oint_ctype(lv->type));
  else emit_storage_ctype(c, lv ? lv->type : TY_UNKNOWN, b);
}

/* An instance ivar carries its nil as a byte of the object's iv__nilb (1:
   nil) when a write can leave nil in it (ivar_nullable_int) or initialize
   does not assign it (an unset ivar reads nil). A byte of its own, not a bit
   of a shared word: a store to one ivar's nil is a plain byte store, with no
   read-modify-write of the word its neighbours' bits share. A subclass
   shares its parent's ivar indexes (inherit_members keeps the prefix), and
   the bytes are numbered over the ivar indexes the whole hierarchy keeps a
   nil for (class_nilbyte_map), so the array sits at the same offset and with
   the same numbering in every struct of it and is no longer than it needs. */
static int class_root(Compiler *c, int cid);
static int ivar_has_nilbit_own(Compiler *c, int cid, int iv);
/* The classes whose root is `root`, in index order, into *n: built for all
   roots in one pass and kept while the classes and their parent links stay
   (the count, comp_class_shape_gen), so a question asked of every ivar
   walks its family, not every class of the program */
static const int *class_family(Compiler *c, int root, int *n) {
  static const NodeTable *m_nt = NULL;
  static int m_ncls = -1;
  static unsigned m_gen = 0;
  static int *start = NULL, *members = NULL;
  if (m_nt != c->nt || m_ncls != c->nclasses || m_gen != comp_class_shape_gen()) {
    int nc = c->nclasses;
    free(start); free(members);
    start = sp_xcalloc((size_t)nc + 2, sizeof *start);
    members = sp_xmalloc(sizeof *members * (size_t)(nc > 0 ? nc : 1));
    int *roots = sp_xmalloc(sizeof *roots * (size_t)(nc > 0 ? nc : 1));
    for (int k = 0; k < nc; k++) { roots[k] = class_root(c, k); start[roots[k] + 1]++; }
    for (int r = 0; r < nc; r++) start[r + 1] += start[r];
    int *fill = sp_xcalloc((size_t)nc + 1, sizeof *fill);
    for (int k = 0; k < nc; k++) members[start[roots[k]] + fill[roots[k]]++] = k;
    free(fill); free(roots);
    m_nt = c->nt; m_ncls = nc; m_gen = comp_class_shape_gen();
  }
  if (root < 0 || root >= m_ncls) { *n = 0; return NULL; }
  *n = start[root + 1] - start[root];
  return members + start[root];
}
/* A field is one slot down its class family (a subclass lays the parent's
   fields first): a nil bit any class of the family keeps for it, every
   class keeps, so a parent's method that writes the field clears the bit a
   subclass's constructor seeded */
static int ivar_has_nilbit_walk(Compiler *c, int cid, int iv);
/* (once the analysis is done the answer holds: kept per class and ivar, as
   the emitters ask it of every read and write of a field, and each ask
   walked the field's whole family) */
int ivar_has_nilbit(Compiler *c, int cid, int iv) {
  if (cid < 0 || cid >= c->nclasses) return 0;
  ClassInfo *ci = &c->classes[cid];
  if (iv < 0 || iv >= ci->nivars || !oint_kind(ci->ivar_types[iv])) return 0;
  if (!g_scopes_settled) return ivar_has_nilbit_walk(c, cid, iv);
  static signed char **memo = NULL;
  static int *memo_n = NULL, memo_ncls = -1;
  static unsigned memo_shape, memo_flush;
  if (memo_ncls != c->nclasses || memo_shape != comp_class_shape_gen() || memo_flush != ivs_flush_gen(c)) {
    for (int k = 0; k < memo_ncls; k++) free(memo[k]);
    free(memo); free(memo_n);
    memo_ncls = c->nclasses; memo_shape = comp_class_shape_gen(); memo_flush = ivs_flush_gen(c);
    memo = sp_xcalloc((size_t)(memo_ncls > 0 ? memo_ncls : 1), sizeof *memo);
    memo_n = sp_xcalloc((size_t)(memo_ncls > 0 ? memo_ncls : 1),
                        sizeof *memo_n);
  }
  if (memo_n[cid] != ci->nivars) {
    free(memo[cid]);
    memo[cid] = sp_xmalloc((size_t)(ci->nivars > 0 ? ci->nivars : 1));
    memset(memo[cid], -1, (size_t)(ci->nivars > 0 ? ci->nivars : 1));
    memo_n[cid] = ci->nivars;
  }
  if (memo[cid][iv] >= 0) return memo[cid][iv];
  /* (a cycle the walk runs into drops the memo, ivs_kind: the answer of
     an ask that saw it go is not kept) */
  unsigned gen = ivs_flush_gen(c);
  int v = ivar_has_nilbit_walk(c, cid, iv);
  if (gen == ivs_flush_gen(c) && memo_n[cid] == ci->nivars) memo[cid][iv] = (signed char)v;
  return v;
}
static int ivar_has_nilbit_walk(Compiler *c, int cid, int iv) {
  ClassInfo *ci = &c->classes[cid];
  if (ivar_has_nilbit_own(c, cid, iv)) return 1;
  int root = class_root(c, cid), nfam = 0;
  const int *fam = class_family(c, root, &nfam);
  for (int fi = 0; fi < nfam; fi++) {
    int k = fam[fi];
    if (k == cid) continue;
    ClassInfo *ck = &c->classes[k];
    if (iv >= ck->nivars || !ck->ivars[iv] || !ci->ivars[iv] || strcmp(ck->ivars[iv], ci->ivars[iv]) != 0) continue;
    if (class_root(c, k) != root) continue;
    if (ivar_has_nilbit_own(c, k, iv)) return 1;
  }
  return 0;
}
/* Class#allocate runs no initialize, so every field of the instance it
   makes starts nil: the classes some `allocate` can make (a constant
   receiver names its class and the subclasses; any other receiver, every
   class). Memo per node table: -1 none, -2 every class, else a bitmap. */
static int class_is_allocated(Compiler *c, int cid) {
  static const NodeTable *memo_nt = NULL;
  static int memo_n = 0, any = 0;
  static unsigned char *named = NULL;
  const NodeTable *nt = c->nt;
  if (memo_nt != nt || memo_n != c->nclasses) {
    memo_nt = nt; memo_n = c->nclasses; any = 0;
    free(named);
    named = sp_xcalloc((size_t)(memo_n > 0 ? memo_n : 1), 1);
    int overridden = 0;
    NT_FOREACH_KIND(nt, NK_CallNode, u) {
      const char *nm = nt_str(nt, u, "name");
      if (!nm || !sp_streq(nm, "allocate")) continue;
      int r = nt_ref(nt, u, "receiver");
      int rc = r >= 0 && nt_kind(nt, r) == NK_ConstantReadNode ? const_node_class_index(c, r) : -1;
      if (rc < 0) any = 1;
      else if (cplan_own_allocate(c, u, rc)) overridden = 1;
      else named[rc] = 1;
    }
    /* An override can reenter Class#allocate through its parent's allocator. */
    static const NodeKind supers[] = { NK_SuperNode, NK_ForwardingSuperNode };
    for (int i = 0; overridden && !any && i < 2; i++) NT_FOREACH_KIND(nt, supers[i], u) {
      if (!allocate_super_reaches_class(c, u)) continue;
      Scope *sc = comp_scope_of(c, u);
      if (sc && sc->class_id >= 0 && sc->class_id < memo_n) named[sc->class_id] = 1;
    }
  }
  if (any) return 1;
  for (int k = cid, hop = 0; k >= 0 && hop < 64; k = c->classes[k].parent, hop++)
    if (named[k]) return 1;
  return 0;
}
static int ivar_has_nilbit_own(Compiler *c, int cid, int iv) {
  if (cid < 0 || cid >= c->nclasses) return 0;
  ClassInfo *ci = &c->classes[cid];
  /* (a class-level ivar is the class object's: its civ_ static, civ_is_oint) */
  if (!comp_ivar_on(ci, iv, IVS_INST) || !oint_kind(ci->ivar_types[iv])) return 0;
  if (ci->ivar_nullable_int && ci->ivar_nullable_int[iv]) return 1;
  if (class_is_allocated(c, cid)) return 1;
  /* a Struct / Data member is assigned by the generated constructor */
  if ((ci->is_struct || ci->is_data) && iv < ci->nmembers) return 0;
  /* in a class whose presence the program reads (presence_family), an ivar
     whose presence is read off its value (ivs_kind 1: one a module's
     initialize between super calls leaves unset, as well as one initialize
     never assigns) reads nil until written */
  if (c->pres.seen && ci->presence_family > 0 && ivs_kind(c, cid, ci->ivars[iv]) == 1) return 1;
  return !ivar_assigned_in_initialize(c, cid, ci->ivars[iv]);
}
static int class_root(Compiler *c, int cid) {
  int hop = 0;
  while (cid >= 0 && c->classes[cid].parent >= 0 && hop++ < 64) cid = c->classes[cid].parent;
  return cid;
}
/* A class family's nil bytes: the ivar indexes some class of the family
   keeps a nil byte for, numbered in order. Every struct of the family gets
   the same numbering, so a byte sits at one offset across it whichever class
   writes it. Memo per family root: map[iv] is the byte (-1: none), n its
   length; count the bytes. */
typedef struct { int *map; int n; int count; } NilByteMap;
static const NilByteMap *class_nilbyte_map(Compiler *c, int cid) {
  static NilByteMap *memo = NULL;
  static int memo_n = -1;
  static const Compiler *memo_c = NULL;
  static const NilByteMap none = { NULL, 0, 0 };
  if (cid < 0 || cid >= c->nclasses) return &none;
  if (memo_n != c->nclasses || memo_c != c) {
    if (memo) for (int i = 0; i < memo_n; i++) free(memo[i].map);
    free(memo);
    memo_n = c->nclasses; memo_c = c;
    memo = sp_xcalloc((size_t)(memo_n > 0 ? memo_n : 1), sizeof(NilByteMap));
    for (int i = 0; i < memo_n; i++) memo[i].count = -1;
  }
  int root = class_root(c, cid);
  NilByteMap *m = &memo[root];
  if (m->count >= 0) return m;
  /* the family's own classes, in class order (class_family), not every
     class once per family (#10546) */
  int nmem = 0;
  const int *mem = class_family(c, root, &nmem);
  int maxn = 0;
  for (int j = 0; j < nmem; j++)
    if (c->classes[mem[j]].nivars > maxn) maxn = c->classes[mem[j]].nivars;
  m->n = maxn;
  m->map = sp_xmalloc(sizeof(int) * (size_t)(maxn > 0 ? maxn : 1));
  for (int iv = 0; iv < maxn; iv++) m->map[iv] = -1;
  int count = 0;
  for (int iv = 0; iv < maxn; iv++) {
    for (int j = 0; j < nmem; j++) {
      int k = mem[j];
      if (iv >= c->classes[k].nivars) continue;
      if (ivar_has_nilbit(c, k, iv)) { m->map[iv] = count++; break; }
    }
  }
  m->count = count;
  return m;
}
int ivar_nilbit_index(Compiler *c, int cid, int iv) {
  const NilByteMap *m = class_nilbyte_map(c, cid);
  return iv >= 0 && iv < m->n ? m->map[iv] : -1;
}
int class_nilbyte_count(Compiler *c, int cid) { return class_nilbyte_map(c, cid)->count; }
void ivar_nilbit_test(Compiler *c, int cid, int iv, const char *obj, char *out, size_t cap) {
  int k = ivar_nilbit_index(c, cid, iv);
  if (k < 0) { snprintf(out, cap, "(0)"); return; }   /* no nil byte: never nil */
  snprintf(out, cap, "(%siv__nilb[%d])", obj, k);
}
void ivar_nilbit_set(Compiler *c, int cid, int iv, const char *obj, char *out, size_t cap) {
  int k = ivar_nilbit_index(c, cid, iv);
  if (k < 0) { snprintf(out, cap, "(void)0"); return; }
  snprintf(out, cap, "%siv__nilb[%d] = 1", obj, k);
}
void ivar_nilbit_clear(Compiler *c, int cid, int iv, const char *obj, char *out, size_t cap) {
  int k = ivar_nilbit_index(c, cid, iv);
  if (k < 0) { snprintf(out, cap, "(void)0"); return; }
  snprintf(out, cap, "%siv__nilb[%d] = 0", obj, k);
}
/* The nil byte takes the flag `nil` (0 or 1, as an oint's .nil is): one byte
   store, with no branch between setting and clearing it */
void ivar_nilbit_assign(Compiler *c, int cid, int iv, const char *obj, const char *nil, char *out, size_t cap) {
  int k = ivar_nilbit_index(c, cid, iv);
  if (k < 0) { snprintf(out, cap, "(void)0"); return; }
  snprintf(out, cap, "%siv__nilb[%d] = %s", obj, k, nil);
}

/* The ivar an InstanceVariableReadNode / write names, by holder_ivar_side:
   the object's field of class `*cid` (kind 1), or the class-level /
   top-level static civ_C_x (kind 2); 0 when the class has no such slot. */
int ivar_node_slot(Compiler *c, int node, int *cid, int *iv) {
  *cid = *iv = -1;
  const char *nm = nt_str(c->nt, node, "name");
  int k, side = nm ? holder_ivar_side(c, node, &k) : 0;
  if (!side) return 0;
  /* an object's field: its class's own, or, for an instance_eval
     receiver, the nearest class above it that lays the name out */
  if (side == IVS_INST) {
    for (; k >= 0; k = c->classes[k].parent) {
      HolderRef h;
      if (holder_ivar_slot(c, k, nm, IVS_INST, &h)) { *cid = k; *iv = h.idx; return 1; }
    }
    return 0;
  }
  HolderRef h;
  if (!holder_ivar_slot(c, k, nm, IVS_CLASS, &h)) return 0;
  *cid = k; *iv = h.idx;
  return 2;
}
/* The head of a Range walk, `for (VAR = first; ...; VAR += step)`, whose
   bounds may sit at the ends of sp_int: `i >= last` with last at INTPTR_MIN
   never ended, and `i += 1` past INTPTR_MAX overflowed. The test runs ahead
   of the step on the distance left, in unsigned arithmetic, and the step is
   not taken past the last value. `first`, `step` and `last` (the inclusive
   end) are C texts read once each iteration; `decl` declares VAR in the
   head, else the guard is declared on its own line first. */
void emit_range_walk_head(Buf *b, int indent, const char *var, int decl, const char *first,
                          const char *step, const char *last, const char *nonempty) {
  (void)emit_range_walk_head_at(b, indent, var, decl, first, step, last, NULL, nonempty);
}
/* ...with its guard, which the loop leaves 0 only when the walk ran to its
   last value (a break leaves it set), and a `label` before the `for` (decl
   0 only) that a walk of an endless range goes back to past the word */
int emit_range_walk_head_at(Buf *b, int indent, const char *var, int decl, const char *first,
                            const char *step, const char *last, const char *label, const char *nonempty) {
  int g = ++g_tmp;
  if (!decl) {
    emit_indent(b, indent);
    buf_printf(b, "sp_int _g%d = %s%s(%s > 0 ? %s <= %s : %s >= %s);\n",
               g, nonempty ? nonempty : "", nonempty ? " && " : "", step, first, last, first, last);
    emit_indent(b, indent);
  }
  if (label && !decl) buf_printf(b, "%s: ", label);
  buf_printf(b, "for (%s%s = %s", decl ? "sp_int " : "", var, first);
  if (decl)
    buf_printf(b, ", _g%d = %s%s(%s > 0 ? %s <= %s : %s >= %s)",
               g, nonempty ? nonempty : "", nonempty ? " && " : "", step, var, last, var, last);
  buf_printf(b, "; _g%d; _g%d = (%s > 0 ? (uintptr_t)(%s) - (uintptr_t)(%s) >= (uintptr_t)(%s)"
                " : (uintptr_t)(%s) - (uintptr_t)(%s) >= (uintptr_t)0 - (uintptr_t)(%s)), %s = _g%d ? %s + %s : %s) {\n",
             g, g, step, last, var, step, var, last, step, var, g, var, step, var);
  return g;
}
/* The head of an Integer walk that counts its passes, `for (sp_int W = A;
   W < N; W++)` with N = `count` (sp_range_walk_count) and A = `from`
   (sp_range_walk_from: 0 but where a 32-bit count cannot hold the passes)
   taken once: the form a block loop's region takes in runs of passes with
   one poll each (cp_chunk_loops), where the guarded head above polls at
   every pass. The walk's value at a pass is `first` + (W - A) * `step`,
   taken in unsigned so the C has no overflow to test, and written to val:
   `step` is "1", "-1" or a C text, `first` a C text read at each pass (a
   literal or a temp) */
void emit_int_count_walk_head(Buf *b, int indent, const char *count, const char *from, const char *first,
                              const char *step, char *val, size_t vn) {
  int tn = ++g_tmp, ta = ++g_tmp, tw = ++g_tmp;
  emit_indent(b, indent); buf_printf(b, "sp_int _t%d = %s, _t%d = %s;\n", tn, count, ta, from);
  emit_indent(b, indent); buf_printf(b, "for (sp_int _t%d = _t%d; _t%d < _t%d; _t%d++) {\n", tw, ta, tw, tn, tw);
  if (!val) return;
  if (sp_streq(step, "1") || sp_streq(step, "-1"))
    snprintf(val, vn, "(sp_int)((uintptr_t)(%s) %c ((uintptr_t)_t%d - (uintptr_t)_t%d))", first, step[0] == '-' ? '-' : '+', tw, ta);
  else
    snprintf(val, vn, "(sp_int)((uintptr_t)(%s) + ((uintptr_t)_t%d - (uintptr_t)_t%d) * (uintptr_t)(%s))", first, tw, ta, step);
}

/* An Integer literal as a C constant. INT64_MIN has no literal of its own:
   `-9223372036854775808LL` negates a constant too wide for long long (C reads
   it unsigned, a -Werror), so it is spelled as the expression. */
void emit_int_lit(Buf *b, long long v) {
  if (v == INT64_MIN) buf_puts(b, "(-9223372036854775807LL - 1)");
  else buf_printf(b, "%lldLL", v);
}

int ivar_read_slot_is_oint(Compiler *c, int node) {
  int cid, iv;
  int kind = ivar_node_slot(c, node, &cid, &iv);
  if (kind == 1) return ivar_has_nilbit(c, cid, iv);
  if (kind == 2) return civ_is_oint(c, cid, iv);
  return 0;
}

/* A global starts nil and keeps it until its first write: its static is an
   sp_oint when a read can see that nil (not seeded before every read) or a
   write leaves nil in it. A class-level or top-level ivar static starts
   nil too, and nothing seeds it: always an oint. A class variable read
   before its write is a NameError in Ruby, so only a nil write makes one. */
int gvar_is_oint(Compiler *c, const LocalVar *g) {
  if (!g || !oint_kind(g->type)) return 0;
  if (g->nullable_int) return 1;
  return !gvar_seeded_before_read(c, g->name);
}
int civ_is_oint(Compiler *c, int cid, int iv) {
  if (cid < 0 || cid >= c->nclasses || iv < 0 || iv >= c->classes[cid].nivars) return 0;
  return oint_kind(c->classes[cid].ivar_types[iv]);
}
int cvar_is_oint(Compiler *c, int cid, int idx) {
  if (cid < 0 || cid >= c->nclasses || idx < 0 || idx >= c->classes[cid].ncvars) return 0;
  ClassInfo *ci = &c->classes[cid];
  return oint_kind(ci->cvar_types[idx]) && ci->cvar_nullable_int && ci->cvar_nullable_int[idx];
}

/* The type the analysis would give node `id` with no view open: what an
   emitter asks while a view, or a hoisted argument's temp, overrides the
   node or one inside it. Asked as a pure read (an_pure_read_begin), as
   repr_of asks, so the answer is not recorded over the view: a hoisted
   argument's boxed view was overwritten with the argument's own String
   type, and the arm after it boxed the boxed temp again as a String. */
TyKind cg_natural_type(Compiler *c, int id) {
  an_pure_read_begin();
  TyKind t = infer_uncached(c, id);
  an_pure_read_end();
  return t;
}
/* The type an arm's own text of call `id` has (cg_natural_type): inside the
   call's break wrapper the values the block's breaks carry go to the
   wrapper's slot (emit_brk_wrapped_call), so they are left out. */
TyKind cg_arm_type(Compiler *c, int id) {
  int sv = c->an.infer_ignore_brk;
  if (g_cg.loop.brk_skip_id == id) c->an.infer_ignore_brk = 1;
  TyKind t = cg_natural_type(c, id);
  c->an.infer_ignore_brk = sv;
  return t;
}
/* Whether class `cid` or a class below it answers nil from its class method
   `nm`, the name of call `call`: one with no value, or an Integer one that
   can be nil. */
int cmethod_sibling_answers_nil(Compiler *c, int call, int cid, const char *nm) {
  for (int k = 0; k < c->nclasses; k++) {
    if (k != cid && !is_descendant(c, k, cid)) continue;
    int smi = cplan_method_target(c, call, k, nm, CT_CMETHOD, NULL);
    if (smi < 0) continue;
    Scope *ss = &c->scopes[smi];
    if (method_is_void(ss) || ss->ret == TY_NIL || method_ret_is_oint(ss)) return 1;
  }
  return 0;
}


/* Value v stored into a field of type t takes its nil along (an oint form,
   a boxed value, a nil); otherwise it is a plain value that clears the bit */
int ivar_value_carries_nil(Compiler *c, TyKind t, int v) {
  Repr r = repr_of(c, v);
  return repr_has_opt(c, v) || r.kind == RK_BOXED || ty_is_nil_or_void(r.as_ty) ||
         r.as_ty == TY_UNKNOWN || (oint_kind(r.as_ty) && r.as_ty != t);
}

/* The right-hand side of a store into ivar iv of class cid (an object
   field with a nil bit; `obj` is the receiver prefix, "self->") from node
   v, with the bit kept in step: a value that can be nil (an oint form, a
   boxed value, a nil) stores its value and copies its nil into the bit; a
   plain value clears the bit. A statement-expression whose value is the
   field's. */
void emit_ivar_value_nilbit(Compiler *c, int cid, int iv, const char *obj, int v, Buf *b) {
  TyKind t = c->classes[cid].ivar_types[iv];
  char bs[160], bc[160];
  ivar_nilbit_set(c, cid, iv, obj, bs, sizeof bs);
  ivar_nilbit_clear(c, cid, iv, obj, bc, sizeof bc);
  int to = ++g_tmp;
  if (v < 0 || nt_kind(c->nt, v) == NK_NilNode) { buf_printf(b, "({ %s; (%s)0; })", bs, c_type_name(t)); return; }
  Repr r = repr_of(c, v);
  if (ivar_value_carries_nil(c, t, v)) {
    buf_printf(b, "({ %s _t%d = ", oint_ctype(t), to);
    /* a boxed value into a slot an --rbs seed pins: the seed's assertion
       (nil passes) before the narrowing, as the plain slot's write has it */
    const char *ivn = c->classes[cid].ivars[iv];
    if (r.kind == RK_BOXED && ivn && class_ivar_pinned(&c->classes[cid], ivn)) {
      Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, v, &rb);
      Buf ck; memset(&ck, 0, sizeof ck);
      emit_rbs_checked_text_nil(c, t, ivn, rb.p ? rb.p : "sp_box_nil()",
                                class_ivar_pin_nilable(&c->classes[cid], ivn), &ck);
      buf_printf(b, "%s(%s)", oint_unbox(t), ck.p ? ck.p : "sp_box_nil()");
      free(rb.p); free(ck.p);
    }
    else if (r.as_ty == TY_UNKNOWN) { buf_printf(b, "%s(", oint_unbox(t)); emit_expr(c, v, b); buf_puts(b, ")"); }
    else emit_oint_expr(c, v, t, b);
    char nf[32], ba[SP_NAMES_BUF];
    snprintf(nf, sizeof nf, "_t%d.nil", to);
    ivar_nilbit_assign(c, cid, iv, obj, nf, ba, sizeof ba);
    buf_printf(b, "; %s; _t%d.v; })", ba, to);
    return;
  }
  buf_printf(b, "({ %s _t%d = ", c_type_name(t), to);
  emit_coerce(c, v, t, CO_HOLD, "an instance variable write", b);
  buf_printf(b, "; %s; _t%d; })", bc, to);
}
/* The same for `@x = v`, write node wid: where the analysis knows @x was
   non-nil before it and v is one (nn_ivar_write_keeps_clear), the bit is
   clear and stays so, and the store is the value's alone */
void emit_ivar_write_nilbit(Compiler *c, int wid, int cid, int iv, const char *obj, int v, Buf *b) {
  TyKind t = c->classes[cid].ivar_types[iv];
  if (v >= 0 && nt_kind(c->nt, v) != NK_NilNode && !ivar_value_carries_nil(c, t, v) &&
      nn_ivar_write_keeps_clear(c, wid)) {
    buf_puts(b, "(");
    emit_coerce(c, v, t, CO_HOLD, "an instance variable write", b);
    buf_puts(b, ")");
    return;
  }
  emit_ivar_value_nilbit(c, cid, iv, obj, v, b);
}
/* the same for a value already rendered as an sp_oint / sp_ofloat text */
void emit_ivar_text_nilbit(Compiler *c, int cid, int iv, const char *obj, const char *otext, Buf *b) {
  TyKind t = c->classes[cid].ivar_types[iv];
  int to = ++g_tmp;
  char nf[32], ba[SP_NAMES_BUF];
  snprintf(nf, sizeof nf, "_t%d.nil", to);
  ivar_nilbit_assign(c, cid, iv, obj, nf, ba, sizeof ba);
  buf_printf(b, "({ %s _t%d = %s; %s; _t%d.v; })", oint_ctype(t), to, otext, ba, to);
}

/* Emit a complete assignment only when its value is known to have no
   young references. A frozen result alone is insufficient. Conversions,
   sequences and substituted operands still need their normal evaluation. */
int emit_static_slot_store(Compiler *c, Repr slot, const char *ref, int v, Buf *out) {
  if (v < 0 || view_value_slot(c, v) >= 0) return 0;
  if (nt_kind(c->nt, v) == NK_NilNode) {
    if (slot.kind != RK_BOXED && slot.kind != RK_PTR) return 0;
    buf_printf(out, "SP_GC_STORE_STATIC(%s, %s)", ref, slot.kind == RK_BOXED ? "sp_box_nil()" : "NULL");
    return 1;
  }
  if (!slot.handle) return 0;
  Buf value = {0};
  if (!emit_frozen_literal_handle(c, v, &value)) return 0;
  buf_printf(out, "SP_GC_STORE_STATIC(%s, %s)", ref, value.p);
  free(value.p);
  return 1;
}

/* The right-hand side of `@x = nil` for an Integer or Float ivar named by
   write node `id`: a field with a nil bit sets it (the value is its 0), an
   oint static takes its nil, a plain field (nothing marks it) the TypeError
   a nil raises where a number is wanted. */
void emit_ivar_nil_store(Compiler *c, int id, TyKind t, Buf *b) {
  int cid, iv, k = ivar_node_slot(c, id, &cid, &iv);
  if (k == 1 && ivar_has_nilbit(c, cid, iv)) {
    char pfx[128], bs[200];
    snprintf(pfx, sizeof pfx, "%s%s", g_cg.self.self, g_cg.self.self_deref);
    ivar_nilbit_set(c, cid, iv, pfx, bs, sizeof bs);
    buf_printf(b, "({ %s; (%s)0; })", bs, c_type_name(t));
  }
  else if (k == 2 && civ_is_oint(c, cid, iv)) buf_puts(b, oint_nil(t));
  else refuse_nil_store(c, id, t, "an instance variable write");
}

/* nil out of band, the backstop: a nil, or a value whose nil is still
   beside it, must never land in a plain sp_int / sp_float slot. Where the
   analysis left such a slot unflagged the emission refuses here, at compile
   time, rather than store the 0 a plain read would take for a number. */
__attribute__((noreturn)) void refuse_nil_store(Compiler *c, int node, TyKind t, const char *where) {
  char msg[400];
  snprintf(msg, sizeof msg, "nil written into a non-nullable %s slot: %s",
           t == TY_FLOAT ? "Float" : "Integer", where ? where : "a store");
  unsupported_feature(c, node, msg);
}
/* The node's value can be nil: a nil literal, a nil-typed value, or an
   Integer / Float producer whose nil is still beside the value (node_is_oint,
   unless the node is bound to a hoisted plain temp). */
int node_may_be_nil(Compiler *c, int node) {
  if (node < 0) return 0;
  /* a node bound to a hoisted temp is that temp: a plain one holds no nil
     (a strict parameter's argument, checked at the call: emit_strict_args) */
  int slot = view_slot_for(node);
  if (slot >= 0 && !(g_argov.flag[slot] & ARGOV_OINT)) return 0;
  if (nt_kind(c->nt, node) == NK_NilNode) return 1;
  TyKind t = repr_as_ty(c, node);
  if (t == TY_NIL) return 1;
  if (!oint_kind(t)) return 0;
  if (slot >= 0) return nullable_int_value(c, node);
  /* an oint producer the analysis proved never nil (`[a].first`: the
     runtime function's form, not a nil) is unwrapped at the store, which
     keeps the proof honest at run time (sp_oint_arg) */
  return repr_of(c, node).opt_producer && nullable_int_value(c, node);
}

/* A conditional's result slot (an if / case / begin / `||` in value
   position): an Integer or Float one holds its nil when an arm can answer
   nil (node_is_oint of the conditional). The C type and the dead value. */
int cond_res_oint(Compiler *c, int id, TyKind res) {
  return oint_kind(res) && repr_opt_producer(c, id);
}
void emit_res_ctype(Compiler *c, TyKind res, int res_o, Buf *b) {
  if (res_o && oint_kind(res)) buf_puts(b, oint_ctype(res)); else emit_ctype(c, res, b);
}
void emit_result_ctype(Compiler *c, Repr slot, Buf *b) {
  if (slot.kind == RK_OPT) buf_puts(b, oint_ctype(slot.as_ty));
  else emit_repr_ctype(c, slot, b);
}
const char *res_zero(Compiler *c, TyKind res, int res_o) {
  if (res_o && oint_kind(res)) return oint_nil(res);
  return res == TY_RANGE ? "(sp_Range){0}" : default_value_from_compiler(c, res);
}
/* the result slot a tail statement fills answers an oint (beside
   g_result_ty / g_result_var) */

/* `@x ||= v` / `&&=` at write node `id` (ivar type t, slot text ref): the
   field's nil bit or the oint static decides the test and keeps the bit */
static void emit_ivar_orw_value(Compiler *c, int id, Repr slot, const char *ref, int v, int is_or,
                                int value_form, const char *mark, const char *frozen, Buf *b) {
  TyKind t = slot.as_ty;
  /* The nil bit may belong to an inherited instance_eval field. */
  int cid, iv, k = oint_kind(t) ? ivar_node_slot(c, id, &cid, &iv) : 0;
  char pfx[128], nt[300];
  /* the expression's form (node_is_oint): the field beside its bit, or the
     oint static, where the value can be nil; the value otherwise */
  int want_o = value_form && oint_kind(t) && repr_opt_producer(c, id);
  if (k == 1 && ivar_has_nilbit(c, cid, iv)) {
    snprintf(pfx, sizeof pfx, "%s%s", g_cg.self.self, g_cg.self.self_deref);
    ivar_nilbit_test(c, cid, iv, pfx, nt, sizeof nt);
    if (want_o) buf_puts(b, "({ (void)(");
    emit_slot_orw_value(c, slot, ref, v, is_or, value_form, nt, cid, iv, pfx, mark, frozen, 0, b);
    if (want_o) buf_printf(b, "); ((%s){ %s, %s != 0 }); })", oint_ctype(t), ref, nt);
  }
  else if (k == 2 && civ_is_oint(c, cid, iv)) {
    snprintf(nt, sizeof nt, "%s.nil", ref);
    if (value_form && !want_o) buf_puts(b, "(");
    emit_slot_orw_value(c, slot, ref, v, is_or, value_form, nt, -1, -1, NULL, mark, frozen, 0, b);
    if (value_form && !want_o) buf_puts(b, ").v");
  }
  else emit_slot_orw_value(c, slot, ref, v, is_or, value_form, NULL, -1, -1, NULL, mark, frozen, 0, b);
}
/* Both forms use the same holder and take the frozen check only on a
   write. A statement records its assigned mark in emit_ivar_write_marks. */
void emit_ivar_orw(Compiler *c, int id, int value_form, Buf *b) {
  HolderRef h;
  if (!holder_of_node(c, id, &h)) { unsupported(c, id, "conditional ivar write without a slot"); return; }
  int v = nt_ref(c->nt, id, "value"), is_or = nt_kind(c->nt, id) == NK_InstanceVariableOrWriteNode;
  Buf guard = {0};
  if (!h.cls_slot) emit_frozen_obj_guard(c, h.cid, g_cg.self.self ? g_cg.self.self : "self", &guard);
  else if (h.cid != c->toplevel_class) emit_class_write_guard(c, h.cid, &guard);

  /* A nil-only field can have no storage. Its or-write still evaluates
     the RHS and attempts the store. Its and-write reads nil. */
  if (h.idx < 0 && !h.cls_slot && repr_as_ty(c, v) == TY_NIL && !ivar_slot_below(c, h.cid, h.name)) {
    if (!is_or) {
      if (value_form) emit_slot_nil_read(c, repr_as_ty(c, id), b);
      else buf_puts(b, "0");
    }
    else if (!guard.len) emit_expr(c, v, b);
    else {
      int t = ++g_tmp;
      buf_printf(b, "({ __auto_type _t%d = ", t);
      emit_expr(c, v, b);
      buf_printf(b, "; %s_t%d; })", guard.p, t);
    }
  }
  else {
    char mk[300];
    const char *mark = value_form && is_or ? ivar_write_mark(c, id, mk, sizeof mk) : NULL;
    Buf ref = {0};
    holder_slot_buf(c, &h, &ref);
    emit_ivar_orw_value(c, id, h.r, ref.p, v, is_or, value_form, mark, guard.p, b);
    free(ref.p);
  }
  free(guard.p);
}

/* `obj.x ||= v` through the attribute's field (class cid, ivar iv, receiver
   temp recv such as "_t3", prefix pfx such as "_t3->"). The store is the
   writer's `@x = v`: a frozen receiver refuses it, where the store runs. */
void emit_attr_orw_value(Compiler *c, const HolderRef *h, const char *recv, const char *pfx,
                         const char *ref, int v, int is_or, const char *mark, Buf *b) {
  int cid = h->cid, iv = h->idx;
  TyKind t = h->r.as_ty;
  char nt[300];
  Buf fz; memset(&fz, 0, sizeof fz);
  emit_frozen_obj_guard(c, cid, recv, &fz);
  if (oint_kind(t) && iv >= 0 && ivar_has_nilbit(c, cid, iv)) {
    ivar_nilbit_test(c, cid, iv, pfx, nt, sizeof nt);
    emit_slot_orw_value(c, h->r, ref, v, is_or, 1, nt, cid, iv, pfx, mark, fz.p, 0, b);
  }
  else emit_slot_orw_value(c, h->r, ref, v, is_or, 1, NULL, -1, -1, NULL, mark, fz.p, 0, b);
  free(fz.p);
}
/* set while a value is emitted only for its effects (`p` of a nil-typed
   call): a nil read there is no unwrap */
void emit_slot_nil_read(Compiler *c, TyKind t, Buf *b) {
  if (oint_kind(t) && g_cg.fn.value_discarded) { buf_puts(b, t == TY_FLOAT ? "SP_FLT(0.0)" : "0"); return; }
  if (oint_kind(t)) { buf_printf(b, "%s(%s)", oint_arg(t), oint_nil(t)); return; }
  const char *nv = nil_value(t);
  buf_puts(b, nv ? nv : default_value_from_compiler(c, t));
}

void emit_oint_expr(Compiler *c, int node, TyKind t, Buf *b) {
  if (b == g_pre) {
    /* as emit_into_pre_line, with the kind threaded through */
    Buf *pre = g_pre;
    size_t ls = pre_line_start(pre);
    Buf val = {0}, hoist = {0};
    g_pre = &hoist;
    emit_oint_expr(c, node, t, &val);
    g_pre = pre;
    pre_line_splice(pre, ls, &hoist, &val);
    return;
  }
  if (!oint_kind(t)) t = TY_INT;
  if (node < 0) { buf_puts(b, oint_nil(t)); return; }
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_NilNode) { buf_puts(b, oint_nil(t)); return; }
  Repr r = repr_of(c, node);
  TyKind vt = r.as_ty;
  /* the call inside parentheses (`(table(x))`) */
  int vc = nt_paren_single(nt, node);
  if (vc >= 0 && nt_kind(nt, vc) == NK_StatementsNode) {
    int pn = 0; const int *pv = nt_arr(nt, vc, "body", &pn);
    vc = pv && pn == 1 ? nt_paren_single(nt, pv[0]) : -1;
  }
  /* A collecting block reads a tail next as its result. Read that result
     in the requested optional form, as for an ordinary tail. Other next
     expressions still leave the block through the statement emitter. */
  if (nt_kind(nt, vc) == NK_NextNode && next_is_block_value(c, vc)) {
    int argc = 0;
    const int *argv = call_args(nt, vc, &argc);
    if (argc == 0) { buf_puts(b, oint_nil(t)); return; }
    if (argc == 1) { emit_oint_expr(c, argv[0], t, b); return; }
  }
  /* a value with no C type of its own (a call on a method that answers
     nothing included): evaluated for its effect, then nil */
  if (ty_is_nil_or_void(vt) ||
      ((ty_is_untyped(vt)) && vc >= 0 && nt_kind(nt, vc) == NK_CallNode && call_names_only_void_methods(c, vc))) {
    buf_puts(b, "((void)("); emit_expr_for_effect(c, node, b); buf_printf(b, "), %s)", oint_nil(t));
    return;
  }
  /* a boxed value, or an untyped one (the gate's raising token): unboxed
     with its nil */
  if (r.kind == RK_BOXED || vt == TY_UNKNOWN) {
    Buf ub; memset(&ub, 0, sizeof ub);
    /* (a yield's node takes its type from any site's block: box what this site's block hands back) */
    if (k == NK_YieldNode && g_cg.yield.block_id >= 0 && !g_cg.yield.proc_ref) emit_boxed(c, node, &ub);
    else emit_expr(c, node, &ub);
    const char *ut = ub.p ? ub.p : "sp_box_nil()";
    /* a conditional whose condition folds is its live arm alone; a raise
       there has no box to open, so it runs, and the nil after it is never
       reached (as the plain tail runs it, emit_tail_value_1) */
    if (strncmp(ut, "(sp_raise_cls(", 14) == 0 || strncmp(ut, "(sp_exc_stage_key(", 18) == 0 ||
        (strncmp(ut, "((void)(", 8) == 0 && text_diverges(ut)))
      buf_printf(b, "({ (void)%s; %s; })", ut, oint_nil(t));
    else buf_printf(b, "%s(%s)", oint_unbox(t), ut);
    free(ub.p);
    return;
  }
  /* an Integer into a Float slot (or the reverse) converts the value */
  if (oint_kind(vt) && vt != t) {
    if (r.kind == RK_OPT) {
      int tn = ++g_tmp;
      buf_printf(b, "({ %s _t%d = ", oint_ctype(vt), tn);
      emit_oint_expr(c, node, vt, b);
      buf_printf(b, "; _t%d.nil ? %s : %s((%s)_t%d.v); })", tn, oint_nil(t), oint_of(t), c_type_name(t), tn);
    }
    else {
      buf_printf(b, "%s((%s)(", oint_of(t), c_type_name(t)); emit_expr(c, node, b); buf_puts(b, "))");
    }
    return;
  }
  if (r.kind == RK_OPT) {
    /* the bare producer: emit_expr_oint keeps the sp_oint/sp_ofloat form */
    emit_expr_oint(c, node, b);
    return;
  }
  /* a plain node that took an unwrap's offer (emit_oint_unwrap_ck) is that
     unwrap's plain answer already: an Array subclass instance's element
     read, which the Array's view reads checked (emit_arysub_call) */
  if (g_ck.node == node && !g_ck.done) {
    Buf pb; memset(&pb, 0, sizeof pb);
    emit_expr(c, node, &pb);
    if (g_ck.done) buf_puts(b, pb.p ? pb.p : "0");
    else buf_printf(b, "%s(%s)", oint_of(t), pb.p ? pb.p : "0");
    free(pb.p);
    return;
  }
  Buf pv = {0};
  emit_expr(c, node, &pv);
  /* (a block that reads a constant defined nowhere raises there, and the C value of the raise is a Class) */
  const char *pt = pv.p ? pv.p : "0";
  if (k == NK_YieldNode && text_diverges(pt)) buf_printf(b, "((void)(%s), %s)", pt, oint_nil(t));
  else buf_printf(b, "%s(%s)", oint_of(t), pt);
  free(pv.p);
}

/* The statements of parentheses `id` stands for, the last of them the
   value: the count, 0 for none. */
static int cond_paren_body(const NodeTable *nt, int id, const int **pv) {
  int pb = nt_ref(nt, id, "body"), pn = 0;
  *pv = pb >= 0 && nt_kind(nt, pb) == NK_StatementsNode ? nt_arr(nt, pb, "body", &pn) : NULL;
  return *pv ? pn : 0;
}
/* Is `id`, parentheses around it aside (the statements before the last
   one's value too, `(x = f; x & 1)`), `x & a`, `x | a` or `x ^ a` with x
   a variable whose Integer may be nil, and the operator Integer's own? The
   call, or -1. */
static int cond_nil_bitop(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  while (id >= 0 && nt_kind(nt, id) == NK_ParenthesesNode) {
    const int *pv;
    int pn = cond_paren_body(nt, id, &pv);
    id = pn >= 1 ? pv[pn - 1] : -1;
  }
  if (id < 0 || nt_kind(nt, id) != NK_CallNode) return -1;
  Repr r = repr_of(c, id);
  if (r.as_ty != TY_INT || r.kind == RK_BOXED) return -1;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver"), argc;
  call_args(nt, id, &argc);
  if (!nm || nm[1] || (nm[0] != '&' && nm[0] != '|' && nm[0] != '^') || recv < 0 || argc != 1 ||
      nt_ref(nt, id, "block") >= 0 || nt_safe_nav(nt, id)) return -1;
  if (!nt_is_lvar_or_ivar_read_kind(nt_kind(nt, recv)) || repr_as_ty(c, recv) != TY_INT ||
      repr_opt_kind(c, recv) != TY_INT || !an_name_binder_free(c, nm)) return -1;
  return id;
}

/* Ruby truthiness of an Integer or Float node: a plain one is always
   truthy (evaluated for its effect); one with an oint form is truthy
   exactly when it is not nil. */
void emit_oint_truthy(Compiler *c, int node, TyKind t, Buf *b) {
  /* `x & a`, `x | a`, `x ^ a` as a test, x a variable whose Integer may be
     nil: NilClass answers them (`nil & a` false, `nil | a` and `nil ^ a`
     whether a is true), and a test needs no Integer slot for the answer */
  int bo = cond_nil_bitop(c, node);
  if (bo >= 0) {
    const NodeTable *nt = c->nt;
    const char *nm = nt_str(nt, bo, "name");
    int recv = nt_ref(nt, bo, "receiver"), argc;
    const int *argv = call_args(nt, bo, &argc);
    /* (the statements the parentheses run before the call, for their effect, first) */
    int open = 0;
    for (int p = node; p != bo; open++) {
      const int *pv;
      int pn = cond_paren_body(nt, p, &pv);
      buf_puts(b, "(");
      for (int i = 0; i < pn - 1; i++) { buf_puts(b, "("); emit_expr_for_effect(c, pv[i], b); buf_puts(b, "), "); }
      p = pv[pn - 1];
    }
    buf_puts(b, "(("); emit_oint_expr(c, recv, TY_INT, b); buf_puts(b, ").nil ? ");
    if (nm[0] == '&') { buf_puts(b, "(("); emit_expr_for_effect(c, argv[0], b); buf_puts(b, "), 0)"); }
    else emit_cond(c, argv[0], b);
    buf_puts(b, " : (("); emit_expr_for_effect(c, bo, b); buf_puts(b, "), 1))");
    while (open-- > 0) buf_puts(b, ")");
    return;
  }
  if (repr_has_opt(c, node)) {
    buf_puts(b, "(!("); emit_oint_expr(c, node, t, b); buf_puts(b, ").nil)");
  }
  else { buf_puts(b, "(("); emit_expr_for_effect(c, node, b); buf_puts(b, "), 1)"); }
}

/* A typed element read (`a[j]`) whose oint is unwrapped at once: the read
   emits the checked plain form itself (sp_*Array_get_ck(a, j, op) for an
   operator's receiver, sp_*Array_get_arg(a, j) for a plain consumer), which
   raises the unwrap's own error at the read -- the same observable point,
   since nothing runs between them. g_ck_node names the node, g_ck_op the
   operator (NULL: the plain consumer's TypeError); the emitter sets
   g_ck_done when it took the offer. */
CgCheckOp g_ck = { .node = -1 };
/* g_ck_op naming an arithmetic operator's right operand: sp_oint_opnd's
   coercion TypeError (sp_*Array_get_opnd) */
const char g_ck_opnd[] = "(operand)";

/* The oint of `node` unwrapped at once: an operator's receiver (`op`,
   sp_oint_val's NoMethodError), a strict argument (op NULL, sp_oint_arg's
   TypeError) or an operator's right operand (g_ck_opnd, sp_oint_opnd's
   "nil can't be coerced"). An element read takes the offer and renders the checked plain
   read; anything else is the unwrap around its oint. */
void emit_oint_unwrap_ck(Compiler *c, int node, TyKind t, const char *op, Buf *b) {
  Buf side; memset(&side, 0, sizeof side);
  CgCheckOp sv_ck = g_ck;
  g_ck = (CgCheckOp){ node, op, 0 };
  emit_oint_expr(c, node, t, &side);
  int done = g_ck.done;
  g_ck = sv_ck;
  if (done) buf_puts(b, side.p ? side.p : "0");
  else if (op == g_ck_opnd) buf_printf(b, "%s(%s)", t == TY_FLOAT ? "sp_ofloat_opnd" : "sp_oint_opnd", side.p ? side.p : "");
  else if (op) buf_printf(b, "%s(%s, \"%s\")", oint_val(t), side.p ? side.p : "", op);
  else buf_printf(b, "%s(%s)", oint_arg(t), side.p ? side.p : "");
  free(side.p);
}

/* An Integer operand that may be nil, unwrapped with the error its consumer
   raises for nil: an operator's right operand (`1 & x`, `1 / x`,
   `7.divmod(x)`: "nil can't be coerced into Integer"), or a shift count
   (`1 << x`: "no implicit conversion of nil into Integer"). 0 when the
   operand cannot be nil, for the caller's own emission. */
int emit_int_opnd_maybe_nil(Compiler *c, int node, int shift_count, Buf *b) {
  if (node < 0 || !repr_opt_producer(c, node) || !nullable_int_value(c, node)) return 0;
  if (shift_count) { buf_puts(b, "sp_oint_arg_of("); emit_oint_expr(c, node, TY_INT, b); buf_puts(b, ")"); }
  else emit_oint_unwrap_ck(c, node, TY_INT, g_ck_opnd, b);
  return 1;
}

/* An Integer key of a boxed receiver's [] / []= / index op-write that can be
   nil goes to the runtime boxed (sp_poly_index_poly / sp_poly_set_poly),
   its nil with it: CRuby calls [] on the receiver before the key is
   converted, so a nil receiver's NoMethodError comes first, an Array's
   TypeError comes from the runtime, and a Hash takes nil as a key.
   Unwrapped ahead of the call (sp_oint_arg), the key's TypeError ran first
   and a Hash's nil key raised. */
int poly_int_key_boxed(Compiler *c, int key) {
  return repr_opt_kind(c, key) == TY_INT;
}

void emit_scalar_operand_op(Compiler *c, int node, const char *op, Buf *b) {
  if (emit_scalar_recv_maybe_nil(c, node, op, b)) return;
  emit_scalar_operand(c, node, repr_as_ty(c, node) == TY_FLOAT ? "SP_FLT(0.0)" : "0", b);
}

/* See codegen_internal.h. */
int emit_scalar_recv_maybe_nil(Compiler *c, int node, const char *op, Buf *b) {
  TyKind t = node >= 0 ? repr_as_ty(c, node) : TY_UNKNOWN;
  if (!oint_kind(t) || !cmp_operand_may_be_nil(c, node)) return 0;
  emit_oint_unwrap_ck(c, node, t, op, b);
  return 1;
}

/* See codegen_internal.h. */
int range_boxes_new(TyKind t) {
  return t == TY_RANGE || t == TY_FLOAT_RANGE || t == TY_STR_RANGE;
}

/* One id of File.chown / File#chown (#2987, #3104): nil leaves it as it is,
   -1 to chown(2). A literal nil, and a value that may be nil (a variable or
   parameter holding one, typed poly or optional), alike; an Integer is
   itself. Only the literal was mapped, so a nil arriving in a variable
   reached the Integer path and raised TypeError. */
void emit_chown_id(Compiler *c, int node, Buf *b) {
  if (nt_kind(c->nt, node) == NK_NilNode) { buf_puts(b, "-1LL"); return; }
  Repr nr = repr_of(c, node);
  if (nr.as_ty == TY_INT && nr.kind != RK_OPT) { emit_int_expr(c, node, b); return; }
  int tv = ++g_tmp;
  buf_printf(b, "({ sp_RbVal _t%d = ", tv);
  emit_boxed(c, node, b);
  buf_printf(b, "; sp_poly_nil_p(_t%d) ? (sp_int)-1 : sp_poly_to_int_arg(_t%d); })", tv, tv);
}

/* ---- Pruning unread pure constant initializations (#10592) ----
   A top-level or class/module-body constant assignment whose value is
   provably pure (cannot raise, run user code, or trigger an autoload),
   written once, in a dropped statement position, and never read or
   introspected by any emitted code needs neither its runtime assignment,
   nor its static slot / GC mark, nor the prologue features (regex, symbols,
   poly/class renderers) its initializer alone would pull in. */
static void cg_prune_consts_reset(void) {
  free(g_cgp.pruned_consts); g_cgp.pruned_consts = NULL; g_cgp.pruned_consts_n = 0;
  free(g_cgp.pruned_const_nodes); g_cgp.pruned_const_nodes = NULL; g_cgp.pruned_const_nodes_n = 0;
  g_cgp.pruned_const_any = 0;
}

int cg_const_pruned(const Compiler *c, int ci) {
  (void)c;
  return g_cgp.pruned_consts && ci >= 0 && ci < g_cgp.pruned_consts_n && g_cgp.pruned_consts[ci] != 0;
}

int cg_const_node_pruned(int id) {
  return g_cgp.pruned_const_nodes && id >= 0 && id < g_cgp.pruned_const_nodes_n && g_cgp.pruned_const_nodes[id] != 0;
}

int cg_node_only_pruned_const_val(const Compiler *c, int id) {
  if (!g_cgp.pruned_const_any || id < 0) return 0;
  const NodeTable *nt = c->nt;
  for (int depth = 0; depth < 32 && id >= 0; depth++) {
    if (cg_const_node_pruned(id)) return 1;
    NodeKind k = nt_kind(nt, id);
    if (k == NK_StatementsNode) {
      int n = 0; const int *v = nt_arr(nt, id, "body", &n);
      if (n <= 0) return 0;
      id = v[n - 1];
      continue;
    }
    if (k == NK_ClassNode || k == NK_ModuleNode) {
      id = nt_ref(nt, id, "body");
      continue;
    }
    return 0;
  }
  return 0;
}

int cg_has_pruned_consts(void) {
  return g_cgp.pruned_const_any != 0;
}

static int cp_scope_unemitted(Compiler *c, int id) {
  int si = id >= 0 && id < c->node_cap ? c->nscope[id] : 0;
  const Scope *sc = si > 0 && si < c->nscopes ? &c->scopes[si] : NULL;
  return sc && sc->def_node >= 0 && sc->name && !scope_written(c, &c->scopes[si]);
}

static int cp_is_const_reflect_name(const char *nm) {
  return nm && (is_const_query_name(nm) || is_constants_list_name(nm) ||
                is_const_set_name(nm) || is_remove_const_name(nm) ||
                is_autoload_query_name(nm) || is_code_eval_name(nm) || is_local_reflection(nm));
}

/* Does constant read/path `id` name `GC` in a position that may observe heap
   allocation counts (e.g. GC.stat, GC.stat_heap, GC.send, or escaping GC as a
   value)? Pure control calls like GC.start / GC.disable do not read counts. */
static int cp_gc_may_observe_allocs(Compiler *c, const int *par, int id) {
  const NodeTable *nt = c->nt;
  const char *kn = key_name(c, id), *nn = nt_str(nt, id, "name");
  if (!((kn && sp_streq(kn, "GC")) || (nn && sp_streq(nn, "GC")))) return 0;
  int p = par && id >= 0 && id < nt->count ? par[id] : -1;
  if (p >= 0 && nt_kind(nt, p) == NK_CallNode && nt_ref(nt, p, "receiver") == id) {
    const char *cn = nt_str(nt, p, "name");
    if (cn && (sp_streq(cn, "start") || sp_streq(cn, "enable") || sp_streq(cn, "disable") ||
               sp_streq(cn, "compact") || sp_streq(cn, "stress") || sp_streq(cn, "stress=") ||
               sp_streq(cn, "auto_compact") || sp_streq(cn, "auto_compact=")))
      return 0;
  }
  return 1;
}

/* Any emitted reflection, dynamic eval/send, ObjectSpace, GC.stat, const_added
   hook, or C extension can observe constants or allocated literals dynamically. */
static int cp_program_has_const_reflection(Compiler *c) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  if (c->n_cext_extensions > 0) return 1;
  if (an_user_method_kinds(c, "const_added")) return 1;
  NT_FOREACH_KIND(nt, NK_DefNode, id) {
    const char *dn = nt_str(nt, id, "name");
    if (dn && is_const_added_name(dn)) return 1;
  }
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k == NK_NONE || cp_scope_unemitted(c, id)) continue;
    if (k == NK_ConstantReadNode || k == NK_ConstantPathNode) {
      if (is_object_space_name(key_name(c, id)) || is_object_space_name(nt_str(nt, id, "name")) ||
          cp_gc_may_observe_allocs(c, par, id))
        return 1;
    }
    else if (k == NK_SuperNode || k == NK_ForwardingSuperNode) {
      int si = id < c->node_cap ? c->nscope[id] : 0;
      const char *sn = si > 0 && si < c->nscopes ? c->scopes[si].name : NULL;
      if (cp_is_const_reflect_name(sn)) return 1;
    }
    else if (k == NK_CallNode) {
      const char *nm = nt_str(nt, id, "name");
      if (!nm) continue;
      if (is_const_query_name(nm) || is_constants_list_name(nm) ||
          is_const_set_name(nm) || is_remove_const_name(nm) ||
          is_autoload_query_name(nm) || is_local_reflection(nm))
        return 1;
      if (is_class_eval_text_name(nm) || is_instance_eval_family(nm)) {
        int ac = 0;
        call_args(nt, id, &ac);
        if (nt_ref(nt, id, "block") < 0 || ac > 0) return 1;
      }
      else if (is_code_eval_name(nm)) return 1;
      if (is_send_family(nm)) {
        const char *sn = call_sent_name(nt, id, NULL);
        if (!sn || cp_is_const_reflect_name(sn)) return 1;
      }
      if (is_method_object_maker(nm)) {
        int ac = 0;
        const int *av = call_args(nt, id, &ac);
        if (ac >= 1 && av && av[0] >= 0) {
          NodeKind ak = nt_kind(nt, av[0]);
          const char *an = ak == NK_SymbolNode ? nt_str(nt, av[0], "value") :
                           ak == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
          if (!an || cp_is_const_reflect_name(an)) return 1;
        }
      }
    }
  }
  return 0;
}

int cg_program_has_const_reflection(Compiler *c) { return cp_program_has_const_reflection(c); }

static int cp_const_index(const Compiler *c, const LocalVar *lv) {
  if (!lv || !c->consts || lv < c->consts || lv >= c->consts + c->nconsts) return -1;
  return (int)(lv - c->consts);
}

static int cp_write_const_index(Compiler *c, int id) {
  HolderRef h;
  if (holder_of_node_slot(c, id, &h) && h.kind == HK_CONST) {
    int ci = cp_const_index(c, h.lv);
    if (ci >= 0) return ci;
  }
  NodeKind k = nt_kind(c->nt, id);
  int kn = (k == NK_ConstantPathWriteNode || k == NK_ConstantPathOrWriteNode ||
            k == NK_ConstantPathAndWriteNode || k == NK_ConstantPathOperatorWriteNode)
           ? nt_ref(c->nt, id, "target") : id;
  const char *ck = kn >= 0 ? const_key_at(c, kn) : NULL;
  HolderRef ch;
  return holder_const_slot(c, -1, ck, &ch) ? cp_const_index(c, ch.lv) : -1;
}

static int cp_builtin_method_unmodified(Compiler *c, int site, const char *cls, const char *nm) {
  return cls && nm && cplan_builtin_reopen_def(c, site, cls, nm, NULL) == -1;
}

static const char *cp_builtin_class_of_ty(TyKind t) {
  switch (t) {
    case TY_INT: return "Integer";
    case TY_FLOAT: return "Float";
    case TY_STRING: return "String";
    case TY_SYMBOL: return "Symbol";
    case TY_BOOL: return NULL;
    case TY_NIL: return "NilClass";
    case TY_RANGE: case TY_FLOAT_RANGE: case TY_STR_RANGE: case TY_OBJ_RANGE: return "Range";
    case TY_REGEX: return "Regexp";
    case TY_RATIONAL: return "Rational";
    case TY_COMPLEX: return "Complex";
    default:
      if (ty_is_array(t) || ty_is_obj_array(t)) return "Array";
      if (ty_is_hash(t)) return "Hash";
      return NULL;
  }
}

static const char *cp_builtin_class_of_node(Compiler *c, int id) {
  if (id < 0) return NULL;
  switch (nt_kind(c->nt, id)) {
    case NK_IntegerNode: return "Integer";
    case NK_FloatNode: return "Float";
    case NK_StringNode: return "String";
    case NK_SymbolNode: return "Symbol";
    case NK_TrueNode: return "TrueClass";
    case NK_FalseNode: return "FalseClass";
    case NK_NilNode: return "NilClass";
    case NK_RationalNode: return "Rational";
    case NK_ImaginaryNode: return "Complex";
    case NK_RegularExpressionNode: return "Regexp";
    case NK_ArrayNode: return "Array";
    case NK_HashNode: return "Hash";
    case NK_RangeNode: return "Range";
    default:
      return cp_builtin_class_of_ty(repr_as_ty(c, id));
  }
}

/* Is p a static, already-defined class/module path with no
   pending presence flag (so reading p cannot raise or load anything)? */
static int cp_static_class_path_pure(Compiler *c, int p, int depth) {
  const NodeTable *nt = c->nt;
  if (depth > 32) return 0;
  if (p < 0) return 1;
  NodeKind k = nt_kind(nt, p);
  if (k != NK_ConstantReadNode && k != NK_ConstantPathNode) return 0;
  if (k == NK_ConstantPathNode && !cp_static_class_path_pure(c, nt_ref(nt, p, "parent"), depth + 1))
    return 0;
  int ci = const_node_class_index(c, p);
  if (ci >= 0) {
    if (an_class_needs_presence(c, ci) || an_class_presence_is_read(c, ci)) return 0;
    if (c->classes[ci].is_builtin_const) return 1;
    int def = c->classes[ci].def_node;
    return def >= 0 && elab_cmp(elab_point_of(c, def), elab_point_from(c, p)) == PROG_BEFORE;
  }
  if (k == NK_ConstantReadNode) {
    const char *nm = nt_str(nt, p, "name");
    return nm && (is_builtin_class_name(nm) || is_builtin_module_name(nm));
  }
  return 0;
}

static int cp_is_wellknown_float_or_math_const(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_ConstantPathNode) return 0;
  if (holder_const_slot(c, id, const_key_at(c, id), NULL)) return 0;
  int par = nt_ref(nt, id, "parent");
  if (par < 0 || nt_kind(nt, par) != NK_ConstantReadNode) return 0;
  int pci = const_node_class_index(c, par);
  if (pci >= 0 && !(c->classes[pci].enclosing_class < 0 &&
                    (c->classes[pci].is_builtin_const || is_builtin_reopen(c->classes[pci].name))))
    return 0;
  return is_pure_numeric_const(nt_str(nt, par, "name"), nt_str(nt, id, "name"));
}

static int cp_expr_is_pure(Compiler *c, int id, int depth);
int cg_expr_is_pure(Compiler *c, int id) { return cp_expr_is_pure(c, id, 0); }

static int cp_hash_key_pure(Compiler *c, int id, int site, int depth) {
  const NodeTable *nt = c->nt;
  if (id < 0 || depth > 64) return 0;
  const char *cls = NULL;
  switch (nt_kind(nt, id)) {
    case NK_StringNode: cls = "String"; break;
    case NK_SymbolNode: cls = "Symbol"; break;
    case NK_IntegerNode: cls = "Integer"; break;
    case NK_FloatNode: cls = "Float"; break;
    case NK_TrueNode: cls = "TrueClass"; break;
    case NK_FalseNode: cls = "FalseClass"; break;
    case NK_NilNode: cls = "NilClass"; break;
    case NK_RegularExpressionNode:
      if (!cp_expr_is_pure(c, id, depth + 1)) return 0;
      cls = "Regexp";
      break;
    case NK_ConstantReadNode:
    case NK_ConstantPathNode: {
      if (!cp_expr_is_pure(c, id, depth + 1)) return 0;
      TyKind t = repr_as_ty(c, id);
      if (t == TY_BOOL)
        return cp_builtin_method_unmodified(c, site, "TrueClass", "hash") &&
               cp_builtin_method_unmodified(c, site, "TrueClass", "eql?") &&
               cp_builtin_method_unmodified(c, site, "FalseClass", "hash") &&
               cp_builtin_method_unmodified(c, site, "FalseClass", "eql?");
      cls = (t == TY_STRING || t == TY_SYMBOL || t == TY_INT || t == TY_FLOAT || t == TY_NIL || t == TY_REGEX)
            ? cp_builtin_class_of_ty(t) : NULL;
      break;
    }
    default:
      return 0;
  }
  return cls && cp_builtin_method_unmodified(c, site, cls, "hash") &&
         cp_builtin_method_unmodified(c, site, cls, "eql?");
}

/* True when freezing `id` (already known pure) cannot mutate any object
   reachable outside `id`: either `id` evaluates to an always-frozen immediate/
   immutable value, or `id` constructs a fresh unshared object (literal array,
   hash, string, range, regexp, unary + on string literal, or nested freeze
   of a fresh receiver). */
static int cp_expr_is_fresh_for_freeze(Compiler *c, int id, int depth) {
  const NodeTable *nt = c->nt;
  if (id < 0 || depth > 64) return 0;
  switch (nt_kind(nt, id)) {
    case NK_IntegerNode:
    case NK_FloatNode:
    case NK_TrueNode:
    case NK_FalseNode:
    case NK_NilNode:
    case NK_SymbolNode:
    case NK_RationalNode:
    case NK_ImaginaryNode:
    case NK_StringNode:
    case NK_RegularExpressionNode:
    case NK_ArrayNode:
    case NK_HashNode:
    case NK_RangeNode:
      return 1;
    case NK_ParenthesesNode: {
      int body = nt_ref(nt, id, "body");
      if (body < 0) return 1;
      if (nt_kind(nt, body) != NK_StatementsNode)
        return cp_expr_is_fresh_for_freeze(c, body, depth + 1);
      int n = 0; const int *st = nt_arr(nt, body, "body", &n);
      return n <= 0 ? 1 : cp_expr_is_fresh_for_freeze(c, st[n - 1], depth + 1);
    }
    case NK_CallNode: {
      const char *nm = nt_str(nt, id, "name");
      int recv = nt_ref(nt, id, "receiver");
      if (!nm || recv < 0) return 0;
      if (is_freeze_name(nm)) return cp_expr_is_fresh_for_freeze(c, recv, depth + 1);
      if (is_unary_sign(nm) || is_add_sub_mul(nm)) return 1;
      return 0;
    }
    default: {
      TyKind t = repr_as_ty(c, id);
      return t == TY_INT || t == TY_FLOAT || t == TY_SYMBOL || t == TY_BOOL ||
             t == TY_NIL || t == TY_RATIONAL || t == TY_COMPLEX;
    }
  }
}

/* Strictly sound purity predicate for constant initializers: returns 1 only
   when evaluating `id` cannot raise, cannot run user code, cannot mutate
   external state, and cannot trigger an autoload. */
static int cp_expr_is_pure(Compiler *c, int id, int depth) {
  const NodeTable *nt = c->nt;
  if (id < 0 || depth > 64) return 0;
  switch (nt_kind(nt, id)) {
    case NK_IntegerNode:
    case NK_FloatNode:
    case NK_TrueNode:
    case NK_FalseNode:
    case NK_NilNode:
    case NK_StringNode:
    case NK_SymbolNode:
    case NK_RationalNode:
    case NK_ImaginaryNode:
      return 1;
    case NK_RegularExpressionNode: {
      const char *src = nt_str(nt, id, "unescaped");
      if (!src) return 0;
      int flg = re_engine_flags(nt_regexp_opts(nt, id));
      return sp_re_literal_error(src, (int)strlen(src), flg) == NULL;
    }
    case NK_ParenthesesNode: {
      int body = nt_ref(nt, id, "body");
      if (body < 0) return 1;
      if (nt_kind(nt, body) != NK_StatementsNode) return cp_expr_is_pure(c, body, depth + 1);
      int n = 0; const int *st = nt_arr(nt, body, "body", &n);
      for (int i = 0; i < n; i++) if (!cp_expr_is_pure(c, st[i], depth + 1)) return 0;
      return 1;
    }
    case NK_ArrayNode: {
      int n = 0; const int *els = nt_arr(nt, id, "elements", &n);
      for (int i = 0; i < n; i++) {
        if (els[i] < 0 || nt_kind(nt, els[i]) == NK_SplatNode) return 0;
        if (!cp_expr_is_pure(c, els[i], depth + 1)) return 0;
      }
      return 1;
    }
    case NK_HashNode: {
      int n = 0; const int *els = nt_arr(nt, id, "elements", &n);
      for (int i = 0; i < n; i++) {
        if (els[i] < 0 || nt_kind(nt, els[i]) != NK_AssocNode) return 0;
        if (!cp_hash_key_pure(c, nt_ref(nt, els[i], "key"), els[i], depth + 1)) return 0;
        if (!cp_expr_is_pure(c, nt_ref(nt, els[i], "value"), depth + 1)) return 0;
      }
      return 1;
    }
    case NK_RangeNode: {
      int l = nt_ref(nt, id, "left"), r = nt_ref(nt, id, "right");
      if (l >= 0 && !cp_expr_is_pure(c, l, depth + 1)) return 0;
      if (r >= 0 && !cp_expr_is_pure(c, r, depth + 1)) return 0;
      if (l >= 0 && r >= 0) {
        NodeKind lk = nt_kind(nt, l), rk = nt_kind(nt, r);
        if (lk != rk) return 0;
        const char *cls = lk == NK_IntegerNode ? "Integer" :
                          lk == NK_FloatNode   ? "Float" :
                          lk == NK_StringNode  ? "String" : NULL;
        if (!cls || !cp_builtin_method_unmodified(c, id, cls, "<=>")) return 0;
      }
      return 1;
    }
    case NK_ConstantReadNode:
    case NK_ConstantPathNode: {
      if (cp_is_wellknown_float_or_math_const(c, id)) return 1;
      if (nt_kind(nt, id) == NK_ConstantPathNode) {
        int par = nt_ref(nt, id, "parent");
        if (par >= 0 && !cp_static_class_path_pure(c, par, 0)) return 0;
        if (par >= 0 && const_path_on_class_value(c, id, repr_as_ty(c, par))) return 0;
      }
      HolderRef h;
      if (holder_of_node_slot(c, id, &h) && h.kind == HK_CONST && h.lv) {
        LocalVar *lv = h.lv;
        return !const_has_flag(lv) && lv->type != TY_UNKNOWN && lv->type != TY_VOID &&
               !lv->init_guarded && an_const_read_finds(c, id, lv->name);
      }
      return cp_static_class_path_pure(c, id, 0);
    }
    case NK_CallNode: {
      if (nt_ref(nt, id, "block") >= 0 || nt_safe_nav(nt, id)) return 0;
      int recv = nt_ref(nt, id, "receiver");
      const char *nm = nt_str(nt, id, "name");
      if (recv < 0 || !nm) return 0;
      int argc = 0; const int *argv = call_args(nt, id, &argc);
      if (argc == 0 && is_freeze_name(nm)) {
        if (!cp_expr_is_pure(c, recv, depth + 1)) return 0;
        if (!cp_expr_is_fresh_for_freeze(c, recv, depth + 1)) return 0;
        const char *rcls = cp_builtin_class_of_node(c, recv);
        if (!rcls) {
          if (repr_as_ty(c, recv) == TY_BOOL)
            return cplan_builtin_call(c, id) ||
                   (cp_builtin_method_unmodified(c, id, "TrueClass", "freeze") &&
                    cp_builtin_method_unmodified(c, id, "FalseClass", "freeze"));
          return 0;
        }
        return cplan_builtin_call(c, id) || cp_builtin_method_unmodified(c, id, rcls, "freeze");
      }
      if (argc == 0 && is_unary_sign(nm)) {
        if (!cp_expr_is_pure(c, recv, depth + 1)) return 0;
        TyKind rt = repr_as_ty(c, recv);
        if (rt == TY_FLOAT)
          return cplan_builtin_call(c, id) || cp_builtin_method_unmodified(c, id, "Float", nm);
        if (rt == TY_INT) {
          int ok = !is_unary_minus(nm) || g_wrap_mode || (g_promote_mode && !g_no_bigint);
          if (!ok && nt_kind(nt, recv) == NK_IntegerNode && !nt_str(nt, recv, "bigval")) {
            int64_t v = nt_int(nt, recv, "value", 0);
            int64_t lo = sp_target_int_bits == 32 ? (int64_t)INT32_MIN : INT64_MIN;
            ok = v > lo;
          }
          if (ok) return cplan_builtin_call(c, id) || cp_builtin_method_unmodified(c, id, "Integer", nm);
        }
        if (!is_unary_minus(nm) && nt_kind(nt, recv) == NK_StringNode)
          return cplan_builtin_call(c, id) || cp_builtin_method_unmodified(c, id, "String", "+@");
        return 0;
      }
      if (argc == 1 && argv && is_add_sub_mul(nm)) {
        int a0 = argv[0];
        if (a0 < 0) return 0;
        if (nt_kind(nt, recv) == NK_IntegerNode && nt_kind(nt, a0) == NK_IntegerNode &&
            !nt_str(nt, recv, "bigval") && !nt_str(nt, a0, "bigval")) {
          int64_t lv = nt_int(nt, recv, "value", 0);
          int64_t rv = nt_int(nt, a0, "value", 0);
          if (lv >= -1000000000LL && lv <= 1000000000LL && rv >= -1000000000LL && rv <= 1000000000LL) {
            int64_t res = nm[0] == '+' ? lv + rv : nm[0] == '-' ? lv - rv : lv * rv;
            int64_t lo = sp_target_int_bits == 32 ? (int64_t)INT32_MIN : INT64_MIN;
            int64_t hi = sp_target_int_bits == 32 ? (int64_t)INT32_MAX : INT64_MAX;
            if (res >= lo && res <= hi)
              return cplan_builtin_call(c, id) || cp_builtin_method_unmodified(c, id, "Integer", nm);
          }
        }
        if (nt_kind(nt, recv) == NK_FloatNode && nt_kind(nt, a0) == NK_FloatNode)
          return cplan_builtin_call(c, id) || cp_builtin_method_unmodified(c, id, "Float", nm);
      }
      return 0;
    }
    default:
      return 0;
  }
}

typedef struct {
  const char **keys;
  int *head;
  int *next;
  unsigned char *consumed; /* bit 1: marked non-plain, bit 2: marked live */
  size_t mask;
} CpLeafIndex;

static uint32_t cp_leaf_hash(const char *s) {
  uint32_t h = 2166136261u;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    h ^= *p;
    h *= 16777619u;
  }
  return h;
}

static void cp_leaf_index_init(CpLeafIndex *lix, const Compiler *c) {
  int nc = c->nconsts;
  size_t cap = 16;
  while (cap < (size_t)nc * 2) cap <<= 1;
  lix->keys = sp_xcalloc(cap, sizeof(const char *));
  lix->head = sp_xmalloc(sizeof(int) * cap);
  lix->next = sp_xmalloc(sizeof(int) * (size_t)nc);
  lix->consumed = sp_xcalloc(cap, 1);
  lix->mask = cap - 1;
  for (size_t i = 0; i < cap; i++) lix->head[i] = -1;
  for (int i = 0; i < nc; i++) {
    lix->next[i] = -1;
    const char *lf = const_key_leaf(c->consts[i].name);
    if (!lf) continue;
    size_t s = (size_t)cp_leaf_hash(lf) & lix->mask;
    while (lix->keys[s] && !sp_streq(lix->keys[s], lf)) s = (s + 1) & lix->mask;
    if (!lix->keys[s]) lix->keys[s] = lf;
    lix->next[i] = lix->head[s];
    lix->head[s] = i;
  }
}

static void cp_leaf_index_free(CpLeafIndex *lix) {
  free(lix->keys);
  free(lix->head);
  free(lix->next);
  free(lix->consumed);
}

static int cp_leaf_index_find(const CpLeafIndex *lix, const char *leaf) {
  if (!leaf) return -1;
  size_t s = (size_t)cp_leaf_hash(leaf) & lix->mask;
  while (lix->keys[s]) {
    if (sp_streq(lix->keys[s], leaf)) return (int)s;
    s = (s + 1) & lix->mask;
  }
  return -1;
}

static void cp_mark_leaf_non_plain(CpLeafIndex *lix, const char *leaf, unsigned char *non_plain) {
  int s = cp_leaf_index_find(lix, leaf);
  if (s < 0 || (lix->consumed[s] & 1)) return;
  lix->consumed[s] |= 1;
  for (int j = lix->head[s]; j >= 0; j = lix->next[j]) non_plain[j] = 1;
}

static void cp_mark_const_live(int ci, unsigned char *pruned, int *wl, int *wl_tail) {
  if (ci >= 0 && pruned[ci]) {
    pruned[ci] = 0;
    wl[(*wl_tail)++] = ci;
  }
}

static void cp_mark_leaf_live(CpLeafIndex *lix, const char *leaf, unsigned char *pruned, int *wl, int *wl_tail) {
  int s = cp_leaf_index_find(lix, leaf);
  if (s < 0 || (lix->consumed[s] & 2)) return;
  lix->consumed[s] |= 2;
  for (int j = lix->head[s]; j >= 0; j = lix->next[j])
    cp_mark_const_live(j, pruned, wl, wl_tail);
}

static void cp_process_read_node(Compiler *c, const int *par, int id, CpLeafIndex *lix,
                                 unsigned char *pruned, int *wl, int *wl_tail) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, id);
  if (k != NK_ConstantReadNode && k != NK_ConstantPathNode) return;
  int p = par[id];
  if (p >= 0) {
    NodeKind pk = nt_kind(nt, p);
    if ((pk == NK_ConstantPathWriteNode || pk == NK_ConstantPathOrWriteNode ||
         pk == NK_ConstantPathAndWriteNode || pk == NK_ConstantPathOperatorWriteNode) &&
        nt_ref(nt, p, "target") == id)
      return;
    if (nt_is_class_or_mod_kind(pk) && nt_ref(nt, p, "constant_path") == id)
      return;
  }
  int hit = 0;
  HolderRef h;
  if (holder_of_node_slot(c, id, &h) && h.kind == HK_CONST) {
    int ci = cp_const_index(c, h.lv);
    if (ci >= 0) { hit = 1; cp_mark_const_live(ci, pruned, wl, wl_tail); }
  }
  const char *ck = const_key_at(c, id);
  HolderRef ch;
  int ci2 = holder_const_slot(c, id, ck, &ch) ? cp_const_index(c, ch.lv) : -1;
  if (ci2 >= 0) { hit = 1; cp_mark_const_live(ci2, pruned, wl, wl_tail); }
  /* A conditional assignment or include can select either slot. */
  ConstMixinChoice choice;
  if (ci2 >= 0 && const_read_mixin_choice(c, id, ch.lv, &choice)) {
    const LocalVar *other = choice.candidate == ch.lv ? choice.fallback : choice.candidate;
    cp_mark_const_live(cp_const_index(c, other), pruned, wl, wl_tail);
  }
  const LocalVar *alt = const_mixin_fallback_slot(c, id);
  if (alt) cp_mark_const_live(cp_const_index(c, alt), pruned, wl, wl_tail);
  if (ci2 >= 0) {
    int n;
    ConstFallback *slots = const_fallbacks(c, id, ch.lv, &n);
    for (int i = 1; i < n; i++) cp_mark_const_live(cp_const_index(c, slots[i].lv), pruned, wl, wl_tail);
    free(slots);
  }
  if (k == NK_ConstantPathNode) {
    int par_id = nt_ref(nt, id, "parent");
    int dyn = par_id >= 0 && (!nt_is_const_ref_kind(nt_kind(nt, par_id)) ||
                              const_path_on_class_value(c, id, repr_as_ty(c, par_id)));
    if (dyn || (!hit && const_node_class_index(c, id) < 0))
      cp_mark_leaf_live(lix, nt_str(nt, id, "name"), pruned, wl, wl_tail);
  }
  else if (!hit && const_node_class_index(c, id) < 0) {
    const char *nm = nt_str(nt, id, "name");
    if (nm && !is_builtin_class_name(nm) && !is_builtin_module_name(nm) && !comp_is_wellknown_const(nm))
      cp_mark_leaf_live(lix, nm, pruned, wl, wl_tail);
  }
}

static void cp_scan_live_subtree(Compiler *c, const int *par, int root, CpLeafIndex *lix,
                                 unsigned char *pruned, int *wl, int *wl_tail, int depth) {
  const NodeTable *nt = c->nt;
  if (root < 0 || root >= nt->count || depth > 200) return;
  if (!cp_scope_unemitted(c, root))
    cp_process_read_node(c, par, root, lix, pruned, wl, wl_tail);
  for (int i = 0, nr = nt_num_refs(nt, root); i < nr; i++)
    cp_scan_live_subtree(c, par, nt_ref_at(nt, root, i), lix, pruned, wl, wl_tail, depth + 1);
  for (int i = 0, na = nt_num_arrs(nt, root); i < na; i++) {
    int an = 0; const int *ids = nt_arr_at(nt, root, i, &an);
    for (int j = 0; j < an; j++)
      cp_scan_live_subtree(c, par, ids[j], lix, pruned, wl, wl_tail, depth + 1);
  }
}

static void cp_drain_live_worklist(Compiler *c, const int *par, const int *write_node,
                                   CpLeafIndex *lix, unsigned char *pruned,
                                   int *wl, int *wl_head, int *wl_tail) {
  while (*wl_head < *wl_tail) {
    int ci = wl[(*wl_head)++];
    if (write_node[ci] >= 0)
      cp_scan_live_subtree(c, par, write_node[ci], lix, pruned, wl, wl_tail, 0);
  }
}

void cg_prune_unread_pure_consts(Compiler *c) {
  cg_prune_consts_reset();
  if (!c || c->nconsts <= 0 || !c->nt || c->nt->count <= 0) return;
  /* Layer-1 extension builds (--ext-init) emit a host-callable library init
     rather than a closed whole-program executable; keep top-level constants. */
  if (g_ext_init_name) return;
  if (cp_program_has_const_reflection(c)) return;
  const NodeTable *nt = c->nt;
  int nc = c->nconsts, nn = nt->count;
  const int *par = comp_parent_map(c);
  CpLeafIndex lix;
  cp_leaf_index_init(&lix, c);
  int *write_count = sp_xcalloc((size_t)nc, sizeof(int));
  int *write_node = sp_xmalloc(sizeof(int) * (size_t)nc);
  unsigned char *non_plain = sp_xcalloc((size_t)nc, 1);
  for (int i = 0; i < nc; i++) write_node[i] = -1;
  for (int id = 0; id < nn; id++) {
    NodeKind k = nt_kind(nt, id);
    uint32_t t = nt_kind_traits(k);
    if (!(t & NTK_CONST_SLOT) || !(t & NTK_ANY_WRITE)) continue;
    int ci = cp_write_const_index(c, id);
    if (ci >= 0) {
      write_count[ci]++;
      if (t & NTK_PLAIN_W) write_node[ci] = id;
      else non_plain[ci] = 1;
    } else {
      int kn = ((t & NTK_CPATH) && !(t & NTK_TARGET)) ? nt_ref(nt, id, "target") : id;
      cp_mark_leaf_non_plain(&lix, kn >= 0 ? nt_str(nt, kn, "name") : NULL, non_plain);
    }
  }
  unsigned char *pruned = sp_xcalloc((size_t)nc, 1);
  int any_cand = 0;
  for (int i = 0; i < nc; i++) {
    LocalVar *lv = &c->consts[i];
    int w = write_node[i];
    if (write_count[i] != 1 || non_plain[i] || w < 0) continue;
    if (cp_scope_unemitted(c, w)) continue;
    if (lv->type == TY_UNKNOWN || lv->type == TY_CLASS || lv->type == TY_VOID || lv->init_guarded) continue;
    if (elab_builder_class(c, w) >= 0 || comp_class_of_def(c, w) >= 0 || comp_class_c_name_exists(c, lv->name)) continue;
    if (comp_is_wellknown_const(lv->name) || is_builtin_class_name(lv->name) || is_builtin_module_name(lv->name)) continue;
    if (!nt_in_top_or_class_body(nt, par, w)) continue;
    if (nt_kind(nt, w) == NK_ConstantPathWriteNode) {
      int tgt = nt_ref(nt, w, "target");
      int crecv = tgt >= 0 ? nt_ref(nt, tgt, "parent") : -1;
      if (crecv >= 0 && !cp_static_class_path_pure(c, crecv, 0)) continue;
    }
    /* (or a value the analysis left unbuilt, an_dead_const_write: its lambdas are made, not run) */
    if (!cp_expr_is_pure(c, nt_ref(nt, w, "value"), 0) && !an_dead_const_write(w)) continue;
    pruned[i] = 1;
    any_cand = 1;
  }
  if (any_cand) {
    unsigned char *skip = sp_xcalloc((size_t)nn, 1);
    int *wl = sp_xmalloc(sizeof(int) * (size_t)nc);
    int wl_head = 0, wl_tail = 0;
    for (int i = 0; i < nc; i++)
      if (pruned[i] && write_node[i] >= 0) nt_subtree_mark(nt, write_node[i], skip);
    for (int id = 0; id < nn; id++) {
      if (skip[id] || cp_scope_unemitted(c, id)) continue;
      cp_process_read_node(c, par, id, &lix, pruned, wl, &wl_tail);
    }
    cp_drain_live_worklist(c, par, write_node, &lix, pruned, wl, &wl_head, &wl_tail);
    if (g_decide_on) {
      for (int i = 0; i < nc; i++)
        if (pruned[i] && !decide_node(nt, write_node[i], "const-prune", c->consts[i].name))
          cp_mark_const_live(i, pruned, wl, &wl_tail);
      cp_drain_live_worklist(c, par, write_node, &lix, pruned, wl, &wl_head, &wl_tail);
    }
    free(wl);
    memset(skip, 0, (size_t)nn);
    for (int i = 0; i < nc; i++)
      if (pruned[i] && write_node[i] >= 0) {
        nt_subtree_mark(nt, write_node[i], skip);
        g_cgp.pruned_const_any = 1;
      }
    if (g_cgp.pruned_const_any) {
      g_cgp.pruned_consts = pruned;
      g_cgp.pruned_consts_n = nc;
      g_cgp.pruned_const_nodes = skip;
      g_cgp.pruned_const_nodes_n = nn;
      pruned = NULL;
      skip = NULL;
    }
    free(skip);
  }
  cp_leaf_index_free(&lix);
  free(pruned);
  free(write_count);
  free(write_node);
  free(non_plain);
}

/* A direct read of the slot this producer rooted in its prelude. */
void emit_rooted_pre_result(Buf *b, int tmp) {
  OperandResult *result = b->len ? NULL : view_operand_result(b);
  buf_printf(b, "_t%d", tmp);
  if (result) {
    result->tmp = tmp;
    result->pre_end = g_pre->len;
    result->value_end = b->len;
  }
}

/* Emit `<ctype> _t<tmp> = <node>; ` into `b` (at a C statement boundary),
   capturing any g_pre prelude produced by `node` into a fresh side buffer
   and draining it ahead of the declaration so it cannot leak ahead of
   earlier operands or splice backward past partial lines in `b`. */
void emit_captured_init(Compiler *c, CgEmitMode mode, int node, const char *ctype, int tmp, Buf *b) {
  Buf pre = {0}, v = {0}, *sv = cg_pre_capture(&pre);
  switch (mode) {
    case CE_EXPR:  emit_expr(c, node, &v); break;
    case CE_BOXED: emit_boxed(c, node, &v); break;
    case CE_INT:   emit_int_expr(c, node, &v); break;
  }
  cg_pre_restore(sv);
  buf_drain_to(&pre, b);
  buf_printf(b, "%s _t%d = %s; ", ctype, tmp,
             (v.p && v.p[0]) ? v.p : (mode == CE_INT ? "0" : mode == CE_BOXED ? "sp_box_nil()" : "NULL"));
  free(v.p);
}

/* Does the program call Hash#compare_by_identity (written, or an arm of a run-time name's dispatch)? Only then can a
   Hash be in the identity mode, and a new Hash made of one copy it (CRuby's select, reject, transform_values, ...). */
/* (one that may run, on a receiver that may be a Hash: a Set's own, in the set package, does not count) */
int cg_program_cbi(Compiler *c) {
  static const Compiler *memo_c;
  static int memo;
  if (memo_c == c) return memo;
  memo_c = c;
  memo = 0;
  for (int a = an_calls_named_first(c, "compare_by_identity"); a >= 0 && !memo; a = an_calls_named_next(a)) {
    int sc = c->nscope[a];
    if (sc < 0 || sc >= c->nscopes || !comp_scope_may_run(c, sc)) continue;
    int r = nt_ref(c->nt, a, "receiver");
    TyKind rt = r >= 0 ? repr_as_ty(c, r) : TY_UNKNOWN;
    if (r < 0 || ty_is_hash(rt) || rt == TY_POLY || ty_is_unknown_or_void(rt)) memo = 1;
  }
  return memo;
}
/* The identity mode of Hash _t<src> (of kind st) copied onto the new Hash _t<dst> (of kind dt), as a line of b at
   indent ind, where both kinds carry it and the program can set it (cg_program_cbi) */
void emit_hash_ident_copy(Compiler *c, TyKind dt, int dst, TyKind st, int src, Buf *b, int ind) {
  if (!cg_program_cbi(c) || (dt != TY_POLY_POLY_HASH && dt != TY_SYM_POLY_HASH) ||
      (st != TY_POLY_POLY_HASH && st != TY_SYM_POLY_HASH)) return;
  emit_indent(b, ind);
  buf_printf(b, "_t%d->ident = _t%d->ident;\n", dst, src);
}
