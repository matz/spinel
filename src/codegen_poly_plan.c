/* codegen_poly_plan.c -- the poly dispatch's arm families, moved out of
   emit_poly_method_dispatch (codegen_call.c), and the --plan-check shadow
   that holds the arms it writes against the resolver's (cplan_poly,
   call_plan.c; #7100 Phase C). */

#include "codegen_internal.h"
#include "codegen_poly.h"
#include "call_plan.h"
#include "codegen_call_arms.h"

/* Table-driven method-name dispatch for poly dispatch helpers. Each entry
   maps a Ruby method name to a small op tag plus an optional runtime helper
   name and flag byte. */
typedef struct {
  const char *method;
  uint8_t op;
  const char *fn;
  uint8_t flag;
} PolyNameArm;

static const PolyNameArm *poly_name_arm_find(const PolyNameArm *tbl, size_t n, const char *s) {
  for (size_t i = 0; i < n; i++)
    if (sp_streq(s, tbl[i].method)) return &tbl[i];
  return NULL;
}

static int poly_name_in(const char *const *tbl, size_t n, const char *s) {
  for (size_t i = 0; i < n; i++)
    if (sp_streq(s, tbl[i])) return 1;
  return 0;
}

#define POLY_NAME_FIND(tbl, s) poly_name_arm_find((tbl), sizeof(tbl) / sizeof((tbl)[0]), (s))
#define POLY_NAME_IN(tbl, s)   poly_name_in((tbl), sizeof(tbl) / sizeof((tbl)[0]), (s))

/* The class an arm's receiver is cast to where it calls proc form `pf`:
   the clone's own where it is an ancestor's (a subclass's version entry,
   which has no clone, runs its ancestor's: comp_scope_pf_clone), else
   defcls */
static int poly_arm_clone_class(Compiler *c, int defcls, int pf) {
  int pc = pf >= 0 ? c->scopes[pf].class_id : -1;
  return pc >= 0 && defcls >= 0 && pc != defcls && is_descendant(c, defcls, pc) ? pc : defcls;
}

/* Format the receiver expression for a poly user-class arm calling method `mi`
   defined on `defcls` with boxed receiver temp `_t<tv>`:
   - `call_self` is passed as the first C argument to the callee.
   - `default_self` (when non-NULL) is parenthesized for default-parameter ivar
     reads, and `*deref_out` receives "." (by-value struct), "->" (pointer
     struct), or NULL (non-struct, keeping the caller's deref). */
static void poly_arm_format_self(Compiler *c, int defcls, int mi, int tv,
                                 char *call_self, size_t call_sz,
                                 char *default_self, size_t def_sz,
                                 const char **deref_out) {
  const char *dcn = c->classes[defcls].c_name;
  const char *deref = NULL;
  switch (repr_self_kind_for(c, defcls, mi)) {
    case SA_SELF_INT:       snprintf(call_self, call_sz, "_t%d.v.i", tv); break;
    case SA_SELF_BOXED:     snprintf(call_self, call_sz, "_t%d", tv); break;
    case SA_SELF_FLOAT:     snprintf(call_self, call_sz, "_t%d.v.f", tv); break;
    case SA_SELF_STRBUF:    snprintf(call_self, call_sz, "sp_poly_as_strbuf(_t%d)", tv); break;
    case SA_SELF_STR_BYTES: snprintf(call_self, call_sz, "sp_rbval_string_bytes(_t%d)", tv); break;
    case SA_SELF_SYM:       snprintf(call_self, call_sz, "(sp_sym)_t%d.v.i", tv); break;
    case SA_SELF_NIL:       snprintf(call_self, call_sz, "0"); break;
    case SA_SELF_BOOL:      snprintf(call_self, call_sz, "(int)_t%d.v.b", tv); break;
    case SA_SELF_RANGE:     snprintf(call_self, call_sz, "*(sp_Range *)_t%d.v.p", tv); break;
    case SA_SELF_TIME:      snprintf(call_self, call_sz, "(sp_Time *)_t%d.v.p", tv); break;
    case SA_SELF_REGEX:     snprintf(call_self, call_sz, "(mrb_regexp_pattern *)_t%d.v.p", tv); break;
    case SA_SELF_THREAD:
      snprintf(call_self, call_sz, "((sp_thread *)_t%d.v.p)", tv);
      deref = "->";
      break;
    case SA_SELF_IO:
      snprintf(call_self, call_sz, "((sp_File *)_t%d.v.p)", tv);
      deref = "->";
      break;
    case SA_SELF_EXC:
      snprintf(call_self, call_sz, "((sp_Exception *)_t%d.v.p)", tv);
      deref = "->";
      break;
    case SA_SELF_RANDOM:
      snprintf(call_self, call_sz, "((sp_Random *)_t%d.v.p)", tv);
      deref = "->";
      break;
    case SA_SELF_FIBER:
      snprintf(call_self, call_sz, "((sp_Fiber *)_t%d.v.p)", tv);
      deref = "->";
      break;
    case SA_SELF_VOBJ:
      snprintf(call_self, call_sz, "*(sp_%s *)_t%d.v.p", dcn, tv);
      deref = ".";
      break;
    default:
      snprintf(call_self, call_sz, "((sp_%s *)_t%d.v.p)", dcn, tv);
      deref = "->";
      break;
  }
  if (default_self) {
    if (deref && deref[0] == '.')
      snprintf(default_self, def_sz, "(%s)", call_self);
    else
      snprintf(default_self, def_sz, "%s", call_self);
  }
  if (deref_out) *deref_out = deref;
}

/* Append the trailing block argument for a poly user-class arm call. */
static void emit_poly_arm_block_arg(Compiler *c, int id, const Scope *cs, int mi, int blk_tmp, Buf *cb) {
  Scope *method = &c->scopes[mi];
  /* self is always the first argument here, so a zero-param method still needs
     the separator the helper only adds after a real parameter list. */
  if (cs->nparams == 0 && method->blk_param && method->blk_param[0] && !method->yields)
    buf_puts(cb, ", ");
  if (scope_needs_proc_form(c, mi)) {
    /* the proc form always takes the block, and its scope still reads as
       yielding, so the helper declines it (#3399) */
    if (blk_tmp >= 0) buf_printf(cb, ", _t%d", blk_tmp);
    else buf_puts(cb, ", NULL");
  }
  else emit_cmethod_block_arg(c, id, method, blk_tmp, cb);
}

/* ---- --plan-check: the arms one emitted switch wrote ----
   A frame per switch being written; a nested dispatch (an argument's
   default) opens its own. A probe that longjmps out of a frame leaves it
   behind, and the enclosing pa_end drops it with its own. */
typedef struct { int id; TyKind box_ty; unsigned flags; int n, cap; PolyArm *arm; } PaFrame;
static PaFrame *g_pa;
static int g_pa_n, g_pa_cap;
static long g_pa_compared, g_pa_arms, g_pa_conflict, g_pa_missing, g_pa_extra;
static long g_pa_trial_kept, g_pa_trial_dropped;

/* (codegen_internal.h) the kinds sp_poly_enum_proc walks, and a Float Range,
   which it answers with the TypeError a walk of one raises (without it the
   Range fell to the user-class switch's NoMethodError) */
void emit_penum_kind_test(Compiler *c, int id, const char *name, Buf *b, int tv) {
  buf_printf(b, "_t%d.tag == SP_TAG_OBJ && (sp_poly_is_array_kind(_t%d.cls_id) || sp_poly_is_hash_kind(_t%d.cls_id) || "
                "_t%d.cls_id == SP_BUILTIN_RANGE || _t%d.cls_id == SP_BUILTIN_STR_RANGE || _t%d.cls_id == SP_BUILTIN_ENUMERATOR || "
                "_t%d.cls_id == SP_BUILTIN_FLOAT_RANGE || _t%d.cls_id == SP_BUILTIN_OBJ_RANGE",
             tv, tv, tv, tv, tv, tv, tv, tv);
  /* an IO walks its lines for Enumerable's names, unless the program's
     reopening of IO or File has the method; it has no index */
  if ((!name || !sp_streq(name, "index")) && an_builtin_reopen_owner(c, id, CORE_IO, name) < 0 &&
      an_builtin_reopen_owner(c, id, CORE_FILE, name) < 0)
    buf_printf(b, " || sp_poly_io_lines_p(_t%d)", tv);
  buf_puts(b, ")");
}
/* (codegen_internal.h) an Array (or Hash) subclass instance is boxed as its
   Array (or Hash): one whose class answers `name` itself keys the dispatch
   to its own arm (emit_poly_dispatch_key_top), so the builtin arm, a block
   walk over the container included, leaves it alone */
void emit_arysub_own_name_exclusions(Compiler *c, int id, const char *name, Buf *b, int tv) {
  if (!name || !program_has_arysub(c)) return;
  for (int k = 0; k < c->nclasses; k++)
    if (comp_ary_root(c, k) >= 0 && !comp_arysub_name_is_array(c, id, k, name))
      buf_printf(b, " && sp_bsub_cls_of(_t%d) != %d", tv, k);
}

int pa_begin(int id) {
  if (g_pa_n == g_pa_cap) {
    int ncap = g_pa_cap ? g_pa_cap * 2 : 8;
    g_pa = sp_xrealloc(g_pa, (size_t)ncap * sizeof *g_pa);
    memset(g_pa + g_pa_cap, 0, (size_t)(ncap - g_pa_cap) * sizeof *g_pa);
    g_pa_cap = ncap;
  }
  PaFrame *f = &g_pa[g_pa_n];
  f->id = id; f->n = 0; f->flags = 0; f->box_ty = TY_UNKNOWN;
  return g_pa_n++;
}

static int pa_current(void) { return g_pa_n - 1; }

void pa_resume(int frame) {
  if (frame >= 0 && frame < g_pa_n) g_pa_n = frame + 1;
}

void pa_drop(int frame) {
  if (frame >= 0 && frame < g_pa_n) g_pa_n = frame;
}

void pa_flags(unsigned flags) {
  if (g_pa_n > 0) g_pa[g_pa_n - 1].flags = flags | PPF_SEEN;
}

/* The last text box is the arm result. Record its actual representation,
   including boxes made by a shared-return helper before pa_observe. */
void pa_box_text(TyKind ty) {
  if (g_pa_n > 0) g_pa[g_pa_n - 1].box_ty = ty;
}

void pa_observe(int kind, int key, int mi, TyKind vty, int conv) {
  if (g_pa_n <= 0) return;
  PaFrame *f = &g_pa[g_pa_n - 1];
  SP_VEC_ENSURE(f->arm, f->cap, f->n + 1, 8);
  f->box_ty = TY_UNKNOWN;
  PolyArm *a = &f->arm[f->n++];
  a->kind = (unsigned char)kind; a->key = (short)key; a->mi = mi;
  a->vty = (unsigned char)vty; a->conv = (unsigned char)conv; a->def = -1;
}

void pa_observe_at(int id, int kind, int key, int mi, TyKind vty, int conv) {
  if (g_pa_n > 0 && g_pa[g_pa_n - 1].id == id) pa_observe(kind, key, mi, vty, conv);
}

static const char *pa_kind_name(int k) {
  static const char *const nm[] = { "user", "proc-form", "reader", "native", "arity", "visibility", "synth-enum",
                                    "struct-set", "builtin", "trial", "no-send" };
  return k >= 0 && k < (int)(sizeof nm / sizeof nm[0]) ? nm[k] : "?";
}

static void pa_arm_text(Compiler *c, const PolyArm *a, char *out, size_t n) {
  static const char *const fam[] = { "len", "empty", "class-named", "class-reflect", "ostruct", "to_a",
                                     "io-rewind", "io-puts", "io-zero", "reduce", "int-chr", "str-transform",
                                     "split", "enum-proc", "synchronize", "callable", "class-members",
                                     "len-cases", "clear", "empty-cases", "compare_by_identity?",
                                     "default exc-gated", "default enum-each", "default to_s", "default case-conv", "default numeric",
                                     "default digits", "default array-transform", "default predicate",
                                     "default to_i/to_f", "default any?/none?", "default to_h", "default display",
                                     "default hash",
                                     "each_index", "join", "alive?", "kill", "status", "queue", "io-read",
                                     "io-flush", "io-close", "enum-to_a", "condvar", "thread-reader",
                                     "cover?", "try_convert", "gcdlcm", "unpack1", "include?", "str-delete",
                                     "str-partition", "str-setop", "store", "str-encode", "str-split",
                                     "int-bitref", "str-aset", "index-cases", "io-read_nonblock", "io-readpartial", "io-readpartial(buf)",
                                     "io-setsockopt", "io-write",
                                     "io-syswrite", "io-print", "io-putc", "io-printf", "io-seek/read", "unshift", "push",
                                     "pack", "join(sep)", "include?-cases", "array-index", "intersect?",
                                     "strftime", "aref-str", "aref-sym", "aref-poly", "predicate(arg)",
                                     "default generic", "default replace", "default round(n)",
                                     "default numeric(n)", "default str-index", "default find_index",
                                     "default upto/downto",
                                     "default first/last(n)", "default delete/dig/values_at",
                                     "default merge", "default aref2", "default aref/fetch",
                                     "block map!", "subclass re-entry", "array re-entry",
                                     "array re-entry (receiver)", "face str-bang", "io-timeout", "queue max=",
                                     "enum-inline" };
  /* (one label per family, in the enum's order: a family added without one shifted every label after it) */
  _Static_assert(sizeof fam / sizeof fam[0] == PB_NFAMILIES, "pa_arm_text's fam[] and the PB_ families differ");
  char kb[48];
  if (a->key >= 0 && a->key < c->nclasses) snprintf(kb, sizeof kb, "%s", c->classes[a->key].name);
  else if (a->key == PA_KEY_DEFAULT) snprintf(kb, sizeof kb, "default");
  else if (a->key >= PA_KEY_FACE && a->key < PA_KEY_TRIAL) {
    static const char *const fk[] = { "String", "Array", "Enumerable", "Hash", "Integer", "Float" };
    int f = a->key - PA_KEY_FACE;
    snprintf(kb, sizeof kb, "face %s", f < (int)(sizeof fk / sizeof fk[0]) ? fk[f] : "?");
  }
  else if (a->key >= PA_KEY_TRIAL && a->key < PA_KEY_DEFAULT) {
    static const char *const tn[] = { "string-prearm", "container-read", "array-fallback", "default0",
                                      "generic-tail", "default-n", "block-default" };
    int t = a->key - PA_KEY_TRIAL;
    snprintf(kb, sizeof kb, "%s", t < (int)(sizeof tn / sizeof tn[0]) ? tn[t] : "?");
  }
  else if (a->key >= PA_KEY_CLASS_VALUE && a->key < PA_KEY_BUILTIN && a->key - PA_KEY_CLASS_VALUE < c->nclasses)
    snprintf(kb, sizeof kb, "%s (class value)", c->classes[a->key - PA_KEY_CLASS_VALUE].name);
  else if (a->key >= PA_KEY_BUILTIN && a->key - PA_KEY_BUILTIN < (int)(sizeof fam / sizeof fam[0]))
    snprintf(kb, sizeof kb, "%s", fam[a->key - PA_KEY_BUILTIN]);
  else snprintf(kb, sizeof kb, "key %d", a->key);
  snprintf(out, n, "%s %s mi %d vty %d conv %d", kb, pa_kind_name(a->kind), a->mi, a->vty, a->conv);
}

static int pa_key_cmp(const void *x, const void *y) {
  return ((const PolyArm *)x)->key - ((const PolyArm *)y)->key;
}

void pa_end(Compiler *c, int frame, PolyPlan p) {
  if (frame < 0 || frame >= g_pa_n) return;
  PaFrame *f = &g_pa[frame];
  const char *nm = nt_str(c->nt, f->id, "name");
  char pt[400], ct[400];
  g_pa_compared++;
  g_pa_arms += f->n;
  if ((f->flags & PPF_SEEN) && (f->flags & ~PPF_SEEN) != (p.flags & ~PPF_SEEN)) {
    fprintf(stderr, "plan-check: poly-conflict: node %d %s: flags: plan %#x, codegen %#x\n", f->id,
            nm ? nm : "?", p.flags & ~PPF_SEEN, f->flags & ~PPF_SEEN);
    g_pa_conflict++;
  }
  /* both lists by key: the switch writes its tag pre-arms and builtin cases
     around the class arms */
  PolyArm *pl = p.n ? sp_xmalloc((size_t)p.n * sizeof *pl) : NULL;
  if (p.n) memcpy(pl, p.arm, (size_t)p.n * sizeof *pl);
  qsort(pl, (size_t)p.n, sizeof *pl, pa_key_cmp);
  qsort(f->arm, (size_t)f->n, sizeof *f->arm, pa_key_cmp);
  int i = 0, j = 0;
  while (i < p.n || j < f->n) {
    const PolyArm *pa = i < p.n ? &pl[i] : NULL, *ca = j < f->n ? &f->arm[j] : NULL;
    if (pa && (!ca || pa->key < ca->key)) {
      pa_arm_text(c, pa, pt, sizeof pt);
      fprintf(stderr, "plan-check: poly-missing: node %d %s: plan %s\n", f->id, nm ? nm : "?", pt);
      g_pa_missing++; i++;
    }
    else if (ca && (!pa || ca->key < pa->key)) {
      pa_arm_text(c, ca, ct, sizeof ct);
      fprintf(stderr, "plan-check: poly-extra: node %d %s: codegen %s\n", f->id, nm ? nm : "?", ct);
      g_pa_extra++; j++;
    }
    else if (pa->kind == PA_TRIAL && ca->kind == PA_TRIAL) {
      /* offered by both: what it answered is the emission's to know */
      if (ca->conv) g_pa_trial_kept++; else g_pa_trial_dropped++;
      i++; j++;
    }
    else {
      int conv = ca->conv == PC_BOX_HANDLE ? PC_BOX : ca->conv;
      if (pa->kind != ca->kind || pa->mi != ca->mi || pa->vty != ca->vty || pa->conv != conv) {
        pa_arm_text(c, pa, pt, sizeof pt); pa_arm_text(c, ca, ct, sizeof ct);
        fprintf(stderr, "plan-check: poly-conflict: node %d %s: plan %s, codegen %s\n", f->id,
                nm ? nm : "?", pt, ct);
        g_pa_conflict++;
      }
      i++; j++;
    }
  }
  free(pl);
  g_pa_n = frame;
}

void pa_report(void) {
  fprintf(stderr, "plan-check: poly-arms: %ld switches, %ld arms, %ld conflicts, %ld missing, %ld extra,"
          " %ld trials kept, %ld dropped\n",
          g_pa_compared, g_pa_arms, g_pa_conflict, g_pa_missing, g_pa_extra, g_pa_trial_kept,
          g_pa_trial_dropped);
}

/* Does a default after the first run something (`def z(a = @n, b = (@n
   += 1))`)? Made in the argument list, its effect could land ahead of an
   earlier default's read; bound in order (ctor_arm_arg), a reads 1 first. */
static int later_default_runs(Compiler *c, Scope *ds) {
  for (int ai = 1; ds->pdefault && ai < ds->nparams; ai++)
    if (ds->pdefault[ai] >= 0 && subtree_has_side_effect(c, ds->pdefault[ai])) return 1;
  return 0;
}

/* The defaults of a zero-argument call's parameters, `, d0, d1...` into cb.
   Each is made in the C argument list, so a new object one makes (an empty
   rest's Array, an empty **kwrest's Hash) was freed by a later default's
   allocation: such a default, with a later one that allocates, is made into
   a rooted temp in `pre`, ahead of the call, and the call reads the temp.
   So is every one when the callee makes a captured local's cell as it
   enters, which it does before it roots the parameters (emit_rest_held). */
static void emit_zero_arg_defaults(Compiler *c, Scope *ds, int has_self, Buf *cb, Buf *pre) {
  int later = 0, cells = 0;
  for (int ai = 0; ai < ds->nparams; ai++) later += poly_arm_default_allocates(c, ds, ai);
  for (int i = 0; i < ds->nlocals && !cells; i++) cells = ds->locals[i].is_cell;
  if (cells) later++;
  for (int ai = 0; ai < ds->nparams; ai++) {
    int allocates = poly_arm_default_allocates(c, ds, ai);
    later -= allocates;
    const char *pnm = ds->pnames ? ds->pnames[ai] : NULL;
    LocalVar *pv = pnm ? scope_local(ds, pnm) : NULL;
    TyKind pt = pv && pv->type != TY_UNKNOWN ? pv->type : TY_POLY;
    if (has_self || ai > 0) buf_puts(cb, ", ");
    if (!allocates || !later || !needs_root(pt)) {
      emit_arg_or_default(c, ds, ai, -1, cb);
      continue;
    }
    Buf d; memset(&d, 0, sizeof d);
    emit_arg_or_default(c, ds, ai, -1, &d);
    int t = ++g_tmp;
    emit_poly_arm_binding_type(c, pv, pre);
    buf_printf(pre, " _t%d = %s; ", t, d.p ? d.p : "");
    if (ty_gc_rootable(c, pt)) {
      emit_gc_root_tmp_h(c, pt, 1, t, pre);
      buf_puts(pre, " ");
    }
    buf_printf(cb, "_t%d", t);
    free(d.p);
  }
}

/* One user-class arm of a zero-argument poly dispatch, as the plan (or the
   decision above) gives it: `case k:` writing the result temp _t<tr> from
   receiver _t<tv>, the arm's value fitted to the call's type ret. */
/* The zero-argument dispatch's result slot holds its nil beside the value
   (an sp_oint / sp_ofloat, declared so by the dispatcher) where the call's
   consumer wants that form: an arm's plain value is wrapped as never nil,
   a boxed one unboxed with its nil, an oint one assigned as it is. */
static int plan_slot_oint(Compiler *c, int id, TyKind ret) { return is_scalar_ret(ret) && oint_kind(ret) && repr_opt_producer(c, id); }
static void plan_put_plain(int so, TyKind ret, const char *text, Buf *b) { if (so) buf_printf(b, "%s(%s)", oint_of(ret), text); else buf_puts(b, text); }
/* ...an arm's value of kind `from`: an object of a class below the slot's
   goes through the coercion, which spells the cast C needs */
static void plan_put_value(Compiler *c, int so, TyKind ret, TyKind from, const char *text, Buf *b) {
  if (!so && slot_takes_subclass(c, ret, from)) emit_coerce_text(c, -1, from, ret, CO_HOLD, text, "a dispatch arm's value", b);
  else plan_put_plain(so, ret, text, b);
}
/* A setsockopt level, option name or value in temp t of type ty: an Integer as
   given, another type boxed through conv (sp_sock_level_arg(,
   sp_sock_optname_arg(level, or sp_sock_optval( ) */
static void plan_sockopt_name(Compiler *c, TyKind ty, int h, int t, const char *conv, Buf *b) {
  char tn[24];
  snprintf(tn, sizeof tn, "_t%d", t);
  if (ty == TY_INT) { buf_printf(b, "(sp_int)%s", tn); return; }
  buf_puts(b, conv);
  if (ty == TY_POLY) buf_puts(b, tn); else emit_boxed_repr(c, repr_rendered(c, ty, h), tn, b);
  buf_puts(b, ")");
}
static void plan_put_boxed(Compiler *c, int so, TyKind slotty, const char *text, Buf *b) { if (so) buf_printf(b, "%s(%s)", oint_unbox(slotty), text); else emit_unbox_text(c, slotty, text, b); }
/* A boxed value into call id's result slot: as it is into a poly slot,
   unboxed with its nil into an oint one (plan_slot_oint) */
static void plan_put_result(Compiler *c, int id, TyKind ret, const char *text, Buf *b) {
  if (ret == TY_POLY) buf_puts(b, text);
  else plan_put_boxed(c, plan_slot_oint(c, id, ret), ret, text, b);
}

/* An arm whose method answers an instance of a String subclass (a
   SafeBuffer's `def to_s; self; end`) into a String slot: the slot takes the
   instance's bytes, as a String slot reads such an instance anywhere else
   (emit_obj_conv), or the instance itself as the handle, since its struct
   begins with its String. The call's type is the String the other arms
   answer, and the raw struct pointer did not build. 0 when the pair is not
   that one. */
static int plan_put_strsub(Compiler *c, TyKind ret, TyKind mret, const char *call, Buf *b) {
  if (!ty_is_object(mret) || !comp_ary_is_str(c, ty_object_class(mret))) return 0;
  if (ret == TY_STRING) buf_printf(b, "sp_strbuf_read((sp_String *)(%s))", call);
  else return 0;
  return 1;
}

/* so: the call's result slot is an oint (plan_slot_oint), one slot for
   every arm */
/* Class k's struct text after its name, through the line of field
   iv_<f>, or NULL when the struct has no such field: two classes whose
   texts are equal lay out every field up to that one at the same offset.
   Kept per class and field: the structs are final once codegen runs, and a
   reader dispatch asks for each class of each site. */
static char **slp_key, **slp_val; static int slp_cap, slp_n, slp_nclasses = -1;
static const Compiler *slp_c;
static const char *struct_layout_prefix(Compiler *c, int k, const char *f) {
  if (slp_c != c || slp_nclasses != c->nclasses) {
    for (int i = 0; i < slp_cap; i++) { free(slp_key ? slp_key[i] : NULL); free(slp_val ? slp_val[i] : NULL); }
    free(slp_key); free(slp_val); slp_key = slp_val = NULL; slp_cap = slp_n = 0;
    slp_c = c; slp_nclasses = c->nclasses;
  }
  if (slp_n * 2 >= slp_cap) {
    int ocap = slp_cap; char **ok = slp_key, **ov = slp_val;
    slp_cap = ocap ? ocap * 2 : 64;
    slp_key = sp_xcalloc((size_t)slp_cap, sizeof *slp_key);
    slp_val = sp_xcalloc((size_t)slp_cap, sizeof *slp_val);
    for (int i = 0; i < ocap; i++) {
      if (!ok[i]) continue;
      unsigned j = sp_strhash(ok[i]) & (unsigned)(slp_cap - 1);
      while (slp_key[j]) j = (j + 1) & (unsigned)(slp_cap - 1);
      slp_key[j] = ok[i]; slp_val[j] = ov[i];
    }
    free(ok); free(ov);
  }
  char key[300];
  snprintf(key, sizeof key, "%d %s", k, f);
  unsigned j = sp_strhash(key) & (unsigned)(slp_cap - 1);
  while (slp_key[j]) {
    if (sp_streq(slp_key[j], key)) return slp_val[j];
    j = (j + 1) & (unsigned)(slp_cap - 1);
  }
  Buf sb; memset(&sb, 0, sizeof sb);
  emit_class_struct(c, &c->classes[k], &sb);
  char line[300];
  snprintf(line, sizeof line, " iv_%s;\n", f);
  const char *body = sb.p ? strchr(sb.p, '\n') : NULL, *at = body ? strstr(body, line) : NULL;
  char *v = at ? strndup(body, (size_t)(at + strlen(line) - body)) : NULL;
  free(sb.p);
  slp_key[j] = sp_xstrdup(key); slp_val[j] = v; slp_n++;
  return v;
}
/* The class whose struct a reader arm reads ivar @rn of class `def`
   through: the topmost ancestor that holds the ivar at the same index, of
   the same type and nil bit, with the struct laid out the same up to it
   (struct_layout_prefix). A hierarchy of subclasses inheriting one
   attr_reader then reads it through the same struct, and its arms are one
   (#10549). `def` itself when no ancestor qualifies. */
static int reader_layout_class(Compiler *c, int def, const char *rn) {
  if (def < 0 || def >= c->nclasses || !rn) return def;
  SP_NAME(ivnn); const char *ivn = sp_namef(&ivnn, "@%s", rn);
  SP_NAME(fn); const char *f = sp_namef(&fn, "%s", iv_c(rn));
  ClassInfo *dc = &c->classes[def];
  HolderRef dh;
  int ivx = holder_ivar_named(c, def, ivn, IVS_INST | IVS_CLASS, &dh) ? dh.idx : -1;
  const char *mine = ivx >= 0 && !dc->is_native_class ? struct_layout_prefix(c, def, f) : NULL;
  if (!mine) return def;
  char mbit[400] = "";
  int mnil = dh.r.kind == RK_OPT;
  if (mnil) ivar_nilbit_test(c, def, ivx, "o->", mbit, sizeof mbit);
  int best = def;
  for (int p = dc->parent, g = 0; p >= 0 && p < c->nclasses && g < 256; p = c->classes[p].parent, g++) {
    ClassInfo *pc = &c->classes[p];
    HolderRef ph;
    if (pc->is_native_class || !holder_ivar_named(c, p, ivn, IVS_INST | IVS_CLASS, &ph) || ph.idx != ivx ||
        ph.r.as_ty != dh.r.as_ty || (ph.r.kind == RK_OPT) != mnil) break;
    if (mnil) {
      char pbit[400]; ivar_nilbit_test(c, p, ivx, "o->", pbit, sizeof pbit);
      if (!sp_streq(pbit, mbit)) break;
    }
    const char *theirs = struct_layout_prefix(c, p, f);
    if (!theirs || !sp_streq(theirs, mine)) break;
    best = p;
  }
  return best;
}

/* A reader's arm (PA_READER): the ivar of the class that holds the attr,
   read through the struct of the topmost ancestor that lays the field out
   the same way (reader_layout_class), so the arms of the subclasses that
   inherit it are one text and share one case (arm_texts_flush). pre, when
   given, runs ahead of the read (the check that spread arguments came
   empty). */
static void emit_poly_reader_arm(Compiler *c, const char *name, TyKind ret, int tv, int tr, int so,
                                 const PolyArm *a, const char *pre, Buf *b) {
  int k = a->key;
  const char *rn3 = comp_resolve_alias(c, k, name);
  int rdcls = reader_layout_class(c, a->def, rn3);
  char fld[600];
  snprintf(fld, sizeof fld, "((sp_%s *)_t%d.v.p)->iv_%s", c->classes[rdcls].c_name, tv, iv_c(rn3));
  HolderRef h;
  int ivx = holder_ivar_attr(c, rdcls, rn3, &h) ? h.idx : -1;
  TyKind ivt = ivx >= 0 ? h.r.as_ty : TY_INT;
  buf_printf(b, " case %d: %s_t%d = ", k, pre ? pre : "", tr);
  int pconv = PC_SAME;
  /* an Integer / Float ivar with a nil bit boxes as nil where its bit is
     set (#3288); a plain one boxes its value */
  if (ret == TY_POLY && oint_kind(ivt) && h.r.kind == RK_OPT) {
    char objp[200]; snprintf(objp, sizeof objp, "((sp_%s *)_t%d.v.p)->", c->classes[rdcls].c_name, tv);
    char bit[400]; ivar_nilbit_test(c, rdcls, ivx, objp, bit, sizeof bit);
    buf_printf(b, "(%s ? sp_box_nil() : %s(%s))", bit, ivt == TY_INT ? "sp_box_int" : "sp_box_float", fld);
    pconv = PC_BOX_OR_NIL;
  }
  /* an oint slot takes the field with its bit: nil where the bit is set */
  else if (so && oint_kind(ivt) && h.r.kind == RK_OPT) {
    char objp[200]; snprintf(objp, sizeof objp, "((sp_%s *)_t%d.v.p)->", c->classes[rdcls].c_name, tv);
    char bit[400]; ivar_nilbit_test(c, rdcls, ivx, objp, bit, sizeof bit);
    buf_printf(b, "(%s ? %s : %s(%s))", bit, oint_nil(ret), oint_of(ret), fld);
    pconv = PC_BOX_OR_NIL;
  }
  else if (ret == TY_POLY && ivt != TY_POLY) { emit_boxed_repr(c, h.r, fld, b); pconv = PC_BOX; }
  /* The slot is scalar (e.g. a length dispatch fixed to sp_int) but
     this class's ivar widened to poly: coerce down. */
  else if (ret != TY_POLY && ivt == TY_POLY) {
    plan_put_boxed(c, so, is_scalar_ret(ret) ? ret : TY_INT, fld, b);
    pconv = PC_UNBOX;
  }
  /* shared-mutable ivar read into a plain string slot: the safe
     copy, not the raw handle pointer (#3227) */
  else if (ivt == TY_STRING && ret == TY_STRING) {
    /* (always published. A consumer that picks the
       handle up clears the channel before the call, so a publication no one
       picks up is harmless; asked here, repr_call_returns_handle reads the
       call under the pickup's own view, which has dropped the box mark, and
       answered no, so the pickup wrapped the bytes in a new handle and the
       field's String lost its identity: `{ host: req.host }` held a copy) */
    str_read_handle(b, fld);
    pconv = PC_COPY;
  }
  else plan_put_value(c, so, ret, ivt, fld, b);
  buf_puts(b, "; break;");
  if (g_plan_check) pa_observe(PA_READER, k, -1, ivt, pconv);
}

/* Store the selected method's result in the poly dispatch temp. A proc
   form has its own return representation (#3399). Fixed numeric slots
   (e.g. a length dispatch) convert a boxed or Bignum answer. */
static PolyConv plan_put_method_value(Compiler *c, const Scope *callee, const char *call,
                                      TyKind ret, int so, int how, Buf *b) {
  Repr from = repr_of_ret(c, callee);
  TyKind slot = is_scalar_ret(ret) ? ret : TY_INT;
  if (ret == TY_POLY && from.as_ty != TY_POLY) {
    emit_boxed_ret_call(c, callee, call, b);
    return PC_BOX;
  }
  if (ret != TY_POLY && from.as_ty == TY_POLY) {
    if (how == CO_CONVERT && !so) emit_unbox_poly_ret(c, slot, call, b);
    else plan_put_boxed(c, so, slot, call, b);
    return PC_UNBOX;
  }
  if (ret == TY_STRING && from.handle) {
    str_read_handle(b, call);
    return PC_COPY;
  }
  if (how == CO_CONVERT && from.as_ty == TY_BIGINT && ty_is_int_or_float(slot)) {
    if (so) buf_printf(b, "%s(", oint_of(slot));
    buf_printf(b, "%s(%s)", slot == TY_INT ? "sp_bigint_to_int" : "sp_bigint_to_double", call);
    if (so) buf_puts(b, ")");
    return PC_NUM;
  }
  if (from.kind == RK_OPT) {
    if (so) buf_puts(b, call);
    else buf_printf(b, "%s(%s)", oint_arg(from.as_ty), call);
  }
  else if (!plan_put_strsub(c, ret, from.as_ty, call, b))
    plan_put_value(c, so, ret, from.as_ty, call, b);
  return PC_SAME;
}

static void emit_poly_user_arm0(Compiler *c, int id, const char *name, TyKind ret, int tv, int tr,
                                int blk_tmp0, int so, const PolyArm *a, Buf *b) {
  int k = a->key, mi = a->mi;
  if (a->kind == PA_NATIVE || (a->kind == PA_ARITY && mi < 0)) {
    int nk = comp_native_binding_class(c, k, name);
    int nmi = comp_native_method_find(c, nk >= 0 ? nk : k, name, 0, 0);
    if (a->kind == PA_NATIVE) {
      NativeMethod *nmet = &c->native_methods[nmi];
      char nbuf[300], cbuf[240];
      const char *rest0 = nmet->rest ? ", 0, NULL" : "";
      const NativeMethod *kept = repr_native_arm_handle(c, id, k);
      if (kept)
        snprintf(cbuf, sizeof cbuf, "%s((%s *)_t%d.v.p)", kept->share_csym, c->classes[nmet->class_id].c_struct, tv);
      else
        snprintf(cbuf, sizeof cbuf, "%s((%s *)_t%d.v.p%s)", nmet->csym, c->classes[nmet->class_id].c_struct, tv, rest0);
      if (!kept && sp_streq(nmet->ret, "string?"))
        snprintf(nbuf, sizeof nbuf, "sp_box_str_new(%s)", cbuf);
      else
        snprintf(nbuf, sizeof nbuf, "%s", cbuf);
      TyKind mret = kept ? TY_STRING : comp_native_ret_ty(c, nmi, k);
      buf_printf(b, " case %d: ", k);
      int pconv = PC_SAME;
      if (mret == TY_NIL) { buf_puts(b, nbuf); pconv = PC_VOID; }
      else {
        buf_printf(b, "_t%d = ", tr);
        if (ret == TY_POLY && mret != TY_POLY) { emit_boxed_repr(c, repr_rendered(c, mret, kept != NULL), nbuf, b); pconv = PC_BOX; }
        else if (ret != TY_POLY && mret == TY_POLY) {
          if (so) buf_printf(b, "%s(%s)", oint_unbox(ret), nbuf);
          else emit_unbox_poly_ret(c, is_scalar_ret(ret) ? ret : TY_INT, nbuf, b);
          pconv = PC_UNBOX;
        }
        else if (ret == TY_STRING && kept) buf_printf(b, "sp_strbuf_read(%s)", nbuf);
        else plan_put_plain(so, ret, nbuf, b);
      }
      buf_puts(b, "; break;");
      if (g_plan_check) pa_observe(PA_NATIVE, k, -1, mret, pconv);
      return;
    }
    char am[128];
    arity_message(am, sizeof am, 0, c->native_methods[nmi].nargs, c->native_methods[nmi].nargs, NULL);
    buf_printf(b, " case %d: sp_raise_cls(\"ArgumentError\", \"%s\"); break;", k, am);
    if (g_plan_check) pa_observe(PA_ARITY, k, -1, TY_UNKNOWN, PC_VOID);
    return;
  }
  if (a->kind == PA_SYNTH_ENUM) {
    if (sp_streq(name, "each_with_index"))
      buf_printf(b, " case %d: _t%d = sp_box_obj(sp_Enumerator_new_ewi(sp_obj_struct_values_fn(_t%d), 0), "
                    "SP_BUILTIN_ENUMERATOR); break;", k, tr, tv);
    else
    buf_printf(b, " case %d: _t%d = sp_box_obj(sp_Enumerator_new_from(%s(_t%d)), "
                  "SP_BUILTIN_ENUMERATOR); break;",
               k, tr, is_each_name(name) ? "sp_obj_struct_values_fn" : "sp_obj_to_h_fn", tv);
    if (g_plan_check) pa_observe(PA_SYNTH_ENUM, k, mi, TY_ENUMERATOR, PC_SAME);
    return;
  }
  if (a->kind == PA_ARITY) {
    char zexp[600];
    poly_arm_refuses_none(c, mi, zexp, sizeof zexp);
    buf_printf(b, " case %d: ", k); emit_poly_arity_raise(b, zexp); buf_puts(b, " break;");
    if (g_plan_check) pa_observe(PA_ARITY, k, mi, TY_UNKNOWN, PC_VOID);
    return;
  }
  if (a->kind == PA_USER || a->kind == PA_PROC_FORM) {
    int defcls = a->def;
    nd_callee(c, id, mi, defcls, 1);   /* one switch arm (#4557) */
    /* Build the call; append default values for any optional params
       not provided by the (zero-arg) call site. */
    Buf cb; memset(&cb, 0, sizeof cb);
    Buf dpre; memset(&dpre, 0, sizeof dpre);   /* defaults held ahead of the call */
    char _dself[320], selfpbuf[320];
    const char *_dderef = NULL;
    /* a yielding candidate is called through its proc-form clone (#3399) */
    int pfi9 = scope_proc_form_of(c, mi);
    defcls = poly_arm_clone_class(c, defcls, pfi9);
    poly_arm_format_self(c, defcls, mi, tv, _dself, sizeof _dself, selfpbuf, sizeof selfpbuf, &_dderef);
    buf_printf(&cb, "%s(%s", mc_method(c, &c->scopes[pfi9 >= 0 ? pfi9 : mi]), _dself);
    /* a default reading an earlier parameter (Thor's `say(message = "", color =
       nil, force_new_line = (message.to_s !~ ...))`) reads it through a local
       each argument binds to first, as the other arms do (ctor_arm_arg) */
    Buf pdpre; memset(&pdpre, 0, sizeof pdpre);
    /* the parameters are the called symbol's: a proc form's clone has
       them where a dispatcher's own def, which nothing calls, has none */
    Scope *cs9 = &c->scopes[pfi9 >= 0 ? pfi9 : mi];
    if (cs9->nparams > 0) {
      CgSelfBind sv_sb = { g_cg.self.self, g_cg.self.self_deref, g_cg.self.emitting_class_id };
      if (_dderef) g_cg.self.self_deref = _dderef;
      g_cg.self.self = selfpbuf;
      /* the defaults are spelled for the proc form's own parameter
         types when that is the symbol called (#4492) */
      Scope *ds = &c->scopes[pfi9 >= 0 ? pfi9 : mi];
      /* and their bare calls are the callee class's methods */
      g_cg.self.emitting_class_id = ds->class_id;
      /* a default reading an earlier parameter: each argument is bound to
         a rooted local in order (ctor_arm_arg), which a later default reads
         and which holds what an earlier default made; else the defaults go
         in the argument list, an allocating one held in a temp */
      int pd_uid = default_refs_earlier_param(c, ds) || later_default_runs(c, ds) ? ++g_tmp : 0, pd_base = g_ren.n;
      if (!pd_uid) {
        /* what a default hoists runs inside this arm, on its receiver:
           ahead of the switch it read a receiver not yet there */
        CgPre sv_pre9 = cg_pre_enter(&pdpre, g_indent);
        emit_zero_arg_defaults(c, ds, 1, &cb, &dpre);
        cg_pre_leave(sv_pre9);
      }
      else {
        CgPre sv_pre9 = cg_pre_enter(&pdpre, g_indent);
        for (int ai = 0; ai < ds->nparams; ai++) {
          buf_puts(&cb, ", ");
          Buf vb; memset(&vb, 0, sizeof vb);
          emit_arg_or_default(c, ds, ai, -1, &vb);
          ctor_arm_arg(c, ds, ai, vb.p ? vb.p : "", pd_uid, &pdpre, &cb);
          free(vb.p);
        }
        g_ren.n = pd_base;
        cg_pre_leave(sv_pre9);
      }
      cg_self_unbind(sv_sb);
    }
    emit_poly_arm_block_arg(c, id, cs9, mi, blk_tmp0, &cb);
    buf_puts(&cb, ")");
    if (dpre.len) {
      Buf w; memset(&w, 0, sizeof w);
      buf_printf(&w, "({ %s%s; })", dpre.p, cb.p ? cb.p : "");
      free(cb.p); cb = w;
    }
    free(dpre.p);
    const char *call = cb.p ? cb.p : "";
    buf_printf(b, " case %d: ", k);
    if (pdpre.p) buf_printf(b, "{ %s", pdpre.p);
    PolyConv pconv = PC_VOID;
    if (method_is_void(cs9)) buf_puts(b, call);
    else {
      buf_printf(b, "_t%d = ", tr);
      pconv = plan_put_method_value(c, cs9, call, ret, so, CO_CONVERT, b);
    }
    buf_puts(b, pdpre.p ? "; } break;" : "; break;");
    free(cb.p); free(pdpre.p);
    if (g_plan_check) pa_observe(pfi9 >= 0 ? PA_PROC_FORM : PA_USER, k, mi, repr_method_ret_ty(cs9), pconv);
    return;
  }
  emit_poly_reader_arm(c, name, ret, tv, tr, so, a, NULL, b);
}

/* The arms of one dispatch, written apart and then put out with the classes
   whose arms are the same text sharing one body: subclasses that call the
   method they inherit. Each was its own copy of the call, and with the
   method forced inline its own copy of the method, ten at every
   `u.userinfo = v` on a URI, which held clang for half a minute on one file.
   An arm is shared only when it is its class's label and a body that leaves
   the switch, so no fallthrough moves. */
static const char *arm_text_body(const ArmText *a) {
  char lab[32];
  int ll = snprintf(lab, sizeof lab, " case %d: ", a->k);
  if (!a->t.p || strncmp(a->t.p, lab, (size_t)ll) != 0) return NULL;
  const char *body = a->t.p + ll;
  size_t n = strlen(body);
  while (n > 0 && (body[n - 1] == ' ' || body[n - 1] == '}')) n--;
  return n >= 6 && strncmp(body + n - 6, "break;", 6) == 0 ? body : NULL;
}

/* one more arm slot, for class k (grown as the arms are written, so a
   dispatch over a few classes allocates for a few) */
ArmText *arm_text_next(ArmText *a, int *n, int *cap, int k) {
  if (*n == *cap) {
    *cap = *cap ? *cap * 2 : 8;
    a = sp_xrealloc(a, sizeof *a * (size_t)*cap);
  }
  memset(&a[*n], 0, sizeof a[*n]);
  a[*n].k = k;
  (*n)++;
  return a;
}

/* The arms grouped by body through a hash table, each group put out where
   its first arm stood: one pass over the texts, not a comparison of every
   pair (a dispatch over many classes was quadratic in them, scale-test). */
void arm_texts_flush(Compiler *c, ArmText *a, int n, Buf *b) {
  if (n <= 0) return;
  /* (an Object.new box keys as the builtin Object, SP_BUILTIN_OBJECT: it takes Object's arm) */
  int oc = comp_core_class(c, CORE_OBJECT);
  const char **body = sp_xmalloc(sizeof *body * (size_t)n);
  size_t *len = sp_xmalloc(sizeof *len * (size_t)n);
  int *lead = sp_xmalloc(sizeof *lead * (size_t)n), *next = sp_xmalloc(sizeof *next * (size_t)n), *tail = sp_xmalloc(sizeof *tail * (size_t)n);
  int cap = 16; while (cap < 2 * n) cap <<= 1;
  int *tab = sp_xmalloc(sizeof *tab * (size_t)cap);
  for (int q = 0; q < cap; q++) tab[q] = -1;
  for (int i = 0; i < n; i++) {
    next[i] = -1; tail[i] = i; lead[i] = i;
    body[i] = arm_text_body(&a[i]);
    if (!body[i]) continue;
    len[i] = strlen(body[i]);
    unsigned h = sp_strnhash(body[i], (unsigned)len[i]);
    for (unsigned q = h & (unsigned)(cap - 1);; q = (q + 1) & (unsigned)(cap - 1)) {
      int g = tab[q];
      if (g < 0) { tab[q] = i; break; }
      if (len[g] == len[i] && memcmp(body[g], body[i], len[i]) == 0) {
        lead[i] = g; next[tail[g]] = i; tail[g] = i;
        break;
      }
    }
  }
  for (int i = 0; i < n; i++) {
    if (lead[i] != i || !a[i].t.p) continue;
    if (!body[i]) {
      if (oc >= 0 && a[i].k == oc) buf_puts(b, " case SP_BUILTIN_OBJECT:");
      buf_puts(b, a[i].t.p); continue;
    }
    for (int m = i; m >= 0; m = next[m]) {
      buf_printf(b, " case %d:", a[m].k);
      if (oc >= 0 && a[m].k == oc) buf_puts(b, " case SP_BUILTIN_OBJECT:");
    }
    buf_printf(b, " %s", body[i]);
  }
  for (int i = 0; i < n; i++) { free(a[i].t.p); a[i].t.p = NULL; }
  free(body); free(len); free(lead); free(next); free(tail); free(tab);
}

/* Emit the zero-argument poly plan's user-class arms: a method or proc
   form, reader, native binding or arity refusal for each runtime class. */
void emit_poly_user_arms0(Compiler *c, int id, const char *name, int argc, TyKind ret, int tv, int tr,
                          int blk_tmp0, const PolyPlan *p, Buf *b) {
  /* the class arms, copied: an arm's emission may resolve another plan */
  PolyArm *arms = sp_xmalloc(sizeof *arms * (size_t)(p->n > 0 ? p->n : 1));
  int n = 0;
  for (int i = 0; i < p->n; i++)
    if (p->arm[i].key >= 0 && p->arm[i].key < c->nclasses) arms[n++] = p->arm[i];
  if (g_plan_check) cplan_served("poly-user0");
  ArmText *at = sp_xcalloc((size_t)(n > 0 ? n : 1), sizeof *at);
  int so = n > 0 && plan_slot_oint(c, id, ret);
  for (int i = 0; i < n; i++) {
    if (at) at[i].k = arms[i].key;
    emit_poly_user_arm0(c, id, name, ret, tv, tr, blk_tmp0, so, &arms[i], at ? &at[i].t : b);
  }
  if (at) arm_texts_flush(c, at, n, b);
  free(at);
  free(arms);
}

/* The block-taking Enumerable methods a class with an #each that mixes in
   Enumerable answers through Enumerable, for which the builtin walk of its
   elements (sp_poly_enum_proc over the elements its #to_a or #each gives)
   is the answer; NULL for another name: a Hash-only walk, a mutator, or a
   walk that answers the receiver (each_with_index, reverse_each), which
   the elements' Array would stand in for. */
static const char *poly_enum_includer_op(const char *name) {
  static const char *const names[] = {
    "map", "collect", "select", "filter", "find_all", "reject", "find", "detect",
    "find_index", "sort_by", "count", "sum", "any?", "all?", "none?", "uniq", "to_h",
    "min", "max", "min_by", "max_by" };
  return POLY_NAME_IN(names, name) ? poly_enum_op_for(name) : NULL;
}

/* A zero-argument poly dispatch with a block that exists because a user
   class defines the name: the instances of a class that answers it through
   Enumerable (Set, a class of the program's with an #each that includes
   it) had no arm and fell to the NoMethodError. They walk the elements
   their #each yields (the synthesized __enum_to_a, not a #to_a the class
   may define otherwise) with the shared proc, as a builtin container does
   in the pre-arm. P's arms are the classes that answer it themselves. */
void emit_poly_enum_includer_arms0(Compiler *c, int id, const char *name, TyKind ret, int tv, int tr,
                                   int blk_tmp0, const PolyPlan *p, Buf *b) {
  const char *op = blk_tmp0 >= 0 && nt_ref(c->nt, id, "block") >= 0 ? poly_enum_includer_op(name) : NULL;
  if (!op) return;
  char v[32];
  snprintf(v, sizeof v, "_t%d", tv);
  for (int k = 0; k < c->nclasses; k++) {
    if (enum_hook_skips(c, k)) continue;
    int armed = 0;
    for (int i = 0; p && i < p->n && !armed; i++) armed = p->arm[i].key == k;
    char elems[320];
    if (armed || !comp_enum_reaches(c, k) || !comp_enum_answers_first(c, id, k, name) ||
        !obj_each_elems_text(c, k, v, elems, sizeof elems)) continue;
    char pcall[512];
    snprintf(pcall, sizeof pcall, "sp_poly_enum_proc(%s, %s, _t%d)", elems, op, blk_tmp0);
    buf_printf(b, " case %d: _t%d = ", k, tr);
    plan_put_result(c, id, ret, pcall, b);
    buf_puts(b, "; break;");
  }
}

/* The first argument's temp as the bytes a String-taking builtin arm reads:
   a handle held reads through sp_strbuf_read, and a String narrowed out of a
   boxed slot, which the dispatch holds as the slot's box
   (cplan_poly_arg_storage), reads the box's bytes. Any other temp is its own
   text. */
static void poly_strarg_text(Compiler *c, int argc, const int *argv, const int *atmp, const TyKind *atmp_ty,
                             const unsigned char *atmp_h, char *out, size_t n) {
  TyKind nt0 = argc > 0 && atmp_ty[0] == TY_POLY ? repr_as_ty(c, argv[0]) : TY_UNKNOWN;
  snprintf(out, n, argc > 0 && atmp_h && atmp_h[0] ? "sp_strbuf_read(_t%d)"
           : ty_is_string(nt0) ? "sp_rbval_string_bytes(_t%d)" : "_t%d",
           argc > 0 ? atmp[0] : 0);
}

/* Reuse the typed Struct writer with the receiver and arguments already
   evaluated by the dispatch. The arm's views leave the original call intact. */
static void emit_poly_struct_set(Compiler *c, int id, const PolyUserArgs *U, int k, Buf *b) {
  int recv = nt_ref(c->nt, id, "receiver");
  int rv = view_push(c, recv, ty_object(k));
  int rb = view_bind(recv, "((sp_%s *)_t%d.v.p)", c->classes[k].c_name, U->tv);
  int av[2];
  for (int i = 0; i < 2; i++) {
    av[i] = view_push(c, U->argv[i], U->atmp_ty[i]);
    if (U->atmp_h && U->atmp_h[i]) ran_first_bind_read(U->argv[i], U->atmp[i]);
    else view_bind_temp(U->argv[i], U->atmp[i]);
  }
  buf_printf(b, " case %d: _t%d = ", k, U->tr);
  emit_object_call(c, id, b);
  buf_puts(b, "; break;");
  view_unbind(rb);
  for (int i = 1; i >= 0; i--) view_pop(c, av[i]);
  view_pop(c, rv);
  if (g_plan_check) pa_observe(PA_STRUCT_SET, k, -1, U->ret, PC_SAME);
}

/* Write the selected Ruby method arm using the checked argument layout. */
static void emit_poly_user_arm_call(Compiler *c, int id, const PolyUserArgs *U, int k, int mi,
                                    int defcls, int proc, ArgLayout *layout, const PolyArgs *args, Buf *b) {
  int tv = U->tv, blk_tmp2 = U->blk_tmp2;
  Scope *method = &c->scopes[mi];
  int target = proc >= 0 ? proc : mi;
  Buf cb = {0};
  /* Sized for the longest class name a bundle produces: at 64 the cast
     was silently truncated to `..._t2.v` and the build stopped. */
  char self_arg[320], default_self[340];  /* stack-local: nested inlines each need their own receiver buffer */
  const char *deref = NULL;
  defcls = poly_arm_clone_class(c, defcls, proc);
  poly_arm_format_self(c, defcls, mi, tv, self_arg, sizeof self_arg, default_self, sizeof default_self, &deref);
  buf_printf(&cb, "%s(%s", mc_method(c, &c->scopes[target]), self_arg);
  /* the defaults below read ivars off this receiver, whatever the
     calling scope's own self is; a by-value class is the value form */
  CgSelfBind sv_sb = { g_cg.self.self, g_cg.self.self_deref, g_cg.self.emitting_class_id };
  if (deref) g_cg.self.self_deref = deref;
  Buf pdpre = {0};
  emit_poly_arm_args(c, method, &c->scopes[target], layout, args, default_self, ", ", &pdpre, &cb);
  arg_layout_free(layout);
  cg_self_unbind(sv_sb);
  emit_poly_arm_block_arg(c, id, &c->scopes[mi], mi, blk_tmp2, &cb);
  buf_puts(&cb, ")");
  if (pdpre.len > 0) {
    /* the bindings and the call in one statement expression, so the
       arm stays a single expression for the boxing below */
    Buf wb; memset(&wb, 0, sizeof wb);
    buf_printf(&wb, "({ %s%s; })", pdpre.p ? pdpre.p : "", cb.p ? cb.p : "");
    free(cb.p); cb = wb;
  }
  free(pdpre.p);
  Scope *callee = &c->scopes[target];
  PolyConv convert = PC_VOID;
  buf_printf(b, " case %d: ", k);
  if (U->is_setter_val || method_is_void(callee)) {
    buf_puts(b, cb.p);
    /* A nil result replaces a builtin default (#8200). A setter keeps its argument. */
    if (!U->is_setter_val && U->ret == TY_POLY) buf_printf(b, "; _t%d = sp_box_nil()", U->tr);
  }
  else {
    buf_printf(b, "_t%d = ", U->tr);
    convert = plan_put_method_value(c, callee, cb.p, U->ret, plan_slot_oint(c, id, U->ret), CO_HOLD, b);
  }
  buf_puts(b, "; break;");
  free(cb.p);
  if (g_plan_check) pa_observe(proc >= 0 ? PA_PROC_FORM : PA_USER, k, mi, repr_method_ret_ty(callee), convert);
}

/* Native (C-backed) class arm in a poly dispatch with arguments: a declared
   method of this arity takes the hoisted temps in its native representation,
   as the zero-arg dispatch's arm and the typed-receiver call do (#4504). */
static void emit_poly_native_arm_n(Compiler *c, int id, const char *name, const PolyUserArgs *U, int k,
                                   int nk, Buf *b) {
  int argc = U->argc, pos_argc = U->pos_argc, kwh = U->kwh, kwall = U->kwall;
  int kw_pos = U->kw_pos, has_splat_arg = U->has_splat_arg, splat_a = U->splat_a, stk = U->stk;
  int is_setter_val = U->is_setter_val, tv = U->tv, tr = U->tr;
  TyKind ret = U->ret;
  const int *argv = U->argv, *atmp = U->atmp;
  const TyKind *atmp_ty = U->atmp_ty;
  /* a lone splat goes whole to a binding that is all :rest */
  if (kw_pos && has_splat_arg && argc == 1 && splat_a == 0 && kwh < 0 &&
      c->classes[k].instantiated) {
    const NativeMethod *rm = NULL;
    for (int i = 0; i < c->n_native_methods && !rm; i++) {
      const NativeMethod *m = &c->native_methods[i];
      if (m->class_id == nk && m->kind == 0 && m->rest && m->nargs == 0 && sp_streq(m->name, name))
        rm = m;
    }
    if (!rm) return;
    Buf cb; memset(&cb, 0, sizeof cb);
    int sp = stk >= 0 ? stk : atmp[0];
    if (sp_streq(rm->ret, "string?")) buf_puts(&cb, "sp_box_nullable_str_new(");
    buf_printf(&cb, "%s((%s *)_t%d.v.p, _t%d->len, _t%d->data)",
               rm->csym, c->classes[nk].c_struct, tv, sp, sp);
    if (sp_streq(rm->ret, "string?")) buf_puts(&cb, ")");
    TyKind mret = sp_streq(rm->ret, "self") ? ty_object(k) : native_spec_to_ty(rm->ret);
    buf_printf(b, " case %d: ", k);
    int pconv = emit_poly_native_arm_stmt(c, cb.p, mret, 0, ret, plan_slot_oint(c, id, ret), tr, is_setter_val, b);
    buf_puts(b, " break;");
    free(cb.p);
    if (g_plan_check) pa_observe(PA_NATIVE, k, -1, mret, pconv);
    return;
  }
  if (has_splat_arg || !c->classes[k].instantiated) return;
  Buf cb; TyKind mret = TY_UNKNOWN;
  int mret_h = 0;
  if (!kw_pos) {
    /* keywords of literal Symbol keys, held one temp each for the user arms: a
       binding takes them as the one Hash of its last argument (`gets(chomp: true)`) */
    int *at = sp_xmalloc(sizeof(int) * (size_t)argc);
    TyKind *aty = sp_xmalloc(sizeof(TyKind) * (size_t)argc);
    unsigned char *ah = sp_xcalloc((size_t)argc, 1);
    for (int a = 0; a < pos_argc; a++) { at[a] = atmp[a]; aty[a] = atmp_ty[a]; ah[a] = U->atmp_h ? U->atmp_h[a] : 0; }
    at[pos_argc] = ++g_tmp; aty[pos_argc] = TY_SYM_POLY_HASH;
    if (poly_native_arm_call(c, k, name, argc, argv, at, aty, ah, tv, &cb, &mret, &mret_h)) {
      buf_printf(b, " case %d: { sp_SymPolyHash *_t%d = ", k, at[pos_argc]);
      emit_kwh_sym_hash(c, U->kw, NULL, b);
      buf_printf(b, "; SP_GC_ROOT(_t%d); ", at[pos_argc]);
      int pconv = emit_poly_native_arm_stmt(c, cb.p, mret, mret_h, ret, plan_slot_oint(c, id, ret), tr, is_setter_val, b);
      buf_puts(b, " break; }");
      free(cb.p);
      if (g_plan_check) pa_observe(PA_NATIVE, k, -1, mret, pconv);
    }
    free(at); free(aty); free(ah);
    return;
  }
  if (kwall < 0) {
    if (!poly_native_arm_call(c, k, name, argc, argv, atmp, atmp_ty, U->atmp_h, tv, &cb, &mret, &mret_h)) return;
    buf_printf(b, " case %d: ", k);
    int pconv = emit_poly_native_arm_stmt(c, cb.p, mret, mret_h, ret, plan_slot_oint(c, id, ret), tr, is_setter_val, b);
    buf_puts(b, " break;");
    free(cb.p);
    if (g_plan_check) pa_observe(PA_NATIVE, k, -1, mret, pconv);
    return;
  }
  Buf arm; memset(&arm, 0, sizeof arm);
  int fit = 0;
  buf_printf(&arm, " case %d: if (_t%d->len == 0) { ", k, kwall);
  for (int n = pos_argc; n <= argc; n++) {
    if (n == argc) buf_puts(&arm, " }\nelse { ");
    if (poly_native_arm_call(c, k, name, n, argv, atmp, atmp_ty, U->atmp_h, tv, &cb, &mret, &mret_h) &&
        (mret == TY_NIL || is_setter_val || ret == TY_POLY || mret == TY_POLY || mret == ret)) {
      emit_poly_native_arm_stmt(c, cb.p, mret, mret_h, ret, plan_slot_oint(c, id, ret), tr, is_setter_val, &arm);
      fit = 1;
    }
    else buf_printf(&arm, "sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d));", name, tv);
    free(cb.p);
  }
  buf_puts(&arm, " } break;");
  if (fit) buf_puts(b, arm.p);
  free(arm.p);
  if (g_plan_check && fit) pa_observe(PA_NATIVE, k, -1, TY_UNKNOWN, PC_SAME);
}

/* The plan's arm (a PolyArm of cplan_poly) in a poly dispatch with
   arguments: a struct writer, a native binding, an arity refusal, or the
   method / its proc form (mi, its defining class def). */
static void emit_poly_user_arm_n_plan(Compiler *c, int id, const char *name, const PolyUserArgs *U,
                                      const PolyArm *a, Buf *b) {
  int k = a->key;
  if (a->kind == PA_STRUCT_SET) { emit_poly_struct_set(c, id, U, k, b); return; }
  { int nk = comp_native_binding_class(c, k, name);
    if (nk >= 0) { emit_poly_native_arm_n(c, id, name, U, k, nk, b); return; } }
  int mi = a->mi;
  if (a->kind == PA_READER) {
    /* a reader takes no arguments: the count the run finds, each splat's
       array at its length (the one the `**` Hash joined, stk, holding it
       only where it is not empty), must be zero */
    Buf pre; memset(&pre, 0, sizeof pre);
    buf_puts(&pre, "sp_arity_check(0");
    for (int i = 0; i < U->pos_argc; i++) {
      if (nt_kind(c->nt, U->argv[i]) != NK_SplatNode) buf_puts(&pre, " + 1");
      else buf_printf(&pre, " + _t%d->len", i == U->splat_a && U->stk >= 0 ? U->stk : U->atmp[i]);
    }
    if (U->kwh >= 0 && U->stk < 0) {
      if (U->kwall >= 0) buf_printf(&pre, " + (_t%d->len > 0)", U->kwall);
      else buf_puts(&pre, " + 1");
    }
    buf_puts(&pre, ", 0, 0, NULL); ");
    emit_poly_reader_arm(c, name, U->ret, U->tv, U->tr, plan_slot_oint(c, id, U->ret), a, pre.p, b);
    free(pre.p);
    return;
  }
  if (a->kind == PA_ARITY) {
    char arm_exp[600];
    poly_arm_count(c, &c->scopes[mi], U->kwh, U->pos_argc, U->splat_a, arm_exp, sizeof arm_exp);
    buf_printf(b, " case %d: ", k); emit_poly_arity_raise(b, arm_exp); buf_puts(b, " break;");
    if (g_plan_check) pa_observe(PA_ARITY, k, mi, TY_UNKNOWN, PC_VOID);
    return;
  }
  int defcls = a->def;
  nd_callee(c, id, mi, defcls, 1);   /* one switch arm (#4557) */
  /* The arm calls the proc form when the method has one, and the proc
     form is a separately inferred clone: its parameters carry the
     types the C signature was emitted with, where the inlined original's
     may have stayed unknown. `fetch(key, opts = {})` inlined at its
     block sites had an untyped `opts`, so a Hash's `fetch("k", "")`
     through a poly slot took the Cache arm and handed a String to its
     sp_SymPolyHash * (#4492). */
  int proc = scope_proc_form_of(c, mi);
  Scope *ks = &c->scopes[proc >= 0 ? proc : mi];
  /* which argument each parameter takes, decided once for this arm
     (arg_layout): the type test below and the binding read the same */
  PolyArgs pargs = { U->argv, U->pos_argc, U->atmp, U->atmp_ty, U->atmp_h, U->kw, U->htmp };
  ArgLayout L;
  poly_arm_layout(c, ks, &pargs, &L);
  emit_poly_user_arm_call(c, id, U, k, mi, defcls, proc, &L, &pargs, b);
}

/* The user-class arms of a poly dispatch with arguments
   (emit_poly_method_dispatch), as its plan lists them (cplan_poly), in
   class order. */
void emit_poly_user_arms_n(Compiler *c, int id, const char *name, const PolyUserArgs *U, Buf *b) {
  if (U->splat_a >= 0) refuse_from_plan(c, id, CRF_POLY_SPLAT, "refuse-poly-splat");
  const PolyPlan *p = U->plan;
  int recv = nt_ref(c->nt, id, "receiver");
  PolyArm *arms = sp_xmalloc(sizeof *arms * (size_t)(p->n > 0 ? p->n : 1));
  int n = 0;
  for (int i = 0; i < p->n; i++)
    if (p->arm[i].key >= 0 && p->arm[i].key < c->nclasses) arms[n++] = p->arm[i];
  if (g_plan_check) cplan_served("poly-user-n");
  ArmText *at = NULL;
  int nat = 0, cat = 0;
  for (int i = 0; i < n; i++) {
    int k = arms[i].key;
    if (cls_fact_excludes(c, recv, k)) continue;
    if (U->skip_cls && U->skip_cls[k]) continue;
    at = arm_text_next(at, &nat, &cat, k);
    emit_poly_user_arm_n_plan(c, id, name, U, &arms[i], &at[nat - 1].t);
  }
  arm_texts_flush(c, at, nat, b);
  free(at);
  free(arms);
}


/* The builtin array arms of a poly `x[i]`: the element at index expression
   idxref, into the result temp. */
static void emit_poly_index_cases(TyKind ret, int tr, int tv, const char *idxref, int so, Buf *b) {
  if (ret == TY_POLY) {
    /* An Integer or Float array answers a nil element, and any index
       past its end, as nil: the _oget read, boxed */
    buf_printf(b, " case SP_BUILTIN_INT_ARRAY: _t%d = sp_box_oint(sp_IntArray_oget((sp_IntArray *)_t%d.v.p, %s)); break;", tr, tv, idxref);
    buf_printf(b, " case SP_BUILTIN_STR_ARRAY: _t%d = %ssp_StrArray_get%s((sp_StrArray *)_t%d.v.p, %s)); break;", tr, ONE_SA_BOXO, ONE_SA_GE, tv, idxref);
    buf_printf(b, " case SP_BUILTIN_FLT_ARRAY: _t%d = sp_box_ofloat(sp_FloatArray_oget((sp_FloatArray *)_t%d.v.p, %s)); break;", tr, tv, idxref);
    buf_printf(b, " case SP_BUILTIN_POLY_ARRAY: _t%d = sp_PolyArray_get((sp_PolyArray *)_t%d.v.p, %s); break;", tr, tv, idxref);
    buf_printf(b, " case SP_BUILTIN_PTR_ARRAY: _t%d = sp_PtrArray_get_box((sp_PtrArray *)_t%d.v.p, %s); break;", tr, tv, idxref);
  }
  /* so: the result slot is an sp_oint, which takes a nil element and a miss */
  else if (so) {
    buf_printf(b, " case SP_BUILTIN_INT_ARRAY: _t%d = %ssp_IntArray_oget((sp_IntArray *)_t%d.v.p, %s)%s; break;",
               tr, ret == TY_FLOAT ? "sp_oint_to_ofloat(" : "", tv, idxref, ret == TY_FLOAT ? ")" : "");
  }
  else {
    buf_printf(b, " case SP_BUILTIN_INT_ARRAY: _t%d = sp_IntArray_get((sp_IntArray *)_t%d.v.p, %s); break;", tr, tv, idxref);
  }
}

/* Whether a user class defines `name` as a class-level method. Only that one
   can answer a class-tagged value: an instance method's receiver carries
   SP_TAG_OBJ, so the class-tagged arm stays beside the user arms (a class
   value must not reach them by its cls_id, which is the class's own id).
   A class whose Class object the receiver cannot hold (poly_cls_value_reaches)
   does not count: the class-side switch (emit_poly_cls_value_prearm) has no
   arm for it either, so declining would leave every class value with no
   answer at all (a `def self.name` in one class made `k.name` raise for an
   unrelated class held in k). */
static int recv_user_cdefines(Compiler *c, int id, const char *name) {
  if (g_arm.builtin_arm) return 0;
  for (int uk = 0; uk < c->nclasses; uk++)
    if ((cplan_has_method(c, id, uk, name, CT_CMETHOD) ||
         cls_sg_accessor_first(c, id, uk, name, 0)) &&
        poly_cls_value_reaches(c, id, uk))
      return 1;
  return 0;
}

/* Can a class value (a boxed class) answer `name` with a method of the
   program, not Class's or Module's own? Only a class method (`def
   self.superclass`), a module's method (an `extend` gives it to a class),
   or a method of a reopened Class (the module Class__reopen) or Module. A
   plain class's instance method (Object's too) is not in a class value's
   chain ahead of Class's. A module value has no Class method, so it keeps
   those instance methods: the caller guards the arm on the value's kind
   (*cls_only). */
static int recv_class_value_defines(Compiler *c, int id, const char *name) {
  if (g_arm.builtin_arm) return 0;
  if (comp_name_is_shadow_copy(c, name, SHADOW_PREP)) return 0;
  if (recv_user_cdefines(c, id, name)) return 1;
  for (int uk = 0; uk < c->nclasses; uk++) {
    const char *kn = c->classes[uk].name;
    if ((comp_class_is_module(c, &c->classes[uk]) || (kn && sp_streq(kn, "Module"))) &&
        comp_name_responder(c, uk, name, 0) >= 0) return 1;
  }
  return 0;
}

/* The Module reflection a class-tagged poly value answers. `ancestors` and
   friends had an arm only for a receiver typed TY_CLASS -- a constant --
   so iterating an Array of classes and asking the block parameter left the
   call with no arm at all and it reported the method as undefined (#4018).
   superclass, subclasses and allocate are Class's only: where a program's
   instance method of the name stands beside the arm, a module value takes
   that method, so the arm answers a class value only (*cls_only). */
enum {
  PCR_CLS_ONLY  = 1 << 0, /* Class-only (superclass, subclasses, allocate) */
  PCR_GEN_ANS   = 1 << 1, /* requires g_gen_cls_answers && blockless */
  PCR_BOXED     = 1 << 2, /* helper returns sp_RbVal directly */
  PCR_REC_TEST  = 1 << 3, /* keyword_init?: guarded with emit_cls_record_test */
  PCR_UNBOX_CLS = 1 << 4, /* helper takes sp_unbox_class(_t<tv>) */
  PCR_BOOL      = 1 << 5, /* helper answers a bool, not an Array */
};

static const PolyNameArm *poly_cls_reflect_find(const char *s) {
  static const PolyNameArm k_poly_cls_reflect[] = {
    {"ancestors", 0, "sp_class_ancestors", PCR_UNBOX_CLS},
    {"included_modules", 0, "sp_class_included_modules", PCR_UNBOX_CLS},
    {"superclass", 0, NULL, PCR_CLS_ONLY},
    {"singleton_class?", 0, "sp_class_sclass_p", PCR_UNBOX_CLS | PCR_BOOL},
    {"subclasses", 0, "sp_cls_subclasses", PCR_CLS_ONLY | PCR_GEN_ANS},
    {"allocate", 0, "sp_cls_allocate", PCR_CLS_ONLY | PCR_GEN_ANS | PCR_BOXED},
    {"keyword_init?", 0, "sp_cls_keyword_init_p", PCR_GEN_ANS | PCR_BOXED | PCR_REC_TEST},
  };
  return POLY_NAME_FIND(k_poly_cls_reflect, s);
}

int poly_is_cls_reflect_name(const char *name) {
  return poly_cls_reflect_find(name) != NULL;
}

/* the superclass of the class value boxed in _t<tv>; with module_raises, a
   module, which is no Class, raises CRuby's NoMethodError */
void emit_boxed_superclass(Compiler *c, int tv, int module_raises, Buf *b) {
  buf_printf(b, "({ sp_Class _cs%d = sp_unbox_class(_t%d); ", tv, tv);
  if (module_raises)
    buf_printf(b, "if (sp_class_is_module_val(_cs%d)) sp_raise_nomethod(sp_nomethod_msg(\"superclass\", _t%d)); ", tv, tv);
  emit_cv_canon(c, b, "_cs%d.cls_id >= 0 ? sp_class_superclass(_cs%d) : sp_builtin_superclass(_cs%d)", tv, tv, tv);
  buf_puts(b, "; })");
}

int poly_class_reflect_arm(Compiler *c, int id, const char *name, int *cls_only) {
  const NodeTable *nt = c->nt;
  const PolyNameArm *r = poly_cls_reflect_find(name);
  int arm = r &&
            /* the class-side names the generated sp_cls_* answer
               (members has its arm in emit_poly_call) */
            (!(r->flag & PCR_GEN_ANS) || (g_cgp.gen_cls_answers && nt_ref(nt, id, "block") < 0)) &&
            !recv_class_value_defines(c, id, name);
  if (cls_only)
    *cls_only = arm && (r->flag & PCR_CLS_ONLY) && cplan_recv_user_defines(c, name);
  return arm;
}

/* The names a blockless-or-not zero-argument poly dispatch answers
   beside its user arms (the pre-arms and builtin cases of
   emit_poly_method_dispatch), and its user candidates: ncand classes own
   the name at all, ncall_arm of them get a calling arm (the root
   decision). Shared by the dispatch and the resolver (cplan_poly). */
/* poly_specials0's candidate counts by (name, has a block), under the
   stamps of what they read */
struct sp0_entry { char *name; int blk, ncand, ncall_arm; struct sp0_entry *next; };
#define SP0_BUCKETS 1024
static struct sp0_entry *sp0_tab[SP0_BUCKETS];
static struct { unsigned sgen, tgen, igen; int nscopes, nclasses; const Compiler *c; } sp0_of;
static void sp0_stamp(const Compiler *c) {
  if (sp0_of.c == c && sp0_of.sgen == comp_scope_index_gen() && sp0_of.tgen == comp_table_gen &&
      sp0_of.igen == comp_instantiated_gen && sp0_of.nscopes == c->nscopes && sp0_of.nclasses == c->nclasses) return;
  for (int b = 0; b < SP0_BUCKETS; b++)
    for (struct sp0_entry *e = sp0_tab[b], *nx; e; e = nx) { nx = e->next; free(e->name); free(e); }
  memset(sp0_tab, 0, sizeof sp0_tab);
  sp0_of.c = c; sp0_of.sgen = comp_scope_index_gen(); sp0_of.tgen = comp_table_gen;
  sp0_of.igen = comp_instantiated_gen; sp0_of.nscopes = c->nscopes; sp0_of.nclasses = c->nclasses;
}
static int sp0_lookup(const Compiler *c, const char *name, int blk, int *ncand, int *ncall_arm) {
  sp0_stamp(c);
  for (struct sp0_entry *e = sp0_tab[(sp_strhash(name) * 2u + (unsigned)blk) % SP0_BUCKETS]; e; e = e->next)
    if (e->blk == blk && sp_streq(e->name, name)) { *ncand = e->ncand; *ncall_arm = e->ncall_arm; return 1; }
  return 0;
}
static void sp0_store(const Compiler *c, const char *name, int blk, int ncand, int ncall_arm) {
  sp0_stamp(c);
  struct sp0_entry *e = malloc(sizeof *e);
  if (!e || !(e->name = sp_xstrdup(name))) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  unsigned b = (sp_strhash(name) * 2u + (unsigned)blk) % SP0_BUCKETS;
  e->blk = blk; e->ncand = ncand; e->ncall_arm = ncall_arm; e->next = sp0_tab[b]; sp0_tab[b] = e;
}
/* The pre-arms a zero-argument call on a boxed receiver takes ahead of its
   cls_id switch (PolySpecials0: a length, a class value's name or
   reflection, a predicate, an OpenStruct's member, a stream's rewind, a
   container's to_a or to_h), and the user candidates the switch counts. */
void poly_specials0(Compiler *c, int id, const char *name, PolySpecials0 *s) {
  const NodeTable *nt = c->nt;
  int argc = 0;
  enum { SP0_NONE = 0, SP0_EMPTY, SP0_MEMBERS, SP0_REWIND, SP0_TO_A, SP0_TO_H };
  static const PolyNameArm k_sp0[] = {
    {"empty?", SP0_EMPTY, NULL, 0}, {"members", SP0_MEMBERS, NULL, 0}, {"rewind", SP0_REWIND, NULL, 0},
    {"to_a", SP0_TO_A, NULL, 0}, {"to_h", SP0_TO_H, NULL, 0},
  };
  const PolyNameArm *sa = POLY_NAME_FIND(k_sp0, name);
  int sop = sa ? sa->op : SP0_NONE;
  int is_lengthlike = is_count_alias(name);
  int is_empty = sop == SP0_EMPTY;
  /* A class-tagged poly value answers these with its class name (#2656); only
     when no user class defines them, or that user method is the real target.
     `name` stays beside a program's instance methods of the name (#9567:
     only a class-level `name` can answer a class-tagged value); to_s and
     inspect keep the older rule, as a program's own to_s is common and the
     class arm's text beside it does not fit a shared String slot. */
  int is_class_named = is_name_reader(name) &&
                       !(is_class_name_name(name) ? recv_user_cdefines(c, id, name) : cplan_recv_user_defines(c, name));
  int is_class_reflect_cls_only = 0;
  int is_class_reflect = poly_class_reflect_arm(c, id, name, &is_class_reflect_cls_only);
  /* `members` on a Class read out of a container is its member list (the
     generated sp_cls_members). emit_poly_call's arm answers that, unless
     a class reads a value of its own as `members` or defines the method:
     then the call is this dispatch's, and a boxed class, which carries the
     CLASS's id, would take that class's instance arm. Where no class-side
     switch takes class values (emit_poly_cls_value_prearm), they are
     told apart ahead of the instance switch. */
  int is_cls_members = sop == SP0_MEMBERS && g_cgp.gen_cls_answers &&
                       nt_ref(nt, id, "block") < 0;
  int is_pred = nt_ref(nt, id, "block") < 0 && poly_pred_kind(name, 0);
  /* A bare `obj.reader` on a poly value an OpenStruct can reach reads the
     member when the value is one (ostruct_member_read, which typed the call
     to hold it, #3197). The check keys on cls_id == SP_BUILTIN_OPENSTRUCT,
     so it cannot alias a user-class arm and coexists with them: a poly value
     that unions an OpenStruct with user objects still reads the member when
     a user class happens to define the same name (#3264), and the builtin
     arms after it keep the other values' answers (#3341). */
  int is_ostruct = ostruct_member_read(c, id, comp_recv_type(c, nt_ref(nt, id, "receiver")));
  /* `rewind` on a poly stream (a param unioning StringIO and IO, #3257):
     both are builtins/native classes with no user arm, so without this
     pre-arm the call was silently dropped. */
  /* ...and an Enumerator's, beside a class of the program's own that
     defines rewind too: the builtin arms test their runtime kind first, so
     a user arm still takes its objects */
  int is_io_rewind = sop == SP0_REWIND && argc == 0;
  /* to_a on a poly value that is really a builtin hash/array (a yield-result
     union of an rbs-seeded Hash and a class instance, #3278): the user-class
     switch has no builtin arm, so the hash fell through to the nil seed. */
  int is_poly_to_a = sop == SP0_TO_A &&
                     (repr_as_ty(c, id) == TY_POLY_ARRAY || repr_of(c, id).kind == RK_BOXED);
  /* to_h on a poly value that is really a builtin hash (or an Array of
     pairs, or a Struct): the user-class switch carries an arm per class that
     defines to_h and none for the builtin, so a plain Hash reached the
     default and raised -- naming Hash, the class whose method it is. Every
     sibling (to_a, to_s, keys, length) already had its arm (#4170). */
  int is_poly_to_h = sop == SP0_TO_H && argc == 0 &&
                     nt_ref(nt, id, "block") < 0 &&
                     repr_of(c, id).kind == RK_BOXED;
  int ncand = 0, ncall_arm = 0;
  /* a class neither defining nor reading the name, and not native, counts
     for neither: the name's memoized candidates are the classes to ask */
  int npc0 = 0;
  const PolyCand *pc0 = comp_poly_candidates(c, name, &npc0);
  /* The counts depend on the call only through whether it has a block, and,
     for a block-carrying call, a native class's call_target: for every other
     call they are the name's, kept while nothing they read can move (the
     frozen scope index, the scope, class and table epochs, the instantiated
     flags). Every poly call of a name asked every class of it (#10546). */
  int blk0 = nt_ref(nt, id, "block") >= 0;
  int sp0_memo = comp_scope_index_is_frozen() && comp_scope_move_depth() == 0;
  if (sp0_memo && sp0_lookup(c, name, blk0, &ncand, &ncall_arm)) npc0 = 0;
  int sp0_native = 0;
  for (int ki = 0; ki < npc0; ki++) {
    if (blk0 && c->classes[pc0[ki].cls].is_native_class) sp0_native = 1;
    int k = pc0[ki].cls;
    /* comp_poly_arm_defines: a native class counts only through its
       declared bindings (#4504) -- its Ruby-side defs get no arm in the
       BLOCKLESS switch below. A block-carrying call is different: the
       block dispatch reaches Ruby-side defs through their proc form, and
       poly_block_call_needs_dispatch stands the element-loop emitters
       down on their account -- so the claim here has to keep counting
       them, or `arr.each { }` beside a loaded StringIO had no emitter at
       all and became the terminal raise. */
    int is_call = comp_poly_arm_defines(c, k, name) ||
                  (nt_ref(nt, id, "block") >= 0 && c->classes[k].is_native_class &&
                   cplan_has_method(c, id, k, name, 0));
    if (is_call || (!c->classes[k].is_native_class && call_attr_target(c, id, k, name, CT_ATTR, NULL))) ncand++;
    /* The root decision counts only the arms the switch below will carry:
       a class no reachable code constructs gets no arm, so it must not
       decide the root either. A dead FFI wrapper's Vector2 counted as a
       calling arm, and every `x` read of a Struct field paid a root push
       and pop for an arm that could not run (#4460). ncand keeps every
       candidate, as the choice to emit a dispatch at all always has. */
    if (is_call && (c->classes[k].instantiated || class_is_prim_reopen(c, k))) ncall_arm++;
  }
  if (sp0_memo && npc0 > 0 && !sp0_native) sp0_store(c, name, blk0, ncand, ncall_arm);
  s->lengthlike = is_lengthlike;
  s->empty = is_empty;
  s->class_named = is_class_named;
  s->class_reflect = is_class_reflect;
  s->class_reflect_cls_only = is_class_reflect_cls_only;
  s->cls_members = is_cls_members;
  s->pred = is_pred;
  s->ostruct = is_ostruct;
  s->io_rewind = is_io_rewind;
  s->poly_to_a = is_poly_to_a;
  s->poly_to_h = is_poly_to_h;
  s->ncand = ncand;
  s->ncall_arm = ncall_arm;
}

/* A class or module value that reaches the Object method's default arm
   answers the name with Module's own public method, ahead of Object's
   (`klass.class_eval { ... }` beside Active Support's Kernel#class_eval,
   which is for plain objects), and the dispatch has no class arm for it
   (poly_class_reflect_arm): the arm is not its. It raises there, naming
   the call's position, where it ran the def for the class. Written ahead
   of the arm's statement; nothing for a name Module does not have. */
void emit_poly_obj_default_class_guard(Compiler *c, int id, const char *name, int tv, Buf *b) {
  if (!cplan_class_value_answers(c, id, nt_ref(c->nt, id, "receiver"), name) || poly_class_reflect_arm(c, id, name, NULL)) return;
  /* (a record class's own members or keyword_init? is no Module method: the
     class arm ahead took a record class, and any other class value answers
     the program's method, as in CRuby) */
  if (is_record_block_self_cmethod(name) && nt_ref(c->nt, id, "block") < 0 && cls_record_obj_fallback(c, id, name)) return;
  int ln; const char *file = unsup_pos(c, id, &ln);
  buf_printf(b, "if (_t%d.tag == SP_TAG_CLASS) sp_raise_cls(\"NotImplementedError\", \"%s:%d: `%s` on a class value held in a boxed receiver is not supported by AOT compilation: CRuby answers it with Module's method, not the program's Object or Kernel def\"); ",
             tv, file, ln, name);
}

/* See codegen_internal.h. */
void emit_freeze_own_test(Compiler *c, int tv, Buf *b) {
  buf_printf(b, "(sp_poly_freeze_own_p(_t%d)", tv);
  for (int k = 0; k < c->nclasses; k++) {
    const char *root = c->classes[k].instantiated ? comp_super_builtin_root(c, k, NULL) : NULL;
    if (root && (sp_streq(root, "Module") || sp_streq(root, "Class")))
      buf_printf(b, " || (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == %d)", tv, tv, k);
  }
  buf_puts(b, ")");
}

/* A String, an Array, a Hash or a Module that reaches the default arm of `freeze` has a freeze of its own, ahead of
   a reopened Object#freeze: the builtin's. So has an exception its cause and its backtrace. Written ahead of the
   arm's statement. */
static void emit_poly_obj_default_own_guard(Compiler *c, int id, const char *name, int argc, TyKind ret, int tv, int tr, Buf *b) {
  if (exc_state_reader(c, id, name, argc)) {
    char ev[64]; snprintf(ev, sizeof ev, "sp_poly_exc_acc(_t%d, \"%s\")", tv, name);
    buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.v.p && (_t%d.cls_id == SP_BUILTIN_EXCEPTION || sp_is_exc_subclass_cls(_t%d.cls_id))) { _t%d = ",
               tv, tv, tv, tv, tr);
    plan_put_result(c, id, ret, ev, b);
    buf_puts(b, "; break; } ");
    return;
  }
  if (argc != 0 || !sp_streq(name, "freeze")) return;
  buf_puts(b, "if ("); emit_freeze_own_test(c, tv, b); buf_puts(b, ") { ");
  if (ret == TY_POLY) buf_printf(b, "_t%d = sp_poly_freeze(_t%d); ", tr, tv);
  else buf_printf(b, "(void)sp_poly_freeze(_t%d); ", tv);
  buf_puts(b, "break; } ");
}

/* The Object reopening's method of the name, as a zero-argument poly
   dispatch's `default:` arm (any receiver no class arm took): through its
   proc form with the call's block, plainly, or an arity refusal. 1 when the
   arm was written. *blk_tmp0 is the hoisted block, made here when the proc
   form needs it. A class value takes the guard ahead of each form
   (emit_poly_obj_default_class_guard). */
int emit_poly_obj_default0(Compiler *c, int id, const char *name, int argc, TyKind ret, int tv, int tr,
                           int *blk_tmp0, Buf *b) {
  const NodeTable *nt = c->nt;
  int done = 0;
  { int obj_cls = comp_core_class(c, CORE_OBJECT);
    MethodLookup ml = { .def_class = -1 };
    int obj_mi = obj_cls >= 0 ? cplan_method_target(c, id, obj_cls, name, 0, &ml) : -1;
    int has_target = obj_mi >= 0 && ml.def_class == obj_cls;
    if (!has_target) {
      obj_mi = cplan_root_top_default(c, id, name);
      has_target = obj_mi >= 0;
    }
    if (has_target) {
      int has_self = c->scopes[obj_mi].class_id >= 0;
      /* A yielding one is reached with the call's block through its proc
         form: a user class's chain does not name Object, so without this
         arm an instance of it took the raise (#5101) */
      int obj_pf = (argc == 0 && c->scopes[obj_mi].yields && nt_ref(nt, id, "block") >= 0)
                   ? scope_proc_form_of(c, obj_mi) : -1;
      if (obj_pf >= 0 && c->scopes[obj_pf].nrequired != 0) obj_pf = -1;
      if (obj_pf >= 0 && (*blk_tmp0) < 0) {
        int cblk3 = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
        if (cblk3 < 0) obj_pf = -1;
        else (*blk_tmp0) = hoist_block_proc(c, cblk3);
      }
      /* (one with an optional, rest or keyword parameter takes the defaults below, as a plain method does) */
      int pf_defaults = obj_pf >= 0 && (c->scopes[obj_pf].nparams != 0 || c->scopes[obj_pf].rest_idx >= 0);
      int fill_mi = pf_defaults ? obj_pf : obj_mi;
      if (obj_pf >= 0 && !pf_defaults) {
        Buf oc; memset(&oc, 0, sizeof oc);
        buf_puts(&oc, mc_method(c, &c->scopes[obj_pf]));
        if (has_self) buf_printf(&oc, "(_t%d, _t%d)", tv, (*blk_tmp0));
        else buf_printf(&oc, "(_t%d)", (*blk_tmp0));
        TyKind pr = repr_method_ret_ty(&c->scopes[obj_pf]);
        buf_puts(b, " default: ");
        emit_poly_obj_default_class_guard(c, id, name, tv, b); emit_poly_obj_default_own_guard(c, id, name, argc, ret, tv, tr, b);
        int pconv = PC_SAME;
        if (method_is_void(&c->scopes[obj_pf])) { buf_puts(b, oc.p); pconv = PC_VOID; }
        else {
          buf_printf(b, "_t%d = ", tr);
          int so = plan_slot_oint(c, id, ret);
          if (ret == TY_POLY && pr != TY_POLY) {
            emit_boxed_ret_call(c, &c->scopes[obj_pf], oc.p, b); pconv = PC_BOX;
          }
          else if (ret != TY_POLY && pr == TY_POLY) {
            plan_put_boxed(c, so, is_scalar_ret(ret) ? ret : TY_INT, oc.p, b);
            pconv = PC_UNBOX;
          }
          else if (so && method_ret_is_oint(&c->scopes[obj_pf])) buf_puts(b, oc.p);
          else plan_put_value(c, so, ret, pr, oc.p, b);
        }
        buf_puts(b, "; break;");
        free(oc.p);
        done = 1;
        if (g_plan_check) pa_observe(PA_PROC_FORM, PA_KEY_DEFAULT, obj_mi, pr, pconv);
      }
      else if (pf_defaults || (c->scopes[obj_mi].nrequired == 0 && scope_has_callable_symbol(c, obj_mi))) {
        /* an optional parameter takes its default, spelled with the
           boxed receiver as self. What a default puts ahead of the call (a
           temp of its own, an earlier parameter it reads) is this arm's
           alone, in a block of the arm: in the statement's prelude it ran
           for a value of every class, or named a temp the prelude never
           declared. A default that reads an earlier parameter reads it
           from that parameter's temp (emit_pd_param_bind), as a direct
           call's does. */
        Scope *om = &c->scopes[fill_mi];
        Buf ob = {0}, apre = {0};
        if (has_self) buf_printf(&ob, "%s(_t%d", mc_method(c, om), tv);
        else buf_printf(&ob, "%s(", mc_method(c, om));
        { char oselfbuf[32]; snprintf(oselfbuf, sizeof oselfbuf, "_t%d", tv);
          CgSelfBind sv_sb = cg_self_bind(oselfbuf, g_cg.self.self_deref, g_cg.self.emitting_class_id);
          CgPre sv_pre = cg_pre_enter(&apre, g_indent);
          int sibling = om->nparams <= 64 && default_refs_earlier_param(c, om);
          int uid = sibling ? ++g_tmp : 0, ren_base = g_ren.n;
          char tn[64][64];
          /* (an empty rest's Array and an empty **kwrest's Hash are held
             in the arm's temps as a class arm's are) */
          if (!sibling) emit_zero_arg_defaults(c, om, has_self, &ob, &apre);
          for (int a = 0; sibling && a < om->nparams; a++) {
            Buf vb; memset(&vb, 0, sizeof vb);
            emit_arg_or_default(c, om, a, -1, &vb);
            emit_pd_param_bind(c, om, a, uid, vb.p, tn[a], sizeof tn[a]);
            free(vb.p);
          }
          if (sibling) {
            emit_pd_cell_copyback(c, om, uid, tn);
            for (int a = 0; a < om->nparams; a++) {
              if (has_self || a > 0) buf_puts(&ob, ", ");
              buf_puts(&ob, tn[a]);
            }
          }
          g_ren.n = ren_base;
          cg_pre_leave(sv_pre);
          cg_self_unbind(sv_sb); }
        if (has_self || om->nparams > 0) emit_trailing_blk_arg(c, om, id, (*blk_tmp0), &ob);
        else {
          Buf tb = {0};
          emit_trailing_blk_arg(c, om, id, (*blk_tmp0), &tb);
          if (tb.p) { buf_puts(&ob, strncmp(tb.p, ", ", 2) == 0 ? tb.p + 2 : tb.p); free(tb.p); }
        }
        buf_puts(&ob, ")");
        const char *ocall = ob.p;
        buf_puts(b, " default: ");
        emit_poly_obj_default_class_guard(c, id, name, tv, b); emit_poly_obj_default_own_guard(c, id, name, argc, ret, tv, tr, b);
        if (apre.p && apre.p[0]) { buf_puts(b, "{ "); buf_puts(b, apre.p); }
        int pconv = PC_SAME;
        if (method_is_void(&c->scopes[fill_mi])) { buf_puts(b, ocall); pconv = PC_VOID; }
        else {
          TyKind oslot = is_scalar_ret(ret) ? ret : TY_INT;
          int so = plan_slot_oint(c, id, ret);
          buf_printf(b, "_t%d = ", tr);
          if (ret == TY_POLY && c->scopes[fill_mi].ret != TY_POLY) {
            emit_boxed_ret_call(c, &c->scopes[fill_mi], ocall, b);
            pconv = PC_BOX;
          }
          else if (ret != TY_POLY && c->scopes[fill_mi].ret == TY_POLY) {
            plan_put_boxed(c, so, oslot, ocall, b);
            pconv = PC_UNBOX;
          }
          else if (so && method_ret_is_oint(&c->scopes[fill_mi])) buf_puts(b, ocall);
          else if (method_ret_is_oint(&c->scopes[fill_mi])) buf_printf(b, "%s(%s)", oint_arg(c->scopes[fill_mi].ret), ocall);
          else plan_put_value(c, so, ret, c->scopes[fill_mi].ret, ocall, b);
        }
        if (apre.p && apre.p[0]) buf_puts(b, "; }");
        buf_puts(b, "; break;");
        free(apre.p);
        free(ob.p);
        done = 1;
        if (g_plan_check) pa_observe(pf_defaults ? PA_PROC_FORM : PA_USER, PA_KEY_DEFAULT, obj_mi, repr_method_ret_ty(&c->scopes[fill_mi]), pconv);
      }
      /* ... and one that needs arguments refuses them for any receiver */
      else { char oexp[600];
        if (poly_arm_refuses_none(c, obj_mi, oexp, sizeof oexp)) {
          buf_puts(b, " default: "); emit_poly_obj_default_class_guard(c, id, name, tv, b); emit_poly_obj_default_own_guard(c, id, name, argc, ret, tv, tr, b);
          emit_poly_arity_raise(b, oexp); buf_puts(b, " break;");
          done = 1;
          if (g_plan_check) pa_observe(PA_ARITY, PA_KEY_DEFAULT, obj_mi, TY_UNKNOWN, PC_VOID);
        } }
    } }
  return done;
}

/* Does class 0 take a `case 0:` arm in call `call`'s poly dispatch of name
   with argc arguments (kwh, pos_argc, splat_a as poly_arm_count reads
   them)? The dispatch key then keeps a non-object value off it. */
int poly_key_cls0(Compiler *c, int call, const char *name, int argc, int kwh, int pos_argc, int splat_a) {
  if (argc == 0) {
    int cls0_mi = c->nclasses > 0 ? cplan_method_target(c, call, 0, name, 0, NULL) : -1;
    char cls0_exp[600];
    return ((cls0_mi >= 0 && c->scopes[cls0_mi].nrequired == 0) ||
            /* an arm refusing no arguments raises, and is a `case 0:` all the same */
            poly_arm_refuses_none(c, cls0_mi, cls0_exp, sizeof cls0_exp) ||
            (c->nclasses > 0 && call_attr_target(c, call, 0, name, CT_ATTR, NULL))) &&
           c->nclasses > 0 &&
           (c->classes[0].instantiated || class_is_prim_reopen(c, 0));
  }
  int cls0_mi2 = c->nclasses > 0 ? cplan_method_target(c, call, 0, name, 0, NULL) : -1;
  int cls0_cand2 = cls0_mi2 >= 0 &&
                   (c->classes[0].instantiated || class_is_prim_reopen(c, 0));
  if (cls0_cand2) {
    /* the same widened arity as the candidate count: a keyword hash
       funds the declared keyword params it names (#4205) */
    /* an arm refusing the count raises, and is a `case 0:` all the same */
    char exp0[600];
    cls0_cand2 = poly_arm_count(c, &c->scopes[cls0_mi2], kwh, pos_argc, splat_a,
                                exp0, sizeof exp0) != 0;
  }
  /* A Struct's builtin `[]=` has no method scope but takes a `case 0:` all
     the same (cplan_struct_aset). A boxed String, whose cls_id is 0 too,
     entered it and had the member written into its bytes. */
  if (!cls0_cand2 && c->nclasses > 0 && kwh < 0 && splat_a < 0)
    cls0_cand2 = cplan_struct_aset(c, 0, name, argc);
  /* An attr_reader on class 0 also takes a `case 0:` arm (for its arity check)
     even when argc > 0; guard the switch key so boxed scalars do not alias it. */
  if (!cls0_cand2 && c->nclasses > 0 &&
      (c->classes[0].instantiated || class_is_prim_reopen(c, 0)) &&
      call_attr_target(c, call, 0, name, CT_ATTR, NULL))
    cls0_cand2 = 1;
  return cls0_cand2;
}

/* Does a primitive reopening (String, Integer, ...) take an arm in that
   dispatch of call `call`? The key then maps a runtime tag to its class
   (#4219). */
int poly_key_prim(Compiler *c, int call, const char *name, int argc, int kwh, int pos_argc, int splat_a) {
  /* a reopening without the method takes no arm: only one of the name's
     candidates (a class whose chain has the method or a reader,
     comp_poly_candidates), asked of the primitive reopenings alone, which
     are few, where every candidate of the name was asked (#10546) */
  IMEMO_DEP_GLOBAL();   /* (the candidates are read over every class) */
  int npk = 0;
  const int *pks = comp_prim_reopen_classes(c, &npk);
  for (int ki = 0; ki < npk; ki++) {
    int k = pks[ki];
    if (!call_answers(c, -1, k, name, 0, NULL)) continue;
    int pmi = cplan_method_target(c, call, k, name, 0, NULL);
    char pexp[600];
    if (pmi < 0) continue;
    int fits = argc == 0 ? c->scopes[pmi].nrequired == 0 || poly_arm_refuses_none(c, pmi, pexp, sizeof pexp)
                         : poly_arm_count(c, &c->scopes[pmi], kwh, pos_argc, splat_a, pexp, sizeof pexp) != 0;
    if (fits && (scope_has_callable_symbol(c, pmi) || scope_needs_proc_form(c, pmi))) return 1;
  }
  return 0;
}

/* The tag pre-arms of a zero-argument poly dispatch: the if-chain ahead of
   its cls_id switch, for a builtin value (a String, a Symbol, a class, an
   IO, a container) whose method shares its name with a user class's. Each
   writes `if (<tag test>) <result>; else `. */

/* Does the program give Hash (`hash` set) or Array, or one of its
   subclasses, its own method `name`: a reopen's def, or a module it
   includes or prepends? A reopen's def that calls super is left out: its
   super does not reach the builtin method on this path, so the helper
   answers it as before. */
/* Which boxed values of the kind (a Hash, `hash`, or an Array) a method of
   the program answers `name` for: 1 a plain one (the reopened class's own
   def, or a module it includes or prepends), 2 a subclass's instance; OR'd.
   The subclasses with a method of their own go into `subs`. */
static int poly_builtin_kind_owns(Compiler *c, int id, int hash, const char *name, int *subs, int *nsubs) {
  int bci = comp_core_class(c, hash ? CORE_HASH : CORE_ARRAY), own = 0;
  *nsubs = 0;
  for (int k = 0; k < c->nclasses; k++) {
    int a = k;
    for (int hops = 0; bci >= 0 && a >= 0 && a != bci && hops < c->nclasses; hops++) a = c->classes[a].parent;
    /* a subclass is boxed as its builtin (ary_root), its root a Hash or an Array */
    int sub = c->classes[k].ary_root > 0 && !comp_ary_is_str(c, k) && !comp_ary_is_time(c, k) && !comp_ary_is_range(c, k) &&
              !comp_ary_is_hash(c, k) == !hash;
    if ((bci < 0 || a != bci) && !sub) continue;
    MethodLookup ml; memset(&ml, 0, sizeof ml); ml.def_class = -1;
    int mi = cplan_method_target(c, id, k, name, 0, &ml);
    if (mi < 0) continue;
    if (bci >= 0 && ml.def_class == bci && scope_calls_super(c, mi)) continue;
    if (k == bci) own |= 1;
    else if (*nsubs < 16) { own |= 2; subs[(*nsubs)++] = k; }
    else own |= 1;  /* (too many to list: every value takes the switch) */
  }
  return own;
}

void emit_poly_prearms0(Compiler *c, int id, const char *name, const PolySpecials0 *ps, TyKind ret,
                        int tv, int tr, Buf *b) {
  const NodeTable *nt = c->nt;
  int argc = 0;
  enum {
    P0_NONE = 0, P0_COUNT, P0_SIZE, P0_NAME, P0_PUTS, P0_GETBYTE,
    P0_REDUCE, P0_CHR, P0_SPLIT
  };
  static const PolyNameArm k_pre0[] = {
    {"count", P0_COUNT, NULL, 0}, {"size", P0_SIZE, NULL, 0}, {"name", P0_NAME, NULL, 0},
    {"puts", P0_PUTS, NULL, 0}, {"getbyte", P0_GETBYTE, NULL, 0}, {"chr", P0_CHR, NULL, 0},
    {"split", P0_SPLIT, NULL, 0}, {"sum", P0_REDUCE, "sp_poly_sum", 0}, {"min", P0_REDUCE, "sp_poly_min", 1},
    {"max", P0_REDUCE, "sp_poly_max", 0}, {"first", P0_REDUCE, "sp_poly_first", 0}, {"last", P0_REDUCE, "sp_poly_last", 0},
  };
  const PolyNameArm *pa = POLY_NAME_FIND(k_pre0, name);
  int pop = pa ? pa->op : P0_NONE;
  int is_lengthlike = ps->lengthlike, is_empty = ps->empty, is_class_named = ps->class_named;
  int is_class_reflect = ps->class_reflect, is_ostruct = ps->ostruct, is_poly_to_a = ps->poly_to_a;
  int is_io_rewind = ps->io_rewind;
  int sci = comp_core_class(c, CORE_STRING);
  int str_reopen_owns = sci >= 0 && cplan_has_method(c, id, sci, name, 0);
  /* When the dispatch result feeds a poly context, tr is sp_RbVal, so the
     length-like answer is boxed */
  /* ...and an oint result slot (plan_slot_oint) takes it lifted */
  int lso = ret == TY_INT && plan_slot_oint(c, id, ret);
  const char *bopen = (ret == TY_POLY) ? "sp_box_int(" : lso ? "sp_oint_of(" : "";
  const char *bclose = (ret == TY_POLY || lso) ? ")" : "";
  const char *ebopen = (ret == TY_POLY) ? "sp_box_bool(" : "";
  const char *ebclose = (ret == TY_POLY) ? ")" : "";
  /* string/symbol-tagged poly values answer length/size directly */
  if (is_lengthlike) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_LEN, -1, TY_UNKNOWN, PC_SAME);
    if (pop == P0_COUNT) {
      /* ...but not count: String#count needs the characters to count, so
         sp_poly_count raises its ArgumentError here, ahead of an Object or
         Kernel count the program defines. A String reopening's own count
         takes its arm below instead, and so does a Symbol, which has no
         count of its own. */
      MethodLookup ml = { .def_class = -1 };
      int sci = comp_core_class(c, CORE_STRING);
      int str_own = sci >= 0 && cplan_method_target(c, id, sci, name, 0, &ml) >= 0 && ml.def_class == sci;
      if (!str_own) {
        buf_puts(b, "if (");
        emit_str_kind_test(c, name, STROWN_PUBLIC, b, "_t%d", tv);
        buf_printf(b, ") _t%d = %ssp_poly_count(_t%d)%s; else ", tr, bopen, tv, bclose);
      }
    } else {
      buf_printf(b, "if (_t%d.tag == SP_TAG_SYM) _t%d = %ssp_str_length(sp_sym_to_s((sp_sym)_t%d.v.i))%s; else ", tv, tr, bopen, tv, bclose);
      if (!str_reopen_owns) {
        buf_puts(b, "if (");
        emit_str_kind_test(c, name, STROWN_PUBLIC, b, "_t%d", tv);
        buf_printf(b, ") _t%d = %s(sp_int)sp_str_length(sp_rbval_string_bytes(_t%d))%s; else ", tr, bopen, tv, bclose);
      }
    }
  }
  if (is_lengthlike) {
    /* A handle answers File#size through the runtime's own dispatch,
       which knows whether it is a File (fstat) or an IO (CRuby's
       NoMethodError). This chain is built when a user class owns the
       name too, and its default arm raised for the File the same
       program keeps beside those objects in one Hash (#4734). */
    if (pop == P0_SIZE) {
      /* sp_poly_size answers an sp_oint: boxed with its nil, bare into an
         oint slot, unwrapped (TypeError for nil) into a plain one */
      const char *so = ret == TY_POLY ? "sp_box_oint(" : plan_slot_oint(c, id, ret) ? "(" : "sp_oint_arg(";
      CplanIOArms io = cplan_io_arms(c, id, name, IO_BOXED_CALL);
      buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_IO", tv, tv);
      if (io.npick) {
        buf_puts(b, " && ");
        emit_io_pick(c, tv, &io, b);
        buf_puts(b, " == SP_IO_PICK_MISS");
      }
      free(io.arm);
      buf_printf(b, ") _t%d = %ssp_poly_size(_t%d)); else ", tr, so, tv);
    }
  }
  /* a string/symbol-tagged poly value answers empty? directly (#1438) */
  if (is_empty) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_EMPTY, -1, TY_UNKNOWN, PC_SAME);
    if (!str_reopen_owns) {
      buf_puts(b, "if (");
      emit_str_kind_test(c, name, STROWN_PUBLIC, b, "_t%d", tv);
      buf_printf(b, ") _t%d = %ssp_str_length(sp_rbval_string_bytes(_t%d)) == 0%s; else ", tr, ebopen, tv, ebclose);
    }
    buf_printf(b, "if (_t%d.tag == SP_TAG_SYM) _t%d = %sstrlen(sp_sym_to_s((sp_sym)_t%d.v.i)) == 0%s; else ", tv, tr, ebopen, tv, ebclose);
  }
  /* a class-tagged poly value answers its name: `Base.subclasses` and
     `#ancestors` hand back boxed classes, so `.map { |c| c.name }` reaches
     here (#2656). The tag is checked ahead of the cls_id switch, because a
     boxed class carries the CLASS's id and would otherwise alias that
     user class's arm. Declined when a user class defines the method --
     then a user object is the likelier receiver and it must win. */
  const char *hopen = "", *hclose = "";
  if (is_class_named) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_CLASS_NAMED, -1, TY_UNKNOWN, PC_SAME);
    const char *sbopen = (ret == TY_POLY) ? "sp_box_str_new(" : hopen;
    const char *sbclose = (ret == TY_POLY) ? ")" : hclose;
    /* a boxed class's #name is the interned frozen String the typed
       forms answer (sp_str_frozen_name, which emit_call wraps around
       those), as the Encoding and Symbol arms below intern theirs; its
       to_s and inspect are not frozen */
    int fzn = pop == P0_NAME;
    /* A Class.new class answers its name only once a constant names it: nil
       before, its display form for to_s and inspect (sp_class_val_display). */
    if ((c->has_anonymous_classes || comp_has_sclass_values(c) || comp_has_anon_struct_class(c)) && fzn)
      buf_printf(b, "if (_t%d.tag == SP_TAG_CLASS) { const char *_cn%d = sp_class_name_or_nil(sp_unbox_class(_t%d)); "
                    "_t%d = _cn%d ? %ssp_str_frozen_name(_cn%d)%s : %s; } else ",
                 tv, tv, tv, tr, tv, sbopen, tv, sbclose, ret == TY_POLY ? "sp_box_nil()" : "NULL");
    else if (!fzn && ret == TY_POLY)
      buf_printf(b, "if (_t%d.tag == SP_TAG_CLASS) _t%d = SP_SEBOX(sp_String_from_cstr(%s(_t%d))); else ",
                 tv, tr, c->has_anonymous_classes ? "sp_class_val_display" : "sp_class_val_name", tv);
    else
      buf_printf(b, "if (_t%d.tag == SP_TAG_CLASS) _t%d = %s%s%s(_t%d)%s%s; else ",
                 tv, tr, sbopen, fzn ? "sp_str_frozen_name(" : "",
                 c->has_anonymous_classes ? "sp_class_val_display" : "sp_class_val_name", tv, fzn ? ")" : "", sbclose);
    /* `name` on an Encoding (always carried boxed) and on a Symbol: a
       frozen String, as CRuby answers and as the typed Symbol#name does */
    if (fzn)
      buf_printf(b, "if (_t%d.tag == SP_TAG_ENCODING) _t%d = %ssp_str_frozen_name(_t%d.v.s)%s; "
                    "else if (_t%d.tag == SP_TAG_SYM) "
                    "_t%d = %ssp_sym_name_str((sp_sym)_t%d.v.i)%s; else ",
                 tv, tr, sbopen, tv, sbclose, tv, tr, sbopen, tv, sbclose);
  }
  /* A class of the program defining name declines the arms above, but
     an Encoding's and a Symbol's are guarded on a tag no object carries:
     they stand beside the program's arm (`instance_methods(false).each
     { |m| m.name }` in a program with a name of its own) */
  else if (pop == P0_NAME && (ret == TY_POLY || ret == TY_STRING)) {
    const char *sbopen = (ret == TY_POLY) ? "sp_box_str_new(" : hopen;
    const char *sbclose = (ret == TY_POLY) ? ")" : hclose;
    buf_printf(b, "if (_t%d.tag == SP_TAG_ENCODING) _t%d = %ssp_str_frozen_name(_t%d.v.s)%s; "
                  "else if (_t%d.tag == SP_TAG_SYM) "
                  "_t%d = %ssp_sym_name_str((sp_sym)_t%d.v.i)%s; else ",
               tv, tr, sbopen, tv, sbclose, tv, tr, sbopen, tv, sbclose);
  }
  if (is_class_reflect) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_CLASS_REFLECT, -1, TY_UNKNOWN, PC_SAME);
    const PolyNameArm *cr = poly_cls_reflect_find(name);
    /* sp_class_superclass only knows the user chain; a builtin class needs
       sp_builtin_superclass, exactly as the typed arm does. allocate and
       keyword_init? answer a boxed value already. */
    int boxed_ans = cr && (cr->flag & PCR_BOXED);
    const char *cbo = (ret == TY_POLY && !boxed_ans)
                        ? ((!cr || !cr->fn) ? "sp_box_class(" : (cr->flag & PCR_BOOL) ? "sp_box_bool(" : "sp_box_poly_array(")
                        : "";
    const char *cbc = (ret == TY_POLY && !boxed_ans) ? ")" : "";
    if (ps->class_reflect_cls_only)
      buf_printf(b, "if (_t%d.tag == SP_TAG_CLASS && !sp_class_is_module_val(sp_unbox_class(_t%d))) _t%d = %s", tv, tv, tr, cbo);
    else if (cr && (cr->flag & PCR_REC_TEST)) {
      buf_puts(b, "if (");
      emit_cls_record_test(c, id, name, tv, b);
      buf_printf(b, ") _t%d = %s", tr, cbo);
    }
    else
      buf_printf(b, "if (_t%d.tag == SP_TAG_CLASS) _t%d = %s", tv, tr, cbo);
    /* (a boxed answer taken into a typed result: the slot the program's own arms give, `def allocate = :pool`
       beside a `def self.allocate`, as the other arms' answers are taken) */
    if (cr && cr->fn && boxed_ans && ret != TY_POLY) {
      Buf ans; memset(&ans, 0, sizeof ans);
      buf_printf(&ans, (cr->flag & PCR_UNBOX_CLS) ? "%s(sp_unbox_class(_t%d))" : "%s(_t%d)", cr->fn, tv);
      plan_put_boxed(c, plan_slot_oint(c, id, ret), ret, ans.p, b);
      free(ans.p);
    }
    else if (cr && cr->fn)
      buf_printf(b, (cr->flag & PCR_UNBOX_CLS) ? "%s(sp_unbox_class(_t%d))" : "%s(_t%d)", cr->fn, tv);
    else {
      emit_boxed_superclass(c, tv, !ps->class_reflect_cls_only, b);
    }
    buf_printf(b, "%s; else ", cbc);
  }
  /* an OpenStruct answers ANY reader with its member value; checked ahead of
     the cls_id switch since its id is a builtin, not a user class (#3197). */
  if (is_ostruct) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_OSTRUCT, -1, TY_UNKNOWN, PC_SAME);
    /* the member the program named: a call renamed to a builtin's own name
       (grapheme_clusters to chars, an alias to its reader) keeps the name it
       was written with (cplan_call_name), whatever its length */
    Buf osget; memset(&osget, 0, sizeof osget);
    buf_printf(&osget, "sp_OpenStruct_get((sp_OpenStruct *)_t%d.v.p, sp_sym_intern(\"%s\"))",
               tv, cplan_call_name(nt, id));
    buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_OPENSTRUCT) _t%d = ",
               tv, tv, tr);
    if (ret == TY_POLY) buf_puts(b, osget.p);
    /* the result slot is user-typed (#3264): an Integer or Float one that
       holds nil (an oint) takes the member with its nil, as the other arms'
       answers are taken */
    else plan_put_boxed(c, plan_slot_oint(c, id, ret), ret, osget.p, b);
    free(osget.p);
    buf_puts(b, "; else ");
  }
  /* to_a on a runtime builtin hash/array: pair-array via the boxed
     converter (#3278) */
  if (is_poly_to_a) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_TO_A, -1, TY_UNKNOWN, PC_SAME);
    buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && (sp_poly_is_hash_kind(_t%d.cls_id)"
                  " || sp_poly_is_array_kind(_t%d.cls_id)",
               tv, tv, tv);
    if (!range_redefines(c, id, name))
      buf_printf(b, " || _t%d.cls_id == SP_BUILTIN_RANGE || _t%d.cls_id == SP_BUILTIN_STR_RANGE", tv, tv);
    buf_puts(b, ")");
    emit_arysub_own_name_exclusions(c, id, name, b, tv);
    buf_printf(b, ") { _t%d = ", tr);
    /* (an Array answered boxed is itself, as for the call without a dispatch; an Array subclass's to_a is a new
       Array) */
    if (ret == TY_POLY) {
      buf_printf(b, "sp_poly_is_array_kind(_t%d.cls_id)", tv);
      if (program_has_arysub(c)) buf_printf(b, " && sp_bsub_cls_of(_t%d) < 0", tv);
      buf_printf(b, " ? _t%d : sp_box_poly_array(sp_enum_items_from(_t%d))", tv, tv);
    }
    else buf_printf(b, "sp_poly_to_a_arr(_t%d)", tv);
    buf_puts(b, "; }\nelse ");
    /* an Enumerator materializes through its own reader (#3624) */
    buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_ENUMERATOR) { _t%d = ",
               tv, tv, tr);
    if (ret == TY_POLY)
      buf_printf(b, "sp_box_poly_array(sp_Enumerator_to_a((sp_Enumerator *)_t%d.v.p))", tv);
    else buf_printf(b, "sp_Enumerator_to_a((sp_Enumerator *)_t%d.v.p)", tv);
    buf_puts(b, "; }\nelse ");
  }
  /* rewind on a runtime IO / StringIO stream (#3257); value is the seed
     (rewind's return is rarely consumed through a poly union) */
  if (is_io_rewind) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_IO_REWIND, -1, TY_UNKNOWN, PC_SAME);
    /* a stream answers its 0 where the result is boxed */
    buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_IO)"
                  " { sp_int _rw = sp_File_rewind((sp_File *)_t%d.v.p);", tv, tv, tv);
    if (ret == TY_POLY) buf_printf(b, " _t%d = sp_box_int(_rw);", tr);
    else if (ret == TY_INT) buf_printf(b, " _t%d = _rw;", tr);
    buf_puts(b, " (void)_rw; }\nelse ");
    /* a Dir also rewinds and answers its own handle, where the program can
       make one */
    if (an_program_makes_dir(c)) {
      buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_DIR)"
                    " { sp_Dir_rewind((sp_Dir *)_t%d.v.p);", tv, tv, tv);
      if (ret == TY_POLY) buf_printf(b, " _t%d = _t%d;", tr, tv);
      buf_puts(b, " }\nelse ");
    }
    /* an Enumerator rewinds, and answers itself where the result is boxed */
    buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_ENUMERATOR)"
                  " { sp_Enumerator_rewind((sp_Enumerator *)_t%d.v.p);", tv, tv, tv);
    if (ret == TY_POLY) buf_printf(b, " _t%d = _t%d;", tr, tv);
    buf_puts(b, " }\nelse ");
    int sio_cid3 = comp_core_class(c, CORE_STRINGIO);
    if (sio_cid3 >= 0)
    {
      buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == %d)"
                    " { sp_int _rw = sp_StringIO_rewind((sp_StringIO *)_t%d.v.p);",
                 tv, tv, sio_cid3, tv);
      if (ret == TY_POLY) buf_printf(b, " _t%d = sp_box_int(_rw);", tr);
      else if (ret == TY_INT) buf_printf(b, " _t%d = _rw;", tr);
      buf_puts(b, " (void)_rw; }\nelse ");
    }
  }
  /* A zero-arg IO method whose name a user class ALSO owns. The cls_id
     switch below carries an arm per user class only, so an `@io` that
     holds a Socket here and a plain object there left the real stream at
     the NoMethodError default (#4341): `def close; @io.close; end` on a
     wrapper reported `close` as undefined for the Socket. Guarded on
     SP_BUILTIN_IO, which no user-class arm can alias, so an object still
     takes its own arm -- the same shape the rewind pre-arm above uses.
     `close` leaves the seed alone: nil is what it answers. */
  if (argc == 0 && nt_ref(nt, id, "block") < 0) {
    /* the readers answer what the typed receiver's arms answer: gets and
       getc a nil-able String (NULL boxes to nil), getbyte an Integer or
       nil (an oint), readline/readchar/readbyte raise EOFError */
    const BuiltinZeroOp *io_op = bop_zero_find(TY_IO, name);
    /* a stat handle's readers (boxed_stat_reader: mtime, atime, ftype),
       rendered through their TY_IO rows, which also hold that a File handle
       has no ftype (sp_stat_extended_recv): the row gives the answer's kind.
       It is one arm of the dispatch, which records nothing for it, as the
       hand-written arm before it did not (emit_builtin_op_arm_text) */
    const BuiltinOp *sop = boxed_stat_reader(name) ? bop_find(TY_IO, name, 0, 0) : NULL;
    TyKind res = sop ? bop_native_result(sop, TY_IO) : TY_UNKNOWN;
    if (sop && (ret == TY_POLY || ret == res)) {
      Buf sb = {0};
      char sr[48];
      snprintf(sr, sizeof sr, "((sp_File *)_t%d.v.p)", tv);
      if (emit_builtin_op_arm_text(c, id, nt_ref(nt, id, "receiver"), TY_IO, name, sr, 0, &sb)) {
        buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_IO) { _t%d = ", tv, tv, tr);
        if (ret == TY_POLY) emit_boxed_text(c, res, sb.p, b);
        else buf_puts(b, sb.p);
        buf_puts(b, "; }\nelse ");
      }
      free(sb.p);
    }
    /* a bare puts writes the newline and answers nil (#6158) */
    if (pop == P0_PUTS) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_IO_PUTS, -1, TY_UNKNOWN, PC_SAME);
      buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_IO) { "
                    "sp_File_puts((sp_File *)_t%d.v.p, \"\"); ", tv, tv, tv);
      if (ret == TY_POLY) buf_printf(b, "_t%d = sp_box_nil(); ", tr);
      buf_puts(b, "}\nelse ");
    }
    if (io_op) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_IOZ, -1, TY_UNKNOWN, PC_SAME);
      char ioex[128];
      snprintf(ioex, sizeof ioex, "%s((sp_File *)_t%d.v.p%s)", io_op->fn, tv,
               io_op->tail);
      buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_IO) { ",
                 tv, tv);
      TyKind res = io_op->result;
      /* the value only lands when the result slot can hold it: poly boxes
         it, an exactly matching concrete slot takes it raw, anything else
         keeps the call for its effect and leaves the seed */
      if (ret == TY_POLY && pop == P0_GETBYTE)
        buf_printf(b, "_t%d = sp_box_oint(%s)", tr, ioex);
      else if (ret == TY_POLY && res != TY_VOID) {
        buf_printf(b, "_t%d = ", tr);
        emit_boxed_text(c, res, ioex, b);
      }
      /* an oint slot (lso) takes a never-nil answer lifted; getbyte's
         answer is an oint already */
      else if (lso && ret == res && pop != P0_GETBYTE)
        buf_printf(b, "_t%d = sp_oint_of(%s)", tr, ioex);
      else if (ret == res && res != TY_VOID)
        buf_printf(b, "_t%d = %s", tr, ioex);
      else buf_puts(b, ioex);
      buf_puts(b, "; }\nelse ");
    }
  }
  /* A zero-arg CONTAINER reduction whose name a user class also owns
     (`TreeNode#sum` next to a real Array's). The switch below covers
     SP_TAG_OBJ user classes only, so an Array receiver fell through to the
     NoMethodError default. Runtime-guarded on the container kinds, so a
     user object still takes its own arm. */
  if (argc == 0 && nt_ref(nt, id, "block") < 0 && pop == P0_REDUCE) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_REDUCE, -1, TY_UNKNOWN, PC_SAME);
    char cex[96];
    snprintf(cex, sizeof cex, "%s(_t%d)", pa->fn, tv);
    /* Time#min is the MINUTE, and sp_poly_min answers it. A boxed Time
       is neither an array nor a hash kind, so without this arm it fell
       past the guard into the user-class switch and raised
       NoMethodError -- the second symptom of #4192, reached only when
       some user class happens to define `min`. A boxed Range is in the
       same position for all five names: the helpers own it (Range#sum
       always did; min/max/first/last since #4192's follow-up), so it
       must not fall into the user switch either. */
    char tg[128];
    /* (a Range whose class in the program answers the name takes the switch too) */
    int tn = range_redefines(c, id, name) ? (tg[0] = 0, 0)
           : snprintf(tg, sizeof tg, " || _t%d.cls_id == SP_BUILTIN_RANGE || _t%d.cls_id == SP_BUILTIN_STR_RANGE", tv, tv);
    if (pa->flag)
      snprintf(tg + tn, sizeof tg - (size_t)tn,
               " || _t%d.cls_id == SP_BUILTIN_TIME", tv);
    /* A Hash (an Array) whose class in the program answers the name --
       a reopen's own def, or a module it includes or prepends, which
       comes ahead of Enumerable -- takes the switch below, where that
       method has its arm. The guard took every Hash to the helper, and
       sp_poly_last raised NoMethodError for `class Hash; include M; end`
       with M#last; sp_poly_first answered Enumerable#first over M's.
       A subclass of either that has the name takes the switch for its
       own instances. */
    int hsubs[16], nhsubs, asubs[16], nasubs;
    int hash_own = poly_builtin_kind_owns(c, id, 1, name, hsubs, &nhsubs);
    int ary_own = poly_builtin_kind_owns(c, id, 0, name, asubs, &nasubs);
    buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && (0", tv);
    /* (only the instances of a subclass with its own method leave the
       helper: in the switch, a plain one or a subclass that inherits
       the reopening's def that calls super reached Object's method) */
    for (int h = 0; h < 2; h++) {
      int own = h ? hash_own : ary_own;
      const char *kind = h ? "sp_poly_is_hash_kind" : "sp_poly_is_array_kind";
      if (!own) buf_printf(b, " || %s(_t%d.cls_id)", kind, tv);
      else if (!(own & 1)) {
        /* (a subclass that only inherits the reopening's def keeps the
           helper too) */
        const int *subs = h ? hsubs : asubs; int ns = h ? nhsubs : nasubs;
        buf_printf(b, " || (%s(_t%d.cls_id) && ({ int _bs = sp_bsub_cls_fn ? sp_bsub_cls_fn(_t%d) : -1; 1", kind, tv, tv);
        for (int q = 0; q < ns; q++) buf_printf(b, " && _bs != %d", subs[q]);
        buf_puts(b, "; }))");
      }
    }
    buf_printf(b, "%s)) { _t%d = ", tg, tr);
    plan_put_result(c, id, ret, cex, b);
    buf_puts(b, "; }\nelse ");
  }
  /* A zero-arg String transform whose name a user class ALSO owns. The
     poly String shortcuts decline to this dispatch so a Struct member or
     attr_reader called `upcase` answers the member rather than the upcased
     #inspect of the object holding it (#3364, #3380) -- but the cls_id
     switch below only covers SP_TAG_OBJ, so a genuine String receiver then
     fell through to the seed (nil, or 0 for #bytes). Same tag pre-arm the
     `[]` and #include? cases above use: String at run time takes the
     String method, an object takes its member. */
  /* ... unless the program REOPENED String with that very name, in which
     case the String arm below (case 0 / the reopen's own method) is the
     answer and this shortcut would take it away: `class String; def
     upcase; "nope"; end` has to reach "nope" for a run-time-typed
     receiver too, the way it now does for a concrete one. */
  if (argc == 0 && !str_reopen_owns) {
    const BuiltinZeroOp *str_op = bop_zero_find(TY_STRING, name);
    /* The result has to fit the slot the dispatch assigns into. */
    if (str_op && (ret == TY_POLY || ret == str_op->result)) {
      /* #chr is Integer#chr on an int tag: stringifying first turns
         65.chr into "65".chr == "6" (#3328). */
      if (pop == P0_CHR) {
        if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_INT_CHR, -1, TY_UNKNOWN, PC_SAME);
        buf_printf(b, "if (_t%d.tag == SP_TAG_INT) { _t%d = ", tv, tr);
        if (ret == TY_STRING) buf_printf(b, "sp_int_chr(_t%d.v.i)", tv);
        else buf_printf(b, "sp_box_str_fresh(sp_int_chr(_t%d.v.i))", tv);
        buf_puts(b, "; }\nelse ");
      }
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_STRT, -1, TY_UNKNOWN, PC_SAME);
      buf_puts(b, "if ("); emit_str_kind_test(c, name, STROWN_PUBLIC, b, "_t%d", tv);
      buf_printf(b, ") { _t%d = ", tr);
      if (ret != TY_POLY) buf_printf(b, "%s(sp_rbval_string_bytes(_t%d))", str_op->fn, tv);
      else if (str_op->result == TY_INT_ARRAY) buf_printf(b, "sp_box_int_array(%s(sp_rbval_string_bytes(_t%d)))", str_op->fn, tv);
      else if (str_op->result == TY_STR_ARRAY) buf_printf(b, "sp_box_str_array(%s(sp_rbval_string_bytes(_t%d)))", str_op->fn, tv);
      else buf_printf(b, "sp_box_str_new(%s(sp_rbval_string_bytes(_t%d)))", str_op->fn, tv);
      buf_puts(b, "; }\nelse ");
    }
    /* #split is the same shape but answers an ARRAY, so it needs the slot
       conversion the table above cannot express: a user class owning
       `split` (Pathname does) turned `str.split.join(" ")` into a switch
       with no String arm, and the NULL that fell out joined to "" (#3394). */
    if (pop == P0_SPLIT &&
        (ret == TY_STR_ARRAY || ret == TY_POLY_ARRAY || ret == TY_POLY)) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_SPLIT, -1, TY_UNKNOWN, PC_SAME);
      buf_puts(b, "if ("); emit_str_kind_test(c, name, STROWN_PUBLIC, b, "_t%d", tv);
      buf_printf(b, ") { _t%d = ", tr);
      if (ret == TY_STR_ARRAY) buf_printf(b, "sp_str_split_ws(sp_rbval_string_bytes(_t%d))", tv);
      else if (ret == TY_POLY_ARRAY) buf_printf(b, "sp_StrArray_to_poly_fmt(sp_str_split_ws(sp_rbval_string_bytes(_t%d)))", tv);
      else buf_printf(b, "sp_box_str_array(sp_str_split_ws(sp_rbval_string_bytes(_t%d)))", tv);
      buf_puts(b, "; }\nelse ");
    }
  }
}

/* The proc a boxed callable's pre-arm hands an invocation with a
   block (the dispatch's own, `have`, or one built here), or -1 */
static int callable_prearm_blk(Compiler *c, int id, const char *name, int have) {
  if (!name || !is_call_or_yield(name) || nt_ref(c->nt, id, "block") < 0) return have;
  return poly_call_blk_proc(c, id, have);
}

int emit_poly_dispatch_block(Compiler *c, int id, const char *name, int zero_arg, int callable_shape, Buf *b) {
  const NodeTable *nt = c->nt;
  Buf block;
  memset(&block, 0, sizeof block);
  Buf *outer = g_pre;
  g_pre = &block;
  /* class 0 emits a `case 0:` arm here when it defines/inherits the method
     with its arity satisfied (or exposes it as a reader); guard the key so a
     boxed scalar (cls_id 0) cannot alias it (issue #1576). */
  /* A candidate whose method takes `&blk` needs the call's block passed
     to it. Materialize the proc ONCE, ahead of the switch, and hand the
     same temp to every arm -- only one arm runs, and building it per arm
     would allocate a proc per candidate class (#3399). Mirrors the
     class-method cascade, which already does this. */
  int blk_tmp = -1;
  { int cblk = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
    if (cblk >= 0 || (nt_ref(nt, id, "block") >= 0 && g_cg.yield.proc_ref)) {
      int npc = 0;
      const PolyCand *pc = comp_poly_candidates(c, name, &npc);   /* (#4966) */
      for (int ki = 0; ki < npc && blk_tmp < 0; ki++) {
        int k = pc[ki].cls;
        /* a reopened builtin (Hash, Array, String...) is never `.new`ed, and its arm runs too */
        if (!c->classes[k].instantiated && !class_is_prim_reopen(c, k)) continue;
        int mi = zero_arg ? pc[ki].mi : cplan_method_target(c, id, k, name, 0, NULL);
        if (mi < 0) continue;
        Scope *cm = &c->scopes[mi];
        /* a yielding candidate is reachable through its proc form; a reopened builtin's arm calls the proc form
           it has whether or not reachability has reached it yet (a version entry's, which the guard of a prepend
           over it makes: emit_poly_user_arm) */
        int pf_arm = class_is_prim_reopen(c, k) && scope_proc_form_of(c, mi) >= 0;
        if (!scope_has_callable_symbol(c, mi) && !scope_needs_proc_form(c, mi) && !pf_arm) continue;
        if ((cm->blk_param && cm->blk_param[0] && !cm->yields) ||
            scope_needs_proc_form(c, mi) || pf_arm) {
          /* `&blk` that survived the forwarding resolution names a REAL
             proc (this function's own block param), not a literal to
             materialize: write the proc expression itself. */
          blk_tmp = hoist_dispatch_blk_proc(c, id, cblk);
        }
      }
    }
    /* The builtin and Enumerable fallback can use a zero-arg call's block
       even when every user arm ignores it. Stage the same Proc for both. */
    if (zero_arg && blk_tmp < 0 && poly_blk_prearm_name(name))
      blk_tmp = hoist_dispatch_blk_proc(c, id, cblk);
  }
  if (callable_shape) blk_tmp = callable_prearm_blk(c, id, name, blk_tmp);
  g_pre = outer;
  buf_drain_to(&block, b);
  return blk_tmp;
}

/* Is instance of class k walked over its members where a boxed receiver's `name` takes a block: a Struct with no
   method of the program's for the name, and, but for Struct's own select and filter, no #each of its own? */
int poly_struct_walks(Compiler *c, int id, int k, const char *name) {
  static const char *const walks[] = { "map", "collect", "select", "filter", "find_all", "reject", "sort_by", NULL };
  const ClassInfo *ci = &c->classes[k];
  if (!name || !str_in(name, walks) || !ci->is_struct || ci->is_data || !ci->instantiated) return 0;
  /* (a method or a member of the name is the class's own) */
  if (call_answers(c, id, k, name, 0, NULL)) return 0;
  /* (an undefined or non-public name raises, as the default arm does) */
  CplanPresence own;
  cplan_table_presence(c, k, 0, name, &own);
  if (own.undef || own.vis != SP_VIS_PUBLIC) return 0;
  static const char *const reopened[] = { "Struct", "Enumerable" };
  for (int i = 0; i < 2; i++) {
    int m = comp_builtin_class_named(c, reopened[i]);
    if (m >= 0 && call_answers(c, id, m, name, 0, NULL)) return 0;
  }
  if (sp_streq(name, "select") || sp_streq(name, "filter")) return 1;
  /* (the `each` a Struct class is given has no source line; an undefined one
     or a member of the name leaves the walk nothing to run) */
  if (cplan_undefined(c, k, 0, "each")) return 0;
  MethodLookup each = { .def_class = -1 };
  int e = cplan_method_target(c, id, k, "each", 0, &each);
  if (each.kind == ML_ATTR) return 0;
  return e < 0 || nt_int(c->nt, c->scopes[e].def_node, "node_line", 0) <= 0;
}

/* The rest of a zero-argument poly dispatch's pre-arms, after the tag
   chain (emit_poly_prearms0): the block a candidate takes, hoisted once as
   a proc (its temp is the result), a builtin container or Mutex driving
   that proc, a callable value, a class value's class-side arms. */
void emit_poly_prearms0_blk(Compiler *c, int id, const char *name, const PolySpecials0 *ps, TyKind ret,
                           int tv, int tr, int blk_tmp0, Buf *b) {
  /* A builtin Array receiver reaching a dispatch that exists only because
     a USER class defines this name. Without an arm it falls to the raise:
     `NoMethodError: undefined method 'map' for an instance of Array` at a
     site where the block-carrying call is plainly Array#map. The builtin
     is normally served by splicing the block inline, which is not
     available here -- the block was materialized once as a proc and shared
     by every arm, and a second spliced copy would disagree with whichever
     arm ran. Drive the same proc over the elements instead (#3409).

     Only reachable at all since a yielding method became dispatchable: a
     non-yielding user `map` leaves a block-carrying call to the builtin
     path entirely, which is why the same shape is correct without the
     yield. */
  { const char *pen_op = blk_tmp0 >= 0 ? poly_enum_op_for(name) : NULL;
    if (pen_op) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_ENUM_PROC, -1, TY_UNKNOWN, PC_SAME);
      char pcall[160];
      snprintf(pcall, sizeof pcall, "sp_poly_enum_proc(_t%d, %s, _t%d)", tv, pen_op, blk_tmp0);
      /* an Integer Range walks through the same helper (its length and
         members are known to it); without it a boxed Range fell to the
         user-class switch's NoMethodError (#4840). So does a String Range
         (a Range of Symbols too), over its members. */
      buf_puts(b, "if (");
      emit_penum_kind_test(c, id, name, b, tv);
      emit_arysub_own_name_exclusions(c, id, name, b, tv);
      /* (an Array or a Hash whose reopening, or a module it prepends, has the method takes that method's arm) */
      if (an_builtin_reopen_owner(c, id, CORE_ARRAY, name) >= 0) buf_printf(b, " && !sp_poly_is_array_kind(_t%d.cls_id)", tv);
      if (an_builtin_reopen_owner(c, id, CORE_HASH, name) >= 0) buf_printf(b, " && !sp_poly_is_hash_kind(_t%d.cls_id)", tv);
      buf_printf(b, ") { _t%d = ", tr);
      plan_put_result(c, id, ret, pcall, b);
      buf_puts(b, "; }\nelse ");
      /* a Struct walks the Array of its members */
      int nwalk = 0;
      for (int k = 0; g_cgp.gen_obj_struct_values && k < c->nclasses; k++) {
        if (!poly_struct_walks(c, id, k, name)) continue;
        if (!nwalk++) buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && (", tv);
        else buf_puts(b, " || ");
        buf_printf(b, "_t%d.cls_id == %d", tv, k);
      }
      if (nwalk) {
        char scall[160];
        snprintf(scall, sizeof scall, "sp_poly_struct_enum_proc(_t%d, %s, _t%d)", tv, pen_op, blk_tmp0);
        buf_printf(b, ")) { _t%d = ", tr);
        plan_put_result(c, id, ret, scall, b);
        buf_puts(b, "; }\nelse ");
      }
    } }
  /* ...and an IO's each (each_line) reads its lines to the end, where a class of the program's own each beside it
     made this dispatch: its arms had no IO among them (a forwarding `@io.each(*args, **opts, &block)`) */
  if (blk_tmp0 >= 0 && sp_streq(name, "each")) {
    int io = comp_builtin_class_named(c, "IO"), fl = comp_builtin_class_named(c, "File");
    if (!(io >= 0 && call_answers(c, id, io, name, 0, NULL)) && !(fl >= 0 && call_answers(c, id, fl, name, 0, NULL))) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_ENUM_PROC, -1, TY_UNKNOWN, PC_SAME);
      char icall[160];
      snprintf(icall, sizeof icall, "sp_poly_io_each(_t%d, 0, _t%d)", tv, blk_tmp0);
      buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_IO && _t%d.v.p && !sp_poly_io_is_stat(_t%d)) { _t%d = ",
                 tv, tv, tv, tv, tr);
      plan_put_result(c, id, ret, icall, b);
      buf_puts(b, "; }\nelse ");
    }
  }
  /* Builtin block-taking pre-arms (Mutex#synchronize, Array#each_index,
     Integer#times, String/IO#each_line/each_char/each_byte/each_codepoint)
     that drive the shared hoisted proc blk_tmp0 when a user class also
     defines the name. */
  enum {
    PB0_SYNC = 1, PB0_EACH_INDEX, PB0_TIMES,
    PB0_EACH_LINE, PB0_EACH_CHAR, PB0_EACH_BYTE, PB0_EACH_CODEPOINT
  };
  static const PolyNameArm k_pre0_blk[] = {
    {"synchronize", PB0_SYNC, NULL, 0}, {"each_index", PB0_EACH_INDEX, NULL, 0}, {"times", PB0_TIMES, NULL, 0},
    {"each_line", PB0_EACH_LINE, NULL, 0}, {"each_char", PB0_EACH_CHAR, "sp_str_chars", 1},
    {"each_byte", PB0_EACH_BYTE, "sp_str_bytes", 2}, {"each_codepoint", PB0_EACH_CODEPOINT, "sp_str_codepoints", 0xff},
  };
  const PolyNameArm *ba = blk_tmp0 >= 0 ? POLY_NAME_FIND(k_pre0_blk, name) : NULL;
  if (ba) {
    switch (ba->op) {
    case PB0_SYNC: {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_SYNC, -1, TY_UNKNOWN, PC_SAME);
      char mcall[96];
      snprintf(mcall, sizeof mcall, "sp_Mutex_synchronize_proc((sp_mutex *)_t%d.v.p, _t%d)", tv, blk_tmp0);
      buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_MUTEX) { _t%d = ", tv, tv, tr);
      plan_put_result(c, id, ret, mcall, b);
      buf_puts(b, "; }\nelse ");
      break;
    }
    case PB0_EACH_INDEX: {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_ENUM_PROC, -1, TY_UNKNOWN, PC_SAME);
      int ti = ++g_tmp;
      char icall[256];
      snprintf(icall, sizeof icall, "({ for (sp_int _t%d = 0; _t%d < sp_poly_length(_t%d); _t%d++)"
                                    " sp_penum_call1(_t%d, sp_box_int(_t%d)); _t%d; })",
               ti, ti, tv, ti, blk_tmp0, ti, tv);
      buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_t%d.cls_id)", tv, tv);
      emit_arysub_own_name_exclusions(c, id, name, b, tv);
      buf_printf(b, ") { _t%d = ", tr);
      plan_put_result(c, id, ret, icall, b);
      buf_puts(b, "; }\nelse ");
      break;
    }
    case PB0_TIMES: {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_ENUM_PROC, -1, TY_UNKNOWN, PC_SAME);
      int ti = ++g_tmp;
      char tcall[256];
      snprintf(tcall, sizeof tcall, "({ for (sp_int _t%d = 0; _t%d < _t%d.v.i; _t%d++)"
                                    " sp_penum_call1(_t%d, sp_box_int(_t%d)); _t%d; })",
               ti, ti, tv, ti, blk_tmp0, ti, tv);
      buf_printf(b, "if (_t%d.tag == SP_TAG_INT) { _t%d = ", tv, tr);
      plan_put_result(c, id, ret, tcall, b);
      buf_puts(b, "; }\nelse ");
      break;
    }
    case PB0_EACH_LINE:
    case PB0_EACH_CHAR:
    case PB0_EACH_BYTE:
    case PB0_EACH_CODEPOINT: {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_ENUM_PROC, -1, TY_UNKNOWN, PC_SAME);
      Buf lcall = {0};
      if (ba->op == PB0_EACH_LINE) {
        buf_puts(&lcall, "({ ");
        int line = emit_string_line_loop_start(tv, 0, 0, 0, name, &lcall);
        buf_printf(&lcall, "sp_penum_call1(_t%d, SP_SEBOX(_t%d)); } _t%d; })", blk_tmp0, line, tv);
      }
      else {
        /* (walked as the inline arms walk a boxed String, emit_poly_call0_arms: the characters by byte offset over a
           copy of the bytes, the bytes as they are on each turn; a list of every element, made first, cost the whole
           String to a block that leaves early) */
        int th = ++g_tmp, ta = ++g_tmp, ti = ++g_tmp;
        buf_printf(&lcall, "({ sp_String *_t%d = sp_poly_recv_strbuf(_t%d, \"%s\"); SP_GC_ROOT(_t%d);", th, tv, name, th);
        if (ba->op == PB0_EACH_CHAR) {
          int ts = ++g_tmp, tn = ++g_tmp, te = ++g_tmp;
          buf_printf(&lcall, " const char *_t%d = sp_strbuf_read_own(_t%d); SP_GC_ROOT_STR(_t%d);"
                             " size_t _t%d = sp_str_byte_len(_t%d);"
                             " for (size_t _t%d = 0; _t%d < _t%d; ) { sp_String *_t%d = sp_String_new_shared(sp_str_char_step(_t%d, _t%d, &_t%d));"
                             " SP_GC_ROOT(_t%d); sp_penum_call1(_t%d, SP_SEBOX(_t%d)); } _t%d; })",
                     ts, th, ts, tn, ts, ti, ti, tn, te, ts, tn, ti, te, blk_tmp0, te, tv);
        }
        else {
          int bytes = ba->op == PB0_EACH_BYTE;
          if (!bytes) buf_printf(&lcall, " sp_IntArray *_t%d = sp_str_codepoints_walk(_t%d); SP_GC_ROOT(_t%d);", ta, th, ta);
          if (bytes)
            buf_printf(&lcall, " for (sp_int _t%d = 0; _t%d < (sp_int)sp_str_byte_len(sp_String_cstr(_t%d)); _t%d++)"
                               " sp_penum_call1(_t%d, sp_box_int((sp_int)(unsigned char)sp_String_cstr(_t%d)[_t%d])); _t%d; })",
                       ti, ti, th, ti, blk_tmp0, th, ti, tv);
          else
            buf_printf(&lcall, " for (sp_int _t%d = 0; _t%d < (_t%d ? sp_IntArray_length(_t%d) : (sp_int)sp_str_byte_len(sp_String_cstr(_t%d))); _t%d++)"
                               " sp_penum_call1(_t%d, sp_box_int(_t%d ? sp_codepoints_walk_at(_t%d, _t%d) : (sp_int)(unsigned char)sp_String_cstr(_t%d)[_t%d])); _t%d; })",
                       ti, ti, ta, ta, th, ti, blk_tmp0, ta, ta, ti, th, ti, tv);
        }
      }
      buf_printf(b, "if (sp_rbval_is_string(_t%d)) { _t%d = ", tv, tr);
      plan_put_result(c, id, ret, lcall.p, b);
      free(lcall.p);
      buf_puts(b, "; }\nelse ");
      /* ...and an IO (not a File::Stat) reads its lines, characters or bytes
         to the end, where a class of the program's own each_line beside it
         made this dispatch and its arms had no IO among them */
      if (ba->flag != 0xff) {
        char icall[160];
        snprintf(icall, sizeof icall, "sp_poly_io_each(_t%d, %d, _t%d)", tv, (int)ba->flag, blk_tmp0);
        buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_IO && _t%d.v.p && !sp_poly_io_is_stat(_t%d)) { _t%d = ",
                   tv, tv, tv, tv, tr);
        plan_put_result(c, id, ret, icall, b);
        buf_puts(b, "; }\nelse ");
      }
      break;
    }
    default: break;
    }
  }
  /* a boxed Proc/Curry/Method in a slot a user `call`/`[]` shadows (#4395) */
  if (emit_poly_callable_prearm(c, id, name, 0, NULL, NULL, NULL, NULL, tv, tr, ret, 0,
                                blk_tmp0, b) && g_plan_check)
    pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_CALLABLE, -1, TY_UNKNOWN, PC_SAME);
  /* a class-valued receiver dispatches class-side, ahead of the instance
     arms (#4218) */
  if (!emit_poly_cls_value_prearm(c, id, name, 0, NULL, NULL, NULL, NULL, NULL, tv, tr, ret, blk_tmp0, b) &&
      ps->cls_members) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_CLS_MEMBERS, -1, TY_UNKNOWN, PC_SAME);
    if (ret == TY_POLY || ret == TY_POLY_ARRAY) {
      buf_puts(b, "if (");
      emit_cls_record_test(c, id, name, tv, b);
      buf_printf(b, ") _t%d = %ssp_cls_members(_t%d)%s; else ",
                 tr, ret == TY_POLY ? "sp_box_poly_array(" : "", tv, ret == TY_POLY ? ")" : "");
    }
    else
      buf_printf(b, "if (_t%d.tag == SP_TAG_CLASS) sp_raise_nomethod(sp_nomethod_msg(\"members\", _t%d)); else ",
                 tv, tv);
  }
}

/* The Array part of a push dispatch. A user-defined << may accept
   any count, so even a call without arguments can reach this arm. */
static void poly_array_push_cases(Buf *b) {
  if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_PUSH, -1, TY_UNKNOWN, PC_SAME);
  buf_puts(b, " case SP_BUILTIN_INT_ARRAY: case SP_BUILTIN_SYM_ARRAY: case SP_BUILTIN_STR_ARRAY:"
              " case SP_BUILTIN_FLT_ARRAY: case SP_BUILTIN_POLY_ARRAY: case SP_BUILTIN_PTR_ARRAY:");
}

/* The builtin `case` arms a zero-argument poly dispatch writes after its
   class arms: a container's length, clear and empty?, a container read
   re-entered as the builtin it is, a Hash's compare_by_identity?. */
void emit_poly_cases0(Compiler *c, int id, int recv, const char *name, const PolySpecials0 *ps,
                      TyKind ret, int tv, int tr, Buf *b) {
  const NodeTable *nt = c->nt;
  int argc = 0, is_empty = ps->empty;
  enum { C0_NONE = 0, C0_CLEAR, C0_CMP_BY_ID };
  static const PolyNameArm k_cases0[] = {
    {"clear",                C0_CLEAR,     NULL, 0},
    {"compare_by_identity?", C0_CMP_BY_ID, NULL, 0},
  };
  const PolyNameArm *ca = POLY_NAME_FIND(k_cases0, name);
  int cop = ca ? ca->op : C0_NONE;
  /* ...and an oint result slot (plan_slot_oint) takes it lifted */
  int lso = ret == TY_INT && plan_slot_oint(c, id, ret);
  const char *bopen = (ret == TY_POLY) ? "sp_box_int(" : lso ? "sp_oint_of(" : "";
  const char *bclose = (ret == TY_POLY || lso) ? ")" : "";
  const char *ebopen = (ret == TY_POLY) ? "sp_box_bool(" : "";
  const char *ebclose = (ret == TY_POLY) ? ")" : "";
  if (sp_streq(name, "<<")) {
    poly_array_push_cases(b);
    buf_puts(b, " sp_raise_arity(0, 1, 1, NULL); break;");
  }
  /* built-in array receivers reaching a length-like poly dispatch */
  if (is_count_alias(name)) {
    emit_builtin_len_cases(b, tr, tv, bopen, bclose);
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_LEN_CASES, -1, TY_UNKNOWN, PC_SAME);
  }
  /* built-in container receivers reaching a poly clear dispatch (a seeded
     boxed ivar array): empty in place through the runtime kind dispatch;
     without these arms the switch missed the cls_id and silently kept
     the contents (#3326). */
  if (cop == C0_CLEAR && argc == 0) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_CLEAR, -1, TY_UNKNOWN, PC_SAME);
    buf_printf(b, " case SP_BUILTIN_INT_ARRAY: case SP_BUILTIN_SYM_ARRAY:"
                  " case SP_BUILTIN_FLT_ARRAY: case SP_BUILTIN_STR_ARRAY:"
                  " case SP_BUILTIN_POLY_ARRAY: case SP_BUILTIN_PTR_ARRAY: case SP_BUILTIN_STRBUF:"
                  " case SP_BUILTIN_STR_INT_HASH: case SP_BUILTIN_STR_STR_HASH:"
                  " case SP_BUILTIN_INT_STR_HASH: case SP_BUILTIN_INT_INT_HASH:"
                  " case SP_BUILTIN_STR_POLY_HASH: case SP_BUILTIN_SYM_POLY_HASH:"
                  " case SP_BUILTIN_POLY_POLY_HASH:");
    if (ret == TY_POLY)
      buf_printf(b, " _t%d = sp_poly_clear(_t%d); break;", tr, tv);
    else
      buf_printf(b, " sp_poly_clear(_t%d); break;", tv);
  }
  /* built-in array / hash receivers reaching a poly empty? dispatch (#1438) */
  if (is_empty) {
    emit_builtin_len_cases(b, tr, tv, ebopen, ret == TY_POLY ? " == 0)" : " == 0");
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_EMPTY_CASES, -1, TY_UNKNOWN, PC_SAME);
  }
  /* Container reads on a builtin receiver that reached this dispatch only
     because a user class happens to own the name. The user arms are above;
     without an arm of its own the switch left every builtin tag on the
     raise default, so `hash.keys` / `array.first` on a genuine Hash or
     Array raised NoMethodError (#3459).

     Rather than re-implement each read here, re-enter the ordinary call
     emission on the guarded temp with g_poly_builtin_arm set: inside these
     case labels the value IS a container, so the user classes owning the
     name are not candidates and the builtin surface should serve the call
     exactly as it would with no user class in the program. That is the
     invariant -- a user class owning a name must not change what a builtin
     receiver does -- and it holds for every name the surface serves, not a
     list maintained here. Only for a poly result slot: a scalar slot means
     the dispatch was pinned to the user return type (analyze widens the
     ones it can, see poly_container_read_p), and the re-entered emission
     would not fit it. */
  if (argc == 0 && ret == TY_POLY && nt_ref(nt, id, "block") < 0 &&
      poly_container_read_p(name) && g_arm.pd_skip != id &&
      g_argov.n < MAX_ARG_OVERRIDE) {
    view_bind_temp(recv, tv);
    int va = view_push_arm(id, g_arm.prbd_skip, 1);
    /* The builtin surface reads the node's own type to pick its shape, and
       this node was widened to poly to hold both answers. Restore the
       builtin-only type analyze recorded (an array read lowers to a
       pointer, a scalar read to a boxed value) for the duration, then box
       the result back into the dispatch's poly slot. */
    TyKind bt9 = (c->poly_builtin_ty && id < c->node_cap)
                   ? c->poly_builtin_ty[id] : TY_UNKNOWN;
    int vw = bt9 != TY_UNKNOWN ? view_push(c, id, bt9) : -1;
    Buf ib9; memset(&ib9, 0, sizeof ib9);
    /* what the re-entered emission hoists -- a temp of the receiver, an
       argument check on it -- reads `_t<tv>`, which this case's dispatch
       declares: it runs inside the case, not ahead of the dispatch */
    Buf pre9; memset(&pre9, 0, sizeof pre9);
    Buf *sv_pre9 = g_pre; g_pre = &pre9;
    if (!ty_is_untyped(bt9)) {
      Buf nb9; memset(&nb9, 0, sizeof nb9);
      emit_expr(c, id, &nb9);
      emit_boxed_text(c, bt9, nb9.p ? nb9.p : "0", &ib9);
      free(nb9.p);
    }
    else emit_boxed(c, id, &ib9);
    g_pre = sv_pre9;
    if (vw >= 0) view_pop(c, vw);
    view_pop(c, va);
    view_unbind(g_argov.n - 1);
    /* an emission that fell through to the raise token adds nothing: leave
       those tags on the switch's own default so the message is the same */
    int kept9 = ib9.p && !emitted_no_method(ib9.p);
    if (g_plan_check) pa_observe(PA_TRIAL, PA_KEY_TRIAL + PT_CONTAINER, -1, TY_UNKNOWN, kept9);
    if (kept9) {
      buf_puts(b, " case SP_BUILTIN_INT_ARRAY: case SP_BUILTIN_SYM_ARRAY:"
                  " case SP_BUILTIN_FLT_ARRAY: case SP_BUILTIN_STR_ARRAY:"
                  " case SP_BUILTIN_POLY_ARRAY: case SP_BUILTIN_PTR_ARRAY:"
                  " case SP_BUILTIN_STR_INT_HASH: case SP_BUILTIN_STR_STR_HASH:"
                  " case SP_BUILTIN_INT_STR_HASH: case SP_BUILTIN_INT_INT_HASH:"
                  " case SP_BUILTIN_STR_POLY_HASH: case SP_BUILTIN_SYM_POLY_HASH:"
                  " case SP_BUILTIN_POLY_POLY_HASH:");
      if (pre9.p && pre9.len) buf_printf(b, " { %s _t%d = %s; } break;", pre9.p, tr, ib9.p);
      else buf_printf(b, " _t%d = %s; break;", tr, ib9.p);
    }
    free(ib9.p); free(pre9.p);
  }
  /* compare_by_identity? on a poly-carried hash: every spinel hash is
     value-keyed (the mutating variant is a compile error), so any hash
     tag answers false; a non-hash receiver falls through to the gate. */
  if (cop == C0_CMP_BY_ID) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_CMP_BY_ID, -1, TY_UNKNOWN, PC_SAME);
    buf_printf(b, " case SP_BUILTIN_POLY_POLY_HASH: case SP_BUILTIN_SYM_POLY_HASH:"
                  " case SP_BUILTIN_STR_POLY_HASH: case SP_BUILTIN_STR_STR_HASH:"
                  " case SP_BUILTIN_STR_INT_HASH: case SP_BUILTIN_INT_STR_HASH:"
                  " _t%d = %s0%s; break;", tr, ebopen, ebclose);
  }
}

/* The `default:` arms a zero-argument poly dispatch writes for a builtin
   value when no Object method took the default (obj_default_done), the
   first that applies, then the named builtin cases a user class's name
   would otherwise take from a builtin receiver. Answers obj_default_done. */
int emit_poly_defaults0(Compiler *c, int id, int recv, const char *name, const PolySpecials0 *ps,
                        TyKind ret, int tv, int tr, int obj_default_done, Buf *b) {
  const NodeTable *nt = c->nt;
  int is_pred = ps->pred;
  (void)recv;
  enum {
    D0_ENUM_EACH = 1, D0_CASE_CONV, D0_NUM, D0_NUM_SUCC, D0_NUM_PRED,
    D0_DIGITS, D0_ARRAY_TRANSFORM, D0_TO_IF, D0_ANY_NONE, D0_TO_H,
    D0_DISPLAY, D0_HASH
  };
  static const PolyNameArm k_def0[] = {
    {"__to_enum#each", D0_ENUM_EACH, NULL, 0},
    {"upcase", D0_CASE_CONV, NULL, 0}, {"downcase", D0_CASE_CONV, NULL, 0},
    {"capitalize", D0_CASE_CONV, NULL, 0}, {"swapcase", D0_CASE_CONV, NULL, 0},
    {"abs", D0_NUM, "sp_poly_abs", 0}, {"round", D0_NUM, "sp_poly_round", 0},
    {"succ", D0_NUM_SUCC, NULL, 0}, {"next", D0_NUM_SUCC, NULL, 1}, {"pred", D0_NUM_PRED, NULL, 0},
    {"ceil", D0_NUM, "sp_poly_ceil", 0}, {"floor", D0_NUM, "sp_poly_floor", 0},
    {"truncate", D0_NUM, "sp_poly_truncate", 0}, {"abs2", D0_NUM, "sp_poly_abs2", 0},
    {"infinite?", D0_NUM, "sp_poly_infinite", 0}, {"numerator", D0_NUM, "sp_poly_numerator", 0},
    {"denominator", D0_NUM, "sp_poly_denominator", 0}, {"nonzero?", D0_NUM, "sp_poly_nonzero", 0},
    {"bit_length", D0_NUM, "sp_poly_bit_length", 1}, {"digits", D0_DIGITS, NULL, 0},
    {"flatten", D0_ARRAY_TRANSFORM, NULL, 0}, {"compact", D0_ARRAY_TRANSFORM, NULL, 0},
    {"uniq", D0_ARRAY_TRANSFORM, NULL, 0},
    {"to_i", D0_TO_IF, "sp_poly_to_i_meth", 1}, {"to_f", D0_TO_IF, "sp_poly_to_f_meth", 0},
    {"any?", D0_ANY_NONE, NULL, 0}, {"none?", D0_ANY_NONE, NULL, 0},
    {"to_h", D0_TO_H, NULL, 0}, {"display", D0_DISPLAY, NULL, 0}, {"hash", D0_HASH, NULL, 0},
  };
  const PolyNameArm *da = !obj_default_done ? POLY_NAME_FIND(k_def0, name) : NULL;
  /* a class-gated reader on an exception exc_user_method_name boxed for its
     program classes: any other exception reads it through the runtime's
     gated accessor, whose own NoMethodError answers a class off the gate
     (a File#path or Thread#status default would take it otherwise) */
  if (!obj_default_done && exc_um_reentered(id) && (exc_um_only_acc(name) || exc_um_state_reader(id, name))) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_D_EXC_ACC, -1, TY_UNKNOWN, PC_SAME);
    char ev[64]; snprintf(ev, sizeof ev, "sp_poly_exc_acc_m(_t%d, \"%s\")", tv, name);
    buf_printf(b, " default: _t%d = ", tr);
    plan_put_result(c, id, ret, ev, b);
    buf_puts(b, "; break;");
    obj_default_done = 1;
  }
  /* `x.enum_for` on a boxed value, rewritten to the generator helper the
     classes with a yielding each carry: any other value is enumerated
     as the builtin it is */
  if (!obj_default_done && da && da->op == D0_ENUM_EACH &&
      (ret == TY_POLY || ret == TY_ENUMERATOR)) {
        if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_D_ENUM_EACH, -1, TY_UNKNOWN, PC_SAME);
    char ev[24]; snprintf(ev, sizeof ev, "_t%d", tv);
    buf_printf(b, " default: _t%d = ", tr);
    if (ret == TY_POLY) buf_puts(b, "sp_box_obj(");
    emit_poly_enum_for(c, ev, b);
    if (ret == TY_POLY) buf_puts(b, ", SP_BUILTIN_ENUMERATOR)");
    buf_puts(b, "; break;");
    obj_default_done = 1;
  }
  if (!obj_default_done) {
    char self[32];
    snprintf(self, sizeof self, "_t%d", tv);
    Buf arm = {0};
    if (emit_builtin_boxed_fallback(c, id, recv, name, self, ret, &arm)) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_D_TO_S, -1, TY_UNKNOWN, PC_SAME);
      buf_printf(b, " default: _t%d = %s; break;", tr, arm.p);
      obj_default_done = 1;
    }
    free(arm.p);
  }
  if (!obj_default_done && da) {
    switch (da->op) {
    case D0_CASE_CONV: {
      /* String / Symbol case conversions via sp_poly_case_conv */
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_D_CASE_CONV, -1, TY_UNKNOWN, PC_SAME);
      char cv[96];
      snprintf(cv, sizeof cv, "sp_poly_case_conv(_t%d, sp_str_%s, \"%s\")", tv, name, name);
      buf_printf(b, " default: _t%d = ", tr);
      plan_put_result(c, id, ret, cv, b);
      buf_puts(b, "; break;");
      obj_default_done = 1;
      break;
    }
    case D0_NUM:
    case D0_NUM_SUCC:
    case D0_NUM_PRED: {
      /* Builtin numeric queries/methods a user class can shadow (#4012) */
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_D_NUM, -1, TY_UNKNOWN, PC_SAME);
      char nv[96];
      int int_valued = da->op == D0_NUM && da->flag;
      if (da->op == D0_NUM_SUCC)
        snprintf(nv, sizeof nv, "sp_poly_succ_m(_t%d, %d)", tv, (int)da->flag);
      else if (da->op == D0_NUM_PRED)
        snprintf(nv, sizeof nv, "sp_poly_sub(_t%d, sp_box_int(1))", tv);
      else
        snprintf(nv, sizeof nv, "%s(_t%d)", da->fn, tv);
      buf_printf(b, " default: _t%d = ", tr);
      /* an oint slot (a target of the name can answer nil) takes the answer
         with its nil */
      int so = plan_slot_oint(c, id, ret);
      if (int_valued) {
        if (ret == TY_POLY) emit_boxed_text(c, TY_INT, nv, b);
        else plan_put_plain(so, ret, nv, b);
      }
      else if (ret == TY_POLY) buf_puts(b, nv);
      else plan_put_boxed(c, so, ret, nv, b);
      buf_puts(b, "; break;");
      obj_default_done = 1;
      break;
    }
    case D0_DIGITS: {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_D_DIGITS, -1, TY_UNKNOWN, PC_SAME);
      char nv[64]; snprintf(nv, sizeof nv, "sp_poly_int_digits(_t%d, 10)", tv);
      buf_printf(b, " default: _t%d = ", tr);
      if (ret == TY_POLY) emit_boxed_text(c, TY_INT_ARRAY, nv, b);
      else if (ret == TY_POLY_ARRAY) buf_printf(b, "sp_IntArray_to_poly(%s)", nv);
      else buf_puts(b, nv);
      buf_puts(b, "; break;");
      obj_default_done = 1;
      break;
    }
    case D0_ARRAY_TRANSFORM:
      if (ret == TY_POLY || ret == TY_POLY_ARRAY) {
        if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_D_ARRAY_TRANSFORM, -1, TY_UNKNOWN, PC_SAME);
        char nv[96];   /* the value-taking runtime helpers the no-user-class path calls */
        snprintf(nv, sizeof nv, "sp_poly_%s(_t%d)", name, tv);
        buf_printf(b, " default: if (sp_rbval_is_array(_t%d)) { _t%d = ", tv, tr);
        if (ret == TY_POLY) emit_boxed_text(c, TY_POLY_ARRAY, nv, b);
        else buf_puts(b, nv);
        buf_puts(b, "; break; }");
        /* anything else -- a Hash, with its own pair semantics -- answers as
           it would with no class of that name */
        int kept = emit_poly_builtin_default(c, id, recv, name, 0, NULL, NULL, NULL, NULL, ret, tv, tr, 0, b);
        if (g_plan_check) pa_observe(PA_TRIAL, PA_KEY_TRIAL + PT_ARRAY_FALLBACK, -1, TY_UNKNOWN, kept);
        if (!kept)
          buf_printf(b, " sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)); break;", name, tv);
        obj_default_done = 1;
      }
      break;
    case D0_TO_IF: {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_D_TO_IF, -1, TY_UNKNOWN, PC_SAME);
      char cv[64];
      snprintf(cv, sizeof cv, "%s(_t%d)", da->fn, tv);
      buf_printf(b, " default: _t%d = ", tr);
      /* a boxed answer keeps a Bignum receiver (an Integer past 2**63
         under --int-overflow=promote) as itself: the sp_int form raised
         RangeError for it */
      if (ret == TY_POLY && da->flag) buf_printf(b, "%s(_t%d)", g_promote_mode ? "sp_poly_to_i_meth_v" : "sp_poly_to_i_keep_big", tv);
      else if (ret == TY_POLY) emit_boxed_text(c, TY_FLOAT, cv, b);
      else plan_put_plain(plan_slot_oint(c, id, ret), ret, cv, b);
      buf_puts(b, "; break;");
      obj_default_done = 1;
      break;
    }
    case D0_ANY_NONE:
      if (nt_ref(nt, id, "block") < 0) {
        if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_D_ANY_NONE, -1, TY_UNKNOWN, PC_SAME);
        int tn = ++g_tmp, tcnt = ++g_tmp, ti = ++g_tmp;
        char av[96], ans[64];
        buf_printf(b, " default: { SP_GC_ROOT_RBVAL(_t%d); ", tv);
        emit_poly_quantifier_walk(c, id, tv, -1, tn, tcnt, ti, name, ans, sizeof ans, b);
        snprintf(av, sizeof av, "(%s)", ans);
        buf_printf(b, "_t%d = ", tr);
        if (ret == TY_POLY) emit_boxed_text(c, TY_BOOL, av, b);
        else buf_puts(b, av);
        buf_puts(b, "; break; }");
        obj_default_done = 1;
      }
      break;
    case D0_TO_H:
      if (nt_ref(nt, id, "block") < 0 && ret == TY_POLY) {
        if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_D_TO_H, -1, TY_UNKNOWN, PC_SAME);
        buf_printf(b, " default: _t%d = sp_poly_to_h_val(_t%d); break;", tr, tv);
        obj_default_done = 1;
      }
      break;
    case D0_DISPLAY:
      if (nt_ref(nt, id, "block") < 0) {
        if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_D_DISPLAY, -1, TY_UNKNOWN, PC_SAME);
        buf_printf(b, " default: fputs(sp_poly_to_s(_t%d), stdout);", tv);
        if (ret == TY_POLY) buf_printf(b, " _t%d = sp_box_nil();", tr);
        buf_puts(b, " break;");
        obj_default_done = 1;
      }
      break;
    case D0_HASH:
      if (ret == TY_INT || ret == TY_POLY) {
        if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_D_HASH, -1, TY_UNKNOWN, PC_SAME);
        char hv[64];
        snprintf(hv, sizeof hv, "sp_rbval_hash_key(_t%d)", tv);
        buf_printf(b, " default: _t%d = ", tr);
        if (ret == TY_POLY) emit_boxed_text(c, TY_INT, hv, b);
        else plan_put_plain(plan_slot_oint(c, id, ret), ret, hv, b);
        buf_puts(b, "; break;");
        obj_default_done = 1;
      }
      break;
    default: break;
    }
  }
  /* frozen?/nil? and numeric sign/predicate queries on a builtin-scalar (or
     un-overridden object) poly value: the switch default answers via the
     runtime predicate. */
  if (!obj_default_done && is_pred) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_D_PRED, -1, TY_UNKNOWN, PC_SAME);
    char tvref[24]; snprintf(tvref, sizeof tvref, "_t%d", tv);
    buf_printf(b, " default: _t%d = ", tr);
    if (ret == TY_POLY) { buf_puts(b, "sp_box_bool("); emit_poly_pred_value(c, id, tvref, NULL, b); buf_puts(b, ")"); }
    else emit_poly_pred_value(c, id, tvref, NULL, b);
    buf_puts(b, "; break;");
    obj_default_done = 1;
  }
  /* A boxed Queue, for names a user class may own too (a Stack's #size or
     #pop, or #close which also emits IO/Dir cases below): the queue still
     answers them itself. */
  enum { Q0_INT = 1, Q0_BOOL, Q0_VAL, Q0_CLOSE };
  static const PolyNameArm k_queue0[] = {
    {"length", Q0_INT, "sp_Queue_size", 0}, {"size", Q0_INT, "sp_Queue_size", 0},
    {"empty?", Q0_BOOL, "sp_Queue_empty", 0}, {"pop", Q0_VAL, "sp_Queue_pop", 0},
    {"shift", Q0_VAL, "sp_Queue_pop", 0}, {"deq", Q0_VAL, "sp_Queue_pop", 0},
    {"num_waiting", Q0_INT, "sp_Queue_num_waiting", 0}, {"closed?", Q0_BOOL, "sp_Queue_closed", 0},
    {"max", Q0_INT, "sp_queue_max_reader", 0}, {"close", Q0_CLOSE, "sp_Queue_close", 0},
  };
  const PolyNameArm *qa = POLY_NAME_FIND(k_queue0, name);
  if (qa) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_N_QUEUE, -1, TY_UNKNOWN, PC_SAME);
    char qv[120];
    if (qa->op == Q0_INT)
      snprintf(qv, sizeof qv, "sp_box_int(%s((sp_queue *)_t%d.v.p))", qa->fn, tv);
    else if (qa->op == Q0_BOOL)
      snprintf(qv, sizeof qv, "sp_box_bool(%s((sp_queue *)_t%d.v.p))", qa->fn, tv);
    else if (qa->op == Q0_CLOSE)
      snprintf(qv, sizeof qv, "((void)%s((sp_queue *)_t%d.v.p), _t%d)", qa->fn, tv, tv);
    else
      snprintf(qv, sizeof qv, "%s((sp_queue *)_t%d.v.p)", qa->fn, tv);
    buf_printf(b, " case SP_BUILTIN_QUEUE: _t%d = ", tr);
    if (ret == TY_POLY) buf_puts(b, qv);
    else plan_put_boxed(c, plan_slot_oint(c, id, ret), is_scalar_ret(ret) ? ret : TY_INT, qv, b);
    buf_puts(b, "; break;");
  }
  /* Named `case SP_BUILTIN_*:` arms for builtins whose names a user class
     also owns. */
  enum {
    N0_EACH_INDEX = 1, N0_JOIN, N0_ALIVE, N0_KILL, N0_STATUS,
    N0_CONDVAR, N0_THREAD_READER, N0_THREAD_BOXED,
    N0_IO_READ, N0_IO_FLUSH, N0_IO_CLOSE, N0_ENUM_TO_A
  };
  static const PolyNameArm k_named0[] = {
    {"each_index", N0_EACH_INDEX, NULL, 0}, {"each_with_index", N0_EACH_INDEX, NULL, 1},
    {"join", N0_JOIN, NULL, 0}, {"alive?", N0_ALIVE, NULL, 0}, {"kill", N0_KILL, NULL, 0},
    {"status", N0_STATUS, NULL, 0},
    {"signal", N0_CONDVAR, "sp_CondVar_signal", 0}, {"broadcast", N0_CONDVAR, "sp_CondVar_broadcast", 0},
    {"name", N0_THREAD_READER, "sp_Thread_get_name", 1},
    {"report_on_exception", N0_THREAD_READER, "sp_Thread_get_report", 0},
    {"abort_on_exception", N0_THREAD_READER, "sp_Thread_get_abort", 0},
    {"priority", N0_THREAD_BOXED, NULL, TY_INT}, {"stop?", N0_THREAD_BOXED, NULL, TY_BOOL},
    {"read", N0_IO_READ, NULL, 0}, {"flush", N0_IO_FLUSH, NULL, 0},
    {"close", N0_IO_CLOSE, NULL, 0}, {"__enum_to_a", N0_ENUM_TO_A, NULL, 0},
  };
  const PolyNameArm *na = POLY_NAME_FIND(k_named0, name);
  if (na) {
    switch (na->op) {
    case N0_EACH_INDEX:
      if (nt_ref(nt, id, "block") < 0) {
        if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_N_EACH_INDEX, -1, TY_UNKNOWN, PC_SAME);
        int ewi = na->flag;
        char ev[96];
        snprintf(ev, sizeof ev, "%s(_t%d%s)",
                 ewi ? "sp_Enumerator_new_ewi" : "sp_Enumerator_new_indices", tv, ewi ? ", 0" : "");
        buf_puts(b, " case SP_BUILTIN_INT_ARRAY: case SP_BUILTIN_STR_ARRAY:"
                    " case SP_BUILTIN_FLT_ARRAY: case SP_BUILTIN_POLY_ARRAY: case SP_BUILTIN_PTR_ARRAY: ");
        buf_printf(b, "_t%d = ", tr);
        if (ret == TY_POLY) emit_boxed_text(c, TY_ENUMERATOR, ev, b);
        else buf_puts(b, ev);
        buf_puts(b, "; break;");
      }
      break;
    case N0_JOIN: {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_N_JOIN, -1, TY_UNKNOWN, PC_SAME);
      char jv[80];
      snprintf(jv, sizeof jv, "sp_poly_join(_t%d, sp_str_empty)", tv);
      buf_puts(b, " case SP_BUILTIN_INT_ARRAY: case SP_BUILTIN_STR_ARRAY:"
                  " case SP_BUILTIN_FLT_ARRAY: case SP_BUILTIN_POLY_ARRAY: case SP_BUILTIN_PTR_ARRAY: ");
      buf_printf(b, "_t%d = ", tr);
      if (ret == TY_POLY) emit_boxed_text(c, TY_STRING, jv, b);
      else buf_puts(b, jv);
      buf_puts(b, "; break;");
      /* and a Thread, whose join is the wait (#4466) */
      snprintf(jv, sizeof jv, "sp_poly_fiber_join(_t%d)", tv);
      buf_printf(b, " case SP_BUILTIN_THREAD: _t%d = ", tr);
      if (ret == TY_POLY) buf_puts(b, jv);
      else if (ret == TY_STRING) buf_printf(b, "(%s, sp_str_empty)", jv);
      else emit_unbox_text(c, ret, jv, b);
      buf_puts(b, "; break;");
      break;
    }
    case N0_ALIVE: {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_N_ALIVE, -1, TY_UNKNOWN, PC_SAME);
      char av[80];
      snprintf(av, sizeof av, "sp_poly_fiber_alive(_t%d)", tv);
      buf_printf(b, " case SP_BUILTIN_THREAD: case SP_BUILTIN_FIBER: _t%d = ", tr);
      if (ret == TY_POLY) emit_boxed_text(c, TY_BOOL, av, b);
      else if (ret == TY_BOOL) buf_puts(b, av);
      else emit_unbox_text(c, ret, av, b);
      buf_puts(b, "; break;");
      break;
    }
    case N0_KILL: {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_N_KILL, -1, TY_UNKNOWN, PC_SAME);
      char kv[80];
      snprintf(kv, sizeof kv, "sp_poly_thread_kill(_t%d)", tv);
      buf_printf(b, " case SP_BUILTIN_THREAD: case SP_BUILTIN_FIBER: _t%d = ", tr);
      plan_put_result(c, id, ret, kv, b);
      buf_puts(b, "; break;");
      break;
    }
    case N0_STATUS: {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_N_STATUS, -1, TY_UNKNOWN, PC_SAME);
      char sv[80];
      snprintf(sv, sizeof sv, "sp_poly_thread_status(_t%d)", tv);
      buf_printf(b, " case SP_BUILTIN_THREAD: _t%d = ", tr);
      plan_put_result(c, id, ret, sv, b);
      buf_puts(b, "; break;");
      break;
    }
    case N0_CONDVAR: {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_N_CONDVAR, -1, TY_UNKNOWN, PC_SAME);
      char cv[96];
      snprintf(cv, sizeof cv, "((void)%s((sp_condvar *)_t%d.v.p), _t%d)", na->fn, tv, tv);
      buf_printf(b, " case SP_BUILTIN_CONDVAR: _t%d = ", tr);
      plan_put_result(c, id, ret, cv, b);
      buf_puts(b, "; break;");
      break;
    }
    case N0_THREAD_READER:
      if (nt_ref(nt, id, "block") < 0) {
        if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_N_THREAD_READER, -1, TY_UNKNOWN, PC_SAME);
        int is_name = na->flag;
        char tv2[96];
        snprintf(tv2, sizeof tv2, "%s((sp_thread *)_t%d.v.p)", na->fn, tv);
        buf_printf(b, " case SP_BUILTIN_THREAD: _t%d = ", tr);
        if (ret == TY_POLY) { if (is_name) buf_puts(b, tv2); else emit_boxed_text(c, TY_BOOL, tv2, b); }
        else if (!is_name && ret == TY_BOOL) buf_puts(b, tv2);
        else emit_unbox_text(c, ret, tv2, b);
        buf_puts(b, "; break;");
      }
      break;
    case N0_IO_READ:
      if (ret == TY_POLY || ret == TY_STRING) {
        if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_N_IO_READ, -1, TY_UNKNOWN, PC_SAME);
        char rv[80];
        snprintf(rv, sizeof rv, "sp_File_read((sp_File *)_t%d.v.p)", tv);
        buf_printf(b, " case SP_BUILTIN_IO: _t%d = ", tr);
        if (ret == TY_POLY) buf_printf(b, "sp_box_str_new(%s)", rv);
        else buf_puts(b, rv);
        buf_puts(b, "; break;");
      }
      break;
    case N0_IO_FLUSH:
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_N_IO_FLUSH, -1, TY_UNKNOWN, PC_SAME);
      buf_printf(b, " case SP_BUILTIN_IO: ");
      if (ret == TY_POLY)
        buf_printf(b, "sp_File_flush((sp_File *)_t%d.v.p); _t%d = _t%d;", tv, tr, tv);
      else
        buf_printf(b, "_t%d = sp_File_flush((sp_File *)_t%d.v.p);", tr, tv);
      buf_puts(b, " break;");
      break;
    case N0_IO_CLOSE:
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_N_IO_CLOSE, -1, TY_UNKNOWN, PC_SAME);
      buf_printf(b, " case SP_BUILTIN_IO: sp_File_close((sp_File *)_t%d.v.p); _t%d = ", tv, tr);
      emit_unbox_text(c, ret, "sp_box_nil()", b);
      buf_printf(b, "; break; case SP_BUILTIN_DIR: sp_Dir_close((sp_Dir *)_t%d.v.p); _t%d = ", tv, tr);
      emit_unbox_text(c, ret, "sp_box_nil()", b);
      buf_puts(b, "; break;");
      break;
    case N0_ENUM_TO_A: {
      if (ret != TY_POLY && ret != TY_POLY_ARRAY) break;   /* (no such case in the plan, cpoly_family's) */
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_N_ENUM_TO_A, -1, TY_UNKNOWN, PC_SAME);
      char av[80];
      snprintf(av, sizeof av, "sp_poly_to_a_arr(_t%d)", tv);
      buf_puts(b, " case SP_BUILTIN_INT_ARRAY: case SP_BUILTIN_STR_ARRAY:"
                  " case SP_BUILTIN_FLT_ARRAY: case SP_BUILTIN_POLY_ARRAY: case SP_BUILTIN_PTR_ARRAY: ");
      buf_printf(b, "_t%d = ", tr);
      if (ret == TY_POLY) emit_boxed_text(c, TY_POLY_ARRAY, av, b);
      else buf_puts(b, av);
      buf_puts(b, "; break;");
      break;
    }
    default: break;
    }
  }
  /* Thread's priority, stop?, wakeup and run (sp_poly_thread_*, a boxed
     answer) where the slot takes the value. */
  const char *tfn = nt_ref(nt, id, "block") < 0 ? boxed_thread_method_fn(name, 0) : NULL;
  if (tfn && (ret == TY_POLY || (na && na->op == N0_THREAD_BOXED && ret == (TyKind)na->flag))) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_N_THREAD_READER, -1, TY_UNKNOWN, PC_SAME);
    char tv2[96];
    snprintf(tv2, sizeof tv2, "%s(_t%d)", tfn, tv);
    buf_printf(b, " case SP_BUILTIN_THREAD: _t%d = ", tr);
    if (ret == TY_POLY) buf_puts(b, tv2);
    else if (is_scalar_ret(ret)) plan_put_boxed(c, plan_slot_oint(c, id, ret), ret, tv2, b);
    else emit_unbox_text(c, ret, tv2, b);
    buf_puts(b, "; break;");
  }
  return obj_default_done;
}

/* What a poly dispatch with arguments answers beside its user arms (its
   pre-arms and builtin cases), how its trailing keyword hash splits off,
   and its user candidates. Shared by the dispatch and the resolver
   (cplan_poly). */
void poly_specials_n(Compiler *c, int id, const char *name, int argc, const int *argv, PolySpecialsN *s) {
  const NodeTable *nt = c->nt;
  enum {
    SPN_NONE = 0, SPN_INDEX, SPN_FETCH, SPN_DELETE, SPN_DIG, SPN_VALUES_AT,
    SPN_INTERSECT, SPN_STRSETOP, SPN_STRIP, SPN_STORE, SPN_SPLIT, SPN_ENCODE,
    SPN_STRFTIME, SPN_MERGE, SPN_JOIN, SPN_UNPACK1, SPN_PACK,
    SPN_COVER, SPN_GCDLCM, SPN_TRY_CONVERT
  };
  static const PolyNameArm k_spn[] = {
    {"[]", SPN_INDEX, NULL, 0}, {"fetch", SPN_FETCH, NULL, 0}, {"delete", SPN_DELETE, NULL, 0},
    {"dig", SPN_DIG, NULL, 0}, {"values_at", SPN_VALUES_AT, NULL, 0}, {"intersect?", SPN_INTERSECT, NULL, 0},
    {"count", SPN_STRSETOP, NULL, 0}, {"squeeze", SPN_STRSETOP, NULL, 0}, {"strip", SPN_STRIP, NULL, 0},
    {"lstrip", SPN_STRIP, NULL, 0}, {"rstrip", SPN_STRIP, NULL, 0}, {"store", SPN_STORE, NULL, 0},
    {"split", SPN_SPLIT, NULL, 0}, {"encode", SPN_ENCODE, NULL, 0}, {"strftime", SPN_STRFTIME, NULL, 0},
    {"merge", SPN_MERGE, NULL, 0}, {"join", SPN_JOIN, NULL, 0}, {"unpack1", SPN_UNPACK1, NULL, 0},
    {"pack", SPN_PACK, NULL, 0}, {"cover?", SPN_COVER, NULL, 0}, {"gcdlcm", SPN_GCDLCM, NULL, 0},
    {"try_convert", SPN_TRY_CONVERT, NULL, 0},
  };
  const PolyNameArm *sa = POLY_NAME_FIND(k_spn, name);
  int sop = sa ? sa->op : SPN_NONE;
  /* the builtin-array `[]` / Integer#[] bit-ref arm applies to an integer
     index; in promote mode that index variable may have widened to poly, so
     accept poly too (the index is unboxed where it is used below). */
  int is_index = sop == SPN_INDEX && argc == 1 &&
                 (repr_as_ty(c, argv[0]) == TY_INT || repr_of(c, argv[0]).kind == RK_BOXED);
  /* `fetch(key[, default])` on a poly value that is actually a str/sym-keyed
     hash: without a user `fetch` candidate the dispatch was skipped and the
     call collapsed to default_value (an empty string), dropping the lookup.
     The str/sym-keyed hash arms below handle it, so admit it here. */
  /* Any key kind: the arms below cover the string- and symbol-keyed hashes,
     and the default at the end of the switch answers for every other
     receiver and key. Restricted to those key types, a `fetch` on a
     float-keyed hash emitted no dispatch at all and raised NoMethodError. */
  int is_fetch = sop == SPN_FETCH && (argc == 1 || argc == 2) && nt_ref(nt, id, "block") < 0;
  /* Names a user class can own, replacing the whole dispatch with its arms:
     a Hash or Array arriving at the same call matched nothing and raised
     NoMethodError naming its own class. They end in a runtime helper that
     lets the receiver answer for itself (the default at the switch's end). */
  /* A splatted list is one temp holding an array, not one temp per key, so
     the arms below cannot address the keys at all -- and admitting the name
     into the dispatch is what makes those temps exist. Leave the splat form
     exactly as it was before this arm: whatever the general path emits. */
  int has_splat_arg = nt_argv_has_splat(nt, argv, argc);
  int is_pdelete = sop == SPN_DELETE && argc == 1 && !has_splat_arg;
  int is_pdig = sop == SPN_DIG && argc >= 1 && !has_splat_arg;
  int is_pvalues_at = sop == SPN_VALUES_AT && argc >= 1 && !has_splat_arg;
  /* `xs.first(n)` / `xs.last(n)` on a poly value that is a container at run
     time: the zero-arg forms have had an arm for a long time, the counted
     ones fell through to the raise (#3781 follow-up). */
  int is_pfirstn = (is_endpoint_query(name)) &&
                   argc == 1 && !has_splat_arg;
  int is_include = is_key_query(name) && argc == 1;
  /* intersect? on a poly value that is a builtin array. The typed-receiver
     forms resolve, so only the union receiver was missing an arm and the
     call raised NoMethodError naming Array -- which is what the receiver
     was (#3414). Every array kind coerces to a poly array, so one arm
     covers them all rather than one per element type. */
  int is_intersect = sop == SPN_INTERSECT && argc == 1;
  /* index / rindex / find_index with a VALUE argument on a poly value that
     is an array at run time. include? has had this arm for a long time; the
     index family answering the position rather than a bool was simply never
     added, so the call raised NoMethodError naming Array (#3409). A block
     beside the value is not used (CRuby warns "given block not used"), so
     these builtin arms take the call with or without one. */
  int is_arr_index = (is_index_query(name) && argc == 1) ||
                     /* the two-argument form is String's alone -- Array#index
                        takes one argument -- so only the default arm below
                        answers it, and the array cases stay out (#4149). */
                     ((is_string_index(name)) && argc == 2);
  /* push/<</append on a poly value that is actually a builtin array: the
     array-mutate statement path skips it when a user class also defines the
     name (the value could be that object), so the switch needs a builtin-array
     arm or the append is silently dropped. sp_poly_shl handles every array
     kind; the user arms above cover the object case. */
  int is_push = is_push_alias(name) && argc >= 1;
  /* unshift/prepend are the same arm at the other end: without one they fell
     to the switch's NoMethodError default on a genuine Array (#4320). */
  int is_unshift = (is_prepend_alias(name)) && argc >= 1;
  /* delete(chars) with a string arg: the poly value may be a string even
     when a user class also defines `delete` (the bundled Set does), so the
     switch needs a pre-arm routing to String#delete (doom's
     `data[offset, 8].delete("\x00").upcase` WAD name fields). */
  int is_strdel = sop == SPN_DELETE && argc == 1 &&
                  repr_as_ty(c, argv[0]) == TY_STRING;
  /* partition / rpartition on a boxed String receiver. They have no poly arm of
     their own ahead of the name-collision test -- which is why `split`,
     `upcase` and `strip` survived a same-named user method and these did
     not -- so a genuine String fell to the switch's raising default and
     answered NoMethodError, naming String, for a method String has
     (#4413). A class nothing instantiates no longer takes the name away;
     this is the same hole for one that IS instantiated. */
  int is_strpart = (is_partition_family(name)) &&
                   argc == 1 && repr_as_ty(c, argv[0]) == TY_STRING;
  /* The multi-set forms of count/delete/squeeze (String's alone) when a
     user class also owns the name: the switch needs a String pre-arm or
     a genuine String receiver falls to its NoMethodError default, the
     same hole the single-set delete had (#4195). The String-typed sets
     can be held by either face. */
  int is_strsetop_n = (sop == SPN_STRSETOP ? argc >= 1 : sop == SPN_DELETE && argc >= 2) &&
                      argc <= 8 && !has_splat_arg &&
                      nt_ref(nt, id, "block") < 0;
  if (is_strsetop_n)
    for (int a = 0; a < argc; a++)
      if (repr_as_ty(c, argv[a]) != TY_STRING) { is_strsetop_n = 0; break; }
  /* String's strip family ignores a literal block and converts each set
     with to_str. A user method of the same name gets the original arguments
     and block, so the conversion belongs inside the String arm. */
  if (sop == SPN_STRIP && argc >= 1 && argc <= 8 && !has_splat_arg &&
      nt_kind(nt, argv[argc - 1]) != NK_KeywordHashNode) {
    int blk = nt_ref(nt, id, "block");
    is_strsetop_n = blk < 0 || nt_kind(nt, blk) == NK_BlockNode;
  }
  /* Hash#store when a user class also owns the name: a boxed hash takes
     the runtime store, anything else its own arm or the default (#4195). */
  int is_pstore = sop == SPN_STORE && argc == 2 && !has_splat_arg &&
                  nt_ref(nt, id, "block") < 0;
  /* `s[i] = v` on a boxed String when a user class owns `[]=` (any Struct
     does): the switch has no String arm, so the store was dropped -- see
     emit_poly_str_aset_prearm. An Integer index, a String or Regexp key,
     or a boxed one (an Integer, a Range, a String or a Regexp at run time),
     the forms the builtin path writes back. */
  TyKind straset_k = argc == 2 ? repr_as_ty(c, argv[0]) : TY_UNKNOWN;
  int is_straset = is_element_access(name) && is_store_alias(name) && argc == 2 && !has_splat_arg &&
                   nt_ref(nt, id, "block") < 0 &&
                   (straset_k == TY_INT || straset_k == TY_STRING || straset_k == TY_REGEX || straset_k == TY_POLY);
  /* split(sep) on a boxed String receiver, when a user class also owns `split`
     (the bundled Pathname does) and the dispatch therefore lost the String
     arm. Same hole #3394 closed for the zero-arg form (#3401). */
  int is_strsplit = sop == SPN_SPLIT && argc == 1 &&
                    nt_ref(nt, id, "block") < 0 &&
                    (repr_as_ty(c, argv[0]) == TY_STRING ||
                     repr_as_ty(c, argv[0]) == TY_NIL ||
                     repr_as_ty(c, argv[0]) == TY_REGEX);
  int is_pred = poly_pred_kind(name, argc);
  /* String#encode when a user class also owns `encode`: the String receiver
     needs a pre-arm, or a genuine String falls to the switch's raising
     default -- `content.encode("UTF-8", "binary", invalid: :replace, ...)`
     on an untyped value raised NoMethodError naming String once Active
     Storage's Variation#encode existed (#4452). The same transcode the
     typed and the unshadowed poly receivers take (sp_str_encode); the
     positionals and keywords come from the evaluated temps below. */
  int is_strencode = sop == SPN_ENCODE && argc >= 1 && !has_splat_arg &&
                     nt_ref(nt, id, "block") < 0;
  /* A trailing KeywordHashNode carries the call's keyword arguments: split
     it off so the user-method arms match keyword params by NAME, not by
     position (the whole hash used to flow into the *rest / first keyword
     slot, garbling both -- #3268). Any key and `**` of a named hash, an
     anonymous `**` or a literal are recognized. A key that is not a
     literal Symbol is a keyword too: a String one no keyword parameter
     takes, a computed one (`tr(:key) => 4`) whichever its value names.
     The hash was left whole as one more positional, so `o.m(1, "s" => 2)`
     against `def m(a, k: 1)` raised `wrong number of arguments` where
     CRuby names the unknown keyword. Such a hash is built whole, of any
     key, in source order, like one a `**` brings (kw_ds, kwall_any). */
  int kwh = -1, pos_argc = argc, kw_ds = 0, kw_strkey = 0;
  { NodeKind l_k = nt_kind(nt, argv[argc - 1]);
    if (l_k == NK_KeywordHashNode) {
      int en = 0; const int *els = nt_arr(nt, argv[argc - 1], "elements", &en);
      int plain = en > 0, nds = 0;
      for (int e = 0; e < en; e++) {
        if (nt_kind(nt, els[e]) == NK_AssocSplatNode) {
          if (!poly_kw_splat_ok(c, els[e])) { plain = 0; break; }
          nds++;
          continue;
        }
        int key = nt_ref(nt, els[e], "key");
        if (key < 0) { plain = 0; break; }
        if (nt_kind(nt, key) != NK_SymbolNode) kw_strkey = 1;
      }
      if (plain) { kwh = argv[argc - 1]; pos_argc = argc - 1; kw_ds = nds > 0 || kw_strkey; }
    }
  }
  if (kw_ds) is_strencode = 0;
  int kw_pos = kwh < 0 || kw_ds;
  int ncand = 0;
  for (int k = 0; k < c->nclasses; k++) {
    if (!has_splat_arg && kwh < 0 && cplan_struct_aset(c, k, name, argc)) { ncand++; continue; }
    /* a native class's methods are its declared bindings (#4504), as
       are those of a subclass of one where it does not answer the name
       itself (#9269) */
    int nk = comp_native_binding_class(c, k, name);
    if (nk >= 0) {
      if (!has_splat_arg && c->classes[k].instantiated) {
        for (int n = kw_pos ? pos_argc : argc; n <= argc; n++) {
          int nmi = comp_native_method_find(c, nk, name, n, 0);
          if (nmi >= 0 && native_takes(&c->native_methods[nmi], n)) { ncand++; break; }
        }
      }
      continue;
    }
    int mi = cplan_method_target(c, id, k, name, 0, NULL);
    /* Include if call supplies all required params (pad defaults / truncate
       extras). A collapsed keyword hash funds one of them: without counting
       it, `r.where(cond: 1)` reaching `def where(condition)` looked like an
       arity mismatch, every arm was dropped, and the call lowered to the
       unresolved-method raise (#4030). */
    if (mi < 0) continue;
    { char exp0[600];
      if (poly_arm_count(c, &c->scopes[mi], kwh, pos_argc, -1, exp0, sizeof exp0)) ncand++; }
  }
  /* strftime on a poly value that is really a Time: a nilable Time
     (`created_at : Time?`) is held as a poly sp_RbVal, so `t.strftime(fmt)`
     would otherwise lower to the unresolved-call raise even when the value
     is a genuine Time. Give the switch a SP_BUILTIN_TIME arm so a real Time
     formats and nil/anything-else raises NoMethodError, matching CRuby
     (issue #2457, the family2 nilable value-method dispatch gap). Beside
     user classes that define strftime the Time arm joins theirs, and the
     switch's own default raises (#7334): a program-defined Date left a real
     Time with no arm at all. */
  /* the format may be boxed too: a String formats, anything else raises the
     TypeError CRuby's does (sp_poly_arg_str_chk) */
  int is_strftime = sop == SPN_STRFTIME && argc == 1 &&
                    (repr_as_ty(c, argv[0]) == TY_STRING || repr_as_ty(c, argv[0]) == TY_POLY);
  /* cover? on a container-read Range; gcdlcm on a container-read int
     receiver (#3234): builtin pre-arms, no user candidates required */
  /* `merge` on a poly value that is really a builtin Hash. A user class
     owning the name replaces the whole dispatch with its arms, and a Hash
     arriving at the same call matched nothing and raised NoMethodError
     naming its own class (#4033). The braceless-keyword form is the one
     that gets here, so the argument may be the collapsed hash rather than a
     positional. */
  int is_pmerge = sop == SPN_MERGE && nt_ref(nt, id, "block") < 0 &&
                  !has_splat_arg && (pos_argc >= 1 || kwh >= 0);
  /* join on a poly value that is a builtin array, alongside the user arms.
     The dedicated poly-join arm stands down when a user class owns the name
     (#4071), so without this the Array case reached the raise. */
  int is_pjoin = sop == SPN_JOIN && argc <= 1 && !has_splat_arg &&
                 nt_ref(nt, id, "block") < 0;
  /* ...but only where the argument could BE a separator. The arm passes the
     call's own argument temp into sp_poly_join's const char * slot, so a
     user object there did not compile -- and this arm exists precisely
     because a user class owns the name, which is the program that passes
     one (#4292). Without the arm the builtin case reaches the raise, which
     is what CRuby answers for a non-String separator anyway. */
  if (is_pjoin && argc == 1) {
    TyKind jat = repr_as_ty(c, argv[0]);
    if (!(jat == TY_STRING || jat == TY_POLY || jat == TY_NIL || jat == TY_UNKNOWN))
      is_pjoin = 0;
  }
  /* pack / unpack1 on a poly value that is a builtin container or string,
     alongside the user arms: their own arms stand down when a user class owns
     the name, and without these the builtin case reached the raise -- or, for
     unpack1, read an object through a char * (#4071's shape). */
  int is_unpack1 = sop == SPN_UNPACK1;
  int is_ppack = (sop == SPN_PACK || is_unpack1) &&
                 argc == 1 && !has_splat_arg && nt_ref(nt, id, "block") < 0;
  /* ...and only where the argument could BE a format string, the same guard
     the join arm above carries: the arm passes the call's own argument temp
     into sp_poly_pack's const char * slot, so a user object there did not
     compile -- and this arm exists precisely because a user class owns the
     name, which is the program that passes one (#4319). Without the arm the
     builtin case reaches the raise, which is what CRuby answers for a
     non-String format anyway. */
  if (is_ppack) {
    TyKind pat = repr_as_ty(c, argv[0]);
    if (!(pat == TY_STRING || pat == TY_POLY || pat == TY_UNKNOWN)) is_ppack = 0;
  }
  /* Both arms answer a String, so they can only be emitted where the result
     temp can hold one: the call typed from the user method alone (a Crate,
     say) has no room for the builtin answer, and assigning it there did not
     compile. Standing down leaves the builtin case at the raise, which is the
     trade the dig / values_at arms below already make (#4319). */
  if (is_ppack || is_pjoin) {
    TyKind pjr = repr_as_ty(c, id);
    if (!(pjr == TY_POLY || pjr == TY_STRING || pjr == TY_UNKNOWN)) {
      is_ppack = 0; is_pjoin = 0;
    }
  }
  /* a class of the program's own that defines cover? (a wrapper of a
     Range) takes its arm after the Range pre-arm, when the call answers a
     truth value or a box the pre-arm's answer fits */
  TyKind cvr = repr_as_ty(c, id);
  int is_cover = sop == SPN_COVER && argc == 1 &&
                 (!cplan_recv_user_defines(c, name) || cvr == TY_BOOL || cvr == TY_POLY);
  int is_gcdlcm = sop == SPN_GCDLCM && argc == 1 &&
                  !cplan_recv_user_defines(c, name) && !user_defines_or_reads(c, name) &&
                  cvr == TY_INT_ARRAY;
  /* try_convert on a class known only at run time: a constant receiver
     has its typed emitter, but `[Array, 0][0].try_convert(x)` reached no
     arm at all and the call lowered to the unresolved-method raise. The
     runtime answers by the class's name, as the typed emitters answer by
     the constant's (#2325, #2585). */
  int is_ctryconv = sop == SPN_TRY_CONVERT && argc == 1 && !has_splat_arg && kw_pos &&
                    nt_ref(nt, id, "block") < 0 && !cplan_recv_user_defines(c, name) &&
                    repr_of(c, id).kind == RK_BOXED;
  s->index = is_index;
  s->fetch = is_fetch;
  s->pdelete = is_pdelete;
  s->pdig = is_pdig;
  s->pvalues_at = is_pvalues_at;
  s->pfirstn = is_pfirstn;
  s->include = is_include;
  s->intersect = is_intersect;
  s->arr_index = is_arr_index;
  s->push = is_push;
  s->unshift = is_unshift;
  s->strdel = is_strdel;
  s->strpart = is_strpart;
  s->strsetop_n = is_strsetop_n;
  s->pstore = is_pstore;
  s->straset = is_straset;
  s->strsplit = is_strsplit;
  s->unpack1 = is_ppack && is_unpack1;
  s->str_arm = (is_strdel || is_strpart || is_strencode || is_strsplit ||
                is_strsetop_n || is_index || is_straset || is_unpack1)
             ? cplan_poly_string_arm(c, id, name) : CP_STR_BUILTIN;
  s->pred = is_pred;
  s->strencode = is_strencode;
  s->strftime = is_strftime;
  s->pmerge = is_pmerge;
  s->pjoin = is_pjoin;
  s->ppack = is_ppack;
  s->cover = is_cover;
  s->gcdlcm = is_gcdlcm;
  s->ctryconv = is_ctryconv;
  s->has_splat_arg = has_splat_arg;
  s->kwh = kwh;
  s->pos_argc = pos_argc;
  s->kw_ds = kw_ds;
  s->kw_strkey = kw_strkey;
  s->kw_pos = kw_pos;
  s->ncand = ncand;
}

/* A splatted argument: the first splat's position (splat_a) and whether it
   is the last positional, alone (splat_last); the arms that read one value
   per argument temp stand down. */
void poly_specials_n_splat(Compiler *c, const int *argv, PolySpecialsN *s, int *splat_a, int *splat_last) {
  const NodeTable *nt = c->nt;
  int pos_argc = s->pos_argc;
  if (s->has_splat_arg) {
    int nspl = 0;
    for (int a = 0; a < pos_argc; a++) {
      if (nt_kind(nt, argv[a]) != NK_SplatNode) continue;
      if ((*splat_a) < 0) (*splat_a) = a;
      nspl++;
    }
    (*splat_last) = nspl == 1 && (*splat_a) == pos_argc - 1;
    /* unshift inserts each value at its own index: after a splat that is
       the run time's */
    if (!(*splat_last)) s->unshift = 0;
    /* the builtin arms below read their argument temps one value each,
       but push and unshift, which spread the splat's temp themselves */
    s->index = s->fetch = s->include = s->intersect = s->arr_index = 0;
    s->strdel = s->strpart = s->strsplit = s->pred = 0;
    s->strftime = s->cover = s->gcdlcm = s->pfirstn = 0;
  }
}

static void emit_poly_temp_boxed(Compiler *c, const PolyTemps *T, int a, const char *tn, Buf *b) {
  emit_boxed_repr(c, repr_rendered(c, T->atmp_ty[a], T->atmp_h && T->atmp_h[a]), tn, b);
}
static void str_aset_store_text(Compiler *c, const PolyTemps *T, const char *rv, Buf *out) {
  TyKind vty = T->atmp_ty[1], kty = T->atmp_ty[0];
  char k0[48], v0[24];
  snprintf(k0, sizeof k0, "_t%d", T->atmp[0]);
  snprintf(v0, sizeof v0, "_t%d", T->atmp[1]);
  /* an Integer index rides raw (unboxed from a poly temp in promote mode),
     a String or Regexp key boxed */
  int int_key = repr_as_ty(c, T->argv[0]) == TY_INT;
  buf_printf(out, "%s(%s, ", int_key ? "sp_poly_arr_widen_and_set" : "sp_poly_str_aset_key", rv);
  if (int_key && kty == TY_POLY) buf_printf(out, "sp_poly_arg_i(%s)", k0);
  else if (int_key || kty == TY_POLY) buf_puts(out, k0);
  else emit_poly_temp_boxed(c, T, 0, k0, out);
  buf_puts(out, ", ");
  if (vty == TY_POLY) buf_puts(out, v0);
  else emit_poly_temp_boxed(c, T, 1, v0, out);
  buf_puts(out, ")");
}
void emit_poly_str_aset_prearm(Compiler *c, int recv, const PolySpecialsN *ps, const PolyTemps *T, Buf *b) {
  if (ps->str_arm != CP_STR_BUILTIN || !ps->straset || recv < 0) return;
  if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_STR_ASET, -1, TY_UNKNOWN, PC_SAME);
  int tv = T->tv, tr = T->tr;
  TyKind ret = T->ret, vty = T->atmp_ty[1];
  Buf st; memset(&st, 0, sizeof st);
  char rv[24]; snprintf(rv, sizeof rv, "_t%d", tv);
  str_aset_store_text(c, T, rv, &st);
  buf_puts(b, "if ("); emit_str_kind_test(c, "[]=", STROWN_PUBLIC, b, "_t%d", tv); buf_puts(b, ") { ");
  buf_printf(b, "%s;", st.p);
  if (tr >= 0) {
    char v0[24]; snprintf(v0, sizeof v0, "_t%d", T->atmp[1]);
    buf_printf(b, " _t%d = ", tr);
    if (ret == vty && !(T->atmp_h && T->atmp_h[1])) buf_puts(b, v0);
    else {
      Buf vb; memset(&vb, 0, sizeof vb);
      if (vty == TY_POLY) buf_puts(&vb, v0); else emit_poly_temp_boxed(c, T, 1, v0, &vb);
      if (ret == TY_POLY) buf_puts(b, vb.p);
      else emit_unbox_text(c, is_scalar_ret(ret) ? ret : TY_INT, vb.p, b);
      free(vb.p);
    }
    buf_puts(b, ";");
  }
  buf_puts(b, " }\nelse ");
  free(st.p);
}
/* The dispatch's receiver: a String store whose key or value rebinds a
   local or instance variable receiver (aset_recv_rebinds_only) reads it
   ahead of them, and of a prelude they move ahead of the statement, as
   CRuby reads it; any other call reads it in place. */
void emit_poly_str_aset_recv(Compiler *c, int recv, const PolySpecialsN *ps, const int *argv, Buf *b) {
  if (ps->straset && ps->str_arm == CP_STR_BUILTIN && ps->kw_pos &&
      aset_recv_rebinds_only(c, recv, argv[0], argv[1])) emit_aset_recv_read(c, recv, b);
  else emit_expr(c, recv, b);
}
/* The tag pre-arms of a poly dispatch with arguments, ahead of its cls_id
   switch: a Range's cover?, a class's try_convert, an Integer's gcdlcm and
   bit reference, a String's unpack1, include?, delete, partition, count
   and squeeze, encode, split and index, a Hash's store. */
/* Does the program's reopening of builtin class core (CORE_ARRAY,
   CORE_RANGE) define instance method nm? */
static int core_reopen_answers(Compiler *c, int id, int core, const char *nm) {
  int k = comp_core_class(c, core);
  return k >= 0 && call_answers(c, id, k, nm, 0, NULL);
}

/* The methods sp_trange_send answers for a boxed Range of Times */
static int trange_poly_name(const char *name, int argc) {
  static const char *const z[] = { "begin", "first", "end", "last", "min", "max", "exclude_end?", "to_s",
                                   "inspect", "hash", "frozen?", "to_a", "entries", "size", "count", "sum" };
  static const char *const o[] = { "cover?", "include?", "member?", "===", "==", "eql?", "overlap?" };
  if (argc == 0) return POLY_NAME_IN(z, name);
  if (argc == 1) return POLY_NAME_IN(o, name);
  return 0;
}
static int poly_case_arg_boxed(Compiler *c, const PolyTemps *T, const PolyKw *kw, int a, Buf *ab, Buf *b);
void emit_poly_prearms_n(Compiler *c, const char *name, const PolySpecialsN *ps, const PolyTemps *T, const PolyKw *kw, Buf *b) {
  const NodeTable *nt = c->nt;
  enum { PRN_NONE = 0, PRN_ORANGE_SKIP, PRN_INCLUDE_P, PRN_COUNT };
  static const PolyNameArm k_pre_n[] = {
    {"size",     PRN_ORANGE_SKIP, NULL, 0},
    {"sum",      PRN_ORANGE_SKIP, NULL, 0},
    {"include?", PRN_INCLUDE_P,   NULL, 0},
    {"count",    PRN_COUNT,       NULL, 0},
  };
  const PolyNameArm *pa = POLY_NAME_FIND(k_pre_n, name);
  int pop = pa ? pa->op : PRN_NONE;
  int argc = T->argc, pos_argc = T->pos_argc, kwall = T->kwall, kwn = T->kwn;
  const int *argv = T->argv, *atmp = T->atmp, *kwels = T->kwels, *kwtmp = T->kwtmp;
  const TyKind *atmp_ty = T->atmp_ty, *kwty = T->kwty;
  TyKind ret = T->ret;
  int tv = T->tv, tr = T->tr;
  const char *idxref = T->idxref;
  /* Byte-taking builtin arms read the held handle; boxed arms keep it. */
  char strarg[64];
  poly_strarg_text(c, argc, argv, atmp, atmp_ty, T->atmp_h, strarg, sizeof strarg);
  int is_cover = ps->cover, is_ctryconv = ps->ctryconv, is_gcdlcm = ps->gcdlcm;
  int is_include = ps->include, is_strdel = ps->strdel, is_strpart = ps->strpart;
  int is_strsetop_n = ps->strsetop_n, is_pstore = ps->pstore, is_strencode = ps->strencode;
  int str_builtin = ps->str_arm == CP_STR_BUILTIN;
  int is_strsplit = ps->strsplit, is_index = ps->index;
  /* a boxed Range of Times answers its methods through sp_trange_send, but include? and === the program's
     Range defines are the switch's own arm (not for the super inside it) */
  int rci = comp_core_class(c, CORE_RANGE);
  int reopened = g_range_self_boxed && !g_range_walk_owned && rci >= 0 && (sp_streq(name, "include?") || sp_streq(name, "===")) &&
                 !cplan_builtin_call(c, T->id) && call_answers(c, -1, rci, name, 0, NULL);
  if (!reopened && trange_poly_name(name, pos_argc) && kwn == 0 && pos_argc == argc && !nt_argv_has_splat(nt, argv, argc) &&
      (ret == TY_POLY || is_scalar_ret(ret))) {
    Buf call; memset(&call, 0, sizeof call);
    buf_printf(&call, "sp_trange_send((sp_TimeRange *)_t%d.v.p, \"%s\", %d, ", tv, name, pos_argc);
    if (pos_argc == 0) buf_puts(&call, "sp_box_nil()");
    else if (atmp_ty[0] == TY_POLY) buf_printf(&call, "_t%d", atmp[0]);
    else if (atmp_ty[0] == TY_REGEX) buf_printf(&call, "sp_box_regexp(_t%d)", atmp[0]);
    else { char an[24]; snprintf(an, sizeof an, "_t%d", atmp[0]); emit_poly_temp_boxed(c, T, 0, an, &call); }
    buf_puts(&call, ")");
    buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_TIME_RANGE && _t%d.v.p) { _t%d = ", tv, tv, tv, tr);
    plan_put_result(c, T->id, ret, call.p, b);
    buf_puts(b, "; }\nelse ");
    /* ...and a Range of objects through sp_orange_send, the same names but size and sum */
    if (pop != PRN_ORANGE_SKIP) {
      Buf oc; memset(&oc, 0, sizeof oc);
      buf_printf(&oc, "sp_orange_send((sp_ObjRange *)_t%d.v.p%s", tv, call.p + strlen("sp_trange_send((sp_TimeRange *)_t") + snprintf(NULL, 0, "%d", tv) + strlen(".v.p"));
      buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_OBJ_RANGE && _t%d.v.p) { _t%d = ", tv, tv, tv, tr);
      plan_put_result(c, T->id, ret, oc.p, b);
      buf_puts(b, "; }\nelse ");
      free(oc.p);
    }
    free(call.p);
  }
  /* Range#cover? on a runtime Range receiver (#3234) */
  if (is_cover) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_COVER, -1, TY_UNKNOWN, PC_SAME);
    const char *fn = atmp_ty[0] == TY_POLY ? "cover_poly" : atmp_ty[0] == TY_FLOAT ? "cover_f" : "include";
    /* a Range argument: whether both its ends lie inside, as the typed
       cover?(range) answers -- the Integer test took the sp_Range as a value */
    if (atmp_ty[0] == TY_RANGE)
      buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_RANGE)"
                    " { _t%d = %ssp_range_cover_rng(*(sp_Range *)_t%d.v.p, _t%d)%s; }\nelse ",
                 tv, tv, tr, ret == TY_POLY ? "sp_box_bool(" : "", tv, atmp[0],
                 ret == TY_POLY ? ")" : "");
    /* ...and a boxed one, which sp_range_cover_poly (include?'s too) does
       not read as a Range */
    else if (atmp_ty[0] == TY_POLY) {
      buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_RANGE)"
                    " { _t%d = %ssp_range_cover_val((sp_Range *)_t%d.v.p, _t%d)%s; }\nelse ",
                 tv, tv, tr, ret == TY_POLY ? "sp_box_bool(" : "", tv, atmp[0],
                 ret == TY_POLY ? ")" : "");
      /* a boxed String Range: a String by comparison, a String Range by its
         ends (sp_srange_cover_poly); it answered false */
      buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_STR_RANGE && _t%d.v.p)"
                    " { _t%d = %ssp_srange_cover_poly(_t%d, _t%d)%s; }\nelse ",
                 tv, tv, tv, tr, ret == TY_POLY ? "sp_box_bool(" : "", tv, atmp[0], ret == TY_POLY ? ")" : "");
    }
    /* an argument of another class (a String, an Array, nil) compares
       boxed, as a boxed one does: it went into sp_range_include's sp_int
       slot raw, and did not build */
    else if (!ty_is_int_or_float(atmp_ty[0])) {
      char tn7[24]; snprintf(tn7, sizeof tn7, "_t%d", atmp[0]);
      Buf ab7; memset(&ab7, 0, sizeof ab7); emit_poly_temp_boxed(c, T, 0, tn7, &ab7);
      buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_RANGE)"
                    " { _t%d = %ssp_range_cover_val((sp_Range *)_t%d.v.p, %s)%s; }\nelse ",
                 tv, tv, tr, ret == TY_POLY ? "sp_box_bool(" : "", tv, ab7.p ? ab7.p : "sp_box_nil()",
                 ret == TY_POLY ? ")" : "");
      /* a Float Range covers a Range by its ends, and no other value of
         these classes (sp_frange_cover_val) */
      buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_FLOAT_RANGE && _t%d.v.p)"
                    " { _t%d = %ssp_frange_cover_val(*(sp_FloatRange *)_t%d.v.p, %s)%s; }\nelse ",
                 tv, tv, tv, tr, ret == TY_POLY ? "sp_box_bool(" : "", tv, ab7.p ? ab7.p : "sp_box_nil()",
                 ret == TY_POLY ? ")" : "");
      /* a String Range covers by string comparison, as its === does, and a
         String Range by its ends (sp_srange_cover_poly) */
      buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_STR_RANGE)"
                    " { _t%d = %ssp_srange_cover_poly(_t%d, %s)%s; }\nelse ",
                 tv, tv, tr, ret == TY_POLY ? "sp_box_bool(" : "", tv, ab7.p ? ab7.p : "sp_box_nil()",
                 ret == TY_POLY ? ")" : "");
      free(ab7.p);
    }
    else
    buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_RANGE)"
                  " { _t%d = %ssp_range_%s((sp_Range *)_t%d.v.p, _t%d)%s; }\nelse ",
               tv, tv, tr,
               ret == TY_POLY ? "sp_box_bool(" : "", fn, tv, atmp[0],
               ret == TY_POLY ? ")" : "");
    /* a Float range covers by value (it fell through to false) */
    if (atmp_ty[0] == TY_RANGE)
      buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_FLOAT_RANGE && _t%d.v.p)"
                    " { _t%d = %ssp_frange_cover_rng(*(sp_FloatRange *)_t%d.v.p, _t%d)%s; }\nelse ",
                 tv, tv, tv, tr, ret == TY_POLY ? "sp_box_bool(" : "", tv, atmp[0],
                 ret == TY_POLY ? ")" : "");
    if (atmp_ty[0] == TY_POLY || atmp_ty[0] == TY_FLOAT || atmp_ty[0] == TY_INT) {
      buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_FLOAT_RANGE && _t%d.v.p)"
                    " { _t%d = %s", tv, tv, tv, tr, ret == TY_POLY ? "sp_box_bool(" : "");
      /* a boxed Range argument is covered by its ends, not as a scalar */
      if (atmp_ty[0] == TY_POLY)
        buf_printf(b, "sp_frange_cover_val(*(sp_FloatRange *)_t%d.v.p, _t%d)", tv, atmp[0]);
      /* an Integer against the Float bounds exactly (#7505) */
      else if (atmp_ty[0] == TY_INT) buf_printf(b, "sp_frange_cover_i(*(sp_FloatRange *)_t%d.v.p, _t%d)", tv, atmp[0]);
      else buf_printf(b, "sp_frange_cover(*(sp_FloatRange *)_t%d.v.p, (sp_float)_t%d)", tv, atmp[0]);
      buf_printf(b, "%s; }\nelse ", ret == TY_POLY ? ")" : "");
    }
  }
  /* Klass.try_convert(x) on a class-tagged receiver, checked ahead of
     the cls_id switch: no user class defines the name, so no arm below
     answers it, and the default raises for every other receiver. */
  if (is_ctryconv) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_TRY_CONVERT, -1, TY_UNKNOWN, PC_SAME);
    char an[40]; snprintf(an, sizeof an, "_t%d", atmp[0]);
    buf_printf(b, "if (_t%d.tag == SP_TAG_CLASS) { ", tv);
    if (kwall >= 0)
      buf_printf(b, "if (_t%d->len == 0) { (void)sp_poly_class_try_convert(_t%d, sp_box_nil());"
                    " sp_raise_cls(\"ArgumentError\", \"wrong number of arguments (given 0, expected 1)\"); } ",
                 kwall, tv);
    buf_printf(b, "_t%d = sp_poly_class_try_convert(_t%d, ", tr, tv);
    /* a pattern temp has no boxed spelling in emit_boxed_text (it boxes
       nil there); the node form's sp_box_regexp is the one to use */
    if (atmp_ty[0] == TY_REGEX) buf_printf(b, "sp_box_regexp(%s)", an);
    else emit_poly_temp_boxed(c, T, 0, an, b);
    buf_puts(b, "); }\nelse ");
  }
  /* Integer#gcdlcm on a runtime int receiver (#3234): [gcd, lcm] */
  if (is_gcdlcm) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_GCDLCM, -1, TY_UNKNOWN, PC_SAME);
    char ax[64];
    if (atmp_ty[0] == TY_POLY) snprintf(ax, sizeof ax, "sp_poly_arg_i_msg(_t%d, \"not an integer\")", atmp[0]);
    else snprintf(ax, sizeof ax, "_t%d", atmp[0]);
    int tg2 = ++g_tmp;
    buf_printf(b, "if (_t%d.tag == SP_TAG_INT) { sp_IntArray *_t%d = sp_IntArray_new(); SP_GC_ROOT(_t%d);"
                  " sp_IntArray_push(_t%d, sp_gcd(_t%d.v.i, %s));"
                  " sp_IntArray_push(_t%d, sp_lcm(_t%d.v.i, %s)); _t%d = ",
               tv, tg2, tg2, tg2, tv, ax, tg2, tv, ax, tr);
    if (ret == TY_POLY) buf_printf(b, "sp_box_int_array(_t%d)", tg2);
    else if (ret == TY_INT_ARRAY) buf_printf(b, "_t%d", tg2);
    else buf_printf(b, "(sp_int)(uintptr_t)_t%d", tg2);
    buf_puts(b, "; }\nelse ");
  }
  /* A boxed String takes the builtin here when the call plan selects it.
     A reopened or versioned String method has its own class arm. */
  if (str_builtin && ps->unpack1) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_UNPACK1, -1, TY_UNKNOWN, PC_SAME);
    buf_puts(b, "if ("); emit_str_kind_test(c, name, STROWN_PUBLIC, b, "_t%d", tv);
    buf_puts(b, ") { ");
    /* The format's to_str can grow the receiver. Only borrow the receiver
       bytes after that conversion, while the format bytes are rooted. */
    const char *format = strarg;
    char ftmp[32];
    if (atmp_ty[0] == TY_POLY) {
      int t = ++g_tmp;
      emit_root_cstrf(b, t, " ", "sp_poly_arg_str_chk(_t%d)", atmp[0]);
      snprintf(ftmp, sizeof ftmp, "_t%d", t);
      format = ftmp;
    }
    Buf ub = {0};
    buf_printf(&ub, "sp_str_unpack1(sp_rbval_string_bytes(_t%d), %s)", tv, format);
    buf_printf(b, "_t%d = ", tr);
    if (ret == TY_POLY) buf_puts(b, ub.p ? ub.p : "");
    else emit_unbox_text(c, is_scalar_ret(ret) ? ret : TY_INT, ub.p ? ub.p : "", b);
    buf_puts(b, "; }\nelse ");
    free(ub.p);
  }
  /* include? on a boxed String: the receiver temp keeps the handle for
     the mutating arms. This arm borrows bytes through sp_poly_recv_s.
     A user arm can widen the dispatch result to poly (#4072, #4279). */
  /* String answers include? alone (member?/key? are NoMethodError), and
     its argument must be a String: another class is CRuby's TypeError,
     and a boxed one is checked at run time. */
  if (is_include) if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_INCLUDE, -1, TY_UNKNOWN, PC_SAME);
  if (is_include && pop != PRN_INCLUDE_P) {
    buf_puts(b, "if ("); emit_str_kind_test(c, name, STROWN_PUBLIC, b, "_t%d", tv);
    buf_printf(b, ") sp_raise_poly_nomethod(\"%s\", _t%d);\nelse ", name, tv);
    /* key? and has_key? are Hash methods: an Array or a Range raises
       NoMethodError, where the include? arms below returned its membership */
    /* (each family's guard stands apart: a reopened Array's key? leaves a
       Range's NoMethodError, and an Array subclass with its own key? takes
       its own arm, emit_arysub_own_name_exclusions) */
    int kq_ary = !is_membership_alias(name) && !core_reopen_answers(c, -1, CORE_ARRAY, name);
    int kq_rng = !is_membership_alias(name) && !core_reopen_answers(c, -1, CORE_RANGE, name);
    if (kq_ary || kq_rng) {
      buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && (", tv);
      if (kq_ary) {
        Buf ex; memset(&ex, 0, sizeof ex);
        emit_arysub_own_name_exclusions(c, T->id, name, &ex, tv);
        buf_printf(b, ex.p ? "(sp_poly_is_array_kind(_t%d.cls_id)%s)" : "sp_poly_is_array_kind(_t%d.cls_id)%s", tv, ex.p ? ex.p : "");
        free(ex.p);
      }
      if (kq_ary && kq_rng) buf_puts(b, " || ");
      if (kq_rng)
        buf_printf(b, "_t%d.cls_id == SP_BUILTIN_RANGE || _t%d.cls_id == SP_BUILTIN_FLOAT_RANGE ||"
                      " _t%d.cls_id == SP_BUILTIN_OBJ_RANGE || _t%d.cls_id == SP_BUILTIN_TIME_RANGE", tv, tv, tv, tv);
      buf_printf(b, ")) sp_raise_poly_nomethod(\"%s\", _t%d);\nelse ", name, tv);
    }
  }
  /* (a String narrowed out of a boxed slot is held as that box: the boxed
     arm below reads it) */
  else if (is_include && repr_as_ty(c, argv[0]) == TY_STRING && atmp_ty[0] != TY_POLY)
    { buf_puts(b, "if ("); emit_str_kind_test(c, name, STROWN_PUBLIC, b, "_t%d", tv);
      buf_printf(b, ") { _t%d = %ssp_str_include(sp_poly_recv_s(_t%d, \"include?\"), %s)%s; }\nelse ",
                 tr, ret == TY_POLY ? "sp_box_bool(" : "", tv, strarg,
                 ret == TY_POLY ? ")" : ""); }
  else if (is_include) {
    Buf ab6; memset(&ab6, 0, sizeof ab6);
    char tn6[24]; snprintf(tn6, sizeof tn6, "_t%d", atmp[0]);
    if (atmp_ty[0] == TY_POLY) buf_puts(&ab6, tn6);
    else emit_poly_temp_boxed(c, T, 0, tn6, &ab6);
    /* The needle's to_str may grow the held receiver before the search. */
    int needle = ++g_tmp;
    buf_puts(b, "if ("); emit_str_kind_test(c, name, STROWN_PUBLIC, b, "_t%d", tv);
    buf_printf(b, ") { const char *_t%d = sp_poly_arg_str_chk(%s); SP_GC_ROOT_STR(_t%d);"
                  " _t%d = %ssp_str_include(sp_poly_recv_s(_t%d, \"include?\"), _t%d)%s; }\nelse ",
               needle, ab6.p ? ab6.p : "sp_box_nil()", needle,
               tr, ret == TY_POLY ? "sp_box_bool(" : "", tv, needle,
               ret == TY_POLY ? ")" : "");
    free(ab6.p);
  }
  /* delete(chars) on a boxed String receiver: String#delete, boxed when the
     dispatch result stays poly. */
  if (str_builtin && is_strdel && (ret == TY_POLY || ret == TY_STRING)) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_STR_DELETE, -1, TY_UNKNOWN, PC_SAME);
    buf_puts(b, "if ("); emit_str_kind_test(c, name, STROWN_PUBLIC, b, "_t%d", tv);
    buf_printf(b, ") { _t%d = ", tr);
    if (ret == TY_POLY) buf_printf(b, "sp_box_str_new(sp_str_delete(sp_rbval_string_bytes(_t%d), %s))", tv, strarg);
    else buf_printf(b, "sp_str_delete(sp_rbval_string_bytes(_t%d), %s)", tv, strarg);
    buf_puts(b, "; }\nelse ");
  }
  /* partition / rpartition on a boxed String receiver: sp_str_partition answers
     the sp_StrArray CRuby's three-element result is, boxed when a user arm
     widened the dispatch's result to poly. */
  if (str_builtin && is_strpart && (ret == TY_POLY || ret == TY_STR_ARRAY)) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_STR_PARTITION, -1, TY_UNKNOWN, PC_SAME);
    buf_puts(b, "if ("); emit_str_kind_test(c, name, STROWN_PUBLIC, b, "_t%d", tv);
    buf_printf(b, ") { _t%d = ", tr);
    if (ret == TY_POLY)
      buf_printf(b, "sp_box_str_array(sp_str_%s(sp_rbval_string_bytes(_t%d), %s))", name, tv, strarg);
    else
      buf_printf(b, "sp_str_%s(sp_rbval_string_bytes(_t%d), %s)", name, tv, strarg);
    buf_puts(b, "; }\nelse ");
  }
  /* The set operation owns the builtin base String arm. Reopened methods
     and subclass receivers reach the class switch below. */
  if (is_strsetop_n && ps->str_arm != CP_STR_NONE) {
    int is_cnt = pop == PRN_COUNT;
    if ((is_cnt && (ret == TY_POLY || ret == TY_INT)) ||
        (!is_cnt && (ret == TY_POLY || ret == TY_STRING))) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_STR_SETOP, -1, TY_UNKNOWN, PC_SAME);
      if (ps->str_arm == CP_STR_UNDEF) {
        buf_printf(b, "if (sp_rbval_is_string(_t%d) && !sp_poly_is_str_subclass(_t%d)) { ", tv, tv);
        int first = g_tmp + 1;
        g_tmp += argc;
        for (int a = 0; a < argc; a++) {
          char arg[32];
          snprintf(arg, sizeof arg, "_t%d", atmp[a]);
          buf_printf(b, "sp_RbVal _t%d = ", first + a);
          emit_poly_temp_boxed(c, T, a, arg, b);
          buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ", first + a);
        }
        buf_printf(b, "sp_raise_nomethod(sp_nomethod_msg_args(\"%s\", _t%d, %d, (sp_RbVal[]){", name, tv, argc);
        for (int a = 0; a < argc; a++) buf_printf(b, "%s_t%d", a ? ", " : "", first + a);
        buf_puts(b, "})); }\nelse ");
      } else {
        buf_puts(b, "if (");
        emit_str_kind_test(c, name, STROWN_PUBLIC, b, "_t%d", tv);
        buf_puts(b, ") { ");
        char sets[256]; int sl;
        sl = snprintf(sets, sizeof sets, "(const char *[]){");
        for (int a = 0; a < argc && sl < (int)sizeof sets - 16; a++) {
          int t = atmp[a];
          /* A later set read can allocate before the helper consumes this one. */
          if (ty_is_string(atmp_ty[a])) {
            /* (a String temp held as a handle is read out of it; one held
               as its bytes is already the text) */
            if (T->atmp_h && T->atmp_h[a]) {
              t = ++g_tmp;
              emit_root_cstrf(b, t, " ", "sp_strbuf_read(_t%d)", atmp[a]);
            }
          } else {
            char arg[32];
            snprintf(arg, sizeof arg, "_t%d", t);
            t = ++g_tmp;
            buf_printf(b, "const char *_t%d = sp_poly_arg_str_chk(", t);
            emit_poly_temp_boxed(c, T, a, arg, b);
            buf_printf(b, "); SP_GC_ROOT_STR(_t%d); ", t);
          }
          sl += snprintf(sets + sl, sizeof sets - (size_t)sl, "%s_t%d", a ? ", " : "", t);
        }
        snprintf(sets + sl, sizeof sets - (size_t)sl, "}, %d", argc);
        char call[384];
        snprintf(call, sizeof call, "sp_str_%s_n(sp_poly_recv_s(_t%d, \"%s\"), %s)", name, tv, name, sets);
        buf_printf(b, "_t%d = ", tr);
        if (ret == TY_POLY) buf_printf(b, "%s(%s)", is_cnt ? "sp_box_int" : "sp_box_str_new", call);
        /* A nullable integer result slot takes the count with its nil flag. */
        else if (is_cnt && plan_slot_oint(c, T->id, ret)) buf_printf(b, "sp_oint_of(%s)", call);
        else buf_puts(b, call);
        buf_puts(b, "; }\nelse ");
      }
    }
  }
  /* Hash#store on a boxed hash receiver (#4195) */
  if (is_pstore && ret == TY_POLY) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_STORE, -1, TY_UNKNOWN, PC_SAME);
    buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(_t%d.cls_id)) { ", tv, tv);
    /* (keywords were split off for the user's arms: the Hash stores them as one) */
    Buf key = {0}, value = {0};
    poly_case_arg_boxed(c, T, kw, 0, &key, b);
    int held = poly_case_arg_boxed(c, T, kw, 1, &value, b);
    buf_printf(b, "_t%d = sp_poly_store(_t%d, %s, %s);%s }\nelse ", tr, tv, key.p, value.p, held ? " }" : "");
    free(key.p); free(value.p);
  }
  /* encode(enc[, from][, invalid:, undef:, replace:]) on a boxed String */
  if (str_builtin && is_strencode && pos_argc <= 2 && (ret == TY_POLY || ret == TY_STRING)) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_STR_ENCODE, -1, TY_UNKNOWN, PC_SAME);
    Buf eb; memset(&eb, 0, sizeof eb);
    buf_printf(&eb, "sp_str_encode(sp_rbval_string_bytes(_t%d), %d", tv, pos_argc);
    for (int a = 0; a < 2; a++) {
      buf_puts(&eb, ", ");
      if (a < pos_argc) {
        char tn[32]; snprintf(tn, sizeof tn, "_t%d", atmp[a]);
        if (atmp_ty[a] == TY_POLY) buf_puts(&eb, tn); else emit_poly_temp_boxed(c, T, a, tn, &eb);
      }
      else buf_puts(&eb, "sp_box_nil()");
    }
    static const char *const EKW[] = { "invalid", "undef", "replace" };
    for (int k = 0; k < 3; k++) {
      buf_puts(&eb, ", ");
      int found = -1;
      for (int e = 0; e < kwn; e++) {
        int key = nt_ref(nt, kwels[e], "key");
        const char *kn = key >= 0 ? nt_str(nt, key, "value") : NULL;
        if (kn && sp_streq(kn, EKW[k])) found = e;   /* the last one binds */
      }
      if (found >= 0) {
        char tn[32]; snprintf(tn, sizeof tn, "_t%d", kwtmp[found]);
        if (kwty[found] == TY_POLY) buf_puts(&eb, tn); else emit_boxed_text(c, kwty[found], tn, &eb);
      }
      else buf_puts(&eb, "sp_box_nil()");
    }
    buf_puts(&eb, ")");
    /* an option the runtime does not read changes the bytes (xml:, the
       newline ones): the String raises rather than answer without it */
    const char *unread = encode_opt_unread(nt, kwels, kwn);
    if (unread) {
      eb.len = 0;
      buf_printf(&eb, "(sp_raise_cls(\"NotImplementedError\", \"String#encode with the %s: option\"), (const char *)0)",
                 unread);
    }
    buf_puts(b, "if ("); emit_str_kind_test(c, name, STROWN_PUBLIC, b, "_t%d", tv);
    buf_printf(b, ") { _t%d = ", tr);
    if (ret == TY_POLY) buf_printf(b, "sp_box_str_new(%s)", eb.p); else buf_puts(b, eb.p);
    buf_puts(b, "; }\nelse ");
    free(eb.p);
  }
  /* split(sep) on a boxed String receiver. A nil separator splits on
     whitespace, as CRuby's does. */
  if (str_builtin && is_strsplit && (ret == TY_STR_ARRAY || ret == TY_POLY_ARRAY || ret == TY_POLY)) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_STR_SPLIT_N, -1, TY_UNKNOWN, PC_SAME);
    TyKind sat = repr_as_ty(c, argv[0]);
    char call[192];
    if (sat == TY_NIL) snprintf(call, sizeof call, "sp_str_split_ws(sp_rbval_string_bytes(_t%d))", tv);
    else if (sat == TY_REGEX) snprintf(call, sizeof call, "sp_re_split(_t%d, sp_rbval_string_bytes(_t%d))", atmp[0], tv);
    else snprintf(call, sizeof call, "sp_str_split_drop_trailing(sp_rbval_string_bytes(_t%d), %s)", tv, strarg);
    buf_puts(b, "if ("); emit_str_kind_test(c, name, STROWN_PUBLIC, b, "_t%d", tv);
    buf_printf(b, ") { _t%d = ", tr);
    if (ret == TY_STR_ARRAY) buf_puts(b, call);
    else if (ret == TY_POLY_ARRAY) buf_printf(b, "sp_StrArray_to_poly_fmt(%s)", call);
    else buf_printf(b, "sp_box_str_array(%s)", call);
    buf_puts(b, "; }\nelse ");
  }
  /* Integer#[N] bit-extraction: poly recv may hold a tagged int */
  if (is_index) {
    /* A boxed index need not be an Integer: a Range with a boxed end is
       boxed too (`a[cut..]`). The Integer, String and Array arms below
       read the index as an Integer and raised TypeError for it, so any
       other index on those receivers takes the generic lookup, as it does
       where no user class defines `[]`. */
    if (atmp_ty[0] == TY_POLY && ret == TY_POLY) {
      buf_printf(b, "if (_t%d.tag != SP_TAG_INT && (_t%d.tag == SP_TAG_INT || ", atmp[0], tv);
      if (str_builtin) {
        emit_str_kind_test(c, name, STROWN_PUBLIC, b, "_t%d", tv);
        buf_puts(b, " || ");
      }
      buf_printf(b, "(_t%d.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_t%d.cls_id)", tv, tv);
      emit_arysub_own_name_exclusions(c, T->id, name, b, tv);
      buf_printf(b, "))) { _t%d = sp_poly_index_poly(_t%d, _t%d); }\nelse ", tr, tv, atmp[0]);
    }
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_INT_BITREF, -1, TY_UNKNOWN, PC_SAME);
    if (ret == TY_POLY)
      buf_printf(b, "if (_t%d.tag == SP_TAG_INT) { _t%d = sp_box_int(sp_int_bit(_t%d.v.i, %s)); }\nelse ", tv, tr, tv, idxref);
    else
      buf_printf(b, "if (_t%d.tag == SP_TAG_INT) { _t%d = sp_int_bit(_t%d.v.i, %s); }\nelse ", tv, tr, tv, idxref);
    /* String#[int]: a poly value that is really a String (e.g. a method
       with multiple return paths widened to poly) answers `[]` with the
       single character at the index, or nil. The cls_id switch below only
       covers SP_TAG_OBJ variants, so without this tag arm a String receiver
       fell through and returned the seed (nil/0). */
    if (str_builtin && (ret == TY_POLY || ret == TY_STRING)) {
      buf_puts(b, "if ("); emit_str_kind_test(c, name, STROWN_PUBLIC, b, "_t%d", tv);
      buf_printf(b, ") { _t%d = %ssp_str_char_at_or_nil(sp_rbval_string_bytes(_t%d), %s)%s; }\nelse ",
                 tr, ret == TY_POLY ? "sp_box_str_fresh(" : "", tv, idxref, ret == TY_POLY ? ")" : "");
    }
  }
}

/* The pre-arms of a poly dispatch with arguments after its tag pre-arms:
   the block a candidate takes, hoisted once as a proc (its temp is the
   result), a class value's class-side arms, a callable value's call (with
   the keyword split rebuilt as the trailing hash, or a lone splat spread).
   atmp and atmp_ty are the dispatch's own: the callable's keyword hash
   takes the slot after the positionals. */
void emit_poly_prearms_n_blk(Compiler *c, int id, const char *name, const PolySpecialsN *ps, const PolyTemps *T,
                            int *atmp, TyKind *atmp_ty, const PolyKw *kw, const int *htmp, int is_setter_val,
                            int splat_a, int splat_last, int stk, int blk_tmp2, Buf *b) {
  const NodeTable *nt = c->nt;
  int argc = T->argc, pos_argc = T->pos_argc, kwall = T->kwall, kwh = ps->kwh;
  const int *argv = T->argv;
  TyKind ret = T->ret;
  int tv = T->tv, tr = T->tr;
  int kw_pos = ps->kw_pos, has_splat_arg = ps->has_splat_arg;
  int called = 0;
  /* a class-valued receiver dispatches class-side, ahead of the instance
     arms (#4218). */
  int cls_side = emit_poly_cls_value_prearm(c, id, name, pos_argc, atmp, atmp_ty, T->atmp_h, htmp, kw, tv,
                                            is_setter_val ? -1 : tr, ret, blk_tmp2, b);
  if (!cls_side && g_cgp.needs_class_machinery && argc == pos_argc && !has_splat_arg)
    emit_poly_class_row(c, name, T, b);
  /* a boxed Proc/Curry/Method in a slot a user `call`/`[]` shadows (#4395);
     the keyword split binds by name to a user candidate, so skip it. A
     splatted argument is one temp holding an array, not one temp per
     value, so the positional publish sequence below cannot spread it. */
  if (kw_pos && !has_splat_arg) {
    if (kwall >= 0) {
      for (int e = 0; e < 2; e++) {
        char kg[48];
        snprintf(kg, sizeof kg, "_t%d->len %s 0 && ", kwall, e ? ">" : "==");
        called |= emit_poly_callable_prearm(c, id, name, pos_argc + e, atmp, atmp_ty, T->atmp_h, kg, tv, tr, ret,
                                            e ? 2 : 3, blk_tmp2, b);
      }
    }
    else called = emit_poly_callable_prearm(c, id, name, argc, atmp, atmp_ty, T->atmp_h, NULL, tv, tr, ret,
                                            argc == 0 ? 0 : nt_argv_kwh(nt, argv, argc) >= 0 ? 2 : 1,
                                            blk_tmp2, b);
  }
  else if (kwh >= 0 && !has_splat_arg && is_call_or_yield(name)) {
    /* The keyword split has no hash for a callable to take: the one built
       from the per-key temps ahead of the pre-arms (emit_poly_callable_kwh_decl,
       the dispatch declared it where a declaration can stand), passed as
       the trailing argument marked as keywords. */
    int kht = T->kwh_tmp;
    if (kht <= 0) kht = emit_poly_callable_kwh_decl(c, name, ps, T, kw, b);
    atmp[pos_argc] = kht;
    atmp_ty[pos_argc] = TY_SYM_POLY_HASH;
    called = emit_poly_callable_prearm(c, id, name, argc, atmp, atmp_ty, T->atmp_h, NULL, tv, tr, ret, 2, blk_tmp2, b);
  }
  else if (splat_last) {
    char kwpos[40] = "1";
    if (stk >= 0) {
      if (kwall >= 0) snprintf(kwpos, sizeof kwpos, "(_t%d->len > 0 ? 2 : 3)", kwall);
      else strcpy(kwpos, "2");
    }
    called = emit_poly_callable_spread_prearm(c, id, name, splat_a, atmp, atmp_ty, T->atmp_h,
                                              stk >= 0 ? stk : atmp[splat_a], kwpos, blk_tmp2, tv, tr, ret, b);
  }
  else if (splat_a >= 0 && is_call_alias(name))
    unsupported(c, id, "a splat before other arguments into a method called on a value of more than one type");
  if (called && g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_CALLABLE, -1, TY_UNKNOWN, PC_SAME);
}

/* The Hash a callable (a Proc, a Curry, a Method) takes for a keyword
   split, declared and filled ahead of every pre-arm: the class-value and
   the tag pre-arms end in `else `, where a declaration cannot stand, and
   its scope would end before the callable arm reads it (#8646). Filled
   only when the slot holds a callable, as before. Answers the temp, or 0
   when the dispatch has no such arm. */
int emit_poly_callable_kwh_decl(Compiler *c, const char *name, const PolySpecialsN *ps, const PolyTemps *T,
                                const PolyKw *kw, Buf *b) {
  if (ps->kwh < 0 || ps->has_splat_arg || ps->kw_pos || !is_call_or_yield(name)) return 0;
  int kht = ++g_tmp, tv = T->tv;
  buf_printf(b, "sp_SymPolyHash *_t%d = NULL; SP_GC_ROOT(_t%d); "
                "if (_t%d.tag == SP_TAG_OBJ && (_t%d.cls_id == SP_BUILTIN_PROC"
                " || _t%d.cls_id == SP_BUILTIN_CURRY || _t%d.cls_id == SP_BUILTIN_METHOD)) _t%d = ",
             kht, kht, tv, tv, tv, tv, kht);
  emit_kwh_sym_hash(c, kw, NULL, b);
  buf_puts(b, "; ");
  return kht;
}

/* A builtin arm's argument a, boxed, into ab: its temp, or for the keyword
   hash (which has no temp; the keywords were split off) a Hash built from
   them, as CRuby hands a method without keywords one. That Hash is held
   in a rooted temp opened in b: 1 when the caller must close it with `}`. */
static int poly_case_arg_boxed(Compiler *c, const PolyTemps *T, const PolyKw *kw, int a, Buf *ab, Buf *b) {
  if (kw && kw->kwh >= 0 && a >= T->pos_argc) {
    int th = ++g_tmp;
    buf_printf(b, " { sp_RbVal _t%d = ", th);
    emit_kwh_pos_hash(c, kw, 1, b);
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d);", th);
    buf_printf(ab, "_t%d", th);
    return 1;
  }
  char tn[32]; snprintf(tn, sizeof tn, "_t%d", T->atmp[a]);
  if (T->atmp_ty[a] == TY_POLY) buf_puts(ab, tn);
  else emit_poly_temp_boxed(c, T, a, tn, ab);
  return 0;
}

/* Is element argument a a keyword hash of `**h` splats alone, which is no
   argument when it is empty, as CRuby hands a method without keywords none? */
static int poly_case_kw_may_vanish(Compiler *c, const PolyTemps *T, const PolyKw *kw, int a) {
  return kw && kw->kwh >= 0 && a >= T->pos_argc && nt_kwh_splats_only(c->nt, kw->kwh);
}

/* The `if` ahead of the statement that hands element argument a (its text
   ab) to an Array: such a hash is handed on only when it is not empty. */
static void poly_case_kw_elem_guard(Compiler *c, const PolyTemps *T, const PolyKw *kw, int a, const Buf *ab, Buf *b) {
  if (ab->p && poly_case_kw_may_vanish(c, T, kw, a))
    buf_printf(b, " if (sp_poly_length(%s) != 0)", ab->p);
}

/* An Array arm's values whose count only the run knows: one of them is a
   splat or a keyword hash of `**h` splats alone. Such a call hands every
   value to the runtime's many-value entry (sp_poly_push_n,
   sp_poly_insert_n), which checks the receiver frozen first, as CRuby
   does, so it raises even when no value is given. */
static int poly_case_values_counted_at_run(Compiler *c, const PolyTemps *T, const PolyKw *kw) {
  for (int a = 0; a < T->argc; a++)
    if (nt_kind(c->nt, T->argv[a]) == NK_SplatNode || poly_case_kw_may_vanish(c, T, kw, a)) return 1;
  return 0;
}

/* The list of such a call's values, in order: a lone splat's own list, or
   one gathered from a splat's elements and each written value, such a hash
   only when it is not empty. Writes the statements ahead, inside the arm's
   block, and answers the list's temp. */
static int poly_case_value_list(Compiler *c, const PolyTemps *T, const PolyKw *kw, Buf *b) {
  if (T->argc == 1 && nt_kind(c->nt, T->argv[0]) == NK_SplatNode) return T->atmp[0];
  int tl = ++g_tmp;
  buf_puts(b, " "); emit_root_new(b, "sp_PolyArray", tl, "");
  for (int a = 0; a < T->argc; a++) {
    if (nt_kind(c->nt, T->argv[a]) == NK_SplatNode) {
      int ti = ++g_tmp;
      buf_printf(b, " for (sp_int _t%d = 0; _t%d < sp_PolyArray_length(_t%d); _t%d++)"
                    " sp_PolyArray_push(_t%d, sp_PolyArray_get(_t%d, _t%d));",
                 ti, ti, T->atmp[a], ti, tl, T->atmp[a], ti);
      continue;
    }
    Buf ab; memset(&ab, 0, sizeof ab);
    int kb = poly_case_arg_boxed(c, T, kw, a, &ab, b);
    poly_case_kw_elem_guard(c, T, kw, a, &ab, b);
    buf_printf(b, " sp_PolyArray_push(_t%d, %s);", tl, ab.p ? ab.p : "sp_box_nil()");
    if (kb) buf_puts(b, " }");
    free(ab.p);
  }
  return tl;
}

/* The same list as one of the call's own, for an arm that runs Ruby code (a
   to_s) between its values: a lone splat's is the caller's Array, which that
   code may change. */
static int poly_case_own_value_list(Compiler *c, const PolyTemps *T, const PolyKw *kw, Buf *b) {
  int tl = poly_case_value_list(c, T, kw, b);
  if (tl != T->atmp[0]) return tl;
  int to = ++g_tmp;
  buf_printf(b, " sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d); sp_PolyArray_append_all(_t%d, _t%d);",
             to, to, to, tl);
  return to;
}

/* The program's root method as the dispatch's default (emit_poly_root_default),
   which reads each keyword's value from the temp the dispatch evaluated it
   into: the keyword hash has no temp of its own, and the call would run its
   values again. */
static int emit_poly_root_default_kw(Compiler *c, int id, int recv, const char *name, const PolyTemps *T,
                                     const PolyKw *kw, int tr, Buf *b) {
  int mark = g_argov.n;
  for (int e = 0; kw->kwtmp && e < kw->kwn; e++) {
    int v = nt_ref(c->nt, kw->kwels[e], "value");
    if (v >= 0) bind_poly_arg_temp(c, v, kw->kwty[e], kw->kwtmp[e]);
  }
  int whole = emit_poly_root_default(c, id, recv, name, T->argc, T->argv, T->atmp, T->atmp_ty, T->atmp_h, T->ret, T->tv, tr, b);
  view_unbind(mark);
  return whole;
}

/* The builtin `case` arms a poly dispatch with arguments writes after its
   class arms: an Array's index, push, unshift, pack, join, include?,
   index and intersect?, an IO's write, read and the rest, a Time's
   strftime, a Hash's `[]` and fetch by key kind, a predicate. */
void emit_poly_cases_n(Compiler *c, int id, const char *name, const PolySpecialsN *ps, const PolyTemps *T,
                       const PolyKw *kw, int splat_a, int is_aref, int is_fetch, Buf *b) {
  const NodeTable *nt = c->nt;
  int argc = T->argc, pos_argc = T->pos_argc, kwh = ps->kwh;
  const int *argv = T->argv, *atmp = T->atmp;
  const TyKind *atmp_ty = T->atmp_ty;
  TyKind ret = T->ret;
  int tv = T->tv, tr = T->tr;
  const char *idxref = T->idxref;
  char strarg[64];
  poly_strarg_text(c, argc, argv, atmp, atmp_ty, T->atmp_h, strarg, sizeof strarg);
  int is_index = ps->index, is_unshift = ps->unshift, is_push = ps->push, is_ppack = ps->ppack;
  int is_pjoin = ps->pjoin, is_include = ps->include, is_arr_index = ps->arr_index;
  int is_intersect = ps->intersect, is_strftime = ps->strftime, is_pred = ps->pred;
  enum {
    CN_NONE = 0, CN_TIMEOUT_SET, CN_MAX_SET, CN_READ_NB, CN_READPARTIAL,
    CN_SETSOCKOPT, CN_WRITE, CN_SYSWRITE, CN_PUTS_PRINT, CN_PUTC, CN_PRINTF, CN_SEEK_READ,
    CN_PUSH, CN_SHL, CN_INCLUDE_P, CN_KEY_P, CN_RINDEX, CN_FIND_INDEX
  };
  static const PolyNameArm k_cases_n[] = {
    {"timeout=", CN_TIMEOUT_SET, NULL, 0}, {"max=", CN_MAX_SET, NULL, 0}, {"read_nonblock", CN_READ_NB, NULL, 0},
    {"readpartial", CN_READPARTIAL, NULL, 0}, {"sysread", CN_READPARTIAL, NULL, 1},
    {"setsockopt", CN_SETSOCKOPT, NULL, 0}, {"write", CN_WRITE, NULL, 0}, {"syswrite", CN_SYSWRITE, NULL, 0},
    {"puts", CN_PUTS_PRINT, NULL, 1}, {"print", CN_PUTS_PRINT, NULL, 0}, {"putc", CN_PUTC, NULL, 0},
    {"printf", CN_PRINTF, NULL, 0},
    {"seek", CN_SEEK_READ, NULL, 1}, {"read", CN_SEEK_READ, NULL, 0}, {"push", CN_PUSH, NULL, 0},
    {"<<", CN_SHL, NULL, 0}, {"include?", CN_INCLUDE_P, NULL, 0}, {"key?", CN_KEY_P, NULL, 0},
    {"rindex", CN_RINDEX, NULL, 0}, {"find_index", CN_FIND_INDEX, NULL, 0},
  };
  const PolyNameArm *ca = POLY_NAME_FIND(k_cases_n, name);
  int cop = ca ? ca->op : CN_NONE;
  if (is_index) {
    emit_poly_index_cases(ret, tr, tv, idxref, plan_slot_oint(c, id, ret), b);
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_INDEX_CASES, -1, TY_UNKNOWN, PC_SAME);
  }
  switch (cop) {
  case CN_TIMEOUT_SET:
    if (argc == 1 && kwh < 0 && splat_a < 0) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_IO_TIMEOUT, -1, TY_UNKNOWN, PC_SAME);
      int tf = ++g_tmp;
      buf_printf(b, " case SP_BUILTIN_IO: { sp_File *_t%d = (sp_File *)_t%d.v.p; ", tf, tv);
      emit_stat_handle_nomethod(tf, tv, name, b);
      Buf arg = {0};
      int held = poly_case_arg_boxed(c, T, kw, 0, &arg, b);
      buf_printf(b, "sp_File_set_timeout(_t%d, %s); ", tf, arg.p ? arg.p : "sp_box_nil()");
      if (held) buf_puts(b, " }");
      free(arg.p);
      if (!call_is_setter_assign(nt, id)) {
        if (ret == TY_POLY) buf_printf(b, "_t%d = _t%d; ", tr, tv);
        else if (ret == TY_IO) buf_printf(b, "_t%d = _t%d; ", tr, tf);
      }
      buf_puts(b, "break; }");
    }
    break;
  case CN_MAX_SET:
    /* SizedQueue#max= on a boxed Queue beside a user class's own `def max=` */
    if (argc == 1 && kwh < 0 && splat_a < 0) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_QUEUE_SET_MAX, -1, TY_UNKNOWN, PC_SAME);
      buf_puts(b, " case SP_BUILTIN_QUEUE: { ");
      Buf arg = {0};
      int held = poly_case_arg_boxed(c, T, kw, 0, &arg, b);
      char qv[96];
      snprintf(qv, sizeof qv, "sp_poly_queue_set_max(_t%d, ", tv);
      if (call_is_setter_assign(nt, id)) buf_printf(b, "%s%s); ", qv, arg.p ? arg.p : "sp_box_nil()");
      else {
        buf_printf(b, "_t%d = ", tr);
        Buf e = {0}; buf_printf(&e, "%s%s)", qv, arg.p ? arg.p : "sp_box_nil()");
        plan_put_result(c, id, ret, e.p, b);
        free(e.p);
        buf_puts(b, "; ");
      }
      if (held) buf_puts(b, " }");
      free(arg.p);
      buf_puts(b, "break; }");
    }
    break;
  case CN_READ_NB:
    if (pos_argc == 1 && splat_a < 0) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_IO_READ_NB, -1, TY_UNKNOWN, PC_SAME);
      int no_exc7 = 0;
      if (kwh >= 0) {
        int e7 = kwh_lookup(nt, kwh, "exception");
        no_exc7 = e7 >= 0 && nt_kind(nt, e7) == NK_FalseNode;
      }
      int trd7 = ++g_tmp, te7 = ++g_tmp;
      buf_printf(b, " case SP_BUILTIN_IO: { sp_bool _e%d; const char *_t%d = sp_sock_read_nb("
                    "(sp_File *)_t%d.v.p, ", te7, trd7, tv);
      if (atmp_ty[0] == TY_POLY) buf_printf(b, "sp_poly_arg_int_chk(_t%d)", atmp[0]);
      else buf_printf(b, "(sp_int)_t%d", atmp[0]);
      buf_printf(b, ", %d, 0, &_e%d); ", no_exc7 ? 0 : 1, te7);
      buf_printf(b, "_t%d = ", tr);
      if (ret == TY_POLY) {
        if (no_exc7)
          buf_printf(b, "_t%d ? sp_box_str_new(_t%d) : (_e%d ? sp_box_nil() : sp_box_sym(sp_sym_intern(\"wait_readable\")))",
                     trd7, trd7, te7);
        else buf_printf(b, "sp_box_str_new(_t%d)", trd7);
      }
      else buf_printf(b, "_t%d", trd7);
      buf_puts(b, "; break; }");
    }
    break;
  case CN_READPARTIAL: {
    int is_sysread = ca->flag;
    /* readpartial / sysread(len) on the builtin IO tag (#7315) */
    if (argc == 1 && kwh < 0 && splat_a < 0) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_IO_READPARTIAL, -1, TY_UNKNOWN, PC_SAME);
      int trp = ++g_tmp;
      buf_printf(b, " case SP_BUILTIN_IO: { const char *_t%d = %s((sp_File *)_t%d.v.p, ", trp, io_readpartial_entry(name), tv);
      if (atmp_ty[0] == TY_POLY) buf_printf(b, "sp_poly_arg_int_chk(_t%d)", atmp[0]);
      else buf_printf(b, "(sp_int)_t%d", atmp[0]);
      buf_printf(b, "); _t%d = ", tr);
      if (ret == TY_POLY) buf_printf(b, "sp_box_str_new(_t%d)", trp);
      else buf_printf(b, "_t%d", trp);
      buf_puts(b, "; break; }");
    }
    /* readpartial / sysread(len, buf) on the builtin IO tag */
    else if (argc == 2 && kwh < 0 && splat_a < 0) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_IO_READPARTIAL_BUF, -1, TY_UNKNOWN, PC_SAME);
      int trp = ++g_tmp;
      Buf hr; memset(&hr, 0, sizeof hr);
      if (strbuf_slot_text(c, argv[1], &hr)) {
        int tn = ++g_tmp, th = ++g_tmp;
        buf_printf(b, " case SP_BUILTIN_IO: { sp_int _t%d = ", tn);
        if (atmp_ty[0] == TY_POLY) buf_printf(b, "sp_poly_arg_int_chk(_t%d)", atmp[0]);
        else buf_printf(b, "(sp_int)_t%d", atmp[0]);
        buf_puts(b, "; ");
        if (!is_sysread)
          buf_printf(b, "if (_t%d < 0) sp_raise_cls(\"ArgumentError\", sp_sprintf(\"negative length %%lld given\", (long long)_t%d)); ",
                     tn, tn);
        emit_root_ptr(b, "sp_String", th, hr.p, " ");
        buf_printf(b, "if (_t%d) { if (sp_String_is_frozen(_t%d)) sp_raise_frozen_str(_t%d->data); "
                      "sp_str_check_mutable(_t%d->data); } ", th, th, th, th);
        buf_printf(b, "const char *_t%d = _t%d ? sp_File_readpartial_into((sp_File *)_t%d.v.p, _t%d, _t%d)"
                      " : sp_File_readpartial_or_nil((sp_File *)_t%d.v.p, _t%d); ", trp, th, tv, tn, th, tv, tn);
        buf_printf(b, "if (!_t%d) sp_raise_cls(\"EOFError\", \"end of file reached\"); ", trp);
      }
      else if (atmp_ty[1] == TY_POLY) {
        int th = ++g_tmp;
        buf_printf(b, " case SP_BUILTIN_IO: { sp_String *_t%d = sp_io_read_buffer((sp_File *)_t%d.v.p, ", th, tv);
        if (atmp_ty[0] == TY_POLY) buf_printf(b, "sp_poly_arg_int_chk(_t%d)", atmp[0]);
        else buf_printf(b, "(sp_int)_t%d", atmp[0]);
        buf_printf(b, ", _t%d, 0, 0, %d); _t%d = ", atmp[1], is_sysread, tr);
        if (ret == TY_POLY) buf_printf(b, "sp_strface_box_h(_t%d)", th);
        else buf_printf(b, "sp_String_cstr_nil(_t%d)", th);
        buf_puts(b, "; break; }");
        trp = -1;
      }
      else {
        buf_printf(b, " case SP_BUILTIN_IO: { const char *_t%d = %s((sp_File *)_t%d.v.p, ", trp,
                   !is_sysread ? "sp_File_readpartial_checked" : "sp_File_readpartial", tv);
        if (atmp_ty[0] == TY_POLY) buf_printf(b, "sp_poly_arg_int_chk(_t%d)", atmp[0]);
        else buf_printf(b, "(sp_int)_t%d", atmp[0]);
        buf_puts(b, "); ");
        if (nt_kind(nt, argv[1]) == NK_LocalVariableReadNode)
          buf_printf(b, "lv_%s = _t%d; ", rename_local(nt_str(nt, argv[1], "name")), trp);
      }
      free(hr.p);
      if (trp >= 0) {
        buf_printf(b, "_t%d = ", tr);
        if (ret == TY_POLY) buf_printf(b, "sp_box_str_new(_t%d)", trp);
        else buf_printf(b, "_t%d", trp);
        buf_puts(b, "; break; }");
      }
    }
    break;
  }
  case CN_SETSOCKOPT:
    /* setsockopt(level, opt, value) on the builtin IO tag */
    if (argc == 3 && kwh < 0 && splat_a < 0) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_IO_SETSOCKOPT, -1, TY_UNKNOWN, PC_SAME);
      int tl = ++g_tmp;
      buf_puts(b, " case SP_BUILTIN_IO: { ");
      if (atmp_ty[0] == TY_POLY || atmp_ty[1] == TY_POLY || ty_is_object(atmp_ty[0]) || ty_is_object(atmp_ty[1]))
        buf_printf(b, "SP_IO_OPEN((sp_File *)_t%d.v.p); ", tv);
      buf_printf(b, "sp_int _t%d = ", tl);
      plan_sockopt_name(c, atmp_ty[0], T->atmp_h && T->atmp_h[0], atmp[0], "sp_sock_level_arg(", b);
      int opt = ++g_tmp;
      buf_printf(b, "; sp_int _t%d = ", opt);
      char conv[48];
      snprintf(conv, sizeof conv, "sp_sock_optname_arg(_t%d, ", tl);
      plan_sockopt_name(c, atmp_ty[1], T->atmp_h && T->atmp_h[1], atmp[1], conv, b);
      buf_printf(b, "; sp_sock_setsockopt((sp_File *)_t%d.v.p, _t%d, _t%d, ", tv, tl, opt);
      plan_sockopt_name(c, atmp_ty[2], T->atmp_h && T->atmp_h[2], atmp[2], "sp_sock_optval(", b);
      buf_printf(b, "); _t%d = ", tr);
      if (ret == TY_POLY) buf_puts(b, "sp_box_int(0)");
      else if (ret == TY_INT) buf_puts(b, "0");
      else buf_printf(b, "_t%d", tr);
      buf_puts(b, "; break; }");
    }
    break;
  case CN_WRITE:
    if (argc == 1 && kwh < 0 && splat_a < 0) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_IO_WRITE, -1, TY_UNKNOWN, PC_SAME);
      int wrv = ++g_tmp;
      if (atmp_ty[0] == TY_STRING && !(T->atmp_h && T->atmp_h[0])) {
        if (ret == TY_POLY)
          buf_printf(b, " case SP_BUILTIN_IO: { sp_int _t%d = sp_File_write_bin("
                         "(sp_File *)_t%d.v.p, _t%d); "
                         "_t%d = sp_box_int(_t%d); break; }",
                     wrv, tv, atmp[0], tr, wrv);
        else if (plan_slot_oint(c, id, ret))
          buf_printf(b, " case SP_BUILTIN_IO: _t%d = %s(sp_File_write_bin("
                         "(sp_File *)_t%d.v.p, _t%d)); break;",
                     tr, oint_of(ret), tv, atmp[0]);
        else
          buf_printf(b, " case SP_BUILTIN_IO: _t%d = sp_File_write_bin("
                         "(sp_File *)_t%d.v.p, _t%d); break;",
                     tr, tv, atmp[0]);
      }
      else {
        int wrr = ++g_tmp, wrv2 = ++g_tmp;
        char a0n[24]; snprintf(a0n, sizeof a0n, "_t%d", atmp[0]);
        buf_puts(b, " case SP_BUILTIN_IO: { ");
        if (atmp_ty[0] != TY_POLY) {
          buf_printf(b, "sp_RbVal _t%d = ", wrr);
          emit_poly_temp_boxed(c, T, 0, a0n, b);
          buf_puts(b, "; ");
        }
        else buf_printf(b, "sp_RbVal _t%d = %s; ", wrr, a0n);
        buf_printf(b, "sp_RbVal _t%d = sp_box_int(sp_File_write_poly((sp_File *)_t%d.v.p, _t%d)); ",
                   wrv2, tv, wrr);
        if (ret == TY_POLY) buf_printf(b, "_t%d = _t%d; ", tr, wrv2);
        else if (plan_slot_oint(c, id, ret)) buf_printf(b, "_t%d = %s(_t%d); ", tr, oint_unbox(ret), wrv2);
        else                buf_printf(b, "_t%d = sp_poly_to_i(_t%d); ", tr, wrv2);
        buf_puts(b, "break; }");
      }
    }
    /* write(*args), write(a, *rest): each value of the list in turn, the
       answer the bytes they come to */
    else if (kwh < 0 && splat_a >= 0) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_IO_WRITE, -1, TY_UNKNOWN, PC_SAME);
      buf_puts(b, " case SP_BUILTIN_IO: {");
      int tl = poly_case_own_value_list(c, T, kw, b), tn = ++g_tmp;
      buf_printf(b, " sp_File *_f%d = (sp_File *)_t%d.v.p; if (_t%d->len != 1) sp_io_check_writable(_f%d); "
                    "sp_int _t%d = 0; for (sp_int _i = 0; _i < _t%d->len; _i++) _t%d += sp_File_write_poly(_f%d, _t%d->data[_i]); ",
                 tn, tv, tl, tn, tn, tl, tn, tn, tl);
      if (ret == TY_POLY) buf_printf(b, "_t%d = sp_box_int(_t%d); ", tr, tn);
      else if (plan_slot_oint(c, id, ret)) buf_printf(b, "_t%d = %s(_t%d); ", tr, oint_of(ret), tn);
      else buf_printf(b, "_t%d = _t%d; ", tr, tn);
      buf_puts(b, "break; }");
    }
    break;
  case CN_SYSWRITE:
    /* An IO alongside a program method writes exactly one argument. */
    if (argc == 1 && kwh < 0 &&
        (splat_a < 0 || (splat_a == 0 && atmp_ty[0] == TY_POLY_ARRAY))) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_IO_SYSWRITE, -1, TY_UNKNOWN, PC_SAME);
      int a0 = atmp[0];
      buf_puts(b, " case SP_BUILTIN_IO: { ");
      if (splat_a == 0) buf_printf(b, "sp_arity_check(_t%d->len, 1, 1, NULL); ", a0);
      int boxed = ret == TY_POLY, optional = !boxed && plan_slot_oint(c, id, ret);
      buf_printf(b, "_t%d = %s", tr, boxed ? "sp_box_int(" : optional ? oint_of(ret) : "");
      if (optional) buf_puts(b, "(");
      if (atmp_ty[0] == TY_STRING && !(T->atmp_h && T->atmp_h[0]))
        buf_printf(b, "sp_File_syswrite((sp_File *)_t%d.v.p, _t%d, sp_str_byte_len(_t%d))", tv, a0, a0);
      else {
        buf_printf(b, "sp_File_syswrite_poly((sp_File *)_t%d.v.p, ", tv);
        if (splat_a == 0) buf_printf(b, "sp_PolyArray_get(_t%d, 0)", a0);
        else if (atmp_ty[0] == TY_POLY) buf_printf(b, "_t%d", a0);
        else {
          char a0n[24];
          snprintf(a0n, sizeof a0n, "_t%d", a0);
          emit_poly_temp_boxed(c, T, 0, a0n, b);
        }
        buf_puts(b, ")");
      }
      if (boxed || optional) buf_puts(b, ")");
      buf_puts(b, "; break; }");
    }
    break;
  case CN_PUTS_PRINT:
    /* print and puts on a poly value (#6158) */
    if ((ca->flag || argc > 0) && kwh < 0 && splat_a < 0) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_IO_PRINT, -1, TY_UNKNOWN, PC_SAME);
      int is_puts = ca->flag;
      buf_puts(b, " case SP_BUILTIN_IO: { ");
      if (is_puts && argc == 0) buf_printf(b, "sp_File_write((sp_File *)_t%d.v.p, \"\\n\"); ", tv);
      for (int a = 0; a < argc; a++) {
        int pv = ++g_tmp;
        char an[24]; snprintf(an, sizeof an, "_t%d", atmp[a]);
        buf_printf(b, "sp_RbVal _t%d = ", pv);
        if (atmp_ty[a] == TY_POLY) buf_puts(b, an);
        else emit_poly_temp_boxed(c, T, a, an, b);
        buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ", pv);
        if (is_puts) buf_printf(b, "sp_File_puts_val((sp_File *)_t%d.v.p, _t%d); ", tv, pv);
        else buf_printf(b, "sp_File_write_poly((sp_File *)_t%d.v.p, _t%d); ", tv, pv);
      }
      if (!is_puts && g_cgp.uses_ors) buf_printf(b, "sp_File_print_ors((sp_File *)_t%d.v.p); ", tv);
      if (ret == TY_POLY) buf_printf(b, "_t%d = sp_box_nil(); ", tr);
      buf_puts(b, "break; }");
    }
    /* puts(*args), print(a, *rest): the list's values (an empty one is the
       bare `puts`) */
    else if (kwh < 0 && splat_a >= 0) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_IO_PRINT, -1, TY_UNKNOWN, PC_SAME);
      buf_puts(b, " case SP_BUILTIN_IO: {");
      int tl = poly_case_own_value_list(c, T, kw, b);
      if (ca->flag)
        buf_printf(b, " if (!sp_File_splat_puts((sp_File *)_t%d.v.p, sp_box_poly_array(_t%d))) "
                      "sp_File_write((sp_File *)_t%d.v.p, \"\\n\"); ", tv, tl, tv);
      else buf_printf(b, " sp_File_splat_print((sp_File *)_t%d.v.p, sp_box_poly_array(_t%d)); ", tv, tl);
      if (!ca->flag && g_cgp.uses_ors) buf_printf(b, "sp_File_print_ors((sp_File *)_t%d.v.p); ", tv);
      if (ret == TY_POLY) buf_printf(b, "_t%d = sp_box_nil(); ", tr);
      buf_puts(b, "break; }");
    }
    break;
  case CN_PUTC:
    /* putc on a poly value */
    if (argc == 1 && kwh < 0 && splat_a < 0) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_IO_PUTC, -1, TY_UNKNOWN, PC_SAME);
      char an[24]; snprintf(an, sizeof an, "_t%d", atmp[0]);
      buf_puts(b, " case SP_BUILTIN_IO: ");
      if (ret == TY_POLY) buf_printf(b, "_t%d = ", tr);
      buf_printf(b, "sp_File_putc((sp_File *)_t%d.v.p, ", tv);
      if (atmp_ty[0] == TY_POLY) buf_puts(b, an);
      else emit_poly_temp_boxed(c, T, 0, an, b);
      buf_puts(b, "); break;");
    }
    break;
  case CN_PRINTF:
    /* printf(*args), printf(fmt, *rest): the gathered list's first value
       the format, the rest its arguments, as Kernel#format takes them; an
       empty list has no format */
    if (kwh < 0 && splat_a >= 0) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_IO_PRINTF, -1, TY_UNKNOWN, PC_SAME);
      int tf = ++g_tmp;
      buf_printf(b, " case SP_BUILTIN_IO: { sp_File *_t%d = (sp_File *)_t%d.v.p; ", tf, tv);
      emit_stat_handle_nomethod(tf, tv, name, b);   /* (a File::Stat's handle: no printf) */
      int tl = poly_case_own_value_list(c, T, kw, b);
      buf_printf(b, "if (_t%d->len == 0) sp_raise_cls(\"ArgumentError\", \"too few arguments\"); "
                    "sp_RbVal _v%d = sp_PolyArray_shift(_t%d); SP_GC_ROOT_RBVAL(_v%d); "
                    "const char *_s%d = sp_poly_arg_str_chk(_v%d); SP_GC_ROOT_STR(_s%d); "
                    "sp_File_write_bin(_t%d, %s(_s%d, _t%d)); ",
                 tl, tf, tl, tf, tf, tf, tf, tf, str_format_fn_lit(NULL), tf, tl);
      if (ret == TY_POLY) buf_printf(b, "_t%d = sp_box_nil(); ", tr);
      buf_puts(b, "break; }");
    }
    break;
  case CN_SEEK_READ: {
    int is_seek = ca->flag;
    /* seek and read(n) on a poly value */
    if (((is_seek && (argc == 1 || argc == 2)) ||
         (!is_seek && argc == 1 && (ret == TY_POLY || ret == TY_STRING))) &&
        kwh < 0 && splat_a < 0) {
      int int_args = 1;
      for (int a = 0; a < argc; a++)
        if (atmp_ty[a] != TY_INT && atmp_ty[a] != TY_POLY) int_args = 0;
      if (int_args) {
        if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_IO_SEEK_READ, -1, TY_UNKNOWN, PC_SAME);
        char iv[2][48];
        for (int a = 0; a < argc; a++) {
          if (atmp_ty[a] == TY_POLY) snprintf(iv[a], sizeof iv[a], "sp_poly_arg_i(_t%d)", atmp[a]);
          else snprintf(iv[a], sizeof iv[a], "_t%d", atmp[a]);
        }
        buf_puts(b, " case SP_BUILTIN_IO: ");
        if (ret == TY_POLY || ret == (is_seek ? TY_INT : TY_STRING))
          buf_printf(b, "_t%d = ", tr);
        if (is_seek) {
          if (ret == TY_POLY) buf_puts(b, "sp_box_int(");
          buf_printf(b, "sp_File_seek((sp_File *)_t%d.v.p, %s, %s)", tv, iv[0], argc == 2 ? iv[1] : "0");
        }
        else {
          if (ret == TY_POLY) buf_puts(b, "sp_box_nullable_str_new(");
          if (atmp_ty[0] == TY_POLY)
            buf_printf(b, "(_t%d.tag == SP_TAG_NIL ? sp_File_read((sp_File *)_t%d.v.p) : "
                          "sp_File_read_n((sp_File *)_t%d.v.p, sp_poly_arg_i(_t%d)))", atmp[0], tv, tv, atmp[0]);
          else
            buf_printf(b, "sp_File_read_n((sp_File *)_t%d.v.p, %s)", tv, iv[0]);
        }
        if (ret == TY_POLY) buf_puts(b, ")");
        buf_puts(b, "; break;");
        if (is_seek && argc == 1 && an_program_makes_dir(c)) {
          buf_puts(b, " case SP_BUILTIN_DIR: ");
          if (ret == TY_POLY) buf_printf(b, "_t%d = sp_box_obj(", tr);
          buf_printf(b, "sp_Dir_seek((sp_Dir *)_t%d.v.p, %s)", tv, iv[0]);
          if (ret == TY_POLY) buf_puts(b, ", SP_BUILTIN_DIR)");
          buf_puts(b, "; break;");
        }
      }
    }
    /* read(*args) on a poly value (WEBrick's `io.__send__(method, *arg)`) */
    else if (!is_seek && argc == 1 && splat_a == 0 && kwh < 0 && (ret == TY_POLY || ret == TY_STRING) &&
             atmp_ty[0] == TY_POLY_ARRAY) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_IO_SEEK_READ, -1, TY_UNKNOWN, PC_SAME);
      int ta = atmp[0];
      /* (length, buffer): CRuby's count check, the length converted as an
         Integer, a buffer read into (sp_io_read_buffer) */
      buf_printf(b, " case SP_BUILTIN_IO: { sp_File *_f%d = (sp_File *)_t%d.v.p; "
                    "if (_t%d->len > 2) sp_raise_arity(_t%d->len, 0, 2, NULL); "
                    "int _r%d = _t%d->len == 0 || _t%d->data[0].tag == SP_TAG_NIL; "
                    "sp_String *_s%d = sp_io_read_buffer(_f%d, _r%d ? 0 : sp_poly_arg_int_chk(_t%d->data[0]), "
                    "_t%d->len == 2 ? _t%d->data[1] : sp_box_nil(), 1, _r%d, 0); ",
                 tr, tv, ta, ta, tr, ta, ta, tr, tr, tr, ta, ta, ta, tr);
      if (ret == TY_POLY) buf_printf(b, "_t%d = sp_strface_box_h(_s%d); } break;", tr, tr);
      else buf_printf(b, "_t%d = sp_String_cstr_nil(_s%d); } break;", tr, tr);
    }
    break;
  }
  default: break;
  }
  if (is_unshift) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_UNSHIFT, -1, TY_UNKNOWN, PC_SAME);
    /* sp_poly_insert is the kind dispatch for a positional splice, so
       `unshift(a, b)` is a insert at 0 and b insert at 1 -- CRuby's order.
       A call whose count only the run knows is CRuby's `insert(0, ...)` of
       its list. Answers the receiver, like push. */
    buf_puts(b, " case SP_BUILTIN_INT_ARRAY: case SP_BUILTIN_STR_ARRAY: case SP_BUILTIN_FLT_ARRAY: case SP_BUILTIN_POLY_ARRAY: case SP_BUILTIN_PTR_ARRAY:");
    if (poly_case_values_counted_at_run(c, T, kw)) {
      buf_puts(b, " {");
      int tl = poly_case_value_list(c, T, kw, b);
      buf_printf(b, " sp_poly_insert_n(_t%d, 0, _t%d); }", tv, tl);
    }
    else
      for (int a = 0; a < argc; a++) {
        Buf ab; memset(&ab, 0, sizeof ab);
        int kb = poly_case_arg_boxed(c, T, kw, a, &ab, b);
        buf_printf(b, " sp_poly_insert(_t%d, %d, %s);", tv, a, ab.p);
        if (kb) buf_puts(b, " }");
        free(ab.p);
      }
    if (ret == TY_POLY) buf_printf(b, " _t%d = _t%d;", tr, tv);
    buf_puts(b, " break;");
  }
  if (is_push) {
    poly_array_push_cases(b);
    /* The value is a builtin array: append each (boxed) arg via sp_poly_shl,
       which dispatches on the array kind, or a list whose count only the
       run knows via sp_poly_push_n. `push`/`<<`/`append` return the
       receiver, so yield it when the result is used (chained). */
    /* Queue's timed push (an_queue_timeout_arg): an Array's push takes the
       keywords as one more element, its << one argument only */
    int q_timed = (cop == CN_PUSH || cop == CN_SHL) && splat_a < 0 && kw && kw->kwall < 0 &&
                  kw->kwn == 1 && an_queue_timeout_arg(nt, id) >= 0;
    /* A user-defined << can accept any count. Once this arm has
       selected Array, check its single argument before mutating it. */
    if (poly_case_values_counted_at_run(c, T, kw)) {
      buf_puts(b, " {");
      int tl = poly_case_value_list(c, T, kw, b);
      if (cop == CN_SHL)
        buf_printf(b, " sp_arity_check(_t%d->len, 1, 1, NULL); sp_poly_shl(_t%d, _t%d->data[0]); }", tl, tv, tl);
      else
        buf_printf(b, " sp_poly_push_n(_t%d, _t%d); }", tv, tl);
    }
    else if (cop == CN_SHL && argc != 1)
      buf_printf(b, " sp_raise_arity(%d, 1, 1, NULL);", argc);
    else
      for (int a = 0; a < argc; a++) {
        Buf ab; memset(&ab, 0, sizeof ab);
        int kb = poly_case_arg_boxed(c, T, kw, a, &ab, b);
        buf_printf(b, " sp_poly_shl(_t%d, %s);", tv, ab.p);
        if (kb) buf_puts(b, " }");
        free(ab.p);
      }
    if (ret == TY_POLY) buf_printf(b, " _t%d = _t%d;", tr, tv);
    buf_puts(b, " break;");
    /* (the program's root method, an Object#push, is the whole default: no class answers the name ahead) */
    int push_whole = 0;
    /* A Queue's timed push answers the queue, or nil when the wait for
       room timed out; the runtime names any other value's error */
    if (q_timed) {
      /* the object, non_block (nil when not given) and the timeout */
      int tk[3] = { atmp[0], pos_argc == 2 ? atmp[1] : -1, kw->kwtmp[0] };
      TyKind ty[3] = { atmp_ty[0], pos_argc == 2 ? atmp_ty[1] : TY_NIL, kw->kwty[0] };
      int th[3] = { T->atmp_h && T->atmp_h[0], pos_argc == 2 && T->atmp_h && T->atmp_h[1], 0 };
      buf_puts(b, " default: ");
      if (ret == TY_POLY) buf_printf(b, "_t%d = ", tr);
      buf_printf(b, "sp_poly_queue_push_timeout(_t%d, \"%s\"", tv, name);
      for (int k = 0; k < 3; k++) {
        if (k == 1) buf_printf(b, ", %d", pos_argc == 2);
        if (tk[k] < 0) { buf_puts(b, ", sp_box_nil()"); continue; }
        char tn[32]; snprintf(tn, sizeof tn, "_t%d", tk[k]);
        buf_puts(b, ", ");
        if (ty[k] == TY_POLY) buf_puts(b, tn); else emit_boxed_repr(c, repr_rendered(c, ty[k], th[k]), tn, b);
      }
      buf_puts(b, "); break;");
    }
    /* This branch is kept out of the shared default below, so a receiver
       no arm claimed left the result at its nil initializer: `nil.push(1)`
       answered nil with nothing raised (#4485). A Queue is the one other
       builtin with a push, and sp_poly_shl owns it. */
    else {
      buf_puts(b, " default:");
      push_whole = emit_poly_root_default_kw(c, id, nt_ref(nt, id, "receiver"), name, T, kw, tr, b) == 2;
      if (!push_whole)
        buf_printf(b, " if (!(_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_QUEUE))"
                      " sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d));", tv, tv, name, tv);
    }
    /* push with other than one argument on a queue: SizedQueue#push(obj,
       non_block) is one push with a flag, and a count the queue does not
       take is its ArgumentError, named by its own range */
    int q_flag = !q_timed && !push_whole && cop == CN_PUSH && argc != 1 && splat_a < 0;
    if (q_flag) {
      int tq = ++g_tmp;
      buf_printf(b, " { sp_RbVal _t%d[%d] = {", tq, argc > 0 ? argc : 1);
      for (int a = 0; a < argc; a++) {
        char tn[32]; snprintf(tn, sizeof tn, "_t%d", atmp[a]);
        buf_puts(b, a ? ", " : " ");
        if (kwh >= 0 && a >= pos_argc) emit_kwh_pos_hash(c, kw, 1, b);
        else if (atmp_ty[a] == TY_POLY) buf_puts(b, tn);
        else emit_poly_temp_boxed(c, T, a, tn, b);
      }
      if (argc == 0) buf_puts(b, " sp_box_nil()");
      buf_printf(b, " }; sp_poly_queue_push_n(_t%d, %d, _t%d); }", tv, argc, tq);
    }
    for (int a = 0; a < argc && !q_flag && !q_timed && !push_whole; a++) {
      if (nt_kind(nt, argv[a]) == NK_SplatNode) {
        int ti = ++g_tmp;
        buf_printf(b, " for (sp_int _t%d = 0; _t%d < sp_PolyArray_length(_t%d); _t%d++)"
                      " sp_poly_shl(_t%d, sp_PolyArray_get(_t%d, _t%d));",
                   ti, ti, atmp[a], ti, tv, atmp[a], ti);
        continue;
      }
      Buf ab; memset(&ab, 0, sizeof ab);
      int kb = poly_case_arg_boxed(c, T, kw, a, &ab, b);
      poly_case_kw_elem_guard(c, T, kw, a, &ab, b);
      buf_printf(b, " sp_poly_shl(_t%d, %s);", tv, ab.p ? ab.p : "sp_box_nil()");
      if (kb) buf_puts(b, " }");
      free(ab.p);
    }
    if (!q_timed && !push_whole) {
      if (ret == TY_POLY) buf_printf(b, " _t%d = _t%d;", tr, tv);
      buf_puts(b, " break;");
    }
  }
  if (is_ppack) {
    Buf pb2; memset(&pb2, 0, sizeof pb2);
    if (!ps->unpack1) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_PACK, -1, TY_UNKNOWN, PC_SAME);
      buf_puts(b, " case SP_BUILTIN_INT_ARRAY: case SP_BUILTIN_STR_ARRAY:"
                  " case SP_BUILTIN_FLT_ARRAY: case SP_BUILTIN_POLY_ARRAY: ");
      /* the same boxed-argument read as the join arm above: pack's format
         is a String, and CRuby raises TypeError for anything else */
      if (atmp_ty[0] == TY_POLY)
        buf_printf(&pb2, "sp_poly_pack(_t%d, sp_poly_arg_str_chk(_t%d))", tv, atmp[0]);
      else if (T->atmp_h && T->atmp_h[0]) {
        int t = ++g_tmp;
        /* Packing can convert elements before it finishes reading the format. */
        buf_printf(&pb2, "({ const char *_t%d = %s; SP_GC_ROOT_STR(_t%d); sp_poly_pack(_t%d, _t%d); })", t, strarg, t, tv, t);
      }
      else
        buf_printf(&pb2, "sp_poly_pack(_t%d, %s)", tv, strarg);
      buf_printf(b, "_t%d = ", tr);
      if (ret == TY_POLY) emit_boxed_text(c, TY_STRING, pb2.p ? pb2.p : "", b);
      else buf_puts(b, pb2.p ? pb2.p : "");
      buf_puts(b, "; break;");
    }
    free(pb2.p);
  }
  if (is_pjoin) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_JOIN_N, -1, TY_UNKNOWN, PC_SAME);
    /* every array kind joins through the same runtime helper; the separator
       is the call's own argument (absent means "") */
    buf_puts(b, " case SP_BUILTIN_INT_ARRAY: case SP_BUILTIN_STR_ARRAY:"
                " case SP_BUILTIN_FLT_ARRAY: case SP_BUILTIN_POLY_ARRAY: case SP_BUILTIN_PTR_ARRAY: ");
    Buf jb; memset(&jb, 0, sizeof jb);
    buf_printf(&jb, "sp_poly_join(_t%d, ", tv);
    /* a BOXED separator has to be read as a String here: the temp is an
       sp_RbVal and the slot is a const char *. sp_poly_arg_str_chk names
       CRuby's TypeError for a value that is not one; nil is the separator
       CRuby does accept, and it means "" (#4319). */
    if (argc >= 1 && atmp_ty[0] == TY_POLY)
      buf_printf(&jb, "(_t%d.tag == SP_TAG_NIL ? sp_str_empty : sp_poly_arg_str_chk(_t%d))",
                 atmp[0], atmp[0]);
    else if (argc >= 1) buf_puts(&jb, strarg);
    else buf_puts(&jb, "sp_str_empty");
    buf_puts(&jb, ")");
    buf_printf(b, "_t%d = ", tr);
    if (ret == TY_POLY) emit_boxed_text(c, TY_STRING, jb.p ? jb.p : "", b);
    else buf_puts(b, jb.p ? jb.p : "");
    buf_puts(b, "; break;");
    free(jb.p);
  }
  if (is_include) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_INCLUDE_CASES, -1, TY_UNKNOWN, PC_SAME);
    /* The builtin arms answer a C bool. When a user class's own include?
       answers something else the call widened to poly (#4072), so the
       accumulator is an sp_RbVal and these have to box. */
    const char *ibo = (ret == TY_POLY) ? "sp_box_bool(" : "";
    const char *ibc = (ret == TY_POLY) ? ")" : "";
    /* a user Enumerable read out of a container answers from its elements;
       -1 means "not one", and the arms below still decide (#3761) */
    { Buf ab5; memset(&ab5, 0, sizeof ab5);
      char tn5[24]; snprintf(tn5, sizeof tn5, "_t%d", atmp[0]);
      if (atmp_ty[0] == TY_POLY) buf_puts(&ab5, tn5);
      else emit_poly_temp_boxed(c, T, 0, tn5, &ab5);
      /* not a user Enumerable -> the answer the switch used to fall
         through to (false), so no other receiver changes */
      /* nil, a number and a boolean have no include?/key?/member? at
         all: they are not user Enumerables either, so the -1 read as
         false (#4485). A String took the tag arm ahead of the switch. */
      /* an object of a program class that is no Enumerable (-1), and one
         that is for key?, which Enumerable lacks, raises NoMethodError: the
         class's own include? or key? has an arm of its own */
      int key_only = !is_membership_alias(name);
      buf_printf(b, " default: { sp_poly_enum_name_chk(_t%d, \"%s\");", tv, name);
      if (key_only) buf_printf(b, " if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id >= 0) sp_raise_poly_nomethod(\"%s\", _t%d);", tv, tv, name, tv);
      /* a class or module value: Module#include?, as the typed receiver's */
      if (cop == CN_INCLUDE_P && g_cgp.needs_class_machinery)
        buf_printf(b, " if (_t%d.tag == SP_TAG_CLASS) { sp_RbVal _ia%d = %s; sp_Class _ic%d = sp_unbox_class(_t%d);"
                      " if (_ia%d.tag != SP_TAG_CLASS || !sp_class_is_module_val(sp_unbox_class(_ia%d)))"
                      " sp_raise_cls(\"TypeError\", sp_sprintf(\"wrong argument type %%s (expected Module)\", sp_poly_class_name(_ia%d)));"
                      " _t%d = %s!sp_class_eq(_ic%d, sp_unbox_class(_ia%d)) && sp_class_le(_ic%d, sp_unbox_class(_ia%d))%s; break; }",
                   tv, tv, ab5.p ? ab5.p : "sp_box_nil()", tv, tv, tv, tv, tv, tr, ibo, tv, tv, tv, tv, ibc);
      buf_printf(b, " int _ui%d = sp_poly_user_include(_t%d, %s);", tv, tv, ab5.p ? ab5.p : "sp_box_nil()");
      buf_printf(b, " if (_ui%d < 0 && _t%d.tag == SP_TAG_OBJ && _t%d.cls_id >= 0) sp_raise_poly_nomethod(\"%s\", _t%d);", tv, tv, tv, name, tv);
      buf_printf(b, " _t%d = %s_ui%d > 0%s; break; }", tr, ibo, tv, ibc);
      free(ab5.p); }
    /* an Integer or a Float that can be nil is held boxed (the dispatch's
       argument temps): the arms take it as promote's boxed argument */
    TyKind at = repr_as_ty(c, argv[0]);
    if (oint_kind(at) && atmp_ty[0] == TY_POLY) at = TY_POLY;
    /* so is a String narrowed out of a boxed slot (`if name.is_a?(String)`
       with name a boxed parameter): the temp is the slot's box
       (cplan_poly_arg_storage, RS_SLOT_POLY), and the String arms below
       bound it to a `const char *` parameter, C that did not compile */
    if ((ty_is_string(at)) && atmp_ty[0] == TY_POLY) at = TY_POLY;
    /* (every Array takes the boxed scan where the program reopens a primitive's ==) */
    const int open_eq = g_cgp.prim_eq_open && is_membership_alias(name);
    switch (at) {
    case TY_INT:
      if (!open_eq) buf_printf(b, " case SP_BUILTIN_INT_ARRAY: _t%d = %ssp_IntArray_include((sp_IntArray *)_t%d.v.p, _t%d)%s; break;", tr, ibo, tv, atmp[0], ibc);
      /* an Integer is == the Float of its value (`[2.0].include?(2)`);
         key? is no Array method */
      if (is_membership_alias(name) && !open_eq)
        buf_printf(b, " case SP_BUILTIN_FLT_ARRAY: _t%d = %ssp_poly_arr_include_eq(_t%d, sp_box_int(_t%d))%s; break;", tr, ibo, tv, atmp[0], ibc);
      buf_printf(b, " case SP_BUILTIN_RANGE: _t%d = %ssp_range_include((sp_Range *)_t%d.v.p, _t%d)%s; break;", tr, ibo, tv, atmp[0], ibc);
      buf_printf(b, " case SP_BUILTIN_FLOAT_RANGE: _t%d = %ssp_frange_cover_i(*(sp_FloatRange *)_t%d.v.p, _t%d)%s; break;", tr, ibo, tv, atmp[0], ibc);
      break;
    case TY_FLOAT:
      buf_printf(b, " case SP_BUILTIN_RANGE: _t%d = %ssp_range_cover_f((sp_Range *)_t%d.v.p, _t%d)%s; break;", tr, ibo, tv, atmp[0], ibc);
      /* ...and a Float the Integer of its value (`[2].include?(2.0)`) */
      if (is_membership_alias(name) && !open_eq)
        buf_printf(b, " case SP_BUILTIN_INT_ARRAY: _t%d = %ssp_poly_arr_include_eq(_t%d, sp_box_float(_t%d))%s; break;", tr, ibo, tv, atmp[0], ibc);
      if (is_membership_alias(name) && !open_eq)
        buf_printf(b, " case SP_BUILTIN_FLT_ARRAY: _t%d = %ssp_FloatArray_include((sp_FloatArray *)_t%d.v.p, _t%d)%s; break;", tr, ibo, tv, atmp[0], ibc);
      buf_printf(b, " case SP_BUILTIN_FLOAT_RANGE: _t%d = %ssp_frange_cover(*(sp_FloatRange *)_t%d.v.p, _t%d)%s; break;", tr, ibo, tv, atmp[0], ibc);
      break;
    case TY_RATIONAL: case TY_BIGINT: {
      /* a Rational or a Bignum compares against a numeric Range's bounds
         (an end written as a Float as written), where the call fell to the
         default arm and answered false */
      char tn6[24]; snprintf(tn6, sizeof tn6, "_t%d", atmp[0]);
      Buf ab6; memset(&ab6, 0, sizeof ab6); emit_boxed_text(c, at, tn6, &ab6);
      buf_printf(b, " case SP_BUILTIN_RANGE: _t%d = %ssp_range_cover_poly((sp_Range *)_t%d.v.p, %s)%s; break;", tr, ibo, tv, ab6.p ? ab6.p : "sp_box_nil()", ibc);
      buf_printf(b, " case SP_BUILTIN_FLOAT_RANGE: _t%d = %ssp_frange_cover_poly(*(sp_FloatRange *)_t%d.v.p, %s)%s; break;", tr, ibo, tv, ab6.p ? ab6.p : "sp_box_nil()", ibc);
      /* ...and is == an Integer or a Float element of its value (`[2].include?(2r)`) */
      if (is_membership_alias(name) && !open_eq)
        buf_printf(b, " case SP_BUILTIN_INT_ARRAY: case SP_BUILTIN_FLT_ARRAY: _t%d = %ssp_poly_arr_include_eq(_t%d, %s)%s; break;", tr, ibo, tv, ab6.p ? ab6.p : "sp_box_nil()", ibc);
      free(ab6.p);
      break;
    }
    case TY_STRING:
      buf_printf(b, " case SP_BUILTIN_STR_ARRAY: _t%d = %ssp_StrArray_include((sp_StrArray *)_t%d.v.p, %s)%s; break;", tr, ibo, tv, strarg, ibc);
      buf_printf(b, " case SP_BUILTIN_STR_INT_HASH: _t%d = %ssp_StrIntHash_has_key((sp_StrIntHash *)_t%d.v.p, %s)%s; break;", tr, ibo, tv, strarg, ibc);
      buf_printf(b, " case SP_BUILTIN_STR_STR_HASH: _t%d = %ssp_StrStrHash_has_key((sp_StrStrHash *)_t%d.v.p, %s)%s; break;", tr, ibo, tv, strarg, ibc);
      buf_printf(b, " case SP_BUILTIN_STR_POLY_HASH: _t%d = %ssp_StrPolyHash_has_key((sp_StrPolyHash *)_t%d.v.p, %s)%s; break;", tr, ibo, tv, strarg, ibc);
      break;
    case TY_SYMBOL:
      /* sym array is stored as IntArray (sp_sym == sp_int) */
      if (!open_eq) buf_printf(b, " case SP_BUILTIN_SYM_ARRAY: _t%d = %ssp_IntArray_include((sp_IntArray *)_t%d.v.p, _t%d)%s; break;", tr, ibo, tv, atmp[0], ibc);
      buf_printf(b, " case SP_BUILTIN_SYM_POLY_HASH: _t%d = %ssp_SymPolyHash_has_key((sp_SymPolyHash *)_t%d.v.p, _t%d)%s; break;", tr, ibo, tv, atmp[0], ibc);
      break;
    case TY_POLY:
      /* promote: the include? arg widened to poly. A Range receiver
         (`case x when Range; x.include?(n)`) tests numeric membership, so
         unbox the arg; the PolyArray/PolyPolyHash arms below cover the
         container cases. Typed arrays match only when the boxed arg's tag
         fits the element type (a Set difference against an Array literal
         reaches these; a mismatched tag is simply not a member). */
      /* include?/member? on (nil..nil) raises for a non-linear value,
         where cover? answers true (sp_range_include_poly) */
      buf_printf(b, " case SP_BUILTIN_RANGE: _t%d = %s%s((sp_Range *)_t%d.v.p, _t%d)%s; break;",
                 tr, ibo, is_membership_alias(name) ? "sp_range_include_poly" : "sp_range_cover_poly",
                 tv, atmp[0], ibc);
      buf_printf(b, " case SP_BUILTIN_FLOAT_RANGE: _t%d = %ssp_frange_cover_poly(*(sp_FloatRange *)_t%d.v.p, _t%d)%s; break;", tr, ibo, tv, atmp[0], ibc);
      /* a boxed nil finds the typed array's nil elements */
      /* a boxed value of another kind (a Float against Integers, an
         Integer, Rational or Bignum against Floats) compares as == does
         (include? and member?: key? is no Array method) */
      if (!open_eq) { char other[96];
        if (is_membership_alias(name)) snprintf(other, sizeof other, "sp_poly_arr_include_eq(_t%d, _t%d)", tv, atmp[0]);
        else snprintf(other, sizeof other, "0");
        buf_printf(b, " case SP_BUILTIN_INT_ARRAY: _t%d = %s((_t%d.tag == SP_TAG_INT || _t%d.tag == SP_TAG_NIL) ?"
                      " sp_IntArray_include_o((sp_IntArray *)_t%d.v.p, sp_poly_as_int_or_nil(_t%d)) : %s)%s; break;",
                   tr, ibo, atmp[0], atmp[0], tv, atmp[0], other, ibc);
        buf_printf(b, " case SP_BUILTIN_FLT_ARRAY: _t%d = %s((_t%d.tag == SP_TAG_FLT || _t%d.tag == SP_TAG_NIL) ?"
                      " sp_FloatArray_include_o((sp_FloatArray *)_t%d.v.p, sp_poly_as_float_or_nil(_t%d)) : %s)%s; break;",
                   tr, ibo, atmp[0], atmp[0], tv, atmp[0], other, ibc); }
      /* a String handle's box (a String some name changes in place) is
         a String too: its bytes are what the elements are compared with */
      buf_printf(b, " case SP_BUILTIN_STR_ARRAY: _t%d = %ssp_rbval_is_string(_t%d)"
                    " && sp_StrArray_include((sp_StrArray *)_t%d.v.p, sp_rbval_string_bytes(_t%d))%s; break;",
                 tr, ibo, atmp[0], tv, atmp[0], ibc);
      break;
    case TY_NIL:
      /* is there a nil element */
      if (open_eq) break;
      buf_printf(b, " case SP_BUILTIN_INT_ARRAY: _t%d = %ssp_IntArray_has_nil((sp_IntArray *)_t%d.v.p)%s; break;", tr, ibo, tv, ibc);
      buf_printf(b, " case SP_BUILTIN_FLT_ARRAY: _t%d = %ssp_FloatArray_has_nil((sp_FloatArray *)_t%d.v.p)%s; break;", tr, ibo, tv, ibc);
      break;
    default: break;
    }
    /* A String Range: a String argument is a member by succession, anything
       else is not one, and an open Range raises CRuby's TypeError either way
       (sp_srange_include_poly). It fell to the default arm's false. key? and
       has_key? are no Range methods. */
    if (is_membership_alias(name)) {
      Buf ab7; memset(&ab7, 0, sizeof ab7);
      char tn7[24]; snprintf(tn7, sizeof tn7, "_t%d", atmp[0]);
      if (atmp_ty[0] == TY_POLY) buf_puts(&ab7, tn7);
      else emit_poly_temp_boxed(c, T, 0, tn7, &ab7);
      buf_printf(b, " case SP_BUILTIN_STR_RANGE: _t%d = %ssp_srange_include_poly(sp_srange_value(_t%d.v.p), %s)%s; break;",
                 tr, ibo, tv, ab7.p ? ab7.p : "sp_box_nil()", ibc);
      /* A numeric Range read out of a container, asked about a value of a
         kind the switch above has no Range arm for (nil, a String, a
         Symbol, ...): (nil..nil) raises CRuby's TypeError for such a
         value and a bounded Range answers false, where the default arm
         answered false for both. A Float Range answers false. An object
         of the program's compares with the ends by its <=> and #coerce. */
      if (at != TY_INT && at != TY_FLOAT && at != TY_RATIONAL && at != TY_BIGINT && at != TY_POLY) {
        buf_printf(b, " case SP_BUILTIN_RANGE: _t%d = %ssp_range_include_poly((sp_Range *)_t%d.v.p, %s)%s; break;",
                   tr, ibo, tv, ab7.p ? ab7.p : "sp_box_nil()", ibc);
        buf_printf(b, " case SP_BUILTIN_FLOAT_RANGE: _t%d = %ssp_frange_cover_poly(*(sp_FloatRange *)_t%d.v.p, %s)%s; break;",
                   tr, ibo, tv, ab7.p ? ab7.p : "sp_box_nil()", ibc);
      }
      free(ab7.p); }
    else buf_printf(b, " case SP_BUILTIN_STR_RANGE: sp_raise_poly_nomethod(\"%s\", _t%d); break;", name, tv);
    /* PolyArray: box the arg for runtime comparison */
    {
      int tbox = ++g_tmp;
      if (open_eq) buf_puts(b, " case SP_BUILTIN_INT_ARRAY: case SP_BUILTIN_FLT_ARRAY: case SP_BUILTIN_SYM_ARRAY:");
      buf_printf(b, " case SP_BUILTIN_POLY_ARRAY: case SP_BUILTIN_PTR_ARRAY: { sp_RbVal _t%d = ", tbox);
      char tn[32]; snprintf(tn, sizeof tn, "_t%d", atmp[0]);
      emit_boxed_repr(c, repr_rendered(c, at, T->atmp_h && T->atmp_h[0]), tn, b);
      /* a pointer array compares through its boxed elements (#4486) */
      buf_printf(b, "; _t%d = %ssp_poly_arr_include_eq(_t%d, _t%d)%s; break; }", tr, ibo, tv, tbox, ibc);
    }
    /* Every hash kind the arms above did not claim: the key boxed and
       looked up by the storage's key kind (a key of another kind is
       simply absent). Only the general hash had an arm, so a
       Symbol-keyed hash read out of a nested literal answered
       `key?(k)` false for a boxed k, whatever it held. */
    {
      int tbox = ++g_tmp;
      buf_puts(b, " case SP_BUILTIN_POLY_POLY_HASH:");
      if (cop == CN_KEY_P) buf_puts(b, " case SP_BUILTIN_THREAD:");
      if (at != TY_STRING)
        buf_puts(b, " case SP_BUILTIN_STR_INT_HASH: case SP_BUILTIN_STR_STR_HASH: case SP_BUILTIN_STR_POLY_HASH:");
      if (at != TY_SYMBOL) buf_puts(b, " case SP_BUILTIN_SYM_POLY_HASH:");
      buf_puts(b, " case SP_BUILTIN_INT_INT_HASH: case SP_BUILTIN_INT_STR_HASH:");
      buf_printf(b, " { sp_RbVal _t%d = ", tbox);
      char tn[32]; snprintf(tn, sizeof tn, "_t%d", atmp[0]);
      emit_boxed_repr(c, repr_rendered(c, at, T->atmp_h && T->atmp_h[0]), tn, b);
      buf_printf(b, "; _t%d = %ssp_poly_has_key(_t%d, _t%d)%s; break; }", tr, ibo, tv, tbox, ibc);
    }
  }
  if (is_arr_index && argc == 1) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_ARR_INDEX, -1, TY_UNKNOWN, PC_SAME);
    int tix = ++g_tmp;
    Buf ab4; memset(&ab4, 0, sizeof ab4);
    { char tn4[32]; snprintf(tn4, sizeof tn4, "_t%d", atmp[0]);
      if (atmp_ty[0] == TY_POLY) buf_puts(&ab4, tn4);
      /* emit_boxed_text boxes a pattern temp as nil */
      else if (atmp_ty[0] == TY_REGEX) buf_printf(&ab4, "sp_box_regexp(%s)", tn4);
      else emit_poly_temp_boxed(c, T, 0, tn4, &ab4); }
    buf_puts(b, " case SP_BUILTIN_INT_ARRAY: case SP_BUILTIN_STR_ARRAY:"
                " case SP_BUILTIN_FLT_ARRAY: case SP_BUILTIN_SYM_ARRAY:"
                " case SP_BUILTIN_POLY_ARRAY: case SP_BUILTIN_PTR_ARRAY: {");
    buf_printf(b, " sp_oint _t%d = sp_poly_arr_index_val(_t%d, %s, %d); _t%d = ",
               tix, tv, ab4.p ? ab4.p : "sp_box_nil()",
               cop == CN_RINDEX ? 1 : 0, tr);
    if (ret == TY_INT) buf_printf(b, "%s_t%d%s", repr_opt_producer(c, id) ? "" : "sp_oint_arg(", tix, repr_opt_producer(c, id) ? "" : ")");
    else buf_printf(b, "sp_box_oint(_t%d)", tix);
    buf_puts(b, "; break; }");
    /* an Enumerator's find_index walks it only as far as the hit */
    if (cop == CN_FIND_INDEX) {
      int tix2 = ++g_tmp;
      buf_printf(b, " case SP_BUILTIN_ENUMERATOR: { sp_oint _t%d = sp_enum_find_index_val(_t%d, %s); _t%d = ",
                 tix2, tv, ab4.p ? ab4.p : "sp_box_nil()", tr);
      if (ret == TY_INT) buf_printf(b, "%s_t%d%s", repr_opt_producer(c, id) ? "" : "sp_oint_arg(", tix2, repr_opt_producer(c, id) ? "" : ")");
      else buf_printf(b, "sp_box_oint(_t%d)", tix2);
      buf_puts(b, "; break; }");
    }
    free(ab4.p);
  }
  if (is_intersect) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_INTERSECT, -1, TY_UNKNOWN, PC_SAME);
    Repr ar2 = repr_of(c, argv[0]);
    TyKind at2 = ar2.as_ty;
    char abox[96];
    if (ar2.kind == RK_BOXED) snprintf(abox, sizeof abox, "_t%d", atmp[0]);
    else {
      Buf ab2; memset(&ab2, 0, sizeof ab2);
      char tn2[32]; snprintf(tn2, sizeof tn2, "_t%d", atmp[0]);
      emit_boxed_repr(c, repr_rendered(c, at2, T->atmp_h && T->atmp_h[0]), tn2, &ab2);
      snprintf(abox, sizeof abox, "%s", ab2.p ? ab2.p : "sp_box_nil()");
      free(ab2.p);
    }
    buf_puts(b, " case SP_BUILTIN_INT_ARRAY: case SP_BUILTIN_STR_ARRAY:"
                " case SP_BUILTIN_FLT_ARRAY: case SP_BUILTIN_SYM_ARRAY:"
                " case SP_BUILTIN_POLY_ARRAY: case SP_BUILTIN_PTR_ARRAY: "); 
    buf_printf(b, "_t%d = ", tr);
    if (ret == TY_POLY) buf_puts(b, "sp_box_bool(");
    buf_printf(b, "sp_poly_intersect_p_eql(_t%d, %s)", tv, abox);
    if (ret == TY_POLY) buf_puts(b, ")");
    buf_puts(b, "; break;");
  }
  /* strftime on a poly value that is really a Time: format it; nil or any
     other runtime class raises NoMethodError as CRuby does. */
  /* beside user arms the call's type is theirs: the Time arm joins only
     where its String fits (a user strftime answering something else keeps
     the switch it had) */
  if (is_strftime && (ps->ncand == 0 || ret == TY_STRING || ret == TY_POLY)) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_STRFTIME, -1, TY_UNKNOWN, PC_SAME);
    char fa[64];
    if (repr_of(c, argv[0]).kind == RK_BOXED) snprintf(fa, sizeof fa, "sp_poly_arg_str_chk(_t%d)", atmp[0]);
    else snprintf(fa, sizeof fa, "%s", strarg);
    if (ret == TY_POLY)
      buf_printf(b, " case SP_BUILTIN_TIME: _t%d = sp_box_str_new(sp_time_strftime_s((sp_Time *)_t%d.v.p, %s)); break;", tr, tv, fa);
    else
      buf_printf(b, " case SP_BUILTIN_TIME: _t%d = sp_time_strftime_s((sp_Time *)_t%d.v.p, %s); break;", tr, tv, fa);
    /* with user arms in the switch, the default is theirs to emit */
    if (ps->ncand == 0)
      buf_printf(b, " default: sp_raise_cls(\"NoMethodError\", sp_nomethod_msg(\"strftime\", _t%d)); break;", tv);
  }
  /* the poly value may actually be a string-keyed hash: dispatch `[]` /
     `fetch` to the matching hash storage, boxing the value into the poly
     result. */
  if ((is_aref || is_fetch) && repr_as_ty(c, argv[0]) == TY_STRING) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_AREF_STR, -1, TY_UNKNOWN, PC_SAME);
    TyKind trt = is_scalar_ret(ret) ? ret : TY_INT;  /* the result temp's type */
    static const TyKind HV[] = { TY_STR_STR_HASH, TY_STR_INT_HASH, TY_STR_POLY_HASH };
    for (unsigned hvi = 0; hvi < sizeof HV / sizeof HV[0]; hvi++) {
      TyKind ht = HV[hvi];
      const char *hn = ty_hash_cname(ht), *hcls = hash_box_cls(ht);
      /* only a variant whose value fits the result temp can be emitted */
      if (ret != TY_POLY && ty_hash_val(ht) != trt) continue;
      char hx[200], getx[200];
      snprintf(hx, sizeof hx, "(sp_%sHash *)_t%d.v.p", hn, tv);
      snprintf(getx, sizeof getx, "sp_%sHash_get(%s, %s)", hn, hx, strarg);
      /* `[]` answers the hash's default on a miss, which the storage's
         own read already knows: the has_key gate below is fetch's, and
         in front of `[]` it answered nil for a Hash.new("") (#5544) */
      if (is_aref) {
        char gx[96]; snprintf(gx, sizeof gx, "sp_poly_get_str(_t%d, %s)", tv, strarg);
        buf_printf(b, " case %s: _t%d = ", hcls, tr);
        if (ret == TY_POLY) buf_puts(b, gx); else emit_unbox_text(c, trt, gx, b);
        buf_puts(b, "; break;");
        continue;
      }
      buf_printf(b, " case %s: _t%d = sp_%sHash_has_key(%s, %s) ? ", hcls, tr, hn, hx, strarg);
      /* (boxed: a String value as the Hash holds it, the handle's own box; an Integer one with its nil,
         which a Hash a store of nil marked holds beside it, whichever Hash the boxed receiver is) */
      if (ret == TY_POLY && ty_hash_val(ht) == TY_INT) buf_printf(b, "sp_box_oint(sp_%sHash_vget(%s, %s))", hn, hx, strarg);
      else if (ret == TY_POLY) emit_hash_val_box_text(c, ht, hx, strarg, b); else buf_puts(b, getx);
      buf_puts(b, " : ");
      if (is_fetch) emit_poly_fetch_absent(c, argc, atmp, argc == 2 ? atmp_ty[1] : TY_UNKNOWN, argc == 2 && T->atmp_h && T->atmp_h[1], argv[0], ret, trt, b);
      else buf_puts(b, ret == TY_POLY ? "sp_box_nil()" : default_value_from_compiler(c, trt));
      buf_puts(b, "; break;");
    }
    /* the poly value may be a generic PolyPolyHash keyed by (boxed) strings
       -- a `to_h { |x| [x.name, x] }` result widened to poly, indexed by a
       string (doom's `@flats[anim_flat(name)]`). The STR_*_HASH arms above
       only match native-string-keyed storage, so box the string key and
       look it up in the poly-keyed storage. Only for `[]` (nil on miss);
       `fetch` keeps falling through to its default-seed (a bare get would
       drop the caller's supplied default). */
    /* `[]` returns nil on a miss; `fetch` must return the present value or
       fall back to its supplied default / raise KeyError -- so gate the get
       on a has_key check (a bare get would drop the caller's default and
       mistake a stored nil for absence). */
    if (is_aref || is_fetch) {
      char getx[220], hx[220];
      snprintf(getx, sizeof getx, "sp_PolyPolyHash_get((sp_PolyPolyHash *)_t%d.v.p, sp_box_str_new(%s))", tv, strarg);
      snprintf(hx, sizeof hx, "sp_PolyPolyHash_has_key((sp_PolyPolyHash *)_t%d.v.p, sp_box_str_new(%s))", tv, strarg);
      buf_printf(b, " case SP_BUILTIN_POLY_POLY_HASH: _t%d = ", tr);
      if (is_fetch) buf_printf(b, "%s ? ", hx);
      if (ret == TY_POLY) buf_puts(b, getx);
      else emit_unbox_text(c, trt, getx, b);
      if (is_fetch) { buf_puts(b, " : "); emit_poly_fetch_absent(c, argc, atmp, argc == 2 ? atmp_ty[1] : TY_UNKNOWN, argc == 2 && T->atmp_h && T->atmp_h[1], argv[0], ret, trt, b); }
      buf_puts(b, "; break;");
    }
  }
  /* a symbol-keyed hash (`{ name: ... }`) reaches here as SymPolyHash; add
     its `[]` / `fetch` arm so a Hash receiver indexed by a symbol is not
     dropped when a user class also defines an instance `[]` (#1437). */
  if ((is_aref || is_fetch) && repr_as_ty(c, argv[0]) == TY_SYMBOL) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_AREF_SYM, -1, TY_UNKNOWN, PC_SAME);
    TyKind trt = is_scalar_ret(ret) ? ret : TY_INT;
    char getx[200];
    snprintf(getx, sizeof getx, "sp_SymPolyHash_get((sp_SymPolyHash *)_t%d.v.p, _t%d)", tv, atmp[0]);
    /* `[]` answers the hash's default on a miss, which the storage's own
       read already knows: the has_key gate is fetch's, as for the String
       keys above (#5544), and in front of `[]` it answered nil for a
       Hash.new("") */
    buf_printf(b, " case SP_BUILTIN_SYM_POLY_HASH: _t%d = ", tr);
    if (is_fetch) buf_printf(b, "sp_SymPolyHash_has_key((sp_SymPolyHash *)_t%d.v.p, _t%d) ? ", tv, atmp[0]);
    if (ret == TY_POLY) buf_puts(b, getx);
    else if (trt == TY_STRING) buf_printf(b, "sp_poly_to_s(%s)", getx);
    else if (trt == TY_FLOAT) buf_printf(b, "sp_poly_to_f(%s)", getx);
    else buf_printf(b, "sp_poly_to_i(%s)", getx);
    if (is_fetch) {
      buf_puts(b, " : ");
      emit_poly_fetch_absent(c, argc, atmp, argc == 2 ? atmp_ty[1] : TY_UNKNOWN, argc == 2 && T->atmp_h && T->atmp_h[1], argv[0], ret, trt, b);
    }
    buf_puts(b, "; break;");
    /* a symbol key against generic poly-keyed storage: an empty `{}`
       literal boxes as PolyPolyHash, so a symbol-keyed [] / fetch must
       reach it too (the arm above only matches SymPolyHash) */
    {
      char getx2[220], hx2[220];
      snprintf(getx2, sizeof getx2, "sp_PolyPolyHash_get((sp_PolyPolyHash *)_t%d.v.p, sp_box_sym(_t%d))", tv, atmp[0]);
      snprintf(hx2, sizeof hx2, "sp_PolyPolyHash_has_key((sp_PolyPolyHash *)_t%d.v.p, sp_box_sym(_t%d))", tv, atmp[0]);
      buf_printf(b, " case SP_BUILTIN_POLY_POLY_HASH: _t%d = ", tr);
      if (is_fetch) buf_printf(b, "%s ? ", hx2);
      if (ret == TY_POLY) buf_puts(b, getx2);
      else emit_unbox_text(c, trt, getx2, b);
      if (is_fetch) { buf_puts(b, " : "); emit_poly_fetch_absent(c, argc, atmp, argc == 2 ? atmp_ty[1] : TY_UNKNOWN, argc == 2 && T->atmp_h && T->atmp_h[1], argv[0], ret, trt, b); }
      buf_puts(b, "; break;");
    }
  }
  /* a poly-keyed `[]` on a poly value that is actually a Hash: dispatch to
     the hash storage by the (boxed) poly key. The string/symbol-key arms
     above only fire for a statically-typed key; a key that stayed poly
     (a method param, e.g. `@textures[name]` in doom's TextureManager, where
     @textures = result[:textures] widened the Hash to a poly local) has no
     static key type, so without this arm the receiver switch fell through
     every Hash cls_id and returned nil. */
  /* fetch mirrors `[]` here: same runtime storage kinds, but gated on a
     has_key check so a present key returns its value while an absent key
     falls back to the supplied default / raises KeyError (a bare
     sp_poly_index_poly returns nil on a miss, which fetch must not do). */
  /* A TY_UNKNOWN key is held boxed-as-poly (atmp_ty == TY_POLY above), so
     it flows through sp_poly_index_poly / sp_poly_has_key exactly like an
     explicit poly key -- cover it here so a Hash reached by such a key is
     not dropped to nil (gemini review). */
  if ((is_aref || is_fetch) &&
      (repr_of(c, argv[0]).kind == RK_BOXED || repr_as_ty(c, argv[0]) == TY_UNKNOWN)) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_AREF_POLY, -1, TY_UNKNOWN, PC_SAME);
    TyKind ptrt = is_scalar_ret(ret) ? ret : TY_INT;
    buf_puts(b, " case SP_BUILTIN_STR_POLY_HASH: case SP_BUILTIN_POLY_POLY_HASH:"
                " case SP_BUILTIN_SYM_POLY_HASH: case SP_BUILTIN_STR_STR_HASH:"
                " case SP_BUILTIN_STR_INT_HASH: case SP_BUILTIN_INT_STR_HASH:");
    char gx[64], hx[64]; snprintf(gx, sizeof gx, "sp_poly_index_poly(_t%d, _t%d)", tv, atmp[0]);
    snprintf(hx, sizeof hx, "sp_poly_has_key(_t%d, _t%d)", tv, atmp[0]);
    buf_printf(b, " _t%d = ", tr);
    if (is_fetch) buf_printf(b, "%s ? ", hx);
    if (ret == TY_POLY) buf_puts(b, gx);
    else emit_unbox_text(c, ptrt, gx, b);
    if (is_fetch) { buf_puts(b, " : "); emit_poly_fetch_absent(c, argc, atmp, argc == 2 ? atmp_ty[1] : TY_UNKNOWN, argc == 2 && T->atmp_h && T->atmp_h[1], argv[0], ret, ptrt, b); }
    buf_puts(b, "; break;");
  }
  /* eql?/equal?/is_a?/kind_of?/instance_of? on a builtin-scalar (or
     un-overridden object) poly value: the switch default answers via the
     universal predicate, with the (boxed) argument reused from atmp. */
  if (is_pred) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_PRED_N, -1, TY_UNKNOWN, PC_SAME);
    char tvref[24]; snprintf(tvref, sizeof tvref, "_t%d", tv);
    Buf ab = {0}, hb = {0};
    int held = poly_case_arg_boxed(c, T, kw, 0, &ab, &hb);
    const char *argref = ab.p ? ab.p : "sp_box_nil()";
    buf_printf(b, " default:%s _t%d = ", hb.p ? hb.p : "", tr);
    if (ret == TY_POLY) { buf_puts(b, "sp_box_bool("); emit_poly_pred_value(c, id, tvref, argref, b); buf_puts(b, ")"); }
    else emit_poly_pred_value(c, id, tvref, argref, b);
    buf_puts(b, held ? "; } break;" : "; break;");
    free(hb.p);
    free(ab.p);
  }
}

/* The `default:` arm of a boxed `[]` or `fetch` dispatch: the builtin read
   `gen`, after the program's root method (an Object#[]) for every value no
   builtin answers the name for ahead of Object (emit_poly_root_default). */
static void emit_poly_aref_default(Compiler *c, int id, int recv, const char *name, const PolyTemps *T,
                                   const PolyKw *kw, const char *gen, Buf *b) {
  TyKind ret = T->ret;
  buf_puts(b, " default:");
  if (emit_poly_root_default_kw(c, id, recv, name, T, kw, T->tr, b) == 2)
    return;
  buf_printf(b, " _t%d = ", T->tr);
  if (ret == TY_POLY) buf_puts(b, gen);
  else emit_unbox_text(c, is_scalar_ret(ret) ? ret : TY_INT, gen, b);
  buf_puts(b, "; break;");
}

/* The numeric surface a poly receiver answers for ITSELF, when the poly
   method dispatch exists only because a user class happens to own the name.
   Each row is a name whose ordinary emitter declines a contested name (its
   own `!user_defines_or_reads` guard) and falls through to the dispatch,
   where the switch's default arm has to answer for a receiver that really is
   a number.

   Three separate fixes each copied the arm beside the last one -- the
   `ob13` / `ob14` / `ob15` numbering is what that looks like in the end --
   so a fourth name is one row here instead.

   The table ALSO gated whether the switch opened at all, because a
   colliding class may define the name at an arity the call site does not
   use, which leaves the candidate count 0 and every other flag false. That
   was the wrong place to answer it, and the gate below answers it properly
   now by asking whether any user class owns the NAME, which is the question
   the emitters themselves ask when they stand down. So this is a table of
   arms only. Reading it as a gate had swallowed `str.start_with?`,
   `arr.flatten`, `h.default` and a dozen more that no numeric row was ever
   going to cover.

   What the rows differ in is exactly three things: which runtime helper
   answers, how the argument reaches it, and how its answer is fitted to the
   slot the dispatch assigns into. */
typedef enum {
  NPA_BOXED,       /* the helper answers sp_RbVal: straight into a poly slot, unboxed into a scalar one */
  NPA_PAIR,        /* ... and answers a PAIR, which no scalar slot can hold: divmod, gcdlcm */
  NPA_FLOAT,       /* sp_float */
  NPA_INT_ARRAY,   /* sp_IntArray * */
  NPA_BOOL         /* sp_bool */
} NumArmKind;

static const struct {
  const char *nm;
  int min_argc, max_argc;
  const char *fn;     /* the helper at min_argc */
  const char *fn2;    /* ... and the one a second argument selects (pow's modulus) */
  NumArmKind kind;
  int arg_int;        /* the argument goes over as a machine int, not boxed (digits' base) */
  int extra;          /* a trailing constant the helper takes, -1 for none */
  TyKind box_as;      /* for NPA_PAIR / NPA_INT_ARRAY: what the poly slot boxes it as */
} SP_NUM_ARM[] = {
  {"gcd",       1, 1, "sp_poly_int_gcd",     NULL,                  NPA_BOXED,     0, -1, TY_UNKNOWN},
  {"lcm",       1, 1, "sp_poly_int_lcm",     NULL,                  NPA_BOXED,     0, -1, TY_UNKNOWN},
  {"ceildiv",   1, 1, "sp_poly_int_ceildiv", NULL,                  NPA_BOXED,     0, -1, TY_UNKNOWN},
  {"gcdlcm",    1, 1, "sp_poly_int_gcdlcm",  NULL,                  NPA_PAIR,      0, -1, TY_POLY_ARRAY},
  {"pow",       1, 2, "sp_poly_int_pow",     "sp_poly_int_powmod_recv", NPA_BOXED,     0, -1, TY_UNKNOWN},
  {"digits",    1, 1, "sp_poly_int_digits",  NULL,                  NPA_INT_ARRAY, 1, -1, TY_INT_ARRAY},
  {"allbits?",  1, 1, "sp_poly_int_bits_test", NULL,                NPA_BOOL,      0,  0, TY_UNKNOWN},
  {"anybits?",  1, 1, "sp_poly_int_bits_test", NULL,                NPA_BOOL,      0,  1, TY_UNKNOWN},
  {"nobits?",   1, 1, "sp_poly_int_bits_test", NULL,                NPA_BOOL,      0,  2, TY_UNKNOWN},
  {"divmod",    1, 1, "sp_poly_divmod",      NULL,                  NPA_PAIR,      0, -1, TY_UNKNOWN},
  {"remainder", 1, 1, "sp_poly_remainder",   NULL,                  NPA_BOXED,     0, -1, TY_UNKNOWN},
  {"fdiv",      1, 1, "sp_poly_fdiv_v",      NULL,                  NPA_BOXED,     0, -1, TY_UNKNOWN},
  {"quo",       1, 1, "sp_poly_quo",         NULL,                  NPA_BOXED,     0, -1, TY_UNKNOWN},
  {"modulo",    1, 1, "sp_poly_modulo",      NULL,                  NPA_BOXED,     0, -1, TY_UNKNOWN},
  {"div",       1, 1, "sp_poly_div_m",       NULL,                  NPA_BOXED,     0, -1, TY_UNKNOWN},
  {NULL, 0, 0, NULL, NULL, NPA_BOXED, 0, -1, TY_UNKNOWN}
};

int poly_num_arm(const char *name, int argc) {
  if (!name) return -1;
  for (int i = 0; SP_NUM_ARM[i].nm; i++)
    if (sp_streq(name, SP_NUM_ARM[i].nm) &&
        argc >= SP_NUM_ARM[i].min_argc && argc <= SP_NUM_ARM[i].max_argc) return i;
  return -1;
}

/* The generic `default:` tail the plan gives a poly dispatch with
   arguments (cpoly_obj_default_n): the Object reopening's arity refusal,
   or its visibility's NoMethodError for the receiver _t<tv>. 1 when
   written; the builtin surface's trial is the tail otherwise. */
static int emit_poly_plan_default_n(Compiler *c, int id, const char *name, int kwh, int pos_argc, int splat_a,
                                    int tv, Buf *b) {
  const PolyPlan p = cplan_poly(c, id);
  for (int i = 0; i < p.n; i++) {
    const PolyArm *a = &p.arm[i];
    if (a->key != PA_KEY_DEFAULT || (a->kind != PA_ARITY && a->kind != PA_VIS)) continue;
    if (a->kind == PA_VIS) {
      buf_puts(b, " ");
      emit_vis_raise_boxed(a->vis, name, tv, b);
      buf_puts(b, "; break;");
    }
    else {
      char exp[600];
      poly_arm_count(c, &c->scopes[a->mi], kwh, pos_argc, splat_a, exp, sizeof exp);
      buf_puts(b, " "); emit_poly_arity_raise(b, exp); buf_puts(b, " break;");
    }
    if (g_plan_check) pa_observe(a->kind, PA_KEY_DEFAULT, a->mi, TY_UNKNOWN, PC_VOID);
    return 1;
  }
  return 0;
}

/* The `default:` arm of a poly dispatch with arguments: for a switch of
   user-class arms alone, the generic one (`replace`, the numeric surface,
   String#index, find_index, then the builtin surface or the raise); for a
   name a builtin answers by its own kind, that name's (first(n), delete,
   dig, values_at, merge, `[]` and fetch). */
/* The raise of a dispatch's default no arm took (the receiver in _t<tv>): NoMethodError for the name. For the
   method_missing a call was split into (cls_value_raise_name), on a value whose class has none, the miss of the
   call as written, its name and its arguments past the name's, as CRuby's BasicObject#method_missing gives it. */
static void emit_poly_miss_raise(Compiler *c, int id, const char *name, const PolyTemps *T, int tv, Buf *b) {
  const char *wn = cls_value_raise_name(c->nt, id, name);
  int argc = T->argc;
  if (wn == name || argc < 1 || T->pos_argc != argc || !T->atmp || !T->atmp_ty ||
      nt_argv_has(c->nt, T->argv, argc, NT_ARG_SPLAT | NT_ARG_BLOCK | NT_ARG_KEYWORDS)) {
    buf_printf(b, " sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)); break;", c_lit_text(name), tv);
    return;
  }
  buf_printf(b, " sp_raise_nomethod(sp_nomethod_msg_args(\"%s\", _t%d, %d, (sp_RbVal[]){", c_lit_text(wn), tv, argc - 1);
  for (int a = 1; a < argc; a++) {
    char tn[24]; snprintf(tn, sizeof tn, "_t%d", T->atmp[a]);
    if (a > 1) buf_puts(b, ", ");
    if (T->atmp_ty[a] == TY_POLY) buf_puts(b, tn);
    else emit_poly_temp_boxed(c, T, a, tn, b);
  }
  if (argc == 1) buf_puts(b, "sp_box_nil()");
  buf_puts(b, "})); break;");
}
void emit_poly_defaults_n(Compiler *c, int id, int recv, const char *name, const PolySpecialsN *ps,
                          const PolyTemps *T, const PolyKw *kw, int splat_a, int is_aref, int is_aref2,
                          int is_fetch, int blk_tmp2, int is_setter_val, Buf *b) {
  const NodeTable *nt = c->nt;
  int argc = T->argc, pos_argc = T->pos_argc;
  const int *argv = T->argv, *atmp = T->atmp;
  const TyKind *atmp_ty = T->atmp_ty;
  TyKind ret = T->ret;
  int tv = T->tv, tr = T->tr;
  int is_pred = ps->pred, is_strftime = ps->strftime, is_include = ps->include, is_push = ps->push;
  int is_cover = ps->cover, is_gcdlcm = ps->gcdlcm, is_strdel = ps->strdel, is_strsplit = ps->strsplit;
  int is_pdelete = ps->pdelete, is_pdig = ps->pdig, is_pvalues_at = ps->pvalues_at;
  int is_pfirstn = ps->pfirstn, is_pmerge = ps->pmerge, is_arr_index = ps->arr_index;
  int pa_frame = g_plan_check ? pa_current() : -1;
  enum { DN_NONE = 0, DN_REPLACE, DN_UPTO, DN_ROUND, DN_FIND_INDEX, DN_RINDEX };
  static const PolyNameArm k_def_n[] = {
    {"replace", DN_REPLACE, NULL, 0}, {"upto", DN_UPTO, NULL, 1}, {"downto", DN_UPTO, NULL, 0},
    {"round", DN_ROUND, NULL, 0}, {"find_index", DN_FIND_INDEX, NULL, 0}, {"rindex", DN_RINDEX, NULL, 0},
  };
  const PolyNameArm *da = POLY_NAME_FIND(k_def_n, name);
  int dop = da ? da->op : DN_NONE;
  int kwmark = g_argov.n;
  if (bop_share_named(BOP_ANY_ARRAY, name) == BSH_PACK) {
    for (int e = 0; e < kw->kwn; e++) {
      int v = nt_ref(nt, kw->kwels[e], "value");
      if (v >= 0) bind_poly_arg_temp(c, v, kw->kwty[e], kw->kwtmp[e]);
    }
  }
  /* Same fallthrough rule as the zero-arg dispatch, but only when the
     switch is made of user-class arms alone. Where a builtin pre-arm is in
     play the fallthrough can mean "right receiver, wrong argument" --
     `"abc".include?(:x)` is a TypeError in CRuby, not a NoMethodError --
     so those names keep their existing answer rather than gain a
     mislabelled raise (#3394). */
  if (!is_pred && !(is_strftime && ps->ncand == 0) && !is_aref && !is_aref2 && !is_fetch && !is_include &&
      !is_push && !is_cover && !is_gcdlcm && !is_strdel && !is_strsplit &&
      !is_pdelete && !is_pdig && !is_pvalues_at && !is_pfirstn && !is_pmerge) {
        if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_ND_GENERIC, -1, TY_UNKNOWN, PC_SAME);
    buf_puts(b, " default:");
    size_t dl_pos = b->len;   /* the builtin fallback below reads it */
    /* (the program's root method for the values no class answers ahead, the whole default where none does:
       cplan_root_default) */
    int root_whole = emit_poly_root_default_kw(c, id, recv, name, T, kw, is_setter_val ? -1 : tr, b) == 2;
    /* `replace` reaches this dispatch only because a user class owns the
       name; a String, Array or Hash receiver still has to be replaced
       rather than told it has no such method. Same shape as the to_i /
       to_h / join arms of the zero-argument dispatch (#4240). */
    if (dop == DN_REPLACE && argc == 1 && splat_a < 0 && ret == TY_POLY) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_ND_REPLACE, -1, TY_UNKNOWN, PC_SAME);
      Buf rb9; memset(&rb9, 0, sizeof rb9);
      /* (a keyword hash, `h.replace(b: 12)`, has no temp of its own: the Hash built again from the temps its
         values were evaluated into) */
      if (kw->kwh >= 0 && kw->kwtmp && (argv[0] == kw->kwh || atmp[0] <= 0)) {
        int kwm = g_argov.n;
        for (int e = 0; e < kw->kwn; e++) {
          int v = nt_ref(nt, kw->kwels[e], "value");
          if (v >= 0) view_bind_temp(v, kw->kwtmp[e]);
        }
        /* (its statements stay in the arm, where the temps are: not hoisted ahead of the dispatch) */
        Buf pre9; memset(&pre9, 0, sizeof pre9);
        Buf val9; memset(&val9, 0, sizeof val9);
        Buf *sv_pre9 = g_pre;
        g_pre = &pre9;
        emit_boxed(c, kw->kwh, &val9);
        g_pre = sv_pre9;
        buf_printf(&rb9, "({ %s %s; })", pre9.p ? pre9.p : "", val9.p ? val9.p : "sp_box_nil()");
        free(pre9.p); free(val9.p);
        view_unbind(kwm);
      }
      else { char tn9[32]; snprintf(tn9, sizeof tn9, "_t%d", atmp[0]);
        if (atmp_ty[0] == TY_POLY) buf_puts(&rb9, tn9);
        else emit_poly_temp_boxed(c, T, 0, tn9, &rb9); }
      buf_printf(b, " _t%d = sp_poly_replace_any(_t%d, %s); break;",
                 tr, tv, rb9.p ? rb9.p : "sp_box_nil()");
      free(rb9.p);
    }
    /* blockless upto / downto: a class defining the name took the
       dispatch, and the Integer (a promote-mode sum is boxed) or String in
       the same slot fell to the raise below (tzinfo's `(year + 1).upto(n)`
       beside the date package's Date#upto) */
    else if (dop == DN_UPTO && argc == 1 && pos_argc == 1 &&
             splat_a < 0 && blk_tmp2 < 0 && nt_ref(nt, id, "block") < 0 && ret == TY_POLY) {
      Buf ub; memset(&ub, 0, sizeof ub);
      { char tn[32]; snprintf(tn, sizeof tn, "_t%d", atmp[0]);
        if (atmp_ty[0] == TY_POLY) buf_puts(&ub, tn);
        else emit_poly_temp_boxed(c, T, 0, tn, &ub); }
      buf_printf(b, " _t%d = sp_poly_upto_enum(_t%d, %s, %d); break;",
                 tr, tv, ub.p ? ub.p : "sp_box_nil()", (int)da->flag);
      free(ub.p);
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_ND_UPTO, -1, TY_UNKNOWN, PC_SAME);
    }
    /* round(n) / ceil(n) / floor(n) / truncate(n): a class defining
       `round(digits)` took over the name, and the Integer or Float in
       the same slot fell to the raise below (#4532). The zero-arg forms
       have their arm in the other dispatch; these answer through the
       boxed helpers the no-user-class path uses. */
    /* round(half: m) / round(n, half: m) the same way: a Float or an
       Integer through the half-mode helpers the typed routes use, the
       keyword hash no positional (it was read as the digit count, and the
       arm named a temp nothing declared, #12898) */
    else if (poly_round_half_call(nt, id, name, pos_argc) && splat_a < 0 && kw && kw->kwn == 1) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_ND_ROUND, -1, TY_UNKNOWN, PC_SAME);
      char nd9[64];
      if (pos_argc == 0) snprintf(nd9, sizeof nd9, "0");
      else if (atmp_ty[0] == TY_POLY) snprintf(nd9, sizeof nd9, "sp_poly_arg_int_chk(_t%d)", atmp[0]);
      else snprintf(nd9, sizeof nd9, "(sp_int)_t%d", atmp[0]);
      Buf mb; memset(&mb, 0, sizeof mb);
      { char tn[32]; snprintf(tn, sizeof tn, "_t%d", kw->kwtmp[0]);
        if (kw->kwty[0] == TY_POLY) buf_puts(&mb, tn);
        else emit_boxed_text(c, kw->kwty[0], tn, &mb); }
      Buf nv9; memset(&nv9, 0, sizeof nv9);
      buf_printf(&nv9, "(_t%d.tag == SP_TAG_FLT ? sp_float_round_half_v(_t%d.v.f, %s, %s)"
                       " : _t%d.tag == SP_TAG_INT ? sp_int_round_half_v(_t%d.v.i, %s, %s)"
                       " : (sp_raise_nomethod(sp_nomethod_msg(\"round\", _t%d)), sp_box_nil()))",
                 tv, tv, nd9, mb.p ? mb.p : "sp_box_nil()", tv, tv, nd9, mb.p ? mb.p : "sp_box_nil()", tv);
      free(mb.p);
      buf_printf(b, " _t%d = ", tr);
      plan_put_result(c, id, ret, nv9.p ? nv9.p : "", b);
      buf_puts(b, "; break;");
      free(nv9.p);
    }
    else if (is_round_family(name) && argc == 1 && pos_argc == 1 && splat_a < 0) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_ND_ROUND, -1, TY_UNKNOWN, PC_SAME);
      char nd9[64];
      /* a Float count is range-checked where the receiver is a number: the
         _fdigits helpers, whose call is as long as the cast it replaces */
      int fd9 = atmp_ty[0] == TY_FLOAT;
      if (atmp_ty[0] == TY_POLY) snprintf(nd9, sizeof nd9, "sp_poly_arg_int_chk(_t%d)", atmp[0]);
      else if (fd9) snprintf(nd9, sizeof nd9, "_t%d", atmp[0]);
      else snprintf(nd9, sizeof nd9, "(sp_int)_t%d", atmp[0]);
      Buf nv9; memset(&nv9, 0, sizeof nv9);
      if (dop == DN_ROUND) buf_printf(&nv9, fd9 ? "sp_poly_round_n_fdigits(_t%d, %s)" : "sp_poly_round_n(_t%d, %s)", tv, nd9);
      else buf_printf(&nv9, fd9 ? "sp_poly_prec_n_fdigits(_t%d, %s, %s)" : "sp_poly_prec_n(_t%d, %s, %s)", tv, nd9,
                      name[0] == 'c' ? "SP_PREC_CEIL" : name[0] == 'f' ? "SP_PREC_FLOOR" : "SP_PREC_TRUNC");
      buf_printf(b, " _t%d = ", tr);
      plan_put_result(c, id, ret, nv9.p ? nv9.p : "", b);
      buf_puts(b, "; break;");
      free(nv9.p);
    }
    /* Integer-only arithmetic a user class can shadow the same way
       : a class defining `gcd`/`lcm`/`ceildiv`/`pow`/`digits`/
       `allbits?` etc. took over the name, and the Integer or Bignum in
       the same slot fell to the raise below with no arm of its own --
       the same gap `bit_length`, `round(n)` and friends had. The
       runtime helpers are the ones the no-user-class path already calls
       (codegen_call_recv.c's `sp_poly_int_*` table), and they raise for
       a receiver that is not a number, as CRuby does. */
    /* The numeric surface, from the table beside emit_poly_method_dispatch:
       box the argument the dispatch already hoisted, call the helper the
       no-user-class path calls, and fit the answer to the slot. The count
       is the positional one: a keyword hash is no hoisted argument, and a
       call of a name here with keywords alone (`xml.div(xmlns: ...) { }`
       on a boxed builder) read the temp of a positional it never had. */
    else if (splat_a < 0 && poly_num_arm(name, pos_argc) >= 0) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_ND_NUM, -1, TY_UNKNOWN, PC_SAME);
      int ai = poly_num_arm(name, pos_argc);
      Buf ab9; memset(&ab9, 0, sizeof ab9);
      { char an9[32]; snprintf(an9, sizeof an9, "_t%d", atmp[0]);
        if (SP_NUM_ARM[ai].arg_int) {
          if (atmp_ty[0] == TY_POLY) buf_printf(&ab9, "sp_poly_arg_int_chk_w(_t%d, 1)", atmp[0]);
          else buf_printf(&ab9, "(sp_int)_t%d", atmp[0]);
        }
        else if (atmp_ty[0] == TY_POLY) buf_puts(&ab9, an9);
        else emit_poly_temp_boxed(c, T, 0, an9, &ab9); }
      const char *a9 = ab9.p ? ab9.p : "sp_box_nil()";
      Buf bb9; memset(&bb9, 0, sizeof bb9);
      const char *fn9 = SP_NUM_ARM[ai].fn;
      if (pos_argc > SP_NUM_ARM[ai].min_argc && SP_NUM_ARM[ai].fn2) {
        fn9 = SP_NUM_ARM[ai].fn2;
        char bn9[32]; snprintf(bn9, sizeof bn9, "_t%d", atmp[1]);
        if (atmp_ty[1] == TY_POLY) buf_puts(&bb9, bn9);
        else emit_poly_temp_boxed(c, T, 1, bn9, &bb9);
      }
      char gv9[320];
      if (bb9.p)
        snprintf(gv9, sizeof gv9, "%s(_t%d, %s, %s)", fn9, tv, a9, bb9.p);
      else if (SP_NUM_ARM[ai].extra >= 0)
        snprintf(gv9, sizeof gv9, "%s(_t%d, %s, %d)", fn9, tv, a9, SP_NUM_ARM[ai].extra);
      else
        snprintf(gv9, sizeof gv9, "%s(_t%d, %s)", fn9, tv, a9);
      /* A pair fits a poly slot and an array one, and nothing else: a
         scalar slot cannot hold it, so the arm raises there rather than
         build a value it would have to throw away. Asking the slot rather
         than asking only whether it is poly is the fourth instance of
         this family -- `n.gcdlcm(8)` raised "undefined method 'gcdlcm'"
         whenever the dispatch had typed the call from the builtin answer
         alone, which is every program where the colliding class's own
         arity keeps it out of the candidate set. */
      if (SP_NUM_ARM[ai].kind == NPA_PAIR &&
          ret != TY_POLY &&
          (SP_NUM_ARM[ai].box_as != TY_UNKNOWN ? ret != SP_NUM_ARM[ai].box_as
                                               : (ret != TY_POLY_ARRAY && ret != TY_INT_ARRAY)))
        buf_printf(b, " sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)); break;", name, tv);
      else {
        buf_printf(b, " _t%d = ", tr);
        switch (SP_NUM_ARM[ai].kind) {
          case NPA_BOXED:
            plan_put_result(c, id, ret, gv9, b);
            break;
          case NPA_PAIR: {
            /* box_as names the pointer kind the helper answers directly;
               without one it answers an sp_RbVal already. */
            int raw9 = SP_NUM_ARM[ai].box_as != TY_UNKNOWN;
            if (ret == TY_POLY) {
              if (raw9) emit_boxed_text(c, SP_NUM_ARM[ai].box_as, gv9, b);
              else buf_puts(b, gv9);
            }
            else if (raw9 && ret == SP_NUM_ARM[ai].box_as) buf_puts(b, gv9);
            else emit_unbox_text(c, ret, gv9, b);
            break; }
          case NPA_FLOAT:
            if (ret == TY_POLY) emit_boxed_text(c, TY_FLOAT, gv9, b);
            else buf_puts(b, gv9);
            break;
          case NPA_INT_ARRAY:
            if (ret == TY_POLY) emit_boxed_text(c, TY_INT_ARRAY, gv9, b);
            else if (ret == TY_POLY_ARRAY) buf_printf(b, "sp_IntArray_to_poly(%s)", gv9);
            else buf_puts(b, gv9);
            break;
          case NPA_BOOL:
            if (ret == TY_POLY) buf_printf(b, "sp_box_bool(%s)", gv9);
            else buf_puts(b, gv9);
            break;
        }
        buf_puts(b, "; break;");
      }
      free(ab9.p); free(bb9.p);
    }
    /* Search a boxed String before the Enumerable fallback. */
    else if (is_arr_index && dop != DN_FIND_INDEX) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_ND_STR_INDEX, -1, TY_UNKNOWN, PC_SAME);
      int tsi = ++g_tmp;
      Buf ab5; memset(&ab5, 0, sizeof ab5);
      { char tn5[32]; snprintf(tn5, sizeof tn5, "_t%d", atmp[0]);
        if (atmp_ty[0] == TY_POLY) buf_puts(&ab5, tn5);
        else if (atmp_ty[0] == TY_REGEX) buf_printf(&ab5, "sp_box_regexp(%s)", tn5);
        else emit_poly_temp_boxed(c, T, 0, tn5, &ab5); }
      if (argc == 2) {
        Buf offset = {0};
        char on[32];
        snprintf(on, sizeof on, "_t%d", atmp[1]);
        if (atmp_ty[1] == TY_POLY) buf_puts(&offset, on);
        else emit_poly_temp_boxed(c, T, 1, on, &offset);
        buf_printf(b, " if (sp_rbval_is_string(_t%d)) {"
                      " sp_oint _t%d = sp_poly_str_index_from_val(_t%d, %s, %s, %d); _t%d = ",
                   tv, tsi, tv, ab5.p ? ab5.p : "sp_box_nil()", offset.p ? offset.p : "sp_box_nil()",
                   dop == DN_RINDEX ? 1 : 0, tr);
        free(offset.p);
        /* the result slot carries whatever the call was inferred as: a
           nullable Integer rides as its oint, a poly slot boxes */
        if (ret == TY_POLY) buf_printf(b, "sp_box_oint(_t%d)", tsi);
        else buf_printf(b, "%s_t%d%s", repr_opt_producer(c, id) ? "" : "sp_oint_arg(", tsi, repr_opt_producer(c, id) ? "" : ")");
        buf_puts(b, "; break; }");
      }
      else {
        buf_printf(b, " if (sp_rbval_is_string(_t%d)) {"
                      " sp_oint _t%d = sp_poly_str_index_val(_t%d, %s, %d); _t%d = ",
                   tv, tsi, tv, ab5.p ? ab5.p : "sp_box_nil()",
                   dop == DN_RINDEX ? 1 : 0, tr);
        if (ret == TY_INT) buf_printf(b, "%s_t%d%s", repr_opt_producer(c, id) ? "" : "sp_oint_arg(", tsi, repr_opt_producer(c, id) ? "" : ")");
        else buf_printf(b, "sp_box_oint(_t%d)", tsi);
        buf_puts(b, "; break; }");
      }
      free(ab5.p);
    }
    /* find_index(value) over the other Enumerables: a Hash's pairs, a
       Range's members, an Enumerator's values, a user Enumerable's
       elements. Anything else still reports the missing method. */
    else if (is_arr_index && argc == 1) {
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_ND_FIND_INDEX, -1, TY_UNKNOWN, PC_SAME);
      int tsi = ++g_tmp;
      Buf ab7; memset(&ab7, 0, sizeof ab7);
      { char tn7[32]; snprintf(tn7, sizeof tn7, "_t%d", atmp[0]);
        if (atmp_ty[0] == TY_POLY) buf_puts(&ab7, tn7);
        else emit_poly_temp_boxed(c, T, 0, tn7, &ab7); }
      buf_printf(b, " { sp_oint _t%d; if (sp_poly_enum_find_index_val(_t%d, %s, &_t%d)) { _t%d = ",
                 tsi, tv, ab7.p ? ab7.p : "sp_box_nil()", tsi, tr);
      if (ret == TY_INT) buf_printf(b, "%s_t%d%s", repr_opt_producer(c, id) ? "" : "sp_oint_arg(", tsi, repr_opt_producer(c, id) ? "" : ")");
      else buf_printf(b, "sp_box_oint(_t%d)", tsi);
      buf_puts(b, "; break; } }");
      free(ab7.p);
    }
    /* a receiver no arm above claimed may still be a builtin that answers
       the name (Array#shift(n) under a user shift(n), #4831): ask the
       builtin surface before raising. Only where the default is still
       open -- nothing after the label yet, or only guarded arms, which
       end in `}`. A name arm above that already wrote the default's
       whole body (`gcd`'s ends `break;`) leaves what follows unreachable,
       and a builtin answer there was not even of the slot's type. */
    int dl_open = b->len == dl_pos || (b->len > 0 && b->p[b->len - 1] == '}');
    int obj_arity = dl_open && emit_poly_plan_default_n(c, id, name, kw->kwh, pos_argc, splat_a, tv, b);
    int sum_done = !obj_arity && dl_open && ret == TY_POLY &&
                   emit_poly_default_blk_arm(c, id, name, T, kw, blk_tmp2, b);
    int answer = sum_done ? 1 : 0;
    /* the builtin's re-entered call reads each keyword value from the temp
       the dispatch evaluated it into, as the pack-sharing names above do: the
       keyword hash has no temp of its own here (atmp holds none at its slot) */
    int kwvmark = g_argov.n;
    if (kw->kwtmp && bop_share_named(BOP_ANY_ARRAY, name) != BSH_PACK) {
      for (int e = 0; e < kw->kwn; e++) {
        int v = nt_ref(nt, kw->kwels[e], "value");
        if (v >= 0) bind_poly_arg_temp(c, v, kw->kwty[e], kw->kwtmp[e]);
      }
    }
    if (!obj_arity && !sum_done && !root_whole && (!dl_open ||
        (!(answer = emit_poly_aset_default(c, name, argc, atmp, atmp_ty, T->atmp_h, ret, tv, tr, b) ? 2 : 0) &&
         !(answer = emit_poly_builtin_default(c, id, recv, name, argc, argv, atmp, atmp_ty, T->atmp_h,
                                              ret, tv, is_setter_val ? -1 : tr, 0, b) ? 3 : 0))))
      emit_poly_miss_raise(c, id, name, T, tv, b);
    view_unbind(kwvmark);
    /* A declined builtin trial may leave a nested frame behind. Its
       result belongs to this switch, as the plan's trial does. */
    if (g_plan_check) pa_resume(pa_frame);
    if (g_plan_check && dl_open && !obj_arity)
      pa_observe(PA_TRIAL, PA_KEY_TRIAL + PT_GENERIC_TAIL, -1, TY_UNKNOWN, answer);
  }
  /* `[]` gets a default of its own. The arms above enumerate the kinds
     someone thought to add -- every ARRAY kind, the string- and
     symbol-keyed hashes -- and a receiver of any other kind matched
     nothing, leaving the result at its nil initializer: a read that
     answered nil with nothing raised (#3507). The runtime index dispatches
     on the receiver's own kind, and raises where there is no `[]` at all.
     The key goes boxed, since a Hash key is not an offset. */
  else if (is_pfirstn) {
    char nx[64]; snprintf(nx, sizeof nx, "_t%d", atmp[0]);
    char gen[256];
    /* a value that is no collection is the call's NoMethodError, as on the
       route without a user class (sp_poly_enum_chk): "hello".first(1)
       answered [] (last's helper asks itself) */
    int is_first = is_endpoint_first(name);
    char rv[64];
    if (is_first) snprintf(rv, sizeof rv, "sp_poly_enum_chk(_t%d, \"first\")", tv);
    else snprintf(rv, sizeof rv, "_t%d", tv);
    /* The count: an Integer as it is, a value known only at run time through
       the runtime's conversion (a Float truncates, anything else is CRuby's
       TypeError). A count of another known type (the keyword Hash a computed
       `public_send(*args, **kwargs)` hands every one-argument name, `first`
       among them) takes the same conversion boxed: its pointer went into the
       sp_int parameter as it was, and the C did not compile. */
    Buf cx; memset(&cx, 0, sizeof cx);
    /* Written keywords (`rows.first(id: 1)`) were split off for the user
       arms and left no temp, so the count named `_t0`. The Hash is built
       again here, after the receiver is known to be a collection. */
    Buf kwb; memset(&kwb, 0, sizeof kwb);
    int kw_block = 0, kw_count = kw && kw->kwh >= 0 && T->pos_argc == 0;
    if (kw_count) {
      if (is_first) buf_printf(&kwb, " (void)%s;", rv);
      else buf_printf(&kwb, " (void)sp_poly_last_n(_t%d, 0);", tv);
      buf_puts(&cx, "sp_poly_arg_int_chk(");
      kw_block = poly_case_arg_boxed(c, T, kw, 0, &cx, &kwb);
      buf_puts(&cx, ")");
    }
    else if (atmp_ty[0] == TY_INT) buf_puts(&cx, nx);
    else {
      buf_puts(&cx, "sp_poly_arg_int_chk(");
      if (atmp_ty[0] == TY_POLY) buf_puts(&cx, nx);
      else emit_poly_temp_boxed(c, T, 0, nx, &cx);
      buf_puts(&cx, ")");
    }
    snprintf(gen, sizeof gen, "sp_poly_%s_n(%s, %s)",
             is_first ? "first" : "last", rv, cx.p ? cx.p : nx);
    free(cx.p);
    if (ret == TY_POLY) {
      buf_puts(b, " default:");
      if (emit_poly_root_default_kw(c, id, recv, name, T, kw, tr, b) != 2)
        buf_printf(b, "%s _t%d = %s;%s break;", kwb.p ? kwb.p : "", tr, gen, kw_block ? " }" : "");
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_ND_FIRSTN, -1, TY_UNKNOWN, PC_SAME);
    }
    free(kwb.p);
  }
  else if (is_pdelete || is_pdig || is_pvalues_at) {
    /* A splatted key list has a length only the run time knows, so the
       fixed `(sp_RbVal[]){...}` cannot hold it -- every argument temp
       carried the whole array as ONE key and the call answered from the
       first (#4164). Flatten into a PolyArray and hand the callee its
       buffer instead. */
    int splat_n = nt_argv_has_splat(nt, argv, argc);
    int tkl = -1;
    if (splat_n && !is_pdelete) {
      tkl = ++g_tmp;
      buf_puts(b, " "); emit_root_new(b, "sp_PolyArray", tkl, "");
      for (int a = 0; a < argc; a++) {
        char tn[32]; snprintf(tn, sizeof tn, "_t%d", atmp[a]);
        if (nt_kind(nt, argv[a]) == NK_SplatNode) {
          int tsp = ++g_tmp, tsj = ++g_tmp;
          buf_printf(b, " sp_PolyArray *_t%d = sp_poly_to_poly_array(", tsp);
          if (atmp_ty[a] == TY_POLY) buf_puts(b, tn);
          else emit_poly_temp_boxed(c, T, a, tn, b);
          buf_printf(b, "); SP_GC_ROOT(_t%d);", tsp);
          buf_printf(b, " for (sp_int _t%d = 0; _t%d < sp_PolyArray_length(_t%d); _t%d++)"
                        " sp_PolyArray_push(_t%d, sp_PolyArray_get(_t%d, _t%d));",
                     tsj, tsj, tsp, tsj, tkl, tsp, tsj);
          continue;
        }
        buf_printf(b, " sp_PolyArray_push(_t%d, ", tkl);
        if (atmp_ty[a] == TY_POLY) buf_puts(b, tn);
        else emit_poly_temp_boxed(c, T, a, tn, b);
        buf_puts(b, ");");
      }
    }
    Buf ab; memset(&ab, 0, sizeof ab);
    for (int a = 0; a < argc; a++) {
      char tn[32]; snprintf(tn, sizeof tn, "_t%d", atmp[a]);
      if (a) buf_puts(&ab, ", ");
      if (atmp_ty[a] == TY_POLY) buf_puts(&ab, tn);
      else emit_poly_temp_boxed(c, T, a, tn, &ab);
    }
    char gen[512];
    /* delete(key) { |k| }: the block answers a key that was not there */
    int dblk = is_pdelete && nt_ref(nt, id, "block") >= 0 ? poly_call_blk_proc(c, id, blk_tmp2) : -1;
    if (is_pdelete && dblk >= 0)
      snprintf(gen, sizeof gen, "sp_poly_delete_key_blk_bytes(_t%d, %s, _t%d)", tv, ab.p ? ab.p : "sp_box_nil()", dblk);
    else if (is_pdelete)
      snprintf(gen, sizeof gen, "sp_poly_delete_key_bytes(_t%d, %s)", tv, ab.p ? ab.p : "sp_box_nil()");
    else if (tkl >= 0)
      snprintf(gen, sizeof gen, "sp_poly_%s(_t%d, _t%d->len, _t%d->data)",
               is_pdig ? "dig_n" : "values_at_n", tv, tkl, tkl);
    else
      snprintf(gen, sizeof gen, "sp_poly_%s(_t%d, %d, (sp_RbVal[]){%s})",
               is_pdig ? "dig_n" : "values_at_n", tv, argc, ab.p ? ab.p : "sp_box_nil()");
    /* Only when the result temp is the boxed one. The generic answer is
       whatever the receiver's own kind returns, and a switch whose result
       was typed from the user arm alone has no room for it: unboxing an
       Array into a `const char *` slot is worse than the raise. */
    if (ret == TY_POLY) {
      buf_puts(b, " default:");
      if (emit_poly_root_default_kw(c, id, recv, name, T, kw, tr, b) != 2)
        buf_printf(b, " _t%d = %s; break;", tr, gen);
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_ND_KEYS, -1, TY_UNKNOWN, PC_SAME);
    }
    free(ab.p);
  }
  else if (is_pmerge) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_ND_MERGE, -1, TY_UNKNOWN, PC_SAME);
    /* the operand is either a positional hash or the collapsed keywords */
    Buf mb; memset(&mb, 0, sizeof mb);
    if (pos_argc >= 1) {
      char tn[32]; snprintf(tn, sizeof tn, "_t%d", atmp[0]);
      if (atmp_ty[0] == TY_POLY) buf_puts(&mb, tn);
      else emit_poly_temp_boxed(c, T, 0, tn, &mb);
    }
    else {
      emit_kwh_pos_hash(c, kw, 1, &mb);
    }
    buf_puts(b, " default:");
    int root_whole = emit_poly_root_default_kw(c, id, recv, name, T, kw, tr, b) == 2;
    if (!root_whole && ret == TY_POLY)
      buf_printf(b, " _t%d = sp_box_obj(sp_poly_hash_merge(_t%d, %s), SP_BUILTIN_POLY_POLY_HASH); break;",
                 tr, tv, mb.p ? mb.p : "sp_box_nil()");
    /* Never leave the switch without a default: with every user arm
       dropped as incompatible, an armless switch fell through and the
       call answered the result temp's zero initializer, silently. */
    else if (!root_whole) buf_printf(b, " sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)); break;", name, tv);
    free(mb.p);
  }
  /* `x[a, b]` beside a user class's own two-argument `[]`: a String or
     Array receiver slices, a Proc or bound Method is called, as the
     dispatch-free form does (#5522). */
  else if (is_aref2) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_ND_AREF2, -1, TY_UNKNOWN, PC_SAME);
    Buf ab2; memset(&ab2, 0, sizeof ab2);
    for (int a = 0; a < 2; a++) {
      char tn[32]; snprintf(tn, sizeof tn, "_t%d", atmp[a]);
      if (a) buf_puts(&ab2, ", ");
      if (atmp_ty[a] == TY_POLY) buf_puts(&ab2, tn);
      else emit_poly_temp_boxed(c, T, a, tn, &ab2);
    }
    char gen[400];
    snprintf(gen, sizeof gen, "sp_poly_slice_or_call(_t%d, %s)", tv, ab2.p ? ab2.p : "sp_box_nil(), sp_box_nil()");
    emit_poly_aref_default(c, id, recv, name, T, kw, gen, b);
    free(ab2.p);
  }
  /* cover?: no builtin but a Range has the method; a receiver of another
     class raises, as in CRuby, where the switch left it at the result's
     initializer (false). A Range the pre-arms did not take answers false:
     the argument is of no class the Range covers. A boxed result starts at
     nil, so it is given the false. */
  else if (is_cover) {
    buf_printf(b, " default: if (!(_t%d.tag == SP_TAG_OBJ && (_t%d.cls_id == SP_BUILTIN_RANGE ||"
                  " _t%d.cls_id == SP_BUILTIN_FLOAT_RANGE || _t%d.cls_id == SP_BUILTIN_STR_RANGE)))"
                  " sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d));", tv, tv, tv, tv, name, tv);
    if (ret == TY_POLY) buf_printf(b, " else _t%d = sp_box_bool(0);", tr);
    buf_puts(b, " break;");
  }
  else if (is_aref || is_fetch) {
    if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_ND_AREF, -1, TY_UNKNOWN, PC_SAME);
    Buf kb; memset(&kb, 0, sizeof kb);
    { char keyt[64]; snprintf(keyt, sizeof keyt, "_t%d", atmp[0]);
      if (atmp_ty[0] == TY_POLY) buf_puts(&kb, keyt);
      else emit_poly_temp_boxed(c, T, 0, keyt, &kb); }
    Buf db; memset(&db, 0, sizeof db);
    if (is_fetch && argc == 2) {
      char dn[64]; snprintf(dn, sizeof dn, "_t%d", atmp[1]);
      if (atmp_ty[1] == TY_POLY) buf_puts(&db, dn);
      else emit_poly_temp_boxed(c, T, 1, dn, &db);
    }
    char gen[400];
    if (is_fetch)
      snprintf(gen, sizeof gen, "sp_poly_fetch(_t%d, %s, %d, %s)", tv,
               kb.p ? kb.p : "sp_box_nil()", argc == 2,
               db.p ? db.p : "sp_box_nil()");
    else
      snprintf(gen, sizeof gen, "sp_poly_index_poly(_t%d, %s)", tv, kb.p ? kb.p : "sp_box_nil()");
    emit_poly_aref_default(c, id, recv, name, T, kw, gen, b);
    free(kb.p); free(db.p);
  }
  view_unbind(kwmark);
}

/* The last `default:` a poly dispatch writes: the builtin surface's answer
   for a receiver no arm took, asked by re-entering the call (a trial), and
   for the zero-argument dispatch (done 0) the raise when it declines; done
   -1 is the dispatch with arguments, which leaves the switch as it is. */
void emit_poly_last_default(Compiler *c, int id, int recv, const char *name, int argc, const int *argv,
                            const int *atmp, const TyKind *atmp_ty, const unsigned char *atmp_h, TyKind ret, int tv, int tr, int done,
                            Buf *b) {
  if (done > 0) return;
  int kept = emit_poly_builtin_default(c, id, recv, name, argc, argv, atmp, atmp_ty, atmp_h, ret, tv, tr, 1, b);
  if (g_plan_check)
    pa_observe(PA_TRIAL, PA_KEY_TRIAL + (done < 0 ? PT_DEFAULT_N : PT_DEFAULT0), -1, TY_UNKNOWN, kept);
  /* (a vcall on a boxed self that no class's arm takes, where the owner gives the undefined raise on every self
     the default may run with: CRuby's NameError, naming self as it runs) */
  /* (so is one on the self a Proc's body runs with, which a rebinding gave it: no arm took that self) */
  int rself_vcall = recv >= 0 && nt_int(c->nt, id, "rself_vcall", 0);
  if (!kept && done == 0 && argc == 0 && nt_ref(c->nt, id, "block") < 0 && (rself_vcall || cplan_bare_default_nameerror(c, id)))
    buf_printf(b, " default: sp_raise_cls(\"NameError\", sp_stage_recv_msg(sp_sprintf(\"undefined local variable or method '%%s' "
                  "for %%s\", \"%s\", sp_nomethod_recv_desc(_t%d)), _t%d)); break;", name, tv, tv);
  else if (!kept && done == 0)
    buf_printf(b, " default: sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)); break;", c_lit_text(name), tv);
}

/* Does a call on a poly receiver re-enter as an Array call, its elements
   materialized (#2935, #4290)? 1 for the sort_by, comparator and grouping
   forms, 2 for the block forms that answer the receiver (each_slice,
   each_cons, the repeated pair), 0 for any other. */
int poly_redispatch_kind(Compiler *c, int id, const char *name, int argc) {
  const NodeTable *nt = c->nt;
  /* A callable forwarded to a name the enumerable driver serves
     (`xs.sort_by(&f)`) has no block body for the array emitters to splice:
     re-entered as an Array call, it found no emitter and raised
     NoMethodError naming Array. The driver takes it: this arm is the
     builtin container's, a class with an each of its own having its own arm,
     and a nil callable answers the blockless form there. A literal block the
     forward resolves to (a spliced caller's) is spliced. */
  int blk = nt_ref(nt, id, "block"), rfb = resolve_forwarded_block(c, blk);
  if (blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode && (rfb < 0 || nt_kind(nt, rfb) == NK_BlockArgumentNode) &&
      argc == 0 && poly_enum_op_for(name)) return 0;
  /* each_slice(n) and each_cons(n) with such a callable: the driver over the windows (emit_poly_window_proc) */
  if (blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode && (rfb < 0 || nt_kind(nt, rfb) == NK_BlockArgumentNode) &&
      argc == 1 && is_each_window(name)) return 0;
  enum {
    PRD_BLK_ANY  = 1 << 0, /* sort_by: block >= 0, any argc */
    PRD_BLK0     = 1 << 1, /* sort, min, max: block >= 0, argc == 0, !user */
    PRD_NOBLK1   = 1 << 2, /* each_cons..repeated_permutation: block < 0, argc == 1, !user */
    PRD_BLK1     = 1 << 3, /* zip, each_cons, each_slice, repeated_*: block >= 0, argc == 1, !user */
    PRD_RET_RECV = 1 << 4, /* block >= 0 returns receiver (kind 2) */
  };
  static const PolyNameArm k_redispatch[] = {
    {"sort_by", 0, NULL, PRD_BLK_ANY}, {"sort", 0, NULL, PRD_BLK0}, {"min", 0, NULL, PRD_BLK0},
    {"max", 0, NULL, PRD_BLK0}, {"zip", 0, NULL, PRD_BLK1},
    {"combination", 0, NULL, PRD_NOBLK1}, {"permutation", 0, NULL, PRD_NOBLK1},
    {"each_cons", 0, NULL, PRD_NOBLK1 | PRD_BLK1 | PRD_RET_RECV},
    {"each_slice", 0, NULL, PRD_NOBLK1 | PRD_BLK1 | PRD_RET_RECV},
    {"repeated_combination", 0, NULL, PRD_NOBLK1 | PRD_BLK1 | PRD_RET_RECV},
    {"repeated_permutation", 0, NULL, PRD_NOBLK1 | PRD_BLK1 | PRD_RET_RECV},
  };
  const PolyNameArm *ra = POLY_NAME_FIND(k_redispatch, name);
  if (!ra) return 0;
  uint8_t f = ra->flag;
  int need_no_user = (blk >= 0 && argc == 0 && (f & PRD_BLK0)) ||
                     (blk < 0 && argc == 1 && (f & PRD_NOBLK1)) ||
                     (blk >= 0 && argc == 1 && (f & PRD_BLK1));
  if (!(blk >= 0 && (f & PRD_BLK_ANY)) && !(need_no_user && !user_defines_or_reads(c, name)))
    return 0;
  return (blk >= 0 && (f & PRD_RET_RECV)) ? 2 : 1;
}

void codegen_poly_plan_caches_free(const Compiler *c) {
  if (!c) return;
  if (slp_c == c) {
    for (int i = 0; i < slp_cap; i++) { free(slp_key ? slp_key[i] : NULL); free(slp_val ? slp_val[i] : NULL); }
    free(slp_key); free(slp_val); slp_key = slp_val = NULL;
    slp_cap = slp_n = 0; slp_nclasses = -1; slp_c = NULL;
  }
  if (sp0_of.c == c) {
    for (int b = 0; b < SP0_BUCKETS; b++)
      for (struct sp0_entry *e = sp0_tab[b], *nx; e; e = nx) { nx = e->next; free(e->name); free(e); }
    memset(sp0_tab, 0, sizeof sp0_tab);
    memset(&sp0_of, 0, sizeof sp0_of);
  }
}
