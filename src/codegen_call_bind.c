/* codegen_call_bind.c -- Method/UnboundMethod trampolines, direct-send
 * entries, bound-method calls, and UnboundMethod#bind_call codegen,
 * split out of codegen_call.c. */
#define SP_CODEGEN_ALLOW_UNSUPPORTED
#include "codegen_internal.h"
#include "codegen_call_arms.h"
#include "call_plan.h"
#include "repr.h"

/* Declare the callee's locals in a frame that evaluates a parameter default
   but is NOT the callee's own body: the Method#to_proc trampoline. A default
   -- and any block it inlines -- binds its names through METHOD-scope locals
   (`lv_<p>`), which the inline iterator emitter assigns and relies on the
   method prologue to have declared. The trampoline has no such prologue, so
   `def m(a, c = [1,2].map { |x; z| z = x + 1; z })` emitted `lv_z`
   undeclared and the C build failed; a destructured block param
   (`|(x, y)|`), a block-local, and a local the default itself creates
   (`c = (q = 5; q)`) all have the same shape. Declare every non-parameter
   local of the method here, matching the method prologue (`emit_scope_decls`
   plus `emit_cell_decl`): a plain local with `declare_local`, a captured one
   with its heap cell so an inlined `proc { ... }` can name it. A parameter
   rides its rename alias (`_a%d`) instead. The unused ones are never
   referenced. */
static void emit_callee_local_decls(Compiler *c, Scope *tm, Buf *b) {
  if (!tm) return;
  for (int li = 0; li < tm->nlocals; li++) {
    LocalVar *blv = &tm->locals[li];
    if (!blv->name) continue;
    if (blv->is_param) continue;
    if (tm->blk_param && sp_streq(blv->name, tm->blk_param)) continue;
    if (!blv->is_cell) { declare_local_named(c, b, blv, blv->name, 0); continue; }
    /* A celled local: emit_inlined_local_decl declares the plain shadow slot
       the inline iterator binds, then the heap cell the closure reads. */
    emit_inlined_local_decl(c, blv, blv->name, b, 1);
  }
}

/* Collect the local names a subtree reads (writes == 0) or writes (writes ==
   1) into `out`; `n` is the running count and `cap` the array's size. Nested
   class/module/definitions are skipped: they have their own local scope, so
   their names are not this method's locals. */
static void bm_collect_names(Compiler *c, int id, int writes, const char **out,
                             int cap, int *n) {
  if (id < 0 || *n >= cap) return;
  const char *ty = nt_type(c->nt, id);
  NodeKind ty_k = nt_kind(c->nt, id);
  if ((nt_is_scope_owner_kind(ty_k))) return;
  if (ty) {
    int is_write = nt_is_lvar_write_kind(ty_k);
    int is_read = ty_k == NK_LocalVariableReadNode ||
                  ty_k == NK_LocalVariableOperatorWriteNode ||
                  ty_k == NK_LocalVariableOrWriteNode ||
                  ty_k == NK_LocalVariableAndWriteNode;
    if (writes ? is_write : is_read) {
      const char *nm = nt_str(c->nt, id, "name");
      if (nm) {
        int dup = 0;
        for (int i = 0; i < *n; i++) if (sp_streq(out[i], nm)) { dup = 1; break; }
        if (!dup) out[(*n)++] = nm;
      }
    }
  }
  int nr = nt_num_refs(c->nt, id);
  for (int i = 0; i < nr; i++) bm_collect_names(c, nt_ref_at(c->nt, id, i), writes, out, cap, n);
  int na = nt_num_arrs(c->nt, id);
  for (int i = 0; i < na; i++) {
    int n2 = 0; const int *ids = nt_arr_at(c->nt, id, i, &n2);
    for (int k = 0; k < n2; k++) bm_collect_names(c, ids[k], writes, out, cap, n);
  }
}

/* Does the callee's body READ a local that one of its parameter DEFAULTS
   WRITES? A bound `.call` or Method#to_proc evaluates the defaults in the
   CALLER's frame, while the callee's body runs in its own function reading its
   own slot, so such a write can never reach the body: `def m(a, c = (z = a +
   1; z)); z; end` answered the body's zeroed `z`, 0, where CRuby answers 6.
   The direct call refuses the same shape at C compile time (the `lv_z` has no
   declaration); these two routes would otherwise answer silently, so decline
   instead. */
static int default_writes_body_local(Compiler *c, Scope *tm) {
  if (!tm || tm->body < 0 || !tm->pdefault) return 0;
  const char *reads[256]; int nread = 0;
  bm_collect_names(c, tm->body, 0, reads, 256, &nread);
  if (nread == 0) return 0;
  for (int i = 0; i < tm->nparams; i++) {
    if (tm->pdefault[i] < 0) continue;
    const char *writes[256]; int nwrite = 0;
    bm_collect_names(c, tm->pdefault[i], 1, writes, 256, &nwrite);
    for (int w = 0; w < nwrite; w++)
      for (int r = 0; r < nread; r++)
        if (sp_streq(writes[w], reads[r])) return 1;
  }
  return 0;
}

/* 1 iff node kind `ty` names a local variable or a parameter: a method call,
   a constant or an ivar also carries a `name`, and the callee may have a
   local of that spelling (`b = a.size` beside `size = 3`). */
static int default_names_local(const char *ty) {
  static const char *const kinds[] = {
    "LocalVariableReadNode", "LocalVariableWriteNode", "LocalVariableTargetNode",
    "LocalVariableOperatorWriteNode", "LocalVariableOrWriteNode",
    "LocalVariableAndWriteNode", "RequiredParameterNode", "OptionalParameterNode",
    "RestParameterNode", "RequiredKeywordParameterNode",
    "OptionalKeywordParameterNode", "KeywordRestParameterNode", "BlockParameterNode",
  };
  if (!ty) return 0;
  for (size_t i = 0; i < sizeof kinds / sizeof kinds[0]; i++)
    if (sp_streq(ty, kinds[i])) return 1;
  return 0;
}

static void default_collect_names(Compiler *c, int id, const char **out, int cap, int *n) {
  if (id < 0 || *n >= cap) return;
  const char *ty = nt_type(c->nt, id);
  NodeKind ty_k = nt_kind(c->nt, id);
  if ((nt_is_scope_owner_kind(ty_k))) return;
  const char *nm = default_names_local(ty) ? nt_str(c->nt, id, "name") : NULL;
  if (nm) {
    int dup = 0;
    for (int i = 0; i < *n; i++) if (sp_streq(out[i], nm)) { dup = 1; break; }
    if (!dup) out[(*n)++] = nm;
  }
  int nr = nt_num_refs(c->nt, id);
  for (int i = 0; i < nr; i++) default_collect_names(c, nt_ref_at(c->nt, id, i), out, cap, n);
  int na = nt_num_arrs(c->nt, id);
  for (int i = 0; i < na; i++) {
    int n2 = 0; const int *ids = nt_arr_at(c->nt, id, i, &n2);
    for (int k = 0; k < n2; k++) default_collect_names(c, ids[k], out, cap, n);
  }
}

/* A default filled in at the call site binds its block parameters and its own
   locals (`b: [a].map { |n| n * 2 }`, `b: (x = a; x + 1)`) through the
   callee's METHOD-scope locals, which only the callee's prologue declares.
   Declare the ones the default names in the caller's prelude, under a
   per-emission unique spelling so a same-named caller local is neither
   captured nor redeclared, and route the default to them through the rename
   table. A name already renamed belongs to a frame that declared it (an
   inlined body, a bound `.call`). Returns the g_nren to restore. */
int declare_default_locals(Compiler *c, Scope *m, int dnode) {
  int base = g_ren.n;
  if (!m || dnode < 0) return base;
  const char *names[256]; int nn = 0;
  default_collect_names(c, dnode, names, 256, &nn);
  const char *reads[256]; int nread = -1;
  int uid = 0;
  for (int i = 0; i < nn; i++) {
    LocalVar *lv = scope_local(m, names[i]);
    if (!lv || lv->is_param || lv->owner != m->idx) continue;   /* (a local a block closes over is a cell of its definer's: env_bind_begin) */
    if (m->blk_param && sp_streq(lv->name, m->blk_param)) continue;
    if (!sp_streq(rename_local(lv->name), lv->name)) continue;
    if (nread < 0) {
      nread = 0;
      if (m->body >= 0) bm_collect_names(c, m->body, 0, reads, 256, &nread);
    }
    for (int r = 0; r < nread; r++)
      if (sp_streq(reads[r], lv->name))
        unsupported_feature(c, dnode, "a parameter default that assigns a local the method body reads "
                                      "(the default is evaluated at the call site)");
    if (!uid) uid = ++g_tmp;
    Buf rn; memset(&rn, 0, sizeof rn);
    buf_printf(&rn, "_dl%d_%s", uid, lv->name);
    emit_inlined_local_decl(c, lv, rn.p, g_pre, g_indent);
    ren_push(lv->name, "%s", rn.p);
    free(rn.p);
  }
  return base;
}

/* Would the call bind more parameters in order than the binder holds? A call binding the arguments at the call site
   (emit_args_filled, emit_bound_method_call's direct form) aliases each parameter to a call-local so a default that
   reads an earlier parameter resolves there; past ORDERED_BIND_MAX parameters the binder makes no aliases and the
   default would name the undeclared `lv_<name>` (a C build failure), so it is declined. Only a default that reads an
   earlier parameter and that this call leaves to run is at risk, by the call's own ArgLayout; a call with a splat, a
   block argument or `...` is declined whatever it leaves. (A Method#to_proc trampoline binds every parameter itself,
   at any width.) */
static int callee_params_past_binder(Compiler *c, int id, Scope *tm) {
  if (!tm || !tm->pnames || tm->nparams <= ORDERED_BIND_MAX || !default_refs_earlier_param(c, tm)) return 0;
  const NodeTable *nt = c->nt;
  int an = 0, argsn = nt_ref(nt, id, "arguments");
  const int *av = argsn >= 0 ? nt_arr(nt, argsn, "arguments", &an) : NULL;
  const char *cn = nt_str(nt, id, "name");
  int sh = cn && is_bind_call(cn) && an > 0 ? 1 : 0;
  const int *argv = av ? av + sh : NULL;
  int argc = an - sh;
  for (int i = 0; i < argc; i++) {
    NodeKind k = nt_kind(nt, argv[i]);
    if (k == NK_SplatNode || k == NK_BlockArgumentNode || k == NK_ForwardingArgumentsNode) return 1;
  }
  int kwh = -1, pos_argc = argc;
  if (argc > 0 && nt_argv_kwh(nt, argv, argc) >= 0) { kwh = argv[argc - 1]; pos_argc = argc - 1; }
  /* (merged keywords -- a literal key before a `**`, a key given twice -- are bound out of the merged hash, each
     keyword's default spelled beside the lookup whatever the keys: emit_ds_param_extract) */
  int merged = kwh >= 0 && kwh_merged(c, tm, kwh);
  /* (a count the binder knows is wrong raises ArgumentError and spells no default: emit_args_filled_argv's `surely`) */
  {
    KwPlan P;
    kw_plan(c, tm, kwh, &P);
    char amsg[512];
    if ((P.role == KWH_REFUSED && P.literal) ||
        (P.count != KWC_NONEMPTY && arity_count_error(c, tm, pos_argc + P.count, amsg, sizeof amsg)))
      return 0;
  }
  ArgLayout L;
  arg_layout(c, tm, argv, pos_argc, kwh, 0, &L);
  int runs = 0;
  for (int i = 0; i < tm->nparams && !runs; i++) {
    if (!default_refs_earlier_param_at(c, tm, i)) continue;
    if (L.from[i] == ARG_DEFAULT || L.from[i] == ARG_ELEM || L.from[i] == ARG_GATHERED) runs = 1;
    else if (L.from[i] == ARG_BY_NAME && i != tm->kwrest_idx &&
             (merged || !(kwh >= 0 && tm->pnames[i] && kwh_lookup(nt, kwh, tm->pnames[i]) >= 0)))
      runs = 1;
  }
  arg_layout_free(&L);
  return runs;
}

/* The per-target trampoline: `static sp_int <fname>(void *cap, sp_int argc,
   sp_int *args)` binding a proc-ABI call onto the target's real C signature
   -- the count checked in CRuby's words, an omitted optional filled from its
   default (evaluated in this frame, self being the Method's receiver), a
   rest parameter given the surplus as one array, the result published boxed
   in _sp_proc_poly_ret. Two callers: Method#to_proc emits one per site with
   `boxed_src` 0 (scalars ride the laundered args[], floats/polys read the
   boxed side-channel), and the bind sites emit one per (target, receiver
   binding) with `boxed_src` 1 -- the THUNK a Method carries for a call from
   a poly slot, which has no static types at all, so every argument is read
   from the boxed side-channel and converted to the parameter's C type with a
   check (#4542). Answers 1 when the body binds (*out_min / *out_max are the
   accepted count range, max -1 for a rest: any count), 0 when it only
   raises; in the thunk mode a non-binding body is not emitted at all. */
/* A thunk parameter read from the boxed side-channel: the value converted
   to the parameter's C type when it is of that kind, CRuby's TypeError
   otherwise (a String into an Integer parameter, an object of another
   class); nil reaches a pointer slot as NULL, as it does everywhere. The
   class-checked object and container conversions are emit_unbox_text's. */
/* The class a builtin kind's box carries, for the kinds a thunk checks by it alone (and a Class by its tag); NULL
   for another */
static const char *thunk_box_cls(TyKind pt) {
  switch (pt) {
    case TY_RANGE: return "SP_BUILTIN_RANGE";
    case TY_FLOAT_RANGE: return "SP_BUILTIN_FLOAT_RANGE";
    case TY_STR_RANGE: return "SP_BUILTIN_STR_RANGE";
    case TY_COMPLEX: return "SP_BUILTIN_COMPLEX";
    case TY_RATIONAL: return "SP_BUILTIN_RATIONAL";
    case TY_CLASS: return "";
    default: break;
  }
  if (pt == TY_POLY || pt == TY_UNKNOWN) return NULL;
  const TyTraits *tr = ty_traits_of(pt);
  return tr ? tr->box_id : NULL;
}

/* The parameter kinds a thunk can take from a boxed value with a check: the
   scalars, the strings, a Proc, a Bigint, the array and hash variants (whose
   converting entries answer NULL for another kind, turned into the
   TypeError here), and a heap object (class-checked). A by-value kind (Time,
   a Range, Rational, Complex, a value class) unboxes by dereferencing and
   has no check that fits an expression; a target with one declines. */
static int thunk_param_ok(Compiler *c, TyKind pt) {
  switch (pt) {
    case TY_POLY: case TY_INT: case TY_FLOAT: case TY_STRING:
    case TY_SYMBOL: case TY_BOOL: case TY_BIGINT: case TY_PROC: case TY_NIL:
      return 1;
    default: break;
  }
  if (ty_is_array(pt) || ty_is_hash(pt)) return 1;
  if (ty_is_object(pt) && !comp_ty_value_obj(c, pt)) return 1;
  return thunk_box_cls(pt) != NULL;
}
/* A parameter some `.call` site may pass nil (the marking's nullable_int)
   binds it as the slot's own nil: through the thunk's checked readers,
   which refuse nil for a number, and through the laundered args[], whose
   sp_int slot holds the 0 the call site put there while sp_poly_to_f reads
   the boxed nil as 0.0. Only the boxed side channel tells nil apart. */
static int bm_param_nil_ok(LocalVar *pp, TyKind pt) {
  return pp && slot_is_oint(pp) && (ty_is_int_or_float(pt));
}
static void emit_bm_param_nil_ok(TyKind pt, const char *slot, const char *idx, int boxed_src, Buf *pb) {
  if (boxed_src) buf_printf(pb, "sp_bm_arg_%s_or_nil(%s)", pt == TY_INT ? "int" : "float", slot);
  else if (pt == TY_FLOAT) buf_printf(pb, "sp_unbox_ofloat(%s)", slot);
  else buf_printf(pb, "(%s.tag == SP_TAG_NIL ? sp_oint_nil() : sp_oint_of(args[%s]))", slot, idx);
}
static void emit_thunk_unbox(Compiler *c, TyKind pt, int pt_h, const char *slot, Buf *pb) {
  if (pt_h) {
    /* (one representation: a String parameter's slot is the handle; a handle's
       box is taken as it is, any other value is checked as a String the way
       the bytes slot's reader checks it) */
    buf_printf(pb, "(sp_rbval_is_string(%s) ? (sp_String *)(%s).v.p : sp_strface_h_bytes(sp_bm_arg_str(%s)))", slot, slot, slot);
    return;
  }
  switch (pt) {
    case TY_POLY:   buf_puts(pb, slot); return;
    case TY_INT:    buf_printf(pb, "sp_bm_arg_int(%s)", slot); return;
    case TY_FLOAT:  buf_printf(pb, "sp_bm_arg_float(%s)", slot); return;
    case TY_STRING: buf_printf(pb, "sp_bm_arg_str(%s)", slot); return;
    case TY_SYMBOL: buf_printf(pb, "sp_bm_arg_sym(%s)", slot); return;
    case TY_BOOL:   buf_printf(pb, "sp_poly_truthy(%s)", slot); return;
    case TY_BIGINT: buf_printf(pb, "sp_bm_arg_bigint(%s)", slot); return;
    case TY_PROC:   buf_printf(pb, "sp_bm_arg_proc(%s)", slot); return;
    default: break;
  }
  const char *cls = thunk_box_cls(pt);
  if (pt == TY_CLASS) { buf_printf(pb, "sp_bm_arg_class(%s)", slot); return; }
  if (cls) {
    const char *ct = c_type_name(pt);
    const char *want = builtin_class_of_type(pt);
    if (!want) want = "Object";
    /* (a pointer's NULL is its nil) */
    if (ty_traits_of(pt)->struct_valued)
      buf_printf(pb, "(*(%s *)sp_bm_arg_box(%s, %s, \"%s\"))", ct, slot, cls, want);
    else
      buf_printf(pb, "((%s)sp_bm_arg_ptr((%s).tag == SP_TAG_OBJ && (%s).cls_id == %s ? (%s).v.p : NULL, %s, \"%s\"))",
                 ct, slot, slot, cls, slot, slot, want);
    return;
  }
  if (ty_is_array(pt) || ty_is_hash(pt)) {
    /* the converting entry answers NULL for a value of another kind */
    Buf cv; memset(&cv, 0, sizeof cv);
    emit_unbox_text(c, pt, slot, &cv);
    buf_puts(pb, "(");
    emit_ctype(c, pt, pb);
    buf_printf(pb, ")sp_bm_arg_ptr((void *)(%s), %s, \"%s\")", cv.p ? cv.p : "0", slot,
               ty_is_array(pt) ? "Array" : "Hash");
    free(cv.p);
    return;
  }
  emit_unbox_text(c, pt, slot, pb);
}
/* Where a trampoline reads the call's inputs and puts its result. The
   proc ABI (boxed_src 0 and 1) takes them from the thread-local side
   channel every proc call publishes and the Method its capture holds, and
   consumes the channel as it reads it. The direct-send ABI (boxed_src 2)
   takes them as C parameters: the boxed receiver, the count, the boxed
   arguments (an array its caller roots), the block and the keyword flag,
   and returns the boxed result. */
typedef struct TrampSrc {
  int channel;              /* 1: the proc side channel, consumed here */
  const char *sig;          /* the signature line, %s the function's name */
  const char *preamble;     /* the line naming (and voiding) the inputs */
  const char *slot_fmt;     /* argument %s within the channel's slots */
  const char *wide_fmt;     /* argument %s at any index */
  const char *self_raw;     /* the receiver's raw pointer-sized slot */
  const char *self_boxed;   /* the receiver boxed */
  const char *bm;           /* the Method text emit_bm_self_arg reads, or NULL */
  const char *blk;          /* the call's block */
  const char *kwpos;        /* the call's keyword flag */
  const char *fn;           /* the target's C function */
  const char *recv_bound;   /* whether the target takes self, or NULL... */
  int recv_bound_static;    /* ...when it is known here */
  const char *ret_sink;     /* the boxed result goes to `<ret_sink><value>;` */
  const char *ret_tail;     /* the function's last statement, or "" */
} TrampSrc;
static const TrampSrc g_tramp_src_proc = {
  1, "static sp_int %s(void *cap, sp_int argc, sp_int *args) {\n",
  "  sp_BoundMethod *_m = (sp_BoundMethod *)cap; (void)_m; (void)argc; (void)args;\n",
  "_sp_proc_poly_args[%s]", "sp_proc_arg(%s)", "_m->self", "sp_bm_self_boxed(_m)", "_m",
  "_sp_proc_blk", "_sp_proc_kwpos", "_m->fn", "_m->recv_bound", 0,
  "_sp_proc_poly_ret = ", "  return 0;\n"
};
static int tramp_emit(Compiler *c, Scope *tm, int shift, const char *fname, int boxed_src,
                      const TrampSrc *src, int self_cls, int *out_min, int *out_max);
/* self_cls: the class a class method taking its receiving class
   (cmethod_takes_self_cls) runs on, which the per-site trampoline passes
   first; the thunk declines such a method. */
int emit_method_tramp_fn(Compiler *c, Scope *tm, int shift, const char *fname,
                         int boxed_src, int self_cls, int *out_min, int *out_max) {
  return tramp_emit(c, tm, shift, fname, boxed_src, &g_tramp_src_proc, self_cls, out_min, out_max);
}
static int emit_dsend_tramp(Compiler *c, Scope *tm, const char *nm, int self_ful, int cls,
                            int *out_min, int *out_max) {
  /* (the target through a variable: a call of the function's own name cast to another type is one gcc refuses) */
  char fn[16] = "_dtf", pre[320];
  snprintf(pre, sizeof pre, "  (void)self; (void)argc; (void)argv;\n  uintptr_t _dtf = (uintptr_t)&%s;\n", mc_method(c, tm));
  TrampSrc src = {
    0, "static sp_RbVal %s(sp_RbVal self, int argc, const sp_RbVal *argv, sp_Proc *blk, int kwpos) {\n",
    pre,
    "argv[%s]", "argv[%s]", "(self).v.p", "self", NULL,
    "blk", "kwpos", fn, NULL, self_ful,
    "return ", ""
  };
  int ok = tramp_emit(c, tm, 0, nm, 2, &src, cls, out_min, out_max);
  if (ok) buf_printf(&g_pbuf.proc_protos, "static sp_RbVal %s(sp_RbVal self, int argc, const sp_RbVal *argv, sp_Proc *blk, int kwpos);\n", nm);
  return ok;
}
/* The direct-send entry of method `mi`: `static sp_RbVal _dt_<mi>(sp_RbVal
   self, int argc, const sp_RbVal *argv, sp_Proc *blk, int kwpos)`, binding
   boxed arguments onto the target's C signature with the thunk's checks
   (boxed_src 2) and answering its result boxed. Answers the function name,
   or NULL when the target's shape declines: where the thunk declines, and
   also a builtin's wrapper, a class method taking its receiving class and
   a by-value receiver class, whose self is not the boxed value's pointer. */
static char **g_dt_name = NULL;   /* per scope: the entry's name, "" when declined, NULL untried */
static int *g_dt_min = NULL, *g_dt_max = NULL;
static int g_dt_cap = 0;
const char *emit_method_dsend_entry(Compiler *c, int mi, int *out_min, int *out_max) {
  if (mi < 0 || mi >= c->nscopes) return NULL;
  if (mi >= g_dt_cap) {
    int nc = c->nscopes + 16;
    g_dt_name = sp_xrealloc(g_dt_name, sizeof(char *) * (size_t)nc);
    g_dt_min = sp_xrealloc(g_dt_min, sizeof(int) * (size_t)nc);
    g_dt_max = sp_xrealloc(g_dt_max, sizeof(int) * (size_t)nc);
    for (int i = g_dt_cap; i < nc; i++) { g_dt_name[i] = NULL; g_dt_min[i] = 0; g_dt_max[i] = 0; }
    g_dt_cap = nc;
  }
  if (!g_dt_name[mi]) {
    Scope *tm = &c->scopes[mi];
    int ok = 0, tmin = 0, tmax = 0;
    char nm[48]; snprintf(nm, sizeof nm, "_dt_%d", mi);
    int self_ful = tm->class_id >= 0 && !tm->is_cmethod;
    if (tm->body >= 0 && tm->name && !tm->cs_synth && !bam_is_wrapper(c, tm->idx) &&
        !cmethod_takes_self_cls(c, tm) &&
        !(self_ful && comp_ty_value_obj(c, ty_object(tm->class_id)))) {
      ok = emit_dsend_tramp(c, tm, nm, self_ful, -1, &tmin, &tmax);
    }
    g_dt_name[mi] = sp_xstrdup(ok ? nm : "");
    g_dt_min[mi] = tmin; g_dt_max[mi] = tmax;
  }
  if (!g_dt_name[mi][0]) return NULL;
  if (out_min) *out_min = g_dt_min[mi];
  if (out_max) *out_max = g_dt_max[mi];
  return g_dt_name[mi];
}
/* ...and the entry of a class method taking its receiving class
   (cmethod_takes_self_cls) as it runs on class cls: `_dt_<mi>_c<cls>`,
   which passes cls first as the per-site trampoline does. NULL where the
   shape declines, as for emit_method_dsend_entry. */
static struct DtCls { int mi, cls, ok, tmin, tmax; char *name; } *g_dt_cls;
static int g_ndt_cls, g_dt_cls_cap;
const char *emit_method_dsend_entry_cls(Compiler *c, int mi, int cls, int *out_min, int *out_max) {
  if (mi < 0 || mi >= c->nscopes || cls < 0) return NULL;
  Scope *tm = &c->scopes[mi];
  if (!cmethod_takes_self_cls(c, tm)) return emit_method_dsend_entry(c, mi, out_min, out_max);
  int ix = -1;
  for (int i = 0; i < g_ndt_cls && ix < 0; i++) if (g_dt_cls[i].mi == mi && g_dt_cls[i].cls == cls) ix = i;
  if (ix < 0) {
    SP_VEC_ENSURE(g_dt_cls, g_dt_cls_cap, g_ndt_cls + 1, 8);
    ix = g_ndt_cls++;
    char nm[64]; snprintf(nm, sizeof nm, "_dt_%d_c%d", mi, cls);
    g_dt_cls[ix] = (struct DtCls){ mi, cls, 0, 0, 0, sp_xstrdup(nm) };
    int ok = 0, tmin = 0, tmax = 0;
    if (tm->body >= 0 && tm->name && !tm->cs_synth && !bam_is_wrapper(c, tm->idx)) {
      ok = emit_dsend_tramp(c, tm, nm, 0, cls, &tmin, &tmax);   /* (may emit more entries: the list moves) */
    }
    g_dt_cls[ix].ok = ok; g_dt_cls[ix].tmin = tmin; g_dt_cls[ix].tmax = tmax;
  }
  if (!g_dt_cls[ix].ok) return NULL;
  if (out_min) *out_min = g_dt_cls[ix].tmin;
  if (out_max) *out_max = g_dt_cls[ix].tmax;
  return g_dt_cls[ix].name;
}
/* Read parameter k's storage slot, type, and String-handle flag. */
static LocalVar *tramp_param_slot(Compiler *c, Scope *tm, int k, TyKind *pt, int *pt_h) {
  LocalVar *pp = tm->pnames[k] ? scope_local(tm, tm->pnames[k]) : NULL;
  if (!pp) { *pt = TY_INT; *pt_h = 0; return NULL; }
  Repr pr = repr_of_slot(c, pp);
  *pt = pr.as_ty;
  *pt_h = pr.handle;
  return pp;
}

/* Unbox or cast one positional trampoline argument from `slot` (boxed channel/argv)
   or `args[idx]` (unboxed proc slot) to parameter `pp`'s C type. */
static void tramp_emit_pos_arg(Compiler *c, LocalVar *pp, TyKind pt, int pt_h, int boxed_src,
                               const char *slot, const char *idx, Buf *pb) {
  if (bm_param_nil_ok(pp, pt)) emit_bm_param_nil_ok(pt, slot, idx, boxed_src, pb);
  else if (boxed_src) emit_thunk_unbox(c, pt, pt_h, slot, pb);
  else if (pt == TY_POLY) buf_puts(pb, slot);
  else if (pt == TY_FLOAT) buf_printf(pb, "sp_poly_to_f(%s)", slot);
  else if (pt == TY_SYMBOL) buf_printf(pb, "(sp_sym)args[%s]", idx);
  /* a handle parameter (#6179) takes the caller's handle off the box;
     the sp_int slot holds bytes */
  else if (pt_h) buf_printf(pb, "sp_poly_as_strbuf(%s)", slot);
  else if (proc_slot_is_ptr(pt)) { buf_puts(pb, "("); emit_ctype(c, pt, pb); buf_printf(pb, ")(uintptr_t)args[%s]", idx); }
  else if (pt == TY_PROC) buf_printf(pb, "(sp_Proc *)(uintptr_t)args[%s]", idx);
  else if (proc_slot_via_poly(c, pt)) emit_unbox_text(c, pt, slot, pb);
  else buf_printf(pb, "args[%s]", idx);
}

/* Emit the keyword extraction, `**nil` refusal, positional arity check, and
   `sp_kwargs_verify` prelude for a binding trampoline. */
static void tramp_emit_kw_header(Compiler *c, Scope *tm, int shift, int np, int nreq, int nfixed,
                                 int has_any_kw, const TrampSrc *src, Buf *pb) {
  char last[64]; snprintf(last, sizeof last, src->wide_fmt, "argc-1");
  if (has_any_kw) {
    buf_printf(pb, "  sp_int _sp_haskw = argc > 0"
                   " && (_sp_kwpos == 2 || (_sp_kwpos == 0 && argc > %d))"
                   " && %s.tag == SP_TAG_OBJ"
                   " && sp_poly_is_hash_kind(%s.cls_id);\n"
                   "  sp_RbVal _sp_kwh = _sp_haskw ? %s : sp_box_nil(); ",
               nreq, last, last, last);
    emit_gc_root_var(c, TY_POLY, "_sp_kwh", pb);
    buf_puts(pb, "\n  argc -= _sp_haskw;\n");
  }
  else if (scope_refuses_keywords(c, tm))
    buf_printf(pb, "  if (_sp_kwpos == 2 && argc > 0 && sp_poly_length(%s) > 0)"
                   " sp_raise_cls(\"ArgumentError\", \"no keywords accepted\");\n", last);
  if (nreq > 0 || tm->rest_idx < 0) {
    char kw[256];
    scope_arity_kw_suffix(c, tm, kw, sizeof kw);
    buf_puts(pb, "  ");
    emit_arity_check(pb, "argc", nreq, tm->rest_idx >= 0 ? -1 : nfixed, kw);
    buf_puts(pb, ";\n");
  }
  if (has_any_kw) {
    buf_puts(pb, "  { static const char *const _pkw[] = {");
    for (int k = shift; k < np; k++)
      if (tm->pnames[k] && callee_param_is_declared_kwarg(c, tm, tm->pnames[k]))
        buf_printf(pb, "\"%s\", ", tm->pnames[k]);
    buf_puts(pb, "0}, *const _pkr[] = {");
    for (int k = shift; k < np; k++)
      if (tm->pnames[k] && callee_param_is_declared_kwarg(c, tm, tm->pnames[k]) &&
          !(tm->pdefault && tm->pdefault[k] >= 0))
        buf_printf(pb, "\"%s\", ", tm->pnames[k]);
    buf_printf(pb, "0}, *const _pkn[] = {0};\n"
                   "    sp_kwargs_verify(_sp_kwh, _pkw, _pkr, _pkn, %d); }\n", tm->kwrest_idx < 0);
  }
}

/* Capture default-argument prelude and expression for parameter `k` in a
   trampoline frame, binding `self` to the Method's receiver and forwarding
   the saved block for class-method defaults. */
static void tramp_emit_default_expr(Compiler *c, Scope *tm, const ScopeAbi *tm_abi, int k,
                                    int takes_blk, const TrampSrc *src, const Buf *clsarg,
                                    Buf *dpre, Buf *dexpr) {
  CgPre sv_pre = cg_pre_enter(dpre, g_indent);
  CgSelfBind sv_sb = { g_cg.self.self, g_cg.self.self_deref, g_cg.self.emitting_class_id };
  /* The default's statements and value are spliced mid-line (after
     `else { ` / `= `), so a `#line` directive from the emitter would
     be a stray `#` token. */
  int sv_lm = g_line_map; g_line_map = 0;
  char sb[96];
  if (tm_abi->takes_self) {
    if (tm_abi->self_kind == SA_SELF_BOXED) snprintf(sb, sizeof sb, "%s", src->self_boxed);
    else {
      Buf st = {0};
      emit_method_self_ctype(c, tm, &st);
      size_t sl = st.p ? strlen(st.p) : 0;
      while (sl > 0 && st.p[sl - 1] == ' ') sl--;
      if (sl > 0 && st.p[sl - 1] == '*') snprintf(sb, sizeof sb, "((%.*s)%s)", (int)sl, st.p, src->self_raw);
      else snprintf(sb, sizeof sb, "((sp_%s *)%s)", c->classes[tm->class_id].c_name, src->self_raw);
      free(st.p);
    }
    (void)cg_self_bind(sb, tm_abi->self_deref, tm->class_id);
  }
  ArmDflt saved = takes_blk && tm->is_cmethod
    ? arm_dflt_proc_enter(clsarg->p ? clsarg->p : "", tm, "_blk") : g_arm_dflt;
  emit_arg_or_default(c, tm, k, -1, dexpr);
  arm_dflt_leave(saved);
  cg_pre_leave(sv_pre);
  cg_self_unbind(sv_sb);
  g_line_map = sv_lm;
}

/* Emit the `else { ... _a<j> = <default>; }` fallback for a missing keyword or
   optional positional parameter. */
static void tramp_emit_default_fallback(Compiler *c, LocalVar *pp, TyKind pt, int pt_h,
                                        int hasdef, const Buf *dpre, const Buf *dexpr,
                                        int j, Buf *pb) {
  buf_puts(pb, ";\n  else { ");
  if (hasdef && dpre->p) buf_puts(pb, dpre->p);
  buf_printf(pb, "_a%d = ", j);
  if (hasdef)
    buf_puts(pb, dexpr->p ? dexpr->p : pt_h ? "NULL" : default_value_from_compiler(c, pt));
  else
    buf_puts(pb, bm_param_nil_ok(pp, pt) ? oint_nil(pt)
               : pt == TY_RANGE ? "(sp_Range){0}"
               : pt_h ? "NULL"
               : default_value_from_compiler(c, pt));
  buf_puts(pb, "; }\n");
}

/* Bind all parameters of a binding trampoline (`*rest`, `**kwrest`, declared
   keywords, and positionals with defaults), rooting each bound value across
   later defaults and clearing the poly arg channel afterwards. */
static void tramp_emit_bound_params(Compiler *c, Scope *tm, const ScopeAbi *tm_abi, int shift,
                                    int np, int boxed_src, int takes_blk, int has_any_kw,
                                    int needs_slot, const TrampSrc *src, const Buf *clsarg, Buf *pb) {
  int pd_base = g_ren.n;
  for (int k = shift; k < np; k++) {
    int j = k - shift;
    char idx[64]; snprintf(idx, sizeof idx, "%d", j);
    int npost = 0, need = j;
    if (!shift) {
      need = gathered_param_index(c, tm, k, "argc", idx, sizeof idx, &npost);
      if (need < 0) need = strchr(idx, '-') ? -1 : j;
    }
    if (k == tm->rest_idx) {
      char tail[32] = "";
      if (npost > 0) snprintf(tail, sizeof tail, " - %d", npost);
      char ith[32]; snprintf(ith, sizeof ith, src->wide_fmt, "_i");
      buf_printf(pb, "  sp_PolyArray *_a%d = sp_PolyArray_new(); ", j);
      emit_named_root(c, TY_POLY_ARRAY, "_a", j, pb);
      buf_printf(pb, " for (sp_int _i = %d; _i < argc%s; _i++) sp_PolyArray_push(_a%d, %s);\n",
                 j, tail, j, ith);
      if (tm->pnames[k]) {
        buf_printf(pb, "  sp_PolyArray *lv__a%d = _a%d;\n", j, j);
        ren_push(tm->pnames[k], "_a%d", j);
      }
      continue;
    }
    TyKind pt; int pt_h;
    LocalVar *pp = tramp_param_slot(c, tm, k, &pt, &pt_h);
    if (k == tm->kwrest_idx) {
      int any = kwrest_any_key(c, tm);
      const char *hk = any ? "sp_PolyPolyHash" : "sp_SymPolyHash";
      buf_printf(pb, "  %s *_a%d = %s_new(); ", hk, j, hk);
      emit_named_root(c, any ? TY_POLY_POLY_HASH : TY_SYM_POLY_HASH, "_a", j, pb);
      buf_printf(pb, " if (_sp_haskw) %s(_a%d, _sp_kwh);",
                 any ? "sp_kw_merge_any" : "sp_kwrest_merge_poly", j);
      /* (an empty `**h` is no argument to CRuby's Method#call: its class and variables stay behind) */
      if (any && ext_classes_on()) buf_printf(pb, " if (_a%d->len > 0) _a%d = sp_ext_sub_kwrest(_a%d, _sp_kwh);", j, j, j);
      if (c->bivar_table)
        buf_printf(pb, " if (_a%d->len > 0) sp_bivar_copy(_sp_kwh, sp_box_obj(_a%d, %s));", j, j,
                   any ? "SP_BUILTIN_POLY_POLY_HASH" : "SP_BUILTIN_SYM_POLY_HASH");
      if (!src->channel && kw_lone_on(c)) {   /* (send passes it on) */
        buf_puts(pb, " if (_sp_kwpos == 4) {");
        if (any && ext_classes_on()) buf_printf(pb, " _a%d = sp_ext_sub_kwrest(_a%d, _sp_kwnone);", j, j);
        if (c->bivar_table)
          buf_printf(pb, " sp_bivar_copy(_sp_kwnone, sp_box_obj(_a%d, %s));", j, any ? "SP_BUILTIN_POLY_POLY_HASH" : "SP_BUILTIN_SYM_POLY_HASH");
        buf_puts(pb, " }");
      }
      for (int q = shift; q < np; q++)
        if (tm->pnames[q] && callee_param_is_declared_kwarg(c, tm, tm->pnames[q]))
          buf_printf(pb, any ? " sp_PolyPolyHash_delete(_a%d, sp_box_sym((sp_sym)%d));"
                             : " sp_SymPolyHash_delete(_a%d, (sp_sym)%d);", j, comp_sym_intern(c, tm->pnames[q]));
      buf_puts(pb, "\n");
      if (tm->pnames[k]) {
        buf_printf(pb, "  %s *lv__a%d = _a%d;\n", hk, j, j);
        ren_push(tm->pnames[k], "_a%d", j);
      }
      continue;
    }
    char slot[96];
    char *ie = NULL;
    long ic = strtol(idx, &ie, 10);
    if (!src->channel) snprintf(slot, sizeof slot, src->wide_fmt, idx);
    else if (ie && !*ie && ic < SP_PROC_ARG_SLOTS) snprintf(slot, sizeof slot, src->slot_fmt, idx);
    else if (ie && !*ie) proc_arg_ref((int)ic, slot, sizeof slot);
    else if (tm->rest_idx >= 0 || np - shift > SP_PROC_ARG_SLOTS) snprintf(slot, sizeof slot, src->wide_fmt, idx);
    else snprintf(slot, sizeof slot, src->slot_fmt, idx);

    int is_kw = tm->pnames[k] && callee_param_is_declared_kwarg(c, tm, tm->pnames[k]);
    Buf dpre = {0}, dexpr = {0};
    int hasdef = tm->pdefault && tm->pdefault[k] >= 0;
    if (hasdef) tramp_emit_default_expr(c, tm, tm_abi, k, takes_blk, src, clsarg, &dpre, &dexpr);

    buf_puts(pb, "  ");
    if (bm_param_nil_ok(pp, pt)) buf_puts(pb, oint_ctype(pt)); else emit_repr_ctype(c, repr_rendered(c, pt, pt_h), pb);
    if (is_kw) {
      char kv[96];
      int ksym = comp_sym_intern(c, tm->pnames[k]);
      snprintf(kv, sizeof kv, "sp_poly_index_poly(_sp_kwh, sp_box_sym((sp_sym)%d))", ksym);
      buf_printf(pb, " _a%d;\n  if (_sp_haskw && sp_poly_has_key(_sp_kwh, sp_box_sym((sp_sym)%d))) _a%d = ",
                 j, ksym, j);
      if (bm_param_nil_ok(pp, pt)) emit_bm_param_nil_ok(pt, kv, NULL, 1, pb);
      else if (thunk_param_ok(c, pt)) emit_thunk_unbox(c, pt, pt_h, kv, pb);
      else emit_unbox_repr(c, repr_rendered(c, pt, pt_h), kv, pb);
      tramp_emit_default_fallback(c, pp, pt, pt_h, hasdef, &dpre, &dexpr, j, pb);
    } else {
      if (need >= 0) buf_printf(pb, " _a%d;\n  if (argc > %d) _a%d = ", j, need, j);
      else buf_printf(pb, " _a%d = ", j);
      tramp_emit_pos_arg(c, pp, pt, pt_h, boxed_src, slot, idx, pb);
      if (need < 0) buf_puts(pb, ";\n");
      else tramp_emit_default_fallback(c, pp, pt, pt_h, hasdef, &dpre, &dexpr, j, pb);
    }
    free(dpre.p); free(dexpr.p);
    /* Keep this bound parameter (including String Range ends and value-object
       String fields) rooted across later defaults evaluated in this frame. */
    if (ty_gc_holds_refs(c, pt)) {
      char aname[24]; snprintf(aname, sizeof aname, "_a%d", j);
      buf_puts(pb, "  ");
      emit_gc_root_var_refs_h(c, pt, pt_h, aname, pb);
      buf_puts(pb, "\n");
    }
    if (tm->pnames[k]) {
      buf_puts(pb, "  ");
      if (bm_param_nil_ok(pp, pt)) buf_puts(pb, oint_ctype(pt)); else emit_repr_ctype(c, repr_rendered(c, pt, pt_h), pb);
      buf_printf(pb, " lv__a%d = _a%d;\n", j, j);
      ren_push(tm->pnames[k], "_a%d", j);
      if (pp && pp->is_cell) {
        char crn[32]; snprintf(crn, sizeof crn, "_a%d", j);
        emit_inlined_local_decl(c, pp, crn, pb, 1);
        buf_printf(pb, "  (*_cell_%s) = _a%d;\n", crn, j);
      }
    }
  }
  g_ren.n = pd_base;
  if (needs_slot)
    buf_printf(pb, "  for (sp_int _i = 0; _i < argc%s && _i < %d; _i++) _sp_proc_poly_args[_i] = sp_box_nil();\n",
               has_any_kw ? " + _sp_haskw" : "", SP_PROC_ARG_SLOTS);
}

/* Emit an indirect function-pointer call to the target (`with_self` selects
   the self-passing ABI vs the self-less/class-method ABI). */
static void tramp_emit_call_expr(Compiler *c, Scope *tm, int shift, int np, int takes_blk,
                                 int scalar_ret, const TrampSrc *src, const Buf *clsarg,
                                 const char *clslead, const char *args_text, int with_self, Buf *out) {
  int has_args = np > shift || takes_blk;
  buf_puts(out, "((");
  if (scalar_ret) emit_method_ret_ctype(c, tm, out);
  else buf_puts(out, "void");
  buf_puts(out, " (*)(");
  const char *sct = with_self ? bm_self_ctype(c, tm, shift) : NULL;
  int has_lead = 0;
  if (with_self) {
    buf_puts(out, sct);
    has_lead = 1;
  } else if (clsarg->len) {
    buf_puts(out, "sp_Class");
    has_lead = 1;
  }
  if (has_args) {
    for (int k = shift; k < np; k++) {
      if (has_lead || k > shift) buf_puts(out, ", ");
      LocalVar *pp = scope_local(tm, tm->pnames[k]);
      if (pp && pp->type != TY_UNKNOWN) emit_slot_ctype(c, pp, out);
      else emit_ctype(c, pp ? pp->type : TY_INT, out);
    }
    if (takes_blk) buf_puts(out, (has_lead || np > shift) ? ", sp_Proc *" : "sp_Proc *");
  } else if (!has_lead) {
    buf_puts(out, "void");
  }
  buf_printf(out, "))(uintptr_t)%s)(", src->fn);
  if (with_self) {
    if (src->bm) emit_bm_self_arg(sct, src->bm, out);
    else if (strcmp(sct, "sp_RbVal") == 0) buf_puts(out, src->self_boxed);
    else buf_printf(out, "(%s)(uintptr_t)%s", sct, src->self_raw);
    if (has_args) buf_puts(out, ", ");
  } else if (clsarg->len) {
    buf_puts(out, clsarg->p);
    if (has_args) buf_puts(out, clslead);
  }
  buf_puts(out, args_text);
  buf_puts(out, ")");
}

static int tramp_emit(Compiler *c, Scope *tm, int shift, const char *fname, int boxed_src,
                      const TrampSrc *src, int self_cls, int *out_min, int *out_max) {
  const NodeTable *nt = c->nt;
  int np = tm->nparams;
  int mi = (int)(tm - c->scopes);
  ScopeAbi tm_abi = repr_scope_abi(c, mi);
  int scalar_ret = src->channel ? is_scalar_ret(repr_method_ret_ty(tm)) : !tm_abi.ret_void;
  if (out_min) *out_min = 0;
  if (out_max) *out_max = 0;

  int fixed_boxed_wrapper = boxed_src && bam_is_wrapper(c, tm->idx) && tm->rest_idx < 0;
  int bind = !tm->cs_synth && (!bam_is_wrapper(c, tm->idx) || tm->rest_idx >= 0 || fixed_boxed_wrapper);
  int nreq = 0, nfixed = 0;
  for (int k = shift; k < np && bind; k++) {
    if (k == tm->rest_idx || k == tm->kwrest_idx) continue;
    const char *name = tm->pnames[k];
    if (!name || (!fixed_boxed_wrapper && name[0] == '_' && name[1] == '_' &&
                  !nt_param_binds(nt, nt_ref(nt, tm->def_node, "parameters"), name))) {
      bind = 0;
      break;
    }
    if (callee_has_kwarg(c, tm, name)) {
      if (callee_param_is_declared_kwarg(c, tm, name)) continue;
      bind = 0;
      break;
    }
    nfixed++;
    if (!tm->pdefault || tm->pdefault[k] < 0) nreq++;
  }
  int has_any_kw = tm->kwrest_idx >= 0, has_req_kw = 0;
  for (int k = shift; k < np; k++) {
    if (!tm->pnames[k] || !callee_param_is_declared_kwarg(c, tm, tm->pnames[k])) continue;
    has_any_kw = 1;
    if (!(tm->pdefault && tm->pdefault[k] >= 0)) has_req_kw = 1;
  }
  int tramp_declines = (!bind && tm->rest_idx >= 0) ||
                       (!bind && (tm->kwrest_idx >= 0 || has_req_kw)) ||
                       default_writes_body_local(c, tm);
  if (boxed_src) {
    for (int k = shift; k < np && !tramp_declines; k++) {
      if (k == tm->rest_idx) continue;
      LocalVar *pp = tm->pnames[k] ? scope_local(tm, tm->pnames[k]) : NULL;
      if (!thunk_param_ok(c, pp ? pp->type : TY_INT)) tramp_declines = 1;
    }
    if (!bind && !bam_is_wrapper(c, tm->idx)) tramp_declines = 1;
  }
  int binds = (bind || (boxed_src && bam_is_wrapper(c, tm->idx))) && !tramp_declines;
  /* A boxed thunk that would only raise is discarded; return early before
     emitting prototypes, literals, or a body. */
  if (boxed_src && !binds) return 0;

  int needs_slot = boxed_src || (bind && has_any_kw);
  for (int k = shift; k < np && !needs_slot; k++) {
    LocalVar *pp = scope_local(tm, tm->pnames[k]);
    TyKind pt = pp ? pp->type : TY_INT;
    if (pt == TY_POLY || pt == TY_FLOAT || (bind && (k == tm->rest_idx || proc_slot_via_poly(c, pt))))
      needs_slot = 1;
  }
  if (!src->channel) needs_slot = 0;
  if (needs_slot && !g_cgp.needs_proc_poly_argslot) {
    g_cgp.needs_proc_poly_argslot = 1;
    buf_puts(&g_pbuf.proc_protos, "extern SP_TLS sp_RbVal _sp_proc_poly_args[SP_PROC_ARG_SLOTS];\n");
  }

  /* Build the trampoline into a LOCAL buffer so nested procs emitted from
     defaults land in g_pbuf.procs ahead of this function. */
  int literals = fzl_mark();
  Buf mtp_body = {0};
  Buf *pb = &mtp_body;
  buf_printf(pb, src->sig, fname);
  CgClassArg saved_arg = class_arg_enter();
  Buf clsarg = {0};
  const char *clslead = src->bm && self_cls >= 0
    ? emit_bound_cmethod_cls_arg(c, mi, self_cls, src->bm, &clsarg)
    : emit_cmethod_self_cls_arg(c, mi, self_cls, NULL, &clsarg);
  if (bind && tm->rest_idx >= 0) buf_puts(pb, "  SP_GC_SAVE();\n");
  buf_puts(pb, src->preamble);
  if (strncmp(fname, "_mtp_", 5) == 0 && scope_match_is_callers(c, tm))
    buf_puts(pb, "  sp_re_frame _sp_rf SP_CLEANUP(sp_re_frame_pop); sp_re_frame_push(&_sp_rf);\n");
  int takes_blk = tm_abi.has_blk_param;
  if (takes_blk) {
    if (src->channel) buf_printf(pb, "  sp_Proc *_blk = %s; %s = NULL;\n", src->blk, src->blk);
    else buf_printf(pb, "  sp_Proc *_blk = %s;\n", src->blk);
  }
  emit_callee_local_decls(c, tm, pb);
  if (src->channel) {
    buf_printf(pb, "  int _sp_kwpos = %s; %s = 0; (void)_sp_kwpos;\n", src->kwpos, src->kwpos);
    if (!takes_blk) buf_printf(pb, "  %s = NULL;\n", src->blk);
  } else {
    buf_printf(pb, "  int _sp_kwpos = %s; (void)_sp_kwpos;\n", src->kwpos);
    if (tm->kwrest_idx >= 0 && kw_lone_on(c))
      buf_puts(pb, "  sp_RbVal _sp_kwnone = _sp_kwpos == 4 ? _sp_proc_kwnone : sp_box_nil();\n");
    if (!takes_blk) buf_printf(pb, "  (void)%s;\n", src->blk);
  }
  if (src->channel && bam_binop_wrapper(c, mi) && bam_poly_wrapper(c, mi) &&
      sp_streq(bam_builtin_sym(c, mi, ""), "[]")) {
    buf_puts(pb, "  if (argc != 1) {\n"
                 "    sp_RbVal recv = sp_bm_receiver(_m);\n"
                 "    if (sp_rbval_is_string(recv) || (recv.tag == SP_TAG_OBJ && sp_poly_is_array_kind(recv.cls_id))) {\n"
                 "      sp_arity_check(argc, 1, 2, NULL);\n"
                 "      _sp_proc_poly_ret = sp_poly_slice_or_call(recv, sp_proc_arg(0), sp_proc_arg(1));\n"
                 "      return 0;\n"
                 "    }\n"
                 "    if (recv.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(recv.cls_id)) sp_raise_arity(argc, 1, 1, NULL);\n"
                 "    if (argc < 1) sp_raise_arity(argc, 1, 2, NULL);\n"
                 "  }\n");
  } else if (bam_binop_wrapper(c, tm->idx)) {
    buf_puts(pb, "  if (argc < 1) ");
    emit_arity_raise(pb, "argc", 1, name_is_plain_setter(bam_builtin_sym(c, mi, "")) ? 1 : 2, NULL);
    buf_puts(pb, ";\n");
  }
  if (takes_blk) { buf_puts(pb, "  "); emit_gc_root_var(c, TY_PROC, "_blk", pb); buf_puts(pb, "\n"); }

  if (tramp_declines) {
    buf_puts(pb, "  sp_raise_cls(\"NoMethodError\", \"undefined method 'call' for an instance of Method\");\n");
    buf_puts(pb, src->channel ? "  return 0;\n}\n" : "  return sp_box_nil();\n}\n");
  } else {
    if (!bind && bam_is_wrapper(c, tm->idx)) {
      nreq = nfixed = np - shift;
      if (nreq > 0 || tm->rest_idx < 0) {
        buf_puts(pb, "  ");
        emit_arity_check(pb, "argc", nreq, nfixed, NULL);
        buf_puts(pb, ";\n");
      }
    }
    if (bind) {
      tramp_emit_kw_header(c, tm, shift, np, nreq, nfixed, has_any_kw, src, pb);
      tramp_emit_bound_params(c, tm, &tm_abi, shift, np, boxed_src, takes_blk, has_any_kw, needs_slot, src, &clsarg, pb);
    }
    Buf args = {0};
    for (int k = shift; k < np; k++) {
      if (k > shift) buf_puts(&args, ", ");
      TyKind pt; int pt_h;
      LocalVar *pp = tramp_param_slot(c, tm, k, &pt, &pt_h);
      if (bind && k == tm->kwrest_idx && pt == TY_POLY)
        buf_printf(&args, "sp_box_obj(_a%d, %s)", k - shift,
                   kwrest_any_key(c, tm) ? "SP_BUILTIN_POLY_POLY_HASH" : "SP_BUILTIN_SYM_POLY_HASH");
      else if (bind)
        buf_printf(&args, "_a%d", k - shift);
      else {
        char sl[48], ix[16];
        proc_arg_ref(k - shift, sl, sizeof sl);
        snprintf(ix, sizeof ix, "%d", k - shift);
        tramp_emit_pos_arg(c, pp, pt, pt_h, 0, sl, ix, &args);
      }
    }
    if (takes_blk) buf_puts(&args, np > shift ? ", _blk" : "_blk");
    const char *at = args.p ? args.p : "";
    Buf cb = {0};
    if (src->recv_bound) {
      Buf selfc = {0}, selfless = {0};
      tramp_emit_call_expr(c, tm, shift, np, takes_blk, scalar_ret, src, &clsarg, clslead, at, 1, &selfc);
      tramp_emit_call_expr(c, tm, shift, np, takes_blk, scalar_ret, src, &clsarg, clslead, at, 0, &selfless);
      buf_printf(&cb, "%s ? %s : %s", src->recv_bound, selfc.p, selfless.p);
      free(selfc.p); free(selfless.p);
    } else {
      tramp_emit_call_expr(c, tm, shift, np, takes_blk, scalar_ret, src, &clsarg, clslead, at, src->recv_bound_static, &cb);
    }
    free(args.p);
    if (scalar_ret) {
      buf_puts(pb, "  ");
      emit_method_ret_ctype(c, tm, pb);
      buf_printf(pb, " _r = %s;\n", cb.p ? cb.p : "");
      buf_printf(pb, "  %s", src->ret_sink);
      emit_boxed_ret_call(c, tm, "_r", pb);
      buf_puts(pb, ";\n");
    } else {
      buf_printf(pb, "  %s;\n", cb.p ? cb.p : "");
      buf_printf(pb, "  %ssp_box_nil();\n", src->ret_sink);
    }
    buf_printf(pb, "%s}\n", src->ret_tail);
    free(cb.p);
  }
  free(clsarg.p);
  class_arg_leave(saved_arg);
  fzl_publish(literals);
  buf_puts(&g_pbuf.procs, mtp_body.p ? mtp_body.p : "");
  free(mtp_body.p);
  if (binds) {
    if (out_min) *out_min = nreq;
    if (out_max) *out_max = tm->rest_idx >= 0 ? -1 : nfixed;
  }
  return binds;
}

/* Every argument of a Method call boxed into one rooted PolyArray, each
   splat spread into it: what a variadic target takes (a typed-array `push`
   adapter, a bound builtin's wrapper with a rest). Returns the temp. */
int emit_bm_flat_args(Compiler *c, const int *argv, int argc, Buf *b) {
  const NodeTable *nt = c->nt;
  int tflat = ++g_tmp;
  emit_root_new(b, "sp_PolyArray", tflat, " ");
  for (int k = 0; k < argc; k++) {
    Buf ab; memset(&ab, 0, sizeof ab);
    if (nt_kind(nt, argv[k]) == NK_SplatNode) {
      int sx = nt_ref(nt, argv[k], "expression");
      if (sx >= 0) emit_boxed(c, sx, &ab);
      int ts = ++g_tmp;
      buf_printf(b, "{ sp_PolyArray *_t%d = sp_enum_items_from(%s); SP_GC_ROOT(_t%d);"
                    " for (sp_int _i = 0; _i < _t%d->len; _i++)"
                    " sp_PolyArray_push(_t%d, _t%d->data[_i]); } ",
                 ts, ab.p ? ab.p : "sp_box_nil()", ts, ts, tflat, ts);
    }
    else {
      emit_boxed(c, argv[k], &ab);
      buf_printf(b, "sp_PolyArray_push(_t%d, %s); ", tflat, ab.p ? ab.p : "sp_box_nil()");
    }
    free(ab.p);
  }
  return tflat;
}

/* A `&blk` or an anonymous `&` forwards the block of the body it is
   written in, which once that body is inlined is its caller's: the literal
   block or `&expr` the caller passed (resolve_forwarded_block), or the
   real proc the inline was handed in their place (`fw(&pr)`,
   g_yield_proc_ref), which this answers when the node resolves to none
   (blk < 0 for a written blk0). Read as written, the block named a proc
   local the inlined body does not declare, and the C did not compile
   (`def fw(&) = method(:t).call(1, &)`). */


/* The block argument a Method call hands a target that keeps a `&blk`
   parameter: the site's literal block as a proc, a Proc passed with `&`, a
   forwarded one (forwarded_real_proc), or NULL. Nothing is passed to a
   target without one. */
void emit_method_call_block(Compiler *c, int id, Scope *tm, int lead_comma, Buf *b) {
  const NodeTable *nt = c->nt;
  if (!tm->blk_param || !tm->blk_param[0] || tm->yields) return;
  int bn0 = nt_ref(nt, id, "block"), bn = resolve_forwarded_block(c, bn0);
  const char *fwd = forwarded_real_proc(bn0, bn);
  if (lead_comma) buf_puts(b, ", ");
  if (nt_kind(nt, bn) == NK_BlockNode) {
    int tb = ++g_tmp;
    Buf pv; memset(&pv, 0, sizeof pv);
    emit_proc_literal(c, bn, &pv);
    emit_indent(g_pre, g_indent);
    emit_root_ptr(g_pre, "sp_Proc", tb, pv.p, "\n");
    free(pv.p);
    buf_printf(b, "_t%d", tb);
  }
  else if (fwd) buf_puts(b, fwd);
  else {
    int hold = g_pre && ctor_block_fresh(c, id);
    if (hold) emit_ctor_block_hold_open(b);
    if (!emit_forwarded_proc_arg(c, bn, b)) buf_puts(b, "NULL");
    if (hold) buf_puts(b, ")");
  }
}

/* Whether a Method call passes more than plain positionals: a splat,
   keywords or a `**`, or a block. */
int bm_call_needs_layout(const NodeTable *nt, int id, const int *argv, int argc) {
  if (nt_ref(nt, id, "block") >= 0) return 1;
  return nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_KEYWORDS);
}

/* Stage the block once after the arguments and before dispatch. Even an
   owner mismatch or a method without a block slot must observe its effects. */
static struct { int id; const char *blk; } g_staged_block = { -1, NULL };
static void stage_method_block(Compiler *c, int id, char *blk, size_t size) {
  const NodeTable *nt = c->nt;
  /* (one arm of a dispatch that staged it ahead of its arms: emit_bind_call_methods) */
  if (id == g_staged_block.id) { snprintf(blk, size, "%s", g_staged_block.blk); return; }
  /* a forwarded `&blk` or `&` resolves as emit_method_call_block's does */
  int bn0 = nt_ref(nt, id, "block"), bn = resolve_forwarded_block(c, bn0);
  const char *fwd = forwarded_real_proc(bn0, bn);
  if (block_arg_typed_nil(c, id)) {
    emit_block_arg_check_staged(c, id, g_pre);
    return;
  }
  if (bn >= 0 || fwd) {
    Buf pv; memset(&pv, 0, sizeof pv);
    if (fwd) buf_puts(&pv, fwd);
    else if (!emit_forwarded_proc_arg(c, bn, &pv)) emit_proc_literal(c, bn, &pv);
    int tb = ++g_tmp;
    emit_indent(g_pre, g_indent);
    emit_root_ptr(g_pre, "sp_Proc", tb, pv.p, "\n");
    snprintf(blk, size, "_t%d", tb);
    free(pv.p);
  }
}

/* `m.call(...)` on a Method whose target is known only at run time, with
   the arguments laid out as the site wrote them: the Method first, then
   every argument in source order into one boxed list (each splat spread,
   the keywords last and flagged as keywords), then the block, a literal
   one as a proc or one passed with `&`. The Method's trampoline binds them
   (sp_bm_call_spread); the value is boxed, as the fixed casts' is. */
void emit_bm_spread_call(Compiler *c, int id, int recv, const int *argv, int argc, Buf *b) {
  int tr = ++g_tmp;
  Buf rb; memset(&rb, 0, sizeof rb);
  emit_expr(c, recv, &rb);
  emit_indent(g_pre, g_indent);
  emit_root_ptr(g_pre, "sp_BoundMethod", tr, rb.p, "\n");
  free(rb.p);
  char kwp[56];
  int ta = emit_spread_args_kw(c, argv, argc, kwp, sizeof kwp);
  char blk[24] = "NULL";
  stage_method_block(c, id, blk, sizeof blk);
  buf_printf(b, "sp_bm_call_spread(_t%d, %s, sp_box_poly_array(_t%d), %s)", tr, blk, ta, kwp);
}

/* The class a class method bound by the Method `recv` runs on: the
   constant its `K.method(:m)` names, which for an inherited one is the
   subclass (`Sub.method(:make).call` constructs a Sub), also through a
   `super_method`, else `dflt`, the defining class. */
int method_node_recv_class(Compiler *c, int recv, int dflt) {
  const NodeTable *nt = c->nt;
  int mn = method_recv_node(c, recv);
  const char *nm = mn >= 0 ? nt_str(nt, mn, "name") : NULL;
  /* (a super_method keeps its Method's receiver: the same class) */
  while (is_super_method_name(nm) && (mn = method_recv_node(c, nt_ref(nt, mn, "receiver"))) >= 0) nm = nt_str(nt, mn, "name");
  if (mn < 0 || !is_method_ref_name(nm)) return dflt;
  int mr = nt_ref(nt, mn, "receiver");
  if (mr < 0 || (!nt_is_const_ref_kind(nt_kind(nt, mr))))
    return dflt;
  const char *rn = nt_str(nt, mr, "name");
  int ci = rn ? const_node_class_index(c, mr) : -1;
  return ci >= 0 ? ci : dflt;
}

/* `m.call(args)` on a Method bound to a statically known target that takes
   its receiver as self (an instance method, or a class method named through
   its class). The arguments bind to the target's parameters exactly as a
   direct call to it binds them (emit_args_filled over the call's ArgLayout):
   the count judged, an omitted optional defaulted on the bound receiver, a
   rest and its posts, a splat anywhere, keywords, `**` and a block. The call
   goes through the Method's fn, cast to the target's C signature, with the
   Method's self; the Method is evaluated first, ahead of the arguments. */
void emit_bound_method_call(Compiler *c, int id, int recv, int target, Buf *b) {
  Scope *tm = &c->scopes[target];
  ScopeAbi tm_abi = repr_scope_abi(c, target);
  int self_ful = tm_abi.takes_self;
  int tr = ++g_tmp;
  Buf rb; memset(&rb, 0, sizeof rb);
  emit_expr(c, recv, &rb);
  emit_indent(g_pre, g_indent);
  emit_root_ptr(g_pre, "sp_BoundMethod", tr, rb.p, "\n");
  free(rb.p);
  TyKind tret = tm_abi.ret.as_ty;
  int tret_h = tm_abi.ret.handle;
  int is_void = tm_abi.ret_void;
  /* A default that WRITES a method-scope local the body READS cannot be
     answered from the call site (default_writes_body_local), nor one binding
     more parameters than the binder holds (callee_params_past_binder): the
     direct call refuses both at C compile time; a Method call raises when it
     runs. */
  if (default_writes_body_local(c, tm) || callee_params_past_binder(c, id, tm)) {
    buf_printf(b, "(sp_raise_cls(\"NoMethodError\", \"undefined method 'call' for an instance of Method\"), %s)",
               (!is_void && tret_h) ? "NULL" : default_value_from_compiler(c, is_void ? repr_as_ty(c, id) : tret));
    return;
  }
  /* a default reading self or an ivar reads the bound receiver */
  char selfp[96] = "";
  /* (a reopening of Object takes self boxed: its raw slot is boxed by what it holds) */
  const int boxed_self = self_ful && tm_abi.self_kind == SA_SELF_BOXED;
  if (boxed_self) snprintf(selfp, sizeof selfp, "sp_bm_self_boxed(_t%d)", tr);
  else if (self_ful) snprintf(selfp, sizeof selfp, "((sp_%s *)_t%d->self)", c->classes[tm->class_id].c_name, tr);
  /* A default can use the block before the call. Evaluate arguments
     first, then share one proc between the default and the body. */
  int blk_default = tm->is_cmethod && tm_abi.has_blk_param && method_defaults_yield(c, target);
  char blk[24] = "NULL";
  ViewMark mark;
  if (blk_default) {
    mark = hoist_dispatch_args(c, nt_ref(c->nt, id, "arguments"), 1);
    stage_method_block(c, id, blk, sizeof blk);
  }
  Buf args; memset(&args, 0, sizeof args);
  ArmDflt sv_arm = blk_default ? arm_dflt_proc_enter(selfp, tm, blk) :
                   self_ful ? arm_dflt_enter(selfp, tm) : g_arm_dflt;
  const char *lead = "";
  if (boxed_self) { buf_printf(&args, "%s", selfp); lead = ", "; }
  else if (self_ful) { buf_printf(&args, "_t%d->self", tr); lead = ", "; }
  else if (tm_abi.takes_self_cls) {
    char bm[24];
    snprintf(bm, sizeof bm, "_t%d", tr);
    lead = emit_bound_cmethod_cls_arg(c, target, method_node_recv_class(c, recv, tm->class_id), bm, &args);
  }
  {
    /* (a bind_call's first argument is the receiver the Method was bound
       to: the arguments after it are the call's) */
    int an = 0, argsn = nt_ref(c->nt, id, "arguments");
    const int *av = argsn >= 0 ? nt_arr(c->nt, argsn, "arguments", &an) : NULL;
    const char *cn = nt_str(c->nt, id, "name");
    int sh = cn && is_bind_call(cn) && an > 0 ? 1 : 0;
    emit_args_filled_argv(c, target, av ? av + sh : NULL, an - sh, argsn, lead, &args);
  }
  arm_dflt_leave(sv_arm);
  if (blk_default) {
    buf_printf(&args, ", %s", blk);
    view_unwind(mark);
  }
  else emit_method_call_block(c, id, tm, tm->nparams > 0 || args.len > 0, &args);
  /* the fn cast: the target's own C signature */
  Buf cast; memset(&cast, 0, sizeof cast);
  buf_puts(&cast, "((");
  /* a target answering an oint (method_ret_is_oint) is called as one, and
     the call answers it (node_is_oint answers the target's form here) */
  int ret_o = tm_abi.ret.kind == RK_OPT;
  if (is_void) buf_puts(&cast, "void");
  else emit_method_ret_ctype(c, tm, &cast);
  buf_puts(&cast, " (*)(");
  int np = 0;
  if (self_ful) { buf_puts(&cast, boxed_self ? "sp_RbVal" : "void *"); np++; }
  else if (tm_abi.takes_self_cls) { buf_puts(&cast, "sp_Class"); np++; }
  for (int k = 0; k < tm->nparams; k++) {
    if (np++) buf_puts(&cast, ", ");
    LocalVar *pp = tm->pnames[k] ? scope_local(tm, tm->pnames[k]) : NULL;
    if (pp) emit_slot_ctype(c, pp, &cast);   /* a param holding its nil is an oint */
    else emit_ctype(c, TY_POLY, &cast);
  }
  if (tm_abi.has_blk_param) buf_puts(&cast, np++ ? ", sp_Proc *" : "sp_Proc *");
  if (!np) buf_puts(&cast, "void");
  buf_printf(&cast, "))(uintptr_t)_t%d->fn)", tr);
  /* An unresolved target binds a NULL fn: raise as the other Method routes
     do rather than jump through it. */
  /* A pointer's NULL is cast to it: after the comma it is no null pointer
     constant, and the conditional took void * (`m.call(5).v` did not build).
     A by-value object's zero is its struct's (default_value_from_compiler). */
  const char *dflt = ret_o ? oint_nil(tret) : (!is_void && tret_h) ? "NULL" : default_value_from_compiler(c, is_void ? repr_as_ty(c, id) : tret);
  Buf dcast; memset(&dcast, 0, sizeof dcast);
  if (!is_void && sp_streq(dflt, "NULL")) {
    buf_puts(&dcast, "("); emit_repr_ctype(c, repr_rendered(c, tret, tret_h), &dcast); buf_puts(&dcast, ")");
  }
  buf_printf(b, "(!_t%d->fn ? (sp_raise_cls(\"NoMethodError\", sp_sprintf(\"undefined method '%%s' for an instance of Object\","
                " _t%d->name ? _t%d->name : \"?\")), %s%s) : ", tr, tr, tr, dcast.p ? dcast.p : "", dflt);
  free(dcast.p);
  if (is_void) buf_printf(b, "(%s(%s), %s))", cast.p, args.p ? args.p : "", default_value_from_compiler(c, repr_as_ty(c, id)));
  else buf_printf(b, "%s(%s))", cast.p, args.p ? args.p : "");
  free(cast.p); free(args.p);
}

/* The class or module a builtin's or an accessor's `__bam_` wrapper stands
   for, for the name the bind refusal and the bind's tests give: the
   wrapper's own `class_id` is -1 (its scope is a top-level def), so its
   owner comes off the record (bam_owner_ci, or bam_owner's name). */
const char *bind_owner_name(Compiler *c, int target) {
  int cid = c->scopes[target].class_id;
  if (cid >= 0) return c->classes[cid].name;
  const char *own = NULL;
  int oci = bam_owner(c, target, &own);
  if (oci >= 0) return c->classes[oci].name;
  return own ? own : "Object";
}

/* Whether a value of static type `ot` is an instance of the builtin class or
   module `own`, as `um.bind` asks of it: the ancestors its class's chain
   names include own (CRuby's lookup order, builtin_ancestor_at), a user
   class's by the builtin above its chain root and the modules it mixes in.
   Answers 1 for a proven instance, 0 for a proven non-instance and -1 where
   the type cannot tell (a poly or untracked value is no literal): the run
   checks it (emit_method_bind_target) -- what nothing disproves is no
   instance either, bind(String) accepted a String receiver's sibling. */
static int bind_arg_isa_builtin(Compiler *c, int arg, TyKind ot, const char *own) {
  if (sp_streq(own, "Object") || sp_streq(own, "BasicObject")) return 1;
  /* a module's UnboundMethod binds any receiver, its impl running on it:
     CRuby's bind skips the kind_of? test for a T_MODULE owner entirely, so a
     class under BasicObject only binds Kernel's too */
  if (is_builtin_module_name(own)) return 1;
  const char *an = NULL;   /* the nearest builtin above the arg's class */
  if (ty_is_object(ot)) {
    int a = ty_object_class(ot);
    /* the id is the builtin row's own (negative: String's, Object's ...),
       the struct and data sentinels apart */
    int bp = class_builtin_parent(c, a);
    an = bp == -145 ? "Struct" : bp == -146 ? "Data" : NULL;
    for (int i = 0; !an && builtin_class_at(i); i++)
      if (builtin_class_at(i)->id == bp) an = builtin_class_at(i)->name;
    /* a user class can mix the module `own` names in */
    int mci = comp_builtin_class_named(c, own);
    if (mci >= 0 && comp_class_is_module(c, &c->classes[mci]) && class_mixes_in(c, a, mci, 0)) return 1;
    /* and can sit under `own` in the program's own hierarchy: a user
       subclass of a reopened builtin (`S2 < String` once `class String` is
       reopened) chains to the class entry, which class_builtin_parent does
       not name a builtin for */
    if (mci >= 0 && class_isa_user(c, a, mci)) return 1;
  }
  else {
    /* a literal's class is concrete where its static type is not: the
       element kinds of `[]` are unfixed, but the value is an Array */
    if (ot == TY_POLY || ot == TY_UNKNOWN) {
      switch (nt_kind(c->nt, arg)) {
      case NK_ArrayNode:  an = "Array";   break;
      case NK_HashNode:   an = "Hash";    break;
      case NK_StringNode: case NK_XStringNode:
      case NK_InterpolatedStringNode: case NK_InterpolatedXStringNode:
        an = "String"; break;
      case NK_SymbolNode: case NK_InterpolatedSymbolNode:
        an = "Symbol";  break;
      case NK_IntegerNode: an = "Integer"; break;
      case NK_FloatNode:  an = "Float";   break;
      case NK_TrueNode:   an = "TrueClass";  break;
      case NK_FalseNode:  an = "FalseClass"; break;
      case NK_NilNode:    an = "NilClass";   break;
      case NK_RangeNode:  an = "Range";   break;
      default:
        /* a poly or untracked value may be the instance at run time:
           nothing here disproves it, and nothing proves it either */
        return -1;
      }
    }
    an = an ? an : root_receiver_class(ot);
    /* a value typed bool is a true or a false: the run answers which */
    if (ot == TY_BOOL && (sp_streq(own, "TrueClass") || sp_streq(own, "FalseClass"))) return 1;
  }
  for (int i = 0; an; i++) {
    const char *a = builtin_ancestor_at(an, i);
    if (!a) break;
    if (sp_streq(a, own)) return 1;
  }
  return 0;
}

/* Whether the argument `arg`, of static type `ot`, cannot be bound to the
   instance method `target`: CRuby binds only an instance of the method's
   owner or of a subclass of it, and anything to a module's method. */
int bind_owner_mismatch(Compiler *c, int target, int arg, TyKind ot) {
  Scope *tm = &c->scopes[target];
  int cid = tm->class_id;
  /* a __bam_ wrapper's scope sits at the top level: it stands for a method
     of the owner it records (bam_owner), whose instances bind and whose
     non-instances raise */
  if (cid < 0) {
    const char *own = NULL;
    int oci = bam_owner(c, target, &own);
    if (oci >= 0) {
      /* a reopened builtin's class entry still names the builtin: its
         values are instances of it (a String literal binds String's), which
         the user-class test below would deny */
      if (c->classes[oci].is_builtin_const)
        return oci == comp_core_class(c, CORE_OBJECT)
                 ? ty_is_object(ot) && class_is_blank_slate(c, ty_object_class(ot))
                 : bind_arg_isa_builtin(c, arg, ot, c->classes[oci].name) == 0;
      return !ty_is_object(ot) ? ot != TY_POLY && ot != TY_UNKNOWN
                             : !class_isa_user(c, ty_object_class(ot), oci);
    }
    /* what the argument's type cannot tell is no mismatch: the bind site
       tests it at run time (emit_method_bind_target) */
    if (own) return bind_arg_isa_builtin(c, arg, ot, own) == 0;
    return 0;
  }
  /* (every object is an Object: a method of the program's Object binds to any) */
  if (tm->is_cmethod || comp_class_is_module(c, &c->classes[cid])) return 0;
  /* (a class under BasicObject only is no Object) */
  if (cid == comp_core_class(c, CORE_OBJECT)) return ty_is_object(ot) && class_is_blank_slate(c, ty_object_class(ot));
  /* a reopened builtin's class entry still names the builtin: its values
     are instances of it (a String literal binds String's), which the
     user-class test below would deny */
  if (c->classes[cid].is_builtin_const) return bind_arg_isa_builtin(c, arg, ot, c->classes[cid].name) == 0;
  /* a builtin-typed value is concretely not an instance of a user class; a
     poly or untracked one may be, which the run answers */
  if (!ty_is_object(ot)) return ot != TY_POLY && ot != TY_UNKNOWN;
  return !class_isa_user(c, ty_object_class(ot), cid);
}

/* The class of the program whose instances target, one of its instance methods, binds: obj an object of it or of a
   class below it, kept as an object pointer. -1 for a class method, a module's (which binds anything), a reopened
   builtin's or a value class's. */
int bind_user_owner(Compiler *c, int target) {
  const Scope *tm = &c->scopes[target];
  int cid = tm->class_id;
  if (cid < 0 || tm->is_cmethod || comp_class_is_module(c, &c->classes[cid]) || c->classes[cid].is_builtin_const ||
      is_builtin_reopen(c->classes[cid].name) || comp_ty_value_obj(c, ty_object(cid)))
    return -1;
  return cid;
}

/* The owner the bind site tests obj against at run time (emit_poly_isa_test
   on the boxed obj): the class or module the __bam_ wrapper stands for,
   where bind_arg_isa_builtin could prove neither answer. NULL where the
   site's emit needs no test: a proven instance or non-instance (the latter
   bind_owner_mismatch raises on), a module's own, which binds anything, or
   an ownerless wrapper's. */
const char *bind_runtime_check_owner(Compiler *c, int target, int arg, TyKind ot) {
  int cid = c->scopes[target].class_id;
  /* a def the capture pinned on a reopened builtin's class entry takes the
     builtin's instance test too: a poly or untracked argument answers it
     at run time; so does an instance method of a class of the program,
     whose boxed argument may be an instance of it or not (bind_user_owner) */
  if (cid >= 0)
    return (ot == TY_POLY || ot == TY_UNKNOWN) && (c->classes[cid].is_builtin_const || bind_user_owner(c, target) >= 0)
             ? c->classes[cid].name : NULL;
  const char *own = NULL;
  int oci = bam_owner(c, target, &own);
  if (oci >= 0) return ot == TY_POLY || ot == TY_UNKNOWN ? c->classes[oci].name : NULL;
  return own && bind_arg_isa_builtin(c, arg, ot, own) == -1 ? own : NULL;
}

/* `um.bind_call(obj, args...)` on an UnboundMethod whose target is a known
   instance method: bind(obj).call(args...) without the Method. obj runs
   first, into a rooted temporary, and must be an instance of the method's
   owner (any object will do for a module's), else CRuby's TypeError once
   the arguments have run. The arguments after obj bind to the target's
   parameters as bind(obj).call binds them (emit_bound_method_call): the
   direct call's ArgLayout over that run of the site's arguments, so the
   count is judged, an omitted optional defaults on obj, and a rest and its
   posts, a splat anywhere, keywords, `**` and a block (literal or `&`)
   each bind as they do there. Binding each argument to one parameter, with
   the rest refused, left every splat, named keyword and `**` an
   unsupported call, and passed no block to a target keeping `&b`, whose C
   call was one argument short. */
void emit_bind_call(Compiler *c, int id, int target, const int *argv, int argc, Buf *b) {
  Scope *tm = &c->scopes[target];
  int cid = tm->class_id;
  TyKind ot = repr_as_ty(c, argv[0]);
  /* a builtin's __bam_ wrapper is a top-level def: the owner the argument
     must be an instance of is the method it stands for's (bind_owner_name),
     and its self is the wrapper's first parameter -- obj binds to it as
     any other argument, so the whole argument run fills the call */
  const char *cn = cid >= 0 ? c->classes[cid].name : bind_owner_name(c, target);
  if (bind_owner_mismatch(c, target, argv[0], ot)) {
    emit_args_run(c, argv, argc);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_raise_cls(\"TypeError\", \"bind argument must be an instance of %s\");\n", cn);
    const char *dv = default_value_from_compiler(c, repr_as_ty(c, id));
    buf_puts(b, dv ? dv : "0");
    return;
  }
  ScopeAbi tm_abi = repr_scope_abi(c, target);
  if (cid < 0) {
    Buf args; memset(&args, 0, sizeof args);
    emit_args_filled_argv(c, target, argv, argc, nt_ref(c->nt, id, "arguments"), "", &args);
    emit_method_call_block(c, id, tm, 1, &args);
    int is_void = tm_abi.ret_void;
    if (is_void) buf_puts(b, "(");
    buf_puts(b, mc_method(c, tm));
    buf_printf(b, "(%s)", args.p ? args.p : "");
    if (is_void) buf_printf(b, ", %s)", default_value_from_compiler(c, repr_as_ty(c, id)));
    free(args.p);
    return;
  }
  int value = c->classes[cid].is_value_type;
  /* (a reopening of Object takes self boxed: any value binds to it) */
  const int boxed_self = tm_abi.self_kind == SA_SELF_BOXED;
  int to = ++g_tmp;
  Buf ob; memset(&ob, 0, sizeof ob);
  if (boxed_self) emit_boxed(c, argv[0], &ob);
  else emit_expr(c, argv[0], &ob);
  emit_indent(g_pre, g_indent);
  if (boxed_self) emit_root_rbval(g_pre, to, ob.p, "\n");
  else if (value) {
    emit_ctype(c, ot, g_pre);
    buf_printf(g_pre, " _t%d = %s;\n", to, ob.p ? ob.p : "");
  }
  else buf_printf(g_pre, "void *_t%d = (void *)(%s); SP_GC_ROOT(_t%d);\n", to, ob.p ? ob.p : "NULL", to);
  free(ob.p);
  char selfp[96];
  if (value || boxed_self) snprintf(selfp, sizeof selfp, "_t%d", to);
  else snprintf(selfp, sizeof selfp, "((sp_%s *)_t%d)", c->classes[cid].c_name, to);
  /* a default reading self or an ivar reads obj */
  ArmDflt sv_arm = !value ? arm_dflt_enter(selfp, tm) : g_arm_dflt;
  Buf args; memset(&args, 0, sizeof args);
  buf_puts(&args, selfp);
  emit_args_filled_argv(c, target, argv + 1, argc - 1, nt_ref(c->nt, id, "arguments"), ", ", &args);
  arm_dflt_leave(sv_arm);
  emit_method_call_block(c, id, tm, 1, &args);
  int is_void = tm_abi.ret_void;
  if (is_void) buf_puts(b, "(");
  buf_puts(b, mc_method(c, tm));
  buf_printf(b, "(%s)", args.p ? args.p : "");
  if (is_void) buf_printf(b, ", %s)", default_value_from_compiler(c, repr_as_ty(c, id)));
  free(args.p);
}

static const char *bind_call_zero(Compiler *c, Repr slot) {
  return slot.as_ty == TY_POLY ? "sp_box_nil()" : slot.handle ? "NULL" : res_zero(c, slot.as_ty, slot.kind == RK_OPT);
}

/* Both boxed receivers and held methods join the arms in the call's
   representation, including an optional numeric result's nil bit. */
static Repr emit_bind_call_slot(Compiler *c, int id, int tr, Buf *b) {
  TyKind ty = repr_as_ty(c, id);
  if (ty_is_unknown_or_void(ty)) ty = TY_POLY;
  Repr slot = repr_dispatch_slot(c, id, ty, repr_native_call_handle(c, id));
  emit_result_ctype(c, slot, b);
  buf_printf(b, " _t%d = %s; ", tr, bind_call_zero(c, slot));
  return slot;
}

/* Class values use their attached class's parent chain. Module
   inclusion does not let the includee bind a module's singleton method. */
static void emit_singleton_bind_check(Compiler *c, int owner, int obj, int to, Buf *b) {
  int nd;
  const int *ds = comp_descendants(c, owner, &nd);
  char cls[40];
  snprintf(cls, sizeof cls, "sp_unbox_class(_t%d)", to);
  buf_printf(b, "switch (_t%d.tag == SP_TAG_CLASS ? ", to);
  emit_class_value_key(c, obj, cls, b);
  buf_printf(b, " : -1) { case %d: ", owner);
  for (int k = 0; k < nd; k++) buf_printf(b, "case %d: ", ds[k]);
  buf_puts(b, "break; default: sp_raise_cls(\"TypeError\", \"singleton method called for a different object\"); } ");
}

/* Is scope s an instance method of a reopened builtin class (not Object's,
   which any value binds to)? Its owner is told by a test of the value's type. */
static int builtin_class_method(Compiler *c, int s) {
  int cid = c->scopes[s].class_id;
  return cid >= 0 && !c->scopes[s].is_cmethod && is_builtin_reopen(c->classes[cid].name) &&
         !comp_class_is_module(c, &c->classes[cid]) && !sp_streq(c->classes[cid].name, "Object") &&
         !sp_streq(c->classes[cid].name, "BasicObject");
}
/* Is scope s a method of a reopened builtin whose self is not a box or an
   object pointer: a number, a Symbol, a String, a Range, a Time, nil? */
static int builtin_unboxed_self(Compiler *c, int s) {
  int cid = c->scopes[s].class_id;
  if (cid < 0 || c->scopes[s].is_cmethod || !is_builtin_reopen(c->classes[cid].name)) return 0;
  switch (repr_self_kind_for(c, cid, s)) {
    case SA_SELF_STRBUF: case SA_SELF_STR_BYTES: case SA_SELF_INT: case SA_SELF_FLOAT: case SA_SELF_SYM:
    case SA_SELF_NIL: case SA_SELF_BOOL: case SA_SELF_RANGE: case SA_SELF_TIME: return 1;
    default: return 0;
  }
}
/* One target's arm of emit_bind_call_boxed: obj (the boxed `_t<to>`) must be
   an instance of the target's owner, of a subclass of it, else CRuby's
   TypeError; then the target runs with it as self, the arguments after obj
   bound as emit_bind_call binds them, and its answer goes to `_t<tr>`, a slot
   of `slot`'s type. */
static void emit_bind_call_arm(Compiler *c, int id, int target, const int *argv, int argc,
                               int to, int tr, Repr slot, const char *kv, int singleton_ci, const char *blk, Buf *b) {
  Scope *tm = &c->scopes[target];
  ScopeAbi tm_abi = repr_scope_abi(c, target);
  int cid = tm->class_id;
  const char *cn = bind_owner_name(c, target);
  /* (a reopening of Object takes self boxed: every value is an instance but
     an object of a class under BasicObject only) */
  const int boxed_self = tm_abi.self_kind == SA_SELF_BOXED;
  if (singleton_ci) emit_singleton_bind_check(c, singleton_ci - 1, argv[0], to, b);
  else if (cid < 0) {
    /* A builtin wrapper takes the object as its first explicit argument.
       Use the same owner check as bind before converting that argument. */
    char obj[32]; snprintf(obj, sizeof obj, "_t%d", to);
    const char *own = bind_runtime_check_owner(c, target, argv[0], repr_as_ty(c, argv[0]));
    if (own) {
      buf_puts(b, "if (!(");
      if (!emit_poly_isa_test(c, own, comp_builtin_class_named(c, own), obj, 0, b))
        unsupported(c, id, "checking the owner of a held builtin method");
      buf_printf(b, ")) sp_raise_cls(\"TypeError\", \"bind argument must be an instance of %s\"); ", cn);
    }
    else if (bind_owner_mismatch(c, target, argv[0], repr_as_ty(c, argv[0]))) {
      buf_printf(b, "sp_raise_cls(\"TypeError\", \"bind argument must be an instance of %s\"); ", cn);
      return;
    }
  }
  else if (builtin_class_method(c, target)) {
    char obj[32]; snprintf(obj, sizeof obj, "_t%d", to);
    buf_puts(b, "if (!(");
    if (!emit_poly_isa_test(c, c->classes[cid].name, cid, obj, 0, b))
      unsupported(c, id, "checking the owner of a held builtin method");
    buf_printf(b, ")) sp_raise_cls(\"TypeError\", \"bind argument must be an instance of %s\"); ", cn);
    /* (an Integer method's self is a machine integer, which a Bignum is not) */
    if (tm_abi.self_kind == SA_SELF_INT)
      buf_printf(b, "if (%s.tag == SP_TAG_BIGINT) sp_raise_cls(\"NotImplementedError\", \"spinel: bind_call of an Integer method "
                    "on a Bignum is not modeled\"); ", obj);
  }
  else if (boxed_self) {
    int any = 0;
    for (int k = 0; k < c->nclasses; k++) {
      if (!class_is_blank_slate(c, k)) continue;
      if (!any) buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && (0", to);
      buf_printf(b, " || _t%d.cls_id == %d", to, k);
      any = 1;
    }
    if (any) buf_printf(b, ")) sp_raise_cls(\"TypeError\", \"bind argument must be an instance of %s\"); ", cn);
  }
  else {
    /* (a site's method is owned by each class made there: obj must be an
       instance of the one the Method came from, `kv`, which the message names) */
    int rt = kv && cplan_rt_site(c, cid);
    buf_printf(b, "if (!(_t%d.tag == SP_TAG_OBJ && (0", to);
    for (int k = 0; k < c->nclasses; k++)
      if (class_isa_user(c, k, cid)) buf_printf(b, " || _t%d.cls_id == %d", to, k);
    /* (a module's method binds any object in CRuby; the method here is compiled for its includers' instances) */
    if (!rt && comp_class_is_module(c, &c->classes[cid]))
      buf_puts(b, "))) sp_raise_cls(\"NotImplementedError\", \"spinel: binding a module's method to an object whose class does not include the module is not modeled\"); ");
    else if (!rt) buf_printf(b, "))) sp_raise_cls(\"TypeError\", \"bind argument must be an instance of %s\"); ", cn);
    else
      buf_printf(b, ") && (!sp_rtclass_id_p(%s.cls_id) || sp_obj_rtclass_fn(_t%d) == %s.cls_id))) sp_raise_cls(\"TypeError\", "
                    "sp_sprintf(\"bind argument must be an instance of %%s\", sp_class_display(%s))); ", kv, to, kv, kv);
  }
  char selfp[96];
  if (singleton_ci) snprintf(selfp, sizeof selfp, "sp_unbox_class(_t%d)", to);
  else if (cid < 0) selfp[0] = 0;
  else if (builtin_unboxed_self(c, target)) {
    char obj[32]; snprintf(obj, sizeof obj, "_t%d", to);
    Buf u; memset(&u, 0, sizeof u);
    ScopeSelfKind sk = tm_abi.self_kind;
    if (sk == SA_SELF_STRBUF) buf_printf(&u, "sp_poly_recv_strbuf(%s, \"bind_call\")", obj);
    else if (sk == SA_SELF_NIL) buf_puts(&u, "0");
    else emit_unbox_text(c, infer_builtin_self(c, cid), obj, &u);
    snprintf(selfp, sizeof selfp, "%s", u.p);
    free(u.p);
  }
  else if (boxed_self) snprintf(selfp, sizeof selfp, "_t%d", to);
  else if (tm_abi.self_kind == SA_SELF_VOBJ) snprintf(selfp, sizeof selfp, "(*(sp_%s *)_t%d.v.p)", c->classes[cid].c_name, to);
  else snprintf(selfp, sizeof selfp, "((sp_%s *)_t%d.v.p)", c->classes[cid].c_name, to);
  ArmDflt sv_arm = singleton_ci ? arm_dflt_proc_enter(selfp, tm, blk)
                         : arm_dflt_enter_with_deref(selfp, tm_abi.self_kind == SA_SELF_VOBJ ? "." : "->", tm);
  Buf call; memset(&call, 0, sizeof call);
  buf_puts(&call, mc_method(c, tm));
  buf_puts(&call, "(");
  const char *lead = "";
  if (singleton_ci) lead = emit_cmethod_class_value_arg(c, target, selfp, &call);
  else if (cid >= 0) { buf_puts(&call, selfp); lead = ", "; }
  /* what the binding puts ahead of the call (a splat's gather, a `**`
     merge) is this arm's alone */
  Buf apre; memset(&apre, 0, sizeof apre);
  Buf *sv_pre = g_pre; g_pre = &apre;
  int skip = cid >= 0;
  emit_args_filled_argv(c, target, argv + skip, argc - skip, nt_ref(c->nt, id, "arguments"), lead, &call);
  /* (the call's block, to a method that takes one by its proc form, as emit_bind_call passes it) */
  if (tm_abi.has_blk_param) buf_printf(&call, "%s%s", *lead || tm->nparams ? ", " : "", blk);
  g_pre = sv_pre;
  arm_dflt_leave(sv_arm);
  buf_puts(&call, ")");
  if (apre.p && apre.p[0]) buf_puts(b, apre.p);
  TyKind kr = tm_abi.ret.as_ty;
  if (tm_abi.ret_void)
    buf_printf(b, "%s; _t%d = %s;", call.p, tr, bind_call_zero(c, slot));
  else {
    buf_printf(b, "_t%d = ", tr);
    if (slot.as_ty == TY_POLY && kr != TY_POLY) emit_boxed_ret_call(c, tm, call.p, b);
    else if (slot.as_ty != TY_POLY && kr == TY_POLY) emit_unbox_repr(c, slot, call.p, b);
    else emit_text_conversion(c, id, tm_abi.ret, slot, CO_HOLD, call.p, "a bound method result", b);
    buf_puts(b, ";");
  }
  free(apre.p); free(call.p);
}

/* `um.bind_call(obj, args...)` where what binds is known only at run time:
   obj is a boxed value (`bind_call(list[0])`), or um is
   `k.instance_method(:m)` on a Class value k that only the run time knows
   (`def go(k) = k.instance_method(:m).bind_call(k.new)`), which names no
   one target. In the second, k runs first and a class without `m` raises
   CRuby's NameError before obj does; obj and the arguments then run once,
   into boxed temporaries (hoist_dispatch_args), and a switch on k's class
   picks the class's own `m`, each arm checking obj and binding the
   arguments for its target (emit_bind_call_arm). `target` is the one target
   when um has it, else -1 and `kn` is the Class value; with both, k runs
   first and the one arm also checks obj against k's class, which may be
   made at run time (cplan_bind_call_rt_owner). The call answers
   `id`'s type. Such a site fell through to the call on a value of unknown
   type and raised NoMethodError, "undefined method 'bind_call' for
   unknown", or, with a boxed obj, was refused. */
void emit_bind_call_boxed(Compiler *c, int id, int target, int kn, const char *sym,
                                 const int *argv, int argc, Buf *b) {
  int tk = ++g_tmp, to = ++g_tmp, tr = ++g_tmp;
  char tkn[24]; snprintf(tkn, sizeof tkn, "_t%d", tk);
  buf_puts(b, "({ ");
  int lookup = nt_ref(c->nt, id, "receiver");
  if (kn >= 0) {
    if (repr_as_ty(c, kn) == TY_CLASS) {
      buf_printf(b, "sp_Class _t%d = ", tk);
      emit_expr(c, kn, b);
      buf_puts(b, "; ");
    } else {
      int tv = ++g_tmp;
      emit_root_boxed_node(c, kn, tv, " ", b);
      buf_printf(b, "if (_t%d.tag != SP_TAG_CLASS) ", tv);
      emit_instance_lookup_nomethod(c, lookup, tv, b);
      buf_printf(b, "sp_Class _t%d = sp_unbox_class(_t%d); ", tk, tv);
    }
  }
  if (kn >= 0 && target < 0) {
    buf_puts(b, "switch ("); emit_class_value_key(c, kn, tkn, b); buf_puts(b, ") {");
    for (int k = 0; k < c->nclasses; k++)
      if (class_value_bind_call_arm_class(c, lookup, k) &&
          class_value_bind_call_target(c, lookup, k, sym, NULL) >= 0)
        buf_printf(b, " case %d:", k);
    buf_puts(b, " break; default: ");
    emit_instance_lookup_absent(c, lookup, sym, tkn, b);
    buf_puts(b, " } ");
  }
  Buf hp; memset(&hp, 0, sizeof hp);
  Buf *sv_pre = g_pre; g_pre = &hp;
  ViewMark args_mark = hoist_dispatch_args(c, nt_ref(c->nt, id, "arguments"), nt_call_has_block_arg(c->nt, id));
  char blk[24] = "NULL";
  stage_method_block(c, id, blk, sizeof blk);
  g_pre = sv_pre;
  buf_drain_to(&hp, b);
  Buf ob; memset(&ob, 0, sizeof ob);
  emit_boxed(c, argv[0], &ob);
  emit_root_rbval(b, to, ob.p, " ");
  free(ob.p);
  Repr slot = emit_bind_call_slot(c, id, tr, b);
  if (target >= 0) emit_bind_call_arm(c, id, target, argv, argc, to, tr, slot, kn >= 0 ? tkn : NULL, 0, blk, b);
  else {
    buf_puts(b, "switch ("); emit_class_value_key(c, kn, tkn, b); buf_puts(b, ") {");
    for (int k = 0; k < c->nclasses; k++) {
      if (!class_value_bind_call_arm_class(c, lookup, k)) continue;
      int tmi = class_value_bind_call_target(c, lookup, k, sym, NULL);
      if (tmi < 0) continue;
      buf_printf(b, " case %d: { ", k);
      emit_bind_call_arm(c, id, tmi, argv, argc, to, tr, slot, tkn, 0, blk, b);
      buf_puts(b, " } break;");
    }
    buf_puts(b, " } ");
  }
  buf_printf(b, "_t%d; })", tr);
  view_unwind(args_mark);
}

/* Dispatch a boxed value or a Method without a single static target
   (held: the targets are all the program captures, not this one's own).
   Snapshot the receiver before the arguments, then check the unbound flag
   and dispatch by function. Each arm checks its owner's receiver type.
   A builtin with no compiled arm raises NotImplementedError. */
static int emit_bind_call_methods(Compiler *c, int id, int recv, const int *argv, int argc,
                                  const CplanHeldMethod *targets, int nheld, int held, Buf *b) {
  if (!nheld) return 0;
  int tu = ++g_tmp, to = ++g_tmp, tr = ++g_tmp;
  buf_puts(b, "({ "); emit_root_boxed_node(c, recv, tu, " ", b);
  Buf hp; memset(&hp, 0, sizeof hp);
  Buf *sv_pre = g_pre; g_pre = &hp;
  ViewMark args_mark = hoist_dispatch_args(c, nt_ref(c->nt, id, "arguments"), 1);
  char blk[24] = "NULL";
  stage_method_block(c, id, blk, sizeof blk);
  g_pre = sv_pre;
  buf_drain_to(&hp, b);
  Buf ob; memset(&ob, 0, sizeof ob);
  emit_boxed(c, argv[0], &ob);
  emit_root_rbval(b, to, ob.p, " ");
  free(ob.p);
  /* (CRuby's message names the receiver alone) */
  buf_printf(b, "if (!(_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_METHOD && _t%d.v.p && ((sp_BoundMethod *)_t%d.v.p)->unbound)) "
                "sp_raise_nomethod(sp_nomethod_msg(\"bind_call\", _t%d)); ", tu, tu, tu, tu, tu);
  Repr slot = emit_bind_call_slot(c, id, tr, b);
  char owner[80];
  snprintf(owner, sizeof owner, "((sp_BoundMethod *)_t%d.v.p)->owner", tu);
  int dispatch = held || nheld > 1 || !targets[0].singleton_ci;
  for (int i = 0; i < nheld; i++) {
    if (dispatch) {
      int ti = targets[i].mi;
      buf_printf(b, "if (((sp_BoundMethod *)_t%d.v.p)->fn == (sp_int)(uintptr_t)&%s", tu, mc_method_held(c, ti));
      /* (a Method taken from a builtin value holds its __bam_ wrapper: it is known by its name and owner) */
      if (!targets[i].singleton_ci && builtin_class_method(c, ti))
        buf_printf(b, " || (%s.cls_id == %d && !strcmp(((sp_BoundMethod *)_t%d.v.p)->name, \"%s\"))",
                   owner, c->scopes[ti].class_id, tu, c->scopes[ti].name);
      buf_puts(b, ") { ");
    }
    if (targets[i].forwarded) {
      int mi = targets[i].mi;
      buf_printf(b, "if (!(sp_poly_is_a(_t%d, %s)", to, owner);
      CplanInstanceArm arms[VER_MAX_ARMS];
      for (int k = 0; k < c->nclasses; k++) {
        if (!class_isa_user(c, k, c->scopes[mi].class_id)) continue;
        int n = cplan_bind_call_entry(c, id, k, mi, arms);
        if (!n) continue;
        buf_printf(b, " || (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == %d", to, to, k);
        for (int j = 0; j < n && arms[j].cell[0]; j++) {
          buf_puts(b, j + 1 == n ? " && (" : " && !(");
          emit_instance_arm_match(c, &arms[j], b);
          buf_puts(b, ")");
        }
        buf_puts(b, ")");
      }
      buf_printf(b, ")) sp_raise_cls(\"TypeError\", sp_sprintf(\"bind argument must be an instance of %%s\", sp_class_to_s(%s))); ", owner);
    }
    /* (a builtin's wrapper runs as bind(obj).call does: the Method it binds tests obj and keeps it in the form the
       wrapper takes) */
    int wrapped = 0;
    if (c->scopes[targets[i].mi].class_id < 0) {
      int sv_id = g_staged_block.id;
      const char *sv_blk = g_staged_block.blk;
      g_staged_block.id = id; g_staged_block.blk = blk;
      wrapped = emit_bind_call_wrapper(c, id, recv, targets[i].mi, targets[i].capture, tu, to, tr, argv, argc, b);
      g_staged_block.id = sv_id; g_staged_block.blk = sv_blk;
    }
    if (!wrapped) {
      int sv_held = sg_held_enter(c, targets[i].mi);
      emit_bind_call_arm(c, id, targets[i].mi, argv, argc, to, tr, slot, owner, targets[i].singleton_ci, blk, b);
      c->sg_held = sv_held;
    }
    if (dispatch) buf_puts(b, " }\nelse ");
  }
  if (dispatch)
    buf_puts(b, "sp_raise_cls(\"NotImplementedError\", \"spinel: bind_call of an UnboundMethod held in a variable, of a builtin method or one no arm is made for, is not modeled\"); ");
  buf_printf(b, "_t%d; })", tr);
  view_unwind(args_mark);
  return 1;
}

int emit_bind_call_held(Compiler *c, int id, int recv, const int *argv, int argc, Buf *b) {
  if (recv < 0 || argc < 1 || nt_kind(c->nt, argv[0]) == NK_SplatNode) return 0;
  Repr r = repr_of(c, recv);
  if (r.kind == RK_BOXED) {
    if (an_user_defines_method(c, "bind_call")) return 0;
  }
  else if (r.as_ty != TY_METHOD || cplan_method_call(c, id).mi >= 0) return 0;
  int nheld;
  const CplanHeldMethod *targets = cplan_held_methods(c, &nheld);
  return emit_bind_call_methods(c, id, recv, argv, argc, targets, nheld, 1, b);
}

/* `um.bind_call(obj, args...)` on a known capture. A singleton method
   uses the saved function and a class receiver. For an instance method,
   use a direct call on an obj of a known class
   (emit_bind_call), or on a boxed obj, its class checked at run time, where
   the class um is looked up on binds that target too (emit_bind_call_boxed),
   as it is where a site class owns the target (cplan_bind_call_rt_owner).
   Returns 0, emitting nothing, for any other call. */
static int emit_bind_call_program_target(Compiler *c, int id, int recv, int target, const int *argv, int argc, Buf *b);
int emit_bind_call_target(Compiler *c, int id, int recv, const CallPlan *plan, const int *argv, int argc, Buf *b) {
  if (plan->via == UC_CMETH) {
    if (nt_kind(c->nt, argv[0]) == NK_SplatNode) return 0;
    CplanHeldMethod targets[2 * (VER_MAX_ARMS + 1)];
    int n = cplan_singleton_bind_targets(c, plan, targets);
    return emit_bind_call_methods(c, id, recv, argv, argc, targets, n, 0, b);
  }
  int target = plan->mi;
  if (target < 0 || plan->dispatch == CP_SWITCH) return 0;
  /* a __bam_ wrapper's scope sits at the top level, but the argument binds
     to the instance type its first parameter takes: the direct call is the
     wrapper's own, obj checked against the owner it stands for
     (emit_bind_call, bind_owner_mismatch). A boxed or poly obj, or a nil
     whose slot no wrapper parameter types, still takes no arm here. */
  if (c->scopes[target].class_id < 0) {
    if (!bam_builtin_sym(c, target, NULL) &&
        !nt_pass_flag(c->nt, c->scopes[target].def_node, NT_PF_BAM_ACCESSOR)) return 0;
    /* a boxed receiver's wrapper takes its obj and its arguments in two
       PolyArray holders: the direct call has no shape that fills them --
       `u.bind(obj).call` goes through the Method, whose self slot does */
    if (bam_poly_wrapper(c, target)) return 0;
    Repr ar = repr_of(c, argv[0]);
    if (ar.kind == RK_BOXED || ar.kind == RK_VOBJ) return 0;
    TyKind at = ar.as_ty;
    if (at == TY_NIL || at == TY_POLY || at == TY_UNKNOWN ||
        (at != TY_INT && at != TY_BOOL && at != TY_SYMBOL && at != TY_STRING &&
         !ty_is_object(at) && !needs_root(at))) return 0;
    /* an obj the record cannot prove an instance of the wrapper's owner:
       the direct call has no arm that tests it first (`um.bind(obj).call`,
       which checks it at run time, is the site that does) */
    if (bind_runtime_check_owner(c, target, argv[0], repr_as_ty(c, argv[0]))) return 0;
    emit_bind_call(c, id, target, argv, argc, b);
    return 1;
  }
  return emit_bind_call_program_target(c, id, recv, target, argv, argc, b);
}
static int emit_bind_call_program_one(Compiler *c, int id, int recv, int target, int own, const int *argv, int argc, Buf *b);
/* ...of a target of the program's own class: for a dispatcher of defs a run-time condition chooses, the arm the
   UnboundMethod was captured of, by its address (emit_captured_fn) */
static int emit_bind_call_program_target(Compiler *c, int id, int recv, int target, const int *argv, int argc, Buf *b) {
  /* (read again for its address: a variable's read, which runs nothing) */
  NodeKind rk = nt_kind(c->nt, recv);
  int plain = rk == NK_LocalVariableReadNode || rk == NK_InstanceVariableReadNode || rk == NK_GlobalVariableReadNode;
  int arms[16], preds[16], na = plain && repr_of(c, recv).kind != RK_BOXED ? cond_capture_arms(c, target, arms, preds, 16) : 0;
  Buf one; memset(&one, 0, sizeof one);
  int sv_held = sg_held_enter(c, target);
  int made = emit_bind_call_program_one(c, id, recv, target, target, argv, argc, &one);
  c->sg_held = sv_held;
  if (!made) { free(one.p); return 0; }
  /* (the arms' calls are the target's text with the arm's function in its place, its one call: the operands it
     hoisted run once, ahead of the choice) */
  char dn[256];
  snprintf(dn, sizeof dn, "%s(", mc_method_held(c, target));
  const char *at = one.p ? strstr(one.p, dn) : NULL;
  if (!na || !at || strstr(at + 1, dn)) { buf_puts(b, one.p); free(one.p); return 1; }
  int tf = ++g_tmp;
  buf_printf(b, "({ sp_int _t%d = ((sp_BoundMethod *)(", tf);
  emit_expr(c, recv, b);
  buf_puts(b, "))->fn; ");
  for (int k = 0; k < na; k++) {
    const char *an = mc_method(c, &c->scopes[arms[k]]);
    buf_printf(b, "_t%d == (sp_int)(uintptr_t)&%s ? ", tf, an);
    buf_printf(b, "%.*s%s(%s : ", (int)(at - one.p), one.p, an, at + strlen(dn));
  }
  buf_puts(b, one.p);
  free(one.p);
  buf_puts(b, "; })");
  return 1;
}
/* (target: the method the call runs; own: the UnboundMethod's own, which the lookup on a class value answers) */
static int emit_bind_call_program_one(Compiler *c, int id, int recv, int target, int own, const int *argv, int argc, Buf *b) {
  /* (a target a site class owns, on the class value the call chains on:
     that value runs first and the arm checks obj against it) */
  int rk = cplan_bind_call_rt_owner(c, id);
  if (rk >= 0) {
    emit_bind_call_boxed(c, id, target, rk, NULL, argv, argc, b);
    return 1;
  }
  if (ty_is_object(repr_as_ty(c, argv[0]))) {
    emit_bind_call(c, id, target, argv, argc, b);
    return 1;
  }
  if (repr_of(c, argv[0]).kind == RK_BOXED && nt_kind(c->nt, argv[0]) != NK_SplatNode &&
      class_value_bind_call_target(c, method_recv_node(c, recv), c->scopes[own].class_id,
                                   c->scopes[own].name, NULL) == own) {
    emit_bind_call_boxed(c, id, target, -1, NULL, argv, argc, b);
    return 1;
  }
  return 0;
}

void codegen_call_bind_caches_free(void) {
  for (int i = 0; i < g_dt_cap; i++) free(g_dt_name[i]);
  free(g_dt_name);
  free(g_dt_min);
  free(g_dt_max);
  g_dt_name = NULL;
  g_dt_min = g_dt_max = NULL;
  g_dt_cap = 0;
  for (int i = 0; i < g_ndt_cls; i++) free(g_dt_cls[i].name);
  free(g_dt_cls);
  g_dt_cls = NULL;
  g_ndt_cls = g_dt_cls_cap = 0;
  g_staged_block.id = -1;
  g_staged_block.blk = NULL;
}
