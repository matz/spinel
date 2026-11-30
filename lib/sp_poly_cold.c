/* lib/sp_poly_cold.c -- the cold half of the boxed-value runtime.

   These functions (inspect, to_s, puts, dup, slice, merge, clear, the keyword
   checks, ...) used to be `static` in spinel_rt.h, so every generated
   translation unit parsed and discarded them. They are compiled once here and
   the header declares them. This unit includes the header as a host
   (SPINEL_EXT_HOST), so the state the generated unit owns -- the exception
   stack, the pending-exception slots, ARGV -- stays extern here, and the header's
   constructors (which hand the collector THIS unit's hooks) are turned off.
   Nothing in this file may keep mutable state of its own: the nm check in
   `make poly-cold-test` fails when a writable local symbol appears. The symbol
   and class-name tables are generated per program; they are reached through the
   hooks the generated unit installs (sp_sym_name_fn, sp_class_name_fn,
   sp_json_sym_intern_fn). */
#define SPINEL_EXT_HOST 1
#include "sp_compat.h"
#undef SP_CONSTRUCTOR
#define SP_CONSTRUCTOR SP_UNUSED
#define sp_sym_to_s sp_poly_cold_sym_to_s
#define sp_class_to_s sp_poly_cold_class_to_s
#define sp_sym_intern sp_poly_cold_sym_intern
#define sp_sym_intern_n sp_poly_cold_sym_intern_n
#include "spinel_rt.h"

/* Top-level self uses Object's allocation and ivar scan. */
sp_RbVal sp_main_self(void) {
  void *m = SP_ATOMIC_LOAD(&sp_main_obj, __ATOMIC_ACQUIRE);
  if (!m) {
    void *fresh = sp_Object_new();
    if (SP_ATOMIC_CAS(&sp_main_obj, &m, fresh, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
      m = fresh;   /* else another thread won; m holds its object */
  }
  return sp_box_obj(m, SP_BUILTIN_OBJECT);
}

sp_int sp_poly_arg_int(sp_RbVal v) { return sp_poly_arg_int_chk(v); }
sp_String *sp_poly_arg_string(sp_RbVal v) { return sp_poly_arg_str_handle(v); }

/* CRuby's str_modifiable for a method changing the String it is called on:
   NoMethodError on nil, then a locked String, then FrozenError naming the
   receiver's class. */
static void sp_strbuf_check_modifiable(sp_String *s, const char *name) {
  if (!s) sp_nil_recv(name);
  if (s->temporarily_locked) sp_raise_locked_str();
  if (sp_String_is_frozen(s)) {
    sp_RbVal receiver = sp_box_obj(s, SP_BUILTIN_STRBUF);
    SP_GC_ROOT_RBVAL(receiver);
    const char *prefix = sp_sprintf("can't modify frozen %s: ", sp_poly_class_name(receiver));
    SP_GC_ROOT_STR(prefix);
    sp_RbVal inspected = sp_poly_inspect_box(receiver);
    SP_GC_ROOT_RBVAL(inspected);
    const char *message = sp_str_concat(prefix, sp_poly_to_s(inspected));
    SP_GC_ROOT_STR(message);
    sp_exc_stage_recv(receiver);
    sp_raise_cls("FrozenError", message);
  }
}

/* Arguments are Ruby values evaluated before method entry. Validate the whole
   list, then grow once. Publishing the new length only at the end also lets
   each occurrence of the receiver read its original bytes after growth. */
void sp_strbuf_append_as_bytes(sp_String *s, sp_int argc, const sp_RbVal *args) {
  sp_strbuf_check_modifiable(s, "append_as_bytes");
  int64_t size = s->len;
  for (sp_int i = 0; i < argc; i++) {
    sp_RbVal arg = args[i];
    int64_t n = 1;
    if (arg.tag != SP_TAG_INT && arg.tag != SP_TAG_BIGINT) {
      if (!sp_strface_b_box(arg))
        sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected String or Integer)",
                                             sp_poly_class_name(arg)));
      n = ((sp_String *)arg.v.p)->len;
    }
    if (n > UINT32_MAX - size) sp_raise_cls("ArgumentError", "string size too big");
    size += n;
  }
  if (size == s->len) return;
  if ((uint64_t)size > (SIZE_MAX - SP_FD_OVH - 16) / 2 || !sp_fd_grow(s, size))
    sp_raise_cls("NoMemoryError", "failed to allocate memory");
  char *out = s->data + s->len;
  for (sp_int i = 0; i < argc; i++) {
    sp_RbVal arg = args[i];
    if (arg.tag == SP_TAG_INT) *out++ = (unsigned char)arg.v.i;
    else if (arg.tag == SP_TAG_BIGINT) *out++ = (unsigned char)sp_bigint_to_int(arg.v.p);
    else {
      sp_String *part = arg.v.p;
      memcpy(out, part->data, (size_t)part->len);
      out += part->len;
    }
  }
  *out = 0;
  s->len = size;
  sp_fd_publish(s);
}

/* CRuby's encoding check ahead of a String operand of concat_list joining
   s: a text with bytes past 127 meeting one in the other encoding raises
   Encoding::CompatibilityError (sp_str_enc_step); otherwise the append
   picks the encoding. */
static void sp_strbuf_enc_check(const sp_String *s, const char *t, size_t tl) {
  sp_str_enc_step((int)s->binary, s->data, (size_t)s->len, t, tl, sp_str_is_binary(t));
}

/* concat or prepend over an operand list that is known only at run time, a
   splat's (CRuby's rb_str_concat_multi and rb_str_prepend_multi). The
   receiver is checked first, even for no operands. Every operand is then
   copied, in order, into one new String in the receiver's encoding before
   the receiver changes: an Integer as the character it codes in the
   encoding the operands before it left that String in (concat only;
   prepend takes Strings), any other value as its String or its #to_str,
   TypeError otherwise. A String meeting text past 127 in the other
   encoding, in that String or in the receiver, raises
   Encoding::CompatibilityError, as CRuby's appends do. So a raise part way
   leaves the receiver as it was, and an operand that is the receiver adds
   its bytes as they were. */
void sp_strbuf_concat_list(sp_String *s, sp_int argc, const sp_RbVal *args, int prepend) {
  sp_strbuf_check_modifiable(s, prepend ? "prepend" : "concat");
  if (argc == 0) return;
  SP_GC_ROOT(s);
  sp_String *parts = sp_String_new_len("", 0);
  SP_GC_ROOT(parts);
  if (s->binary) { parts->binary = 1; sp_fd_publish(parts); }
  for (sp_int i = 0; i < argc; i++) {
    sp_RbVal arg = args[i];
    if (!prepend && arg.tag == SP_TAG_BIGINT) sp_raise_cls("RangeError", "bignum out of char range");
    if (!prepend && arg.tag == SP_TAG_INT) {
      const char *ch = sp_int_codepoint_to_str_in(parts->data, arg.v.i);
      sp_String_append_n(parts, ch, sp_str_byte_len(ch));
    }
    else if (sp_strface_b_box(arg)) {
      sp_String *part = arg.v.p;
      sp_strbuf_enc_check(parts, part->data, (size_t)part->len);
      sp_String_append_n(parts, part->data, (size_t)part->len);
    }
    else {
      const char *text = sp_poly_arg_str_chk(arg);
      sp_strbuf_enc_check(parts, text, sp_str_byte_len(text));
      sp_String_append_n(parts, text, sp_str_byte_len(text));
    }
  }
  sp_strbuf_enc_check(s, parts->data, (size_t)parts->len);
  if (prepend) sp_String_splice_bytes(s, 0, 0, parts->data, 0, parts->len, 0);
  else sp_String_append_n(s, parts->data, (size_t)parts->len);
}

/* A sole chomp: arrives with its truth value. General keyword lists
   still have their original keys for argument checking at method entry. */
static sp_bool sp_string_line_chomp(sp_RbVal keywords) {
  if (keywords.tag == SP_TAG_BOOL) return keywords.v.b;
  if (sp_poly_nil_p(keywords)) return 0;
  SP_GC_ROOT_RBVAL(keywords);
  sp_bool chomp = 0;
  char unknown[256] = "";
  int used = 0, count = 0;
  sp_int length = sp_poly_length(keywords);
  for (sp_int i = 0; i < length; i++) {
    sp_RbVal key, value;
    sp_poly_hash_pair(keywords, i, &key, &value);
    if (key.tag == SP_TAG_SYM && (sp_sym)key.v.i == sp_sym_intern("chomp"))
      chomp = sp_poly_truthy(value);
    else sp_kwargs_list_add(unknown, &used, &count, sp_poly_inspect(key));
  }
  if (count) sp_raise_kw_error("unknown", count, unknown);
  return chomp;
}

sp_StrArray *sp_poly_string_lines(sp_RbVal receiver, sp_RbVal separator,
                                sp_RbVal keywords, sp_int argc, const char *method) {
  SP_GC_ROOT_RBVAL(receiver);
  SP_GC_ROOT_RBVAL(separator);
  SP_GC_ROOT_RBVAL(keywords);
  if (!sp_poly_face_str_ok(receiver)) sp_raise_poly_nomethod(method, receiver);
  if (argc > 1) sp_raise_arity(argc, 0, 1, NULL);
  sp_bool chomp = sp_string_line_chomp(keywords);
  sp_StrArray *lines = sp_StrArray_new();
  SP_GC_ROOT(lines);
  if (argc && sp_poly_nil_p(separator)) {
    sp_StrArray_push_e(lines, sp_poly_as_strbuf(receiver));
    return lines;
  }
  const char *text = sp_poly_recv_s(receiver, method);
  SP_GC_ROOT_STR(text);
  if (!sp_str_byte_len(text)) return lines;
  /* Separator conversion can change the receiver. Read the text first. */
  if (argc && sp_poly_is_user_obj(separator)) text = sp_str_dup(text);
  const char *sep = argc ? sp_poly_arg_str_chk(separator) : SPL("\n");
  SP_GC_ROOT_STR(sep);
  size_t offset = 0;
  for (sp_String *line; (line = sp_str_line_next(text, sep, &offset, chomp));)
    sp_StrArray_push_e(lines, line);
  return lines;
}

/* the IO a boxed line walk reads, or NULL for another receiver (a stat
   rides in the same boxed handle and has no lines) */
static sp_File *sp_string_line_io(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ || v.cls_id != SP_BUILTIN_IO || !v.v.p) return NULL;
  sp_File *io = (sp_File *)v.v.p;
  if (io->mode && (strcmp(io->mode, "stat") == 0 || strcmp(io->mode, "lstat") == 0)) return NULL;
  return io;
}

void sp_string_line_begin(sp_StringLineWalk *walk, sp_RbVal receiver, sp_RbVal separator,
                          sp_RbVal keywords, sp_int argc, const char *method) {
  sp_File *io = sp_string_line_io(receiver);
  if (io) {
    if (argc > 1) sp_raise_arity(argc, 0, 1, NULL);
    walk->chomp = sp_string_line_chomp(keywords);
    walk->io = io;
    /* a nil separator reads to the end (sp_File_gets_sep takes NULL) */
    walk->separator = argc && sp_poly_nil_p(separator) ? NULL : argc ? sp_poly_arg_str_chk(separator) : SPL("\n");
    return;
  }
  if (!sp_poly_face_str_ok(receiver)) sp_raise_poly_nomethod(method, receiver);
  if (argc > 1) sp_raise_arity(argc, 0, 1, NULL);
  walk->chomp = sp_string_line_chomp(keywords);
  if (argc && sp_poly_nil_p(separator)) {
    walk->whole = sp_poly_as_strbuf(receiver);
    return;
  }
  const char *text = sp_poly_recv_s(receiver, method);
  if (!sp_str_byte_len(text)) return;
  /* Select the subject before converting the separator or running the block. */
  walk->text = sp_str_is_frozen_val(text) ? text : sp_str_dup(text);
  const char *sep = argc ? sp_poly_arg_str_chk(separator) : SPL("\n");
  walk->separator = sep;
  if (argc && !sp_str_is_frozen_val(sep)) walk->separator = sp_str_dup(sep);
}

sp_String *sp_string_line_step(sp_StringLineWalk *walk) {
  if (walk->io) {
    const char *line = sp_File_gets_sep(walk->io, walk->separator, 0, walk->chomp);
    return line ? sp_String_new_shared(line) : NULL;
  }
  if (walk->whole) {
    sp_String *whole = walk->whole;
    walk->whole = NULL;
    return whole;
  }
  return walk->text ? sp_str_line_next(walk->text, walk->separator, &walk->offset, walk->chomp) : NULL;
}

typedef struct {
  sp_RbVal receiver;
  sp_RbVal separator;
  sp_RbVal keywords;
  sp_int argc;
} sp_StringLineCap;

static void sp_string_line_scan(void *p) {
  sp_StringLineCap *cap = (sp_StringLineCap *)p;
  sp_mark_rbval(cap->receiver);
  sp_mark_rbval(cap->separator);
  sp_mark_rbval(cap->keywords);
}

static void sp_string_line_gen(sp_Fiber *f) {
  sp_StringLineCap *cap = (sp_StringLineCap *)f->user_data;
  SP_GC_ROOT(cap);
  if (cap->argc > 1) sp_raise_arity(cap->argc, 0, 1, NULL);
  sp_bool chomp = sp_string_line_chomp(cap->keywords);
  sp_File *io = sp_string_line_io(cap->receiver);
  if (io) {
    const char *sep = cap->argc && sp_poly_nil_p(cap->separator) ? NULL
                    : cap->argc ? sp_poly_arg_str_chk(cap->separator) : SPL("\n");
    SP_GC_ROOT_STR(sep);
    for (const char *line; (line = sp_File_gets_sep(io, sep, 0, chomp));)
      sp_Fiber_yield(sp_box_obj(sp_String_new_shared(line), SP_BUILTIN_STRBUF));
  }
  else if (cap->argc && sp_poly_nil_p(cap->separator)) {
    sp_Fiber_yield(cap->receiver);
  }
  else {
    const char *text = sp_poly_recv_s(cap->receiver, "each_line");
    SP_GC_ROOT_STR(text);
    if (sp_str_byte_len(text)) {
      /* Keep the text selected at the start of this walk through separator
         conversion and through any mutations in the block. */
      text = sp_str_dup(text);
      const char *sep = SPL("\n");
      SP_GC_ROOT_STR(sep);
      if (cap->argc) {
        sep = sp_poly_arg_str_chk(cap->separator);
        sep = sp_str_dup(sep);
      }
      size_t offset = 0;
      for (sp_String *line; (line = sp_str_line_next(text, sep, &offset, chomp));)
        sp_Fiber_yield(sp_box_obj(line, SP_BUILTIN_STRBUF));
    }
  }
  sp_gc_wb((void *)f);
  f->yielded_value = cap->receiver;
}

sp_Enumerator *sp_poly_string_line_enum(sp_RbVal receiver, sp_RbVal separator,
                                      sp_RbVal keywords, sp_int argc, sp_bool chomp_given) {
  SP_GC_ROOT_RBVAL(receiver);
  SP_GC_ROOT_RBVAL(separator);
  SP_GC_ROOT_RBVAL(keywords);
  sp_File *io = sp_string_line_io(receiver);
  if (!sp_poly_face_str_ok(receiver) && !io) sp_raise_poly_nomethod("each_line", receiver);
  /* an IO's walk is the IO Enumerator, whose rewind seeks the stream back
     to its start, with the separator and chomp it was given */
  if (io) {
    if (argc > 1) sp_raise_arity(argc, 0, 1, NULL);
    sp_bool chomp = sp_string_line_chomp(keywords);
    const char *sep = argc && sp_poly_nil_p(separator) ? NULL : argc ? sp_str_dup(sp_poly_arg_str_chk(separator)) : SPL("\n");
    return sp_io_line_enumerator(io, sep, chomp);
  }
  sp_StringLineCap *cap = (sp_StringLineCap *)sp_gc_alloc(sizeof *cap, NULL, sp_string_line_scan);
  SP_GC_ROOT(cap);
  cap->receiver = receiver;
  cap->separator = separator;
  cap->keywords = keywords;
  cap->argc = argc;
  sp_Enumerator *e = sp_Enumerator_new_gen(sp_string_line_gen, cap, sp_box_nil());
  const char *label = chomp_given && keywords.tag == SP_TAG_BOOL
    ? (keywords.v.b ? SPL("each_line(chomp: true)") : SPL("each_line(chomp: false)"))
    : SPL("each_line");
  return sp_enum_with_src(e, receiver, label);
}


#ifdef SP_CEXT
sp_RbVal sp_cext_object_class(sp_RbVal object) {
  return sp_box_class(sp_poly_class_val(object));
}
sp_RbVal sp_cext_plain_object_new(void) {
  return sp_box_obj(sp_Object_new(),SP_BUILTIN_OBJECT);
}
sp_RbVal sp_cext_hash_new(void) {
  return sp_box_obj(sp_PolyPolyHash_new(), SP_BUILTIN_POLY_POLY_HASH);
}
/* an object of the program as an Integer: its to_int, else CRuby's TypeError */
sp_int sp_cext_object_to_int(sp_RbVal object) {
  return sp_poly_arg_int_obj(object);
}
/* CRuby's T_* number for a value: an extension data class instance is
   T_DATA, an instance of a program class that inherits from a builtin answers
   as that builtin, a Struct's or a Data's T_STRUCT. */
static int sp_cext_class_type(int cls_id) {
  if (!sp_class_kind_of_name_fn) return T_OBJECT;
  if (sp_class_kind_of_name_fn(cls_id, "Array")) return T_ARRAY;
  if (sp_class_kind_of_name_fn(cls_id, "Hash")) return T_HASH;
  if (sp_class_kind_of_name_fn(cls_id, "String")) return T_STRING;
  if (sp_class_kind_of_name_fn(cls_id, "Struct") || sp_class_kind_of_name_fn(cls_id, "Data")) return T_STRUCT;
  return T_OBJECT;
}
int sp_cext_type(sp_RbVal v, int (*data_class)(int)) {
  switch (v.tag) {
  case SP_TAG_NIL: return T_NIL;
  case SP_TAG_BOOL: return v.v.b ? T_TRUE : T_FALSE;
  case SP_TAG_INT: return v.v.i >= RUBY_FIXNUM_MIN && v.v.i <= RUBY_FIXNUM_MAX ? T_FIXNUM : T_BIGNUM;
  case SP_TAG_BIGINT: return T_BIGNUM;
  case SP_TAG_FLT: return T_FLOAT;
  case SP_TAG_SYM: return T_SYMBOL;
  case SP_TAG_CLASS:
    return sp_class_is_module_fn && sp_class_is_module_fn((sp_Class){v.cls_id, NULL}) ? T_MODULE : T_CLASS;
  case SP_TAG_OBJ:
    if (v.cls_id == SP_BUILTIN_STRBUF) return T_STRING;
    if (sp_poly_is_array_kind(v.cls_id)) return T_ARRAY;
    if (sp_poly_is_hash_kind(v.cls_id)) return T_HASH;
    if (v.cls_id >= 0) return data_class && data_class(v.cls_id) ? T_DATA : sp_cext_class_type(v.cls_id);
    switch (v.cls_id) {
    case SP_BUILTIN_REGEX: return T_REGEXP;
    case SP_BUILTIN_RANGE: case SP_BUILTIN_FLOAT_RANGE: case SP_BUILTIN_STR_RANGE: return T_STRUCT;
    case SP_BUILTIN_IO: return T_FILE;
    case SP_BUILTIN_MATCHDATA: return T_MATCH;
    case SP_BUILTIN_COMPLEX: return T_COMPLEX;
    case SP_BUILTIN_RATIONAL: case SP_BUILTIN_BIG_RATIONAL: return T_RATIONAL;
    case SP_BUILTIN_OBJECT: case SP_BUILTIN_BASIC_OBJECT: case SP_BUILTIN_EXCEPTION: return T_OBJECT;
    default: return T_DATA;
    }
  default: return T_OBJECT;
  }
}
/* hash[key], with the Hash's default or default proc for a missing key */
sp_RbVal sp_cext_hash_get(sp_RbVal hash, sp_RbVal key) {
  if(hash.tag != SP_TAG_OBJ || !sp_poly_is_hash_kind(hash.cls_id))
    sp_raise_cls("TypeError", "expected a Hash");
  return sp_poly_index_poly(hash, key);
}
/* A C extension's hidden instance variables: a name rb_iv_set takes without
   the @ (sqlite3's "-instances"), which CRuby keeps where no Ruby code reads
   it. They live in a Hash of the object's own beside its Ruby ivars
   (sp_ivtbl_hidden_put), keyed as a builtin value's ivars are, and a program
   object by its address. */
static const void *sp_cext_hidden_key(sp_RbVal o) {
  if (o.tag == SP_TAG_OBJ && o.v.p && o.cls_id >= 0) return o.v.p;
  return sp_bivar_key(o);
}
static sp_PolyPolyHash *sp_cext_hidden_table(sp_RbVal o) {
  const void *key = sp_cext_hidden_key(o);
  return key ? (sp_PolyPolyHash *)sp_ivtbl_hidden_get(key) : NULL;
}
int sp_cext_hidden_defined(sp_RbVal o, sp_sym name) {
  sp_PolyPolyHash *t = sp_cext_hidden_table(o);
  return t && sp_PolyPolyHash_has_key(t, sp_box_sym(name));
}
sp_RbVal sp_cext_hidden_get(sp_RbVal o, sp_sym name) {
  sp_PolyPolyHash *t = sp_cext_hidden_table(o);
  if (!t || !sp_PolyPolyHash_has_key(t, sp_box_sym(name))) return sp_box_nil();
  return sp_PolyPolyHash_get(t, sp_box_sym(name));
}
void sp_cext_hidden_set(sp_RbVal o, sp_sym name, sp_RbVal value) {
  if (sp_poly_frozen(o) && o.tag != SP_TAG_CLASS) {
    SP_GC_ROOT_RBVAL(o);
    const char *what = sp_str_concat((&("\xff" "can't modify frozen ")[1]), sp_poly_class_name(o));
    SP_GC_ROOT_STR(what);
    sp_raise_frozen_obj(o, what);
  }
  const void *key = sp_cext_hidden_key(o);
  if (!key)
    sp_raise_cls("NotImplementedError",
                 sp_sprintf("a hidden instance variable on a %s is not supported: the value keeps no identity "
                            "for the variable to live on", sp_poly_class_name(o)));
  SP_GC_ROOT_RBVAL(o); SP_GC_ROOT_RBVAL(value);
  sp_PolyPolyHash *t = (sp_PolyPolyHash *)sp_ivtbl_hidden_get(key);
  if (!t) {
    t = sp_PolyPolyHash_new();
    sp_ivtbl_hidden_put(key, t);
  }
  sp_PolyPolyHash_set(t, sp_box_sym(name), value);
}
/* rb_obj_freeze */
sp_RbVal sp_cext_freeze(sp_RbVal v) {
  return sp_poly_freeze(v);
}
/* rb_ary_delete: every element == item goes, and the answer is item, or nil
   when none was there */
sp_RbVal sp_cext_ary_delete(sp_RbVal ary, sp_RbVal item) {
  if (ary.tag != SP_TAG_OBJ || ary.cls_id != SP_BUILTIN_POLY_ARRAY)
    sp_raise_cls("TypeError", "expected a widened Array");
  return sp_PolyArray_delete((sp_PolyArray *)ary.v.p, item);
}
/* NUM2DBL, as CRuby's rb_num2dbl: a real number converts; nil, true, false
   and a String are a TypeError rather than Kernel#Float's parse */
double sp_cext_num2dbl(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) sp_raise_cls("TypeError", "no implicit conversion to float from nil");
  if (v.tag == SP_TAG_BOOL)
    sp_raise_cls("TypeError", v.v.b ? "no implicit conversion to float from true" : "no implicit conversion to float from false");
  if (sp_rbval_is_string(v))
    sp_raise_cls("TypeError", "no implicit conversion to float from string");
  return sp_poly_to_f(v);
}
/* rb_integer_pack for a word order and byte order of the machine's own, in
   two's complement: the words take the Integer's low bytes, and the answer
   is its sign (-1, 0, +1), or +-2 when it does not fit, as CRuby's bary_pack
   counts fitting: a positive Integer fits in the words' bits unsigned, a
   negative one down to minus two to the bits less one (2**63 fits in a
   64-bit word as 0x8000..., -(2**63) too, -(2**63) - 1 does not). */
int sp_cext_integer_pack(sp_RbVal v, void *words, size_t numwords, size_t wordsize) {
  size_t bytes = numwords * wordsize, nbits = bytes * 8;
  unsigned char *out = words;
  int sign;
  int64_t low;        /* the low 64 bits, two's complement */
  int fits;
  if (v.tag == SP_TAG_BIGINT) {
    sp_Bigint *b = (sp_Bigint *)v.v.p;
    SP_GC_ROOT(b);
    sign = sp_bigint_sign(b);
    low = sp_unbox_i64(v);
    intptr_t bl = sp_bigint_bit_length(b);   /* of the magnitude; of (magnitude - 1) when negative, as Integer#bit_length */
    fits = sign >= 0 ? (size_t)bl <= nbits : (size_t)bl <= nbits - 1;
  }
  else if (v.tag == SP_TAG_INT) {
    int64_t n = v.v.i;
    sign = n < 0 ? -1 : n > 0 ? 1 : 0;
    low = n;
    if (bytes >= sizeof n) fits = 1;
    else {
      int64_t lo = bytes ? -((int64_t)1 << (nbits - 1)) : 0;
      uint64_t hi = bytes ? (((uint64_t)1 << nbits) - 1) : 0;
      fits = n < 0 ? n >= lo : (uint64_t)n <= hi;
    }
  }
  else { sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Integer", sp_poly_class_name(v))); return 0; }
  unsigned char raw[sizeof low];
  memcpy(raw, &low, sizeof low);
  int little = 1;
  little = *(unsigned char *)&little;
  for (size_t i = 0; i < bytes; i++) {
    size_t k = little ? i : bytes - 1 - i;   /* the byte's significance */
    out[i] = k < sizeof low ? raw[little ? k : sizeof low - 1 - k] : (sign < 0 ? 0xff : 0);
  }
  if (!fits) return sign < 0 ? -2 : 2;
  return sign;
}
#ifdef SP_CEXT
/* rb_sym2str uses the generated unit's frozen Symbol-name handle. */
sp_RbVal sp_cext_sym2str(sp_sym s) {
  return sp_box_obj(sp_cext_sym_name_handle(s), SP_BUILTIN_STRBUF);
}
#endif
/* rb_str_plus: a new String of both, ASCII-8BIT when either is */
sp_RbVal sp_cext_str_plus(sp_RbVal a, sp_RbVal b) {
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  if (!sp_rbval_is_string(a) || !sp_rbval_is_string(b))
    sp_raise_cls("TypeError", "no implicit conversion into String");
  const char *x = sp_rbval_string_bytes(a), *y = sp_rbval_string_bytes(b);
  int64_t la = (int64_t)sp_str_byte_len(x), lb = (int64_t)sp_str_byte_len(y);
  sp_String *r = sp_String_new_len(x, la); SP_GC_ROOT(r);
  sp_String_append_n(r, y, (size_t)lb);
  if (sp_str_is_binary(x) || sp_str_is_binary(y)) sp_String_force_encoding(r, 1);
  return sp_box_obj(r, SP_BUILTIN_STRBUF);
}
/* An Array a method yields to a C extension's block (rb_block_call) that
   the analysis did not widen, since the block reaches the method through
   a name the extension computes (racc's yyparse(recv, mid)): C reads it as
   a poly Array of its elements, a copy with its Strings shared, which it
   reads as CRuby's; a change C makes to the copy does not reach the typed
   Array (docs/limitations.md). A poly Array, or any other value, is itself. */
sp_RbVal sp_cext_widen_array(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ || !v.v.p || v.cls_id == SP_BUILTIN_POLY_ARRAY || !sp_poly_is_array_kind(v.cls_id)) return v;
  SP_GC_ROOT_RBVAL(v);
  sp_PolyArray *copy = sp_poly_to_poly_array(v);
  SP_GC_ROOT(copy);
  return sp_box_poly_array(copy);
}
void sp_cext_hash_set(sp_RbVal hash, sp_RbVal key, sp_RbVal value) {
  if(hash.tag != SP_TAG_OBJ || hash.cls_id != SP_BUILTIN_POLY_POLY_HASH)
    sp_raise_cls("TypeError", "expected a widened Hash");
  if(sp_gc_is_frozen(hash.v.p))sp_raise_frozen_hash_at(hash.v.p,SP_BUILTIN_POLY_POLY_HASH);
  sp_PolyPolyHash_set(hash.v.p,key,value);
}
#endif

const char *(*sp_class_name_fn)(sp_Class);
const char *(*sp_class_display_fn)(sp_Class);
sp_RbVal (*sp_class_user_to_s_fn)(sp_Class, int *);
sp_RbVal (*sp_class_user_inspect_fn)(sp_Class, int *);
const char *(*sp_array_user_inspect_fn)(sp_RbVal);
/* set while pp prints: CRuby's pp lays out an Array by its own
   pretty_print, never by the program's Array#inspect. One flag for each
   thread, as each thread can print at the same time. */
SP_TLS int sp_pp_printing;
/* A boxed Time's to_s (inspect 0) or inspect (1): a Time subclass
   instance's goes through its class's own dispatcher, which runs an
   override of the class's and falls back to Time's. */
static const char *sp_display_counted_bytes(const char *text, size_t *length) {
  if (length) *length = sp_str_byte_len(text);
  return text;
}

static const char *sp_poly_time_display(sp_RbVal v, int inspect, size_t *length) {
  int k = sp_bsub_cls_fn ? sp_bsub_cls_fn(v) : -1;
  if (k >= 0) {
    sp_RbVal result;
    if (sp_user_display_box(v, inspect, &result)) {
      if (inspect) return sp_poly_to_s(result);
      const char *s = sp_strface_b_box(result);
      if (s) return sp_display_counted_bytes(s, length);
    }
  }
  return inspect ? sp_Time_inspect((sp_Time *)v.v.p) : sp_Time_to_s((sp_Time *)v.v.p);
}
/* the hooks the generated unit installs for this unit (SP_INSTALL_HOOK) */
sp_user_binop_fn sp_user_binop_hook_lib;
sp_user_aset_fn sp_user_aset_hook_lib;
sp_orange_walk_fn sp_orange_walk_lib;   /* the generated unit's Range walk (SP_ORANGE_WALK) */
sp_obj_eq_fn sp_obj_eq_hook_lib;
sp_obj_hash_fn sp_obj_hash_hook_lib;
sp_obj_eql_fn sp_obj_eql_hook_lib;
void (*sp_user_init_copy_hook_lib)(sp_RbVal, sp_RbVal);
sp_RbVal (*sp_bsub_dup_hook_lib)(sp_RbVal, int, sp_bool *);
/* the symbol interner is generated per program too; a keyword name that is not
   a known symbol reaches it through the hook the generated unit installs */
sp_sym sp_poly_cold_sym_intern(const char *s) { return sp_json_sym_intern_fn ? sp_json_sym_intern_fn(s) : (sp_sym)0; }
/* and a counted name, for sp_thread_local_key: this unit compiles the
   header's sp_poly_has_key and sp_poly_index_poly (slice's key walk), whose
   Thread arms call it. The hook takes a C string, so a key interns up to its
   first NUL byte. */
sp_sym sp_poly_cold_sym_intern_n(const char *s, size_t n) { (void)n; return sp_poly_cold_sym_intern(s); }
const char *sp_poly_cold_sym_to_s(sp_sym id) { return sp_sym_name_fn ? sp_sym_name_fn(id) : sp_str_empty; }
const char *sp_poly_cold_class_to_s(sp_Class c) {
  if (c.name) return c.name;
  return sp_class_name_fn ? sp_class_name_fn(c) : sp_str_empty;
}
/* The class name a default #to_s / #inspect prints for a user object: the
   display form of a Class.new class when the program installed one, else its name. */
static const char *sp_poly_obj_class_display(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && sp_class_display_fn && v.cls_id >= 0) {
    sp_Class c = {v.cls_id, NULL};
    /* (an instance of a site class: the class made at run time it was built for) */
    sp_int k = sp_obj_rtclass_fn ? sp_obj_rtclass_fn(v) : -1;
    if (k >= 0) c.cls_id = (int)k;
    return sp_class_display_fn(c);
  }
  return sp_poly_class_name(v);
}

const char *sp_sym_inspect(sp_sym id)
{ if (id == (sp_sym)-1) return SPL("nil"); /* nilable-symbol sentinel */ return sp_sym_inspect_name(sp_sym_to_s(id)); }

void sp_poly_puts(sp_RbVal v)
{
  switch (v.tag) {
    case SP_TAG_INT: printf("%lld\n", (long long)v.v.i); break;
    case SP_TAG_FLT: { fputs(sp_float_to_s(v.v.f), stdout); putchar('\n'); break; }
    case SP_TAG_BOOL: puts(v.v.b ? "true" : "false"); break;
    case SP_TAG_NIL: putchar('\n'); break;
    case SP_TAG_SYM: { const char *_ss = sp_sym_to_s((sp_sym)v.v.i); fputs(_ss, stdout); putchar('\n'); break; }
    case SP_TAG_ENCODING: { const char *_es = v.v.s ? v.v.s : sp_str_empty; fputs(_es, stdout); putchar('\n'); break; }
    case SP_TAG_CLASS: { fputs(sp_class_val_user(v, sp_class_user_to_s_fn), stdout); putchar('\n'); break; }
    case SP_TAG_BIGINT: { const char *_bs = sp_bigint_to_s((sp_Bigint *)v.v.p); if (_bs) fputs(_bs, stdout); putchar('\n'); break; }
    case SP_TAG_OBJ: {
      /* MRI's `puts arr` iterates an Array, printing one element per
         line (using to_s on each); a non-Array OBJ falls back to
         inspect / class-name. */
      /* rooted for the walk: a fresh Array that only this call holds (a
         method's answer of more than one class) is freed partway by a
         collection an element's render runs, as sp_File_puts_val roots it */
      SP_GC_ROOT_RBVAL(v);
      switch (v.cls_id) {
        /* an element that is nil (a gap a write past the end left, its nil
           bit) prints puts nil's empty line, as the typed puts does */
        case SP_BUILTIN_INT_ARRAY: {
          sp_IntArray *_a = (sp_IntArray *)v.v.p;
          for (sp_int _i = 0; _i < _a->len; _i++) {
            sp_oint _e = sp_IntArray_oget(_a, _i);
            if (_e.nil) putchar('\n');
            else printf("%lld\n", (long long)_e.v);
          }
          break;
        }
        case SP_BUILTIN_FLT_ARRAY: {
          sp_FloatArray *_a = (sp_FloatArray *)v.v.p;
          for (sp_int _i = 0; _i < _a->len; _i++) {
            fputs(sp_float_opt_to_s(sp_FloatArray_oget(_a, _i)), stdout); putchar('\n');
          }
          break;
        }
        case SP_BUILTIN_STR_ARRAY: {
          sp_StrArray *_a = (sp_StrArray *)v.v.p;
          for (sp_int _i = 0; _i < _a->len; _i++) {
            const char *_s = SP_SEB(_a->data[_i]);
            if (_s) {
              size_t _n = sp_str_byte_len(_s);
              fwrite(_s, 1, _n, stdout);
              if (!_n || _s[_n - 1] != '\n') putchar('\n');
            }
            else putchar('\n');
          }
          break;
        }
        case SP_BUILTIN_SYM_ARRAY: {
          sp_IntArray *_a = (sp_IntArray *)v.v.p;
          for (sp_int _i = 0; _i < _a->len; _i++) {
            const char *_s = sp_sym_to_s((sp_sym)_a->data[_a->start + _i]);
            fputs(_s, stdout); putchar('\n');
          }
          break;
        }
        case SP_BUILTIN_RANGE: puts(sp_range_str(*(sp_Range *)v.v.p)); break;
        case SP_BUILTIN_FLOAT_RANGE: puts(sp_frange_inspect(*(sp_FloatRange *)v.v.p)); break;
        case SP_BUILTIN_STR_RANGE: puts(sp_srange_to_s(sp_srange_value(v.v.p))); break;
        /* a Time subclass instance, boxed as its Time, shows through its
           class's to_s (an override of its own included) */
        case SP_BUILTIN_TIME: sp_puts_str_line(sp_poly_time_display(v, 0, NULL)); break;
        case SP_BUILTIN_STRBUF: sp_puts_str_line(sp_String_cstr((sp_String *)v.v.p)); break;
        case SP_BUILTIN_COMPLEX: puts(sp_complex_to_s(*(sp_Complex *)v.v.p)); break;
        case SP_BUILTIN_RATIONAL: puts(sp_rational_to_s(*(sp_Rational *)v.v.p)); break;
        case SP_BUILTIN_BIG_RATIONAL: puts(sp_brat_to_s((sp_BigRational *)v.v.p)); break;
        case SP_BUILTIN_REGEX: puts(sp_re_to_s_str(v.v.p)); break;
        case SP_BUILTIN_PTR_ARRAY: {   /* rows or objects, one per line like any array (#4486) */
          sp_PtrArray *_pa = (sp_PtrArray *)v.v.p;
          if (_pa) for (sp_int _i = 0; _i < _pa->len; _i++) sp_poly_puts(sp_PtrArray_elem_box(_pa, _pa->data[_i]));
          break;
        }
        case SP_BUILTIN_POLY_ARRAY: {
          /* puts flattens arrays recursively, one element per line -- and one
             that holds itself gets CRuby's single `[...]` line instead of an
             endless flattening. */
          sp_PolyArray *_a = (sp_PolyArray *)v.v.p;
          if (sp_poly_recur_seen(SP_POLY_RECUR_PUTS, _a, NULL)) { puts("[...]"); break; }
          int _pm = sp_poly_recur_push(SP_POLY_RECUR_PUTS, _a, NULL);
          for (sp_int _i = 0; _i < _a->len; _i++) sp_poly_puts(_a->data[_i]);
          sp_poly_recur_pop(_pm);
          break;
        }
        /* A user object (or any non-array OBJ) prints via to_s: delegate to
           sp_poly_to_s, which dispatches the class's user #to_s (falling back to
           the default #<Name:0x..>). The bare #<Object> print skipped the user
           to_s for an object read from a collection (#3189). */
        default: { fputs(sp_poly_to_s(v), stdout); putchar('\n'); break; }
      }
      break;
    }
    default: printf("%lld\n", (long long)v.v.i); break;
  }
}

/* Symbol conversions make a distinct frozen handle from the cached spelling.
   Symbol#name and byte readers can reuse the spelling itself. */
sp_String *sp_sym_to_s_new(sp_sym id)
{
  sp_String *s = sp_String_freeze(sp_String_new_unfrozen(sp_sym_to_s_frozen(id)));
  s->copy_on_intern = 1;
  return s;
}

/* Object#to_s when a user override returns a non-String. */
const char *sp_obj_to_s_fallback(sp_RbVal v)
{
  return sp_sprintf("#<%s:0x%016llx>", sp_poly_obj_class_display(v),
                    (unsigned long long)(uintptr_t)v.v.p);
}

static const char *sp_poly_to_s_impl(sp_RbVal v, size_t *length)
{
  switch (v.tag) {
    case SP_TAG_INT: return sp_int_to_s(v.v.i);
    case SP_TAG_FLT: return sp_float_to_s(v.v.f);
    case SP_TAG_BOOL: return v.v.b ? sp_str_frozen_true : sp_str_frozen_false;
    case SP_TAG_NIL: return sp_str_frozen_empty;
    case SP_TAG_SYM: return sp_display_counted_bytes(sp_sym_to_s_frozen((sp_sym)v.v.i), length);
    case SP_TAG_CLASS: return sp_class_val_user_bytes(v, sp_class_user_to_s_fn, length);
    case SP_TAG_ENCODING: return v.v.s ? v.v.s : sp_str_empty;
    case SP_TAG_BIGINT: return sp_bigint_to_s((sp_Bigint *)v.v.p);
    case SP_TAG_OBJ:
      switch (v.cls_id) {
        case SP_BUILTIN_INT_ARRAY: return sp_IntArray_inspect((sp_IntArray *)v.v.p);
        case SP_BUILTIN_FLT_ARRAY: return sp_FloatArray_inspect((sp_FloatArray *)v.v.p);
        case SP_BUILTIN_STR_ARRAY: return sp_StrArray_inspect((sp_StrArray *)v.v.p);
        case SP_BUILTIN_SYM_ARRAY: return sp_SymArray_inspect((sp_IntArray *)v.v.p);
        case SP_BUILTIN_PTR_ARRAY: return sp_PtrArray_inspect_k((sp_PtrArray *)v.v.p);
        /* Array#to_s is Array#inspect; a boxed PolyArray element had no arm
           and fell through to "" (#3007) */
        case SP_BUILTIN_POLY_ARRAY: return sp_PolyArray_inspect((sp_PolyArray *)v.v.p);
        case SP_BUILTIN_RANGE: return sp_range_str(*(sp_Range *)v.v.p);
        case SP_BUILTIN_FLOAT_RANGE: return sp_frange_inspect(*(sp_FloatRange *)v.v.p);
        case SP_BUILTIN_STR_RANGE: return sp_srange_to_s(sp_srange_value(v.v.p));
        case SP_BUILTIN_TIME: return sp_poly_time_display(v, 0, length);
        case SP_BUILTIN_STRBUF: return sp_display_counted_bytes(sp_String_cstr((sp_String *)v.v.p), length);   /* live buffer (#3227) */
        case SP_BUILTIN_METHOD: return sp_method_desc_cstr((sp_BoundMethod *)v.v.p);
        /* Proc#to_s is its inspect; a boxed one (an element of a mixed Array)
           fell through to "" */
        case SP_BUILTIN_PROC: return sp_proc_inspect((sp_Proc *)v.v.p);
        case SP_BUILTIN_CURRY: return sp_curry_inspect((sp_Curry *)v.v.p);
        case SP_BUILTIN_COMPLEX: return sp_complex_to_s(*(sp_Complex *)v.v.p);
        case SP_BUILTIN_RATIONAL: return sp_rational_to_s(*(sp_Rational *)v.v.p);
        case SP_BUILTIN_BIG_RATIONAL: return sp_brat_to_s((sp_BigRational *)v.v.p);
        case SP_BUILTIN_REGEX: return sp_re_to_s_str(v.v.p);
        /* MatchData#to_s is the whole match (#3641) */
        case SP_BUILTIN_MATCHDATA: { const char *_m0 = sp_MatchData_aref((sp_MatchData *)v.v.p, 0); return sp_display_counted_bytes(_m0 ? _m0 : sp_str_empty, length); }
        case SP_BUILTIN_EXCEPTION: return sp_display_counted_bytes(sp_exc_to_s_text((sp_Exception *)v.v.p), length);
        /* Object#to_s on a boxed handle of the IO family, as the typed arm
           renders it: a boxed one fell through to "" (`puts [f, d]`) */
        case SP_BUILTIN_IO: return sp_io_to_s((sp_File *)v.v.p);
        case SP_BUILTIN_DIR: return sp_Dir_to_s((sp_Dir *)v.v.p);
        /* Process::Status#to_s, as the typed arm renders it ("pid N exit 3"):
           a boxed one (an interpolation, String(), a join) fell through to "" */
        case SP_BUILTIN_PROCESS_STATUS: return sp_process_status_str((sp_ProcessStatus *)v.v.p, 0);
        case SP_BUILTIN_TIME_RANGE: return sp_trange_to_s((sp_TimeRange *)v.v.p);
        case SP_BUILTIN_OBJ_RANGE: return sp_orange_to_s((sp_ObjRange *)v.v.p);
        case SP_BUILTIN_FIBER: return sp_Fiber_inspect((sp_Fiber *)v.v.p);
        case SP_BUILTIN_THREAD: return sp_Thread_inspect((sp_thread *)v.v.p);
        /* OpenStruct#to_s is its inspect, as sp_poly_inspect renders it */
        case SP_BUILTIN_OPENSTRUCT: return sp_OpenStruct_inspect((struct sp_OpenStruct_s *)v.v.p);
        /* as the typed to_s renders each: an Enumerator and a Random by
           their inspect, ARGF by its name; a boxed one fell through to "" */
        case SP_BUILTIN_ENUMERATOR: return sp_enum_inspect_boxed(v);
        case SP_BUILTIN_RANDOM: if (v.v.p) return sp_Random_inspect((sp_Random *)v.v.p); return SPL("#<Object>");
        case SP_BUILTIN_ARGF: return SPL("ARGF");
        case SP_BUILTIN_ENV: return SPL("ENV");
        default:
          if ((v.cls_id >= 0 || v.cls_id == SP_BUILTIN_OBJECT) && v.v.p) {
            /* a class with a user #to_s renders through the generated
               dispatcher; the rest (bare Object.new included) get CRuby's
               default #<Name:0xADDR> */
            if (v.cls_id >= 0 && sp_obj_to_s_fn) {
              /* rooted across the user #to_s, which allocates: the boxed
                 copy may be a fresh object's only reference (`puts(k ?
                 C.new : 1)`), as in sp_poly_check_str_obj */
              SP_GC_ROOT_RBVAL(v);
              int found;
              const char *us = sp_strface_b_box(sp_obj_to_s_fn(v.cls_id, v.v.p, &found));
              if (found && us) return sp_display_counted_bytes(us, length);
            }
            /* a user exception subclass boxes under its own class id */
            if (sp_is_exc_subclass_cls(v.cls_id))
              return sp_display_counted_bytes(sp_exc_message((volatile struct sp_Exception_s *)v.v.p), length);
            if (v.v.p == sp_main_obj) return SPL("main");
            return sp_obj_to_s_fallback(v);
          }
          /* a builtin container kind with no explicit arm above (the hash
             variants): to_s is its inspect */
          if (sp_poly_is_hash_kind(v.cls_id)) return sp_poly_inspect(v);
          return sp_str_empty;
      }
    default: return sp_str_empty;
  }
}

const char *sp_poly_to_s(sp_RbVal v) {
  return sp_poly_to_s_impl(v, NULL);
}

const char *sp_poly_to_s_bytes_owner(sp_RbVal v, size_t *length, sp_String **owner) {
  /* A selected Ruby String provides its length in its header. Fixed C
     display text leaves the count unset and uses its terminating NUL. */
  *length = SIZE_MAX;
  const char *text = sp_poly_to_s_impl(v, length);
  if (owner) *owner = *length == SIZE_MAX ? NULL : sp_str_fd_owner(text);
  if (*length == SIZE_MAX) *length = strlen(text);
  return text;
}

const char *sp_poly_to_s_bytes(sp_RbVal v, size_t *length) {
  return sp_poly_to_s_bytes_owner(v, length, NULL);
}

/* The class name of a boxed value, and in *id the builtin class id of that name
   (the table's, sp_Class.cls_id of the class value) where the arm names it by
   a literal; -1 for a name the arm computes or the table has no id for. */
static const char *sp_poly_class_name_arm(sp_RbVal v, int *id)
{
  *id = -1;
  switch (v.tag) {
    case SP_TAG_INT: return (*id = SP_BCLS_INTEGER, SPL("Integer"));
    case SP_TAG_FLT: return (*id = SP_BCLS_FLOAT, SPL("Float"));
    case SP_TAG_BOOL: return v.v.b ? (*id = SP_BCLS_TRUECLASS, SPL("TrueClass")) : (*id = SP_BCLS_FALSECLASS, SPL("FalseClass"));
    case SP_TAG_NIL: return (*id = SP_BCLS_NILCLASS, SPL("NilClass"));
    case SP_TAG_SYM: return (*id = SP_BCLS_SYMBOL, SPL("Symbol"));
    case SP_TAG_ENCODING: return SPL("Encoding");
    case SP_TAG_CLASS: {
      sp_Class c = sp_unbox_class(v);
      int m = sp_class_is_module_fn ? sp_class_is_module_fn(c)
            : (c.cls_id == -114 || c.cls_id == -115 || c.cls_id == -119 || c.cls_id == -130 ||
               c.cls_id == -162);
      return m ? (*id = SP_BCLS_MODULE, SPL("Module")) : (*id = SP_BCLS_CLASS, SPL("Class"));
    }
    case SP_TAG_BIGINT: return (*id = SP_BCLS_INTEGER, SPL("Integer"));
    case SP_TAG_OBJ:
      /* an Array subclass instance boxed as its Array (#7449) */
      if (sp_bsub_cls_fn && sp_obj_cls_name_fn) {
        int k = sp_bsub_cls_fn(v);
        if (k >= 0) return sp_obj_cls_name_fn(k);
      }
      switch (v.cls_id) {
        case SP_BUILTIN_INT_ARRAY: case SP_BUILTIN_FLT_ARRAY:
        case SP_BUILTIN_STR_ARRAY: case SP_BUILTIN_SYM_ARRAY:
        case SP_BUILTIN_PTR_ARRAY: case SP_BUILTIN_POLY_ARRAY: return (*id = SP_BCLS_ARRAY, SPL("Array"));
        case SP_BUILTIN_STR_INT_HASH: case SP_BUILTIN_STR_STR_HASH:
        case SP_BUILTIN_INT_STR_HASH: case SP_BUILTIN_SYM_INT_HASH:
         case SP_BUILTIN_INT_INT_HASH:
        case SP_BUILTIN_SYM_STR_HASH: case SP_BUILTIN_STR_POLY_HASH:
        case SP_BUILTIN_SYM_POLY_HASH: case SP_BUILTIN_POLY_POLY_HASH: return (*id = SP_BCLS_HASH, SPL("Hash"));
        case SP_BUILTIN_RANGE: return (*id = SP_BCLS_RANGE, SPL("Range"));
        case SP_BUILTIN_FLOAT_RANGE: case SP_BUILTIN_STR_RANGE: return (*id = SP_BCLS_RANGE, SPL("Range"));
        case SP_BUILTIN_TIME: return (*id = SP_BCLS_TIME, SPL("Time"));
    case SP_BUILTIN_STRBUF: return (*id = SP_BCLS_STRING, SPL("String"));   /* (#3227) */
        case SP_BUILTIN_COMPLEX: return (*id = SP_BCLS_COMPLEX, SPL("Complex"));
        case SP_BUILTIN_RATIONAL: return (*id = SP_BCLS_RATIONAL, SPL("Rational"));
        case SP_BUILTIN_BIG_RATIONAL: return (*id = SP_BCLS_RATIONAL, SPL("Rational"));
        case SP_BUILTIN_REGEX: return (*id = SP_BCLS_REGEXP, SPL("Regexp"));
        case SP_BUILTIN_MATCHDATA: return (*id = SP_BCLS_MATCHDATA, SPL("MatchData"));   /* (#3641) */
        case SP_BUILTIN_OBJECT: return (*id = SP_BCLS_OBJECT, SPL("Object"));   /* a bare Object.new instance */
        case SP_BUILTIN_BASIC_OBJECT: return (*id = SP_BCLS_BASIC_OBJECT, SPL("BasicObject"));
        case SP_BUILTIN_PROC: return (*id = SP_BCLS_PROC, SPL("Proc"));
        /* a curried proc IS a Proc to Ruby (#3885) */
        case SP_BUILTIN_CURRY: return (*id = SP_BCLS_PROC, SPL("Proc"));
        case SP_BUILTIN_METHOD:
          return ((sp_BoundMethod *)v.v.p)->unbound ? SPL("UnboundMethod") : SPL("Method");   /* (#3692) */
        /* the FFI DSL's `:ptr` value: the class the ffi gem gives the same
           pointer; it answered a blank name (#12868) */
        case SP_BUILTIN_FOREIGN_PTR: return SPL("FFI::Pointer");
        /* a chain and a product report their own class, as the typed
           #class does */
        case SP_BUILTIN_ENUMERATOR: return sp_enum_class_name(v.v.p);
        case SP_BUILTIN_IO: {
          /* the handle kind names the class, through the same authority the
             typed .class emit uses -- a boxed socket must not report plain IO */
          sp_File *_iof = (sp_File *)v.v.p;
          if (_iof && _iof->mode &&
              (strcmp(_iof->mode, "stat") == 0 || strcmp(_iof->mode, "lstat") == 0))
            return SPL("File::Stat");
          return sp_io_kind_name(_iof);
        }
        /* The concurrency handles: a boxed one reached the default arm and
           answered an empty name, so `(:ok && queue).class` printed nothing
           and a method on it raised NoMethodError with a blank class (#3484).
           Mutex and Queue name themselves through the same helpers the typed
           `.class` emit uses, so a Monitor and a SizedQueue stay distinct. */
        case SP_BUILTIN_MUTEX: return sp_Mutex_class_name((sp_mutex *)v.v.p);
        case SP_BUILTIN_QUEUE: return sp_Queue_class_name((sp_queue *)v.v.p);
        case SP_BUILTIN_CONDVAR: return (*id = SP_BCLS_THREAD_CONDITIONVARIABLE, SPL("Thread::ConditionVariable"));
        case SP_BUILTIN_FIBER: return (*id = SP_BCLS_FIBER, SPL("Fiber"));
        case SP_BUILTIN_THREAD: return (*id = SP_BCLS_THREAD, SPL("Thread"));
        case SP_BUILTIN_DIR: return (*id = SP_BCLS_DIR, SPL("Dir"));
        case SP_BUILTIN_TIME_RANGE: case SP_BUILTIN_OBJ_RANGE: return (*id = SP_BCLS_RANGE, SPL("Range"));
        case SP_BUILTIN_TMS: return (*id = SP_BCLS_PROCESS_TMS, SPL("Process::Tms"));
        case SP_BUILTIN_OPENSTRUCT: return SPL("OpenStruct");
        /* These two had no arm of their own. They went unnoticed because their
           cls_ids collided with STRBUF and OPENSTRUCT, so a boxed one answered
           String / OpenStruct rather than nothing (#4158). */
        case SP_BUILTIN_ADDRINFO: return SPL("Addrinfo");
        case SP_BUILTIN_SOCKOPT: return SPL("Socket::Option");
        case SP_BUILTIN_PROCESS_STATUS: return (*id = SP_BCLS_PROCESS_STATUS, SPL("Process::Status"));
        case SP_BUILTIN_YIELDER: return SPL("Enumerator::Yielder");
        case SP_BUILTIN_RANDOM: return SPL("Random");
        case SP_BUILTIN_ARGF: return SPL("ARGF.class");
        case SP_BUILTIN_ENV: return SPL("Object");   /* ENV is an Object with singleton methods */
        case SP_BUILTIN_EXCEPTION: {
          /* a builtin exception class carries its id (sp_Exception.cls_id) */
          const sp_Exception *e = (const sp_Exception *)v.v.p;
          if (e && e->cls_id) *id = e->cls_id;
          return sp_exc_class_name((volatile struct sp_Exception_s *)v.v.p);
        }
        default: {
          sp_Class c = {v.cls_id};
          /* (an instance of a site class names the class made at run time it was built for) */
          sp_int k = sp_obj_rtclass_fn && sp_class_display_fn ? sp_obj_rtclass_fn(v) : -1;
          if (k >= 0) return sp_class_display_fn((sp_Class){(int)k, NULL});
          return sp_class_to_s(c);
        }
      }
    default: return (*id = SP_BCLS_OBJECT, SPL("Object"));
  }
}
/* ...and for a name the arm computes (an Enumerator's, an IO's), the id the
   table has for it */
const char *sp_poly_class_name_id(sp_RbVal v, int *id)
{
  const char *n = sp_poly_class_name_arm(v, id);
  if (*id == -1 && n) *id = sp_builtin_class_id_of(n);
  return n;
}
const char *sp_poly_class_name(sp_RbVal v)
{
  int id;
  return sp_poly_class_name_id(v, &id);
}

sp_RbVal sp_poly_slice(sp_RbVal a, sp_int start, sp_int len)
{
  if (sp_rbval_is_string(a)) {
    const char *bytes = sp_rbval_string_bytes(a);
    return sp_box_str_fresh(sp_str_sub_range(bytes ? bytes : sp_str_empty, start, len));
  }
  /* An Integer answers `n[start, len]`, the len-bit field starting at bit
     `start` -- the two-argument form of the bit read, which the typed arms
     have had all along. A boxed receiver fell past this to the nil default
     below, so `[255, nil][0][0, 4]` was nil where CRuby says 15, and the
     value went on being used as a number (#4742). */
  if (a.tag == SP_TAG_INT) {
    return sp_box_int(sp_int_bit_range(a.v.i, start, len));
  }
  if (a.tag == SP_TAG_BIGINT) {
    sp_Bigint *n = (sp_Bigint *)a.v.p;
    if (!n) return sp_box_nil();
    if (start < 0 || len < 0) return sp_box_int(0);
    { sp_Bigint *sh = sp_bigint_shr(n, (int64_t)start);
      sp_Bigint *m = sp_bigint_sub(sp_bigint_shl(sp_bigint_new_int(1), (int64_t)len),
                                   sp_bigint_new_int(1));
      return sp_box_int(sp_bigint_to_int(sp_bigint_and(sh, m))); }
  }
  /* A Symbol has `[]`: it answers its NAME sliced, as a String. Falling to
     the default below made `[:sym, nil][0][0, 4]` nil, which then went on
     being used as one. */
  if (a.tag == SP_TAG_SYM)
    return sp_box_str_fresh(sp_str_sub_range(sp_sym_to_s((sp_sym)a.v.i), start, len));
  /* Everything else here -- nil, a Float, true, false -- simply has no `[]`,
     and CRuby says so. The default used to answer nil for all of them, so a
     receiver that was never sliceable produced a value indistinguishable
     from an in-range miss, and the program carried it forward. (The Integer
     arm above notes the same thing about nil: a missing method, not a bit
     field.) */
  if (a.tag != SP_TAG_OBJ) sp_raise_poly_nomethod("[]", a);
  /* arr[start, negative] is nil in CRuby (the slice helpers would return []) */
  if (len < 0 && sp_poly_is_array_kind(a.cls_id)) return sp_box_nil();
  /* bm[a, b]: a boxed bound Method called with two int arguments (optcarrot's
     store dispatch table: `@store[addr][addr, value]`). The raw fn cast is
     only valid for a target whose stamped per-position ABI accepts a scalar
     at every fixed position (sp_bm_legacy_abi_ok); anything else (a
     rest/optional/keyword signature, a float/poly/struct parameter, or a
     pointer parameter the integer operands cannot fill) would read the wrong
     C types, so route it through the callable helper, which raises CRuby's
     NoMethodError instead of crashing (#4395). */
  if (a.cls_id == SP_BUILTIN_METHOD) {
    sp_BoundMethod *m = (sp_BoundMethod *)a.v.p;
    /* A poly-ABI target (stamped at bind time; the promote signature) takes
       the two operands boxed and answers boxed. Checked ahead of the legacy
       gate: under promote the legacy stamp is 0, and elsewhere the two are
       mutually exclusive by construction. */
    if (m->fn && sp_bm_poly_abi_ok(m, 2)) {
      sp_RbVal _a = sp_box_int(start), _b = sp_box_int(len);
      if (m->legacy_ret == SP_BM_RET_POLY) {
        if (m->recv_bound)
          return ((sp_RbVal (*)(void *, sp_RbVal, sp_RbVal))(uintptr_t)m->fn)((void *)m->self, _a, _b);
        return ((sp_RbVal (*)(sp_RbVal, sp_RbVal))(uintptr_t)m->fn)(_a, _b);
      }
      if (m->legacy_ret == SP_BM_RET_NIL) {   /* a C void function: wasm checks the signature */
        if (m->recv_bound) ((void (*)(void *, sp_RbVal, sp_RbVal))(uintptr_t)m->fn)((void *)m->self, _a, _b);
        else ((void (*)(sp_RbVal, sp_RbVal))(uintptr_t)m->fn)(_a, _b);
        return sp_box_nil();
      }
      if (m->recv_bound)
        return sp_bm_box_ret(m, sp_bm_norm_ret(m, ((sp_int (*)(void *, sp_RbVal, sp_RbVal))(uintptr_t)m->fn)((void *)m->self, _a, _b)));
      return sp_bm_box_ret(m, sp_bm_norm_ret(m, ((sp_int (*)(sp_RbVal, sp_RbVal))(uintptr_t)m->fn)(_a, _b)));
    }
    /* The two operands are sp_int, so the target's fixed positions must be the
       int token (or the TY_UNKNOWN wildcard), not some other scalar kind. */
    if (sp_bm_legacy_abi_ok(m, 2, "0000000100000001")) {
      /* A top-level method has no self; its C signature leads with the first
         parameter, so the self-ful cast would shift both operands (#4395). A
         poly return is an sp_RbVal in two registers, so it takes its own cast. */
      if (m->legacy_ret == SP_BM_RET_POLY) {
        if (m->recv_bound)
          return ((sp_RbVal (*)(void *, sp_int, sp_int))(uintptr_t)m->fn)((void *)m->self, start, len);
        return ((sp_RbVal (*)(sp_int, sp_int))(uintptr_t)m->fn)(start, len);
      }
      /* a nil-returning target is a C void function, and wasm checks the
         callee's signature at the call (sp_method_proc_tramp has the same arm) */
      if (m->legacy_ret == SP_BM_RET_NIL) {
        if (m->recv_bound) ((void (*)(void *, sp_int, sp_int))(uintptr_t)m->fn)((void *)m->self, start, len);
        else ((void (*)(sp_int, sp_int))(uintptr_t)m->fn)(start, len);
        return sp_box_nil();
      }
      if (m->recv_bound)
        return sp_bm_box_ret(m, ((sp_int (*)(void *, sp_int, sp_int))(uintptr_t)m->fn)((void *)m->self, start, len));
      return sp_bm_box_ret(m, ((sp_int (*)(sp_int, sp_int))(uintptr_t)m->fn)(start, len));
    }
    _sp_proc_poly_args[0] = sp_box_int(start);
    _sp_proc_poly_args[1] = sp_box_int(len);
    sp_int slots[2]; slots[0] = start; slots[1] = len;
    return sp_poly_callable_call(a, 2, slots);
  }
  /* Proc#[] is #call: a two-int slice on a callable is a two-argument call.
     The emitter sends only statically-Integer operands here, so a boxed Proc
     previously fell into the array switch and answered nil (#4395). */
  if (a.v.p && (a.cls_id == SP_BUILTIN_PROC || a.cls_id == SP_BUILTIN_CURRY)) {
    _sp_proc_poly_args[0] = sp_box_int(start);
    _sp_proc_poly_args[1] = sp_box_int(len);
    sp_int slots[16];
    slots[0] = start;
    slots[1] = len;
    return sp_poly_callable_call(a, 2, slots);
  }
  switch (a.cls_id) {
    case SP_BUILTIN_INT_ARRAY:  return sp_box_int_array(sp_IntArray_slice((sp_IntArray*)a.v.p, start, len));
    case SP_BUILTIN_FLT_ARRAY:  return sp_box_float_array(sp_FloatArray_slice((sp_FloatArray*)a.v.p, start, len));
    case SP_BUILTIN_STR_ARRAY:  return sp_box_str_array(sp_StrArray_slice((sp_StrArray*)a.v.p, start, len));
    case SP_BUILTIN_POLY_ARRAY: return sp_box_poly_array(sp_PolyArray_slice((sp_PolyArray*)a.v.p, start, len));
    /* a slice of a pointer array is a fresh general Array of the same rows or
       objects, by reference (#4486) */
    case SP_BUILTIN_PTR_ARRAY:  return sp_box_poly_array(sp_PolyArray_slice(sp_PtrArray_to_poly((sp_PtrArray*)a.v.p), start, len));
    default: return sp_box_nil();
  }
}

/* the inspect pp prints: sp_poly_inspect with the program's own
   Array#inspect left out, for v and what it holds */
const char *sp_pp_inspect(sp_RbVal v) {
  int was = sp_pp_printing;
  sp_pp_printing = 1;
  const char *r = sp_poly_inspect(v);
  sp_pp_printing = was;
  return r;
}
const char *sp_poly_inspect(sp_RbVal v)
{
  switch (v.tag) {
    case SP_TAG_INT:  return sp_int_to_s(v.v.i);
    case SP_TAG_FLT:  return sp_float_to_s(v.v.f);
    /* true.inspect is true.to_s, the frozen one; nil.inspect is a new "nil" */
    case SP_TAG_BOOL: return v.v.b ? sp_str_frozen_true : sp_str_frozen_false;
    case SP_TAG_NIL:  return SPL("nil");
    case SP_TAG_SYM:  return sp_sym_inspect((sp_sym)v.v.i);
    case SP_TAG_ENCODING: return sp_encoding_inspect_name(v.v.s ? v.v.s : "");
    /* (the class's own self.inspect runs as outside a pp: SP_PP_USER) */
    case SP_TAG_CLASS: return SP_PP_USER(sp_class_val_user(v, sp_class_user_inspect_fn));
    case SP_TAG_BIGINT: return sp_bigint_to_s((sp_Bigint *)v.v.p);
    case SP_TAG_OBJ:
      /* an Array of any kind, where the program reopens Array#inspect */
      if (sp_array_user_inspect_fn && !sp_pp_printing && sp_poly_is_array_kind(v.cls_id)) {
        const char *r = sp_array_user_inspect_fn(v);
        if (r) return r;
      }
 /* Built-in container / value-type tags get their typed inspect
    helper. Matches the dispatch shape in sp_poly_to_s above and the
    `puts` poly arm earlier in this file; without it, a Range / Time
    / typed Array stored as an sp_RbVal value (e.g. a sym_poly_hash
    that mixes `200..299` and `404`) reported "#<Object>" from
    `.inspect`, which was both wrong for CRuby parity and useless
    for debugging. */
      switch (v.cls_id) {
        case SP_BUILTIN_INT_ARRAY: return sp_IntArray_inspect((sp_IntArray *)v.v.p);
        case SP_BUILTIN_FLT_ARRAY: return sp_FloatArray_inspect((sp_FloatArray *)v.v.p);
        case SP_BUILTIN_STR_ARRAY: return sp_StrArray_inspect((sp_StrArray *)v.v.p);
        case SP_BUILTIN_SYM_ARRAY: return sp_SymArray_inspect((sp_IntArray *)v.v.p);
        case SP_BUILTIN_PTR_ARRAY: return sp_PtrArray_inspect_k((sp_PtrArray *)v.v.p);
        case SP_BUILTIN_POLY_ARRAY: return sp_PolyArray_inspect((sp_PolyArray *)v.v.p);
        case SP_BUILTIN_RANGE:     return sp_Range_inspect((sp_Range *)v.v.p);
        case SP_BUILTIN_FLOAT_RANGE: return sp_frange_inspect(*(sp_FloatRange *)v.v.p);
        case SP_BUILTIN_STR_RANGE: return sp_srange_inspect(sp_srange_value(v.v.p));
        case SP_BUILTIN_TIME:      return sp_poly_time_display(v, 1, NULL);
      case SP_BUILTIN_STRBUF: return sp_str_inspect(sp_String_cstr((sp_String *)v.v.p));   /* (#3227) */
      case SP_BUILTIN_METHOD: return sp_method_desc_cstr((sp_BoundMethod *)v.v.p);
      case SP_BUILTIN_PROC: return sp_proc_inspect((sp_Proc *)v.v.p);
      case SP_BUILTIN_CURRY: return sp_curry_inspect((sp_Curry *)v.v.p);
        case SP_BUILTIN_COMPLEX:   return sp_complex_inspect(*(sp_Complex *)v.v.p);
        case SP_BUILTIN_RATIONAL:  return sp_rational_inspect(*(sp_Rational *)v.v.p);
        case SP_BUILTIN_BIG_RATIONAL:  return sp_brat_inspect((sp_BigRational *)v.v.p);
        case SP_BUILTIN_REGEX:     return sp_re_inspect_str(v.v.p);
        case SP_BUILTIN_MATCHDATA: return sp_MatchData_inspect((sp_MatchData *)v.v.p);
        case SP_BUILTIN_EXCEPTION: return sp_exc_inspect(v.v.p);
        case SP_BUILTIN_IO:        return sp_File_inspect((sp_File *)v.v.p);
        case SP_BUILTIN_STR_INT_HASH:  return sp_StrIntHash_inspect((sp_StrIntHash *)v.v.p);
        case SP_BUILTIN_STR_STR_HASH:  return sp_StrStrHash_inspect((sp_StrStrHash *)v.v.p);
        case SP_BUILTIN_INT_STR_HASH:  return sp_IntStrHash_inspect((sp_IntStrHash *)v.v.p);
        case SP_BUILTIN_INT_INT_HASH:  return sp_IntIntHash_inspect((sp_IntIntHash *)v.v.p);
        case SP_BUILTIN_STR_POLY_HASH: return sp_StrPolyHash_inspect((sp_StrPolyHash *)v.v.p);
        case SP_BUILTIN_SYM_POLY_HASH: return sp_SymPolyHash_inspect((sp_SymPolyHash *)v.v.p);
        case SP_BUILTIN_POLY_POLY_HASH: return sp_PolyPolyHash_inspect((sp_PolyPolyHash *)v.v.p);
        case SP_BUILTIN_OPENSTRUCT: return sp_OpenStruct_inspect((struct sp_OpenStruct_s *)v.v.p);
        case SP_BUILTIN_ENUMERATOR: return sp_enum_inspect_boxed(v);
        case SP_BUILTIN_TIME_RANGE: return sp_trange_inspect((sp_TimeRange *)v.v.p);
        case SP_BUILTIN_OBJ_RANGE: return sp_orange_inspect((sp_ObjRange *)v.v.p);
        /* #<Dir:PATH>, as the typed Dir's inspect renders it (#3250) */
        case SP_BUILTIN_DIR: {
          const char *_dp = v.v.p ? ((sp_Dir *)v.v.p)->path : NULL;
          return sp_sprintf("#<Dir:%s>", _dp ? _dp : "");
        }
        case SP_BUILTIN_FIBER:  return sp_Fiber_inspect((sp_Fiber *)v.v.p);
        case SP_BUILTIN_THREAD: return sp_Thread_inspect((sp_thread *)v.v.p);
        case SP_BUILTIN_ARGF:   return SPL("ARGF");
        /* ENV inspects as the Hash of what it holds now */
        case SP_BUILTIN_ENV:    return sp_StrStrHash_inspect(sp_env_to_h());
        /* the typed form's rendering, which lists the ivars a program set */
        case SP_BUILTIN_RANDOM: if (v.v.p) return sp_Random_inspect((sp_Random *)v.v.p); return SPL("#<Object>");
        /* Process::Status#inspect ("#<Process::Status: pid N exit 3>"): a boxed
           one (an element of an Array) showed the address below */
        case SP_BUILTIN_PROCESS_STATUS: return sp_process_status_str((sp_ProcessStatus *)v.v.p, 1);
        default:
          /* a user object: the generated per-class ivar walk renders
             #<Name:0x... @a=..., ...> like CRuby's default inspect */
          if (v.cls_id >= 0 && sp_obj_inspect_fn && v.v.p) {
            SP_GC_ROOT_RBVAL(v);   /* across the user #inspect or the ivar walk, as for #to_s */
            int found;
            sp_RbVal r = sp_obj_inspect_fn(v.cls_id, v.v.p, &found);
            if (found) return sp_poly_to_s(r);
          }
          if (v.cls_id == SP_BUILTIN_OBJECT && v.v.p && v.v.p == sp_main_obj) return SPL("main");
          if ((v.cls_id >= 0 || v.cls_id == SP_BUILTIN_OBJECT) && v.v.p)
            return sp_sprintf("#<%s:0x%016llx>", sp_poly_obj_class_display(v),
                              (unsigned long long)(uintptr_t)v.v.p);
          /* a builtin handle with no inspect of its own (a Fiber, a Queue, a
             Mutex): name it rather than answering the useless "#<Object>" --
             the tag knows what it is, and CRuby's default inspect is this
             shape too */
          if (v.v.p) {
            const char *bn = sp_poly_class_name(v);
            if (bn && bn[0])
              return sp_sprintf("#<%s:0x%016llx>", bn, (unsigned long long)(uintptr_t)v.v.p);
          }
          return SPL("#<Object>");
      }
    default:          return sp_str_empty;
  }
}

sp_StrPolyHash*sp_StrPolyHash_merge(sp_StrPolyHash*a,sp_StrPolyHash*b)
{SP_GC_ROOT(a);SP_GC_ROOT(b);sp_StrPolyHash*r=sp_StrPolyHash_new();r->default_v=a->default_v;r->dproc=a->dproc;r->dproc_self=a->dproc_self;for(sp_int i=0;i<a->len;i++)sp_StrPolyHash_set(r,a->order[i],sp_StrPolyHash_get(a,a->order[i]));for(sp_int i=0;i<b->len;i++)sp_StrPolyHash_set(r,b->order[i],sp_StrPolyHash_get(b,b->order[i]));return r;}

sp_StrPolyHash*sp_StrPolyHash_dup(sp_StrPolyHash*h)
{if(!h)return NULL;SP_GC_ROOT(h);sp_StrPolyHash*r=sp_StrPolyHash_new();r->default_v=h->default_v;r->dproc=h->dproc;r->dproc_self=h->dproc_self;for(sp_int i=0;i<h->len;i++)sp_StrPolyHash_set(r,h->order[i],sp_StrPolyHash_get(h,h->order[i]));return r;}

void sp_StrPolyHash_clear(sp_StrPolyHash*h)
{ sp_gc_wb((void*)h);if (SP_UNLIKELY(!h)) sp_nil_recv("clear");for(sp_int i=0;i<h->cap;i++)h->keys[i]=NULL;h->len=0;}

const char*sp_StrPolyHash_inspect(sp_StrPolyHash*h)
{return h?sp_inspect_container(sp_box_obj(h,SP_BUILTIN_STR_POLY_HASH)):SPL("nil");}

sp_StrStrHash *sp_StrPolyHash_to_s_values(sp_StrPolyHash *h)
{
  SP_GC_ROOT(h);
  sp_String *default_value = h && h->default_v.tag != SP_TAG_NIL ? sp_String_new_shared(sp_poly_to_s(h->default_v)) : NULL;
  sp_StrStrHash *r = sp_StrStrHash_new_with_default_e(default_value);
  SP_GC_ROOT(r);
  if (h) for (sp_int i = 0; i < h->len; i++) {
    const char *k = h->order[i];
    sp_StrStrHash_set_e(r, k, sp_String_new_shared(sp_poly_to_s(sp_StrPolyHash_get(h, k))));
  }
  return r;
}

/* The text sub/gsub put in for a match a Hash of any keys maps: the value
   #[] reads for it (a default proc runs, and may store the key), as its
   to_s, nil's "" included */
const char *sp_PolyPolyHash_repl(sp_PolyPolyHash *h, const char *key)
{
  SP_GC_ROOT(h);
  return sp_poly_to_s(sp_PolyPolyHash_get(h, sp_box_str_new(key)));
}

sp_SymPolyHash*sp_SymPolyHash_merge(sp_SymPolyHash*a,sp_SymPolyHash*b)
{SP_GC_ROOT(a);SP_GC_ROOT(b);sp_SymPolyHash*r=sp_SymPolyHash_new();r->default_v=a->default_v;r->dproc=a->dproc;r->dproc_self=a->dproc_self;for(sp_int i=0;i<a->len;i++)sp_SymPolyHash_set(r,a->order[i],sp_SymPolyHash_get(a,a->order[i]));for(sp_int i=0;i<b->len;i++)sp_SymPolyHash_set(r,b->order[i],sp_SymPolyHash_get(b,b->order[i]));return r;}

sp_OpenStruct *sp_OpenStruct_dup(sp_OpenStruct *o, int keep_frozen)
{
  if(!o) return NULL;
  SP_GC_ROOT(o);
  sp_SymPolyHash *t=sp_OpenStruct_to_h(o); SP_GC_ROOT(t);
  sp_OpenStruct *r=sp_OpenStruct_new_from(t);
  if(keep_frozen&&sp_gc_is_frozen(o)) sp_gc_freeze(r);
  return r;
}

const char *sp_OpenStruct_inspect(sp_OpenStruct *o)
{
  SP_GC_ROOT(o);      /* o may be the caller's bare temporary; the rendering allocates */
  /* an OpenStruct reached from inside itself renders as the ellipsis and stops,
     as CRuby's does: `#<OpenStruct a=1, me=#<OpenStruct ...>>` */
  if(o&&sp_poly_recur_seen(SP_POLY_RECUR_INSPECT,o,NULL)) return (&("\xff" "#<OpenStruct ...>")[1]);
  int rmark=o?sp_poly_recur_push(SP_POLY_RECUR_INSPECT,o,NULL):-1;
  sp_String *s=sp_String_new(""); SP_GC_ROOT(s);
  sp_String_append(s,"#<OpenStruct");
  if(o&&o->tbl) for(sp_int i=0;i<o->tbl->len;i++){
    sp_sym k=o->tbl->order[i];
    sp_String_append(s, i==0?" ":", ");
    sp_String_append(s, sp_sym_to_s(k));
    sp_String_append(s, "=");
    sp_String_append(s, sp_poly_inspect(sp_SymPolyHash_get(o->tbl,k)));
  }
  sp_String_append(s,">");
  if(rmark>=0) sp_poly_recur_pop(rmark);
  /* an independent GC heap string, not the sp_String's own buffer: the wrapper
     is unrooted on return and its data would dangle if the result is stored. */
  return sp_str_concat(sp_String_cstr(s), (&("\xff")[1]));
}

sp_SymPolyHash*sp_SymPolyHash_dup(sp_SymPolyHash*h)
{if(!h)return NULL;sp_SymPolyHash*r=sp_SymPolyHash_new();r->default_v=h->default_v;r->dproc=h->dproc;r->dproc_self=h->dproc_self;for(sp_int i=0;i<h->len;i++)sp_SymPolyHash_set(r,h->order[i],sp_SymPolyHash_get(h,h->order[i]));return r;}

void sp_SymPolyHash_clear(sp_SymPolyHash*h)
{if (SP_UNLIKELY(!h)) sp_nil_recv("clear");for(sp_int i=0;i<h->cap;i++)h->keys[i]=-1;h->len=0;}

const char*sp_SymPolyHash_inspect(sp_SymPolyHash*h)
{return h?sp_inspect_container(sp_box_obj(h,SP_BUILTIN_SYM_POLY_HASH)):SPL("nil");}

sp_PolyPolyHash*sp_PolyPolyHash_merge(sp_PolyPolyHash*a,sp_PolyPolyHash*b)
{SP_GC_ROOT(a);SP_GC_ROOT(b);if (SP_UNLIKELY(!a)) sp_nil_recv("merge");sp_PolyPolyHash*r=sp_PolyPolyHash_new();SP_GC_ROOT(r);r->default_v=a->default_v;r->dproc=a->dproc;r->dproc_self=a->dproc_self;for(sp_int i=0;i<a->len;i++){sp_int idx=a->order[i];sp_PolyPolyHash_set(r,a->keys[idx],a->vals[idx]);}if(b){for(sp_int i=0;i<b->len;i++){sp_int idx=b->order[i];sp_PolyPolyHash_set(r,b->keys[idx],b->vals[idx]);}}return r;}

void sp_PolyPolyHash_clear(sp_PolyPolyHash*h)
{if (SP_UNLIKELY(!h)) sp_nil_recv("clear");for(sp_int i=0;i<h->cap;i++)h->occ[i]=0;h->len=0;}

sp_RbVal sp_poly_clear(sp_RbVal v)
{
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_QUEUE && v.v.p) { sp_Queue_clear((sp_queue *)v.v.p); return v; }
  /* ENV#clear: the environment emptied, ENV itself answered (a boxed ENV's
     clear is not read through its snapshot: the call takes its receiver
     back, emit_call_env_box_read) */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENV) { (void)sp_env_clear(); return v; }
  /* String#clear on a plain string box: a fresh empty string the receiver
     takes back, as the typed clear builds; a frozen one raises. It answered
     the box untouched. */
  sp_poly_coll_chk(v, "clear");
  sp_poly_hash_check_mutable(v);
  if (v.tag != SP_TAG_OBJ || !v.v.p) return v;
  /* a frozen Array raises, as the typed clear does; it was emptied */
  if (sp_poly_is_array_kind(v.cls_id) && sp_poly_array_frozen(v)) sp_raise_frozen_array_at(v.v.p, v.cls_id);
  switch (v.cls_id) {
    case SP_BUILTIN_INT_ARRAY:      ((sp_IntArray *)v.v.p)->len = 0; break;
    case SP_BUILTIN_FLT_ARRAY:      ((sp_FloatArray *)v.v.p)->len = 0; break;
    case SP_BUILTIN_STR_ARRAY:      ((sp_StrArray *)v.v.p)->len = 0; break;
    case SP_BUILTIN_POLY_ARRAY:     ((sp_PolyArray *)v.v.p)->len = 0; break;
    case SP_BUILTIN_PTR_ARRAY:      ((sp_PtrArray *)v.v.p)->len = 0; break;
    case SP_BUILTIN_STRBUF: {
      sp_String *_m = (sp_String *)v.v.p;
      if (sp_String_is_immutable(_m)) { sp_raise_frozen_str(_m->data); break; }
      _m->len = 0; _m->data[0] = 0; sp_fd_publish(_m);
      break;
    }
    case SP_BUILTIN_STR_INT_HASH:   sp_StrIntHash_clear((sp_StrIntHash *)v.v.p); break;
    case SP_BUILTIN_STR_STR_HASH:   sp_StrStrHash_clear((sp_StrStrHash *)v.v.p); break;
    case SP_BUILTIN_INT_STR_HASH:   sp_IntStrHash_clear((sp_IntStrHash *)v.v.p); break;
    case SP_BUILTIN_INT_INT_HASH:   sp_IntIntHash_clear((sp_IntIntHash *)v.v.p); break;
    case SP_BUILTIN_STR_POLY_HASH:  sp_StrPolyHash_clear((sp_StrPolyHash *)v.v.p); break;
    case SP_BUILTIN_SYM_POLY_HASH:  sp_SymPolyHash_clear((sp_SymPolyHash *)v.v.p); break;
    case SP_BUILTIN_POLY_POLY_HASH: sp_PolyPolyHash_clear((sp_PolyPolyHash *)v.v.p); break;
    default: sp_raise_nomethod(sp_nomethod_msg("clear", v)); break;
  }
  return v;
}

sp_RbVal sp_poly_slice_or_call(sp_RbVal v, sp_RbVal a, sp_RbVal b)
{
  /* A Regexp indexes either a String's bytes or a Symbol's name. */
  if (a.tag == SP_TAG_OBJ && a.v.p && a.cls_id == SP_BUILTIN_REGEX &&
      (sp_rbval_is_string(v) || v.tag == SP_TAG_SYM)) {
    mrb_regexp_pattern *pattern = a.v.p;
    const char *subject = v.tag == SP_TAG_SYM ? sp_sym_to_s((sp_sym)v.v.i)
                                             : sp_rbval_string_bytes(v);
    if (b.tag == SP_TAG_INT) {
      if (sp_re_match(pattern, subject ? subject : sp_str_empty) < 0) return sp_box_nil();
      sp_int n = sp_re_group_nth(b.v.i);
      if (n == 0) return sp_box_str_new(sp_re_match_str);
      if (n >= 1 && n <= 9) return sp_box_str_new(sp_re_captures[n]);
      return sp_box_nil();
    }
    if (sp_rbval_is_string(b) || b.tag == SP_TAG_SYM) {
      const char *name = b.tag == SP_TAG_SYM ? sp_sym_to_s((sp_sym)b.v.i)
                                            : sp_rbval_string_bytes(b);
      SP_GC_ROOT_STR(name);
      if (sp_re_match(pattern, subject ? subject : sp_str_empty) < 0) return sp_box_nil();
      return sp_box_str_new(sp_re_named_capture(pattern, name ? name : sp_str_empty));
    }
  }
  /* a Method's [] too: its arguments of any kind are the call's, where
     sp_poly_slice took a String for an index and raised TypeError (#6179) */
  if (v.tag == SP_TAG_OBJ && v.v.p &&
      (v.cls_id == SP_BUILTIN_PROC || v.cls_id == SP_BUILTIN_CURRY || v.cls_id == SP_BUILTIN_METHOD)) {
    _sp_proc_poly_args[0] = a;
    _sp_proc_poly_args[1] = b;
    sp_int slots[16];
    slots[0] = sp_poly_slot_i(a);
    slots[1] = sp_poly_slot_i(b);
    return sp_poly_callable_call(v, 2, slots);
  }
  return sp_poly_slice(v, sp_poly_arg_int_chk(a), sp_poly_arg_int_chk(b));
}

/* Object's copy machinery allocates a receiver before initialize_copy fails.
   Do not copy a queue's synchronization state or return the original handle. */
sp_queue *sp_Queue_copy_error(sp_queue *q) {
  if (!q) return NULL;  /* a nullable typed receiver is nil, whose copy is nil */
  SP_GC_ROOT(q);
  sp_queue *copy = sp_Queue_max(q) > 0 ? sp_SizedQueue_new(sp_Queue_max(q)) : sp_Queue_new();
  SP_GC_ROOT(copy);
  sp_RbVal original = sp_box_obj(q, SP_BUILTIN_QUEUE);
  sp_raise_nomethod(sp_nomethod_msg_args("initialize_copy", sp_box_obj(copy, SP_BUILTIN_QUEUE), 1, &original));
  return NULL;
}

sp_RbVal sp_poly_dup(sp_RbVal v, int keep_frozen)
{
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_QUEUE && v.v.p)
    sp_Queue_copy_error((sp_queue *)v.v.p);
#ifdef SP_CEXT
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0 && sp_cext_data_class_fn && sp_cext_data_class_fn(v.cls_id))
    return sp_cext_duplicate(v, keep_frozen);
#endif
  if (sp_bsub_dup_hook && v.tag == SP_TAG_OBJ && v.v.p) {
    sp_bool handled = FALSE;
    sp_RbVal r = sp_bsub_dup_hook(v, keep_frozen, &handled);
    if (handled) return r;
  }
  if (v.tag == SP_TAG_OBJ && v.v.p &&
      (v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_FLOAT_RANGE || v.cls_id == SP_BUILTIN_STR_RANGE))
    return sp_range_dup(v, keep_frozen);
  /* a Time is a reference: its copy is a new Time a later localtime / utc
     changes apart */
  if (v.tag == SP_TAG_OBJ && v.v.p && v.cls_id == SP_BUILTIN_TIME)
    return sp_box_time(sp_time_dup((sp_Time *)v.v.p));

  /* Hash#dup/#clone on a boxed hash: a shallow copy of the same variant. The
     hash went out as-is, so a `dup` taken to keep the caller's hash intact
     aliased it and every write through the copy landed in the original
     (#4646: a parameter typed poly by a recursive call cycle). */
  if (v.tag == SP_TAG_OBJ && v.v.p && sp_poly_is_hash_kind(v.cls_id)) {
    void *p = v.v.p; SP_GC_ROOT(p);
    switch (v.cls_id) {
      case SP_BUILTIN_STR_INT_HASH:  v.v.p = sp_StrIntHash_dup((sp_StrIntHash *)p); break;
      case SP_BUILTIN_STR_STR_HASH:  v.v.p = sp_StrStrHash_dup((sp_StrStrHash *)p); break;
      case SP_BUILTIN_INT_STR_HASH:  v.v.p = sp_IntStrHash_dup((sp_IntStrHash *)p); break;
      case SP_BUILTIN_INT_INT_HASH:  v.v.p = sp_IntIntHash_dup((sp_IntIntHash *)p); break;
      case SP_BUILTIN_STR_POLY_HASH: v.v.p = sp_StrPolyHash_dup((sp_StrPolyHash *)p); break;
      case SP_BUILTIN_SYM_POLY_HASH: v.v.p = sp_SymPolyHash_dup((sp_SymPolyHash *)p); break;
      case SP_BUILTIN_POLY_POLY_HASH: v.v.p = sp_PolyPolyHash_dup((sp_PolyPolyHash *)p); break;
    }
    if (keep_frozen && sp_gc_is_frozen(p)) sp_gc_freeze(v.v.p);
    return v;
  }
  /* Array#dup/#clone on a boxed array (read out of a poly container): a shallow
     copy of the same kind. A raw struct memcpy (the user-object path below)
     would share the element buffer, so the copy would alias -- mutating it
     would corrupt the original. */
  if (v.tag == SP_TAG_OBJ && v.v.p && sp_poly_is_array_kind(v.cls_id)) {
    switch (v.cls_id) {
      case SP_BUILTIN_POLY_ARRAY: v.v.p = sp_PolyArray_dup((sp_PolyArray *)v.v.p); break;
      case SP_BUILTIN_INT_ARRAY: {
        sp_IntArray *a = (sp_IntArray *)v.v.p; SP_GC_ROOT(a);
        sp_IntArray *r = sp_IntArray_new();
        SP_GC_ROOT(r);
        for (sp_int i = 0; i < a->len; i++) sp_IntArray_push_o(r, sp_IntArray_oget(a, i));
        if (keep_frozen && a->frozen) r->frozen = 1;
        v.v.p = r; break;
      }
      case SP_BUILTIN_STR_ARRAY: {
        sp_StrArray *a = (sp_StrArray *)v.v.p; SP_GC_ROOT(a);
        sp_StrArray *r = sp_StrArray_new();
        for (sp_int i = 0; i < a->len; i++) sp_StrArray_push_e(r, a->data[i]);
        if (keep_frozen && a->frozen) r->frozen = 1;
        v.v.p = r; break;
      }
      case SP_BUILTIN_FLT_ARRAY: {
        sp_FloatArray *a = (sp_FloatArray *)v.v.p; SP_GC_ROOT(a);
        sp_FloatArray *r = sp_FloatArray_new();
        SP_GC_ROOT(r);
        for (sp_int i = 0; i < a->len; i++) sp_FloatArray_push_o(r, sp_FloatArray_oget(a, i));
        if (keep_frozen && a->frozen) r->frozen = 1;
        v.v.p = r; break;
      }
      case SP_BUILTIN_PTR_ARRAY: {
        /* a shallow copy of the same kind, its stamp carried over (#4486) */
        sp_PtrArray *a = (sp_PtrArray *)v.v.p; SP_GC_ROOT(a);
        sp_PtrArray *r = sp_PtrArray_new_scan(a->scan_elem);
        r->elem_kind = a->elem_kind; r->elem_cls = a->elem_cls;
        for (sp_int i = 0; i < a->len; i++) sp_PtrArray_push(r, a->data[i]);
        if (keep_frozen && a->frozen) r->frozen = 1;
        v.v.p = r; break;
      }
    }
    return v;
  }
  /* IO#dup/#clone on a boxed IO: a handle on its own descriptor */
  if (v.tag == SP_TAG_OBJ && v.v.p && v.cls_id == SP_BUILTIN_IO) {
    v.v.p = sp_File_dup((sp_File *)v.v.p, keep_frozen);
    return v;
  }
  /* Dir#dup on a boxed Dir: a distinct Dir with no stream and no path */
  if (!keep_frozen && v.tag == SP_TAG_OBJ && v.v.p && v.cls_id == SP_BUILTIN_DIR) {
    v.v.p = sp_dir_dup_handle((sp_Dir *)v.v.p);
    return v;
  }
  /* OpenStruct#dup/#clone on a boxed OpenStruct: a copy over its own member
     table. Its cls_id is a builtin's, so the user-object copy below skips it
     and the original came back. */
  if (v.tag == SP_TAG_OBJ && v.v.p && v.cls_id == SP_BUILTIN_OPENSTRUCT) {
    v.v.p = sp_OpenStruct_dup((sp_OpenStruct *)v.v.p, keep_frozen);
    return v;
  }
  /* String#dup/#clone on a boxed shared handle (#6179): a new handle over a
     copy of the bytes, its ASCII-8BIT tag kept and its frozen flag only for
     clone. Its cls_id is a builtin's, so the user-object copy below skipped
     it and the handle itself came back: an append to the "copy" landed in
     the original, and `clone(freeze: false)` of a frozen String stayed
     frozen. */
  if (v.tag == SP_TAG_OBJ && v.v.p && v.cls_id == SP_BUILTIN_STRBUF) {
    sp_String *h = (sp_String *)v.v.p; SP_GC_ROOT(h);
    sp_String *n = sp_String_new_unfrozen(sp_String_cstr(h));
    if (keep_frozen && sp_String_is_frozen(h)) sp_String_freeze(n);
    v.v.p = n;
    return v;
  }
  if (v.tag == SP_TAG_OBJ && v.v.p &&
      (v.cls_id >= 0 || v.cls_id == SP_BUILTIN_OBJECT)) {
    sp_gc_hdr *h = (sp_gc_hdr *)((char *)v.v.p - sizeof(sp_gc_hdr));
    size_t payload = h->size - sizeof(sp_gc_hdr);
    void *src = v.v.p;
    SP_GC_ROOT(src);
    void *n = sp_gc_alloc(payload, h->finalize, h->scan);
    memcpy(n, src, payload);
    /* a bare Object's ivars are its own table: the copy takes a copy */
    if (v.cls_id == SP_BUILTIN_OBJECT && ((sp_Object *)n)->ivars) {
      SP_GC_ROOT(n);
      sp_SymPolyHash *t = sp_SymPolyHash_dup(((sp_Object *)n)->ivars);
      sp_gc_wb(n);   /* the copy can collect and promote the rooted object */
      ((sp_Object *)n)->ivars = t;
    }
    if (sp_user_init_copy_hook) { SP_GC_ROOT(n); sp_RbVal r = v; r.v.p = n; sp_user_init_copy_hook(r, v); }
    if (keep_frozen && h->frozen)
      ((sp_gc_hdr *)((char *)n - sizeof(sp_gc_hdr)))->frozen = 1;
    v.v.p = n;
  }
  return v;
}

/* Each pair of src stored into dst as a boxed `dst[k] = v` stores it
   (sp_poly_set_poly): a typed variant takes a String key or value that comes
   as a shared handle by its contents, and refuses a key or value of another
   kind. Its own switch tested only the byte tag, so a String value read from
   a String-valued source as its handle was refused as no String
   (`h.merge!(*[{"c" => "d"}, {"e" => "f"}])`). */
void sp_poly_hash_merge_into(sp_RbVal dst, sp_RbVal src)
{
  if (dst.tag != SP_TAG_OBJ || !sp_poly_is_hash_kind(dst.cls_id)) return;
  if (src.tag != SP_TAG_OBJ || !sp_poly_is_hash_kind(src.cls_id)) return;
  SP_GC_ROOT_RBVAL(dst); SP_GC_ROOT_RBVAL(src);
  sp_int n = sp_poly_length(src);
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal k, v;
    sp_poly_hash_pair(src, i, &k, &v);
    sp_poly_set_poly(dst, k, v);
  }
}

sp_RbVal sp_kw_splat_check(sp_RbVal h, const char *const *mem, int n, const unsigned char *lit, int is_data)
{
  SP_GC_ROOT_RBVAL(h);
  char buf[1024]; size_t len = 0; int cnt = 0;
  buf[0] = 0;
  sp_int nk = sp_poly_length(h);
  if (is_data) {
    for (sp_int j = 0; j < nk; j++) {
      sp_RbVal k, v;
      sp_poly_hash_pair(h, j, &k, &v);
      sp_poly_to_name(k);
    }
    for (int i = 0; i < n; i++) {
      if (lit && lit[i]) continue;
      int f = 0;
      for (sp_int j = 0; j < nk && !f; j++) {
        sp_RbVal k, v;
        sp_poly_hash_pair(h, j, &k, &v);
        f = strcmp(sp_kw_key_name(k), mem[i]) == 0;
      }
      if (f) continue;
      if (len < sizeof buf) len += (size_t)snprintf(buf + len, sizeof buf - len, "%s:%s", cnt ? ", " : "", mem[i]);
      cnt++;
    }
    if (cnt) sp_raise_kw_error("missing", cnt, buf);
  }
  sp_PolyPolyHash *named = NULL;
  SP_GC_ROOT(named);
  for (sp_int j = 0; j < nk && !is_data && !named; j++) {
    sp_RbVal k, v;
    sp_poly_hash_pair(h, j, &k, &v);
    if (!sp_kw_key_name(k)) named = sp_PolyPolyHash_new();
  }
  for (sp_int j = 0; j < nk; j++) {
    sp_RbVal k, v;
    sp_poly_hash_pair(h, j, &k, &v);
    const char *kn = sp_kw_key_name(k);
    int at = -1;
    sp_int idx = 0;
    for (int i = 0; kn && i < n && at < 0; i++) if (strcmp(kn, mem[i]) == 0) at = i;
    if (!kn) at = sp_kw_key_pos(k, n, &idx);
    if (at >= 0) {
      if (named) sp_PolyPolyHash_set(named, sp_box_sym(sp_sym_intern(mem[at])), v);
      continue;
    }
    if (len < sizeof buf) len += (size_t)snprintf(buf + len, sizeof buf - len, "%s%s", cnt ? ", " : "",
                                                  is_data ? sp_poly_inspect(k) : kn ? kn : sp_int_to_s(idx));
    cnt++;
  }
  /* a Struct's own wording names its keys bare and always plural
     (rb_struct_initialize_m) */
  if (cnt && is_data) sp_raise_kw_error("unknown", cnt, buf);
  if (cnt) sp_raise_cls("ArgumentError", sp_sprintf("unknown keywords: %s", buf));
  return named ? sp_box_obj(named, SP_BUILTIN_POLY_POLY_HASH) : h;
}

/* a checked [k, v] pair, copied: to_h keeps the pair as it was read.  A
   String key is copied and frozen here, as the Hash does on insert, so a
   later to_ary that changes it does not change the key either */
static sp_RbVal sp_poly_pair_copy(sp_RbVal e) {
  SP_GC_ROOT_RBVAL(e);
  sp_PolyArray *p = sp_PolyArray_new(); SP_GC_ROOT(p);
  sp_RbVal k = sp_poly_arr_get(e, 0); SP_GC_ROOT_RBVAL(k);
  const char *bytes = sp_rbval_string_bytes(k);
  if (bytes) k = sp_box_str_new(sp_hash_key_str(bytes));
  sp_PolyArray_push(p, k);
  sp_PolyArray_push(p, sp_poly_arr_get(e, 1));
  return sp_box_poly_array(p);
}

static int sp_srange_to_h_first(const char *member, void *found) {
  (void)member;
  *(sp_bool *)found = 1;
  return 1;
}

sp_RbVal sp_poly_to_h_m(sp_RbVal v)
{
  if (v.tag == SP_TAG_NIL) return sp_box_obj(sp_SymPolyHash_new(), SP_BUILTIN_SYM_POLY_HASH);
  if (v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id)) return v;
  /* an OpenStruct (an OpenStruct|nil union reaches here boxed): its member
     table is already a symbol-keyed hash (#3282) */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OPENSTRUCT)
    return sp_box_obj(sp_OpenStruct_to_h((sp_OpenStruct *)v.v.p), SP_BUILTIN_SYM_POLY_HASH);
  /* a Struct/Data read out of a container: dispatch its symbol-keyed to_h by
     cls_id through the generated hook (#2906). */
  if (v.tag == SP_TAG_OBJ && sp_obj_to_h_fn) {
    sp_RbVal h = sp_obj_to_h_fn(v);
    if (h.tag == SP_TAG_OBJ) return h;
  }
  /* an array of [k, v] pairs -> a hash keyed by whatever the pairs hold: a
     Symbol-keyed one where every key is a Symbol (the Hash#partition
     sub-array and Enumerable pair lists this was written for), the general
     boxed hash otherwise -- reading an Integer key as a symbol id built a
     hash whose keys were other programs' symbols (#3972) */
  if (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id)) {
    /* every element is checked in order, and a program object's to_ary
       (any visibility) gives its pair just before its check, as in CRuby:
       from the first such object on, the pairs are kept in their own
       array, each one copied as it is checked, so a later to_ary that
       changes an earlier pair does not change the result (CRuby inserts
       each pair before it converts the next element) */
    SP_GC_ROOT_RBVAL(v);
    sp_PolyArray *conv = NULL; SP_GC_ROOT(conv);
    for (sp_int i = 0; i < sp_poly_length(v); i++) {
      sp_RbVal e = sp_poly_arr_get(v, i);
      if (sp_poly_is_user_obj(e) && e.v.p && !conv) {
        conv = sp_PolyArray_new();
        for (sp_int j = 0; j < i; j++) sp_PolyArray_push(conv, sp_poly_pair_copy(sp_poly_arr_get(v, j)));
      }
      if (conv) e = sp_poly_pair_to_ary(e);
      if (!(e.tag == SP_TAG_OBJ && sp_poly_is_array_kind(e.cls_id)))
        sp_raise_cls("TypeError", sp_sprintf("wrong element type %s at %lld (expected array)",
                                          sp_poly_class_name(e), (long long)i));
      if (sp_poly_length(e) != 2)
        sp_raise_cls("ArgumentError", sp_sprintf("wrong array length at %lld (expected 2, was %lld)",
                                              (long long)i, (long long)sp_poly_length(e)));
      if (conv) sp_PolyArray_push(conv, sp_poly_pair_copy(e));
    }
    if (conv) v = sp_box_poly_array(conv);
    sp_int n = sp_poly_length(v);
    int all_sym = 1;
    for (sp_int i = 0; i < n && all_sym; i++) {
      sp_RbVal pair = sp_poly_arr_get(v, i);
      /* CRuby's messages, as sp_poly_to_h_val raises them */
      if (!(pair.tag == SP_TAG_OBJ && sp_poly_is_array_kind(pair.cls_id)))
        sp_raise_cls("TypeError", sp_sprintf("wrong element type %s at %lld (expected array)",
                                          sp_poly_class_name(pair), (long long)i));
      if (sp_poly_length(pair) != 2)
        sp_raise_cls("ArgumentError", sp_sprintf("wrong array length at %lld (expected 2, was %lld)",
                                              (long long)i, (long long)sp_poly_length(pair)));
      if (sp_poly_arr_get(pair, 0).tag != SP_TAG_SYM) all_sym = 0;
    }
    if (!all_sym) {
      sp_PolyPolyHash *ph = sp_PolyPolyHash_new();
      SP_GC_ROOT(ph);
      for (sp_int i = 0; i < n; i++) {
        sp_RbVal pair = sp_poly_arr_get(v, i);
        sp_PolyPolyHash_set(ph, sp_poly_arr_get(pair, 0), sp_poly_arr_get(pair, 1));
      }
      return sp_box_obj(ph, SP_BUILTIN_POLY_POLY_HASH);
    }
    sp_SymPolyHash *h = sp_SymPolyHash_new();
    SP_GC_ROOT(h);
    for (sp_int i = 0; i < n; i++) {
      sp_RbVal pair = sp_poly_arr_get(v, i);
      sp_RbVal k = sp_poly_arr_get(pair, 0);
      sp_SymPolyHash_set(h, (sp_sym)k.v.i, sp_poly_arr_get(pair, 1));
    }
    return sp_box_obj(h, SP_BUILTIN_SYM_POLY_HASH);
  }
  /* an Integer Range has Enumerable#to_h: its elements are no pairs, so a
     non-empty one is CRuby's TypeError, and an empty one is {} */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RANGE && v.v.p) {
    if (sp_range_count(*(sp_Range *)v.v.p) <= 0) return sp_box_obj(sp_SymPolyHash_new(), SP_BUILTIN_SYM_POLY_HASH);
    sp_raise_cls("TypeError", "wrong element type Integer (expected array)");
  }
  /* Test the walk: a digit Range can yield members even if min is nil. */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STR_RANGE && v.v.p) {
    SP_GC_ROOT_RBVAL(v);
    sp_StrRange r = sp_srange_value(v.v.p);
    const char *first = sp_srange_first(r), *last = sp_srange_last(r);
    if (!first) sp_raise_cls("TypeError", "can't iterate from NilClass");
    sp_bool found = !last;
    if (last) sp_str_upto_each(first, last, r.excl, sp_srange_to_h_first, &found);
    if (found)
      sp_raise_cls("TypeError", r.sym ? "wrong element type Symbol (expected array)"
                                     : "wrong element type String (expected array)");
    return sp_box_obj(sp_SymPolyHash_new(), SP_BUILTIN_SYM_POLY_HASH);
  }
  sp_raise_nomethod(sp_nomethod_msg("to_h", v));  /* "for true", "for an instance of String", as CRuby words it */
}

void sp_kwargs_verify_at(sp_RbVal h, const char *const *allowed, const char *const *required, const char *const *lit, const char *const *unk, int nbefore, int check_unknown)
{
  sp_PolyArray *k = sp_poly_length(h) > 0 ? sp_poly_keys(h) : sp_PolyArray_new(); SP_GC_ROOT(k);
  char list[256]; int n = 0, cnt = 0;
  list[0] = 0;
  for (const char *const *r = required; *r; r++) {
    int found = sp_kwargs_name_in(*r, lit);
    for (sp_int i = 0; i < k->len && !found; i++)
      if (k->data[i].tag == SP_TAG_SYM && !strcmp(sp_sym_to_s((sp_sym)k->data[i].v.i), *r)) found = 1;
    if (!found) sp_kwargs_list_add(list, &n, &cnt, sp_sprintf(":%s", *r));
  }
  if (cnt) sp_raise_kw_error("missing", cnt, list);
  if (!check_unknown) return;
  int nunk = 0;
  for (const char *const *u = unk; u && *u; u++) nunk++;
  int nb = nbefore < 0 || nbefore > nunk ? nunk : nbefore;
  for (int u = 0; u < nb; u++) sp_kwargs_list_add(list, &n, &cnt, unk[u]);
  for (const char *const *l = lit; !unk && *l; l++)
    if (!sp_kwargs_name_in(*l, allowed)) sp_kwargs_list_add(list, &n, &cnt, sp_sprintf(":%s", *l));
  for (sp_int i = 0; i < k->len; i++) {
    const char *iv = sp_poly_inspect(k->data[i]);
    int later = 0;   /* a key written after the `**` too: named here, where the `**` holds it */
    for (int u = nb; u < nunk && !later; u++) later = !strcmp(iv, unk[u]);
    if (k->data[i].tag == SP_TAG_SYM) {
      const char *nm = sp_sym_to_s((sp_sym)k->data[i].v.i);
      if (sp_kwargs_name_in(nm, allowed) || (!later && sp_kwargs_name_in(nm, lit))) continue;
    }
    int ahead = 0;   /* a literal key's ahead of the `**`, named already */
    for (int u = 0; u < nb && !ahead; u++) ahead = !strcmp(iv, unk[u]);
    if (ahead) continue;
    sp_kwargs_list_add(list, &n, &cnt, iv);
  }
  for (int u = nb; u < nunk; u++) {
    int in_hash = 0;
    for (sp_int i = 0; i < k->len && !in_hash; i++) in_hash = !strcmp(sp_poly_inspect(k->data[i]), unk[u]);
    if (!in_hash) sp_kwargs_list_add(list, &n, &cnt, unk[u]);
  }
  if (cnt) sp_raise_kw_error("unknown", cnt, list);
}

void sp_kwrest_merge_poly(sp_SymPolyHash *dst, sp_RbVal h)
{
  SP_GC_ROOT(dst);
  h = sp_kw_splat_conv(h, 0);
  if (h.tag == SP_TAG_NIL) return;
  SP_GC_ROOT_RBVAL(h);
  sp_int n = sp_poly_length(h);
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal k, v;
    sp_poly_hash_pair(h, i, &k, &v);
    if (k.tag != SP_TAG_SYM) sp_poly_typed_hash_store_miss(k, v, "Symbol", NULL);
    sp_SymPolyHash_set(dst, (sp_sym)k.v.i, v);
  }
}

void sp_kw_merge_any(sp_PolyPolyHash *dst, sp_RbVal h)
{
  SP_GC_ROOT(dst);
  h = sp_kw_splat_conv(h, 0);
  if (h.tag == SP_TAG_NIL) return;
  SP_GC_ROOT_RBVAL(h);
  sp_int n = sp_poly_length(h);
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal k, v;
    sp_poly_hash_pair(h, i, &k, &v);
    sp_PolyPolyHash_set(dst, k, v);
  }
}

sp_PolyPolyHash*sp_PolyPolyHash_dup(sp_PolyPolyHash*h)
{if(!h)return NULL;SP_GC_ROOT(h);sp_PolyPolyHash*r=sp_PolyPolyHash_new();SP_GC_ROOT(r);r->default_v=h->default_v;r->dproc=h->dproc;r->dproc_self=h->dproc_self;r->ident=h->ident;for(sp_int i=0;i<h->len;i++)sp_PolyPolyHash_set(r,h->keys[h->order[i]],h->vals[h->order[i]]);return r;}

const char*sp_PolyPolyHash_inspect(sp_PolyPolyHash*h)
{return h?sp_inspect_container(sp_box_obj(h,SP_BUILTIN_POLY_POLY_HASH)):SPL("nil");}

sp_PolyPolyHash *sp_poly_hash_merge(sp_RbVal a, sp_RbVal b)
{
  /* Before the allocation, not after: the operands are read for the whole
     loop below and the new hash is the first thing that can collect them.
     Copying them into hs[] does not root them -- the collector walks the
     registered root slots, not the stack. */
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  sp_PolyPolyHash *r = sp_PolyPolyHash_new();
  SP_GC_ROOT(r);
  /* merge inherits the receiver's default; cross-layout receivers arrive boxed */
  if (a.tag == SP_TAG_OBJ && a.v.p) {
    switch (a.cls_id) {
      case SP_BUILTIN_STR_INT_HASH: { sp_StrIntHash *h = (sp_StrIntHash *)a.v.p; r->default_v = h->default_nil ? sp_box_nil() : sp_box_int(h->default_v); break; }
      case SP_BUILTIN_STR_STR_HASH: r->default_v = SP_SEBOX(((sp_StrStrHash *)a.v.p)->default_v); break;
      case SP_BUILTIN_INT_STR_HASH: r->default_v = SP_SEBOX(((sp_IntStrHash *)a.v.p)->default_v); break;
      case SP_BUILTIN_INT_INT_HASH: { sp_IntIntHash *h = (sp_IntIntHash *)a.v.p; r->default_v = h->default_nil ? sp_box_nil() : sp_box_int(h->default_v); break; }
      case SP_BUILTIN_STR_POLY_HASH: r->default_v = ((sp_StrPolyHash *)a.v.p)->default_v; break;
      case SP_BUILTIN_SYM_POLY_HASH: r->default_v = ((sp_SymPolyHash *)a.v.p)->default_v; break;
      case SP_BUILTIN_POLY_POLY_HASH: r->default_v = ((sp_PolyPolyHash *)a.v.p)->default_v; break;
      default: break;
    }
    int has_dproc = 0;
    switch (a.cls_id) {
      case SP_BUILTIN_STR_POLY_HASH: has_dproc = ((sp_StrPolyHash *)a.v.p)->dproc != NULL; break;
      case SP_BUILTIN_SYM_POLY_HASH: has_dproc = ((sp_SymPolyHash *)a.v.p)->dproc != NULL; break;
      case SP_BUILTIN_POLY_POLY_HASH: has_dproc = ((sp_PolyPolyHash *)a.v.p)->dproc != NULL; break;
      default: break;
    }
    if (has_dproc) {
      sp_poly_hash_dproc_ctx *ctx = (sp_poly_hash_dproc_ctx *)sp_gc_alloc(
          sizeof(*ctx), NULL, sp_poly_hash_dproc_ctx_scan);
      ctx->source = a;
      r->dproc = sp_poly_hash_dproc_bridge;
      sp_gc_wb((void *)r);   /* the context's allocation can promote the rooted hash */
      r->dproc_self = ctx;
    }
  }
  sp_RbVal hs[2]; hs[0] = a; hs[1] = b;
  for (int h = 0; h < 2; h++) {
    if (hs[h].tag != SP_TAG_OBJ || !sp_poly_is_hash_kind(hs[h].cls_id)) continue;
    sp_PolyArray *pairs = sp_poly_to_a_arr(hs[h]);
    SP_GC_ROOT(pairs);
    for (sp_int i = 0; pairs && i < pairs->len; i++) {
      sp_RbVal pair = pairs->data[i];
      sp_PolyPolyHash_set(r, sp_poly_arr_get(pair, 0), sp_poly_arr_get(pair, 1));
    }
  }
  return r;
}

sp_RbVal sp_poly_hash_slice(sp_RbVal v, int n, sp_RbVal *keys)
{
  /* The receiver is read once per key while the loop below allocates the
     result and grows it, and it is a temporary whenever the call chains off
     one (`poly(1).slice(*keys)`). Unrooted, it was collected part way through
     and the remaining keys missed. */
  SP_GC_ROOT_RBVAL(v);
  sp_PolyPolyHash *h = sp_PolyPolyHash_new();
  SP_GC_ROOT(h);
  for (int i = 0; i < n; i++)
    if (sp_poly_has_key(v, keys[i]))
      sp_PolyPolyHash_set(h, keys[i], sp_poly_index_poly(v, keys[i]));
  return sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
}

void sp_poly_hash_writeback_ex(sp_RbVal orig, sp_PolyPolyHash *work, int with_default)
{
  if (orig.tag != SP_TAG_OBJ || !work || !orig.v.p) return;
  if (orig.cls_id == SP_BUILTIN_POLY_POLY_HASH) return;
  if (!sp_poly_is_hash_kind(orig.cls_id)) return;
  if (sp_gc_is_frozen(orig.v.p)) sp_raise_frozen_hash_at(orig.v.p, orig.cls_id);
  SP_GC_ROOT_RBVAL(orig); SP_GC_ROOT(work);
  for (sp_int i = 0; i < work->len; i++) {
    sp_int j = work->order[i];
    sp_RbVal k = work->keys[j], v = work->vals[j];
    switch (orig.cls_id) {
      case SP_BUILTIN_STR_INT_HASH: sp_hash_wb_want_string(k, 0, "key", "String keys"); sp_hash_wb_want(v, SP_TAG_INT, 1, "value", "Integer values"); break;   /* a nil value is kept (D3b-ii) */
      case SP_BUILTIN_STR_STR_HASH: sp_hash_wb_want_string(k, 0, "key", "String keys"); sp_hash_wb_want_string(v, 1, "value", "String values"); break;
      case SP_BUILTIN_INT_STR_HASH: sp_hash_wb_want(k, SP_TAG_INT, 0, "key", "Integer keys"); sp_hash_wb_want_string(v, 1, "value", "String values"); break;
      case SP_BUILTIN_INT_INT_HASH: sp_hash_wb_want(k, SP_TAG_INT, 0, "key", "Integer keys"); sp_hash_wb_want(v, SP_TAG_INT, 1, "value", "Integer values"); break;
      case SP_BUILTIN_STR_POLY_HASH: sp_hash_wb_want_string(k, 0, "key", "String keys"); break;
      case SP_BUILTIN_SYM_POLY_HASH: sp_hash_wb_want(k, SP_TAG_SYM, 0, "key", "Symbol keys"); break;
      default: return;
    }
  }
  /* The default too, when the mutator may have set one (`with_default`: a
     boxed `h.default = v` set it on the copy; a `replace` keeps the
     receiver's own, as the typed emitter does). An Integer- or
     String-valued variant holds one of its own kind (or nil); the Symbol-
     and String-keyed poly variants hold any value. A default PROC set
     through the box (a PolyPolyHash body) has no slot of its signature in
     a typed variant: refused, like a key of the wrong kind, rather than
     dropped. The bridge is the original's own proc, installed on the copy
     by sp_poly_hash_merge, and means no change. */
  if (with_default) {
    if (work->dproc && work->dproc != sp_poly_hash_dproc_bridge)
      sp_raise_cls("TypeError", sp_sprintf("can't store a default proc in a %s through a boxed receiver",
                                           sp_poly_class_name(orig)));
    switch (orig.cls_id) {
      case SP_BUILTIN_STR_INT_HASH: case SP_BUILTIN_INT_INT_HASH: sp_hash_wb_want(work->default_v, SP_TAG_INT, 1, "default", "Integer values"); break;
      case SP_BUILTIN_STR_STR_HASH: case SP_BUILTIN_INT_STR_HASH: sp_hash_wb_want_string(work->default_v, 1, "default", "String values"); break;
      default: break;
    }
  }
  switch (orig.cls_id) {
    case SP_BUILTIN_STR_INT_HASH: {
      sp_StrIntHash *h = (sp_StrIntHash *)orig.v.p;
      sp_StrIntHash_clear(h);
      if (with_default) { h->default_nil = work->default_v.tag == SP_TAG_NIL; h->default_v = h->default_nil ? 0 : sp_poly_to_i(work->default_v); }
      for (sp_int i = 0; i < work->len; i++) {
        sp_int j = work->order[i];
        sp_StrIntHash_oset(h, sp_poly_to_s(work->keys[j]), sp_poly_hval_oi(work->vals[j]));
      }
      return;
    }
    case SP_BUILTIN_STR_STR_HASH: {
      sp_StrStrHash *h = (sp_StrStrHash *)orig.v.p;
      sp_StrStrHash_clear(h);
      if (with_default) h->default_v = sp_String_new_shared(sp_poly_to_s_or_nil(work->default_v));
      for (sp_int i = 0; i < work->len; i++) {
        sp_int j = work->order[i];
        sp_StrStrHash_set_e(h, sp_poly_to_s(work->keys[j]), sp_String_new_shared(sp_poly_to_s_or_nil(work->vals[j])));
      }
      return;
    }
    case SP_BUILTIN_INT_STR_HASH: {
      sp_IntStrHash *h = (sp_IntStrHash *)orig.v.p;
      sp_IntStrHash_clear(h);
      if (with_default) h->default_v = sp_String_new_shared(sp_poly_to_s_or_nil(work->default_v));
      for (sp_int i = 0; i < work->len; i++) {
        sp_int j = work->order[i];
        sp_IntStrHash_set_e(h, sp_poly_to_i(work->keys[j]), sp_String_new_shared(sp_poly_to_s_or_nil(work->vals[j])));
      }
      return;
    }
    case SP_BUILTIN_INT_INT_HASH: {
      sp_IntIntHash *h = (sp_IntIntHash *)orig.v.p;
      sp_IntIntHash_clear(h);
      if (with_default) { h->default_nil = work->default_v.tag == SP_TAG_NIL; h->default_v = h->default_nil ? 0 : sp_poly_to_i(work->default_v); }
      for (sp_int i = 0; i < work->len; i++) {
        sp_int j = work->order[i];
        sp_IntIntHash_oset(h, sp_poly_to_i(work->keys[j]), sp_poly_hval_oi(work->vals[j]));
      }
      return;
    }
    case SP_BUILTIN_STR_POLY_HASH: {
      sp_StrPolyHash *h = (sp_StrPolyHash *)orig.v.p;
      sp_StrPolyHash_clear(h);
      if (with_default) h->default_v = work->default_v;
      for (sp_int i = 0; i < work->len; i++) {
        sp_int j = work->order[i];
        sp_StrPolyHash_set(h, sp_poly_to_s(work->keys[j]), work->vals[j]);
      }
      return;
    }
    case SP_BUILTIN_SYM_POLY_HASH: {
      sp_SymPolyHash *h = (sp_SymPolyHash *)orig.v.p;
      sp_SymPolyHash_clear(h);
      if (with_default) h->default_v = work->default_v;
      for (sp_int i = 0; i < work->len; i++) {
        sp_int j = work->order[i];
        sp_SymPolyHash_set(h, (sp_sym)work->keys[j].v.i, work->vals[j]);
      }
      return;
    }
    default: return;
  }
}

void sp_poly_hash_writeback(sp_RbVal orig, sp_PolyPolyHash *work)
{
  sp_poly_hash_writeback_ex(orig, work, 1);
}

sp_RbVal sp_builtin_class_new(int kind, sp_int argc, const sp_RbVal *av, sp_Proc *blk)
{
  SP_GC_ROOT(blk);
  switch (kind) {
  case 'S': {
    sp_dyn_new_arity(argc, 1);
    if (argc == 0) return sp_box_obj(sp_String_from_cbinstr("", 0), SP_BUILTIN_STRBUF);
    sp_RbVal s = av[0];
    if (!sp_rbval_is_string(s))
      sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into String", sp_poly_class_name(s)));
    return sp_box_obj(sp_String_new_unfrozen(sp_rbval_string_bytes(s)), SP_BUILTIN_STRBUF);
  }
  case 'A': {
    sp_dyn_new_arity(argc, 2);
    sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
    if (argc == 0) return sp_box_poly_array(r);
    if (argc == 1 && av[0].tag == SP_TAG_OBJ && sp_poly_is_array_kind(av[0].cls_id)) {
      sp_int n = sp_poly_length(av[0]);
      for (sp_int i = 0; i < n; i++) sp_PolyArray_push(r, sp_poly_arr_get(av[0], i));
      return sp_box_poly_array(r);
    }
    if (av[0].tag != SP_TAG_INT)
      sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Integer", sp_poly_class_name(av[0])));
    if (av[0].v.i < 0) sp_raise_cls("ArgumentError", "negative array size");
    for (sp_int i = 0; i < av[0].v.i; i++)
      sp_PolyArray_push(r, blk ? sp_penum_call1(blk, sp_box_int(i)) : argc == 2 ? av[1] : sp_box_nil());
    return sp_box_poly_array(r);
  }
  case 'H': {
    sp_dyn_new_arity(argc, blk ? 0 : 1);
    sp_PolyPolyHash *h = blk ? sp_PolyPolyHash_new_dproc(sp_dyn_hash_dproc, blk)
                       : argc ? sp_PolyPolyHash_new_with_default(av[0]) : sp_PolyPolyHash_new();
    return sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
  }
  default:
    sp_dyn_new_arity(argc, 0);
    return sp_box_obj(sp_Object_new(), SP_BUILTIN_OBJECT);
  }
}

/* A case/in that no arm took, or a rightward `expr => pat` that failed:
   NoMatchingPatternError with the subject's inspect. A single pattern also
   says why it failed (`detail`), as CRuby does: "[1, 2]: [1, 2] length
   mismatch (given 2, expected 1)". A key the hash lacks is the
   NoMatchingPatternKeyError subclass. */
void sp_pm_raise_nomatch(sp_RbVal subj, const char *detail, int key_err) {
  SP_GC_ROOT_RBVAL(subj); SP_GC_ROOT_STR(detail);
  const char *s = sp_poly_inspect(subj); SP_GC_ROOT_STR(s);
  sp_raise_cls(key_err ? "NoMatchingPatternKeyError" : "NoMatchingPatternError",
               detail ? sp_sprintf("%s: %s", s, detail) : s);
}
/* `pat === v` was false; pat is the pattern's inspect */
/* sp_sprintf renders a long message again from its arguments after it
   allocates, so every inspect it is handed is rooted first */
const char *sp_pm_eqq_msg(const char *pat, sp_RbVal v) {
  SP_GC_ROOT_STR(pat);
  const char *s = sp_poly_inspect(v); SP_GC_ROOT_STR(s);
  return sp_sprintf("%s === %s does not return true", pat, s);
}
/* `fmt`, a message with one %s, about v's inspect */
const char *sp_pm_inspect_msg(const char *fmt, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  const char *s = sp_poly_inspect(v); SP_GC_ROOT_STR(s);
  return sp_sprintf(fmt, s);
}
/* an array pattern of `want` elements (at least that many with a rest) */
const char *sp_pm_len_msg(sp_RbVal arr, sp_int want, int at_least) {
  SP_GC_ROOT_RBVAL(arr);
  const char *s = sp_poly_inspect(arr); SP_GC_ROOT_STR(s);
  return sp_sprintf("%s length mismatch (given %lld, expected %lld%s)", s,
                    (long long)sp_poly_length(arr), (long long)want, at_least ? "+" : "");
}

/* format(*args) with boxed arguments (spinel_rt.h) */
const char *sp_str_format_polyarr(const char *fmt, sp_PolyArray *a) {
  /* a %p or %s formats by inspect / to_s, which allocate: a list the call
     made for this (an Array of Floats boxed for it) was freed partway */
  SP_GC_ROOT_STR(fmt); SP_GC_ROOT(a);
  /* the format's bytes, a NUL among them: CRuby copies one like any other
     byte, where reading it as a C string ended the format there */
  size_t flen = sp_str_byte_len(fmt);
  const char *pend = fmt + flen;
  size_t cap = flen + 64;
  char *buf = (char *)malloc(cap);
  if (!buf) { perror("malloc"); exit(1); }
  size_t out = 0; sp_int idx = 0; const char *p = fmt;
  int anybin = 0;   /* a BINARY %s argument makes the result BINARY, as CRuby's format does */
  /* CRuby refuses to mix numbered (%1$s), sequential (%s) and named (%<a>d)
     references in one format string (#3723) */
  sp_bool used_numbered = FALSE, used_sequential = FALSE, used_named = FALSE;
  sp_RbVal named_v = sp_box_nil(); SP_GC_ROOT_RBVAL(named_v);
  while (p < pend) {
    if (*p != '%') {
      if (out + 1 >= cap) { cap = cap * 2; buf = (char *)realloc(buf, cap); }
      buf[out++] = *p++; continue;
    }
    if (p[1] == '%') {
      if (out + 1 >= cap) { cap = cap * 2; buf = (char *)realloc(buf, cap); }
      buf[out++] = '%'; p += 2; continue;
    }
    char spec[64]; size_t sl = 0; spec[sl++] = *p++;
    sp_bool this_numbered = FALSE;
    /* positional argument reference: %N$conv selects the Nth (1-based) arg */
    {
      const char *q = p; sp_int argnum = 0; sp_bool overflow = FALSE;
      while (*q >= '0' && *q <= '9') {
        if (sp_int_mul_overflow_p(argnum, 10, &argnum) ||
            sp_int_add_overflow_p(argnum, *q - '0', &argnum)) { overflow = TRUE; break; }
        q++;
      }
      if (!overflow && argnum > 0 && *q == '$') {
        idx = argnum - 1; p = q + 1;
        if (used_sequential || used_named) { free(buf); sp_raise_cls("ArgumentError", "numbered(1) after unnumbered(1)"); }
        used_numbered = TRUE; this_numbered = TRUE;
      }
    }
    /* %<name>conv / %{name}: named reference into the format's hash argument,
       which may stand anywhere among the flags and width (`%-5<s>s`,
       `%0<n>5d`). %<name> substitutes the value for the conversion that
       follows; %{name} is the conversion itself, the value's to_s, padded as
       a %s when flags came before it. */
    named_v = sp_box_nil();
    sp_bool have_named = FALSE, brace_named = FALSE;
    while (p < pend && sl < sizeof(spec) - 8) {
      char c = *p;
      if (c == '*') {
        /* dynamic width / precision: the next positional argument supplies the
           number (a negative width left-justifies, like printf) */
        if (idx >= a->len) { free(buf); sp_raise_cls("ArgumentError", "too few arguments"); }
        sp_RbVal wv = a->data[idx]; idx++;
        if (wv.tag == SP_TAG_FLT && !(wv.v.f >= (sp_float)INTPTR_MIN && wv.v.f < -(sp_float)INTPTR_MIN)) {
          free(buf); sp_float_arg_check(wv.v.f);
        }
        long long wnum = (wv.tag == SP_TAG_INT) ? (long long)wv.v.i
                       : (wv.tag == SP_TAG_FLT) ? (long long)wv.v.f : 0;
        /* an Integer past what a C int holds is CRuby's RangeError, not a size */
        if (wv.tag == SP_TAG_INT && (wnum > INT32_MAX || wnum < INT32_MIN)) {
          free(buf);
          sp_raise_cls("RangeError", sp_sprintf("integer %lld too %s to convert to 'int'",
                                                wnum, wnum < 0 ? "small" : "big"));
        }
        /* a negative PRECISION is ignored (a negative width left-justifies) */
        if (wnum < 0 && sl > 0 && spec[sl - 1] == '.') { sl--; p++; continue; }
        char wbuf[24]; int wl = snprintf(wbuf, sizeof wbuf, "%lld", wnum);
        if (sl + (size_t)wl < sizeof(spec) - 8) { memcpy(spec + sl, wbuf, (size_t)wl); sl += (size_t)wl; }
        p++;
      }
      else if (c == '-' || c == '+' || c == ' ' || c == '#' || c == '0' || c == '.' || (c >= '0' && c <= '9')) { spec[sl++] = c; p++; }
      else if ((c == '<' || c == '{') && !have_named) {
        char nclose = (c == '<') ? '>' : '}';
        char nm[64]; size_t nl = 0; const char *q = p + 1;
        while (*q && *q != nclose && nl < sizeof nm - 1) nm[nl++] = *q++;
        nm[nl] = 0;
        if (*q != nclose) break;
        p = q + 1;
        if (used_numbered || used_sequential) { free(buf); sp_raise_cls("ArgumentError", sp_sprintf("named%c%s%c after unnumbered(1)", c, nm, nclose)); }
        named_v = sp_fmt_named_ref(a, nm, nclose, buf);
        have_named = TRUE;
        used_named = TRUE;
        if (nclose == '}') { brace_named = TRUE; break; }
      }
      else break;
    }
    if (brace_named && sl == 0) {
      const char *sv2 = sp_poly_to_s(named_v);
      size_t svl = sv2 ? strlen(sv2) : 0;
      if (out + svl + 1 >= cap) { cap = (out + svl) * 2 + 64; buf = (char *)realloc(buf, cap); }
      if (svl) memcpy(buf + out, sv2, svl);
      out += svl;
      continue;
    }
    /* a trailing bare `%` is a malformed format, not a literal (#3723) */
    if (!brace_named && p >= pend) { free(buf); sp_raise_cls("ArgumentError", "incomplete format specifier; use %% (double %) instead"); }
    char conv = brace_named ? 's' : *p++; spec[sl++] = conv;
    /* Ruby's %u is %d: it prints a negative as -N rather than wrapping */
    if (conv == 'u') { conv = 'd'; spec[sl - 1] = 'd'; }
    char fmt_use[80];
    if (conv == 'd' || conv == 'i') {
      memcpy(fmt_use, spec, sl - 1);
      fmt_use[sl - 1] = 'l'; fmt_use[sl] = 'l'; fmt_use[sl + 1] = conv; fmt_use[sl + 2] = 0;
    }
else {
      memcpy(fmt_use, spec, sl); fmt_use[sl] = 0;
    }
    char tmp[256]; int wn = 0;
    char *wide = NULL;   /* a field longer than tmp, formatted again into the heap */
    sp_RbVal v;
    if (have_named) v = named_v;
    else {
      /* CRuby raises rather than padding a missing argument with nil/0 */
      if (idx >= a->len) { free(buf); sp_raise_cls("ArgumentError", "too few arguments"); }
      if (!this_numbered) {
        if (used_named) { free(buf); sp_raise_cls("ArgumentError", "unnumbered(1) mixed with named"); }
        if (used_numbered) { free(buf); sp_raise_cls("ArgumentError", "unnumbered(1) mixed with numbered"); }
        used_sequential = TRUE;
      }
      v = a->data[idx]; idx++;
    }
    const char *text = sp_rbval_string_bytes(v);
    if (conv == 'd' || conv == 'i' || conv == 'x' || conv == 'X' || conv == 'o' ||
        conv == 'b' || conv == 'B') {
      long long lv = 0;
      /* A BIGNUM does not fit the long long the conversions below format, and
         truncating it printed 0 for every value past 64 bits. Render its own
         digits in the requested base and pass them through the spec as a
         string, which keeps the width and left-justify flags (#4010). */
      if (v.tag == SP_TAG_BIGINT && v.v.p) {
        sp_int base = (conv == 'x' || conv == 'X') ? 16 : (conv == 'o') ? 8
                    : (conv == 'b' || conv == 'B') ? 2 : 10;
        const char *bs = sp_bigint_to_s_base((sp_Bigint *)v.v.p, base);
        if (!bs) bs = "0";
        /* a non-decimal base goes through the binary formatter: a negative
           one is shown as its two's complement, as an Integer's is */
        if (base != 10) {
          wn = sp_fmt_binary_big(spec, sl, conv, bs, tmp, sizeof(tmp));
          for (size_t wsz = sizeof(tmp) * 2; wn >= (int)(wsz / 2) && wsz <= ((size_t)1 << 30); wsz *= 2) {
            char *w2 = (char *)realloc(wide, wsz);
            if (!w2) { wn = (int)sizeof(tmp); free(wide); wide = NULL; break; }
            wide = w2;
            wn = sp_fmt_binary_big(spec, sl, conv, bs, wide, wsz);
          }
        }
        else {
        /* The sign and base flags belong to the digits, not to the %s that
           carries the width: compose them in, then keep only the width and
           left-justify flags in the spec printf sees. */
        int neg_b = bs[0] == '-';
        char pre[8]; int pl = 0;
        if (!neg_b) for (int fi = 1; fi < sl - 1; fi++) {
          if (spec[fi] == '+') { pre[pl++] = '+'; break; }
          if (spec[fi] == ' ') { pre[pl++] = ' '; break; }
          if (spec[fi] != '-' && spec[fi] != '#' && spec[fi] != '0') break;
        }
        for (int fi = 1; fi < sl - 1; fi++) {
          if (spec[fi] == '#') {
            if (base == 16) { pre[pl++] = '0'; pre[pl++] = (conv == 'X') ? 'X' : 'x'; }
            else if (base == 8) pre[pl++] = '0';
            else if (base == 2) { pre[pl++] = '0'; pre[pl++] = (conv == 'B') ? 'B' : 'b'; }
            break;
          }
          if (spec[fi] < '0' || spec[fi] > '9') continue;
          break;
        }
        pre[pl] = 0;
        char digits[512];
        snprintf(digits, sizeof digits, "%s%s%s", neg_b ? "-" : "", pre, bs + (neg_b ? 1 : 0));
        char bfmt[80]; int bl = 0;
        bfmt[bl++] = '%';
        for (int fi = 1; fi < sl - 1; fi++)
          if (spec[fi] == '-' || (spec[fi] >= '0' && spec[fi] <= '9' && !(bl == 1 && spec[fi] == '0')))
            bfmt[bl++] = spec[fi];
        bfmt[bl++] = 's'; bfmt[bl] = 0;
        wn = snprintf(tmp, sizeof(tmp), bfmt, digits);
        if (wn >= (int)sizeof(tmp) && (wide = (char *)malloc((size_t)wn + 1)) != NULL)
          snprintf(wide, (size_t)wn + 1, bfmt, digits);
        else if (wn >= (int)sizeof(tmp)) wn = (int)sizeof(tmp) - 1;
        if (conv == 'X') for (char *q = wide ? wide : tmp; *q; q++) if (*q >= 'a' && *q <= 'f') *q -= 32;
        }
      }
      else {
      if (v.tag == SP_TAG_FLT && !(v.v.f >= (sp_float)INTPTR_MIN && v.v.f < -(sp_float)INTPTR_MIN)) {
        free(buf); (void)sp_float_to_i_checked(v.v.f);
      }
      if (v.tag == SP_TAG_INT) lv = (long long)v.v.i;
      else if (v.tag == SP_TAG_FLT) lv = (long long)v.v.f;
      /* a String argument converts the way Integer() does, so unparseable text
         is an ArgumentError rather than a silent zero (#3554) */
      else if (text) lv = (long long)sp_str_to_i_strict(text);
      /* Anything else is not a number at all, and formatting it as 0 was a
         quiet wrong answer where CRuby refuses (#4010). Same wording and same
         value spelling as Integer() uses. */
      else { free(buf); sp_raise_cls("TypeError", sp_sprintf("can't convert %s into Integer", sp_convert_src_name(v))); }
      /* the non-decimal bases go through our own formatter: C's printf drops
         the '+' and ' ' flags on them and has no two's-complement form */
      if (conv == 'd' || conv == 'i') {
        wn = snprintf(tmp, sizeof(tmp), fmt_use, lv);
        if (wn >= (int)sizeof(tmp) && (wide = (char *)malloc((size_t)wn + 1)) != NULL)
          snprintf(wide, (size_t)wn + 1, fmt_use, lv);
        else if (wn >= (int)sizeof(tmp)) wn = (int)sizeof(tmp) - 1;
      }
      else {
        wn = sp_fmt_binary(spec, sl, conv, lv, tmp, sizeof(tmp));
        /* it stops at the buffer's end: a wider field is formatted again */
        for (size_t wsz = sizeof(tmp) * 2; wn >= (int)(wsz / 2) && wsz <= ((size_t)1 << 30); wsz *= 2) {
          char *w2 = (char *)realloc(wide, wsz);
          if (!w2) { wn = (int)sizeof(tmp); free(wide); wide = NULL; break; }
          wide = w2;
          wn = sp_fmt_binary(spec, sl, conv, lv, wide, wsz);
        }
      }
      }
    }
else if (conv == 'f' || conv == 'e' || conv == 'E' || conv == 'g' || conv == 'G' ||
         conv == 'a' || conv == 'A') {
      double dv = 0;
      if (v.tag == SP_TAG_FLT) dv = v.v.f;
      else if (v.tag == SP_TAG_INT) dv = (double)v.v.i;
      else if (sp_poly_is_rational(v)) dv = sp_poly_to_f_with_rational(v);
      else if (v.tag == SP_TAG_BIGINT) dv = sp_poly_to_f(v);
      /* a String converts the way Float() does; anything else is not a number
         and CRuby refuses rather than formatting a zero (#4010) */
      else if (sp_rbval_is_string(v)) dv = (double)sp_str_to_f_strict(text ? text : sp_str_empty);
      /* a user object converts through its #to_f, which may allocate */
      else if (sp_poly_is_user_obj(v)) {
        SP_GC_ROOT(a); SP_GC_ROOT_STR(fmt);
        dv = sp_poly_Float_ex(v, 1).v;
      }
      else { free(buf); sp_raise_cls("TypeError", sp_sprintf("can't convert %s into Float", sp_convert_src_name(v))); }
      /* Ruby prints non-finite floats as Inf/-Inf/NaN (C printf lowercases) */
      if (!isfinite(dv)) wn = snprintf(tmp, sizeof(tmp), "%s", isnan(dv) ? "NaN" : dv > 0 ? "Inf" : "-Inf");
      /* pinned "C" locale so the decimal point is always '.', not the process
         locale's separator (the printf field/flag machinery stays libc's) */
      else wn = sp_snprintf_ruby_float(tmp, sizeof(tmp), fmt_use, dv);
      /* `%.2f` of 1e300 is over 300 characters: snprintf answered the full
         length and tmp held only its first 255, and the copy below read past
         it (DBL_MAX printed stack bytes) */
      if (wn >= (int)sizeof(tmp) && isfinite(dv)) {
        wide = (char *)malloc((size_t)wn + 1);
        if (wide) sp_snprintf_ruby_float(wide, (size_t)wn + 1, fmt_use, dv);
        else wn = (int)sizeof(tmp) - 1;
      }
    }
else if (conv == 's' || conv == 'p') {
      /* %s is to_s, %p is inspect -- for every tag (symbols, arrays, hashes,
         booleans, user objects), not just the scalar three. Hash/Array to_s
         is its inspect, which sp_poly_to_s already returns. %p is the same
         conversion over the inspect text (C's %p is a pointer). */
      const char *sv = (conv == 's') ? sp_poly_to_s(v) : sp_poly_inspect(v);
      if (!sv) sv = "";
      if (conv == 's' && sp_str_is_binary(sv)) anybin = 1;
      /* The field is composed by hand: snprintf's %s counts BYTES, so a width
         or a precision fell in the middle of a multibyte character (`%.1s` of
         "日本" cut it in half, `%-6s` padded it by its byte count), it stops at
         an embedded NUL, and a field wider than the 256-byte buffer it wrote
         into was copied out of that buffer whole. CRuby's width and precision
         count characters, as String#length does; the value's length in bytes
         is its own (an embedded NUL is a byte of the string, #4632). The '0',
         '+', ' ' and '#' flags mean nothing to a String. */
      size_t svl = sp_str_byte_len(sv);
      int left = 0, width = 0, prec = -1, in_prec = 0;
      for (size_t fi = 1; fi + 1 < sl; fi++) {
        char fc = spec[fi];
        if (fc == '-') left = 1;
        else if (fc == '.') { in_prec = 1; prec = 0; }
        else if (fc >= '0' && fc <= '9') {
          int *np = in_prec ? &prec : &width;
          if (*np > (INT32_MAX - (fc - '0')) / 10) {
            free(buf);
            sp_raise_cls("ArgumentError", in_prec ? "precision too big" : "width too big");
          }
          *np = *np * 10 + (fc - '0');
        }
      }
      sp_int nch = sp_str_length(sv);
      if (prec >= 0 && prec < nch) { svl = sp_utf8_byte_offset(sv, prec); nch = prec; }
      size_t pad = (sp_int)width > nch ? (size_t)((sp_int)width - nch) : 0;
      if (out + svl + pad + 1 >= cap) { cap = (out + svl + pad) * 2 + 64; buf = (char *)realloc(buf, cap); }
      if (!left) { memset(buf + out, ' ', pad); out += pad; }
      memcpy(buf + out, sv, svl); out += svl;
      if (left) { memset(buf + out, ' ', pad); out += pad; }
      continue;
    }
else if (conv == 'c') {
      /* an Integer is a codepoint (UTF-8 encoded), a String contributes its
         first whole character -- not a single truncated byte (#3083) */
      char cbuf[8]; int clen = 0;
      if (v.tag == SP_TAG_INT) clen = sp_utf8_encode((uint32_t)v.v.i, cbuf);
      else if (text && text[0]) {
        clen = sp_utf8_advance(text);
        if (clen > 8) clen = 8;
        memcpy(cbuf, text, (size_t)clen);
      }
      /* the character occupies one column; honor a width and the '-' flag */
      int left = 0, width = 0;
      for (size_t fi = 1; fi + 1 < sl; fi++) {
        char fc = spec[fi];
        if (fc == '-') left = 1;
        else if (fc >= '0' && fc <= '9') width = width * 10 + (fc - '0');
      }
      int pad = width > 1 ? width - 1 : 0;
      if ((size_t)(clen + pad) >= sizeof(tmp)) pad = (int)sizeof(tmp) - clen - 1;
      if (pad < 0) pad = 0;
      int o2 = 0;
      if (!left) for (int i = 0; i < pad; i++) tmp[o2++] = ' ';
      memcpy(tmp + o2, cbuf, (size_t)clen); o2 += clen;
      if (left) for (int i = 0; i < pad; i++) tmp[o2++] = ' ';
      tmp[o2] = 0;
      wn = o2;
    }
else {
      /* CRuby: an unknown / truncated conversion is a hard error */
      free(buf);
      if (conv)
        sp_raise_cls("ArgumentError", sp_sprintf("malformed format string - %%%c", conv));
      else
        sp_raise_cls("ArgumentError", "incomplete format specifier; use %% (double %) instead");
      return "";
    }
    if (wn < 0) { free(wide); continue; }
    if (out + (size_t)wn + 1 >= cap) { cap = ((out + wn) * 2) + 64; buf = (char *)realloc(buf, cap); }
    memcpy(buf + out, wide ? wide : tmp, wn); out += wn;
    free(wide);
  }
  buf[out] = 0;
  char *r = sp_str_alloc(out); memcpy(r, buf, out); free(buf); if (anybin) sp_str_mark_binary(r); return r;
}

/* A grouped redirection shares one open file description across its slots. */
static int sp_process_redirect_slot(sp_RbVal key) {
  if (key.tag == SP_TAG_INT) return key.v.i >= 0 && key.v.i < 3 ? (int)key.v.i : -1;
  /* (an IO names its descriptor: `$stdout => f`, `[$stdout, 3] => f`) */
  if (key.tag == SP_TAG_OBJ && key.cls_id == SP_BUILTIN_IO && key.v.p) {
    sp_int fd = sp_File_fileno((sp_File *)key.v.p);
    return fd >= 0 && fd < 3 ? (int)fd : -1;
  }
  if (key.tag != SP_TAG_SYM || !sp_sym_name_fn) return -1;
  const char *name = sp_sym_name_fn((sp_sym)key.v.i);
  return strcmp(name, "in") == 0 ? 0 : strcmp(name, "out") == 0 ? 1 :
         strcmp(name, "err") == 0 ? 2 : -1;
}
/* A descriptor number is a C int: one past it raises CRuby's RangeError
   before the number is narrowed (`3 => 0x100000001` would name 1). A
   Bignum is past it wherever sp_int ends (on a 32-bit machine 0x100000001
   is one already), and raises the same, with its own digits. */
void sp_process_fd_range_box(sp_RbVal v) {
  if (v.tag != SP_TAG_BIGINT) return;
  const char *d = sp_bigint_to_s((sp_Bigint *)v.v.p);
  sp_raise_cls("RangeError", sp_sprintf("integer %s too %s to convert to 'int'", d, d[0] == '-' ? "small" : "big"));
}
static void sp_process_fd_range(sp_int n) {
  if (n > 0x7fffffff)
    sp_raise_cls("RangeError", sp_sprintf("integer %lld too big to convert to 'int'", (long long)n));
  if (n < -0x7fffffff - 1)
    sp_raise_cls("RangeError", sp_sprintf("integer %lld too small to convert to 'int'", (long long)n));
}
/* The descriptor a key of the options names, when it is past the standard
   streams: an Integer, or an IO by its fileno; else -1. */
static int sp_process_past_std_fd(sp_RbVal key) {
  sp_process_fd_range_box(key);
  if (key.tag == SP_TAG_INT) {
    sp_process_fd_range(key.v.i);
    if (key.v.i < 0) sp_raise_cls("ArgumentError", "negative file descriptor");
    /* (no descriptor is that high, and the child counts one past the highest) */
    if (key.v.i == 0x7fffffff) sp_raise_cls("Errno::EBADF", "Bad file descriptor");
    return key.v.i > 2 ? (int)key.v.i : -1;
  }
  if (key.tag == SP_TAG_OBJ && key.cls_id == SP_BUILTIN_IO && key.v.p) {
    sp_int fd = sp_File_fileno((sp_File *)key.v.p);
    return fd > 2 ? (int)fd : -1;
  }
  return -1;
}
static int sp_process_redirect_group(sp_RbVal key) {
  if (!sp_rbval_is_array(key)) return 0;
  int mask = 0;
  sp_int n = sp_poly_length(key);
  for (sp_int j = 0; j < n; j++) {
    sp_RbVal m = sp_poly_arr_get(key, j);
    int slot = sp_process_redirect_slot(m);
    /* (a member past 2 is sp_process_redirect_past_std's: `[1, 3] => f`) */
    if (slot < 0 && sp_process_past_std_fd(m) > 2) continue;
    if (slot < 0) return 0;
    mask |= 1 << slot;
  }
  return mask;
}
/* Process.spawn's value for one standard descriptor slot (0 in, 1 out,
   2 err): a :in/:out/:err key, or an Array key such as [:out, :err] that
   names the slot. For a group, *prior is the group's first slot when that
   comes before this one, so the caller reuses the descriptor it resolved
   there instead of opening the same file again. */
sp_RbVal sp_process_redirect_value(sp_RbVal opts, int slot, sp_bool *found, int *prior) {
  SP_GC_ROOT_RBVAL(opts);
  *found = FALSE;
  *prior = -1;
  for (sp_int j = 0, n = sp_poly_length(opts); j < n; j++) {
    sp_RbVal key, value;
    sp_poly_hash_pair(opts, j, &key, &value);
    if (!sp_rbval_is_array(key) && sp_process_redirect_slot(key) == slot) {
      *found = TRUE; return value;
    }
    int mask = sp_process_redirect_group(key);
    if (mask & (1 << slot)) {
      for (int k = 0; k < slot; k++) if (mask & (1 << k)) { *prior = k; break; }
      *found = TRUE;
      /* A path for a group with a member past 2 is opened to read, as CRuby
         opens it, where a path for :out alone is written: it goes on as
         `[path]`, which sp_process_open_redirect_array opens to read. */
      if (sp_rbval_is_string(value) && *prior < 0) {
        int past = 0;
        for (sp_int i = 0, m = sp_poly_length(key); i < m && !past; i++)
          past = sp_process_past_std_fd(sp_poly_arr_get(key, i)) > 2;
        if (past) {
          SP_GC_ROOT_RBVAL(value);
          sp_PolyArray *one = sp_PolyArray_new();
          SP_GC_ROOT(one);
          sp_PolyArray_push(one, value);
          return sp_box_poly_array(one);
        }
      }
      return value;
    }
  }
  return sp_box_nil();
}

/* The open flags of a mode of a redirection to a file: an Integer as it
   is, or "r", "w", "a" with "+" and the "b" and "t" that change nothing
   here; -1 for another String. */
static int sp_process_mode_flags(sp_RbVal mode) {
  if (mode.tag == SP_TAG_INT) return (int)mode.v.i;
  if (!sp_rbval_is_string(mode)) return -1;
  const char *m = sp_rbval_string_bytes(mode);
  int plus = 0;
  for (const char *p = m + (*m ? 1 : 0); *p; p++) {
    if (*p == '+') plus = 1;
    else if (*p != 'b' && *p != 't') return -1;
  }
  switch (*m) {
    case 'r': return plus ? O_RDWR : O_RDONLY;
    case 'w': return (plus ? O_RDWR : O_WRONLY) | O_CREAT | O_TRUNC;
    case 'a': return (plus ? O_RDWR : O_WRONLY) | O_CREAT | O_APPEND;
    default: return -1;
  }
}
/* A standard stream sent to `[path]`, `[path, mode]` or `[path, mode,
   perm]`: the file opened as File.open reads them, with the default of the
   slot for no mode. The fd is this spawn's (owned[slot]). */
int sp_process_open_redirect_array(sp_RbVal v, int slot, int *owned) {
  sp_int n = sp_poly_length(v);
  sp_RbVal path = sp_poly_arr_get(v, 0);
  /* (`[path]` with no mode is opened to read, whatever the stream, as CRuby opens it) */
  int flags = n > 1 ? sp_process_mode_flags(sp_poly_arr_get(v, 1)) : O_RDONLY;
  sp_RbVal perm = n > 2 ? sp_poly_arr_get(v, 2) : sp_box_int(0644);
  if (n > 3 || flags < 0 || perm.tag != SP_TAG_INT) sp_process_spawn_fail(owned, "ArgumentError", "wrong exec redirect action");
  return sp_process_open_redirect_flags(sp_rbval_string_bytes(path), flags, (int)perm.v.i, slot, owned);
}
static void sp_process_past_std_push(sp_PolyArray *a, int dst, int kind, sp_int src, sp_RbVal path, int flags, int perm) {
  sp_PolyArray_push(a, sp_box_int(dst));
  sp_PolyArray_push(a, sp_box_int(kind));
  sp_PolyArray_push(a, sp_box_int(src));
  sp_PolyArray_push(a, path);
  sp_PolyArray_push(a, sp_box_int(flags));
  sp_PolyArray_push(a, sp_box_int(perm));
}
/* Process.spawn's redirections of the descriptors past 2, as slot 10 of the
   options array of lib/sp_process.c reads them: six values for each
   (the kinds are its SP_SPAWN_X_*: 0 a dup of a descriptor of this
   process, 1 a close, 2 a dup of a descriptor of the child, 3 a file the
   child opens). A key is an Integer past 2, an IO whose fileno is past 2,
   or an Array with such a member. A value is an IO or an Integer (the
   descriptor of this process), :close, [:child, :in|:out|:err|n], a path
   (the child opens it to read, as CRuby does for a descriptor past 2), or
   [path, mode] and [path, mode, perm]. The members of a group share one
   open file: those after the first are dups of it in the child, of the
   standard stream of the group when it has one. nil when the options have
   no such key. */
sp_RbVal sp_process_redirect_past_std(sp_RbVal opts) {
  SP_GC_ROOT_RBVAL(opts);
  if (sp_json_kind(opts) != 2) return sp_box_nil();
  sp_PolyArray *a = NULL;
  SP_GC_ROOT(a);
  for (sp_int j = 0, n = sp_poly_length(opts); j < n; j++) {
    sp_RbVal key, value;
    sp_poly_hash_pair(opts, j, &key, &value);
    SP_GC_ROOT_RBVAL(key);
    SP_GC_ROOT_RBVAL(value);
    int group = sp_rbval_is_array(key);
    sp_int members = group ? sp_poly_length(key) : 1;
    int first = -1;   /* the descriptor of the child the later members dup */
    if (group)
      for (sp_int i = 0; i < members && first < 0; i++) first = sp_process_redirect_slot(sp_poly_arr_get(key, i));
    for (sp_int i = 0; i < members; i++) {
      int dst = sp_process_past_std_fd(group ? sp_poly_arr_get(key, i) : key);
      if (dst < 0) continue;
      if (!a) a = sp_PolyArray_new();
      /* (asked for each member, a later one of a group too, which takes no value of its own) */
      sp_process_fd_range_box(value);
      if (value.tag == SP_TAG_INT) sp_process_fd_range(value.v.i);
      /* (each member of a group that is closed is closed: there is no file to share) */
      int closes = value.tag == SP_TAG_SYM && value.v.i == sp_sym_intern("close");
      if (first >= 0 && !closes) { sp_process_past_std_push(a, dst, 2, first, sp_box_nil(), 0, 0); continue; }
      first = dst;
      if (value.tag == SP_TAG_INT) {
        sp_process_fd_range(value.v.i);
        sp_process_past_std_push(a, dst, 0, value.v.i, sp_box_nil(), 0, 0);
      }
      else if (value.tag == SP_TAG_OBJ && value.cls_id == SP_BUILTIN_IO && value.v.p)
        sp_process_past_std_push(a, dst, 0, sp_File_fileno((sp_File *)value.v.p), sp_box_nil(), 0, 0);
      else if (value.tag == SP_TAG_SYM && value.v.i == sp_sym_intern("close"))
        sp_process_past_std_push(a, dst, 1, -1, sp_box_nil(), 0, 0);
      else if (sp_rbval_is_string(value)) sp_process_past_std_push(a, dst, 3, -1, value, O_RDONLY, 0644);
      else if (sp_rbval_is_array(value)) {
        sp_int vn = sp_poly_length(value);
        sp_RbVal v0 = vn > 0 ? sp_poly_arr_get(value, 0) : sp_box_nil();
        sp_RbVal v1 = vn > 1 ? sp_poly_arr_get(value, 1) : sp_box_nil();
        if (vn == 2 && v0.tag == SP_TAG_SYM && v0.v.i == sp_sym_intern("child")) {
          sp_process_fd_range_box(v1);
          int c = sp_process_redirect_slot(v1);
          if (c < 0) c = sp_process_past_std_fd(v1);
          if (c < 0) sp_raise_cls("ArgumentError", "wrong exec redirect action");
          sp_process_past_std_push(a, dst, 2, c, sp_box_nil(), 0, 0);
        }
        else if (vn >= 1 && vn <= 3 && sp_rbval_is_string(v0)) {
          int flags = vn > 1 ? sp_process_mode_flags(v1) : O_RDONLY;
          sp_RbVal v2 = vn > 2 ? sp_poly_arr_get(value, 2) : sp_box_int(0644);
          if (flags < 0 || v2.tag != SP_TAG_INT) sp_raise_cls("ArgumentError", "wrong exec redirect action");
          sp_process_past_std_push(a, dst, 3, -1, v0, flags, (int)v2.v.i);
        }
        else sp_raise_cls("ArgumentError", "wrong exec redirect action");
      }
      else sp_raise_cls("ArgumentError", "wrong exec redirect action");
    }
  }
#if defined(_WIN32)
  /* CreateProcess hands a child the three standard handles only. Said
     here, before the generated program opens a file for a standard
     stream: a refusal after that had truncated the file of `out:`. */
  if (a) sp_raise_cls("NotImplementedError", "a redirection of a descriptor past 2 is unimplemented on this machine");
#endif
  return a ? sp_box_poly_array(a) : sp_box_nil();
}

/* What a user #to_int answered, reached through the generated bridge
   (sp_obj_to_int_sw) when its answer is not statically an Integer. CRuby's
   rb_to_int takes an Integer -- a Bignum one then does not fit the slot --
   and names anything else: "can't convert B to Integer (B#to_int gives
   String)", nil included. cls_id is the receiver's, as CRuby names its class. */
sp_int sp_obj_to_int_answer(int cls_id, sp_RbVal r) {
  if (r.tag == SP_TAG_INT) return r.v.i;
  if (r.tag == SP_TAG_BIGINT && r.v.p) {
    if (sp_bigint_fits_int((sp_Bigint *)r.v.p)) return (sp_int)sp_bigint_to_int((sp_Bigint *)r.v.p);
    sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
  }
  const char *n = sp_obj_cls_name_fn ? sp_obj_cls_name_fn(cls_id) : "Object";
  sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Integer (%s#to_int gives %s)",
                                       n, n, sp_poly_class_name(r)));
  return 0;
}

/* MatchData bytebegin/byteend/match with a runtime-boxed selector: Symbol or
   String resolves by capture name, anything else converts via to_int. */
sp_oint sp_MatchData_bytebegin_poly(sp_MatchData *m, sp_RbVal k) {
  SP_GC_ROOT(m); SP_GC_ROOT_RBVAL(k);
  if (k.tag == SP_TAG_SYM) return sp_MatchData_bytebegin_name(m, sp_sym_to_s((sp_sym)k.v.i));
  if (sp_rbval_is_string(k)) {
    const char *nm = sp_rbval_string_bytes(k);
    return sp_MatchData_bytebegin_name(m, nm ? nm : sp_str_empty);
  }
  return sp_MatchData_bytebegin(m, sp_poly_arg_int_chk(k));
}

sp_oint sp_MatchData_byteend_poly(sp_MatchData *m, sp_RbVal k) {
  SP_GC_ROOT(m); SP_GC_ROOT_RBVAL(k);
  if (k.tag == SP_TAG_SYM) return sp_MatchData_byteend_name(m, sp_sym_to_s((sp_sym)k.v.i));
  if (sp_rbval_is_string(k)) {
    const char *nm = sp_rbval_string_bytes(k);
    return sp_MatchData_byteend_name(m, nm ? nm : sp_str_empty);
  }
  return sp_MatchData_byteend(m, sp_poly_arg_int_chk(k));
}

sp_IntArray *sp_MatchData_byteoffset_poly(sp_MatchData *m, sp_RbVal k) {
  SP_GC_ROOT(m); SP_GC_ROOT_RBVAL(k);
  if (k.tag == SP_TAG_SYM) return sp_MatchData_byteoffset_name(m, sp_sym_to_s((sp_sym)k.v.i));
  if (sp_rbval_is_string(k)) return sp_MatchData_byteoffset_name(m, sp_rbval_string_bytes(k));
  return sp_MatchData_byteoffset(m, sp_poly_arg_int_chk(k));
}

const char *sp_MatchData_match_poly(sp_MatchData *m, sp_RbVal k) {
  SP_GC_ROOT(m); SP_GC_ROOT_RBVAL(k);
  if (k.tag == SP_TAG_SYM) return sp_MatchData_aref_name(m, sp_sym_to_s((sp_sym)k.v.i));
  if (sp_rbval_is_string(k)) {
    const char *nm = sp_rbval_string_bytes(k);
    return sp_MatchData_aref_name(m, nm ? nm : sp_str_empty);
  }
  return sp_MatchData_match(m, sp_poly_arg_int_chk(k));
}

/* Boxed unary ~: Integer/Bignum bitwise complement, Regexp#~ matching $_
   (returning char offset or nil, clearing $~ when $_ is not a String),
   NoMethodError for all other receivers. */
sp_RbVal sp_poly_tilde(sp_RbVal v, sp_RbVal lastline) {
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(lastline);
  if (v.tag == SP_TAG_INT) return sp_box_int(~v.v.i);
  if (v.tag == SP_TAG_BIGINT && v.v.p)
    return sp_box_bigint(sp_bigint_not((sp_Bigint *)v.v.p));
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_REGEX && v.v.p) {
    if (sp_rbval_is_string(lastline)) {
      const char *s = sp_rbval_string_bytes(lastline);
      return sp_re_match_poly((mrb_regexp_pattern *)v.v.p, s ? s : sp_str_empty);
    }
    sp_re_clear_last_match();
    return sp_box_nil();
  }
  sp_raise_nomethod(sp_nomethod_msg("~", v));
  return sp_box_nil();
}

/* Boxed #deconstruct: MatchData answers its captures array, Array answers
   its elements, Struct/Data answers its member values; everything else raises
   NoMethodError naming "deconstruct". */
sp_PolyArray *sp_poly_deconstruct_call(sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_MATCHDATA && v.v.p)
    return sp_MatchData_captures((sp_MatchData *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_POLY_ARRAY)
    return (sp_PolyArray *)v.v.p;
  if (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id))
    return sp_enum_items_from(v);
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0 && v.v.p) {
    if (sp_obj_deconstruct_fn) {
      sp_RbVal d = sp_obj_deconstruct_fn(v);
      if (d.tag == SP_TAG_OBJ && sp_poly_is_array_kind(d.cls_id))
        return sp_poly_to_poly_array(d);
    }
    if (sp_obj_to_h_fn) {
      sp_RbVal h = sp_obj_to_h_fn(v);
      if (h.tag == SP_TAG_OBJ && h.cls_id == SP_BUILTIN_SYM_POLY_HASH)
        return sp_SymPolyHash_values((sp_SymPolyHash *)h.v.p);
    }
  }
  sp_raise_nomethod(sp_nomethod_msg("deconstruct", v));
  return NULL;
}

/* ---- Runtime respond_to? reflection (moved from spinel_rt.h) ---- */
static sp_bool sp_io_in_lists(const char *m, const char *const *both,
                              const char *const *t, const char *const *bx, int typed) {
  return sp_str_in_list(m, both) || sp_str_in_list(m, typed ? t : bx);
}
sp_bool sp_io_responds_core(sp_File *f, const char *m, int typed, int has_console) {
  static const char *const statm[] = { "blksize", "blockdev?", "blocks", "chardev?",
    "dev", "dev_major", "dev_minor", "directory?", "executable?", "executable_real?",
    "file?", "gid", "grpowned?", "ino", "mode",
    "nlink", "owned?", "pipe?", "rdev", "readable?", "readable_real?", "setgid?",
    "setuid?", "size", "size?", "socket?", "sticky?", "symlink?", "uid",
    "world_readable?", "world_writable?", "writable?", "writable_real?", "zero?", NULL };
  static const char *const statm_t[] = { "atime", "birthtime", "ctime", "ftype",
    "mtime", NULL };
  static const char *const statm_b[] = { "<", "<=", ">", ">=", "between?", "clamp",
    NULL };
  static const char *const iom[] = { "<<", "advise", "autoclose?", "binmode",
    "binmode?", "close", "close_on_exec?", "close_read", "close_write", "closed?",
    "each", "each_byte", "each_char", "each_line", "eof", "eof?", "external_encoding", "fcntl",
    "fdatasync", "fileno", "flush", "fsync", "getbyte", "getc", "gets", "isatty",
    "lineno", "path", "pos", "pos=", "pread", "print", "printf", "putc", "puts",
    "pwrite", "read", "read_nonblock", "readbyte", "readchar", "readline",
    "readlines", "readpartial", "rewind", "seek", "set_encoding", "stat", "sync",
    "sync=", "sysread", "sysseek", "syswrite", "tell", "to_i", "to_io", "to_path",
    "tty?", "ungetbyte", "ungetc", "wait_priority", "wait_readable", "wait_writable",
    "write", "write_nonblock", NULL };
  static const char *const iom_t[] = { "autoclose=", "close_on_exec=",
    "each_codepoint", "lineno=", "pid", "reopen", "wait", NULL };
  static const char *const iom_b[] = { "collect_concat", "count", "detect",
    "drop_while", "each_entry", "each_with_index", "filter_map", "find", "first",
    "flat_map", "group_by", "include?", "max_by", "member?", "min_by", "minmax_by",
    "partition", "reverse_each", "sum", "take_while", NULL };
  static const char *const filem[] = { "flock", "size", "truncate", NULL };
  static const char *const filem_t[] = { "atime", "birthtime", "chmod", "chown",
    "ctime", "lstat", "mtime", NULL };
  static const char *const filem_b[] = { NULL };
  static const char *const basicm[] = { "do_not_reverse_lookup", "do_not_reverse_lookup=", NULL };
  static const char *const basicm_t[] = { "getpeername", "getsockname", "getsockopt", "local_address", "recv",
    "recv_nonblock", "remote_address", "setsockopt", "shutdown", NULL };
  static const char *const basicm_b[] = { NULL };
  static const char *const ipm[] = { "addr", "peeraddr", NULL };
  static const char *const ipm_t[] = { "recvfrom", NULL };
  static const char *const ipm_b[] = { NULL };
  static const char *const udpm[] = { NULL };
  static const char *const udpm_t[] = { "bind", "connect", NULL };
  static const char *const udpm_b[] = { NULL };
  static const char *const unixm[] = { "addr", "peeraddr", NULL };
  static const char *const unixm_t[] = { "recvfrom", NULL };
  static const char *const unixm_b[] = { NULL };
  static const char *const serverm[] = { NULL };
  static const char *const serverm_t[] = { "accept", "accept_nonblock", "listen",
    NULL };
  static const char *const serverm_b[] = { NULL };
  static const char *const socketm[] = { NULL };
  static const char *const socketm_t[] = { "accept", "accept_nonblock",
    "connect_nonblock", "listen", "recvfrom", NULL };
  static const char *const socketm_b[] = { NULL };
  const char *k;
  if (f->mode && (strcmp(f->mode, "stat") == 0 || strcmp(f->mode, "lstat") == 0))
    return sp_io_in_lists(m, statm, statm_t, statm_b, typed);
  if (sp_io_in_lists(m, iom, iom_t, iom_b, typed)) return 1;
  /* Not in iom: CRuby answers false for both until io/console is required. */
  if (has_console) {
    static const char *const consolem[] = { "noecho", "raw", "raw!", "winsize", "winsize=",
      NULL };
    if (sp_str_in_list(m, consolem)) return 1;
  }
  k = sp_io_kind_name(f);
  if (!f->is_sock) return strcmp(k, "File") == 0 && sp_io_in_lists(m, filem, filem_t, filem_b, typed);
  if (sp_io_in_lists(m, basicm, basicm_t, basicm_b, typed)) return 1;
  if (strcmp(k, "Socket") == 0) return sp_io_in_lists(m, socketm, socketm_t, socketm_b, typed);
  if (strncmp(k, "UNIX", 4) == 0)
    return sp_io_in_lists(m, unixm, unixm_t, unixm_b, typed) ||
           (strcmp(k, "UNIXServer") == 0 && sp_io_in_lists(m, serverm, serverm_t, serverm_b, typed));
  if (sp_io_in_lists(m, ipm, ipm_t, ipm_b, typed)) return 1;
  if (strcmp(k, "UDPSocket") == 0) return sp_io_in_lists(m, udpm, udpm_t, udpm_b, typed);
  return strcmp(k, "TCPServer") == 0 && sp_io_in_lists(m, serverm, serverm_t, serverm_b, typed);
}
#include "spinel_rt_responds_generated.h"
sp_bool sp_poly_responds_builtin_ex(sp_RbVal v, const char *m, int has_console) {
  static const char *const uni[] = {
    "to_s", "inspect", "class", "nil?", "dup", "clone", "freeze", "frozen?",
    "hash", "==", "!=", "equal?", "eql?", "object_id", "respond_to?", "is_a?",
    "kind_of?", "instance_of?", "itself", "tap", "then", "send", "__send__",
    "public_send", "method", "methods", "display", "yield_self", "===", "to_enum",
    "enum_for", "instance_variables", "instance_variable_get", "instance_variable_set",
    "instance_variable_defined?", "singleton_class", "extend", "!", "!~", "<=>",
    "__id__", "define_singleton_method", "instance_eval", "instance_exec",
    "private_methods", "protected_methods", "public_method", "public_methods",
    "remove_instance_variable", "singleton_method", "singleton_methods", NULL };
  /* empty? and length are Array's and Hash's, not Enumerable's: a Range or
     an Enumerator does not answer them in CRuby, and activesupport's
     Object#blank? asks exactly that -- deliberately absent from this array,
     even though both Array and Hash get them from their own generated
     sp_gen_responds_*[] instead. */
  /* Enumerable's public instance methods in CRuby (the same list as
     enumerable_method_names in src/codegen_call.c), plus each and size,
     which Array, Hash, Range and Enumerator all define. A boxed Array,
     Hash, Range or Enumerator runs every one of them. */
  static const char *const enumm[] = {
    "each", "size",
    "all?", "any?", "chain", "chunk", "chunk_while", "collect", "collect_concat",
    "compact", "count", "cycle", "detect", "drop", "drop_while", "each_cons",
    "each_entry", "each_slice", "each_with_index", "each_with_object", "entries",
    "filter", "filter_map", "find", "find_all", "find_index", "first", "flat_map",
    "grep", "grep_v", "group_by", "include?", "inject", "lazy", "map", "max",
    "max_by", "member?", "min", "min_by", "minmax", "minmax_by", "none?", "one?",
    "partition", "reduce", "reject", "reverse_each", "select", "slice_after",
    "slice_before", "slice_when", "sort", "sort_by", "sum", "take", "take_while",
    "tally", "to_a", "to_h", "to_set", "uniq", "zip", NULL };
  static const char *const numm[] = {
    "+", "-", "*", "/", "%", "**", "<=>", "<", ">", "<=", ">=", "abs",
    "to_i", "to_int", "to_f", "to_r", "to_c", "zero?", "positive?",
    "negative?", "coerce", "divmod", "fdiv", "round", "ceil", "floor",
    "truncate", "between?", "clamp", "step",
    /* the rest of bop_rows's Numeric surface shared by Integer and Float
       (same gap as arrm) */
    "abs2", "angle", "arg", "conj", "conjugate", "denominator", "div",
    "i", "imag", "imaginary", "magnitude", "modulo", "nonzero?",
    "numerator", "phase", "polar", "rationalize", "real", "real?",
    "rect", "rectangular", "remainder", "+@", "quo", NULL };
  /* bop_rows has no TY_INT row at all for these seven -- confirmed by
     direct grep across src/builtin_ops.c and src/builtin_zero_ops.inc,
     and by CRuby agreeing all seven are real Integer methods (2026-10-12).
     Same shape as numm[]'s arithmetic-operator gap, a different operator
     subset. */
  static const char *const intm[] = {
    "&", "<<", ">>", "^", "pow", "|", "~", NULL };
  static const char *const rngm[] = {
    "begin", "end", "first", "last", "min", "max", "step", "cover?",
    "exclude_end?", "to_a", "each", "size", "sum", "include?", "===",
    /* the rest of its Enumerable surface, desugared rather than a
       bop_rows row, so verified by direct execution (same gap as arrm) */
    "collect_concat", "drop_while", "each_entry", "filter_map",
    "find_all", "find_index", "max_by", "min_by", "reverse_each",
    "take_while", "to_h",
    /* found 2026-10-12 by tools/gen_respond_to_tables.rb's Range
       self-check: bop_rows registers these under TY_FLOAT_RANGE/
       TY_STR_RANGE (so every Range answers true for them too, same as
       the Enumerable names above), but they were missing here --
       confirmed real against CRuby for Integer/Float/String ranges
       alike. "reverse"/"join"/"index" are a false positive this same
       check found (bop_rows registers raise-stubs for them so an
       Array-shaped call gets a sensible error instead of falling
       through; CRuby's own Range does not define them) and are
       deliberately excluded here. */
    "minmax", "overlap?", "bsearch", "member?", "%", "entries", "tally",
    "grep", "grep_v", "uniq", "lazy", "chunk", "chunk_while", "cycle",
    /* to_set is real (Enumerable's, same family as tally/uniq above) --
       missing here made respond_to?(:to_set) answer false for every
       Range, boxed or not (K-026). */
    "to_set",
    NULL };
  static const char *const symm[] = {
    "to_proc", "to_sym", "id2name", "name", "length", "size", "succ", "next",
    "upcase", "downcase", "capitalize", "swapcase", "empty?", "start_with?",
    "end_with?", "<=>", "[]",
    "casecmp", "casecmp?", "clamp", "intern", "match?", "slice", NULL };
  /* Verified against src/builtin_ops.c's bop_rows on 2026-10-12: every
     TY_PROC row bop_rows registers, beyond what uni[] above already
     covers, is already a literal in this array -- there is nothing bop_rows
     knows about Proc that this array doesn't. tools/gen_respond_to_tables.rb
     re-checks this fact on every build and fails loudly if it ever stops
     holding, instead of regenerating this array (there is nothing to
     generate). */
  static const char *const procm[] = {
    "call", "()", "[]", "yield", "arity", "lambda?", "curry", "to_proc",
    "parameters", "<<", ">>", "source_location", NULL };
  /* A Method's and an UnboundMethod's own names: the ones the literal
     respond_to?(:m) fold already answers true for, so a name held in a
     variable gets the same answer (observer's add_observer(m, :call)). */
  static const char *const methm[] = {
    "call", "[]", "<<", ">>", "arity", "box", "curry", "name", "original_name",
    "owner", "parameters", "receiver", "source_location", "super_method",
    "to_proc", "unbind", NULL };
  static const char *const umethm[] = {
    "arity", "bind", "bind_call", "name", "original_name", "owner",
    "parameters", "source_location", "super_method", NULL };
  /* "name" (NameError), "key"/"receiver" (KeyError/NameError) and
     "result" (UncaughtThrowError) are real but gated to one subclass each
     -- a generic RuntimeError does not respond_to?(:key) in CRuby, and
     bop_rows has no owning-subclass field to gate them by (same class of
     gap as sp_poly_responds_builtin's own Exception exclusion above:
     found by tools/respond_to_audit.rb, which this answers for). */
  static const char *const excm[] = {
    "message", "to_s", "full_message", "backtrace", "cause", "exception", NULL };
  /* bop_rows's TY_REGEX and TY_MATCHDATA surfaces on a boxed receiver:
     minitest's assert_match asks `matcher.respond_to?(:=~)`, and every row
     for both classes is now callable on a boxed receiver too. */
  static const char *const regm[] = {
    "=~", "~", "match", "match?", "source", "options", "casefold?", "names",
    "named_captures", "encoding", "fixed_encoding?", "timeout", NULL };
  static const char *const mdm[] = {
    "[]", "begin", "bytebegin", "byteend", "byteoffset", "captures",
    "deconstruct", "deconstruct_keys", "end", "length", "match", "match_length",
    "named_captures", "names", "offset", "post_match", "pre_match", "regexp",
    "size", "string", "to_a", "values_at", NULL };
  const char *cn;
  if (!m) return 0;
  if (sp_str_in_list(m, uni)) {
    /* a blank slate's object (class X < BasicObject) answers BasicObject's
       own names and its class's, not Object's (#12789) */
    if (sp_blank_slate_fn && v.tag == SP_TAG_OBJ && v.cls_id >= 0 && sp_blank_slate_fn(v.cls_id, m))
      return sp_str_in_list(m, (const char *const[]){ "==", "!=", "!", "equal?", "instance_eval",
                                                       "instance_exec", "__send__", "__id__", NULL });
    return 1;
  }
  cn = sp_poly_class_name(v);
  if (!cn) return 0;
  /* an Array subclass instance boxed as its Array answers Array's names
     (#7449); its class's own are the caller's */
  if (sp_bsub_cls_fn && v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id) && sp_bsub_cls_fn(v) >= 0)
    cn = "Array";
  /* and a Hash subclass instance boxed as its Hash, Hash's */
  if (sp_bsub_cls_fn && v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id) && sp_bsub_cls_fn(v) >= 0)
    cn = "Hash";
  if (strcmp(cn, "Array") == 0)
    return sp_str_in_list(m, enumm) || sp_str_in_list(m, sp_gen_responds_array);
  if (strcmp(cn, "Hash") == 0)
    return sp_str_in_list(m, enumm) || sp_str_in_list(m, sp_gen_responds_hash);
  if (strcmp(cn, "String") == 0) return sp_str_in_list(m, sp_gen_responds_string);
  if (strcmp(cn, "Integer") == 0)
    return sp_str_in_list(m, numm) || sp_str_in_list(m, intm) || sp_str_in_list(m, sp_gen_responds_integer);
  if (strcmp(cn, "Float") == 0)
    return sp_str_in_list(m, numm) || sp_str_in_list(m, sp_gen_responds_float);
  if (strcmp(cn, "Range") == 0)
    return sp_str_in_list(m, enumm) || sp_str_in_list(m, rngm);
  if (strcmp(cn, "Symbol") == 0) return sp_str_in_list(m, symm);
  if (strcmp(cn, "Proc") == 0) return sp_str_in_list(m, procm);
  if (strcmp(cn, "Method") == 0) return sp_str_in_list(m, methm);
  if (strcmp(cn, "UnboundMethod") == 0) return sp_str_in_list(m, umethm);
  if (strcmp(cn, "Regexp") == 0) return sp_str_in_list(m, regm);
  if (strcmp(cn, "MatchData") == 0) return sp_str_in_list(m, mdm);
  /* Complex and Rational: the methods that work on a boxed receiver.
     Rational#step is left out until boxed dispatch has it. */
  if (strcmp(cn, "Complex") == 0) {
    static const char *const cpxm[] = {
      "*", "**", "+", "+@", "-", "-@", "/", "abs", "abs2", "angle", "arg", "coerce",
      "conj", "conjugate", "denominator", "fdiv", "finite?", "imag", "imaginary",
      "infinite?", "integer?", "magnitude", "nonzero?", "numerator", "phase",
      "polar", "quo", "rationalize", "real", "real?", "rect", "rectangular",
      "to_c", "to_f", "to_i", "to_int", "to_r", "zero?", NULL };
    return sp_str_in_list(m, cpxm);
  }
  if (strcmp(cn, "Rational") == 0) {
    static const char *const ratm[] = {
      "%", "*", "**", "+", "+@", "-", "-@", "/", "<", "<=", ">", ">=", "abs", "abs2",
      "angle", "arg", "between?", "ceil", "clamp", "coerce", "conj", "conjugate",
      "denominator", "div", "divmod", "fdiv", "finite?", "floor", "i", "imag",
      "imaginary", "infinite?", "integer?", "magnitude", "modulo", "negative?",
      "nonzero?", "numerator", "phase", "polar", "positive?", "quo", "rationalize",
      "real", "real?", "rect", "rectangular", "remainder", "round", "to_c", "to_f",
      "to_i", "to_int", "to_r", "truncate", "zero?", NULL };
    return sp_str_in_list(m, ratm);
  }
  /* a boxed Time (a parameter with a nil default that a call passes a
     Time): Time's own public methods and Comparable's */
  if (strcmp(cn, "Time") == 0) {
    static const char *const timem[] = {
      "+", "-", "<", "<=", "<=>", "==", ">", ">=",
      "asctime", "between?", "ceil", "clamp", "ctime", "day", "deconstruct_keys", "dst?",
      "eql?", "floor", "friday?", "getgm", "getlocal", "getutc", "gmt?", "gmt_offset",
      "gmtime", "gmtoff", "hash", "hour", "inspect", "isdst", "iso8601", "localtime",
      "mday", "min", "mon", "monday?", "month", "nsec", "round", "saturday?",
      "sec", "strftime", "subsec", "sunday?", "thursday?", "to_a", "to_f", "to_i",
      "to_r", "to_s", "tuesday?", "tv_nsec", "tv_sec", "tv_usec", "usec", "utc",
      "utc?", "utc_offset", "wday", "wednesday?", "xmlschema", "yday", "year", "zone", NULL };
    return sp_str_in_list(m, timem);
  }
  /* nil answers a small surface of its own; the literal receiver folded it at
     compile time, so only a nil that arrived through a slot came here and got
     a flat false (#3815). */
  if (strcmp(cn, "NilClass") == 0) {
    static const char *const nilm[] = {
      "to_a", "to_h", "to_i", "to_f", "to_r", "to_c", "rationalize", "&", "|", "^",
      "=~", "inspect", "nil?", "instance_variables", NULL };
    return sp_str_in_list(m, nilm);
  }
  if (strcmp(cn, "TrueClass") == 0 || strcmp(cn, "FalseClass") == 0) {
    static const char *const boolm[] = { "&", "|", "^", "to_s", "inspect", NULL };
    return sp_str_in_list(m, boolm);
  }
  /* an Enumerator answers the Enumerable face (#3625) */
  if (strcmp(cn, "Enumerator") == 0) {
    /* and its own methods. Not feed, + and with_object: a boxed
       Enumerator does not run them yet (with_object runs only with a
       block). */
    static const char *const enumrm[] = {
      "next", "next_values", "peek", "peek_values", "rewind", "with_index",
      NULL };
    return sp_str_in_list(m, enumm) || sp_str_in_list(m, enumrm);
  }
  /* a chain or a product is an Enumerator whose #class names its subclass.
     CRuby undefines next, peek, next_values, peek_values and feed there,
     so only rewind and with_index of the Enumerator's own names stay. */
  if (strcmp(cn, "Enumerator::Chain") == 0 || strcmp(cn, "Enumerator::Product") == 0) {
    static const char *const enumcm[] = { "rewind", "with_index", NULL };
    return sp_str_in_list(m, enumm) || sp_str_in_list(m, enumcm);
  }
  /* an IO handle in a boxed slot -- a File, a socket, $stderr, a stat --
     by its kind */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_IO && v.v.p)
    return sp_io_responds_core((sp_File *)v.v.p, m, 0, has_console);
  /* a boxed Thread: the names its boxed dispatch answers */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_THREAD) {
    static const char *const threadm[] = { "[]", "[]=", "alive?", "exit", "join", "key?", "kill",
      "name", "raise", "report_on_exception", "status", "terminate", "value", NULL };
    return sp_str_in_list(m, threadm);
  }
  /* a boxed Mutex or ConditionVariable: the names its boxed dispatch answers */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_MUTEX && v.v.p && !((sp_mutex *)v.v.p)->reentrant) {
    static const char *const mutexm[] = { "lock", "locked?", "owned?", "sleep", "synchronize",
      "try_lock", "unlock", NULL };
    return sp_str_in_list(m, mutexm);
  }
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_CONDVAR) {
    static const char *const condvarm[] = { "broadcast", "signal", "wait", NULL };
    return sp_str_in_list(m, condvarm);
  }
  if (v.tag == SP_TAG_OBJ && v.v.p &&
      (v.cls_id == SP_BUILTIN_EXCEPTION ||
       /* A user exception boxes under its own class id, not
          SP_BUILTIN_EXCEPTION, once it has anything of its own (a method,
          an ivar) that needs separate storage -- a trivial `class
          MyKeyError < KeyError; end` happens to share the builtin's cls_id
          and was never actually exercising this arm. Without this check, a
          non-trivial subclass fell through to `return 0` below and every
          accessor answered false, even though is_a?(KeyError) (which
          already handles this case two arms below) answered true for the
          same value. Mirrors the is_a? arm's own user-subclass check. */
       (v.cls_id >= 0 && sp_user_exc_parent_fn && sp_user_exc_parent_fn(sp_poly_class_name(v))))) {
    if (sp_str_in_list(m, excm)) return 1;
    /* bop_rows registers these accessors for ANY exception (no
       owning-subclass field), but CRuby gates each to the subclass that
       actually defines it: a plain RuntimeError does not respond_to?
       (:key), only KeyError (and NoMatchingPatternKeyError) do. The
       mapping below is CRuby's own (ClassName.instance_method(:m).owner
       for each name, run against every Exception descendant), and
       sp_exc_is_a walks the boxed exception's real ancestor chain the
       same way its own is_a? does (#3096), so a user subclass of e.g.
       KeyError answers true here too, not just the exact builtin class. */
    volatile struct sp_Exception_s *ve = (volatile struct sp_Exception_s *)v.v.p;
    if (strcmp(m, "key") == 0)
      return sp_exc_is_a(ve, "KeyError") || sp_exc_is_a(ve, "NoMatchingPatternKeyError");
    if (strcmp(m, "receiver") == 0)
      return sp_exc_is_a(ve, "NameError") || sp_exc_is_a(ve, "FrozenError") || sp_exc_is_a(ve, "KeyError");
    if (strcmp(m, "name") == 0) return sp_exc_is_a(ve, "NameError");
    if (strcmp(m, "args") == 0 || strcmp(m, "private_call?") == 0) return sp_exc_is_a(ve, "NoMethodError");
    if (strcmp(m, "errno") == 0) return sp_exc_is_a(ve, "SystemCallError");
    if (strcmp(m, "error_code") == 0) return sp_exc_is_a(ve, "Socket::ResolutionError");
    if (strcmp(m, "line") == 0 || strcmp(m, "column") == 0) return sp_exc_is_a(ve, "JSON::ParserError");
    if (strcmp(m, "status") == 0 || strcmp(m, "success?") == 0) return sp_exc_is_a(ve, "SystemExit");
    if (strcmp(m, "signo") == 0 || strcmp(m, "signm") == 0) return sp_exc_is_a(ve, "SignalException");
    if (strcmp(m, "tag") == 0 || strcmp(m, "value") == 0) return sp_exc_is_a(ve, "UncaughtThrowError");
    if (strcmp(m, "result") == 0) return sp_exc_is_a(ve, "StopIteration");
    if (strcmp(m, "reason") == 0 || strcmp(m, "exit_value") == 0) return sp_exc_is_a(ve, "LocalJumpError");
    return 0;
  }
  return 0;
}
