/* marshal.c -- Marshal.dump and Marshal.load on the serializer of the
   runtime (lib/sp_marshal.c of spinel).

   The runtime writes and reads the builtin values. For an object of a
   class of the program it asks the vtable sp_marshal_v, which the code
   that spinel emits fills for its classes. Fluxpinel fills it here: it
   writes an FxObject as CRuby does (`o`, the class, the ivars), an
   instance of a subclass of Array, Hash or String as CRuby does (`C`),
   and reads one back into an instance of the class by its name. In the
   host build, the kernel fills the vtable first for its own classes, and
   Fluxpinel chains to it for an object of the kernel. */

#include "fluxpinel.h"

#define FX_IS(s) (!strcmp(name, (s)))

static sp_marshal_vt fx_marshal_kernel;   /* the vtable of the kernel, or zero */

/* In-progress Time-subclass records during Marshal.dump: a Time takes its
   link id only after its ivars, so a recursive reference through its own
   ivars would otherwise re-enter obj_dump without hitting sp_mar_written. */
typedef struct FxMarActive {
  const sp_mar_buf *b;
  const void *p;
  struct FxMarActive *prev;
} FxMarActive;

static SP_TLS FxMarActive *fx_mar_active;

/* _dump and _load are not run for a class of the program: of a subclass of
   Time, whose own record is _dump's, the plain form would be the wrong data. */
static void fx_marshal_time_hooks(const FxClass *k) {
  if (fx_find_method(k, sp_sym_intern("_dump")) || fx_find_smethod(k, sp_sym_intern("_load")))
    fx_gap(sp_sprintf("Marshal of %s, a Time subclass with _dump or _load", k->name));
}

/* The slots of the ivars of an object of the program: o->iv, which has a
   slot for each ivar that a write made, as instance_variables lists, the
   slots a remove_instance_variable took aside. */
static long fx_marshal_slots(const FxClass *c, const FxObject *o) {
  long n = o->iv ? (long)o->iv->len : 0;
  return n < c->nivars ? n : c->nivars;
}

static long fx_marshal_nivars(const FxClass *c, const FxObject *o) {
  long n = 0;
  for (long i = 0; i < fx_marshal_slots(c, o); i++) n += !fx_ivar_gone(o->iv->data[i]);
  return n;
}

static void fx_marshal_ivars(sp_mar_buf *b, const FxClass *c, const FxObject *o, long n) {
  (void)n;
  long lim = fx_marshal_slots(c, o);
  if (o->iv && o->iv_order) {
    for (sp_int j = 0; j < o->iv_order->len; j++) {
      long i = (long)o->iv_order->data[o->iv_order->start + j];
      if (i < 0 || i >= lim || fx_ivar_gone(o->iv->data[i])) continue;
      sp_mar_sym(b, sp_sym_to_s(c->ivars[i]));
      sp_mar_w(b, o->iv->data[i]);
    }
    return;
  }
  for (long i = 0; i < lim; i++) {
    if (fx_ivar_gone(o->iv->data[i])) continue;
    sp_mar_sym(b, sp_sym_to_s(c->ivars[i]));
    sp_mar_w(b, o->iv->data[i]);
  }
}

/* An object of the program: `o`, the class and the ivars; an instance of
   a subclass of Array, Hash or String: `C`, the class and its elements or
   bytes, under `I` with the ivars when it has any (sp_mar_w_bsub). A record (Struct, Data) is `S`, as CRuby writes it. A native object is not written: the runtime raises TypeError. An exception of a
   class of the program is an sp_Exception, which the runtime writes. */
static int fx_marshal_obj_dump(sp_mar_buf *b, int cls_id, void *p) {
  if (cls_id < FX_CLS_BASE) return fx_marshal_kernel.obj_dump ? fx_marshal_kernel.obj_dump(b, cls_id, p) : 0;
  FxClass *c = fx_class_by_id(cls_id);
  if (!c || c->native) return 0;
  if (c->anon) sp_raise_cls("TypeError", sp_sprintf("can't dump anonymous class %s", c->name));
  sp_RbVal self = sp_box_obj(p, fx_is_bsub_class(c) ? fx_bsub_cls_id(c) : cls_id);
  SP_GC_ROOT_RBVAL(self);
  int has_md = 0;
  FX_HOOKED(has_md = sp_poly_truthy(fx_respond_to(self, sp_box_sym(sp_sym_intern("marshal_dump")), sp_box_bool(1))));
  if (has_md) {
    sp_RbVal data = sp_box_nil();
    SP_GC_ROOT_RBVAL(data);
    FX_HOOKED(data = fx_send_v(self, "marshal_dump", 0, NULL, NULL, 0, NULL));
    if (fx_class_of(data) == c)
      sp_raise_cls("RuntimeError", sp_sprintf("%s#marshal_dump returned same class instance", c->name));
    /* a Time takes its link id after its own record; a `U` record takes it here */
    if (fx_timesub_of(self)) sp_mar_remember(b, p);
    sp_mar_b(b, 'U');
    sp_mar_sym(b, c->name);
    sp_mar_w(b, data);
    return 1;
  }
  if (fx_timesub_of(self)) fx_marshal_time_hooks(c);
  const FxClass *rk = fx_record_of(c);
  if (rk) {
    /* a Struct or Data: `S`, the class, and the name and value of each member */
    sp_mar_b(b, 'S');
    sp_mar_sym(b, c->name);
    sp_mar_long(b, rk->nmembers);
    for (int i = 0; i < rk->nmembers; i++) {
      sp_mar_sym(b, sp_sym_to_s(rk->members[i]));
      sp_mar_w(b, fx_rec_get(self, rk, i));
    }
    return 1;
  }
  if (fx_is_bsub_class(c)) {
    const FxSubTail *t = fx_bsub_tail(self);
    const FxObject *h = t && fx_is_fx_object(t->ivars) ? (const FxObject *)t->ivars.v.p : NULL;
    long n = h ? fx_marshal_nivars(c, h) : 0;
    if (fx_timesub_of(self)) {
      fx_timesub_check(self);
      for (FxMarActive *a = fx_mar_active; a; a = a->prev)
        if (a->b == b && a->p == p) sp_raise_cls("RuntimeError", "can't dump recursive object using _dump()");
      sp_mar_w_bsub(b, c->name, self, n);
      if (n) {
        FxMarActive *volatile prev = fx_mar_active;
        FxMarActive act = { b, p, prev };
        int nroots = sp_gc_nroots;
        jmp_buf jb;
        if (setjmp(jb) == 0) {
          sp_exc_arm(jb);
          fx_mar_active = &act;
          fx_marshal_ivars(b, c, h, n);
          sp_exc_disarm();
          fx_mar_active = prev;
        } else {
          const char *ecls = sp_exc_cur_cls(), *emsg = sp_exc_cur_msg();
          void *eobj = sp_exc_cur_obj();
          sp_exc_disarm();
          sp_gc_nroots = nroots;
          fx_mar_active = prev;
          if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
          sp_fiber_reraise(ecls, emsg, eobj);
        }
      }
      sp_mar_w_bsub_end(b, self);
      return 1;
    }
    sp_mar_w_bsub(b, c->name, self, n);
    if (n) fx_marshal_ivars(b, c, h, n);
    sp_mar_w_bsub_end(b, self);
    return 1;
  }
  const FxObject *o = (const FxObject *)p;
  long n = fx_marshal_nivars(c, o);
  sp_mar_b(b, 'o');
  sp_mar_sym(b, c->name);
  sp_mar_long(b, n);
  fx_marshal_ivars(b, c, o, n);
  return 1;
}

/* Into nil: a new instance of the class of the program with this name.
   Into an object: its ivars from iv, a boxed Array of name and value
   pairs. A name that no class of the program has goes to the kernel. */
static sp_RbVal fx_marshal_obj_load(const char *name, sp_RbVal into, sp_RbVal iv, int *ok) {
  SP_GC_ROOT_RBVAL(into);
  SP_GC_ROOT_RBVAL(iv);
  *ok = 1;
  if (into.tag == SP_TAG_NIL) {
    FxClass *k;
    FX_HOOKED(k = fx_class_named(name));
    if (!k || k->cls_id < FX_CLS_BASE) {
      if (fx_marshal_kernel.obj_load) return fx_marshal_kernel.obj_load(name, into, iv, ok);
      *ok = 0;
      return sp_box_nil();
    }
    if (k->is_module || k->native || fx_is_exc_class(k)) {
      *ok = 0;
      return sp_box_nil();
    }
    if (fx_is_time_class(k)) FX_HOOKED(fx_marshal_time_hooks(k));
    sp_RbVal v;
    FX_HOOKED(v = fx_is_bsub_class(k) ? fx_bsub_new(k) : fx_new_object(k));
    if (fx_timesub_of(v)) fx_timesub_of(v)->inited = 1;
    return v;
  }
  if (!fx_is_fx_object(into) && !fx_bsub_tail(into)) {
    if (fx_marshal_kernel.obj_load) return fx_marshal_kernel.obj_load(name, into, iv, ok);
    *ok = 0;
    return into;
  }
  const sp_PolyArray *a = (const sp_PolyArray *)iv.v.p;
  const FxClass *rk = fx_is_fx_object(into) ? fx_record_of(fx_class_of(into)) : NULL;
  if (rk) {
    /* the members of a Struct or Data, in order and by name */
    if (a->len / 2 != rk->nmembers)
      sp_raise_cls("TypeError", sp_sprintf("struct %s not compatible (struct size differs)", fx_class_of(into)->name));
    for (int i = 0; i < rk->nmembers; i++) {
      sp_sym got = (sp_sym)a->data[2 * i].v.i;
      if (got != rk->members[i])
        sp_raise_cls("TypeError", sp_sprintf("struct %s not compatible (:%s for :%s)", fx_class_of(into)->name,
                                             sp_sym_to_s(got), sp_sym_to_s(rk->members[i])));
      fx_rec_set(into, rk, i, a->data[2 * i + 1]);
    }
    if (rk->record == FX_REC_DATA) sp_gc_freeze(into.v.p);
    return into;
  }
  for (sp_int i = 0; i + 1 < a->len; i += 2)
    FX_HOOKED(fx_ivar_set(into, (sp_sym)a->data[i].v.i, a->data[i + 1]));
  return into;
}

/* Custom marshal_load (`U`): into nil allocates an instance of the named
   class and verifies it responds to marshal_load; into an instance invokes
   marshal_load(data). */
static sp_RbVal fx_marshal_user_load(const char *name, sp_RbVal into, sp_RbVal data) {
  SP_GC_ROOT_RBVAL(into);
  SP_GC_ROOT_RBVAL(data);
  if (into.tag == SP_TAG_NIL) {
    FxClass *k;
    FX_HOOKED(k = fx_class_named(name));
    if (!k) FX_HOOKED(k = fx_builtin(name));
    if (!k) sp_raise_cls("ArgumentError", sp_sprintf("undefined class/module %s", name));
    if (k->is_module) sp_raise_cls("ArgumentError", sp_sprintf("%s does not refer to class", name));
    if (k != L.object && (k->cls_id < FX_CLS_BASE || k->native || fx_is_exc_class(k)))
      sp_raise_cls("ArgumentError", "unsupported user class in Marshal.load");
    sp_RbVal v = sp_box_nil();
    SP_GC_ROOT_RBVAL(v);
    FX_HOOKED(v = fx_is_bsub_class(k) ? fx_bsub_new(k) : fx_new_object(k));
    int has_ml = 0;
    FX_HOOKED(has_ml = sp_poly_truthy(fx_respond_to(v, sp_box_sym(sp_sym_intern("marshal_load")), sp_box_bool(1))));
    if (!has_ml)
      sp_raise_cls("TypeError", sp_sprintf("instance of %s needs to have method 'marshal_load'", k->name));
    return v;
  }
  FX_HOOKED(fx_send_v(into, "marshal_load", 1, &data, NULL, 0, NULL));
  return into;
}

/* Fills the vtable of the serializer: the slots that the kernel did not
   fill take the wrappers of the runtime, and the object slots are those
   above, which chain to the kernel. */
static void fx_marshal_init(void) {
  fx_marshal_kernel = sp_marshal_v;
  if (!sp_marshal_v.sym_intern) sp_marshal_v.sym_intern = sp_sym_intern;
  if (!sp_marshal_v.arr_new) sp_marshal_v.arr_new = sp_marv_arr_new;
  if (!sp_marshal_v.arr_push) sp_marshal_v.arr_push = sp_marv_arr_push;
  if (!sp_marshal_v.hash_new) sp_marshal_v.hash_new = sp_marv_hash_new;
  if (!sp_marshal_v.hash_set) sp_marshal_v.hash_set = sp_marv_hash_set;
  if (!sp_marshal_v.hash_default) sp_marshal_v.hash_default = sp_marv_hash_default;
  if (!sp_marshal_v.hash_set_default) sp_marshal_v.hash_set_default = sp_marv_hash_set_default;
  if (!sp_marshal_v.any_push) sp_marshal_v.any_push = sp_marv_any_push;
  if (!sp_marshal_v.box_complex) sp_marshal_v.box_complex = sp_marv_box_complex;
  if (!sp_marshal_v.box_rational) sp_marshal_v.box_rational = sp_marv_box_rational;
  if (!sp_marshal_v.raise) sp_marshal_v.raise = sp_marv_raise;
  sp_marshal_v.records = 1;
  sp_marshal_v.obj_dump = fx_marshal_obj_dump;
  sp_marshal_v.obj_load = fx_marshal_obj_load;
  sp_marshal_v.user_load = fx_marshal_user_load;
}

/* Whether v is the keyword Hash of the call. */
static int fx_marshal_kw(sp_RbVal v) {
  return fx_is_hash(v) && v.v.p == L.kwhash;
}

/* Marshal.dump(obj, limit = -1), Marshal.dump(obj, io, limit = -1),
   Marshal.load(source, proc = nil, freeze: false) and restore. A limit
   is not modeled: the dump has no depth limit. A source that is no String
   is read with its read method. */
static int fx_marshal_fn(const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (FX_IS("dump")) {
    if (argc < 1 || argc > 3) fx_arity_error(argc, 1, 2, 0);
    SP_GC_ROOT_RBVAL(argv[0]);
    sp_RbVal io = argc >= 2 && !fx_is_integer(argv[1]) ? argv[1] : sp_box_nil();
    SP_GC_ROOT_RBVAL(io);
    sp_RbVal s = sp_box_str_new(sp_marshal_dump(argv[0]));
    if (io.tag == SP_TAG_NIL) {
      *out = s;
      return 1;
    }
    SP_GC_ROOT_RBVAL(s);
    fx_send(io, "write", 1, &s);
    *out = io;
    return 1;
  }
  if (FX_IS("load") || FX_IS("restore")) {
    int kw = argc >= 2 && fx_marshal_kw(argv[argc - 1]);
    int n = argc - kw;
    if (n < 1 || n > 2) fx_arity_error(argc, 1, 1, 0);
    if (n == 2 && argv[1].tag != SP_TAG_NIL) fx_gap("Marshal.load with a proc");
    if (kw) {
      sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(argv[argc - 1]);
      for (sp_int i = 0; i < SP_HLEN(h); i++)
        if (sp_poly_truthy(h->vals[h->order[i]])) fx_gap("Marshal.load with freeze: true");
    }
    sp_RbVal src = argv[0];
    SP_GC_ROOT_RBVAL(src);
    if (!fx_is_string(src)) src = fx_send(src, "read", 0, NULL);
    const char *s = sp_poly_arg_str_chk(src);
    *out = sp_marshal_load(s, (sp_int)sp_str_byte_len(s));
    return 1;
  }
  return 0;
}

static int fx_marshal_responds(const char *name) {
  return FX_IS("dump") || FX_IS("load") || FX_IS("restore");
}
