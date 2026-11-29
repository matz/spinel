/* codegen_call_class.c -- emit_call_body's arms of Class and Module: reflection, constructors, class methods.
   Moved from emit_call_body (codegen_call.c) unchanged: each function holds
   a run of its arms, in their order, and answers 1 when one emitted the call
   (codegen_call_arms.h). */

#include "codegen_internal.h"
#include "repr.h"
#include "codegen_poly.h"
#include "builtin_ops.h"
#include "call_plan.h"
#include "method_table_check.h"
#include "codegen_call_arms.h"
#include "share.h"
#include "value_pos.h"

/* The class value of builtin class `name`, as the compiler writes it: the
   reopening's class index when the program reopens the class, the index the
   constant names it by (cv_builtin_class_index), else the builtin's id and
   name. A class has one value either way, so a switch over class values
   needs one label for it. The one place that spells a builtin's class
   value. */
void emit_builtin_class_value(Compiler *c, const char *name, Buf *b) {
  int k = cv_builtin_class_index(c, name);
  if (k >= 0) buf_printf(b, "((sp_Class){%d})", k);
  else buf_printf(b, "((sp_Class){%d, SPL(\"%s\")})", builtin_class_val_id(name), name);
}

/* The class value the builtin chain answers (a superclass), its C written
   as fmt: named as emit_builtin_class_value names a class, through the
   generated sp_cls_canon when the program reopens a builtin, so a reopened
   one is its index */
void emit_cv_canon(Compiler *c, Buf *b, const char *fmt, ...) {
  Buf e = {0};
  va_list ap; va_start(ap, fmt); buf_vsetf(&e, fmt, ap); va_end(ap);
  if (comp_reopens_cv_builtin(c)) { buf_puts(b, "sp_cls_canon("); buf_puts(b, e.p); buf_puts(b, ")"); }
  else buf_puts(b, e.p);
  free(e.p);
}

/* The arm of a Class-value constructor call (cplan_cv_ctor) for class ci, an
   Array or Hash subclass it builds (cplan_cv_ctor_builds): the builtin builds
   the contents from the call's boxed arguments (argc_txt, argv_txt: C text),
   and a blank instance of the class takes them over, as CRuby's `[]` and the
   builtin `new` do without running an initialize. The contents are taken in
   the kind the class's Array holds (class_value_fill_evidence made it one
   they fit). */
static void emit_cv_ctor_arm(Compiler *c, int id, int ci, const char *argc_txt, const char *argv_txt, int rt2, Buf *b) {
  int hash = comp_ary_is_hash(c, ci), aref = cplan_cv_ctor(c, id) == CVC_AREF;
  const char *ct = arysub_array_ctype(c, ci);
  TyKind kd = comp_ary_kind(c, ci);
  /* (class_value_fill_evidence made the kind one the contents fit) */
  if (hash ? kd != TY_POLY_POLY_HASH : !array_new_copies(kd))
    unsupported(c, id, "a class value builds an Array or Hash subclass whose kind its arguments do not fit");
  char blk[24] = "NULL";
  if (g_ctor_blk_tmp >= 0) snprintf(blk, sizeof blk, "_t%d", g_ctor_blk_tmp);
  buf_printf(b, "case %d: ", ci);
  buf_puts(b, "{ sp_RbVal _b = ");
  if (aref) buf_printf(b, "sp_builtin_class_aref('%c', %s, %s); ", hash ? 'H' : 'A', argc_txt, argv_txt);
  else buf_printf(b, "sp_builtin_class_new('%c', %s, %s, %s); ", hash ? 'H' : 'A', argc_txt, argv_txt, blk);
  buf_printf(b, "SP_GC_ROOT_RBVAL(_b); sp_%s *_s = sp_%s__alloc(); SP_GC_ROOT(_s); ", c->classes[ci].c_name, c->classes[ci].c_name);
  /* (the contents arrive as the boxed Array; a typed kind takes them by element) */
  if (hash || kd == TY_POLY_ARRAY) buf_printf(b, "%s *_o = (%s *)_b.v.p; ", ct, ct);
  else buf_printf(b, "%s *_o = %s_from_poly_array((sp_PolyArray *)_b.v.p); SP_GC_ROOT(_o); ", ct, ct);
  buf_printf(b, "%s_replace((%s *)_s, _o); ", ct, ct);
  if (hash)
    buf_puts(b, "sp_gc_wb((void *)_s); ((sp_PolyPolyHash *)_s)->default_v = _o->default_v; "
                "((sp_PolyPolyHash *)_s)->dproc = _o->dproc; ((sp_PolyPolyHash *)_s)->dproc_self = _o->dproc_self; ");
  buf_printf(b, "_t%d = sp_box_obj(_s, ", rt2);
  arysub_box_id(c, ty_object(ci), b);
  buf_puts(b, "); } break; ");
}
/* ...for `new` with its arguments in the boxed temps atmp */
static int emit_cv_new_arm(Compiler *c, int id, int ci, int argc, const int *atmp, int rt2, Buf *b) {
  if (!cplan_cv_ctor_builds(c, id, ci)) return 0;
  Buf av; memset(&av, 0, sizeof av);
  buf_puts(&av, "(sp_RbVal[]){");
  for (int a = 0; a < argc; a++) buf_printf(&av, "%s_t%d", a ? ", " : "", atmp[a]);
  buf_puts(&av, "}");
  char an[24]; snprintf(an, sizeof an, "%d", argc);
  emit_cv_ctor_arm(c, id, ci, an, av.p, rt2, b);
  free(av.p);
  return 1;
}

static void emit_cv_positional_new_arm(Compiler *c, int id, int ci, int argc, const int *argv, const int *atmp, int rt2,
                                       CtorArityArms *aerr, const char *rtid, Buf *b);
/* `k[args]` on a Class value (cplan_cv_ctor): an arm per Array or Hash
   subclass the fact says it builds, the arm of `new` for each Struct or
   Data class (cplan_cv_ctor's `[]` is their `new`, cplan_as_new), and for
   Array and Hash themselves (their reopenings, if the program has them, by
   index and by builtin id); any other class has no `[]`. The result is
   boxed. */
static int emit_class_value_aref(Compiler *c, int id, Buf *b, int recv, int argc, const int *argv) {
  if (cplan_cv_ctor(c, id) != CVC_AREF || repr_of(c, id).kind != RK_BOXED) return 0;
  int kt = ++g_tmp, rt2 = ++g_tmp;
  buf_printf(b, "({ sp_Class _t%d = ", kt); emit_expr(c, recv, b); buf_puts(b, "; ");
  int sv_cbt = hoist_ctor_block(c, id, b);
  Buf av; memset(&av, 0, sizeof av);
  buf_puts(&av, argc ? "(sp_RbVal[]){" : "NULL");
  int *atmp = calloc((size_t)(argc > 0 ? argc : 1), sizeof(int));
  if (!atmp) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  for (int a = 0; a < argc; a++) {
    atmp[a] = ++g_tmp;
    buf_printf(b, "sp_RbVal _t%d = ", atmp[a]); emit_boxed(c, argv[a], b);
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ", atmp[a]);
    buf_printf(&av, "%s_t%d", a ? ", " : "", atmp[a]);
  }
  if (argc) buf_puts(&av, "}");
  char an[24]; snprintf(an, sizeof an, "%d", argc);
  emit_class_value_new_switch(c, recv, rt2, kt, 0, NULL, b);
  CtorArityArms aerr = {0};
  for (int ci = 0; ci < c->nclasses; ci++)
    if (cplan_cv_ctor_builds(c, id, ci)) emit_cv_ctor_arm(c, id, ci, an, av.p, rt2, b);
    else if (cplan_as_new(c, id, ci)) emit_cv_positional_new_arm(c, id, ci, argc, argv, atmp, rt2, &aerr, NULL, b);
  ctor_arity_emit(&aerr, b);
  /* Array and Hash themselves: their reopening's class index when the
     program has one, else the builtin id */
  for (int hash = 0; hash < 2; hash++) {
    int core = hash ? CORE_HASH : CORE_ARRAY, ri = comp_core_class(c, core);
    buf_printf(b, "case %d: ", ri >= 0 ? ri : builtin_class_id(core_class_name(core)));
    buf_printf(b, "{ _t%d = sp_builtin_class_aref('%c', %s, %s); } break; ", rt2, hash ? 'H' : 'A', an, av.p);
  }
  buf_printf(b, "default: sp_raise_nomethod(sp_sprintf(\"undefined method '[]' for class %%s\", sp_class_to_s(_t%d))); break; } _t%d; })",
             kt, rt2);
  g_ctor_blk_tmp = sv_cbt;
  free(av.p); free(atmp);
  return 1;
}

/* Does `obj.class.name`'s dispatch switch over cid and the classes below it
   have an arm that answers an sp_oint / sp_ofloat? Then the switch's value
   is one, the other arms' plain values wrapped. Whether the call's value can
   be nil is analysis's (nullable_int_value); this is the C type of call
   `call`'s switch, which every receiver's call gets. */
int class_switch_arm_oint(Compiler *c, int call, int cid, const char *name) {
  if (cid < 0 || cid >= c->nclasses || !name) return 0;
  int mi = call_target(c, call, cid, name, CT_CMETHOD, NULL);
  if (mi < 0) return 0;
  TyKind r = (TyKind)c->scopes[mi].ret;   /* every arm answers this, or the switch is a poly value */
  if (!oint_kind(r)) return 0;
  int any = method_ret_is_oint(&c->scopes[mi]);
  int nd = 0;
  const int *ds = comp_descendants(c, cid, &nd);
  for (int i = 0; i < nd; i++) {
    int kmi = call_target(c, call, ds[i], name, CT_CMETHOD, NULL);
    if (kmi < 0) continue;
    if ((TyKind)c->scopes[kmi].ret != r) return 0;
    if (method_ret_is_oint(&c->scopes[kmi])) any = 1;
  }
  return any;
}

/* `mark` (or NULL) is the slot's assigned mark (ivar_set_mark), set after
   the store. */
static void emit_attr_writer_converted(Compiler *c, int arg, TyKind ivt, int tmp,
                                       const char *name, const char *mark, Buf *b) {
  TyKind avk = store_value_kind(c, arg);
  /* A nil-valued argument has no C type for a temporary. Keep its
     effects, store the slot's nil, and answer nil as the writer
     does rather than reading the slot as an ordinary number. */
  if (avk == TY_NIL || avk == TY_VOID) {
    buf_printf(b, "_t%d->iv_%s = ", tmp, iv_c(name));
    emit_coerce(c, arg, ivt, CO_HOLD, "an attribute writer", b);
    buf_printf(b, "; %s%s0; })", mark ? mark : "", mark ? " " : "");
    return;
  }
  int tv = ++g_tmp;
  char tn[32]; snprintf(tn, sizeof tn, "_t%d", tv);
  emit_ctype(c, avk, b); buf_printf(b, " %s = ", tn); emit_expr(c, arg, b);
  buf_printf(b, "; _t%d->iv_%s = ", tmp, iv_c(name));
  emit_coerce_text(c, arg, avk, ivt, CO_HOLD, tn, "an attribute writer", b);
  buf_printf(b, "; %s%s%s; })", mark ? mark : "", mark ? " " : "", tn);
  return;
}

/* An Integer or Float field with a nil bit (a writer called with nil, by
   name or through send): the store keeps the bit in step, and the
   assignment's value is the field read back with its bit: boxed, the oint,
   or the field for a plain consumer (a discarded value must not raise
   on the nil it stored). Answers 0 for any other field. */
static int emit_attr_writer_nilbit(Compiler *c, int id, int cid, int iv, int tmp,
                                   const char *name, int arg, Buf *b) {
  if (iv < 0) return 0;
  TyKind t = c->classes[cid].ivar_types[iv];
  if (!oint_kind(t) || !ivar_has_nilbit(c, cid, iv)) return 0;
  char pfx[40]; snprintf(pfx, sizeof pfx, "_t%d->", tmp);
  buf_printf(b, "_t%d->iv_%s = ", tmp, iv_c(name));
  emit_ivar_value_nilbit(c, cid, iv, pfx, arg, b);
  char bt[320]; ivar_nilbit_test(c, cid, iv, pfx, bt, sizeof bt);
  char ov[700]; snprintf(ov, sizeof ov, "((%s) ? %s : %s(_t%d->iv_%s))", bt, oint_nil(t), oint_of(t), tmp, iv_c(name));
  buf_puts(b, "; ");
  if (repr_of(c, id).kind == RK_BOXED) buf_printf(b, "%s(%s)", oint_box(t), ov);
  else if (node_is_oint(c, id)) buf_puts(b, ov);
  else buf_printf(b, "_t%d->iv_%s", tmp, iv_c(name));   /* a plain consumer (or none): the field */
  buf_puts(b, "; })");
  return 1;
}

/* A user class method's call where the method answers its nil beside the
   value (method_ret_is_oint) and the consumer takes the plain value, or the
   other way: unwrapped (TypeError for nil) or lifted. w: the consumer takes
   the oint. */
static void cm_ret_open(const Scope *s, int w, Buf *b) {
  if (!oint_kind(s->ret)) return;
  int m = method_ret_is_oint(s);
  if (m && !w) buf_printf(b, "%s(", oint_arg(s->ret));
  else if (!m && w) buf_printf(b, "%s(", oint_of(s->ret));
}
static void cm_ret_close(const Scope *s, int w, Buf *b) {
  if (oint_kind(s->ret) && method_ret_is_oint(s) != (w != 0)) buf_puts(b, ")");
}

/* Does the run-time respond_to? (emit_respond_to_runtime_name) answer call
   id on a receiver of type rt? An override answers only for its own class's
   objects (and a boxed value, which dispatches); the builtin's own call
   (builtin_only: a super's, lowered) is answered whatever overrides it. */
int respond_to_runtime_reaches(Compiler *c, int id, TyKind rt) {
  return !any_class_defines(c, "respond_to?") || g_poly_builtin_arm || cplan_builtin_call(c, id) ||
         !(rt == TY_POLY ||
           (ty_is_object(rt) && call_target(c, -1, ty_object_class(rt), RESPOND_TO_NAME, CT_METHODS, NULL) >= 0));
}

/* One name of a root reopening for class k: into pub or priv when k's chain
   does not answer it, by the visibility the first root that holds it gives. */
static void object_reopen_responds_name(Compiler *c, int k, const char *nm, Buf *pub, Buf *priv) {
  if (k >= 0 && (call_answers(c, -1, k, nm, 0, NULL) || cplan_undefined(c, k, 0, nm))) return;
  int vis = root_reopen_method_vis(c, -1, k, nm);
  if (vis < 0 || name_is_synth_method(c, nm) || is_initialize_family(nm)) return;
  Buf *b = vis == SP_VIS_PUBLIC ? pub : priv;
  buf_puts(b, "\""); emit_c_escaped(b, nm); buf_puts(b, "\", ");
}

/* The instance methods of the program's Object, Kernel and BasicObject
   reopenings that class k's chain does not reach (the class table keeps
   them apart), into pub or priv by the visibility root_reopen_method_vis
   gives; k -1 for a value of no program class. Each name once (the first
   root that holds it asks the lookup, which answers by that root's).
   Readers and writers (attr_*) count as methods. */
typedef struct { Compiler *c; int k; Buf *pub, *priv; ReflNames *seen; } ObjReopen;
static void object_reopen_name(void *ud, const char *name) {
  const ObjReopen *o = ud;
  if (refl_note(o->seen, name, 0)) object_reopen_responds_name(o->c, o->k, name, o->pub, o->priv);
}
static void emit_object_reopen_responds(Compiler *c, int k, Buf *pub, Buf *priv) {
  static const int roots[] = { CORE_OBJECT, CORE_KERNEL, CORE_BASIC_OBJECT, -1 };
  ReflNames seen;
  memset(&seen, 0, sizeof seen);
  ObjReopen o = { c, k, pub, priv, &seen };
  for (int u = 0; roots[u] >= 0; u++) {
    int r = comp_core_class(c, roots[u]);
    if (r >= 0 && r != k) cplan_own_names(c, r, object_reopen_name, &o);
  }
  refl_free(&seen);
}

/* The names class k's chain answers, as the two lists a run-time
   respond_to? tests (`"a", "b", ` -- public, and the private ones that
   include_all adds), or the names every object has for k -1 (the Object
   reopening's). The call plan lists the candidates (cplan_chain_names) and
   answers each name's visibility and undef. */
typedef struct { Compiler *c; int k; Buf *pb, *vb; } RtrNames;
static void rtr_name(void *ud, const char *name) {
  const RtrNames *r = ud;
  emit_responds_name(r->c, r->k, name, r->pb, r->vb);
}
static void rtr_lists_build(Compiler *c, int k, Buf *pb, Buf *vb) {
  if (k < 0) { emit_object_reopen_responds(c, -1, pb, vb); return; }
  RtrNames rn = { c, k, pb, vb };
  cplan_chain_names(c, k, rtr_name, &rn);
  /* (an initialize the class made public, `public :initialize`, the plan's answer: the other names of the
     family are no list's, emit_responds_name) */
  if (cplan_obj_responds(c, k, INITIALIZE_NAME, -1) == 2) buf_printf(pb, "\"%s\", ", INITIALIZE_NAME);
  const char *const *imp[] = { enumerable_names, comparable_names, struct_names, struct_core_names };
  for (int l = 0; l < 4; l++)
    for (int i = 0; imp[l][i]; i++) {
      CplanPresence pr;
      cplan_table_presence(c, k, 0, imp[l][i], &pr);
      if (pr.implied) emit_responds_name(c, k, imp[l][i], pb, vb);
    }
  /* and the methods of a program's Object reopening the chain does not
     reach (the class table keeps Object apart), by Object's visibility */
  emit_object_reopen_responds(c, k, pb, vb);
}
/* Class k's lists (the plan keeps them from one emission to the next: the dynamic send's default-arm probes emit a
   respond_to? over and over, 39 emissions on an application, a billion chain lookups between them). An empty list is
   NULL. */
static const CplanRtrLists *rtr_lists(Compiler *c, int k) {
  CplanRtrLists *e = cplan_rtr_lists(c, k);
  if (e->built) return e;
  Buf pb, vb;
  memset(&pb, 0, sizeof pb);
  memset(&vb, 0, sizeof vb);
  rtr_lists_build(c, k, &pb, &vb);
  e->pub = pb.len ? pb.p : (free(pb.p), NULL);
  e->priv = vb.len ? vb.p : (free(vb.p), NULL);
  e->built = 1;
  return e;
}
/* The Object private names class k's undef_method takes away, asked once per class (cplan_undefined) */
static const CplanRtrLists *rtr_undef(Compiler *c, int k) {
  CplanRtrLists *e = cplan_rtr_lists(c, k);
  if (e->undef_built) return e;
  const char *const *op = object_private_method_names();
  int n = 0;
  while (op[n]) n++;
  if (n && !(e->undef_priv = calloc((size_t)n, sizeof *e->undef_priv))) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  for (int u = 0; u < n; u++)
    if (cplan_undefined(c, k, 0, op[u])) e->undef_priv[e->nundef_priv++] = op[u];
  e->undef_built = 1;
  return e;
}
/* The Object private names some root reopening holds or undefines (root_reopen_holds), asked once per program: the only
   ones a call's record ask (root_reopen_defines) can still change, in object_private_method_names' order */
static const CplanRtrLists *rtr_held(Compiler *c) {
  CplanRtrLists *e = cplan_rtr_lists(c, -1);
  if (e->held_built) return e;
  const char *const *op = object_private_method_names();
  int n = 0;
  while (op[n]) n++;
  if (n && !(e->held_priv = calloc((size_t)n, sizeof *e->held_priv))) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  for (int u = 0; u < n; u++)
    if (root_reopen_holds(c, op[u])) e->held_priv[e->nheld_priv++] = op[u];
  e->held_built = 1;
  return e;
}
/* The names a respond_to? at call id leaves out of the lists a run-time name tests (the shared lists hold every
   def of the program): a top-level def, or a method of an Object or Kernel reopening no class of the program
   defines itself, that the record proves has not run where the call runs, and no builtin answers (it would still).
   Only names with versions are asked. NULL, with *n 0, when none: the shared lists stand. */
static char **rtr_omitted(Compiler *c, int id, int *n) {
  char **v = NULL;
  int cap = 0, nc = 0;
  *n = 0;
  /* (cand is the plan's own array, held across the asks below: it is rebuilt only when the tables it was built from
     move, and an ask of the record moves none) */
  const CplanOmitCand *cand = cplan_omit_candidates(c, &nc);
  /* (the record answers only for a call that runs once where it stands) */
  if (!cplan_runs_once(c, id)) return NULL;
  for (int i = 0; i < nc; i++) {
    if (!cplan_omit_absent(c, id, &cand[i])) continue;
    if (*n == cap && !(v = realloc(v, sizeof *v * (size_t)(cap = cap ? cap * 2 : 8)))) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    if (!(v[(*n)++] = strdup(cand[i].name))) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  }
  return v;
}
static int respond_to_guard_class(Compiler *c, TyKind rt, int cls) {
  int str = comp_core_class(c, CORE_STRING);
  if (str < 0 || !is_descendant(c, cls, str)) return 0;
  if (rt == TY_STRING || rt == TY_STRBUF) return cls == str;
  return rt == TY_POLY || rt == TY_UNKNOWN ||
         (ty_is_object(rt) && is_descendant(c, cls, ty_object_class(rt)));
}
int respond_to_guard_reaches(Compiler *c, TyKind rt, const char *name) {
  if (!c->n_prepend_cells) return 0;
  for (int k = 0; k < c->nclasses; k++)
    if (respond_to_guard_class(c, rt, k) && cplan_guarded_presence(c, k, name, 0, NULL)) return 1;
  return 0;
}
typedef struct { Compiler *c; Buf *b; int cls, tmp, literal; } RespondGuard;
static void emit_respond_guard(void *ud, const char *name) {
  RespondGuard *g = ud;
  CplanCells cs;
  if (!cplan_guarded_presence(g->c, g->cls, name, 0, &cs)) return;
  buf_printf(g->b, "(_k%d == %d", g->tmp, g->cls);
  if (!g->literal) {
    buf_printf(g->b, " && !strcmp(_q%d, \"", g->tmp);
    emit_c_escaped(g->b, name);
    buf_puts(g->b, "\")");
  }
  buf_puts(g->b, ") ? ((");
  emit_guarded_presence(g->c, &cs, g->b);
  buf_printf(g->b, " & (_a%d ? 7 : 1)) != 0) : ", g->tmp);
}
/* ...a name of a class's chain whose versions the plan's cells answer (cplan_respond_runtime_cells), as the
   literal respond_to? of it there answers: `(_k == class && name == _q) ? answer : `, ahead of the lists below,
   which hold every def of the program */
typedef struct { Buf *b; int tmp, ia; } RespondCells;   /* ia: its include_all, 0 absent or false, 1 true, 2 the run's */
static void emit_respond_cells(Compiler *c, int id, const char *name, int cls, void *ud) {
  RespondCells *g = ud;
  CplanCells pub, all;
  if ((g->ia != 1 && (!cplan_respond_runtime_cells(c, id, cls, name, 0, &pub) || !emit_cells_answer(c, &pub, NULL))) ||
      (g->ia != 0 && (!cplan_respond_runtime_cells(c, id, cls, name, 1, &all) || !emit_cells_answer(c, &all, NULL)))) return;
  buf_printf(g->b, "(_k%d == %d && !strcmp(_q%d, \"", g->tmp, cls, g->tmp);
  emit_c_escaped(g->b, name);
  buf_puts(g->b, "\")) ? ");
  if (g->ia == 2) buf_printf(g->b, "(_a%d ? ", g->tmp);
  if (g->ia != 0) emit_cells_answer(c, &all, g->b);
  if (g->ia == 2) buf_puts(g->b, " : ");
  if (g->ia != 1) emit_cells_answer(c, &pub, g->b);
  if (g->ia == 2) buf_puts(g->b, ")");
  buf_puts(g->b, " : ");
}
/* respond_to? asked at run time, by the name's string: each class's own
   methods by the value's class, then what every object has. */
static void emit_respond_to_runtime_name(Compiler *c, int id, Buf *b, int recv, int argc, const int *argv,
                                         const char *literal) {
  const NodeTable *nt = c->nt;
  int tv = ++g_tmp;
  Buf guarded = {0};
  if (c->n_prepend_cells) {
    TyKind rt = repr_of(c, recv).as_ty;
    for (int k = 0; k < c->nclasses; k++) {
      if (!respond_to_guard_class(c, rt, k)) continue;
      RespondGuard guard = { c, &guarded, k, tv, literal != NULL };
      if (literal) emit_respond_guard(&guard, literal);
      else cplan_chain_names(c, k, emit_respond_guard, &guard);
    }
  }
  /* (the plan answers for each class and name whether the reader reads its cells: cplan_respond_runtime_each) */
  if (!literal) {
    NodeKind iak = argc >= 2 ? nt_kind(nt, argv[1]) : NK_FalseNode;
    RespondCells cells = { &guarded, tv, iak == NK_TrueNode ? 1 : iak == NK_FalseNode || iak == NK_NilNode ? 0 : 2 };
    cplan_respond_runtime_each(c, id, emit_respond_cells, &cells);
  }
  /* boxed when the call is typed so (an IO's is, see the fold above) */
  int boxed = repr_of(c, id).kind == RK_BOXED;
  if (boxed) buf_puts(b, "sp_box_bool(");
  buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_boxed(c, recv, b);
  int nom = 0;
  char **om = rtr_omitted(c, id, &nom);
  if (guarded.p) {
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_RbVal _m%d = ", tv, tv);
    emit_boxed(c, argv[0], b);
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_m%d); sp_bool _a%d = ", tv, tv);
    if (argc >= 2) emit_cond(c, argv[1], b); else buf_puts(b, "0");
    buf_printf(b, "; const char *_q%d = sp_poly_to_name(_m%d); const char *_n%d = ", tv, tv, tv);
  } else {
    if (nom) buf_printf(b, "; const char *_n%d = ({ const char *_q%d = sp_poly_to_name(", tv, tv);
    else buf_printf(b, "; const char *_n%d = sp_poly_to_name(", tv);
    emit_boxed(c, argv[0], b);
  }
  if (nom) {
    buf_printf(b, guarded.p ? "sp_str_in_list(_q%d, (const char *const[]){" : "); sp_str_in_list(_q%d, (const char *const[]){", tv);
    for (int i = 0; i < nom; i++) { buf_puts(b, "\""); emit_c_escaped(b, om[i]); buf_puts(b, "\", "); }
    buf_printf(b, guarded.p ? "NULL}) ? \"\" : _q%d" : "NULL}) ? \"\" : _q%d; })", tv);
  }
  else if (guarded.p) buf_printf(b, "_q%d", tv);
  else buf_puts(b, ")");
  for (int i = 0; i < nom; i++) free(om[i]);
  free(om);
  if (!guarded.p) {
    buf_printf(b, "; sp_bool _a%d = ", tv);
    if (argc >= 2) emit_cond(c, argv[1], b); else buf_puts(b, "0");
  }
  /* the value's class as the poly dispatch keys it: a boxed builtin a
     reopening extended (a Time is an OBJ box naming SP_BUILTIN_TIME, a
     String the string tag) maps to the reopening's entry, where the
     plain cls_id never matched it */
  buf_printf(b, "; sp_int _k%d = ", tv);
  emit_poly_dispatch_key(c, tv, 1, 1, 0, b);
  buf_puts(b, "; ");
  if (guarded.p) {
    buf_puts(b, guarded.p);
    free(guarded.p);
  }
  /* each class's names as one list, by a switch over the class: an ||
     chain of every name nests as deep as it is long, which overflows
     clang's stack at a few thousand */
  buf_printf(b, "((({ sp_bool _r%d = 0; switch (_k%d) {", tv, tv);
  for (int k = 0; k < c->nclasses; k++) {
    if (comp_class_is_module(c, &c->classes[k])) continue;
    const CplanRtrLists *rl = rtr_lists(c, k);
    const char *pub = rl->pub, *priv = rl->priv;
    /* a class with no names answers none (its undef took them): the
       default arm below is a builtin value's */
    if (!pub && !priv) buf_printf(b, " case %d: break;", k);
    if (pub || priv) {
      buf_printf(b, " case %d: _r%d = ", k, tv);
      if (pub) buf_printf(b, "sp_str_in_list(_n%d, (const char *const[]){%sNULL}) || ", tv, pub);
      if (priv) buf_printf(b, "(_a%d && sp_str_in_list(_n%d, (const char *const[]){%sNULL})) || ", tv, tv, priv);
      buf_puts(b, "0; break;");
    }
  }
  /* a builtin value, or an object of a class with no names of its own,
     answers the Object reopening's methods */
  {
    const CplanRtrLists *rl = rtr_lists(c, -1);
    const char *pub = rl->pub, *priv = rl->priv;
    if (pub || priv) {
      buf_printf(b, " default: _r%d = ", tv);
      if (pub) buf_printf(b, "sp_str_in_list(_n%d, (const char *const[]){%sNULL}) || ", tv, pub);
      if (priv) buf_printf(b, "(_a%d && sp_str_in_list(_n%d, (const char *const[]){%sNULL})) || ", tv, tv, priv);
      buf_puts(b, "0; break;");
    }
  }
  buf_printf(b, " } _r%d; }) || ", tv);
  /* to include_all, Object's private methods (exit, puts) too, but not on
     a BasicObject one, one whose class undefines the name, or a class value
     (whose singleton may undefine it); a name an Object reopening defines
     or undefines is left to the arms above */
  const char *const *priv = object_private_method_names();
  buf_printf(b, "0)) || (_a%d && (!strcmp(_n%d, \"initialize\") || (_t%d.tag != SP_TAG_CLASS && sp_str_in_list(_n%d, (const char *const[]){", tv, tv, tv, tv);
  const CplanRtrLists *held = rtr_held(c);
  for (int u = 0, h = 0; priv[u]; u++) {
    /* (a name no root holds is no root's to define: the record is asked only for the held ones) */
    int hold = h < held->nheld_priv && held->held_priv[h] == priv[u];
    if (hold) h++;
    if (hold && root_reopen_defines(c, id, priv[u])) continue;
    buf_puts(b, "\"");
    emit_c_escaped(b, priv[u]);
    buf_puts(b, "\", ");
  }
  buf_puts(b, "NULL})");
  for (int k = 0; k < c->nclasses; k++) {
    if (class_is_blank_slate(c, k)) { buf_printf(b, " && _k%d != %d", tv, k); continue; }
    const CplanRtrLists *rl = rtr_undef(c, k);
    for (int u = 0; u < rl->nundef_priv; u++) {
      buf_printf(b, " && !(_k%d == %d && !strcmp(_n%d, \"", tv, k, tv);
      emit_c_escaped(b, rl->undef_priv[u]);
      buf_puts(b, "\"))");
    }
  }
  buf_puts(b, ")");
  buf_printf(b, " || sp_str_in_list(_n%d, (const char *const[]){", tv);
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *ts = &c->scopes[s];
    if (ts->name && ts->def_node >= 0 && ts->class_id < 0 && !ts->is_cmethod && !ts->is_proc_form &&
        !name_is_synth_method(c, ts->name) && !comp_scope_is_private_helper(c, s)) {
      buf_puts(b, "\"");
      emit_c_escaped(b, ts->name);
      buf_puts(b, "\", ");
    }
  }
  buf_puts(b, "NULL})");
  buf_printf(b, ")) || sp_poly_responds_builtin(_t%d, _n%d)", tv, tv);
  /* a class value: Class's surface, a `class Class` reopening's methods
     and its own class methods */
  class_value_responds_runtime(tv, b);
  /* a boxed IO: the methods IO reopenings add, by the handle's kind */
  for (int s2 = 0; s2 < c->nscopes; s2++) {
    Scope *ms = &c->scopes[s2];
    if (!ms->name || ms->is_cmethod || ms->is_proc_form || ms->class_id < 0) continue;
    if (!io_family_class(c, ms->class_id)) continue;
    int dup = 0;
    for (int s3 = 0; s3 < s2 && !dup; s3++)
      dup = c->scopes[s3].name && !c->scopes[s3].is_cmethod && c->scopes[s3].class_id >= 0 &&
            io_family_class(c, c->scopes[s3].class_id) && sp_streq(c->scopes[s3].name, ms->name);
    if (dup) continue;
    /* a private one too when the second argument is true (_a) */
    Buf ab;
    memset(&ab, 0, sizeof ab);
    emit_io_pick(c, -1, tv, ms->name, 0, &ab);
    int pt = ++g_tmp;
    char pn[24]; snprintf(pn, sizeof pn, "_p%d", pt);
    buf_printf(b, " || (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_IO && !strcmp(_n%d, \"", tv, tv, tv);
    emit_c_escaped(b, ms->name);
    buf_printf(b, "\") && ({ int %s = %s; %s != 0x7fffffff && (_a%d || ", pn, ab.p, pn, tv);
    emit_io_pick_public(c, -1, ms->name, pn, b);
    buf_puts(b, "); }))");
    free(ab.p);
  }
  buf_puts(b, "; })");
  if (boxed) buf_puts(b, ")");
}
/* A method_defined? whose name and class are both literals (`String.
   method_defined?(:upcase)`): answered at compile time for a class of the
   program and refused for any other, never through the run-time table
   (emit_refl_method_defined), which is written only when some call needs it. */
static int refl_md_literal_call(const NodeTable *nt, int recv, int arg) {
  NodeKind ak = nt_kind(nt, arg);
  NodeKind rk = nt_kind(nt, recv);
  return (ak == NK_SymbolNode || ak == NK_StringNode) &&
         (rk == NK_ConstantReadNode || rk == NK_ConstantPathNode);
}


/* CRuby's own instance methods of each core class and module with their
   visibility, the ones it undefines (CORE_VIS_UNDEF: Complex#floor, which
   CRuby's lookup stops at with no method), and its ancestors
   (core_class_methods.inc, written by tools/gen_method_names.rb) */
enum { CORE_VIS_UNDEF = 8 };
#define CCM(k, m, v) { k, m, v },
#define CCU(k, m) { k, m, CORE_VIS_UNDEF },
#define CCA(k, a)
static const struct { const char *cls, *m; int vis; } core_cls_methods[] = {
#include "core_class_methods.inc"
  { NULL, NULL, 0 }
};
#undef CCM
#undef CCU
#undef CCA
#define CCM(k, m, v)
#define CCU(k, m)
#define CCA(k, a) { k, a },
static const struct { const char *cls, *anc; } core_cls_ancestors[] = {
#include "core_class_methods.inc"
  { NULL, NULL }
};
#undef CCM
#undef CCU
#undef CCA

/* (the method's name is compared ahead of the class's: a few entries share it, and the table is long) */
static int core_own_vis(const char *cls, size_t cl, const char *m, const char **owner) {
  for (int i = 0; core_cls_methods[i].cls; i++)
    if (core_cls_methods[i].m[0] == m[0] && sp_streq(core_cls_methods[i].m, m) &&
        !strncmp(core_cls_methods[i].cls, cls, cl) && !core_cls_methods[i].cls[cl]) {
      if (owner && core_cls_methods[i].vis != CORE_VIS_UNDEF) *owner = core_cls_methods[i].cls;
      return core_cls_methods[i].vis;
    }
  return 0;
}

/* CRuby's ancestors of core class or module `cls`, nearest first and
   separated by spaces, or NULL where the table does not hold it */
const char *core_class_ancestors(const char *cls) {
  for (int i = 0; cls && core_cls_ancestors[i].cls; i++)
    if (sp_streq(core_cls_ancestors[i].cls, cls)) return core_cls_ancestors[i].anc;
  return NULL;
}

/* The ancestor at p in a core_class_ancestors list: its length in *len, and
   the next one, NULL after the last (core_method_vis, cu_name_absent) */
const char *core_ancestor_step(const char *p, size_t *len) {
  const char *e = strchr(p, ' ');
  *len = e ? (size_t)(e - p) : strlen(p);
  return e ? e + 1 : NULL;
}

/* Calls f(ud, m, vis) for each instance method core class or module `cls`
   (its first `cl` bytes) defines itself, in the table's order */
void core_own_methods_each(const char *cls, size_t cl, void (*f)(void *, const char *, int), void *ud) {
  for (int i = 0; core_cls_methods[i].cls; i++)
    if (strlen(core_cls_methods[i].cls) == cl && !strncmp(core_cls_methods[i].cls, cls, cl) &&
        core_cls_methods[i].vis != CORE_VIS_UNDEF)
      f(ud, core_cls_methods[i].m, core_cls_methods[i].vis);
}

/* Is `m` an instance method, of any visibility, of some core class or
   module in CRuby? */
int core_method_name_any(const char *m) {
  for (int i = 0; m && core_cls_methods[i].cls; i++)
    if (sp_streq(core_cls_methods[i].m, m) && core_cls_methods[i].vis != CORE_VIS_UNDEF) return 1;
  return 0;
}

/* The visibility (1 public, 2 protected, 4 private) of instance method `m`
   of core class or module `cls` in CRuby, through its ancestors with
   `inherit` (only those above `cls` with 2, where its `super` looks); 0
   where it has none (an ancestor that undefines it ends the lookup there),
   -1 where the table does not hold `cls`. `owner`, when given, is set to
   the class or module that defines it. */
int core_method_vis(const char *cls, const char *m, int inherit, const char **owner) {
  const char *anc = NULL;
  for (int i = 0; cls && !anc && core_cls_ancestors[i].cls; i++)
    if (sp_streq(core_cls_ancestors[i].cls, cls)) anc = core_cls_ancestors[i].anc;
  if (!anc) return -1;
  if (!inherit) {
    int v = core_own_vis(cls, strlen(cls), m, owner);
    return v == CORE_VIS_UNDEF ? 0 : v;
  }
  size_t l;
  for (const char *p = *anc ? anc : NULL, *nx; p; p = nx) {
    nx = core_ancestor_step(p, &l);
    int v = inherit == 2 && p == anc ? 0 : core_own_vis(p, l, m, owner);
    if (v) return v == CORE_VIS_UNDEF ? 0 : v;
  }
  return 0;
}

/* The SP_VIS_* of a core_method_vis bit (1 public, 2 protected, 4
   private); -1 for none (0 or -1) */
int core_vis_of_bit(int bit) {
  return bit == 4 ? SP_VIS_PRIVATE : bit == 2 ? SP_VIS_PROTECTED : bit == 1 ? SP_VIS_PUBLIC : -1;
}
/* ...and core_method_vis's bit of SP_VIS_* vis; -1 for none */
int core_bit_of_vis(int vis) {
  return vis == SP_VIS_PRIVATE ? 4 : vis == SP_VIS_PROTECTED ? 2 : vis == SP_VIS_PUBLIC ? 1 : -1;
}

int core_method_undefined(const char *cls, const char *m) {
  return cls && m && core_own_vis(cls, strlen(cls), m, NULL) == CORE_VIS_UNDEF;
}

/* `private :m` and its kin on class k: the visibility bit it gives m, or 0 */
static int refl_explicit_vis(const ClassInfo *k, const char *m) {
  for (int i = 0; i < k->nvis; i++)
    if (sp_streq(k->vis_names[i], m))
      return k->vis_kinds[i] == SP_VIS_PRIVATE ? 4 : k->vis_kinds[i] == SP_VIS_PROTECTED ? 2 : 1;
  return 0;
}

/* m's visibility from the builtin modules class or module k is or includes,
   as core_method_vis answers. For what k's own super reaches (`above`), past
   k's own builtin method, and with no visibility the program gives its own
   methods, which emit_super's lookup answers for. */
static int refl_builtin_vis_in(Compiler *c, int k, const char *m, int depth, int above, int own, const char **owner) {
  const ClassInfo *ki = &c->classes[k];
  int v = own ? refl_explicit_vis(ki, m) : 0;
  if (v) return v;
  if (ki->is_builtin_const && ki->enclosing_class < 0 && (v = core_method_vis(ki->name, m, above ? 2 : 1, owner)) != 0)
    return v;
  for (int j = 0; j < ki->nincluded_mods && depth < 16; j++)
    if ((v = refl_builtin_vis_in(c, ki->included_mods[j], m, depth + 1, 0, own, owner)) != 0) return v;
  for (int j = 0; j < ki->nincluded_mod_names; j++)
    if ((v = core_method_vis(ki->included_mod_names[j], m, 1, owner)) != 0) return v;
  return 0;
}

/* refl_builtin_vis's walk of ci's chain, with the visibilities the program
   gives its classes' methods (own) or without */
static int refl_builtin_vis_walk(Compiler *c, int ci, const char *m, int inherit, int own, const char **owner) {
  for (int k = ci; k >= 0; k = c->classes[k].parent) {
    int v = refl_builtin_vis_in(c, k, m, 0, inherit == 2 && k == ci, own, owner);
    if (v) return v;
  }
  const char *sup = refl_builtin_root(c, ci);
  return !sup ? 0 : !*sup ? -1 : core_method_vis(sup, m, 1, owner);
}

/* See codegen_call_arms.h. */
const char *refl_builtin_root(Compiler *c, int ci) {
  int root = ci;
  for (int k = ci; k >= 0; k = c->classes[k].parent) root = k;
  const ClassInfo *ri = &c->classes[root];
  if ((ri->is_builtin_const && ri->enclosing_class < 0) || comp_class_is_module(c, (ClassInfo *)ri)) return NULL;
  if (ri->is_struct) return ri->is_data ? "Data" : "Struct";
  int sc = class_def_super(c->nt, ri->def_node);
  const char *exc = sc >= 0 ? superclass_builtin_exc_name(c, c->nt, sc) : NULL;
  NodeKind sk = sc >= 0 ? nt_kind(c->nt, sc) : NK_NilNode;
  if (exc) return exc;
  if (sk == NK_ConstantReadNode || sk == NK_ConstantPathNode) return nt_str(c->nt, sc, "name");
  return sc >= 0 ? "" : "Object";
}

/* The visibility CRuby gives instance method m of class ci where the
   program defines none: from a builtin class it reopens, the builtin modules
   its chain includes, and the builtin class at the root of the chain (Object
   unless it names another). With `inherit` 2, what a super in ci's own m
   reaches there, past a reopened builtin's own method. 0 for none; -1 where
   one of those is not in core_class_methods.inc. `owner`, when given, is
   set to the builtin class or module that defines the method. `own` 0 asks
   CRuby's rows alone: the visibilities the program's defs and words gave its
   classes do not count. */
int refl_builtin_vis(Compiler *c, int ci, const char *m, int inherit, int own, const char **owner) {
  const ClassInfo *ki = &c->classes[ci];
  if (!inherit) {
    int v = own ? refl_explicit_vis(ki, m) : 0;
    return v ? v : ki->is_builtin_const && ki->enclosing_class < 0 ? core_method_vis(ki->name, m, 0, owner) : 0;
  }
  if (owner) *owner = NULL;
  int v = refl_builtin_vis_walk(c, ci, m, inherit, own && inherit != 2, owner);
  /* a visibility the program gives a builtin method it inherits (`public
     :global_variables`) leaves the method the builtin's: its owner is the
     one the walk past the program's visibilities finds */
  if (v > 0 && owner && !*owner && inherit != 2) refl_builtin_vis_walk(c, ci, m, inherit, 0, owner);
  return v;
}

/* Whether RECV is an object of a class whose chain defines NAME itself: its
   const_get is that method, not Module's. */
static int obj_defines_own(Compiler *c, int id, int recv, const char *name) {
  TyKind t = repr_of(c, recv).as_ty;
  return ty_is_object(t) && call_target(c, id, ty_object_class(t), name, 0, NULL) >= 0;
}

/* The builtin classes whose values reach `qm` through the program's
   reopening k of a builtin module or class (Comparable, Numeric,
   Enumerable) into `out` (NULL-ended, at most 8): those for which k is
   the first of the value's class, Numeric and the module that defines
   or undefines qm. 0 when k is no such reopening. */
const int *comp_parent_map(Compiler *c);
/* Has the def of qm in class or module k run where call id runs, as the
   load record places it? A call in a method body runs once that method's
   def has run, so the def's own place stands for it. 0 where the record
   cannot place either. */
int builtin_ancestor_def_ran(Compiler *c, int id, int k, const char *qm) {
  LoadPoint up = elab_point_of(c, id);
  if (up.region < 0) {
    const int *par = comp_parent_map(c);
    int d = id;
    while (d >= 0 && nt_kind(c->nt, d) != NK_DefNode) d = par[d];
    if (d < 0) return 0;
    up = elab_point_of(c, d);
    if (up.region < 0) return 0;
  }
  return elab_method_at(c, k, qm, 0, up, NULL) == ELAB_YES;
}
/* Does class or module k's chain hold an attr reader or writer of qm? */
int builtin_ancestor_accessor(Compiler *c, int k, const char *qm) {
  char wbase[256]; wbase[0] = '\0';
  int is_wr = setter_base_name(qm, wbase, sizeof wbase);
  return call_attr_target(c, -1, k, qm, CT_ATTR, NULL) || (is_wr && call_attr_target(c, -1, k, wbase, CT_ATTR | CT_WRITER, NULL));
}
static int builtin_ancestor_holders(Compiler *c, int k, const char *qm, const char **out) {
  static const struct { const char *cls, *mid, *mod; } rows[] = {
    { "Integer", "Numeric", "Comparable" }, { "Float", "Numeric", "Comparable" },
    { "Rational", "Numeric", "Comparable" }, { "Complex", "Numeric", "Comparable" },
    { "String", NULL, "Comparable" }, { "Symbol", NULL, "Comparable" }, { "Time", NULL, "Comparable" },
    { "Array", NULL, "Enumerable" }, { "Hash", NULL, "Enumerable" }, { "Range", NULL, "Enumerable" },
    { "Set", NULL, "Enumerable" }, { "Enumerator", NULL, "Enumerable" },
    { "Enumerator::Chain", "Enumerator", "Enumerable" }, { "Enumerator::Product", "Enumerator", "Enumerable" } };
  const char *kn = c->classes[k].name;
  int n = 0;
  if (!kn || !c->classes[k].is_builtin_const || c->classes[k].enclosing_class >= 0) return 0;
  if (!sp_streq(kn, "Comparable") && !sp_streq(kn, "Numeric") && !sp_streq(kn, "Enumerable")) return 0;
  char wbase[256]; wbase[0] = '\0';
  int is_wr = setter_base_name(qm, wbase, sizeof wbase);
  for (unsigned r = 0; r < sizeof rows / sizeof *rows; r++) {
    const char *chain[3] = { rows[r].cls, rows[r].mid, rows[r].mod };
    /* (a builtin method of the class or a builtin ancestor answers first,
       as does an undef in the class: Rational#numerator, Complex#round) */
    if (core_method_vis(rows[r].cls, qm, 1, NULL) > 0 || core_method_undefined(rows[r].cls, qm)) continue;
    for (int i = 0; i < 3; i++) {
      if (!chain[i]) continue;
      int a = comp_class_index(c, chain[i]);
      if (a < 0) continue;
      /* (a `private :m` in a nearer class decides there too) */
      if (cplan_undefined(c, a, 0, qm) || call_target(c, -1, a, qm, CT_OWN, NULL) >= 0 ||
          call_target(c, -1, a, qm, CT_METHODS, NULL) >= 0 || call_attr_target(c, -1, a, qm, CT_ATTR, NULL) ||
          (is_wr && call_attr_target(c, -1, a, wbase, CT_ATTR | CT_WRITER, NULL)) || (a != k && refl_explicit_vis(&c->classes[a], qm))) {
        if (a == k && n < 8) out[n++] = rows[r].cls;
        break;
      }
    }
  }
  out[n] = NULL;
  return 1;
}

/* Only the builtin-only fallback calls this: user methods and reflection
   overrides have already selected their own paths. The core method inventory
   proves absence, including inherited methods. Tags with no single core
   surface (objects and class values) keep the runtime lookup. A Boolean tag
   is absent only when both of its classes lack the name. */
static int emit_boxed_responds_builtin_absent(Compiler *c, int recv, const char *name, Buf *b) {
  static const struct { const char *core, *other, *mask; } kinds[] = {
    { "Integer", NULL, "(UINT32_C(1) << SP_TAG_INT) | (UINT32_C(1) << SP_TAG_BIGINT)" },
    { "Float", NULL, "(UINT32_C(1) << SP_TAG_FLT)" },
    { "Symbol", NULL, "(UINT32_C(1) << SP_TAG_SYM)" },
    { "NilClass", NULL, "(UINT32_C(1) << SP_TAG_NIL)" },
    { "TrueClass", "FalseClass", "(UINT32_C(1) << SP_TAG_BOOL)" }
  };
  unsigned absent = 0;
  for (unsigned i = 0; i < sizeof kinds / sizeof *kinds; i++)
    if (core_method_vis(kinds[i].core, name, 1, NULL) == 0 &&
        (!kinds[i].other || core_method_vis(kinds[i].other, name, 1, NULL) == 0))
      absent |= 1u << i;
  if (!absent) return 0;
  int tv = ++g_tmp;
  buf_printf(b, "({ sp_RbVal _t%d = ", tv);
  emit_boxed(c, recv, b);
  /* A future tag outside the mask's width must fall back, not shift by an
     invalid count. Current tags all fit, including the separate Bigint tag. */
  buf_printf(b, "; ((unsigned)_t%d.tag >= 32u || !((", tv);
  int first = 1;
  for (unsigned i = 0; i < sizeof kinds / sizeof *kinds; i++) {
    if (!(absent & (1u << i))) continue;
    buf_printf(b, "%s%s", first ? "" : " | ", kinds[i].mask);
    first = 0;
  }
  buf_printf(b, ") & (UINT32_C(1) << _t%d.tag))) && sp_poly_responds_builtin(_t%d, \"", tv, tv);
  emit_c_escaped(b, name);
  buf_puts(b, "\"); })");
  return 1;
}

/* respond_to?, method_defined? and its kin, const_set / const_get / const_defined? */
/* The visibility of qm's method on the first of Object (a top-level def
   is a private Object method until a word makes it public, as the root
   lookup has it at call id), Kernel and BasicObject that defines it;
   -1 when an undef on Object hides it */
static int root_method_vis(Compiler *c, int id, const char *qm) {
  static const int roots[] = { CORE_OBJECT, CORE_KERNEL, CORE_BASIC_OBJECT, -1 };
  char wbase[256];
  int is_wr = setter_base_name(qm, wbase, sizeof wbase);
  for (int i = 0; roots[i] >= 0; i++) {
    int k = comp_core_class(c, roots[i]);
    /* (-1: an undef on Object hides the lower roots' method) */
    if (k >= 0 && roots[i] == CORE_OBJECT && cplan_undefined(c, k, 0, qm)) return -1;
    if (k >= 0 && (call_target(c, -1, k, qm, CT_OWN, NULL) >= 0 || call_attr_target(c, -1, k, qm, CT_ATTR, NULL) ||
                   (is_wr && call_attr_target(c, -1, k, wbase, CT_ATTR | CT_WRITER, NULL))))
      return cplan_method_vis(c, -1, k, qm, 0, NULL);
    if (roots[i] == CORE_OBJECT && call_target(c, -1, -1, qm, CT_TOP, NULL) >= 0) {
      int tv = cplan_top_def_vis(c, id, qm);
      return tv >= 0 ? tv : SP_VIS_PRIVATE;
    }
  }
  return SP_VIS_PUBLIC;
}
/* `v.respond_to?(:m, flag)` on a builtin value, where the flag is known
   only at run time and it alone decides (a private method of an Object
   reopening): the answer to each flag, picked by the flag, which is read
   after the receiver. A nil the slot may hold (a nullable Integer or Float,
   a pointer that may be NULL) answers its own surface. 0 when an answer
   turns on more than the flag. */
/* Is qm a name only the program's Object, Kernel or BasicObject defines,
   with no class or module of its own defining or undefining it and no
   respond_to_missing? anywhere? Then a builtin value's answer to each flag
   is Object's visibility, which respond_to_static_answer reads. Not when
   the program can hold a method the table does not show (an alias, a
   visibility word with a name, define_method). */
/* Does a class or module other than Object, Kernel or BasicObject (or a
   call outside any class body) name qm to a visibility word, an alias or
   define_method? (`class Integer; public :op; end` gives Integer a
   public op the class table does not list) */
static int qm_named_off_root(Compiler *c, const char *qm) {
  const NodeTable *nt = c->nt;
  static const char *const W[] = { "public", "private", "protected", "module_function",
    "alias_method", "define_method", "public_class_method", "private_class_method", NULL };
  int n = 0;
  const int *ids = nt_nodes_of_kind(nt, NK_AliasMethodNode, &n);
  for (int i = 0; i < n; i++) {
    int nn = nt_ref(nt, ids[i], "new_name");
    const char *an = nn >= 0 ? nt_str(nt, nn, "value") : NULL;
    if (!an || sp_streq(an, qm)) return 1;
  }
  ids = nt_nodes_of_kind(nt, NK_CallNode, &n);
  for (int i = 0; i < n; i++) {
    const char *nm = nt_str(nt, ids[i], "name");
    int w = 0;
    for (int k = 0; nm && W[k]; k++) if (sp_streq(nm, W[k])) { w = 1; break; }
    if (!w) continue;
    int a = nt_ref(nt, ids[i], "arguments"), ac = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
    int names = 0;
    for (int j = 0; j < ac; j++) {
      NodeKind k = nt_kind(nt, av[j]);
      const char *v = k == NK_SymbolNode ? nt_str(nt, av[j], "value") : NULL;
      if (k == NK_DefNode) continue;
      if (!v || sp_streq(v, qm)) names = 1;
    }
    if (!names) continue;
    int cb = ids[i] < nt->count && c->node_cbody ? c->node_cbody[ids[i]] : -1;
    if (cb < 0 || !c->classes[cb].name || !is_object_root(c->classes[cb].name)) return 1;
  }
  return 0;
}
static int flag_split_root_only(Compiler *c, const char *qm) {
  if (qm_named_off_root(c, qm)) return 0;
  if (!root_reopen_defines(c, -1, qm) || any_class_defines(c, "respond_to_missing?") ||
      program_defines_unseen(c))
    return 0;
  for (int k = 0; k < c->nclasses; k++) {
    if (name_list_has(c->classes[k].undefs, c->classes[k].nundefs, qm)) return 0;
    if (c->classes[k].name && is_object_root(c->classes[k].name)) continue;
    if (call_target(c, -1, k, qm, CT_OWN, NULL) >= 0 || comp_is_reader(&c->classes[k], qm)) return 0;
  }
  return 1;
}
/* the answer nil gives in a nil-able slot's nil arm: `_ia<ia>` the
   run-time include_all, 0 for none */
static void emit_nil_side_answer(Compiler *c, int id, const char *qm, int argc, const int *argv, int ia, Buf *b) {
  int nil_prog, nil_too = nil_responds_static(c, id, qm, argc, argv, &nil_prog);
  if (ia && nil_too == 2) buf_printf(b, "_ia%d", ia);
  else if (nil_prog) buf_printf(b, "%d", nil_too);
  else {
    buf_puts(b, "sp_poly_responds_builtin(sp_box_nil(), ");
    emit_str_literal(b, qm);
    buf_puts(b, ")");
  }
}
static int emit_respond_to_flag_split(Compiler *c, int id, int recv, TyKind rt, const char *qm,
                                      int argc, const int *argv, Buf *b) {
  const NodeTable *nt = c->nt;
  if (argc != 2 || recv < 0) return 0;
  NodeKind fk = nt_kind(nt, argv[1]);
  if (fk == NK_TrueNode || fk == NK_FalseNode) return 0;
  if (ty_is_object(rt) || rt == TY_CLASS || rt == TY_POLY || rt == TY_UNKNOWN || rt == TY_VOID ||
      !flag_split_root_only(c, qm))
    return 0;
  int s_nil = g_rto_nil_obj, s_cls = g_rto_by_cls, s_exc = g_rto_exc;
  int an[2], ok = 1;
  for (int ia = 0; ia < 2; ia++) {
    g_rto_force_ia = ia;
    an[ia] = respond_to_static_answer(c, id, recv, rt, qm, argc, argv);
    if (an[ia] < 0 || g_rto_nil_obj || g_rto_by_cls >= 0 || g_rto_exc) ok = 0;
  }
  g_rto_force_ia = -1;
  g_rto_nil_obj = s_nil; g_rto_by_cls = s_cls; g_rto_exc = s_exc;
  if (!ok) return 0;
  int num = (rt == TY_INT || rt == TY_FLOAT) && call_returns_nullable_int(c, recv), str = 0;
  if (!num) {
    Repr rr = repr_of(c, recv);
    /* (a pointer whose NULL is its nil; any other nil form is left alone) */
    if (rr.may_nil && (rr.nil_scalar || (rr.kind != RK_PTR && rr.kind != RK_STRBUF))) return 0;
    str = rr.may_nil;
  }
  int t = ++g_tmp, boxed = repr_of(c, id).kind == RK_BOXED;
  if (boxed) buf_puts(b, "sp_box_bool(");
  buf_puts(b, "({ ");
  char ref[32];
  if (num) emit_sentinel_bind(c, rt, recv, ref, sizeof ref, b);
  else if (str) {
    buf_printf(b, "const void *_t%d = (const void *)(", t);
    emit_expr(c, recv, b);
    buf_puts(b, "); ");
    snprintf(ref, sizeof ref, "_t%d", t);
  } else {
    buf_puts(b, "(void)(");
    emit_expr_for_effect(c, recv, b);
    buf_puts(b, "); ");
  }
  buf_printf(b, "int _ia%d = ", t);
  emit_cond(c, argv[1], b);
  buf_puts(b, "; ");
  if (num || str) {
    if (num) emit_slot_truthy(rt, ref, b);
    else buf_printf(b, "%s != NULL", ref);
    buf_printf(b, " ? (_ia%d ? %d : %d) : ", t, an[1], an[0]);
    emit_nil_side_answer(c, id, qm, argc, argv, t, b);
  } else buf_printf(b, "(_ia%d ? %d : %d)", t, an[1], an[0]);
  buf_puts(b, "; })");
  if (boxed) buf_puts(b, ")");
  return 1;
}
/* The class value self is in method scope s of a class (a class method's: the receiving class, which one that takes it
   holds as `_sp_cls`, else its own class), as C text, in buf; NULL for a scope that has no class */
static const char *scope_self_cls_text(Compiler *c, const Scope *s, char *buf, size_t size) {
  if (s->is_cmethod && cmethod_takes_self_cls(c, s)) return cmethod_self_cls(c, (Scope *)s);
  if (s->class_id < 0) return NULL;
  snprintf(buf, size, "((sp_Class){%d})", s->class_id);
  return buf;
}
/* `B.const_defined?(:N)` with N a constant of builtin B that the compiler
   reads (Process::WNOHANG, Math::PI, Process::Status): the C test in buf, 1
   or the platform's (Process::RLIMIT_NOFILE); NULL for another name. OWN,
   the `false` form, takes File's three separators alone in File (its flags
   are File::Constants') and skips Math's in a class that includes Math. A
   program class the receiver resolves to (CLS) with another name, such as
   Foo::Process, takes Math's alone, when its chain includes Math. */
static const char *builtin_const_defined_text(Compiler *c, int recv, int cls, const char *nm, int own, char *buf, size_t size) {
  NodeKind rk = nt_kind(c->nt, recv);
  const char *rn = rk == NK_ConstantReadNode || rk == NK_ConstantPathNode ? nt_str(c->nt, recv, "name") : NULL;
  if (!rn || !nm || strstr(nm, "::")) return NULL;
  /* (UTF8 is Spinel's alias, which CRuby's Encoding does not define) */
  if (sp_streq(rn, "Encoding") && sp_streq(nm, "UTF8")) return NULL;
  if (cls >= 0 && cls < c->nclasses && c->classes[cls].name && !sp_streq(c->classes[cls].name, rn)) {
    /* (Foo::Math is the program's module, Math's only when it includes Math) */
    if (own || !(sp_streq(nm, "PI") || sp_streq(nm, "E")) || !comp_chain_includes_core(c, cls, "Math")) return NULL;
    snprintf(buf, size, "1");
    return buf;
  }
  if (sp_streq(rn, "Process") && process_rlimit_const(nm)) {
    snprintf(buf, size, "sp_process_rlimit_defined(\"%s\")", nm + 7);
    return buf;
  }
  if (sp_streq(rn, "Process") && (sp_streq(nm, "RLIM_SAVED_MAX") || sp_streq(nm, "RLIM_SAVED_CUR"))) {
    snprintf(buf, size, "sp_process_rlim_defined(%d)", sp_streq(nm, "RLIM_SAVED_MAX") ? 1 : 2);
    return buf;
  }
  char q[256];
  snprintf(q, sizeof q, "%s::%s", rn, nm);
  int yes = builtin_class_id(q) != 0 || is_builtin_class_name(q) || is_builtin_module_name(q);
  if (!yes && builtin_scoped_const_type(c, own && !sp_streq(rn, "Math") ? -1 : recv, rn, nm) != TY_UNKNOWN)
    yes = !(own && sp_streq(rn, "File") && !sp_streq(nm, "SEPARATOR") && !sp_streq(nm, "PATH_SEPARATOR") &&
            !sp_streq(nm, "ALT_SEPARATOR"));
  if (!yes) return NULL;
  snprintf(buf, size, "1");
  return buf;
}
static void emit_top_respond_tests(Compiler *c, const CplanCells *cs, Buf *pub, Buf *all);
int emit_call_reflection_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt) {
  if (sp_streq(name, "respond_to?") && argc >= 1 && !respond_to_user_defined(c, id, recv)) {
    NodeKind ak = nt_kind(nt, argv[0]);
    const char *qm = NULL;
    if (ak == NK_SymbolNode) qm = nt_str(nt, argv[0], "value");
    else if (ak == NK_StringNode) {
      qm = nt_str(nt, argv[0], "content");
      if (!qm) qm = nt_str(nt, argv[0], "unescaped");
    }
    if (qm && recv >= 0 && argc <= 2 && respond_to_guard_reaches(c, rt, qm)) {
      emit_respond_to_runtime_name(c, id, b, recv, argc, argv, qm);
      return 1;
    }
    /* main's def whose version or visibility only the run tells (a def or a word under a condition, in
       a loop, a call that may run before the def): every value answers by its cells, a public version
       live, and a live private or protected one to a true include_all */
    CplanCells tcs;
    if (qm && recv >= 0 && argc <= 2 && !ty_is_object(rt) && !any_class_responds(c, qm) && cplan_top_respond_cells(c, id, qm, &tcs)) {
      int boxed = repr_of(c, id).kind == RK_BOXED;
      Buf pub, all;
      memset(&pub, 0, sizeof pub); memset(&all, 0, sizeof all);
      emit_top_respond_tests(c, &tcs, &pub, &all);
      if (boxed) buf_puts(b, "sp_box_bool(");
      buf_puts(b, "((void)(");
      emit_expr_for_effect(c, recv, b);
      buf_puts(b, "), ");
      /* (the include_all argument runs once, after the receiver, whether or
         not the cell is public: the cell is read after it) */
      int ia = argc >= 2 ? ++g_tmp : 0, vers = 0;
      for (int k = 0; k < tcs.n; k++) vers |= tcs.cell[k][0] != 0;
      if (ia) { buf_printf(b, "({ int _ia%d = (", ia); emit_cond(c, argv[1], b); buf_puts(b, "); "); }
      if (ia && vers && !all.len) buf_printf(b, "(void)_ia%d, ", ia);
      buf_printf(b, "(%s)", pub.len ? pub.p : "0");
      if (ia && all.len) buf_printf(b, " || (_ia%d && (%s)); })", ia, all.p);
      else if (ia) buf_printf(b, vers ? "; })" : " || _ia%d; })", ia);
      buf_puts(b, ")");
      if (boxed) buf_puts(b, ")");
      free(pub.p); free(all.p);
      return 1;
    }
    /* an exception answers a name a builtin exception's reopening defines
       only when its runtime class is under that reopening: asked at run
       time, the builtin surface beside it */
    int xr[8], xn = 0;
    if (qm && recv >= 0 && rt == TY_EXCEPTION && argc == 1) xn = exc_reopen_definers(c, qm, xr, 8);
    if (xn > 0) {
      int xt = ++g_tmp;
      buf_printf(b, "({ sp_Exception *_t%d = (sp_Exception *)(", xt);
      emit_expr(c, recv, b);
      buf_puts(b, "); ");
      char xcls[64]; snprintf(xcls, sizeof xcls, "(_t%d ? _t%d->cls_name : NULL)", xt, xt);
      int pk = emit_exc_reopen_pick_head(c, xr, xn, xcls, b);
      buf_printf(b, "(_xi%d >= 0 || (_t%d && sp_poly_responds_builtin(", pk, xt);
      char xv[32]; snprintf(xv, sizeof xv, "_t%d", xt);
      emit_boxed_text(c, TY_EXCEPTION, xv, b);
      buf_puts(b, ", \"");
      emit_c_escaped(b, qm);
      buf_puts(b, "\"))); })");
      return 1;
    }
    /* true or false where TrueClass or FalseClass defines the name: the
       value picks its class's answer */
    int bta, bfa, bia = argc >= 2 && nt_kind(nt, argv[1]) == NK_TrueNode,
        bfo = argc < 2 || nt_kind(nt, argv[1]) == NK_TrueNode || nt_kind(nt, argv[1]) == NK_FalseNode;
    if (qm && recv >= 0 && rt == TY_BOOL && bool_side_responds(c, id, qm, bia, bfo, &bta, &bfa) &&
        respond_to_static_answer(c, id, recv, rt, qm, argc, argv) < 0) {
      int tv = ++g_tmp, boxed = repr_of(c, id).kind == RK_BOXED;
      if (boxed) buf_puts(b, "sp_box_bool(");
      buf_printf(b, "({ int _t%d = ", tv);
      emit_expr(c, recv, b);
      /* (a second argument only the run time knows: read after the receiver) */
      if (!bfo) { buf_printf(b, "; int _ia%d = ", tv); emit_cond(c, argv[1], b); }
      buf_printf(b, "; _t%d ? ", tv);
      for (int side = 0; side < 2; side++) {
        int a = side == 0 ? bta : bfa;
        if (a == 2) buf_printf(b, "_ia%d", tv);
        else if (a >= 0) buf_printf(b, "%d", a);
        else {
          buf_printf(b, "sp_poly_responds_builtin(sp_box_bool(_t%d), \"", tv);
          emit_c_escaped(b, qm);
          buf_puts(b, "\")");
        }
        buf_puts(b, side == 0 ? " : " : "; })");
      }
      if (boxed) buf_puts(b, ")");
      return 1;
    }
    if (qm) {
      int ans = respond_to_static_answer(c, id, recv, rt, qm, argc, argv);
      int nil_prog, nil_too = nil_responds_static(c, id, qm, argc, argv, &nil_prog);
      /* (a String slot that may hold nil holds it as NULL, as an object's) */
      int nil_str = ans >= 0 && !g_rto_nil_obj && recv >= 0 && nil_prog &&
                    (rt == TY_STRING || rt == TY_STRBUF) && repr_of(c, recv).may_nil;
      if (ans >= 0 && (g_rto_nil_obj || nil_str)) {
        /* (nil's answer is the include_all, read after the receiver) */
        if (nil_too == 2) {
          int st = ++g_tmp;
          buf_printf(b, "({ const void *_t%d = (const void *)(", st);
          emit_expr(c, recv, b);
          buf_printf(b, "); int _ia%d = ", st);
          emit_cond(c, argv[1], b);
          buf_printf(b, "; _t%d != NULL ? %d : _ia%d; })", st, ans, st);
          return 1;
        }
        if ((ans && !nil_too) || (!ans && nil_too)) {
          /* (an include_all that acts or can raise runs once, after the receiver, though the answer is fixed) */
          int st = argc >= 2 && !order_operand_inert(c, id, argv[1], 0) ? ++g_tmp : 0;
          if (st) { buf_printf(b, "({ const void *_t%d = (const void *)(", st); emit_expr(c, recv, b); buf_puts(b, "); (void)("); emit_expr_for_effect(c, argv[1], b); buf_printf(b, "); _t%d %s NULL; })", st, ans ? "!=" : "=="); }
          else { buf_puts(b, "(("); emit_expr(c, recv, b); buf_printf(b, ") %s NULL)", ans ? "!=" : "=="); }
          return 1;
        }
      }
      /* the answer is the slot kind's; a nullable Integer or Float whose
         nil flag is set is nil, which answers its own, smaller surface */
      if (ans >= 0 && recv >= 0 && (rt == TY_INT || rt == TY_FLOAT) &&
          call_returns_nullable_int(c, recv)) {
        char ref[24];
        buf_puts(b, "({ "); emit_sentinel_bind(c, rt, recv, ref, sizeof ref, b);
        int ia = nil_too == 2 ? ++g_tmp : 0;
        if (ia) { buf_printf(b, "int _ia%d = ", ia); emit_cond(c, argv[1], b); buf_puts(b, "; "); }
        emit_slot_truthy(rt, ref, b);
        buf_printf(b, " ? %d : ", ans);
        emit_nil_side_answer(c, id, qm, argc, argv, ia, b);
        buf_puts(b, "; })");
        return 1;
      }
      /* boxed when the call is typed so ($stderr, a global, is folded here
         as the IO it holds, where the analysis typed the call poly) */
      if (ans >= 0) {
        /* a receiver that runs code (a call, a write) is evaluated, as
           CRuby does, though the answer is known */
        int run = recv >= 0 && subtree_has_side_effect(c, recv), run_ia = argc >= 2 && !order_operand_inert(c, id, argv[1], 0);
        if (run || run_ia) buf_puts(b, "({ ");
        if (run) { buf_puts(b, "(void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "); "); }
        /* (the include_all argument runs after the receiver) */
        if (run_ia) { buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[1], b); buf_puts(b, "); "); }
        run |= run_ia;
        buf_printf(b, repr_of(c, id).kind == RK_BOXED ? "sp_box_bool(%d)" : "%d", ans);
        if (run) buf_puts(b, "; })");
        return 1;
      }
      if (emit_respond_to_cells(c, id, recv, rt, qm, argc, argv, b)) return 1;
      if (ans < 0 && emit_respond_to_flag_split(c, id, recv, rt, qm, argc, argv, b)) return 1;
      /* a user object's include_all known only at run time, or one of
         Object's private methods (exit, puts) to a literal one where some
         class could answer otherwise: the run-time answer, which reads the
         flag and has Object's private methods for every value but a
         BasicObject one or one whose class undefines the name. A name an
         Object reopening defines or undefines is left to the arms below. */
      if (ans < 0 && recv >= 0 && rt != TY_CLASS && argc >= 2 && !root_reopen_defines(c, id, qm) &&
          (nt_kind(nt, argv[1]) == NK_TrueNode ? object_private_method_name(qm)
                                               : ty_is_object(rt) && nt_kind(nt, argv[1]) != NK_FalseNode &&
                                                 nt_kind(nt, argv[1]) != NK_NilNode) &&
          respond_to_runtime_reaches(c, id, rt)) {
        emit_respond_to_runtime_name(c, id, b, recv, argc, argv, qm);
        return 1;
      }
      /* a subclass instance the receiver may hold answers by its own class */
      if (g_rto_by_cls >= 0) {
        int boxed = repr_of(c, id).kind == RK_BOXED;
        if (boxed) buf_puts(b, "sp_box_bool(");
        emit_respond_to_by_cls(c, id, recv, qm, argc, argv, b);
        if (boxed) buf_puts(b, ")");
        return 1;
      }
      /* an exception whose class may be one that defines the name */
      if (g_rto_exc) {
        int boxed = repr_of(c, id).kind == RK_BOXED;
        if (boxed) buf_puts(b, "sp_box_bool(");
        emit_respond_to_exc_cls(c, recv, qm, argc, argv, b);
        if (boxed) buf_puts(b, ")");
        return 1;
      }
      /* the runtime answers: a Range value's builtin surface (the probe has
         no reading for it, #3619), an IO (the handle knows its kind), and a
         poly receiver */
      /* an Enumerator's next, peek, next_values, peek_values and feed
         (respond_to_static_answer): a chain or a product has none of them */
      /* (only those names: any other the answer above leaves open is the
         run time's; an include_all that acts runs once, after the receiver) */
      if (recv >= 0 && rt == TY_ENUMERATOR && is_enum_cursor_name(qm)) {
        int tv = ++g_tmp;
        buf_printf(b, repr_of(c, id).kind == RK_BOXED ? "sp_box_bool(({ sp_Enumerator *_t%d = " : "({ sp_Enumerator *_t%d = ", tv);
        emit_expr(c, recv, b);
        if (argc >= 2 && !order_operand_inert(c, id, argv[1], 0)) {
          buf_printf(b, "; SP_GC_ROOT(_t%d); (void)(", tv); emit_expr_for_effect(c, argv[1], b); buf_puts(b, ")");
        }
        buf_printf(b, "; (sp_bool)(_t%d && !_t%d->is_chain && !_t%d->is_product); })", tv, tv, tv);
        if (repr_of(c, id).kind == RK_BOXED) buf_puts(b, ")");
        return 1;
      }
      if (recv >= 0 && (rt == TY_RANGE || rt == TY_FLOAT_RANGE || rt == TY_STR_RANGE || rt == TY_IO)) {
        int tv = ++g_tmp;
        if (repr_of(c, id).kind == RK_BOXED) buf_puts(b, "sp_box_bool(");
        buf_printf(b, "({ sp_RbVal _t%d = ", tv);
        emit_boxed(c, recv, b);
        buf_printf(b, "; %s(_t%d, \"", rt == TY_IO ? "sp_io_typed_responds" : "sp_poly_responds_builtin", tv);
        emit_c_escaped(b, qm);
        buf_puts(b, "\")");
        /* a private one too when the literal second argument is true */
        if (rt == TY_IO)
          emit_io_reopen_responds(c, id, tv, qm, argc >= 2 && nt_kind(nt, argv[1]) == NK_TrueNode, b);
        buf_puts(b, "; })");
        if (repr_of(c, id).kind == RK_BOXED) buf_puts(b, ")");
        return 1;
      }
      if (recv >= 0) {
        CplanPresList cvl;
        int cv = -1;
        if (0) { }
        /* a public top-level def is Object's public method: every value a boxed receiver may hold
           answers it (no class of the program has one of the name) */
        else if ((rt == TY_POLY || rt == TY_UNKNOWN) && !any_class_responds(c, qm) &&
                 cplan_top_def_vis(c, id, qm) == SP_VIS_PUBLIC) {
          int boxed = repr_of(c, id).kind == RK_BOXED;
          buf_puts(b, boxed ? "sp_box_bool(((void)(" : "(((void)(");
          emit_expr_for_effect(c, recv, b);
          /* (the include_all argument runs, after the receiver, though the answer is true either way) */
          if (argc >= 2) { buf_puts(b, "), ("); emit_expr_for_effect(c, argv[1], b); }
          buf_puts(b, "), 1))");
          return 1;
        }
        else if ((rt == TY_CLASS && class_value_arms(c, id, qm, &cvl, &cv)) ||
                 ((rt == TY_POLY || rt == TY_UNKNOWN) && !any_class_responds(c, qm))) {
          /* a nil the poly value holds answers by the program's NilClass
             (Object, Kernel) where it defines, undefines or hides the name */
          int nil_prog = 0, nil_ans = rt == TY_CLASS ? 0 : nil_responds_static(c, id, qm, argc, argv, &nil_prog);
          /* (an include_all only the run time knows, which a private name
             of the program's NilClass, Object or Kernel answers by: read once) */
          NodeKind iak = argc >= 2 ? nt_kind(nt, argv[1]) : NK_TrueNode;
          int ia_once = rt != TY_CLASS && nil_prog && nil_ans == 2 && argc >= 2 &&
                        iak != NK_TrueNode && iak != NK_FalseNode;
          int nil_arm = rt != TY_CLASS && nil_prog && (nil_ans != 2 || ia_once);
          int cls_arm = class_value_arms(c, id, qm, &cvl, &cv);
          /* (a boxed value's classes that all answer no leave it the builtin's answer, as with none) */
          if (cls_arm && rt != TY_CLASS && !class_value_arms_yes(&cvl)) cplan_presence_list_free(&cvl), cls_arm = 0;
          int tv = cls_arm || nil_arm ? ++g_tmp : 0;
          if (!tv && argc == 1 && (rt == TY_POLY || rt == TY_UNKNOWN) &&
              emit_boxed_responds_builtin_absent(c, recv, qm, b)) return 1;
          if (tv) {
            buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_boxed(c, recv, b); buf_puts(b, "; ");
            if (ia_once) { buf_printf(b, "int _ia%d = ", tv); emit_cond(c, argv[1], b); buf_puts(b, "; "); }
            if (nil_arm) {
              buf_printf(b, "_t%d.tag == SP_TAG_NIL ? (sp_bool)(", tv);
              emit_nil_side_answer(c, id, qm, argc, argv, ia_once ? tv : 0, b);
              buf_puts(b, ") : ");
            }
            buf_printf(b, "sp_poly_responds_builtin(_t%d", tv);
          }
          else { buf_puts(b, "sp_poly_responds_builtin("); emit_boxed(c, recv, b); }
          buf_puts(b, ", \"");
          emit_c_escaped(b, qm);
          buf_puts(b, "\")");
          if (tv) { if (cls_arm) class_value_responds(c, &cvl, tv, b); buf_puts(b, "; })"); }
          if (cls_arm) cplan_presence_list_free(&cvl);
          return 1;
        }
        else if ((rt == TY_POLY || rt == TY_UNKNOWN) && any_class_responds(c, qm)) {
          /* poly receiver + a user protocol method (some user class defines qm):
             the analyze probe answers "SOME union member responds", which
             mis-decides per value -- a String member of String|UserClass would
             report true for the user's method and take the wrong branch. Emit a
             runtime check against the exact user classes that define qm; a
             builtin value (which cannot define a user protocol method) answers
             false. This mirrors the poly is_a? runtime cls_id check. */
          int tv = ++g_tmp;
          buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_expr(c, recv, b); buf_puts(b, "; ");
          /* The value's class as the poly dispatch keys it: a boxed builtin a
             reopening extended -- a Time is an OBJ box naming SP_BUILTIN_TIME,
             a String the string tag -- maps to the reopening's entry, where
             the plain cls_id never did (activesupport's Object#acts_like?
             asking a Time for acts_like_time? read false). A root class's
             method (a `class Object` reopening) is every value's. */
          buf_printf(b, "sp_int _k%d = ", tv);
          emit_poly_dispatch_key(c, tv, 1, 1, poly_exc_cand(c, qm), b);
          buf_puts(b, "; ");
          /* an include_all only the run time knows: read once */
          NodeKind iak = argc >= 2 ? nt_kind(nt, argv[1]) : NK_TrueNode;
          int ia_once = argc >= 2 && iak != NK_TrueNode && iak != NK_FalseNode;
          if (ia_once) { buf_printf(b, "int _ia%d = ", tv); emit_cond(c, argv[1], b); buf_puts(b, "; "); }
          /* a nil the value holds answers by the program's NilClass (Object,
             Kernel) where it defines, undefines or hides the name: the
             builtin surface below does not know a private or undefined one */
          { int nil_prog = 0, nil_ans = nil_responds_static(c, id, qm, argc, argv, &nil_prog);
            if (nil_prog && (nil_ans != 2 || ia_once)) {
              buf_printf(b, "_t%d.tag == SP_TAG_NIL ? (sp_bool)(", tv);
              emit_nil_side_answer(c, id, qm, argc, argv, ia_once ? tv : 0, b);
              buf_puts(b, ") : ");
            } }
          /* (the classes whose versions' cells answer, the plan's list: cplan_presence_list) */
          CplanPresList pl;
          int listed = cplan_presence_list(c, id, rt, &pl) && pl.form == PRL_BOXED;
          if (listed) {
            char key[24];
            snprintf(key, sizeof key, "_k%d == ", tv);
            emit_presence_arms(c, &pl, key, b);
          }
          buf_puts(b, "(");
          int first = 1, root_seen = 0, own[256], nown = 0, own_full = 0;
          for (int k = 0; k < c->nclasses; k++) {
            int arm = 0;
            for (int i = 0; listed && i < pl.n; i++) arm |= pl.arm[i].cls == k;
            if (arm) continue;
            /* (an undef hides a root class's method from the class's values) */
            CplanPresence pr;
            PresenceKind pk = presence_at(c, id, k, CT_REACH, qm, &pr);
            if (pr.undef) {
              if (nown < (int)(sizeof own / sizeof own[0])) own[nown++] = k; else own_full = 1;
              continue;
            }
            int nk = comp_native_binding_class(c, k, qm);
            int native = nk >= 0 && comp_native_method_find(c, nk, qm, 0, 0) >= 0;
            /* (the names the class carries without a method entry answer as they do on the typed receiver) */
            int has = (pk != PR_ABSENT && pr.table) || native || pr.implied;
            /* a private or protected method, the program's own as much as a
               native one, answers only to a true include_all */
            int nonpublic = has && pr.vis != SP_VIS_PUBLIC;
            /* an exception class with no method of its own for the name
               answers through a builtin reopening its runtime class is under */
            int xr[8], xn = 0;
            if (!has && (class_is_exc_subclass(c, k) || class_is_exc_reopen(c, k))) xn = exc_reopen_definers(c, qm, xr, 8);
            if (!has && xn <= 0) continue;
            const char *kn = c->classes[k].name;
            int root = kn && is_object_root(kn);
            if (root) { root_seen = 1; continue; }
            /* a reopened builtin module or class a builtin value has among
               its ancestors (`module Comparable` of a String): no value is
               keyed by it, so the value's builtin class answers */
            const char *holders[9];
            if (has && builtin_ancestor_holders(c, k, qm, holders)) {
              /* asked where the load record places the call, the def must
                 have run by then */
              if (!builtin_ancestor_def_ran(c, id, k, qm)) continue;
              if (!holders[0]) continue;
              buf_printf(b, "%s(sp_str_in_list(sp_poly_class_name(_t%d), (const char *const[]){", first ? "" : " || ", tv);
              for (int h = 0; holders[h]; h++) buf_printf(b, "\"%s\", ", holders[h]);
              buf_puts(b, "NULL})");
              if (nonpublic) {
                if (ia_once) buf_printf(b, " && _ia%d", tv);
                else buf_puts(b, argc >= 2 && iak == NK_TrueNode ? " && 1" : " && 0");
              }
              buf_puts(b, ")");
              first = 0;
              continue;
            }
            if (has) { if (nown < (int)(sizeof own / sizeof own[0])) own[nown++] = k; else own_full = 1; }
            if (!has) {
              buf_printf(b, "%s(_k%d == %d && (", first ? "" : " || ", tv, k);
              for (int q = 0; q < xn; q++)
                buf_printf(b, "%ssp_exc_cls_matches(((sp_Exception *)_t%d.v.p)->cls_name, \"%s\")",
                           q ? " || " : "", tv, c->classes[xr[q]].name);
              buf_puts(b, "))");
            }
            else if (nonpublic) {
              buf_printf(b, "%s(_k%d == %d && (", first ? "" : " || ", tv, k);
              if (ia_once) buf_printf(b, "_ia%d", tv);
              else buf_puts(b, argc >= 2 && iak == NK_TrueNode ? "1" : "0");
              buf_puts(b, "))");
            }
            else {
              /* a singleton class's own method answers once its def has run:
                 the box keeps the static id, the object carries the parent's
                 until then (and in a #dup) */
              MethodLookup dl = { .def_class = -1 };
              int dk = call_target(c, -1, k, qm, CT_METHODS, &dl) >= 0 ? dl.def_class : -1;
              if (dk >= 0 && c->classes[dk].is_singleton_of && !c->classes[dk].is_value_type)
                buf_printf(b, "%s(_k%d == %d && sp_class_le((sp_Class){sp_obj_cls_id_of(_t%d.v.p)}, (sp_Class){%d}))",
                           first ? "" : " || ", tv, k, tv, dk);
              else buf_printf(b, "%s_k%d == %d", first ? "" : " || ", tv, k);
            }
            first = 0;
          }
          /* A root class's method (a `class Object` reopening) answers for
             every other value, by the first of Object, Kernel and
             BasicObject that defines it: a private one only to a true
             include_all. A class with its own term above answers by it. */
          if (root_seen) {
            int vis = root_method_vis(c, id, qm);
            buf_printf(b, "%s(", first ? "" : " || ");
            if (vis < 0) buf_puts(b, "0");
            else if (vis == SP_VIS_PUBLIC) buf_puts(b, "1");
            else if (ia_once) buf_printf(b, "_ia%d", tv);
            else buf_puts(b, argc >= 2 && iak == NK_TrueNode ? "1" : "0");
            for (int i = 0; i < nown && !own_full; i++) buf_printf(b, " && _k%d != %d", tv, own[i]);
            buf_puts(b, ")");
            first = 0;
          }
          if (first) buf_puts(b, "0");
          /* a builtin member of the union cannot carry a user method, but it
             does have its own surface: Array really responds to :each. Ask
             the runtime rather than answering a flat false here (#3072). */
          buf_printf(b, ") || sp_poly_responds_builtin(_t%d, ", tv);
          buf_puts(b, "\"");
          emit_c_escaped(b, qm);
          buf_puts(b, "\")");
          emit_io_reopen_responds(c, id, tv, qm, argc >= 2 && nt_kind(nt, argv[1]) == NK_TrueNode, b);
          if (class_value_arms(c, id, qm, &cvl, &cv)) { class_value_responds(c, &cvl, tv, b); cplan_presence_list_free(&cvl); }
          buf_puts(b, "; })");
          cplan_presence_list_free(&pl);
          return 1;
        }
      }
      /* a class value the probe answers for: nil (the slot's own nil) responds
         to nothing, so the answer is the value's non-nilness */
      if (recv >= 0 && rt == TY_CLASS) {
        int pyes = 0;
        if (rt_probe_answer(c, id, &pyes) && pyes) {
          buf_puts(b, "!sp_class_nil_p("); emit_expr(c, recv, b); buf_puts(b, ")"); return 1;
        }
      }
    }
    else if (recv >= 0 && rt != TY_CLASS && nt_kind(nt, argv[0]) != NK_SplatNode &&
             respond_to_runtime_reaches(c, id, rt)) {
      emit_respond_to_runtime_name(c, id, b, recv, argc, argv, NULL);
      return 1;
    }
  }

  /* Class.{,public_,private_,protected_}method_defined?(:m[, inherit]):
     compile-time decided from the class's recorded method table (instance
     methods + attr readers/writers) filtered by visibility. `method_defined?`
     matches public+protected (not private); the prefixed forms match exactly
     one visibility. inherit=false restricts the lookup to own definitions. */
  int md_mask = method_defined_vis_mask(name), md_family = md_mask != 0;
  int md_pub = md_mask & 1, md_prot = (md_mask & 2) != 0, md_priv = (md_mask & 4) != 0;
  /* an object whose class defines the name itself (an options object's
     accessor) answers through that method, as its const_get does */
  if (md_family && recv >= 0 && obj_defines_own(c, id, recv, name)) md_family = 0;
  /* a constant path receiver (`CGI::EscapeExt.method_defined?`, cgi/escape.rb)
     names its class by the leaf, as constant paths resolve here */
  if (md_family && recv >= 0 && argc >= 1 && nt_type(nt, recv) &&
      (nt_kind(nt, recv) == NK_ConstantReadNode || nt_kind(nt, recv) == NK_ConstantPathNode)) {
    NodeKind ak = nt_kind(nt, argv[0]);
    const char *qm = NULL;
    if (ak == NK_SymbolNode) qm = nt_str(nt, argv[0], "value");
    else if (ak == NK_StringNode) qm = nt_str(nt, argv[0], "content");
    int ci = const_node_class_index(c, recv);
    int inherit = 1;
    if (argc >= 2) {
      NodeKind ik = nt_kind(nt, argv[1]);
      if (ik == NK_FalseNode) inherit = 0;
    }
    /* a builtin class the program does not open: CRuby's own table */
    int bv = qm && ci < 0 ? cplan_builtin_method_vis(c, id, -1, nt_str(nt, recv, "name"), qm, inherit, 1) : -1;
    if (bv >= 0) {
      buf_printf(b, "%d", ((bv & 1) && md_pub) || ((bv & 2) && md_prot) || ((bv & 4) && md_priv));
      return 1;
    }
    if (qm && ci >= 0) {
      CplanCells cs;
      NodeKind ik = argc >= 2 ? nt_kind(nt, argv[1]) : NK_TrueNode;
      int own = ik == NK_FalseNode || ik == NK_NilNode;
      if (argc <= 2 && ik != NK_SplatNode && cplan_guarded_presence(c, ci, qm, own, &cs)) {
        buf_puts(b, "((");
        if (own || ik == NK_TrueNode) {
          emit_guarded_presence(c, &cs, b);
        } else {
          CplanCells own_cs;
          cplan_guarded_presence(c, ci, qm, 1, &own_cs);
          buf_puts(b, "(");
          emit_cond(c, argv[1], b);
          buf_puts(b, " ? ");
          emit_guarded_presence(c, &cs, b);
          buf_puts(b, " : ");
          emit_guarded_presence(c, &own_cs, b);
          buf_puts(b, ")");
        }
        buf_printf(b, " & %d) != 0)", md_mask);
        return 1;
      }
      /* Ruby makes the initialize family private on every class, defined or
         not: private_method_defined? is true for all of them and the public /
         protected / plain queries are false (#3874). */
      if (is_initialize_hook_name(qm)) {
        buf_printf(b, "%d", md_priv ? 1 : 0);
        return 1;
      }
      if (name_is_synth_method(c, qm) || comp_method_is_private_helper(c, ci, qm)) { buf_puts(b, "FALSE"); return 1; }
      /* the call plan's answer for the class: with inherit, the chain's (a generated Struct iterator is Struct's or
         Enumerable's, never a Data class's); without, the class's own entries (a method copied in from an included
         module is the module's) */
      CplanPresence pr;
      PresenceKind pk = presence_at(c, id, ci, inherit ? CT_REACH : CT_OWN, qm, &pr);
      if (pr.undef) { buf_puts(b, "FALSE"); return 1; }
      /* a native class's binding (`IO::Buffer#xor!`) with no def of the name is a public method of its own */
      if (c->classes[ci].is_native_class && comp_native_method_find(c, ci, qm, 0, 0) >= 0 && !pr.table) {
        int vb = refl_explicit_vis(&c->classes[ci], qm);
        buf_printf(b, "%d", vb ? (vb & md_mask) != 0 : md_pub);
        return 1;
      }
      /* a call there that takes the entry: its public versions' cells (the plan's list, cplan_presence_list) */
      CplanPresList pl;
      const CplanPresArm *pa = NULL;
      int np = cplan_presence_list(c, id, rt, &pl) ? pl.n : 0;
      for (int i = 0; i < np; i++) if (pl.arm[i].cls == ci) pa = &pl.arm[i];
      if (pa) emit_presence_answer(c, pa, b);
      cplan_presence_list_free(&pl);
      if (pa) return 1;
      int found = pk != PR_ABSENT && pr.table;
      /* a name the program's defs leave open is answered by CRuby's own
         methods of the builtin classes and modules above the class, Object
         and Kernel among them (#2673); one the table does not hold is
         refused below */
      /* (where the record proves no def of the name live at the call, CRuby's rows alone answer) */
      bv = found ? 0 : cplan_builtin_method_vis(c, id, ci, NULL, qm, inherit, !(pk == PR_ABSENT && pr.table));
      if (bv >= 0) {
        int yes = ((bv & 1) && md_pub) || ((bv & 2) && md_prot) || ((bv & 4) && md_priv);
        if (found) {
          int v = cplan_program_method_vis(c, id, ci, qm, inherit);
          yes = (v == SP_VIS_PUBLIC && md_pub) || (v == SP_VIS_PROTECTED && md_prot) ||
                (v == SP_VIS_PRIVATE && md_priv);
        }
        buf_printf(b, "%d", yes);
        return 1;
      }
    }
  }

  /* The fully dynamic form (class held in a variable, or a non-literal method
     name) cannot be answered ahead of time: there is no runtime reflection
     table, and builtin classes have no enumerable method set. Emit a specific
     diagnostic rather than a generic unsupported-call node dump. Covers both an
     explicit receiver and an implicit-self call (recv < 0). */
  /* A name or class only the run time knows: answered from the reflection
     table emit_refl_method_defined writes (every class's methods and their
     visibility, as the literal branch above computes them). The receiver is
     a class value; without one, self in a class method is the receiving
     class. Thor's method_added asks `public_method_defined?(meth)` this way. */
  if (md_family && argc >= 1 && argc <= 2) {
    int inherit_lit = 1;
    if (argc == 2) {
      NodeKind ik = nt_kind(nt, argv[1]);
      if (ik == NK_FalseNode) inherit_lit = 0;
      else if (!(ik == NK_TrueNode)) inherit_lit = -1;
    }
    Scope *encl = comp_scope_of(c, id);
    const char *self_cls = NULL;
    char selfbuf[48];
    if (recv < 0 && encl) {
      self_cls = scope_self_cls_text(c, encl, selfbuf, sizeof selfbuf);
    }
    TyKind nty = infer_type(c, argv[0]);
    /* a splat (`*args` in a synthesized wrapper) is not a name: the array
       its elements make is no Symbol or String */
    if (nt_kind(nt, argv[0]) == NK_SplatNode) nty = TY_UNKNOWN;
    /* a literal name on a literal class the table does not cover (a builtin
       class, which the literal branch above left) is refused below, as
       refl_md_dynamic_used, which writes the table, does not count it */
    /* a boxed name (a Symbol or a String the run time holds) is read as
       one, anything else is CRuby's TypeError */
    if (inherit_lit >= 0 && (recv >= 0 || self_cls) && (nty == TY_SYMBOL || nty == TY_STRING || nty == TY_POLY) &&
        !refl_md_literal_call(nt, recv, argv[0])) {
      int mask = (md_pub ? 1 : 0) | (md_prot ? 2 : 0) | (md_priv ? 4 : 0), t = 0;
      /* the answer is a C int; where the call's value is boxed (a program method
         of the name beside this one lets the dispatch answer anything), box it */
      int boxed = repr_of(c, id).kind == RK_BOXED;
      /* the classes whose call there takes the entry: their cells (the plan's list, cplan_presence_list), the
         reflection table for any other */
      CplanPresList pl;
      Buf arms = {0};
      if (cplan_presence_list(c, id, rt, &pl)) {
        char key[96], cn[24], ck[64];
        t = ++g_tmp;
        snprintf(cn, sizeof cn, "_c%d", t);
        snprintf(key, sizeof key, "!sp_class_sclass_p(_c%d) && %s == ", t, class_value_key(c, -1, cn, ck, sizeof ck));
        emit_presence_arms(c, &pl, key, &arms);
        cplan_presence_list_free(&pl);
      }
      if (boxed) buf_puts(b, "sp_box_bool(");
      if (t) buf_printf(b, "({ sp_Class _c%d = ", t);
      else buf_puts(b, "sp_refl_method_defined(");
      /* a class held boxed (out of an Array, say) is unboxed to its sp_Class */
      if (recv >= 0 && infer_type(c, recv) == TY_POLY) {
        buf_puts(b, "sp_unbox_class(");
        emit_boxed(c, recv, b);
        buf_puts(b, ")");
      }
      else if (recv >= 0) emit_expr(c, recv, b);
      else buf_puts(b, self_cls);
      if (t) buf_printf(b, "; %ssp_refl_method_defined(_c%d", arms.p, t);
      free(arms.p);
      if (nty == TY_POLY) {
        buf_puts(b, ", sp_sym_to_s_frozen(sp_thread_local_key(");
        emit_boxed(c, argv[0], b);
        buf_puts(b, ")");
      }
      else {
        buf_puts(b, nty == TY_SYMBOL ? ", sp_sym_to_s_frozen(" : ", (");
        emit_expr(c, argv[0], b);
      }
      buf_printf(b, "), %d, %d)%s%s", mask, inherit_lit, t ? "; })" : "", boxed ? ")" : "");
      return 1;
    }
  }
  if (md_family) {
    unsupported(c, id, "method_defined? (needs a compile-time-known class and literal method name)");
    return 1;
  }

  /* Class.const_set(:K, v) with a literal name: a constant is a C global
     (cst_<name>) assigned at its definition site, so re-assigning an EXISTING
     one is just that store. The constant must already be defined -- a name the
     program never writes has no global to store into, and its type is what the
     definition inferred, so a value of another type has nowhere to go; both
     fall through to the diagnostic. CRuby returns the value (and warns about
     the reinitialization; spinel does not). #2675 */
  if (is_const_set_name(name) && recv >= 0 && argc == 2) {
    NodeKind cs_ak = nt_kind(nt, argv[0]);
    const char *cs_qm = NULL;
    if (cs_ak == NK_SymbolNode) cs_qm = nt_str(nt, argv[0], "value");
    else if (cs_ak == NK_StringNode) cs_qm = nt_str(nt, argv[0], "content");
    if (cs_qm) {
      /* The load stage made the call on a constant naming a class or module
         of the program a constant write (desugar_const_set_write); the call
         plan refuses one left whose owner is not known (const_set_slot) */
      refuse_from_plan(c, id, CRF_LIMIT, "refuse-limit");
      const char *cs_key;
      const_set_slot(c, id, cs_qm, &cs_key);
      LocalVar *cv = cs_key ? comp_const(c, cs_key) : NULL;
      TyKind cs_vt = repr_of(c, argv[1]).as_ty;
      /* (one-String mode: a String of the other face, through SP_STR_HDL /
         SP_STR_B) */
      const char *cs_face = !cv ? NULL
                          : cv->type == TY_STRBUF && cs_vt == TY_STRING ? "SP_STR_HDL("
                          : cv->type == TY_STRING && cs_vt == TY_STRBUF ? "SP_STR_B(" : NULL;
      if (cv && cv->type != TY_UNKNOWN && (cs_vt == cv->type || cs_face)) {
        buf_printf(b, "(cst_%s = %s", cs_key, cs_face ? cs_face : "");
        emit_expr(c, argv[1], b);
        if (cs_face) buf_puts(b, ")");
        if (const_has_flag(cv)) buf_printf(b, ", cst_%s__set = 1", cs_key);
        buf_printf(b, ", cst_%s)", cs_key);
        return 1;
      }
      static char csbuf[512];
      if (!cv || cv->type == TY_UNKNOWN)
        snprintf(csbuf, sizeof csbuf,
                 "const_set(:%s, ...) can only re-assign a constant the program already "
                 "defines: a name never written has no storage to set, because constants "
                 "are compile-time globals. Declare `%s = ...` first "
                 "(see docs/limitations.md)", cs_qm, cs_qm);
      else
        snprintf(csbuf, sizeof csbuf,
                 "const_set(:%s, ...) cannot change the constant's type: %s was inferred as "
                 "%s at its definition and is a C global of that type, so a %s value has "
                 "nowhere to go (see docs/limitations.md)", cs_qm, cs_qm,
                 ty_name(cv->type), ty_name(comp_ntype(c, argv[1])));
      unsupported_feature(c, id, csbuf);
    }
  }
  /* Class.const_get(:K) with a literal name: constants live in a flat namespace
     (cst_<name>), so resolve it like a ConstantRead. A literal name that does not
     resolve raises NameError at runtime, matching CRuby: "uninitialized constant
     <Name>" for a valid constant name, "wrong constant name <name>" for one that
     is not (no leading uppercase). A dynamic name can't be resolved ahead of time
     and is diagnosed. */
  if (sp_streq(name, "const_get") && recv >= 0 && argc >= 1 && !obj_defines_own(c, id, recv, name)) {
    NodeKind cg_ak = nt_kind(nt, argv[0]);
    const char *cg_qm = NULL;
    if (cg_ak == NK_SymbolNode) cg_qm = nt_str(nt, argv[0], "value");
    else if (cg_ak == NK_StringNode) cg_qm = nt_str(nt, argv[0], "content");
    /* const_get(name, false) searches only the receiver's own constants */
    int cg_own = 0;
    int cg_rk = cg_qm ? const_get_recv_class_for(c, id, recv, cg_qm) : CG_NONE;
    if (cg_qm && argc >= 2 && nt_kind(nt, argv[1]) == NK_FalseNode) {
      if (cg_rk != CG_NONE && !const_owned_by_class(c, cg_rk, cg_qm)) cg_own = 1;
    }
    /* A receiver known only at run time (a local, a parameter) searches the
       module it holds, not Object: switch on its class id over every module
       whose own lookup answers another class. Left to the folding below,
       `m.const_get(:Foo)` with m holding Admin answered the top-level Foo,
       not Admin::Foo. Only when every module's answer is a class: a value
       constant's C type is chosen by the typing, which does not know the
       receiver here. Not for `const_get(name, false)` either: the own-only
       search needs the receiver's name, and this one is not known. */
    int cg_inherit = argc == 1 || (argc == 2 && nt_kind(nt, argv[1]) == NK_TrueNode);
    if (cg_qm && cg_rk == CG_NONE && cg_inherit) {
      NodeKind rk0 = nt_kind(nt, recv);
      TyKind rt0 = infer_type(c, recv);
      int dflt = -1;
      if (rk0 != NK_ConstantReadNode && rk0 != NK_ConstantPathNode && rk0 != NK_SelfNode &&
          (rt0 == TY_CLASS || rt0 == TY_POLY) && !const_get_resolve(c, CG_NONE, cg_qm, &dflt)) {
        /* each module's answer, by class index; any value constant gives up */
        int *cks = calloc(c->nclasses > 0 ? c->nclasses : 1, sizeof *cks);
        int any = 0, allcls = 1;
        const_get_leaves_begin(c);
        for (int k = 0; k < c->nclasses; k++) {
          cks[k] = dflt;
          if (!c->classes[k].name) continue;
          if (const_get_resolve(c, k, cg_qm, &cks[k])) { allcls = 0; break; }
          if (cks[k] != dflt) any = 1;
        }
        const_get_leaves_end();
        if (any && allcls) {
          int t = ++g_tmp;
          int boxed = repr_of(c, id).as_ty != TY_CLASS;
          buf_printf(b, "({ sp_Class _cr%d = ", t);
          /* a class held boxed (out of an Array, say) is unboxed to its sp_Class */
          if (rt0 == TY_POLY) { buf_puts(b, "sp_unbox_class("); emit_boxed(c, recv, b); buf_puts(b, ")"); }
          else emit_expr(c, recv, b);
          char crv[24]; snprintf(crv, sizeof crv, "_cr%d", t);
          buf_printf(b, "; int _ck%d = %d; switch (", t, dflt); emit_class_value_key(c, recv, crv, b); buf_puts(b, ") {");
          for (int k = 0; k < c->nclasses; k++)
            if (cks[k] != dflt) buf_printf(b, " case %d: _ck%d = %d; break;", k, t, cks[k]);
          buf_puts(b, " default: break; } ");
          /* a module with no such constant and none at the top level: NameError,
             with the receiver staged and the message qualified by its name as
             the literal rule below does -- but for Object and its kin */
          if (dflt < 0) {
            buf_printf(b, "if (_ck%d < 0) { const char *_cn%d = sp_class_to_s(_cr%d); "
                          "sp_exc_stage_recv(sp_box_class(_cr%d)); "
                          "if (strcmp(_cn%d, \"Object\") == 0 || strcmp(_cn%d, \"Kernel\") == 0 || "
                          "strcmp(_cn%d, \"BasicObject\") == 0) "
                          "sp_raise_cls(\"NameError\", \"uninitialized constant %s\"); "
                          "else sp_raise_cls(\"NameError\", sp_sprintf(\"uninitialized constant %%s::%s\", _cn%d)); } ",
                       t, t, t, t, t, t, t, cg_qm, cg_qm, t);
          }
          if (boxed) buf_printf(b, "sp_box_class((sp_Class){_ck%d}); })", t);
          else buf_printf(b, "(sp_Class){_ck%d}; })", t);
          free(cks);
          return 1;
        }
        free(cks);
      }
    }
    if (cg_qm && !cg_own) {
      /* the value or the class of that leaf, as the typing chose */
      int cg_cls;
      const char *cg_key = const_get_resolve_at(c, id, cg_rk, cg_qm, &cg_cls);
      /* a class value receiver reads the one slot only where its class
         sees it: a class whose chain holds no such constant raises
         NameError, as CRuby's lookup misses (`[Own, Other].each { |k|
         k.const_get(:Z) }` with Z Own's alone) */
      int cg_guard = cg_key ? const_get_value_guard(c, recv, cg_rk, cg_qm, cg_key, cg_inherit) : 0;
      if (cg_guard) {
        int t = ++g_tmp;
        TyKind rt1 = infer_type(c, recv);
        /* (a boxed receiver that holds no class keeps the read: its own
           NoMethodError is not this check's) */
        char crv[24]; snprintf(crv, sizeof crv, "_cr%d", t);
        if (rt1 == TY_POLY) {
          buf_printf(b, "(({ sp_RbVal _cv%d = ", t); emit_boxed(c, recv, b);
          buf_printf(b, "; sp_Class _cr%d = _cv%d.tag == SP_TAG_CLASS ? sp_unbox_class(_cv%d) : (sp_Class){SP_CLASS_NIL_ID}; "
                        "int _ok%d = _cv%d.tag != SP_TAG_CLASS; switch (", t, t, t, t, t);
        } else {
          buf_printf(b, "(({ sp_Class _cr%d = ", t); emit_expr(c, recv, b);
          buf_printf(b, "; int _ok%d = 0; switch (", t);
        }
        emit_class_value_key(c, recv, crv, b); buf_puts(b, ") {");
        for (int k = 0; k < c->nclasses; k++) {
          int kc = -1;
          const char *kk = c->classes[k].name ? const_get_resolve(c, k, cg_qm, &kc) : NULL;
          if (!kk || !sp_streq(kk, cg_key)) continue;
          buf_printf(b, " case %d: _ok%d = 1; break;", k, t);
        }
        buf_printf(b, " default: break; } if (!_ok%d) { const char *_cn%d = sp_class_val_display(sp_box_class(_cr%d)); "
                      "sp_exc_stage_recv(sp_box_class(_cr%d)); "
                      "if (strcmp(_cn%d, \"Object\") == 0) sp_raise_cls(\"NameError\", \"uninitialized constant %s\"); "
                      "else sp_raise_cls(\"NameError\", sp_sprintf(\"uninitialized constant %%s::%s\", _cn%d)); } }), ",
                   t, t, t, t, t, cg_qm, cg_qm, t);
      }
      if (cg_key) {
        LocalVar *cgv = comp_const(c, cg_key);
        if (const_has_flag(cgv)) {
          /* a constant not assigned yet is a NameError, qualified by a named receiver as below */
          const char *cgq = cg_rk >= 0 && !is_object_root(c->classes[cg_rk].name) ? class_ruby_name(c, cg_rk) : NULL;
          buf_printf(b, "((cst_%s__set ? (void)0 : sp_raise_cls(\"NameError\", \"uninitialized constant %s%s%s\")), ",
                     cg_key, cgq ? cgq : "", cgq ? "::" : "", cg_qm);
        }
        /* a constant holding the shared handle reads as a ConstantReadNode
           of it does (emit_constant_expr): the String, or the handle where
           the read is marked for it */
        if (cgv && repr_of_slot(c, cgv).kind == RK_STRBUF && !cgv->init_guarded) {
          size_t sref_len = strlen(cg_key) + 5;
          char *sref = malloc(sref_len);
          if (!sref) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
          snprintf(sref, sref_len, "cst_%s", cg_key);
          emit_strbuf_node_read(c, id, sref, b);
          free(sref);
        }
        else buf_printf(b, "cst_%s", cg_key);
        if (const_has_flag(cgv)) buf_puts(b, ")");
        if (cg_guard) buf_puts(b, ")");
        return 1;
      }
      /* A CLASS or module name: const_get answers the class object. The lookup
         above knows only VALUE constants, so `Object.const_get(:Foo)` on a
         class the program defines fell through to the NameError below (#3969). */
      if (cg_cls >= 0) {
        if (repr_of(c, id).as_ty == TY_CLASS) buf_printf(b, "((sp_Class){%d})", cg_cls);
        else buf_printf(b, "sp_box_class((sp_Class){%d})", cg_cls);
        return 1;
      }
      /* Builtin module constants: Klass.const_get(:C) resolves to the same value
         as Klass::C. const_get's result is poly, so box it (#2685). */
      {
        NodeKind rvk = nt_kind(nt, recv);
        const char *rnm = ((rvk == NK_ConstantReadNode ||
                                   rvk == NK_ConstantPathNode)) ? nt_str(nt, recv, "name") : NULL;
        TyKind bt = rnm ? builtin_scoped_const_type(c, recv, rnm, cg_qm) : TY_UNKNOWN;
        char bq[256];
        if (rnm) snprintf(bq, sizeof bq, "%s::%s", rnm, cg_qm);
        /* (a builtin class nested in the receiver: Process::Status) */
        if (bt == TY_UNKNOWN && rnm && (builtin_class_id(bq) != 0 || is_builtin_class_name(bq) || is_builtin_module_name(bq)))
          bt = TY_CLASS;
        if (bt != TY_UNKNOWN) {
          Buf vb = {0};
          if (bt == TY_CLASS) emit_builtin_class_value(c, bq, &vb);
          else emit_builtin_scoped_const(c, recv, rnm, cg_qm, &vb);
          emit_boxed_text(c, bt, vb.p, b);
          free(vb.p);
          return 1;
        }
      }
      /* literal but unresolved: evaluate the receiver for side effects, then raise.
         CRuby qualifies "uninitialized constant" by a named module receiver
         (M::Missing) but not by Object/top-level; "wrong constant name" is never
         qualified. Qualify when the receiver is a constant other than Object. */
      /* stage the receiver (the module const_get was sent to) so #receiver is
         it, not nil; #name is recovered from the message (#3034) */
      buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b);
      buf_puts(b, "), sp_exc_stage_recv("); emit_boxed(c, recv, b);
      buf_puts(b, "), sp_raise_cls(\"NameError\", ");
      if (cg_qm[0] >= 'A' && cg_qm[0] <= 'Z') {
        /* Qualify by the receiver's full Ruby name when it resolves to a known
           class/module (M, or nested M::N); a builtin like Object resolves to no
           user-class index and stays unqualified, matching CRuby. */
        NodeKind rcv_k = nt_kind(nt, recv);
        const char *rcv_nm = ((rcv_k == NK_ConstantReadNode ||
                                         rcv_k == NK_ConstantPathNode)) ? nt_str(nt, recv, "name") : NULL;
        int rcid = rcv_nm ? const_node_class_index(c, recv) : -1;
        const char *qn = rcid >= 0 ? class_ruby_name(c, rcid) : NULL;
        if (rcid >= 0 && !qn) qn = c->classes[rcid].name;
        /* a builtin class or module (Integer, Comparable, Kernel) qualifies
           as well; Object does not */
        if (rcid < 0 && rcv_nm && builtin_core_class_slot(rcv_nm) != CORE_OBJECT &&
            (is_builtin_class_name(rcv_nm) || is_builtin_module_name(rcv_nm))) qn = rcv_nm;
        /* a reopened Object is a class of the program, but its constants are
           the top-level ones, named unqualified (#9468) */
        if (qn && !sp_streq(qn, "Object")) {
          buf_printf(b, "\"uninitialized constant %s::%s\"", qn, cg_qm);
        }
        else {
          buf_printf(b, "\"uninitialized constant %s\"", cg_qm);
        }
      }
      else {
        buf_printf(b, "\"wrong constant name %s\"", cg_qm);
      }
      buf_puts(b, "), sp_box_nil())");
      return 1;
    }
    if (cg_own) {
      /* the name exists, but not on the receiver itself, and the search was
         asked not to climb (#3762) */
      buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b);
      buf_puts(b, "), sp_exc_stage_recv("); emit_boxed(c, recv, b);
      buf_puts(b, "), sp_raise_cls(\"NameError\", ");
      {
        const char *cg_rnm2 = nt_str(nt, recv, "name");
        char qb[192];
        snprintf(qb, sizeof qb, "uninitialized constant %s::%s", cg_rnm2 ? cg_rnm2 : "", cg_qm);
        emit_str_literal(b, qb);
      }
      buf_puts(b, "), sp_box_nil())");
      return 1;
    }
    unsupported(c, id, "const_get (needs a compile-time-known constant name)");
    return 1;
  }

  /* Class.const_defined?(:K): compile-time presence check. Constants are
     recorded in a flat namespace, so this consults the global const and class
     tables rather than the receiver's own constants. */
  if (sp_streq(name, "const_defined?") && recv >= 0 && argc >= 1 && class_recv_user_cmethod(c, id, recv, name) < 0 &&
      nt_kind(nt, recv) == NK_ConstantReadNode) {
    NodeKind ak = nt_kind(nt, argv[0]);
    const char *qm = NULL;
    if (ak == NK_SymbolNode) qm = nt_str(nt, argv[0], "value");
    else if (ak == NK_StringNode) qm = nt_str(nt, argv[0], "content");
    /* a run-time name asks Socket's table as a literal one does: the program
       declares none of the system's constants for desugar's arms to list */
    if (!qm && argc == 1 && sp_streq(nt_str(nt, recv, "name"), "Socket") && sp_feature_required("socket")) {
      TyKind st = comp_ntype(c, argv[0]);
      buf_puts(b, "sp_sock_const_defined(");
      if (st == TY_STRING) { buf_puts(b, "SP_STR_B("); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
      else if (st == TY_SYMBOL) { buf_puts(b, "sp_sym_to_s("); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
      else { buf_puts(b, "sp_poly_to_s("); emit_boxed(c, argv[0], b); buf_puts(b, ")"); }
      buf_puts(b, ")");
      return 1;
    }
    if (qm) {
      if (const_name_is_wrong(qm)) {
        buf_printf(b, "((void)("); emit_expr_for_effect(c, recv, b);
        buf_printf(b, "), sp_raise_cls(\"NameError\", sp_sprintf(\"wrong constant name %%s\", ");
        emit_str_literal(b, qm);
        buf_printf(b, ")), 0)");
        return 1;
      }
      const char *cd_rnm = nt_str(nt, recv, "name");
      /* Socket's constants are the system's: the run time asks its table */
      if (cd_rnm && sp_streq(cd_rnm, "Socket") && sp_feature_required("socket")) {
        buf_printf(b, "(sp_sock_const(\"%s\") >= 0)", qm);
        return 1;
      }
      int cd_rk = const_get_recv_class(c, id, recv);
      int yes = const_defined_from(c, cd_rk, qm) && !const_defined_basic_object_misses(c, recv, qm);
      /* const_defined?(name, false) restricts the search to the receiver's own
         constants, so an inherited one does not count (#3762) */
      if (yes && argc >= 2 && nt_kind(nt, argv[1]) == NK_FalseNode) {
        if (cd_rk != CG_NONE && !const_defined_own(c, cd_rk, qm)) yes = 0;
      }
      /* a constant not assigned yet is not defined: asked at run time */
      LocalVar *cd_lv = const_defined_slot(c, cd_rk, qm);
      char bt[160];
      const char *bcd = yes ? NULL : builtin_const_defined_text(c, recv, cd_rk, qm, argc >= 2 && nt_kind(nt, argv[1]) == NK_FalseNode, bt, sizeof bt);
      if (yes && const_has_flag(cd_lv)) buf_printf(b, "cst_%s__set", cd_lv->name);
      else if (bcd) buf_puts(b, bcd);
      else buf_printf(b, "%d", yes);
      return 1;
    }
  }
  return 0;
}

/* Can the String an FFI argument node hands C be collected? A String
   literal is frozen static data and nil is NULL; anything else may be a
   heap String only the call holds. */
static int ffi_str_arg_collectable(Compiler *c, int node) {
  NodeKind k = nt_kind(c->nt, node);
  return k != NK_StringNode && k != NK_NilNode;
}

/* Is method `mi`, as class `k` runs it, one plain read -- an instance
   variable, a constant, a literal -- whose value is the call's own (`want`,
   or a String where the call answers a box: boxing one allocates nothing)?
   It takes nothing and builds nothing, and its owner holds the answer, as an
   attr_reader's does. An instance variable is asked of the class: a method
   written in a module is typed there, where the variable has no type. */
static int ffi_plain_read_method(Compiler *c, int k, int mi, TyKind want) {
  const NodeTable *nt = c->nt;
  int def = c->scopes[mi].def_node;
  if (def < 0 || nt_ref(nt, def, "parameters") >= 0) return 0;
  int body = nt_ref(nt, def, "body"), bn = 0;
  const int *bd = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  if (bn != 1) return 0;
  switch (nt_kind(nt, bd[0])) {
    case NK_InstanceVariableReadNode: {
      const char *ivn = nt_str(nt, bd[0], "name");
      int iv = ivn ? comp_ivar_index(&c->classes[k], ivn) : -1;
      TyKind it = iv >= 0 ? c->classes[k].ivar_types[iv] : TY_UNKNOWN;
      return iv >= 0 && (it == want || (want == TY_POLY && it == TY_STRING)) && !operand_may_allocate(c, bd[0]);
    }
    case NK_ConstantReadNode: case NK_SymbolNode: case NK_IntegerNode: case NK_FloatNode: case NK_NilNode:
    case NK_TrueNode: case NK_FalseNode:
      if (!subtree_is_pure_read(c, bd[0])) return 0;
      break;
    case NK_StringNode:
      break;
    default:
      return 0;
  }
  TyKind bt = comp_ntype(c, bd[0]);
  return !operand_may_allocate(c, bd[0]) && (bt == want || (want == TY_POLY && bt == TY_STRING));
}

static int ffi_arg_plain_reader(Compiler *c, int node);

/* Is `node` a read of an object its owner holds, a chain of reads from a
   plain read down: an element of an Array of one class's objects as
   emit_array_call_arms reads one with sp_PtrArray_get (`[]` or `at` under
   an Integer index that is a plain read, `first`, `last`), or a plain
   reader's answer (ffi_arg_plain_reader), on such a read? Each link only
   reads, as a typed Array's element does. */
static int ffi_held_obj_read(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (subtree_is_pure_read(c, node)) return 1;
  int id = nt_paren_single(c->nt, node);
  if (id < 0 || nt_kind(nt, id) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  int a = nt_ref(nt, id, "arguments"), ac = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
  if (!nm || recv < 0 || nt_ref(nt, id, "block") >= 0) return 0;
  TyKind at = repr_of(c, recv).as_ty;
  if (!ty_is_obj_array(at)) return ffi_arg_plain_reader(c, id);
  if (!(ac == 1 ? is_element_at_alias(nm) && repr_of(c, av[0]).as_ty == TY_INT && subtree_is_pure_read(c, av[0])
                : ac == 0 && is_endpoint_query(nm)))
    return 0;
  return comp_recv_type(c, recv) == at && repr_of(c, id).as_ty == ty_object(ty_obj_array_class(at)) &&
         ffi_held_obj_read(c, recv);
}

/* Is argument `node` a call of a plain reader (an attr_reader's field, or
   ffi_plain_read_method) on a receiver that is a plain read itself or such
   a chain of reads (ffi_held_obj_read)? The method must be one for every
   class the receiver can be: its class and those under it, or, for a boxed
   receiver, every class the program makes an object of, where no builtin
   class has a method of the name (the box may hold its value, and its
   method may build), none the program reopens has one, and no
   method_missing answers it. */
static int ffi_arg_plain_reader(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  int id = nt_paren_single(c->nt, node);
  if (id < 0 || nt_kind(nt, id) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (!nm || recv < 0 || nt_ref(nt, id, "block") >= 0 || nt_ref(nt, id, "arguments") >= 0) return 0;
  int plain = subtree_is_pure_read(c, recv), alloc = 0;
  if (!plain && !ffi_held_obj_read(c, recv)) return 0;
  /* a field of such a chain (a plain receiver's is a held read already) */
  if (!plain && call_is_field_read(c, id, &alloc)) return !alloc;
  TyKind rt = comp_ntype(c, recv), want = comp_ntype(c, id);
  int cid = ty_is_object(rt) ? ty_object_class(rt) : -1;
  if (cid >= 0 ? cid >= c->nclasses
               : (rt != TY_POLY || ty_poly_face_owners(nm, 0, 0, 1, 1) || builtin_instance_name_known(nm)))
    return 0;
  int found = 0;
  for (int k = 0; k < c->nclasses; k++) {
    const char *kn = c->classes[k].name;
    int reopen = cid < 0 && kn && (is_builtin_reopen(kn) || is_builtin_class_name(kn) || is_builtin_module_name(kn));
    if (cid >= 0 ? !is_descendant(c, k, cid) : !c->classes[k].instantiated && !reopen) continue;
    if (c->classes[k].is_native_class) return 0;
    int mi = call_target(c, id, k, nm, 0, NULL);
    if (mi < 0) {
      if (cid >= 0 || comp_method_in_chain(c, k, "method_missing", NULL) >= 0) return 0;
      continue;
    }
    if (reopen || !ffi_plain_read_method(c, k, mi, want)) return 0;
    found = 1;
  }
  return found;
}

/* Does evaluating argument `node` of an FFI call allocate where it stands in
   the call? Not one the operand order ran ahead of the call (it is its
   temp's read, and the temp holds it), not a read of a value its owner
   holds, a plain reader's call among them, and not a handle's read that
   hands C the live buffer. */
static int ffi_arg_allocates(Compiler *c, int node) {
  if (arg_ran_first(node, 0) || !operand_may_allocate(c, node) || operand_is_held_read(c, node) ||
      ffi_arg_plain_reader(c, node))
    return 0;
  int n = nt_paren_single(c->nt, node);
  return !(repr_of(c, n).read_raw && decide_node(c->nt, n, "strbuf-raw", NULL));
}

/* Is argument ai of FFI function fi's call a String made where it stands
   (a shared handle's copy, a call's answer)? Nothing holds it but the C
   call's argument list. */
/* (one-String mode: a variable's String goes to a :str argument as a copy
   of its bytes where Ruby code can run during the call, as the argument's
   emission below has it: the copy is made where it stands) */
static int ffi_str_arg_copied(Compiler *c, int node) {
  return comp_ntype(c, node) != TY_POLY && !c->strbuf_read_raw[node] && strbuf_slot_has(c, node);
}
static int ffi_str_arg_fresh(Compiler *c, int fi, int ai, const int *argv, int fixed_argc, int is_vararg) {
  int str = ai < fixed_argc ? ffi_spec_is_str(c->ffi_funcs[fi].args[ai])
                            : is_vararg && comp_ntype(c, argv[ai]) == TY_STRING;
  return str && ffi_str_arg_collectable(c, argv[ai]) &&
         (ffi_arg_allocates(c, argv[ai]) || (ai < fixed_argc && ffi_str_arg_copied(c, argv[ai])));
}

/* Does such a String sit beside another argument whose evaluation
   allocates? That one can collect it. */
static int ffi_str_arg_beside_alloc(Compiler *c, int fi, int argc, const int *argv, int fixed_argc, int is_vararg) {
  int nfresh = 0, nalloc = 0;
  for (int ai = 0; ai < argc; ai++) {
    int fresh = ffi_str_arg_fresh(c, fi, ai, argv, fixed_argc, is_vararg);
    if (!fresh && !ffi_arg_allocates(c, argv[ai])) continue;
    nalloc++;
    nfresh += fresh;
  }
  return nfresh && nalloc >= 2;
}

/* Move the converted FFI argument at call->p + at out to the temp _b<tb>_<ai>
   of C type ctype, declared in pre ahead of the call, rooting it for the
   call when it is a String (root_str) that Ruby code run by the call could
   collect. */
/* An `offload: true` call (FfiFunc.offload): `call` is the plain call text,
   `callee(arg, ...)`. Its arguments go into a struct of the spec types,
   which a thunk at file scope (in g_procs) passes to the callee on an
   offload thread (sp_offload_call), keeping the answer and errno there for
   the caller; pre/base/hold/rel are the temp form's pieces, as for a
   blocking call. */
static void ffi_emit_offload(Compiler *c, int fi, const char *call, const char *ret_spec, int is_void_ret,
                             int fixed_argc, Buf *out, const char *pre, const char *base, const char *hold,
                             const char *rel) {
  static int seq;
  int n = ++seq;
  const char *lp = strchr(call, '(');
  size_t clen = lp ? (size_t)(lp - call) : strlen(call);
  /* the arguments: the text between the call's parentheses, split at its
     top-level commas */
  const char *args = lp ? lp + 1 : "";
  size_t alen = strlen(args);
  if (alen && args[alen - 1] == ')') alen--;
  Buf init; memset(&init, 0, sizeof init);
  int depth = 0, nargs = 0;
  size_t start = 0;
  for (size_t i = 0; i <= alen; i++) {
    char ch = i < alen ? args[i] : ',';
    if (ch == '(' || ch == '[' || ch == '{') depth++;
    else if (ch == ')' || ch == ']' || ch == '}') depth--;
    else if (ch == '"' || ch == '\'') {
      char q = ch;
      for (i++; i < alen && args[i] != q; i++) if (args[i] == '\\') i++;
    }
    else if (ch == ',' && depth == 0) {
      if (i > start || i < alen) {
        if (nargs) buf_puts(&init, ", ");
        buf_printf(&init, "%.*s", (int)(i - start), args + start);
        nargs++;
      }
      start = i + 1;
    }
  }
  if (nargs != fixed_argc) nargs = fixed_argc;
  Buf *g = &g_procs;
  buf_printf(g, "struct _sp_off%d_s { ", n);
  for (int ai = 0; ai < fixed_argc; ai++) buf_printf(g, "%s a%d; ", ffi_c_type(c->ffi_funcs[fi].args[ai]), ai);
  if (!is_void_ret) buf_printf(g, "%s r; ", ffi_c_type(ret_spec));
  buf_printf(g, "int e; };\nstatic void _sp_off%d(void *p_) {\n  struct _sp_off%d_s *p = (struct _sp_off%d_s *)p_;\n  ", n, n, n);
  if (!is_void_ret) buf_puts(g, "p->r = ");
  buf_printf(g, "%.*s(", (int)clen, call);
  for (int ai = 0; ai < fixed_argc; ai++) buf_printf(g, "%sp->a%d", ai ? ", " : "", ai);
  buf_puts(g, ");\n  p->e = errno;\n}\n");
  buf_printf(out, "({ %s%s%sstruct _sp_off%d_s _o%d = { %s%s0 }; sp_offload_call(_sp_off%d, &_o%d); errno = _o%d.e; %s",
             pre ? pre : "", base ? base : "", hold ? hold : "", n, n, init.p ? init.p : "", init.p ? ", " : "",
             n, n, n, rel ? rel : "");
  if (!is_void_ret) buf_printf(out, "_o%d.r; })", n);
  else buf_puts(out, "(void)0; })");
  free(init.p);
}

static void ffi_arg_to_temp(Buf *call, size_t at, Buf *pre, const char *ctype, int tb, int ai, int root_str) {
  buf_printf(pre, "%s _b%d_%d = %s; ", ctype, tb, ai, call->p + at);
  if (root_str)
    buf_printf(pre, "SP_GC_ROOT_STR(_b%d_%d); ", tb, ai);
  buf_erase(call, at, call->len - at);
  buf_printf(call, "_b%d_%d", tb, ai);
}

/* Hold the converted String argument at call->p + at where it stands in the
   call, in a slot _bs<tb>_<ai> declared in pre and rooted ahead of the call.
   The argument keeps its place, so the arguments run in the order the C
   compiler ran them in. */
static void ffi_arg_hold(Buf *call, size_t at, Buf *pre, int tb, int ai) {
  Buf arg; memset(&arg, 0, sizeof arg);
  buf_puts(&arg, call->p + at);
  buf_erase(call, at, call->len - at);
  buf_printf(pre, "const char *_bs%d_%d = NULL; SP_GC_ROOT_STR(_bs%d_%d); ", tb, ai, tb, ai);
  buf_printf(call, "(_bs%d_%d = %s)", tb, ai, arg.p);
  free(arg.p);
}

/* Does call `call`, `obj.x = v` (receiver class arc, writer base name
   `x`), reach the field of an attr writer, rather than an explicit `def x=` at an
   equal-or-more-derived class? The class that defines the writer in *defc,
   or -1 for the receiver's own. CRuby: attr_accessor defines an ordinary
   writer method. Both as the plan answers the call: the writer where an
   attr_writer of the name has run at it, the def it binds. */
static int attr_writer_field(Compiler *c, int call, int arc, const char *base, const char *name, int *defc) {
  MethodLookup ml = { .def_class = -1 }, wml = { .def_class = -1 };
  int awins = call_attr_target(c, call, arc, base, CT_ATTR | CT_WRITER, &wml);
  *defc = awins ? wml.def_class : -1;
  if (awins && call_target(c, call, arc, name, 0, &ml) >= 0) {
    for (int k = arc; k >= 0; k = c->classes[k].parent) {
      if (k == ml.def_class) { awins = 0; break; }
      if (k == *defc) { awins = 1; break; }
    }
  }
  return awins;
}

/* The classes that define call `call`'s writer wn (`x=`, base name base)
   themselves, as a boxed receiver's dispatch reaches them: their count, and for the last
   one its explicit `def x=` in *mi, or -1 and its class in *cls for an attr
   writer or a Struct member. */
static int boxed_writer_defs(Compiler *c, int call, const char *wn, const char *base, int *mi, int *cls) {
  int found = 0;
  *mi = -1; *cls = -1;
  for (int k = 0; k < c->nclasses; k++) {
    int m = call_target(c, call, k, wn, CT_OWN, NULL), dc;
    if (m >= 0) { found++; *mi = m; *cls = k; }
    else if (attr_writer_field(c, call, k, base, wn, &dc) && (dc < 0 || dc == k)) { found++; *mi = -1; *cls = k; }
  }
  return found;
}

/* The ivar slot of an attribute assignment `obj.x = v` of one plain value
   that an attr writer makes: its class in *cid and ivar index in *iv, or 0
   for any other call. The assignment's value is v itself (the slot's String
   too, under --share-strings: repr_write_share). */
int attr_assign_slot(Compiler *c, int id, int *cid, int *iv) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver"), argc = 0;
  const int *argv = call_args(nt, id, &argc);
  if (recv < 0 || argc != 1 || nt_ref(nt, id, "block") >= 0 || !call_is_setter_assign(nt, id) ||
      nt_kind(nt, argv[0]) == NK_SplatNode || nt_kind(nt, argv[0]) == NK_KeywordHashNode ||
      nt_kind(nt, argv[0]) == NK_BlockArgumentNode)
    return 0;
  TyKind rt = repr_of(c, recv).as_ty;
  size_t ln = strlen(name);
  char base[256], ivn[258];
  if (ln - 1 >= sizeof base) return 0;
  memcpy(base, name, ln - 1);
  base[ln - 1] = '\0';
  /* --share-strings: a boxed receiver is dispatched on its class
     (emit_boxed_writer_arms); where one class has the writer, an attr
     writer or a Struct member, the slot is that class's */
  if ((rt == TY_POLY || rt == TY_UNKNOWN)) {
    int wmi, wcls;
    if (boxed_writer_defs(c, id, name, base, &wmi, &wcls) != 1 || wmi >= 0) return 0;
    snprintf(ivn, sizeof ivn, "@%s", base);
    *cid = wcls;
    *iv = comp_ivar_index(&c->classes[wcls], ivn);
    return *iv >= 0;
  }
  if (!ty_is_object(rt)) return 0;
  int defc;
  if (!attr_writer_field(c, id, ty_object_class(rt), base, name, &defc)) return 0;
  snprintf(ivn, sizeof ivn, "@%s", base);
  *cid = defc < 0 ? ty_object_class(rt) : defc;
  *iv = comp_ivar_index(&c->classes[*cid], ivn);
  return *iv >= 0;
}

/* The ivar slot of an attribute's `obj.x ||= v` or `obj.x &&= v` (node id)
   that reads and stores the field itself: the reader and the writer are
   both attr accessors the caller may call. Its class in *cid and ivar index
   in *iv, or 0 for any other node: a half written out is called and one the
   caller may not call raises (emit_call_or_write_via_methods), and a
   receiver of no one class takes the two calls (desugar_call_or_write_reopen).
   The write's value is what the field holds after it (the slot's String
   too, under --share-strings: repr_write_share). The receiver's class is
   read off its Repr's stored type, which is the node's type itself
   (repr_of sets as_ty from comp_ntype and nothing else): the type the
   write's emitter reads for the field it stores through, so the field
   named here is that one. */
int attr_orw_slot(Compiler *c, int id, int *cid, int *iv) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, id);
  int recv = nt_ref(nt, id, "receiver");
  const char *attr = nt_str(nt, id, "name");
  if ((k != NK_CallOrWriteNode && k != NK_CallAndWriteNode) || recv < 0 || !attr || nt_ref(nt, id, "value") < 0) return 0;
  TyKind rt = repr_of(c, recv).as_ty;
  char wn[300], ivn[300];
  if (!ty_is_object(rt) || (size_t)snprintf(wn, sizeof wn, "%s=", attr) >= sizeof wn) return 0;
  int rc = ty_object_class(rt);
  if (!call_attr_target(c, -1, rc, attr, 0, NULL) || !call_attr_target(c, -1, rc, attr, CT_WRITER, NULL))
    return 0;
  if (!nt_ignore_visibility(nt, id) && (method_vis_for_caller(c, id, rc, attr) != SP_VIS_PUBLIC ||
                                        method_vis_for_caller(c, id, rc, wn) != SP_VIS_PUBLIC))
    return 0;
  snprintf(ivn, sizeof ivn, "@%s", attr);
  *cid = rc;
  *iv = comp_ivar_index(&c->classes[rc], ivn);
  return *iv >= 0;
}

/* Is call id an attribute assignment of one plain String to an explicit
   `def x=(v)` (one required parameter, the one method the call reaches)?
   Its value is the String the writer was handed, as the handle it is a
   name of, whatever the writer returns (call_is_setter_assign). */
int user_assign_handle(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver"), argc = 0;
  const int *argv = call_args(nt, id, &argc);
  if (recv < 0 || argc != 1 || argv[0] < 0 || nt_ref(nt, id, "block") >= 0 || !call_is_setter_assign(nt, id) ||
      repr_of(c, argv[0]).kind == RK_BOXED ||
      (comp_ntype(c, argv[0]) != TY_STRING && comp_ntype(c, argv[0]) != TY_STRBUF))
    return 0;
  /* a boxed receiver is dispatched on its class, and its arms answer the
     handle the call was given (a safe-navigation link answers nil for a nil
     receiver) */
  TyKind rty = repr_of(c, recv).as_ty;
  if (rty == TY_POLY || rty == TY_UNKNOWN) {
    /* ...when user classes have the writer, through a safe-navigation
       link or a plain one: each arm stores the handle the call holds (an
       explicit writer's parameter takes it, or its bytes; an attr writer's
       field, emit_boxed_writer_arms), every explicit writer of one plain
       parameter. One attr writer or Struct member alone is
       attr_assign_slot's. */
    const char *wn = nt_str(nt, id, "name");
    size_t wl = wn ? strlen(wn) : 0;
    char base[256];
    int mi, wcls;
    if (wl < 2 || wl - 1 >= sizeof base) return 0;
    memcpy(base, wn, wl - 1);
    base[wl - 1] = '\0';
    int found = boxed_writer_defs(c, id, wn, base, &mi, &wcls);
    if (found == 0 || (found == 1 && mi < 0)) return 0;
    for (int k = 0; k < c->nclasses; k++) {
      int m = call_target(c, id, k, wn, CT_OWN, NULL);
      const Scope *w = m >= 0 ? &c->scopes[m] : NULL;
      if (w && !(w->nparams == 1 && w->rest_idx < 0 && w->kwrest_idx < 0 && !w->blk_param)) return 0;
    }
    return 1;
  }
  if (!ty_is_object(rty)) return 0;
  const CallPlan p = cplan_user(c, id);
  if (p.dispatch != CP_DIRECT || p.mi < 0) return 0;
  const Scope *m = &c->scopes[p.mi];
  return m->nparams == 1 && m->rest_idx < 0 && m->kwrest_idx < 0 && !m->blk_param;
}

/* Is call id an attribute assignment of one plain String to a native class's
   binding that keeps its argument (`native_share ... "keeps"`: StringIO#string=),
   where the --share-strings rule shares the String the object keeps? Its value
   is the String the binding was handed, as the handle it is a name of (the
   binding's handle form answers that handle). The binding, or NULL. */
const NativeMethod *native_assign_keeps(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver"), argc = 0;
  const int *argv = call_args(nt, id, &argc);
  if (recv < 0 || argc != 1 || nt_ref(nt, id, "block") >= 0 || !call_is_setter_assign(nt, id) ||
      repr_of(c, argv[0]).kind == RK_BOXED || (comp_ntype(c, argv[0]) != TY_STRING && comp_ntype(c, argv[0]) != TY_STRBUF))
    return NULL;
  TyKind rty = repr_of(c, recv).as_ty, at = comp_ntype(c, argv[0]);
  if (!ty_is_object(rty)) return NULL;
  /* (a class that has no binding that keeps its argument is the common answer) */
  int nk = comp_native_answer_class(c, ty_object_class(rty), nt_str(nt, id, "name"));
  if (nk < 0 || !c->classes[nk].native_share_keeps) return NULL;
  int nm = comp_native_method_find_typed(c, nk, nt_str(nt, id, "name"), 1, 0, &at);
  const NativeMethod *m = nm >= 0 ? &c->native_methods[nm] : NULL;
  return m && m->kind == 0 && (m->share & NSH_KEEPS) && m->share_csym && !m->rest && m->nargs == 1 ? m : NULL;
}

/* Does the subtree at n change local `name` in place (a mutator called on
   its read; not freeze)? */
/* (with share set, under --share-strings: a mutator called on a call that
   is handed `name` (`px.pick(name) << x`) changes the String the dispatch
   answers, which may be the one `name` holds) */
static int subtree_changes_local(const NodeTable *nt, int n, const char *name, int share) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_DefNode) return 0;
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, n, "name");
    int r = nt_ref(nt, n, "receiver");
    if (nm && r >= 0 && nt_kind(nt, r) == NK_LocalVariableReadNode && sp_streq(nt_str(nt, r, "name"), name) &&
        !is_freeze_family(nm) && (is_string_rebind_mutator(nm) || bop_name_mutates(nm, 0)))
      return 1;
    if (share && nm && r >= 0 && nt_kind(nt, r) == NK_CallNode && !is_freeze_family(nm) &&
        (is_string_rebind_mutator(nm) || bop_name_mutates(nm, 0)) && subtree_reads_local(nt, r, name))
      return 1;
  }
  for (int i = 0; i < nt_num_refs(nt, n); i++)
    if (subtree_changes_local(nt, nt_ref_at(nt, n, i), name, share)) return 1;
  for (int i = 0; i < nt_num_arrs(nt, n); i++) {
    int m = 0; const int *ids = nt_arr_at(nt, n, i, &m);
    for (int j = 0; j < m; j++) if (subtree_changes_local(nt, ids[j], name, share)) return 1;
  }
  return 0;
}

/* Does an explicit writer that call id can enter (cplan_entries) change
   its parameter in place? */
int writers_change_param(Compiler *c, int id) {
  int mis[CPT_MAX];
  int n = cplan_entries(c, id, mis, CPT_MAX);
  if (n < 0) return 1;
  for (int i = 0; i < n; i++) {
    const Scope *m = &c->scopes[mis[i]];
    if (m->nparams != 1 || !m->pnames[0] || subtree_changes_local(c->nt, m->body, m->pnames[0], 1)) return 1;
  }
  return 0;
}


/* The native setter returns the argument handle. A text consumer reads that
   handle after the store, when the assignment has finished. */
void emit_native_assign_read(Compiler *c, int id, const char *href, Buf *b) {
  if (repr_of(c, id).as_ty == TY_STRBUF) buf_puts(b, href);
  else buf_printf(b, "sp_strbuf_read(%s)", href);
}

/* The writer call of `obj.x = v`, whose value the caller supplies. Where
   the rule shares the String (shr) that value is the handle the writer was
   handed, so the call takes no value temp of its own (setter_value_open),
   which would hand the writer a copy. */
static void emit_setter_call_for_effect(Compiler *c, int id, int shr, Buf *b) {
  int saved = g_setter_stmt_id;
  if (shr) g_setter_stmt_id = id;
  g_setter_value_inner++;
  emit_call_body(c, id, b);
  g_setter_value_inner--;
  g_setter_stmt_id = saved;
}

/* An explicit `def x=(v)` reached as `obj.x = v` in value position: the
   expression's value is the right-hand side, as for every assignment, not
   what the writer's body returns. The generic call answered the body (a
   void, or a poly), and a block ending in `status.interrupt = true`
   handed that to a slot inference had typed from the right-hand side
   (#4516). A side-effect-free argument (a literal, a variable) is
   re-emitted after the call; any other is bound once to a temporary local
   that the call reads. Returns 0 where the argument has no type yet. */
static int emit_setter_assign_value(Compiler *c, int id, const int *argv, Buf *b) {
  const NodeTable *nt = c->nt;
  NodeKind ak = nt_kind(nt, argv[0]);
  int simple = (ak == NK_IntegerNode || ak == NK_FloatNode ||
                       ak == NK_TrueNode || ak == NK_FalseNode ||
                       ak == NK_NilNode || ak == NK_SymbolNode ||
                       ak == NK_StringNode || ak == NK_LocalVariableReadNode ||
                       ak == NK_InstanceVariableReadNode || ak == NK_SelfNode);
  TyKind at = repr_of(c, argv[0]).as_ty;
  /* --share-strings: where the rule shares the String (shr), the
     writer is handed its handle, not a copy of its bytes, and where
     the value is taken as the handle it is that handle (hv) */
  Repr hr = repr_of(c, id);
  int shr = user_assign_handle(c, id), hv = shr && (hr.handle || hr.demand);
  if (simple) {
    buf_puts(b, "({ (void)(");
    emit_setter_call_for_effect(c, id, shr, b);
    buf_puts(b, "); ");
    if (shr) {
      Buf hb; memset(&hb, 0, sizeof hb);
      emit_strbuf_handle_of(c, argv[0], &hb);
      if (hv) buf_puts(b, hb.p);
      else emit_strbuf_node_read(c, id, hb.p, b);
      free(hb.p);
    }
    /* the value with its nil where the node answers an oint (a
       parameter that may hold a nil Integer, as a method returning
       the assignment takes it, #8569) */
    else if (oint_kind(at) && node_is_oint(c, id)) emit_oint_expr(c, argv[0], at, b);
    else emit_expr(c, argv[0], b);
    buf_puts(b, "; })");
    return 1;
  }
  if (shr) at = TY_STRBUF;
  /* (not a nil, whose C type is void: no temporary holds it) */
  if (at != TY_UNKNOWN && at != TY_VOID && at != TY_NIL) {
    Scope *esc = comp_scope_of(c, id);
    int saved0_arg = argv[0];
    if (esc) {
      char svn[32]; snprintf(svn, sizeof svn, "__sv%d", ++g_tmp);
      LocalVar *lv = scope_local_intern(esc, svn);
      lv_set_storage_type(lv, at);
      { lv->str_shared = shr; comp_touch_scope(lv->owner); }
      /* the temporary holds the argument's value, nil included: an
         Integer one that can be nil (`r.x = h[k]&.to_i`) keeps the
         slot's nil, or the setter's -2^63 check reads it as -2^63 */
      lv->nullable_int = (at == TY_INT || at == TY_FLOAT) && nullable_int_value(c, saved0_arg);
      int rd = nt_new_local_read((NodeTable *)nt, svn);
      comp_grow_node_arrays(c);
      c->nscope[rd] = c->nscope[id];
      comp_set_ntype(c, rd, at);
      int saved0 = argv[0];
      int argsn = nt_ref(nt, id, "arguments");
      int one[1] = { rd };
      /* the local is declared in the prelude, ahead of whatever the
         call's own emission hoists there (its arguments included) */
      Buf *decl = g_pre ? g_pre : b;
      /* the argument's own prelude (a block-taking call's loop) goes
         ahead of the declaration, not into the middle of it */
      Buf apre; memset(&apre, 0, sizeof apre);
      Buf aval; memset(&aval, 0, sizeof aval);
      /* a temporary that can hold nil takes the argument's oint form */
      int sv_oint = slot_is_oint(lv);
      { Buf *sv_pre = g_pre; g_pre = &apre;
        if (shr) emit_strbuf_handle_of(c, saved0, &aval);
        else if (sv_oint) emit_oint_expr(c, saved0, at, &aval);
        else emit_one_arg(c, saved0, 0, &aval);
        g_pre = sv_pre; }
      if (!g_pre) buf_puts(b, "({ ");
      if (apre.p) buf_puts(decl, apre.p);
      if (g_pre) emit_indent(g_pre, g_indent);
      if (sv_oint) buf_puts(decl, oint_ctype(at)); else emit_ctype(c, at, decl);
      buf_printf(decl, " lv_%s = %s; ", svn, aval.p ? aval.p : "0");
      free(apre.p); free(aval.p);
      /* a poly temporary is an sp_RbVal, and its root is the RbVal
         kind -- needs_root() answers yes for TY_POLY too, so that
         test has to come second, or the plain root reads the
         RbVal's tag word as an object pointer at the next mark */
      if (at == TY_POLY) buf_printf(decl, "SP_GC_ROOT_RBVAL(lv_%s); ", svn);
      else if (needs_root(at) && !comp_ty_value_obj(c, at)) buf_printf(decl, "SP_GC_ROOT(lv_%s); ", svn);
      if (g_pre) { buf_puts(g_pre, "\n"); buf_puts(b, "({ "); }
      /* (a swap the table undoes: the load record places the read and is
         not built again, as it was for every such setter) */
      int held_n = 0;
      int *held = nt_node_swap_arr((NodeTable *)nt, argsn, "arguments", one, 1, &held_n);
      buf_puts(b, "(void)(");
      emit_setter_call_for_effect(c, id, shr, b);
      buf_puts(b, "); ");
      nt_node_restore_arr((NodeTable *)nt, argsn, "arguments", held, held_n);
      /* the assignment's value is the argument as written, nil
         included: its oint where the consumer takes one */
      if (shr && !hv) {
        char sref[40]; snprintf(sref, sizeof sref, "lv_%s", svn);
        emit_strbuf_node_read(c, id, sref, b);   /* the handle's read */
      }
      else if (sv_oint && !(node_is_oint(c, id) || repr_of(c, id).kind == RK_OPT))
        buf_printf(b, "%s(lv_%s)", oint_arg(at), svn);
      else buf_printf(b, "lv_%s", svn);
      buf_puts(b, "; })");
      for (int k = esc->nlocals - 1; k >= 0; k--)
        if (sp_streq(esc->locals[k].name, svn)) {
          memmove(&esc->locals[k], &esc->locals[k + 1], sizeof(LocalVar) * (size_t)(esc->nlocals - k - 1));
          esc->nlocals--;
          scope_locals_removed(esc);
          comp_touch_scope(esc->idx);
          break;
        }
      return 1;
    }
  }
  return 0;
}

/* `Klass.x = v` through the class's own writer `def self.x=(v)`, by a
   constant or by self in a class method: an assignment too, so its value
   is v as written, as an instance writer's is. The class-method call
   answered the writer's body. Asked by emit_call_held. */
int emit_cmethod_setter_assign(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  int argc; const int *argv = call_args(nt, id, &argc);
  /* (a statement has no reader for the value: emit_stmt marks it) */
  if (g_setter_value_inner || id == g_setter_stmt_id || argc != 1 || !name || nt_ref(nt, id, "block") >= 0 ||
      nt_kind(nt, argv[0]) == NK_SplatNode || !call_is_setter_assign(nt, id) ||
      !(name[0] == '_' || (name[0] >= 'a' && name[0] <= 'z') || (name[0] >= 'A' && name[0] <= 'Z')))
    return 0;
  const CallPlan pl = cplan_user(c, id);
  if (pl.mi < 0 || pl.via != UC_CMETH || !c->scopes[pl.mi].is_cmethod) return 0;
  return emit_setter_assign_value(c, id, argv, b);
}

/* JSON.parse's options hash `kwh` asks for `object_class: OpenStruct`, with
   ostruct required: every object of the document is then an OpenStruct,
   deep, as CRuby's parser makes it (sp_json_ostructify). Other non-default
   object_class values are refused. The class facts take the answer from here too
   (analyze_cls.c). */
int json_parse_ostruct_opts(Compiler *c, int kwh) {
  const NodeTable *nt = c->nt;
  if (kwh < 0 || (nt_kind(nt, kwh) != NK_KeywordHashNode && nt_kind(nt, kwh) != NK_HashNode)) return 0;
  int ocv = kwh_lookup(nt, kwh, "object_class");
  return ocv >= 0 && nt_kind(nt, ocv) == NK_ConstantReadNode && nt_str(nt, ocv, "name") &&
         sp_streq(nt_str(nt, ocv, "name"), "OpenStruct") && sp_feature_required("ostruct");
}

static void emit_json_parse_call(Compiler *c, const NativeFunc *nf, int argc, const int *argv, Buf *b) {
  if (argc == 1) {
    buf_printf(b, "%s(", nf->csym); emit_str_expr(c, argv[0], b); buf_puts(b, ")");
  } else {
    g_conv_emitted++; /* max_nesting may run a user conversion */
    int t = ++g_tmp;
    buf_printf(b, "({ const char *_t%d = ", t); emit_str_expr(c, argv[0], b);
    buf_printf(b, "; SP_GC_ROOT_STR(_t%d); sp_json_parse_options(_t%d, ", t, t); emit_boxed(c, argv[1], b);
    buf_printf(b, ", %d); })", json_parse_ostruct_opts(c, argv[1]));
  }
}

/* a call on a module or a class: native and FFI functions, singleton accessors, a writer in an instance_eval block, class methods */
int emit_call_cmethod_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  /* native binding dispatch (Path B): Module.func(...) where Module declared
     native_func. Emit a direct C call to the declared symbol, passing each arg
     in its runtime representation (any -> boxed sp_RbVal, string -> sp_Str*,
     int/float/bool -> the scalar). No FFI boxing. */
  if (recv >= 0) {
    NodeKind rty_nv_k = nt_kind(nt, recv);
    const char *nvmod = NULL;
    if (rty_nv_k == NK_ConstantReadNode || rty_nv_k == NK_ConstantPathNode)
      nvmod = key_name(c, recv);
    int nvi = nvmod ? comp_native_find(c, nvmod, name) : -1;
    if (nvi >= 0) {
      const char *feat = c->native_funcs[nvi].feat;
      if (!feat || !feat[0] || sp_feature_enabled(feat)) {
        NativeFunc *nf = &c->native_funcs[nvi];
        /* Borrowed C returns are copied into a Ruby String before the
           provider's next call. Binary bindings publish the byte count. */
        int nv_cstr_ret = sp_streq(nf->ret, "cstring");
        int nv_bin_ret = sp_streq(nf->ret, "cbinstr");
        int bytes = (nv_cstr_ret || nv_bin_ret) && repr_of(c, id).as_ty != TY_STRBUF;
        int nv_bin_tmp = nv_bin_ret ? ++g_tmp : 0;
        /* Evaluate JSON's options once, including max_nesting and dynamic
           symbolize_names. OpenStruct still needs its known class here. */
        if (sp_streq(nvmod, "JSON") && sp_streq(name, "parse") && argc >= 1 && argc <= 2) {
          int ostruct = argc == 2 && json_parse_ostruct_opts(c, argv[1]);
          if (ostruct) buf_puts(b, "sp_json_ostructify(");
          emit_json_parse_call(c, nf, argc, argv, b);
          if (ostruct) buf_puts(b, ")");
          return 1;
        }
        /* JSON.generate and JSON.pretty_generate take runtime options. */
        if (sp_streq(nvmod, "JSON") && (sp_streq(name, "generate") || sp_streq(name, "pretty_generate")) &&
            argc == 2) {
          g_conv_emitted++;
          int t = ++g_tmp;
          buf_printf(b, "({ sp_RbVal _t%d = ", t); emit_boxed(c, argv[0], b);
          buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_json_generate_options(_t%d, ", t, t); emit_boxed(c, argv[1], b);
          buf_printf(b, ", %d); })", sp_streq(name, "pretty_generate"));
          return 1;
        }
        if (bytes) buf_puts(b, "sp_strbuf_read(");
        if (nv_cstr_ret) buf_puts(b, "sp_String_from_cstr(");
        /* Sequence the call before the sp_ffi_bin_len read: C leaves argument
           evaluation order unspecified, so bind the result to a temp first. */
        if (nv_bin_ret) buf_printf(b, "({ const char *_t%d = ", nv_bin_tmp);
        buf_puts(b, nf->csym); buf_puts(b, "(");
        for (int ai = 0; ai < nf->nargs && ai < argc; ai++) {
          if (ai) buf_puts(b, ", ");
          const char *spec = nf->args[ai];
          /* the typed-slot emitters carry the implicit conversion protocol
             (poly unboxing, #to_str / #to_int, nil / bool TypeError):
             Base64.encode64(nil) answered "" and JSON.parse(nil) parsed "" */
          if (sp_streq(spec, "any")) emit_boxed(c, argv[ai], b);
          else if (sp_streq(spec, "string")) emit_str_expr(c, argv[ai], b);
          else if (sp_streq(spec, "int")) emit_int_expr(c, argv[ai], b);
          /* a :float, :bool or :string? from a value of any representation
             (a boxed parameter of the def that stands for the function when
             the module is held as a value), as a native class's binding
             takes it */
          else if (emit_native_value_arg(c, spec, argv[ai], b)) ;
          else emit_expr(c, argv[ai], b);
        }
        buf_puts(b, ")");
        if (nv_cstr_ret) buf_puts(b, ")");
        if (nv_bin_ret)
          buf_printf(b, "; sp_String_from_cbinstr(_t%d, sp_ffi_bin_len); })", nv_bin_tmp);
        if (bytes) buf_puts(b, ")");
        return 1;
      }
    }
  }

  /* FFI call dispatch: Module.func(...) where Module declared ffi_func */
  if (recv >= 0) {
    NodeKind rty_ffi_k = nt_kind(nt, recv);
    const char *rcmod = NULL;
    if (rty_ffi_k == NK_ConstantReadNode)
      rcmod = key_name(c, recv);
    else if (rty_ffi_k == NK_ConstantPathNode)
      rcmod = key_name(c, recv);
    if (rcmod) {
      int fi = -1;
      for (int ffi_i = 0; ffi_i < c->n_ffi_funcs; ffi_i++)
        if (sp_streq(c->ffi_funcs[ffi_i].mod, rcmod) && sp_streq(c->ffi_funcs[ffi_i].name, name)) {
          fi = ffi_i; break;
        }
      if (fi >= 0) {
        const char *ret_spec = c->ffi_funcs[fi].ret;
        int is_void_ret = sp_streq(ret_spec, "void");
        int is_ptr_ret  = sp_streq(ret_spec, "ptr");
        int is_str_ret  = sp_streq(ret_spec, "str");
        int is_binstr_ret = sp_streq(ret_spec, "binstr");
        int call_argc = c->ffi_funcs[fi].nargs;
        /* A function taking an ffi_callback is called through its own extern
           like any other (codegen.c). The callback may run Ruby, whether the
           call is blocking or not: its trampoline sees to the world. */
        int takes_cb = 0;
        for (int hi = 0; hi < call_argc; hi++)
          if (ffi_find_callback(c, rcmod, c->ffi_funcs[fi].args[hi]) >= 0) { takes_cb = 1; break; }
        /* A trailing :varargs spec: the declared specs cover only the fixed
           leading args; every extra actual arg is passed through with C's
           default argument promotions. A variadic function with fixed args
           has its own `...` extern under the private name (codegen.c); one
           with none has no extern, and the call casts the header-declared symbol to a variadic function pointer --
           `((ret (*)(...))name)`. Neither carries a `format` attribute, so gcc
           does not format-check the call. */
        int is_vararg = call_argc > 0 && sp_streq(c->ffi_funcs[fi].args[call_argc - 1], "varargs");
        int fixed_argc = is_vararg ? call_argc - 1 : call_argc;
        /* `blocking: true`: the arguments are evaluated into temps first (they
           may allocate, or run Ruby), then the worker leaves the world for
           the call itself and comes back for the return. A variadic function
           keeps the plain call. */
        int blocking = c->ffi_funcs[fi].blocking && !is_vararg;
        /* An IO::Buffer in a pointer slot hands C its base address. The
           buffer is evaluated in argument order into a rooted temp, and its
           base is taken once every argument has run (a later one may resize
           it), so a call carrying one takes the temp form too. A boxed
           pointer argument asks at run time once the program loads the
           class. A user-class instance has no address C can use; a native
           class's struct is its package's to hand over. */
        int iob_cls = ffi_iobuffer_class(c);
        int iob_temps = 0;
        for (int ai = 0; ai < fixed_argc && ai < argc; ai++) {
          const FfiSpecInfo *psi = ffi_spec_lookup(c->ffi_funcs[fi].args[ai]);
          if (!psi || !sp_streq(psi->c_type, "void *")) continue;
          Repr par = repr_of(c, argv[ai]);
          TyKind pat = par.as_ty;
          /* a boxed argument that may be a buffer takes the same ordered,
             rooted temp, its address taken after every argument has run */
          if (par.kind == RK_BOXED && iob_cls >= 0) { iob_temps = 1; continue; }
          if (!ty_is_object(pat)) continue;
          if (ty_object_class(pat) == iob_cls) { iob_temps = 1; continue; }
          if (!c->classes[ty_object_class(pat)].is_native_class)
            unsupported(c, argv[ai], "ffi pointer argument (a Ruby object has no C address; pass an IO::Buffer, a String or a :ptr value)");
        }
        /* Hold several String arguments through evaluation of the later
           ones, as with the rooted pointer arguments. */
        int nstr_args = 0;
        for (int ai = 0; ai < fixed_argc && ai < argc; ai++) {
          if (!ffi_spec_is_str(c->ffi_funcs[fi].args[ai])) continue;
          /* the same test the read of a shared-mutable slot makes */
          int vsm = view_push_repr(c, argv[ai], VR_STRBUF_BOX, 1);
          if (strbuf_slot_has(c, argv[ai])) nstr_args++;
          view_pop(c, vsm);
        }
        /* A call that can run Ruby code -- it is handed an ffi_callback, the
           program has one a C function may call back from an earlier call, or
           it is a blocking call other threads run beside -- can collect a
           String argument's copy while C reads it: nothing else holds the
           copy. Such a call moves its String arguments out to temps rooted
           for the call; a literal, static data, needs no root and on its own
           asks for none. */
        int root_strs = 0;
        if (takes_cb || blocking || c->n_ffi_callbacks > 0)
          for (int ai = 0; ai < argc && !root_strs; ai++)
            root_strs = (ai < fixed_argc ? ffi_spec_is_str(c->ffi_funcs[fi].args[ai])
                                         : is_vararg && comp_ntype(c, argv[ai]) == TY_STRING) &&
                        ffi_str_arg_collectable(c, argv[ai]);
        int use_temps = blocking || iob_temps || nstr_args >= 2 || root_strs;
        /* So can a sibling argument that allocates, with no Ruby code in
           sight: a String made where it stands in the call (a handle's copy,
           a call's answer) is held by the C argument list alone. Each such
           String is rooted where it stands -- its temp when the call takes
           the temp form, else a slot it is assigned to in its own place --
           and no argument moves: they run in the order they ran in. */
        int hold_strs = !root_strs && ffi_str_arg_beside_alloc(c, fi, argc, argv, fixed_argc, is_vararg);
        Buf pre_buf; memset(&pre_buf, 0, sizeof pre_buf);
        Buf base_buf; memset(&base_buf, 0, sizeof base_buf);
        /* blocking: the buffers are locked across the call (hold after every
           base is taken, since taking one may raise) and released after it */
        Buf hold_buf; memset(&hold_buf, 0, sizeof hold_buf);
        Buf rel_buf; memset(&rel_buf, 0, sizeof rel_buf);
        int tb = use_temps || hold_strs ? ++g_tmp : 0;
        /* Build the raw C call */
        Buf call_buf; memset(&call_buf, 0, sizeof call_buf);
        if (is_vararg && fixed_argc == 0) {
          buf_printf(&call_buf, "((%s (*)(", ffi_c_type(ret_spec));
          for (int ai = 0; ai < fixed_argc; ai++) {
            if (ai) buf_puts(&call_buf, ", ");
            buf_puts(&call_buf, ffi_c_type(c->ffi_funcs[fi].args[ai]));
          }
          if (fixed_argc) buf_puts(&call_buf, ", ");
          buf_printf(&call_buf, "...))%s)", c->ffi_funcs[fi].csym ? c->ffi_funcs[fi].csym : c->ffi_funcs[fi].name);
        }
        else ffi_extern_name(c, fi, &call_buf);   /* the asm-labelled extern (codegen.c) */
        buf_puts(&call_buf, "(");
        for (int ai = 0; ai < fixed_argc && ai < argc; ai++) {
          if (ai) buf_puts(&call_buf, ", ");
          const char *spec = c->ffi_funcs[fi].args[ai];
          Repr ar = repr_of(c, argv[ai]);
          TyKind at = ar.as_ty;
          int cbidx = ffi_find_callback(c, rcmod, spec);
          if (cbidx >= 0) { emit_ffi_callback_arg(c, cbidx, argv[ai], &call_buf); continue; }
          size_t arg_at = call_buf.len;   /* the converted argument, for the temp form */
          const FfiSpecInfo *asi = ffi_spec_lookup(spec);
          int ptr_slot = asi && sp_streq(asi->c_type, "void *");
          int iob_writing = !sp_streq(spec, "buffer_in");
          if (ptr_slot && iob_cls >= 0 && (at == ty_object(iob_cls) || (ar.kind == RK_BOXED && use_temps))) {
            buf_printf(&base_buf, "void * _bs%d_%d = NULL; SP_GC_ROOT(_bs%d_%d); ", tb, ai, tb, ai);
            if (ar.kind == RK_BOXED) {
              buf_printf(&pre_buf, "sp_RbVal _bk%d_%d = ", tb, ai);
              emit_expr(c, argv[ai], &pre_buf);
              buf_printf(&pre_buf, "; SP_GC_ROOT_RBVAL(_bk%d_%d); ", tb, ai);
              /* a user-class instance has no C address: refused here, as the
                 typed argument is refused while compiling, rather than
                 handing C the object to write over */
              buf_printf(&pre_buf, "if (_bk%d_%d.tag == SP_TAG_OBJ && _bk%d_%d.cls_id >= 0 && "
                                   "_bk%d_%d.cls_id < (sp_int)sizeof sp_ffi_user_cls && sp_ffi_user_cls[_bk%d_%d.cls_id]) "
                                   "sp_raise_cls(\"TypeError\", sp_sprintf(\"no implicit conversion of %%s into a C pointer\", "
                                   "sp_poly_class_name(_bk%d_%d))); ",
                         tb, ai, tb, ai, tb, ai, tb, ai, tb, ai);
              buf_printf(&base_buf, "void * _b%d_%d = sp_IOBuffer_ffi_ptr(_bk%d_%d, %d, %d, &_bs%d_%d); ",
                         tb, ai, tb, ai, iob_cls, iob_writing, tb, ai);
              buf_printf(&hold_buf, "sp_int _bh%d_%d = sp_IOBuffer_ffi_hold_v(_bk%d_%d, %d); ", tb, ai, tb, ai, iob_cls);
              buf_printf(&rel_buf, "sp_IOBuffer_ffi_release_v(_bk%d_%d, %d, _bh%d_%d); ", tb, ai, iob_cls, tb, ai);
            }
            else {
              buf_printf(&pre_buf, "sp_IOBuffer *_bk%d_%d = ", tb, ai);
              emit_expr(c, argv[ai], &pre_buf);
              buf_printf(&pre_buf, "; SP_GC_ROOT(_bk%d_%d); ", tb, ai);
              buf_printf(&base_buf, "void * _b%d_%d = sp_IOBuffer_ffi_base(_bk%d_%d, %d, &_bs%d_%d); ",
                         tb, ai, tb, ai, iob_writing, tb, ai);
              buf_printf(&hold_buf, "sp_int _bh%d_%d = sp_IOBuffer_ffi_hold(_bk%d_%d); ", tb, ai, tb, ai);
              buf_printf(&rel_buf, "sp_IOBuffer_ffi_release(_bk%d_%d, _bh%d_%d); ", tb, ai, tb, ai);
            }
            buf_printf(&call_buf, "_b%d_%d", tb, ai);
            continue;
          }
          if (ffi_spec_is_str(spec)) {
            if (at == TY_POLY) {
              /* a boxed String may be a shared handle (a mutable String boxed
                 as SP_BUILTIN_STRBUF), whose .v.s is the handle, not the
                 bytes; nil is FFI's NULL, anything else a TypeError (#5679) */
              buf_puts(&call_buf, "sp_poly_arg_str_or_null("); emit_expr(c, argv[ai], &call_buf); buf_puts(&call_buf, ")");
            }
            /* (one-String mode: a variable's String is its handle, and C is
               handed its live buffer only where no Ruby code can run during
               the call (mark_native_str_operands, strbuf_read_raw); a
               callback or a trap could grow the String and free the buffer,
               so elsewhere C reads a copy, as the default mode's read is) */
            else if (!c->strbuf_read_raw[argv[ai]] && strbuf_slot_has(c, argv[ai])) {
              buf_puts(&call_buf, "sp_str_dup(SP_STR_B("); emit_expr(c, argv[ai], &call_buf); buf_puts(&call_buf, "))");
            }
            else {
              /* An UNKNOWN argument lowers to the gate's raise token, an
                 sp_RbVal -- it cannot land raw in a const char* slot
                 (#3330). The raise diverges first, so coerce the dead
                 value to keep the C well-typed. */
              Buf fb; memset(&fb, 0, sizeof fb);
              emit_expr(c, argv[ai], &fb);
              const char *ft = fb.p ? fb.p : "";
              if (emitted_no_method(ft) ||
                  strncmp(ft, "(sp_raise_cls(", 14) == 0)
                buf_printf(&call_buf, "((void)(%s), (const char *)0)", ft);
              else buf_puts(&call_buf, ft);
              free(fb.p);
            }
          }
          else if (sp_streq(spec, "ptr")) {
            if (ar.kind == RK_BOXED) {
              buf_puts(&call_buf, "((void *)(");
              emit_expr(c, argv[ai], &call_buf);
              buf_puts(&call_buf, ").v.p)");
            }
            else {
              buf_puts(&call_buf, "((void *)(uintptr_t)(");
              emit_expr(c, argv[ai], &call_buf);
              buf_puts(&call_buf, "))");
            }
          }
          else if (sp_streq(spec, "float") || sp_streq(spec, "double")) {
            /* nil is no double: a boxed nil, or a slot holding its kind's
               nil, raises TypeError as the ffi gem's NUM2DBL does */
            emit_ffi_num_arg(c, argv[ai], at, spec, 1, &call_buf);
          }
          else if (sp_streq(spec, "int_array")) {
            /* Hand off element data, never the array struct pointer (which
               would pun the header / read boxed sp_RbVal tags as ints). */
            if (ar.elem == TY_INT)        { buf_puts(&call_buf, "sp_IntArray_ffi_data(");   emit_expr(c, argv[ai], &call_buf); buf_puts(&call_buf, ")"); }
            else if (ar.elem == TY_POLY)  { buf_puts(&call_buf, "sp_PolyArray_ffi_int_data("); emit_expr(c, argv[ai], &call_buf); buf_puts(&call_buf, ")"); }
            else if (ar.kind == RK_BOXED)        { buf_puts(&call_buf, "sp_ffi_int_array_data("); emit_expr(c, argv[ai], &call_buf); buf_puts(&call_buf, ")"); }
            /* anything else (an Array of another kind, nil) goes through the
               run-time check, boxed: a Float Array was cast to the int64 data
               pointer and its doubles read as integers (#9092) */
            else                           { buf_puts(&call_buf, "sp_ffi_int_array_data("); emit_boxed(c, argv[ai], &call_buf); buf_puts(&call_buf, ")"); }
          }
          else if (sp_streq(spec, "float_array")) {
            if (ar.elem == TY_FLOAT)      { buf_puts(&call_buf, "sp_FloatArray_ffi_data(");  emit_expr(c, argv[ai], &call_buf); buf_puts(&call_buf, ")"); }
            else if (ar.elem == TY_POLY)  { buf_puts(&call_buf, "sp_PolyArray_ffi_float_data("); emit_expr(c, argv[ai], &call_buf); buf_puts(&call_buf, ")"); }
            else if (ar.kind == RK_BOXED)        { buf_puts(&call_buf, "sp_ffi_float_array_data("); emit_expr(c, argv[ai], &call_buf); buf_puts(&call_buf, ")"); }
            else                           { buf_puts(&call_buf, "sp_ffi_float_array_data("); emit_boxed(c, argv[ai], &call_buf); buf_puts(&call_buf, ")"); }
          }
          else {
            /* integer-like: int, uint32, size_t, long, etc. A nil raises
               TypeError, as the ffi gem's NUM2INT does. */
            if (!ar.big) {
              emit_ffi_num_arg(c, argv[ai], at, spec, 0, &call_buf);
            }
            else {
              /* An overflow-promoted integer (e.g. a backoff computed by
                 repeated *2) arrives as sp_Bigint*. Narrow it to the C
                 integer the FFI arg expects, not the pointer value. */
              buf_puts(&call_buf, "(("); buf_puts(&call_buf, ffi_c_type(spec)); buf_puts(&call_buf, ")sp_bigint_to_int(");
              emit_expr(c, argv[ai], &call_buf); buf_puts(&call_buf, "))");
            }
          }
          int hold = hold_strs && ffi_str_arg_fresh(c, fi, ai, argv, fixed_argc, is_vararg);
          if (use_temps) {
            /* move the converted argument out to a temp ahead of the call */
            ffi_arg_to_temp(&call_buf, arg_at, &pre_buf, ffi_c_type(spec), tb, ai,
                            hold || (root_strs && ffi_spec_is_str(spec) && ffi_str_arg_collectable(c, argv[ai])));
          }
          else if (hold) ffi_arg_hold(&call_buf, arg_at, &pre_buf, tb, ai);
        }
        /* Extra variadic args: promote by inferred type (int->sp_int,
           float->double, str->const char*, ptr->void*). A poly-typed vararg
           has no compile-time C type to promote to, so reject it loudly.
           An Integer goes at the target's Integer width, sp_int, not at
           long long: on an ILP32 target a `%d` reads 4 bytes, and an 8-byte
           long long shifted every later vararg by 4 (a following `%s` then
           read an integer as a pointer). On LP64 sp_int is 8 bytes, as
           long long was, so the call is the same. */
        if (is_vararg) {
          for (int ai = fixed_argc; ai < argc; ai++) {
            if (ai) buf_puts(&call_buf, ", ");
            size_t arg_at = call_buf.len;
            TyKind at = comp_ntype(c, argv[ai]);
            if (at == TY_INT || at == TY_BOOL) {
              buf_puts(&call_buf, "((sp_int)("); emit_int_expr(c, argv[ai], &call_buf); buf_puts(&call_buf, "))");
            }
            else if (at == TY_FLOAT) {
              buf_puts(&call_buf, "((double)("); emit_expr(c, argv[ai], &call_buf); buf_puts(&call_buf, "))");
            }
            else if (at == TY_STRING) {
              emit_expr(c, argv[ai], &call_buf);
            }
            else {
              /* A poly (or otherwise non-scalar) vararg has no compile-time C
                 type -- int vs string is indistinguishable in a C varargs call,
                 so promoting it would be a silent-wrong. Reject loudly. */
              free(call_buf.p);
              unsupported(c, argv[ai], "ffi variadic argument (needs a concrete int/float/str type)");
              return 1;
            }
            /* behind the fixed arguments' temps, in order, when a String
               among them is rooted */
            if (root_strs)
              ffi_arg_to_temp(&call_buf, arg_at, &pre_buf,
                              at == TY_STRING ? "const char *" : at == TY_FLOAT ? "double" : "sp_int",
                              tb, ai, at == TY_STRING && ffi_str_arg_collectable(c, argv[ai]));
            else if (hold_strs && ffi_str_arg_fresh(c, fi, ai, argv, fixed_argc, is_vararg))
              ffi_arg_hold(&call_buf, arg_at, &pre_buf, tb, ai);
          }
        }
        buf_puts(&call_buf, ")");
        if (blocking && c->ffi_funcs[fi].offload) {
          /* `offload: true`: the call runs on another OS thread, the
             arguments and the answer in a struct the thunk reads and
             writes; the calling green thread waits as on I/O */
          if (is_vararg) unsupported(c, id, "ffi_func offload: true on a variadic function");
          Buf w; memset(&w, 0, sizeof w);
          ffi_emit_offload(c, fi, call_buf.p, ret_spec, is_void_ret, fixed_argc, &w,
                           pre_buf.p, base_buf.p, hold_buf.p, rel_buf.p);
          free(call_buf.p); call_buf = w;
        }
        else if (blocking) {
          /* the worker is out of the world for exactly the call */
          Buf w; memset(&w, 0, sizeof w);
          if (is_void_ret)
            buf_printf(&w, "({ %s%s%ssp_native_enter(); %s; sp_native_leave(); %s})",
                       pre_buf.p ? pre_buf.p : "", base_buf.p ? base_buf.p : "", hold_buf.p ? hold_buf.p : "",
                       call_buf.p, rel_buf.p ? rel_buf.p : "");
          else
            buf_printf(&w, "({ %s%s%s%s _b%d_r; sp_native_enter(); _b%d_r = %s; sp_native_leave(); %s_b%d_r; })",
                       pre_buf.p ? pre_buf.p : "", base_buf.p ? base_buf.p : "", hold_buf.p ? hold_buf.p : "",
                       ffi_c_type(ret_spec), tb, tb, call_buf.p, rel_buf.p ? rel_buf.p : "", tb);
          free(call_buf.p); call_buf = w;
        }
        else if (use_temps || hold_strs) {
          Buf w; memset(&w, 0, sizeof w);
          if (is_void_ret)
            buf_printf(&w, "({ %s%s%s; })", pre_buf.p ? pre_buf.p : "", base_buf.p ? base_buf.p : "", call_buf.p);
          else
            buf_printf(&w, "({ %s%s%s _b%d_r = %s; _b%d_r; })", pre_buf.p ? pre_buf.p : "",
                       base_buf.p ? base_buf.p : "", ffi_c_type(ret_spec), tb, call_buf.p, tb);
          free(call_buf.p); call_buf = w;
        }
        free(pre_buf.p);
        free(base_buf.p);
        free(hold_buf.p);
        free(rel_buf.p);
        if (is_void_ret) {
          buf_puts(b, "("); buf_puts(b, call_buf.p); buf_puts(b, ", (sp_int)0)");
        }
        else if (is_ptr_ret) {
          /* wrap the foreign void* in a poly sp_RbVal that the GC won't trace */
          buf_printf(b, "sp_box_foreign_ptr((void *)(%s))", call_buf.p);
        }
        else if (is_str_ret || is_binstr_ret) {
          int bytes = repr_of(c, id).as_ty != TY_STRBUF;
          if (bytes) buf_puts(b, "sp_strbuf_read(");
          if (is_str_ret) buf_printf(b, "sp_String_from_cstr(%s)", call_buf.p);
          else {
            /* Sequence the foreign call before reading its byte count. */
            int tp = ++g_tmp;
            buf_printf(b, "({ const char *_t%d = %s; sp_String_from_cbinstr(_t%d, sp_ffi_bin_len); })",
                       tp, call_buf.p, tp);
          }
          if (bytes) buf_puts(b, ")");
        }
        else {
          /* numeric / bool: cast to sp_int or sp_float */
          int ffi_ret_is_float = (sp_streq(ret_spec, "float") || sp_streq(ret_spec, "double"));
          if (ffi_ret_is_float) {
            buf_puts(b, "((sp_float)("); buf_puts(b, call_buf.p); buf_puts(b, "))");
          }
          else {
            buf_puts(b, "((sp_int)("); buf_puts(b, call_buf.p); buf_puts(b, "))");
          }
        }
        free(call_buf.p);
        return 1;
      }
      /* ffi_buffer access: Module.buf_name returns static char* as void* poly */
      {
        int bi = -1;
        for (int fbi = 0; fbi < c->n_ffi_bufs; fbi++)
          if (sp_streq(c->ffi_bufs[fbi].mod, rcmod) && sp_streq(c->ffi_bufs[fbi].name, name)) {
            bi = fbi; break;
          }
        if (bi >= 0) {
          buf_printf(b, "sp_box_foreign_ptr((void *)sp_ffi_buf_%s_%s)",
                     c->ffi_bufs[bi].mod, c->ffi_bufs[bi].name);
          return 1;
        }
      }
      /* ffi_read_* access: Module.reader_name(buf) */
      {
        int ri = -1;
        for (int fri = 0; fri < c->n_ffi_readers; fri++)
          if (sp_streq(c->ffi_readers[fri].mod, rcmod) && sp_streq(c->ffi_readers[fri].name, name)) {
            ri = fri; break;
          }
        if (ri >= 0 && argc >= 1) {
          const char *kind = c->ffi_readers[ri].kind;
          int off = c->ffi_readers[ri].offset;
          ffi_check_buffer_bounds(c, id, argv[0], kind, off, "read");
          /* The suffix names the load width; taking every one but i32 as a
             32-bit unsigned read meant a declared 1- or 2-byte field pulled in
             its neighbours, and a read at the last bytes of a buffer ran off
             the end of it (#3928). */
          const char *ctype = ffi_scalar_ctype(kind);
          if (!ctype) ctype = "uint32_t";
          if (argc >= 1) {
            if (kind && sp_streq(kind, "ptr")) {
              int rt3 = ++g_tmp;
              buf_printf(b, "({ void *_t%d = (*(void **)((char *)(", rt3);
              /* unbox a poly buffer to its void*; a non-poly arg (e.g. a
                 pointer passed as sp_int through a callback param) is cast
                 directly -- close its wrapping paren the same way .v.p does. */
              if (repr_of(c, argv[0]).kind == RK_BOXED) { emit_expr(c, argv[0], b); buf_puts(b, ").v.p"); }
              else { emit_expr(c, argv[0], b); buf_puts(b, ")"); }
              buf_printf(b, " + %d)); sp_box_foreign_ptr(_t%d); })", off, rt3);
            }
            else {
              /* `+ off` must apply to the char* (byte offset), not the typed
                 pointer (which would scale it by sizeof(elem)). */
              buf_printf(b, "((sp_int)(*(%s *)((char *)(", ctype);
              if (repr_of(c, argv[0]).kind == RK_BOXED) { emit_expr(c, argv[0], b); buf_puts(b, ").v.p"); }
              else { emit_expr(c, argv[0], b); buf_puts(b, ")"); }
              buf_printf(b, " + %d)))", off);
            }
          }
          return 1;
        }
      }
      /* ffi_struct accessors: Module.Name_new (alloc, boxed ptr),
         Module.Name_get_<f>(ptr) (read field, boxed by type),
         Module.Name_set_<f>(ptr, val) (write field, returns nil). */
      {
        int fsi, ffi;
        int fsm = ffi_struct_method(c, rcmod, name, &fsi, &ffi);
        if (fsm == FFI_SM_NEW) {
          buf_printf(b, "sp_box_foreign_ptr(calloc(1, sizeof(sp_ffi_struct_%s_%s)))",
                     c->ffi_structs[fsi].mod, c->ffi_structs[fsi].name);
          return 1;
        }
        if (fsm == FFI_SM_GET && argc >= 1) {
          const char *sm2 = c->ffi_structs[fsi].mod, *sn2 = c->ffi_structs[fsi].name;
          const char *spec = c->ffi_structs[fsi].fields[ffi].spec;
          const char *fname = c->ffi_structs[fsi].fields[ffi].name;
          TyKind rt2 = ffi_spec_to_ty(spec);
          buf_puts(b, rt2 == TY_POLY ? "sp_box_foreign_ptr((void *)("
                    : rt2 == TY_STRING ? "((const char *)("
                    : rt2 == TY_FLOAT ? "((sp_float)(" : "((sp_int)(");
          buf_printf(b, "((sp_ffi_struct_%s_%s *)", sm2, sn2);
          if (repr_of(c, argv[0]).kind == RK_BOXED) { buf_puts(b, "("); emit_expr(c, argv[0], b); buf_puts(b, ").v.p"); }
          else { buf_puts(b, "(void *)(uintptr_t)("); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
          buf_printf(b, ")->%s))", fname);
          return 1;
        }
        if (fsm == FFI_SM_SET && argc >= 2) {
          const char *sm2 = c->ffi_structs[fsi].mod, *sn2 = c->ffi_structs[fsi].name;
          const char *spec = c->ffi_structs[fsi].fields[ffi].spec;
          const char *fname = c->ffi_structs[fsi].fields[ffi].name;
          TyKind rt2 = ffi_spec_to_ty(spec);
          buf_printf(b, "(((sp_ffi_struct_%s_%s *)", sm2, sn2);
          if (repr_of(c, argv[0]).kind == RK_BOXED) { buf_puts(b, "("); emit_expr(c, argv[0], b); buf_puts(b, ").v.p"); }
          else { buf_puts(b, "(void *)(uintptr_t)("); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
          buf_printf(b, ")->%s = (%s)", fname, ffi_c_type(spec));
          if (rt2 == TY_POLY) {
            if (repr_of(c, argv[1]).kind == RK_BOXED) { buf_puts(b, "("); emit_expr(c, argv[1], b); buf_puts(b, ").v.p"); }
            else { buf_puts(b, "(void *)(uintptr_t)("); emit_expr(c, argv[1], b); buf_puts(b, ")"); }
          }
          else if (rt2 == TY_STRING) { buf_puts(b, "("); emit_str_expr(c, argv[1], b); buf_puts(b, ")"); }
          /* a float and a bool member convert as an ffi_func argument does: a
             boxed value checked, nil the TypeError (#9092: a boxed Float went
             in raw, a boxed true was read as an Integer) */
          else if (rt2 == TY_FLOAT) emit_ffi_num_arg(c, argv[1], repr_of(c, argv[1]).as_ty, spec, 1, b);
          else if (rt2 == TY_BOOL) emit_ffi_num_arg(c, argv[1], repr_of(c, argv[1]).as_ty, spec, 0, b);
          else { buf_puts(b, "("); emit_int_expr(c, argv[1], b); buf_puts(b, ")"); }
          buf_puts(b, ", sp_box_nil())");
          return 1;
        }
      }
      /* ffi_write_* access: Module.writer_name(buf, val) stores val at
         `offset` bytes into buf and returns the written value. Symmetric to
         the reader branch above; the `+ off` applies to the char* byte view. */
      {
        int wi = -1;
        for (int fwi = 0; fwi < c->n_ffi_writers; fwi++)
          if (sp_streq(c->ffi_writers[fwi].mod, rcmod) && sp_streq(c->ffi_writers[fwi].name, name)) {
            wi = fwi; break;
          }
        if (wi >= 0 && argc >= 2) {
          const char *kind = c->ffi_writers[wi].kind;
          int off = c->ffi_writers[wi].offset;
          ffi_check_buffer_bounds(c, id, argv[0], kind, off, "write");
          int tv = ++g_tmp;
          if (kind && sp_streq(kind, "ptr")) {
            buf_printf(b, "({ void *_t%d = ", tv);
            if (repr_of(c, argv[1]).kind == RK_BOXED) { buf_puts(b, "(void *)("); emit_expr(c, argv[1], b); buf_puts(b, ").v.p"); }
            else { buf_puts(b, "(void *)(uintptr_t)("); emit_expr(c, argv[1], b); buf_puts(b, ")"); }
            buf_puts(b, "; *(void **)((char *)(");
            if (repr_of(c, argv[0]).kind == RK_BOXED) { emit_expr(c, argv[0], b); buf_puts(b, ").v.p"); }
            else { emit_expr(c, argv[0], b); buf_puts(b, ")"); }
            buf_printf(b, " + %d) = _t%d; sp_box_foreign_ptr(_t%d); })", off, tv, tv);
          }
          else {
            const char *ctype = ffi_scalar_ctype(kind);
            if (!ctype) ctype = "uint32_t";
            buf_printf(b, "({ %s _t%d = (%s)(", ctype, tv, ctype);
            emit_int_expr(c, argv[1], b);
            buf_printf(b, "); *(%s *)((char *)(", ctype);
            if (repr_of(c, argv[0]).kind == RK_BOXED) { emit_expr(c, argv[0], b); buf_puts(b, ").v.p"); }
            else { emit_expr(c, argv[0], b); buf_puts(b, ")"); }
            buf_printf(b, " + %d) = _t%d; (sp_int)_t%d; })", off, tv, tv);
          }
          return 1;
        }
      }
    }
  }

  /* Module.field = val  /  Module.field  -> singleton accessor sg_Mod_field */
  if (recv >= 0) {
    NodeKind rk = nt_kind(nt, recv);
    /* (a class body's self is its class: `self.v = x`) */
    int sci = rk == NK_SelfNode ? class_body_self_ci(c, recv) : -1;
    if (sci >= 0 && c->classes[sci].name && emit_sg_accessor(c, id, sci, c->classes[sci].name, name, argc, argv, b)) return 1;
    if (rk == NK_ConstantReadNode || rk == NK_ConstantPathNode) {
      /* (the class the node names, an alias's too: its own name spells its symbols) */
      int ci = const_node_class_index(c, recv);
      if (ci >= 0 && c->classes[ci].name && emit_sg_accessor(c, id, ci, c->classes[ci].name, name, argc, argv, b)) return 1;
    }
  }

  /* self.field = val  /  self.field  inside a class method or module body --
     and the same call written without a receiver, which a method reached
     through `extend` makes ordinary (#3788) */
  if ((recv >= 0 && nt_kind(nt, recv) == NK_SelfNode) ||
      (recv < 0 && argc == 0 && nt_ref(nt, id, "block") < 0)) {
    Scope *_sgencl = comp_scope_of(c, id);
    int _sg_cid = (_sgencl && _sgencl->is_cmethod && _sgencl->class_id >= 0)
                  ? _sgencl->class_id : g_class_body_id;
    if (_sg_cid >= 0 && emit_sg_accessor(c, id, _sg_cid, c->classes[_sg_cid].name, name, argc, argv, b))
      return 1;
  }

  /* obj.attr = val as an expression: store into the ivar and yield the value.
     The statement form is handled in emit_stmt; this expression form is hit
     when the assignment is the last statement of an instance_eval block. */
  if (recv >= 0) {
    TyKind _art = comp_ntype(c, recv);
    if (ty_is_object(_art) && name_is_plain_setter(name)) {
      char _abase[256];
      if (setter_base_name(name, _abase, sizeof _abase)) {
        int _arc = ty_object_class(_art), _adefc = -1;
        /* attr writer -> field write, UNLESS an explicit `def x=` overrides it
           at an equal-or-more-derived class; then fall through to dispatch. */
        int _awins = attr_writer_field(c, id, _arc, _abase, name, &_adefc);
        if (_awins) {
          if (emit_or_take_back(c, id, b, emit_vis_refusal)) return 1;   /* `private :x=` on the writer */
          char _aivn[258]; snprintf(_aivn, sizeof _aivn, "@%s", _abase);
          int _aiv = comp_ivar_index(&c->classes[_adefc < 0 ? _arc : _adefc], _aivn);
          TyKind _aivt = _aiv >= 0 ? c->classes[_adefc < 0 ? _arc : _adefc].ivar_types[_aiv] : TY_UNKNOWN;
          /* materialize the receiver so a frozen instance raises FrozenError
             before the store, even in value position (#3078) */
          int _atmp = ++g_tmp;
          char _aself[32]; snprintf(_aself, sizeof _aself, "_t%d", _atmp);
          /* the slot's assigned mark, after each store below */
          char _amk[300];
          const char *_am = _aiv >= 0 ? ivar_set_mark(c, _adefc < 0 ? _arc : _adefc, _aivn, _aself, "->",
                                                      _amk, sizeof _amk) : NULL;
          char _amsp[304]; snprintf(_amsp, sizeof _amsp, "%s%s", _am ? _am : "", _am ? " " : "");
          buf_printf(b, "({ sp_%s *_t%d = ", c->classes[_arc].c_name, _atmp); emit_expr(c, recv, b); buf_puts(b, "; ");
          emit_frozen_obj_guard(c, _arc, _aself, b);
          if (argc >= 1 && emit_attr_writer_nilbit(c, id, _adefc < 0 ? _arc : _adefc, _aiv, _atmp, _abase, argv[0], b))
            return 1;
          /* a typed slot (an --rbs seed pins one) given a boxed value: the
             slot takes it unboxed, and the assignment's value is still the
             right-hand side, boxed as it came. Stored raw, an sp_RbVal went
             into an sp_int and the C did not compile (#4856). */
          if (argc >= 1 && _aivt != TY_POLY && _aivt != TY_UNKNOWN &&
              repr_of(c, argv[0]).kind == RK_BOXED) {
            int _tvv = ++g_tmp;
            char _tvn[32]; snprintf(_tvn, sizeof _tvn, "_t%d", _tvv);
            buf_printf(b, "sp_RbVal %s = ", _tvn); emit_one_arg(c, argv[0], 0, b);
            buf_printf(b, "; SP_GC_ROOT_RBVAL(%s); _t%d->iv_%s = ", _tvn, _atmp, iv_c(_abase));
            emit_unbox_text(c, _aivt, _tvn, b);
            Repr nr = repr_of(c, id);
            TyKind ntype = nr.as_ty;
            if (nr.kind == RK_BOXED || ntype == TY_UNKNOWN) buf_printf(b, "; %s%s; })", _amsp, _tvn);
            else buf_printf(b, "; %s_t%d->iv_%s; })", _amsp, _atmp, iv_c(_abase));
            return 1;
          }
          /* a String slot that is a handle (TY_STRBUF) takes the handle the
             value is or a fresh one (emit_strbuf_ivar_store), and the
             assignment's value is that handle where the caller takes one; a
             String read of it would be a copy of the one object */
          if (argc >= 1 && _aivt == TY_STRBUF && repr_of(c, argv[0]).kind != RK_BOXED) {
            ClassInfo *_aci = &c->classes[_adefc < 0 ? _arc : _adefc];
            TyKind _avt = repr_of(c, id).as_ty;
            /* a tail emitted into a String result slot takes a String, the
               handle mark or not */
            int _ahv = _avt == TY_STRBUF && !(g_result_var && g_result_ty == TY_STRING && !g_result_poly);
            buf_printf(b, "_t%d->iv_%s = ", _atmp, iv_c(_abase));
            emit_strbuf_ivar_store(c, _aci->ivar_str_shared[_aiv], argv[0], b);
            if (_ahv) buf_printf(b, "; %s_t%d->iv_%s; })", _amsp, _atmp, iv_c(_abase));
            else {
              char _asr[300]; snprintf(_asr, sizeof _asr, "_t%d->iv_%s", _atmp, iv_c(_abase));
              buf_printf(b, "; %s", _amsp);
              if (_avt == TY_STRBUF) buf_printf(b, "sp_strbuf_read(%s)", _asr);
              /* (one representation: an assignment whose value is boxed,
                 a writer a subclass overrides, boxes the handle) */
              else if (_avt == TY_POLY) buf_printf(b, "SP_STR_BOX(%s)", _asr);
              else emit_strbuf_node_read(c, id, _asr, b);
              buf_puts(b, "; })");
            }
            return 1;
          }
          /* a value of another C type than the slot (an Integer into a slot
             widened to Bignum) converts into it, through a temp: the
             assignment's value is still the right-hand side as it came */
          if (argc >= 1 && _aivt != TY_POLY && _aivt != TY_UNKNOWN &&
              !repr_of(c, argv[0]).untyped &&
              !store_fits(c, store_value_kind(c, argv[0]), _aivt)) {
            emit_attr_writer_converted(c, argv[0], _aivt, _atmp, _abase, _am, b);
            return 1;
          }
          buf_printf(b, "_t%d->iv_%s = ", _atmp, iv_c(_abase));
          if (argc >= 1) {
            if (_aivt == TY_POLY && repr_of(c, argv[0]).kind != RK_BOXED) emit_one_arg(c, argv[0], 1, b);
            /* the other way: a typed slot (an --rbs seed pins it) given a
               boxed value, which the statement form already unboxes; stored
               raw, an sp_RbVal went into an sp_int (#4856) */
            else emit_one_arg(c, argv[0], 0, b);
          }
          else buf_puts(b, "0");
          /* the value is the slot's after its mark, as the store's is */
          if (_am) buf_printf(b, "; %s _t%d->iv_%s; })", _am, _atmp, iv_c(_abase));
          else buf_puts(b, "; })");
          return 1;
        }
        /* its value is the argument (emit_setter_assign_value) */
        if (argc == 1 && call_target(c, id, _arc, name, 0, NULL) >= 0 &&
            nt_ref(nt, id, "block") < 0 && !g_setter_value_inner &&
            call_is_setter_assign(nt, id) &&   /* not a send's plain call (#4921) */
            (name[0] == '_' || (name[0] >= 'a' && name[0] <= 'z') || (name[0] >= 'A' && name[0] <= 'Z'))) {   /* a setter, not ==, <=, [] = */
          if (emit_setter_assign_value(c, id, argv, b)) return 1;
        }
      }
    }
  }

  /* `Module.accessor.cmethod(args)` folded to a constant (Stage-1): emit the
     resolved constant's class method directly. */
  if (recv >= 0) {
    int fold_ci = comp_sg_reader_const(c, recv);
    if (fold_ci >= 0) {
      MethodLookup ml = { .def_class = -1 };
      int mi = call_target(c, id, fold_ci, name, CT_CMETHOD, &ml);
      if (mi >= 0) {
        nd_callee(c, id, mi, ml.def_class, 0);
        int w0 = node_is_oint(c, id);
        cm_ret_open(&c->scopes[mi], w0, b);
        buf_printf(b, "%s(", mc_method(c, &c->scopes[mi]));
        const char *lead0 = emit_cmethod_self_cls_arg(c, mi, fold_ci, NULL, b);
        emit_args_filled(c, mi, nt_ref(nt, id, "arguments"), lead0, b);
        emit_cmethod_block_arg(c, id, &c->scopes[mi], -1, b);
        buf_puts(b, ")");
        cm_ret_close(&c->scopes[mi], w0, b);
        return 1;
      }
    }
    /* Stage-2: the accessor holds one of several constants (stored as a boxed
       Class). Dispatch the class method via a cls_id cascade over the slot. */
    int cand[32];
    int ncand = cplan_accessor_classes(c, id, cand, 32);
    if (ncand >= 2) {
      int valid = 0;
      for (int k = 0; k < ncand; k++) if (call_target(c, id, cand[k], name, CT_CMETHOD, NULL) >= 0) valid++;
      if (valid > 0) {
        Repr rr = repr_of(c, id);
        TyKind res = repr_call_result_storage(rr.as_ty);
        int void_res = (res == TY_VOID || res == TY_UNKNOWN);
        /* A literal block at the call site is lowered to one sp_Proc * temp
           shared by every candidate branch (lowering it per-branch would
           emit the proc function once per candidate). */
        int blk_tmp = -1;
        if (nt_ref(nt, id, "block") >= 0) {
          for (int k = 0; k < ncand; k++) {
            int mi = call_target(c, id, cand[k], name, CT_CMETHOD, NULL);
            if (mi < 0) continue;
            Scope *cm = &c->scopes[mi];
            if (cm->blk_param && cm->blk_param[0] && !cm->yields) {
              blk_tmp = hoist_call_block_proc(c, id);
              break;
            }
          }
        }
        int tcid = ++g_tmp;
        { Buf rv; memset(&rv, 0, sizeof rv); buf_puts(&rv, "("); emit_expr(c, recv, &rv); buf_puts(&rv, ")");
          buf_printf(b, "({ int _t%d = ", tcid); emit_class_value_key(c, recv, rv.p, b); buf_puts(b, "; ");
          free(rv.p); }
        nd_stamp(id, ND_SWITCH);
        for (int k = 0; k < ncand; k++) {
          MethodLookup ml = { .def_class = -1 };
          int mi = call_target(c, id, cand[k], name, CT_CMETHOD, &ml);
          if (mi >= 0) nd_callee(c, id, mi, ml.def_class, 1);
        }
        if (void_res) {
          for (int k = 0; k < ncand; k++) {
            MethodLookup ml = { .def_class = -1 };
            int mi = call_target(c, id, cand[k], name, CT_CMETHOD, &ml);
            if (mi < 0) continue;
            buf_printf(b, "if (_t%d == %d) %s(", tcid, cand[k], mc_method(c, &c->scopes[mi]));
            { const char *leadv = emit_cmethod_self_cls_arg(c, mi, cand[k], NULL, b);
              emit_args_filled(c, mi, nt_ref(nt, id, "arguments"), leadv, b); }
            emit_cmethod_block_arg(c, id, &c->scopes[mi], blk_tmp, b);
            buf_puts(b, "); ");
          }
          buf_printf(b, "0; })");
          return 1;
        }
        /* the result slot holds its nil where the consumer takes the oint */
        int wr = oint_kind(res) && node_is_oint(c, id);
        if (wr) buf_printf(b, "%s _t%d_r = %s; ", oint_ctype(res), tcid, oint_nil(res));
        else { emit_ctype(c, res, b); buf_printf(b, " _t%d_r = %s; ", tcid, default_value_from_compiler(c, res)); }
        for (int k = 0; k < ncand; k++) {
          MethodLookup ml = { .def_class = -1 };
          int mi = call_target(c, id, cand[k], name, CT_CMETHOD, &ml);
          if (mi < 0) continue;
          buf_printf(b, "if (_t%d == %d) _t%d_r = ", tcid, cand[k], tcid);
          if (rr.kind == RK_BOXED && c->scopes[mi].ret != TY_POLY) {
            Buf cb; memset(&cb, 0, sizeof cb);
            buf_printf(&cb, "%s(", mc_method(c, &c->scopes[mi]));
            { const char *leadb = emit_cmethod_self_cls_arg(c, mi, cand[k], NULL, &cb);
              emit_args_filled(c, mi, nt_ref(nt, id, "arguments"), leadb, &cb); }
            emit_cmethod_block_arg(c, id, &c->scopes[mi], blk_tmp, &cb);
            buf_puts(&cb, ")");
            emit_boxed_ret_call(c, &c->scopes[mi], cb.p ? cb.p : "0", b);
            free(cb.p);
          }
          else {
            cm_ret_open(&c->scopes[mi], wr, b);
            buf_printf(b, "%s(", mc_method(c, &c->scopes[mi]));
            { const char *leadc = emit_cmethod_self_cls_arg(c, mi, cand[k], NULL, b);
              emit_args_filled(c, mi, nt_ref(nt, id, "arguments"), leadc, b); }
            emit_cmethod_block_arg(c, id, &c->scopes[mi], blk_tmp, b);
            buf_puts(b, ")");
            cm_ret_close(&c->scopes[mi], wr, b);
          }
          buf_puts(b, "; ");
        }
        buf_printf(b, "_t%d_r; })", tcid);
        return 1;
      }
    }
  }

  /* Class.cmethod(args) / M::Sub.cmethod(args) -> sp_<Class>_s_<method>(args) */
  return emit_call_const_cmethod_arms(c, id, b, nt, name, recv);
}

/* The user target on a constant, also reached before builtin dispatch. */
int emit_call_const_cmethod_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv) {
  if (recv >= 0) {
    NodeKind rk = nt_kind(nt, recv);
    /* (a class body's self is its class, as the constant would be) */
    int bci = rk == NK_SelfNode ? class_body_self_ci(c, recv) : -1;
    const char *rname = bci >= 0 ? c->classes[bci].name : key_name(c, recv);
    if (rk == NK_ConstantReadNode || rk == NK_ConstantPathNode || bci >= 0) {
      int ci = bci >= 0 ? bci : const_node_class_index(c, recv);
      int defcls = -1, mi = -1;
      /* the target is the call's plan (call_plan.c): the constant's class
         method, or a method the program adds to Class (its owner, not the
         constant's class, is then the plan's) */
      const CallPlan pl = cplan_user(c, id);
      if (pl.mi >= 0 && pl.via == UC_CMETH) {
        mi = pl.mi;
        defcls = c->scopes[mi].class_id;
        if (g_plan_check) cplan_served("cmethod-on-constant");
        if (pl.owner_ci != ci) ci = builtin_class_id(rname);
      }
      /* --plan-check keeps the arm's own lookup as the assertion; without a
         plan it is the arm's answer */
      if (g_plan_check || mi < 0) {
        int oci = bci >= 0 ? bci : const_node_class_index(c, recv);
        MethodLookup ml = { .def_class = -1 };
        /* (a `new`: the one the call reaches, cplan_user_new, which may be
           the builtin constructor ahead of a later `def self.new`) */
        int omi = oci < 0 ? -1 : is_new_name(name) ? cplan_user_new(c, id, oci) : call_target(c, id, oci, name, CT_CMETHOD, &ml);
        int odef = ml.def_class;
        if (omi >= 0 && is_new_name(name)) odef = c->scopes[omi].class_id;
        if (omi < 0 && (omi = class_reopen_cmethod(c, id, recv, name)) >= 0) {
          odef = c->scopes[omi].class_id;
          oci = builtin_class_id(rname);
        }
        if (mi < 0) {
          /* a method the plan did not serve */
          if (g_plan_check && omi >= 0)
            fprintf(stderr, "plan-check: cplan-fallback: cmethod-on-constant node %d %s\n", id, name ? name : "?");
          mi = omi; defcls = odef; ci = oci;
        }
        else if (omi != mi || odef != defcls || oci != ci)
          fprintf(stderr, "plan-check: cplan-conflict: cmethod-on-constant node %d %s: plan %d/%d/%d, arm %d/%d/%d\n",
                  id, name ? name : "?", mi, defcls, ci, omi, odef, oci);
      }
      if (mi >= 0) {
        nd_callee(c, id, mi, defcls, 0);
        int w1 = node_is_oint(c, id);
        cm_ret_open(&c->scopes[mi], w1, b);
        buf_printf(b, "%s(", mc_method(c, &c->scopes[mi]));
        /* (a constant of a site's family may hold a class made at run
           time: its value is the receiving class) */
        Buf rv; memset(&rv, 0, sizeof rv);
        if (bci < 0 && cplan_rt_family(c, ci)) emit_expr(c, recv, &rv);
        const char *lead1 = emit_cmethod_self_cls_arg(c, mi, ci, rv.p, b);
        free(rv.p);
        emit_args_filled(c, mi, nt_ref(nt, id, "arguments"), lead1, b);
        /* Pass &block as sp_Proc * when the class method keeps a real &blk
           param and isn't yield-inlined -- the instance-method and bare-call
           paths already do this; a module/class-method call must too. */
        emit_cmethod_block_arg(c, id, &c->scopes[mi], -1, b);
        buf_puts(b, ")");
        cm_ret_close(&c->scopes[mi], w1, b);
        return 1;
      }
    }
  }
  return 0;
}

/* Does the box of argument `node` hold a heap value nothing else holds? Not
   when it boxes an immediate (an Integer, a Float, true or false, nil, a
   Symbol, a Class), nor a bare read of a slot that holds the pointer it boxes
   (arg_wants_root's reads). A by-value object or a struct-valued kind (a
   Range, a String Range) is copied into a new box, and --share-strings may
   box a String as a new handle. */
int boxed_arg_wants_root(Compiler *c, int node) {
  Repr tr = repr_of(c, node);
  TyKind t = tr.as_ty;
  if (t == TY_INT || t == TY_FLOAT || t == TY_BOOL || t == TY_NIL || t == TY_SYMBOL || t == TY_CLASS)
    return 0;
  if (comp_ty_value_obj(c, t) || ty_is_struct_valued(t)) return 1;
  if ((t == TY_STRING || t == TY_STRBUF)) return 1;
  return !((tr.kind == RK_BOXED || needs_root(t)) && !arg_wants_root(c, t, node));
}

/* The members a Struct `new` arm leaves to nil, from `given` on: each one
   with a nil byte (an Integer or Float member) has it set on the object in
   `obj`, as the direct `S.new` with fewer arguments sets it. Answers the
   statements, empty when no member needs one (#9093: the run-time switch's
   arm left the byte clear and the member read 0 or 0.0, not nil). */
void struct_nil_fill_stmts(Compiler *c, int ci, int given, const char *obj, Buf *out) {
  ClassInfo *k = &c->classes[ci];
  if (!k->is_struct) return;
  for (int m = given < 0 ? 0 : given; m < k->nmembers; m++) {
    char mvn[300]; snprintf(mvn, sizeof mvn, "@%s", k->readers[m]);
    int iv = comp_ivar_index(k, mvn);
    if (iv < 0 || !ivar_has_nilbit(c, ci, iv)) continue;
    char set[160]; ivar_nilbit_set(c, ci, iv, obj, set, sizeof set);
    buf_printf(out, "%s; ", set);
  }
}
/* The defaults of initialize `initm` as emit_args_filled writes them, for a
   `k.new` arm. Under --defer-refusals a default the compiler refuses is no
   reason to lose the call for the classes it does not concern: the arm's
   text is rolled back and 0 answered, with the refusal's message in msg, for
   the arm to raise it (emit_stmt_or_defer's rule, one arm wide). */
static int ctor_defaults_or_defer(Compiler *c, int initm, Buf *out, char *msg, size_t msz) {
  if (!defer_refusals_at(c, c->scopes[initm].def_node) || !g_unsup_armed || g_unsup_probe || g_unsup_quiet) {
    emit_args_filled(c, initm, -1, "", out);
    return 1;
  }
  DeferMark dm; defer_mark(c, &dm, out);
  volatile int ok = 0;
  if (setjmp(g_unsup_recover) == 0) {
    emit_args_filled(c, initm, -1, "", out);
    ok = 1;
  }
  else defer_rollback(c, &dm, msg, msz);
  defer_done(c, &dm);
  return ok;
}
/* `case ci:` raising the refusal ctor_defaults_or_defer kept */
static void ctor_deferred_arm(int ci, const char *msg, Buf *b) {
  buf_printf(b, "case %d: sp_raise_cls(\"NotImplementedError\", \"", ci);
  emit_c_escaped(b, msg);
  buf_puts(b, "\"); break;");
}


/* The arm of a Class-value `new` with positional arguments, their values
   in the boxed temps atmp, for class ci: the class's constructor, its
   initialize or a record's generated one, takes them as at a static
   `K.new(..)`. A class whose constructor takes some other count gets
   CRuby's ArgumentError (aerr); one that cannot take them gets no arm.
   rtid: the switch's bound class id, which the object is built for. */
static void emit_cv_positional_new_arm(Compiler *c, int id, int ci, int argc, const int *argv, const int *atmp, int rt2,
                                       CtorArityArms *aerr, const char *rtid, Buf *b) {
  const NodeTable *nt = c->nt;
  /* the initialize the plan answers at the site: none before the class
     defines one (emit_ctor_arm_case allocates for it) */
  int initm = cplan_new_arm_initialize(c, id, ci);
  /* a class whose constructor takes some other count: CRuby's
     ArgumentError, where the default arm raised NoMethodError */
  { char am[256];
    if (ctor_arity_error(c, ci, initm, argc, am, sizeof am)) {
      ctor_arity_add(aerr, ci, am);
      return;
    } }
  /* a module has no `new`, and a class no object of may exist has no
     constructor to name (class_has_ctor, as in the arms below) */
  if (!class_has_ctor(&c->classes[ci])) return;
  int np = initm >= 0 ? c->scopes[initm].nparams : 0;
  int nreq = initm >= 0 ? c->scopes[initm].nrequired : 0;
  /* A Struct or Data class has a GENERATED constructor taking its members
     positionally rather than an `initialize` scope, so the arity test above
     finds nothing and the class was skipped entirely -- the switch came out
     empty and `instance.class.new(...)` answered the nil seed (#3945). */
  int kw_ctor = 0;
  /* A Struct with its own initialize constructs through it, like any
     class: its sp_<S>_new takes that initialize's parameters. Skipping it
     here left `k.new(v)` on such a class to the NoMethodError default,
     while the splat form (emit_class_value_new_kw) built it. A yielding
     one is spliced at static sites only and has no constructor to call. */
  if (c->classes[ci].is_struct && initm >= 0 && c->scopes[initm].yields) return;
  if (c->classes[ci].is_struct && initm < 0) {
    np = nreq = c->classes[ci].nmembers;
    /* a positional Hash standing for every member (keywords take the
       layout of emit_class_value_new_kw) */
    if (argc == 1 && argv && nt_kind(nt, argv[0]) == NK_HashNode) kw_ctor = 1;
  }
  /* An `initialize` with OPTIONAL parameters is reachable at any argc
     between its required count and its total, with the rest filled from
     their defaults -- which is what a statically known `Klass.new` has
     always done. The test here demanded argc == nparams == nrequired, so a
     constructor as ordinary as `initialize(path, initheader = nil)` matched
     no class at all, the switch came out EMPTY, and `k.new(x)` answered the
     nil seed with no diagnostic (#4417). The report read the trigger as
     nesting because the class that bit was `Net::HTTP::Get`; a top-level
     class with the same signature does it too.
     A struct's generated constructor has no scope to take defaults from, so
     it keeps the exact test, and a default that reads self cannot be
     evaluated at a call site. Both of those now decline into the raise
     below rather than into nil. */
  /* A plain Struct takes fewer members than it has (the rest are nil)
     and refuses more, as the static `S.new(...)` does; the exact test
     turned both into NoMethodError. Data and keyword_init keep it. */
  int nil_fill = initm < 0 && struct_nil_fills(&c->classes[ci]);
  if (nil_fill && argc > np) {
    buf_printf(b, "case %d: sp_raise_cls(\"ArgumentError\", \"struct size differs\"); break;", ci);
    return;
  }
  if (!kw_ctor && !nil_fill) {
    if (initm < 0) {
      if (argc != np || nreq != np) return;
    }
    else {
      if (!ctor_arm_takes(c, &c->scopes[initm], argc)) return;
    }
  }
  /* the arguments' places by the call's layout, and no class whose
     parameters could not hold them (ctor_arm_incompat) */
  Scope *is2 = initm >= 0 ? &c->scopes[initm] : NULL;
  ArgLayout L;
  arg_layout(c, is2, NULL, argc, -1, 0, &L);
  if (ctor_arm_incompat(c, is2, &L, argv)) { arg_layout_free(&L); return; }
  int pd_uid = is2 && default_refs_earlier_param(c, is2) ? ++g_tmp : 0, pd_base = g_nren;
  Buf pdpre; memset(&pdpre, 0, sizeof pdpre);
  Buf ab; memset(&ab, 0, sizeof ab);
  /* a default reading the instance: allocate first, then run initialize
     on the object with self bound to it, as emit_ctor_alloc_init does */
  const char *sv_cs = g_ctor_self, *sv_csd = g_ctor_self_deref;
  char *selftxt = NULL;
  int self_t = -1;
  if (ctor_needs_self_defaults(c, initm, argc)) {
    self_t = ctor_alloc_decl(c, ci, rtid, &pdpre);
    selftxt = ctor_self_text(c, ci, initm, self_t);
    g_ctor_self = selftxt;
    g_ctor_self_deref = comp_ty_value_obj(c, ty_object(ci)) ? "." : "->";
  }
  /* the arm's own statements, a default's hoists among them: ahead of
     the switch they ran for every class */
  Buf *sv_pre = g_pre;
  g_pre = &pdpre;
  for (int j = 0; j < np; j++) {
    if (j) buf_puts(&ab, ", ");
    if (is2) {
      Buf ub; memset(&ub, 0, sizeof ub);
      emit_ctor_arm_param(c, is2, j, &L, atmp, &pdpre, &ub);
      ctor_arm_arg(c, is2, j, ub.p ? ub.p : "", pd_uid, &pdpre, &ab); free(ub.p);
      continue;
    }
    TyKind pt = TY_POLY;
    /* a generated member constructor takes the member's own slot type */
    if (c->classes[ci].is_struct) {
      char mvn[300]; snprintf(mvn, sizeof mvn, "@%s", c->classes[ci].readers[j]);
      int mvi = comp_ivar_index(&c->classes[ci], mvn);
      if (mvi >= 0 && c->classes[ci].ivar_types[mvi] != TY_UNKNOWN)
        pt = c->classes[ci].ivar_types[mvi];
    }
    char tn[24];
    if (kw_ctor) {
      char probe[420];
      snprintf(probe, sizeof probe,
               "sp_poly_hash_probe(_t%d, sp_box_sym(sp_sym_intern(\"%s\")), &_kwf)",
               atmp[0], c->classes[ci].readers[j]);
      buf_puts(&ab, "({ sp_bool _kwf; sp_RbVal _kwv = ");
      buf_puts(&ab, probe);
      buf_puts(&ab, "; (void)_kwf; ");
      if (pt == TY_POLY) buf_puts(&ab, "_kwv");
      else emit_unbox_text(c, pt, "_kwv", &ab);
      buf_puts(&ab, "; })");
      continue;
    }
    if (j >= argc) { buf_puts(&ab, default_value_from_compiler(c, pt)); continue; }   /* a nil-filled member */
    snprintf(tn, sizeof tn, "_t%d", atmp[j]);
    if (pt != TY_POLY) emit_unbox_text(c, pt, tn, &ab);
    else buf_puts(&ab, tn);
  }
  arg_layout_free(&L);
  g_nren = pd_base;
  g_pre = sv_pre;
  g_ctor_self = sv_cs; g_ctor_self_deref = sv_csd;
  free(selftxt);
  emit_ctor_block_slot(c, id, initm, np > 0 ? ", " : "", &ab);
  emit_ctor_arm_case(c, ci, initm, rt2, self_t, pdpre.p, ab.p ? ab.p : "", is2 || kw_ctor ? -1 : argc, rtid, b);
  free(pdpre.p); free(ab.p);
}

const unsigned char *g_poly_new_only = NULL;

/* new and allocate on a Class value, a poly receiver, self's class or a constant */
int emit_call_new_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  /* a Class.new the plan answers (cplan_class_new), `self.class.new` in a
     class method among them, is Class's row, not a class value's new; one
     that can make no class raises, and its value, never made, is boxed as
     inference types it */
  int cnew = cplan_class_new(c, id, NULL);
  if (cnew == CNEW_RAISES) {
    buf_puts(b, "(");
    emit_class_new_raise(c, id, b);
    buf_puts(b, ", sp_box_nil())");
    return 1;
  }
  if (cnew != CNEW_NONE && emit_builtin_class_op(c, id, name, b)) return 1;
  if (emit_class_value_aref(c, id, b, recv, argc, argv)) return 1;
  /* .new WITH arguments on a Class value whose class is only known at run time.
     A local statically holding one class folds to that class and never gets
     here; a call returning a class cannot fold, so it had no emitter at all
     (#3415). Same shape as the poly-receiver form below: one arm per class
     whose constructor takes exactly these positional args, each argument
     hoisted once and coerced per arm. */
  if (recv >= 0 && sp_streq(name, "new") && comp_ntype(c, recv) == TY_CLASS &&
      argc > 0 && ctor_block_dispatchable(c, id) &&
      (class_recv_is_dynamic(c, recv) ||
       /* `self.new(args)` in a class method: self is the RECEIVING class (a
          subclass inherits the method with self = itself), so the receiver
          is exactly as dynamic as a class-valued variable. The zero-arg arm
          below has dispatched it all along; the argument-taking form was
          refused as an unsupported node shape (#4202). */
       (nt_kind(nt, recv) == NK_SelfNode)) &&
      repr_of(c, id).kind == RK_BOXED) {
    int kt = ++g_tmp, rt2 = ++g_tmp;
    /* Keyword arguments: the positional-only arms below counted the keyword
       hash as one more positional and matched no class, so the switch came
       out empty and every call raised NoMethodError (#4845). Here each class
       whose initialize takes this call's shape gets an arm that lays the
       arguments out as a call to that initialize would, keywords by name and
       defaults filled -- the same emit_args_filled a static `K.new(...)`
       uses. The arguments are evaluated inside the arm taken, once.
       A `*splat` goes the same way: the arms below boxed the whole array as
       one argument and bound it to the first parameter. */
    if (nt_argv_has_keywords(nt, argv, argc) || nt_argv_has_splat(nt, argv, argc) ||
        ctor_block_splices(c, id)) {
      emit_class_value_new_kw(c, id, recv, 0, b);
      return 1;
    }
    int *atmp = calloc((size_t)argc, sizeof(int));
    buf_printf(b, "({ sp_Class _t%d = ", kt); emit_expr(c, recv, b); buf_puts(b, "; ");
    int sv_cbt = hoist_ctor_block(c, id, b);
    for (int a = 0; a < argc; a++) {
      atmp[a] = ++g_tmp;
      buf_printf(b, "sp_RbVal _t%d = ", atmp[a]); emit_boxed(c, argv[a], b);
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ", atmp[a]);
    }
    SwitchRtId sid; emit_class_value_new_switch(c, recv, rt2, kt, 0, &sid, b);
    const char *rtid = sid.text;
    /* (the value an arm's object and a `self.new`'s receiving class are) */
    char kv[24]; snprintf(kv, sizeof kv, "_t%d", kt);
    CtorArityArms aerr = {0};
    for (int ci = 0; ci < c->nclasses; ci++) {
      if (is_builtin_reopen(c->classes[ci].name) || c->classes[ci].is_native_class) continue;
      if (emit_user_new_arm(c, id, ci, argc, atmp, 1, rt2, kv, b)) continue;
      if (emit_cv_new_arm(c, id, ci, argc, atmp, rt2, b)) continue;
      if (emit_exc_sub_new_arm(c, id, ci, argc, atmp, rt2, b)) continue;
      emit_cv_positional_new_arm(c, id, ci, argc, argv, atmp, rt2, &aerr, rtid, b);
    }
    /* A class the switch has no arm for is a program that cannot construct it,
       which is a raise -- the sibling emitter below has always said so. Without
       this the seed fell out unchanged and the caller got nil, which is how
       #4417 presented: no crash, no diagnostic, a nil that only misbehaves
       later. */
    ctor_arity_emit(&aerr, b);
    emit_builtin_new_arms(c, id, argc, atmp, rt2, kt, 0, b);
    buf_printf(b, "} _t%d; })", rt2);
    bind_switch_rt_id(c, &sid, b);
    g_ctor_blk_tmp = sv_cbt;
    free(atmp);
    c->args_in_call = recv;
    return 1;
  }

  /* TY_CLASS variable .new -> runtime switch over user classes, returns TY_POLY.
     A local that statically holds one class is not that: it dispatches like the
     constant it holds, and the arm below has no case for a Struct, so a
     `s = Struct.new(:a); s.new` came out as an empty switch whose nil seed was
     then cast to the struct pointer (#3992). */
  if (recv >= 0 && sp_streq(name, "new") && comp_ntype(c, recv) == TY_CLASS &&
      nt_type(nt, recv) &&
      ((nt_kind(nt, recv) != NK_ConstantReadNode && nt_kind(nt, recv) != NK_ConstantPathNode) ||
       class_recv_is_dynamic(c, recv)) &&
      class_var_static_ci(c, recv) < 0 && self_class_static_ci(c, recv) < 0 &&
      argc == 0) {
    int kt = ++g_tmp, rt2 = ++g_tmp;
    buf_printf(b, "({ sp_Class _t%d = ", kt); emit_expr(c, recv, b); buf_printf(b, "; ");
    int sv_cbt = hoist_ctor_block(c, id, b);
    SwitchRtId sid; emit_class_value_new_switch(c, recv, rt2, kt, 0, &sid, b);
    const char *rtid = sid.text;
    /* (the value an arm's object and a `self.new`'s receiving class are) */
    char kv[24]; snprintf(kv, sizeof kv, "_t%d", kt);
    CtorArityArms aerr = {0};
    for (int ci = 0; ci < c->nclasses; ci++) {
      if (is_builtin_reopen(c->classes[ci].name)) continue;
      /* A MODULE has no `new`, and no constructor is emitted for one: giving it
         an arm called an sp_<Module>_new that nothing defines, and the program
         failed to link (#3965). */
      if (comp_class_is_module(c, &c->classes[ci])) continue;
      if (emit_user_new_arm(c, id, ci, 0, NULL, 1, rt2, kv, b)) continue;
      /* a zero-arg .new can only construct a class whose initialize takes no
         required args; an arg-requiring ctor is CRuby's ArgumentError, and its
         C function has parameters, so its arm raises (#2450) */
      int initm = cplan_new_arm_initialize(c, id, ci);
      { char am[256];
        if (!c->classes[ci].is_native_class && ctor_arity_error(c, ci, initm, 0, am, sizeof am)) {
          ctor_arity_add(&aerr, ci, am);
          continue;
        } }
      if (!class_has_ctor(&c->classes[ci])) continue;
      if (initm >= 0 && c->scopes[initm].nrequired != 0) continue;
      if (c->classes[ci].is_native_class) continue;
      if (emit_ctor_splice_arm(c, id, ci, rt2, rtid, b)) continue;
      /* A Struct DOES answer a zero-arg `new` -- every member takes nil, which
         is what the constant spelling emits. Skipping it left a local holding
         two anon struct classes (so no single one resolves) with an EMPTY
         switch: the call answered nil and the next write through it took the
         nil box's cls_id 0 as a real class (#4048). */
      if (c->classes[ci].is_struct && (initm < 0 || ctor_new_runs(c, ci, initm))) {
        int nmem = c->classes[ci].nmembers;
        Buf fills; memset(&fills, 0, sizeof fills);
        struct_nil_fill_stmts(c, ci, 0, "_s->", &fills);
        buf_printf(b, "case %d: { sp_%s *_s = ", ci, c->classes[ci].c_name);
        /* (none at the site: the members constructor) */
        if (initm < 0) emit_struct_members_ctor_name(c, ci, b);
        else buf_printf(b, "sp_%s_new", c->classes[ci].c_name);
        buf_puts(b, "(");
        for (int mq = 0; mq < nmem; mq++) {
          if (mq) buf_puts(b, ", ");
          TyKind mt = c->classes[ci].ivar_types[mq];
          buf_puts(b, (mt == TY_POLY || mt == TY_UNKNOWN) ? "sp_box_nil()" : default_value_from_compiler(c, mt));
        }
        buf_printf(b, "); %s_t%d=sp_box_obj(_s,%d); } break;", fills.p ? fills.p : "", rt2, ci);
        free(fills.p);
        continue;
      }
      /* fill any optional constructor params with their defaults (an
         optional-arg initialize is zero-arg-compatible but its C function
         still declares the slots, #2452); the call site supplies no args, so
         emit_args_filled emits each param's default. A default reading the
         instance runs on the allocated object, as in the poly arm below, and
         so does a version the constructor does not run (none included). */
      /* what a default hoists (its statements, a temp) belongs to this arm:
         ahead of the switch every class's defaults ran for any class, and
         one that raises (or is refused) stopped the call for all of them */
      Buf apre; memset(&apre, 0, sizeof apre);
      Buf *sv_pre = g_pre; g_pre = &apre;
      if (!ctor_new_runs(c, ci, initm) || ctor_needs_self_defaults(c, initm, 0)) {
        Buf av; memset(&av, 0, sizeof av);
        buf_printf(&av, c->classes[ci].is_value_type ? "sp_box_vobj_%s(" : "sp_box_obj(",
                   c->classes[ci].c_name);
        emit_ctor_alloc_init(c, ci, initm, -1, id, rtid, &av);
        if (c->classes[ci].is_value_type) buf_puts(&av, ")");
        else { buf_puts(&av, ","); arysub_box_id(c, ty_object(ci), &av); buf_puts(&av, ")"); }
        g_pre = sv_pre;
        buf_printf(b, "case %d: { %s_t%d=%s; } break;", ci, apre.p ? apre.p : "", rt2, av.p);
        free(av.p); free(apre.p);
        continue;
      }
      Buf ab9; memset(&ab9, 0, sizeof ab9);
      char dmsg9[2600];
      if (initm >= 0 && c->scopes[initm].nparams > 0 &&
          !ctor_defaults_or_defer(c, initm, &ab9, dmsg9, sizeof dmsg9)) {
        g_pre = sv_pre;
        ctor_deferred_arm(ci, dmsg9, b);
        free(ab9.p); free(apre.p);
        continue;
      }
      emit_ctor_block_slot(c, id, initm, ab9.p && ab9.p[0] ? ", " : "", &ab9);
      /* (a site class's constructor takes the class first) */
      Buf ra9; memset(&ra9, 0, sizeof ra9);
      const char *rl9 = emit_ctor_rt_arg(c, ci, rtid, &ra9);
      if (ab9.p && ab9.p[0]) buf_printf(&ra9, "%s%s", rl9, ab9.p);
      free(ab9.p);
      ab9 = ra9;
      g_pre = sv_pre;
      const char *args9 = ab9.p ? ab9.p : "";
      const char *pre9 = apre.p ? apre.p : "";
      /* a value-type object returns by value: box via its vobj boxer, not
         sp_box_obj which expects a heap pointer (#2450) */
      if (c->classes[ci].is_value_type)
        buf_printf(b, "case %d: { %s_t%d=sp_box_vobj_%s(sp_%s_new(%s)); } break;",
                   ci, pre9, rt2, c->classes[ci].c_name, c->classes[ci].c_name, args9);
      else {
        /* an Array subclass instance is boxed as its Array (arysub_box_id) */
        buf_printf(b, "case %d: { %s_t%d=sp_box_obj(sp_%s_new(%s),",
                   ci, pre9, rt2, c->classes[ci].c_name, args9);
        arysub_box_id(c, ty_object(ci), b);
        buf_puts(b, "); } break;");
      }
      free(ab9.p); free(apre.p);
    }
    ctor_arity_emit(&aerr, b);
    emit_builtin_new_arms(c, id, 0, NULL, rt2, kt, 0, b);
    buf_printf(b, "} _t%d; })", rt2);
    bind_switch_rt_id(c, &sid, b);
    g_ctor_blk_tmp = sv_cbt;
    return 1;
  }

  /* poly.new(args): the receiver is a Class value read out of a container
     (`REG["c"].new(2)`). Switch on its runtime cls_id and construct, coercing
     each argument to the target constructor's parameter type. Only a class whose
     constructor takes exactly `argc` positional params (all required) gets an
     arm; any other runtime class lands in the NoMethodError default, matching
     CRuby's ArgumentError/NoMethodError. (#2888) */
  /* A box can hold an instance too, and a program's class may define an
     instance method `new` (a Thor command named `new` is one): an
     instance's `new` is that method, not a constructor. Such a box is told
     apart by its tag, the instance taking the ordinary dispatch (this branch
     declined for the second emission). Under g_poly_new_only the caller has
     tested the box for a Class of those ids (emit_boxed_class_aref): no
     instance reaches here, and the instance's dispatch, which constructs
     through every class's `new`, would be dead code the size of the
     program's classes at each such call (#10325). */
  static int g_poly_new_instance_pass = 0;
  if (!g_poly_new_instance_pass && !g_poly_new_only && recv >= 0 && sp_streq(name, "new") &&
      repr_of(c, recv).kind == RK_BOXED && repr_of(c, id).kind == RK_BOXED &&
      !subtree_has_side_effect(c, recv)) {
    int inst_new = 0;
    for (int k = 0; k < c->nclasses && !inst_new; k++) inst_new = call_target(c, -1, k, "new", CT_OWN, NULL) >= 0;
    if (inst_new) {
      buf_puts(b, "(("); emit_boxed(c, recv, b); buf_puts(b, ").tag == SP_TAG_CLASS ? ");
      g_poly_new_instance_pass = 2;   /* this emission: the constructor arms */
      int ok = emit_call_new_arms(c, id, b, nt, name, recv, argc, argv);
      g_poly_new_instance_pass = 0;
      if (!ok) buf_puts(b, "sp_box_nil()");
      buf_puts(b, " : ");
      g_poly_new_instance_pass = 1;   /* this one: declined here, the ordinary dispatch */
      emit_expr(c, id, b);
      g_poly_new_instance_pass = 0;
      buf_puts(b, ")");
      return 1;
    }
  }
  if (g_poly_new_instance_pass == 1 && sp_streq(name, "new")) return 0;
  if (recv >= 0 && sp_streq(name, "new") && repr_of(c, recv).kind == RK_BOXED &&
      ctor_block_dispatchable(c, id)) {
    /* keyword arguments: laid out per class by name, as in the Class-valued
       form above (#4845) -- positionally they bound `k: v` to a parameter;
       likewise a `*splat`, which bound the whole array */
    if (nt_argv_has_keywords(nt, argv, argc) || nt_argv_has_splat(nt, argv, argc) ||
        (argc > 0 && ctor_block_splices(c, id))) {
      emit_class_value_new_kw(c, id, recv, 1, b);
      return 1;
    }
    int kt = ++g_tmp, rt2 = ++g_tmp;
    int *atmp = argc ? calloc(argc, sizeof(int)) : NULL;
    buf_printf(b, "({ sp_RbVal _t%d = ", kt); emit_expr(c, recv, b); buf_puts(b, "; ");
    int sv_cbt = hoist_ctor_block(c, id, b);
    for (int a = 0; a < argc; a++) {
      atmp[a] = ++g_tmp;
      buf_printf(b, "sp_RbVal _t%d = ", atmp[a]); emit_boxed(c, argv[a], b);
      /* the arguments after it and the constructor allocate before
         initialize holds it: a box of a heap value nothing else holds is
         rooted, as the Class-valued form above roots its temps */
      if (boxed_arg_wants_root(c, argv[a])) buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ", atmp[a]);
      else buf_puts(b, "; ");
    }
    SwitchRtId sid; emit_class_value_new_switch(c, recv, rt2, kt, 1, &sid, b);
    const char *rtid = sid.text;
    /* (the value an arm's object and a `self.new`'s receiving class are) */
    char kv[24]; snprintf(kv, sizeof kv, "_t%d", kt);
    CtorArityArms aerr = {0};
    for (int ci = 0; ci < c->nclasses; ci++) {
      /* a class of the program's the receiver may hold (not one its fact
         says it never is: `k < Base ? k : nil`) */
      if (!cplan_new_arm_class(c, recv, ci)) continue;
      if (g_poly_new_only && !g_poly_new_only[ci]) continue;
      /* a class built by its own `self.new` may never be instantiated at all */
      if (emit_user_new_arm(c, id, ci, argc, atmp, 1, rt2, kv, b)) continue;
      if (emit_cv_new_arm(c, id, ci, argc, atmp, rt2, b)) continue;
      if (emit_exc_sub_new_arm(c, id, ci, argc, atmp, rt2, b)) continue;
      int initm = cplan_new_arm_initialize(c, id, ci);
      { char am[256];   /* as in the Class-valued form above */
        if (ctor_arity_error(c, ci, initm, argc, am, sizeof am)) {
          ctor_arity_add(&aerr, ci, am);
          continue;
        } }
      if (!c->classes[ci].instantiated) continue;
      if (comp_class_is_module(c, &c->classes[ci])) continue;   /* a module has no `new` (#3965) */
      int np = initm >= 0 ? c->scopes[initm].nparams : 0;
      int nreq = initm >= 0 ? c->scopes[initm].nrequired : 0;
      if (argc >= nreq && emit_ctor_splice_arm(c, id, ci, rt2, rtid, b)) continue;
      /* A Struct or Data class had no arm here at all, so `{0 => S}.fetch(0)
         .new(5)` raised NoMethodError. Its generated constructor takes the
         members positionally, with the exact test the class-value emitter
         above gives it; one with its own initialize constructs through that
         like any class, and a yielding one has no constructor to call. */
      int gen_ctor = c->classes[ci].is_struct && initm < 0;
      if (c->classes[ci].is_struct && initm >= 0 && c->scopes[initm].yields) continue;
      if (gen_ctor) np = nreq = c->classes[ci].nmembers;
      /* A zero-arg construction also reaches a constructor whose params are all
         optional: the arm fills each with its default, exactly as the
         statically-known `Klass.new` does. */
      if (argc == 0 && nreq == 0 && np > 0) {
        /* what a default hoists belongs to this arm, as in the Class-valued
           form above */
        Buf apre; memset(&apre, 0, sizeof apre);
        Buf av; memset(&av, 0, sizeof av);
        Buf *sv_pre = g_pre; g_pre = &apre;
        if (!ctor_new_runs(c, ci, initm) || ctor_needs_self_defaults(c, initm, 0)) {
          buf_printf(&av, c->classes[ci].is_value_type ? "sp_box_vobj_%s(" : "sp_box_obj(",
                     c->classes[ci].c_name);
          emit_ctor_alloc_init(c, ci, initm, -1, id, rtid, &av);
          if (c->classes[ci].is_value_type) buf_puts(&av, ")");
          else buf_printf(&av, ",%d)", ci);
        }
        else {
          Buf ad; memset(&ad, 0, sizeof ad);
          char dmsg[2600];
          if (!ctor_defaults_or_defer(c, initm, &ad, dmsg, sizeof dmsg)) {
            g_pre = sv_pre;
            ctor_deferred_arm(ci, dmsg, b);
            free(ad.p); free(av.p); free(apre.p);
            continue;
          }
          emit_ctor_block_slot(c, id, initm, ad.p && ad.p[0] ? ", " : "", &ad);
          /* (a site class's constructor takes the class first) */
          Buf ra; memset(&ra, 0, sizeof ra);
          const char *rl = emit_ctor_rt_arg(c, ci, rtid, &ra);
          if (ad.p && ad.p[0]) buf_printf(&ra, "%s%s", rl, ad.p);
          free(ad.p);
          ad = ra;
          if (c->classes[ci].is_value_type)
            buf_printf(&av, "sp_box_vobj_%s(sp_%s_new(%s))",
                       c->classes[ci].c_name, c->classes[ci].c_name, ad.p ? ad.p : "");
          else {
            buf_printf(&av, "sp_box_obj(sp_%s_new(%s),", c->classes[ci].c_name, ad.p ? ad.p : "");
            arysub_box_id(c, ty_object(ci), &av);
            buf_puts(&av, ")");
          }
          free(ad.p);
        }
        g_pre = sv_pre;
        buf_printf(b, "case %d: { %s_t%d=%s; } break;", ci, apre.p ? apre.p : "", rt2, av.p);
        free(apre.p); free(av.p);
        continue;
      }
      /* Same rule as the class-value emitter above: optional parameters are
         filled from their defaults rather than making the class unreachable,
         and a plain Struct nil-fills its missing members. */
      int nil_fill = gen_ctor && struct_nil_fills(&c->classes[ci]);
      if (nil_fill && argc > np) {
        buf_printf(b, "case %d: sp_raise_cls(\"ArgumentError\", \"struct size differs\"); break;", ci);
        continue;
      }
      if (initm < 0) { if (!nil_fill && (argc != np || nreq != np)) continue; }
      else {
        if (!ctor_arm_takes(c, &c->scopes[initm], argc)) continue;
      }
      /* as in the Class-valued form above */
      Scope *is = initm >= 0 ? &c->scopes[initm] : NULL;
      ArgLayout L;
      arg_layout(c, is, NULL, argc, -1, 0, &L);
      if (ctor_arm_incompat(c, is, &L, argv)) { arg_layout_free(&L); continue; }
      int pd_uid = is && default_refs_earlier_param(c, is) ? ++g_tmp : 0, pd_base = g_nren;
      Buf pdpre; memset(&pdpre, 0, sizeof pdpre);
      Buf ab; memset(&ab, 0, sizeof ab);
      Buf afill; memset(&afill, 0, sizeof afill);   /* nil bytes of given members (#9093) */
      /* a default reading the instance: allocate first, then run initialize
         on the object with self bound to it, as emit_ctor_alloc_init does */
      const char *sv_cs = g_ctor_self, *sv_csd = g_ctor_self_deref;
      char *selftxt = NULL;
      int self_t = -1;
      if (ctor_needs_self_defaults(c, initm, argc)) {
        self_t = ctor_alloc_decl(c, ci, rtid, &pdpre);
        selftxt = ctor_self_text(c, ci, initm, self_t);
        g_ctor_self = selftxt;
        g_ctor_self_deref = comp_ty_value_obj(c, ty_object(ci)) ? "." : "->";
      }
      /* the arm's own statements, a default's hoists among them: ahead of
         the switch they ran for every class */
      Buf *sv_pre = g_pre;
      g_pre = &pdpre;
      for (int j = 0; j < np; j++) {
        if (j) buf_puts(&ab, ", ");
        if (is) {
          Buf ub; memset(&ub, 0, sizeof ub);
          emit_ctor_arm_param(c, is, j, &L, atmp, &pdpre, &ub);
          ctor_arm_arg(c, is, j, ub.p ? ub.p : "", pd_uid, &pdpre, &ab); free(ub.p);
          continue;
        }
        TyKind pt = TY_POLY;
        int mvi = -1;
        /* a generated member constructor takes the member's own slot type */
        if (gen_ctor) {
          char mvn[300]; snprintf(mvn, sizeof mvn, "@%s", c->classes[ci].readers[j]);
          mvi = comp_ivar_index(&c->classes[ci], mvn);
          if (mvi >= 0 && c->classes[ci].ivar_types[mvi] != TY_UNKNOWN)
            pt = c->classes[ci].ivar_types[mvi];
        }
        if (j >= argc) { buf_puts(&ab, default_value_from_compiler(c, pt)); continue; }   /* a nil-filled member */
        char tn[24]; snprintf(tn, sizeof tn, "_t%d", atmp[j]);
        /* an Integer or Float member that can hold nil takes the argument's
           value, and its nil byte where the argument is nil, as the direct
           `S.new(x, nil)` sets it (#9093) */
        if (mvi >= 0 && oint_kind(pt) && ivar_has_nilbit(c, ci, mvi) && !c->classes[ci].is_value_type) {
          buf_printf(&ab, "%s(%s).v", oint_unbox(pt), tn);
          char set[200]; ivar_nilbit_set(c, ci, mvi, "_s->", set, sizeof set);
          buf_printf(&afill, "if (%s(%s).nil) %s; ", oint_unbox(pt), tn, set);
          continue;
        }
        emit_unbox_text(c, pt, tn, &ab);
      }
      arg_layout_free(&L);
      g_nren = pd_base;
      g_pre = sv_pre;
      g_ctor_self = sv_cs; g_ctor_self_deref = sv_csd;
      free(selftxt);
      emit_ctor_block_slot(c, id, initm, np > 0 ? ", " : "", &ab);
      g_arm_member_fills = afill.p;
      emit_ctor_arm_case(c, ci, initm, rt2, self_t, pdpre.p, ab.p ? ab.p : "", is ? -1 : argc, rtid, b);
      g_arm_member_fills = NULL;
      free(pdpre.p); free(ab.p); free(afill.p);
    }
    ctor_arity_emit(&aerr, b);
    emit_builtin_new_arms(c, id, argc, atmp, rt2, kt, 1, b);
    buf_printf(b, "} _t%d; })", rt2);
    bind_switch_rt_id(c, &sid, b);
    g_ctor_blk_tmp = sv_cbt;
    free(atmp);
    c->args_in_call = recv;
    return 1;
  }

  /* self.class.new(args) in a leaf-class instance method -> construct the
     enclosing class statically (no subclass can shadow it at runtime). */
  /* Class#allocate skips initialize. The common allocator also supplies the
     exception layout and state for an exception subclass. */
  if (recv >= 0 && sp_streq(name, "allocate")) {
    int oc = allocate_on_own_class(c, id);
    if (oc >= 0 && c->classes[oc].is_native_class)
      unsupported_feature(c, id, "Class#allocate on a class whose instances are a native struct (StringIO, a package's native_struct class): the C it names has no pool. Construct the object with new.");
    if (oc >= 0 && !class_is_exc_subclass(c, oc)) { emit_own_class_alloc(c, id, oc, b); return 1; }
  }
  if (recv >= 0 && sp_streq(name, "allocate") && argc == 0 && comp_ntype(c, recv) == TY_CLASS &&
      nt_type(nt, recv) &&
      (nt_kind(nt, recv) == NK_ConstantReadNode || nt_kind(nt, recv) == NK_ConstantPathNode)) {
    int acid = const_node_class_index(c, recv);
    /* (a class method `allocate` of the program's own is the user dispatch's) */
    if (cplan_own_allocate(c, id, acid)) return 0;
    /* allocate is Class's: a module raises NoMethodError (#10751) */
    if (acid >= 0 && comp_class_is_module(c, &c->classes[acid])) {
      const char *mn = class_ruby_name(c, acid); if (!mn) mn = c->classes[acid].name;
      buf_printf(b, "(sp_raise_cls(\"NoMethodError\", sp_stage_recv_msg(\"undefined method 'allocate' for module %s\", sp_box_class((sp_Class){%d}))), sp_box_nil())", mn, acid);
      return 1;
    }
    /* a native struct's class has no pool for allocate to draw from: the
       C named one and did not build */
    if (acid >= 0 && c->classes[acid].is_native_class)
      unsupported_feature(c, id, "Class#allocate on a class whose instances are a native struct (StringIO, a package's native_struct class): the C it names has no pool. Construct the object with new.");
    if (acid >= 0) {
      char rcb[256];
      emit_obj_alloc_expr(c, acid, ctor_recv_rtid(c, acid, recv, rcb, sizeof rcb), b);
      return 1;
    }
    /* builtin allocables: the empty value of the class (#2655). CRuby's
       un-allocatable builtins (Integer, Symbol, ...) keep their TypeError
       path by falling through. */
    if (acid < 0) {
      const char *bcn = nt_str(nt, recv, "name");
      if (bcn && sp_streq(bcn, "String")) { buf_puts(b, "sp_str_empty_binary()"); return 1; }
      if (bcn && sp_streq(bcn, "Array"))  { buf_puts(b, "sp_PolyArray_new()"); return 1; }
      if (bcn && sp_streq(bcn, "Hash"))   { buf_puts(b, "sp_PolyPolyHash_new()"); return 1; }
      if (bcn && sp_streq(bcn, "Object")) { buf_puts(b, "sp_box_obj(sp_Object_new(), SP_BUILTIN_OBJECT)"); return 1; }
      if (bcn && is_allocator_undefined_class(bcn)) {
        buf_printf(b, "({ sp_raise_cls(\"TypeError\", SPL(\"allocator undefined for %s\")); sp_box_nil(); })", bcn);
        return 1;
      }
    }
  }

  /* Class#allocate on a class value no constant names (`x.class.allocate`):
     the dispatch a boxed class value gets, sp_cls_allocate, which the program
     has generated when cplan_class_value_allocate asks (g_gen_cls_answers). */
  if (cplan_class_value_allocate(c, id)) {
    buf_puts(b, "sp_cls_allocate(sp_box_class("); emit_expr(c, recv, b); buf_puts(b, "))");
    return 1;
  }

  if (recv >= 0 && sp_streq(name, "new") && self_class_static_ci(c, recv) >= 0) {
    int cid = self_class_static_ci(c, recv);
    /* a Struct's `self.class.new(*a)` or keywords: spread and bound as
       `S.new(*a)` is, where each was passed as one argument */
    if (c->classes[cid].is_struct && cplan_hook_target(c, -1, cid, "initialize", NULL) < 0 &&
        (nt_argv_has_splat(nt, argv, argc) || nt_argv_kwh(nt, argv, argc) >= 0) &&
        emit_struct_new_call(c, id, cid, argc, argv, b))
      return 1;
    /* (an instance of a site class builds for the class it was built for) */
    Buf sc; memset(&sc, 0, sizeof sc);
    if (cplan_rt_site(c, cid)) {
      Buf so; memset(&so, 0, sizeof so);
      emit_expr(c, nt_ref(nt, recv, "receiver"), &so);
      emit_obj_class_value(c, cid, so.p ? so.p : "self", &sc);
      free(so.p);
    }
    char rid[528];
    const char *rtid = ctor_rt_id(sc.p, rid, sizeof rid);
    /* (a yielding initialize takes the block as `C.new` hands it) */
    if (emit_ctor_yield_inline(c, id, cid, rtid, b) || emit_ctor_new_with_proc(c, id, cid, rtid, b)) { free(sc.p); return 1; }
    buf_printf(b, "sp_%s_new(", c->classes[cid].c_name);
    const char *lead = emit_ctor_rt_arg(c, cid, rtid, b);
    free(sc.p);
    /* the arguments converted to initialize's parameter types, as
       `V.new(...)` does: an `x.to_i` narrowed to sp_int passed raw into a
       poly parameter did not compile (#4534) */
    int initm = cplan_hook_target(c, -1, cid, "initialize", NULL);
    if (initm >= 0) emit_args_filled(c, initm, nt_ref(nt, id, "arguments"), lead, b);
    else for (int a = 0; a < argc; a++) { buf_puts(b, a ? ", " : lead); emit_expr(c, argv[a], b); }
    if (initm >= 0) emit_ctor_block_slot(c, id, initm, c->scopes[initm].nparams > 0 ? ", " : lead, b);
    buf_puts(b, ")");
    return 1;
  }

  /* namespaced class M::Sub.new -> check for user-defined `def self.new` first,
     then fall back to sp_<Sub>_new(args) */
  if (recv >= 0 && sp_streq(name, "new") &&
      nt_kind(nt, recv) == NK_ConstantPathNode) {
    const char *cn = key_name(c, recv);
    int ci = const_node_class_index(c, recv);
    char rcb[256]; const char *rcls = ctor_recv_rtid(c, ci, recv, rcb, sizeof rcb);
    /* native (C-backed) class reached as ::Name (root-qualified) */
    if (emit_native_ctor(c, id, ci, argc, argv, b)) return 1;
    if (ci >= 0) {
      if (class_is_exc_subclass(c, ci)) {
        int initm = cplan_hook_target(c, id, ci, "initialize", NULL);
        /* (a version the constructor does not run: on the allocated object) */
        if (initm >= 0 && !ctor_new_runs(c, ci, initm)) {
          emit_ctor_alloc_init(c, ci, initm, nt_ref(nt, id, "arguments"), id, NULL, b);
          return 1;
        }
        if (initm >= 0) {
          /* user initialize: call the generated sp_ClassName_new(args) constructor */
          buf_printf(b, "sp_%s_new(", c->classes[ci].c_name);
          emit_args_filled(c, initm, nt_ref(nt, id, "arguments"), "", b);
          emit_ctor_block_slot(c, id, initm, c->scopes[initm].nparams > 0 ? ", " : "", b);
          buf_puts(b, ")");
        }
        else {
          if (class_is_sysexit(c, ci)) { emit_sysexit_new(c, id, ci, argc, argv, b); return 1; }
          if (class_takes_exc_attrs(c, ci) && (argc > 1 || nt_argv_kwh(nt, argv, argc) >= 0 || nt_argv_has_splat(nt, argv, argc))) {
            emit_exc_attrs_new(c, id, ci, argc, argv, b);
            return 1;
          }
          if (emit_exc_extra_args(c, id, ci, argc, argv, b)) return 1;
          /* no user initialize: create directly with first arg as message.
             An ivar-bearing subclass needs its dedicated struct size (#2772). */
          const char *cn2 = class_ruby_name(c, ci); if (!cn2) cn2 = c->classes[ci].name;
          const char *par = exc_builtin_parent(c, ci);
          /* a shared String message is held as its handle (exc_msg_hold) */
          Buf mh; memset(&mh, 0, sizeof mh);
          int mk, hm = !class_is_syserr(c, ci) && argc >= 1 && comp_ntype(c, argv[0]) == TY_STRING &&
                       exc_msg_hold(c, argv[0], b, &mh, &mk);
          if (hm) buf_printf(b, "((sp_%s *)sp_exc_attach_msg(", comp_inst_ivar_count(&c->classes[ci]) > 0 ? c->classes[ci].c_name : "Exception");
          if (comp_inst_ivar_count(&c->classes[ci]) > 0)
            buf_printf(b, "((sp_%s *)sp_exc_new_sub_sized(sizeof(sp_%s), \"%s\", ",
                       c->classes[ci].c_name, c->classes[ci].c_name, cn2);
          else
            buf_printf(b, "sp_exc_new_sub(\"%s\", \"%s\", ", cn2, par);
          if (class_is_syserr(c, ci)) {
            /* SystemCallError#initialize: the errno text, " - msg" */
            char lead[192]; snprintf(lead, sizeof lead, "\"%s\", ", cn2);
            emit_syserr_call(c, id, "sp_syserr_msg_a", lead, argc, argv, b);
          }
          else emit_exc_msg_arg(c, argc >= 1 ? argv[0] : -1, b);
          buf_puts(b, comp_inst_ivar_count(&c->classes[ci]) > 0 ? "))" : ")");
          if (hm) buf_printf(b, ", %s))", mh.p);
          if (hm) exc_msg_release(b, mk);
          free(mh.p);
        }
        return 1;
      }
      /* (the one the call reaches: a call that runs before the def takes
         the builtin constructor) */
      int ucnew = cplan_user_new(c, id, ci);
      if (ucnew >= 0) {
        /* user-defined def self.new: call it as a regular class method */
        buf_puts(b, mc_method(c, &c->scopes[ucnew]));
        buf_puts(b, "(");
        const char *ld = emit_cmethod_self_cls_arg(c, ucnew, ci, rcls, b);   /* #4217 */
        emit_args_filled(c, ucnew, nt_ref(nt, id, "arguments"), ld, b);
        /* a `self.new` that keeps a named `&blk` takes it as a trailing C
           parameter, the same slot a stored-block initialize gets; leaving it
           out emitted a call with one argument too few and the C build stopped */
        emit_ctor_block_slot(c, id, ucnew, ctor_blk_lead(b), b);
        buf_puts(b, ")");
        return 1;
      }
      if (!c->classes[ci].is_struct) {
        /* the generic constructor path first: it fills the defaults, threads a
           literal or forwarded block into a stored-block initialize and passes
           NULL for an absent one. This arm ran ahead of it for a constant PATH
           and rendered the positional arguments alone, so `NS::Reg.new` and
           `NS::Reg.new { ... }` on an `initialize(o = nil, &blk)` were calls
           with too few arguments (a plain `Reg.new` never came this way). */
        if (emit_or_take_back(c, id, b, emit_class_new_call)) return 1;
        int initm = cplan_hook_target(c, id, ci, "initialize", NULL);
        if (initm >= 0 && !ctor_new_runs(c, ci, initm)) {
          emit_ctor_alloc_init(c, ci, initm, nt_ref(nt, id, "arguments"), id, rcls, b);
          return 1;
        }
        buf_printf(b, "sp_%s_new(", c->classes[ci].c_name);
        const char *lead = emit_ctor_rt_arg(c, ci, rcls, b);
        if (initm >= 0) emit_args_filled(c, initm, nt_ref(nt, id, "arguments"), lead, b);
        if (initm >= 0) emit_ctor_block_slot(c, id, initm, c->scopes[initm].nparams > 0 ? ", " : lead, b);
        buf_puts(b, ")");
        return 1;
      }
    }
    if (ci < 0) {
      const char *qn = superclass_builtin_exc_name(c, nt, recv);
      if (qn) cn = qn;
    }
    /* (`::NoMethodError.new(msg, name, args, receiver: r)`, a root-anchored
       path, is built by emit_new_call_arms with its name, arguments and
       receiver) */
    if (cn && is_exc_name(cn) && !(ci < 0 && nt_ref(nt, recv, "parent") < 0)) {
      if (emit_syserr_family_new_reopened(c, id, cn, argc, argv, b)) return 1;
      emit_exc_new_msg(c, cn, argc >= 1 ? argv[0] : -1, b);
      return 1;
    }
  }
  return 0;
}

/* superclass, class, the comparison of two classes, and the methods of a Class value (TY_CLASS) */
/* The program classes call id's Class-typed receiver (a local, a
   parameter, a method's answer: not a constant or self, which name their
   class) can hold, as the class-value walk bounds them, or NULL. */
static const char *cls_value_recv_classes(Compiler *c, int id, int recv) {
  if (recv < 0 || comp_ntype(c, recv) != TY_CLASS) return NULL;
  NodeKind rk = nt_kind(c->nt, recv);
  if (rk == NK_SelfNode || rk == NK_ConstantReadNode || rk == NK_ConstantPathNode) return NULL;
  return poly_recv_class_values(c, id);
}
/* Does the own-method list of class ci, a Class.new site's value (mark,
   CV_SITE) the receiver may hold, hold two names or more? CRuby lists them
   in its method table's order, which follows the ids of every name it
   interned, and the rows keep definition order only: that class's arm is
   left out, as a site's value was before the walk bounded it. */
static int own_list_order_untold(Compiler *c, int id, int ci, int mark, int pub, int prot, int priv) {
  if (!(mark & CV_SITE) || mark & CV_VALUE) return 0;
  ReflNames r = {0};
  refl_at(&r, id, ci, CT_OWN);
  refl_own_instance_methods(c, ci, pub, prot, priv, 0, &r);
  int many = refl_names_may_list(c, &r) >= 2;
  refl_free(&r);
  return many;
}
/* The default arm of a switch on a Class value's class id over the
   classes the walk bounds it to: a builtin class's methods are not
   listed, so it raises rather than answer short. */
static void cls_value_unlisted_default(const char *name, int tc, Buf *b) {
  buf_printf(b, " default: sp_raise_cls(\"NotImplementedError\", sp_sprintf(\"%s of %%s: a builtin class's methods are not listed\", "
                "sp_class_val_name(sp_box_class(_cl%d)))); }", name, tc);
}
/* Klass.instance_methods / public_instance_methods with the inherited ones
   (no argument, or `true`): the list an instance answers #methods or
   #public_methods with, which the class chain fixes at compile time. On a
   constant, or on self in a class method (minitest's
   `public_instance_methods(true).grep(/^test_/)`), where an inherited method
   runs on whichever class received the call. */
/* `K.name(1)`, `K.to_s(x)`, `K.inspect(a, b)` on a class without its own
   method of the name: Module#name, to_s and inspect take no argument, and
   CRuby raises the arity ArgumentError. The message for these arguments,
   in `am`; 0 when only the run time knows the count (a splat, a `**h`). */
int class_name_reader_arity_msg(Compiler *c, int id, const char *nm, int argc, const int *argv, char *am, size_t n) {
  if (!class_name_reader_argc_raises(c, id, nm, argc, argv)) return 0;
  arity_message(am, n, argc, 0, 0, NULL);
  return 1;
}
/* ...the raise itself, after the receiver and the arguments are read */
static int emit_class_name_reader_arity(Compiler *c, int id, const char *nm, int recv, int argc,
                                        const int *argv, Buf *b) {
  char am[96];
  if (!class_name_reader_arity_msg(c, id, nm, argc, argv, am, sizeof am)) return 0;
  buf_puts(b, "({ (void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "); ");
  for (int i = 0; i < argc; i++) {
    buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[i], b); buf_puts(b, "); ");
  }
  buf_printf(b, "sp_raise_cls(\"ArgumentError\", \"%s\"); (const char *)NULL; })", am);
  return 1;
}
static int emit_class_instance_methods_list(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, int *ks) {
  int prot = sp_streq(name, "instance_methods");
  if (!prot && !sp_streq(name, "public_instance_methods")) return 0;
  if (argc > 1 || (argc == 1 && nt_kind(nt, argv[0]) != NK_TrueNode)) return 0;
  /* a constant's class, a class body's self's, or a class-tag arm's receiver's (the call plan's, cplan_class_receiver) */
  int ci = recv >= 0 ? cplan_class_receiver(c, recv, ELAB_GAIN_METHODS | ELAB_GAIN_INHERITED) : -1, dyn = 0, nks = 0;
  unsigned form = 0;
  if (ci >= 0) ;
  else if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) {
    /* the class of a class body's or class method's self, and those a method taking its receiving class lists
       too: the call plan's (cplan_self_list_classes), which the survey asks */
    nks = cplan_self_list_classes(c, id, recv, name, ks, &ci, &form);
    dyn = (form & CSL_DYN) != 0;
    /* a spliced class method has its receiving class at the site */
    if (nks > 0 && (form & CSL_SPLICE) && g_self && g_emitting_class_id >= 0) ci = g_emitting_class_id, dyn = 0;
    /* (the list switches on the receiving class only where the method takes it) */
    if (nks > 0 && !dyn) nks = 1, ks[0] = ci;
  }
  /* a class held in a value: a switch on its class id over the classes the
     walk bounds it to, each listing what its instances answer */
  const char *cv = ci < 0 ? cls_value_recv_classes(c, id, recv) : NULL;
  if (cv) {
    int any = 0;
    for (int k = 0; k < c->nclasses; k++) {
      if (!cv[k]) continue;
      if (comp_class_is_module(c, &c->classes[k]) || !an_object_methods_listable(c, id, k, name)) return 0;
      any = 1;
    }
    if (!any) return 0;
    int tc = ++g_tmp, rt = ++g_tmp;
    char clv[24]; snprintf(clv, sizeof clv, "_cl%d", tc);
    buf_printf(b, "({ sp_Class _cl%d = ", tc); emit_expr(c, recv, b);
    buf_printf(b, "; sp_PolyArray *_t%d = NULL; switch (", rt); emit_class_value_key(c, recv, clv, b); buf_puts(b, ") {");
    for (int k = 0; k < c->nclasses; k++) {
      if (!cv[k]) continue;
      ReflNames r = {0};
      refl_at(&r, id, k, 0);
      refl_class_instance_methods(c, k, 1, prot, &r);
      buf_printf(b, " case %d: _t%d = ", k, rt);
      refl_emit_sym_array(c, k, &r, b);
      buf_puts(b, "; break;");
      refl_free(&r);
    }
    cls_value_unlisted_default(name, tc, b);
    buf_printf(b, " sp_box_poly_array(_t%d ? _t%d : sp_PolyArray_new()); })", rt, rt);
    return 1;
  }
  if (ci < 0) return 0;
  /* a module's: its own and its includes' */
  if (comp_class_is_module(c, &c->classes[ci])) {
    if (!cplan_module_listable(c, ci, name)) return 0;
    ReflNames r = {0};
    refl_at(&r, id, ci, 0);
    refl_module_instance_methods(c, ci, prot, &r);
    buf_puts(b, "sp_box_poly_array(");
    refl_emit_sym_array(c, ci, &r, b);
    buf_puts(b, ")");
    refl_free(&r);
    return 1;
  }
  /* every class the call can run on lists ahead of time, or none does */
  if (nks <= 0) ks[0] = ci, nks = 1;
  for (int i = 0; i < nks; i++)
    if (!an_object_methods_listable(c, id, ks[i], name)) return 0;
  int rt = ++g_tmp;
  buf_printf(b, "({ sp_PolyArray *_t%d = NULL; ", rt);
  if (dyn) { buf_puts(b, "switch ("); emit_class_value_key(c, -1, "_sp_cls", b); buf_puts(b, ") {"); }
  for (int i = 0; i < nks; i++) {
    int k = ks[i];
    ReflNames r = {0};
    refl_at(&r, id, k, 0);
    refl_class_instance_methods(c, k, 1, prot, &r);
    if (dyn) buf_printf(b, " case %d:", k);
    buf_printf(b, " _t%d = ", rt);
    refl_emit_sym_array(c, k, &r, b);
    buf_puts(b, ";");
    if (dyn) buf_puts(b, " break;");
    refl_free(&r);
  }
  if (dyn) buf_puts(b, " default: break; }");
  buf_printf(b, " sp_box_poly_array(_t%d ? _t%d : sp_PolyArray_new()); })", rt, rt);
  return 1;
}
static int emit_class_instance_methods_all(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  int *ks = malloc(sizeof *ks * (size_t)(c->nclasses > 0 ? c->nclasses : 1));
  if (!ks) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  int done = emit_class_instance_methods_list(c, id, b, nt, name, recv, argc, argv, ks);
  free(ks);
  return done;
}
/* The value class k's `class << self` accessor slot for `base` holds, boxed:
   the civ_ static a class-level @ivar backs it with, or its own sg_ slot. */
static void sg_slot_boxed(Compiler *c, int k, const char *base, Buf *b) {
  ClassInfo *cls = &c->classes[k];
  if (!comp_is_sg_civ(cls, base)) { buf_printf(b, "sg_%s_%s", cls->name, base); return; }
  char ivn[256], ref[600];
  snprintf(ivn, sizeof ivn, "@%s", base);
  snprintf(ref, sizeof ref, "civ_%s_%s", cls->name, iv_c(base));
  int ivi = comp_ivar_index(cls, ivn);
  TyKind t = ivi >= 0 ? cls->ivar_types[ivi] : TY_POLY;
  if (ivi >= 0 && civ_is_oint(c, k, ivi)) buf_printf(b, "sp_box_oint(%s)", ref);
  else if (t == TY_POLY || t == TY_UNKNOWN) buf_puts(b, ref);
  else emit_boxed_text(c, t, ref, b);
}

/* `klass.x` / `klass.x = v` on a class value only the run time knows, where x
   is a `class << self` accessor (`klass = self.class; klass.x`, or
   `self.class.x` once the class has a subclass): an arm per class with the
   accessor, on that class's own slot, as `Name.x` takes it. The value is
   boxed; a setter answers what it stored. NoMethodError for a class without
   it. 0 when no class has the accessor. The class is the sp_Class `ktext`,
   or the receiver's value when that is NULL. */
/* Does some class have a `class << self` accessor `name` (`x`, or `x=` with
   one argument)? */
int cls_value_sg_accessor_named(Compiler *c, const char *name, int argc) {
  char base[256];
  int setter = setter_base_name(name, base, sizeof base);
  if (setter ? argc != 1 : argc != 0) return 0;
  for (int k = 0; k < c->nclasses; k++) {
    if (is_builtin_reopen(c->classes[k].name)) continue;
    const char *rn = comp_resolve_cm_alias_at(c, k, name, NULL);
    if (setter ? comp_sg_writer_reached(c, k, name, base, sizeof base) : comp_is_sg_reader(&c->classes[k], rn ? rn : name))
      return 1;
  }
  return 0;
}
int emit_cls_value_sg_accessor_of(Compiler *c, int id, int recv, const char *ktext, const char *name, int argc,
                                  const int *argv, Buf *b) {
  char base[256];
  int setter = setter_base_name(name, base, sizeof base);
  if (!cls_value_sg_accessor_named(c, name, argc)) return 0;
  int tk = ++g_tmp, tr = ++g_tmp;
  buf_printf(b, "({ sp_Class _t%d = ", tk);
  if (ktext) buf_puts(b, ktext);
  else emit_expr(c, recv, b);
  buf_printf(b, "; sp_RbVal _t%d = sp_box_nil(); ", tr);
  int first = 1;
  for (int k = 0; k < c->nclasses; k++) {
    if (is_builtin_reopen(c->classes[k].name)) continue;
    ClassInfo *cls = &c->classes[k];
    /* an alias (`alias_method :lvl=, :level=`) reaches the accessor it names */
    const char *rn = comp_resolve_cm_alias_at(c, k, name, NULL);
    if (!rn) rn = name;
    if (setter ? !comp_sg_writer_reached(c, k, name, base, sizeof base) : !comp_is_sg_reader(cls, rn)) continue;
    char tkn[24], key[64]; snprintf(tkn, sizeof tkn, "_t%d", tk);
    buf_printf(b, "%sif (%s == %d) { ", first ? "" : "else ", class_value_key(c, -1, tkn, key, sizeof key), k);
    first = 0;
    if (setter) {
      buf_puts(b, "(void)");
      emit_sg_accessor(c, id, k, cls->name, name, argc, argv, b);
      buf_puts(b, "; ");
    }
    buf_printf(b, "_t%d = ", tr);
    sg_slot_boxed(c, k, setter ? base : rn, b);
    buf_puts(b, "; } ");
  }
  buf_printf(b, "else sp_raise_cls(\"NoMethodError\", sp_str_concat3(\"undefined method '%s' for class \", "
                "sp_class_to_s(_t%d), \"\")); _t%d; })", name, tk, tr);
  return 1;
}
static int emit_cls_value_sg_accessor(Compiler *c, int id, int recv, const char *name, int argc, const int *argv,
                                      Buf *b) {
  return emit_cls_value_sg_accessor_of(c, id, recv, NULL, name, argc, argv, b);
}

/* See codegen_call_arms.h. The lookup walks k's singleton class and then its
   superclasses': the first class that declares an accessor of the name or
   defines a class method of it answers. A `def self.label` in a superclass
   is behind a subclass's own `class << self; attr_accessor :label`, and
   one defined below the accessor's class is ahead of it. Within one class
   the later of the two answers, as the later definition replaces the
   earlier. */
int cls_sg_accessor_first(Compiler *c, int call, int k, const char *name, int argc) {
  char base[256];
  int setter = setter_base_name(name, base, sizeof base);
  if ((setter ? argc != 1 : argc != 0) || is_builtin_reopen(c->classes[k].name)) return 0;
  const char *rn = comp_resolve_cm_alias_at(c, k, name, NULL);
  if (!rn) rn = name;
  if (setter ? !comp_sg_writer_reached(c, k, name, base, sizeof base) : !comp_is_sg_reader(&c->classes[k], rn))
    return 0;
  /* where a later def replaces the accessor, the plan's answer: the slot
     where the call binds to the accessor's own version, the def or entry
     where it binds to one (cplan_sg_version) */
  int v = cplan_sg_version(c, call, k, name);
  if (v == CP_SG_SLOT || v == CP_SG_METHOD) return v == CP_SG_SLOT;
  for (int p = k, guard = 0; p >= 0 && guard < 256; p = c->classes[p].parent, guard++) {
    int pmi = call_target(c, call, p, name, CT_OWN | CT_CMETHOD, NULL);
    int own = comp_sg_accessor_own(c, p, name) || comp_sg_accessor_own(c, p, rn);
    if (pmi >= 0 && own) {
      int dn = comp_sg_accessor_decl_node(c, p, name), dr = comp_sg_accessor_decl_node(c, p, rn);
      if (dr > dn) dn = dr;
      return dn > c->scopes[pmi].def_node;
    }
    if (pmi >= 0) return 0;
    if (own) return 1;
    if (p == c->classes[p].parent) break;
  }
  return call_target(c, call, k, name, CT_CMETHOD, NULL) < 0;
}

/* See codegen_call_arms.h. Each arm reads, or writes and reads, the class's
   own slot, boxed, as `Name.label` does. */
void emit_boxed_cls_sg_first_arms(Compiler *c, int id, const char *name, int argc, const int *argv, int tv, Buf *b) {
  char base[256];
  int setter = setter_base_name(name, base, sizeof base);
  for (int k = 0; k < c->nclasses; k++) {
    if (!cls_sg_accessor_first(c, id, k, name, argc)) continue;
    const char *rn = comp_resolve_cm_alias_at(c, k, name, NULL);
    const char *crn = class_ruby_name(c, k) ? class_ruby_name(c, k) : c->classes[k].name;
    char tvn[24], key[64]; snprintf(tvn, sizeof tvn, "_t%d", tv);
    buf_printf(b, "(%s == %d || (_t%d.cls_id == SP_CLASS_BY_NAME && _t%d.v.s && "
                  "strcmp(_t%d.v.s, \"%s\") == 0)) ? ({ ", class_value_key(c, -1, tvn, key, sizeof key), k, tv, tv, tv, crn);
    if (setter) {
      buf_puts(b, "(void)");
      emit_sg_accessor(c, id, k, c->classes[k].name, name, argc, argv, b);
      buf_puts(b, "; ");
      /* the slot the writer reached, through an alias (`other=` for `label=`) */
      comp_sg_writer_reached(c, k, name, base, sizeof base);
    }
    sg_slot_boxed(c, k, setter ? base : (rn ? rn : name), b);
    buf_puts(b, "; }) : ");
  }
}


/* The arms of a class value's call for the classes whose `class << self`
   accessor of the name answers it, beside the classes the call reaches a
   class method of (`klass.label`, one class with `attr_accessor :label` on
   its singleton, another with `def self.label`): each reads or writes its
   own slot into the dispatch's boxed result `_t<tr>`. 1 when any. */
static int emit_cls_value_sg_arms(Compiler *c, int id, const char *name, int argc, const int *argv,
                                  int tr, Buf *b) {
  char base[256];
  int setter = setter_base_name(name, base, sizeof base), any = 0;
  for (int k = 0; k < c->nclasses; k++) {
    if (!cplan_cls_own_sg_answers(c, id, k, name, argc)) continue;
    ClassInfo *cls = &c->classes[k];
    const char *rn = setter ? base : comp_resolve_cm_alias_at(c, k, name, NULL);
    if (!rn) rn = name;
    if (!b) return 1;
    buf_printf(b, " case %d: ", k);
    if (setter) { buf_puts(b, "(void)"); emit_sg_accessor(c, id, k, cls->name, name, argc, argv, b); buf_puts(b, "; "); }
    buf_printf(b, "_t%d = ", tr);
    sg_slot_boxed(c, k, setter ? base : rn, b);
    buf_puts(b, "; break;");
    any = 1;
  }
  return any;
}

/* The anonymous Struct / Data class a `new` receiver names statically: a
   `Struct.new(...)` call, or a local the analysis holds one in; -1 else */
static int anon_struct_recv_ci(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  int ci = nt_kind(nt, recv) == NK_CallNode ? anon_struct_ci_for_value(c, recv)
         : nt_kind(nt, recv) == NK_LocalVariableReadNode ? class_var_static_ci(c, recv) : -1;
  return ci >= 0 && ci < c->nclasses && c->classes[ci].is_anon_struct ? ci : -1;
}

/* Push class CI's constant names (its ancestors' too when INHERIT) onto the
   PolyArray _t<TA>, as Module#constants lists them. */
static void emit_class_constants_push(Compiler *c, int ci, int inherit, int ta, Buf *b) {
  const char *names[128], *shown[128];
  int n = collect_class_constants(c, ci, inherit, names, shown, 128, 0, 0);
  /* intern at runtime: a constant name is not otherwise a symbol in the
     program, so comp_sym_intern here would come too late for the
     generated name table and the symbol would render empty */
  for (int k = 0; k < n; k++) {
    /* a constant not assigned yet is not listed */
    if (const_has_flag(comp_const(c, names[k]))) buf_printf(b, " if (cst_%s__set)", names[k]);
    buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_sym(sp_sym_intern(", ta);
    emit_str_literal(b, shown[k]);
    buf_puts(b, ")));");
  }
}

/* Module#constants of the class value CV (a C expression of sp_Class): a
   switch on its class id over the program's classes and modules, each
   listing its own (its ancestors' too when INHERIT), as for a constant
   receiver. A builtin class lists constants the program does not see, so it
   raises rather than answer short. The answer is a PolyArray. */
void emit_class_value_constants(Compiler *c, const char *cv, int inherit, Buf *b) {
  int ta = ++g_tmp;
  Buf cvp; memset(&cvp, 0, sizeof cvp);
  buf_printf(&cvp, "(%s)", cv);
  buf_printf(b, "({ sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d); switch (", ta, ta);
  emit_class_value_key(c, -1, cvp.p, b); buf_puts(b, ") {");
  free(cvp.p);
  for (int k = 0; k < c->nclasses; k++) {
    if (c->classes[k].is_native_class) continue;
    buf_printf(b, " case %d:", k);
    emit_class_constants_push(c, k, inherit, ta, b);
    buf_puts(b, " break;");
  }
  buf_printf(b, " default: sp_raise_cls(\"NotImplementedError\", sp_sprintf(\"Module#constants of %%s: a builtin class's constants are not listed\", sp_class_val_name(sp_box_class(%s)))); }", cv);
  buf_printf(b, " _t%d; })", ta);
}

/* ClassName.singleton_methods / singleton_methods(false), and a class's
   methods(false) (the same list) and private_methods(false) (its private
   class methods beside Class's own), of a constant or of self in the
   class's body (an_class_method_list_foldable): the class methods the
   program defines, a compile-time list like the one above. */
static int emit_class_value_singleton_methods(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  if (!an_class_method_list_foldable(c, name, recv, argc, argv)) return 0;
  const char *cn2 = nt_kind(nt, recv) == NK_ConstantReadNode ? nt_str(nt, recv, "name") : NULL;
  int ci2 = cplan_class_receiver(c, recv, 0);
  int all = argc == 0 || nt_kind(nt, argv[0]) == NK_TrueNode;
  int priv = sp_streq(name, "private_methods");
  ReflNames r = {0};
  /* the class side where the list runs, its own methods alone for `false` */
  if (ci2 >= 0) refl_at(&r, id, ci2, CT_CMETHOD | (all ? 0 : CT_OWN));
  /* the program's class methods first: a name is noted once, with the
     visibility of its first note, so a reopening's private class method of
     a builtin's name (`private_class_method :try_convert`) keeps the
     builtin's row from showing it */
  if (ci2 >= 0) {
    if (priv) refl_class_private_methods(c, ci2, &r);
    else refl_class_singleton_methods(c, ci2, all, &r);
  }
  /* a reopened builtin's own singleton methods, asked of the constant or
     of self in the reopening's body */
  const char *bcn = cn2 ? cn2 : ci2 >= 0 ? c->classes[ci2].name : NULL;
  if (bcn && !priv) refl_builtin_singleton_methods(bcn, all, &r);
  buf_puts(b, "sp_box_poly_array(");
  refl_emit_sym_array(c, -1, &r, b);
  buf_puts(b, ")");
  refl_free(&r);
  return 1;
}

/* class-variable reflection (class_variable_get, _set, _defined?) with a
   literal @@name on a constant class receiver: resolve to the cvar's C
   global (#2694). 1 when emitted. */
static int emit_cvar_reflection(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name,
                                int recv, int argc, const int *argv) {
  if (!is_cvar_reflection_name(name) || argc < 1) return 0;
  NodeKind aty2_k = nt_kind(nt, argv[0]);
  const char *cvn = (aty2_k == NK_SymbolNode) ? nt_str(nt, argv[0], "value")
                  : (aty2_k == NK_StringNode) ? nt_str(nt, argv[0], "content") : NULL;
  NodeKind rty2_k = nt_kind(nt, recv);
  int ccid = (rty2_k == NK_ConstantReadNode) ? const_node_class_index(c, recv) : -1;
  if (cvn && cvn[0] == '@' && cvn[1] == '@' && ccid < 0)
    ccid = view_class_is(c, recv, ELAB_GAIN_CVARS);   /* a class-tag arm's */
  /* a name written out that is no class variable name (`:"@@x-y"`, `:x`):
     CRuby's NameError when the call runs, its receiver the class and its
     name the text, valued as the call's dead tail (the name's C identifier
     would not even compile), the value argument evaluated first */
  if (cvn && ccid >= 0 && !cvar_name_ok(cvn)) {
    char msg[400]; snprintf(msg, sizeof msg, "'%s' is not allowed as a class variable name", cvn);
    buf_puts(b, "(");
    for (int a = 1; a < argc; a++) { buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[a], b); buf_puts(b, "), "); }
    buf_printf(b, "(sp_raise_cls(\"NameError\", (sp_exc_stage_recv(sp_box_class((sp_Class){%d})), sp_exc_stage_name(", ccid);
    emit_str_literal(b, cvn);
    buf_puts(b, "), ");
    emit_str_literal(b, msg);
    buf_printf(b, ")), %s))", raise_tail_value(repr_of(c, id).as_ty));
    return 1;
  }
  if (cvn && ccid >= 0) {
    int rcid = ccid;   /* the receiver, which the NameError names */
    ccid = comp_cvar_owner(c, ccid, cvn);
    int cvi = comp_cvar_index(&c->classes[ccid], cvn);
    char ref[300]; snprintf(ref, sizeof ref, "cvar_%s_%s", c->classes[ccid].name, cvn + 2);
    if (is_cvar_defined_name(name)) {
      if (cvi >= 0) buf_printf(b, "(%s__set != 0)", ref);
      else buf_puts(b, "0");
      return 1;
    }
    if (cvi >= 0) {
      TyKind ct = c->classes[ccid].cvar_types[cvi];
      /* a variable not set yet raises, as an undeclared one does */
      if (is_cvar_get_name(name)) {
        buf_printf(b, "((%s__set ? (void)0 : ", ref);
        emit_cvar_name_error(c, rcid, cvn, b);
        buf_puts(b, "), ");
        emit_boxed_text(c, ct, ref, b);
        buf_puts(b, ")");
        return 1;
      }
      if (is_cvar_set_name(name) && argc == 2) {
        buf_printf(b, "(%s = ", ref);
        if (ct == TY_POLY) emit_boxed(c, argv[1], b);
        /* (a slot that holds a String's handle takes the String's) */
        else if (ct == TY_STRBUF) { buf_puts(b, "SP_STR_HDL("); emit_expr(c, argv[1], b); buf_puts(b, ")"); }
        else emit_expr(c, argv[1], b);
        buf_puts(b, ", ");
        emit_cvar_set_flag(c, ccid, cvn, 1, b);
        emit_boxed_text(c, ct, ref, b); buf_puts(b, ")");
        return 1;
      }
    }
    else if (is_cvar_get_name(name)) {
      buf_puts(b, "(");
      emit_cvar_name_error(c, rcid, cvn, b);
      buf_puts(b, ", sp_box_nil())");
      return 1;
    }
  }
  return 0;
}

/* An exception class whose own class methods a pick by name may call: a
   reopened builtin one, or a program one some reached code can hold (a
   class no reached code names, and none descends from, has no class
   methods compiled, and no exception of it is raised). */
static int exc_cls_pick_class(Compiler *c, int k) {
  if (!class_is_exc_subclass(c, k) && !class_is_exc_reopen(c, k)) return 0;
  return class_is_exc_reopen(c, k) || is_builtin_reopen(c->classes[k].name) || cplan_class_value_possible(c, k);
}
/* How many such exception classes define class method `name` themselves,
   with no parameter; with str_only, 0 unless each of them answers a String. */
static int exc_cls_name_definers(Compiler *c, int id, const char *name, int str_only) {
  int n = 0;
  for (int k = 0; k < c->nclasses; k++) {
    MethodLookup ml = { .def_class = -1 };
    int kmi = call_target(c, id, k, name, CT_CMETHOD, &ml);
    if (!exc_cls_pick_class(c, k)) continue;
    if (kmi < 0 || ml.def_class != k || comp_scope_copied_away(c, kmi) || c->scopes[kmi].nparams > 0) continue;
    if (str_only && c->scopes[kmi].ret != TY_STRING) return 0;
    n++;
  }
  return n;
}
/* The class value of an exception carries its class by name (cls_id -1):
   a reopened builtin exception class (`class RuntimeError; def self.name`)
   has no arm in the cls_id switch, nor has a program exception class when
   the value holds no id. Of the exception classes that define the class
   method themselves, the one the runtime class reaches first up its
   ancestry answers, as Ruby's lookup does. Emits, for the switch's default
   arm (class value _t<tk>, result _t<tr>), a head that sets the result and
   leaves the switch when one of them answers; nothing when none can. */
static void emit_exc_cls_name_pick(Compiler *c, int id, const char *name, int tk, int tr,
                                   TyKind slot, int onil, int any_id, Buf *b) {
  if (onil) return;
  int xk[32], xm[32], xn = 0;
  for (int k = 0; k < c->nclasses && xn < 32; k++) {
    if (!exc_cls_pick_class(c, k)) continue;
    MethodLookup ml = { .def_class = -1 };
    int kmi = call_target(c, id, k, name, CT_CMETHOD, &ml);
    if (kmi < 0 || ml.def_class != k || comp_scope_copied_away(c, kmi) || c->scopes[kmi].nparams > 0) continue;
    xk[xn] = k; xm[xn] = kmi; xn++;
  }
  if (!xn) return;
  int t = ++g_tmp;
  buf_printf(b, "{ const char *_xc%d = %s_t%d.cls_id < 0 ? sp_class_to_s(_t%d) : NULL; static const char *const _xn%d[] = {",
             t, any_id ? "1 || " : "", tk, tk, t);
  for (int q = 0; q < xn; q++) {
    const char *rn = class_ruby_name(c, xk[q]);
    buf_printf(b, "%s\"%s\"", q ? ", " : "", rn ? rn : c->classes[xk[q]].name);
  }
  /* (only an exception class's name: an unknown name ends the walk at once,
     and a reopened Exception would otherwise answer for any class) */
  buf_printf(b, "}; int _xi%d = _xc%d && (sp_exc_parent_of_name(_xc%d) || !strcmp(_xc%d, \"Exception\") || "
                "(sp_user_exc_parent_fn && sp_user_exc_parent_fn(_xc%d))) ? sp_exc_nearest_cls(_xc%d, _xn%d, %d) : -1; "
                "switch (_xi%d) {", t, t, t, t, t, t, t, xn, t);
  for (int q = 0; q < xn; q++) {
    Scope *s = &c->scopes[xm[q]];
    char call[256];
    if (cmethod_takes_self_cls(c, s)) snprintf(call, sizeof call, "%s(_t%d)", mc_method(c, s), tk);
    else snprintf(call, sizeof call, "%s()", mc_method(c, s));
    TyKind kr = repr_method_ret_storage(s);
    buf_printf(b, " case %d: _t%d = ", q, tr);
    if (slot == TY_POLY && kr != TY_POLY) emit_boxed_ret_call(c, s, call, b);
    else if (slot != TY_POLY && kr == TY_POLY) emit_unbox_text(c, slot, call, b);
    else emit_coerce_text(c, id, kr, slot, CO_HOLD, call, "an exception class method result", b);
    buf_puts(b, "; break;");
  }
  buf_printf(b, " } if (_xi%d >= 0) break; } ", t);
}

/* The default arm of a class-value dispatch over a method of Class's own
   (Module#include?), which some class of the program defines (`def
   self.include?`): a class without its own answers by the Class row, as
   CRuby's lookup reaches Module's. 0 where no row answers the call. */
static int cls_value_row_default(Compiler *c, int id, int recv, const char *name, int argc, const int *argv,
                                 const TyKind *argt, int tk, int tr, TyKind slot, Buf *b) {
  /* the rows of a name answer one kind: the one an argument kind picks is
     the template's, which the arm text below finds */
  const BuiltinOp *op = bop_find(TY_CLASS, name, argc, nt_ref(c->nt, id, "block") >= 0);
  if (!op) return 0;
  TyKind res = bop_native_result(op, TY_CLASS);
  if (res == TY_UNKNOWN || res == TY_VOID || (slot != TY_POLY && slot != res)) return 0;
  char rt[32];
  snprintf(rt, sizeof rt, "_t%d", tk);
  /* the dispatch holds each argument boxed: the row reads it as the kind it
     had, as its own call would have */
  int slots[4], vws[4], n = 0;
  for (int i = 0; i < argc && i < 4; i++) {
    if (argt[i] == TY_POLY || argt[i] == TY_UNKNOWN || comp_ntype(c, argv[i]) != TY_POLY) continue;
    Buf held; memset(&held, 0, sizeof held);
    emit_expr(c, argv[i], &held);
    Buf ub; memset(&ub, 0, sizeof ub);
    emit_unbox_text(c, argt[i], held.p ? held.p : "", &ub);
    slots[n] = view_bind(argv[i], "%s", ub.p ? ub.p : "");
    vws[n++] = view_push(c, argv[i], argt[i]);
    free(held.p); free(ub.p);
  }
  Buf ab; memset(&ab, 0, sizeof ab);
  int ok = emit_builtin_op_arm_text(c, id, recv, TY_CLASS, name, rt, tk, &ab);
  while (n-- > 0) { view_pop(c, vws[n]); view_unbind(slots[n]); }
  if (!ok) { free(ab.p); return 0; }
  buf_printf(b, " default: _t%d = ", tr);
  if (slot == TY_POLY && res != TY_POLY) emit_boxed_text(c, res, ab.p ? ab.p : "", b);
  else buf_puts(b, ab.p ? ab.p : "");
  buf_puts(b, "; break;");
  free(ab.p);
  return 1;
}

/* (a name of class cls's list whose own history the run decides: more than one version, an alias or
   a method body's def, a late or open version, or a visibility word; the names refl_cand_note leaves
   out are skipped) */
typedef struct { Compiler *c; int cls, any; } OwnListVersioned;
static void own_list_versioned_note(void *ud, const char *nm, int vis) {
  OwnListVersioned *v = ud;
  ElabVersion vs[2];
  if (vis < 0 || name_is_synth_method(v->c, nm) || is_initialize_family(nm)) return;
  int n = elab_history_versions(v->c, v->cls, 0, nm, vs, 2);
  LrKind k = n == 1 ? vs[0].v->kind : LR_OPAQUE;
  if (n != 1 || (k != LR_DEF && k != LR_READER && k != LR_WRITER) || vs[0].v->body ||
      elab_versions_late(v->c, nm, vs, n) == 2 || elab_history_open(v->c, v->cls, 0, nm) ||
      elab_history_vis_word(v->c, v->cls, 0, nm))
    v->any = 1;
}

/* ClassName.{,public_,private_,protected_}instance_methods(false):
   compile-time sym array of own methods, filtered by visibility. CRuby's
   `instance_methods` is public+protected; the prefixed forms narrow to a
   single visibility (method_list_vis_mask). Only the own-methods (`false`)
   form is foldable -- the inherited form needs built-in ancestor method sets
   (left to reject). */
static int emit_class_own_instance_methods(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  int vm = is_instance_method_list(name) ? method_list_vis_mask(name) : 0;
  int im_pub = (vm >> SP_VIS_PUBLIC) & 1, im_prot = (vm >> SP_VIS_PROTECTED) & 1, im_priv = (vm >> SP_VIS_PRIVATE) & 1;
  if (!vm || argc != 1 || nt_kind(nt, argv[0]) != NK_FalseNode) return 0;
  /* (a constant's, a class body's self's or a class-tag arm's class, cplan_class_receiver) */
  int ci2 = cplan_class_receiver(c, recv, ELAB_GAIN_METHODS);
  if (ci2 >= 0) {
    ReflNames r = {0};
    refl_at(&r, id, ci2, CT_OWN);
    /* a module's own: what it answers for itself, not what an
       include copied in */
    if (comp_class_is_module(c, &c->classes[ci2]) && cplan_module_listable(c, ci2, name))
      refl_module_own_methods(c, ci2, im_pub, im_prot, im_priv, &r);
    else
      refl_own_instance_methods(c, ci2, im_pub, im_prot, im_priv, 0, &r);
    /* a real sp_PolyArray of boxed symbols, so chained ops like
       `.map(&:to_s).sort` iterate it (a boxed SYM_ARRAY obj is opaque
       to the poly-array path and iterated as empty) */
    buf_puts(b, "sp_box_poly_array(");
    refl_emit_sym_array(c, ci2, &r, b);
    buf_puts(b, ")");
    refl_free(&r);
    return 1;
  }
  /* a class method's self, and the classes below it where the method takes
     its receiving class (cplan_self_list_classes), each listing its own */
  if ((recv < 0 || nt_kind(nt, recv) == NK_SelfNode) && (sp_streq(name, "instance_methods") || sp_streq(name, "public_instance_methods"))) {
    int *ks = malloc(sizeof *ks * (size_t)(c->nclasses > 0 ? c->nclasses : 1)), ci = -1;
    if (!ks) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    unsigned form = 0;
    int nks = cplan_self_list_classes(c, id, recv, name, ks, &ci, &form), dyn = (form & CSL_DYN) != 0, at_site = 0;
    if (nks > 0 && (form & CSL_SPLICE) && g_self && g_emitting_class_id >= 0) ci = g_emitting_class_id, dyn = 0, at_site = 1;
    if (nks > 0 && !dyn) nks = 1, ks[0] = ci;
    /* (a method that neither takes its receiving class nor has it at the site, in a class with a class below
       it that can receive the call, a `class << self` def or an extended module's method: left to raise) */
    if (nks > 0 && !dyn && !at_site) { int nd = 0; comp_descendants(c, ci, &nd); if (nd > 0) nks = 0; }
    /* (a list with such a name is left to raise: this arm reads no cell) */
    OwnListVersioned ver = { c, -1, 0 };
    for (int i = 0; i < nks && !ver.any; i++) ver.cls = ks[i], cplan_list_candidates(c, ks[i], CT_OWN, own_list_versioned_note, &ver);
    if (ver.any) nks = 0;
    if (nks > 0) {
      int rt = ++g_tmp;
      buf_printf(b, "({ sp_PolyArray *_t%d = NULL; ", rt);
      /* (a class made at run time lists its site class's: class_value_key) */
      if (dyn) { buf_puts(b, "switch ("); emit_class_value_key(c, -1, "_sp_cls", b); buf_puts(b, ") {"); }
      for (int i = 0; i < nks; i++) {
        ReflNames r = {0};
        refl_at(&r, id, ks[i], CT_OWN);
        refl_own_instance_methods(c, ks[i], im_pub, im_prot, im_priv, 0, &r);
        if (dyn) buf_printf(b, " case %d:", ks[i]);
        buf_printf(b, " _t%d = ", rt);
        refl_emit_sym_array(c, ks[i], &r, b);
        buf_puts(b, ";");
        if (dyn) buf_puts(b, " break;");
        refl_free(&r);
      }
      if (dyn) buf_puts(b, " default: break; }");
      buf_printf(b, " sp_box_poly_array(_t%d ? _t%d : sp_PolyArray_new()); })", rt, rt);
      free(ks);
      return 1;
    }
    free(ks);
  }
  /* a class held in a value: a switch on its class id over the
     classes the walk bounds it to, each listing its own */
  const char *cv = ci2 < 0 ? cls_value_recv_classes(c, id, recv) : NULL;
  int any = 0, untold = 0, named = 0;
  for (int k = 0; cv && k < c->nclasses; k++) {
    int u = cv[k] && own_list_order_untold(c, id, k, cv[k], im_pub, im_prot, im_priv);
    any |= cv[k] && !u; untold |= u; named |= cv[k] & CV_VALUE;
  }
  /* (where only sites' values reach it, one whose order is untold leaves
     the whole list to the refusal, as before the walk bounded them) */
  if (untold && !named) any = 0;
  if (any) {
    int tc = ++g_tmp, rt = ++g_tmp;
    char clv[24]; snprintf(clv, sizeof clv, "_cl%d", tc);
    buf_printf(b, "({ sp_Class _cl%d = ", tc); emit_expr(c, recv, b);
    buf_printf(b, "; sp_PolyArray *_t%d = NULL; switch (", rt); emit_class_value_key(c, recv, clv, b); buf_puts(b, ") {");
    for (int k = 0; k < c->nclasses; k++) {
      if (!cv[k] || own_list_order_untold(c, id, k, cv[k], im_pub, im_prot, im_priv)) continue;
      ReflNames r = {0};
      refl_at(&r, id, k, CT_OWN);
      if (comp_class_is_module(c, &c->classes[k]) && cplan_module_listable(c, k, name))
        refl_module_own_methods(c, k, im_pub, im_prot, im_priv, &r);
      else
        refl_own_instance_methods(c, k, im_pub, im_prot, im_priv, 0, &r);
      buf_printf(b, " case %d: _t%d = ", k, rt);
      refl_emit_sym_array(c, k, &r, b);
      buf_puts(b, "; break;");
      refl_free(&r);
    }
    cls_value_unlisted_default(name, tc, b);
    buf_printf(b, " sp_box_poly_array(_t%d ? _t%d : sp_PolyArray_new()); })", rt, rt);
    return 1;
  }
  return 0;
}

/* `recv.class` (call id): the receiver's class value, compile-time for the
   types that know it, a builtin's as emit_builtin_class_value writes it; 0
   when the receiver's class answers the call itself (a user `def class`, a
   Data/Struct member `:class`, #2975), which the user dispatch runs -- not
   the builtin's own call (builtin_only: the call a super is lowered to). */
static int emit_recv_class_value(Compiler *c, int id, Buf *b, const NodeTable *nt, int recv) {
  /* top-level `self.class` (and inside a top-level def): self is main, an
     Object instance, so the class is Object -- the SelfNode has no C slot at
     top level and previously fell through unsupported (#3035) */
  if (nt_kind(nt, recv) == NK_SelfNode && self_is_main(c, recv)) {
    emit_builtin_class_value(c, "Object", b);
    return 1;
  }
  TyKind rt0 = comp_recv_type(c, recv);  /* empty-literal receivers coerce */
  if (!(ty_is_object(rt0) && ty_object_class(rt0) < c->nclasses && call_answers(c, id, ty_object_class(rt0), "class", 0, NULL))) {
    TyKind rt = rt0;
    /* When emitting a scope transplanted from a builtin-reopen class (Object/Array/
       Numeric), self is sp_RbVal even if the nscope-based type says otherwise.
       Override the inferred type to TY_POLY so we get sp_poly_class_name(self).
       Exception: TrueClass/FalseClass use int self; keep TY_BOOL for ternary. */
    if (g_emitting_class_id >= 0 &&
        nt_kind(nt, recv) == NK_SelfNode &&
        is_builtin_reopen(c->classes[g_emitting_class_id].name)) {
      const char *ecn = c->classes[g_emitting_class_id].name;
      /* an IO reopening's self is the sp_File handle, an Enumerator's the sp_Enumerator */
      if (!sp_streq(ecn, "TrueClass") && !sp_streq(ecn, "FalseClass") && !io_family_class(c, g_emitting_class_id) && !sp_streq(ecn, "Enumerator"))
        rt = TY_POLY;
    }
    /* self in the program's String is any String or String subclass instance:
       its class is read off the box as a boxed String's is */
    if (nt_kind(nt, recv) == NK_SelfNode && program_has_strsub(c)) {
      const Scope *ss = comp_scope_of(c, recv);
      if (ss && ss->class_id >= 0 && ss->class_id == comp_core_class(c, CORE_STRING)) rt = TY_STRING;
    }
    /* MatchData is nullable (nil on no-match): .class checks at run time so a
       non-match reports NilClass, not MatchData (#2311) */
    if (rt == TY_MATCHDATA) {
      int tm = ++g_tmp;
      buf_printf(b, "({ sp_MatchData *_t%d = ", tm); emit_expr(c, recv, b);
      buf_printf(b, "; _t%d ? ", tm); emit_builtin_class_value(c, "MatchData", b);
      buf_puts(b, " : "); emit_builtin_class_value(c, "NilClass", b); buf_puts(b, "; })");
      return 1;
    }
    if ((rt == TY_STRING || rt == TY_STRBUF) && program_has_strsub(c)) {
      buf_puts(b, "sp_poly_class_val(");
      emit_boxed(c, recv, b);
      buf_puts(b, ")");
      return 1;
    }
    const char *cn = NULL;
    switch (rt) {
    case TY_INT: cn = "Integer"; break;
    case TY_FLOAT: cn = "Float"; break;
    case TY_STRING: cn = "String"; break;
    case TY_SYMBOL: cn = "Symbol"; break;
    case TY_RANGE: cn = "Range"; break;
    case TY_TIME: cn = "Time"; break;
    case TY_FIBER: cn = "Fiber"; break;
    case TY_ENUMERATOR: {
      /* a chain built by Enumerable#chain / Enumerator#+ reports as
         Enumerator::Chain, and a product Enumerator::Product; every other
         enumerator is an Enumerator (#2545). The slot holds NULL for nil, as
         `v&.each` answers for a nil `v`: that is a NilClass, as a MatchData
         slot's no-match is. */
      int te = ++g_tmp;
      buf_printf(b, "({ sp_Enumerator *_t%d = ", te); emit_expr(c, recv, b);
      buf_printf(b, "; !_t%d ? ", te); emit_builtin_class_value(c, "NilClass", b);
      buf_printf(b, " : _t%d->is_chain ? ", te); emit_builtin_class_value(c, "Enumerator::Chain", b);
      buf_printf(b, " : _t%d->is_product ? ", te); emit_builtin_class_value(c, "Enumerator::Product", b);
      buf_puts(b, " : "); emit_builtin_class_value(c, "Enumerator", b); buf_puts(b, "; })");
      return 1;
    }
    case TY_DIR: cn = "Dir"; break;
    case TY_ADDRINFO: cn = "Addrinfo"; break;
    case TY_SOCKOPT: cn = "Socket::Option"; break;
    case TY_OPENSTRUCT: cn = "OpenStruct"; break;
    case TY_TMS: cn = "Process::Tms"; break;
    case TY_THREAD: cn = "Thread"; break;
    case TY_QUEUE: {
      /* Queue and SizedQueue share one runtime object, so the name comes from
         the bound rather than the static type -- a SizedQueue reported itself
         as Thread::Queue (#3466). */
      int tq2 = ++g_tmp;
      buf_printf(b, "({ sp_queue *_t%d = ", tq2); emit_expr(c, recv, b);
      /* a NULL slot is nil, whose class is NilClass */
      if (node_may_be_null_nil(c, recv)) {
        buf_printf(b, "; _t%d ? ((sp_Class){(sp_int)%d, sp_Queue_class_name(_t%d)}) : ",
                   tq2, builtin_class_id("Queue"), tq2);
        emit_builtin_class_value(c, "NilClass", b); buf_puts(b, "; })");
      }
      else
        buf_printf(b, "; ((sp_Class){(sp_int)%d, sp_Queue_class_name(_t%d)}); })",
                   builtin_class_id("Queue"), tq2);
      return 1;
    }
    case TY_MUTEX: cn = "Thread::Mutex"; break;
    case TY_CONDVAR: cn = "Thread::ConditionVariable"; break;
    case TY_IO: {
      /* a stat handle is a File::Stat (#2841); a path-backed handle is a
         File; a raw stream (STDOUT, pipe end) is an IO (#2797) */
      /* The handle kind names its class; sp_io_kind_name is the single
         authority (it also drives #is_a? and the NoMethodError texts). Each
         socket class carries its real builtin id so the class VALUE walks the
         same ancestor chain a constant does. */
      int tio = ++g_tmp;
      buf_printf(b, "({ sp_File *_t%d = ", tio); emit_expr(c, recv, b);
      buf_printf(b, "; const char *_k%d = (_t%d && _t%d->mode &&"
                    " (strcmp(_t%d->mode, \"stat\") == 0 || strcmp(_t%d->mode, \"lstat\") == 0))"
                    " ? SPL(\"File::Stat\") : sp_io_kind_name(_t%d); ",
                 tio, tio, tio, tio, tio, tio);
      static const struct { const char *k; int id; } IO_KIND_CLS[] = {
        { "TCPSocket", -168 }, { "TCPServer", -169 }, { "UDPSocket", -170 },
        { "UNIXSocket", -171 }, { "UNIXServer", -172 }, { "Socket", -173 },
        { "File", -121 }, { "IO", -120 }, { NULL, 0 }
      };
      for (int ki = 0; IO_KIND_CLS[ki].k; ki++)
        buf_printf(b, "strcmp(_k%d, \"%s\") == 0 ? ((sp_Class){(sp_int)%d, NULL}) : ",
                   tio, IO_KIND_CLS[ki].k, IO_KIND_CLS[ki].id);
      buf_printf(b, "((sp_Class){(sp_int)-1, _k%d}); })", tio);
      return 1;
    }
    case TY_ARGF: cn = "ARGF.class"; break;  /* ARGF's singleton class name (CRuby) */
    case TY_NIL: cn = "NilClass"; break;
    case TY_METHOD: cn = method_expr_is_unbound(c, recv) ? "UnboundMethod" : "Method"; break;
    case TY_MATCHDATA: cn = "MatchData"; break;
    case TY_REGEX: cn = "Regexp"; break;
    case TY_PROC: case TY_CURRY: cn = "Proc"; break;  /* a curried proc is a Proc (#2651) */
    case TY_COMPLEX: cn = "Complex"; break;
    case TY_RATIONAL: cn = "Rational"; break;
    default: break;
    }
    if (ty_is_array(rt)) cn = "Array";
    else if (ty_is_hash(rt)) cn = "Hash";
    else if (ty_is_object(rt)) {
      /* user object: .class returns a TY_CLASS value */
      int _cidx = ty_object_class(rt);
      /* a value-type instance has the class's static cls_id (no NULL case);
         the receiver is still evaluated for its side effects */
      if (comp_ty_value_obj(c, rt)) {
        buf_puts(b, "((void)("); emit_expr(c, recv, b);
        buf_printf(b, "), ((sp_Class){%d}))", _cidx);
        return 1;
      }
      /* A bare Object/BasicObject instance uses the runtime sp_Object struct
         ({uint8_t _pad}) -- it has no cls_id field to read (every generated
         user-class struct does). Its class is statically that base, so emit the
         name-backed value and side-effect-eval the receiver. */
      const char *_ocn = _cidx >= 0 && _cidx < c->nclasses ? c->classes[_cidx].name : NULL;
      if (_ocn && (is_object_base_name(_ocn))) {
        buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b);
        buf_puts(b, "), "); emit_builtin_class_value(c, _ocn, b); buf_puts(b, ")");
        return 1;
      }
      /* a native-bound class's struct is opaque in the generated TU (no
         cls_id deref possible); its class is statically known, and is its
         index alone like every program class's value: the qualified Ruby
         name (a native_struct may declare "IO::Buffer" over a leaf-keyed
         class) renders from the index. */
      if (_cidx >= 0 && c->classes[_cidx].is_native_class) {
        buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b);
        buf_printf(b, "), ((sp_Class){(sp_int)%d}))", _cidx);
        return 1;
      }
      /* an exception subclass shares sp_Exception's layout (no cls_id
         member); its runtime class is the carried cls_name */
      if (_cidx >= 0 && class_is_exc_subclass(c, _cidx)) {
        /* evaluate the receiver BEFORE writing the temp's declaration head:
           its emission may hoist declarations of its own into g_pre */
        int _texc = ++g_tmp;
        Buf _eb = expr_buf(c, recv);
        emit_ctype(c, rt, g_pre); buf_printf(g_pre, " _t%d = ", _texc);
        buf_puts(g_pre, _eb.p ? _eb.p : ""); buf_puts(g_pre, ";\n"); free(_eb.p);
        /* by its own id (sp_user_exc_class), so #superclass and #ancestors
           walk the user chain */
        buf_printf(b, "(_t%d ? sp_user_exc_class(sp_exc_class_name((sp_Exception *)_t%d)) : ", _texc, _texc);
        emit_builtin_class_value(c, "NilClass", b); buf_puts(b, ")");
        return 1;
      }
      int _tobj = ++g_tmp;
      Buf _rb = expr_buf(c, recv);
      emit_ctype(c, rt, g_pre); buf_printf(g_pre, " _t%d = ", _tobj);
      buf_puts(g_pre, _rb.p ? _rb.p : ""); buf_puts(g_pre, ";\n"); free(_rb.p);
      /* a heap object slot's NULL is nil, whose class is NilClass (self is
         never nil) */
      int _nilcls = comp_ty_value_obj(c, rt) || nt_kind(c->nt, recv) == NK_SelfNode
                      ? _cidx : cv_builtin_class_id(c, "NilClass");
      /* a singleton class answers as the class it hides behind, the Object
         stand-in as Object: `o.class == Foo` holds after `def o.m` */
      char to[24], tv[32];
      snprintf(to, sizeof to, "_t%d", _tobj); snprintf(tv, sizeof tv, "_t%d->cls_id", _tobj);
      buf_printf(b, "((sp_Class){_t%d ? ", _tobj); emit_visible_cls_id(c, _cidx, to, tv, 1, b);
      buf_printf(b, " : %d})", _nilcls);
      return 1;
    }
    if (cn && (rt == TY_INT || rt == TY_FLOAT)) {
      /* a nullable Integer / Float slot (a nil-returning <=>, a missing key)
         reports NilClass when it holds nil, matching how p prints it; a plain
         one is never nil */
      const char *cls = rt == TY_INT ? "Integer" : "Float";
      if (node_has_oint_form(c, recv)) {
        int tcv = ++g_tmp;
        buf_printf(b, "({ %s _t%d = ", oint_ctype(rt), tcv); emit_oint_expr(c, recv, rt, b);
        buf_printf(b, "; _t%d.nil ? ", tcv); emit_builtin_class_value(c, "NilClass", b);
        buf_puts(b, " : "); emit_builtin_class_value(c, cls, b); buf_puts(b, "; })");
      }
      else {
        buf_puts(b, "({ (void)("); emit_expr_for_effect(c, recv, b);
        buf_puts(b, "); "); emit_builtin_class_value(c, cls, b); buf_puts(b, "; })");
      }
      return 1;
    }
    if (cn && ty_null_is_nil(rt) && node_may_be_null_nil(c, recv)) {
      /* NULL is this pointer slot's nil, whose class is NilClass */
      int tcv = ++g_tmp;
      Buf crb = expr_buf(c, recv);
      buf_puts(b, "({ "); emit_ctype(c, rt, b);
      buf_printf(b, " _t%d = %s; _t%d ? ", tcv, crb.p ? crb.p : "0", tcv); emit_builtin_class_value(c, cn, b);
      buf_puts(b, " : "); emit_builtin_class_value(c, "NilClass", b); buf_puts(b, "; })");
      free(crb.p);
      return 1;
    }
    if (cn) {
      /* a first-class name-backed Class value; the receiver is side-effect-
         evaluated when it is not a plain read */
      buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b);
      buf_puts(b, "), "); emit_builtin_class_value(c, cn, b); buf_puts(b, ")");
      return 1;
    }
    if (rt == TY_BOOL) {
      buf_puts(b, "(("); emit_expr(c, recv, b);
      buf_puts(b, ") ? "); emit_builtin_class_value(c, "TrueClass", b);
      buf_puts(b, " : "); emit_builtin_class_value(c, "FalseClass", b); buf_puts(b, ")");
      return 1;
    }
    if (rt == TY_POLY) {
      /* a rescued exception boxes under SP_BUILTIN_EXCEPTION: one of a
         class of the program answers that class's own id, as the typed
         receiver does (sp_user_exc_class), so #ancestors and #include? walk
         its modules and its user parents */
      int nxs = 0;
      if (g_needs_class_machinery && comp_exc_subclasses(c, &nxs) && nxs > 0) {
        int tv = ++g_tmp;
        /* (boxed: the receiver's representation may be a String handle's
           where its type is poly -- a `self` the dispatcher of a conditional
           def names the class of, in a String reopening whose self is a
           handle -- and the read face of a handle is its bytes) */
        buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_boxed(c, recv, b);
        buf_printf(b, "; (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_EXCEPTION && _t%d.v.p) ? "
                   "sp_user_exc_class(sp_exc_class_name((sp_Exception *)_t%d.v.p)) : sp_poly_class_val(_t%d); })",
                   tv, tv, tv, tv, tv);
        return 1;
      }
      buf_puts(b, "sp_poly_class_val("); emit_boxed(c, recv, b); buf_puts(b, ")");
      return 1;
    }
  }
  return 0;
}

int emit_call_class_value_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  /* SomeClass.superclass -> the parent class as sp_Class value */
  if (recv >= 0 && argc == 0 && sp_streq(name, "superclass") &&
      nt_kind(nt, recv) == NK_ConstantReadNode &&
      nt_str(nt, recv, "name")) {
    int ci = const_node_class_index(c, recv);
    if (ci >= 0) {
      /* superclass is Class's: a module raises NoMethodError (#10751) */
      if (comp_class_is_module(c, &c->classes[ci])) {
        const char *mn = class_ruby_name(c, ci); if (!mn) mn = c->classes[ci].name;
        buf_printf(b, "(sp_raise_cls(\"NoMethodError\", sp_stage_recv_msg(\"undefined method 'superclass' for module %s\", sp_box_class((sp_Class){%d}))), (sp_Class){0})", mn, ci);
        return 1;
      }
      int par = c->classes[ci].parent;
      if (par >= 0) { buf_printf(b, "((sp_Class){%d})", par); return 1; }
      /* a reopened builtin class: the builtin's own superclass */
      int rbid = reopened_builtin_chain_id(c, ci);
      if (rbid) { emit_cv_canon(c, b, "sp_builtin_superclass(((sp_Class){%d}))", rbid); return 1; }
      /* the builtin above it: the row the generated sp_class_superclass
         table carries, by name for an id-less exception (LoadError) */
      const char *bpn = class_builtin_superclass_name(c, ci);
      if (bpn) emit_builtin_class_value(c, bpn, b);
      else buf_printf(b, "((sp_Class){%d})", class_builtin_superclass(c, ci));
      return 1;
    }
  }

  if (recv >= 0 && is_class_query(name) && argc == 0 && emit_recv_class_value(c, id, b, nt, recv)) return 1;

  /* Module#< / <= / > / >= / <=> with one side boxed: a class value read out
     of an Array or Hash ordered against a class, or a class ordered against
     a boxed operand. Answered at run time with the tri-state result. A class
     that defines the operator itself (`def self.<(o)`) keeps its own method,
     which the class-method dispatch below calls. */
  if (recv >= 0 && argc == 1 && (is_cmp_op(name) || sp_streq(name, "<=>")) &&
      repr_of(c, id).kind == RK_BOXED) {
    Repr crr = repr_of(c, recv);
    TyKind crt = crr.as_ty, cat = repr_of(c, argv[0]).as_ty;
    int own_op = 0;
    if (crt == TY_CLASS) {
      int oci = class_recv_static_ci(c, recv);
      own_op = oci >= 0 && call_target(c, id, oci, name, CT_CMETHOD, NULL) >= 0;
    }
    if (!own_op && ((crt == TY_CLASS && cat != TY_CLASS) || (crr.kind == RK_BOXED && cat == TY_CLASS))) {
      int op = sp_streq(name, "<") ? 0 : sp_streq(name, "<=") ? 1 :
               sp_streq(name, ">") ? 2 : sp_streq(name, ">=") ? 3 : 4;
      buf_puts(b, "sp_class_op_rv("); emit_boxed(c, recv, b);
      buf_puts(b, ", "); emit_boxed(c, argv[0], b);
      buf_printf(b, ", %d)", op);
      return 1;
    }
  }

  if (emit_class_instance_methods_all(c, id, b, nt, name, recv, argc, argv)) return 1;
  /* (the `(false)` form with no receiver in a class method) */
  if (recv < 0 && emit_class_own_instance_methods(c, id, b, nt, name, recv, argc, argv)) return 1;
  /* TY_CLASS method dispatch */
  if (recv >= 0 && comp_ntype(c, recv) == TY_CLASS) {
    int _clt = ++g_tmp;
    /* a class's singleton class: its id past the real ones (sp_sclass_id);
       one known only by name, or a singleton class's own, is not modeled */
    if (sclass_value_call(c, id)) {
      buf_printf(b, "({ sp_Class _cl%d = ", _clt); emit_expr(c, recv, b);
      buf_printf(b, "; if (_cl%d.name || sp_class_sclass_p(_cl%d)) sp_raise_cls(\"NotImplementedError\", "
                    "sp_sprintf(SPL(\"spinel: the singleton class of %%s is not modeled\"), %s(_cl%d))); "
                    "(sp_Class){sp_sclass_id(_cl%d.cls_id), NULL}; })",
                 _clt, _clt, comp_class_display_fn(c), _clt, _clt);
      return 1;
    }
    /* A user-defined singleton (def self.name / to_s / inspect) shadows the
       builtin stringification; a statically-named receiver falls through to
       the class-method dispatch below. */
    int cls_shadowed = 0;
    if (nt_type(nt, recv) &&
        (nt_kind(nt, recv) == NK_ConstantReadNode ||
         nt_kind(nt, recv) == NK_ConstantPathNode) &&   /* `Outer::Nested.name(x)`: the leaf keys the class (#4526) */
        key_name(c, recv)) {
      int sci = const_node_class_index(c, recv);
      if (sci >= 0 && call_target(c, id, sci, name, CT_CMETHOD, NULL) >= 0) cls_shadowed = 1;
    }
    /* a local naming one class that has its own, or a class known only at
       run time where some class has: the class method dispatch below, whose
       default answers Module#name for the rest */
    /* (not the Module#name a boxed value's dispatch asks for the classes
       without one, emit_poly_cls_value_builtin, which faces it a Class) */
    int fnode = -1; TyKind fkind = TY_UNKNOWN;
    int cls_face = view_face_top(&fnode, &fkind) && fnode == recv && fkind == TY_CLASS;
    if (!cls_shadowed && !cls_face && is_name_reader(name) &&
        (argc == 0 || class_name_reader_argc_raises(c, id, name, argc, argv))) {
      int ncc = 0;
      if (class_recv_user_cmethod(c, id, recv, name) >= 0) cls_shadowed = 1;
      else if (class_recv_static_ci(c, recv) < 0 && class_recv_is_dynamic(c, recv)) {
        comp_cmethod_candidates(c, name, &ncc);
        if (ncc > 0) cls_shadowed = 1;
      }
    }
    if (!cls_shadowed &&
        is_name_reader(name)) {
      /* An anonymous Struct/Data class has no name: CRuby answers nil for
         #name (and an `#<Class:0x...>`-shaped #to_s). The synthetic
         StructAnon_<n> the compiler keys it by is not a Ruby-visible name. */
      /* Module#name / to_s / inspect take no argument: CRuby raises the
         arity ArgumentError after it reads the receiver and the arguments
         (an anonymous Struct class too) */
      if (argc > 0 && emit_class_name_reader_arity(c, id, name, recv, argc, argv, b)) return 1;
      if (sp_streq(name, "name")) {
        /* the anon class is registered keyed to the node that produced it
           (analyze_scope), so the receiver node identifies it */
        int acid = anon_struct_ci_for_value(c, recv);
        /* the class is just as anonymous when a local holds it (`k =
           Struct.new(:a); k.name`): resolve the read to the same class the
           write registered (#3827) */
        if (acid < 0) {
          int rcid = class_var_static_ci(c, recv);
          if (rcid >= 0 && rcid < c->nclasses && c->classes[rcid].is_anon_struct) acid = rcid;
        }
        if (acid >= 0) {
          buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b);
          buf_puts(b, "), (const char *)NULL)");
          return 1;
        }
      }
      buf_printf(b, "({ sp_Class _cl%d = ", _clt); emit_expr(c, recv, b);
      buf_printf(b, "; %s(_cl%d); })",
                 comp_class_reader_fn(c, name, 0), _clt);
      return 1;
    }
    if (sp_streq(name, "nil?")) {
      /* a class value is nil only when it is the nil-class sentinel
         (BasicObject#superclass); every real class is non-nil (#2654) */
      buf_printf(b, "({ sp_Class _cl%d = ", _clt); emit_expr(c, recv, b);
      buf_printf(b, "; sp_class_nil_p(_cl%d); })", _clt);
      return 1;
    }
    /* Thread.current / Fiber.current through a class value -- activesupport's
       IsolatedExecutionState keeps its scope as the class itself,
       `@scope.current.active_support_execution_state` -- answers the boxed
       handle of the class the value names; a user class method of that name
       keeps the dispatch below. */
    if (sp_streq(name, "current") && argc == 0 && nt_type(nt, recv) &&
        nt_kind(nt, recv) != NK_ConstantReadNode && nt_kind(nt, recv) != NK_ConstantPathNode) {
      int ncc = 0; comp_cmethod_candidates(c, name, &ncc);
      if (ncc == 0) {
        char cid_expr[40]; snprintf(cid_expr, sizeof cid_expr, "_cl%d.cls_id", _clt);
        buf_printf(b, "({ sp_Class _cl%d = ", _clt); emit_expr(c, recv, b);
        buf_puts(b, "; "); emit_class_id_is(c, CORE_THREAD, cid_expr, b); buf_puts(b, " ? ");
        emit_boxed_text(c, TY_THREAD, "sp_Thread_current()", b);
        buf_puts(b, " : "); emit_class_id_is(c, CORE_FIBER, cid_expr, b); buf_puts(b, " ? ");
        emit_boxed_text(c, TY_FIBER, "sp_fiber_current", b);
        buf_puts(b, " : (sp_raise_cls(\"NoMethodError\", (&(\"\\xff\" \"undefined method 'current' for class\")[1])), sp_box_nil()); })");
        return 1;
      }
    }
    /* Class/Module#freeze flips the per-class runtime flag (a class value is
       an unboxed {cls_id, name}, so the flag lives in a global map); frozen?
       reads it back (#3101). */
    if (sp_streq(name, "freeze") && argc == 0) {
      int _cft = ++g_tmp;
      buf_printf(b, "({ sp_Class _cl%d = ", _cft); emit_expr(c, recv, b);
      buf_printf(b, "; sp_class_freeze_id(_cl%d.cls_id); _cl%d; })", _cft, _cft);
      return 1;
    }
    if (sp_streq(name, "frozen?") && argc == 0) {
      int _cft = ++g_tmp;
      buf_printf(b, "({ sp_Class _cl%d = ", _cft); emit_expr(c, recv, b);
      buf_printf(b, "; sp_class_frozen_id(_cl%d.cls_id); })", _cft);
      return 1;
    }
    /* const_defined?(:NAME) with a literal name answers at compile time from
       the (flat) constant and class tables -- constants carry no class
       qualifier in the registry, so this is the same namespace a read
       resolves against. */
    if (sp_streq(name, "const_defined?") && argc == 1 && class_recv_user_cmethod(c, id, recv, name) < 0) {
      NodeKind a0k = nt_kind(nt, argv[0]);
      const char *cn0 = NULL;
      if (a0k == NK_SymbolNode) cn0 = nt_str(nt, argv[0], "value");
      else if (a0k == NK_StringNode) cn0 = nt_str(nt, argv[0], "unescaped");
      if (cn0) {
        if (const_name_is_wrong(cn0)) {
          buf_printf(b, "((void)("); emit_expr_for_effect(c, recv, b);
          buf_printf(b, "), sp_raise_cls(\"NameError\", sp_sprintf(\"wrong constant name %%s\", ");
          emit_str_literal(b, cn0);
          buf_printf(b, ")), 0)");
          return 1;
        }
        const NodeKind rk0 = nt_kind(nt, recv);
        if (rk0 == NK_ConstantReadNode && sp_streq(nt_str(nt, recv, "name"), "Socket") &&
            sp_feature_required("socket")) {
          buf_printf(b, "(sp_sock_const(\"%s\") >= 0)", cn0);
          return 1;
        }
        int vci = view_class_is(c, recv, ELAB_GAIN_CONSTS);   /* a class-tag arm's: as its class's literal */
        int lit0 = vci >= 0 || rk0 == NK_ConstantReadNode || rk0 == NK_ConstantPathNode;
        int rk0c = lit0 ? (vci >= 0 ? vci : const_get_recv_class(c, id, recv)) : CG_NONE;
        int yes = lit0 ? const_defined_from(c, rk0c, cn0) &&
                         !(vci < 0 && const_defined_basic_object_misses(c, recv, cn0))
                       : const_defined_known(c, CG_NONE, cn0);
        /* a constant two modules own (A__X, B__X) has no flat X: the classes
           that see it answer below */
        if (!lit0 && !yes) yes = const_defined_any_class(c, cn0);
        /* a Class known only at run time: the classes that see the constant,
           as its literal form decides for one (#9876); a top-level one, or
           a qualified name, every class sees */
        /* a top-level name (a builtin's, a well-known one, the program's):
           every class but those below BasicObject, which reach no Object
           (const_defined_from) */
        if (!lit0 && yes && !strstr(cn0, "::") && const_defined_top_level(c, cn0)) {
          int nb = 0, bo = !sp_streq(cn0, "BasicObject") && comp_builtin_class_named(c, "BasicObject") < 0;
          for (int k = 0; k < c->nclasses; k++) nb += class_below_object(c, k) && !const_defined_from(c, k, cn0);
          if (nb > 0 || bo) {
            int tc = ++g_tmp;
            buf_printf(b, "({ sp_Class _t%d = ", tc); emit_expr(c, recv, b);
            buf_puts(b, "; !(0");
            /* BasicObject itself (no class of the table: its builtin id) */
            if (bo) buf_printf(b, " || _t%d.cls_id == %d", tc, builtin_class_id("BasicObject"));
            char tcn[24], key[64]; snprintf(tcn, sizeof tcn, "_t%d", tc);
            class_value_key(c, -1, tcn, key, sizeof key);
            for (int k = 0; k < c->nclasses; k++)
              if (class_below_object(c, k) && !const_defined_from(c, k, cn0)) buf_printf(b, " || %s == %d", key, k);
            buf_puts(b, ")");
            /* a constant not assigned yet is not defined: asked at run time */
            if (const_has_flag(comp_const(c, cn0))) buf_printf(b, " && cst_%s__set", cn0);
            buf_puts(b, "; })");
            return 1;
          }
        }
        if (!lit0 && yes && !strstr(cn0, "::") && !const_defined_top_level(c, cn0)) {
          int tc = ++g_tmp;
          buf_printf(b, "({ sp_Class _t%d = ", tc); emit_expr(c, recv, b);
          buf_printf(b, "; (0");
          /* each class with the slot it finds: a constant two modules
             own is keyed by its owner, with that key's set flag */
          for (int k = 0; k < c->nclasses; k++) {
            if (!const_seen_by_class(c, k, cn0)) continue;
            LocalVar *klv = const_defined_slot(c, k, cn0);
            char tcn[24], key[64]; snprintf(tcn, sizeof tcn, "_t%d", tc);
            class_value_key(c, -1, tcn, key, sizeof key);
            if (const_has_flag(klv)) buf_printf(b, " || (%s == %d && cst_%s__set)", key, k, klv->name);
            else buf_printf(b, " || %s == %d", key, k);
          }
          buf_puts(b, ")");
          buf_puts(b, "; })");
          return 1;
        }
        char bt[160];
        const char *bcd = !yes && vci < 0 && lit0 ? builtin_const_defined_text(c, recv, rk0c, cn0, 0, bt, sizeof bt) : NULL;
        buf_printf(b, "((void)("); emit_expr_for_effect(c, recv, b);
        /* a constant not assigned yet is not defined: asked at run time */
        LocalVar *cd0 = const_defined_slot(c, rk0c, cn0);
        if (yes && const_has_flag(cd0)) buf_printf(b, "), cst_%s__set)", cd0->name);
        else if (bcd) buf_printf(b, "), %s)", bcd);
        else buf_printf(b, "), %d)", yes);
        return 1;
      }
    }
    if (sp_streq(name, "class")) {
      buf_printf(b, "({ sp_Class _cl%da = ", _clt); emit_expr(c, recv, b);
      buf_printf(b, "; sp_class_is_module_val(_cl%da)?", _clt);
      emit_builtin_class_value(c, "Module", b); buf_puts(b, ":");
      emit_builtin_class_value(c, "Class", b); buf_puts(b, "; })");
      return 1;
    }
    if (sp_streq(name, "superclass") && argc == 0) {
      /* sp_class_superclass only knows the user chain; a builtin class needs
         sp_builtin_superclass (Integer -> Numeric), as sp_class_is_ancestor
         already dispatches, its answer named as the compiler names a class
         (emit_cv_canon). BasicObject (the root) yields the nil-class
         sentinel there (#2654). A Module has no #superclass -> NoMethodError. */
      buf_printf(b, "({ sp_Class _cl%d = ", _clt); emit_expr(c, recv, b);
      buf_printf(b, "; sp_class_is_module_val(_cl%d) ? "
                    "(sp_raise_cls(\"NoMethodError\", sp_sprintf(\"undefined method 'superclass' for module %%s\", %s(_cl%d))), (sp_Class){0}) : "
                    , _clt, comp_class_display_fn(c), _clt);
      emit_cv_canon(c, b, "(_cl%d.cls_id>=0?sp_class_superclass(_cl%d):sp_builtin_superclass(_cl%d))", _clt, _clt, _clt);
      buf_puts(b, "; })");
      return 1;
    }
    if (sp_streq(name, "ancestors") && argc == 0) {
      buf_printf(b, "({ sp_Class _cl%d = ", _clt); emit_expr(c, recv, b);
      buf_printf(b, "; sp_class_ancestors(_cl%d); })", _clt);
      return 1;
    }
    /* Module#included_modules: the module ancestors (#2674) */
    if (sp_streq(name, "included_modules") && argc == 0) {
      buf_printf(b, "({ sp_Class _cl%d = ", _clt); emit_expr(c, recv, b);
      buf_printf(b, "; sp_class_included_modules(_cl%d); })", _clt);
      return 1;
    }
    /* Module#constants: the constant registry is a flat namespace with no class
       qualifier, so recover the ownership from the AST -- a class/module's own
       constants are the ConstantWriteNodes in its body (across reopenings).
       CRuby lists them per ancestor in ancestors order (own, then prepended and
       included modules, then the superclass chain), stopping before Object,
       whose constants are the top-level ones. `constants(false)` is own-only.
       #2674 */
    if (sp_streq(name, "constants") && argc <= 1 && class_recv_user_cmethod(c, id, recv, name) < 0) {
      const char *rcn = nt_type(nt, recv) &&
                        (nt_kind(nt, recv) == NK_ConstantReadNode ||
                         nt_kind(nt, recv) == NK_ConstantPathNode)
                        ? key_name(c, recv) : NULL;
      int rci = rcn ? const_node_class_index(c, recv) : -1;
      /* `self.constants` (a bare `constants` is given self by desugar): in a
         class body self is that class; in a class method it is the class or
         a subclass the method was called on, answered by a switch on its
         class id */
      int self_ci = -1;
      if (!rcn && nt_kind(nt, recv) == NK_SelfNode && id < c->node_cap) {
        Scope *s = comp_scope_of(c, id);
        if (s && s->name && s->is_cmethod && s->class_id >= 0) self_ci = s->class_id;
        else if (!s || !s->name) rci = c->node_cbody[id];
      }
      /* a class held in a value (a parameter, a local, an ivar, a method's
         answer): a switch on its class id over the program's classes and
         modules, each listing its own; a builtin class lists constants the
         program does not see, and raises rather than answer short */
      int any_ci = !rcn && rci < 0 && self_ci < 0 && nt_kind(nt, recv) != NK_SelfNode &&
                   comp_ntype(c, recv) == TY_CLASS;
      int inherit = 1;
      if (argc == 1) {
        NodeKind ak = nt_kind(nt, argv[0]);
        if (ak == NK_FalseNode) inherit = 0;
        else if (ak != NK_TrueNode) rci = self_ci = any_ci = -1;  /* non-literal: leave it */
      }
      if (any_ci > 0) {
        int tc = ++g_tmp;
        buf_printf(b, "({ sp_Class _cl%d = ", tc); emit_expr(c, recv, b);
        buf_puts(b, "; ");
        char cv[32]; snprintf(cv, sizeof cv, "_cl%d", tc);
        emit_class_value_constants(c, cv, inherit, b);
        buf_puts(b, "; })");
        return 1;
      }
      if (rci >= 0 || self_ci >= 0) {
        int ta = ++g_tmp;
        buf_printf(b, "({ sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);", ta, ta);
        if (self_ci >= 0) {
          Buf rv = expr_buf(c, recv), rp; memset(&rp, 0, sizeof rp);
          buf_printf(&rp, "(%s)", rv.p ? rv.p : "");
          buf_puts(b, " switch ("); emit_class_value_key(c, recv, rp.p, b); buf_puts(b, ") {");
          free(rv.p); free(rp.p);
          for (int k = 0; k < c->nclasses; k++) {
            if (k == self_ci || !is_descendant(c, k, self_ci)) continue;
            buf_printf(b, " case %d:", k);
            emit_class_constants_push(c, k, inherit, ta, b);
            buf_puts(b, " break;");
          }
          buf_puts(b, " default:");
          emit_class_constants_push(c, self_ci, inherit, ta, b);
          /* (a statement after the label: a class with no constants pushes
             none, and a label that ends its block is C23, which clang's
             -Werror refuses) */
          buf_puts(b, " break; }");
        }
        else
          emit_class_constants_push(c, rci, inherit, ta, b);
        buf_printf(b, " _t%d; })", ta);
        return 1;
      }
    }
    if (emit_class_own_instance_methods(c, id, b, nt, name, recv, argc, argv)) return 1;
    if (emit_class_value_singleton_methods(c, id, b, nt, name, recv, argc, argv)) return 1;
    /* `equal?` joins them: a class is one object per name, so identity and
       equality are the same question here (#4271). */
    if (is_equality_name(name) && argc == 1) {
      TyKind at = repr_of(c, argv[0]).as_ty;
      if (at == TY_CLASS) {
        buf_printf(b, "({ sp_Class _cl%d = ", _clt); emit_expr(c, recv, b);
        buf_printf(b, "; sp_Class _cl%da = ", _clt); emit_expr(c, argv[0], b);
        buf_printf(b, "; sp_class_eq(_cl%d, _cl%da); })", _clt, _clt);
        return 1;
      }
    }
    if (sp_streq(name, "!=" ) && argc == 1) {
      TyKind at = repr_of(c, argv[0]).as_ty;
      if (at == TY_CLASS) {
        buf_printf(b, "({ sp_Class _cl%d = ", _clt); emit_expr(c, recv, b);
        buf_printf(b, "; sp_Class _cl%da = ", _clt); emit_expr(c, argv[0], b);
        buf_printf(b, "; !sp_class_eq(_cl%d, _cl%da); })", _clt, _clt);
        return 1;
      }
    }
    if ((sp_streq(name, "<") || sp_streq(name, "<=") || sp_streq(name, ">") ||
         sp_streq(name, ">=") || sp_streq(name, "<=>")) && argc == 1) {
      TyKind at = repr_of(c, argv[0]).as_ty;
      /* a class method of the name of the program's (a railtie base's `<=>`
         by load index) is the class value's, ahead of Module's: the switch
         below arms the classes whose class side has it, and the Class row
         (cls_value_row_default) answers the others as Module does */
      int ncm = 0;
      comp_cmethod_candidates(c, name, &ncm);
      if (at == TY_CLASS && ncm == 0) {
        /* CRuby returns nil (not false) when the classes are unrelated, so the
           tri-state helpers yield a boxed true/false/nil (or -1/0/1/nil for
           <=>). */
        const char *fn = sp_streq(name, "<") ? "sp_class_lt3" :
                         sp_streq(name, "<=") ? "sp_class_le3" :
                         sp_streq(name, ">") ? "sp_class_gt3" :
                         sp_streq(name, ">=") ? "sp_class_ge3" : "sp_class_cmp3";
        buf_printf(b, "({ sp_Class _cl%d = ", _clt); emit_expr(c, recv, b);
        buf_printf(b, "; sp_Class _cl%da = ", _clt); emit_expr(c, argv[0], b);
        buf_printf(b, "; %s(_cl%d, _cl%da); })", fn, _clt, _clt);
        return 1;
      }
    }
    /* Class#subclasses: the direct, instantiated subclasses, known from the
       compile-time class graph. Constant class receiver only. (#2656) */
    if (sp_streq(name, "subclasses") && argc == 0) {
      NodeKind sck = nt_kind(nt, recv);
      int scid = (sck == NK_ConstantReadNode) ? const_node_class_index(c, recv) : -1;
      if (scid >= 0) {
        int ta = ++g_tmp;
        buf_printf(b, "({ sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);", ta, ta);
        for (int k = 0; k < c->nclasses; k++) {
          if (c->classes[k].parent != scid) continue;   /* defined subclasses, even if never .new'd */
          if (is_builtin_reopen(c->classes[k].name)) continue;
          /* the class a `def obj.m` synthesizes under the object's class is a
             singleton class, which Class#subclasses leaves out */
          if (c->classes[k].is_singleton_of) continue;
          char arr[24]; snprintf(arr, sizeof arr, "_t%d", ta);
          emit_subclass_push(c, k, arr, NULL, b);
        }
        buf_printf(b, " _t%d; })", ta);
        return 1;
      }
      /* a Class value known only at run time: the generated answer that a
         boxed one gets (sp_cls_subclasses, over the same class graph) */
      if (comp_ntype(c, recv) == TY_CLASS) {
        buf_puts(b, "sp_cls_subclasses(sp_box_class("); emit_expr(c, recv, b); buf_puts(b, "))");
        return 1;
      }
    }
    /* a singleton class is one of the ids sp_sclass_id makes */
    if (sp_streq(name, "singleton_class?") && argc == 0) {
      buf_printf(b, "({ sp_Class _cl%d = ", _clt); emit_expr(c, recv, b);
      buf_printf(b, "; sp_class_sclass_p(_cl%d); })", _clt);
      return 1;
    }
    /* the Class rows (Module#include?, a hook's no-op) that answer the call */
    if (cplan_class_row(c, id, recv, name) && emit_builtin_op_tmp(c, id, recv, TY_CLASS, name, _clt, b)) return 1;
    /* Module#class_variables: the registered cvars, own + ancestors (#2719) */
    if (sp_streq(name, "class_variables") && argc == 0 && class_recv_user_cmethod(c, id, recv, name) < 0) {
      const char *rcn9 = nt_kind(nt, recv) == NK_ConstantReadNode
                         ? nt_str(nt, recv, "name") : NULL;
      int rci9 = rcn9 ? const_node_class_index(c, recv) : -1;
      if (rci9 >= 0) {
        int ta = ++g_tmp;
        buf_printf(b, "({ sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);", ta, ta);
        for (int k9 = rci9; k9 >= 0; k9 = c->classes[k9].parent)
          for (int q9 = 0; q9 < c->classes[k9].ncvars; q9++) {
            buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_sym(sp_sym_intern(", ta);
            emit_str_literal(b, c->classes[k9].cvars[q9]);
            buf_puts(b, ")));");
          }
        buf_printf(b, " _t%d; })", ta);
        return 1;
      }
    }
    if (emit_cvar_reflection(c, id, b, nt, name, recv, argc, argv)) return 1;
    /* Klass === obj is obj.is_a?(Klass): does the operand's runtime class have
       the receiver class among its ancestors. Only for a user-class receiver --
       the primitive type names (Integer === 5, Comparable === 5) have their own
       tag-based fold elsewhere, which this must not shadow. */
    /* (a class method `===` of the program's own, which the call's plan
       names, answers instead: emit_call_cmethod_arms calls it) */
    NodeKind rvt2_k = nt_kind(nt, recv);
    const char *rcn2 = ((rvt2_k == NK_ConstantReadNode ||
                                 rvt2_k == NK_ConstantPathNode)) ? key_name(c, recv) : NULL;
    /* an alias of a class (`E = Mod::ParseError`) is no longer renamed to
       the class it names: ask the node which class it is */
    int rci2 = rcn2 ? const_node_class_index(c, recv) : -1;
    if (rci2 >= 0) rcn2 = c->classes[rci2].name;
    int eqmi = -1;
    if (rcn2 && sp_streq(name, "===") && argc == 1) {
      const CallPlan eqp = cplan_user(c, id);
      if (eqp.via == UC_CMETH) eqmi = eqp.mi;
    }
    if (sp_streq(name, "===") && argc == 1 &&
        !(eqmi >= 0 && !scope_calls_super(c, eqmi))) {
      if (rcn2 && (rci2 >= 0 ||
                   is_boolean_class_name(rcn2) ||
                   /* the roots: every object is one, and `Object === x` used to
                      fall past this arm into the missing-method gate */
                   is_object_root(rcn2) ||
                   /* a class or module value is an instance of these */
                   sp_streq(rcn2, "Class") || sp_streq(rcn2, "Module"))) {
        /* Module#=== is `arg.is_a?(self)`. TrueClass/FalseClass receivers read
           the arg's runtime class, so a non-literal boolean matches (#2966).
           (Only these builtins emit as a usable class value here.) */
        int o = ++g_tmp;
        /* a builtin the program reopens (`class Numeric; def kb`) has a
           program class entry, but its values carry the builtin's tag, not
           that entry: test them as is_a? does */
        if (is_builtin_reopen(rcn2)) {
          char tv[24]; snprintf(tv, sizeof tv, "_t%d", o);
          Buf tb = {0, 0, 0};
          if (emit_poly_isa_test(c, rcn2, tv, 0, &tb) && tb.p) {
            buf_printf(b, "({ sp_RbVal _t%d = ", o); emit_boxed(c, argv[0], b);
            buf_printf(b, "; (sp_bool)(%s); })", tb.p);
            free(tb.p);
            return 1;
          }
          free(tb.p);
        }
        buf_printf(b, "({ sp_Class _cl%d = ", _clt); emit_expr(c, recv, b);
        buf_printf(b, "; sp_RbVal _t%d = ", o); emit_boxed(c, argv[0], b);
        buf_printf(b, "; sp_poly_is_a(_t%d, _cl%d); })", o, _clt);
        return 1;
      }
      /* The same question with the class carried as a VALUE -- a parameter,
         a local, an element read: `pattern === x` inside `def grep(pattern)`
         -- has no name to fold on, so it goes to sp_poly_is_a at run time,
         which reads the operand's class off its tag and walks the builtin
         and user chains alike (`Integer === 5`, `Numeric === 2.5`, a user
         class, `Object`). It used to fall through to the missing-method
         gate, which took `arr.grep(Integer)` down with it the moment the
         literal became a parameter. */
      if (!rcn2) {
        int o = ++g_tmp;
        /* A class with its own class method `===` answers with it. The
           value is passed as is when the method's parameter has its type,
           boxed when the parameter is boxed. (A class whose method takes
           another type is left to is_a?.) The answer is boxed when one of
           those methods answers more than true or false. */
        TyKind at = infer_type(c, argv[0]);
        int own = 0, bx = class_eqq_answers_value(c);
        for (int k = 0; k < c->nclasses && !own; k++) own = class_own_cmethod_eqq(c, -1, -1, k) >= 0;
        buf_printf(b, "({ sp_Class _cl%d = ", _clt); emit_expr(c, recv, b);
        if (own && at != TY_POLY && at != TY_UNKNOWN && at != TY_NIL && !needs_root(at) && c_type_name(at)) {
          buf_printf(b, "; %s _a%d = ", c_type_name(at), o); emit_expr(c, argv[0], b);
          char aref[24]; snprintf(aref, sizeof aref, "_a%d", o);
          buf_printf(b, "; sp_RbVal _t%d = ", o); emit_boxed_text(c, at, aref, b);
        }
        else { at = TY_POLY; buf_printf(b, "; sp_RbVal _t%d = ", o); emit_boxed(c, argv[0], b); }
        int sw = 0;
        char sref[24]; snprintf(sref, sizeof sref, at == TY_POLY ? "_t%d" : "_a%d", o);
        char clv[24]; snprintf(clv, sizeof clv, "_cl%d", _clt);
        for (int k = 0; k < c->nclasses && own; k++) {
          Buf t; memset(&t, 0, sizeof t);
          if (class_own_cmethod_eqq(c, -1, -1, k) >= 0 && emit_class_cmethod_eqq(c, k, sref, at, -1, bx, clv, &t) && t.p) {
            if (!sw) {
              buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); %s _r%d; switch (", o, bx ? "sp_RbVal" : "sp_bool", o);
              emit_class_value_key(c, recv, clv, b); buf_puts(b, ") { ");
              sw = 1;
            }
            buf_printf(b, "case %d: _r%d = %s; break; ", k, o, t.p);
          }
          free(t.p);
        }
        if (sw) buf_printf(b, bx ? "default: _r%d = sp_box_bool(sp_poly_is_a(_t%d, _cl%d)); } _r%d; })"
                                 : "default: _r%d = sp_poly_is_a(_t%d, _cl%d); } _r%d; })", o, o, _clt, o);
        else buf_printf(b, bx ? "; sp_box_bool(sp_poly_is_a(_t%d, _cl%d)); })" : "; sp_poly_is_a(_t%d, _cl%d); })", o, _clt);
        return 1;
      }
    }
    /* klass.is_a?/kind_of?(Module|Class|Object|BasicObject) */
    if (argc == 1 && is_kind_query(name)) {
      int exact = sp_streq(name, "instance_of?");
      const char *cn2 = nt_kind(nt, argv[0]) == NK_ConstantReadNode
                        ? nt_str(nt, argv[0], "name") : NULL;
      if (cn2) {
        buf_printf(b, "({ sp_Class _cl%d = ", _clt); emit_expr(c, recv, b); buf_puts(b, "; ");
        /* Module: all class/module values are instances of Module */
        if (sp_streq(cn2, "Module")) {
          if (exact) buf_printf(b, "sp_class_is_module_val(_cl%d); })", _clt);
          else buf_printf(b, "1; })");
        }
        /* Class: every class value, builtin or user, but no module */
        else if (sp_streq(cn2, "Class")) {
          buf_printf(b, "!sp_class_is_module_val(_cl%d); })", _clt);
        }
        else if (is_object_base_name(cn2)) {
          buf_printf(b, "1; })");
        }
        else {
          /* A module a class extends is among its singleton's ancestors, and
             so are the modules that module includes and the ones the
             superclasses extend: `Klass.is_a?(M)` is true for exactly those
             classes. Any other target answers false. */
          int mcid = const_node_class_index(c, argv[0]);
          int any = 0;
          buf_puts(b, "(");
          if (mcid >= 0 && comp_class_is_module(c, &c->classes[mcid]) && !exact)
            for (int k = 0; k < c->nclasses; k++)
              if (comp_class_singleton_has_module(c, k, mcid)) {
                char cln[24], key[64]; snprintf(cln, sizeof cln, "_cl%d", _clt);
                buf_printf(b, "%s%s == %d", any ? " || " : "", class_value_key(c, -1, cln, key, sizeof key), k);
                any = 1;
              }
          if (!any) buf_printf(b, "(void)_cl%d, 0", _clt);
          buf_puts(b, "); })");
        }
        return 1;
      }
    }
    /* a user class method called on a Class-typed value carried in a plain
       variable / parameter (`model.table_name` where model is a Class object):
       switch on the boxed class id and call the matching class's static
       method. A constant / accessor receiver (`Foo.bar`, `Reg.handler.run`)
       keeps its existing direct or Stage-2 dispatch. Only user classes that
       define (or inherit) the name get an arm; the result unifies their return
       types (poly when they disagree). (#2445) */
    {
      int recv_is_var9 = class_recv_is_dynamic(c, recv);
      int ncand9 = 0, defmi9 = -1;
      if (!recv_is_var9) goto skip_cls_cmethod9;
      /* `new` on such a value is a construction, which the `new` dispatches
         below build with an arm per class -- the user `self.new` ones among
         them. Taken here, the classes that construct normally had no arm. */
      if (sp_streq(name, "new") && repr_of(c, id).kind == RK_BOXED) goto skip_cls_cmethod9;
      /* nor is `Struct.new(...).new(...)`, or `k.new(...)` on a local the
         analysis holds that anonymous Struct in, whose class the receiver
         names: the constructor below builds it, where this dispatch had arms
         only for the classes with a `self.new` of their own */
      if (sp_streq(name, "new") && anon_struct_recv_ci(c, recv) >= 0) goto skip_cls_cmethod9;
      TyKind uret9 = TY_UNKNOWN, wret9 = TY_UNKNOWN;
      int uret_set9 = 0, nwrong9 = 0, splat9 = nt_argv_splat_count(nt, argv, argc);
      for (int k = 0; k < c->nclasses; k++) {
        if (!comp_cv_arm_class(c, k) || cplan_cls_own_sg_answers(c, id, k, name, argc)) continue;
        int kmi = call_target(c, id, k, name, CT_CMETHOD, NULL);
        if (kmi < 0) continue;
        TyKind kr = (TyKind)c->scopes[kmi].ret;
        /* Only the candidates this call could actually reach set the return
           type. One that cannot take this many arguments is not a possible
           receiver here, so its return type is not part of the answer --
           unless no candidate can take the call: then every arm raises, and
           the call is typed as the methods it names, as the inference does
           (infer_class_module_call). */
        if (!cplan_cls_arm_takes(c, id, kmi, argc, splat9)) {
          wret9 = nwrong9++ == 0 || kr == wret9 ? kr : TY_POLY;
          continue;
        }
        ncand9++; defmi9 = kmi;
        if (!uret_set9) { uret9 = kr; uret_set9 = 1; }
        else if (kr != uret9) uret9 = TY_POLY;
      }
      /* (the inference's guard: where Class's own method answers the
         classes without one, the call keeps the dispatch below) */
      if (ncand9 == 0 && core_method_vis("Class", name, 1, NULL) == 1) nwrong9 = 0;
      if (ncand9 == 0) uret9 = wret9;
      /* the plan's answer for the call: its arms, and whether it is lowered as the switch of
         them or by the proc-form dispatch (cplan_cls_value_arms) */
      int *arm_k9 = NULL, *arm_mi9 = NULL;
      unsigned low9 = 0;
      int narm9 = ncand9 > 0 || nwrong9 > 0 ? cplan_cls_value_arms(c, id, name, argc, &arm_k9, &arm_mi9, &low9) : 0;
      if (ncand9 > 0 || nwrong9 > 0) {
        /* Every candidate must accept exactly this call's positional args (no
           block/yield). Different candidates may declare different param
           types, so emit_args_filled runs per arm against that method's
           signature -- the args are hoisted into poly temps first so a
           side-effecting argument is evaluated once, not once per arm. */
        int simple9 = (low9 & CLS_LOWER_SWITCH) != 0;
        /* A candidate taking a block -- a yielding one through its
           proc form -- is an arm of the poly receiver's class-tag dispatch,
           which hands the block over as a proc: box the class and take it. */
        if (repr_of(c, id).kind == RK_BOXED && g_n_argov < MAX_ARG_OVERRIDE) {
          int any_pf9 = (low9 & CLS_LOWER_PROC) != 0;
          if (any_pf9) {
            int tsd = ++g_tmp;
            tsd = hold_operand_pre(c, recv, TY_POLY, 1, tsd, 1);
            view_bind_temp(recv, tsd);
            int vw = view_push(c, recv, TY_POLY);
            int svcv = g_cls_value_recv; g_cls_value_recv = recv;
            int done9 = emit_unresolved_call(c, id, b);
            g_cls_value_recv = svcv;
            view_pop(c, vw);
            view_unbind(g_n_argov - 1);
            if (done9) { free(arm_k9); free(arm_mi9); return 1; }
          }
        }
        if (simple9) {
          TyKind slot9 = is_scalar_ret(uret9) && uret9 != TY_VOID && uret9 != TY_UNKNOWN
                         ? uret9 : (ty_is_object(uret9) ? uret9 : TY_POLY);
          slot9 = repr_call_result_storage(slot9);
          /* a class answering by its `class << self` accessor answers boxed,
             and so does the call the inference typed boxed because some
             class has the accessor, though each class here answers by its
             method (one defined beside the accessor, after it) */
          int sg9 = emit_cls_value_sg_arms(c, id, name, argc, argv, 0, NULL);
          if (sg9 || repr_of(c, id).kind == RK_BOXED) slot9 = TY_POLY;
          int tk9 = ++g_tmp, tr9 = ++g_tmp, argsN9 = nt_ref(nt, id, "arguments");
          buf_puts(b, "({ ");
          /* The receiver, then each argument once, as the boxed class value's
             dispatch takes them (hoist_dispatch_args), here in the call's own
             statement expression: each arm below binds them for its callee
             through the shared binder. The arm bound them by hand, one
             argument to one parameter, out of a table of 16: every argument
             past the 16th was dropped unevaluated, a post after a rest read
             an argument the rest had taken, and a splat or a keyword reached
             a positional slot whole. */
          int *hsv9, *hty9;
          Buf hp9; memset(&hp9, 0, sizeof hp9);
          Buf *sv_pre9 = g_pre; g_pre = &hp9;
          Buf rb9; memset(&rb9, 0, sizeof rb9);
          emit_expr(c, recv, &rb9);
          buf_printf(g_pre, "sp_Class _t%d = %s; ", tk9, rb9.p ? rb9.p : "");
          free(rb9.p);
          TyKind argt9[4] = { TY_UNKNOWN, TY_UNKNOWN, TY_UNKNOWN, TY_UNKNOWN };
          for (int i = 0; i < argc && i < 4; i++) argt9[i] = comp_ntype(c, argv[i]);
          int hn9 = hoist_dispatch_args(c, argsN9, &hsv9, &hty9);
          g_pre = sv_pre9;
          if (hp9.p) buf_puts(b, hp9.p);
          free(hp9.p);
          /* a call that can answer nil holds an Integer or Float with its
             nil (#8985) */
          int onil9 = oint_kind(slot9) && node_is_oint(c, id);
          char kv9[24]; snprintf(kv9, sizeof kv9, "_t%d", tk9);
          if (onil9) buf_printf(b, "%s _t%d = %s; switch (", oint_ctype(slot9), tr9, oint_nil(slot9));
          else {
            emit_ctype(c, slot9, b);
            buf_printf(b, " _t%d = %s; switch (", tr9, slot9 == TY_POLY ? "sp_box_nil()" : default_value_from_compiler(c, slot9));
          }
          emit_class_value_key(c, recv, kv9, b); buf_puts(b, ") {");
          char rcls9[24], rraise9[256];
          snprintf(rcls9, sizeof rcls9, "_t%d", tk9);
          snprintf(rraise9, sizeof rraise9, "sp_raise_nomethod(sp_sprintf(\"undefined method '%s' for %%s\", sp_class_to_s(_t%d)))", name, tk9);
          int rdef9 = 0;
          /* the arms the plan answers for the call (cplan_cls_value_arms): the classes that
             have one and the class method each calls */
          for (int ai9 = 0; ai9 < narm9; ai9++) {
            int k = arm_k9[ai9], kmi = arm_mi9[ai9];
            int rarm9 = emit_reopen_arm_test(c, kmi, name, rcls9, rraise9, b);
            if (!rarm9) buf_printf(b, " case %d: ", k);
            rdef9 |= rarm9;
            /* A class whose method cannot take this many arguments gets the
               answer CRuby gives, rather than no arm (which would fall to the
               default's NoMethodError, naming the wrong failure). */
            if (!cplan_cls_arm_takes(c, id, kmi, argc, splat9)) {
              char am[600];
              if (splat9) {
                /* the range the arm judged, which a default widens */
                char kw[256];
                scope_arity_kw_suffix(c, &c->scopes[kmi], kw, sizeof kw);
                arity_message(am, sizeof am, argc, c->scopes[kmi].nrequired, c->scopes[kmi].nparams, kw);
              }
              else {
                int kwh9 = nt_argv_kwh(nt, argv, argc);
                poly_arm_count(c, &c->scopes[kmi], kwh9, kwh9 >= 0 ? argc - 1 : argc, -1, am, sizeof am);
              }
              emit_poly_arity_raise(b, am);
              buf_puts(b, " break;");
              continue;
            }
            TyKind kr = (TyKind)c->scopes[kmi].ret;
            Buf cb9; memset(&cb9, 0, sizeof cb9);
            buf_puts(&cb9, mc_method(c, &c->scopes[kmi]));
            buf_printf(&cb9, "(");
            /* A class method whose body reads the receiving class (a class
               with descendants, `def self.find; name; end`) is compiled with a
               leading sp_Class token. Pass the class THIS arm's case selected,
               not the defining class: every arm makes the same call otherwise,
               and an inherited body would answer `name` as the wrong class for
               all but one of them (#4217). */
            const char *lead9 = rarm9 ? (buf_puts(&cb9, rcls9), ", ") : emit_cmethod_self_cls_arg(c, kmi, k, rcls9, &cb9);
            /* Every candidate is a separate C function with its own parameter
               list, so the arm fills THAT list, by the binder a direct call
               to it uses. What the binding puts ahead of the call (a splat's
               gather, a `**` merge, a count check) is this arm's alone: in
               the statement's prelude it ran for a value of every class. */
            Buf apre9; memset(&apre9, 0, sizeof apre9);
            Buf *sv_apre9 = g_pre; g_pre = &apre9;
            emit_args_filled(c, kmi, argsN9, lead9, &cb9);
            g_pre = sv_apre9;
            buf_puts(&cb9, ")");
            if (apre9.p && apre9.p[0]) { buf_puts(b, "{ "); buf_puts(b, apre9.p); }
            buf_printf(b, "_t%d = ", tr9);
            if (onil9 && !method_ret_is_oint(&c->scopes[kmi]))
              buf_printf(b, "%s(%s)", slot9 == TY_FLOAT ? "sp_ofloat_of" : "sp_oint_of", cb9.p ? cb9.p : "");
            else if (onil9) buf_puts(b, cb9.p ? cb9.p : "");
            else if (slot9 == TY_POLY && kr != TY_POLY) emit_boxed_ret_call(c, &c->scopes[kmi], cb9.p ? cb9.p : "", b);
            else if (slot9 != TY_POLY && kr == TY_POLY) emit_unbox_text(c, slot9, cb9.p ? cb9.p : "", b);
            else if (slot9 == TY_STRBUF && repr_method_ret_storage(&c->scopes[kmi]) != TY_STRBUF) {
              Buf box = {0};
              emit_boxed_ret_call(c, &c->scopes[kmi], cb9.p, &box);
              buf_printf(b, "sp_poly_as_strbuf(%s)", box.p);
              free(box.p);
            }
            else buf_puts(b, cb9.p ? cb9.p : "");
            if (apre9.p && apre9.p[0]) buf_puts(b, "; }");
            free(apre9.p);
            free(cb9.p);
            buf_puts(b, "; break;");
          }
          /* A class the switch has no arm for is a class that does not define
             the method: CRuby raises NoMethodError, and falling out of the
             switch left the result slot at its default -- a junk value the
             caller could not tell from a real answer. */
          if (sg9) emit_cls_value_sg_arms(c, id, name, argc, argv, tr9, b);
          /* Module#name / to_s / inspect for a class without its own, which
             takes no argument */
          char nb9am[96];
          if (!rdef9 && argc == 0 && is_name_reader(name)) {
            char nb[128];
            if (is_class_name_name(name)) snprintf(nb, sizeof nb, "sp_str_frozen_name(sp_class_name_or_nil(_t%d))", tk9);
            else snprintf(nb, sizeof nb, "%s(_t%d)", comp_class_reader_fn(c, name, 0), tk9);
            buf_puts(b, " default: ");
            emit_exc_cls_name_pick(c, id, name, tk9, tr9, slot9, onil9, 0, b);
            if (slot9 == TY_POLY && !is_class_name_name(name)) {
              /* A class display override returns its Ruby object directly.
                 The builtin display borrows a C name for a fresh String. */
              buf_printf(b, "if (!sp_user_display_box(sp_box_class(_t%d), %d, &_t%d)) "
                            "_t%d = SP_SEBOX(sp_String_from_cstr(%s(_t%d))); break;",
                         tk9, is_inspect_name(name), tr9, tr9, comp_class_reader_fn(c, name, 1), tk9);
            }
            else if (slot9 == TY_POLY) buf_printf(b, "_t%d = sp_box_str_new(%s); break;", tr9, nb);
            else if (slot9 == TY_STRBUF) buf_printf(b, "_t%d = SP_STR_HDL(%s); break;", tr9, nb);
            else buf_printf(b, "_t%d = %s; break;", tr9, nb);
          }
          else if (!rdef9 && is_name_reader(name) &&
                   class_name_reader_arity_msg(c, id, name, argc, argv, nb9am, sizeof nb9am))
            buf_printf(b, " default: sp_raise_cls(\"ArgumentError\", \"%s\"); break;", nb9am);
          else if (!rdef9 && argc <= 4 && cls_value_row_default(c, id, recv, name, argc, argv, argt9, tk9, tr9, slot9, b)) {}
          else if (!rdef9) buf_printf(b, " default: %s; break;", rraise9);
          if (slot9 == TY_STRBUF && repr_of(c, id).as_ty == TY_STRING && !repr_native_call_handle(c, id))
            buf_printf(b, " } sp_strbuf_read(_t%d); })", tr9);
          else buf_printf(b, " } _t%d; })", tr9);
          unhoist_dispatch_args(c, hn9, hsv9, hty9);
          (void)defmi9;
          free(arm_k9); free(arm_mi9);
          return 1;
        }
      }
      /* a `class << self` accessor on such a value: an arm per class that
         has it, on its own slot */
      free(arm_k9); free(arm_mi9);
      if (ncand9 == 0 && emit_cls_value_sg_accessor(c, id, recv, name, argc, argv, b)) return 1;
      skip_cls_cmethod9:;
    }
  }
  return 0;
}

/* The self of the call id runs in, boxed: the class a class body's or a class method's self is, main at the top
   level (a top-level def that takes its receiver holds it as `self`), else the instance of the method's class, as the
   method holds it (a builtin's reopening included: emit_reopen_self_boxed) */
void emit_call_self_boxed(Compiler *c, int id, Buf *b) {
  const Scope *s = comp_scope_of(c, id);
  char cb[48];
  int by = -1, rebound = cplan_site_self(c, id, &by) == SITE_SELF_REBOUND;
  int body = self_class_body(c, id);
  const char *cls = body >= 0 ? NULL : s && s->is_cmethod ? scope_self_cls_text(c, s, cb, sizeof cb) : NULL;
  /* inside the splice of an instance_eval/exec on a value with no object layout (nil, a Class, a Module) self is the
     boxed receiver that splice holds as g_self (g_ie_nil_ivars names its call), whatever scope holds the splice */
  if (rebound && g_ie_nil_ivars && by + 1 == g_ie_nil_ivars) buf_puts(b, g_self);
  /* ...and inside one on an object self is the rebound receiver */
  else if (rebound && g_ie_class_id >= 0) emit_boxed_text(c, ty_object(g_ie_class_id), g_self, b);
  else if (body >= 0) buf_printf(b, "sp_box_class(((sp_Class){%d}))", body);
  else if (cls) buf_printf(b, "sp_box_class(%s)", cls);
  else if (g_ie_class_id >= 0) emit_boxed_text(c, ty_object(g_ie_class_id), g_self, b);
  else if (s && ((s->class_id >= 0 && !s->is_cmethod && !self_is_main_raw(c, id)) || cplan_top_receiver(c, s->idx)))
    emit_reopen_self_boxed(c, (Scope *)s, b);
  else buf_puts(b, c->main_self_ready ? "sp_main_self_ready()" : "sp_main_self()");
}

/* Does the receiver an instance_eval / instance_exec block runs on answer
   the bare call id of name? The block's self is that receiver, so the
   class method the block is written in does not answer it with a sibling
   class method, as the call plan takes it. */
static int ie_recv_answers(Compiler *c, int id, const char *name) {
  int iec = ie_class_of(c, id);
  return iec >= 0 && iec < c->nclasses && call_target(c, id, iec, name, 0, NULL) >= 0;
}

/* a call that reaches a class method: a bare call inside a class method, a class body or a module_function's includer, obj.class.name / obj.class.cmeth, and a bare name in a class method */
int emit_call_class_method_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  /* A bare call inside a method: the enclosing class's own chain answers it
     before the top-level table does. A top-level `def` lands on Object, which
     is BELOW the class in the ancestry, so a class method of the same name
     shadows it -- spinel kept top-level defs in a flat table consulted here
     and picked the top-level one, so a `log` helper in a class lost to a `log`
     helper beside it. Fall through to the class-member resolution instead. */
  if (recv < 0 && call_target(c, id, -1, name, CT_TOP, NULL) >= 0) {
    Scope *esc = comp_scope_of(c, id);
    /* a block run by instance_eval answers on its receiver's class: a
       forwarded block's bare call took the top-level def of the same name
       over the receiver's method (#7213) */
    int ecls = g_ie_class_id >= 0 ? g_ie_class_id : esc ? esc->class_id : -1;
    int ecm = g_ie_class_id < 0 && esc && esc->is_cmethod;
    int shadowed = ecls >= 0 && ecls < c->nclasses &&
                   (ecm
                      ? call_target(c, id, ecls, name, CT_CMETHOD, NULL) >= 0
                      : (call_target(c, id, ecls, name, 0, NULL) >= 0 ||
                         comp_is_reader(&c->classes[ecls], name)));
    /* (so does a class or module body's own class method, comp_cbody_call_mi) */
    if (!shadowed && g_ie_class_id < 0 && ecls < 0 && comp_cbody_call_mi(c, id, name) >= 0) shadowed = 1;
    /* a descendant of self's class overrides the def (cplan_self_root_override) */
    if (!shadowed && call_takes_root_switch(c, id)) shadowed = 1;
    if (!shadowed) { emit_method_call(c, id, b); return 1; }
  }
  /* bare call to a sibling class method (inside def self.foo, calling bar()) */
  if (recv < 0 && !ie_recv_answers(c, id, name)) {
    Scope *encl = comp_scope_of(c, id);
    if (encl && encl->is_cmethod && encl->class_id >= 0) {
      /* bare `new` inside a class method -> construct the *emitting* class.
         For an inherited cls method specialized into a subclass, the emitting
         class is that subclass, so `new` resolves to the subclass constructor. */
      int new_cls = (g_emitting_class_id >= 0) ? g_emitting_class_id : encl->class_id;
      /* the receiving class, which may be one made at run time: the object
         a site class's constructor builds is its instance (emit_ctor_rt_arg),
         and an arm per class below picks by its key (class_value_key) */
      char srid[256];
      const char *scls = ctor_rt_id(cmethod_takes_self_cls(c, encl) ? cmethod_self_cls(c, encl) : NULL, srid, sizeof srid);
      char skey[512] = "";
      if (scls) class_value_key(c, -1, cmethod_cls_token(c, encl), skey, sizeof skey);
      /* ...unless the call reaches the class's own `self.new`, as the plan
         binds it (cplan_user_new: a version entry's arm reaches its
         version, and its else arm none, the builtin): bare `new` calls that
         method, whose value the analysis types (#5405). The sibling class
         method call below reaches it. */
      if (is_new_name(name) && c->classes[new_cls].is_struct) refuse_from_plan(c, id, CRF_RECORD_NEW, "refuse-record-new");
      int user_new = is_new_name(name) ? cplan_user_new(c, id, new_cls) : -1;
      if (user_new >= 0 && (&c->scopes[user_new] == encl ||
                            !scope_has_callable_symbol(c, user_new))) user_new = -1;
      if (sp_streq(name, "allocate")) {
        int oc = allocate_on_own_class(c, id);
        if (oc >= 0 && !class_is_exc_subclass(c, oc)) { emit_own_class_alloc(c, id, oc, b); return 1; }
      }
      /* a subclass's instance where the call's slot is the ancestor's (an
         ancestor's class method run with a subclass as self, nokogiri's
         XML::Document.parse for HTML5::Document): the pointer as that slot
         spells it, which C asks for although the layouts agree (#3418) */
      /* (the call being wrapped, not a bare `new` among its arguments,
         which takes its own cast) */
      static int s_new_upcast = -1;
      if (is_new_name(name) && user_new < 0 && s_new_upcast != id) {
        TyKind nt_ty = comp_ntype(c, id);
        int sc = ty_is_object(nt_ty) ? ty_object_class(nt_ty) : -1;
        int below = 0;
        for (int k = sc >= 0 && sc != new_cls ? c->classes[new_cls].parent : -1; k >= 0; k = c->classes[k].parent)
          if (k == sc) { below = 1; break; }
        if (below && !c->classes[sc].is_value_type && !c->classes[new_cls].is_value_type) {
          Buf inner; memset(&inner, 0, sizeof inner);
          int sv_upcast = s_new_upcast;
          s_new_upcast = id;
          int done = emit_call_class_method_arms(c, id, &inner, nt, name, recv, argc, argv);
          s_new_upcast = sv_upcast;
          if (done) buf_printf(b, "((sp_%s *)%s)", c->classes[sc].c_name, inner.p ? inner.p : "");
          free(inner.p);
          if (done) return 1;
        }
      }
      if (is_new_name(name) && user_new < 0) {
        ClassInfo *ncls = &c->classes[new_cls];
        /* a native class's bare `new` uses the declared constructor, exactly
           as the receiver `Klass.new(...)` path does */
        if (ncls->is_native_class) {
          int nargc; const int *nargv = call_args(nt, id, &nargc);
          if (emit_native_ctor(c, id, new_cls, nargc, nargv, b)) return 1;
        }
        /* (self is a class that may be one below new_cls: no site, the
           table's initialize, cplan_hook_target) */
        int initm = cplan_hook_target(c, -1, new_cls, "initialize", NULL);
        /* an exception class with no `initialize` takes the first argument as
           its message, exactly as the receiver `Klass.new(msg)` path does;
           the plain constructor below dropped it */
        if (initm < 0 && class_is_exc_subclass(c, new_cls)) {
          int eargc; const int *eargv = call_args(nt, id, &eargc);
          emit_exc_new_no_init(c, id, new_cls, eargc, eargv, b);
          return 1;
        }
        /* A Data/Struct class has no user `initialize`; its generated constructor
           takes one arg per member. Fill member-wise -- positionally, or by
           keyword when a trailing kwarg hash names each member -- exactly as the
           receiver `Klass.new(...)` path does. Without this, a bare `new(...)`
           inside a `def self.default`/`self.initial` factory emitted an empty
           `sp_Klass_new()`, dropping every argument. */
        if (ncls->is_struct && initm < 0) {
          /* the same construction as the receiver path (`Klass.new(...)`):
             its early checks, keyword hash, `**` merge and member coercions,
             and the nil bit of a member the argument leaves nil */
          int sargc; const int *sargv = call_args(nt, id, &sargc);
          if (emit_struct_new_call(c, id, new_cls, sargc, sargv, b)) return 1;
        }
        /* yielding initialize: inline its body at the call site exactly as
           the Klass.new receiver path does -- the emitted constructor only
           allocates, so without the inline the body's @ivar writes vanish
           (with or without a block at this site) */
        if (initm >= 0 && c->scopes[initm].yields &&
            (emit_ctor_yield_inline(c, id, new_cls, scls, b) || emit_ctor_new_with_proc(c, id, new_cls, scls, b))) return 1;
        /* A default reading the instance runs on the allocated object, as
           the receiver `Klass.new(...)` path has it: spelled here it read
           the class method's self, the class. A subclass the method may
           receive (#5995, below) builds in an arm of its own, which spells
           the arguments again: only arguments with no effect. */
        {
          int dargc = 0; const int *dargv = call_args(nt, id, &dargc);
          if (initm >= 0 && ctor_needs_self_defaults_argv(c, initm, dargv, dargc)) {
            int subs = 0, plain = nt_ref(nt, id, "block") < 0;
            for (int k = 0; k < c->nclasses; k++) {
              if (k == new_cls || !is_descendant(c, k, new_cls) || !cplan_cmethod_may_run_on(c, encl, k)) continue;
              ClassInfo *kc = &c->classes[k];
              int ik = cplan_hook_target(c, -1, k, "initialize", NULL);
              if (kc->is_value_type || kc->is_struct || kc->is_native_class || ik < 0 || c->scopes[ik].yields ||
                  cplan_user_new(c, id, k) >= 0) plain = 0;
              subs++;
            }
            for (int a = 0; subs && plain && a < dargc; a++)
              if (subtree_has_side_effect(c, dargv[a])) plain = 0;
            int arms = subs && plain && cmethod_takes_self_cls(c, encl) && !(encl->yields && g_self);
            if (!subs || arms) {
              if (arms) {
                buf_puts(b, "(");
                for (int k = 0; k < c->nclasses; k++) {
                  if (k == new_cls || !is_descendant(c, k, new_cls) || !cplan_cmethod_may_run_on(c, encl, k)) continue;
                  int ik = cplan_hook_target(c, -1, k, "initialize", NULL);
                  char amsg[512];
                  if (ik >= 0 && call_static_arity_error(c, &c->scopes[ik], dargc, dargv, amsg, sizeof amsg)) {
                    buf_printf(b, "%s == %d ? (sp_raise_cls(\"ArgumentError\", ", skey, k);
                    buf_puts(b, "\"");
                    emit_c_escaped_n(b, amsg, strlen(amsg));
                    buf_puts(b, "\"");
                    buf_printf(b, "), (sp_%s *)NULL) : ", ncls->c_name);
                    continue;
                  }
                  buf_printf(b, "%s == %d ? (sp_%s *)", skey, k, ncls->c_name);
                  emit_ctor_alloc_init(c, k, ik, nt_ref(nt, id, "arguments"), id, scls, b);
                  buf_puts(b, " : ");
                }
              }
              char bmsg[512];
              if (arms && call_static_arity_error(c, &c->scopes[initm], dargc, dargv, bmsg, sizeof bmsg)) {
                buf_puts(b, "(sp_raise_cls(\"ArgumentError\", \"");
                emit_c_escaped_n(b, bmsg, strlen(bmsg));
                buf_printf(b, "\"), (sp_%s *)NULL)", ncls->c_name);
              }
              else emit_ctor_alloc_init(c, new_cls, initm, nt_ref(nt, id, "arguments"), id, scls, b);
              if (arms) buf_puts(b, ")");
              return 1;
            }
          }
        }
        /* A class method a subclass inherits runs with self the subclass, so
           its bare `new` builds that subclass (#5995): a body that takes the
           receiving class picks the constructor by it. Each arm spells the
           arguments, so only arguments with no effect are spelled more than
           once; a subclass the plain constructor cannot build keeps the
           static one. */
        if (cmethod_takes_self_cls(c, encl) && !(encl->yields && g_self) &&
            !ncls->is_value_type) {
          int nargs0 = 0; const int *av0 = call_args(nt, id, &nargs0);
          int plain = nt_ref(nt, id, "block") < 0;
          for (int a = 0; plain && a < nargs0; a++)
            if (subtree_has_side_effect(c, av0[a])) plain = 0;
          int nsub = 0;
          for (int k = 0; plain && k < c->nclasses; k++) {
            if (k == new_cls || !is_descendant(c, k, new_cls) || !class_has_ctor(&c->classes[k]) ||
                !cplan_cmethod_may_run_on(c, encl, k)) continue;
            ClassInfo *kc = &c->classes[k];
            int ik = cplan_hook_target(c, -1, k, "initialize", NULL);
            if (kc->is_value_type || kc->is_struct || kc->is_native_class ||
                (ik >= 0 && c->scopes[ik].yields) ||
                cplan_user_new(c, id, k) >= 0) { plain = 0; break; }
            nsub++;
          }
          if (plain && nsub > 0) {
            buf_puts(b, "(");
            for (int k = 0; k < c->nclasses; k++) {
              if (k == new_cls || !is_descendant(c, k, new_cls) || !class_has_ctor(&c->classes[k]) ||
                  !cplan_cmethod_may_run_on(c, encl, k)) continue;
              int ik = cplan_hook_target(c, -1, k, "initialize", NULL);
              /* (a subclass whose initialize cannot take the call's
                 arguments raises CRuby's ArgumentError in its own arm, and any
                 runtime splat/kw check or temp hoisted by emit_args_filled
                 stays inside that arm rather than running ahead of dispatch) */
              char amsg[512];
              if (ik >= 0 && call_static_arity_error(c, &c->scopes[ik], nargs0, av0, amsg, sizeof amsg)) {
                buf_printf(b, "%s == %d ? (sp_raise_cls(\"ArgumentError\", ", skey, k);
                buf_puts(b, "\"");
                emit_c_escaped_n(b, amsg, strlen(amsg));
                buf_puts(b, "\"");
                buf_printf(b, "), (sp_%s *)NULL) : ", ncls->c_name);
                continue;
              }
              buf_printf(b, "%s == %d ? (sp_%s *)", skey, k, ncls->c_name);
              if (ik >= 0 && ctor_needs_self_defaults_argv(c, ik, av0, nargs0)) {
                emit_ctor_alloc_init(c, k, ik, nt_ref(nt, id, "arguments"), id, scls, b);
              }
              else {
                Buf apre, acall;
                memset(&apre, 0, sizeof apre);
                memset(&acall, 0, sizeof acall);
                Buf *sv_pre = g_pre; int sv_ind = g_indent;
                g_pre = &apre; g_indent = 0;
                buf_printf(&acall, "sp_%s_new(", c->classes[k].c_name);
                const char *klead = emit_ctor_rt_arg(c, k, scls, &acall);
                if (ik >= 0) emit_args_filled(c, ik, nt_ref(nt, id, "arguments"), klead, &acall);
                /* (an initialize that takes its block as a proc takes it in
                   each arm, as the static constructor below does) */
                if (ik >= 0) emit_ctor_block_slot(c, id, ik, c->scopes[ik].nparams > 0 ? ", " : klead, &acall);
                buf_puts(&acall, ")");
                g_pre = sv_pre; g_indent = sv_ind;
                if (apre.p && apre.len) buf_printf(b, "({ %s%s; })", apre.p, acall.p);
                else buf_puts(b, acall.p);
                free(apre.p); free(acall.p);
              }
              buf_puts(b, " : ");
            }
            char bmsg[512];
            if (initm >= 0 && call_static_arity_error(c, &c->scopes[initm], nargs0, av0, bmsg, sizeof bmsg)) {
              buf_puts(b, "(sp_raise_cls(\"ArgumentError\", \"");
              emit_c_escaped_n(b, bmsg, strlen(bmsg));
              buf_printf(b, "\"), (sp_%s *)NULL))", ncls->c_name);
            }
            else {
              Buf apre, acall;
              memset(&apre, 0, sizeof apre);
              memset(&acall, 0, sizeof acall);
              Buf *sv_pre = g_pre; int sv_ind = g_indent;
              g_pre = &apre; g_indent = 0;
              buf_printf(&acall, "sp_%s_new(", ncls->c_name);
              const char *nlead = emit_ctor_rt_arg(c, new_cls, scls, &acall);
              if (initm >= 0) emit_args_filled(c, initm, nt_ref(nt, id, "arguments"), nlead, &acall);
              if (initm >= 0) emit_ctor_block_slot(c, id, initm, c->scopes[initm].nparams > 0 ? ", " : nlead, &acall);
              buf_puts(&acall, ")");
              g_pre = sv_pre; g_indent = sv_ind;
              if (apre.p && apre.len) buf_printf(b, "({ %s%s; }))", apre.p, acall.p);
              else buf_printf(b, "%s)", acall.p);
              free(apre.p); free(acall.p);
            }
            return 1;
          }
        }
        buf_printf(b, "sp_%s_new(", ncls->c_name);
        const char *lead = emit_ctor_rt_arg(c, new_cls, scls, b);
        if (initm >= 0) emit_args_filled(c, initm, nt_ref(nt, id, "arguments"), lead, b);
        if (initm >= 0) emit_ctor_block_slot(c, id, initm, c->scopes[initm].nparams > 0 ? ", " : lead, b);
        buf_puts(b, ")");
        return 1;
      }
      int smi = call_target(c, id, encl->class_id, name, CT_CMETHOD, NULL);
      if (smi >= 0) {
        Scope *ms = &c->scopes[smi];
        if (g_plan_check) ucall_observe(c, id, smi, encl->class_id, 0);
        Buf cb; memset(&cb, 0, sizeof cb);
        buf_puts(&cb, mc_method(c, ms));
        buf_puts(&cb, "(");
        /* a sibling call keeps the receiving class: forward ours when this
           body has one, else the class it is emitted for. A yielding body
           has no function of its own and is inlined, where no `_sp_cls` is
           declared: its receiving class is the self the inliner bound
           (#5092). */
        const char *lead2 = "";
        if (cmethod_takes_self_cls(c, ms)) {
          if (cmethod_takes_self_cls(c, encl)) {
            buf_puts(&cb, cmethod_self_cls(c, encl));
            lead2 = ", ";
          }
          else lead2 = emit_cmethod_self_cls_arg(c, smi, new_cls, NULL, &cb);
        }
        emit_args_filled(c, smi, nt_ref(nt, id, "arguments"), lead2, &cb);
        emit_cmethod_block_arg(c, id, ms, -1, &cb);
        buf_puts(&cb, ")");
        /* The site's slot and the callee's return can disagree: this call is
           devirtualized to the sibling's own C function, whose return is
           concrete, while the inference typed the SITE poly -- a `create!`
           inherited by several STI subclasses unifies to poly across them, and
           `create!(attrs).tap { }` inside an inlined `transaction { }` then put
           an sp_Room * straight into an sp_RbVal temp (#4428). The class-method
           dispatch a few thousand lines up has always boxed this seam; the bare
           sibling call is the same seam without the switch around it. */
        Repr slot_tr = repr_of(c, id);
        TyKind slot_t = slot_tr.as_ty;
        TyKind kr = (TyKind)ms->ret;
        if (slot_tr.kind == RK_BOXED && kr != TY_POLY && kr != TY_UNKNOWN && kr != TY_VOID &&
            !method_is_void(ms))
          emit_boxed_ret_call(c, ms, cb.p ? cb.p : "", b);
        /* ...and the other way: a user `self.new` answers a boxed object
           where the site is typed as the class it builds (#5409) */
        else if (kr == TY_POLY && slot_tr.kind != RK_BOXED && slot_t != TY_UNKNOWN &&
                 slot_t != TY_VOID && is_scalar_ret(slot_t))
          emit_unbox_text(c, slot_t, cb.p ? cb.p : "sp_box_nil()", b);
        /* a sibling that only raises (no value) where the site wants one */
        else if (slot_tr.kind == RK_BOXED && method_is_void(ms))
          buf_printf(b, "(%s, sp_box_nil())", cb.p ? cb.p : "0");
        /* a site whose Integer can be nil (another class's sibling of the
           name answers nil: node_is_oint): this class's answers in that form,
           when it is of the site's kind (or no value at all) */
        else if (oint_kind(slot_t) && node_is_oint(c, id) && !method_ret_is_oint(ms) &&
                 (kr == slot_t || kr == TY_NIL || method_is_void(ms))) {
          if (method_is_void(ms) || kr == TY_NIL) buf_printf(b, "(%s, %s)", cb.p ? cb.p : "0", oint_nil(slot_t));
          else buf_printf(b, "%s(%s)", oint_of(slot_t), cb.p ? cb.p : "0");
        }
        else
          buf_puts(b, cb.p ? cb.p : "");
        free(cb.p);
        return 1;
      }
    }
  }
  /* bare call to a class method of the enclosing module/class body */
  int body = recv < 0 ? emit_self_class_body(c, id) : -1;
  if (body >= 0) {
    int smi = call_target(c, id, body, name, CT_CMETHOD, NULL);
    if (smi < 0 && argc == 0 && comp_class_anonymous(c, body) && is_name_reader(name)) {
      buf_printf(b, "%s((sp_Class){%d})",
                 comp_class_reader_fn(c, name, 0), body);
      return 1;
    }
    if (smi >= 0) {
      Scope *ms = &c->scopes[smi];
      if (g_plan_check) ucall_observe(c, id, smi, body, 0);
      buf_puts(b, mc_method(c, ms));
      buf_puts(b, "(");
      const char *lead3 = emit_cmethod_self_cls_arg(c, smi, body, NULL, b);
      emit_args_filled(c, smi, nt_ref(nt, id, "arguments"), lead3, b);
      emit_cmethod_block_arg(c, id, ms, -1, b);
      buf_puts(b, ")");
      return 1;
    }
  }
  /* bare call to a module_function method made available via top-level include */
  if (recv < 0) {
    /* Inside a class that includes the same module, the receiverless call is
       that class's own transplanted copy -- with its own self and its own
       inferred types. Taking the top-level copy here compiled `fill("=")` in
       an instance method into the module's null-receiver function, whose
       return type the class copy does not share (#3795). */
    { Scope *iencl = comp_scope_of(c, id);
      if (iencl && iencl->class_id >= 0 && !iencl->is_cmethod &&
          call_target(c, id, iencl->class_id, name, 0, NULL) >= 0)
        goto skip_toplevel_include;
    }
    int imi = call_target(c, id, -1, name, CT_INCLUDED, NULL);
    if (imi >= 0) {
      Scope *ms = &c->scopes[imi];
      if (g_plan_check) ucall_observe(c, id, imi, ms->class_id, 0);
      /* An INSTANCE method reached this way runs with self bound to main, which
         carries none of the module's state, so it takes a null receiver -- the
         emitted function still declares one (#3775). A body that reads an ivar
         would want main's slots, which no module instance owns: refuse that
         with a spinel diagnostic rather than emitting a wrong receiver. */
      const char *lead = "";
      if (!ms->is_cmethod) {
        if (scope_uses_ivars(c, imi)) {
          unsupported(c, id, "top-level include of a module method that uses instance variables");
          return 1;
        }
        lead = ms->nparams > 0 ? ", " : "";
        buf_puts(b, mc_method(c, ms));
        /* (the module's own method carries no self; a copy of it in Object's chain, and an entry of that
           chain's versions, take the call's self boxed) */
        if (repr_self_boxed(c, imi)) { buf_puts(b, "("); emit_call_self_boxed(c, id, b); }
        else buf_puts(b, "(NULL");
        emit_args_filled(c, imi, nt_ref(nt, id, "arguments"), lead, b);
        /* The declared &block is a parameter like any other: without this the
           call passed one argument to a two-parameter function and the C did
           not compile, whether or not a block was written at the call (#3803).
           The receiver is already in the list, so the separator is needed even
           when the helper decides it is not. */
        { Buf bb; memset(&bb, 0, sizeof bb);
          emit_cmethod_block_arg(c, id, ms, -1, &bb);
          if (bb.p && bb.p[0]) {
            if (bb.p[0] != ',') buf_puts(b, ", ");
            buf_puts(b, bb.p);
          }
          free(bb.p); }
        buf_puts(b, ")");
        return 1;
      }
      buf_puts(b, mc_method(c, ms));
      buf_puts(b, "(");
      emit_args_filled(c, imi, nt_ref(nt, id, "arguments"), lead, b);
      buf_puts(b, ")");
      return 1;
    }
  }  skip_toplevel_include: ;


  /* X.class.name / .to_s -> identity when .class yields a string;
     for user-object receivers .class now yields TY_CLASS, so wrap with sp_class_to_s. */
  if (recv >= 0 && argc == 0 && is_name_reader(name) &&
      nt_kind(nt, recv) == NK_CallNode &&
      nt_str(nt, recv, "name") && sp_streq(nt_str(nt, recv, "name"), "class")) {
    Repr class_recv = repr_of(c, recv);
    if (class_recv.as_ty == TY_CLASS) {
      /* A class method `name` / `to_s` / `inspect` of the program's own:
         the class value dispatch calls it for the classes that define one.
         Only for the class of a program object (not an exception, whose
         class value carries its class by name) or of a boxed value, whose
         class value holds the class's own id; any other value's class is
         a builtin one, which has no such method. */
      int orr = nt_ref(nt, recv, "receiver");
      TyKind ort = orr >= 0 ? comp_ntype(c, orr) : TY_UNKNOWN;
      int ocid = ty_is_object(ort) ? ty_object_class(ort) : -1;
      int exc_recv = ort == TY_EXCEPTION || (ocid >= 0 && class_is_exc_subclass(c, ocid));
      if (cplan_class_reader_overridden(c, ort, name)) return 0;
      /* An exception's `name`: the exception classes that define it
         themselves -- a program one, or a reopened builtin one -- answer by
         the class's name, the nearest up its ancestry first
         (emit_exc_cls_name_pick); Module#name for any other class */
      if (exc_recv && is_class_name_name(name) && exc_cls_name_definers(c, id, name, 1)) {
        int tk = ++g_tmp, tr = ++g_tmp;
        buf_printf(b, "({ sp_Class _t%d = ", tk); emit_expr(c, recv, b);
        buf_printf(b, "; const char *_t%d = NULL; do { ", tr);
        emit_exc_cls_name_pick(c, id, name, tk, tr, TY_STRING, 0, 1, b);
        buf_printf(b, "_t%d = %s(_t%d); } while (0); _t%d; })", tr, comp_class_reader_fn(c, name, 0), tk, tr);
        return 1;
      }
      /* every .class now yields an sp_Class (the poly path included, via
         sp_poly_class_val): stringify uniformly. */
      int _clt = ++g_tmp;
      buf_printf(b, "({ sp_Class _cl%d = ", _clt); emit_expr(c, recv, b);
      /* inspect carries a keyword-init Struct class's suffix; to_s stays the
         bare name (#3947), and name is nil for an anonymous class (#4031) */
      buf_printf(b, "; %s(_cl%d); })",
                 comp_class_reader_fn(c, name, 0), _clt);
    }
    else if (class_recv.as_ty == TY_STRING && class_recv.kind == RK_PTR) emit_expr(c, recv, b);
    else return 0;
    return 1;
  }
  /* obj.class.cmeth(...) -> dispatch class method on obj's runtime class
     Emits a cls_id switch: each case calls the right class method. */
  if (recv >= 0 && nt_kind(nt, recv) == NK_CallNode &&
      nt_str(nt, recv, "name") && sp_streq(nt_str(nt, recv, "name"), "class")) {
    int robj = nt_ref(nt, recv, "receiver");
    TyKind rrt = robj >= 0 ? comp_ntype(c, robj) : TY_UNKNOWN;
    if (ty_is_object(rrt)) {
      int cid = ty_object_class(rrt);
      int defmi = call_target(c, id, cid, name, CT_CMETHOD, NULL), dyield = 0, wants_blk = 0;
      for (int k = 0; defmi >= 0 && k < c->nclasses; k++) {
        int km = is_descendant(c, k, cid) ? call_target(c, id, k, name, CT_CMETHOD, NULL) : -1;
        if (km >= 0) {
          if (c->scopes[km].yields) dyield = 1;
          if (c->scopes[km].blk_param && c->scopes[km].blk_param[0]) wants_blk = 1;
        }
      }
      if (defmi >= 0 && !dyield) {
        /* Count distinct class method impls across the hierarchy: the ones
           each class answers the name with (an alias's name, `class << self;
           alias fetch_entry lookup; end`, names no method of its own) */
        int nimpl = 0;
        for (int k = 0; k < c->nclasses; k++) {
          MethodLookup ml = { .def_class = -1 };
          if (!is_descendant(c, k, cid)) continue;
          if (call_target(c, id, k, name, CT_CMETHOD, &ml) >= 0 && ml.def_class == k) nimpl++;
        }
        TyKind cret = (TyKind)c->scopes[defmi].ret;
        /* Stash the receiver object in a temp (referenced in every switch case) */
        Buf objptr; memset(&objptr, 0, sizeof objptr);   /* heap text: a 64-byte buffer cut long local names silently */
        NodeKind rk = nt_kind(nt, robj);
        int self_recv = rk == NK_SelfNode;
        if (rk == NK_LocalVariableReadNode || rk == NK_InstanceVariableReadNode || rk == NK_SelfNode)
          objptr = expr_buf(c, robj);
        else {
          int ot = ++g_tmp;
          Buf rb = expr_buf(c, robj);
          emit_indent(g_pre, g_indent);
          emit_ctype(c, rrt, g_pre);
          buf_printf(g_pre, " _t%d = %s;\n", ot, rb.p ? rb.p : ""); free(rb.p);
          buf_printf(&objptr, "_t%d", ot);
        }
        int blk_tmp = nimpl > 1 && wants_blk ? hoist_call_block_proc(c, id) : -1;
        /* the object's class as a value, for a class of a site's family: an
           instance of a site class answers the class made at run time it was
           built for, the receiving class of each arm */
        Buf ocv; memset(&ocv, 0, sizeof ocv);
        if (cplan_rt_family(c, cid)) {
          const char *op = objptr.p ? objptr.p : "";
          if (!self_recv) buf_printf(&ocv, "((%s) ? ", op);
          emit_obj_class_value(c, cid, op, &ocv);
          if (!self_recv) buf_printf(&ocv, " : ((sp_Class){%d, NULL}))", cid);
        }
        if (nimpl <= 1) {
          /* single implementation: call directly. The value still has to fit
             the slot the INFERENCE gave this call: the many-implementation
             branch below unifies the returns and boxes each arm, and this one
             handed back whatever the one implementation returns. An interface
             receiver whose call the inference typed poly, resolving to one
             implementation that answers Integer, assigned a raw sp_int into an
             sp_RbVal local (#4182). */
          Buf dcb; memset(&dcb, 0, sizeof dcb);
          if (g_plan_check) ucall_observe(c, id, defmi, cid, 0);
          buf_puts(&dcb, mc_method(c, &c->scopes[defmi]));
          buf_puts(&dcb, "(");
          /* The one implementation still runs with self = the receiver's
             runtime class: `self.class.label` from a Base method on a Child
             names Child in the body. Naming the static class (cid) answered
             Base for every subclass instance. */
          int rt_cls = cmethod_takes_self_cls(c, &c->scopes[defmi]) && !comp_ty_value_obj(c, rrt) &&
                       class_has_subclass(c, cid) && !ocv.p;
          if (rt_cls) {
            const char *op = objptr.p ? objptr.p : "";
            buf_puts(&dcb, "((sp_Class){");
            if (!self_recv) buf_printf(&dcb, "(%s) ? ", op);
            emit_obj_dispatch_key(c, cid, op, &dcb);
            if (!self_recv) buf_printf(&dcb, " : %d", cid);
            buf_puts(&dcb, ", NULL})");
          }
          { const char *ld = rt_cls ? ", " : emit_cmethod_self_cls_arg(c, defmi, cid, ocv.p, &dcb);
            emit_args_filled(c, defmi, nt_ref(nt, id, "arguments"), ld, &dcb); }
          emit_cmethod_block_arg(c, id, &c->scopes[defmi], blk_tmp, &dcb);
          buf_puts(&dcb, ")");
          Repr wr = repr_of(c, id);
          TyKind want = wr.as_ty;
          const char *dc = dcb.p ? dcb.p : "";
          if (method_is_void(&c->scopes[defmi]) && want != TY_VOID && want != TY_UNKNOWN && !comp_value_dropped(c, id)) {
            /* the one implementation answers nothing (a raise-only body): the
               call runs for its effect and reads as nil in the slot the
               inference gave it (#8645) */
            buf_printf(b, "((void)(%s), %s)", dc,
                       wr.kind == RK_BOXED ? "sp_box_nil()" : nil_value(want) ? nil_value(want) : default_value_from_compiler(c, want));
          }
          else if (wr.kind == RK_BOXED && cret != TY_POLY && cret != TY_UNKNOWN &&
              cret != TY_VOID && cret != TY_NIL)
            emit_boxed_ret_call(c, &c->scopes[defmi], dc, b);
          else if (cret == TY_POLY && wr.kind != RK_BOXED && want != TY_UNKNOWN &&
                   is_scalar_ret(want) && want != TY_VOID && want != TY_NIL)
            emit_unbox_text(c, want, dc, b);
          else buf_puts(b, dc);
          free(dcb.p);
        }
        else {
          /* Check if all descendants agree on return type */
          TyKind unified = cret;
          for (int k2 = 0; k2 < c->nclasses; k2++) {
            if (!is_descendant(c, k2, cid)) continue;
            int kmi2 = call_target(c, id, k2, name, CT_CMETHOD, NULL);
            if (kmi2 < 0) continue;
            TyKind kr = (TyKind)c->scopes[kmi2].ret;
            if (kr != unified) { unified = TY_POLY; break; }
          }
          /* arms that all answer nothing: nil, boxed */
          if (unified == TY_VOID || unified == TY_UNKNOWN || unified == TY_NIL) unified = TY_POLY;
          unified = repr_call_result_storage(unified);
          int rtmp = ++g_tmp;
          /* an arm that can answer nil makes the switch an sp_oint, the
             others' plain values wrapped (node_is_oint asks the same) */
          int oarms = unified != TY_POLY && oint_kind(unified) &&
                      (nullable_int_value(c, id) || class_switch_arm_oint(c, id, cid, name));
          buf_puts(b, "({ ");
          if (unified == TY_POLY) buf_puts(b, "sp_RbVal");
          else if (oarms) buf_puts(b, oint_ctype(unified));
          else emit_ctype(c, unified, b);
          buf_printf(b, " _t%d; switch (", rtmp);
          emit_obj_dispatch_key(c, cid, objptr.p ? objptr.p : "", b);
          buf_puts(b, ") {");
          for (int k = 0; k < c->nclasses; k++) {
            if (!is_descendant(c, k, cid)) continue;
            int kmi = call_target(c, id, k, name, CT_CMETHOD, NULL);
            if (kmi < 0) continue;
            TyKind kr = (TyKind)c->scopes[kmi].ret;
            buf_printf(b, " case %d: ", k);
            if (unified == TY_POLY && method_is_void(&c->scopes[kmi])) {
              /* void-return (raises): call then fall through with nil */
              buf_puts(b, mc_method(c, &c->scopes[kmi]));
              buf_puts(b, "(");
              { const char *ld = emit_cmethod_self_cls_arg(c, kmi, k, ocv.p, b);
                emit_args_filled(c, kmi, nt_ref(nt, id, "arguments"), ld, b); }
              emit_cmethod_block_arg(c, id, &c->scopes[kmi], blk_tmp, b);
              buf_printf(b, "); _t%d = sp_box_nil(); break;", rtmp);
            }
            else {
              /* emit_boxed_text, not a hand-listed set of box functions: an arm
                 whose return type was not in that list (a Symbol, a range, an
                 object) assigned its raw value to the sp_RbVal result, which
                 does not compile (#4053). */
              Buf ab; memset(&ab, 0, sizeof ab);
              buf_puts(&ab, mc_method(c, &c->scopes[kmi]));
              buf_puts(&ab, "(");
              { const char *ld = emit_cmethod_self_cls_arg(c, kmi, k, ocv.p, &ab);
                emit_args_filled(c, kmi, nt_ref(nt, id, "arguments"), ld, &ab); }
              emit_cmethod_block_arg(c, id, &c->scopes[kmi], blk_tmp, &ab);
              buf_puts(&ab, ")");
              buf_printf(b, "_t%d = ", rtmp);
              if (unified == TY_POLY && kr != TY_POLY)
                emit_boxed_ret_call(c, &c->scopes[kmi], ab.p ? ab.p : "0", b);
              else if (oarms && !method_ret_is_oint(&c->scopes[kmi]))
                buf_printf(b, "%s(%s)", oint_of(unified), ab.p ? ab.p : "0");
              else buf_puts(b, ab.p ? ab.p : "0");
              free(ab.p);
              buf_puts(b, "; break;");
            }
          }
          buf_printf(b, " default: ");
          {
            TyKind dr = (TyKind)c->scopes[defmi].ret;
            if (unified == TY_POLY && method_is_void(&c->scopes[defmi])) {
              buf_puts(b, mc_method(c, &c->scopes[defmi]));
              buf_puts(b, "(");
              { const char *ld = emit_cmethod_self_cls_arg(c, defmi, cid, ocv.p, b);
                emit_args_filled(c, defmi, nt_ref(nt, id, "arguments"), ld, b); }
              emit_cmethod_block_arg(c, id, &c->scopes[defmi], blk_tmp, b);
              buf_printf(b, "); _t%d = sp_box_nil(); break;", rtmp);
            }
            else {
              Buf db; memset(&db, 0, sizeof db);
              buf_puts(&db, mc_method(c, &c->scopes[defmi]));
              buf_puts(&db, "(");
              { const char *ld = emit_cmethod_self_cls_arg(c, defmi, cid, ocv.p, &db);
                emit_args_filled(c, defmi, nt_ref(nt, id, "arguments"), ld, &db); }
              emit_cmethod_block_arg(c, id, &c->scopes[defmi], blk_tmp, &db);
              buf_puts(&db, ")");
              buf_printf(b, "_t%d = ", rtmp);
              if (unified == TY_POLY && dr != TY_POLY)
                emit_boxed_ret_call(c, &c->scopes[defmi], db.p ? db.p : "0", b);
              else if (oarms && !method_ret_is_oint(&c->scopes[defmi]))
                buf_printf(b, "%s(%s)", oint_of(unified), db.p ? db.p : "0");
              else buf_puts(b, db.p ? db.p : "0");
              free(db.p);
              buf_printf(b, "; break;");
            }
          }
          /* the value in the slot the inference gave the call: boxed where
             that slot is a box and the arms agreed on a plain type (#8645) */
          Repr want2r = repr_of(c, id);
          if (want2r.kind == RK_BOXED && unified != TY_POLY && !oarms) {
            char rv[24]; snprintf(rv, sizeof rv, "_t%d", rtmp);
            buf_puts(b, " } ");
            emit_boxed_text(c, unified, rv, b);
            buf_puts(b, "; })");
          }
          else buf_printf(b, " } _t%d; })", rtmp);
        }
        free(objptr.p); free(ocv.p);
        return 1;
      }
      Buf sgb; memset(&sgb, 0, sizeof sgb);
      if (!class_has_subclass(c, cid) &&
          emit_sg_accessor(c, id, cid, c->classes[cid].name, name, argc, argv, &sgb)) {
        buf_puts(b, "((void)("); emit_expr_for_effect(c, robj, b); buf_printf(b, "), %s)", sgb.p);
        free(sgb.p);
        return 1;
      }
      free(sgb.p);
    }
  }
  /* SomeClass.name / .to_s / .inspect -> the class-name string. A
     user-defined singleton (def self.name) shadows the builtin: skip the
     fold and let the normal class-method dispatch emit the call. */
  if (recv >= 0 && argc == 0 &&
      is_name_reader(name) &&
      nt_kind(nt, recv) == NK_ConstantReadNode &&
      nt_str(nt, recv, "name") && const_node_class_index(c, recv) >= 0 &&
      call_target(c, id, const_node_class_index(c, recv), name, CT_CMETHOD, NULL) < 0) {
    { int qci = const_node_class_index(c, recv);
      if (comp_class_anonymous(c, qci)) {
        buf_printf(b, "%s((sp_Class){%d})", comp_class_reader_fn(c, name, cplan_pinned_builtin(c, id)), qci);
        return 1;
      }
      const char *qn8 = qci >= 0 ? class_ruby_name(c, qci) : NULL;
      buf_printf(b, "SPL(\"%s%s\")", qn8 ? qn8 : nt_str(nt, recv, "name"), comp_class_inspect_suffix(c, qci, name)); }
    return 1;
  }
  /* self.name / self.to_s / self.inspect inside a class method -> class name.
     A method a subclass inherits runs with self = that subclass, so when the
     receiving class rides in (cmethod_takes_self_cls) resolve the name at run
     time rather than folding the defining class's. */
  /* bare `name` inside a class method body -> the class name */
  if (argc == 0 && (recv < 0 ? is_class_name_name(name) :
      (is_name_reader(name) &&
       nt_kind(nt, recv) == NK_SelfNode &&
       !nt_int(nt, recv, "sclass_value", 0)))) {   /* a singleton class's is its own */
    Scope *encl = comp_scope_of(c, id);
    if (encl && encl->is_cmethod && encl->class_id >= 0 &&
        call_target(c, id, encl->class_id, name, CT_CMETHOD, NULL) < 0) {
      if (cmethod_takes_self_cls(c, encl))
        buf_printf(b, "%s(%s)", comp_class_reader_fn(c, name, cplan_pinned_builtin(c, id)), cmethod_self_cls(c, encl));
      else if (comp_class_anonymous(c, encl->class_id))
        buf_printf(b, "%s((sp_Class){%d})", comp_class_reader_fn(c, name, cplan_pinned_builtin(c, id)), encl->class_id);
      else {
        /* the Ruby-visible name: the enclosing path, with any collision
           qualification undone (`Brainfuck__Array` is `Brainfuck::Array`) */
        const char *qn9 = class_ruby_name(c, encl->class_id);
        buf_printf(b, "SPL(\"%s%s\")", qn9 ? qn9 : c->classes[encl->class_id].name, comp_class_inspect_suffix(c, encl->class_id, name));
      }
      return 1;
    }
  }
  return 0;
}

static int emit_root_reopen_call_plain(Compiler *c, int id, Buf *b, const NodeTable *nt, int recv, int ci, int mi);
/* The test that Integer cell `cell` holds v (an sp_RbVal under --int-overflow=promote) */
static void emit_cell_test(Compiler *c, const char *cell, int v, Buf *b) {
  const LocalVar *g = comp_gvar(c, cell + 1);
  buf_printf(b, g && repr_slot_kind(c, g) == RK_BOXED ? "sp_poly_eq(gv_%s, sp_box_int(%dLL))" : "gv_%s == %dLL", cell + 1, v);
}
/* ...and a respond_to?'s (cplan_top_respond_cells), each version's cell ored: *pub that a public
   version is live, *all, for a true include_all, that any is, empty where every state answers
   true (the one version, surely live) */
static void emit_top_respond_tests(Compiler *c, const CplanCells *cs, Buf *pub, Buf *all) {
  int pb = core_bit_of_vis(SP_VIS_PUBLIC);
  for (int k = 0; k < cs->n; k++) {
    int vg = cs->vis[k][0] != 0, live = cs->cell[k][0] != 0;
    if (vg || cs->ans[k] == pb) {
      if (pub->len) buf_puts(pub, " || ");
      if (vg && live) buf_puts(pub, "(");
      if (live) emit_cell_test(c, cs->cell[k], cs->val[k], pub);
      if (vg && live) buf_puts(pub, " && ");
      if (vg) emit_cell_test(c, cs->vis[k], SP_VIS_PUBLIC, pub);
      if (vg && live) buf_puts(pub, ")");
    }
    if (live && cs->ans[k] != pb && (vg || cs->ans[k])) {
      if (all->len) buf_puts(all, " || ");
      emit_cell_test(c, cs->cell[k], cs->val[k], all);
    }
  }
}
/* The tests of the cells cs that call `id` reads of main's def (cplan_top_def_cells), each version's
   cell ored, in t[0..3), which the call asks in turn: t[0] that a version open to the call is live,
   t[1] a private one, t[2] a protected one where that is closed to the call
   (cplan_top_protected_open); a version whose visibility only the run tells, by its visibility
   cell; the one version where it has surely run (no version cell), by that cell alone, each test
   whole. An empty test is none. */
static void emit_top_cell_tests(Compiler *c, int id, const CplanCells *cs, Buf t[3]) {
  int openp = cplan_top_protected_open(c, id), pub = core_bit_of_vis(SP_VIS_PUBLIC), priv = core_bit_of_vis(SP_VIS_PRIVATE);
  for (int k = 0; k < cs->n; k++) {
    int vg = cs->vis[k][0] != 0, live = cs->cell[k][0] != 0;
    /* (a static answer goes to its one test; an undef's, 0, to none: the undefined arm) */
    int to = cs->ans[k] == pub || (cs->ans[k] && cs->ans[k] != priv && openp) ? 0 : cs->ans[k] == priv ? 1 : cs->ans[k] ? 2 : -1;
    for (int j = 0; j < 3; j++) {
      if (vg ? (j == 2 && openp) || (!j && !live) : j != to) continue;
      if (t[j].len) buf_puts(&t[j], " || ");
      int whole = vg && (j != 1 || !live || !openp);   /* (the private test past an open one, all a closed one can be, reads the version cell alone) */
      if (vg && live && whole) buf_puts(&t[j], "(");
      if (live) emit_cell_test(c, cs->cell[k], cs->val[k], &t[j]);
      if (!whole) continue;
      if (live) buf_puts(&t[j], " && ");
      if (!j) buf_puts(&t[j], "!(");
      emit_cell_test(c, cs->vis[k], j == 2 ? SP_VIS_PROTECTED : SP_VIS_PRIVATE, &t[j]);
      if (!j && !openp) { buf_puts(&t[j], " || "); emit_cell_test(c, cs->vis[k], SP_VIS_PROTECTED, &t[j]); }
      if (!j) buf_puts(&t[j], ")");
      if (live) buf_puts(&t[j], ")");
    }
  }
}
/* A call the cells of main's def guard (CallPlan.vis_cell, .live_cells), with the arms the plan
   gives (cplan_top_def_cells): main's def runs where the cells say a version open to the call is
   live, the call raises the private or protected method's NoMethodError as a closed call does
   where they say a closed one is (emit_vis_refusal_guard), and CRuby's undefined method error
   while none is (emit_undefined_raise). The settle pass keeps every cell the plan reads
   (ver_cells_settle). A plan that says cells is written with them: an arm that cannot be
   written is the compiler's error, never a call the cells do not guard */
static void emit_vis_cell_call(Compiler *c, int id, const CallPlan *p, Buf *b, const NodeTable *nt, int recv, int tm, int boxed) {
  CplanCells cs;
  if (!cplan_top_def_cells(c, id, p, &cs)) {
    fprintf(stderr, "spinel: internal: a call the plan guards by a top-level def's cells has none\n");
    exit(1);
  }
  Buf test[3], call, refuse[2], undef;
  memset(test, 0, sizeof test); memset(&call, 0, sizeof call); memset(refuse, 0, sizeof refuse); memset(&undef, 0, sizeof undef);
  emit_top_cell_tests(c, id, &cs, test);
  int vers = 0;
  for (int k = 0; k < cs.n; k++) vers |= cs.cell[k][0] != 0;
  /* (a receiver with an effect is held first, as the arms read it; where an argument has one, the
     receiver and every argument, in order; each in its own form, its nil kept) */
  int an = 0, args = 0, mark = g_n_argov;
  const int *av = call_args(nt, id, &an);
  for (int i = 0; i < an; i++) args |= subtree_has_side_effect(c, av[i]);
  int held = args || subtree_has_side_effect(c, recv);
  if (held) {
    argov_reserve();
    hold_bind_operand_pre(c, recv);
  }
  for (int i = 0; args && i < an; i++) hold_bind_operand_pre(c, av[i]);
  /* (the call's own prelude, a count's ArgumentError among it, runs in its arm: CRuby looks the
     method up and checks its visibility before its arity) */
  Buf cpre; memset(&cpre, 0, sizeof cpre);
  Buf *sv_pre = g_pre; g_pre = &cpre;
  int made = (vers && !test[0].len) || emit_root_reopen_call_plain(c, id, &call, nt, recv, c->scopes[tm].class_id, tm);
  g_pre = sv_pre;
  for (int j = 0; j < 2; j++)
    made = made && (!test[j + 1].len || emit_vis_refusal_guard(c, id, j ? SP_VIS_PROTECTED : SP_VIS_PRIVATE, &refuse[j]));
  made = made && (!vers || emit_undefined_raise(c, id, &undef));
  if (held) view_unbind(mark);
  if (!made) {
    fprintf(stderr, "spinel: internal: an arm of a call a top-level def's cells guard cannot be written\n");
    exit(1);
  }
  if (cpre.len && call.p) {
    Buf w; memset(&w, 0, sizeof w);
    buf_printf(&w, "({ %s%s; })", cpre.p, call.p);
    free(call.p);
    call = w;
  }
  free(cpre.p);
  /* (a send's fallback arm answers boxed, as the refusals' dead values are: the call fits the
     node's slot, boxed when that is not; a yielding one's proc form answers boxed already) */
  if (boxed && call.p && !c->scopes[tm].yields && repr_of(c, id).kind != RK_BOXED) {
    Buf bx; memset(&bx, 0, sizeof bx);
    emit_boxed_text(c, repr_of(c, id).as_ty, call.p, &bx);
    free(call.p);
    call = bx;
  }
  /* (the one version where it has surely run reads only its visibility cell: no undefined arm) */
  buf_puts(b, "(");
  for (int j = 0; j < 3; j++)
    if (test[j].len) buf_printf(b, vers ? "(%s) ? %s : " : "%s ? %s : ", test[j].p, j ? refuse[j - 1].p : call.p);
  buf_printf(b, "%s)", vers ? undef.p : call.p);
  for (int j = 0; j < 3; j++) free(test[j].p);
  free(call.p); free(refuse[0].p); free(refuse[1].p); free(undef.p);
}

/* A program's method mi on a root class ci (NilClass, Numeric or Object)
   that call id runs on recv, which any receiver the lookup reaches the root
   for takes: the owner picks how the receiver is passed (nil carries
   nothing, Numeric's and Object's self is boxed). A yielding one goes
   through its proc form (#5779), with the call's block or without one: it
   has no symbol of its own, being spliced where it can. */
int emit_root_reopen_call(Compiler *c, int id, Buf *b, const NodeTable *nt, int recv, int ci, int mi) {
  const CallPlan p = cplan_user(c, id);
  if (p.mi != mi || (!p.vis_cell && !p.live_cells)) return emit_root_reopen_call_plain(c, id, b, nt, recv, ci, mi);
  emit_vis_cell_call(c, id, &p, b, nt, recv, mi, 0);
  return 1;
}
/* See codegen_call_arms.h. */
void emit_send_fallback_guarded(Compiler *c, int id, Buf *b) {
  const CallPlan p = cplan_user(c, id);
  emit_vis_cell_call(c, id, &p, b, c->nt, nt_ref(c->nt, id, "receiver"), p.send_fallback, 1);
}
static int emit_root_reopen_call_plain(Compiler *c, int id, Buf *b, const NodeTable *nt, int recv, int ci, int mi) {
  if (emit_reopen_block_call(c, id, recv, mi, NULL, b)) return 1;
  if (g_plan_check) ucall_observe(c, id, mi, ci, 0);
  /* A root def whose body observes self takes the actual receiver. */
  int top = c->scopes[mi].class_id < 0;
  if (!top && ci == comp_core_class(c, CORE_NILCLASS)) {
    /* (self is the `int self` the bool reopens take) */
    buf_printf(b, "((void)("); emit_expr_for_effect(c, recv, b);
    buf_printf(b, "), %s(0", mc_method(c, &c->scopes[mi]));
    emit_args_filled(c, mi, nt_ref(nt, id, "arguments"), ", ", b);
    emit_trailing_blk_arg(c, &c->scopes[mi], id, -1, b);
    buf_puts(b, "))");
    return 1;
  }
  if (!top && ci == comp_core_class(c, CORE_NUMERIC)) {
    size_t at = b->len;
    buf_printf(b, "%s(", mc_method(c, &c->scopes[mi]));
    int open = emit_reopen_recv_in_order(c, id, mi, recv, 1, NULL, at, b);
    buf_puts(b, open ? "); })" : ")");
    return 1;
  }
  /* a method with no value (it raises, or ends in a void call) where the
     site's slot wants one: nil in that slot's type */
  Repr want_repr = repr_of(c, id);
  TyKind want3 = repr_native_call_handle(c, id) ? repr_call_result_storage(want_repr.as_ty) : want_repr.as_ty;
  int void3 = method_is_void(&c->scopes[mi]) && want3 != TY_VOID && want3 != TY_UNKNOWN && want3 != TY_NIL;
  if (void3) buf_puts(b, "(");
  Buf call = {0};
  if (top) {
    if (!cplan_top_receiver(c, mi)) emit_top_recv_effect(c, recv);
    emit_method_call(c, id, &call);
  }
  else {
    buf_printf(&call, "%s(", mc_method(c, &c->scopes[mi]));
    int open = emit_reopen_recv_args(c, id, mi, recv, 1, NULL, 0, &call);
    emit_trailing_blk_arg(c, &c->scopes[mi], id, -1, &call);
    buf_puts(&call, open ? "); })" : ")");
  }
  /* (the value-less one's slot takes the nil below, not a coerced one) */
  if (void3) buf_puts(b, call.p);
  /* a method answering an Integer or Float with its nil beside it
     (method_ret_is_oint) fits the node's form: an oint slot keeps it, a
     boxed one boxes it, a plain one reads the number (a nil raises) */
  else if (method_ret_is_oint(&c->scopes[mi]) && want_repr.kind == RK_OPT) buf_puts(b, call.p);
  else if (method_ret_is_oint(&c->scopes[mi]) && want_repr.kind == RK_BOXED) emit_boxed_ret_call(c, &c->scopes[mi], call.p, b);
  else if (method_ret_is_oint(&c->scopes[mi])) buf_printf(b, "%s(%s)", oint_arg((TyKind)c->scopes[mi].ret), call.p);
  else emit_coerce_text(c, id, repr_method_ret_storage(&c->scopes[mi]), want_repr.kind == RK_BOXED ? TY_POLY : want3,
                        CO_HOLD, call.p, "an Object method result", b);
  free(call.p);
  if (void3) buf_printf(b, ", %s)", want_repr.kind == RK_BOXED ? "sp_box_nil()" : default_value_from_compiler(c, want3));
  return 1;
}

/* a method a program's reopen of a builtin type defines, on a receiver of that type (not for an alias that captured the builtin) */
int emit_call_reopen_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, TyKind rt) {
  /* dispatch user-defined methods on reopened built-in types -- not for an
     alias that captured the builtin (builtin_only) */
  if (recv >= 0 && !cplan_builtin_call(c, id)) {
    if (rt == TY_RANDOM) {
      const CallPlan pl = cplan_user(c, id);
      if (pl.mi >= 0 && pl.via == UC_REOPEN && pl.dispatch == CP_DIRECT &&
          pl.owner_ci == comp_core_class(c, CORE_RANDOM)) {
        int mi = pl.mi, ci = pl.owner_ci;
        if (emit_reopen_block_call(c, id, recv, mi, NULL, b)) return 1;
        if (g_plan_check) ucall_observe(c, id, mi, ci, 0);
        size_t at = b->len;
        buf_puts(b, mc_method(c, &c->scopes[mi]));
        buf_puts(b, "(");
        int open = emit_reopen_recv_args(c, id, mi, recv, 0, NULL, at, b);
        emit_trailing_blk_arg(c, &c->scopes[mi], id, -1, b);
        buf_puts(b, open ? "); })" : ")");
        return 1;
      }
    }
    int oc_cn = -1;
    switch (rt) {
    case TY_STRING: case TY_STRBUF: case TY_INT:
    case TY_FLOAT: case TY_SYMBOL: case TY_RANGE:
    case TY_TIME: case TY_THREAD: case TY_FIBER:
    case TY_ENUMERATOR: case TY_IO: case TY_CLASS:
      oc_cn = core_of_type(rt); break;
    default: break;
    }
    if (oc_cn >= 0) {
      int oc_ci = rt == TY_IO ? io_reopen_class(c, id, name) : comp_core_class(c, oc_cn);
      if (oc_ci >= 0) {
        int oc_mi = call_target(c, id, oc_ci, name, 0, NULL);
        if (oc_mi >= 0 && rt == TY_IO) { emit_io_reopen_call(c, id, recv, name, b); return 1; }
        if (oc_mi >= 0) {
          if (core_reopen_calls_proc_form(oc_cn) && emit_reopen_block_call(c, id, recv, oc_mi, NULL, b)) return 1;
          if (g_plan_check) ucall_observe(c, id, oc_mi, oc_ci, 0);
          size_t at = b->len;
          /* the method's own name: an alias's call names the method it
             resolved to */
          buf_printf(b, "%s(", mc_method(c, &c->scopes[oc_mi]));
          int open = emit_reopen_recv_args(c, id, oc_mi, recv, 0, NULL, at, b);
          /* a method taking `&block` takes the call's block, or NULL (#7200) */
          emit_callee_block_arg(c, id, &c->scopes[oc_mi], b);
          buf_puts(b, open ? "); })" : ")");
          return 1;
        }
      }
    }
    /* Hash reopening: any hash-typed receiver -> box to sp_RbVal */
    if (ty_is_hash(rt)) {
      int hc_ci = comp_core_class(c, CORE_HASH);
      int hc_mi = hc_ci >= 0 ? call_target(c, id, hc_ci, name, 0, NULL) : -1;
      if (hc_mi >= 0 && emit_reopen_block_call(c, id, recv, hc_mi, NULL, b)) return 1;
      if (hc_mi >= 0) {
        if (g_plan_check) ucall_observe(c, id, hc_mi, hc_ci, 0);
        size_t at = b->len;
        buf_printf(b, "%s(", mc_method(c, &c->scopes[hc_mi]));
        int open = emit_reopen_recv_args(c, id, hc_mi, recv, 1, NULL, at, b);
        emit_trailing_blk_arg(c, &c->scopes[hc_mi], id, -1, b);
        buf_puts(b, open ? "); })" : ")");
        return 1;
      }
    }
    /* NilClass methods on a receiver known to be nil, and Numeric's on an
       Integer / Float receiver whose own reopen (above) did not answer (the
       inference twin has typed it) */
    if (rt == TY_NIL || rt == TY_INT || rt == TY_FLOAT || rt == TY_BIGINT) {
      int rc_ci = comp_core_class(c, rt == TY_NIL ? CORE_NILCLASS : CORE_NUMERIC);
      int rc_mi = rc_ci >= 0 ? call_target(c, id, rc_ci, name, 0, NULL) : -1;
      if (rc_mi >= 0) return emit_root_reopen_call(c, id, b, nt, recv, rc_ci, rc_mi);
    }
    /* Array reopening: any array-typed receiver -> box to sp_RbVal */
    if (ty_is_array(rt)) {
      int oc_ci2 = comp_core_class(c, CORE_ARRAY);
      if (oc_ci2 >= 0) {
        int oc_mi2 = call_target(c, id, oc_ci2, name, 0, NULL);
        if (oc_mi2 >= 0) {
          const char *box_fn = (rt == TY_INT_ARRAY) ? "sp_box_int_array" :
                               (rt == TY_STR_ARRAY) ? "sp_box_str_array" :
                               (rt == TY_FLOAT_ARRAY) ? "sp_box_float_array" : "sp_box_poly_array";
          if (emit_reopen_block_call(c, id, recv, oc_mi2, box_fn, b)) return 1;
          size_t at = b->len;
          buf_printf(b, "%s(", mc_method(c, &c->scopes[oc_mi2]));
          int open = emit_reopen_recv_args(c, id, oc_mi2, recv, 1, box_fn, at, b);
          emit_trailing_blk_arg(c, &c->scopes[oc_mi2], id, -1, b);
          buf_puts(b, open ? "); })" : ")");
          return 1;
        }
      }
    }
    /* Object reopening: universal fallback -> box receiver to sp_RbVal */
    {
      int oc_ci3 = comp_core_class(c, CORE_OBJECT);
      if (oc_ci3 >= 0) {
        const CallPlan pl = cplan_user(c, id);
        int planned = pl.via == UC_REOPEN && pl.owner_ci == oc_ci3 && pl.dispatch == CP_DIRECT;
        /* a class value answers a public method of Class's or Module's
           (class_eval, name) ahead of Object's, as the plan reads it
           (cplan_resolve_call's root fallback): a program's Kernel#class_eval
           is not what `klass.class_eval { ... }` runs, so the call is left
           to the class-value paths, and refused where none has it */
        if (!planned && rt == TY_CLASS && cplan_class_value_answers(c, id, recv, name)) return 0;
        int oc_mi3 = planned ? pl.mi : call_target(c, id, oc_ci3, name, 0, NULL);
        if (g_plan_check && planned) {
          cplan_served("object-fallback");
          int own = call_target(c, id, oc_ci3, name, 0, NULL);
          if (own != oc_mi3)
            fprintf(stderr, "plan-check: cplan-conflict: object-fallback node %d: plan %d, lookup %d\n",
                    id, oc_mi3, own);
        }
        if (oc_mi3 >= 0) return emit_root_reopen_call(c, id, b, nt, recv, oc_ci3, oc_mi3);
      }
    }
  }
  return 0;
}

/* Can instance method e run only with a self whose class looks its name up
   to e itself? So when e is a class's own def, no other method of its name
   calls super (an override's super reaches e with the subclass's self), no
   alias names it, and no alias_method, remove_method (which uncovers it
   again) or instance_method (whose UnboundMethod a bind runs) names it or
   a name computed at run time. A descendant whose own lookup of the name is
   another method is then no self inside e: `Date#marshal_load`'s
   `initialize(jd, sg, nil, ...)` is never run by a DateTime, whose
   marshal_load is its own. */
/* What self_scope_runs_only_inherited reads of the whole program, gathered
   once: the names a method calling super has (twice when two do), the names
   an alias, alias_method, remove_method or instance_method gives, and
   whether one of those names a method at run time. Sorted for bsearch. */
typedef struct {
  const NodeTable *nt; int nscopes;
  const char **sup; int nsup;     /* a name per super-calling method */
  const char **named; int nnamed;
  int dynamic;
} SelfOnlyFacts;
static int sof_cmp(const void *a, const void *b) {
  return strcmp(*(const char *const *)a, *(const char *const *)b);
}
static int sof_count(const char **v, int n, const char *nm) {
  const char **at = n ? bsearch(&nm, v, (size_t)n, sizeof *v, sof_cmp) : NULL;
  if (!at) return 0;
  const char **lo = at, **hi = at;
  while (lo > v && strcmp(lo[-1], nm) == 0) lo--;
  while (hi + 1 < v + n && strcmp(hi[1], nm) == 0) hi++;
  return (int)(hi - lo) + 1;
}
static void sof_push(const char ***v, int *n, int *cap, const char *nm) {
  if (*n == *cap) {
    *cap = *cap ? *cap * 2 : 16;
    *v = (const char **)realloc(*v, sizeof **v * (size_t)*cap);
    if (!*v) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  }
  (*v)[(*n)++] = nm;
}
static const SelfOnlyFacts *self_only_facts(Compiler *c) {
  static SelfOnlyFacts f;
  const NodeTable *nt = c->nt;
  if (f.nt == nt && f.nscopes == c->nscopes) return &f;
  free(f.sup); free(f.named);
  memset(&f, 0, sizeof f);
  f.nt = nt; f.nscopes = c->nscopes;
  int csup = 0, cnamed = 0;
  for (int s = 0; s < c->nscopes; s++)
    if (c->scopes[s].name && scope_calls_super(c, s)) sof_push(&f.sup, &f.nsup, &csup, c->scopes[s].name);
  int n = 0;
  const int *ids = nt_nodes_of_kind(nt, NK_AliasMethodNode, &n);
  for (int i = 0; i < n; i++) {
    int on = nt_ref(nt, ids[i], "old_name");
    const char *an = on >= 0 ? nt_str(nt, on, "value") : NULL;
    if (an) sof_push(&f.named, &f.nnamed, &cnamed, an);
    else f.dynamic = 1;
  }
  static const char *const W[] = { "alias_method", "remove_method", "instance_method",
    "public_instance_method", NULL };
  ids = nt_nodes_of_kind(nt, NK_CallNode, &n);
  for (int i = 0; i < n; i++) {
    const char *nm = nt_str(nt, ids[i], "name");
    int w = 0;
    for (int k = 0; nm && W[k]; k++) if (sp_streq(nm, W[k])) { w = 1; break; }
    if (!w) continue;
    int a = nt_ref(nt, ids[i], "arguments"), ac = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
    for (int j = 0; j < ac; j++) {
      NodeKind ak = nt_kind(nt, av[j]);
      const char *v = ak == NK_SymbolNode ? nt_str(nt, av[j], "value")
                    : ak == NK_StringNode ? nt_str(nt, av[j], "content") : NULL;
      if (v) sof_push(&f.named, &f.nnamed, &cnamed, v);
      else f.dynamic = 1;
    }
  }
  if (f.nsup) qsort(f.sup, (size_t)f.nsup, sizeof *f.sup, sof_cmp);
  if (f.nnamed) qsort(f.named, (size_t)f.nnamed, sizeof *f.named, sof_cmp);
  return &f;
}

int self_scope_runs_only_inherited(Compiler *c, int e) {
  const NodeTable *nt = c->nt;
  if (e < 0 || e >= c->nscopes) return 0;
  const Scope *es = &c->scopes[e];
  const char *en = es->name;
  if (!en || es->is_cmethod || es->is_module_function || es->class_id < 0 ||
      es->def_node < 0 || nt_kind(nt, es->def_node) != NK_DefNode ||
      comp_class_is_module(c, &c->classes[es->class_id]))
    return 0;
  const SelfOnlyFacts *f = self_only_facts(c);
  if (f->dynamic || sof_count(f->named, f->nnamed, en)) return 0;
  /* another method of the name calling super: e's own super is not one */
  int sup = sof_count(f->sup, f->nsup, en);
  return sup - (sup && scope_calls_super(c, e)) == 0;
}

/* an implicit-self call inside an instance method (or an instance_eval block): a member read,
   a dispatch on self's class (a reopen's own method, a descendant's override), or an Object
   reopening's method */
int emit_call_implicit_self_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv) {
  /* implicit-self call inside an instance method */
  if (recv < 0) {
    Scope *self = comp_scope_of(c, id);
    /* Inside an instance_eval/exec block, g_ie_class_id is the rebound
       receiver class and takes priority -- the splice may sit inside a class
       method whose own class (g_emitting_class_id) is unrelated to the block's
       self. Otherwise, when emitting a scope transplanted by include
       (g_emitting_class_id is set), dispatch through the emitting class so
       overrides are found correctly. */
    int dispatch_cid = (g_ie_class_id >= 0) ? g_ie_class_id
                     : (g_emitting_class_id >= 0) ? g_emitting_class_id : self->class_id;
    /* (the plan's switch on self's class whose default arm is a top-level
       def or Object's method is on the class the call is written in, also
       where that method is spliced on a subclass's self: the switch's arms
       below the subclass are the ones its self can reach,
       call_takes_root_switch) */
    if (call_takes_root_switch(c, id)) dispatch_cid = self->class_id;
    /* in a class method self is the class: its instances' methods are not
       its own, only one Object or Module gives every class */
    if (dispatch_cid >= 0 && self->is_cmethod && g_ie_class_id < 0 &&
        comp_class_self_inst_mi(c, id, dispatch_cid, name) < 0)
      dispatch_cid = -1;
    if (dispatch_cid >= 0) {
      if (emit_or_take_back(c, id, b, emit_implicit_self_member)) return 1;
      /* The contextual plan supplies both the target and dispatch form. */
      const CallPlan pl = implicit_self_plan(c, id, dispatch_cid);
      int mi = pl.chain && pl.via == UC_INST && pl.owner_ci == dispatch_cid ? pl.mi : -1;
      if (g_plan_check) cplan_served("implicit-self-late");
      cplan_check_missing(c, id, mi, dispatch_cid, name, 0, "implicit-self-late");
      /* Template-method pattern: a base-class method calls an abstract method
         that is implemented only in subclasses. Not found up the chain, but if a
         descendant defines it, emit_dispatch can still resolve it virtually on
         self's runtime class. */
      int dispatch = mi >= 0 || (!self->is_cmethod && pl.dispatch >= CP_SWITCH);
      if (dispatch && emit_reopen_own_call(c, id, dispatch_cid, b)) return 1;
      if (dispatch) {
        emit_dispatch(c, dispatch_cid, name, g_self, nt_ref(nt, id, "arguments"), nt_ref(nt, id, "block"), b);
        return 1;
      }
      /* A reopened Object's method is every object's: a bare call to it from
         an instance method -- activesupport's `acts_like?(:time)` inside
         DateAndTime::Zones#in_time_zone, copied into Date and Time -- reaches
         it with self as the receiver, boxed the way the explicit `obj.m`
         fallback boxes its receiver. Only inlining served it before; the
         method body itself raised NoMethodError. */
      if (mi < 0 && !self->is_cmethod && nt_ref(nt, id, "block") < 0 && g_self) {
        int oc = comp_core_class(c, CORE_OBJECT);
        int omi = oc >= 0 && oc != dispatch_cid ? call_target(c, id, oc, name, 0, NULL) : -1;
        if (omi >= 0) {
          const char *scn = c->classes[dispatch_cid].name;
          TyKind st = TY_UNKNOWN;
          if (!scn) st = TY_UNKNOWN;
          else if (sp_streq(scn, "String"))  st = TY_STRING;
          else if (sp_streq(scn, "Integer")) st = TY_INT;
          else if (sp_streq(scn, "Float"))   st = TY_FLOAT;
          else if (sp_streq(scn, "Symbol"))  st = TY_SYMBOL;
          else if (sp_streq(scn, "Time"))    st = TY_TIME;
          else if (sp_streq(scn, "Array") || sp_streq(scn, "Hash") || sp_streq(scn, "Numeric")) st = TY_POLY;
          else if (!is_builtin_reopen(scn) && !comp_class_is_module(c, &c->classes[dispatch_cid]) &&
                   !comp_ty_value_obj(c, ty_object(dispatch_cid))) st = ty_object(dispatch_cid);
          if (st != TY_UNKNOWN) {
            if (g_plan_check) ucall_observe(c, id, omi, oc, 0);
            buf_printf(b, "%s(", mc_method(c, &c->scopes[omi]));
            if (ty_is_object(st)) { buf_printf(b, "sp_box_obj(%s, ", g_self); arysub_box_id(c, st, b); buf_puts(b, ")"); }
            else emit_boxed_text(c, st, g_self, b);
            emit_args_filled(c, omi, nt_ref(nt, id, "arguments"), ", ", b);
            buf_puts(b, ")");
            return 1;
          }
        }
      }
    }
  }
  return 0;
}

/* Does the program ask Class#{,public_,protected_,private_}method_defined?
   with a name or a receiver only the run time knows? Then the reflection
   table below is emitted. */
int refl_md_dynamic_used(Compiler *c) {
  const NodeTable *nt = c->nt;
  for (int id = 0; id < nt->count; id++) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || (!sp_streq(nm, "method_defined?") && !sp_streq(nm, "public_method_defined?") &&
                !sp_streq(nm, "protected_method_defined?") && !sp_streq(nm, "private_method_defined?"))) continue;
    int args = nt_ref(nt, id, "arguments");
    int an = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    if (an < 1 || !av) continue;
    if (!refl_md_literal_call(nt, nt_ref(nt, id, "receiver"), av[0])) return 1;
  }
  return 0;
}

/* sp_refl_method_defined(klass, name, mask, inherit): what the literal
   method_defined? branch answers at compile time, as a table per class.
   mask: 1 public, 2 protected, 4 private. */
/* a name of a class's chain, the reflection table's candidate */
static void md_name_note(void *ud, const char *name) {
  refl_note(ud, name, 0);
}
/* The names the table's callers may ask: every call of the family the table
   answers (refl_md_dynamic_used's) names its method by a literal, its
   receiver perhaps the run time's alone (`v.class.private_method_defined?(:to_ary)`,
   Enumerable#flat_map's); 0 where one names it by a value. A call on a
   constant counts too, which the table may answer once it is written. */
static int refl_md_asked_names(Compiler *c, ReflNames *out) {
  const NodeTable *nt = c->nt;
  for (int id = 0; id < nt->count; id++) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || (!sp_streq(nm, "method_defined?") && !sp_streq(nm, "public_method_defined?") &&
                !sp_streq(nm, "protected_method_defined?") && !sp_streq(nm, "private_method_defined?"))) continue;
    int args = nt_ref(nt, id, "arguments");
    int an = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    if (an < 1 || !av) continue;
    NodeKind ak = nt_kind(nt, av[0]);
    const char *lit = ak == NK_SymbolNode ? nt_str(nt, av[0], "value") : ak == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
    if (!lit) return 0;
    refl_note(out, lit, 0);
  }
  return 1;
}
/* The names the table holds rows for (emit_refl_method_defined), into rn */
static void refl_md_table_names(Compiler *c, ReflNames *rn) {
  ReflNames asked;
  memset(&asked, 0, sizeof asked);
  int only = refl_md_asked_names(c, &asked);
  for (int s = 0; s < c->nscopes; s++)
    if (c->scopes[s].name && c->scopes[s].class_id >= 0) refl_note(rn, c->scopes[s].name, 0);
  for (int k = 0; k < c->nclasses; k++) cplan_chain_names(c, k, md_name_note, rn);
  for (int i = 0; i < c->n_native_methods; i++)
    if (c->native_methods[i].kind == 0) refl_note(rn, c->native_methods[i].name, 0);
  if (only) {
    int w = 0;
    for (int i = 0; i < rn->n; i++) {
      int keep = 0;
      for (int j = 0; j < asked.n && !keep; j++) keep = sp_streq(rn->v[i], asked.v[j]);
      if (keep) { rn->v[w] = rn->v[i]; rn->show[w] = rn->show[i]; w++; }
      else free(rn->v[i]);
    }
    rn->n = w;
  }
  refl_free(&asked);
}
/* See codegen_call_arms.h. */
void refl_md_table_cells(Compiler *c, void (*keep)(Compiler *, const char *)) {
  if (!refl_md_dynamic_used(c)) return;
  ReflNames rn;
  memset(&rn, 0, sizeof rn);
  refl_md_table_names(c, &rn);
  for (int k = 0; k < c->nclasses; k++)
    for (int i = 0; i < rn.n; i++)
      for (int own = 0; own < 2; own++) {
        CplanCells cs;
        if (!cplan_guarded_presence(c, k, rn.v[i], own, &cs)) continue;
        for (int j = 0; j < cs.n; j++) {
          if (cs.cell[j][0]) keep(c, cs.cell[j]);
          if (cs.vis[j][0]) keep(c, cs.vis[j]);
        }
      }
  refl_free(&rn);
}
void emit_refl_method_defined(Compiler *c, Buf *b) {
  /* every name a method or attr accessor of any class carries; where every
     caller names its method by a literal, those names alone: a row of
     another name is one no caller reads. The cells the rows' guarded
     presences read are kept for them (refl_md_table_cells) */
  ReflNames rn;
  memset(&rn, 0, sizeof rn);
  refl_md_table_names(c, &rn);
  char **names = rn.v;
  int nn = rn.n;
  buf_puts(b, "static int sp_refl_method_defined(sp_Class k, const char *name, int mask, int inherit) {\n  if (sp_class_sclass_p(k)) sp_raise_cls(\"NotImplementedError\", \"spinel: the methods of a singleton class held in a variable are not modeled\");\n");
  buf_puts(b, "  if (!strcmp(name, \"initialize\") || !strcmp(name, \"initialize_copy\") ||\n"
              "      !strcmp(name, \"initialize_clone\") || !strcmp(name, \"initialize_dup\")) return (mask & 4) != 0;\n");
  buf_puts(b, "  switch ("); emit_class_value_key(c, -1, "k", b); buf_puts(b, ") {\n");
  for (int k = 0; k < c->nclasses; k++) {
    Buf rows; memset(&rows, 0, sizeof rows);
    int nrows = 0;
    for (int i = 0; i < nn; i++) {
      const char *qm = names[i];
      if (sp_streq(qm, "initialize") || name_is_synth_method(c, qm) || comp_method_is_private_helper(c, k, qm) ||
          cplan_undefined(c, k, 0, qm)) continue;
      CplanPresence pr, ow;
      cplan_table_presence(c, k, 0, qm, &pr);
      /* a native class's binding with no def of the name, as the literal branch answers it */
      if (!pr.table && c->classes[k].is_native_class && comp_native_method_find(c, k, qm, 0, 0) >= 0) {
        int vb = refl_explicit_vis(&c->classes[k], qm);
        buf_puts(&rows, "      if (!strcmp(name, \"");
        emit_c_escaped(&rows, qm);
        buf_printf(&rows, "\")) return (%d & mask) != 0;\n", vb ? vb : 1);
        nrows++;
        continue;
      }
      if (!pr.table) continue;
      cplan_table_presence(c, k, CT_OWN, qm, &ow);
      int own = ow.table;
      int vis = pr.vis == SP_VIS_PRIVATE ? 4 : pr.vis == SP_VIS_PROTECTED ? 2 : 1;
      CplanCells chain_cs, own_cs;
      int guarded = cplan_guarded_presence(c, k, qm, 0, &chain_cs);
      buf_puts(&rows, "      if (!strcmp(name, \"");
      emit_c_escaped(&rows, qm);
      if (guarded) {
        cplan_guarded_presence(c, k, qm, 1, &own_cs);
        buf_puts(&rows, "\")) return ((inherit ? ");
        emit_guarded_presence(c, &chain_cs, &rows);
        buf_puts(&rows, " : ");
        emit_guarded_presence(c, &own_cs, &rows);
        buf_puts(&rows, ") & mask) != 0;\n");
      } else buf_printf(&rows, "\")) return (inherit || %d) && (%d & mask) != 0;\n", own, vis);
      nrows++;
    }
    if (nrows) {
      buf_printf(b, "    case %d:\n", k);
      buf_puts(b, rows.p);
      buf_puts(b, "      break;\n");
    }
    free(rows.p);
  }
  buf_puts(b, "  }\n");
  buf_puts(b, "  if (inherit && (mask & 1)) {\n");
  for (int u = 0; respond_universal[u]; u++) {
    buf_puts(b, "    if (!strcmp(name, \"");
    emit_c_escaped(b, respond_universal[u]);
    buf_puts(b, "\")) return 1;\n");
  }
  buf_puts(b, "  }\n  return 0;\n}\n");
  refl_free(&rn);
}

int refl_im_params_used(Compiler *c) {
  for (int id = 0; id < c->nt->count; id++) if (refl_im_params_call(c, id)) return 1;
  return 0;
}

/* The call site: sp_refl_instance_method_parameters(klass, name). */
int emit_refl_im_params_call(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  if (!refl_im_params_call(c, id)) return 0;
  int im = nt_ref(nt, id, "receiver");
  int recv = nt_ref(nt, im, "receiver");
  int args = nt_ref(nt, im, "arguments");
  int an = 0; const int *av = nt_arr(nt, args, "arguments", &an);
  TyKind nty = infer_type(c, av[0]);
  if (nty != TY_SYMBOL && nty != TY_STRING && nty != TY_POLY) return 0;
  Scope *encl = comp_scope_of(c, id);
  char selfbuf[48];
  const char *self_cls = NULL;
  if (recv < 0 && encl) {
    self_cls = scope_self_cls_text(c, encl, selfbuf, sizeof selfbuf);
  }
  if (recv < 0 && !self_cls) return 0;
  buf_puts(b, "sp_refl_instance_method_parameters(");
  if (recv >= 0 && infer_type(c, recv) == TY_POLY) { buf_puts(b, "sp_unbox_class("); emit_boxed(c, recv, b); buf_puts(b, ")"); }
  else if (recv >= 0) emit_expr(c, recv, b);
  else buf_puts(b, self_cls);
  /* a boxed name: a Symbol or a String, else CRuby's TypeError */
  if (nty == TY_POLY) { buf_puts(b, ", sp_sym_to_s_frozen(sp_thread_local_key("); emit_boxed(c, av[0], b); buf_puts(b, ")"); }
  else { buf_puts(b, nty == TY_SYMBOL ? ", sp_sym_to_s_frozen(" : ", ("); emit_expr(c, av[0], b); }
  buf_puts(b, "))");
  return 1;
}

/* sp_refl_instance_method_parameters(klass, name): the [[kind, name], ...]
   of the method `name` resolves to in klass's chain, as Method#parameters
   builds it; CRuby's NameError when there is none. */
void emit_refl_im_params(Compiler *c, Buf *b) {
  buf_puts(b, "static sp_PolyArray *sp_refl_instance_method_parameters(sp_Class k, const char *name) {\n  sp_sclass_unmodeled(k);\n");
  buf_puts(b, "  switch ("); emit_class_value_key(c, -1, "k", b); buf_puts(b, ") {\n");
  for (int k = 0; k < c->nclasses; k++) {
    Buf rows; memset(&rows, 0, sizeof rows);
    int nrows = 0;
    const char **seen = NULL; int nseen = 0;
    for (int s = 0; s < c->nscopes; s++) {
      const char *qm = c->scopes[s].name;
      if (!qm || c->scopes[s].class_id < 0 || c->scopes[s].is_cmethod) continue;
      int dup = 0;
      for (int i = 0; i < nseen && !dup; i++) dup = sp_streq(seen[i], qm);
      if (dup) continue;
      seen = realloc(seen, sizeof(char *) * (size_t)(nseen + 1));
      seen[nseen++] = qm;
      /* (the dispatcher's row for every class and name of the program: no call's question) */
      mtab_enter(c);
      int mi = call_target(c, -1, k, qm, CT_METHODS | CT_SHARED, NULL);
      mtab_leave(c);
      if (mi < 0 || cplan_undef_stops(c, -1, k, qm)) continue;
      int tr = ++g_tmp;
      buf_puts(&rows, "    if (!strcmp(name, \"");
      emit_c_escaped(&rows, qm);
      buf_printf(&rows, "\")) { sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);", tr, tr);
      emit_scope_parameters_pushes(c, mi, tr, &rows);
      buf_printf(&rows, " return _t%d; }\n", tr);
      nrows++;
    }
    free(seen);
    if (nrows) {
      buf_printf(b, "  case %d: {\n", k);
      buf_puts(b, rows.p);
      buf_puts(b, "    break; }\n");
    }
    free(rows.p);
  }
  buf_puts(b, "  }\n");
  buf_puts(b, "  sp_raise_cls(\"NameError\", sp_str_concat3(sp_str_concat3(\"undefined method '\", name, \"' for class '\"), sp_class_to_s(k), \"'\"));\n");
  buf_puts(b, "  return NULL;\n}\n");
}

/* Class.new / Module.new evaluated more than once (cplan_class_new): a class
   of its own at each evaluation, the record sp_rtclass_new makes for the
   site class, or the site class itself where its family has no records.
   The block's statements that run again run as each is made, with it as
   their self (cplan_rt_site_body). */
int emit_op_class_new(Compiler *c, const BopCtx *x, Buf *b) {
  int site, cnew = cplan_class_new(c, x->id, &site);
  emit_class_new_site(c, x->id, cnew, site, b);
  return 1;
}

/* See codegen_internal.h. */
void emit_class_new_raise(Compiler *c, int id, Buf *b) {
  int why = elab_builder_why(c, id);
  /* (the raise stands for the call where it runs on a class, the block
     unemitted: the defs it holds report what emitting them reports, a
     singleton def's refusal (sg_refused_def), as the call does on master) */
  int blk = nt_ref(c->nt, id, "block"), nid = 0;
  int *ids = blk >= 0 ? nt_subtree_ids((NodeTable *)c->nt, &blk, 1, &nid) : NULL;
  for (int i = 0; i < nid; i++) if (nt_kind(c->nt, ids[i]) == NK_DefNode) sg_refused_def(c, ids[i]);
  free(ids);
  char what[256];
  snprintf(what, sizeof what, "self.class.new with %s, where the method runs on a class,", cplan_class_new_refusal(why, 1));
  warn_unrouted_call(c, id, what);
  buf_puts(b, "sp_raise_cls(\"NotImplementedError\", \"spinel: ");
  emit_c_escaped(b, cplan_class_new_refusal(why, 0));
  buf_puts(b, "\")");
}
void emit_class_new_site(Compiler *c, int id, int cnew, int site, Buf *b) {
  if (cnew != CNEW_RUNTIME) { buf_printf(b, "((sp_Class){%d})", site); return; }
  int body = cplan_rt_site_body(c, site);
  if (body < 0) { buf_printf(b, "sp_rtclass_new(%d, %d)", site, comp_class_is_module(c, &c->classes[site])); return; }
  int t = ++g_tmp;
  char cls[32];
  snprintf(cls, sizeof cls, "_t%d", t);
  buf_printf(b, "({ sp_Class _t%d = sp_rtclass_new(%d, %d); ", t, site, comp_class_is_module(c, &c->classes[site]));
  buf_printf(b, "(void)%s(", mc_method(c, &c->scopes[body]));
  emit_cmethod_self_cls_arg(c, body, site, cls, b);
  buf_printf(b, "); _t%d; })", t);
}
