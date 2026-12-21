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
  /* a Time as the first of several arguments is no number of seconds */
  if (argc > 1 && argv[0].tag == SP_TAG_OBJ && argv[0].cls_id == SP_BUILTIN_TIME)
    sp_raise_cls("TypeError", "can't convert Time into an exact number");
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

/* The order of two Times for a comparison operator; the other operand
   must be a Time, as in CRuby. The message of CRuby (rb_cmperr) gives the
   inspect of an immediate value and the class of any other value. */
static int fx_time_cmp_op(sp_Time *t, sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ || v.cls_id != SP_BUILTIN_TIME) {
    int imm = v.tag == SP_TAG_NIL || v.tag == SP_TAG_BOOL || v.tag == SP_TAG_INT || v.tag == SP_TAG_FLT ||
              v.tag == SP_TAG_SYM;
    sp_raise_cls("ArgumentError", sp_sprintf("comparison of Time with %s failed",
                                             imm ? sp_poly_inspect(v) : sp_poly_class_name(v)));
  }
  return sp_time_cmp(t, (sp_Time *)v.v.p);
}

/* An instance method of Time that has no generated wrapper, with the
   function that emit_value_recv_call and the operators of codegen call.
   Answers 1 and sets *out when it handles the call. */
static int fx_time_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (r.tag != SP_TAG_OBJ || r.cls_id != SP_BUILTIN_TIME) return 0;
  sp_Time *t = (sp_Time *)r.v.p;
  /* utc, gmtime and localtime change the receiver; the get* forms make a
     new Time */
  if (argc == 0 && (FX_IS("utc") || FX_IS("gmtime"))) {
    sp_time_utc_bang(t);
    *out = r;
    return 1;
  }
  if (argc == 0 && FX_IS("getutc")) { *out = sp_box_time(sp_time_utc(t)); return 1; }
  if (argc <= 1 && FX_IS("localtime")) {
    if (argc) sp_time_in_zone_v_bang(t, argv[0], 1); else sp_time_localtime_bang(t);
    *out = r;
    return 1;
  }
  if (argc <= 1 && FX_IS("getlocal")) {
    *out = sp_box_time(argc ? sp_time_in_zone_v(t, argv[0], 1) : sp_time_localtime(t));
    return 1;
  }
  if (argc == 1 && FX_IS("+")) { *out = sp_poly_add(r, argv[0]); return 1; }
  if (argc == 1 && FX_IS("-")) { *out = sp_poly_sub(r, argv[0]); return 1; }
  if (argc == 1 && FX_IS("<=>")) {
    sp_RbVal v = argv[0];
    *out = v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME ? sp_box_int(sp_time_cmp(t, (sp_Time *)v.v.p)) : sp_box_nil();
    return 1;
  }
  if (argc == 1 && (FX_IS("==") || FX_IS("eql?") || FX_IS("!="))) {
    sp_RbVal v = argv[0];
    int eq = v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME && sp_time_cmp(t, (sp_Time *)v.v.p) == 0;
    *out = sp_box_bool(name[0] == '!' ? !eq : eq);
    return 1;
  }
  if (argc == 1 && FX_IS("<")) { *out = sp_box_bool(fx_time_cmp_op(t, argv[0]) < 0); return 1; }
  if (argc == 1 && FX_IS("<=")) { *out = sp_box_bool(fx_time_cmp_op(t, argv[0]) <= 0); return 1; }
  if (argc == 1 && FX_IS(">")) { *out = sp_box_bool(fx_time_cmp_op(t, argv[0]) > 0); return 1; }
  if (argc == 1 && FX_IS(">=")) { *out = sp_box_bool(fx_time_cmp_op(t, argv[0]) >= 0); return 1; }
  /* Comparable#between? and #clamp, with the same operands */
  if (argc == 2 && FX_IS("between?")) {
    *out = sp_box_bool(fx_time_cmp_op(t, argv[0]) >= 0 && fx_time_cmp_op(t, argv[1]) <= 0);
    return 1;
  }
  if (argc == 2 && FX_IS("clamp")) {
    int lo = fx_time_cmp_op(t, argv[0]), hi = fx_time_cmp_op(t, argv[1]);
    if (sp_time_cmp((sp_Time *)argv[0].v.p, (sp_Time *)argv[1].v.p) > 0)
      sp_raise_cls("ArgumentError", "min argument must be less than or equal to max argument");
    *out = lo < 0 ? argv[0] : hi > 0 ? argv[1] : r;
    return 1;
  }
  if (argc == 0 && FX_IS("hash")) { *out = sp_box_int(sp_time_hash(t)); return 1; }
  if (argc == 0 && FX_IS("to_a")) { *out = fx_time_to_a(t); return 1; }
  if (argc == 1 && FX_IS("deconstruct_keys")) {
    *out = sp_box_obj(sp_poly_deconstruct_keys(r, argv[0]), SP_BUILTIN_POLY_POLY_HASH);
    return 1;
  }
  const char *s = NULL;
  if (argc == 0 && FX_IS("iso8601")) s = sp_time_iso8601(t);
  else if (argc == 1 && FX_IS("iso8601")) s = sp_time_iso8601_frac(t, sp_poly_arg_int_chk(argv[0]));
  else if (argc == 0 && FX_IS("httpdate")) s = sp_time_httpdate(t);
  else if (argc == 0 && (FX_IS("rfc2822") || FX_IS("rfc822"))) s = sp_time_rfc2822(t);
  if (!s) return 0;
  *out = sp_box_str_new(sp_str_dup(s));
  return 1;
}

/* A class method of Time. Answers 1 and sets *out when it handles the
   call. */
static int fx_time_class_b(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (k->cls_id >= 0 || strcmp(k->name, "Time")) return 0;
  int is_new = FX_IS("new"), is_utc = FX_IS("utc") || FX_IS("gm");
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
    t = sp_time_parse(sp_poly_arg_str_chk(argv[0]));
  } else if (!is_new && argc == 10) {
    /* sec, min, hour, day, mon, year, wday, yday, isdst, zone */
    int64_t f[6];
    for (int i = 0; i < 6; i++) f[i] = fx_time_field(argv[5 - i], i);
    t = is_utc ? sp_time_new_utc(f[0], f[1], f[2], f[3], f[4], f[5]) : sp_time_new(f[0], f[1], f[2], f[3], f[4], f[5]);
  } else if (argc >= 1 && argc <= 7) {
    *out = sp_box_time(fx_time_civil(is_utc, is_new, argc, argv, has_zone, zone));
    return 1;
  } else return 0;
  /* the instant of now or at, read in the zone of `in:` */
  if (has_zone) {
    SP_GC_ROOT(t);
    t = sp_time_in_zone_v(t, zone, 0);
  }
  *out = sp_box_time(t);
  return 1;
}

/* An instance of a subclass of Time is an object of the program that holds a Time of the runtime in a slot named
   "time" (no @, so instance_variables and inspect skip it), and the methods of Time run on that one, as for a
   subclass of Thread::Queue (fiber.c). */
static int fx_time_sub_base(const FxClass *k) {
  for (const FxClass *s = k->super; s; s = s->super)
    if (s->cls_id < 0 && !strcmp(s->name, "Time")) return 1;
  return 0;
}
static sp_RbVal fx_time_sub_inner(sp_RbVal self) {
  sp_sym slot = sp_sym_intern("time");
  return fx_ivar_defined(self, slot) ? fx_ivar_get(self, slot) : sp_box_nil();
}
/* The Time of runtime inside an instance of a Time subclass, else the value */
static sp_RbVal fx_time_unwrap(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.v.p && fx_is_fx_object(v) && fx_time_sub_base(fx_class_by_id(v.cls_id))) {
    sp_RbVal in = fx_time_sub_inner(v);
    if (in.tag != SP_TAG_NIL) return in;
  }
  return v;
}
static int fx_time_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  /* an instance of a subclass as an argument is the Time inside it */
  sp_RbVal ua[argc > 0 ? argc : 1];
  /* (the positional arguments, a trailing keyword Hash not counted) */
  int npos = argc > 0 && fx_is_hash(argv[argc - 1]) ? argc - 1 : argc;
  for (int i = 0; i < argc; i++) ua[i] = npos == 1 && i == 0 && FX_IS("at") ? fx_time_unwrap(argv[i]) : argv[i];
  argv = ua;
  if (k->cls_id < 0 || k->is_module || !fx_time_sub_base(k)) return fx_time_class_b(k, name, argc, argv, out);
  /* a Time class method on a subclass answers an instance of it (with an initialize of the program, new stays
     with the class's own constructor) */
  if (FX_IS("new") && fx_find_method(k, sp_sym_intern("initialize"))) return 0;
  const FxClass *base = k;
  while (base && !(base->cls_id < 0 && !strcmp(base->name, "Time"))) base = base->super;
  sp_RbVal plain;
  if (!base || !fx_time_class_b(base, name, argc, argv, &plain)) return 0;
  SP_GC_ROOT_RBVAL(plain);
  sp_RbVal obj = fx_new_object((FxClass *)k);
  SP_GC_ROOT_RBVAL(obj);
  fx_ivar_set(obj, sp_sym_intern("time"), plain);
  *out = obj;
  return 1;
}
/* Whether utc, gmtime or localtime would change the zone of the Time inside the instance: CRuby raises for a frozen
   Time only then (a UTC Time takes utc, a local one takes localtime without an argument) */
static int fx_time_would_change(sp_RbVal self, const char *name, int argc, sp_RbVal *argv) {
  sp_RbVal in = fx_time_sub_inner(self);
  if (in.tag == SP_TAG_NIL) return 1;
  SP_GC_ROOT_RBVAL(in);
  sp_RbVal u, z;
  if (!fx_builtin_call(in, "utc?", 0, NULL, NULL, &u)) return 1;
  if (name[0] != 'l') return !sp_poly_truthy(u);
  if (sp_poly_truthy(u)) return 1;
  if (!fx_builtin_call(in, "zone", 0, NULL, NULL, &z)) return 1;
  /* (an offset argument always changes it, the same offset too) */
  return argc > 0 || z.tag == SP_TAG_NIL;
}
/* The argument whose converted form is the answer *out, which then becomes the argument itself */
static int fx_time_arg_of(sp_RbVal *out, int argc, sp_RbVal *argv, sp_RbVal *conv) {
  for (int i = 0; i < argc; i++)
    if (conv[i].v.p == out->v.p && conv[i].v.p != argv[i].v.p) { *out = argv[i]; return 1; }
  return 0;
}
/* A method of Time on an instance of such a subclass: the Time inside answers it, and an answer that is that Time
   is the instance. */
static int fx_time_delegate(sp_RbVal self, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  if (!fx_is_fx_object(self) || !fx_time_sub_base(fx_class_by_id(self.cls_id))) return 0;
  static const char *const names[] = { "+", "-", "<=>", "==", "eql?", "hash", "<", "<=", ">", ">=", "between?", "clamp",
    "year", "month", "mon", "day", "mday", "hour", "min", "sec", "usec", "nsec", "subsec", "wday", "yday", "zone",
    "utc_offset", "gmt_offset", "gmtoff", "utc?", "gmt?", "utc", "gmtime", "localtime", "getutc", "getgm", "getlocal",
    "to_i", "to_f", "to_r", "to_a", "to_s", "inspect", "strftime", "round", "floor", "ceil", "dst?", "isdst",
    "sunday?", "monday?", "tuesday?", "wednesday?", "thursday?", "friday?", "saturday?", "tv_sec", "tv_usec",
    "tv_nsec", "deconstruct_keys", "xmlschema", "iso8601", "ctime", "asctime", NULL };
  int hit = 0;
  for (int i = 0; names[i] && !hit; i++) hit = !strcmp(name, names[i]);
  if (!hit) return 0;
  SP_GC_ROOT_RBVAL(self);
  /* localtime, utc and gmtime change the Time inside, which the frozen instance stands for */
  if ((!strcmp(name, "localtime") || !strcmp(name, "utc") || !strcmp(name, "gmtime")) && sp_gc_is_frozen(self.v.p) &&
      fx_time_would_change(self, name, argc, argv)) {
    sp_RbVal fin = fx_time_sub_inner(self);
    SP_GC_ROOT_RBVAL(fin);
    sp_raise_cls("FrozenError", sp_sprintf("can't modify frozen %s: %s", fx_class_of(self)->name, sp_poly_inspect(fin)));
  }
  sp_RbVal in = fx_time_sub_inner(self);
  if (in.tag == SP_TAG_NIL) return 0;
  SP_GC_ROOT_RBVAL(in);
  sp_RbVal args[argc > 0 ? argc : 1];
  for (int i = 0; i < argc; i++) {
    args[i] = argv[i];
    if (fx_is_fx_object(args[i]) && fx_time_sub_base(fx_class_by_id(args[i].cls_id)))
      args[i] = fx_time_sub_inner(args[i]);
    SP_GC_ROOT_RBVAL(args[i]);
  }
  if (!fx_builtin_call(in, name, argc, args, blk, out)) return 0;
  if (out->tag == SP_TAG_OBJ && out->v.p == in.v.p) *out = self;
  /* an answer that is the Time inside an argument is that argument (clamp's bounds) */
  else if (out->tag == SP_TAG_OBJ && fx_time_arg_of(out, argc, argv, args)) ;
  /* getutc, getgm and getlocal answer an instance of the class of the receiver */
  else if (out->tag == SP_TAG_OBJ && out->cls_id == SP_BUILTIN_TIME && (!strcmp(name, "getutc") || !strcmp(name, "getgm") || !strcmp(name, "getlocal"))) {
    SP_GC_ROOT_RBVAL(*out);
    sp_RbVal obj = fx_new_object(fx_class_by_id(self.cls_id));
    SP_GC_ROOT_RBVAL(obj);
    fx_ivar_set(obj, sp_sym_intern("time"), *out);
    *out = obj;
  }
  return 1;
}
