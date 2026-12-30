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

/* A Time subclass needs the Time record. Refuse custom hooks here. */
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

/* Whether sym is one of the internal representation ivars of packages/set. */
static int fx_set_internal_ivar(sp_sym sym) {
  const char *s = sp_sym_to_s(sym);
  return !strcmp(s, "@data") || !strcmp(s, "@hashes") || !strcmp(s, "@index") ||
         !strcmp(s, "@ident") || !strcmp(s, "@iter");
}

/* Dumps a Set (or Set subclass) in CRuby's format: `o` with `@hash` mapping
   each element to true (default false, and `C:Hash` for compare_by_identity),
   wrapped in `I` when the Set carries additional user instance variables. */
static void fx_marshal_set_dump(sp_mar_buf *b, const FxClass *c, sp_RbVal self, const FxObject *o) {
  SP_GC_ROOT_RBVAL(self);
  sp_RbVal data = fx_ivar_get(self, sp_sym_intern("@data"));
  SP_GC_ROOT_RBVAL(data);
  sp_RbVal ident = fx_ivar_get(self, sp_sym_intern("@ident"));
  sp_PolyPolyHash *h = sp_PolyPolyHash_new();
  SP_GC_ROOT(h);
  sp_gc_wb(h);
  h->default_v = sp_box_bool(0);
  if (sp_poly_truthy(ident)) sp_PolyPolyHash_compare_by_identity(h);
  if (fx_is_array(data)) {
    sp_int n = sp_poly_length(data);
    for (sp_int i = 0; i < n; i++) sp_PolyPolyHash_set(h, sp_poly_arr_get(data, i), sp_box_bool(1));
  }
  long lim = fx_marshal_slots(c, o), extra = 0;
  for (long i = 0; i < lim; i++)
    if (!fx_ivar_gone(o->iv->data[i]) && !fx_set_internal_ivar(c->ivars[i])) extra++;
  if (extra) sp_mar_b(b, 'I');
  sp_mar_b(b, 'o');
  sp_mar_sym(b, c->name);
  sp_mar_long(b, 1);
  sp_mar_sym(b, "@hash");
  sp_mar_w(b, fx_hash_box(h));
  if (extra) {
    sp_mar_long(b, extra);
    if (o->iv && o->iv_order) {
      for (sp_int j = 0; j < o->iv_order->len; j++) {
        long i = (long)o->iv_order->data[o->iv_order->start + j];
        if (i < 0 || i >= lim || fx_ivar_gone(o->iv->data[i]) || fx_set_internal_ivar(c->ivars[i])) continue;
        sp_mar_sym(b, sp_sym_to_s(c->ivars[i]));
        sp_mar_w(b, o->iv->data[i]);
      }
    } else {
      for (long i = 0; i < lim; i++) {
        if (fx_ivar_gone(o->iv->data[i]) || fx_set_internal_ivar(c->ivars[i])) continue;
        sp_mar_sym(b, sp_sym_to_s(c->ivars[i]));
        sp_mar_w(b, o->iv->data[i]);
      }
    }
  }
}

/* The ivars of the `o` record of a Set that Marshal.load made: the elements
   of its `@hash` join the Set, and other ivars of the `o` record are dropped,
   same as CRuby 4.0. Missing or non-Hash `@hash` raises TypeError. The
   elements join through Set's private join_member, and compare_by_identity
   is written as the three ivars that Set#compare_by_identity sets. */
static int fx_marshal_set_load(sp_RbVal into, const sp_PolyArray *a) {
  SP_GC_ROOT_RBVAL(into);
  sp_sym hsym = sp_sym_intern("@hash");
  sp_RbVal hv = sp_box_nil();
  for (sp_int i = 0; i + 1 < a->len; i += 2) {
    if ((sp_sym)a->data[i].v.i == hsym) { hv = a->data[i + 1]; break; }
  }
  SP_GC_ROOT_RBVAL(hv);
  if (!fx_is_hash(hv)) {
    const char *tn = hv.tag == SP_TAG_NIL ? "nil"
                   : hv.tag == SP_TAG_BOOL ? (hv.v.b ? "true" : "false")
                   : sp_poly_class_name(hv);
    sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Hash)", tn));
  }
  sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(hv);
  SP_GC_ROOT(h);
  if (h->ident) {
    FX_HOOKED({
      fx_ivar_set(into, sp_sym_intern("@ident"), sp_box_bool(1));
      fx_ivar_set(into, sp_sym_intern("@index"), sp_box_nil());
      fx_ivar_set(into, sp_sym_intern("@hashes"), sp_box_poly_array(sp_PolyArray_new()));
    });
  }
  const FxMethod *join = fx_find_method(fx_set_base(fx_class_of(into)), sp_sym_intern("join_member"));
  if (!join) sp_raise_cls("TypeError", "Set without join_member in Marshal.load");
  for (sp_int j = 0; j < SP_HLEN(h); j++) {
    sp_int slot = h->order[j];
    sp_RbVal k = h->keys[slot], val = h->vals[slot];
    SP_GC_ROOT_RBVAL(k);
    if (val.tag != SP_TAG_BOOL || !val.v.b)
      sp_raise_cls("RuntimeError", sp_sprintf("expect true as Set value: %s", sp_poly_class_name(val)));
    FX_HOOKED(fx_invoke(join, into, 1, &k));
  }
  return 1;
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

/* A method of its own refuses the object, as in CRuby. */
static void fx_marshal_no_singleton(sp_RbVal v) {
  const FxClass *s = fx_singleton_of(v, 0);
  if (s && s->methods.n) sp_raise_cls("TypeError", "singleton can't be dumped");
}

/* The fields that a builtin exception class keeps beside the message and
   the backtrace, by the ivar that CRuby writes for each. A receiver of a
   NameError or a FrozenError is not written, as in CRuby. */
enum { FX_XF_NAME, FX_XF_KEY, FX_XF_RECV, FX_XF_RESULT, FX_XF_PRIV };
static const struct { const char *cls, *iv; int field; } fx_exc_fields[] = {
  { "NameError", "name", FX_XF_NAME },
  { "NoMethodError", "args", FX_XF_KEY },
  { "NoMethodError", "private_call?", FX_XF_PRIV },
  { "KeyError", "key", FX_XF_KEY },
  { "KeyError", "receiver", FX_XF_RECV },
  { "NoMatchingPatternKeyError", "matchee", FX_XF_RECV },
  { "NoMatchingPatternKeyError", "key", FX_XF_KEY },
  { "StopIteration", "result", FX_XF_RESULT },
  { "SystemExit", "status", FX_XF_RESULT },
  { "SignalException", "signo", FX_XF_KEY },
  { "SystemCallError", "errno", FX_XF_KEY },
  { "UncaughtThrowError", "tag", FX_XF_KEY },
  { "UncaughtThrowError", "value", FX_XF_RESULT },
};
#define FX_NEXC_FIELDS (int)(sizeof fx_exc_fields / sizeof *fx_exc_fields)

/* The field i of e into *out; 0 when the class of e has none, or it is
   not set. */
static int fx_marshal_exc_field(sp_RbVal v, int i, sp_RbVal *out) {
  const sp_Exception *e = (const sp_Exception *)v.v.p;
  if (!fx_exc_is(v, fx_exc_fields[i].cls)) return 0;
  switch (fx_exc_fields[i].field) {
  case FX_XF_NAME: *out = e->xname; return 1;
  case FX_XF_KEY: *out = e->xkey; return e->has_key || e->xkey.tag != SP_TAG_NIL;
  case FX_XF_RECV: *out = e->xrecv; return e->has_recv;
  case FX_XF_RESULT: *out = e->result; return e->result.tag != SP_TAG_NIL;
  default: *out = sp_box_bool(e->priv_call); return 1;
  }
}

/* An exception: `o`, the class, the message and the backtrace, then the
   fields, the cause and the ivars. */
static void fx_marshal_exc(sp_mar_buf *b, const FxClass *c, sp_RbVal v) {
  sp_Exception *e = (sp_Exception *)v.v.p;
  sp_RbVal f = sp_box_nil(), hv = sp_box_nil();
  SP_GC_ROOT_RBVAL(hv);
  if (fx_exc_has_holder(e)) hv = fx_ivar_holder(v);
  const FxObject *h = fx_is_fx_object(hv) ? (const FxObject *)hv.v.p : NULL;
  const FxClass *hc = h ? fx_class_of(hv) : NULL;
  long n = h ? fx_marshal_nivars(hc, h) : 0;
  long more = n + (e->cause != NULL);
  for (int i = 0; i < FX_NEXC_FIELDS; i++) more += fx_marshal_exc_field(v, i, &f);
  sp_mar_w_exc_head(b, c->name, e, more);
  for (int i = 0; i < FX_NEXC_FIELDS; i++) {
    if (!fx_marshal_exc_field(v, i, &f)) continue;
    sp_mar_sym(b, fx_exc_fields[i].iv);
    sp_mar_w(b, f);
  }
  if (e->cause) {
    sp_mar_sym(b, "cause");
    sp_mar_w(b, fx_exc_box(e->cause));
  }
  if (n) fx_marshal_ivars(b, hc, h, n);
}

/* The ivars of a loaded exception, from the pairs of a. */
static void fx_marshal_exc_set(sp_RbVal v, const sp_PolyArray *a) {
  sp_Exception *e = (sp_Exception *)v.v.p;
  for (sp_int i = 0; i + 1 < a->len; i += 2) {
    const char *iv = sp_sym_to_s((sp_sym)a->data[i].v.i);
    sp_RbVal x = a->data[i + 1];
    if (iv[0] == '@') { fx_ivar_set(v, (sp_sym)a->data[i].v.i, x); continue; }
    if (!strcmp(iv, "mesg")) { fx_exc_set_msg(e, x); continue; }
    if (!strcmp(iv, "bt")) { if (x.tag != SP_TAG_NIL) fx_send(v, "set_backtrace", 1, &x); continue; }
    sp_gc_wb(e);
    if (!strcmp(iv, "cause")) { if (fx_is_exc(x)) e->cause = (sp_Exception *)x.v.p; continue; }
    for (int j = 0; j < FX_NEXC_FIELDS; j++) {
      if (strcmp(iv, fx_exc_fields[j].iv) || !fx_exc_is(v, fx_exc_fields[j].cls)) continue;
      switch (fx_exc_fields[j].field) {
      case FX_XF_NAME: e->xname = x; break;
      case FX_XF_KEY: e->xkey = x; e->has_key = 1; break;
      case FX_XF_RECV: e->xrecv = x; e->has_recv = 1; break;
      case FX_XF_RESULT: e->result = x; break;
      default: e->priv_call = sp_poly_truthy(x);
      }
      break;
    }
  }
}

/* An object of the program: `o`, the class and the ivars; an instance of
   a subclass of Array, Hash or String: `C`, the class and its elements or
   bytes, under `I` with the ivars when it has any (sp_mar_w_bsub). A record (Struct, Data) is `S`, as CRuby writes it. A native object is not written: the runtime raises TypeError. An exception is an sp_Exception (fx_marshal_exc). */
static int fx_marshal_obj_dump(sp_mar_buf *b, int cls_id, void *p) {
  int exc = cls_id == SP_BUILTIN_EXCEPTION;
  if (!exc && cls_id < FX_CLS_BASE) return fx_marshal_kernel.obj_dump ? fx_marshal_kernel.obj_dump(b, cls_id, p) : 0;
  FxClass *c = exc ? fx_class_of(sp_box_obj(p, cls_id)) : fx_class_by_id(cls_id);
  if (!c || c->native) return 0;
  /* an instance of a subclass of a class of the runtime has a state that no dump holds */
  int held = exc ? 1 : fx_queue_kind(c);
  /* (one with a marshal_dump of the program does, or with a _dump where the class of the runtime has no marshal_dump) */
  if (held > 1 && (fx_find_method(c, sp_sym_intern("marshal_dump")) || (held > 3 && fx_find_method(c, sp_sym_intern("_dump"))))) held = 1;
  if (held == 2 || held == 3) sp_raise_cls("TypeError", sp_sprintf("can't dump %s", c->name));
  if (held == 4 || held == 7 || held == 8) sp_raise_cls("TypeError", sp_sprintf("no _dump_data is defined for class %s", c->name));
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
  if (!fx_timesub_of(self)) {
    /* `u`: the class and the String that _dump answers (its own ivars are
       not written). The argument is the limit of dump, which is not modeled. */
    int has_ud = 0;
    FX_HOOKED(has_ud = fx_responds(self, "_dump"));
    if (has_ud) {
      sp_RbVal limit = sp_box_int(-1), str = sp_box_nil();
      SP_GC_ROOT_RBVAL(str);
      FX_HOOKED(str = fx_send_v(self, "_dump", 1, &limit, NULL, 0, NULL));
      if (!fx_is_string(str)) sp_raise_cls("TypeError", "_dump() must return string");
      sp_mar_w_userdef(b, c->name, str);
      sp_mar_w_link(b, p);
      return 1;
    }
  }
  fx_marshal_no_singleton(self);
  if (exc) {
    fx_marshal_exc(b, c, self);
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
  if (fx_is_set_class(c)) {
    fx_marshal_set_dump(b, c, self, o);
    return 1;
  }
  long n = fx_marshal_nivars(c, o);
  sp_mar_b(b, 'o');
  sp_mar_sym(b, c->name);
  sp_mar_long(b, n);
  fx_marshal_ivars(b, c, o, n);
  return 1;
}

/* The class or module that a name in the stream tells: what the constant of
   the path holds now, else a builtin one. */
static FxClass *fx_marshal_class(const char *name) {
  FxClass *k = fx_class_named(name);
  if (k && (k->cls_id < FX_CLS_BASE || fx_kernel_cls(k->cls_id))) return k;
  if (name[0] >= 'A' && name[0] <= 'Z') {
    sp_sym last;
    int first;
    const FxClass *scope = fx_const_walk(L.object, name, 0, 1, 1, &last, &first);
    sp_RbVal v;
    if (scope && fx_const_path(scope, last, &v) && fx_class_value(v)) return fx_class_value(v);
  }
  return fx_builtin(name);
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
    FX_HOOKED(k = fx_marshal_class(name));
    if (k && !k->is_module && fx_is_exc_class(k)) {
      sp_RbVal v;
      FX_HOOKED(v = fx_exc_alloc(k));
      return v;
    }
    if (!k || k->cls_id < FX_CLS_BASE) {
      if (fx_marshal_kernel.obj_load) return fx_marshal_kernel.obj_load(name, into, iv, ok);
      *ok = 0;
      return sp_box_nil();
    }
    if (k->is_module || k->native) {
      *ok = 0;
      return sp_box_nil();
    }
    if (fx_is_time_class(k)) FX_HOOKED(fx_marshal_time_hooks(k));
    sp_RbVal v = sp_box_nil();
    SP_GC_ROOT_RBVAL(v);
    FX_HOOKED({
      v = fx_is_bsub_class(k) ? fx_bsub_new(k) : fx_new_object(k);
      if (fx_is_set_class(k)) fx_set_init(v, 1);
    });
    if (fx_timesub_of(v)) fx_timesub_of(v)->inited = 1;
    return v;
  }
  if (fx_is_exc(into)) {
    FX_HOOKED(fx_marshal_exc_set(into, (const sp_PolyArray *)iv.v.p));
    return into;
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
  /* a Set: the first ivars after Marshal.load made it are those of its `o`
     record (fx_set_fresh); later ones, such as an outer `I` record's, are
     instance variables of the program, `@hash` among them */
  if (fx_is_fx_object(into) && fx_is_set_class(fx_class_of(into))) {
    int fresh = 0;
    FX_HOOKED(fresh = fx_set_fresh(into));
    if (fresh && fx_marshal_set_load(into, a)) return into;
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
    FX_HOOKED(k = fx_marshal_class(name));
    if (!k) sp_raise_cls("ArgumentError", sp_sprintf("undefined class/module %s", name));
    if (k->is_module) sp_raise_cls("ArgumentError", sp_sprintf("%s does not refer to class", name));
    /* CRuby 4.0 loads no exception and no Set this way, whether or not it
       has the method */
    if (fx_is_exc_class(k) || fx_is_set_class(k))
      sp_raise_cls("TypeError", sp_sprintf("instance of %s needs to have method 'marshal_load'", k->name));
    if (k != L.object && (k->cls_id < FX_CLS_BASE || k->native))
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

/* A `u` record of a class of the program's: the class method _load answers
   the object for the String. A subclass of Time has the record of Time. */
static FxClass *fx_marshal_userdef_class(const char *name) {
  FxClass *k;
  FX_HOOKED(k = fx_marshal_class(name));
  return k && !k->is_module && k->cls_id >= FX_CLS_BASE && !k->native && !fx_is_time_class(k) ? k : NULL;
}

static int fx_marshal_userdef_has(const char *name) {
  if (fx_marshal_userdef_class(name)) return 1;
  return fx_marshal_kernel.userdef_has && fx_marshal_kernel.userdef_has(name);
}

static sp_RbVal fx_marshal_userdef_load(const char *name, sp_RbVal str) {
  SP_GC_ROOT_RBVAL(str);
  FxClass *k = fx_marshal_userdef_class(name);
  if (!k) {
    if (fx_marshal_kernel.userdef_load) return fx_marshal_kernel.userdef_load(name, str);
    sp_raise_cls("ArgumentError", sp_sprintf("undefined class/module %s", name));
  }
  sp_RbVal cls = fx_class_box(k), v = sp_box_nil();
  int has = 0;
  FX_HOOKED(has = fx_responds(cls, "_load"));
  if (!has) sp_raise_cls("TypeError", sp_sprintf("class %s needs to have method '_load'", k->name));
  FX_HOOKED(v = fx_send_v(cls, "_load", 1, &str, NULL, 0, NULL));
  return v;
}

/* The name of a class or a module that Marshal.dump writes (`c`, `m`):
   NULL for one with no name of its own, with *shown the text of it. */
static const char *fx_marshal_cls_name(sp_RbVal v, int *module, const char **shown) {
  const FxClass *k;
  const char *name = NULL;
  int singleton = 0, kernel = 1;
  FX_HOOKED({
    k = fx_class_value(v);
    if (k) {
      singleton = k->singleton;
      kernel = fx_kernel_cls(k->cls_id);
      *module = k->is_module;
      *shown = k->name;
      name = k->anon || k->tmpname ? NULL : k->name;
    }
  });
  if (singleton) sp_raise_cls("TypeError", "singleton class can't be dumped");
  /* the kernel knows which of its classes have no name: the id of one has a text here all the same,
     or, for one that the kernel made at run time, no class */
  if (kernel && fx_marshal_kernel.cls_name) return fx_marshal_kernel.cls_name(v, module, shown);
  if (!k) sp_raise_cls("TypeError", "unsupported value for Marshal.dump");
  return name;
}

static int fx_marshal_cls_of_name(const char *name, sp_RbVal *cls, int *module) {
  FxClass *k;
  FX_HOOKED(k = fx_marshal_class(name));
  /* (the kernel knows a class that it named at run time) */
  if (!k) return fx_marshal_kernel.cls_of_name ? fx_marshal_kernel.cls_of_name(name, cls, module) : 0;
  *cls = fx_class_box(k);
  *module = k->is_module;
  return 1;
}

static void fx_marshal_kwflag(sp_RbVal h) {
  if (fx_is_hash(h)) fx_r2k_flag(h);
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
  sp_marshal_v.exceptions = 1;
  /* (those of a kernel that uses Marshal know its own classes only) */
  sp_marshal_v.cls_name = fx_marshal_cls_name;
  sp_marshal_v.cls_of_name = fx_marshal_cls_of_name;
  sp_marshal_v.hash_kwflagged = fx_r2k_flagged;
  sp_marshal_v.hash_kwflag = fx_marshal_kwflag;
  sp_marshal_v.obj_dump = fx_marshal_obj_dump;
  sp_marshal_v.obj_load = fx_marshal_obj_load;
  sp_marshal_v.user_load = fx_marshal_user_load;
  sp_marshal_v.userdef_has = fx_marshal_userdef_has;
  sp_marshal_v.userdef_load = fx_marshal_userdef_load;
}

/* Whether v is the keyword Hash of the call. */
static int fx_marshal_kw(sp_RbVal v) {
  return fx_is_hash(v) && v.v.p == L.kwhash;
}

typedef struct { sp_RbVal proc; int freeze; } FxMarshalEach;

/* The proc and the freeze: of Marshal.load, for each value read: the value
   is frozen, but for a class or a module, and a String is the one of its
   bytes that -str answers. The proc gets it then, a link too, and its
   answer is not frozen. */
static sp_RbVal fx_marshal_each(void *ctx, sp_RbVal v, int link, sp_RbVal *obj) {
  const FxMarshalEach *e = (const FxMarshalEach *)ctx;
  SP_GC_ROOT_RBVAL(v);
  if (e->freeze && !link && v.tag != SP_TAG_CLASS) {
    if (fx_is_fx_object(v)) sp_gc_freeze(v.v.p);
    else if (fx_is_string(v) && !fx_strsub_of(v)) FX_HOOKED(v = fx_send(v, "-@", 0, NULL));
    else FX_HOOKED(fx_send(v, "freeze", 0, NULL));
    *obj = v;
  }
  if (e->proc.tag != SP_TAG_NIL) FX_HOOKED(v = fx_send(e->proc, "call", 1, &v));
  return v;
}

/* The runtime asks for one byte or a run of bytes up to the end of
   the current record. Leave the next record in the stream. */
static sp_int fx_marshal_fill(void *ctx, char *out, sp_int n) {
  sp_RbVal src = *(sp_RbVal *)ctx, v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  int timed_io = src.tag == SP_TAG_OBJ && src.cls_id == SP_BUILTIN_IO && src.v.p &&
                 SP_ATOMIC_LOAD(&((sp_File *)src.v.p)->timeout, __ATOMIC_ACQUIRE) != 0;
  if (n == 1 && !timed_io) {
    FX_HOOKED(v = fx_send(src, "getbyte", 0, NULL));
    if (v.tag == SP_TAG_NIL) return 0;
    *out = (char)sp_poly_arg_int_chk(v);
    return 1;
  }
  sp_RbVal len = sp_box_int(n);
  FX_HOOKED(v = fx_send(src, "read", 1, &len));
  if (v.tag == SP_TAG_NIL) return 0;
  const char *s = sp_poly_arg_str_chk(v);
  size_t got = sp_str_byte_len(s);
  if (got > (size_t)n) sp_raise_cls("ArgumentError", "read returned too many bytes");
  memcpy(out, s, got);
  return (sp_int)got;
}

/* Marshal.dump(obj, limit = -1), Marshal.dump(obj, io, limit = -1),
   Marshal.load(source, proc = nil, freeze: false) and restore. A limit
   is not modeled: the dump has no depth limit. */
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
    FxMarshalEach e = { .proc = n == 2 ? argv[1] : sp_box_nil() };
    if (kw) {
      sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(argv[argc - 1]);
      for (sp_int i = 0; i < SP_HLEN(h); i++) {
        sp_RbVal k = h->keys[h->order[i]];
        if (k.tag != SP_TAG_SYM || strcmp(sp_sym_to_s((sp_sym)k.v.i), "freeze"))
          sp_raise_cls("ArgumentError", sp_sprintf("unknown keyword: %s", sp_poly_inspect(k)));
        e.freeze = sp_poly_truthy(h->vals[h->order[i]]);
      }
    }
    SP_GC_ROOT_RBVAL(e.proc);
    sp_RbVal src = argv[0];
    SP_GC_ROOT_RBVAL(src);
    if (!fx_is_string(src)) {
      sp_RbVal str = fx_try_convert_by(src, "to_str", "String", fx_is_string);
      if (str.tag == SP_TAG_NIL) {
        if (!fx_responds_to_conv(src, "getbyte") || !fx_responds_to_conv(src, "read"))
          sp_raise_cls("TypeError", "instance of IO needed");
        if (fx_find_hook(src, "respond_to?") ? fx_responds_to_conv(src, "binmode") : fx_responds(src, "binmode"))
          fx_send(src, "binmode", 0, NULL);
        *out = sp_marshal_load_io(&src, fx_marshal_fill, e.freeze || e.proc.tag != SP_TAG_NIL ? fx_marshal_each : NULL, &e);
        return 1;
      }
      src = str;
    }
    const char *s = sp_poly_arg_str_chk(src);
    if (e.freeze || e.proc.tag != SP_TAG_NIL) {
      *out = sp_marshal_load_each(s, (sp_int)sp_str_byte_len(s), fx_marshal_each, &e);
      return 1;
    }
    *out = sp_marshal_load(s, (sp_int)sp_str_byte_len(s));
    return 1;
  }
  return 0;
}

static int fx_marshal_responds(const char *name) {
  return FX_IS("dump") || FX_IS("load") || FX_IS("restore");
}
