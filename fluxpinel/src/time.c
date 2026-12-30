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
  int in = sp_PolyPolyHash_has_key(h, k), prec = sp_PolyPolyHash_has_key(h, sp_box_sym(sp_sym_intern("precision")));
  if (h->len != in + prec) return -1;
  if (in) *zone = sp_PolyPolyHash_get(h, k);
  (*argc)--;
  return in;
}

/* The keyword `precision:` of Time.new, the digits after the second that a
   String keeps: 9 without it, and -1 (each digit) for nil or a negative one. */
static int fx_time_precision(int argc, sp_RbVal *argv) {
  if (argc == 0 || !fx_is_hash(argv[argc - 1]) || argv[argc - 1].v.p != L.kwhash) return 9;
  sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(argv[argc - 1]);
  sp_RbVal k = sp_box_sym(sp_sym_intern("precision"));
  if (!sp_PolyPolyHash_has_key(h, k)) return 9;
  sp_RbVal v = sp_PolyPolyHash_get(h, k);
  if (v.tag == SP_TAG_NIL) return -1;
  sp_int n = sp_poly_arg_int_chk(v);
  return n < 0 ? -1 : n > 1000 ? 1000 : (int)n;
}

/* The fraction of a second of str, to prec digits (-1: each), in t, which the
   runtime reads to 9 digits. */
static void fx_time_str_precision(sp_Time *t, const char *str, int prec) {
  const char *dot = strchr(str, '.');
  if (!dot) return;
  int n = (int)strspn(dot + 1, "0123456789");
  if (prec == 0) {
    const char *from = dot;
    while (from > str && from[-1] != ' ' && from[-1] != 'T') from--;
    sp_raise_cls("ArgumentError", sp_sprintf("subsecond expected after dot: %.*s", (int)(dot + 1 + n - from), from));
  }
  if (prec > 0 && n > prec) n = prec;
  while (n > 9 && dot[n] == '0') n--;
  if (n > 27) fx_gap("a Time of more than 27 digits after the second");
  sp_TimeFrac fr = { 0, 0, 0 };
  for (int i = 0; i < 9; i++) fr.ns = fr.ns * 10 + (i < n ? dot[1 + i] - '0' : 0);
  if (n > 9) {
    fr.rd = 1;
    for (int i = 9; i < n; i++) {
      fr.rn = fr.rn * 10 + (dot[1 + i] - '0');
      fr.rd *= 10;
    }
    int64_t a = fr.rd, b = fr.rn;
    while (b) {
      int64_t c = a % b;
      a = b;
      b = c;
    }
    fr.rn /= a;
    fr.rd /= a;
    if (!fr.rn) fr.rd = 0;
  }
  sp_time_frac_set(t, &fr);
}

/* A zone object, as Active Support's TimeZone: any object with the methods
   utc_to_local and local_to_utc. A Time read in one has a fixed offset, and
   its zone name points to the name of an entry here, which tells the object.
   An entry stays for the life of the process. */
typedef struct { sp_RbVal zone; char *name; } FxTimeZone;
static FxTimeZone **fx_time_zones;
static int fx_ntime_zones;

static void fx_time_zones_mark(void) {
  for (int i = 0; i < fx_ntime_zones; i++) sp_mark_rbval(fx_time_zones[i]->zone);
}

static int fx_responds(sp_RbVal v, const char *name) {
  return sp_poly_truthy(fx_respond_to(v, sp_box_sym(sp_sym_intern(name)), sp_box_bool(1)));
}

/* Whether v is a zone object, by the method of the conversion that needs it. */
static int fx_is_zone_obj(sp_RbVal v, const char *method) {
  return fx_is_fx_object(v) && fx_responds(v, method);
}

static const FxTimeZone *fx_time_zone_entry(sp_RbVal zone) {
  for (int i = 0; i < fx_ntime_zones; i++)
    if (fx_time_zones[i]->zone.v.p == zone.v.p) return fx_time_zones[i];
  SP_GC_ROOT_RBVAL(zone);
  const char *name = "";
  if (fx_responds(zone, "name")) {
    sp_RbVal n = fx_send(zone, "name", 0, NULL);
    if (fx_is_string(n)) name = sp_poly_recv_s(n, "name");
    else if (n.tag == SP_TAG_SYM) name = sp_sym_to_s((sp_sym)n.v.i);
  }
  FxTimeZone *e = malloc(sizeof *e);
  if (!e) sp_oom_die();
  e->zone = zone;
  e->name = strdup(name);
  fx_time_zones = realloc(fx_time_zones, sizeof *fx_time_zones * (size_t)(fx_ntime_zones + 1));
  if (!e->name || !fx_time_zones) sp_oom_die();
  fx_time_zones[fx_ntime_zones++] = e;
  return e;
}

/* The zone object of t, or NULL. */
static const FxTimeZone *fx_time_zone_of(const sp_Time *t) {
  if (t->is_utc != 2 || !t->lzn) return NULL;
  for (int i = 0; i < fx_ntime_zones; i++)
    if (fx_time_zones[i]->name == t->lzn) return fx_time_zones[i];
  return NULL;
}

/* The seconds that a zone object answered: of a Time its instant, or with
   wall its fields read as UTC; of another object its to_i. */
static int64_t fx_zone_secs(sp_RbVal v, int wall) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME) {
    const sp_Time *t = (const sp_Time *)v.v.p;
    return t->tv_sec + (wall ? sp_time_utc_offset(t) : 0);
  }
  return sp_poly_arg_int_chk(v.tag == SP_TAG_INT ? v : fx_send(v, "to_i", 0, NULL));
}

static void fx_time_zone_set(sp_Time *t, const FxTimeZone *z, int64_t off) {
  if (off <= -86400 || off >= 86400) sp_raise_cls("ArgumentError", "utc_offset out of range");
  t->is_utc = 2;
  t->utc_off = (int32_t)off;
  t->lzn = z->name;
}

/* The instant t in the zone (a new Time), by its utc_to_local. */
static sp_Time *fx_time_in_zone_obj(const sp_Time *t, sp_RbVal zone) {
  SP_GC_ROOT(t);
  SP_GC_ROOT_RBVAL(zone);
  const FxTimeZone *z = fx_time_zone_entry(zone);
  sp_Time *u = sp_time_utc(t);
  SP_GC_ROOT(u);
  sp_RbVal arg = sp_box_time(sp_time_dup(u));
  SP_GC_ROOT_RBVAL(arg);
  int64_t off = fx_zone_secs(fx_send(zone, "utc_to_local", 1, &arg), 1) - u->tv_sec;
  fx_time_zone_set(u, z, off);
  return u;
}

/* t, whose fields as UTC are a local time of the zone: the instant of them,
   by local_to_utc of the zone. */
static sp_Time *fx_time_of_zone_obj(sp_Time *t, sp_RbVal zone) {
  SP_GC_ROOT(t);
  SP_GC_ROOT_RBVAL(zone);
  const FxTimeZone *z = fx_time_zone_entry(zone);
  sp_RbVal arg = sp_box_time(sp_time_dup(t));
  SP_GC_ROOT_RBVAL(arg);
  int64_t sec = fx_zone_secs(fx_send(zone, "local_to_utc", 1, &arg), 0);
  fx_time_zone_set(t, z, t->tv_sec - sec);
  t->tv_sec = sec;
  return t;
}

/* t in the zone of an argument: a zone object, or what the runtime reads. */
static sp_Time *fx_time_in_zone(const sp_Time *t, sp_RbVal zone, int nil_local) {
  return fx_is_zone_obj(zone, "utc_to_local") ? fx_time_in_zone_obj(t, zone) : sp_time_in_zone_v(t, zone, nil_local);
}

/* What a Time of a zone object answers from the zone: zone, dst?, %Z, and
   the results of arithmetic, which the zone gives an offset of their own. */
static int fx_time_zone_core(sp_RbVal r, const FxTimeZone *z, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  sp_Time *t = (sp_Time *)r.v.p;
  if (argc == 0 && FX_IS("zone")) { *out = z->zone; return 1; }
  SP_GC_ROOT_RBVAL(r);
  /* with no zone given, the Time keeps its own */
  if (argc == 0 && FX_IS("getlocal")) { *out = sp_box_time(fx_time_in_zone_obj(t, z->zone)); return 1; }
  if (argc == 0 && FX_IS("localtime") && !sp_gc_is_frozen(t)) {
    *t = *fx_time_in_zone_obj(t, z->zone);
    *out = r;
    return 1;
  }
  if (argc == 1 && FX_IS("deconstruct_keys")) {
    sp_PolyPolyHash *h = (sp_PolyPolyHash *)sp_poly_deconstruct_keys(r, argv[0]);
    SP_GC_ROOT(h);
    sp_RbVal k = sp_box_sym(sp_sym_intern("zone"));
    if (sp_PolyPolyHash_has_key(h, k)) sp_PolyPolyHash_set(h, k, z->zone);
    *out = sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
    return 1;
  }
  if (argc == 0 && (FX_IS("dst?") || FX_IS("isdst"))) {
    *out = sp_box_bool(fx_responds(z->zone, "dst?") && sp_poly_truthy(fx_send(z->zone, "dst?", 1, &r)));
    return 1;
  }
  if (argc == 1 && FX_IS("strftime") && fx_is_string(argv[0]) && strchr(sp_poly_recv_s(argv[0], name), 'Z')) {
    sp_RbVal ab = fx_responds(z->zone, "abbr") ? fx_send(z->zone, "abbr", 1, &r) : sp_box_str_new(sp_str_dup(z->name));
    SP_GC_ROOT_RBVAL(ab);
    sp_Time *c = sp_time_dup(t);
    SP_GC_ROOT(c);
    c->lzn = fx_is_string(ab) ? sp_poly_recv_s(ab, name) : NULL;
    *out = fx_send(sp_box_time(c), "strftime", 1, argv);
    return 1;
  }
  int time_arg = argc == 1 && argv[0].tag == SP_TAG_OBJ && argv[0].cls_id == SP_BUILTIN_TIME;
  if ((argc == 1 && !time_arg && (FX_IS("+") || FX_IS("-"))) || (argc <= 1 && (FX_IS("round") || FX_IS("floor") || FX_IS("ceil")))) {
    sp_RbVal v = fx_send(sp_box_time(sp_time_utc(t)), name, argc, argv);
    SP_GC_ROOT_RBVAL(v);
    if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME) {
      v = sp_box_time(fx_time_in_zone_obj((const sp_Time *)v.v.p, z->zone));
    }
    *out = v;
    return 1;
  }
  return 0;
}

/* Field i of a civil form, as emit_time_civil_fields reads it: a String
   is its Integer (or a month name for the month), and nil is the default
   of the field. */
static int64_t fx_time_field(sp_RbVal v, int i) {
  if (fx_is_string(v)) {
    const char *s = sp_poly_arg_str_chk(v);
    if (i == 1) return sp_time_month_arg(s);
    /* (Integer() in base 10: an underscore between two digits, blanks around) */
    const char *c = s + strspn(s, " \t\n\v\f\r");
    const int minus = *c == '-';
    if (*c == '-' || *c == '+') c++;
    int64_t n = 0;
    int ok = isdigit((unsigned char)*c) != 0;
    while (isdigit((unsigned char)*c)) {
      if (n < INT64_MAX / 100) n = n * 10 + (*c - '0');
      c++;
      if (*c == '_' && isdigit((unsigned char)c[1])) c++;
    }
    if (minus) n = -n;
    if (!ok || c[strspn(c, " \t\n\v\f\r")]) sp_raise_cls("ArgumentError", sp_sprintf("invalid value for Integer(): %s", sp_poly_inspect(v)));
    return n;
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
  if (has_zone && fx_is_zone_obj(zone, "local_to_utc")) {
    t = sp_time_new_utc(f[0], f[1], f[2], f[3], f[4], f[5]);
    if (fr.ns || fr.rd) sp_time_frac_set(t, &fr);
    return fx_time_of_zone_obj(t, zone);
  }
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
      if (us.tag != SP_TAG_NIL) t = us.tag == SP_TAG_INT ? sp_time_with_usec(t, us.v.i) : sp_time_with_usec_f(t, sp_poly_to_f_with_rational(us));
    }
  }
  /* the nanoseconds of the seconds field, and what is below them */
  if (fr.ns || fr.rd) sp_time_frac_set(t, &fr);
  return t;
}

/* An object of the program as a number of seconds, as CRuby's num_exact
   reads it: its to_r when it has a to_int too, else its to_int. Another
   value is itself. */
static sp_RbVal fx_time_exact(sp_RbVal v) {
  if (!fx_is_fx_object(v) || fx_timesub_of(fx_bsub_unview(v))) return v;
  SP_GC_ROOT_RBVAL(v);
  sp_RbVal n = sp_box_nil();
  if (fx_responds(v, "to_r")) {
    n = fx_send(v, "to_r", 0, NULL);
    SP_GC_ROOT_RBVAL(n);
    if (!fx_responds(v, "to_int")) n = sp_box_nil();
  } else if (fx_responds(v, "to_int")) {
    n = fx_send(v, "to_int", 0, NULL);
    if (n.tag != SP_TAG_INT && n.tag != SP_TAG_BIGINT) n = sp_box_nil();   /* (an Integer alone) */
  }
  if (n.tag != SP_TAG_INT && n.tag != SP_TAG_BIGINT && !sp_poly_is_rat_kind(n))
    sp_raise_cls("TypeError", sp_sprintf("can't convert %s into an exact number", fx_class_of(v)->name));
  return n;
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
  for (int i = 0; i < argc; i++) sp_PolyArray_push(a, i < 2 ? fx_time_exact(argv[i]) : argv[i]);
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
  const FxTimeZone *z = fx_time_zone_of(t);
  sp_PolyArray_push(a, z ? z->zone : sp_box_str_new(sp_str_dup(sp_time_zone(t))));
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

/* The ordering of elements by sort, min and max. A nil from the
   program's <=> ends the comparison, including for two Times. */
static int fx_time_builtin_cmp(sp_RbVal a, sp_RbVal b, sp_int *c, sp_bool *ok) {
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_TIME && a.v.p) {
    FxMethod *m = fx_time_user_cmp(a);
    if (!m) return 0;
    SP_GC_ROOT_RBVAL(a);
    SP_GC_ROOT_RBVAL(b);
    sp_RbVal v = fx_class_cmp_int(fx_invoke(m, a, 1, &b));
    *ok = v.tag == SP_TAG_INT;
    *c = *ok ? v.v.i : 0;
    return 1;
  }
  return fx_kernel_hooks.builtin_cmp && fx_kernel_hooks.builtin_cmp(a, b, c, ok);
}

static int fx_hook_builtin_cmp(sp_RbVal a, sp_RbVal b, sp_int *c, sp_bool *ok) {
  int handled;
  FX_HOOKED(handled = fx_time_builtin_cmp(a, b, c, ok));
  return handled;
}

/* Equality of a Time with a program <=>: returns 0 when this pair is
   already active in an equality comparison, unwinding cleanly on exceptions. */
static int fx_time_eq_cmp(sp_RbVal r, sp_RbVal v, FxMethod *m) {
  if (sp_poly_recur_mark_val(SP_POLY_RECUR_TIME_EQ, r.v.p, v)) return 0;
  SP_GC_ROOT_RBVAL(r);
  SP_GC_ROOT_RBVAL(v);
  int mark = sp_poly_recur_push_val(SP_POLY_RECUR_TIME_EQ, r.v.p, v);
  sp_RbVal c = fx_class_cmp_int(fx_invoke(m, r, 1, &v));
  int recur = sp_poly_recur_stack[mark].hash_next != 0;
  sp_poly_recur_pop(mark);
  return !recur && c.tag == SP_TAG_INT && c.v.i == 0;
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
  const FxTimeZone *z = fx_ntime_zones ? fx_time_zone_of(t) : NULL;
  if (z && fx_time_zone_core(r, z, name, argc, argv, out)) return 1;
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
    if (argc && fx_is_zone_obj(argv[0], "utc_to_local")) {
      SP_GC_ROOT_RBVAL(r);
      *t = *fx_time_in_zone_obj(t, argv[0]);
    } else if (argc) sp_time_in_zone_v_bang(t, argv[0], 1); else sp_time_localtime_bang(t);
    *out = r;
    return 1;
  }
  if (argc <= 1 && FX_IS("getlocal")) {
    fx_timesub_check(r);
    SP_GC_ROOT_RBVAL(r);
    sp_Time *u = argc ? fx_time_in_zone(t, argv[0], 1) : sp_time_localtime(t);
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
    else {
      FxMethod *cm = fx_time_user_cmp(r);
      eq = cm ? fx_time_eq_cmp(r, v, cm) : fx_time_order(r, v, &none) == 0 && !none;
    }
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
  int prec = is_new ? fx_time_precision(argc, argv) : -1;
  int has_zone = fx_time_in(&argc, argv, &zone);
  if (has_zone < 0 && is_new) {
    sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(argv[argc - 1]);
    for (sp_int i = 0; i < SP_HLEN(h); i++) {
      sp_RbVal key = h->keys[h->order[i]];
      if (key.tag != SP_TAG_SYM || (strcmp(sp_sym_to_s((sp_sym)key.v.i), "in") && strcmp(sp_sym_to_s((sp_sym)key.v.i), "precision")))
        sp_raise_cls("ArgumentError", sp_sprintf("unknown keyword: %s", sp_poly_inspect(key)));
    }
  }
  if (has_zone < 0 || (has_zone && !is_new && !FX_IS("now") && !FX_IS("at"))) return 0;
  if (has_zone && is_new && argc == 7 && zone.tag != SP_TAG_NIL) {
    if (argv[6].tag != SP_TAG_NIL)
      sp_raise_cls("ArgumentError", "timezone argument given as positional and keyword arguments");
    argc = 6;
  }
  sp_Time *t;
  if ((FX_IS("now") || is_new) && argc == 0) t = sp_time_now();
  else if (FX_IS("now")) return 0;
  else if (FX_IS("at")) {
    if (argc < 1 || argc > 3) return 0;
    t = fx_time_at(argc, argv);
  } else if (is_new && argc == 1 && fx_is_string(argv[0])) {
    /* the zone of `in:` is for a String that has none */
    const char *str = sp_poly_arg_str_chk(argv[0]);
    if (sp_time_str_has_zone(str, 9)) zone = sp_box_nil();
    int utc = 0;
    int zobj = fx_is_zone_obj(zone, "local_to_utc");
    int64_t off = zone.tag == SP_TAG_NIL || zobj ? 0 : sp_time_zone_val_off(zone, &utc);
    t = sp_time_parse_in(str, zobj || utc ? 1 : zone.tag == SP_TAG_NIL ? 0 : 2, off, 9);
    if (prec != 9) {
      SP_GC_ROOT(t);
      fx_time_str_precision(t, str, prec);
    }
    if (zobj) t = fx_time_of_zone_obj(t, zone);
    has_zone = 0;
  } else if (!is_new && argc == 10) {
    /* sec, min, hour, day, mon, year, wday, yday, isdst, zone */
    int64_t f[6];
    sp_TimeFrac fr = { 0, 0, 0 };
    for (int i = 0; i < 6; i++)
      f[i] = i == 5 && !fx_is_string(argv[0]) ? sp_poly_time_sec_split(argv[0], &fr) : fx_time_field(argv[5 - i], i);
    t = is_utc ? sp_time_new_utc(f[0], f[1], f[2], f[3], f[4], f[5]) : sp_time_new_dst(f[0], f[1], f[2], f[3], f[4], f[5], sp_poly_truthy(argv[8]));
    if (fr.ns || fr.rd) sp_time_frac_set(t, &fr);
  } else if (argc >= 1 && argc <= 7) {
    t = fx_time_civil(is_utc, is_new, argc, argv, has_zone, zone);
    *out = is_sub ? fx_timesub_wrap((FxClass *)k, t) : sp_box_time(t);
    return 1;
  } else return 0;
  /* the instant of now or at, read in the zone of `in:` */
  if (has_zone) {
    SP_GC_ROOT(t);
    t = fx_time_in_zone(t, zone, 0);
  }
  *out = is_sub ? fx_timesub_wrap((FxClass *)k, t) : sp_box_time(t);
  return 1;
}
