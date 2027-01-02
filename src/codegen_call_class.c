/* codegen_call_class.c -- emit_call_body's arms of Class and Module: reflection, constructors, class methods.
   Moved from emit_call_body (codegen_call.c) unchanged: each function holds
   a run of its arms, in their order, and answers 1 when one emitted the call
   (codegen_call_arms.h). */

#define SP_CODEGEN_ALLOW_CALL_TARGET
#define SP_CODEGEN_ALLOW_UNSUPPORTED
#include "codegen_internal.h"
#include "repr.h"
#include "codegen_poly.h"
#include "builtin_ops.h"
#include "call_plan.h"
#include "implicit_calls.h"
#include "method_table_check.h"
#include "codegen_call_arms.h"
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

/* The same, as the initializer of an sp_Class in static data. */
void emit_builtin_class_init(Compiler *c, const char *name, Buf *b) {
  int k = cv_builtin_class_index(c, name);
  if (k >= 0) buf_printf(b, "{%d}", k);
  else buf_printf(b, "{%d, SPL(\"%s\")}", builtin_class_val_id(name), name);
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

/* Does the kind class ci's instances hold take a builtin's boxed result (class_value_fill_evidence made it one)? */
int cv_container_fits(Compiler *c, int ci) {
  TyKind kd = comp_ary_kind(c, ci);
  return comp_ary_is_hash(c, ci) ? kd == TY_POLY_POLY_HASH : array_new_copies(kd);
}
/* Both [] and new fill a blank subclass from the builtin's boxed result. */
void emit_cv_container_result(Compiler *c, int id, int ci, int rt2, Buf *b) {
  int hash = comp_ary_is_hash(c, ci);
  const char *ct = arysub_array_ctype(c, ci);
  TyKind kd = comp_ary_kind(c, ci);
  if (!cv_container_fits(c, ci))
    unsupported(c, id, "a class value builds an Array or Hash subclass whose kind its arguments do not fit");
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
/* Array's or Hash's own `[]` of argc_txt values at argv_txt, or of the elements of the boxed Array argv_txt (argc_txt NULL) */
static void emit_builtin_aref_value(int hash, const char *argc_txt, const char *argv_txt, Buf *b) {
  if (argc_txt) buf_printf(b, "sp_builtin_class_aref('%c', %s, %s); ", hash ? 'H' : 'A', argc_txt, argv_txt);
  else buf_printf(b, "sp_builtin_class_aref_list('%c', %s); ", hash ? 'H' : 'A', argv_txt);
}
void emit_cv_ctor_arm(Compiler *c, int id, int ci, const char *argc_txt, const char *argv_txt, int rt2, Buf *b) {
  buf_printf(b, "case %d: { sp_RbVal _b = ", ci);
  emit_builtin_aref_value(comp_ary_is_hash(c, ci), argc_txt, argv_txt, b);
  emit_cv_container_result(c, id, ci, rt2, b);
}

static void emit_cv_positional_new_arm(Compiler *c, int id, int ci, int argc, const int *argv, const int *atmp, int rt2,
                                       CtorArityArms *aerr, const char *rtid, Buf *b);
/* Both implicit and explicit class receivers use the runtime class id.
   Evaluate an explicit receiver once, including when freeze returns it. */
void emit_class_frozen_call(Compiler *c, int id, int recv, int body, int freeze, Buf *b) {
  int t = ++g_tmp;
  buf_printf(b, "({ sp_Class _cl%d = ", t);
  if (recv >= 0) emit_expr(c, recv, b);
  else if (body >= 0) buf_printf(b, "((sp_Class){%d})", body);
  else buf_puts(b, g_cg.self.self ? g_cg.self.self : "self");
  buf_puts(b, "; ");
  emit_ignored_block_arg(c, id, b);
  if (freeze) buf_printf(b, "sp_class_freeze_id(_cl%d.cls_id); _cl%d; })", t, t);
  else buf_printf(b, "sp_class_frozen_id(_cl%d.cls_id); })", t);
}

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
  CgCtorBlock sv_cbt = ctor_block_enter(c, id, b);
  Buf av; memset(&av, 0, sizeof av);
  int list = nt_int(c->nt, id, "cv_list", 0);   /* (the one argument is the Array of them) */
  if (!list) buf_puts(&av, argc ? "(sp_RbVal[]){" : "NULL");
  int *atmp = sp_xcalloc((size_t)(argc > 0 ? argc : 1), sizeof(int));
  for (int a = 0; a < argc; a++) {
    atmp[a] = ++g_tmp;
    emit_root_boxed_node(c, argv[a], atmp[a], " ", b);
    buf_printf(&av, "%s_t%d", a ? ", " : "", atmp[a]);
  }
  if (argc && !list) buf_puts(&av, "}");
  char ans[24]; snprintf(ans, sizeof ans, "%d", argc);
  const char *an = list ? NULL : ans;
  emit_class_value_new_switch(c, id, recv, rt2, kt, 0, NULL, b);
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
    buf_printf(b, "{ _t%d = ", rt2);
    emit_builtin_aref_value(hash, an, av.p, b);
    buf_puts(b, "} break; ");
  }
  buf_printf(b, "default: sp_raise_nomethod(sp_sprintf(\"undefined method '[]' for %%s\", sp_nomethod_recv_desc(sp_box_class(_t%d)))); break; } _t%d; })",
             kt, rt2);
  ctor_block_leave(sv_cbt);
  free(av.p); free(atmp);
  return 1;
}

/* `mark` (or NULL) is the slot's assigned mark (ivar_set_mark), set after
   the store. */
static void emit_attr_writer_converted(Compiler *c, int arg, TyKind ivt, int iv_h, int tmp,
                                       const char *name, const char *mark, Buf *b) {
  TyKind avk = store_value_kind(c, arg);
  /* A nil-valued argument has no C type for a temporary. Keep its
     effects, store the slot's nil, and answer nil as the writer
     does rather than reading the slot as an ordinary number. */
  if (ty_is_nil_or_void(avk)) {
    buf_printf(b, "_t%d->iv_%s = ", tmp, iv_c(name));
    emit_coerce_into(c, arg, repr_rendered(c, ivt, iv_h), CO_HOLD, "an attribute writer", b);
    buf_printf(b, "; %s%s0; })", mark ? mark : "", mark ? " " : "");
    return;
  }
  int tv = ++g_tmp;
  char tn[32]; snprintf(tn, sizeof tn, "_t%d", tv);
  emit_ctype(c, avk, b); buf_printf(b, " %s = ", tn); emit_expr(c, arg, b);
  buf_printf(b, "; _t%d->iv_%s = ", tmp, iv_c(name));
  emit_text_conversion(c, arg, repr_rendered(c, avk, 0), repr_rendered(c, ivt, iv_h), CO_HOLD, tn, "an attribute writer", b);
  buf_printf(b, "; %s%s%s; })", mark ? mark : "", mark ? " " : "", tn);
  return;
}

/* An Integer or Float field with a nil bit (a writer called with nil, by
   name or through send): the store keeps the bit in step, and the
   assignment's value is the field read back with its bit: boxed, the oint,
   or the field for a plain consumer (a discarded value must not raise
   on the nil it stored). `mark` (or NULL) is the slot's assigned mark
   (ivar_set_mark), set after the store. Answers 0 for any other field. */
static int emit_attr_writer_nilbit(Compiler *c, int id, int cid, int iv, int tmp,
                                   const char *name, int arg, const char *mark, Buf *b) {
  if (iv < 0) return 0;
  TyKind t = c->classes[cid].ivar_types[iv];
  if (!oint_kind(t) || !ivar_has_nilbit(c, cid, iv)) return 0;
  char pfx[40]; snprintf(pfx, sizeof pfx, "_t%d->", tmp);
  buf_printf(b, "_t%d->iv_%s = ", tmp, iv_c(name));
  emit_ivar_value_nilbit(c, cid, iv, pfx, arg, b);
  char bt[320]; ivar_nilbit_test(c, cid, iv, pfx, bt, sizeof bt);
  char ov[700]; snprintf(ov, sizeof ov, "((%s) ? %s : %s(_t%d->iv_%s))", bt, oint_nil(t), oint_of(t), tmp, iv_c(name));
  buf_puts(b, "; ");
  if (mark) buf_printf(b, "%s ", mark);
  if (repr_of(c, id).kind == RK_BOXED) buf_printf(b, "%s(%s)", oint_box(t), ov);
  else if (repr_opt_producer(c, id)) buf_puts(b, ov);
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
/* The consumer flag of cm_ret_open for call id to s: the call's oint is
   taken, or the call's value is discarded (a statement `K.x = nil`), where
   the oint is left as it is: unwrapped, its nil raised TypeError */
static int cm_ret_wants_oint(Compiler *c, int id, const Scope *s) {
  return repr_opt_producer(c, id) || (method_ret_is_oint(s) && view_discarded(c, id));
}

/* One name of a root reopening for class k: into pub or priv when k's chain
   does not answer it, by the visibility the first root that holds it gives. */
static void object_reopen_responds_name(Compiler *c, int k, const char *nm, const char *bcls, Buf *pub, Buf *priv) {
  if (k >= 0 && (call_answers(c, -1, k, nm, 0, NULL) || cplan_undefined(c, k, 0, nm))) return;
  /* (with bcls, the list of a guard class's value: the guarded names it is one of the receivers of) */
  if (bcls && !root_guard_marked(c, nm)) return;
  int vis = root_reopen_method_vis(c, -1, k, nm, bcls);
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
typedef struct { Compiler *c; int k; const char *bcls; Buf *pub, *priv; ReflNames *seen; } ObjReopen;
static void object_reopen_name(void *ud, const char *name) {
  const ObjReopen *o = ud;
  if (refl_note(o->seen, name, 0)) object_reopen_responds_name(o->c, o->k, name, o->bcls, o->pub, o->priv);
}
static void emit_object_reopen_responds(Compiler *c, int k, const char *bcls, Buf *pub, Buf *priv) {
  static const int roots[] = { CORE_OBJECT, CORE_KERNEL, CORE_BASIC_OBJECT, -1 };
  ReflNames seen;
  memset(&seen, 0, sizeof seen);
  ObjReopen o = { c, k, bcls, pub, priv, &seen };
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
  /* (a def only a method body no call reaches makes, `def setup = String.class_eval { def shout ... }`: no object
     has it, as a literal respond_to? answers) */
  if (cplan_method_never_defined(r->c, name)) return;
  emit_responds_name(r->c, r->k, name, r->pb, r->vb);
}
static void rtr_lists_build(Compiler *c, int k, Buf *pb, Buf *vb) {
  if (k < 0) { emit_object_reopen_responds(c, -1, NULL, pb, vb); return; }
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
  emit_object_reopen_responds(c, k, NULL, pb, vb);
  /* a name every object answers that the class makes private or protected with no def of its own: only the
     include_all answers it (the builtin surface is not asked, _h) */
  /* ...and a builtin method a reopening of its builtin class makes private or protected with no def of its own
     (`class Integer; private :to_s; end`): its value answers it to include_all alone (the builtin surface below is
     not asked, _h); an Object method is the loop's below. A program class below a builtin (`class PNE < NameError;
     private :name; end`) is asked as well */
  if (c->classes[k].is_builtin_const || refl_builtin_root(c, k)) {
    int ns = 0;
    const ElabSurface *sv = elab_class_surface(c, k, 0, &ns);
    for (int i = 0; i < ns; i++) {
      int vat = -1;
      if (sv[i].vis < 0 || sv[i].vis == SP_VIS_PUBLIC || sv[i].undef || is_object_method_name(sv[i].name)) continue;
      if (call_target(c, -1, k, sv[i].name, CT_METHODS, NULL) < 0 &&
          cplan_method_vis(c, -1, k, sv[i].name, 0, &vat) != SP_VIS_PUBLIC && vat >= 0) {
        buf_puts(vb, "\""); emit_c_escaped(vb, sv[i].name); buf_puts(vb, "\", ");
      }
    }
  }
  for (int u = 0; respond_universal[u]; u++) {
    int vat = -1;
    if ((c->classes[k].instantiated || c->classes[k].is_builtin_const) && !cplan_undefined(c, k, 0, respond_universal[u]) &&
        call_target(c, -1, k, respond_universal[u], CT_METHODS, NULL) < 0 &&
        cplan_method_vis(c, -1, k, respond_universal[u], 0, &vat) != SP_VIS_PUBLIC && vat >= 0) {
      buf_puts(vb, "\""); emit_c_escaped(vb, respond_universal[u]); buf_puts(vb, "\", ");
    }
  }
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
  if (n) e->undef_priv = sp_xcalloc((size_t)n, sizeof *e->undef_priv);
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
  if (n) e->held_priv = sp_xcalloc((size_t)n, sizeof *e->held_priv);
  for (int u = 0; u < n; u++)
    if (root_reopen_holds(c, op[u])) e->held_priv[e->nheld_priv++] = op[u];
  e->held_built = 1;
  return e;
}
/* The names a respond_to? at call id leaves out of the lists a run-time name tests (the shared lists hold every
   def of the program): a top-level def, or a method of an Object or Kernel reopening no class of the program
   defines itself, that the record proves has not run where the call runs, and no builtin answers (it would still).
   Only names with versions are asked. NULL, with *n 0, when none: the shared lists stand. */
/* ...and those it leaves out while their cells say the top-level def has not run (cplan_respond_runtime_main_cells):
   `(!strcmp(q, "m") && !(cells)) || ` for each, into b; 0 for none */
static int rtr_omitted_cells(Compiler *c, int id, const char *q, Buf *b) {
  int nc = 0, any = 0;
  const CplanOmitCand *cand = cplan_omit_candidates(c, &nc);
  for (int i = 0; i < nc; i++) {
    CplanCells cs;
    if (cand[i].root >= 0 || name_is_synth_method(c, cand[i].name) ||
        !cplan_respond_runtime_main_cells(c, id, cand[i].name, &cs) || !emit_cells_answer(c, &cs, NULL)) continue;
    buf_printf(b, "(!strcmp(%s, \"", q);
    emit_c_escaped(b, cand[i].name);
    buf_puts(b, "\") && !");
    emit_cells_answer(c, &cs, b);
    buf_puts(b, ") || ");
    any = 1;
  }
  return any;
}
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
    /* (a name of the compiler's own, which no list holds: name_is_synth_method) */
    if (name_is_synth_method(c, cand[i].name) || !cplan_omit_absent(c, id, &cand[i])) continue;
    if (*n == cap) v = sp_xrealloc(v, sizeof *v * (size_t)(cap = cap ? cap * 2 : 8));
    v[(*n)++] = sp_xstrdup(cand[i].name);
  }
  return v;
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
   literal respond_to? of it there answers, ahead of the lists below, which hold every def of the program: Object's
   as `(name == _q && no class ahead of Object has it) ? answer : `, every other class's in its case of one switch
   over the value's class (arms), `if (name == _q) _c = answer;`, so a run asks the names of its class alone */
typedef struct { Buf *b; int tmp, ia; Buf *arms; } RespondCells;   /* ia: its include_all, 0 absent or false, 1 true, 2 the run's; arms: one Buf per class */
/* The class values whose singleton undefines one of Object's private methods, which respond_to?(name, true) on
   any other class value answers: ` && !(<class value k> && name == "puts")` per such class and name, into b. Only a
   name some class side records a history of is asked (elab_history_classes; -1, a mixin on a singleton, asks all) */
static void emit_cside_private_undefs(Compiler *c, int tv, Buf *b) {
  const char *const *priv = object_private_method_names();
  char tvn[24], key[64];
  snprintf(tvn, sizeof tvn, "_t%d", tv);
  const char *kx = class_value_key(c, -1, tvn, key, sizeof key);
  for (int u = 0; priv[u]; u++) {
    if (elab_history_classes(c, priv[u], 1, NULL, 0) == 0) continue;
    for (int k = 0; k < c->nclasses; k++) {
      if (!cplan_cside_undef_recorded(c, k, priv[u])) continue;
      buf_printf(b, " && !(_t%d.tag == SP_TAG_CLASS && %s == %d && !strcmp(_n%d, \"", tv, kx, k, tv);
      emit_c_escaped(b, priv[u]);
      buf_puts(b, "\"))");
    }
  }
}
/* the switch the arms make, `(_c = ({ ...switch... })) >= 0 ? _c : `, into b; nothing where no class has one. key:
   the switch's (the poly key _k; for the class side's arms, the class value's, under `_t.tag == SP_TAG_CLASS`) */
static int emit_respond_arm_switch(Compiler *c, const RespondCells *g, const char *key, Buf *b) {
  int any = 0;
  for (int k = 0; k < c->nclasses && !any; k++) any = g->arms[k].len > 0;
  if (!any) return 0;
  Buf sw = {0};
  if (key) buf_printf(&sw, "switch (%s) {", key);
  else buf_printf(&sw, "switch (_k%d) {", g->tmp);
  for (int k = 0; k < c->nclasses; k++)
    if (g->arms[k].len) buf_printf(&sw, " case %d: %s break;", k, g->arms[k].p);
  buf_puts(&sw, " }");
  static const PdParam ps[] = { { "sp_int", "_k" }, { "const char *", "_q" }, { "sp_bool", "_a" }, { "sp_RbVal", "_t" } };
  if (key) buf_printf(b, "(_t%d.tag == SP_TAG_CLASS && (_c%d = ({ ", g->tmp, g->tmp);
  else buf_printf(b, "((_c%d = ({ ", g->tmp);
  pd_emit_shared(c, "respond_to?", "int", "_w", "-1", ps, 4, g->tmp, &sw, b);
  buf_printf(b, " _w%d; })) >= 0) ? _c%d : ", g->tmp, g->tmp);
  free(sw.p);
  return 1;
}
/* ...a class method of a class value's class whose versions the cells answer (cplan_respond_runtime_cside_cells):
   its case of a switch over the class value's key, as the instance side's arms are; what a builtin's class method
   or Class's private one answers where no version is live is the else */
static void cside_arm_answer(Compiler *c, const CplanPresArm *a, Buf *o) {
  if (a->ans == PRA_CELLS) emit_class_cells_answer(c, &a->cells, a->cells.els, o);
  else buf_puts(o, a->ans == PRA_YES ? "1" : "0");
}
static void emit_respond_cside_cells(Compiler *c, int id, const char *name, int cls, void *ud) {
  RespondCells *g = ud;
  CplanPresArm pub, all;
  if ((g->ia != 1 && !cplan_respond_runtime_cside_arm(c, id, cls, name, 0, &pub)) ||
      (g->ia != 0 && !cplan_respond_runtime_cside_arm(c, id, cls, name, 1, &all))) return;
  Buf *o = &g->arms[cls];
  buf_printf(o, " %sif (!strcmp(_q%d, \"", o->len ? "else " : "", g->tmp);
  emit_c_escaped(o, name);
  buf_printf(o, "\")) _w%d = ", g->tmp);
  if (g->ia == 2) buf_printf(o, "(_a%d ? ", g->tmp);
  if (g->ia != 0) cside_arm_answer(c, &all, o);
  if (g->ia == 2) buf_puts(o, " : ");
  if (g->ia != 1) cside_arm_answer(c, &pub, o);
  if (g->ia == 2) buf_puts(o, ")");
  buf_puts(o, ";");
}
static void emit_respond_cells(Compiler *c, int id, const char *name, int cls, void *ud) {
  RespondCells *g = ud;
  CplanCells pub, all;
  if ((g->ia != 1 && (!cplan_respond_runtime_cells(c, id, cls, name, 0, &pub) || !emit_cells_answer(c, &pub, NULL))) ||
      (g->ia != 0 && (!cplan_respond_runtime_cells(c, id, cls, name, 1, &all) || !emit_cells_answer(c, &all, NULL)))) return;
  /* (Object's method: every value's whose class has none of the name ahead of Object's, a program class's none of its
     own, and a builtin's none: `puts` of an IO, which a run-time test of the value tells) */
  int root = cls == comp_core_class(c, CORE_OBJECT);
  if (root) {
    buf_printf(g->b, "(!strcmp(_q%d, \"", g->tmp);
    emit_c_escaped(g->b, name);
    buf_puts(g->b, "\")");
    for (int k = 0; k < c->nclasses; k++)
      if (k != cls && cplan_class_answers_ahead_of_object(c, id, k, name)) buf_printf(g->b, " && _k%d != %d", g->tmp, k);
    if (core_method_name_any(name)) buf_printf(g->b, " && !sp_poly_responds_builtin(_t%d, _q%d)", g->tmp, g->tmp);
    buf_puts(g->b, ") ? ");
  }
  Buf *o = root ? g->b : &g->arms[cls];
  if (o != g->b) {
    buf_printf(o, " %sif (!strcmp(_q%d, \"", o->len ? "else " : "", g->tmp);
    emit_c_escaped(o, name);
    buf_puts(o, "\")) _w");
    buf_printf(o, "%d = ", g->tmp);
  }
  if (g->ia == 2) buf_printf(o, "(_a%d ? ", g->tmp);
  if (g->ia != 0) emit_cells_answer(c, &all, o);
  if (g->ia == 2) buf_puts(o, " : ");
  if (g->ia != 1) emit_cells_answer(c, &pub, o);
  if (g->ia == 2) buf_puts(o, ")");
  buf_puts(o, o == g->b ? " : " : ";");
}
/* respond_to? asked at run time, by the name's string: each class's own
   methods by the value's class, then what every object has. */
/* The names every object answers that class k undefines with no def of its own, as the list a run-time respond_to?
   tests (`"a", "b", `); an empty Buf where none. */
static void rtr_undef_universal(Compiler *c, int k, Buf *out) {
  if (!c->classes[k].instantiated) return;
  for (int u = 0; respond_universal[u]; u++)
    if (cplan_undefined(c, k, 0, respond_universal[u]) && call_target(c, -1, k, respond_universal[u], CT_METHODS, NULL) < 0) {
      buf_puts(out, "\""); emit_c_escaped(out, respond_universal[u]); buf_puts(out, "\", ");
    }
}
/* The arms of respond_to? with a name read at run time, by the value's class (_k): each class's names as one list,
   by a switch over the class (an || chain of every name nests as deep as it is long, which overflows clang's stack
   at a few thousand). Sets _r, and _h for a name a class hides; tv numbers the variables. */
static void emit_rtr_switch(Compiler *c, int tv, Buf *b) {
  buf_printf(b, "switch (_k%d) {", tv);
  for (int k = 0; k < c->nclasses; k++) {
    if (comp_class_is_module(c, &c->classes[k])) continue;
    const CplanRtrLists *rl = rtr_lists(c, k);
    const char *pub = rl->pub, *priv = rl->priv;
    Buf und; memset(&und, 0, sizeof und);
    rtr_undef_universal(c, k, &und);
    /* a class with no names answers none (its undef took them): the
       default arm below is a builtin value's */
    if (!pub && !priv) {
      buf_printf(b, " case %d:", k);
      if (und.len) buf_printf(b, " _h%d = sp_str_in_list(_n%d, (const char *const[]){%sNULL});", tv, tv, und.p);
      buf_puts(b, " break;");
    }
    if (pub || priv) {
      buf_printf(b, " case %d:", k);
      if (und.len) buf_printf(b, " _h%d = sp_str_in_list(_n%d, (const char *const[]){%sNULL});", tv, tv, und.p);
      buf_printf(b, " _r%d = ", tv);
      if (pub) buf_printf(b, "sp_str_in_list(_n%d, (const char *const[]){%sNULL}) || ", tv, pub);
      if (priv) buf_printf(b, "(_a%d && sp_str_in_list(_n%d, (const char *const[]){%sNULL})) || ", tv, tv, priv);
      buf_puts(b, "0;");
      if (priv && und.len) buf_printf(b, " _h%d = _h%d || (!_a%d && sp_str_in_list(_n%d, (const char *const[]){%sNULL}));", tv, tv, tv, tv, priv);
      else if (priv) buf_printf(b, " _h%d = !_a%d && sp_str_in_list(_n%d, (const char *const[]){%sNULL});", tv, tv, tv, priv);
      buf_puts(b, " break;");
    }
    free(und.p);
  }
  /* a builtin value, or an object of a class with no names of its own,
     answers the Object reopening's methods */
  {
    const CplanRtrLists *rl = rtr_lists(c, -1);
    const char *pub = rl->pub, *priv = rl->priv;
    /* (a name Object's own table makes private, `class Object; private :methods; end`, is hidden from a builtin
       value too, unless a builtin class below Object answers one of its own) */
    Buf hid = {0};
    int ok = comp_core_class(c, CORE_OBJECT);
    const char *op = ok >= 0 ? rtr_lists(c, ok)->priv : NULL;
    for (const char *p = op; p && (p = strchr(p, '"')); ) {
      const char *e = strchr(p + 1, '"');
      if (!e) break;
      char nm[256];
      size_t n = (size_t)(e - p - 1);
      if (n < sizeof nm && !memchr(p + 1, '\\', n)) {
        memcpy(nm, p + 1, n); nm[n] = 0;
        if (!builtin_name_below_object(nm)) buf_printf(&hid, "\"%s\", ", nm);
      }
      p = e + 1;
    }
    if (pub || priv || hid.len) {
      buf_printf(b, " default: _r%d = ", tv);
      if (pub) buf_printf(b, "sp_str_in_list(_n%d, (const char *const[]){%sNULL}) || ", tv, pub);
      if (priv) buf_printf(b, "(_a%d && sp_str_in_list(_n%d, (const char *const[]){%sNULL})) || ", tv, tv, priv);
      buf_puts(b, "0;");
      if (hid.len) buf_printf(b, " _h%d = _h%d || (!_a%d && sp_str_in_list(_n%d, (const char *const[]){%sNULL}));", tv, tv, tv, tv, hid.p);
      buf_puts(b, " break;");
    }
    free(hid.p);
  }
  buf_puts(b, " }");
}
/* ...made once (pd_helper) as a function of the key, the name and include_all: inline at each call it was a
   switch over every class, a large program's largest functions and their frames */
static void rtr_switch_make(Compiler *c, void *ud, const char *fname, Buf *proto, Buf *def) {
  (void)ud;
  buf_printf(proto, "static SP_UNUSED SP_NOINLINE sp_bool sp_pd_%s(sp_int _k0, const char *_n0, sp_bool _a0, sp_bool *_hp0);\n", fname);
  buf_printf(def, "/* respond_to? of a name read at run time, by class */\nstatic sp_bool sp_pd_%s(sp_int _k0, const char *_n0, sp_bool _a0, sp_bool *_hp0) {\n  sp_bool _r0 = 0, _h0 = *_hp0; (void)_a0; (void)_n0;\n  ", fname);
  emit_rtr_switch(c, 0, def);
  buf_puts(def, "\n  *_hp0 = _h0;\n  return _r0;\n}\n");
}
static void emit_respond_to_runtime_name(Compiler *c, int id, Buf *b, int recv, int argc, const int *argv,
                                         const char *literal) {
  const NodeTable *nt = c->nt;
  int tv = ++g_tmp;
  Buf guarded = {0};
  if (c->n_prepend_cells) {
    TyKind rt = repr_as_ty(c, recv);
    for (int k = 0; k < c->nclasses; k++) {
      if (!cplan_respond_to_guard_class(c, rt, k)) continue;
      RespondGuard guard = { c, &guarded, k, tv, literal != NULL };
      if (literal) emit_respond_guard(&guard, literal);
      else cplan_chain_names(c, k, emit_respond_guard, &guard);
    }
  }
  /* (the plan answers for each class and name whether the reader reads its cells: cplan_respond_runtime_each) */
  int arm_switch = 0;
  if (!literal) {
    NodeKind iak = argc >= 2 ? nt_kind(nt, argv[1]) : NK_FalseNode;
    RespondCells cells = { &guarded, tv, iak == NK_TrueNode ? 1 : iak == NK_FalseNode || iak == NK_NilNode ? 0 : 2,
                           sp_xcalloc((size_t)(c->nclasses > 0 ? c->nclasses : 1), sizeof(Buf)) };
    cplan_respond_runtime_each(c, id, emit_respond_cells, &cells);
    arm_switch = emit_respond_arm_switch(c, &cells, NULL, &guarded);
    for (int k = 0; k < c->nclasses; k++) { free(cells.arms[k].p); cells.arms[k] = (Buf){0}; }
    /* (a class value's class methods, by the class value's key) */
    cplan_respond_runtime_cside_each(c, id, emit_respond_cside_cells, &cells);
    char tvn[24], key[64];
    snprintf(tvn, sizeof tvn, "_t%d", tv);
    arm_switch |= emit_respond_arm_switch(c, &cells, class_value_key(c, -1, tvn, key, sizeof key), &guarded);
    for (int k = 0; k < c->nclasses; k++) free(cells.arms[k].p);
    free(cells.arms);
  }
  /* boxed when the call is typed so (an IO's is, see the fold above) */
  int boxed = repr_of(c, id).kind == RK_BOXED;
  if (boxed) buf_puts(b, "sp_box_bool(");
  buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_boxed(c, recv, b);
  int nom = 0;
  char **om = rtr_omitted(c, id, &nom);
  Buf omc = {0};
  char qv[24];
  snprintf(qv, sizeof qv, "_q%d", tv);
  int nomc = rtr_omitted_cells(c, id, qv, &omc);
  if (nomc && !nom) {   /* (only the cells' omissions: an empty static list) */
    om = sp_xrealloc(om, sizeof *om);
    om[0] = sp_xstrdup("");
    nom = 1;
  }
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
    buf_puts(b, guarded.p ? "(" : "); (");
    if (omc.p) buf_puts(b, omc.p);
    free(omc.p);
    buf_printf(b, "sp_str_in_list(_q%d, (const char *const[]){", tv);
    for (int i = 0; i < nom; i++) { buf_puts(b, "\""); emit_c_escaped(b, om[i]); buf_puts(b, "\", "); }
    buf_printf(b, guarded.p ? "NULL})) ? sp_str_empty : _q%d" : "NULL})) ? sp_str_empty : _q%d; })", tv);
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
  /* ...and an Object.new, boxed under SP_BUILTIN_OBJECT, by the reopened Object's class, whose names it answers */
  { int oc = comp_core_class(c, CORE_OBJECT);
    if (oc >= 0) buf_printf(b, "if (_k%d == SP_BUILTIN_OBJECT) _k%d = %d; ", tv, tv, oc); }
  /* ...and an object given a singleton method, by the class it has now: the def sets the object's own class id where it
     runs, and the box may be older, or be made of the class the variable's type names, ahead of the def */
  { int any = 0;
    for (int k = 0; k < c->nclasses; k++) {
      int of = c->classes[k].is_singleton_of - 1;
      if (of < 0 || c->classes[k].ary_root > 0 || class_is_exc_subclass(c, k) || comp_class_is_module(c, &c->classes[of])) continue;
      if (!any++) buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.v.p && (0", tv, tv);
      buf_printf(b, " || _k%d == %d || _k%d == %d", tv, k, tv, of);
    }
    if (any) buf_printf(b, ")) _k%d = sp_obj_cls_id_of(_t%d.v.p); ", tv, tv); }
  /* ...and a rescued exception, boxed under SP_BUILTIN_EXCEPTION, is keyed by
     its class of the program (sp_user_exc_class), whose names it answers */
  { int nxs = 0;
    if (g_cgp.needs_class_machinery && comp_exc_subclasses(c, &nxs) && nxs > 0)
      buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_EXCEPTION && _t%d.v.p) {"
                    " sp_Class _u%d = sp_user_exc_class(sp_exc_class_name((sp_Exception *)_t%d.v.p));"
                    " if (_u%d.cls_id >= 0) _k%d = _u%d.cls_id; } ", tv, tv, tv, tv, tv, tv, tv, tv); }
  /* a name that is a private method of the value's class (a private to_s):
     _h is set, and sp_poly_responds_builtin below is not called for it */
  int hides = 0;
  for (int k = 0; k < c->nclasses && !hides; k++)
    if (!comp_class_is_module(c, &c->classes[k])) {
      Buf uh; memset(&uh, 0, sizeof uh);
      rtr_undef_universal(c, k, &uh);
      if (rtr_lists(c, k)->priv || uh.len) hides = 1;
      free(uh.p);
    }
  if (hides) buf_printf(b, "sp_bool _h%d = 0; ", tv);
  if (arm_switch) buf_printf(b, "int _c%d; ", tv);
  /* a builtin's method that an undef or a remove_method took from the class the program opened, before the
     call: ahead of the table, which lists a def that stood in the builtin's place wherever the call is */
  const char *un;
  for (int v = 0; (un = elab_gone_name(c, v)); v++) {


    for (int k = 0; k < c->nclasses; k++) {
      const ClassInfo *ki = &c->classes[k];
      if (!ki->name || !class_is_builtin_reopen(c, k) || comp_class_is_module(c, ki)) continue;
      if (!cplan_undef_proved(c, id, k, un) && !cplan_builtin_removed(c, id, k, un)) continue;
      buf_printf(b, "(!strcmp(_n%d, \"", tv);
      emit_c_escaped(b, un);
      buf_printf(b, "\") && !strcmp(sp_poly_class_name(_t%d), \"%s\")) ? 0 : ", tv, ki->name);
    }
  }
  /* a later def of an object that has one already, which its class id does not tell: the table lists the name from the
     first def on */
  for (int k = 0; !literal && k < c->nclasses; k++) {
    int of = c->classes[k].is_singleton_of - 1;
    if (of < 0 || c->classes[k].ary_root > 0 || !sg_def_bits(c, k)) continue;
    ANameHash seen = {0};
    for (int q = k; q >= 0 && c->classes[q].is_singleton_of; q = c->classes[q].parent)
      for (int si = 1; si < c->nscopes; si++) {
        const Scope *o = &c->scopes[si];
        if (o->class_id != q || o->is_cmethod || !o->name || anh_has(&seen, o->name)) continue;
        anh_add(&seen, o->name);
        if (cplan_respond_to_exact_class(c, of, o->name, 1, 1, id) == 1) continue;
        char obj[24];
        snprintf(obj, sizeof obj, "_t%d.v.p", tv);
        Buf run = {0};
        if (emit_sg_name_run(c, k, o->name, obj, &run)) {
          buf_printf(b, "(_k%d == %d && !strcmp(_n%d, \"", tv, k, tv);
          emit_c_escaped(b, o->name);
          buf_printf(b, "\") && !%s) ? 0 : ", run.p);
        }
        free(run.p);
      }
    anh_free(&seen);
  }
  /* The static table stores C names. An embedded NUL must not match
     a prefix here. The hook still receives the complete Symbol. */
  if (!literal) buf_printf(b, "!memchr(_n%d, 0, sp_str_byte_len(_n%d)) && (", tv, tv);
  if (guarded.p) {
    buf_puts(b, guarded.p);
    free(guarded.p);
  }
  {
    const char *fn = pd_helper(c, "rtrsw", rtr_switch_make, NULL);
    if (hides) buf_printf(b, "(((sp_pd_%s(_k%d, _n%d, _a%d, &_h%d)) || ", fn, tv, tv, tv, tv);
    else buf_printf(b, "(((sp_pd_%s(_k%d, _n%d, _a%d, &(sp_bool){0})) || ", fn, tv, tv, tv);
  }
  /* a value of a guard class (Rational, Date, ...) answers the names its reopenings gave Object, which the
     default arm leaves out (root_guard_admits): tested by the value's class name */
  {
    static const char *const G[] = { "Regexp", "Proc", "Date", "DateTime", "Rational", "Complex", NULL };
    for (int g = 0; G[g]; g++) {
      Buf gp, gv;
      memset(&gp, 0, sizeof gp); memset(&gv, 0, sizeof gv);
      emit_object_reopen_responds(c, -1, G[g], &gp, &gv);
      if (gp.len || gv.len) {
        buf_printf(b, "(sp_str_in_list(sp_poly_class_name(_t%d), (const char *const[]){\"%s\", NULL}) && (", tv, G[g]);
        if (gp.len) buf_printf(b, "sp_str_in_list(_n%d, (const char *const[]){%sNULL}) || ", tv, gp.p);
        if (gv.len) buf_printf(b, "(_a%d && sp_str_in_list(_n%d, (const char *const[]){%sNULL})) || ", tv, tv, gv.p);
        buf_puts(b, "0)) || ");
      }
      free(gp.p); free(gv.p);
    }
  }
  /* to include_all, Object's private methods (exit, puts) too, but not on
     a BasicObject one, one whose class undefines the name, or a class value
     whose singleton undefines it; a name an Object reopening defines or
     undefines is left to the arms above */
  const char *const *priv = object_private_method_names();
  buf_printf(b, "0)) || (_a%d && (!strcmp(_n%d, \"initialize\") || (sp_str_in_list(_n%d, (const char *const[]){", tv, tv, tv);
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
  emit_cside_private_undefs(c, tv, b);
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
  buf_puts(b, "))");
  /* main answers its singleton methods, `def self.m` at the top level */
  {
    int any = 0;
    for (int s = 0; s < c->nscopes; s++) {
      const Scope *ts = &c->scopes[s];
      if (!(ts->name && ts->def_node >= 0 && ts->class_id < 0 && ts->is_cmethod && !ts->is_proc_form &&
            !name_is_synth_method(c, ts->name) && !comp_scope_is_private_helper(c, s))) continue;
      if (!any++) buf_printf(b, " || (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_OBJECT && _t%d.v.p && _t%d.v.p == sp_main_obj"
                                " && sp_str_in_list(_n%d, (const char *const[]){", tv, tv, tv, tv, tv);
      buf_puts(b, "\"");
      emit_c_escaped(b, ts->name);
      buf_puts(b, "\", ");
    }
    if (any) buf_puts(b, "NULL}))");
  }
  buf_puts(b, " || (");
  char all[32], fallback[96];
  snprintf(all, sizeof all, "_a%d", tv);
  if (hides) snprintf(fallback, sizeof fallback, "!_h%d && sp_poly_responds_builtin(_t%d, _n%d)", tv, tv, tv);
  else snprintf(fallback, sizeof fallback, "sp_poly_responds_builtin(_t%d, _n%d)", tv, tv);
  /* a reopened builtin's class method the program made private or protected (`private_class_method :cbrt` in
     a `module Math`): the builtin's own answer for the class value is the include_all one */
  for (int k = 0; k < c->nclasses; k++) {
    const ClassInfo *ki = &c->classes[k];
    if (!ki->is_builtin_const) continue;
    for (int v = 0; v < ki->ncm_vis; v++) {
      if (ki->cm_vis_kinds[v] == SP_VIS_PUBLIC) continue;
      buf_printf(b, "(!_a%d && _t%d.tag == SP_TAG_CLASS && _t%d.cls_id == %d && !strcmp(_n%d, \"", tv, tv, tv, k, tv);
      emit_c_escaped(b, ki->cm_vis_names[v]);
      buf_puts(b, "\")) ? 0 : ");
    }
  }
  /* Ask the same selector as a literal query when the name matches. */
  SpNameList names = {0};
  cplan_io_names(c, &names);
  for (int i = 0; i < names.n; i++) {
    const char *name = names.v[i];
    CplanIOArms io = cplan_io_arms(c, id, name, IO_RESPONDS);
    if (!io.npick) continue;
    buf_printf(b, "!strcmp(_n%d, \"", tv);
    emit_c_escaped(b, name);
    buf_puts(b, "\") ? ");
    emit_io_responds(c, tv, &io, all, fallback, b);
    buf_puts(b, " : ");
    free(io.arm);
  }
  sp_namelist_free(&names);
  buf_printf(b, "%s)", fallback);
  class_value_responds_runtime(tv, b);
  if (!literal) buf_puts(b, ")");
  buf_puts(b, "; })");
  if (boxed) buf_puts(b, ")");
}
/* Hold receiver and name as Ruby values until all operands have run.
   The flag can mutate a String or raise before its implicit conversion.
   Only expanded calls need an argument array. */
static int emit_method_query_operands(Compiler *c, Buf *b, int recv, const char *self_cls, const char *name,
                                      int argc, const int *argv) {
  const NodeTable *nt = c->nt;
  int t = ++g_tmp, r = ++g_tmp, f = ++g_tmp;
  if (recv >= 0) emit_root_boxed_node(c, recv, r, " ", b);
  else buf_printf(b, "sp_Class _c%d = %s; ", t, self_cls);
  int gather = argc > 2 || nt_argv_has_splat(nt, argv, argc) || nt_argv_kwh(nt, argv, argc) >= 0;
  if (gather) {
    emit_gather_call_args(c, argv, argc, t, b);
  } else {
    CgPre pre = cg_pre_enter(b, 0);
    for (int i = 0; i < argc; i++) {
      Buf held = {0};
      emit_root_boxed_node(c, argv[i], i ? f : t, " ", &held);
      buf_puts(b, held.p);
      free(held.p);
    }
    cg_pre_leave(pre);
    if (argc == 2) buf_printf(b, "int _md_inherit = sp_poly_truthy(_t%d); ", f);
    else buf_puts(b, "int _md_inherit = 1; ");
  }
  if (recv >= 0) {
    buf_printf(b, "if (_t%d.tag != SP_TAG_CLASS) sp_raise_nomethod(sp_nomethod_msg_args(\"%s\", _t%d, ", r, c_lit_text(name), r);
    if (gather) buf_printf(b, "_t%d->len, _t%d->data", t, t);
    else {
      buf_printf(b, "%d, (sp_RbVal[]){_t%d", argc, t);
      if (argc == 2) buf_printf(b, ", _t%d", f);
      buf_puts(b, "}");
    }
    buf_printf(b, ")); sp_Class _c%d = sp_unbox_class(_t%d); ", t, r);
  }
  if (gather)
    buf_printf(b, "sp_arity_check(_t%d->len, 1, 2, NULL); int _md_inherit = _t%d->len == 1 || "
                  "sp_poly_truthy(_t%d->data[1]); ", t, t, t);
  buf_printf(b, "const char *_md_name = sp_poly_to_name(_t%d%s); SP_GC_ROOT_STR(_md_name); ",
             t, gather ? "->data[0]" : "");
  return t;
}

/* A method_defined? whose name and class are both literals (`String.
   method_defined?(:upcase)`): answered at compile time for a class of the
   program and refused for any other, never through the run-time table
   (emit_refl_method_defined), which is written only when some call needs it. */
static int refl_md_literal_call(const NodeTable *nt, int recv, int arg) {
  return nt_is_const_ref_kind(nt_kind(nt, recv)) && vis_arg_name(nt, arg) != NULL;
}

/* Whether RECV is an object of a class whose chain defines NAME itself: its
   const_get is that method, not Module's. */
static int obj_defines_own(Compiler *c, int id, int recv, const char *name) {
  TyKind t = repr_as_ty(c, recv);
  /* a boxed receiver that may be an instance of a class defining the name
     takes the dispatch, whose builtin arm (a class value's) re-enters here */
  if ((ty_is_untyped(t)) && !g_arm.builtin_arm && an_user_defines_method(c, name)) return 1;
  return ty_is_object(t) && cplan_has_method(c, id, ty_object_class(t), name, 0);
}

/* The builtin classes whose values reach `qm` through the program's
   reopening k of a builtin module or class (Comparable, Numeric,
   Enumerable) into `out` (NULL-ended, at most 8): those for which k is
   the first of the value's class, Numeric and the module that defines
   or undefines qm. 0 when k is no such reopening. */
static int builtin_ancestor_holders(Compiler *c, int k, const char *qm, const char **out) {
  static const struct { const char *cls, *mid, *mod; } rows[] = {
    { "Integer", "Numeric", "Comparable" }, { "Float", "Numeric", "Comparable" },
    { "Rational", "Numeric", "Comparable" }, { "Complex", "Numeric", "Comparable" },
    { "String", NULL, "Comparable" }, { "Symbol", NULL, "Comparable" }, { "Time", NULL, "Comparable" },
    { "Array", NULL, "Enumerable" }, { "Hash", NULL, "Enumerable" }, { "Range", NULL, "Enumerable" },
    { "Set", NULL, "Enumerable" }, { "Enumerator", NULL, "Enumerable" },
    { "Enumerator::Chain", "Enumerator", "Enumerable" }, { "Enumerator::Product", "Enumerator", "Enumerable" },
    { "Enumerator::ArithmeticSequence", "Enumerator", "Enumerable" } };
  const char *kn = c->classes[k].name;
  int n = 0;
  if (!kn || !c->classes[k].is_builtin_const || c->classes[k].enclosing_class >= 0) return 0;
  if (!sp_streq(kn, "Comparable") && !sp_streq(kn, "Numeric") && !sp_streq(kn, "Enumerable")) return 0;
  const char *wbase = setter_base(qm);
  int is_wr = wbase != NULL;
  for (unsigned r = 0; r < sizeof rows / sizeof *rows; r++) {
    const char *chain[3] = { rows[r].cls, rows[r].mid, rows[r].mod };
    /* (a builtin method of the class or a builtin ancestor answers first,
       as does an undef in the class: Rational#numerator, Complex#round) */
    if (core_method_vis(rows[r].cls, qm, 1, NULL) > 0 || core_method_undefined(rows[r].cls, qm)) continue;
    for (int i = 0; i < 3; i++) {
      if (!chain[i]) continue;
      int a = comp_builtin_class_named(c, chain[i]);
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
  const char *wbase = NULL;
  int is_wr = (wbase = setter_base(qm)) != NULL;
  for (int i = 0; roots[i] >= 0; i++) {
    int k = comp_core_class(c, roots[i]);
    /* (-1: an undef on Object hides the lower roots' method) */
    if (k >= 0 && roots[i] == CORE_OBJECT && cplan_undefined(c, k, 0, qm)) return -1;
    /* (a universal name `class Object` makes private or protected with no def of its own) */
    if (k >= 0 && object_public_method_name(qm) && call_target(c, -1, k, qm, CT_OWN, NULL) < 0) {
      int rat = -1, rv = cplan_method_vis(c, -1, k, qm, 0, &rat);
      if (rv != SP_VIS_PUBLIC && rat >= 0) return rv;
    }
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
/* Is qm a name only the program's Object, Kernel or BasicObject defines,
   with no class or module of its own defining or undefining it and no
   respond_to_missing? anywhere? Then a builtin value's answer to each flag
   is Object's visibility, which cplan_respond_to_static reads. Not when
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
    int ac; const int *av = nt_call_args(nt, ids[i], &ac);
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
/* Use the planned nil answer, including private builtins. */
static void emit_nil_side_answer(int answer, int ia, Buf *b) {
  if (answer == 2) buf_printf(b, "_ia%d", ia);
  else buf_printf(b, "%d", answer);
}
/* Builtin presence can depend on live method versions, include_all
   or both. Bind the receiver before the flag and read the cells after
   both. A nullable slot holding nil has its own answer. */
static int emit_respond_to_builtin(Compiler *c, int id, int recv, TyKind rt, const char *qm,
                                   int argc, const int *argv, int split_flag, Buf *b) {
  if (recv < 0 || argc > 2) return 0;
  int cls = cplan_builtin_presence_class(c, rt, qm);
  CplanCells cs[2];
  int cells = cls >= 0 ? cplan_builtin_respond_cells(c, id, cls, qm, cs) : 0;
  int an[2];
  if (!cells) {
    if (argc != 2 || nt_kind(c->nt, argv[1]) == NK_TrueNode || nt_kind(c->nt, argv[1]) == NK_FalseNode ||
        ty_is_object(rt) || rt == TY_CLASS || rt == TY_POLY || rt == TY_UNKNOWN || rt == TY_VOID ||
        (!split_flag && !flag_split_root_only(c, qm))) return 0;
    for (int ia = 0; ia < 2; ia++) {
      CplanRespondTo rto = cplan_respond_to_static(c, id, recv, rt, qm, argc, argv, ia);
      /* A nullable pointer has a separate nil arm below. */
      if (rto.ans < 0 || rto.by_cls >= 0 || rto.exc) return 0;
      an[ia] = rto.ans;
    }
  }
  int scalar = repr_has_nil_sentinel(c, recv, rt), ptr = 0;
  if (!scalar) {
    Repr rr = repr_of(c, recv);
    /* (a pointer whose NULL is its nil; any other nil form is left alone) */
    if (rr.may_nil && rr.kind != RK_PTR) return 0;
    ptr = rr.may_nil;
  }
  int t = ++g_tmp, boxed = repr_of(c, id).kind == RK_BOXED;
  if (boxed) buf_puts(b, "sp_box_bool(");
  buf_puts(b, "({ ");
  char ref[32];
  if (scalar) emit_sentinel_bind(c, rt, recv, ref, sizeof ref, b);
  else if (ptr) {
    buf_printf(b, "int _t%d = (", t);
    emit_expr(c, recv, b);
    buf_puts(b, ") != NULL; ");
    snprintf(ref, sizeof ref, "_t%d", t);
  } else {
    buf_puts(b, "(void)(");
    emit_expr_for_effect(c, recv, b);
    buf_puts(b, "); ");
  }
  int flag = cells != 1;
  if (flag) {
    buf_printf(b, "int _ia%d = ", t);
    emit_cond(c, argv[1], b);
    buf_puts(b, "; ");
  }
  if (scalar || ptr) {
    if (scalar) emit_slot_truthy(rt, ref, b);
    else buf_puts(b, ref);
    buf_puts(b, " ? ");
  }
  if (!cells) buf_printf(b, "(_ia%d ? %d : %d)", t, an[1], an[0]);
  else {
    if (flag) {
      buf_printf(b, "_ia%d ? ", t);
      emit_class_cells_answer(c, &cs[1], cs[1].els, b);
      buf_puts(b, " : ");
    }
    emit_class_cells_answer(c, &cs[0], cs[0].els, b);
  }
  if (scalar || ptr) {
    buf_puts(b, " : ");
    int nil_ans = cplan_nil_responds_static(c, id, qm, argc, argv, &(int){0});
    emit_nil_side_answer(nil_ans, t, b);
  }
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
   are File::Constants'), IO's SEEK_* and event masks alone in IO, and skips Math's in a class that includes Math. A
   program class the receiver resolves to (CLS) with another name, such as
   Foo::Process, takes Math's alone, when its chain includes Math. */
static const char *builtin_const_defined_text(Compiler *c, int recv, int cls, const char *nm, int own, char *buf, size_t size) {
  NodeKind rk = nt_kind(c->nt, recv);
  const char *rn = nt_is_const_ref_kind(rk) ? nt_str(c->nt, recv, "name") : NULL;
  if (!rn || !nm || strstr(nm, "::")) return NULL;
  /* (UTF8 is Spinel's alias, which CRuby's Encoding does not define) */
  if (sp_streq(rn, "Encoding") && sp_streq(nm, "UTF8")) return NULL;
  if (cls >= 0 && cls < c->nclasses && c->classes[cls].name && !sp_streq(c->classes[cls].name, rn)) {
    /* (Foo::Math is the program's module, Math's only when it includes Math) */
    if (own || !bop_math_const_c_expr(nm) || !comp_chain_includes_core(c, cls, "Math")) return NULL;
    snprintf(buf, size, "1");
    return buf;
  }
  /* Errno's constants are CRuby's Errno class names (lib/sp_errno_names.h):
     the top-level Errno's, not a program's App::Errno */
  if (sp_streq(rn, "Errno")) {
    const char *qn = cls >= 0 && cls < c->nclasses ? class_ruby_name(c, cls) : NULL;
    if (cls >= 0 && !(qn && sp_streq(qn, "Errno"))) return NULL;
    if (!errno_const_listed(nm)) return NULL;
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
  if (is_io_class_name(rn) && !io_const_mixed(c, rn, nm) && (sp_streq(nm, "SEEK_DATA") || sp_streq(nm, "SEEK_HOLE")) && !(own && sp_streq(rn, "File"))) {
    snprintf(buf, size, "sp_File_seek_defined(%d)", sp_streq(nm, "SEEK_HOLE"));
    return buf;
  }
  if (sp_streq(rn, "Process") && process_clock_const(nm)) {
    snprintf(buf, size, "sp_process_clock_defined(\"%s\")", nm + 6);
    return buf;
  }
  char q[256];
  snprintf(q, sizeof q, "%s::%s", rn, nm);
  int yes = builtin_class_id(q) != 0 || is_builtin_class_name(q) || is_builtin_module_name(q) || is_builtin_exception_name(q);
  if (!yes && builtin_scoped_const_type(c, own && !sp_streq(rn, "Math") ? -1 : recv, rn, nm) != TY_UNKNOWN)
    yes = !(own && sp_streq(rn, "File") && !sp_streq(nm, "SEPARATOR") && !sp_streq(nm, "Separator") && !sp_streq(nm, "PATH_SEPARATOR") &&
            !sp_streq(nm, "ALT_SEPARATOR")) &&
          !(own && sp_streq(rn, "IO") && !(strncmp(nm, "SEEK_", 5) == 0 || sp_streq(nm, "READABLE") ||
                                           sp_streq(nm, "PRIORITY") || sp_streq(nm, "WRITABLE")));
  /* (a socket class is an IO, whose constants and classes its lookup reaches) */
  if (!yes && !own && cls < 0 && sp_feature_required("socket") && (is_socket_class_name(rn) || sp_streq(rn, "BasicSocket"))) {
    snprintf(q, sizeof q, "IO::%s", nm);
    yes = builtin_class_id(q) != 0 || is_builtin_class_name(q) || is_builtin_module_name(q) || is_builtin_exception_name(q) ||
          builtin_scoped_const_type(c, -1, "IO", nm) != TY_UNKNOWN;
  }
  if (!yes) return NULL;
  snprintf(buf, size, "1");
  return buf;
}
/* The class a path given to const_defined? on receiver class cls starts from: for a builtin the program does not
   open, whose lookup ends in Object, Object, unless the first segment is a class of the builtin's own */
static int const_defined_path_start(Compiler *c, int recv, int cls, const char *path, int own) {
  const char *bn = own || cls > CG_UNTABLED ? NULL : const_node_builtin_name(c, recv), *e = path ? strstr(path, "::") : NULL;
  char q[256];
  if (!bn || !e || e == path || snprintf(q, sizeof q, "%s::%.*s", bn, (int)(e - path), path) >= (int)sizeof q) return cls;
  return builtin_class_id(q) || is_builtin_class_name(q) || is_builtin_module_name(q) ? cls : CG_OBJECT;
}
/* Is a const_get / const_defined? inherit flag of kind K written as a
   literal (true, false, nil), so the compiler knows its truth? */
static int const_flag_literal(NodeKind k) {
  return k == NK_TrueNode || k == NK_FalseNode || k == NK_NilNode;
}
static int cdp_has_check(const ConstDefinedPresence *p) {
  return !p->always && (p->nlvs > 0 || p->ncls > 0);
}
static int cdp_equal(const ConstDefinedPresence *a, const ConstDefinedPresence *b) {
  int ac = cdp_has_check(a), bc = cdp_has_check(b);
  if (ac != bc) return 0;
  if (!ac) return 1;
  if (a->nlvs != b->nlvs || a->ncls != b->ncls) return 0;
  for (int i = 0; i < a->nlvs; i++) if (a->lvs[i] != b->lvs[i]) return 0;
  for (int i = 0; i < a->ncls; i++) if (a->cls[i] != b->cls[i]) return 0;
  return 1;
}
static void emit_cdp_test(Compiler *c, const ConstDefinedPresence *p, Buf *b) {
  int total = p->nlvs + p->ncls;
  if (total > 1) buf_puts(b, "(");
  int first = 1;
  for (int i = 0; i < p->nlvs; i++) {
    if (!first) buf_puts(b, " || ");
    buf_printf(b, "cst_%s__set", p->lvs[i]->name);
    first = 0;
  }
  for (int i = 0; i < p->ncls; i++) {
    if (!first) buf_puts(b, " || ");
    emit_class_present(c, p->cls[i], b);
    first = 0;
  }
  if (total > 1) buf_puts(b, ")");
}
static void emit_const_defined_qual_leaf(Compiler *c, int cur, const char *leaf, int own, Buf *b) {
  ConstDefinedLeaf p = const_defined_qualified_leaf(c, cur, leaf, own);
  int fallback = p.fallback.always || cdp_has_check(&p.fallback);
  if (fallback) buf_puts(b, "(");
  if (cdp_has_check(&p.match)) emit_cdp_test(c, &p.match, b);
  else buf_puts(b, p.match.always ? "1" : "0");
  if (fallback) {
    buf_puts(b, " || (!");
    emit_cdp_test(c, &p.shadow, b);
    if (!p.fallback.always) { buf_puts(b, " && "); emit_cdp_test(c, &p.fallback, b); }
    buf_puts(b, "))");
  }
  const_defined_presence_free(&p.match);
  const_defined_presence_free(&p.shadow);
  const_defined_presence_free(&p.fallback);
}
/* Select each prefix segment of a qualified `const_defined?` path (`A::B::C`)
   at runtime: the first present candidate class takes precedence (hiding
   inherited namespaces behind a present shadow), and when absent, lookup falls
   back to the next inherited candidate. Returns 1 when emitted, 0 when the
   path uses a builtin/non-tabled prefix and should use the flat fallback. */
static int emit_const_defined_qual_path(Compiler *c, int cur, const char *path, int own, int first_seg, int depth, Buf *b) {
  if (!path || depth > 16) return 0;
  if (first_seg && path[0] == ':' && path[1] == ':') {
    path += 2;
    cur = CG_OBJECT;
  }
  const char *sep = strstr(path, "::");
  if (!sep) {
    emit_const_defined_qual_leaf(c, cur, path, own, b);
    return 1;
  }
  size_t l = (size_t)(sep - path);
  if (l == 0 || l >= 256) return 0;
  char seg[256];
  memcpy(seg, path, l); seg[l] = '\0';
  const char *rest = sep + 2;
  if (!*rest) return 0;
  int cands[64];
  int nc = const_defined_seg_candidates(c, cur, seg, own, first_seg, cands, 64);
  if (nc <= 0) return 0;
  for (int i = 0; i < nc; i++) {
    const ClassInfo *ci = &c->classes[cands[i]];
    if (ci->is_builtin_const || (ci->name && (builtin_class_id(ci->name) || is_builtin_reopen(ci->name)))) return 0;
  }
  Buf expr = {0};
  int has_uncond = !an_class_presence_is_read(c, cands[nc - 1]);
  int start = nc - 1;
  if (has_uncond) {
    if (!emit_const_defined_qual_path(c, cands[nc - 1], rest, own, 0, depth + 1, &expr)) { free(expr.p); return 0; }
    start = nc - 2;
  } else {
    buf_puts(&expr, "0");
  }
  for (int i = start; i >= 0; i--) {
    Buf br = {0};
    if (!emit_const_defined_qual_path(c, cands[i], rest, own, 0, depth + 1, &br)) { free(br.p); free(expr.p); return 0; }
    if (br.p && expr.p && sp_streq(br.p, expr.p)) { free(br.p); continue; }
    Buf next = {0};
    buf_puts(&next, "("); emit_class_present(c, cands[i], &next);
    buf_printf(&next, " ? %s : %s)", br.p ? br.p : "0", expr.p ? expr.p : "0");
    free(br.p);
    free(expr.p);
    expr = next;
  }
  buf_puts(b, expr.p ? expr.p : "0");
  free(expr.p);
  return 1;
}
/* `B.const_defined?(:N)` with N written out, B a constant resolved to class
   CLS: the answer as C, searching B's own constants alone where OWN. */
static void emit_const_defined_answer(Compiler *c, int recv, int cls, const char *qm, int own, Buf *b) {
  if (qm && strstr(qm, "::") && cls != CG_NONE && !const_defined_basic_object_misses(c, recv, qm) &&
      emit_const_defined_qual_path(c, const_defined_path_start(c, recv, cls, qm, own), qm, own, 1, 0, b))
    return;
  int yes = const_defined_from(c, cls, qm) && !const_defined_basic_object_misses(c, recv, qm);
  if (yes && own && cls != CG_NONE && !const_defined_own(c, cls, qm)) yes = 0;
  char bt[160];
  const char *bcd = yes ? NULL : builtin_const_defined_text(c, recv, cls, qm, own, bt, sizeof bt);
  if (yes) {
    /* a constant or class not defined yet is not defined: asked at run time */
    ConstDefinedPresence cdp = const_defined_presence(c, cls, qm, own);
    if (cdp_has_check(&cdp)) {
      emit_cdp_test(c, &cdp, b);
      const_defined_presence_free(&cdp);
      return;
    }
    const_defined_presence_free(&cdp);
  }
  if (bcd) buf_puts(b, bcd);
  else buf_printf(b, "%d", yes);
}
/* Builtin constants inherited by a class value outside the literal receiver arms. */
static int emit_runtime_builtin_const(Compiler *c, const char *owner, const char *name, Buf *b) {
  if (strstr(name, "::")) return 0;
  Buf owners = {0};
  const BuiltinClass *row;
  for (int i = 0; (row = builtin_class_at(i)); i++) {
    if (builtin_scoped_const_type(c, -1, row->name, name) == TY_UNKNOWN) continue;
    if (sp_streq(row->name, "Encoding") && sp_streq(name, "UTF8")) continue;
    if (owners.p) buf_puts(&owners, " || ");
    buf_printf(&owners, "(sp_class_le(%s, ", owner);
    emit_builtin_class_value(c, row->name, &owners);
    buf_puts(&owners, ")");
    if (sp_streq(row->name, "Process") && process_rlimit_const(name))
      buf_printf(&owners, " && sp_process_rlimit_defined(\"%s\")", name + 7);
    if (sp_streq(row->name, "Process") && (sp_streq(name, "RLIM_SAVED_MAX") || sp_streq(name, "RLIM_SAVED_CUR")))
      buf_printf(&owners, " && sp_process_rlim_defined(%d)", sp_streq(name, "RLIM_SAVED_MAX") ? 1 : 2);
    if (sp_streq(row->name, "Process") && process_clock_const(name))
      buf_printf(&owners, " && sp_process_clock_defined(\"%s\")", name + 6);
    if (is_io_class_name(row->name) && (io_const_mixed_bit(name) & 3))
      buf_printf(&owners, " && sp_File_seek_defined(%d)", (io_const_mixed_bit(name) & 3) >> 1);
    buf_puts(&owners, ")");
  }
  if (!owners.p) return 0;
  buf_puts(b, owners.p);
  free(owners.p);
  return 1;
}
/* Runtime class value `recv.const_defined?(:cn0)` for a top-level constant:
   emits per-receiver-class checks for BasicObject, classes below BasicObject,
   and classes with their own/inherited binding differing from Object's, while
   keeping top-level presence only for receivers resolving through Object.
   Returns 1 when emitted, 0 when the caller's plain fallback suffices. */
static int emit_class_value_const_defined_top(Compiler *c, int recv, const char *cn0, Buf *b) {
  ConstDefinedPresence top_cdp = const_defined_presence(c, CG_OBJECT, cn0, 0);
  int top_chk = cdp_has_check(&top_cdp);
  int nb = 0, bo = !sp_streq(cn0, "BasicObject") && comp_builtin_class_named(c, "BasicObject") < 0;
  int nspec = 0;
  unsigned char *spec = sp_xcalloc((size_t)(c->nclasses > 0 ? c->nclasses : 1), 1);
  for (int k = 0; k < c->nclasses; k++) {
    if (class_below_object(c, k)) {
      if (!const_defined_from(c, k, cn0)) { nb++; continue; }
      ConstDefinedPresence k_cdp = const_defined_presence(c, k, cn0, 0);
      if (cdp_has_check(&k_cdp) || top_chk) { spec[k] = 1; nspec++; }
      const_defined_presence_free(&k_cdp);
    } else if (top_chk && const_seen_by_class(c, k, cn0)) {
      ConstDefinedPresence k_cdp = const_defined_presence(c, k, cn0, 0);
      if (!cdp_equal(&k_cdp, &top_cdp)) { spec[k] = 1; nspec++; }
      const_defined_presence_free(&k_cdp);
    }
  }
  if (!(nb > 0 || bo || nspec > 0 || top_chk)) {
    free(spec);
    const_defined_presence_free(&top_cdp);
    return 0;
  }
  int tc = ++g_tmp;
  buf_printf(b, "({ sp_Class _t%d = ", tc); emit_expr(c, recv, b);
  char tcn[24], key[64]; snprintf(tcn, sizeof tcn, "_t%d", tc);
  class_value_key(c, -1, tcn, key, sizeof key);
  buf_puts(b, "; (");
  if (nspec > 0) buf_puts(b, "(");
  buf_puts(b, "!(0");
  /* BasicObject itself (no class of the table: its builtin id) */
  if (bo) buf_printf(b, " || _t%d.cls_id == %d", tc, builtin_class_id("BasicObject"));
  for (int k = 0; k < c->nclasses; k++)
    if ((class_below_object(c, k) && !const_defined_from(c, k, cn0)) || spec[k])
      buf_printf(b, " || %s == %d", key, k);
  buf_puts(b, ")");
  /* top-level presence applies only to receivers resolving through Object */
  if (top_chk) { buf_puts(b, " && "); emit_cdp_test(c, &top_cdp, b); }
  if (nspec > 0) {
    buf_puts(b, ")");
    for (int k = 0; k < c->nclasses; k++) {
      if (!spec[k]) continue;
      ConstDefinedPresence k_cdp = const_defined_presence(c, k, cn0, 0);
      if (cdp_has_check(&k_cdp)) { buf_printf(b, " || (%s == %d && ", key, k); emit_cdp_test(c, &k_cdp, b); buf_puts(b, ")"); }
      else buf_printf(b, " || %s == %d", key, k);
      const_defined_presence_free(&k_cdp);
    }
  }
  buf_puts(b, "); })");
  free(spec);
  const_defined_presence_free(&top_cdp);
  return 1;
}
/* NameError#name of a "wrong constant name" raise: a Symbol, or for
   const_set (as_given) the String a `"zz"` argument is, as CRuby gives it */
static void emit_const_wrong_name_stage(Compiler *c, int arg, const char *nm, int as_given, Buf *b) {
  buf_puts(b, as_given && nt_kind(c->nt, arg) == NK_StringNode ? "sp_exc_stage_name_str(" : "sp_exc_stage_name(");
  emit_str_literal(b, nm);
  buf_puts(b, ")");
}

/* `B.const_get(:N, false)` where N is not B's own: CRuby's NameError,
   qualified by the receiver's name, with the receiver staged (#3762) */
static void emit_const_get_own_miss(Compiler *c, int recv, int arg, const char *qm, Buf *b) {
  buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b);
  buf_puts(b, "), sp_exc_stage_recv("); emit_boxed(c, recv, b);
  buf_puts(b, "), ");
  Buf msg = {0};
  if (const_name_is_wrong(qm)) {
    emit_const_wrong_name_stage(c, arg, qm, 0, b); buf_puts(b, ", ");
    buf_printf(&msg, "wrong constant name %s", qm);
  }
  else {
    const char *rnm = nt_str(c->nt, recv, "name");
    buf_printf(&msg, "uninitialized constant %s::%s", rnm ? rnm : "", qm);
  }
  buf_puts(b, "sp_raise_cls(\"NameError\", ");
  emit_str_literal(b, msg.p);
  free(msg.p);
  buf_puts(b, "), sp_box_nil())");
}
/* A reopened method answers only below its defining class. A program's own
   exception class with a public method of the name answers too, matched by
   its name. Check the builtin surface as well when neither matches. */
static int emit_exc_respond_to(Compiler *c, int id, int recv, const char *qm,
                               int argc, const int *argv, Buf *b) {
  CplanExcRespond p;
  if (!cplan_exc_respond_plan(c, id, qm, argc, &p)) return 0;
  int all = argc == 2 ? argv[1] : -1;
  const ExcRespond *er = p.table;
  int xt = ++g_tmp;
  buf_printf(b, "({ sp_Exception *_t%d = (sp_Exception *)(", xt);
  emit_expr(c, recv, b);
  buf_puts(b, "); ");
  /* (include_all, where given: a private method of the program's answers to it) */
  if (all >= 0) { buf_printf(b, "int _ia%d = ", xt); emit_cond(c, all, b); buf_puts(b, "; "); }
  char xcls[64]; snprintf(xcls, sizeof xcls, "(_t%d ? _t%d->cls_name : NULL)", xt, xt);
  int pk = emit_exc_reopen_pick_head(c, p.arms, p.n, xcls, b);
  /* (a reopening that makes the name private or protected shows it to include_all alone, but for a name
     the builtin class has itself. Where a body that touches the name may run after the query, a query with no
     second argument reads no visibility) */
  int tables = p.held || all >= 0, unlisted = tables && er->arms_priv;
  if (unlisted) buf_printf(b, "static const char _xv%d[] = {%s}; ", pk, er->arms_priv);
  Buf shown; memset(&shown, 0, sizeof shown);
  if (!unlisted) buf_printf(&shown, "_xi%d >= 0", pk);
  else {
    buf_printf(&shown, "(_xi%d >= 0 && (", pk);
    if (all >= 0) buf_printf(&shown, "_ia%d || ", xt);
    char xv0[32]; snprintf(xv0, sizeof xv0, "_t%d", xt);
    buf_printf(&shown, "!_xv%d[_xi%d] || (_t%d && sp_poly_responds_builtin(", pk, pk, xt);
    emit_boxed_text(c, TY_EXCEPTION, xv0, &shown);
    buf_puts(&shown, ", \"");
    emit_c_escaped(&shown, qm);
    buf_puts(&shown, "\"))))");
  }
  free(p.arms);
  /* (a class of the program's that makes the name private or undefines it hides the reopening's method) */
  buf_puts(b, "(");
  if (tables && er->hidden) {
    buf_printf(b, "(!(_t%d && sp_str_in_list(_t%d->cls_name, (const char *const[]){", xt, xt);
    buf_puts(b, er->hidden);
    buf_printf(b, "NULL})) && %s) || ", shown.p);
  }
  else buf_printf(b, "%s || ", shown.p);
  free(shown.p);
  /* (the public ones first, then those include_all alone counts) */
  for (int priv = 0; priv <= (all >= 0); priv++) {
    if (!er || !er->own[priv]) continue;
    buf_puts(b, "(");
    if (priv) buf_printf(b, "_ia%d && ", xt);
    buf_printf(b, "_t%d && sp_str_in_list(_t%d->cls_name, (const char *const[]){", xt, xt);
    buf_puts(b, er->own[priv]);
    buf_puts(b, "NULL})) || ");
  }
  buf_printf(b, "(_t%d && sp_poly_responds_builtin(", xt);
  char xv[32]; snprintf(xv, sizeof xv, "_t%d", xt);
  emit_boxed_text(c, TY_EXCEPTION, xv, b);
  buf_puts(b, ", \"");
  emit_c_escaped(b, qm);
  buf_puts(b, "\"))); })");
  return 1;
}

/* A literal query on a typed or boxed receiver. User visibility can
   hide the builtin fallback, and IO can replace it by handle kind. */
/* `x.respond_to?(:m)` with x typed (an Integer, a String, an object of a program class, not nil) where m is
   Object's own def whose visibility only the run tells (`private :m if c` in Object's body, a reopened Kernel's
   word in a block: cplan_table_vis_cells), and no class the value may be an instance of answers m ahead of
   Object: the cells' answer, private where include_all is true. */
static int emit_respond_to_object_cells(Compiler *c, int id, int recv, TyKind rt, const char *qm, int argc,
                                        const int *argv, Buf *b) {
  int oc = comp_core_class(c, CORE_OBJECT);
  const LocalVar *gv = NULL, *gw = NULL;
  if (oc < 0 || recv < 0 || argc > 2 || ty_is_untyped(rt) || rt == TY_CLASS || builtin_name_below_object(qm)) return 0;
  if (repr_of(c, recv).may_nil || repr_has_opt(c, recv) || !cplan_table_vis_cells(c, oc, qm, &gv, &gw)) return 0;
  if (ty_is_object(rt)) {
    int k = ty_object_class(rt), nd = 0;
    if (k < 0 || k == oc || cplan_class_answers_ahead_of_object(c, id, k, qm)) return 0;
    const int *ds = comp_descendants(c, k, &nd);
    for (int i = 0; i < nd; i++) if (cplan_class_answers_ahead_of_object(c, id, ds[i], qm)) return 0;
  }
  else {
    const char *bn = builtin_class_of_type(rt);
    int bk = bn ? comp_builtin_class_named(c, bn) : -1;
    if (!bn || (bk >= 0 && bk != oc && cplan_class_answers_ahead_of_object(c, id, bk, qm))) return 0;
  }
  int t = ++g_tmp;
  int boxed = repr_of(c, id).kind == RK_BOXED;
  if (boxed) buf_puts(b, "sp_box_bool(");
  buf_puts(b, "({ (void)(");
  emit_expr_for_effect(c, recv, b);
  buf_printf(b, "); int _ia%d = ", t);
  if (argc >= 2) emit_cond(c, argv[1], b); else buf_puts(b, "0");
  buf_puts(b, "; (");
  emit_vis_cell_eq(c, gv, 1, b);
  buf_puts(b, ") ? (_ia");
  buf_printf(b, "%d || !(", t);
  emit_vis_cell_eq(c, gw, SP_VIS_PRIVATE, b);
  buf_puts(b, ")) : 0; })");
  if (boxed) buf_puts(b, ")");
  return 1;
}
/* respond_to?(qm) on a builtin's value or an instance, where a version of qm on its chain (a reopened Object's, its
   own class's) may not have run where the call does, `class Object; def m = 1 if c; end; 1.respond_to?(:m)`: the
   version cells, after the receiver runs. Not where the builtin answers the name itself. */
static int emit_respond_to_chain_cells(Compiler *c, int id, int recv, TyKind rt, const char *qm, int argc,
                                       const int *argv, Buf *b) {
  NodeKind ak = argc >= 2 ? nt_kind(c->nt, argv[1]) : NK_FalseNode;
  if (recv < 0 || argc > 2 || (ak != NK_TrueNode && ak != NK_FalseNode) || ty_is_untyped(rt) || rt == TY_CLASS ||
      rt == TY_BOOL || rt == TY_IO || builtin_name_below_object(qm))
    return 0;
  if (repr_of(c, recv).may_nil || repr_has_opt(c, recv)) return 0;
  int k = -1, oc = comp_core_class(c, CORE_OBJECT);
  if (ty_is_object(rt)) {
    /* (an instance of a class none of whose chain ahead of Object answers the name, nor of its subclasses: Object's) */
    int nd = 0;
    k = ty_object_class(rt);
    if (k < 0 || k == oc || cplan_class_answers_ahead_of_object(c, id, k, qm)) return 0;
    const int *ds = comp_descendants(c, k, &nd);
    for (int i = 0; i < nd; i++) if (cplan_class_answers_ahead_of_object(c, id, ds[i], qm)) return 0;
    k = oc;
  }
  else {
    const char *bn = builtin_class_of_type(rt);
    int core = bn ? core_of_type(rt) : -1;
    if (!bn || builtin_method_known(bn, qm) || core_method_vis(bn, qm, 1, NULL) > 0) return 0;
    k = core >= 0 ? comp_core_class(c, core) : -1;
    if (k < 0) k = oc;
  }
  CplanCells cs;
  if (k < 0 || !cplan_presence_cells(c, id, k, 0, qm, ak == NK_TrueNode ? 7 : 1, &cs) || !cplan_cells_testable(c, &cs) ||
      cplan_cells_fixed(&cs))
    return 0;
  int boxed = repr_of(c, id).kind == RK_BOXED;
  buf_puts(b, boxed ? "sp_box_bool(({ (void)(" : "({ (void)(");
  emit_expr_for_effect(c, recv, b);
  buf_puts(b, "); ");
  emit_class_cells_answer(c, &cs, cs.els, b);
  buf_puts(b, boxed ? "; }))" : "; })");
  return 1;
}
/* The classes the program opened, a builtin or one below it, whose undef of qm the record proves has run where call id
   runs: the run time's table of a builtin's methods, asked of the boxed value _t<tv>, knows no undef. Each as ` && value
   is none of it`; 0 where there is none (tv < 0 asks that alone). */
static int emit_undef_builtin_hides(Compiler *c, int id, int tv, const char *qm, Buf *b) {
  int n = 0;
  int undefs = elab_name_has_undef(c, qm);
  if (!undefs && !cplan_builtin_may_remove(c, qm)) return 0;
  for (int k = 0; k < c->nclasses; k++) {
    const ClassInfo *ci = &c->classes[k];
    if (!ci->name || ci->enclosing_class >= 0 || comp_class_is_module(c, ci)) continue;
    if (!class_is_builtin_reopen(c, k)) {
      const char *root = comp_super_builtin_root(c, k, NULL);
      if (!root || sp_streq(root, "Object") || sp_streq(root, "BasicObject")) continue;
    }
    if (!(undefs && cplan_undef_proved(c, id, k, qm)) && !cplan_builtin_removed(c, id, k, qm)) continue;
    n++;
    if (tv >= 0) buf_printf(b, " && strcmp(sp_poly_class_name(_t%d), \"%s\")", tv, ci->name);
  }
  return n;
}
static void emit_literal_builtin_responds(Compiler *c, int id, int tv, TyKind rt, const char *name,
                                           int include_all, int ia_once, const int *hide, int nhide, int root_hid, Buf *b) {
  Buf fallback = {0};
  int io_rv = rt == TY_IO && !root_hid ? root_reopen_method_vis(c, id, -1, name, "IO") : -1;
  if (io_rv >= 0 && (io_rv == SP_VIS_PUBLIC || ia_once || include_all)) {
    int nil_r = cplan_nil_program_responds(c, id, name, ia_once ? -1 : include_all);
    buf_printf(&fallback, "(_t%d.tag == SP_TAG_NIL ? (", tv);
    if (nil_r == 0 || nil_r == 1) buf_printf(&fallback, "%d", nil_r);
    else if (nil_r == 2) buf_printf(&fallback, "_ia%d", tv);
    else {
      buf_printf(&fallback, "sp_poly_responds_builtin(_t%d, \"", tv);
      emit_c_escaped(&fallback, name);
      buf_puts(&fallback, "\")");
    }
    buf_puts(&fallback, ") : (");
    if (io_rv == SP_VIS_PUBLIC || (!ia_once && include_all)) buf_puts(&fallback, "1");
    else {
      buf_printf(&fallback, "sp_io_typed_responds(_t%d, \"", tv);
      emit_c_escaped(&fallback, name);
      buf_printf(&fallback, "\") || _ia%d", tv);
    }
    buf_puts(&fallback, "))");
  }
  else {
    buf_printf(&fallback, "%s(_t%d, \"", rt == TY_IO ? "sp_io_typed_responds" : "sp_poly_responds_builtin", tv);
    emit_c_escaped(&fallback, name);
    buf_puts(&fallback, "\")");
  }
  for (int i = 0; i < nhide; i++) buf_printf(&fallback, " && _k%d != %d", tv, hide[i]);
  if (root_hid) buf_puts(&fallback, " && 0");
  if (rt == TY_POLY) emit_undef_builtin_hides(c, id, tv, name, &fallback);
  if (rt == TY_IO || rt == TY_POLY) {
    CplanIOArms io = cplan_io_arms(c, id, name, IO_RESPONDS);
    char all[32];
    if (ia_once) snprintf(all, sizeof all, "_ia%d", tv);
    else snprintf(all, sizeof all, "%d", include_all);
    emit_io_responds(c, tv, &io, all, fallback.p, b);
    free(io.arm);
  } else buf_puts(b, fallback.p);
  free(fallback.p);
}

/* A folded constant needs no lookup, but the call still evaluates its
   receiver and optional inheritance flag, in that order. The dynamic
   guard evaluates the receiver itself. The name here is a literal. */
static int emit_const_lookup_effects(Compiler *c, int id, int recv, int argc, const int *argv, Buf *b) {
  int run = !order_operand_inert(c, id, recv, 0);
  int flag = argc == 2 && !order_operand_inert(c, id, argv[1], 0);
  if (!run && !flag) return 0;
  buf_puts(b, "(");
  if (run) { buf_puts(b, "(void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), "); }
  if (flag) { buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[1], b); buf_puts(b, "), "); }
  return 1;
}

/* A receiver can see the value, inherit the library class through
   Object, or see neither. Keep the receiver for a qualified NameError. */
static void emit_const_get_guard(Compiler *c, int recv, const char *name, const char *key, LocalVar *library_slot, Buf *b) {
  int root = !key || library_slot;
  int t = ++g_tmp;
  TyKind rt1 = repr_as_ty(c, recv);
  /* (a boxed receiver that holds no class keeps the read: its own
     NoMethodError is not this check's) */
  char crv[24]; snprintf(crv, sizeof crv, "_cr%d", t);
  if (rt1 == TY_POLY) {
    buf_printf(b, "(({ sp_RbVal _cv%d = ", t); emit_boxed(c, recv, b);
    buf_printf(b, "; sp_Class _cr%d = _cv%d.tag == SP_TAG_CLASS ? sp_unbox_class(_cv%d) : (sp_Class){SP_CLASS_NIL_ID}; "
                  "int _ok%d = _cv%d.tag != SP_TAG_CLASS; ", t, t, t, t, t);
  } else {
    buf_printf(b, "(({ sp_Class _cr%d = ", t); emit_expr(c, recv, b);
    buf_printf(b, "; int _ok%d = 0; ", t);
  }
  if (root)
    buf_printf(b, "int _root%d = _cr%d.cls_id != %d; ", t, t, builtin_class_id("BasicObject"));
  buf_puts(b, "switch (");
  emit_class_value_key(c, recv, crv, b); buf_puts(b, ") {");
  int own = key ? const_get_leaves_open(c) : 0;
  for (int k = 0; k < c->nclasses; k++) {
    int kc = -1;
    const char *kk = key && c->classes[k].name ? const_get_resolve(c, k, name, &kc) : NULL;
    int match = kk && sp_streq(kk, key);
    int isolated = root && (class_below_object(c, k) || (!key && strstr(name, "::") && !const_get_builtin_name(c, k, name, 1)));
    if (!match && !isolated) continue;
    buf_printf(b, " case %d:", k);
    if (isolated) buf_printf(b, " _root%d = 0;", t);
    if (match) buf_printf(b, " _ok%d = 1;", t);
    buf_puts(b, " break;");
  }
  if (own) const_get_leaves_end();
  buf_puts(b, " default: break; } ");
  if (library_slot && const_has_flag(library_slot)) buf_printf(b, "_ok%d &= cst_%s__set; ", t, key);
  buf_printf(b, "if (!_ok%d", t);
  if (root) buf_printf(b, " && !_root%d", t);
  /* A matching name on another class still misses on this receiver.
     The enclosing const_get has the receiver's const_missing dispatch. */
  if (g_cg.arm.cget_miss) {
    buf_printf(b, ") goto _cgmiss%d; ", g_cg.arm.cget_miss);
    g_cg.arm.cget_miss = 0;   /* tell emit_dynamic_const_get to write the label */
  }
  else buf_printf(b, ") { const char *_cn%d = sp_class_val_display(sp_box_class(_cr%d)); "
                "sp_exc_stage_recv(sp_box_class(_cr%d)); "
                "if (strcmp(_cn%d, \"Object\") == 0) sp_raise_cls(\"NameError\", \"uninitialized constant %s\"); "
                "else sp_raise_cls(\"NameError\", sp_sprintf(\"uninitialized constant %%s::%s\", _cn%d)); } ",
             t, t, t, t, c_lit_text(name), c_fmt_text(name), t);
  if (library_slot) buf_printf(b, "_ok%d; })", t);
  else buf_puts(b, "}), ");
}

/* With a trailing splat the name is already supplied. No further
   argument means inherit, one tests its value, more is an arity error. */
static void emit_method_inherit(Compiler *c, int argc, const int *argv, Buf *b) {
  if (argc == 2 && nt_kind(c->nt, argv[1]) != NK_SplatNode && nt_kind(c->nt, argv[1]) != NK_KeywordHashNode) {
    emit_cond(c, argv[1], b);
    return;
  }
  int t = ++g_tmp;
  buf_puts(b, "({ ");
  emit_gather_call_args(c, argv + 1, argc - 1, t, b);
  buf_printf(b, " sp_arity_check(_t%d->len + 1, 1, 2, NULL);"
                " !_t%d->len || sp_poly_truthy(_t%d->data[0]); })", t, t, t);
}

/* A computed flag runs exactly once, even when both lookups agree. */
static int emit_literal_method_defined(Compiler *c, int id, Buf *b, int recv, const char *qm,
                                       int inherit, int argc, const int *argv, int mask) {
  CplanPresArm answer, own;
  if (!cplan_method_defined(c, id, recv, qm, inherit != 0, mask, &answer)) return 0;
  if (inherit < 0 && !cplan_method_defined(c, id, recv, qm, 0, mask, &own)) return 0;
  int boxed = repr_of(c, id).kind == RK_BOXED;
  if (boxed) buf_puts(b, "sp_box_bool(");
  if (inherit < 0) {
    buf_puts(b, "(");
    emit_method_inherit(c, argc, argv, b);
    buf_puts(b, " ? ");
  }
  emit_presence_answer(c, &answer, b);
  if (inherit < 0) {
    buf_puts(b, " : ");
    emit_presence_answer(c, &own, b);
    buf_puts(b, ")");
  }
  if (boxed) buf_puts(b, ")");
  return 1;
}

static int md_site_vis_arms(Compiler *c, int id, int recv, int inherit, int mask, const char *nv, Buf *out);

/* true or false where TrueClass or FalseClass defines the name: the
   value picks its class's answer. */
static int emit_respond_to_bool_recv(Compiler *c, int id, int recv, const char *qm,
                                     int argc, const int *argv, int boxed, Buf *b) {
  const NodeTable *nt = c->nt;
  int bta, bfa;
  int bia = argc >= 2 && nt_kind(nt, argv[1]) == NK_TrueNode;
  int bfo = argc < 2 || nt_kind(nt, argv[1]) == NK_TrueNode || nt_kind(nt, argv[1]) == NK_FalseNode;
  if (!cplan_respond_to_bool_sides(c, id, qm, bia, bfo, &bta, &bfa) ||
      cplan_respond_to_static(c, id, recv, TY_BOOL, qm, argc, argv, -1).ans >= 0)
    return 0;
  int tv = ++g_tmp;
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

/* Emit a statically known respond_to? answer, accounting for nullable
   object/String/MatchData/Integer/Float receivers and side-effecting args. */
static int emit_respond_to_static_ans(Compiler *c, int id, int recv, TyKind rt, const char *qm,
                                      int argc, const int *argv, const CplanRespondTo *rto,
                                      int boxed, Buf *b) {
  int ans = rto->ans;
  if (ans < 0) return 0;
  int nil_prog, nil_too = cplan_nil_responds_static(c, id, qm, argc, argv, &nil_prog);
  /* (a String slot that may hold nil holds it as NULL, as an object's,
     and so does a MatchData slot) */
  int nil_str = !rto->nil_obj && recv >= 0 &&
                ((nil_prog && ty_is_string(rt) && repr_of(c, recv).may_nil) ||
                 cplan_matchdata_may_be_nil(c, recv, rt));
  if (rto->nil_obj || nil_str) {
    /* (nil's answer is the include_all, read after the receiver) */
    if (nil_too == 2) {
      int st = ++g_tmp;
      if (boxed) buf_puts(b, "sp_box_bool(");
      buf_printf(b, "({ const void *_t%d = (const void *)(", st);
      emit_expr(c, recv, b);
      buf_printf(b, "); int _ia%d = ", st);
      emit_cond(c, argv[1], b);
      buf_printf(b, "; _t%d != NULL ? %d : _ia%d; })", st, ans, st);
      if (boxed) buf_puts(b, ")");
      return 1;
    }
    if ((ans && !nil_too) || (!ans && nil_too)) {
      /* (an include_all that acts or can raise runs once, after the receiver, though the answer is fixed) */
      int st = argc >= 2 && !order_operand_inert(c, id, argv[1], 0) ? ++g_tmp : 0;
      if (boxed) buf_puts(b, "sp_box_bool(");
      if (st) {
        buf_printf(b, "({ const void *_t%d = (const void *)(", st);
        emit_expr(c, recv, b);
        buf_puts(b, "); (void)(");
        emit_expr_for_effect(c, argv[1], b);
        buf_printf(b, "); _t%d %s NULL; })", st, ans ? "!=" : "==");
      }
      else {
        buf_puts(b, "((");
        emit_expr(c, recv, b);
        buf_printf(b, ") %s NULL)", ans ? "!=" : "==");
      }
      if (boxed) buf_puts(b, ")");
      return 1;
    }
  }
  /* A scalar's nil answers for itself even when the non-nil
     answer is constant. Evaluate include_all after the receiver. */
  if (recv >= 0 && repr_has_nil_sentinel(c, recv, rt)) {
    char ref[24];
    if (boxed) buf_puts(b, "sp_box_bool(");
    buf_puts(b, "({ "); emit_sentinel_bind(c, rt, recv, ref, sizeof ref, b);
    int ia = nil_too == 2 ? ++g_tmp : 0;
    if (ia) { buf_printf(b, "int _ia%d = ", ia); emit_cond(c, argv[1], b); buf_puts(b, "; "); }
    else if (argc >= 2 && !order_operand_inert(c, id, argv[1], 0)) {
      buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[1], b); buf_puts(b, "); ");
    }
    emit_slot_truthy(rt, ref, b);
    buf_printf(b, " ? %d : ", ans);
    emit_nil_side_answer(nil_too, ia, b);
    buf_puts(b, "; })");
    if (boxed) buf_puts(b, ")");
    return 1;
  }
  /* boxed when the call is typed so ($stderr, a global, is folded here
     as the IO it holds, where the analysis typed the call poly) */
  /* a receiver that runs code (a call, a write) is evaluated, as
     CRuby does, though the answer is known */
  int run = recv >= 0 && subtree_has_side_effect(c, recv);
  int run_ia = argc >= 2 && !order_operand_inert(c, id, argv[1], 0);
  if (run || run_ia) buf_puts(b, "({ ");
  if (run) { buf_puts(b, "(void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "); "); }
  /* (the include_all argument runs after the receiver) */
  if (run_ia) { buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[1], b); buf_puts(b, "); "); }
  run |= run_ia;
  buf_printf(b, boxed ? "sp_box_bool(%d)" : "%d", ans);
  if (run) buf_puts(b, "; })");
  return 1;
}

/* An Enumerator slot that may hold one of Enumerator's own subclasses, where they answer qm otherwise than
   Enumerator does: the answer read from the value's flags (cplan_respond_to_enum_split). */
static int emit_respond_to_enum_subclass(Compiler *c, int id, int recv, TyKind rt, const char *qm, int argc, const int *argv,
                                         const CplanRespondTo *rto, int boxed, Buf *b) {
  int ans[5];
  if (argc == 2 && nt_kind(c->nt, argv[1]) == NK_FalseNode) argc = 1;
  if (recv < 0 || rto->nil_obj || rto->by_cls >= 0 || rto->exc || !cplan_respond_to_enum_split(c, id, rt, qm, argc, rto->ans, ans))
    return 0;
  int t = ++g_tmp;
  if (boxed) buf_puts(b, "sp_box_bool(");
  buf_printf(b, "({ sp_Enumerator *_t%d = ", t);
  emit_expr(c, recv, b);
  /* (a slot that may hold nil holds it as NULL; the flags in #class's order) */
  buf_printf(b, "; !_t%d ? %d : _t%d->is_chain ? %d : _t%d->is_product ? %d : _t%d->is_aseq ? %d : %d; })", t, ans[0], t,
             ans[2], t, ans[3], t, ans[1], ans[4]);
  if (boxed) buf_puts(b, ")");
  return 1;
}

/* A boxed receiver stays live across include_all. Even when the
   answer ignores the flag, the argument can act or raise. */
static void emit_boxed_respond_flag(Compiler *c, int tv, int flag, int use, Buf *b) {
  emit_gc_root_tmp(c, TY_POLY, tv, b);
  if (use) { buf_printf(b, " int _ia%d = ", tv); emit_cond(c, flag, b); buf_puts(b, "; "); }
  else { buf_puts(b, " (void)("); emit_expr_for_effect(c, flag, b); buf_puts(b, "); "); }
}

static int emit_respond_to_poly_builtin(Compiler *c, int id, int recv, TyKind rt, const char *qm,
                                        int argc, const int *argv, Buf *b) {
  const NodeTable *nt = c->nt;
  CplanPresList cvl;
  int cv = -1;
  if (!((rt == TY_CLASS && class_value_arms(c, id, qm, &cvl, &cv)) ||
        (ty_is_untyped(rt) && !any_class_responds(c, qm))))
    return 0;
  /* a nil the poly value holds answers by the program's NilClass
     (Object, Kernel) where it defines, undefines or hides the name */
  int nil_prog = 0, nil_ans = rt == TY_CLASS ? 0 : cplan_nil_responds_static(c, id, qm, argc, argv, &nil_prog);
  /* (an include_all only the run time knows, which a private name
     of the program's NilClass, Object or Kernel answers by: read once) */
  NodeKind iak = argc >= 2 ? nt_kind(nt, argv[1]) : NK_TrueNode;
  int ia_once = rt != TY_CLASS && nil_prog && nil_ans == 2 && argc >= 2 &&
                iak != NK_TrueNode && iak != NK_FalseNode;
  int nil_arm = rt != TY_CLASS && nil_prog && (nil_ans != 2 || ia_once);
  int cls_arm = class_value_arms(c, id, qm, &cvl, &cv);
  /* (a boxed value's classes that all answer no leave it the builtin's answer, as with none) */
  if (cls_arm && rt != TY_CLASS && !class_value_arms_yes(&cvl)) cplan_presence_list_free(&cvl), cls_arm = 0;
  int gone = rt != TY_CLASS && emit_undef_builtin_hides(c, id, -1, qm, NULL);
  int ia_effect = !ia_once && argc >= 2 && !order_operand_inert(c, id, argv[1], 0);
  int tv = cls_arm || nil_arm || gone || ia_effect ? ++g_tmp : 0;
  if (!tv && argc == 1 && ty_is_untyped(rt) &&
      emit_boxed_responds_builtin_absent(c, recv, qm, b))
    return 1;
  if (tv) {
    buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_boxed(c, recv, b); buf_puts(b, "; ");
    if (ia_once || ia_effect) emit_boxed_respond_flag(c, tv, argv[1], ia_once, b);
    if (nil_arm) {
      buf_printf(b, "_t%d.tag == SP_TAG_NIL ? (sp_bool)(", tv);
      emit_nil_side_answer(nil_ans, tv, b);
      buf_puts(b, ") : ");
    }
    buf_printf(b, "%ssp_poly_responds_builtin(_t%d", gone ? "(" : "", tv);
  }
  else { buf_puts(b, "sp_poly_responds_builtin("); emit_boxed(c, recv, b); }
  buf_puts(b, ", \"");
  emit_c_escaped(b, qm);
  buf_puts(b, "\")");
  if (gone) { emit_undef_builtin_hides(c, id, tv, qm, b); buf_puts(b, ")"); }
  if (tv) { if (cls_arm) class_value_responds(c, &cvl, tv, b); buf_puts(b, "; })"); }
  if (cls_arm) cplan_presence_list_free(&cvl);
  return 1;
}

/* A root class's method (a `class Object` reopening) answers for every other
   value, by the first of Object, Kernel and BasicObject that defines it: a
   private one only to a true include_all. A class with its own term above
   answers by it. */
static void emit_respond_to_poly_root_term(Compiler *c, int id, const char *qm, int argc,
                                           NodeKind iak, int ia_once, int tv,
                                           const int *own, int nown, int own_full,
                                           int *first, Buf *b) {
  int vis = root_method_vis(c, id, qm);
  buf_printf(b, "%s(", *first ? "" : " || ");
  if (vis < 0) buf_puts(b, "0");
  else if (vis == SP_VIS_PUBLIC) buf_puts(b, "1");
  else if (ia_once) buf_printf(b, "_ia%d", tv);
  else buf_puts(b, argc >= 2 && iak == NK_TrueNode ? "1" : "0");
  /* (a guard class's method is its values': asked of the value's class name, as every reader asks the mark) */
  if (vis >= 0) {
    int oc = comp_core_class(c, CORE_OBJECT);
    if (oc >= 0 && cplan_has_method(c, -1, oc, qm, CT_OWN) && !root_guard_admits(c, oc, qm, "Object")) {
      static const char *const G[] = { "Regexp", "Proc", "Date", "DateTime", "Rational", "Complex", NULL };
      buf_printf(b, " && sp_str_in_list(sp_poly_class_name(_t%d), (const char *const[]){", tv);
      for (int g = 0; G[g]; g++) if (root_guard_admits(c, oc, qm, G[g])) buf_printf(b, "\"%s\", ", G[g]);
      buf_puts(b, "NULL})");
    }
  }
  for (int i = 0; i < nown && !own_full; i++) buf_printf(b, " && _k%d != %d", tv, own[i]);
  buf_puts(b, ")");
  *first = 0;
}

/* poly receiver + a user protocol method (some user class defines qm):
   the analyze probe answers "SOME union member responds", which
   mis-decides per value -- a String member of String|UserClass would
   report true for the user's method and take the wrong branch. Emit a
   runtime check against the exact user classes that define qm; a
   builtin value (which cannot define a user protocol method) answers
   false. This mirrors the poly is_a? runtime cls_id check. */
static void emit_respond_to_poly_classes(Compiler *c, int id, int recv, TyKind rt, const char *qm,
                                         int argc, const int *argv, Buf *b) {
  const NodeTable *nt = c->nt;
  int tv = ++g_tmp;
  buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_expr(c, recv, b); buf_puts(b, "; ");
  /* The value's class as the poly dispatch keys it: a boxed builtin a
     reopening extended -- a Time is an OBJ box naming SP_BUILTIN_TIME,
     a String the string tag -- maps to the reopening's entry, where
     the plain cls_id never did (activesupport's Object#acts_like?
     asking a Time for acts_like_time? read false). A root class's
     method (a `class Object` reopening) is every value's. */
  buf_printf(b, "sp_int _k%d = ", tv);
  emit_poly_dispatch_key_now(c, tv, 1, 1, poly_exc_cand(c, qm), b);
  buf_puts(b, "; ");
  /* Bignum calls use separate copies of Integer methods, but the
     presence query uses Integer's visibility and definition order. */
  int ik = comp_core_class(c, CORE_INTEGER);
  if (ik >= 0) buf_printf(b, "if (_t%d.tag == SP_TAG_BIGINT) _k%d = %d; ", tv, tv, ik);
  /* an include_all only the run time knows: read once */
  NodeKind iak = argc >= 2 ? nt_kind(nt, argv[1]) : NK_TrueNode;
  int ia_once = argc >= 2 && iak != NK_TrueNode && iak != NK_FalseNode;
  if (ia_once) emit_boxed_respond_flag(c, tv, argv[1], 1, b);
  /* (the classes whose versions' cells answer, the plan's list: cplan_presence_list) */
  CplanPresList pl;
  int listed = cplan_presence_list(c, id, rt, &pl) && pl.form == PRL_BOXED;
  /* a nil the value holds answers by the program's NilClass (Object,
     Kernel) where it defines, undefines or hides the name: the
     builtin surface below does not know a private or undefined one.
     Where Object's arm in the list tells and NilClass has none of its
     own, nil answers there as every other value does */
  int oa = 0, onc = comp_core_class(c, CORE_NILCLASS);
  for (int i = 0; listed && i < pl.n; i++) oa |= pl.arm[i].cls >= 0 && pl.arm[i].cls == comp_core_class(c, CORE_OBJECT);
  if (!oa || (onc >= 0 && cplan_class_answers_ahead_of_object(c, id, onc, qm))) {
    int nil_prog = 0, nil_ans = cplan_nil_responds_static(c, id, qm, argc, argv, &nil_prog);
    if (nil_prog && (nil_ans != 2 || ia_once)) {
      buf_printf(b, "_t%d.tag == SP_TAG_NIL ? (sp_bool)(", tv);
      emit_nil_side_answer(nil_ans, tv, b);
      buf_puts(b, ") : ");
    }
  }
  if (listed) {
    char key[24];
    snprintf(key, sizeof key, "_k%d == ", tv);
    /* (Object's arm answers every value whose class has no method of the name ahead of Object's) */
    int oc = comp_core_class(c, CORE_OBJECT);
    for (int i = 0; i < pl.n; i++) {
      if (pl.arm[i].cls == oc && oc >= 0) {
        buf_puts(b, "(1");
        /* (a name a builtin class below Object has, Random's rand: that class's values answer by it first) */
        if (builtin_name_below_object(qm)) {
          buf_printf(b, " && !sp_poly_responds_builtin(_t%d, \"", tv);
          emit_c_escaped(b, qm);
          buf_puts(b, "\")");
        }
        for (int k = 0; k < c->nclasses; k++)
          if (k != oc && cplan_class_answers_ahead_of_object(c, id, k, qm)) buf_printf(b, " && _k%d != %d", tv, k);
        buf_puts(b, ") ? ");
      }
      else buf_printf(b, "%s%d ? ", key, pl.arm[i].cls);
      if (pl.all) {
        buf_printf(b, "_ia%d ? ", tv);
        emit_presence_answer(c, &pl.all[i], b);
        buf_puts(b, " : ");
      }
      emit_presence_answer(c, &pl.arm[i], b);
      buf_puts(b, " : ");
    }
  }
  buf_puts(b, "(");
  int first = 1, root_seen = 0, own[256], nown = 0, own_full = 0, hide[64], nhide = 0, uni_hid = object_public_method_name(qm), root_hid = 0;
  int xn;
  CplanExcArm *xr = cplan_exc_arms(c, -1, qm, EXC_CALL, -1, &xn);
  for (int k = 0; k < c->nclasses; k++) {
    int arm = 0;
    for (int i = 0; listed && i < pl.n; i++) arm |= pl.arm[i].cls == k;
    if (arm) continue;
    /* (an undef hides a root class's method from the class's values) */
    CplanPresence pr;
    PresenceKind pk = presence_at(c, id, k, CT_REACH, qm, &pr);
    /* (not where the record proves the class's method live at the call: the undef has not run yet) */
    if ((pr.undef && pk != PR_PRESENT) || cplan_builtin_removed(c, id, k, qm)) {
      if (nown < (int)(sizeof own / sizeof own[0])) own[nown++] = k; else own_full = 1;
      if (uni_hid && nhide < (int)(sizeof hide / sizeof hide[0])) hide[nhide++] = k;
      continue;
    }
    /* a universal name the class makes private or protected with no def: its values answer by the
       include_all alone, as a method of its own would */
    int kroot = c->classes[k].name && is_object_root(c->classes[k].name);
    int hid = (uni_hid || (c->classes[k].instantiated && class_builtin_ancestor_public(c, k, qm))) &&
              (c->classes[k].instantiated || kroot) && !pr.table && !pr.implied && pr.vis != SP_VIS_PUBLIC;
    if (hid && kroot) root_hid = 1;
    else if (hid && nhide < (int)(sizeof hide / sizeof hide[0])) hide[nhide++] = k;
    int nk = comp_native_binding_class(c, k, qm);
    int native = nk >= 0 && comp_native_method_find(c, nk, qm, 0, 0) >= 0;
    /* (the names the class carries without a method entry answer as they do on the typed receiver) */
    int has = (pk != PR_ABSENT && pr.table) || native || pr.implied || hid;
    /* a private or protected method, the program's own as much as a
       native one, answers only to a true include_all */
    int nonpublic = has && pr.vis != SP_VIS_PUBLIC;
    /* (...and one of Object's public names the class defines itself, `def to_s` with a `private :to_s`: the
       builtin surface below does not answer it for the class's values) */
    if (nonpublic && uni_hid && !hid && pk == PR_PRESENT && pr.table && !c->classes[k].is_singleton_of &&
        (c->classes[k].instantiated || c->classes[k].is_builtin_const) && nhide < (int)(sizeof hide / sizeof hide[0])) {
      /* (only where the record has the class's word in force at the call: a later `private :to_s`
         leaves the value's public method answering) */
      int framed = elab_plan_enter(c, id);
      LoadPoint lp = elab_point_of(c, id);
      int vat = elab_method_vis_at(c, k, qm, 0, lp);
      if (framed) elab_plan_leave(c);
      if (vat > SP_VIS_PUBLIC) hide[nhide++] = k;
    }
    /* an exception class with no method of its own for the name
       answers through a builtin reopening its runtime class is under */
    if (!has && (!xn || (!class_is_exc_subclass(c, k) && !class_is_exc_reopen(c, k)))) continue;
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
      if (!cplan_builtin_ancestor_def_ran(c, id, k, qm)) continue;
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
                   q ? " || " : "", tv, c->classes[xr[q].cls].name);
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
         until then (and in a #dup). Builtin subclasses key _k off
         sp_bsub_cls_fn above, so _k already holds the current class. */
      MethodLookup dl = { .def_class = -1 };
      int dk = cplan_method_target(c, -1, k, qm, CT_METHODS, &dl) >= 0 ? dl.def_class : -1;
      /* (one its class answers publicly too is answered whatever has run) */
      int up = dk >= 0 && c->classes[dk].is_singleton_of ? c->classes[dk].is_singleton_of - 1 : -1;
      CplanPresence upr = { 0 };
      if (up >= 0) cplan_table_presence(c, up, 0, qm, &upr);
      int above = up >= 0 && cplan_method_target(c, -1, up, qm, CT_METHODS, NULL) >= 0 && !upr.undef && upr.vis == SP_VIS_PUBLIC;
      if (up >= 0 && !above && !c->classes[dk].is_value_type) {
        char obj[24];
        Buf run = {0};
        snprintf(obj, sizeof obj, "_t%d.v.p", tv);
        int bits = emit_sg_name_run(c, k, qm, obj, &run);
        if (comp_ary_root(c, k) >= 0) {
          if (bits) buf_printf(b, "%s(_k%d == %d && %s)", first ? "" : " || ", tv, k, run.p);
          else buf_printf(b, "%s_k%d == %d", first ? "" : " || ", tv, k);
        }
        else
          buf_printf(b, "%s(_k%d == %d && sp_class_le((sp_Class){sp_obj_cls_id_of(_t%d.v.p)}, (sp_Class){%d})%s%s)",
                     first ? "" : " || ", tv, k, tv, dk, bits ? " && " : "", bits ? run.p : "");
        free(run.p);
      }
      else buf_printf(b, "%s_k%d == %d", first ? "" : " || ", tv, k);
    }
    first = 0;
  }
  free(xr);
  /* (a top-level def is Object's method too, public where a word makes it so: root_method_vis) */
  if (cplan_has_method(c, -1, -1, qm, CT_TOP)) root_seen = 1;
  if (root_seen)
    emit_respond_to_poly_root_term(c, id, qm, argc, iak, ia_once, tv, own, nown, own_full, &first, b);
  if (first) buf_puts(b, "0");
  /* a builtin member of the union cannot carry a user method, but it
     does have its own surface: Array really responds to :each. Ask
     the runtime rather than answering a flat false here (#3072). */
  buf_puts(b, ") || ");
  emit_literal_builtin_responds(c, id, tv, TY_POLY, qm, argc >= 2 && iak == NK_TrueNode,
                                ia_once, hide, nhide, root_hid, b);
  CplanPresList cvl;
  int cv = -1;
  if (class_value_arms(c, id, qm, &cvl, &cv)) { class_value_responds(c, &cvl, tv, b); cplan_presence_list_free(&cvl); }
  buf_puts(b, "; })");
  cplan_presence_list_free(&pl);
}

/* a class value the probe answers for: nil (the slot's own nil) responds
   to nothing, so the answer is the value's non-nilness */
static int emit_respond_to_class_probe(Compiler *c, int id, int recv, const char *qm, Buf *b) {
  int pyes = 0;
  if (!rt_probe_answer(c, id, &pyes) || !pyes) return 0;
  /* (a builtin class that undefines the name on its own side, as
     Integer does new, answers false: its id is told apart here) */
  int tk = ++g_tmp;
  buf_printf(b, "({ sp_Class _cl%d = ", tk); emit_expr(c, recv, b);
  buf_printf(b, "; !sp_class_nil_p(_cl%d)", tk);
  const BuiltinClass *br;
  for (int i = 0; (br = builtin_class_at(i)); i++)
    if (br->id && (br->flags & BC_CLASS) && builtin_singleton(br->name, qm, BSG_CHAIN).undefines)
      buf_printf(b, " && _cl%d.cls_id != %d", tk, br->id);
  /* (a program's reopening of one, unless it defines the name) */
  for (int k = 0; k < c->nclasses; k++)
    if (cplan_builtin_class_lacks_cmethod(c, k, qm)) buf_printf(b, " && _cl%d.cls_id != %d", tk, k);
  buf_puts(b, "; })");
  return 1;
}

static int emit_respond_to_query(Compiler *c, int id, Buf *b, int recv, int argc, const int *argv, TyKind rt) {
  const NodeTable *nt = c->nt;
  if (argc < 1 || cplan_respond_to_user_defined(c, id, recv)) return 0;
  const char *qm = vis_arg_name(nt, argv[0]);
  int boxed = repr_of(c, id).kind == RK_BOXED;
  if (!qm) {
    /* (a class or module value too -- a literal's, or a class-typed slot's:
       the key guard keeps it out of the classes' arms, and sp_class_value_responds
       answers its own methods and the Class/Module surface) */
    if (recv >= 0 && nt_kind(nt, argv[0]) != NK_SplatNode &&
        cplan_respond_to_runtime_reaches(c, id, rt)) {
      emit_respond_to_runtime_name(c, id, b, recv, argc, argv, NULL);
      return 1;
    }
    return 0;
  }
  /* main's singleton method, `def self.m` at the top level, made for sure
     by this point: main answers it (a public method) */
  if (argc <= 2 && (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) && cplan_runs_on_main(c, id)) {
    const LrDef *md = NULL;
    if (elab_main_singleton_at(c, qm, elab_point_of(c, id), &md) == ELAB_YES && md) {
      buf_puts(b, boxed ? "sp_box_bool(((void)(" : "(((void)(");
      if (argc >= 2) emit_expr_for_effect(c, argv[1], b); else buf_puts(b, "0");
      buf_puts(b, "), 1))");
      return 1;
    }
  }
  if (recv >= 0 && argc <= 2 && cplan_respond_to_guard_reaches(c, rt, qm)) {
    emit_respond_to_runtime_name(c, id, b, recv, argc, argv, qm);
    return 1;
  }
  /* main's def whose visibility only the run tells (a word under a condition, in a loop): every value
     answers by its cell, and a private one to a true include_all */
  const LocalVar *tg = recv >= 0 && argc <= 2 && !ty_is_object(rt) && !any_class_responds(c, qm)
                     ? cplan_top_def_cell(c, id, qm) : NULL;
  if (tg) {
    if (boxed) buf_puts(b, "sp_box_bool(");
    buf_puts(b, "((void)(");
    emit_expr_for_effect(c, recv, b);
    buf_puts(b, "), ");
    /* (the include_all argument runs once, after the receiver, whether or
       not the cell is public: the cell is read after it) */
    int ia = argc >= 2 ? ++g_tmp : 0;
    if (ia) { buf_printf(b, "({ int _ia%d = (", ia); emit_cond(c, argv[1], b); buf_puts(b, "); "); }
    buf_printf(b, repr_slot_kind(c, tg) == RK_BOXED ? "sp_poly_eq(gv_%s, sp_box_int(%dLL))" : "(gv_%s == %dLL)", tg->name, SP_VIS_PUBLIC);
    if (ia) buf_printf(b, " || _ia%d; })", ia);
    buf_puts(b, ")");
    if (boxed) buf_puts(b, ")");
    return 1;
  }
  if (recv >= 0 && rt == TY_EXCEPTION && emit_exc_respond_to(c, id, recv, qm, argc, argv, b)) return 1;
  if (recv >= 0 && rt == TY_BOOL && emit_respond_to_bool_recv(c, id, recv, qm, argc, argv, boxed, b)) return 1;
  if (emit_respond_to_object_cells(c, id, recv, rt, qm, argc, argv, b)) return 1;
  if (emit_respond_to_chain_cells(c, id, recv, rt, qm, argc, argv, b)) return 1;

  CplanRespondTo rto = cplan_respond_to_static(c, id, recv, rt, qm, argc, argv, -1);
  if (emit_respond_to_enum_subclass(c, id, recv, rt, qm, argc, argv, &rto, boxed, b)) return 1;
  if (emit_respond_to_static_ans(c, id, recv, rt, qm, argc, argv, &rto, boxed, b)) return 1;
  if (emit_respond_to_cells(c, id, recv, rt, qm, argc, argv, b)) return 1;
  if (emit_respond_to_builtin(c, id, recv, rt, qm, argc, argv, rto.split_flag, b)) return 1;
  /* a user object's include_all known only at run time, or one of
     Object's private methods (exit, puts) to a literal one where some
     class could answer otherwise: the run-time answer, which reads the
     flag and has Object's private methods for every value but a
     BasicObject one or one whose class undefines the name. A name an
     Object reopening defines or undefines is left to the arms below. */
  if (recv >= 0 && rt != TY_CLASS && argc >= 2 && !root_reopen_defines(c, id, qm) &&
      (nt_kind(nt, argv[1]) == NK_TrueNode ? object_private_method_name(qm)
                                           : ty_is_object(rt) && nt_kind(nt, argv[1]) != NK_FalseNode &&
                                             nt_kind(nt, argv[1]) != NK_NilNode) &&
      cplan_respond_to_runtime_reaches(c, id, rt)) {
    emit_respond_to_runtime_name(c, id, b, recv, argc, argv, qm);
    return 1;
  }
  /* a subclass instance the receiver may hold answers by its own class */
  if (rto.by_cls >= 0) {
    if (boxed) buf_puts(b, "sp_box_bool(");
    emit_respond_to_by_cls(c, id, recv, rto.by_cls, rto.nil_obj, qm, argc, argv, b);
    if (boxed) buf_puts(b, ")");
    return 1;
  }
  /* an exception whose class may be one that defines the name */
  if (rto.exc) {
    if (boxed) buf_puts(b, "sp_box_bool(");
    emit_respond_to_exc_cls(c, id, recv, qm, argc, argv, b);
    if (boxed) buf_puts(b, ")");
    return 1;
  }
  /* the runtime answers: a Range value's builtin surface (the probe has
     no reading for it, #3619), an IO (the handle knows its kind), and a
     poly receiver. An Enumerator's next, peek, next_values, peek_values
     and feed (cplan_respond_to_static): a chain or a product has none of
     them (only those names: any other the answer above leaves open is the
     run time's; an include_all that acts runs once, after the receiver). */
  if (recv >= 0 && rt == TY_ENUMERATOR && cplan_is_enum_cursor_name(qm)) {
    int tv = ++g_tmp;
    buf_printf(b, boxed ? "sp_box_bool(({ sp_Enumerator *_t%d = " : "({ sp_Enumerator *_t%d = ", tv);
    emit_expr(c, recv, b);
    if (argc >= 2 && !order_operand_inert(c, id, argv[1], 0)) {
      buf_puts(b, "; "); emit_gc_root_tmp(c, TY_ENUMERATOR, tv, b); buf_puts(b, " (void)(");
      emit_expr_for_effect(c, argv[1], b); buf_puts(b, ")");
    }
    buf_printf(b, "; sp_enum_has_external_cursor(_t%d); })", tv);
    if (boxed) buf_puts(b, ")");
    return 1;
  }
  if (recv >= 0 && (rt == TY_RANGE || rt == TY_FLOAT_RANGE || rt == TY_STR_RANGE || rt == TY_IO)) {
    int tv = ++g_tmp;
    NodeKind iak = argc >= 2 ? nt_kind(nt, argv[1]) : NK_FalseNode;
    int ia_once = rt == TY_IO && argc >= 2 &&
                  iak != NK_TrueNode && iak != NK_FalseNode && iak != NK_NilNode;
    int ia_effect = !ia_once && argc >= 2 && !order_operand_inert(c, id, argv[1], 0);
    if (boxed) buf_puts(b, "sp_box_bool(");
    buf_printf(b, "({ sp_RbVal _t%d = ", tv);
    emit_boxed(c, recv, b);
    buf_puts(b, "; ");
    if (ia_once || ia_effect) emit_boxed_respond_flag(c, tv, argv[1], ia_once, b);
    emit_literal_builtin_responds(c, id, tv, rt, qm, iak == NK_TrueNode,
                                  ia_once, NULL, 0, 0, b);
    buf_puts(b, "; })");
    if (boxed) buf_puts(b, ")");
    return 1;
  }
  if (recv >= 0) {
    /* a public top-level def is Object's public method: every value a boxed receiver may hold
       answers it (no class of the program has one of the name) */
    if (ty_is_untyped(rt) && !any_class_responds(c, qm) &&
        cplan_top_def_vis(c, id, qm) == SP_VIS_PUBLIC) {
      buf_puts(b, boxed ? "sp_box_bool(((void)(" : "(((void)(");
      emit_expr_for_effect(c, recv, b);
      /* (the include_all argument runs, after the receiver, though the answer is true either way) */
      if (argc >= 2) { buf_puts(b, "), ("); emit_expr_for_effect(c, argv[1], b); }
      buf_puts(b, "), 1))");
      return 1;
    }
    if (emit_respond_to_poly_builtin(c, id, recv, rt, qm, argc, argv, b)) return 1;
    if (ty_is_untyped(rt) && any_class_responds(c, qm)) {
      emit_respond_to_poly_classes(c, id, recv, rt, qm, argc, argv, b);
      return 1;
    }
  }
  /* a class value: its probe is typed when any class has the method (a
     class method of one, `def self.m`), so only the run time tells which
     class the value holds and whether that one has it. Asked by the
     value's class, as a name read at run time is. */
  if (recv >= 0 && rt == TY_CLASS && cplan_respond_to_runtime_reaches(c, id, rt)) {
    emit_respond_to_runtime_name(c, id, b, recv, argc, argv, NULL);
    return 1;
  }
  if (recv >= 0 && rt == TY_CLASS && emit_respond_to_class_probe(c, id, recv, qm, b)) return 1;
  return 0;
}

/* A query on self in a class method that takes its class for its lists and queries alone: where a class it may run on
   gives a method it inherits a visibility word, and the query may run before the word, the superclass's visibility. */
static void md_later_word_arms(Compiler *c, int id, int recv, int mask, const char *key, Buf *b) {
  const Scope *s = comp_scope_of(c, id);
  if ((recv >= 0 && nt_kind(c->nt, recv) != NK_SelfNode) || !s || !s->is_cmethod || s->class_id < 0 ||
      cmethod_takes_self_cls(c, s) != CM_SELF_LIST) return;
  CplanLaterWord *lw = NULL;
  int n = cplan_query_later_words(c, id, s->class_id, mask, &lw);
  for (int i = 0; i < n; i++) {
    buf_printf(b, "%s%d && _md_inherit && sp_str_eq_cstr(_md_name, ", key, lw[i].cls);
    emit_str_literal(b, lw[i].name);
    buf_printf(b, ") ? %d : ", lw[i].ans);
  }
  free(lw);
}
static int emit_method_defined_query(Compiler *c, int id, Buf *b, const char *name, int recv,
                                     int argc, const int *argv, TyKind rt) {
  const NodeTable *nt = c->nt;
  /* Class.{,public_,private_,protected_}method_defined?(:m[, inherit]):
     compile-time decided from the class's recorded method table (instance
     methods + attr readers/writers) filtered by visibility. `method_defined?`
     matches public+protected (not private); the prefixed forms match exactly
     one visibility. inherit=false restricts the lookup to own definitions. */
  int md_mask = method_defined_vis_mask(name), md_family = md_mask != 0;
  /* an object whose class defines the name itself (an options object's
     accessor) answers through that method, as its const_get does; so does one of several classes that all do */
  if (!md_family || (recv >= 0 && (obj_defines_own(c, id, recv, name) || cplan_recv_all_own(c, id, name)))) return 0;
  /* bare or `self.` method_defined? in a class body: respect any singleton override */
  int md_body = (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) ? self_class_body(c, id) : -1;
  if (md_family && md_body >= 0 && elab_method_at(c, md_body, name, 1, elab_point_of(c, id), NULL) != ELAB_NO)
    md_family = 0;
  /* A gathered flag is known only after expansion. */
  int md_inherit = -1;
  /* a constant defined nowhere: its NameError, before any argument runs */
  if (md_family && recv >= 0 && const_read_raises(c, recv)) {
    buf_puts(b, "((void)("); emit_expr(c, recv, b);
    buf_printf(b, "), %s)", raise_tail_value_node(c, id));
    return 1;
  }
  if (md_family && argc >= 1 && (argc <= 2 || nt_argv_has_splat(nt, argv + 1, argc - 1) || nt_argv_kwh(nt, argv, argc) >= 0)) {
    int inherit_lit = argc == 1 ? 1 : -1;
    if (argc == 2) {
      NodeKind ik = nt_kind(nt, argv[1]);
      if (ik == NK_FalseNode || ik == NK_NilNode) inherit_lit = 0;
      else if (ik == NK_TrueNode) inherit_lit = 1;
    }
    if (refl_md_literal_call(nt, recv, argv[0])) {
      const char *qm = vis_arg_name(nt, argv[0]);
      if (qm && emit_literal_method_defined(c, id, b, recv, qm, inherit_lit, argc, argv, md_mask)) return 1;
    }
    if (nt_kind(nt, argv[0]) != NK_SplatNode) md_inherit = inherit_lit;
  }
  /* (with no argument at all, a class's ArgumentError for the count) */
  if (md_family && argc == 0 && recv >= 0) {
    int r = ++g_tmp;
    int boxed = repr_of(c, id).kind == RK_BOXED;
    buf_puts(b, "({ ");
    emit_root_boxed_node(c, recv, r, " ", b);
    buf_printf(b, "if (_t%d.tag != SP_TAG_CLASS) sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)); sp_arity_check(0, 1, 2, NULL); %s; })",
               r, c_lit_text(name), r, boxed ? "sp_box_nil()" : "0");
    return 1;
  }
  if (md_family && argc >= 1) {
    Scope *encl = comp_scope_of(c, id);
    const char *self_cls = NULL;
    char selfbuf[48];
    if (recv < 0 && encl) {
      self_cls = scope_self_cls_text(c, encl, selfbuf, sizeof selfbuf);
    }
    if (recv < 0 && !self_cls && md_body >= 0) {
      snprintf(selfbuf, sizeof selfbuf, "((sp_Class){%d})", md_body);
      self_cls = selfbuf;
    }
    if ((recv >= 0 || self_cls) &&
        !refl_md_literal_call(nt, recv, argv[0])) {
      int mask = md_mask, t = 0;
      /* the answer is a C int; where the call's value is boxed (a program method
         of the name beside this one lets the dispatch answer anything), box it */
      int boxed = repr_of(c, id).kind == RK_BOXED;
      if (boxed) buf_puts(b, "sp_box_bool(");
      buf_puts(b, "({ ");
      t = emit_method_query_operands(c, b, recv, self_cls, name, argc, argv);
      /* The site's cells and load-point facts describe the unedited
         method table. The runtime log has precedence over either. */
      buf_printf(b, "sp_refl_method_defined(_c%d, _md_name, %d, _md_inherit, ", t, nt_int(nt, id, "md_def_only", 0) ? mask | 8 : mask);
      CplanPresList pl;
      char cn[24];
      snprintf(cn, sizeof cn, "_c%d", t);
      char key[96], ck[64];
      snprintf(key, sizeof key, "!sp_class_sclass_p(_c%d) && %s == ", t, class_value_key(c, -1, cn, ck, sizeof ck));
      if (cplan_presence_list(c, id, rt, &pl)) {
        emit_presence_arms(c, &pl, key, b);
        cplan_presence_list_free(&pl);
      } else md_site_vis_arms(c, id, recv, md_inherit, mask, cn, b);
      md_later_word_arms(c, id, recv, mask, key, b);
      buf_puts(b, "-1); })");
      if (boxed) buf_puts(b, ")");
      return 1;
    }
  }
  if (md_family) {
    unsupported(c, id, "method_defined? (needs a compile-time-known class and literal method name)");
    return 1;
  }
  return 0;
}

/* The segment of literal NM no constant can have: NM itself, or the last of a
   path whose scope class CLS has (`"D::z"`); NULL for a possible name. */
static const char *const_get_wrong_segment(Compiler *c, int cls, const char *nm) {
  if (!const_initial_ok(nm) || const_name_is_wrong(nm)) return nm;
  const char *last = NULL;
  for (const char *p = strstr(nm, "::"); p; p = strstr(p + 2, "::")) last = p;
  if (!last || last == nm || !last[2] || !const_name_is_wrong(last + 2)) return NULL;
  char *scope = sp_xmalloc((size_t)(last - nm) + 1);
  memcpy(scope, nm, (size_t)(last - nm));
  scope[last - nm] = 0;
  int has = const_defined_from(c, cls, scope);
  free(scope);
  return has ? last + 2 : NULL;
}

/* The program's side of the constants set under a computed name, sp_RtConstProg: what the source says of each
   constant name (the rows, by name), and the class tests */
typedef struct { const char *name; int kind, cls; } RtcRow;
static int rtc_row_cmp(const void *a, const void *b) {
  const RtcRow *x = a, *y = b;
  int d = strcmp(x->name, y->name);
  if (d) return d;
  return x->kind != y->kind ? (x->kind < y->kind ? -1 : 1) : (x->cls > y->cls) - (x->cls < y->cls);
}
enum { RTC_OWN, RTC_SCOPE, RTC_BELOW, RTC_OBJECT, RTC_META, RTC_ANY };
typedef struct { RtcRow *v; int n, cap; } RtcRows;
static void rtc_row(RtcRows *r, const char *name, int kind, int cls) {
  if (r->n == r->cap) r->v = sp_xrealloc(r->v, sizeof *r->v * (size_t)(r->cap = r->cap ? r->cap * 2 : 256));
  r->v[r->n++] = (RtcRow){ name, kind, cls };
}
/* the class or module constant node cn names, a builtin's id where the program opens none; 0 with *no where unknown */
static int rtc_class_of(Compiler *c, int cn, int *no) {
  *no = 0;
  if (cn >= 0 && nt_is_const_ref_kind(nt_kind(c->nt, cn))) {
    int k = const_node_class_index(c, cn);
    if (k >= 0) return k;
    const char *bn = const_node_builtin_name(c, cn);
    if (bn && builtin_class_id(bn)) return builtin_class_id(bn);
  }
  *no = 1;
  return 0;
}
static void rtc_rows_fill(Compiler *c, RtcRows *r) {
  const NodeTable *nt = c->nt;
  int object = builtin_class_id("Object"), core = comp_core_class(c, CORE_OBJECT);
  if (core >= 0) object = core;
  for (int k = 0; k < c->nclasses; k++) {
    const char *rn = class_ruby_name(c, k), *leaf = rn ? strrchr(rn, ':') : NULL;
    if (!rn || c->classes[k].is_builtin_const) continue;
    int in = leaf ? c->classes[k].enclosing_class : object;
    if (leaf && in < 0) rtc_row(r, leaf + 1, RTC_ANY, 0);   /* (under a class the table lacks) */
    else rtc_row(r, leaf ? leaf + 1 : rn, RTC_OWN, in);
  }
  int nk = 0;
  const NodeKind *kinds = elab_const_write_kinds(&nk);
  for (int i = 0; i < nk; i++)
    NT_FOREACH_KIND(nt, kinds[i], w) {
      int t = nt_ref(nt, w, "target");
      if (nt_is_class_or_mod_kind(kinds[i])) t = nt_ref(nt, w, "constant_path");
      const char *nm = nt_str(nt, t >= 0 ? t : w, "name");
      if (!nm) continue;
      int own = elab_const_write_owner(c, w);
      if (own < 0 && t >= 0) own = elab_const_write_owner(c, t);
      const char *leaf = strrchr(nm, ':');
      if (leaf) nm = leaf + 1;
      if (own >= 0) rtc_row(r, nm, RTC_OWN, own);
      else if (const_name_resolves_top_level(c, nm)) rtc_row(r, nm, RTC_OWN, object);
      else if (!nt_is_class_or_mod_kind(kinds[i])) rtc_row(r, nm, RTC_ANY, 0);
    }
  for (int i = 0; i < c->n_rtc_reads; i++) {
    const struct RtConstRead *d = &c->rtc_reads[i];
    int no = 0;
    if (d->parent == -3) { rtc_row(r, d->name, RTC_ANY, 0); continue; }
    if (d->parent == -1) { rtc_row(r, d->name, RTC_BELOW, object); continue; }
    if (d->parent >= 0) {
      int k = rtc_class_of(c, d->parent, &no);
      rtc_row(r, d->name, no ? RTC_ANY : RTC_BELOW, k);
      continue;
    }
    rtc_row(r, d->name, RTC_OBJECT, 0);
    if (d->parent == -4) rtc_row(r, d->name, RTC_META, 0);
    int first = 1;
    for (int h = d->body; h >= 0 && h < c->rtc_nup; h = c->rtc_up[h], first = 0) {
      int k = rtc_class_of(c, nt_ref(nt, h, "constant_path"), &no);
      rtc_row(r, d->name, no ? RTC_ANY : first ? RTC_BELOW : RTC_SCOPE, k);
    }
  }
}
static void rtc_make(Compiler *c, void *ud, const char *fname, Buf *proto, Buf *def) {
  (void)ud;
  static const char *const KIND[] = { "OWN", "SCOPE", "BELOW", "OBJECT", "META", "ANY" };
  RtcRows r = {0};
  rtc_rows_fill(c, &r);
  if (r.n) qsort(r.v, (size_t)r.n, sizeof *r.v, rtc_row_cmp);
  buf_printf(proto, "static SP_UNUSED const sp_RtConstProg *sp_pd_%s(void);\n", fname);
  buf_puts(def, "/* the constants set under a computed name: what the source says of each name (lib/sp_rtconst.h) */\n"
                "static const sp_RtConstRow sp_rtconst_row[] = {\n");
  int n = 0;
  for (int i = 0; i < r.n; i++) {
    if (i && !rtc_row_cmp(&r.v[i - 1], &r.v[i])) continue;
    buf_puts(def, " {\""); emit_c_escaped(def, r.v[i].name);
    buf_printf(def, "\", SP_RTC_%s, %d},%s", KIND[r.v[i].kind], r.v[i].cls, ++n % 4 ? "" : "\n");
  }
  free(r.v);
  buf_puts(def, " {\"\", SP_RTC_ANY, 0} };\n");
  Buf ob = {0, 0, 0};
  emit_builtin_class_value(c, "Object", &ob);
  buf_printf(def, "static sp_bool sp_rtconst_p_eq(sp_Class a, sp_Class b) { return sp_class_eq(a, b); }\n"
                  "static sp_bool sp_rtconst_p_object(sp_Class k) { return sp_class_eq(k, %s); }\n"
                  "static sp_bool sp_rtconst_p_module(sp_Class k) { return sp_class_is_module_val(k) != 0; }\n"
                  "static sp_bool sp_rtconst_p_boot(const char *n) { return sp_pd_%s(n) != 0; }\n", ob.p, cg_boot_name_fn(c));
  free(ob.p);
  buf_printf(def, "static sp_bool sp_rtconst_p_builtin(sp_Class k, const char *n) { sp_RbVal v; return sp_pd_%s(k, n, 0, 1, &v) != 0; }\n",
             builtin_const_table_fn(c));
  buf_printf(def, "static sp_bool sp_rtconst_p_lacks(sp_Class k) { return %s; }\n",
             c->has_anonymous_classes ? "sp_class_lacks_name(k) != 0" : "!sp_class_name_or_nil(k)");
  buf_printf(def, "static const sp_RtConstProg *sp_pd_%s(void) {\n"
                  "  static const sp_RtConstProg pg = { sp_rtconst_row, %d, sp_rtconst_p_eq, sp_rtconst_p_object,\n"
                  "    sp_rtconst_p_module, sp_class_ancestors, sp_rtconst_p_boot, sp_rtconst_p_builtin, sp_rtconst_p_lacks, %s };\n"
                  "  return &pg;\n}\n", fname, n, c->has_anonymous_classes ? "sp_class_assign_name" : "NULL");
}
const char *rtconst_prog_fn(Compiler *c) { return pd_helper(c, "rtconst", rtc_make, NULL); }
/* Module#constants: the names set on class cls (C text) at run time, after the static ones in _t<ta> */
void emit_rtconst_list(Compiler *c, int ta, const char *cls, int inherit, Buf *b) {
  if (g_cgp.uses_rtconst)
    buf_printf(b, " sp_rtconst_list(sp_pd_%s(), _t%d, %s, %d);", rtconst_prog_fn(c), ta, cls, inherit != 0);
}

static int emit_const_set_call(Compiler *c, int id, Buf *b, int recv, int argc, const int *argv) {
  if (recv >= 0 && argc == 2) {
    const char *cs_qm = vis_arg_name(c->nt, argv[0]);
    if (cs_qm && const_name_is_wrong(cs_qm)) {
      /* a literal name that is no constant's (`const_set(:zz, 1)`) is CRuby's
         NameError where the call runs, after its operands */
      int r = ++g_tmp, v = ++g_tmp;
      int boxed = repr_of(c, id).kind == RK_BOXED;
      buf_puts(b, "({ ");
      emit_root_boxed_node(c, recv, r, " ", b);
      buf_printf(b, "(void)_t%d; __auto_type _t%d = ", r, v);
      if (boxed) emit_boxed(c, argv[1], b); else emit_expr(c, argv[1], b);
      buf_printf(b, "; sp_exc_stage_recv(_t%d); ", r);
      emit_const_wrong_name_stage(c, argv[0], cs_qm, 1, b);
      buf_puts(b, "; sp_raise_cls(\"NameError\", ");
      Buf mb; memset(&mb, 0, sizeof mb);
      buf_printf(&mb, "wrong constant name %s", cs_qm);
      emit_str_literal(b, mb.p);
      free(mb.p);
      buf_printf(b, "); _t%d; })", v);
      return 1;
    }
    if (cs_qm) {
      /* The load stage made the call on a constant naming a class or module
         of the program a constant write (desugar_const_set_write); the call
         plan refuses one left whose owner is not known (const_set_slot) */
      refuse_from_plan(c, id, CRF_LIMIT, "refuse-limit");
      const char *cs_key;
      const_set_slot(c, id, cs_qm, &cs_key);
      HolderRef ch;
      LocalVar *cv = holder_const(c, -1, cs_key, &ch) ? ch.lv : NULL;
      TyKind cs_vt = repr_as_ty(c, argv[1]);
      TyKind cv_st = ch.r.as_ty;
      int cs_hdl = ch.r.handle && cs_vt == TY_STRING;
      if (cv && cv_st != TY_UNKNOWN && (cs_vt == cv_st || cs_hdl)) {
        /* a receiver known only at run time may be a class that is not the
           constant's owner, whose own N has no storage: setting the owner's
           would answer wrong */
        int own = const_set_owner_to_check(c, id, cs_qm, cs_key), v = 0;
        if (own != -2) {
          /* (the receiver, then the value, as CRuby evaluates the call's operands, and then the checks; a value that
             is not stored is still evaluated) */
          int r = ++g_tmp;
          v = ++g_tmp;
          buf_puts(b, "({ ");
          emit_root_boxed_node(c, recv, r, " ", b);
          buf_printf(b, "__typeof__(cst_%s) _t%d = ", cs_key, v);
          if (cs_hdl) emit_strbuf_handle_of(c, argv[1], b);
          else emit_expr(c, argv[1], b);
          buf_puts(b, "; ");
          buf_printf(b, "if (_t%d.tag != SP_TAG_CLASS) sp_raise_nomethod(sp_nomethod_msg_args(\"const_set\", _t%d, 0, NULL)); "
                        "if (!sp_class_eq(sp_unbox_class(_t%d), ", r, r, r);
          if (own >= 0) buf_printf(b, "((sp_Class){%d})", own);
          else buf_puts(b, "sp_unbox_class(sp_box_class_name(\"Object\"))");
          buf_printf(b, ")) sp_raise_cls(\"NotImplementedError\", \"const_set(:%s, ...) on a class or module other than "
                        "the one the program defines %s in is not supported\"); ", cs_qm, cs_qm);
        }
        buf_printf(b, "(cst_%s = ", cs_key);
        if (own != -2) buf_printf(b, "_t%d", v);
        else if (cs_hdl) emit_strbuf_handle_of(c, argv[1], b);
        else emit_expr(c, argv[1], b);
        if (const_has_flag(cv)) buf_printf(b, ", cst_%s__set = 1", cs_key);
        buf_printf(b, ", cst_%s)", cs_key);
        if (own != -2) buf_puts(b, "; })");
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
                 ty_name(cv->type), ty_name(repr_as_ty(c, argv[1])));
      unsupported_feature(c, id, csbuf);
    }
    TyKind crt = repr_as_ty(c, recv);
    if (!cs_qm && nt_kind(c->nt, argv[0]) != NK_SplatNode && (crt == TY_CLASS || nt_is_const_ref_kind(nt_kind(c->nt, recv)))) {
      /* a name only the run gives, on a class or module: the run time's table takes it (lib/sp_rtconst.h) */
      int r = ++g_tmp, n = ++g_tmp, v = ++g_tmp;
      int boxed = repr_of(c, id).kind == RK_BOXED;
      buf_puts(b, "({ ");
      emit_root_boxed_node(c, recv, r, " ", b);
      buf_printf(b, "(void)_t%d; sp_RbVal _t%d = ", r, n);
      emit_boxed(c, argv[0], b);
      buf_printf(b, "; __auto_type _t%d = ", v);
      if (boxed) emit_boxed(c, argv[1], b); else emit_expr(c, argv[1], b);
      if (!g_cgp.uses_rtconst || !rtconst_call(c, id)) {
        buf_printf(b, "; sp_raise_cls(\"NotImplementedError\", \"spinel: const_set of a name known only at run time on a class value, "
                      "beside a const_set the program defines, is not supported; see docs/limitations.md\"); _t%d; })", v);
        return 1;
      }
      buf_printf(b, "; sp_rtconst_set(sp_pd_%s(), _t%d, _t%d, ", rtconst_prog_fn(c), r, n);
      char vt[24]; snprintf(vt, sizeof vt, "_t%d", v);
      if (boxed) buf_puts(b, vt); else emit_boxed_text(c, repr_as_ty(c, argv[1]), vt, b);
      buf_printf(b, "); _t%d; })", v);
      return 1;
    }
  }
  return 0;
}

/* const_get or const_defined? with a literal name on a receiver that is a singleton class: `X.singleton_class`
   (static), or a local of a class value (which may hold one). A name the program sets in a `class << X` body is
   read from the class's own table here, which does not hold it: refused. For a static singleton receiver other than
   `X.singleton_class` (emit_sclass_const_reflect), or a name a singleton class's ancestors may hold, a const_get of a
   name the program sets on a class is refused too, as the lookup answers that class's constant. A written
   `X.const_get(:N, false)` of a name set only in a `class << X` body is refused as well (CRuby: NameError). */
static int sclass_const_inherited_maybe(Compiler *c, const char *n);
static void refuse_sclass_const_reflect(Compiler *c, int id, int recv, const char *cn, int get, int own_flag) {
  if (!cn || recv < 0) return;
  const int stat = sclass_value_call(c, recv);
  const int rewritten = own_flag && nt_is_const_ref_kind(nt_kind(c->nt, recv));
  if (!stat && !rewritten && !(nt_kind(c->nt, recv) == NK_LocalVariableReadNode && repr_as_ty(c, recv) == TY_CLASS)) return;
  int on_singleton = 0, on_class = 0;
  NT_FOREACH_KIND(c->nt, NK_ConstantWriteNode, w) {
    const char *wn = nt_str(c->nt, w, "name");
    if (!wn || !sp_streq(wn, cn)) continue;
    if (elab_const_write_on_singleton(c, w)) on_singleton = 1;
    else on_class = 1;
  }
  if (on_singleton && (stat || rewritten || !on_class))
    unsupported(c, id, get
      ? "const_get of a constant that `class << self` sets (the singleton class's constant is not read yet)"
      : "const_defined? of a constant that `class << self` sets (the singleton class's constant is not read yet)");
  int x = stat ? nt_ref(c->nt, recv, "receiver") : -1;
  /* (emit_sclass_const_reflect answers `X.singleton_class` for a name no ancestor of a singleton class holds) */
  if (stat && get && on_class && (sclass_const_inherited_maybe(c, cn) || x < 0 || !nt_is_const_ref_kind(nt_kind(c->nt, x)))) unsupported(c, id, "const_get of a constant the singleton class does not hold (the class's own constant is read instead)");
}

/* Could a singleton class's inherited lookup (Class, Module, Object, Kernel, BasicObject) find name? */
static int sclass_const_inherited_maybe(Compiler *c, const char *n) {
  return const_defined_top_level(c, n) || is_runtime_const_name(n) || comp_is_wellknown_const(n) || is_builtin_class_name(n) ||
         is_builtin_module_const_name(n) || is_builtin_exception_name(n) ||
         builtin_scoped_const_type(c, -1, "Object", n) != TY_UNKNOWN || builtin_scoped_const_type(c, -1, "Module", n) != TY_UNKNOWN ||
         builtin_scoped_const_type(c, -1, "Kernel", n) != TY_UNKNOWN || builtin_scoped_const_type(c, -1, "Class", n) != TY_UNKNOWN;
}
/* const_get or const_defined? of a literal name on `X.singleton_class`: the singleton class's own table holds no
   name but one a `class << X` body sets (refused before this, refuse_sclass_const_reflect), so the own-only search
   misses, and so does the inherited one for a name no ancestor of a singleton class can hold: NameError or false. */
static int emit_sclass_const_reflect(Compiler *c, int id, Buf *b, int recv, int argc, const int *argv, int get) {
  const NodeTable *nt = c->nt;
  if (recv < 0 || argc < 1 || argc > 2 || !sclass_value_call(c, recv)) return 0;
  int x = nt_ref(nt, recv, "receiver");
  const char *qm = vis_arg_name(nt, argv[0]);
  /* (const_defined? needs no name of X: `self.singleton_class` in a class body too) */
  if (x < 0 || !(nt_is_const_ref_kind(nt_kind(nt, x)) || (!get && nt_kind(nt, x) == NK_SelfNode)) || !qm || const_name_is_wrong(qm)) return 0;
  int own = argc == 2 && nt_kind(nt, argv[1]) == NK_FalseNode;
  if (argc == 2 && !own && nt_kind(nt, argv[1]) != NK_TrueNode) return 0;
  if (!own && sclass_const_inherited_maybe(c, qm)) return 0;
  if (!get) { buf_puts(b, "0"); return 1; }
  int t = ++g_tmp;
  buf_printf(b, "({ sp_Class _sx%d = ", t);
  emit_expr(c, x, b);
  buf_printf(b, "; sp_raise_cls(\"NameError\", sp_sprintf(\"uninitialized constant #<Class:%%s>::%s\", sp_class_to_s(_sx%d))); ", c_fmt_text(qm), t);
  TyKind rt = repr_as_ty(c, id);
  if (rt == TY_POLY) buf_puts(b, "sp_box_nil(); })");
  else buf_printf(b, "(%s){0}; })", c_type_name(rt));
  return 1;
}

static int emit_const_get_call(Compiler *c, int id, Buf *b, int recv, int argc, const int *argv) {
  const NodeTable *nt = c->nt;
  if (emit_sclass_const_reflect(c, id, b, recv, argc, argv, 1)) return 1;
  if (recv >= 0 && argc >= 1 && !obj_defines_own(c, id, recv, "const_get")) {
    const char *cg_qm = vis_arg_name(nt, argv[0]);
    const char *cg_io = const_get_io_const(c, recv, argv, argc, cg_qm);
    if (cg_io) {
      Buf vb = {0};
      emit_builtin_scoped_const(c, -1, cg_io, cg_qm, &vb);
      emit_boxed_text(c, builtin_scoped_const_type(c, -1, cg_io, cg_qm), vb.p, b);
      free(vb.p);
      return 1;
    }
    /* const_get(name, false) searches only the receiver's own constants */
    int cg_own = 0;
    int cg_rk = cg_qm ? const_get_recv_class_for(c, id, recv, cg_qm) : CG_NONE;
    const char *cg_builtin = const_get_builtin_name(c, cg_rk, cg_qm, 0);
    int cg_own_miss = cg_qm && !cg_builtin && cg_rk != CG_NONE && !const_owned_by_class(c, cg_rk, cg_qm) && !builtin_io_const_own(c, recv, cg_qm);
    if (cg_qm && const_get_own_arg(c, recv, argv, argc, cg_qm, cg_rk)) {
      if (cg_own_miss) cg_own = 1;
    }
    /* a flag only the run time knows (a local or a parameter holding
       false): a falsy one is the own-only search, which misses here, and a
       truthy one the inherited lookup, written as the one-argument call */
    if (cg_own_miss && argc == 2 && !const_flag_literal(nt_kind(nt, argv[1]))) {
      buf_puts(b, "({ if (!("); emit_cond(c, argv[1], b); buf_puts(b, ")) (void)");
      emit_const_get_own_miss(c, recv, argv[0], cg_qm, b);
      buf_puts(b, "; ");
      emit_const_get_call(c, id, b, recv, 1, argv);
      buf_puts(b, "; })");
      return 1;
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
      TyKind rt0 = repr_as_ty(c, recv);
      int dflt = -1;
      if (rk0 != NK_ConstantReadNode && rk0 != NK_ConstantPathNode && rk0 != NK_SelfNode &&
          (rt0 == TY_CLASS || rt0 == TY_POLY) && !const_get_resolve(c, const_root_class(c), cg_qm, &dflt)) {
        /* each module's answer, by class index; any value constant gives up */
        int *cks = sp_xcalloc(c->nclasses > 0 ? c->nclasses : 1, sizeof *cks);
        int any = 0, allcls = 1, miss = dflt < 0;
        const_get_leaves_begin(c);
        for (int k = 0; k < c->nclasses; k++) {
          cks[k] = dflt;
          if (!c->classes[k].name) continue;
          if (const_get_resolve(c, k, cg_qm, &cks[k])) { allcls = 0; break; }
          /* (a constant the body of a reopened Object sets, which the walk of k's own ancestors leaves out) */
          if (cks[k] < 0 && !class_below_object(c, k)) cks[k] = dflt;
          if (cks[k] < 0) miss = 1;
          if (cks[k] != dflt) any = 1;
        }
        const_get_leaves_end();
        if (any && allcls) {
          int t = ++g_tmp;
          int boxed = repr_as_ty(c, id) != TY_CLASS;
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
             the literal rule below does -- but for Object */
          if (miss && g_cg.arm.cget_miss) {
            buf_printf(b, "if (_ck%d < 0) goto _cgmiss%d; ", t, g_cg.arm.cget_miss);
            g_cg.arm.cget_miss = 0;   /* (the receiver's const_missing, as in emit_const_get_guard) */
          }
          else if (miss) {
            buf_printf(b, "if (_ck%d < 0) { const char *_cn%d = sp_class_to_s(_cr%d); "
                          "sp_exc_stage_recv(sp_box_class(_cr%d)); "
                          "if (strcmp(_cn%d, \"Object\") == 0) "
                          "sp_raise_cls(\"NameError\", \"uninitialized constant %s\"); "
                          "else sp_raise_cls(\"NameError\", sp_sprintf(\"uninitialized constant %%s::%s\", _cn%d)); } ",
                       t, t, t, t, t, c_lit_text(cg_qm), c_fmt_text(cg_qm), t);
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
      /* a constant only an include that may not run brings (`include Base if c`):
         the module's, where the run says the include ran, else NameError */
      int cg_mm = cg_inherit && cg_rk >= 0 && cg_rk < c->nclasses ? class_const_by_may_mixin(c, cg_rk, cg_qm) : -1;
      const char *cg_key = const_get_resolve_at(c, id, cg_mm >= 0 ? cg_mm : cg_rk, cg_qm, &cg_cls);
      int cg_mg = cg_mm >= 0 && (cg_key || cg_cls >= 0);
      if (cg_mg) {
        const char *cgq = class_ruby_name(c, cg_rk);
        buf_printf(b, "((sp_class_le((sp_Class){%d}, (sp_Class){%d}) ? (void)0 : sp_raise_cls(\"NameError\", \"uninitialized constant %s%s%s\")), ",
                   cg_rk, cg_mm, cgq ? cgq : "", cgq ? "::" : "", cg_qm);
      }
      if (cg_key) {
        HolderRef cgh;
        LocalVar *cgv = holder_const(c, -1, cg_key, &cgh) ? cgh.lv : NULL;
        int library = cgv && const_get_library_choice(c, cg_rk, cg_qm, cg_inherit);
        int cg_guard = library || const_get_value_guard(c, recv, cg_rk, cg_qm, cg_key, cg_inherit);
        if (cg_guard) emit_const_get_guard(c, recv, cg_qm, cg_key, library ? cgv : NULL, b);
        else cg_guard = emit_const_lookup_effects(c, id, recv, argc, argv, b);
        if (library) {
          Buf ref = {0};
          buf_printf(&ref, "cst_%s", cg_key);
          buf_puts(b, " ? ");
          emit_boxed_repr(c, cgh.r, ref.p, b);
          free(ref.p);
          buf_puts(b, " : sp_box_class(");
          emit_builtin_class_value(c, cg_qm, b);
          buf_puts(b, "))");
          return 1;
        }
        if (!(cg_inherit && cgv && cg_mm < 0 && emit_const_get_mixin(c, id, cg_rk, cg_qm, cgv, b))) {
          int flagged = const_has_flag(cgv);
          int chain[32], ncn = flagged && cg_inherit && cg_rk >= 0 && g_cg.arm.cget_cls < 0 && cg_mm < 0 && cg_rk != comp_core_class(c, CORE_OBJECT) &&
                               !native_handle_wanted(c, id) ? const_value_chain(c, cg_rk, cg_qm, chain, 32) : 0;
          /* (one not written yet goes on to the next holder in the chain) */
          int nalt = 0;
          for (int j = 1; j < ncn && sp_streq(c->consts[chain[0]].name, cg_key); j++) {
            const LocalVar *nx = &c->consts[chain[j]];
            Repr xr = repr_of_slot(c, nx);
            if (nx->type != cgv->type || xr.kind != cgh.r.kind || xr.handle != cgh.r.handle || xr.big != cgh.r.big) break;
            buf_printf(b, "(cst_%s__set ? ", cg_key);
            if (cgh.r.handle) str_read_named_handle(b, "cst_", cg_key);
            else buf_printf(b, "cst_%s", cg_key);
            buf_puts(b, " : ");
            nalt++;
            cgv = (LocalVar *)nx; cg_key = nx->name; cgh.r = xr;
            flagged = const_has_flag(cgv);
          }
          if (flagged) {
            const char *cgq = cg_rk >= 0 && !is_object_root(c->classes[cg_rk].name) ? class_ruby_name(c, cg_rk) : NULL;
            if (g_cg.arm.cget_cls >= 0)
              buf_printf(b, "((cst_%s__set ? (void)0 : sp_raise_cls(\"NameError\", sp_sprintf(\"uninitialized constant %%s::%s\", sp_class_val_name(sp_box_class(_t%d))))), ",
                         cg_key, c_fmt_text(cg_qm), g_cg.arm.cget_cls);
            else
              buf_printf(b, "((cst_%s__set ? (void)0 : sp_raise_cls(\"NameError\", \"uninitialized constant %s%s%s\")), ",
                         cg_key, cgq ? cgq : "", cgq ? "::" : "", cg_qm);
          }
          if (cgv && cgh.r.handle && !native_handle_wanted(c, id)) str_read_named_handle(b, "cst_", cg_key);
          else buf_printf(b, "cst_%s", cg_key);
          if (flagged) buf_puts(b, ")");
          for (int j = 0; j < nalt; j++) buf_puts(b, ")");
        }
        if (cg_guard) buf_puts(b, ")");
        if (cg_mg) buf_puts(b, ")");
        return 1;
      }
      /* A CLASS or module name: const_get answers the class object. The lookup
         above knows only VALUE constants, so `Object.const_get(:Foo)` on a
         class the program defines fell through to the NameError below (#3969). */
      if (cg_cls >= 0) {
        int effects = emit_const_lookup_effects(c, id, recv, argc, argv, b);
        if (repr_as_ty(c, id) == TY_CLASS) buf_printf(b, "((sp_Class){%d})", cg_cls);
        else buf_printf(b, "sp_box_class((sp_Class){%d})", cg_cls);
        if (effects) buf_puts(b, ")");
        if (cg_mg) buf_puts(b, ")");
        return 1;
      }
      /* a builtin class or module the receiver's chain does not hold is the top-level one
         (`Model.const_get(:String)`), as Object's constants are looked up last */
      if (!cg_builtin && cg_inherit) cg_builtin = const_get_builtin_name(c, cg_rk, cg_qm, 1);
      if (cg_builtin) {
        /* Even without a competing value slot, a runtime receiver may
           have no path to Object. An explicit root bypasses the receiver. */
        int guard = (cg_rk == CG_NONE || cg_rk == CG_UNTABLED) && strncmp(cg_qm, "::", 2) != 0 &&
                    !sp_streq(cg_builtin, "BasicObject") &&
                    (repr_as_ty(c, recv) == TY_CLASS || repr_as_ty(c, recv) == TY_POLY);
        if (guard) emit_const_get_guard(c, recv, cg_qm, NULL, NULL, b);
        else guard = emit_const_lookup_effects(c, id, recv, argc, argv, b);
        Buf vb = {0};
        emit_builtin_class_value(c, cg_builtin, &vb);
        emit_boxed_text(c, TY_CLASS, vb.p, b);
        if (guard) buf_puts(b, ")");
        free(vb.p);
        return 1;
      }
      /* Builtin module constants: Klass.const_get(:C) resolves to the same value
         as Klass::C. const_get's result is poly, so box it (#2685). */
      {
        NodeKind rvk = nt_kind(nt, recv);
        const char *rnm = ((nt_is_const_ref_kind(rvk))) ? nt_str(nt, recv, "name") : NULL;
        TyKind bt = rnm ? builtin_scoped_const_type(c, recv, rnm, cg_qm) : TY_UNKNOWN;
        char bq[256];
        if (rnm) snprintf(bq, sizeof bq, "%s::%s", rnm, cg_qm);
        /* (a builtin class nested in the receiver: Process::Status) */
        if (bt == TY_UNKNOWN && rnm && (builtin_class_id(bq) != 0 || is_builtin_class_name(bq) || is_builtin_module_name(bq) ||
                                        is_builtin_exception_name(bq)))
          bt = TY_CLASS;
        if (bt != TY_UNKNOWN) {
          Buf vb = {0};
          /* (Errno::EWOULDBLOCK is Errno::EAGAIN where the two share a number) */
          const char *ecn = bt == TY_CLASS ? errno_canonical_name(bq) : NULL;
          if (bt == TY_CLASS) emit_builtin_class_value(c, ecn ? ecn : bq, &vb);
          else emit_builtin_scoped_const(c, recv, rnm, cg_qm, &vb);
          emit_boxed_text(c, bt, vb.p, b);
          free(vb.p);
          return 1;
        }
      }
      /* (Socket's constants are the system's: the run time's table answers, or raises its NameError) */
      if (nt_kind(nt, recv) == NK_ConstantReadNode && nt_name_is(nt, recv, SYM_SOCKET) && sp_feature_required("socket") &&
          !strstr(cg_qm, "::") && !const_name_is_wrong(cg_qm)) {
        buf_printf(b, "sp_box_int(sp_sock_const_get(\"%s\"))", c_lit_text(cg_qm));
        return 1;
      }
      /* literal but unresolved: evaluate the receiver for side effects, then raise.
         CRuby qualifies "uninitialized constant" by a named module receiver
         (M::Missing) but not by Object/top-level; "wrong constant name" is never
         qualified. Qualify when the receiver is a constant other than Object. */
      /* stage the receiver (the module const_get was sent to) so #receiver is
         it, not nil; #name is recovered from the message (#3034) */
      buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b);
      buf_puts(b, "), sp_exc_stage_recv(");
      if (g_cg.arm.cget_cls >= 0) buf_printf(b, "sp_box_class(_t%d)", g_cg.arm.cget_cls);
      else emit_boxed(c, recv, b);
      buf_puts(b, "), ");
      const char *cg_wrong = const_get_wrong_segment(c, cg_rk, cg_qm);
      if (cg_wrong) { emit_const_wrong_name_stage(c, argv[0], cg_wrong, 0, b); buf_puts(b, ", "); }
      buf_puts(b, "sp_raise_cls(\"NameError\", ");
      if (!cg_wrong) {
        /* Qualify by the receiver's full Ruby name when it resolves to a known
           class/module (M, or nested M::N); a builtin like Object resolves to no
           user-class index and stays unqualified, matching CRuby. */
        NodeKind rcv_k = nt_kind(nt, recv);
        const char *rcv_nm = ((nt_is_const_ref_kind(rcv_k))) ? nt_str(nt, recv, "name") : NULL;
        int rcid = rcv_nm ? const_node_class_index(c, recv) : -1;
        const char *qn = rcid >= 0 ? class_ruby_name(c, rcid) : NULL;
        if (rcid >= 0 && !qn) qn = c->classes[rcid].name;
        /* a builtin class or module (Integer, Comparable, Kernel) qualifies
           as well; Object does not */
        if (rcid < 0 && rcv_nm && builtin_core_class_slot(rcv_nm) != CORE_OBJECT &&
            (is_builtin_class_name(rcv_nm) || is_builtin_module_name(rcv_nm))) qn = rcv_nm;
        /* a reopened Object is a class of the program, but its constants are
           the top-level ones, named unqualified (#9468) */
        if (g_cg.arm.cget_cls >= 0)
          buf_printf(b, "sp_sprintf(\"uninitialized constant %%s::%s\", sp_class_val_name(sp_box_class(_t%d)))", c_fmt_text(cg_qm), g_cg.arm.cget_cls);
        else if (qn && !sp_streq(qn, "Object")) {
          buf_printf(b, "\"uninitialized constant %s::%s\"", qn, c_lit_text(cg_qm));
        }
        else {
          buf_printf(b, "\"uninitialized constant %s\"", c_lit_text(cg_qm));
        }
      }
      else {
        buf_printf(b, "\"wrong constant name %s\"", c_lit_text(cg_wrong));
      }
      buf_puts(b, "), sp_box_nil())");
      return 1;
    }
    if (cg_own) {
      /* the name exists, but not on the receiver itself, and the search was
         asked not to climb (#3762) */
      emit_const_get_own_miss(c, recv, argv[0], cg_qm, b);
      return 1;
    }
    unsupported(c, id, "const_get (needs a compile-time-known constant name)");
    return 1;
  }
  return 0;
}

/* `IO.const_defined?(:SEEK_DATA)` and the others const_get_io_const knows: the platform's, whatever the top level has */
static int emit_io_const_defined(Compiler *c, int recv, int argc, const int *argv, const char *nm, Buf *b) {
  if (!const_get_io_const(c, recv, argv, argc, nm)) return 0;
  int seek = io_const_mixed_bit(nm) & 3;
  if (seek) buf_printf(b, "sp_File_seek_defined(%d)", seek >> 1);
  else buf_puts(b, "1");
  return 1;
}
static int emit_const_defined_call(Compiler *c, int id, Buf *b, int recv, int argc, const int *argv) {
  const NodeTable *nt = c->nt;
  if (emit_sclass_const_reflect(c, id, b, recv, argc, argv, 0)) return 1;
  /* a path (`Outer::Inner`) comes here with the inherit flag; without it, the
     class-value arm of emit_call_class_value_arms answers */
  int path = recv >= 0 && nt_kind(nt, recv) == NK_ConstantPathNode;
  if (recv < 0 || argc < 1 || (path ? argc != 2 : nt_kind(nt, recv) != NK_ConstantReadNode) ||
      class_recv_user_cmethod(c, id, recv, "const_defined?") >= 0) return 0;
  if (!path && !g_cg.arm.sock_own && nt_name_is(nt, recv, SYM_SOCKET) && sp_feature_required("socket")) {
    if (argc > 2) return 0;
    /* The table is Socket's own; with inherit, a name it lacks is asked of
       the rest of the lookup (IO's, Object's). A wrong name has raised. */
    const char *sn = vis_arg_name(nt, argv[0]);
    int rest = sn && !const_name_is_wrong(sn);
    /* Hold the name across the flag. The runtime validates both literal
       and converted names after evaluation, preserving their byte length. */
    int tn = ++g_tmp;
    buf_puts(b, "({ ");
    emit_root_boxed_node(c, argv[0], tn, " ", b);
    int tf = ++g_tmp;
    buf_printf(b, "sp_bool _t%d = ", tf);
    if (argc == 2) emit_cond(c, argv[1], b);
    else buf_puts(b, "1");
    buf_printf(b, "; sp_sock_const_defined_val(_t%d, _t%d)", tn, tf);
    if (rest) {
      buf_printf(b, " || (_t%d ? ", tf);
      emit_const_defined_answer(c, recv, const_get_recv_class(c, id, recv), sn, 0, b);
      buf_puts(b, " : ");
      emit_const_defined_answer(c, recv, const_get_recv_class(c, id, recv), sn, 1, b);
      buf_puts(b, ")");
    }
    buf_puts(b, "; })");
    return 1;
  }
  const char *qm = vis_arg_name(nt, argv[0]);
  if (!qm) return 0;
  if (const_name_is_wrong(qm)) {
    int effects = emit_const_lookup_effects(c, id, recv, argc, argv, b);
    buf_puts(b, "(");
    /* (an inert or constant receiver read again as the NameError's #receiver) */
    if (order_operand_inert(c, id, recv, 0) || nt_is_const_ref_kind(nt_kind(nt, recv))) { buf_puts(b, "sp_exc_stage_recv("); emit_boxed(c, recv, b); buf_puts(b, "), "); }
    emit_const_wrong_name_stage(c, argv[0], qm, 0, b);
    buf_puts(b, ", sp_raise_cls(\"NameError\", sp_sprintf(\"wrong constant name %s\", ");
    emit_str_literal(b, qm);
    buf_puts(b, ")), 0)");
    if (effects) buf_puts(b, ")");
    return 1;
  }
  if (emit_io_const_defined(c, recv, argc, argv, qm, b)) return 1;
  int cd_rk = const_get_recv_class(c, id, recv);
  /* a builtin nested in another (File::Constants, Enumerator::Lazy): the
     tables lack some of its constants, so a miss there is no answer */
  if (path && cd_rk <= CG_UNTABLED && nt_ref(nt, recv, "parent") >= 0 && const_node_builtin_name(c, recv)) return 0;
  /* const_defined?(name, false) restricts the search to the receiver's own
     constants, so an inherited one does not count (#3762). A flag only
     the run time knows (a local or a parameter holding false) picks
     between the two answers by its truth. */
  NodeKind fk = argc >= 2 ? nt_kind(nt, argv[1]) : NK_TrueNode;
  int cd_own = fk == NK_FalseNode || fk == NK_NilNode;
  /* a receiver the call names no class or module by (a constant no code
     defines, whose read raises its NameError) is read ahead of the answer,
     and so is a path, whose scope may be an expression */
  if (path || cd_rk == CG_NONE || cd_rk == CG_UNTABLED) {
    buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), ");
    if (!const_flag_literal(fk)) {
      buf_puts(b, "("); emit_cond(c, argv[1], b); buf_puts(b, ") ? ");
      emit_const_defined_answer(c, recv, cd_rk, qm, 0, b);
      buf_puts(b, " : ");
      emit_const_defined_answer(c, recv, cd_rk, qm, 1, b);
    }
    else emit_const_defined_answer(c, recv, cd_rk, qm, cd_own, b);
    buf_puts(b, ")");
    return 1;
  }
  if (!const_flag_literal(fk)) {
    buf_puts(b, "(("); emit_cond(c, argv[1], b); buf_puts(b, ") ? ");
    emit_const_defined_answer(c, recv, cd_rk, qm, 0, b);
    buf_puts(b, " : ");
    emit_const_defined_answer(c, recv, cd_rk, qm, 1, b);
    buf_puts(b, ")");
    return 1;
  }
  emit_const_defined_answer(c, recv, cd_rk, qm, cd_own, b);
  return 1;
}

/* Refuses the const_get and const_defined? calls of a singleton class receiver before any arm answers them. */
void refuse_sclass_reflect_call(Compiler *c, int id) {
  const char *name = nt_str(c->nt, id, "name");
  int recv = nt_ref(c->nt, id, "receiver"), argc = 0;
  const int *argv = call_args(c->nt, id, &argc);
  if (name && recv >= 0 && argc >= 1 && (sp_streq(name, "const_get") || is_const_defined_name(name)))
    refuse_sclass_const_reflect(c, id, recv, vis_arg_name(c->nt, argv[0]), sp_streq(name, "const_get"),
                                argc == 2 && nt_kind(c->nt, argv[1]) == NK_FalseNode);
}

int emit_call_reflection_arms(Compiler *c, int id, Buf *b, const char *name, int recv, int argc, const int *argv, TyKind rt) {
  if (is_respond_to_name(name)) return emit_respond_to_query(c, id, b, recv, argc, argv, rt);
  if (is_const_set_name(name)) return emit_const_set_call(c, id, b, recv, argc, argv);
  if (sp_streq(name, "const_get")) return emit_const_get_call(c, id, b, recv, argc, argv);
  if (is_const_defined_name(name)) return emit_const_defined_call(c, id, b, recv, argc, argv);
  return emit_method_defined_query(c, id, b, name, recv, argc, argv, rt);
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
      HolderRef h;
      if (!holder_ivar_named(c, k, ivn, IVS_INST | IVS_CLASS, &h)) return 0;
      TyKind it = h.r.as_ty;
      return (it == want || (want == TY_POLY && it == TY_STRING)) && !operand_may_allocate(c, bd[0]);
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
  TyKind bt = repr_as_ty(c, bd[0]);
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
  int ac; const int *av = nt_call_args(nt, id, &ac);
  if (!nm || recv < 0 || nt_ref(nt, id, "block") >= 0) return 0;
  TyKind at = repr_as_ty(c, recv);
  if (!ty_is_obj_array(at)) return ffi_arg_plain_reader(c, id);
  if (!(ac == 1 ? is_element_at_alias(nm) && repr_as_ty(c, av[0]) == TY_INT && subtree_is_pure_read(c, av[0])
                : ac == 0 && is_endpoint_query(nm)))
    return 0;
  return comp_recv_type(c, recv) == at && repr_as_ty(c, id) == ty_object(ty_obj_array_class(at)) &&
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
  int plain = subtree_is_pure_read(c, recv);
  if (!plain && !ffi_held_obj_read(c, recv)) return 0;
  /* a field of such a chain (a plain receiver's is a held read already) */
  if (!plain && call_is_field_read(c, id)) return 1;
  TyKind rt = repr_as_ty(c, recv), want = repr_as_ty(c, id);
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
    int mi = cplan_method_target(c, id, k, nm, 0, NULL);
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
  return !(arg_ran_first(node, 0) || !operand_may_allocate(c, node) || operand_is_held_read(c, node) ||
           ffi_arg_plain_reader(c, node));
}

/* Is argument ai of FFI function fi's call a String made where it stands
   (a shared handle's copy, a call's answer)? Nothing holds it but the C
   call's argument list. */
/* Copy a :str argument at its evaluation point when Ruby code can
   run during the native call. */
static int ffi_str_arg_copied(Compiler *c, int node) {
  return repr_as_ty(c, node) != TY_POLY && !c->ffi_str_raw[node] && strbuf_slot_has(c, node);
}
static int ffi_str_arg_fresh(Compiler *c, int fi, int ai, const int *argv, int fixed_argc, int is_vararg) {
  int str = ai < fixed_argc ? ffi_spec_is_str(c->ffi_funcs[fi].args[ai])
                            : is_vararg && repr_as_ty(c, argv[ai]) == TY_STRING;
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
  Buf *g = &g_pbuf.procs;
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

/* The ivar slot of an attribute's `obj.x ||= v` or `obj.x &&= v` (node id)
   that reads and stores the field itself: the reader and the writer are
   both attr accessors the caller may call. Its holder in *out, or 0 for
   any other node: a half written out is called and one the caller may not
   call raises (emit_call_or_write_via_methods), and a receiver of no one
   class takes the two calls (desugar_call_or_write_reopen).
   The write's value is what the field holds after it (the slot's String
   too,: repr_write_share). The receiver's class is
   read off its Repr's stored type, which is the node's type itself
   (repr_of sets as_ty from comp_ntype and nothing else): the type the
   write's emitter reads for the field it stores through, so the field
   named here is that one. */
/* attr_orw_slot is defined in repr.c. */

/* Does the subtree at n change local `name` in place (a mutator called on
   its read; not freeze)? */
/* (with share set,: a mutator called on a call that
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
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) if (subtree_changes_local(nt, _ch, name, share)) return 1; }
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
  if (native_handle_wanted(c, id)) buf_puts(b, href);
  else buf_printf(b, "sp_strbuf_read(%s)", href);
}

/* The writer call of `obj.x = v`, whose value the caller supplies. Where
   the rule shares the String (shr) that value is the handle the writer was
   handed, so the call takes no value temp of its own (setter_value_open),
   which would hand the writer a copy. */
static void emit_setter_call_for_effect(Compiler *c, int id, int shr, Buf *b) {
  int saved = g_cg.fn.setter_stmt_id;
  if (shr) g_cg.fn.setter_stmt_id = id;
  Buf call = {0};
  int vw = view_push_effect(id);
  emit_call_body(c, id, &call);
  view_pop(c, vw);
  g_cg.fn.setter_stmt_id = saved;
  /* (what the writer returns is discarded: no TypeError for the nil it may be) */
  const char *s = call.p ? call.p : "";
  size_t n = strlen(s), w = !strncmp(s, "sp_oint_arg(", 12) ? 12 : !strncmp(s, "sp_ofloat_arg(", 14) ? 14 : 0;
  if (w && s[n - 1] == ')') buf_printf(b, "%.*s", (int)(n - w - 1), s + w);
  else buf_puts(b, s);
  free(call.p);
}

/* Can a setter's argument, a variable, be read again after the call for the assignment's value: not an instance
   variable or a local a closure captured, which the writer may assign. */
int setter_arg_rereads(Compiler *c, int arg) {
  NodeKind ak = nt_kind(c->nt, arg);
  if (ak == NK_InstanceVariableReadNode) return 0;
  if (ak != NK_LocalVariableReadNode) return 1;
  LocalVar *lv = scope_local(comp_scope_of(c, arg), nt_str(c->nt, arg, "name"));
  return !lv || !lv->is_cell;
}

/* Does `obj.class.x = v` (call id) go through the dispatch that reads obj itself, and not the class value
   (emit_obj_class_method_switch_arm)? */
static int class_dispatch_reads_obj(Compiler *c, int id, int obj) {
  TyKind t = obj >= 0 ? repr_as_ty(c, obj) : TY_UNKNOWN;
  if (!ty_is_object(t)) return 0;
  CplanClassSwitch plan = cplan_class_switch(c, id, obj, ty_object_class(t), nt_str(c->nt, id, "name"));
  int takes = plan.n && !plan.yields;
  free(plan.arms);
  return takes;
}

/* Evaluate expression n of type t into a rooted temp of the prelude, which n then reads. */
static void hold_in_prelude(Compiler *c, int n, TyKind t) {
  Buf rb = {0};
  emit_expr(c, n, &rb);
  int tr = ++g_tmp;
  emit_ctype(c, t, g_pre);
  buf_printf(g_pre, " _t%d = %s; ", tr, rb.p ? rb.p : "");
  if (comp_ty_value_obj(c, t)) emit_gc_root_tmp_refs(c, t, tr, g_pre);
  else if (t != TY_CLASS) buf_printf(g_pre, "SP_GC_ROOT(_t%d); ", tr);
  free(rb.p);
  view_bind_temp(n, tr);
}

/* Hold the class receiver of call id in the prelude, and what the call may read beside it: the object of `obj.class`,
   the call a path of constants starts with. Returns 0 where it is of another kind and nothing was emitted. */
static int hold_class_receiver(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int direct = nt_ref(nt, id, "receiver"), recv = nt_paren_single(nt, direct);
  int cls = call_recv_path_root_call(c, id) >= 0 ? const_node_class_index(c, direct) : -1;
  if (cls >= 0) {   /* (emit_call_inner runs the path's root ahead of this: what is left is the class) */
    int tc = ++g_tmp;
    buf_printf(g_pre, "sp_Class _t%d = {%d}; ", tc, cls);
    view_bind_temp(direct, tc);
    return 1;
  }
  while (recv >= 0 && nt_kind(nt, recv) == NK_ConstantPathNode) recv = nt_paren_single(nt, nt_ref(nt, recv, "parent"));
  if (recv < 0 || repr_as_ty(c, recv) != TY_CLASS) return 0;
  if (recv == direct && nt_kind(nt, recv) == NK_CallNode && nt_name_is(nt, recv, SYM_CLASS)) {
    int obj = nt_ref(nt, recv, "receiver");
    if (obj >= 0 && ty_is_object(repr_as_ty(c, obj))) {
      hold_in_prelude(c, obj, repr_as_ty(c, obj));
      if (class_dispatch_reads_obj(c, id, obj)) return 1;   /* (and never the class value) */
    }
  }
  hold_in_prelude(c, recv, TY_CLASS);
  return 1;
}

/* An explicit `def x=(v)` reached as `obj.x = v` in value position: the
   expression's value is the right-hand side, as for every assignment, not
   what the writer's body returns. The generic call answered the body (a
   void, or a poly), and a block ending in `status.interrupt = true`
   handed that to a slot inference had typed from the right-hand side
   (#4516). An argument the writer cannot change (a literal, a
   local no closure captured) is re-emitted after the call; any other is bound once to a temp `_tN`
   that the call reads through `g_argov`. Returns 0 where the argument has no type yet and is no empty literal. */
static int emit_setter_assign_read(Compiler *c, int id, const int *argv, int rebound, int held, Buf *b) {
  const NodeTable *nt = c->nt;
  int arg = argv[0];
  NodeKind ak = nt_kind(nt, arg);
  if (ak == NK_SplatNode) return 0;
  int simple = (ak == NK_IntegerNode || ak == NK_FloatNode ||
                ak == NK_TrueNode || ak == NK_FalseNode ||
                ak == NK_NilNode || ak == NK_SymbolNode ||
                ak == NK_StringNode || ak == NK_SelfNode);
  TyKind at = repr_as_ty(c, arg);
  if (nt_is_lvar_or_ivar_read_kind(ak)) simple = !held && (rebound || setter_arg_rereads(c, arg));
  /* (an empty literal through a class the run picks: boxed, and the arm that runs builds it, emit_setter_empty_at) */
  if (at == TY_UNKNOWN && g_pre && an_bare_empty_container(c, arg) && repr_of(c, id).kind == RK_BOXED) {
    Buf lit = {0};
    emit_boxed(c, arg, &lit);
    int tv = ++g_tmp;
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_RbVal _t%d = %s; SP_GC_ROOT_RBVAL(_t%d);\n", tv, lit.p ? lit.p : "sp_box_nil()", tv);
    free(lit.p);
    ViewMark mark = view_bind_typed_temp(c, arg, tv, TY_POLY);
    view_hold(g_argov.n - 1);   /* (the dispatch takes this temp, not a copy: its arm fills it) */
    buf_puts(b, "({ (void)(");
    emit_setter_call_for_effect(c, id, 0, b);
    view_unwind(mark);
    buf_printf(b, "); _t%d; })", tv);
    return 1;
  }
  /* where the rule shares the String (shr), the
     writer is handed its handle, not a copy of its bytes */
  int shr = user_assign_handle(c, id), sv_h = (at == TY_STRING);
  if (simple) {
    buf_puts(b, "({ (void)(");
    emit_setter_call_for_effect(c, id, shr, b);
    buf_puts(b, "); ");
    if (shr) {
      Buf hb; memset(&hb, 0, sizeof hb);
      emit_strbuf_handle_of(c, arg, &hb);
      emit_strbuf_node_read(c, id, hb.p, b);
      free(hb.p);
    }
    /* the value with its nil where the node answers an oint (a
       parameter that may hold a nil Integer, as a method returning
       the assignment takes it, #8569) */
    else if (oint_kind(at) && repr_opt_producer(c, id)) emit_oint_expr(c, arg, at, b);
    else emit_expr(c, arg, b);
    buf_puts(b, "; })");
    return 1;
  }
  /* (not a nil, whose C type is void: no temporary holds it) */
  if (!ty_is_nil_void_or_unknown(at)) {
    int tv = ++g_tmp;
    /* the temp is declared in the prelude, ahead of whatever the
       call's own emission hoists there (its arguments included) */
    Buf *decl = g_pre ? g_pre : b;
    /* the argument's own prelude (a block-taking call's loop) goes
       ahead of the declaration, not into the middle of it */
    Buf apre = {0}, aval = {0};
    /* the temp holds the argument's value, nil included: an Integer/Float
       that can be nil (`r.x = h[k]&.to_i`) keeps its nil in an oint */
    int sv_oint = ty_is_int_or_float(at) && nullable_int_value(c, arg);
    { Buf *sv_pre = g_pre; g_pre = &apre;
      if (sv_h) emit_strbuf_handle_of(c, arg, &aval);
      else if (sv_oint) emit_oint_expr(c, arg, at, &aval);
      else emit_expr(c, arg, &aval);
      g_pre = sv_pre; }
    if (!g_pre) buf_puts(b, "({ ");
    buf_drain_to(&apre, decl);
    if (g_pre) emit_indent(g_pre, g_indent);
    if (sv_h) buf_puts(decl, "sp_String *");
    else if (sv_oint) buf_puts(decl, oint_ctype(at));
    else emit_ctype(c, at, decl);
    const char *fallback = sv_oint ? oint_nil(at)
                         : at == TY_POLY ? "sp_box_nil()"
                         : sv_h ? "NULL" : default_value_from_compiler(c, at);
    buf_printf(decl, " _t%d = %s; ", tv, aval.p ? aval.p : fallback);
    free(aval.p);
    /* a poly temporary is an sp_RbVal, and its root is the RbVal
       kind -- needs_root() answers yes for TY_POLY too, so that
       test has to come first, or the plain root reads the
       RbVal's tag word as an object pointer at the next mark */
    if (at == TY_POLY) buf_printf(decl, "SP_GC_ROOT_RBVAL(_t%d); ", tv);
    else if (comp_ty_value_obj(c, at) || at == TY_STR_RANGE) {
      emit_gc_root_tmp_refs(c, at, tv, decl);
      buf_puts(decl, " ");
    }
    else if (sv_h || needs_root(at)) buf_printf(decl, "SP_GC_ROOT(_t%d); ", tv);
    if (g_pre) { buf_puts(g_pre, "\n"); buf_puts(b, "({ "); }
    int argov_mark = g_argov.n;
    if (sv_h) {
      ran_first_bind_read(arg, tv);
      view_hold_handle(g_argov.n - 1);
    } else {
      ran_first_bind_o(arg, tv, -1, sv_oint);
      view_hold(g_argov.n - 1);
    }
    /* the assignment returns _t<tv> after the setter runs, so the caller
       retains the value even when the RHS AST constructs a fresh array */
    view_retain(g_argov.n - 1);
    buf_puts(b, "(void)(");
    emit_setter_call_for_effect(c, id, shr, b);
    buf_puts(b, "); ");
    view_unbind(argov_mark);
    /* the assignment's value is the argument as written, nil
       included: its oint where the consumer takes one */
    if (sv_h) {
      char sref[32]; snprintf(sref, sizeof sref, "_t%d", tv);
      emit_strbuf_node_read(c, id, sref, b);   /* the handle's read */
    }
    else if (sv_oint && !(repr_opt_producer(c, id) || repr_of(c, id).kind == RK_OPT))
      buf_printf(b, "%s(_t%d)", oint_arg(at), tv);
    else buf_printf(b, "_t%d", tv);
    buf_puts(b, "; })");
    return 1;
  }
  return 0;
}

/* ...where the receiver assigns the variable the argument is: it is read after the receiver and before the writer, so
   the receiver is held first, both in the expression itself, where what stands beside it keeps its order. */
static int emit_setter_assign_value(Compiler *c, int id, const int *argv, Buf *b) {
  NodeKind ak = nt_kind(c->nt, argv[0]);
  int recv = nt_ref(c->nt, id, "receiver");
  int rebound = recv >= 0 && !ty_is_nil_void_or_unknown(repr_as_ty(c, argv[0])) &&
                (nt_is_lvar_or_ivar_read_kind(ak) || ak == NK_GlobalVariableReadNode ||
                 ak == NK_ClassVariableReadNode) &&
                read_rebound_by(c, argv[0], recv);
  /* (...and where both have an effect, a raise among them, or the value's changes what the receiver reads: the value's temporary would run ahead) */
  int ahead = !rebound && recv >= 0 && !ty_is_nil_void_or_unknown(repr_as_ty(c, argv[0])) &&
              ((subtree_has_side_effect(c, argv[0]) &&
                (subtree_has_side_effect(c, recv) || operand_op_may_raise(c, recv) || read_rebound_by(c, recv, argv[0]))) ||
               (operand_op_may_raise(c, argv[0]) && subtree_has_side_effect(c, recv)));
  if (!rebound && !ahead) return emit_setter_assign_read(c, id, argv, 0, 0, b);
  Buf pre = {0}, body = {0};
  ViewMark mark = view_mark();
  CgPre sv_pre = cg_pre_enter(&pre, 0);
  int held = hold_class_receiver(c, id) && emit_setter_assign_read(c, id, argv, 1, 1, &body);
  view_unwind(mark);
  cg_pre_leave(sv_pre);
  if (held) buf_printf(b, "({ %s%s; })", pre.p ? pre.p : "", body.p ? body.p : "");
  free(pre.p); free(body.p);
  return held || emit_setter_assign_read(c, id, argv, rebound, 0, b);
}

static int emit_cls_value_sg_arms(Compiler *c, int id, const char *name, int argc, const int *argv,
                                  int tk, int tr, Buf *b);
/* `Klass.x = v` through the class's own writer `def self.x=(v)`, by a
   constant or by self in a class method: an assignment too, so its value
   is v as written, as an instance writer's is. The class-method call
   answered the writer's body. Asked by emit_call_held. */
int emit_cmethod_setter_assign(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  int argc; const int *argv = call_args(nt, id, &argc);
  /* (a statement has no reader for the value: emit_stmt marks it. A `&.` tests its class first, and the call in that
     test's arm has the assignment's type even in a statement) */
  if (g_arm.effect_id == id || (id == g_cg.fn.setter_stmt_id && g_cg.arm.sn_skip != id) || argc != 1 || !name ||
      nt_ref(nt, id, "block") >= 0 || nt_kind(nt, argv[0]) == NK_SplatNode || !call_is_setter_assign(nt, id) ||
      sn_guard_pending(c, id))
    return 0;
  const CallPlan pl = cplan_user(c, id);
  /* (no one method where the class is chosen as the call runs and one class's writer is a `class << self` accessor: the
     arms' slot is boxed then, which a value typed as v is not) */
  int recv = nt_ref(nt, id, "receiver");
  int chosen = pl.mi < 0 && recv >= 0 && !g_arm.builtin_arm && repr_as_ty(c, recv) == TY_CLASS &&
               class_recv_static_ci(c, recv) < 0 && self_class_static_ci(c, recv) < 0 && repr_of(c, id).kind != RK_BOXED &&
               emit_cls_value_sg_arms(c, id, name, argc, argv, 0, 0, NULL);
  if (!chosen && (pl.mi < 0 || pl.via != UC_CMETH || !c->scopes[pl.mi].is_cmethod)) return 0;
  return emit_setter_assign_value(c, id, argv, b);
}

/* A selected class method binds its own arguments. Keep defaults,
   splat gathers, arity checks and their roots inside the arm that runs.
   The receiver and any shared block have already been evaluated. */
void emit_cmethod_arm_call(Compiler *c, int id, int mi, int cls, const char *recv_val,
                           int blk_tmp, Buf *b) {
  Scope *m = &c->scopes[mi];
  Buf pre = {0}, call = {0};
  CgPre saved = cg_pre_enter(&pre, 0);
  buf_printf(&call, "%s(", mc_method(c, m));
  const char *lead = emit_cmethod_self_cls_arg(c, mi, cls, recv_val, &call);
  emit_args_filled(c, mi, nt_ref(c->nt, id, "arguments"), lead, &call);
  emit_cmethod_block_arg(c, id, m, blk_tmp, &call);
  buf_puts(&call, ")");
  cg_pre_leave(saved);
  if (pre.len) buf_printf(b, "({ %s%s; })", pre.p, call.p);
  else buf_puts(b, call.p);
  free(call.p); free(pre.p);
}

/* Module.accessor.cmethod(args): the plan distinguishes a constant
   receiver from a slot whose class must be tested at run time. */
static void emit_accessor_call(Compiler *c, int id, int recv, const CplanAccessorArms *a, Buf *b) {
  if (a->n == 1) {
    CplanAccessorArm arm = a->arm[0];
    const Scope *cm = &c->scopes[arm.mi];
    nd_callee(c, id, arm.mi, arm.def_class, 0);
    int wr = cm_ret_wants_oint(c, id, cm);
    cm_ret_open(cm, wr, b);
    emit_cmethod_arm_call(c, id, arm.mi, arm.cls, NULL, -1, b);
    cm_ret_close(cm, wr, b);
    return;
  }
  Repr rr = repr_of(c, id);
  TyKind res = rr.as_ty;
  int res_h = res == TY_STRING, void_res = ty_is_unknown_or_void(res) || g_arm.effect_id == id;
  int tcid = ++g_tmp;
  Buf rv = {0};
  buf_puts(&rv, "("); emit_expr(c, recv, &rv); buf_puts(&rv, ")");
  buf_printf(b, "({ int _t%d = ", tcid);
  emit_class_value_key(c, recv, rv.p, b);
  buf_puts(b, "; ");
  free(rv.p);
  nd_stamp(id, ND_SWITCH);
  for (int k = 0; k < a->n; k++)
    nd_callee(c, id, a->arm[k].mi, a->arm[k].def_class, 1);
  int wr = !void_res && oint_kind(res) && repr_opt_producer(c, id);
  if (wr) buf_printf(b, "%s _t%d_r = %s; ", oint_ctype(res), tcid, oint_nil(res));
  else if (!void_res) {
    emit_repr_ctype(c, repr_rendered(c, res, res_h), b);
    buf_printf(b, " _t%d_r = %s; ", tcid, res_h ? "NULL" : default_value_from_compiler(c, res));
  }
  for (int k = 0; k < a->n; k++) {
    CplanAccessorArm arm = a->arm[k];
    const Scope *cm = &c->scopes[arm.mi];
    buf_printf(b, "if (_t%d == %d) ", tcid, arm.cls);
    if (!void_res) buf_printf(b, "_t%d_r = ", tcid);
    if (!void_res && rr.kind == RK_BOXED && cm->ret != TY_POLY) {
      Buf cb = {0};
      emit_cmethod_arm_call(c, id, arm.mi, arm.cls, NULL, -1, &cb);
      emit_boxed_ret_call(c, cm, cb.p, b);
      free(cb.p);
    } else {
      if (!void_res) cm_ret_open(cm, wr, b);
      emit_cmethod_arm_call(c, id, arm.mi, arm.cls, NULL, -1, b);
      if (!void_res) cm_ret_close(cm, wr, b);
    }
    buf_puts(b, "; ");
  }
  if (void_res) buf_puts(b, "0; })");
  else buf_printf(b, "_t%d_r; })", tcid);
}

/* An attr writer on a receiver of one known class, called with a splat
   for its one value (`r.public_send(:x=, *args)`, and the arm a run-time
   name's send makes of it): the splat gives its one element, boxed, after
   the count check, as the boxed receiver's dispatch takes it. The caller
   has opened a statement expression holding the receiver in _t<receiver>
   (its text is self) and this closes it with the stored value. Answers 0
   where arg is no splat. */
int emit_attr_writer_splat_store(Compiler *c, int id, const HolderRef *h, int owner, int rc,
                                 int receiver, const char *self, int arg, Buf *b) {
  const NodeTable *nt = c->nt;
  if (arg < 0 || nt_kind(nt, arg) != NK_SplatNode) return 0;
  int ex = nt_ref(nt, arg, "expression");
  if (ex < 0) return 0;
  int iv = h->idx;
  const char *field = h->name, *base = field + 1;
  TyKind slot = h->r.as_ty;
  int tval = ++g_tmp, ta = ++g_tmp;
  emit_gc_root_tmp(c, ty_object(rc), receiver, b);
  Buf exb = {0}, spre = {0}, *svp = cg_pre_capture(&spre);
  emit_boxed(c, ex, &exb);
  cg_pre_restore(svp);
  buf_puts(b, " ");
  buf_drain_to(&spre, b);
  buf_printf(b, "sp_RbVal _t%d = ({ sp_PolyArray *_t%d = sp_poly_to_poly_array(%s); "
                "sp_arity_check(_t%d->len, 1, 1, NULL); _t%d->data[0]; }); SP_GC_ROOT_RBVAL(_t%d); ",
             tval, ta, exb.p ? exb.p : "sp_box_nil()", ta, ta, tval);
  free(exb.p);
  emit_frozen_obj_guard(c, rc, self, b);
  char mark_buf[300];
  const char *mark = ivar_set_mark(c, owner, field, self, "->", mark_buf, sizeof mark_buf);
  char ref[300]; snprintf(ref, sizeof ref, "_t%d->iv_%s", receiver, iv_c(base));
  buf_printf(b, "%s = ", ref);
  int nilbit = oint_kind(slot) && iv >= 0 && ivar_has_nilbit(c, owner, iv);
  if (nilbit) {
    char pfx[40], ot[80];
    snprintf(pfx, sizeof pfx, "_t%d->", receiver);
    snprintf(ot, sizeof ot, "%s(_t%d)", oint_unbox(slot), tval);
    emit_ivar_text_nilbit(c, owner, iv, pfx, ot, b);
  }
  else if (slot == TY_POLY) buf_printf(b, "_t%d", tval);
  else {
    char vn[32]; snprintf(vn, sizeof vn, "_t%d", tval);
    emit_unbox_repr(c, h->r, vn, b);
  }
  buf_puts(b, "; ");
  if (mark) buf_printf(b, "%s ", mark);
  Repr nr = repr_of(c, id);
  if (nr.kind == RK_BOXED || nr.as_ty == TY_UNKNOWN) buf_printf(b, "_t%d", tval);
  else if (nilbit && repr_opt_producer(c, id)) {
    char bt[320]; char pfx[40];
    snprintf(pfx, sizeof pfx, "_t%d->", receiver);
    ivar_nilbit_test(c, owner, iv, pfx, bt, sizeof bt);
    buf_printf(b, "((%s) ? %s : %s(%s))", bt, oint_nil(slot), oint_of(slot), ref);
  }
  else if (h->r.handle && nr.as_ty == TY_POLY) buf_printf(b, "sp_strface_box_h(%s)", ref);
  else if (h->r.handle) emit_strbuf_node_read(c, id, ref, b);
  else buf_puts(b, ref);
  buf_puts(b, "; })");
  return 1;
}

/* The receiver and any operand that had to run before a frozen check
   are live throughout the store, including the assignment's result. */
void emit_attr_store_value(Compiler *c, int id, const HolderRef *h, int owner, int receiver,
                           const char *self, int argc, const int *argv, Buf *b) {
  int iv = h->idx;
  const char *field = h->name, *base = field + 1;
  TyKind slot = h->r.as_ty;
  int handle = h->r.handle;
  /* the slot's assigned mark, after each store below */
  char mark_buf[300];
  const char *mark = ivar_set_mark(c, owner, field, self, "->", mark_buf, sizeof mark_buf);
  char after[304]; snprintf(after, sizeof after, "%s%s", mark ? mark : "", mark ? " " : "");
  if (argc >= 1 && emit_attr_writer_nilbit(c, id, owner, iv, receiver, base, argv[0], mark, b))
    return;
  /* a typed slot (an --rbs seed pins one) given a boxed value: the
     slot takes it unboxed, and the assignment's value is still the
     right-hand side, boxed as it came. Stored raw, an sp_RbVal went
     into an sp_int and the C did not compile (#4856). */
  if (argc >= 1 && !ty_is_untyped(slot) &&
      repr_of(c, argv[0]).kind == RK_BOXED) {
    int temp = ++g_tmp;
    char value[32]; snprintf(value, sizeof value, "_t%d", temp);
    buf_printf(b, "sp_RbVal %s = ", value); emit_one_arg(c, argv[0], 0, b);
    buf_printf(b, "; SP_GC_ROOT_RBVAL(%s); _t%d->iv_%s = ", value, receiver, iv_c(base));
    emit_unbox_repr(c, h->r, value, b);
    Repr nr = repr_of(c, id);
    TyKind ntype = nr.as_ty;
    if (nr.kind == RK_BOXED || ntype == TY_UNKNOWN) buf_printf(b, "; %s%s; })", after, value);
    else buf_printf(b, "; %s_t%d->iv_%s; })", after, receiver, iv_c(base));
    return;
  }
  /* A direct store answers the slot after its assigned mark. A
     String read must keep the original handle for a boxed result. */
  char ref[300]; snprintf(ref, sizeof ref, "_t%d->iv_%s", receiver, iv_c(base));
  int direct = argc >= 1 && (handle || slot == TY_POLY) &&
               emit_static_slot_store(c, h->r, ref, argv[0], b);
  if (direct || (argc >= 1 && handle && repr_of(c, argv[0]).kind != RK_BOXED)) {
    if (!direct) {
      buf_printf(b, "%s = ", ref);
      emit_strbuf_ivar_store(c, argv[0], b);
    }
    buf_printf(b, "; %s", after);
    if (!handle) buf_puts(b, ref);
    else if (repr_as_ty(c, id) == TY_POLY) buf_printf(b, "sp_strface_box_h(%s)", ref);
    else emit_strbuf_node_read(c, id, ref, b);
    buf_puts(b, "; })");
    return;
  }
  /* a value of another C type than the slot (an Integer into a slot
     widened to Bignum) converts into it, through a temp: the
     assignment's value is still the right-hand side as it came */
  /* ...and so does an object of a class below the slot's, which the
     store casts up (the assignment's value keeps its own class) */
  if (argc >= 1 && !ty_is_untyped(slot) &&
      !repr_of(c, argv[0]).untyped &&
      (!repr_values_fit(c, repr_rendered(c, store_value_kind(c, argv[0]), 0), h->r) ||
       slot_takes_subclass(c, slot, store_value_kind(c, argv[0])))) {
    emit_attr_writer_converted(c, argv[0], slot, handle, receiver, base, mark, b);
    return;
  }
  buf_printf(b, "%s = ", ref);
  if (argc >= 1) {
    if (slot == TY_POLY && repr_of(c, argv[0]).kind != RK_BOXED) emit_one_arg(c, argv[0], 1, b);
    /* an empty `[]` / `{}` or a bare Array.new / Hash.new is built
       at the slot's kind, as the statement form builds it: the
       assignment's value is the slot's container */
    else if ((ty_is_array(slot) || ty_is_hash(slot)) && emit_empty_literal_as(c, argv[0], slot, b)) { }
    /* the other way: a typed slot (an --rbs seed pins it) given a
       boxed value, which the statement form already unboxes; stored
       raw, an sp_RbVal went into an sp_int (#4856) */
    else emit_one_arg(c, argv[0], 0, b);
  }
  else buf_puts(b, "0");
  /* the value is the slot's after its mark, as the store's is */
  if (mark) buf_printf(b, "; %s _t%d->iv_%s; })", mark, receiver, iv_c(base));
  else buf_puts(b, "; })");
}

/* Unbox a boxed or integer-carried FFI pointer expression as `void *`. */
static void emit_ffi_voidp_expr(Compiler *c, int arg, Buf *b) {
  if (repr_of(c, arg).kind == RK_BOXED) {
    buf_puts(b, "((void *)("); emit_expr(c, arg, b); buf_puts(b, ").v.p)");
  } else {
    buf_puts(b, "((void *)(uintptr_t)("); emit_expr(c, arg, b); buf_puts(b, "))");
  }
}

/* Byte-offset address inside an FFI buffer argument: `((char *)(<buf>) + off)`. */
static void emit_ffi_buf_addr(Compiler *c, int buf_arg, int off, Buf *b) {
  buf_puts(b, "((char *)(");
  emit_expr(c, buf_arg, b);
  buf_printf(b, "%s + %d)", repr_of(c, buf_arg).kind == RK_BOXED ? ").v.p" : ")", off);
}

static void emit_ffi_typed_array_arg(Compiler *c, int arg, Repr ar, TyKind elem_ty,
                                     const char *typed_fn, const char *poly_fn, const char *box_fn, Buf *b) {
  if (ar.elem == elem_ty) { buf_printf(b, "%s(", typed_fn); emit_expr(c, arg, b); buf_puts(b, ")"); }
  else if (ar.elem == TY_POLY) { buf_printf(b, "%s(", poly_fn); emit_expr(c, arg, b); buf_puts(b, ")"); }
  else if (ar.kind == RK_BOXED) { buf_printf(b, "%s(", box_fn); emit_expr(c, arg, b); buf_puts(b, ")"); }
  else { buf_printf(b, "%s(", box_fn); emit_boxed(c, arg, b); buf_puts(b, ")"); }
}

/* Native binding dispatch (Path B): `Module.func(...)` where Module declared
   `native_func`. Returns 1 when emitted. */
static int emit_native_func_call(Compiler *c, int id, const NodeTable *nt, const char *mod,
                                 const char *name, int argc, const int *argv, Buf *b) {
  int nvi = comp_native_find(c, mod, name);
  if (nvi < 0 || nt_argv_has_splat(nt, argv, argc)) return 0;
  NativeFunc *nf = &c->native_funcs[nvi];
  if (nf->feat && nf->feat[0] && !sp_feature_enabled(nf->feat)) return 0;
  if (argc != nf->nargs) {
    buf_puts(b, "({ ");
    for (int ai = 0; ai < argc; ai++) { buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[ai], b); buf_puts(b, "); "); }
    buf_printf(b, "sp_raise_cls(\"ArgumentError\", \"wrong number of arguments (given %d, expected %d)\"); %s; })",
               argc, nf->nargs, raise_tail_value_node(c, id));
    return 1;
  }
  int nv_cstr_ret = sp_streq(nf->ret, "cstring");
  int nv_bin_ret = sp_streq(nf->ret, "cbinstr");
  int bytes = (nv_cstr_ret || nv_bin_ret) && !native_handle_wanted(c, id);
  int nv_bin_tmp = nv_bin_ret ? ++g_tmp : 0;
  if (bytes) buf_puts(b, "sp_strbuf_read(");
  if (nv_cstr_ret) buf_puts(b, "sp_String_from_cstr(");
  if (nv_bin_ret) buf_printf(b, "({ const char *_t%d = ", nv_bin_tmp);
  nf->called = 1;
  buf_puts(b, nf->csym); buf_puts(b, "(");
  for (int ai = 0; ai < nf->nargs && ai < argc; ai++) {
    if (ai) buf_puts(b, ", ");
    const char *spec = nf->args[ai];
    if (sp_streq(spec, "any")) emit_boxed(c, argv[ai], b);
    else if (sp_streq(spec, "string")) emit_str_expr(c, argv[ai], b);
    else if (sp_streq(spec, "int")) emit_int_expr(c, argv[ai], b);
    else if (emit_native_value_arg(c, spec, argv[ai], b)) ;
    else emit_expr(c, argv[ai], b);
  }
  buf_puts(b, ")");
  if (nv_cstr_ret) buf_puts(b, ")");
  if (nv_bin_ret) buf_printf(b, "; sp_String_from_cbinstr(_t%d, sp_ffi_bin_len); })", nv_bin_tmp);
  if (bytes) buf_puts(b, ")");
  return 1;
}

typedef struct {
  Buf call, pre, base, hold, rel;
} FfiCallBufs;

/* Convert and emit one fixed FFI argument into `B->call` (and temp/IO::Buffer
   preludes into `B->pre`/`B->base`/`B->hold`/`B->rel`). */
static void emit_ffi_fixed_arg(Compiler *c, int fi, const char *rcmod, int ai, int fixed_argc,
                               const int *argv, int iob_cls, int is_vararg, int use_temps,
                               int root_strs, int hold_strs, int tb, FfiCallBufs *B) {
  const char *spec = c->ffi_funcs[fi].args[ai];
  Repr ar = repr_of(c, argv[ai]);
  TyKind at = ar.as_ty;
  int cbidx = ffi_find_callback(c, rcmod, spec);
  if (cbidx >= 0) { emit_ffi_callback_arg(c, cbidx, argv[ai], &B->call); return; }
  size_t arg_at = B->call.len;
  const FfiSpecInfo *asi = ffi_spec_lookup(spec);
  int as = c->ffi_funcs[fi].arg_struct ? c->ffi_funcs[fi].arg_struct[ai] : 0;
  char as_ctype[192] = "";
  if (as) snprintf(as_ctype, sizeof as_ctype, "sp_ffi_struct_%s_%s",
                   c->ffi_structs[as - 1].mod, c->ffi_structs[as - 1].name);
  int ptr_slot = !as && asi && sp_streq(asi->c_type, "void *");
  int iob_writing = !sp_streq(spec, "buffer_in");
  if (ptr_slot && iob_cls >= 0 && (at == ty_object(iob_cls) || (ar.kind == RK_BOXED && use_temps))) {
    buf_printf(&B->base, "void * _bs%d_%d = NULL; SP_GC_ROOT(_bs%d_%d); ", tb, ai, tb, ai);
    if (ar.kind == RK_BOXED) {
      buf_printf(&B->pre, "sp_RbVal _bk%d_%d = ", tb, ai);
      emit_expr(c, argv[ai], &B->pre);
      buf_printf(&B->pre, "; SP_GC_ROOT_RBVAL(_bk%d_%d); "
                          "if (_bk%d_%d.tag == SP_TAG_OBJ && _bk%d_%d.cls_id >= 0 && "
                          "_bk%d_%d.cls_id < (sp_int)sizeof sp_ffi_user_cls && sp_ffi_user_cls[_bk%d_%d.cls_id]) "
                          "sp_raise_cls(\"TypeError\", sp_sprintf(\"no implicit conversion of %%s into a C pointer\", "
                          "sp_poly_class_name(_bk%d_%d))); ",
                 tb, ai, tb, ai, tb, ai, tb, ai, tb, ai, tb, ai);
      buf_printf(&B->base, "void * _b%d_%d = sp_IOBuffer_ffi_ptr(_bk%d_%d, %d, %d, &_bs%d_%d); ",
                 tb, ai, tb, ai, iob_cls, iob_writing, tb, ai);
      buf_printf(&B->hold, "sp_int _bh%d_%d = sp_IOBuffer_ffi_hold_v(_bk%d_%d, %d); ", tb, ai, tb, ai, iob_cls);
      buf_printf(&B->rel, "sp_IOBuffer_ffi_release_v(_bk%d_%d, %d, _bh%d_%d); ", tb, ai, iob_cls, tb, ai);
    } else {
      buf_printf(&B->pre, "sp_IOBuffer *_bk%d_%d = ", tb, ai);
      emit_expr(c, argv[ai], &B->pre);
      buf_printf(&B->pre, "; SP_GC_ROOT(_bk%d_%d); ", tb, ai);
      buf_printf(&B->base, "void * _b%d_%d = sp_IOBuffer_ffi_base(_bk%d_%d, %d, &_bs%d_%d); ",
                 tb, ai, tb, ai, iob_writing, tb, ai);
      buf_printf(&B->hold, "sp_int _bh%d_%d = sp_IOBuffer_ffi_hold(_bk%d_%d); ", tb, ai, tb, ai);
      buf_printf(&B->rel, "sp_IOBuffer_ffi_release(_bk%d_%d, _bh%d_%d); ", tb, ai, tb, ai);
    }
    buf_printf(&B->call, "_b%d_%d", tb, ai);
    return;
  }
  if (ffi_spec_is_str(spec)) {
    const char *bad = ty_is_array(at) || ty_is_hash(at) || ty_is_int_or_float(at) ? builtin_class_of_type(at) : NULL;
    if (bad) {
      buf_puts(&B->call, "((void)("); emit_expr_for_effect(c, argv[ai], &B->call);
      buf_printf(&B->call, "), sp_raise_cls(\"TypeError\", \"no implicit conversion of %s into String\"), (const char *)0)", bad);
    } else if (at == TY_POLY) {
      buf_puts(&B->call, "sp_poly_arg_str_or_null("); emit_expr(c, argv[ai], &B->call); buf_puts(&B->call, ")");
    } else if (!c->ffi_str_raw[argv[ai]] && strbuf_slot_has(c, argv[ai])) {
      buf_puts(&B->call, "sp_str_dup("); emit_expr(c, argv[ai], &B->call); buf_puts(&B->call, ")");
    } else {
      Buf fb = {0};
      emit_expr(c, argv[ai], &fb);
      const char *ft = fb.p ? fb.p : "";
      if (emitted_no_method(ft) || strncmp(ft, "(sp_raise_cls(", 14) == 0)
        buf_printf(&B->call, "((void)(%s), (const char *)0)", ft);
      else buf_puts(&B->call, ft);
      free(fb.p);
    }
  } else if (sp_streq(spec, "ptr")) {
    emit_ffi_voidp_expr(c, argv[ai], &B->call);
  } else if (sp_streq(spec, "float") || sp_streq(spec, "double")) {
    emit_ffi_num_arg(c, argv[ai], at, spec, 1, &B->call);
  } else if (sp_streq(spec, "int_array")) {
    emit_ffi_typed_array_arg(c, argv[ai], ar, TY_INT, "sp_IntArray_ffi_data",
                             "sp_PolyArray_ffi_int_data", "sp_ffi_int_array_data", &B->call);
  } else if (sp_streq(spec, "float_array")) {
    emit_ffi_typed_array_arg(c, argv[ai], ar, TY_FLOAT, "sp_FloatArray_ffi_data",
                             "sp_PolyArray_ffi_float_data", "sp_ffi_float_array_data", &B->call);
  } else if (!ar.big) {
    emit_ffi_num_arg(c, argv[ai], at, spec, 0, &B->call);
  } else {
    FfiInt64Kind k64 = ffi_spec_int64(spec);
    buf_printf(&B->call, "((%s)%s(", ffi_c_type(spec),
               k64 == FFI_U64 ? "sp_ffi_u64_of_big" : k64 == FFI_I64 ? "sp_ffi_i64_of_big" : "sp_bigint_to_int");
    emit_expr(c, argv[ai], &B->call); buf_puts(&B->call, "))");
  }
  if (as) {
    char head[256];
    snprintf(head, sizeof head, "(*(%s *)sp_ffi_struct_arg(", as_ctype);
    buf_insert_at(&B->call, arg_at, head);
    buf_puts(&B->call, "))");
  }
  int hold = hold_strs && ffi_str_arg_fresh(c, fi, ai, argv, fixed_argc, is_vararg);
  /* (a borrowed String stays in the call: read there, after the temps of the operands that run code) */
  if (use_temps && ai < fixed_argc && ffi_spec_is_str(spec) && c->ffi_str_raw[argv[ai]] && !hold) return;
  if (use_temps)
    ffi_arg_to_temp(&B->call, arg_at, &B->pre, as ? as_ctype : ffi_c_type(spec), tb, ai,
                    hold || (root_strs && ffi_spec_is_str(spec) && ffi_str_arg_collectable(c, argv[ai])));
  else if (hold)
    ffi_arg_hold(&B->call, arg_at, &B->pre, tb, ai);
}

/* Convert the raw FFI call expression `call_text` into its Ruby-side return representation. */
static void emit_ffi_return(Compiler *c, int id, const char *ret_spec, const char *call_text, Buf *b) {
  if (sp_streq(ret_spec, "void")) {
    buf_printf(b, "(%s, (sp_int)0)", call_text);
  } else if (sp_streq(ret_spec, "ptr")) {
    buf_printf(b, "sp_box_foreign_ptr((void *)(%s))", call_text);
  } else if (sp_streq(ret_spec, "str") || sp_streq(ret_spec, "binstr")) {
    int bytes = !native_handle_wanted(c, id);
    if (bytes) buf_puts(b, "sp_strbuf_read(");
    if (sp_streq(ret_spec, "str")) buf_printf(b, "sp_String_from_cstr(%s)", call_text);
    else {
      int tp = ++g_tmp;
      buf_printf(b, "({ const char *_t%d = %s; sp_String_from_cbinstr(_t%d, sp_ffi_bin_len); })", tp, call_text, tp);
    }
    if (bytes) buf_puts(b, ")");
  } else if (ffi_int64_boxes(ret_spec)) {
    buf_printf(b, "%s((%s)(%s))", ffi_spec_int64(ret_spec) == FFI_U64 ? "sp_box_u64" : "sp_box_i64",
               ffi_c_type(ret_spec), call_text);
  } else if (sp_streq(ret_spec, "float") || sp_streq(ret_spec, "double")) {
    buf_printf(b, "((sp_float)(%s))", call_text);
  } else {
    buf_printf(b, "((sp_int)(%s))", call_text);
  }
}

/* FFI function call dispatch: `Module.func(...)` where Module declared `ffi_func`. */
static int emit_ffi_func_call(Compiler *c, int id, const char *rcmod, const char *name,
                              int argc, const int *argv, Buf *b) {
  int fi = -1;
  for (int i = 0; i < c->n_ffi_funcs; i++)
    if (sp_streq(c->ffi_funcs[i].mod, rcmod) && sp_streq(c->ffi_funcs[i].name, name)) { fi = i; break; }
  if (fi < 0) return 0;
  const char *ret_spec = c->ffi_funcs[fi].ret;
  int is_void_ret = sp_streq(ret_spec, "void");
  int call_argc = c->ffi_funcs[fi].nargs;
  int takes_cb = 0;
  for (int hi = 0; hi < call_argc; hi++)
    if (ffi_find_callback(c, rcmod, c->ffi_funcs[fi].args[hi]) >= 0) { takes_cb = 1; break; }
  int is_vararg = call_argc > 0 && sp_streq(c->ffi_funcs[fi].args[call_argc - 1], "varargs");
  if (is_vararg && c->ffi_funcs[fi].offload)
    unsupported_feature(c, id, "ffi_func offload: true on a variadic function");
  int fixed_argc = is_vararg ? call_argc - 1 : call_argc;
  int blocking = c->ffi_funcs[fi].blocking && !is_vararg;
  int iob_cls = ffi_iobuffer_class(c), iob_temps = 0, nstr_args = 0;
  for (int ai = 0; ai < fixed_argc && ai < argc; ai++) {
    const char *spec = c->ffi_funcs[fi].args[ai];
    if (ffi_spec_is_str(spec) && strbuf_slot_has(c, argv[ai])) nstr_args++;
    const FfiSpecInfo *psi = ffi_spec_lookup(spec);
    if (!psi || !sp_streq(psi->c_type, "void *")) continue;
    if (c->ffi_funcs[fi].arg_struct && c->ffi_funcs[fi].arg_struct[ai]) continue;
    Repr par = repr_of(c, argv[ai]);
    if (par.kind == RK_BOXED && iob_cls >= 0) { iob_temps = 1; continue; }
    if (!ty_is_object(par.as_ty)) continue;
    if (ty_object_class(par.as_ty) == iob_cls) { iob_temps = 1; continue; }
    if (!c->classes[ty_object_class(par.as_ty)].is_native_class)
      unsupported(c, argv[ai], "ffi pointer argument (a Ruby object has no C address; pass an IO::Buffer, a String or a :ptr value)");
  }
  int root_strs = 0;
  if (takes_cb || blocking || c->has_active_ffi_callback)
    for (int ai = 0; ai < argc && !root_strs; ai++)
      root_strs = (ai < fixed_argc ? ffi_spec_is_str(c->ffi_funcs[fi].args[ai])
                                   : is_vararg && repr_as_ty(c, argv[ai]) == TY_STRING) &&
                  ffi_str_arg_collectable(c, argv[ai]);
  /* (a borrowed String beside an operand that runs code is read last: the others go to temps ahead of the call) */
  int raw_late = 0;
  for (int ai = 0; ai < argc && ai < fixed_argc && !raw_late; ai++)
    if (ffi_spec_is_str(c->ffi_funcs[fi].args[ai]) && c->ffi_str_raw[argv[ai]])
      for (int aj = 0; aj < argc && !raw_late; aj++) {
        NodeKind kj = nt_kind(c->nt, argv[aj]);
        if (aj != ai && !c->ffi_str_raw[argv[aj]] && !(nt_is_read_or_lit_kind(kj) && kj != NK_ClassVariableReadNode && kj != NK_ConstantPathNode)) raw_late = 1;
      }
  int use_temps = blocking || iob_temps || nstr_args >= 2 || root_strs || raw_late;
  int hold_strs = !root_strs && ffi_str_arg_beside_alloc(c, fi, argc, argv, fixed_argc, is_vararg);
  FfiCallBufs B = {0};
  int tb = use_temps || hold_strs ? ++g_tmp : 0;
  if (is_vararg && fixed_argc == 0)
    buf_printf(&B.call, "((%s (*)(...))%s)", ffi_c_type(ret_spec),
               c->ffi_funcs[fi].csym ? c->ffi_funcs[fi].csym : c->ffi_funcs[fi].name);
  else ffi_extern_name(c, fi, &B.call);
  buf_puts(&B.call, "(");
  for (int ai = 0; ai < fixed_argc && ai < argc; ai++) {
    if (ai) buf_puts(&B.call, ", ");
    emit_ffi_fixed_arg(c, fi, rcmod, ai, fixed_argc, argv, iob_cls, is_vararg, use_temps, root_strs, hold_strs, tb, &B);
  }
  if (is_vararg) {
    for (int ai = fixed_argc; ai < argc; ai++) {
      if (ai) buf_puts(&B.call, ", ");
      size_t arg_at = B.call.len;
      TyKind at = repr_as_ty(c, argv[ai]);
      if (at == TY_INT || at == TY_BOOL) { buf_puts(&B.call, "((sp_int)("); emit_int_expr(c, argv[ai], &B.call); buf_puts(&B.call, "))"); }
      else if (at == TY_FLOAT) { buf_puts(&B.call, "((double)("); emit_expr(c, argv[ai], &B.call); buf_puts(&B.call, "))"); }
      else if (at == TY_STRING) emit_expr(c, argv[ai], &B.call);
      else if (at == TY_POLY) { buf_puts(&B.call, "((long long)sp_ffi_vararg_i64("); emit_expr(c, argv[ai], &B.call); buf_puts(&B.call, "))"); }
      else {
        free(B.call.p); free(B.pre.p); free(B.base.p); free(B.hold.p); free(B.rel.p);
        unsupported(c, argv[ai], "ffi variadic argument (needs a concrete int/float/str type)");
      }
      /* (beside a borrowed String read last, a variadic operand runs ahead of the call too) */
      if (root_strs || raw_late)
        ffi_arg_to_temp(&B.call, arg_at, &B.pre,
                        at == TY_STRING ? "const char *" : at == TY_FLOAT ? "double" : at == TY_POLY ? "long long" : "sp_int",
                        tb, ai, at == TY_STRING && ffi_str_arg_collectable(c, argv[ai]));
      else if (hold_strs && ffi_str_arg_fresh(c, fi, ai, argv, fixed_argc, is_vararg))
        ffi_arg_hold(&B.call, arg_at, &B.pre, tb, ai);
    }
  }
  buf_puts(&B.call, ")");
  int rs = c->ffi_funcs[fi].ret_struct;
  char ret_ctype[192];
  if (rs) snprintf(ret_ctype, sizeof ret_ctype, "sp_ffi_struct_%s_%s",
                   c->ffi_structs[rs - 1].mod, c->ffi_structs[rs - 1].name);
  else snprintf(ret_ctype, sizeof ret_ctype, "%s", ffi_c_type(ret_spec));
  if (blocking && c->ffi_funcs[fi].offload) {
    Buf w = {0};
    ffi_emit_offload(c, fi, B.call.p, ret_spec, is_void_ret, fixed_argc, &w, B.pre.p, B.base.p, B.hold.p, B.rel.p);
    free(B.call.p); B.call = w;
  } else if (blocking) {
    Buf w = {0};
    const char *pp = B.pre.p ? B.pre.p : "", *bp = B.base.p ? B.base.p : "";
    const char *hp = B.hold.p ? B.hold.p : "", *rp = B.rel.p ? B.rel.p : "";
    if (is_void_ret)
      buf_printf(&w, "({ %s%s%ssp_native_enter(); %s; sp_native_leave(); %s})", pp, bp, hp, B.call.p, rp);
    else
      buf_printf(&w, "({ %s%s%s%s _b%d_r; sp_native_enter(); _b%d_r = %s; sp_native_leave(); %s_b%d_r; })",
                 pp, bp, hp, ret_ctype, tb, tb, B.call.p, rp, tb);
    free(B.call.p); B.call = w;
  } else if (use_temps || hold_strs) {
    Buf w = {0};
    const char *pp = B.pre.p ? B.pre.p : "", *bp = B.base.p ? B.base.p : "";
    if (is_void_ret) buf_printf(&w, "({ %s%s%s; })", pp, bp, B.call.p);
    else buf_printf(&w, "({ %s%s%s _b%d_r = %s; _b%d_r; })", pp, bp, ret_ctype, tb, B.call.p, tb);
    free(B.call.p); B.call = w;
  }
  if (rs) {
    char head[256]; snprintf(head, sizeof head, "%s_copy(", ret_ctype);
    buf_insert_at(&B.call, 0, head);
    buf_puts(&B.call, ")");
  }
  free(B.pre.p); free(B.base.p); free(B.hold.p); free(B.rel.p);
  emit_ffi_return(c, id, ret_spec, B.call.p, b);
  free(B.call.p);
  return 1;
}

/* FFI module accessors: `ffi_buffer`, `ffi_read_*`, `ffi_struct` (`_new`,
   `_get_*`, `_set_*`), and `ffi_write_*`. */
static int emit_ffi_module_accessor(Compiler *c, int id, const char *rcmod, const char *name,
                                    int argc, const int *argv, Buf *b) {
  for (int i = 0; i < c->n_ffi_bufs; i++)
    if (sp_streq(c->ffi_bufs[i].mod, rcmod) && sp_streq(c->ffi_bufs[i].name, name)) {
      buf_printf(b, "sp_box_foreign_ptr((void *)sp_ffi_buf_%s_%s)", c->ffi_bufs[i].mod, c->ffi_bufs[i].name);
      return 1;
    }
  for (int i = 0; i < c->n_ffi_readers; i++)
    if (sp_streq(c->ffi_readers[i].mod, rcmod) && sp_streq(c->ffi_readers[i].name, name)) {
      if (argc < 1) break;
      const char *kind = c->ffi_readers[i].kind;
      int off = c->ffi_readers[i].offset;
      ffi_check_buffer_bounds(c, id, argv[0], kind, off, "read");
      if (kind && sp_streq(kind, "ptr")) {
        int rt3 = ++g_tmp;
        buf_printf(b, "({ void *_t%d = (*(void **)", rt3);
        emit_ffi_buf_addr(c, argv[0], off, b);
        buf_printf(b, "); sp_box_foreign_ptr(_t%d); })", rt3);
      } else {
        const char *ctype = ffi_scalar_ctype(kind);
        if (!ctype) ctype = "uint32_t";
        buf_printf(b, "((%s)(*(%s *)", ffi_scalar_is_float(kind) ? "sp_float" : "sp_int", ctype);
        emit_ffi_buf_addr(c, argv[0], off, b);
        buf_puts(b, "))");
      }
      return 1;
    }
  int fsi, ffi;
  int fsm = ffi_struct_method(c, rcmod, name, &fsi, &ffi);
  if (fsm == FFI_SM_NEW) {
    buf_printf(b, "sp_box_foreign_ptr(calloc(1, sizeof(sp_ffi_struct_%s_%s)))",
               c->ffi_structs[fsi].mod, c->ffi_structs[fsi].name);
    return 1;
  }
  if (fsm == FFI_SM_GET && argc >= 1) {
    const char *sm2 = c->ffi_structs[fsi].mod, *sn2 = c->ffi_structs[fsi].name;
    const char *spec = c->ffi_structs[fsi].fields[ffi].spec, *fname = c->ffi_structs[fsi].fields[ffi].name;
    TyKind rt2 = ffi_spec_to_ty(spec);
    buf_puts(b, rt2 == TY_POLY ? "sp_box_foreign_ptr((void *)("
              : rt2 == TY_STRING ? "((const char *)("
              : rt2 == TY_FLOAT ? "((sp_float)(" : "((sp_int)(");
    buf_printf(b, "((sp_ffi_struct_%s_%s *)", sm2, sn2);
    emit_ffi_voidp_expr(c, argv[0], b);
    buf_printf(b, ")->%s))", fname);
    return 1;
  }
  if (fsm == FFI_SM_SET && argc >= 2) {
    const char *sm2 = c->ffi_structs[fsi].mod, *sn2 = c->ffi_structs[fsi].name;
    const char *spec = c->ffi_structs[fsi].fields[ffi].spec, *fname = c->ffi_structs[fsi].fields[ffi].name;
    TyKind rt2 = ffi_spec_to_ty(spec);
    buf_printf(b, "(((sp_ffi_struct_%s_%s *)", sm2, sn2);
    emit_ffi_voidp_expr(c, argv[0], b);
    buf_printf(b, ")->%s = (%s)", fname, ffi_c_type(spec));
    if (rt2 == TY_POLY) emit_ffi_voidp_expr(c, argv[1], b);
    else if (rt2 == TY_STRING) { buf_puts(b, "("); emit_str_expr(c, argv[1], b); buf_puts(b, ")"); }
    else if (rt2 == TY_FLOAT) emit_ffi_num_arg(c, argv[1], repr_as_ty(c, argv[1]), spec, 1, b);
    else if (rt2 == TY_BOOL) emit_ffi_num_arg(c, argv[1], repr_as_ty(c, argv[1]), spec, 0, b);
    else { buf_puts(b, "("); emit_int_expr(c, argv[1], b); buf_puts(b, ")"); }
    buf_puts(b, ", sp_box_nil())");
    return 1;
  }
  for (int i = 0; i < c->n_ffi_writers; i++)
    if (sp_streq(c->ffi_writers[i].mod, rcmod) && sp_streq(c->ffi_writers[i].name, name)) {
      if (argc < 2) break;
      const char *kind = c->ffi_writers[i].kind;
      int off = c->ffi_writers[i].offset, tv = ++g_tmp;
      ffi_check_buffer_bounds(c, id, argv[0], kind, off, "write");
      if (kind && sp_streq(kind, "ptr")) {
        buf_printf(b, "({ void *_t%d = ", tv);
        emit_ffi_voidp_expr(c, argv[1], b);
        buf_puts(b, "; *(void **)");
        emit_ffi_buf_addr(c, argv[0], off, b);
        buf_printf(b, " = _t%d; sp_box_foreign_ptr(_t%d); })", tv, tv);
      } else {
        const char *ctype = ffi_scalar_ctype(kind);
        if (!ctype) ctype = "uint32_t";
        int fl = ffi_scalar_is_float(kind);
        buf_printf(b, "({ %s _t%d = (%s)(", ctype, tv, ctype);
        if (fl) emit_ffi_num_arg(c, argv[1], repr_of(c, argv[1]).as_ty, "double", 1, b);
        else emit_int_expr(c, argv[1], b);
        buf_printf(b, "); *(%s *)", ctype);
        emit_ffi_buf_addr(c, argv[0], off, b);
        buf_printf(b, " = _t%d; (%s)_t%d; })", tv, fl ? "sp_float" : "sp_int", tv);
      }
      return 1;
    }
  return 0;
}

/* `obj.attr = val` in expression position (field store or setter-assign value). */
static int emit_cmethod_attr_expr(Compiler *c, int id, const NodeTable *nt, const char *name,
                                  int recv, int argc, const int *argv, Buf *b) {
  TyKind art = repr_as_ty(c, recv);
  if (!ty_is_object(art)) return 0;
  char local[256];
  char *base = setter_base_of(name, local, sizeof local);
  if (!base) return 0;
  int arc = ty_object_class(art), adefc = -1;
  int awins = cplan_attr_writer_field(c, id, arc, base, name, &adefc);
  if (awins && cplan_subclass_dispatch(c, id, arc, name)) awins = 0;
  int owner = adefc < 0 ? arc : adefc;
  HolderRef ah;
  int aiv = awins && holder_ivar_attr(c, owner, base, &ah) ? ah.idx : -1;
  if (base != local) free(base);
  if (aiv >= 0) {
    if (emit_or_take_back(c, id, b, emit_vis_refusal)) return 1;
    if (emit_attr_count_refusal(c, id, recv, argc, argv, 1, b)) return 1;
    int atmp = ++g_tmp;
    char aself[32]; snprintf(aself, sizeof aself, "_t%d", atmp);
    buf_printf(b, "({ sp_%s *_t%d = ", c->classes[arc].c_name, atmp); emit_expr(c, recv, b); buf_puts(b, "; ");
    ViewMark mark = view_mark();
    if (!(argc == 1 && emit_attr_writer_splat_store(c, id, &ah, owner, arc, atmp, aself, argv[0], b))) {
      emit_attr_store_pre(c, arc, aself, argc ? argv[0] : -1, ah.r.as_ty, 1, b);
      emit_attr_store_value(c, id, &ah, owner, atmp, aself, argc, argv, b);
    }
    view_unwind(mark);
    return 1;
  }
  if (argc == 1 && cplan_has_method(c, id, arc, name, 0) &&
      nt_ref(nt, id, "block") < 0 && g_arm.effect_id != id &&
      call_is_setter_assign(nt, id) && emit_setter_assign_value(c, id, argv, b))
    return 1;
  return 0;
}

/* a call on a module or a class: native and FFI functions, singleton accessors, a writer in an instance_eval block, class methods */
int emit_call_cmethod_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  const char *cmod = (recv >= 0 && nt_is_const_ref_kind(nt_kind(nt, recv))) ? key_name(c, recv) : NULL;
  if (cmod) {
    if (emit_native_func_call(c, id, nt, cmod, name, argc, argv, b)) return 1;
    if (emit_ffi_func_call(c, id, cmod, name, argc, argv, b)) return 1;
    if (emit_ffi_module_accessor(c, id, cmod, name, argc, argv, b)) return 1;
  }
  /* Module.field = val / Module.field -> singleton accessor sg_Mod_field */
  if (recv >= 0) {
    NodeKind rk = nt_kind(nt, recv);
    int sci = rk == NK_SelfNode ? class_body_self_ci(c, recv) : -1;
    if (sci >= 0 && c->classes[sci].name && emit_sg_accessor(c, id, sci, c->classes[sci].name, name, argc, argv, b)) return 1;
    if (nt_is_const_ref_kind(rk)) {
      int ci = const_node_class_index(c, recv);
      if (ci >= 0 && c->classes[ci].name && emit_sg_accessor(c, id, ci, c->classes[ci].name, name, argc, argv, b)) return 1;
    }
  }
  /* self.field = val / self.field inside a class method or module body (or receiverless via extend) */
  if ((recv >= 0 && nt_kind(nt, recv) == NK_SelfNode) ||
      (recv < 0 && argc == 0 && nt_ref(nt, id, "block") < 0)) {
    Scope *sgencl = comp_scope_of(c, id);
    int sg_cid = (sgencl && sgencl->is_cmethod && sgencl->class_id >= 0)
                 ? sgencl->class_id : g_cg.self.class_body_id;
    if (sg_cid >= 0 && emit_sg_accessor(c, id, sg_cid, c->classes[sg_cid].name, name, argc, argv, b))
      return 1;
  }
  if (recv >= 0 && emit_cmethod_attr_expr(c, id, nt, name, recv, argc, argv, b)) return 1;
  const CplanAccessorArms *a = cplan_recorded_accessor(c, id);
  if (a) { emit_accessor_call(c, id, recv, a, b); return 1; }
  return emit_call_const_cmethod_arms(c, id, b, nt, name, recv);
}

/* See codegen_internal.h. */
void emit_pf_call_value(Compiler *c, int id, const Scope *pf, const char *call, Buf *b) {
  /* (the clone answers what its yields make it, boxed where they may differ; the call is typed by this site's
     block) */
  Repr slot_tr = repr_of(c, id);
  TyKind kr = (TyKind)pf->ret;
  if (slot_tr.kind == RK_BOXED && kr != TY_POLY && kr != TY_UNKNOWN && kr != TY_VOID && !method_is_void(pf))
    emit_boxed_ret_call(c, pf, call, b);
  else if (kr == TY_POLY && slot_tr.kind != RK_BOXED && slot_tr.as_ty != TY_UNKNOWN && slot_tr.as_ty != TY_VOID &&
           is_scalar_ret(slot_tr.as_ty))
    emit_unbox_text(c, slot_tr.as_ty, call, b);
  else
    buf_puts(b, call);
}

/* The user target on a constant, also reached before builtin dispatch. */
int emit_call_const_cmethod_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv) {
  if (recv >= 0) {
    NodeKind rk = nt_kind(nt, recv);
    /* (a class body's self is its class, as the constant would be) */
    int bci = rk == NK_SelfNode ? class_body_self_ci(c, recv) : -1;
    const char *rname = bci >= 0 ? c->classes[bci].name : key_name(c, recv);
    const char *builtin = bci < 0 ? const_reopen_builtin_name(c, recv) : NULL;
    if (builtin) rname = builtin;
    if (nt_is_const_ref_kind(rk) || bci >= 0) {
      int ci = bci >= 0 ? bci : const_node_class_index(c, recv);
      int defcls = -1, mi = -1, named = 0;
      /* the target is the call's plan (call_plan.c): the constant's class
         method, or a method the program adds to Class (its owner, not the
         constant's class, is then the plan's) */
      const CallPlan pl = cplan_user(c, id);
      if (pl.mi >= 0 && pl.via == UC_CMETH) {
        mi = pl.mi;
        defcls = c->scopes[mi].class_id;
        if (g_plan_check) cplan_served("cmethod-on-constant");
        if (pl.owner_ci != ci) { ci = builtin_class_id(rname); named = ci == 0; }
      }
      /* a yielding method the call did not splice (its `&b` is a cell, a block of the body capturing it): the
         proc-form clone, which takes the block as its last parameter, is the function there is */
      int kmi = mi >= 0 && c->scopes[mi].yields ? scope_unspliced_fn(c, mi) : -1;
      if (kmi >= 0 && kmi != mi) {
        Scope *ks = &c->scopes[kmi];
        nd_callee(c, id, kmi, defcls, 0);
        Buf cb = {0}, rv = {0};
        buf_printf(&cb, "%s(", mc_method(c, ks));
        if (named && rname && (builtin || builtin_class_known(rname))) {
          emit_builtin_class_value(c, rname, &rv);
          ci = -2;
        }
        else if (bci < 0 && cplan_rt_family(c, ci)) emit_expr(c, recv, &rv);
        const char *lead1 = emit_cmethod_self_cls_arg(c, kmi, ci, rv.p, &cb);
        free(rv.p);
        emit_args_filled(c, kmi, nt_ref(nt, id, "arguments"), lead1, &cb);
        emit_cmethod_block_arg(c, id, ks, -1, &cb);
        buf_puts(&cb, ")");
        emit_pf_call_value(c, id, ks, cb.p, b);
        free(cb.p);
        return 1;
      }
      if (mi >= 0) {
        nd_callee(c, id, mi, defcls, 0);
        int w1 = cm_ret_wants_oint(c, id, &c->scopes[mi]);
        cm_ret_open(&c->scopes[mi], w1, b);
        buf_printf(b, "%s(", mc_method(c, &c->scopes[mi]));
        /* (a constant of a site's family may hold a class made at run
           time: its value is the receiving class) */
        Buf rv; memset(&rv, 0, sizeof rv);
        /* (a builtin with no id of its own, on a method the program adds to Class or Module: its named value) */
        if (named && rname && (builtin || builtin_class_known(rname))) {
          emit_builtin_class_value(c, rname, &rv);
          ci = -2;
        }
        else if (bci < 0 && cplan_rt_family(c, ci)) emit_expr(c, recv, &rv);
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
   Range, a String Range) is copied into a new box, and a String may be
   boxed as a new handle. */
int boxed_arg_wants_root(Compiler *c, int node) {
  Repr tr = repr_of(c, node);
  TyKind t = tr.as_ty;
  if (t == TY_INT || t == TY_FLOAT || t == TY_BOOL || t == TY_NIL || t == TY_SYMBOL || t == TY_CLASS)
    return 0;
  if (comp_ty_value_obj(c, t) || ty_is_struct_valued(t)) return 1;
  if ((ty_is_string(t))) return 1;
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
    char mvn[300]; snprintf(mvn, sizeof mvn, "%s", k->ivars[m]);   /* (a subclass of a Struct class has no readers of its own) */
    HolderRef mh;
    if (!holder_ivar_named(c, ci, mvn, IVS_INST | IVS_CLASS, &mh) || mh.r.kind != RK_OPT) continue;
    char set[160]; ivar_nilbit_set(c, ci, mh.idx, obj, set, sizeof set);
    buf_printf(out, "%s; ", set);
  }
}
/* The defaults of initialize `initm` as emit_args_filled writes them, for a
   `k.new` arm. Under --defer-refusals a default the compiler refuses is no
   reason to lose the call for the classes it does not concern: the arm's
   text is rolled back and 0 answered, with the refusal's message in msg, for
   the arm to raise it (emit_stmt_or_defer's rule, one arm wide). */
static int ctor_defaults_or_defer(Compiler *c, int initm, Buf *out, char *msg, size_t msz) {
  if (!defer_refusals_at(c, c->scopes[initm].def_node) || !g_unsup.armed || g_unsup.probe || g_unsup.quiet) {
    emit_args_filled(c, initm, -1, "", out);
    return 1;
  }
  DeferMark dm; defer_mark(c, &dm, out);
  volatile int ok = 0;
  if (setjmp(g_unsup.recover) == 0) {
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
/* `case ci:` raising for the block the class's yielding initialize cannot take (ctor_block_arm_refused) */
void ctor_block_refused_arm(Compiler *c, int id, int ci, int eval_args, Buf *b) {
  char msg[400];
  const char *cn = class_ruby_name(c, ci);
  snprintf(msg, sizeof msg, "new with a block on a class value only the run names: %s's initialize yields, and takes a block only as a literal spliced in", cn ? cn : c->classes[ci].name);
  if (!eval_args) { ctor_deferred_arm(ci, msg, b); return; }
  /* (the keyword form evaluates the arguments inside the arm it takes: this arm runs them first too, as CRuby
     evaluates a call's arguments before the call, `klass.new(*make_args(), &blk)`) */
  int argc = 0; const int *argv = call_args(c->nt, id, &argc);
  /* (each argument's prelude beside its own evaluation, in the arguments' order: a keyword value's prelude
     ahead of an earlier splat's evaluation ran it first) */
  Buf eff = {0};
  Buf *sv_pre = g_pre;
  for (int a = 0; a < argc; a++) {
    int v = argv[a];
    if (nt_kind(c->nt, v) == NK_BlockArgumentNode) continue;
    if (nt_kind(c->nt, v) == NK_SplatNode && nt_ref(c->nt, v, "expression") >= 0) v = nt_ref(c->nt, v, "expression");
    Buf pre = {0}, one = {0};
    g_pre = &pre;
    emit_expr_for_effect(c, v, &one);
    g_pre = sv_pre;
    buf_printf(&eff, "%s(void)(%s); ", pre.p ? pre.p : "", one.p ? one.p : "");
    free(pre.p); free(one.p);
  }
  buf_printf(b, "case %d: { %s", ci, eff.p ? eff.p : "");
  buf_puts(b, "sp_raise_cls(\"NotImplementedError\", \""); emit_c_escaped(b, msg); buf_puts(b, "\"); } break;");
  free(eff.p);
}


/* Emit one dynamic `.new(args)` switch arm body (shared by TY_CLASS and
   TY_POLY positional constructor dispatches). `kw_ctor` extracts keyword_init
   struct members from atmp[0]; `gen_ctor` enables Struct/Data member nilbit
   tracking (#9093). */
static void emit_ctor_dyn_arm_body(Compiler *c, int id, int ci, int initm, int np, int argc,
                                   const int *argv, const int *atmp, int rt2, const char *rtid,
                                   int kw_ctor, int gen_ctor, Buf *b) {
  Scope *is = initm >= 0 ? &c->scopes[initm] : NULL;
  ArgLayout L;
  /* a Data's own initialize takes the arguments as keywords named by the
     members (data_new_kw_class): no positional, and each keyword parameter
     the argument of its name */
  int dk = data_new_kw_class(c, ci, initm, argc), npos = dk >= 0 ? 0 : argc;
  arg_layout(c, is, NULL, npos, -1, 0, &L);
  for (int j = 0; dk >= 0 && j < is->nparams; j++) {
    const char *pn = is->pnames ? is->pnames[j] : NULL;
    int a = pn && callee_param_is_declared_kwarg(c, is, pn) ? data_member_arg(&c->classes[dk], pn, argc) : -1;
    if (a >= 0) { L.from[j] = ARG_NODE; L.arg[j] = a; }
    /* (the arm of a boxed `[]`, whose arguments the binding does not give
       this initialize: a boxed one may be of another class than a typed
       keyword holds, and the unbox would misread it. The class has no
       arm, as for an argument of another type, ctor_arm_incompat) */
    LocalVar *kp = a >= 0 && poly_new_only_for(id) && argv ? scope_local(is, pn) : NULL;
    TyKind kt = kp ? repr_of_slot(c, kp).as_ty : TY_POLY, at = kp ? repr_as_ty(c, argv[a]) : TY_POLY;
    if (kt != TY_POLY && kt != TY_UNKNOWN && (at == TY_POLY || at == TY_UNKNOWN)) { arg_layout_free(&L); return; }
  }
  if (ctor_arm_incompat(c, is, &L, argv)) { arg_layout_free(&L); return; }
  int pd_uid = is && call_defaults_ordered(c, is, &L) ? ++g_tmp : 0, pd_base = g_ren.n;
  Buf pdpre = {0}, ab = {0};
  Buf afill; memset(&afill, 0, sizeof afill);   /* nil bytes of given members (#9093) */
  /* a default reading the instance: allocate first, then run initialize
     on the object with self bound to it, as emit_ctor_alloc_init does */
  const char *sv_cs = g_cg.self.ctor_self, *sv_csd = g_cg.self.ctor_self_deref;
  char *selftxt = NULL;
  int self_t = -1;
  if (ctor_needs_self_defaults(c, initm, npos)) {
    self_t = ctor_alloc_decl(c, ci, rtid, &pdpre);
    selftxt = ctor_self_text(c, ci, initm, self_t);
    g_cg.self.ctor_self = selftxt;
    g_cg.self.ctor_self_deref = comp_ty_value_obj(c, ty_object(ci)) ? "." : "->";
  }
  /* the arm's own statements, a default's hoists among them: ahead of
     the switch they ran for every class */
  Buf *sv_pre = g_pre;
  g_pre = &pdpre;
  for (int j = 0; j < np; j++) {
    if (j) buf_puts(&ab, ", ");
    if (is) {
      Buf ub; memset(&ub, 0, sizeof ub);
      if (dk >= 0 && j == is->kwrest_idx) emit_ctor_arm_data_kwrest(c, &c->classes[dk], is, argc, atmp, &pdpre, &ub);
      else emit_ctor_arm_param(c, is, j, &L, atmp, &pdpre, &ub);
      ctor_arm_arg(c, is, j, ub.p ? ub.p : "", pd_uid, &pdpre, &ab); free(ub.p);
      continue;
    }
    TyKind pt = TY_POLY;
    int pt_h = 0;
    int mvi = -1;
    /* a generated member constructor takes the member's own slot type */
    if (gen_ctor || c->classes[ci].is_struct) {
      char mvn[300]; snprintf(mvn, sizeof mvn, "%s", c->classes[ci].ivars[j]);
      HolderRef mh;
      mvi = holder_ivar_named(c, ci, mvn, IVS_INST | IVS_CLASS, &mh) ? mh.idx : -1;
      if (mvi >= 0 && mh.r.as_ty != TY_UNKNOWN) {
        pt = mh.r.as_ty;
        pt_h = mh.r.handle;
      }
    }
    if (kw_ctor) {
      char probe[420];
      snprintf(probe, sizeof probe,
               "sp_poly_hash_probe(_t%d, sp_box_sym(sp_sym_intern(\"%s\")), &_kwf)",
               atmp[0], c->classes[ci].ivars[j] + 1);
      buf_puts(&ab, "({ sp_bool _kwf; sp_RbVal _kwv = ");
      buf_puts(&ab, probe);
      buf_puts(&ab, "; (void)_kwf; ");
      if (pt == TY_POLY) buf_puts(&ab, "_kwv");
      else emit_unbox_repr(c, repr_rendered(c, pt, pt_h), "_kwv", &ab);
      buf_puts(&ab, "; })");
      continue;
    }
    if (j >= argc) { buf_puts(&ab, pt_h ? "NULL" : default_value_from_compiler(c, pt)); continue; }   /* a nil-filled member */
    char tn[24]; snprintf(tn, sizeof tn, "_t%d", atmp[j]);
    /* an Integer or Float member that can hold nil takes the argument's
       value, and its nil byte where the argument is nil, as the direct
       `S.new(x, nil)` sets it (#9093) */
    if (gen_ctor && mvi >= 0 && oint_kind(pt) && ivar_has_nilbit(c, ci, mvi) && !c->classes[ci].is_value_type) {
      buf_printf(&ab, "%s(%s).v", oint_unbox(pt), tn);
      char set[200]; ivar_nilbit_set(c, ci, mvi, "_s->", set, sizeof set);
      buf_printf(&afill, "if (%s(%s).nil) %s; ", oint_unbox(pt), tn, set);
      continue;
    }
    if (pt != TY_POLY) emit_unbox_repr(c, repr_rendered(c, pt, pt_h), tn, &ab);
    else buf_puts(&ab, tn);
  }
  arg_layout_free(&L);
  g_ren.n = pd_base;
  g_pre = sv_pre;
  g_cg.self.ctor_self = sv_cs; g_cg.self.ctor_self_deref = sv_csd;
  free(selftxt);
  emit_ctor_block_slot(c, id, initm, np > 0 ? ", " : "", &ab);
  emit_ctor_arm_case(c, id, ci, initm, rt2, self_t, pdpre.p, ab.p ? ab.p : "", is || kw_ctor ? -1 : argc, rtid, afill.p, b);
  free(pdpre.p); free(ab.p); free(afill.p);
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
  /* a keyword_init Struct given no argument (every member nil) or one (the
     keywords when it is a Hash, else CRuby's arity error): the exact count
     test below gave it no arm, and the arity test took the one argument as
     too many ahead of knowing it a Hash */
  if (c->classes[ci].is_struct && !c->classes[ci].is_data && c->classes[ci].kw_init > 0 && initm < 0 &&
      argc <= 1 && class_has_ctor(&c->classes[ci]) && dynamic_new_may_reach(c, id, ci)) {
    emit_struct_kw_init_cv_arm(c, ci, argc, atmp, rt2, b);
    return;
  }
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
  /* (a class the call cannot construct: the reach walk kept no initialize of
     it for this site, so a version entry the arm would call has no function
     of its own and is spelled as the class's first entry, of another count) */
  if (!dynamic_new_may_reach(c, id, ci)) return;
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
  if (c->classes[ci].is_struct && initm >= 0 && c->scopes[initm].yields) {
    /* (spliced here as at a static site, where the splice takes the call:
       emit_ctor_splice_arm) */
    emit_ctor_splice_arm(c, id, ci, rt2, rtid, b);
    return;
  }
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
      if (data_new_kw_class(c, ci, initm, argc) < 0 && !ctor_arm_takes(c, &c->scopes[initm], argc)) return;
    }
  }
  /* the arguments' places by the call's layout, and no class whose
     parameters could not hold them (ctor_arm_incompat) */
  emit_ctor_dyn_arm_body(c, id, ci, initm, np, argc, argv, atmp, rt2, rtid, kw_ctor, 0, b);
}


/* Emit one switch arm constructing class `ci` with zero arguments (filling any
   optional parameter defaults and using site-allocation when required). */
static void emit_ctor_zero_arg_default_arm(Compiler *c, int id, int ci, int initm,
                                           int rt2, const char *rtid, Buf *b) {
  /* What a default hoists (its statements, a temp) belongs to this arm:
     ahead of the switch every class's defaults ran for any class, and one
     that raises (or is refused) stopped the call for all of them. */
  Buf apre = {0};
  Buf *sv_pre = g_pre; g_pre = &apre;
  if (ctor_site_allocates(c, id, ci, initm) || ctor_needs_self_defaults(c, initm, 0)) {
    Buf av = {0};
    buf_printf(&av, c->classes[ci].is_value_type ? "sp_box_vobj_%s(" : "sp_box_obj(",
               c->classes[ci].c_name);
    emit_ctor_alloc_init(c, ci, initm, -1, id, rtid, &av);
    if (c->classes[ci].is_value_type) buf_puts(&av, ")");
    else { buf_puts(&av, ","); arysub_box_id(c, ty_object(ci), &av); buf_puts(&av, ")"); }
    g_pre = sv_pre;
    buf_printf(b, "case %d: { %s_t%d=%s; } break;", ci, apre.p ? apre.p : "", rt2, av.p);
    free(av.p); free(apre.p);
    return;
  }
  Buf ab = {0};
  char dmsg[2600];
  if (initm >= 0 && c->scopes[initm].nparams > 0 &&
      !ctor_defaults_or_defer(c, initm, &ab, dmsg, sizeof dmsg)) {
    g_pre = sv_pre;
    ctor_deferred_arm(ci, dmsg, b);
    free(ab.p); free(apre.p);
    return;
  }
  emit_ctor_block_slot(c, id, initm, ab.p && ab.p[0] ? ", " : "", &ab);
  /* (a site class's constructor takes the class first) */
  Buf ra = {0};
  const char *rl = emit_ctor_rt_arg(c, ci, rtid, &ra);
  if (ab.p && ab.p[0]) buf_printf(&ra, "%s%s", rl, ab.p);
  free(ab.p);
  ab = ra;
  g_pre = sv_pre;
  const char *args = ab.p ? ab.p : "";
  const char *pre = apre.p ? apre.p : "";
  /* a value-type object returns by value: box via its vobj boxer, not
     sp_box_obj which expects a heap pointer (#2450) */
  if (c->classes[ci].is_value_type) {
    buf_printf(b, "case %d: { %s_t%d=sp_box_vobj_%s(sp_%s_new(%s)); } break;",
               ci, pre, rt2, c->classes[ci].c_name, c->classes[ci].c_name, args);
  } else {
    /* an Array subclass instance is boxed as its Array (arysub_box_id) */
    buf_printf(b, "case %d: { %s_t%d=sp_box_obj(sp_%s_new(%s),",
               ci, pre, rt2, c->classes[ci].c_name, args);
    arysub_box_id(c, ty_object(ci), b);
    buf_puts(b, "); } break;");
  }
  free(ab.p); free(apre.p);
}

/* .new WITH arguments on a Class value whose class is only known at run time
   (or `self.new(args)` in a class method, #3415 / #4202). */
static int emit_class_value_new_args_arms(Compiler *c, int id, Buf *b, const NodeTable *nt,
                                          int recv, int argc, const int *argv) {
  if (!(class_recv_is_dynamic(c, recv) || nt_kind(nt, recv) == NK_SelfNode) ||
      repr_of(c, id).kind != RK_BOXED)
    return 0;
  int kt = ++g_tmp, rt2 = ++g_tmp;
  /* Keyword arguments, *splat, or splicing block: lay out args per class (#4845). */
  int args = nt_ref(nt, id, "arguments");
  if (nt_args_has_keywords(nt, args) || nt_args_has_splat(nt, args) ||
      ctor_block_splices(c, id)) {
    emit_class_value_new_kw(c, id, recv, 0, b);
    return 1;
  }
  int *atmp = sp_xcalloc((size_t)argc, sizeof(int));
  buf_printf(b, "({ sp_Class _t%d = ", kt); emit_expr(c, recv, b); buf_puts(b, "; ");
  CgCtorBlock sv_cbt = ctor_block_enter(c, id, b);
  for (int a = 0; a < argc; a++) {
    atmp[a] = ++g_tmp;
    emit_root_boxed_node(c, argv[a], atmp[a], " ", b);
  }
  SwitchRtId sid; emit_class_value_new_switch(c, id, recv, rt2, kt, 0, &sid, b);
  const char *rtid = sid.text;
  char kv[24]; snprintf(kv, sizeof kv, "_t%d", kt);
  CtorArityArms aerr = {0};
  for (int ci = 0; ci < c->nclasses; ci++) {
    if (emit_reopened_new_arm(c, id, ci, argc, atmp, 1, 0, rt2, kv, b)) continue;
    if (is_builtin_reopen(c->classes[ci].name) || c->classes[ci].is_native_class) continue;
    if (emit_new_vis_arm(c, id, ci, 0, b)) continue;
    if (ctor_block_arm_refused(c, id, ci)) { ctor_block_refused_arm(c, id, ci, 0, b); continue; }
    if (emit_user_new_arm(c, id, ci, argc, atmp, 1, rt2, kv, b)) continue;
    if (emit_inherited_new_arm(c, id, ci, argc, atmp, rt2, b)) continue;
    emit_cv_positional_new_arm(c, id, ci, argc, argv, atmp, rt2, &aerr, rtid, b);
  }
  ctor_arity_emit(&aerr, b);
  emit_builtin_new_arms(c, id, argc, atmp, rt2, kt, 0, b);
  buf_printf(b, "} _t%d; })", rt2);
  bind_switch_rt_id(c, &sid, b);
  ctor_block_leave(sv_cbt);
  free(atmp);
  c->args_in_call = recv;
  return 1;
}

/* TY_CLASS variable .new (0 args) -> runtime switch over user classes, returns TY_POLY. */
static int emit_class_value_new_zero_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, int recv) {
  if (!nt_type(nt, recv) ||
      (nt_is_const_ref_kind(nt_kind(nt, recv)) && !class_recv_is_dynamic(c, recv)) ||
      (!nt_int(nt, id, "bcv_kept", 0) && class_var_static_ci(c, recv) >= 0) || self_class_static_ci(c, recv) >= 0)
    return 0;
  int kt = ++g_tmp, rt2 = ++g_tmp;
  buf_printf(b, "({ sp_Class _t%d = ", kt); emit_expr(c, recv, b); buf_puts(b, "; ");
  CgCtorBlock sv_cbt = ctor_block_enter(c, id, b);
  SwitchRtId sid; emit_class_value_new_switch(c, id, recv, rt2, kt, 0, &sid, b);
  const char *rtid = sid.text;
  char kv[24]; snprintf(kv, sizeof kv, "_t%d", kt);
  CtorArityArms aerr = {0};
  for (int ci = 0; ci < c->nclasses; ci++) {
    if (emit_reopened_new_arm(c, id, ci, 0, NULL, 1, 0, rt2, kv, b)) continue;
    if (is_builtin_reopen(c->classes[ci].name)) continue;
    if (comp_class_is_module(c, &c->classes[ci])) continue;   /* a module has no `new` (#3965) */
    if (emit_new_vis_arm(c, id, ci, 0, b)) continue;
    if (emit_user_new_arm(c, id, ci, 0, NULL, 1, rt2, kv, b)) continue;
    /* (Time's own `new` answers the current time, not a blank object) */
    if ((cplan_cv_ctor_builds(c, id, ci) || comp_ary_is_time(c, ci)) && emit_inherited_new_arm(c, id, ci, 0, NULL, rt2, b)) continue;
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
    /* A Struct answers a zero-arg `new` with nil-filled members (#4048). */
    if (c->classes[ci].is_struct && (initm < 0 || !ctor_site_allocates(c, id, ci, initm))) {
      int nmem = c->classes[ci].nmembers;
      Buf fills = {0};
      struct_nil_fill_stmts(c, ci, 0, "_s->", &fills);
      buf_printf(b, "case %d: { sp_%s *_s = ", ci, c->classes[ci].c_name);
      if (initm < 0) emit_struct_members_ctor_name(c, ci, b);
      else buf_printf(b, "sp_%s_new", c->classes[ci].c_name);
      buf_puts(b, "(");
      for (int mq = 0; mq < nmem; mq++) {
        if (mq) buf_puts(b, ", ");
        TyKind mt = c->classes[ci].ivar_types[mq];
        buf_puts(b, ty_is_untyped(mt) ? "sp_box_nil()" : default_value_from_compiler(c, mt));
      }
      buf_printf(b, "); %s_t%d=sp_box_obj(_s,%d); } break;", fills.p ? fills.p : "", rt2, ci);
      free(fills.p);
      continue;
    }
    emit_ctor_zero_arg_default_arm(c, id, ci, initm, rt2, rtid, b);
  }
  ctor_arity_emit(&aerr, b);
  emit_builtin_new_arms(c, id, 0, NULL, rt2, kt, 0, b);
  buf_printf(b, "} _t%d; })", rt2);
  bind_switch_rt_id(c, &sid, b);
  ctor_block_leave(sv_cbt);
  return 1;
}

/* Constructor switch for poly.new(args) when the boxed receiver holds a Class (#2888). */
static void emit_poly_new_ctor_arms(Compiler *c, int id, Buf *b, const NodeTable *nt,
                                    int recv, int argc, const int *argv) {
  int args = nt_ref(nt, id, "arguments");
  if (nt_args_has_keywords(nt, args) || nt_args_has_splat(nt, args) ||
      (argc > 0 && ctor_block_splices(c, id))) {
    emit_class_value_new_kw(c, id, recv, 1, b);
    return;
  }
  int kt = ++g_tmp, rt2 = ++g_tmp;
  int *atmp = argc ? sp_xcalloc((size_t)argc, sizeof(int)) : NULL;
  buf_printf(b, "({ sp_RbVal _t%d = ", kt); emit_expr(c, recv, b); buf_puts(b, "; ");
  CgCtorBlock sv_cbt = ctor_block_enter(c, id, b);
  for (int a = 0; a < argc; a++) {
    atmp[a] = ++g_tmp;
    buf_printf(b, "sp_RbVal _t%d = ", atmp[a]); emit_boxed(c, argv[a], b);
    buf_puts(b, "; ");
    if (boxed_arg_wants_root(c, argv[a])) {
      emit_gc_root_tmp(c, TY_POLY, atmp[a], b);
      buf_puts(b, " ");
    }
  }
  SwitchRtId sid; emit_class_value_new_switch(c, id, recv, rt2, kt, 1, &sid, b);
  const char *rtid = sid.text;
  char kv[40]; snprintf(kv, sizeof kv, "sp_unbox_class(_t%d)", kt);
  CtorArityArms aerr = {0};
  const unsigned char *only = poly_new_only_for(id);
  for (int ci = 0; ci < c->nclasses; ci++) {
    if (emit_reopened_new_arm(c, id, ci, argc, atmp, 1, 0, rt2, kv, b)) continue;
    if (!cplan_new_arm_class(c, recv, ci)) continue;
    if (only && !only[ci]) continue;
    if (emit_new_vis_arm(c, id, ci, 0, b)) continue;
    if (ctor_block_arm_refused(c, id, ci)) { ctor_block_refused_arm(c, id, ci, 0, b); continue; }
    if (emit_user_new_arm(c, id, ci, argc, atmp, 1, rt2, kv, b)) continue;
    if (emit_inherited_new_arm(c, id, ci, argc, atmp, rt2, b)) continue;
    int initm = cplan_new_arm_initialize(c, id, ci);
    if (c->classes[ci].is_struct && !c->classes[ci].is_data && c->classes[ci].kw_init > 0 && initm < 0 &&
        argc <= 1 && class_has_ctor(&c->classes[ci]) && dynamic_new_may_reach(c, id, ci)) {
      emit_struct_kw_init_cv_arm(c, ci, argc, atmp, rt2, b);
      continue;
    }
    { char am[256];
      if (ctor_arity_error(c, ci, initm, argc, am, sizeof am)) {
        ctor_arity_add(&aerr, ci, am);
        continue;
      } }
    if (!c->classes[ci].instantiated) continue;
    if (!dynamic_new_may_reach(c, id, ci)) continue;
    if (comp_class_is_module(c, &c->classes[ci])) continue;   /* a module has no `new` (#3965) */
    int np = initm >= 0 ? c->scopes[initm].nparams : 0;
    int nreq = initm >= 0 ? c->scopes[initm].nrequired : 0;
    if (argc >= nreq && emit_ctor_splice_arm(c, id, ci, rt2, rtid, b)) continue;
    int gen_ctor = c->classes[ci].is_struct && initm < 0;
    if (c->classes[ci].is_struct && initm >= 0 && c->scopes[initm].yields) continue;
    if (gen_ctor) np = nreq = c->classes[ci].nmembers;
    if (argc == 0 && nreq == 0 && np > 0) {
      emit_ctor_zero_arg_default_arm(c, id, ci, initm, rt2, rtid, b);
      continue;
    }
    int nil_fill = gen_ctor && struct_nil_fills(&c->classes[ci]);
    if (nil_fill && argc > np) {
      buf_printf(b, "case %d: sp_raise_cls(\"ArgumentError\", \"struct size differs\"); break;", ci);
      continue;
    }
    if (initm < 0) { if (!nil_fill && (argc != np || nreq != np)) continue; }
    else if (data_new_kw_class(c, ci, initm, argc) < 0 && !ctor_arm_takes(c, &c->scopes[initm], argc)) continue;
    emit_ctor_dyn_arm_body(c, id, ci, initm, np, argc, argv, atmp, rt2, rtid, 0, gen_ctor, b);
  }
  ctor_arity_emit(&aerr, b);
  emit_builtin_new_arms(c, id, argc, atmp, rt2, kt, 1, b);
  buf_printf(b, "} _t%d; })", rt2);
  bind_switch_rt_id(c, &sid, b);
  ctor_block_leave(sv_cbt);
  free(atmp);
  c->args_in_call = recv;
}

static int poly_new_has_nested_new(const NodeTable *nt, int node) {
  if (node < 0) return 0;
  if (nt_kind(nt, node) == NK_CallNode && is_new_name(nt_str(nt, node, "name"))) return 1;
  int ch;
  for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch); )
    if (poly_new_has_nested_new(nt, ch)) return 1;
  return 0;
}

/* poly.new(args): split Class vs instance method `new` when any class defines
   an instance `new`, otherwise jump straight to emit_poly_new_ctor_arms. */
static int emit_poly_new_arms(Compiler *c, int id, Buf *b, const NodeTable *nt,
                              int recv, int argc, const int *argv) {
  if (g_cg.arm.poly_new_skip == id) return 0;
  if (!poly_new_only_for(id) && repr_of(c, id).kind == RK_BOXED) {
    int inst_new = comp_name_reader_any(c, "new");   /* (a Struct's member or an attr_reader of that name too) */
    for (int k = 0; k < c->nclasses && !inst_new; k++)
      inst_new = call_target(c, -1, k, "new", CT_OWN, NULL) >= 0;
    if (inst_new) {
      int has_nested = 0;
      for (int a = 0; a < argc && !has_nested; a++)
        has_nested = poly_new_has_nested_new(nt, argv[a]);
      int hoist_recv = !view_held(recv) && (has_nested || subtree_has_side_effect(c, recv));
      int hoist = hoist_recv || has_nested;
      ViewMark vm = view_mark();
      if (hoist) {
        buf_puts(b, "({ ");
        CgPre pre = cg_pre_enter(b, 0);
        BoxedTemps *held = NULL;
        if (hoist_recv) {
          argov_reserve();
          int th = hoist_boxed_rooted(c, recv);
          view_hold_boxed_temp(c, recv, th, &held);
        }
        if (has_nested)
          hoist_dispatch_args(c, nt_ref(nt, id, "arguments"), 0);
        cg_pre_leave(pre);
      }
      buf_puts(b, "(("); emit_boxed(c, recv, b); buf_puts(b, ").tag == SP_TAG_CLASS ? ");
      emit_poly_new_ctor_arms(c, id, b, nt, recv, argc, argv);
      buf_puts(b, " : ");
      int sv_skip = g_cg.arm.poly_new_skip;
      g_cg.arm.poly_new_skip = id;
      emit_expr(c, id, b);
      g_cg.arm.poly_new_skip = sv_skip;
      buf_puts(b, ")");
      if (hoist) { view_unwind(vm); buf_puts(b, "; })"); }
      return 1;
    }
  }
  emit_poly_new_ctor_arms(c, id, b, nt, recv, argc, argv);
  return 1;
}

/* Class#allocate on own class, constant class/builtin, or dynamic class value. */
static int emit_allocate_arms(Compiler *c, int id, Buf *b, const NodeTable *nt,
                              int recv, int argc, TyKind recv_ty) {
  if (recv >= 0) {
    int oc = allocate_on_own_class(c, id);
    if (oc >= 0 && c->classes[oc].is_native_class)
      unsupported_feature(c, id, "Class#allocate on a class whose instances are a native struct (StringScanner, a package's native_struct class): the C it names has no pool. Construct the object with new.");
    if (oc >= 0 && !class_is_exc_subclass(c, oc)) { emit_own_class_alloc(c, id, oc, b); return 1; }
  }
  if (recv >= 0 && argc == 0 && recv_ty == TY_CLASS && nt_type(nt, recv) &&
      nt_is_const_ref_kind(nt_kind(nt, recv))) {
    int acid = const_node_class_index(c, recv);
    if (class_is_exc_reopen(c, acid) && !cplan_own_allocate(c, id, acid)) {
      emit_obj_alloc_expr(c, acid, "0", b);
      return 1;
    }
    /* (a reopened builtin's constant is the builtin, as the inference reads it) */
    if (acid >= 0 && is_builtin_reopen(c->classes[acid].name)) acid = -1;
    /* (a class method `allocate` of the program's own is the user dispatch's) */
    if (cplan_own_allocate(c, id, acid)) return 0;
    /* allocate is Class's: a module raises NoMethodError (#10751) */
    if (acid >= 0 && comp_class_is_module(c, &c->classes[acid])) {
      const char *mn = class_ruby_name(c, acid); if (!mn) mn = c->classes[acid].name;
      buf_printf(b, "(sp_raise_cls(\"NoMethodError\", sp_stage_recv_msg(\"undefined method 'allocate' for module %s\", sp_box_class((sp_Class){%d}))), sp_box_nil())", mn, acid);
      return 1;
    }
    if (acid >= 0 && c->classes[acid].is_native_class)
      unsupported_feature(c, id, "Class#allocate on a class whose instances are a native struct (StringScanner, a package's native_struct class): the C it names has no pool. Construct the object with new.");
    if (acid >= 0) {
      char rcb[256];
      emit_obj_alloc_expr(c, acid, ctor_recv_rtid(c, acid, recv, rcb, sizeof rcb), b);
      return 1;
    }
    /* builtin allocables: the empty value of the class (#2655). CRuby's
       un-allocatable builtins (Integer, Symbol, ...) keep their TypeError
       path by falling through. */
    const char *bcn = const_recv_builtin_name(c, recv);
    if (!bcn) bcn = nt_str(nt, recv, "name");
    if (bcn) {
      static const struct { const char *cls, *expr; } alloc_tbl[] = {
        { "String", "sp_str_empty_binary()" },
        { "Array",  "sp_PolyArray_new()" },
        { "Hash",   "sp_PolyPolyHash_new()" },
        { "Object", "sp_box_obj(sp_Object_new(), SP_BUILTIN_OBJECT)" },
        { "Range",  "sp_range_allocate()" },
      };
      for (size_t i = 0; i < sizeof(alloc_tbl) / sizeof(alloc_tbl[0]); i++) {
        if (sp_streq(bcn, alloc_tbl[i].cls)) {
          int pre = emit_const_read_prefix(c, recv, b);
          buf_puts(b, alloc_tbl[i].expr);
          if (pre) buf_puts(b, ")");
          return 1;
        }
      }
      if (is_allocator_undefined_class(bcn)) {
        int pre = emit_const_read_prefix(c, recv, b);
        buf_printf(b, "({ sp_raise_cls(\"TypeError\", SPL(\"allocator undefined for %s\")); sp_box_nil(); })", bcn);
        if (pre) buf_puts(b, ")");
        return 1;
      }
    }
  }
  /* Class#allocate on a class value no constant names (`x.class.allocate`). */
  if (cplan_class_value_allocate(c, id)) {
    buf_puts(b, "sp_cls_allocate(sp_box_class(");
    char scbuf[48];
    if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode)
      buf_puts(b, scope_self_cls_text(c, comp_scope_of(c, id), scbuf, sizeof scbuf));
    else emit_expr(c, recv, b);
    buf_puts(b, "))");
    return 1;
  }
  return 0;
}

/* self.class.new(args) in a leaf-class instance method -> construct the
   enclosing class statically (no subclass can shadow it at runtime). */
static int emit_self_class_static_new(Compiler *c, int id, Buf *b, const NodeTable *nt,
                                      int recv, int cid, int argc, const int *argv) {
  CtorPlan cp = cplan_ctor(c, id, cid, 0);
  if (cp.is_struct && cp.table_initm < 0 &&
      (nt_argv_has_splat(nt, argv, argc) || nt_argv_kwh(nt, argv, argc) >= 0) &&
      emit_struct_new_call(c, id, cid, argc, argv, b))
    return 1;
  /* (an instance of a site class builds for the class it was built for) */
  Buf sc = {0};
  if (cplan_rt_site(c, cid)) {
    Buf so = {0};
    emit_expr(c, nt_ref(nt, recv, "receiver"), &so);
    emit_obj_class_value(c, cid, so.p ? so.p : "self", &sc);
    free(so.p);
  }
  char rid[528];
  const char *rtid = ctor_rt_id(sc.p, rid, sizeof rid);
  free(sc.p);
  if (emit_ctor_yield_inline(c, id, cid, rtid, b) || emit_ctor_new_with_proc(c, id, cid, rtid, b) ||
      emit_ctor_site_alloc(c, id, cid, nt_ref(nt, id, "arguments"), rtid, b))
    return 1;
  /* (a record's members take their arguments as the constant's `new` gives them: each in its member's form, one left
     out nil) */
  if (cp.is_struct && cp.table_initm < 0 && !rtid && emit_struct_new_call(c, id, cid, argc, argv, b)) return 1;
  if (cp.table_initm < 0 && cp.is_exc) { emit_exc_new_no_init(c, id, cid, argc, argv, b); return 1; }
  if (cp.table_initm < 0 && argc > 0 && !cp.is_struct && !cp.is_native) {
    if (c->classes[cid].nsub_root > 0 && ctor_args_selectable(c, argc, argv) &&
        emit_native_sub_constructor(c, id, cid, argc, argv, b)) return 1;
    /* (no initialize takes no argument: the count is checked as the call runs, in place, as the call may be one arm
       of a send) */
    Buf pre = {0};
    CgPre saved = cg_pre_enter(&pre, 0);
    int checked = emit_new_arity_check(c, id, cid, argc, argv, &pre);
    cg_pre_leave(saved);
    if (checked) {
      buf_printf(b, "({ %ssp_%s_new(", pre.p ? pre.p : "", c->classes[cid].c_name);
      emit_ctor_rt_arg(c, cid, rtid, b);
      buf_puts(b, "); })");
    }
    free(pre.p);
    if (checked) return 1;
  }
  buf_printf(b, "sp_%s_new(", c->classes[cid].c_name);
  if (cp.table_initm >= 0) emit_ctor_new_args(c, id, cid, cp.table_initm, rtid, b);
  else {
    const char *lead = emit_ctor_rt_arg(c, cid, rtid, b);
    for (int a = 0; a < argc; a++) { buf_puts(b, a ? ", " : lead); emit_expr(c, argv[a], b); }
  }
  buf_puts(b, ")");
  return 1;
}

/* new and allocate on a Class value, a poly receiver, self's class or a constant */
int emit_call_new_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  if (emit_class_value_aref(c, id, b, recv, argc, argv)) return 1;
  int is_new = is_new_name(name);
  int is_alloc = !is_new && is_allocate_name(name);
  if (!is_new && !is_alloc) return 0;
  TyKind recv_ty = recv >= 0 ? repr_as_ty(c, recv) : TY_UNKNOWN;
  if (is_new && recv >= 0) {
    if (recv_ty == TY_CLASS) {
      if (argc > 0 && emit_class_value_new_args_arms(c, id, b, nt, recv, argc, argv)) return 1;
      if (argc == 0 && emit_class_value_new_zero_arms(c, id, b, nt, recv)) return 1;
    }
    if (repr_of(c, recv).kind == RK_BOXED)
      return emit_poly_new_arms(c, id, b, nt, recv, argc, argv);
    int cid = self_class_static_ci(c, recv);
    if (cid >= 0) return emit_self_class_static_new(c, id, b, nt, recv, cid, argc, argv);
  }
  if (is_alloc) return emit_allocate_arms(c, id, b, nt, recv, argc, recv_ty);
  return 0;
}

/* superclass, class, the comparison of two classes, and the methods of a Class value (TY_CLASS) */
/* The program classes call id's Class-typed receiver (a local, a
   parameter, a method's answer: not a constant or self, which name their
   class) can hold, as the class-value walk bounds them, or NULL. */
static const char *cls_value_recv_classes(Compiler *c, int id, int recv) {
  if (recv < 0 || repr_as_ty(c, recv) != TY_CLASS) return NULL;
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
/* The cases of a switch like cls_value_unlisted_default's for the builtin classes and modules the receiver holds
   as values (poly_recv_builtin_class_values) that the program does not reopen: CRuby's names of each, as its
   constant's call lists them (refl_core_instance_methods, mask vm, inherit for the inherited form), into _t<rt>;
   with b NULL their count */
static int cls_value_core_cases(Compiler *c, int id, int vm, int inherit, int rt, Buf *b) {
  int n = 0;
  int nbv = 0, bids[16];
  const int *bv = poly_recv_builtin_class_values(c, id, &nbv);
  if (nbv > 16) nbv = 0;
  if (nbv) memcpy(bids, bv, sizeof(int) * (size_t)nbv);
  for (int i = 0; i < nbv; i++) {
    const char *cn = builtin_class_name_of_id(bids[i]);
    if (!cn || comp_builtin_class_named(c, cn) >= 0 || !core_class_ancestors(cn)) continue;
    n++;
    if (!b) continue;
    ReflNames r = {0};
    refl_core_instance_methods(c, cn, vm, inherit, &r);
    buf_printf(b, " case %d: _t%d = ", bids[i], rt);
    refl_emit_sym_array(c, -1, &r, b);
    buf_puts(b, "; break;");
    refl_free(&r);
  }
  return n;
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
/* Whether the class-value reader `id` (Module#name, to_s, inspect) answers its
   String or nil boxed: a class method of the program named like the reader
   types the call poly, and the reader boxes for that slot (cls_reader_box_open;
   its arity raise ends in the boxed nil). Every reader of that fact reads it
   here. */
int cls_reader_is_boxed(Compiler *c, int id) {
  const char *nm = nt_str(c->nt, id, "name");
  return nm && (is_class_name_name(nm) || is_to_s_name(nm) || is_inspect_name(nm)) &&
         repr_of(c, id).as_ty == TY_POLY && !native_handle_wanted(c, id);
}
/* The nil a reader that cannot be reached answers, in its call's face. */
static const char *cls_reader_nil_text(Compiler *c, int id) {
  if (cls_reader_is_boxed(c, id)) return "sp_box_nil()";
  return native_handle_wanted(c, id) ? "(sp_String *)NULL" : "(const char *)NULL";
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
  buf_printf(b, "sp_raise_cls(\"ArgumentError\", \"%s\"); %s; })", am, cls_reader_nil_text(c, id));
  return 1;
}
/* The names class or module k's inherited list of visibilities vm (method_list_vis_mask) holds: what
   an instance of the class answers, or what the module and its includes define */
static void refl_inherited_list(Compiler *c, int k, int vm, ReflNames *r) {
  int pub = (vm >> SP_VIS_PUBLIC) & 1, prot = (vm >> SP_VIS_PROTECTED) & 1, priv = (vm >> SP_VIS_PRIVATE) & 1;
  int mod = comp_class_is_module(c, &c->classes[k]);
  /* (instance_methods and public_instance_methods as they were listed before the other two forms) */
  if (pub && !priv) {
    if (mod) refl_module_instance_methods(c, k, prot, r);
    else refl_class_instance_methods(c, k, 1, prot, r);
  } else if (mod) refl_module_instance_methods_vis(c, k, pub, prot, priv, r);
  else refl_class_instance_methods_vis(c, k, pub, prot, priv, r);
}
/* `String.instance_methods(false)` and its kin on a constant naming a builtin class or module the program does not
   reopen as a class of its own: CRuby's names (refl_core_instance_methods), own with `false` or `nil`, inherited
   with no argument or `true`. 0, emitting nothing, for any other call. */
static int emit_core_class_method_list(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  int vm = is_instance_method_list(name) ? method_list_vis_mask(name) : 0;
  /* (or a class-value arm's builtin class, view_core_class_is) */
  const char *vcn = vm && recv >= 0 ? view_core_class_is(c, recv, 0) : NULL;
  if (!vm || recv < 0 || (!vcn && nt_kind(nt, recv) != NK_ConstantReadNode) || argc > 1) return 0;
  NodeKind ak = argc == 1 ? nt_kind(nt, argv[0]) : NK_TrueNode;
  if (ak != NK_TrueNode && ak != NK_FalseNode && ak != NK_NilNode) return 0;
  const char *cn = vcn ? view_core_class_is(c, recv, ELAB_GAIN_METHODS | (ak == NK_TrueNode ? ELAB_GAIN_INHERITED : 0))
                       : nt_str(nt, recv, "name");
  if (!cn || !core_class_ancestors(cn)) return 0;
  /* (a reopening's class: its methods ahead of CRuby's rows, each asking the plan at the call) */
  int uk = comp_builtin_class_named(c, cn), ck = vcn ? -1 : const_node_class_index(c, recv);
  if (uk >= 0 && (!c->classes[uk].is_builtin_const || c->classes[uk].enclosing_class >= 0)) return 0;
  if (ck >= 0 && ck != uk) return 0;
  int inherit = ak == NK_TrueNode;
  ReflNames r = {0};
  if (uk >= 0) refl_at(&r, id, uk, inherit ? 0 : CT_OWN);
  refl_core_instance_methods(c, cn, vm, inherit, &r);
  /* (boxed, as the class lists are: a poly array the chained reads iterate) */
  buf_puts(b, "sp_box_poly_array(");
  refl_emit_sym_array(c, uk, &r, b);
  buf_puts(b, ")");
  refl_free(&r);
  return 1;
}
static int emit_class_instance_methods_list(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, int *ks) {
  int vm = is_instance_method_list(name) ? method_list_vis_mask(name) : 0;
  if (!vm) return 0;
  if (emit_core_class_method_list(c, id, b, nt, name, recv, argc, argv)) return 1;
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
    if (nks > 0 && (form & CSL_SPLICE) && g_cg.self.self && g_cg.self.emitting_class_id >= 0) ci = g_cg.self.emitting_class_id, dyn = 0;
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
      if (comp_class_is_module(c, &c->classes[k]) ? !cplan_module_listable(c, k, name)
                                                  : !an_object_methods_listable(c, id, k, name)) return 0;
      any = 1;
    }
    if (!any && !cls_value_core_cases(c, id, vm, 1, 0, NULL)) return 0;
    int tc = ++g_tmp, rt = ++g_tmp;
    char clv[24]; snprintf(clv, sizeof clv, "_cl%d", tc);
    buf_printf(b, "({ sp_Class _cl%d = ", tc); emit_expr(c, recv, b);
    buf_printf(b, "; sp_PolyArray *_t%d = NULL; switch (", rt); emit_class_value_key(c, recv, clv, b); buf_puts(b, ") {");
    for (int k = 0; k < c->nclasses; k++) {
      if (!cv[k]) continue;
      ReflNames r = {0};
      refl_at(&r, id, k, 0);
      refl_inherited_list(c, k, vm, &r);
      buf_printf(b, " case %d: _t%d = ", k, rt);
      refl_emit_sym_array(c, k, &r, b);
      buf_puts(b, "; break;");
      refl_free(&r);
    }
    cls_value_core_cases(c, id, vm, 1, rt, b);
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
    refl_inherited_list(c, ci, vm, &r);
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
    refl_inherited_list(c, k, vm, &r);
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
  int *ks = sp_xmalloc(sizeof *ks * (size_t)(c->nclasses > 0 ? c->nclasses : 1));
  int done = emit_class_instance_methods_list(c, id, b, nt, name, recv, argc, argv, ks);
  free(ks);
  return done;
}
/* The value class k's `class << self` accessor slot for `base` holds, boxed:
   the civ_ static a class-level @ivar backs it with, or its own sg_ slot. */
static void sg_slot_boxed(Compiler *c, int k, const char *base, Buf *b) {
  ClassInfo *cls = &c->classes[k];
  if (!comp_is_sg_civ(cls, base)) { buf_printf(b, "sg_%s_%s", comp_class_sym(cls), base); return; }
  const char *ivn = NULL;
  char ref[600];
  ivn = ivar_name_of(base);
  snprintf(ref, sizeof ref, "civ_%s_%s", comp_class_sym(cls), iv_c(base));
  HolderRef h;
  int ivi = holder_ivar_named(c, k, ivn, IVS_INST | IVS_CLASS, &h) ? h.idx : -1;
  TyKind t = ivi >= 0 ? h.r.as_ty : TY_POLY;
  if (ivi >= 0 && civ_is_oint(c, k, ivi)) buf_printf(b, "%s(%s)", oint_box(t), ref);
  else if (ty_is_untyped(t)) buf_puts(b, ref);
  else emit_boxed_repr(c, ivi >= 0 ? h.r : repr_rendered(c, TY_POLY, 0), ref, b);
}

/* `klass.x` / `klass.x = v` on a class value only the run time knows, where x
   is a `class << self` accessor (`klass = self.class; klass.x`, or
   `self.class.x` once the class has a subclass): an arm per class with the
   accessor, on that class's own slot, as `Name.x` takes it. The value is
   boxed; a setter answers what it stored. NoMethodError for a class without
   it. 0 when no class has the accessor. The class is the sp_Class `ktext`,
   or the receiver's value when that is NULL. */
/* The value of `klass.x = v` runs once, after the receiver and ahead of the class's test, held in its own type for
   the arm that stores it: written in each arm, its block's setup, which goes ahead of the arms, ran once per class,
   and a class without the writer raised before the value ran. A read or a literal stays in the arms; what a splat
   spreads is held as any dispatch's is. */
static void hold_sg_value(Compiler *c, int id, int v, Buf *b) {
  NodeKind k = nt_kind(c->nt, v);
  if (view_held(v) || (k != NK_SplatNode && repr_of(c, v).untyped) || nt_is_lvar_or_ivar_read_kind(k) || k == NK_SelfNode || k == NK_IntegerNode ||
      k == NK_FloatNode || k == NK_StringNode || k == NK_SymbolNode || k == NK_NilNode || k == NK_TrueNode ||
      k == NK_FalseNode || k == NK_KeywordHashNode) return;
  Buf pre = {0};
  Buf *saved = cg_pre_capture(&pre);
  if (k == NK_SplatNode) hoist_dispatch_args(c, nt_ref(c->nt, id, "arguments"), 0);
  else hold_and_bind_pre(c, v, 1);
  cg_pre_restore(saved);
  buf_drain_to(&pre, b);
}
int emit_cls_value_sg_accessor_of(Compiler *c, int id, int recv, const char *ktext, const char *name, int argc,
                                  const int *argv, Buf *b) {
  const char *base = setter_base(name);
  int setter = base != NULL;
  int expected = setter ? 1 : 0;
  if (!cls_value_sg_accessor_any(c, name)) return 0;
  /* (a splat's count is told as the arm of the class runs) */
  int counts = comp_sg_counts_at_run(c->nt, name, argc, argv);
  if (!counts && !cls_sg_args_ok(c->nt, name, argc, argv)) return 0;
  int tk = ++g_tmp, tr = ++g_tmp;
  buf_printf(b, "({ sp_Class _t%d = ", tk);
  if (ktext) buf_puts(b, ktext);
  else emit_expr(c, recv, b);
  buf_puts(b, "; ");
  /* (a caller that gives the class's text holds the arguments already) */
  ViewMark held = view_mark();
  if (setter && !ktext && argc == 1) hold_sg_value(c, id, argv[0], b);
  buf_printf(b, "sp_RbVal _t%d = sp_box_nil(); ", tr);
  emit_super_blockarg_effect(c, id, b);
  int first = 1;
  for (int k = 0; k < c->nclasses; k++) {
    if (is_builtin_reopen(c->classes[k].name)) continue;
    ClassInfo *cls = &c->classes[k];
    /* an alias (`alias_method :lvl=, :level=`) reaches the accessor it names */
    const char *rn = comp_resolve_cm_alias_at(c, k, name, NULL);
    if (!rn) rn = name;
    if (setter ? !comp_sg_writer_reached(c, k, name, &base) : !comp_is_sg_reader(cls, rn)) continue;
    if (cplan_sg_accessor_gone_at(c, id, k, name)) continue;
    char tkn[24], key[64]; snprintf(tkn, sizeof tkn, "_t%d", tk);
    buf_printf(b, "%sif (%s == %d) { ", first ? "" : "else ", class_value_key(c, -1, tkn, key, sizeof key), k);
    first = 0;
    if (!cplan_cmethod_visible(c, id, k, name)) {
      int vis = cplan_method_vis(c, id, k, name, CPV_CMETHOD, NULL);
      const char *cn = class_ruby_name(c, k) ? class_ruby_name(c, k) : cls->name;
      const char *ck = comp_class_is_module(c, cls) ? "module" : "class";
      buf_printf(b, "sp_raise_cls(\"NoMethodError\", sp_stage_recv_msg((&(\"\\xff\" \"%s method '%s' called for %s %s\")[1]), "
                    "sp_box_class(_t%d))); } ",
                 vis == SP_VIS_PRIVATE ? "private" : "protected", c_lit_text(name), ck, cn ? cn : "?", tk);
      continue;
    }
    if (argc != expected && !counts) {
      buf_printf(b, "sp_raise_cls(\"ArgumentError\", \"wrong number of arguments (given %d, expected %d)\"); } ",
                 argc, expected);
      continue;
    }
    if (setter) {
      buf_puts(b, "(void)");
      emit_sg_accessor(c, id, k, cls->name, name, argc, argv, b);
      buf_puts(b, "; ");
    }
    if (counts && !setter) emit_sg_reader_arity(c, argv, argc, b);
    buf_printf(b, "_t%d = ", tr);
    sg_slot_boxed(c, k, setter ? base : rn, b);
    buf_puts(b, "; } ");
  }
  char am[96];
  const char *els = first ? "" : "else ";
  if (argc == 0 && is_name_reader(name)) {
    if (is_class_name_name(name))
      buf_printf(b, "%s_t%d = sp_box_nullable_str_new(sp_str_frozen_name(sp_class_name_or_nil(_t%d))); _t%d; })",
                 els, tr, tk, tr);
    else
      buf_printf(b, "%sif (!sp_user_display_box(sp_box_class(_t%d), %d, &_t%d)) "
                    "_t%d = SP_SEBOX(sp_String_from_cstr(%s(_t%d))); _t%d; })",
                 els, tk, is_inspect_name(name), tr, tr, comp_class_reader_fn(c, name, 1), tk, tr);
  } else if (is_name_reader(name) && class_name_reader_arity_msg(c, id, name, argc, argv, am, sizeof am)) {
    buf_printf(b, "%ssp_raise_cls(\"ArgumentError\", \"%s\"); _t%d; })", els, am, tr);
  } else {
    /* (a bare name on the self a rebinding gave the block, ie_rself_give_self) */
    int bare = argc == 0 && nt_bare_miss(c->nt, id);
    buf_printf(b, "%ssp_raise_cls(\"%s\", sp_stage_recv_msg(sp_sprintf(\"undefined %s '%%s' for %%s\", \"%s\", "
                  "sp_nomethod_recv_desc(sp_box_class(_t%d))), sp_box_class(_t%d))); _t%d; })", els,
               bare ? "NameError" : "NoMethodError", bare ? "local variable or method" : "method", c_lit_text(name), tk, tk, tr);
  }
  view_unwind(held);
  return 1;
}
static int emit_cls_value_sg_accessor(Compiler *c, int id, int recv, const char *name, int argc, const int *argv,
                                      Buf *b) {
  return emit_cls_value_sg_accessor_of(c, id, recv, NULL, name, argc, argv, b);
}

/* See codegen_call_arms.h. Each arm reads, or writes and reads, the class's
   own slot, boxed, as `Name.label` does. */
void emit_boxed_cls_sg_first_arms(Compiler *c, int id, const char *name, int argc, const int *argv, int tv, Buf *b) {
  const char *base = setter_base(name);
  int setter = base != NULL;
  int expected = setter ? 1 : 0;
  for (int k = 0; k < c->nclasses; k++) {
    if (!cls_sg_accessor_owns(c, id, k, name)) continue;
    ClassInfo *cls = &c->classes[k];
    const char *rn = comp_resolve_cm_alias_at(c, k, name, NULL);
    const char *crn = class_ruby_name(c, k) ? class_ruby_name(c, k) : cls->name;
    char tvn[24], key[64]; snprintf(tvn, sizeof tvn, "_t%d", tv);
    buf_printf(b, "(%s == %d || (_t%d.cls_id == SP_CLASS_BY_NAME && _t%d.v.s && "
                  "strcmp(_t%d.v.s, \"%s\") == 0)) ? ({ ", class_value_key(c, -1, tvn, key, sizeof key), k, tv, tv, tv, crn);
    emit_super_blockarg_effect(c, id, b);
    if (!cplan_cmethod_visible(c, id, k, name)) {
      int vis = cplan_method_vis(c, id, k, name, CPV_CMETHOD, NULL);
      const char *ck = comp_class_is_module(c, cls) ? "module" : "class";
      buf_printf(b, "sp_raise_cls(\"NoMethodError\", (&(\"\\xff\" \"%s method '%s' called for %s %s\")[1])); sp_box_nil(); }) : ",
                 vis == SP_VIS_PRIVATE ? "private" : "protected", c_lit_text(name), ck, crn ? crn : "?");
      continue;
    }
    if (argc != expected) {
      buf_printf(b, "sp_raise_cls(\"ArgumentError\", \"wrong number of arguments (given %d, expected %d)\"); sp_box_nil(); }) : ",
                 argc, expected);
      continue;
    }
    if (setter) {
      buf_puts(b, "(void)");
      emit_sg_accessor(c, id, k, cls->name, name, argc, argv, b);
      buf_puts(b, "; ");
      /* the slot the writer reached, through an alias (`other=` for `label=`) */
      comp_sg_writer_reached(c, k, name, &base);
    }
    sg_slot_boxed(c, k, setter ? base : (rn ? rn : name), b);
    buf_puts(b, "; }) : ");
  }
}

/* See codegen_call_arms.h. */
void emit_poly_cls_sg_case_arm(Compiler *c, int id, int k, const char *name, int argc,
                               const int *atmp, const TyKind *atmp_ty, const unsigned char *atmp_h,
                               int blk_tmp, int tr, TyKind ret, int slot_o, Buf *b) {
  const char *base = setter_base(name);
  int setter = base != NULL;
  int expected = setter ? 1 : 0;
  ClassInfo *cls = &c->classes[k];
  const char *rn = NULL;
  if (setter) {
    comp_sg_writer_reached(c, k, name, &base);
    rn = base;
  } else {
    rn = comp_resolve_cm_alias_at(c, k, name, NULL);
    if (!rn) rn = name;
  }
  buf_printf(b, " case %d: ", k);
  if (blk_tmp < 0) emit_super_blockarg_effect(c, id, b);
  if (!cplan_cmethod_visible(c, id, k, name)) {
    int vis = cplan_method_vis(c, id, k, name, CPV_CMETHOD, NULL);
    const char *cn = class_ruby_name(c, k) ? class_ruby_name(c, k) : cls->name;
    const char *ck = comp_class_is_module(c, cls) ? "module" : "class";
    buf_printf(b, "sp_raise_cls(\"NoMethodError\", (&(\"\\xff\" \"%s method '%s' called for %s %s\")[1])); break;",
               vis == SP_VIS_PRIVATE ? "private" : "protected", c_lit_text(name), ck, cn ? cn : "?");
    return;
  }
  if (argc != expected) {
    buf_printf(b, "sp_raise_cls(\"ArgumentError\", \"wrong number of arguments (given %d, expected %d)\"); break;",
               argc, expected);
    return;
  }
  if (setter && atmp) {
    const char *fk = comp_class_is_module(c, cls) ? "Module" : "Class";
    const char *fn = class_ruby_name(c, k) ? class_ruby_name(c, k) : cls->name;
    buf_printf(b, "if (sp_class_frozen_id(%d)) sp_raise_cls(\"FrozenError\", \"can't modify frozen %s: %s\"); ",
               k, fk, fn ? fn : "?");
    char src[32];
    snprintf(src, sizeof src, "_t%d", atmp[0]);
    TyKind at = atmp_ty ? atmp_ty[0] : TY_POLY;
    int ah = atmp_h ? atmp_h[0] : 0;
    if (!comp_is_sg_civ(cls, base)) {
      buf_printf(b, "sg_%s_%s = ", comp_class_sym(cls), base);
      if (at == TY_POLY) buf_puts(b, src);
      else emit_boxed_repr(c, repr_rendered(c, at, ah), src, b);
      buf_puts(b, "; ");
    } else {
      const char *ivn = ivar_name_of(base);
      HolderRef h;
      int ivi = holder_ivar_named(c, k, ivn, IVS_INST | IVS_CLASS, &h) ? h.idx : -1;
      TyKind ivt = ivi >= 0 ? h.r.as_ty : TY_POLY;
      int ivt_h = h.r.handle;
      int so = ivi >= 0 && oint_kind(ivt) && civ_is_oint(c, k, ivi);
      buf_printf(b, "civ_%s_%s = ", comp_class_sym(cls), iv_c(base));
      if (so) {
        if (at == TY_POLY) buf_printf(b, "%s(%s)", oint_unbox(ivt), src);
        else if (at == ivt) buf_printf(b, "%s(%s)", oint_of(ivt), src);
        else {
          Buf bx = {0}; emit_boxed_repr(c, repr_rendered(c, at, ah), src, &bx);
          buf_printf(b, "%s(%s)", oint_unbox(ivt), bx.p ? bx.p : "sp_box_nil()");
          free(bx.p);
        }
      } else if (ivt == TY_POLY) {
        if (at == TY_POLY) buf_puts(b, src);
        else emit_boxed_repr(c, repr_rendered(c, at, ah), src, b);
      } else if (ty_is_string(ivt) && ty_is_string(at)) {
        if (ivt_h && !ah) buf_printf(b, "sp_strface_h_bytes(%s)", src);
        else if (!ivt_h && ah) buf_printf(b, "sp_strbuf_read(%s)", src);
        else buf_puts(b, src);
      } else if (at == ivt && !ivt_h && !ah) {
        buf_puts(b, src);
      } else {
        Buf bx = {0};
        if (at == TY_POLY) buf_puts(&bx, src);
        else emit_boxed_repr(c, repr_rendered(c, at, ah), src, &bx);
        const char *bxs = bx.p ? bx.p : "sp_box_nil()";
        if (nil_value(ivt)) {
          buf_printf(b, "(%s.tag == SP_TAG_NIL ? %s : ", bxs, nil_value(ivt));
          if (ivt == TY_STRING && ivt_h) buf_printf(b, "sp_poly_as_strbuf(%s)", bxs);
          else emit_unbox_text(c, ivt, bxs, b);
          buf_puts(b, ")");
        } else {
          if (ivt == TY_STRING && ivt_h) buf_printf(b, "sp_poly_as_strbuf(%s)", bxs);
          else emit_unbox_text(c, ivt, bxs, b);
        }
        free(bx.p);
      }
      buf_puts(b, "; ");
      char mk[256];
      const char *mark = civ_set_mark(c, (int)(cls - c->classes), ivn, mk, sizeof mk);
      if (mark) buf_printf(b, "%s ", mark);
      if (mark != mk) free((char *)mark);
    }
  }
  if (tr >= 0) {
    buf_printf(b, "_t%d = ", tr);
    if (ret == TY_POLY) sg_slot_boxed(c, k, rn, b);
    else if (slot_o) {
      buf_printf(b, "%s(", oint_unbox(ret));
      sg_slot_boxed(c, k, rn, b);
      buf_puts(b, ")");
    } else {
      Buf sb = {0};
      sg_slot_boxed(c, k, rn, &sb);
      emit_unbox_text(c, ret, sb.p ? sb.p : "sp_box_nil()", b);
      free(sb.p);
    }
    buf_puts(b, "; ");
  }
  buf_puts(b, "break;");
}


static void emit_cls_value_vis_raise(Compiler *c, int id, int k, const char *name, int vis, int tk, int argc, const int *argv, Buf *b);
/* The arms of a class value's call for the classes whose `class << self`
   accessor of the name answers it, beside the classes the call reaches a
   class method of (`klass.label`, one class with `attr_accessor :label` on
   its singleton, another with `def self.label`): each reads or writes its
   own slot into the dispatch's boxed result `_t<tr>`. 1 when any. */
static int emit_cls_value_sg_arms(Compiler *c, int id, const char *name, int argc, const int *argv,
                                  int tk, int tr, Buf *b) {
  const char *base = setter_base(name);
  int setter = base != NULL, any = 0;
  for (int k = 0; k < c->nclasses; k++) {
    if (!cplan_cls_own_sg_answers(c, id, k, name, argc)) continue;
    ClassInfo *cls = &c->classes[k];
    const char *rn = setter ? base : comp_resolve_cm_alias_at(c, k, name, NULL);
    if (!rn) rn = name;
    if (!b) return 1;
    buf_printf(b, " case %d: ", k);
    any = 1;
    if (!cplan_cmethod_visible(c, id, k, name)) {
      emit_cls_value_vis_raise(c, id, k, name, cplan_method_vis(c, id, k, name, CPV_CMETHOD, NULL), tk, argc, argv, b);
      continue;
    }
    if (setter) { buf_puts(b, "(void)"); emit_sg_accessor(c, id, k, cls->name, name, argc, argv, b); buf_puts(b, "; "); }
    buf_printf(b, "_t%d = ", tr);
    sg_slot_boxed(c, k, setter ? base : rn, b);
    buf_puts(b, "; break;");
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
   PolyArray _t<TA>, as Module#constants lists them. SKIP_ERRNO leaves out
   CRuby's errno names (ENOENT), which sp_errno_constants() pushed already. */
/* The program class ci holds as its constant shown (`class Line` in its body, `Geo::Line = Struct.new`), whose
   creation flag says whether its header or write has run, or -1 */
static int listed_const_class(Compiler *c, int ci, const char *shown) {
  for (int k = 0; shown && k < c->nclasses; k++) {
    if (c->classes[k].enclosing_class != ci || !an_class_presence_is_read(c, k)) continue;
    const char *rn = class_ruby_name(c, k), *leaf = rn ? strrchr(rn, ':') : NULL;
    if (rn && sp_streq(leaf ? leaf + 1 : rn, shown)) return k;
  }
  return -1;
}
/* The test that no earlier name of the list, the same constant of a class
   ahead in the chain whose write may not have run, stands for name k */
static void constant_listed_unset(const char *const *names, const char *const *shown, int k, Buf *b) {
  for (int j = 0; j < k; j++)
    if (sp_streq(shown[j], shown[k])) buf_printf(b, " if (!cst_%s__set)", names[j]);
}
static void emit_class_constants_push_from(Compiler *c, int ci, int inherit, int ta, int skip_errno, Buf *b) {
  /* (the list has no fixed size: a full buffer is read again at twice the size) */
  int cap = 128, n;
  const char **names = NULL, **shown = NULL;
  for (;; cap *= 2) {
    names = sp_xrealloc(names, sizeof *names * (size_t)cap);
    shown = sp_xrealloc(shown, sizeof *shown * (size_t)cap);
    n = collect_class_constants(c, ci, inherit, names, shown, cap);
    if (n < cap) break;
  }
  /* intern at runtime: a constant name is not otherwise a symbol in the
     program, so comp_sym_intern here would come too late for the
     generated name table and the symbol would render empty */
  for (int k = 0; k < n; k++) {
    if (skip_errno && errno_const_listed(shown[k])) continue;
    constant_listed_unset(names, shown, k, b);
    /* a constant not assigned yet is not listed */
    HolderRef ch;
    if (holder_const_slot(c, -1, names[k], &ch) && const_has_flag(ch.lv)) buf_printf(b, " if (cst_%s__set)", names[k]);
    /* (a class or module: once its header or the write that makes it has run) */
    else {
      int kc = listed_const_class(c, ci, shown[k]);
      if (kc >= 0) { buf_puts(b, " if ("); emit_class_present(c, kc, b); buf_puts(b, ")"); }
    }
    buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_sym(sp_sym_intern(", ta);
    emit_str_literal(b, shown[k]);
    buf_puts(b, ")));");
  }
  /* (a name an autoload whose path names no file registers: guard_autoload_load_errors) */
  NT_FOREACH_KIND(c->nt, NK_LoadNode, ld) {
    int e = (int)nt_int(c->nt, ld, "au_listed", 0);
    const char *kn = e ? class_ruby_name(c, ci) : NULL, *kl = kn ? strrchr(kn, ':') : NULL;
    if (!kn || !sp_streq(kl ? kl + 1 : kn, nt_str(c->nt, ld, "au_owner"))) continue;
    buf_printf(b, " if (gv___spinel_au_err_%d) sp_PolyArray_push(_t%d, sp_box_sym(sp_sym_intern(", e, ta);
    emit_str_literal(b, nt_str(c->nt, ld, "au_name"));
    buf_puts(b, ")));");
  }
  if (class_is_exc_reopen(c, ci) && !strncmp(c->classes[ci].name, "Errno::", 7))   /* (its number, no write of the program's) */
    buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_sym(sp_sym_intern(\"Errno\")));", ta);
  /* (a module a body of the chain mixes in where the run decides, `include
     P if c`, `1.times { prepend P }`: its constants are listed once the
     class's ancestors hold it) */
  int nl = n;
  for (int k = ci; inherit && k >= 0 && k < c->nclasses; k = c->classes[k].parent) {
    int nm = 0; const LrMixin *mx = elab_class_mixins(c, k, &nm);
    for (int q = 0; q < nm; q++) {
      if (mx[q].kind != LR_INCLUDE && mx[q].kind != LR_PREPEND) continue;
      int mod = elab_mixin_module(c, &mx[q]);
      if (mod < 0 || mod >= c->nclasses || mod == ci) continue;
      int mcap = 64, mn;
      const char **mnames = NULL, **mshown = NULL;
      for (;; mcap *= 2) {
        mnames = sp_xrealloc(mnames, sizeof *mnames * (size_t)mcap);
        mshown = sp_xrealloc(mshown, sizeof *mshown * (size_t)mcap);
        mn = collect_class_constants(c, mod, 1, mnames, mshown, mcap);
        if (mn < mcap) break;
      }
      for (int j = 0; j < mn; j++) {
        int had = 0;
        for (int h = 0; h < nl && !had; h++) had = sp_streq(names[h], mnames[j]);
        if (had) continue;
        if (nl >= cap) {
          cap *= 2;
          names = sp_xrealloc(names, sizeof *names * (size_t)cap);
          shown = sp_xrealloc(shown, sizeof *shown * (size_t)cap);
        }
        names[nl] = mnames[j]; shown[nl] = mshown[j]; nl++;
        if (skip_errno && errno_const_listed(mshown[j])) continue;
        buf_printf(b, " if (sp_class_le(((sp_Class){%d}), ((sp_Class){%d})))", ci, mod);
        HolderRef ch;
        if (holder_const_slot(c, -1, mnames[j], &ch) && const_has_flag(ch.lv)) buf_printf(b, " if (cst_%s__set)", mnames[j]);
        buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_sym(sp_sym_intern(", ta);
        emit_str_literal(b, mshown[j]);
        buf_puts(b, ")));");
      }
      free(mnames); free(mshown);
    }
  }
  free(names); free(shown);
}
/* Process.constants lists the same names that const_get can read, with
   const_defined?'s platform checks for optional clocks and limits. */
static void process_constants_make(Compiler *c, void *ud, const char *fname, Buf *proto, Buf *b) {
  int recv = *(const int *)ud;
  buf_printf(proto, "static SP_UNUSED SP_NOINLINE sp_PolyArray *sp_pd_%s(void);\n", fname);
  buf_printf(b, "static sp_PolyArray *sp_pd_%s(void) {\n  SP_GC_SAVE();\n  ", fname);
  emit_root_new(b, "sp_PolyArray", 0, "\n");
  for (int pass = 0; pass < 3; pass++) {
    for (int i = 0; ; i++) {
      const char *nm;
      if (pass == 2) {
        const BuiltinClass *br = builtin_class_at(i);
        if (!br) break;
        if (!br->name || strncmp(br->name, "Process::", 9) || strstr(br->name + 9, "::")) continue;
        nm = br->name + 9;
      } else {
        nm = pass ? process_platform_const_at(i) : builtin_scoped_const_name_at(i);
        if (!nm) break;
        if (!pass && builtin_scoped_const_type(c, -1, "Process", nm) == TY_UNKNOWN) continue;
      }
      char cond[128];
      if (class_program_owns_constant(c, comp_builtin_class_named(c, "Process"), nm)) continue;
      if (!builtin_const_defined_text(c, recv, -1, nm, 1, cond, sizeof cond)) continue;
      if (!sp_streq(cond, "1")) buf_printf(b, " if (%s)", cond);
      buf_printf(b, " sp_PolyArray_push(_t0, sp_box_sym(sp_sym_intern(\"%s\")));\n", nm);
    }
  }
  buf_puts(b, "  return _t0;\n}\n");
}
static void emit_class_constants_push(Compiler *c, int ci, int inherit, int ta, Buf *b) {
  emit_class_constants_push_from(c, ci, inherit, ta, 0, b);
}

/* Module#constants of the class value CV (a C expression of sp_Class): a
   switch on its class id over the program's classes and modules, each
   listing its own (its ancestors' too when INHERIT), as for a constant
   receiver. A builtin class lists constants the program does not see, so it
   raises rather than answer short. The answer is a PolyArray. */
/* ...its body, the switch over the program's classes, made once (pd_helper) as a function of the class value _cv:
   a computed send's arms take it on every receiver they may reach, and inline it was a switch over every class
   at each such send. */
static void cvc_make(Compiler *c, void *ud, const char *fname, Buf *proto, Buf *def) {
  int inherit = *(const int *)ud;
  buf_printf(proto, "static SP_UNUSED SP_NOINLINE sp_PolyArray *sp_pd_%s(sp_Class _cv);\n", fname);
  buf_printf(def, "/* Module#constants%s of a class value */\nstatic sp_PolyArray *sp_pd_%s(sp_Class _cv) {\n  SP_GC_SAVE();\n  return ", inherit ? "" : "(false)", fname);
  int ta = ++g_tmp;
  buf_printf(def, "({ sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d); switch (", ta, ta);
  emit_class_value_key(c, -1, "(_cv)", def); buf_puts(def, ") {");
  for (int k = 0; k < c->nclasses; k++) {
    if (c->classes[k].is_native_class) continue;
    buf_printf(def, " case %d:", k);
    emit_class_constants_push(c, k, inherit, ta, def);
    buf_puts(def, " break;");
  }
  buf_puts(def, " default: sp_raise_cls(\"NotImplementedError\", sp_sprintf(\"Module#constants of %s: a builtin class's constants are not listed\", sp_class_val_name(sp_box_class(_cv)))); }");
  emit_rtconst_list(c, ta, "_cv", inherit, def);
  buf_printf(def, " _t%d; });\n}\n", ta);
}
void emit_class_value_constants(Compiler *c, const char *cv, int inherit, Buf *b) {
  int inh = inherit != 0;
  const char *fn = pd_helper(c, inh ? "cvconst:1" : "cvconst:0", cvc_make, &inh);
  buf_printf(b, "sp_pd_%s(%s)", fn, cv);
}

/* The class variables Ruby's ancestors of class or module `cid` declare:
   its own, those of the modules it prepends and includes (and theirs), the
   superclass's and so on, a name once, with the class that holds it.
   names and owners have room for `cap`. */
static void cvar_visible_walk(Compiler *c, int cid, const char **names, int *owners, int *n, int cap, int depth) {
  if (cid < 0 || cid >= c->nclasses || depth > 64) return;
  const ClassInfo *ci = &c->classes[cid];
  for (int i = ci->nprepended_mods - 1; i >= 0; i--)
    cvar_visible_walk(c, ci->prepended_mods[i], names, owners, n, cap, depth + 1);
  for (int q = 0; q < ci->ncvars; q++) {
    int seen = 0;
    for (int i = 0; i < *n && !seen; i++) seen = sp_streq(names[i], ci->cvars[q]);
    if (!seen && *n < cap) { names[*n] = ci->cvars[q]; owners[(*n)++] = cid; }
  }
  for (int i = ci->nincluded_mods - 1; i >= 0; i--)
    cvar_visible_walk(c, ci->included_mods[i], names, owners, n, cap, depth + 1);
}
static int cvar_visible(Compiler *c, int cid, const char ***names, int **owners) {
  int cap = 0, n = 0;
  for (int k = 0; k < c->nclasses; k++) cap += c->classes[k].ncvars;
  *names = sp_xmalloc(sizeof **names * (size_t)(cap + 1));
  *owners = sp_xmalloc(sizeof **owners * (size_t)(cap + 1));
  for (int k = cid, d = 0; k >= 0 && d < 4096; k = c->classes[k].parent, d++)
    cvar_visible_walk(c, k, *names, *owners, &n, cap, 0);
  return n;
}
static int emit_cvar_list_push(Compiler *c, int cid, int ta, Buf *b) {
  const char **names; int *owners;
  int n = cvar_visible(c, cid, &names, &owners);
  for (int i = 0; b && i < n; i++) {
    /* (a variable is listed once it is set, and until it is removed) */
    int owner = comp_cvar_owner(c, cid, names[i]);
    HolderRef ch;
    if (!holder_cvar(c, owner, names[i], &ch)) owner = owners[i];
    if (holder_cvar(c, owner, names[i], &ch) && cvar_defined_probed(c, names[i]))
      buf_printf(b, " if (cvar_%s_%s__set)", comp_class_sym(&c->classes[owner]), names[i] + 2);
    buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_sym(sp_sym_intern(", ta);
    emit_str_literal(b, names[i]);
    buf_puts(b, ")));");
  }
  free(names); free(owners);
  return n;
}

/* Module#class_variables of the class value CV (a C expression of
   sp_Class): a switch on its class id over the program's classes and
   modules, each listing the class variables it and its ancestors hold, as
   for a constant receiver. A builtin class holds none the program sees:
   []. The answer is a PolyArray. */
void emit_class_value_cvars(Compiler *c, const char *cv, Buf *b) {
  int ta = ++g_tmp;
  Buf cvp; memset(&cvp, 0, sizeof cvp);
  buf_printf(&cvp, "(%s)", cv);
  buf_printf(b, "({ sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d); switch (", ta, ta);
  emit_class_value_key(c, -1, cvp.p, b); buf_puts(b, ") {");
  free(cvp.p);
  for (int k = 0; k < c->nclasses; k++) {
    if (c->classes[k].is_native_class) continue;
    if (!emit_cvar_list_push(c, k, ta, NULL)) continue;
    buf_printf(b, " case %d:", k);
    emit_cvar_list_push(c, k, ta, b);
    buf_puts(b, " break;");
  }
  buf_printf(b, " default: break; } _t%d; })", ta);
}

/* ClassName.singleton_methods / singleton_methods(false), and a class's
   methods(false) (the same list) and private_methods(false) (its private
   class methods beside Class's own), of a constant or of self in the
   class's body (an_class_method_list_foldable): the class methods the
   program defines, a compile-time list like the one above. */
static int emit_class_value_singleton_methods(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  if (an_class_arm_unlisted(c, name, recv, argc, argv)) {
    buf_printf(b, "({ sp_raise_cls(\"NotImplementedError\", \"spinel: singleton_methods of %s is not listed: a class under a"
                  " builtin, a Struct or an exception; see docs/limitations.md\"); sp_box_nil(); })",
               c->classes[const_node_class_index(c, recv)].name);
    return 1;
  }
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
  int nested = nt_kind(nt, recv) == NK_ConstantPathNode && nt_ref(nt, recv, "parent") >= 0;
  const char *bcn = cn2 ? cn2 : ci2 >= 0 && !nested ? c->classes[ci2].name : NULL;
  if (bcn && !priv) refl_builtin_singleton_methods(bcn, all, &r);
  buf_puts(b, "sp_box_poly_array(");
  refl_emit_sym_array(c, -1, &r, b);
  buf_puts(b, ")");
  refl_free(&r);
  return 1;
}

/* Reflection reads the stored value, including a numeric slot's nil. */
static void emit_cvar_boxed(Compiler *c, const Repr *slot, const char *ref, Buf *b) {
  if (slot->kind == RK_OPT) buf_printf(b, "%s(%s)", oint_box(slot->as_ty), ref);
  else emit_boxed_repr(c, *slot, ref, b);
}
/* Is `owner` among class `cid`'s ancestors: a superclass, or a module
   included along the chain, through another module too? */
static int cvar_owner_is_ancestor(Compiler *c, int cid, int owner) {
  for (int p = cid; p >= 0; p = c->classes[p].parent) {
    if (p == owner) return 1;
    if (comp_includes_module(c, p, owner)) return 1;
  }
  return 0;
}
/* class_variable_get / _defined? of a name the run computes, on a class
   known here: the name is checked as CRuby checks it, then compared with
   each class variable the class's ancestors declare */
static int emit_cvar_computed(Compiler *c, int id, Buf *b, int recv, int get, int arg) {
  int cid = nt_is_const_ref_kind(nt_kind(c->nt, recv)) ? const_node_class_index(c, recv) : -1;
  if (cid < 0) cid = view_class_is(c, recv, ELAB_GAIN_CVARS);
  if (cid < 0) return 0;
  const char **names; int *owners;
  int n = cvar_visible(c, cid, &names, &owners);
  int tn = ++g_tmp;
  const char *cn = class_ruby_name(c, cid) ? class_ruby_name(c, cid) : c->classes[cid].name;
  buf_printf(b, "({ const char *_t%d = sp_cvar_name_check(", tn);
  emit_boxed(c, arg, b);
  buf_printf(b, ", sp_box_class((sp_Class){%d})); SP_GC_ROOT_STR(_t%d); ", cid, tn);
  for (int i = 0; i < n; i++) {
    int owner = comp_cvar_owner(c, cid, names[i]);
    HolderRef ch;
    if (!holder_cvar(c, owner, names[i], &ch)) { owner = owners[i]; if (!holder_cvar(c, owner, names[i], &ch)) continue; }
    char ref[300]; snprintf(ref, sizeof ref, "cvar_%s_%s", comp_class_sym(&c->classes[owner]), names[i] + 2);
    buf_printf(b, "(%s__set && strcmp(_t%d, ", ref, tn);
    emit_str_literal(b, names[i]);
    buf_puts(b, ") == 0) ? ");
    if (get) emit_cvar_boxed(c, &ch.r, ref, b);
    else buf_puts(b, "TRUE");
    buf_puts(b, " : ");
  }
  if (get)
    buf_printf(b, "(sp_raise_cls(\"NameError\", (sp_exc_stage_recv(sp_box_class((sp_Class){%d})), sp_exc_stage_name(_t%d), "
                  "sp_sprintf(\"uninitialized class variable %%s in %s\", _t%d))), sp_box_nil()); })", cid, tn, cn, tn);
  else buf_puts(b, "FALSE; })");
  free(names); free(owners);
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
  if (!cvn && argc == 1 && (is_cvar_get_name(name) || is_cvar_defined_name(name)) && aty2_k != NK_SplatNode &&
      aty2_k != NK_BlockArgumentNode && nt_ref(nt, id, "block") < 0 && class_recv_user_cmethod(c, id, recv, name) < 0)
    return emit_cvar_computed(c, id, b, recv, is_cvar_get_name(name), argv[0]);
  NodeKind rty2_k = nt_kind(nt, recv);
  int ccid = nt_is_const_ref_kind(rty2_k) ? const_node_class_index(c, recv) : -1;
  /* (a class-tag arm's: a set, a get or a defined? reads what the run
     declared before only where an ancestor's tables hold the name, below; a
     variable no ancestor can hold is the class's own, set in it, and read
     through the flag the run sets with it) */
  int arm_set = (is_cvar_set_name(name) && argc == 2) || ((is_cvar_get_name(name) || is_cvar_defined_name(name)) && argc == 1);
  if (cvn && cvn[0] == '@' && cvn[1] == '@' && ccid < 0)
    ccid = view_class_is(c, recv, arm_set ? ELAB_READ_SETTLED : ELAB_GAIN_CVARS);
  /* (a builtin class or module the program does not reopen holds no class variable: defined? is false and get is
     CRuby's NameError, as for a class of the program that never set the name; a name that is no class variable
     name is the NameError below) */
  /* (or a class-value arm's builtin class, view_core_class_is) */
  const char *vkn = cvn && ccid < 0 ? view_core_class_is(c, recv, 0) : NULL;
  if (cvn && ccid < 0 && (vkn || rty2_k == NK_ConstantReadNode) && argc == 1 && nt_ref(nt, id, "block") < 0 &&
      (is_cvar_get_name(name) || is_cvar_defined_name(name)) && repr_as_ty(c, recv) == TY_CLASS &&
      (vkn || (nt_str(nt, recv, "name") && builtin_core_class_slot(nt_str(nt, recv, "name")) >= 0))) {
    TyKind rt = repr_as_ty(c, id);
    const char *kn = vkn ? view_core_class_is(c, recv, ELAB_GAIN_CVARS) : nt_str(nt, recv, "name");
    char msg[400];
    if (!cvar_name_ok(cvn)) snprintf(msg, sizeof msg, "'%s' is not allowed as a class variable name", cvn);
    else if (is_cvar_defined_name(name) && (rt == TY_BOOL || rt == TY_POLY)) {
      buf_puts(b, rt == TY_BOOL ? "0" : "sp_box_bool(0)");
      return 1;
    }
    else if (is_cvar_get_name(name)) snprintf(msg, sizeof msg, "uninitialized class variable %s in %s", cvn, kn);
    else return 0;
    buf_puts(b, "(sp_raise_cls(\"NameError\", (sp_exc_stage_recv(sp_box_class(");
    emit_expr(c, recv, b);
    buf_puts(b, ")), sp_exc_stage_name(");
    emit_str_literal(b, cvn);
    buf_puts(b, "), ");
    emit_str_literal(b, msg);
    buf_printf(b, ")), %s)", raise_tail_value(rt));
    return 1;
  }
  /* a name written out that is no class variable name (`:"@@x-y"`, `:x`):
     CRuby's NameError when the call runs, its receiver the class and its
     name the text, valued as the call's dead tail (the name's C identifier
     would not even compile), the value argument evaluated first */
  int given_string = aty2_k == NK_StringNode;
  if (cvn && ccid >= 0 && (!cvar_name_ok(cvn) ||
                           nt_str_len(nt, argv[0], given_string ? "content" : "value") != strlen(cvn))) {
    buf_puts(b, "(");
    for (int a = 1; a < argc; a++) { buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[a], b); buf_puts(b, "), "); }
    buf_puts(b, "(void)sp_cvar_name_check(");
    emit_boxed(c, argv[0], b);
    buf_printf(b, ", sp_box_class((sp_Class){%d})), %s)", ccid, raise_tail_value(repr_as_ty(c, id)));
    return 1;
  }
  if (cvn && ccid >= 0) {
    int rcid = ccid;   /* the receiver, which the NameError names */
    ccid = comp_cvar_owner(c, ccid, cvn);
    if (arm_set && ccid != rcid) view_class_is(c, recv, ELAB_GAIN_CVARS);
    HolderRef ch;
    int cvi = holder_cvar(c, ccid, cvn, &ch) ? ch.idx : -1;
    /* (a module the class only extends lends its variables to the copies of
       its methods, comp_cvar_owner's, but is none of the class's ancestors:
       asked of the class, the variable is not there) */
    if (cvi >= 0 && ccid != rcid && !is_cvar_set_name(name) && !cvar_owner_is_ancestor(c, rcid, ccid)) cvi = -1;
    char ref[300]; snprintf(ref, sizeof ref, "cvar_%s_%s", comp_class_sym(&c->classes[ccid]), cvn + 2);
    if (is_cvar_defined_name(name)) {
      if (cvi >= 0) buf_printf(b, "(%s__set != 0)", ref);
      else buf_puts(b, "0");
      return 1;
    }
    if (cvi >= 0) {
      Repr slot = ch.r;
      TyKind ct = slot.as_ty;
      /* a variable not set yet raises, as an undeclared one does */
      if (is_cvar_get_name(name)) {
        buf_printf(b, "((%s__set ? (void)0 : ", ref);
        emit_cvar_name_error(c, rcid, cvn, b);
        buf_puts(b, "), ");
        emit_cvar_boxed(c, &slot, ref, b);
        buf_puts(b, ")");
        return 1;
      }
      /* remove_class_variable: the value, the variable unset from here on (a
         read after it raises, cvar_removed_somewhere); not set, CRuby's
         NameError */
      if (is_cvar_remove_name(name) && argc == 1) {
        const char *cn = class_ruby_name(c, rcid) ? class_ruby_name(c, rcid) : c->classes[rcid].name;
        char msg[400]; snprintf(msg, sizeof msg, "class variable %s not defined for %s", cvn, cn);
        int tv = ++g_tmp;
        buf_printf(b, "({ if (!%s__set) sp_raise_cls(\"NameError\", (sp_exc_stage_recv(sp_box_class((sp_Class){%d})), "
                      "%s(", ref, rcid, given_string ? "sp_exc_stage_name_str" : "sp_exc_stage_name");
        emit_str_literal(b, cvn);
        buf_puts(b, "), ");
        emit_str_literal(b, msg);
        buf_printf(b, ")); sp_RbVal _t%d = ", tv);
        emit_cvar_boxed(c, &slot, ref, b);
        buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); %s__set = 0; _t%d; })", tv, ref, tv);
        return 1;
      }
      if (is_cvar_set_name(name) && argc == 2) {
        buf_puts(b, "(");
        if (program_freezes_class(c)) {
          const char *fn = class_ruby_name(c, rcid) ? class_ruby_name(c, rcid) : c->classes[rcid].name;
          buf_printf(b, "(void)(sp_class_frozen_id(%d) ? (sp_raise_cls(\"FrozenError\", \"can't modify frozen %s: %s\"), 0) : 0), ",
                     rcid, comp_class_is_module(c, &c->classes[rcid]) ? "Module" : "Class", fn ? fn : "?");
        }
        buf_printf(b, "%s = ", ref);
        if (ct == TY_POLY) emit_boxed(c, argv[1], b);
        /* (a slot that holds a String's handle takes the String's) */
        else if (slot.handle) emit_strbuf_handle_of(c, argv[1], b);
        /* (an Integer or Float slot that holds its nil takes the value's oint) */
        else if (slot.kind == RK_OPT) emit_oint_expr(c, argv[1], ct, b);
        else emit_expr(c, argv[1], b);
        buf_puts(b, ", ");
        emit_cvar_set_flag(c, ccid, cvn, 1, b);
        emit_cvar_boxed(c, &slot, ref, b); buf_puts(b, ")");
        return 1;
      }
    }
    else if (is_cvar_get_name(name)) {
      buf_puts(b, "(");
      emit_cvar_name_error_given(c, rcid, cvn, given_string, b);
      buf_puts(b, ", sp_box_nil())");
      return 1;
    }
    /* (a variable the class never has: not defined, CRuby's NameError) */
    else if (is_cvar_remove_name(name)) {
      const char *cn = class_ruby_name(c, rcid) ? class_ruby_name(c, rcid) : c->classes[rcid].name;
      char msg[400]; snprintf(msg, sizeof msg, "class variable %s not defined for %s", cvn, cn);
      buf_printf(b, "(sp_raise_cls(\"NameError\", (sp_exc_stage_recv(sp_box_class((sp_Class){%d})), %s(",
                 rcid, given_string ? "sp_exc_stage_name_str" : "sp_exc_stage_name");
      emit_str_literal(b, cvn);
      buf_puts(b, "), ");
      emit_str_literal(b, msg);
      buf_puts(b, ")), sp_box_nil())");
      return 1;
    }
  }
  return 0;
}

/* The class value of an exception carries its class by name (cls_id -1):
   a reopened builtin exception class (`class RuntimeError; def self.name`)
   has no arm in the cls_id switch, nor has a program exception class when
   the value holds no id. Of the exception classes that define the class
   method themselves, the one the runtime class reaches first up its
   ancestry answers, as Ruby's lookup does. Emits, for the switch's default
   arm (class value _t<tk>, result _t<tr>), a head that sets the result and
   leaves the switch when one of them answers; nothing when none can. */
static void emit_exc_cls_name_pick(Compiler *c, int id, const CplanExcClassArm *arms, int xn,
                                   int tk, int tr, TyKind slot, int slot_h, int any_id, Buf *b) {
  int t = ++g_tmp;
  buf_printf(b, "{ const char *_xc%d = %s_t%d.cls_id < 0 ? sp_class_to_s(_t%d) : NULL; static const char *const _xn%d[] = {",
             t, any_id ? "1 || " : "", tk, tk, t);
  for (int q = 0; q < xn; q++) {
    const char *rn = class_ruby_name(c, arms[q].cls);
    buf_printf(b, "%s\"%s\"", q ? ", " : "", rn ? rn : c->classes[arms[q].cls].name);
  }
  /* (only an exception class's name: an unknown name ends the walk at once,
     and a reopened Exception would otherwise answer for any class) */
  buf_printf(b, "}; int _xi%d = _xc%d && (sp_exc_parent_of_name(_xc%d) || !strcmp(_xc%d, \"Exception\") || "
                "(sp_user_exc_parent_fn && sp_user_exc_parent_fn(_xc%d))) ? sp_exc_nearest_cls(_xc%d, _xn%d, %d) : -1; "
                "switch (_xi%d) {", t, t, t, t, t, t, t, xn, t);
  for (int q = 0; q < xn; q++) {
    Scope *s = &c->scopes[arms[q].mi];
    Buf call = {0};
    if (cmethod_takes_self_cls(c, s)) buf_printf(&call, "%s(_t%d)", mc_method(c, s), tk);
    else buf_printf(&call, "%s()", mc_method(c, s));
    TyKind kr = repr_method_ret_ty(s);
    int kr_h = repr_method_ret_is_handle(s);
    buf_printf(b, " case %d: _t%d = ", q, tr);
    if (slot == TY_POLY && kr != TY_POLY) emit_boxed_ret_call(c, s, call.p, b);
    else if (slot != TY_POLY && kr == TY_POLY) emit_unbox_repr(c, repr_rendered(c, slot, slot_h), call.p, b);
    else emit_text_conversion(c, id, repr_rendered(c, kr, kr_h), repr_rendered(c, slot, slot_h), CO_HOLD, call.p, "an exception class method result", b);
    free(call.p);
    buf_puts(b, "; break;");
  }
  buf_printf(b, " } if (_xi%d >= 0) break; } ", t);
}

/* A class method and the inherited Object default write the same switch
   slot. An unread method runs for its effects and leaves the initial value. */
static void emit_class_arm_result(Compiler *c, const Scope *s, const char *call,
                                  int tr, TyKind slot, int slot_h, int onil, Buf *b) {
  Repr from = repr_of_ret(c, s);
  if (!is_scalar_ret(from.as_ty)) { buf_puts(b, call); return; }
  buf_printf(b, "_t%d = ", tr);
  if (slot == TY_POLY && from.as_ty != TY_POLY) emit_boxed_ret_call(c, s, call, b);
  else if (onil && from.as_ty == TY_POLY) buf_printf(b, "%s(%s)", oint_unbox(slot), call);
  else if (onil && from.kind != RK_OPT) buf_printf(b, "%s(%s)", oint_of(slot), call);
  else if (slot != TY_POLY && from.as_ty == TY_POLY) emit_unbox_repr(c, repr_rendered(c, slot, slot_h), call, b);
  else if (slot_h && !from.handle) {
    Buf box = {0};
    emit_boxed_ret_call(c, s, call, &box);
    buf_printf(b, "sp_poly_as_strbuf(%s)", box.p);
    free(box.p);
  }
  else if (slot == TY_STRING && !slot_h && from.handle) str_read_handle(b, call);
  else buf_puts(b, call);
}

/* A class value without a class-id arm may still reach an exception
   override by name. Otherwise the ordinary Module reader answers. */
static void emit_class_reader_default(Compiler *c, int id, const char *name, int tk, int tr,
                                      TyKind slot, int slot_h, int onil, Buf *b) {
  char nb[128];
  if (is_class_name_name(name)) snprintf(nb, sizeof nb, "sp_str_frozen_name(sp_class_name_or_nil(_t%d))", tk);
  else snprintf(nb, sizeof nb, "%s(_t%d)", comp_class_reader_fn(c, name, 0), tk);
  buf_puts(b, " default: ");
  if (!onil) {
    int n;
    CplanExcClassArm *a = cplan_exc_class_arms(c, id, name, 0, &n);
    if (n) emit_exc_cls_name_pick(c, id, a, n, tk, tr, slot, slot_h, 0, b);
    free(a);
  }
  if (slot == TY_POLY && !is_class_name_name(name)) {
    /* A class display override returns its Ruby object directly.
       The builtin display borrows a C name for a fresh String. */
    buf_printf(b, "if (!sp_user_display_box(sp_box_class(_t%d), %d, &_t%d)) "
                  "_t%d = SP_SEBOX(sp_String_from_cstr(%s(_t%d))); break;",
               tk, is_inspect_name(name), tr, tr, comp_class_reader_fn(c, name, 1), tk);
  }
  else if (slot == TY_POLY) buf_printf(b, "_t%d = sp_box_str_new(%s); break;", tr, nb);
  else if (slot_h) buf_printf(b, "_t%d = sp_strface_h_bytes(%s); break;", tr, nb);
  else buf_printf(b, "_t%d = %s; break;", tr, nb);
}


static int cls_value_object_default(Compiler *c, CplanClsFallback f, const char *name, int argc, const int *argv,
                                    int splat, int argsN, int tk, int tr, TyKind slot, int slot_h, int onil, Buf *b) {
  if (f.kind == CF_NONE || f.kind == CF_UNSUPPORTED) return 0;
  const NodeTable *nt = c->nt;
  int omi = f.mi;
  if (f.kind == CF_VISIBILITY) {
    int vis = f.vis;
    int ts = ++g_tmp, td = ++g_tmp;
    const char *kind = vis == SP_VIS_PROTECTED ? "protected" : "private";
    buf_printf(b, " default: sp_raise_cls(\"NoMethodError\", ({ sp_RbVal _t%d = sp_box_class(_t%d); "
                  "SP_GC_ROOT_RBVAL(_t%d); const char *_t%d = sp_nomethod_recv_desc(_t%d); SP_GC_ROOT_STR(_t%d); "
                  "sp_stage_recv_msg(sp_sprintf(\"%s method '", ts, tk, ts, td, ts, td, kind);
    emit_c_escaped(b, name);
    buf_printf(b, "' called for %%s\", _t%d), _t%d); })); break;", td, ts);
    return 1;
  }
  Scope *os = &c->scopes[omi];
  if (f.kind == CF_TOP_SELF) {
    buf_puts(b, " default: sp_raise_cls(\"NotImplementedError\", \"");
    emit_c_escaped(b, name);
    buf_puts(b, ": a top-level def that reads self, called with another self than main, is not supported\"); break;");
    return 1;
  }
  buf_puts(b, " default: ");
  if (f.kind == CF_ARITY) {
    char am[600];
    if (splat) {
      char kw[256];
      scope_arity_kw_suffix(c, os, kw, sizeof kw);
      arity_message(am, sizeof am, argc, os->nrequired, os->nparams, kw);
    }
    else {
      int kwh = nt_argv_kwh(nt, argv, argc);
      poly_arm_count(c, os, kwh, kwh >= 0 ? argc - 1 : argc, -1, am, sizeof am);
    }
    emit_poly_arity_raise(b, am);
    buf_puts(b, " break;");
    return 1;
  }
  Buf cb; memset(&cb, 0, sizeof cb);
  buf_printf(&cb, "%s(", mc_method(c, os));
  const char *lead = "";
  if (os->class_id >= 0) { buf_printf(&cb, "sp_box_class(_t%d)", tk); lead = ", "; }
  Buf apre; memset(&apre, 0, sizeof apre);
  Buf *sv_apre = g_pre; g_pre = &apre;
  emit_args_filled(c, omi, argsN, lead, &cb);
  g_pre = sv_apre;
  buf_puts(&cb, ")");
  if (apre.p && apre.p[0]) { buf_puts(b, "{ "); buf_puts(b, apre.p); }
  emit_class_arm_result(c, os, cb.p, tr, slot, slot_h, onil, b);
  if (apre.p && apre.p[0]) buf_puts(b, "; }");
  free(apre.p);
  free(cb.p);
  buf_puts(b, "; break;");
  return 1;
}

/* Emit `case <ci>:` arms inside a class-value switch for every Struct class
   that has no user class-method override of `name` (`members`/`keyword_init?`),
   skipping any class already emitted in `skip_k[0..nskip-1]`. */
static int emit_cls_value_struct_record_cases(Compiler *c, int id, const char *name,
                                              const int *skip_k, int nskip,
                                              int tk, int tr, TyKind slot, Buf *b) {
  int emitted = 0;
  for (int i = 0; i < c->nclasses; i++) {
    ClassInfo *ci = &c->classes[i];
    if (!ci->is_struct || (ci->is_data && name[0] != 'm') ||
        call_target(c, id, i, name, CT_CMETHOD, NULL) >= 0) continue;
    int dup = 0;
    for (int s = 0; s < nskip && !dup; s++) if (skip_k[s] == i) dup = 1;
    if (dup) continue;
    if (name[0] == 'm')
      buf_printf(b, " case %d: _t%d = %ssp_cls_members(sp_box_class(_t%d))%s; break;", i, tr,
                 slot == TY_POLY ? "sp_box_poly_array(" : "", tk, slot == TY_POLY ? ")" : "");
    else
      buf_printf(b, " case %d: _t%d = sp_cls_keyword_init_p(sp_box_class(_t%d)); break;", i, tr, tk);
    emitted++;
  }
  return emitted;
}

/* Class's own answer to superclass, ancestors, included_modules or subclasses for the class in the C variable `cv`, and
   its kind; TY_UNKNOWN, and nothing written, for another name.
   sp_class_superclass only knows the user chain; a builtin class needs
   sp_builtin_superclass (Integer -> Numeric), as sp_class_is_ancestor
   already dispatches, its answer named as the compiler names a class
   (emit_cv_canon). BasicObject (the root) yields the nil-class
   sentinel there (#2654). A Module has no #superclass -> NoMethodError. */
static TyKind class_relatives_text(Compiler *c, const char *name, const char *cv, Buf *b) {
  if (sp_streq(name, "superclass")) {
    buf_printf(b, "sp_class_is_module_val(%s) ? "
                  "(sp_raise_cls(\"NoMethodError\", sp_sprintf(\"undefined method 'superclass' for module %%s\", %s(%s))), (sp_Class){0}) : ",
               cv, comp_class_display_fn(c), cv);
    emit_cv_canon(c, b, "(%s.cls_id>=0?sp_class_superclass(%s):sp_builtin_superclass(%s))", cv, cv, cv);
    return TY_CLASS;
  }
  if (sp_streq(name, "ancestors")) buf_printf(b, "sp_class_ancestors(%s)", cv);
  else if (sp_streq(name, "included_modules")) buf_printf(b, "sp_class_included_modules(%s)", cv);
  else if (sp_streq(name, "subclasses")) buf_printf(b, "sp_cls_subclasses(sp_box_class(%s))", cv);
  else return TY_UNKNOWN;
  return TY_POLY_ARRAY;
}

/* The default arm of a class-value dispatch over a method of Class's own
   (Module#include?), which some class of the program defines (`def
   self.include?`): a class without its own answers by the Class row, as
   CRuby's lookup reaches Module's. 0 where no row answers the call. */
static int cls_value_row_default(Compiler *c, int id, int recv, const char *name, int argc, const int *argv,
                                 const TyKind *argt, int tk, int tr, TyKind slot, Buf *b) {
  if (argc == 0) {
    char cv[24];
    snprintf(cv, sizeof cv, "_t%d", tk);
    Buf rel; memset(&rel, 0, sizeof rel);
    TyKind rk = class_relatives_text(c, name, cv, &rel);
    if (rk != TY_UNKNOWN) {
      int ok = slot == TY_POLY || slot == rk;
      if (ok) {
        buf_printf(b, " default: _t%d = ", tr);
        if (slot == TY_POLY) emit_boxed_text(c, rk, rel.p, b);
        else buf_puts(b, rel.p);
        buf_puts(b, "; break;");
      }
      free(rel.p);
      return ok;
    }
  }
  /* the rows of a name answer one kind: the one an argument kind picks is
     the template's, which the arm text below finds */
  const BuiltinOp *op = bop_find(TY_CLASS, name, argc, nt_ref(c->nt, id, "block") >= 0);
  if (!op) return 0;
  TyKind res = bop_native_result(op, TY_CLASS);
  if (ty_is_unknown_or_void(res) || (slot != TY_POLY && slot != res)) return 0;
  char rt[32];
  snprintf(rt, sizeof rt, "_t%d", tk);
  /* the dispatch holds each argument boxed: the row reads it as the kind it
     had, as its own call would have */
  int slots[4], vws[4], n = 0;
  for (int i = 0; i < argc && i < 4; i++) {
    if (ty_is_untyped(argt[i]) || repr_as_ty(c, argv[i]) != TY_POLY) continue;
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
typedef struct { Compiler *c; int cls, any; const ElabWindow *w; } OwnListVersioned;   /* (w: the list's runs, where known) */
static void own_list_versioned_note(void *ud, const char *nm, int vis) {
  OwnListVersioned *v = ud;
  ElabVersion vs[2];
  if (vis < 0 || name_is_synth_method(v->c, nm) || is_initialize_family(nm)) return;
  int n = elab_history_versions(v->c, v->cls, 0, nm, vs, 2);
  LrKind k = n == 1 ? vs[0].v->kind : LR_OPAQUE;
  if (n != 1 || (k != LR_DEF && k != LR_READER && k != LR_WRITER) || vs[0].v->body ||
      (elab_versions_late(v->c, nm, vs, n) == 2 && !(v->w && (elab_def_before_window(v->c, v->w, vs[0].v->node) || elab_def_with_class(v->c, vs[0].v->node)))) ||
      elab_history_open(v->c, v->cls, 0, nm) ||
      elab_history_vis_word(v->c, v->cls, 0, nm))
    v->any = 1;
}

/* (...of those whose cells list id does not read, a late one placed by its def, or whose visibility a word may change
   between two runs of the list) */
typedef struct { OwnListVersioned ver; int id, mask; } OwnListUnread;
static void own_list_unread_note(void *ud, const char *nm, int vis) {
  OwnListUnread *v = ud;
  CplanCells cs;
  if (v->ver.any) return;
  if (vis >= 0 && elab_history_vis_word(v->ver.c, v->ver.cls, 0, nm)) v->ver.any = 1;
  else if (!cplan_list_cells(v->ver.c, v->id, v->ver.cls, CT_OWN, nm, v->mask, &cs)) own_list_versioned_note(&v->ver, nm, vis);
}

/* (a word of class cls of a visibility mask lists, on a method it inherits: CRuby lists the name as the class's own from
   there on, the table does not) */
static int own_list_inherited_word(Compiler *c, int cls, int mask) {
  const ClassInfo *k = &c->classes[cls];
  for (int i = 0; i < k->nvis; i++)
    if ((core_bit_of_vis(k->vis_kinds[i]) & mask) && cplan_word_on_inherited(c, cls, k->vis_names[i])) return 1;
  return 0;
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
  if (vm && emit_core_class_method_list(c, id, b, nt, name, recv, argc, argv)) return 1;
  /* (nil reads as false on a class held in a value; on self or a constant the list's readers of the table take
     `(false)` alone, list_cells_shape) */
  NodeKind rk = recv >= 0 ? nt_kind(nt, recv) : NK_SelfNode, ak = argc == 1 ? nt_kind(nt, argv[0]) : NK_NONE;
  if (!vm || (ak != NK_FalseNode && (ak != NK_NilNode || rk == NK_SelfNode || nt_is_const_ref_kind(rk)))) return 0;
  /* (a constant's, a class body's self's or a class-tag arm's class, cplan_class_receiver) */
  int ci2 = cplan_class_receiver(c, recv, ELAB_GAIN_METHODS);
  /* (a receiverless one in a block of a class body that keeps self, an iterator's: the body's class, list_cells_shape) */
  if (ci2 < 0 && recv < 0 && list_cells_shape(c, id) == 2) ci2 = list_recv_static_ci(c, id);
  /* (...and one in a module's class method: the module, its only self) */
  if (ci2 < 0 && list_cells_shape(c, id) == 2) {
    int cm = list_cmethod_class(c, id);
    if (cm >= 0 && comp_class_is_module(c, &c->classes[cm])) ci2 = cm;
  }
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
  /* (its private and protected forms too where the list reads the cells, list_cmethod_class) */
  int cm_cells = list_cells_shape(c, id) == 2 && list_cmethod_class(c, id) >= 0;
  if ((recv < 0 || nt_kind(nt, recv) == NK_SelfNode) && (sp_streq(name, "instance_methods") || sp_streq(name, "public_instance_methods") || cm_cells)) {
    int ci = -1;
    int *ks = sp_xmalloc(sizeof *ks * (size_t)(c->nclasses > 0 ? c->nclasses : 1));
    unsigned form = 0;
    int nks = cplan_self_list_classes(c, id, recv, name, ks, &ci, &form), dyn = (form & CSL_DYN) != 0, at_site = 0;
    if (nks > 0 && (form & CSL_SPLICE) && g_cg.self.self && g_cg.self.emitting_class_id >= 0) ci = g_cg.self.emitting_class_id, dyn = 0, at_site = 1;
    if (nks > 0 && !dyn) nks = 1, ks[0] = ci;
    /* (a method that neither takes its receiving class nor has it at the site, in a class with a class below
       it that can receive the call, a `class << self` def or an extended module's method: left to raise) */
    if (nks > 0 && !dyn && !at_site && (cplan_rt_site(c, ci) || comp_new_receivers(c, ci) > 0)) nks = 0;
    /* (a list with such a name is left to raise where this arm reads no cell: one the cells answer reads them,
       refl_at) */
    OwnListVersioned ver = { c, -1, 0 };
    for (int i = 0; i < nks && !ver.any && !cm_cells; i++) ver.cls = ks[i], cplan_list_candidates(c, ks[i], CT_OWN, own_list_versioned_note, &ver);
    /* (...and where the method takes its class for its lists alone, has a class below that no call
       reaches, or is a module's, of the names it reads no cell of) */
    ElabWindow w;
    OwnListUnread un = { { c, -1, 0, elab_call_window(c, id, &w) == ELAB_YES && !w.never ? &w : NULL }, id, im_pub | im_prot << 1 | im_priv << 2 };
    int below = 0;
    if (ci >= 0) comp_descendants(c, ci, &below);
    if (cm_cells && nks > 0 && (list_module_method(c, id) || (!dyn && !at_site && below > 0) || cmethod_takes_self_cls(c, comp_scope_of(c, id)) == CM_SELF_LIST))
      for (int i = 0; i < nks && !un.ver.any; i++) {
        un.ver.cls = ks[i];
        un.ver.any = own_list_inherited_word(c, ks[i], un.mask);
        if (!un.ver.any) cplan_list_candidates(c, ks[i], CT_OWN, own_list_unread_note, &un);
      }
    if (ver.any || un.ver.any) nks = 0;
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
  int own_vm = (im_pub << SP_VIS_PUBLIC) | (im_prot << SP_VIS_PROTECTED) | (im_priv << SP_VIS_PRIVATE);
  if (any || (cv && !untold && cls_value_core_cases(c, id, own_vm, 0, 0, NULL))) {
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
    cls_value_core_cases(c, id, own_vm, 0, rt, b);
    cls_value_unlisted_default(name, tc, b);
    buf_printf(b, " sp_box_poly_array(_t%d ? _t%d : sp_PolyArray_new()); })", rt, rt);
    return 1;
  }
  return 0;
}

/* See codegen_call_arms.h. */
int emit_super_instance_method_list(Compiler *c, int id, const Scope *s, const char *name, const char *cls,
                                    const char *inherit, Buf *b) {
  int vm = method_list_vis_mask(name), ci = s->class_id, nd = 0;
  int pub = (vm >> SP_VIS_PUBLIC) & 1, prot = (vm >> SP_VIS_PROTECTED) & 1, priv = (vm >> SP_VIS_PRIVATE) & 1;
  int mod = comp_class_is_module(c, &c->classes[ci]), dyn = !mod && cmethod_takes_self_cls(c, s);
  int own = !sp_streq(inherit, "1"), all = !sp_streq(inherit, "0");
  const int *ds = dyn ? comp_descendants(c, ci, &nd) : NULL;
  for (int i = -1; i < nd; i++) {
    int k = i < 0 ? ci : ds[i];
    if (mod ? !cplan_module_listable(c, k, NULL) : all && !an_object_methods_listable(c, id, k, name)) return 0;
    /* (an own name whose history the run decides: no cell reads it here) */
    OwnListVersioned ver = { c, k, 0 };
    if (own) cplan_list_candidates(c, k, CT_OWN, own_list_versioned_note, &ver);
    if (ver.any) return 0;
  }
  int rt = ++g_tmp;
  buf_printf(b, "({ sp_PolyArray *_t%d = NULL; ", rt);
  if (dyn) { buf_puts(b, "switch ("); emit_class_value_key(c, -1, cls, b); buf_puts(b, ") {"); }
  for (int i = -1; i < nd; i++) {
    int k = i < 0 ? ci : ds[i];
    if (dyn) buf_printf(b, " case %d:", k);
    buf_printf(b, " _t%d = ", rt);
    if (own && all) buf_printf(b, "(%s) ? ", inherit);
    if (all) {
      ReflNames r = {0};
      refl_at(&r, id, k, 0);
      refl_inherited_list(c, k, vm, &r);
      refl_emit_sym_array(c, k, &r, b);
      refl_free(&r);
    }
    if (own && all) buf_puts(b, " : ");
    if (own) {
      ReflNames r = {0};
      refl_at(&r, id, k, CT_OWN);
      if (mod) refl_module_own_methods(c, k, pub, prot, priv, &r);
      else refl_own_instance_methods(c, k, pub, prot, priv, 0, &r);
      refl_emit_sym_array(c, k, &r, b);
      refl_free(&r);
    }
    buf_puts(b, dyn ? "; break;" : ";");
  }
  if (dyn) buf_puts(b, " default: break; }");
  buf_printf(b, " _t%d ? _t%d : sp_PolyArray_new(); })", rt, rt);
  return 1;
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
  if (!(ty_is_object(rt0) && ty_object_class(rt0) < c->nclasses && !cplan_builtin_call(c, id) &&
        call_answers(c, id, ty_object_class(rt0), "class", 0, NULL))) {
    TyKind rt = rt0;
    /* When emitting a scope transplanted from a builtin-reopen class (Object/Array/
       Numeric), self is sp_RbVal even if the nscope-based type says otherwise.
       Override the inferred type to TY_POLY so we get sp_poly_class_name(self).
       Exception: TrueClass/FalseClass use int self; keep TY_BOOL for ternary. */
    if (g_cg.self.emitting_class_id >= 0 &&
        nt_kind(nt, recv) == NK_SelfNode &&
        !nt_pass_flag(nt, recv, NT_PF_SCLASS_VALUE) &&
        is_builtin_reopen(c->classes[g_cg.self.emitting_class_id].name)) {
      const char *ecn = c->classes[g_cg.self.emitting_class_id].name;
      /* an IO reopening's self is the sp_File handle, an Enumerator's the sp_Enumerator, a MatchData's the sp_MatchData */
      if (!sp_streq(ecn, "TrueClass") && !sp_streq(ecn, "FalseClass") && !io_family_class(c, g_cg.self.emitting_class_id) && !sp_streq(ecn, "Enumerator") && !sp_streq(ecn, "MatchData"))
        rt = TY_POLY;
    }
    /* self in the program's String is any String or String subclass instance:
       its class is read off the box as a boxed String's is */
    if (nt_kind(nt, recv) == NK_SelfNode && program_has_strsub(c)) {
      const Scope *ss = comp_scope_of(c, recv);
      if (ss && ss->class_id >= 0 && ss->class_id == comp_core_class(c, CORE_STRING)) rt = TY_STRING;
    }
    /* ...and self in the program's Array or Hash may be an instance of a
       subclass, boxed as its builtin: its class is read off the box too */
    if (nt_kind(nt, recv) == NK_SelfNode && program_has_arysub(c) && (ty_is_array(rt) || ty_is_hash(rt))) {
      const Scope *ss = comp_scope_of(c, recv);
      if (ss && ss->class_id >= 0 && !ss->is_cmethod &&
          (ss->class_id == comp_core_class(c, CORE_ARRAY) || ss->class_id == comp_core_class(c, CORE_HASH))) {
        buf_puts(b, "sp_poly_class_val(");
        emit_boxed(c, recv, b);
        buf_puts(b, ")");
        return 1;
      }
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
    if ((ty_is_string(rt)) && program_has_strsub(c)) {
      buf_puts(b, "sp_poly_class_val(");
      emit_boxed(c, recv, b);
      buf_puts(b, ")");
      return 1;
    }
    /* (so may a Time be, self in the program's Time above all: its subclass's instance is held as a Time) */
    if (rt == TY_TIME && program_has_timesub(c)) {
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
         Enumerator::Chain, a product Enumerator::Product, and a blockless
         step Enumerator::ArithmeticSequence; every other
         enumerator is an Enumerator (#2545). The slot holds NULL for nil, as
         `v&.each` answers for a nil `v`: that is a NilClass, as a MatchData
         slot's no-match is. */
      int te = ++g_tmp;
      buf_printf(b, "({ sp_Enumerator *_t%d = ", te); emit_expr(c, recv, b);
      buf_printf(b, "; !_t%d ? ", te); emit_builtin_class_value(c, "NilClass", b);
      buf_printf(b, " : _t%d->is_chain ? ", te); emit_builtin_class_value(c, "Enumerator::Chain", b);
      buf_printf(b, " : _t%d->is_product ? ", te); emit_builtin_class_value(c, "Enumerator::Product", b);
      buf_printf(b, " : _t%d->is_aseq ? ", te); emit_builtin_class_value(c, "Enumerator::ArithmeticSequence", b);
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
    case TY_MUTEX:
      /* a Monitor is a Mutex with its reentrant flag on: the class is read
         off the flag, as a boxed one's is (sp_Mutex_class_name) */
      if (sp_feature_enabled("monitor")) {
        buf_puts(b, "sp_mutex_class_pick("); emit_expr(c, recv, b); buf_puts(b, ", ");
        emit_builtin_class_value(c, "NilClass", b); buf_puts(b, ", ");
        emit_builtin_class_value(c, "Monitor", b); buf_puts(b, ", ");
        emit_builtin_class_value(c, "Thread::Mutex", b); buf_puts(b, ")");
        return 1;
      }
      cn = "Thread::Mutex"; break;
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
    case TY_METHOD: {
      MethodKind mk = method_expr_kind(c, recv);
      /* (a value no fact tells the kind of, `c ? m : m.unbind`: the kind its
         maker stamped, sp_bm_set_unbound) */
      if (mk == MK_UNTOLD && repr_of(c, recv).kind == RK_PTR) {
        int tm = ++g_tmp;
        buf_printf(b, "({ sp_BoundMethod *_t%d = ", tm); emit_expr(c, recv, b);
        buf_printf(b, "; !_t%d ? ", tm); emit_builtin_class_value(c, "NilClass", b);
        buf_printf(b, " : _t%d->unbound ? ", tm); emit_builtin_class_value(c, "UnboundMethod", b);
        buf_puts(b, " : "); emit_builtin_class_value(c, "Method", b); buf_puts(b, "; })");
        return 1;
      }
      cn = mk == MK_UNBOUND ? "UnboundMethod" : "Method";
      break;
    }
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
      /* ...unless the program subclasses it (native_subclass, #9269): the
         object may be an instance of the subclass, whose id is the struct's
         first field, the object header's cls_id */
      int _nsub = 0;
      for (int k = 0; _cidx >= 0 && k < c->nclasses && !_nsub; k++) _nsub = c->classes[k].nsub_root == _cidx + 1;
      if (_nsub) {
        int _tn = ++g_tmp;
        int _nilc = nt_kind(c->nt, recv) == NK_SelfNode ? _cidx : cv_builtin_class_id(c, "NilClass");
        buf_printf(b, "({ void *_t%d = (void *)(", _tn); emit_expr(c, recv, b);
        buf_printf(b, "); ((sp_Class){_t%d ? *(sp_int *)_t%d : %d}); })", _tn, _tn, _nilc);
        return 1;
      }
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
    if (cn && (ty_is_int_or_float(rt))) {
      /* a nullable Integer / Float slot (a nil-returning <=>, a missing key)
         reports NilClass when it holds nil, matching how p prints it; a plain
         one is never nil */
      const char *cls = rt == TY_INT ? "Integer" : "Float";
      if (repr_has_opt(c, recv)) {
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
    int sym_nil = rt == TY_SYMBOL && repr_of(c, recv).may_nil;
    if (cn && ((ty_null_is_nil(rt) && node_may_be_null_nil(c, recv)) || sym_nil)) {
      /* NULL is this pointer slot's nil (a Symbol's is its nil id), whose class is NilClass */
      int tcv = ++g_tmp;
      Buf crb = expr_buf(c, recv);
      buf_puts(b, "({ "); emit_ctype(c, rt, b);
      buf_printf(b, " _t%d = %s; _t%d%s ? ", tcv, crb.p ? crb.p : "0", tcv, sym_nil ? " != (sp_sym)-1" : "");
      emit_builtin_class_value(c, cn, b);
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
      if (!g_arm.builtin_arm && !cplan_builtin_call(c, id) && user_defines_or_reads(c, "class")) return 0;
      /* a rescued exception boxes under SP_BUILTIN_EXCEPTION: one of a
         class of the program answers that class's own id, as the typed
         receiver does (sp_user_exc_class), so #ancestors and #include? walk
         its modules and its user parents */
      int nxs = 0;
      if (g_cgp.needs_class_machinery && comp_exc_subclasses(c, &nxs) && nxs > 0) {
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

/* A class value's name reader renders its C name; where the call is read as
   a handle (a `.to_s` on it), the handle of that name */
static int cls_reader_handle_open(Compiler *c, int id, const char *name, Buf *b) {
  if (!native_handle_wanted(c, id)) return 0;
  buf_puts(b, is_class_name_name(name) ? "sp_strface_h_bytes(sp_str_frozen_name(" : "sp_strface_h_bytes((");
  return 1;
}

/* A class method of the program named like the reader (a `def self.name`)
   types the call poly, as #8102's sub did: the reader's String, or the nil
   name answers, is boxed for that slot. Closed by as many ")" as it answers. */
static int cls_reader_box_open(Compiler *c, int id, const char *name, int hdl, Buf *b) {
  if (hdl || !cls_reader_is_boxed(c, id)) return 0;
  /* (Module#name's String is frozen, as the handle form's sp_str_frozen_name makes it; to_s and inspect are not) */
  if (is_class_name_name(name)) { buf_puts(b, "sp_box_nullable_str_new(sp_str_frozen_name("); return 2; }
  buf_puts(b, "sp_box_str_new(");
  return 1;
}

/* Does a builtin class or module value recv (Integer, Comparable, or one
   only the run knows) answer name by the program's reopened Class or Module
   (class_reopen_cmethod)? A constant names which one it is; any other value
   does when the Module reopening's instance method is the one every class and
   module answers by, the Class reopening defining none of its own
   (reopen_copy_cmethod: not a `def self.x` of either, which only Module or
   Class answers) */
static int builtin_cls_reopen_answers(Compiler *c, int id, int recv, const char *name) {
  if (recv >= 0 && nt_is_const_ref_kind(nt_kind(c->nt, recv))) return class_reopen_cmethod(c, id, recv, name) >= 0;
  int rc = comp_core_class(c, CORE_CLASS_REOPEN), mm = module_reopen_class(c);
  return reopen_copy_cmethod(c, id, mm, name, 1) >= 0 && reopen_copy_cmethod(c, id, rc, name, 1) < 0;
}
int cls_value_raise_mm(const NodeTable *nt, int id, const char *name) {
  return name && nt_pass_flag(nt, id, NT_PF_MM_SPLIT) && is_method_missing_method(name) && nt_str(nt, id, "written_name");
}
const char *cls_value_raise_name(const NodeTable *nt, int id, const char *name) {
  return cls_value_raise_mm(nt, id, name) ? nt_str(nt, id, "written_name") : cls_side_plain(name);
}
/* Keep the class and the arguments on the exception. Evaluate the
   receiver before the ordinary missing-call operand sequence. */
static void emit_cls_value_nomethod(Compiler *c, int id, int recv, const char *self_cls, const char *name, Buf *b) {
  int tk = ++g_tmp;
  buf_puts(b, "({ ");
  if (recv < 0) buf_printf(b, "sp_RbVal _t%d = sp_box_class(%s); ", tk, self_cls);
  else {
    Buf pre = {0}, eb = {0};
    Buf *sv = g_pre; g_pre = &pre;
    emit_expr(c, recv, &eb);
    g_pre = sv;
    buf_drain_to(&pre, b);
    buf_printf(b, "sp_RbVal _t%d = sp_box_class(%s); ", tk, eb.p ? eb.p : "SP_CLASS_NIL");
    free(eb.p);
  }
  CgPre sv = cg_pre_enter(b, 0);
  emit_held_receiver_nomethod(c, id, name, 0, tk, b);
  cg_pre_leave(sv);
  TyKind rt = repr_as_ty(c, id);
  if (repr_of(c, id).kind == RK_BOXED || rt == TY_POLY || ty_is_unknown_or_void(rt)) buf_puts(b, "sp_box_nil(); })");
  else buf_printf(b, "%s; })", default_value_from_compiler(c, rt));
}
/* A builtin's class method in a form no arm of the split took, on a class value (cplan_cls_value_builtin_untaken) */
int emit_call_cls_value_untaken(Compiler *c, int id, Buf *b) {
  const char *name = nt_str(c->nt, id, "name");
  if (!cplan_cls_value_builtin_untaken(c, id, name)) return 0;
  emit_cls_value_nomethod(c, id, nt_ref(c->nt, id, "receiver"), NULL, name, b);
  return 1;
}
/* Where `id` stands under `root`: 0 not there (a copy's node, an include's or
   an extend's, stands elsewhere), 1 reached as root runs, 2 in the body of a
   lambda or proc literal, which runs only when it is called (a definition
   below root is not entered). in: inside such a body already. */
static int cm_place(const NodeTable *nt, int root, int id, int in) {
  if (root < 0) return 0;
  if (root == id) return in ? 2 : 1;
  NodeKind k = nt_kind(nt, root);
  if (nt_is_scope_owner_kind(k)) return 0;
  int lit = k == NK_LambdaNode ? root : -1;
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, root, "name");
    int r = nt_ref(nt, root, "receiver");
    if (nm && ((is_proc_constructor(nm) && r < 0) ||
               (is_new_name(nm) && r >= 0 && nt_kind(nt, r) == NK_ConstantReadNode &&
                nt_name_is(nt, r, SYM_PROC))))
      lit = nt_ref(nt, root, "block");
  }
  int nr = nt_num_refs(nt, root);
  for (int i = 0; i < nr; i++) {
    int x = nt_ref_at(nt, root, i);
    int p = cm_place(nt, x, id, in || (lit >= 0 && (x == lit || root == lit)));
    if (p) return p;
  }
  int na = nt_num_arrs(nt, root);
  for (int i = 0; i < na; i++) {
    int n = 0; const int *ids = nt_arr_at(nt, root, i, &n);
    for (int j = 0; j < n; j++) { int p = cm_place(nt, ids[j], id, in || root == lit); if (p) return p; }
  }
  return 0;
}
/* Is `id` in a lambda or proc literal of `root`'s, not reached as root runs? */
static int cm_in_proc_literal(const NodeTable *nt, int root, int id) {
  return cm_place(nt, root, id, 0) == 2;
}
/* May a proc value run with another self: handed to a definer or an
   instance_exec as a value (`define_method(:m, pr)`, `instance_exec(&pr)`)
   anywhere in the program? */
static int proc_value_may_rebind_self(Compiler *c) {
  static const char *const rebinders[] = {
    "define_method", "define_singleton_method", "instance_exec", "instance_eval",
    "class_exec", "module_exec", "class_eval", "module_eval", NULL };
  const NodeTable *nt = c->nt;
  int n = 0;
  const int *ids = nt_nodes_of_kind(nt, NK_CallNode, &n);
  for (int i = 0; i < n; i++) {
    const char *cn = nt_str(nt, ids[i], "name");
    if (!cn || !str_in(cn, rebinders)) continue;
    int blk = nt_ref(nt, ids[i], "block");
    if (blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode) return 1;
    int ac = 0; nt_call_args(nt, ids[i], &ac);
    if (ac >= (is_define_method_name(cn) || is_define_singleton_method_name(cn) ? 2 : 1) &&
        !(sp_streq(cn, "instance_eval") || sp_streq(cn, "class_eval") || sp_streq(cn, "module_eval"))) return 1;
  }
  return 0;
}
/* The class a class method's self is at call id, a call on self or with no
   receiver in a `def self.` of a program class whose name a class below
   defines as a class method (each class the method runs for has a copy of
   its own, specialize_cmethod_for, so the class is the copy's), and in
   self_cls the C of that class value; -1 for any other call. any: the name
   may be one no class below defines, for a caller that asks what else may
   answer it (cplan_const_cmethod_unanswered). */
static int cmethod_self_call_class(Compiler *c, int id, int recv, int any, char *self_cls, size_t cap) {
  const NodeTable *nt = c->nt;
  if (recv >= 0 && (nt_kind(nt, recv) != NK_SelfNode || nt_int(nt, recv, "ie_rself", 0) || nt_pass_flag(nt, recv, NT_PF_IE_SELF) ||
                    ie_class_of(c, recv) != -1)) return -1;
  /* (not in a block an instance_eval or a class_eval runs on another self) */
  if (ie_class_of(c, id) != -1 || ie_class_eval_target(c, id) != -2) return -1;
  Scope *s = comp_scope_of(c, id);
  if (!s || !s->is_cmethod || s->def_node < 0 || s->class_id < 0 || s->class_id >= c->nclasses) return -1;
  /* (only where a class below defines the name) */
  const char *name = nt_str(nt, id, "name");
  int below = 0;
  for (int d = 0; name && d < c->nclasses && !below; d++)
    below = d != s->class_id && is_descendant(c, d, s->class_id) && call_target(c, id, d, name, CT_CMETHOD, NULL) >= 0;
  /* (or, where none does, a call in a lambda or proc the method makes,
     which runs only when it is called: the method's own run does not reach
     it, and a computed send can run the method. Unless a proc value can
     run with another self, which may answer the name) */
  if (!below) {
    int in_proc = cm_in_proc_literal(nt, nt_ref(nt, s->def_node, "body"), id);
    /* (a conditional def's arm the module has no method of, `m#__condN`, is a gap: desugar_conditional_defs) */
    if (in_proc ? proc_value_may_rebind_self(c) : !any || !name || strstr(name, "#__cond")) return -1;
  }
  if (cmethod_takes_self_cls(c, s)) snprintf(self_cls, cap, "%s", cmethod_cls_token(c, s));
  else snprintf(self_cls, cap, "((sp_Class){%d})", s->class_id);
  return s->class_id;
}
/* See codegen_call_arms.h. */
int emit_cmethod_self_nomethod(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  const char *name = nt_str(nt, id, "name");
  char self_cls[64];
  if (!name || cmethod_self_call_class(c, id, recv, 0, self_cls, sizeof self_cls) < 0) return 0;
  emit_cls_value_nomethod(c, id, recv, self_cls, name, b);
  return 1;
}
int emit_call_const_cmethod_unanswered(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  const char *name = nt_str(nt, id, "name");
  char self_cls[64];
  /* (and a call on a class method's self, or with no receiver there: the
     method's copy for a class whose class side lacks the name, which only a
     subclass defines, raises when it runs) */
  int sk = name ? cmethod_self_call_class(c, id, recv, 1, self_cls, sizeof self_cls) : -1;
  if (sk < 0 && (recv < 0 || !name || !nt_is_const_ref_kind(nt_kind(nt, recv)))) return 0;
  int k = sk >= 0 ? sk : const_node_class_index(c, recv);
  int argc = 0; nt_call_args(nt, id, &argc);
  /* (a call in a lambda or proc a class method makes, which runs only when
     it is called, and only where no class below answers the name: a send
     with a name the run gives is no definer of its own there. Refusing
     there refused a program for code it may never run, a method only a
     computed send reaches) */
  Scope *ks = comp_scope_of(c, id);
  int in_proc = sk >= 0 && ks && ks->def_node >= 0 && cm_in_proc_literal(nt, nt_ref(nt, ks->def_node, "body"), id);
  if (!cplan_const_cmethod_unanswered(c, id, k, name, argc, in_proc)) return 0;
  emit_cls_value_nomethod(c, id, recv, self_cls, name, b);
  return 1;
}

/* Does the class k reach class value receiver recv at call id? */
static int class_value_reaches_ci(Compiler *c, int id, int recv, int k) {
  return id >= 0 ? poly_cls_value_reaches(c, id, k) : cls_value_reaches(c, recv, k);
}
/* A class value's own class method for the equality name: 1 when the class
   answers name itself, 2 when only `==` does and the call is `!=`. Static
   receivers resolve through their class; a value resolved at run time asks
   the classes it may hold. */
static int class_value_eq_own(Compiler *c, int id, int recv, const char *name, int neg) {
  int ci = class_recv_static_ci(c, recv);
  if (ci >= 0) {
    if (call_target(c, id, ci, name, CT_CMETHOD, NULL) >= 0) return 1;
    if (neg && call_target(c, id, ci, "==", CT_CMETHOD, NULL) >= 0) return 2;
    return 0;
  }
  if (!class_recv_is_dynamic(c, recv)) {
    const CallPlan pl = cplan_user(c, id);
    return pl.mi >= 0 && pl.via == UC_CMETH ? 1 : 0;
  }
  int n = 0;
  const PolyCand *cc = comp_cmethod_candidates(c, name, &n);
  for (int i = 0; i < n; i++)
    if (!is_builtin_reopen(c->classes[cc[i].cls].name) && class_value_reaches_ci(c, id, recv, cc[i].cls)) return 1;
  if (neg) {
    cc = comp_cmethod_candidates(c, "==", &n);
    for (int i = 0; i < n; i++)
      if (!is_builtin_reopen(c->classes[cc[i].cls].name) && class_value_reaches_ci(c, id, recv, cc[i].cls)) return 2;
  }
  return 0;
}
/* `cls != arg` through the class's own `==`, negated as BasicObject#!= does. */
static int emit_class_value_ne_by_eq(Compiler *c, int id, Buf *b, int ci, int mi) {
  if (mi < 0 || !c->scopes[mi].reachable) return 0;
  nd_callee(c, id, mi, ci, 0);
  if (g_plan_check) ucall_observe(c, id, mi, ci, 0);
  Buf cb; memset(&cb, 0, sizeof cb);
  emit_cmethod_arm_call(c, id, mi, ci, NULL, -1, &cb);
  const char *call = cb.p ? cb.p : "0";
  Scope *ms = &c->scopes[mi];
  TyKind mret = (TyKind)ms->ret;
  Repr wr = repr_of(c, id);
  if (wr.kind != RK_BOXED && wr.as_ty != TY_POLY && wr.as_ty != TY_BOOL) wr.kind = RK_BOXED;
  if (wr.kind == RK_BOXED) buf_puts(b, "sp_box_bool(");
  if (method_is_void(ms)) buf_printf(b, "((void)(%s), TRUE)", call);
  else if (mret == TY_BOOL) buf_printf(b, "(!%s)", call);
  else if (mret == TY_POLY) buf_printf(b, "(!sp_poly_truthy(%s))", call);
  else {
    int qt = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", qt);
    emit_boxed_ret_call(c, ms, call, b);
    buf_printf(b, "; !sp_poly_truthy(_t%d); })", qt);
  }
  if (wr.kind == RK_BOXED) buf_puts(b, ")");
  free(cb.p);
  return 1;
}
/* A class is one object per name. For a boxed operand, also recognize
   the nil class sentinel returned by BasicObject.superclass. */
static int emit_class_value_equality(Compiler *c, int id, Buf *b, const char *name, int recv, int arg, int t) {
  TyKind at = repr_as_ty(c, arg);
  int neg = is_neq_name(name);
  /* A compiler identity guard can acquire a typed operand when
     a method with a mixed receiver is specialized. */
  int identity = is_equal_name(name);
  if (identity) {
    if (at != TY_CLASS && at != TY_POLY && !cplan_builtin_call(c, id) && class_value_eq_own(c, id, recv, name, 0) == 1) return 0;
  }
  else {
    /* A class's own comparison takes precedence over Module's, for the
       class the receiver names now or the classes it may hold at run time.
       A class with none keeps Module's identity answer, as do the other
       classes of the program beside a class that defines one. */
    int own = class_value_eq_own(c, id, recv, name, neg);
    if (own == 1) return 0;
    if (own == 2) {
      int ci = class_recv_static_ci(c, recv);
      if (ci >= 0)
        return emit_class_value_ne_by_eq(c, id, b, ci, call_target(c, id, ci, "==", CT_CMETHOD, NULL));
      /* a class held at run time: the generated class eq hook answers its
         `==`, negated as BasicObject#!= does. */
      int cl = ++g_tmp, rv = ++g_tmp, res = ++g_tmp;
      buf_printf(b, "({ sp_Class _cl%d = ", cl); emit_expr(c, recv, b);
      buf_printf(b, "; sp_RbVal _t%d = sp_box_class(_cl%d); SP_GC_ROOT_RBVAL(_t%d); sp_RbVal _t%d = sp_poly_eq_value(_t%d, ",
                 rv, cl, rv, res, rv);
      emit_boxed(c, arg, b);
      buf_printf(b, ", 1); ");
      if (repr_of(c, id).kind == RK_BOXED) buf_printf(b, "_t%d; })", res);
      else buf_printf(b, "sp_poly_truthy(_t%d); })", res);
      return 1;
    }
  }
  buf_printf(b, "({ sp_Class _cl%d = ", t); emit_expr(c, recv, b);
  if (at == TY_CLASS) {
    buf_printf(b, "; sp_Class _cl%da = ", t); emit_expr(c, arg, b);
    buf_printf(b, "; %ssp_class_eq(_cl%d, _cl%da); })", neg ? "!" : "", t, t);
  }
  else {
    buf_printf(b, "; sp_RbVal _cl%dv = ", t); emit_boxed(c, arg, b);
    buf_printf(b, "; %s(_cl%dv.tag == SP_TAG_NIL ? _cl%d.cls_id == SP_CLASS_NIL_ID "
                  ": _cl%dv.tag == SP_TAG_CLASS && sp_class_eq(_cl%d, sp_unbox_class(_cl%dv))); })",
               neg ? "!" : "", t, t, t, t, t);
  }
  return 1;
}

/* `recv === arg` with the class carried as a value, held in _cl<clt>: a class with its own class method `===`
   answers with it, any other with Module#=== (sp_poly_is_a) */
/* Has some class of the program its own class method `===` (class_own_cmethod_eqq)? */
static int some_class_own_cmethod_eqq(Compiler *c, int row) {
  int host = row >= 0 ? ic_operand_host(c, row) : -1;
  for (int k = 0; k < c->nclasses; k++)
    if ((row < 0 || cls_value_reaches(c, row, k)) && class_own_cmethod_eqq(c, host, row, k) >= 0) return 1;
  return 0;
}

/* May the class value row hold class k? A constant names its one class (-1 for a builtin class the program does
   not reopen, which holds no class of the program). Another value holds what cls_value_reaches answers: that set
   also holds Class, Module and the other classes above every class, and the ancestors of each class. */
static int class_value_holds(Compiler *c, int row, int k) {
  if (row >= 0 && nt_is_const_ref_kind(nt_kind(c->nt, row))) {
    int ci = class_recv_static_ci(c, row);
    if (ci >= 0) return ci == k;
    /* (a builtin class's name holds no class of the program; another constant, one the program
       computes, may hold any of them) */
    const char *nm = nt_kind(c->nt, row) == NK_ConstantReadNode ? nt_str(c->nt, row, "name") : NULL;
    if (nm && (is_builtin_class_name(nm) || is_builtin_module_name(nm))) return 0;
  }
  return row < 0 || cls_value_reaches(c, row, k);
}
/* See codegen_internal.h. */
int class_value_may_own_eqq(Compiler *c, int row) {
  int host = row >= 0 ? ic_operand_host(c, row) : -1;
  for (int k = 0; k < c->nclasses; k++)
    if (class_value_holds(c, row, k) && class_own_cmethod_eqq(c, host, row, k) >= 0) return 1;
  return 0;
}
/* Has self.=== mi a second self.=== in its class (a version it replaces) or in a class above it? The dispatcher
   calls mi, the last one, and a call that runs before mi's def must reach the other one. */
static int cmethod_eqq_has_other(Compiler *c, int mi) {
  int n = 0, r = 0, *xs = comp_scopes_user_named(c, "===", &n), owner = c->scopes[mi].class_id;
  for (int i = 0; i < n && !r; i++) {
    const Scope *s = &c->scopes[xs[i]];
    /* (a copy the compiler made of mi for a subclass, or a clone, is the same def) */
    if (xs[i] == mi || !s->is_cmethod || s->def_node < 0 || s->class_id < 0 || s->is_cmethod_copy ||
        s->is_proc_form || s->def_node == c->scopes[mi].def_node) continue;
    r = s->class_id == owner ? s->replaced : is_descendant(c, owner, s->class_id);
  }
  free(xs);
  return r;
}
/* Does class k, or a class above it, define a self.=== of the program that calls super? class_any_cmethod_eqq
   answers none for it, and is_a? must not answer in its place. */
static int cmethod_eqq_super_on_chain(Compiler *c, int k) {
  int n = 0, r = 0, *xs = comp_scopes_user_named(c, "===", &n);
  for (int i = 0; i < n && !r; i++) {
    const Scope *s = &c->scopes[xs[i]];
    if (!s->is_cmethod || s->def_node < 0 || s->class_id < 0 || nt_int(c->nt, s->def_node, "node_bi", 0)) continue;
    r = (s->class_id == k || is_descendant(c, k, s->class_id)) && scope_calls_super(c, xs[i]);
  }
  free(xs);
  return r;
}
/* See codegen_internal.h. */
int class_value_eqq_uncalled(Compiler *c, int row, int call) {
  int host = row >= 0 ? ic_operand_host(c, row) : -1;
  for (int k = 0; k < c->nclasses; k++) {
    if (!class_value_holds(c, row, k)) continue;
    int mi = class_any_cmethod_eqq(c, host, row, k);
    if (mi < 0) {
      if (cmethod_eqq_super_on_chain(c, k)) return 1;
      continue;
    }
    if (class_own_cmethod_eqq(c, host, row, k) < 0) return 1;
    /* (the dispatcher calls mi, the last self.===: the call must meet mi for sure where it runs, not an earlier
       one, nor none yet) */
    if (call >= 0 && (cmethod_eqq_has_other(c, mi) || cplan_cmethod_met_def(c, call, k, "===") != c->scopes[mi].def_node))
      return 1;
  }
  return 0;
}

/* `<class value> === subject` where a class has its own class method `===`: a switch on the class value clv (the
   node recv) whose arm for each such class calls the method with sref (of type at, oref its sp_oint when it may
   be nil), into `_r<r>`, and dflt for the other classes. pre comes before the switch. row: the operand of the
   implied `===` row the call is (a `when` value), whose arms call the version the plan answers there, or -1 for
   the class's method. 0 (nothing written): no class's method takes the subject. */
static int emit_class_value_eqq_switch(Compiler *c, int recv, int row, const char *clv, const char *sref,
                                       const char *oref, TyKind at, int bx, const char *pre, int r, const char *dflt,
                                       Buf *b) {
  int sw = 0, host = row >= 0 ? ic_operand_host(c, row) : -1;
  for (int k = 0; k < c->nclasses; k++) {
    Buf t; memset(&t, 0, sizeof t);
    /* An unreachable arm must not demand a conversion of the subject. */
    if (!cls_value_reaches(c, recv, k)) continue;
    if (class_own_cmethod_eqq(c, host, row, k) >= 0 &&
        emit_class_cmethod_eqq(c, k, sref, oref, at, TY_UNKNOWN, row, bx, clv, &t) && t.p) {
      if (!sw) {
        buf_printf(b, "%s%s _r%d; switch (", pre, bx ? "sp_RbVal" : "sp_bool", r);
        emit_class_value_key(c, recv, clv, b); buf_puts(b, ") { ");
        sw = 1;
      }
      buf_printf(b, "case %d: _r%d = %s; break; ", k, r, t.p);
    }
    free(t.p);
  }
  if (sw) buf_printf(b, "default: _r%d = %s; } _r%d; ", r, dflt, r);
  return sw;
}

/* `when <class value>` (cond) against the subject subj of type pt (oint_subj its sp_oint when it may be nil),
   tested as `if` tests the answer of the class's own class method `===` where it has one, and by dflt_fn (the
   membership the when site tests, given the box) otherwise. 0 (nothing written): no class has such a method. */
int emit_when_class_value_eqq(Compiler *c, int cond, TyKind pt, const char *subj, const char *oint_subj, Buf *b) {
  if (!some_class_own_cmethod_eqq(c, cond)) return 0;
  int o = ++g_tmp, clt = ++g_tmp;
  char clv[24], bref[24], pre[48], dflt[96];
  snprintf(clv, sizeof clv, "_cl%d", clt);
  snprintf(bref, sizeof bref, "_t%d", o);
  buf_printf(b, "({ sp_Class %s = ", clv); emit_expr(c, cond, b);
  buf_printf(b, "; sp_RbVal %s = ", bref);
  if (oint_subj) buf_printf(b, "%s(%s)", oint_box(pt), oint_subj);
  else if (pt == TY_POLY) buf_puts(b, subj);
  else emit_boxed_text(c, pt, subj, b);
  snprintf(pre, sizeof pre, "; SP_GC_ROOT_RBVAL(%s); ", bref);
  snprintf(dflt, sizeof dflt, "sp_poly_is_a_dyn(%s, sp_box_class(%s), 0)", bref, clv);
  if (!emit_class_value_eqq_switch(c, cond, cond, clv, pt == TY_POLY ? bref : subj, oint_subj, pt, 0, pre, o, dflt, b))
    buf_printf(b, "; %s; ", dflt);
  buf_puts(b, "})");
  return 1;
}

static void emit_class_value_eqq(Compiler *c, int id, int recv, int arg, int clt, Buf *b) {
  int o = ++g_tmp;
  /* A class with its own class method `===` answers with it. The
     value is passed as is when the method's parameter has its type,
     boxed when the parameter is boxed. The answer is boxed when one of
     those methods answers more than true or false. (Module's own,
     which such a method's super is, asks none of them.) */
  TyKind at = repr_as_ty(c, arg);
  int own = !cplan_builtin_call(c, id) && some_class_own_cmethod_eqq(c, -1), bx = class_eqq_answers_value(c);
  int opt_arg = own && oint_kind(at) && repr_has_opt(c, arg);
  char oref[24];
  buf_printf(b, "({ sp_Class _cl%d = ", clt); emit_expr(c, recv, b);
  if (opt_arg) {
    snprintf(oref, sizeof oref, "_o%d", o);
    buf_printf(b, "; %s _o%d = ", oint_ctype(at), o); emit_oint_expr(c, arg, at, b);
    buf_printf(b, "; %s _a%d = _o%d.v; sp_RbVal _t%d = %s(_o%d)", c_type_name(at), o, o, o, oint_box(at), o);
  }
  else if (own && at != TY_POLY && at != TY_UNKNOWN && at != TY_NIL && !needs_root(at) && c_type_name(at)) {
    buf_printf(b, "; %s _a%d = ", c_type_name(at), o); emit_expr(c, arg, b);
    char aref[24]; snprintf(aref, sizeof aref, "_a%d", o);
    buf_printf(b, "; sp_RbVal _t%d = ", o); emit_boxed_text(c, at, aref, b);
  }
  else { at = TY_POLY; buf_printf(b, "; sp_RbVal _t%d = ", o); emit_boxed(c, arg, b); }
  char sref[24]; snprintf(sref, sizeof sref, at == TY_POLY ? "_t%d" : "_a%d", o);
  char clv[24]; snprintf(clv, sizeof clv, "_cl%d", clt);
  char pre[48], dflt[96];
  snprintf(pre, sizeof pre, "; SP_GC_ROOT_RBVAL(_t%d); ", o);
  /* (a class the switch leaves out, for its method takes another type, answers by the boxed dispatch) */
  if (own) snprintf(dflt, sizeof dflt, "sp_poly_case_eq%s(sp_box_class(_cl%d), _t%d)", bx ? "_val" : "", clt, o);
  else snprintf(dflt, sizeof dflt, bx ? "sp_box_bool(sp_poly_is_a(_t%d, _cl%d))" : "sp_poly_is_a(_t%d, _cl%d)", o, clt);
  if (!(own && emit_class_value_eqq_switch(c, recv, -1, clv, sref, opt_arg ? oref : NULL, at, bx, pre, o, dflt, b)))
    buf_printf(b, "; %s; ", dflt);
  buf_puts(b, "})");
}
/* The arm of class k, the value in _t<tk>, whose class method `name` call id may not reach, being private or protected
   (vis): CRuby's NoMethodError, with the receiver and the arguments (hoisted ahead of the switch) staged for it */
static void emit_cls_value_vis_raise(Compiler *c, int id, int k, const char *name, int vis, int tk, int argc, const int *argv, Buf *b) {
  int bad = nt_argv_has(c->nt, argv, argc, NT_ARG_BLOCK | NT_ARG_FORWARDING);
  /* (gathered too past one argument: each box has to be rooted before the next is made) */
  int gather = !bad && (argc > 1 || nt_argv_has(c->nt, argv, argc, NT_ARG_SPLAT | NT_ARG_KEYWORDS));
  const char *cn = class_ruby_name(c, k) ? class_ruby_name(c, k) : c->classes[k].name;
  /* (`o.public_method(:m).call`, made a public_send: the capture refuses it, by CRuby's NameError on the singleton
     class; desugar_method_call_runtime_name) */
  if (nt_int(c->nt, id, "public_method_call", 0) && nt_vis_enforce(c->nt, id)) {
    buf_printf(b, "sp_exc_stage_recv(sp_box_class((sp_Class){sp_sclass_id(%d)})); sp_exc_stage_name(", k);
    emit_str_literal(b, name);
    buf_printf(b, "); sp_raise_cls(\"NameError\", (&(\"\\xff\" \"method '%s' for class '#<Class:%s>' is %s\")[1])); break;",
               c_lit_text(name), cn ? cn : "?",
               vis == SP_VIS_PRIVATE ? "private" : "protected");
    return;
  }
  if (gather) {
    int ta = ++g_tmp;
    buf_puts(b, "{ ");
    emit_gather_call_args(c, argv, argc, ta, b);
    buf_printf(b, " sp_raise_cls(\"NoMethodError\", sp_stage_recv_args_msg((&(\"\\xff\" \"%s method '%s' called for %s %s\")[1]), sp_box_class(_t%d), _t%d->len, _t%d->data)); } break;",
               vis == SP_VIS_PRIVATE ? "private" : "protected", c_lit_text(name),
               comp_class_is_module(c, &c->classes[k]) ? "module" : "class", cn ? cn : "?", tk, ta, ta);
    return;
  }
  buf_printf(b, "sp_raise_cls(\"NoMethodError\", %s((&(\"\\xff\" \"%s method '%s' called for %s %s\")[1]), sp_box_class(_t%d)",
             !bad ? "sp_stage_recv_args_msg" : "sp_stage_recv_msg",
             vis == SP_VIS_PRIVATE ? "private" : "protected", c_lit_text(name),
             comp_class_is_module(c, &c->classes[k]) ? "module" : "class", cn ? cn : "?", tk);
  if (!bad) {
    buf_printf(b, ", %d, (sp_RbVal[]){", argc);
    if (argc) emit_boxed(c, argv[0], b);
    buf_puts(b, argc ? "}" : "sp_box_nil()}");
  }
  buf_puts(b, ")); break;");
}

int class_cmp_op_code(const char *op) {
  if (!op) return -1;
  if (op[0] == '<') return !op[1] ? 0 : op[1] == '=' ? (!op[2] ? 1 : op[2] == '>' && !op[3] ? 4 : -1) : -1;
  if (op[0] == '>') return !op[1] ? 2 : op[1] == '=' && !op[2] ? 3 : -1;
  return -1;
}

static void cls_update_uret(TyKind *uret, int *set, TyKind kr) {
  if (!*set) { *uret = kr; *set = 1; }
  else if (kr != *uret) *uret = TY_POLY;
}

static TyKind cls_slot_for_uret(Compiler *c, int id, TyKind uret, int force_poly) {
  TyKind slot = is_scalar_ret(uret) && !ty_is_unknown_or_void(uret)
                ? uret : (ty_is_object(uret) ? uret : TY_POLY);
  if (force_poly || repr_of(c, id).kind == RK_BOXED) slot = TY_POLY;
  return slot;
}

static void emit_cls_switch_slot_open(Compiler *c, int recv, int tk, int tr,
                                      TyKind slot, int slot_h, int onil, Buf *b) {
  char kv[24]; snprintf(kv, sizeof kv, "_t%d", tk);
  if (onil) buf_printf(b, "%s _t%d = %s; switch (", oint_ctype(slot), tr, oint_nil(slot));
  else {
    emit_repr_ctype(c, repr_rendered(c, slot, slot_h), b);
    buf_printf(b, " _t%d = %s; switch (", tr,
               slot == TY_POLY ? "sp_box_nil()" : slot_h ? "NULL" : default_value_from_compiler(c, slot));
  }
  emit_class_value_key(c, recv, kv, b); buf_puts(b, ") {");
}

static void emit_cls_switch_slot_close(Compiler *c, int id, int tr, int slot_h, Buf *b) {
  if (slot_h && !native_handle_wanted(c, id) && repr_as_ty(c, id) == TY_STRING && !repr_native_call_handle(c, id))
    buf_printf(b, " } sp_strbuf_read(_t%d); })", tr);
  else buf_printf(b, " } _t%d; })", tr);
}

/* `SomeClass.superclass` on a statically named class or module constant. */
static int emit_cls_const_superclass(Compiler *c, const NodeTable *nt, int recv, Buf *b) {
  if (nt_kind(nt, recv) != NK_ConstantReadNode || !nt_str(nt, recv, "name")) return 0;
  int ci = const_node_class_index(c, recv);
  if (ci < 0) return 0;
  /* superclass is Class's: a module raises NoMethodError (#10751) */
  if (comp_class_is_module(c, &c->classes[ci])) {
    const char *mn = class_ruby_name(c, ci); if (!mn) mn = c->classes[ci].name;
    buf_printf(b, "(sp_raise_cls(\"NoMethodError\", sp_stage_recv_msg(\"undefined method 'superclass' for module %s\", sp_box_class((sp_Class){%d}))), (sp_Class){0})", mn, ci);
    return 1;
  }
  int par = c->classes[ci].parent;
  if (par >= 0 && !comp_queue_wrapper(c, par)) { buf_printf(b, "((sp_Class){%d})", par); return 1; }
  int rbid = reopened_builtin_chain_id(c, ci);
  if (rbid) { emit_cv_canon(c, b, "sp_builtin_superclass(((sp_Class){%d}))", rbid); return 1; }
  if (class_is_exc_reopen(c, ci)) { buf_printf(b, "sp_class_superclass(((sp_Class){-1,\"%s\"}))", c->classes[ci].name); return 1; }
  int esup = nested_enumerator_class_super(c, ci);
  if (esup) { emit_cv_canon(c, b, "((sp_Class){%d})", esup); return 1; }
  const char *bpn = class_builtin_superclass_name(c, ci);
  if (bpn) emit_builtin_class_value(c, bpn, b);
  else buf_printf(b, "((sp_Class){%d})", class_builtin_superclass(c, par >= 0 ? par : ci));
  return 1;
}

/* Module#name / to_s / inspect on a TY_CLASS receiver unless shadowed by a user class method. */
static int emit_cls_value_name_reader(Compiler *c, int id, const NodeTable *nt, const char *name,
                                      int recv, int argc, const int *argv, int clt, Buf *b) {
  int cls_shadowed = 0;
  if (nt_type(nt, recv) && nt_is_const_ref_kind(nt_kind(nt, recv)) && key_name(c, recv)) {
    int sci = const_node_class_index(c, recv);
    if (sci >= 0 && cplan_has_method(c, id, sci, name, CT_CMETHOD)) cls_shadowed = 1;
  }
  int fnode = -1; TyKind fkind = TY_UNKNOWN;
  int cls_face = view_face_top(&fnode, &fkind) && fnode == recv && fkind == TY_CLASS;
  if (!cls_shadowed && !cls_face &&
      (argc == 0 || class_name_reader_argc_raises(c, id, name, argc, argv))) {
    int ncc = 0;
    if (class_recv_user_cmethod(c, id, recv, name) >= 0) cls_shadowed = 1;
    else if (class_recv_static_ci(c, recv) < 0 && builtin_cls_reopen_answers(c, id, recv, name)) cls_shadowed = 1;
    else if (class_recv_static_ci(c, recv) < 0 && class_recv_is_dynamic(c, recv)) {
      comp_cmethod_candidates(c, name, &ncc);
      if (ncc > 0) cls_shadowed = 1;
    }
  }
  if (cls_shadowed) return 0;
  if (argc > 0 && emit_class_name_reader_arity(c, id, name, recv, argc, argv, b)) return 1;
  if (sp_streq(name, "name")) {
    int acid = anon_struct_ci_for_value(c, recv);
    if (acid < 0) {
      int rcid = class_var_static_ci(c, recv);
      if (rcid >= 0 && rcid < c->nclasses && c->classes[rcid].is_anon_struct) acid = rcid;
    }
    if (acid >= 0) {
      buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b);
      buf_printf(b, "), %s)", cls_reader_nil_text(c, id));
      return 1;
    }
  }
  int hdl = cls_reader_handle_open(c, id, name, b);
  int boxed = cls_reader_box_open(c, id, name, hdl, b);
  buf_printf(b, "({ sp_Class _cl%d = ", clt); emit_expr(c, recv, b);
  buf_printf(b, "; %s(_cl%d); })", comp_class_reader_fn(c, name, 0), clt);
  if (hdl) buf_puts(b, "))");
  for (int q = 0; q < boxed; q++) buf_puts(b, ")");
  return 1;
}

/* `k.const_defined?(:NAME[, false])` on a TY_CLASS receiver.
   Returns 1 if emitted, -1 if emit_const_defined_call declined, 0 to continue. */
static int emit_cls_value_const_defined(Compiler *c, int id, const NodeTable *nt, const char *name,
                                        int recv, int argc, const int *argv, Buf *b) {
  if ((argc != 1 && argc != 2) || class_recv_user_cmethod(c, id, recv, name) >= 0) return 0;
  /* `k.const_defined?(:NAME, false)` on a class held in a value */
  if (argc == 2) {
    /* self in a class method or a class body: any inherit flag, read before the lookup it picks. Not a builtin's
       self, whose own constants the program's classes do not list */
    int self = nt_kind(nt, recv) == NK_SelfNode;
    NodeKind fk = nt_kind(nt, argv[1]);
    if ((!self && (fk != NK_FalseNode || nt_kind(nt, argv[0]) != NK_SymbolNode ||
                   view_class_is(c, recv, ELAB_GAIN_CONSTS) >= 0)) ||
        nt_is_const_ref_kind(nt_kind(nt, recv))) return 0;
    const char *own0 = self ? vis_arg_name(nt, argv[0]) : nt_str(nt, argv[0], "value");
    if (self && own0 && const_name_is_wrong(own0) && const_flag_literal(fk))
      return emit_cls_value_const_defined(c, id, nt, name, recv, 1, argv, b);
    if (!own0 || const_name_is_wrong(own0) || strstr(own0, "::")) return 0;
    if (self) {
      int sk = const_get_recv_class(c, id, recv);
      if (sk < 0) sk = class_body_self_ci(c, recv);
      if (sk < 0 || sk >= c->nclasses || c->classes[sk].is_builtin_const) return 0;
      if (fk == NK_TrueNode) return emit_cls_value_const_defined(c, id, nt, name, recv, 1, argv, b);
      if (!const_flag_literal(fk)) {
        Buf up = {0};
        int r = emit_cls_value_const_defined(c, id, nt, name, recv, 1, argv, &up);
        if (r != 1) { free(up.p); return r; }
        buf_puts(b, "(("); emit_cond(c, argv[1], b); buf_printf(b, ") ? %s : ", up.p);
        free(up.p);
      }
    }
    int tc = ++g_tmp, obj = comp_core_class(c, CORE_OBJECT);
    char tcn[24], key[64]; snprintf(tcn, sizeof tcn, "_t%d", tc);
    class_value_key(c, -1, tcn, key, sizeof key);
    buf_printf(b, "({ sp_Class _t%d = ", tc); emit_expr(c, recv, b);
    buf_puts(b, "; (0");
    for (int k = 0; k < c->nclasses; k++) {
      if (k == obj || !const_defined_own(c, k, own0)) continue;
      ConstDefinedPresence cdp = const_defined_presence(c, k, own0, 1);
      if (cdp_has_check(&cdp)) { buf_printf(b, " || (%s == %d && ", key, k); emit_cdp_test(c, &cdp, b); buf_puts(b, ")"); }
      else buf_printf(b, " || %s == %d", key, k);
      const_defined_presence_free(&cdp);
    }
    if (const_defined_own(c, CG_OBJECT, own0))
      buf_printf(b, " || %s == %d", key, builtin_class_id("Object"));
    buf_puts(b, "); })");
    if (self && !const_flag_literal(fk)) buf_puts(b, ")");
    return 1;
  }
  NodeKind a0k = nt_kind(nt, argv[0]);
  const char *cn0 = a0k == NK_SymbolNode ? nt_str(nt, argv[0], "value")
                  : a0k == NK_StringNode ? nt_str(nt, argv[0], "unescaped") : NULL;
  if (!cn0) cn0 = vis_arg_name(nt, argv[0]);
  if (!cn0) return 0;
  const NodeKind rk0 = nt_kind(nt, recv);
  if (rk0 == NK_ConstantReadNode && nt_name_is(nt, recv, SYM_SOCKET) && sp_feature_required("socket"))
    return emit_const_defined_call(c, id, b, recv, argc, argv) ? 1 : -1;
  if (const_name_is_wrong(cn0)) {
    buf_printf(b, "(sp_exc_stage_recv("); emit_boxed(c, recv, b);
    buf_puts(b, "), ");
    emit_const_wrong_name_stage(c, argv[0], cn0, 0, b);
    buf_printf(b, ", sp_raise_cls(\"NameError\", sp_sprintf(\"wrong constant name %%s\", ");
    emit_str_literal(b, cn0);
    buf_printf(b, ")), 0)");
    return 1;
  }
  if (emit_io_const_defined(c, recv, argc, argv, cn0, b)) return 1;
  int vci = view_class_is(c, recv, ELAB_GAIN_CONSTS);
  int lit0 = vci >= 0 || nt_is_const_ref_kind(rk0);
  int rk0c = lit0 ? (vci >= 0 ? vci : const_get_recv_class(c, id, recv)) : CG_NONE;
  int yes = lit0 ? const_defined_from(c, rk0c, cn0) &&
                   !(vci < 0 && const_defined_basic_object_misses(c, recv, cn0))
                 : const_defined_known(c, CG_NONE, cn0);
  int mm0 = lit0 && !yes && rk0c >= 0 && rk0c < c->nclasses && !strstr(cn0, "::") ? class_const_by_may_mixin(c, rk0c, cn0) : -1;
  if (mm0 >= 0) {
    buf_printf(b, "((void)("); emit_expr_for_effect(c, recv, b);
    buf_printf(b, "), sp_class_le((sp_Class){%d}, (sp_Class){%d}))", rk0c, mm0);
    return 1;
  }
  if (!lit0 && !yes) yes = const_defined_any_class(c, cn0);
  if (!lit0 && yes && !strstr(cn0, "::") && const_defined_top_level(c, cn0)) {
    if (emit_class_value_const_defined_top(c, recv, cn0, b)) return 1;
  }
  if (!lit0 && yes && !strstr(cn0, "::") && !const_defined_top_level(c, cn0)) {
    int tc = ++g_tmp;
    buf_printf(b, "({ sp_Class _t%d = ", tc); emit_expr(c, recv, b);
    buf_printf(b, "; (0");
    char owner[24]; snprintf(owner, sizeof owner, "_t%d", tc);
    Buf builtin = {0};
    if (emit_runtime_builtin_const(c, owner, cn0, &builtin)) buf_printf(b, " || %s", builtin.p);
    free(builtin.p);
    int tail[2] = { CG_TAIL_UNASKED, CG_TAIL_UNASKED };
    for (int k = 0; k < c->nclasses; k++) {
      if (!const_seen_by_class_tail(c, k, cn0, tail)) continue;
      ConstDefinedPresence cdp = const_defined_presence(c, k, cn0, 0);
      char tcn[24], key[64]; snprintf(tcn, sizeof tcn, "_t%d", tc);
      class_value_key(c, -1, tcn, key, sizeof key);
      if (cdp_has_check(&cdp)) { buf_printf(b, " || (%s == %d && ", key, k); emit_cdp_test(c, &cdp, b); buf_puts(b, ")"); }
      else buf_printf(b, " || %s == %d", key, k);
      const_defined_presence_free(&cdp);
    }
    buf_puts(b, "); })");
    return 1;
  }
  if (!lit0 && !yes) {
    Buf builtin = {0};
    if (emit_runtime_builtin_const(c, "_owner", cn0, &builtin)) {
      buf_puts(b, "({ sp_Class _owner = "); emit_expr(c, recv, b);
      buf_printf(b, "; %s; })", builtin.p);
      free(builtin.p);
      return 1;
    }
  }
  char bt[160];
  const char *bcd = !yes && vci < 0 && lit0 ? builtin_const_defined_text(c, recv, rk0c, cn0, 0, bt, sizeof bt) : NULL;
  buf_printf(b, "((void)("); emit_expr_for_effect(c, recv, b);
  Buf qb = {0};
  if (lit0 && strstr(cn0, "::") && rk0c != CG_NONE && !(vci < 0 && const_defined_basic_object_misses(c, recv, cn0)) &&
      emit_const_defined_qual_path(c, vci < 0 ? const_defined_path_start(c, recv, rk0c, cn0, 0) : rk0c, cn0, 0, 1, 0, &qb)) {
    buf_printf(b, "), %s)", qb.p);
    free(qb.p);
    return 1;
  }
  free(qb.p);
  ConstDefinedPresence cdp = yes ? const_defined_presence(c, rk0c, cn0, 0) : (ConstDefinedPresence){0};
  if (yes && cdp_has_check(&cdp)) { buf_puts(b, "), "); emit_cdp_test(c, &cdp, b); buf_puts(b, ")"); }
  else if (bcd) buf_printf(b, "), %s)", bcd);
  else buf_printf(b, "), %d)", yes);
  const_defined_presence_free(&cdp);
  return 1;
}

/* Module#constants on a TY_CLASS receiver (#2674). */
static int emit_cls_value_constants_call(Compiler *c, int id, const NodeTable *nt, const char *name,
                                         int recv, int argc, const int *argv, Buf *b) {
  if (argc > 1 || class_recv_user_cmethod(c, id, recv, name) >= 0) return 0;
  const char *rcn = nt_type(nt, recv) && nt_is_const_ref_kind(nt_kind(nt, recv)) ? key_name(c, recv) : NULL;
  int rci = rcn ? const_node_class_index(c, recv) : -1;
  int self_ci = -1;
  if (!rcn && nt_kind(nt, recv) == NK_SelfNode && id < c->node_cap) {
    Scope *s = comp_scope_of(c, id);
    if (s && s->name && s->is_cmethod && s->class_id >= 0) self_ci = s->class_id;
    else if (!s || !s->name) rci = c->node_cbody[id];
  }
  int any_ci = !rcn && rci < 0 && self_ci < 0 && nt_kind(nt, recv) != NK_SelfNode;
  int inherit = 1;
  if (argc == 1) {
    NodeKind ak = nt_kind(nt, argv[0]);
    if (ak == NK_FalseNode) inherit = 0;
    else if (ak != NK_TrueNode) rci = self_ci = any_ci = -1;
  }
  const char *rqn = rci >= 0 ? class_ruby_name(c, rci) : NULL;
  if (rcn && sp_streq(rcn, "Errno") && self_ci < 0 &&
      (rci < 0 || (rqn && sp_streq(rqn, "Errno"))) &&
      (argc == 0 || nt_kind(nt, argv[0]) == NK_TrueNode || nt_kind(nt, argv[0]) == NK_FalseNode)) {
    if (rci < 0) { buf_puts(b, "sp_errno_constants()"); return 1; }
    int ta = ++g_tmp;
    buf_puts(b, "({ "); emit_root_ptr(b, "sp_PolyArray", ta, "sp_errno_constants()", "");
    emit_class_constants_push_from(c, rci, inherit, ta, 1, b);
    buf_printf(b, " _t%d; })", ta);
    return 1;
  }
  if (rcn && sp_streq(rcn, "Process") && (rci < 0 || (rqn && sp_streq(rqn, "Process"))) &&
      (argc == 0 || nt_kind(nt, argv[0]) == NK_TrueNode || nt_kind(nt, argv[0]) == NK_FalseNode)) {
    int ta = ++g_tmp;
    const char *fn = pd_helper(c, "process_constants", process_constants_make, &recv);
    char init[128]; snprintf(init, sizeof init, "sp_pd_%s()", fn);
    buf_puts(b, "({ "); emit_root_ptr(b, "sp_PolyArray", ta, init, "");
    if (rci >= 0) emit_class_constants_push(c, rci, inherit, ta, b);
    if (g_cgp.uses_rtconst) {
      Buf cv = expr_buf(c, recv);
      emit_rtconst_list(c, ta, cv.p, inherit, b);
      free(cv.p);
    }
    buf_printf(b, rci >= 0 ? " sp_PolyArray_uniq(_t%d); })" : " _t%d; })", ta);
    return 1;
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
    buf_puts(b, "({ "); emit_root_new(b, "sp_PolyArray", ta, "");
    Buf lk = {0, 0, 0};
    if (self_ci >= 0) {
      Buf rv = expr_buf(c, recv), rp; memset(&rp, 0, sizeof rp);
      buf_printf(&lk, "(%s)", rv.p ? rv.p : "");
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
      buf_puts(b, " break; }");
    }
    else {
      emit_class_constants_push(c, rci, inherit, ta, b);
      buf_printf(&lk, "((sp_Class){%d})", rci);
    }
    emit_rtconst_list(c, ta, lk.p, inherit, b);
    free(lk.p);
    buf_printf(b, " _t%d; })", ta);
    return 1;
  }
  return 0;
}

/* `Klass === obj` / `cls_val === obj` on a TY_CLASS receiver. */
static int emit_cls_value_case_eq_arm(Compiler *c, int id, const NodeTable *nt,
                                      int recv, int arg, int clt, Buf *b) {
  NodeKind rvt2_k = nt_kind(nt, recv);
  const char *rcn2 = nt_is_const_ref_kind(rvt2_k) ? key_name(c, recv) : NULL;
  int rci2 = rcn2 ? const_node_class_index(c, recv) : -1;
  if (rci2 >= 0) rcn2 = c->classes[rci2].name;
  else if (rcn2) {
    const char *bn2 = const_node_builtin_name(c, recv);
    if (bn2) rcn2 = bn2;
  }
  if (rcn2 && rci2 < 0 && rvt2_k == NK_ConstantPathNode) {
    const char *qn2 = const_path_builtin_name(c, recv);
    if (qn2 && !is_builtin_exception_name(qn2) && !is_file_constants_name(qn2) &&
        (builtin_class_id(qn2) == 0 || sp_streq(qn2, "Process::Status"))) rcn2 = NULL;
  }
  int eqmi = -1;
  if (rcn2) {
    const CallPlan eqp = cplan_user(c, id);
    if (eqp.via == UC_CMETH) eqmi = eqp.mi;
  }
  if (eqmi >= 0) return 0;
  if (rcn2 && (rci2 >= 0 || is_boolean_class_name(rcn2) || is_object_root(rcn2) ||
               sp_streq(rcn2, "Class") || sp_streq(rcn2, "Module") || is_file_constants_name(rcn2))) {
    int o = ++g_tmp;
    if (is_builtin_reopen(rcn2)) {
      char tv[24]; snprintf(tv, sizeof tv, "_t%d", o);
      Buf tb = {0, 0, 0};
      if (emit_poly_isa_test(c, rcn2, rci2, tv, 0, &tb) && tb.p) {
        int pre = emit_const_read_prefix(c, recv, b);
        buf_printf(b, "({ sp_RbVal _t%d = ", o); emit_boxed(c, arg, b);
        buf_printf(b, "; (sp_bool)(%s); })", tb.p);
        if (pre) buf_puts(b, ")");
        free(tb.p);
        return 1;
      }
      free(tb.p);
    }
    buf_printf(b, "({ sp_Class _cl%d = ", clt); emit_expr(c, recv, b);
    buf_printf(b, "; sp_RbVal _t%d = ", o); emit_boxed(c, arg, b);
    buf_printf(b, "; sp_poly_is_a(_t%d, _cl%d); })", o, clt);
    return 1;
  }
  if (!rcn2) {
    emit_class_value_eqq(c, id, recv, arg, clt, b);
    return 1;
  }
  return 0;
}

/* `klass.is_a?` / `kind_of?` / `instance_of?` on a TY_CLASS receiver. */
static int emit_cls_value_kind_query(Compiler *c, const NodeTable *nt, const char *name,
                                     int recv, int arg, int clt, Buf *b) {
  int exact = is_instance_of_query(name);
  NodeKind ak2 = nt_kind(nt, arg);
  int aci2 = nt_is_const_ref_kind(ak2) ? const_node_class_index(c, arg) : -1;
  const char *bcn2 = nt_is_const_ref_kind(ak2) ? const_node_builtin_name(c, arg) : NULL;
  const char *cn2 = ak2 == NK_ConstantReadNode ? nt_str(nt, arg, "name")
                  : (ak2 == NK_ConstantPathNode && nt_ref(nt, arg, "parent") < 0)
                    ? nt_str(nt, arg, "name") : NULL;
  if (!nt_is_const_ref_kind(ak2)) {   /* (a class the run gives: the boxed query, which refuses a value that is none) */
    if (nt_is_nonpos_arg_kind(ak2)) return 0;
    buf_printf(b, "({ sp_Class _cl%d = ", clt); emit_expr(c, recv, b);
    buf_printf(b, "; sp_RbVal _ck%d = ", clt); emit_boxed(c, arg, b);
    buf_printf(b, "; %s(sp_class_nil_p(_cl%d) ? sp_box_nil() : sp_box_class(_cl%d), sp_isa_class_arg(_ck%d)); })",
               exact ? "sp_poly_instance_of" : "sp_poly_is_a", clt, clt, clt);
    return 1;
  }
  if (!bcn2 && aci2 < 0 && !cn2) return 0;
  if (!bcn2 && aci2 < 0) bcn2 = cn2;
  buf_printf(b, "({ sp_Class _cl%d = ", clt); emit_expr(c, recv, b); buf_puts(b, "; ");
  if (bcn2 && sp_streq(bcn2, "Module")) {
    if (exact) buf_printf(b, "!sp_class_nil_p(_cl%d) && sp_class_is_module_val(_cl%d); })", clt, clt);
    else buf_printf(b, "!sp_class_nil_p(_cl%d); })", clt);
  }
  else if (bcn2 && sp_streq(bcn2, "Class")) {
    buf_printf(b, "!sp_class_nil_p(_cl%d) && !sp_class_is_module_val(_cl%d); })", clt, clt);
  }
  else if (bcn2 && sp_streq(bcn2, "NilClass")) {
    buf_printf(b, "sp_class_nil_p(_cl%d); })", clt);
  }
  else if (bcn2 && (is_object_base_name(bcn2) || sp_streq(bcn2, "Kernel"))) {
    buf_printf(b, exact ? "(void)_cl%d, 0; })" : "(void)_cl%d, 1; })", clt);
  }
  else {
    int mcid = aci2, any = 0;
    buf_puts(b, "(");
    int is_cmp = bcn2 && sp_streq(bcn2, "Comparable");
    if ((is_cmp || (bcn2 && sp_streq(bcn2, "Enumerable"))) && !exact)
      for (int k = 0; k < c->nclasses; k++)
        if (is_cmp ? comp_class_singleton_has_comparable(c, k) : comp_class_singleton_has_enumerable(c, k)) {
          char cln[24], key[64]; snprintf(cln, sizeof cln, "_cl%d", clt);
          buf_printf(b, "%s(%s == %d)", any ? " || " : "", class_value_key(c, -1, cln, key, sizeof key), k);
          any = 1;
        }
    if (mcid >= 0 && comp_class_is_module(c, &c->classes[mcid]) && !exact)
      for (int k = 0; k < c->nclasses; k++)
        if (cplan_class_singleton_has_module(c, k, mcid)) {
          char cln[24], key[64]; snprintf(cln, sizeof cln, "_cl%d", clt);
          buf_printf(b, "%s(%s == %d", any ? " || " : "", class_value_key(c, -1, cln, key, sizeof key), k);
          emit_extend_guard_cond(c, k, mcid, b);
          buf_puts(b, ")");
          any = 1;
        }
    if (!any) buf_printf(b, "(void)_cl%d, 0", clt);
    buf_puts(b, "); })");
  }
  return 1;
}

/* `default:` arm for `respond_to?` inside the dynamic class-value cmethod switch. */
static void emit_cls_value_cmethod_default_respond_to(Compiler *c, int id, const NodeTable *nt,
                                                      int recv, int argc, const int *argv,
                                                      int tk, int tr, TyKind slot, Buf *b) {
  int sv_vr = view_bind_temp(recv, tk);
  NodeKind ak9 = nt_kind(nt, argv[0]);
  const char *qm9 = ak9 == NK_SymbolNode ? nt_str(nt, argv[0], "value")
                  : ak9 == NK_StringNode ? (nt_str(nt, argv[0], "content") ? nt_str(nt, argv[0], "content") : nt_str(nt, argv[0], "unescaped"))
                  : NULL;
  buf_printf(b, " default: _t%d = ", tr);
  if (qm9) {
    NodeKind iak9 = argc >= 2 ? nt_kind(nt, argv[1]) : NK_FalseNode;
    int dyn_ia9 = argc >= 2 && iak9 != NK_TrueNode && iak9 != NK_FalseNode && iak9 != NK_NilNode;
    int tv9 = ++g_tmp;
    if (slot == TY_POLY) buf_puts(b, "sp_box_bool(");
    if (dyn_ia9) {
      CplanPresList cvl_pub9, cvl_all9;
      int cls_pub9 = cplan_class_value_presence_mask(c, id, qm9, 1, &cvl_pub9);
      int cls_all9 = cplan_class_value_presence_mask(c, id, qm9, 7, &cvl_all9);
      buf_printf(b, "({ sp_RbVal _t%d = sp_box_class(_t%d); sp_bool _ia%d = sp_poly_truthy(", tv9, tk, tv9);
      emit_boxed(c, argv[1], b);
      buf_printf(b, "); _ia%d ? (sp_poly_responds_builtin(_t%d, \"", tv9, tv9);
      emit_c_escaped(b, qm9);
      buf_puts(b, "\")");
      if (cls_all9) { class_value_responds(c, &cvl_all9, tv9, b); cplan_presence_list_free(&cvl_all9); }
      buf_printf(b, ") : (sp_poly_responds_builtin(_t%d, \"", tv9);
      emit_c_escaped(b, qm9);
      buf_puts(b, "\")");
      if (cls_pub9) { class_value_responds(c, &cvl_pub9, tv9, b); cplan_presence_list_free(&cvl_pub9); }
      buf_puts(b, "); })");
    }
    else {
      CplanPresList cvl9;
      int cv9 = -1, cls_arm9 = class_value_arms(c, id, qm9, &cvl9, &cv9);
      buf_printf(b, "({ sp_RbVal _t%d = sp_box_class(_t%d); sp_poly_responds_builtin(_t%d, \"", tv9, tk, tv9);
      emit_c_escaped(b, qm9);
      buf_puts(b, "\")");
      if (cls_arm9) { class_value_responds(c, &cvl9, tv9, b); cplan_presence_list_free(&cvl9); }
      buf_puts(b, "; })");
    }
    if (slot == TY_POLY) buf_puts(b, ")");
  }
  else {
    int rbox = repr_of(c, id).kind == RK_BOXED;
    if (slot == TY_POLY && !rbox) buf_puts(b, "sp_box_bool(");
    else if (slot == TY_BOOL && rbox) buf_puts(b, "sp_poly_truthy(");
    emit_respond_to_runtime_name(c, id, b, recv, argc, argv, NULL);
    if ((slot == TY_POLY && !rbox) || (slot == TY_BOOL && rbox)) buf_puts(b, ")");
  }
  buf_puts(b, "; break;");
  view_unbind(sv_vr);
}

/* The default of a class-value switch for `==`/`!=`: the generated class
   equality hook answers a class's own `==` for any argument (its truthiness
   is negated for `!=`, as BasicObject#!= does); every class without one
   compares by identity (Module#== / BasicObject#!=). */
static void emit_cls_value_eq_default(Compiler *c, int id, Buf *b, const char *name,
                                      int recv, int arg, int tk9, int tr9, TyKind slot9) {
  int neg = is_neq_name(name);
  int cl = ++g_tmp, rv = ++g_tmp, av = ++g_tmp;
  buf_printf(b, "({ sp_Class _cl%d = _t%d; sp_RbVal _t%d = sp_box_class(_cl%d); SP_GC_ROOT_RBVAL(_t%d); sp_RbVal _t%d = ",
             cl, tk9, rv, cl, rv, av);
  emit_boxed(c, arg, b);
  buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ", av);
  if (slot9 == TY_POLY || repr_of(c, id).kind == RK_BOXED)
    buf_printf(b, "_t%d = sp_box_bool(%ssp_poly_eq(_t%d, _t%d)); })", tr9, neg ? "!" : "", rv, av);
  else
    buf_printf(b, "_t%d = %ssp_poly_eq(_t%d, _t%d); })", tr9, neg ? "!" : "", rv, av);
}

/* Dynamic class-value cmethod switch (`model.table_name` where model is a TY_CLASS variable/param, #2445). */
static int emit_cls_value_cmethod_switch(Compiler *c, int id, const NodeTable *nt, const char *name,
                                         int recv, int argc, const int *argv, int *ncand_out, Buf *b) {
  /* `new` on a boxed or anon-Struct class value goes to the constructor dispatches below. */
  if (is_new_name(name) && (repr_of(c, id).kind == RK_BOXED || anon_struct_recv_ci(c, recv) >= 0)) return 0;
  /* ...and an `allocate` of the method's own class to that class's. */
  if (cplan_builds_own_class(c, id)) return 0;
  /* (the builtin's own arm: the program's class methods have theirs) */
  if (g_arm.builtin_arm && cplan_class_value_falls_back(c, id, name)) return 0;
  TyKind uret9 = TY_UNKNOWN, wret9 = TY_UNKNOWN;
  int ncand9 = 0, uret_set9 = 0, nwrong9 = 0, splat9 = nt_argv_splat_count(nt, argv, argc);
  for (int k = 0; k < c->nclasses; k++) {
    if (!comp_cv_arm_class(c, k) || cplan_cls_own_sg_answers(c, id, k, name, argc)) continue;
    int kmi = call_target(c, id, k, name, CT_CMETHOD, NULL);
    if (kmi < 0) continue;
    TyKind kr = (TyKind)c->scopes[kmi].ret;
    if (!cplan_cls_arm_takes(c, id, kmi, argc, splat9)) {
      wret9 = nwrong9++ == 0 || kr == wret9 ? kr : TY_POLY;
      continue;
    }
    ncand9++;
    cls_update_uret(&uret9, &uret_set9, kr);
  }
  *ncand_out = ncand9;
  /* (a public_method capture made a public_send: no arms name the method here, and a class's own public_send is not
     what the capture reaches) */
  if ((ncand9 || nwrong9) && nt_int(nt, id, "public_method_call", 0) && is_public_send(name))
    unsupported_feature(c, id, "a public_method name only the run knows, called on a class value in a program where a class "
                               "defines its own self.public_send");
  int eqsw9 = argc == 1 && is_eq_or_ne(name) &&
              !nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_BLOCK | NT_ARG_KEYWORDS) &&
              (repr_as_ty(c, id) == TY_BOOL || repr_of(c, id).kind == RK_BOXED || repr_as_ty(c, id) == TY_POLY);
  if (ncand9 == 0 && core_method_vis("Class", name, 1, NULL) == 1) nwrong9 = 0;
  if (!eqsw9 && ncand9 == 0 && nwrong9 == 0 && cplan_cls_value_unanswered(c, id, name)) {
    emit_cls_value_nomethod(c, id, recv, NULL, name, b);
    return 1;
  }
  if (eqsw9 && !uret_set9 && ncand9 == 0) {
    uret9 = repr_as_ty(c, id) == TY_POLY ? TY_POLY : TY_BOOL;
    uret_set9 = 1;
  }
  if (ncand9 == 0 && nwrong9 > 0) { uret9 = wret9; uret_set9 = 1; }
  CplanClsFallback fallback = {0};
  if (ncand9 > 0 || nwrong9 > 0) {
    fallback = cplan_cls_value_fallback(c, id, name, argc, splat9);
    if (fallback.kind == CF_CALL)
      cls_update_uret(&uret9, &uret_set9, (TyKind)c->scopes[fallback.mi].ret);
    if (argc == 0 && nt_ref(nt, id, "block") < 0 && g_cgp.gen_cls_answers && is_record_block_self_cmethod(name))
      cls_update_uret(&uret9, &uret_set9, name[0] == 'm' ? TY_POLY_ARRAY : TY_POLY);
    if ((!splat9 && nt_ref(nt, id, "block") < 0 && is_respond_to_name(name) && argc >= 1 && argc <= 2) ||
        cplan_asks_respond_to_missing(c, id))
      cls_update_uret(&uret9, &uret_set9, TY_BOOL);
  }
  int *arm_k9 = NULL, *arm_mi9 = NULL;
  unsigned low9 = 0;
  int narm9 = ncand9 > 0 || nwrong9 > 0 ? cplan_cls_value_arms(c, id, name, argc, &arm_k9, &arm_mi9, &low9) : 0;
  int kept9 = 0;
  for (int i = 0; i < narm9; i++) {
    if (c->scopes[arm_mi9[i]].entry != ENTRY_NONE && !comp_scope_may_run(c, arm_mi9[i]) &&
        cplan_cls_arm_takes(c, id, arm_mi9[i], argc, splat9)) continue;
    arm_k9[kept9] = arm_k9[i];
    arm_mi9[kept9++] = arm_mi9[i];
  }
  narm9 = kept9;
  if (ncand9 > 0 || nwrong9 > 0 || eqsw9) {
    if (eqsw9 && (narm9 == 0 || nt_ref(nt, id, "block") < 0)) low9 |= CLS_LOWER_SWITCH;
    int simple9 = (low9 & CLS_LOWER_SWITCH) != 0;
    if (repr_of(c, id).kind == RK_BOXED && g_argov.n < MAX_ARG_OVERRIDE && (low9 & CLS_LOWER_PROC)) {
      int tsd = ++g_tmp;
      tsd = hold_operand_pre(c, recv, TY_POLY, 1, tsd, 1);
      ViewMark vm = view_bind_typed_temp(c, recv, tsd, TY_POLY);
      int svcv = g_cg.arm.cls_value_recv; g_cg.arm.cls_value_recv = recv;
      int done9 = emit_unresolved_call(c, id, b);
      g_cg.arm.cls_value_recv = svcv;
      view_unwind(vm);
      if (done9) { free(arm_k9); free(arm_mi9); return 1; }
    }
    if (simple9) {
      int sg9 = emit_cls_value_sg_arms(c, id, name, argc, argv, 0, 0, NULL);
      TyKind slot9 = cls_slot_for_uret(c, id, uret9, sg9);
      int slot9_h = repr_storage_is_handle(slot9);
      int tk9 = ++g_tmp, tr9 = ++g_tmp, argsN9 = nt_ref(nt, id, "arguments");
      buf_puts(b, "({ ");
      Buf hp9; memset(&hp9, 0, sizeof hp9);
      Buf *sv_pre9 = g_pre; g_pre = &hp9;
      Buf rb9; memset(&rb9, 0, sizeof rb9);
      emit_expr(c, recv, &rb9);
      buf_printf(g_pre, "sp_Class _t%d = %s; ", tk9, rb9.p ? rb9.p : "");
      free(rb9.p);
      TyKind argt9[4] = { TY_UNKNOWN, TY_UNKNOWN, TY_UNKNOWN, TY_UNKNOWN };
      for (int i = 0; i < argc && i < 4; i++) argt9[i] = repr_as_ty(c, argv[i]);
      ViewMark args_mark = hoist_dispatch_args(c, argsN9, 0);
      g_pre = sv_pre9;
      buf_drain_to(&hp9, b);
      int onil9 = oint_kind(slot9) && repr_opt_producer(c, id);
      emit_cls_switch_slot_open(c, recv, tk9, tr9, slot9, slot9_h, onil9, b);
      char rcls9[24];
      Buf rraise9 = {0};
      snprintf(rcls9, sizeof rcls9, "_t%d", tk9);
      const char *wn9 = cls_value_raise_name(nt, id, name);
      Buf wl9 = {0};
      int wf9 = cls_value_raise_mm(nt, id, name);
      if (wn9 != name && argc > wf9 && !nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_BLOCK | NT_ARG_KEYWORDS)) {
        buf_printf(&wl9, "%d, (sp_RbVal[]){", argc - wf9);
        for (int i = wf9; i < argc; i++) { if (i > wf9) buf_puts(&wl9, ", "); emit_boxed(c, argv[i], &wl9); }
        buf_puts(&wl9, "}");
      }
      if (!strncmp(name, "__spinel_cdn_", 13)) buf_puts(&rraise9, "(void)0");
      else if (!strncmp(name, "__spinel_cgn_", 13))
        buf_printf(&rraise9, "(sp_exc_stage_recv(sp_box_class(_t%d)), sp_raise_cls(\"NameError\", sp_sprintf(\"uninitialized constant %%s::%s\", sp_class_to_s(_t%d))))", tk9, c_fmt_text(name + 13), tk9);
      else if (wl9.p)
        buf_printf(&rraise9, "sp_raise_nomethod(sp_nomethod_msg_args(\"%s\", sp_box_class(_t%d), %s))", c_lit_text(wn9), tk9, wl9.p);
      else
        buf_printf(&rraise9, "sp_raise_nomethod(sp_sprintf(\"undefined method '%s' for %%s\", sp_nomethod_recv_desc(sp_box_class(_t%d))))", c_fmt_text(wn9), tk9);
      free(wl9.p);
      int rdef9 = 0;
      ClassValueVis vis9;
      cplan_class_value_vis(c, id, name, &vis9);
      for (int ai9 = 0; ai9 < narm9; ai9++) {
        int k = arm_k9[ai9], kmi = arm_mi9[ai9];
        if (!c->scopes[kmi].reachable) continue;
        if (comp_name_is_shadow_copy(c, c->scopes[kmi].name, SHADOW_INC) && !comp_scope_may_run(c, kmi)) continue;
        int rarm9 = emit_reopen_arm_test(c, kmi, name, rcls9, rraise9.p, b);
        if (!rarm9) buf_printf(b, " case %d: ", k);
        rdef9 |= rarm9 == 1;
        /* a private or protected class method the call may not reach from here raises, as the boxed value's arm
           does; one whose visibility a run of the call may find open keeps its call (cplan_class_value_closed) */
        int closed9 = rarm9 ? SP_VIS_PUBLIC : cplan_class_value_closed(c, id, k, name, kmi, &vis9);
        if (closed9 != SP_VIS_PUBLIC) {
          emit_cls_value_vis_raise(c, id, k, name, closed9, tk9, argc, argv, b);
          continue;
        }
        if (!cplan_cls_arm_takes(c, id, kmi, argc, splat9)) {
          char am[600];
          if (splat9) {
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
        int call_mi9 = kmi, pf9 = scope_proc_form_of(c, kmi);
        if (pf9 >= 0 && proc_form_live(c, pf9)) call_mi9 = pf9;
        Scope *call_s9 = &c->scopes[call_mi9];
        Buf cb9; memset(&cb9, 0, sizeof cb9);
        buf_puts(&cb9, mc_method(c, call_s9));
        buf_printf(&cb9, "(");
        const char *lead9 = rarm9 ? emit_cmethod_class_value_arg(c, call_mi9, rcls9, &cb9) : emit_cmethod_self_cls_arg(c, call_mi9, k, rcls9, &cb9);
        Buf apre9; memset(&apre9, 0, sizeof apre9);
        Buf *sv_apre9 = g_pre; g_pre = &apre9;
        emit_args_filled(c, call_mi9, argsN9, lead9, &cb9);
        emit_cmethod_block_arg(c, id, call_s9, -1, &cb9);
        g_pre = sv_apre9;
        buf_puts(&cb9, ")");
        if (emit_setter_empty_at(c, id, call_s9, NULL, b)) buf_puts(b, "; ");
        if (apre9.p && apre9.p[0]) { buf_puts(b, "{ "); buf_puts(b, apre9.p); }
        emit_class_arm_result(c, call_s9, cb9.p, tr9, slot9, slot9_h, onil9, b);
        if (apre9.p && apre9.p[0]) buf_puts(b, "; }");
        free(apre9.p);
        free(cb9.p);
        buf_puts(b, "; break;");
      }
      if (sg9) emit_cls_value_sg_arms(c, id, name, argc, argv, tk9, tr9, b);
      char nb9am[96];
      int cmp_op9 = class_cmp_op_code(name);
      if (!rdef9 && argc == 0 && is_name_reader(name)) {
        emit_class_reader_default(c, id, name, tk9, tr9, slot9, slot9_h, onil9, b);
      }
      else if (!rdef9 && is_name_reader(name) &&
               class_name_reader_arity_msg(c, id, name, argc, argv, nb9am, sizeof nb9am))
        buf_printf(b, " default: sp_raise_cls(\"ArgumentError\", \"%s\"); break;", nb9am);
      else if (!rdef9 && argc == 0 && nt_ref(nt, id, "block") < 0 && g_cgp.gen_cls_answers &&
               is_record_block_self_cmethod(name) &&
               (slot9 == TY_POLY || (name[0] == 'm' && slot9 == TY_POLY_ARRAY))) {
        if (fallback.mi >= 0) {
          emit_cls_value_struct_record_cases(c, id, name, arm_k9, narm9, tk9, tr9, slot9, b);
          if (!cls_value_object_default(c, fallback, name, argc, argv, splat9, argsN9, tk9, tr9, slot9, slot9_h, onil9, b))
            buf_printf(b, " default: %s; break;", rraise9.p);
        }
        else if (name[0] == 'm')
          buf_printf(b, " default: _t%d = %ssp_cls_members(sp_box_class(_t%d))%s; break;", tr9,
                     slot9 == TY_POLY ? "sp_box_poly_array(" : "", tk9, slot9 == TY_POLY ? ")" : "");
        else
          buf_printf(b, " default: _t%d = sp_cls_keyword_init_p(sp_box_class(_t%d)); break;", tr9, tk9);
      }
      else if (!rdef9 && argc <= 4 && cls_value_row_default(c, id, recv, name, argc, argv, argt9, tk9, tr9, slot9, b)) {}
      else if (!rdef9 && cls_value_object_default(c, fallback, name, argc, argv, splat9, argsN9, tk9, tr9, slot9, slot9_h, onil9, b)) {}
      else if (!rdef9 && !splat9 && is_respond_to_name(name) && argc >= 1 && argc <= 2 &&
               (slot9 == TY_BOOL || slot9 == TY_POLY))
        emit_cls_value_cmethod_default_respond_to(c, id, nt, recv, argc, argv, tk9, tr9, slot9, b);
      else if (!rdef9 && argc == 1 && slot9 == TY_POLY && cmp_op9 >= 0 && !subtree_has_side_effect(c, argv[0])) {
        buf_printf(b, " default: _t%d = sp_class_op_rv(sp_box_class(_t%d), ", tr9, tk9);
        emit_boxed(c, argv[0], b);
        buf_printf(b, ", %d); break;", cmp_op9);
      }
      else if (!rdef9 && fallback.kind == CF_NONE && (slot9 == TY_BOOL || slot9 == TY_POLY) && cplan_asks_respond_to_missing(c, id))
        buf_printf(b, " default: _t%d = %s; break;", tr9, slot9 == TY_POLY ? "sp_box_bool(0)" : "0");
      else if (!rdef9 && eqsw9 && (slot9 == TY_BOOL || slot9 == TY_POLY)) {
        buf_puts(b, " default: { ");
        emit_cls_value_eq_default(c, id, b, name, recv, argv[0], tk9, tr9, slot9);
        buf_puts(b, "; break; }");
      }
      /* A class without its own == answers Module's identity comparison. */
      else if (!rdef9 && argc == 1 && !splat9 && !nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_BLOCK | NT_ARG_KEYWORDS) &&
               (is_eqeq_name(name) || is_neq_name(name) || sp_streq(name, "eql?")) &&
               (slot9 == TY_BOOL || slot9 == TY_POLY)) {
        int eqv = ++g_tmp;
        buf_printf(b, " default: { sp_RbVal _t%d = ", eqv);
        emit_boxed(c, argv[0], b);
        buf_printf(b, "; _t%d = ", tr9);
        if (slot9 == TY_POLY) buf_puts(b, "sp_box_bool(");
        buf_printf(b, "%s(_t%d.tag == SP_TAG_NIL ? _t%d.cls_id == SP_CLASS_NIL_ID "
                      ": _t%d.tag == SP_TAG_CLASS && sp_class_eq(_t%d, sp_unbox_class(_t%d)))",
                   is_neq_name(name) ? "!" : "", eqv, tk9, eqv, tk9, eqv);
        if (slot9 == TY_POLY) buf_puts(b, ")");
        buf_puts(b, "; break; }");
      }
      else if (!rdef9 && slot9 == TY_POLY && is_allocate_name(name) && cplan_class_value_allocate_own(c, id))
        buf_printf(b, " default: _t%d = sp_cls_allocate(sp_box_class(_t%d)); break;", tr9, tk9);
      else if (!rdef9) buf_printf(b, " default: %s; break;", rraise9.p);
      free(rraise9.p);
      emit_cls_switch_slot_close(c, id, tr9, slot9_h, b);
      view_unwind(args_mark);
      free(arm_k9); free(arm_mi9);
      return 1;
    }
  }
  free(arm_k9); free(arm_mi9);
  if (!g_arm.builtin_arm && ncand9 == 0 && emit_cls_value_sg_accessor(c, id, recv, name, argc, argv, b)) return 1;
  return 0;
}

/* Fallback for Struct/Data `members` / `keyword_init?` on dynamic class values or `instance_eval` self. */
static int emit_cls_value_record_fallback(Compiler *c, int id, const NodeTable *nt, const char *name,
                                          int recv, int argc, const int *argv,
                                          int recv_is_var, int ncand, Buf *b) {
  int ie_rci9 = nt_kind(nt, recv) == NK_SelfNode ? ie_class_eval_target(c, recv) : -1;
  int ie_rec_ok9 = ie_rci9 >= 0 && !cplan_has_method(c, id, ie_rci9, name, CT_CMETHOD);
  if ((!recv_is_var && !ie_rec_ok9) || ncand != 0 || argc != 0 ||
      nt_ref(nt, id, "block") >= 0 || !g_cgp.gen_cls_answers || !is_record_block_self_cmethod(name))
    return 0;
  CplanClsFallback record_fallback = cplan_cls_value_fallback(c, id, name, argc, 0);
  int omi_r9 = record_fallback.mi;
  int static_struct9 = ie_rci9 >= 0 && c->classes[ie_rci9].is_struct && (!c->classes[ie_rci9].is_data || name[0] == 'm');
  if (omi_r9 >= 0 && !static_struct9) {
    TyKind rty_r9 = name[0] == 'm' ? TY_POLY_ARRAY : TY_POLY;
    int o_ok_r9 = record_fallback.kind == CF_CALL;
    TyKind uret_r9 = rty_r9;
    if (ie_rci9 >= 0)
      uret_r9 = o_ok_r9 && (TyKind)c->scopes[omi_r9].ret != TY_UNKNOWN ? (TyKind)c->scopes[omi_r9].ret : TY_POLY;
    else if (o_ok_r9 && (TyKind)c->scopes[omi_r9].ret != uret_r9)
      uret_r9 = TY_POLY;
    TyKind slot_r9 = cls_slot_for_uret(c, id, uret_r9, 0);
    int slot_r9_h = repr_storage_is_handle(slot_r9);
    int tk_r9 = ++g_tmp, tr_r9 = ++g_tmp;
    buf_puts(b, "({ ");
    Buf hp_r9 = {0}, rb_r9 = {0};
    Buf *sv_pre_r9 = g_pre; g_pre = &hp_r9;
    emit_expr(c, recv, &rb_r9);
    buf_printf(g_pre, "sp_Class _t%d = %s; ", tk_r9, rb_r9.p ? rb_r9.p : "");
    free(rb_r9.p);
    g_pre = sv_pre_r9;
    buf_drain_to(&hp_r9, b);
    int onil_r9 = oint_kind(slot_r9) && repr_opt_producer(c, id);
    emit_cls_switch_slot_open(c, recv, tk_r9, tr_r9, slot_r9, slot_r9_h, onil_r9, b);
    if (ie_rci9 < 0) emit_cls_value_struct_record_cases(c, id, name, NULL, 0, tk_r9, tr_r9, slot_r9, b);
    if (!cls_value_object_default(c, record_fallback, name, argc, argv, 0, nt_ref(nt, id, "arguments"), tk_r9, tr_r9, slot_r9, slot_r9_h, onil_r9, b))
      buf_printf(b, " default: sp_raise_nomethod(sp_sprintf(\"undefined method '%s' for %%s\", sp_nomethod_recv_desc(sp_box_class(_t%d)))); break;", c_fmt_text(name), tk_r9);
    emit_cls_switch_slot_close(c, id, tr_r9, slot_r9_h, b);
    return 1;
  }
  buf_puts(b, name[0] == 'm' ? "sp_cls_members(sp_box_class(" : "sp_cls_keyword_init_p(sp_box_class(");
  emit_expr(c, recv, b); buf_puts(b, "))");
  return 1;
}

int emit_call_class_value_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  /* SomeClass.superclass -> the parent class as sp_Class value */
  if (recv >= 0 && argc == 0 && sp_streq(name, "superclass") &&
      emit_cls_const_superclass(c, nt, recv, b))
    return 1;

  if (recv >= 0 && is_class_query(name) && argc == 0 && emit_recv_class_value(c, id, b, nt, recv)) return 1;

  Repr rr = recv >= 0 ? repr_of(c, recv) : (Repr){0};
  TyKind rty = recv >= 0 ? rr.as_ty : TY_UNKNOWN;

  /* Module#set_temporary_name on a class value, where the program neither writes nor hides a method of the name: the receiver and
     the argument, then the permanent-name check, then the name */
  if (recv >= 0 && argc == 1 && sp_streq(name, "set_temporary_name") && repr_class_value(c, recv) &&
      nt_ref(nt, id, "block") < 0 && !an_prog_touches_method(c, name)) {
    int t = ++g_tmp, v = ++g_tmp;
    buf_printf(b, "({ sp_Class _t%d = ", t);
    emit_expr(c, recv, b);
    buf_printf(b, "; sp_RbVal _t%d = ", v);
    emit_boxed(c, argv[0], b);
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_class_temporary_check(_t%d); sp_class_set_temporary_name(_t%d, "
                  "_t%d.tag == SP_TAG_NIL ? (const char *)NULL : sp_poly_arg_str_chk(_t%d)); })", v, t, t, v, v);
    return 1;
  }

  /* Module#< / <= / > / >= / <=> with one side boxed */
  int cmp_op = class_cmp_op_code(name);
  if (recv >= 0 && argc == 1 && cmp_op >= 0 && repr_of(c, id).kind == RK_BOXED) {
    TyKind cat = repr_as_ty(c, argv[0]);
    int own_op = 0;
    if (rty == TY_CLASS) {
      int oci = class_recv_static_ci(c, recv);
      own_op = oci >= 0 && cplan_cmethod_target(c, id, oci, name, 0) >= 0;
      for (int k = 0; oci < 0 && !own_op && k < c->nclasses; k++)
        own_op = cplan_cmethod_target(c, id, k, name, 0) >= 0;
    }
    /* (a boxed receiver may hold a class with the method: emit_poly_relop_arms has an arm for each) */
    else if (cmp_op < 4) own_op = !g_arm.builtin_arm && g_cg.fn.cls_tag_skip != id && cplan_boxed_cmethod(c, id, name);
    if (!own_op && ((rty == TY_CLASS && cat != TY_CLASS) || (rr.kind == RK_BOXED && cat == TY_CLASS))) {
      buf_puts(b, "sp_class_op_rv("); emit_boxed(c, recv, b);
      buf_puts(b, ", "); emit_boxed(c, argv[0], b);
      buf_printf(b, ", %d)", cmp_op);
      return 1;
    }
  }

  if (emit_class_instance_methods_all(c, id, b, nt, name, recv, argc, argv)) return 1;
  if (recv < 0 && emit_class_own_instance_methods(c, id, b, nt, name, recv, argc, argv)) return 1;
  /* TY_CLASS method dispatch */
  if (recv < 0 || rty != TY_CLASS) return 0;

  int _clt = ++g_tmp;
  if (sclass_value_call(c, id)) {
    buf_printf(b, "({ sp_Class _cl%d = ", _clt); emit_expr(c, recv, b);
    buf_printf(b, "; if (_cl%d.name || sp_class_sclass_p(_cl%d)) sp_raise_cls(\"NotImplementedError\", "
                  "sp_sprintf(SPL(\"spinel: the singleton class of %%s is not modeled\"), %s(_cl%d))); "
                  "(sp_Class){sp_sclass_id(_cl%d.cls_id), NULL}; })",
               _clt, _clt, comp_class_display_fn(c), _clt, _clt);
    return 1;
  }
  if (is_name_reader(name) && emit_cls_value_name_reader(c, id, nt, name, recv, argc, argv, _clt, b))
    return 1;
  if (is_nil_query(name) && class_recv_user_cmethod(c, id, recv, name) < 0) {
    buf_printf(b, "({ sp_Class _cl%d = ", _clt); emit_expr(c, recv, b);
    buf_printf(b, "; sp_class_nil_p(_cl%d); })", _clt);
    return 1;
  }
  /* Thread.current / Fiber.current through a class value */
  if (sp_streq(name, "current") && argc == 0 && nt_type(nt, recv) &&
      !nt_is_const_ref_kind(nt_kind(nt, recv))) {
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
  if (argc == 0 && is_freeze_family(name) && class_recv_user_cmethod(c, id, recv, name) < 0) {
    emit_class_frozen_call(c, id, recv, -1, is_freeze_name(name), b);
    return 1;
  }
  if (is_const_defined_name(name)) {
    int cd = emit_cls_value_const_defined(c, id, nt, name, recv, argc, argv, b);
    if (cd != 0) return cd > 0;
  }
  if (is_class_query(name)) {
    buf_printf(b, "({ sp_Class _cl%da = ", _clt); emit_expr(c, recv, b);
    buf_printf(b, "; sp_class_is_module_val(_cl%da)?", _clt);
    emit_builtin_class_value(c, "Module", b); buf_puts(b, ":");
    emit_builtin_class_value(c, "Class", b); buf_puts(b, "; })");
    return 1;
  }
  int own_rel = argc == 0 && !(g_arm.builtin_arm && cplan_class_value_falls_back(c, id, name)) && class_relatives_own(c, id, recv, name);
  if (argc == 0 && !own_rel && !sp_streq(name, "subclasses")) {
    char cv[24];
    snprintf(cv, sizeof cv, "_cl%d", _clt);
    Buf rel; memset(&rel, 0, sizeof rel);
    if (class_relatives_text(c, name, cv, &rel) != TY_UNKNOWN) {
      buf_printf(b, "({ sp_Class %s = ", cv); emit_expr(c, recv, b);
      buf_printf(b, "; %s; })", rel.p);
      free(rel.p);
      return 1;
    }
  }
  if (is_constants_list_name(name) && emit_cls_value_constants_call(c, id, nt, name, recv, argc, argv, b))
    return 1;
  if (emit_class_own_instance_methods(c, id, b, nt, name, recv, argc, argv)) return 1;
  if (emit_class_value_singleton_methods(c, id, b, nt, name, recv, argc, argv)) return 1;
  if (argc == 1 && (is_equality_name(name) || (is_eq_or_ne(name) && name[0] == '!')) &&
      emit_class_value_equality(c, id, b, name, recv, argv[0], _clt)) return 1;
  if (cmp_op >= 0 && argc == 1) {
    static const char *const cls_cmp_fns[5] = {
      "sp_class_lt3", "sp_class_le3", "sp_class_gt3", "sp_class_ge3", "sp_class_cmp3"
    };
    int ncm = 0;
    comp_cmethod_candidates(c, name, &ncm);
    if (repr_as_ty(c, argv[0]) == TY_CLASS && (ncm == 0 || cplan_builtin_call(c, id) ||
                                                (class_recv_static_ci(c, recv) >= 0 && class_recv_user_cmethod(c, id, recv, name) < 0))) {
      buf_printf(b, "({ sp_Class _cl%d = ", _clt); emit_expr(c, recv, b);
      buf_printf(b, "; sp_Class _cl%da = ", _clt); emit_expr(c, argv[0], b);
      buf_printf(b, "; %s(_cl%d, _cl%da); })", cls_cmp_fns[cmp_op], _clt, _clt);
      return 1;
    }
  }
  /* Class#subclasses (#2656) */
  if (sp_streq(name, "subclasses") && argc == 0 && !own_rel) {
    int scid = nt_kind(nt, recv) == NK_ConstantReadNode ? const_node_class_index(c, recv) : -1;
    if (scid >= 0) {
      int ta = ++g_tmp;
      buf_puts(b, "({ "); emit_root_new(b, "sp_PolyArray", ta, "");
      for (int k = 0; k < c->nclasses; k++) {
        if (c->classes[k].parent != scid || is_builtin_reopen(c->classes[k].name) ||
            c->classes[k].is_singleton_of) continue;
        char arr[24]; snprintf(arr, sizeof arr, "_t%d", ta);
        emit_subclass_push(c, k, arr, NULL, b);
      }
      if (g_cgp.subclass_order) buf_printf(b, " sp_subclasses_newest_first(_t%d);", ta);
      buf_printf(b, " _t%d; })", ta);
      return 1;
    }
    buf_puts(b, "sp_cls_subclasses(sp_box_class("); emit_expr(c, recv, b); buf_puts(b, "))");
    return 1;
  }
  if (sp_streq(name, "singleton_class?") && argc == 0 && class_recv_user_cmethod(c, id, recv, name) < 0) {
    buf_printf(b, "({ sp_Class _cl%d = ", _clt); emit_expr(c, recv, b);
    buf_printf(b, "; sp_class_sclass_p(_cl%d); })", _clt);
    return 1;
  }
  if (cplan_class_row(c, id, recv, name) && emit_builtin_op_tmp(c, id, recv, TY_CLASS, name, _clt, b)) return 1;
  /* Module#class_variables (#2719) */
  if (sp_streq(name, "class_variables") && argc == 0 && class_recv_user_cmethod(c, id, recv, name) < 0) {
    const char *rcn9 = nt_kind(nt, recv) == NK_ConstantReadNode ? nt_str(nt, recv, "name") : NULL;
    int rci9 = rcn9 ? const_node_class_index(c, recv) : -1;
    if (rci9 >= 0) {
      int ta = ++g_tmp;
      buf_puts(b, "({ "); emit_root_new(b, "sp_PolyArray", ta, "");
      emit_cvar_list_push(c, rci9, ta, b);
      buf_printf(b, " _t%d; })", ta);
      return 1;
    }
    Buf rv; memset(&rv, 0, sizeof rv);
    emit_expr(c, recv, &rv);
    emit_class_value_cvars(c, rv.p ? rv.p : "0", b);
    free(rv.p);
    return 1;
  }
  if (emit_cvar_reflection(c, id, b, nt, name, recv, argc, argv)) return 1;
  if (is_case_eq(name) && argc == 1 && emit_cls_value_case_eq_arm(c, id, nt, recv, argv[0], _clt, b))
    return 1;
  if (argc == 1 && is_kind_query(name) && emit_cls_value_kind_query(c, nt, name, recv, argv[0], _clt, b))
    return 1;
  int recv_is_var = class_recv_is_dynamic(c, recv);
  int ncand = 0;
  if (recv_is_var && emit_cls_value_cmethod_switch(c, id, nt, name, recv, argc, argv, &ncand, b))
    return 1;
  if (emit_cls_value_record_fallback(c, id, nt, name, recv, argc, argv, recv_is_var, ncand, b))
    return 1;
  return 0;
}

/* The self of the call id runs in, boxed: an instance_eval arm's receiver, of a program class (through its type's
   box where its class is a value type, which the box copies to the heap, or a builtin's subclass, which is boxed as
   that builtin, arysub_box_id); the class a class body's or a class method's self is, main at the top level (and in
   a top-level def, which runs on main here), else the instance of the method's class, as the method holds it (a
   builtin's reopening included: emit_reopen_self_boxed) */
void emit_call_self_boxed(Compiler *c, int id, Buf *b) {
  if (g_cg.self.ie_class_id >= 0 && g_cg.self.self && ie_arm_self_is_object(c)) {
    TyKind t = ty_object(g_cg.self.ie_class_id);
    if (comp_ty_value_obj(c, t) || c->classes[g_cg.self.ie_class_id].ary_root > 0) emit_boxed_text(c, t, g_cg.self.self, b);
    else emit_obj_self_box(c, g_cg.self.ie_class_id, g_cg.self.self, b);
    return;
  }
  const Scope *s = comp_scope_of(c, id);
  char cb[48];
  int body = self_class_body(c, id);
  const char *cls = body >= 0 ? NULL : s && s->is_cmethod ? scope_self_cls_text(c, s, cb, sizeof cb) : NULL;
  if (body >= 0) buf_printf(b, "sp_box_class(((sp_Class){%d}))", body);
  else if (cls) buf_printf(b, "sp_box_class(%s)", cls);
  else if (s && s->class_id >= 0 && !s->is_cmethod && !self_is_main_raw(c, id)) emit_reopen_self_boxed(c, (Scope *)s, b);
  else buf_puts(b, "sp_main_self()");
}

/* Is the instance_eval arm being made (g_ie_class_id) one of a program
   class's objects, which self holds as their pointer: no builtin class's,
   nor a reopening's? */
int ie_arm_self_is_object(Compiler *c) {
  const char *n = g_cg.self.ie_class_id >= 0 && g_cg.self.ie_class_id < c->nclasses ? c->classes[g_cg.self.ie_class_id].name : NULL;
  return n && !comp_class_is_module(c, &c->classes[g_cg.self.ie_class_id]) && !is_builtin_reopen(n) && builtin_class_id(n) == 0;
}
/* Does the receiver an instance_eval / instance_exec block runs on answer
   the bare call id of name? The block's self is that receiver, so the
   class method the block is written in does not answer it with a sibling
   class method, as the call plan takes it. */
static int ie_recv_answers(Compiler *c, int id, const char *name) {
  int iec = ie_class_of(c, id);
  return iec >= 0 && iec < c->nclasses && cplan_has_method(c, id, iec, name, 0);
}

/* Emit one arm (subclass or base) of a bare `new` dispatch inside an inherited
   class method (#5995): visibility check, optional static arity check, then
   either alloc+init or sp_<Class>_new wrapped so any hoisted prelude stays
   inside the arm. */
static void emit_bare_new_arm(Compiler *c, int id, int k, const CtorPlan *kcp_in,
                              int is_base, int force_alloc, int check_arity,
                              const char *skey, const char *scls, const char *base_cn,
                              int dargc, const int *dargv, Buf *b) {
  const NodeTable *nt = c->nt;
  int argsn = nt_ref(nt, id, "arguments");
  CtorPlan kcp_local;
  const CtorPlan *kcp = kcp_in ? kcp_in : (kcp_local = cplan_ctor(c, id, k, 0), &kcp_local);
  if (!is_base) cm_fold_new_arm(id, k);   /* (a folded copy of k's builds k here) */
  if (!cplan_cmethod_visible(c, id, k, "new")) {
    int vis = cplan_method_vis(c, id, k, "new", CPV_CMETHOD, NULL);
    const char *kn = class_ruby_name(c, k) ? class_ruby_name(c, k) : c->classes[k].name;
    if (!is_base) buf_printf(b, "%s == %d ? ", skey, k);
    buf_printf(b, "(sp_raise_cls(\"NoMethodError\", (&(\"\\xff\" \"%s method 'new' called for class %s\")[1])), (sp_%s *)NULL)",
               vis == SP_VIS_PRIVATE ? "private" : "protected", kn ? kn : "?", base_cn);
    if (!is_base) buf_puts(b, " : ");
    return;
  }
  char amsg[512];
  if (check_arity && kcp->initm >= 0 && call_static_arity_error(c, &c->scopes[kcp->initm], dargc, dargv, amsg, sizeof amsg)) {
    if (!is_base) buf_printf(b, "%s == %d ? ", skey, k);
    buf_puts(b, "(sp_raise_cls(\"ArgumentError\", \"");
    emit_c_escaped_n(b, amsg, strlen(amsg));
    buf_printf(b, "\"), (sp_%s *)NULL)", base_cn);
    if (!is_base) buf_puts(b, " : ");
    return;
  }
  if (!is_base) buf_printf(b, "%s == %d ? (sp_%s *)", skey, k, base_cn);
  /* a native class's subclass with no initialize: the native constructor takes the arguments */
  if (c->classes[k].nsub_root > 0 && kcp->initm < 0 && dargc > 0 && ctor_args_selectable(c, dargc, dargv) &&
      emit_native_sub_constructor(c, id, k, dargc, dargv, b)) {
    if (!is_base) buf_puts(b, " : ");
    return;
  }
  if (!emit_ctor_site_alloc(c, id, k, argsn, scls, b)) {
    if (force_alloc || (!is_base && kcp->table_initm >= 0 && ctor_needs_self_defaults_argv(c, kcp->table_initm, dargv, dargc))) {
      emit_ctor_alloc_init(c, k, kcp->table_initm, argsn, id, scls, b);
    }
    else {
      Buf apre = {0}, acall = {0};
      CgPre sv_pre = cg_pre_enter(&apre, 0);
      /* (no initialize on the class's chain takes no argument) */
      if (kcp->table_initm < 0 && dargc > 0) emit_new_arity_check(c, id, k, dargc, dargv, &apre);
      buf_printf(&acall, "sp_%s_new(", c->classes[k].c_name);
      emit_ctor_new_args(c, id, k, kcp->table_initm, scls, &acall);
      buf_puts(&acall, ")");
      cg_pre_leave(sv_pre);
      if (apre.p && apre.len) buf_printf(b, "({ %s%s; })", apre.p, acall.p);
      else buf_puts(b, acall.p);
      free(apre.p); free(acall.p);
    }
  }
  if (!is_base) buf_puts(b, " : ");
}

/* a call that reaches a class method: a bare call inside a class method, a class body or a module_function's includer, obj.class.name / obj.class.cmeth, and a bare name in a class method */
/* A bare call at id in class method encl to its sibling class method smi,
   run for receiving class cls (owner: the class the plan binds the call
   on), its value in the form the site's slot takes. In an arm of a switch
   on the receiving class (arm), the arguments' prelude -- an arity error
   among it -- runs in the arm, not before the switch. */
static void emit_sibling_cmethod_call(Compiler *c, int id, Scope *encl, int smi, int cls, int owner, int arm, Buf *b) {
  const NodeTable *nt = c->nt;
  /* a yielding method the call did not splice (its `&b` is a cell, a block of the body capturing it): the
     proc-form clone, which takes the block as its last parameter, is the function there is */
  int pfi = c->scopes[smi].yields ? scope_unspliced_fn(c, smi) : -1;
  if (pfi >= 0) smi = pfi;
  Scope *ms = &c->scopes[smi];
  if (g_plan_check) ucall_observe(c, id, smi, owner, 0);
  Buf cb = {0}, apre = {0};
  CgPre sv_pre = arm ? cg_pre_enter(&apre, 0) : (CgPre){0};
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
    else lead2 = emit_cmethod_self_cls_arg(c, smi, cls, NULL, &cb);
  }
  emit_args_filled(c, smi, nt_ref(nt, id, "arguments"), lead2, &cb);
  emit_cmethod_block_arg(c, id, ms, -1, &cb);
  buf_puts(&cb, ")");
  if (arm) {
    cg_pre_leave(sv_pre);
    if (apre.len) {
      Buf w = {0};
      buf_printf(&w, "({ %s%s; })", apre.p, cb.p ? cb.p : "");
      free(cb.p); cb = w;
    }
    free(apre.p);
  }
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
  if (!arm && g_arm.effect_id == id) buf_puts(b, cb.p ? cb.p : "");
  else if (slot_tr.kind == RK_BOXED && kr != TY_POLY && kr != TY_UNKNOWN && kr != TY_VOID &&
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
  else if (oint_kind(slot_t) && repr_opt_producer(c, id) && !method_ret_is_oint(ms) &&
           (kr == slot_t || kr == TY_NIL || method_is_void(ms))) {
    if (method_is_void(ms) || kr == TY_NIL) buf_printf(b, "(%s, %s)", cb.p ? cb.p : "0", oint_nil(slot_t));
    else buf_printf(b, "%s(%s)", oint_of(slot_t), cb.p ? cb.p : "0");
  }
  /* an arm of the switch on the receiving class fills the slot the arms'
     values join to, as a dispatch arm does (emit_disp_arm_assign): an
     Integer beside a Bignum, an object of a class below the slot's */
  else if (arm && slot_tr.kind != RK_BOXED && slot_t == TY_BIGINT && kr == TY_INT)
    buf_printf(b, "sp_bigint_new_int(%s)", cb.p ? cb.p : "0");
  else if (arm && slot_tr.kind != RK_BOXED && slot_takes_subclass(c, slot_t, kr))
    emit_coerce_text(c, -1, kr, slot_t, CO_HOLD, cb.p ? cb.p : "NULL", "a dispatch arm's value", b);
  else
    buf_puts(b, cb.p ? cb.p : "");
  free(cb.p);
}

/* (cm_fold_emit_arms: a folded copy's arm, the call of the class method its class binds) */
static void emit_fold_arm(Compiler *c, int id, Scope *encl, int tmi, int cls, Buf *b) {
  emit_sibling_cmethod_call(c, id, encl, tmi, cls, cls, 1, b);
}

/* Bare call to a top-level `def` unless shadowed by the enclosing class's
   own chain, enclosing class/module body, descendant root override, Kernel
   undef, or Module#name inside a class method. */
static int emit_bare_toplevel_call_arm(Compiler *c, int id, const char *name, Buf *b) {
  if (!cplan_has_method(c, id, -1, name, CT_TOP)) return 0;
  Scope *esc = comp_scope_of(c, id);
  /* a block run by instance_eval answers on its receiver's class: a
     forwarded block's bare call took the top-level def of the same name
     over the receiver's method (#7213) */
  int ecls = g_cg.self.ie_class_id >= 0 ? g_cg.self.ie_class_id : esc ? esc->class_id : -1;
  int ecm = g_cg.self.ie_class_id < 0 && esc && esc->is_cmethod;
  int shadowed = ecls >= 0 && ecls < c->nclasses &&
                 (ecm
                    ? cplan_has_method(c, id, ecls, name, CT_CMETHOD)
                    : (cplan_has_method(c, id, ecls, name, 0) ||
                       comp_is_reader(&c->classes[ecls], name)));
  /* (so does a class or module body's own class method, comp_cbody_call_mi) */
  if (!shadowed && g_cg.self.ie_class_id < 0 && ecls < 0 && comp_cbody_call_mi(c, id, name) >= 0) shadowed = 1;
  /* a descendant of self's class overrides the def (cplan_self_root_override) */
  if (!shadowed && g_cg.self.ie_class_id < 0 && (g_cg.self.emitting_class_id < 0 || is_descendant(c, g_cg.self.emitting_class_id, ecls)) &&
      cplan_root_switch(c, id, ecls)) shadowed = 1;
  if (!shadowed && cplan_kernel_undef_at(c, id, g_cg.self.ie_class_id, g_cg.self.emitting_class_id)) shadowed = 1;
  /* Module#name on the class precedes a top-level def on Object.
     Keep the same byte representation as the class reader below. */
  if (!shadowed && ecm && is_class_name_name(name) && call_is_cmethod_class_name(c, id)) shadowed = 1;
  if (shadowed) return 0;
  emit_method_call(c, id, b);
  return 1;
}

/* Bare `new` inside a class method whose `initialize` defaults read `self`:
   allocate first, dispatching over eligible subclasses when inherited (#5995). */
static int emit_bare_new_self_defaults(Compiler *c, int id, Scope *encl, int new_cls,
                                       const CtorPlan *cp, int initm, int argc, const int *argv,
                                       int pure_args, int can_arms, const char *skey,
                                       const char *scls, Buf *b) {
  if (initm < 0 || !ctor_needs_self_defaults_argv(c, initm, argv, argc)) return 0;
  int subs = 0, plain = pure_args;
  for (int k = 0; k < c->nclasses; k++) {
    if (k == new_cls || !is_descendant(c, k, new_cls) || !cplan_cmethod_may_run_on(c, encl, k)) continue;
    ClassInfo *kc = &c->classes[k];
    if (plain) {
      if (kc->is_value_type || kc->is_struct || kc->is_native_class) plain = 0;
      else {
        int ik = cplan_hook_target(c, -1, k, "initialize", NULL);
        if (ik < 0 || c->scopes[ik].yields || cplan_user_new(c, id, k) >= 0) plain = 0;
      }
    }
    subs++;
  }
  int arms = subs && plain && can_arms;
  if (subs && !arms) return 0;
  const char *base_cn = c->classes[new_cls].c_name;
  if (arms) {
    buf_puts(b, "(");
    for (int k = 0; k < c->nclasses; k++) {
      if (k == new_cls || !is_descendant(c, k, new_cls) || !cplan_cmethod_may_run_on(c, encl, k)) continue;
      emit_bare_new_arm(c, id, k, NULL, 0, 1, 1, skey, scls, base_cn, argc, argv, b);
    }
  }
  emit_bare_new_arm(c, id, new_cls, cp, 1, 1, arms, skey, scls, base_cn, argc, argv, b);
  if (arms) buf_puts(b, ")");
  return 1;
}

/* Can the block of the bare `new` id stand in each arm of the switch below? None, a literal one, whose arm alone
   makes it, and a `&b` that reads a variable. */
static int bare_new_block_repeats(const NodeTable *nt, int id) {
  int blk = nt_ref(nt, id, "block");
  if (nt_kind(nt, blk) != NK_BlockArgumentNode) return 1;
  return nt_kind(nt, nt_ref(nt, blk, "expression")) == NK_LocalVariableReadNode;
}
static int class_init_yields(Compiler *c, int k) {
  int ik = cplan_hook_target(c, -1, k, "initialize", NULL);
  return ik >= 0 && c->scopes[ik].yields;
}
/* The arm of class k, whose initialize yields: its body inlined with the call's block, or its proc form. 0 where
   neither can be written. */
static int emit_bare_new_yield_arm(Compiler *c, int id, int k, int is_base, const char *skey, const char *scls,
                                   const char *base_cn, Buf *b) {
  Buf apre = {0}, acall = {0};
  CgPre sv_pre = cg_pre_enter(&apre, 0);
  int ok = emit_ctor_yield_inline(c, id, k, scls, &acall) || emit_ctor_new_with_proc(c, id, k, scls, &acall);
  cg_pre_leave(sv_pre);
  if (ok) {
    if (!is_base) cm_fold_new_arm(id, k);
    if (!is_base) buf_printf(b, "%s == %d ? (sp_%s *)", skey, k, base_cn);
    if (apre.p && apre.len) buf_printf(b, "({ %s%s; })", apre.p, acall.p);
    else buf_puts(b, acall.p);
    if (!is_base) buf_puts(b, " : ");
  }
  free(apre.p); free(acall.p);
  return ok;
}
/* Bare `new` inside an inherited class method taking `_sp_cls`: switch over
   eligible subclasses (including Struct subclasses), staging impure arguments
   once ahead of the switch so every arm reads the same temps. */
static int emit_bare_new_subclass_switch(Compiler *c, int id, const NodeTable *nt, Scope *encl,
                                         int new_cls, const CtorPlan *cp, int argc, const int *argv,
                                         int pure_args, const char *skey, const char *scls, Buf *out) {
  Buf arms = {0}, *b = &arms;
  int nsub = 0, plain = pure_args || (bare_new_block_repeats(nt, id) && g_pre);
  for (int k = 0; plain && k < c->nclasses; k++) {
    if (k == new_cls || !is_descendant(c, k, new_cls) || !class_has_ctor(&c->classes[k]) ||
        !cplan_cmethod_may_run_on(c, encl, k)) continue;
    ClassInfo *kc = &c->classes[k];
    if (kc->is_value_type || kc->is_native_class) { plain = 0; break; }
    int ik = cplan_hook_target(c, -1, k, "initialize", NULL);
    /* (a Struct subclass, Faraday's Options.new(:name) under Options,
       is built member-wise in its arm: struct_arm) */
    if (kc->is_struct && ik >= 0) { plain = 0; break; }
    if (cplan_user_new(c, id, k) >= 0) { plain = 0; break; }
    nsub++;
  }
  if (!plain || nsub == 0) return 0;
  const char *base_cn = c->classes[new_cls].c_name;
  int sv_argov = g_argov.n, ok = 1;
  size_t pre0 = g_pre ? g_pre->len : 0;
  if (!pure_args) emit_args_in_source_order(c, argv, argc, g_pre);
  buf_puts(b, "(");
  for (int k = 0; k < c->nclasses; k++) {
    if (k == new_cls || !is_descendant(c, k, new_cls) || !class_has_ctor(&c->classes[k]) ||
        !cplan_cmethod_may_run_on(c, encl, k)) continue;
    if (c->classes[k].is_struct && cplan_cmethod_visible(c, id, k, "new")) {
      Buf apre = {0}, acall = {0};
      CgPre sv_pre = cg_pre_enter(&apre, 0);
      int sok = emit_struct_new_call(c, id, k, argc, argv, &acall);
      cg_pre_leave(sv_pre);
      if (!sok) {
        free(apre.p); free(acall.p);
        unsupported_feature(c, id, "a Struct subclass's `new` in a class method its superclass defines");
      }
      cm_fold_new_arm(id, k);
      buf_printf(b, "%s == %d ? (sp_%s *)", skey, k, base_cn);
      if (apre.p && apre.len) buf_printf(b, "({ %s%s; })", apre.p, acall.p);
      else buf_puts(b, acall.p);
      free(apre.p); free(acall.p);
      buf_puts(b, " : ");
      continue;
    }
    if (class_init_yields(c, k)) {
      if (emit_bare_new_yield_arm(c, id, k, 0, skey, scls, base_cn, b)) continue;
      ok = 0;
      break;
    }
    emit_bare_new_arm(c, id, k, NULL, 0, 0, 1, skey, scls, base_cn, argc, argv, b);
  }
  if (ok && class_init_yields(c, new_cls)) ok = emit_bare_new_yield_arm(c, id, new_cls, 1, skey, scls, base_cn, b);
  else if (ok) emit_bare_new_arm(c, id, new_cls, cp, 1, 0, 1, skey, scls, base_cn, argc, argv, b);
  buf_puts(b, ")");
  if (ok) buf_puts(out, arms.p);
  else {
    cm_fold_new_arms_undo(id);
    if (g_pre && g_pre->len > pre0) { g_pre->len = pre0; g_pre->p[pre0] = 0; }   /* (the caller writes the arguments) */
  }
  free(arms.p);
  view_unbind(sv_argov);
  return ok;
}

static void emit_bare_cmethod_new_body(Compiler *c, int id, const NodeTable *nt, Scope *encl,
                                       int new_cls, const char *skey, const char *scls,
                                       int argc, const int *argv, Buf *b);
static int g_bare_new_arm = 0;   /* emitting an arm of emit_bare_new_record_switch */
/* Bare `new` in a class method of a Struct or Data, or an exception class with no initialize, taking `_sp_cls`, which a
   subclass's own class method reaches by super: a switch over the subclasses, each arm the construction of its class. */
static int emit_bare_new_record_switch(Compiler *c, int id, const NodeTable *nt, Scope *encl, int new_cls,
                                       const char *skey, const char *scls, int argc, const int *argv, int pure_args, Buf *b) {
  int nsub = 0;
  if (g_bare_new_arm || (!pure_args && (nt_ref(nt, id, "block") >= 0 || !g_pre))) return 0;
  for (int k = 0; k < c->nclasses; k++) {
    if (k == new_cls || !is_descendant(c, k, new_cls) || !class_has_ctor(&c->classes[k]) ||
        !cplan_cmethod_may_run_on(c, encl, k)) continue;
    int ik = cplan_hook_target(c, -1, k, "initialize", NULL);
    if (c->classes[k].is_value_type || c->classes[k].is_native_class || (ik >= 0 && c->scopes[ik].yields) ||
        cplan_user_new(c, id, k) >= 0) return 0;
    nsub++;
  }
  if (!nsub) return 0;
  const char *base_cn = c->classes[new_cls].c_name;
  int sv_argov = g_argov.n;
  if (!pure_args) emit_args_in_source_order(c, argv, argc, g_pre);
  buf_puts(b, "(");
  for (int k = 0; k <= c->nclasses; k++) {
    int base = k == c->nclasses, kc = base ? new_cls : k;
    if (!base && (k == new_cls || !is_descendant(c, k, new_cls) || !class_has_ctor(&c->classes[k]) ||
                  !cplan_cmethod_may_run_on(c, encl, k))) continue;
    if (!base && !cplan_cmethod_visible(c, id, k, "new")) {
      emit_bare_new_arm(c, id, k, NULL, 0, 0, 1, skey, scls, base_cn, argc, argv, b);
      continue;
    }
    if (!base) cm_fold_new_arm(id, k);
    Buf apre = {0}, acall = {0};
    CgPre sv_pre = cg_pre_enter(&apre, 0);
    g_bare_new_arm = 1;
    emit_bare_cmethod_new_body(c, id, nt, encl, kc, skey, scls, argc, argv, &acall);
    g_bare_new_arm = 0;
    cg_pre_leave(sv_pre);
    if (!base) buf_printf(b, "%s == %d ? ", skey, k);
    buf_printf(b, "(sp_%s *)", base_cn);
    if (apre.p && apre.len) buf_printf(b, "({ %s%s; })", apre.p, acall.p ? acall.p : "NULL");
    else buf_puts(b, acall.p ? acall.p : "NULL");
    if (!base) buf_puts(b, " : ");
    free(apre.p); free(acall.p);
  }
  buf_puts(b, ")");
  view_unbind(sv_argov);
  return 1;
}

/* Emit the builtin construction expression for a bare `new` inside a class method. */
static void emit_bare_cmethod_new_body(Compiler *c, int id, const NodeTable *nt, Scope *encl,
                                       int new_cls, const char *skey, const char *scls,
                                       int argc, const int *argv, Buf *b) {
  ClassInfo *ncls = &c->classes[new_cls];
  CtorPlan cp = cplan_ctor(c, id, new_cls, 0);
  /* a native class's bare `new` uses the declared constructor, exactly
     as the receiver `Klass.new(...)` path does */
  if (cp.is_native && emit_native_ctor(c, id, new_cls, argc, argv, b)) return;
  /* (self is a class that may be one below new_cls: no site, the
     table's initialize, cplan_hook_target) */
  int initm = cp.table_initm;
  int pure_args = bare_new_block_repeats(nt, id);
  for (int a = 0; pure_args && a < argc; a++)
    if (subtree_has_side_effect(c, argv[a])) pure_args = 0;
  int can_arms = !g_bare_new_arm && cmethod_takes_self_cls(c, encl) && !(encl->yields && g_cg.self.self);
  if ((cp.is_struct || (initm < 0 && cp.is_exc)) && can_arms &&
      emit_bare_new_record_switch(c, id, nt, encl, new_cls, skey, scls, argc, argv, pure_args && nt_ref(nt, id, "block") < 0, b)) return;
  /* an exception class with no `initialize` takes the first argument as
     its message, exactly as the receiver `Klass.new(msg)` path does */
  if (initm < 0 && cp.is_exc) { emit_exc_new_no_init(c, id, new_cls, argc, argv, b); return; }
  /* A Data/Struct class has no user `initialize`; fill member-wise */
  if (cp.is_struct && initm < 0 && emit_struct_new_call(c, id, new_cls, argc, argv, b)) return;
  /* yielding initialize: inline its body at the call site */
  if (initm >= 0 && c->scopes[initm].yields && can_arms && !cp.is_value &&
      emit_bare_new_subclass_switch(c, id, nt, encl, new_cls, &cp, argc, argv, pure_args, skey, scls, b)) return;
  if (initm >= 0 && c->scopes[initm].yields &&
      (emit_ctor_yield_inline(c, id, new_cls, scls, b) || emit_ctor_new_with_proc(c, id, new_cls, scls, b))) return;
  if (emit_bare_new_self_defaults(c, id, encl, new_cls, &cp, initm, argc, argv, pure_args, can_arms, skey, scls, b))
    return;
  if (can_arms && !cp.is_value &&
      emit_bare_new_subclass_switch(c, id, nt, encl, new_cls, &cp, argc, argv, pure_args, skey, scls, b))
    return;
  if (ncls->nsub_root > 0 && initm < 0 && argc > 0 && ctor_args_selectable(c, argc, argv) &&
      emit_native_sub_constructor(c, id, new_cls, argc, argv, b)) return;
  if (emit_ctor_site_alloc(c, id, new_cls, nt_ref(nt, id, "arguments"), scls, b)) return;
  if (initm < 0 && argc > 0 && g_pre) emit_new_arity_check(c, id, new_cls, argc, argv, g_pre);
  buf_printf(b, "sp_%s_new(", ncls->c_name);
  emit_ctor_new_args(c, id, new_cls, initm, scls, b);
  buf_puts(b, ")");
}

/* Bare `new` inside a class method, upcasting to an ancestor pointer when the
   call's slot is typed as an ancestor of `new_cls` (#3418). */
static void emit_bare_cmethod_new_arm(Compiler *c, int id, const NodeTable *nt, Scope *encl,
                                      int new_cls, const char *skey, const char *scls,
                                      int argc, const int *argv, Buf *b) {
  /* ...and boxing it where the call's value is boxed: the class method
     spliced into a caller whose result holds more than one class (nokogiri's
     DocumentFragment.parse, for XML's and HTML4's). The object may be a
     subclass's, so its own class id boxes it; an exception carries its
     class's name in place of an id, and a builtin's subclass (Array, Hash,
     String...) is boxed as its builtin: the boxing of its type does both. */
  if (repr_of(c, id).kind == RK_BOXED && !c->classes[new_cls].is_value_type) {
    Buf inner = {0};
    emit_bare_cmethod_new_body(c, id, nt, encl, new_cls, skey, scls, argc, argv, &inner);
    if (class_is_exc_subclass(c, new_cls) || c->classes[new_cls].ary_root > 0) {
      emit_boxed_text(c, ty_object(new_cls), inner.p ? inner.p : "NULL", b);
    } else {
      int t = ++g_tmp;
      buf_printf(b, "({ sp_%s *_t%d = %s; _t%d ? sp_box_obj(_t%d, _t%d->cls_id) : sp_box_nil(); })",
                 c->classes[new_cls].c_name, t, inner.p ? inner.p : "NULL", t, t, t);
    }
    free(inner.p);
    return;
  }
  TyKind nt_ty = repr_as_ty(c, id);
  int sc = ty_is_object(nt_ty) ? ty_object_class(nt_ty) : -1;
  int below = 0;
  for (int k = sc >= 0 && sc != new_cls ? c->classes[new_cls].parent : -1; k >= 0; k = c->classes[k].parent)
    if (k == sc) { below = 1; break; }
  if (below && !c->classes[sc].is_value_type && !c->classes[new_cls].is_value_type) {
    Buf inner = {0};
    emit_bare_cmethod_new_body(c, id, nt, encl, new_cls, skey, scls, argc, argv, &inner);
    buf_printf(b, "((sp_%s *)%s)", c->classes[sc].c_name, inner.p ? inner.p : "");
    free(inner.p);
    return;
  }
  emit_bare_cmethod_new_body(c, id, nt, encl, new_cls, skey, scls, argc, argv, b);
}

/* Bare call inside a class method (`allocate`, `new`, or a sibling class method). (codegen_internal.h) */
int emit_bare_sibling_cmethod_arm(Compiler *c, int id, const NodeTable *nt, const char *name,
                                         int argc, const int *argv, Buf *b) {
  if (ie_recv_answers(c, id, name)) return 0;
  Scope *encl = comp_scope_of(c, id);
  if (!encl || !encl->is_cmethod || encl->class_id < 0) return 0;
  /* (a tail `new` a folded copy builds its class with, marked as a bare call is) */
  static int s_cmf_new_mark = -1;
  if (is_new_name(name) && s_cmf_new_mark != id && cm_fold_marks_call(id)) {
    Buf inner = {0};
    int sv_mark = s_cmf_new_mark;
    s_cmf_new_mark = id;
    /* (what it writes ahead of the statement is the call's too) */
    Buf ahead = {0};
    CgPre sv_pre = cg_pre_enter(&ahead, 0);
    int done = emit_bare_sibling_cmethod_arm(c, id, nt, name, argc, argv, &inner);
    cg_pre_leave(sv_pre);
    if (ahead.len && g_pre) { buf_puts(g_pre, "\005"); buf_puts(g_pre, ahead.p); buf_puts(g_pre, "\002"); }
    free(ahead.p);
    s_cmf_new_mark = sv_mark;
    if (done) { buf_puts(b, "\001"); buf_puts(b, inner.p ? inner.p : ""); buf_puts(b, "\002"); }
    free(inner.p);
    if (done) return 1;
  }
  /* bare `new` inside a class method -> construct the *emitting* class.
     For an inherited cls method specialized into a subclass, the emitting
     class is that subclass, so `new` resolves to the subclass constructor. */
  int new_cls = (g_cg.self.emitting_class_id >= 0) ? g_cg.self.emitting_class_id : encl->class_id;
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
     method, whose value the analysis types (#5405) -- from inside that
     method too, which calls itself as Ruby does. The sibling class
     method call below reaches it. */
  int is_new = is_new_name(name);
  if (is_new && c->classes[new_cls].is_struct) refuse_from_plan(c, id, CRF_RECORD_NEW, "refuse-record-new");
  int user_new = is_new ? cplan_user_new(c, id, new_cls) : -1;
  if (user_new >= 0 && !scope_has_callable_symbol(c, user_new)) user_new = -1;
  if (is_allocate_name(name)) {
    int oc = allocate_on_own_class(c, id);
    if (oc >= 0 && !class_is_exc_subclass(c, oc)) { emit_own_class_alloc(c, id, oc, b); return 1; }
  }
  if (is_new && user_new < 0) {
    emit_bare_cmethod_new_arm(c, id, nt, encl, new_cls, skey, scls, argc, argv, b);
    return 1;
  }
  int smi = cplan_method_target(c, id, encl->class_id, name, CT_CMETHOD, NULL);
  if (smi < 0) return 0;
  /* a `new` that reaches the class's own `self.new` runs on self: a
     descendant whose own `self.new` super reaches this method takes
     its `self.new` (cplan_bare_new_overrides), a switch on the
     receiving class whose default arm is this class's */
  int nov = 0, *ks = NULL, *ts = NULL;
  if (user_new >= 0 && cmethod_takes_self_cls(c, encl) && !(encl->yields && g_cg.self.self)) {
    ks = sp_xmalloc(sizeof *ks * (size_t)c->nclasses);
    ts = sp_xmalloc(sizeof *ts * (size_t)c->nclasses);
    nov = cplan_bare_new_overrides(c, id, encl, new_cls, user_new, ks, ts);
  }
  if (nov > 0) {
    char key[512];
    class_value_key(c, -1, cmethod_cls_token(c, encl), key, sizeof key);
    ucall_arm_push();   /* (--plan-check: each call is an arm of the switch) */
    buf_puts(b, "(");
    for (int i = 0; i < nov; i++) {
      /* (a yielding `self.new` is spliced where it is called: the arm
         calls its proc form, which takes the call's block; one with
         none written out has no function to call) */
      int kmi = scope_unspliced_fn(c, ts[i]);
      if (kmi < 0 || (kmi == ts[i] && !scope_has_callable_symbol(c, kmi))) {
        ucall_arm_pop();
        free(ks); free(ts);
        unsupported(c, id, "a bare `new` in `self.new` reaching a subclass's yielding `self.new`");
      }
      buf_printf(b, "%s == %d ? ", key, ks[i]);
      emit_sibling_cmethod_call(c, id, encl, kmi, ks[i], ks[i], 1, b);
      buf_puts(b, " : ");
    }
  }
  /* the copies of encl folded into it (cm_fold_plan): each runs this
     call as its own class binds it, an arm of the switch on the
     receiving class */
  int nfold = 0, mark = cm_fold_marks_call(id);
  if (mark) buf_puts(b, "\001");
  if (nov == 0 && cmethod_takes_self_cls(c, encl)) {
    char key[512];
    class_value_key(c, -1, cmethod_cls_token(c, encl), key, sizeof key);
    Buf arms = {0};
    ucall_arm_push();
    nfold = cm_fold_emit_arms(c, id, encl, smi, key, &arms, emit_fold_arm);
    if (nfold) { buf_puts(b, "("); buf_puts(b, arms.p); }
    else ucall_arm_pop();
    free(arms.p);
  }
  emit_sibling_cmethod_call(c, id, encl, smi, new_cls, encl->class_id, nov > 0 || nfold > 0, b);
  if (nov > 0) { buf_puts(b, ")"); ucall_arm_pop(); }
  if (nfold > 0) { buf_puts(b, ")"); ucall_arm_pop(); }
  if (mark) buf_puts(b, "\002");
  free(ks); free(ts);
  return 1;
}

/* Bare call to a class method of the enclosing module/class body. */
static int emit_bare_cbody_arm(Compiler *c, int id, const NodeTable *nt, const char *name,
                               int argc, const int *argv, Buf *b) {
  int body = emit_self_class_body(c, id);
  if (body < 0) return 0;
  int smi = cplan_method_target(c, id, body, name, CT_CMETHOD, NULL);
  /* (a `class << self` accessor's own version is its slot, which the plan reads where the accessor is in
     effect: a def of the name before it is a version a call ahead of the accessor runs instead) */
  if (smi >= 0 && c->scopes[smi].attr_version && c->classes[body].name &&
      emit_sg_accessor(c, id, body, c->classes[body].name, name, argc, argv, b))
    return 1;
  if (smi < 0 && argc == 0 && comp_class_anonymous(c, body) && is_name_reader(name)) {
    buf_printf(b, "%s((sp_Class){%d})", comp_class_reader_fn(c, name, 0), body);
    return 1;
  }
  if (smi < 0) return 0;
  Scope *ms = &c->scopes[smi];
  if (g_plan_check) ucall_observe(c, id, smi, body, 0);
  buf_puts(b, mc_method(c, ms));
  buf_puts(b, "(");
  const char *lead = emit_cmethod_self_cls_arg(c, smi, body, NULL, b);
  emit_args_filled(c, smi, nt_ref(nt, id, "arguments"), lead, b);
  emit_cmethod_block_arg(c, id, ms, -1, b);
  buf_puts(b, ")");
  return 1;
}

/* Bare call to a module_function or instance method made available via top-level include. */
static int emit_bare_toplevel_include_arm(Compiler *c, int id, const NodeTable *nt, const char *name, Buf *b) {
  /* Where a self other than main has the name on its own chain (a class
     that includes the same module holds its own transplanted copy, with its
     own self and types; an instance_eval receiver's class its own method),
     that answers ahead of Object's include: the owner's answer (#3795).
     (Main's own chain is the mixins this arm binds.) */
  int bself = cplan_bare_self_at(c, id, g_cg.self.ie_class_id, g_cg.self.emitting_class_id);
  if (bself != BARE_SELF_MAIN && cplan_bare_owned(c, id, bself)) return 0;
  int imi = cplan_method_target(c, id, -1, name, CT_INCLUDED, NULL);
  if (imi < 0) return 0;
  Scope *ms = &c->scopes[imi];
  if (g_plan_check) ucall_observe(c, id, imi, ms->class_id, 0);
  /* An INSTANCE method reached this way runs with self bound to main, which
     carries none of the module's state, so it takes a null receiver -- the
     emitted function still declares one (#3775). A body that reads an ivar
     would want main's slots, which no module instance owns: refuse that
     with a spinel diagnostic rather than emitting a wrong receiver. */
  if (!ms->is_cmethod) {
    if (scope_uses_ivars(c, imi)) {
      unsupported(c, id, "top-level include of a module method that uses instance variables");
      return 1;
    }
    const char *lead = ms->nparams > 0 ? ", " : "";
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
    Buf bb = {0};
    emit_cmethod_block_arg(c, id, ms, -1, &bb);
    if (bb.p && bb.p[0]) {
      if (bb.p[0] != ',') buf_puts(b, ", ");
      buf_puts(b, bb.p);
    }
    free(bb.p);
    buf_puts(b, ")");
    return 1;
  }
  buf_puts(b, mc_method(c, ms));
  buf_puts(b, "(");
  emit_args_filled(c, imi, nt_ref(nt, id, "arguments"), "", b);
  buf_puts(b, ")");
  return 1;
}

/* X.class.name / .to_s / .inspect -> stringify an sp_Class receiver (or emit
   the string directly when .class already yields a string). */
static int emit_obj_class_name_reader_arm(Compiler *c, int id, const NodeTable *nt,
                                          const char *name, int recv, Buf *b) {
  Repr class_recv = repr_of(c, recv);
  TyKind crt = class_recv.as_ty;
  if (crt == TY_CLASS) {
    /* A class method `name` / `to_s` / `inspect` of the program's own:
       the class value dispatch calls it for the classes that define one.
       Only for the class of a program object (not an exception, whose
       class value carries its class by name) or of a boxed value, whose
       class value holds the class's own id; any other value's class is
       a builtin one, which has no such method. */
    int orr = nt_ref(nt, recv, "receiver");
    TyKind ort = orr >= 0 ? repr_as_ty(c, orr) : TY_UNKNOWN;
    int ocid = ty_is_object(ort) ? ty_object_class(ort) : -1;
    int exc_recv = ort == TY_EXCEPTION || (ocid >= 0 && class_is_exc_subclass(c, ocid));
    /* (a call bound to the builtin's own reader, whatever the program defines, cplan_builtin_call: Module's) */
    int bi = cplan_builtin_call(c, id);
    if (!bi && (cplan_class_reader_overridden(c, ort, name) || builtin_cls_reopen_answers(c, id, recv, name)))
      return 0;
    /* An exception's `name`: the exception classes that define it
       themselves -- a program one, or a reopened builtin one -- answer by
       the class's name, the nearest up its ancestry first
       (emit_exc_cls_name_pick); Module#name for any other class */
    int nx = 0;
    CplanExcClassArm *xa = !bi && exc_recv && is_class_name_name(name)
      ? cplan_exc_class_arms(c, id, name, 1, &nx) : NULL;
    if (nx) {
      int tk = ++g_tmp, tr = ++g_tmp;
      int hdl = cls_reader_handle_open(c, id, name, b);
      buf_printf(b, "({ sp_Class _t%d = ", tk); emit_expr(c, recv, b);
      buf_printf(b, "; const char *_t%d = NULL; do { ", tr);
      emit_exc_cls_name_pick(c, id, xa, nx, tk, tr, TY_STRING, 0, 1, b);
      free(xa);
      buf_printf(b, "_t%d = %s(_t%d); } while (0); _t%d; })", tr, comp_class_reader_fn(c, name, 0), tk, tr);
      if (hdl) buf_puts(b, "))");
      return 1;
    }
    /* every .class now yields an sp_Class (the poly path included, via
       sp_poly_class_val): stringify uniformly. */
    int clt = ++g_tmp;
    int hdl = cls_reader_handle_open(c, id, name, b);
    int boxed = cls_reader_box_open(c, id, name, hdl, b);
    buf_printf(b, "({ sp_Class _cl%d = ", clt); emit_expr(c, recv, b);
    /* inspect carries a keyword-init Struct class's suffix; to_s stays the
       bare name (#3947), and name is nil for an anonymous class (#4031) */
    buf_printf(b, "; %s(_cl%d); })", comp_class_reader_fn(c, name, bi), clt);
    if (hdl) buf_puts(b, "))");
    for (int q = 0; q < boxed; q++) buf_puts(b, ")");
    return 1;
  }
  if (crt == TY_STRING && class_recv.kind == RK_PTR) {
    emit_expr(c, recv, b);
    return 1;
  }
  return 0;
}

/* Emit a single-implementation `obj.class.cmeth(...)` direct call and adapt
   its return value to the call's inferred slot (#4182, #8645). */
static void emit_obj_class_single_cmethod(Compiler *c, int id, const NodeTable *nt, int cid,
                                          int defmi, const char *key_expr, const char *ocv,
                                          int blk_tmp, Buf *b) {
  Scope *ms = &c->scopes[defmi];
  TyKind cret = (TyKind)ms->ret;
  Buf dcb = {0};
  if (g_plan_check) ucall_observe(c, id, defmi, cid, 0);
  buf_puts(&dcb, mc_method(c, ms));
  buf_puts(&dcb, "(");
  const char *ld;
  if (key_expr) {
    buf_printf(&dcb, "((sp_Class){%s, NULL})", key_expr);
    ld = ", ";
  } else {
    ld = emit_cmethod_self_cls_arg(c, defmi, cid, ocv, &dcb);
  }
  if (g_pre && emit_setter_empty_at(c, id, ms, NULL, g_pre)) buf_puts(g_pre, "; ");
  emit_args_filled(c, defmi, nt_ref(nt, id, "arguments"), ld, &dcb);
  emit_cmethod_block_arg(c, id, ms, blk_tmp, &dcb);
  buf_puts(&dcb, ")");
  Repr wr = repr_of(c, id);
  TyKind want = wr.as_ty;
  const char *dc = dcb.p ? dcb.p : "";
  if (g_arm.effect_id == id) buf_puts(b, dc);
  else if (method_is_void(ms) && !ty_is_unknown_or_void(want)) {
    /* the one implementation answers nothing (a raise-only body): the
       call runs for its effect and reads as nil in the slot the
       inference gave it (#8645). A dropped one too: what stands around it
       (a String handle's read, a safe navigation's slot) still takes that type */
    buf_printf(b, "((void)(%s), %s)", dc,
               wr.kind == RK_BOXED ? "sp_box_nil()" : nil_value(want) ? nil_value(want) : default_value_from_compiler(c, want));
  }
  else if (wr.kind == RK_BOXED && !ty_is_untyped(cret) && !ty_is_nil_or_void(cret))
    emit_boxed_ret_call(c, ms, dc, b);
  else if (cret == TY_POLY && wr.kind != RK_BOXED && want != TY_UNKNOWN &&
           is_scalar_ret(want) && !ty_is_nil_or_void(want))
    emit_unbox_text(c, want, dc, b);
  /* (a call read as a value that may be nil, as the switch below wraps its arms) */
  else if (wr.kind != RK_BOXED && oint_kind(cret) && !method_is_void(ms) &&
           !method_ret_is_oint(ms) && repr_has_opt(c, id))
    buf_printf(b, "%s(%s)", oint_of(cret), dc);
  else
    buf_puts(b, dc);
  free(dcb.p);
}

/* Emit a multi-implementation `obj.class.cmeth(...)` switch on the receiver's
   pre-evaluated dispatch key, unifying and boxing arm returns to the call slot. */
static void emit_obj_class_multi_cmethod(Compiler *c, int id, int cid, const CplanClassSwitch *plan,
                                         const char *key_expr, const char *ocv, int blk_tmp, Buf *b) {
  int defmi = plan->arms[0].mi;
  int arm_oint;
  TyKind unified = repr_class_switch_ret(c, plan, &arm_oint);
  int unified_h = (unified == TY_STRING);
  int rtmp = ++g_tmp;
  /* an arm that can answer nil makes the switch an sp_oint, the
     others' plain values wrapped (node_is_oint asks the same) */
  int oarms = unified != TY_POLY && oint_kind(unified) &&
              (nullable_int_value(c, id) || arm_oint);
  buf_puts(b, "({ ");
  if (unified == TY_POLY) buf_puts(b, "sp_RbVal");
  else if (oarms) buf_puts(b, oint_ctype(unified));
  else emit_repr_ctype(c, repr_rendered(c, unified, unified_h), b);
  buf_printf(b, " _t%d; switch (%s) {", rtmp, key_expr);
  for (int i = 0; i <= plan->n; i++) {
    int fallback = i == plan->n;
    int k = fallback ? cid : plan->arms[i].cls;
    int kmi = fallback ? defmi : plan->arms[i].mi;
    Scope *ms = &c->scopes[kmi];
    Buf call = {0};
    emit_cmethod_arm_call(c, id, kmi, k, ocv, blk_tmp, &call);
    if (fallback) buf_puts(b, " default: { ");
    else buf_printf(b, " case %d: { ", k);
    if (emit_setter_empty_at(c, id, ms, NULL, b)) buf_puts(b, "; ");
    if (method_is_void(ms))
      buf_printf(b, "%s; _t%d = %s", call.p, rtmp,
                 unified == TY_POLY ? "sp_box_nil()" : oarms ? oint_nil(unified) : default_value_from_compiler(c, unified));
    else {
      buf_printf(b, "_t%d = ", rtmp);
      if (unified == TY_POLY && ms->ret != TY_POLY)
        emit_boxed_ret_call(c, ms, call.p, b);
      else if (oarms && !method_ret_is_oint(ms))
        buf_printf(b, "%s(%s)", oint_of(unified), call.p);
      else buf_puts(b, call.p);
    }
    buf_puts(b, "; break; }");
    free(call.p);
  }
  /* the value in the slot the inference gave the call: boxed where
     that slot is a box and the arms agreed on a plain type (#8645) */
  Repr want2r = repr_of(c, id);
  if (want2r.kind == RK_BOXED && unified != TY_POLY) {
    char rv[24]; snprintf(rv, sizeof rv, "_t%d", rtmp);
    buf_puts(b, " } ");
    if (oarms) buf_printf(b, "%s(%s)", oint_box(unified), rv);
    else emit_boxed_repr(c, repr_rendered(c, unified, unified_h), rv, b);
    buf_puts(b, "; })");
  }
  else buf_printf(b, " } _t%d; })", rtmp);
}

/* `obj.class.cmeth(...)` -> dispatch class method on obj's runtime class,
   or fall through to a singleton accessor when cid has no subclasses.
   Extracts the integer dispatch key and/or sp_Class value immediately after
   evaluating `obj`, before block hoisting or argument evaluation, so the
   receiver pointer is never held unrooted across allocations and argument
   side effects cannot mutate a local/ivar before `obj.class` is read. */
static int emit_obj_class_method_switch_arm(Compiler *c, int id, const NodeTable *nt,
                                            const char *name, int recv, int argc,
                                            const int *argv, Buf *b) {
  /* (the builtin arm of a class held boxed, `x&.class&.m`, stands beside the arms of the program's classes) */
  if (g_arm.builtin_arm) return 0;
  int robj = nt_ref(nt, recv, "receiver");
  TyKind rrt = robj >= 0 ? repr_as_ty(c, robj) : TY_UNKNOWN;
  if (!ty_is_object(rrt)) return 0;
  int cid = ty_object_class(rrt);
  CplanClassSwitch plan = cplan_class_switch(c, id, robj, cid, name);
  if (plan.n && !plan.yields) {
    int defmi = plan.arms[0].mi;
    NodeKind rk = nt_kind(nt, robj);
    int self_recv = rk == NK_SelfNode;
    int is_val = comp_ty_value_obj(c, rrt);
    int need_ocv = !is_val && cplan_rt_family(c, cid);
    int rt_cls = !plan.multiple && cmethod_takes_self_cls(c, &c->scopes[defmi]) &&
                 !is_val && class_has_subclass(c, cid) && !need_ocv;
    int need_key = plan.multiple || rt_cls;
    int need_obj = need_ocv || need_key;

    Buf local_pre = {0}, body = {0};
    CgPre sv_pre = cg_pre_enter(&local_pre, 0);

    Buf key_expr = {0}, ocv = {0};
    if (need_obj) {
      Buf objptr = {0};
      const char *op;
      if (self_recv) {
        objptr = expr_buf(c, robj);
        op = objptr.p ? objptr.p : "";
      } else {
        int ot = ++g_tmp;
        Buf rb = expr_buf(c, robj);
        emit_ctype(c, rrt, g_pre);
        buf_printf(g_pre, " _t%d = %s; ", ot, rb.p ? rb.p : "");
        free(rb.p);
        buf_printf(&objptr, "_t%d", ot);
        op = objptr.p;
      }
      if (need_key) {
        if (self_recv) {
          emit_obj_dispatch_key(c, cid, op, &key_expr);
        } else {
          int kt = ++g_tmp;
          buf_printf(g_pre, "int _t%d = (%s) ? ", kt, op);
          emit_obj_dispatch_key(c, cid, op, g_pre);
          buf_printf(g_pre, " : %d; ", cid);
          buf_printf(&key_expr, "_t%d", kt);
        }
      }
      if (need_ocv) {
        int ct = ++g_tmp;
        buf_printf(g_pre, "sp_Class _t%d = ", ct);
        if (!self_recv) buf_printf(g_pre, "(%s) ? ", op);
        emit_obj_class_value(c, cid, op, g_pre);
        if (!self_recv) buf_printf(g_pre, " : ((sp_Class){%d, NULL})", cid);
        buf_puts(g_pre, "; ");
        buf_printf(&ocv, "_t%d", ct);
      }
      free(objptr.p);
    } else if (!self_recv && rk != NK_LocalVariableReadNode && rk != NK_InstanceVariableReadNode) {
      Buf rb = {0};
      emit_expr_for_effect(c, robj, &rb);
      buf_printf(g_pre, "(void)(%s); ", rb.p ? rb.p : "0");
      free(rb.p);
    }

    int blk_tmp = plan.multiple && plan.wants_block ? hoist_call_block_proc(c, id) : -1;
    if (!plan.multiple)
      emit_obj_class_single_cmethod(c, id, nt, cid, defmi, rt_cls ? key_expr.p : NULL, ocv.p, blk_tmp, &body);
    else
      emit_obj_class_multi_cmethod(c, id, cid, &plan, key_expr.p ? key_expr.p : "0", ocv.p, blk_tmp, &body);

    cg_pre_leave(sv_pre);
    if (local_pre.len) buf_printf(b, "({ %s%s; })", local_pre.p, body.p ? body.p : "");
    else buf_puts(b, body.p ? body.p : "");
    free(local_pre.p); free(body.p);
    free(key_expr.p); free(ocv.p);
    free(plan.arms);
    return 1;
  }
  free(plan.arms);
  /* (nor the accessor of cid's own where a `class` of the program's may answer another) */
  if (!class_has_subclass(c, cid) && !comp_own_class_method_below(c, recv, cid)) {
    Buf sg_pre = {0}, sgb = {0};
    CgPre sv_pre = cg_pre_enter(&sg_pre, 0);
    int ok = emit_sg_accessor(c, id, cid, c->classes[cid].name, name, argc, argv, &sgb);
    cg_pre_leave(sv_pre);
    if (ok) {
      Buf rb_pre = {0}, rb = {0};
      CgPre sv_rb = cg_pre_enter(&rb_pre, 0);
      emit_expr_for_effect(c, robj, &rb);
      cg_pre_leave(sv_rb);
      if (rb_pre.len || sg_pre.len)
        buf_printf(b, "({ %s(void)(%s); %s%s; })", rb_pre.p ? rb_pre.p : "",
                   rb.p ? rb.p : "0", sg_pre.p ? sg_pre.p : "", sgb.p ? sgb.p : "");
      else
        buf_printf(b, "((void)(%s), %s)", rb.p ? rb.p : "0", sgb.p ? sgb.p : "");
      free(rb_pre.p); free(rb.p); free(sg_pre.p); free(sgb.p);
      return 1;
    }
    free(sg_pre.p); free(sgb.p);
  }
  return 0;
}

/* Static class name/to_s/inspect string or anonymous-class runtime lookup. */
static void emit_static_class_name_reader(Compiler *c, int id, int ci, const char *name,
                                          const char *fallback, Buf *b) {
  if (comp_class_anonymous(c, ci)) {
    buf_printf(b, "%s((sp_Class){%d})", comp_class_reader_fn(c, name, cplan_pinned_builtin(c, id)), ci);
    return;
  }
  const char *qn = class_ruby_name(c, ci);
  buf_printf(b, "SPL(\"%s%s\")", qn ? qn : fallback, comp_class_inspect_suffix(c, ci, name));
}

/* `SomeClass.name`/`.to_s`/`.inspect` and `self.name`/bare `name` inside a class method. */
static int emit_const_or_self_class_name_arm(Compiler *c, int id, const NodeTable *nt,
                                             const char *name, int recv, Buf *b) {
  /* SomeClass.name / .to_s / .inspect -> the class-name string. A
     user-defined singleton (def self.name) shadows the builtin: skip the
     fold and let the normal class-method dispatch emit the call. */
  if (recv >= 0 && is_name_reader(name) && nt_kind(nt, recv) == NK_ConstantReadNode) {
    const char *cname = nt_str(nt, recv, "name");
    int qci = cname ? const_node_class_index(c, recv) : -1;
    if (qci >= 0 && cplan_cmethod_target(c, id, qci, name, 0) < 0) {
      emit_static_class_name_reader(c, id, qci, name, cname, b);
      return 1;
    }
  }
  /* self.name / self.to_s / self.inspect / bare `name` inside a class method.
     A method a subclass inherits runs with self = that subclass, so when the
     receiving class rides in (cmethod_takes_self_cls) resolve at run time. */
  if (call_is_cmethod_class_name(c, id)) {
    Scope *encl = comp_scope_of(c, id);
    if (cmethod_takes_self_cls(c, encl))
      buf_printf(b, "%s(%s)", comp_class_reader_fn(c, name, cplan_pinned_builtin(c, id)), cmethod_self_cls(c, encl));
    else
      emit_static_class_name_reader(c, id, encl->class_id, name, c->classes[encl->class_id].name, b);
    return 1;
  }
  return 0;
}

int emit_call_class_method_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  if (recv < 0) {
    if (emit_bare_toplevel_call_arm(c, id, name, b)) return 1;
    if (emit_bare_sibling_cmethod_arm(c, id, nt, name, argc, argv, b)) return 1;
    if (emit_bare_cbody_arm(c, id, nt, name, argc, argv, b)) return 1;
    if (emit_bare_toplevel_include_arm(c, id, nt, name, b)) return 1;
  } else if (nt_kind(nt, recv) == NK_CallNode && nt_name_is(nt, recv, SYM_CLASS)) {
    if (argc == 0 && is_name_reader(name))
      return emit_obj_class_name_reader_arm(c, id, nt, name, recv, b);
    if (emit_obj_class_method_switch_arm(c, id, nt, name, recv, argc, argv, b)) return 1;
  }
  if (argc == 0 && emit_const_or_self_class_name_arm(c, id, nt, name, recv, b)) return 1;
  return 0;
}

static int emit_root_reopen_call_plain(Compiler *c, int id, Buf *b, const NodeTable *nt, int recv, int ci, int mi);
/* A call a visibility cell guards (CallPlan.vis_cell): main's def, which the lookup binds where
   its visibility only the run tells, runs unless the cell holds private, where the call
   raises the private method's NoMethodError as a closed call does (emit_vis_refusal_guard,
   the plan's private arm). Answers whether it wrote the call; 0 leaves it to the unguarded
   form (a cell no emitted code reads) */
static int emit_vis_cell_call(Compiler *c, int id, const CallPlan *p, Buf *b, const NodeTable *nt, int recv) {
  const LocalVar *g = cplan_vis_cell_var(c, p);
  if (!g) return 0;
  Buf call, refuse;
  memset(&call, 0, sizeof call); memset(&refuse, 0, sizeof refuse);
  /* (a receiver with an effect is held first, as both arms read it) */
  int held = subtree_has_side_effect(c, recv), mark = g_argov.n;
  if (held) {
    argov_reserve();
    hold_and_bind_pre(c, recv, 1);
  }
  int made = emit_vis_refusal_guard(c, id, &refuse) && emit_root_reopen_call_plain(c, id, &call, nt, recv, p->owner_ci, p->mi);
  if (held) view_unbind(mark);
  if (!made) {
    free(call.p); free(refuse.p);
    return 0;
  }
  /* (the refusal raises and never answers: it runs for its effect ahead of the call, whose value and C type the
     expression keeps; as a conditional's arm its dead value, a NULL behind a comma, would give the expression the
     type void * and the slot would read the call's handle as bytes) */
  buf_puts(b, "((");
  emit_vis_cell_eq(c, g, SP_VIS_PRIVATE, b);
  buf_printf(b, " ? (void)%s : (void)0), %s)", refuse.p, call.p);
  free(call.p); free(refuse.p);
  return 1;
}

/* A program's method mi on a root class ci (NilClass, Numeric or Object)
   that call id runs on recv, which any receiver the lookup reaches the root
   for takes: the owner picks how the receiver is passed (nil carries
   nothing, Numeric's and Object's self is boxed). A yielding one goes
   through its proc form (#5779), with the call's block or without one: it
   has no symbol of its own, being spliced where it can. */
int emit_root_reopen_call(Compiler *c, int id, Buf *b, const NodeTable *nt, int recv, int ci, int mi) {
  const CallPlan p = cplan_user(c, id);
  return p.mi == mi && p.vis_cell && emit_vis_cell_call(c, id, &p, b, nt, recv) ? 1 : emit_root_reopen_call_plain(c, id, b, nt, recv, ci, mi);
}
static int emit_root_reopen_call_plain(Compiler *c, int id, Buf *b, const NodeTable *nt, int recv, int ci, int mi) {
  if (emit_reopen_block_call(c, id, recv, mi, NULL, b)) return 1;
  if (g_plan_check) ucall_observe(c, id, mi, ci, 0);
  /* a top-level def takes no self: the receiver runs for its effect, then the call */
  int top = c->scopes[mi].class_id < 0;
  if (!top && ci == comp_core_class(c, CORE_NILCLASS)) {
    /* (self is the `int self` the bool reopens take) */
    int wrap_b = call_reads_ret_bytes(c, id, mi);
    if (wrap_b) buf_puts(b, "sp_strbuf_read(");
    buf_printf(b, "((void)("); emit_expr_for_effect(c, recv, b);
    buf_printf(b, "), %s(0", mc_method(c, &c->scopes[mi]));
    emit_args_filled(c, mi, nt_ref(nt, id, "arguments"), ", ", b);
    emit_trailing_blk_arg(c, &c->scopes[mi], id, -1, b);
    buf_puts(b, "))");
    if (wrap_b) buf_puts(b, ")");
    return 1;
  }
  if (!top && ci == comp_core_class(c, CORE_NUMERIC)) {
    int wrap_b = call_reads_ret_bytes(c, id, mi);
    if (wrap_b) buf_puts(b, "sp_strbuf_read(");
    size_t at = b->len;
    buf_printf(b, "%s(", mc_method(c, &c->scopes[mi]));
    int open = emit_reopen_recv_in_order(c, id, mi, recv, 1, NULL, at, b);
    /* (a method whose yield is lowered to a block parameter takes the call's block, or NULL, as the other roots'
       calls pass it) */
    emit_trailing_blk_arg(c, &c->scopes[mi], id, -1, b);
    buf_puts(b, open ? "); })" : ")");
    if (wrap_b) buf_puts(b, ")");
    return 1;
  }
  /* a method with no value (it raises, or ends in a void call) where the
     site's slot wants one: nil in that slot's type */
  Repr want_repr = repr_of(c, id);
  TyKind want3 = want_repr.as_ty;
  int want3_h = want3 == TY_STRING && (native_handle_wanted(c, id) || call_lifted_reads_bytes(c, id));
  int void3 = method_is_void(&c->scopes[mi]) && !ty_is_nil_void_or_unknown(want3);
  /* (nor has one whose answer no one gets, and the slot, typed from the receiver's own class, may not hold it: a
     statement's, `room.start(now) if starts` beside Object's own start, or one whose count is an ArgumentError) */
  if (!void3 && want_repr.kind == RK_PTR && ty_is_object(want3) && repr_method_ret_ty(&c->scopes[mi]) != want3 &&
      (vp_dropped(nt, comp_parent_map(c), id) || !method_takes_call_args(c, &c->scopes[mi], id))) void3 = 1;
  if (void3) buf_puts(b, "(");
  Buf call = {0};
  if (top) {
    emit_top_recv_effect(c, recv);
    emit_method_call_mi(c, id, mi, &call);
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
  /* a plain Integer or Float where the slot holds its nil beside it (an
     Object `<=>` on a class without one, which the inference lets be nil) */
  else if (want_repr.kind == RK_OPT && oint_kind(want3) && repr_method_ret_ty(&c->scopes[mi]) == want3)
    buf_printf(b, "%s(%s)", oint_of(want3), call.p);
  else emit_text_conversion(c, id, repr_of_ret(c, &c->scopes[mi]), repr_rendered(c, want_repr.kind == RK_BOXED ? TY_POLY : want3, want_repr.kind == RK_BOXED ? 0 : want3_h), CO_HOLD, call.p, "an Object method result", b);
  free(call.p);
  if (void3) buf_printf(b, ", %s)", want_repr.kind == RK_BOXED ? "sp_box_nil()" : want3_h ? "NULL" : default_value_from_compiler(c, want3));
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
          pl.owner_ci == comp_core_class(c, CORE_RANDOM) &&
          !runs_before_each_def(c, id, pl.owner_ci, name)) {
        int mi = pl.mi, ci = pl.owner_ci;
        if (emit_reopen_block_call(c, id, recv, mi, NULL, b)) return 1;
        if (g_plan_check) ucall_observe(c, id, mi, ci, 0);
        int wrap_b = call_reads_ret_bytes(c, id, mi);
        if (wrap_b) buf_puts(b, "sp_strbuf_read(");
        size_t at = b->len;
        buf_puts(b, mc_method(c, &c->scopes[mi]));
        buf_puts(b, "(");
        int open = emit_reopen_recv_args(c, id, mi, recv, 0, NULL, at, b);
        emit_trailing_blk_arg(c, &c->scopes[mi], id, -1, b);
        buf_puts(b, open ? "); })" : ")");
        if (wrap_b) buf_puts(b, ")");
        return 1;
      }
    }
    int oc_cn = -1;
    switch (rt) {
    case TY_STRING: case TY_INT:
    case TY_FLOAT: case TY_SYMBOL: case TY_RANGE:
    case TY_TIME: case TY_THREAD: case TY_FIBER:
    case TY_ENUMERATOR: case TY_IO: case TY_CLASS: case TY_MATCHDATA: case TY_PROC: case TY_REGEX:
      oc_cn = core_of_type(rt); break;
    case TY_CURRY:
      oc_cn = CORE_PROC; break;
    /* (a Range of Strings or Floats, where the reopening's methods take self boxed) */
    case TY_STR_RANGE: case TY_FLOAT_RANGE: case TY_TIME_RANGE: case TY_OBJ_RANGE:
      if (g_range_self_boxed && ty_range_boxed_kind(rt)) oc_cn = CORE_RANGE;
      break;
    default: break;
    }
    if (oc_cn >= 0) {
      int oc_ci = rt == TY_IO ? io_reopen_class(c, id, name) : comp_core_class(c, oc_cn);
      if (oc_ci >= 0) {
        int oc_mi = cplan_method_target(c, id, oc_ci, name, 0, NULL);
        /* (a def of Object is not class Proc's: the fallback below weighs it
           against Proc's own, as the inference does) */
        if (oc_mi >= 0 && oc_cn == CORE_PROC && c->scopes[oc_mi].class_id != oc_ci &&
            (!comp_proc_method_redefined(c, name) || comp_proc_call_runs_itself(c, id, name))) oc_mi = -1;
        if (oc_mi >= 0 && rt == TY_IO) { emit_io_reopen_call(c, id, recv, name, b); return 1; }
        if (oc_mi >= 0) {
          if (core_reopen_calls_proc_form(oc_cn) && emit_reopen_block_call(c, id, recv, oc_mi, NULL, b)) return 1;
          if (g_plan_check) ucall_observe(c, id, oc_mi, oc_ci, 0);
          int wrap_b = call_reads_ret_bytes(c, id, oc_mi);
          if (wrap_b) buf_puts(b, "sp_strbuf_read(");
          size_t at = b->len;
          /* the method's own name: an alias's call names the method it
             resolved to */
          buf_printf(b, "%s(", mc_method(c, &c->scopes[oc_mi]));
          int open = emit_reopen_recv_args(c, id, oc_mi, recv, 0, NULL, at, b);
          /* a method taking `&block` takes the call's block, or NULL (#7200) */
          emit_callee_block_arg(c, id, &c->scopes[oc_mi], b);
          buf_puts(b, open ? "); })" : ")");
          if (wrap_b) buf_puts(b, ")");
          return 1;
        }
      }
    }
    /* Hash reopening: any hash-typed receiver -> box to sp_RbVal */
    if (ty_is_hash(rt)) {
      int hc_ci = comp_core_class(c, CORE_HASH);
      int hc_mi = cplan_core_method(c, id, CORE_HASH, name);
      if (hc_mi >= 0 && emit_reopen_block_call(c, id, recv, hc_mi, NULL, b)) return 1;
      if (hc_mi >= 0) {
        if (g_plan_check) ucall_observe(c, id, hc_mi, hc_ci, 0);
        int wrap_b = call_reads_ret_bytes(c, id, hc_mi);
        if (wrap_b) buf_puts(b, "sp_strbuf_read(");
        size_t at = b->len;
        buf_printf(b, "%s(", mc_method(c, &c->scopes[hc_mi]));
        int open = emit_reopen_recv_args(c, id, hc_mi, recv, 1, NULL, at, b);
        emit_trailing_blk_arg(c, &c->scopes[hc_mi], id, -1, b);
        buf_puts(b, open ? "); })" : ")");
        if (wrap_b) buf_puts(b, ")");
        return 1;
      }
    }
    /* NilClass methods on a receiver known to be nil, and Numeric's on an
       Integer / Float receiver whose own reopen (above) did not answer (the
       inference twin has typed it) */
    if (rt == TY_NIL || cplan_numeric_reach(c, id, rt, name)) {
      int rc_ci = comp_core_class(c, rt == TY_NIL ? CORE_NILCLASS : CORE_NUMERIC);
      int rc_mi = cplan_core_method(c, id, rt == TY_NIL ? CORE_NILCLASS : CORE_NUMERIC, name);
      if (rc_mi >= 0) return emit_root_reopen_call(c, id, b, nt, recv, rc_ci, rc_mi);
    }
    /* Array reopening: any array-typed receiver -> box to sp_RbVal */
    if (ty_is_array(rt)) {
      int oc_ci2 = comp_core_class(c, CORE_ARRAY);
      if (oc_ci2 >= 0) {
        int oc_mi2 = cplan_core_method(c, id, CORE_ARRAY, name);
        if (oc_mi2 >= 0) {
          const char *box_fn = (rt == TY_INT_ARRAY) ? "sp_box_int_array" :
                               (rt == TY_STR_ARRAY) ? "sp_box_str_array" :
                               (rt == TY_FLOAT_ARRAY) ? "sp_box_float_array" : "sp_box_poly_array";
          if (emit_reopen_block_call(c, id, recv, oc_mi2, box_fn, b)) return 1;
          int wrap_b = call_reads_ret_bytes(c, id, oc_mi2);
          if (wrap_b) buf_puts(b, "sp_strbuf_read(");
          size_t at = b->len;
          buf_printf(b, "%s(", mc_method(c, &c->scopes[oc_mi2]));
          int open = emit_reopen_recv_args(c, id, oc_mi2, recv, 1, box_fn, at, b);
          emit_trailing_blk_arg(c, &c->scopes[oc_mi2], id, -1, b);
          buf_puts(b, open ? "); })" : ")");
          if (wrap_b) buf_puts(b, ")");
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
        /* (unplanned, not a name the receiver's builtin class or one ahead
           of Object answers: Integer's own <=> takes `1 <=> obj`, as the
           plan's cplan_root_reopen reads the lookup) */
        const char *bcn = rt == TY_PROC || rt == TY_CURRY ? "Proc" : builtin_class_of_type(rt);
        int builtin_first = !planned && bcn && builtin_answers_ahead_of(bcn, name, core_class_name(CORE_OBJECT)) &&
                            !((rt == TY_PROC || rt == TY_CURRY) && comp_proc_method_redefined(c, name) &&
                              !comp_proc_call_runs_itself(c, id, name));
        /* (nor past an undef on the receiver's class below Object) */
        if (!planned && ty_is_object(rt) && cplan_undef_stops_object(c, id, ty_object_class(rt), name)) builtin_first = 1;
        int oc_mi3 = planned ? pl.mi : builtin_first ? -1 : cplan_core_method(c, id, CORE_OBJECT, name);
        /* (the values Object's method answers were taken ahead of this default) */
        if (g_arm.root_split == id + 1) { planned = 0; oc_mi3 = -1; }
        if (!planned && oc_mi3 >= 0 && root_guard_marked(c, name)) {
          if (ty_is_object(rt)) {
            if (!cplan_root_guard_admits_class(c, ty_object_class(rt), name)) oc_mi3 = -1;
          }
          else if (rt != TY_POLY && rt != TY_UNKNOWN) {
            const char *gcls = bcn ? bcn : root_receiver_class(rt);
            if (!gcls || !root_guard_admits(c, oc_ci3, name, gcls)) oc_mi3 = -1;
          }
        }
        if (g_plan_check && planned) cplan_served("object-fallback");
        if (oc_mi3 >= 0) return emit_root_reopen_call(c, id, b, nt, recv, oc_ci3, oc_mi3);
      }
    }
  }
  return 0;
}

/* Does the program def an instance method `name` in class k or a class
   above it? */
static int program_def_on_chain(Compiler *c, int k, const char *name) {
  for (int s = 1; s < c->nscopes; s++) {
    const Scope *sc = &c->scopes[s];
    if (sc->is_cmethod || sc->class_id < 0 || !sc->name || !sp_streq(sc->name, name) || sc->def_node < 0) continue;
    if (sc->class_id == k || is_descendant(c, k, sc->class_id)) return 1;
  }
  return 0;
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
    int dispatch_cid = implicit_self_dispatch_cid(c, id, self);
    /* in a class method self is the class: its instances' methods are not
       its own, only one Object or Module gives every class */
    if (dispatch_cid >= 0 && self->is_cmethod && g_cg.self.ie_class_id < 0 &&
        comp_class_self_inst_mi(c, id, dispatch_cid, name) < 0)
      dispatch_cid = -1;
    if (dispatch_cid >= 0) {
      /* an undef of the name on self's chain that stops the call where it
         runs, with no subclass of its own of the name: the raise, as an
         explicit self's call has it (emit_object_call); only for a method
         the program defines on the chain (a builtin's, Enumerable#first,
         keeps its own route, which runs it where the undef has not) */
      if (!self->is_cmethod && g_cg.self.ie_class_id < 0 && g_cg.self.self && !cplan_pinned(c, id) &&
          !comp_class_is_module(c, &c->classes[dispatch_cid])) {
        int und = cplan_undef_at(c, id, dispatch_cid, name);
        if ((und > 0 || (und < 0 && cplan_undef_stops(c, id, dispatch_cid, name))) && (program_def_on_chain(c, dispatch_cid, name) || cplan_enum_undefined(c, id, dispatch_cid, name)) &&
            implicit_self_plan(c, id, dispatch_cid).dispatch < CP_SWITCH && emit_self_undef_raise(c, id, b)) return 1;
      }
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
        emit_dispatch(c, dispatch_cid, name, g_cg.self.self, nt_ref(nt, id, "arguments"), nt_ref(nt, id, "block"), b);
        return 1;
      }
      /* A reopened Object's method is every object's: a bare call to it from
         an instance method -- activesupport's `acts_like?(:time)` inside
         DateAndTime::Zones#in_time_zone, copied into Date and Time -- reaches
         it with self as the receiver, boxed the way the explicit `obj.m`
         fallback boxes its receiver. Only inlining served it before; the
         method body itself raised NoMethodError. (Not a self whose chain
         does not reach Object, a blank slate's: cplan_self_reaches_object.) */
      if (mi < 0 && !self->is_cmethod && nt_ref(nt, id, "block") < 0 && g_cg.self.self && cplan_self_reaches_object(c, dispatch_cid)) {
        int oc = comp_core_class(c, CORE_OBJECT);
        int omi = oc >= 0 && oc != dispatch_cid && cplan_root_guard_admits_class(c, dispatch_cid, name)
                  ? cplan_core_method(c, id, CORE_OBJECT, name) : -1;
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
            if (ty_is_object(st)) { buf_printf(b, "sp_box_obj(%s, ", g_cg.self.self); arysub_box_id(c, st, b); buf_puts(b, ")"); }
            else emit_boxed_repr(c, repr_rendered(c, st, st == TY_STRING && repr_self_kind_for(c, dispatch_cid, (int)(self - c->scopes)) == SA_SELF_STRBUF), g_cg.self.self, b);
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
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !is_method_defined_query(nm)) continue;
    int an; const int *av = nt_call_args(nt, id, &an);
    if (an < 1 || !av) continue;
    if (!refl_md_literal_call(nt, nt_ref(nt, id, "receiver"), av[0])) return 1;
  }
  /* (an undef_method or remove_method by a run-time name reads the table: dedit_edit_call) */
  return dedit_edit_used(c);
}

static void md_name_note(void *ud, const char *name);
/* Render only the differences from the shared table. A class value
   needs a receiver test as well as a name test at a known load point. */
typedef struct { Compiler *c; Buf *out; const char *cv, *key; int inherit, n; } MdQuery;
static void md_query_arm(void *ud, const char *name, int chain, const CplanPresArm *arm) {
  MdQuery *q = ud;
  q->n++;
  if (q->key) buf_printf(q->out, "!sp_class_sclass_p(%s) && %s == %d && ", q->cv, q->key, arm->cls);
  if (q->inherit < 0) buf_printf(q->out, "%s_md_inherit && ", chain ? "" : "!");
  buf_puts(q->out, "sp_str_eq_cstr(_md_name, \"");
  emit_c_escaped(q->out, name);
  buf_puts(q->out, "\") ? ");
  emit_presence_answer(q->c, arm, q->out);
  buf_puts(q->out, " : ");
}
static int md_site_vis_arms(Compiler *c, int id, int recv, int inherit, int mask, const char *cv, Buf *out) {
  int once = cplan_runs_once(c, id);
  int fixed = recv >= 0 && nt_is_const_ref_kind(nt_kind(c->nt, recv));
  int first = fixed ? const_node_class_index(c, recv) : 0;
  if (first < 0 || first >= c->nclasses) return 0;
  char key[64];
  MdQuery q = { c, out, cv, fixed ? NULL : class_value_key(c, -1, cv, key, sizeof key), inherit, 0 };
  /* (the cells first, where a version's may not have run where the query does: once too, where the record's
     answer at the point is unsure, a def in a block that may run no time) */
  cplan_method_query_cells(c, id, inherit, mask, md_query_arm, &q);
  if (!once && !fixed) return q.n;
  for (int ci = first; ci < (fixed ? first + 1 : c->nclasses); ci++) {
    ReflNames rn = {0};
    cplan_method_query_names(c, id, ci, md_name_note, &rn);
    for (int i = 0; i < rn.n; i++) {
      for (int chain = 0; chain <= 1; chain++) {
        if (inherit >= 0 && chain != inherit) continue;
        int answer = cplan_method_query_override(c, id, ci, rn.v[i], chain, mask, once);
        if (answer < 0) continue;
        CplanPresArm arm;
        arm.cls = ci;
        arm.ans = answer;
        md_query_arm(&q, rn.v[i], chain, &arm);
      }
    }
    refl_free(&rn);
  }
  return q.n;
}

/* sp_refl_method_defined(klass, name, mask, inherit, site_answer): what the literal
   method_defined? branch answers at compile time, as a table per class.
   mask: 1 public, 2 protected, 4 private. */
/* a name of a class's chain, the reflection table's candidate */
static void md_name_note(void *ud, const char *name) {
  refl_note(ud, name, 0);
}
/* (a conversion's method_missing helper, desugar_conv_method_missing, has no row: each class would be asked for it.
   A define_method of the program's own by such a name keeps its row) */
typedef struct { Compiler *c; ReflNames *rn; } MdTableNames;
static void md_table_name_note(void *ud, const char *name) {
  MdTableNames *t = ud;
  if (name && !(strncmp(name, "__mmc ", 6) == 0 && name_is_synth_method(t->c, name))) refl_note(t->rn, name, 0);
}
/* The names the table's callers may ask: every call of the family the table
   answers (refl_md_dynamic_used's) names its method by a literal, its
   receiver perhaps the run time's alone (`v.class.private_method_defined?(:to_ary)`,
   Enumerable#flat_map's); 0 where one names it by a value. A call on a
   constant counts too, which the table may answer once it is written. The
   literal names are collected into out in both cases. */
static int refl_md_asked_names(Compiler *c, ReflNames *out) {
  const NodeTable *nt = c->nt;
  int all = 1;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !is_method_defined_query(nm)) continue;
    int an; const int *av = nt_call_args(nt, id, &an);
    if (an < 1 || !av) continue;
    const char *lit = vis_arg_name(nt, av[0]);
    if (!lit) { all = 0; continue; }
    refl_note(out, lit, 0);
  }
  /* (an undef_method or remove_method by a run-time name asks the table of its name: dedit_edit_call) */
  return all && !dedit_edit_used(c);
}
/* Is m among r's names? */
static int refl_names_has(const ReflNames *r, const char *m) {
  return refl_find(r, m) >= 0;
}
/* The names class k's chain answers for the table: its methods', those a word of the chain alone gives an entry of
   its own (`private :inspect`, the builtin's), and those the chain undefines */
static void refl_md_chain_names(Compiler *c, int k, CplanNameFn fn, void *ud) {
  cplan_chain_names(c, k, fn, ud);
  for (int p = k; p >= 0; p = c->classes[p].parent)
    for (int j = 0; j < c->classes[p].nvis; j++)
      if (elab_own_word_entry(c, p, c->classes[p].vis_names[j]) != ELAB_NO) fn(ud, c->classes[p].vis_names[j]);
  for (int p = k; p >= 0; p = c->classes[p].parent)
    for (int j = 0; j < c->classes[p].nundefs; j++) fn(ud, c->classes[p].undefs[j]);
}
/* The names the table holds rows for (emit_refl_method_defined), into rn; the names its callers ask, into asked,
   where every caller names its method by a literal (the return is 1), which the caller frees */
static int refl_md_table_names(Compiler *c, ReflNames *rn, ReflNames *asked) {
  int only = refl_md_asked_names(c, asked);
  MdTableNames tn = { c, rn };
  for (int s = 0; s < c->nscopes; s++)
    if (c->scopes[s].name && c->scopes[s].class_id >= 0) md_table_name_note(&tn, c->scopes[s].name);
  for (int k = 0; k < c->nclasses; k++) refl_md_chain_names(c, k, md_table_name_note, &tn);
  for (int i = 0; i < c->n_native_methods; i++)
    if (c->native_methods[i].kind == 0) refl_note(rn, c->native_methods[i].name, 0);
  if (only) {
    ReflNames all = *rn;
    memset(rn, 0, sizeof *rn);
    for (int i = 0; i < all.n; i++)
      if (refl_names_has(asked, all.v[i])) refl_note(rn, all.v[i], all.show[i]);
    refl_free(&all);
  }
  return only;
}
/* The table names (emit_refl_method_defined) by an open-addressed index, and
   which of them class k's chain may answer (cplan_chain_names): a name no
   entry of k's chain holds has no presence there, and is not asked. Asking
   every class for every name filled the call plan's pair memo with classes
   x names entries, most of them a class and a name of another class. */
typedef struct { char **names; int *slot; unsigned mask; int *mark; int stamp; } MdChain;
static unsigned md_name_hash(const char *s) {
  unsigned h = 2166136261u;
  while (*s) h = (h ^ (unsigned char)*s++) * 16777619u;
  return h;
}
static int md_name_find(const MdChain *m, const char *name) {
  for (unsigned h = md_name_hash(name) & m->mask; m->slot[h] >= 0; h = (h + 1) & m->mask)
    if (sp_streq(m->names[m->slot[h]], name)) return m->slot[h];
  return -1;
}
static void md_chain_mark(void *ud, const char *name) {
  MdChain *m = ud;
  int i = name ? md_name_find(m, name) : -1;
  if (i >= 0) m->mark[i] = m->stamp;
}
/* md_chain_index: the index of the nn table names into m (freed by md_chain_free) */
static void md_chain_index(MdChain *m, char **names, int nn) {
  unsigned cap = 16;
  while (cap < (unsigned)nn * 2u) cap *= 2;
  m->names = names;
  m->mask = cap - 1;
  m->slot = sp_xmalloc(sizeof(int) * cap);
  m->mark = sp_xcalloc((size_t)nn + 1, sizeof(int));
  m->stamp = 0;
  for (unsigned i = 0; i < cap; i++) m->slot[i] = -1;
  for (int i = 0; i < nn; i++) {
    unsigned h = md_name_hash(names[i]) & m->mask;
    while (m->slot[h] >= 0) h = (h + 1) & m->mask;
    m->slot[h] = i;
  }
}
static void md_chain_free(MdChain *m) {
  free(m->slot);
  free(m->mark);
}
/* Marks the names class k's chain may answer (a native class: every name, its bindings asked by name) */
static void md_chain_class(Compiler *c, MdChain *m, int k) {
  m->stamp = k + 1;
  if (c->classes[k].is_native_class) return;
  refl_md_chain_names(c, k, md_chain_mark, m);
}
static int md_chain_has(Compiler *c, const MdChain *m, int k, int i) {
  return c->classes[k].is_native_class || m->mark[i] == k + 1;
}
/* The rows of Kernel's functions for class k: private methods of every class under Object (a module has none),
   except where a word on k's chain undefines one or opens it (`public :putc`), which answers as it says. A
   function the program defines on the chain has its row among the names'. Only the names the callers ask
   (asked; NULL where one asks by a value). The count of rows. */
static int refl_md_kernel_rows(Compiler *c, int k, const ReflNames *asked, Buf *rows) {
  if (comp_class_is_module(c, &c->classes[k]) || !cplan_self_reaches_object(c, k)) return 0;
  int n = 0;
  for (int i = 0; kernel_private_method_at(i); i++) {
    const char *kn = kernel_private_method_at(i);
    if (asked && !refl_names_has(asked, kn)) continue;
    int at = -1, v = cplan_method_vis(c, -1, k, kn, 0, &at), undef = cplan_undefined(c, k, 0, kn);
    CplanPresence pr;
    cplan_table_presence(c, k, 0, kn, &pr);
    if (pr.table) continue;
    n++;
    if (!undef && at < 0) {
      /* (the function itself: one row per name asked, or one for them all) */
      if (asked) buf_printf(rows, "      if (inherit && (mask & 4) && !strcmp(name, \"%s\")) return 1;\n", kn);
      continue;
    }
    buf_printf(rows, "      if (!strcmp(name, \"%s\")) return ", kn);
    if (undef) buf_puts(rows, "0;\n");
    else buf_printf(rows, "(inherit || %d) && (%d & mask) != 0;\n", at == k && cplan_method_query_local(c, k, kn), core_bit_of_vis(v));
  }
  if (asked) return n;
  buf_puts(rows, "      if (inherit && (mask & 4) && sp_nomethod_kernel_private(name)) return 1;\n");
  return 1;
}
/* The rows of the Kernel module itself (kci its class, -1 where the program
   gives it none): a reopened Kernel's defs, which desugar_kernel_reopen
   hoists to main and copies into Object, so that no table of Kernel's holds
   them, at the visibility the program gives them; and Kernel's private
   functions. Both are Kernel's own methods, with inherit or without. Only
   the names the callers ask (asked; NULL where one asks by a value). The
   count of rows. */
/* cplan_table_vis_cells, of the class cls's chain takes the method from too (cplan_body_word_class) */
static int refl_table_cells(Compiler *c, int cls, const char *qm, const LocalVar **gv, const LocalVar **gw) {
  if (cplan_table_vis_cells(c, cls, qm, gv, gw)) return 1;
  int o = cplan_body_word_class(c, cls, qm);
  return o >= 0 && o != cls && cplan_table_vis_cells(c, o, qm, gv, gw);
}
/* The visibility bits (core_bit_of_vis) a reflection row answers for cls's instance method qm: bits, or where the
   run tells its visibility (cplan_table_vis_cells), its cells', bits while no version is live */
static void refl_vis_bits(Compiler *c, int cls, const char *qm, int bits, Buf *rows) {
  const LocalVar *gv = NULL, *gw = NULL;
  if (!refl_table_cells(c, cls, qm, &gv, &gw)) { buf_printf(rows, "%d", bits); return; }
  buf_puts(rows, "((");
  emit_vis_cell_eq(c, gv, 1, rows);
  buf_puts(rows, ") ? ((");
  emit_vis_cell_eq(c, gw, SP_VIS_PRIVATE, rows);
  buf_puts(rows, ") ? 4 : (");
  emit_vis_cell_eq(c, gw, SP_VIS_PROTECTED, rows);
  buf_printf(rows, ") ? 2 : 1) : %d)", bits);
}
static int refl_md_kernel_module_rows(Compiler *c, int kci, char **names, int nn, const ReflNames *asked, Buf *rows) {
  int oc = comp_core_class(c, CORE_OBJECT), n = 0;
  for (int i = 0; i < nn && oc >= 0; i++) {
    const char *qm = names[i];
    if (!cplan_kernel_def(c, qm) || call_target(c, -1, oc, qm, CT_OWN, NULL) < 0) continue;
    int stable = elab_kernel_def_vis_at(c, -1, qm);
    int vis = core_bit_of_vis(stable >= 0 ? stable : cplan_program_method_vis(c, -1, oc, qm, 0));
    if (vis < 0) continue;
    buf_puts(rows, "      if (!strcmp(name, \"");
    emit_c_escaped(rows, qm);
    buf_puts(rows, "\")) return (");
    refl_vis_bits(c, oc, qm, vis, rows);
    buf_puts(rows, " & mask) != 0;\n");
    n++;
  }
  /* An unopened Kernel has its own entry in the core table. */
  if (kci < 0) return n;
  /* (a function an undef takes away answers false; asked by a value, the run time's list answers the others) */
  for (int i = 0; kernel_private_method_at(i); i++) {
    const char *kn = kernel_private_method_at(i);
    if ((asked && !refl_names_has(asked, kn)) || cplan_kernel_def(c, kn)) continue;
    int undef = kci >= 0 && cplan_undefined(c, kci, 0, kn);
    if (!undef && !asked) continue;
    buf_printf(rows, "      if (!strcmp(name, \"%s\")) return %s;\n", kn, undef ? "0" : "(mask & 4) != 0");
    n++;
  }
  if (!asked) {
    buf_puts(rows, "      if ((mask & 4) && sp_nomethod_kernel_private(name)) return 1;\n");
    n++;
  }
  return n;
}
/* (a name of main's whose row reads the def's version cells: its callers run before the def and after it, or where
   only the run tells) */
enum { MD_TOP_CELLS = 8 };
/* main's defs (a top-level def, Object's own method) the family's callers name by a literal, with the visibility
   main's record gives each where its callers run (in td's show), where they all agree on one; with kernel, a
   reopened Kernel's defs instead (desugar_kernel_reopen hoists them to main), Kernel's methods, at the visibility
   their own versions give them there (elab_kernel_def_vis_at) */
/* (is qm one of main's methods: a top-level def, or an alias main's table holds, `alias m2 hash`) */
static int refl_md_main_has(Compiler *c, const char *qm) {
  if (call_target(c, -1, -1, qm, CT_TOP, NULL) >= 0) return 1;
  CplanPresence pr;
  return c->toplevel_class >= 0 && (cplan_table_presence(c, c->toplevel_class, 0, qm, &pr), pr.table);
}
static void refl_md_top_defs(Compiler *c, int kernel, ReflNames *td, char **names, int nn) {
  int oc = comp_core_class(c, CORE_OBJECT);
  const NodeTable *nt = c->nt;
  memset(td, 0, sizeof *td);
  ReflNames off = {0};   /* (names whose callers disagree or that the record cannot tell, with no cells to read, or
                            that are none of main's, or that are the compiler's own) */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!method_defined_vis_mask(nm ? nm : "")) continue;
    int an; const int *av = nt_call_args(nt, id, &an);
    if (an < 1 || !av) continue;
    /* (a caller naming its method by a value may ask any of the table's names) */
    int lit = nt_kind(nt, av[0]) == NK_SymbolNode;
    for (int ni = 0; ni < (lit ? 1 : nn + c->nscopes); ni++) {
    const char *qm = lit ? nt_str(nt, av[0], "value") : ni < nn ? names[ni] :
                     c->scopes[ni - nn].class_id < 0 && c->scopes[ni - nn].def_node >= 0 ? c->scopes[ni - nn].name : NULL;
    if (!qm || refl_names_has(&off, qm)) continue;
    if (name_is_synth_method(c, qm) || !cplan_kernel_def(c, qm) != !kernel || !refl_md_main_has(c, qm)) { refl_note(&off, qm, 0); continue; }
    int v = -1;
    CplanCells cs;
    if (!kernel) v = cplan_main_def_bits(c, id, qm);
    else {
      int kv = elab_kernel_def_vis_at(c, id, qm);
      if (kv < 0 && oc >= 0 && call_target(c, -1, oc, qm, CT_OWN, NULL) >= 0) kv = cplan_program_method_vis(c, id, oc, qm, 0);
      v = kv >= 0 ? core_bit_of_vis(kv) : -1;
    }
    int i = refl_find(td, qm);
    if (i >= 0 && td->show[i] == MD_TOP_CELLS) continue;
    if ((v < 0 || (i >= 0 && td->show[i] != v)) && !kernel && cplan_main_def_cells(c, qm, &cs)) v = MD_TOP_CELLS;
    if (i >= 0 && v == MD_TOP_CELLS) { td->show[i] = MD_TOP_CELLS; continue; }
    if (v < 0 || (i >= 0 && td->show[i] != v)) {
      refl_note(&off, qm, 0);
      if (i >= 0) td->show[i] = 0;
      continue;
    }
    if (i < 0 && refl_note(td, qm, 0)) td->show[td->n - 1] = (unsigned char)v;
    }
  }
  refl_free(&off);
}
/* The calls the table answers, *n of them, the caller's to free */
static int *refl_md_callers(Compiler *c, int *n) {
  const NodeTable *nt = c->nt;
  int *ids = NULL, cap = 0;
  *n = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    int an; const int *av = nt_call_args(nt, id, &an);
    if (!nm || !is_method_defined_query(nm) || an < 1 || !av || refl_md_literal_call(nt, nt_ref(nt, id, "receiver"), av[0])) continue;
    SP_VEC_ENSURE(ids, cap, *n + 1, 8);
    ids[(*n)++] = id;
  }
  return ids;
}
/* What class k, whose chain undefines qm, answers every one of them: 1 the undef, -1 a def nearer than it; 0 where one
   may run before a version (cplan_undef_settled) */
static int refl_md_undef_settled(Compiler *c, int k, const char *qm, const int *ids, int n) {
  int ans = 0;
  for (int i = 0; i < n; i++) if (!(ans = cplan_undef_settled(c, ids[i], k, qm))) return 0;
  return ans;
}
static void md_cells_keep(Compiler *c, const CplanCells *cs, void (*keep)(Compiler *, const char *)) {
  for (int j = 0; j < cs->n; j++) {
    if (cs->cell[j][0]) keep(c, cs->cell[j]);
    if (cs->vis[j][0]) keep(c, cs->vis[j]);
  }
}
/* See codegen_call_arms.h. */
void refl_md_table_cells(Compiler *c, void (*keep)(Compiler *, const char *)) {
  if (!refl_md_dynamic_used(c)) return;
  ReflNames rn, asked;
  memset(&rn, 0, sizeof rn);
  memset(&asked, 0, sizeof asked);
  refl_md_table_names(c, &rn, &asked);
  refl_free(&asked);
  int ncallers;
  int *callers = refl_md_callers(c, &ncallers);
  MdChain mc;
  md_chain_index(&mc, rn.v, rn.n);
  for (int k = 0; k < c->nclasses; k++) {
    md_chain_class(c, &mc, k);
    for (int i = 0; i < rn.n; i++) {
      if (!md_chain_has(c, &mc, k, i)) continue;
      for (int own = 0; own < 2; own++) {
        CplanCells cs;
        if (cplan_guarded_presence(c, k, rn.v[i], own, &cs)) md_cells_keep(c, &cs, keep);
        else if (!own && cplan_undefined(c, k, 0, rn.v[i]) && !refl_md_undef_settled(c, k, rn.v[i], callers, ncallers) &&
                 cplan_undef_cells(c, k, rn.v[i], 0, &cs)) md_cells_keep(c, &cs, keep);
      }
    }
  }
  md_chain_free(&mc);
  free(callers);
  ReflNames td;
  refl_md_top_defs(c, 0, &td, rn.v, rn.n);
  for (int i = 0; i < td.n; i++) {
    CplanCells cs;
    if (td.show[i] == MD_TOP_CELLS && cplan_main_def_cells(c, td.v[i], &cs)) md_cells_keep(c, &cs, keep);
  }
  refl_free(&td);
  refl_free(&rn);
}
/* See codegen_call_arms.h. */
void refl_md_version_reads(Compiler *c, void (*read)(Compiler *, int cls, const char *name)) {
  if (!refl_md_dynamic_used(c)) return;
  ReflNames td;
  refl_md_top_defs(c, 0, &td, NULL, 0);
  for (int i = 0; i < td.n; i++) if (td.show[i] == MD_TOP_CELLS) read(c, -1, td.v[i]);
  refl_free(&td);
  int ncallers;
  int *callers = refl_md_callers(c, &ncallers);
  for (int k = 0; k < c->nclasses; k++)
    for (int p = k; p >= 0; p = c->classes[p].parent)
      for (int j = 0; j < c->classes[p].nundefs; j++) {
        const char *qm = c->classes[p].undefs[j];
        CplanCells cs;
        if (refl_md_undef_settled(c, k, qm, callers, ncallers) || !cplan_undef_cells(c, k, qm, 0, &cs)) continue;
        for (int o = k; o >= 0; o = c->classes[o].parent) read(c, o, qm);
      }
  free(callers);
}
/* The end of a row its versions' cells answer; with none live, the rows past it do */
static void emit_md_version_row(Compiler *c, CplanCells *cs, Buf *rows) {
  cs->els = -1;
  buf_puts(rows, "\")) { int _v = ");
  emit_guarded_presence(c, cs, rows);
  buf_puts(rows, "; if (_v >= 0) return (_v & mask) != 0; }\n");
}
/* main's defs' rows (refl_md_top_defs): where yes, each inherited at its visibility (the tail every class below Object reaches); else
   each false (a module's case, a blank slate's). The count of rows. */
static int refl_md_top_def_rows(Compiler *c, const ReflNames *td, int yes, Buf *rows) {
  int n = 0;
  for (int i = 0; i < td->n; i++) {
    CplanCells cs;
    if (!td->show[i] || (td->show[i] == MD_TOP_CELLS && (!cplan_main_def_cells(c, td->v[i], &cs) || !cplan_cells_testable(c, &cs)))) continue;
    n++;
    /* (the tail: a builtin module's value reaches it too, which has no Object above it;
       main's defs are Object's own, so Object answers them without inherit too: yes == 2) */
    if (yes == 2) {
      int oci = comp_core_class(c, CORE_OBJECT);
      if (oci >= 0)
        buf_printf(rows, "  if ((inherit || k.cls_id == %d || k.cls_id == %d) && !(sp_class_is_module_fn && sp_class_is_module_fn(k)) && !strcmp(name, \"",
                   builtin_class_id("Object"), oci);
      else
        buf_printf(rows, "  if ((inherit || k.cls_id == %d) && !(sp_class_is_module_fn && sp_class_is_module_fn(k)) && !strcmp(name, \"",
                   builtin_class_id("Object"));
    }
    else
      buf_puts(rows, yes ? "  if (inherit && !(sp_class_is_module_fn && sp_class_is_module_fn(k)) && !strcmp(name, \"" : "      if (!strcmp(name, \"");
    emit_c_escaped(rows, td->v[i]);
    if (yes && td->show[i] == MD_TOP_CELLS) emit_md_version_row(c, &cs, rows);
    else if (yes) {
      buf_puts(rows, "\")) return (");
      refl_vis_bits(c, comp_core_class(c, CORE_OBJECT), td->v[i], td->show[i], rows);
      buf_puts(rows, " & mask) != 0;\n");
    }
    else buf_puts(rows, "\")) return 0;\n");
  }
  return n;
}
/* The rows no run changes (a method's own visibility, no cell to read). A class with more than MD_ROWS_CODE of them
   has them as data, not a compare and a return each: a program of many classes that share their names has tens of
   thousands. (A few compares in line are quicker than the two lookups, so a class with few rows keeps them.) A name
   is its place among the table's names in byte order; a row is that place << 5 | its visibility's bit | 8 where the
   class has a def of its own | 16 where only a word gave it an entry (MD_OWN_*), a class's rows in the names' order.
   (A mask with 8 set asks for a def: what an alias, an undef or a remove by a run-time name acts on.) */
enum { MD_OWN_NONE, MD_OWN_DEF, MD_OWN_WORD };
#define MD_ROWS_CODE 16
typedef struct { unsigned *v; int n, cap; int *place; } MdRows;
static char **md_rows_names;   /* (qsort takes no argument of the caller's) */
static int md_rows_name_cmp(const void *a, const void *b) {
  return strcmp(md_rows_names[*(const int *)a], md_rows_names[*(const int *)b]);
}
static int md_rows_cmp(const void *a, const void *b) {
  unsigned x = *(const unsigned *)a, y = *(const unsigned *)b;
  return x < y ? -1 : x > y;
}
/* the places of the nn names, and the names in that order (order[place], the caller's) */
static int *md_rows_index(MdRows *r, char **names, int nn) {
  memset(r, 0, sizeof *r);
  int *order = sp_xmalloc(sizeof(int) * (size_t)(nn + 1));
  r->place = sp_xmalloc(sizeof(int) * (size_t)(nn + 1));
  for (int i = 0; i < nn; i++) order[i] = i;
  md_rows_names = names;
  qsort(order, (size_t)nn, sizeof *order, md_rows_name_cmp);
  md_rows_names = NULL;
  for (int i = 0; i < nn; i++) r->place[order[i]] = i;
  return order;
}
static void md_rows_add(MdRows *r, int name, int own, int vis) {
  SP_VEC_ENSURE(r->v, r->cap, r->n + 1, 256);
  r->v[r->n++] = (unsigned)r->place[name] << 5 | (own == MD_OWN_DEF ? 8u : own == MD_OWN_WORD ? 16u : 0u) | (unsigned)(vis & 7);
}
/* The rows from row0 on, class k's, in its case: the few as code, which leave the data, the many looked up there */
static void md_rows_case(MdRows *r, int row0, char **names, const int *order, Buf *b) {
  if (r->n - row0 > MD_ROWS_CODE) {
    qsort(r->v + row0, (size_t)(r->n - row0), sizeof *r->v, md_rows_cmp);
    buf_printf(b, "      if ((row = sp_refl_md_row(%d, %d, name, mask, inherit)) >= 0) return row;\n", row0, r->n);
    return;
  }
  for (int i = row0; i < r->n; i++) {
    buf_puts(b, "      if (!strcmp(name, \"");
    emit_c_escaped(b, names[order[r->v[i] >> 5]]);
    buf_printf(b, "\")) return (inherit || %s) && (%u & mask) != 0;\n", r->v[i] & 8 ? "1" : r->v[i] & 16 ? "!(mask & 8)" : "0", r->v[i] & 7);
  }
  r->n = row0;
}
/* The data and its two lookups, ahead of the function that reads them */
static void emit_md_rows(const MdRows *r, char **names, const int *order, int nn, Buf *b) {
  buf_printf(b, "static const char *const sp_refl_md_names[%d] = {", nn);
  for (int i = 0; i < nn; i++) {
    buf_puts(b, i % 8 ? " \"" : "\n  \"");
    emit_c_escaped(b, names[order[i]]);
    buf_puts(b, "\",");
  }
  buf_printf(b, "\n};\nstatic const unsigned sp_refl_md_rows[%d] = {", r->n);
  for (int i = 0; i < r->n; i++) buf_printf(b, "%s%u,", i % 16 ? "" : "\n  ", r->v[i]);
  buf_puts(b, "\n};\n");
  buf_printf(b, "static int sp_refl_md_name(const char *name) {\n"
                "  int lo = 0, hi = %d;\n"
                "  while (lo < hi) {\n"
                "    int mid = (lo + hi) / 2, d = (unsigned char)name[0] - (unsigned char)sp_refl_md_names[mid][0];\n"
                "    if (d == 0) d = strcmp(name, sp_refl_md_names[mid]);\n"
                "    if (d == 0) return mid;\n"
                "    if (d < 0) hi = mid;\n"
                "    else lo = mid + 1;\n"
                "  }\n"
                "  return -1;\n}\n", nn);
  /* (the rows lo to hi, one class's: 1 or 0, its answer; -1, no row of the name) */
  buf_puts(b, "static int sp_refl_md_row(int lo, int hi, const char *name, int mask, int inherit) {\n"
              "  int at = sp_refl_md_name(name);\n"
              "  if (at < 0) return -1;\n"
              "  while (lo < hi) {\n"
              "    int mid = (lo + hi) / 2;\n"
              "    unsigned row = sp_refl_md_rows[mid];\n"
              "    if ((int)(row >> 5) == at) return (inherit || (row & 8) || ((row & 16) && !(mask & 8))) && (row & 7 & (unsigned)mask) != 0;\n"
              "    if ((int)(row >> 5) > at) hi = mid;\n"
              "    else lo = mid + 1;\n"
              "  }\n"
              "  return -1;\n}\n");
}
/* Does an ancestor of root nearer than `to` have m in the runtime's table, or
   undefine it (Complex's clamp)? It decides then, and a farther reopened row
   must not answer. */
static int refl_md_nearer_defines(const char *root, const char *to, const char *m) {
  size_t l;
  for (const char *p = core_class_ancestors(root), *nx; p && p != to; p = nx) {
    nx = core_ancestor_step(p, &l);
    char name[128];
    if (l >= sizeof name) continue;
    memcpy(name, p, l);
    name[l] = 0;
    if (core_method_vis(name, m, 0, NULL) > 0 || core_method_undefined(name, m)) return 1;
  }
  return 0;
}
/* Rows for reopened builtin ancestors of root (below Object) so subclasses
   of a builtin see undef_method, visibility words, prepends and defs on
   reopened ancestors before falling back to the static core method table.
   With sure, none for a name a word or an undef of which a throw or a
   condition may skip (2: only those of Comparable and Enumerable). */
static int refl_md_builtin_anc_rows(Compiler *c, int k, const char *root, int sure, const ReflNames *asked, int only,
                                    const int *callers, int ncallers, Buf *rows) {
  int nrows = 0;
  ReflNames seen = {0};
  for (const char *p = core_class_ancestors(root); p; ) {
    size_t l;
    const char *nx = core_ancestor_step(p, &l);
    if (l == 6 && !memcmp(p, "Object", 6)) break;
    char aname[128];
    if (l < sizeof aname) {
      memcpy(aname, p, l);
      aname[l] = 0;
      int ac = comp_builtin_class_named(c, aname);
      if (ac >= 0 && ac != k) {
        ReflNames an = {0};
        cplan_chain_names(c, ac, md_name_note, &an);
        for (int j = 0; j < c->classes[ac].nvis; j++) refl_note(&an, c->classes[ac].vis_names[j], 0);
        for (int j = 0; j < c->classes[ac].nundefs; j++) refl_note(&an, c->classes[ac].undefs[j], 0);
        for (int i = 0; i < an.n; i++) {
          const char *qm = an.v[i];
          if ((only && !refl_names_has(asked, qm)) || refl_names_has(&seen, qm)) continue;
          if (name_is_synth_method(c, qm) || comp_method_is_private_helper(c, ac, qm)) continue;
          if (refl_md_nearer_defines(root, p, qm)) continue;
          if ((sure == 1 || (sure && comp_class_is_module(c, &c->classes[ac]))) && !elab_body_words_sure(c, ac, qm)) continue;
          CplanCells cs;
          if (cplan_guarded_presence(c, ac, qm, 0, &cs)) {
            buf_puts(rows, "      if (inherit && !strcmp(name, \"");
            emit_c_escaped(rows, qm);
            buf_puts(rows, "\")) return ((");
            emit_guarded_presence(c, &cs, rows);
            buf_puts(rows, ") & mask) != 0;\n");
            refl_note(&seen, qm, 0);
            nrows++;
            continue;
          }
          int settled = cplan_undefined(c, ac, 0, qm) ? refl_md_undef_settled(c, ac, qm, callers, ncallers) : -1;
          if (settled >= 0) {
            int cells = !settled && cplan_undef_cells(c, ac, qm, 0, &cs) && cplan_cells_testable(c, &cs);
            if (settled || cells) {
              buf_puts(rows, "      if (inherit && !strcmp(name, \"");
              emit_c_escaped(rows, qm);
              if (cells) {
                cs.els = -1;
                buf_puts(rows, "\")) { int _v = (");
                emit_guarded_presence(c, &cs, rows);
                buf_puts(rows, "); if (_v >= 0) return (_v & mask) != 0; }\n");
              } else buf_puts(rows, "\")) return 0;\n");
              refl_note(&seen, qm, 0);
              nrows++;
            }
            continue;
          }
          CplanPresence pr;
          cplan_table_presence(c, ac, 0, qm, &pr);
          int vis = -1;
          if (pr.table) {
            vis = core_bit_of_vis(pr.vis);
            if (vis < 0) vis = core_bit_of_vis(SP_VIS_PUBLIC);
          } else {
            int ev = refl_explicit_vis(&c->classes[ac], qm);
            if (ev > 0) vis = ev;
          }
          if (vis > 0) {
            buf_puts(rows, "      if (inherit && !strcmp(name, \"");
            emit_c_escaped(rows, qm);
            buf_puts(rows, "\")) return (");
            refl_vis_bits(c, ac, qm, vis, rows);
            buf_puts(rows, " & mask) != 0;\n");
            refl_note(&seen, qm, 0);
            nrows++;
          }
        }
        refl_free(&an);
      }
    }
    p = nx;
  }
  refl_free(&seen);
  return nrows;
}
/* The end of the case of a class k the program made with no Object above it, a module or a blank slate: Kernel's
   methods where it includes Kernel, BasicObject's for a blank slate, and none past them (the tail answers Object's).
   0 for any other class, and for a builtin's reopening, whose own methods the runtime's table has. */
static int refl_md_ends(Compiler *c, int k, Buf *rows) {
  const ClassInfo *ci = &c->classes[k];
  int mod = comp_class_is_module(c, (ClassInfo *)ci);
  if ((!mod && !class_is_blank_slate(c, k)) || k == comp_core_class(c, CORE_BASIC_OBJECT) || ci->is_native_class ||
      is_builtin_reopen(ci->name) || core_class_ancestors(ci->name)) return 0;
  const char *above[2] = { NULL, mod ? NULL : "BasicObject" };
  if (elab_class_includes_kernel(c, k)) above[0] = "Kernel";
  for (int i = 0; i < 2; i++)
    if (above[i])
      buf_printf(rows, "      if (inherit) { int _vo = 0; int _bv = sp_core_method_vis(\"%s\", name, 0, &_vo); "
                       "if (_bv > 0) return (_bv & mask) != 0; }\n", above[i]);
  buf_puts(rows, "      return 0;\n");
  return 1;
}
void emit_refl_method_defined(Compiler *c, Buf *b) {
  /* every name a method or attr accessor of any class carries; where every
     caller names its method by a literal, those names alone: a row of
     another name is one no caller reads. The cells the rows' guarded
     presences read are kept for them (refl_md_table_cells) */
  ReflNames rn, asked;
  memset(&rn, 0, sizeof rn);
  memset(&asked, 0, sizeof asked);
  int only = refl_md_table_names(c, &rn, &asked);
  char **names = rn.v;
  int nn = rn.n;
  /* (where an undef or remove by a run-time name edits the methods, the log's reader takes the name, emit_dedit_runtime) */
  int dedit = dedit_edit_used(c);
  if (dedit) buf_puts(b, "static int sp_refl_method_defined_log(sp_Class k, const char *name, int mask, int inherit, int site_answer);\n");
  /* (the function is written past the data its rows make) */
  Buf fn, *out = b;
  memset(&fn, 0, sizeof fn);
  b = &fn;
  MdRows mr;
  int *order = md_rows_index(&mr, names, nn);
  int kci = comp_core_class(c, CORE_KERNEL);
  ReflNames td, kd;
  refl_md_top_defs(c, 0, &td, names, nn);
  refl_md_top_defs(c, 1, &kd, names, nn);
  int ncallers;
  int *callers = refl_md_callers(c, &ncallers);
  MdChain mc;
  md_chain_index(&mc, names, nn);
  buf_puts(b, "  switch ("); emit_class_value_key(c, -1, "k", b); buf_puts(b, ") {\n");
  static const char *const init_hooks[4] = { "initialize", "initialize_copy", "initialize_clone", "initialize_dup" };
  for (int k = 0; k < c->nclasses; k++) {
    Buf rows; memset(&rows, 0, sizeof rows);
    int nrows = 0, row0 = mr.n;
    unsigned init_emitted = 0;
    md_chain_class(c, &mc, k);
    /* (a module's own module functions, ahead of the names its includes bring) */
    int nks = 0, *ks = comp_class_is_module(c, &c->classes[k]) ? comp_class_scopes(c, k, &nks) : NULL;
    for (int i = 0; i < nks; i++) {
      int mb = cplan_module_function_bits(c, k, ks[i]);
      if (mb < 0 || md_name_find(&mc, c->scopes[ks[i]].name) < 0) continue;
      buf_puts(&rows, "      if (!strcmp(name, \"");
      emit_c_escaped(&rows, c->scopes[ks[i]].name);
      buf_printf(&rows, "\")) return (%d & mask) != 0;\n", mb);
      nrows++;
    }
    free(ks);
    /* (the rows no run changes go here: past its module functions, and no other row names one of theirs) */
    size_t data_at = rows.len;
    for (int i = 0; i < nn; i++) {
      const char *qm = names[i];
      if (!md_chain_has(c, &mc, k, i)) continue;
      if (name_is_synth_method(c, qm) || comp_method_is_private_helper(c, k, qm)) continue;
      int hidx = -1;
      for (int h = 0; h < 4; h++) if (sp_streq(qm, init_hooks[h])) { hidx = h; break; }
      /* A guarded entry can still be live when the final table says undef. */
      CplanCells chain_cs, own_cs;
      if (cplan_guarded_presence(c, k, qm, 0, &chain_cs)) {
        buf_puts(&rows, "      if (!strcmp(name, \"");
        emit_c_escaped(&rows, qm);
        cplan_guarded_presence(c, k, qm, 1, &own_cs);
        buf_puts(&rows, "\")) return ((inherit ? ");
        emit_guarded_presence(c, &chain_cs, &rows);
        buf_puts(&rows, " : ");
        emit_guarded_presence(c, &own_cs, &rows);
        buf_puts(&rows, ") & mask) != 0;\n");
        nrows++;
        if (hidx >= 0) init_emitted |= (1u << hidx);
        continue;
      }
      int settled = cplan_undefined(c, k, 0, qm) ? refl_md_undef_settled(c, k, qm, callers, ncallers) : -1;
      if (settled >= 0) {
        /* (its row: the tail would go on to main's def or a builtin's method of the name. Where the undef may not have
           run, its versions' cells tell; with none to read, a main's def of the name does not answer) */
        CplanCells cs, ocs;
        int top = refl_find(&td, qm);
        int cells = !settled && cplan_undef_cells(c, k, qm, 0, &cs) && cplan_cells_testable(c, &cs);
        if (!settled && !cells && hidx < 0 && (top < 0 || !td.show[top])) continue;
        buf_puts(&rows, "      if (!strcmp(name, \"");
        emit_c_escaped(&rows, qm);
        if (cells) {
          int ocells = cplan_undef_cells(c, k, qm, 1, &ocs) && cplan_cells_testable(c, &ocs);
          cs.els = -1;
          buf_puts(&rows, "\")) { int _v = inherit ? (");
          emit_guarded_presence(c, &cs, &rows);
          buf_puts(&rows, ") : (");
          if (ocells) { ocs.els = -1; emit_guarded_presence(c, &ocs, &rows); }
          else buf_puts(&rows, "-1");
          buf_puts(&rows, "); if (_v >= 0) return (_v & mask) != 0; }\n");
        }
        else buf_puts(&rows, "\")) return 0;\n");
        nrows++;
        if (hidx >= 0) init_emitted |= (1u << hidx);
        continue;
      }
      CplanPresence pr, ow;
      cplan_table_presence(c, k, 0, qm, &pr);
      /* a native class's binding with no def of the name, as the literal branch answers it */
      if (!pr.table && c->classes[k].is_native_class && comp_native_method_find(c, k, qm, 0, 0) >= 0) {
        int vb = refl_explicit_vis(&c->classes[k], qm);
        buf_puts(&rows, "      if (!strcmp(name, \"");
        emit_c_escaped(&rows, qm);
        buf_printf(&rows, "\")) return (%d & mask) != 0;\n", vb ? vb : 1);
        nrows++;
        if (hidx >= 0) init_emitted |= (1u << hidx);
        continue;
      }
      if (!pr.table) {
        /* (a builtin's method a word on the chain opens or hides, `private :inspect`: an entry of that class's) */
        int at = -1, v = cplan_method_vis(c, -1, k, qm, 0, &at);
        int entry = at >= 0 && v >= 0 ? elab_own_word_entry(c, at, qm) : ELAB_NO;
        if (entry == ELAB_UNKNOWN) {
          int bv = refl_builtin_vis(c, at, qm, 1, 0, NULL);
          entry = bv > 0 && bv != core_bit_of_vis(v) ? ELAB_YES : ELAB_NO;
        }
        if (entry != ELAB_YES) continue;
        md_rows_add(&mr, i, at == k ? MD_OWN_WORD : MD_OWN_NONE, core_bit_of_vis(v));
        nrows++;
        if (hidx >= 0) init_emitted |= (1u << hidx);
        continue;
      }
      cplan_table_presence(c, k, CT_OWN, qm, &ow);
      /* (a word that changes an inherited method's visibility gives the class an entry of its own, def or none) */
      int own = ow.table && cplan_method_query_local(c, k, qm) ? MD_OWN_DEF :
                elab_own_word_entry(c, k, qm) == ELAB_YES ? MD_OWN_WORD : MD_OWN_NONE;
      int vis = core_bit_of_vis(pr.vis);
      if (vis < 0) vis = core_bit_of_vis(SP_VIS_PUBLIC);
      /* (a visibility the run tells: its cell's, while the version is live) */
      const LocalVar *gv = NULL, *gw = NULL;
      if (refl_table_cells(c, k, qm, &gv, &gw)) {
        buf_puts(&rows, "      if (!strcmp(name, \"");
        emit_c_escaped(&rows, qm);
        buf_printf(&rows, "\")) return (inherit || %s) && ((", own == MD_OWN_DEF ? "1" : own ? "!(mask & 8)" : "0");
        refl_vis_bits(c, k, qm, vis, &rows);
        buf_puts(&rows, " & mask) != 0);\n");
      }
      else md_rows_add(&mr, i, own, vis);
      nrows++;
      if (hidx >= 0) init_emitted |= (1u << hidx);
    }
    for (int h = 0; h < 4; h++) {
      if (init_emitted & (1u << h)) continue;
      const char *hm = init_hooks[h];
      if (only && !refl_names_has(&asked, hm)) continue;
      if (cplan_undefined(c, k, 0, hm)) {
        buf_printf(&rows, "      if (!strcmp(name, \"%s\")) return 0;\n", hm);
        nrows++;
      } else {
        int bv0 = cplan_builtin_method_vis(c, -1, k, NULL, hm, 0, 1);
        if (bv0 > 0) {
          int bv1 = cplan_builtin_method_vis(c, -1, k, NULL, hm, 1, 1);
          buf_printf(&rows, "      if (!strcmp(name, \"%s\")) return ((inherit ? %d : %d) & mask) != 0;\n",
                     hm, bv1 > 0 ? bv1 : 4, bv0);
          nrows++;
        }
      }
    }
    /* (main's defs answer in the tail, as Object's own methods every class below it inherits: none of a module's,
       nor of a class with no Object above it) */
    if (k == comp_core_class(c, CORE_BASIC_OBJECT) || comp_class_is_module(c, &c->classes[k]) || class_is_blank_slate(c, k)) {
      nrows += refl_md_top_def_rows(c, &td, 0, &rows);
      /* (...and a reopened Kernel's, but in Kernel's own case, whose rows answer them) */
      if (k != kci) nrows += refl_md_top_def_rows(c, &kd, 0, &rows);
    }
    nrows += refl_md_kernel_rows(c, k, only ? &asked : NULL, &rows);
    if (k == kci) nrows += refl_md_kernel_module_rows(c, kci, names, nn, only ? &asked : NULL, &rows);
    /* (a builtin module the class or one above it includes: its methods, by the runtime's table, past the program's
       own and Kernel's rows, for a name the run time gives) */
    static const char *const refl_bmods[] = { "Comparable", "Enumerable", NULL };
    const char *root = refl_builtin_root(c, k), *near = cplan_near_builtin(c, k);
    if (!near) near = root;
    const char *ranc = near && *near ? core_class_ancestors(near) : NULL;
    int behind = 0;
    for (int q = 0; refl_bmods[q]; q++) {
      int inc = 0;
      /* (one the nearest builtin class includes already stays behind it: Array's own map, below) */
      int held = ranc && core_ancestry_contains(ranc, refl_bmods[q]);
      if (held && near == root) continue;
      for (int u = k, n = 0; !inc && u >= 0 && u < c->nclasses && n < c->nclasses; u = c->classes[u].parent, n++) {
        inc = q == 0 ? comp_comparable_reaches(c, u) : comp_enum_reaches(c, u);
        if (u == c->classes[u].parent) break;
      }
      if (!inc) continue;
      if (held) { behind = 1; continue; }
      nrows += refl_md_builtin_anc_rows(c, k, refl_bmods[q], 1, &asked, only, callers, ncallers, &rows);
      buf_printf(&rows, "      if (inherit) { int _vo = 0; int _bv = sp_core_method_vis(\"%s\", name, 0, &_vo); "
                        "if (_bv > 0) return (_bv & mask) != 0; }\n", refl_bmods[q]);
      nrows++;
    }
    /* Inherited builtin methods below Object follow the program's own
       rows. Leave methods reached through Object to the shared tail. */
    if (root && *root && !sp_streq(root, "Object") && core_class_ancestors(root)) {
      nrows += refl_md_builtin_anc_rows(c, k, root, 2, &asked, only, callers, ncallers, &rows);
      int needed = !only;
      for (int j = 0; j < asked.n && !needed; j++)
        needed = core_method_vis(root, asked.v[j], 1, NULL) > 0;
      if (needed) {
        buf_printf(&rows, "      if (inherit) { int _vo = 0; int _bv = sp_core_method_vis(\"%s\", name, 1, &_vo); "
                          "if (_bv > 0 && !_vo) return (_bv & mask) != 0; }\n", root);
        nrows++;
      }
    }
    /* (a reopened builtin's own ancestors, which are not its root: the tail reads CRuby's table for it) */
    if (near != root && ranc && (behind || (!root && near == c->classes[k].name))) {
      nrows += refl_md_builtin_anc_rows(c, k, near, 1, &asked, only, callers, ncallers, &rows);
      if (behind) {
        buf_printf(&rows, "      if (inherit) { int _vo = 0; int _bv = sp_core_method_vis(\"%s\", name, 1, &_vo); "
                          "if (_bv > 0 && !_vo) return (_bv & mask) != 0; }\n", near);
        nrows++;
      }
    }
    nrows += refl_md_ends(c, k, &rows);
    if (nrows) {
      buf_printf(b, "    case %d:\n", k);
      if (data_at) buf_putn(b, rows.p, data_at);
      md_rows_case(&mr, row0, names, order, b);
      if (rows.p) buf_puts(b, rows.p + data_at);
      buf_puts(b, "      break;\n");
    }
    free(rows.p);
  }
  /* (a builtin class the program does not reopen, under a module or class it does, `module Enumerable; private :m; end`) */
  const BuiltinClass *ub;
  for (int i = 0; (ub = builtin_class_at(i)); i++) {
    if (!ub->id || !(ub->flags & BC_CLASS) || comp_builtin_class_named(c, ub->name) >= 0) continue;
    Buf rows; memset(&rows, 0, sizeof rows);
    if (refl_md_builtin_anc_rows(c, -1, ub->name, 1, &asked, only, callers, ncallers, &rows))
      buf_printf(b, "    case %d:\n%s      break;\n", ub->id, rows.p);
    free(rows.p);
  }
  free(callers);
  md_chain_free(&mc);
  /* (the Kernel module where the program gives it no class: the builtin's value) */
  if (kci < 0 && builtin_class_id("Kernel")) {
    Buf rows; memset(&rows, 0, sizeof rows);
    int kn = refl_md_kernel_module_rows(c, -1, names, nn, only ? &asked : NULL, &rows);
    if (kn)
      buf_printf(b, "    case %d:\n%s      break;\n", builtin_class_id("Kernel"), rows.p);
    free(rows.p);
  }
  buf_puts(b, "  }\n");
  /* A core class's own methods and its included modules precede any
     definition the program adds to Object or Kernel. A module or a
     BasicObject never reaches those definitions. */
  buf_puts(b, "  int core = -1, via_object = 0;\n");
  /* (where the program changes Enumerator's or its subclasses' methods, the runtime's table of a subclass carried
     by name does not see the change: such a class is left to the rows below, as before the table had it) */
  if (cplan_enum_subs_edited(c))
    buf_puts(b, "  if (k.cls_id < 0 && k.name && (!strcmp(k.name, \"Enumerator::ArithmeticSequence\") ||\n"
                "      !strcmp(k.name, \"Enumerator::Chain\") || !strcmp(k.name, \"Enumerator::Product\"))) {}\n"
                "  else\n");
  buf_puts(b, "  if (k.cls_id < 0) {\n"
              "    core = sp_core_method_vis(sp_class_to_s(k), name, inherit, &via_object);\n"
              "    if (core >= 0 && !via_object) return (core & mask) != 0;\n"
              "  }\n");
  refl_md_top_def_rows(c, &td, 2, b);
  refl_md_top_def_rows(c, &kd, 1, b);
  refl_free(&td);
  refl_free(&kd);
  buf_puts(b, "  if (core >= 0) return (core & mask) != 0;\n");
  buf_puts(b, "  if (inherit && (!strcmp(name, \"initialize\") || !strcmp(name, \"initialize_copy\") ||\n"
              "      !strcmp(name, \"initialize_clone\") || !strcmp(name, \"initialize_dup\"))) return (mask & 4) != 0;\n");
  /* (BasicObject's other private methods, for the names the callers can ask) */
  static const char *const basic_private[] = { "method_missing", "singleton_method_added", "singleton_method_removed",
                                               "singleton_method_undefined", NULL };
  for (int i = 0; basic_private[i]; i++)
    if (!only || refl_names_has(&asked, basic_private[i]))
      buf_printf(b, "  if (inherit && (mask & 4) && !strcmp(name, \"%s\")) return 1;\n", basic_private[i]);
  buf_puts(b, "  if (inherit && (mask & 1)) {\n");
  for (int u = 0; respond_universal[u]; u++) {
    buf_puts(b, "    if (!strcmp(name, \"");
    emit_c_escaped(b, respond_universal[u]);
    buf_puts(b, "\")) return 1;\n");
  }
  buf_puts(b, "  }\n  return 0;\n}\n");
  b = out;
  if (mr.n) emit_md_rows(&mr, names, order, nn, b);
  buf_puts(b, "static int sp_refl_method_defined_tab(sp_Class k, const char *name, int mask, int inherit) {\n"
              "  if (sp_class_sclass_p(k)) sp_raise_cls(\"NotImplementedError\", \"spinel: the methods of a singleton class held in a variable are not modeled\");\n");
  if (mr.n) buf_puts(b, "  int row;\n");
  buf_puts(b, fn.p);
  free(fn.p);
  free(order);
  free(mr.v);
  free(mr.place);
  /* Only the public query takes Ruby bytes. Edit-table callers can pass
     plain C names without a String header. */
  buf_printf(b, "static int sp_refl_method_defined(sp_Class k, const char *name, int mask, int inherit, int site_answer) {\n"
                "  if (!name) sp_raise_cls(\"TypeError\", \"nil is not a symbol nor a string\");\n"
                "  if (memchr(name, 0, sp_str_byte_len(name))) return 0;\n"
                "  return %s;\n}\n", dedit ? "sp_refl_method_defined_log(k, name, mask, inherit, site_answer)"
                                         : "site_answer >= 0 ? site_answer : sp_refl_method_defined_tab(k, name, mask, inherit)");
  refl_free(&rn);
  refl_free(&asked);
}

/* ---- undef_method by a name the run gives: a run-time method-table edit ----

   `undef_method(name)` in a class method, on its own class (self), with a
   name that is a value: which class the run is in and which name it gives
   are both the run's. Each such undef goes into a run-time edit log
   (sp_dedit_undef), which the method_defined? table reads ahead of its rows
   (emit_dedit_runtime): a name that an undef on the class, or on one of its
   ancestors ahead of the name's nearest definition, takes away answers
   false. The rest of the program is compiled as it was: a name that it
   calls directly, reaches through a send's arm or a super, names to a
   reflective call, or that a builtin answers, is one the log cannot take
   away from that code: an undef that may give such a name is refused once
   the code is written (dedit_refuse_unsupported), and one whose name no
   literal spells is refused here. The others are the free names
   (dedit_free_scope).
   `remove_method(name)` of the same shape goes into the same log
   (sp_dedit_remove): the class's own method of the name is gone, so the
   lookup goes on to what is behind it. A guarded method's entry that finds
   itself removed runs the method its super would (dedit_forward), with the
   arguments it was given, or raises NoMethodError where none is there.
   Answers 1 for an undef, 2 for a remove.

   The same log takes the class's other edits by a name the run gives
   (DEDIT_VIS, DEDIT_ALIAS, DEDIT_SDEF below): `public`, `private` or
   `protected` of a name that is a value, or a `send` whose visibility the
   run picks (`send(visibility, name)`), `alias_method(new, old)` with
   names that are values, and `singleton_class.define_method(name) {...}`
   with a name that is one. */
/* dedit_sdef_receiver is defined in call_plan.c. */
/* ---- the sites a run-time undef reaches ----

   An instance method of a program class whose self is a pointer to its
   object (dedit_guard_scope) is guarded: each such method's name has a cell
   (sp_dedit_c) that an undef of the name sets, and the method's entry reads
   the log once its cell is set (sp_dedit_check), so a call compiled to a
   direct C call, a send's arm, a super and a `&:name` raise NoMethodError
   where the undef took the method away from the receiver's class or from a
   class between it and the method's own. A respond_to?, a literal
   method_defined? and an instance_methods on a receiver read plainly read
   the log where they run (emit_dedit_observer). Every other code that names
   a method (method, alias_method, a lister of an object's methods, ...)
   keeps the name from a run-time undef: an undef that may give it is
   refused once the sites that read the log are known, after the program's
   code is written (dedit_refuse_unsupported; sp_dedit_supported's
   NotImplementedError is left for a name that flows past the reading of the
   undef's argument). A name the program's code reaches in no way
   is free as well, with no cell. */

/* Does a call of name nm observe the method a literal argument names (or
   every method, where its name is a value), unless the site reads the log? */
static int dedit_observer_call(const char *nm) {
  static const char *const obs[] = {
    "respond_to?", "method", "public_method", "singleton_method", "instance_method", "public_instance_method",
    "alias_method", "remove_method", "define_method", "try", "try!",
    "method_defined?", "public_method_defined?", "protected_method_defined?", "private_method_defined?", NULL };
  for (int i = 0; obs[i]; i++) if (sp_streq(nm, obs[i])) return 1;
  return 0;
}
/* ...or lists the methods, every one of them */
static int dedit_lister_call(const char *nm) {
  return is_method_presence_query(nm) >= 2;
}
/* ...or runs the method a name the run gives names */
static int dedit_sender_call(const char *nm) {
  return is_send_family(nm);
}
static void dedit_note(ANameHash *h, const char *n) {
  if (n && !anh_has(h, n)) anh_add(h, sp_xstrdup(n));
}
static int dedit_hook_name(Compiler *c, const char *n) {
  return is_initialize_hook_name(n) || is_definition_hook_name(n) || is_basic_object_hook_name(n) ||
         is_object_hook_name(n) || is_hook_protocol_name(n) || name_is_synth_method(c, n) ||
         sp_streq(n, "method_missing") || sp_streq(n, "respond_to_missing?");
}

/* The state of one emission: whether the program has a run-time undef, the
   guarded names (sorted, a cell each), and the observer sites that read the
   log (dedit_read). */
static struct {
  Compiler *c;
  int used;
  char **names;
  int nnames;
  unsigned char *read;
  int nread;
  int *undefs;   /* the undefs and removes by a run-time name the code reaches (emit_dedit_undef) */
  int nundefs, cap_undefs;
  unsigned char *rm_below;   /* per class: a remove by a run-time name may run on it (dedit_removable) */
  int splice_fwd;   /* a removable method that forwards had its body spliced into a call (emit_dedit_entry) */
  unsigned kinds;   /* the edits the program has, 1 << DEDIT_* each */
  int mm;   /* the program has a method_missing: no method is guarded (an undef or a remove cannot take it away) */
} g_de;
#define DEDIT_HAS(k) ((g_de.kinds >> (k)) & 1u)
/* A scope's Ruby name: a clone's (a proc form's `m#pf`) is its source's */
static const char *dedit_ruby_name(const char *n, char *buf, size_t sz) {
  const char *h = n ? strchr(n, '#') : NULL;
  if (!h) return n;
  snprintf(buf, sz, "%.*s", (int)(h - n), n);
  return buf;
}

/* Is instance method s guarded (see above)? Not a version entry the C does not write (scope_entry_unwritten) */
static int dedit_guard_scope(Compiler *c, const Scope *s) {
  char nm[256];
  if (!s->name || s->class_id < 0 || s->is_cmethod || s->cs_synth || scope_entry_unwritten(c, s) ||
      dedit_hook_name(c, dedit_ruby_name(s->name, nm, sizeof nm)))
    return 0;
  const ClassInfo *k = &c->classes[s->class_id];
  if (k->is_value_type || k->is_singleton_of || k->is_native_class || is_builtin_reopen(k->name) ||
      comp_class_is_module(c, k))
    return 0;
  Buf t; memset(&t, 0, sizeof t);
  emit_method_self_ctype(c, s, &t);
  char want[256];
  snprintf(want, sizeof want, "sp_%s *", k->c_name);
  int ok = t.p && sp_streq(t.p, want);
  free(t.p);
  return ok;
}
/* Is call id a remove_method by a name the run gives in a module's instance
   method: the source of the class methods an extend copies it into, whose
   copies of the call are the log's edits (dedit_edit_call)? */
static int dedit_module_remove(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (!is_remove_method_name(nt_str(nt, id, "name")) || nt_ref(nt, id, "block") >= 0) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) return 0;
  const Scope *s = comp_scope_of(c, id);
  if (!s || s->class_id < 0 || s->is_cmethod || !comp_class_is_module(c, &c->classes[s->class_id])) return 0;
  int an, lit = 1; const int *av = nt_call_args(nt, id, &an);
  for (int i = 0; av && i < an; i++) lit &= nt_kind(nt, av[i]) == NK_SymbolNode || nt_kind(nt, av[i]) == NK_StringNode;
  return an > 0 && !lit;
}
static void dedit_settle(Compiler *c) {
  if (g_de.c == c) return;
  for (int i = 0; i < g_de.nnames; i++) free(g_de.names[i]);
  free(g_de.names); free(g_de.read); free(g_de.undefs); free(g_de.rm_below);
  memset(&g_de, 0, sizeof g_de);
  g_de.c = c;
  /* (which edits the program has: a bit each, 1 << kind) */
  NT_FOREACH_KIND(c->nt, NK_CallNode, id) g_de.kinds |= 1u << dedit_edit_call(c, id);
  g_de.kinds &= ~1u;
  g_de.used = g_de.kinds != 0;
  if (!g_de.used) return;
  g_de.nread = c->nt->count;
  g_de.read = (unsigned char *)sp_xcalloc((size_t)g_de.nread + 1, 1);
  /* (the classes a remove may run on: its class and those below it, every class for a module's, which an extend
     copies into a class, the call read in the module's method) */
  g_de.rm_below = (unsigned char *)sp_xcalloc((size_t)c->nclasses + 1, 1);
  NT_FOREACH_KIND(c->nt, NK_CallNode, id) {
    if (dedit_edit_call(c, id) != DEDIT_REMOVE && !dedit_module_remove(c, id)) continue;
    const Scope *s = comp_scope_of(c, id);
    int mod = comp_class_is_module(c, &c->classes[s->class_id]);
    for (int k = 0; k < c->nclasses; k++) {
      int j = k;
      for (int d = 0; !mod && j >= 0 && j < c->nclasses && d < 4096 && j != s->class_id; d++) j = c->classes[j].parent;
      /* (a module's class method runs on the module; its instance method, in the classes an extend copies it into) */
      if (mod ? (s->is_cmethod ? k == s->class_id : !comp_class_is_module(c, &c->classes[k])) : j == s->class_id)
        g_de.rm_below[k] = 1;
    }
  }
  ANameHash h; memset(&h, 0, sizeof h);
  /* (a method_missing would answer a call the undef takes: no name is guarded) */
  for (int s = 0; s < c->nscopes && !g_de.mm; s++)
    if (c->scopes[s].name && !c->scopes[s].is_cmethod &&
        (sp_streq(c->scopes[s].name, "method_missing") || sp_streq(c->scopes[s].name, "respond_to_missing?")))
      g_de.mm = 1;
  for (int s = 0; s < c->nscopes && !g_de.mm; s++) {
    char nm[256];
    if (dedit_guard_scope(c, &c->scopes[s])) dedit_note(&h, dedit_ruby_name(c->scopes[s].name, nm, sizeof nm));
  }
  /* (a visibility edit, or an alias, which carries its method's visibility, may close any method: every name a
     call, a `&:name`, a literal Symbol or a definition of the program spells has a cell, which the edit sets and
     each site that may call the method from outside reads, sp_dedit_cell_of) */
  if (DEDIT_HAS(DEDIT_VIS) || DEDIT_HAS(DEDIT_ALIAS)) {
    const NodeTable *nt = c->nt;
    NT_FOREACH_KIND(nt, NK_CallNode, id) dedit_note(&h, nt_str(nt, id, "name"));
    NT_FOREACH_KIND(nt, NK_SymbolNode, id) {
      const char *v = nt_str(nt, id, "value");
      char w[256];
      dedit_note(&h, v);
      /* (an attribute's writer) */
      if (v && strlen(v) < 250) { snprintf(w, sizeof w, "%s=", v); dedit_note(&h, w); }
    }
    for (int s = 0; s < c->nscopes; s++) {
      char nm[256];
      if (c->scopes[s].name) dedit_note(&h, dedit_ruby_name(c->scopes[s].name, nm, sizeof nm));
    }
  }
  g_de.names = (char **)sp_xcalloc((size_t)h.n + 1, sizeof(char *));
  for (int i = 0; i < h.n; i++) g_de.names[g_de.nnames++] = (char *)h.key[i];
  anh_free(&h);
  qsort(g_de.names, (size_t)g_de.nnames, sizeof(char *), sp_str_ptr_cmp);
}
/* Does the program have a run-time undef? Read where the code is written. */
int dedit_on(Compiler *c) {
  dedit_settle(c);
  return g_de.used;
}
/* The cell of guarded name n, or -1 */
static int dedit_cell(Compiler *c, const char *n) {
  dedit_settle(c);
  if (!n || !g_de.nnames) return -1;
  char **hit = (char **)bsearch(&n, g_de.names, (size_t)g_de.nnames, sizeof(char *), sp_str_ptr_cmp);
  return hit ? (int)(hit - g_de.names) : -1;
}
/* May a remove by a run-time name take instance method s away (its class is one a remove may run on)? */
static int dedit_removable(Compiler *c, const Scope *s) {
  dedit_settle(c);
  return g_de.rm_below && s->class_id >= 0 && s->class_id < c->nclasses && g_de.rm_below[s->class_id];
}
/* Does method s take only plain required parameters (no optional, rest, keyword or block one, no yield)? */
static int dedit_plain_params(Compiler *c, const Scope *s) {
  ScopeAbi abi = repr_scope_abi(c, s->idx);
  return !s->yields && !abi.has_blk_param && abi.params.plain_positional;
}
/* The C type of parameter i of s, as its signature spells it */
static void dedit_param_ctype(Compiler *c, const Scope *s, int i, Buf *b) {
  LocalVar *p = scope_local((Scope *)s, s->pnames[i]);
  if (p && p->type != TY_UNKNOWN) emit_slot_ctype(c, p, b); else emit_ctype(c, TY_POLY, b);
}
static int dedit_same_text(Buf *x, Buf *y) {
  int same = sp_streq(x->p ? x->p : "", y->p ? y->p : "");
  free(x->p); free(y->p);
  memset(x, 0, sizeof *x); memset(y, 0, sizeof *y);
  return same;
}
/* Does a mixin of class m (or of a module it brings in) answer name n? */
static int dedit_mixin_answers(Compiler *c, int m, const char *n, int depth) {
  const ClassInfo *ci = &c->classes[m];
  if (depth > 64) return 1;
  /* (a builtin module's: Enumerable, Comparable, one named by its path) */
  if ((ci->nincluded_mod_names || ci->enum_inc_at || ci->cmp_inc_at || ci->enum_prepended || ci->cmp_prepended) &&
      dsend_builtin_name(c, n))
    return 1;
  for (int pass = 0; pass < 2; pass++) {
    const int *mods = pass ? ci->prepended_mods : ci->included_mods;
    int nm = pass ? ci->nprepended_mods : ci->nincluded_mods;
    for (int i = 0; i < nm; i++) {
      int md = mods[i];
      if (md < 0 || md >= c->nclasses) continue;
      for (int s = 0; s < c->nscopes; s++) {
        char b[256];
        const Scope *sc = &c->scopes[s];
        if (sc->class_id == md && !sc->is_cmethod && sc->name && sp_streq(dedit_ruby_name(sc->name, b, sizeof b), n))
          return 1;
      }
      if (dedit_mixin_answers(c, md, n, depth + 1)) return 1;
    }
  }
  return 0;
}
/* What guarded method s runs once a remove took it away: the method its
   super runs, by the call plan's ask, which takes the arguments s was given
   as they are (*tgt, 1), none (0: NoMethodError), or one it cannot hand
   them to (-1: a builtin's, a method that is not guarded, one whose
   parameters or value are not s's in C, or that takes optional, keyword or
   block arguments, which the forward would not fill as a fresh call does,
   another visibility, or a mixin's method in front of it) */
static int dedit_forward(Compiler *c, const Scope *s, int *tgt) {
  MethodLookup ml; memset(&ml, 0, sizeof ml);
  ml.def_class = -1;
  int mi = cplan_super_target(c, -1, s, &ml);
  /* (a mixin's method of the name in front of what the super answers: one
     a super that is not written does not reach, so it has no copy) */
  char nb[256];
  const char *nm = dedit_ruby_name(s->name, nb, sizeof nb);
  int upto = mi >= 0 ? c->scopes[mi].class_id : -1;
  for (int k = s->class_id, d = 0; k >= 0 && k < c->nclasses && k != upto && d < 4096; k = c->classes[k].parent, d++)
    if (dedit_mixin_answers(c, k, nm, 0)) return -1;
  if (mi < 0) return ml.bowner || ml.kind == ML_ENTRY ? -1 : 0;
  Scope *t = &c->scopes[mi];
  char sn[256], tn[256];
  /* (a call that reached s by its visibility reaches t by the same one) */
  if (comp_method_vis(&c->classes[s->class_id], dedit_ruby_name(s->name, sn, sizeof sn)) !=
      comp_method_vis(&c->classes[t->class_id], dedit_ruby_name(t->name, tn, sizeof tn)))
    return -1;
  if (ml.kind == ML_ENTRY || !dedit_guard_scope(c, t) || s->entry || t->entry ||
      s->replaced || t->replaced || !t->reachable || s->ret_rbs_cont || s->nparams != t->nparams ||
      !dedit_plain_params(c, s) || !dedit_plain_params(c, t))
    return -1;
  Buf x, y; memset(&x, 0, sizeof x); memset(&y, 0, sizeof y);
  for (int i = 0; i < s->nparams; i++) {
    dedit_param_ctype(c, s, i, &x); dedit_param_ctype(c, t, i, &y);
    if (!dedit_same_text(&x, &y)) return -1;
  }
  if (!method_is_void((Scope *)s)) {
    if (method_is_void(t)) return -1;
    emit_method_ret_ctype(c, s, &x); emit_method_ret_ctype(c, t, &y);
    if (!dedit_same_text(&x, &y)) return -1;
  }
  *tgt = mi;
  return 1;
}
/* See codegen_call_arms.h. */
void emit_dedit_entry(Compiler *c, const Scope *s, const char *self, int spliced, Buf *b) {
  /* (an undef or a remove takes a method away; a visibility edit or an alias leaves it as it was) */
  if (!dedit_on(c) || g_de.mm || (!DEDIT_HAS(DEDIT_UNDEF) && !DEDIT_HAS(DEDIT_REMOVE)) || !dedit_guard_scope(c, s)) return;
  char nb[256];
  const char *nm = dedit_ruby_name(s->name, nb, sizeof nb);
  int i = dedit_cell(c, nm);
  if (i < 0) return;
  int t = -1, fwd = dedit_removable(c, s) && dedit_forward(c, s, &t) == 1;
  /* (a spliced body cannot hand the call on: the removes are refused, dedit_refuse_unsupported) */
  if (fwd && spliced) g_de.splice_fwd = 1, fwd = 0;
  buf_printf(b, "  if (SP_UNLIKELY(sp_dedit_c[%d])%s", i, fwd ? " && " : ") ");
  buf_printf(b, "sp_dedit_check((void *)%s, (%s)->cls_id, %d, \"", self, self, s->class_id);
  emit_c_escaped(b, nm);
  buf_printf(b, "\", %d)", fwd);
  if (!fwd) { buf_puts(b, ";\n"); return; }
  /* (removed: the method behind it, with the arguments as given) */
  Scope *ts = &c->scopes[t];
  Buf args; memset(&args, 0, sizeof args);
  emit_method_entry_args(c, (Scope *)s, &args);
  const char *rest = args.p ? args.p : "";
  if (!strncmp(rest, ", self", 6)) rest += 6;
  buf_puts(b, ") ");
  buf_puts(b, method_is_void((Scope *)s) ? "{ " : "return ");
  buf_printf(b, "%s((", mc_method(c, ts));
  emit_method_self_ctype(c, ts, b);
  buf_printf(b, ")self%s)", rest);
  buf_puts(b, method_is_void((Scope *)s) ? "; return; }\n" : ";\n");
  free(args.p);
}

/* Is node id read where it runs, with no effect of its own (so reading it twice reads one value)? */
static int dedit_plain(Compiler *c, int id) {
  NodeKind k = nt_kind(c->nt, id);
  /* (a node bound to a temp that ran first reads the temp) */
  return view_ran_first(id) || k == NK_LocalVariableReadNode || k == NK_InstanceVariableReadNode || k == NK_SelfNode ||
         k == NK_ConstantReadNode || k == NK_ConstantPathNode || k == NK_SymbolNode || k == NK_StringNode;
}
/* Name argument a as a C string into b: 0 where it is not a Symbol or a String */
/* The name a Symbol or String literal names: the one the program wrote where the literal now names a Method
   wrapper (`public_method(:m)` reads `:__bam_<n>`, whose bam_sym is m) */
static const char *dedit_literal_name(const NodeTable *nt, int a) {
  const char *w = nt_str(nt, a, "bam_sym");
  return w ? w : nt_str(nt, a, nt_kind(nt, a) == NK_SymbolNode ? "value" : "content");
}
static int dedit_emit_name(Compiler *c, int a, Buf *b) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, a) == NK_SymbolNode || nt_kind(nt, a) == NK_StringNode) {
    const char *v = dedit_literal_name(nt, a);
    if (!v) return 0;
    buf_puts(b, "\""); emit_c_escaped(b, v); buf_puts(b, "\"");
    return 1;
  }
  Repr r = repr_of(c, a);
  if (r.kind == RK_BOXED || r.as_ty == TY_POLY) {
    buf_puts(b, "sp_sym_to_s_frozen(sp_thread_local_key("); emit_boxed(c, a, b); buf_puts(b, "))");
    return 1;
  }
  if (r.as_ty == TY_SYMBOL) { buf_puts(b, "sp_sym_to_s_frozen("); emit_expr(c, a, b); buf_puts(b, ")"); return 1; }
  if (r.as_ty == TY_STRING && !r.handle) { buf_puts(b, "("); emit_expr(c, a, b); buf_puts(b, ")"); return 1; }
  return 0;
}
/* The literal truth of node id (true 1, false 0), absent (-1) 1, else -1 */
static int dedit_flag_arg(Compiler *c, int id) {
  if (id < 0) return 1;
  NodeKind k = nt_kind(c->nt, id);
  return k == NK_TrueNode ? 1 : k == NK_FalseNode ? 0 : -1;
}
/* Hold node n's value in a temp declared into b, a statement expression's,
   bound so that its reads read the temp: the view mark to unbind, -1 where
   n is read plainly (no temp), -2 where it cannot be held */
static int dedit_hold(Compiler *c, int n, Buf *b) {
  if (dedit_plain(c, n)) return -1;
  Repr r = repr_of(c, n);
  if (r.kind == RK_OPT || r.kind == RK_NONE || g_argov.n >= MAX_ARG_OVERRIDE) return -2;
  int mark = g_argov.n, boxed = r.kind == RK_BOXED || r.as_ty == TY_POLY;
  if (!boxed && ty_is_string(r.as_ty)) return hold_string_handle(c, n, b) < 0 ? -2 : mark;
  int t = hold_operand(c, n, boxed ? TY_POLY : r.as_ty, boxed, ++g_tmp, 1, " ", b);
  view_bind_temp(n, t);
  return mark;
}
/* The class whose methods observer call id reads, as an sp_Class expression
   into cb, and a test that the receiver is one into gb ("1" where it always
   is): 0 where the receiver is not read plainly (or held, dedit_hold) */
static int dedit_observer_class(Compiler *c, int id, int on_class, int held, Buf *cb, Buf *gb) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  const Scope *s = comp_scope_of(c, id);
  if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) {
    if (!s || s->class_id < 0) return 0;
    if (on_class) {
      if (!s->is_cmethod || !g_cg.self.self) return 0;
      buf_puts(cb, g_cg.self.self); buf_puts(gb, "1");
      return 1;
    }
    if (s->is_cmethod || !dedit_guard_scope(c, s)) return 0;
    buf_puts(cb, "((sp_Class){self->cls_id, NULL})"); buf_puts(gb, "1");
    return 1;
  }
  if (!held && !dedit_plain(c, recv)) return 0;
  Repr r = repr_of(c, recv);
  if (on_class) {
    if (r.kind == RK_BOXED || r.as_ty != TY_CLASS) return 0;
    emit_expr(c, recv, cb); buf_puts(gb, "1");
    return 1;
  }
  if (r.kind == RK_PTR && ty_is_object(r.as_ty) && ty_object_class(r.as_ty) < c->nclasses) {
    const ClassInfo *k = &c->classes[ty_object_class(r.as_ty)];
    if (!k->is_value_type && !k->is_native_class && !is_builtin_reopen(k->name)) {
      buf_puts(cb, "((sp_Class){("); emit_expr(c, recv, cb); buf_puts(cb, ")->cls_id, NULL})");
      buf_puts(gb, "(("); emit_expr(c, recv, gb); buf_puts(gb, ") != NULL)");
      return 1;
    }
  }
  if (r.kind == RK_NONE || (r.kind != RK_BOXED && ty_is_nil_void_or_unknown(r.as_ty))) return 0;
  /* (any other value: its class as the run has it) */
  buf_puts(cb, "sp_poly_class_val("); emit_boxed(c, recv, cb); buf_puts(cb, ")");
  buf_puts(gb, "1");
  return 1;
}
/* A lister of methods: the visibilities it lists (core_bit_of_vis: 1
   public, 2 protected, 4 private) and whether it lists a class's instance
   methods (*on_class) or an object's; 0 for none */
static int dedit_lister_mask(const char *nm, int *on_class) {
  static const struct { const char *n; int mask, cls; } ls[] = {
    { "instance_methods", 3, 1 }, { "public_instance_methods", 1, 1 }, { "protected_instance_methods", 2, 1 },
    { "private_instance_methods", 4, 1 }, { "methods", 3, 0 }, { "public_methods", 1, 0 },
    { "protected_methods", 2, 0 }, { "private_methods", 4, 0 }, { NULL, 0, 0 } };
  for (int i = 0; nm && ls[i].n; i++) if (sp_streq(nm, ls[i].n)) { *on_class = ls[i].cls; return ls[i].mask; }
  return 0;
}
/* Which observer call id is: 1 respond_to?, 2 a method_defined? kin, 3 a
   lister of methods (dedit_lister_mask), 4 public_method or
   public_instance_method, 0 none (or a shape that does not read the log) */
static int dedit_observer_kind(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || nt_ref(nt, id, "block") >= 0) return 0;
  int an; const int *av = nt_call_args(nt, id, &an);
  for (int i = 0; av && i < an; i++) {
    NodeKind k = nt_kind(nt, av[i]);
    if (k == NK_SplatNode || k == NK_KeywordHashNode || k == NK_BlockArgumentNode) return 0;
  }
  if (is_respond_to_name(nm)) return an == 1 ? 1 : 0;
  if (is_method_defined_query(nm))
    return (an == 1 || an == 2) && (nt_kind(nt, av[0]) == NK_SymbolNode || nt_kind(nt, av[0]) == NK_StringNode) &&
           dedit_flag_arg(c, an == 2 ? av[1] : -1) >= 0 ? 2 : 0;
  int on_class = 0;
  /* (`methods(false)` lists the singleton methods alone, which no edit of a class's methods reaches) */
  if (dedit_lister_mask(nm, &on_class))
    return an <= 1 && dedit_flag_arg(c, an == 1 ? av[0] : -1) >= 0 &&
           !(sp_streq(nm, "methods") && an == 1 && !dedit_flag_arg(c, av[0])) ? 3 : 0;
  /* (a method an edit closed is no public one) */
  /* (a literal public_method is a `method` that captures a public one, desugar_public_method) */
  if ((is_public_method_lookup(nm) ||
       ((sp_streq(nm, "method") || sp_streq(nm, "instance_method")) && nt_pass_flag(nt, id, NT_PF_PUBLIC_CAPTURE))) && an == 1 &&
      (DEDIT_HAS(DEDIT_VIS) || DEDIT_HAS(DEDIT_ALIAS)))
    return 4;
  return 0;
}
/* The visibilities observer call id asks of (core_bit_of_vis: 1 public, 2 protected, 4 private) */
static int dedit_observer_mask(Compiler *c, int id) {
  const char *nm = nt_str(c->nt, id, "name");
  int on_class = 0, m = dedit_lister_mask(nm, &on_class);
  if (m) return m;
  if (sp_streq(nm, "private_method_defined?")) return 4;
  if (sp_streq(nm, "protected_method_defined?")) return 2;
  if (sp_streq(nm, "method_defined?")) return 3;
  return 1;
}
static int g_dedit_inner = -1;
/* See codegen_call_arms.h. The receiver and the name, where either is no
   plain read, are held in temps (dedit_hold) the call reads after the log
   has answered. */
int emit_dedit_observer(Compiler *c, int id, Buf *b, void (*emit)(Compiler *, int, Buf *)) {
  if (id == g_dedit_inner || nt_kind(c->nt, id) != NK_CallNode || !dedit_on(c) || id >= g_de.nread) return 0;
  /* a bound argument already ran: its temp holds the observer's answer */
  if (view_slot_for(id) >= 0) return 0;
  int kind = dedit_observer_kind(c, id);
  if (!kind) return 0;
  const NodeTable *nt = c->nt;
  const char *cnm = nt_str(nt, id, "name");
  int an; const int *av = nt_call_args(nt, id, &an);
  int on_class = kind == 2 || (kind == 4 && (sp_streq(cnm, "public_instance_method") || sp_streq(cnm, "instance_method")));
  if (kind == 3) dedit_lister_mask(cnm, &on_class);
  int cell = -2, inh = 1, recv = nt_ref(nt, id, "receiver");
  if (kind != 3) {
    NodeKind ak = nt_kind(nt, av[0]);
    if (ak == NK_SymbolNode || ak == NK_StringNode) {
      cell = dedit_cell(c, dedit_literal_name(nt, av[0]));
      /* (a name no guarded method has: an undef of it is refused where it runs) */
      if (cell < 0) { g_de.read[id] = 1; return 0; }
    }
  }
  /* (the receiver and the name, held where either is not read plainly) */
  Buf hb; memset(&hb, 0, sizeof hb);
  int sv = g_argov.n, hr = recv >= 0 && nt_kind(nt, recv) != NK_SelfNode ? dedit_hold(c, recv, &hb) : -1;
  int hn = kind != 3 && hr != -2 ? dedit_hold(c, av[0], &hb) : -1;
  Buf cb, gb, nb;
  memset(&cb, 0, sizeof cb); memset(&gb, 0, sizeof gb); memset(&nb, 0, sizeof nb);
  int ok = hr != -2 && hn != -2 && dedit_observer_class(c, id, on_class, hr >= 0, &cb, &gb);
  if (ok && kind != 3) {
    ok = dedit_emit_name(c, av[0], &nb);
    if (kind == 2) inh = dedit_flag_arg(c, an == 2 ? av[1] : -1);
  }
  else if (ok) inh = dedit_flag_arg(c, an == 1 ? av[0] : -1);
  Repr rr = repr_of(c, id);
  int boxed = rr.kind == RK_BOXED;
  /* (a list: boxed, or an Array of Symbols) */
  if (kind == 3 && !boxed && !(rr.kind == RK_PTR && rr.as_ty == TY_POLY_ARRAY)) ok = 0;
  if (!ok) {
    view_unbind(sv);
    free(hb.p); free(cb.p); free(gb.p); free(nb.p);
    return 0;
  }
  g_de.read[id] = 1;
  int svi = g_dedit_inner;
  g_dedit_inner = id;
  buf_printf(b, "({ %s", hb.p ? hb.p : "");
  if (kind == 3) {
    /* (the list as the log has it: less the names it closed or took away, with those it opened) */
    buf_printf(b, boxed ? "sp_dedit_relist_v(%s, %s, %d, %d, " : "sp_dedit_relist(%s, %s, %d, %d, ", gb.p, cb.p, inh,
               dedit_observer_mask(c, id));
    emit_expr(c, id, b);
    buf_puts(b, "); })");
  }
  else if (kind == 4) {
    /* (a method an edit closed: NameError, ahead of the call) */
    if (cell >= 0) buf_printf(b, "if (sp_dedit_c[%d] && %s) ", cell, gb.p);
    else buf_printf(b, "if (sp_dedit_n && %s) ", gb.p);
    buf_printf(b, "sp_dedit_public_ask(%s, %s); ", cb.p, nb.p);
    emit(c, id, b);
    buf_puts(b, "; })");
  }
  else {
    /* (the log's answer where it has one: a removed method uncovers the one behind it, with its visibility) */
    int t = ++g_tmp;
    if (cell >= 0) buf_printf(b, "int _da%d = (sp_dedit_c[%d] && %s) ? ", t, cell, gb.p);
    else buf_printf(b, "int _da%d = (sp_dedit_n && %s) ? ", t, gb.p);
    buf_printf(b, "sp_dedit_says(%s, %s, %d, %d) : -1; _da%d >= 0 ? ", cb.p, nb.p, dedit_observer_mask(c, id), inh, t);
    buf_printf(b, boxed ? "sp_box_bool(_da%d) : " : "_da%d : ", t);
    emit_expr(c, id, b);
    buf_puts(b, "; })");
  }
  g_dedit_inner = svi;
  view_unbind(sv);
  free(hb.p); free(cb.p); free(gb.p); free(nb.p);
  return 1;
}

/* The run's visibility edits and aliases (emit_dedit_runtime): the
   visibility a name answers with on a class, an edit of it, an alias, and
   the check a call from outside makes where a visibility edit may have
   taken the method out of its reach (emit_dedit_site). */
static void emit_dedit_runtime_vis(Buf *b) {
  /* (the names that have a cell, dedit_settle's, in their order; the count spelled out, as a --jobs split
     declares the array `extern` in the parts that use it, where sp_dedit_cell_of's sizeof needs it complete) */
  buf_printf(b, "static const char *const sp_dedit_names[%d] = {", g_de.nnames ? g_de.nnames : 1);
  for (int i = 0; i < g_de.nnames; i++) { buf_puts(b, i ? ", \"" : "\""); emit_c_escaped(b, g_de.names[i]); buf_puts(b, "\""); }
  if (!g_de.nnames) buf_puts(b, "\"\"");
  buf_puts(b, "};\n");
  /* (1 public, 2 protected, 4 private; 0 where no method answers) */
  buf_puts(b, "static int sp_dedit_vis_of(sp_Class k, const char *name) {\n"
              "  return sp_refl_method_defined_log(k, name, 1, 1, -1) ? 1 : sp_refl_method_defined_log(k, name, 2, 1, -1) ? 2 :\n"
              "         sp_refl_method_defined_log(k, name, 4, 1, -1) ? 4 : 0;\n}\n");
  /* the cell of name n (dedit_settle's names, sorted as strcmp sorts them), or -1 where no site of the program
     names it */
  buf_puts(b, "static int sp_dedit_cell_of(const char *n) {\n"
              "  int lo = 0, hi = (int)(sizeof sp_dedit_names / sizeof *sp_dedit_names) - 1;\n"
              "  while (lo <= hi) {\n"
              "    int m = lo + (hi - lo) / 2, r = strcmp(n, sp_dedit_names[m]);\n"
              "    if (!r) return m;\n"
              "    if (r < 0) hi = m - 1; else lo = m + 1;\n"
              "  }\n"
              "  return -1;\n}\n");
  /* a visibility edit (vname: public, protected or private, as a send of it names it): the class's own entry,
     which every site that may call the method from outside reads once the name's cell is set */
  buf_puts(b, "static void sp_dedit_vis(sp_Class k, const char *vname, const char *name) {\n"
              "  int vis = !strcmp(vname, \"public\") ? 1 : !strcmp(vname, \"protected\") ? 2 : !strcmp(vname, \"private\") ? 4 : 0;\n"
              "  if (!vis) sp_raise_nomethod(sp_sprintf(\"undefined method '%s' for class %s\", vname, sp_class_to_s(k)));\n"
              "  if (!sp_dedit_vis_of(k, name)) sp_dedit_name_err(k, name, SP_DEDIT_LOOKUP);\n"
              "  sp_dedit_add(k, sp_sym_intern(name), 2, sp_dedit_cell_of(name), vis);\n}\n");
  /* an alias: a name its own (`alias_method m, m`) is the method it was; another, a name no code of the program
     reaches but by the log, answers as the old method did (dedit_alias_unsupported) */
  buf_puts(b, "static void sp_dedit_alias(sp_Class k, const char *nw, const char *old) {\n"
              "  int vis = sp_dedit_vis_of(k, old);\n"
              "  if (!vis) sp_dedit_name_err(k, old, SP_DEDIT_LOOKUP);\n"
              "  if (!strcmp(nw, old)) return;\n"
              "  sp_dedit_add(k, sp_sym_intern(nw), 3, sp_dedit_cell_of(nw), vis);\n}\n");
  /* is class c owner or below it? */
  buf_puts(b, "static int sp_dedit_below(sp_int c, sp_int owner) { return sp_dedit_anc((sp_Class){c, NULL}, owner); }\n");
  /* public_method or public_instance_method of a name the log closed or took away: CRuby's NameError */
  buf_puts(b, "SP_COLD SP_NOINLINE static void sp_dedit_public_ask(sp_Class k, const char *name) {\n"
              "  if (sp_class_sclass_p(k) || sp_dedit_says(k, name, 1, 1) != 0) return;\n"
              "  int vis = sp_dedit_vis_of(k, name);\n"
              "  const char *what = sp_class_is_module_val(k) ? \"module\" : \"class\";\n"
              "  if (!vis) sp_raise_cls(\"NameError\", sp_sprintf(\"undefined method '%s' for %s '%s'\", name, what, sp_class_to_s(k)));\n"
              "  sp_raise_cls(\"NameError\", sp_sprintf(\"method '%s' for %s '%s' is %s\", name, what, sp_class_to_s(k), vis == 2 ? \"protected\" : \"private\"));\n}\n");
  /* may a call from outside (caller as below) reach a method declared private or protected, which the nearest entry
     of the log opened? */
  buf_puts(b, "SP_COLD SP_NOINLINE static int sp_dedit_vis_open(sp_RbVal v, const char *name, sp_int caller) {\n"
              "  sp_Class k = sp_poly_class_val(v);\n"
              "  if (sp_class_sclass_p(k)) return 0;\n"
              "  sp_sym s = sp_sym_intern(name);\n"
              "  sp_PolyArray *a = sp_class_ancestors(k);\n"
              "  for (sp_int i = 0; a && i < a->len; i++) {\n"
              "    sp_Class x = sp_unbox_class(a->data[i]);\n"
              "    sp_int e = sp_dedit_last(x, s);\n"
              "    if (e < 0) { if (sp_refl_method_defined_tab(x, name, 15, 0)) return 0; continue; }\n"
              "    if (sp_dedit_log[e].rm == 1) continue;\n"
              "    if (sp_dedit_log[e].rm == 0) return 0;\n"
              "    int vis = sp_dedit_log[e].vis;\n"
              "    return vis == 1 || (vis == 2 && caller >= 0 && sp_dedit_below(caller, x.cls_id));\n"
              "  }\n"
              "  return 0;\n}\n");
  /* an alias by literal names, where it runs: the new name has the visibility the log gave the old one, if it gave
     one */
  buf_puts(b, "static void sp_dedit_alias_copy(sp_Class k, const char *nw, const char *old) {\n"
              "  if (!sp_dedit_n || sp_class_sclass_p(k)) return;\n"
              "  sp_sym s = sp_sym_intern(old);\n"
              "  sp_PolyArray *a = sp_class_ancestors(k);\n"
              "  for (sp_int i = 0; a && i < a->len; i++) {\n"
              "    sp_Class x = sp_unbox_class(a->data[i]);\n"
              "    sp_int e = sp_dedit_last(x, s);\n"
              "    if (e < 0) { if (sp_refl_method_defined_tab(x, old, 15, 0)) return; continue; }\n"
              "    if (sp_dedit_log[e].rm == 1) continue;\n"
              "    if (sp_dedit_log[e].rm == 0) return;\n"
              "    sp_dedit_add(k, sp_sym_intern(nw), 2, sp_dedit_cell_of(nw), sp_dedit_log[e].vis);\n"
              "    return;\n"
              "  }\n}\n");
  /* a call from outside (caller: the class of the caller's self, -1 where it is no instance of the program's; safe,
     a `&.` call, which a nil receiver does not make): the nearest entry's visibility, where the log gave one, or the
     method's own, which the call was compiled for */
  buf_puts(b, "SP_COLD SP_NOINLINE static void sp_dedit_vis_check(sp_RbVal v, const char *name, sp_int caller, int safe) {\n"
              "  if (safe && v.tag == SP_TAG_NIL) return;\n"
              "  sp_Class k = sp_poly_class_val(v);\n"
              "  if (sp_class_sclass_p(k)) return;\n"
              "  sp_sym s = sp_sym_intern(name);\n"
              "  sp_PolyArray *a = sp_class_ancestors(k);\n"
              "  for (sp_int i = 0; a && i < a->len; i++) {\n"
              "    sp_Class x = sp_unbox_class(a->data[i]);\n"
              "    sp_int e = sp_dedit_last(x, s);\n"
              "    if (e < 0) { if (sp_refl_method_defined_tab(x, name, 15, 0)) return; continue; }\n"
              "    if (sp_dedit_log[e].rm == 1) continue;\n"
              "    int vis = sp_dedit_log[e].rm >= 2 ? sp_dedit_log[e].vis : 1;\n"
              "    if (vis == 1 || (vis == 2 && caller >= 0 && sp_dedit_below(caller, x.cls_id))) return;\n"
              "    sp_exc_stage_recv(v);\n"
              "    sp_raise_nomethod(sp_sprintf(\"%s method '%s' called for %s\", vis == 2 ? \"protected\" : \"private\", name, sp_nomethod_recv_desc(v)));\n"
              "  }\n}\n");
}
/* Is call id one from outside that a visibility edit may close: on an
   explicit receiver other than self, not a send's (send reaches a private
   method) and not a `&.` (which emit_dedit_site leaves)? */
static int dedit_site_call(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  const char *nm = view_swap_name(c, id);
  return recv >= 0 && nm && !is_send_family(nm) && !(id >= 0 && id == c->dedit_open_node) && !dedit_call_vis_exempt(nt, id);
}
static int g_dedit_site = -1;
/* The class of the caller's self, for a protected method, as call id's site
   reads it: an instance method's, else none (-1) */
static void dedit_caller(Compiler *c, int id, char *caller, size_t cap) {
  const Scope *s = comp_scope_of(c, id);
  if (s && !s->is_cmethod && s->class_id >= 0 && dedit_guard_scope(c, s) && g_cg.self.self && g_cg.self.self_deref &&
      sp_streq(g_cg.self.self_deref, "->") && strlen(g_cg.self.self) < 100)
    snprintf(caller, cap, "(%s)->cls_id", g_cg.self.self);
  else snprintf(caller, cap, "-1");
}
/* Does the visibility check of call id (emit_dedit_site) read self, as the caller's class? */
int dedit_site_reads_self(Compiler *c, int id) {
  if (nt_kind(c->nt, id) != NK_CallNode || nt_ref(c->nt, id, "receiver") < 0 || !dedit_on(c) ||
      (!DEDIT_HAS(DEDIT_VIS) && !DEDIT_HAS(DEDIT_ALIAS)) || id >= g_de.nread || !dedit_site_call(c, id) ||
      dedit_cell(c, view_swap_name(c, id)) < 0)
    return 0;
  const Scope *s = comp_scope_of(c, id);
  return s && !s->is_cmethod && s->class_id >= 0 && dedit_guard_scope(c, s);
}
/* See codegen_call_arms.h. */
void emit_dedit_inline_site(Compiler *c, int id, const char *self, Buf *b) {
  if (!dedit_on(c) || (!DEDIT_HAS(DEDIT_VIS) && !DEDIT_HAS(DEDIT_ALIAS)) || id >= g_de.nread || !dedit_site_call(c, id))
    return;
  const char *nm = view_swap_name(c, id);
  int cell = dedit_cell(c, nm);
  if (cell < 0) return;
  char caller[160];
  dedit_caller(c, id, caller, sizeof caller);
  buf_printf(b, "  if (SP_UNLIKELY(sp_dedit_c[%d]) && (%s)) sp_dedit_vis_check(sp_box_obj((void *)(%s), (%s)->cls_id), \"",
             cell, self, self, self);
  emit_c_escaped(b, nm);
  buf_printf(b, "\", %s, 0);\n", caller);
  g_de.read[id] = 1;
}
/* Does node n (a call's arguments and block, below it) hold a block or a lambda? */
static int dedit_has_block(Compiler *c, int n, int depth) {
  const NodeTable *nt = c->nt;
  if (n < 0 || depth > 64) return depth > 64;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_BlockNode || k == NK_LambdaNode || k == NK_DefNode || k == NK_ClassNode || k == NK_ModuleNode) return 1;
  for (int i = 0, nr = nt_num_refs(nt, n); i < nr; i++) if (dedit_has_block(c, nt_ref_at(nt, n, i), depth + 1)) return 1;
  for (int i = 0, na = nt_num_arrs(nt, n); i < na; i++) {
    int m = 0;
    const int *v = nt_arr_at(nt, n, i, &m);
    for (int j = 0; j < m; j++) if (dedit_has_block(c, v[j], depth + 1)) return 1;
  }
  return 0;
}
/* See codegen_call_arms.h. A guarded method's call from outside reads the
   log once its name's cell is set (sp_dedit_vis_check): the receiver, a
   program object, is checked ahead of the call, held in a temp where
   reading it twice would run it twice. */
int dedit_site_pending(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  return id != g_dedit_site && nt_kind(nt, id) == NK_CallNode && dedit_on(c) &&
         (DEDIT_HAS(DEDIT_VIS) || DEDIT_HAS(DEDIT_ALIAS)) && id < g_de.nread && dedit_site_call(c, id) &&
         dedit_cell(c, view_swap_name(c, id)) >= 0;
}
int emit_dedit_site(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  if (!dedit_site_pending(c, id)) return 0;
  const char *nm = view_swap_name(c, id);
  int cell = dedit_cell(c, nm), recv = nt_ref(nt, id, "receiver");
  if (cell < 0) return 0;
  Repr r = repr_of(c, recv);
  int boxed = r.kind == RK_BOXED || r.as_ty == TY_POLY;
  /* (a program object's pointer is boxed by its class id where the check runs; any other value as it is) */
  int obj = 0;
  if (!boxed && r.kind == RK_PTR && ty_is_object(r.as_ty) && ty_object_class(r.as_ty) < c->nclasses) {
    const ClassInfo *k = &c->classes[ty_object_class(r.as_ty)];
    obj = !k->is_value_type && !k->is_native_class && !is_builtin_reopen(k->name);
  }
  if (!boxed && !obj && (r.kind == RK_NONE || ty_is_nil_or_void(r.as_ty))) return 0;
  char caller[160];
  dedit_caller(c, id, caller, sizeof caller);
  /* (a receiver read plainly is read again; another is held in a temp: the statement's prelude where there is
     one, as the call's own operands may be written there and read it, else a statement expression) */
  int plain = dedit_plain(c, recv), sv = g_argov.n, pre = !plain && g_pre && b != g_pre;
  Buf db; memset(&db, 0, sizeof db);
  if (!plain && dedit_hold(c, recv, &db) < 0) { view_unbind(sv); free(db.p); return 0; }
  if (pre) { emit_indent(g_pre, g_indent); buf_printf(g_pre, "%s\n", db.p); }
  else if (!plain) buf_printf(b, "({ %s", db.p);
  free(db.p);
  /* (the receiver boxed, as its temp or its plain read: a program object's pointer by its class id) */
  Buf rb, vb; memset(&rb, 0, sizeof rb); memset(&vb, 0, sizeof vb);
  emit_expr(c, recv, &rb);
  const char *rv = rb.p ? rb.p : "0";
  Buf gb; memset(&gb, 0, sizeof gb);
  if (obj) buf_printf(&gb, "(%s)", rv); else buf_puts(&gb, "1");
  int vbx = 0;
  if (obj) buf_printf(&vb, "sp_box_obj((%s), (%s)->cls_id)", rv, rv);
  else emit_boxed(c, recv, &vb);
  int safe = comp_safe_nav(c, id) ? 1 : 0;
  buf_printf(b, "%s(SP_UNLIKELY(sp_dedit_c[%d]) && %s ? sp_dedit_vis_check(%s, \"", plain || pre ? "(" : "", cell,
             gb.p, vb.p + vbx);
  emit_c_escaped(b, nm);
  buf_printf(b, "\", %s, %d) : (void)0)%s ", caller, safe, plain || pre ? "," : ";");
  int svs = g_dedit_site;
  g_dedit_site = id;
  /* (a method declared private or protected that an edit may open: the call as a public one's, where the log
     opened it; once more in its own form, which refuses it. Not a call whose arguments or block hold a block, which
     each emission would define again) */
  if (DEDIT_HAS(DEDIT_VIS) && dedit_vis_name_closed(c, nm) && !dedit_has_block(c, id, 0)) {
    buf_printf(b, "(SP_UNLIKELY(sp_dedit_c[%d]) && %s ? sp_dedit_vis_open(%s, \"", cell, gb.p, vb.p + vbx);
    emit_c_escaped(b, nm);
    buf_printf(b, "\", %s) : 0) ? ", caller);
    int tok = view_push_dedit_open(c, id);
    emit_call(c, id, b);
    view_pop(c, tok);
    buf_puts(b, " : ");
  }
  emit_call(c, id, b);
  g_dedit_site = svs;
  view_unbind(sv);
  buf_puts(b, plain || pre ? ")" : "; })");
  free(rb.p); free(vb.p); free(gb.p);
  g_de.read[id] = 1;
  return 1;
}
/* The new and old names of alias id (`alias new old`, or `alias_method :new, :old` on self) in a class body: 0
   where it is none, or the program has no visibility edit */
static int dedit_alias_names(Compiler *c, int id, const char **nw, const char **old) {
  const NodeTable *nt = c->nt;
  if (g_cg.self.class_body_id < 0 || g_cg.self.class_body_id >= c->nclasses || !dedit_on(c) || !DEDIT_HAS(DEDIT_VIS)) return 0;
  int a = -1, o = -1;
  if (nt_kind(nt, id) == NK_AliasMethodNode) { a = nt_ref(nt, id, "new_name"); o = nt_ref(nt, id, "old_name"); }
  else if (nt_kind(nt, id) == NK_CallNode && nt_name_is(nt, id, SYM_ALIAS_METHOD) && nt_ref(nt, id, "block") < 0 &&
           (nt_ref(nt, id, "receiver") < 0 || nt_kind(nt, nt_ref(nt, id, "receiver")) == NK_SelfNode)) {
    int an; const int *av = nt_call_args(nt, id, &an);
    if (an != 2 || !av) return 0;
    a = av[0]; o = av[1];
  }
  if (a < 0 || o < 0) return 0;
  NodeKind ak = nt_kind(nt, a), ok = nt_kind(nt, o);
  if ((ak != NK_SymbolNode && ak != NK_StringNode) || (ok != NK_SymbolNode && ok != NK_StringNode)) return 0;
  *nw = nt_str(nt, a, ak == NK_SymbolNode ? "value" : "content");
  *old = nt_str(nt, o, ok == NK_SymbolNode ? "value" : "content");
  return *nw && *old;
}
/* See codegen_call_arms.h. The alias the class body makes stands as it was
   compiled; where it runs, the log gives the new name the visibility it
   gave the old one (sp_dedit_alias_copy). */
int emit_dedit_alias_copy(Compiler *c, int id, Buf *b, int indent) {
  const char *nw = NULL, *old = NULL;
  if (!dedit_alias_names(c, id, &nw, &old)) return 0;
  if (!b) return 1;
  emit_indent(b, indent);
  buf_printf(b, "sp_dedit_alias_copy(((sp_Class){%d}), \"", g_cg.self.class_body_id);
  emit_c_escaped(b, nw);
  buf_puts(b, "\", \"");
  emit_c_escaped(b, old);
  buf_puts(b, "\");\n");
  return 1;
}
/* See codegen_call_arms.h. A def in a class body makes the class's own
   method anew where it runs: what the log said of the name on the class
   (an undef, a remove, a visibility, an alias) no longer stands
   (sp_dedit_redef). */
int emit_dedit_redef(Compiler *c, int id, Buf *b, int indent) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_DefNode || nt_ref(nt, id, "receiver") >= 0 || g_cg.self.class_body_id < 0 ||
      g_cg.self.class_body_id >= c->nclasses || !dedit_on(c))
    return 0;
  const char *nm = nt_str(nt, id, "name");
  if (!nm) return 0;
  emit_indent(b, indent);
  buf_printf(b, "sp_dedit_redef(((sp_Class){%d}), \"", g_cg.self.class_body_id);
  emit_c_escaped(b, nm);
  buf_puts(b, "\");\n");
  return 1;
}
/* See codegen_call_arms.h. */
void emit_dedit_runtime(Compiler *c, Buf *b) {
  if (!dedit_on(c)) return;
  /* (rm, the entry's kind: 0 an undef, which stops the lookup; 1 a remove, which takes the class's own method away;
     2 a visibility the run gave (vis: 1 public, 2 protected, 4 private), which stands as the class's own entry;
     3 an alias, with the visibility its old method had (vis); 4 a singleton method of the class, sym its name) */
  buf_puts(b, "typedef struct { sp_int cls; sp_sym sym; int rm; int vis; } sp_dedit_ent;\n"
              "static sp_dedit_ent *sp_dedit_log;\n"
              "static sp_int sp_dedit_n, sp_dedit_cap;\n");
  buf_printf(b, "static unsigned char sp_dedit_c[%d];\n", g_de.nnames ? g_de.nnames : 1);
  buf_puts(b, "static int sp_dedit_supported(sp_int cls, const char *n);\n");
  buf_puts(b, "static int sp_dedit_has(sp_Class k, sp_sym s, int rm) {\n"
              "  for (sp_int i = 0; i < sp_dedit_n; i++)\n"
              "    if (sp_dedit_log[i].cls == k.cls_id && sp_dedit_log[i].sym == s && sp_dedit_log[i].rm == rm) return 1;\n"
              "  return 0;\n}\n");
  /* the newest entry for instance method name s on class k, or -1 */
  buf_puts(b, "static sp_int sp_dedit_last(sp_Class k, sp_sym s) {\n"
              "  for (sp_int i = sp_dedit_n - 1; i >= 0; i--)\n"
              "    if (sp_dedit_log[i].cls == k.cls_id && sp_dedit_log[i].sym == s && sp_dedit_log[i].rm != 4) return i;\n"
              "  return -1;\n}\n");
  /* is class owner among k's ancestors? */
  buf_puts(b, "static int sp_dedit_anc(sp_Class k, sp_int owner) {\n"
              "  sp_PolyArray *a = sp_class_ancestors(k);\n"
              "  for (sp_int i = 0; a && i < a->len; i++) if (sp_unbox_class(a->data[i]).cls_id == owner) return 1;\n"
              "  return 0;\n}\n");
  /* the log's answer for the name on k, with visibility mask: -1 where it
     changes nothing, 0 where an undef on k (or, inherit, on an ancestor
     ahead of the name's nearest definition) takes it away, or a remove
     left nothing behind, else what the nearest definition a remove
     uncovered answers, or the visibility the nearest entry gave */
  buf_puts(b, "static int sp_dedit_says(sp_Class k, const char *name, int mask, int inherit) {\n"
              "  if (!sp_dedit_n || sp_class_sclass_p(k)) return -1;\n"
              "  sp_int j = sp_dedit_n;\n"
              "  while (j > 0 && !sp_str_eq_cstr(sp_sym_to_s(sp_dedit_log[j-1].sym), name)) j--;\n"
              "  if (!j) return -1;\n"
              "  sp_sym s = sp_dedit_log[j-1].sym;\n"
              "  if (!inherit) {\n"
              "    sp_int e = sp_dedit_last(k, s);\n"
              "    return e < 0 ? -1 : sp_dedit_log[e].rm < 2 ? 0 : (sp_dedit_log[e].vis & mask) != 0;\n"
              "  }\n"
              "  sp_PolyArray *a = sp_class_ancestors(k);\n"
              "  int gone = 0;\n"
              "  for (sp_int i = 0; a && i < a->len; i++) {\n"
              "    sp_Class x = sp_unbox_class(a->data[i]);\n"
              "    sp_int e = sp_dedit_last(x, s);\n"
              "    if (e >= 0 && sp_dedit_log[e].rm == 0) return 0;\n"
              "    if (e >= 0 && sp_dedit_log[e].rm >= 2) return (sp_dedit_log[e].vis & mask) != 0;\n"
              "    if (e >= 0) { gone = 1; continue; }\n"
              "    if (sp_refl_method_defined_tab(x, name, 15, 0)) return gone ? sp_refl_method_defined_tab(x, name, mask, 0) : -1;\n"
              "  }\n"
              "  return gone ? 0 : -1;\n}\n");
  buf_puts(b, "static int sp_refl_method_defined_log(sp_Class k, const char *name, int mask, int inherit, int site_answer) {\n"
              "  int a = sp_dedit_says(k, name, mask, inherit);\n"
              "  return a >= 0 ? a : site_answer >= 0 ? site_answer : sp_refl_method_defined_tab(k, name, mask, inherit);\n}\n");
  /* a guarded method's entry once its name's cell is set: the receiver's
     class and the classes up to the method's own (owner); an undef there
     raises, and a remove of the owner's hands the call on (1) where fwd,
     the method having one behind it, or raises */
  buf_puts(b, "SP_COLD SP_NOINLINE static int sp_dedit_check(void *self, sp_int rcls, sp_int owner, const char *name, int fwd) {\n"
              "  sp_sym s = sp_sym_intern(name);\n"
              "  sp_Class cur = {rcls, NULL};\n"
              "  int sup = 0;\n"
              "  for (int i = 0; i < 4096 && cur.cls_id >= 0; i++) {\n"
              "    int rm = sp_dedit_has(cur, s, 1);\n"
              "    if (sp_dedit_has(cur, s, 0) || (cur.cls_id == owner && rm && !fwd)) {\n"
              "      sp_RbVal v = sp_box_obj(self, (int)rcls);\n"
              "      if (!sup) sp_raise_nomethod(sp_nomethod_msg(name, v));\n"
              "      sp_exc_stage_recv(v);\n"
              "      sp_raise_cls(\"NoMethodError\", sp_sprintf(\"super: no superclass method '%s' for %s\", name, sp_nomethod_recv_desc(v)));\n"
              "    }\n"
              "    if (cur.cls_id == owner) return rm;\n"
              "    if (!rm && sp_refl_method_defined_tab(cur, name, 15, 0)) sup = 1;\n"
              "    cur = sp_class_superclass(cur);\n"
              "  }\n"
              "  return 0;\n}\n");
  /* a lister's list (of the visibilities mask, k's own methods or, inherit, its ancestors' too) as the log has it:
     less the names it closed or took away, with those an edit or an alias opened, after them */
  buf_puts(b, "static sp_PolyArray *sp_dedit_relist(int is, sp_Class k, int inherit, int mask, sp_PolyArray *a) {\n"
              "  if (!sp_dedit_n || !is || !a || sp_class_sclass_p(k)) return a;\n"
              "  SP_GC_SAVE();\n"
              "  SP_GC_ROOT(a);\n"
              "  sp_PolyArray *r = sp_PolyArray_new();\n"
              "  SP_GC_ROOT(r);\n"
              "  for (sp_int i = 0; i < a->len; i++) {\n"
              "    sp_RbVal e = a->data[i];\n"
              "    if (e.tag == SP_TAG_SYM && sp_dedit_says(k, sp_sym_to_s((sp_sym)e.v.i), mask, inherit) == 0) continue;\n"
              "    sp_PolyArray_push(r, e);\n"
              "  }\n"
              "  for (sp_int i = 0; i < sp_dedit_n; i++) {\n"
              "    sp_dedit_ent *d = &sp_dedit_log[i];\n"
              "    if (d->rm < 2 || d->rm == 4 || (d->cls != k.cls_id && (!inherit || !sp_dedit_anc(k, d->cls)))) continue;\n"
              "    if (sp_dedit_says(k, sp_sym_to_s(d->sym), mask, inherit) != 1) continue;\n"
              "    int dup = 0;\n"
              "    for (sp_int j = 0; j < r->len && !dup; j++) dup = r->data[j].tag == SP_TAG_SYM && (sp_sym)r->data[j].v.i == d->sym;\n"
              "    if (!dup) sp_PolyArray_push(r, sp_box_sym(d->sym));\n"
              "  }\n"
              "  return r;\n}\n");
  buf_puts(b, "static sp_RbVal sp_dedit_relist_v(int is, sp_Class k, int inherit, int mask, sp_RbVal v) {\n"
              "  if (!sp_dedit_n || v.tag != SP_TAG_OBJ || v.cls_id != SP_BUILTIN_POLY_ARRAY) return v;\n"
              "  return sp_box_obj(sp_dedit_relist(is, k, inherit, mask, (sp_PolyArray *)v.v.p), SP_BUILTIN_POLY_ARRAY);\n}\n");
  buf_puts(b, "static void sp_dedit_add(sp_Class k, sp_sym s, int rm, int cell, int vis) {\n"
              "  if (cell >= 0) sp_dedit_c[cell] = 1;\n"
              "  if (sp_dedit_n == sp_dedit_cap) {\n"
              "    sp_dedit_cap = sp_dedit_cap ? sp_dedit_cap * 2 : 8;\n"
              "    sp_dedit_log = realloc(sp_dedit_log, sizeof *sp_dedit_log * (size_t)sp_dedit_cap);\n"
              "    if (!sp_dedit_log) abort();\n"
              "  }\n"
              "  sp_dedit_log[sp_dedit_n].cls = k.cls_id;\n"
              "  sp_dedit_log[sp_dedit_n].sym = s;\n"
              "  sp_dedit_log[sp_dedit_n].rm = rm;\n"
              "  sp_dedit_log[sp_dedit_n].vis = vis;\n"
              "  sp_dedit_n++;\n}\n");
  /* a def of the name on k where it runs: k's own entries of it go */
  buf_puts(b, "static void sp_dedit_redef(sp_Class k, const char *name) {\n"
              "  if (!sp_dedit_n) return;\n"
              "  sp_sym s = sp_sym_intern(name);\n"
              "  sp_int n = 0;\n"
              "  for (sp_int i = 0; i < sp_dedit_n; i++)\n"
              "    if (sp_dedit_log[i].cls != k.cls_id || sp_dedit_log[i].sym != s || sp_dedit_log[i].rm == 4) sp_dedit_log[n++] = sp_dedit_log[i];\n"
              "  sp_dedit_n = n;\n}\n");
  /* Formatting the message and boxing a String name can each collect.
     Build and root the metadata before formatting, independent of C
     argument evaluation order. Only undef_method gives a String #name. */
  buf_puts(b, "enum { SP_DEDIT_UNDEF, SP_DEDIT_REMOVE, SP_DEDIT_LOOKUP };\n"
              "static SP_NORETURN void sp_dedit_name_err(sp_Class k, const char *name, int edit) {\n"
              "  SP_GC_ROOT_STR(name);\n"
              "  sp_RbVal xname = edit == SP_DEDIT_UNDEF ? sp_box_str_new(name) : sp_box_sym(sp_sym_intern(name));\n"
              "  SP_GC_ROOT_RBVAL(xname);\n"
              "  const char *owner = sp_class_to_s(k); SP_GC_ROOT_STR(owner);\n"
              "  const char *msg = edit == SP_DEDIT_REMOVE ? sp_sprintf(\"method '%s' not defined in %s\", name, owner)\n"
              "    : sp_sprintf(\"undefined method '%s' for %s '%s'\", name, sp_class_is_module_val(k) ? \"module\" : \"class\", owner);\n"
              "  sp_Exception *e = sp_exc_new(\"NameError\", msg);\n"
              "  SP_GC_ROOT(e);\n"
              "  e->xname = xname;\n"
              "  e->xrecv = sp_box_class(k);\n"
              "  e->has_recv = 1;\n"
              "  sp_raise_exc(e);\n"
              "  SP_UNREACHABLE();\n}\n");
  /* A static word already updates the program's visibility cells. Where
     an edit overrides them, the same word must update that entry too. */
  buf_puts(b, "static void sp_dedit_word(sp_Class k, const char *name, int vis) {\n"
              "  int present = sp_dedit_says(k, name, 7, 1);\n"
              "  if (present < 0) return;\n"
              "  if (!present) sp_dedit_name_err(k, name, SP_DEDIT_LOOKUP);\n"
              "  sp_sym s = sp_sym_intern(name);\n"
              "  sp_int i = sp_dedit_last(k, s);\n"
              "  if (i >= 0 && sp_dedit_log[i].rm >= 2) sp_dedit_log[i].vis = vis;\n"
              "  else if (!sp_dedit_says(k, name, vis, 1)) sp_dedit_add(k, s, 2, -1, vis);\n}\n");
  buf_puts(b, "static void sp_dedit_undef(sp_Class k, const char *name) {\n"
              "  if (!sp_refl_method_defined_log(k, name, 7, 1, -1))\n"
              "    sp_dedit_name_err(k, name, SP_DEDIT_UNDEF);\n"
              "  sp_sym s = sp_sym_intern(name);\n"
              "  sp_Class d = k;\n"
              "  int logged = 0;\n"
              "  sp_PolyArray *a = sp_class_ancestors(k);\n"
              "  for (sp_int i = 0; a && i < a->len; i++) {\n"
              "    sp_Class x = sp_unbox_class(a->data[i]);\n"
              "    sp_int e = sp_dedit_last(x, s);\n"
              "    if (e >= 0 && sp_dedit_log[e].rm == 3) { logged = 1; break; }\n"
              "    if (!sp_dedit_has(x, s, 1) && sp_refl_method_defined_tab(x, name, 15, 0)) { d = x; break; }\n"
              "  }\n"
              "  /* (a name an alias by a run-time name made: the log's alone, which no code of the program calls) */\n"
              "  int cell = logged ? -1 : sp_dedit_supported(d.cls_id, name);\n"
              "  if (cell < -1)\n"
              "    sp_raise_cls(\"NotImplementedError\", sp_sprintf(\"spinel: undef_method of '%s' by a name the run gives, a method the program's code names where it cannot read the run's undefs, is not supported yet (see docs/limitations.md)\", name));\n"
              "  if (sp_dedit_has(k, s, 0)) return;\n"
              "  sp_dedit_add(k, s, 0, cell, 0);\n}\n");
  /* a remove: the class's own method, not one an undef or a remove took away */
  buf_puts(b, "static void sp_dedit_remove(sp_Class k, const char *name) {\n"
              "  sp_sym s = sp_sym_intern(name);\n"
              "  sp_int e = sp_dedit_last(k, s);\n"
              "  int logged = e >= 0 && sp_dedit_log[e].rm == 3;\n"
              "  if (sp_class_sclass_p(k) || (!logged && (!sp_refl_method_defined_tab(k, name, 15, 0) || sp_dedit_has(k, s, 0) || sp_dedit_has(k, s, 1))))\n"
              "    sp_dedit_name_err(k, name, SP_DEDIT_REMOVE);\n"
              "  /* (a name an alias by a run-time name made: the log's alone, which no code of the program calls) */\n"
              "  int cell = logged ? -1 : sp_dedit_supported(k.cls_id, name);\n"
              "  if (cell < -1)\n"
              "    sp_raise_cls(\"NotImplementedError\", sp_sprintf(\"spinel: remove_method of '%s' by a name the run gives, a method the program's code names where it cannot read the run's removes, is not supported yet (see docs/limitations.md)\", name));\n"
              "  sp_dedit_add(k, s, 1, cell, 0);\n}\n");
  if (DEDIT_HAS(DEDIT_VIS) || DEDIT_HAS(DEDIT_ALIAS)) emit_dedit_runtime_vis(b);
  /* a singleton method the run defines: one no code of the program reaches but by the log (dedit_sdef_unsupported) */
  if (DEDIT_HAS(DEDIT_SDEF))
    buf_puts(b, "static sp_RbVal sp_dedit_sdef(sp_Class k, const char *name) {\n"
                "  sp_sym s = sp_sym_intern(name);\n"
                "  sp_dedit_add(k, s, 4, -1, 1);\n"
                "  return sp_box_sym(s);\n}\n");
}

/* What the program's code names, read once the code is written: the names
   it reaches (seen: a call's, a literal name a send, a reflective call, a
   `&:name`, a super or an alias names), those it names where the site does
   not read the log (obs), whether a send by a name the run gives may reach
   any method (every_a: no name is free) and whether a site names or lists
   any method without reading the log (every_b: no name is guarded either). */
typedef struct { ANameHash seen, obs; int every_a, every_b; } DeditSurvey;
static void dedit_survey(Compiler *c, DeditSurvey *sv) {
  const NodeTable *nt = c->nt;
  memset(sv, 0, sizeof *sv);
  /* (the arms a send's lowering made for a send that is a visibility edit: never written, the edit is) */
  unsigned char *arm = (unsigned char *)sp_xcalloc((size_t)nt->count + 1, 1);
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int na = 0; const int *as = dedit_edit_call(c, id) == DEDIT_VIS ? nt_arr(nt, id, "dyn_send_arms", &na) : NULL;
    for (int i = 0; i < na; i++) if (as[i] >= 0 && as[i] < nt->count) arm[as[i]] = 1;
  }
  for (int id = 0; id < nt->count && !sv->every_b; id++) {
    NodeKind k = nt_kind(nt, id);
    int read = id < g_de.nread && g_de.read[id];
    /* (code that never runs, a method no call reaches, names nothing) */
    { int sc = c->nscope[id]; if (arm[id] || (sc >= 0 && sc < c->nscopes && !comp_scope_may_run(c, sc))) continue; }
    if (k == NK_CallNode) {
      const char *nm = nt_str(nt, id, "name");
      if (!nm) continue;
      dedit_note(&sv->seen, nm);
      /* (an edit that goes into the log: dedit_refuse_unsupported reads its names; a module method's, the source of
         the copies an extend makes, which are such edits, dedit_settle) */
      if (dedit_edit_call(c, id) || dedit_module_remove(c, id)) continue;
      if (dedit_lister_call(nm) && !read) sv->every_b = 1;
      /* (a call from outside that does not check the log, where a visibility edit may close the method) */
      if (DEDIT_HAS(DEDIT_VIS) && !read && dedit_site_call(c, id)) dedit_note(&sv->obs, nm);
      int an; const int *av = nt_call_args(nt, id, &an);
      if (dedit_sender_call(nm)) {
        for (int i = 0; av && i < an && i < 1; i++) {
          NodeKind ak = nt_kind(nt, av[i]);
          if (ak == NK_SymbolNode) dedit_note(&sv->seen, nt_str(nt, av[i], "value"));
          else if (ak == NK_StringNode) dedit_note(&sv->seen, nt_str(nt, av[i], "content"));
          else sv->every_a = 1;
        }
        continue;
      }
      if (!dedit_observer_call(nm)) continue;
      for (int i = 0; av && i < an; i++) {
        NodeKind ak = nt_kind(nt, av[i]);
        const char *lit = ak == NK_SymbolNode ? nt_str(nt, av[i], "value") : ak == NK_StringNode ? nt_str(nt, av[i], "content") : NULL;
        if (lit) { dedit_note(&sv->seen, lit); if (!read) dedit_note(&sv->obs, lit); }
        /* (a name the run gives: any method; a method_defined? of one reads the log) */
        else if ((i == 0 || (i == 1 && is_alias_method_name(nm))) && !is_method_defined_query(nm) && !read)
          sv->every_b = 1;
      }
    } else if (k == NK_BlockArgumentNode) {
      int e = nt_ref(nt, id, "expression");
      if (e >= 0 && nt_kind(nt, e) == NK_SymbolNode) dedit_note(&sv->seen, nt_str(nt, e, "value"));
      /* (a `&:name` calls from outside, without the log) */
      if (e >= 0 && nt_kind(nt, e) == NK_SymbolNode && DEDIT_HAS(DEDIT_VIS)) dedit_note(&sv->obs, nt_str(nt, e, "value"));
    } else if (k == NK_SuperNode || k == NK_ForwardingSuperNode) {
      const Scope *s = comp_scope_of(c, id);
      if (s) dedit_note(&sv->seen, s->name);
    } else if (k == NK_AliasMethodNode) {
      int nn = nt_ref(nt, id, "new_name"), on = nt_ref(nt, id, "old_name");
      if (nn >= 0 && nt_kind(nt, nn) == NK_SymbolNode) { dedit_note(&sv->seen, nt_str(nt, nn, "value")); dedit_note(&sv->obs, nt_str(nt, nn, "value")); }
      if (on >= 0 && nt_kind(nt, on) == NK_SymbolNode) { dedit_note(&sv->seen, nt_str(nt, on, "value")); dedit_note(&sv->obs, nt_str(nt, on, "value")); }
    }
  }
  free(arm);
}
static void dedit_names_free(ANameHash *h) {
  for (int i = 0; i < h->n; i++) free((char *)h->key[i]);
  anh_free(h);
}
/* Is scope sc a guarded method sp_dedit_supported answers its cell for? */
static int dedit_supported_scope(Compiler *c, const DeditSurvey *sv, const Scope *sc) {
  char nm[256];
  return !sv->every_b && !g_de.mm && dedit_guard_scope(c, sc) && !strchr(sc->name, '#') &&
         !anh_has(&sv->obs, dedit_ruby_name(sc->name, nm, sizeof nm)) && dedit_cell(c, sc->name) >= 0;
}
/* Is scope sc a free one: a method of the program's that its code reaches in no way? */
static int dedit_free_scope(Compiler *c, const DeditSurvey *sv, const Scope *sc) {
  const char *n = sc->name;
  return !sv->every_a && !sv->every_b && n && !strchr(n, '#') && sc->class_id >= 0 && !sc->is_cmethod &&
         !anh_has(&sv->seen, n) && !dedit_hook_name(c, n) && !dsend_builtin_name(c, n);
}
static int dedit_free_name(Compiler *c, const DeditSurvey *sv, const char *n) {
  for (int s = 0; s < c->nscopes; s++)
    if (c->scopes[s].name && sp_streq(c->scopes[s].name, n) && dedit_free_scope(c, sv, &c->scopes[s])) return 1;
  return 0;
}
/* Does a builtin answer name n on the instances of class k? */
static int dedit_builtin_answers(Compiler *c, int k, const char *n) {
  if (!comp_plain_class(c, k)) return dsend_builtin_name(c, n);
  if (builtin_every_object_answers(n, 0) || object_private_method_name(n)) return 1;
  for (int i = 0; kernel_private_method_at(i); i++) if (sp_streq(kernel_private_method_at(i), n)) return 1;
  return 0;
}
/* Does an attribute (attr_*, a Struct member) answer name n on class k? */
static int dedit_attr_answers(Compiler *c, int k, const char *n) {
  MethodLookup ml; memset(&ml, 0, sizeof ml);
  if (call_target(c, -1, k, n, CT_ATTR, &ml) < 0 && ml.kind == ML_ATTR) return 1;
  size_t l = strlen(n);
  if (l < 2 || l >= 256 || n[l - 1] != '=') return 0;
  char base[256];
  memcpy(base, n, l - 1); base[l - 1] = 0;
  memset(&ml, 0, sizeof ml);
  return call_target(c, -1, k, base, CT_ATTR | CT_WRITER, &ml) < 0 && ml.kind == ML_ATTR;
}
/* Would an undef of name n on class k reach sp_dedit_supported's -2 (a
   method the program's code names where it cannot read the log): what
   answers n nearest on k's chain is no guarded method of a cell (an
   attribute, a builtin's, any other method of the program's), and n is no
   free name. A name nothing on the chain answers raises NameError. */
static int dedit_unsupported(Compiler *c, const DeditSurvey *sv, int k, const char *n) {
  int bad;
  if (dedit_attr_answers(c, k, n)) bad = 1;
  else {
    int mi = call_target(c, -1, k, n, CT_METHODS, NULL);
    bad = mi >= 0 ? !dedit_supported_scope(c, sv, &c->scopes[mi]) : dedit_builtin_answers(c, k, n);
  }
  return bad && !dedit_free_name(c, sv, n);
}
/* Would a remove of name n on class k take away a method the run's log
   cannot: an attribute, a builtin's own method of a reopened builtin or a
   value class, a mixin's copy, or a method of k's own that is not a guarded
   one of a cell whose entry can hand the call on (dedit_forward), and no
   free one? A name k has no method of raises NameError. */
static int dedit_remove_unsupported(Compiler *c, const DeditSurvey *sv, int k, const char *n) {
  const ClassInfo *ci = &c->classes[k];
  if (dedit_attr_answers(c, k, n)) return 1;
  if ((is_builtin_reopen(ci->name) || ci->is_value_type || ci->is_native_class) && dedit_builtin_answers(c, k, n))
    return 1;
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *sc = &c->scopes[s];
    char nm[256];
    /* (a yielding method's proc-form clone stands with the method) */
    if (sc->class_id != k || sc->is_cmethod || !sc->name || strchr(sc->name, '#') ||
        !sp_streq(dedit_ruby_name(sc->name, nm, sizeof nm), n)) continue;
    if (sc->is_include_copy || sc->is_prepend_copy || sc->is_extend_copy || sc->shadow) return 1;
    if (dedit_free_scope(c, sv, sc)) continue;
    int t = -1;
    if (!dedit_supported_scope(c, sv, sc) || dedit_forward(c, sc, &t) < 0) return 1;
  }
  return 0;
}
/* Is class k cls or below it? */
static int dedit_below(Compiler *c, int k, int cls) {
  for (int i = 0; k >= 0 && k < c->nclasses && i < 4096; i++, k = c->classes[k].parent) if (k == cls) return 1;
  return 0;
}
/* ---- the names a value may hold, read back to the literals that make them ----

   dedit_trace(v) adds to out every name value v may hold, where each is
   one the program spells or builds from such: a Symbol or a String, an
   interpolation of names (each one its parts' product), a local each of
   whose writes is such a value, a method's parameter (the arguments each
   call the call plan binds to the method hands it), the parameter of a
   block an `each` runs over such a list (a rest parameter's arguments, an
   Array literal's elements), and its to_s or to_sym. 0 where it holds
   anything else, or more names than are kept. */
enum { DEDIT_TRACE_MAX = 64 };
typedef struct { Compiler *c; ANameHash *out; int depth, ok; } DeditTrace;
static int dedit_trace(Compiler *c, int v, ANameHash *out, int depth);
static void dedit_trace_add(DeditTrace *w, const char *n) {
  if (!n || w->out->n >= DEDIT_TRACE_MAX) { w->ok = 0; return; }
  dedit_note(w->out, n);
}
/* the arguments from position i (all of them from there, rest) each call of method ms hands it */
static int dedit_trace_callers(Compiler *c, const Scope *ms, int i, int rest, ANameHash *out, int depth) {
  const NodeTable *nt = c->nt;
  char nb[256];
  const char *mn = dedit_ruby_name(ms->name, nb, sizeof nb);
  if (!mn || ms->def_node < 0) return 0;
  NT_FOREACH_KIND(nt, NK_CallNode, call) {
    const char *cn = nt_str(nt, call, "name");
    if (!cn || !sp_streq(cn, mn)) continue;
    /* (a call in code that never runs hands the method nothing) */
    { int cs = c->nscope[call]; if (cs >= 0 && cs < c->nscopes && !comp_scope_may_run(c, cs)) continue; }
    const CallPlan p = cplan_user(c, call);
    if (p.mi < 0 || p.mi >= c->nscopes || c->scopes[p.mi].def_node != ms->def_node) continue;
    int an; const int *av = nt_call_args(nt, call, &an);
    for (int k = 0; k < an; k++) if (nt_is_nonpos_arg_kind(nt_kind(nt, av[k]))) return 0;
    for (int k = i; k < an && (rest || k == i); k++) if (!dedit_trace(c, av[k], out, depth + 1)) return 0;
  }
  return 1;
}
/* the elements of list node v (a rest parameter, an Array literal) */
static int dedit_trace_elems(Compiler *c, int v, ANameHash *out, int depth) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, v) == NK_ArrayNode) {
    int en; const int *ev = nt_arr(nt, v, "elements", &en);
    for (int k = 0; k < en; k++) if (nt_kind(nt, ev[k]) == NK_SplatNode || !dedit_trace(c, ev[k], out, depth + 1)) return 0;
    return 1;
  }
  if (nt_kind(nt, v) != NK_LocalVariableReadNode) return 0;
  const Scope *s = comp_scope_of(c, v);
  const char *vn = nt_str(nt, v, "name");
  if (!s || !vn || s->rest_idx < 0 || s->rest_idx >= s->nparams || !s->pnames[s->rest_idx] ||
      !sp_streq(s->pnames[s->rest_idx], vn))
    return 0;
  /* (a rest parameter no statement of the method rebinds) */
  /* (by the nodes of its scope: a copy's own, which the index of local writes may not hold) */
  for (int id = 0; id < nt->count; id++) {
    if (c->nscope[id] != c->nscope[v] || !comp_is_local_write(nt_kind(nt, id)) || nt_is_param_kind(nt_kind(nt, id))) continue;
    const char *wn = nt_str(nt, id, "name");
    if (wn && sp_streq(wn, vn)) return 0;
  }
  return dedit_trace_callers(c, s, s->rest_idx, 1, out, depth);
}
/* local or parameter n */
static int dedit_trace_local(Compiler *c, int n, ANameHash *out, int depth) {
  const NodeTable *nt = c->nt;
  const char *vn = nt_str(nt, n, "name");
  int scope = c->nscope[n], any = 0;
  const Scope *s = comp_scope_of(c, n);
  if (!vn || scope < 0 || !s) return 0;
  for (int i = 0; i < s->nparams; i++) {
    if (!s->pnames[i] || !sp_streq(s->pnames[i], vn)) continue;
    /* (a positional parameter ahead of any rest: the argument at its place) */
    int rq = repr_scope_params(c, s->idx).nreq;
    if (i >= rq || (s->rest_idx >= 0 && i >= s->rest_idx) || !dedit_trace_callers(c, s, i, 0, out, depth)) return 0;
    any = 1;
  }
  const int *par = codegen_node_parents(c, n);
  for (int id = 0; id < nt->count; id++) {
    if (c->nscope[id] != scope || id == n) continue;
    NodeKind k = nt_kind(nt, id);
    if (k == NK_LocalVariableReadNode) continue;
    const char *wn = nt_str(nt, id, "name");
    if (!wn || !sp_streq(wn, vn)) continue;
    if (k == NK_LocalVariableWriteNode) {
      if (!dedit_trace(c, nt_ref(nt, id, "value"), out, depth + 1)) return 0;
      any = 1;
      continue;
    }
    if (k != NK_RequiredParameterNode) { if (comp_is_local_write(k) || nt_is_param_kind(k)) return 0; continue; }
    /* a block's only parameter, of an `each` over a list: RequiredParameter < Parameters < BlockParameters < Block < Call */
    int pn = par ? par[id] : -1, bp = pn >= 0 ? par[pn] : -1, bl = bp >= 0 ? par[bp] : -1, call = bl >= 0 ? par[bl] : -1;
    /* (the method's own parameter: its callers' arguments, above) */
    if (bp >= 0 && nt_kind(nt, bp) == NK_DefNode) continue;
    if (pn < 0 || nt_kind(nt, pn) != NK_ParametersNode || bp < 0 || nt_kind(nt, bp) != NK_BlockParametersNode ||
        bl < 0 || nt_kind(nt, bl) != NK_BlockNode || call < 0 || nt_kind(nt, call) != NK_CallNode ||
        nt_ref(nt, call, "block") != bl || !nt_name_is(nt, call, SYM_EACH))
      return 0;
    int rn = 0; nt_arr(nt, pn, "requireds", &rn);
    int on = 0; nt_arr(nt, pn, "optionals", &on);
    if (rn != 1 || on || nt_ref(nt, pn, "rest") >= 0 || nt_ref(nt, call, "receiver") < 0 ||
        !dedit_trace_elems(c, nt_ref(nt, call, "receiver"), out, depth + 1))
      return 0;
    any = 1;
  }
  return any;
}
static int dedit_trace_leaf(const VpLeaf *leaf, void *ud) {
  DeditTrace *w = ud;
  Compiler *c = w->c;
  const NodeTable *nt = c->nt;
  int n = leaf->node;
  NodeKind k = leaf->kind == VPK_EXPR ? nt_kind(nt, n) : NK_NONE;
  if (k == NK_SymbolNode || k == NK_StringNode) dedit_trace_add(w, nt_str(nt, n, k == NK_SymbolNode ? "value" : "content"));
  else if (k == NK_InterpolatedSymbolNode || k == NK_InterpolatedStringNode) {
    /* (each part's names, the product of them in order) */
    ANameHash acc; memset(&acc, 0, sizeof acc);
    dedit_note(&acc, "");
    int pn; const int *ps = nt_arr(nt, n, "parts", &pn);
    for (int i = 0; i < pn && w->ok; i++) {
      ANameHash part; memset(&part, 0, sizeof part);
      if (nt_kind(nt, ps[i]) == NK_StringNode) dedit_note(&part, nt_str(nt, ps[i], "content"));
      else if (nt_kind(nt, ps[i]) == NK_EmbeddedStatementsNode) {
        int sn; const int *sv = nt_arr(nt, nt_ref(nt, ps[i], "statements"), "body", &sn);
        if (sn != 1 || !dedit_trace(c, sv[0], &part, w->depth + 1)) w->ok = 0;
      }
      else w->ok = 0;
      ANameHash nx; memset(&nx, 0, sizeof nx);
      for (int a = 0; a < acc.n && w->ok; a++)
        for (int b = 0; b < part.n && w->ok; b++) {
          char cat[512];
          if (snprintf(cat, sizeof cat, "%s%s", acc.key[a], part.key[b]) >= (int)sizeof cat || nx.n >= DEDIT_TRACE_MAX) w->ok = 0;
          else dedit_note(&nx, cat);
        }
      dedit_names_free(&part);
      dedit_names_free(&acc);
      acc = nx;
    }
    for (int a = 0; a < acc.n && w->ok; a++) dedit_trace_add(w, acc.key[a]);
    dedit_names_free(&acc);
  }
  else if (k == NK_LocalVariableReadNode) { if (!dedit_trace_local(c, n, w->out, w->depth)) w->ok = 0; }
  else if (k == NK_CallNode && nt_ref(nt, n, "receiver") >= 0 && nt_ref(nt, n, "arguments") < 0 && nt_ref(nt, n, "block") < 0 &&
           (nt_name_is(nt, n, SYM_TO_S) || nt_name_is(nt, n, SYM_TO_SYM))) {
    if (!dedit_trace(c, nt_ref(nt, n, "receiver"), w->out, w->depth + 1)) w->ok = 0;
  }
  else w->ok = 0;
  return !w->ok;
}
static int dedit_trace(Compiler *c, int v, ANameHash *out, int depth) {
  if (v < 0 || depth > 12) return 0;
  DeditTrace w = { c, out, depth, 1 };
  for_each_value_position(c->nt, v, VPS_ALL | VP_WRITES, dedit_trace_leaf, &w);
  return w.ok;
}
/* Does the program define one of hooks (a method of the name, of a class or of an object)? */
static int dedit_has_scope_named(Compiler *c, const char *a, const char *b) {
  for (int s = 0; s < c->nscopes; s++)
    if (c->scopes[s].name && (sp_streq(c->scopes[s].name, a) || (b && sp_streq(c->scopes[s].name, b)))) return 1;
  return 0;
}
/* Is name n one no code of the program reaches: no call, send, reflective
   call, `&:name`, super or alias names it, no method or attribute has it
   (known), no builtin answers it, and it is no hook's? */
static int dedit_fresh_name(Compiler *c, const DeditSurvey *sv, const ANameHash *known, const char *n) {
  return n && *n && !sv->every_a && !sv->every_b && !anh_has(&sv->seen, n) && !anh_has(known, n) &&
         !dsend_builtin_name(c, n) && !dedit_hook_name(c, n);
}
/* Would alias edit u give a name the log cannot serve? `alias_method m, m`
   (one local for both) is the method it was: unless the program can see
   the difference, a remove or an undef taking away the method the alias
   kept. Another alias's new names must each be fresh (dedit_fresh_name):
   the log answers them where a reflective call asks. A program with a
   method_added hook hears of every alias. */
static int dedit_alias_unsupported(Compiler *c, const DeditSurvey *sv, const ANameHash *known, int u) {
  const NodeTable *nt = c->nt;
  int an; const int *av = nt_call_args(nt, u, &an);
  if (an != 2 || dedit_has_scope_named(c, "method_added", "singleton_method_added")) return 1;
  if (nt_kind(nt, av[0]) == NK_LocalVariableReadNode && nt_kind(nt, av[1]) == NK_LocalVariableReadNode &&
      sp_streq(nt_str(nt, av[0], "name"), nt_str(nt, av[1], "name"))) {
    { int nu = 0; nt_nodes_of_kind(nt, NK_UndefNode, &nu); if (nu > 0) return 1; }
    NT_FOREACH_KIND(nt, NK_CallNode, id) {
      const char *cn = nt_str(nt, id, "name");
      if (cn && (is_remove_method_name(cn) || is_undef_method_name(cn))) return 1;
    }
    return 0;
  }
  ANameHash nw; memset(&nw, 0, sizeof nw);
  int bad = !dedit_trace(c, av[0], &nw, 0);
  for (int i = 0; i < nw.n && !bad; i++) bad = !dedit_fresh_name(c, sv, known, nw.key[i]);
  dedit_names_free(&nw);
  return bad;
}
/* Would singleton-method edit u define a name the log cannot serve: one
   that is not fresh (dedit_fresh_name), or that its argument may hold
   past what dedit_trace reads, or in a program with a
   singleton_method_added hook? */
static int dedit_sdef_unsupported(Compiler *c, const DeditSurvey *sv, const ANameHash *known, int u) {
  int an; const int *av = nt_call_args(c->nt, u, &an);
  if (an != 1 || dedit_has_scope_named(c, "singleton_method_added", NULL)) return 1;
  ANameHash nw; memset(&nw, 0, sizeof nw);
  int bad = !dedit_trace(c, av[0], &nw, 0);
  for (int i = 0; i < nw.n && !bad; i++) bad = !dedit_fresh_name(c, sv, known, nw.key[i]);
  dedit_names_free(&nw);
  return bad;
}
/* Refuse, as master does, each run-time undef the program reaches where a
   name it may give is a method the run's log cannot take away
   (dedit_unsupported). Its names are no computed ones (dedit_edit_call),
   so each is one a literal of the program spells or a method's own name;
   it runs on its class or a class below it (a module's, on the module).
   A visibility edit is never refused: every site that may call its method
   from outside reads the log (emit_dedit_site). An alias or a singleton
   method is refused as
   master refuses it where dedit_alias_unsupported or
   dedit_sdef_unsupported says so. */
static void dedit_refuse_unsupported(Compiler *c, const DeditSurvey *sv) {
  const NodeTable *nt = c->nt;
  ANameHash names, known;
  memset(&names, 0, sizeof names); memset(&known, 0, sizeof known);
  NT_FOREACH_KIND(nt, NK_SymbolNode, id) dedit_note(&names, nt_str(nt, id, "value"));
  NT_FOREACH_KIND(nt, NK_StringNode, id) dedit_note(&names, nt_str(nt, id, "content"));
  /* (the names something of the program's answers: a method's, and an
     attribute's or a member's, as its declaring call names it) */
  for (int s = 0; s < c->nscopes; s++) {
    char nm[256];
    if (!c->scopes[s].name) continue;
    dedit_note(&names, dedit_ruby_name(c->scopes[s].name, nm, sizeof nm));
    dedit_note(&known, dedit_ruby_name(c->scopes[s].name, nm, sizeof nm));
  }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *cn = nt_str(nt, id, "name");
    if (!cn || !(!strncmp(cn, "attr", 4) || is_new_name(cn) || sp_streq(cn, "define"))) continue;
    int an; const int *av = nt_call_args(nt, id, &an);
    for (int i = 0; av && i < an; i++) {
      NodeKind ak = nt_kind(nt, av[i]);
      const char *v = ak == NK_SymbolNode ? nt_str(nt, av[i], "value") : ak == NK_StringNode ? nt_str(nt, av[i], "content") : NULL;
      if (!v || strlen(v) > 250) continue;
      char w[256];
      snprintf(w, sizeof w, "%s=", v);
      dedit_note(&known, v); dedit_note(&known, w); dedit_note(&names, w);
    }
  }
  /* (a remove the program's method_removed would hear of, or one that may take a method away whose body a call
     spliced, which cannot hand the call on) */
  int rm_any = g_de.splice_fwd;
  for (int s = 0; s < c->nscopes && !rm_any; s++)
    rm_any = c->scopes[s].name && sp_streq(c->scopes[s].name, "method_removed");
  int hit = -1;
  for (int i = 0; i < g_de.nundefs && hit < 0; i++) {
    int u = g_de.undefs[i], kind = dedit_edit_call(c, u);
    const Scope *s = comp_scope_of(c, u);
    if (!s || s->class_id < 0) continue;
    if (kind == DEDIT_ALIAS) { if (dedit_alias_unsupported(c, sv, &known, u)) hit = u; continue; }
    if (kind == DEDIT_SDEF) { if (dedit_sdef_unsupported(c, sv, &known, u)) hit = u; continue; }
    /* (a visibility edit closes or opens a method of any name: each site that may call it from outside reads the
       log, emit_dedit_site) */
    if (kind == DEDIT_VIS) continue;
    int rm = kind == DEDIT_REMOVE, bad = 0;
    if (rm && rm_any) { hit = u; break; }
    int mod = comp_class_is_module(c, &c->classes[s->class_id]);
    for (int k = 0; k < c->nclasses && !bad; k++) {
      if (rm ? !g_de.rm_below[k] : k != s->class_id && (mod || !dedit_below(c, k, s->class_id))) continue;
      for (int j = 0; j < names.n && !bad; j++) {
        const char *n = names.key[j];
        if (!n || !*n || (!anh_has(&known, n) && !dsend_builtin_name(c, n))) continue;
        if (rm ? dedit_remove_unsupported(c, sv, k, n) : dedit_unsupported(c, sv, k, n)) bad = 1;
      }
    }
    if (bad) hit = u;
  }
  dedit_names_free(&names);
  dedit_names_free(&known);
  if (hit < 0) return;
  int kind = dedit_edit_call(c, hit);
  char msg[1024];
  if (kind == DEDIT_REMOVE) unsupported_feature(c, hit, cplan_remove_method_why());
  else if (kind == DEDIT_UNDEF) unsupported_feature(c, hit, cplan_undef_method_why());
  else if (kind == DEDIT_SDEF) {
    /* (master's refusal of the singleton class it is called on) */
    int r = nt_ref(nt, hit, "receiver"), stop = 0, sv_ref = g_dedit_send_refusal;
    g_dedit_send_refusal = r;
    const char *why = cplan_feature_why(c, r, &stop, msg, sizeof msg);
    g_dedit_send_refusal = sv_ref;
    unsupported_feature(c, r, why ? why : "Object#singleton_class is not supported by AOT compilation");
  }
  else {
    unsup_message(c, hit, "call", -1, msg, sizeof msg);
    unsupported_feature(c, hit, msg);
  }
}

/* See codegen_call_arms.h: sp_dedit_supported(cls, name), the cell of the
   guarded method cls defines (-1 a free name, -2 a name the program's code
   names where it does not read the log). An undef that may give a name of
   -2 that the program spells is refused (dedit_refuse_unsupported): -2 is
   left for a name that flows past that reading of the undef's argument. */
void emit_dedit_late(Compiler *c, Buf *b) {
  if (!dedit_on(c)) return;
  DeditSurvey sv;
  dedit_survey(c, &sv);
  dedit_refuse_unsupported(c, &sv);
  buf_puts(b, "static int sp_dedit_supported(sp_int cls, const char *n) {\n");
  if (!sv.every_b) {
    /* the guarded methods, by their class */
    buf_puts(b, "  switch (cls) {\n");
    for (int k = 0; k < c->nclasses; k++) {
      int any = 0;
      for (int s = 0; s < c->nscopes; s++) {
        const Scope *sc = &c->scopes[s];
        if (sc->class_id != k || !dedit_supported_scope(c, &sv, sc)) continue;
        if (!any) buf_printf(b, "  case %d:\n", k);
        any = 1;
        buf_puts(b, "    if (!strcmp(n, \""); emit_c_escaped(b, sc->name); buf_printf(b, "\")) return %d;\n", dedit_cell(c, sc->name));
      }
      if (any) buf_puts(b, "    break;\n");
    }
    buf_puts(b, "  default: break;\n  }\n");
  }
  /* the free names: methods the program's code reaches in no way */
  ANameHash fr; memset(&fr, 0, sizeof fr);
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *sc = &c->scopes[s];
    if (!dedit_free_scope(c, &sv, sc) || anh_has(&fr, sc->name)) continue;
    dedit_note(&fr, sc->name);
    buf_puts(b, "  if (!strcmp(n, \""); emit_c_escaped(b, sc->name); buf_puts(b, "\")) return -1;\n");
  }
  dedit_names_free(&fr);
  buf_puts(b, "  (void)cls; (void)n;\n  return -2;\n}\n");
  dedit_names_free(&sv.seen);
  dedit_names_free(&sv.obs);
}
/* Name argument a, a Symbol or a String the run gives, as a C string into b */
static void dedit_emit_name_arg(Compiler *c, int a, Buf *b) {
  TyKind nty = repr_as_ty(c, a);
  if (nty == TY_POLY) {
    buf_puts(b, "sp_sym_to_s_frozen(sp_thread_local_key(");
    emit_boxed(c, a, b);
    buf_puts(b, "))");
  } else {
    buf_puts(b, nty == TY_SYMBOL ? "sp_sym_to_s_frozen(" : "(");
    emit_expr(c, a, b);
    buf_puts(b, ")");
  }
}
/* See codegen_call_arms.h. */
int emit_dedit_undef(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  int kind = dedit_edit_call(c, id);
  if (!kind) return 0;
  if (view_slot_for(id) >= 0) return 0;
  const Scope *s = comp_scope_of(c, id);
  char sb[48];
  const char *self_cls = s ? scope_self_cls_text(c, s, sb, sizeof sb) : NULL;
  int an; const int *av = nt_call_args(nt, id, &an);
  if (!self_cls) return 0;
  int send = kind == DEDIT_VIS && is_send_family(nt_str(nt, id, "name"));
  /* (a visibility word also takes an Array of names, or one splat of them) */
  int vis_list = kind == DEDIT_VIS && !send;
  for (int i = 0; i < an; i++) {
    if (vis_list && nt_kind(nt, av[i]) == NK_SplatNode) continue;
    TyKind nty = repr_as_ty(c, av[i]);
    if (nty != TY_SYMBOL && nty != TY_STRING && nty != TY_POLY && !(vis_list && ty_is_array(nty))) return 0;
  }
  int t = ++g_tmp;
  Repr rr = repr_of(c, id);
  buf_printf(b, "({ sp_Class _dk%d = %s; ", t, self_cls);
  /* (a visibility word answers its argument, or an Array of its arguments
     for several: each held boxed, and its name read from the box) */
  int vis_arg = kind == DEDIT_VIS && !send && an >= 1 && (rr.kind == RK_BOXED || rr.as_ty == TY_POLY);
  int send_arg = send && an == 2 && (rr.kind == RK_BOXED || rr.as_ty == TY_POLY);
  if (vis_arg && an > 1) buf_printf(b, "sp_PolyArray *_dva%d = sp_PolyArray_new(); SP_GC_ROOT(_dva%d); ", t, t);
  /* (each name into its temp first, in the order the arguments run) */
  int vis_splat = vis_list && an == 1 && nt_kind(nt, av[0]) == NK_SplatNode;
  const char *vword = nt_str(nt, id, "name") ? nt_str(nt, id, "name") : "private";
  if (vis_splat) {
    /* `private(*names)`: each element a name; it answers nil for none, the one
       name for one, and an Array of them for several, as CRuby's does */
    buf_printf(b, "sp_RbVal _dv%d_0 = ", t);
    emit_boxed(c, nt_ref(nt, av[0], "expression"), b);
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_dv%d_0); sp_PolyArray *_dva%d = sp_poly_to_a_arr(_dv%d_0); SP_GC_ROOT(_dva%d); "
                  "for (sp_int _di%d = 0; _di%d < _dva%d->len; _di%d++) "
                  "sp_dedit_vis(_dk%d, \"%s\", sp_sym_to_s_frozen(sp_thread_local_key(_dva%d->data[_di%d]))); ",
               t, t, t, t, t, t, t, t, t, vword, t, t);
    /* (none: CRuby's warning, as `private` with no argument in a method gives) */
    int wl; const char *wf = unsup_pos(c, id, &wl);
    char mapped[SP_OUT_PATH_MAX];
    buf_printf(b, "if (_dva%d->len == 0) fputs(\"", t);
    emit_c_escaped(b, codegen_out_path(wf, mapped, sizeof mapped));
    buf_printf(b, ":%d: warning: calling %s without arguments inside a method may not have the intended effect\\n\", stderr); ",
               wl, vword);
    if (rr.kind == RK_BOXED || rr.as_ty == TY_POLY)
      buf_printf(b, "_dva%d->len == 0 ? sp_box_nil() : _dva%d->len == 1 ? _dva%d->data[0] : sp_box_poly_array(_dva%d); })", t, t, t, t);
    else buf_puts(b, "0; })");
    goto logged;
  }
  for (int i = 0; i < an; i++) {
    if (vis_arg) {
      buf_printf(b, "sp_RbVal _dv%d_%d = ", t, i);
      emit_boxed(c, av[i], b);
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_dv%d_%d); ", t, i);
      if (an > 1) buf_printf(b, "sp_PolyArray_push(_dva%d, _dv%d_%d); ", t, t, i);
      continue;
    }
    if (vis_list) {
      /* (an argument that is an Array gives its elements' names) */
      buf_printf(b, "sp_RbVal _dv%d_%d = ", t, i);
      emit_boxed(c, av[i], b);
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_dv%d_%d); ", t, i);
      continue;
    }
    /* (`send(word, name)` answers the name, as the word does) */
    if (send_arg && i == 1) {
      buf_printf(b, "sp_RbVal _dv%d_1 = ", t);
      emit_boxed(c, av[i], b);
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_dv%d_1); const char *_dn%d_1 = sp_sym_to_s_frozen(sp_thread_local_key(_dv%d_1)); ", t, t, t);
      continue;
    }
    buf_printf(b, "const char *_dn%d_%d = ", t, i);
    dedit_emit_name_arg(c, av[i], b);
    buf_puts(b, "; ");
  }
  if (kind == DEDIT_ALIAS) buf_printf(b, "sp_dedit_alias(_dk%d, _dn%d_0, _dn%d_1); ", t, t, t);
  else if (kind == DEDIT_SDEF) {
    /* (the Symbol define_method answers; the block is the run's alone, which no code of the program reaches) */
    buf_printf(b, "sp_RbVal _dr%d = sp_dedit_sdef(_dk%d, _dn%d_0); ", t, t, t);
    if (rr.kind == RK_BOXED || rr.as_ty == TY_POLY) buf_printf(b, "_dr%d; })", t);
    else if (rr.as_ty == TY_SYMBOL) buf_printf(b, "(sp_sym)_dr%d.v.i; })", t);
    else buf_printf(b, "(void)_dr%d; 0; })", t);
  }
  else if (send) buf_printf(b, "sp_dedit_vis(_dk%d, _dn%d_0, _dn%d_1); ", t, t, t);
  for (int i = 0; i < an && (kind == DEDIT_UNDEF || kind == DEDIT_REMOVE || (kind == DEDIT_VIS && !send)); i++) {
    if (kind == DEDIT_VIS && an == 1)
      /* (one Array argument: each element a name, as CRuby's takes it; with several arguments each must be a name) */
      buf_printf(b, "if (_dv%d_0.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_dv%d_0.cls_id)) { sp_PolyArray *_dla = sp_poly_to_poly_array(_dv%d_0); SP_GC_ROOT(_dla); "
                    "for (sp_int _dli = 0; _dli < _dla->len; _dli++) sp_dedit_vis(_dk%d, \"%s\", sp_sym_to_s_frozen(sp_thread_local_key(_dla->data[_dli]))); } "
                    "else sp_dedit_vis(_dk%d, \"%s\", sp_sym_to_s_frozen(sp_thread_local_key(_dv%d_0))); ",
                 t, t, t, t, nt_str(nt, id, "name"), t, nt_str(nt, id, "name"), t);
    else if (kind == DEDIT_VIS)
      buf_printf(b, "sp_dedit_vis(_dk%d, \"%s\", sp_sym_to_s_frozen(sp_thread_local_key(_dv%d_%d))); ", t, nt_str(nt, id, "name"), t, i);
    else buf_printf(b, "%s(_dk%d, _dn%d_%d); ", kind == DEDIT_REMOVE ? "sp_dedit_remove" : "sp_dedit_undef", t, t, i);
  }
  /* undef_method and remove_method answer the class, a visibility word its argument */
  if (vis_arg && an > 1) buf_printf(b, "sp_box_poly_array(_dva%d); })", t);
  else if (vis_arg) buf_printf(b, "_dv%d_0; })", t);
  else if (send_arg) buf_printf(b, "_dv%d_1; })", t);
  else if ((kind == DEDIT_UNDEF || kind == DEDIT_REMOVE) && rr.as_ty == TY_CLASS)
  {
    if (rr.kind == RK_BOXED) buf_printf(b, "%s(_dk%d); })", ty_box_fn(TY_CLASS), t);
    else buf_printf(b, "_dk%d; })", t);
  }
  else if (kind != DEDIT_SDEF) buf_puts(b, rr.kind == RK_BOXED ? "sp_box_nil(); })" : "0; })");
logged:;
  /* (the undef the code reaches: its names are checked once the code is written, dedit_refuse_unsupported) */
  int seen = 0;
  for (int i = 0; i < g_de.nundefs && !seen; i++) seen = g_de.undefs[i] == id;
  if (!seen) {
    SP_VEC_ENSURE(g_de.undefs, g_de.cap_undefs, g_de.nundefs + 1, 4);
    g_de.undefs[g_de.nundefs++] = id;
  }
  /* (it reads the log: no site that names a method without reading it, dedit_survey) */
  if (id < g_de.nread) g_de.read[id] = 1;
  return 1;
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
  int an; const int *av = nt_call_args(nt, im, &an);
  TyKind nty = repr_as_ty(c, av[0]);
  if (nty != TY_SYMBOL && nty != TY_STRING && nty != TY_POLY) return 0;
  Scope *encl = comp_scope_of(c, id);
  char selfbuf[48];
  const char *self_cls = NULL;
  if (recv < 0 && encl) {
    self_cls = scope_self_cls_text(c, encl, selfbuf, sizeof selfbuf);
  }
  if (recv < 0 && !self_cls) return 0;
  buf_puts(b, "sp_refl_instance_method_parameters(");
  if (recv >= 0 && repr_of(c, recv).kind == RK_BOXED) { buf_puts(b, "sp_unbox_class("); emit_boxed(c, recv, b); buf_puts(b, ")"); }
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
      /* (nor a name of the compiler's own, a yielding method's clone `flush#pf`: no program asks for it, and its row
         read version cells the program does not declare) */
      if (strstr(qm, "#pf") && name_is_synth_method(c, qm)) continue;
      int dup = 0;
      for (int i = 0; i < nseen && !dup; i++) dup = sp_streq(seen[i], qm);
      if (dup) continue;
      seen = sp_xrealloc(seen, sizeof(char *) * (size_t)(nseen + 1));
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
  int site;
  Buf mb; memset(&mb, 0, sizeof mb);
  int nm = 0;
  if (cplan_class_new(c, x->id, &site) != CNEW_RUNTIME) {
    /* (on a held Class or Module, a second evaluation raises: the value would be the first one's class) */
    if (nt_int(c->nt, x->id, "cvr_arm", 0)) {
      buf_printf(b, "(sp_class_site_once(%d), (sp_Class){%d})", -1 - site, site);
      return 1;
    }
    nm = emit_anc_dyn_mark_cls_expr(site, &mb);
    if (nm) buf_printf(b, "(%s((sp_Class){%d}))", mb.p, site);
    else buf_printf(b, "((sp_Class){%d})", site);
    free(mb.p);
    return 1;
  }
  nm = emit_anc_dyn_mark_cls_expr(site, &mb);
  int body = cplan_rt_site_body(c, site);
  if (body < 0) {
    if (nm) buf_printf(b, "(%ssp_rtclass_new(%d, %d))", mb.p, site, comp_class_is_module(c, &c->classes[site]));
    else buf_printf(b, "sp_rtclass_new(%d, %d)", site, comp_class_is_module(c, &c->classes[site]));
    free(mb.p);
    return 1;
  }
  int t = ++g_tmp;
  char cls[32];
  snprintf(cls, sizeof cls, "_t%d", t);
  buf_printf(b, "({ sp_Class _t%d = sp_rtclass_new(%d, %d); ", t, site, comp_class_is_module(c, &c->classes[site]));
  if (nm) buf_printf(b, "(void)(%s0); ", mb.p);
  free(mb.p);
  buf_printf(b, "(void)%s(", mc_method(c, &c->scopes[body]));
  emit_cmethod_self_cls_arg(c, body, site, cls, b);
  buf_printf(b, "); _t%d; })", t);
  return 1;
}
