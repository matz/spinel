/* struct.c -- Struct, Data and anonymous classes.

   spinel compiles Struct.new and Data.define to a class of the program.
   Fluxpinel makes a FxClass for each one at run time: a record class. The
   class carries its members, and an instance keeps each member in a slot
   whose name has no @, so instance_variables does not list it. An
   accessor is an attr method on that slot, so a def of the program can
   replace it and call super.

   Class.new and Module.new make an anonymous class or module. Like a
   record class, it takes the name of the first constant that holds it
   (fx_const_set). */

#include "fluxpinel.h"

#define FX_IS(s) (!strcmp(name, (s)))
#define FX_STOP() do { if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; } } while (0)

static int fx_const_path_p(const char *s);

/* The record class that k is or inherits from, or NULL. */
static const FxClass *fx_record_of(const FxClass *k) {
  for (; k; k = k->super)
    if (k->record) return k;
  return NULL;
}

/* A Struct or a Data of the kernel (sp_ext_record_of): its members are
   fields of a C struct, which the thunks of the record read and store. */
#ifdef FX_EXT_RECORD
static const sp_ext_record *fx_ext_record(const FxClass *k) { return (const sp_ext_record *)k->ext_rec; }
#endif

/* The record class of the object r, of the walker or of the kernel, or
   NULL. */
static const FxClass *fx_record_class(sp_RbVal r) {
  if (fx_is_fx_object(r)) return fx_record_of(fx_class_of(r));
#ifdef FX_EXT_RECORD
  if (fx_is_kernel_object(r)) {
    const FxClass *k = fx_class_by_id(r.cls_id);
    return k && k->ext_rec ? k : NULL;
  }
#endif
  return NULL;
}

/* FX_REC_STRUCT or FX_REC_DATA of a record class. */
static int fx_record_kind(const FxClass *rk) {
#ifdef FX_EXT_RECORD
  if (rk->ext_rec) return fx_ext_record(rk)->data ? FX_REC_DATA : FX_REC_STRUCT;
#endif
  return rk->record;
}

static FxClass *fx_class_anon(int is_module, FxClass *super, FxClass *lexical) {
  FxClass *k = fx_class_new(NULL, is_module, super, lexical);
  k->by_program = 1;
  fx_class_set_name(k, fx_name_dup(sp_sprintf("#<%s:0x%016llx>", is_module ? "Module" : "Class",
                                            (unsigned long long)(uintptr_t)k)));
  k->anon = 1;
  return k;
}

static int fx_rec_index(const FxClass *rk, sp_sym s) {
  for (int i = 0; i < rk->nmembers; i++)
    if (rk->members[i] == s) return i;
  return -1;
}

static __attribute__((noreturn)) void fx_raise_frozen(sp_RbVal self);

static sp_RbVal fx_rec_get(sp_RbVal o, const FxClass *rk, int i) {
#ifdef FX_EXT_RECORD
  if (rk->ext_rec) return fx_ext_record(rk)->members[i].get(o, 0, NULL);
#endif
  return fx_ivar_get(o, rk->members[i]);
}

static void fx_rec_set(sp_RbVal o, const FxClass *rk, int i, sp_RbVal v) {
#ifdef FX_EXT_RECORD
  if (rk->ext_rec) {
    if (sp_gc_is_frozen(o.v.p)) fx_raise_frozen(o);
    fx_ext_record(rk)->members[i].set(o, 1, &v);
    return;
  }
#endif
  fx_ivar_set(o, rk->members[i], v);
}

/* ":a, :b", or "a, b" without the colons, for the messages of CRuby. */
static const char *fx_rec_names(sp_PolyArray *names, int colon) {
  sp_String *b = sp_String_new("");
  SP_GC_ROOT(b);
  for (sp_int i = 0; i < names->len; i++) {
    if (i) sp_String_append(b, ", ");
    if (colon) sp_String_append(b, ":");
    sp_String_append(b, sp_sym_to_s((sp_sym)names->data[i].v.i));
  }
  return sp_str_dup(sp_String_cstr(b));
}

/* ---- the record classes ---- */

static void fx_only_keyword(sp_PolyPolyHash *kw, sp_RbVal fk);   /* object.c */

/* Struct.new(:a, :b, keyword_init: true) { body } and Data.define(:a, :b). */
static FxClass *fx_record_define(FxFrame *f, int kind, FxClass *super, int argc, sp_RbVal *argv, const FxBlock *blk) {
  int kw_init = 0;
  if (argc > 0 && fx_is_kwhash(argv[argc - 1])) {
    sp_RbVal key = sp_box_sym(sp_sym_intern("keyword_init"));
    if (kind == FX_REC_STRUCT) fx_only_keyword(sp_poly_as_poly_poly_hash(argv[argc - 1]), key);
    sp_RbVal ki = fx_send(argv[--argc], "[]", 1, &key);
    if (kind == FX_REC_STRUCT && ki.tag != SP_TAG_NIL) kw_init = sp_poly_truthy(ki) ? 1 : -1;
  }
  int anon = 0;
  if (kind == FX_REC_STRUCT && argc > 0 && argv[0].tag == SP_TAG_NIL) {
    argv++;
    argc--;
    anon = 1;
  }
  /* Struct.new("Name", :a): the class is the constant Name of the receiver */
  sp_RbVal cname = sp_box_nil();
  SP_GC_ROOT_RBVAL(cname);
  if (kind == FX_REC_STRUCT && !anon && argc > 0 && argv[0].tag != SP_TAG_SYM) {
    cname = fx_is_string(argv[0]) ? argv[0] : fx_to_str_arg(argv[0]);
    if (!fx_is_string(cname))
      sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into String", sp_poly_class_name(cname)));
    argv++;
    argc--;
  }
  sp_sym *members = malloc(sizeof *members * (size_t)(argc > 0 ? argc : 1));
  for (int i = 0; i < argc; i++) {
    sp_RbVal a = argv[i];
    if (a.tag == SP_TAG_SYM) members[i] = (sp_sym)a.v.i;
    else if (fx_is_string(a)) members[i] = sp_sym_intern(sp_poly_recv_s(a, "new"));
    else sp_raise_cls("TypeError", sp_sprintf("%s is not a symbol nor a string", sp_poly_inspect(a)));
    for (int j = 0; j < i; j++)
      if (members[j] == members[i])
        sp_raise_cls("ArgumentError", sp_sprintf("duplicate member: %s", sp_sym_to_s(members[i])));
  }
  const char *cn = cname.tag == SP_TAG_NIL ? NULL : sp_poly_recv_s(cname, "new");
  if (cn && (strlen(cn) != sp_str_byte_len(cn) || strchr(cn, ':') || !fx_const_path_p(cn))) {
    const char *msg = sp_str_concat3(SPL("identifier "), cn, SPL(" needs to be constant"));
    SP_GC_ROOT_STR(msg);
    free(members);
    sp_raise_cls("NameError", sp_exc_msg_given(msg));
  }
  if (cn && super->frozen) {
    free(members);
    fx_raise_frozen(fx_class_box(super));
  }
  FxClass *k = fx_class_anon(0, super, f ? f->cref : L.object);
  sp_RbVal kv = fx_class_box(k);
  SP_GC_ROOT_RBVAL(kv);
  if (cn) {
    fx_const_set(super, sp_sym_intern(cn), kv);
    fx_const_added(super, sp_sym_intern(cn), kv);
  }
  FxMethod *hook = super->cls_id >= 0 ? fx_find_smethod(super, sp_sym_intern("inherited")) : NULL;
  if (hook) fx_invoke(hook, fx_class_box(super), 1, &kv);
  k->record = kind;
  k->keyword_init = kw_init;
  k->members = members;
  k->nmembers = argc;
  for (int i = 0; i < argc; i++) {
    fx_define_method(k, fx_method_new(FX_M_READER, members[i], NULL, members[i], k), 0);
    if (kind == FX_REC_STRUCT)
      fx_define_method(k, fx_method_new(FX_M_WRITER, sp_sym_intern(sp_sprintf("%s=", sp_sym_to_s(members[i]))),
                                            NULL, members[i], k), 0);
  }
  if (blk) fx_yield_under(blk, kv, k, 1, &kv);
  return k;
}

/* Data.new takes its members as keywords: the positional form becomes a
   keyword Hash before initialize. */
static sp_RbVal fx_data_keywords(const FxClass *rk, int argc, sp_RbVal *argv) {
  if (argc > rk->nmembers)
    sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0..%d)", argc, rk->nmembers));
  sp_PolyPolyHash *h = sp_PolyPolyHash_new();
  SP_GC_ROOT(h);
  for (int i = 0; i < argc; i++) sp_PolyPolyHash_set(h, sp_box_sym(rk->members[i]), argv[i]);
  return sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
}

/* k.new(*args) and k[*args] for a record class k. */
static sp_RbVal fx_record_new(FxClass *k, int argc, sp_RbVal *argv, const FxBlock *blk) {
  const FxClass *rk = fx_record_of(k);
  sp_RbVal obj = fx_new_object(k), kw = sp_box_nil();
  SP_GC_ROOT_RBVAL(obj);
  SP_GC_ROOT_RBVAL(kw);
  for (int i = 0; i < rk->nmembers; i++) fx_rec_set(obj, rk, i, sp_box_nil());
  if (rk->record == FX_REC_DATA && !(argc == 1 && fx_is_kwhash(argv[0]))) {
    if (argc > 0 && fx_is_kwhash(argv[argc - 1])) fx_gap("Data.new with positional and keyword arguments");
    kw = fx_data_keywords(rk, argc, argv);
    argc = 1;
    argv = &kw;
    L.kwhash = kw.v.p;
  }
  FxMethod *init = fx_find_method(k, sp_sym_intern("initialize"));
  if (init) fx_invoke_b(init, obj, argc, argv, blk);
  else fx_record_init(obj, argc, argv);
  return obj;
}

/* k.allocate for a record class k: each member is nil, and initialize does
   not run. */
static sp_RbVal fx_record_allocate(FxClass *k, int argc) {
  if (argc != 0) fx_arity_error(argc, 0, 0, 0);
  const FxClass *rk = fx_record_of(k);
  sp_RbVal obj = fx_new_object(k);
  SP_GC_ROOT_RBVAL(obj);
  for (int i = 0; i < rk->nmembers; i++) fx_rec_set(obj, rk, i, sp_box_nil());
  return obj;
}

/* The member that a Symbol, a String or an index names, or -1. It raises
   for no key. */
static int fx_record_find(const FxClass *rk, sp_RbVal key) {
  if (key.tag == SP_TAG_SYM) return fx_rec_index(rk, (sp_sym)key.v.i);
  if (fx_is_string(key)) return fx_rec_index(rk, sp_sym_intern(sp_poly_recv_s(key, "[]")));
  if (key.tag != SP_TAG_INT) return -1;
  sp_int i = key.v.i < 0 ? key.v.i + rk->nmembers : key.v.i;
  return i >= 0 && i < rk->nmembers ? (int)i : -1;
}

/* The member that a keyword names: a Symbol or a String, or for a Struct
   an index, converted as CRuby's rb_struct_pos converts it (a Float
   truncates, an object answers to_int). -1 for none; *shown is the key as
   an unknown keyword names it. */
static int fx_record_kw_index(const FxClass *rk, sp_RbVal key, sp_RbVal *shown) {
  *shown = key;
  if (key.tag == SP_TAG_SYM || fx_is_string(key)) return fx_record_find(rk, key);
  if (fx_record_kind(rk) == FX_REC_DATA)
    sp_raise_cls("TypeError", sp_sprintf("%s is not a symbol nor a string", sp_poly_inspect(key)));
  if (key.tag == SP_TAG_FLT) key = sp_box_int((sp_int)key.v.f);
  else if (key.tag == SP_TAG_NIL) sp_raise_cls("TypeError", "no implicit conversion from nil to integer");
  else if (key.tag == SP_TAG_BOOL)
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Integer", key.v.b ? "true" : "false"));
  else if (fx_is_fx_object(key) && fx_find_method(fx_lookup_class(key), sp_sym_intern("to_int")))
    key = fx_send(key, "to_int", 0, NULL);
  if (key.tag != SP_TAG_INT)
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Integer", sp_poly_class_name(key)));
  *shown = key;
  return fx_record_find(rk, key);
}

/* Sets the members that a keyword Hash names. Answers the keys that name
   no member, which the caller reports after the missing ones. */
static sp_PolyArray *fx_record_keywords(sp_RbVal self, const FxClass *rk, sp_RbVal hv, int *seen) {
  sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(hv);
  SP_GC_ROOT(h);
  sp_PolyArray *unknown = sp_PolyArray_new();
  SP_GC_ROOT(unknown);
  for (sp_int j = 0; j < SP_HLEN(h); j++) {
    sp_int slot = h->order[j];
    sp_RbVal shown;
    int i = fx_record_kw_index(rk, h->keys[slot], &shown);
    if (i < 0) { sp_PolyArray_push(unknown, shown); continue; }
    fx_rec_set(self, rk, i, h->vals[slot]);
    if (seen) seen[i] = 1;
  }
  return unknown;
}

/* unknown keywords: z, w (a Struct) or unknown keyword: :z (a Data) */
static void fx_record_unknown(const FxClass *rk, sp_PolyArray *unknown) {
  SP_GC_ROOT(unknown);
  if (!unknown->len) return;
  sp_String *b = sp_String_new("");
  SP_GC_ROOT(b);
  for (sp_int i = 0; i < unknown->len; i++) {
    sp_RbVal k = unknown->data[i];
    if (i) sp_String_append(b, ", ");
    sp_String_append(b, rk->record == FX_REC_DATA ? sp_poly_inspect(k)
                        : k.tag == SP_TAG_SYM ? sp_sym_to_s((sp_sym)k.v.i) : sp_poly_to_s(k));
  }
  if (rk->record == FX_REC_STRUCT) sp_raise_cls("ArgumentError", sp_sprintf("unknown keywords: %s", b->data));
  sp_raise_cls("ArgumentError", sp_sprintf("unknown keyword%s: %s", unknown->len > 1 ? "s" : "", b->data));
}

/* The builtin initialize of a Struct or a Data, also for super. */
static void fx_record_init(sp_RbVal self, int argc, sp_RbVal *argv) {
  SP_GC_ROOT_RBVAL(self);
  const FxClass *rk = fx_record_of(fx_class_of(self));
  int kw = argc > 0 && fx_is_kwhash(argv[argc - 1]);
  if (rk->record == FX_REC_DATA) {
    if (argc > (kw ? 1 : 0))
      sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0)", argc - kw));
    int seen[rk->nmembers ? rk->nmembers : 1];
    memset(seen, 0, sizeof seen);
    sp_PolyArray *unknown = kw ? fx_record_keywords(self, rk, argv[0], seen) : sp_PolyArray_new();
    SP_GC_ROOT(unknown);
    /* a missing keyword is reported before an unknown one */
    sp_PolyArray *missing = sp_PolyArray_new();
    SP_GC_ROOT(missing);
    for (int i = 0; i < rk->nmembers; i++)
      if (!seen[i]) sp_PolyArray_push(missing, sp_box_sym(rk->members[i]));
    if (missing->len)
      sp_raise_cls("ArgumentError", sp_sprintf("missing keyword%s: %s", missing->len > 1 ? "s" : "",
                                               fx_rec_names(missing, 1)));
    fx_record_unknown(rk, unknown);
    sp_gc_freeze(self.v.p);
    return;
  }
  /* a Struct takes keywords with keyword_init: true, or keywords alone
     when keyword_init is not given */
  if (rk->keyword_init == 1 || (rk->keyword_init == 0 && kw && argc == 1)) {
    if (argc > 1 || (argc == 1 && !kw))
      sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0)", argc));
    int seen[rk->nmembers ? rk->nmembers : 1];
    memset(seen, 0, sizeof seen);
    if (argc == 1) fx_record_unknown(rk, fx_record_keywords(self, rk, argv[0], seen));
    for (int i = 0; i < rk->nmembers; i++)
      if (!seen[i]) fx_rec_set(self, rk, i, sp_box_nil());
    return;
  }
  if (argc > rk->nmembers) sp_raise_cls("ArgumentError", "struct size differs");
  /* a member with no argument is nil, also in a second initialize */
  for (int i = 0; i < rk->nmembers; i++) fx_rec_set(self, rk, i, i < argc ? argv[i] : sp_box_nil());
}

/* Whether s is a constant path ("Foo", "::Foo::Bar", "Ä"): each name
   between "::" starts with an uppercase letter and goes on with letters,
   digits and underscores. */
static int fx_const_path_p(const char *s) {
  if (!strncmp(s, "::", 2)) s += 2;
  for (;;) {
    uint32_t cp;
    int n = sp_utf8_decode(s, &cp);
    if (!(cp >= 'A' && cp <= 'Z') && !(cp >= 0x80 && sp_uc_tolower(cp) != cp)) return 0;
    s += n;
    while ((*s >= 'A' && *s <= 'Z') || (*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9') || *s == '_' ||
           (unsigned char)*s >= 0x80)
      s++;
    if (!*s) return 1;
    if (strncmp(s, "::", 2)) return 0;
    s += 2;
  }
}

/* Whether k is a class of the program below Struct and not a record class
   itself: its builtin ancestor is Struct. */
static int fx_struct_sub_p(const FxClass *k) {
  if (k->cls_id < 0) return 0;
  const FxClass *s = k->super;
  while (s && s->cls_id >= 0 && !s->record) s = s->super;
  return s && s->cls_id < 0 && !strcmp(s->name, "Struct");
}

/* The classes that cannot have a subclass */
static void fx_check_super(const FxClass *super) {
  if (super->cls_id < 0 && !strcmp(super->name, "Class")) sp_raise_cls("TypeError", "can't make subclass of Class");
  if (super->singleton) sp_raise_cls("TypeError", "can't make subclass of singleton class");
}

/* Class.new, Module.new, Struct.new, Data.define, and new, [] and members
   of a record class. */
static int fx_struct_class(FxFrame *f, FxClass *k, const char *name, int argc, sp_RbVal *argv,
                             const FxBlock *blk, sp_RbVal *out) {
  if (k->anon && !k->tmpname && argc == 0 && FX_IS("name")) { *out = sp_box_nil(); return 1; }
  if (FX_IS("set_temporary_name")) {
    if (argc != 1) fx_arity_error(argc, 1, 0, 0);
    if (!k->anon) sp_raise_cls("RuntimeError", "can't change permanent name");
    if (argv[0].tag == SP_TAG_NIL) {
      fx_class_set_name(k, fx_name_dup(sp_sprintf("#<%s:0x%016llx>",
                                                k->mod_class ? k->mod_class->name : k->is_module ? "Module" : "Class",
                                                (unsigned long long)(uintptr_t)k)));
      k->tmpname = 0;
    } else {
      sp_RbVal s = fx_is_string(argv[0]) ? argv[0] : fx_to_str_arg(argv[0]);
      if (!fx_is_string(s))
        sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into String", sp_poly_class_name(s)));
      const char *tn = sp_poly_recv_s(s, name);
      if (!*tn) sp_raise_cls("ArgumentError", "empty class/module name");
      if (fx_const_path_p(tn))
        sp_raise_cls("ArgumentError", "the temporary name must not be a constant path to avoid confusion");
      /* a to_str that assigned the class to a constant leaves the name
         temporary, as in CRuby */
      fx_class_set_name(k, fx_name_dup(tn));
      k->anon = 1;
      k->tmpname = 1;
    }
    fx_name_nested(k);
    *out = fx_class_box(k);
    return 1;
  }
  if (k->cls_id < 0) {
    int cls = !strcmp(k->name, "Class"), mod = !strcmp(k->name, "Module");
    if ((cls || mod) && FX_IS("new")) {
      FxClass *super = NULL;
      if (cls) {
        super = argc >= 1 ? fx_class_value(argv[0]) : L.object;
        if (!super || super->is_module)
          sp_raise_cls("TypeError", sp_sprintf("superclass must be an instance of Class (given an instance of %s)",
                                               super ? "Module" : fx_class_of(argv[0])->name));
        /* (an instance of a subclass of a builtin class that has none here is a gap at its new, as after a class
           statement) */
        fx_check_super(super);
        /* (Binding has no new) */
        if (super->cls_id < 0 && !strcmp(super->name, "Binding")) fx_gap("Class.new with the builtin superclass Binding");
      }
      FxClass *c = fx_class_anon(mod, super, f ? f->cref : L.object);
      sp_RbVal cv = fx_class_box(c);
      SP_GC_ROOT_RBVAL(cv);
      FxMethod *hook = super ? fx_find_smethod(super, sp_sym_intern("inherited")) : NULL;
      if (hook) fx_invoke(hook, fx_class_box(super), 1, &cv);
      if (blk) fx_yield_under(blk, cv, c, 1, &cv);
      *out = cv;
      return 1;
    }
    if ((!strcmp(k->name, "Struct") && FX_IS("new")) || (!strcmp(k->name, "Data") && FX_IS("define"))) {
      FxClass *c = fx_record_define(f, k->name[0] == 'D' ? FX_REC_DATA : FX_REC_STRUCT, k, argc, argv, blk);
      *out = fx_class_box(c);
      return 1;
    }
    return 0;
  }
  const FxClass *rk = fx_record_of(k);
  /* Opts.new(:a, :b) of a class Opts < Struct defines a record class
     whose superclass is Opts */
  if (!rk && FX_IS("new") && !k->is_module && fx_struct_sub_p(k)) {
    FxClass *c = fx_record_define(f, FX_REC_STRUCT, k, argc, argv, blk);
    *out = fx_class_box(c);
    return 1;
  }
  /* a record class of the kernel: new is a row of its table, or a gap */
  if (!rk && k->ext_rec && FX_IS("members") && argc == 0) rk = k;
  if (!rk) return 0;
  if (FX_IS("new") || FX_IS("[]")) { *out = fx_record_new(k, argc, argv, blk); return 1; }
  if (FX_IS("allocate")) { *out = fx_record_allocate(k, argc); return 1; }
  if (FX_IS("members") && argc == 0) {
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    for (int i = 0; i < rk->nmembers; i++) sp_PolyArray_push(a, sp_box_sym(rk->members[i]));
    *out = sp_box_poly_array(a);
    return 1;
  }
  if (FX_IS("keyword_init?") && argc == 0 && rk->record == FX_REC_STRUCT) {
    *out = rk->keyword_init == 0 ? sp_box_nil() : sp_box_bool(rk->keyword_init == 1);
    return 1;
  }
  if (FX_IS("inspect") && argc == 0 && rk == k && k->keyword_init == 1) {
    *out = fx_re_str(sp_sprintf("%s(keyword_init: true)", k->name));
    return 1;
  }
  return 0;
}

/* ---- the instances ---- */

/* #<struct Point x=1, y=2> and #<data Point x=1>, with no name for an
   anonymous class. */
static const char *fx_record_inspect(sp_RbVal self) {
  SP_GC_ROOT_RBVAL(self);
  const FxClass *k = fx_class_of(self), *rk = fx_record_of(k);
  const char *kind = rk->record == FX_REC_DATA ? "data" : "struct";
  if (sp_poly_recur_seen(SP_POLY_RECUR_INSPECT, self.v.p, NULL))
    return sp_sprintf("#<%s %s:...>", kind, k->anon ? "" : k->name);
  int mark = sp_poly_recur_push(SP_POLY_RECUR_INSPECT, self.v.p, NULL);
  sp_String *b = sp_String_new(sp_sprintf("#<%s ", kind));
  SP_GC_ROOT(b);
  if (!k->anon) sp_String_append(b, k->name);
  for (int i = 0; i < rk->nmembers; i++) {
    sp_String_append(b, i ? ", " : k->anon ? "" : " ");
    /* a member that is not a plain identifier shows as a Symbol (:verbose?) */
    const char *m = sp_sym_to_s(rk->members[i]);
    int plain = isalpha((unsigned char)m[0]) || m[0] == '_' || (unsigned char)m[0] >= 0x80;
    for (const char *q = m; *q && plain; q++) plain = isalnum((unsigned char)*q) || *q == '_' || (unsigned char)*q >= 0x80;
    sp_String_append(b, plain ? m : sp_poly_inspect(sp_box_sym(rk->members[i])));
    sp_String_append(b, "=");
    sp_String_append(b, sp_poly_inspect(fx_rec_get(self, rk, i)));
  }
  sp_String_append(b, ">");
  sp_poly_recur_pop(mark);
  return sp_str_dup(sp_String_cstr(b));
}

/* The member that s[key] names: an index, a Symbol or a String. */
static int fx_record_key(const FxClass *rk, sp_RbVal key) {
  if (key.tag == SP_TAG_INT) {
    sp_int i = key.v.i, n = rk->nmembers;
    if (i < -n)
      sp_raise_cls("IndexError", sp_sprintf("offset %lld too small for struct(size:%d)", (long long)i, rk->nmembers));
    if (i >= n)
      sp_raise_cls("IndexError", sp_sprintf("offset %lld too large for struct(size:%d)", (long long)i, rk->nmembers));
    return (int)(i < 0 ? i + n : i);
  }
  const char *s = key.tag == SP_TAG_SYM ? sp_sym_to_s((sp_sym)key.v.i) : fx_is_string(key) ? sp_poly_recv_s(key, "[]")
                                                                                          : NULL;
  if (!s) sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Integer", sp_poly_class_name(key)));
  int i = fx_rec_index(rk, sp_sym_intern(s));
  if (i < 0) sp_raise_cls("NameError", sp_sprintf("no member '%s' in struct", s));
  return i;
}

static sp_PolyArray *fx_record_values(sp_RbVal self, const FxClass *rk) {
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (int i = 0; i < rk->nmembers; i++) sp_PolyArray_push(a, fx_rec_get(self, rk, i));
  return a;
}

/* The methods of Enumerable that a Struct answers through its values. */
static int fx_record_enum(const char *name) {
  static const char *const names[] = { "select", "filter", "reject", "map", "collect", "flat_map", "filter_map",
                                       "find", "detect", "count", "any?", "all?", "none?", "one?", "sum", "min",
                                       "max", "sort", "sort_by", "min_by", "max_by", "each_with_index",
                                       "each_with_object", "inject", "reduce", "include?", "member?", "zip",
                                       "first", "take", "drop", "group_by", "partition", "tally", "find_index",
                                       "entries", "each_slice", "each_cons", "take_while", "drop_while", "uniq",
                                       "minmax", "to_set", NULL };
  for (int i = 0; names[i]; i++)
    if (!strcmp(names[i], name)) return 1;
  return 0;
}

/* The size of the Enumerator that each and each_pair answer: the members. */
static sp_RbVal fx_record_size_step(void *ctx, int argc, sp_RbVal *argv) {
  (void)argc; (void)argv;
  return sp_box_int((sp_int)(intptr_t)ctx);
}

static int fx_record_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                            sp_RbVal *out) {
  const FxClass *rk = fx_record_class(r);
  if (!rk) return 0;
  SP_GC_ROOT_RBVAL(r);
  int data = fx_record_kind(rk) == FX_REC_DATA;
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  if (!data && !blk && argc == 0 && fx_enum_over(r, name, out)) return 1;
  if (argc == 0 && FX_IS("members")) {
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    for (int i = 0; i < rk->nmembers; i++) sp_PolyArray_push(a, sp_box_sym(rk->members[i]));
    *out = sp_box_poly_array(a);
    return 1;
  }
  /* (the kernel writes the text of its own object) */
  if (argc == 0 && !rk->ext_rec && (FX_IS("inspect") || FX_IS("to_s"))) {
    *out = fx_re_str(fx_record_inspect(r));
    return 1;
  }
  if (argc == 0 && (FX_IS("deconstruct") || (!data && (FX_IS("to_a") || FX_IS("values"))))) {
    *out = sp_box_poly_array(fx_record_values(r, rk));
    return 1;
  }
  if (argc == 0 && FX_IS("to_h")) {
    sp_PolyPolyHash *h = sp_PolyPolyHash_new();
    SP_GC_ROOT(h);
    for (int i = 0; i < rk->nmembers; i++) {
      v = fx_rec_get(r, rk, i);
      if (!blk) { sp_PolyPolyHash_set(h, sp_box_sym(rk->members[i]), v); continue; }
      sp_RbVal pair = fx_y2(blk, sp_box_sym(rk->members[i]), v);
      FX_STOP();
      pair = fx_to_h_pair(pair, -1);
      sp_PolyPolyHash_set(h, sp_poly_arr_get(pair, 0), sp_poly_arr_get(pair, 1));
    }
    *out = sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
    return 1;
  }
  if (argc == 1 && FX_IS("deconstruct_keys")) {
    sp_PolyPolyHash *h = sp_PolyPolyHash_new();
    SP_GC_ROOT(h);
    if (argv[0].tag == SP_TAG_NIL) {
      for (int i = 0; i < rk->nmembers; i++) sp_PolyPolyHash_set(h, sp_box_sym(rk->members[i]), fx_rec_get(r, rk, i));
    } else if (fx_is_array(argv[0])) {
      /* more keys than members answer {} */
      for (sp_int j = 0; sp_poly_length(argv[0]) <= rk->nmembers && j < sp_poly_length(argv[0]); j++) {
        sp_RbVal key = sp_poly_arr_get(argv[0], j);
        sp_RbVal shown;
        int i = data ? fx_record_kw_index(rk, key, &shown) : fx_record_find(rk, key);
        if (i < 0) break;
        sp_PolyPolyHash_set(h, key, fx_rec_get(r, rk, i));
      }
    } else {
      sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Array or nil)", sp_poly_class_name(argv[0])));
    }
    *out = sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
    return 1;
  }
  /* == and eql?: the same class, and members that are == or eql?. A pair met
     again inside its own == is equal, as in CRuby; eql? of the members keeps
     such a record itself (sp_poly_eql), and is not the == of the pair */
  if (argc == 1 && (FX_IS("==") || FX_IS("eql?") || FX_IS("!="))) {
    sp_RbVal o = argv[0];
    int eq = r.v.p == o.v.p, eql = FX_IS("eql?");
    if (!eq && fx_record_class(o) && fx_class_of(o) == fx_class_of(r) &&
        !(eq = !eql && sp_poly_recur_seen(SP_POLY_RECUR_REC_EQ, r.v.p, o.v.p))) {
      eq = 1;
      int mark = eql ? -1 : sp_poly_recur_push(SP_POLY_RECUR_REC_EQ, r.v.p, o.v.p);
      for (int i = 0; i < rk->nmembers && eq; i++) {
        v = fx_rec_get(o, rk, i);
        sp_RbVal w = fx_rec_get(r, rk, i);
        /* Ruby skips the member comparison for identical values. */
        if (w.tag == v.tag && w.cls_id == v.cls_id && w.v.i == v.v.i && !(w.tag == SP_TAG_FLT && isnan(w.v.f))) continue;
        eq = eql ? sp_poly_eql(w, v) : (w.tag == SP_TAG_CLASS && sp_poly_equal(w, v)) || sp_poly_truthy(fx_send(w, "==", 1, &v));
      }
      if (!eql) sp_poly_recur_pop(mark);
    }
    *out = sp_box_bool(name[0] == '!' ? !eq : eq);
    return 1;
  }
  if (argc == 0 && FX_IS("hash")) {
    uint64_t h = (uint64_t)fx_class_of(r)->cls_id * 0x9E3779B97F4A7C15ULL;
    for (int i = 0; i < rk->nmembers; i++) h = h * 31 + (uint64_t)sp_rbval_hash_key(fx_rec_get(r, rk, i));
    *out = sp_box_int((sp_int)(h >> 2));
    return 1;
  }
  if (argc == 0 && FX_IS("frozen?") && data) { *out = sp_box_bool(1); return 1; }
  /* dig answers nil for a member that does not exist */
  if (FX_IS("dig") && argc >= 1 && !data) {
    sp_RbVal k0 = argv[0];
    if (k0.tag != SP_TAG_INT && k0.tag != SP_TAG_SYM && !fx_is_string(k0)) fx_record_key(rk, k0);   /* raises */
    int i = fx_record_find(rk, k0);
    v = i < 0 ? sp_box_nil() : fx_rec_get(r, rk, i);
    *out = argc == 1 || v.tag == SP_TAG_NIL ? v : fx_send(v, "dig", argc - 1, argv + 1);
    return 1;
  }
  if (data && FX_IS("with")) {
    int kw = argc > 0 && fx_is_kwhash(argv[argc - 1]);
    if (argc > kw) sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0)", argc - kw));
    if (!kw) { *out = r; return 1; }
#ifdef FX_EXT_RECORD
    if (rk->ext_rec) {
      /* a Data whose initialize the program defines: as new of such a class */
      if (!fx_ext_record(rk)->with)
        sp_raise_cls("NotImplementedError", sp_sprintf("the interpreter does not have with of the native %s", rk->name));
      *out = fx_ext_record(rk)->with(r, 1, argv);
      return 1;
    }
#endif
    v = fx_new_object(fx_class_of(r));
    for (int i = 0; i < rk->nmembers; i++) fx_rec_set(v, rk, i, fx_rec_get(r, rk, i));
    fx_record_unknown(rk, fx_record_keywords(v, rk, argv[0], NULL));
    sp_gc_freeze(v.v.p);
    *out = v;
    return 1;
  }
  if (data) return 0;
  if (argc == 1 && FX_IS("[]")) { *out = fx_rec_get(r, rk, fx_record_key(rk, argv[0])); return 1; }
  if (argc == 2 && FX_IS("[]=")) {
    fx_rec_set(r, rk, fx_record_key(rk, argv[0]), argv[1]);
    *out = argv[1];
    return 1;
  }
  if (argc == 0 && (FX_IS("size") || FX_IS("length"))) { *out = sp_box_int(rk->nmembers); return 1; }
  if (argc == 0 && !blk && (FX_IS("each") || FX_IS("each_pair"))) {
    sp_RbVal meth = sp_box_sym(sp_sym_intern(name));
    FxBlock size = { .cfn = fx_record_size_step, .ctx = (void *)(intptr_t)rk->nmembers };
    *out = fx_to_enum_b(r, 1, &meth, &size);
    return 1;
  }
  if (argc == 0 && blk && (FX_IS("each") || FX_IS("each_pair"))) {
    for (int i = 0; i < rk->nmembers; i++) {
      v = fx_rec_get(r, rk, i);
      if (name[4]) fx_y1(blk, fx_pair(sp_box_sym(rk->members[i]), v));
      else fx_y1(blk, v);
      FX_STOP();
    }
    *out = r;
    return 1;
  }
  if (argc == 0 && !blk && (FX_IS("each") || FX_IS("each_pair"))) {
    /* an Enumerator that reads the members when it runs, sized by them */
    sp_RbVal meth = sp_box_sym(sp_sym_intern(name));
    FxBlock size = { .cfn = fx_record_size_step, .ctx = (void *)(intptr_t)rk->nmembers };
    *out = fx_to_enum_b(r, 1, &meth, &size);
    return 1;
  }
  if (FX_IS("values_at")) {
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    for (int i = 0; i < argc; i++) {
      if (fx_is_range(argv[i])) {
        sp_int beg, end;
        fx_range_span(argv[i], rk->nmembers, &beg, &end);
        for (sp_int j = beg; j < end; j++) sp_PolyArray_push(a, j < rk->nmembers ? fx_rec_get(r, rk, (int)j) : sp_box_nil());
        continue;
      }
      if (argv[i].tag != SP_TAG_INT)
        sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Integer", sp_poly_class_name(argv[i])));
      sp_PolyArray_push(a, fx_rec_get(r, rk, fx_record_key(rk, argv[i])));
    }
    *out = sp_box_poly_array(a);
    return 1;
  }
  if (!blk && fx_blockless_memo(r, name, argc, argv, out)) return 1;
  if (fx_record_enum(name) && (blk || argc || !fx_blockless_name(name))) {
    v = sp_box_poly_array(fx_record_values(r, rk));
    *out = fx_send_b(v, name, argc, argv, blk);
    return 1;
  }
  return 0;
}

static int fx_data_enum_to_h(sp_RbVal r, const char *name) {
  const FxClass *rk = fx_record_class(r);
  return rk && fx_record_kind(rk) == FX_REC_DATA && !strcmp(name, "to_h") && fx_is_a(r, fx_builtin("Enumerable"));
}

/* fx_record_core for a call on self, bare or by super, in a method of a
   class below a Struct or a Data: the names of Struct and Data themselves.
   The names of Enumerable go through the program's own each when the
   class has one, as CRuby's Enumerable does (select and filter are
   Struct's own). */
static int fx_record_own(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  if (fx_record_enum(name) && strcmp(name, "select") && strcmp(name, "filter") &&
      fx_find_method(fx_lookup_class(r), sp_sym_intern("each")))
    return 0;
  if (fx_data_enum_to_h(r, name)) return 0;
  return fx_record_core(r, name, argc, argv, blk, out);
}


/* A Struct's or a Data's own method (to_a, to_h, select, filter, values_at,
   dig, size, ...) reads the members, whatever each the program gives the
   class. The names of Enumerable alone go through that each. */
static int fx_record_first(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  if (fx_record_enum(name) && strcmp(name, "select") && strcmp(name, "filter")) return 0;
  /* a Data that includes Enumerable: Enumerable#to_h comes before Data#to_h
     (a Struct includes Enumerable itself, below its own methods) */
  if (fx_data_enum_to_h(r, name)) return 0;
  return fx_record_core(r, name, argc, argv, blk, out);
}

/* Whether a record or a class answers name through this file or the class
   methods of object.c, for respond_to?. */
static int fx_record_responds(sp_RbVal r, const char *name) {
  static const char *const rec[] = { "members", "to_h", "deconstruct", "deconstruct_keys", "==", "eql?", "hash",
                                     "inspect", "to_s", NULL };
  static const char *const st[] = { "to_a", "values", "[]", "[]=", "each", "each_pair", "size", "length", "dig",
                                    "values_at", NULL };
  static const char *const cls[] = { "name", "to_s", "inspect", "superclass", "ancestors", "include", "extend",
                                     "attr_accessor", "attr_reader", "attr_writer", "const_get", "method_defined?",
                                     "instance_methods", NULL };
  FxClass *k = fx_class_value(r);
  if (k) {
    for (int i = 0; cls[i]; i++)
      if (!strcmp(cls[i], name)) return 1;
    const FxClass *rk = fx_record_of(k);
    if (k->ext_rec && FX_IS("members")) return 1;
    if (rk && (FX_IS("members") || (rk->record == FX_REC_STRUCT && FX_IS("keyword_init?"))))
      return 1;
    if (rk && FX_IS("[]")) return 1;
    if (!k->is_module && (FX_IS("new") || FX_IS("allocate"))) return 1;
    if (k->cls_id < 0 && !strcmp(k->name, "Data") && FX_IS("define")) return 1;
    if (k->cls_id < 0 && (!strcmp(k->name, "Hash") || !strcmp(k->name, "Array")) && FX_IS("[]")) return 1;
    return 0;
  }
  const FxClass *rk = fx_record_class(r);
  if (!rk) return 0;
  for (int i = 0; rec[i]; i++)
    if (!strcmp(rec[i], name)) return 1;
  if (fx_record_kind(rk) == FX_REC_DATA) return FX_IS("with");
  for (int i = 0; st[i]; i++)
    if (!strcmp(st[i], name)) return 1;
  return fx_record_enum(name);
}

#undef FX_IS
#undef FX_STOP
