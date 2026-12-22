/* codegen_call_hash.c -- the builtin-op emitters of the Hash receiver arms
   that are more than one C expression around the receiver and its
   operands: they branch on the receiver's variant or an operand's kind, or
   build a statement expression of their own. The rest are templates in
   builtin_ops.c. Each answers 1 when it emitted the call, 0 (having emitted
   nothing and taken no temp) to leave it to the arms after the lookup in
   emit_hash_call. */

#include "implicit_calls.h"
#include "codegen_internal.h"
#include "builtin_ops.h"
#include "codegen_call_arms.h"
#include "order_plan.h"
#include "repr.h"

/* ---- nil out of band: an emitter whose C result is an sp_oint / sp_ofloat
   leaves it bare when the node is one (node_is_oint: the dispatcher's
   consumer takes the oint) and otherwise reads it as the plain scalar through
   sp_oint_arg (TypeError for nil) -- the same wrap the dispatcher applies to an
   oint producer, applied here because this emitter decides the form. */

typedef struct {
  const char *m;
  int class_is_a;
  const char *tail;
} HashPatternArm;

static const HashPatternArm *find_hash_pattern_arm(const char *m) {
  static const HashPatternArm arms[] = {
    { "any?",  1, " > 0" },
    { "none?", 1, " == 0" },
    { "one?",  1, " == 1" },
    { "count", 0, "" },
  };
  if (!m) return NULL;
  for (size_t i = 0; i < sizeof arms / sizeof arms[0]; i++)
    if (sp_streq(arms[i].m, m)) return &arms[i];
  return NULL;
}

/* any?(pattern) / none? / one? / count with one argument and no block:
   compare each [key, value] pair by == (sp_poly_eq covers array-vs-array
   value equality, which is what a pair pattern is) */
int emit_op_hash_pattern(Compiler *c, const BopCtx *x, Buf *b) {
  const HashPatternArm *arm = find_hash_pattern_arm(x->name);
  int recv = x->recv;
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  int th = ++g_tmp, tv = ++g_tmp, tn = ++g_tmp, tc2 = ++g_tmp, ti = ++g_tmp, tp = ++g_tmp;
  buf_puts(b, "({ "); th = hold_operand(c, recv, TY_POLY, 1, th, 1, " ", b);
  emit_root_boxed_node(c, argv[0], tv, " ", b);
  buf_printf(b, "sp_int _t%d = sp_poly_length(_t%d); sp_int _t%d = 0;", tn, th, tc2);
  /* a CLASS pattern is a kind-of test, not equality: `h.any?(Array)`
     compared each pair to the class value and answered false (#3565).
     #count is the exception: it counts elements EQUAL to its argument
     (Enumerable#count uses ==, the predicates use ===), so a class
     argument counts the class itself, not its instances (#3817). */
  if (repr_of(c, argv[0]).as_ty == TY_CLASS && (!arm || arm->class_is_a))
    buf_printf(b, " for (sp_int _t%d = 0; _t%d < _t%d; _t%d++) {"
                  " sp_RbVal _t%d = sp_poly_each_elem(_t%d, _t%d);"
                  " if (sp_poly_is_a(_t%d, (sp_Class){(sp_int)_t%d.v.i, NULL})) _t%d++; }",
               ti, ti, tn, ti, tp, th, ti, tp, tv, tc2);
  else
    buf_printf(b, " for (sp_int _t%d = 0; _t%d < _t%d; _t%d++) {"
                  " sp_RbVal _t%d = sp_poly_each_elem(_t%d, _t%d);"
                  " if (sp_poly_rb_equal(_t%d, _t%d)) _t%d++; }",
               ti, ti, tn, ti, tp, th, ti, tp, tv, tc2);
  buf_printf(b, " _t%d%s; })", tc2, arm ? arm->tail : "");
  return 1;
}

/* all?(pattern) with no block: test each [key, value] pair with
   `pattern === pair`. An Array pattern (the common destructured-pair form)
   compares by ==, served by sp_poly_eq; a CLASS pattern is a kind-of test,
   and comparing the pair to the class value by equality answered false for
   every pair (#3565). any?/none?/one? with a pattern take
   emit_op_hash_pattern. */
int emit_op_hash_pattern_all(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  TyKind rt = x->rt;
  const char *hn = ty_hash_cname(rt);
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  int tp = ++g_tmp, tpat = ++g_tmp, tc = ++g_tmp, ti = ++g_tmp;
  buf_printf(b, "({ sp_PolyArray *_t%d = ", tp);
  emit_hash_pairs_expr(c, recv, rt, hn, b);
  buf_printf(b, "; SP_GC_ROOT(_t%d); sp_RbVal _t%d = ", tp, tpat); emit_boxed(c, argv[0], b);
  buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_int _t%d = 0;", tpat, tc);
  buf_printf(b, " for (sp_int _t%d = 0; _t%d < _t%d->len; _t%d++)", ti, ti, tp, ti);
  if (repr_as_ty(c, argv[0]) == TY_CLASS)
    buf_printf(b, " if (sp_poly_is_a(_t%d->data[_t%d], (sp_Class){(sp_int)_t%d.v.i, NULL})) _t%d++;", tp, ti, tpat, tc);
  else
    buf_printf(b, " if (sp_poly_rb_equal(_t%d->data[_t%d], _t%d)) _t%d++;", tp, ti, tpat, tc);
  buf_printf(b, " _t%d == _t%d->len; })", tc, tp);
  return 1;
}

/* Shared with the setter so a copied Proc is returned as given. */
const char *hash_proc_callback(TyKind rt) {
  if (rt == TY_SYM_POLY_HASH) return "sp_dyn_sym_hash_dproc";
  if (rt == TY_STR_POLY_HASH) return "sp_dyn_str_hash_dproc";
  return "sp_dyn_hash_dproc";
}

typedef enum {
  HVM_NONE = 0,
  HVM_DEFAULT,
  HVM_DEFAULT_SET,
  HVM_DEFAULT_PROC,
  HVM_VALUES_AT,
  HVM_AREF,
} HashValMethod;

typedef struct {
  const char *m;
  HashValMethod kind;
} HashValMethodRow;

static HashValMethod hash_val_method(const char *m) {
  static const HashValMethodRow rows[] = {
    { "default",       HVM_DEFAULT },
    { "default=",      HVM_DEFAULT_SET },
    { "default_proc",  HVM_DEFAULT_PROC },
    { "values_at",     HVM_VALUES_AT },
    { "[]",            HVM_AREF },
  };
  if (!m) return HVM_NONE;
  for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++)
    if (sp_streq(rows[i].m, m)) return rows[i].kind;
  return HVM_NONE;
}

/* Hash#default_proc: wrap the stored Hash.new{} dproc (a raw C fn +
   captures pointer) in a first-class Proc via a per-variant trampoline
   that adapts the sp_proc_call ABI (boxed side-channel args) back to the
   dproc signature. A hash without a dproc -- or a variant that cannot
   carry one -- yields NULL (nil). A Proc given to default_proc= is
   returned as it was given, so lambda? and equal? match it, and a hash of
   another variant that it is copied to calls it with its own box. */
int emit_op_hash_default_proc(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  TyKind rt = x->rt;
  if (rt == TY_STR_POLY_HASH) {
    /* String-keyed storage retains the Proc assigned by default_proc=.
       An explicit Proc call is free to pass a key of any Ruby class. */
    int temp = ++g_tmp;
    buf_printf(b, "({ sp_StrPolyHash *_t%d = ", temp);
    emit_expr(c, recv, b);
    buf_printf(b, "; (_t%d && _t%d->dproc) ? (sp_Proc *)_t%d->dproc_self : NULL; })",
               temp, temp, temp);
    return 1;
  }
  const char *hnn = ty_hash_cname(rt);
  int hdp_v = rt == TY_SYM_POLY_HASH ? 0 : rt == TY_POLY_POLY_HASH ? 1 : -1;
  if (hdp_v < 0) {
    buf_puts(b, "((void)(");
    emit_expr_for_effect(c, recv, b);
    buf_puts(b, "), (sp_Proc *)NULL)");
    return 1;
  }
  char key[64];
  snprintf(key, sizeof key, " _hdp_tramp_%s(", hnn);
  if (!g_pbuf.procs.p || !strstr(g_pbuf.procs.p, key)) {
    if (!g_cgp.needs_proc_poly_argslot) {
      g_cgp.needs_proc_poly_argslot = 1;
      buf_puts(&g_pbuf.proc_protos, "extern SP_TLS sp_RbVal _sp_proc_poly_args[SP_PROC_ARG_SLOTS];\n");
    }
    /* the key is the second argument; a call with fewer gives the general
       hash's proc a nil key, as CRuby's proc call does (`default_proc.call(7)`
       runs the block with a nil key), where the call answered nil without
       running it. A Symbol-keyed table has no nil key to give: its proc
       still waits for both. */
    const char *kexpr = hdp_v == 0 ? "(sp_sym)sp_poly_to_i(_sp_proc_poly_args[1])"
                                   : "(argc >= 2 ? _sp_proc_poly_args[1] : sp_box_nil())";
    const char *kcond = hdp_v == 0 ? " && argc >= 2" : "";
    buf_printf(&g_pbuf.procs,
      "static sp_int _hdp_tramp_%s(void *cap, sp_int argc, sp_int *args) {\n"
      "  sp_%sHash *src = (sp_%sHash *)cap; (void)args;\n"
      /* (the first argument stands in for the hash only where it is one of
         this table's own kind: a Hash of another variant, or any other
         object, read as this table crashed the block's writes. Otherwise
         the block gets a fresh empty table of the kind, so one call's
         writes are not the next one's) */
      "  sp_%sHash *h = (argc >= 1 && _sp_proc_poly_args[0].tag == SP_TAG_OBJ && _sp_proc_poly_args[0].cls_id == %s)"
      " ? (sp_%sHash *)_sp_proc_poly_args[0].v.p : sp_%sHash_new();\n"
      "  _sp_proc_poly_ret = (src && src->dproc%s)"
      " ? src->dproc(h, %s, src->dproc_self) : sp_box_nil();\n"
      "  return 0;\n}\n"
      /* the Proc keeps the default proc it was read with: a shell holding
         a copy, so a later default= or default_proc= on the hash does not
         change a Proc already returned */
      "static sp_Proc *_hdp_%s(sp_%sHash *h) {\n"
      "  if (!h || !h->dproc) return NULL;\n"
      "  if (h->dproc == %s) return (sp_Proc *)h->dproc_self;\n"
      "  SP_GC_ROOT(h);\n"
      "  sp_%sHash *snap = sp_%sHash_new(); SP_GC_ROOT(snap);\n"
      "  snap->dproc = h->dproc; snap->dproc_self = h->dproc_self;\n"
      "  return sp_proc_new_meta((void *)_hdp_tramp_%s, snap, sp_bm_cap_scan, 2, FALSE, 0, NULL, NULL);\n}\n",
      hnn, hnn, hnn, hnn, hash_box_cls(rt), hnn, hnn, kcond, kexpr, hnn, hnn, hash_proc_callback(rt), hnn, hnn, hnn);
  }
  buf_printf(b, "_hdp_%s(", hnn);
  emit_expr(c, recv, b);
  buf_puts(b, ")");
  return 1;
}

/* Hash#to_proc: a Proc mapping a key to the hash value, closing over the
   hash. Emit a per-variant lookup fn matching the sp_proc_call ABI. */
int emit_op_hash_to_proc(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  TyKind rt = x->rt;
  const char *hn = ty_hash_cname(rt);
  TyKind kt = ty_hash_key(rt), vt = ty_hash_val(rt);
  const char *pn = uid_new();
  /* The key is read from the proc's boxed side-channel, which every caller
     publishes, not from the sp_int slot: the proc can be called with a key
     of any class, and the slot's bits read as a `const char *` for a
     String-keyed Hash called with an Integer crashed. A key of a class the
     storage cannot hold (an Integer or a Symbol on a String-keyed Hash, a
     Float 1.0 on an Integer-keyed one, which is not eql? to 1) is a miss
     answering the Hash's default, as `h[key]` answers it. */
  const char *keyexpr = (kt == TY_SYMBOL) ? "(sp_sym)_k.v.i"
                      : (kt == TY_STRING) ? "sp_rbval_string_bytes(_k)"
                      : (kt == TY_INT) ? "_k.v.i"
                      : "_k";
  const char *foreign_key = (kt == TY_SYMBOL) ? "_k.tag != SP_TAG_SYM"
                          : (kt == TY_STRING) ? "!sp_rbval_is_string(_k)"
                          : (kt == TY_INT) ? "_k.tag != SP_TAG_INT" : NULL;
  g_cgp.needs_proc_poly_argslot = 1;
  buf_printf(&g_pbuf.proc_protos, "static sp_int _hashproc_%s(void *cap, sp_int argc, sp_int *args);\n", pn);
  buf_printf(&g_pbuf.procs, "static sp_int _hashproc_%s(void *cap, sp_int argc, sp_int *args) {\n", pn);
  /* the hash proc is a lambda: exactly one key, as CRuby's raises --
     the old `argc < 1 -> return 0` left the return slot holding the
     previous call's value */
  buf_printf(&g_pbuf.procs, "  if (argc != 1) sp_raise_cls(\"ArgumentError\","
             " sp_sprintf(\"wrong number of arguments (given %%lld, expected 1)\", (long long)argc));\n");
  buf_printf(&g_pbuf.procs, "  sp_%sHash *_h = (sp_%sHash *)cap; (void)args;\n", hn, hn);
  buf_puts(&g_pbuf.procs, "  sp_RbVal _k = _sp_proc_poly_args[0];\n");
  if (foreign_key) {
    buf_printf(&g_pbuf.procs, "  if (%s) { _sp_proc_poly_ret = sp_poly_hash_foreign_miss(", foreign_key);
    emit_boxed_text(c, rt, "_h", &g_pbuf.procs);
    buf_puts(&g_pbuf.procs, ", _k); return 0; }\n");
  }
  /* Universal return ABI: publish the boxed value into _sp_proc_poly_ret
     for every value type; the .call site reads the slot back. */
  buf_puts(&g_pbuf.procs, "  _sp_proc_poly_ret = ");
  { char _ge[256];
    /* an Integer-valued hash answers a miss as its default or nil (oget) */
    if (vt == TY_INT) buf_printf(&g_pbuf.procs, "sp_box_oint(sp_%sHash_oget(_h, %s))", hn, keyexpr);
    else {
      /* (a String value boxed as the Hash holds it, the handle's own box) */
      snprintf(_ge, sizeof _ge, "sp_%sHash_get%s(_h, %s)", hn, typed_elem_store_sfx(rt), keyexpr);
      emit_held_boxed_text(c, typed_elem_held(rt), _ge, &g_pbuf.procs);
    } }
  buf_puts(&g_pbuf.procs, ";\n  return 0;\n}\n");
  /* (the Hash is rooted while the Proc is allocated: a fresh one, `&{3 => 4}`, is nobody's root until the
     Proc holds it) */
  int th = ++g_tmp;
  buf_printf(b, "({ void *_t%d = (void *)(", th);
  emit_expr(c, recv, b);
  /* CRuby's Hash#to_proc is a lambda: lambda? answers true and a
     composed call enforces its 1-arity instead of reading a stale slot */
  buf_printf(b, "); SP_GC_ROOT(_t%d); sp_proc_new_meta((void *)_hashproc_%s, _t%d, sp_hashproc_cap_scan, 1, TRUE, 1, NULL, NULL); })",
             th, pn, th);
  return 1;
}

/* A typed Hash call x with one key whose receiver the nil fact says may be
   nil: CRuby evaluates the receiver, then the key, then raises
   NoMethodError for nil under the name as written. Opens `({ `, holds the
   receiver in _t<th>, which it answers, and the key, written by key_fn, in
   _t<*tk>, then tests the receiver; the caller writes the call on the two
   temps and closes with `; })`. -1 where the receiver is never nil (or is
   read as tested, or under a safe navigation): the call as it was. */
static const char *hash_written_name(Compiler *c, const BopCtx *x) {
  const char *w = x->id >= 0 ? nt_str(c->nt, x->id, "written_name") : NULL;   /* (member? read as include?) */
  return w ? w : x->name;
}
static int hash_nil_key_open(Compiler *c, const BopCtx *x, int key, int boxed_key, int *tk, Buf *b) {
  if (recv_never_nil(c, x->recv) || nt_safe_nav(c->nt, x->id) || view_nil_tested(c, x->recv)) return -1;
  buf_puts(b, "({ ");
  int th = hold_operand(c, x->recv, x->rt, 0, ++g_tmp, subtree_may_allocate(c, key), " ", b);
  *tk = ++g_tmp;
  buf_printf(b, "__auto_type _t%d = ", *tk);
  if (boxed_key) emit_boxed(c, key, b);
  else emit_hash_key_o(c, key, ty_hash_key(x->rt), b);
  buf_printf(b, "; if (SP_UNLIKELY(!_t%d)) sp_nil_recv(\"%s\"); ", th, hash_written_name(c, x));
  return th;
}

/* h[key]: the variant's getter, or the hash's default for a key of a kind
   the table cannot hold */
int emit_op_hash_aref(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  TyKind rt = x->rt;
  const char *hn = ty_hash_cname(rt);
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  /* A single-key dig normally shares the getter. A block pass still
     runs after the key, as it does for longer paths. */
  if (sp_streq(x->name, "dig") && nt_kind(c->nt, nt_ref(c->nt, x->id, "block")) == NK_BlockArgumentNode)
    return emit_op_hash_dig(c, x, b);
  Repr arg_ktr = repr_of(c, argv[0]);
  TyKind arg_kt = arg_ktr.as_ty;
  TyKind hash_kt = ty_hash_key(rt);
  /* key type mismatch: sym key on str-keyed hash (or vice versa) -- the key
     can never exist in the hash, so always return the hash's default
     value. A Symbol on a String-keyed hash was excepted here and
     coerced to its name; that was an older Hash.new{} model (#4531). */
  if (!ty_is_untyped(hash_kt) &&
      arg_ktr.kind != RK_BOXED && arg_kt != TY_UNKNOWN && arg_kt != hash_kt &&
      !(hash_kt == TY_STRING && ty_is_object(arg_kt) && comp_ary_is_str(c, ty_object_class(arg_kt))) &&
      !hash_bigint_key(c, argv[0], hash_kt) &&
      !hash_nil_key_stored(c, argv[0], hash_kt)) {
    TyKind vt = ty_hash_val(rt);
    /* A foreign key misses, but a Ruby default proc still gets the key. */
    if (vt == TY_POLY) return emit_op_hash_default(c, x, b);
    int t = ++g_tmp;
    /* (a String value is the default as the Hash holds it, the handle) */
    int rd = typed_elem_read_open(rt, x->id, b);
    buf_printf(b, "({ %s _t%d = ", c_type_name(rt), t); emit_expr(c, recv, b); buf_puts(b, "; ");
    buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[0], b); buf_puts(b, "); ");  /* the key still evaluates */
    if (!recv_never_nil(c, recv) && !nt_safe_nav(c->nt, x->id) && !view_nil_tested(c, recv))
      buf_printf(b, "if (SP_UNLIKELY(!_t%d)) sp_nil_recv(\"%s\"); ", t, x->name);
    if (vt == TY_INT) { oint_open(c, x->id, TY_INT, b); buf_printf(b, "({ %s _d%d = _t%d; (_d%d && !_d%d->default_nil) ? sp_oint_of(_d%d->default_v) : sp_oint_nil(); }); })", c_type_name(rt), t, t, t, t, t); oint_close(c, x->id, b); }
    /* absent means the hash's default, which is nil unless one was
       given -- not the empty string (#3790) */
    else if (vt == TY_STRING) buf_printf(b, "_t%d ? _t%d->default_v : (sp_String *)NULL; })", t, t);
    else buf_printf(b, "_t%d ? _t%d->default_v : sp_box_nil(); })", t, t);
    if (rd) buf_puts(b, ")");
    return 1;
  }
  int tk = -1, th = hash_nil_key_open(c, x, argv[0], rt == TY_POLY_POLY_HASH, &tk, b);
  if (rt == TY_POLY_POLY_HASH) {
    buf_printf(b, "sp_%sHash_get(", hn);
    if (th >= 0) buf_printf(b, "_t%d, _t%d)", th, tk);
    else { emit_expr(c, recv, b); buf_puts(b, ", "); emit_boxed(c, argv[0], b); buf_puts(b, ")"); }
  }
  else {
    /* an int-valued hash answers a miss as nil beside the value (oget);
       a string-valued one as NULL (get), the value as the Hash holds it
       (the handle, under the _e entries) */
    int oint = ty_hash_val(rt) == TY_INT;
    if (oint) oint_open(c, x->id, TY_INT, b);
    int rd = typed_elem_read_open(rt, x->id, b);
    buf_printf(b, "sp_%sHash_%s%s%s(", hn, oint ? "oget" : "get", hash_okey_sfx(c, argv[0], ty_hash_key(rt)), typed_elem_store_sfx(rt));
    if (th >= 0) buf_printf(b, "_t%d, _t%d)", th, tk);
    else { emit_expr(c, recv, b); buf_puts(b, ", "); emit_hash_key_o(c, argv[0], ty_hash_key(rt), b); buf_puts(b, ")"); }
    if (rd) buf_puts(b, ")");
    if (oint) oint_close(c, x->id, b);
  }
  if (th >= 0) buf_puts(b, "; })");
  return 1;
}

/* has_key? / key? / include? / member? */
int emit_op_hash_has_key(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  TyKind rt = x->rt;
  const char *hn = ty_hash_cname(rt);
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  TyKind hash_kt = ty_hash_key(rt);
  if (hash_key_misses(c, argv[0], hash_kt) && !hash_nil_key_stored(c, argv[0], hash_kt)) {
    /* a key of a class the table cannot hold: false, the receiver and
       the key still evaluated */
    buf_puts(b, "({ (void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "); (void)("); emit_expr_for_effect(c, argv[0], b);
    buf_puts(b, "); 0; })");
    return 1;
  }
  if (hash_bigint_key(c, argv[0], hash_kt)) {
    int tk = -1, th = hash_nil_key_open(c, x, argv[0], 0, &tk, b);
    buf_printf(b, "sp_%sHash_has_key_okey(", hn);
    if (th >= 0) buf_printf(b, "_t%d, _t%d); })", th, tk);
    else { emit_expr(c, recv, b); buf_puts(b, ", "); emit_hash_key_o(c, argv[0], hash_kt, b); buf_puts(b, ")"); }
    return 1;
  }
  /* (the plain key, held as emit_hash_key writes it, under the same test as hash_nil_key_open) */
  if (!recv_never_nil(c, recv) && !nt_safe_nav(c->nt, x->id) && !view_nil_tested(c, recv)) {
    buf_puts(b, "({ ");
    int th = hold_operand(c, recv, rt, 0, ++g_tmp, subtree_may_allocate(c, argv[0]), " ", b), tk = ++g_tmp;
    buf_printf(b, "__auto_type _t%d = ", tk); emit_hash_key(c, argv[0], hash_kt, b);
    buf_printf(b, "; if (SP_UNLIKELY(!_t%d)) sp_nil_recv(\"%s\"); sp_%sHash_has_key(_t%d, _t%d); })", th, hash_written_name(c, x), hn, th, tk);
    return 1;
  }
  buf_printf(b, "sp_%sHash_has_key(", hn);
  emit_expr(c, recv, b); buf_puts(b, ", "); emit_hash_key(c, argv[0], hash_kt, b); buf_puts(b, ")");
  return 1;
}

/* Hash#key(value): the first key mapping to value. A Symbol-keyed hash
   has a runtime helper; any other variant scans the boxed [key, value]
   pair list, answering the key or nil. */
int emit_op_hash_key(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  TyKind rt = x->rt;
  const char *hn = ty_hash_cname(rt);
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  /* (nil has no key: a receiver read from a variable is tested first, and the value still runs ahead of
     the NoMethodError, as CRuby evaluates it before the call) */
  NodeKind rk = nt_kind(c->nt, recv);
  int guard = (rk == NK_InstanceVariableReadNode || rk == NK_LocalVariableReadNode || rk == NK_GlobalVariableReadNode ||
               rk == NK_ClassVariableReadNode) &&
              !recv_never_nil(c, recv) && !nt_safe_nav(c->nt, x->id) && !view_nil_tested(c, recv);
  if (guard) {
    buf_puts(b, "({ if (SP_UNLIKELY(!("); emit_expr(c, recv, b); buf_puts(b, "))) { (void)(");
    emit_expr_for_effect(c, argv[0], b); buf_printf(b, "); sp_nil_recv(\"%s\"); } ", x->name);
  }
  if (rt == TY_SYM_POLY_HASH) {
    buf_puts(b, "sp_SymPolyHash_key(");
    emit_expr(c, recv, b); buf_puts(b, ", ");
    emit_boxed(c, argv[0], b);
    buf_puts(b, guard ? "); })" : ")");
    return 1;
  }
  int tp = ++g_tmp, tv = ++g_tmp, tr = ++g_tmp, ti = ++g_tmp;
  /* (the pairs and the value stay rooted: a program's == the scan calls may
     allocate) */
  buf_printf(b, "({ sp_PolyArray *_t%d = ", tp);
  emit_hash_pairs_expr(c, recv, rt, hn, b);
  buf_printf(b, "; SP_GC_ROOT(_t%d); sp_RbVal _t%d = ", tp, tv); emit_boxed(c, argv[0], b);
  buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_RbVal _t%d = sp_box_nil();", tv, tr);
  buf_printf(b, " for (sp_int _t%d = 0; _t%d < _t%d->len; _t%d++) {", ti, ti, tp, ti);
  buf_printf(b, " sp_PolyArray *_pr = (sp_PolyArray *)_t%d->data[_t%d].v.p;", tp, ti);
  buf_printf(b, " if (sp_poly_rb_equal(_pr->data[1], _t%d)) { _t%d = _pr->data[0]; break; } }", tv, tr);
  buf_printf(b, " _t%d; })", tr);
  if (guard) buf_puts(b, "; })");
  return 1;
}

/* Hash#default and #default(key) */
int emit_op_hash_default(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  TyKind rt = x->rt;
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  int t = ++g_tmp;
  buf_printf(b, "({ %s _t%d = ", c_type_name(rt), t); emit_expr(c, recv, b);
  if (rt == TY_SYM_POLY_HASH || rt == TY_STR_POLY_HASH || rt == TY_POLY_POLY_HASH) {
    /* default(key): a hash built with a block calls its default_proc with
       (self, key); default() (or a hash with no proc) returns default_v
       (#2464). Only the poly-value variants carry a dproc. */
    /* A key the typed table cannot hold goes to its foreign-key miss path. */
    TyKind dkt = argc == 1 ? repr_as_ty(c, argv[0]) : TY_UNKNOWN;
    int dkey_ok = rt == TY_POLY_POLY_HASH ||
                  (rt == TY_SYM_POLY_HASH && dkt == TY_SYMBOL) ||
                  (rt == TY_STR_POLY_HASH && (ty_is_string(dkt)));
    if (argc == 1) buf_printf(b, "; SP_GC_ROOT(_t%d)", t);
    if (argc == 1 && dkey_ok) {
      int k = ++g_tmp;
      const char *key_type = rt == TY_POLY_POLY_HASH ? "sp_RbVal"
                           : rt == TY_SYM_POLY_HASH ? "sp_sym" : "const char *";
      buf_printf(b, "; %s _t%d = ", key_type, k);
      if (rt == TY_POLY_POLY_HASH) emit_boxed(c, argv[0], b);
      else emit_expr(c, argv[0], b);
      buf_printf(b, "; (_t%d && _t%d->dproc) ? _t%d->dproc(_t%d, _t%d,"
                    " _t%d->dproc_self) : (_t%d ? _t%d->default_v : sp_box_nil()); })",
                 t, t, t, t, k, t, t, t);
    }
    else if (argc == 1) {
      int k = ++g_tmp;
      buf_printf(b, "; sp_RbVal _t%d = ", k); emit_boxed(c, argv[0], b);
      buf_printf(b, "; sp_poly_hash_foreign_miss(sp_box_nullable_obj(_t%d, %s), _t%d); })",
                 t, hash_box_cls(rt), k);
    }
    else {
      buf_printf(b, "; _t%d ? _t%d->default_v : sp_box_nil(); })", t, t);
    }
  }
  else if (rt == TY_STR_INT_HASH || rt == TY_INT_INT_HASH) {
    buf_printf(b, "; (_t%d && !_t%d->default_nil) ? sp_box_int(_t%d->default_v) : sp_box_nil(); })", t, t, t);
  }
  else if (rt == TY_STR_STR_HASH || rt == TY_INT_STR_HASH) {
    buf_printf(b, "; (_t%d && _t%d->default_v) ? %s_t%d->default_v) : sp_box_nil(); })", t, t, "SP_SEBOX(", t);
  }
  else {
    buf_printf(b, "; (void)_t%d; sp_box_nil(); })", t);
  }
  return 1;
}

/* Hash#keys. A Symbol-keyed hash's runtime returns the sym ids as an
   IntArray, boxed here into a poly (Symbol) array. */
int emit_op_hash_keys(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  TyKind rt = x->rt;
  const char *hn = ty_hash_cname(rt);
  if (rt == TY_SYM_POLY_HASH) {
    /* runtime returns sym ids as an IntArray; box into a poly (sym) array */
    int ki = ++g_tmp, kp = ++g_tmp, ii = ++g_tmp;
    buf_printf(b, "({ sp_IntArray *_t%d = sp_SymPolyHash_keys(", ki); emit_expr(c, recv, b);
    buf_printf(b, "); SP_GC_ROOT(_t%d); sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);", ki, kp, kp);
    buf_printf(b, " for (sp_int _t%d = 0; _t%d < sp_IntArray_length(_t%d); _t%d++)"
                  " sp_PolyArray_push(_t%d, sp_box_sym((sp_sym)sp_IntArray_get(_t%d, _t%d)));",
               ii, ii, ki, ii, kp, ki, ii);
    buf_printf(b, " _t%d; })", kp);
    return 1;
  }
  buf_printf(b, "sp_%sHash_keys(", hn); emit_expr(c, recv, b); buf_puts(b, ")");
  return 1;
}

/* fetch(key) with no default and no block raises KeyError on a miss */
int emit_op_hash_fetch(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  TyKind rt = x->rt;
  const char *hn = ty_hash_cname(rt);
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  TyKind vt = ty_hash_val(rt);
  /* a hash whose values may be nil (DESIGN.md D3b-ii) answers the hit with
     its nil, as an oint */
  int vo = oint_kind(vt) && repr_opt_producer(c, x->id);
  /* (a String value is read as the Hash holds it, the handle: its miss
     arm is the handle's NULL, so the conditional keeps the handle's type) */
  const char *miss_v = vo ? "sp_oint_nil()" : vt == TY_POLY ? "sp_box_nil()" :
                       typed_elem_is_handle(rt) ? "(sp_String *)NULL" : default_value_from_compiler(c, vt);
  int th = ++g_tmp, tk = ++g_tmp;
  char keytmp[32], htmp[32];
  snprintf(keytmp, sizeof keytmp, "_t%d", tk);
  snprintf(htmp, sizeof htmp, "_t%d", th);
  int rd = typed_elem_read_open(rt, x->id, b);
  buf_printf(b, "({ %s _t%d = ", c_type_name(rt), th); emit_expr(c, recv, b);
  buf_printf(b, "; SP_GC_ROOT(_t%d)", th);   /* rooted across the key, as the array arms are */
  if (hash_key_misses(c, argv[0], ty_hash_key(rt)) && !hash_nil_key_stored(c, argv[0], ty_hash_key(rt))) {
    /* a key of a kind the table cannot hold: the KeyError names the
       key itself, so box it once rather than look it up */
    buf_printf(b, "; sp_RbVal _t%d = ", tk); emit_boxed(c, argv[0], b);
    buf_puts(b, "; sp_exc_stage_recv(");
    emit_boxed_text(c, rt, htmp, b);
    buf_puts(b, "); "); emit_key_not_found_open(c, x->id, b);
    buf_printf(b, "_t%d); %s; })", tk, miss_v);
    if (rd) buf_puts(b, ")");
    return 1;
  }
  /* a boxed key on a typed table: the KeyError names the key as it was,
     not its conversion to the table's key kind (a Rational or a Symbol
     looked up in a String-keyed table read as nil) */
  TyKind kt = ty_hash_key(rt);
  int tb = -1;
  if (repr_of(c, argv[0]).kind == RK_BOXED && kt != TY_POLY && (kt == TY_STRING || kt == TY_SYMBOL)) {
    tb = ++g_tmp;
    buf_printf(b, "; sp_RbVal _t%d = ", tb); emit_boxed(c, argv[0], b);
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); %s _t%d = ({ sp_RbVal _hk = _t%d; ", tb, c_bytes_type_name(kt), tk, tb);
    if (kt == TY_STRING) buf_puts(b, "sp_rbval_string_bytes(_hk); })");
    else buf_puts(b, "_hk.tag == SP_TAG_SYM ? (sp_sym)_hk.v.i : (sp_sym)-1; })");
  }
  /* ...and on an Integer-keyed table, a key that may be nil or another
     class goes through the _okey ops (hash_okey_form), where it misses as
     CRuby's lookup does: converted, a nil key raised TypeError where
     CRuby's KeyError names it */
  else if (hash_okey_form(c, argv[0], kt) && (repr_of(c, argv[0]).kind == RK_BOXED || hash_bigint_key(c, argv[0], kt))) {
    tb = ++g_tmp;
    buf_printf(b, "; sp_RbVal _t%d = ", tb); emit_boxed(c, argv[0], b);
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_oint _t%d = ", tb, tk);
    char tbn[32]; snprintf(tbn, sizeof tbn, "_t%d", tb);
    emit_opw_okey_read(tbn, b);
  }
  else {
    buf_printf(b, "; %s _t%d = ", hash_key_ctype(c, argv[0], kt), tk); emit_hash_key_o(c, argv[0], kt, b);
  }
  const char *ks = hash_okey_sfx(c, argv[0], kt);
  /* one probe: try_get answers FALSE on a miss, where has_key + get probed
     twice (and hashed a String key twice) */
  int tv = ++g_tmp;
  const char *tryop = vo ? "try_vget" : "try_get";
  const char *trysfx = vt == TY_STRING ? (ks[0] ? "_okey_e" : typed_elem_store_sfx(rt)) : ks;
  const char *outty = vo ? "sp_oint" : vt == TY_INT ? "sp_int" : vt == TY_POLY ? "sp_RbVal" : "sp_String *";
  buf_printf(b, "; %s _t%d = %s; sp_%sHash_%s%s(_t%d, _t%d, &_t%d) ? _t%d : (",
             outty, tv, miss_v, hn, tryop, trysfx, th, tk, tv, tv);
  buf_puts(b, "sp_exc_stage_recv(");
  emit_boxed_text(c, rt, htmp, b);
  buf_puts(b, "), "); emit_key_not_found_open(c, x->id, b);
  if (tb >= 0) buf_printf(b, "_t%d", tb);
  else if (ks[0]) buf_printf(b, "%s(_t%d)", oint_box(kt), tk);
  else emit_boxed_text(c, kt, keytmp, b);
  buf_printf(b, "), %s); })", miss_v);
  if (rd) buf_puts(b, ")");
  return 1;
}

/* Hash#to_s: the inspect text, or "" for a receiver that may be nil */
int emit_op_hash_to_s(Compiler *c, const BopCtx *x, Buf *b) {
  char fn[64]; snprintf(fn, sizeof fn, "sp_%sHash_inspect", ty_hash_cname(x->rt));
  /* (a call asked for as a String handle, as the argument of a method that takes one: the text goes in as its bytes) */
  int hdl = x->id >= 0 && native_handle_wanted(c, x->id);
  if (hdl) buf_puts(b, "sp_strface_h_bytes(");
  emit_null_guarded_call(c, x->recv, x->rt, fn, "sp_str_empty", b);
  if (hdl) buf_puts(b, ")");
  return 1;
}

/* The receiver of typed Hash call x: through sp_nil_recv_named, which
   raises NoMethodError under the call's name as written, where the nil fact
   says it may be nil (#9347); as it is where it is never nil, where it is
   read as tested (inside the call's nil arm, or a container face's arm),
   or where the call is a safe navigation. */
static void emit_hash_recv_named(Compiler *c, const BopCtx *x, Buf *b) {
  int named = !recv_never_nil(c, x->recv) && !nt_safe_nav(c->nt, x->id) &&
              !view_nil_tested(c, x->recv);
  if (named) buf_puts(b, "sp_nil_recv_named(");
  if (x->rtext) buf_puts(b, x->rtext);
  else emit_expr(c, x->recv, b);
  if (named) buf_printf(b, ", \"%s\")", x->name);
}

/* Can a value of typed Hash kind rt (receiver recv), one not of boxed
   values, be nil? A String value is held as its handle, whose NULL is nil
   (elem_held), and an Integer value carries its nil where analyze marked
   the Hash as able to hold one (hash_vals_nullable, DESIGN.md D3b-ii). */
static int hash_typed_val_may_nil(Compiler *c, int recv, TyKind rt) {
  return typed_elem_is_handle(rt) || hash_int_vals_nil(c, recv, rt);
}
/* Read the stored nil bit or handle, without consulting the Hash default. */
static void emit_hash_compact_present(Compiler *c, int recv, TyKind rt, int th, int tk, Buf *b) {
  const char *hn = ty_hash_cname(rt);
  if (ty_hash_val(rt) == TY_POLY)
    buf_printf(b, "!sp_poly_nil_p(sp_%sHash_get(_t%d, _t%d))", hn, th, tk);
  else if (hash_int_vals_nil(c, recv, rt))
    buf_printf(b, "!sp_%sHash_vget(_t%d, _t%d).nil", hn, th, tk);
  else buf_printf(b, "sp_%sHash_get%s(_t%d, _t%d)", hn, typed_elem_store_sfx(rt), th, tk);
}

static void emit_hash_compact_pair(Compiler *c, int recv, TyKind rt, int th, int tf, int ti, Buf *b) {
  int tk = ++g_tmp;
  buf_printf(b, " %s _t%d = _t%d->order[_t%d]; if (", c_bytes_type_name(ty_hash_key(rt)), tk, th, ti);
  emit_hash_compact_present(c, recv, rt, th, tk, b);
  buf_puts(b, ") "); emit_hash_entry_copy(rt, hash_int_vals_nil(c, recv, rt), tf, th, tk, b); buf_puts(b, " }");
}
/* compact!: drop nil-valued pairs in place; self when changed, nil when a
   no-op. A typed Hash whose values cannot be nil is the no-op, after the
   frozen check CRuby's compact! makes. */
int emit_op_hash_compact_bang(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  TyKind rt = x->rt;
  const char *hnc = ty_hash_cname(rt);
  if (!hnc) return 0;
  if (rt == TY_POLY_POLY_HASH) {
    buf_puts(b, "sp_PolyPolyHash_compact_bang(");
    emit_hash_recv_named(c, x, b);
    buf_puts(b, ")");
    return 1;
  }
  int th = ++g_tmp;
  buf_printf(b, "({ sp_%sHash *_t%d = ", hnc, th); emit_hash_recv_named(c, x, b);
  buf_printf(b, "; SP_GC_ROOT(_t%d); if (_t%d && sp_gc_is_frozen(_t%d)) sp_raise_frozen_hash_at(_t%d, %s);",
             th, th, th, th, hash_box_cls(rt));
  if (ty_hash_val(rt) != TY_POLY && !hash_typed_val_may_nil(c, recv, rt)) { buf_puts(b, " sp_box_nil(); })"); return 1; }
  /* Replacing the whole table would insert keys while an iterator may be
     suspended. Walk backward so deleting an entry preserves the next index. */
  int before = ++g_tmp, ti = ++g_tmp, tk = ++g_tmp;
  buf_printf(b, " sp_int _t%d = SP_HLEN(_t%d); for (sp_int _t%d = _t%d; _t%d > 0; _t%d--) {",
             before, th, ti, before, ti, ti);
  buf_printf(b, " %s _t%d = _t%d->order[_t%d-1]; if (!(", c_bytes_type_name(ty_hash_key(rt)), tk, th, ti);
  emit_hash_compact_present(c, recv, rt, th, tk, b);
  buf_printf(b, ")) sp_%sHash_delete(_t%d, _t%d); } _t%d == _t%d->len ? sp_box_nil() : sp_box_obj(_t%d, %s); })",
             hnc, th, tk, before, th, th, hash_box_cls(rt));
  return 1;
}

/* rehash. A key changed since it was stored is under the hash it was
   stored with; the general hash keeps each key's hash, so rehash asks
   every key again. A typed table holds Integer, Symbol or String keys,
   which CRuby's rehash leaves where they are, so there is nothing to
   rebuild: it answers the receiver, and a frozen one raises, as CRuby's
   does. */
int emit_op_hash_rehash(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  TyKind rt = x->rt;
  if (rt == TY_POLY_POLY_HASH) {
    buf_puts(b, "sp_PolyPolyHash_rehash("); emit_expr(c, recv, b); buf_puts(b, ")");
    return 1;
  }
  int t = ++g_tmp;
  buf_printf(b, "({ %s _t%d = ", c_type_name(rt), t); emit_expr(c, recv, b);
  buf_printf(b, "; if (sp_gc_is_frozen(_t%d)) sp_raise_frozen_hash_at(_t%d, %s); sp_hash_iter_check_change(_t%d, \"rehash during iteration\"); _t%d; })", t, t, hash_box_cls(rt), t, t);
  return 1;
}

/* A type that is never a Hash and has no #to_hash: replace raises TypeError for it (sp_poly_hash_replace) */
static int ty_is_scalar_replace_arg(TyKind t) {
  return t == TY_INT || t == TY_FLOAT || t == TY_BOOL || t == TY_NIL || t == TY_SYMBOL || ty_is_string(t) || ty_is_array(t);
}

/* replace(other). An argument of the receiver's own variant is copied in
   place. Replace with a DIFFERENT hash variant: the receiver slot has
   widened to the universal PolyPoly hash (see infer), so it takes the boxed
   other's entries (sp_poly_hash_replace) -- never the raw-pointer mispatch
   that used to hang inspect (#2374). Either way the other's default value
   and default proc come with its entries, as in CRuby
   (`Hash.new(1).replace(b: 2).default` is nil); they stayed the receiver's.
   A lowered bang transform keeps the receiver's defaults instead.
   Any other argument is left to the arms after the lookup. */
int emit_op_hash_replace(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  TyKind rt = x->rt;
  const char *hn = ty_hash_cname(rt);
  const char *transform = nt_str(c->nt, x->id, "bang_splice");
  int keep_default = transform != NULL;
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  int keys = keep_default && sp_streq(transform, "transform_keys");
  const char *op = keep_default ? "sp_poly_hash_transform_splice" : "sp_poly_hash_replace";
  /* an empty `{}` has no variant of its own: it is read as the receiver's */
  Buf eb; memset(&eb, 0, sizeof eb);
  /* an object answering #to_hash converts through it, at the call's turn
     (after the frozen check): the Hash it answers is the source */
  TyKind cvk = TY_UNKNOWN;
  int dyn = 0;
  Buf cv; memset(&cv, 0, sizeof cv);
  { TyKind a0 = repr_as_ty(c, argv[0]); int cdef = -1;
    if (ty_is_object(a0) && !comp_ary_is_hash(c, ty_object_class(a0)) &&
        (cvk = obj_container_conv(c, argv[0], a0, "to_hash", &cdef)) != TY_UNKNOWN)
      emit_obj_container_conv(c, argv[0], cdef, "to_hash", &cv);
    /* a #to_hash whose answer is boxed converts at run time, as a boxed source does */
    else if (ty_is_object(a0) && !comp_ary_is_hash(c, ty_object_class(a0))) {
      int hmi = cplan_implied_target(c, ic_operand_host(c, argv[0]), argv[0], ty_object_class(a0), "to_hash", 0, NULL);
      dyn = hmi >= 0 && c->scopes[hmi].nrequired == 0 && c->scopes[hmi].rest_idx < 0; } }
  int same = cvk != TY_UNKNOWN ? cvk == rt : repr_hash_is(repr_of(c, argv[0]), ty_hash_key(rt), ty_hash_val(rt));
  int empty = !same && cvk == TY_UNKNOWN && emit_empty_literal_as(c, argv[0], rt, &eb);
  if (same || empty) {
    int trp = ++g_tmp, to = ++g_tmp;
    buf_printf(b, "({ %s _t%d = ", c_type_name(rt), trp); emit_expr(c, recv, b);
    buf_printf(b, "; if (sp_gc_is_frozen(_t%d)) sp_raise_frozen_hash_at(_t%d, %s);", trp, trp, hash_box_cls(rt));   /* (#3001) */
    buf_printf(b, " SP_GC_ROOT(_t%d); %s _t%d = ", trp, c_type_name(rt), to);
    if (empty) buf_puts(b, eb.p); else if (cvk != TY_UNKNOWN) buf_puts(b, cv.p ? cv.p : "NULL"); else emit_expr(c, argv[0], b);
    free(eb.p); free(cv.p);
    buf_printf(b, "; SP_GC_ROOT(_t%d);", to);
    if (keep_default) {
      buf_printf(b, " if (sp_hash_iter_active(_t%d))"
                    " sp_poly_hash_transform_splice(sp_box_obj(_t%d, %s), sp_box_obj(_t%d, %s), %d); else ",
                 trp, trp, hash_box_cls(rt), to, hash_box_cls(rt), keys);
    }
    else buf_printf(b, " sp_hash_iter_check_replace(_t%d, _t%d);", trp, to);
    buf_printf(b, " sp_%sHash_replace(_t%d, _t%d);", hn, trp, to);
    if (!keep_default) {
      buf_printf(b, " if (_t%d && _t%d) { sp_gc_wb((void *)_t%d); _t%d->default_v = _t%d->default_v;",
                 trp, to, trp, trp, to);
      /* an Integer-valued hash's nil default is its flag beside the value */
      if (rt == TY_STR_INT_HASH || rt == TY_INT_INT_HASH)
        buf_printf(b, " _t%d->default_nil = _t%d->default_nil;", trp, to);
      if (rt == TY_SYM_POLY_HASH || rt == TY_STR_POLY_HASH || rt == TY_POLY_POLY_HASH)   /* the dproc variants */
        buf_printf(b, " _t%d->dproc = _t%d->dproc; _t%d->dproc_self = _t%d->dproc_self;", trp, to, trp, to);
      buf_puts(b, " }");
    }
    buf_printf(b, " _t%d; })", trp);
    return 1;
  }
  /* any Hash, or a boxed value, which sp_poly_hash_replace checks is one */
  TyKind ot = repr_as_ty(c, argv[0]);
  if (rt == TY_POLY_POLY_HASH && (cvk != TY_UNKNOWN || dyn || ty_is_hash(ot) || ot == TY_POLY)) {
    int th = ++g_tmp;
    buf_puts(b, "({ "); emit_root_ptr_node(c, "sp_PolyPolyHash", recv, th, " ", b);
    /* (frozen is checked before the argument's to_hash runs, as CRuby's replace modifies-checks first) */
    if (!keep_default) buf_printf(b, "if (sp_gc_is_frozen(_t%d)) sp_raise_frozen_hash_at(_t%d, SP_BUILTIN_POLY_POLY_HASH); ", th, th);
    buf_printf(b, "(void)%s(sp_box_obj(_t%d, SP_BUILTIN_POLY_POLY_HASH), ", op, th);
    if (cvk != TY_UNKNOWN) emit_boxed_text(c, cvk, cv.p ? cv.p : "NULL", b);
    else if (dyn) { buf_puts(b, "sp_kw_splat_conv("); emit_boxed(c, argv[0], b); buf_puts(b, ", 0)"); }
    else emit_boxed(c, argv[0], b);
    buf_printf(b, ", %d); _t%d; })", keys, th);
    free(cv.p);
    return 1;
  }
  /* a boxed argument into a receiver of another variant (`h.replace(x)`
     with x a Hash.new(1) held boxed): the run time checks it is a Hash and
     writes its entries, default and default proc back into the receiver,
     the call's answer (not where the call is typed another variant) */
  if (ty_is_hash(rt) && cvk == TY_UNKNOWN && !dyn && ((ot == TY_POLY && repr_of(c, argv[0]).kind == RK_BOXED) ||
                                                      ty_is_scalar_replace_arg(ot)) &&
      repr_as_ty(c, x->id) == rt) {
    int th = ++g_tmp;
    buf_printf(b, "({ %s _t%d = ", c_type_name(rt), th); emit_expr(c, recv, b);
    buf_printf(b, "; SP_GC_ROOT(_t%d); (void)%s(sp_box_obj(_t%d, %s), ", th, op, th, hash_box_cls(rt));
    emit_boxed(c, argv[0], b);
    buf_printf(b, ", %d); _t%d; })", keys, th);
    free(cv.p);
    return 1;
  }
  /* a receiver that is no slot (a literal, a call's answer) with a Hash of
     another variant, or a value of another kind: the slot that would have
     widened does not exist, so the run time writes the other's entries,
     default and default proc into the receiver as it is, and refuses a
     value that is no Hash, where the call was staged NoMethodError. The
     answer is of the kind the analyzer gave the call: the receiver where
     it kept its variant, otherwise the general hash read from the
     receiver as it now stands. A literal receiver is nothing else holds:
     it is read as the general hash first, so keys of any kind fit it. */
  if (ty_is_hash(rt) && !keep_default) {
    TyKind res = repr_as_ty(c, x->id);
    int lit = res == TY_POLY_POLY_HASH && nt_kind(c->nt, recv) == NK_HashNode;
    int th = ++g_tmp;
    if (lit) {
      buf_printf(b, "({ sp_PolyPolyHash *_t%d = sp_poly_as_pp_hash(sp_box_obj(", th); emit_expr(c, recv, b);
      buf_printf(b, ", %s), \"replace\"); SP_GC_ROOT(_t%d); sp_RbVal _r%d = sp_poly_hash_replace(sp_box_obj(_t%d, SP_BUILTIN_POLY_POLY_HASH), ", hash_box_cls(rt), th, th, th);
    } else {
      buf_printf(b, "({ %s _t%d = ", c_type_name(rt), th); emit_expr(c, recv, b);
      /* (frozen is checked before the argument's to_hash runs, as the same-variant arm does) */
      buf_printf(b, "; SP_GC_ROOT(_t%d); if (sp_gc_is_frozen(_t%d)) sp_raise_frozen_hash_at(_t%d, %s);"
                    " sp_RbVal _r%d = sp_poly_hash_replace(sp_box_obj(_t%d, %s), ", th, th, th, hash_box_cls(rt), th, th, hash_box_cls(rt));
    }
    if (cvk != TY_UNKNOWN) emit_boxed_text(c, cvk, cv.p ? cv.p : "NULL", b);
    else if (dyn) { buf_puts(b, "sp_kw_splat_conv("); emit_boxed(c, argv[0], b); buf_puts(b, ", 0)"); }
    else emit_boxed(c, argv[0], b);
    buf_printf(b, ", 0); SP_GC_ROOT_RBVAL(_r%d); ", th);
    if (lit || res == rt) buf_printf(b, "_t%d; })", th);
    else if (res == TY_POLY_POLY_HASH) buf_printf(b, "sp_poly_as_pp_hash(_r%d, \"replace\"); })", th);
    else buf_printf(b, "_r%d; })", th);
    free(cv.p);
    return 1;
  }
  free(cv.p);
  return 0;
}

/* default=(value) */
int emit_op_hash_set_default(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  TyKind rt = x->rt;
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  /* The value is evaluated once, before a frozen receiver refuses it,
     as a setter's argument is, and the same value is the result. A
     nil-typed value (a nil literal, or a call that returns nil as void)
     is evaluated for its effects and stored as nil. */
  TyKind at = repr_as_ty(c, argv[0]);
  int str_default = ty_is_string(at);
  int is_nil = ty_is_nil_or_void(at);
  int held = !is_nil && (ty_is_object(at) || c_type_name(at));
  /* an Integer or a Float that may be nil (sp_oint, sp_ofloat) is held with
     its nil, for a hash that keeps a nil default: unwrapped, a nil raised */
  int ohold = held && (ty_is_int_or_float(at)) && repr_opt_producer(c, argv[0]) &&
              (rt == TY_SYM_POLY_HASH || rt == TY_STR_POLY_HASH || rt == TY_POLY_POLY_HASH ||
               (at == TY_INT && (rt == TY_STR_INT_HASH || rt == TY_INT_INT_HASH)));
  int t = ++g_tmp, tv = ++g_tmp;
  char av[32];
  snprintf(av, sizeof av, is_nil ? "0" : "_t%d", tv);
  buf_printf(b, "({ %s _t%d = ", c_type_name(rt), t); emit_expr(c, recv, b);
  buf_printf(b, "; SP_GC_ROOT(_t%d);", t);
  if (str_default) {
    buf_printf(b, " sp_String *_t%d = ", tv); emit_strbuf_handle_of(c, argv[0], b);
    buf_printf(b, "; SP_GC_ROOT(_t%d);", tv);
  }
  else if (ohold) {
    buf_printf(b, " %s _t%d = ", at == TY_FLOAT ? "sp_ofloat" : "sp_oint", tv);
    emit_oint_expr(c, argv[0], at, b);
    buf_puts(b, ";");
  }
  else if (held) {
    buf_puts(b, " "); emit_ctype(c, at, b); buf_printf(b, " _t%d = ", tv); emit_expr(c, argv[0], b); buf_puts(b, ";");
    if (needs_root(at)) { buf_puts(b, " "); emit_gc_root_tmp(c, at, tv, b); }
  }
  else if (is_nil) { buf_puts(b, " (void)("); emit_expr_for_effect(c, argv[0], b); buf_puts(b, ");"); }
  buf_printf(b, " if (_t%d && sp_gc_is_frozen(_t%d)) sp_raise_frozen_hash_at(_t%d, %s);",
             t, t, t, hash_box_cls(rt));
  /* A default that is an object is a reference the hash's scan marks, stored
     into a hash that can be old: the store takes the barrier, recorded after
     it, since the value's own expression can allocate and would clear a
     record made before it. A nil or an Integer default stores no reference. */
  if (rt == TY_SYM_POLY_HASH || rt == TY_STR_POLY_HASH || rt == TY_POLY_POLY_HASH) {
    /* the default replaces a default proc, as CRuby's does */
    buf_printf(b, " if (_t%d) { _t%d->dproc = NULL; _t%d->dproc_self = NULL; }", t, t, t);
    buf_printf(b, is_nil ? " if (_t%d) _t%d->default_v = " : " if (_t%d) { _t%d->default_v = ", t, t);
    if (is_nil) buf_puts(b, "sp_box_nil()");
    else if (ohold) buf_printf(b, "%s(%s)", at == TY_FLOAT ? "sp_box_ofloat" : "sp_box_oint", av);
    else if (str_default) buf_printf(b, "sp_box_nullable_obj(%s, SP_BUILTIN_STRBUF)", av);
    else if (held) emit_boxed_text(c, at, av, b); else emit_boxed(c, argv[0], b);
    if (is_nil) buf_puts(b, ";");
    else buf_printf(b, "; sp_gc_wb((void *)_t%d); }", t);
  }
  /* The typed variants keep the default in the values' slot: a value that
     does not fit goes through the store coercion an element store takes
     (a boxed one unboxed, another class refused), where it was assigned as
     it was -- a Float truncated, a Symbol read as its id. The inference
     takes the default as value evidence (infer_write_container_usage), so
     a Hash it can widen has boxed values by now. A boxed default (one a
     parameter's Hash, which the inference does not widen, is given) is
     unboxed as a boxed element store's value is (emit_hash_store_val):
     nil and the values' class are kept, another class raises. */
  else if (rt == TY_STR_INT_HASH || rt == TY_INT_INT_HASH) {
    /* a nil default is the hash's default_nil flag, not a value */
    if (is_nil) buf_printf(b, " if (_t%d) { _t%d->default_nil = 1; _t%d->default_v = 0; }", t, t, t);
    /* (a nilable Integer: its nil is the flag) */
    else if (ohold)
      buf_printf(b, " if (_t%d) { _t%d->default_nil = %s.nil; _t%d->default_v = %s.nil ? 0 : %s.v; }",
                 t, t, av, t, av, av);
    /* a boxed default that is nil is the flag too (the comment above: nil
       is kept); any other is unboxed as before */
    else if (held && at == TY_POLY)
      buf_printf(b, " if (_t%d) { _t%d->default_nil = %s.tag == SP_TAG_NIL; _t%d->default_v = _t%d->default_nil ? 0 : sp_poly_hval_i(%s); }",
                 t, t, av, t, t, av);
    else {
      buf_printf(b, " if (_t%d) { _t%d->default_nil = 0; _t%d->default_v = ", t, t, t);
      if (held && at == TY_POLY) buf_printf(b, "sp_poly_hval_i(%s)", av);
      else if (str_default) emit_text_conversion(c, argv[0], repr_rendered(c, TY_STRING, 1), repr_rendered(c, TY_INT, 0), CO_HOLD, av, "a Hash default", b);
      else if (held) emit_coerce_text(c, argv[0], at, TY_INT, CO_HOLD, av, "a Hash default", b);
      else emit_coerce(c, argv[0], TY_INT, CO_HOLD, "a Hash default", b);
      buf_puts(b, "; }");
    }
  }
  else if (rt == TY_STR_STR_HASH || rt == TY_INT_STR_HASH) {
    buf_printf(b, is_nil ? " if (_t%d) _t%d->default_v = " : " if (_t%d) { _t%d->default_v = ", t, t);
    /* (one representation: the values' slot holds the element, the handle) */
    if (is_nil) buf_puts(b, "NULL");
    else if (str_default) buf_puts(b, av);
    else if (held && at == TY_POLY) buf_printf(b, "sp_poly_hval_e(%s)", av);
    else if (held) { buf_puts(b, "sp_strface_h_bytes("); emit_coerce_text(c, argv[0], at, TY_STRING, CO_HOLD, av, "a Hash default", b); buf_puts(b, ")"); }
    else { buf_puts(b, "sp_strface_h_bytes("); emit_coerce(c, argv[0], TY_STRING, CO_HOLD, "a Hash default", b); buf_puts(b, ")"); }
    if (is_nil) buf_puts(b, ";");
    else buf_printf(b, "; sp_gc_wb((void *)_t%d); }", t);
  }
  buf_puts(b, " ");
  if (str_default && repr_as_ty(c, x->id) == TY_STRING) buf_printf(b, "sp_strbuf_read(%s)", av);
  /* (the setter's value: the argument as the call's own slot holds it) */
  else if (ohold && !repr_opt_producer(c, x->id)) buf_printf(b, "%s(%s)", at == TY_FLOAT ? "sp_ofloat_arg" : "sp_oint_arg", av);
  else if (held || is_nil) buf_puts(b, av); else emit_expr(c, argv[0], b);
  buf_puts(b, "; })"); return 1;
}

/* Hash#shift: remove and return the first-inserted [key, value] pair, or
   nil when empty. */
int emit_op_hash_shift(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  TyKind rt = x->rt;
  const char *hn = ty_hash_cname(rt);
  TyKind kt = ty_hash_key(rt), vt = ty_hash_val(rt);
  int th = ++g_tmp, tp = ++g_tmp, tr = ++g_tmp, tk = ++g_tmp;
  buf_printf(b, "({ sp_%sHash *_t%d = ", hn, th); emit_expr(c, recv, b);
  buf_printf(b, "; SP_GC_ROOT(_t%d); sp_RbVal _t%d = sp_box_nil();", th, tr);
  buf_printf(b, " if (_t%d && sp_gc_is_frozen(_t%d)) sp_raise_frozen_hash_at(_t%d, %s);", th, th, th, hash_box_cls(rt));
  buf_printf(b, " if (_t%d && _t%d->len > 0) {", th, th);
  /* bind the first key (raw), used for both the pair and the delete */
  if (rt == TY_POLY_POLY_HASH)
    buf_printf(b, " sp_RbVal _t%d = _t%d->keys[_t%d->order[SP_HHEAD(_t%d)]];", tk, th, th, th);
  else if (kt == TY_SYMBOL)
    buf_printf(b, " sp_sym _t%d = _t%d->order[SP_HHEAD(_t%d)];", tk, th, th);
  else if (kt == TY_STRING)
    buf_printf(b, " const char *_t%d = _t%d->order[SP_HHEAD(_t%d)];", tk, th, th);
  else
    buf_printf(b, " sp_int _t%d = _t%d->order[SP_HHEAD(_t%d)];", tk, th, th);
  buf_puts(b, " "); emit_root_new(b, "sp_PolyArray", tp, "");
  if (rt == TY_POLY_POLY_HASH) buf_printf(b, " sp_PolyArray_push(_t%d, _t%d);", tp, tk);
  else if (kt == TY_SYMBOL) buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_sym(_t%d));", tp, tk);
  else if (kt == TY_STRING) buf_printf(b, " sp_PolyArray_push(_t%d, SP_SEBOX(sp_String_key_handle(_t%d)));", tp, tk);
  else buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_int(_t%d));", tp, tk);
  if (rt == TY_POLY_POLY_HASH) buf_printf(b, " sp_PolyArray_push(_t%d, _t%d->vals[_t%d->order[SP_HHEAD(_t%d)]]);", tp, th, th, th);
  else if (vt == TY_POLY) buf_printf(b, " sp_PolyArray_push(_t%d, sp_%sHash_get(_t%d, _t%d));", tp, hn, th, tk);
  else if (vt == TY_INT && hash_vals_nullable(c, recv)) buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_oint(sp_%sHash_vget(_t%d, _t%d)));", tp, hn, th, tk);
  else if (vt == TY_INT) buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_int(sp_%sHash_get(_t%d, _t%d)));", tp, hn, th, tk);
  else {
    char gx[160]; snprintf(gx, sizeof gx, "sp_%sHash_get%s(_t%d, _t%d)", hn, typed_elem_store_sfx(rt), th, tk);
    buf_printf(b, " sp_PolyArray_push(_t%d, ", tp); emit_held_boxed_text(c, typed_elem_held(rt), gx, b); buf_puts(b, ");");
  }
  buf_printf(b, " _t%d = sp_box_poly_array(_t%d);", tr, tp);
  buf_printf(b, " sp_%sHash_delete(_t%d, _t%d); }", hn, th, tk);
  buf_printf(b, " _t%d; })", tr);
  return 1;
}

/* Keep the original boxed key for a miss block. An Integer table's
   optional lookup key alone cannot distinguish nil from another class. */
int emit_hash_lookup_key_temp(Compiler *c, int key, TyKind kt, int tk, Buf *b) {
  if (hash_okey_form(c, key, kt) && repr_of(c, key).kind == RK_BOXED) {
    int tb = ++g_tmp;
    buf_printf(b, "sp_RbVal _t%d = ", tb); emit_boxed(c, key, b);
    buf_printf(b, "; sp_oint _t%d = sp_poly_okey(_t%d)", tk, tb);
    return tb;
  }
  buf_printf(b, "%s _t%d = ", hash_key_ctype(c, key, kt), tk);
  emit_hash_key_o(c, key, kt, b);
  return -1;
}

/* Both delete forms evaluate the key before testing for a frozen
   receiver. Keep its hoisted statements after the receiver too. */
int emit_hash_delete_operands(Compiler *c, int recv, int key, TyKind rt, int tk, int *boxed, Buf *b) {
  buf_puts(b, "({ ");
  int th = hold_operand(c, recv, rt, 0, ++g_tmp, subtree_may_allocate(c, key), " ", b);
  Buf value = {0}, *saved = g_pre;
  g_pre = b;
  int tb = emit_hash_lookup_key_temp(c, key, ty_hash_key(rt), tk, &value);
  g_pre = saved;
  if (boxed) *boxed = tb;
  buf_drain_to(&value, b);
  /* (nil has no delete: NoMethodError once the key has run, ahead of the frozen test) */
  if (!recv_never_nil(c, recv)) buf_printf(b, "; if (SP_UNLIKELY(!_t%d)) sp_nil_recv(\"delete\")", th);
  buf_printf(b, "; if (sp_gc_is_frozen(_t%d)) sp_raise_frozen_hash_at(_t%d, %s)", th, th, hash_box_cls(rt));
  return th;
}

/* delete(key): the deleted value (or nil on a miss), then the key is
   removed. The block form, whose value stands in for a missing key, has a
   row of its own, left to the arm after the lookup. */
int emit_op_hash_delete(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int recv = x->recv;
  TyKind rt = x->rt;
  const char *hn = ty_hash_cname(rt);
  int argc;
  const int *argv = call_args(nt, x->id, &argc);
  TyKind vt = ty_hash_val(rt);
  int tk = ++g_tmp, tv = ++g_tmp;
  const char *ks = hash_okey_sfx(c, argv[0], ty_hash_key(rt));
  int th = emit_hash_delete_operands(c, recv, argv[0], rt, tk, NULL, b);
  if (rt == TY_STR_POLY_HASH) {
    buf_printf(b, "; sp_StrPolyHash_delete_value(_t%d, _t%d); })", th, tk);
    return 1;
  }
  /* one probe: the delete entries answer the deleted value with its nil
     (delete_o's sp_oint, delete_value's box, delete_e's NULL handle), where
     has_key + get + delete probed three times. A miss answers nil: an
     Integer value's nil is out of band, not a deleted value of zero
     (#4531), and a value the hash holds as nil is nil too. */
  if (vt == TY_INT)
    buf_printf(b, "; sp_oint _t%d = sp_%sHash_delete_o%s(_t%d, _t%d);", tv, hn, ks, th, tk);
  else if (vt == TY_POLY)
    buf_printf(b, "; sp_RbVal _t%d = sp_%sHash_delete_value(_t%d, _t%d);", tv, hn, th, tk);
  else
    buf_printf(b, "; sp_String *_t%d = sp_%sHash_delete%s_e(_t%d, _t%d);", tv, hn, ks, th, tk);
  if (vt == TY_INT) { oint_open(c, x->id, TY_INT, b); buf_printf(b, "_t%d", tv); oint_close(c, x->id, b); buf_puts(b, "; })"); }
  else {
    int rd = typed_elem_read_open(rt, x->id, b);
    buf_printf(b, "_t%d%s; })", tv, rd ? ")" : "");
  }
  return 1;
}

/* Hash#invert: the String- and Integer-keyed variants have runtime
   helpers; any other builds a PolyPolyHash by swapping each entry's key
   and value */
int emit_op_hash_invert(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  TyKind rt = x->rt;
  const char *hn = ty_hash_cname(rt);
  if (rt == TY_STR_STR_HASH) {
    buf_printf(b, "sp_StrStrHash_invert("); emit_expr(c, recv, b); buf_puts(b, ")");
  }
  else if (rt == TY_STR_INT_HASH) {
    buf_printf(b, "sp_StrIntHash_invert_poly("); emit_expr(c, recv, b); buf_puts(b, ")");
  }
  else if (rt == TY_INT_STR_HASH) {
    buf_printf(b, "sp_IntStrHash_invert("); emit_expr(c, recv, b); buf_puts(b, ")");
  }
  else {
    /* generic: build PolyPolyHash by swapping key/value of each entry */
    int th = ++g_tmp, tr = ++g_tmp, ti = ++g_tmp;
    buf_printf(b, "({ sp_%sHash *_t%d = ", hn, th); emit_expr(c, recv, b);
    buf_printf(b, "; SP_GC_ROOT(_t%d); sp_PolyPolyHash *_t%d = sp_PolyPolyHash_new(); SP_GC_ROOT(_t%d);", th, tr, tr);
    buf_printf(b, " for (sp_int _t%d = 0; _t%d < SP_HLEN(_t%d); _t%d++) {", ti, ti, th, ti);
    /* key and value access depend on the hash variant */
    TyKind kt = ty_hash_key(rt), vt = ty_hash_val(rt);
    /* emit key as sp_RbVal */
    if (kt == TY_SYMBOL)
      buf_printf(b, " sp_RbVal _k%d = sp_box_sym(_t%d->order[_t%d]);", ti, th, ti);
    else if (kt == TY_STRING)
      buf_printf(b, " sp_RbVal _k%d = SP_SEBOX(sp_String_key_handle(_t%d->order[_t%d])); SP_GC_ROOT_RBVAL(_k%d);", ti, th, ti, ti);
    else if (kt == TY_INT)
      buf_printf(b, " sp_RbVal _k%d = sp_box_int(_t%d->order[_t%d]);", ti, th, ti);
    else
      buf_printf(b, " sp_RbVal _k%d = _t%d->keys[_t%d->order[_t%d]];", ti, th, th, ti);
    /* emit value as sp_RbVal (a PolyPoly receiver reads vals[] directly:
       its _get takes an sp_RbVal key, not the raw order index) (#2407) */
    if (rt == TY_POLY_POLY_HASH)
      buf_printf(b, " sp_RbVal _v%d = _t%d->vals[_t%d->order[_t%d]];", ti, th, th, ti);
    else if (vt == TY_POLY)
      buf_printf(b, " sp_RbVal _v%d = sp_%sHash_get(_t%d, _t%d->order[_t%d]);", ti, hn, th, th, ti);
    else if (vt == TY_INT && hash_vals_nullable(c, recv))   /* a nil value becomes a nil key (D3b-ii) */
      buf_printf(b, " sp_RbVal _v%d = sp_box_oint(sp_%sHash_vget(_t%d, _t%d->order[_t%d]));", ti, hn, th, th, ti);
    else if (vt == TY_INT) {
      buf_printf(b, " sp_RbVal _v%d = sp_box_int(sp_%sHash_get(_t%d, _t%d->order[_t%d]));", ti, hn, th, th, ti);
    }
    else {
      char gx[160]; snprintf(gx, sizeof gx, "sp_%sHash_get%s(_t%d, _t%d->order[_t%d])", hn, typed_elem_store_sfx(rt), th, th, ti);
      buf_printf(b, " sp_RbVal _v%d = ", ti); emit_held_boxed_text(c, typed_elem_held(rt), gx, b); buf_puts(b, ";");
    }
    buf_printf(b, " sp_PolyPolyHash_set(_t%d, _v%d, _k%d); }", tr, ti, ti);
    buf_printf(b, " _t%d; })", tr);
  }
  return 1;
}

/* Hash#flatten and #flatten(depth) */
int emit_op_hash_flatten(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  TyKind rt = x->rt;
  const char *hn = ty_hash_cname(rt);
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  if (argc == 1) {
    /* Hash#flatten(d) == to_a.flatten(d): d == 1 is the plain interleave
       (argc == 0 below), d >= 2 also expands array values, d == 0 keeps
       the pairs, negative flattens completely -- all served by the
       depth-limited array flatten over the pair list */
    buf_puts(b, "sp_PolyArray_flatten_depth(");
    emit_hash_pairs_expr(c, recv, rt, hn, b);
    buf_puts(b, ", ");
    emit_int_expr(c, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }
  /* interleave keys and values into a flat PolyArray */
  int th = ++g_tmp, tr = ++g_tmp, ti = ++g_tmp;
  TyKind vt = ty_hash_val(rt);
  buf_printf(b, "({ sp_%sHash *_t%d = ", hn, th); emit_expr(c, recv, b);
  buf_printf(b, "; SP_GC_ROOT(_t%d); sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);", th, tr, tr);
  buf_printf(b, " for (sp_int _t%d = 0; _t%d < SP_HLEN(_t%d); _t%d++) {", ti, ti, th, ti);
  emit_push_hash_key(c, rt, tr, th, ti, b);
  /* a PolyPoly table's order lists slots, not keys: the value is read at
     the slot, as emit_hash_pairs_expr reads it (a slot index handed to
     sp_PolyPolyHash_get as the key did not build) */
  if (rt == TY_POLY_POLY_HASH)
    buf_printf(b, " sp_PolyArray_push(_t%d, _t%d->vals[_t%d->order[_t%d]]);", tr, th, th, ti);
  else if (vt == TY_POLY)
    buf_printf(b, " sp_PolyArray_push(_t%d, sp_%sHash_get(_t%d, _t%d->order[_t%d]));", tr, hn, th, th, ti);
  else if (vt == TY_INT && hash_vals_nullable(c, recv))
    buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_oint(sp_%sHash_vget(_t%d, _t%d->order[_t%d])));", tr, hn, th, th, ti);
  else if (vt == TY_INT)
    buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_int(sp_%sHash_get(_t%d, _t%d->order[_t%d])));", tr, hn, th, th, ti);
  else {
    char gx[160]; snprintf(gx, sizeof gx, "sp_%sHash_get%s(_t%d, _t%d->order[_t%d])", hn, typed_elem_store_sfx(rt), th, th, ti);
    buf_printf(b, " sp_PolyArray_push(_t%d, ", tr); emit_held_boxed_text(c, typed_elem_held(rt), gx, b); buf_puts(b, ");");
  }
  buf_printf(b, " } _t%d; })", tr);
  return 1;
}

/* Hash#length, size, count and empty?: the length of a Hash that can be nil
   raises under the name as written, where the shared length function could
   only say length (and only the Integer Hash's said it: the other kinds'
   dereferenced the NULL) (#9347). A
   receiver the nil fact says is never nil keeps the plain read. */
int emit_op_hash_nil_recv(Compiler *c, const BopCtx *x, Buf *b) {
  const char *hn = ty_hash_cname(x->rt);
  if (!hn) return 0;
  int empty = sp_streq(x->name, "empty?");
  /* a length where the call's slot holds its nil is lifted, as the template did */
  int lift = !empty && repr_opt_producer(c, x->id);
  if (lift) buf_printf(b, "%s(", oint_of(TY_INT));
  if (empty) buf_puts(b, "(");
  buf_printf(b, "sp_%sHash_length(", hn);
  emit_hash_recv_named(c, x, b);
  buf_puts(b, ")");
  if (empty) buf_puts(b, " == 0)");
  if (lift) buf_puts(b, ")");
  return 1;
}

/* A value search retains its receiver across the needle's evaluation.
   The nil check follows that evaluation and reports the name used by
   the call (#9347). */
int emit_hash_has_value(Compiler *c, int recv, int arg, TyKind rt, const char *hn, int poly,
                        const char *name, Buf *b) {
  int guard = !recv_never_nil(c, recv);
  int string_values = !poly && typed_elem_is_handle(rt);
  int root = operand_may_allocate(c, arg);
  if (guard || (string_values && (root || order_runs_code(c, recv) || order_runs_code(c, arg)))) {
    Buf rx = expr_buf(c, recv);
    char ct[48]; snprintf(ct, sizeof ct, "sp_%sHash *", hn);
    int t = nil_recv_open(c, recv, rx.p ? rx.p : "", ct, NULL, root, b);
    free(rx.p);
    Repr needle = repr_of(c, arg);
    int nil_needle = string_values && (ty_is_nil_or_void(needle.ty) ||
                                       ty_is_nil_or_void(needle.as_ty));
    Buf pre = {0}, value = {0};
    emit_split_pre(c, arg, nil_needle ? emit_expr_for_effect : poly ? emit_boxed : string_values ? emit_strbuf_handle_of : emit_expr,
                   &pre, &value);
    if (pre.p) buf_puts(b, pre.p);
    int ta = ++g_tmp;
    if (nil_needle)
      buf_printf(b, "sp_String *_t%d = ((void)(%s), (sp_String *)NULL); ",
                 ta, value.p && value.p[0] ? value.p : "0");
    else {
      const char *type = poly ? "sp_RbVal" : string_values ? "sp_String *" : c_type_name(ty_hash_val(rt));
      buf_printf(b, "%s _t%d = %s; ", type, ta, value.p ? value.p : poly ? "sp_box_nil()" : "0");
    }
    free(pre.p); free(value.p);
    if (guard) nil_recv_check(name, t, b);
    buf_puts(b, " "); emit_hash_entry(b, rt, "has_value"); buf_printf(b, "(_t%d, _t%d); })", t, ta);
    return 1;
  }
  emit_hash_entry(b, rt, "has_value"); buf_puts(b, "(");
  emit_expr(c, recv, b); buf_puts(b, ", ");
  if (poly) emit_boxed(c, arg, b);
  else if (typed_elem_is_handle(rt)) emit_strbuf_handle_of(c, arg, b);
  else emit_expr(c, arg, b);
  buf_puts(b, ")");
  return 1;
}

/* to_a / entries: the [key, value] pairs. The pairs loop reads the table's
   length, so a receiver that can be nil (NULL) is answered ahead of it:
   nil.to_a is [], and nil has no entries (#9347). */
int emit_op_hash_to_a(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  TyKind rt = x->rt;
  const char *hn = ty_hash_cname(rt);
  if (recv_never_nil(c, recv)) {
    emit_hash_pairs_expr(c, recv, rt, hn, b);
    return 1;
  }
  int th = ++g_tmp;
  buf_printf(b, "({ sp_%sHash *_t%d = ", hn, th); emit_expr(c, recv, b);
  buf_printf(b, "; _t%d == NULL ? ", th);
  if (sp_streq(x->name, "entries")) buf_puts(b, "(sp_nil_recv(\"entries\"), (sp_PolyArray *)NULL)");
  else buf_puts(b, "sp_PolyArray_new()");
  buf_puts(b, " : ");
  int slot = view_bind_temp(recv, th);
  emit_hash_pairs_expr(c, recv, rt, hn, b);
  view_unbind(slot);
  buf_puts(b, "; })");
  return 1;
}

/* sort with no block */
int emit_op_hash_sort(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  TyKind rt = x->rt;
  const char *hn = ty_hash_cname(rt);
  /* sort entries by Array#<=> over each [key, value] pair */
  buf_puts(b, "sp_PolyArray_sort_pairs(");
  emit_hash_pairs_expr(c, recv, rt, hn, b);
  buf_puts(b, ")");
  return 1;
}

/* Enumerable first/take/drop over the [key, value] pair list. `first`
   with no argument yields the first pair (nil when empty); the argument
   forms and take/drop return a poly array slice. */
int emit_op_hash_first(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  TyKind rt = x->rt;
  const char *hn = ty_hash_cname(rt);
  int tp = ++g_tmp;
  buf_printf(b, "({ sp_PolyArray *_t%d = ", tp);
  emit_hash_pairs_head_expr(c, recv, rt, hn, "1", b);
  buf_printf(b, "; _t%d->len > 0 ? _t%d->data[0] : sp_box_nil(); })", tp, tp);
  return 1;
}

/* first(n) / take(n) */
int emit_op_hash_take(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  TyKind rt = x->rt;
  const char *hn = ty_hash_cname(rt);
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  int tn = ++g_tmp;
  buf_printf(b, "({ sp_int _t%d = ", tn); emit_int_expr(c, argv[0], b);
  /* (an Enumerable's first(n) and take(n) make their Array of n before the walk, enum_first, enum_take) */
  buf_printf(b, "; if (_t%d < 0) sp_raise_cls(\"ArgumentError\", \"attempt to take negative size\");"
                " if (_t%d > SP_ARY_MAX_SIZE) sp_ary_size_too_big(); ", tn, tn);
  char lim[24]; snprintf(lim, sizeof lim, "_t%d", tn);
  emit_hash_pairs_head_expr(c, recv, rt, hn, lim, b);
  buf_puts(b, "; })");
  return 1;
}

/* drop(n) */
int emit_op_hash_drop(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  TyKind rt = x->rt;
  const char *hn = ty_hash_cname(rt);
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  int tp = ++g_tmp, tn = ++g_tmp;
  buf_printf(b, "({ sp_PolyArray *_t%d = ", tp);
  emit_hash_pairs_expr(c, recv, rt, hn, b);
  /* the fresh pairs array is rooted across the count, as the array
     take/drop arm roots its receiver */
  buf_printf(b, "; SP_GC_ROOT(_t%d); sp_int _t%d = ", tp, tn); emit_int_expr(c, argv[0], b);
  buf_printf(b, "; if (_t%d < 0) sp_raise_cls(\"ArgumentError\", \"attempt to drop negative size\"); sp_PolyArray_slice(_t%d, _t%d, _t%d->len - _t%d); })", tn, tp, tn, tp, tn);
  return 1;
}

/* assoc / rassoc */
int emit_op_hash_assoc(Compiler *c, const BopCtx *x, Buf *b) {
  const char *name = x->name;
  int recv = x->recv;
  TyKind rt = x->rt;
  const char *hn = ty_hash_cname(rt);
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  /* find first pair where key==arg (assoc) or value==arg (rassoc); returns [k,v] or nil.
     BOPE_HASH_ASSOC only dispatches "assoc" and "rassoc". */
  int is_rassoc = name && name[0] == 'r';
  int env = nt_int(c->nt, x->id, "env_snapshot", 0);
  TyKind kt = ty_hash_key(rt), vt = ty_hash_val(rt);
  int th = ++g_tmp, tr = ++g_tmp, ti = ++g_tmp, ta = ++g_tmp;
  /* PolyPolyHash's order[] holds SLOT INDEXES; keys/vals index directly.
     The other variants store the KEY in order[] and read values through
     sp_<hn>Hash_get(key). Build the value-read expression accordingly. */
  char vget[96];
  /* a value that may be nil is read and boxed with its nil (D3b-ii) */
  int avn = vt == TY_INT && hash_vals_nullable(c, recv);
  const char *ibox = avn ? "sp_box_oint" : "sp_box_int";
  if (rt == TY_POLY_POLY_HASH)
    snprintf(vget, sizeof vget, "_t%d->vals[_t%d->order[_t%d]]", th, th, ti);
  else
    snprintf(vget, sizeof vget, "sp_%sHash_%s%s(_t%d, _t%d->order[_t%d])", hn, avn ? "vget" : "get", typed_elem_store_sfx(rt), th, th, ti);
  /* (a String value is boxed as the Hash holds it, the handle's own box) */
  buf_printf(b, "({ sp_%sHash *_t%d = ", hn, th); emit_expr(c, recv, b); buf_puts(b, ";");
  buf_printf(b, " SP_GC_ROOT(_t%d);", th);
  /* store argument */
  /* ENV.assoc returns the original key in its pair. Keep the key's
     handle so a later mutation remains visible. */
  int one_k = env && !is_rassoc && repr_as_ty(c, argv[0]) == TY_STRING;
  int tk = one_k ? ++g_tmp : 0;
  if (one_k) {
    buf_printf(b, " sp_String *_t%d = ", tk); emit_strbuf_handle_of(c, argv[0], b);
    buf_printf(b, "; SP_GC_ROOT(_t%d); const char *_t%d = sp_env_chk(sp_strbuf_read(_t%d), 0);", tk, ta, tk);
  }
  else {
    /* assoc compares each key with the argument by ==, as CRuby's does
       (`{1.0 => :v}.assoc(1)` is [1.0, :v], where the lookup by eql? would
       miss): the argument boxed, whatever its class; rassoc: the value's */
    buf_printf(b, " sp_RbVal _t%d = ", ta); emit_boxed(c, argv[0], b); buf_puts(b, ";");
  }
  if (!one_k) buf_printf(b, " SP_GC_ROOT_RBVAL(_t%d);", ta);
  else buf_printf(b, " SP_GC_ROOT_STR(_t%d);", ta);
  buf_printf(b, " sp_PolyArray *_t%d = NULL;", tr);
  int mark = 0, trk = 0;
  if (is_rassoc) {
    trk = ++g_tmp;
    buf_puts(b, "\n");
    mark = emit_hash_walk_begin(rt, th, ti, b, 0);
  }
  else buf_printf(b, " for (sp_int _t%d = 0; _t%d < SP_HLEN(_t%d); _t%d++) {", ti, ti, th, ti);
  if (!is_rassoc && one_k) {
    /* ENV.assoc: the name's bytes */
    buf_printf(b, " if (sp_str_eq(_t%d->order[_t%d], _t%d)) {", th, ti, ta);
  }
  else if (!is_rassoc) {
    /* assoc: the key boxed, == the argument (a key's == can run user code) */
    if (rt == TY_POLY_POLY_HASH)
      buf_printf(b, " if (sp_poly_rb_equal(_t%d->keys[_t%d->order[_t%d]], _t%d)) {", th, th, ti, ta);
    else {
      trk = ++g_tmp;
      buf_printf(b, " __auto_type _t%d = %s;", trk, hash_order_key(rt, th, ti));
      emit_operand_root(c, kt, 0, trk, b);
      char key[24]; snprintf(key, sizeof key, "_t%d", trk);
      buf_puts(b, " if (sp_poly_rb_equal(");
      emit_hash_key_boxed(c, kt, key, b);
      buf_printf(b, ", _t%d)) {", ta);
    }
  }
  else {
    /* The value comparison can delete this entry. Keep the yielded pair. */
    buf_printf(b, " __auto_type _t%d = %s;", trk, hash_order_key(rt, th, ti));
    emit_operand_root(c, kt, 0, trk, b);
    buf_printf(b, " sp_RbVal _rv%d = ", ti);
    if (vt == TY_POLY) buf_printf(b, "%s;", vget);
    else if (vt == TY_INT) buf_printf(b, "%s(%s);", ibox, vget);
    else { emit_held_boxed_text(c, typed_elem_held(rt), vget, b); buf_puts(b, ";"); }
    buf_printf(b, " SP_GC_ROOT_RBVAL(_rv%d); if (sp_poly_rb_equal(_rv%d, _t%d)) {", ti, ti, ta);
  }
  /* build pair */
  buf_printf(b, " _t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);", tr, tr);
  if (one_k)
    buf_printf(b, " sp_PolyArray_push(_t%d, sp_strface_box_h(_t%d));", tr, tk);
  else if (env) {
    buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_str_new(", tr);
    if (is_rassoc) buf_printf(b, "sp_str_dup_external(_t%d)", trk);
    else buf_printf(b, "sp_str_dup_external(_t%d->order[_t%d])", th, ti);
    buf_puts(b, "));");
  }
  else if (is_rassoc) {
    char key[24]; snprintf(key, sizeof key, "_t%d", trk);
    buf_printf(b, " sp_PolyArray_push(_t%d, ", tr);
    emit_hash_key_boxed(c, kt, key, b);
    buf_puts(b, ");");
  }
  else emit_push_hash_key(c, rt, tr, th, ti, b);
  if (env && is_rassoc)
    buf_printf(b, " sp_PolyArray_push(_t%d, _t%d);", tr, ta);
  else if (is_rassoc)
    buf_printf(b, " sp_PolyArray_push(_t%d, _rv%d);", tr, ti);
  else if (vt == TY_POLY)
    buf_printf(b, " sp_PolyArray_push(_t%d, %s);", tr, vget);
  else if (vt == TY_INT)
    buf_printf(b, " sp_PolyArray_push(_t%d, %s(%s));", tr, ibox, vget);
  else {
    buf_printf(b, " sp_PolyArray_push(_t%d, ", tr); emit_held_boxed_text(c, typed_elem_held(rt), vget, b); buf_puts(b, ");");
  }
  buf_puts(b, " break; } ");
  if (is_rassoc) emit_hash_walk_end(mark, b, 0);
  else buf_puts(b, "} ");
  buf_printf(b, "_t%d; })", tr);  /* NULL = nil in poly context */
  return 1;
}

/* compact: a copy without the nil-valued pairs, keeping the default and
   the default proc */
int emit_op_hash_compact(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  TyKind rt = x->rt;
  const char *hn = ty_hash_cname(rt);
  TyKind vt = ty_hash_val(rt);
  if (vt != TY_POLY && !hash_typed_val_may_nil(c, recv, rt)) {
    /* values that cannot be nil: compact is dup */
    buf_printf(b, "sp_%sHash_dup(", hn); emit_hash_recv_named(c, x, b); buf_puts(b, ")");
  }
  else if (vt != TY_POLY) {
    /* a copy of the pairs whose value is not nil, keeping the default */
    int th = ++g_tmp, tr = ++g_tmp, ti = ++g_tmp;
    buf_printf(b, "({ sp_%sHash *_t%d = ", hn, th); emit_hash_recv_named(c, x, b);
    buf_printf(b, "; SP_GC_ROOT(_t%d); sp_%sHash *_t%d = sp_%sHash_new(); SP_GC_ROOT(_t%d);", th, hn, tr, hn, tr);
    buf_printf(b, " _t%d->default_v = _t%d->default_v;", tr, th);
    if (oint_kind(vt)) buf_printf(b, " _t%d->default_nil = _t%d->default_nil;", tr, th);
    buf_printf(b, " for (sp_int _t%d = 0; _t%d < SP_HLEN(_t%d); _t%d++) {", ti, ti, th, ti);
    emit_hash_compact_pair(c, recv, rt, th, tr, ti, b);
    buf_printf(b, " _t%d; })", tr);
  }
  else if (rt == TY_POLY_POLY_HASH) {
    int th = ++g_tmp, tr = ++g_tmp, ti = ++g_tmp;
    buf_printf(b, "({ sp_PolyPolyHash *_t%d = ", th); emit_hash_recv_named(c, x, b);
    buf_printf(b, "; SP_GC_ROOT(_t%d); sp_PolyPolyHash *_t%d = sp_PolyPolyHash_new(); SP_GC_ROOT(_t%d);", th, tr, tr);
    /* Copy comparison mode before the first insertion. */
    buf_printf(b, " _t%d->ident = _t%d->ident;", tr, th);
    /* compact keeps the default and default proc, like dup */
    buf_printf(b, " _t%d->default_v = _t%d->default_v; _t%d->dproc = _t%d->dproc; _t%d->dproc_self = _t%d->dproc_self;", tr, th, tr, th, tr, th);
    buf_printf(b, " for (sp_int _t%d = 0; _t%d < SP_HLEN(_t%d); _t%d++) {", ti, ti, th, ti);
    buf_printf(b, " sp_RbVal _v%d = _t%d->vals[_t%d->order[_t%d]];", ti, th, th, ti);
    buf_printf(b, " if (!sp_poly_nil_p(_v%d)) sp_PolyPolyHash_set(_t%d, _t%d->keys[_t%d->order[_t%d]], _v%d); }", ti, tr, th, th, ti, ti);
    buf_printf(b, " _t%d; })", tr);
  }
  else {
    /* SYM_POLY_HASH or other poly-valued hash */
    int th = ++g_tmp, tr = ++g_tmp, ti = ++g_tmp;
    buf_printf(b, "({ sp_%sHash *_t%d = ", hn, th); emit_hash_recv_named(c, x, b);
    buf_printf(b, "; SP_GC_ROOT(_t%d); sp_%sHash *_t%d = sp_%sHash_new(); SP_GC_ROOT(_t%d);", th, hn, tr, hn, tr);
    buf_printf(b, " _t%d->default_v = _t%d->default_v; _t%d->dproc = _t%d->dproc; _t%d->dproc_self = _t%d->dproc_self;", tr, th, tr, th, tr, th);
    buf_printf(b, " for (sp_int _t%d = 0; _t%d < SP_HLEN(_t%d); _t%d++) {", ti, ti, th, ti);
    buf_printf(b, " sp_RbVal _v%d = sp_%sHash_get(_t%d, _t%d->order[_t%d]);", ti, hn, th, th, ti);
    buf_printf(b, " if (!sp_poly_nil_p(_v%d)) sp_%sHash_set(_t%d, _t%d->order[_t%d], _v%d); }", ti, hn, tr, th, ti, ti);
    buf_printf(b, " _t%d; })", tr);
  }
  return 1;
}

typedef enum {
  OS_UNARY,   /* 0-arg wrapper: a + recv + b */
  OS_TEXT,    /* inspect (any argc) / to_s (0-arg): NULL-safe inspect with nil fallback a */
  OS_SYM_KEY, /* symbol-keyed query: a + recv + ", " + key(argv[0]) + b */
  OS_ASET,    /* 2-arg []= */
  OS_RESPONDS, /* respond_to?: a member's reader or writer, or a method of its own (sp_OpenStruct_responds) */
} OpenStructOp;

typedef struct {
  const char *m;
  signed char min_argc, max_argc; /* max_argc < 0 means unbounded */
  OpenStructOp op;
  const char *a, *b;
} OpenStructArm;

static const OpenStructArm *find_ostruct_arm(const char *m, int argc) {
  static const OpenStructArm arms[] = {
    { "to_h",        0,  0, OS_UNARY,   "sp_OpenStruct_to_h(",             ")" },
    /* dup / clone copy the member table. The generic identity shortcut handed
       back the receiver itself, so a write through the copy landed in the
       original. */
    { "dup",         0,  0, OS_UNARY,   "sp_OpenStruct_dup(",              ", 0)" },
    { "clone",       0,  0, OS_UNARY,   "sp_OpenStruct_dup(",              ", 1)" },
    /* inspect/to_s is a TY_STRING (const char*); wrapping it in sp_String_new
       produced an sp_String* that was then cast straight to const char*, so
       puts printed the struct's raw bytes (#3270). Return the const char*.
       A slot left nil is NULL: nil.inspect is "nil", a new String on each
       call, and nil.to_s is the one shared empty String. */
    { "inspect",     0, -1, OS_TEXT,    "sp_str_from_bytes(\"nil\", 3)",   NULL },
    { "to_s",        0,  0, OS_TEXT,    "sp_str_empty",                    NULL },
    { "respond_to?", 1, -1, OS_RESPONDS, NULL,                             NULL },
    { "[]",          1,  1, OS_SYM_KEY, "sp_OpenStruct_get(",              ")" },
    /* delete_field(name); its block form is split ahead of here on the test
       (desugar_ostruct_delete_field_block) */
    { "delete_field", 1, 1, OS_SYM_KEY, "sp_OpenStruct_delete_field(",     ")" },
    { "__ostruct_deletable", 1, 1, OS_SYM_KEY, "sp_OpenStruct_deletable(", ")" },
    { "[]=",         2,  2, OS_ASET,    NULL,                              NULL },
    /* freeze / frozen? carry the GC-header frozen bit, like the container and
       plain-object freeze paths -- a subsequent member write then raises
       FrozenError (checked in sp_OpenStruct_set) (#3272). */
    { "freeze",      0,  0, OS_UNARY,   "((sp_OpenStruct *)sp_gc_freeze(", "))" },
    { "frozen?",     0,  0, OS_UNARY,   "sp_gc_is_frozen(",                ")" },
    /* a typed OpenStruct slot holds NULL for nil */
    { "nil?",        0,  0, OS_UNARY,   "((",                              ") == NULL)" },
  };
  if (!m) return NULL;
  for (size_t i = 0; i < sizeof arms / sizeof arms[0]; i++) {
    if (!sp_streq(arms[i].m, m)) continue;
    if (argc < arms[i].min_argc) continue;
    if (arms[i].max_argc >= 0 && argc > arms[i].max_argc) continue;
    return &arms[i];
  }
  return NULL;
}

static void emit_ostruct_key(Compiler *c, int arg, Buf *b) {
  Repr ar = repr_of(c, arg);
  if (ar.as_ty == TY_SYMBOL && ar.kind != RK_BOXED) emit_expr(c, arg, b);
  /* a name only the run time knows: a Symbol or a String (sp_OpenStruct_key) */
  else if (ar.kind == RK_BOXED || ar.as_ty == TY_POLY) { buf_puts(b, "sp_OpenStruct_key("); emit_boxed(c, arg, b); buf_puts(b, ")"); }
  else { buf_puts(b, "sp_sym_intern("); emit_str_expr(c, arg, b); buf_puts(b, ")"); }
}

/* an OpenStruct's methods (the TY_OPENSTRUCT arm): [] / []=, to_h, respond_to?, to_s / inspect,
   freeze / frozen?, dup / clone, instance_of?, nil?, and a member read, on a typed OpenStruct or
   on a boxed value one may be */
int emit_call_openstruct_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  /* A boxed value that may be an OpenStruct, read by a name the OpenStruct
     answers with its member (ostruct_member_read): the poly dispatch reads
     the member ahead of its other arms, where the builtin emitters after this
     one answer the name as their own classes do for every value (a boxed
     File#path, KeyError#key or Thread#value). */
  if (poly_ostruct_member_call(c, id) && emit_poly_method_dispatch(c, id, b)) {
    nd_stamp(id, ND_SWITCH);
    return 1;
  }
  /* delete_field on a boxed value an OpenStruct may be: the member leaves
     when the value is one, and any other value has no such method. The
     block form's test (__ostruct_deletable, desugar_ostruct_delete_field_block)
     raises as delete_field does. A class of the program's own that answers
     the name keeps the poly dispatch. */
  int odk = recv >= 0 ? ostruct_boxed_delete_call(c, id) : 0;
  if (odk && repr_of(c, recv).kind == RK_BOXED) {
    int dl = odk == 1;
    int tv = ++g_tmp, tk = ++g_tmp;
    buf_puts(b, "({ "); emit_root_boxed_node(c, recv, tv, " ", b);
    emit_root_boxed_node(c, argv[0], tk, " ", b);
    buf_printf(b, "if (!(_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_OPENSTRUCT)) sp_raise_nomethod(sp_nomethod_msg_args(\"delete_field\", _t%d, 1, &_t%d)); ", tv, tv, tv, tk);
    if (dl) {
      int bx = repr_of(c, id).kind == RK_BOXED || repr_as_ty(c, id) == TY_POLY;
      buf_printf(b, "sp_RbVal _t%d = sp_OpenStruct_delete_field((sp_OpenStruct *)_t%d.v.p, sp_OpenStruct_key(_t%d)); ",
                 tk + 1, tv, tk);
      ++g_tmp;
      if (bx) buf_printf(b, "_t%d; })", tk + 1);
      else {
        char rv[24]; snprintf(rv, sizeof rv, "_t%d", tk + 1);
        emit_unbox_repr(c, repr_of(c, id), rv, b); buf_puts(b, "; })");
      }
    }
    else buf_printf(b, "sp_OpenStruct_deletable((sp_OpenStruct *)_t%d.v.p, sp_OpenStruct_key(_t%d)); })", tv, tk);
    return 1;
  }
  /* a member writer `o.k = v` on such a value (ostruct_boxed_member_write):
     the value, as an assignment answers it */
  if (recv >= 0 && repr_of(c, recv).kind == RK_BOXED && ostruct_boxed_member_write(c, id)) {
    const char *mem = NULL;
    if ((mem = setter_base(name)) != NULL) {
      int tv = ++g_tmp, tk = ++g_tmp;
      buf_puts(b, "({ "); emit_root_boxed_node(c, recv, tv, " ", b);
      emit_root_boxed_node(c, argv[0], tk, " ", b);
      buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_OPENSTRUCT) sp_OpenStruct_set((sp_OpenStruct *)_t%d.v.p, sp_sym_intern(\"", tv, tv, tv);
      emit_c_escaped(b, mem);
      buf_printf(b, "\"), _t%d); else sp_raise_nomethod(sp_nomethod_msg_args(\"", tk);
      emit_c_escaped(b, name);
      buf_printf(b, "\", _t%d, 1, &_t%d)); ", tv, tk);
      if (repr_of(c, id).kind == RK_BOXED || repr_as_ty(c, id) == TY_POLY) buf_printf(b, "_t%d; })", tk);
      else {
        char rv[24]; snprintf(rv, sizeof rv, "_t%d", tk);
        emit_unbox_repr(c, repr_of(c, id), rv, b); buf_puts(b, "; })");
      }
      return 1;
    }
  }
  /* OpenStruct: a dynamic member bag (#3135). `o.k` / `o[:k]` read a boxed
     value (nil when absent), `o.k = v` / `o[:k] = v` write, plus a small
     fixed method surface. Any other bare name is a member access; the names
     it answers with its own, Object's or Kernel's method
     (ostruct_keeps_method) fall through to their generic handlers. */
  if (recv >= 0 && repr_of(c, recv).as_ty == TY_OPENSTRUCT) {
    const OpenStructArm *arm = find_ostruct_arm(name, argc);
    if (arm) {
      switch (arm->op) {
        case OS_UNARY:
          buf_puts(b, arm->a); emit_expr(c, recv, b); buf_puts(b, arm->b);
          return 1;
        case OS_TEXT: {
          int ov = ++g_tmp;
          buf_printf(b, "({ sp_OpenStruct *_t%d = ", ov); emit_expr(c, recv, b);
          buf_printf(b, "; _t%d ? sp_OpenStruct_inspect(_t%d) : %s; })", ov, ov, arm->a);
          return 1;
        }
        case OS_SYM_KEY:
          buf_puts(b, arm->a); emit_expr(c, recv, b); buf_puts(b, ", ");
          emit_ostruct_key(c, argv[0], b);
          buf_puts(b, arm->b);
          return 1;
        case OS_RESPONDS:
          buf_puts(b, "(sp_OpenStruct_responds("); emit_expr(c, recv, b); buf_puts(b, ", sp_sym_to_s_frozen(");
          emit_ostruct_key(c, argv[0], b);
          buf_puts(b, ")) ? 1 : 0)");
          return 1;
        case OS_ASET: {
          int tv = ++g_tmp;
          buf_printf(b, "({ sp_RbVal _v%d = ", tv); emit_boxed(c, argv[1], b);
          buf_printf(b, "; SP_GC_ROOT_RBVAL(_v%d); sp_OpenStruct_set(", tv); emit_expr(c, recv, b); buf_puts(b, ", ");
          emit_ostruct_key(c, argv[0], b);
          buf_printf(b, ", _v%d); _v%d; })", tv, tv);
          return 1;
        }
      }
    }
    /* == / != / === / eql? / equal?: Object's protocol arm -- members for
       == and ===, the table's eql? for eql?, identity for equal?, a poly
       operand unwrapped in place */
    if (argc == 1 && emit_native_object_protocol(c, id, b)) return 1;
    if (is_kind_query(name) && argc == 1 &&
        nt_kind(nt, argv[0]) == NK_ConstantReadNode) {
      const char *tcn = nt_str(nt, argv[0], "name");
      int is_os = tcn && sp_streq(tcn, "OpenStruct");
      int yes = is_instance_of_query(name) ? is_os : (is_os || (tcn && is_object_root(tcn)));
      buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_printf(b, "), %d)", yes ? 1 : 0);
      return 1;
    }
    /* a member writer `o.k = v` (parsed as name "k=") */
    if (argc == 1 && name_is_plain_setter(name)) {
      const char *mem = NULL;
      if ((mem = setter_base(name)) != NULL) {
        int tv = ++g_tmp;
        buf_printf(b, "({ sp_RbVal _v%d = ", tv); emit_boxed(c, argv[0], b);
        buf_printf(b, "; SP_GC_ROOT_RBVAL(_v%d); sp_OpenStruct_set(", tv); emit_expr(c, recv, b);
        buf_printf(b, ", sp_sym_intern(\"%s\"), _v%d); _v%d; })", mem, tv, tv);
        return 1;
      }
    }
    /* a bare member read `o.k`, unless the OpenStruct answers the name with
       a method of its own (ostruct_keeps_method) */
    if (argc == 0 && !ostruct_keeps_method(name)) {
      buf_puts(b, "sp_OpenStruct_get("); emit_expr(c, recv, b);
      buf_printf(b, ", sp_sym_intern(\"%s\"))", name);
      return 1;
    }
  }
  return 0;
}

/* a Hash receiver: a literal Hash.new(d) that never narrowed (default, values_at, []), default= / default / default_proc on a receiver not typed a hash, then the Hash emitters (emit_hash_call) */
int emit_call_hash_value_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt) {
  /* hash value methods */
  if (recv >= 0 && !ty_is_hash(rt)) {
    HashValMethod hvm = hash_val_method(name);
    /* A literal Hash.new(d) receiver that never narrowed: .default and []
       both fold to the default value (no write can have reached the hash);
       the key/receiver still evaluate for their side effects. */
    if (ty_is_untyped(rt) &&
        ((hvm == HVM_DEFAULT && argc <= 1) ||   /* default(key) too (#2409) */
         (hvm == HVM_VALUES_AT && argc >= 1) || /* all keys miss -> defaults (#2408) */
         (hvm == HVM_AREF && argc == 1))) {
      int dn = hash_new_direct_default_arg(c, recv);
      if (dn >= 0) {
        Repr dtr = repr_of(c, dn);
        TyKind dt = dtr.as_ty;
        int t = ++g_tmp;
        buf_puts(b, "({ ");
        emit_ctype(c, dtr.kind == RK_BOXED ? TY_POLY : dt, b);
        buf_printf(b, " _t%d = ", t);
        emit_expr(c, dn, b);
        buf_puts(b, "; ");
        if (hvm == HVM_VALUES_AT) {
          int ta = ++g_tmp;
          emit_root_new(b, "sp_PolyArray", ta, " ");
          for (int a = 0; a < argc; a++) {
            buf_puts(b, "(void)("); emit_boxed(c, argv[a], b); buf_puts(b, "); ");
            char dv[24]; snprintf(dv, sizeof dv, "_t%d", t);
            buf_printf(b, "sp_PolyArray_push(_t%d, ", ta);
            if (dtr.kind == RK_BOXED) buf_puts(b, dv); else emit_boxed_text(c, dt, dv, b);
            buf_puts(b, "); ");
          }
          buf_printf(b, "_t%d; })", ta);
          return 1;
        }
        if (argc == 1) { buf_puts(b, "(void)("); emit_boxed(c, argv[0], b); buf_puts(b, "); "); }
        buf_printf(b, "_t%d; })", t);
        return 1;
      }
    }
    switch (hvm) {
      case HVM_DEFAULT_SET:
        /* h.default = v in value position: store when the receiver is a typed
           hash lvalue; a literal {} receiver just yields the value. */
        if (argc == 1 && nt_type(nt, recv) && nt_is_hash_kind(nt_kind(nt, recv))) {
          TyKind vt = repr_of(c, argv[0]).as_ty;
          int t = ++g_tmp;
          buf_puts(b, "({ ");
          emit_ctype(c, vt, b);
          buf_printf(b, " _t%d = ", t);
          emit_expr(c, argv[0], b);
          buf_printf(b, "; _t%d; })", t);
          return 1;
        }
        break;
      case HVM_DEFAULT:
        /* {}.default (empty hash literal with unknown type) always returns nil; a
           boxed hash answers through its face row below, from the copy's default */
        if (argc == 0 && rt != TY_POLY) {
          buf_puts(b, "sp_box_nil()");
          return 1;
        }
        break;
      case HVM_DEFAULT_PROC:
        /* default_proc on a hash that never narrowed to a variant: a blockless
           Hash.new (and the empty literal) has no default block, so nil (#3568) */
        if (argc == 0 && hash_new_blockless(c, recv)) {
          /* the hash itself has no C value here (it never narrowed), so evaluate
             only a default argument the receiver may carry, for its effect */
          int dn = hash_new_direct_default_arg(c, recv);
          buf_puts(b, "(");
          if (dn >= 0) { buf_puts(b, "(void)("); emit_expr_for_effect(c, dn, b); buf_puts(b, "), "); }
          buf_puts(b, "(sp_Proc *)NULL)");
          return 1;
        }
        break;
      default:
        break;
    }
  }
  if (emit_or_take_back(c, id, b, emit_hash_call)) return 1;
  return 0;
}
