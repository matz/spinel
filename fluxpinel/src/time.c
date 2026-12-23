/* time.c -- the class methods of Time.

   spinel's codegen calls a function of the runtime for each form of
   Time.now, Time.at, Time.new and Time.utc (src/codegen_call_module.c and
   emit_time_civil_ctor of spinel). Fluxpinel calls the same functions here,
   with the arguments in boxes. A Time is an sp_Time of the runtime, and
   the generated wrappers give its readers. */

#include "fluxpinel.h"

#define FX_IS(s) (!strcmp(name, (s)))

/* The keyword `in:` of the call: answers 1, sets *zone and takes the
   keyword hash off *argc. Answers 0 when the call gives no keywords, and
   -1 when it gives other keywords. */
static int fx_time_in(int *argc, sp_RbVal *argv, sp_RbVal *zone) {
  if (*argc == 0 || !fx_is_hash(argv[*argc - 1]) || argv[*argc - 1].v.p != L.kwhash) return 0;
  sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(argv[*argc - 1]);
  sp_RbVal k = sp_box_sym(sp_sym_intern("in"));
  if (h->len != 1 || !sp_PolyPolyHash_has_key(h, k)) return -1;
  *zone = sp_PolyPolyHash_get(h, k);
  (*argc)--;
  return 1;
}

/* Field i of a civil form, as emit_time_civil_fields reads it: a String
   is its Integer (or a month name for the month), and nil is the default
   of the field. */
static int64_t fx_time_field(sp_RbVal v, int i) {
  if (fx_is_string(v)) {
    const char *s = sp_poly_arg_str_chk(v);
    return i == 1 ? sp_time_month_arg(s) : (int64_t)strtoll(s, NULL, 10);
  }
  return sp_poly_time_field(v, i);
}

/* Time.new, Time.utc, Time.gm, Time.local and Time.mktime with civil
   fields. A 7th positional argument is the zone for Time.new and the
   microseconds for the others. The fraction of a Float or Rational
   second goes to tv_nsec, as emit_time_civil_ctor sets it. */
static sp_Time *fx_time_civil(int is_utc, int is_new, int argc, sp_RbVal *argv, int has_zone, sp_RbVal zone) {
  int64_t f[6] = { 0, 1, 1, 0, 0, 0 };
  sp_TimeFrac fr = { 0, 0, 0 };
  if (is_new && argc == 7) {
    has_zone = 1;
    zone = argv[6];
    argc = 6;
  }
  for (int i = 0; i < argc && i < 6; i++)
    if (fx_timesub_of(argv[i]))
      sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Integer", fx_class_of(argv[i])->name));
  for (int i = 0; i < argc && i < 6; i++)
    f[i] = i == 5 && !fx_is_string(argv[5]) ? sp_poly_time_sec_split(argv[5], &fr) : fx_time_field(argv[i], i);
  sp_Time *t;
  if (has_zone) {
    /* the fields read in the zone; nil reads them in local time */
    int u = 0;
    int64_t off = zone.tag == SP_TAG_NIL ? 0 : sp_time_zone_val_off(zone, &u);
    t = zone.tag == SP_TAG_NIL ? sp_time_new(f[0], f[1], f[2], f[3], f[4], f[5])
                               : sp_time_new_off(f[0], f[1], f[2], f[3], f[4], f[5], u ? 0 : off);
    if (u) {
      t->is_utc = 1;
      t->utc_off = 0;
    }
  } else {
    t = is_utc ? sp_time_new_utc(f[0], f[1], f[2], f[3], f[4], f[5]) : sp_time_new(f[0], f[1], f[2], f[3], f[4], f[5]);
    if (argc == 7) {
      SP_GC_ROOT(t);
      sp_RbVal us = argv[6];
      t = us.tag == SP_TAG_INT ? sp_time_with_usec(t, us.v.i) : sp_time_with_usec_f(t, sp_poly_to_f_with_rational(us));
    }
  }
  /* the nanoseconds of the seconds field, and what is below them */
  if (fr.ns || fr.rd) sp_time_frac_set(t, &fr);
  return t;
}

/* Time.at: the positional arguments as one list, which sp_time_at_args
   reads as codegen gives it a splat. */
static sp_Time *fx_time_at(int argc, sp_RbVal *argv) {
  if (argc >= 1) fx_timesub_check(argv[0]);
  /* a Time before a subsecond argument is no number of seconds */
  if (argc > 1 && argv[0].tag == SP_TAG_OBJ && argv[0].cls_id == SP_BUILTIN_TIME)
    sp_raise_cls("TypeError", sp_sprintf("can't convert %s into an exact number", fx_class_of(argv[0])->name));
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
  return sp_time_at_args(sp_box_poly_array(a));
}

/* Time#to_a: [sec, min, hour, mday, mon, year, wday, yday, isdst, zone] */
static sp_RbVal fx_time_to_a(sp_Time *t) {
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  int64_t (*const fn[])(const sp_Time *) = { sp_time_sec, sp_time_min, sp_time_hour, sp_time_mday,
                                             sp_time_mon, sp_time_year, sp_time_wday, sp_time_yday };
  for (size_t i = 0; i < sizeof fn / sizeof fn[0]; i++) sp_PolyArray_push(a, sp_box_int(fn[i](t)));
  sp_PolyArray_push(a, sp_box_bool(sp_time_isdst(t) != 0));
  sp_PolyArray_push(a, sp_box_str_new(sp_str_dup(sp_time_zone(t))));
  return sp_box_poly_array(a);
}

/* v <=> r negated, for a v that is no Time (rb_invcmp): nil when v has no
   order with r, or when the <=> of v asks for this one again. */
static sp_RbVal fx_time_invcmp(sp_RbVal r, sp_RbVal v) {
  if (!fx_is_fx_object(v)) return sp_box_nil();
  FxFrameStack *fs = fx_fs();
  for (const FxInvCmp *c = fs->invcmp; c; c = c->prev)
    if (c->a == r.v.p && c->b == v.v.p) return sp_box_nil();
  FxInvCmp me = { r.v.p, v.v.p, fs->invcmp };
  const int depth = fs->depth;
  sp_RbVal out = sp_box_nil();
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    fs->invcmp = &me;
    out = fx_class_cmp_int(fx_send(v, "<=>", 1, &r));
    sp_exc_top--;
    fs->invcmp = me.prev;
  } else {
    FX_TRY_LANDED(depth);
    fs->invcmp = me.prev;
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    fx_reraise(fx_caught());
  }
  return out.tag == SP_TAG_INT ? sp_box_int(-out.v.i) : sp_box_nil();
}

/* The <=> that the program gives to Time, for the methods of Comparable. */
static FxMethod *fx_time_user_cmp(sp_RbVal r) {
  return fx_reopened_builtins && !fx_timesub_of(r) ? fx_find_method(fx_lookup_class(r), sp_sym_intern("<=>")) : NULL;
}

/* The order of a Time and an operand for a method of Comparable: 0 and *nil
   set when there is none. */
static sp_int fx_time_order(sp_RbVal r, sp_RbVal v, int *nil) {
  *nil = 0;
  FxMethod *m = fx_time_user_cmp(r);
  if (!m && v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME) {
    fx_timesub_check(v);
    return sp_time_cmp((sp_Time *)r.v.p, (sp_Time *)v.v.p);
  }
  sp_RbVal c = m ? fx_class_cmp_int(fx_invoke(m, r, 1, &v)) : fx_time_invcmp(r, v);
  *nil = c.tag != SP_TAG_INT;
  return *nil ? 0 : c.v.i;
}

static sp_int fx_time_cmp_op(sp_RbVal r, sp_RbVal v) {
  int nil;
  sp_int c = fx_time_order(r, v, &nil);
  if (nil) fx_cmp_failed(r, v);
  return c;
}

static int fx_is_plain_time(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME && v.v.p && !fx_timesub_of(v);
}

/* An instance method of Time that has no generated wrapper, with the
   function that emit_value_recv_call and the operators of codegen call.
   Answers 1 and sets *out when it handles the call. */
static int fx_time_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (r.tag != SP_TAG_OBJ || r.cls_id != SP_BUILTIN_TIME) return 0;
  sp_Time *t = (sp_Time *)r.v.p;
  /* the copy of dup and clone (fx_builtin_call runs the hooks) */
  if (argc == 0 && FX_IS("dup") && fx_is_plain_time(r)) { *out = sp_box_time(sp_time_dup(t)); return 1; }
  /* utc, gmtime and localtime change the receiver; the get* forms make a
     new Time */
  if (argc == 0 && (FX_IS("utc") || FX_IS("gmtime"))) {
    fx_timesub_check(r);
    if (sp_gc_is_frozen(r.v.p) && t->is_utc != 1)
      sp_raise_cls("FrozenError", sp_sprintf("can't modify frozen %s: %s", fx_class_of(r)->name, sp_Time_inspect(t)));
    sp_time_utc_bang(t);
    *out = r;
    return 1;
  }
  if (argc == 0 && (FX_IS("getutc") || (FX_IS("getgm") && fx_timesub_of(r)))) {
    fx_timesub_check(r);
    SP_GC_ROOT_RBVAL(r);
    sp_Time *u = sp_time_utc(t);
    *out = fx_timesub_of(r) ? fx_timesub_wrap(fx_class_of(r), u) : sp_box_time(u);
    return 1;
  }
  if (argc <= 1 && FX_IS("localtime")) {
    fx_timesub_check(r);
    if (sp_gc_is_frozen(r.v.p) && t->is_utc == 0 && (!argc || argv[0].tag == SP_TAG_NIL)) {
      *out = r;
      return 1;
    }
    if (sp_gc_is_frozen(r.v.p))
      sp_raise_cls("FrozenError", sp_sprintf("can't modify frozen %s: %s", fx_class_of(r)->name, sp_Time_inspect(t)));
    if (argc) sp_time_in_zone_v_bang(t, argv[0], 1); else sp_time_localtime_bang(t);
    *out = r;
    return 1;
  }
  if (argc <= 1 && FX_IS("getlocal")) {
    fx_timesub_check(r);
    SP_GC_ROOT_RBVAL(r);
    sp_Time *u = argc ? sp_time_in_zone_v(t, argv[0], 1) : sp_time_localtime(t);
    *out = fx_timesub_of(r) ? fx_timesub_wrap(fx_class_of(r), u) : sp_box_time(u);
    return 1;
  }
  if (argc == 1 && FX_IS("+")) { fx_timesub_check(r); *out = sp_poly_add(r, argv[0]); return 1; }
  if (argc == 1 && FX_IS("-")) {
    fx_timesub_check(r);
    fx_timesub_check(argv[0]);
    *out = sp_poly_sub(r, argv[0]);
    return 1;
  }
  /* a subclass of Time: the operators of Comparable, which ask its <=> */
  if (fx_timesub_of(r)) {
    if (argc == 1 && (FX_IS("==") || FX_IS("<") || FX_IS("<=") || FX_IS(">") || FX_IS(">=")) && fx_comparable(name, r, argv[0], out))
      return 1;
    if (argc == 1 && FX_IS("!=")) {
      *out = sp_box_bool(!sp_poly_truthy(fx_send(r, "==", 1, argv)));
      return 1;
    }
    if (argc == 2 && (FX_IS("between?") || FX_IS("clamp"))) {
      SP_GC_ROOT_RBVAL(r);
      sp_RbVal lo = argv[0], hi = argv[1];
      if (name[0] == 'c' && sp_poly_truthy(fx_send(lo, ">", 1, &hi)))
        sp_raise_cls("ArgumentError", "min argument must be less than or equal to max argument");
      int below = sp_poly_truthy(fx_send(r, "<", 1, &lo));
      int above = sp_poly_truthy(fx_send(r, ">", 1, &hi));
      if (name[0] == 'b') *out = sp_box_bool(!below && !above);
      else *out = below ? lo : above ? hi : r;
      return 1;
    }
  }
  if (argc == 1 && FX_IS("<=>")) {
    fx_timesub_check(r);
    sp_RbVal v = argv[0];
    if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME) {
      fx_timesub_check(v);
      *out = sp_box_int(sp_time_cmp(t, (sp_Time *)v.v.p));
    } else {
      *out = fx_time_invcmp(r, v);
    }
    return 1;
  }
  if (argc == 1 && (FX_IS("==") || FX_IS("eql?") || FX_IS("!="))) {
    sp_RbVal v = argv[0];
    if (name[0] != 'e' && v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME && v.v.p == r.v.p) {
      *out = sp_box_bool(name[0] != '!');
      return 1;
    }
    fx_timesub_check(r);
    if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME) fx_timesub_check(v);
    int none = 0, eq;
    if (name[0] == 'e') eq = v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME && sp_time_cmp(t, (sp_Time *)v.v.p) == 0;
    else eq = fx_time_order(r, v, &none) == 0 && !none;
    *out = sp_box_bool(name[0] == '!' ? !eq : eq);
    return 1;
  }
  if (argc == 1 && FX_IS("<")) { fx_timesub_check(r); *out = sp_box_bool(fx_time_cmp_op(r, argv[0]) < 0); return 1; }
  if (argc == 1 && FX_IS("<=")) { fx_timesub_check(r); *out = sp_box_bool(fx_time_cmp_op(r, argv[0]) <= 0); return 1; }
  if (argc == 1 && FX_IS(">")) { fx_timesub_check(r); *out = sp_box_bool(fx_time_cmp_op(r, argv[0]) > 0); return 1; }
  if (argc == 1 && FX_IS(">=")) { fx_timesub_check(r); *out = sp_box_bool(fx_time_cmp_op(r, argv[0]) >= 0); return 1; }
  /* Comparable#between? and #clamp, with the same operands */
  if (argc == 2 && FX_IS("between?")) {
    fx_timesub_check(r);
    *out = sp_box_bool(fx_time_cmp_op(r, argv[0]) >= 0 && fx_time_cmp_op(r, argv[1]) <= 0);
    return 1;
  }
  if (argc == 2 && FX_IS("clamp")) {
    fx_timesub_check(r);
    *out = fx_object_clamp(r, argc, argv);
    return 1;
  }
  if (argc == 0 && FX_IS("hash")) { fx_timesub_check(r); *out = sp_box_int(sp_time_hash(t)); return 1; }
  /* to_s and inspect of a subclass, which a super reaches: the runtime's display would call the method of the class */
  if (argc == 0 && fx_timesub_of(r) && (FX_IS("to_s") || FX_IS("inspect"))) {
    fx_timesub_check(r);
    *out = sp_box_str_new(sp_str_dup(name[0] == 't' ? sp_Time_to_s(t) : sp_Time_inspect(t)));
    return 1;
  }
  if (argc == 0 && FX_IS("to_a")) { fx_timesub_check(r); *out = fx_time_to_a(t); return 1; }
  if (argc == 1 && FX_IS("deconstruct_keys")) {
    fx_timesub_check(r);
    *out = sp_box_obj(sp_poly_deconstruct_keys(r, argv[0]), SP_BUILTIN_POLY_POLY_HASH);
    return 1;
  }
  const char *s = NULL;
  if (argc == 0 && FX_IS("iso8601")) { fx_timesub_check(r); s = sp_time_iso8601(t); }
  else if (argc == 1 && FX_IS("iso8601")) { fx_timesub_check(r); s = sp_time_iso8601_frac(t, sp_poly_arg_int_chk(argv[0])); }
  else if (argc == 0 && FX_IS("httpdate")) { fx_timesub_check(r); s = sp_time_httpdate(t); }
  else if (argc == 0 && (FX_IS("rfc2822") || FX_IS("rfc822"))) { fx_timesub_check(r); s = sp_time_rfc2822(t); }
  if (!s) return 0;
  *out = sp_box_str_new(sp_str_dup(s));
  return 1;
}

/* A class method of Time. Answers 1 and sets *out when it handles the
   call. */
static int fx_time_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  int is_sub = fx_is_time_class(k);
  if (!is_sub && (k->cls_id >= 0 || strcmp(k->name, "Time"))) return 0;
  int is_new = FX_IS("new"), is_utc = FX_IS("utc") || FX_IS("gm");
  if (is_sub && is_new) return 0;
  if (!is_new && !is_utc && !FX_IS("now") && !FX_IS("at") && !FX_IS("local") && !FX_IS("mktime")) return 0;
  sp_RbVal zone = sp_box_nil();
  int has_zone = fx_time_in(&argc, argv, &zone);
  if (has_zone < 0 || (has_zone && !is_new && !FX_IS("now") && !FX_IS("at"))) return 0;
  sp_Time *t;
  if ((FX_IS("now") || is_new) && argc == 0) t = sp_time_now();
  else if (FX_IS("now")) return 0;
  else if (FX_IS("at")) {
    if (argc < 1 || argc > 3) return 0;
    t = fx_time_at(argc, argv);
  } else if (is_new && argc == 1 && fx_is_string(argv[0])) {
    /* the zone of `in:` is for a String that has none */
    const char *str = sp_poly_arg_str_chk(argv[0]);
    if (sp_time_str_has_zone(str)) zone = sp_box_nil();
    int utc = 0;
    int64_t off = zone.tag == SP_TAG_NIL ? 0 : sp_time_zone_val_off(zone, &utc);
    t = sp_time_parse_in(str, zone.tag == SP_TAG_NIL ? 0 : utc ? 1 : 2, off);
    has_zone = 0;
  } else if (!is_new && argc == 10) {
    /* sec, min, hour, day, mon, year, wday, yday, isdst, zone */
    int64_t f[6];
    sp_TimeFrac fr = { 0, 0, 0 };
    for (int i = 0; i < 6; i++)
      f[i] = i == 5 && !fx_is_string(argv[0]) ? sp_poly_time_sec_split(argv[0], &fr) : fx_time_field(argv[5 - i], i);
    t = is_utc ? sp_time_new_utc(f[0], f[1], f[2], f[3], f[4], f[5]) : sp_time_new(f[0], f[1], f[2], f[3], f[4], f[5]);
    if (fr.ns || fr.rd) sp_time_frac_set(t, &fr);
  } else if (argc >= 1 && argc <= 7) {
    t = fx_time_civil(is_utc, is_new, argc, argv, has_zone, zone);
    *out = is_sub ? fx_timesub_wrap((FxClass *)k, t) : sp_box_time(t);
    return 1;
  } else return 0;
  /* the instant of now or at, read in the zone of `in:` */
  if (has_zone) {
    SP_GC_ROOT(t);
    t = sp_time_in_zone_v(t, zone, 0);
  }
  *out = is_sub ? fx_timesub_wrap((FxClass *)k, t) : sp_box_time(t);
  return 1;
}
