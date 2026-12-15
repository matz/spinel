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
   sp_json_sym_intern_fn, sp_sym_intern_n_fn). */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE   /* memmem on glibc / musl */
#endif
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

/* ARGV as the general Array (sp_argf.h): the runtime's Strings, boxed once
   into the Array every read of ARGV then reaches. ARGF takes its next file
   off its front, as off the Strings' Array: nil leaves *out NULL, which
   ARGF refuses as it does there, and another value is converted as a
   String argument is or raises. */
static int sp_argv_poly_shift_one(sp_strelem *out) {
  sp_PolyArray *a = (sp_PolyArray *)sp_argv_poly_cache;
  if (a->len <= 0) return 0;
  sp_RbVal v = sp_PolyArray_shift(a);
  *out = sp_poly_nil_p(v) ? NULL : sp_poly_arg_str_handle(v);
  return 1;
}
sp_PolyArray *sp_get_ARGV_poly(void) {
  if (!sp_argv_poly_cache) {
    sp_argv_poly_cache = sp_PolyArray_from_str_array(sp_get_ARGV());
    sp_argv_poly_shift = sp_argv_poly_shift_one;
  }
  return (sp_PolyArray *)sp_argv_poly_cache;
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

/* s.append_as_bytes(src.byteslice(start, len)) without the slice: the bytes
   byteslice would answer are copied from src, which may be s's own. A span
   byteslice answers nil for is append_as_bytes's TypeError, after s's
   frozen check, as the two calls raise. */
void sp_strbuf_append_byteslice(sp_String *s, const char *src, sp_int start, sp_int len) {
  SP_GC_ROOT_STR(src);
  sp_int bl = (sp_int)sp_str_byte_len(src);
  if (start < 0) start += bl;
  int nil = start < 0 || start > bl || len < 0;
  sp_strbuf_check_modifiable(s, "append_as_bytes");
  if (nil) sp_raise_cls("TypeError", "wrong argument type NilClass (expected String or Integer)");
  if (len > bl - start) len = bl - start;
  if (len <= 0) return;
  int64_t size = s->len;
  if (len > UINT32_MAX - size) sp_raise_cls("ArgumentError", "string size too big");
  size += len;
  int own = src == s->data;
  if ((uint64_t)size > (SIZE_MAX - SP_FD_OVH - 16) / 2 || !sp_fd_grow(s, size))
    sp_raise_cls("NoMemoryError", "failed to allocate memory");
  memmove(s->data + s->len, (own ? s->data : src) + start, (size_t)len);
  s->data[size] = 0;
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

/* Builtin String#<< on a boxed String handle (without subclass/reopen hooks):
   enforce FrozenError before looking at the operand, reject an out-of-range
   Bignum with RangeError, append an Integer codepoint, or convert other
   operands through #to_str (TypeError otherwise). */
sp_RbVal sp_poly_str_shl_builtin(sp_RbVal a, sp_RbVal b) {
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  sp_String *s = (sp_String *)a.v.p;
  sp_strbuf_check_modifiable(s, "<<");
  if (sp_rbval_is_string(b)) {
    sp_String_append_bin(s, sp_rbval_string_bytes(b));
    return a;
  }
  if (b.tag == SP_TAG_BIGINT) {
    if (!b.v.p || !sp_bigint_fits_int((sp_Bigint *)b.v.p))
      sp_raise_cls("RangeError", "bignum out of char range");
    const char *ch = sp_int_codepoint_to_str_in(sp_String_cstr(s), (sp_int)sp_bigint_to_int((sp_Bigint *)b.v.p));
    SP_GC_ROOT_STR(ch);
    sp_String_append_bin(s, ch);
    return a;
  }
  if (b.tag == SP_TAG_INT) {
    const char *ch = sp_int_codepoint_to_str_in(sp_String_cstr(s), b.v.i);
    SP_GC_ROOT_STR(ch);
    sp_String_append_bin(s, ch);
    return a;
  }
  if (b.tag == SP_TAG_CLASS || b.tag == SP_TAG_ENCODING) sp_raise_no_str_conversion(b);
  sp_RbVal bsub = sp_poly_bsub_obj(b);
  const char *text = sp_poly_arg_str_chk(sp_poly_is_user_obj(bsub) ? bsub : b);
  SP_GC_ROOT_STR(text);
  sp_String_append_bin(s, text);
  return a;
}

/* String#<< on a boxed String handle: check a subclass or reopened String#<<
   first, then fall back to builtin String#<<. */
sp_RbVal sp_poly_str_shl(sp_RbVal a, sp_RbVal b) {
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  if (sp_user_binop_hook) {
    sp_bool h = FALSE;
    sp_RbVal sub = sp_poly_bsub_obj(a);
    if (sp_poly_is_user_obj(sub)) {
      sp_RbVal r = sp_user_binop_hook("<<", sub, b, &h);
      if (h) return r;
    }
    sp_RbVal r = sp_user_binop_hook("<<", a, b, &h);
    if (h) return r;
  }
  return sp_poly_str_shl_builtin(a, b);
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

/* A line walk given no separator takes `$/` once a program assigned one:
   it runs as one given that String, or nil (the whole text). */
static void sp_string_line_rs(sp_RbVal *separator, sp_int *argc) {
  if (*argc || !sp_rs_set) return;
  *separator = sp_rs ? sp_box_str_new(sp_rs) : sp_box_nil();
  *argc = 1;
}

sp_StrArray *sp_poly_string_lines(sp_RbVal receiver, sp_RbVal separator,
                                sp_RbVal keywords, sp_int argc, const char *method) {
  SP_GC_ROOT_RBVAL(receiver);
  SP_GC_ROOT_RBVAL(separator);
  SP_GC_ROOT_RBVAL(keywords);
  sp_string_line_rs(&separator, &argc);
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
  sp_string_line_rs(&separator, &argc);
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
  sp_RbVal separator = cap->separator;
  sp_int argc = cap->argc;
  SP_GC_ROOT_RBVAL(separator);
  sp_string_line_rs(&separator, &argc);
  if (argc > 1) sp_raise_arity(argc, 0, 1, NULL);
  sp_bool chomp = sp_string_line_chomp(cap->keywords);
  sp_File *io = sp_string_line_io(cap->receiver);
  if (io) {
    const char *sep = argc && sp_poly_nil_p(separator) ? NULL
                    : argc ? sp_poly_arg_str_chk(separator) : SPL("\n");
    SP_GC_ROOT_STR(sep);
    for (const char *line; (line = sp_File_gets_sep(io, sep, 0, chomp));)
      sp_Fiber_yield(sp_box_obj(sp_String_new_shared(line), SP_BUILTIN_STRBUF));
  }
  else if (argc && sp_poly_nil_p(separator)) {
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
      if (argc) {
        sep = sp_poly_arg_str_chk(separator);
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
    sp_string_line_rs(&separator, &argc);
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
  if (!t) return sp_box_nil();
  sp_int idx = sp_PolyPolyHash_find_slot(t, sp_box_sym(name));
  return idx >= 0 ? t->vals[idx] : sp_box_nil();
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
sp_RbVal (*sp_class_user_to_str_fn)(sp_Class, int *);
sp_RbVal (*sp_class_user_inspect_fn)(sp_Class, int *);
const char *(*sp_array_user_inspect_fn)(sp_RbVal);
const char *(*sp_str_user_inspect_fn)(sp_RbVal);
const char *(*sp_hash_user_inspect_fn)(sp_RbVal);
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

/* A boxed Range's to_s or inspect where the Range is an instance of a
   subclass of the program's that defines the method: the class's own, or
   NULL (the Range's). */
static const char *sp_poly_rangesub_display(sp_RbVal v, int inspect) {
  if (!sp_bsub_cls_fn || sp_bsub_cls_fn(v) < 0) return NULL;
  sp_RbVal result;
  if (!sp_user_display_box(v, inspect, &result)) return NULL;
  return inspect ? sp_poly_to_s(result) : sp_strface_b_box(result);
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
sp_user_binop_fn sp_user_eql_hook_lib;
sp_user_coerce_fn sp_user_coerce_hook_lib;
sp_obj_cmp_fn sp_obj_cmp_hook_lib;
sp_bool (*sp_obj_comparable_hook_lib)(int cls_id);
sp_obj_succ_fn sp_obj_succ_hook_lib;
int (*sp_poly_is_a_hook_lib)(sp_RbVal, sp_Class);
sp_user_aset_fn sp_user_aset_hook_lib;
sp_orange_walk_fn sp_orange_walk_lib;   /* the generated unit's Range walk (SP_ORANGE_WALK) */
static sp_PolyArray *sp_orange_walk_checked(const sp_ObjRange *r) {
  if (r->first.tag == SP_TAG_NIL) sp_raise_cls("TypeError", "can't iterate from NilClass");
  if (r->last.tag == SP_TAG_NIL) sp_raise_cls("RangeError", "cannot convert endless range to an array");
  if (!sp_orange_walk_lib)
    sp_raise_cls("TypeError", sp_sprintf("can't iterate from %s", sp_poly_class_name(r->first)));
  return sp_orange_walk_lib(r);
}
#undef SP_ORANGE_WALK
#define SP_ORANGE_WALK(r) sp_orange_walk_checked(r)
sp_obj_eq_fn sp_obj_eq_hook_lib;
sp_obj_hash_fn sp_obj_hash_hook_lib;
sp_obj_eql_fn sp_obj_eql_hook_lib;
void (*sp_user_init_copy_hook_lib)(sp_RbVal, sp_RbVal, int);
sp_RbVal (*sp_bsub_dup_hook_lib)(sp_RbVal, int, sp_bool *);
/* the symbol interner is generated per program too; a keyword name that is not
   a known symbol reaches it through the hook the generated unit installs */
sp_sym sp_poly_cold_sym_intern(const char *s) { return sp_json_sym_intern_fn ? sp_json_sym_intern_fn(s) : (sp_sym)0; }
/* and a counted name, for sp_thread_local_key: preserves embedded NUL bytes
   through the TU-installed counted interner hook. */
sp_sym sp_poly_cold_sym_intern_n(const char *s, size_t n) {
  return sp_sym_intern_n_fn ? sp_sym_intern_n_fn(s, n) : sp_poly_cold_sym_intern(s);
}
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

sp_RbVal sp_poly_puts_operand(sp_RbVal v) { return sp_poly_ary_operand(v); }

void sp_poly_puts(sp_RbVal v)
{
  /* the program's reopened #to_s of a builtin; puts of an Array prints its elements */
  if (sp_builtin_display_fn && !(v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id))) {
    int found = 0;
    SP_GC_ROOT_RBVAL(v);
    const char *us = sp_strface_b_box(sp_builtin_display_fn(v, 0, &found));
    if (found && us) { sp_puts_line(us); return; }
  }
  switch (v.tag) {
    case SP_TAG_INT: printf("%lld\n", (long long)v.v.i); break;
    case SP_TAG_FLT: sp_puts_line(sp_float_to_s(v.v.f)); break;
    case SP_TAG_BOOL: puts(v.v.b ? "true" : "false"); break;
    case SP_TAG_NIL: putchar('\n'); break;
    case SP_TAG_SYM: sp_puts_line(sp_sym_to_s((sp_sym)v.v.i)); break;
    case SP_TAG_ENCODING: sp_puts_line(v.v.s ? v.v.s : sp_str_empty); break;
    case SP_TAG_CLASS: sp_puts_line(sp_class_val_user(v, sp_class_user_to_s_fn)); break;
    case SP_TAG_BIGINT: sp_puts_line(sp_bigint_to_s((sp_Bigint *)v.v.p)); break;
    case SP_TAG_OBJ: {
      /* MRI's `puts arr` iterates an Array, printing one element per
         line (using to_s on each); a non-Array OBJ falls back to
         inspect / class-name. */
      /* rooted for the walk: a fresh Array that only this call holds (a
         method's answer of more than one class) is freed partway by a
         collection an element's render runs, as sp_File_puts_val roots it */
      SP_GC_ROOT_RBVAL(v);
      /* (a Range subclass instance whose class defines the method) */
      if (sp_poly_is_range_kind(v.cls_id)) {
        const char *rs = sp_poly_rangesub_display(v, 0);
        if (rs) { sp_puts_line(rs); break; }
      }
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
            sp_puts_line(sp_float_opt_to_s(sp_FloatArray_oget(_a, _i)));
          }
          break;
        }
        case SP_BUILTIN_STR_ARRAY: {
          sp_StrArray *_a = (sp_StrArray *)v.v.p;
          for (sp_int _i = 0; _i < _a->len; _i++) {
            const char *_s = SP_SEB(_a->data[_i]);
            sp_puts_str_line(_s);
          }
          break;
        }
        case SP_BUILTIN_SYM_ARRAY: {
          sp_IntArray *_a = (sp_IntArray *)v.v.p;
          for (sp_int _i = 0; _i < _a->len; _i++) {
            const char *_s = sp_sym_to_s((sp_sym)_a->data[_a->start + _i]);
            sp_puts_line(_s);
          }
          break;
        }
        case SP_BUILTIN_RANGE: sp_puts_line(sp_range_str(*(sp_Range *)v.v.p)); break;
        case SP_BUILTIN_FLOAT_RANGE: sp_puts_line(sp_frange_inspect(*(sp_FloatRange *)v.v.p)); break;
        case SP_BUILTIN_STR_RANGE: sp_puts_line(sp_srange_to_s(sp_srange_value(v.v.p))); break;
        /* a Time subclass instance, boxed as its Time, shows through its
           class's to_s (an override of its own included) */
        case SP_BUILTIN_TIME: sp_puts_str_line(sp_poly_time_display(v, 0, NULL)); break;
        case SP_BUILTIN_STRBUF: sp_puts_str_line(sp_String_cstr((sp_String *)v.v.p)); break;
        case SP_BUILTIN_COMPLEX: sp_puts_line(sp_complex_to_s(*(sp_Complex *)v.v.p)); break;
        case SP_BUILTIN_RATIONAL: sp_puts_line(sp_rational_to_s(*(sp_Rational *)v.v.p)); break;
        case SP_BUILTIN_BIG_RATIONAL: sp_puts_line(sp_brat_to_s((sp_BigRational *)v.v.p)); break;
        case SP_BUILTIN_REGEX: sp_puts_line(sp_re_to_s_str(v.v.p)); break;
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
           to_s for an object read from a collection (#3189). One that answers
           to_ary with an Array prints that Array's elements, as CRuby's does. */
        default: {
          sp_RbVal a = sp_poly_puts_operand(v);
          if (a.v.p != v.v.p) { sp_poly_puts(a); break; }
          sp_puts_line(sp_poly_to_s(v)); break;
        }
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
  if (sp_builtin_display_fn) {
    int found = 0;
    SP_GC_ROOT_RBVAL(v);
    const char *us = sp_strface_b_box(sp_builtin_display_fn(v, 0, &found));
    if (found && us) return sp_display_counted_bytes(us, length);
  }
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
      /* (a Range subclass instance whose class defines the method) */
      if (sp_poly_is_range_kind(v.cls_id)) {
        const char *rs = sp_poly_rangesub_display(v, 0);
        if (rs) return sp_display_counted_bytes(rs, length);
      }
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
        /* Addrinfo#to_s is its packed sockaddr, as the typed arm answers */
        case SP_BUILTIN_ADDRINFO: {
          extern const char *sp_addrinfo_to_sockaddr(sp_Addrinfo *a);
          return sp_display_counted_bytes(sp_addrinfo_to_sockaddr((sp_Addrinfo *)v.v.p), length);
        }
        case SP_BUILTIN_TIME_RANGE: return sp_trange_to_s((sp_TimeRange *)v.v.p);
        case SP_BUILTIN_OBJ_RANGE: return sp_orange_to_s((sp_ObjRange *)v.v.p);
        case SP_BUILTIN_FIBER: return sp_Fiber_inspect((sp_Fiber *)v.v.p);
        case SP_BUILTIN_THREAD: return sp_Thread_inspect((sp_thread *)v.v.p);
        /* OpenStruct#to_s is its inspect, as sp_poly_inspect renders it */
        case SP_BUILTIN_OPENSTRUCT: return sp_OpenStruct_inspect((struct sp_OpenStruct_s *)v.v.p);
        /* as the typed to_s renders each: an Enumerator and a Random by
           their inspect, ARGF by its name; a boxed one fell through to "" */
        case SP_BUILTIN_ENUMERATOR: return sp_enum_to_s((sp_Enumerator *)v.v.p);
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
        case SP_BUILTIN_INT_STR_HASH: case SP_BUILTIN_INT_INT_HASH:
        case SP_BUILTIN_STR_POLY_HASH:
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
  /* MatchData#[start, length]: an Array of groups, as the typed form
     answers; the default below answered nil */
  if (a.cls_id == SP_BUILTIN_MATCHDATA && a.v.p) {
    sp_PolyArray *r = sp_MatchData_aref_len((sp_MatchData *)a.v.p, start, len);
    return r ? sp_box_poly_array(r) : sp_box_nil();
  }
  /* arr[start, negative] is nil in CRuby (the slice helpers would return []) */
  if (len < 0 && sp_poly_is_array_kind(a.cls_id)) return sp_box_nil();
  /* ...and so is a start past the end or before the beginning; one at the
     end is [] */
  if (sp_poly_is_array_kind(a.cls_id)) {
    sp_int n = sp_poly_arr_len(a);
    if (start < 0) start += n;
    if (start < 0 || start > n) return sp_box_nil();
  }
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

/* Range#to_s and Range#inspect of a Range subclass instance's Range, by its
   kind: what its class answers where it defines neither */
const char *sp_RangeSub_to_s(sp_RangeSub *r) {
  switch (r->kind) {
    case SP_BUILTIN_FLOAT_RANGE: return sp_frange_inspect(r->u.f);
    case SP_BUILTIN_STR_RANGE: return sp_srange_to_s(r->u.s);
    case SP_BUILTIN_TIME_RANGE: return sp_trange_to_s(&r->u.t);
    case SP_BUILTIN_OBJ_RANGE: return sp_orange_to_s(&r->u.o);
    default: return sp_range_str(r->u.i);
  }
}
const char *sp_RangeSub_inspect(sp_RangeSub *r) {
  switch (r->kind) {
    case SP_BUILTIN_FLOAT_RANGE: return sp_frange_inspect(r->u.f);
    case SP_BUILTIN_STR_RANGE: return sp_srange_inspect(r->u.s);
    case SP_BUILTIN_TIME_RANGE: return sp_trange_inspect(&r->u.t);
    case SP_BUILTIN_OBJ_RANGE: return sp_orange_inspect(&r->u.o);
    default: return sp_Range_inspect(&r->u.i);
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
  if (sp_builtin_display_fn) {
    int found = 0;
    SP_GC_ROOT_RBVAL(v);
    const char *us = sp_strface_b_box(sp_builtin_display_fn(v, 1, &found));
    if (found && us) return us;
  }
  /* a String, where the program reopens String#inspect (pp prints a String by its inspect too) */
  if (sp_str_user_inspect_fn && sp_rbval_is_string(v)) {
    const char *r = sp_str_user_inspect_fn(v);
    if (r) return r;
  }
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
      /* a Hash of any kind, where the program reopens Hash#inspect */
      if (sp_hash_user_inspect_fn && !sp_pp_printing && sp_poly_is_hash_kind(v.cls_id)) {
        const char *r = sp_hash_user_inspect_fn(v);
        if (r) return r;
      }
      /* (a Range subclass instance whose class defines the method) */
      if (sp_poly_is_range_kind(v.cls_id)) {
        const char *rs = sp_poly_rangesub_display(v, 1);
        if (rs) return rs;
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
        /* #<Addrinfo: 127.0.0.1:53 UDP>, as the typed inspect renders it: a
           boxed one (an element of recvfrom's pair) showed the address below */
        case SP_BUILTIN_ADDRINFO: return sp_addrinfo_inspect((sp_Addrinfo *)v.v.p);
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

/* Single-allocation backing buffers for poly-valued Hash tables.
   cap is always a power of two >= 4 (SP_HASH_INIT_CAP / sp_hash_cap_for), so
   every sub-array offset is naturally aligned and h->keys is the base pointer
   freed by a single sp_pl_free. */
_Static_assert((4 * sizeof(const char *)) % _Alignof(sp_RbVal) == 0,
               "sp_StrPolyHash vals offset must satisfy sp_RbVal alignment");
_Static_assert((4 * sizeof(sp_sym)) % _Alignof(sp_RbVal) == 0,
               "sp_SymPolyHash vals offset must satisfy sp_RbVal alignment");
_Static_assert((4 * sizeof(sp_RbVal)) % _Alignof(sp_int) == 0,
               "sp_PolyPolyHash hs offset must satisfy sp_int alignment");

static inline void sp_StrPolyHash_alloc_buf(sp_StrPolyHash *h, sp_int cap, int zero_keys) {
  if (cap <= 0 || (uintmax_t)cap > SIZE_MAX / SP_STRPOLYHASH_SLOT) sp_oom_die();
  char *buf = (char *)sp_pl_alloc((size_t)cap * SP_STRPOLYHASH_SLOT);
  size_t kb = (size_t)cap * sizeof(const char *);
  size_t vb = (size_t)cap * sizeof(sp_RbVal);
  h->keys = (const char **)buf;
  h->vals = (sp_RbVal *)(buf + kb);
  h->order = (const char **)(buf + kb + vb);
  if (zero_keys) memset(h->keys, 0, kb);
}

static inline void sp_SymPolyHash_alloc_buf(sp_SymPolyHash *h, sp_int cap, int init_keys) {
  if (cap <= 0 || (uintmax_t)cap > SIZE_MAX / SP_SYMPOLYHASH_SLOT) sp_oom_die();
  char *buf = (char *)sp_pl_alloc((size_t)cap * SP_SYMPOLYHASH_SLOT);
  size_t kb = (size_t)cap * sizeof(sp_sym);
  size_t vb = (size_t)cap * sizeof(sp_RbVal);
  h->keys = (sp_sym *)buf;
  h->vals = (sp_RbVal *)(buf + kb);
  h->order = (sp_sym *)(buf + kb + vb);
  if (init_keys) memset(h->keys, -1, kb);
}

static inline void sp_PolyPolyHash_alloc_buf(sp_PolyPolyHash *h, sp_int cap, int zero_occ) {
  if (cap <= 0 || (uintmax_t)cap > SIZE_MAX / SP_POLYPOLYHASH_SLOT) sp_oom_die();
  char *buf = (char *)sp_pl_alloc((size_t)cap * SP_POLYPOLYHASH_SLOT);
  size_t kvb = (size_t)cap * sizeof(sp_RbVal);
  size_t ib = (size_t)cap * sizeof(sp_int);
  h->keys = (sp_RbVal *)buf;
  h->vals = (sp_RbVal *)(buf + kvb);
  h->hs = (sp_int *)(buf + 2 * kvb);
  h->order = (sp_int *)(buf + 2 * kvb + ib);
  h->occ = (sp_bool *)(buf + 2 * kvb + 2 * ib);
  if (zero_occ) memset(h->occ, 0, (size_t)cap * sizeof(sp_bool));
}

sp_StrPolyHash *sp_StrPolyHash_dup(sp_StrPolyHash *h)
{
  if (!h) return NULL;
  SP_GC_ROOT(h);
  if (h->len == 0) {
    sp_StrPolyHash *r = sp_StrPolyHash_new();
    r->default_v = h->default_v;
    r->dproc = h->dproc;
    r->dproc_self = h->dproc_self;
    return r;
  }
  if (h->cap <= SP_HASH_INIT_CAP || h->len * 4 >= h->cap) {
    sp_StrPolyHash *r = (sp_StrPolyHash *)sp_gc_alloc(sizeof(sp_StrPolyHash), sp_StrPolyHash_fin, sp_StrPolyHash_scan);
    sp_int cap = h->cap;
    sp_StrPolyHash_alloc_buf(r, cap, 0);
    r->cap = cap;
    r->mask = h->mask;
    r->len = h->len;
    memcpy(r->keys, h->keys, (size_t)cap * (sizeof(const char *) + sizeof(sp_RbVal)));
    memcpy(r->order, h->order, (size_t)h->len * sizeof(const char *));
    r->default_v = h->default_v;
    r->dproc = h->dproc;
    r->dproc_self = h->dproc_self;
    sp_gc_payload_resize(r, 0, (size_t)cap * SP_STRPOLYHASH_SLOT);
    return r;
  }
  sp_StrPolyHash *r = (sp_StrPolyHash *)sp_gc_alloc(sizeof(sp_StrPolyHash), sp_StrPolyHash_fin, sp_StrPolyHash_scan);
  sp_StrPolyHash_init_cap(r, sp_hash_cap_for(h->len));
  r->default_v = h->default_v;
  r->dproc = h->dproc;
  r->dproc_self = h->dproc_self;
  memcpy(r->order, h->order, (size_t)h->len * sizeof(const char *));
  r->len = h->len;
  for (sp_int i = 0; i < h->cap; i++) {
    if (!h->keys[i]) continue;
    sp_int idx = (sp_int)(sp_str_hash(h->keys[i]) & r->mask);
    while (r->keys[idx]) idx = (idx + 1) & r->mask;
    r->keys[idx] = h->keys[i];
    r->vals[idx] = h->vals[i];
  }
  return r;
}

/* A live order entry is the stored key itself. A snapshot taken before
   a Ruby callback may instead name a deleted and reinserted key. */
static inline sp_int sp_StrPolyHash_slot_ord(sp_StrPolyHash *h, const char *k) {
  sp_int idx = (sp_int)(sp_str_hash(k) & h->mask);
  while (h->keys[idx]) {
    if (h->keys[idx] == k) return idx;
    idx = (idx + 1) & h->mask;
  }
  return -1;
}

sp_StrPolyHash *sp_StrPolyHash_merge(sp_StrPolyHash *a, sp_StrPolyHash *b)
{
  if (SP_UNLIKELY(!a)) sp_nil_recv("merge");
  SP_GC_ROOT(a); SP_GC_ROOT(b);
  if (a == b) return sp_StrPolyHash_dup(a);
  sp_StrPolyHash *r = sp_StrPolyHash_dup(a);
  if (b && b->len > 0) {
    SP_GC_ROOT(r);
    for (sp_int i = 0; i < b->len; i++) {
      const char *k = b->order[i];
      sp_int bi = sp_StrPolyHash_slot_ord(b, k);
      if (bi >= 0) sp_StrPolyHash_set(r, k, b->vals[bi]);
    }
  }
  return r;
}

void sp_StrPolyHash_clear(sp_StrPolyHash *h)
{
  if (SP_UNLIKELY(!h)) sp_nil_recv("clear");
  memset(h->keys, 0, (size_t)h->cap * sizeof(const char *));
  h->len = 0;
}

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

/* Direct byte-slice replacement lookup for Regexp#gsub/#sub(re, hash): avoids
   allocating a temporary String key per match when no default_proc or
   compare_by_identity is active (a String lookup uses String#eql?(stored_key),
   which only matches String keys by bytes and encoding and never calls user
   code on stored keys). */
const char *sp_PolyPolyHash_repl_bytes(sp_PolyPolyHash *h, const char *m, size_t mlen, int m_bin)
{
  if (!h) return &("\xff" "")[1];
  SP_GC_ROOT(h);
  if (SP_UNLIKELY(h->dproc || h->ident)) {
    char *ks = (char *)sp_str_from_bytes(m, mlen);
    if (m_bin) sp_str_mark_binary(ks);
    SP_GC_ROOT_STR(ks);
    return sp_PolyPolyHash_repl(h, ks);
  }
  sp_RbVal val = h->default_v;
  if (h->len > 0 && h->occ) {
    int hi;
    uint64_t hk = sp_str_hash_n(m, mlen, &hi);
    if (hi && m_bin) hk ^= 0x9e3779b97f4a7c15ULL;
    if (!hk) hk = 1;
    sp_int hs = sp_hash_slot((sp_int)hk);
    sp_int idx = (sp_int)(hs & h->mask);
    while (h->occ[idx]) {
      if (h->hs[idx] == hs) {
        sp_RbVal sk = h->keys[idx];
        if (sp_rbval_is_string(sk)) {
          const char *sb = sp_rbval_string_bytes(sk);
          if (sb && sp_str_byte_len(sb) == mlen && (mlen == 0 || memcmp(sb, m, mlen) == 0)) {
            if (!hi || (sp_str_is_binary(sb) ? 1 : 0) == m_bin) {
              val = h->vals[idx];
              break;
            }
          }
        }
      }
      idx = (idx + 1) & h->mask;
    }
  }
  if (val.tag == SP_TAG_NIL) return &("\xff" "")[1];
  if (sp_rbval_is_string(val)) {
    const char *s = sp_rbval_string_bytes(val);
    return s ? s : &("\xff" "")[1];
  }
  return sp_poly_to_s(val);
}

sp_SymPolyHash *sp_SymPolyHash_merge(sp_SymPolyHash *a, sp_SymPolyHash *b)
{
  if (SP_UNLIKELY(!a)) sp_nil_recv("merge");
  SP_GC_ROOT(a); SP_GC_ROOT(b);
  if (a == b) return sp_SymPolyHash_dup(a);
  sp_SymPolyHash *r = sp_SymPolyHash_dup(a);
  if (b && b->len > 0) {
    SP_GC_ROOT(r);
    for (sp_int i = 0; i < b->len; i++) {
      sp_sym k = b->order[i];
      sp_int bi = sp_SymPolyHash_find_slot(b, k);
      if (bi >= 0) sp_SymPolyHash_set(r, k, b->vals[bi]);
    }
  }
  return r;
}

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

sp_SymPolyHash *sp_SymPolyHash_dup(sp_SymPolyHash *h)
{
  if (!h) return NULL;
  SP_GC_ROOT(h);
  if (h->len == 0) {
    sp_SymPolyHash *r = sp_SymPolyHash_new();
    r->default_v = h->default_v;
    r->dproc = h->dproc;
    r->dproc_self = h->dproc_self;
    r->ident = h->ident;
    return r;
  }
  if (h->cap <= SP_HASH_INIT_CAP || h->len * 4 >= h->cap) {
    sp_SymPolyHash *r = (sp_SymPolyHash *)sp_gc_alloc(sizeof(sp_SymPolyHash), sp_SymPolyHash_fin, sp_SymPolyHash_scan);
    sp_int cap = h->cap;
    sp_SymPolyHash_alloc_buf(r, cap, 0);
    r->cap = cap;
    r->mask = h->mask;
    r->len = h->len;
    memcpy(r->keys, h->keys, (size_t)cap * (sizeof(sp_sym) + sizeof(sp_RbVal)));
    memcpy(r->order, h->order, (size_t)h->len * sizeof(sp_sym));
    r->default_v = h->default_v;
    r->dproc = h->dproc;
    r->dproc_self = h->dproc_self;
    r->ident = h->ident;
    sp_gc_payload_resize(r, 0, (size_t)cap * SP_SYMPOLYHASH_SLOT);
    return r;
  }
  sp_SymPolyHash *r = (sp_SymPolyHash *)sp_gc_alloc(sizeof(sp_SymPolyHash), sp_SymPolyHash_fin, sp_SymPolyHash_scan);
  sp_SymPolyHash_init_cap(r, sp_hash_cap_for(h->len));
  r->default_v = h->default_v;
  r->dproc = h->dproc;
  r->dproc_self = h->dproc_self;
  r->ident = h->ident;
  memcpy(r->order, h->order, (size_t)h->len * sizeof(sp_sym));
  r->len = h->len;
  for (sp_int i = 0; i < h->cap; i++) {
    if (h->keys[i] < 0) continue;
    sp_int idx = (sp_int)(((sp_int)h->keys[i]) & r->mask);
    while (r->keys[idx] >= 0) idx = (idx + 1) & r->mask;
    r->keys[idx] = h->keys[i];
    r->vals[idx] = h->vals[i];
  }
  return r;
}

void sp_SymPolyHash_clear(sp_SymPolyHash *h)
{
  if (SP_UNLIKELY(!h)) sp_nil_recv("clear");
  memset(h->keys, -1, (size_t)h->cap * sizeof(sp_sym));
  h->len = 0;
}

const char*sp_SymPolyHash_inspect(sp_SymPolyHash*h)
{return h?sp_inspect_container(sp_box_obj(h,SP_BUILTIN_SYM_POLY_HASH)):SPL("nil");}

static inline int sp_rbval_raw_eq(sp_RbVal a, sp_RbVal b)
{
  if (a.tag != b.tag) return 0;
  switch (a.tag) {
    case SP_TAG_NIL: return 1;
    case SP_TAG_BOOL: return a.v.b == b.v.b;
    case SP_TAG_INT:
    case SP_TAG_SYM:
    case SP_TAG_ENCODING: return a.v.i == b.v.i;
    case SP_TAG_FLT: return memcmp(&a.v.f, &b.v.f, sizeof(a.v.f)) == 0;
    case SP_TAG_BIGINT: return a.v.p == b.v.p;
    case SP_TAG_CLASS: return a.cls_id == b.cls_id && (a.cls_id == SP_CLASS_BY_NAME ? a.v.s == b.v.s : a.v.i == b.v.i);
    case SP_TAG_OBJ:
    default: return a.cls_id == b.cls_id && a.v.p == b.v.p;
  }
}

static sp_PolyArray *sp_poly_hash_snapshot_keys(sp_RbVal h)
{
  SP_GC_ROOT_RBVAL(h);
  if (h.tag != SP_TAG_OBJ || !h.v.p) return sp_PolyArray_new();
  switch (h.cls_id) {
    case SP_BUILTIN_STR_INT_HASH: {
      sp_StrIntHash *x = (sp_StrIntHash *)h.v.p;
      sp_PolyArray *ks = sp_PolyArray_new_cap(x->len); SP_GC_ROOT(ks);
      for (sp_int i = 0; i < x->len; i++) sp_PolyArray_push(ks, sp_box_str_new(x->order[i]));
      return ks;
    }
    case SP_BUILTIN_STR_STR_HASH: {
      sp_StrStrHash *x = (sp_StrStrHash *)h.v.p;
      sp_PolyArray *ks = sp_PolyArray_new_cap(x->len); SP_GC_ROOT(ks);
      for (sp_int i = 0; i < x->len; i++) sp_PolyArray_push(ks, sp_box_str_new(x->order[i]));
      return ks;
    }
    case SP_BUILTIN_INT_STR_HASH: {
      sp_IntStrHash *x = (sp_IntStrHash *)h.v.p;
      sp_PolyArray *ks = sp_PolyArray_new_cap(x->len); SP_GC_ROOT(ks);
      for (sp_int i = 0; i < x->len; i++) sp_PolyArray_push(ks, sp_box_int(x->order[i]));
      return ks;
    }
    case SP_BUILTIN_INT_INT_HASH: {
      sp_IntIntHash *x = (sp_IntIntHash *)h.v.p;
      sp_PolyArray *ks = sp_PolyArray_new_cap(x->len); SP_GC_ROOT(ks);
      for (sp_int i = 0; i < x->len; i++) sp_PolyArray_push(ks, sp_box_int(x->order[i]));
      return ks;
    }
    case SP_BUILTIN_STR_POLY_HASH: {
      sp_StrPolyHash *x = (sp_StrPolyHash *)h.v.p;
      sp_PolyArray *ks = sp_PolyArray_new_cap(x->len); SP_GC_ROOT(ks);
      for (sp_int i = 0; i < x->len; i++) sp_PolyArray_push(ks, sp_box_str_new(x->order[i]));
      return ks;
    }
    case SP_BUILTIN_SYM_POLY_HASH: {
      sp_SymPolyHash *x = (sp_SymPolyHash *)h.v.p;
      sp_PolyArray *ks = sp_PolyArray_new_cap(x->len); SP_GC_ROOT(ks);
      for (sp_int i = 0; i < x->len; i++) sp_PolyArray_push(ks, sp_box_sym(x->order[i]));
      return ks;
    }
    case SP_BUILTIN_POLY_POLY_HASH:
      return sp_PolyPolyHash_keys((sp_PolyPolyHash *)h.v.p);
    default:
      return sp_PolyArray_new();
  }
}

static inline sp_int sp_StrIntHash_find_slot(const sp_StrIntHash *h, const char *k)
{
  if (!h || !k) return -1;
  sp_int idx = (sp_int)(sp_str_hash(k) & h->mask);
  while (h->keys[idx]) {
    if (sp_str_probe_eq(h->keys[idx], k)) return idx;
    idx = (idx + 1) & h->mask;
  }
  return -1;
}

static inline sp_int sp_StrStrHash_find_slot(const sp_StrStrHash *h, const char *k)
{
  if (!h || !k) return -1;
  sp_int idx = (sp_int)(sp_str_hash(k) & h->mask);
  while (h->keys[idx]) {
    if (sp_str_probe_eq(h->keys[idx], k)) return idx;
    idx = (idx + 1) & h->mask;
  }
  return -1;
}

static inline sp_int sp_IntStrHash_find_slot(const sp_IntStrHash *h, sp_int k)
{
  if (!h) return -1;
  sp_int idx = _sp_istr_idx(h->mask, k);
  while (h->used[idx]) {
    if (h->keys[idx] == k) return idx;
    idx = (idx + 1) & h->mask;
  }
  return -1;
}

static inline sp_int sp_IntIntHash_find_slot(const sp_IntIntHash *h, sp_int k)
{
  if (!h) return -1;
  sp_int idx = _sp_istr_idx(h->mask, k);
  while (h->used[idx]) {
    if (h->keys[idx] == k) return idx;
    idx = (idx + 1) & h->mask;
  }
  return -1;
}

static inline int sp_poly_is_prim_hash_kind(int cls_id)
{
  return cls_id == SP_BUILTIN_STR_INT_HASH || cls_id == SP_BUILTIN_STR_STR_HASH ||
         cls_id == SP_BUILTIN_INT_STR_HASH || cls_id == SP_BUILTIN_INT_INT_HASH;
}

static inline uint64_t sp_rbval_raw_hash(sp_RbVal a)
{
  uint64_t x = (uint64_t)(unsigned int)a.tag;
  switch (a.tag) {
    case SP_TAG_NIL: break;
    case SP_TAG_BOOL: x = (x << 1) | (uint64_t)(a.v.b != 0); break;
    case SP_TAG_INT:
    case SP_TAG_SYM:
    case SP_TAG_ENCODING: x ^= (uint64_t)(unsigned long long)a.v.i; break;
    case SP_TAG_FLT: {
      uint64_t bits = 0;
      memcpy(&bits, &a.v.f, sizeof(bits) < sizeof(a.v.f) ? sizeof(bits) : sizeof(a.v.f));
      x ^= bits;
      break;
    }
    case SP_TAG_BIGINT: x ^= (uint64_t)(uintptr_t)a.v.p; break;
    case SP_TAG_CLASS:
      x ^= ((uint64_t)(unsigned int)a.cls_id << 32) ^
           (a.cls_id == SP_CLASS_BY_NAME ? (uint64_t)(uintptr_t)a.v.s : (uint64_t)(unsigned long long)a.v.i);
      break;
    case SP_TAG_OBJ:
    default:
      x ^= ((uint64_t)(unsigned int)a.cls_id << 32) ^ (uint64_t)(uintptr_t)a.v.p;
      break;
  }
  x ^= x >> 30;
  x *= 0xbf58476d1ce4e5b9ULL;
  x ^= x >> 27;
  x *= 0x94d049bb133111ebULL;
  x ^= x >> 31;
  return x;
}

/* Lazy, GC-managed (unwind-safe) raw-key lookup index for PolyPolyHash
   snapshot walks so bulk mid-iteration deletions stay O(N) instead of O(N^2). */
typedef struct {
  sp_IntArray *tab; /* GC-rooted by caller: stores (order_pos + 1), 0 = empty */
  sp_int cap;
  uint32_t built_gen;
} sp_raw_key_idx;

static int sp_poly_hash_find_live_by_raw_key(sp_RbVal h, sp_int hint_idx, sp_RbVal raw_k, sp_RbVal *out_v);

static int sp_poly_hash_find_live_by_raw_key_cur(sp_RbVal h, sp_int *cursor, sp_raw_key_idx *ridx,
                                                 sp_RbVal raw_k, sp_RbVal *out_v)
{
  if (h.tag != SP_TAG_OBJ || !h.v.p) return 0;
  if (h.cls_id == SP_BUILTIN_POLY_POLY_HASH) {
    sp_PolyPolyHash *x = (sp_PolyPolyHash *)h.v.p;
    if (x->len == 0) return 0;
    sp_int cur = cursor ? *cursor : 0;
    if (cur >= 0 && cur < x->len) {
      sp_int oi = x->order[cur];
      if (sp_rbval_raw_eq(x->keys[oi], raw_k)) {
        *out_v = x->vals[oi];
        if (cursor) *cursor = cur + 1;
        return 1;
      }
    }
    if (ridx && x->len > 16) {
      if (!ridx->tab || ridx->built_gen != x->mod_gen) {
        SP_GC_ROOT_RBVAL(h);
        SP_GC_ROOT_RBVAL(raw_k);
        sp_int ncap = sp_hash_cap_for(x->len);
        if (!ridx->tab || ridx->tab->cap < ncap) ridx->tab = sp_IntArray_new_cap(ncap);
        while (x->len > 0 && sp_hash_cap_for(x->len) > ridx->tab->cap) {
          ncap = sp_hash_cap_for(x->len);
          ridx->tab = sp_IntArray_new_cap(ncap);
        }
        if (x->len == 0) return 0;
        ncap = sp_hash_cap_for(x->len);
        memset(ridx->tab->data, 0, (size_t)ncap * sizeof(sp_int));
        ridx->tab->len = ncap;
        ridx->cap = ncap;
        sp_int mask = ncap - 1;
        for (sp_int m = 0; m < x->len; m++) {
          sp_int oi = x->order[m];
          sp_int b = (sp_int)(sp_rbval_raw_hash(x->keys[oi]) & (uint64_t)mask);
          while (ridx->tab->data[b]) b = (b + 1) & mask;
          ridx->tab->data[b] = m + 1;
        }
        ridx->built_gen = x->mod_gen;
      }
      sp_int mask = ridx->cap - 1;
      sp_int b = (sp_int)(sp_rbval_raw_hash(raw_k) & (uint64_t)mask);
      while (ridx->tab->data[b]) {
        sp_int m = ridx->tab->data[b] - 1;
        if (m < x->len) {
          sp_int oi = x->order[m];
          if (oi < x->cap && x->occ[oi] && sp_rbval_raw_eq(x->keys[oi], raw_k)) {
            *out_v = x->vals[oi];
            if (cursor) *cursor = m + 1;
            return 1;
          }
        }
        b = (b + 1) & mask;
      }
      return 0;
    }
    for (sp_int m = 0; m < x->len; m++) {
      sp_int oi = x->order[m];
      if (sp_rbval_raw_eq(x->keys[oi], raw_k)) {
        *out_v = x->vals[oi];
        if (cursor) *cursor = m + 1;
        return 1;
      }
    }
    return 0;
  }
  return sp_poly_hash_find_live_by_raw_key(h, cursor ? *cursor : 0, raw_k, out_v);
}

static int sp_poly_hash_find_live_by_raw_key(sp_RbVal h, sp_int hint_idx, sp_RbVal raw_k, sp_RbVal *out_v)
{
  if (h.tag != SP_TAG_OBJ || !h.v.p) return 0;
  switch (h.cls_id) {
    case SP_BUILTIN_STR_INT_HASH: {
      sp_StrIntHash *x = (sp_StrIntHash *)h.v.p;
      sp_int idx = sp_StrIntHash_find_slot(x, sp_rbval_string_bytes(raw_k));
      if (idx < 0) return 0;
      *out_v = (SP_UNLIKELY(x->vnil != NULL) && sp_nilbit_get(x->vnil, idx))
                   ? sp_box_nil() : sp_box_int(x->vals[idx]);
      return 1;
    }
    case SP_BUILTIN_STR_STR_HASH: {
      sp_StrStrHash *x = (sp_StrStrHash *)h.v.p;
      sp_int idx = sp_StrStrHash_find_slot(x, sp_rbval_string_bytes(raw_k));
      if (idx < 0) return 0;
      *out_v = SP_SEBOX(x->vals[idx]);
      return 1;
    }
    case SP_BUILTIN_INT_STR_HASH: {
      sp_IntStrHash *x = (sp_IntStrHash *)h.v.p;
      sp_int idx = sp_IntStrHash_find_slot(x, raw_k.v.i);
      if (idx < 0) return 0;
      *out_v = SP_SEBOX(x->vals[idx]);
      return 1;
    }
    case SP_BUILTIN_INT_INT_HASH: {
      sp_IntIntHash *x = (sp_IntIntHash *)h.v.p;
      sp_int idx = sp_IntIntHash_find_slot(x, raw_k.v.i);
      if (idx < 0) return 0;
      *out_v = (SP_UNLIKELY(x->vnil != NULL) && sp_nilbit_get(x->vnil, idx))
                   ? sp_box_nil() : sp_box_int(x->vals[idx]);
      return 1;
    }
    case SP_BUILTIN_STR_POLY_HASH: {
      sp_StrPolyHash *x = (sp_StrPolyHash *)h.v.p;
      const char *k = sp_rbval_string_bytes(raw_k);
      sp_int idx = k ? sp_StrPolyHash_find_slot(x, k) : -1;
      if (idx < 0) return 0;
      *out_v = x->vals[idx];
      return 1;
    }
    case SP_BUILTIN_SYM_POLY_HASH: {
      sp_SymPolyHash *x = (sp_SymPolyHash *)h.v.p;
      sp_int idx = sp_SymPolyHash_find_slot(x, (sp_sym)raw_k.v.i);
      if (idx < 0) return 0;
      *out_v = x->vals[idx];
      return 1;
    }
    case SP_BUILTIN_POLY_POLY_HASH: {
      sp_PolyPolyHash *x = (sp_PolyPolyHash *)h.v.p;
      if (hint_idx >= 0 && hint_idx < x->len) {
        sp_int oi = x->order[hint_idx];
        if (sp_rbval_raw_eq(x->keys[oi], raw_k)) { *out_v = x->vals[oi]; return 1; }
      }
      for (sp_int m = 0; m < x->len; m++) {
        sp_int oi = x->order[m];
        if (sp_rbval_raw_eq(x->keys[oi], raw_k)) { *out_v = x->vals[oi]; return 1; }
      }
      return 0;
    }
    default:
      return 0;
  }
}

/* Value tags that cannot invoke user Ruby code during ==, eql?, or hash.
   Plain Strings (non-NULL SP_BUILTIN_STRBUF without a user String subclass)
   are safe when compared against another no-callback value or used as a key. */
static inline int sp_poly_val_no_cb(sp_RbVal v) {
  switch (v.tag) {
    case SP_TAG_INT:
    case SP_TAG_FLT:
    case SP_TAG_BOOL:
    case SP_TAG_NIL:
    case SP_TAG_SYM:
    case SP_TAG_BIGINT:
    case SP_TAG_ENCODING:
      return 1;
    case SP_TAG_OBJ:
      if (v.cls_id == SP_BUILTIN_STRBUF && v.v.p)
        return SP_LIKELY(sp_bsub_cls_fn == NULL) || sp_poly_bsub_obj(v).cls_id < 0;
      return 0;
    default:
      return 0;
  }
}

/* Fast equality for two values that both passed sp_poly_val_no_cb. */
static inline sp_bool sp_poly_prim_eq(sp_RbVal va, sp_RbVal vb, sp_bool eql) {
  if (va.tag == SP_TAG_INT && vb.tag == SP_TAG_INT) return va.v.i == vb.v.i;
  if (va.tag == SP_TAG_OBJ && vb.tag == SP_TAG_OBJ) {
    if (va.v.p == vb.v.p) return TRUE;
    return sp_str_eq(sp_String_cstr((sp_String *)va.v.p),
                     sp_String_cstr((sp_String *)vb.v.p));
  }
  if (va.tag == SP_TAG_FLT && vb.tag == SP_TAG_FLT)
    return va.v.f == vb.v.f || (va.v.f != va.v.f && vb.v.f != vb.v.f && memcmp(&va.v.f, &vb.v.f, sizeof va.v.f) == 0);
  if (sp_poly_tag_imm(va.tag) && sp_poly_tag_imm(vb.tag))
    return va.tag == vb.tag && (va.tag == SP_TAG_NIL || (va.tag == SP_TAG_BOOL ? va.v.b == vb.v.b : va.v.i == vb.v.i));
  return eql ? sp_poly_rb_eql(va, vb) : sp_poly_rb_equal(va, vb);
}

/* Fast inline value equality when no user ==/eql? hooks are installed. */
static inline sp_bool sp_poly_fast_eq_no_hooks(sp_RbVal va, sp_RbVal vb, sp_bool eql) {
  if (va.tag == SP_TAG_INT && vb.tag == SP_TAG_INT) return va.v.i == vb.v.i;
  if (va.tag == SP_TAG_OBJ && vb.tag == SP_TAG_OBJ && va.cls_id == vb.cls_id && va.v.p && vb.v.p) {
    if (va.v.p == vb.v.p) return TRUE;
    if (va.cls_id == SP_BUILTIN_STRBUF)
      return sp_str_eq(sp_String_cstr((sp_String *)va.v.p),
                       sp_String_cstr((sp_String *)vb.v.p));
  }
  if (va.tag == SP_TAG_FLT && vb.tag == SP_TAG_FLT)
    return va.v.f == vb.v.f || (va.v.f != va.v.f && vb.v.f != vb.v.f && memcmp(&va.v.f, &vb.v.f, sizeof va.v.f) == 0);
  if (sp_poly_tag_imm(va.tag) && sp_poly_tag_imm(vb.tag))
    return va.tag == vb.tag && (va.tag == SP_TAG_NIL || (va.tag == SP_TAG_BOOL ? va.v.b == vb.v.b : va.v.i == vb.v.i));
  return eql ? sp_poly_rb_eql(va, vb) : sp_poly_rb_equal(va, vb);
}

/* Probe a PolyPolyHash using a precomputed hash slot for a no-callback or
   identity key (avoids recomputing key hash and inline-compares int/sym). */
static inline sp_int sp_pph_find_slot_prehashed(const sp_PolyPolyHash *h, sp_RbVal k, sp_int hs) {
  sp_int idx = (sp_int)(hs & h->mask);
  while (h->occ[idx]) {
    if (h->hs[idx] == hs) {
      if (SP_LIKELY(!h->ident)) {
        sp_RbVal hk = h->keys[idx];
        if (k.tag == SP_TAG_INT && hk.tag == SP_TAG_INT) {
          if (hk.v.i == k.v.i) return idx;
        } else if (k.tag == SP_TAG_SYM && hk.tag == SP_TAG_SYM) {
          if (hk.v.i == k.v.i) return idx;
        } else if (k.tag == SP_TAG_OBJ && hk.tag == SP_TAG_OBJ &&
                   k.cls_id == SP_BUILTIN_STRBUF && hk.cls_id == SP_BUILTIN_STRBUF &&
                   k.v.p && hk.v.p) {
          if (hk.v.p == k.v.p ||
              sp_str_cmp_bytes(sp_String_cstr((sp_String *)hk.v.p),
                               sp_String_cstr((sp_String *)k.v.p)) == 0)
            return idx;
        } else if (sp_rbval_eql_key(hk, k)) {
          return idx;
        }
      } else if (sp_poly_equal(h->keys[idx], k)) {
        return idx;
      }
    }
    idx = (idx + 1) & h->mask;
  }
  return -1;
}

sp_PolyPolyHash *sp_PolyPolyHash_merge(sp_PolyPolyHash *a, sp_PolyPolyHash *b)
{
  if (SP_UNLIKELY(!a)) sp_nil_recv("merge");
  SP_GC_ROOT(a); SP_GC_ROOT(b);
  if (!b || b->len == 0) return sp_PolyPolyHash_dup(a);
  sp_int min_len = a->len >= b->len ? a->len : b->len;
  sp_int min_cap = sp_hash_cap_for(min_len);
  sp_bool a_dense = (a->len > 0 && (a->cap <= SP_HASH_INIT_CAP || a->len * 4 >= a->cap));
  sp_PolyPolyHash *r;
  if (a_dense && min_cap <= a->cap) {
    r = sp_PolyPolyHash_dup(a);
  } else {
    sp_int est = a->len;
    if (b->len <= (INTPTR_MAX >> 10) - est) est += b->len;
    else est = (INTPTR_MAX >> 10);
    sp_int need_cap = sp_hash_cap_for(est);
    r = (sp_PolyPolyHash *)sp_gc_alloc(sizeof(sp_PolyPolyHash), sp_PolyPolyHash_fin, sp_PolyPolyHash_scan);
    SP_GC_ROOT(r);
    sp_PolyPolyHash_init_cap(r, need_cap);
    r->default_v = a->default_v;
    r->dproc = a->dproc;
    r->dproc_self = a->dproc_self;
    r->ident = a->ident;
    for (sp_int i = 0; i < a->len; i++) {
      sp_int oi = a->order[i];
      sp_int idx = (sp_int)(a->hs[oi] & r->mask);
      while (r->occ[idx]) idx = (idx + 1) & r->mask;
      r->keys[idx] = a->keys[oi];
      r->vals[idx] = a->vals[oi];
      r->hs[idx] = a->hs[oi];
      r->occ[idx] = TRUE;
      r->order[i] = idx;
    }
    r->len = a->len;
  }
  SP_GC_ROOT(r);
  sp_bool same_ident = (r->ident == b->ident);
  for (sp_int i = 0; i < b->len; i++) {
    sp_int oi = b->order[i];
    sp_RbVal k = b->keys[oi];
    sp_RbVal v = b->vals[oi];
    if (r->ident || sp_poly_val_no_cb(k)) {
      if (SP_UNLIKELY(b->ident && !r->ident)) {
        sp_PolyPolyHash_set(r, k, v);
        continue;
      }
      sp_int hs = same_ident ? b->hs[oi] : sp_hash_slot(sp_pph_hash_key(r, k));
      sp_int idx = (sp_int)(hs & r->mask);
      sp_bool hit = FALSE;
      while (r->occ[idx]) {
        if (r->hs[idx] == hs) {
          if (SP_LIKELY(!r->ident)) {
            sp_RbVal rk = r->keys[idx];
            if (k.tag == SP_TAG_INT && rk.tag == SP_TAG_INT) {
              if (rk.v.i == k.v.i) { hit = TRUE; break; }
            } else if (k.tag == SP_TAG_SYM && rk.tag == SP_TAG_SYM) {
              if (rk.v.i == k.v.i) { hit = TRUE; break; }
            } else if (k.tag == SP_TAG_OBJ && rk.tag == SP_TAG_OBJ &&
                       k.cls_id == SP_BUILTIN_STRBUF && rk.cls_id == SP_BUILTIN_STRBUF &&
                       k.v.p && rk.v.p) {
              if (rk.v.p == k.v.p ||
                  sp_str_cmp_bytes(sp_String_cstr((sp_String *)rk.v.p),
                                   sp_String_cstr((sp_String *)k.v.p)) == 0) {
                hit = TRUE; break;
              }
            } else if (sp_rbval_eql_key(rk, k)) {
              hit = TRUE; break;
            }
          } else if (sp_poly_equal(r->keys[idx], k)) {
            hit = TRUE; break;
          }
        }
        idx = (idx + 1) & r->mask;
      }
      if (hit) {
        sp_gc_wb(r);
        r->vals[idx] = v;
      } else {
        if (SP_UNLIKELY(r->len * 2 >= r->cap)) {
          sp_PolyPolyHash_grow(r);
          idx = (sp_int)(hs & r->mask);
          while (r->occ[idx]) idx = (idx + 1) & r->mask;
        }
        sp_gc_wb(r);
        r->keys[idx] = k;
        r->vals[idx] = v;
        r->hs[idx] = hs;
        r->occ[idx] = TRUE;
        r->order[r->len++] = idx;
        r->mod_gen++;
      }
      continue;
    }
    /* Callback-capable key encountered at i: snapshot remaining keys of b
       before invoking custom #hash/#eql? that may mutate b. */
    sp_int rem = b->len - i;
    sp_PolyArray *ks = sp_PolyArray_new_cap(rem);
    SP_GC_ROOT(ks);
    while (SP_UNLIKELY(ks->cap < rem)) sp_PolyArray_grow_to(ks, rem);
    for (sp_int j = i; j < b->len; j++)
      ks->data[j - i] = b->keys[b->order[j]];
    ks->len = rem;
    sp_RbVal bv = sp_box_obj(b, SP_BUILTIN_POLY_POLY_HASH);
    sp_RbVal lv = sp_box_nil();
    SP_GC_ROOT_RBVAL(lv);
    for (sp_int j = 0; j < ks->len; j++) {
      if (!sp_poly_hash_find_live_by_raw_key(bv, i + j, ks->data[j], &lv)) continue;
      sp_PolyPolyHash_set(r, ks->data[j], lv);
    }
    break;
  }
  sp_gc_wb(r);
  return r;
}

void sp_PolyPolyHash_clear(sp_PolyPolyHash *h)
{
  if (SP_UNLIKELY(!h)) sp_nil_recv("clear");
  memset(h->occ, 0, (size_t)h->cap * sizeof(sp_bool));
  h->len = 0;
  h->mod_gen++;
}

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
  return sp_poly_copy(v, keep_frozen, keep_frozen != 0);
}

sp_RbVal sp_poly_copy(sp_RbVal v, int keep_frozen, int clone)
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
  /* a Proc's copy is a new Proc, unfrozen unless clone keeps it frozen, as
     the typed receiver's (sp_proc_dup) */
  if (v.tag == SP_TAG_OBJ && v.v.p && v.cls_id == SP_BUILTIN_PROC) {
    void *p = v.v.p; SP_GC_ROOT(p);
    v.v.p = sp_proc_dup((sp_Proc *)p, keep_frozen);
    /* (a boxed Proc's freeze marks its object, which clone keeps too) */
    if (keep_frozen && sp_gc_is_frozen(p)) sp_gc_freeze(v.v.p);
    return v;
  }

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
    if (sp_user_init_copy_hook) { SP_GC_ROOT(n); sp_RbVal r = v; r.v.p = n; sp_user_init_copy_hook(r, v, clone); }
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
  sp_PolyArray *ks = sp_poly_hash_snapshot_keys(src);
  SP_GC_ROOT(ks);
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  for (sp_int i = 0; i < ks->len; i++) {
    if (!sp_poly_hash_find_live_by_raw_key(src, i, ks->data[i], &v)) continue;
    sp_poly_set_poly(dst, ks->data[i], v);
  }
}

/* A Data's keyword key: a Symbol, a String, or an object whose to_str returns the name (rb_check_id) */
static const char *sp_kw_key_name_data(sp_RbVal k) {
  const char *n = sp_kw_key_name(k);
  return n ? n : sp_poly_check_str(k);
}

sp_RbVal sp_kw_splat_check(sp_RbVal h, const char *const *mem, int n, const unsigned char *lit, int is_data)
{
  SP_GC_ROOT_RBVAL(h);
  char buf[1024]; size_t len = 0; int cnt = 0;
  buf[0] = 0;
  sp_int nk = sp_poly_length(h);
  /* a Data key that is an object converts through its to_str once: the names it returned, one per key (nil for a
     Symbol or String key), serve the loops below, and the hash returned names the members by Symbol so the reads
     of sp_kw_member_val convert nothing */
  sp_PolyArray *conv = NULL;
  SP_GC_ROOT(conv);
  int nconv = 0;
  if (is_data) {
    conv = sp_PolyArray_new();
    for (sp_int j = 0; j < nk; j++) {
      sp_RbVal k, v;
      sp_poly_hash_pair(h, j, &k, &v);
      sp_RbVal nm = sp_box_nil();
      if (!sp_kw_key_name(k)) {
        const char *cn = sp_poly_check_str(k);
        if (!cn) sp_poly_to_name(k);
        nm = sp_box_str_new(cn);
        nconv++;
      }
      sp_PolyArray_push(conv, nm);
    }
    for (int i = 0; i < n; i++) {
      if (lit && lit[i]) continue;
      int f = 0;
      for (sp_int j = 0; j < nk && !f; j++) {
        sp_RbVal k, v;
        sp_poly_hash_pair(h, j, &k, &v);
        sp_RbVal nm = sp_PolyArray_get(conv, j);
        f = sp_kw_key_names(nm.tag == SP_TAG_NIL ? sp_kw_key_name(k) : sp_rbval_string_bytes(nm), mem[i]);
      }
      if (f) continue;
      if (len < sizeof buf) len += (size_t)snprintf(buf + len, sizeof buf - len, "%s:%s", cnt ? ", " : "", mem[i]);
      cnt++;
    }
    if (cnt) sp_raise_kw_error("missing", cnt, buf);
  }
  sp_PolyPolyHash *named = NULL;
  SP_GC_ROOT(named);
  if (nconv) named = sp_PolyPolyHash_new();
  for (sp_int j = 0; j < nk && !is_data && !named; j++) {
    sp_RbVal k, v;
    sp_poly_hash_pair(h, j, &k, &v);
    if (!sp_kw_key_name(k)) named = sp_PolyPolyHash_new();
  }
  for (sp_int j = 0; j < nk; j++) {
    sp_RbVal k, v;
    sp_poly_hash_pair(h, j, &k, &v);
    const char *kn;
    sp_RbVal nm_conv = is_data ? sp_PolyArray_get(conv, j) : sp_box_nil();
    if (is_data) kn = nm_conv.tag == SP_TAG_NIL ? sp_kw_key_name(k) : sp_rbval_string_bytes(nm_conv);
    else kn = sp_kw_key_name(k);
    int at = -1;
    sp_int idx = 0;
    for (int i = 0; kn && i < n && at < 0; i++) if (sp_kw_key_names(kn, mem[i])) at = i;
    if (!kn) at = sp_kw_key_pos(k, n, &idx);
    if (at >= 0) {
      if (named) sp_PolyPolyHash_set(named, sp_box_sym(sp_sym_intern(mem[at])), v);
      continue;
    }
    if (len < sizeof buf) len += (size_t)snprintf(buf + len, sizeof buf - len, "%s%s", cnt ? ", " : "",
                                                  is_data ? sp_poly_inspect(nm_conv.tag == SP_TAG_NIL ? k : nm_conv) : kn ? kn : sp_int_to_s(idx));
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
  return sp_raise_nomethod(sp_nomethod_msg("to_h", v));  /* "for true", "for an instance of String", as CRuby words it */
}

void sp_kwargs_verify_at(sp_RbVal h, const char *const *allowed, const char *const *required, const char *const *lit, const char *const *unk, int nbefore, int check_unknown)
{
  SP_GC_ROOT_RBVAL(h);
  int is_hash = (h.tag == SP_TAG_OBJ && h.v.p && sp_poly_is_hash_kind(h.cls_id));
  char list[256]; int n = 0, cnt = 0;
  list[0] = 0;
  for (const char *const *r = required; *r; r++) {
    int found = sp_kwargs_name_in(*r, lit);
    for (sp_int i = 0; i < (is_hash ? sp_poly_length(h) : 0) && !found; i++) {
      sp_RbVal key, val;
      sp_poly_hash_pair(h, i, &key, &val);
      if (key.tag == SP_TAG_SYM && !strcmp(sp_sym_to_s((sp_sym)key.v.i), *r)) found = 1;
    }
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
  for (sp_int i = 0; i < (is_hash ? sp_poly_length(h) : 0); i++) {
    sp_RbVal key, val;
    sp_poly_hash_pair(h, i, &key, &val);
    if (key.tag == SP_TAG_SYM) {
      const char *nm = sp_sym_to_s((sp_sym)key.v.i);
      if (sp_kwargs_name_in(nm, allowed) || (nb == nunk && sp_kwargs_name_in(nm, lit))) continue;
    }
    const char *iv = sp_poly_inspect(key);
    if (nb < nunk && key.tag == SP_TAG_SYM) {
      int later = 0;   /* a key written after the `**` too: named here, where the `**` holds it */
      for (int u = nb; u < nunk && !later; u++) later = !strcmp(iv, unk[u]);
      if (!later && sp_kwargs_name_in(sp_sym_to_s((sp_sym)key.v.i), lit)) continue;
    }
    int ahead = 0;   /* a literal key's ahead of the `**`, named already */
    for (int u = 0; u < nb && !ahead; u++) ahead = !strcmp(iv, unk[u]);
    if (ahead) continue;
    sp_kwargs_list_add(list, &n, &cnt, iv);
  }
  for (int u = nb; u < nunk; u++) {
    int in_hash = 0;
    for (sp_int i = 0; i < (is_hash ? sp_poly_length(h) : 0) && !in_hash; i++) {
      sp_RbVal key, val;
      sp_poly_hash_pair(h, i, &key, &val);
      in_hash = !strcmp(sp_poly_inspect(key), unk[u]);
    }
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

sp_PolyPolyHash *sp_PolyPolyHash_dup(sp_PolyPolyHash *h)
{
  if (!h) return NULL;
  SP_GC_ROOT(h);
  if (h->len == 0) {
    sp_PolyPolyHash *r = sp_PolyPolyHash_new();
    r->default_v = h->default_v;
    r->dproc = h->dproc;
    r->dproc_self = h->dproc_self;
    r->ident = h->ident;
    return r;
  }
  if (h->cap <= SP_HASH_INIT_CAP || h->len * 4 >= h->cap) {
    sp_PolyPolyHash *r = (sp_PolyPolyHash *)sp_gc_alloc(sizeof(sp_PolyPolyHash), sp_PolyPolyHash_fin, sp_PolyPolyHash_scan);
    sp_int cap = h->cap;
    sp_PolyPolyHash_alloc_buf(r, cap, 0);
    r->cap = cap;
    r->mask = h->mask;
    r->len = h->len;
    memcpy(r->keys, h->keys, (size_t)cap * (2 * sizeof(sp_RbVal) + sizeof(sp_int)));
    memcpy(r->order, h->order, (size_t)h->len * sizeof(sp_int));
    memcpy(r->occ, h->occ, (size_t)cap * sizeof(sp_bool));
    r->default_v = h->default_v;
    r->dproc = h->dproc;
    r->dproc_self = h->dproc_self;
    r->ident = h->ident;
    sp_gc_payload_resize(r, 0, (size_t)cap * SP_POLYPOLYHASH_SLOT);
    return r;
  }
  sp_PolyPolyHash *r = (sp_PolyPolyHash *)sp_gc_alloc(sizeof(sp_PolyPolyHash), sp_PolyPolyHash_fin, sp_PolyPolyHash_scan);
  sp_PolyPolyHash_init_cap(r, sp_hash_cap_for(h->len));
  r->default_v = h->default_v;
  r->dproc = h->dproc;
  r->dproc_self = h->dproc_self;
  r->ident = h->ident;
  for (sp_int i = 0; i < h->len; i++) {
    sp_int oi = h->order[i];
    sp_int idx = (sp_int)(h->hs[oi] & r->mask);
    while (r->occ[idx]) idx = (idx + 1) & r->mask;
    r->keys[idx] = h->keys[oi];
    r->vals[idx] = h->vals[oi];
    r->hs[idx] = h->hs[oi];
    r->occ[idx] = TRUE;
    r->order[i] = idx;
  }
  r->len = h->len;
  return r;
}

const char*sp_PolyPolyHash_inspect(sp_PolyPolyHash*h)
{return h?sp_inspect_container(sp_box_obj(h,SP_BUILTIN_POLY_POLY_HASH)):SPL("nil");}

sp_PolyPolyHash *sp_poly_hash_merge(sp_RbVal a, sp_RbVal b)
{
  /* Before the allocation, not after: the operands are read for the whole
     loop below and the new hash is the first thing that can collect them.
     Copying them into hs[] does not root them -- the collector walks the
     registered root slots, not the stack. */
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  sp_PolyPolyHash *r = NULL;
  SP_GC_ROOT(r);
  int start_h = 0;
  if (a.tag == SP_TAG_OBJ && a.v.p && a.cls_id == SP_BUILTIN_POLY_POLY_HASH) {
    r = sp_PolyPolyHash_dup((sp_PolyPolyHash *)a.v.p);
    start_h = 1;
  } else {
    sp_int a_len = (a.tag == SP_TAG_OBJ && a.v.p && sp_poly_is_hash_kind(a.cls_id)) ? sp_poly_length(a) : 0;
    sp_int b_len = (b.tag == SP_TAG_OBJ && b.v.p && sp_poly_is_hash_kind(b.cls_id)) ? sp_poly_length(b) : 0;
    sp_int est = a_len + b_len;
    r = est > 0 ? sp_PolyPolyHash_new_cap(est) : sp_PolyPolyHash_new();
    /* merge inherits the receiver's default; cross-layout receivers arrive boxed */
    if (a.tag == SP_TAG_OBJ && a.v.p) {
      switch (a.cls_id) {
        case SP_BUILTIN_STR_INT_HASH: { sp_StrIntHash *h = (sp_StrIntHash *)a.v.p; r->default_v = h->default_nil ? sp_box_nil() : sp_box_int(h->default_v); break; }
        case SP_BUILTIN_STR_STR_HASH: r->default_v = SP_SEBOX(((sp_StrStrHash *)a.v.p)->default_v); break;
        case SP_BUILTIN_INT_STR_HASH: r->default_v = SP_SEBOX(((sp_IntStrHash *)a.v.p)->default_v); break;
        case SP_BUILTIN_INT_INT_HASH: { sp_IntIntHash *h = (sp_IntIntHash *)a.v.p; r->default_v = h->default_nil ? sp_box_nil() : sp_box_int(h->default_v); break; }
        case SP_BUILTIN_STR_POLY_HASH: r->default_v = ((sp_StrPolyHash *)a.v.p)->default_v; break;
        case SP_BUILTIN_SYM_POLY_HASH: r->default_v = ((sp_SymPolyHash *)a.v.p)->default_v; r->ident = ((sp_SymPolyHash *)a.v.p)->ident; break;
        default: break;
      }
      int has_dproc = 0;
      switch (a.cls_id) {
        case SP_BUILTIN_STR_POLY_HASH: has_dproc = ((sp_StrPolyHash *)a.v.p)->dproc != NULL; break;
        case SP_BUILTIN_SYM_POLY_HASH: has_dproc = ((sp_SymPolyHash *)a.v.p)->dproc != NULL; break;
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
  }
  sp_RbVal hs[2]; hs[0] = a; hs[1] = b;
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  for (int h = start_h; h < 2; h++) {
    if (hs[h].tag != SP_TAG_OBJ || !hs[h].v.p || !sp_poly_is_hash_kind(hs[h].cls_id)) continue;
    sp_PolyArray *ks = sp_poly_hash_snapshot_keys(hs[h]);
    SP_GC_ROOT(ks);
    for (sp_int i = 0; i < ks->len; i++) {
      if (!sp_poly_hash_find_live_by_raw_key(hs[h], i, ks->data[i], &v)) continue;
      sp_PolyPolyHash_set(r, ks->data[i], v);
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
  sp_int vlen = (v.tag == SP_TAG_OBJ && v.v.p && sp_poly_is_hash_kind(v.cls_id)) ? sp_poly_length(v) : 0;
  sp_int cap_n = (n > 0 && vlen > 0) ? ((sp_int)n < vlen ? (sp_int)n : vlen) : 0;
  sp_PolyPolyHash *h = cap_n > 0 ? sp_PolyPolyHash_new_cap(cap_n) : sp_PolyPolyHash_new();
  SP_GC_ROOT(h);
  if (v.tag == SP_TAG_OBJ && v.v.p) {
    if (v.cls_id == SP_BUILTIN_POLY_POLY_HASH) h->ident = ((sp_PolyPolyHash *)v.v.p)->ident;
    else if (v.cls_id == SP_BUILTIN_SYM_POLY_HASH) h->ident = ((sp_SymPolyHash *)v.v.p)->ident;
  }
  if (v.tag == SP_TAG_OBJ && v.v.p && v.cls_id == SP_BUILTIN_POLY_POLY_HASH &&
      !((sp_PolyPolyHash *)v.v.p)->ident) {
    sp_PolyPolyHash *src = (sp_PolyPolyHash *)v.v.p;
    sp_RbVal rk = sp_box_nil(), val = sp_box_nil();
    SP_GC_ROOT_RBVAL(rk); SP_GC_ROOT_RBVAL(val);
    for (int i = 0; i < n; i++) {
      rk = keys[i];
      if (!sp_poly_val_no_cb(rk)) {
        sp_int si = sp_PolyPolyHash_find_slot(src, rk);
        if (si >= 0) {
          val = src->vals[si];
          sp_PolyPolyHash_set(h, rk, val);
        }
        continue;
      }
      if (rk.tag == SP_TAG_OBJ && rk.cls_id == SP_BUILTIN_STRBUF && rk.v.p &&
          !((sp_gc_hdr *)((char *)rk.v.p - sizeof(sp_gc_hdr)))->scan &&
          !sp_str_is_frozen_val(sp_String_cstr((sp_String *)rk.v.p)))
        rk = sp_box_str_new(sp_hash_key_from_str(sp_String_cstr((sp_String *)rk.v.p)));
      sp_int hs = sp_hash_slot(sp_rbval_hash_key(rk));
      sp_int si = sp_pph_find_slot_prehashed(src, rk, hs);
      if (si < 0) continue;
      val = src->vals[si];
      if (SP_UNLIKELY(h->len * 2 >= h->cap)) sp_PolyPolyHash_grow(h);
      sp_int idx = (sp_int)(hs & h->mask);
      sp_bool hit = FALSE;
      while (h->occ[idx]) {
        if (h->hs[idx] == hs) {
          sp_RbVal hk = h->keys[idx];
          if (rk.tag == SP_TAG_INT && hk.tag == SP_TAG_INT) {
            if (hk.v.i == rk.v.i) { hit = TRUE; break; }
          } else if (rk.tag == SP_TAG_SYM && hk.tag == SP_TAG_SYM) {
            if (hk.v.i == rk.v.i) { hit = TRUE; break; }
          } else if (rk.tag == SP_TAG_OBJ && hk.tag == SP_TAG_OBJ &&
                     rk.cls_id == SP_BUILTIN_STRBUF && hk.cls_id == SP_BUILTIN_STRBUF &&
                     rk.v.p && hk.v.p) {
            if (hk.v.p == rk.v.p ||
                sp_str_cmp_bytes(sp_String_cstr((sp_String *)hk.v.p),
                                 sp_String_cstr((sp_String *)rk.v.p)) == 0) {
              hit = TRUE; break;
            }
          } else if (sp_rbval_eql_key(hk, rk)) {
            hit = TRUE; break;
          }
        }
        idx = (idx + 1) & h->mask;
      }
      if (hit) {
        sp_gc_wb(h);
        h->vals[idx] = val;
      } else {
        sp_gc_wb(h);
        h->keys[idx] = rk;
        h->vals[idx] = val;
        h->hs[idx] = hs;
        h->occ[idx] = TRUE;
        h->order[h->len++] = idx;
        h->mod_gen++;
      }
    }
    return sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
  }
  sp_RbVal k = sp_box_nil(), val = sp_box_nil();
  SP_GC_ROOT_RBVAL(k); SP_GC_ROOT_RBVAL(val);
  for (int i = 0; i < n; i++) {
    k = keys[i];
    sp_bool found = FALSE;
    val = sp_poly_hash_probe(v, k, &found);
    if (found) sp_PolyPolyHash_set(h, k, val);
  }
  return sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
}

/* (the typed hash may be an old object: a default that holds a reference is stored behind the
   barrier, as each entry is by its _set; a result left empty stores the default alone. The
   barrier follows the conversion of a String default, which allocates) */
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
      if (with_default) { sp_String *d = sp_String_new_shared(sp_poly_to_s_or_nil(work->default_v)); sp_gc_wb((void *)h); h->default_v = d; }
      for (sp_int i = 0; i < work->len; i++) {
        sp_int j = work->order[i];
        sp_StrStrHash_set_e(h, sp_poly_to_s(work->keys[j]), sp_String_new_shared(sp_poly_to_s_or_nil(work->vals[j])));
      }
      return;
    }
    case SP_BUILTIN_INT_STR_HASH: {
      sp_IntStrHash *h = (sp_IntStrHash *)orig.v.p;
      sp_IntStrHash_clear(h);
      if (with_default) { sp_String *d = sp_String_new_shared(sp_poly_to_s_or_nil(work->default_v)); sp_gc_wb((void *)h); h->default_v = d; }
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
      if (with_default) {
        /* (the setter took the proc off the copy: a bridge is the original's own, left as it is) */
        if (!work->dproc) { h->dproc = NULL; h->dproc_self = NULL; }
        sp_gc_wb((void *)h); h->default_v = work->default_v;
      }
      for (sp_int i = 0; i < work->len; i++) {
        sp_int j = work->order[i];
        sp_StrPolyHash_set(h, sp_poly_to_s(work->keys[j]), work->vals[j]);
      }
      return;
    }
    case SP_BUILTIN_SYM_POLY_HASH: {
      sp_SymPolyHash *h = (sp_SymPolyHash *)orig.v.p;
      sp_SymPolyHash_clear(h);
      if (with_default) {
        /* (the setter took the proc off the copy: a bridge is the original's own, left as it is) */
        if (!work->dproc) { h->dproc = NULL; h->dproc_self = NULL; }
        sp_gc_wb((void *)h); h->default_v = work->default_v;
      }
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
#define SP_FMT_LINKAGE
#define SP_FMT_FN sp_str_format_polyarr
#include "sp_format_polyarr.inc"
#undef SP_FMT_FN
#undef SP_FMT_LINKAGE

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

/* ...and the character-offset readers the same way: a Symbol or a String
   read out of a container or a widened local named a group, where it was
   converted as an index and raised TypeError */
sp_oint sp_MatchData_begin_poly(sp_MatchData *m, sp_RbVal k) {
  SP_GC_ROOT(m); SP_GC_ROOT_RBVAL(k);
  if (k.tag == SP_TAG_SYM) return sp_MatchData_begin_name(m, sp_sym_to_s((sp_sym)k.v.i));
  if (sp_rbval_is_string(k)) {
    const char *nm = sp_rbval_string_bytes(k);
    return sp_MatchData_begin_name(m, nm ? nm : sp_str_empty);
  }
  return sp_MatchData_begin(m, sp_poly_arg_int_chk(k));
}

sp_oint sp_MatchData_end_poly(sp_MatchData *m, sp_RbVal k) {
  SP_GC_ROOT(m); SP_GC_ROOT_RBVAL(k);
  if (k.tag == SP_TAG_SYM) return sp_MatchData_end_name(m, sp_sym_to_s((sp_sym)k.v.i));
  if (sp_rbval_is_string(k)) {
    const char *nm = sp_rbval_string_bytes(k);
    return sp_MatchData_end_name(m, nm ? nm : sp_str_empty);
  }
  return sp_MatchData_end(m, sp_poly_arg_int_chk(k));
}

sp_IntArray *sp_MatchData_offset_poly(sp_MatchData *m, sp_RbVal k) {
  SP_GC_ROOT(m); SP_GC_ROOT_RBVAL(k);
  if (k.tag == SP_TAG_SYM) return sp_MatchData_offset_name(m, sp_sym_to_s((sp_sym)k.v.i));
  if (sp_rbval_is_string(k)) {
    const char *nm = sp_rbval_string_bytes(k);
    return sp_MatchData_offset_name(m, nm ? nm : sp_str_empty);
  }
  return sp_MatchData_offset(m, sp_poly_arg_int_chk(k));
}

sp_RbVal sp_MatchData_match_length_poly(sp_MatchData *m, sp_RbVal k) {
  SP_GC_ROOT(m); SP_GC_ROOT_RBVAL(k);
  if (k.tag == SP_TAG_SYM) return sp_MatchData_match_length_name(m, sp_sym_to_s((sp_sym)k.v.i));
  if (sp_rbval_is_string(k)) {
    const char *nm = sp_rbval_string_bytes(k);
    return sp_MatchData_match_length_name(m, nm ? nm : sp_str_empty);
  }
  return sp_MatchData_match_length(m, sp_poly_arg_int_chk(k));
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
    static const char *const consolem[] = { "noecho", "raw", "raw!", "cooked", "cooked!", "getch", "winsize", "winsize=",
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
/* The readers of Encoding::UndefinedConversionError and
   Encoding::InvalidByteSequenceError read from the Array that
   sp_enc_stage_info (lib/sp_cold.c) stages in the xkey slot: [source name,
   destination name, error character or bytes, the byte that cut a sequence
   short or nil, whether the String ended inside a sequence]. nil on an
   error the program made itself, as in CRuby. which: 0 source_encoding_name,
   1 destination_encoding_name, 2 source_encoding, 3 destination_encoding,
   4 error_char (UndefinedConversionError only), 5 error_bytes,
   6 readagain_bytes and 7 incomplete_input? (InvalidByteSequenceError only). */
sp_RbVal sp_exc_enc_acc(sp_Exception *e, int which) {SP_GC_ROOT(e);
  static const char *const names[] = { "source_encoding_name", "destination_encoding_name", "source_encoding",
                                       "destination_encoding", "error_char", "error_bytes", "readagain_bytes",
                                       "incomplete_input?" };
  if (which == 4) sp_exc_acc_gate(e, SP_BCLS_ENCODING_UNDEFINEDCONVERSIONERROR, "Encoding::UndefinedConversionError", names[which]);
  else if (which >= 5) sp_exc_acc_gate(e, SP_BCLS_ENCODING_INVALIDBYTESEQUENCEERROR, "Encoding::InvalidByteSequenceError", names[which]);
  else if (!(e && sp_exc_is_cls(e, SP_BCLS_ENCODING_INVALIDBYTESEQUENCEERROR, "Encoding::InvalidByteSequenceError")))
    sp_exc_acc_gate(e, SP_BCLS_ENCODING_UNDEFINEDCONVERSIONERROR, "Encoding::UndefinedConversionError", names[which]);
  if (!e->has_key || e->xkey.tag != SP_TAG_OBJ || !sp_poly_is_array_kind(e->xkey.cls_id)) return sp_box_nil();
  sp_PolyArray *a = sp_poly_to_poly_array(e->xkey);
  if (which >= 4) return a->data[which == 4 || which == 5 ? 2 : which - 3];
  sp_RbVal name = a->data[which & 1];
  if (which < 2) return name;
  const char *n = sp_rbval_string_bytes(name);
  return sp_box_encoding(!strcmp(n, "ASCII-8BIT") ? sp_encoding_binary()
                         : !strcmp(n, "US-ASCII") ? sp_encoding_us_ascii() : sp_encoding_utf8());
}
sp_RbVal sp_exc_enc_src_name_acc(sp_Exception *e) { return sp_exc_enc_acc(e, 0); }
sp_RbVal sp_exc_enc_dst_name_acc(sp_Exception *e) { return sp_exc_enc_acc(e, 1); }
sp_RbVal sp_exc_enc_src_acc(sp_Exception *e) { return sp_exc_enc_acc(e, 2); }
sp_RbVal sp_exc_enc_dst_acc(sp_Exception *e) { return sp_exc_enc_acc(e, 3); }
sp_RbVal sp_exc_enc_char_acc(sp_Exception *e) { return sp_exc_enc_acc(e, 4); }
sp_RbVal sp_exc_enc_bytes_acc(sp_Exception *e) { return sp_exc_enc_acc(e, 5); }
sp_RbVal sp_exc_enc_readagain_acc(sp_Exception *e) { return sp_exc_enc_acc(e, 6); }
sp_RbVal sp_exc_enc_incomplete_acc(sp_Exception *e) { return sp_exc_enc_acc(e, 7); }
sp_bool sp_poly_responds_builtin_ex(sp_RbVal v, const char *m, int has_console) {
  const char *cn;
  if (!m) return 0;
  if (sp_str_in_list(m, sp_gen_responds_object)) {
    /* a blank slate's object (class X < BasicObject) or bare BasicObject.new
       answers BasicObject's own names and its class's, not Object's (#12789) */
    if (v.tag == SP_TAG_OBJ &&
        ((v.cls_id == SP_BUILTIN_BASIC_OBJECT && (!sp_blank_slate_fn || sp_blank_slate_fn(v.cls_id, m))) ||
         (sp_blank_slate_fn && v.cls_id >= 0 && sp_blank_slate_fn(v.cls_id, m))))
      return sp_str_in_list(m, sp_gen_responds_basicobject);
    return 1;
  }
  /* a core class or module as a value: its own public methods of CRuby's
     (Kernel.puts, Math.sqrt), by its name; a class of the program answers
     by the arms its call site adds */
  if (v.tag == SP_TAG_CLASS) {
    const char *vn = sp_class_val_name(v);
    for (int i = 0; vn && sp_gen_responds_class_side[i]; i += 2)
      if (strcmp(sp_gen_responds_class_side[i], vn) == 0 && strcmp(sp_gen_responds_class_side[i + 1], m) == 0) return 1;
    /* ...and a core one Class's or Module's surface (new, name), but what
       its singleton undefines (Integer.new, Rational.allocate) */
    if (v.cls_id >= 0 && v.cls_id != SP_CLASS_BY_NAME) return 0;
    for (int i = 0; vn && sp_gen_responds_class_undef[i]; i += 2)
      if (strcmp(sp_gen_responds_class_undef[i], vn) == 0 && strcmp(sp_gen_responds_class_undef[i + 1], m) == 0) return 0;
    const char *kn = sp_poly_class_name(v);
    return sp_str_in_list(m, kn && strcmp(kn, "Module") == 0 ? sp_gen_responds_module_univ : sp_gen_responds_class_univ);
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
    return sp_str_in_list(m, sp_gen_responds_enumerable) || sp_str_in_list(m, sp_gen_responds_array);
  if (strcmp(cn, "Hash") == 0)
    return sp_str_in_list(m, sp_gen_responds_enumerable) || sp_str_in_list(m, sp_gen_responds_hash);
  if (strcmp(cn, "String") == 0) return sp_str_in_list(m, sp_gen_responds_string);
  if (strcmp(cn, "Integer") == 0)
    return sp_str_in_list(m, sp_gen_responds_numeric) || sp_str_in_list(m, sp_gen_responds_integer);
  if (strcmp(cn, "Float") == 0)
    return sp_str_in_list(m, sp_gen_responds_numeric) || sp_str_in_list(m, sp_gen_responds_float);
  if (strcmp(cn, "Range") == 0)
    return sp_str_in_list(m, sp_gen_responds_enumerable) || sp_str_in_list(m, sp_gen_responds_range);
  if (strcmp(cn, "Symbol") == 0) return sp_str_in_list(m, sp_gen_responds_symbol);
  if (strcmp(cn, "Proc") == 0) return sp_str_in_list(m, sp_gen_responds_proc);
  if (strcmp(cn, "Method") == 0) return sp_str_in_list(m, sp_gen_responds_method);
  if (strcmp(cn, "UnboundMethod") == 0) return sp_str_in_list(m, sp_gen_responds_unboundmethod);
  if (strcmp(cn, "Regexp") == 0) return sp_str_in_list(m, sp_gen_responds_regexp);
  if (strcmp(cn, "MatchData") == 0) return sp_str_in_list(m, sp_gen_responds_matchdata);
  /* Complex and Rational: generated from core_class_methods.inc minus Complex's
     CCU undefs and Rational#step (left out until boxed dispatch has it). */
  if (strcmp(cn, "Complex") == 0) return sp_str_in_list(m, sp_gen_responds_complex);
  if (strcmp(cn, "Rational") == 0) return sp_str_in_list(m, sp_gen_responds_rational);
  /* a boxed Time (a parameter with a nil default that a call passes a
     Time): Time's own public methods and Comparable's */
  if (strcmp(cn, "Time") == 0) return sp_str_in_list(m, sp_gen_responds_time);
  /* nil answers a small surface of its own; the literal receiver folded it at
     compile time, so only a nil that arrived through a slot came here and got
     a flat false (#3815). */
  if (strcmp(cn, "NilClass") == 0) return sp_str_in_list(m, sp_gen_responds_nilclass);
  if (strcmp(cn, "TrueClass") == 0 || strcmp(cn, "FalseClass") == 0)
    return sp_str_in_list(m, sp_gen_responds_trueclass);
  /* an Enumerator answers the Enumerable face (#3625) plus its own boxed surface */
  if (strcmp(cn, "Enumerator") == 0)
    return sp_str_in_list(m, sp_gen_responds_enumerable) || sp_str_in_list(m, sp_gen_responds_enumerator);
  /* a chain or a product is an Enumerator whose #class names its subclass.
     CRuby undefines next, peek, next_values, peek_values and feed there. */
  if (strcmp(cn, "Enumerator::Chain") == 0 || strcmp(cn, "Enumerator::Product") == 0)
    return sp_str_in_list(m, sp_gen_responds_enumerable) || sp_str_in_list(m, sp_gen_responds_enumerator_chain);
  /* an IO handle in a boxed slot -- a File, a socket, $stderr, a stat --
     by its kind */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_IO && v.v.p)
    return sp_io_responds_core((sp_File *)v.v.p, m, 0, has_console);
  /* a boxed Thread: the names its boxed dispatch answers */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_THREAD) {
    static const char *const threadm[] = { "[]", "[]=", "abort_on_exception", "abort_on_exception=", "alive?", "exit", "fetch", "join", "key?", "keys", "kill",
      "name", "name=", "priority", "priority=", "raise", "report_on_exception", "report_on_exception=", "run",
      "status", "stop?", "terminate", "thread_variable?", "thread_variable_get", "thread_variable_set", "value",
      "wakeup", NULL };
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
  /* a boxed Queue or SizedQueue: the names its boxed dispatch answers, and
     max for a SizedQueue */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_QUEUE && v.v.p) {
    static const char *const queuem[] = { "<<", "clear", "close", "closed?", "deq", "empty?", "enq",
      "length", "num_waiting", "pop", "push", "shift", "size", NULL };
    return sp_str_in_list(m, queuem) ||
           (strcmp(m, "max") == 0 && strcmp(sp_Queue_class_name((sp_queue *)v.v.p), "Thread::SizedQueue") == 0);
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
    if (sp_str_in_list(m, sp_gen_responds_exception)) return 1;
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
    if (strcmp(m, "matchee") == 0) return sp_exc_is_a(ve, "NoMatchingPatternKeyError");
    if (strcmp(m, "receiver") == 0)
      return sp_exc_is_a(ve, "NameError") || sp_exc_is_a(ve, "FrozenError") || sp_exc_is_a(ve, "KeyError");
    if (strcmp(m, "name") == 0) return sp_exc_is_a(ve, "NameError");
    if (strcmp(m, "args") == 0 || strcmp(m, "private_call?") == 0) return sp_exc_is_a(ve, "NoMethodError");
    if (strcmp(m, "errno") == 0) return sp_exc_is_a(ve, "SystemCallError");
    if (strcmp(m, "error_code") == 0) return sp_exc_is_a(ve, "Socket::ResolutionError");
    if (strcmp(m, "line") == 0 || strcmp(m, "column") == 0) return sp_exc_is_a(ve, "JSON::ParserError");
    if (strcmp(m, "error_char") == 0) return sp_exc_is_a(ve, "Encoding::UndefinedConversionError");
    if (strcmp(m, "error_bytes") == 0 || strcmp(m, "readagain_bytes") == 0 || strcmp(m, "incomplete_input?") == 0)
      return sp_exc_is_a(ve, "Encoding::InvalidByteSequenceError");
    if (strcmp(m, "source_encoding_name") == 0 || strcmp(m, "destination_encoding_name") == 0 ||
        strcmp(m, "source_encoding") == 0 || strcmp(m, "destination_encoding") == 0)
      return sp_exc_is_a(ve, "Encoding::UndefinedConversionError") || sp_exc_is_a(ve, "Encoding::InvalidByteSequenceError");
    if (strcmp(m, "status") == 0 || strcmp(m, "success?") == 0) return sp_exc_is_a(ve, "SystemExit");
    if (strcmp(m, "signo") == 0 || strcmp(m, "signm") == 0) return sp_exc_is_a(ve, "SignalException");
    if (strcmp(m, "tag") == 0 || strcmp(m, "value") == 0) return sp_exc_is_a(ve, "UncaughtThrowError");
    if (strcmp(m, "path") == 0) return sp_exc_is_a(ve, "LoadError") || sp_exc_is_a(ve, "SyntaxError");
    if (strcmp(m, "result") == 0) return sp_exc_is_a(ve, "StopIteration");
    if (strcmp(m, "reason") == 0 || strcmp(m, "exit_value") == 0) return sp_exc_is_a(ve, "LocalJumpError");
    return 0;
  }
  return 0;
}

/* ---- Cold boxed-value and raise helpers (moved from spinel_rt.h) ---- */

sp_int sp_poly_to_i_cold(sp_RbVal v) {
  if (v.tag == SP_TAG_BIGINT) return sp_i64_to_int(sp_bigint_to_int((sp_Bigint *)v.v.p));   /* a 32-bit sp_int refuses what does not fit (RangeError); 64-bit keeps its wrap */
  /* String#to_i as the typed receiver answers it: `_` between digits, and
     a RangeError past the word where strtoll saturated (#9941) */
  if (sp_rbval_is_string(v)) {
    const char *bytes = sp_rbval_string_bytes(v);
    return sp_str_to_i_cruby(bytes ? bytes : sp_str_empty);
  }
  if (v.tag == SP_TAG_BOOL) return v.v.b ? 1 : 0;
  /* a boxed Rational truncates toward zero, as Rational#to_i does */
  if (sp_poly_is_rational(v) && v.v.p) { sp_Rational _r = *(sp_Rational *)v.v.p; return _r.den ? _r.num / _r.den : 0; }
  /* A Bignum-numerator Rational truncates toward zero too, but the quotient
     may be wider than the slot. Through sp_brat_to_f and a cast it saturated
     silently, and a negative one landed on INTPTR_MIN -- the nil sentinel --
     so the value came back as nil. The quotient is exact in bigint; past the
     word it is the same loud RangeError a boxed Bignum's to_i gives, pending
     #2024. */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_BIG_RATIONAL && v.v.p) {
    sp_Bigint *q = sp_brat_trunc_b((sp_BigRational *)v.v.p);
    if (sp_bigint_fits_int(q)) return (sp_int)sp_bigint_to_int(q);
    sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
  }
  /* a Time read out of a container: its to_i is the epoch second (#3699) */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME && v.v.p) return (sp_int)((sp_Time *)v.v.p)->tv_sec;
  /* A USER object (builtin-backed ones carry a negative cls_id and are handled
     above) converts through CRuby's implicit conversion protocol: its class's
     compiled #to_int, or a TypeError. It reads as a plain 0 nowhere -- that
     was the silent wrong answer. Living in the COLD half is what makes this
     free: an object never reaches sp_poly_to_i's inlined arms anyway, so the
     per-iteration cost of an index narrowing is unchanged. Callers that fill
     an int slot SPECULATIVELY -- a curry filling the scalar slots its target
     might read, a reduce seeding an int accumulator -- must not raise for a
     value that was never meant to be a number, and use sp_poly_slot_i. */
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0) return sp_poly_arg_int_obj(v);
  return 0;
}

/* IO#winsize='s operand, known only at run time: each size converted as an
   Integer argument, nil as 0. Anything that is no Array is one argument too
   few (nil, none), which the setter's count raises. */
sp_IntArray *sp_poly_winsize_arg(sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  sp_IntArray *a = sp_IntArray_new();
  SP_GC_ROOT(a);
  if (v.tag == SP_TAG_NIL) return a;
  if (v.tag != SP_TAG_OBJ || !SP_IS_BUILTIN_ARRAY(v.cls_id)) { sp_IntArray_push(a, 0); return a; }
  sp_int n = sp_poly_arr_len_ex(v);
  /* a wrong count is sp_File_set_winsize's ArgumentError, before any size
     is converted */
  if (n != 2 && n != 4) {
    char msg[96];
    snprintf(msg, sizeof msg, "wrong number of arguments (given %lld, expected 2 or 4)", (long long)n);
    sp_raise_cls("ArgumentError", msg);
  }
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal e = sp_poly_arr_get(v, i);
    sp_IntArray_push(a, e.tag == SP_TAG_NIL ? 0 : sp_poly_arg_int_chk(e));
  }
  return a;
}

sp_int sp_poly_arg_int_obj(sp_RbVal v) {
  if (v.v.p && sp_obj_to_int_fn) {
    int ok = 0;
    SP_GC_ROOT_RBVAL(v);   /* across the user #to_int, as sp_poly_check_str_obj roots it */
    sp_int r = sp_obj_to_int_fn((int)v.cls_id, v.v.p, &ok);
    if (ok) return r;
  }
  sp_raise_cls("TypeError",
               sp_sprintf("no implicit conversion of %s into Integer",
                          sp_obj_cls_name_fn ? sp_obj_cls_name_fn((int)v.cls_id) : "Object"));
  return 0;
}

sp_String *sp_poly_arg_str_obj(sp_RbVal v) {
  if (v.v.p && sp_obj_to_str_fn) {
    SP_GC_ROOT_RBVAL(v);   /* across the user #to_str, as sp_poly_check_str_obj roots it */
    int found;
    sp_RbVal r = sp_obj_to_str_fn((int)v.cls_id, v.v.p, &found);
    if (r.tag != SP_TAG_NIL) return (sp_String *)r.v.p;
    /* A comparison may decline conversion with nil. A strict argument
       names the bad answer, distinguishing it from an absent method. */
    if (found) (void)sp_obj_to_str_answer(r, sp_poly_class_name(v));
  }
  sp_raise_cls("TypeError",
               sp_sprintf("no implicit conversion of %s into String",
                          sp_obj_cls_name_fn ? sp_obj_cls_name_fn((int)v.cls_id) : "Object"));
  return NULL;
}

const char *sp_str_cmp_conv(sp_RbVal r, sp_RbVal obj) {
  /* a shared String's handle is a String too (sp_obj_conv_str_of) */
  const char *bytes = sp_strface_b_box(r);
  if (bytes) return bytes;
  if (r.tag == SP_TAG_NIL) return NULL;
  sp_raise_cls("TypeError",
               sp_sprintf("can't convert %s to String (%s#to_str gives %s)",
                          sp_poly_class_name(obj), sp_poly_class_name(obj),
                          sp_poly_class_name(r)));
  return NULL;
}

const char *sp_poly_arg_str_chk_slow(sp_RbVal v) {
  if (sp_rbval_is_string(v)) return sp_rbval_string_bytes(v);
  if (v.tag == SP_TAG_NIL)
    sp_raise_cls("TypeError", "no implicit conversion of nil into String");
  if (v.tag == SP_TAG_BOOL)
    sp_raise_cls("TypeError", v.v.b ? "no implicit conversion of true into String"
                                    : "no implicit conversion of false into String");
  /* the run-time half of the static contract: a wrongly-classed scalar in a
     strict String slot raises the class-naming TypeError, exactly as the
     emitter does for a value whose class is known at compile time */
  if (v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT)
    sp_raise_cls("TypeError", "no implicit conversion of Integer into String");
  if (v.tag == SP_TAG_FLT)
    sp_raise_cls("TypeError", "no implicit conversion of Float into String");
  if (v.tag == SP_TAG_SYM)
    sp_raise_cls("TypeError", "no implicit conversion of Symbol into String");
  /* A class with a singleton to_str converts through it; the rest of the builtin objects have none. */
  if (v.tag == SP_TAG_CLASS && v.cls_id != SP_CLASS_BY_NAME && sp_class_user_to_str_fn) {
    int found;
    SP_GC_ROOT_RBVAL(v);
    sp_RbVal r = sp_class_user_to_str_fn((sp_Class){v.v.i, NULL}, &found);
    if (found) {
      const char *bytes = sp_strface_b_box(r);
      if (bytes) return bytes;
      (void)sp_obj_to_str_answer(r, sp_poly_class_name(v));
    }
  }
  if ((v.tag == SP_TAG_OBJ && v.cls_id < 0) || v.tag == SP_TAG_CLASS)
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into String",
                                         sp_poly_class_name(v)));
  return sp_poly_arg_str_slow(v);
}

sp_int sp_poly_arg_int_chk_slow(sp_RbVal v) {
  if (v.tag == SP_TAG_FLT) return sp_float_arg_i(v.v.f);
  if (v.tag == SP_TAG_NIL)
    sp_raise_cls("TypeError", "no implicit conversion from nil to integer");
  if (v.tag == SP_TAG_BOOL)
    sp_raise_cls("TypeError", v.v.b ? "no implicit conversion of true into Integer"
                                    : "no implicit conversion of false into Integer");
  /* a Float converts (CRuby's to_int truncation); String and Symbol do not */
  if (v.tag == SP_TAG_SYM)
    sp_raise_cls("TypeError", "no implicit conversion of Symbol into Integer");
  /* boxed builtins: Rational, BigRational, and Complex own #to_int in CRuby
     and keep converting below; a shared-string handle is a String; every
     other builtin kind (Array, Hash, Time, Regexp, ...) has no #to_int */
  if (v.tag == SP_TAG_OBJ && v.cls_id < 0 &&
      !sp_poly_is_rational(v) && !sp_poly_is_brat(v) &&
      v.cls_id != SP_BUILTIN_COMPLEX) {
    if (sp_rbval_is_string(v))
      sp_raise_cls("TypeError", "no implicit conversion of String into Integer");
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Integer",
                                         sp_poly_class_name(v)));
  }
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0) return sp_poly_arg_int_obj(v);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX && v.v.p) {
    sp_Complex c = *(sp_Complex *)v.v.p;
    /* a real part past the slot, once truncated: CRuby's to_int answers a
       Bignum, which then does not fit, as below */
    sp_float t = trunc(sp_complex_re_f(c));
    if (sp_complex_im_f(c) == 0.0 && !sp_complex_im_is_f(c) && isfinite(sp_complex_re_f(c)) &&
        (t >= -(sp_float)INTPTR_MIN || t < (sp_float)INTPTR_MIN))
      sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
    return sp_complex_to_int(c);
  }
  /* a Bignum the slot cannot hold is CRuby's RangeError, not its low word:
     `a.delete_at(2**70)` deleted a[0] */
  if (v.tag == SP_TAG_BIGINT && v.v.p) {
    if (sp_bigint_fits_int((sp_Bigint *)v.v.p)) return (sp_int)sp_bigint_to_int((sp_Bigint *)v.v.p);
    sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
  }
  return sp_poly_to_i(v);
}

sp_bool sp_io_line_args(sp_PolyArray *a, const char **sep, sp_int *lim, const char *who) {
  sp_int n = a ? a->len : 0;
  *sep = SPL("\n"); *lim = 0;
  if (n > 2)
    sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %lld, expected 0..2)", (long long)n));
  sp_RbVal lv = sp_box_nil();
  if (n == 1) {
    sp_RbVal v = a->data[0];
    if (v.tag == SP_TAG_NIL) *sep = NULL;
    else if (sp_rbval_is_string(v)) *sep = sp_poly_arg_str_chk(v);
    else { const char *s = sp_poly_check_str(v); if (s) *sep = s; else lv = v; }
  }
  else if (n == 2) {
    *sep = a->data[0].tag == SP_TAG_NIL ? NULL : sp_poly_arg_str_chk(a->data[0]);
    lv = a->data[1];
  }
  /* a String argument is never the NULL that means nil */
  if (n > 0 && !*sep && a->data[0].tag != SP_TAG_NIL) *sep = sp_str_empty;
  if (lv.tag != SP_TAG_NIL) {
    *lim = sp_poly_arg_int_chk(lv);
    /* CRuby names each_line for IO#each too */
    if (*lim == 0) {
      if (!who) return 1;
      sp_raise_cls("ArgumentError", sp_sprintf("invalid limit: 0 for %s", who));
    }
    /* a negative limit is none */
    if (*lim < 0) *lim = 0;
  }
  return 0;
}

SP_COLD void sp_case_opts_unmapped(sp_RbVal recv, int turkic, const char *opt) {
  const char *s = NULL; size_t n = 0;
  if (sp_rbval_is_string(recv)) { s = sp_rbval_string_bytes(recv); n = s ? sp_str_byte_len(s) : 0; }
  else if (recv.tag == SP_TAG_SYM) { s = sp_sym_name_fn ? sp_sym_name_fn((sp_sym)recv.v.i) : NULL; n = s ? strlen(s) : 0; }

  for (size_t i = 0; i < n; i++) {
    unsigned char ch = (unsigned char)s[i];
    if (ch >= 0x80 || (turkic && (ch == 'i' || ch == 'I'))) {
      char msg[160];
      snprintf(msg, sizeof msg, "case mapping option :%s is supported only on ASCII text%s", opt,
               turkic ? " without i or I" : "");
      sp_raise_cls("NotImplementedError", msg);
      return;
    }
  }
}

SP_COLD void sp_case_opts_check(sp_int argc, const sp_RbVal *o, int down, sp_RbVal recv) {
  /* A typed String that may be nil, and is: nil has none of these methods,
     so CRuby raises NoMethodError whatever the options are. The arguments
     have run, and the call this check guards raises it. */
  if (recv.tag == SP_TAG_NIL) return;
  if (argc <= 0) return;
  if (argc > 2) { sp_raise_cls("ArgumentError", "too many options"); return; }
  const char *a = sp_case_opt_name(o[0]);
  if (a && strcmp(a, "ascii") == 0) {
    if (argc == 2) { sp_raise_cls("ArgumentError", "too many options"); return; }
    sp_case_opts_unmapped(recv, 0, a);
    return;
  }
  if (a && (strcmp(a, "turkic") == 0 || strcmp(a, "lithuanian") == 0)) {
    if (argc == 2) {
      const char *b = sp_case_opt_name(o[1]);
      if (!b || strcmp(b, a[0] == 't' ? "lithuanian" : "turkic") != 0) {
        sp_raise_cls("ArgumentError", "invalid second option");
        return;
      }
    }
    /* :lithuanian alone maps as full Unicode in CRuby too (ruby/spec:
       "currently works the same as full Unicode case mapping") */
    if (argc == 2 || a[0] == 't') sp_case_opts_unmapped(recv, 1, "turkic");
    return;
  }
  if (argc > 1) { sp_raise_cls("ArgumentError", "too many options"); return; }
  if (a && strcmp(a, "fold") == 0) {
    if (!down) { sp_raise_cls("ArgumentError", "option :fold only allowed for downcasing"); return; }
    sp_case_opts_unmapped(recv, 0, a);
    return;
  }
  sp_raise_cls("ArgumentError", "invalid option");
}

SP_COLD const char *sp_nomethod_msg_args(const char *m, sp_RbVal v, sp_int n, sp_RbVal *args) {
  /* The receiver is staged and the arguments are rooted before the list is
     allocated: one that is a temporary (`mk(x).zork`, `5.zork("a" + s)`) is
     held by nothing else, and the allocation can collect. */
  sp_exc_stage_recv(v);
  SP_GC_SAVE();
  for (sp_int i = 0; i < n; i++) _sp_gc_root_push((void **)((uintptr_t)&args[i] | (uintptr_t)1));
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (sp_int i = 0; i < n; i++) sp_PolyArray_push(a, args[i]);
  sp_exc_stage_key(sp_box_poly_array(a));
  return sp_nomethod_msg(m, v);
}

SP_COLD const char *sp_stage_args_msg(const char *msg, sp_int n, sp_RbVal *args) {
  SP_GC_SAVE();   /* the arguments are rooted before the list is allocated, as above */
  for (sp_int i = 0; i < n; i++) _sp_gc_root_push((void **)((uintptr_t)&args[i] | (uintptr_t)1));
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (sp_int i = 0; i < n; i++) sp_PolyArray_push(a, args[i]);
  sp_exc_stage_key(sp_box_poly_array(a));
  return msg;
}

/* Two arithmetic sequences, boxed: they are ==, and eql?, by their begin,
   end, step and exclude_end? (sp_aseq_eq), and hash by them. */
static int sp_aseq_boxed_p(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p && ((sp_Enumerator *)v.v.p)->is_aseq;
}

int sp_aseq_boxed_part(sp_RbVal v, int which, sp_RbVal arg, sp_RbVal *out) {
  if (!sp_aseq_boxed_p(v)) return 0;
  sp_Enumerator *e = (sp_Enumerator *)v.v.p;
  if (which < 0) return 1;
  *out = which == 0 ? sp_aseq_begin(e) : which == 1 ? sp_aseq_end(e)
       : which == 2 ? sp_box_bool(sp_aseq_exclude_end(e)) : sp_box_poly_array(sp_aseq_last_n(e, arg));
  return 1;
}

sp_bool sp_poly_eq_slow(sp_RbVal a, sp_RbVal b) {
  if (sp_aseq_boxed_p(a) && sp_aseq_boxed_p(b)) return sp_aseq_eq((sp_Enumerator *)a.v.p, (sp_Enumerator *)b.v.p);
  /* An Integer against a value that can never equal one -- `case op when 1`
     over a list that also holds Arrays -- answers before the walk, which
     would only reach the same false at its tag test. */
  if ((a.tag == SP_TAG_INT && sp_poly_never_eq_int(b)) || (b.tag == SP_TAG_INT && sp_poly_never_eq_int(a))) return FALSE;
  /* a user class's own == answers before any builtin reading, the way its
     other operators now do; the field-wise hook below stays the default for
     a class that does not define one (#3501) */
  { sp_RbVal _u; if (sp_poly_user_cmp("==", a, b, &_u)) return sp_poly_truthy(_u); }
  /* a number hands a program object back to it, so `3 == obj` answers
     `obj == 3` as a boolean; an object without its own == is not equal */
  { sp_RbVal _u; if (sp_poly_tower_p(a) && sp_poly_is_user_obj(b) && sp_poly_user_cmp("==", b, a, &_u)) return sp_poly_truthy(_u); }
  if (a.tag == SP_TAG_OBJ && b.tag == SP_TAG_OBJ && a.v.p && b.v.p) {
    if (a.cls_id == SP_BUILTIN_RANGE && b.cls_id == SP_BUILTIN_FLOAT_RANGE)
      return sp_range_frange_eq(*(sp_Range *)a.v.p, *(sp_FloatRange *)b.v.p);
    if (a.cls_id == SP_BUILTIN_FLOAT_RANGE && b.cls_id == SP_BUILTIN_RANGE)
      return sp_range_frange_eq(*(sp_Range *)b.v.p, *(sp_FloatRange *)a.v.p);
  }
  /* Ruby 3.2's Process::Status#== compares the status word (to_i) with the
     other side, and Integer#== hands a non-number back to it, so `$? == 0`
     and `0 == $?` both read the word; two statuses compare their words */
  { int _pa = a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_PROCESS_STATUS && a.v.p;
    int _pb = b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_PROCESS_STATUS && b.v.p;
    if (_pa || _pb) {
      sp_RbVal _x = _pa ? sp_box_int(((sp_ProcessStatus *)a.v.p)->status) : a;
      sp_RbVal _y = _pb ? sp_box_int(((sp_ProcessStatus *)b.v.p)->status) : b;
      return sp_poly_eq(_x, _y);
    } }
  { sp_RbVal _u; if (a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id) && sp_poly_is_user_obj(b) && sp_obj_to_ary_fn &&
                     sp_obj_to_ary_fn((sp_RbVal){ .tag = SP_TAG_OBJ, .cls_id = b.cls_id }).tag == SP_TAG_BOOL &&
                     sp_poly_user_cmp("==", b, a, &_u)) return sp_poly_truthy(_u); }
  /* Hash#== with an operand that is no Hash checks for a public #to_hash
     on the operand (row 10), and then returns `operand == hash` (rb_hash_equal) */
  { sp_RbVal _u; if (sp_poly_is_hash_kind(a.cls_id) && a.tag == SP_TAG_OBJ && sp_poly_is_user_obj(b) && b.v.p && sp_obj_conv_fn &&
                     sp_obj_conv_fn((int)b.cls_id, b.v.p, 10, NULL) && sp_poly_user_cmp("==", b, a, &_u))
      return sp_poly_truthy(_u); }
  /* String#== with an operand that is no String asks whether the operand
     has #to_str, and then answers `operand == string`; to_str is not called
     (ActiveModel::Name#==) */
  { sp_RbVal _u; int _f = 0;
    if (sp_rbval_is_string(a) && sp_poly_is_user_obj(b) && b.v.p && sp_obj_to_str_fn &&
        sp_obj_to_str_fn((int)b.cls_id, NULL, &_f).tag == SP_TAG_BOOL &&
        sp_poly_user_cmp("==", b, a, &_u)) return sp_poly_truthy(_u); }
  /* shared-mutable string handle (#3227): == is content equality, against
     either another handle or a plain string */
  { const char *_sa = (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_STRBUF) ? sp_String_cstr((sp_String *)a.v.p) : NULL;
    const char *_sb = (b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_STRBUF) ? sp_String_cstr((sp_String *)b.v.p) : NULL;
    if (_sa || _sb) {
      if (!_sa || !_sb) return FALSE;
      return sp_str_eq(_sa, _sb);
    } }
  /* A Complex against another number compares as two Complexes: an
     Integer, a Float or a Rational is its real part with no imaginary part.
     Complex#== already read a boxed number so (#9064 family), but the
     other order fell to the Rational and tag tests below, and
     `x == Complex(1, 0)` with a boxed 1 answered false. */
  { int _ca = a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_COMPLEX && a.v.p;
    int _cb = b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_COMPLEX && b.v.p;
    if (_ca && _cb) return sp_complex_eq(*(sp_Complex *)a.v.p, *(sp_Complex *)b.v.p);
    if ((_ca || _cb) && sp_poly_tower_p(a) && sp_poly_tower_p(b)) {
      /* (the real side against the real part, by the real == below: an
         Integer past 2**53 is not the double next to it) */
      sp_Complex _z = *(sp_Complex *)(_ca ? a : b).v.p;
      if (sp_complex_im_f(_z) != 0) return FALSE;
      /* (a real part past 2**63 is a new Bignum, rooted while the
         compare runs) */
      sp_RbVal _re = sp_complex_re_box(_z); SP_GC_ROOT_RBVAL(_re);
      return sp_poly_eq(_ca ? b : a, _re);
    } }
  if (sp_poly_is_brat(a) || sp_poly_is_brat(b)) { if (a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT) return sp_poly_to_f(a) == sp_poly_to_f(b); int _oka = sp_poly_is_brat(a) || sp_poly_is_rational(a) || a.tag == SP_TAG_INT || a.tag == SP_TAG_BIGINT; int _okb = sp_poly_is_brat(b) || sp_poly_is_rational(b) || b.tag == SP_TAG_INT || b.tag == SP_TAG_BIGINT; return (_oka && _okb) ? (sp_brat_cmp_poly(a, b) == 0) : FALSE; } /* A boxed Rational against a number: sp_poly_numeric_p covers only int/float/bigint, so without this a Rational operand fell through to the tag-equality test below and `Rational(1,1) == 1` answered false (#3382). The BigRational clause above already covers the mixed big cases. */ if (sp_poly_is_rational(a) || sp_poly_is_rational(b)) { int _qa = sp_poly_is_rational(a) || sp_poly_numeric_p(a); int _qb = sp_poly_is_rational(b) || sp_poly_numeric_p(b); if (!(_qa && _qb)) return FALSE; if (sp_poly_is_rational(a) && sp_poly_is_rational(b) && a.v.p && b.v.p) return sp_rational_eq(*(sp_Rational *)a.v.p, *(sp_Rational *)b.v.p); /* a Rational and an Integer compare exactly: equal only when the Rational is whole and its numerator is the Integer. Two Floats lost the low bits, so (2**53)r was == 2**53 + 1 (CRuby false). */ if (sp_poly_is_rational(a) && a.v.p && b.tag == SP_TAG_INT) return ((sp_Rational *)a.v.p)->den == 1 && ((sp_Rational *)a.v.p)->num == b.v.i; if (sp_poly_is_rational(b) && b.v.p && a.tag == SP_TAG_INT) return ((sp_Rational *)b.v.p)->den == 1 && ((sp_Rational *)b.v.p)->num == a.v.i; /* ... and a Bignum exactly too, through the big Rational compare: (2**63 - 1)r is not 2**63 */ if ((sp_poly_is_rational(a) && b.tag == SP_TAG_BIGINT) || (sp_poly_is_rational(b) && a.tag == SP_TAG_BIGINT)) { SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b); return sp_brat_cmp_poly(a, b) == 0; } return sp_poly_to_f(a) == sp_poly_to_f(b); } if (a.tag == SP_TAG_BIGINT || b.tag == SP_TAG_BIGINT) { /* against a Float, exactly (sp_bigint_eq_f): sp_poly_as_bigint below would
   truncate the Float into a bignum */ if (a.tag == SP_TAG_BIGINT && b.tag == SP_TAG_FLT) return sp_bigint_eq_f((sp_Bigint *)a.v.p, b.v.f); if (b.tag == SP_TAG_BIGINT && a.tag == SP_TAG_FLT) return sp_bigint_eq_f((sp_Bigint *)b.v.p, a.v.f); sp_Bigint *ba = sp_poly_as_bigint(a), *bb = sp_poly_as_bigint(b); if (ba && bb) return sp_bigint_cmp(ba, bb) == 0; if (sp_poly_numeric_p(a) && sp_poly_numeric_p(b)) return sp_poly_to_f(a) == sp_poly_to_f(b); return FALSE; } /* Two integers compare AS INTEGERS. The numeric fallback below converts both to double, which above 2^53 is lossy: -3145750702635002333 and -3145750702635002395 land on the same double and compared equal, so a poly-slotted Integer `==` answered true for two different numbers. The fallback is for the MIXED int/float case and keeps it. */ if (a.tag == SP_TAG_INT && b.tag == SP_TAG_INT) return a.v.i == b.v.i; if (a.tag == SP_TAG_INT && b.tag == SP_TAG_FLT) return sp_int_flt_cmp(a.v.i, b.v.f) == 0; if (a.tag == SP_TAG_FLT && b.tag == SP_TAG_INT) return sp_int_flt_cmp(b.v.i, a.v.f) == 0; if (sp_poly_numeric_p(a) && sp_poly_numeric_p(b)) return sp_poly_to_f(a) == sp_poly_to_f(b); if (a.tag != b.tag) return FALSE; switch (a.tag) { case SP_TAG_INT: return a.v.i == b.v.i; case SP_TAG_FLT: return a.v.f == b.v.f; case SP_TAG_BOOL: return a.v.b == b.v.b; case SP_TAG_NIL: return TRUE; case SP_TAG_SYM: return a.v.i == b.v.i; case SP_TAG_ENCODING: return (a.v.s == NULL || b.v.s == NULL) ? (a.v.s == b.v.s) : (strcmp(a.v.s, b.v.s) == 0); case SP_TAG_OBJ: /* Arrays compare by VALUE across storage kinds: [1,2] boxed as an IntArray equals the same numbers rebuilt as a PolyArray (a splat-rest, a mapped run). Ruby has one Array; the kinds are a storage optimization and must not leak into ==. */ if (sp_poly_is_array_kind(a.cls_id) && sp_poly_is_array_kind(b.cls_id)) { if (a.cls_id == b.cls_id && a.v.p == b.v.p) return TRUE; return sp_poly_eq_deep(a, b); } if (sp_poly_is_hash_kind(a.cls_id) && sp_poly_is_hash_kind(b.cls_id) && a.cls_id != b.cls_id) return sp_poly_eq_deep(a, b); if (a.cls_id != b.cls_id) return FALSE; if (a.v.p == b.v.p) return TRUE; switch (a.cls_id) { case SP_BUILTIN_INT_ARRAY: return sp_IntArray_eq((sp_IntArray*)a.v.p,(sp_IntArray*)b.v.p); case SP_BUILTIN_STR_ARRAY: return sp_StrArray_eq((sp_StrArray*)a.v.p,(sp_StrArray*)b.v.p); case SP_BUILTIN_FLT_ARRAY: return sp_FloatArray_eq((sp_FloatArray*)a.v.p,(sp_FloatArray*)b.v.p); case SP_BUILTIN_POLY_ARRAY: return sp_PolyArray_eq((sp_PolyArray*)a.v.p,(sp_PolyArray*)b.v.p); case SP_BUILTIN_TIME: { sp_Time *ta = (sp_Time*)a.v.p, *tb = (sp_Time*)b.v.p; /* two Times read out of containers compare by instant, not by box (#3699) */ return (ta && tb) ? (ta->tv_sec == tb->tv_sec && ta->tv_nsec == tb->tv_nsec) : (ta == tb); } case SP_BUILTIN_RATIONAL: { sp_Rational *ra = (sp_Rational*)a.v.p, *rb = (sp_Rational*)b.v.p; return (ra && rb) ? sp_rational_eq(*ra, *rb) : (ra == rb); } case SP_BUILTIN_TMS: { sp_Tms *ta = (sp_Tms*)a.v.p, *tb = (sp_Tms*)b.v.p; /* Process::Tms is a Struct: field-wise, like its other by-value siblings here */ return (ta && tb) ? (ta->utime == tb->utime && ta->stime == tb->stime && ta->cutime == tb->cutime && ta->cstime == tb->cstime) : (ta == tb); } /* the structural heap handles (Object's identity arm routes a poly operand here: emit_native_object_protocol) */ case SP_BUILTIN_RANDOM: return sp_Random_eq((sp_Random *)a.v.p, (sp_Random *)b.v.p); /* two boxed Methods are one when sp_bm_same says so (the typed ==, eql? and a Hash key agree): a boxed pair read as unequal by identity above */ case SP_BUILTIN_METHOD: return sp_bm_same((sp_BoundMethod *)a.v.p, (sp_BoundMethod *)b.v.p); /* a Proc and its dup or clone share one lineage root (Proc#==, as the typed == reads it) */ case SP_BUILTIN_PROC: return sp_proc_root((sp_Proc *)a.v.p) == sp_proc_root((sp_Proc *)b.v.p); /* a Regexp by its source and options, a MatchData by its match, as their typed == read them */ case SP_BUILTIN_REGEX: return sp_re_eq(a.v.p, b.v.p); case SP_BUILTIN_MATCHDATA: return sp_MatchData_eq((sp_MatchData *)a.v.p, (sp_MatchData *)b.v.p); case SP_BUILTIN_TIME_RANGE: return sp_trange_eq((sp_TimeRange *)a.v.p, (sp_TimeRange *)b.v.p); case SP_BUILTIN_OBJ_RANGE: return sp_orange_eq((sp_ObjRange *)a.v.p, (sp_ObjRange *)b.v.p); case SP_BUILTIN_OPENSTRUCT: return sp_OpenStruct_eq((sp_OpenStruct*)a.v.p, (sp_OpenStruct*)b.v.p); case SP_BUILTIN_EXCEPTION: return sp_exc_eq((sp_Exception*)a.v.p, (sp_Exception*)b.v.p); case SP_BUILTIN_IO: return sp_io_eq((sp_File*)a.v.p, (sp_File*)b.v.p); case SP_BUILTIN_COMPLEX: { sp_Complex *ca = (sp_Complex*)a.v.p, *cb = (sp_Complex*)b.v.p; return (ca && cb) ? (sp_complex_re_f(*ca) == sp_complex_re_f(*cb) && sp_complex_im_f(*ca) == sp_complex_im_f(*cb)) : (ca == cb); } case SP_BUILTIN_BIG_RATIONAL: { sp_BigRational *ra = (sp_BigRational*)a.v.p, *rb = (sp_BigRational*)b.v.p; return (ra && rb) ? (sp_bigint_cmp(ra->num, rb->num) == 0 && sp_bigint_cmp(ra->den, rb->den) == 0) : (ra == rb); } /* boxed hashes of the same variant compare by value like every other
     container -- the arm was simply missing, so [h] == [h-literal] was
     pointer identity and always false. */ case SP_BUILTIN_STR_INT_HASH: return sp_StrIntHash_eq((sp_StrIntHash*)a.v.p,(sp_StrIntHash*)b.v.p); case SP_BUILTIN_STR_STR_HASH: return sp_StrStrHash_eq((sp_StrStrHash*)a.v.p,(sp_StrStrHash*)b.v.p); case SP_BUILTIN_INT_STR_HASH: return sp_IntStrHash_eq((sp_IntStrHash*)a.v.p,(sp_IntStrHash*)b.v.p); case SP_BUILTIN_INT_INT_HASH: return sp_IntIntHash_eq((sp_IntIntHash*)a.v.p,(sp_IntIntHash*)b.v.p); case SP_BUILTIN_STR_POLY_HASH: case SP_BUILTIN_SYM_POLY_HASH: case SP_BUILTIN_POLY_POLY_HASH: return sp_poly_eq_deep(a, b); case SP_BUILTIN_RANGE: return sp_range_eq(*(sp_Range*)a.v.p,*(sp_Range*)b.v.p); case SP_BUILTIN_FLOAT_RANGE: { sp_FloatRange *fa=(sp_FloatRange*)a.v.p,*fb=(sp_FloatRange*)b.v.p; return (fa&&fb)?(fa->first==fb->first&&fa->last==fb->last&&fa->excl==fb->excl):(fa==fb); } case SP_BUILTIN_STR_RANGE: { sp_StrRange *sa=(sp_StrRange*)a.v.p,*sb=(sp_StrRange*)b.v.p; if(!sa||!sb)return sa==sb; return sp_srange_eq(*sa,*sb); } default: if (sp_obj_eq_hook) return sp_poly_eq_deep(a, b); /* a user exception subclass boxes under its own class id; with no hook installed nothing overrides its Exception#== */ return sp_is_exc_subclass_cls(a.cls_id) ? sp_exc_eq((sp_Exception*)a.v.p, (sp_Exception*)b.v.p) : FALSE; } case SP_TAG_CLASS: { /* a class held by its id renders its name (a singleton class's #<Class:C>, an allocation): the first is rooted while the second is built */ const char *an = sp_class_val_name(a); SP_GC_ROOT_STR(an); const char *bn = sp_class_val_name(b); return (an && bn) ? strcmp(an, bn) == 0 : an == bn; } default: return FALSE; } }

sp_RbVal sp_poly_coerce(sp_RbVal a, sp_RbVal b) {
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);   /* a Rational operand can be new, and the pair is allocated */
  /* Rational#coerce: a Float makes both Floats, an Integer becomes a
     Rational and a Rational stays one; any other operand is TypeError */
  if (sp_poly_is_rat_kind(a)) {
    sp_PolyArray *ro = sp_PolyArray_new(); SP_GC_ROOT(ro);
    if (b.tag == SP_TAG_FLT) {
      sp_PolyArray_push(ro, b);
      sp_PolyArray_push(ro, sp_box_float(sp_poly_to_f_with_rational(a)));
      return sp_box_poly_array(ro);
    }
    sp_RbVal x = b;
    if (b.tag == SP_TAG_INT) x = sp_box_rational(sp_rational_new(b.v.i, 1));
    else if (b.tag == SP_TAG_BIGINT) x = sp_box_brat((sp_Bigint *)b.v.p, sp_bigint_new_int(1));
    else if (!sp_poly_is_rat_kind(b))
      sp_raise_cls("TypeError", sp_sprintf("%s can't be coerced into Rational", sp_poly_class_name(b)));
    SP_GC_ROOT_RBVAL(x);
    sp_PolyArray_push(ro, x);
    sp_PolyArray_push(ro, a);
    return sp_box_poly_array(ro);
  }
  /* Complex#coerce: an Integer, a Float, a Rational or a Complex operand
     becomes a Complex beside the receiver (a Rational's part a Float, as the
     typed receiver makes it); a Bignum or a big Rational, which no Complex
     part here holds, and any other operand are TypeError, naming its class */
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_COMPLEX && a.v.p) {
    if (!sp_poly_tower_p(b) || b.tag == SP_TAG_BIGINT || sp_poly_is_brat(b))
      sp_raise_cls("TypeError", sp_sprintf("%s can't be coerced into Complex", sp_poly_class_name(b)));
    sp_PolyArray *co = sp_PolyArray_new(); SP_GC_ROOT(co);
    sp_RbVal x = b;
    if (sp_poly_is_rational(b)) x = sp_box_complex(sp_complex_new(sp_poly_to_f_with_rational(b), 0.0, SP_CPLX_RE_F));
    else if (!(b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_COMPLEX)) x = sp_box_complex(sp_poly_as_complex(b));
    SP_GC_ROOT_RBVAL(x);
    sp_PolyArray_push(co, x);
    sp_PolyArray_push(co, a);
    return sp_box_poly_array(co);
  }
  if (!sp_poly_numeric_p(a)) sp_raise_poly_nomethod("coerce", a);
  sp_PolyArray *out = sp_PolyArray_new();
  SP_GC_ROOT(out);
  if (a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT) {
    sp_PolyArray_push(out, sp_box_float(sp_poly_to_f_with_rational(b)));
    sp_PolyArray_push(out, sp_box_float(sp_poly_to_f_with_rational(a)));
  }
  else if (sp_poly_numeric_p(b)) {
    sp_PolyArray_push(out, b);
    sp_PolyArray_push(out, a);
  }
  else {
    /* A non-numeric OPERAND coerces through Float(), which is where CRuby's
       messages come from: `can't convert nil into Float`, and a String's
       `invalid value for Float(): "x"`. Pushing it unchanged answered a pair
       containing the string itself (#4011). */
    sp_PolyArray_push(out, sp_box_float(sp_poly_Float(b)));
    sp_PolyArray_push(out, sp_box_float(sp_poly_to_f_with_rational(a)));
  }
  return sp_box_poly_array(out);
}

sp_PolyArray *sp_poly_product(sp_RbVal *arrs, sp_int n) {
  /* Each operand after the receiver is an Array, or converts through its
     #to_ary, as CRuby converts every operand, in order, before it builds a
     tuple. Anything else raises CRuby's TypeError, and so does a #to_ary
     that answers a non-Array (nil included: the conversion is strict).
     Read as it was, an object operand had length 0 and the product
     answered []. `conv` keeps the converted Arrays alive, since `arrs` is
     the caller's and roots only the originals; `got` and `pa` hold each
     fresh value until it is in `conv`. */
  sp_PolyArray *conv = n > 1 ? sp_PolyArray_new() : NULL; SP_GC_ROOT(conv);
  sp_RbVal got = sp_box_nil(); SP_GC_ROOT_RBVAL(got);
  sp_PolyArray *pa = NULL; SP_GC_ROOT(pa);
  for (sp_int i = 1; i < n; i++) {
    sp_RbVal v = arrs[i];
    if (v.tag == SP_TAG_OBJ && v.v.p && sp_poly_is_array_kind(v.cls_id)) continue;
    if (sp_poly_is_user_obj(v) && v.v.p && sp_obj_to_ary_fn &&
        sp_obj_to_ary_fn((sp_RbVal){ .tag = SP_TAG_OBJ, .cls_id = v.cls_id }).tag == SP_TAG_BOOL) {
      got = sp_obj_to_ary_fn(v);
      if (!(got.tag == SP_TAG_OBJ && got.v.p && sp_poly_is_array_kind(got.cls_id))) {
        const char *cn = sp_poly_class_name(v);
        sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Array (%s#to_ary gives %s)", cn, cn, sp_poly_class_name(got)));
      }
      /* the Array itself, not a copy: a later operand's #to_ary can still
         change it, and CRuby reads every operand after all are converted */
      sp_PolyArray_push(conv, got);
      arrs[i] = got;
      continue;
    }
    pa = sp_poly_set_operand(v);
    sp_PolyArray_push(conv, sp_box_poly_array(pa));
    arrs[i] = sp_box_poly_array(pa);
  }
  sp_int total = 1;
  for (sp_int i = 0; i < n; i++) {
    sp_int len = sp_poly_arr_len(arrs[i]);
    if (len == 0) { total = 0; break; }
    /* guard the running product against sp_int overflow, which would wrap to a
       bogus (small/negative) total and silently truncate the result. */
    if (total > INTPTR_MAX / len) sp_raise_cls("RangeError", "too big to product");
    total *= len;
  }
  if (total <= 0) return sp_PolyArray_new();
  if (total > SP_ARY_MAX_SIZE || (uintmax_t)total > SIZE_MAX / sizeof(sp_RbVal)) sp_ary_size_too_big();
  sp_PolyArray *res = sp_PolyArray_new_cap(total); SP_GC_ROOT(res);
  while (SP_UNLIKELY(res->cap < total)) sp_PolyArray_grow_to(res, total);
  /* small stack buffer for the odometer, heap only for an implausibly large
     arity -- avoids a calloc that a raise/longjmp from the loop would leak. */
  sp_int idx_stack[16];
  sp_int *idx = idx_stack;
  if (n > (sp_int)(sizeof idx_stack / sizeof idx_stack[0])) {
    idx = (sp_int *)calloc((size_t)n, sizeof(sp_int));
    if (!idx) { fprintf(stderr, "out of memory\n"); exit(1); }
  }
  else {
    memset(idx, 0, (size_t)n * sizeof(sp_int));
  }
  sp_PolyArray *tuple = NULL; SP_GC_ROOT(tuple);
  for (sp_int t = 0; t < total; t++) {
    tuple = n > SP_POLYARR_INLINE ? sp_PolyArray_new_cap(n) : sp_PolyArray_new();
    for (sp_int i = 0; i < n; i++)
      tuple->data[i] = sp_poly_arr_get(arrs[i], idx[i]);
    tuple->len = n;
    sp_gc_wb((void *)res);
    res->data[t] = sp_box_poly_array(tuple);
    res->len = t + 1;
    for (sp_int i = n - 1; i >= 0; i--) {
      if (++idx[i] < sp_poly_arr_len(arrs[i])) break;
      idx[i] = 0;
    }
  }
  if (idx != idx_stack) free(idx);
  return res;
}

SP_COLD sp_RbVal sp_poly_arr_get_typed(sp_RbVal a, sp_int i) {
  /* Resolve a negative index to the tail (Ruby semantics). Most reads reach
     here already resolved by the codegen, but the chained-index paths
     (sp_poly_slot_set / _op for `a[-1][j] = v`) pass the raw negative index --
     without this they read nil and nil out the whole element (#3168). */
  switch (a.cls_id) {
    /* the Integer twin of the Float arm below: a set bit is a nil element.
       Every walk over a typed array reached through a poly handle reads here
       -- eql?, <=>, #hash, Kernel#Array, an Enumerator's items -- so a nil it
       holds has to box as one; the poly-array path above never gets
       this far. */
    case SP_BUILTIN_INT_ARRAY: { sp_IntArray *ar=(sp_IntArray*)a.v.p; if(!ar) return sp_box_nil(); if(i<0)i+=ar->len; if(i<0||i>=ar->len) return sp_box_nil(); return sp_IntArray_box_elem(ar, i); }
    case SP_BUILTIN_SYM_ARRAY: { sp_IntArray *ar=(sp_IntArray*)a.v.p; if(!ar) return sp_box_nil(); if(i<0)i+=ar->len; if(i<0||i>=ar->len) return sp_box_nil(); return sp_box_sym((sp_sym)ar->data[ar->start+i]); }
    case SP_BUILTIN_FLT_ARRAY: { sp_FloatArray *ar=(sp_FloatArray*)a.v.p; if(!ar) return sp_box_nil(); if(i<0)i+=ar->len; if(i<0||i>=ar->len) return sp_box_nil(); return sp_FloatArray_box_elem(ar, i); }  /* a gap filled by `a[n] = v` past the end is nil (#3836) */
    case SP_BUILTIN_STR_ARRAY: { sp_StrArray *ar=(sp_StrArray*)a.v.p; if(!ar) return sp_box_nil(); if(i<0)i+=ar->len; if(i<0||i>=ar->len) return sp_box_nil(); return SP_SEBOX(ar->data[i]); }
    case SP_BUILTIN_POLY_ARRAY: { sp_PolyArray *ar=(sp_PolyArray*)a.v.p; if(!ar) return sp_box_nil(); if(i<0)i+=ar->len; if(i<0||i>=ar->len) return sp_box_nil(); return ar->data[i]; }
    case SP_BUILTIN_PTR_ARRAY: return sp_PtrArray_get_box((sp_PtrArray *)a.v.p, i);
    default: return sp_box_nil();
  }
}

SP_COLD void sp_raise_frozen_obj(sp_RbVal v, const char *what) {
  SP_GC_ROOT_RBVAL(v);
  what = sp_frozen_what(v, what);
  SP_GC_ROOT_STR(what);
  const char *ins = sp_poly_inspect(v);
  SP_GC_ROOT_STR(ins);
  const char *msg = sp_str_concat3(what, (&("\xff" ": ")[1]), ins);
  SP_GC_ROOT_STR(msg);
  sp_exc_stage_recv(v);   /* FrozenError#receiver = the frozen object (#3119) */
  sp_raise_cls("FrozenError", msg);
}

/* Incremental O(1)-amortized encoding compatibility step for join: tracks
   whether any accumulated byte was >= 0x80 so mixed encodings never rescan
   the already-joined prefix. Exact semantic match for sp_str_enc_step. */
static inline void sp_join_enc_step(int *st, int *acc_non_ascii,
                                    const char *part, size_t part_len,
                                    int part_bin, int part_known_ascii7) {
  if (part_len == 0) return;
  if (*st < 0) {
    *st = part_bin;
    if (!part_known_ascii7 && !sp_bytes_all_ascii(part, part_len)) *acc_non_ascii = 1;
    return;
  }
  if (part_bin == *st) {
    if (!*acc_non_ascii && !part_known_ascii7 && !sp_bytes_all_ascii(part, part_len))
      *acc_non_ascii = 1;
    return;
  }
  if (!part_known_ascii7 && !sp_bytes_all_ascii(part, part_len)) {
    if (*acc_non_ascii) sp_str_enc_incompatible(*st);
    *st = part_bin;
    *acc_non_ascii = 1;
  }
}

const char *sp_PolyArray_join(sp_PolyArray *a, const char *sep) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("join");
  SP_GC_ROOT(a); SP_GC_ROOT_STR(sep);
  /* A run that contains itself has no finite text, so CRuby raises here rather
     than printing an ellipsis the way #inspect does. Nested arrays come back
     through sp_poly_join into this same function, so one check covers them. */
  if (SP_UNLIKELY(sp_poly_recur_seen(SP_POLY_RECUR_JOIN, a, NULL)))
    sp_poly_recur_raise(SP_POLY_RECUR_JOIN, "recursive array join");
  sp_int n = a->len;
  if (n == 0) {
    char *r = sp_str_alloc(0);
    sp_str_mark_ascii7(r);
    return r;
  }
  size_t sl = sep ? sp_str_byte_len(sep) : 0;
  int sep_bin = sl > 0 ? sp_str_is_binary(sep) : 0;
  int sep_a7 = sl == 0 ? 1 : (sp_str_is_ascii7(sep) || sp_bytes_all_ascii(sep, sl));
  /* An ASCII-only binary separator never promotes a leading-nil join to BINARY
     (CRuby: `[nil, 1].join("a".b)` is US-ASCII, not BINARY); only a non-ASCII
     binary separator does. */
  int sep_enc_bin = sep_a7 ? 0 : sep_bin;

  /* Fast two-pass path when every element is a String handle, Integer, or nil:
     pre-sum exact output bytes and check encoding compatibility incrementally,
     then allocate once and copy/format directly without an intermediate
     sp_String buffer or per-integer GC strings. */
  {
    size_t total = 0;
    int st = -1;
    int acc_non_ascii = 0;
    int fast_ok = 1;
    for (sp_int i = 0; i < n; i++) {
      if (i > 0 && sl > 0) {
        sp_join_enc_step(&st, &acc_non_ascii, sep, sl, sep_enc_bin, sep_a7);
        if (total > SIZE_MAX - sl) sp_oom_die();
        total += sl;
      }
      sp_RbVal e = a->data[i];
      if (e.tag == SP_TAG_OBJ && e.cls_id == SP_BUILTIN_STRBUF) {
        sp_String *ss = (sp_String *)e.v.p;
        if (ss && ss->len > 0) {
          size_t el = (size_t)ss->len;
          sp_join_enc_step(&st, &acc_non_ascii, ss->data, el,
                           sp_str_is_binary(ss->data), sp_str_is_ascii7(ss->data));
          if (total > SIZE_MAX - el) sp_oom_die();
          total += el;
        }
      } else if (e.tag == SP_TAG_INT) {
        sp_int iv = e.v.i;
        uint64_t u = iv < 0 ? (uint64_t)(-(iv + 1)) + 1 : (uint64_t)iv;
        size_t nd = (size_t)sp_u64_ndigits(u) + (iv < 0);
        if (st < 0) st = 0;
        if (total > SIZE_MAX - nd) sp_oom_die();
        total += nd;
      } else if (e.tag == SP_TAG_NIL) {
        /* nil joins as "" */
      } else {
        fast_ok = 0;
        break;
      }
    }
    if (fast_ok) {
      char *r = sp_str_alloc(total);
      char *p = r;
      for (sp_int i = 0; i < n; i++) {
        if (i > 0 && sl > 0) { memcpy(p, sep, sl); p += sl; }
        sp_RbVal e = a->data[i];
        if (e.tag == SP_TAG_OBJ) {
          sp_String *ss = (sp_String *)e.v.p;
          if (ss && ss->len > 0) {
            size_t el = (size_t)ss->len;
            memcpy(p, ss->data, el);
            p += el;
          }
        } else if (e.tag == SP_TAG_INT) {
          sp_int iv = e.v.i;
          if (iv < 0) *p++ = '-';
          uint64_t u = iv < 0 ? (uint64_t)(-(iv + 1)) + 1 : (uint64_t)iv;
          int nd = sp_u64_ndigits(u);
          p += nd;
          sp_u64_write_back(p, u);
        }
      }
      if (st == 1 && total > 0) sp_str_mark_binary(r);
      if (!acc_non_ascii) sp_str_mark_ascii7(r);
      return r;
    }
  }

  int rmark = sp_poly_recur_push(SP_POLY_RECUR_JOIN, a, NULL);
  sp_String *s = sp_String_new("");
  SP_GC_ROOT(s);
  if (n > 1) {
    int64_t per = (int64_t)sl + 4;
    int64_t est = (int64_t)n <= (1 << 24) / per ? (int64_t)n * per : (1 << 24);
    if (est > s->cap) sp_fd_grow(s, est);
  }
  int st = -1;   /* the joined encoding, part by part (sp_join_enc_step) */
  int acc_non_ascii = 0;
  /* If sep is a mutable String handle's payload (0xfd), an element's #to_s /
     #to_str / #to_ary may mutate or grow it in place; track the owning handle
     and refresh length/encoding on each separator append. */
  sp_String *sep_hdl = (sep && ((const unsigned char *)sep)[-1] == 0xfd)
                       ? (sp_String *)(void *)((sp_str_hdr *)sp_fd_base(sep))->next : NULL;
  SP_GC_ROOT(sep_hdl);
  const char *part = NULL;
  SP_GC_ROOT_STR(part);
  for (sp_int i = 0; i < a->len; i++) {
    if (i > 0 && sep) {
      const char *cur_sep = sep_hdl ? sep_hdl->data : sep;
      size_t cur_sl = sep_hdl ? (size_t)sep_hdl->len : sl;
      if (cur_sl > 0) {
        int cur_bin = sep_hdl ? sp_str_is_binary(cur_sep) : sep_bin;
        int cur_a7 = sep_hdl ? (sp_str_is_ascii7(cur_sep) || sp_bytes_all_ascii(cur_sep, cur_sl)) : sep_a7;
        int cur_enc_bin = cur_a7 ? 0 : cur_bin;
        sp_join_enc_step(&st, &acc_non_ascii, cur_sep, cur_sl, cur_enc_bin, cur_a7);
        sp_fd_append_len(s, cur_sep, (int64_t)cur_sl);   /* byte-exact: a separator may hold a NUL */
      }
    }
    sp_RbVal e = a->data[i];
    if (e.tag == SP_TAG_NIL) continue;
    if (e.tag == SP_TAG_INT) {
      char ibuf[24];
      char *end = sp_w_int(ibuf, e.v.i);
      size_t il = (size_t)(end - ibuf);
      if (st < 0) st = 0;
      sp_fd_append_len(s, ibuf, (int64_t)il);
      continue;
    }
    if (e.tag == SP_TAG_OBJ && e.cls_id == SP_BUILTIN_STRBUF) {
      sp_String *ss = (sp_String *)e.v.p;
      if (ss && ss->len > 0) {
        size_t el = (size_t)ss->len;
        sp_join_enc_step(&st, &acc_non_ascii, ss->data, el,
                         sp_str_is_binary(ss->data), sp_str_is_ascii7(ss->data));
        sp_fd_append_len(s, ss->data, (int64_t)el);
      }
      continue;
    }
    /* A program object converts the way CRuby's join converts it: its #to_str
       first, then its #to_ary (joined like a nested array; a nil answer falls
       to #to_s, any other non-Array is the TypeError), and #to_s last. */
    part = NULL;
    if (SP_UNLIKELY(sp_poly_is_user_obj(e) && e.v.p)) {
      part = sp_poly_check_str(e);
      if (!part) {
        void *obj = e.v.p;
        /* the guard reads the object by its address: a #to_ary that drops it
           from the receiver must not let it go while its answer joins */
        SP_GC_ROOT(obj);
        e = sp_poly_ary_operand(e);
        if (e.tag == SP_TAG_OBJ && sp_poly_is_array_kind(e.cls_id)) {
          /* CRuby's guard holds the object itself: a #to_ary that answers a
             new Array holding the object is the recursive join, not an
             endless one */
          if (sp_poly_recur_seen(SP_POLY_RECUR_JOIN, obj, NULL))
            sp_poly_recur_raise(SP_POLY_RECUR_JOIN, "recursive array join");
          int omark = sp_poly_recur_push(SP_POLY_RECUR_JOIN, obj, NULL);
          part = sp_poly_join(e, sep_hdl ? sep_hdl->data : sep);
          sp_poly_recur_pop(omark);
        }
      }
    }
    /* a nested array joins recursively with the same separator (CRuby) */
    if (!part) part = (e.tag == SP_TAG_OBJ && sp_poly_is_array_kind(e.cls_id))
                        ? sp_poly_join(e, sep_hdl ? sep_hdl->data : sep)
                        : sp_poly_to_s(e);
    if (part) {
      size_t plen = sp_str_byte_len(part);
      if (plen > 0) {
        sp_join_enc_step(&st, &acc_non_ascii, part, plen,
                         sp_str_is_binary(part), sp_str_is_ascii7(part));
        sp_fd_append_len(s, part, (int64_t)plen);
      }
    }
  }
  /* Copy out of the sp_String builder: `s` is unrooted once this returns, so a
     later GC would sweep it and its finalizer free the fd-buffer, leaving a
     caller that stored the result (a StrArray element joined later) with a
     dangling pointer. The fd-buffer's 0xfd marker also makes sp_mark_string a
     no-op, so the buffer cannot be kept alive by marking it. Return a standalone
     heap string instead (#3151). */
  sp_poly_recur_pop(rmark);
  char *r = (char *)sp_str_from_bytes(s->data, (size_t)s->len);
  /* (by the length: a join whose first byte is a NUL, `[0.chr, 200.chr]`, is no empty String) */
  if (st == 1 && r && s->len > 0) sp_str_mark_binary(r);
  if (!acc_non_ascii && r) sp_str_mark_ascii7(r);
  return r;
}

sp_int sp_rbval_hash_key(sp_RbVal v) {
  switch (v.tag) {
    case SP_TAG_INT: case SP_TAG_BOOL: case SP_TAG_NIL: case SP_TAG_SYM:
      return (sp_int)v.v.i;
    case SP_TAG_BIGINT:
      return (sp_int)sp_bigint_to_int((sp_Bigint *)v.v.p);
    case SP_TAG_ENCODING:
      return v.v.s ? (sp_int)sp_str_hash(v.v.s) : 0;
    /* A Class value keys by NAME, the way `==` on two of them compares: a
       class box carries either a cls_id or a name, so hashing the box itself
       made `h[Integer] = 1; h[Integer] = 2` two entries (and `group_by(&:class)`
       one bucket per element). */
    case SP_TAG_CLASS: {
      const char *cn = sp_class_val_name(v);
      return cn ? (sp_int)sp_str_hash(cn) : 0;
    }
    /* -0.0 and 0.0 are eql?, so they must hash alike: normalize the sign of
       zero away before hashing the bits (#3651). */
    case SP_TAG_FLT: { double f = v.v.f == 0.0 ? 0.0 : v.v.f;
                       uint64_t b; memcpy(&b, &f, sizeof(b)); return (sp_int)b; }
    case SP_TAG_OBJ:
      if (sp_aseq_boxed_p(v)) return sp_aseq_hash((sp_Enumerator *)v.v.p);
      /* a Range of Times is eql? to another with the same ends */
      if (v.cls_id == SP_BUILTIN_TIME_RANGE && v.v.p) return sp_trange_hash((sp_TimeRange *)v.v.p);
      if (v.cls_id == SP_BUILTIN_OBJ_RANGE && v.v.p) return sp_orange_hash((sp_ObjRange *)v.v.p);
      /* A shared-string handle is `==` to the immediate string with the same
         bytes, so it has to hash alike or a Hash keyed by one misses the
         other -- the same rule as the array kinds just below (#4279). Its
         bytes straight from the handle, which is what sp_poly_to_s answers
         for one, without the renderer's dispatch; and naming the renderer
         here kept all of it in the link of a program that keys a Hash by an
         untyped value, where the runtime is built -ffunction-sections. */
      if (sp_rbval_is_string(v)) { const char *hs = sp_String_cstr_nil((sp_String *)v.v.p);
                                   return hs ? (sp_int)sp_str_hash(hs) : 0; }
      /* Arrays hash by value across storage kinds: an IntArray [0, 0] and a
         PolyArray [0, 0] (e.g. one built by Array#product) are `==` and must
         hash alike to collide in a Hash, so hash each element through
         sp_rbval_hash_key rather than the raw IntArray words (#2911). */
      if (sp_poly_is_array_kind(v.cls_id)) {
        /* unsigned accumulator: the rolling h*31+x is meant to wrap, but on a
           signed type that is UB rather than wraparound -- and this is a
           static shared between the archive and every generated TU, so
           two copies compiled under different flags could disagree and a Hash
           lookup would silently miss. Same rule as the Rational key below. */
        sp_int n = sp_poly_length(v);
        /* A container reached from inside itself contributes a fixed value and
           stops, the way CRuby's rb_exec_recursive_outer answers. It replaces a
           depth counter that gave up on the WHOLE walk once it was 24 deep, so
           `a << a` hashed like [] at every level. */
        if (sp_poly_recur_seen(SP_POLY_RECUR_HASH, v.v.p, NULL)) { sp_poly_recur_hash_cycles++; return SP_POLY_RECUR_HASH_VALUE; }
        /* Seeded with the length (CRuby's rb_hash_start(len)) rather than 0:
           from 0 the rolling h*31+x gave [], [0] and [nil] one hash, and it is
           the length that keeps `a << a` apart from []. The salt is CRuby's
           per-type seed: without one an empty Array and an empty Hash both
           start (and end) at 0 and hash alike. Both array kinds take the SAME
           salt, so an IntArray [0, 0] still collides with the PolyArray the
           same numbers were rebuilt as. */
        uint64_t h = (uint64_t)n ^ SP_HASH_SEED_ARRAY;
        SP_GC_ROOT_RBVAL(v);  /* an element's own #hash allocates */
        int mark = sp_poly_recur_push(SP_POLY_RECUR_HASH, v.v.p, NULL);
        /* a typed array's elements hold nothing, so they hash as plain keys */
        int flat = v.cls_id == SP_BUILTIN_INT_ARRAY || v.cls_id == SP_BUILTIN_FLT_ARRAY ||
                   v.cls_id == SP_BUILTIN_STR_ARRAY || v.cls_id == SP_BUILTIN_SYM_ARRAY;
        if (flat)
          for (sp_int i = 0; i < n; i++) h = (h * 31) + (uint64_t)sp_rbval_hash_key(sp_poly_arr_get(v, i));
        else
          for (sp_int i = 0; i < n; i++) h = (h * 31) + (uint64_t)sp_rbval_hash_member(sp_poly_arr_get(v, i));
        sp_poly_recur_pop(mark);
        return (sp_int)h;
      }
      if (sp_poly_is_hash_kind(v.cls_id)) {
        /* Hashes hash by content, and Hash#hash does not depend on insertion
           order, so the per-entry terms are combined with a commutative
           operation: two `==` hashes must agree, whatever order they were
           built in. Unsigned for the same reason the array accumulator is. */
        sp_int n = sp_poly_length(v);
        if (sp_poly_recur_seen(SP_POLY_RECUR_HASH, v.v.p, NULL)) { sp_poly_recur_hash_cycles++; return SP_POLY_RECUR_HASH_VALUE; }
        uint64_t h = (uint64_t)n ^ SP_HASH_SEED_HASH;  /* length + salt, as the array above */
        SP_GC_ROOT_RBVAL(v);
        int mark = sp_poly_recur_push(SP_POLY_RECUR_HASH, v.v.p, NULL);
        for (sp_int i = 0; i < n; i++) {
          sp_RbVal k, val;
          sp_poly_hash_pair(v, i, &k, &val);
          /* Mix each pair before combining: the combination has to be
             commutative (Hash#hash ignores insertion order), and a plain
             xor-then-sum let {a: 2, b: 2} and {a: 7, b: 7} collide. */
          uint64_t t = ((uint64_t)sp_rbval_hash_member(k) * 0x9E3779B97F4A7C15ULL) +
                       (uint64_t)sp_rbval_hash_member(val);
          t ^= t >> 33; t *= 0xff51afd7ed558ccdULL; t ^= t >> 33;
          h += t;
        }
        sp_poly_recur_pop(mark);
        return (sp_int)h;
      }
      /* two patterns with the same source are one Hash key, whichever way each
         was built (a literal or Regexp.new) (#3681) */
      if (v.cls_id == SP_BUILTIN_REGEX)
        return v.v.p ? sp_re_source_hash(v.v.p) : 0;
      if (v.cls_id == SP_BUILTIN_PROC)   /* hashed by its lineage root, as it compares */
        return v.v.p ? (sp_int)((uintptr_t)sp_proc_root((sp_Proc *)v.v.p) * 31u) : 0;
      if (v.cls_id == SP_BUILTIN_METHOD) {
        /* Method keys hash/eql by (bound self, fn ptr, name), so two
           `obj.method(:m)` instances collapse to one entry (optcarrot
           @peeks/@pokes dedup). The name disambiguates class methods, whose
           fn slot is 0 (no resolvable callable address). */
        return sp_bm_hash((sp_BoundMethod *)v.v.p);
      }
      if (v.cls_id == SP_BUILTIN_RATIONAL) {
        /* value-based so equal Rationals (reduced to lowest terms) hash alike
           and can serve as Hash keys; a fresh box otherwise hashes by pointer. */
        sp_Rational *r = (sp_Rational *)v.v.p;
        /* unsigned arithmetic: signed sp_int multiply/add could overflow (UB) */
        return r ? (sp_int)(((uintptr_t)r->num * 31) + (uintptr_t)r->den) : 0;
      }
      if (v.cls_id == SP_BUILTIN_TIME) {
        /* value-based so equal instants hash alike (Time#== compares the
           instant), serving both Time#hash and Time-keyed Hash buckets. */
        sp_Time *t = (sp_Time *)v.v.p;
        return t ? (sp_int)sp_timev_hash(*t) : 0;
      }
      if (v.cls_id == SP_BUILTIN_RANGE) {
        /* value-based: two Ranges with the same bounds are one Hash key, and a
           fresh box per lookup hashed by pointer and never found it (#3669) */
        sp_Range *rg = (sp_Range *)v.v.p;
        /* an end written as a Float hashes by that end (eql? tells them apart);
           a beginless Float-end Range matches SP_BUILTIN_FLOAT_RANGE's hash */
        if (rg && rg->fe && rg->nobeg) {
          uint64_t bf, bl;
          double f = -HUGE_VAL, l = rg->fend == 0.0 ? 0.0 : rg->fend;
          memcpy(&bf, &f, sizeof bf); memcpy(&bl, &l, sizeof bl);
          return (sp_int)(((bf * 31u) ^ bl) * 2u + (uint64_t)(rg->fe == 2 ? 1 : 0));
        }
        if (rg && rg->fe) {
          union { sp_float f; uint64_t u; } fu; fu.f = rg->fend;
          if (rg->fend == 0.0) fu.f = 0.0;   /* (0..0.0) is eql? to (0..-0.0) */
          return (sp_int)((((uintptr_t)rg->first * 31u) + (uintptr_t)fu.u) * 4u + (uintptr_t)rg->fe);
        }
        return rg ? (sp_int)((((uintptr_t)rg->first * 31u) + (uintptr_t)rg->last) * 2u
                              + (uintptr_t)(rg->excl ? 1 : 0)) : 0;
      }
      if (v.cls_id == SP_BUILTIN_STR_RANGE) {
        /* a String or Float Range is a key by its bounds too: only the int
           Range had a value hash, so ("a".."c") never found its own entry */
        if (!v.v.p) return 0;
        sp_StrRange range = sp_srange_value(v.v.p);
        uint64_t h = range.first ? sp_str_hash(sp_srange_first(range)) : 0;
        h = h * 31u + (range.last ? sp_str_hash(sp_srange_last(range)) : 0);
        return (sp_int)(h * 4u + (uint64_t)(range.sym ? 2 : 0) + (uint64_t)(range.excl ? 1 : 0));
      }
      if (v.cls_id == SP_BUILTIN_FLOAT_RANGE) {
        sp_FloatRange *fr = (sp_FloatRange *)v.v.p;
        if (!fr) return 0;
        uint64_t bf, bl;
        double f = fr->first == 0.0 ? 0.0 : fr->first, l = fr->last == 0.0 ? 0.0 : fr->last;
        memcpy(&bf, &f, sizeof bf); memcpy(&bl, &l, sizeof bl);
        return (sp_int)(((bf * 31u) ^ bl) * 2u + (uint64_t)(fr->excl ? 1 : 0));
      }
      if (v.cls_id == SP_BUILTIN_COMPLEX) {
        /* value-based: a fresh box per .hash call would hash by pointer and
           break a.hash == a.hash (unsigned mixing avoids signed overflow) */
        sp_Complex *cx = (sp_Complex *)v.v.p;
        if (!cx) return 0;
        uint64_t br, bi;
        sp_float re = sp_complex_re_f(*cx), im = sp_complex_im_f(*cx);
        memcpy(&br, &re, sizeof br);
        memcpy(&bi, &im, sizeof bi);
        /* a -0.0 part hashes as 0.0: Complex(-0.0, 1) is eql? to Complex(0.0, 1) */
        if (re == 0.0) br = 0;
        if (im == 0.0) bi = 0;
        /* the part kinds mix in: Complex(1, 0) and Complex(1.0, 0) are not eql? */
        uintptr_t kinds = (sp_complex_re_is_f(*cx) ? SP_CPLX_RE_F : 0) | (sp_complex_im_is_f(*cx) ? SP_CPLX_IM_F : 0);
        return (sp_int)((uintptr_t)(br * 31u) ^ (uintptr_t)bi ^ (kinds * 0x9e3779b9u));
      }
      /* The other values eql? compares by content hash by it, so that equal
         ones meet in uniq and the set operations, which match by hash first:
         a Process::Tms (a Struct of four Floats), an OpenStruct (by its
         members, in any order, as its table compares) and a Rational too
         large for the word-sized one. */
      if (v.cls_id == SP_BUILTIN_TMS) {
        sp_Tms *t = (sp_Tms *)v.v.p;
        if (!t) return 0;
        uint64_t h = sp_float_hash_bits(t->utime);
        h = h * 31u + sp_float_hash_bits(t->stime);
        h = h * 31u + sp_float_hash_bits(t->cutime);
        return (sp_int)(h * 31u + sp_float_hash_bits(t->cstime));
      }
      if (v.cls_id == SP_BUILTIN_OPENSTRUCT) {
        sp_OpenStruct *o = (sp_OpenStruct *)v.v.p;
        if (!o || !o->tbl) return 0;
        if (sp_poly_recur_seen(SP_POLY_RECUR_HASH, v.v.p, NULL)) { sp_poly_recur_hash_cycles++; return SP_POLY_RECUR_HASH_VALUE; }
        uint64_t h = (uint64_t)o->tbl->len;
        int mark = sp_poly_recur_push(SP_POLY_RECUR_HASH, v.v.p, NULL);
        for (sp_int i = 0; i < o->tbl->len; i++) {
          sp_sym k = o->tbl->order[i];
          uint64_t t = ((uint64_t)k * 0x9E3779B97F4A7C15ULL) + (uint64_t)sp_rbval_hash_member(sp_SymPolyHash_get(o->tbl, k));
          t ^= t >> 33; t *= 0xff51afd7ed558ccdULL; t ^= t >> 33;
          h += t;
        }
        sp_poly_recur_pop(mark);
        return (sp_int)h;
      }
      if (v.cls_id == SP_BUILTIN_BIG_RATIONAL) {
        sp_BigRational *r = (sp_BigRational *)v.v.p;
        if (!r) return 0;
        return (sp_int)((uint64_t)sp_bigint_to_int(r->num) * 31u + (uint64_t)sp_bigint_to_int(r->den));
      }
      if (sp_obj_hash_hook) {
        /* A Struct that holds itself hashes its own members through here; the
           generated hook has no path of its own, so this is where it stops. */
        if (sp_poly_recur_seen(SP_POLY_RECUR_HASH, v.v.p, NULL)) { sp_poly_recur_hash_cycles++; return SP_POLY_RECUR_HASH_VALUE; }
        int mark = sp_poly_recur_push(SP_POLY_RECUR_HASH, v.v.p, NULL);
        sp_int oh = sp_obj_hash_hook(v.cls_id, v.v.p);
        sp_poly_recur_pop(mark);
        return oh;
      }
      return (sp_int)((uintptr_t)v.v.p);
  }
  return 0;
}

static sp_bool sp_eql_strict_inner(sp_RbVal a, sp_RbVal b, int hash_key);
/* An object of the program's subclass of String whose class defines eql?:
   that method decides, as String#eql? does not for a plain String. Returns 1
   with the answer in *r, 0 where the bytes decide. */
static int sp_str_sub_eql(sp_RbVal a, sp_RbVal b, sp_bool *r) {
  if (SP_LIKELY(sp_bsub_cls_fn == NULL) || !sp_user_eql_hook || a.tag != SP_TAG_OBJ || a.cls_id != SP_BUILTIN_STRBUF || !a.v.p)
    return 0;
  if (b.tag == SP_TAG_OBJ && b.v.p == a.v.p) return 0;   /* the same object: equal, as rb_eql answers first */
  sp_RbVal ua = sp_poly_bsub_obj(a);
  if (ua.cls_id < 0) return 0;
  sp_bool h = FALSE;
  SP_GC_ROOT_RBVAL(ua); SP_GC_ROOT_RBVAL(b);
  sp_RbVal u = sp_user_eql_hook("eql?", ua, b, &h);
  if (!h) return 0;
  *r = sp_poly_truthy(u);
  return 1;
}

sp_bool sp_rbval_eql_key(sp_RbVal a, sp_RbVal b) {
  /* CRuby's st_table invokes lookup_key.eql?(stored_key); callers pass (stored, lookup). */
  return sp_eql_strict_inner(b, a, 1);
}

const char *sp_io_read_splat(sp_File *f, sp_PolyArray *a) {
  SP_GC_ROOT(f);
  SP_GC_ROOT(a);
  sp_int count = a ? a->len : 0;
  if (count > 2) sp_raise_arity(count, 0, 2, NULL);
  sp_RbVal length = count > 0 ? a->data[0] : sp_box_nil();
  sp_RbVal buffer = count > 1 ? a->data[1] : sp_box_nil();
  SP_GC_ROOT_RBVAL(buffer);
  int rest = sp_poly_nil_p(length);
  sp_int n = rest ? 0 : sp_poly_arg_int_chk(length);
  return sp_String_cstr_nil(sp_io_read_buffer(f, n, buffer, 1, rest, 0));
}

sp_int sp_poly_for_next(const sp_Range *r, sp_PolyArray *a, sp_int *base) {
  if (r->nobeg) return -1;
  *base += a->len;
  a->len = 0;
  for (sp_int k = 0; k < 64; k++) {
    sp_int v = r->first + *base + k;
    if (!r->noend && (r->excl ? v >= r->last : v > r->last)) break;
    sp_PolyArray_push(a, sp_box_int(v));
  }
  return a->len > 0 ? 0 : -1;
}

sp_RbVal sp_poly_each_elem_slow(sp_RbVal a, sp_int i) {
  SP_GC_ROOT_RBVAL(a);   /* the boxing arms below allocate */
  if (a.tag != SP_TAG_OBJ) return sp_box_nil();
  if (sp_enum_is_walker(a)) return sp_enum_walk_at(a, i);
  if (a.cls_id == SP_BUILTIN_OBJ_RANGE && a.v.p && ((sp_ObjRange *)a.v.p)->wbuf) return sp_orange_walk_at((sp_ObjRange *)a.v.p, i);
  sp_PolyArray *items = sp_enum_finite_items(a);
  if (items)
    return i >= 0 && i < items->len
           ? sp_enum_step_item(sp_poly_yields_pair(a), items->data[i]) : sp_box_nil();
  switch (a.cls_id) {
    case SP_BUILTIN_INT_ARRAY: case SP_BUILTIN_FLT_ARRAY:
    case SP_BUILTIN_STR_ARRAY: case SP_BUILTIN_POLY_ARRAY: case SP_BUILTIN_PTR_ARRAY:
      return sp_poly_arr_get(a, i);
    case SP_BUILTIN_RANGE: { sp_Range *r = (sp_Range *)a.v.p; return sp_box_int(r->first + i); }
    case SP_BUILTIN_STR_INT_HASH: {
      sp_StrIntHash *h = (sp_StrIntHash*)a.v.p;
      if (!h || i < 0 || i >= h->len) return sp_box_nil();
      sp_PolyArray *pair = sp_PolyArray_new(); SP_GC_ROOT(pair);
      sp_PolyArray_push(pair, sp_box_str_new(h->order[i]));
      sp_PolyArray_push(pair, sp_box_oint(sp_StrIntHash_vget(h, h->order[i])));
      return sp_box_poly_array(pair); }
    case SP_BUILTIN_STR_STR_HASH: {
      sp_StrStrHash *h = (sp_StrStrHash*)a.v.p;
      if (!h || i < 0 || i >= h->len) return sp_box_nil();
      sp_PolyArray *pair = sp_PolyArray_new(); SP_GC_ROOT(pair);
      sp_PolyArray_push(pair, sp_box_str_new(h->order[i]));
      sp_strelem sv = sp_StrStrHash_get_e(h, h->order[i]);
      sp_PolyArray_push(pair, sv ? SP_SEBOX(sv) : sp_box_nil());
      return sp_box_poly_array(pair); }
    case SP_BUILTIN_STR_POLY_HASH: {
      sp_StrPolyHash *h = (sp_StrPolyHash*)a.v.p;
      if (!h || i < 0 || i >= h->len) return sp_box_nil();
      sp_PolyArray *pair = sp_PolyArray_new(); SP_GC_ROOT(pair);
      sp_PolyArray_push(pair, sp_box_str_new(h->order[i]));
      sp_PolyArray_push(pair, sp_StrPolyHash_get(h, h->order[i]));
      return sp_box_poly_array(pair); }
    case SP_BUILTIN_SYM_POLY_HASH: {
      sp_SymPolyHash *h = (sp_SymPolyHash*)a.v.p;
      if (!h || i < 0 || i >= h->len) return sp_box_nil();
      sp_PolyArray *pair = sp_PolyArray_new(); SP_GC_ROOT(pair);
      sp_PolyArray_push(pair, sp_box_sym(h->order[i]));
      sp_PolyArray_push(pair, sp_SymPolyHash_get(h, h->order[i]));
      return sp_box_poly_array(pair); }
    case SP_BUILTIN_INT_STR_HASH: {
      sp_IntStrHash *h = (sp_IntStrHash*)a.v.p;
      if (!h || i < 0 || i >= h->len) return sp_box_nil();
      sp_PolyArray *pair = sp_PolyArray_new(); SP_GC_ROOT(pair);
      sp_PolyArray_push(pair, sp_box_int(h->order[i]));
      sp_strelem iv = sp_IntStrHash_get_e(h, h->order[i]);
      sp_PolyArray_push(pair, iv ? SP_SEBOX(iv) : sp_box_nil());
      return sp_box_poly_array(pair); }
    case SP_BUILTIN_INT_INT_HASH: {
      sp_IntIntHash *h = (sp_IntIntHash*)a.v.p;
      if (!h || i < 0 || i >= h->len) return sp_box_nil();
      sp_PolyArray *pair = sp_PolyArray_new(); SP_GC_ROOT(pair);
      sp_PolyArray_push(pair, sp_box_int(h->order[i]));
      sp_PolyArray_push(pair, sp_box_oint(sp_IntIntHash_vget(h, h->order[i])));
      return sp_box_poly_array(pair); }
    case SP_BUILTIN_POLY_POLY_HASH: {
      sp_PolyPolyHash *h = (sp_PolyPolyHash*)a.v.p;
      if (!h || i < 0 || i >= h->len) return sp_box_nil();
      sp_int idx = h->order[i];
      sp_PolyArray *pair = sp_PolyArray_new(); SP_GC_ROOT(pair);
      sp_PolyArray_push(pair, h->keys[idx]);
      sp_PolyArray_push(pair, h->vals[idx]);
      return sp_box_poly_array(pair); }
    default: return sp_box_nil();
  }
}

sp_RbVal sp_poly_arr_get_aon_cold(sp_RbVal a, sp_int i) {
  /* the proof behind this read is "a poly array or nil", and nil's `[]` is
     NoMethodError, not a miss (#4485) */
  sp_poly_coll_chk(a, "[]");
  if (a.tag != SP_TAG_OBJ || !a.v.p) return sp_box_nil();
  if (!sp_poly_is_array_kind(a.cls_id)) return sp_box_nil();
  sp_int n = sp_poly_arr_len(a);
  sp_int k2 = i < 0 ? n + i : i;
  if (k2 < 0 || k2 >= n) return sp_box_nil();
  return sp_poly_each_elem(a, k2);
}

sp_RbVal sp_poly_arr_get_hash_cold(sp_RbVal a, sp_int i) {
  /* a Range has no #[]: it read as an empty collection's nil */
  if (a.tag == SP_TAG_OBJ && (a.cls_id == SP_BUILTIN_RANGE || a.cls_id == SP_BUILTIN_FLOAT_RANGE || a.cls_id == SP_BUILTIN_STR_RANGE))
    sp_raise_poly_nomethod("[]", a);
  /* MatchData#[i]: the group, nil where it did not match */
  if (a.tag == SP_TAG_OBJ && a.v.p && a.cls_id == SP_BUILTIN_MATCHDATA) {
    const char *g = sp_MatchData_aref((sp_MatchData *)a.v.p, i);
    return g ? sp_box_str_new(g) : sp_box_nil();
  }
  /* Proc#[] is #call: an Integer index on a callable is a one-argument call.
     The emitter's int-key read reaches this cold arm (a Proc is not an array
     kind), so a boxed Proc used to answer nil (#4395). */
  if (a.tag == SP_TAG_OBJ && a.v.p && a.cls_id == SP_BUILTIN_PROC) {
    _sp_proc_poly_args[0] = sp_box_int(i);
    sp_int slots[16];
    slots[0] = i;
    return sp_poly_callable_call(a, 1, slots);
  }
  /* Struct#[n] is the nth MEMBER in declaration order, not an array index --
     a Struct read out of a poly container reaches here (#3369). */
  if (a.tag == SP_TAG_OBJ && a.cls_id >= 0 && sp_obj_to_h_fn) {
    sp_RbVal hh = sp_obj_to_h_fn(a);
    if (hh.tag == SP_TAG_OBJ && hh.cls_id == SP_BUILTIN_SYM_POLY_HASH) {
      sp_SymPolyHash *sh = (sp_SymPolyHash *)hh.v.p;
      sp_int n = sh->len, k = i < 0 ? n + i : i;
      if (k < 0 || k >= n) return sp_box_nil();
      return sh->vals[sh->order[k]];
    }
  }
  /* Integer#[]: one bit, a Bignum's included; the shift is clamped (#4665) */
  if (a.tag == SP_TAG_INT || a.tag == SP_TAG_BIGINT) return sp_box_int(sp_poly_int_bit(a, i));
  /* ...and a shared-string handle is a String, so it takes the same arm: it
     is a non-mutating read, and without this it fell past the arm below and
     returned nil exactly as that comment describes (#4279). */
  /* String#[int]: return the single character at i (a 1-char string), or nil
     when out of range. A String that widened to poly (e.g. a method with
     multiple return paths) reaches this generic index path; without this arm
     it fell through to sp_poly_arr_get and silently returned nil. */
  if (sp_rbval_is_string(a) || (a.tag == SP_TAG_SYM && sp_sym_name_fn)) {
    const char *s = a.tag == SP_TAG_SYM ? sp_sym_name_fn((sp_sym)a.v.i) : sp_rbval_string_bytes(a);
    sp_int cl = sp_str_length(s);
    if (i < 0) i += cl;
    if (i < 0 || i >= cl) return sp_box_nil();
    return sp_box_str_new(sp_str_sub_range(s, i, 1));
  }
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_POLY_POLY_HASH)
    return sp_PolyPolyHash_get((sp_PolyPolyHash*)a.v.p, sp_box_int(i));
  /* A Symbol- or String-keyed hash cannot hold an Integer key, so an Integer
     index is a miss that answers the Hash's default. The Symbol- and
     String-keyed arms with mixed values looked it up as a Symbol id (and as
     that Symbol's name), so `h[0]` answered whatever sat under Symbol 0. */
  if (a.tag == SP_TAG_OBJ && a.v.p &&
      (a.cls_id == SP_BUILTIN_SYM_POLY_HASH || a.cls_id == SP_BUILTIN_STR_POLY_HASH ||
       a.cls_id == SP_BUILTIN_STR_STR_HASH || a.cls_id == SP_BUILTIN_STR_INT_HASH))
    return sp_poly_hash_foreign_miss(a, sp_box_int(i));

  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_INT_INT_HASH) {
    /* a miss answers the hash's default, nil for a plain hash (#5544) */
    return sp_box_oint(sp_IntIntHash_oget((sp_IntIntHash *)a.v.p, i));
  }
  /* The other integer-keyed variants read the same way: a nested hash whose
     keys are Integers answered nil through a boxed #[] because only the
     int->int one had an arm (#3822). */
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_INT_STR_HASH) {
    return SP_SEBOX(sp_IntStrHash_get_e((sp_IntStrHash *)a.v.p, i));
  }
  /* a curried Proc read out of a container: [] applies the argument,
     realizing once the accumulator reaches its count */
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_CURRY)
    return sp_curry_call_poly((sp_Curry *)a.v.p, 1, (sp_RbVal[]){sp_box_int(i)});
  /* bm[arg]: a boxed bound Method called with the (single) int argument. Like
     the slice arm, the stamped per-position ABI must accept a scalar at every
     fixed position (sp_bm_legacy_abi_ok); a rest/optional/keyword,
     pointer, or float/poly/struct signature would read or be read as the
     wrong C type, so hand it to the callable helper (NoMethodError) instead
     (#4395). */
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_METHOD) {
    sp_BoundMethod *m = (sp_BoundMethod *)a.v.p;
    /* a poly-ABI target (the promote signature, stamped at bind time) takes
       the operand boxed and answers boxed; checked ahead of the legacy gate,
       which its stamp is mutually exclusive with */
    if (m && m->fn && sp_bm_poly_abi_ok(m, 1)) {
      sp_RbVal _a = sp_box_int(i);
      if (m->legacy_ret == SP_BM_RET_POLY) {
        if (m->recv_bound)
          return ((sp_RbVal (*)(void *, sp_RbVal))(uintptr_t)m->fn)((void *)m->self, _a);
        return ((sp_RbVal (*)(sp_RbVal))(uintptr_t)m->fn)(_a);
      }
      if (m->legacy_ret == SP_BM_RET_NIL) {   /* a C void function: wasm checks the signature */
        if (m->recv_bound) ((void (*)(void *, sp_RbVal))(uintptr_t)m->fn)((void *)m->self, _a);
        else ((void (*)(sp_RbVal))(uintptr_t)m->fn)(_a);
        return sp_box_nil();
      }
      if (m->recv_bound)
        return sp_bm_box_ret(m, sp_bm_norm_ret(m, ((sp_int (*)(void *, sp_RbVal))(uintptr_t)m->fn)((void *)m->self, _a)));
      return sp_bm_box_ret(m, sp_bm_norm_ret(m, ((sp_int (*)(sp_RbVal))(uintptr_t)m->fn)(_a)));
    }
    if (sp_bm_legacy_abi_ok(m, 1, "00000001")) {
      if (m->legacy_ret == SP_BM_RET_POLY) {   /* an sp_RbVal return needs its own cast */
        if (m->recv_bound)
          return ((sp_RbVal (*)(void *, sp_int))(uintptr_t)m->fn)((void *)m->self, i);
        return ((sp_RbVal (*)(sp_int))(uintptr_t)m->fn)(i);
      }
      if (m->legacy_ret == SP_BM_RET_NIL) {   /* a C void function: wasm checks the signature at the call */
        if (m->recv_bound) ((void (*)(void *, sp_int))(uintptr_t)m->fn)((void *)m->self, i);
        else ((void (*)(sp_int))(uintptr_t)m->fn)(i);
        return sp_box_nil();
      }
      if (m->recv_bound)
        return sp_bm_box_ret(m, ((sp_int (*)(void *, sp_int))(uintptr_t)m->fn)((void *)m->self, i));
      return sp_bm_box_ret(m, ((sp_int (*)(sp_int))(uintptr_t)m->fn)(i));
    }
    _sp_proc_poly_args[0] = sp_box_int(i);
    sp_int slots[1]; slots[0] = i;
    return sp_poly_callable_call(a, 1, slots);
  }
  /* nil, a Float and a boolean have no `[]` at all; only the Integer and
     String arms above are scalar receivers with one (#4485) */
  sp_poly_coll_chk(a, "[]");
  return sp_poly_arr_get(a, i);
}

/* A boxed Struct's member by an arbitrary key, as CRuby's rb_struct_pos
   reads it: a Symbol or a String names a member, anything else converts as
   an Integer offset (a Float truncated; nil, true, an Array... are the
   TypeError). A miss is NameError / IndexError for #[], nil for #dig. Answers
   0 when `recv` is no Struct (its #to_h is no member table). */
void sp_struct_key_miss(sp_RbVal key, sp_int nmembers, int dig);
int sp_poly_struct_member(sp_RbVal recv, sp_RbVal idx, int dig, sp_RbVal *out) {
  if (!(recv.tag == SP_TAG_OBJ && recv.cls_id >= 0 && recv.v.p && sp_obj_to_h_fn)) return 0;
  SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(idx);
  sp_RbVal hh = sp_obj_to_h_fn(recv);
  if (!(hh.tag == SP_TAG_OBJ && hh.cls_id == SP_BUILTIN_SYM_POLY_HASH)) return 0;
  sp_SymPolyHash *sh = (sp_SymPolyHash *)hh.v.p;
  if (idx.tag == SP_TAG_FLT) idx = sp_box_int(sp_float_arg_i(idx.v.f));
  if (idx.tag == SP_TAG_SYM || sp_rbval_is_string(idx)) {
    const char *nm = idx.tag == SP_TAG_SYM ? NULL : sp_rbval_string_bytes(idx);
    sp_sym k = idx.tag == SP_TAG_SYM ? (sp_sym)idx.v.i : sp_sym_intern(nm ? nm : "");
    sp_int si = sp_SymPolyHash_find_slot(sh, k);
    if (si >= 0) { *out = sh->vals[si]; return 1; }
  }
  else if (idx.tag == SP_TAG_INT) {
    sp_int n = sh->len, k = idx.v.i < 0 ? n + idx.v.i : idx.v.i;
    if (k >= 0 && k < n) { *out = sh->vals[sh->order[k]]; return 1; }
  }
  sp_struct_key_miss(idx, sh->len, dig);
  *out = sp_box_nil();
  return 1;
}

/* The same miss for a typed Struct's read or write by a key no member
   matched (`key` as written, a Float already cut to its Integer): raises
   as #[] / #[]= do; for #dig (`dig`) only a key that is no name and no
   Integer raises, and a miss returns for its nil. */
void sp_struct_key_miss(sp_RbVal key, sp_int nmembers, int dig) {
  if (key.tag == SP_TAG_NIL) sp_raise_nil_to_int(0);
  if (key.tag == SP_TAG_BIGINT) sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
  if (key.tag == SP_TAG_SYM || sp_rbval_is_string(key)) {
    if (dig) return;
    const char *nm = key.tag == SP_TAG_SYM ? sp_sym_to_s((sp_sym)key.v.i) : sp_rbval_string_bytes(key);
    sp_raise_cls("NameError", sp_sprintf("no member '%s' in struct", nm ? nm : ""));
  }
  if (key.tag != SP_TAG_INT)
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Integer", sp_convert_src_name(key)));
  if (dig) return;
  if (key.v.i < INT32_MIN || key.v.i > INT32_MAX)
    sp_raise_cls("RangeError", sp_sprintf("integer %lld too %s to convert to 'int'", (long long)key.v.i,
                                          key.v.i < 0 ? "small" : "big"));
  sp_raise_cls("IndexError", sp_sprintf("offset %lld too %s for struct(size:%lld)", (long long)key.v.i,
                                        key.v.i < 0 ? "small" : "large", (long long)nmembers));
}

sp_RbVal sp_poly_index_poly(sp_RbVal recv, sp_RbVal idx) {
  if (sp_poly_is_warning(recv)) return sp_box_bool(sp_warning_aref(sp_warning_cat_name(idx)));
  if (recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_THREAD) {
    SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(idx);
    return sp_Thread_tls_get((sp_thread *)recv.v.p, sp_thread_local_key(idx));
  }
  /* a curried Proc applies its [] argument whatever the key kind -- claimed
     here, before the key-typed dispatch below coerces it to an index */
  if (recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_CURRY)
    return sp_curry_call_poly((sp_Curry *)recv.v.p, 1, &idx);
  /* a Proc's or a Method's [] is a call, and its argument of any kind (a
     shared String handle, nil, an Integer) is the one argument: the
     key-typed arms below would take it for an index (#6179). A Proc keeps
     the argument in a parameter nothing roots, so it is held for the Proc. */
  if (sp_poly_is_call_aref(recv))
    return recv.cls_id == SP_BUILTIN_PROC ? sp_poly_call_aref_held(recv, idx)
                                          : sp_poly_call_aref(recv, idx);
  /* a Float Range indexes an Array, a String or a Symbol as the Integer
     Range of its to_int ends */
  if (SP_UNLIKELY(sp_poly_is_frange(idx)) &&
      (sp_rbval_is_string(recv) || recv.tag == SP_TAG_SYM ||
       (recv.tag == SP_TAG_OBJ && sp_poly_is_array_kind(recv.cls_id))))
    return sp_poly_index_poly(recv, sp_poly_frange_ix(idx));
  /* an Integer index into an array is the common read, and it matches nothing
     below until the very last line (array kinds are builtin, so the Struct arm
     with its cls_id >= 0 test cannot claim it) */
  if (idx.tag == SP_TAG_INT && recv.tag == SP_TAG_OBJ && sp_poly_is_array_kind(recv.cls_id))
    return sp_poly_arr_get_hash(recv, idx.v.i);
  /* nil is no array index: CRuby's TypeError, not element 0 */
  if (idx.tag == SP_TAG_NIL && recv.tag == SP_TAG_OBJ && sp_poly_is_array_kind(recv.cls_id))
    sp_raise_cls("TypeError", "no implicit conversion from nil to integer");
  /* ...nor a String's or a Symbol's: the index arms below read it as 0 */
  if (idx.tag == SP_TAG_NIL && (sp_rbval_is_string(recv) || recv.tag == SP_TAG_SYM))
    sp_raise_cls("TypeError", "no implicit conversion from nil to integer");
  /* an ArithmeticSequence selects every step-th element of its span */
  if (idx.tag == SP_TAG_OBJ && idx.cls_id == SP_BUILTIN_ENUMERATOR && idx.v.p &&
      ((sp_Enumerator *)idx.v.p)->is_aseq && recv.tag == SP_TAG_OBJ && sp_poly_is_array_kind(recv.cls_id))
    return sp_poly_arr_aseq(recv, idx);
  if (recv.tag == SP_TAG_OBJ && sp_poly_is_array_kind(recv.cls_id) && idx.tag != SP_TAG_BIGINT &&
      !(idx.tag == SP_TAG_OBJ && idx.cls_id == SP_BUILTIN_RANGE)) {
    if (idx.tag == SP_TAG_FLT) sp_float_arg_check(idx.v.f);
    if (idx.tag == SP_TAG_FLT) return sp_poly_arr_get_hash(recv, (sp_int)idx.v.f);
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Integer", sp_poly_class_name(idx)));
  }
  /* heterogeneous-key hash: any key kind (incl. Method) looks up directly. */
  if (recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_POLY_POLY_HASH)
    return sp_PolyPolyHash_get((sp_PolyPolyHash *)recv.v.p, idx);
  /* a user object's own [] (`r[k] ||= v` on a boxed r reads through here) */
  if (SP_UNLIKELY(sp_poly_is_user_obj(recv))) {
    sp_RbVal _u;
    if (sp_poly_user_cmp("[]", recv, idx, &_u)) return _u;
    /* ...and one that has none is CRuby's NoMethodError, which `r[k] ||= v`
       raises before it stores: the reads below answered nil, and the store
       ran. A Struct's or a Data's members are read below. */
    if (!(sp_obj_to_h_fn && sp_obj_to_h_fn(recv).tag == SP_TAG_OBJ))
      sp_raise_nomethod(sp_nomethod_msg("[]", recv));
  }
  { sp_RbVal r; if (sp_poly_struct_member(recv, idx, 0, &r)) return r; }
  /* A shared String key reads as its live value. The callable, object and
     heterogeneous Hash arms above keep the original argument; the typed
     String-keyed arms below need its bytes. */

  if (sp_rbval_is_string(idx)) return sp_poly_get_str(recv, sp_rbval_string_bytes(idx));
  if (idx.tag == SP_TAG_SYM) return sp_poly_get_sym(recv, (sp_sym)idx.v.i);
  /* a Range index on a poly STRING is a substring (String#[Range]); without
     this a Range fell through as i=0 and returned char 0 (#3175). */
  if (idx.tag == SP_TAG_OBJ && idx.cls_id == SP_BUILTIN_RANGE && sp_rbval_is_string(recv)) {
    sp_Range rgx = sp_range_ix(*(sp_Range *)idx.v.p), *rg = &rgx;
    return sp_box_str_new(sp_str_sub_range_r(sp_rbval_string_bytes(recv) ? sp_rbval_string_bytes(recv) : sp_str_empty,
                                         sp_range_first_from(*rg), rg->last, (int)rg->excl));
  }
  /* A Symbol answers a Range the way its NAME does, because Symbol#[] is
     String#[] on #to_s: `:symbol[0..2]` is "sym". Only the String and the
     array kinds took a Range here, so a symbol receiver fell past every arm
     to the trailing nil -- the same lost value #4769 fixed for the
     two-argument `:symbol[0, 3]`. Out of range is nil, exactly as it is for
     the String the symbol names. */
  if (idx.tag == SP_TAG_OBJ && idx.cls_id == SP_BUILTIN_RANGE && recv.tag == SP_TAG_SYM) {
    sp_Range rgx = sp_range_ix(*(sp_Range *)idx.v.p), *rg = &rgx;
    return sp_box_str_new(sp_str_sub_range_r(sp_sym_to_s((sp_sym)recv.v.i),
                                         sp_range_first_from(*rg), rg->last, (int)rg->excl));
  }
  /* A Regexp index on a poly String or Symbol is its first match, or nil,
     setting $~ as the typed s[/re/] does; it fell through as i=0 and
     answered the first character, matched or not. */
  if (idx.tag == SP_TAG_OBJ && idx.cls_id == SP_BUILTIN_REGEX && idx.v.p &&
      (sp_rbval_is_string(recv) || recv.tag == SP_TAG_SYM)) {
    const char *s = recv.tag == SP_TAG_SYM ? sp_sym_to_s((sp_sym)recv.v.i)
                                           : (sp_rbval_string_bytes(recv) ? sp_rbval_string_bytes(recv) : sp_str_empty);
    return sp_box_nullable_str(sp_re_match((mrb_regexp_pattern *)idx.v.p, s) >= 0 ? sp_re_match_str : NULL);
  }
  /* the same for a poly ARRAY: a sub-array, not element 0 (#3464) */
  if (idx.tag == SP_TAG_OBJ && idx.cls_id == SP_BUILTIN_RANGE &&
      recv.tag == SP_TAG_OBJ && sp_poly_is_array_kind(recv.cls_id))
    return sp_poly_arr_range(recv, *(sp_Range *)idx.v.p);
  /* ...and for a MatchData, the Array of the groups the Range selects, as
     the typed m[range] answers: it fell to the group read below, which took
     the Range for index 0 and answered the whole match */
  if (idx.tag == SP_TAG_OBJ && idx.cls_id == SP_BUILTIN_RANGE && idx.v.p &&
      recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_MATCHDATA && recv.v.p) {
    sp_Range rg = sp_range_ix(*(sp_Range *)idx.v.p);
    sp_PolyArray *r = sp_MatchData_aref_range((sp_MatchData *)recv.v.p, rg.first, rg.last, (int)rg.excl);
    return r ? sp_box_poly_array(r) : sp_box_nil();
  }
  /* Integer#[range]: the bit field the range names. lo..hi is hi-lo+1 bits
     from lo (an exclusive end one fewer), an endless range is everything
     above lo, and a beginless one is CRuby's ArgumentError -- the field below
     bit 0 has no end. The typed arms have answered this all along; a boxed
     receiver matched nothing here and left by the trailing hash read, so
     `b[..3]` was 1 where it should raise and `b[0..3]` was a wrong number. */
  if (idx.tag == SP_TAG_OBJ && idx.cls_id == SP_BUILTIN_RANGE && idx.v.p &&
      (recv.tag == SP_TAG_INT || recv.tag == SP_TAG_BIGINT)) {
    sp_Range rg = sp_range_ix(*(sp_Range *)idx.v.p);
    if (rg.nobeg)
      sp_raise_cls("ArgumentError",
                   "The beginless range for Integer#[] results in infinity");
    { sp_int lo = rg.first;
      sp_int len = sp_range_bit_width(rg, lo);
      if (recv.tag == SP_TAG_INT) return sp_box_int(sp_int_bit_range(recv.v.i, lo, len));
      /* a Bignum has no word to shift: read the field a bit at a time, which
         is at most 64 of them and only on this cold path */
      { sp_int out = 0, n = len < 0 ? 64 : len;
        for (sp_int k = 0; k < n; k++)
          if (sp_poly_int_bit(recv, lo + k)) out |= (sp_int)((uint64_t)1 << k);
        return sp_box_int(out); } }
  }
  /* a Float index into a boxed Struct (or another object read by member
     index) is cut to the Integer it converts to, as a typed read cuts it */
  if (idx.tag == SP_TAG_FLT && recv.tag == SP_TAG_OBJ && recv.cls_id >= 0 && sp_obj_to_h_fn)
    sp_float_arg_check(idx.v.f);
  if (idx.tag == SP_TAG_FLT && recv.tag == SP_TAG_OBJ && recv.cls_id >= 0 && sp_obj_to_h_fn &&
      idx.v.f > -2147483649.0 && idx.v.f < 2147483648.0)
    idx = sp_box_int((sp_int)idx.v.f);
  sp_int i = (idx.tag == SP_TAG_INT) ? idx.v.i : 0;
  /* Struct#[n] is the nth MEMBER, in declaration order -- the order #to_h
     preserves -- not an array index (#3369). */
  if (idx.tag == SP_TAG_INT && recv.tag == SP_TAG_OBJ && recv.cls_id >= 0 && sp_obj_to_h_fn) {
    sp_RbVal hh = sp_obj_to_h_fn(recv);
    if (hh.tag == SP_TAG_OBJ && hh.cls_id == SP_BUILTIN_SYM_POLY_HASH) {
      sp_SymPolyHash *sh = (sp_SymPolyHash *)hh.v.p;
      sp_int n = sh->len;
      sp_int k = i < 0 ? n + i : i;
      if (k < 0 || k >= n) return sp_box_nil();
      return sh->vals[sh->order[k]];
    }
  }
  /* An Integer key is an Integer key. The generic read below takes a bare
     sp_int and, for a symbol- or string-keyed hash, reads it as that kind's
     key -- so `h[0]` on `{a: 1}` came back as whatever symbol 0 happens to be
     rather than nil (#3509). Those storages cannot hold an Integer key at all,
     so the answer is the Hash's default; the two that can look it up. */
  if (idx.tag == SP_TAG_INT && recv.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(recv.cls_id)) {
    /* a miss answers the hash's default, nil for a plain hash (#5544) */
    if (recv.cls_id == SP_BUILTIN_INT_INT_HASH) {
      return sp_box_oint(sp_IntIntHash_oget((sp_IntIntHash *)recv.v.p, i));
    }
    if (recv.cls_id == SP_BUILTIN_INT_STR_HASH)
      return SP_SEBOX(sp_IntStrHash_get_e((sp_IntStrHash *)recv.v.p, i));
    return sp_poly_hash_foreign_miss(recv, idx);
  }
  /* Integer#[]: one bit of the receiver, a Bignum's included (#4665) */
  if (idx.tag == SP_TAG_FLT && (recv.tag == SP_TAG_INT || recv.tag == SP_TAG_BIGINT))
    return sp_box_int(sp_poly_int_bit(recv, recv.tag == SP_TAG_BIGINT
                       ? sp_float_arg_i(idx.v.f) : sp_poly_bit_index_arg(idx)));
  if (idx.tag == SP_TAG_INT && (recv.tag == SP_TAG_INT || recv.tag == SP_TAG_BIGINT))
    return sp_box_int(sp_poly_int_bit(recv, idx.v.i));
  /* ...at a Bignum index: below bit 0 is 0, and past every bit the
     receiver's sign, where the index fell to 0 below and read bit 0 */
  if (idx.tag == SP_TAG_BIGINT && idx.v.p && (recv.tag == SP_TAG_INT || recv.tag == SP_TAG_BIGINT)) {
    if (sp_bigint_sign((sp_Bigint *)idx.v.p) < 0) return sp_box_int(0);
    return sp_box_int(recv.tag == SP_TAG_INT ? (recv.v.i < 0) : recv.v.p && sp_bigint_sign((sp_Bigint *)recv.v.p) < 0);
  }
  /* a Bignum index into an Array, a String or a Symbol is a C long it does
     not fit, CRuby's RangeError: it read element 0 */
  if (idx.tag == SP_TAG_BIGINT && ((recv.tag == SP_TAG_OBJ && sp_poly_is_array_kind(recv.cls_id)) ||
                                   sp_rbval_is_string(recv) || recv.tag == SP_TAG_SYM))
    sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
  /* any other kind of key (a Float, nil, an Array, ...) is no key of a String-,
     Symbol- or Integer-keyed Hash: a miss, not a read of key 0 */
  if (recv.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(recv.cls_id) &&
      recv.cls_id != SP_BUILTIN_POLY_POLY_HASH)
    return sp_poly_hash_foreign_miss(recv, idx);
  return sp_poly_arr_get_hash(recv, i);
}

static sp_RbVal sp_pph_remove_slot(sp_PolyPolyHash *h, sp_int idx, sp_int order_pos);

SP_NOINLINE sp_bool sp_PolyPolyHash_try_get_mutated(
    sp_PolyPolyHash *h, sp_RbVal k, sp_RbVal found_k, sp_RbVal found_v,
    sp_int hs, sp_int idx, sp_bool ident_before, sp_bool eq, sp_RbVal *out) {
  SP_GC_ROOT(h); SP_GC_ROOT_RBVAL(k);
  SP_GC_ROOT_RBVAL(found_k); SP_GC_ROOT_RBVAL(found_v);
  if (eq) {
    if (h->ident == ident_before && idx < h->cap && h->occ[idx] &&
        h->hs[idx] == hs && sp_rbval_raw_eq(h->keys[idx], found_k)) {
      *out = h->vals[idx];
      return TRUE;
    }
    for (sp_int m = 0; m < h->len; m++) {
      sp_int oi = h->order[m];
      if (sp_rbval_raw_eq(h->keys[oi], found_k)) {
        *out = h->vals[oi];
        return TRUE;
      }
    }
    *out = found_v;
    return TRUE;
  }
  if (h->len == 0) return FALSE;
  for (int attempt = 0; attempt < 64; attempt++) {
    if (SP_UNLIKELY(h->ident != ident_before)) {
      ident_before = h->ident;
      hs = sp_hash_slot(sp_pph_hash_key(h, k));
    }
    uint32_t gen = h->mod_gen;
    sp_int cur = (sp_int)(hs & h->mask);
    int restart = 0;
    while (h->occ[cur]) {
      if (h->hs[cur] == hs) {
        found_k = h->keys[cur];
        found_v = h->vals[cur];
        sp_bool meq = sp_pph_eql_key(h, found_k, k);
        if (SP_LIKELY(h->mod_gen == gen && h->ident == ident_before)) {
          if (meq) { *out = h->vals[cur]; return TRUE; }
        } else {
          if (meq) {
            if (h->ident == ident_before && cur < h->cap && h->occ[cur] &&
                h->hs[cur] == hs && sp_rbval_raw_eq(h->keys[cur], found_k)) {
              *out = h->vals[cur];
              return TRUE;
            }
            for (sp_int m = 0; m < h->len; m++) {
              sp_int oi = h->order[m];
              if (sp_rbval_raw_eq(h->keys[oi], found_k)) {
                *out = h->vals[oi];
                return TRUE;
              }
            }
            *out = found_v;
            return TRUE;
          }
          if (h->len == 0) return FALSE;
          restart = 1;
          break;
        }
      }
      cur = (cur + 1) & h->mask;
    }
    if (!restart) return FALSE;
  }
  return FALSE;
}

sp_RbVal sp_PolyPolyHash_delete_value(sp_PolyPolyHash *h, sp_RbVal k) {
  if (SP_UNLIKELY(!h)) sp_nil_recv("delete");
  SP_GC_ROOT(h); SP_GC_ROOT_RBVAL(k);
  sp_bool ident_before = h->ident;
  sp_int hs = sp_hash_slot(sp_pph_hash_key(h, k));
  sp_RbVal found_k = sp_box_nil();
  SP_GC_ROOT_RBVAL(found_k);
  for (int attempt = 0; attempt < 64; attempt++) {
    if (SP_UNLIKELY(h->ident != ident_before)) {
      ident_before = h->ident;
      hs = sp_hash_slot(sp_pph_hash_key(h, k));
    }
    uint32_t gen = h->mod_gen;
    sp_int idx = (sp_int)(hs & h->mask);
    int restart = 0;
    while (h->occ[idx]) {
      if (h->hs[idx] == hs) {
        found_k = h->keys[idx];
        sp_bool eq = sp_pph_eql_key(h, found_k, k);
        if (SP_LIKELY(h->mod_gen == gen && h->ident == ident_before)) {
          if (eq) return sp_pph_remove_slot(h, idx, -1);
        } else {
          if (eq) {
            if (h->ident == ident_before && idx < h->cap && h->occ[idx] &&
                h->hs[idx] == hs && sp_rbval_raw_eq(h->keys[idx], found_k)) {
              return sp_pph_remove_slot(h, idx, -1);
            }
            for (sp_int m = 0; m < h->len; m++) {
              sp_int oi = h->order[m];
              if (sp_rbval_raw_eq(h->keys[oi], found_k))
                return sp_pph_remove_slot(h, oi, m);
            }
            if (h->len == 0) return sp_box_nil();
            restart = 1;
            break;
          }
          if (h->len == 0) return sp_box_nil();
          restart = 1;
          break;
        }
      }
      idx = (idx + 1) & h->mask;
    }
    if (!restart) return sp_box_nil();
  }
  return sp_box_nil();
}

sp_RbVal sp_SymPolyHash_delete_value(sp_SymPolyHash *h, sp_sym k) {
  if (SP_UNLIKELY(!h)) sp_nil_recv("delete");
  sp_int idx = (sp_int)(((sp_int)k) & h->mask);
  while (h->keys[idx] >= 0) {
    if (h->keys[idx] == k) {
      sp_RbVal removed = h->vals[idx];
      sp_order_drop_int(h->order, h->len, k);
      h->keys[idx] = -1;
      h->vals[idx] = sp_box_nil();
      h->len--;
      sp_int j = (idx + 1) & h->mask;
      while (h->keys[j] >= 0) {
        sp_int nj = (sp_int)(((sp_int)h->keys[j]) & h->mask);
        if ((j > idx && (nj <= idx || nj > j)) || (j < idx && nj <= idx && nj > j)) {
          h->keys[idx] = h->keys[j];
          h->vals[idx] = h->vals[j];
          h->keys[j] = -1;
          h->vals[j] = sp_box_nil();
          idx = j;
        }
        j = (j + 1) & h->mask;
      }
      return removed;
    }
    idx = (idx + 1) & h->mask;
  }
  return sp_box_nil();
}

static sp_RbVal sp_StrStrHash_delete_value(sp_StrStrHash *h, const char *k) {
  if (SP_UNLIKELY(!h || !k)) return sp_box_nil();
  if (SP_UNLIKELY(((sp_gc_hdr *)((char *)h - sizeof(sp_gc_hdr)))->finalize != sp_StrStrHash_fin)) {
    /* ENV write-through or subclass finalizer: keep sp_StrStrHash_delete path. */
    SP_GC_ROOT(h); SP_GC_ROOT_STR(k);
    if (!sp_StrStrHash_has_key(h, k)) return sp_box_nil();
    sp_strelem e = sp_StrStrHash_get_e(h, k);
    SP_GC_ROOT(e);
    sp_StrStrHash_delete(h, k);
    return e ? SP_SEBOX(e) : sp_box_nil();
  }
  sp_int idx = (sp_int)(sp_str_hash(k) & h->mask);
  while (h->keys[idx]) {
    if (sp_str_probe_eq(h->keys[idx], k)) {
      sp_strelem removed = h->vals[idx];
      sp_order_drop_str(h->order, h->len, h->keys[idx]);
      h->keys[idx] = NULL;
      h->vals[idx] = NULL;
      h->len--;
      sp_int j = (idx + 1) & h->mask;
      while (h->keys[j]) {
        sp_int nj = (sp_int)(sp_str_hash(h->keys[j]) & h->mask);
        if ((j > idx && (nj <= idx || nj > j)) || (j < idx && nj <= idx && nj > j)) {
          h->keys[idx] = h->keys[j];
          h->vals[idx] = h->vals[j];
          h->keys[j] = NULL;
          h->vals[j] = NULL;
          idx = j;
        }
        j = (j + 1) & h->mask;
      }
      return removed ? SP_SEBOX(removed) : sp_box_nil();
    }
    idx = (idx + 1) & h->mask;
  }
  return sp_box_nil();
}

static sp_RbVal sp_IntStrHash_delete_value(sp_IntStrHash *h, sp_int k) {
  if (SP_UNLIKELY(!h)) return sp_box_nil();
  sp_int idx = _sp_istr_idx(h->mask, k);
  while (h->used[idx]) {
    if (h->keys[idx] == k) {
      sp_strelem removed = h->vals[idx];
      sp_order_drop_int(h->order, h->len, k);
      h->used[idx] = FALSE;
      h->vals[idx] = NULL;
      h->len--;
      sp_int j = (idx + 1) & h->mask;
      while (h->used[j]) {
        sp_int nj = _sp_istr_idx(h->mask, h->keys[j]);
        if ((j > idx && (nj <= idx || nj > j)) || (j < idx && nj <= idx && nj > j)) {
          h->keys[idx] = h->keys[j];
          h->vals[idx] = h->vals[j];
          h->used[idx] = TRUE;
          h->used[j] = FALSE;
          h->vals[j] = NULL;
          idx = j;
        }
        j = (j + 1) & h->mask;
      }
      return removed ? SP_SEBOX(removed) : sp_box_nil();
    }
    idx = (idx + 1) & h->mask;
  }
  return sp_box_nil();
}

sp_RbVal sp_poly_delete_key(sp_RbVal recv, sp_RbVal key) {
  sp_poly_hash_check_mutable(recv);
  if (recv.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(recv.cls_id)) {
    if (SP_UNLIKELY(!recv.v.p)) return sp_box_nil();
    switch (recv.cls_id) {
      case SP_BUILTIN_POLY_POLY_HASH:
        return sp_PolyPolyHash_delete_value((sp_PolyPolyHash *)recv.v.p, key);
      case SP_BUILTIN_STR_POLY_HASH: {
        if (!sp_rbval_is_string(key)) return sp_box_nil();
        const char *s = sp_rbval_string_bytes(key);
        return s ? sp_StrPolyHash_delete_value((sp_StrPolyHash *)recv.v.p, s) : sp_box_nil();
      }
      case SP_BUILTIN_STR_STR_HASH: {
        if (!sp_rbval_is_string(key)) return sp_box_nil();
        const char *s = sp_rbval_string_bytes(key);
        return s ? sp_StrStrHash_delete_value((sp_StrStrHash *)recv.v.p, s) : sp_box_nil();
      }
      case SP_BUILTIN_STR_INT_HASH: {
        if (!sp_rbval_is_string(key)) return sp_box_nil();
        const char *s = sp_rbval_string_bytes(key);
        return s ? sp_box_oint(sp_StrIntHash_delete_o((sp_StrIntHash *)recv.v.p, s)) : sp_box_nil();
      }
      case SP_BUILTIN_SYM_POLY_HASH:
        return key.tag == SP_TAG_SYM ? sp_SymPolyHash_delete_value((sp_SymPolyHash *)recv.v.p, (sp_sym)key.v.i) : sp_box_nil();
      case SP_BUILTIN_INT_STR_HASH:
        return key.tag == SP_TAG_INT ? sp_IntStrHash_delete_value((sp_IntStrHash *)recv.v.p, key.v.i) : sp_box_nil();
      case SP_BUILTIN_INT_INT_HASH:
        return key.tag == SP_TAG_INT ? sp_box_oint(sp_IntIntHash_delete_o((sp_IntIntHash *)recv.v.p, key.v.i)) : sp_box_nil();
      default: return sp_box_nil();
    }
  }
  if (recv.tag == SP_TAG_OBJ && recv.cls_id != SP_BUILTIN_POLY_ARRAY &&
      sp_poly_is_array_kind(recv.cls_id)) {
    /* A typed array has to be deleted from in place: sp_poly_to_poly_array
       COPIES one into a PolyArray, so the removal never reached the array the
       caller holds. */
    switch (recv.cls_id) {
      case SP_BUILTIN_INT_ARRAY: case SP_BUILTIN_SYM_ARRAY: {
        /* nil deletes the nil elements of an Integer array, and answers nil */
        if (recv.cls_id == SP_BUILTIN_INT_ARRAY && key.tag == SP_TAG_NIL) {
          sp_IntArray_delete_nil((sp_IntArray *)recv.v.p);
          return sp_box_nil();
        }
        /* a Float of an Integer's value is == it: `[1, 2].delete(1.0)`
           removes 1 and answers the element */
        if (recv.cls_id == SP_BUILTIN_INT_ARRAY && key.tag == SP_TAG_FLT &&
            key.v.f >= (sp_float)INTPTR_MIN && key.v.f < -(sp_float)INTPTR_MIN && key.v.f == (sp_float)(sp_int)key.v.f) {
          sp_oint r = sp_IntArray_delete_o((sp_IntArray *)recv.v.p, (sp_int)key.v.f);
          return r.nil ? sp_box_nil() : sp_box_int(r.v);
        }
        if (key.tag != (recv.cls_id == SP_BUILTIN_INT_ARRAY ? SP_TAG_INT : SP_TAG_SYM))
          return sp_box_nil();
        sp_oint r = sp_IntArray_delete_o((sp_IntArray *)recv.v.p, key.v.i);
        return r.nil ? sp_box_nil() : key;
      }
      case SP_BUILTIN_STR_ARRAY: {
        /* (a shared String's handle box is that String) */

        if (!sp_rbval_is_string(key)) return sp_box_nil();
        sp_strelem r = sp_StrArray_delete_e((sp_StrArray *)recv.v.p, (sp_strelem)key.v.p);
        return r ? SP_SEBOX(r) : sp_box_nil();
      }
      case SP_BUILTIN_FLT_ARRAY: {
        if (key.tag == SP_TAG_NIL) {
          sp_FloatArray_delete_nil((sp_FloatArray *)recv.v.p);
          return sp_box_nil();
        }
        if (key.tag != SP_TAG_FLT && key.tag != SP_TAG_INT) return sp_box_nil();
        return sp_box_ofloat(sp_FloatArray_delete_o((sp_FloatArray *)recv.v.p,
                                                    key.tag == SP_TAG_FLT ? key.v.f : (sp_float)key.v.i));  /* the element, not the key: -0.0 differs */
      }
      case SP_BUILTIN_PTR_ARRAY: {
        SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(key);
        sp_PolyArray *a = sp_PtrArray_to_poly((sp_PtrArray *)recv.v.p); SP_GC_ROOT(a);
        if (((sp_PtrArray *)recv.v.p)->frozen) { sp_poly_frozen_delete_scan(a, key, recv.v.p, SP_BUILTIN_PTR_ARRAY); return sp_box_nil(); }
        sp_int w = 0, found = 0;
        for (sp_int i = 0; i < a->len; i++) {
          if (sp_poly_rb_equal(a->data[i], key)) { found = 1; continue; }
          a->data[w++] = a->data[i];
        }
        a->len = w;
        if (found) sp_poly_arr_writeback(recv, a);
        return found ? key : sp_box_nil();
      }
      default: break;
    }
  }
  if (recv.tag == SP_TAG_OBJ && sp_poly_is_array_kind(recv.cls_id)) {
    sp_PolyArray *a = sp_poly_to_poly_array(recv);
    return a ? sp_PolyArray_delete(a, key) : sp_box_nil();
  }
  /* String#delete(chars): the same name on a string receiver, which reaches
     here whenever the value only turns out to be a string at run time. */
  if (sp_rbval_is_string(recv)) {
    sp_RbVal s = recv;
    const char *ks = sp_poly_arg_str_chk(key);
    return sp_box_str_new(sp_str_delete(sp_rbval_string_bytes(s) ? sp_rbval_string_bytes(s) : sp_str_empty, ks ? ks : sp_str_empty));
  }
  sp_raise_nomethod(sp_nomethod_msg("delete", recv));
  return sp_box_nil();
}

sp_bool sp_poly_eql(sp_RbVal a, sp_RbVal b) {
  if (sp_aseq_boxed_p(a) && sp_aseq_boxed_p(b)) return sp_aseq_eq((sp_Enumerator *)a.v.p, (sp_Enumerator *)b.v.p);
  /* Random inherits Object#eql?: only == compares generator state. */
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_RANDOM)
    return b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_RANDOM && a.v.p == b.v.p;
  int a_int = (a.tag == SP_TAG_INT || a.tag == SP_TAG_BIGINT);
  int b_int = (b.tag == SP_TAG_INT || b.tag == SP_TAG_BIGINT);
  if ((a_int && b.tag == SP_TAG_FLT) || (a.tag == SP_TAG_FLT && b_int)) return FALSE;
  /* a scalar is eql? to no object of a program's class: unlike Integer#== and String#==, eql? does not ask
     the operand's == (`1.eql?(x)` is false where x's == returns true for anything) */
  if (a.tag != SP_TAG_OBJ && b.tag == SP_TAG_OBJ && b.cls_id >= 0) return FALSE;
  /* eql? is == within one class: Rational(1, 1) is not eql? to 1, nor a
     Complex to a real (a small and a big Rational are both Rationals) */
  {
    int a_rat = a.tag == SP_TAG_OBJ && (a.cls_id == SP_BUILTIN_RATIONAL || a.cls_id == SP_BUILTIN_BIG_RATIONAL);
    int b_rat = b.tag == SP_TAG_OBJ && (b.cls_id == SP_BUILTIN_RATIONAL || b.cls_id == SP_BUILTIN_BIG_RATIONAL);
    int a_cx = a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_COMPLEX;
    int b_cx = b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_COMPLEX;
    if (a_rat != b_rat || a_cx != b_cx) return FALSE;
    /* Complex#eql? compares each part with eql?, so an Integer part is not
       eql? to the same Float part: Complex(1, 0) is == to Complex(1.0, 0)
       but not eql? to it (the typed eql? compares the part kinds too) */
    if (a_cx && a.v.p && b.v.p)
      return a.v.p == b.v.p || sp_complex_eql((sp_Complex *)a.v.p, (sp_Complex *)b.v.p);
  }
  /* Array#eql? answers false for anything that is not an Array: unlike ==, it
     does not defer to an operand that answers to_ary */
  if (a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id) &&
      !(b.tag == SP_TAG_OBJ && sp_poly_is_array_kind(b.cls_id))) return FALSE;
  /* Array#eql? and Hash#eql? recurse per element / value with eql? (not ==),
     so [1, 2] is not eql? to [1, 2.0], nor {a: 1} to {a: 1.0}, even though
     they are ==. */
  if (a.tag == SP_TAG_OBJ && b.tag == SP_TAG_OBJ &&
      ((sp_poly_is_array_kind(a.cls_id) && sp_poly_is_array_kind(b.cls_id)) ||
       (sp_poly_is_hash_kind(a.cls_id) && sp_poly_is_hash_kind(b.cls_id)))) {
    if (a.v.p == b.v.p) return TRUE;  /* same object: eql? to itself (O(1)) */
    sp_int n = sp_poly_length(a);
    if (n != sp_poly_length(b)) return FALSE;
    /* Same pair guard as ==, and the same kind of frame: both answer TRUE for a
       pair they are already inside, so a nest that mixes the two still ends. */
    if (sp_poly_recur_seen(SP_POLY_RECUR_EQ, a.v.p, b.v.p)) return TRUE;
    SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);  /* as sp_PolyArray_eq */
    int mark = sp_poly_recur_push(SP_POLY_RECUR_EQ, a.v.p, b.v.p);
    sp_bool r = TRUE;
    if (sp_poly_is_hash_kind(a.cls_id)) r = sp_poly_hash_eq_cross(a, b, TRUE);
    else for (sp_int i = 0; r && i < n; i++)
      r = sp_poly_rb_eql(sp_poly_arr_get(a, i), sp_poly_arr_get(b, i));
    sp_poly_recur_pop(mark);
    return r;
  }
  /* Two user objects of the same class: eql? (used by uniq / Set / Hash keys,
     unlike ==) honors a user-defined eql? via the cls_id hook. Identity is the
     default when the class defines none (the hook returns FALSE for such a
     cls_id, matching BasicObject#eql?). User class ids are non-negative; builtin
     value objects (Rational/Complex/Time/...) keep sp_poly_eq's own handling. */
  if (a.tag == SP_TAG_OBJ && b.tag == SP_TAG_OBJ && a.cls_id == b.cls_id &&
      a.cls_id >= 0) {
    if (a.v.p == b.v.p) return TRUE;
    if (sp_obj_eql_hook) {
      /* a Struct that holds itself reaches its own eql? through the hook */
      if (sp_poly_recur_seen(SP_POLY_RECUR_EQ, a.v.p, b.v.p)) return TRUE;
      int mark = sp_poly_recur_push(SP_POLY_RECUR_EQ, a.v.p, b.v.p);
      sp_bool r = sp_obj_eql_hook(a.cls_id, a.v.p, b.v.p);
      sp_poly_recur_pop(mark);
      return r;
    }
    /* No eql? hook (so no Struct/Data value key exists to need field-wise eql?):
       a user object's eql? is identity, NOT its `==`. Falling through to
       sp_poly_eq would pick up a class's user-defined `==` (which uniq / Set /
       Hash keys must not use), so a class defining only `==` would wrongly
       dedupe here (#2884). */
    return FALSE;
  }
  /* an Integer Range and a Float Range: an Integer begin is never eql? to a
     Float one, except when both are beginless with the same Float end */
  if (a.tag == SP_TAG_OBJ && b.tag == SP_TAG_OBJ && a.v.p && b.v.p) {
    if (a.cls_id == SP_BUILTIN_RANGE && b.cls_id == SP_BUILTIN_FLOAT_RANGE)
      return sp_range_frange_eql(*(sp_Range *)a.v.p, *(sp_FloatRange *)b.v.p);
    if (a.cls_id == SP_BUILTIN_FLOAT_RANGE && b.cls_id == SP_BUILTIN_RANGE)
      return sp_range_frange_eql(*(sp_Range *)b.v.p, *(sp_FloatRange *)a.v.p);
  }
  /* Range#eql? compares endpoints with eql?, so an Integer bound is not eql?
     to the same Float bound. A mixed literal like (0..1.0) is carried on the
     integer representation with its Float end marked (fe), which
     sp_range_eql compares, so two Integer Ranges compare by value; a String
     or Float Range compares by value through ==. */
  if (a.tag == SP_TAG_OBJ && b.tag == SP_TAG_OBJ &&
      a.cls_id == SP_BUILTIN_RANGE && b.cls_id == SP_BUILTIN_RANGE) {
    if (a.v.p == b.v.p) return TRUE;
    return a.v.p && b.v.p && sp_range_eql(*(sp_Range *)a.v.p, *(sp_Range *)b.v.p);
  }
  /* String#eql? of two String handles is their bytes; a subclass's own ==
     is not asked */
  if (a.tag == SP_TAG_OBJ && b.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_STRBUF && b.cls_id == SP_BUILTIN_STRBUF &&
      a.v.p && b.v.p) {
    sp_bool r;
    if (sp_str_sub_eql(a, b, &r)) return r;
    return sp_str_eq(sp_String_cstr((sp_String *)a.v.p), sp_String_cstr((sp_String *)b.v.p));
  }
  /* Hash#eql? with an operand that is no Hash: `operand.eql?(hash)` when the operand has a public #to_hash */
  if (a.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(a.cls_id) && sp_poly_is_user_obj(b) && b.v.p && sp_obj_conv_fn &&
      sp_obj_conv_fn((int)b.cls_id, b.v.p, 10, NULL)) {
    /* only the operand's own eql? decides; Object#eql? is identity, which a Hash is not */
    sp_bool h = FALSE;
    sp_RbVal u = sp_box_nil();
    if (sp_user_eql_hook) {
      SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
      u = sp_user_eql_hook("eql?", b, a, &h);
    }
    return h && sp_poly_truthy(u);
  }
  /* an object of a program's class against a value of another class: its own eql? where the class has one,
     else Object's, identity; not its ==, which a class may define alone */
  if (sp_poly_is_user_obj(a)) return sp_poly_eql_strict_obj(a, b);
  return sp_poly_eq(a, b);
}

sp_RbVal sp_poly_set_poly(sp_RbVal v, sp_RbVal key, sp_RbVal val) {
  if (sp_poly_is_warning(v)) { sp_warning_aset(sp_warning_cat_name(key), sp_poly_truthy(val)); return val; }
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_THREAD) {
    SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(key); SP_GC_ROOT_RBVAL(val);
    return sp_Thread_tls_set((sp_thread *)v.v.p, sp_thread_local_key(key), val);
  }
  sp_poly_coll_chk(v, "[]=");
  if (v.tag == SP_TAG_SYM) sp_raise_poly_nomethod("[]=", v);   /* as sp_poly_arr_set */
  /* String#[]= picks its form by the key (sp_poly_str_aset_key): the store
     below has no String arm, and a nil or Symbol key passed through as a
     write that never happened */
  if (sp_rbval_is_string(v)) { (void)sp_poly_str_aset_key(v, key, val); return val; }
  if (v.tag != SP_TAG_OBJ) return val;
  /* a user object's own []= */
  if (SP_UNLIKELY(sp_poly_is_user_obj(v) && sp_user_aset_hook)) {
    sp_bool h = FALSE;
    sp_user_aset_hook(v, key, val, &h);
    if (h) return val;
  }
  sp_poly_hash_check_mutable(v);
  /* Every array arm below wants an integer index. A Float converts through
     #to_int, and anything else is the TypeError the static path raises rather
     than a write to drop on the floor (#3926). */
  if (sp_poly_is_array_kind(v.cls_id)) {
    /* a frozen Array raises before the key converts, as CRuby's modify
       check comes first */
    if (sp_poly_frozen(v)) sp_raise_frozen_array_v(v);
    /* a Range index, held boxed: the splice over its span */
    if (key.tag == SP_TAG_OBJ && key.cls_id == SP_BUILTIN_RANGE) {
      (void)sp_poly_splice_range(v, *(sp_Range *)key.v.p, val);
      return val;
    }
    if (key.tag == SP_TAG_FLT) sp_float_arg_check(key.v.f);
    if (key.tag == SP_TAG_FLT) key = sp_box_int((sp_int)key.v.f);
    else if (key.tag != SP_TAG_INT)
      sp_raise_cls("TypeError", key.tag == SP_TAG_NIL
                   ? SPL("no implicit conversion from nil to integer")
                   : sp_sprintf("no implicit conversion of %s into Integer",
                                sp_poly_class_name(key)));
  }
  /* Typed Hashes read a String key's bytes; a heterogeneous Hash keeps the
     original key. */
  switch (v.cls_id) {
    case SP_BUILTIN_STR_POLY_HASH:
      if (sp_rbval_is_string(key)) sp_StrPolyHash_set((sp_StrPolyHash*)v.v.p, sp_rbval_string_bytes(key), val);
      else sp_poly_typed_hash_store_miss(key, val, "String", NULL);
      break;
    /* A typed hash holds one key kind and one value kind. A store of another
       kind used to fall through these arms silently: the analyzer had not
       widened the hash (a copy through dup, #4540), and the program went on
       with the entry missing. Say so instead. */
    case SP_BUILTIN_STR_STR_HASH:
      if (sp_rbval_is_string(key) && sp_rbval_is_string(val)) {
        SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(key);
        sp_StrStrHash_set_e((sp_StrStrHash*)v.v.p, sp_rbval_string_bytes(key), sp_poly_as_strbuf(val));
      }
      else sp_poly_typed_hash_store_miss(key, val, "String", "String");
      break;
    case SP_BUILTIN_STR_INT_HASH:
      if (sp_rbval_is_string(key) && val.tag == SP_TAG_INT)
        sp_StrIntHash_set((sp_StrIntHash*)v.v.p, sp_rbval_string_bytes(key), val.v.i);
      else if (sp_rbval_is_string(key) && val.tag == SP_TAG_NIL)   /* a nil value is kept (D3b-ii) */
        sp_StrIntHash_set_nil((sp_StrIntHash*)v.v.p, sp_rbval_string_bytes(key));
      else sp_poly_typed_hash_store_miss(key, val, "String", "Integer");
      break;
    case SP_BUILTIN_INT_INT_HASH:
      if (key.tag == SP_TAG_INT && val.tag == SP_TAG_INT)
        sp_IntIntHash_set((sp_IntIntHash*)v.v.p, key.v.i, val.v.i);
      else if (key.tag == SP_TAG_INT && val.tag == SP_TAG_NIL)   /* a nil value is kept (D3b-ii) */
        sp_IntIntHash_set_nil((sp_IntIntHash*)v.v.p, key.v.i);
      else sp_poly_typed_hash_store_miss(key, val, "Integer", "Integer");
      break;
    case SP_BUILTIN_INT_STR_HASH:
      if (key.tag == SP_TAG_INT && sp_rbval_is_string(val)) {
        SP_GC_ROOT_RBVAL(v);
        sp_IntStrHash_set_e((sp_IntStrHash*)v.v.p, key.v.i, sp_poly_as_strbuf(val));
      }
      else sp_poly_typed_hash_store_miss(key, val, "Integer", "String");
      break;
    case SP_BUILTIN_SYM_POLY_HASH:
      if (key.tag == SP_TAG_SYM) sp_SymPolyHash_set((sp_SymPolyHash*)v.v.p, (sp_sym)key.v.i, val);
      else sp_poly_typed_hash_store_miss(key, val, "Symbol", NULL);
      break;
    case SP_BUILTIN_INT_ARRAY:
      if (key.tag == SP_TAG_INT) sp_IntArray_oset((sp_IntArray*)v.v.p, key.v.i,
                                                   sp_poly_elem_i(val));
      break;
    case SP_BUILTIN_POLY_ARRAY:
      if (key.tag == SP_TAG_INT) sp_PolyArray_set((sp_PolyArray*)v.v.p, key.v.i, val);
      break;
    /* Str/Float arrays were missing here, so `grid[r][c] = v` on a boxed inner
       Str/Float array (a nested write reached through a poly index) silently
       dropped the assignment. */
    case SP_BUILTIN_STR_ARRAY:
      if (key.tag == SP_TAG_INT) sp_StrArray_set_e((sp_StrArray*)v.v.p, key.v.i,
                                                  sp_poly_elem_e(val));
      break;
    case SP_BUILTIN_FLT_ARRAY:
      if (key.tag == SP_TAG_INT) sp_FloatArray_oset((sp_FloatArray*)v.v.p, key.v.i,
                                                     sp_poly_elem_f(val));
      break;
    case SP_BUILTIN_PTR_ARRAY:
      if (key.tag == SP_TAG_INT) { sp_PtrArray *_pa = (sp_PtrArray*)v.v.p; sp_PtrArray_set_grow(_pa, key.v.i, sp_PtrArray_elem_unbox(_pa, val)); }
      break;
    case SP_BUILTIN_POLY_POLY_HASH: sp_PolyPolyHash_set((sp_PolyPolyHash*)v.v.p, key, val); break;
    /* an OpenStruct member named by a Symbol or a String; OpenStruct#[]=
       calls to_sym on anything else */
    case SP_BUILTIN_OPENSTRUCT:
      if (key.tag == SP_TAG_SYM) sp_OpenStruct_set((sp_OpenStruct*)v.v.p, (sp_sym)key.v.i, val);
      else if (sp_rbval_is_string(key)) return sp_poly_set_str(v, sp_rbval_string_bytes(key), val);
      else sp_raise_cls("NoMethodError", sp_sprintf("undefined method 'to_sym' for an instance of %s",
                                                    sp_poly_class_name(key)));
      break;
    default: sp_poly_aset_none_chk(v); break;
  }
  return val;
}

SP_NORETURN SP_COLD void sp_raise_nomethod_obj(const char *msg, sp_RbVal name, sp_RbVal recv, sp_PolyArray *a) {
  sp_Exception *e = sp_exc_new("NoMethodError", msg);
  e->xname = name;
  e->xkey = sp_box_poly_array(a);
  e->xrecv = recv;
  e->has_recv = 1;
  sp_raise_exc(e);
  SP_UNREACHABLE();   /* sp_raise_exc longjmps */
}

SP_NORETURN SP_COLD void sp_raise_super_nomethod(sp_Class cls, const char *name) {
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  sp_Exception *e = sp_exc_new("NoMethodError", NULL);
  SP_GC_ROOT(e);
  e->msg = sp_exc_msg_deferred;
  e->xname = sp_box_sym(sp_sym_intern(name));
  e->xkey = sp_box_poly_array(a);
  e->xrecv = sp_box_class(cls);
  e->has_recv = 1;
  sp_raise_exc(e);
  SP_UNREACHABLE();   /* sp_raise_exc longjmps */
}

SP_NORETURN SP_COLD void sp_raise_nomethod_va(int czset, void *cz, const char *msg, sp_RbVal name, sp_RbVal recv, sp_int n, va_list ap) {
  SP_GC_SAVE();
  SP_GC_ROOT_STR(msg);
  SP_GC_ROOT_RBVAL(name);
  SP_GC_ROOT_RBVAL(recv);
  sp_RbVal v[n > 0 ? n : 1];
  for (sp_int i = 0; i < n; i++) v[i] = va_arg(ap, sp_RbVal);
  for (sp_int i = 0; i < n; i++) _sp_gc_root_push((void **)((uintptr_t)&v[i] | (uintptr_t)1));
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (sp_int i = 0; i < n; i++) sp_PolyArray_push(a, v[i]);
  /* (a raise's explicit cause, staged once the operands ran: sp_raise_cls_cz) */
  if (czset) SP_CAUSE_STAGE(cz);
  sp_raise_nomethod_obj(msg, name, recv, a);
}

SP_NORETURN SP_COLD void sp_raise_nomethod_rest_c(int czset, void *cz, const char *msg, sp_RbVal name, sp_RbVal recv, sp_RbVal rest, sp_RbVal kw) {
  SP_GC_SAVE();
  SP_GC_ROOT_STR(msg);
  SP_GC_ROOT_RBVAL(name);
  SP_GC_ROOT_RBVAL(recv);
  SP_GC_ROOT_RBVAL(rest);
  SP_GC_ROOT_RBVAL(kw);
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  sp_PolyArray *r = sp_poly_to_poly_array(rest);
  SP_GC_ROOT(r);
  for (sp_int i = 0; r && i < r->len; i++) sp_PolyArray_push(a, r->data[i]);
  if (sp_poly_length(kw) > 0) sp_PolyArray_push(a, kw);
  if (czset) SP_CAUSE_STAGE(cz);
  sp_raise_nomethod_obj(msg, name, recv, a);
}

SP_NORETURN SP_COLD void sp_raise_poly(sp_RbVal v) {
  /* a String boxed as its shared handle is a String too: a RuntimeError
     whose message is that
     String, held as the handle (sp_exc_attach_msg), as `raise s` holds a
     variable's */
  if (sp_rbval_is_string(v)) {
    sp_String *h = (sp_String *)v.v.p;
#if defined(SP_EXC_ABORT) && !defined(SP_EXC_ABORT_REPORT)
    sp_raise_cls("RuntimeError", sp_String_cstr(h));   /* print and trap, as sp_raise_cls_handle */
#endif
    SP_GC_ROOT(h);
    sp_Exception *e = sp_exc_new_for_catch("RuntimeError", sp_exc_msg_given(sp_String_cstr(h)));
    SP_GC_ROOT(e);
    sp_exc_attach_msg((void *)e, (void *)h);
    sp_raise_exc((volatile sp_Exception *)e);
  }
  if (v.tag == SP_TAG_OBJ && v.v.p) {
    /* A carried exception object re-raises as itself. The base
     * sp_Exception uses cls_id SP_BUILTIN_EXCEPTION; a user subclass
     * has a positive cls_id registered in sp_exc_subclass_ids. Both
     * shapes are re-raised here. Any other boxed object (a non-exception
     * user class) would have a different struct layout -- reading
     * the sp_Exception prefix at this offset is undefined and segfaults
     * under clang's aggressive stack hoisting (#XXXX). */
    if (v.cls_id == SP_BUILTIN_EXCEPTION)
      sp_raise_exc((volatile sp_Exception *)v.v.p);
    else if (sp_is_exc_subclass_cls(v.cls_id))
      sp_raise_exc((volatile sp_Exception *)v.v.p);
  }
  /* A Class VALUE naming an exception class raises that class, exactly as the
     constant does: `k = App::Failed; raise k` and `[A, B].each { |k| raise k }`
     are the same raise as `raise App::Failed`. Only the literal-constant form
     was recognized, so reaching the class through a variable answered TypeError.
     The empty message is what the literal form emits too; sp_raise_cls fills in
     the class name, which is what CRuby uses as the message. */
  if (v.tag == SP_TAG_CLASS) {
    const char *cn = sp_class_val_name(v);
    /* Must be a KNOWN exception class. sp_exc_cls_matches(x, "Exception") is
       not the test: a name with no recorded parent is assumed to be a user
       exception rooted at Exception (the open-namespace rule Errno:: relies
       on), so it would answer yes for String and raise it. Ask for a parent
       instead, which only a registered exception class has. */
    if (cn && *cn && (!strcmp(cn, "Exception") ||
                      (sp_user_exc_parent_fn && sp_user_exc_parent_fn(cn)) ||
                      sp_exc_parent_of_name(cn))) {
      /* the SystemCallError family's message is its errno text */
      if (sp_syserr_kind(cn, NULL) != SP_SYSERR_NONE)
        sp_raise_cls(cn, sp_syserr_build(cn, 0, NULL)->msg);
      /* no message: #message answers the class's name when it is asked, which
         for an unnamed Class.new class is not the name it raises under */
      sp_raise_cls(cn, sp_str_empty);
    }
  }
  sp_raise_operand_type("exception class/object expected");
}

SP_NORETURN SP_COLD void sp_raise_poly_msg(sp_RbVal v, sp_RbVal m) {
  const char *msg = m.tag == SP_TAG_NIL ? NULL
                  : sp_exc_msg_given(sp_rbval_is_string(m) ? sp_rbval_string_bytes(m) : sp_poly_to_s(m));
  if (v.tag == SP_TAG_OBJ && v.v.p &&
      (v.cls_id == SP_BUILTIN_EXCEPTION || sp_is_exc_subclass_cls(v.cls_id))) {
    /* a nil message runs exception(nil), which clears the message */
    if (!msg) sp_raise_exc((volatile sp_Exception *)sp_exc_exception((sp_Exception *)v.v.p, NULL));
    sp_raise_exc((volatile sp_Exception *)sp_exc_exception((sp_Exception *)v.v.p, msg));
  }
  if (v.tag == SP_TAG_CLASS) {
    const char *cn = sp_class_val_name(v);
    if (cn && *cn && (!strcmp(cn, "Exception") ||
                      (sp_user_exc_parent_fn && sp_user_exc_parent_fn(cn)) ||
                      sp_exc_parent_of_name(cn))) {
      /* SignalException resolves the signal name, as the static
         `raise SignalException, "INT"` does (#3074): "SIGINT", signo 2 */
      if (!strcmp(cn, "SignalException")) sp_raise_exc(sp_signal_exc_new(m));
      if (sp_syserr_kind(cn, NULL) != SP_SYSERR_NONE) {
        sp_Exception *se = sp_syserr_build(cn, 1, &m);
        /* a builtin raises as built (SystemCallError, 2 is an Errno::ENOENT);
           a class of the program by name and message, as its struct may be
           larger than the one built here */
        if (!(sp_user_exc_parent_fn && sp_user_exc_parent_fn(cn))) sp_raise_exc(se);
        sp_raise_cls(cn, se->msg);
      }
      sp_raise_cls(cn, msg ? msg : sp_str_empty);
    }
  }
  sp_raise_operand_type("exception class/object expected");
}

SP_NORETURN SP_COLD void sp_raise_poly_msg_h(sp_RbVal v, sp_RbVal m) {
  /* an exception object: the copy exception(m) makes keeps the handle too */
  if (m.tag == SP_TAG_OBJ && m.cls_id == SP_BUILTIN_STRBUF && m.v.p && v.tag == SP_TAG_OBJ && v.v.p &&
      (v.cls_id == SP_BUILTIN_EXCEPTION || sp_is_exc_subclass_cls(v.cls_id))) {
    sp_String *h = (sp_String *)m.v.p;
    SP_GC_ROOT(h);
    sp_raise_exc((sp_Exception *)sp_exc_attach_msg(
      sp_exc_exception((sp_Exception *)v.v.p, sp_exc_msg_given(sp_strbuf_read(h))), h));
  }
  if (m.tag == SP_TAG_OBJ && m.cls_id == SP_BUILTIN_STRBUF && m.v.p && v.tag == SP_TAG_CLASS) {
    const char *cn = sp_class_val_name(v);
    if (cn && *cn && strcmp(cn, "SignalException") != 0 && sp_syserr_kind(cn, NULL) == SP_SYSERR_NONE &&
        (!strcmp(cn, "Exception") || (sp_user_exc_parent_fn && sp_user_exc_parent_fn(cn)) ||
         sp_exc_parent_of_name(cn))) {
      sp_String *h = (sp_String *)m.v.p;
#if defined(SP_EXC_ABORT) && !defined(SP_EXC_ABORT_REPORT)
      sp_raise_cls(cn, sp_strbuf_read(h));   /* print and trap, as sp_raise_cls_handle */
#endif
      SP_GC_ROOT(h);
      sp_raise_exc((sp_Exception *)sp_exc_attach_msg(
        sp_exc_new_for_catch(cn, sp_exc_msg_given(sp_strbuf_read(h))), h));
    }
  }
  sp_raise_poly_msg(v, m);
}

SP_NORETURN SP_COLD void sp_raise_poly_msg_h_cz(void *cz, sp_RbVal v, sp_RbVal m) {
  /* What sp_raise_poly_msg runs before its raise runs here, before the
     cause is staged: the message's own to_s (which may rescue a raise of
     its own), and the signal name SignalException looks up (an unknown one
     is an ArgumentError, which does not take the cause). */
  SP_GC_ROOT_RBVAL(v);
  SP_GC_ROOT_RBVAL(m);
  /* the SystemCallError family builds from the operand itself (a lone
     Integer is the errno: SystemCallError, 2 is an Errno::ENOENT), so it is
     built here as sp_raise_poly_msg builds it, before the cause */
  if (v.tag == SP_TAG_CLASS) {
    const char *cn = sp_class_val_name(v);
    if (cn && *cn && sp_syserr_kind(cn, NULL) != SP_SYSERR_NONE &&
        ((sp_user_exc_parent_fn && sp_user_exc_parent_fn(cn)) || sp_exc_parent_of_name(cn))) {
      sp_Exception *se = sp_syserr_build(cn, 1, &m);
      SP_GC_ROOT(se);
      SP_CAUSE_STAGE(cz);
      if (!(sp_user_exc_parent_fn && sp_user_exc_parent_fn(cn))) sp_raise_exc(se);
      sp_raise_cls(cn, se->msg);
    }
  }
  if (m.tag != SP_TAG_NIL && !sp_rbval_is_string(m)) m = sp_poly_to_s_box(m);
  if (v.tag == SP_TAG_CLASS) {
    const char *cn = sp_class_val_name(v);
    if (cn && !strcmp(cn, "SignalException")) {
      sp_Exception *e = sp_signal_exc_new(m);
      SP_GC_ROOT(e);
      SP_CAUSE_STAGE(cz); sp_raise_exc(e); SP_UNREACHABLE();
    }
  }
  SP_CAUSE_STAGE(cz); sp_raise_poly_msg_h(v, m);
}

/* count, count(x) and sum on a boxed IO read its lines one at a time, as
   its each_line does, and store only the running result */
sp_int sp_io_lines_count(sp_File *io, int has_x, sp_RbVal x) {SP_GC_ROOT(io); SP_GC_ROOT_RBVAL(x);
  const char *line = NULL; SP_GC_ROOT_STR(line);
  sp_int n = 0;
  while ((line = sp_File_gets_sep(io, sp_rs_default(), 0, 0)) != NULL)
    if (!has_x || sp_poly_rb_equal(sp_box_str_new(line), x)) n++;
  return n;
}

sp_PolyArray *sp_enum_items_from(sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);   /* the hash arm allocates before reading v again */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OBJ_RANGE && v.v.p)
    return SP_ORANGE_WALK((const sp_ObjRange *)v.v.p);
  if (v.tag == SP_TAG_OBJ) {
    void *p = v.v.p;
    switch (v.cls_id) {
      case SP_BUILTIN_INT_ARRAY:  return sp_IntArray_to_poly((sp_IntArray *)p);
      case SP_BUILTIN_STR_ARRAY:  return sp_StrArray_to_poly_fmt((sp_StrArray *)p);
      case SP_BUILTIN_PTR_ARRAY:  return sp_PtrArray_to_poly((sp_PtrArray *)p);
      case SP_BUILTIN_POLY_ARRAY: {
        sp_PolyArray *a = (sp_PolyArray *)p;
        if (!a || a->len == 0) return sp_PolyArray_new();
        sp_PolyArray *r = sp_PolyArray_new_cap(a->len);
        memcpy(r->data, a->data, sizeof(sp_RbVal) * (size_t)a->len);
        r->len = a->len;
        sp_gc_wb((void *)r);
        return r;
      }
      case SP_BUILTIN_FLT_ARRAY: {
        sp_FloatArray *a = (sp_FloatArray *)p;
        if (!a || a->len == 0) return sp_PolyArray_new();
        sp_PolyArray *r = sp_PolyArray_new_cap(a->len);
        if (SP_UNLIKELY(a->nilbits != NULL)) {
          for (sp_int i = 0; i < a->len; i++) r->data[i] = sp_FloatArray_box_elem(a, i);
        } else {
          for (sp_int i = 0; i < a->len; i++) r->data[i] = sp_box_float(a->data[i]);
        }
        r->len = a->len;
        sp_gc_wb((void *)r);
        return r;
      }
      case SP_BUILTIN_SYM_ARRAY: {
        sp_IntArray *a = (sp_IntArray *)p;
        if (!a || a->len == 0) return sp_PolyArray_new();
        sp_PolyArray *r = sp_PolyArray_new_cap(a->len);
        const sp_int *d = a->data + a->start;
        for (sp_int i = 0; i < a->len; i++) r->data[i] = sp_box_sym((sp_sym)d[i]);
        r->len = a->len;
        sp_gc_wb((void *)r);
        return r;
      }
      /* an int range iterates its members; keeps the range itself printable
         as the enumerator's #inspect source */
      case SP_BUILTIN_RANGE: { sp_Range *rg = (sp_Range *)p; sp_IntArray *ia = sp_range_to_ia(*rg); SP_GC_ROOT(ia); return sp_IntArray_to_poly(ia); }
      /* a string range iterates its members too (#3619) */
      case SP_BUILTIN_STR_RANGE: return sp_srange_items_poly(sp_srange_value(p));
      /* A hash iterates as its [key, value] pairs, in insertion order --
         sp_poly_each_elem builds the i-th pair for any of the variants. Each
         freshly built pair is rooted across the store, whose array-grow may
         trigger a collection. */
      case SP_BUILTIN_STR_INT_HASH: case SP_BUILTIN_STR_STR_HASH:
      case SP_BUILTIN_INT_STR_HASH: case SP_BUILTIN_STR_POLY_HASH:
      case SP_BUILTIN_SYM_POLY_HASH: case SP_BUILTIN_POLY_POLY_HASH:
      case SP_BUILTIN_INT_INT_HASH: {
        sp_int n = sp_poly_length(v);
        if (n <= 0) return sp_PolyArray_new();
        sp_PolyArray *r = sp_PolyArray_new_cap(n); SP_GC_ROOT(r);
        for (sp_int i = 0; i < n; i++) {
          sp_RbVal pair = sp_poly_each_elem(v, i);
          r->data[i] = pair;
          r->len = i + 1;
          sp_gc_wb((void *)r);
        }
        return r;
      }
    }
    /* An Enumerator read out of a container drains to its items, as
       sp_poly_to_a_arr does; it fell to the empty array below, so a blockless
       each or reverse_each over one yielded nothing. */
    if (v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p) return sp_enum_to_a_boxed(v);
    /* and a boxed IO to its remaining lines, as its each_line walks them */
    if (sp_poly_io_lines_p(v)) return sp_enum_to_a_boxed(sp_poly_io_as_lines(v));
    /* A user object materializes through its own #to_a (or the __enum_to_a
       synthesized for an Enumerable that defines #each), the way sp_poly_arr_recv
       already does. Without the arm every such object fell to the empty array
       below, so an external enumerator over one yielded nothing (#4022). */
    if (v.cls_id >= 0) {
      sp_RbVal a = sp_obj_walk_a(v);
      /* A #to_a answer that already is a poly array is copied through the
         poly-array arm above rather than handed back as is: a user's own
         #to_a may answer the array it keeps, and the reverse_each constructor
         reverses the items it is handed in place. A typed array converts to
         a fresh poly array as before. */
      if (a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id))
        return a.cls_id == SP_BUILTIN_POLY_ARRAY ? sp_enum_items_from(a) : sp_poly_to_poly_array(a);
    }
  }
  return sp_PolyArray_new();
}

sp_PolyPolyHash *sp_poly_deconstruct_keys(sp_RbVal v, sp_RbVal keys) {
  /* MatchData#deconstruct_keys: delegate to sp_md_deconstruct_keys so nil,
     Symbol-Array filtering, excess-key empty hash, and TypeErrors match. */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_MATCHDATA && v.v.p) {
    SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(keys);
    sp_SymPolyHash *mh = sp_md_deconstruct_keys((sp_MatchData *)v.v.p, keys);
    SP_GC_ROOT(mh);
    sp_PolyPolyHash *mout = sp_PolyPolyHash_new(); SP_GC_ROOT(mout);
    for (sp_int i = 0; i < mh->len; i++)
      sp_PolyPolyHash_set(mout, sp_box_sym(mh->order[i]), sp_SymPolyHash_get(mh, mh->order[i]));
    return mout;
  }
  /* Time#deconstruct_keys: every field for nil, else the requested Symbols
     it has, skipping the rest (CRuby's, which ignores a key it does not
     know rather than stopping there as a Struct does) */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME && v.v.p) {
    sp_SymPolyHash *th = sp_timev_deconstruct_all(*(sp_Time *)v.v.p); SP_GC_ROOT(th);
    sp_PolyPolyHash *tout = sp_PolyPolyHash_new(); SP_GC_ROOT(tout);
    if (keys.tag == SP_TAG_NIL) {
      for (sp_int i = 0; i < th->len; i++)
        sp_PolyPolyHash_set(tout, sp_box_sym(th->order[i]), sp_SymPolyHash_get(th, th->order[i]));
      return tout;
    }
    if (keys.tag != SP_TAG_OBJ || !sp_poly_is_array_kind(keys.cls_id))
      sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Array or nil)", sp_poly_class_name(keys)));
    sp_PolyArray *tks = sp_poly_to_a_arr(keys); SP_GC_ROOT(tks);
    for (sp_int i = 0; i < tks->len; i++) {
      sp_RbVal k = tks->data[i];
      if (k.tag == SP_TAG_SYM && sp_SymPolyHash_has_key(th, (sp_sym)k.v.i))
        sp_PolyPolyHash_set(tout, k, sp_SymPolyHash_get(th, (sp_sym)k.v.i));
    }
    return tout;
  }
  sp_RbVal m = (v.tag == SP_TAG_OBJ && v.cls_id >= 0 && v.v.p && sp_obj_to_h_fn) ? sp_obj_to_h_fn(v) : sp_box_nil();
  if (!(m.tag == SP_TAG_OBJ && m.cls_id == SP_BUILTIN_SYM_POLY_HASH)) return sp_poly_as_pp_hash(v, "deconstruct_keys");
  sp_SymPolyHash *mh = (sp_SymPolyHash *)m.v.p; SP_GC_ROOT(mh);
  int is_data = sp_obj_is_data_fn && sp_obj_is_data_fn(v.cls_id);
  sp_PolyPolyHash *out = sp_PolyPolyHash_new(); SP_GC_ROOT(out);
  if (keys.tag == SP_TAG_NIL) {
    for (sp_int i = 0; i < mh->len; i++)
      sp_PolyPolyHash_set(out, sp_box_sym(mh->order[i]), sp_SymPolyHash_get(mh, mh->order[i]));
    return out;
  }
  if (keys.tag != SP_TAG_OBJ || !sp_poly_is_array_kind(keys.cls_id))
    sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Array or nil)", sp_poly_class_name(keys)));
  sp_PolyArray *ks = sp_poly_to_a_arr(keys); SP_GC_ROOT(ks);
  if (ks->len > mh->len) return out;
  for (sp_int i = 0; i < ks->len; i++) {
    /* (a shared String's handle is a String key too) */
    sp_RbVal k = ks->data[i];
    sp_sym s = (sp_sym)-1;
    if (k.tag == SP_TAG_SYM) s = (sp_sym)k.v.i;
    else if (sp_rbval_is_string(k)) s = sp_sym_intern(sp_rbval_string_bytes(k) ? sp_rbval_string_bytes(k) : "");
    else if (is_data) sp_raise_cls("TypeError", sp_sprintf("%s is not a symbol nor a string", sp_poly_inspect(k)));
    else {
      sp_int ix = sp_poly_arg_int_chk(k);
      if (ix < 0) ix += mh->len;
      if (ix < 0 || ix >= mh->len) return out;
      s = mh->order[ix];
    }
    if (!sp_SymPolyHash_has_key(mh, s)) return out;
    sp_PolyPolyHash_set(out, k, sp_SymPolyHash_get(mh, s));
  }
  return out;
}

SP_COLD sp_RbVal sp_enum_walker_boxed(sp_RbVal v) {
  sp_Enumerator *e = (sp_Enumerator *)v.v.p;
  /* (a live one's walk reads a copy of its own: sp_enum_walk) */
  if (sp_enum_live(e)) return sp_box_obj(sp_enum_walk_copy(e), SP_BUILTIN_ENUMERATOR);
  if (!e->gen && !e->endless) return sp_box_nil();
  sp_Enumerator *w = sp_enum_fresh_run(e);
  SP_GC_ROOT(w);
  sp_PolyArray *buf = sp_PolyArray_new();
  sp_gc_wb((void *)w); w->walk_buf = buf; w->walk_base = 0;
  return sp_box_obj(w, SP_BUILTIN_ENUMERATOR);
}

SP_COLD sp_int sp_enum_walk_len(sp_RbVal v) {
  sp_Enumerator *w = (sp_Enumerator *)v.v.p;
  SP_GC_ROOT(w);
  while (!w->walk_done && w->walk_base + w->walk_buf->len <= w->walk_next) {
    /* the items before the one the walk reads are dropped */
    while (w->walk_buf->len > 0 && w->walk_base < w->walk_next - 1) {
      sp_PolyArray_shift(w->walk_buf);
      w->walk_base++;
    }
    if (w->gen && !w->fib && w->gen != sp_enum_direct_generate) {
      sp_Fiber *fiber = sp_Enumerator_new_fiber(w);
      sp_gc_wb(w);
      w->fib = fiber;
    }
    sp_RbVal it;
    /* (the each block's answer for the item before, sp_poly_walk_feed: what
       the generator's `y.yield` returns) */
    sp_RbVal feed = w->has_feed ? w->feed : sp_box_nil();
    SP_GC_ROOT_RBVAL(feed);
    w->has_feed = FALSE; w->feed = sp_box_nil();
    sp_EnumRunStep step = sp_enum_run_pull(w, &w->fib, &w->cursor, feed, &it);
    if (step != SP_ENUM_RUN_YIELD) {
      if (step == SP_ENUM_RUN_RETURN) { sp_gc_wb(w); w->gen_result = it; }
      w->walk_done = TRUE;
      break;
    }
    sp_PolyArray_push(w->walk_buf, it);
  }
  return w->walk_base + w->walk_buf->len;
}

typedef struct {
  sp_EnumDirect direct;
  sp_RbVal source, previous;
  sp_Proc *predicate;
  sp_PolyArray *group;
  sp_int index;
  sp_bool split_on_true, done;
} sp_AdjacentRun;

static void sp_adjacent_run_scan(void *p) {
  sp_AdjacentRun *run = (sp_AdjacentRun *)p;
  sp_mark_rbval(run->direct.last);
  sp_mark_rbval(run->source);
  sp_mark_rbval(run->previous);
  sp_gc_mark(run->predicate);
  if (run->group) sp_gc_mark(run->group);
}

static sp_EnumDirect *sp_adjacent_run_fresh(sp_EnumDirect *direct) {
  sp_AdjacentRun *source = (sp_AdjacentRun *)direct;
  SP_GC_ROOT(source);
  sp_AdjacentRun *run = (sp_AdjacentRun *)sp_gc_alloc(sizeof *run, NULL, sp_adjacent_run_scan);
  run->direct.fresh = direct->fresh;
  run->direct.pull = direct->pull;
  run->source = source->source;
  run->predicate = source->predicate;
  run->split_on_true = source->split_on_true;
  return &run->direct;
}

static sp_EnumRunStep sp_adjacent_run_pull(sp_EnumDirect *direct, sp_RbVal feed, sp_RbVal *out) {
  (void)feed;
  sp_AdjacentRun *run = (sp_AdjacentRun *)direct;
  SP_GC_ROOT(run);
  if (run->done || (!run->group && !sp_poly_arr_len_ex(run->source))) {
    run->done = TRUE;
    *out = sp_box_nil();
    return SP_ENUM_RUN_RETURN;
  }
  if (!run->group) {
    sp_PolyArray *group = sp_PolyArray_new(); SP_GC_ROOT(group);
    sp_RbVal item = sp_poly_each_elem(run->source, run->index++);
    sp_gc_wb(run); run->group = group; run->previous = item;
    sp_PolyArray_push(group, item);
  }
  while (run->index < sp_poly_arr_len_ex(run->source)) {
    sp_RbVal item = sp_poly_each_elem(run->source, run->index++);
    SP_GC_ROOT_RBVAL(item);
    sp_bool split = sp_poly_truthy(sp_penum_call2(run->predicate, run->previous, item)) == run->split_on_true;
    sp_gc_wb(run); run->previous = item;
    if (split) {
      sp_PolyArray *closed = run->group; SP_GC_ROOT(closed);
      sp_PolyArray *group = sp_PolyArray_new();
      sp_gc_wb(run); run->group = group;
      sp_PolyArray_push(group, item);
      *out = sp_box_poly_array(closed);
      return SP_ENUM_RUN_YIELD;
    }
    sp_PolyArray_push(run->group, item);
  }
  run->done = TRUE;
  *out = sp_box_poly_array(run->group);
  return SP_ENUM_RUN_YIELD;
}

/* A blockless each_with_object's Enumerator over an Array: each step reads
   the Array's element at its index then, as CRuby's walk does, so a block
   that appends to the Array or shortens it changes what is walked. A step
   yields the element and the memo; the walk answers the memo. */
typedef struct {
  sp_EnumDirect direct;
  sp_RbVal source, memo;
  sp_int index;
} sp_EwoRun;

static void sp_ewo_run_scan(void *p) {
  sp_EwoRun *run = (sp_EwoRun *)p;
  sp_mark_rbval(run->direct.last);
  sp_mark_rbval(run->source);
  sp_mark_rbval(run->memo);
}

static sp_EnumDirect *sp_ewo_run_fresh(sp_EnumDirect *direct) {
  sp_EwoRun *source = (sp_EwoRun *)direct;
  SP_GC_ROOT(source);
  sp_EwoRun *run = (sp_EwoRun *)sp_gc_alloc(sizeof *run, NULL, sp_ewo_run_scan);
  run->direct.fresh = direct->fresh;
  run->direct.pull = direct->pull;
  run->source = source->source;
  run->memo = source->memo;
  return &run->direct;
}

static sp_EnumRunStep sp_ewo_run_pull(sp_EnumDirect *direct, sp_RbVal feed, sp_RbVal *out) {
  (void)feed;
  sp_EwoRun *run = (sp_EwoRun *)direct;
  SP_GC_ROOT(run);
  if (run->index >= sp_poly_arr_len(run->source)) {
    *out = run->memo;
    return SP_ENUM_RUN_RETURN;
  }
  sp_RbVal item = sp_poly_arr_get(run->source, run->index++);
  SP_GC_ROOT_RBVAL(item);
  sp_PolyArray *step = sp_PolyArray_new(); SP_GC_ROOT(step);
  sp_PolyArray_push(step, item);
  sp_PolyArray_push(step, run->memo);
  *out = sp_box_poly_array(step);
  return SP_ENUM_RUN_YIELD;
}

/* A boxed receiver of an in-place call meth: an Array has the in-place
   calls but transform_keys and transform_values, a Hash those and the
   selecting ones; anything else raises NoMethodError */
void sp_poly_bang_recv_check(sp_RbVal recv, const char *meth) {
  int hash = recv.tag == SP_TAG_OBJ && recv.v.p && sp_poly_is_hash_kind(recv.cls_id);
  int ary = recv.tag == SP_TAG_OBJ && recv.v.p && sp_poly_is_array_kind(recv.cls_id);
  int hash_only = strncmp(meth, "transform_", 10) == 0;
  int ary_only = !strcmp(meth, "map!") || !strcmp(meth, "collect!") || !strcmp(meth, "sort_by!");
  if (!(ary && !hash_only) && !(hash && !ary_only)) sp_raise_nomethod(sp_nomethod_msg(meth, recv));
}

sp_Enumerator *sp_enum_bang_new(sp_RbVal recv, const char *meth) {
  SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_STR(meth);
  int hash = recv.tag == SP_TAG_OBJ && recv.v.p && sp_poly_is_hash_kind(recv.cls_id);
  int tk = strcmp(meth, "transform_keys") == 0, tv = strcmp(meth, "transform_values") == 0;
  sp_poly_bang_recv_check(recv, meth);
  sp_PolyArray *items = sp_PolyArray_new(); SP_GC_ROOT(items);
  sp_int n = sp_poly_length(recv);
  for (sp_int i = 0; i < n; i++) {
    if (!hash) { sp_PolyArray_push(items, sp_poly_arr_get(recv, i)); continue; }
    sp_RbVal k, v;
    sp_poly_hash_pair(recv, i, &k, &v);
    SP_GC_ROOT_RBVAL(k); SP_GC_ROOT_RBVAL(v);
    if (tk) sp_PolyArray_push(items, k);
    else if (tv) sp_PolyArray_push(items, v);
    else {
      sp_PolyArray *pair = sp_PolyArray_new(); SP_GC_ROOT(pair);
      sp_PolyArray_push(pair, k);
      sp_PolyArray_push(pair, v);
      sp_PolyArray_push(items, sp_box_poly_array(pair));
    }
  }
  sp_Enumerator *e = sp_Enumerator_new_from_items(items); SP_GC_ROOT(e);
  sp_enum_with_src(e, recv, meth);
  /* a Hash's selecting walk yields the key and the value */
  if (hash && !tk && !tv) e->yields_pair = TRUE;
  return e;
}

sp_Enumerator *sp_enum_ewo_live(sp_RbVal src, sp_RbVal memo) {
  SP_GC_ROOT_RBVAL(src); SP_GC_ROOT_RBVAL(memo);
  sp_EwoRun *saved = (sp_EwoRun *)sp_gc_alloc(sizeof *saved, NULL, sp_ewo_run_scan);
  *saved = (sp_EwoRun){.direct = {.fresh = sp_ewo_run_fresh, .pull = sp_ewo_run_pull},
                       .source = src, .memo = memo};
  sp_Enumerator *e = sp_Enumerator_new_direct(&saved->direct, sp_box_int(sp_poly_arr_len(src)));
  SP_GC_ROOT(e);
  sp_gc_wb((void *)e);
  e->source = src; e->has_src = TRUE; e->meth = SPL("each_with_object"); e->gen_result = memo;
  e->yields_pair = TRUE;
  return e;
}

SP_COLD sp_Enumerator *sp_adjacent_enumerator(sp_RbVal source, sp_Proc *predicate, sp_bool split_on_true) {
  SP_GC_ROOT_RBVAL(source); SP_GC_ROOT(predicate);
  sp_poly_iter_check(source, split_on_true ? "slice_when" : "chunk_while");
  sp_AdjacentRun *saved = (sp_AdjacentRun *)sp_gc_alloc(sizeof *saved, NULL, sp_adjacent_run_scan);
  *saved = (sp_AdjacentRun){.direct = {.fresh = sp_adjacent_run_fresh, .pull = sp_adjacent_run_pull},
                           .source = source, .predicate = predicate,
                           .split_on_true = split_on_true};
  sp_Enumerator *e = sp_Enumerator_new_direct(&saved->direct, sp_box_nil());
  e->has_src = TRUE;
  return sp_enum_as_gen(e);
}

/* Enumerator::ArithmeticSequence (sp_enum.h): the Enumerator a blockless
   Numeric#step, Range#step and Range#% answer. The saved capture holds the
   sequence; each walk runs on a copy of it with its own cursor. */
typedef struct {
  sp_EnumDirect direct;
  sp_RbVal recv, a0, a1;       /* the receiver and the arguments as written */
  sp_RbVal beg, end, step;     /* end is nil for an endless one */
  sp_RbVal cur;                /* a run's next value (not a Float walk's) */
  sp_float fbeg, fend, fstep, fn;   /* a Float walk: i * step + begin, fn values */
  sp_int index;                /* a run's cursor */
  int form;
  sp_bool excl, flt, started;
} sp_ArithSeq;

/* The sequence's own arithmetic over Integers: in the word where the answer
   fits it and a Bignum past it, whatever the program's overflow mode (this
   unit is built once for all of them), and its comparison of two reals. A
   Float anywhere makes the walk a Float one, which reads none of these. */
static sp_Bigint *sp_aseq_big(sp_RbVal v) {
  return v.tag == SP_TAG_BIGINT ? (sp_Bigint *)v.v.p : sp_bigint_new_int((int64_t)v.v.i);
}
static sp_RbVal sp_aseq_add(sp_RbVal a, sp_RbVal b) {
  sp_int r;
  if (a.tag == SP_TAG_INT && b.tag == SP_TAG_INT && !__builtin_add_overflow(a.v.i, b.v.i, &r)) return sp_box_int(r);
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  sp_Bigint *x = sp_aseq_big(a); SP_GC_ROOT(x);
  return sp_box_bigint(sp_bigint_add(x, sp_aseq_big(b)));
}
static sp_RbVal sp_aseq_sub(sp_RbVal a, sp_RbVal b) {
  sp_int r;
  if (a.tag == SP_TAG_INT && b.tag == SP_TAG_INT && !__builtin_sub_overflow(a.v.i, b.v.i, &r)) return sp_box_int(r);
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  sp_Bigint *x = sp_aseq_big(a); SP_GC_ROOT(x);
  return sp_box_bigint(sp_bigint_sub(x, sp_aseq_big(b)));
}
static sp_RbVal sp_aseq_mul(sp_RbVal a, sp_RbVal b) {
  sp_int r;
  if (a.tag == SP_TAG_INT && b.tag == SP_TAG_INT && !__builtin_mul_overflow(a.v.i, b.v.i, &r)) return sp_box_int(r);
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  sp_Bigint *x = sp_aseq_big(a); SP_GC_ROOT(x);
  return sp_box_bigint(sp_bigint_mul(x, sp_aseq_big(b)));
}
/* <0, 0 or >0: a against b, each an Integer, a Bignum or a Float */
static int sp_aseq_cmp(sp_RbVal a, sp_RbVal b) {
  if (a.tag == SP_TAG_INT && b.tag == SP_TAG_INT) return a.v.i < b.v.i ? -1 : a.v.i > b.v.i;
  if (a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT) {
    sp_float x = sp_poly_to_f(a), y = sp_poly_to_f(b);
    return x < y ? -1 : x > y;
  }
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  sp_Bigint *x = sp_aseq_big(a); SP_GC_ROOT(x);
  return sp_bigint_cmp(x, sp_aseq_big(b));
}
static int sp_aseq_real_p(sp_RbVal v) {
  return v.tag == SP_TAG_INT || v.tag == SP_TAG_FLT || v.tag == SP_TAG_BIGINT;
}

static void sp_aseq_scan(void *p) {
  sp_ArithSeq *q = (sp_ArithSeq *)p;
  sp_mark_rbval(q->direct.last);
  sp_mark_rbval(q->recv); sp_mark_rbval(q->a0); sp_mark_rbval(q->a1);
  sp_mark_rbval(q->beg); sp_mark_rbval(q->end); sp_mark_rbval(q->step);
  sp_mark_rbval(q->cur);
}

static sp_EnumDirect *sp_aseq_fresh(sp_EnumDirect *direct) {
  sp_ArithSeq *source = (sp_ArithSeq *)direct;
  SP_GC_ROOT(source);
  sp_ArithSeq *run = (sp_ArithSeq *)sp_gc_alloc(sizeof *run, NULL, sp_aseq_scan);
  *run = *source;
  run->direct.last = sp_box_nil(); run->direct.running = FALSE;
  run->cur = source->beg; run->index = 0; run->started = FALSE;
  return &run->direct;
}

static sp_EnumRunStep sp_aseq_pull(sp_EnumDirect *direct, sp_RbVal feed, sp_RbVal *out) {
  (void)feed;
  sp_ArithSeq *q = (sp_ArithSeq *)direct;
  SP_GC_ROOT(q);
  if (!q->started) {
    /* a beginless Range has nothing to start from: CRuby's error, as the walk starts */
    if (q->beg.tag == SP_TAG_NIL) sp_raise_cls("TypeError", "nil can't be coerced into Integer");
    q->started = TRUE;
  }
  if (q->flt) {
    if (!((sp_float)q->index < q->fn)) return SP_ENUM_RUN_DONE;
    *out = sp_box_float(sp_float_step_at(q->fbeg, q->fend, q->fstep, q->index));
    q->index++;
    return SP_ENUM_RUN_YIELD;
  }
  if (q->end.tag != SP_TAG_NIL) {
    int down = sp_aseq_cmp(q->step, sp_box_int(0)) < 0, at = sp_aseq_cmp(q->cur, q->end);
    if (down ? (q->excl ? at <= 0 : at < 0) : (q->excl ? at >= 0 : at > 0)) return SP_ENUM_RUN_DONE;
  }
  *out = q->cur;
  sp_RbVal next = sp_aseq_add(q->cur, q->step);
  sp_gc_wb(q);
  q->cur = next;
  return SP_ENUM_RUN_YIELD;
}

static sp_ArithSeq *sp_aseq_of(sp_Enumerator *e, const char *m) {
  if (!e) sp_nil_recv(m);
  if (!e->is_aseq) sp_raise_poly_nomethod(m, sp_box_obj(e, SP_BUILTIN_ENUMERATOR));
  return (sp_ArithSeq *)e->gen_cap;
}

/* CRuby's Integer#div of two reals: the quotient floored, an Integer */
static sp_RbVal sp_aseq_idiv(sp_RbVal a, sp_RbVal b) {
  if (a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT) {
    sp_float d = floor(sp_poly_to_f(a) / sp_poly_to_f(b));
    return sp_box_f_to_int(d);
  }
  if (a.tag == SP_TAG_INT && b.tag == SP_TAG_INT && b.v.i != -1) {
    sp_int n = a.v.i / b.v.i;
    if ((a.v.i % b.v.i != 0) && ((a.v.i < 0) != (b.v.i < 0))) n--;
    return sp_box_int(n);
  }
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  sp_Bigint *x = sp_aseq_big(a); SP_GC_ROOT(x);
  return sp_box_bigint(sp_bigint_div(x, sp_aseq_big(b)));
}

/* CRuby's arith_seq_last and arith_seq_size share this: the count of steps
   from the begin to the last value (negative: no value at all), that last
   value, and the count of values. 0 when the sequence is empty. */
static int sp_aseq_span(sp_ArithSeq *q, sp_RbVal *last, sp_RbVal *len) {
  SP_GC_ROOT(q);
  /* (a beginless Range has no value to count from) */
  if (q->beg.tag == SP_TAG_NIL) sp_raise_cls("TypeError", "nil can't be coerced into Integer");
  sp_RbVal diff = q->flt ? sp_box_float(sp_poly_to_f(q->end) - sp_poly_to_f(q->beg)) : sp_aseq_sub(q->end, q->beg);
  SP_GC_ROOT_RBVAL(diff);
  sp_RbVal n1 = sp_aseq_idiv(diff, q->step); SP_GC_ROOT_RBVAL(n1);
  if (sp_aseq_cmp(n1, sp_box_int(0)) < 0) return 0;
  sp_RbVal l = q->flt ? sp_box_float(sp_poly_to_f(q->beg) + sp_poly_to_f(q->step) * sp_poly_to_f(n1))
                      : sp_aseq_add(q->beg, sp_aseq_mul(q->step, n1));
  SP_GC_ROOT_RBVAL(l);
  int adjusted = q->excl && sp_aseq_cmp(l, q->end) == 0;
  if (adjusted) l = q->flt ? sp_box_float(sp_poly_to_f(l) - sp_poly_to_f(q->step)) : sp_aseq_sub(l, q->step);
  *last = l;
  *len = adjusted ? n1 : sp_aseq_add(n1, sp_box_int(1));
  return 1;
}

static sp_RbVal sp_aseq_size_of(sp_ArithSeq *q) {
  if (q->flt) {
    if (isinf(q->fn) || isnan(q->fn)) return sp_box_float(q->fn);
    return sp_box_f_to_int(q->fn);
  }
  if (q->end.tag == SP_TAG_NIL) return sp_box_float(INFINITY);
  sp_RbVal last = sp_box_nil(), len = sp_box_int(0);
  if (!sp_aseq_span(q, &last, &len)) return sp_box_int(0);
  return len;
}

/* the walk of a sequence whose step is no number: the begin plus the step,
   which raises CRuby's TypeError (`String can't be coerced into Integer`) */
static sp_EnumRunStep sp_aseq_pull_bad_step(sp_EnumDirect *d, sp_RbVal feed, sp_RbVal *out) {
  sp_ArithSeq *q = (sp_ArithSeq *)d;
  (void)feed; (void)out;
  sp_RbVal s = q->step;
  /* (nil, true and false are named by their inspect, as CRuby's coercion names them) */
  const char *sn = s.tag == SP_TAG_NIL || s.tag == SP_TAG_BOOL ? sp_poly_inspect(s) : sp_poly_class_name(s);
  /* Numeric#step first asks the step's sign */
  if (!(q->form & SP_ASEQ_RANGE))
    sp_raise_cls("ArgumentError", sp_sprintf("comparison of %s with 0 failed", sp_poly_class_name(s)));
  sp_RbVal b = q->beg.tag == SP_TAG_NIL ? sp_box_int(0) : q->beg;
  sp_raise_cls("TypeError", sp_sprintf("%s can't be coerced into %s", sn, b.tag == SP_TAG_FLT ? "Float" : "Integer"));
  return SP_ENUM_RUN_DONE;
}

sp_Enumerator *sp_aseq_new(sp_RbVal recv, sp_RbVal a0, sp_RbVal a1, int form) {
  SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(a0); SP_GC_ROOT_RBVAL(a1);
  sp_ArithSeq *q = (sp_ArithSeq *)sp_gc_alloc(sizeof *q, NULL, sp_aseq_scan);
  SP_GC_ROOT(q);
  q->direct.fresh = sp_aseq_fresh; q->direct.pull = sp_aseq_pull; q->direct.last = sp_box_nil();
  q->recv = recv; q->a0 = a0; q->a1 = a1; q->form = form; q->cur = sp_box_nil();
  if (form & SP_ASEQ_RANGE) {
    q->beg = sp_poly_range_begin_v(recv);
    q->end = sp_poly_range_end_v(recv);
    q->excl = sp_poly_range_exclude_end_p(recv);
    q->step = (form & SP_ASEQ_NPOS) ? a0 : sp_box_int(1);
  }
  else {
    q->beg = recv; q->end = a0; q->excl = FALSE;
    q->step = a1.tag == SP_TAG_NIL ? sp_box_int(1) : a1;
  }
  /* a step that is no number (a String, a Symbol, a Range's nil): CRuby's call answers a
     plain Enumerator, `#<Enumerator: 1..10:step("x")>` whose size is nil,
     and its walk raises the TypeError adding the step to the begin does */
  if ((sp_aseq_real_p(q->beg) || ((form & SP_ASEQ_RANGE) && q->beg.tag == SP_TAG_NIL)) &&
      (sp_aseq_real_p(q->end) || q->end.tag == SP_TAG_NIL) && !sp_aseq_real_p(q->step)) {
    q->direct.pull = sp_aseq_pull_bad_step;
    sp_Enumerator *e = sp_Enumerator_new_direct(&q->direct, sp_box_nil());
    SP_GC_ROOT(e);
    e->has_src = TRUE;
    e->source = recv;
    const char *args = SPL(""); SP_GC_ROOT_STR(args);
    sp_RbVal pos[2] = { a0, a1 };
    int npos = form & SP_ASEQ_NPOS;
    for (int i = 0; i < npos; i++)
      args = sp_sprintf("%s%s%s", args, i ? ", " : "", sp_poly_inspect(pos[i]));
    const char *m = (form & SP_ASEQ_PCT) ? "%" : "step";
    e->meth = npos ? sp_sprintf("%s(%s)", m, args) : m;
    return e;
  }
  /* the walk is over numbers: the callers hand it nothing else (a number or
     an Integer or Float Range, stepped by numbers) */
  if (!(sp_aseq_real_p(q->beg) || ((form & SP_ASEQ_RANGE) && q->beg.tag == SP_TAG_NIL)) ||
      !(sp_aseq_real_p(q->end) || q->end.tag == SP_TAG_NIL) || !sp_aseq_real_p(q->step))
    sp_raise_cls("TypeError", sp_sprintf("%s can't be coerced into Integer",
                 sp_poly_class_name(!sp_aseq_real_p(q->step) ? q->step : sp_aseq_real_p(q->beg) ? q->end : q->beg)));
  if ((q->step.tag == SP_TAG_INT && q->step.v.i == 0) || (q->step.tag == SP_TAG_FLT && q->step.v.f == 0.0))
    sp_raise_cls("ArgumentError", "step can't be 0");
  q->flt = q->beg.tag == SP_TAG_FLT || q->end.tag == SP_TAG_FLT || q->step.tag == SP_TAG_FLT;
  if (q->flt && q->beg.tag != SP_TAG_NIL) {
    q->fbeg = sp_poly_to_f(q->beg);
    q->fstep = sp_poly_to_f(q->step);
    q->fend = q->end.tag == SP_TAG_NIL ? (q->fstep < 0 ? -INFINITY : INFINITY) : sp_poly_to_f(q->end);
    q->fn = sp_float_step_size(q->fbeg, q->fend, q->fstep, q->excl);
  }
  sp_RbVal size = q->beg.tag == SP_TAG_NIL ? sp_box_nil() : sp_aseq_size_of(q);
  sp_Enumerator *e = sp_Enumerator_new_direct(&q->direct, size);
  e->is_aseq = TRUE;
  e->has_src = TRUE;
  e->meth = (form & SP_ASEQ_PCT) ? SPL("%") : SPL("step");
  return e;
}

int sp_aseq_boxed_step(sp_RbVal recv, sp_RbVal a0, sp_RbVal a1, int form, sp_RbVal *out) {
  int npos = form & SP_ASEQ_NPOS, kw = form & (SP_ASEQ_KW_TO | SP_ASEQ_KW_BY);
  if (recv.tag == SP_TAG_INT || recv.tag == SP_TAG_FLT || recv.tag == SP_TAG_BIGINT) {
    if ((form & SP_ASEQ_PCT) || !(sp_aseq_real_p(a0) || a0.tag == SP_TAG_NIL) ||
        !(sp_aseq_real_p(a1) || a1.tag == SP_TAG_NIL)) return 0;
  }
  else if (recv.tag == SP_TAG_OBJ && recv.v.p && (recv.cls_id == SP_BUILTIN_RANGE || recv.cls_id == SP_BUILTIN_FLOAT_RANGE)) {
    if (npos != 1 || kw || !sp_aseq_real_p(a0)) return 0;
    form |= SP_ASEQ_RANGE;
  }
  else return 0;
  *out = sp_box_obj(sp_aseq_new(recv, a0, a1, form), SP_BUILTIN_ENUMERATOR);
  return 1;
}

sp_RbVal sp_aseq_begin(sp_Enumerator *e) { return sp_aseq_of(e, "begin")->beg; }
sp_RbVal sp_aseq_end(sp_Enumerator *e) { return sp_aseq_of(e, "end")->end; }
sp_RbVal sp_aseq_step(sp_Enumerator *e) { return sp_aseq_of(e, "step")->step; }
sp_bool sp_aseq_exclude_end(sp_Enumerator *e) { return sp_aseq_of(e, "exclude_end?")->excl; }

/* CRuby's arith_seq_first without a count: the begin as written, or nil
   where an inclusive end lies behind it */
sp_RbVal sp_aseq_first(sp_Enumerator *e) {
  sp_ArithSeq *q = sp_aseq_of(e, "first");
  if (!q->excl && q->end.tag != SP_TAG_NIL && q->beg.tag != SP_TAG_NIL) {
    int at = sp_aseq_cmp(q->beg, q->end);
    if (sp_aseq_cmp(q->step, sp_box_int(0)) < 0 ? at < 0 : at > 0) return sp_box_nil();
  }
  return q->beg;
}

sp_RbVal sp_aseq_last(sp_Enumerator *e) {
  sp_ArithSeq *q = sp_aseq_of(e, "last");
  if (q->end.tag == SP_TAG_NIL)
    sp_raise_cls("RangeError", "cannot get the last element of endless arithmetic sequence");
  sp_RbVal last = sp_box_nil(), len = sp_box_int(0);
  if (!sp_aseq_span(q, &last, &len)) return sp_box_nil();
  return last;
}

sp_PolyArray *sp_aseq_last_n(sp_Enumerator *e, sp_RbVal n) {
  sp_ArithSeq *q = sp_aseq_of(e, "last");
  SP_GC_ROOT(q);
  if (q->end.tag == SP_TAG_NIL)
    sp_raise_cls("RangeError", "cannot get the last element of endless arithmetic sequence");
  sp_PolyArray *a = sp_PolyArray_new(); SP_GC_ROOT(a);
  sp_RbVal last = sp_box_nil(), len = sp_box_int(0);
  SP_GC_ROOT_RBVAL(last); SP_GC_ROOT_RBVAL(len);
  if (!sp_aseq_span(q, &last, &len)) return a;
  sp_RbVal want = sp_box_int(sp_poly_arg_int_chk(n));
  if (sp_aseq_cmp(want, len) > 0) want = len;
  sp_int nv = sp_poly_arg_int_chk(want);
  if (nv < 0) sp_raise_cls("ArgumentError", "negative array size");
  if (q->flt) {
    sp_float fl = sp_poly_to_f(last), fs = sp_poly_to_f(q->step), fb = fl - fs * (sp_float)nv;
    for (; nv > 0; nv--) { fb += fs; sp_PolyArray_push(a, sp_box_float(fb)); }
    return a;
  }
  sp_RbVal b = sp_aseq_sub(last, sp_aseq_mul(q->step, sp_box_int(nv))); SP_GC_ROOT_RBVAL(b);
  for (; nv > 0; nv--) {
    b = sp_aseq_add(b, q->step);
    sp_PolyArray_push(a, b);
  }
  return a;
}

sp_bool sp_aseq_eq(sp_Enumerator *a, sp_Enumerator *b) {
  if (a == b) return TRUE;
  if (!a || !b || !a->is_aseq || !b->is_aseq) return FALSE;
  sp_ArithSeq *x = (sp_ArithSeq *)a->gen_cap, *y = (sp_ArithSeq *)b->gen_cap;
  return sp_poly_eq(x->beg, y->beg) && sp_poly_eq(x->end, y->end) && sp_poly_eq(x->step, y->step) &&
         x->excl == y->excl;
}

sp_int sp_aseq_hash(sp_Enumerator *e) {
  if (!e || !e->is_aseq) return (sp_int)(uintptr_t)e;
  sp_ArithSeq *q = (sp_ArithSeq *)e->gen_cap;
  uint64_t h = (uint64_t)q->excl + 0x9e3779b97f4a7c15ULL;
  sp_RbVal part[3] = { q->beg, q->end, q->step };
  for (int i = 0; i < 3; i++) {
    /* 1 == 1.0, so the two hash alike: a Float that is a whole number hashes as it */
    sp_RbVal v = part[i];
    if (v.tag == SP_TAG_FLT && v.v.f == floor(v.v.f) && fabs(v.v.f) < 9.0e18) v = sp_box_int((sp_int)v.v.f);
    h = (h ^ (uint64_t)sp_rbval_hash_key(v)) * 0x100000001b3ULL;
  }
  return (sp_int)(h >> 1);
}

const char *sp_aseq_inspect(sp_Enumerator *e) {
  sp_ArithSeq *q = sp_aseq_of(e, "inspect");
  SP_GC_ROOT(q);
  const char *r = sp_poly_inspect(q->recv); SP_GC_ROOT_STR(r);
  const char *args = SPL(""); SP_GC_ROOT_STR(args);
  int n = 0, npos = q->form & SP_ASEQ_NPOS;
  sp_RbVal pos[2] = { q->a0, q->a1 };
  for (int i = 0; i < npos; i++)
    args = sp_sprintf("%s%s%s", args, n++ ? ", " : "", sp_poly_inspect(pos[i]));
  for (int k = 0; k < 2; k++) {
    int by = (k == 0) == ((q->form & SP_ASEQ_BY_1ST) != 0);
    if (!(q->form & (by ? SP_ASEQ_KW_BY : SP_ASEQ_KW_TO))) continue;
    args = sp_sprintf("%s%s%s: %s", args, n++ ? ", " : "", by ? "by" : "to", sp_poly_inspect(by ? q->a1 : q->a0));
  }
  const char *m = (q->form & SP_ASEQ_PCT) ? "%" : "step";
  if (q->form & SP_ASEQ_RANGE)
    return n ? sp_sprintf("((%s).%s(%s))", r, m, args) : sp_sprintf("((%s).%s)", r, m);
  return n ? sp_sprintf("(%s.%s(%s))", r, m, args) : sp_sprintf("(%s.%s)", r, m);
}

void sp_proc_call_spread_wide(sp_Proc *p, sp_Proc *blk, sp_RbVal arr, sp_int n, int kwpos) {
  SP_GC_ROOT(p); SP_GC_ROOT(blk); SP_GC_ROOT_RBVAL(arr);
  if ((size_t)n > SIZE_MAX / sizeof(sp_int)) {
    fprintf(stderr, "spinel: out of memory\n");
    abort();
  }
  sp_int *slots = (sp_int *)sp_gc_alloc(sizeof(sp_int) * (size_t)n, NULL, NULL); SP_GC_ROOT(slots);
  sp_proc_wide_open(n);
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal e = sp_poly_arr_get(arr, i);
    sp_proc_arg_set(i, e);
    slots[i] = (e.tag == SP_TAG_OBJ)
             ? (sp_int)(uintptr_t)e.v.p : sp_poly_slot_arg(e);
  }
  _sp_proc_kwpos = kwpos;
  sp_proc_call_blk(p, blk, n, slots);
}

sp_RbVal sp_curry_call_target(sp_Curry *c, sp_Proc *blk) {
  if (!c || !c->target) return sp_box_nil();
  SP_GC_ROOT(c);  /* c->args is read during the call; the target can allocate */
  SP_GC_ROOT(blk);
  sp_int n = c->nargs;
  sp_int slots_s[16], *slots = slots_s, *heap = NULL;
  SP_GC_ROOT(heap);
  if (n > 16) {
    if ((size_t)n > SIZE_MAX / sizeof(sp_int)) {
      fprintf(stderr, "spinel: out of memory\n");
      abort();
    }
    slots = heap = (sp_int *)sp_gc_alloc(sizeof(sp_int) * (size_t)n, NULL, NULL);
  }
  sp_proc_wide_open(n);
  for (sp_int i = 0; i < n; i++) {
    /* (as sp_proc_call_spread_wide projects them: a String or object is
       its pointer, anything else sp_poly_slot_arg) */
    sp_RbVal e = c->args[i];
    slots[i] = (e.tag == SP_TAG_OBJ) ? (sp_int)(uintptr_t)e.v.p : sp_poly_slot_arg(e);
    sp_proc_arg_set(i, e);
  }
  /* CRuby's curry collects its arguments as plain positionals -- a trailing
     `k: 5` is a Hash among them -- and calls the target with that list, so
     the target must not read the last one as keywords (kwpos 1: positional,
     not 0: not said). Only a callee that reads the flag is given it: a
     Method proc without a thunk runs a stamped lane, which never clears
     it, and a 1 left there reached the next call (sp_bm_enter). */
  sp_BoundMethod *tm = c->target->fn == (void *)sp_method_proc_tramp ? (sp_BoundMethod *)c->target->cap : NULL;
  int stamped = tm && !(tm->thunk && !tm->unbound);
  _sp_proc_kwpos = stamped ? 0 : 1;
  /* the target publishes its (boxed) result through the return slot */
  sp_proc_call_blk(c->target, stamped ? NULL : blk, n, slots);
  return _sp_proc_poly_ret;
}

SP_NORETURN SP_COLD void sp_raise_no_str_conversion(sp_RbVal v) {
  sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into String", sp_poly_class_name(v)));
}

/* recv[key, n] = src with a key whose class is known only at run time: a
   String picks the form by the key's class (sp_str_aset_box_key3, a
   Regexp's group among them); anything else takes a start and a length */
sp_RbVal sp_poly_splice_key(sp_RbVal recv, sp_RbVal key, sp_RbVal n, sp_RbVal src) {
  if (sp_rbval_is_string(recv)) {
    SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(key); SP_GC_ROOT_RBVAL(n); SP_GC_ROOT_RBVAL(src);
    (void)sp_str_aset_box_key3((sp_String *)recv.v.p, key, n, src);
    return recv;
  }
  /* a frozen Array raises before the start and length convert */
  if (recv.tag == SP_TAG_OBJ && recv.v.p && sp_poly_is_array_kind(recv.cls_id) && sp_poly_frozen(recv))
    sp_raise_frozen_array_v(recv);
  sp_int start = sp_poly_arg_int_chk(key), len = sp_poly_arg_int_chk(n);
  return sp_poly_splice(recv, start, len, src);
}
sp_RbVal sp_poly_splice(sp_RbVal recv, sp_int start, sp_int len, sp_RbVal src) {
  if (sp_rbval_is_string(recv)) {
    if (len < 0) sp_raise_cls("IndexError", sp_sprintf("negative length %lld", (long long)len));
    SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(src);
    sp_String *s = recv.v.p;
    int single_byte = 0;
    const char *rep = sp_str_aset_rep_at(s, src, &single_byte);
    sp_String_splice_chars(s, start, len, rep, single_byte, 0);
    return recv;
  }
  if (recv.tag != SP_TAG_OBJ) return recv;
  sp_int alen = sp_poly_arr_len(recv);
  sp_int s = start < 0 ? start + alen : start;
  /* Validate frozen/length/index UP FRONT -- before any delegate roots the
     array -- so a raise never longjmps with a GC root live (an inline rescue
     does not restore sp_gc_nroots, so such a root would dangle). The delegates
     re-check the same conditions but, being pre-satisfied, never raise. The
     order matches CRuby: modify-check first, then negative length, then the
     too-small index. */
  if (sp_typed_arr_frozen(recv)) sp_raise_frozen_array_v(recv);
  if (len < 0) sp_raise_cls("IndexError", sp_sprintf("negative length (%lld)", (long long)len));
  if (s < 0) sp_raise_cls("IndexError",
                          sp_sprintf("index %lld too small for array; minimum: %lld", (long long)start, (long long)-alen));
  if (recv.cls_id == SP_BUILTIN_POLY_ARRAY) {
    sp_PolyArray_splice((sp_PolyArray *)recv.v.p, start, len, src);
    return recv;
  }
  int nofill = s <= alen;   /* a start past the end needs a nil-fill -> promote */
  int is_empty_arr = sp_rbval_is_array(src) && sp_poly_arr_len(src) == 0;
  if (nofill && src.tag == SP_TAG_OBJ && src.cls_id == SP_BUILTIN_POLY_ARRAY &&
      (recv.cls_id == SP_BUILTIN_INT_ARRAY || recv.cls_id == SP_BUILTIN_FLT_ARRAY ||
       recv.cls_id == SP_BUILTIN_STR_ARRAY) &&
      sp_poly_splice_unboxed(recv, start, len, (sp_PolyArray *)src.v.p))
    return recv;
  switch (recv.cls_id) {
    case SP_BUILTIN_INT_ARRAY: {
      sp_IntArray *a = (sp_IntArray *)recv.v.p;
      if (nofill && is_empty_arr) { sp_IntArray_splice(a, start, len, NULL, 0); return recv; }
      if (nofill && src.tag == SP_TAG_OBJ && src.cls_id == SP_BUILTIN_INT_ARRAY) {
        sp_IntArray *sa = (sp_IntArray *)src.v.p;
        sp_IntArray_splice_o(a, start, len, sa); return recv;
      }
      if (nofill && src.tag == SP_TAG_INT) { sp_int v = src.v.i; sp_IntArray_splice(a, start, len, &v, 1); return recv; }
      break;
    }
    case SP_BUILTIN_FLT_ARRAY: {
      sp_FloatArray *a = (sp_FloatArray *)recv.v.p;
      if (nofill && is_empty_arr) { sp_FloatArray_splice(a, start, len, NULL, 0); return recv; }
      if (nofill && src.tag == SP_TAG_OBJ && src.cls_id == SP_BUILTIN_FLT_ARRAY) {
        sp_FloatArray *sa = (sp_FloatArray *)src.v.p;
        sp_FloatArray_splice_o(a, start, len, sa); return recv;
      }
      if (nofill && src.tag == SP_TAG_FLT) { sp_float v = src.v.f; sp_FloatArray_splice(a, start, len, &v, 1); return recv; }
      break;
    }
    case SP_BUILTIN_STR_ARRAY: {
      sp_StrArray *a = (sp_StrArray *)recv.v.p;
      if (nofill && is_empty_arr) { sp_StrArray_splice(a, start, len, NULL, 0); return recv; }
      if (nofill && src.tag == SP_TAG_OBJ && src.cls_id == SP_BUILTIN_STR_ARRAY) {
        sp_StrArray *sa = (sp_StrArray *)src.v.p;
        sp_StrArray_splice(a, start, len, sa->data, sa->len); return recv;
      }
      if (nofill && sp_rbval_is_string(src)) { sp_strelem v = (sp_strelem)src.v.p; sp_StrArray_splice(a, start, len, &v, 1); return recv; }
      break;
    }
    case SP_BUILTIN_PTR_ARRAY: {
      /* splice through the boxed elements and write them back: the array
         keeps its identity, and an element of another kind is refused before
         anything is stored (#4486) */
      SP_GC_ROOT_RBVAL(src); SP_GC_ROOT_RBVAL(recv);
      sp_PolyArray *p = sp_PtrArray_to_poly((sp_PtrArray *)recv.v.p); SP_GC_ROOT(p);
      sp_PolyArray_splice(p, start, len, src);
      sp_poly_arr_writeback(recv, p);
      return recv;
    }
    default: return recv;
  }
  /* Splice a poly copy (nil / heterogeneous / nil-fill / a boxed source)
     and write it back, so the array keeps its identity, as Array#[]= does.
     An element the typed array cannot hold raises: a promoted copy answered
     here was stored back only into the slot the call site named (a
     parameter, a boxed local), and every other holder of the array kept the
     old contents. The analysis widens the array where it is built whenever it
     sees the stored kind; this is the store it could not see. The raise
     comes after the roots are popped (an inline rescue does not restore
     sp_gc_nroots). */
  sp_RbVal bad = sp_box_nil();
  sp_int at;
  {
    SP_GC_ROOT_RBVAL(src);
    /* recv is read element-by-element inside the conversion's push loop, each
       of which can collect; a temporary receiver held by no rooted container
       would otherwise dangle mid-loop. */
    SP_GC_ROOT_RBVAL(recv);
    sp_PolyArray *p = sp_poly_to_poly_array(recv);
    SP_GC_ROOT(p);
    sp_PolyArray_splice(p, start, len, src);
    at = sp_poly_arr_misfit(recv, p);
    if (at < 0) sp_poly_arr_writeback(recv, p);
    else bad = p->data[at];
  }
  if (at >= 0)
    sp_raise_writeback_kind(bad, recv.cls_id == SP_BUILTIN_INT_ARRAY ? "Integer"
                                 : recv.cls_id == SP_BUILTIN_FLT_ARRAY ? "Float" : "String");
  return recv;
}

sp_RbVal sp_poly_pack_buffer(sp_RbVal recv, sp_RbVal format, sp_RbVal buffer) {
  SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(format); SP_GC_ROOT_RBVAL(buffer);
  sp_poly_ary_chk(recv, "pack", 0);
  /* sp_poly_ary_chk leaves a user object to the helper, and
     sp_poly_to_poly_array reads one as an empty Array: a user object
     without its own pack raises here as CRuby does. */
  if (recv.tag != SP_TAG_OBJ || !sp_poly_is_array_kind(recv.cls_id))
    sp_raise_poly_nomethod("pack", recv);
  const char *fmt = sp_poly_arg_str_chk(format); SP_GC_ROOT_STR(fmt);
  const char *initial = NULL;
  if (!sp_poly_nil_p(buffer)) {
    if (!sp_rbval_is_string(buffer))
      sp_raise_cls("TypeError", sp_sprintf("buffer must be String, not %s", sp_poly_class_name(buffer)));
    initial = sp_poly_to_s(buffer);
    if (sp_String_is_immutable((sp_String *)buffer.v.p)) sp_raise_frozen_str(initial);
    sp_str_check_mutable(initial);
  }
  SP_GC_ROOT_STR(initial);
  /* A String handle whose format only appends takes the packed bytes on
     its end, as CRuby's pack does. Packing behind the buffer's bytes and
     writing the whole String back copied the buffer on every call, so a
     message built by repeated packs cost the square of its length. The
     bytes are packed before any reaches the buffer, as the full pack does.
     The buffer keeps its encoding unless the format selects UTF-8, as
     the full pack decides (sp_PolyArray_pack_buffer): the packed bytes are
     binary unless it does. */
  if (sp_rbval_is_string(buffer) && !sp_pack_fmt_seeks(fmt)) {
    const char *r = sp_PolyArray_pack_buffer(sp_poly_to_poly_array(recv), fmt, NULL);
    SP_GC_ROOT_STR(r);
    /* an element's to_int / to_str ran while packing and may have frozen
       the buffer, grown it (its bytes moved) or changed its encoding: check
       it again before any byte reaches it, as the full path's write does
       (sp_String_set_bin), and read its encoding as it is now */
    sp_String *h = (sp_String *)buffer.v.p;
    if (sp_String_is_immutable(h)) sp_raise_frozen_str(h->data);
    sp_str_check_mutable(h->data);
    int binary = sp_str_is_binary(r) && sp_str_is_binary(h->data);
    sp_fd_append_len(h, r, (int64_t)sp_str_byte_len(r));
    sp_String_force_encoding(h, binary);
    return buffer;
  }
  const char *r = sp_PolyArray_pack_buffer(sp_poly_to_poly_array(recv), fmt, initial);
  SP_GC_ROOT_STR(r);
  if (sp_rbval_is_string(buffer)) {
    sp_String_set_bin((sp_String *)buffer.v.p, r);
    sp_String_force_encoding((sp_String *)buffer.v.p, sp_str_is_binary(r));
    return buffer;
  }
  return sp_box_str_new(r);
}

/* ---- Additional cold boxed-value helpers (moved from spinel_rt.h) ---- */

sp_RbVal sp_poly_binop_bad(const char *op, sp_RbVal recv, sp_RbVal arg) {
  /* a program object, or a reopened MatchData */
  if (recv.tag == SP_TAG_OBJ && sp_user_binop_hook && (recv.cls_id >= 0 || recv.cls_id == SP_BUILTIN_MATCHDATA)) {
    sp_bool _h = FALSE;
    sp_RbVal _r = sp_user_binop_hook(op, recv, arg, &_h);
    if (_h) return _r;
  }
  /* a Time or Range whose reopening defines the operator, once:
     the builtin it captured runs inside and comes back here (SP_POLY_RECUR_BHOOK) */
  if (recv.tag == SP_TAG_OBJ && sp_user_binop_hook &&
      (recv.cls_id == SP_BUILTIN_TIME || recv.cls_id == SP_BUILTIN_RANGE) &&
      !sp_poly_recur_seen(SP_POLY_RECUR_BHOOK, sp_bhook_cls_key(recv.cls_id), sp_bhook_op_key(op))) {
    int _bm = sp_poly_recur_push(SP_POLY_RECUR_BHOOK, sp_bhook_cls_key(recv.cls_id), sp_bhook_op_key(op));
    sp_bool _h = FALSE;
    sp_RbVal _r = sp_user_binop_hook(op, recv, arg, &_h);
    sp_poly_recur_pop(_bm);
    if (_h) return _r;
  }
  /* and only a NUMBER asks: String#+ and Array#+ raise for an operand they
     cannot convert, however willing it is to coerce. The check matters more
     now that a #coerce answering a homogeneously-typed pair gets a dispatch
     arm, which is what let `"abc" + obj` reach this at all. */
  if (arg.tag == SP_TAG_OBJ && arg.cls_id >= 0 && sp_user_coerce_hook &&
      (sp_poly_numeric_p(recv) || sp_poly_is_rational(recv) || sp_poly_is_brat(recv) ||
       (recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_COMPLEX &&
        sp_complex_coerce_op_p(op))) &&
      !(recv.tag == SP_TAG_OBJ && recv.cls_id >= 0)) {
    sp_bool _h = FALSE;
    sp_RbVal _r = sp_user_coerce_hook(op, recv, arg, &_h);
    if (_h) return _r;
  }
  const char *rc = sp_poly_class_name(recv);
  /* CRuby names nil, true and false as THEMSELVES here, not as instances of
     their classes -- `[1, 2].reduce(nil, :+)` reads "undefined method '+' for
     nil". sp_nomethod_msg is where that wording already lives. */
  /* (with the receiver and the operand, for NoMethodError#receiver and
     #args, as a compiled call's missing method stages them) */
  if (!sp_poly_has_binop(recv, op)) {
    /* (rooted: staging the operand allocates, and the message is a heap
       String a collection there would take) */
    SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(arg);
    const char *msg = sp_nomethod_msg(op, recv); SP_GC_ROOT_STR(msg);
    sp_raise_cls("NoMethodError", sp_stage_recv_args_msg(msg, recv, 1, (sp_RbVal[]){ arg }));
  }
  /* CRuby names the offending value by its class, EXCEPT nil/true/false, which
     it spells as themselves -- and the two messages disagree about Symbol:
     "no implicit conversion" says Symbol, "can't be coerced" says :sym. */
  if (sp_rbval_is_string(recv) || (recv.tag == SP_TAG_OBJ && sp_poly_is_array_kind(recv.cls_id)))
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into %s",
                                         sp_convert_src_name(arg), rc));
  sp_raise_cls("TypeError", sp_sprintf("%s can't be coerced into %s", sp_cmperr_desc(arg), rc));
}

sp_PolyArray *sp_poly_transpose_rows(sp_PolyArray *a) {
  if (!a || !sp_obj_to_ary_fn) return a;
  sp_int n = a->len, i = 0;
  for (; i < n; i++) if (sp_poly_is_user_obj(a->data[i]) && a->data[i].v.p) break;
  if (i == n) return a;
  SP_GC_ROOT(a);
  sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
  sp_int cols = -1;
  for (sp_int j = 0; j < n; j++) {
    sp_RbVal e = j < a->len ? a->data[j] : sp_box_nil();
    SP_GC_ROOT_RBVAL(e);  /* The converted row lives through the snapshot allocation. */
    if (sp_poly_is_user_obj(e) && e.v.p) {
      sp_RbVal got = sp_obj_to_ary_fn(e); SP_GC_ROOT_RBVAL(got);
      const char *cn = sp_poly_class_name(e);
      if (got.tag == SP_TAG_NIL) {
        /* the class probe answers a Bool where the class has a to_ary */
        if (sp_obj_to_ary_fn((sp_RbVal){ .tag = SP_TAG_OBJ, .cls_id = e.cls_id }).tag == SP_TAG_BOOL)
          sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Array (%s#to_ary gives NilClass)", cn, cn));
        sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Array", cn));
      }
      if (!(got.tag == SP_TAG_OBJ && got.v.p && sp_poly_is_array_kind(got.cls_id)))
        sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Array (%s#to_ary gives %s)", cn, cn, sp_poly_class_name(got)));
      e = got;
    }
    else if (!(e.tag == SP_TAG_OBJ && e.v.p && sp_poly_is_array_kind(e.cls_id))) {
      /* the transpose raises for this row, after the rows before it */
      sp_PolyArray_push(out, e);
      return out;
    }
    sp_int len = sp_poly_arr_len(e);
    if (cols < 0) cols = len;
    else if (len != cols)
      sp_raise_cls("IndexError", sp_sprintf("element size differs (%lld should be %lld)", (long long)len, (long long)cols));
    /* a copy of the row as read now: CRuby takes each row's elements when
       it reads the row, so a later to_ary that changes it changes nothing */
    sp_PolyArray *row = sp_PolyArray_new(); SP_GC_ROOT(row);
    sp_PolyArray_append_all(row, sp_poly_to_poly_array(e));
    sp_PolyArray_push(out, sp_box_poly_array(row));
  }
  return out;
}

sp_int sp_poly_size_n(sp_RbVal v, sp_bool *none) {
  /* MatchData#size is its group count, 0 never: it had no arm */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_MATCHDATA && v.v.p) return sp_MatchData_length((sp_MatchData *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FLOAT_RANGE && v.v.p) { sp_frange_iter_raise((*(sp_FloatRange *)v.v.p), 0); return 0; }  /* a Float range has no size (TypeError) */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_QUEUE && v.v.p) return sp_Queue_size((sp_queue *)v.v.p);
  /* a Range of Times has no size: Time has no #succ */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME_RANGE)
    sp_raise_cls("TypeError", v.v.p && !((sp_TimeRange *)v.v.p)->first ? "can't iterate from NilClass" : "can't iterate from Time");
  { sp_int n = sp_poly_struct_size(v); if (n >= 0) return n; }
  if (v.tag == SP_TAG_NIL || v.tag == SP_TAG_BOOL || v.tag == SP_TAG_FLT ||
      sp_poly_is_user_obj(v) || sp_poly_sizeless_builtin(v) ||
      (v.tag == SP_TAG_CLASS && !sp_poly_root_defines("size")))
    sp_raise_poly_nomethod("size", v);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_IO) {
    /* a File::Stat rides the handle: its size is the stat's */
    if (sp_poly_io_is_stat(v)) { sp_oint n = sp_stat_size((sp_File *)v.v.p); *none = n.nil; return n.v; }
    if (!sp_poly_io_owns(v)) sp_raise_poly_nomethod("size", v);
    return sp_File_size((sp_File *)v.v.p);
  }
  if (v.tag == SP_TAG_INT) return (sp_int)sizeof(sp_int);
  /* an Integer Range's size is its member count, which sp_poly_length has no
     arm for (a Range has no #length) and answered 0; a String Range's is nil */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RANGE && v.v.p)
    return sp_poly_range_count_ck(*(sp_Range *)v.v.p, "size");
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STR_RANGE) { *none = TRUE; return 0; }
  /* ...and so is a Range of the program's objects' (a beginless one cannot
     be iterated): its length read 0 */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OBJ_RANGE && v.v.p) {
    if (((sp_ObjRange *)v.v.p)->first.tag == SP_TAG_NIL) sp_raise_cls("TypeError", "can't iterate from NilClass");
    *none = TRUE; return 0;
  }
  if (v.tag == SP_TAG_BIGINT) return sp_bigint_int_size((sp_Bigint *)v.v.p);
  /* an Enumerator's size is its own (#size), not a length: a boxed
     each_slice(2) enumerator answered 0. A nil size reads as nil; one this
     Integer-or-nil answer cannot hold (Infinity, a Bignum) raises rather
     than read as nil. */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENUMERATOR) {
    sp_RbVal es = sp_Enumerator_size_p(v.v.p);
    if (es.tag == SP_TAG_INT) return es.v.i;
    if (es.tag == SP_TAG_FLT || es.tag == SP_TAG_BIGINT)
      sp_raise_cls("NotImplementedError", sp_sprintf("Enumerator#size: %s on a boxed Enumerator is not an Integer this call can hold", sp_poly_inspect(es)));
    *none = TRUE; return 0;
  }
  /* String#size is String#length: characters, not bytes (#4251) */
  if (sp_rbval_is_string(v)) return sp_rbval_string_bytes(v) ? sp_str_length(sp_rbval_string_bytes(v)) : 0;
  return sp_poly_length(v);
}

sp_int sp_poly_Integer(sp_RbVal v) {
  if (v.tag == SP_TAG_INT) return v.v.i;

  if (v.tag == SP_TAG_BIGINT) {
    /* the Integer slot cannot carry a Bignum: the value when it fits, a
       loud RangeError otherwise, never a number cut to the slot's width */
    sp_Bigint *bg = (sp_Bigint *)v.v.p;
    if (sp_bigint_fits_int(bg)) return (sp_int)sp_bigint_to_int(bg);
    sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
  }
  if (v.tag == SP_TAG_FLT) {
    if (!isfinite(v.v.f))
      sp_raise_cls("FloatDomainError", isnan(v.v.f) ? "NaN" : v.v.f > 0 ? "Infinity" : "-Infinity");
    return sp_float_fit_i(v.v.f);
  }
  if (sp_rbval_is_string(v)) return (sp_int)sp_str_to_i_strict(sp_rbval_string_bytes(v) ? sp_rbval_string_bytes(v) : sp_str_empty);
  /* Integer(Rational) truncates toward zero, as Rational#to_i does: the
     conversion had no Rational arm at all and called a number it can convert
     unconvertible. A Bignum-numerator one answers the slot's RangeError. */
  if (sp_poly_is_rational(v) && v.v.p) { sp_Rational _r = *(sp_Rational *)v.v.p; return _r.den ? _r.num / _r.den : 0; }
  if (sp_poly_is_brat(v) && v.v.p) return sp_poly_to_i(v);
  /* Integer(Complex) is Complex#to_int: the real part, or RangeError. A
     Float real part past the slot is the RangeError Integer(Float) raises
     (sp_float_fit_i); an Integer one converts as Complex#to_i does */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX && v.v.p) {
    sp_Complex c = *(sp_Complex *)v.v.p;
    if (sp_complex_re_is_f(c) && sp_complex_im_f(c) == 0.0 && !sp_complex_im_is_f(c) && isfinite(sp_complex_re_f(c))) return sp_float_fit_i(sp_complex_re_f(c));
    return sp_complex_to_int(c);
  }
  /* a user object converts through its own #to_int / #to_str / #to_i */
  if (sp_poly_is_user_obj(v)) return sp_poly_Integer_ex(v, 0, 1).v;   /* raise: never nil */
  sp_raise_cls("TypeError", sp_sprintf("can't convert %s into Integer", sp_convert_src_name(v)));
  return 0;
}

sp_bool sp_poly_eq_deep(sp_RbVal a, sp_RbVal b) {
  if (sp_poly_recur_seen(SP_POLY_RECUR_EQ, a.v.p, b.v.p)) return TRUE;
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);  /* as sp_PolyArray_eq */
  int mark = sp_poly_recur_push(SP_POLY_RECUR_EQ, a.v.p, b.v.p);
  sp_bool r;
  if (sp_poly_is_array_kind(a.cls_id)) {
    sp_int n = sp_poly_length(a);
    r = (n == sp_poly_length(b));
    for (sp_int i = 0; r && i < n; i++)
      r = sp_poly_rb_equal(sp_poly_arr_get(a, i), sp_poly_arr_get(b, i));
  }
  else if (sp_poly_is_hash_kind(a.cls_id)) {
    /* The same dispatch the caller had, only guarded. Two hashes of DIFFERENT
       variants are compared by the generic cross-variant walk whatever their
       key types are; two of the same variant only reach here when that variant
       has poly values, since the primitive-keyed ones keep their own cases in
       sp_poly_eq and cannot hold a container at all. Each variant is named;
       one added later and not listed here takes the cross-variant walk, which
       is right for any two variants, only slower. */
    if (a.cls_id != b.cls_id)                      r = sp_poly_hash_eq_cross(a, b, FALSE);
    else if (a.cls_id == SP_BUILTIN_STR_POLY_HASH) r = sp_StrPolyHash_eq((sp_StrPolyHash *)a.v.p, (sp_StrPolyHash *)b.v.p);
    else if (a.cls_id == SP_BUILTIN_SYM_POLY_HASH) r = sp_SymPolyHash_eq((sp_SymPolyHash *)a.v.p, (sp_SymPolyHash *)b.v.p);
    else if (a.cls_id == SP_BUILTIN_POLY_POLY_HASH) r = sp_PolyPolyHash_eq((sp_PolyPolyHash *)a.v.p, (sp_PolyPolyHash *)b.v.p);
    else                                           r = sp_poly_hash_eq_cross(a, b, FALSE);
  }
  else if (sp_obj_eq_hook) r = sp_obj_eq_hook(a, b);
  else r = FALSE;   /* unreachable while the hook is installed: sp_poly_eq's
                       object arm checks it first, and sp_poly_eq_slow only
                       reaches deep through that same guard -- here so a
                       program with no hook folds this arm away whole instead
                       of leaving a call through a constant NULL (an Xtensa
                       link fails such a folded callx8 as a dangerous
                       relocation) */
  sp_poly_recur_pop(mark);
  return r;
}

void sp_sort_idx_merge(sp_int *idx, const sp_RbVal *keys, sp_int n, sp_int *tmp) {
  sp_int *src = idx, *dst = tmp;
  for (sp_int width = 1; width < n; width *= 2) {
    for (sp_int lo = 0; lo < n; lo += 2 * width) {
      sp_int mid = lo + width < n ? lo + width : n;
      sp_int hi = lo + 2 * width < n ? lo + 2 * width : n;
      sp_int i = lo, j = mid, k = lo;
      while (i < mid && j < hi) {
        sp_bool ok; sp_int c = sp_poly_cmp(keys[src[i]], keys[src[j]], &ok);
        if (!ok || c <= 0) dst[k++] = src[i++];   /* left wins ties -> stable */
        else dst[k++] = src[j++];
      }
      while (i < mid) dst[k++] = src[i++];
      while (j < hi) dst[k++] = src[j++];
    }
    sp_int *t = src; src = dst; dst = t;   /* ping-pong buffers; no per-level copy */
  }
  if (src != idx) for (sp_int x = 0; x < n; x++) idx[x] = src[x];   /* odd #levels: result is in tmp */
}

void sp_sort_idx_merge_ck(sp_int *idx, const sp_RbVal *keys, sp_int n, sp_int *tmp) {
  sp_int *src = idx, *dst = tmp;
  for (sp_int width = 1; width < n; width *= 2) {
    for (sp_int lo = 0; lo < n; lo += 2 * width) {
      sp_int mid = lo + width < n ? lo + width : n;
      sp_int hi = lo + 2 * width < n ? lo + 2 * width : n;
      sp_int i = lo, j = mid, k = lo;
      while (i < mid && j < hi) {
        sp_oint c = sp_sort_key_cmp(keys[src[i]], keys[src[j]]);
        if (SP_UNLIKELY(c.nil)) sp_sort_cmp_failed(keys[src[i]], keys[src[j]]);
        if (c.v <= 0) dst[k++] = src[i++];   /* left wins ties -> stable */
        else dst[k++] = src[j++];
      }
      while (i < mid) dst[k++] = src[i++];
      while (j < hi) dst[k++] = src[j++];
    }
    sp_int *t = src; src = dst; dst = t;   /* ping-pong buffers; no per-level copy */
  }
  if (src != idx) for (sp_int x = 0; x < n; x++) idx[x] = src[x];   /* odd #levels: result is in tmp */
}

sp_RbVal sp_num_clamp(sp_RbVal v, sp_RbVal lo, sp_RbVal hi) {
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(lo); SP_GC_ROOT_RBVAL(hi);
  /* a nil bound is an open side (CRuby): it took part in the double
     comparison as 0.0, and was even handed back as the clamped value */
  int has_lo = lo.tag != SP_TAG_NIL, has_hi = hi.tag != SP_TAG_NIL;
  sp_bool ok;
  if (has_lo && has_hi) {
    sp_int lh = sp_poly_cmp(lo, hi, &ok);
    if (!ok)
      sp_raise_cls("ArgumentError", sp_sprintf("comparison of %s with %s failed", sp_poly_class_name(lo), sp_poly_cmp_err_repr(hi)));
    /* CRuby raises only for a STRICT ordering violation: `5.clamp(5, 5)`
       answers 5, not an ArgumentError (equal bounds are a valid, empty
       range). The old wording ("less than or equal to") implied the
       opposite; corrected here to match CRuby's own exact message,
       though the `> 0` check below was already the correct boundary. */
    if (lh > 0)
      sp_raise_cls("ArgumentError", "min argument must be less than or equal to max argument");
  }
  if (has_lo) {
    sp_int vl = sp_poly_cmp(v, lo, &ok);
    if (!ok)
      sp_raise_cls("ArgumentError", sp_sprintf("comparison of %s with %s failed", sp_poly_class_name(v), sp_poly_cmp_err_repr(lo)));
    if (vl < 0) return lo;
  }
  if (has_hi) {
    sp_int vh = sp_poly_cmp(v, hi, &ok);
    if (!ok)
      sp_raise_cls("ArgumentError", sp_sprintf("comparison of %s with %s failed", sp_poly_class_name(v), sp_poly_cmp_err_repr(hi)));
    if (vh > 0) return hi;
  }
  return v;
}

sp_RbVal sp_splat_to_array(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return sp_box_poly_array(sp_PolyArray_new());
  if (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id)) return v;
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_MATCHDATA && v.v.p) return sp_box_poly_array(sp_MatchData_to_a((sp_MatchData *)v.v.p));
  if (v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id)) return sp_box_poly_array(sp_poly_to_a_arr(v));
  /* a Float Range (a Float or nil begin) cannot iterate: its to_a raises */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FLOAT_RANGE && v.v.p) sp_frange_iter_raise(*(sp_FloatRange *)v.v.p, 1);
  if (v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_STR_RANGE || v.cls_id == SP_BUILTIN_OBJ_RANGE ||
                              (v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p)))
    return sp_box_poly_array(sp_enum_items_from(v));
  /* an object is held across its to_a and the wrapping Array's allocation:
     the caller's copy of it is not a root */
  SP_GC_ROOT_RBVAL(v);
  if (v.tag == SP_TAG_OBJ && v.v.p &&
      (v.cls_id == SP_BUILTIN_OBJECT || v.cls_id == SP_BUILTIN_BASIC_OBJECT)) {
    sp_Object *obj = (sp_Object *)v.v.p;
    if (obj->singleton_to_a) {
      sp_RbVal a = obj->singleton_to_a(v);
      if (a.tag == SP_TAG_NIL) {
        sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
        sp_PolyArray_push(r, v); return sp_box_poly_array(r);
      }
      if (a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id)) return a;
      const char *cn = v.cls_id == SP_BUILTIN_BASIC_OBJECT ? "BasicObject" : "Object";
      sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Array (%s#to_a gives %s)",
        cn, cn, sp_poly_class_name(a)));
    }
  }
  /* a program object answers its own #to_a, through the generated hook; one
     without it, or whose #to_a answers nil, wraps */
  if (sp_poly_is_user_obj(v) && v.v.p && sp_obj_to_a_fn) {
    sp_RbVal a = sp_obj_to_a_fn(v);
    if (a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id)) return a;
    if (a.tag != SP_TAG_NIL) {
      const char *cn = sp_poly_class_name(v);
      sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Array (%s#to_a gives %s)",
        cn, cn, sp_poly_class_name(a)));
    }
  }
  { sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r); sp_PolyArray_push(r, v); return sp_box_poly_array(r); }
}

void sp_poly_arr_writeback(sp_RbVal orig, sp_PolyArray *work) {
  SP_GC_ROOT_RBVAL(orig);
  SP_GC_ROOT(work);
  if (orig.tag != SP_TAG_OBJ || !work) return;
  switch (orig.cls_id) {
    case SP_BUILTIN_INT_ARRAY: {
      sp_IntArray *a = (sp_IntArray *)orig.v.p;
      for (sp_int i = 0; i < work->len; i++) sp_poly_arr_fit_check(orig.cls_id, work->data[i]);
      a->start = 0; a->len = 0;
      sp_IntArray_drop_nilbits(a);
      for (sp_int i = 0; i < work->len; i++) sp_IntArray_push_o(a, sp_poly_as_int_or_nil(work->data[i]));
      return;
    }
    case SP_BUILTIN_SYM_ARRAY: {
      sp_IntArray *a = (sp_IntArray *)orig.v.p;
      for (sp_int i = 0; i < work->len; i++) sp_poly_arr_fit_check(orig.cls_id, work->data[i]);
      a->start = 0; a->len = 0;
      for (sp_int i = 0; i < work->len; i++) sp_IntArray_push(a, work->data[i].v.i);
      return;
    }
    case SP_BUILTIN_FLT_ARRAY: {
      sp_FloatArray *a = (sp_FloatArray *)orig.v.p;
      for (sp_int i = 0; i < work->len; i++) sp_poly_arr_fit_check(orig.cls_id, work->data[i]);
      a->len = 0;
      sp_FloatArray_drop_nilbits(a);
      for (sp_int i = 0; i < work->len; i++) sp_FloatArray_push_o(a, sp_unbox_ofloat(work->data[i]));
      return;
    }
    case SP_BUILTIN_STR_ARRAY: {
      sp_StrArray *a = (sp_StrArray *)orig.v.p;
      for (sp_int i = 0; i < work->len; i++) sp_poly_arr_fit_check(orig.cls_id, work->data[i]);
      sp_gc_wb((void *)a);
      a->len = 0;
      for (sp_int i = 0; i < work->len; i++) sp_StrArray_push_e(a, sp_String_new_shared(sp_poly_to_s(work->data[i])));
      return;
    }
    case SP_BUILTIN_PTR_ARRAY: {
      /* a pointer array takes back its own kind of element, checked one by
         one before anything is stored (#4486) */
      sp_PtrArray *a = (sp_PtrArray *)orig.v.p;
      for (sp_int i = 0; i < work->len; i++) (void)sp_PtrArray_elem_unbox(a, work->data[i]);
      sp_gc_wb((void *)a);
      a->len = 0;
      for (sp_int i = 0; i < work->len; i++) sp_PtrArray_push(a, sp_PtrArray_elem_unbox(a, work->data[i]));
      return;
    }
    default: return;   /* POLY_ARRAY: same storage; others: nothing to do */
  }
}

const char *sp_poly_join(sp_RbVal a, const char *sep) {
  if (a.tag != SP_TAG_OBJ) return sp_poly_to_s(a);
  /* Rooted the way sp_PolyArray_join below already roots its own pair: every
     arm here allocates -- the int arm builds a string and converts a number
     per element -- and the array is reachable only through this boxed
     parameter, so a collection freed it and the walk read `ar->data` out of
     memory the sweep had taken. */
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_STR(sep);
  /* `.join` on a poly value is Array#join here, but a Thread carried in a poly
     slot (e.g. `threads.each(&:join)`, where the thread array boxed to poly)
     means Thread#join: run it to completion. Its result (the thread) is almost
     always discarded, so yield the empty string for the const char* surface. */
  if (a.cls_id == SP_BUILTIN_THREAD) { sp_Thread_join((sp_thread *)a.v.p); return sp_str_empty; }
  switch (a.cls_id) {
    case SP_BUILTIN_STR_ARRAY: return sp_StrArray_join((sp_StrArray *)a.v.p, sep);
    case SP_BUILTIN_POLY_ARRAY: return sp_PolyArray_join((sp_PolyArray *)a.v.p, sep);
    case SP_BUILTIN_PTR_ARRAY: return sp_PolyArray_join(sp_PtrArray_to_poly((sp_PtrArray *)a.v.p), sep);
    case SP_BUILTIN_INT_ARRAY: {
      sp_IntArray *ar = (sp_IntArray *)a.v.p;
      if (!ar || ar->len == 0) {
        char *r = sp_str_alloc(0);
        sp_str_mark_ascii7(r);
        return r;
      }
      sp_int n = ar->len;
      size_t sl = sep ? sp_str_byte_len(sep) : 0;
      int sep_bin = sl > 0 ? sp_str_is_binary(sep) : 0;
      int sep_a7 = sl == 0 ? 1 : (sp_str_is_ascii7(sep) || sp_bytes_all_ascii(sep, sl));
      size_t total = 0;
      int st = 0;
      int acc_non_ascii = 0;
      if (sl > 0 && n > 1) {
        if ((size_t)(n - 1) > SIZE_MAX / sl) sp_oom_die();
        total = (size_t)(n - 1) * sl;
        sp_join_enc_step(&st, &acc_non_ascii, sep, sl, sep_bin, sep_a7);
      }
      const sp_int *d = ar->data + ar->start;
      if (SP_UNLIKELY(ar->nilbits != NULL)) {
        for (sp_int i = 0; i < n; i++) {
          if (sp_IntArray_elem_nil(ar, i)) continue;
          sp_int iv = d[i];
          uint64_t u = iv < 0 ? (uint64_t)(-(iv + 1)) + 1 : (uint64_t)iv;
          size_t nd = (size_t)sp_u64_ndigits(u) + (iv < 0);
          if (total > SIZE_MAX - nd) sp_oom_die();
          total += nd;
        }
      } else {
        for (sp_int i = 0; i < n; i++) {
          sp_int iv = d[i];
          uint64_t u = iv < 0 ? (uint64_t)(-(iv + 1)) + 1 : (uint64_t)iv;
          size_t nd = (size_t)sp_u64_ndigits(u) + (iv < 0);
          if (total > SIZE_MAX - nd) sp_oom_die();
          total += nd;
        }
      }
      char *r = sp_str_alloc(total);
      char *p = r;
      d = ar->data + ar->start;
      if (SP_UNLIKELY(ar->nilbits != NULL)) {
        for (sp_int i = 0; i < n; i++) {
          if (i > 0 && sl > 0) { memcpy(p, sep, sl); p += sl; }
          if (!sp_IntArray_elem_nil(ar, i)) p = sp_w_int(p, d[i]);
        }
      } else {
        for (sp_int i = 0; i < n; i++) {
          if (i > 0 && sl > 0) { memcpy(p, sep, sl); p += sl; }
          p = sp_w_int(p, d[i]);
        }
      }
      if (st == 1 && total > 0) sp_str_mark_binary(r);
      if (!acc_non_ascii) sp_str_mark_ascii7(r);
      return r;
    }
    /* a Float or Symbol array had no arm and joined as its inspect text: a
       row of a nested Float table is boxed as one (#4486) */
    case SP_BUILTIN_FLT_ARRAY: case SP_BUILTIN_SYM_ARRAY:
      return sp_PolyArray_join(sp_poly_to_poly_array(a), sep);
    default: return sp_poly_to_s(a);
  }
}

sp_SymPolyHash *sp_md_deconstruct_keys(sp_MatchData *m, sp_RbVal keys) {
  if (keys.tag == SP_TAG_NIL) return sp_md_named_captures_sym(m);
  SP_GC_ROOT(m); SP_GC_ROOT_RBVAL(keys);   /* read after the hash's allocation */
  /* only an Array of Symbols selects keys; anything else is a TypeError (#3643) */
  if (!(keys.tag == SP_TAG_OBJ && sp_poly_is_array_kind(keys.cls_id)))
    sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Array or nil)",
                                         sp_poly_class_name(keys)));
  sp_SymPolyHash *h = sp_SymPolyHash_new();
  if (!m) return h;
  SP_GC_ROOT(h);
  int nnamed = re_num_named(m->pat);
  sp_int klen = sp_poly_length(keys);
  if (klen > nnamed) return h;
  for (sp_int i = 0; i < klen; i++) {
    sp_RbVal k = sp_poly_arr_get(keys, i);
    if (k.tag != SP_TAG_SYM)
      sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Symbol)",
                                           sp_poly_class_name(k)));
    const char *kn = sp_sym_to_s((sp_sym)k.v.i);
    int found = 0;
    for (int j = 0; j < nnamed; j++) {
      int g = -1;
      const char *nm = re_named_name(m->pat, j, &g);
      if (nm && strcmp(nm, kn) == 0) {
        g = sp_re_name_group(m->pat, nm, m->caps, m->ncap * 2);
        sp_SymPolyHash_set(h, (sp_sym)k.v.i, sp_MatchData_aref_box(m, g));
        found = 1;
        break;
      }
    }
    if (!found) break;
  }
  return h;
}

/* `o[k]` on a boxed program object whose class has no `[]` (the call
   takes this helper only when no program class defines one) and that is
   no Struct or Data, whose members the read answers: CRuby's
   NoMethodError, where the read answered nil. */
static void sp_poly_obj_aref_chk(sp_RbVal v) {
  if (sp_poly_is_user_obj(v) && sp_poly_struct_size(v) < 0) sp_raise_poly_nomethod("[]", v);
}
sp_RbVal sp_poly_get_sym(sp_RbVal v, sp_sym key) {
  if (sp_poly_is_warning(v)) return sp_box_bool(sp_warning_aref(sp_warning_sym_name(key)));
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_THREAD)
    return sp_Thread_tls_get((sp_thread *)v.v.p, key);
  if (sp_poly_is_call_aref(v)) return sp_poly_call_aref(v, sp_box_sym(key));
  sp_poly_coll_chk(v, "[]");
  if (v.tag != SP_TAG_OBJ) {
    /* A Symbol is no index of a String, nor of a Symbol, whose [] is its
       String's: CRuby's TypeError, where the read answered nil. */
    if (sp_rbval_is_string(v) || v.tag == SP_TAG_SYM)
      sp_raise_cls("TypeError", SPL("no implicit conversion of Symbol into Integer"));
    return sp_box_nil();
  }
  switch (v.cls_id) {
    case SP_BUILTIN_STRBUF: sp_raise_cls("TypeError", SPL("no implicit conversion of Symbol into Integer"));   /* a shared String */
    case SP_BUILTIN_CURRY: return sp_curry_call_poly((sp_Curry *)v.v.p, 1, (sp_RbVal[]){sp_box_sym(key)});
    case SP_BUILTIN_SYM_POLY_HASH: return sp_SymPolyHash_get((sp_SymPolyHash*)v.v.p, key);
    case SP_BUILTIN_POLY_POLY_HASH: return sp_PolyPolyHash_get((sp_PolyPolyHash*)v.v.p, sp_box_sym(key));
    case SP_BUILTIN_MATCHDATA: return v.v.p ? sp_poly_md_group((sp_MatchData *)v.v.p, sp_box_sym(key)) : sp_box_nil();
    /* a Symbol is no key of a String- or Integer-keyed Hash: a miss */
    case SP_BUILTIN_STR_POLY_HASH: case SP_BUILTIN_STR_STR_HASH: case SP_BUILTIN_STR_INT_HASH:
    case SP_BUILTIN_INT_INT_HASH: case SP_BUILTIN_INT_STR_HASH:
      return sp_poly_hash_foreign_miss(v, sp_box_sym(key));
    /* an OpenStruct read as poly (e.g. returned from a method that can also
       return an int): `o[:k]` is the member value (#3193). */
    case SP_BUILTIN_OPENSTRUCT: return sp_OpenStruct_get((sp_OpenStruct*)v.v.p, key);
    default: break;
  }
  /* A Struct / Data read out of a poly container still answers `o[:member]`:
     the member table is the same one #to_h walks, so go through that rather
     than returning nil for every subscript (#3369). */
  if (v.cls_id >= 0 && sp_obj_to_h_fn) {
    sp_RbVal h = sp_obj_to_h_fn(v);
    if (h.tag == SP_TAG_OBJ && h.cls_id == SP_BUILTIN_SYM_POLY_HASH)
      return sp_SymPolyHash_get((sp_SymPolyHash *)h.v.p, key);
  }
  else if (sp_poly_is_array_kind(v.cls_id)) {
    /* An Array indexed by a Symbol is a TypeError, as the store raises it
       (sp_poly_set_sym): the read answered nil. */
    sp_raise_cls("TypeError", SPL("no implicit conversion of Symbol into Integer"));
  }
  sp_poly_obj_aref_chk(v);
  return sp_box_nil();
}

sp_RbVal sp_poly_insert(sp_RbVal v, sp_int i, sp_RbVal x) {
  /* String#insert on a boxed receiver: splice at a character index, where a
     negative index counts from the end AFTER the last character (#3445);
     one past the start is the splice's IndexError, as the typed insert's */
  if (sp_rbval_is_string(v)) {
    const char *s = sp_rbval_string_bytes(v);
    if (!s) s = (&("\xff")[1]);
    if (i == -1) i = (sp_int)sp_str_length(s);
    else if (i < 0) i++;
    return sp_poly_str_become(v, sp_str_splice_at(s, i, 0, sp_poly_arg_str_chk(x), 0));
  }
  if (v.tag == SP_TAG_OBJ && v.v.p) {
    /* frozen before the element kind: a FrozenError, not a TypeError */
    if (sp_poly_is_array_kind(v.cls_id) && sp_poly_frozen(v)) sp_raise_frozen_array_v(v);
    switch (v.cls_id) {
      case SP_BUILTIN_INT_ARRAY:
        sp_IntArray_insert_nilable((sp_IntArray *)v.v.p, i, sp_poly_elem_i(x));
        return v;
      case SP_BUILTIN_FLT_ARRAY:
        sp_FloatArray_insert_nilable((sp_FloatArray *)v.v.p, i, sp_poly_elem_f(x));
        return v;
      case SP_BUILTIN_STR_ARRAY:
        sp_StrArray_insert_e((sp_StrArray *)v.v.p, i, sp_poly_elem_e(x));
        return v;
      case SP_BUILTIN_POLY_ARRAY:
        sp_PolyArray_insert((sp_PolyArray *)v.v.p, i, x);
        return v;
      case SP_BUILTIN_PTR_ARRAY: {
        /* the pointer-array mutators work through the boxed elements and
           write back: identity kept, a foreign element refused (#4486) */
        SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(x);
        sp_PolyArray *p = sp_PtrArray_to_poly((sp_PtrArray *)v.v.p); SP_GC_ROOT(p);
        sp_PolyArray_insert(p, i, x);
        sp_poly_arr_writeback(v, p);
        return v;
      }
      default: break;
    }
  }
  sp_raise_nomethod(sp_nomethod_msg("insert", v));
  return sp_box_nil();
}

sp_RbVal sp_poly_insert_any(sp_RbVal v, sp_RbVal i, sp_RbVal x) {
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(x);
  sp_poly_ary_index_recv_chk(v, "insert", 2);
  return sp_poly_insert(v, sp_poly_arg_int_chk(i), x);
}

sp_RbVal sp_poly_delete_at(sp_RbVal v, sp_int i) {
  if (v.tag == SP_TAG_OBJ && v.v.p) {
    switch (v.cls_id) {
      case SP_BUILTIN_INT_ARRAY: {
        sp_IntArray *a = (sp_IntArray *)v.v.p;
        return sp_box_oint(sp_IntArray_delete_at_o(a, i));
      }
      case SP_BUILTIN_SYM_ARRAY: {
        sp_IntArray *a = (sp_IntArray *)v.v.p;
        sp_oint r = sp_IntArray_delete_at_o(a, i);
        return r.nil ? sp_box_nil() : sp_box_sym((sp_sym)r.v);
      }
      case SP_BUILTIN_FLT_ARRAY: {
        sp_FloatArray *a = (sp_FloatArray *)v.v.p;
        return sp_box_ofloat(sp_FloatArray_delete_at_o(a, i));
      }
      case SP_BUILTIN_STR_ARRAY: {
        sp_strelem r = sp_StrArray_delete_at_e((sp_StrArray *)v.v.p, i);
        return r ? SP_SEBOX(r) : sp_box_nil();
      }
      case SP_BUILTIN_POLY_ARRAY:
        return sp_PolyArray_delete_at((sp_PolyArray *)v.v.p, i);
      case SP_BUILTIN_PTR_ARRAY: {
        sp_PtrArray *a = (sp_PtrArray *)v.v.p;
        sp_int i2 = i < 0 ? i + a->len : i;
        if (i2 < 0 || i2 >= a->len) return sp_box_nil();
        if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_PTR_ARRAY); return sp_box_nil(); }
        sp_RbVal r = sp_PtrArray_elem_box(a, a->data[i2]);
        sp_gc_wb((void *)a);
        memmove(a->data + i2, a->data + i2 + 1, (size_t)(a->len - i2 - 1) * sizeof(void *));
        a->len--;
        return r;
      }
      default: break;
    }
  }
  sp_raise_nomethod(sp_nomethod_msg("delete_at", v));
  return sp_box_nil();
}

sp_RbVal sp_poly_delete_at_any(sp_RbVal v, sp_RbVal i) {
  SP_GC_ROOT_RBVAL(v);
  sp_poly_ary_index_recv_chk(v, "delete_at", 1);
  return sp_poly_delete_at(v, sp_poly_arg_int_chk(i));
}

sp_RbVal sp_poly_get_str(sp_RbVal v, const char *key) {
  if (sp_poly_is_warning(v)) { sp_warning_str_cat(); return sp_box_nil(); }
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_THREAD) {
    SP_GC_ROOT_RBVAL(v);
    return sp_Thread_tls_get((sp_thread *)v.v.p, sp_thread_local_key_bytes(key));
  }
  /* MatchData#["name"]: the named group */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_MATCHDATA && v.v.p) {
    const char *g = sp_MatchData_aref_name((sp_MatchData *)v.v.p, key ? key : "");
    return g ? sp_box_str_new(g) : sp_box_nil();
  }
  /* A match is a new mutable String, with the needle's encoding. */
  if (sp_rbval_is_string(v))
    return sp_box_nullable_obj(sp_str_slice_key(sp_rbval_string_bytes(v), key), SP_BUILTIN_STRBUF);
  if (sp_poly_is_call_aref(v)) {
    SP_GC_ROOT_RBVAL(v);
    return sp_poly_call_aref(v, sp_box_str_new(key));
  }
  sp_poly_coll_chk(v, "[]");
  if (v.tag != SP_TAG_OBJ) return sp_box_nil();
  switch (v.cls_id) {
    case SP_BUILTIN_CURRY: {
      SP_GC_ROOT_RBVAL(v);
      return sp_curry_call_poly((sp_Curry *)v.v.p, 1, (sp_RbVal[]){sp_box_str_new(key)});
    }
    case SP_BUILTIN_STR_POLY_HASH: return sp_StrPolyHash_get((sp_StrPolyHash*)v.v.p, key);
    case SP_BUILTIN_STR_STR_HASH: { sp_strelem s = sp_StrStrHash_get_e((sp_StrStrHash*)v.v.p, key); return s ? SP_SEBOX(s) : sp_box_nil(); }
    case SP_BUILTIN_STR_INT_HASH: return sp_box_oint(sp_StrIntHash_oget((sp_StrIntHash*)v.v.p, key));
    case SP_BUILTIN_POLY_POLY_HASH: {
      SP_GC_ROOT_RBVAL(v);
      return sp_PolyPolyHash_get((sp_PolyPolyHash*)v.v.p, sp_box_str_new(key));
    }
    /* OpenStruct#["name"] is the member of that name, as with a Symbol */
    case SP_BUILTIN_OPENSTRUCT: return key ? sp_OpenStruct_get((sp_OpenStruct*)v.v.p, sp_sym_intern(key)) : sp_box_nil();
    /* a String is no key of a Symbol- or Integer-keyed Hash: a miss */
    case SP_BUILTIN_SYM_POLY_HASH: case SP_BUILTIN_INT_INT_HASH: case SP_BUILTIN_INT_STR_HASH: {
      SP_GC_ROOT_RBVAL(v);
      return sp_poly_hash_foreign_miss(v, sp_box_str_new(key));
    }
    default: break;
  }
  /* Struct#["member"] names the member, like the symbol form (#3369) */
  if (v.cls_id >= 0 && sp_obj_to_h_fn && key)
    return sp_poly_get_sym(v, sp_sym_intern(key));
  /* nor is a String an Array's index (sp_poly_set_str) */
  if (sp_poly_is_array_kind(v.cls_id))
    sp_raise_cls("TypeError", SPL("no implicit conversion of String into Integer"));
  sp_poly_obj_aref_chk(v);
  return sp_box_nil();
}

sp_int sp_poly_arr_len_ex_slow(sp_RbVal a) {
  if (a.tag != SP_TAG_OBJ) return 0;
  if (sp_enum_is_walker(a)) return sp_enum_walk_len(a);
  if (a.cls_id == SP_BUILTIN_OBJ_RANGE && a.v.p && ((sp_ObjRange *)a.v.p)->wbuf) return sp_orange_walk_len((sp_ObjRange *)a.v.p);
  /* a finite materialized Enumerator is its items: read as none, any?, all?,
     none? and one? on a boxed one counted nothing and answered as if empty */
  { sp_PolyArray *fi = sp_enum_finite_items(a); if (fi) return fi->len; }
  switch (a.cls_id) {
    /* (counted in unsigned, sp_range_count: last - first + 1 wrapped for a
       range of 2**63 members or more, and the walk took none of them) */
    case SP_BUILTIN_RANGE: { sp_Range *r = (sp_Range *)a.v.p; if (r->noend) return INTPTR_MAX; return sp_range_count(*r); }
    default:
      /* EVERY hash kind, not just the poly-valued three. sp_poly_each_elem
         renders a pair for all of them, and this length gated the loop: a
         String-keyed Hash reaching a poly `each` iterated zero times and the
         block simply never ran, silently (#4041). */
      if (sp_poly_is_hash_kind(a.cls_id)) return sp_poly_length(a);
      return sp_poly_arr_len(a);
  }
}

static sp_bool sp_eql_strict_obj_inner(sp_RbVal a, sp_RbVal b, int hash_key) {
  if (b.tag == SP_TAG_OBJ && a.v.p == b.v.p && a.cls_id == b.cls_id) return TRUE;
  /* a program object's own eql? takes any argument */
  if (sp_poly_is_user_obj(a)) {
    if (b.tag == SP_TAG_OBJ && sp_poly_recur_seen(SP_POLY_RECUR_EQ, a.v.p, b.v.p)) return TRUE;
    int mark = sp_poly_recur_push(SP_POLY_RECUR_EQ, a.v.p, b.tag == SP_TAG_OBJ ? b.v.p : NULL);
    sp_RbVal u = sp_box_nil();
    sp_bool r = FALSE;
    sp_bool h = FALSE;
    if (sp_user_eql_hook) u = sp_user_eql_hook("eql?", a, b, &h);
    if (h) r = sp_poly_truthy(u);
    /* a Struct or Data value: its members, eql? (the generated hook) */
    else if (b.tag == SP_TAG_OBJ && a.cls_id == b.cls_id && sp_obj_eql_hook) r = sp_obj_eql_hook(a.cls_id, a.v.p, b.v.p);
    sp_poly_recur_pop(mark);
    return r;
  }
  if (b.tag != SP_TAG_OBJ) return FALSE;
  /* Rational#eql?: a Rational of the same value, either representation */
  if ((sp_poly_is_rational(a) || sp_poly_is_brat(a)) && (sp_poly_is_rational(b) || sp_poly_is_brat(b))) {
    if (!a.v.p || !b.v.p) return FALSE;
    return sp_poly_is_brat(a) || sp_poly_is_brat(b) ? sp_brat_cmp_poly(a, b) == 0
                                                    : sp_rational_eq(*(sp_Rational *)a.v.p, *(sp_Rational *)b.v.p);
  }
  int ary = sp_poly_is_array_kind(a.cls_id), hsh = sp_poly_is_hash_kind(a.cls_id);
  if (ary || hsh) {
    if (ary ? !sp_poly_is_array_kind(b.cls_id) : !sp_poly_is_hash_kind(b.cls_id)) return FALSE;
    sp_int n = sp_poly_length(a);
    if (n != sp_poly_length(b)) return FALSE;
    if (sp_poly_recur_seen(SP_POLY_RECUR_EQ, a.v.p, b.v.p)) return TRUE;
    int mark = sp_poly_recur_push(SP_POLY_RECUR_EQ, a.v.p, b.v.p);
    sp_bool r = TRUE;
    for (sp_int i = 0; r && i < n; i++) {
      if (ary) { r = sp_eql_strict_inner(sp_poly_arr_get(a, i), sp_poly_arr_get(b, i), hash_key); continue; }
      sp_RbVal k, va, vb; sp_bool found;
      sp_poly_hash_pair(a, i, &k, &va);
      vb = sp_poly_hash_probe(b, k, &found);
      r = found && sp_eql_strict_inner(va, vb, hash_key);
    }
    sp_poly_recur_pop(mark);
    return r;
  }
  if (!a.v.p || !b.v.p) return FALSE;
  if (a.cls_id != b.cls_id) {
    if (a.cls_id == SP_BUILTIN_RANGE && b.cls_id == SP_BUILTIN_FLOAT_RANGE)
      return sp_range_frange_eql(*(sp_Range *)a.v.p, *(sp_FloatRange *)b.v.p);
    if (a.cls_id == SP_BUILTIN_FLOAT_RANGE && b.cls_id == SP_BUILTIN_RANGE)
      return sp_range_frange_eql(*(sp_Range *)b.v.p, *(sp_FloatRange *)a.v.p);
    return FALSE;
  }
  switch (a.cls_id) {
    case SP_BUILTIN_COMPLEX: {   /* each part's class too: Complex(1, 0) is not eql? to Complex(1.0, 0) */
      return sp_complex_eql((sp_Complex *)a.v.p, (sp_Complex *)b.v.p);
    }
    case SP_BUILTIN_TIME: {
      sp_Time *x = (sp_Time *)a.v.p, *y = (sp_Time *)b.v.p;
      return x->tv_sec == y->tv_sec && x->tv_nsec == y->tv_nsec;
    }
    case SP_BUILTIN_TMS: {
      sp_Tms *x = (sp_Tms *)a.v.p, *y = (sp_Tms *)b.v.p;
      return x->utime == y->utime && x->stime == y->stime && x->cutime == y->cutime && x->cstime == y->cstime;
    }
    case SP_BUILTIN_RANGE: return sp_range_eql(*(sp_Range *)a.v.p, *(sp_Range *)b.v.p);
    case SP_BUILTIN_FLOAT_RANGE: {
      sp_FloatRange *x = (sp_FloatRange *)a.v.p, *y = (sp_FloatRange *)b.v.p;
      return x->first == y->first && x->last == y->last && (!x->excl) == (!y->excl);
    }
    case SP_BUILTIN_STR_RANGE: return sp_srange_eq(sp_srange_value(a.v.p), sp_srange_value(b.v.p));
    case SP_BUILTIN_TIME_RANGE: return sp_trange_eq((sp_TimeRange *)a.v.p, (sp_TimeRange *)b.v.p);
    case SP_BUILTIN_OBJ_RANGE: {
      const sp_ObjRange *ra = (const sp_ObjRange *)a.v.p, *rb = (const sp_ObjRange *)b.v.p;
      return ra->excl == rb->excl &&
             sp_eql_strict_inner(ra->first, rb->first, hash_key) &&
             sp_eql_strict_inner(ra->last, rb->last, hash_key);
    }
    case SP_BUILTIN_OPENSTRUCT: {   /* its member table's eql? */
      sp_SymPolyHash *x = ((sp_OpenStruct *)a.v.p)->tbl, *y = ((sp_OpenStruct *)b.v.p)->tbl;
      if (!x || !y) return x == y;
      if (x->len != y->len) return FALSE;
      if (sp_poly_recur_seen(SP_POLY_RECUR_EQ, a.v.p, b.v.p)) return TRUE;
      int mark = sp_poly_recur_push(SP_POLY_RECUR_EQ, a.v.p, b.v.p);
      sp_bool r = TRUE;
      for (sp_int i = 0; r && i < x->len; i++) {
        sp_sym k = x->order[i];
        sp_int xi = sp_SymPolyHash_find_slot(x, k);
        sp_int yi = sp_SymPolyHash_find_slot(y, k);
        r = xi >= 0 && yi >= 0 &&
            sp_eql_strict_inner(x->vals[xi], y->vals[yi], hash_key);
      }
      sp_poly_recur_pop(mark);
      return r;
    }
    case SP_BUILTIN_REGEX: return sp_re_eq(a.v.p, b.v.p);
    case SP_BUILTIN_METHOD: {   /* the same receiver's same method, as a Hash key compares them */
      return sp_bm_same((sp_BoundMethod *)a.v.p, (sp_BoundMethod *)b.v.p);
    }
    case SP_BUILTIN_PROC: return sp_proc_root((sp_Proc *)a.v.p) == sp_proc_root((sp_Proc *)b.v.p);   /* a dup or clone is the same key */
    default: return FALSE;   /* identity, checked above */
  }
}

static sp_bool sp_eql_strict_inner(sp_RbVal a, sp_RbVal b, int hash_key) {
  if (sp_aseq_boxed_p(a) && sp_aseq_boxed_p(b)) return sp_aseq_eq((sp_Enumerator *)a.v.p, (sp_Enumerator *)b.v.p);
  /* Only a String comparison reads the argument's bytes. A program's eql?
     receives the original box and may retain it. */
  if (sp_rbval_is_string(a)) {
    sp_bool ur;
    if (sp_str_sub_eql(a, b, &ur)) return ur;
    const char *x = sp_rbval_string_bytes(a), *y = sp_rbval_string_bytes(b);
    return x == y || (x && y && sp_str_cmp_bytes(x, y) == 0);
  }
  switch (a.tag) {
    case SP_TAG_INT: case SP_TAG_BIGINT:
      if (b.tag != SP_TAG_INT && b.tag != SP_TAG_BIGINT) return FALSE;
      return a.tag == SP_TAG_INT && b.tag == SP_TAG_INT ? a.v.i == b.v.i : sp_poly_eq(a, b);
    case SP_TAG_FLT:
      if (b.tag != SP_TAG_FLT) return FALSE;
      /* a NaN is not == to itself, but CRuby's container lookups fall back on
         identity, so the very same NaN is still found by its own key (#3650) */
      if (hash_key && a.v.f != a.v.f && b.v.f != b.v.f)
        return memcmp(&a.v.f, &b.v.f, sizeof a.v.f) == 0;
      return a.v.f == b.v.f;
    case SP_TAG_SYM: return b.tag == SP_TAG_SYM && a.v.i == b.v.i;
    case SP_TAG_BOOL: return b.tag == SP_TAG_BOOL && !a.v.b == !b.v.b;
    case SP_TAG_NIL: return b.tag == SP_TAG_NIL;
    case SP_TAG_ENCODING: case SP_TAG_CLASS: return a.tag == b.tag && sp_poly_eq(a, b);
    case SP_TAG_OBJ: return sp_eql_strict_obj_inner(a, b, hash_key);
    default: return FALSE;
  }
}

sp_bool sp_poly_eql_strict_obj(sp_RbVal a, sp_RbVal b) {
  return sp_eql_strict_obj_inner(a, b, 0);
}

sp_bool sp_poly_eql_strict_slow(sp_RbVal a, sp_RbVal b) {
  return sp_eql_strict_inner(a, b, 0);
}

sp_bool sp_poly_kind_of_builtin(sp_RbVal v, const char *cn) {
  if (!cn) return FALSE;
  if (strcmp(cn, "BasicObject") == 0) return TRUE;
  /* a BasicObject.new is no Object and no Kernel */
  if (strcmp(cn, "Object") == 0 || strcmp(cn, "Kernel") == 0) {
    if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_BASIC_OBJECT) return FALSE;
    /* a program class under BasicObject (`class B < BasicObject`) is no
       Object either: the program's class table answers */
    if (v.tag == SP_TAG_OBJ && v.cls_id >= 0 && sp_poly_is_a_hook)
      return (sp_bool)(sp_poly_is_a_hook(v, (sp_Class){cn[0] == 'O' ? -116 : -119, NULL}) != 0);
    return TRUE;
  }
  /* a boxed class or module value: every one is a Module, and only the
     generated class table knows which of them are modules rather than
     classes */
  if (v.tag == SP_TAG_CLASS && strcmp(cn, "Module") == 0) return TRUE;
  if (v.tag == SP_TAG_CLASS && strcmp(cn, "Class") == 0 && sp_poly_is_a_hook)
    return (sp_bool)(sp_poly_is_a_hook(v, (sp_Class){-109, NULL}) != 0);
  if (strcmp(sp_poly_class_name(v), cn) == 0) return TRUE;  /* exact builtin class */
  /* (Mutex, Queue, SizedQueue and ConditionVariable name Thread's: the value's class is named Thread::Mutex) */
  { const char *vn = sp_poly_class_name(v);
    if (strncmp(vn, "Thread::", 8) == 0 && strcmp(vn + 8, cn) == 0) return TRUE;
    if (strcmp(vn, "Thread::SizedQueue") == 0 && (strcmp(cn, "Queue") == 0 || strcmp(cn, "Thread::Queue") == 0)) return TRUE; }
  /* a chain or a product is an Enumerator whose #class names its subclass
     (Enumerator::Chain, Enumerator::Product), so the exact name above misses it */
  if (strcmp(cn, "Enumerator") == 0 && v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p)
    return TRUE;
  /* a class is a Module too: Class < Module */
  if (strcmp(cn, "Module") == 0) return v.tag == SP_TAG_CLASS;
  /* a boxed class object is a Class, and a Class is a Module (Object /
     BasicObject / Kernel answered above); a boxed module is named "Class"
     here too, so it over-reports is_a?(Class) */
  if (v.tag == SP_TAG_CLASS) return strcmp(cn, "Module") == 0 || strcmp(cn, "Class") == 0;
  /* a boxed IO handle walks its own kind chain (a socket read back out of a
     poly array must still answer BasicSocket / IO) */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_IO)
    return sp_io_is_a((sp_File *)v.v.p, cn);
  /* an exception takes the builtin modules its class includes or prepends
     from the names of its class */
  if (v.tag == SP_TAG_OBJ && v.v.p && (v.cls_id == SP_BUILTIN_EXCEPTION || sp_is_exc_subclass_cls(v.cls_id)) &&
      (strcmp(cn, "Comparable") == 0 || strcmp(cn, "Enumerable") == 0))
    return (sp_bool)(sp_exc_is_a((sp_Exception *)v.v.p, cn) != 0);
  /* a user object takes the builtin modules it includes from the class
     table, which the program's is_a? hook reads */
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0 && sp_poly_is_a_hook) {
    int mod_id = strcmp(cn, "Comparable") == 0 ? -114 : strcmp(cn, "Enumerable") == 0 ? -115 :
                 strcmp(cn, "Math") == 0 ? -130 : 0;
    if (mod_id) return (sp_bool)(sp_poly_is_a_hook(v, (sp_Class){mod_id, NULL}) != 0);
  }
  int is_int = (v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT);
  int is_flt = (v.tag == SP_TAG_FLT);
  /* a Rational past 64 bits boxes as its own kind */
  int is_rat = (v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_RATIONAL || v.cls_id == SP_BUILTIN_BIG_RATIONAL));
  int is_cpx = (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX);
  int is_arr = (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id));
  int is_range = (v.tag == SP_TAG_OBJ && sp_poly_is_range_kind(v.cls_id));
  int is_hash = (v.tag == SP_TAG_OBJ &&
                 (v.cls_id == SP_BUILTIN_POLY_POLY_HASH || v.cls_id == SP_BUILTIN_SYM_POLY_HASH ||
                  v.cls_id == SP_BUILTIN_STR_POLY_HASH || v.cls_id == SP_BUILTIN_STR_STR_HASH ||
                  v.cls_id == SP_BUILTIN_STR_INT_HASH || v.cls_id == SP_BUILTIN_INT_STR_HASH || v.cls_id == SP_BUILTIN_INT_INT_HASH));
  if (strcmp(cn, "Numeric") == 0) return is_int || is_flt || is_rat || is_cpx;
  if (strcmp(cn, "Integer") == 0) return is_int;
  if (strcmp(cn, "Float") == 0) return is_flt;
  if (is_cpx && strcmp(cn, "Comparable") == 0) return TRUE;
  /* a String builder box is a String here too; one with no handle holds nil,
     which is not Comparable */
  if (strcmp(cn, "Comparable") == 0) return is_int || is_flt || is_rat ||
                                             sp_rbval_is_string(v) || v.tag == SP_TAG_SYM ||
                                             (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME && v.v.p);
  /* an Enumerator (lazy ones too) and a Dir handle include Enumerable */
  if (strcmp(cn, "Enumerable") == 0)
    return is_arr || is_range || is_hash ||
           (v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_ENUMERATOR || v.cls_id == SP_BUILTIN_DIR) && v.v.p);
  /* a boxed exception (e.g. rescued into a poly-union local) walks the
     exception hierarchy: StopIteration is_a? StandardError etc. (#3096) */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_EXCEPTION && v.v.p)
    return (sp_bool)sp_exc_is_a((volatile struct sp_Exception_s *)v.v.p, cn);
  /* A user exception boxes under its own class id, not SP_BUILTIN_EXCEPTION,
     so the arm above never saw it and `case e when StandardError` on a
     poly-slotted `MyErr < StandardError` answered false. Its object is an
     sp_Exception all the same, and the program's parent table names exactly
     the classes that descend from a builtin exception, so walk the chain
     for those too. */
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0 && v.v.p && sp_user_exc_parent_fn &&
      sp_user_exc_parent_fn(sp_poly_class_name(v)))
    return (sp_bool)sp_exc_is_a((volatile struct sp_Exception_s *)v.v.p, cn);
  /* A user class under a builtin class (a Struct.new or Data.define class, a
     subclass of either) boxes under its own id, so the exact-name test above
     never saw Struct or Data. The program's class table records the builtin
     above the class: walk it, as is_a? on the typed slot does. */
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0 && sp_class_kind_of_name_fn)
    return (sp_bool)sp_class_kind_of_name_fn((int)v.cls_id, cn);
  /* An Array or Hash subclass instance boxes under the builtin's tag
     (#7449), so the walk above never saw it: walk from its class */
  if (sp_bsub_cls_fn && sp_class_kind_of_name_fn) { int k = sp_bsub_cls_fn(v); if (k >= 0) return (sp_bool)sp_class_kind_of_name_fn(k, cn); }
  return FALSE;
}

sp_int sp_poly_count_val(sp_RbVal v, sp_RbVal x) {
  if (sp_poly_io_lines_p(v)) return sp_io_lines_count((sp_File *)v.v.p, 1, x);
  /* String#count on a boxed receiver counts characters from a set, not
     elements; without this arm it fell through the array test and answered 0
     for every argument (#3446). */
  if (sp_rbval_is_string(v)) {
    sp_RbVal s = v, a = x;
    const char *ap = sp_poly_arg_str_chk(a);
    return sp_str_count(sp_rbval_string_bytes(s) ? sp_rbval_string_bytes(s) : (&("\xff")[1]), ap ? ap : (&("\xff")[1]));
  }
  /* nil, a number, a boolean or a Symbol has no count: it answered 0 */
  if (sp_poly_no_enum(v)) {
    /* held across the message's allocations, as the sum arm holds its seed */
    SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(x);
    sp_raise_nomethod(sp_nomethod_msg_args("count", v, 1, &x));
  }
  if (v.tag != SP_TAG_OBJ) return 0;
  /* A Hash counts its [key, value] pairs, a Range its members and an
     Enumerator its values (sp_enum_items_from), as the typed receivers do;
     each answered 0 before. */
  if (sp_poly_is_hash_kind(v.cls_id) || v.cls_id == SP_BUILTIN_RANGE ||
      v.cls_id == SP_BUILTIN_STR_RANGE || v.cls_id == SP_BUILTIN_OBJ_RANGE || v.cls_id == SP_BUILTIN_ENUMERATOR) {
    SP_GC_ROOT_RBVAL(x);
    sp_PolyArray *items = sp_enum_items_from(v);
    SP_GC_ROOT(items);
    sp_int cnt = 0;
    for (sp_int i = 0; i < items->len; i++) if (sp_poly_rb_equal(items->data[i], x)) cnt++;
    return cnt;
  }
  if (!sp_poly_is_array_kind(v.cls_id)) return 0;
  sp_int n = sp_poly_length(v), cnt = 0;
  for (sp_int i = 0; i < n; i++) if (sp_poly_rb_equal(sp_poly_arr_get(v, i), x)) cnt++;
  return cnt;
}

static inline int sp_rbval_key_may_callback(sp_RbVal k) {
  if (k.tag != SP_TAG_OBJ || !k.v.p) return 0;
  if (SP_UNLIKELY(sp_bsub_cls_fn != NULL) && sp_bsub_cls_fn(k) >= 0) return 1;
  switch (k.cls_id) {
    case SP_BUILTIN_STRBUF:
    case SP_BUILTIN_REGEX:
    case SP_BUILTIN_PROC:
    case SP_BUILTIN_METHOD:
    case SP_BUILTIN_RATIONAL:
    case SP_BUILTIN_BIG_RATIONAL:
    case SP_BUILTIN_TIME:
    case SP_BUILTIN_RANGE:
    case SP_BUILTIN_STR_RANGE:
    case SP_BUILTIN_FLOAT_RANGE:
    case SP_BUILTIN_TIME_RANGE:
    case SP_BUILTIN_COMPLEX:
    case SP_BUILTIN_TMS:
      return 0;
    default:
      return 1;
  }
}

sp_RbVal sp_hash_brackets_splat(sp_RbVal args) {
  SP_GC_ROOT_RBVAL(args);
  sp_PolyArray *av;
  if (args.tag == SP_TAG_NIL) av = sp_PolyArray_new();
  else if (args.tag == SP_TAG_OBJ && sp_poly_is_array_kind(args.cls_id)) av = sp_poly_to_poly_array(args);
  else { av = sp_PolyArray_new(); SP_GC_ROOT(av); sp_PolyArray_push(av, args); }
  SP_GC_ROOT(av);
  sp_int n = av->len;
  if (n == 1) {
    sp_RbVal a = av->data[0];
    /* Form 1: Hash[hash] -> fresh Hash of its pairs, stripping default,
       default_proc, and compare_by_identity (matching CRuby 4.0). */
    if (a.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(a.cls_id)) {
      SP_GC_ROOT_RBVAL(a);
      sp_int hlen = a.v.p ? sp_poly_length(a) : 0;
      if (hlen == 0) return sp_box_obj(sp_SymPolyHash_new(), SP_BUILTIN_SYM_POLY_HASH);
      if (a.cls_id == SP_BUILTIN_SYM_POLY_HASH) {
        sp_SymPolyHash *src = (sp_SymPolyHash *)a.v.p;
        sp_SymPolyHash *r = (sp_SymPolyHash *)sp_gc_alloc(
            sizeof(sp_SymPolyHash), sp_SymPolyHash_fin, sp_SymPolyHash_scan);
        SP_GC_ROOT(r);
        sp_int cur_len = src->len;
        sp_SymPolyHash_init_cap(r, cur_len > 0 ? sp_hash_cap_for(cur_len) : SP_HASH_INIT_CAP);
        if (cur_len > 0) {
          memcpy(r->order, src->order, (size_t)cur_len * sizeof(sp_sym));
          r->len = cur_len;
          if (src->cap <= SP_HASH_INIT_CAP || cur_len * 4 >= src->cap) {
            for (sp_int i = 0; i < src->cap; i++) {
              if (src->keys[i] < 0) continue;
              sp_int idx = (sp_int)(((sp_int)src->keys[i]) & r->mask);
              while (r->keys[idx] >= 0) idx = (idx + 1) & r->mask;
              r->keys[idx] = src->keys[i];
              r->vals[idx] = src->vals[i];
            }
          } else {
            for (sp_int i = 0; i < cur_len; i++) {
              sp_sym sk = src->order[i];
              sp_int si = sp_SymPolyHash_find_slot(src, sk);
              if (si < 0) continue;
              sp_int idx = (sp_int)(((sp_int)sk) & r->mask);
              while (r->keys[idx] >= 0) idx = (idx + 1) & r->mask;
              r->keys[idx] = sk;
              r->vals[idx] = src->vals[si];
            }
          }
        }
        return sp_box_obj(r, SP_BUILTIN_SYM_POLY_HASH);
      }
      if (a.cls_id == SP_BUILTIN_POLY_POLY_HASH) {
        sp_PolyPolyHash *src = (sp_PolyPolyHash *)a.v.p;
        int all_sym = 1;
        for (sp_int i = 0; i < src->len && all_sym; i++)
          if (src->keys[src->order[i]].tag != SP_TAG_SYM) all_sym = 0;
        if (all_sym) {
          sp_SymPolyHash *r = (sp_SymPolyHash *)sp_gc_alloc(
              sizeof(sp_SymPolyHash), sp_SymPolyHash_fin, sp_SymPolyHash_scan);
          SP_GC_ROOT(r);
          /* Re-verify src->len and all_sym after sp_gc_alloc in case a finalizer mutated src. */
          sp_int cur_len = src->len;
          for (sp_int i = 0; i < cur_len && all_sym; i++)
            if (src->keys[src->order[i]].tag != SP_TAG_SYM) all_sym = 0;
          if (all_sym) {
            sp_SymPolyHash_init_cap(r, cur_len > 0 ? sp_hash_cap_for(cur_len) : SP_HASH_INIT_CAP);
            for (sp_int i = 0; i < cur_len; i++) {
              sp_int oi = src->order[i];
              sp_sym sk = (sp_sym)src->keys[oi].v.i;
              sp_int idx = (sp_int)(((sp_int)sk) & r->mask);
              while (r->keys[idx] >= 0) idx = (idx + 1) & r->mask;
              r->keys[idx] = sk;
              r->vals[idx] = src->vals[oi];
              r->order[i] = sk;
            }
            r->len = cur_len;
            return sp_box_obj(r, SP_BUILTIN_SYM_POLY_HASH);
          }
        }
        sp_PolyPolyHash *r = (sp_PolyPolyHash *)sp_gc_alloc(
            sizeof(sp_PolyPolyHash), sp_PolyPolyHash_fin, sp_PolyPolyHash_scan);
        SP_GC_ROOT(r);
        sp_int cur_len = src->len;
        sp_PolyPolyHash_init_cap(r, cur_len > 0 ? sp_hash_cap_for(cur_len) : SP_HASH_INIT_CAP);
        if (!src->ident) {
          for (sp_int i = 0; i < cur_len; i++) {
            sp_int oi = src->order[i];
            sp_int idx = (sp_int)(src->hs[oi] & r->mask);
            while (r->occ[idx]) idx = (idx + 1) & r->mask;
            r->keys[idx] = src->keys[oi];
            r->vals[idx] = src->vals[oi];
            r->hs[idx] = src->hs[oi];
            r->occ[idx] = TRUE;
            r->order[i] = idx;
          }
          r->len = cur_len;
          return sp_box_obj(r, SP_BUILTIN_POLY_POLY_HASH);
        }
        /* Stripping compare_by_identity requires re-hashing with #hash/#eql?.
           Snapshot keys AND values upfront so #hash/#eql? mutating a later
           value in src does not leak into the copy (matching CRuby 4.0). */
        sp_int snap_cap = cur_len;
        if ((uintmax_t)snap_cap > SIZE_MAX / (2 * sizeof(sp_RbVal))) sp_oom_die();
        sp_PolyArray *snap = snap_cap > 0 ? sp_PolyArray_new_cap(snap_cap * 2) : sp_PolyArray_new();
        SP_GC_ROOT(snap);
        for (sp_int i = 0; i < src->len; i++) {
          sp_int oi = src->order[i];
          sp_PolyArray_push(snap, src->keys[oi]);
          sp_PolyArray_push(snap, src->vals[oi]);
        }
        for (sp_int i = 0; i < snap->len; i += 2)
          sp_PolyPolyHash_set(r, snap->data[i], snap->data[i + 1]);
        return sp_box_obj(r, SP_BUILTIN_POLY_POLY_HASH);
      }
      /* Non-symbol typed hash (STR_* / INT_*): primitive keys, no callbacks. */
      sp_PolyPolyHash *r = sp_PolyPolyHash_new_cap(hlen);
      SP_GC_ROOT(r);
      sp_RbVal k = sp_box_nil(), val = sp_box_nil();
      SP_GC_ROOT_RBVAL(k); SP_GC_ROOT_RBVAL(val);
      for (sp_int i = 0; i < sp_poly_length(a); i++) {
        sp_poly_hash_pair(a, i, &k, &val);
        sp_PolyPolyHash_set(r, k, val);
      }
      return sp_box_obj(r, SP_BUILTIN_POLY_POLY_HASH);
    }
    /* Form 2: Hash[pairs_array] -> list of [k, v] or [k] pairs. */
    if (a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id)) {
      SP_GC_ROOT_RBVAL(a);
      sp_int pn = sp_poly_length(a);
      if (pn == 0) return sp_box_obj(sp_SymPolyHash_new(), SP_BUILTIN_SYM_POLY_HASH);
      int all_sym = 1, has_callback = 0;
      sp_RbVal e = sp_box_nil(), k = sp_box_nil(), val = sp_box_nil();
      SP_GC_ROOT_RBVAL(e); SP_GC_ROOT_RBVAL(k); SP_GC_ROOT_RBVAL(val);
      /* Fast scan for callback-free pairs: bail as soon as any element can
         invoke #to_ary or #hash/#eql? so callbacks run strictly in CRuby's
         per-pair order (insert pair i before converting pair i+1). */
      for (sp_int i = 0; i < sp_poly_length(a); i++) {
        e = sp_poly_arr_get(a, i);
        if (sp_poly_is_user_obj(e) && e.v.p) { has_callback = 1; break; }
        if (!(e.tag == SP_TAG_OBJ && sp_poly_is_array_kind(e.cls_id)))
          sp_raise_cls("ArgumentError", sp_sprintf("wrong element type %s at %lld (expected array)",
                                                   sp_poly_class_name(e), (long long)i));
        sp_int el = sp_poly_length(e);
        if (el < 1 || el > 2)
          sp_raise_cls("ArgumentError", sp_sprintf("invalid number of elements (%lld for 1..2)", (long long)el));
        k = sp_poly_arr_get(e, 0);
        if (sp_rbval_key_may_callback(k)) { has_callback = 1; break; }
        if (k.tag != SP_TAG_SYM) all_sym = 0;
      }
      if (!has_callback) {
        sp_int npairs = sp_poly_length(a);
        if (npairs == 0) return sp_box_obj(sp_SymPolyHash_new(), SP_BUILTIN_SYM_POLY_HASH);
        if (all_sym) {
          sp_SymPolyHash *h = sp_SymPolyHash_new_cap(npairs);
          SP_GC_ROOT(h);
          for (sp_int i = 0; i < sp_poly_length(a); i++) {
            e = sp_poly_arr_get(a, i);
            sp_int el = sp_poly_length(e);
            k = sp_poly_arr_get(e, 0);
            val = el == 2 ? sp_poly_arr_get(e, 1) : sp_box_nil();
            sp_SymPolyHash_set(h, (sp_sym)k.v.i, val);
          }
          return sp_box_obj(h, SP_BUILTIN_SYM_POLY_HASH);
        }
        sp_PolyPolyHash *ph = sp_PolyPolyHash_new_cap(npairs);
        SP_GC_ROOT(ph);
        for (sp_int i = 0; i < sp_poly_length(a); i++) {
          e = sp_poly_arr_get(a, i);
          sp_int el = sp_poly_length(e);
          k = sp_poly_arr_get(e, 0);
          val = el == 2 ? sp_poly_arr_get(e, 1) : sp_box_nil();
          sp_PolyPolyHash_set(ph, k, val);
        }
        return sp_box_obj(ph, SP_BUILTIN_POLY_POLY_HASH);
      }
      /* Callback-bearing pairs: read, convert (#to_ary), validate, and insert
         one pair at a time so side effects of pair i's #hash are visible to
         pair i+1's #to_ary and live length (matching CRuby 4.0). */
      sp_PolyPolyHash *ph = sp_PolyPolyHash_new_cap(pn);
      SP_GC_ROOT(ph);
      for (sp_int i = 0; i < sp_poly_length(a); i++) {
        e = sp_poly_arr_get(a, i);
        if (sp_poly_is_user_obj(e) && e.v.p) e = sp_poly_pair_to_ary(e);
        if (!(e.tag == SP_TAG_OBJ && sp_poly_is_array_kind(e.cls_id)))
          sp_raise_cls("ArgumentError", sp_sprintf("wrong element type %s at %lld (expected array)",
                                                   sp_poly_class_name(e), (long long)i));
        sp_int el = sp_poly_length(e);
        if (el < 1 || el > 2)
          sp_raise_cls("ArgumentError", sp_sprintf("invalid number of elements (%lld for 1..2)", (long long)el));
        k = sp_poly_arr_get(e, 0);
        val = el == 2 ? sp_poly_arr_get(e, 1) : sp_box_nil();
        sp_PolyPolyHash_set(ph, k, val);
      }
      return sp_box_obj(ph, SP_BUILTIN_POLY_POLY_HASH);
    }
  }
  /* Form 3: Hash[*flat_kv] -> even-length flat k, v pairs. */
  if (n % 2 != 0) sp_raise_cls("ArgumentError", "odd number of arguments for Hash");
  sp_int npairs = n / 2;
  if (npairs == 0) return sp_box_obj(sp_SymPolyHash_new(), SP_BUILTIN_SYM_POLY_HASH);
  int all_sym = 1, has_obj_key = 0;
  for (sp_int i = 0; i < n; i += 2) {
    sp_RbVal k = av->data[i];
    if (k.tag != SP_TAG_SYM) all_sym = 0;
    if (sp_rbval_key_may_callback(k)) has_obj_key = 1;
  }
  if (all_sym) {
    sp_SymPolyHash *h = sp_SymPolyHash_new_cap(npairs);
    SP_GC_ROOT(h);
    for (sp_int i = 0; i < n; i += 2)
      sp_SymPolyHash_set(h, (sp_sym)av->data[i].v.i, av->data[i + 1]);
    return sp_box_obj(h, SP_BUILTIN_SYM_POLY_HASH);
  }
  if (has_obj_key && args.tag == SP_TAG_OBJ && args.cls_id == SP_BUILTIN_POLY_ARRAY &&
      av == (sp_PolyArray *)args.v.p)
    av = sp_PolyArray_dup(av);
  sp_PolyPolyHash *ph = sp_PolyPolyHash_new_cap(npairs);
  SP_GC_ROOT(ph);
  for (sp_int i = 0; i < n; i += 2)
    sp_PolyPolyHash_set(ph, av->data[i], av->data[i + 1]);
  return sp_box_obj(ph, SP_BUILTIN_POLY_POLY_HASH);
}

void sp_MatchData_values_at_range(sp_PolyArray *out, sp_MatchData *m, sp_Range range) {
  SP_GC_ROOT(out); SP_GC_ROOT(m);
  sp_int count = sp_MatchData_length(m);
  sp_Range r = sp_range_ix(range);
  sp_int first = r.nobeg ? 0 : r.first;
  if (first < 0) first += count;
  if (first < 0) sp_raise_cls("RangeError", sp_sprintf("%s out of range", sp_range_str(range)));
  sp_int last = r.noend ? count - 1 : (r.last < 0 ? r.last + count : r.last);
  if (last < first || (last == first && !r.noend && r.excl)) return;
  if (!r.noend && r.excl) last--;
  for (sp_int i = first; ; i++) {
    sp_PolyArray_push(out, i < count ? sp_box_nullable_str_new(sp_MatchData_aref(m, i)) : sp_box_nil());
    if (i == last) break;
  }
}

/* One argument of MatchData#values_at, boxed: a Range selects the run of
   groups it covers, as Array#values_at's does (an end past the last group
   reads nil, an open end runs to the last, a begin before the whole match
   is CRuby's RangeError); anything else is one group by name or by its to_int index. A
   typed MatchData's boxed argument comes here as well as a boxed
   MatchData's: a Range read out of a container or a value that may be nil
   went to the index form and raised TypeError. */
void sp_MatchData_values_at_push(sp_PolyArray *out, sp_MatchData *m, sp_RbVal k) {
  SP_GC_ROOT(out); SP_GC_ROOT(m); SP_GC_ROOT_RBVAL(k);
  if (k.tag == SP_TAG_OBJ && k.cls_id == SP_BUILTIN_RANGE && k.v.p) {
    sp_MatchData_values_at_range(out, m, *(sp_Range *)k.v.p);
    return;
  }
  sp_PolyArray_push(out, sp_box_nullable_str_new(sp_MatchData_aref_poly(m, k)));
}

sp_RbVal sp_poly_arr_values_at(sp_RbVal v, sp_PolyArray *idx) {
  /* MatchData#values_at: each group by index or name (it took the Array
     path, which reads no MatchData, and answered nils) */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_MATCHDATA && v.v.p) {
    SP_GC_ROOT_RBVAL(v); SP_GC_ROOT(idx);
    sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
    for (sp_int i = 0; idx && i < idx->len; i++)
      sp_MatchData_values_at_push(out, (sp_MatchData *)v.v.p, idx->data[i]);
    return sp_box_poly_array(out);
  }
  sp_poly_coll_chk(v, "values_at");
  if (!(v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id))) sp_poly_ary_chk(v, "values_at", 0);
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT(idx);
  /* a Struct read out of a container answers its members at the offsets, as
     the typed Struct does; its length read as 0 here, so every offset was nil */
  { sp_RbVal sv = sp_poly_struct_values(v); if (sv.tag != SP_TAG_NIL) v = sv; }
  int is_hash = v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id);
  sp_int alen = is_hash ? 0 : sp_poly_arr_len(v);
  sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
  for (sp_int i = 0; idx && i < idx->len; i++) {
    if (is_hash) { sp_PolyArray_push(out, sp_poly_index_poly(v, idx->data[i])); continue; }
    /* a Range selects the run it covers, as the typed values_at does: an
       end past the array reads nil, an endless one stops at the last, and a
       start before the front is CRuby's RangeError. It read as the index 0. */
    if (idx->data[i].tag == SP_TAG_OBJ && idx->data[i].cls_id == SP_BUILTIN_RANGE) {
      sp_Range r = sp_range_ix(*(sp_Range *)idx->data[i].v.p);
      sp_int f = r.nobeg ? 0 : r.first;
      if (f < 0) f += alen;
      if (f < 0) sp_raise_cls("RangeError", sp_sprintf("%s out of range", sp_poly_inspect(idx->data[i])));
      sp_int e = r.noend ? alen - 1 : (r.last < 0 ? r.last + alen : r.last);
      if (r.noend || !(r.excl && e == INTPTR_MIN)) {
        sp_int l = r.noend ? e : e - (r.excl ? 1 : 0);
        for (sp_int k = f; k <= l; k++) sp_PolyArray_push(out, k < alen ? sp_poly_arr_get(v, k) : sp_box_nil());
      }
      continue;
    }
    /* a Symbol or true is no offset: it read an element, as a Float Range
       still does */
    sp_int k = idx->data[i].tag == SP_TAG_INT ? idx->data[i].v.i
             : (idx->data[i].tag == SP_TAG_OBJ && idx->data[i].cls_id == SP_BUILTIN_FLOAT_RANGE)
               ? sp_poly_to_i(idx->data[i]) : sp_poly_ary_offset(idx->data[i], alen);
    if (k < 0) k += alen;
    sp_PolyArray_push(out, (k < 0 || k >= alen) ? sp_box_nil() : sp_poly_arr_get(v, k));
  }
  return sp_box_poly_array(out);
}

/* Struct#values_at, as CRuby's rb_get_values_at reads each key: a Range
   selects the run it covers (nil past the last member, RangeError for a
   start before the first), anything else is an offset as NUM2LONG reads it
   (a Float truncated, TypeError for a non-number) and IndexError past
   either end. */
sp_PolyArray *sp_struct_values_at(sp_PolyArray *all, sp_PolyArray *keys) {
  SP_GC_ROOT(all); SP_GC_ROOT(keys);
  sp_int olen = all->len;
  sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
  for (sp_int i = 0; i < keys->len; i++) {
    sp_RbVal k = keys->data[i];
    int is_rng = k.tag == SP_TAG_OBJ && k.v.p &&
                 (k.cls_id == SP_BUILTIN_RANGE || k.cls_id == SP_BUILTIN_FLOAT_RANGE);
    if (is_rng) {
      sp_int beg, end; int excl, nobeg, noend;
      if (k.cls_id == SP_BUILTIN_RANGE) {
        sp_Range r = sp_range_ix(*(sp_Range *)k.v.p);
        beg = r.first; end = r.last; excl = r.excl != 0; nobeg = r.nobeg; noend = r.noend;
      }
      else {
        sp_FloatRange r = *(sp_FloatRange *)k.v.p;
        nobeg = (r.omitted & SP_FRANGE_NO_BEGIN) != 0; noend = (r.omitted & SP_FRANGE_NO_END) != 0;
        beg = nobeg ? 0 : sp_float_arg_i(r.first);
        end = noend ? 0 : sp_float_arg_i(r.last);
        excl = r.excl != 0;
      }
      if (nobeg) beg = 0;
      if (noend) { end = -1; excl = 0; }
      if (beg < 0) {
        beg += olen;
        if (beg < 0) sp_raise_cls("RangeError", sp_sprintf("%s out of range", sp_poly_inspect(k)));
      }
      if (end < 0) end += olen;
      if (!excl && end < INTPTR_MAX) end++;
      if (end <= beg) continue;
      uintptr_t ulen = (uintptr_t)end - (uintptr_t)beg;
      uintptr_t max_len = (uintptr_t)(INTPTR_MAX / (sp_int)sizeof(sp_RbVal));
      if (ulen > max_len || (uintptr_t)out->len > max_len - ulen)
        sp_raise_cls("IndexError", sp_sprintf("index %lld too big", (long long)end));
      for (sp_int j = beg; j < end; j++)
        sp_PolyArray_push(out, j < olen ? all->data[j] : sp_box_nil());
      continue;
    }
    sp_int ix = sp_poly_arg_int_chk(k), at = ix < 0 ? ix + olen : ix;
    if (at < 0 || at >= olen)
      sp_raise_cls("IndexError", sp_sprintf("offset %lld too %s for struct(size:%lld)",
                                            (long long)ix, ix < 0 ? "small" : "large", (long long)olen));
    sp_PolyArray_push(out, all->data[at]);
  }
  return out;
}

const char *sp_exc_attrs_super(sp_Exception *self, sp_int argc, const sp_RbVal *av, sp_RbVal kw) {
  SP_GC_ROOT(self); SP_GC_ROOT_RBVAL(kw);
  const char *cls = self->cls_name;
  int keyed = sp_exc_cls_matches(cls, "KeyError");
  int named = sp_exc_cls_matches(cls, "NameError");
  int nometh = sp_exc_cls_matches(cls, "NoMethodError");
  int has_key = 0, has_recv = 0;
  sp_RbVal key = sp_box_nil(), recv = sp_box_nil();
  SP_GC_ROOT_RBVAL(key); SP_GC_ROOT_RBVAL(recv);
  int priv = nometh && argc > 3 ? sp_poly_truthy(av[--argc]) : 0;
  sp_RbVal args = nometh && argc > 2 ? av[--argc] : sp_box_nil();
  sp_RbVal name = named && argc > 1 ? av[--argc] : sp_box_nil();
  if (argc > 1)
    sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %lld, expected 0..1)", (long long)argc));
  if (kw.tag == SP_TAG_OBJ) {
    sp_PolyArray *ks = sp_poly_keys(kw); SP_GC_ROOT(ks);
    char unknown[256]; int n = 0, cnt = 0; unknown[0] = 0;
    for (sp_int i = 0; i < ks->len; i++) {
      sp_RbVal k = ks->data[i];
      const char *nm = k.tag == SP_TAG_SYM ? sp_sym_to_s((sp_sym)k.v.i) : NULL;
      if (nm && keyed && !strcmp(nm, "key")) { key = sp_poly_index_poly(kw, k); has_key = 1; }
      else if (nm && !strcmp(nm, "receiver")) { recv = sp_poly_index_poly(kw, k); has_recv = 1; }
      else sp_kwargs_list_add(unknown, &n, &cnt, sp_poly_inspect(k));
    }
    if (cnt) sp_raise_kw_error("unknown", cnt, unknown);
  }
  /* as Exception#initialize: what it takes replaces the message before, and
     none clears it. An explicitly given message stays, even empty (#3713). */
  const char *m = NULL;
  if (argc > 0 && av[0].tag != SP_TAG_NIL) {
    m = sp_poly_to_s(av[0]);
    SP_GC_ROOT(m);
    m = sp_exc_msg_given(m);
  }
  SP_GC_ROOT_STR(m);
  sp_exc_set_msg(self, m);
  /* a String is the message itself, as #message answers it */
  if (argc > 0 && av[0].tag == SP_TAG_OBJ && av[0].cls_id == SP_BUILTIN_STRBUF && av[0].v.p)
    sp_exc_attach_msg(self, av[0].v.p);
  if (nometh) { self->xkey = args; self->priv_call = priv; }
  if (named) self->xname = name;
  if (has_key) { self->xkey = key; self->has_key = 1; }
  if (has_recv) { self->xrecv = recv; self->has_recv = 1; }
  sp_gc_wb((void *)self);
  return self->msg;
}

/* Exception#backtrace_locations (packages/backtrace_locations) asks of
   receiver v: 1 when its backtrace is the frames of a raise, 0 when it has
   none (an exception never raised) or #set_backtrace gave it its Strings,
   for which CRuby answers nil. Any other receiver's backtrace is its own. */
sp_int sp_exc_bt_from_raise(sp_RbVal v) {
  if (!(v.tag == SP_TAG_OBJ && v.v.p &&
        (v.cls_id == SP_BUILTIN_EXCEPTION || sp_is_exc_subclass_cls(v.cls_id))))
    return 1;
  return ((sp_Exception *)v.v.p)->raise_site != NULL;
}
/* ...and the Array of Locations its first call made (nil before it), which
   the next answers again; sp_exc_bt_locs_set keeps it */
sp_RbVal sp_exc_bt_locs_get(sp_RbVal v) {
  if (!(v.tag == SP_TAG_OBJ && v.v.p &&
        (v.cls_id == SP_BUILTIN_EXCEPTION || sp_is_exc_subclass_cls(v.cls_id))))
    return sp_box_nil();
  sp_Exception *e = (sp_Exception *)v.v.p;
  return e->has_bt_locs ? e->bt_locs : sp_box_nil();
}
void sp_exc_bt_locs_set(sp_RbVal v, sp_RbVal locs) {
  if (!(v.tag == SP_TAG_OBJ && v.v.p &&
        (v.cls_id == SP_BUILTIN_EXCEPTION || sp_is_exc_subclass_cls(v.cls_id))))
    return;
  sp_Exception *e = (sp_Exception *)v.v.p;
  sp_gc_wb((void *)e);
  e->bt_locs = locs;
  e->has_bt_locs = 1;
}

sp_RbVal sp_poly_exc_acc(sp_RbVal v, const char *which) {
  /* a user exception subclass boxes under its own class id; its object is
     an sp_Exception all the same */
  if (!(v.tag == SP_TAG_OBJ && v.v.p &&
        (v.cls_id == SP_BUILTIN_EXCEPTION || sp_is_exc_subclass_cls(v.cls_id))))
    sp_raise_cls("NoMethodError",
                 sp_sprintf("undefined method '%s' for an instance of %s", which, sp_poly_class_name(v)));
  sp_Exception *e = (sp_Exception *)v.v.p;
  if (!strcmp(which, "message")) return sp_exc_message_idbox(e);
  if (!strcmp(which, "result"))  return sp_exc_result_acc(e);
  if (!strcmp(which, "args"))    return sp_exc_args_acc(e);
  if (!strcmp(which, "private_call?")) return sp_box_bool(sp_exc_private_call_acc(e));
  if (!strcmp(which, "errno"))   return sp_exc_errno_acc(e);
  if (!strcmp(which, "error_code")) return sp_exc_error_code_acc(e);
  if (!strcmp(which, "line"))    return sp_exc_parse_line_acc(e);
  if (!strcmp(which, "column"))  return sp_exc_parse_column_acc(e);
  if (!strcmp(which, "source_encoding_name")) return sp_exc_enc_src_name_acc(e);
  if (!strcmp(which, "destination_encoding_name")) return sp_exc_enc_dst_name_acc(e);
  if (!strcmp(which, "source_encoding")) return sp_exc_enc_src_acc(e);
  if (!strcmp(which, "destination_encoding")) return sp_exc_enc_dst_acc(e);
  if (!strcmp(which, "error_char")) return sp_exc_enc_char_acc(e);
  if (!strcmp(which, "error_bytes")) return sp_exc_enc_bytes_acc(e);
  if (!strcmp(which, "readagain_bytes")) return sp_exc_enc_readagain_acc(e);
  if (!strcmp(which, "incomplete_input?")) return sp_exc_enc_incomplete_acc(e);
  if (!strcmp(which, "key"))     return sp_exc_key_acc(e);
  if (!strcmp(which, "receiver")) return sp_exc_receiver_acc(e);
  if (!strcmp(which, "matchee")) return sp_exc_matchee_acc(e);
  if (!strcmp(which, "name"))    return sp_exc_name_acc(e);
  if (!strcmp(which, "path"))    return sp_exc_path_acc(e);
  if (!strcmp(which, "status"))  return sp_exc_status_acc(e);
  if (!strcmp(which, "success?")) return sp_box_bool(sp_exc_success_acc(e));
  if (!strcmp(which, "signo"))   return sp_box_int(sp_exc_signo_acc(e));
  if (!strcmp(which, "signm"))   return sp_box_str_new(sp_exc_signm_acc(e));
  if (!strcmp(which, "reason"))  return sp_exc_reason_acc(e);
  if (!strcmp(which, "exit_value")) return sp_exc_exit_value_acc(e);
  if (!strcmp(which, "tag"))     return sp_exc_tag_acc(e);
  if (!strcmp(which, "value"))   return sp_exc_throw_value_acc(e);
  if (!strcmp(which, "signo"))   return sp_box_int(sp_exc_signo_acc(e));
  if (!strcmp(which, "signm"))   { SP_GC_ROOT(e); return sp_box_str_new(sp_exc_signm_acc(e)); }
  if (!strcmp(which, "backtrace"))
    { sp_StrArray *bt = sp_exc_backtrace(e); return bt ? sp_box_obj(bt, SP_BUILTIN_STR_ARRAY) : sp_box_nil(); }
  if (!strcmp(which, "cause"))
    return e->cause ? sp_box_obj(e->cause, SP_BUILTIN_EXCEPTION) : sp_box_nil();
  if (!strcmp(which, "full_message")) {
    SP_GC_ROOT(e);
    return sp_box_str_new(sp_exc_full_text(e, sp_exc_message(e)));
  }
  if (!strcmp(which, "detailed_message")) {
    SP_GC_ROOT(e);
    return sp_box_str_new(sp_exc_detailed_text(e, sp_exc_message(e)));
  }
  /* nil for an exception never raised, the frames once it was -- the
     logger gem's Formatter asks `if msg.backtrace` of a poly message */
  if (!strcmp(which, "backtrace")) { sp_StrArray *bt = sp_exc_backtrace(e); return bt ? sp_box_str_array(bt) : sp_box_nil(); }
  return sp_box_nil();
}

sp_RbVal sp_poly_hash_dproc_bridge(sp_PolyPolyHash *h, sp_RbVal key, void *self) {
  /* a shared String key's handle reads as its bytes for the String-keyed
     source's test and its typed callback; a Proc gets the key itself */
  sp_RbVal skey = key;
  sp_poly_hash_dproc_ctx *ctx = (sp_poly_hash_dproc_ctx *)self;
  sp_RbVal source = ctx->source;
  (void)h;
  if (source.tag != SP_TAG_OBJ || !source.v.p) return sp_box_nil();
  if (source.cls_id == SP_BUILTIN_STR_POLY_HASH) {
    sp_StrPolyHash *sh = (sp_StrPolyHash *)source.v.p;
    if (!sh->dproc) return sp_box_nil();
    /* a Ruby Proc default (default_proc=) gets the merged result and accepts
       any key kind; a compiled callback takes the typed source & key */
    if (sp_hash_default_is_proc(sh->dproc_self))
      return sp_penum_call2((sp_Proc *)sh->dproc_self,
                            sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH), key);
    if (sp_rbval_is_string(skey))
      return sh->dproc(sh, sp_rbval_string_bytes(skey), sh->dproc_self);
    return sp_box_nil();
  }
  if (source.cls_id == SP_BUILTIN_SYM_POLY_HASH) {
    sp_SymPolyHash *sh = (sp_SymPolyHash *)source.v.p;
    if (!sh->dproc) return sp_box_nil();
    if (sp_hash_default_is_proc(sh->dproc_self))
      return sp_penum_call2((sp_Proc *)sh->dproc_self,
                            sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH), key);
    if (key.tag == SP_TAG_SYM)
      return sh->dproc(sh, (sp_sym)key.v.i, sh->dproc_self);
    return sp_box_nil();
  }
  if (source.cls_id == SP_BUILTIN_POLY_POLY_HASH) {
    sp_PolyPolyHash *ph = (sp_PolyPolyHash *)source.v.p;
    if (!ph->dproc) return sp_box_nil();
    /* the proc's hash is the merged one, which a `h[k] = v` in it writes,
       not the receiver the merge copied (#8507) */
    return ph->dproc(h, key, ph->dproc_self);
  }
  return sp_box_nil();
}

/* Detached default_proc bridge for copied typed hashes (e.g. Hash#compact):
   captures fn + env at copy time so clearing or replacing source.default_proc
   later cannot null-deref or alter the copy's default_proc. */
typedef struct {
  sp_RbVal source;
  union {
    sp_strpoly_dproc_t str_fn;
    sp_sympoly_dproc_t sym_fn;
  } fn;
  void *env;
} sp_poly_hash_detached_dproc_ctx;

static void sp_poly_hash_detached_dproc_ctx_scan(void *p) {
  sp_poly_hash_detached_dproc_ctx *ctx = (sp_poly_hash_detached_dproc_ctx *)p;
  sp_mark_rbval(ctx->source);
  if (ctx->env) sp_gc_mark(ctx->env);
}

static sp_RbVal sp_poly_hash_detached_dproc_bridge(sp_PolyPolyHash *h, sp_RbVal key, void *self) {
  sp_poly_hash_detached_dproc_ctx *ctx = (sp_poly_hash_detached_dproc_ctx *)self;
  sp_RbVal source = ctx->source;
  (void)h;
  if (source.tag != SP_TAG_OBJ || !source.v.p) return sp_box_nil();
  if (source.cls_id == SP_BUILTIN_STR_POLY_HASH && ctx->fn.str_fn && sp_rbval_is_string(key))
    return ctx->fn.str_fn((sp_StrPolyHash *)source.v.p, sp_rbval_string_bytes(key), ctx->env);
  if (source.cls_id == SP_BUILTIN_SYM_POLY_HASH && ctx->fn.sym_fn && key.tag == SP_TAG_SYM)
    return ctx->fn.sym_fn((sp_SymPolyHash *)source.v.p, (sp_sym)key.v.i, ctx->env);
  return sp_box_nil();
}

sp_RbVal sp_poly_replace_any(sp_RbVal recv, sp_RbVal src) {
  /* Only a String, an Array and a Hash have replace: anything else (an
     Integer, nil, a Range, an object whose class does not define it) is
     CRuby's NoMethodError, where the fallback below answered the receiver
     unchanged. A String's or an Array's source of another kind is the
     TypeError of its implicit conversion; the Array fallback ignored it. */
  int r_str = sp_rbval_is_string(recv);
  int r_arr = recv.tag == SP_TAG_OBJ && recv.v.p && sp_poly_is_array_kind(recv.cls_id);
  if (!r_str && !r_arr && !(recv.tag == SP_TAG_OBJ && recv.v.p && sp_poly_is_hash_kind(recv.cls_id))) {
    sp_raise_nomethod(sp_nomethod_msg_args("replace", recv, 1, &src));
    return recv;
  }
  /* the receiver is checked before its source is converted, as CRuby's
     replace checks it (str_modifiable, rb_ary_modify_check) before
     StringValue / to_ary run */
  if ((r_str || r_arr) && sp_poly_frozen(recv))
    sp_raise_frozen_obj(recv, r_str ? SPL("can't modify frozen String") : SPL("can't modify frozen Array"));
  /* a String's source converts through #to_str (StringValue) */
  if (r_str && !sp_rbval_is_string(src)) {
    const char *cs = sp_poly_check_str(src);
    if (!cs)
      sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into String", sp_convert_src_name(src)));
    SP_GC_ROOT_STR(cs);
    sp_String_set_bin_enc((sp_String *)recv.v.p, cs);
    return recv;
  }
  if (r_arr) {
    src = sp_poly_ary_operand(src);
    if (!(src.tag == SP_TAG_OBJ && src.v.p && sp_poly_is_array_kind(src.cls_id)))
      sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Array", sp_convert_src_name(src)));
  }
  if (recv.tag == SP_TAG_OBJ && recv.v.p && sp_poly_is_hash_kind(recv.cls_id)) return sp_poly_hash_replace(recv, src, 0);
  return sp_poly_replace(recv, src);
}

/* A String step over a String Range: CRuby 4.0 adds the step to the begin
   by `+` while the member stays within the end, without end for an endless
   range. The capture holds the boxed Range and the step. */
typedef struct { sp_RbVal src, stride; } sp_srange_plus_cap;
static void sp_srange_plus_cap_scan(void *p) {
  sp_srange_plus_cap *cap = (sp_srange_plus_cap *)p;
  sp_mark_rbval(cap->src); sp_mark_rbval(cap->stride);
}
static void sp_srange_plus_gen(sp_Fiber *f) {
  sp_srange_plus_cap *cap = (sp_srange_plus_cap *)f->user_data;
  SP_GC_ROOT(cap);
  sp_StrRange r = sp_srange_value(cap->src.v.p);
  SP_GC_ROOT_SRANGE(r);
  const char *step = sp_rbval_string_bytes(cap->stride); SP_GC_ROOT_STR(step);
  const char *cur = sp_srange_first(r); SP_GC_ROOT_STR(cur);
  const char *last = sp_srange_last(r); SP_GC_ROOT_STR(last);
  if (!cur) sp_raise_cls("TypeError", "can't iterate from NilClass");
  while (!last || (r.excl ? sp_str_cmp_bytes(cur, last) < 0 : sp_str_cmp_bytes(cur, last) <= 0)) {
    sp_Fiber_yield(sp_box_obj(sp_String_new_unfrozen(cur), SP_BUILTIN_STRBUF));
    cur = sp_str_concat(cur, step);
  }
  f->yielded_value = sp_box_nil();
}
sp_Enumerator *sp_srange_step_enum(sp_RbVal src, sp_RbVal stride, const char *op) {
  SP_GC_ROOT_RBVAL(src); SP_GC_ROOT_RBVAL(stride);
  sp_StrRange sr = sp_srange_value(src.v.p);
  int sym = sr.sym;
  if (sp_rbval_is_string(stride)) {
    sp_Enumerator *e;
    /* a Symbol has no + to add the step with */
    if (sym) e = sp_Enumerator_new_gen(sp_srange_sym_float_step_gen, NULL, sp_box_nil());
    else {
      sp_srange_plus_cap *cap = (sp_srange_plus_cap *)sp_gc_alloc(sizeof *cap, NULL, sp_srange_plus_cap_scan);
      SP_GC_ROOT(cap);
      cap->src = src; cap->stride = stride;
      e = sp_Enumerator_new_gen(sp_srange_plus_gen, cap, sp_box_nil());
    }
    SP_GC_ROOT(e);
    e->size_nil = TRUE;   /* a String Range's step has no size */
    const char *arg = sp_poly_inspect(stride); SP_GC_ROOT_STR(arg);
    return sp_enum_with_src(e, src, sp_str_concat(sp_str_concat(sp_str_concat(op, SPL("(")), arg), SPL(")")));
  }
  if (sym && sr.first && !sr.last &&
      (stride.tag == SP_TAG_NIL || stride.tag == SP_TAG_BOOL || stride.tag == SP_TAG_SYM || stride.tag == SP_TAG_FLT)) {
    sp_sym begin = sp_sym_intern(sp_srange_first(sr));
    sp_sym *cap = (sp_sym *)sp_gc_alloc(sizeof *cap, NULL, NULL);
    SP_GC_ROOT(cap);
    *cap = begin;
    sp_Enumerator *e = sp_Enumerator_new_gen(sp_srange_sym_begin_step_gen, cap, sp_box_nil());
    SP_GC_ROOT(e);
    const char *arg = stride.tag == SP_TAG_FLT ? sp_float_to_s(stride.v.f) : sp_poly_inspect(stride);
    SP_GC_ROOT_STR(arg);
    return sp_enum_with_src(e, src, sp_str_concat(sp_str_concat(sp_str_concat(op, SPL("(")), arg), SPL(")")));
  }
  /* a boxed stride that is nil, true, false or a Symbol: the TypeError of
     the walk, worded as the typed call words it; a Range of Symbols has
     the NoMethodError of Symbol#+ */
  if (stride.tag == SP_TAG_NIL || stride.tag == SP_TAG_BOOL || stride.tag == SP_TAG_SYM) {
    if (sym) sp_raise_cls("NoMethodError", "undefined method '+' for an instance of Symbol");
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into String",
                 stride.tag == SP_TAG_NIL ? "nil" : stride.tag == SP_TAG_BOOL ? (stride.v.b ? "true" : "false") : "Symbol"));
  }
  /* an Integer stride: a bounded Range's stepped members are materialized,
     an endless one's follow by succ (sp_cold.c) */
  if (stride.tag != SP_TAG_FLT) return sp_srange_stepped_enum(src, sp_poly_arg_int_chk(stride), op, 1);
  sp_Enumerator *e = sp_Enumerator_new_gen(sym ? sp_srange_sym_float_step_gen : sp_srange_float_step_gen, NULL, sp_box_nil());
  SP_GC_ROOT(e);
  const char *arg = sp_float_to_s(stride.v.f); SP_GC_ROOT_STR(arg);
  return sp_enum_with_src(e, src, sp_str_concat(sp_str_concat(sp_str_concat(op, SPL("(")), arg), SPL(")")));
}

/* A Range of Strings, or of the program's objects, counts no members
   without walking them (Range#size is nil for it), so an Enumerator over a
   boxed one has no size either, though its members are materialized here
   (as sp_enum_with_src says for the typed String Range) */
static sp_Enumerator *sp_enum_src_size(sp_Enumerator *e, sp_RbVal src) {
  if (e && src.tag == SP_TAG_OBJ && (src.cls_id == SP_BUILTIN_STR_RANGE || src.cls_id == SP_BUILTIN_OBJ_RANGE))
    e->size_nil = TRUE;
  return e;
}

/* An endless Range of the program's objects walked as it is read: the
   begin's succ, one member at a time, through the fiber-generator path (the
   mirror of sp_srange_endless_enum), so #next, #first(n), #take(n) and a
   lazy chain over it need no member Array, which an endless Range cannot
   make. The capture holds the boxed Range, which its scan marks; a begin
   with no succ is the TypeError of the first pull, as CRuby's each raises
   only once it walks. */
typedef struct { sp_RbVal range; } sp_endless_orange_cap;
static void sp_endless_orange_cap_scan(void *p) { sp_mark_rbval(((sp_endless_orange_cap *)p)->range); }
static void sp_endless_orange_gen(sp_Fiber *f) {
  sp_endless_orange_cap *cap = (sp_endless_orange_cap *)f->user_data;
  sp_RbVal v = sp_orange_walk_start((const sp_ObjRange *)cap->range.v.p);
  SP_GC_ROOT_RBVAL(v);
  for (;;) {
    sp_Fiber_yield(v);
    v = sp_orange_walk_succ(v);
  }
}
/* A blockless each (or each_entry, `m`) on the boxed Range of the program's
   objects `box`: an endless one walks lazily by succ, a bounded one lists its
   members; neither has a size, as the Range's own is nil */
sp_Enumerator *sp_orange_each_enum(sp_RbVal box, const char *m) {
  SP_GC_ROOT_RBVAL(box);
  const sp_ObjRange *r = (const sp_ObjRange *)box.v.p;
  if (!r) sp_raise_poly_nomethod(m, box);
  sp_Enumerator *e;
  if (r->last.tag == SP_TAG_NIL) {
    sp_endless_orange_cap *cap = (sp_endless_orange_cap *)sp_gc_alloc(sizeof *cap, NULL, sp_endless_orange_cap_scan);
    SP_GC_ROOT(cap);
    cap->range = box;
    e = sp_Enumerator_new_gen(sp_endless_orange_gen, cap, sp_box_nil());
    e->source = box; e->has_src = TRUE;   /* it inspects as the Range's own */
  }
  else e = sp_Enumerator_new_from(box);
  e->meth = m;
  e->size_nil = TRUE;
  return e;
}

/* A blockless each, each_entry or reverse_each on a boxed receiver: the
   Enumerator over the members sp_poly_enum_chk reads, which hands a Range
   of the program's objects on as its member Array, so its missing size is
   said here, from the receiver */
sp_Enumerator *sp_poly_each_enum(sp_RbVal v, const char *m) {
  SP_GC_ROOT_RBVAL(v);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OBJ_RANGE && v.v.p && strcmp(m, "reverse_each") != 0)
    return sp_orange_each_enum(v, strcmp(m, "each_entry") == 0 ? SPL("each_entry") : SPL("each"));
  /* an Integer Range open at either end walks back as it is pulled
     (sp_Enumerator_new_from_rev), where the member check refused a
     beginless one and listing them an endless one */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RANGE && v.v.p && strcmp(m, "reverse_each") == 0 &&
      (((sp_Range *)v.v.p)->nobeg || ((sp_Range *)v.v.p)->noend))
    return sp_Enumerator_new_from_rev(v);
  sp_RbVal s = sp_poly_enum_chk(v, m);
  sp_Enumerator *e = strcmp(m, "reverse_each") == 0 ? sp_Enumerator_new_from_rev(s) : sp_Enumerator_new_from(s);
  return sp_enum_src_size(e, v);
}

sp_Enumerator *sp_Enumerator_new_ewi(sp_RbVal arr, sp_int off) {
  /* a boxed generator, endless Enumerator or endless Range pairs as it is
     pulled */
  if (sp_poly_io_lines_p(arr)) {
    sp_Enumerator *r = sp_Enumerator_with_index(sp_io_each_enumerator((sp_File *)arr.v.p, SPL("each_line")), off);
    r->meth = SPL("each_with_index");
    return r;
  }
  if (arr.tag == SP_TAG_OBJ && arr.v.p &&
      ((arr.cls_id == SP_BUILTIN_ENUMERATOR &&
        (((sp_Enumerator *)arr.v.p)->gen || ((sp_Enumerator *)arr.v.p)->endless ||
         sp_enum_live((sp_Enumerator *)arr.v.p))) ||
       (arr.cls_id == SP_BUILTIN_RANGE && ((sp_Range *)arr.v.p)->noend))) {
    sp_Enumerator *src = arr.cls_id == SP_BUILTIN_ENUMERATOR ? (sp_Enumerator *)arr.v.p
                                                             : sp_Enumerator_new_from(arr);
    sp_Enumerator *r = sp_Enumerator_with_index(src, off);
    r->meth = SPL("each_with_index");
    return r;
  }
  /* ...and so is a program Enumerable, whose #each runs only as far as the
     pairs are read */
  { sp_RbVal g = sp_poly_user_gen(arr);
    if (g.tag == SP_TAG_OBJ) {
      SP_GC_ROOT_RBVAL(arr); SP_GC_ROOT_RBVAL(g);
      sp_Enumerator *r = sp_Enumerator_with_index((sp_Enumerator *)g.v.p, off);
      return sp_enum_with_src(r, arr, SPL("each_with_index"));
    } }
  /* ...and so is an endless String Range, which streams by succ */
  if (arr.tag == SP_TAG_OBJ && arr.cls_id == SP_BUILTIN_STR_RANGE && arr.v.p &&
      !sp_srange_value(arr.v.p).last) {
    sp_Enumerator *r = sp_Enumerator_with_index(sp_Enumerator_new_from(arr), off);
    r->meth = SPL("each_with_index");
    return r;
  }
  SP_GC_ROOT_RBVAL(arr);   /* published into the enumerator below, after several allocations */
  sp_PolyArray *items = sp_enum_items_from(arr);
  SP_GC_ROOT(items);
  sp_PolyArray *pairs = sp_PolyArray_new();
  SP_GC_ROOT(pairs);
  sp_int n = items ? items->len : 0;
  for (sp_int i = 0; i < n; i++) {
    sp_PolyArray *pair = sp_PolyArray_new();
    SP_GC_ROOT(pair);
    sp_PolyArray_push(pair, items->data[i]);
    sp_PolyArray_push(pair, sp_box_int(i + off));
    sp_PolyArray_push(pairs, sp_box_poly_array(pair));
  }
  { sp_Enumerator *e = sp_Enumerator_new_from_items(pairs); e->source = arr; e->meth = SPL("each_with_index"); e->yields_pair = TRUE; return sp_enum_src_size(e, arr); }
}

sp_RbVal sp_obj_Integer_val(sp_RbVal v, sp_int base, int raise) {
  sp_RbVal a = sp_box_nil();
  const char *cn, *s;
  int had;
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(a);
  cn = sp_poly_class_name(v);
  if (!base) {
    /* #to_int, protected: an Integer answer wins; nil, another kind, or a
       raise inside it are all swallowed and the search goes on */
    had = sp_obj_conv(v, SP_CONV_TO_INT, 1, &a);
    if (had > 0 && sp_obj_conv_is_integer(a)) return a;
  }
  /* #to_str, bare: a String parses as Integer("...") does, with the base if
     one was given, and an answer of any other kind is the conversion's own
     TypeError, in the `exception: false` form too */
  had = sp_obj_conv(v, SP_CONV_TO_STR, 0, &a);
  if (had > 0 && (s = sp_obj_conv_str_of(a)) != NULL) return sp_obj_conv_str_Integer(s, base, raise);
  if (had > 0 && a.tag != SP_TAG_NIL)
    sp_raise_cls("TypeError", sp_sprintf("can't convert %s to String (%s#to_str gives %s)",
                                         cn, cn, sp_poly_class_name(a)));
  if (base) {
    /* with a base only a String converts */
    if (raise) sp_raise_cls("ArgumentError", "base specified for non string value");
    return sp_box_nil();
  }
  /* #to_i: bare in the strict form, so a raise inside it propagates;
     protected in the `exception: false` form, which answers nil for every
     failure */
  had = sp_obj_conv(v, SP_CONV_TO_I, !raise, &a);
  if (had > 0 && sp_obj_conv_is_integer(a)) return a;
  if (!raise) return sp_box_nil();
  if (had == 0) sp_raise_cls("TypeError", sp_sprintf("can't convert %s into Integer", cn));
  sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Integer (%s#to_i gives %s)",
                                       cn, cn, sp_poly_class_name(a)));
  return sp_box_nil();
}

sp_RbVal sp_kernel_Integer_val(sp_RbVal v, sp_int base, int raise) {
  const char *s;
  if (sp_poly_is_user_obj(v)) return sp_obj_Integer_val(v, base, raise);
  /* an Integer or a Bignum is its own answer in either form: through the
     strict arm below a Bignum would be cut to 64 bits before the slot's own
     check could refuse it */
  if (!base && (v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT)) return v;
  /* a String parses to a Bignum past sp_int, as CRuby's does */
  if (!base && sp_rbval_is_string(v)) return sp_obj_conv_str_Integer(sp_rbval_string_bytes(v) ? sp_rbval_string_bytes(v) : sp_str_empty, 0, raise);
  if (raise && !base) return v.tag == SP_TAG_FLT ? sp_box_f_to_int(v.v.f) : sp_box_int(sp_poly_Integer(v));
  /* with a base only a String converts (a plain one or a shared handle) */
  if (base) {
    if ((s = sp_obj_conv_str_of(v)) != NULL) return sp_obj_conv_str_Integer(s, base, raise);
    if (raise) sp_raise_cls("ArgumentError", "base specified for non string value");
    return sp_box_nil();
  }
  if (v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT) return v;
  if (v.tag == SP_TAG_FLT) return isnan(v.v.f) || isinf(v.v.f) ? sp_box_nil() : sp_box_f_to_int(v.v.f);
  /* a Rational truncates, as the strict form does */
  if (sp_poly_is_rat_kind(v)) {
    SP_GC_ROOT_RBVAL(v);
    return sp_poly_to_i_meth_v(v);
  }
  /* a Complex is its real part when the imaginary part is an exact zero
     and the real part finite and within the slot, as the strict form's
     Complex#to_int; nil otherwise */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX && v.v.p) {
    sp_Complex c = *(sp_Complex *)v.v.p;
    if (sp_complex_im_f(c) != 0.0 || sp_complex_im_is_f(c) || !isfinite(sp_complex_re_f(c)) ||
        sp_complex_re_f(c) >= -(sp_float)INTPTR_MIN || sp_complex_re_f(c) < (sp_float)INTPTR_MIN) return sp_box_nil();
    return sp_box_int((sp_int)sp_complex_re_f(c));
  }
  return sp_box_nil();
}

static void sp_PolyPolyHash_set_hashed(sp_PolyPolyHash *h, sp_RbVal k, sp_RbVal v, sp_int hs);

sp_RbVal sp_poly_hash_merge_blk(sp_RbVal recv, sp_RbVal other, sp_Proc *blk, const char *name) {
  SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(other); SP_GC_ROOT(blk);
  if (recv.tag != SP_TAG_OBJ || !sp_poly_is_hash_kind(recv.cls_id)) {
    sp_raise_nomethod(sp_nomethod_msg(name, recv));
    return sp_box_nil();
  }
  /* a user object converts through its #to_hash, when the program has one
     (the bridge's row 5), as a typed merge! converts it */
  if (sp_obj_conv_fn && sp_poly_is_user_obj(other)) other = sp_kw_splat_conv(other, 0);
  if (other.tag != SP_TAG_OBJ || !sp_poly_is_hash_kind(other.cls_id))
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Hash", sp_convert_src_name(other)));
  if (sp_gc_is_frozen(recv.v.p)) sp_raise_frozen_hash_at(recv.v.p, recv.cls_id);
  sp_PolyArray *ks = sp_poly_hash_snapshot_keys(other);
  SP_GC_ROOT(ks);
  sp_RbVal k = sp_box_nil(), v = sp_box_nil(), old = sp_box_nil(), found_k = sp_box_nil();
  SP_GC_ROOT_RBVAL(k); SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(old); SP_GC_ROOT_RBVAL(found_k);
  for (sp_int i = 0; i < ks->len; i++) {
    k = ks->data[i];
    if (!sp_poly_hash_find_live_by_raw_key(other, i, k, &v)) continue;
    if (blk && recv.cls_id == SP_BUILTIN_POLY_POLY_HASH && recv.v.p) {
      sp_PolyPolyHash *rh = (sp_PolyPolyHash *)recv.v.p;
      sp_bool ident_before = rh->ident;
      sp_int hs = sp_hash_slot(sp_pph_hash_key(rh, k));
      sp_int cap_before = rh->cap;
      sp_int len_before = rh->len;
      sp_int idx = 0;
      sp_int hit = -1;
      int eql_ran = 0;
      /* Unified validated probe loop: if #eql? mutates rh's layout (deletion
         shifting a colliding key into idx, grow/rehash, or clearing the
         matched slot), restart or relocate cleanly without skipping shifted
         keys or reading removed slots. */
      for (int attempt = 0; attempt < 64; attempt++) {
        if (attempt > 0 && rh->ident != ident_before) {
          ident_before = rh->ident;
          hs = sp_hash_slot(sp_pph_hash_key(rh, k));
        }
        cap_before = rh->cap;
        len_before = rh->len;
        idx = (sp_int)(hs & rh->mask);
        hit = -1;
        int restart = 0;
        while (rh->occ[idx]) {
          if (rh->hs[idx] == hs) {
            found_k = rh->keys[idx];
            eql_ran = 1;
            sp_bool eq = sp_pph_eql_key(rh, found_k, k);
            int slot_valid = (rh->ident == ident_before && idx < rh->cap && rh->occ[idx] &&
                              rh->hs[idx] == hs && sp_rbval_raw_eq(rh->keys[idx], found_k));
            if (eq) {
              if (slot_valid) {
                old = rh->vals[idx];
                hit = idx;
                break;
              }
              /* #eql? returned true but mutated rh's layout: relocate the
                 matched raw key in rh's current layout without re-calling #eql?. */
              for (sp_int m = 0; m < rh->len; m++) {
                sp_int oi = rh->order[m];
                if (sp_rbval_raw_eq(rh->keys[oi], found_k)) {
                  old = rh->vals[oi];
                  hit = oi;
                  break;
                }
              }
              if (hit >= 0) break;
              /* Matched entry was deleted/cleared during #eql?: restart so we
                 never report a removed slot as a live hit. */
              restart = 1;
              break;
            }
            /* #eql? returned false: if layout changed (deletion backward-shift
               into idx, grow, or rehash), restart from the bucket head. */
            if (!slot_valid || rh->cap != cap_before || rh->len != len_before) {
              restart = 1;
              break;
            }
          }
          idx = (idx + 1) & rh->mask;
        }
        if (!restart) break;
      }
      if (hit >= 0) {
        sp_int a[16] = {0};
        a[0] = (k.tag == SP_TAG_OBJ) ? (sp_int)(uintptr_t)k.v.p : sp_poly_slot_arg(k);
        a[1] = (old.tag == SP_TAG_OBJ) ? (sp_int)(uintptr_t)old.v.p : sp_poly_slot_arg(old);
        a[2] = (v.tag == SP_TAG_OBJ) ? (sp_int)(uintptr_t)v.v.p : sp_poly_slot_arg(v);
        _sp_proc_poly_args[0] = k; _sp_proc_poly_args[1] = old; _sp_proc_poly_args[2] = v;
        _sp_proc_poly_ret = sp_box_nil();
        sp_proc_call(blk, 3, a);
        v = _sp_proc_poly_ret;
        if (sp_gc_is_frozen(rh)) sp_raise_frozen_hash_at(rh, SP_BUILTIN_POLY_POLY_HASH);
        if (rh->ident == ident_before && hit < rh->cap && rh->occ[hit] &&
            rh->hs[hit] == hs && sp_rbval_raw_eq(rh->keys[hit], found_k)) {
          sp_gc_wb(rh);
          rh->vals[hit] = v;
          continue;
        }
        sp_PolyPolyHash_set(rh, k, v);
        continue;
      }
      if (sp_gc_is_frozen(rh)) sp_raise_frozen_hash_at(rh, SP_BUILTIN_POLY_POLY_HASH);
      /* Reuse the empty miss slot directly when rh was not mutated and has headroom. */
      if (rh->ident == ident_before && rh->cap == cap_before && rh->len == len_before &&
          rh->len * 2 < rh->cap && idx < rh->cap && !rh->occ[idx] &&
          (!eql_ran || !sp_rbval_key_may_callback(k))) {
        sp_RbVal sk = k;
        int copied = 0;
        if (!rh->ident) {
          const char *bytes = sp_rbval_string_bytes(sk);
          if (bytes && !((sp_gc_hdr *)((char *)sk.v.p - sizeof(sp_gc_hdr)))->scan) {
            sk = sp_box_str_new(sp_hash_key_str(bytes));
            copied = 1;
          }
        }
        if (copied) {
          /* a copy made under a concurrent write may hash off the probed
             bucket: probe again with the copy's own slot hash */
          sp_int hs2 = sp_hash_slot(sp_pph_hash_key(rh, sk));
          if (hs2 == hs && rh->ident == ident_before && rh->cap == cap_before &&
              rh->len == len_before && idx < rh->cap && !rh->occ[idx]) {
            /* the probe compared pre-copy bytes: re-walk the chain */
            sp_int idx2 = (sp_int)(hs & rh->mask);
            int hit2 = 0;
            while (rh->occ[idx2]) {
              if (rh->hs[idx2] == hs && sp_pph_eql_key(rh, rh->keys[idx2], sk)) { hit2 = 1; break; }
              idx2 = (idx2 + 1) & rh->mask;
            }
            if (hit2) {
              sp_gc_wb(rh);
              rh->vals[idx2] = v;
              continue;
            }
            sp_hash_iter_check_add(rh);
            sp_gc_wb(rh);
            rh->keys[idx2] = sk;
            rh->vals[idx2] = v;
            rh->hs[idx2] = hs;
            rh->occ[idx2] = TRUE;
            rh->order[rh->len++] = idx2;
            rh->mod_gen++;
            continue;
          }
          sp_PolyPolyHash_set_hashed(rh, sk, v, hs2);
          continue;
        }
        if (rh->ident == ident_before && rh->cap == cap_before && rh->len == len_before &&
            idx < rh->cap && !rh->occ[idx]) {
          sp_hash_iter_check_add(rh);
          sp_gc_wb(rh);
          rh->keys[idx] = sk;
          rh->vals[idx] = v;
          rh->hs[idx] = hs;
          rh->occ[idx] = TRUE;
          rh->order[rh->len++] = idx;
          rh->mod_gen++;
          continue;
        }
      }
      if (rh->ident != ident_before || (eql_ran && sp_rbval_key_may_callback(k)))
        sp_PolyPolyHash_set(rh, k, v);
      else
        sp_PolyPolyHash_set_hashed(rh, k, v, hs);
      continue;
    }
    if (blk) {   /* no block (`&b` with b nil): the new value */
      sp_bool found = FALSE;
      old = sp_poly_hash_probe(recv, k, &found);
      if (found) {
        sp_int a[16] = {0};
        a[0] = (k.tag == SP_TAG_OBJ) ? (sp_int)(uintptr_t)k.v.p : sp_poly_slot_arg(k);
        a[1] = (old.tag == SP_TAG_OBJ) ? (sp_int)(uintptr_t)old.v.p : sp_poly_slot_arg(old);
        a[2] = (v.tag == SP_TAG_OBJ) ? (sp_int)(uintptr_t)v.v.p : sp_poly_slot_arg(v);
        _sp_proc_poly_args[0] = k; _sp_proc_poly_args[1] = old; _sp_proc_poly_args[2] = v;
        _sp_proc_poly_ret = sp_box_nil();
        sp_proc_call(blk, 3, a);
        v = _sp_proc_poly_ret;
      }
    }
    sp_poly_set_poly(recv, k, v);
  }
  return recv;
}

sp_RbVal sp_enum_gen_each(sp_Enumerator *e, sp_Proc *blk) {
  SP_GC_ROOT(e); SP_GC_ROOT(blk);
  int pair = e->yields_pair;
  sp_Enumerator *run = sp_enum_prepare_run(e); SP_GC_ROOT(run);
  sp_Fiber *fiber = sp_enum_run_fiber(run); SP_GC_ROOT(fiber);
  sp_RbVal feed = sp_box_nil(), out = sp_box_nil(), r = sp_box_nil();
  SP_GC_ROOT_RBVAL(feed); SP_GC_ROOT_RBVAL(out); SP_GC_ROOT_RBVAL(r);
  sp_int cursor = 0;
  const char *ecls = NULL, *emsg = NULL; void *eobj = NULL; int excf = 0;
  SP_GC_ROOT_STR(emsg); SP_GC_ROOT(eobj);
  sp_exc_check_depth();
  sp_exc_rootmark[sp_exc_top] = sp_gc_nroots; sp_rescue_mark[sp_exc_top] = sp_rescue_sp;
  sp_exc_msg[sp_exc_top] = 0; sp_exc_obj[sp_exc_top] = 0; sp_exc_top++;
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    for (;;) {
      sp_EnumRunStep step = sp_enum_run_pull(run, &fiber, &cursor, feed, &out);
      if (step != SP_ENUM_RUN_YIELD) { if (step == SP_ENUM_RUN_RETURN) r = out; break; }
      /* a step of several values: a one-parameter block takes the first,
         any other takes them spread, as a block's parameters bind a yield */
      if (sp_yielded_packed(pair, out) && blk->arity != 1) {
        _sp_proc_poly_ret = sp_box_nil();
        sp_proc_call_spread(blk, sp_poly_is_empty_step(out) ? sp_box_poly_array(sp_PolyArray_new()) : out, 0);
        feed = _sp_proc_poly_ret;
      }
      else feed = sp_penum_call1(blk, sp_yielded_first(pair, out));
    }
    sp_exc_top--;
  }
  else {
    sp_exc_top--;
    sp_gc_nroots = sp_exc_rootmark[sp_exc_top]; sp_rescue_sp = sp_rescue_mark[sp_exc_top];
    if (sp_unwind_kind == SP_UNWIND_NONE) {
      excf = 1; emsg = sp_exc_msg[sp_exc_top]; ecls = sp_exc_cls[sp_exc_top]; eobj = sp_exc_obj[sp_exc_top];
    }
  }
  sp_enum_run_close(run, fiber);
  if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
  if (excf) { sp_pending_exc_obj = eobj; sp_raise_cls(ecls, emsg); }
  if (!run || !run->gen) r = sp_enum_walk_result(run);
  return r;
}
#define SP_GSUB_WALK_SNAP 615
sp_RbVal sp_enum_gsub_each(sp_Enumerator *e, sp_Proc *blk) {
  SP_GC_ROOT(e); SP_GC_ROOT(blk);
  sp_RbVal pat = e->sub_pat, recv = e->source;
  int bang = strncmp(e->meth, "gsub!(", 6) == 0;
  /* an object of the program is its #to_str, as CRuby converts it */
  pat = sp_poly_pattern_conv(pat);
  SP_GC_ROOT_RBVAL(pat);
  int re =pat.tag == SP_TAG_OBJ && pat.cls_id == SP_BUILTIN_REGEX;
  if (!re && !sp_rbval_is_string(pat)) sp_scan_bad_pattern(pat);
  const char *cur = sp_poly_to_s(recv);
  sp_int len = (sp_int)sp_str_byte_len(cur);
  /* the receiver's write token: a block that writes the receiver raises,
     as CRuby's gsub does (past the snapshot size: a 0xfd payload's write
     generation, a 0xfe payload's hash word, as the walk) */
  int live = sp_rbval_is_string(recv);
  uint32_t gen0 = 0; uint64_t hv0 = 0; int tok = 0;
  if (live) {
    unsigned char m = ((const unsigned char *)cur)[-1];
    if (m == 0xfd && len > SP_GSUB_WALK_SNAP) { gen0 = sp_str_fd_gen(((sp_str_hdr *)(cur - 1)) - 1); tok = 1; }
    else if (m == 0xfe && len > SP_GSUB_WALK_SNAP) {
      sp_str_hdr *hd = ((sp_str_hdr *)(cur - 1)) - 1;
      if (!sp_str_hash_word_load(hd)) { uint64_t hh = sp_str_hash(cur); sp_str_hash_word_store(hd, hh ? hh : 1); }
      hv0 = sp_str_hash_word_load(hd); tok = 2;
    }
  }
  /* a copy: the block may change the receiver while the walk reads it */
  const char *s = sp_str_substr(cur, 0, len); SP_GC_ROOT_STR(s);
  const char *ps = re ? NULL : sp_poly_to_s(pat); SP_GC_ROOT_STR(ps);
  sp_int plen = ps ? (sp_int)sp_str_byte_len(ps) : 0;
  sp_String *out = sp_String_new(""); SP_GC_ROOT(out);
  out->binary = sp_str_is_binary(s);
  sp_int pos = 0; int matched = 0;
  /* (a miss leaves the registers at the last match, which `$~` reads once the call returns: nil for no match) */
  sp_re_clear_last_match();
  while (pos <= len) {
    sp_int st, en;
    if (re) {
      if (sp_re_match_next((mrb_regexp_pattern *)pat.v.p, s, pos) < 0) break;
      sp_re_sub_matched = 1;
      st = sp_re_caps[0]; en = sp_re_caps[1];
    }
    else {
      /* (an empty pattern matches where the search starts; memmem's answer for one differs by libc) */
      const char *h = plen == 0 ? s + pos : plen <= len - pos ? (const char *)memmem(s + pos, (size_t)(len - pos), ps, (size_t)plen) : NULL;
      if (!h) break;
      st = (sp_int)(h - s); en = st + plen;
      sp_re_set_lit_match(s, st, en);
    }
    matched = 1;
    sp_String_append_n(out, s + pos, (size_t)(st - pos));
    sp_RbVal r = sp_penum_call1(blk, sp_box_str_new(sp_str_substr(s, st, en - st)));
    sp_String_append_bin(out, sp_poly_to_s(r));
    if (live) {
      const char *cur2 = sp_poly_to_s(recv);
      if ((sp_int)sp_str_byte_len(cur2) != len || (cur2 != cur && len > SP_GSUB_WALK_SNAP))
        sp_raise_cls("RuntimeError", "string modified");
      if (tok == 1) {
        if (((const unsigned char *)cur2)[-1] != 0xfd ||
            sp_str_fd_gen(((sp_str_hdr *)(cur2 - 1)) - 1) != gen0)
          sp_raise_cls("RuntimeError", "string modified");
      } else if (tok == 2 &&
                 sp_str_hash_word_load(((sp_str_hdr *)(cur2 - 1)) - 1) != hv0)
        sp_raise_cls("RuntimeError", "string modified");
    }
    /* (an empty match steps over one character, one byte of a binary String, as CRuby's does) */
    if (en == st) {
      sp_int cn = 1;
      if (st < len) {
        if (!sp_str_is_binary(s)) cn = (sp_int)sp_utf8_advance(s + st);
        if (cn > len - st) cn = len - st;
        sp_String_append_n(out, s + st, (size_t)cn);
      }
      pos = en + cn;
    }
    else pos = en;
  }
  if (pos < len) sp_String_append_n(out, s + pos, (size_t)(len - pos));
  const char *res = sp_str_dup(out->data); SP_GC_ROOT_STR(res);
  if (!bang) return sp_box_str_new(res);
  if (!matched) return sp_box_nil();
  return sp_poly_str_become(recv, res);
}
/* with_index over a gsub or gsub! Enumerator: the walk of one substitution, driven by the with_index loop
   (emit_enum_with_index_expr). w->e stays NULL for another Enumerator. Each search reads the receiver's bytes
   and a String pattern's bytes as they are then, as CRuby reads them.
   The match registers take a copy of the subject. For a subject of up to SP_GSUB_WALK_SNAP bytes each match
   copies it, so `$~` has the bytes of its own search, as in CRuby, which embeds a String of up to 615 bytes. A longer
   subject is copied once, before the walk, so its matches do not copy it. */
void sp_enum_gsub_walk_init(sp_GsubWalk *w, sp_Enumerator *e) {
  memset(w, 0, sizeof *w);
  w->pat = sp_box_nil();
  if (!e || !e->meth || (strncmp(e->meth, "gsub(", 5) != 0 && strncmp(e->meth, "gsub!(", 6) != 0)) return;
  SP_GC_ROOT(e);
  /* an object of the program is its #to_str, as CRuby converts it */
  sp_RbVal pat = sp_poly_pattern_conv(e->sub_pat);
  SP_GC_ROOT_RBVAL(pat);
  int re = pat.tag == SP_TAG_OBJ && pat.cls_id == SP_BUILTIN_REGEX;
  if (!re && !sp_rbval_is_string(pat)) sp_scan_bad_pattern(pat);
  const char *cur = sp_poly_to_s(e->source);
  const char *s = sp_str_keep(cur); SP_GC_ROOT_STR(s);
  sp_String *out = sp_String_new("");
  out->binary = sp_str_is_binary(s);
  w->pat = pat; w->re = re; w->bang = e->meth[4] == '!';
  w->live = sp_rbval_is_string(e->source);
  w->ob = cur; w->s = s; w->len = (sp_int)sp_str_byte_len(s); w->out = out;
  /* (a miss leaves the registers at the last match, which `$~` reads once the call returns: nil for no match) */
  sp_re_clear_last_match();
  w->e = e;
}
/* the subject's bytes now: the receiver's payload, which sp_enum_gsub_walk_put has found at its first address and
   byte length */
static const char *sp_enum_gsub_walk_text(sp_GsubWalk *w) {
  return w->live ? sp_poly_to_s(w->e->source) : w->s;
}
/* The header of a subject past SP_GSUB_WALK_SNAP bytes that a block can write in place, or NULL. CRuby raises
   for a write of such a subject, whose bytes it shares with the match. A 0xfd subject's write generation
   (sp_str_fd_gen) moves on every write of its bytes or encoding tag, so sp_enum_gsub_walk_next keeps it
   before a block call and sp_enum_gsub_walk_put compares it after; a hash lookup in the block no longer
   hides a write by repopulating the header hash. A 0xfe subject keeps the older token, its hash word,
   which a write zeroes (sp_str_setbyte_cow) and a nested walk sets again to the hash of the bytes as written. */
static sp_str_hdr *sp_enum_gsub_walk_hdr(sp_GsubWalk *w, const char *cur) {
  if (!w->live || w->len <= SP_GSUB_WALK_SNAP) return NULL;
  unsigned char m = ((const unsigned char *)cur)[-1];
  return m == 0xfd || m == 0xfe ? ((sp_str_hdr *)(cur - 1)) - 1 : NULL;
}
/* n bytes of the subject s from off, appended to the result. The encodings are compared as an append of s
   compares them (sp_String_append_enc), by s's own mark: s + off has no header to read one from. */
static void sp_enum_gsub_walk_sub(sp_GsubWalk *w, const char *s, sp_int off, sp_int n) {
  if (n <= 0) return;
  sp_String *o = w->out;
  int tb = sp_str_is_binary(s);
  if ((int)o->binary != tb)
    for (sp_int i = 0; i < n; i++)
      if ((unsigned char)s[off + i] >= 0x80) {
        if (!sp_str_ascii_only(o->data)) sp_str_enc_incompatible((int)o->binary);
        if (tb) o->binary = 1;
        else { o->binary = 0; sp_str_as_text(o->data); }
        break;
      }
  sp_fd_append_len(o, s + off, (int64_t)n);
}
/* The next match at or after w->pos: the block's first argument is pushed onto items (the match's text, or for
   a String pattern the pattern, the object CRuby passes), and the match registers are set to the match. 0 once
   the subject has no further match. */
int sp_enum_gsub_walk_next(sp_GsubWalk *w, sp_PolyArray *items) {
  if (w->pos > w->len) return 0;
  const char *s = sp_enum_gsub_walk_text(w);
  int snap = w->live && w->len <= SP_GSUB_WALK_SNAP;
  sp_int st, en;
  if (w->re) {
    mrb_regexp_pattern *rp = (mrb_regexp_pattern *)w->pat.v.p;
    if ((snap ? sp_re_match_next(rp, s, w->pos) : sp_re_match_next_kept(rp, s, w->s, w->pos)) < 0) return 0;
    sp_re_sub_matched = 1;
    w->from = w->pos;
    st = sp_re_caps[0]; en = sp_re_caps[1];
  }
  else {
    const char *ps = sp_poly_to_s(w->pat);
    sp_int plen = (sp_int)sp_str_byte_len(ps), left = w->len - w->pos;
    /* (an empty pattern matches where the search starts; memmem's answer for one differs by libc) */
    const char *h = plen == 0 ? s + w->pos : plen <= left ? (const char *)memmem(s + w->pos, (size_t)left, ps, (size_t)plen) : NULL;
    if (!h) return 0;
    st = (sp_int)(h - s); en = st + plen;
    sp_re_set_lit_match(snap ? s : w->s, st, en);
  }
  /* (the registers' copy of the subject, which sp_enum_gsub_walk_finish sets them to again) */
  if (sp_re_last_str) w->s = sp_re_last_str;
  s = sp_enum_gsub_walk_text(w);
  w->matched = 1; w->st = st; w->en = en;
  sp_str_hdr *hd = sp_enum_gsub_walk_hdr(w, s);
  if (hd && ((const unsigned char *)s)[-1] == 0xfd) { w->hv = sp_str_fd_gen(hd); w->hv_gen = 1; }
  else if (hd) {
    if (!sp_str_hash_word_load(hd)) { uint64_t h = sp_str_hash(s); sp_str_hash_word_store(hd, h ? h : 1); }
    w->hv = sp_str_hash_word_load(hd); w->hv_gen = 0;
  }
  sp_enum_gsub_walk_sub(w, s, w->pos, st - w->pos);
  sp_PolyArray_push(items, w->re ? sp_box_str_new(sp_str_substr(s, st, en - st)) : w->pat);
  return 1;
}
/* After the block call of the match: the block's value v is appended as the String it is now, so a String the
   block returns again for a later match keeps this match's bytes. A receiver whose bytes the block moved or
   whose byte length it changed raises RuntimeError, as CRuby's gsub and gsub! do. */
void sp_enum_gsub_walk_put(sp_GsubWalk *w, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  sp_String_append_bin(w->out, sp_poly_to_s(v));
  const char *cur = sp_enum_gsub_walk_text(w);
  /* (CRuby compares the address and the byte length of the receiver bytes. A subject of up to SP_GSUB_WALK_SNAP
     bytes is embedded there and has one address, so only its byte length is compared.) */
  if (w->live) {
    if ((sp_int)sp_str_byte_len(cur) != w->len || (cur != w->ob && w->len > SP_GSUB_WALK_SNAP))
      sp_raise_cls("RuntimeError", "string modified");
    w->ob = cur;
    sp_str_hdr *hd = sp_enum_gsub_walk_hdr(w, cur);
    if (hd && w->hv_gen && ((const unsigned char *)cur)[-1] == 0xfd) {
      if (sp_str_fd_gen(hd) != w->hv) sp_raise_cls("RuntimeError", "string modified");
    } else if (hd && sp_str_hash_word_load(hd) != w->hv) sp_raise_cls("RuntimeError", "string modified");
  }
  /* (an empty match steps over one character, one byte of a binary String, as CRuby's does) */
  if (w->en == w->st) {
    sp_int cn = 1;
    if (w->st < w->len) {
      if (!sp_str_is_binary(cur)) cn = (sp_int)sp_utf8_advance(cur + w->st);
      if (cn > w->len - w->st) cn = w->len - w->st;
      sp_enum_gsub_walk_sub(w, cur, w->st, cn);
    }
    w->pos = w->en + cn;
  }
  else w->pos = w->en;
}
/* The substitution's value, once no match is left: the new String, or for gsub! the receiver with the new
   contents, nil where nothing matched. The match registers are those of the last match (a block may have
   matched something else since), or cleared where the subject had no match. A Regexp's last match is searched
   again from where its search started, which a `\K` puts before the match's start. */
sp_RbVal sp_enum_gsub_walk_finish(sp_GsubWalk *w) {
  if (!w->matched) sp_re_clear_last_match();
  else if (w->re) (void)sp_re_match_next((mrb_regexp_pattern *)w->pat.v.p, w->s, w->from);
  else sp_re_set_lit_match(w->s, w->st, w->en);
  const char *s = sp_enum_gsub_walk_text(w);
  sp_enum_gsub_walk_sub(w, s, w->pos, w->len - w->pos);
  const char *res = sp_str_dup(w->out->data); SP_GC_ROOT_STR(res);
  if (!w->bang) return sp_box_str_new(res);
  if (!w->matched) return sp_box_nil();
  return sp_poly_str_become(w->e->source, res);
}

sp_int sp_proc_compose_fn(void *cap, sp_int argc, sp_int *args) {
  sp_ProcCompose *c = (sp_ProcCompose *)cap;
  sp_Proc *blk = _sp_proc_blk;
  _sp_proc_blk = NULL;
  SP_GC_ROOT(blk);
  /* The composed proc is usually anonymous at its call site -- `(f >> g).call`
     holds it in no variable -- so nothing keeps the capture alive while this
     body runs, and a collection triggered by the inner proc's own allocations
     freed it before c->outer was read. Rooting the capture marks outer and
     inner through its scan hook. */
  SP_GC_ROOT(c);
  /* CRuby enforces the FIRST-CALLED function's arity on the composed call
     (`(f << g).call(x)` runs g first, so g's arity governs) -- for a LAMBDA;
     a plain proc adjusts, as everywhere else. */
  if (c->inner && c->inner->lambda_p && c->inner->arity >= 0)
    sp_arity_check(argc, c->inner->arity, c->inner->arity, NULL);
  /* a call of more than 16 arguments hands on the caller's own slots, one
     for each (16 copied dropped the 17th on) */
  sp_int inner_args[16] = {0};
  sp_int *inner = argc > 16 && args ? args : inner_args;
  for (sp_int _i = 0; inner == inner_args && _i < argc && _i < 16; _i++) inner_args[_i] = args ? args[_i] : 0;
  /* The first proc receives the original call's arguments and block.
     The second proc receives only the first proc's result. */
  sp_proc_call_blk(c->inner, blk, inner == inner_args && argc > 16 ? 16 : argc, inner);
  /* the inner proc publishes its (boxed) result through the return slot;
     thread it to the outer proc on BOTH channels -- a poly parameter reads
     the side-channel, a concrete one reads the sp_int slot. */
  sp_RbVal mid = _sp_proc_poly_ret;
  /* the intermediate is often new (`made >> g` with made answering an
     Array) and held by nothing else while the outer proc's call allocates */
  SP_GC_ROOT_RBVAL(mid);
  /* the outer function always receives the single threaded value; CRuby
     raises when a lambda's arity disagrees (`(f >> g)` reaching a 2-ary g). */
  if (c->outer && c->outer->lambda_p && c->outer->arity >= 0)
    sp_arity_check(1, c->outer->arity, c->outer->arity, NULL);
  sp_int outer_args[16] = {0};
  /* Thread the intermediate on the sp_int slot too: a concrete-typed outer
     parameter reads it there, so a heap value (string/array/object) must pass
     as its pointer, not its truncated int projection (#2650). */
  outer_args[0] = (mid.tag == SP_TAG_OBJ)
                ? (sp_int)(uintptr_t)mid.v.p : sp_poly_slot_arg(mid);
  _sp_proc_poly_args[0] = mid;
  /* the outer proc publishes the composed result into the slot; our own raw
     return is unread (the call site reads the slot). */
  return sp_proc_call(c->outer, 1, outer_args);
}

sp_RbVal sp_bm_call_spread(sp_BoundMethod *m, sp_Proc *blk, sp_RbVal arr, int kwpos) {
  if (!m || !m->fn)
    sp_raise_cls("NoMethodError", sp_sprintf("undefined method '%s' for an instance of Object",
                                             m && m->name ? m->name : "?"));
  sp_int n = sp_poly_length(arr);
  /* the Method lane publishes into the boxed side channel, and past its
     slots into the call's wide store, with slots on the heap for a call
     that wide -- a 17-argument call was refused outright, and a 65th */
  sp_int slots_s[SP_PROC_ARG_SLOTS], *slots = slots_s;
  if (n > SP_PROC_ARG_SLOTS) {
    SP_GC_ROOT(m); SP_GC_ROOT(blk); SP_GC_ROOT_RBVAL(arr);
    if ((size_t)n > SIZE_MAX / sizeof(sp_int)) {
      fprintf(stderr, "spinel: out of memory\n");
      abort();
    }
    slots = (sp_int *)sp_gc_alloc(sizeof(sp_int) * (size_t)n, NULL, NULL); SP_GC_ROOT(slots);
    sp_proc_wide_open(n);
  }
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal e = sp_poly_arr_get(arr, i);
    /* The trampoline rejects an argument whose scalar kind does not match
       the Method's stamped slot (or a pointer/float/bigint, which has no
       sp_int slot at all) after reading it back from the published boxed
       side-channel below, the same way a statically-typed .call declines via
       sp_bm_legacy_abi_ok. */
    sp_proc_arg_set(i, e);
    /* So this raw view is SPECULATIVE: the trampoline may never look at it,
       and for a Float or a Bignum it is guaranteed not to -- neither has an
       sp_int slot to be read from. Converting them anyway used to saturate
       in silence and now raises past the machine word (#4688), which turned
       a speculative conversion into the answer: `m.call(*args)` with a wide
       Float died on an argument the target was about to receive boxed and
       intact, whatever ABI it was stamped with (#4704 regression). The
       value here is a placeholder for exactly the kinds that have no slot. */
    slots[i] = (e.tag == SP_TAG_OBJ)
                 ? (sp_int)(uintptr_t)e.v.p
             : (e.tag == SP_TAG_FLT || e.tag == SP_TAG_BIGINT) ? 0
             : sp_poly_to_i(e);
  }
  sp_bm_enter(m, n, slots, kwpos, blk);
  return _sp_proc_poly_ret;
}

/* --- Cold runtime helpers moved from lib/spinel_rt.h --- */
#if defined(__GNUC__) || defined(__clang__)
/* Keep internal cold runtime helpers out of .dynsym / --debug backtraces
   while preserving normal static-archive linkage. */
#pragma GCC visibility push(hidden)
#endif

sp_PolyArray *sp_sock_addr_rl(sp_File *f, int peer, int rl) {
  SP_GC_ROOT(f);
  if (!f || !f->is_sock)
    sp_raise_cls("NoMethodError", sp_sprintf("undefined method '%s' for an instance of %s",
                                             peer ? "peeraddr" : "addr", sp_io_kind_name(f)));
  SP_IO_OPEN(f);
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  const char *k = sp_io_kind_name(f);
  if (strcmp(k, "UNIXSocket") == 0 || strcmp(k, "UNIXServer") == 0) {
    /* ["AF_UNIX", path], the path empty for an unnamed end */
    extern int sp_net_unix_path(int fd, int peer, char *buf, int cap);
    char path[256];
    if (sp_net_unix_path(fileno(f->fp), peer, path, (int)sizeof path) != 0) {
      /* a server's peeraddr: ENOTCONN, naming this end's path as CRuby does */
      int e = errno;
      const char *sys = peer ? "getpeername(2)" : "getsockname(2)";
      sp_net_unix_path(fileno(f->fp), 0, path, (int)sizeof path);
      sp_raise_cls(sp_errno_class_name(e),
                   path[0] ? sp_sprintf("%s - %s for %s", strerror(e), sys, path)
                           : sp_sprintf("%s - %s", strerror(e), sys));
    }
    sp_PolyArray_push(a, sp_box_str_new(SPL("AF_UNIX")));
    sp_PolyArray_push(a, sp_box_str_new(sp_sprintf("%s", path)));
    return a;
  }
  char ip[64], host[1025];
  int port = sp_net_sock_ip(fileno(f->fp), peer, ip, (int)sizeof ip);
  if (port < 0) { ip[0] = '\0'; port = 0; }
  const char *fam = strchr(ip, ':') ? "AF_INET6" : "AF_INET";
  sp_PolyArray_push(a, sp_box_str_new(sp_sprintf("%s", fam)));
  sp_PolyArray_push(a, sp_box_int((sp_int)port));
  const char *ips = sp_sprintf("%s", ip);
  SP_GC_ROOT_STR(ips);
  if (rl < 0) rl = f->rev_lookup;
  if (rl && port > 0 && sp_net_sock_host(fileno(f->fp), peer, host, (int)sizeof host) == 0)
    sp_PolyArray_push(a, sp_box_str_new(sp_sprintf("%s", host)));
  else sp_PolyArray_push(a, sp_box_str_new(ips));
  sp_PolyArray_push(a, sp_box_str_new(ips));
  return a;
}

sp_RbVal sp_process_clock_dyn(sp_int clock_id, sp_RbVal unit, int res) {
  const char *u = unit.tag == SP_TAG_NIL ? "float_second"
                : unit.tag == SP_TAG_SYM ? sp_sym_to_s((sp_sym)unit.v.i) : NULL;
  int64_t div = 0; double fdiv = 0;
  if (!u) {}
  else if (strcmp(u, "nanosecond") == 0) div = 1;
  else if (strcmp(u, "microsecond") == 0) div = 1000;
  else if (strcmp(u, "millisecond") == 0) div = 1000000;
  else if (strcmp(u, "second") == 0) div = 1000000000;
  else if (strcmp(u, "float_microsecond") == 0) fdiv = 1e3;
  else if (strcmp(u, "float_millisecond") == 0) fdiv = 1e6;
  else if (strcmp(u, "float_second") == 0) fdiv = 1e9;
  if (!div && !fdiv)
    sp_raise_cls("ArgumentError", sp_sprintf("unexpected unit: %s", sp_poly_to_s(unit)));
  if (fdiv) return sp_box_float((sp_float)(res ? sp_process_clock_res_ns(clock_id)
                                               : sp_process_clock_units(clock_id, 1)) / fdiv);
  /* as the literal unit does: clock_gettime reads ticks of the unit (whole
     seconds come from nanoseconds), clock_getres divides nanoseconds,
     rounding toward negative infinity */
  int64_t per = !res && div < 1000000000 ? div : 1;
  int64_t t = res ? sp_process_clock_res_ns(clock_id) : sp_process_clock_units(clock_id, per);
  int64_t d = div / per;
  return sp_box_i64(t / d - (t % d < 0));
}

sp_Class sp_poly_class_val(sp_RbVal v) {
  sp_Class r;
  /* Carry the real cls_id for a user object: a dispatch that switches on it --
     `s.class.new(**h)` -- could never match an arm while this answered -1, so
     the switch fell through and the call returned nil (#4020). The name still
     leads for display; sp_class_to_s reads it first. */
  r.cls_id = (v.tag == SP_TAG_OBJ && v.cls_id >= 0) ? (int)v.cls_id : -1;
  /* an Array subclass instance boxed as its Array (#7449) */
  if (sp_bsub_cls_fn && r.cls_id < 0) { int k = sp_bsub_cls_fn(v); if (k >= 0) r.cls_id = k; }
  /* an object with singleton methods answers the class they hide behind */
  if (sp_cls_visible_fn && r.cls_id >= 0) r.cls_id = sp_cls_visible_fn(r.cls_id);
  /* an instance of a site class answers the class made at run time it was
     built for (sp_rtclass.h) */
  if (sp_obj_rtclass_fn && r.cls_id >= 0) { sp_int k = sp_obj_rtclass_fn(v); if (k >= 0) r.cls_id = (int)k; }
  int bid;
  r.name = sp_poly_class_name_id(v, &bid);
  /* a builtin's class carries its id, as the constant naming it does: the
     switches over a class value (a new, a class method) arm on it */
  if (r.cls_id < 0) r.cls_id = bid;
  /* ...and a builtin the program reopens is the reopening's index */
  if (sp_cls_reopen_fn && r.cls_id < 0) { int k = sp_cls_reopen_fn(r.cls_id); if (k >= 0) r.cls_id = k; }
  /* A class of the program is its index alone, as its constant is: a named
     one boxes by its name (sp_box_class) and so loses the index the
     switches over a class value arm on. Its name is read off the index
     (sp_class_to_s). */
  if (r.cls_id >= 0) r.name = NULL;
  return r;
}

sp_int sp_File_pwrite_poly(sp_File *f, sp_RbVal v, sp_RbVal offset) {
  SP_GC_ROOT(f);
  SP_GC_ROOT_RBVAL(v);
  SP_GC_ROOT_RBVAL(offset);
  if (!f) sp_nil_recv("pwrite");
  sp_RbVal text = v;
  SP_GC_ROOT_RBVAL(text);
  const char *converted = NULL;
  SP_GC_ROOT_STR(converted);
  sp_String *owner = NULL;
  SP_GC_ROOT(owner);
  size_t length = 0;
  if (!sp_rbval_is_string(v)) {
    if (sp_user_display_box(v, 0, &text)) {
      if (!sp_rbval_is_string(text)) {
        converted = sp_obj_to_s_fallback(v);
        length = strlen(converted);
      }
    } else {
      text = sp_box_nil();
      converted = sp_poly_to_s_bytes_owner(v, &length, &owner);
      if (owner) converted = NULL;   /* offset conversion may grow the payload */
    }
  }
  sp_int off = sp_poly_arg_int_chk_w(offset, 2);
  if (sp_rbval_is_string(text)) return sp_File_pwrite_bin(f, sp_rbval_string_bytes(text), off);
  if (owner) return sp_File_pwrite_n(f, owner->data, (size_t)owner->len, off);
  return sp_File_pwrite_n(f, converted, length, off);
}

sp_bool sp_range_cover_rng(sp_Range a, sp_Range b) {
  /* an empty b ((3..2), (3...3)) holds nothing, so nothing is covered */
  if (b.nobeg == 0 && (b.fe || b.noend == 0)) {
    sp_float be0 = sp_range_end_num(b);
    if ((sp_float)b.first > be0 || ((sp_float)b.first == be0 && sp_range_excl_end(b))) return 0;
  }
  if (!a.fe && !b.fe)
    return b.first >= a.first && (b.last - b.excl) <= (a.last - a.excl);
  if (a.nobeg == 0 && (b.nobeg || b.first < a.first)) return 0;
  sp_float ae = sp_range_end_num(a), be = sp_range_end_num(b);
  if (ae != ae || be != be) return 0;
  int aex = sp_range_excl_end(a), bex = sp_range_excl_end(b);
  /* b's end against a's, exactly where one is an Integer (#7505) */
  int c = (!b.fe && a.fe) ? sp_int_flt_cmp(b.last, a.fend)
        : (b.fe && !a.fe) ? -sp_int_flt_cmp(a.last, b.fend)
        : (be > ae) - (be < ae);
  if (aex == bex) return c <= 0;
  if (aex) {
    if (c < 0) return 1;
    /* b's end at a's excluded one: only an Integer b reaches below it */
    return 0;
  }
  if (c <= 0) return 1;
  /* b excludes an end past a's: its greatest member decides; a Float
     excluded end has none (CRuby's rescued TypeError) */
  if (b.fe) return 0;
  return a.fe ? sp_int_flt_cmp(b.last - 1, a.fend) <= 0 : b.last - 1 <= a.last;
}

sp_bool sp_frange_cover_rng(sp_FloatRange a, sp_Range b) {
  int abn = (a.omitted & SP_FRANGE_NO_BEGIN) != 0, aen = (a.omitted & SP_FRANGE_NO_END) != 0;
  int bbn = b.nobeg, ben = !b.fe && b.noend;
  int aex = a.excl != 0, bex = sp_range_excl_end(b);
  if (!bbn && !ben) {
    int e = b.fe ? sp_int_flt_cmp(b.first, b.fend) : (b.first > b.last) - (b.first < b.last);
    if (e == 2 || e > 0 || (e == 0 && bex)) return 0;
  }
  /* (the Integer begin and ends compare exactly, as == does) */
  if (!abn) {
    if (bbn) return 0;
    int c0 = sp_int_flt_cmp(b.first, a.first);
    if (c0 == 2 || c0 < 0) return 0;
  }
  if (aen) return !(ben && aex && !bex);
  if (ben) return 0;
  int c = sp_range_end_flt_cmp(b, a.last);
  if (c == 2) return 0;
  if (aex == bex) return c <= 0;
  if (aex) return c < 0;
  if (c <= 0) return 1;
  /* b excludes an end past a's: its greatest member decides */
  if (b.fe) return 0;
  c = sp_int_flt_cmp(b.last - 1, a.last);
  return c != 2 && c <= 0;
}

sp_bool sp_range_cover_frange(sp_Range r, sp_FloatRange a) {
  /* an empty operand (2.0...2.0, 3.0..2.0, 2...2.0) is covered by none, as
     CRuby's r_cover_range_p answers; only an omitted bound skips the test
     (the other bits of `omitted` say a bound was written as an Integer) */
  int abn = (a.omitted & SP_FRANGE_NO_BEGIN) != 0, aen = (a.omitted & SP_FRANGE_NO_END) != 0;
  int rbn = r.nobeg, ren = !r.fe && r.noend;
  int rex = sp_range_excl_end(r), aex = a.excl != 0;
  if (!abn && !aen && (a.first > a.last || (a.first == a.last && aex))) return 0;
  /* a beginless operand needs a beginless receiver (..10 covers ..2.0) */
  if (!rbn) {
    if (abn) return 0;
    int c0 = sp_int_flt_cmp(r.first, a.first);
    if (c0 == 2 || c0 > 0) return 0;
  }
  /* two open ends are equal: an excluded one covers only an excluded one */
  if (ren) return !(aen && rex && !aex);
  if (aen) return 0;
  /* an excluded end covers an operand end below it, or the same end when
     the operand excludes it too (1...10 covers 1.0..9.5 and 1.0...10.0) */
  /* (c is the receiver's end against the operand's, exactly) */
  int c = sp_range_end_flt_cmp(r, a.last);
  if (c == 2) return 0;
  if (rex == aex) return c >= 0;
  if (rex) return c > 0;
  /* (an operand that excludes a larger end: CRuby asks its max, which a
     Float Range refuses, so it is not covered) */
  return c >= 0;
}

sp_RbVal sp_rand_poly(sp_Random *g, sp_RbVal v, int kernel) {
  switch (v.tag) {
    case SP_TAG_INT: {
      sp_int n = v.v.i;
      if (kernel) { if (n < 0) n = -n; return n == 0 ? sp_box_float(sp_Random_rand_float(g)) : sp_box_int(sp_Random_rand_int(g, n)); }
      if (n <= 0) sp_raise_cls("ArgumentError", sp_sprintf("invalid argument - %lld", (long long)n));
      return sp_box_int(sp_Random_rand_int(g, n));
    }
    case SP_TAG_FLT: {
      sp_float f = v.v.f;
      if (!kernel) return sp_box_float(sp_Random_rand_float_bound(g, f));
      if (!isfinite(f)) sp_raise_cls("FloatDomainError", isnan(f) ? "NaN" : f < 0 ? "-Infinity" : "Infinity");
      sp_int n = (sp_int)f; if (n < 0) n = -n;
      return n > 0 ? sp_box_int(sp_Random_rand_int(g, n)) : sp_box_float(sp_Random_rand_float(g));
    }
    case SP_TAG_NIL:
      if (kernel) return sp_box_float(sp_Random_rand_float(g));
      sp_raise_cls("ArgumentError", "invalid argument - ");
      return sp_box_nil();
    case SP_TAG_BIGINT: return sp_box_bigint(sp_bigint_rand(g, (sp_Bigint *)v.v.p));
    case SP_TAG_OBJ:
      if (v.cls_id == SP_BUILTIN_RANGE && v.v.p) return sp_rand_range_v(g, *(sp_Range *)v.v.p, kernel);
      if (v.cls_id == SP_BUILTIN_FLOAT_RANGE && v.v.p) return sp_rand_frange_v(g, *(sp_FloatRange *)v.v.p, kernel);
      break;
    default: break;
  }
  sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Integer", sp_convert_src_name(v)));
  return sp_box_nil();
}

sp_PolyArray *sp_range_first_n_v(sp_Range r, sp_int n) {
  sp_range_first_n_capa(n);
  sp_int s = sp_range_step(r), cnt = sp_range_count(r);
  sp_PolyArray *a = sp_PolyArray_new(); SP_GC_ROOT(a);
  sp_int k = cnt > n ? n : cnt;
  for (sp_int i = 0; i < k; i++) sp_PolyArray_push(a, sp_box_int(r.first + i * s));
  if (r.noend && s > 0 && n > cnt) {
    /* the elements past the word, each one step on from the last */
    sp_Bigint *v = sp_bigint_new_int((int64_t)(r.first + (cnt - 1) * s)); SP_GC_ROOT(v);
    sp_Bigint *by = sp_bigint_new_int((int64_t)s); SP_GC_ROOT(by);
    for (sp_int i = cnt; i < n; i++) {
      v = sp_bigint_add(v, by);
      sp_PolyArray_push(a, sp_box_bigint(v));
    }
  }
  return a;
}

sp_RbVal sp_range_count_v(sp_Range r, int is_size) {
  if (r.nobeg && is_size) sp_raise_cls("TypeError", "can't iterate from NilClass");
  /* the boxed answer holds the Float CRuby counts an open range with */
  if (r.nobeg || r.noend) return sp_box_float(HUGE_VAL);
  /* in unsigned 64 bits, which every target has (an -m32 build has no
     __int128): the distance between the ends, over the step, plus one */
  sp_int s = sp_range_step(r);
  int64_t first = (int64_t)r.first, last = (int64_t)r.last;
  uint64_t us = s > 0 ? (uint64_t)s : (uint64_t)0 - (uint64_t)s;
  uint64_t dist;
  if (s > 0) {
    if (last < first || (r.excl && last == first)) return sp_box_int(0);
    dist = (uint64_t)last - (uint64_t)first - (r.excl ? 1 : 0);
  }
  else {
    if (last > first || (r.excl && last == first)) return sp_box_int(0);
    dist = (uint64_t)first - (uint64_t)last - (r.excl ? 1 : 0);
  }
  uint64_t q = dist / us;   /* the count is q + 1, which can be 2**64 */
  if (q < (uint64_t)INTPTR_MAX) return sp_box_int((sp_int)(q + 1));
  /* q + 1 = 2 * (q >> 1) + (q & 1) + 1, each part an int64 */
  sp_Bigint *half = sp_bigint_new_int((int64_t)(q >> 1)); SP_GC_ROOT(half);
  sp_Bigint *acc = sp_bigint_add(half, half); SP_GC_ROOT(acc);
  acc = sp_bigint_add(acc, sp_bigint_new_int((int64_t)(q & 1) + 1));
  return sp_box_bigint(acc);
}

sp_RbVal sp_encoding_compatible(sp_RbVal o1, sp_RbVal o2) {
  SP_GC_ROOT_RBVAL(o1); SP_GC_ROOT_RBVAL(o2);
  int isstr1, isstr2;
  const char *e1 = sp_enc_compat_name(o1, &isstr1), *e2 = sp_enc_compat_name(o2, &isstr2);
  if (!e1 || !e2) return sp_box_nil();
  sp_RbVal r1 = sp_box_encoding((sp_Encoding){ e1 }), r2 = sp_box_encoding((sp_Encoding){ e2 });
  if (strcmp(e1, e2) == 0) return r1;
  const char *s1 = isstr1 ? sp_rbval_string_bytes(o1) : NULL, *s2 = isstr2 ? sp_rbval_string_bytes(o2) : NULL;
  if (s1 == NULL) s1 = sp_str_empty;
  if (s2 == NULL) s2 = sp_str_empty;
  if (isstr2 && sp_str_byte_len(s2) == 0) return r1;
  if (isstr1 && isstr2 && sp_str_byte_len(s1) == 0) return sp_str_ascii_only(s2) ? r1 : r2;
  if (!sp_enc_name_ascii_compat(e1) || !sp_enc_name_ascii_compat(e2)) return sp_box_nil();
  if (!isstr2 && strcmp(e2, sp_encoding_us_ascii().name) == 0) return r1;
  if (!isstr1 && strcmp(e1, sp_encoding_us_ascii().name) == 0) return r2;
  if (!isstr1) { const char *t = s1; s1 = s2; s2 = t; int ti = isstr1; isstr1 = isstr2; isstr2 = ti; }
  if (isstr1) {
    int cr1 = sp_str_ascii_only(s1) ? 7 : 8;
    if (isstr2) {
      int cr2 = sp_str_ascii_only(s2) ? 7 : 8;
      if (cr1 != cr2) { if (cr1 == 7) return r2; if (cr2 == 7) return r1; }
      if (cr2 == 7) return r1;
    }
    if (cr1 == 7) return r2;
  }
  return sp_box_nil();
}

const char *sp_convert_src_name(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return SPL("nil");
  if (v.tag == SP_TAG_BOOL) return v.v.b ? SPL("true") : SPL("false");
  return sp_poly_class_name(v);
}

sp_int sp_poly_to_i_meth(sp_RbVal v) {
  if (v.tag == SP_TAG_FLT) return sp_float_to_i_checked(v.v.f);
  /* a shared String handle converts as the String it holds (#7263) */

  if (v.tag == SP_TAG_OBJ && (v.cls_id >= 0 || v.cls_id == SP_BUILTIN_OBJECT || v.cls_id == SP_BUILTIN_BASIC_OBJECT)) sp_raise_nomethod(sp_nomethod_msg("to_i", v));
  /* IO#to_i is its file descriptor, as the typed call answers */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_IO && v.v.p) return sp_File_fileno((sp_File *)v.v.p);
  /* true, false, a Symbol, an Array, a Hash and a Range have no #to_i: the
     conversion below answered 1, 0 or the Symbol's id where CRuby raises */
  if (v.tag == SP_TAG_BOOL || v.tag == SP_TAG_SYM ||
      (v.tag == SP_TAG_OBJ && (sp_poly_is_array_kind(v.cls_id) || sp_poly_is_hash_kind(v.cls_id) ||
                               v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_FLOAT_RANGE ||
                               v.cls_id == SP_BUILTIN_STR_RANGE)))
    sp_raise_nomethod(sp_nomethod_msg("to_i", v));
  /* The call answers an sp_int, and a Bignum is one Integer that does not
     fit it: say so rather than hand back its low word (#4665). Promoting
     the slot is the wider question of #2024. */
  if (v.tag == SP_TAG_BIGINT) sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
  /* a Complex is its Complex#to_i, as the typed receiver answers */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX && v.v.p) return sp_complex_to_int(*(sp_Complex *)v.v.p);
  return sp_poly_to_i(v);
}

sp_RbVal sp_poly_prec_n(sp_RbVal v, sp_int n, int op) {
  const char *nm = op == SP_PREC_FLOOR ? "floor" : op == SP_PREC_CEIL ? "ceil" : "truncate";
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_IO && op == SP_PREC_TRUNC) return sp_poly_io_truncate(v, sp_oint_of(n));
  if (SP_UNLIKELY(v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME && v.v.p) && op != SP_PREC_TRUNC)
    return sp_box_timev(sp_timev_round_to(*(sp_Time *)v.v.p, n, op == SP_PREC_CEIL ? 1 : 0));
  if (v.tag == SP_TAG_FLT) {
    double x = v.v.f;
    if (n > 0) return sp_box_float(sp_float_prec_op(x, n, op));
    return sp_float_round_digits_v(op == SP_PREC_FLOOR ? 'f' : op == SP_PREC_CEIL ? 'c' : 't', x, n, -1);
  }
  /* the typed Integer path's helper, whose multiple may pass the word and
     be a Bignum (-1.floor(-19) is -10**19) */
  if (v.tag == SP_TAG_INT) return sp_int_round_digits_v(op == SP_PREC_FLOOR ? 'f' : op == SP_PREC_CEIL ? 'c' : 't', v.v.i, n);
  if (v.tag == SP_TAG_BIGINT) {
    /* the typed Bignum path's helper: 1 floor, 2 ceil, and truncate is the
       one of the two toward zero */
    sp_int_round_check_ndigits(n);
    if (n >= 0 || !v.v.p) return v;
    sp_Bigint *b = (sp_Bigint *)v.v.p;
    int md = op == SP_PREC_FLOOR ? 1 : op == SP_PREC_CEIL ? 2 : (sp_bigint_sign(b) < 0 ? 2 : 1);
    return sp_box_bigint(sp_bigint_round_prec(b, n, md));
  }
  if (sp_poly_is_rational(v)) {
    sp_Rational r = sp_poly_as_rational(v);
    sp_Rational q = op == SP_PREC_FLOOR ? sp_rational_floor_prec(r, n) : op == SP_PREC_CEIL ? sp_rational_ceil_prec(r, n) : sp_rational_truncate_prec(r, n);
    if (n > 0) return sp_box_rational(q);
    return sp_box_int(q.num / q.den);
  }
  sp_raise_poly_nomethod(nm, v);
}

sp_float sp_bigint_fdiv(sp_Bigint *x, sp_Bigint *y) {
  if (sp_bigint_fits_int(x) && sp_bigint_fits_int(y)) return sp_int_fdiv(sp_bigint_to_int(x), sp_bigint_to_int(y));
  sp_Bigint *g = sp_bigint_gcd(x, y);
  if (!(sp_bigint_fits_int(g) && sp_bigint_to_int(g) <= 1)) { x = sp_bigint_div(x, g); y = sp_bigint_div(y, g); }
  if (sp_bigint_fits_int(x) && sp_bigint_fits_int(y)) return sp_int_fdiv(sp_bigint_to_int(x), sp_bigint_to_int(y));
  if (sp_bigint_fits_int(y)) {
    int64_t iy = sp_bigint_to_int(y);
    if (iy >= -(INT64_C(1) << 62) && iy < (INT64_C(1) << 62)) {
      double dx = sp_bigint_to_double(x);
      if (!isinf(dx)) return dx / (double)iy;
    }
  }
  int64_t ey = (int64_t)sp_bigint_bit_length(sp_bigint_abs_v(y)) - 64;
  if (ey) y = sp_bigint_shr(y, ey);
  int64_t ex = (int64_t)sp_bigint_bit_length(sp_bigint_abs_v(x)) - 128;
  if (ex > 64) ex -= 64;
  else if (ex > 0) ex = 0;
  if (ex) x = sp_bigint_shr(x, ex);
  int neg = (sp_bigint_sign(x) < 0) != (sp_bigint_sign(y) < 0);
  double d = sp_bigint_to_double(sp_bigint_div(sp_bigint_abs_v(x), sp_bigint_abs_v(y)));
  int64_t e = ex - ey;
  d = e > 4096 ? (d == 0.0 ? 0.0 : HUGE_VAL) : e < -4096 ? 0.0 : ldexp(d, (int)e);
  return neg ? -d : d;
}

sp_RbVal sp_poly_remainder(sp_RbVal a, sp_RbVal b) {
  SP_POLY_COERCE_NUM("remainder");
  if (!sp_poly_numeric_p(a) && !sp_poly_is_rational(a) && !sp_poly_is_brat(a))
    sp_raise_poly_nomethod("remainder", a);
  /* a program's own Numeric stays the coerce error here: CRuby's remainder
     asks it `> 0` after the modulo, which the Floats it coerces to cannot */
  if (SP_UNLIKELY(sp_poly_is_user_obj(b))) sp_poly_div_operand_fail(a, b, NULL);
  sp_poly_div_operand(&a, &b, NULL);
  /* two exact numbers with a Rational, a Bignum or a big Rational among
     them, in Bignums (sp_rat_mod_v) */
  if ((sp_poly_is_rat_kind(a) || sp_poly_is_rat_kind(b)) &&
      sp_poly_is_exact_num(a) && sp_poly_is_exact_num(b))
    return sp_rat_mod_v(a, b, 1, NULL);
  /* Two exact operands answer exactly, as the typed path does: reading a
     Rational through a double turned `Rational(3,4).remainder(2)` into 0.75
     where CRuby (and spinel's own typed arm) answer (3/4). */
  if (!(a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT) &&
      (sp_poly_is_rational(a) || sp_poly_is_rational(b))) {
    sp_Rational ra = sp_poly_as_rational(a), rb = sp_poly_as_rational(b);
    if (rb.num == 0) sp_raise_cls("ZeroDivisionError", "divided by 0");
    return sp_box_rational(sp_rational_rem(ra, rb));
  }
  /* an Integer by an infinite Float of the other sign is the Integer
     itself, as CRuby's num_remainder answers and the typed Integer#remainder
     does; fmod would answer it as a Float */
  if (a.tag == SP_TAG_INT && b.tag == SP_TAG_FLT && isinf(b.v.f) &&
      a.v.i != 0 && (a.v.i < 0) != (b.v.f < 0))
    return a;
  /* a Rational by a Float is num_remainder over Numeric#%: z = x % y
     (sp_rat_fmod_f: NaN by an infinite y, the floor's FloatDomainError by a
     NaN one), and where z is not 0 and the signs differ, x itself by an
     infinite y and z - y by a finite one */
  if (b.tag == SP_TAG_FLT && (sp_poly_is_rational(a) || (sp_poly_is_brat(a) && a.v.p))) {
    int sa = sp_poly_is_rational(a) ? (sp_poly_as_rational(a).num > 0) - (sp_poly_as_rational(a).num < 0)
                                    : sp_bigint_sign(((sp_BigRational *)a.v.p)->num);
    double y = b.v.f, z = sp_rat_fmod_f(sp_poly_to_f_with_rational(a), y);
    if (z != 0.0 && sa != 0 && (sa < 0) != (y < 0)) return isinf(y) ? a : sp_box_float(z - y);
    return sp_box_float(z);
  }
  if (a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT ||
      sp_poly_is_rational(a) || sp_poly_is_rational(b)) {
    sp_float fa = sp_poly_to_f_with_rational(a), fb = sp_poly_to_f_with_rational(b);
    if (fb == 0) sp_raise_cls("ZeroDivisionError", "divided by 0");
    /* fmod is exact: a - b * trunc(a / b) rounded the quotient, so a
       Bignum's (2**70).remainder(2.5) answered 0.0 (CRuby: 1.5) */
    return sp_box_float(fmod(fa, fb));
  }
  if ((a.tag == SP_TAG_BIGINT || b.tag == SP_TAG_BIGINT)) return sp_box_bigint(sp_bigint_remainder(sp_poly_as_bigint(a), sp_poly_as_bigint(b)));
  { sp_int ia = sp_poly_to_i(a), ib = sp_poly_to_i(b);
    if (ib == 0) sp_raise_cls("ZeroDivisionError", "divided by 0");
    return sp_box_int(ia - ib * (ia / ib)); }
}

sp_RbVal sp_poly_fill(sp_RbVal recv, sp_RbVal v, int argc, sp_oint start, sp_oint len) {
  if (!(recv.tag == SP_TAG_OBJ && sp_poly_is_array_kind(recv.cls_id))) sp_raise_nomethod(sp_nomethod_msg("fill", recv));
  if (sp_poly_array_frozen(recv)) sp_raise_frozen_array_at(recv.v.p, recv.cls_id);
  sp_PolyArray *p = recv.cls_id == SP_BUILTIN_POLY_ARRAY ? (sp_PolyArray *)recv.v.p : NULL;
  sp_int alen = sp_poly_arr_len(recv), s = 0, e = alen;
  if (argc >= 2 && !start.nil) { s = start.v < 0 ? start.v + alen : start.v; if (s < 0) s = 0; }
  if (argc == 3 && !len.nil) e = len.v < 0 ? s : s + len.v;
  else if (s > alen) e = s;
  if (recv.cls_id == SP_BUILTIN_POLY_ARRAY) {
    for (sp_int i = s; i < e; i++) sp_PolyArray_set(p, i, v);
    return recv;
  }
  if (e <= alen && recv.cls_id == SP_BUILTIN_INT_ARRAY && v.tag == SP_TAG_INT) {
    for (sp_int i = s; i < e; i++) sp_IntArray_set((sp_IntArray *)recv.v.p, i, v.v.i);
    return recv;
  }
  if (e <= alen && recv.cls_id == SP_BUILTIN_FLT_ARRAY && v.tag == SP_TAG_FLT) {
    for (sp_int i = s; i < e; i++) sp_FloatArray_set((sp_FloatArray *)recv.v.p, i, v.v.f);
    return recv;
  }
  SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(v);
  p = sp_poly_to_poly_array(recv); SP_GC_ROOT(p);
  for (sp_int i = s; i < e; i++) sp_PolyArray_set(p, i, v);
  sp_poly_arr_writeback(recv, p);
  return recv;
}

sp_int sp_poly_arr_cmp(sp_RbVal a, sp_RbVal b, sp_bool *comparable) {
  /* Same object compares equal in O(1); this also terminates self-referential
     arrays (a contains a), which would otherwise recurse without bound. */
  if (a.v.p == b.v.p) { *comparable = TRUE; return 0; }
  sp_int la = sp_poly_arr_len(a), lb = sp_poly_arr_len(b);
  sp_int n = la < lb ? la : lb;
  /* Two DISTINCT arrays that each contain themselves meet the same pair again
     one level down. CRuby counts a repeated pair as equal and lets the lengths
     decide -- `a <=> [a, 1]` is -1 -- so skipping the element loop is exactly
     that answer, not a shortcut around it. */
  if (!sp_poly_recur_seen(SP_POLY_RECUR_EQ, a.v.p, b.v.p)) {
    SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);  /* as sp_PolyArray_eq */
    int mark = sp_poly_recur_push(SP_POLY_RECUR_EQ, a.v.p, b.v.p);
    for (sp_int i = 0; i < n; i++) {
      sp_oint r = sp_poly_spaceship(sp_poly_arr_get(a, i), sp_poly_arr_get(b, i));
      if (r.nil) { sp_poly_recur_pop(mark); *comparable = FALSE; return 0; }
      if (r.v != 0) { sp_poly_recur_pop(mark); *comparable = TRUE; return r.v < 0 ? -1 : 1; }
    }
    sp_poly_recur_pop(mark);
  }
  *comparable = TRUE;
  return (la > lb) - (la < lb);
}

int sp_poly_splice_unboxed(sp_RbVal recv, sp_int start, sp_int len, sp_PolyArray *src) {
  sp_int n = src->len;
  int strings = recv.cls_id == SP_BUILTIN_STR_ARRAY;
  int tag = recv.cls_id == SP_BUILTIN_INT_ARRAY ? SP_TAG_INT : SP_TAG_FLT;
  for (sp_int i = 0; i < n; i++)
    if (strings ? !sp_rbval_is_string(src->data[i]) : src->data[i].tag != tag) return 0;
  void *row = sp_pl_alloc(sizeof(sp_RbVal) * (size_t)(n > 0 ? n : 1));
  if (!row) sp_oom_die();
  if (!strings && tag == SP_TAG_INT) {
    sp_int *r = (sp_int *)row;
    for (sp_int i = 0; i < n; i++) r[i] = src->data[i].v.i;
    sp_IntArray_splice((sp_IntArray *)recv.v.p, start, len, r, n);
  } else if (!strings) {
    sp_float *r = (sp_float *)row;
    for (sp_int i = 0; i < n; i++) r[i] = src->data[i].v.f;
    sp_FloatArray_splice((sp_FloatArray *)recv.v.p, start, len, r, n);
  } else {
    sp_strelem *r = (sp_strelem *)row;
    SP_GC_ROOT(src);
    for (sp_int i = 0; i < n; i++) r[i] = (sp_strelem)src->data[i].v.p;
    sp_StrArray_splice((sp_StrArray *)recv.v.p, start, len, r, n);
  }
  sp_pl_free(row);
  return 1;
}

sp_RbVal sp_poly_splice_range(sp_RbVal recv, sp_Range r, sp_RbVal src) {
  if (sp_rbval_is_string(recv)) {
    SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(src);
    sp_int first, count;
    sp_str_aset_range_span(r, (sp_int)sp_str_length(sp_rbval_string_bytes(recv)), &first, &count);
    return sp_poly_splice(recv, first, count, src);
  }
  /* frozen precedes range validation (CRuby's modify-check runs first) */
  if (recv.tag == SP_TAG_OBJ && sp_typed_arr_frozen(recv)) sp_raise_frozen_array_v(recv);
  r = sp_range_ix(r);   /* an index span: each end through to_int */
  sp_int alen = sp_poly_arr_len(recv);
  sp_int first = r.first;
  if (r.nobeg) first = 0;      /* beginless */
  else if (first < 0) {
    if (first < -alen) sp_raise_cls("RangeError", sp_sprintf("%s out of range", sp_range_str(r)));
    first += alen;
  }
  sp_int len;
  if (r.noend) { len = alen - first; if (len < 0) len = 0; }  /* endless */
  else {
    sp_int last = r.last < 0 ? r.last + alen : r.last;
    len = last - first + (r.excl ? 0 : 1);
    if (len < 0) len = 0;
  }
  return sp_poly_splice(recv, first, len, src);
}

static inline sp_bool sp_rbval_is_prim_eql(sp_RbVal v) {
  switch (v.tag) {
    case SP_TAG_INT: case SP_TAG_FLT: case SP_TAG_NIL: case SP_TAG_BOOL: case SP_TAG_SYM:
      return TRUE;
    case SP_TAG_OBJ:
      return v.cls_id == SP_BUILTIN_STRBUF;
    default:
      return FALSE;
  }
}

/* Pre-sized sp_EqlSet init: allocates tbl (power-of-two >= 2 * est) and
   vals once up front when est exceeds inline capacity (8), eliminating
   repeated rehashes and PolyArray reallocs. Caller must root s->vals and
   s->tbl before calling. */
static void sp_eqlset_init_cap(sp_EqlSet *s, sp_int est) {
  if (est <= SP_EQLSET_INL_SLOTS / 2) {
    s->tbl = NULL;
    s->slots = SP_EQLSET_INL_SLOTS;
    memset(s->inl, 0, sizeof s->inl);
    s->vals = sp_PolyArray_new();
    return;
  }
  sp_int slots = SP_EQLSET_INL_SLOTS;
  sp_int max_slots = SP_ARY_MAX_SIZE / 4;
  while (slots < max_slots && slots / 2 < est) slots *= 2;
  s->tbl = sp_IntArray_new_fill(2 * slots, 0);
  s->slots = slots;
  s->vals = sp_PolyArray_new_cap(est > SP_ARY_MAX_SIZE ? SP_ARY_MAX_SIZE : est);
}

sp_PolyArray *sp_PolyArray_intersect_eql(sp_PolyArray *a, sp_PolyArray *b) {
  SP_GC_ROOT(a); SP_GC_ROOT(b);
  if (!a || !b || !a->len || !b->len) return sp_PolyArray_new();
  if (a->len <= SP_ARRAY_SMALL_LEN && b->len <= SP_ARRAY_SMALL_LEN) {
    sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
    for (sp_int i = 0; i < a->len; i++) {
      sp_RbVal v = a->data[i]; SP_GC_ROOT_RBVAL(v);
      sp_bool in_b = FALSE;
      for (sp_int j = 0; j < b->len; j++) {
        if (sp_poly_eql_strict(v, b->data[j])) { in_b = TRUE; break; }
      }
      if (!in_b) continue;
      sp_bool in_r = FALSE;
      for (sp_int j = 0; j < r->len; j++) {
        if (sp_poly_eql_strict(v, r->data[j])) { in_r = TRUE; break; }
      }
      if (!in_r) sp_PolyArray_push(r, v);
    }
    return r;
  }
  /* When |a| is much smaller than |b| (|a| * 4 < |b| and |b| > 32) and every
     element of `a` is a built-in primitive (symmetric/transitive equality, no
     user #eql?), hash the smaller side `a` instead of all of `b`, mark matched
     slots while scanning `b`, and emit hit elements in `a`'s exact
     first-occurrence order. Non-primitive `a` falls through to right-hashing
     so asymmetric user `#eql?` matches CRuby exactly. */
  if (b->len > 32 && a->len < b->len / 4) {
    sp_bool a_prim = TRUE;
    for (sp_int i = 0; i < a->len; i++) {
      if (!sp_rbval_is_prim_eql(a->data[i])) { a_prim = FALSE; break; }
    }
    if (a_prim) {
      sp_EqlSet in = { NULL }; SP_GC_ROOT(in.vals); SP_GC_ROOT(in.tbl);
      sp_eqlset_of(&in, sp_box_poly_array(a));
      sp_int m = in.vals->len;
      if (m == 0) return sp_PolyArray_new();
      sp_int hits = 0;
      sp_int mask = in.slots - 1;
      for (sp_int i = 0; i < b->len; i++) {
        sp_RbVal v = b->data[i]; SP_GC_ROOT_RBVAL(v);
        sp_int h = sp_rbval_hash_key(v);
        sp_int *d = sp_eqlset_data(&in);
        for (sp_int slot = sp_hash_slot(h) & mask;; slot = (slot + 1) & mask) {
          sp_int k = d[2 * slot];
          if (!k) break;
          if (d[2 * slot + 1] != h) continue;
          if (sp_poly_eql_strict(in.vals->data[(k < 0 ? -k : k) - 1], v)) {
            if (k > 0) { d[2 * slot] = -k; hits++; }
            break;
          }
        }
      }
      if (hits == 0) return sp_PolyArray_new();
      if (hits == m) return in.vals;
      sp_PolyArray *r = sp_PolyArray_new_cap(hits);
      uint64_t hit_stack[8];
      size_t nwords = (size_t)((m + 63) >> 6);
      uint64_t *hit_bits = nwords <= 8 ? hit_stack : (uint64_t *)malloc(nwords * sizeof(uint64_t));
      if (!hit_bits) sp_oom_die();
      memset(hit_bits, 0, nwords * sizeof(uint64_t));
      sp_int *d = sp_eqlset_data(&in);
      for (sp_int j = 0; j < in.slots; j++) {
        sp_int k = d[2 * j];
        if (k < 0) {
          sp_int idx = (-k) - 1;
          hit_bits[(size_t)idx >> 6] |= (uint64_t)1 << (idx & 63);
        }
      }
      sp_int w = 0;
      for (sp_int k = 0; k < m; k++) {
        if ((hit_bits[(size_t)k >> 6] >> (k & 63)) & 1u)
          r->data[w++] = in.vals->data[k];
      }
      r->len = w;
      sp_gc_wb((void *)r);
      if (hit_bits != hit_stack) free(hit_bits);
      return r;
    }
  }
  /* b's set; a value of a that matches an entry takes it, as CRuby's
     delete from its Hash, so a later equal one finds it taken */
  sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
  sp_EqlSet in = { NULL }; SP_GC_ROOT(in.vals); SP_GC_ROOT(in.tbl);
  sp_eqlset_of(&in, sp_box_poly_array(b));
  for (sp_int i = 0; i < a->len; i++) {
    sp_RbVal v = a->data[i]; SP_GC_ROOT_RBVAL(v);
    sp_int at = sp_eqlset_slot(&in, v, sp_rbval_hash_key(v));
    sp_int *d = sp_eqlset_data(&in);
    if (d[2 * at] > 0) { d[2 * at] = -d[2 * at]; sp_PolyArray_push(r, v); }
  }
  return r;
}

void sp_PolyArray_flatten_into(sp_PolyArray *dst, sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ) { sp_PolyArray_push(dst, v); return; }
  if (v.cls_id == SP_BUILTIN_INT_ARRAY) { sp_IntArray *ia = (sp_IntArray *)v.v.p; for (sp_int i = 0; i < ia->len; i++) sp_PolyArray_push(dst, sp_IntArray_box_elem(ia, i)); return; }
  if (v.cls_id == SP_BUILTIN_STR_ARRAY) { sp_StrArray *sa = (sp_StrArray *)v.v.p; for (sp_int i = 0; i < sa->len; i++) sp_PolyArray_push(dst, SP_SEBOX(sa->data[i])); return; }
  if (v.cls_id == SP_BUILTIN_SYM_ARRAY) { sp_IntArray *ya = (sp_IntArray *)v.v.p; for (sp_int i = 0; i < ya->len; i++) sp_PolyArray_push(dst, sp_box_sym((sp_sym)ya->data[ya->start + i])); return; }
  if (v.cls_id == SP_BUILTIN_FLT_ARRAY) { sp_FloatArray *fa = (sp_FloatArray *)v.v.p; for (sp_int i = 0; i < fa->len; i++) sp_PolyArray_push(dst, sp_FloatArray_box_elem(fa, i)); return; }
  if (v.cls_id == SP_BUILTIN_PTR_ARRAY) { sp_PolyArray_flatten_into(dst, sp_box_poly_array(sp_PtrArray_to_poly((sp_PtrArray *)v.v.p))); return; }   /* rows or objects (#4486) */
  if (v.cls_id == SP_BUILTIN_POLY_ARRAY) {
    sp_PolyArray *pa = (sp_PolyArray *)v.v.p;
    if (sp_poly_recur_seen(SP_POLY_RECUR_FLATTEN, pa, NULL))
      sp_poly_recur_raise(SP_POLY_RECUR_FLATTEN, "tried to flatten recursive array");
    int mark = sp_poly_recur_push(SP_POLY_RECUR_FLATTEN, pa, NULL);
    for (sp_int i = 0; i < pa->len; i++) sp_PolyArray_flatten_into(dst, pa->data[i]);
    sp_poly_recur_pop(mark);
    return;
  }
  /* A user object answering #to_ary is spliced in as that array, as
     CRuby's flatten does for any element that converts (#5057) */
  if (v.cls_id >= 0 && v.v.p && sp_obj_to_ary_fn) {
    sp_RbVal a = sp_obj_to_ary_fn(v);
    if (a.tag == SP_TAG_OBJ && a.v.p && sp_poly_is_array_kind(a.cls_id)) {
      SP_GC_ROOT_RBVAL(a);
      sp_PolyArray_flatten_into(dst, a);
      return;
    }
  }
  /* Other array variants fall through as opaque elements; rare for
     deep-flatten use cases. */
  sp_PolyArray_push(dst, v);
}

void sp_PolyArray_flatten_into_d(sp_PolyArray *out, sp_RbVal v, sp_int depth) {
  /* an element answering #to_ary unwraps as that array (#5057) */
  if (depth != 0 && v.tag == SP_TAG_OBJ && v.cls_id >= 0 && v.v.p && sp_obj_to_ary_fn) {
    sp_RbVal a = sp_obj_to_ary_fn(v);
    if (a.tag == SP_TAG_OBJ && a.v.p && sp_poly_is_array_kind(a.cls_id)) { SP_GC_ROOT_RBVAL(a); v = a; }
  }
  if (depth != 0 && v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id)) {
    /* Only the unlimited walk (a negative depth) can be trapped by a cycle. A
       counted one ends by counting down, and CRuby prints [[[...]]] for it
       rather than raising, so it carries no path. */
    if (depth < 0 && sp_poly_recur_seen(SP_POLY_RECUR_FLATTEN, v.v.p, NULL))
      sp_poly_recur_raise(SP_POLY_RECUR_FLATTEN, "tried to flatten recursive array");
    sp_PolyArray *in = sp_poly_to_poly_array(v); SP_GC_ROOT(in);
    int mark = depth < 0 ? sp_poly_recur_push(SP_POLY_RECUR_FLATTEN, v.v.p, NULL)
                         : sp_poly_recur_save();
    for (sp_int i = 0; i < in->len; i++)
      sp_PolyArray_flatten_into_d(out, in->data[i], depth - 1);
    sp_poly_recur_pop(mark);
    return;
  }
  sp_PolyArray_push(out, v);
}

void sp_PolyArray_flatten_into_n(sp_PolyArray *dst, sp_RbVal v, sp_int depth) {
  if (depth == 0 || v.tag != SP_TAG_OBJ) { sp_PolyArray_push(dst, v); return; }
  /* an element answering #to_ary unwraps as that array (#5057) */
  if (v.cls_id >= 0 && v.v.p && sp_obj_to_ary_fn) {
    sp_RbVal a = sp_obj_to_ary_fn(v);
    if (a.tag == SP_TAG_OBJ && a.v.p && sp_poly_is_array_kind(a.cls_id)) { SP_GC_ROOT_RBVAL(a); v = a; }
  }
  if (v.cls_id == SP_BUILTIN_INT_ARRAY) { sp_IntArray *ia = (sp_IntArray *)v.v.p; for (sp_int i = 0; i < ia->len; i++) sp_PolyArray_push(dst, sp_IntArray_box_elem(ia, i)); return; }
  if (v.cls_id == SP_BUILTIN_STR_ARRAY) { sp_StrArray *sa = (sp_StrArray *)v.v.p; for (sp_int i = 0; i < sa->len; i++) sp_PolyArray_push(dst, SP_SEBOX(sa->data[i])); return; }
  if (v.cls_id == SP_BUILTIN_SYM_ARRAY) { sp_IntArray *ya = (sp_IntArray *)v.v.p; for (sp_int i = 0; i < ya->len; i++) sp_PolyArray_push(dst, sp_box_sym((sp_sym)ya->data[ya->start + i])); return; }
  if (v.cls_id == SP_BUILTIN_FLT_ARRAY) { sp_FloatArray *fa = (sp_FloatArray *)v.v.p; for (sp_int i = 0; i < fa->len; i++) sp_PolyArray_push(dst, sp_FloatArray_box_elem(fa, i)); return; }
  if (v.cls_id == SP_BUILTIN_PTR_ARRAY) { sp_PolyArray_flatten_into_n(dst, sp_box_poly_array(sp_PtrArray_to_poly((sp_PtrArray *)v.v.p)), depth); return; }
  if (v.cls_id == SP_BUILTIN_POLY_ARRAY) {
    sp_PolyArray *pa = (sp_PolyArray *)v.v.p;
    /* A negative depth is the "no limit" form, and the only one a cycle can
       trap; it stays negative rather than counting down from INT64_MAX, so the
       walk that carries the path is the one the code says it is. */
    if (depth < 0) {
      if (sp_poly_recur_seen(SP_POLY_RECUR_FLATTEN, pa, NULL))
        sp_poly_recur_raise(SP_POLY_RECUR_FLATTEN, "tried to flatten recursive array");
      int mark = sp_poly_recur_push(SP_POLY_RECUR_FLATTEN, pa, NULL);
      for (sp_int i = 0; i < pa->len; i++) sp_PolyArray_flatten_into_n(dst, pa->data[i], depth);
      sp_poly_recur_pop(mark);
      return;
    }
    for (sp_int i = 0; i < pa->len; i++) sp_PolyArray_flatten_into_n(dst, pa->data[i], depth - 1);
    return;
  }
  sp_PolyArray_push(dst, v);
}

void sp_poly_match_check(sp_RbVal a, const char *m, sp_int n, sp_RbVal *args) {
  sp_RbVal b = args[0];
  if (b.tag == SP_TAG_OBJ && b.cls_id >= 0 &&
      (sp_rbval_is_string(a) || a.tag == SP_TAG_SYM ||
       (a.tag == SP_TAG_OBJ && (a.cls_id == SP_BUILTIN_STRBUF || a.cls_id == SP_BUILTIN_REGEX)))) {
    sp_RbVal converted = sp_poly_check_str_box(b);
    if (!sp_poly_nil_p(converted)) args[0] = b = converted;
  }
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_REGEX) {
    if (!(b.tag == SP_TAG_NIL || sp_rbval_is_string(b) || b.tag == SP_TAG_SYM ||
          (b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_STRBUF)))
      sp_raise_no_str_conversion(b);
    return;
  }
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_MATCHDATA && strcmp(m, "match") == 0)
    sp_raise_arity(n, 1, 1, NULL);
  if (!(sp_rbval_is_string(a) || a.tag == SP_TAG_SYM || (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_STRBUF)))
    sp_raise_nomethod(sp_nomethod_msg_args(m, a, n, args));
  if (!(sp_rbval_is_string(b) ||
        (b.tag == SP_TAG_OBJ && (b.cls_id == SP_BUILTIN_STRBUF || b.cls_id == SP_BUILTIN_REGEX))))
    sp_scan_bad_pattern(b);
}

void sp_PolyArray_rotate_bang(sp_PolyArray*a,sp_int n){
  if (SP_UNLIKELY(!a)) sp_nil_recv("rotate!");
  if(a->frozen){sp_raise_frozen_array_at(a, SP_BUILTIN_POLY_ARRAY);return;}
  if(a->len<=0)return;
  n=((n%a->len)+a->len)%a->len;
  if(n==0)return;
  sp_RbVal*d=a->data;
  sp_int rest=a->len-n;
  sp_int keep=n<rest?n:rest;
  sp_RbVal stackbuf[32];
  sp_RbVal*t=keep<=32?stackbuf:(sp_RbVal*)malloc(sizeof(sp_RbVal)*(size_t)keep);
  if(!t)sp_oom_die();
  if(n<=rest){
    memcpy(t,d,sizeof(sp_RbVal)*(size_t)n);
    memmove(d,d+n,sizeof(sp_RbVal)*(size_t)rest);
    memcpy(d+rest,t,sizeof(sp_RbVal)*(size_t)n);
  }
  else{
    memcpy(t,d+n,sizeof(sp_RbVal)*(size_t)rest);
    memmove(d+rest,d,sizeof(sp_RbVal)*(size_t)n);
    memcpy(d,t,sizeof(sp_RbVal)*(size_t)rest);
  }
  if(t!=stackbuf)free(t);
}

sp_RbVal sp_nmin_filter(sp_PolyArray *buf, sp_int n, int rev) {
  sp_RbVal *beg = buf->data;
  sp_int left = 0, right = buf->len - 1, store_index = 0;
#define SP_NMIN_SWAP(i, j) do { sp_RbVal _sw = beg[i]; beg[i] = beg[j]; beg[j] = _sw; } while (0)
  for (;;) {
    sp_int pivot_index = left + (right - left) / 2, num_pivots = 1;
    SP_NMIN_SWAP(pivot_index, right);
    pivot_index = right;
    store_index = left;
    sp_int i = left;
    while (i <= right - num_pivots) {
      sp_int c = sp_nmin_cmp(beg[i], beg[pivot_index], rev);
      if (c == 0) { SP_NMIN_SWAP(i, right - num_pivots); num_pivots++; continue; }
      if (c < 0) { SP_NMIN_SWAP(i, store_index); store_index++; }
      i++;
    }
    sp_int j = store_index;
    for (i = right; right - num_pivots < i; i--)
      if (j <= i) { SP_NMIN_SWAP(j, i); j++; }
    if (store_index <= n && n <= store_index + num_pivots) break;
    if (n < store_index) right = store_index - 1;
    else left = store_index + num_pivots;
  }
#undef SP_NMIN_SWAP
  sp_RbVal limit = beg[store_index];
  buf->len = n;
  return limit;
}

sp_StrPolyHash *sp_md_named_captures(sp_MatchData *m) {
  SP_GC_ROOT(m);      /* a new MatchData is held only here */
  sp_StrPolyHash *h = sp_StrPolyHash_new();
  if (!m) return h;
  SP_GC_ROOT(h);      /* the copy and the aref below allocate */
  int n = re_num_named(m->pat);
  for (int i = 0; i < n; i++) {
    int g = -1;
    const char *nm = re_named_name(m->pat, i, &g);
    /* the engine's own C string, with no tag byte: copied as one
       (sp_Regexp_names), and rooted while the value allocates */
    if (nm) {
      const char *k = sp_str_dup_external(nm); SP_GC_ROOT_STR(k);
      /* a name repeated across branches reads the group that matched */
      g = sp_re_name_group(m->pat, nm, m->caps, m->ncap * 2);
      sp_RbVal v = sp_MatchData_aref_box(m, g);
      sp_StrPolyHash_set(h, k, v);
    }
  }
  return h;
}

sp_RbVal sp_poly_hash_foreign_miss(sp_RbVal recv, sp_RbVal key) {
  if (recv.tag != SP_TAG_OBJ || !recv.v.p) return sp_box_nil();
  SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(key);
  switch (recv.cls_id) {
    case SP_BUILTIN_SYM_POLY_HASH: {
      sp_SymPolyHash *h = (sp_SymPolyHash *)recv.v.p;
      if (!h->dproc) return h->default_v;
      if (sp_hash_default_is_proc(h->dproc_self)) return sp_penum_call2(h->dproc_self, recv, key);
      sp_sym k = key.tag == SP_TAG_INT ? (sp_sym)key.v.i : (sp_sym)0;
      return h->dproc(h, k, h->dproc_self);
    }
    case SP_BUILTIN_STR_POLY_HASH: {
      sp_StrPolyHash *h = (sp_StrPolyHash *)recv.v.p;
      if (!h->dproc) return h->default_v;
      if (sp_hash_default_is_proc(h->dproc_self)) return sp_penum_call2(h->dproc_self, recv, key);
      const char *nm = (key.tag == SP_TAG_SYM || key.tag == SP_TAG_INT) && sp_sym_name_fn
                         ? sp_sym_name_fn((sp_sym)key.v.i) : "";
      return h->dproc(h, nm ? nm : "", h->dproc_self);
    }
    case SP_BUILTIN_POLY_POLY_HASH: {   /* (a copy in another variant asks for its source's) */
      sp_PolyPolyHash *h = (sp_PolyPolyHash *)recv.v.p;
      if (!h->dproc) return h->default_v;
      return h->dproc(h, key, h->dproc_self);
    }
    case SP_BUILTIN_STR_STR_HASH: return SP_SEBOX(((sp_StrStrHash *)recv.v.p)->default_v);
    case SP_BUILTIN_INT_STR_HASH: return SP_SEBOX(((sp_IntStrHash *)recv.v.p)->default_v);
    case SP_BUILTIN_STR_INT_HASH: { sp_StrIntHash *h = (sp_StrIntHash *)recv.v.p; return h->default_nil ? sp_box_nil() : sp_box_int(h->default_v); }
    case SP_BUILTIN_INT_INT_HASH: { sp_IntIntHash *h = (sp_IntIntHash *)recv.v.p; return h->default_nil ? sp_box_nil() : sp_box_int(h->default_v); }
    default: return sp_box_nil();
  }
}

static sp_StrArray *sp_poly_str_arr_new_cap(sp_int n);

sp_RbVal sp_poly_insert_n_any(sp_RbVal v, sp_RbVal i, sp_PolyArray *xs) {
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT(xs);
  sp_poly_ary_index_recv_chk(v, "insert", xs->len + 1);
  return sp_poly_insert_n(v, sp_poly_arg_int_chk(i), xs);
}

sp_RbVal sp_poly_insert_n(sp_RbVal v, sp_int i, sp_PolyArray *xs) {
  sp_int n = xs->len;
  if (sp_rbval_is_string(v)) {
    if (n != 1)
      sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %lld, expected 2)", (long long)(n + 1)));
    return sp_poly_insert(v, i, xs->data[0]);
  }
  if (!(v.tag == SP_TAG_OBJ && v.v.p && sp_poly_is_array_kind(v.cls_id)))
    sp_raise_nomethod(sp_nomethod_msg("insert", v));
  /* a frozen Array raises first, whatever the count, as CRuby's
     rb_ary_modify_check does ahead of the values */
  if (sp_poly_frozen(v)) sp_raise_frozen_array_v(v);
  if (n == 0) return v;
  if (n == 1) return sp_poly_insert(v, i, xs->data[0]);
  if (i < 0) {
    sp_int len = sp_poly_length(v);
    if (i + len + 1 < 0)
      sp_raise_cls("IndexError", sp_sprintf("index %lld too small for array; minimum: %lld",
                                            (long long)i, (long long)(-(len + 1))));
    i += len + 1;
  }
  SP_GC_ROOT_RBVAL(v);
  /* the receiver's own list (`a.unshift(*a)`): its values are taken before
     the first goes in */
  if (v.v.p == (void *)xs) xs = sp_PolyArray_dup(xs);
  SP_GC_ROOT(xs);
  switch (v.cls_id) {
    case SP_BUILTIN_POLY_ARRAY: {
      sp_PolyArray *a = (sp_PolyArray *)v.v.p;
      sp_int alen = a->len;
      sp_gc_wb((void *)a);
      if (i == 0 && (sp_int)a->head >= n) {
        a->data -= n; a->cap += n; a->head -= (int32_t)n; a->len += n;
        memcpy(a->data, xs->data, (size_t)n * sizeof(sp_RbVal));
        return v;
      }
      if (i >= alen) {
        if (i > SP_ARY_MAX_SIZE - n) sp_ary_size_too_big();
        sp_int newlen = i + n;
        sp_PolyArray_ensure_cap(a, newlen);
        sp_RbVal nilv = sp_box_nil();
        for (sp_int k = alen; k < i; k++) a->data[k] = nilv;
        memcpy(a->data + i, xs->data, (size_t)n * sizeof(sp_RbVal));
        a->len = newlen;
      } else {
        if (n > SP_ARY_MAX_SIZE - alen) sp_ary_size_too_big();
        sp_int newlen = alen + n;
        sp_PolyArray_ensure_cap(a, newlen);
        memmove(a->data + i + n, a->data + i, (size_t)(alen - i) * sizeof(sp_RbVal));
        memcpy(a->data + i, xs->data, (size_t)n * sizeof(sp_RbVal));
        a->len = newlen;
      }
      return v;
    }
    case SP_BUILTIN_INT_ARRAY: {
      sp_IntArray *tmp = sp_IntArray_new_cap(n); SP_GC_ROOT(tmp);
      for (sp_int k = 0; k < n; k++) sp_IntArray_push_o(tmp, sp_poly_elem_i(xs->data[k]));
      sp_IntArray_splice_o((sp_IntArray *)v.v.p, i, 0, tmp);
      return v;
    }
    case SP_BUILTIN_FLT_ARRAY: {
      sp_FloatArray *tmp = sp_FloatArray_new_cap(n); SP_GC_ROOT(tmp);
      for (sp_int k = 0; k < n; k++) sp_FloatArray_push_o(tmp, sp_poly_elem_f(xs->data[k]));
      sp_FloatArray_splice_o((sp_FloatArray *)v.v.p, i, 0, tmp);
      return v;
    }
    case SP_BUILTIN_STR_ARRAY: {
      sp_StrArray *tmp = sp_poly_str_arr_new_cap(n); SP_GC_ROOT(tmp);
      for (sp_int k = 0; k < n; k++) sp_StrArray_push_e(tmp, sp_poly_elem_e(xs->data[k]));
      sp_StrArray_splice((sp_StrArray *)v.v.p, i, 0, tmp->data, tmp->len);
      return v;
    }
    case SP_BUILTIN_PTR_ARRAY: {
      sp_PolyArray *p = sp_PtrArray_to_poly((sp_PtrArray *)v.v.p); SP_GC_ROOT(p);
      (void)sp_poly_insert_n(sp_box_poly_array(p), i, xs);
      sp_poly_arr_writeback(v, p);
      return v;
    }
    default:
      for (sp_int k = 0; k < n; k++) v = sp_poly_insert(v, i + k, xs->data[k]);
      return v;
  }
}

sp_PolyArray *sp_poly_zip_n(sp_RbVal a, sp_PolyArray *ops) {
  SP_GC_ROOT_RBVAL(a);
  SP_GC_ROOT(ops);
  /* Convert each operand once: sp_zip_arg raises CRuby's TypeError for one
     that answers no :each, and every row reads the conversion again. */
  sp_PolyArray *cols = ops->len > 0 ? sp_PolyArray_new_cap(ops->len) : sp_PolyArray_new();
  SP_GC_ROOT(cols);
  for (sp_int j = 0; j < ops->len; j++)
    sp_PolyArray_push(cols, sp_box_poly_array(sp_zip_arg(ops->data[j])));
  sp_int n = sp_poly_arr_len(a);
  sp_PolyArray *r = n > 0 ? sp_PolyArray_new_cap(n) : sp_PolyArray_new();
  SP_GC_ROOT(r);
  n = sp_poly_arr_len(a);
  while (SP_UNLIKELY(r->cap < n)) sp_PolyArray_grow_to(r, n);
  sp_PolyArray *row = NULL;
  SP_GC_ROOT(row);
  for (sp_int i = 0; i < n; i++) {
    sp_int ncols = cols->len;
    row = (ncols + 1 > SP_POLYARR_INLINE) ? sp_PolyArray_new_cap(ncols + 1) : sp_PolyArray_new();
    sp_RbVal first = sp_poly_each_elem(a, i);
    sp_gc_wb((void *)row);
    ncols = cols->len;
    while (SP_UNLIKELY(row->cap < ncols + 1)) sp_PolyArray_grow_to(row, ncols + 1);
    row->data[0] = first;
    for (sp_int j = 0; j < ncols; j++) {
      sp_PolyArray *cj = (sp_PolyArray *)cols->data[j].v.p;
      row->data[j + 1] = (cj && i < cj->len) ? cj->data[i] : sp_box_nil();
    }
    row->len = ncols + 1;
    sp_gc_wb((void *)r);
    r->data[i] = sp_box_poly_array(row);
    r->len = i + 1;
  }
  return r;
}

void sp_poly_warn_line(sp_RbVal v, sp_File *f) {
  SP_GC_ROOT(f);
  if (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id)) {
    /* rooted while its elements render, as sp_poly_warn_text roots it */
    SP_GC_ROOT_RBVAL(v);
    sp_int n = sp_poly_arr_len(v);
    for (sp_int i = 0; i < n; i++) sp_poly_warn_line(sp_poly_each_elem(v, i), f);
    return;
  }
  const char *s = sp_poly_to_s(v);
  if (!s) s = sp_str_empty;
  size_t n = sp_rbval_is_string(v) ? sp_str_byte_len(s) : strlen(s);
  /* the text and its newline in one write, as IO#write writes it (f NULL:
     the standard stderr), which waits while a pipe is full */
  if (!f) f = sp_io_stderr();
  SP_GC_ROOT_STR(s);
  if (n && s[n - 1] == '\n') { sp_File_write_bytes(f, s, n); return; }
  /* (a zero in front of the stack buffer: the write roots it as a String,
     whose mark reads that byte) */
  char small[257], *line = n < sizeof small - 1 ? small + 1 : (char *)sp_str_alloc(n + 1);
  small[0] = 0;
  memcpy(line, s, n);
  line[n] = '\n';
  sp_File_write_bytes(f, line, n + 1);
}

/* warn(uplevel: n)'s frames (mark_warn_uplevel, src/analyze.c), on the
   container-walk path: it is per fiber and thread, and each longjmp gives
   it back the depth its landing recorded, so a frame a raise leaves is
   dropped there. A call pushes its site (UPL_CALL, b its method's name id)
   just ahead of the call and drops it after the call (sp_upl_drop), so a
   builtin of the name leaves nothing; the method takes it at entry when it
   is on top and has its id, and is an UPL_FRAME with that site (a: NULL
   for a frame entered another way) until it returns. Arguments evaluated
   in between push and take their own sites above it. */
int sp_upl_call(const sp_upl_site *s, int id) {
  return sp_poly_recur_push(SP_POLY_RECUR_UPL_CALL, s, (const void *)(intptr_t)id);
}

void sp_upl_drop(int *mark) {
  if (sp_poly_recur_top > *mark) sp_poly_recur_pop(*mark);
}

int sp_upl_enter(int id) {
  int top = sp_poly_recur_top;
  if (top > 0 && sp_poly_recur_stack[top - 1].kind == SP_POLY_RECUR_UPL_CALL &&
      sp_poly_recur_stack[top - 1].b == (const void *)(intptr_t)id) {
    sp_poly_recur_stack[top - 1].kind = SP_POLY_RECUR_UPL_FRAME;
    sp_poly_recur_stack[top - 1].b = NULL;
    return top - 1;
  }
  return sp_poly_recur_push(SP_POLY_RECUR_UPL_FRAME, NULL, NULL);
}

void sp_upl_leave(int *mark) {
  if (sp_poly_recur_top > *mark) sp_poly_recur_pop(*mark);
}

static int sp_upl_frame_below(int i) {
  while (--i >= 0 && sp_poly_recur_stack[i].kind != SP_POLY_RECUR_UPL_FRAME) {}
  return i;
}

/* The prefix of warn(uplevel: up) where `up` counts from the innermost
   recorded frame's call: each site's frames, then, past them, the frame of
   the def the call is in (tail 1), the end of the program (tail 2), or a
   frame nothing recorded */
const char *sp_upl_prefix(sp_int up) {
  int i = sp_upl_frame_below(sp_poly_recur_top);
  for (;;) {
    const sp_upl_site *s = i >= 0 ? (const sp_upl_site *)sp_poly_recur_stack[i].a : NULL;
    if (!s) break;
    if (up <= s->n) return s->locs[up - 1];
    up -= s->n;
    if (s->tail == 2) return "warning: ";
    if (s->tail != 1) break;
    i = sp_upl_frame_below(i);
  }
  sp_raise_cls("NotImplementedError", "warn(uplevel:) of a frame entered through a Method object or another call that records nothing");
}

void sp_upl_warn_write(const char *t, sp_File *f) {
  sp_File_write_bytes(f ? f : sp_io_stderr(), t, sp_str_byte_len(t));
}
/* warn's prefix and messages, as one text; NULL for no messages, which
   writes nothing (an empty Array message writes the prefix alone) */
const char *sp_upl_warn_text(const char *prefix, sp_RbVal msgs) {
  if (sp_poly_arr_len(msgs) == 0) return NULL;
  const char *t = sp_poly_warn_text(msgs);
  if (!t) t = sp_str_empty;
  SP_GC_ROOT_STR(t);
  return sp_str_concat(prefix, t);
}

sp_int sp_array_fill_range(sp_Range r0, sp_int *n) {
  sp_Range r = sp_range_ix(r0);
  sp_int len = *n, s = r.nobeg ? 0 : r.first, e;
  if (s < 0) {
    if (s < -len) sp_raise_cls("RangeError", sp_sprintf("%s out of range", sp_range_str(r0)));
    s += len;
  }
  if (r.noend) e = len;
  else {
    e = r.last;
    if (e < 0) e += len;
    if (!r.excl) {
      if (e == INTPTR_MAX) sp_raise_cls("ArgumentError", "argument too big");
      e = e + 1;
    }
  }
  if (e < s) e = s;
  sp_int max = INTPTR_MAX / (sp_int)sizeof(void *);
  if (s >= max || e - s > max - s) sp_raise_cls("ArgumentError", "argument too big");
  *n = e;
  return s;
}

sp_RbVal sp_poly_dig_n(sp_RbVal recv, sp_int n, const sp_RbVal *keys) {
  /* the receiver and the keys are read after each step, which can allocate
     (a user #dig, a Hash's default block), as in sp_poly_values_at_n */
  SP_GC_ROOT_RBVAL(recv);
  SP_GC_SAVE();
  for (sp_int i = 0; i < n; i++) _sp_gc_root_push((void **)((uintptr_t)&keys[i] | (uintptr_t)1));
  /* only a nil reached PART WAY through the walk ends it quietly; a nil
     RECEIVER has no dig (#4485) */
  /* nor has any other receiver that cannot be dug: the call's NoMethodError,
     with the keys as its args (the TypeError below is a step's) */
  { sp_RbVal r; if (n > 0 && sp_poly_user_dig(recv, n, keys, &r)) return r; }
  if (!sp_poly_dig_recv_ok(recv)) sp_raise_nomethod(sp_nomethod_msg_args("dig", recv, n, (sp_RbVal *)keys));
  if (n == 0) sp_raise_arity(0, 1, -1, NULL);
  sp_poly_coll_chk(recv, "dig");
  return sp_poly_dig_from(sp_poly_dig_index(recv, keys[0]), n - 1, keys + 1);
}

sp_RbVal sp_poly_dig_from(sp_RbVal cur, sp_int n, const sp_RbVal *keys) {
  SP_GC_ROOT_RBVAL(cur);
  SP_GC_SAVE();
  for (sp_int i = 0; i < n; i++) _sp_gc_root_push((void **)((uintptr_t)&keys[i] | (uintptr_t)1));
  for (sp_int i = 0; i < n; i++) {
    if (cur.tag == SP_TAG_NIL) return cur;
    { sp_RbVal r; if (sp_poly_user_dig_step(cur, n - i, keys + i, &r)) return r; }
    /* a step onto something that cannot be dug is a TypeError naming the
       class, not a quiet nil: only nil short-circuits (#3567); a program
       object digs only as a Struct or through its own #dig */
    if (!sp_poly_dig_recv_ok(cur))
      sp_raise_cls("TypeError", sp_sprintf("%s does not have #dig method",
                                           sp_poly_class_name(cur)));
    cur = sp_poly_dig_index(cur, keys[i]);
  }
  return cur;
}

sp_RbVal sp_poly_fetch(sp_RbVal recv, sp_RbVal key, int has_dflt, sp_RbVal dflt) {
  /* (a Thread's fetch reads its fiber-local by the key, as Thread#[] does) */
  if (recv.tag == SP_TAG_OBJ && (sp_poly_is_hash_kind(recv.cls_id) || recv.cls_id == SP_BUILTIN_THREAD)) {
    if (sp_poly_has_key(recv, key)) return sp_poly_index_poly(recv, key);
    if (has_dflt) return dflt;
    sp_raise_key_not_found(key);
  }
  if (recv.tag == SP_TAG_OBJ && sp_poly_is_array_kind(recv.cls_id)) {
    /* any index that converts to an Integer, and no other; the element is
       read by the converted index */
    sp_int n = sp_poly_length(recv), i0 = sp_poly_ary_offset(key, n), i = i0;
    /* an object's to_int is the program's code, and may have changed the
       receiver's length */
    if (SP_UNLIKELY(key.tag == SP_TAG_OBJ)) n = sp_poly_length(recv);
    if (i < 0) i += n;
    if (i >= 0 && i < n) return sp_poly_arr_get(recv, i);
    if (has_dflt) return dflt;
    sp_raise_cls("IndexError",
                 sp_sprintf("index %lld outside of array bounds: %lld...%lld",
                            (long long)i0, (long long)-n, (long long)n));
  }
  sp_raise_nomethod(sp_nomethod_msg("fetch", recv));
  return sp_box_nil();
}

sp_RbVal sp_str_aset_box_key(sp_String *h, sp_RbVal key, sp_RbVal val) {
  const char *cur = sp_String_cstr(h);
  sp_int a, n = 1;
  const char *k = sp_strface_b_box(key);
  if (k) {
    sp_oint at = sp_str_index_opt(cur, k);
    if (at.nil) sp_raise_cls("IndexError", "string not matched");
    a = at.v; n = (sp_int)sp_str_length(k);
  }
  else if (key.tag == SP_TAG_OBJ && key.v.p && key.cls_id == SP_BUILTIN_REGEX) {
    sp_int e;
    sp_re_nth_span((mrb_regexp_pattern *)key.v.p, cur, 0, &a, &e);
    const char *rep = sp_str_aset_rep(val);
    sp_String_splice_match(h, a, e - a, rep);
    return val;
  }
  else if (key.tag == SP_TAG_OBJ && key.v.p && key.cls_id == SP_BUILTIN_RANGE) {
    sp_str_aset_range_span(*(sp_Range *)key.v.p, (sp_int)sp_str_length(cur), &a, &n);
  }
  else {
    a = sp_poly_arg_int_chk(key);
  }
  int single_byte = 0;
  const char *rep = sp_str_aset_rep_at(h, val, &single_byte);
  sp_String_splice_chars(h, a, n, rep, single_byte, 0);
  return val;
}

/* s[key, n] = val with a key whose class is known only at run time: a
   Regexp replaces its group n of the first match (sp_re_nth_span checks
   the match and the group before val converts), anything else is
   s[start, len] = val, its two operands converted and a negative length
   refused before val is, as CRuby's rb_str_aset_m picks the form */
sp_RbVal sp_str_aset_box_key3(sp_String *h, sp_RbVal key, sp_RbVal n, sp_RbVal val) {
  if (key.tag == SP_TAG_OBJ && key.v.p && key.cls_id == SP_BUILTIN_REGEX) {
    sp_int g = sp_poly_arg_int_chk(n), a, e;
    sp_re_nth_span((mrb_regexp_pattern *)key.v.p, sp_String_cstr(h), g, &a, &e);
    const char *rep = sp_str_aset_rep(val);
    sp_String_splice_match(h, a, e - a, rep);
    return val;
  }
  sp_int a = sp_poly_arg_int_chk(key), l = sp_poly_arg_int_chk(n);
  if (l < 0) sp_raise_cls("IndexError", sp_sprintf("negative length %lld", (long long)l));
  int single_byte = 0;
  const char *rep = sp_str_aset_rep_at(h, val, &single_byte);
  sp_String_splice_chars(h, a, l, rep, single_byte, 0);
  return val;
}

sp_RbVal sp_poly_str_setop_n(sp_RbVal v, sp_int op, sp_int n, sp_RbVal *args) {
  const char *nm = op == 0 ? "count" : op == 1 ? "delete" : "squeeze";
  if (sp_rbval_is_string(v)) {
    /* the operands arrive in the call site's rooted temps; only the
       receiver needs a root of its own across the helper's allocations */
    SP_GC_ROOT_RBVAL(v);
    sp_RbVal sv = v;
    const char *s = sp_rbval_string_bytes(sv) ? sp_rbval_string_bytes(sv) : sp_str_empty;
    const char **sets = (const char **)malloc(sizeof(char *) * (size_t)(n > 0 ? n : 1));
    for (sp_int i = 0; i < n; i++) {
      sp_RbVal a = args[i];
      if (!sp_rbval_is_string(a)) {
        free(sets);
        sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into String",
                                             sp_poly_class_name(args[i])));
      }
      sets[i] = sp_rbval_string_bytes(a) ? sp_rbval_string_bytes(a) : sp_str_empty;
    }
    sp_RbVal r;
    if (op == 0) r = sp_box_int(sp_str_count_n(s, sets, n));
    else if (op == 1) r = sp_box_str_new(sp_str_delete_n(s, sets, n));
    else r = sp_box_str_new(sp_str_squeeze_n(s, sets, n));
    free(sets);
    return r;
  }
  sp_raise_nomethod(sp_nomethod_msg_args(nm, v, n, args));
  return sp_box_nil();
}

/* Time.at's seconds as a boxed value: an Integer and a Rational exactly (a
   Float would drop the low bits past 2**53 and a Rational's nanoseconds),
   a Float as one, a Time as itself; anything else is CRuby's TypeError. */
sp_Time sp_timev_at_sec(sp_RbVal sec) {
  if (sec.tag == SP_TAG_OBJ && sec.cls_id == SP_BUILTIN_TIME && sec.v.p) return *(sp_Time *)sec.v.p;
  if (sec.tag == SP_TAG_INT) return sp_timev_at_int(sec.v.i);
  /* a Bignum past the word is the RangeError the typed Bignum form raises */
  if (sec.tag == SP_TAG_BIGINT) return sp_timev_at_int(sp_poly_arg_int_chk(sec));
  if (sec.tag == SP_TAG_FLT) return sp_timev_at_float(sec.v.f);
  if (sp_poly_is_rational(sec)) { sp_Rational r = sp_poly_as_rational(sec); return sp_timev_at_div(r.num, r.den); }
  if (sp_poly_is_brat(sec) && sec.v.p) return sp_timev_at_float(sp_brat_to_f((sp_BigRational *)sec.v.p));
  sp_raise_cls("TypeError", sp_sprintf("can't convert %s into an exact number", sp_poly_class_name(sec)));
  sp_Time t = {0};
  return t;
}

sp_Time sp_timev_at_args(sp_RbVal args) {
  sp_int n = 0;
  if (args.tag == SP_TAG_OBJ && sp_poly_is_array_kind(args.cls_id)) n = sp_poly_length(args);
  else if (args.tag != SP_TAG_NIL) n = 1;
  if (n < 1 || n > 3)
    sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %lld, expected 1..3)", (long long)n));
  sp_RbVal sec = args.tag == SP_TAG_OBJ && sp_poly_is_array_kind(args.cls_id) ? sp_poly_arr_get(args, 0) : args;
  sp_Time t = sp_timev_at_sec(sec);
  if (n == 1) return t;
  long mult = 1000;
  if (n == 3) {
    sp_RbVal u = sp_poly_arr_get(args, 2);
    const char *un = u.tag == SP_TAG_SYM ? sp_sym_to_s((sp_sym)u.v.i) : NULL;
    if (un && !strcmp(un, "millisecond")) mult = 1000000;
    else if (un && (!strcmp(un, "usec") || !strcmp(un, "microsecond"))) mult = 1000;
    else if (un && (!strcmp(un, "nsec") || !strcmp(un, "nanosecond"))) mult = 1;
    else sp_raise_cls("ArgumentError", sp_sprintf("unexpected unit: %s", un ? un : sp_poly_class_name(u)));
  }
  sp_RbVal sub = sp_poly_arr_get(args, 1);
  if (sub.tag != SP_TAG_INT && sub.tag != SP_TAG_FLT && !sp_poly_is_rational(sub))
    sp_raise_cls("TypeError", sp_sprintf("can't convert %s into an exact number", sp_poly_class_name(sub)));
  if (sub.tag == SP_TAG_INT) return sp_timev_add_nsec(t, (int64_t)sub.v.i * mult);
  return sp_timev_add_nsec(t, (int64_t)(sp_poly_to_f_with_rational(sub) * (double)mult));
}

sp_RbVal sp_poly_to_c_m(sp_RbVal v) {
  /* fl carries the per-component int/float flag inspect renders from, so it has
     to be set, not left as whatever the stack held. The typed path is the
     oracle here: `n.to_c` emits `sp_complex_new(n, 0, <1 for a Float, 0 for an
     Integer>)`, and a nil receiver answers the all-integer (0+0i). */
  if (v.tag == SP_TAG_NIL) { return sp_box_complex(sp_complex_new(0, 0, 0)); }
  if (v.tag == SP_TAG_INT || v.tag == SP_TAG_FLT) {
    return sp_box_complex(sp_complex_new(sp_poly_to_f(v), 0, v.tag == SP_TAG_FLT ? SP_CPLX_RE_F : 0));
  }
  if (sp_rbval_is_string(v)) {
    const char *bytes = sp_rbval_string_bytes(v);
    return sp_box_complex(sp_str_to_c(bytes ? bytes : sp_str_empty));
  }
  if (v.tag == SP_TAG_BIGINT && v.v.p) {
    return sp_box_complex(sp_complex_new(sp_poly_to_f(v), 0, 0));
  }
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RATIONAL && v.v.p) {
    return sp_box_complex(sp_complex_new(sp_rational_to_f(*(sp_Rational *)v.v.p), 0, SP_CPLX_RE_F));
  }
  if (sp_poly_is_brat(v) && v.v.p) {
    return sp_box_complex(sp_complex_new(sp_brat_to_f((sp_BigRational *)v.v.p), 0, SP_CPLX_RE_F));
  }
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX) return v;
  return sp_raise_nomethod(sp_nomethod_msg("to_c", v));  /* "for true", "for an instance of Array", as CRuby words it */
}

sp_RbVal sp_poly_arr_take_m(sp_RbVal v, sp_int n, int promote) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OBJ_RANGE && v.v.p) return sp_box_poly_array(sp_orange_first_n((sp_ObjRange *)v.v.p, n));
  int range = v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_STR_RANGE ||
                                      v.cls_id == SP_BUILTIN_FLOAT_RANGE || v.cls_id == SP_BUILTIN_TIME_RANGE);
  if (n < 0) {
    int en = v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_ENUMERATOR || sp_poly_is_hash_kind(v.cls_id));
    sp_raise_cls("ArgumentError", range ? "negative array size (or size too big)" :
                                  en ? "attempt to take negative size" : "negative array size");
  }
  /* a Range's first(n) makes its Array of n before it walks (range_first,
     rb_ary_new_capa), a Time Range's too */
  if (range) sp_range_first_n_capa(n);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FLOAT_RANGE && v.v.p) sp_frange_iter_raise(*(sp_FloatRange *)v.v.p, 0);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME_RANGE && v.v.p)
    sp_raise_cls("TypeError", ((sp_TimeRange *)v.v.p)->first ? "can't iterate from Time" : "can't iterate from NilClass");
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RANGE && v.v.p && ((sp_Range *)v.v.p)->nobeg)
    sp_raise_cls("TypeError", "can't iterate from NilClass");
  /* Range#first(n) on a boxed Integer Range: the leading members, built
     directly so an endless range is fine. sp_poly_length has no Range arm
     (a Range has no #length), and the call answered [] (#4837). */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RANGE && v.v.p) {
    /* as the typed first(n): counted at either end of the word, and an
       endless range walked past it raises RangeError, or under promote
       answers the Bignums (where the walk to last + 1 wrapped) */
    sp_Range r = *(sp_Range *)v.v.p;
    if (promote) return sp_box_poly_array(sp_range_first_n_v(r, n));
    return sp_box_poly_array(sp_IntArray_to_poly(sp_range_first_n(r, n)));
  }
  /* an endless String Range's first(n) walks n members by succ, where the
     span below converted it to an Array and raised (a beginless one reaches
     here only from take: first raised in sp_poly_enum_chk) */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STR_RANGE && v.v.p &&
      !sp_srange_value(v.v.p).last && !sp_srange_value(v.v.p).sym)
    return sp_box_str_array(sp_srange_first_n(v, n, 1));
  /* an Enumerator runs only as far as n: an endless one never ends */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p)
    return sp_box_poly_array(sp_enum_take_boxed(v, n));
  v = sp_poly_span_subject(v);
  sp_int alen = sp_poly_length(v);
  return sp_poly_arr_span(v, 0, n > alen ? alen : n);
}

sp_RbVal sp_poly_min(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME_RANGE && v.v.p) return sp_trange_min_v((sp_TimeRange *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OBJ_RANGE && v.v.p) return sp_orange_min((sp_ObjRange *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FLOAT_RANGE && v.v.p) return sp_box_ofloat(sp_frange_min_v((*(sp_FloatRange *)v.v.p)));
  /* An Integer or Float array can hold nil: the check raises CRuby's
     ArgumentError once one meets a number, and an all-nil array answers nil,
     as the typed min and max do. */
  /* A receiver that is not a container (nil, an Integer, a String) has no
     #min in CRuby; answering nil hid the call entirely (#4192 follow-up). */
  if (v.tag != SP_TAG_OBJ) return sp_raise_nomethod(sp_nomethod_msg("min", v));
  /* Enumerable#min on a boxed hash: the least [k, v] pair by pair comparison. */
  if (sp_poly_is_hash_kind(v.cls_id)) return sp_PolyArray_min(sp_poly_to_a_arr(v));
  switch (v.cls_id) {
    case SP_BUILTIN_INT_ARRAY:  return sp_box_oint(sp_IntArray_min_o(sp_IntArray_nil_cmp_ck((sp_IntArray *)v.v.p)));
    case SP_BUILTIN_FLT_ARRAY:  return sp_box_ofloat(sp_FloatArray_min_o(sp_FloatArray_nil_cmp_ck((sp_FloatArray *)v.v.p)));
    /* a String array reached here through the default and answered nil (#3464) */
    case SP_BUILTIN_STR_ARRAY:  { sp_strelem m = sp_StrArray_min_e((sp_StrArray *)v.v.p); return m ? SP_SEBOX(m) : sp_box_nil(); }
    case SP_BUILTIN_SYM_ARRAY: case SP_BUILTIN_PTR_ARRAY: return sp_PolyArray_min(sp_poly_to_poly_array(v));
    case SP_BUILTIN_POLY_ARRAY: return sp_PolyArray_min((sp_PolyArray *)v.v.p);
    /* Time#min is the MINUTE, not an enumerable minimum. A boxed Time has no
       user elements, so it fell to the default and answered nil -- silently,
       and only for `min`: every sibling accessor (hour, sec, ...) reaches its
       own arm in emit_poly_builtin_method, which `min` never gets to because
       the enumerable fast path claims the name first (#4192). */
    case SP_BUILTIN_TIME:       return sp_box_int(sp_timev_min(*(sp_Time *)v.v.p));
    /* a boxed Range answers off its endpoints as the typed one does: empty is
       nil, an open side raises, and nothing is materialized */
    case SP_BUILTIN_RANGE: return sp_box_oint(sp_range_min_v(*(sp_Range *)v.v.p));
    case SP_BUILTIN_STR_RANGE: { if (!v.v.p) return sp_box_nil(); sp_StrRange r = sp_srange_value(v.v.p); return sp_srange_box_end(r, sp_srange_min_v(r)); }
    /* an Enumerator walks its items, as sort and sum on one already do */
    case SP_BUILTIN_ENUMERATOR: if (v.v.p) return sp_PolyArray_min(sp_enum_to_a_boxed(v));
      /* fallthrough */
    default: { sp_PolyArray *ue = sp_poly_user_elems(v);
               /* User Enumerable extrema name new element, then accumulator. */
               return ue ? sp_PolyArray_minmax_lit(ue, 0) : sp_raise_nomethod(sp_nomethod_msg("min", v)); }
  }
}

sp_RbVal sp_poly_max(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME_RANGE && v.v.p) return sp_trange_max_v((sp_TimeRange *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OBJ_RANGE && v.v.p) return sp_orange_max((sp_ObjRange *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FLOAT_RANGE && v.v.p) return sp_frange_poly_max((*(sp_FloatRange *)v.v.p));
  if (v.tag != SP_TAG_OBJ) return sp_raise_nomethod(sp_nomethod_msg("max", v));
  if (v.cls_id == SP_BUILTIN_QUEUE && v.v.p) return sp_box_int(sp_queue_max_reader((sp_queue *)v.v.p));   /* SizedQueue#max; NoMethodError for a Queue */
  if (sp_poly_is_hash_kind(v.cls_id)) return sp_PolyArray_max(sp_poly_to_a_arr(v));
  switch (v.cls_id) {
    case SP_BUILTIN_INT_ARRAY:  return sp_box_oint(sp_IntArray_max_o(sp_IntArray_nil_cmp_ck((sp_IntArray *)v.v.p)));
    case SP_BUILTIN_FLT_ARRAY:  return sp_box_ofloat(sp_FloatArray_max_o(sp_FloatArray_nil_cmp_ck((sp_FloatArray *)v.v.p)));
    case SP_BUILTIN_STR_ARRAY:  { sp_strelem m = sp_StrArray_max_e((sp_StrArray *)v.v.p); return m ? SP_SEBOX(m) : sp_box_nil(); }
    case SP_BUILTIN_SYM_ARRAY: case SP_BUILTIN_PTR_ARRAY: return sp_PolyArray_max(sp_poly_to_poly_array(v));
    case SP_BUILTIN_POLY_ARRAY: return sp_PolyArray_max((sp_PolyArray *)v.v.p);
    case SP_BUILTIN_RANGE: return sp_range_max_box(*(sp_Range *)v.v.p);
    case SP_BUILTIN_STR_RANGE: { if (!v.v.p) return sp_box_nil(); sp_StrRange r = sp_srange_value(v.v.p); return sp_srange_box_end(r, sp_srange_max_v(r)); }
    /* an Enumerator walks its items, as sort and sum on one already do */
    case SP_BUILTIN_ENUMERATOR: if (v.v.p) return sp_PolyArray_max(sp_enum_to_a_boxed(v));
      /* fallthrough */
    default: { sp_PolyArray *ue = sp_poly_user_elems(v);
               /* User Enumerable extrema name new element, then accumulator. */
               return ue ? sp_PolyArray_minmax_lit(ue, 1) : sp_raise_nomethod(sp_nomethod_msg("max", v)); }
  }
}

sp_RbVal sp_json_symbolize(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ) return v;
  if (v.cls_id == SP_BUILTIN_STR_POLY_HASH) {
    sp_StrPolyHash *h = (sp_StrPolyHash *)v.v.p;
    SP_GC_ROOT(h);
    sp_SymPolyHash *r = sp_SymPolyHash_new();
    SP_GC_ROOT(r);
    if (h) for (sp_int i = 0; i < h->len; i++) {
      const char *k = h->order[i];
      sp_RbVal sv = sp_json_symbolize(sp_StrPolyHash_get(h, k));
      SP_GC_ROOT_RBVAL(sv);
      sp_SymPolyHash_set(r, sp_json_sym_intern_fn(k), sv);
    }
    return sp_box_obj(r, SP_BUILTIN_SYM_POLY_HASH);
  }
  if (v.cls_id == SP_BUILTIN_POLY_ARRAY) {
    sp_PolyArray *a = (sp_PolyArray *)v.v.p;
    SP_GC_ROOT(a);
    /* in place: the recursion answers a freshly built hash for every object
       element, so an already-old array takes a young reference here. The
       barrier goes with each store, after the recursion that allocates: one
       run before the loop was cleared by the first element's collection, and
       the next minor collection freed the hashes stored after it. */
    if (a)
      for (sp_int i = 0; i < a->len; i++) { sp_RbVal nv = sp_json_symbolize(a->data[i]); sp_gc_wb((void *)a); a->data[i] = nv; }
    return v;
  }
  return v;
}

sp_PolyArray *sp_proc_parameters_of(sp_Proc *p, int mode, sp_sym req_id, sp_sym opt_id) {
  if (!p || p->cap_scan != sp_method_proc_scan) return sp_proc_parameters_ids(p, mode, req_id, opt_id);
  SP_GC_ROOT(p);
  sp_BoundMethod *m = (sp_BoundMethod *)p->cap;
  if (m && m->proc_params == SP_BM_PROC_PARAMS_PLAIN) return sp_proc_parameters_ids(p, mode, req_id, opt_id);
  sp_sym rq = sp_sym_intern_n("req", 3), op = sp_sym_intern_n("opt", 3);
  if (m && m->proc_params == SP_BM_PROC_PARAMS_ARITY) {
    sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
    sp_int n = m->arity < 0 ? -m->arity - 1 : m->arity;
    for (sp_int i = 0; i < n + (m->arity < 0); i++) {
      sp_PolyArray *pair = sp_PolyArray_new(); SP_GC_ROOT(pair);
      sp_PolyArray_push(pair, sp_box_sym(i < n ? rq : sp_sym_intern_n("rest", 4)));
      sp_PolyArray_push(r, sp_box_poly_array(pair));
    }
    return r;
  }
  sp_PolyArray *r = sp_bm_parameters(m);
  for (sp_int i = 0; mode == 0 && i < r->len; i++) {
    sp_PolyArray *pair = (sp_PolyArray *)r->data[i].v.p;
    if ((sp_sym)pair->data[0].v.i == rq) pair->data[0] = sp_box_sym(op);
  }
  return r;
}

const char *sp_sysexit_super(sp_Exception *self, sp_int argc, const sp_RbVal *av) {
  SP_GC_ROOT(self);
  sp_int status = 0, lead = 0;
  if (argc > 0) {
    if (av[0].tag == SP_TAG_BOOL) { status = av[0].v.b ? 0 : 1; lead = 1; }
    else if (av[0].tag == SP_TAG_INT) { status = av[0].v.i; lead = 1; }
    else if (av[0].tag == SP_TAG_FLT) { status = (sp_int)sp_float_to_i_checked(av[0].v.f); lead = 1; }
  }
  if (argc - lead > 1)
    sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %lld, expected 0..1)",
                                             (long long)(argc - lead)));
  self->result = sp_box_int(status);
  /* as Exception#initialize: what it takes replaces the message before, and
     none clears it. An explicitly given message stays, even empty (#3713). */
  const char *m = NULL;
  if (argc > lead && av[lead].tag != SP_TAG_NIL) {
    m = sp_poly_to_s(av[lead]);
    SP_GC_ROOT(m);
    m = sp_exc_msg_given(m);
  }
  SP_GC_ROOT_STR(m);
  sp_exc_set_msg(self, m);
  /* a String is the message itself, as #message answers it */
  if (argc > lead && av[lead].tag == SP_TAG_OBJ && av[lead].cls_id == SP_BUILTIN_STRBUF && av[lead].v.p)
    sp_exc_attach_msg(self, av[lead].v.p);
  return self->msg;
}

sp_PolyArray *sp_poly_to_a_arr_as(sp_RbVal v, const char *m, int nil_ok) {
  if (v.tag == SP_TAG_NIL) {
    if (!nil_ok) sp_raise_nomethod(sp_nomethod_msg(m, v));
    return sp_PolyArray_new();
  }
  /* Array#to_a returns self (identity), so a poly array is returned as-is
     rather than copied; typed arrays and hashes must materialize a new
     PolyArray to reach the poly representation. */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_POLY_ARRAY)
    return (sp_PolyArray *)v.v.p;
  if (v.tag == SP_TAG_OBJ &&
      (sp_poly_is_array_kind(v.cls_id) || sp_poly_is_hash_kind(v.cls_id) ||
       v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_STR_RANGE || v.cls_id == SP_BUILTIN_OBJ_RANGE))
    return sp_enum_items_from(v);   /* Range#to_a -> its element array (#3162) */
  /* a Struct/Data read out of a container: Struct#to_a is its member values in
     order, which the symbol-keyed to_h (via the generated hook) preserves. */
  if (v.tag == SP_TAG_OBJ && sp_obj_to_h_fn) {
    sp_RbVal h = sp_obj_to_h_fn(v);
    if (h.tag == SP_TAG_OBJ && h.cls_id == SP_BUILTIN_SYM_POLY_HASH)
      return sp_SymPolyHash_values((sp_SymPolyHash *)h.v.p);
  }
  /* an Enumerator read out of a container drains like the typed receiver does */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p)
    return sp_enum_to_a_boxed(v);
  /* a user class that includes Enumerable: its elements, through the
     materializer the generated to_a dispatch calls (#3761) */
  { sp_PolyArray *ue = sp_poly_user_elems(v);
    if (ue) return ue; }
  sp_raise_nomethod(sp_nomethod_msg(m, v));
  return NULL;
}

/* The walker of the boxed endless String Range `box` (sp_poly_iter_walk):
   its members by succ, read as far as a block runs. */
sp_RbVal sp_srange_endless_walker(sp_RbVal box) {
  return sp_enum_walker_boxed(sp_box_obj(sp_srange_endless_enum(box, 1), SP_BUILTIN_ENUMERATOR));
}

sp_RbVal sp_poly_enum_chk(sp_RbVal v, const char *m) {
  /* a blockless each, each_entry or reverse_each passes the IO itself to
     its lazy Enumerator (sp_Enumerator_new_from) */
  SP_GC_ROOT_RBVAL(v);
  if (strcmp(m, "each") != 0 && strcmp(m, "each_entry") != 0 && strcmp(m, "reverse_each") != 0)
    v = sp_poly_io_as_lines(v);
  int ft = !strcmp(m, "first") || !strcmp(m, "take");
  /* range_first refuses a beginless Range before it reads the count */
  if (!strcmp(m, "first") && v.tag == SP_TAG_OBJ && v.v.p &&
      ((v.cls_id == SP_BUILTIN_RANGE && ((sp_Range *)v.v.p)->nobeg) ||
       (v.cls_id == SP_BUILTIN_FLOAT_RANGE && (((sp_FloatRange *)v.v.p)->omitted & SP_FRANGE_NO_BEGIN)) ||
       (v.cls_id == SP_BUILTIN_TIME_RANGE && !((sp_TimeRange *)v.v.p)->first) ||
       (v.cls_id == SP_BUILTIN_STR_RANGE && !sp_srange_value(v.v.p).first) ||
       (v.cls_id == SP_BUILTIN_OBJ_RANGE && ((sp_ObjRange *)v.v.p)->first.tag == SP_TAG_NIL)))
    sp_raise_cls("RangeError", "cannot get the first element of beginless range");
  /* a Range's first(n) / take(n) check the count before they iterate
     (sp_poly_arr_take raises can't iterate after it) */
  if (ft && v.tag == SP_TAG_OBJ && v.v.p &&
      (v.cls_id == SP_BUILTIN_FLOAT_RANGE || v.cls_id == SP_BUILTIN_TIME_RANGE ||
       (v.cls_id == SP_BUILTIN_RANGE && ((sp_Range *)v.v.p)->nobeg))) return v;
  /* an Integer Range's last(n) reads its members from the end
     (sp_range_last_n), a beginless one's too */
  if (!strcmp(m, "last") && v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RANGE && v.v.p) return v;
  sp_poly_iter_check(v, m);
  /* first(n) and take(n) run a user object's #each only n far, through the
     Enumerator over it, which the caller reads that far */
  if (ft) { sp_RbVal g = sp_poly_user_gen(v); if (g.tag == SP_TAG_OBJ) return g; }
  /* a user object's elements are read once, by walking its #each, and handed
     on as the Array they are, so that walk is not run again by the caller */
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0) return sp_box_poly_array(sp_poly_to_a_arr_as(v, m, 0));
  /* first(n) walks only n members (sp_poly_arr_take), so an endless one answers */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OBJ_RANGE && v.v.p && strcmp(m, "first") != 0 && strcmp(m, "take") != 0) return sp_box_poly_array(SP_ORANGE_WALK((sp_ObjRange *)v.v.p));
  return v;
}

int sp_range_ends(sp_RbVal v, sp_range_end_t *b, sp_range_end_t *e, int *excl) {
  memset(b, 0, sizeof *b); memset(e, 0, sizeof *e);
  if (v.tag != SP_TAG_OBJ || !v.v.p) return 0;
  if (v.cls_id == SP_BUILTIN_RANGE) {
    sp_Range r = *(sp_Range *)v.v.p;
    b->nil = r.nobeg; b->i = r.first;
    if (r.fe) { e->flt = 1; e->f = r.fend; }
    else { e->nil = r.noend; e->i = r.last; }
    *excl = sp_range_excl_end(r);
    return 1;
  }
  if (v.cls_id == SP_BUILTIN_FLOAT_RANGE) {
    sp_FloatRange r = *(sp_FloatRange *)v.v.p;
    b->flt = e->flt = 1; b->f = r.first; e->f = r.last;
    b->nil = (r.omitted & SP_FRANGE_NO_BEGIN) != 0;
    e->nil = (r.omitted & SP_FRANGE_NO_END) != 0;
    *excl = r.excl != 0;
    return 1;
  }
  return 0;
}

sp_bool sp_srange_overlap_v(sp_StrRange a, sp_RbVal o) {
  if (o.tag == SP_TAG_OBJ && (o.cls_id == SP_BUILTIN_TIME_RANGE || o.cls_id == SP_BUILTIN_OBJ_RANGE)) return FALSE;   /* its ends do not compare with Strings */
  sp_srange_end_t ab = { !a.first, sp_srange_first(a), 0, {0} };
  sp_srange_end_t ae = { !a.last, sp_srange_last(a), 0, {0} };
  sp_srange_end_t ob, oe; int ox = 0;
  memset(&ob, 0, sizeof ob); memset(&oe, 0, sizeof oe);
  if (o.tag == SP_TAG_OBJ && o.cls_id == SP_BUILTIN_STR_RANGE && o.v.p) {
    sp_StrRange r = sp_srange_value(o.v.p);
    ob.nil = !r.first; ob.s = sp_srange_first(r); oe.nil = !r.last; oe.s = sp_srange_last(r); ox = r.excl;
  }
  else {
    sp_range_end_t nb, ne;
    if (!sp_range_ends(o, &nb, &ne, &ox))
      sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Range)", sp_poly_class_name(o)));
    ob.nil = nb.nil; ob.num = 1; ob.n = nb; oe.nil = ne.nil; oe.num = 1; oe.n = ne;
  }
  if (sp_srange_empty_region(ab, oe, ox) || sp_srange_empty_region(ob, ae, a.excl)) return FALSE;
  if (!ab.nil && !ob.nil) {
    int c = sp_srange_end_cmp(ab, ob);
    if (c == 2) return FALSE;
    if (c == 0) return TRUE;
  }
  else if (ab.nil && !ae.nil && ob.nil) return sp_srange_end_cmp(ae, oe) != 2;
  return !sp_srange_empty_region(ab, ae, a.excl) && !sp_srange_empty_region(ob, oe, ox);
}

sp_bool sp_orange_overlap_v(sp_RbVal a, sp_RbVal o) {
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(o);
  /* reached when either side is a Range of objects, so the receiver may be no Range */
  if (!SP_IS_ANY_RANGE(a)) sp_raise_nomethod(sp_nomethod_msg("overlap?", a));
  if (!SP_IS_ANY_RANGE(o))
    sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Range)", sp_poly_class_name(o)));
  sp_RbVal ab = sp_poly_range_begin_v(a); SP_GC_ROOT_RBVAL(ab);
  sp_RbVal ae = sp_poly_range_end_v(a); SP_GC_ROOT_RBVAL(ae);
  sp_RbVal ob = sp_poly_range_begin_v(o); SP_GC_ROOT_RBVAL(ob);
  sp_RbVal oe = sp_poly_range_end_v(o); SP_GC_ROOT_RBVAL(oe);
  int ax = sp_poly_range_exclude_end_p(a), ox = sp_poly_range_exclude_end_p(o);
  if (sp_orange_empty_region(ab, oe, ox) || sp_orange_empty_region(ob, ae, ax)) return FALSE;
  if (ab.tag != SP_TAG_NIL && ob.tag != SP_TAG_NIL) {
    sp_bool ok = FALSE;
    sp_int c = sp_poly_cmp(ab, ob, &ok);
    if (!ok) return FALSE;
    if (c == 0) return TRUE;
  }
  else if (ab.tag == SP_TAG_NIL && ob.tag == SP_TAG_NIL) {
    if (ae.tag == SP_TAG_NIL && oe.tag == SP_TAG_NIL) return TRUE;
    sp_bool ok = FALSE;
    (void)sp_poly_cmp(ae, oe, &ok);
    return ok;
  }
  return !sp_orange_empty_region(ab, ae, ax) && !sp_orange_empty_region(ob, oe, ox);
}

sp_bool sp_range_overlap_v(sp_RbVal a, sp_RbVal o) {
  /* a Range of objects on either side compares its ends as they are */
  if ((a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_OBJ_RANGE) || (o.tag == SP_TAG_OBJ && o.cls_id == SP_BUILTIN_OBJ_RANGE))
    return sp_orange_overlap_v(a, o);
  /* a Range of Times overlaps no Range of other ends, whichever side holds it: they do not compare */
  if (o.tag == SP_TAG_OBJ && o.cls_id == SP_BUILTIN_TIME_RANGE && a.tag == SP_TAG_OBJ &&
      (a.cls_id == SP_BUILTIN_RANGE || a.cls_id == SP_BUILTIN_FLOAT_RANGE || a.cls_id == SP_BUILTIN_STR_RANGE)) return FALSE;
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_STR_RANGE && a.v.p) return sp_srange_overlap_v(sp_srange_value(a.v.p), o);
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_TIME_RANGE && a.v.p) return sp_trange_overlap_poly((sp_TimeRange *)a.v.p, o);
  /* a Range of Times overlaps no Range of other ends: they do not compare */
  if (o.tag == SP_TAG_OBJ && o.cls_id == SP_BUILTIN_TIME_RANGE && a.tag == SP_TAG_OBJ && (a.cls_id == SP_BUILTIN_RANGE || a.cls_id == SP_BUILTIN_FLOAT_RANGE)) return FALSE;
  sp_range_end_t ab, ae, ob, oe; int ax = 0, ox = 0;
  if (!sp_range_ends(a, &ab, &ae, &ax)) sp_raise_nomethod(sp_nomethod_msg("overlap?", a));
  if (!sp_range_ends(o, &ob, &oe, &ox)) {
    if (o.tag == SP_TAG_OBJ && o.cls_id == SP_BUILTIN_STR_RANGE) return FALSE;  /* no value is both */
    sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Range)", sp_poly_class_name(o)));
  }
  if (sp_range_empty_region(ab, oe, ox) || sp_range_empty_region(ob, ae, ax)) return FALSE;
  if (!ab.nil && !ob.nil) { if (sp_range_end_cmp(ab, ob) == 0) return TRUE; }
  else if (ab.nil && ob.nil) return TRUE;
  return !sp_range_empty_region(ab, ae, ax) && !sp_range_empty_region(ob, oe, ox);
}

sp_RbVal sp_poly_to_h_val(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id)) return v;
  /* nil.to_h is a new empty Hash */
  if (v.tag == SP_TAG_NIL) return sp_box_obj(sp_PolyPolyHash_new(), SP_BUILTIN_POLY_POLY_HASH);
  if (v.tag == SP_TAG_OBJ && sp_obj_to_h_fn && v.cls_id >= 0) {
    sp_RbVal h = sp_obj_to_h_fn(v);
    if (h.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(h.cls_id)) return h;
  }
  if (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id)) {
    sp_PolyArray *a = sp_poly_to_a_arr(v); SP_GC_ROOT(a);
    sp_PolyPolyHash *out = sp_PolyPolyHash_new(); SP_GC_ROOT(out);
    for (sp_int i = 0; a && i < a->len; i++) {
      sp_RbVal e = sp_poly_pair_to_ary(a->data[i]); SP_GC_ROOT_RBVAL(e);
      if (e.tag != SP_TAG_OBJ || !sp_poly_is_array_kind(e.cls_id))
        sp_raise_cls("TypeError", sp_sprintf("wrong element type %s at %lld (expected array)",
                                          sp_poly_class_name(e), (long long)i));
      sp_int n = sp_poly_length(e);
      if (n != 2)
        sp_raise_cls("ArgumentError", sp_sprintf("wrong array length at %lld (expected 2, was %lld)",
                                              (long long)i, (long long)n));
      sp_PolyPolyHash_set(out, sp_poly_arr_get(e, 0), sp_poly_arr_get(e, 1));
    }
    return sp_box_obj(out, SP_BUILTIN_POLY_POLY_HASH);
  }
  sp_raise_nomethod(sp_nomethod_msg("to_h", v));
  return sp_box_nil();
}

sp_SymPolyHash *sp_poly_as_sym_hash(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_SYM_POLY_HASH)
    return (sp_SymPolyHash *)v.v.p;
  if (v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id)) {
    SP_GC_ROOT_RBVAL(v);
    sp_int hlen = v.v.p ? sp_poly_length(v) : 0;
    if (hlen > 0 && v.cls_id != SP_BUILTIN_POLY_POLY_HASH) {
      sp_raise_cls("TypeError", "to_h on a non-symbol-keyed boxed hash");
      return NULL;
    }
    sp_SymPolyHash *h = hlen > 0 ? sp_SymPolyHash_new_cap(hlen) : sp_SymPolyHash_new();
    SP_GC_ROOT(h);
    sp_RbVal k = sp_box_nil(), val = sp_box_nil();
    SP_GC_ROOT_RBVAL(k); SP_GC_ROOT_RBVAL(val);
    for (sp_int i = 0; i < sp_poly_length(v); i++) {
      sp_poly_hash_pair(v, i, &k, &val);
      if (k.tag != SP_TAG_SYM) {
        sp_raise_cls("TypeError", "to_h on a non-symbol-keyed boxed hash");
        return NULL;
      }
      sp_SymPolyHash_set(h, (sp_sym)k.v.i, val);
    }
    return h;
  }
  sp_raise_cls("TypeError", "to_h on a non-symbol-keyed boxed hash");
  return NULL;
}

sp_RbVal sp_poly_hash_shift(sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  if (sp_gc_is_frozen(v.v.p)) sp_raise_frozen_hash_at(v.v.p, v.cls_id);
  sp_RbVal k = sp_box_nil(), val = sp_box_nil();
  SP_GC_ROOT_RBVAL(k);
  SP_GC_ROOT_RBVAL(val);
  switch (v.cls_id) {
    case SP_BUILTIN_STR_INT_HASH: {
      sp_StrIntHash *h = (sp_StrIntHash *)v.v.p;
      if (h->len <= 0) return sp_box_nil();
      const char *rk = h->order[0];
      SP_GC_ROOT_STR(rk);
      val = sp_box_oint(sp_StrIntHash_delete_o(h, rk));
      k = sp_box_str_new(rk);
      break;
    }
    case SP_BUILTIN_STR_STR_HASH: {
      sp_StrStrHash *h = (sp_StrStrHash *)v.v.p;
      if (h->len <= 0) return sp_box_nil();
      const char *rk = h->order[0];
      SP_GC_ROOT_STR(rk);
      val = sp_StrStrHash_delete_value(h, rk);
      k = sp_box_str_new(rk);
      break;
    }
    case SP_BUILTIN_STR_POLY_HASH: {
      sp_StrPolyHash *h = (sp_StrPolyHash *)v.v.p;
      if (h->len <= 0) return sp_box_nil();
      const char *rk = h->order[0];
      SP_GC_ROOT_STR(rk);
      val = sp_StrPolyHash_delete_value(h, rk);
      k = sp_box_str_new(rk);
      break;
    }
    case SP_BUILTIN_INT_STR_HASH: {
      sp_IntStrHash *h = (sp_IntStrHash *)v.v.p;
      if (h->len <= 0) return sp_box_nil();
      sp_int rk = h->order[0];
      k = sp_box_int(rk);
      val = sp_IntStrHash_delete_value(h, rk);
      break;
    }
    case SP_BUILTIN_INT_INT_HASH: {
      sp_IntIntHash *h = (sp_IntIntHash *)v.v.p;
      if (h->len <= 0) return sp_box_nil();
      sp_int rk = h->order[0];
      k = sp_box_int(rk);
      val = sp_box_oint(sp_IntIntHash_delete_o(h, rk));
      break;
    }
    case SP_BUILTIN_SYM_POLY_HASH: {
      sp_SymPolyHash *h = (sp_SymPolyHash *)v.v.p;
      if (h->len <= 0) return sp_box_nil();
      sp_sym rk = h->order[0];
      k = sp_box_sym(rk);
      val = sp_SymPolyHash_delete_value(h, rk);
      break;
    }
    case SP_BUILTIN_POLY_POLY_HASH: {
      sp_PolyPolyHash *h = (sp_PolyPolyHash *)v.v.p;
      if (h->len <= 0) return sp_box_nil();
      sp_int idx = h->order[0];
      k = h->keys[idx];
      val = sp_pph_remove_slot(h, idx, 0);
      break;
    }
    default: sp_raise_nomethod(sp_nomethod_msg("shift", v)); return sp_box_nil();
  }
  sp_PolyArray *pair = sp_PolyArray_new_cap(2);
  pair->data[0] = k;
  pair->data[1] = val;
  pair->len = 2;
  return sp_box_poly_array(pair);
}

sp_RbVal sp_poly_hash_replace(sp_RbVal recv, sp_RbVal src, int keep_default) {
  SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(src);
  if (sp_gc_is_frozen(recv.v.p)) sp_raise_frozen_hash_at(recv.v.p, recv.cls_id);
  if (src.tag != SP_TAG_OBJ || !sp_poly_is_hash_kind(src.cls_id))
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Hash", sp_convert_src_name(src)));
  if (recv.v.p == src.v.p) return recv;
  sp_PolyPolyHash *work = sp_poly_as_pp_hash(src, "replace");
  SP_GC_ROOT(work);
  if (recv.cls_id != SP_BUILTIN_POLY_POLY_HASH) {
    sp_poly_hash_writeback_ex(recv, work, !keep_default);
    return recv;
  }
  sp_PolyPolyHash *h = (sp_PolyPolyHash *)recv.v.p;
  sp_PolyPolyHash_clear(h);
  for (sp_int i = 0; i < work->len; i++) {
    sp_int j = work->order[i];
    sp_PolyPolyHash_set(h, work->keys[j], work->vals[j]);
  }
  if (!keep_default) {
    sp_gc_wb((void *)h);
    h->default_v = work->default_v;
    h->dproc = work->dproc;
    h->dproc_self = work->dproc_self;
  }
  return recv;
}

sp_Enumerator *sp_range_endless_step(sp_RbVal first, sp_RbVal step) {
  SP_GC_ROOT_RBVAL(first); SP_GC_ROOT_RBVAL(step);
  sp_Enumerator *e;
  if (first.tag == SP_TAG_INT && step.tag == SP_TAG_INT) {
    if (step.v.i == 0) sp_raise_cls("ArgumentError", "step can't be 0");
    sp_endless_range_cap *cap = (sp_endless_range_cap *)sp_gc_alloc(sizeof *cap, NULL, NULL);
    SP_GC_ROOT(cap);
    cap->first = first.v.i; cap->step = step.v.i;
    e = sp_Enumerator_new_gen(sp_endless_range_gen, cap, sp_box_float(INFINITY));
  }
  else {
    sp_float s = sp_poly_to_f(step);
    if (s == 0.0) sp_raise_cls("ArgumentError", "step can't be 0");
    sp_endless_fstep_cap *cap = (sp_endless_fstep_cap *)sp_gc_alloc(sizeof *cap, NULL, NULL);
    SP_GC_ROOT(cap);
    cap->first = sp_poly_to_f(first); cap->step = s;
    e = sp_Enumerator_new_gen(sp_endless_fstep_gen, cap, sp_box_float(INFINITY));
  }
  e->meth = SPL("step");
  return e;
}

/* An Integer Range of more members than an Array is made of for its walk
   (2**24): its blockless each, reverse_each and each_slice yield them as
   they are pulled, where listing them first ran out of memory for a Range
   to the word's end. NULL for any other receiver, which is listed. */
#define SP_RANGE_LIST_MAX ((uintptr_t)1 << 24)
static sp_Enumerator *sp_range_long_enum(sp_RbVal arr, int rev) {
  if (!(arr.tag == SP_TAG_OBJ && arr.cls_id == SP_BUILTIN_RANGE && arr.v.p)) return NULL;
  sp_Range *r = (sp_Range *)arr.v.p;
  if (r->nobeg || r->noend || (r->step != 0 && r->step != 1)) return NULL;
  sp_int e = r->last;
  if (r->excl) { if (e <= r->first) return NULL; e--; }
  if (e < r->first || (uintptr_t)e - (uintptr_t)r->first < SP_RANGE_LIST_MAX) return NULL;
  SP_GC_ROOT_RBVAL(arr);
  sp_long_range_cap *cap = (sp_long_range_cap *)sp_gc_alloc(sizeof *cap, NULL, NULL);
  SP_GC_ROOT(cap);
  cap->from = rev ? e : r->first; cap->to = rev ? r->first : e; cap->down = rev;
  sp_Enumerator *en = sp_Enumerator_new_gen(sp_long_range_gen, cap, sp_range_count_v(*r, 1));
  SP_GC_ROOT(en);
  en->source = arr; en->meth = rev ? SPL("reverse_each") : SPL("each");
  return sp_enum_src_size(en, arr);
}

sp_Enumerator *sp_Enumerator_new_from(sp_RbVal arr) {
  /* The receiver is the caller's temporary -- `(11..55).each` passes it straight
     in, unreachable from anywhere else -- and BOTH arms below allocate before
     they are done with it, then keep it as the enumerator's `source`. Root it
     for the whole function: the materialized arm reads it back after the
     enumerator's own allocation, and the endless arm reads `first` and `step`
     out of it after the capture's. */
  SP_GC_ROOT_RBVAL(arr);
  /* a boxed IO's lines, each read when the walk calls for the next item */
  if (sp_poly_io_lines_p(arr)) return sp_io_each_enumerator((sp_File *)arr.v.p, SPL("each_line"));
  if (arr.tag == SP_TAG_OBJ && arr.cls_id == SP_BUILTIN_RANGE && arr.v.p &&
      ((sp_Range *)arr.v.p)->noend) {
    sp_Range *r = (sp_Range *)arr.v.p;
    sp_endless_range_cap *cap = (sp_endless_range_cap *)sp_gc_alloc(sizeof *cap, NULL, NULL);
    /* The capture is the second slot: it dies inside sp_Enumerator_new_gen and
       is read later still, when the fiber first runs sp_endless_range_gen. */
    SP_GC_ROOT(cap);
    cap->first = r->first; cap->step = r->step ? r->step : 1;
    sp_Enumerator *e = sp_Enumerator_new_gen(sp_endless_range_gen, cap, sp_box_nil());
    e->source = arr; e->meth = SPL("each");
    return e;
  }
  /* ...and an endless String Range streams by succ the same way (its end as
     read the stored endpoint handles from the boxed Range) */
  if (arr.tag == SP_TAG_OBJ && arr.cls_id == SP_BUILTIN_STR_RANGE && arr.v.p &&
      !sp_srange_value(arr.v.p).last)
    return sp_srange_endless_enum(arr, 1);
  { sp_Enumerator *le = sp_range_long_enum(arr, 0); if (le) return le; }
  sp_PolyArray *items = sp_enum_items_from(arr);
  SP_GC_ROOT(items);
  sp_Enumerator *e = (sp_Enumerator *)sp_gc_alloc(sizeof(sp_Enumerator), NULL, sp_Enumerator_scan);
  e->items = items; e->cursor = 0; e->gen = NULL; e->gen_cap = NULL; e->fib = NULL; e->peeked = FALSE; e->size = sp_box_nil(); e->feed = sp_box_nil(); e->has_feed = FALSE; e->gen_result = sp_box_nil(); e->source = arr; e->meth = SPL("each");
  return sp_enum_src_size(e, arr);
}

sp_Enumerator *sp_enum_chain_of(sp_RbVal sources) {
  SP_GC_ROOT_RBVAL(sources);
  sp_PolyArray *srcs = sp_enum_items_from(sources); SP_GC_ROOT(srcs);
  sp_PolyArray *items = sp_PolyArray_new(); SP_GC_ROOT(items);
  for (sp_int i = 0; i < srcs->len; i++) {
    /* a source with no #each is CRuby's NoMethodError, not an empty part
       (raised here, as the chain is built, where CRuby raises on iteration) */
    sp_RbVal src = srcs->data[i];
    if (src.tag == SP_TAG_NIL)
      sp_raise_cls("NoMethodError", sp_sprintf("undefined method 'each' for nil"));
    if (!sp_poly_kind_of_builtin(src, "Enumerable"))
      sp_raise_cls("NoMethodError", sp_sprintf("undefined method 'each' for an instance of %s",
                                               sp_poly_class_name(src)));
    /* a Range of Times is Enumerable and has an #each, which raises */
    if (src.tag == SP_TAG_OBJ && src.cls_id == SP_BUILTIN_TIME_RANGE && src.v.p) sp_trange_iterate_raise();
    sp_PolyArray *part = sp_enum_items_from(src); SP_GC_ROOT(part);
    for (sp_int j = 0; j < part->len; j++) sp_PolyArray_push(items, part->data[j]);
  }
  sp_Enumerator *e = sp_Enumerator_new_from_items(items);
  e->is_chain = TRUE;
  return e;
}

sp_bool sp_range_include_poly(sp_Range *r, sp_RbVal x) {
  if (r->nobeg && r->noend && !r->fe &&
      !(x.tag == SP_TAG_INT || x.tag == SP_TAG_FLT || x.tag == SP_TAG_BIGINT ||
        sp_poly_kind_of_builtin(x, "Numeric") || sp_poly_kind_of_builtin(x, "Time")))
    sp_raise_cls("TypeError", "cannot determine inclusion in beginless/endless ranges");
  return sp_range_cover_poly(r, x);
}
sp_bool sp_range_cover_poly(sp_Range *r, sp_RbVal x) {
  /* (nil..nil) covers every value; a Range argument is not one value
     (`cover?("z".."a")` is false), so it takes the checks below */
  if (r->nobeg && r->noend && !r->fe &&
      !(x.tag == SP_TAG_OBJ && (x.cls_id == SP_BUILTIN_RANGE || x.cls_id == SP_BUILTIN_FLOAT_RANGE ||
                                x.cls_id == SP_BUILTIN_STR_RANGE || x.cls_id == SP_BUILTIN_TIME_RANGE ||
                                x.cls_id == SP_BUILTIN_OBJ_RANGE))) return 1;
  if (x.tag == SP_TAG_INT) return sp_range_include(r, x.v.i);
  if (x.tag == SP_TAG_FLT) return sp_range_cover_f(r, x.v.f);
  if (x.tag == SP_TAG_BIGINT) return sp_bigint_sign((sp_Bigint *)x.v.p) > 0 ? (r->fe ? r->fend == HUGE_VAL : r->noend) : r->nobeg;
  if (sp_poly_is_rat_kind(x)) {
    SP_GC_ROOT_RBVAL(x);
    sp_bool ok;
    if (r->nobeg == 0 && (sp_poly_cmp(x, sp_box_int(r->first), &ok) < 0 || !ok)) return 0;
    if (r->fe || r->noend == 0) {
      /* an end written as a Float compares as written */
      sp_int c = sp_poly_cmp(x, r->fe ? sp_box_float(r->fend) : sp_box_int(r->last), &ok);
      if (!ok || c > 0 || (sp_range_excl_end(*r) && c == 0)) return 0;
    }
    return 1;
  }
  return 0;
}

sp_oint sp_enum_find_index_val(sp_RbVal recv, sp_RbVal x) {
  SP_GC_ROOT_RBVAL(recv);
  SP_GC_ROOT_RBVAL(x);
  sp_Enumerator *e = (sp_Enumerator *)recv.v.p;
  if (e->gen) {
    e = sp_enum_prepare_run(e); SP_GC_ROOT(e);
    sp_Fiber *f = sp_enum_run_fiber(e);
    SP_GC_ROOT(f);
    for (sp_int i = 0; ; i++) {
      sp_RbVal v;
      if (sp_enum_run_resume(e, &f, sp_box_nil(), &v) != SP_ENUM_RUN_YIELD) break;
      if (sp_poly_rb_equal(v, x)) { sp_enum_run_close(e, f); return sp_oint_of(i); }
    }
    sp_enum_run_close(e, f);
    return sp_oint_nil();
  }
  e = sp_enum_walk(e);
  SP_GC_ROOT(e);
  for (sp_int i = 0; e->items && i < e->items->len; i++)
    if (sp_poly_rb_equal(e->items->data[i], x)) return sp_oint_of(i);
  return sp_oint_nil();
}

sp_RbVal sp_enum_bsearch_each_proc(sp_Enumerator *e, sp_Proc *blk) {
  SP_GC_ROOT(e); SP_GC_ROOT(blk);
  if (!e || !e->items || !blk) return sp_box_nil();
  sp_int lo = 0, hi = e->items->len;
  sp_RbVal found = sp_box_nil(); SP_GC_ROOT_RBVAL(found);
  sp_bool sat = FALSE;
  while (lo < hi) {
    sp_int mid = lo + (hi - lo) / 2;
    sp_RbVal item = e->items->data[mid]; SP_GC_ROOT_RBVAL(item);
    sp_int slots[16] = {0};
    _sp_proc_poly_args[0] = item;
    _sp_proc_poly_ret = sp_box_nil();
    sp_proc_call(blk, 1, slots);
    sp_RbVal result = _sp_proc_poly_ret; SP_GC_ROOT_RBVAL(result);
    if (sp_enum_bsearch_narrow(&lo, &hi, mid, result, &sat)) { found = item; sat = FALSE; break; }
  }
  /* once an answer was true, the element at low, as rb_ary_bsearch_index answers */
  if (sat && lo < e->items->len) found = e->items->data[lo];
  e->bsearch_lo = 0; e->bsearch_hi = e->items->len - 1;
  e->bsearch_mid = -1; e->bsearch_waiting = FALSE; e->bsearch_result = sp_box_nil();
  e->peeked = FALSE;
  return found;
}

int sp_load_file(const char *feature, int *loaded, void (*top)(void)) {
  if (!top) sp_raise_load_error(feature);
  if (*loaded) return 0;
  const char *ecls = NULL, *emsg = NULL; void *eobj = NULL;
  SP_GC_ROOT_STR(emsg); SP_GC_ROOT(eobj);
  /* the mark comes after the check: a stack that is full raises here, and
     a feature whose load never began is not loaded */
  sp_exc_check_depth();
  *loaded = 1;
  sp_exc_rootmark[sp_exc_top] = sp_gc_nroots; sp_rescue_mark[sp_exc_top] = sp_rescue_sp;
  sp_exc_msg[sp_exc_top] = 0; sp_exc_obj[sp_exc_top] = 0; sp_exc_top++;
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    top();
    sp_exc_top--;
    return 1;
  }
  sp_exc_top--;
  sp_gc_nroots = sp_exc_rootmark[sp_exc_top]; sp_rescue_sp = sp_rescue_mark[sp_exc_top];
  *loaded = 0;
  if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
  emsg = sp_exc_msg[sp_exc_top]; ecls = sp_exc_cls[sp_exc_top]; eobj = sp_exc_obj[sp_exc_top];
  /* the exception passes on: it keeps the frames of the raise in the file */
  sp_pending_exc_obj = eobj; sp_bt_keep = 1;
  sp_raise_cls(ecls, emsg);
  return 1;
}

sp_RbVal sp_Mutex_synchronize_proc(sp_mutex *m, sp_Proc *blk) {
  SP_GC_ROOT(m); SP_GC_ROOT(blk);
  sp_RbVal r = sp_box_nil();
  SP_GC_ROOT_RBVAL(r);
  const char *ecls = NULL, *emsg = NULL; void *eobj = NULL; int excf = 0;
  SP_GC_ROOT_STR(emsg); SP_GC_ROOT(eobj);
  /* a stack that is full raises before the lock: a raise after it would
     leave the mutex held. The lock can park, so the marks are taken after */
  sp_exc_check_room();
  sp_Mutex_lock(m);
  sp_exc_check_depth();
  sp_exc_rootmark[sp_exc_top] = sp_gc_nroots; sp_rescue_mark[sp_exc_top] = sp_rescue_sp;
  sp_exc_msg[sp_exc_top] = 0; sp_exc_obj[sp_exc_top] = 0; sp_exc_top++;
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    _sp_proc_poly_ret = sp_box_nil();
    sp_proc_call(blk, 0, NULL);
    r = _sp_proc_poly_ret;
    sp_exc_top--;
  }
  else {
    sp_exc_top--;
    sp_gc_nroots = sp_exc_rootmark[sp_exc_top]; sp_rescue_sp = sp_rescue_mark[sp_exc_top];
    if (sp_unwind_kind == SP_UNWIND_NONE) {
      excf = 1; emsg = sp_exc_msg[sp_exc_top]; ecls = sp_exc_cls[sp_exc_top]; eobj = sp_exc_obj[sp_exc_top];
    }
  }
  sp_Mutex_unlock(m);
  if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
  if (excf) { sp_pending_exc_obj = eobj; sp_raise_cls(ecls, emsg); }
  return r;
}

sp_RbVal sp_Fiber_blocking_proc(sp_Proc *blk) {
  SP_GC_ROOT(blk);
  sp_Fiber *f = sp_fiber_current;
  unsigned char was = f->blocking;
  sp_RbVal r = sp_box_nil();
  SP_GC_ROOT_RBVAL(r);
  const char *ecls = NULL, *emsg = NULL; void *eobj = NULL; int excf = 0;
  SP_GC_ROOT_STR(emsg); SP_GC_ROOT(eobj);
  sp_exc_check_depth();   /* before the flag: a raise here leaves it as it was */
  f->blocking = 1;
  sp_exc_rootmark[sp_exc_top] = sp_gc_nroots; sp_rescue_mark[sp_exc_top] = sp_rescue_sp;
  sp_exc_msg[sp_exc_top] = 0; sp_exc_obj[sp_exc_top] = 0; sp_exc_top++;
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    sp_int slot = (sp_int)(uintptr_t)f;
    _sp_proc_poly_args[0] = sp_box_obj((void *)f, SP_BUILTIN_FIBER);
    _sp_proc_poly_ret = sp_box_nil();
    sp_proc_call(blk, 1, &slot);
    r = _sp_proc_poly_ret;
    sp_exc_top--;
  }
  else {
    sp_exc_top--;
    sp_gc_nroots = sp_exc_rootmark[sp_exc_top]; sp_rescue_sp = sp_rescue_mark[sp_exc_top];
    if (sp_unwind_kind == SP_UNWIND_NONE) {
      excf = 1; emsg = sp_exc_msg[sp_exc_top]; ecls = sp_exc_cls[sp_exc_top]; eobj = sp_exc_obj[sp_exc_top];
    }
  }
  f->blocking = was;
  if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
  if (excf) { sp_pending_exc_obj = eobj; sp_raise_cls(ecls, emsg); }
  return r;
}

/* Thread.handle_interrupt(mask) { }: the mask, a Hash of a class or module
   to :immediate, :on_blocking or :never, holds the #raise and #kill of the
   running thread it names while the block runs (lib/sp_fiber.c). An
   interrupt it held is raised as the block ends, ahead of any exception the
   block raised, as CRuby checks its pending interrupts there. */
sp_RbVal sp_Thread_handle_interrupt_proc(sp_RbVal mask, sp_Proc *blk) {
  SP_GC_ROOT(blk); SP_GC_ROOT_RBVAL(mask);
  if (!(mask.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(mask.cls_id)))
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Hash", sp_poly_class_name(mask)));
  sp_PolyArray *pairs = sp_enum_items_from(mask);
  SP_GC_ROOT(pairs);
  sp_int n = pairs ? pairs->len : 0;
  sp_imask m;
  memset(&m, 0, sizeof m);
  m.cls = (const char **)calloc((size_t)(n > 0 ? n : 1), sizeof(char *));
  m.mode = (unsigned char *)calloc((size_t)(n > 0 ? n : 1), 1);
  if (!m.cls || !m.mode) { free(m.cls); free(m.mode); sp_raise_cls("NoMemoryError", "failed to allocate memory"); }
  for (sp_int i = 0; i < n; i++) {
    sp_PolyArray *kv = sp_poly_to_poly_array(sp_PolyArray_get(pairs, i));
    sp_RbVal k = sp_PolyArray_get(kv, 0), v = sp_PolyArray_get(kv, 1);
    int mode = -1;
    if (v.tag == SP_TAG_SYM) {
      sp_sym s = (sp_sym)v.v.i;
      if (s == sp_sym_intern("immediate")) mode = SP_IMASK_IMMEDIATE;
      else if (s == sp_sym_intern("on_blocking")) mode = SP_IMASK_ON_BLOCKING;
      else if (s == sp_sym_intern("never")) mode = SP_IMASK_NEVER;
    }
    if (mode < 0) {
      for (int j = 0; j < m.n; j++) free((void *)m.cls[j]);
      free(m.cls); free(m.mode);
      sp_raise_cls("ArgumentError", "unknown mask signature");
    }
    /* (a key that is no class or module names nothing an interrupt is) */
    if (k.tag != SP_TAG_CLASS) continue;
    m.cls[m.n] = strdup(sp_class_val_name(k));
    if (!m.cls[m.n]) continue;
    m.mode[m.n++] = (unsigned char)mode;
  }
  sp_RbVal r = sp_box_nil();
  SP_GC_ROOT_RBVAL(r);
  const char *ecls = NULL, *emsg = NULL; void *eobj = NULL; int excf = 0;
  SP_GC_ROOT_STR(emsg); SP_GC_ROOT(eobj);
  sp_exc_check_depth();   /* before the push: a raise here leaves no mask behind */
  sp_fiber_imask_push(&m);
  sp_exc_rootmark[sp_exc_top] = sp_gc_nroots; sp_rescue_mark[sp_exc_top] = sp_rescue_sp;
  sp_exc_msg[sp_exc_top] = 0; sp_exc_obj[sp_exc_top] = 0; sp_exc_top++;
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    /* one pending that this mask lets go is raised as the block starts */
    sp_fiber_fire_inject_at_check();
    sp_int slot = 0;
    _sp_proc_poly_args[0] = sp_box_nil();
    _sp_proc_poly_ret = sp_box_nil();
    sp_proc_call(blk, 1, &slot);
    r = _sp_proc_poly_ret;
    sp_exc_top--;
  }
  else {
    sp_exc_top--;
    sp_gc_nroots = sp_exc_rootmark[sp_exc_top]; sp_rescue_sp = sp_rescue_mark[sp_exc_top];
    if (sp_unwind_kind == SP_UNWIND_NONE) {
      excf = 1; emsg = sp_exc_msg[sp_exc_top]; ecls = sp_exc_cls[sp_exc_top]; eobj = sp_exc_obj[sp_exc_top];
    }
  }
  sp_fiber_imask_pop(&m);
  for (int j = 0; j < m.n; j++) free((void *)m.cls[j]);
  free(m.cls); free(m.mode);
  sp_fiber_fire_inject_at_check();   /* the interrupts the mask held */
  if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
  if (excf) { sp_pending_exc_obj = eobj; sp_raise_cls(ecls, emsg); }
  return r;
}

/* Thread.pending_interrupt?(err = nil): does a #raise or #kill wait for the
   running thread (one that is a kind of err, a class or module)? */
sp_bool sp_Thread_pending_interrupt_p(int has_err, sp_RbVal err) {
  if (!sp_fiber_pending_interrupt(NULL)) return 0;
  if (!has_err) return 1;
  if (err.tag != SP_TAG_CLASS) sp_raise_cls("TypeError", "class or module required");
  return sp_fiber_pending_interrupt(sp_class_val_name(err)) ? 1 : 0;
}

sp_RbVal sp_builtin_class_aref(int kind, sp_int argc, const sp_RbVal *av)
{
  if (kind == 'A') {
    sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
    for (sp_int i = 0; i < argc; i++) sp_PolyArray_push(r, av[i]);
    return sp_box_poly_array(r);
  }
  sp_PolyPolyHash *h;
  int one_hash = argc == 1 && av[0].tag == SP_TAG_OBJ && sp_poly_is_hash_kind(av[0].cls_id);
  int one_list = argc == 1 && av[0].tag == SP_TAG_OBJ && sp_poly_is_array_kind(av[0].cls_id);
  if (one_hash) {
    /* Hash[h] is a new Hash of h's pairs alone: no default, no default
       proc, not frozen (the widening copy keeps those) */
    sp_RbVal src = av[0]; SP_GC_ROOT_RBVAL(src);
    h = sp_PolyPolyHash_new(); SP_GC_ROOT(h);
    sp_int n = sp_poly_arr_len_ex(src);
    for (sp_int i = 0; i < n; i++) {
      sp_RbVal e = sp_poly_each_elem(src, i);
      sp_PolyPolyHash_set(h, sp_poly_arr_get(e, 0), sp_poly_arr_get(e, 1));
    }
  }
  else if (one_list) {
    /* Hash[[[k, v], [k]]]: each element is a pair, or a key alone */
    h = sp_PolyPolyHash_new(); SP_GC_ROOT(h);
    sp_int n = sp_poly_length(av[0]);
    for (sp_int i = 0; i < n; i++) {
      sp_RbVal e = sp_poly_arr_get(av[0], i);
      if (!(e.tag == SP_TAG_OBJ && sp_poly_is_array_kind(e.cls_id)))
        sp_raise_cls("ArgumentError", sp_sprintf("wrong element type %s at %lld (expected array)", sp_poly_class_name(e), (long long)i));
      sp_int m = sp_poly_length(e);
      if (m < 1 || m > 2)
        sp_raise_cls("ArgumentError", sp_sprintf("invalid number of elements (%lld for 1..2)", (long long)m));
      sp_PolyPolyHash_set(h, sp_poly_arr_get(e, 0), m == 2 ? sp_poly_arr_get(e, 1) : sp_box_nil());
    }
  }
  else {
    if (argc & 1) sp_raise_cls("ArgumentError", "odd number of arguments for Hash");
    h = sp_PolyPolyHash_new(); SP_GC_ROOT(h);
    for (sp_int i = 0; i < argc; i += 2) sp_PolyPolyHash_set(h, av[i], av[i + 1]);
  }
  return sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
}

/* An Integer argument of a builtin's `new` (a Float truncated, as its
   to_int answers) */
static sp_int sp_class_value_new_int_arg(sp_RbVal v) {
  if (v.tag == SP_TAG_INT) return v.v.i;
  if (v.tag == SP_TAG_FLT) return sp_float_to_i_checked(v.v.f);
  sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Integer", sp_poly_class_name(v)));
  return 0;
}
/* Range.new with its ends boxed, as sp_range_new_box builds the Range: here
   a Symbol end's name is a frozen copy of the spelling the generated unit's
   hook reads (sp_sym_to_s_new), not the header's interned handle, whose
   table is the generated unit's own state */
static sp_RbVal sp_cold_range_new(sp_RbVal f, sp_RbVal l, sp_int x) {
  int fn = f.tag == SP_TAG_NIL, ln = l.tag == SP_TAG_NIL;
  int fs = sp_rbval_is_string(f), ls = sp_rbval_is_string(l);
  if ((fs || ls) && (fs || fn) && (ls || ln)) return sp_box_srange(sp_srange_new_box(f, l, x));
  if (fs || ls) sp_raise_cls("ArgumentError", "bad value for range");
  if ((f.tag == SP_TAG_SYM || fn) && (l.tag == SP_TAG_SYM || ln) && !(fn && ln)) {
    sp_String *first = fn ? NULL : sp_sym_to_s_new((sp_sym)f.v.i);
    SP_GC_ROOT(first);
    sp_String *last = ln ? NULL : sp_sym_to_s_new((sp_sym)l.v.i);
    SP_GC_ROOT(last);
    sp_StrRange r = sp_srange_new(first, last, x);
    r.sym = 1;
    return sp_box_srange(r);
  }
  int ft = f.tag == SP_TAG_OBJ && f.cls_id == SP_BUILTIN_TIME && f.v.p, lt = l.tag == SP_TAG_OBJ && l.cls_id == SP_BUILTIN_TIME && l.v.p;
  if ((ft || lt) && (ft || fn) && (lt || ln))
    return sp_box_trange(sp_trange_new(ft ? (sp_Time *)f.v.p : NULL, lt ? (sp_Time *)l.v.p : NULL, x));
  if (ft || lt) sp_raise_cls("ArgumentError", "bad value for range");
  int fo = (f.tag == SP_TAG_OBJ && f.cls_id >= 0) || f.tag == SP_TAG_BOOL, lo = (l.tag == SP_TAG_OBJ && l.cls_id >= 0) || l.tag == SP_TAG_BOOL;
  if ((fo || lo) && (fo || fn) && (lo || ln)) {
    if (fo && lo) { sp_bool ok = FALSE; if (f.tag == SP_TAG_BOOL || l.tag == SP_TAG_BOOL) ok = f.tag == l.tag && f.v.b == l.v.b; else sp_poly_cmp(f, l, &ok); if (!ok) sp_raise_cls("ArgumentError", "bad value for range"); }
    return sp_box_orange(sp_orange_new(f, l, x));
  }
  if (f.tag == SP_TAG_FLT || (fn && l.tag == SP_TAG_FLT))
    return sp_box_frange(sp_frange_new_o(sp_poly_frange_bound(f, -HUGE_VAL), sp_poly_frange_bound(l, HUGE_VAL), x,
                                         sp_poly_frange_bits(f, 1, 4) | sp_poly_frange_bits(l, 2, 8)));
  return sp_box_range(sp_range_new_pend(sp_range_lo_bound(f), l, x));
}
/* Time.new with its arguments boxed (a Class value's `new`): none is the
   current time, one String the string form, else up to six civil fields read
   as Time.local reads them and a zone seventh (nil: local time) */
static sp_Time *sp_time_new_list(sp_int argc, const sp_RbVal *av) {
  sp_arity_check(argc, 0, 7, NULL);
  if (argc == 0) return sp_time_now();
  if (argc == 1 && sp_rbval_is_string(av[0])) return sp_time_parse(sp_rbval_string_bytes(av[0]));
  int64_t f[6] = {0, 1, 1, 0, 0, 0};
  int32_t ns = 0;
  for (int i = 0; i < 6 && i < argc; i++) f[i] = sp_time_list_field(av[i], i, &ns);
  int isu = 0, local = argc < 7 || av[6].tag == SP_TAG_NIL;
  int64_t off = local ? 0 : sp_time_zone_val_off(av[6], &isu);
  sp_Time *t = isu ? sp_time_new_utc(f[0], f[1], f[2], f[3], f[4], f[5])
              : local ? sp_time_new(f[0], f[1], f[2], f[3], f[4], f[5])
              : sp_time_new_off(f[0], f[1], f[2], f[3], f[4], f[5], off);
  t->tv_nsec = ns;
  return t;
}
/* Time.new(..., in: zone, precision: n) with its arguments boxed: the zone
   reads the fields, or re-reads the current time or a string that carries
   none, as the static forms do (emit_time_civil_ctor); `precision:` is
   checked and has no other use */
static sp_Time *sp_time_new_list_in(sp_int argc, const sp_RbVal *av, sp_PolyPolyHash *kw) {
  SP_GC_ROOT(kw);
  sp_RbVal zone = sp_box_nil();
  int has_in = 0;
  for (sp_int i = 0; i < kw->len; i++) {
    sp_RbVal k = kw->keys[kw->order[i]];
    const char *kn = k.tag == SP_TAG_SYM ? sp_sym_to_s((sp_sym)k.v.i) : NULL;
    if (kn && !strcmp(kn, "in")) { zone = kw->vals[kw->order[i]]; has_in = 1; }
    else if (!(kn && !strcmp(kn, "precision")))
      sp_raise_cls("ArgumentError", sp_sprintf("unknown keyword: %s", sp_poly_inspect(k)));
  }
  SP_GC_ROOT_RBVAL(zone);
  if (!has_in) return sp_time_new_list(argc, av);
  if (argc == 7) sp_raise_cls("ArgumentError", "timezone argument given as positional and keyword arguments");
  if (argc == 0) {
    sp_Time *t = sp_time_now(); SP_GC_ROOT(t);
    return sp_time_in_zone_v(t, zone, 0);
  }
  if (argc == 1 && sp_rbval_is_string(av[0])) {
    const char *str = sp_rbval_string_bytes(av[0]);
    int isu = 0, local = 0;
    int64_t off = 0;
    if (!sp_time_str_has_zone(str)) {
      if (zone.tag == SP_TAG_NIL) local = 1;
      else off = sp_time_zone_val_off(zone, &isu);
    }
    return sp_time_parse_in(str, local ? 0 : isu ? 1 : 2, off);
  }
  sp_RbVal f[7];
  for (int i = 0; i < 6; i++) f[i] = i < argc ? av[i] : (i == 1 || i == 2 ? sp_box_int(1) : sp_box_int(0));
  f[6] = zone;
  return sp_time_new_list(7, f);
}
/* Is cn of an exception family whose initialize takes arguments past the
   message: KeyError's key:, NameError's name (and NoMethodError's args and
   private flag), receiver: of all four? */
static int sp_exc_attrs_family(const char *cn) {
  return sp_exc_cls_matches(cn, "KeyError") || sp_exc_cls_matches(cn, "NameError") ||
         sp_exc_cls_matches(cn, "FrozenError");
}
/* `k.new(...)` on such a class held in a value: built as the static
   `NameError.new(...)` builds it (emit_exc_new_runtime_args), recording no
   key or receiver the arguments do not give, so #receiver and #key answer
   CRuby's ArgumentError. A class whose reopening defines initialize is
   built by it. */
static sp_RbVal sp_exc_attrs_value_new(const char *cn, sp_int argc, const sp_RbVal *av, sp_RbVal kw) {
  SP_GC_ROOT_RBVAL(kw);
  if (sp_user_exc_new_fn && kw.tag == SP_TAG_NIL) {
    void *made = sp_user_exc_new_fn(cn, argc, av);
    if (made) return sp_box_obj(made, SP_BUILTIN_EXCEPTION);
  }
  sp_Exception *e = sp_exc_new(cn, sp_str_empty); SP_GC_ROOT(e);
  e->has_recv = 0;
  if (sp_exc_cls_matches(cn, "KeyError")) e->has_key = 0;
  (void)sp_exc_attrs_super(e, argc, av, kw);
  return sp_box_obj(e, SP_BUILTIN_EXCEPTION);
}
sp_RbVal sp_class_value_new_fallback_kw(sp_RbVal cls, const char *cn, sp_int argc, const sp_RbVal *av, sp_Proc *blk) {
  SP_GC_ROOT(blk);
  sp_PolyPolyHash *kw = sp_poly_as_poly_poly_hash(av[argc - 1]);
  SP_GC_ROOT(kw);
  /* keywords spread from empty Hashes are no argument */
  if (!kw || kw->len == 0) return sp_class_value_new_fallback_blk(cls, cn, argc - 1, av, blk);
  if (cn && !strcmp(cn, "Time")) return sp_box_obj(sp_time_new_list_in(argc - 1, av, kw), SP_BUILTIN_TIME);
  /* String.new(s, capacity: n, encoding: e): capacity is a hint, and the
     encoding tags the copy, as the static form does */
  if (cn && !strcmp(cn, "String")) {
    sp_RbVal r = sp_builtin_class_new('S', argc - 1, av, NULL);
    SP_GC_ROOT_RBVAL(r);
    for (sp_int i = 0; i < kw->len; i++) {
      sp_RbVal k = kw->keys[kw->order[i]], v = kw->vals[kw->order[i]];
      const char *kn = k.tag == SP_TAG_SYM ? sp_sym_to_s((sp_sym)k.v.i) : NULL;
      if (kn && !strcmp(kn, "capacity")) {
        if (v.tag != SP_TAG_INT && v.tag != SP_TAG_BIGINT)
          sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Integer", sp_poly_class_name(v)));
      }
      else if (kn && !strcmp(kn, "encoding")) sp_String_force_encoding((sp_String *)r.v.p, sp_force_encoding_mode(v));
      else sp_raise_cls("ArgumentError", sp_sprintf("unknown keyword: %s", sp_poly_inspect(k)));
    }
    return r;
  }
  /* receiver: and key: are keywords of these exceptions' initialize */
  if (cn && !(cls.tag == SP_TAG_CLASS && sp_sclass_id_p(cls.v.i)) && sp_exc_attrs_family(cn))
    return sp_exc_attrs_value_new(cn, argc - 1, av, av[argc - 1]);
  /* a `new` that takes no keywords takes them as one positional Hash */
  return sp_class_value_new_fallback_blk(cls, cn, argc, av, blk);
}
sp_RbVal sp_class_value_new_fallback(sp_RbVal cls, const char *cn, sp_int argc, const sp_RbVal *av) {
  return sp_class_value_new_fallback_blk(cls, cn, argc, av, NULL);
}
/* `y.yield(*args)` on a boxed yielder: the step the static generator's
   yield makes (none, one value, or a pack of them), and the value fed back */
sp_RbVal sp_yielder_yield_v(sp_int argc, const sp_RbVal *av) {
  if (argc == 0) return sp_Fiber_yield(sp_box_empty_step());
  if (argc == 1) return sp_Fiber_yield(sp_yield_one(av[0]));
  sp_PolyArray *r = sp_PolyArray_new_pack(); SP_GC_ROOT(r);
  for (sp_int i = 0; i < argc; i++) sp_PolyArray_push(r, av[i]);
  return sp_Fiber_yield(sp_box_poly_array(r));
}
/* Yielder#to_proc: a Proc whose call is the yielder's yield */
static sp_int sp_yielder_proc_fn(void *cap, sp_int argc, sp_int *args) {
  (void)cap; (void)args;
  sp_RbVal av[16];
  sp_int n = argc < 16 ? argc : 16;
  for (sp_int i = 0; i < n; i++) av[i] = _sp_proc_poly_args[i];
  _sp_proc_poly_ret = sp_yielder_yield_v(n, av);
  return 0;
}
sp_RbVal sp_yielder_to_proc(sp_RbVal y) {
  return sp_box_proc(sp_proc_new((void *)sp_yielder_proc_fn, y.v.p, NULL));
}
/* The generator of an Enumerator built from a Class value's `new`: the
   block (the fiber's user data) runs on the enumerator's fiber, handed the
   yielder, whose `<<`, `yield` and `call` are Fiber.yield on that fiber (the
   block's parameter is boxed, an_pin_value_enum_yielders); its value is the
   run's, as the static form's generator body leaves it */
static void sp_enum_proc_gen(sp_Fiber *f) {
  sp_Proc *blk = (sp_Proc *)f->user_data;
  SP_GC_ROOT(blk);
  sp_int slot = (sp_int)(uintptr_t)f;
  _sp_proc_poly_args[0] = sp_box_obj((void *)f, SP_BUILTIN_YIELDER);
  _sp_proc_poly_ret = sp_box_nil();
  sp_proc_call(blk, 1, &slot);
  f->yielded_value = _sp_proc_poly_ret;
}
sp_RbVal sp_class_value_new_fallback_blk(sp_RbVal cls, const char *cn, sp_int argc, const sp_RbVal *av, sp_Proc *blk) {
  SP_GC_ROOT(blk);
  if (cls.tag == SP_TAG_CLASS && sp_sclass_id_p(cls.v.i))
    sp_raise_cls("TypeError", "can't create instance of singleton class");
  if (cn && sp_syserr_kind(cn, NULL) != SP_SYSERR_NONE) {
    sp_Exception *se = sp_syserr_build(cn, argc, av);
    /* CRuby's syserr_initialize builds the errno message and then calls super
       with it: a program's reopening of StandardError#initialize (or one above
       it) runs on that message (the hook the runtime's own raisers use) */
    if (sp_user_exc_reinit_fn) {
      SP_GC_ROOT(se);
      const char *sm = sp_msg_heapify(sp_exc_message(se)); SP_GC_ROOT_STR(sm);
      void *made = sp_user_exc_reinit_fn(se->cls_name, sm, se);
      if (made) se = (sp_Exception *)made;
    }
    return sp_box_obj(se, SP_BUILTIN_EXCEPTION);
  }
  if (cn && !strcmp(cn, "SystemExit")) {
    sp_Exception *e = sp_exc_new(cn, sp_str_empty);
    sp_sysexit_super(e, argc, av);
    return sp_box_obj(e, SP_BUILTIN_EXCEPTION);
  }
  if (cn && sp_exc_attrs_family(cn)) return sp_exc_attrs_value_new(cn, argc, av, sp_box_nil());
  if (cn && (!strcmp(cn, "Exception") || sp_exc_parent_of_name(cn))) {
    /* a program's reopening that defines initialize builds it, as K.new does */
    if (sp_user_exc_new_fn) {
      void *made = sp_user_exc_new_fn(cn, argc, av);
      if (made) return sp_box_obj(made, SP_BUILTIN_EXCEPTION);
    }
    sp_dyn_new_arity(argc, 1);
    const char *msg = sp_str_empty;
    if (argc == 1 && av[0].tag != SP_TAG_NIL)
      msg = sp_exc_msg_given(sp_poly_to_s(av[0]));
    return sp_box_obj(sp_exc_new(cn, msg), SP_BUILTIN_EXCEPTION);
  }
  /* the builtin classes whose instances the runtime builds from no more than
     an Integer, each as its static `K.new(...)` builds it */
  if (cn && !strcmp(cn, "Range")) {
    sp_arity_check(argc, 2, 3, NULL);
    return sp_cold_range_new(av[0], av[1], argc == 3 && sp_poly_truthy(av[2]));
  }
  if (cn && !strcmp(cn, "Time")) return sp_box_obj(sp_time_new_list(argc, av), SP_BUILTIN_TIME);
  if (cn && !strcmp(cn, "Enumerator")) {
    sp_dyn_new_arity(argc, 1);
    if (!blk) sp_raise_cls("ArgumentError", "tried to create Proc object without a block");
    sp_Enumerator *e = sp_Enumerator_new_gen(sp_enum_proc_gen, blk, argc ? av[0] : sp_box_nil());
    return sp_box_obj(sp_enum_mark_pair(e), SP_BUILTIN_ENUMERATOR);
  }
  if (cn && !strcmp(cn, "Proc")) {
    sp_dyn_new_arity(argc, 0);
    if (!blk) sp_raise_cls("ArgumentError", "tried to create Proc object without a block");
    return sp_box_proc(blk);
  }
  if (cn && !strncmp(cn, "Thread::", 8)) cn += 8;
  if (cn && !strcmp(cn, "Random")) {
    sp_dyn_new_arity(argc, 1);
    if (argc == 0) return sp_box_obj(sp_Random_new_auto(), SP_BUILTIN_RANDOM);
    sp_RbVal s = av[0];
    if (s.tag == SP_TAG_FLT) return sp_box_obj(sp_Random_new_float(s.v.f), SP_BUILTIN_RANDOM);
    if (s.tag == SP_TAG_BIGINT) return sp_box_obj(sp_Random_new(sp_bigint_to_int((sp_Bigint *)s.v.p)), SP_BUILTIN_RANDOM);
    return sp_box_obj(sp_Random_new(sp_class_value_new_int_arg(s)), SP_BUILTIN_RANDOM);
  }
  if (cn && !strcmp(cn, "BasicObject")) {
    sp_dyn_new_arity(argc, 0);
    return sp_box_obj(sp_Object_new(), SP_BUILTIN_BASIC_OBJECT);
  }
  if (cn && !strcmp(cn, "Queue")) {
    sp_dyn_new_arity(argc, 1);
    sp_queue *q = sp_Queue_new(); SP_GC_ROOT(q);
    if (argc == 1) {
      sp_PolyArray *items = sp_poly_to_a_arr_as(av[0], "to_a", 1); SP_GC_ROOT(items);
      for (sp_int i = 0; i < sp_PolyArray_length(items); i++) sp_Queue_push(q, sp_PolyArray_get(items, i));
    }
    return sp_box_obj(q, SP_BUILTIN_QUEUE);
  }
  if (cn && !strcmp(cn, "SizedQueue")) {
    sp_arity_check(argc, 1, 1, NULL);
    return sp_box_obj(sp_SizedQueue_new(sp_class_value_new_int_arg(av[0])), SP_BUILTIN_QUEUE);
  }
  if (cn && !strcmp(cn, "Mutex")) {
    sp_dyn_new_arity(argc, 0);
    return sp_box_obj(sp_Mutex_new(), SP_BUILTIN_MUTEX);
  }
  if (cn && !strcmp(cn, "ConditionVariable")) {
    sp_dyn_new_arity(argc, 0);
    return sp_box_obj(sp_CondVar_new(), SP_BUILTIN_CONDVAR);
  }
  sp_raise_nomethod(sp_nomethod_msg("new", cls));
  return sp_box_nil();
}

sp_StrStrHash *sp_env_update_v(sp_RbVal hv, int replace) {
  SP_GC_ROOT_RBVAL(hv);
  sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(hv);
  if (!h) sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Hash", sp_convert_src_name(hv)));
  SP_GC_ROOT(h);
  for (sp_int i = 0; i < h->len; i++) {
    sp_RbVal k = h->keys[h->order[i]], v = h->vals[h->order[i]];


    if (!sp_rbval_is_string(k)) sp_raise_no_str_conversion(k);
    if (!sp_rbval_is_string(v) && v.tag != SP_TAG_NIL) sp_raise_no_str_conversion(v);
    sp_env_chk(sp_rbval_string_bytes(k), 0);
    if (sp_rbval_is_string(v)) setenv(sp_rbval_string_bytes(k), sp_env_chk(sp_rbval_string_bytes(v), 1), 1); else unsetenv(sp_rbval_string_bytes(k));
  }
  sp_StrStrHash *env = sp_env_to_h();
  if (replace) {
    SP_GC_ROOT(env);
    for (sp_int i = 0; i < env->len; i++)
      if (!sp_PolyPolyHash_has_key(h, sp_box_str_new(env->order[i]))) unsetenv(env->order[i]);
    env = sp_env_to_h();
  }
  return env;
}

sp_StrStrHash *sp_env_update_v_blk(sp_RbVal hv, sp_Proc *p) {
  SP_GC_ROOT_RBVAL(hv); SP_GC_ROOT(p);
  sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(hv);
  if (!h) sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Hash", sp_convert_src_name(hv)));
  SP_GC_ROOT(h);
  for (sp_int i = 0; i < h->len; i++) {
    sp_RbVal k = h->keys[h->order[i]], v = h->vals[h->order[i]];
    SP_GC_ROOT_RBVAL(k); SP_GC_ROOT_RBVAL(v);
    if (!sp_rbval_is_string(k)) sp_raise_no_str_conversion(k);
    const char *ov = getenv(sp_env_chk(sp_rbval_string_bytes(k), 0));
    if (ov && p) {
      const char *ovh = sp_str_dup_external(ov);  /* environ may move */
      ((unsigned char *)ovh)[-1] = 0xfa;
      SP_GC_ROOT_STR(ovh);
      sp_RbVal old = sp_box_str_new(ovh); SP_GC_ROOT_RBVAL(old);
      _sp_proc_poly_args[0] = k;
      _sp_proc_poly_args[1] = old;
      _sp_proc_poly_args[2] = v;
      sp_int slots[16] = { (sp_int)(uintptr_t)sp_rbval_string_bytes(k),
                            (sp_int)(uintptr_t)sp_rbval_string_bytes(old),
                            v.tag == SP_TAG_OBJ ? (sp_int)(uintptr_t)v.v.p : sp_poly_slot_arg(v) };
      _sp_proc_poly_ret = sp_box_nil();
      sp_proc_call(p, 3, slots);
      v = _sp_proc_poly_ret;
    }

    if (!sp_rbval_is_string(v) && v.tag != SP_TAG_NIL) sp_raise_no_str_conversion(v);
    if (sp_rbval_is_string(v)) setenv(sp_rbval_string_bytes(k), sp_env_chk(sp_rbval_string_bytes(v), 1), 1); else unsetenv(sp_rbval_string_bytes(k));
  }
  return sp_env_to_h();
}

sp_RbVal sp_fiber_storage_copy_hash(sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  if (v.cls_id == SP_BUILTIN_SYM_POLY_HASH) {
    sp_SymPolyHash *src = v.v.p;
    sp_SymPolyHash *dst = sp_SymPolyHash_new();
    SP_GC_ROOT(dst);
    for (sp_int i = 0; i < src->len; i++)
      sp_SymPolyHash_set(dst, src->order[i], sp_SymPolyHash_get(src, src->order[i]));
    sp_gc_wb(dst);
    dst->default_v = src->default_v;
    dst->dproc = src->dproc;
    dst->dproc_self = src->dproc_self;
    dst->ident = src->ident;
    return sp_box_obj(dst, SP_BUILTIN_SYM_POLY_HASH);
  }
  if (v.cls_id == SP_BUILTIN_POLY_POLY_HASH) return sp_poly_dup(v, 0);
  /* Validation leaves a String-keyed source empty. Its Ruby Proc accepts
     Symbol keys too, and must receive the new store rather than its source. */
  if (v.cls_id == SP_BUILTIN_STR_POLY_HASH) {
    sp_StrPolyHash *src = v.v.p;
    if (src->dproc && sp_hash_default_is_proc(src->dproc_self))
      return sp_box_obj(sp_PolyPolyHash_new_dproc(sp_dyn_hash_dproc, src->dproc_self),
                        SP_BUILTIN_POLY_POLY_HASH);
  }
  /* An empty String/Integer-keyed Hash must accept future Symbol writes. */
  return sp_box_obj(sp_poly_hash_merge(v, sp_box_nil()), SP_BUILTIN_POLY_POLY_HASH);
}

void sp_Fiber_storage_replace(sp_Fiber *f, sp_RbVal v) {
  SP_GC_ROOT(f);
  SP_GC_ROOT_RBVAL(v);
  if (v.tag == SP_TAG_NIL) { sp_Fiber_storage_clear(f); return; }
  if (!(v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id)))
    sp_raise_cls("TypeError", "storage must be a hash");
  sp_PolyArray *keys = sp_poly_keys(v);
  SP_GC_ROOT(keys);
  sp_PolyArray *vals = sp_poly_values(v);
  SP_GC_ROOT(vals);
  for (sp_int i = 0; i < keys->len; i++) {
    sp_RbVal k = sp_PolyArray_get(keys, i);
    if (k.tag != SP_TAG_SYM)
      sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Symbol)", sp_poly_class_name(k)));
  }
  int has_proc;
  sp_RbVal def = sp_marv_hash_default(v, &has_proc);
  if (has_proc || def.tag != SP_TAG_NIL) {
    sp_RbVal copy = sp_fiber_storage_copy_hash(v);
    sp_Fiber_storage_from_hash(f, copy, &sp_fiber_storage_hash_ops);
    return;
  }
  sp_Fiber_storage_empty(f);
  for (sp_int i = 0; i < keys->len; i++)
    sp_Fiber_storage_put(f, (sp_sym)sp_PolyArray_get(keys, i).v.i, sp_PolyArray_get(vals, i));
}

/* --- Cold runtime helpers wave 4 moved from lib/spinel_rt.h --- */

sp_int sp_String_setbyte(sp_String *s, sp_int i, sp_int v) {
  char *d = s->data;
  sp_int n = s->len, j = i < 0 ? i + n : i;
  if (SP_LIKELY(((const unsigned char *)d)[-1] == 0xfd && j >= 0 && j < n)) {
    sp_str_hdr *h = (sp_str_hdr *)sp_fd_base(d);
    d[j] = (char)(v & 0xff);
    sp_str_hash_word_store(h, 0);
    if ((sp_str_hdr_size_load(h) & SP_STR_SIZE_ASCII7) && (unsigned char)v < 0x80) {
      sp_str_fd_gen_bump(h);
    } else {
      sp_str_fd_publish_flags(h, 0);
      sp_str_lcache_drop_only(d);
    }
    return v;
  }
  const char *q = sp_str_setbyte_cow(d, i, v);
  if (q != d) sp_String_set_bin(s, q);
  return v;
}

sp_int sp_int_clamp_range_ck(sp_int v, sp_Range r) {
  /* a Float end: exclusive cannot clamp, and clamping to it answers the Float */
  if (SP_UNLIKELY(r.fe)) {
    if (r.fe == 2) sp_raise_cls("ArgumentError", "cannot clamp with an exclusive range");
    if (r.fend != r.fend) sp_raise_cls("ArgumentError", "comparison of Integer with NaN failed");
    if ((sp_float)v > r.fend) sp_range_fend_unsupported("Integer#clamp");
  }
  if (!r.fe && r.excl && r.noend == 0)
    sp_raise_cls("ArgumentError", "cannot clamp with an exclusive range");
  /* Reaching here with excl means r.last is the INTPTR_MAX endless sentinel
     (a real exclusive end raised above); pass it through unchanged -- it means
     "no upper bound", which sp_int_clamp_ck handles, not INTPTR_MAX-1. */
  return sp_int_clamp_ck(v, r.first, r.last);
}

const char *sp_File_gets(sp_File *f) {
  return sp_File_gets_sep(f, sp_rs_set ? sp_rs : SPL("\n"), 0, 0);
}

const char *sp_File_pread(sp_File *f, sp_int len, sp_int off) {
  SP_GC_ROOT(f);   /* `File.new(path).pread(n, off)` holds the handle nowhere else */
  sp_pread_check(f, len, 0);
  if (len < 0) len = 0;
  char *buf = (char *)sp_str_alloc((size_t)len);
  ssize_t got = len ? pread(fileno(f->fp), buf, (size_t)len, (off_t)off) : 0;
  if (got < 0) sp_io_raise_path_errno(f, "rb_io_pread");
  if (got == 0 && len > 0) sp_raise_cls("EOFError", "end of file reached");
  buf[got] = '\0';
  sp_str_set_len(buf, (size_t)got);
  sp_str_mark_binary(buf);   /* pread answers ASCII-8BIT, as CRuby */
  return buf;
}

const char *sp_File_pread_or_nil(sp_File *f, sp_int len, sp_int off) {
  SP_GC_ROOT(f);   /* `File.new(path).pread(n, off, buf)` holds the handle nowhere else */
  sp_pread_check(f, len, 1);
  if (len < 0) len = 0;
  char *buf = (char *)sp_str_alloc((size_t)len);
  ssize_t got = pread(fileno(f->fp), buf, (size_t)len, (off_t)off);
  if (got < 0) sp_io_raise_path_errno(f, "rb_io_pread");
  if (got == 0 && len > 0) return NULL;
  buf[got] = '\0';
  sp_str_set_len(buf, (size_t)got);
  sp_str_mark_binary(buf);
  return buf;
}

const char *sp_File_read(sp_File *f) {
  SP_GC_ROOT(f);   /* `IO.for_fd(fd).read` holds the handle nowhere else */
  sp_io_check_readable(f);
  if (SP_ATOMIC_LOAD(&f->timeout, __ATOMIC_ACQUIRE)) return sp_File_read_timed(f, -1);
  if (!sp_io_wait_readable(f)) {   /* nothing came in the terminal's VTIME: "", as at the end */
    char *r = sp_str_alloc(0); r[0] = 0; sp_str_set_len(r, 0);
    if (sp_File_reads_binary(f)) sp_str_mark_binary(r);
    return r;
  }
  /* A handle whose read can block fills to EOF through the parking slurp: the
     plain one asks fread for a whole buffer and sits in the kernel between a
     pipe writer's chunks, holding the OS worker (#4307). */
  /* A read with no length carries the handle's own encoding, so a binary
     handle answers ASCII-8BIT (CRuby); a text one stays on the text side.
     This is the one read whose answer depends on the mode -- read(n), pread
     and readpartial are BINARY whatever the handle was opened as. */
  int e = 0;
  const char *r = (f->own_buf || f->park == 2) ? sp_slurp_stream_parked(f) : sp_slurp_stream_err(f->fp, &e);
  if (e) { errno = e; sp_file_raise_errno("io_fread", f->path); }
  if (r && sp_File_reads_binary(f)) sp_str_mark_binary((char *)r);
  return r;
}

const char *sp_File_read_n(sp_File *f, sp_int n) {
  SP_GC_ROOT(f);   /* `File.new(path).read(n)` holds the handle nowhere else */
  /* a negative length is CRuby's ArgumentError, checked before the stream */
  if (n < 0) sp_raise_cls("ArgumentError", sp_sprintf("negative length %lld given", (long long)n));
  sp_io_check_readable(f);
  if (n == 0) return sp_str_empty_binary();
  if (SP_ATOMIC_LOAD(&f->timeout, __ATOMIC_ACQUIRE)) return sp_File_read_timed(f, n);
  if (!sp_io_wait_readable(f)) return NULL;
  char *r = sp_str_alloc((size_t)n);
  size_t got;
  if (f->own_buf) {   /* reads straight into r, and can park with it */
    SP_GC_ROOT_STR(r);
    got = sp_io_rbuf_read_into(f, r, (size_t)n);
  }
  else got = sp_io_fread(f, r, (size_t)n);
  if (got == 0) return NULL;
  /* record the byte count read: without it an embedded NUL truncated every
     later length/slice, which read the bytes back through strlen (#3540) */
  if ((sp_int)got == n) { r[got] = 0; sp_str_set_len(r, got); sp_str_mark_binary(r); return r; }
  /* The short read copies into a right-sized string, and that allocation can
     collect -- with the bytes just read held by nothing but this C local. On a
     small read the collector never fires and it looked fine for years; asking
     for 5 MB and getting 1 MB freed the source and the copy read unmapped
     pages. Found compiling the Doom gem, whose WAD reader reads a lump by
     offset and runs past the end of the file. */
  SP_GC_ROOT_STR(r);
  char *s = sp_str_alloc(got);
  memcpy(s, r, got);
  s[got] = 0;
  sp_str_set_len(s, got);
  sp_str_mark_binary(s);
  return s;
}

uint32_t sp_re_opts_from_str(const char *s) {
  uint32_t f = 0;
  if (!s) return 0u;
  for (const char *p = s; *p; p++) {
    switch (*p) {
    case 'm': f |= 4u; break;   /* the PUBLIC bits, translated below */
    case 'i': f |= 1u; break;
    case 'x': f |= 2u; break;
    default:
      sp_raise_cls("ArgumentError",
                   sp_sprintf("unknown regexp option: %c", *p));
    }
  }
  return sp_re_opts_to_flags((sp_int)f);
}

int64_t sp_time_zone_val_off(sp_RbVal z, int *is_utc_out) {
  *is_utc_out = 0;
  int64_t off = 0;
  if (sp_rbval_is_string(z)) return sp_time_zone_arg_off(sp_rbval_string_bytes(z), is_utc_out);
  if (z.tag == SP_TAG_INT) off = z.v.i;
  else if (z.tag == SP_TAG_BIGINT) sp_raise_cls("ArgumentError", "utc_offset out of range");
  else if (z.tag == SP_TAG_FLT || (z.tag == SP_TAG_OBJ && z.cls_id == SP_BUILTIN_RATIONAL && z.v.p)) {
    double f; int whole;
    if (z.tag == SP_TAG_FLT) { f = z.v.f; whole = f == floor(f); }
    else {
      sp_Rational q = *(sp_Rational *)z.v.p;
      f = (double)q.num / (double)q.den; whole = q.den == 1;
    }
    if (!(fabs(f) < 86400.0)) sp_raise_cls("ArgumentError", "utc_offset out of range");
    if (!whole) sp_raise_cls("NotImplementedError", "a utc_offset of a fraction of a second is not supported");
    off = (int64_t)f;
  }
  else sp_raise_cls("TypeError", sp_sprintf("can't convert %s into an exact number", sp_poly_class_name(z)));
  if (off <= -86400 || off >= 86400) sp_raise_cls("ArgumentError", "utc_offset out of range");
  return off;
}

sp_Complex sp_complex_convert2(sp_Complex a, int a_cplx, sp_Complex b, int b_cplx) {
  sp_cplx_part ar = sp_cplx_part_new(sp_complex_re_f(a), sp_complex_re_is_f(a)), ai = sp_cplx_part_new(sp_complex_im_f(a), sp_complex_im_is_f(a));
  sp_cplx_part br = sp_cplx_part_new(sp_complex_re_f(b), sp_complex_re_is_f(b)), bi = sp_cplx_part_new(sp_complex_im_f(b), sp_complex_im_is_f(b));
  sp_cplx_part rr, ri;
  /* a Complex with an exact-zero imaginary part is its real part */
  if (a_cplx && sp_cplx_part_izero(ai)) a_cplx = 0;
  if (b_cplx && sp_cplx_part_izero(bi)) b_cplx = 0;
  if (!a_cplx) ai = sp_cplx_part_new(0, 0);
  if (!b_cplx) bi = sp_cplx_part_new(0, 0);
  /* a Complex a with b an exact zero (a Complex b equal to 0 too) is a */
  if (a_cplx && (b_cplx ? (sp_complex_re_f(b) == 0 && sp_complex_im_f(b) == 0) : sp_cplx_part_izero(br))) return a;
  if ((a_cplx && ai.v != 0) || (b_cplx && bi.v != 0)) {
    /* a + b*i, b*i being comp_mul(b.re, b.im, 0, 1) */
    sp_cplx_part zero = sp_cplx_part_new(0, 0), one = sp_cplx_part_new(1, 0);
    sp_cplx_part mr = sp_cplx_part_sub(sp_cplx_part_safe_mul(br, zero), sp_cplx_part_safe_mul(bi, one));
    sp_cplx_part mi = sp_cplx_part_add(sp_cplx_part_safe_mul(br, one), sp_cplx_part_safe_mul(bi, zero));
    rr = sp_cplx_part_add(ar, mr);
    ri = sp_cplx_part_add(ai, mi);
  }
  else { rr = ar; ri = br; }   /* both real: Complex(a.real, b.real) */
  return sp_complex_new(rr.v, ri.v, (rr.f ? SP_CPLX_RE_F : 0) | (ri.f ? SP_CPLX_IM_F : 0));
}

/* See spinel_rt.h. (The bridge roots the object across its method; the
   answer is read before anything else allocates.) */
sp_RbVal sp_kernel_rational_obj_v(sp_RbVal v, int mode, int *had) {
  sp_RbVal a = sp_box_nil();
  int soft = mode == 2, r;
  *had = 0;
  if (!v.v.p) return a;
  if ((r = sp_obj_conv(v, 8, soft, &a)) != 0) {
    *had = 1;
    if (r == 1 && ((sp_poly_is_rational(a) && a.v.p) || sp_poly_is_brat(a))) return a;
    if (soft) { *had = 2; return sp_box_nil(); }
    /* (the two-argument form's #to_r answering nil is no conversion, and
       CRuby then calls no #to_int either) */
    if (mode == 1 && a.tag == SP_TAG_NIL) sp_raise_cls("TypeError", "not an integer");
    const char *cn = sp_poly_class_name(v);
    sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Rational (%s#to_r gives %s)", cn, cn, sp_poly_class_name(a)));
  }
  /* (a #to_int that raises is no conversion: CRuby calls it protected and
     raises its own TypeError) */
  if ((r = sp_obj_conv(v, 0, 1, &a)) != 0) {
    *had = 1;
    if (r == 1 && sp_obj_conv_is_integer(a)) return a;
    if (soft) { *had = 2; return sp_box_nil(); }
    if (mode == 1) sp_raise_cls("TypeError", "not an integer");
    sp_raise_cls("TypeError", sp_sprintf("can't convert %s into Rational", sp_poly_class_name(v)));
  }
  return a;
}
sp_Rational sp_kernel_rational_obj(sp_RbVal v, int mode, int *had) {
  sp_RbVal a = sp_kernel_rational_obj_v(v, mode, had);
  if (*had != 1) return sp_rational_new(0, 1);
  if (a.tag == SP_TAG_INT) return sp_rational_new(a.v.i, 1);
  if (sp_poly_is_rational(a)) return *(sp_Rational *)a.v.p;
  /* (a Bignum or a big Rational, where the call is typed the small one) */
  sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
  return sp_rational_new(0, 1);
}
sp_RbVal sp_kernel_rational_obj_step(sp_RbVal v, int step) {
  sp_RbVal a = sp_box_nil();
  if (!sp_poly_is_user_obj(v) || !v.v.p) return v;
  int has_r = sp_obj_conv_fn && sp_obj_conv_fn((int)v.cls_id, v.v.p, 8, NULL);
  if (step == 0) {
    if (!has_r && sp_obj_conv(v, 0, 1, &a) == 1 && sp_obj_conv_is_integer(a)) return a;
    return v;
  }
  if (!has_r || sp_obj_conv(v, 8, 0, &a) != 1) return v;
  if ((sp_poly_is_rational(a) && a.v.p) || sp_poly_is_brat(a)) return a;
  if (a.tag == SP_TAG_NIL) return v;
  const char *cn = sp_poly_class_name(v);
  sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Rational (%s#to_r gives %s)", cn, cn, sp_poly_class_name(a)));
  return v;
}

sp_Rational sp_poly_kernel_rational(sp_RbVal v) {
  if (sp_poly_is_rational(v) && v.v.p) return *(sp_Rational *)v.v.p;
  if (v.tag == SP_TAG_FLT) return sp_float_to_rational(v.v.f);
  if (sp_rbval_is_string(v)) return sp_str_to_r(sp_rbval_string_bytes(v) ? sp_rbval_string_bytes(v) : sp_str_empty);
  /* a boxed Complex is its #to_r, where it read as the integer 0 */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX && v.v.p)
    return sp_complex_to_r(*(sp_Complex *)v.v.p);
  /* An sp_Rational is a pair of sp_ints and cannot hold a big one, so a
     Bignum operand read through here was truncated to its low word:
     `Rational([2**70, nil][0], 1)` answered (0/1), where the same call with
     the literal builds the big Rational exactly. Say so instead. Answering
     it needs the call to type itself poly, which the return-type derivation
     refuses to widen to (g_ret_no_new_poly) -- see #2024. */
  if (v.tag == SP_TAG_BIGINT ||
      (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_BIG_RATIONAL))
    sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
  return sp_rational_new(sp_poly_to_i(v), 1);
}

sp_int sp_poly_object_id(sp_RbVal v) {
  switch (v.tag) {
    case SP_TAG_INT: return (sp_int)(2 * (uintptr_t)v.v.i + 1);   /* (unsigned: an Integer past half the range wraps, as the typed arm does) */
    case SP_TAG_SYM: return SP_SYM_OBJECT_ID(v.v.i);
    case SP_TAG_BOOL: return v.v.i ? SP_TRUE_OBJECT_ID : SP_FALSE_OBJECT_ID;
    case SP_TAG_NIL: return SP_NIL_OBJECT_ID;
    case SP_TAG_FLT: return sp_rbval_hash_key(v);
    /* (a class value's identity is its id or its name's bytes, not an
       object's address: taken whole, as the typed arm takes it, so that
       two classes stay apart on a 32-bit word) */
    case SP_TAG_CLASS: return (sp_int)(uintptr_t)sp_poly_identity_ptr(v);
    default: return sp_identity_object_id(sp_poly_identity_ptr(v));
  }
}

int sp_user_display_box(sp_RbVal v, int inspect, sp_RbVal *r) {
  if (v.tag == SP_TAG_CLASS && v.cls_id != SP_CLASS_BY_NAME) {
    sp_RbVal (*fn)(sp_Class, int *) = inspect ? sp_class_user_inspect_fn : sp_class_user_to_s_fn;
    if (fn) {
      int found;
      *r = fn((sp_Class){v.v.i, NULL}, &found);
      return found;
    }
  }
  if (v.tag == SP_TAG_OBJ && v.v.p) {
    int k = v.cls_id >= 0 ? v.cls_id : sp_bsub_cls_fn ? sp_bsub_cls_fn(v) : -1;
    sp_RbVal (*fn)(int, void *, int *) = inspect ? sp_obj_inspect_fn : sp_obj_to_s_fn;
    if (k >= 0 && fn) {
      int found;
      SP_GC_ROOT_RBVAL(v);
      *r = fn(k, v.v.p, &found);
      return found;
    }
  }
  return 0;
}

sp_int sp_poly_slot_i(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0) return 0;
  /* nor is a String: to_i raises past the Integer word (#9941), and a block
     handed a boxed String of a hundred digits raised before it ran (#10462) */
  if (sp_rbval_is_string(v)) {
    const char *bytes = sp_rbval_string_bytes(v);
    return (sp_int)strtoll(bytes ? bytes : sp_str_empty, NULL, 10);
  }
  /* nor is a Bignum past the word: a 32-bit sp_int raised RangeError for a
     53-bit id handed to a block whose parameter reads the boxed side */
  if (v.tag == SP_TAG_BIGINT) return (sp_int)sp_bigint_to_int((sp_Bigint *)v.v.p);
  return sp_poly_to_i(v);
}

sp_RbVal sp_env_store_arg(sp_RbVal value) {
  if (sp_strface_b_box(value)) return value;
  if (value.tag == SP_TAG_OBJ && value.cls_id >= 0 && value.v.p && sp_obj_to_str_fn) {
    int found;
    sp_RbVal text = sp_obj_to_str_fn((int)value.cls_id, value.v.p, &found);
    if (found) {
      if (text.tag != SP_TAG_NIL) return text;
      const char *name = sp_poly_class_name(value);
      sp_raise_cls("TypeError", sp_sprintf("can't convert %s to String (%s#to_str gives NilClass)", name, name));
    }
    sp_raise_no_str_conversion(value);
  }
  if (value.tag == SP_TAG_ENCODING || value.tag == SP_TAG_CLASS) sp_raise_no_str_conversion(value);
  (void)sp_poly_arg_str_chk_slow(value);
  return sp_box_nil();
}

sp_RbVal sp_env_aset(sp_RbVal key, sp_RbVal value, int assignment) {
  SP_GC_ROOT_RBVAL(key);
  SP_GC_ROOT_RBVAL(value);
  sp_RbVal name = sp_env_store_arg(key);
  SP_GC_ROOT_RBVAL(name);
  sp_RbVal text = value.tag == SP_TAG_NIL ? value : sp_env_store_arg(value);
  const char *bytes = sp_env_chk(sp_strface_b_box(name), 0);
  if (text.tag == SP_TAG_NIL) {
    unsetenv(bytes);
    return text;
  }
  const char *stored = sp_env_chk(sp_strface_b_box(text), 1);
  if (setenv(bytes, stored, 1) != 0) {
    int err = errno;
    sp_raise_cls(sp_errno_class_name(err), sp_sprintf("%s - setenv(%s)", strerror(err), bytes));
  }
  return assignment ? value : text;
}

sp_RbVal sp_system_arg_box(sp_RbVal v) {
  if (!sp_rbval_is_string(v)) {
    if (v.tag == SP_TAG_OBJ && v.cls_id >= 0)
      v = sp_box_obj(sp_poly_arg_str_obj(v), SP_BUILTIN_STRBUF);
    else v = sp_box_str_new(sp_poly_arg_str_chk_slow(v));
  }
  SP_GC_ROOT_RBVAL(v);
  const char *s = sp_rbval_string_bytes(v);
  if (s && memchr(s, 0, sp_str_byte_len(s)))
    sp_raise_cls("ArgumentError", SPL("string contains null byte"));
  if (!s || sp_String_is_frozen(v.v.p)) return v;
  /* Later conversions can modify the source String. The child gets these
     validated bytes, as they were when this argument was converted. */
  return SP_SEBOX(sp_String_new_unfrozen(s));
}

mrb_regexp_pattern *sp_re_union_boxed(sp_RbVal v) {
  if (!(v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id))) return sp_re_union_one(v);
  SP_GC_ROOT_RBVAL(v);
  sp_PolyArray *a = sp_poly_to_poly_array(v); SP_GC_ROOT(a);
  if (a->len == 0) return re_compile("(?!)", 4, 0);
  if (a->len == 1) return sp_re_union_one(sp_PolyArray_get(a, 0));
  const char *s = NULL; SP_GC_ROOT_STR(s);
  uint32_t flags = 0;
  for (sp_int i = 0; i < a->len; i++) {
    const char *part = sp_re_union_operand_f(sp_PolyArray_get(a, i), &flags);
    s = i == 0 ? part : sp_re_alt_join(s, part);
  }
  return re_compile(s, (int64_t)sp_str_byte_len(s), flags);
}

sp_float sp_poly_to_f_meth(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return 0.0;
  if (sp_rbval_is_string(v)) {
    const char *bytes = sp_rbval_string_bytes(v);
    return sp_str_to_f_cruby(bytes ? bytes : sp_str_empty);
  }
  if (v.tag == SP_TAG_FLT || v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT ||
      (v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_RATIONAL || v.cls_id == SP_BUILTIN_BIG_RATIONAL ||
                               v.cls_id == SP_BUILTIN_TIME || v.cls_id == SP_BUILTIN_COMPLEX)))
    return sp_poly_to_f(v);
  sp_raise_nomethod(sp_nomethod_msg("to_f", v));
  return 0.0;
}

sp_RbVal sp_rand_range_v(sp_Random *g, sp_Range r, int kernel) {
  if (!r.fe && (r.nobeg || r.noend))
    sp_raise_cls("Errno::EDOM", "Numerical argument out of domain");
  if (r.fe) {
    if (r.nobeg || !isfinite(r.fend))
      sp_raise_cls("Errno::EDOM", "Numerical argument out of domain");
    if ((sp_float)r.first > r.fend || (r.fe == 2 && (sp_float)r.first == r.fend))
      return sp_rand_empty(sp_range_inspect(r), kernel);
    return sp_box_float(sp_Random_rand_float_range_excl(g, (sp_float)r.first, r.fend, r.fe == 2));
  }
  sp_int out;
  if (!sp_Random_try_rand_range(g, r, &out)) return sp_rand_empty(sp_range_inspect(r), kernel);
  return sp_box_int(out);
}

int sp_bsearch_answer(sp_RbVal r, int *smaller, int *sat) {
  *sat = 0;
  if (r.tag == SP_TAG_INT) { if (r.v.i == 0) return 1; *smaller = r.v.i < 0; }
  else if (r.tag == SP_TAG_BOOL && r.v.b) { *sat = 1; *smaller = 1; }
  else if (r.tag == SP_TAG_NIL || r.tag == SP_TAG_BOOL) *smaller = 0;
  else if (r.tag == SP_TAG_FLT) {
    /* NaN <=> 0 is nil, which rb_cmpint refuses */
    if (isnan(r.v.f)) sp_raise_cls("ArgumentError", SPL("comparison of Float with 0 failed"));
    if (r.v.f == 0.0) return 1;
    *smaller = r.v.f < 0.0;
  }
  /* a Bignum or a Rational is a number as an Integer is */
  else if (r.tag == SP_TAG_BIGINT || sp_poly_is_rat_kind(r)) {
    if (sp_poly_zero_p(r)) return 1;
    *smaller = sp_poly_negative_p(r);
  }
  else sp_raise_cls("TypeError", sp_sprintf(SPL("wrong argument type %s (must be numeric, true, false or nil)"),
                                            sp_poly_class_name(r)));
  return 0;
}

sp_Time *sp_time_civil_list(sp_PolyArray *a, int is_utc) {
  SP_GC_ROOT(a);
  sp_int n = a->len;
  if (n != 10) sp_arity_check(n, 1, 8, NULL);
  int64_t f[6] = {0, 1, 1, 0, 0, 0};
  int32_t ns = 0;
  for (int i = 0; i < 6; i++) {
    sp_int k = n == 10 ? 5 - i : i;
    if (k < n) f[i] = sp_time_list_field(a->data[k], i, &ns);
  }
  sp_Time *t = is_utc ? sp_time_new_utc(f[0], f[1], f[2], f[3], f[4], f[5])
                      : sp_time_new(f[0], f[1], f[2], f[3], f[4], f[5]);
  SP_GC_ROOT(t);
  t->tv_nsec = ns;
  /* with eight, the seventh is ignored along with the eighth */
  if (n == 7 && a->data[6].tag != SP_TAG_NIL)
    t = sp_time_with_usec_f(t, sp_poly_to_f_with_rational(a->data[6]));
  return t;
}

sp_float sp_num_to_f(sp_RbVal v) {
  if (v.tag == SP_TAG_FLT) return v.v.f;
  if (v.tag == SP_TAG_INT) return (sp_float)v.v.i;
  if (v.tag == SP_TAG_BIGINT) return sp_bigint_to_double((sp_Bigint *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RATIONAL && v.v.p)
    return sp_rational_to_f(*(sp_Rational *)v.v.p);
  /* a Numeric of the program's own converts through its #to_f */
  { sp_float f; if (sp_poly_numeric_obj_f(v, &f)) return f; }
  const char *w = v.tag == SP_TAG_NIL ? "nil"
                : v.tag == SP_TAG_BOOL ? (v.v.b ? "true" : "false")
                : sp_poly_class_name(v);
  sp_raise_cls("TypeError", sp_sprintf("can't convert %s into Float", w));
  return 0.0;
}

sp_RbVal sp_poly_to_i_meth_v(sp_RbVal v) {
  /* true, false, a Symbol, an Array, a Hash and a Range have no #to_i, as
     the sp_int form (sp_poly_to_i_meth) already says; this boxed form
     answered 1 for true (#promote) */
  if (v.tag == SP_TAG_BOOL || v.tag == SP_TAG_SYM ||
      (v.tag == SP_TAG_OBJ && (sp_poly_is_array_kind(v.cls_id) || sp_poly_is_hash_kind(v.cls_id) ||
                               v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_FLOAT_RANGE ||
                               v.cls_id == SP_BUILTIN_STR_RANGE)))
    sp_raise_nomethod(sp_nomethod_msg("to_i", v));
  if (v.tag == SP_TAG_BIGINT || v.tag == SP_TAG_INT) return v;
  /* a String past sp_int is a Bignum, which this slot holds */
  if (sp_rbval_is_string(v)) return sp_str_to_i_promote(sp_rbval_string_bytes(v), -1, 0);
  if (v.tag == SP_TAG_FLT) { sp_poly_flo_domain_ck(v.v.f); return sp_box_f_to_int(v.v.f); }
  /* a Bignum-numerator Rational's quotient is itself a Bignum, and this slot
     holds one (#4688) */
  if (sp_poly_is_brat(v) && v.v.p)
    return sp_box_bigint(sp_brat_trunc_b((sp_BigRational *)v.v.p));
  /* the rest -- an IO's descriptor, the kinds with no #to_i -- as the
     sp_int call answers them */
  return sp_box_int(sp_poly_to_i_meth(v));
}

sp_PolyArray *sp_poly_rect(sp_RbVal v, const char *m) {
  int cx = v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX;
  if (!cx && !sp_poly_numeric_p(v) && !sp_poly_is_rat_kind(v)) sp_raise_poly_nomethod(m, v);
  /* An Integer part past 2**63 boxes as a new Bignum, which only these
     slots hold: both are roots before the Array allocation can collect. */
  sp_RbVal re = v, im = sp_box_int(0);
  SP_GC_ROOT_RBVAL(re); SP_GC_ROOT_RBVAL(im);
  if (cx) {
    sp_Complex c = *(sp_Complex *)v.v.p;
    re = sp_complex_comp_v(sp_complex_re_f(c), sp_complex_re_is_f(c));
    im = sp_complex_comp_v(sp_complex_im_f(c), sp_complex_im_is_f(c));
  }
  sp_PolyArray *a = sp_PolyArray_new(); SP_GC_ROOT(a);
  sp_PolyArray_push(a, re);
  sp_PolyArray_push(a, im);
  return a;
}

const char *sp_str_byteslice_poly(sp_RbVal recv, sp_RbVal a) {
  /* The endpoints convert first: an object endpoint's to_int is the
     program's code, which may append to the receiver and retire the payload
     a byte pointer taken before it would point into; the receiver is held
     through the conversions and its bytes read after them. */
  SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(a);
  if (a.tag == SP_TAG_OBJ && a.v.p && sp_poly_is_range_kind(a.cls_id)) {
    /* the Range resolves against the length at the call, as CRuby's
       str_byte_aref reads it before rb_range_beg_len converts the ends; the
       bytes are read after */
    sp_int bl = (sp_int)sp_str_byte_len(sp_poly_recv_s(recv, "byteslice"));
    sp_Range r = sp_range_ix_poly(a);
    return sp_str_byteslice_range_len(sp_poly_recv_s(recv, "byteslice"), bl, r.first, r.last, r.excl, r.nobeg, r.noend);
  }
  sp_int i = sp_poly_arg_int_chk(a);
  return sp_str_byteslice1(sp_poly_recv_s(recv, "byteslice"), i);
}

/* String#bytesplice with an operand whose kind is known only at run time
   (a Range read out of a mixed value): v holds the argc operands boxed, run
   already. The form is chosen as CRuby's rb_str_bytesplice chooses it: two
   operands, or three whose first is no Integer, are (range, str[,
   str_range]), and anything else is (start, len, str[, str_start,
   str_len]). A range is measured against its own String, the receiver's
   before the new string converts; the bytes are spliced in place
   (sp_String_splice_bytes). */
static const char *sp_bytesplice_range_got(sp_RbVal v) {
  return v.tag == SP_TAG_NIL ? "nil" : v.tag == SP_TAG_BOOL ? (v.v.b ? "true" : "false") : sp_poly_class_name(v);
}
static int sp_bytesplice_range_p(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.v.p && sp_poly_is_range_kind(v.cls_id);
}
void sp_String_bytesplice_vals(sp_String *s, int argc, sp_RbVal *v) {
  SP_GC_ROOT(s);
  sp_int b, l, vb = 0, vl;
  const char *val;
  if (argc == 2 || (argc == 3 && v[0].tag != SP_TAG_INT && v[0].tag != SP_TAG_BIGINT)) {
    if (!sp_bytesplice_range_p(v[0]))
      sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Range)", sp_bytesplice_range_got(v[0])));
    sp_Range r = sp_range_ix_poly(v[0]);
    if (SP_UNLIKELY(!s)) sp_nil_recv("bytesplice");
    sp_range_beg_len(r, (sp_int)s->len, &b, &l);
    val = sp_poly_arg_str_chk(v[1]); SP_GC_ROOT_STR(val);
    vl = val ? (sp_int)sp_str_byte_len(val) : 0;
    if (argc == 3) {
      if (!sp_bytesplice_range_p(v[2]))
        sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Range)", sp_bytesplice_range_got(v[2])));
      sp_range_beg_len(sp_range_ix_poly(v[2]), vl, &vb, &vl);
    }
  }
  else {
    b = sp_poly_arg_int_chk(v[0]);
    l = sp_poly_arg_int_chk(v[1]);
    val = sp_poly_arg_str_chk(v[2]); SP_GC_ROOT_STR(val);
    vl = val ? (sp_int)sp_str_byte_len(val) : 0;
    if (argc == 5) { vb = sp_poly_arg_int_chk(v[3]); vl = sp_poly_arg_int_chk(v[4]); }
  }
  sp_String_splice_bytes(s, b, l, val, vb, vl, 0);
}

/* Array, Hash and Regexp.try_convert on a program object: its #to_ary,
   #to_hash or #to_regexp (public or not), reached through the generated
   bridges, as CRuby's rb_check_convert_type calls it. No such method, or
   an answer of nil, is nil; an answer of another class is CRuby's
   TypeError. */
static sp_RbVal sp_poly_try_convert_obj(sp_RbVal x, const char *cn, const char *mn, int which) {
  sp_RbVal a = sp_box_nil();
  SP_GC_ROOT_RBVAL(x);
  if (which < 0) {
    if (!sp_obj_to_ary_fn) return a;
    a = sp_obj_to_ary_fn(x);
  }
  else if (!sp_obj_conv_fn || !sp_obj_conv_fn((int)x.cls_id, x.v.p, which, &a)) return sp_box_nil();
  SP_GC_ROOT_RBVAL(a);
  if (a.tag == SP_TAG_NIL) return a;
  int ok = which < 0 ? a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id)
         : which == 5 ? a.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(a.cls_id)
         : a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_REGEX;
  if (ok) return a;
  const char *xn = sp_poly_class_name(x);
  sp_raise_cls("TypeError", sp_sprintf("can't convert %s to %s (%s#%s gives %s)", xn, cn, xn, mn, sp_poly_class_name(a)));
  return a;
}

sp_RbVal sp_poly_class_try_convert(sp_RbVal k, sp_RbVal x) {
  const char *n = sp_class_val_name(k);
  int ok;
  if (strcmp(n, "Array") == 0) ok = x.tag == SP_TAG_OBJ && sp_poly_is_array_kind(x.cls_id);
  else if (strcmp(n, "Hash") == 0) ok = x.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(x.cls_id);
  else if (strcmp(n, "String") == 0) return sp_poly_check_str_box(x);
  else if (strcmp(n, "Regexp") == 0) ok = x.tag == SP_TAG_OBJ && x.cls_id == SP_BUILTIN_REGEX;
  else if (strcmp(n, "IO") == 0) ok = x.tag == SP_TAG_OBJ && x.cls_id == SP_BUILTIN_IO;
  else if (strcmp(n, "Integer") == 0) {
    if (x.tag == SP_TAG_FLT) { sp_poly_flo_domain_ck(x.v.f); return sp_box_f_to_int(x.v.f); }
    ok = x.tag == SP_TAG_INT || x.tag == SP_TAG_BIGINT;
  }
  else return sp_raise_nomethod(sp_nomethod_msg("try_convert", k));
  if (!ok && sp_poly_is_user_obj(x) && x.v.p) {
    if (strcmp(n, "Array") == 0) return sp_poly_try_convert_obj(x, n, "to_ary", -1);
    if (strcmp(n, "Hash") == 0) return sp_poly_try_convert_obj(x, n, "to_hash", 5);
    if (strcmp(n, "Regexp") == 0) return sp_poly_try_convert_obj(x, n, "to_regexp", 7);
  }
  return ok ? x : sp_box_nil();
}

/* (an object of the program's own is no number here: its #coerce was
   asked before, by sp_poly_spaceship_body or by sp_complex_cmp_poly) */
static sp_oint sp_complex_cmp_real(sp_Complex a, sp_RbVal b) {
  if (sp_complex_im_f(a) != 0.0) return sp_oint_nil();
  sp_float bf;
  if (b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_COMPLEX && b.v.p) {
    sp_Complex z = *(sp_Complex *)b.v.p;
    if (sp_complex_im_f(z) != 0.0) return sp_oint_nil();
    bf = sp_complex_re_f(z);
  }
  else if (sp_poly_numeric_p(b) || sp_poly_is_rat_kind(b)) bf = sp_poly_to_f(b);
  else return sp_oint_nil();
  sp_bool ok = FALSE;
  sp_int r = sp_cmp_float3(sp_complex_re_f(a), bf, &ok);   /* NaN on either side: nil */
  return ok ? sp_oint_of(r) : sp_oint_nil();
}

/* the typed Complex receiver's <=>: an object of the program's own answers
   through its #coerce, as on the boxed path */
sp_RbVal sp_MatchData_aref_poly_v(sp_MatchData *m, sp_RbVal k) {
  if (m && k.tag == SP_TAG_OBJ && k.cls_id == SP_BUILTIN_RANGE && k.v.p) {
    sp_Range rg = sp_range_ix(*(sp_Range *)k.v.p);
    sp_PolyArray *r = sp_MatchData_aref_range(m, rg.first, rg.last, (int)rg.excl);
    return r ? sp_box_poly_array(r) : sp_box_nil();
  }
  return sp_box_nullable_str_new(sp_MatchData_aref_poly(m, k));
}

sp_oint sp_complex_cmp_poly(sp_Complex a, sp_RbVal b) {
  if (sp_poly_is_user_obj(b)) {
    SP_GC_ROOT_RBVAL(b);
    sp_RbVal ab = sp_box_complex(a);
    return sp_poly_spaceship(ab, b);
  }
  return sp_complex_cmp_real(a, b);
}

sp_oint sp_poly_complex_cmp(sp_RbVal a, sp_RbVal b) {
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_COMPLEX && a.v.p)
    return sp_complex_cmp_real(*(sp_Complex *)a.v.p, b);
  /* a real number against a Complex: the Complex's answer, turned around */
  if (!(b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_COMPLEX && b.v.p)) return sp_oint_nil();
  sp_oint r = sp_complex_cmp_real(*(sp_Complex *)b.v.p, a);
  return r.nil ? r : sp_oint_of(-r.v);
}

sp_oint sp_str_cmp_obj(const char *s, sp_RbVal o) {
  SP_GC_ROOT_RBVAL(o);
  sp_RbVal a = sp_box_str_new(s);
  SP_GC_ROOT_RBVAL(a);
  sp_oint r = sp_poly_spaceship(a, o);
  if (!r.nil) return r;
  if (o.tag == SP_TAG_OBJ && o.cls_id >= 0 && sp_obj_cmp_hook) {
    sp_bool ok = FALSE;
    sp_int ir = sp_obj_cmp_hook(o, a, &ok);
    if (ok) return sp_oint_of((ir < 0) - (ir > 0));
  }
  return sp_oint_nil();
}

sp_oint sp_sort_key_cmp(sp_RbVal a, sp_RbVal b) {
  sp_RbVal u;
  if ((a.tag == SP_TAG_BIGINT && !sp_sort_key_number_p(b)) ||
      (b.tag == SP_TAG_BIGINT && !sp_sort_key_number_p(a))) {
    if (sp_poly_user_cmp("<=>", a, b, &u) || sp_poly_coerce_binop("<=>", a, b, &u))
      return sp_sort_cmpint(u);
    return sp_oint_nil();
  }
  /* a class's own <=> (or a coerce) first, as sp_poly_spaceship asks it,
     but read by its sign */
  if (sp_poly_user_cmp("<=>", a, b, &u) || sp_poly_coerce_binop("<=>", a, b, &u))
    return sp_sort_cmpint(u);
  return sp_poly_spaceship_body(a, b);
}

sp_Complex sp_complex_div_poly(sp_Complex a, sp_RbVal b) {
  if (b.tag == SP_TAG_INT) return sp_complex_div_int(a, b.v.i);
  if (b.tag == SP_TAG_FLT) return sp_complex_div_real(a, b.v.f);
  if (b.tag == SP_TAG_BIGINT || sp_poly_is_rat_kind(b)) {
    if (sp_poly_zero_p(b) &&
        !(sp_complex_re_is_f(a) && sp_complex_im_is_f(a)))
      sp_raise_cls("ZeroDivisionError", "divided by 0");
    sp_Complex c = sp_complex_div_real(a, sp_poly_to_f_with_rational(b));
    return sp_complex_new(sp_complex_re_f(c), sp_complex_im_f(c),
                          (sp_complex_re_is_f(a) ? SP_CPLX_RE_F : 0) | (sp_complex_im_is_f(a) ? SP_CPLX_IM_F : 0));
  }
  return sp_complex_div_c(a, sp_poly_as_complex(b));
}

sp_RbVal sp_rat_mod_v(sp_RbVal a, sp_RbVal b, int trunc, sp_RbVal *qout) {
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  sp_Bigint *an, *ad, *bn, *bd;
  sp_poly_to_brat(a, &an, &ad); SP_GC_ROOT(an); SP_GC_ROOT(ad);
  sp_poly_to_brat(b, &bn, &bd); SP_GC_ROOT(bn); SP_GC_ROOT(bd);
  if (sp_bigint_sign(bn) == 0) sp_raise_cls("ZeroDivisionError", "divided by 0");
  sp_Bigint *x = sp_bigint_mul(an, bd); SP_GC_ROOT(x);
  sp_Bigint *y = sp_bigint_mul(bn, ad); SP_GC_ROOT(y);
  sp_Bigint *m = sp_bigint_mod(x, y); SP_GC_ROOT(m);
  if (trunc && sp_bigint_sign(m) != 0 && sp_bigint_sign(m) != sp_bigint_sign(x)) m = sp_bigint_sub(m, y);
  sp_RbVal r = sp_box_rat_exact(m, sp_bigint_mul(ad, bd)); SP_GC_ROOT_RBVAL(r);
  if (qout) *qout = sp_box_bigint(sp_bigint_div(x, y));
  return r;
}

sp_RbVal sp_poly_fdiv_v(sp_RbVal a, sp_RbVal b) {
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  { sp_RbVal _u; if (sp_poly_coerce_binop("fdiv", a, b, &_u)) return _u; }
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_COMPLEX && a.v.p) {
    sp_Complex ca = *(sp_Complex *)a.v.p;
    if (b.tag == SP_TAG_INT || b.tag == SP_TAG_FLT || b.tag == SP_TAG_BIGINT || sp_poly_is_rat_kind(b))
      return sp_box_complex(sp_complex_div_real(ca, sp_poly_to_f_with_rational(b)));
    if (b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_COMPLEX && b.v.p)
      return sp_box_complex(sp_complex_fdiv(ca, *(sp_Complex *)b.v.p));
    sp_raise_cls("TypeError", sp_sprintf("%s can't be coerced into Complex", sp_cmperr_desc(b)));
  }
  return sp_box_float(sp_poly_fdiv(a, b));
}

sp_RbVal sp_poly_polar_pi(sp_float abs, sp_float ang) {
  double fi;
  const double fr = modf(ang, &fi);
  int pos = fr == +0.5;
  if (pos || fr == -0.5) {
    if ((modf(fi / 2.0, &fi) != fr) ^ pos) abs = -abs;
    return sp_box_complex(sp_complex_new(0.0, abs, SP_CPLX_RE_F | SP_CPLX_IM_F));
  }
  if (fr == 0.0) {
    if (modf(fi / 2.0, &fi) != 0.0) abs = -abs;
    return sp_box_float(abs);
  }
  return sp_box_complex(sp_complex_new(abs * SP_COSPI(ang), abs * SP_SINPI(ang), SP_CPLX_RE_F | SP_CPLX_IM_F));
}

sp_RbVal sp_poly_arr_range(sp_RbVal recv, sp_Range r) {
  r = sp_range_ix(r);   /* an index span: each end through to_int */
  sp_int alen = sp_poly_arr_len(recv);
  sp_int first = r.first;
  if (r.nobeg) first = 0;          /* beginless */
  else if (first < 0) first += alen;
  if (first < 0 || first > alen) return sp_box_nil();   /* CRuby: out of range */
  sp_int len;
  if (r.noend) len = alen - first;         /* endless */
  else {
    sp_int last = r.last < 0 ? r.last + alen : r.last;
    len = last - first + (r.excl ? 0 : 1);
  }
  if (len < 0) len = 0;
  if (len > alen - first) len = alen - first;
  return sp_poly_slice(recv, first, len);
}

/* Array#[] with an ArithmeticSequence (`a[(1..).step(2)]`), as CRuby reads
   it (rb_arithmetic_sequence_beg_len_step, rb_ary_subseq_step): a negative
   step walks the span back from its end, and a step past 1 whose span
   leaves the array is the RangeError where a step of 1 or -1 is nil */
sp_RbVal sp_poly_arr_aseq(sp_RbVal recv, sp_RbVal idx) {
  SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(idx);
  sp_Enumerator *e = (sp_Enumerator *)idx.v.p;
  sp_int alen = sp_poly_arr_len(recv);
  sp_RbVal bv = sp_aseq_begin(e), ev = sp_aseq_end(e), sv = sp_aseq_step(e);
  SP_GC_ROOT_RBVAL(bv); SP_GC_ROOT_RBVAL(ev);
  int excl = sp_aseq_exclude_end(e);
  sp_int step = sv.tag == SP_TAG_NIL ? 1 : sp_poly_arg_int_chk(sv);
  if (step < 0) {
    if (excl && ev.tag != SP_TAG_NIL) { ev = sp_box_int(sp_poly_arg_int_chk(ev) + 1); excl = 0; }
    sp_RbVal t = bv; bv = ev; ev = t;
  }
  int strict = step < -1 || step > 1;
  sp_int beg = bv.tag == SP_TAG_NIL ? 0 : sp_poly_arg_int_chk(bv);
  sp_int end = ev.tag == SP_TAG_NIL ? -1 : sp_poly_arg_int_chk(ev);
  if (ev.tag == SP_TAG_NIL) excl = 0;
  int out = 0;
  if (beg < 0) { beg += alen; out = beg < 0; }
  if (end < 0) end += alen;
  if (!excl) end++;
  if (!out && !strict) { if (beg > alen) out = 1; else if (end > alen) end = alen; }
  sp_int len = end - beg < 0 ? 0 : end - beg;
  if (strict && (out || beg > alen || len > alen))
    sp_raise_cls("RangeError", sp_sprintf("%s out of range", sp_poly_inspect(idx)));
  if (out) return sp_box_nil();
  if (alen < beg + len) len = alen - beg;
  if (len == 0) return sp_poly_slice(recv, beg, 0);
  if (step == 0) sp_raise_cls("ArgumentError", "slice step cannot be zero");
  sp_int ustep = step < 0 ? -step : step, n = (len + ustep - 1) / ustep;
  sp_RbVal r = sp_poly_slice(recv, beg, n); SP_GC_ROOT_RBVAL(r);
  sp_int j = beg + (step > 0 ? 0 : len - 1);
  for (sp_int i = 0; i < n; i++, j += step) sp_poly_arr_set(r, i, sp_poly_arr_get(recv, j));
  return r;
}

void sp_eqlset_grow(sp_EqlSet *s) {
  sp_int slots = 2 * s->slots;
  sp_IntArray *nt = sp_IntArray_new_fill(2 * slots, 0);
  sp_int *od = sp_eqlset_data(s), *nd = nt->data;
  for (sp_int j = 0; j < s->slots; j++) {
    if (!od[2 * j]) continue;
    sp_int i = sp_hash_slot(od[2 * j + 1]) & (slots - 1);
    while (nd[2 * i]) i = (i + 1) & (slots - 1);
    nd[2 * i] = od[2 * j];
    nd[2 * i + 1] = od[2 * j + 1];
  }
  s->tbl = nt;
  s->slots = slots;
}

sp_PolyArray *sp_PolyArray_union_eql(sp_PolyArray *a, sp_PolyArray *b) {
  SP_GC_ROOT(a); SP_GC_ROOT(b);
  sp_int na = a ? a->len : 0, nb = b ? b->len : 0;
  if (na + nb <= SP_ARRAY_SMALL_LEN) {
    sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
    sp_RbVal rb = sp_box_poly_array(r);
    for (int side = 0; side < 2; side++) {
      sp_PolyArray *x = side ? b : a;
      for (sp_int i = 0; x && i < x->len; i++) { sp_RbVal v = x->data[i]; SP_GC_ROOT_RBVAL(v); if (!sp_poly_arr_includes_eql(rb, v)) sp_PolyArray_push(r, v); }
    }
    return r;
  }
  sp_int est = nb > SP_ARY_MAX_SIZE - na ? SP_ARY_MAX_SIZE : (na + nb);
  sp_EqlSet r = { NULL }; SP_GC_ROOT(r.vals); SP_GC_ROOT(r.tbl);
  sp_eqlset_init_cap(&r, est);
  for (sp_int i = 0; a && i < a->len; i++) sp_eqlset_add(&r, a->data[i]);
  for (sp_int i = 0; b && i < b->len; i++) sp_eqlset_add(&r, b->data[i]);
  return r.vals;
}

sp_PolyArray *sp_PolyArray_difference_eql(sp_PolyArray *a, sp_PolyArray *b) {
  SP_GC_ROOT(a); SP_GC_ROOT(b);
  if (SP_UNLIKELY(!a)) sp_nil_recv("-");
  if (a->len == 0) return sp_PolyArray_new();
  if (!b || b->len == 0) {
    sp_PolyArray *r = sp_PolyArray_new_cap(a->len);
    memcpy(r->data, a->data, sizeof(sp_RbVal) * (size_t)a->len);
    r->len = a->len;
    sp_gc_wb((void *)r);
    return r;
  }
  if (a->len <= SP_ARRAY_SMALL_LEN || b->len <= SP_ARRAY_SMALL_LEN) {
    /* CRuby skips #hash when either side is <= SMALL_ARRAY_LEN (16). When `a`
       is large and `b` is 5..16 built-in primitives (no user #hash/#eql?),
       hash `b` for O(1) probes on primitive elements of `a` while falling back
       to linear eql? for any non-primitive element so user #hash is never
       called, matching CRuby's call count exactly while eliminating O(N*16). */
    if (a->len > SP_ARRAY_SMALL_LEN && b->len > 4) {
      sp_bool b_prim = TRUE;
      for (sp_int j = 0; j < b->len; j++) {
        if (!sp_rbval_is_prim_eql(b->data[j])) { b_prim = FALSE; break; }
      }
      if (b_prim) {
        sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
        sp_EqlSet out = { NULL }; SP_GC_ROOT(out.vals); SP_GC_ROOT(out.tbl);
        sp_eqlset_of(&out, sp_box_poly_array(b));
        sp_bool use_set = TRUE;
        for (sp_int i = 0; i < a->len; i++) {
          sp_RbVal v = a->data[i]; SP_GC_ROOT_RBVAL(v);
          if (use_set && sp_rbval_is_prim_eql(v)) {
            if (!sp_eqlset_has(&out, v)) sp_PolyArray_push(r, v);
          } else {
            use_set = FALSE;
            sp_bool found = FALSE;
            for (sp_int j = 0; j < b->len; j++) {
              if (sp_poly_eql_strict(v, b->data[j])) { found = TRUE; break; }
            }
            if (!found) sp_PolyArray_push(r, v);
          }
        }
        return r;
      }
    }
    sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
    for (sp_int i = 0; i < a->len; i++) {
      sp_RbVal v = a->data[i]; SP_GC_ROOT_RBVAL(v);
      sp_bool found = FALSE;
      for (sp_int j = 0; j < b->len; j++) {
        if (sp_poly_eql_strict(v, b->data[j])) { found = TRUE; break; }
      }
      if (!found) sp_PolyArray_push(r, v);
    }
    return r;
  }
  sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
  sp_EqlSet out = { NULL }; SP_GC_ROOT(out.vals); SP_GC_ROOT(out.tbl);
  sp_eqlset_of(&out, sp_box_poly_array(b));
  for (sp_int i = 0; i < a->len; i++) { sp_RbVal v = a->data[i]; SP_GC_ROOT_RBVAL(v); if (!sp_eqlset_has(&out, v)) sp_PolyArray_push(r, v); }
  return r;
}

sp_bool sp_poly_intersect_p_eql(sp_RbVal a, sp_RbVal b) {
  SP_GC_ROOT_RBVAL(a);
  sp_PolyArray *pb = sp_poly_to_poly_array(b); SP_GC_ROOT(pb);
  sp_RbVal bb = sp_box_poly_array(pb);
  sp_int na = sp_poly_arr_len(a), nb = pb ? pb->len : 0;
  if (!na || !nb) return 0;
  if (na <= SP_ARRAY_SMALL_LEN && nb <= SP_ARRAY_SMALL_LEN) {
    for (sp_int i = 0; i < sp_poly_arr_len(a); i++) if (sp_poly_arr_includes_eql(bb, sp_poly_arr_get(a, i))) return 1;
    return 0;
  }
  sp_RbVal shorter = na <= nb ? a : bb, longer = na <= nb ? bb : a;
  sp_EqlSet in = { NULL }; SP_GC_ROOT(in.vals); SP_GC_ROOT(in.tbl);
  sp_eqlset_of(&in, shorter);
  if (longer.tag == SP_TAG_OBJ && longer.cls_id == SP_BUILTIN_POLY_ARRAY && longer.v.p) {
    sp_PolyArray *pl = (sp_PolyArray *)longer.v.p;
    for (sp_int i = 0; i < pl->len; i++) if (sp_eqlset_has(&in, pl->data[i])) return 1;
    return 0;
  }
  for (sp_int i = 0; i < sp_poly_arr_len(longer); i++) if (sp_eqlset_has(&in, sp_poly_arr_get(longer, i))) return 1;
  return 0;
}

void sp_puts_elems(sp_RbVal a) {
  sp_int n = sp_poly_arr_len(a);
  if (sp_poly_recur_seen(SP_POLY_RECUR_PUTS, a.v.p, NULL)) { sp_io_stdout_check_frozen(); puts("[...]"); return; }
  int pmark = sp_poly_recur_push(SP_POLY_RECUR_PUTS, a.v.p, NULL);
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal e = sp_poly_arr_get(a, i);
    if (e.tag == SP_TAG_OBJ && sp_poly_is_array_kind(e.cls_id)) { sp_puts_elems(e); continue; }
    const char *s = sp_rbval_string_bytes(e);
    /* checked after a to_s runs and before the write; an empty Array
       element writes nothing */
    if (s) { sp_io_stdout_check_frozen(); sp_puts_str_line(s); continue; }
    size_t tn = 0;
    const char *t = sp_poly_to_s_bytes(e, &tn);
    sp_io_stdout_check_frozen();
    sp_puts_bytes_line(t, tn);
  }
  sp_poly_recur_pop(pmark);
}

void sp_splat_print(sp_RbVal a) {
  sp_int n = sp_poly_arr_len(a);
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal v = sp_poly_arr_get(a, i);
    if (sp_rbval_is_string(v)) {
      const char *s = sp_rbval_string_bytes(v);
      if (s && sp_str_byte_len(s)) sp_io_stdout_check_frozen();
      sp_print_str_bin(s);
      continue;
    }
    size_t sn = 0;
    const char *s = sp_poly_to_s_bytes(v, &sn);
    if (s && sn) { sp_io_stdout_check_frozen(); sp_stdout_put(s, sn, 0); }
  }
}

sp_RbVal sp_PolyArray_minmax_side(sp_PolyArray *a, int want_max) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("minmax"); if (a->len == 0) return sp_box_nil();
  SP_GC_ROOT(a);
  /* the element is read once, before the call: a user <=> may shrink the
     array, and the extreme may be an element it dropped */
  sp_RbVal best = a->data[0]; SP_GC_ROOT_RBVAL(best);
  for (sp_int i = 1; i < a->len; i++) {
    sp_RbVal v = a->data[i]; SP_GC_ROOT_RBVAL(v);
    sp_bool ok = FALSE;
    sp_int r = sp_poly_order_cmp(best, v, &ok);
    if (!ok) sp_raise_cls("ArgumentError", sp_sprintf("comparison of %s with %s failed", sp_poly_class_name(best), sp_cmperr_desc(v)));
    if (want_max ? r < 0 : r > 0) best = v;
  }
  return best;
}

void sp_PolyArray_sort_bang(sp_PolyArray *a) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("sort!");if (a->frozen) {sp_raise_frozen_array_at(a, SP_BUILTIN_POLY_ARRAY);return;}
  /* Root the array across the sort: the comparator runs sp_poly_cmp, which can
     allocate (e.g. a bigint temp) and trigger GC; without this, a precise sweep
     could collect a (and its elements) mid-sort. This also roots the transient
     copy made by sp_PolyArray_sort. */
  SP_GC_ROOT(a);
  if (a->len > 1) {
    /* the call's own state: a comparison that re-enters sort, or another
       thread's sort, has its own */
    sp_sort_ctx x = { 0, sp_box_nil(), sp_box_nil() };
    SP_GC_ROOT_RBVAL(x.a); SP_GC_ROOT_RBVAL(x.b);
    _sp_poly_msort(a, _sp_poly_cmp_rec, &x);
    int inc = x.incomparable;
    sp_RbVal ia = x.a, ib = x.b;
    if (inc) sp_raise_cls("ArgumentError", sp_sprintf("comparison of %s with %s failed", sp_poly_class_name(ia), sp_cmperr_desc(ib)));
  }
}

sp_IntArray *sp_IntArray_nil_lit_ck(sp_IntArray *a, int want_max) {
  if (!a || a->len == 0 || !a->nilbits) return a;
  sp_int best = a->data[a->start]; int bn = sp_IntArray_elem_nil(a, 0);
  for (sp_int i = 1; i < a->len; i++) {
    sp_int v = a->data[a->start + i]; int vn = sp_IntArray_elem_nil(a, i);
    if (vn || bn) {
      if (vn && bn) continue;
      if (vn) sp_raise_cls("ArgumentError", sp_sprintf("comparison of NilClass with %lld failed", (long long)best));
      sp_raise_cls("ArgumentError", "comparison of Integer with nil failed");
    }
    if (want_max ? v > best : v < best) best = v;
  }
  return a;
}

sp_FloatArray *sp_FloatArray_nil_lit_ck(sp_FloatArray *a, int want_max) {
  if (!a || a->len == 0 || !a->nilbits) return a;
  sp_float best = a->data[0]; int bn = sp_FloatArray_elem_nil(a, 0);
  for (sp_int i = 1; i < a->len; i++) {
    sp_float v = a->data[i]; int vn = sp_FloatArray_elem_nil(a, i);
    if (vn || bn) {
      if (vn && bn) continue;
      if (vn) sp_raise_cls("ArgumentError", sp_sprintf("comparison of NilClass with %s failed", sp_float_to_s(best)));
      sp_raise_cls("ArgumentError", "comparison of Float with nil failed");
    }
    if (want_max ? v > best : v < best) best = v;
  }
  return a;
}

sp_PolyArray *sp_PolyArray_nmin(sp_PolyArray *a, sp_int n, int rev) {
  if (n < 0) sp_raise_cls("ArgumentError", sp_sprintf("negative size (%lld)", (long long)n));
  SP_GC_ROOT(a);
  sp_PolyArray *buf = sp_PolyArray_new(); SP_GC_ROOT(buf);
  if (n == 0 || !a) return buf;
  sp_int bufmax = n * 4;
  if (bufmax / 4 != n) sp_raise_cls("ArgumentError", "too big size");
  sp_RbVal limit = sp_box_nil(); int has_limit = 0;
  SP_GC_ROOT_RBVAL(limit);
  for (sp_int i = 0; i < a->len; i++) {
    sp_RbVal v = a->data[i];
    if (has_limit && sp_nmin_cmp(v, limit, rev) >= 0) continue;
    sp_PolyArray_push(buf, v);
    if (buf->len == bufmax) { limit = sp_nmin_filter(buf, n, rev); has_limit = 1; }
  }
  if (buf->len > n) (void)sp_nmin_filter(buf, n, rev);
  sp_PolyArray_sort_bang(buf);
  if (rev) sp_PolyArray_reverse_bang(buf);
  return buf;
}

sp_PolyArray *sp_PolyArray_sort_pairs(sp_PolyArray *a) {
  /* `a` is the caller's transient pair array, unrooted at the call site; root
     it before sp_PolyArray_dup allocates (and may collect). */
  SP_GC_ROOT(a);
  sp_PolyArray *b = sp_PolyArray_dup(a);
  if (b && b->len > 1) {
    /* the call's own state (sp_sort_ctx) */
    sp_sort_ctx x = { 0, sp_box_nil(), sp_box_nil() };
    _sp_poly_msort(b, _sp_poly_pair_cmp, &x);
    int incomparable = x.incomparable;
    if (incomparable)
      sp_raise_cls("ArgumentError", "comparison of Array with Array failed");
  }
  return b;
}

sp_RbVal sp_StrPolyHash_delete_value(sp_StrPolyHash *h, const char *k) {
  if (SP_UNLIKELY(!h)) sp_nil_recv("delete");
  sp_int idx = (sp_int)(sp_str_hash(k) & h->mask);
  while (h->keys[idx]) {
    if (sp_str_probe_eq(h->keys[idx], k)) {
      sp_RbVal removed = h->vals[idx];
      sp_order_drop_str(h->order, h->len, h->keys[idx]);
      h->keys[idx] = NULL;
      h->vals[idx] = sp_box_nil();
      h->len--;
      sp_int j = (idx + 1) & h->mask;
      while (h->keys[j]) {
        sp_int nj = (sp_int)(sp_str_hash(h->keys[j]) & h->mask);
        if ((j > idx && (nj <= idx || nj > j)) ||
            (j < idx && nj <= idx && nj > j)) {
          h->keys[idx] = h->keys[j];
          h->vals[idx] = h->vals[j];
          h->keys[j] = NULL;
          h->vals[j] = sp_box_nil();
          idx = j;
        }
        j = (j + 1) & h->mask;
      }
      return removed;
    }
    idx = (idx + 1) & h->mask;
  }
  return sp_box_nil();
}

sp_SymPolyHash *sp_md_named_captures_sym(sp_MatchData *m) {
  SP_GC_ROOT(m);      /* as in sp_md_named_captures */
  sp_SymPolyHash *h = sp_SymPolyHash_new();
  if (!m) return h;
  SP_GC_ROOT(h);      /* sp_sym_intern and the aref below allocate */
  int n = re_num_named(m->pat);
  for (int i = 0; i < n; i++) {
    int g = -1;
    const char *nm = re_named_name(m->pat, i, &g);
    if (nm) {
      sp_sym key = sp_sym_intern(nm);
      g = sp_re_name_group(m->pat, nm, m->caps, m->ncap * 2);
      sp_SymPolyHash_set(h, key, sp_MatchData_aref_box(m, g));
    }
  }
  return h;
}

sp_int sp_rbval_ident_hash(sp_RbVal v) {
  uint64_t x;
  switch (v.tag) {
    case SP_TAG_INT: case SP_TAG_SYM: x = (uint64_t)v.v.i; break;
    case SP_TAG_BOOL: x = (uint64_t)v.v.b; break;
    case SP_TAG_NIL: x = 0; break;
    case SP_TAG_FLT: memcpy(&x, &v.v.f, sizeof x); break;
    case SP_TAG_CLASS: return sp_rbval_hash_key(v);
    default: x = (uint64_t)(uintptr_t)sp_poly_identity_ptr(v); break;
  }
  x ^= (uint64_t)(unsigned)v.tag * 0x9E3779B97F4A7C15ULL;
  x ^= x >> 33; x *= 0xff51afd7ed558ccdULL; x ^= x >> 33;
  return (sp_int)(x & 0x3fffffffffffffffULL);
}

sp_RbVal sp_marv_hash_default(sp_RbVal h, int *has_proc) {
  *has_proc = 0;
  if (h.tag != SP_TAG_OBJ || !h.v.p) return sp_box_nil();
  switch (h.cls_id) {
    case SP_BUILTIN_STR_INT_HASH: { sp_StrIntHash *sh = (sp_StrIntHash *)h.v.p; return sh->default_nil ? sp_box_nil() : sp_box_int(sh->default_v); }
    case SP_BUILTIN_STR_STR_HASH: return SP_SEBOX(((sp_StrStrHash *)h.v.p)->default_v);
    case SP_BUILTIN_INT_STR_HASH: return SP_SEBOX(((sp_IntStrHash *)h.v.p)->default_v);
    case SP_BUILTIN_INT_INT_HASH: { sp_IntIntHash *ih = (sp_IntIntHash *)h.v.p; return ih->default_nil ? sp_box_nil() : sp_box_int(ih->default_v); }
    case SP_BUILTIN_STR_POLY_HASH:
      *has_proc = ((sp_StrPolyHash *)h.v.p)->dproc != NULL; return ((sp_StrPolyHash *)h.v.p)->default_v;
    case SP_BUILTIN_SYM_POLY_HASH:
      *has_proc = ((sp_SymPolyHash *)h.v.p)->dproc != NULL; return ((sp_SymPolyHash *)h.v.p)->default_v;
    case SP_BUILTIN_POLY_POLY_HASH:
      *has_proc = ((sp_PolyPolyHash *)h.v.p)->dproc != NULL; return ((sp_PolyPolyHash *)h.v.p)->default_v;
    default: return sp_box_nil();
  }
}

void sp_poly_ary_index_recv_chk(sp_RbVal v, const char *m, sp_int argc) {
  if (v.tag == SP_TAG_OBJ && v.v.p && sp_poly_is_array_kind(v.cls_id)) {
    /* delete_at converts its index first, and answers nil out of range */
    if (sp_poly_frozen(v) && strcmp(m, "delete_at") != 0) sp_raise_frozen_array_v(v);
    return;
  }
  int pop = strcmp(m, "pop") == 0 || strcmp(m, "shift") == 0;
  /* a Queue reads pop's argument as non_block (sp_poly_pop_any) */
  if (pop && v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_QUEUE && v.v.p) return;
  if (strcmp(m, "shift") == 0 && v.tag == SP_TAG_OBJ && v.v.p && sp_poly_is_hash_kind(v.cls_id))
    sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %lld, expected 0)", (long long)argc));
  if (strcmp(m, "insert") == 0 && sp_rbval_is_string(v)) {
    if (argc != 2)
      sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %lld, expected 2)", (long long)argc));
    return;
  }
  sp_raise_nomethod(sp_nomethod_msg(m, v));
}

sp_PolyArray *sp_poly_pop_n_any(sp_RbVal v, sp_RbVal n, int from_front) {
  SP_GC_ROOT_RBVAL(v);
  sp_poly_ary_index_recv_chk(v, from_front ? "shift" : "pop", 1);
  return sp_poly_pop_n(v, sp_poly_arg_int_chk(n), from_front);
}

sp_PolyArray *sp_poly_pop_n(sp_RbVal v, sp_int n, int from_front) {
  SP_GC_ROOT_RBVAL(v);
  sp_poly_ary_index_recv_chk(v, from_front ? "shift" : "pop", 1);
  if (n < 0) sp_raise_cls("ArgumentError", "negative array size");
  sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
  for (sp_int i = 0; i < n; i++) {
    /* stop on the length before the removal, not on a nil result: a nil
       element is still an element, so `[3, nil].shift(5)` is [3, nil] */
    sp_int left = sp_poly_length(v);
    sp_RbVal e = from_front ? sp_poly_shift(v) : sp_poly_pop(v);
    if (left == 0) break;
    sp_PolyArray_push(out, e);
  }
  if (!from_front) sp_PolyArray_reverse_bang(out);
  return out;
}

sp_PolyArray *sp_poly_zip_none(sp_RbVal a) {
  SP_GC_ROOT_RBVAL(a);
  sp_PolyArray *r = sp_PolyArray_new();
  SP_GC_ROOT(r);
  sp_int n = sp_poly_arr_len(a);
  for (sp_int i = 0; i < n; i++) {
    sp_PolyArray *e = sp_PolyArray_new();
    SP_GC_ROOT(e);
    sp_PolyArray_push(e, sp_poly_each_elem(a, i));
    sp_PolyArray_push(r, sp_box_poly_array(e));
  }
  return r;
}

const char *sp_poly_warn_text(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id)) {
    SP_GC_ROOT_RBVAL(v);
    const char *acc = sp_str_empty;
    SP_GC_ROOT_STR(acc);
    sp_int n = sp_poly_arr_len(v);
    for (sp_int i = 0; i < n; i++) acc = sp_str_concat(acc, sp_poly_warn_text(sp_poly_each_elem(v, i)));
    return acc;
  }
  SP_GC_ROOT_RBVAL(v);
  const char *s = sp_poly_to_s(v);
  if (!s) s = sp_str_empty;
  SP_GC_ROOT_STR(s);
  size_t n = sp_rbval_is_string(v) ? sp_str_byte_len(s) : strlen(s);
  return (!n || s[n - 1] != '\n') ? sp_str_concat(s, "\n") : s;
}

sp_StrIntHash *sp_StrIntHash_from_poly_hash(sp_PolyPolyHash *src) {
  SP_GC_ROOT(src);
  sp_StrIntHash *h = sp_StrIntHash_new(); SP_GC_ROOT(h);
  for (sp_int i = 0; src && i < src->len; i++) {
    sp_RbVal k = src->keys[src->order[i]], v = sp_PolyPolyHash_get(src, k);
    const char *key = sp_rbval_string_bytes(k);
    /* (a nil value is kept, as the variant keeps one) */
    if (key && v.tag == SP_TAG_NIL) { sp_StrIntHash_set_nil(h, key); continue; }
    if (!key || v.tag != SP_TAG_INT) { sp_raise_cls("TypeError", "wrong Hash entry type for the parameter"); return h; }
    sp_StrIntHash_set(h, key, v.v.i);
  }
  return h;
}

sp_StrStrHash *sp_StrStrHash_from_poly_hash(sp_PolyPolyHash *src) {
  SP_GC_ROOT(src);
  sp_StrStrHash *h = sp_StrStrHash_new(); SP_GC_ROOT(h);
  for (sp_int i = 0; src && i < src->len; i++) {
    sp_RbVal k = src->keys[src->order[i]], v = sp_PolyPolyHash_get(src, k);
    const char *key = sp_rbval_string_bytes(k);
    /* (a String value read out of a typed variant is boxed as its handle;
       a nil value is kept as the variant's NULL, which sp_poly_elem_e gives) */
    if (!key || (v.tag != SP_TAG_NIL && !sp_rbval_is_string(v))) { sp_raise_cls("TypeError", "wrong Hash entry type for the parameter"); return h; }
    sp_StrStrHash_set_e(h, key, sp_poly_elem_e(v));
  }
  return h;
}

sp_IntIntHash *sp_IntIntHash_from_poly_hash(sp_PolyPolyHash *src) {
  SP_GC_ROOT(src);
  sp_IntIntHash *h = sp_IntIntHash_new(); SP_GC_ROOT(h);
  for (sp_int i = 0; src && i < src->len; i++) {
    sp_RbVal k = src->keys[src->order[i]], v = sp_PolyPolyHash_get(src, k);
    if (k.tag == SP_TAG_INT && v.tag == SP_TAG_NIL) { sp_IntIntHash_set_nil(h, k.v.i); continue; }
    if (k.tag != SP_TAG_INT || v.tag != SP_TAG_INT) { sp_raise_cls("TypeError", "wrong Hash entry type for the parameter"); return h; }
    sp_IntIntHash_set(h, k.v.i, v.v.i);
  }
  return h;
}

sp_IntStrHash *sp_IntStrHash_from_poly_hash(sp_PolyPolyHash *src) {
  SP_GC_ROOT(src);
  sp_IntStrHash *h = sp_IntStrHash_new(); SP_GC_ROOT(h);
  for (sp_int i = 0; src && i < src->len; i++) {
    sp_RbVal k = src->keys[src->order[i]], v = sp_PolyPolyHash_get(src, k);
    if (k.tag != SP_TAG_INT || (v.tag != SP_TAG_NIL && !sp_rbval_is_string(v))) { sp_raise_cls("TypeError", "wrong Hash entry type for the parameter"); return h; }
    sp_IntStrHash_set_e(h, k.v.i, sp_poly_elem_e(v));
  }
  return h;
}

sp_oint sp_array_fill_offset_arg(sp_RbVal v, int range_alone) {
  if (v.tag == SP_TAG_NIL || v.tag == SP_TAG_INT) return sp_fill_offset_arg(v, range_alone);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RANGE)
    return sp_fill_offset_arg(v, range_alone);
  if (v.tag == SP_TAG_FLT) {
    if (!isfinite(v.v.f))
      sp_raise_cls("RangeError", sp_sprintf("float %s out of range of integer",
                   isnan(v.v.f) ? "NaN" : v.v.f > 0 ? "Inf" : "-Inf"));
    if (v.v.f >= -(sp_float)INTPTR_MIN || v.v.f < (sp_float)INTPTR_MIN)
      sp_raise_cls("RangeError", sp_sprintf("float %.10g out of range of integer", v.v.f));
    return sp_oint_of(sp_float_fit_i(v.v.f));
  }
  if (v.tag == SP_TAG_BIGINT && !sp_bigint_fits_int((sp_Bigint *)v.v.p))
    sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
  return sp_oint_of(sp_poly_arg_int_chk(v));
}

sp_IntArray *sp_poly_as_int_array(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_INT_ARRAY) return (sp_IntArray *)v.v.p;
  if (v.tag == SP_TAG_NIL || !sp_poly_is_array_kind(v.cls_id)) return (sp_IntArray *)0;
  SP_GC_ROOT_RBVAL(v);   /* the source array is a boxed temporary; the converting pushes allocate */
  sp_IntArray *a = sp_IntArray_new(); SP_GC_ROOT(a);
  sp_int n = sp_poly_length(v);
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal e = sp_poly_arr_get(v, i);
    /* an element of another class has no Integer to give: read as one it
       became its payload (a Symbol's id), a wrong value that said nothing.
       The slot was typed too narrowly, so say so. */
    if (e.tag != SP_TAG_INT && e.tag != SP_TAG_NIL)
      sp_raise_cls("TypeError", sp_sprintf("an Array holding %s reached a slot typed as an Integer Array",
                                           sp_poly_class_name(e)));
    sp_IntArray_push_o(a, sp_poly_as_int_or_nil(e));
  }
  return a;
}

sp_FloatArray *sp_poly_as_float_array(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FLT_ARRAY) return (sp_FloatArray *)v.v.p;
  if (v.tag == SP_TAG_NIL || !sp_poly_is_array_kind(v.cls_id)) return (sp_FloatArray *)0;
  SP_GC_ROOT_RBVAL(v);   /* the source array is a boxed temporary; the converting pushes allocate */
  sp_FloatArray *a = sp_FloatArray_new(); SP_GC_ROOT(a);
  sp_int n = sp_poly_length(v);
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal e = sp_poly_arr_get(v, i);
    if (e.tag != SP_TAG_INT && e.tag != SP_TAG_FLT && e.tag != SP_TAG_NIL)
      sp_raise_cls("TypeError", sp_sprintf("an Array holding %s reached a slot typed as a Float Array",
                                           sp_poly_class_name(e)));
    sp_FloatArray_push_o(a, e.tag == SP_TAG_INT ? sp_ofloat_of((sp_float)e.v.i) : sp_poly_as_float_or_nil(e));
  }
  return a;
}

sp_PtrArray *sp_poly_as_ptr_array(sp_RbVal v, int kind, int cls) {
  if (v.tag == SP_TAG_NIL) return (sp_PtrArray *)0;
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_PTR_ARRAY) {
    sp_PtrArray *a = (sp_PtrArray *)v.v.p;
    if (!a) return a;
    if (a->elem_kind == SP_PTR_ELEM_UNKNOWN) { a->elem_kind = kind; a->elem_cls = cls; }
    if (a->elem_kind == kind && (kind != SP_PTR_ELEM_OBJ || a->elem_cls == cls ||
                                 (sp_class_le_id_fn && a->elem_cls >= 0 && sp_class_le_id_fn(a->elem_cls, cls))))
      return a;
  }
  if (v.tag != SP_TAG_OBJ || !sp_poly_is_array_kind(v.cls_id))
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Array", sp_poly_class_name(v)));
  SP_GC_ROOT_RBVAL(v);
  sp_PtrArray *a = sp_PtrArray_new(); SP_GC_ROOT(a);
  a->elem_kind = kind; a->elem_cls = cls;
  sp_int n = sp_poly_length(v);
  for (sp_int i = 0; i < n; i++) sp_PtrArray_push(a, sp_PtrArray_elem_unbox(a, sp_poly_arr_get(v, i)));
  return a;
}

sp_StrArray *sp_poly_as_str_array(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STR_ARRAY) return (sp_StrArray *)v.v.p;
  if (v.tag == SP_TAG_NIL || !sp_poly_is_array_kind(v.cls_id)) return (sp_StrArray *)0;
  SP_GC_ROOT_RBVAL(v);   /* the source array is a boxed temporary; the converting pushes allocate */
  sp_StrArray *a = sp_StrArray_new(); SP_GC_ROOT(a);
  sp_int n = sp_poly_length(v);
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal e = sp_poly_arr_get(v, i);
    /* a String changed in place is boxed as its handle: the typed Array
       holds its bytes, read out of the handle (a copy, as any String a
       typed Array is given), not the handle's pointer read as bytes */
    sp_StrArray_push_e(a, sp_poly_elem_e(e));
  }
  return a;
}

sp_RbVal sp_poly_values_at_n(sp_RbVal recv, sp_int n, const sp_RbVal *keys) {
  SP_GC_ROOT_RBVAL(recv);   /* read per key, and sp_poly_index_poly can allocate */
  /* so are the keys, which the call site boxes into an array of its own: a
     Range key (`values_at(0, 2..)`) is a new object nothing else holds */
  SP_GC_SAVE();
  for (sp_int i = 0; i < n; i++) _sp_gc_root_push((void **)((uintptr_t)&keys[i] | (uintptr_t)1));
  /* an Array selects by offset, a Range the run it covers (sp_poly_arr_values_at):
     read as `[]`, a Range answered the slice inside the result */
  if (recv.tag == SP_TAG_OBJ && sp_poly_is_array_kind(recv.cls_id)) {
    sp_PolyArray *ix = sp_PolyArray_new(); SP_GC_ROOT(ix);
    for (sp_int i = 0; i < n; i++) sp_PolyArray_push(ix, keys[i]);
    return sp_poly_arr_values_at(recv, ix);
  }
  sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
  for (sp_int i = 0; i < n; i++) sp_PolyArray_push(out, sp_poly_index_poly(recv, keys[i]));
  return sp_box_poly_array(out);
}

static void sp_poly_copy_arr_elems(sp_RbVal v, sp_RbVal *dst, sp_int len) {
  if (len <= 0) return;
  if (v.tag == SP_TAG_OBJ && v.v.p) {
    switch (v.cls_id) {
      case SP_BUILTIN_POLY_ARRAY: {
        sp_PolyArray *ar = (sp_PolyArray *)v.v.p;
        sp_int n = len < ar->len ? len : ar->len;
        if (n > 0) memcpy(dst, ar->data, (size_t)n * sizeof(sp_RbVal));
        for (sp_int i = n; i < len; i++) dst[i] = sp_box_nil();
        return;
      }
      case SP_BUILTIN_INT_ARRAY: {
        sp_IntArray *ar = (sp_IntArray *)v.v.p;
        sp_int n = len < ar->len ? len : ar->len;
        if (SP_UNLIKELY(ar->nilbits)) {
          for (sp_int i = 0; i < n; i++) dst[i] = sp_IntArray_box_elem(ar, i);
        } else {
          const sp_int *d = ar->data + ar->start;
          for (sp_int i = 0; i < n; i++) dst[i] = sp_box_int(d[i]);
        }
        for (sp_int i = n; i < len; i++) dst[i] = sp_box_nil();
        return;
      }
      case SP_BUILTIN_SYM_ARRAY: {
        sp_IntArray *ar = (sp_IntArray *)v.v.p;
        sp_int n = len < ar->len ? len : ar->len;
        const sp_int *d = ar->data + ar->start;
        for (sp_int i = 0; i < n; i++) dst[i] = sp_box_sym((sp_sym)d[i]);
        for (sp_int i = n; i < len; i++) dst[i] = sp_box_nil();
        return;
      }
      case SP_BUILTIN_FLT_ARRAY: {
        sp_FloatArray *ar = (sp_FloatArray *)v.v.p;
        sp_int n = len < ar->len ? len : ar->len;
        if (SP_UNLIKELY(ar->nilbits)) {
          for (sp_int i = 0; i < n; i++) dst[i] = sp_FloatArray_box_elem(ar, i);
        } else {
          const sp_float *d = ar->data;
          for (sp_int i = 0; i < n; i++) dst[i] = sp_box_float(d[i]);
        }
        for (sp_int i = n; i < len; i++) dst[i] = sp_box_nil();
        return;
      }
      case SP_BUILTIN_STR_ARRAY: {
        sp_StrArray *ar = (sp_StrArray *)v.v.p;
        sp_int n = len < ar->len ? len : ar->len;
        for (sp_int i = 0; i < n; i++) dst[i] = SP_SEBOX(ar->data[i]);
        for (sp_int i = n; i < len; i++) dst[i] = sp_box_nil();
        return;
      }
      case SP_BUILTIN_PTR_ARRAY: {
        sp_PtrArray *ar = (sp_PtrArray *)v.v.p;
        sp_int n = len < ar->len ? len : ar->len;
        for (sp_int i = 0; i < n; i++) dst[i] = sp_PtrArray_get_box(ar, i);
        for (sp_int i = n; i < len; i++) dst[i] = sp_box_nil();
        return;
      }
      default: break;
    }
  }
  for (sp_int i = 0; i < len; i++) dst[i] = sp_poly_arr_get(v, i);
}

typedef struct { sp_int key; sp_int val; } sp_sample_slot;
static inline size_t sp_sample_hash(sp_int x) {
  uint64_t u = (uint64_t)x;
  u ^= u >> 33;
  u *= 0xff51afd7ed558ccdULL;
  u ^= u >> 33;
  return (size_t)u;
}
static inline sp_int sp_sample_rand_below(sp_Random *g, sp_int bound) {
  return g ? sp_Random_rand_int(g, bound) : sp_krand_below(bound);
}

sp_RbVal sp_poly_sample_n_core(sp_RbVal v, sp_int k, sp_Random *g) {
  if (k < 0) sp_raise_cls("ArgumentError", "negative sample number");
  SP_GC_ROOT_RBVAL(v);
  SP_GC_ROOT(g);
  if (!(v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id)))
    v = sp_box_poly_array(sp_poly_to_a_arr(v));
  sp_int len = sp_poly_arr_len(v);
  if (k > len) k = len;
  if (k == 0 || len == 0) return sp_box_poly_array(sp_PolyArray_new());
  if (k == 1) {
    sp_PolyArray *r = sp_PolyArray_new();
    len = sp_poly_arr_len(v);
    if (len <= 0) return sp_box_poly_array(r);
    r->data[0] = sp_poly_arr_get(v, sp_sample_rand_below(g, len));
    r->len = 1;
    return sp_box_poly_array(r);
  }
  if (k == 2) {
    sp_PolyArray *r = sp_PolyArray_new();
    len = sp_poly_arr_len(v);
    if (len <= 0) return sp_box_poly_array(r);
    sp_int j0 = sp_sample_rand_below(g, len);
    r->data[0] = sp_poly_arr_get(v, j0);
    if (len == 1) { r->len = 1; return sp_box_poly_array(r); }
    sp_int j1 = 1 + sp_sample_rand_below(g, len - 1);
    if (j1 == j0) j1 = 0;
    r->data[1] = sp_poly_arr_get(v, j1);
    r->len = 2;
    return sp_box_poly_array(r);
  }
  if (k <= len / 3) {
    /* O(k) sparse Fisher-Yates (virtual swap map): exact uniform distribution,
       exact k RNG draws, zero full-array copy, bit-exact with partial FY. */
    sp_PolyArray *r = sp_PolyArray_new_cap(k); SP_GC_ROOT(r);
    len = sp_poly_arr_len(v);
    if (k > len) k = len;
    if (k <= 0) return sp_box_poly_array(r);
    while (SP_UNLIKELY(r->cap < k)) sp_PolyArray_grow_to(r, k);
    if ((size_t)k > SIZE_MAX / (2 * sizeof(sp_sample_slot))) sp_oom_die();
    size_t cap = 16, need = (size_t)k * 2;
    while (cap < need) {
      if (cap > SIZE_MAX / (2 * sizeof(sp_sample_slot))) sp_oom_die();
      cap <<= 1;
    }
    sp_sample_slot stack_tbl[64];
    sp_sample_slot *tbl = cap <= 64 ? stack_tbl
                          : (sp_sample_slot *)sp_pl_alloc(cap * sizeof(sp_sample_slot));
    if (!tbl) sp_oom_die();
    for (size_t s = 0; s < cap; s++) tbl[s].key = -1;
    size_t mask = cap - 1;
    for (sp_int i = 0; i < k; i++) {
      sp_int j = i + sp_sample_rand_below(g, len - i);
      sp_int val_j = j;
      size_t sj = sp_sample_hash(j) & mask;
      while (tbl[sj].key != -1) {
        if (tbl[sj].key == j) { val_j = tbl[sj].val; break; }
        sj = (sj + 1) & mask;
      }
      r->data[i] = sp_poly_arr_get(v, val_j);
      if (j != i) {
        sp_int val_i = i;
        size_t si = sp_sample_hash(i) & mask;
        while (tbl[si].key != -1) {
          if (tbl[si].key == i) { val_i = tbl[si].val; break; }
          si = (si + 1) & mask;
        }
        tbl[sj].key = j;
        tbl[sj].val = val_i;
      }
    }
    r->len = k;
    if (tbl != stack_tbl) sp_pl_free(tbl);
    return sp_box_poly_array(r);
  }
  /* Larger k: single pre-sized copy + partial k-step Fisher-Yates + in-place shrink. */
  sp_PolyArray *r = sp_PolyArray_new_cap(len); SP_GC_ROOT(r);
  len = sp_poly_arr_len(v);
  if (k > len) k = len;
  if (k <= 0 || len <= 0) return sp_box_poly_array(r);
  while (SP_UNLIKELY(r->cap < len)) sp_PolyArray_grow_to(r, len);
  sp_poly_copy_arr_elems(v, r->data, len);
  r->len = len;
  for (sp_int i = 0; i < k; i++) {
    sp_int j = i + sp_sample_rand_below(g, len - i);
    sp_RbVal t = r->data[i];
    r->data[i] = r->data[j];
    r->data[j] = t;
  }
  r->len = k;
  return sp_box_poly_array(r);
}

sp_RbVal sp_poly_sample_n_r(sp_RbVal a, sp_int n, sp_Random *g) {
  return sp_poly_sample_n_core(a, n, g);
}

sp_RbVal sp_poly_str_aset_key(sp_RbVal v, sp_RbVal key, sp_RbVal val) {
  if (sp_rbval_is_string(v)) {
    SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(key); SP_GC_ROOT_RBVAL(val);
    (void)sp_str_aset_box_key((sp_String *)v.v.p, key, val);
    return v;
  }
  if (key.tag == SP_TAG_INT && v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id))
    return sp_poly_arr_widen_and_set(v, key.v.i, val);
  if (sp_rbval_is_string(key)) {
    const char *bytes = sp_rbval_string_bytes(key);
    sp_poly_set_str(v, bytes ? bytes : sp_str_empty, val);
  } else {
    sp_poly_set_poly(v, key, val);
  }
  return v;
}

sp_RbVal sp_poly_slot_set(sp_RbVal outer, sp_int oidx, sp_int ikey, sp_RbVal val) {
  sp_RbVal inner = sp_poly_slot_inner(outer, oidx);
  /* A String inner splices into a FRESH buffer, so the result has to be stored
     back; widen_and_set has no string arm and dropped the write (#4067). */
  if (sp_rbval_is_string(inner)) {
    sp_RbVal sres = sp_poly_splice(inner, ikey, 1, val);
    sp_poly_slot_store_back(outer, oidx, inner, sres);
    return val;
  }
  sp_RbVal res = sp_poly_arr_widen_and_set(inner, ikey, val);
  sp_poly_slot_store_back(outer, oidx, inner, res);
  return val;
}

sp_oint sp_poly_str_index_from_val(sp_RbVal recv, sp_RbVal sub, sp_RbVal offset, int from_end) {
  SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(sub);
  sp_int len = (sp_int)sp_str_length(sp_rbval_string_bytes(recv));
  sp_int start = sp_poly_arg_int_chk(offset);
  int regex = sub.tag == SP_TAG_OBJ && sub.cls_id == SP_BUILTIN_REGEX && sub.v.p;
  if (start < 0) start += len;
  if (start < 0 || (!from_end && start > len)) {
    if (regex) sp_re_clear_last_match();
    return sp_oint_nil();
  }
  if (start > len) start = len;
  if (regex) {
    const char *bytes = sp_str_or_empty(sp_rbval_string_bytes(recv));
    return from_end ? sp_re_rindex_from_opt((mrb_regexp_pattern *)sub.v.p, bytes, start)
                    : sp_re_index_from_opt((mrb_regexp_pattern *)sub.v.p, bytes, start);
  }
  return sp_poly_str_index_text(recv, sub, start, from_end);
}

void sp_data_new_check(sp_int npos, sp_RbVal kw, const char *const *mem, int n) {
  SP_GC_ROOT_RBVAL(kw);
  if (sp_poly_length(kw) > 0) {
    if (npos > 0) sp_raise_arity(npos + 1, 0, 0, NULL);
    (void)sp_kw_splat_check(kw, mem, n, NULL, 1);
    return;
  }
  sp_arity_check(npos, 0, n, NULL);
  if (npos >= n) return;
  char buf[1024]; size_t len = 0;
  buf[0] = 0;
  for (int i = (int)npos; i < n; i++)
    if (len < sizeof buf) len += (size_t)snprintf(buf + len, sizeof buf - len, "%s:%s", i > npos ? ", " : "", mem[i]);
  sp_raise_kw_error("missing", n - npos, buf);
}

sp_RbVal sp_kw_splat_conv(sp_RbVal v, int user_ok) {
  if (v.tag == SP_TAG_NIL || (v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id))) return v;
  if (sp_poly_is_user_obj(v)) {
    sp_RbVal a = sp_box_nil();
    SP_GC_ROOT_RBVAL(v);
    if (sp_obj_conv_fn && sp_obj_conv_fn((int)v.cls_id, v.v.p, 5, &a)) {
      if (a.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(a.cls_id)) return a;
      const char *cn = sp_poly_class_name(v);
      sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Hash (%s#to_hash gives %s)",
                                           cn, cn, sp_poly_class_name(a)));
    }
    if (user_ok) return v;
  }
  sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Hash", sp_convert_src_name(v)));
  return v;
}

sp_RbVal sp_kernel_hash(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL || (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id) && sp_poly_length(v) == 0))
    return sp_box_obj(sp_PolyPolyHash_new(), SP_BUILTIN_POLY_POLY_HASH);
  if (v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id)) return v;
  if (sp_poly_is_user_obj(v)) {
    sp_RbVal a = sp_box_nil();
    SP_GC_ROOT_RBVAL(v);
    if (sp_obj_conv_fn && sp_obj_conv_fn((int)v.cls_id, v.v.p, 5, &a)) {
      if (a.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(a.cls_id)) return a;
      const char *cn = sp_poly_class_name(v);
      sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Hash (%s#to_hash gives %s)", cn, cn, sp_poly_class_name(a)));
    }
  }
  sp_raise_cls("TypeError", sp_sprintf("can't convert %s into Hash", sp_poly_class_name(v)));
  return v;
}

int sp_poly_enum_find_index_val(sp_RbVal v, sp_RbVal x, sp_oint *out) {
  if (v.tag != SP_TAG_OBJ) return 0;
  SP_GC_ROOT_RBVAL(x);
  sp_PolyArray *items = NULL;
  if (sp_poly_is_hash_kind(v.cls_id) || v.cls_id == SP_BUILTIN_RANGE ||
      v.cls_id == SP_BUILTIN_STR_RANGE || v.cls_id == SP_BUILTIN_OBJ_RANGE || v.cls_id == SP_BUILTIN_ENUMERATOR)
    items = sp_enum_items_from(v);
  else {
    /* a program Enumerable's #each runs only to the first hit */
    sp_RbVal g = sp_poly_user_gen(v);
    if (g.tag == SP_TAG_OBJ) { *out = sp_enum_find_index_val(g, x); return 1; }
    items = sp_poly_user_elems(v);
  }
  if (!items) return 0;
  SP_GC_ROOT(items);
  *out = sp_oint_nil();
  for (sp_int i = 0; i < items->len; i++)
    if (sp_poly_rb_equal(items->data[i], x)) { *out = sp_oint_of(i); break; }
  return 1;
}

sp_PolyArray *sp_poly_hash_sum_arr(sp_RbVal v, sp_PolyArray *init) {
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT(init);
  sp_int init_len = init ? init->len : 0;
  sp_int hlen = (v.tag == SP_TAG_OBJ && v.v.p && sp_poly_is_hash_kind(v.cls_id)) ? sp_poly_length(v) : 0;
  if (hlen > (INTPTR_MAX - init_len) / 2) sp_oom_die();
  sp_int total = init_len + 2 * hlen;
  sp_PolyArray *out = total > 0 ? sp_PolyArray_new_cap(total) : sp_PolyArray_new();
  SP_GC_ROOT(out);
  if (init) for (sp_int i = 0; i < init->len; i++) sp_PolyArray_push(out, init->data[i]);
  if (v.tag == SP_TAG_OBJ && v.v.p && sp_poly_is_hash_kind(v.cls_id)) {
    sp_RbVal k = sp_box_nil(), val = sp_box_nil();
    SP_GC_ROOT_RBVAL(k); SP_GC_ROOT_RBVAL(val);
    for (sp_int i = 0; i < sp_poly_length(v); i++) {
      sp_poly_hash_pair(v, i, &k, &val);
      sp_PolyArray_push(out, k);
      sp_PolyArray_push(out, val);
    }
  }
  return out;
}

sp_SymPolyHash *sp_timev_deconstruct_all(sp_Time t) {
  sp_SymPolyHash *h = sp_SymPolyHash_new(); SP_GC_ROOT(h);
  sp_SymPolyHash_set(h, sp_sym_intern("year"), sp_box_int(sp_timev_year(t)));
  sp_SymPolyHash_set(h, sp_sym_intern("month"), sp_box_int(sp_timev_mon(t)));
  sp_SymPolyHash_set(h, sp_sym_intern("day"), sp_box_int(sp_timev_mday(t)));
  sp_SymPolyHash_set(h, sp_sym_intern("yday"), sp_box_int(sp_timev_yday(t)));
  sp_SymPolyHash_set(h, sp_sym_intern("wday"), sp_box_int(sp_timev_wday(t)));
  sp_SymPolyHash_set(h, sp_sym_intern("hour"), sp_box_int(sp_timev_hour(t)));
  sp_SymPolyHash_set(h, sp_sym_intern("min"), sp_box_int(sp_timev_min(t)));
  sp_SymPolyHash_set(h, sp_sym_intern("sec"), sp_box_int(sp_timev_sec(t)));
  sp_SymPolyHash_set(h, sp_sym_intern("subsec"),
                     t.tv_nsec == 0 ? sp_box_int(0)
                                    : sp_box_rational(sp_rational_new((sp_int)t.tv_nsec, 1000000000)));
  sp_SymPolyHash_set(h, sp_sym_intern("dst"), sp_box_bool(sp_timev_isdst(t) != 0));
  sp_SymPolyHash_set(h, sp_sym_intern("zone"), sp_box_str_new(sp_timev_zone(t)));
  return h;
}

sp_RbVal sp_poly_first(sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  SP_POLY_IO_AS_LINES(v);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FLOAT_RANGE && v.v.p) return sp_box_float(sp_frange_first_v((*(sp_FloatRange *)v.v.p)));
  sp_poly_enum_name_chk(v, "first");
  if (sp_rbval_is_string(v) || v.tag == SP_TAG_SYM)
    sp_raise_poly_nomethod("first", v);
  if (v.tag != SP_TAG_OBJ) return sp_box_nil();
  if (sp_poly_is_hash_kind(v.cls_id)) {
    if (!v.v.p || sp_poly_length(v) == 0) return sp_box_nil();
    sp_RbVal k = sp_box_nil(), val = sp_box_nil();
    SP_GC_ROOT_RBVAL(k); SP_GC_ROOT_RBVAL(val);
    sp_poly_hash_pair(v, 0, &k, &val);
    sp_PolyArray *pair = sp_PolyArray_new_cap(2);
    SP_GC_ROOT(pair);
    sp_PolyArray_push(pair, k);
    sp_PolyArray_push(pair, val);
    return sp_box_poly_array(pair);
  }
  /* a user class that includes Enumerable answers from its own elements; the
     array read below only knows containers, so it answered nil (#3875) */
  /* Range#first is the begin, with no emptiness check: (5..1).first is 5.
     Before the user_elems read, which materializes a Range and would answer
     nil for an empty one. */
  if (v.cls_id == SP_BUILTIN_RANGE) {
    /* a beginless one has no first element, as the typed Range#first says */
    if (((sp_Range *)v.v.p)->nobeg) sp_raise_cls("RangeError", "cannot get the first element of beginless range");
    return sp_box_int(((sp_Range *)v.v.p)->first);
  }
  /* a Float range answers its begin the same way, and has no elements to
     materialize: without this it fell through to the array read and answered
     nil (a boxed 1.5..2.5 reaching a run-time-typed callable, #4804) */
  if (v.cls_id == SP_BUILTIN_FLOAT_RANGE) return sp_box_float(((sp_FloatRange *)v.v.p)->first);
  if (v.cls_id == SP_BUILTIN_STR_RANGE) {   /* the String itself */
    sp_RbVal f = sp_poly_srange_end_box(v, 0);
    if (f.tag == SP_TAG_NIL) sp_raise_cls("RangeError", "cannot get the first element of beginless range");
    return f;
  }
  if (v.cls_id == SP_BUILTIN_OBJ_RANGE && v.v.p) return sp_orange_first((sp_ObjRange *)v.v.p);
  /* an Enumerator answers the first item it yields, running a generator
     only that far */
  if (v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p) return sp_enum_first_boxed(v);
  /* a program Enumerable's #each runs only to its first element, as CRuby's */
  { sp_RbVal g = sp_poly_user_gen(v);
    if (g.tag == SP_TAG_OBJ) return sp_enum_first_boxed(g); }
  { sp_PolyArray *ue = sp_poly_user_elems(v);
    if (ue) return ue->len > 0 ? ue->data[0] : sp_box_nil(); }
  /* any other object (a Struct, one with no #each) answers through its
     members or is first's NoMethodError, where it answered nil */
  if (v.cls_id >= 0) { sp_PolyArray *a = sp_poly_to_a_arr_as(v, "first", 0); return a->len > 0 ? a->data[0] : sp_box_nil(); }
  return sp_poly_arr_get(v, 0);
}

sp_RbVal sp_poly_last(sp_RbVal v) {
  if (sp_aseq_boxed_p(v)) return sp_aseq_last((sp_Enumerator *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FLOAT_RANGE && v.v.p) return sp_frange_poly_last((*(sp_FloatRange *)v.v.p));
  sp_poly_ary_chk(v, "last", 1);
  /* Range#last is the end, exclusivity untouched: (1...5).last is 5. A
     stepped range's last is the last element it enumerates. Before the
     user_elems read, which materializes the Range and would answer the
     exclusivity-adjusted element instead. */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RANGE) {
    sp_Range *rg = (sp_Range *)v.v.p;
    if (rg->fe || rg->noend || rg->step == 0 || rg->step == 1) return sp_range_last_box(*rg);
    sp_IntArray *ia = sp_range_to_ia(*rg);
    SP_GC_ROOT(ia);
    return ia->len ? sp_box_int(ia->data[ia->start + ia->len - 1]) : sp_box_nil();
  }
  /* a Float / String range answers its end, exclusivity untouched, like the
     Integer range above (#4804) */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FLOAT_RANGE)
    return sp_box_float(((sp_FloatRange *)v.v.p)->last);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STR_RANGE) {
    sp_RbVal l = sp_poly_srange_end_box(v, 1);
    if (l.tag == SP_TAG_NIL) sp_raise_cls("RangeError", "cannot get the last element of endless range");
    return l;
  }
  { sp_PolyArray *ue = v.tag == SP_TAG_OBJ ? sp_poly_user_elems(v) : NULL;
    if (ue) return ue->len > 0 ? ue->data[ue->len - 1] : sp_box_nil(); }
  sp_int n = sp_poly_length(v);
  return n > 0 ? sp_poly_arr_get(v, n - 1) : sp_box_nil();
}

sp_RbVal sp_poly_condvar_wait(sp_RbVal v, sp_RbVal mv, sp_bool has_t, sp_RbVal t) {
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(mv); SP_GC_ROOT_RBVAL(t);
  sp_condvar *cv = sp_poly_as_condvar(v, "wait");
  int timed = has_t && t.tag != SP_TAG_NIL;
  double s = timed ? sp_poly_time_interval(t) : 0.0;
  if (timed && s != s) sp_raise_cls("RangeError", "NaN out of Time range");
  if (timed && isinf(s) && s > 0) sp_raise_cls("RangeError", "Inf out of Time range");
  if (timed && s < 0.0) sp_raise_cls("ArgumentError", "time interval must not be negative");
  /* (a Monitor has no sleep of its own either: Kernel#sleep runs) */
  if (!(mv.tag == SP_TAG_OBJ && mv.cls_id == SP_BUILTIN_MUTEX && mv.v.p) || ((sp_mutex *)mv.v.p)->reentrant) {
    if (timed) sp_sleep(s); else sp_sleep_forever();
    return sp_box_int(0);
  }
  sp_mutex *m = (sp_mutex *)mv.v.p;
  /* the timed wait takes zero as the wait that does not park */
  return timed ? sp_CondVar_wait_timeout(cv, m, s) : sp_CondVar_wait(cv, m);
}

/* The Queue a boxed receiver of pop / shift / deq given keywords is: an
   Array takes the keyword Hash as its count, and a Hash's shift takes no
   argument, each raising as CRuby does */
static sp_queue *sp_poly_queue_pop_recv(sp_RbVal v, const char *name, int has_nb) {
  if (v.tag == SP_TAG_OBJ && name[0] != 'd' && sp_poly_is_array_kind(v.cls_id)) {
    if (has_nb) sp_raise_cls("ArgumentError", "wrong number of arguments (given 2, expected 0..1)");
    sp_raise_cls("TypeError", "no implicit conversion of Hash into Integer");
  }
  if (v.tag == SP_TAG_OBJ && name[0] == 's' && sp_poly_is_hash_kind(v.cls_id))
    sp_raise_cls("ArgumentError", has_nb ? "wrong number of arguments (given 2, expected 0)"
                                         : "wrong number of arguments (given 1, expected 0)");
  return sp_poly_as_queue(v, name);
}

/* ...and with a keyword Hash of any shape (`**h`, another key), which the
   Queue reads whole (sp_queue_pop_kw) */
sp_RbVal sp_poly_queue_pop_kw(sp_RbVal v, const char *name, int has_nb, sp_RbVal nb, sp_RbVal kw) {
  return sp_queue_pop_kw(sp_poly_queue_pop_recv(v, name, has_nb), has_nb, nb, kw);
}

/* push / enq / << on a boxed receiver given a keyword Hash of any shape:
   the Queue's (sp_queue_push_kw), answering the receiver or nil; an
   Array's << takes one argument */
sp_RbVal sp_poly_queue_push_kw(sp_RbVal v, const char *name, sp_RbVal x, int has_nb, sp_RbVal nb, sp_RbVal kw) {
  if (name[0] == '<' && !(v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_QUEUE) && sp_poly_responds_builtin(v, name))
    sp_raise_cls("ArgumentError", has_nb ? "wrong number of arguments (given 3, expected 1)"
                                         : "wrong number of arguments (given 2, expected 1)");
  return sp_queue_push_kw(sp_poly_as_queue(v, name), x, has_nb, nb, kw) ? v : sp_box_nil();
}

sp_RbVal sp_poly_queue_pop_timeout(sp_RbVal v, const char *name, int has_nb, sp_RbVal nb, sp_RbVal timeout) {
  sp_queue *q = sp_poly_queue_pop_recv(v, name, has_nb);
  int nbt = has_nb && sp_poly_truthy(nb);
  if (nbt && sp_poly_truthy(timeout)) sp_raise_cls("ArgumentError", "can't set a timeout if non_block is enabled");
  if (timeout.tag == SP_TAG_NIL) return nbt ? sp_Queue_pop_nb(q) : sp_Queue_pop(q);
  return sp_Queue_pop_timeout(q, sp_queue_timeout_f(timeout));
}

sp_RbVal sp_poly_queue_push_timeout(sp_RbVal v, const char *name, sp_RbVal x, int has_nb, sp_RbVal nb, sp_RbVal timeout) {
  if (name[0] == '<' && !(v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_QUEUE) && sp_poly_responds_builtin(v, name))
    sp_raise_cls("ArgumentError", has_nb ? "wrong number of arguments (given 3, expected 1)"
                                         : "wrong number of arguments (given 2, expected 1)");
  sp_queue *q = sp_poly_as_queue(v, name);
  sp_Queue_push_options_check(q, has_nb, 1);
  int nbt = has_nb && sp_poly_truthy(nb);
  if (nbt && sp_poly_truthy(timeout)) sp_raise_cls("ArgumentError", "can't set a timeout if non_block is enabled");
  if (timeout.tag == SP_TAG_NIL) {
    if (nbt) sp_Queue_push_nb(q, x); else sp_Queue_push(q, x);
    return v;
  }
  return sp_Queue_push_timeout(q, x, sp_queue_timeout_f(timeout)) ? v : sp_box_nil();
}

sp_RbVal sp_queue_pop_kw(sp_queue *q, int has_nb, sp_RbVal nb, sp_RbVal kw) {
  sp_RbVal timeout = sp_kwargs_one_key(kw, "timeout");
  int nbt = has_nb && sp_poly_truthy(nb);
  if (nbt && sp_poly_truthy(timeout)) sp_raise_cls("ArgumentError", "can't set a timeout if non_block is enabled");
  if (timeout.tag == SP_TAG_NIL) return nbt ? sp_Queue_pop_nb(q) : sp_Queue_pop(q);
  return sp_Queue_pop_timeout(q, sp_queue_timeout_f(timeout));
}

sp_queue *sp_queue_push_kw(sp_queue *q, sp_RbVal x, int has_nb, sp_RbVal nb, sp_RbVal kw) {
  /* a Queue's push takes one argument: a Hash with a key is one more */
  sp_Queue_push_options_check(q, has_nb, sp_poly_length(kw) > 0);
  sp_RbVal timeout = sp_kwargs_one_key(kw, "timeout");
  int nbt = has_nb && sp_poly_truthy(nb);
  if (nbt && sp_poly_truthy(timeout)) sp_raise_cls("ArgumentError", "can't set a timeout if non_block is enabled");
  if (timeout.tag == SP_TAG_NIL) {
    if (nbt) sp_Queue_push_nb(q, x); else sp_Queue_push(q, x);
    return q;
  }
  return sp_Queue_push_timeout(q, x, sp_queue_timeout_f(timeout)) ? q : NULL;
}

sp_PolyArray *sp_poly_keys(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ) switch (v.cls_id) {
    case SP_BUILTIN_STR_INT_HASH:  { sp_StrIntHash *h = (sp_StrIntHash*)v.v.p; return sp_poly_str_keys(h, h->order, h->len); }
    case SP_BUILTIN_STR_STR_HASH:  { sp_StrStrHash *h = (sp_StrStrHash*)v.v.p; return sp_poly_str_keys(h, h->order, h->len); }
    case SP_BUILTIN_INT_STR_HASH:  { sp_IntArray *k = sp_IntStrHash_keys((sp_IntStrHash*)v.v.p); SP_GC_ROOT(k); return sp_PolyArray_from_int_array(k); }
    case SP_BUILTIN_INT_INT_HASH:  { sp_IntArray *k = sp_IntIntHash_keys((sp_IntIntHash*)v.v.p); SP_GC_ROOT(k); return sp_PolyArray_from_int_array(k); }
    case SP_BUILTIN_STR_POLY_HASH: { sp_StrPolyHash *h = (sp_StrPolyHash*)v.v.p; return sp_poly_str_keys(h, h->order, h->len); }
    case SP_BUILTIN_SYM_POLY_HASH: { sp_IntArray *k = sp_SymPolyHash_keys((sp_SymPolyHash*)v.v.p); SP_GC_ROOT(k); sp_PolyArray *a = sp_PolyArray_new(); SP_GC_ROOT(a); for (sp_int i = 0; i < k->len; i++) sp_PolyArray_push(a, sp_box_sym((sp_sym)k->data[k->start + i])); return a; }
    case SP_BUILTIN_POLY_POLY_HASH: return sp_PolyPolyHash_keys((sp_PolyPolyHash*)v.v.p);
    case SP_BUILTIN_THREAD: return sp_Thread_tls_keys((sp_thread *)v.v.p);   /* Thread#keys: its fiber-local keys */
  }
  sp_raise_nomethod(sp_nomethod_msg("keys", v));   /* nil and the rest named as CRuby does */
  return NULL;  /* unreachable: sp_raise_cls is noreturn */
}

sp_PolyArray *sp_poly_values(sp_RbVal v) {
  /* a Struct read out of a container answers its member values, as the typed
     Struct does; it fell to the raise below */
  {
    sp_RbVal sv = sp_poly_struct_values(v);
    if (sv.tag != SP_TAG_NIL) return sp_poly_to_poly_array(sv);
  }
  if (v.tag == SP_TAG_OBJ) switch (v.cls_id) {
    case SP_BUILTIN_STR_INT_HASH:  { sp_IntArray *vv = sp_StrIntHash_values((sp_StrIntHash*)v.v.p); SP_GC_ROOT(vv); return sp_PolyArray_from_int_array(vv); }
    case SP_BUILTIN_STR_STR_HASH:  { sp_StrArray *vv = sp_StrStrHash_values((sp_StrStrHash*)v.v.p); SP_GC_ROOT(vv); return sp_PolyArray_from_str_array(vv); }
    case SP_BUILTIN_INT_STR_HASH:  { sp_StrArray *vv = sp_IntStrHash_values((sp_IntStrHash*)v.v.p); SP_GC_ROOT(vv); return sp_PolyArray_from_str_array(vv); }
    case SP_BUILTIN_INT_INT_HASH:  { sp_IntArray *vv = sp_IntIntHash_values((sp_IntIntHash*)v.v.p); SP_GC_ROOT(vv); return sp_PolyArray_from_int_array(vv); }
    case SP_BUILTIN_STR_POLY_HASH: return sp_StrPolyHash_values((sp_StrPolyHash*)v.v.p);
    case SP_BUILTIN_SYM_POLY_HASH: return sp_SymPolyHash_values((sp_SymPolyHash*)v.v.p);
    case SP_BUILTIN_POLY_POLY_HASH: return sp_PolyPolyHash_values((sp_PolyPolyHash*)v.v.p);
  }
  sp_raise_nomethod(sp_nomethod_msg("values", v));   /* nil and the rest named as CRuby does */
  return NULL;  /* unreachable: sp_raise_cls is noreturn */
}

sp_RbVal sp_poly_blk_conv(sp_RbVal v, int user_ok) {
  if (v.tag == SP_TAG_NIL || v.tag == SP_TAG_SYM ||
      (v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_PROC || v.cls_id == SP_BUILTIN_CURRY ||
                               v.cls_id == SP_BUILTIN_METHOD)))
    return v;
  if (v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id)) return sp_box_obj(sp_poly_hash_to_proc(v), SP_BUILTIN_PROC);
  if (sp_poly_is_user_obj(v)) {
    sp_RbVal a = sp_box_nil();
    SP_GC_ROOT_RBVAL(v);
    if (sp_obj_conv_fn && sp_obj_conv_fn((int)v.cls_id, v.v.p, 6, &a)) {
      if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_PROC) return a;
      const char *cn = sp_poly_class_name(v);
      sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Proc (%s#to_proc gives %s)", cn, cn, sp_poly_class_name(a)));
    }
    if (user_ok) return v;
  }
  (void)sp_poly_to_block(v);   /* a value with no conversion: its TypeError */
  return v;
}

int sp_round_half_code(sp_RbVal mode) {
  const char *m = NULL;
  if (mode.tag == SP_TAG_NIL) return -1;
  if (mode.tag == SP_TAG_SYM) m = sp_sym_to_s((sp_sym)mode.v.i);
  else m = sp_rbval_string_bytes(mode);
  if (m) {
    if (strcmp(m, "even") == 0) return 0;
    if (strcmp(m, "up") == 0) return 1;
    if (strcmp(m, "down") == 0) return 2;
  }
  sp_raise_cls("ArgumentError",
               sp_sprintf("invalid rounding mode: %s", m ? m : sp_poly_inspect(mode)));
  return -1;
}

sp_bool sp_exc_matches_splat(const char *raised, sp_RbVal list) {
  if (!(list.tag == SP_TAG_OBJ && sp_poly_is_array_kind(list.cls_id))) {
    if (list.tag == SP_TAG_CLASS)
      return sp_exc_cls_matches(raised, sp_class_val_name(list));
    sp_raise_cls("TypeError", "class or module required for rescue clause");
  }
  { sp_int n = sp_poly_length(list);
    for (sp_int i = 0; i < n; i++) {
      sp_RbVal e = sp_poly_arr_get(list, i);
      if (e.tag != SP_TAG_CLASS)
        sp_raise_cls("TypeError", "class or module required for rescue clause");
      if (sp_exc_cls_matches(raised, sp_class_val_name(e))) return TRUE;
    }
  }
  return FALSE;
}

sp_Exception *sp_syserr_new_v(sp_int argc, const sp_RbVal *av) {
  if (argc < 1 || argc > 3)
    sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %lld, expected 1..3)",
                                             (long long)argc));
  sp_RbVal msg = av[0], err = argc > 1 ? av[1] : sp_box_nil(), func = argc > 2 ? av[2] : sp_box_nil();
  if (argc == 1 && msg.tag == SP_TAG_INT) { err = msg; msg = sp_box_nil(); }
  SP_GC_ROOT_RBVAL(msg); SP_GC_ROOT_RBVAL(err); SP_GC_ROOT_RBVAL(func);
  const char *cls = "SystemCallError";
  sp_int num = 0;
  if (err.tag != SP_TAG_NIL) { num = sp_poly_arg_int_chk(err); cls = sp_errno_class_name((int)num); }
  const char *m = sp_poly_arg_str_or_null(msg);
  SP_GC_ROOT(m);
  const char *f = (m && func.tag != SP_TAG_NIL) ? sp_poly_to_s(func) : NULL;
  SP_GC_ROOT(f);
  const char *t = sp_syserr_text(err.tag != SP_TAG_NIL, num, f, m);
  SP_GC_ROOT(t);
  sp_Exception *e = sp_exc_new(cls, t);
  e->xkey = err;
  return e;
}

void sp_File_puts_val(sp_File *f, sp_RbVal v) {
  /* rooted while it renders: a fresh Array is held by this call alone, and
     an element's to_s allocates; an object answering to_ary is its Array */
  SP_GC_ROOT(f);
  SP_GC_ROOT_RBVAL(v);
  v = sp_poly_puts_operand(v);
  if (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id)) {
    sp_int n = sp_poly_length(v);
    for (sp_int i = 0; i < n; i++) sp_File_puts_val(f, sp_poly_arr_get(v, i));
    return;
  }
  /* a String keeps its byte length: an embedded NUL is a byte of the line */
  const char *bytes = sp_rbval_string_bytes(v);
  if (bytes) { sp_File_puts_bin(f, bytes); return; }
  {
    const char *sv = (v.tag == SP_TAG_NIL) ? "" : sp_poly_to_s(v);
    sp_File_puts(f, sv ? sv : "");
  }
}

sp_int sp_file_delete_splat(sp_RbVal args) {
  sp_PolyArray *paths = sp_PolyArray_splat(sp_poly_to_poly_array(args));
  SP_GC_ROOT(paths);
  /* Convert every argument before the first unlink. A conversion can
     mutate the caller's Array as well as any of its Strings. */
  for (sp_int i = 0; i < paths->len; i++) {
    const char *bytes = sp_poly_arg_path(paths->data[i]);
    sp_file_path_check(bytes);
    sp_PolyArray_set(paths, i, SP_SEBOX(sp_file_path_snapshot(bytes)));
  }
  for (sp_int i = 0; i < paths->len; i++)
    sp_file_delete(sp_rbval_string_bytes(paths->data[i]));
  return paths->len;
}

sp_StrArray *sp_dir_glob_multi(sp_RbVal pats) {
  SP_GC_ROOT_RBVAL(pats);
  sp_StrArray *out = sp_StrArray_new();
  SP_GC_ROOT(out);
  sp_PolyArray *ps = sp_enum_items_from(pats);
  SP_GC_ROOT(ps);
  for (sp_int i = 0; ps && i < ps->len; i++) {
    sp_RbVal pv = ps->data[i];
    const char *pat = sp_rbval_is_string(pv) ? sp_rbval_string_bytes(pv) : NULL;
    if (!pat) continue;
    sp_StrArray *one = sp_dir_glob(pat);
    SP_GC_ROOT(one);
    for (sp_int j = 0; one && j < one->len; j++)
      sp_StrArray_push_e(out, sp_StrArray_get_e(one, j));
  }
  return out;
}

sp_StrArray *sp_dir_glob_multi_dot(sp_RbVal pats) {
  SP_GC_ROOT_RBVAL(pats);
  sp_PolyArray *ps = sp_enum_items_from(pats);
  SP_GC_ROOT(ps);
  sp_StrArray *out = sp_StrArray_new();
  SP_GC_ROOT(out);
  for (sp_int i = 0; ps && i < ps->len; i++) {
    sp_StrArray *one = sp_dir_glob_dot(sp_poly_arg_path(ps->data[i]));
    SP_GC_ROOT(one);
    for (sp_int j = 0; one && j < one->len; j++)
      sp_StrArray_push_e(out, sp_StrArray_get_e(one, j));
  }
  return out;
}

sp_PolyArray *sp_orange_walk_n(const sp_ObjRange *r, sp_int n, int one_more) {
  SP_GC_ROOT(r);
  sp_PolyArray *a = sp_PolyArray_new(); SP_GC_ROOT(a);
  if (n == 0) return a;
  sp_RbVal v = sp_orange_walk_start(r); SP_GC_ROOT_RBVAL(v);
  int st = 0;
  while (a->len < n && (st = sp_orange_walk_on(r, v)) != 0) {
    sp_PolyArray_push(a, v);
    if (st == 2) break;
    if (a->len < n || one_more) v = sp_orange_walk_succ(v);
  }
  if (one_more && a->len == n && st == 1) (void)sp_orange_walk_on(r, v);
  return a;
}

sp_bool sp_orange_cover(const sp_ObjRange *r, sp_RbVal v) {
  SP_GC_ROOT(r); SP_GC_ROOT_RBVAL(v);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OBJ_RANGE && v.v.p) {
    const sp_ObjRange *o = (const sp_ObjRange *)v.v.p;
    if (r->first.tag != SP_TAG_NIL && o->first.tag == SP_TAG_NIL) return FALSE;
    if (r->last.tag != SP_TAG_NIL && o->last.tag == SP_TAG_NIL) return FALSE;
    if (o->first.tag != SP_TAG_NIL && o->last.tag != SP_TAG_NIL && !sp_orange_le(o->first, o->last, (int)o->excl)) return FALSE;
    if (o->first.tag != SP_TAG_NIL && !sp_orange_cover(r, o->first)) return FALSE;
    if (r->last.tag == SP_TAG_NIL) return TRUE;
    if (r->excl == o->excl || !r->excl) return sp_orange_le(o->last, r->last, 0);
    return sp_orange_le(o->last, r->last, 1);
  }
  if (r->first.tag != SP_TAG_NIL && !sp_orange_le(r->first, v, 0)) return FALSE;
  if (r->last.tag == SP_TAG_NIL) return TRUE;
  return sp_orange_le(v, r->last, (int)r->excl);
}

sp_bool sp_orange_include(const sp_ObjRange *r, sp_RbVal v) {
  SP_GC_ROOT(r); SP_GC_ROOT_RBVAL(v);
  int fo = r->first.tag == SP_TAG_OBJ && r->first.cls_id >= 0;
  int lo = r->last.tag == SP_TAG_OBJ && r->last.cls_id >= 0;
  if ((!fo && !lo) || sp_orange_end_linear(r->first) || sp_orange_end_linear(r->last) ||
      sp_orange_end_to_int(r->first) || sp_orange_end_to_int(r->last))
    return !(v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OBJ_RANGE) && sp_orange_cover(r, v);
  if (r->first.tag == SP_TAG_NIL || r->last.tag == SP_TAG_NIL)
    sp_raise_cls("TypeError", "cannot determine inclusion in beginless/endless ranges");
  sp_RbVal m = sp_orange_walk_start(r); SP_GC_ROOT_RBVAL(m);
  int st;
  while ((st = sp_orange_walk_on(r, m)) != 0) {
    if (sp_poly_rb_equal(m, v)) return TRUE;
    if (st == 2) break;
    m = sp_orange_walk_succ(m);
  }
  return FALSE;
}

sp_PolyArray *sp_poly_enum_recv_arr(sp_RbVal v, const char *nm) {
  SP_GC_ROOT_RBVAL(v);
  if (v.tag != SP_TAG_OBJ) sp_raise_nomethod(sp_nomethod_msg(nm, v));
  if (!(sp_poly_is_array_kind(v.cls_id) || sp_poly_is_hash_kind(v.cls_id) ||
        v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_STR_RANGE || v.cls_id == SP_BUILTIN_OBJ_RANGE ||
        (v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p))) {
    sp_RbVal sv = sp_poly_struct_values(v);
    if (sv.tag == SP_TAG_OBJ && sv.cls_id == SP_BUILTIN_POLY_ARRAY) return (sp_PolyArray *)sv.v.p;
    sp_PolyArray *ue = sp_poly_user_elems(v);
    if (ue) return ue;
    sp_raise_nomethod(sp_nomethod_msg(nm, v));
  }
  return sp_poly_to_a_arr(v);
}

sp_SymPolyHash *sp_seed_sym_hash_arg(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_SYM_POLY_HASH)
    return (sp_SymPolyHash *)v.v.p;
  if (v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id)) {
    SP_GC_ROOT_RBVAL(v);
    sp_PolyArray *pairs = sp_enum_items_from(v);
    SP_GC_ROOT(pairs);
    sp_SymPolyHash *h = sp_SymPolyHash_new();
    SP_GC_ROOT(h);
    for (sp_int i = 0; pairs && i < pairs->len; i++) {
      sp_RbVal pair = pairs->data[i], k = sp_poly_arr_get(pair, 0);
      if (k.tag != SP_TAG_SYM)
        sp_raise_cls("TypeError",
                     "a Hash[Symbol, ...] parameter was passed a hash with a non-Symbol key");
      sp_SymPolyHash_set(h, (sp_sym)k.v.i, sp_poly_arr_get(pair, 1));
    }
    return h;
  }
  return sp_poly_as_sym_hash(v);
}

sp_PolyArray *sp_poly_struct_members(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && sp_obj_to_h_fn) {
    sp_RbVal h = sp_obj_to_h_fn(v);
    if (h.tag == SP_TAG_OBJ && h.cls_id == SP_BUILTIN_SYM_POLY_HASH) {
      sp_IntArray *k = sp_SymPolyHash_keys((sp_SymPolyHash *)h.v.p);
      SP_GC_ROOT(k);
      sp_PolyArray *a = sp_PolyArray_new(); SP_GC_ROOT(a);
      for (sp_int i = 0; i < k->len; i++) sp_PolyArray_push(a, sp_box_sym((sp_sym)k->data[k->start + i]));
      return a;
    }
  }
  sp_raise_nomethod(sp_nomethod_msg("members", v));
  return NULL;
}

sp_RbVal sp_poly_compact_val(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id)) {
    SP_GC_ROOT_RBVAL(v);
    if (!v.v.p) return sp_box_obj(sp_PolyPolyHash_new(), SP_BUILTIN_POLY_POLY_HASH);
    if (v.cls_id == SP_BUILTIN_POLY_POLY_HASH) {
      sp_PolyPolyHash *src = (sp_PolyPolyHash *)v.v.p;
      sp_PolyPolyHash *r = (sp_PolyPolyHash *)sp_gc_alloc(
          sizeof(sp_PolyPolyHash), sp_PolyPolyHash_fin, sp_PolyPolyHash_scan);
      SP_GC_ROOT(r);
      sp_int keep = 0;
      for (sp_int i = 0; i < src->len; i++)
        if (src->vals[src->order[i]].tag != SP_TAG_NIL) keep++;
      sp_PolyPolyHash_init_cap(r, keep > 0 ? sp_hash_cap_for(keep) : SP_HASH_INIT_CAP);
      r->default_v = src->default_v;
      r->dproc = src->dproc;
      r->dproc_self = src->dproc_self;
      r->ident = src->ident;
      sp_int w = 0;
      for (sp_int i = 0; i < src->len; i++) {
        sp_int oi = src->order[i];
        if (src->vals[oi].tag == SP_TAG_NIL) continue;
        sp_int idx = (sp_int)(src->hs[oi] & r->mask);
        while (r->occ[idx]) idx = (idx + 1) & r->mask;
        r->keys[idx] = src->keys[oi];
        r->vals[idx] = src->vals[oi];
        r->hs[idx] = src->hs[oi];
        r->occ[idx] = TRUE;
        r->order[w++] = idx;
      }
      r->len = w;
      return sp_box_obj(r, SP_BUILTIN_POLY_POLY_HASH);
    }
    /* Non-PolyPolyHash layouts have primitive keys (no Ruby callbacks).
       Count non-nil entries in O(len) without boxing keys (iterating order[]
       when sparse so bulk-deleted tables stay O(len), not O(cap)). */
    sp_int keep = 0;
    switch (v.cls_id) {
      case SP_BUILTIN_STR_INT_HASH: {
        sp_StrIntHash *x = (sp_StrIntHash *)v.v.p;
        if (!x->vnil) keep = x->len;
        else if (x->cap <= SP_HASH_INIT_CAP || x->len * 4 >= x->cap) {
          for (sp_int i = 0; i < x->cap; i++) if (x->keys[i] && !sp_nilbit_get(x->vnil, i)) keep++;
        } else {
          for (sp_int i = 0; i < x->len; i++) {
            sp_int idx = sp_StrIntHash_find_slot(x, x->order[i]);
            if (idx >= 0 && !sp_nilbit_get(x->vnil, idx)) keep++;
          }
        }
        break;
      }
      case SP_BUILTIN_INT_INT_HASH: {
        sp_IntIntHash *x = (sp_IntIntHash *)v.v.p;
        if (!x->vnil) keep = x->len;
        else if (x->cap <= SP_HASH_INIT_CAP || x->len * 4 >= x->cap) {
          for (sp_int i = 0; i < x->cap; i++) if (x->used[i] && !sp_nilbit_get(x->vnil, i)) keep++;
        } else {
          for (sp_int i = 0; i < x->len; i++) {
            sp_int idx = sp_IntIntHash_find_slot(x, x->order[i]);
            if (idx >= 0 && !sp_nilbit_get(x->vnil, idx)) keep++;
          }
        }
        break;
      }
      case SP_BUILTIN_STR_STR_HASH: {
        sp_StrStrHash *x = (sp_StrStrHash *)v.v.p;
        if (x->cap <= SP_HASH_INIT_CAP || x->len * 4 >= x->cap) {
          for (sp_int i = 0; i < x->cap; i++) if (x->keys[i] && x->vals[i]) keep++;
        } else {
          for (sp_int i = 0; i < x->len; i++) {
            sp_int idx = sp_StrStrHash_find_slot(x, x->order[i]);
            if (idx >= 0 && x->vals[idx]) keep++;
          }
        }
        break;
      }
      case SP_BUILTIN_INT_STR_HASH: {
        sp_IntStrHash *x = (sp_IntStrHash *)v.v.p;
        if (x->cap <= SP_HASH_INIT_CAP || x->len * 4 >= x->cap) {
          for (sp_int i = 0; i < x->cap; i++) if (x->used[i] && x->vals[i]) keep++;
        } else {
          for (sp_int i = 0; i < x->len; i++) {
            sp_int idx = sp_IntStrHash_find_slot(x, x->order[i]);
            if (idx >= 0 && x->vals[idx]) keep++;
          }
        }
        break;
      }
      case SP_BUILTIN_STR_POLY_HASH: {
        sp_StrPolyHash *x = (sp_StrPolyHash *)v.v.p;
        if (x->cap <= SP_HASH_INIT_CAP || x->len * 4 >= x->cap) {
          for (sp_int i = 0; i < x->cap; i++) if (x->keys[i] && x->vals[i].tag != SP_TAG_NIL) keep++;
        } else {
          for (sp_int i = 0; i < x->len; i++) {
            sp_int idx = sp_StrPolyHash_slot_ord(x, x->order[i]);
            if (idx >= 0 && x->vals[idx].tag != SP_TAG_NIL) keep++;
          }
        }
        break;
      }
      case SP_BUILTIN_SYM_POLY_HASH: {
        sp_SymPolyHash *x = (sp_SymPolyHash *)v.v.p;
        if (x->cap <= SP_HASH_INIT_CAP || x->len * 4 >= x->cap) {
          for (sp_int i = 0; i < x->cap; i++) if (x->keys[i] >= 0 && x->vals[i].tag != SP_TAG_NIL) keep++;
        } else {
          for (sp_int i = 0; i < x->len; i++) {
            sp_int idx = sp_SymPolyHash_find_slot(x, x->order[i]);
            if (idx >= 0 && x->vals[idx].tag != SP_TAG_NIL) keep++;
          }
        }
        break;
      }
      default: break;
    }
    sp_PolyPolyHash *h = keep > 0 ? sp_PolyPolyHash_new_cap(keep) : sp_PolyPolyHash_new();
    SP_GC_ROOT(h);
    sp_strpoly_dproc_t str_fn = NULL;
    sp_sympoly_dproc_t sym_fn = NULL;
    void *dp_env = NULL;
    SP_GC_ROOT(dp_env);
    switch (v.cls_id) {
      case SP_BUILTIN_STR_INT_HASH: { sp_StrIntHash *x = (sp_StrIntHash *)v.v.p; h->default_v = x->default_nil ? sp_box_nil() : sp_box_int(x->default_v); break; }
      case SP_BUILTIN_STR_STR_HASH: h->default_v = SP_SEBOX(((sp_StrStrHash *)v.v.p)->default_v); break;
      case SP_BUILTIN_INT_STR_HASH: h->default_v = SP_SEBOX(((sp_IntStrHash *)v.v.p)->default_v); break;
      case SP_BUILTIN_INT_INT_HASH: { sp_IntIntHash *x = (sp_IntIntHash *)v.v.p; h->default_v = x->default_nil ? sp_box_nil() : sp_box_int(x->default_v); break; }
      case SP_BUILTIN_STR_POLY_HASH: {
        sp_StrPolyHash *x = (sp_StrPolyHash *)v.v.p;
        h->default_v = x->default_v;
        str_fn = x->dproc;
        dp_env = x->dproc_self;
        break;
      }
      case SP_BUILTIN_SYM_POLY_HASH: {
        sp_SymPolyHash *x = (sp_SymPolyHash *)v.v.p;
        h->default_v = x->default_v;
        h->ident = x->ident;
        sym_fn = x->dproc;
        dp_env = x->dproc_self;
        break;
      }
      default: break;
    }
    if (str_fn || sym_fn) {
      if (sp_hash_default_is_proc(dp_env)) {
        /* Detach Ruby Proc directly so mutating source.default_proc cannot
           affect the copy and foreign keys (e.g. copy[123]) invoke the proc. */
        h->dproc = sp_dyn_hash_dproc;
        sp_gc_wb((void *)h);
        h->dproc_self = dp_env;
      } else {
        sp_poly_hash_detached_dproc_ctx *ctx = (sp_poly_hash_detached_dproc_ctx *)sp_gc_alloc(
            sizeof(*ctx), NULL, sp_poly_hash_detached_dproc_ctx_scan);
        ctx->source = v;
        if (str_fn) ctx->fn.str_fn = str_fn;
        else ctx->fn.sym_fn = sym_fn;
        ctx->env = dp_env;
        h->dproc = sp_poly_hash_detached_dproc_bridge;
        sp_gc_wb((void *)h);
        h->dproc_self = ctx;
      }
    }
    if (sp_poly_length(v) > 0) {
      sp_RbVal k = sp_box_nil(), val = sp_box_nil();
      SP_GC_ROOT_RBVAL(k); SP_GC_ROOT_RBVAL(val);
      for (sp_int i = 0; i < sp_poly_length(v); i++) {
        sp_poly_hash_pair(v, i, &k, &val);
        if (val.tag != SP_TAG_NIL) sp_PolyPolyHash_set(h, k, val);
      }
    }
    return sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
  }
  return sp_box_poly_array(sp_poly_compact(v));
}

/* The answer of a stored find, filter_map, flat_map, partition, group_by,
   min_by or max_by Enumerator driven by `.with_index { }`, from the elements
   the block was given and its answers, as the method with that block
   answers. The block has run for each element. */
static sp_RbVal sp_enum_with_index_by_method(const char *m, sp_PolyArray *items, sp_PolyArray *mapped) {
  SP_GC_ROOT(items); SP_GC_ROOT(mapped);
  sp_int n = items->len < mapped->len ? items->len : mapped->len;
  if (!strcmp(m, "find")) {
    for (sp_int i = 0; i < n; i++) if (sp_poly_truthy(mapped->data[i])) return items->data[i];
    return sp_box_nil();
  }
  if (!strcmp(m, "min_by") || !strcmp(m, "max_by")) {
    if (n == 0) return sp_box_nil();
    int want = !strcmp(m, "min_by") ? -1 : 1;
    sp_int best = 0;
    for (sp_int i = 1; i < n; i++) {
      sp_oint c = sp_sort_key_cmp(mapped->data[i], mapped->data[best]);
      if (c.nil) sp_raise_cls("ArgumentError", sp_sprintf("comparison of %s with %s failed",
                     sp_poly_class_name(mapped->data[i]), sp_poly_cmp_err_repr(mapped->data[best])));
      if (c.v == want) best = i;
    }
    return items->data[best];
  }
  if (!strcmp(m, "group_by")) {
    sp_PolyPolyHash *h = sp_PolyPolyHash_new(); SP_GC_ROOT(h);
    for (sp_int i = 0; i < n; i++) {
      sp_RbVal k = mapped->data[i];
      sp_RbVal g = sp_PolyPolyHash_get(h, k);
      if (g.tag == SP_TAG_NIL) { g = sp_box_poly_array(sp_PolyArray_new()); sp_PolyPolyHash_set(h, k, g); }
      sp_PolyArray_push((sp_PolyArray *)g.v.p, items->data[i]);
    }
    return sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
  }
  sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
  if (!strcmp(m, "partition")) {
    sp_PolyArray *t = sp_PolyArray_new(); SP_GC_ROOT(t);
    sp_PolyArray *f = sp_PolyArray_new(); SP_GC_ROOT(f);
    for (sp_int i = 0; i < n; i++) sp_PolyArray_push(sp_poly_truthy(mapped->data[i]) ? t : f, items->data[i]);
    sp_PolyArray_push(r, sp_box_poly_array(t)); sp_PolyArray_push(r, sp_box_poly_array(f));
    return sp_box_poly_array(r);
  }
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal v = mapped->data[i];
    if (!strcmp(m, "filter_map")) { if (sp_poly_truthy(v)) sp_PolyArray_push(r, v); }
    else if (v.tag == SP_TAG_OBJ && v.v.p && sp_poly_is_array_kind(v.cls_id)) {
      /* flat_map: an Array is spliced (a program object's to_ary was taken
         at its block's return, sp_enum_with_index_copy) */
      sp_int len = sp_poly_arr_len_ex(v);
      for (sp_int j = 0; j < len; j++) sp_PolyArray_push(r, sp_poly_arr_get(v, j));
    }
    else sp_PolyArray_push(r, v);
  }
  return sp_box_poly_array(r);
}

sp_Enumerator *sp_enum_named(sp_Enumerator *e, const char *m) {
  if (!e || e->gen || e->fib || e->live || e->str_tail || e->walk_buf || e->is_product || e->is_bsearch) return e;
  sp_Enumerator *n = sp_Enumerator_dup_unfrozen(e);
  n->meth = m; n->cursor = 0; n->peeked = FALSE;
  return n;
}
static int sp_enum_bang_name(const char *m) {
  static const char *const names[] = { "map!", "collect!", "sort_by!", "select!", "filter!", "keep_if", "reject!", "delete_if" };
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) if (!strcmp(m, names[i])) return 1;
  return 0;
}
/* A frozen source raises before the block runs, as the method's each does */
static void sp_enum_bang_frozen_check(sp_RbVal src) {
  int is_hash = src.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(src.cls_id);
  if (is_hash ? sp_gc_is_frozen(src.v.p) : sp_poly_array_frozen(src)) {
    if (is_hash) sp_raise_frozen_hash_at(src.v.p, src.cls_id);
    else sp_raise_frozen_array_at(src.v.p, src.cls_id);
  }
}
int sp_enum_with_index_copies(sp_Enumerator *e) {
  const char *m = e ? e->meth : NULL;
  if (!m) return 0;
  if (sp_enum_bang_name(m)) sp_enum_bang_frozen_check(e->source);
  if (!strcmp(m, "flat_map") || !strcmp(m, "collect_concat")) return 1;
  return !strcmp(m, "group_by") ? 2 : 0;
}
sp_RbVal sp_enum_with_index_copy(int mode, sp_RbVal v) {
  if (mode == 2) return sp_rbval_is_string(v) ? sp_box_str_new(sp_str_dup(sp_poly_unbox_s(v))) : v;
  /* a program's object is converted here, at its block's return, as
     CRuby's flat_map converts each value before the next call: its to_ary
     Array is copied, a nil keeps the object, another answer raises */
  if (v.tag == SP_TAG_OBJ && v.v.p && v.cls_id >= 0 && !sp_poly_is_array_kind(v.cls_id) && sp_obj_to_ary_fn) {
    SP_GC_ROOT_RBVAL(v);
    sp_RbVal a = sp_obj_to_ary_fn(v);
    if (a.tag == SP_TAG_NIL) return v;
    if (!(a.tag == SP_TAG_OBJ && a.v.p && sp_poly_is_array_kind(a.cls_id)))
      sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Array (%s#to_ary gives %s)",
                   sp_poly_class_name(v), sp_poly_class_name(v), sp_poly_class_name(a)));
    v = a;
  }
  if (v.tag != SP_TAG_OBJ || !v.v.p || !sp_poly_is_array_kind(v.cls_id)) return v;
  SP_GC_ROOT_RBVAL(v);
  sp_int len = sp_poly_arr_len_ex(v);
  sp_PolyArray *r = sp_PolyArray_new_cap(len); SP_GC_ROOT(r);
  for (sp_int j = 0; j < len; j++) sp_PolyArray_push(r, sp_poly_arr_get(v, j));
  return sp_box_poly_array(r);
}
/* A blockless map!, collect!, sort_by!, select!, filter!, keep_if,
   reject! or delete_if (sp_enum_bang_new) driven by `.with_index { }`:
   the block's values change the source as the method's each changes it,
   and the answer is the method's: the source, or nil for a select! or a
   reject! that removed nothing. `items` are the elements the block was
   given (a Hash's [key, value] pairs). Answers 0 in *done for another
   Enumerator. */
static sp_RbVal sp_enum_with_index_bang(sp_Enumerator *e, sp_PolyArray *items, sp_PolyArray *mapped, int *done) {
  const char *m = e->meth;
  int map = !strcmp(m, "map!") || !strcmp(m, "collect!"), sort = !strcmp(m, "sort_by!");
  int sel = !strcmp(m, "select!") || !strcmp(m, "filter!"), rej = !strcmp(m, "reject!");
  int keep = sel || !strcmp(m, "keep_if");
  *done = sp_enum_bang_name(m);
  if (!*done) return sp_box_nil();
  sp_RbVal src = e->source; SP_GC_ROOT_RBVAL(src);
  int is_hash = src.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(src.cls_id);
  sp_enum_bang_frozen_check(src);
  /* (the values replace the elements as a whole, as sort_by!'s order does:
     a typed Array source takes values of another kind) */
  if (map) {
    sp_int n = sp_poly_length(src);
    sp_PolyArray *r = sp_PolyArray_new_cap(n); SP_GC_ROOT(r);
    for (sp_int i = 0; i < n; i++) sp_PolyArray_push(r, i < mapped->len ? mapped->data[i] : sp_poly_arr_get(src, i));
    sp_poly_replace_any(src, sp_box_poly_array(r));
    return src;
  }
  if (sort) {
    sp_poly_replace_any(src, sp_box_poly_array(sp_PolyArray_by_keys_ck(items, mapped)));
    return src;
  }
  sp_int removed = 0;
  for (sp_int i = 0; i < items->len && i < mapped->len; i++) {
    if (sp_poly_truthy(mapped->data[i]) == keep) continue;
    if (is_hash) sp_poly_delete_key(src, sp_poly_arr_get(items->data[i], 0));
    else sp_poly_delete_at(src, i - removed);
    removed++;
  }
  return (sel || rej) && removed == 0 ? sp_box_nil() : src;
}
sp_RbVal sp_enum_with_index_kept(sp_Enumerator *e, sp_PolyArray *items, sp_PolyArray *mapped) {
  SP_GC_ROOT(e); SP_GC_ROOT(items); SP_GC_ROOT(mapped);
  const char *m = e ? e->meth : NULL;
  if (m) {
    int done = 0;
    sp_RbVal r = sp_enum_with_index_bang(e, items, mapped, &done);
    if (done) return r;
  }
  int keep = m && (!strcmp(m, "select") || !strcmp(m, "filter") || !strcmp(m, "find_all"));
  int drop = m && !strcmp(m, "reject");
  /* sort_by answers the elements in the order of their keys, the block's
     answers; each_with_object its memo, held as the value its each
     returns */
  if (m && !strcmp(m, "sort_by")) return sp_box_poly_array(sp_PolyArray_by_keys_ck(items, mapped));
  if (m && !strcmp(m, "each_with_object")) return e->gen_result;
  /* (detect and collect_concat are find and flat_map by their other names) */
  if (m && (!strcmp(m, "detect") || !strcmp(m, "collect_concat")))
    return sp_enum_with_index_by_method(m[0] == 'd' ? "find" : "flat_map", items, mapped);
  if (m && (!strcmp(m, "find") || !strcmp(m, "filter_map") || !strcmp(m, "flat_map") ||
            !strcmp(m, "partition") || !strcmp(m, "group_by") ||
            !strcmp(m, "min_by") || !strcmp(m, "max_by")))
    return sp_enum_with_index_by_method(m, items, mapped);
  if (!keep && !drop) return sp_enum_with_index_result(e, mapped);
  sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
  for (sp_int i = 0; i < items->len && i < mapped->len; i++)
    if (sp_poly_truthy(mapped->data[i]) == keep) sp_PolyArray_push(r, items->data[i]);
  sp_RbVal src = e->source;
  if (src.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(src.cls_id) && strcmp(m, "find_all"))
    return sp_poly_to_h_m(sp_box_poly_array(r));
  return sp_box_poly_array(r);
}

sp_Enumerator *sp_enum_step_labeled(sp_Enumerator *e, sp_RbVal src, const char *op, const sp_RbVal *lims, int n) {
  SP_GC_ROOT(e); SP_GC_ROOT_RBVAL(src);
  /* the label is built before the stores, whose barrier it must follow */
  const char *a = sp_poly_inspect(lims[0]);
  SP_GC_ROOT_STR(a);
  const char *b2 = n == 2 ? sp_poly_inspect(lims[1]) : NULL;
  SP_GC_ROOT_STR(b2);
  const char *m = n == 2 ? sp_sprintf("%s(%s, %s)", op, a, b2) : sp_sprintf("%s(%s)", op, a);
  SP_GC_ROOT_STR(m);
  sp_gc_wb((void *)e);
  e->source = src; e->has_src = TRUE;
  e->meth = m;
  return e;
}

/* A blockless Range#step over Times: the Enumerator CRuby answers
   (#<Enumerator: t1..t2:step(5)>, of no size), walking as far as it is read,
   so an endless Range's is pulled a Time at a time. */
typedef struct { sp_RbVal rng, step; } sp_trange_step_cap;
static void sp_trange_step_cap_scan(void *p) {
  sp_trange_step_cap *cap = (sp_trange_step_cap *)p;
  sp_mark_rbval(cap->rng); sp_mark_rbval(cap->step);
}
static void sp_trange_step_gen(sp_Fiber *f) {
  sp_trange_step_cap *cap = (sp_trange_step_cap *)f->user_data;
  const sp_TimeRange *r = (const sp_TimeRange *)cap->rng.v.p;
  sp_Time *t = r->first;
  SP_GC_ROOT(t);
  /* a step that is no number is refused when the walk starts, as Time#+ refuses it */
  sp_RbVal st = cap->step;
  if (!(st.tag == SP_TAG_INT || st.tag == SP_TAG_FLT || st.tag == SP_TAG_BIGINT || sp_poly_is_rational(st)))
    sp_raise_cls("TypeError", sp_sprintf("can't convert %s into an exact number", sp_poly_class_name(st)));
  double secs = sp_poly_to_f_with_rational(st);
  while (sp_trange_step_on(r, t, secs)) {
    sp_Fiber_yield(sp_box_time(t));
    t = sp_trange_step_next(r, t, secs);
  }
  f->yielded_value = cap->rng;   /* the walk answers the Range */
}
sp_Enumerator *sp_trange_step_enum(sp_TimeRange *r, sp_RbVal step) {
  SP_GC_ROOT(r); SP_GC_ROOT_RBVAL(step);
  sp_trange_step_check(r);
  sp_trange_step_cap *cap = (sp_trange_step_cap *)sp_gc_alloc(sizeof *cap, NULL, sp_trange_step_cap_scan);
  SP_GC_ROOT(cap);
  cap->rng = sp_box_trange(r);
  cap->step = step;
  sp_Enumerator *e = sp_Enumerator_new_gen(sp_trange_step_gen, cap, sp_box_nil());
  return sp_enum_size_nil(sp_enum_step_labeled(e, cap->rng, "step", &step, 1));
}

/* ...on a boxed Range of Times */
sp_RbVal sp_trange_step_send(sp_TimeRange *r, sp_RbVal step) {
  return sp_box_obj(sp_trange_step_enum(r, step), SP_BUILTIN_ENUMERATOR);
}

sp_Enumerator *sp_Enumerator_new_from_rev(sp_RbVal arr) {
  SP_GC_ROOT_RBVAL(arr);   /* published into the enumerator below, after several allocations */
  if (sp_poly_io_lines_p(arr)) return sp_io_each_enumerator((sp_File *)arr.v.p, SPL("reverse_each"));
  /* an Integer Range walks back from its end: an endless one has none to
     start from (CRuby's TypeError), and a beginless one walks down without
     end, as it is pulled */
  if (arr.tag == SP_TAG_OBJ && arr.cls_id == SP_BUILTIN_RANGE && arr.v.p) {
    sp_Range *r = (sp_Range *)arr.v.p;
    if (r->noend && !r->fe) sp_range_nil_begin_raise();
    if (r->nobeg && !r->fe && (r->step == 0 || r->step == 1) && !(r->excl && r->last == INTPTR_MIN)) {
      sp_endless_range_cap *cap = (sp_endless_range_cap *)sp_gc_alloc(sizeof *cap, NULL, NULL);
      SP_GC_ROOT(cap);
      cap->first = r->excl ? r->last - 1 : r->last; cap->step = -1;
      sp_Enumerator *e = sp_Enumerator_new_gen(sp_endless_range_gen, cap, sp_box_float(INFINITY));
      e->source = arr; e->meth = SPL("reverse_each");
      return e;
    }
  }
  { sp_Enumerator *le = sp_range_long_enum(arr, 1); if (le) return le; }
  sp_PolyArray *items = sp_enum_items_from(arr);
  SP_GC_ROOT(items);
  if (items) {
    for (sp_int i = 0, j = items->len - 1; i < j; i++, j--) {
      sp_RbVal t = items->data[i]; items->data[i] = items->data[j]; items->data[j] = t;
    }
  }
  sp_Enumerator *e = (sp_Enumerator *)sp_gc_alloc(sizeof(sp_Enumerator), NULL, sp_Enumerator_scan);
  e->items = items; e->cursor = 0; e->gen = NULL; e->gen_cap = NULL; e->fib = NULL; e->peeked = FALSE; e->size = sp_box_nil(); e->feed = sp_box_nil(); e->has_feed = FALSE; e->gen_result = sp_box_nil(); e->source = arr; e->meth = SPL("reverse_each");
  return sp_enum_src_size(e, arr);
}

sp_RbVal sp_yield_array_item(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_POLY_ARRAY && v.v.p)
    return sp_box_poly_array(sp_PolyArray_dup(v.v.p));
  return sp_yielded_packed(SP_PAIR_EACH, v)
         ? sp_box_poly_array(sp_yielded_args(SP_PAIR_EACH, v)) : v;
}

sp_PolyArray *sp_Enumerator_to_a_yielded(sp_Enumerator *e, sp_bool as_args) {
  int pair = e ? e->yields_pair : 0;
  sp_PolyArray *items = sp_enum_to_a(e, TRUE);
  SP_GC_ROOT(items);
  if (!pair && !as_args) return items;
  for (sp_int i = 0; i < items->len; i++) {
    sp_RbVal v = as_args ? sp_box_poly_array(sp_yielded_args(pair, items->data[i]))
                         : sp_yielded_first(pair, items->data[i]);
    sp_gc_wb((void *)items);
    items->data[i] = v;
  }
  return items;
}

sp_Enumerator *sp_poly_cycle(sp_RbVal v) {
  sp_poly_cycle_recv_chk(v);
  /* a generator or endless Enumerator is cycled as it is pulled: draining
     it first never returns for an endless one */
  if (v.cls_id == SP_BUILTIN_ENUMERATOR &&
      (((sp_Enumerator *)v.v.p)->gen || ((sp_Enumerator *)v.v.p)->endless ||
       sp_enum_live((sp_Enumerator *)v.v.p))) {
    sp_Enumerator *g = sp_Enumerator_cycle_gen((sp_Enumerator *)v.v.p);
    g->meth = SPL("cycle");
    return g;
  }
  sp_Enumerator *e = sp_Enumerator_new_cycle_endless(v);
  e->meth = SPL("cycle");
  return e;
}

sp_Enumerator *sp_Enumerator_new_cons(sp_RbVal arr, sp_int n) {
  SP_GC_ROOT_RBVAL(arr);   /* published into the enumerator below, after several allocations */
  if (n < 1) sp_raise_cls("ArgumentError", "invalid size");
  sp_PolyArray *items = sp_enum_items_from(arr); SP_GC_ROOT(items);
  sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
  sp_int len = items ? items->len : 0;
  /* Guarding on len >= n and iterating to len - n keeps i + n <= len, so a
     large n can't overflow sp_int (undefined behavior). */
  if (len >= n) {
    for (sp_int i = 0; i <= len - n; i++) {
      sp_PolyArray *win = sp_PolyArray_new(); SP_GC_ROOT(win);
      for (sp_int j = i; j < i + n; j++) sp_PolyArray_push(win, items->data[j]);
      sp_PolyArray_push(out, sp_box_poly_array(win));
    }
  }
  { sp_Enumerator *e = sp_Enumerator_new_from_items(out); SP_GC_ROOT(e); /* sp_sprintf allocates, and can age e: the barrier follows it */ const char *m = sp_sprintf("each_cons(%lld)", (long long)n); sp_gc_wb((void*)e); e->source = arr; e->meth = m; return e; }
}

sp_Enumerator *sp_Enumerator_regroup_enum(sp_Enumerator *e, sp_int n, sp_bool cons) {
  SP_GC_ROOT(e);
  sp_Enumerator *r = sp_Enumerator_regroup(e, n, cons);
  if (e && r) {
    sp_gc_wb(r);
    r->source = sp_box_obj(e, SP_BUILTIN_ENUMERATOR);
  }
  return r;
}

static sp_Enumerator *sp_poly_regroup_x(sp_RbVal v, sp_int n, sp_bool cons, sp_bool lazy);
sp_Enumerator *sp_poly_regroup(sp_RbVal v, sp_int n, sp_bool cons) { return sp_poly_regroup_x(v, n, cons, FALSE); }
/* the same, its windows made as the Enumerator is walked: a proc takes each one before the next is made */
sp_Enumerator *sp_poly_window_enum(sp_RbVal v, sp_int n, sp_bool cons) { return sp_poly_regroup_x(v, n, cons, TRUE); }
/* the windows over a source that is walked, not listed: as the walk goes when lazy (the receiver is what a
   walk with a proc answers), else made by the eager constructor over the walk */
static sp_Enumerator *sp_regroup_walked(sp_Enumerator *src, sp_RbVal v, sp_int n, sp_bool cons, sp_bool lazy) {
  SP_GC_ROOT(src); SP_GC_ROOT_RBVAL(v);
  if (!lazy) return sp_Enumerator_regroup(src, n, cons);
  if (n < 1) sp_raise_cls("ArgumentError", cons ? "invalid size" : "invalid slice size");
  sp_Enumerator *r = sp_Enumerator_regroup_over(src, n, cons, v); SP_GC_ROOT(r);
  if (src->items && !src->gen && !src->endless) {
    sp_int len = src->items->len;
    r->size = sp_box_int(cons ? (len >= n ? len - n + 1 : 0) : len / n + (len % n != 0));
  }
  return sp_enum_with_src(r, v, r->meth);
}
static sp_Enumerator *sp_poly_regroup_x(sp_RbVal v, sp_int n, sp_bool cons, sp_bool lazy) {
  SP_GC_ROOT_RBVAL(v);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p) {
    if (lazy) return sp_regroup_walked((sp_Enumerator *)v.v.p, v, n, cons, TRUE);
    return sp_Enumerator_regroup_enum((sp_Enumerator *)v.v.p, n, cons);
  }
  /* an endless Range streams through the generator sp_Enumerator_new_from makes */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RANGE && v.v.p &&
      ((sp_Range *)v.v.p)->noend)
    return sp_regroup_walked(sp_Enumerator_new_from(v), v, n, cons, lazy);
  /* ...so does an endless String Range, by succ */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STR_RANGE && v.v.p && !sp_srange_value(v.v.p).last)
    return sp_regroup_walked(sp_srange_endless_enum(v, 1), v, n, cons, lazy);
  /* ...and so does one too long to list (sp_range_long_enum) */
  { sp_Enumerator *le = sp_range_long_enum(v, 0); if (le) return sp_regroup_walked(le, v, n, cons, lazy); }
  /* a Float Range cannot iterate from its Float begin (CRuby's TypeError),
     where listing it was NoMethodError */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FLOAT_RANGE && v.v.p)
    sp_frange_iter_raise(*(sp_FloatRange *)v.v.p, 0);
  SP_GC_ROOT_RBVAL(v);
  /* a program Enumerable's #each runs only as far as the windows are read,
     through the Enumerator over it; labeled with the receiver */
  { sp_RbVal g = sp_poly_user_gen(v);
    if (g.tag == SP_TAG_OBJ) {
      SP_GC_ROOT_RBVAL(g);
      if (lazy) return sp_regroup_walked((sp_Enumerator *)g.v.p, v, n, cons, TRUE);
      sp_Enumerator *r = sp_Enumerator_regroup((sp_Enumerator *)g.v.p, n, cons);
      return r ? sp_enum_with_src(r, v, r->meth) : r;
    } }
  sp_RbVal a = v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RANGE ? v
             : sp_box_poly_array(sp_poly_to_a_arr_as(v, cons ? "each_cons" : "each_slice", 0));
  sp_Enumerator *e;
  if (lazy) {
    if (n < 1) sp_raise_cls("ArgumentError", cons ? "invalid size" : "invalid slice size");
    SP_GC_ROOT_RBVAL(a);
    sp_Enumerator *src = sp_Enumerator_new_from(a); SP_GC_ROOT(src);
    sp_int len = src->items ? src->items->len : 0;
    e = sp_Enumerator_regroup_over(src, n, cons, v);
    e->size = sp_box_int(cons ? (len >= n ? len - n + 1 : 0) : len / n + (len % n != 0));
  }
  else e = cons ? sp_Enumerator_new_cons(a, n) : sp_Enumerator_new_slices(a, n);
  /* labeled with the receiver, not the members laid out from it (a Hash's
     pairs): #<Enumerator: {a: 1}:each_slice(1)> */
  if (lazy || a.v.p != v.v.p) sp_enum_with_src(e, v, e->meth);
  return e;
}

sp_Enumerator *sp_poly_str_each_enum(sp_RbVal v, const char *meth) {
  SP_GC_ROOT_RBVAL(v);
  if (sp_rbval_is_string(v)) return sp_enum_str_each_h((sp_String *)v.v.p, meth);
  /* a boxed IO's Enumerator reads the stream as it is walked */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_IO && v.v.p) {
    sp_File *io = (sp_File *)v.v.p;
    if (io->mode && (strcmp(io->mode, "stat") == 0 || strcmp(io->mode, "lstat") == 0)) sp_raise_poly_nomethod(meth, v);
    return sp_io_each_enumerator(io, meth);
  }
  sp_raise_poly_nomethod(meth, v);
}

/* What a materialized Enumerator of a walk that answers by its block's
   values (a blockless map, select, group_by, ...) answers once #next has
   run past its end: the walk over its items with each block value nil, as
   CRuby's each answers it then (StopIteration#result). *ok is 0 for any
   other Enumerator, whose result is its receiver's. */
sp_RbVal sp_enum_value_walk_stop(sp_Enumerator *e, int *ok) {
  *ok = 0;
  if (!e || !e->meth || !e->items || e->gen || e->live) return sp_box_nil();
  const char *m = e->meth;
  sp_PolyArray *it = e->items;
  SP_GC_ROOT(e); SP_GC_ROOT(it);
  sp_int n = it->len;
  *ok = 1;
  if (!strcmp(m, "map") || !strcmp(m, "collect") || !strcmp(m, "flat_map") || !strcmp(m, "collect_concat")) {
    sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
    for (sp_int i = 0; i < n; i++) sp_PolyArray_push(r, sp_box_nil());
    return sp_box_poly_array(r);
  }
  if (!strcmp(m, "select") || !strcmp(m, "filter") || !strcmp(m, "find_all") || !strcmp(m, "filter_map"))
    return sp_box_poly_array(sp_PolyArray_new());
  if (!strcmp(m, "reject") || !strcmp(m, "sort_by")) {
    sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
    for (sp_int i = 0; i < n; i++) sp_PolyArray_push(r, it->data[i]);
    return sp_box_poly_array(r);
  }
  if (!strcmp(m, "partition")) {
    sp_PolyArray *no = sp_PolyArray_new(); SP_GC_ROOT(no);
    for (sp_int i = 0; i < n; i++) sp_PolyArray_push(no, it->data[i]);
    sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
    sp_PolyArray_push(r, sp_box_poly_array(sp_PolyArray_new()));
    sp_PolyArray_push(r, sp_box_poly_array(no));
    return sp_box_poly_array(r);
  }
  if (!strcmp(m, "group_by")) {
    sp_PolyPolyHash *h = sp_PolyPolyHash_new(); SP_GC_ROOT(h);
    if (n > 0) {
      sp_PolyArray *all = sp_PolyArray_new(); SP_GC_ROOT(all);
      for (sp_int i = 0; i < n; i++) sp_PolyArray_push(all, it->data[i]);
      sp_PolyPolyHash_set(h, sp_box_nil(), sp_box_poly_array(all));
    }
    return sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
  }
  if (!strcmp(m, "find") || !strcmp(m, "detect") || !strcmp(m, "find_index")) return sp_box_nil();
  if (!strcmp(m, "min_by") || !strcmp(m, "max_by")) return n > 0 ? it->data[0] : sp_box_nil();
  if (!strcmp(m, "minmax_by")) {
    sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
    sp_RbVal f = n > 0 ? it->data[0] : sp_box_nil();
    sp_PolyArray_push(r, f); sp_PolyArray_push(r, f);
    return sp_box_poly_array(r);
  }
  *ok = 0;
  return sp_box_nil();
}

/* Enumerator#first without a count: the first element, nil for none; an
   arithmetic sequence answers its begin as written (sp_aseq_first) */
sp_RbVal sp_enum_first(sp_Enumerator *e) {
  if (!e) return sp_box_nil();
  if (e->is_aseq) return sp_aseq_first(e);
  SP_GC_ROOT(e);
  sp_PolyArray *a = sp_Enumerator_take(e, 1);
  return a->len > 0 ? a->data[0] : sp_box_nil();
}

/* an Enumerator's to_s is Object's: the class name and the address */
const char *sp_enum_to_s(sp_Enumerator *e) {
  if (!e) return sp_enum_inspect(e);
  const char *cn = e->is_aseq ? "Enumerator::ArithmeticSequence" : e->is_chain ? "Enumerator::Chain"
                 : e->is_product ? "Enumerator::Product" : "Enumerator";
  return sp_sprintf("#<%s:0x%016llx>", cn, (unsigned long long)(uintptr_t)e);
}

const char *sp_enum_inspect(sp_Enumerator *e) {
  if (!e) return SPL("nil");
  SP_GC_ROOT(e);   /* the source's inspect allocates; e->meth is read after it */
  if (e->is_aseq) return sp_aseq_inspect(e);
  /* a generator Enumerator whose creator recorded its receiver (a String
     Range's step with a Float stride, an endless String Range's each) prints
     that receiver */
  if ((e->gen && !e->has_src) || e->gen_label)
    return sp_sprintf("#<Enumerator: #<Enumerator::Generator:0x%016llx>:each>",
                      (unsigned long long)(uintptr_t)e);
  /* a product shows its factors, as CRuby's Enumerator::Product does */
  if (e->is_product) return sp_sprintf("#<Enumerator::Product: %s>", sp_poly_inspect(e->source));
  sp_RbVal src = (e->has_src || e->source.tag != SP_TAG_NIL) ? e->source
               : sp_box_poly_array(e->items ? e->items : sp_PolyArray_new());
  const char *si = sp_poly_inspect(src); SP_GC_ROOT_STR(si);
  /* a blockless each_with_object's memo, as it is now (sp_enum_pairs_ewo) */
  if (e->meth && !strcmp(e->meth, "each_with_object"))
    return sp_sprintf("#<Enumerator: %s:each_with_object(%s)>", si, sp_poly_inspect(e->gen_result));
  return sp_sprintf("#<Enumerator: %s:%s>", si, e->meth ? e->meth : "each");
}

sp_RbVal sp_obj_Float_val(sp_RbVal v, int raise) {
  sp_RbVal a = sp_box_nil();
  const char *cn;
  int had;
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(a);
  cn = sp_poly_class_name(v);
  /* #to_f alone (never #to_str, never #to_int): bare in the strict form,
     protected and nil-answering under `exception: false` */
  had = sp_obj_conv(v, SP_CONV_TO_F, !raise, &a);
  if (had > 0 && a.tag == SP_TAG_FLT) return a;
  if (!raise) return sp_box_nil();
  if (had == 0) sp_raise_cls("TypeError", sp_sprintf("can't convert %s into Float", cn));
  sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Float (%s#to_f gives %s)",
                                       cn, cn, sp_poly_class_name(a)));
  return sp_box_nil();
}

sp_RbVal sp_poly_fetch_blk(sp_RbVal recv, sp_RbVal key, sp_Proc *blk) {
  SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(key); SP_GC_ROOT(blk);
  if (!blk) return sp_poly_fetch(recv, key, 0, sp_box_nil());   /* `&b` with b nil */
  if (recv.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(recv.cls_id)) {
    if (sp_poly_has_key(recv, key)) return sp_poly_index_poly(recv, key);
    return sp_penum_call1(blk, key);
  }
  if (recv.tag == SP_TAG_OBJ && sp_poly_is_array_kind(recv.cls_id)) {
    /* any Integer-convertible index, as the blockless fetch takes it; the
       block gets the index as given */
    sp_int n = sp_poly_length(recv), i = sp_poly_arg_int_chk(key);
    if (i < 0) i += n;
    if (i >= 0 && i < n) return sp_poly_arr_get(recv, i);
    return sp_penum_call1(blk, key);
  }
  return sp_poly_fetch(recv, key, 0, sp_box_nil());
}

sp_int sp_curry_proc_fn(void *cap, sp_int argc, sp_int *args) {
  sp_Curry *cy = (sp_Curry *)cap;
  sp_Proc *blk = _sp_proc_blk;
  _sp_proc_blk = NULL;
  (void)args;
  /* what the caller said of its trailing argument is consumed here, as a
     proc's prologue consumes it: a curry that is this wrapper's target set
     it (sp_curry_call_target), and a call that stops short of the target
     answers the next curry with the flag still set for the next, unrelated
     Proc call to read */
  _sp_proc_kwpos = 0;
  /* apply-and-decide, like every other application path: a call that does
     not reach the accumulator's count answers the next curry, not the
     target called short */
  _sp_proc_poly_ret = sp_curry_call_channel(cy, argc, blk);
  /* Only a native Integer result has an answer in the scalar slot. */
  return _sp_proc_poly_ret.tag == SP_TAG_INT ? _sp_proc_poly_ret.v.i : 0;
}

sp_RbVal sp_poly_callable_spread_blk(sp_RbVal v, sp_RbVal arr, int kwpos, sp_Proc *blk) {
  if (v.tag == SP_TAG_OBJ && v.v.p && v.cls_id == SP_BUILTIN_CURRY) {
    sp_Curry *c = (sp_Curry *)v.v.p;
    SP_GC_ROOT(c); SP_GC_ROOT_RBVAL(arr); SP_GC_ROOT(blk);
    sp_int n = sp_poly_length(arr);
    for (sp_int i = 0; i < n; i++) c = sp_curry_apply(c, sp_poly_arr_get(arr, i));
    return sp_curry_settle(c, blk);
  }
  if (v.tag == SP_TAG_OBJ && v.v.p && v.cls_id == SP_BUILTIN_METHOD)
    return sp_bm_call_spread((sp_BoundMethod *)v.v.p, blk, arr, kwpos);
  if (v.tag == SP_TAG_OBJ && v.v.p && v.cls_id == SP_BUILTIN_PROC) {
    sp_proc_call_spread_blk((sp_Proc *)v.v.p, blk, arr, kwpos);
    return _sp_proc_poly_ret;
  }
  sp_raise_cls("NoMethodError", sp_nomethod_msg("call", v));
  return sp_box_nil();
}

void sp_fiber_callable_body(sp_Fiber *f) {
  SP_GC_ROOT(f);
  sp_RbVal rv = f->resumed_value;
  SP_GC_ROOT_RBVAL(rv);
  int n = f->pass_argc;
  int is_list = rv.tag == SP_TAG_OBJ && sp_poly_is_array_kind(rv.cls_id);
  sp_PolyArray *args;
  if (n > 1 || (n < 0 && is_list)) args = sp_poly_to_poly_array(rv);
  else {
    args = sp_PolyArray_new();
    if (n == 1 || (n < 0 && rv.tag != SP_TAG_NIL)) sp_PolyArray_push(args, rv);
  }
  SP_GC_ROOT(args);
  f->yielded_value = sp_poly_callable_spread(*(sp_RbVal *)f->user_data, sp_box_poly_array(args), 0);
}

void sp_Fiber_init_opts(sp_Fiber *f, sp_RbVal kw) {
  if (kw.tag != SP_TAG_OBJ) return;
  SP_GC_ROOT(f); SP_GC_ROOT_RBVAL(kw);
  sp_PolyArray *ks = sp_poly_keys(kw); SP_GC_ROOT(ks);
  char list[256]; int n = 0, cnt = 0; list[0] = 0;
  for (sp_int i = 0; i < ks->len; i++) {
    sp_RbVal k = ks->data[i];
    if (k.tag != SP_TAG_SYM || ((sp_sym)k.v.i != sp_sym_intern("blocking") && (sp_sym)k.v.i != sp_sym_intern("storage")))
      sp_kwargs_list_add(list, &n, &cnt, sp_poly_inspect(k));
  }
  if (cnt) sp_raise_kw_error("unknown", cnt, list);
  for (sp_int i = 0; i < ks->len; i++) {
    sp_bool found;
    sp_RbVal v = sp_poly_hash_get_pair_val(kw, ks->data[i], &found);
    if ((sp_sym)ks->data[i].v.i == sp_sym_intern("blocking")) f->blocking = sp_poly_truthy(v);
    else sp_Fiber_with_storage(f, v);
  }
}

const char *sp_poly_pack(sp_RbVal recv, const char *fmt) {
  if (recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_INT_ARRAY)
    return sp_IntArray_pack((sp_IntArray *)recv.v.p, fmt);
  if (recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_FLT_ARRAY)
    return sp_FloatArray_pack((sp_FloatArray *)recv.v.p, fmt);
  if (recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_POLY_ARRAY)
    return sp_PolyArray_pack((sp_PolyArray *)recv.v.p, fmt);
  if (recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_STR_ARRAY)
    return sp_StrArray_pack((sp_StrArray *)recv.v.p, fmt);
  /* any other Array kind packs its elements boxed */
  if (recv.tag == SP_TAG_OBJ && sp_poly_is_array_kind(recv.cls_id) && recv.v.p)
    return sp_PolyArray_pack(sp_poly_to_poly_array(recv), fmt);
  /* a value that is no Array has no pack: CRuby's NoMethodError, with
     the format as its args, where it answered "" */
  { SP_GC_ROOT_RBVAL(recv);
    sp_RbVal fa = sp_box_str_new(fmt);
    sp_raise_nomethod(sp_nomethod_msg_args("pack", recv, 1, &fa)); }
  /* Marked, like every other string this can return: a bare "" literal
     has no 0xff marker byte, and a caller that roots the result would
     have the collector mark a rodata pointer. */
  return sp_str_empty;
}

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC visibility pop
#endif

sp_Enumerator *sp_poly_step_noarg(sp_RbVal v)
{
  SP_GC_ROOT_RBVAL(v);
  /* a number's endless walk and an Integer or Float Range's members by 1:
     the arithmetic sequence, as the typed call answers it */
  if (v.tag == SP_TAG_INT || v.tag == SP_TAG_FLT || v.tag == SP_TAG_BIGINT)
    return sp_aseq_new(v, sp_box_nil(), sp_box_nil(), 0);
  if (v.tag == SP_TAG_OBJ && v.v.p && (v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_FLOAT_RANGE))
    return sp_aseq_new(v, sp_box_nil(), sp_box_nil(), SP_ASEQ_RANGE);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STR_RANGE) return sp_srange_stepped_enum(v, 1, SPL("step"), 0);
  sp_raise_nomethod(sp_nomethod_msg_args("step", v, 0, (sp_RbVal[]){sp_box_nil()}));
  return NULL;
}

sp_RbVal sp_poly_io_each(sp_RbVal v, int kind, sp_Proc *blk)
{
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT(blk);
  sp_File *f = (sp_File *)v.v.p;
  if (kind == 2) {
    for (;;) {
      sp_oint b = sp_File_getbyte(f);
      if (b.nil) break;
      sp_penum_call1(blk, sp_box_int(b.v));
    }
    return v;
  }
  for (;;) {
    const char *s = kind == 0 ? sp_File_gets_sep(f, "\n", 0, 0) : sp_File_getc(f);
    if (!s) break;
    sp_penum_call1(blk, sp_box_str_new(s));
  }
  return v;
}

/* ---- Evicted GC callbacks and cold boxed/poly helpers (declared in spinel_rt.h) ---- */

void sp_Object_scan(void *p){ sp_Object *o=(sp_Object*)p; if(o->ivars) sp_gc_mark(o->ivars); }

sp_bool sp_poly_has_binop(sp_RbVal recv, const char *op) {
  if (sp_poly_bitop_name_p(op)) {
    if (recv.tag == SP_TAG_INT || recv.tag == SP_TAG_BIGINT) return TRUE;
    if (sp_rbval_is_string(recv)) return strcmp(op, "<<") == 0;   /* String#<< appends */
    /* Array has `&`, `|` and `<<`, and none of `^ >> `. */
    return recv.tag == SP_TAG_OBJ && recv.v.p &&
           sp_poly_is_array_kind(recv.cls_id) &&
           (op[0] == '&' || op[0] == '|' || strcmp(op, "<<") == 0);
  }
  if (recv.tag == SP_TAG_INT || recv.tag == SP_TAG_FLT || recv.tag == SP_TAG_BIGINT)
    return TRUE;
  if (sp_rbval_is_string(recv))
    return strcmp(op, "+") == 0 || strcmp(op, "*") == 0;
  if (recv.tag == SP_TAG_OBJ && recv.v.p) {
    /* Time has `+` and `-`; whatever it still refuses is a coercion failure,
       not a missing method. */
    if (recv.cls_id == SP_BUILTIN_TIME)
      return strcmp(op, "+") == 0 || strcmp(op, "-") == 0;
    if (sp_poly_is_rational(recv) || sp_poly_is_brat(recv)) return TRUE;
    /* the same admitted set: saying no to the rest turns the failure into
       CRuby's NoMethodError, saying yes to these turns an operand Complex
       cannot coerce into CRuby's TypeError. */
    if (recv.cls_id == SP_BUILTIN_COMPLEX) return sp_complex_coerce_op_p(op);
    /* Array's arithmetic is `+`, `-` and `*` and stops there: `/`, `%` and
       `**` are NoMethodError, which is what FALSE here reports. A Range has
       none of these at all and reaches the same answer by having no arm. */
    if (sp_poly_is_array_kind(recv.cls_id))
      return strcmp(op, "+") == 0 || strcmp(op, "-") == 0 || strcmp(op, "*") == 0;
  }
  return FALSE;
}

sp_RbVal sp_float_clamp_range(double x, sp_Range r) {
  if (sp_range_excl_end(r) && (r.fe || r.noend == 0))
    sp_raise_cls("ArgumentError", "cannot clamp with an exclusive range");
  /* a begin past the end is out of order, as for the two-argument form (the
     same wording as sp_int_clamp_ck) */
  if (r.nobeg == 0 && (r.fe || r.noend == 0) &&
      (r.fe ? sp_int_flt_cmp(r.first, r.fend) == 1 : r.first > r.last))
    sp_raise_cls("ArgumentError", "min argument must be less than or equal to max argument");
  /* a NaN receiver compares with no bound: CRuby names the begin, or the
     end of a beginless range */
  if (x != x)
    sp_raise_cls("ArgumentError", sp_sprintf("comparison of Float with %s failed",
                 r.nobeg == 0 ? sp_int_to_s(r.first) : r.fe ? sp_float_to_s(r.fend) : sp_int_to_s(r.last)));
  /* x against the Integer bounds exactly (#7505) */
  if (r.nobeg == 0 && sp_int_flt_cmp(r.first, x) == 1) return sp_box_int(r.first);
  if (r.fe) {
    if (r.fend != r.fend) sp_raise_cls("ArgumentError", "comparison of Float with NaN failed");
    return x > r.fend ? sp_box_float(r.fend) : sp_box_float(x);
  }
  if (r.noend == 0 && sp_int_flt_cmp(r.last, x) < 0) return sp_box_int(r.last);
  return sp_box_float(x);
}

sp_int sp_poly_length_m(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_MATCHDATA && v.v.p) return sp_MatchData_length((sp_MatchData *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_QUEUE && v.v.p) return sp_Queue_size((sp_queue *)v.v.p);
  { sp_int n = sp_poly_struct_size(v); if (n >= 0) return n; }
  if (v.tag == SP_TAG_NIL || v.tag == SP_TAG_INT || v.tag == SP_TAG_FLT ||
      v.tag == SP_TAG_BIGINT || v.tag == SP_TAG_BOOL || sp_poly_is_user_obj(v) || sp_poly_sizeless_builtin(v) ||
      (v.tag == SP_TAG_CLASS && !sp_poly_root_defines("length")) ||
      (v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_STR_RANGE ||
                               v.cls_id == SP_BUILTIN_FLOAT_RANGE || v.cls_id == SP_BUILTIN_TIME_RANGE ||
                               v.cls_id == SP_BUILTIN_OBJ_RANGE ||
                               (v.cls_id == SP_BUILTIN_IO && !sp_poly_root_defines("length")))))
    sp_raise_poly_nomethod("length", v);
  /* String#length is CHARACTERS. sp_poly_length answers the byte count, which
     is what its container and iteration callers want and what a boxed string
     reaching THIS entry must not get: the two agree on ASCII and part company
     at the first wider character, so a poly-carried string reported 7 for the
     five characters of "a - b" with an em dash (#4251). */
  if (sp_rbval_is_string(v)) return sp_rbval_string_bytes(v) ? sp_str_length(sp_rbval_string_bytes(v)) : 0;
  return sp_poly_length(v);
}

sp_RbVal sp_poly_casecmp(sp_RbVal v, sp_RbVal o, int q) {
  const char *m = q ? "casecmp?" : "casecmp";
  const char *a, *bs;
  if (v.tag == SP_TAG_SYM) {
    if (o.tag != SP_TAG_SYM) return sp_box_nil();
    a = sp_sym_to_s((sp_sym)v.v.i);
    bs = sp_sym_to_s((sp_sym)o.v.i);
  }
  else {
    if (!sp_poly_face_str_ok(v)) sp_raise_poly_nomethod(m, v);
    SP_GC_ROOT_RBVAL(v);
    bs = sp_poly_check_str(o);
    if (!bs && !sp_rbval_is_string(o)) return sp_box_nil();
    if (!bs) bs = sp_str_empty;
    a = sp_poly_recv_s(v, m);
  }
  if (q) return sp_box_bool(sp_str_casecmp_p(a, bs));
  return sp_box_int(sp_str_casecmp(a, bs));
}

sp_int sp_poly_walk_limit(sp_RbVal v, int up) {
  if (v.tag == SP_TAG_INT) return v.v.i;
  if (v.tag == SP_TAG_FLT) {
    sp_float f = v.v.f;
    if (isnan(f)) return up ? INTPTR_MAX : INTPTR_MIN;
    f = up ? floor(f) : ceil(f);
    if (f >= 9223372036854775807.0) return INTPTR_MAX;
    if (f <= -9223372036854775808.0) return INTPTR_MIN;
    return (sp_int)f;
  }
  if (sp_poly_is_rational(v) && v.v.p) return up ? sp_rational_floor_i(sp_poly_as_rational(v)) : sp_rational_ceil_i(sp_poly_as_rational(v));
  if (v.tag == SP_TAG_BIGINT && v.v.p && !sp_bigint_fits_int((sp_Bigint *)v.v.p))
    return sp_bigint_sign((sp_Bigint *)v.v.p) > 0 ? INTPTR_MAX : INTPTR_MIN;
  /* no number (nil, a String, a Symbol, a container): the walk's first
     comparison fails, as CRuby's does */
  if (v.tag != SP_TAG_BIGINT && !(v.tag == SP_TAG_OBJ && (v.cls_id >= 0 || sp_poly_is_brat(v))))
    sp_raise_cls("ArgumentError", sp_sprintf("comparison of Integer with %s failed", sp_cmperr_desc(v)));
  return sp_poly_arg_int_chk(v);
}

sp_RbVal sp_poly_range_pct(sp_RbVal a, sp_RbVal b) {
  /* CRuby raises this when the walk starts; materialized here, at the call */
  if (b.tag != SP_TAG_INT && b.tag != SP_TAG_FLT)
    sp_raise_cls("TypeError", sp_sprintf("%s can't be coerced into Integer",
                 b.tag == SP_TAG_NIL ? "nil" : b.tag == SP_TAG_BOOL ? (b.v.b ? "true" : "false") : sp_poly_class_name(b)));
  /* `range % n` on a boxed Integer or Float Range: the arithmetic sequence,
     as the typed call answers it, walked as it is read */
  return sp_box_obj(sp_aseq_new(a, b, sp_box_nil(), SP_ASEQ_RANGE | SP_ASEQ_PCT | 1), SP_BUILTIN_ENUMERATOR);
}

static sp_RbVal sp_int_round_digits_m(int op, sp_int v, sp_int nd, int mode) {
  if (op == 'r') sp_int_round_check_ndigits(nd);
  if (nd >= 0) return sp_box_int(v);
  /* (the largest power of ten an sp_int holds: 10**18, or 10**9 on a 32-bit word) */
  const sp_int lim = (sp_int)(sizeof(sp_int) >= 8 ? 19 : 10);
  sp_int p = -nd, q = 0, r = v, f = 0, k;
  if (p < lim) { f = sp_ipow10(p); q = v / f; r = v % f; }
  if (op == 'c') k = r != 0 && v > 0 ? q + 1 : q;
  else if (op == 'f') k = r != 0 && v < 0 ? q - 1 : q;
  else if (op == 't') k = q;
  else if (p > lim) k = 0;
  else {
    /* (10**p / 2 is past every sp_int for p > lim; at p == lim it is 5 * 10**(lim - 1)) */
    sp_int h = p < lim ? f / 2 : 5 * sp_ipow10(lim - 1);
    int tie_up = mode == 1 || (mode == 0 && q % 2 != 0);   /* 0 even / 1 up / 2 down */
    if (r >= 0) k = r > h || (r == h && tie_up) ? q + 1 : q;
    else k = r < -h || (r == -h && tie_up) ? q - 1 : q;
  }
  if (k == 0) return sp_box_int(0);
  sp_int m;
  if (p < lim && !__builtin_mul_overflow(k, f, &m)) return sp_box_int(m);
  sp_Bigint *pw = sp_bigint_pow(sp_bigint_new_int(10), (int64_t)p); SP_GC_ROOT(pw);
  sp_Bigint *kb = sp_bigint_new_int(k); SP_GC_ROOT(kb);
  return sp_box_bigint(sp_bigint_mul(kb, pw));
}
sp_RbVal sp_int_round_digits_v(int op, sp_int v, sp_int nd) { return sp_int_round_digits_m(op, v, nd, 1); }
sp_RbVal sp_int_round_half(sp_int v, sp_int nd, int mode) { return sp_int_round_digits_m('r', v, nd, mode); }

void sp_poly_frozen_delete_scan(sp_PolyArray *a, sp_RbVal v, void *owner, sp_int cls) {
  SP_GC_ROOT(a); SP_GC_ROOT_RBVAL(v);
  int found = 0;
  for (sp_int i = 0; i < a->len; i++) {
    if (sp_poly_rb_equal(a->data[i], v)) found = 1;
    else if (found) break;
  }
  if (found) sp_raise_frozen_array_at(owner, cls);
}

sp_PolyArray *sp_poly_arr_recv(sp_RbVal v, const char *m) {
  if (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id)) return sp_poly_to_poly_array(v);
  /* An Enumerator walks the items it yields, a multi-value step as the
     packed Array a one-param block of select/find/reduce takes. Array's own
     mutators and each_index are not Enumerable, and still raise. */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p &&
      m[0] && m[strlen(m) - 1] != '!' && strcmp(m, "each_index") != 0)
    return sp_enum_to_a_boxed(v);
  /* an Integer or String Range enumerates its members: select / filter /
     reject on a boxed one raised NoMethodError naming Range (#4837) */
  if (v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_STR_RANGE || v.cls_id == SP_BUILTIN_OBJ_RANGE ||
                              (v.cls_id == SP_BUILTIN_OBJ_RANGE && m[0] && m[strlen(m) - 1] != '!')))
    return sp_enum_items_from(v);
  /* A boxed Hash enumerates as its [key, value] pairs, which is what every
     Enumerable name reaching here wants (#3449). The few whose Hash result is
     itself a Hash rebuild one from the pairs at their own call site. */
  if (v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id)) return sp_enum_items_from(v);
  /* a user object with #each or #to_a (a container-read Set): iterate its
     elements through the generated hooks (#3234) */
  if (v.tag == SP_TAG_OBJ) {
    sp_RbVal a = sp_obj_walk_a(v);
    if (a.tag == SP_TAG_OBJ) return sp_poly_to_poly_array(a);
  }
  sp_raise_nomethod(sp_nomethod_msg(m, v));
  return NULL;  /* unreachable: sp_raise_nomethod does not return */
}

void sp_poly_arr_live_set(sp_RbVal a, sp_int i, sp_RbVal v) {
  if (a.tag != SP_TAG_OBJ) return;
  sp_poly_arr_fit_check(a.cls_id, v);
  switch (a.cls_id) {
    case SP_BUILTIN_INT_ARRAY:
      sp_IntArray_oset((sp_IntArray *)a.v.p, i, sp_poly_as_int_or_nil(v));
      return;
    case SP_BUILTIN_SYM_ARRAY:
      sp_IntArray_set((sp_IntArray *)a.v.p, i, v.v.i);
      return;
    case SP_BUILTIN_FLT_ARRAY:
      sp_FloatArray_oset((sp_FloatArray *)a.v.p, i, sp_unbox_ofloat(v));
      return;
    case SP_BUILTIN_STR_ARRAY:
      sp_StrArray_set_e((sp_StrArray *)a.v.p, i, sp_String_new_shared(sp_poly_to_s(v)));
      return;
    case SP_BUILTIN_PTR_ARRAY: {
      sp_PtrArray *p = (sp_PtrArray *)a.v.p;
      sp_PtrArray_set_grow(p, i, sp_PtrArray_elem_unbox(p, v));
      return;
    }
    case SP_BUILTIN_POLY_ARRAY: sp_PolyArray_set((sp_PolyArray *)a.v.p, i, v); return;
  }
}

void _sp_poly_msort(sp_PolyArray *a, int (*cmp)(const void *, const void *, sp_sort_ctx *), sp_sort_ctx *x) {
  if (!a || a->len < 2) return;
  SP_GC_ROOT(a);
  sp_PolyArray *tmp = sp_PolyArray_dup(a);
  SP_GC_ROOT(tmp);
  sp_RbVal *src = a->data, *dst = tmp->data;
  for (sp_int w = 1; w < a->len; w *= 2) {
    for (sp_int lo = 0; lo < a->len; lo += 2 * w) {
      sp_int mid = lo + w < a->len ? lo + w : a->len;
      sp_int hi = lo + 2 * w < a->len ? lo + 2 * w : a->len;
      sp_int i = lo, j = mid, k = lo;
      while (i < mid && j < hi)
        dst[k++] = cmp(&src[i], &src[j], x) <= 0 ? src[i++] : src[j++];
      while (i < mid) dst[k++] = src[i++];
      while (j < hi) dst[k++] = src[j++];
    }
    sp_RbVal *t = src; src = dst; dst = t;
  }
  if (src != a->data) memcpy(a->data, src, (size_t)a->len * sizeof(sp_RbVal));
}

void sp_StrPolyHash_fin(void*p){sp_StrPolyHash*h=(sp_StrPolyHash*)p;sp_gc_payload_resize(h,(size_t)h->cap*SP_STRPOLYHASH_SLOT,0);sp_pl_free(h->keys);}

void sp_StrPolyHash_scan(void*p){sp_StrPolyHash*h=(sp_StrPolyHash*)p;for(sp_int i=0;i<h->cap;i++){if(h->keys[i]){sp_mark_string(h->keys[i]);sp_mark_rbval(h->vals[i]);}}sp_mark_rbval(h->default_v);if(h->dproc_self)sp_gc_mark(h->dproc_self);}

void sp_SymPolyHash_fin(void*p){sp_SymPolyHash*h=(sp_SymPolyHash*)p;sp_gc_payload_resize(h,(size_t)h->cap*SP_SYMPOLYHASH_SLOT,0);sp_pl_free(h->keys);}

void sp_SymPolyHash_scan(void*p){sp_SymPolyHash*h=(sp_SymPolyHash*)p;for(sp_int i=0;i<h->cap;i++){if(h->keys[i]>=0)sp_mark_rbval(h->vals[i]);}sp_mark_rbval(h->default_v);if(h->dproc_self)sp_gc_mark(h->dproc_self);}

void sp_OpenStruct_scan(void *p){ sp_OpenStruct *o=(sp_OpenStruct*)p; if(o->tbl) sp_gc_mark(o->tbl); }

void sp_kwargs_check(sp_SymPolyHash *h, const char *const *allowed) {
  if (!h) return;
  char list[256]; int n = 0, cnt = 0;
  for (sp_int i = 0; i < h->len; i++) {
    const char *nm = sp_sym_to_s(h->order[i]);
    int ok = 0;
    for (const char *const *a = allowed; *a; a++) if (!strcmp(nm, *a)) { ok = 1; break; }
    if (ok) continue;
    if (n < (int)sizeof(list) - 1) {
      int w = snprintf(list + n, sizeof(list) - n, "%s:%s", cnt ? ", " : "", nm);
      /* snprintf returns the untruncated length; clamp so n never runs past the
         buffer and sizeof(list)-n stays a valid size on the next iteration. */
      n = (w > 0 && n + w < (int)sizeof(list)) ? n + w : (int)sizeof(list) - 1;
    }
    cnt++;
  }
  if (cnt == 0) return;
  sp_raise_kw_error("unknown", cnt, list);
}

void sp_PolyPolyHash_fin(void*p){sp_PolyPolyHash*h=(sp_PolyPolyHash*)p;sp_gc_payload_resize(h,(size_t)h->cap*SP_POLYPOLYHASH_SLOT,0);sp_pl_free(h->keys);}

void sp_PolyPolyHash_scan(void*p){sp_PolyPolyHash*h=(sp_PolyPolyHash*)p;for(sp_int i=0;i<h->cap;i++){if(h->occ[i]){sp_mark_rbval(h->keys[i]);sp_mark_rbval(h->vals[i]);}}sp_mark_rbval(h->default_v);if(h->dproc_self)sp_gc_mark(h->dproc_self);}

static void sp_PolyPolyHash_set_hashed(sp_PolyPolyHash *h, sp_RbVal k, sp_RbVal v, sp_int hs) {
  sp_gc_wb(h);
  SP_GC_ROOT(h); SP_GC_ROOT_RBVAL(k); SP_GC_ROOT_RBVAL(v);
  if (h->len * 2 >= h->cap) sp_PolyPolyHash_grow(h);
  sp_int idx;
  for (;;) {
    idx = hs & h->mask;
    while (h->occ[idx]) {
      if (h->hs[idx] == hs && sp_pph_eql_key(h, h->keys[idx], k)) {
        h->vals[idx] = v;
        return;
      }
      idx = (idx + 1) & h->mask;
    }
    sp_hash_iter_check_add(h);
    /* An identity Hash stores the very value whose identity it hashed.
       An ordinary Hash stores a frozen copy of a mutable String key; an
       instance of a String subclass (a String with a scan of its class's
       own) is stored as it is, as CRuby copies only a String's own. */
    int copied = 0;
    if (!h->ident) {
      const char *bytes = sp_rbval_string_bytes(k);
      if (bytes && !((sp_gc_hdr *)((char *)k.v.p - sizeof(sp_gc_hdr)))->scan) { k = sp_box_str_new(sp_hash_key_str(bytes)); copied = 1; }
    }
    if (!copied) break;
    /* a mutation that raced the copy moved its hash off the probed
       bucket: probe again with the copy's own hash. The probe above
       compared the pre-copy bytes, so a copy under the same slot hash
       re-walks the chain before it is stored. */
    sp_int hs2 = sp_hash_slot(sp_pph_hash_key(h, k));
    if (hs2 != hs) { hs = hs2; continue; }
    idx = hs & h->mask;
    while (h->occ[idx]) {
      if (h->hs[idx] == hs && sp_pph_eql_key(h, h->keys[idx], k)) {
        h->vals[idx] = v;
        return;
      }
      idx = (idx + 1) & h->mask;
    }
    break;
  }
  sp_gc_wb(h);
  h->keys[idx] = k;
  h->vals[idx] = v;
  h->hs[idx] = hs;
  h->occ[idx] = TRUE;
  h->order[h->len++] = idx;
  h->mod_gen++;
}

void sp_PolyPolyHash_set(sp_PolyPolyHash *h, sp_RbVal k, sp_RbVal v) {
  SP_GC_ROOT(h); SP_GC_ROOT_RBVAL(k); SP_GC_ROOT_RBVAL(v);
  sp_int hs = sp_hash_slot(sp_pph_hash_key(h, k));
  sp_PolyPolyHash_set_hashed(h, k, v, hs);
}

typedef struct { sp_int from, to; } sp_pph_move;

static void sp_pph_apply_moves(sp_int *ord, sp_int n, const sp_pph_move *moves, sp_int nmoves, sp_int want) {
  if (nmoves == 1) {
    sp_int f0 = moves[0].from, t0 = moves[0].to;
    for (sp_int p = 0; p < n; p++) {
      if (ord[p] == f0) { ord[p] = t0; return; }
    }
    return;
  }
  sp_int rem = want;
  for (sp_int p = 0; p < n; p++) {
    sp_int s = ord[p];
    for (sp_int m = 0; m < nmoves; m++) {
      if (s == moves[m].from) {
        ord[p] = moves[m].to;
        if (--rem == 0) return;
        break;
      }
    }
  }
}

static void sp_pph_drop_and_apply_moves(sp_PolyPolyHash *h, sp_int idx_orig, const sp_pph_move *moves, sp_int nmoves) {
  sp_int *ord = h->order;
  sp_int n = h->len;
  if (nmoves == 0) {
    sp_order_drop_int(ord, n, idx_orig);
    h->len = n - 1;
    return;
  }
  sp_int dpos = -1;
  if (nmoves == 1) {
    sp_int f0 = moves[0].from, t0 = moves[0].to;
    for (sp_int p = 0; p < n; p++) {
      sp_int s = ord[p];
      if (SP_UNLIKELY(s == idx_orig)) {
        dpos = p;
        for (sp_int q = p + 1; q < n; q++) {
          if (ord[q] == f0) { ord[q] = t0; break; }
        }
        break;
      }
      if (SP_UNLIKELY(s == f0)) {
        ord[p] = t0;
        for (sp_int q = p + 1; q < n; q++) {
          if (ord[q] == idx_orig) { dpos = q; break; }
        }
        break;
      }
    }
  } else {
    sp_int rem = nmoves;
    for (sp_int p = 0; p < n; p++) {
      sp_int s = ord[p];
      if (SP_UNLIKELY(s == idx_orig)) {
        dpos = p;
        if (rem > 0 && p + 1 < n)
          sp_pph_apply_moves(ord + p + 1, n - 1 - p, moves, nmoves, rem);
        break;
      }
      for (sp_int m = 0; m < nmoves; m++) {
        if (SP_UNLIKELY(s == moves[m].from)) {
          ord[p] = moves[m].to;
          if (--rem == 0) {
            for (sp_int q = p + 1; q < n; q++) {
              if (ord[q] == idx_orig) { dpos = q; break; }
            }
            goto done_scan;
          }
          break;
        }
      }
    }
  }
done_scan:
  if (SP_LIKELY(dpos >= 0)) {
    if (n - 1 - dpos > 16) memmove(ord + dpos, ord + dpos + 1, (size_t)(n - 1 - dpos) * sizeof(sp_int));
    else for (sp_int i = dpos; i < n - 1; i++) ord[i] = ord[i + 1];
    h->len = n - 1;
  }
}

static sp_RbVal sp_pph_remove_slot(sp_PolyPolyHash *h, sp_int idx, sp_int order_pos) {
  sp_RbVal removed = h->vals[idx];
  sp_int idx_orig = idx;
  h->occ[idx] = FALSE;
  h->keys[idx] = sp_box_nil();
  h->vals[idx] = sp_box_nil();
  sp_pph_move moves[64];
  sp_int nmoves = 0;
  int dropped_already = 0;
  if (order_pos >= 0) {
    sp_int tail = h->len - 1 - order_pos;
    if (tail > 0) memmove(h->order + order_pos, h->order + order_pos + 1, (size_t)tail * sizeof(sp_int));
    h->len--;
    dropped_already = 1;
  }
  sp_int j = (idx + 1) & h->mask;
  while (h->occ[j]) {
    sp_int nj = (sp_int)(h->hs[j] & h->mask);
    if ((j > idx && (nj <= idx || nj > j)) || (j < idx && nj <= idx && nj > j)) {
      h->keys[idx] = h->keys[j];
      h->vals[idx] = h->vals[j];
      h->hs[idx] = h->hs[j];
      h->occ[idx] = TRUE;
      h->occ[j] = FALSE;
      h->keys[j] = sp_box_nil();
      h->vals[j] = sp_box_nil();
      if (SP_UNLIKELY(nmoves == 64)) {
        if (!dropped_already) {
          sp_pph_drop_and_apply_moves(h, idx_orig, moves, nmoves);
          dropped_already = 1;
        } else {
          sp_pph_apply_moves(h->order, h->len, moves, nmoves, nmoves);
        }
        nmoves = 0;
      }
      moves[nmoves].from = j;
      moves[nmoves].to = idx;
      nmoves++;
      idx = j;
    }
    j = (j + 1) & h->mask;
  }
  if (!dropped_already) {
    sp_pph_drop_and_apply_moves(h, idx_orig, moves, nmoves);
  } else if (nmoves > 0) {
    sp_pph_apply_moves(h->order, h->len, moves, nmoves, nmoves);
  }
  h->mod_gen++;
  return removed;
}

void sp_PolyPolyHash_delete(sp_PolyPolyHash*h,sp_RbVal k){
  if (SP_UNLIKELY(!h)) sp_nil_recv("delete");
  (void)sp_PolyPolyHash_delete_value(h, k);
}

sp_RbVal sp_poly_pop(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_QUEUE && v.v.p) return sp_Queue_pop((sp_queue *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.v.p) {
    switch (v.cls_id) {
      case SP_BUILTIN_INT_ARRAY: {
        sp_IntArray *a = (sp_IntArray *)v.v.p;
        if (a->len <= 0) return sp_box_nil();
        return sp_box_oint(sp_IntArray_pop_o(a));
      }
      case SP_BUILTIN_FLT_ARRAY: {
        sp_FloatArray *a = (sp_FloatArray *)v.v.p;
        if (a->len <= 0) return sp_box_nil();
        return sp_box_ofloat(sp_FloatArray_pop_o(a));
      }
      case SP_BUILTIN_STR_ARRAY: {
        sp_StrArray *a = (sp_StrArray *)v.v.p;
        if (a->len <= 0) return sp_box_nil();
        return SP_SEBOX(sp_StrArray_pop_e(a));
      }
      case SP_BUILTIN_POLY_ARRAY: return sp_PolyArray_pop((sp_PolyArray *)v.v.p);
      case SP_BUILTIN_PTR_ARRAY: {
        sp_PtrArray *a = (sp_PtrArray *)v.v.p;
        if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_PTR_ARRAY); return sp_box_nil(); }
        return a->len > 0 ? sp_PtrArray_elem_box(a, sp_PtrArray_pop(a)) : sp_box_nil();
      }
      default: break;
    }
  }
  sp_raise_nomethod(sp_nomethod_msg("pop", v));
  return sp_box_nil();
}

sp_RbVal sp_poly_shift(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_QUEUE && v.v.p) return sp_Queue_pop((sp_queue *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.v.p && sp_poly_is_hash_kind(v.cls_id)) return sp_poly_hash_shift(v);
  if (v.tag == SP_TAG_OBJ && v.v.p) {
    switch (v.cls_id) {
      case SP_BUILTIN_INT_ARRAY: {
        sp_IntArray *a = (sp_IntArray *)v.v.p;
        if (a->len <= 0) return sp_box_nil();
        return sp_box_oint(sp_IntArray_shift_o(a));
      }
      case SP_BUILTIN_FLT_ARRAY: {
        sp_FloatArray *a = (sp_FloatArray *)v.v.p;
        if (a->len <= 0) return sp_box_nil();
        return sp_box_ofloat(sp_FloatArray_shift_o(a));
      }
      case SP_BUILTIN_STR_ARRAY: {
        sp_StrArray *a = (sp_StrArray *)v.v.p;
        if (a->len <= 0) return sp_box_nil();
        return SP_SEBOX(sp_StrArray_shift_e(a));
      }
      case SP_BUILTIN_POLY_ARRAY: return sp_PolyArray_shift((sp_PolyArray *)v.v.p);
      case SP_BUILTIN_PTR_ARRAY: return sp_poly_delete_at(v, 0);
      default: break;
    }
  }
  sp_raise_nomethod(sp_nomethod_msg("shift", v));
  return sp_box_nil();
}

sp_RbVal sp_poly_iter_subject(sp_RbVal v) {
  v = sp_poly_io_as_lines(v);
  /* a Range of objects walks its members by succ, and a Range of Times has none */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OBJ_RANGE && v.v.p) return sp_box_poly_array(SP_ORANGE_WALK((sp_ObjRange *)v.v.p));
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME_RANGE && v.v.p) sp_trange_iterate_raise();
  /* an Enumerator too: it has no length or element read of its own, so a
     boxed `h.each_pair` (or a boxed Struct's) walked zero elements and
     `.map { |k, v| k }` answered [] */
  if (v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_STR_RANGE || v.cls_id == SP_BUILTIN_OBJ_RANGE ||
                              v.cls_id == SP_BUILTIN_ENUMERATOR))
    return sp_box_poly_array(sp_enum_items_from(v));
  /* a program Enumerable too: the walk reads its elements once, not at
     every index */
  if (sp_poly_is_user_obj(v) && v.v.p) {
    sp_RbVal a = sp_obj_walk_a(v);
    if (a.tag == SP_TAG_OBJ) return a;
  }
  return v;
}

void sp_poly_iter_check(sp_RbVal v, const char *m) {
  /* a Float range cannot be enumerated (from Float, or from NilClass when it
     is beginless), and neither can a beginless Integer one: CRuby's
     TypeError, where the walk below started at the stored extreme */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FLOAT_RANGE && v.v.p)
    sp_frange_iter_raise(*(sp_FloatRange *)v.v.p, 0);
  /* reverse_each starts at the end: an endless Integer Range has none */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RANGE && v.v.p && ((sp_Range *)v.v.p)->noend &&
      !((sp_Range *)v.v.p)->fe && strcmp(m, "reverse_each") == 0)
    sp_range_nil_begin_raise();
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RANGE && v.v.p &&
      ((sp_Range *)v.v.p)->nobeg && sp_range_step(*(sp_Range *)v.v.p) > 0)
    sp_range_nil_begin_raise();
  /* a boxed index search's or gsub's Enumerator: this walk does not compute its result */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p && strcmp(m, "each") == 0)
    sp_enum_index_search_each_raise(v.v.p);
  /* a boxed IO walks its lines for Enumerable's names; each_pair, each_key
     and each_value are Hash methods, and index (a block index is find_index's
     walk, enum_walk_name) an Array and String method, which IO lacks */
  if (sp_poly_io_lines_p(v) && (strcmp(m, "each_pair") == 0 || strcmp(m, "each_key") == 0 || strcmp(m, "each_value") == 0 ||
                                strcmp(m, "index") == 0))
    sp_raise_poly_nomethod(m, v);
  /* an Array has no each_pair, each_key or each_value either */
  if (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id) &&
      (strcmp(m, "each_pair") == 0 || strcmp(m, "each_key") == 0 || strcmp(m, "each_value") == 0))
    sp_raise_poly_nomethod(m, v);
  if (v.tag == SP_TAG_OBJ &&
      (v.cls_id >= 0 || sp_poly_is_array_kind(v.cls_id) ||
       sp_poly_is_hash_kind(v.cls_id) || v.cls_id == SP_BUILTIN_RANGE ||
       v.cls_id == SP_BUILTIN_STR_RANGE || v.cls_id == SP_BUILTIN_ENUMERATOR ||
       v.cls_id == SP_BUILTIN_OBJ_RANGE || v.cls_id == SP_BUILTIN_TIME_RANGE ||
       sp_poly_io_lines_p(v)))
    return;
  sp_raise_poly_nomethod(m, v);
}

void sp_hash_conv_ctx_scan(void *p) { sp_mark_rbval(((sp_hash_conv_ctx *)p)->source); }

sp_bool sp_poly_equal(sp_RbVal a, sp_RbVal b) {
  if (a.tag != b.tag) return FALSE;
  switch (a.tag) {
    case SP_TAG_INT: return a.v.i == b.v.i;
    case SP_TAG_SYM: return a.v.i == b.v.i;
    case SP_TAG_BOOL: return a.v.b == b.v.b;
    case SP_TAG_NIL: return TRUE;
    case SP_TAG_FLT: return memcmp(&a.v.f, &b.v.f, sizeof a.v.f) == 0;
    /* Class objects are their own identity: two references to Object are the
       same object. Spinel's classes are name-backed, so compare by name. */
    case SP_TAG_CLASS: { const char *an = sp_class_val_name(a); SP_GC_ROOT_STR(an);   /* (as sp_poly_eq_slow) */
                         const char *bn = sp_class_val_name(b);
                         return (an && bn) ? strcmp(an, bn) == 0 : an == bn; }
    default:
      if (sp_rbval_is_string(a) || sp_rbval_is_string(b))
        return sp_rbval_is_string(a) && sp_rbval_is_string(b) &&
               sp_poly_identity_ptr(a) == sp_poly_identity_ptr(b);
      return a.v.p == b.v.p;
  }
}

sp_RbVal sp_poly_arr_set_hash(sp_RbVal v, sp_int idx, sp_RbVal val) {
  sp_poly_coll_chk(v, "[]=");
  if (v.tag != SP_TAG_OBJ) return val;
  sp_poly_hash_check_mutable(v);
  switch (v.cls_id) {
    case SP_BUILTIN_INT_ARRAY:  sp_IntArray_oset((sp_IntArray*)v.v.p, idx,
                                                 sp_poly_elem_i(val)); break;
    case SP_BUILTIN_FLT_ARRAY:  sp_FloatArray_oset((sp_FloatArray*)v.v.p, idx,
                                                   sp_poly_elem_f(val)); break;
    case SP_BUILTIN_STR_ARRAY:  sp_StrArray_set_e((sp_StrArray*)v.v.p, idx,
                                                 sp_poly_elem_e(val)); break;
    case SP_BUILTIN_POLY_ARRAY: {
      sp_PolyArray *_pa = (sp_PolyArray*)v.v.p;
      if (_pa && !_pa->frozen) {
        sp_gc_wb((void*)_pa);
        while (_pa->len <= idx) sp_PolyArray_push(_pa, sp_box_nil());
        _pa->data[idx] = val;
      }
      break;
    }
    case SP_BUILTIN_POLY_POLY_HASH: sp_PolyPolyHash_set((sp_PolyPolyHash*)v.v.p, sp_box_int(idx), val); break;
    case SP_BUILTIN_PTR_ARRAY: { sp_PtrArray *_pa = (sp_PtrArray*)v.v.p; sp_PtrArray_set_grow(_pa, idx, sp_PtrArray_elem_unbox(_pa, val)); break; }
    /* an Integer key into a typed hash: stored, or refused by its variant */
    default: if (sp_poly_is_hash_kind(v.cls_id)) sp_poly_set_poly(v, sp_box_int(idx), val); break;
  }
  return val;
}

sp_RbVal sp_poly_slot_set_key(sp_RbVal outer, sp_int oidx, sp_RbVal key, sp_RbVal val) {
  sp_RbVal inner = sp_poly_slot_inner(outer, oidx);
  if (sp_rbval_is_string(inner)) {
    /* the index of a character assignment is an Integer, and anything else is
       the TypeError the typed path raises rather than a write to drop */
    if (key.tag == SP_TAG_FLT) sp_float_arg_check(key.v.f);
    if (key.tag == SP_TAG_FLT) key = sp_box_int((sp_int)key.v.f);
    else if (key.tag != SP_TAG_INT)
      sp_raise_cls("TypeError", key.tag == SP_TAG_NIL
                   ? SPL("no implicit conversion from nil to integer")
                   : sp_sprintf("no implicit conversion of %s into Integer",
                                sp_poly_class_name(key)));
    sp_RbVal sres = sp_poly_splice(inner, key.v.i, 1, val);
    sp_poly_slot_store_back(outer, oidx, inner, sres);
    return val;
  }
  return sp_poly_set_poly(inner, key, val);
}

void sp_str_encode_kw_splat(sp_RbVal h, sp_RbVal *invalid, sp_RbVal *undef, sp_RbVal *replace) {
  if (h.tag == SP_TAG_NIL) return;
  static const char *const unread[] = { "xml", "fallback", "newline", "universal_newline", "crlf_newline",
                                        "cr_newline", "lf_newline", NULL };
  sp_int n = sp_poly_length(h);
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal k, v;
    sp_poly_hash_pair_i(h, i, &k, &v);
    if (k.tag != SP_TAG_SYM) continue;
    const char *nm = sp_sym_to_s((sp_sym)k.v.i);
    if (!strcmp(nm, "invalid")) *invalid = v;
    else if (!strcmp(nm, "undef")) *undef = v;
    else if (!strcmp(nm, "replace")) *replace = v;
    else if (v.tag != SP_TAG_NIL)
      for (int u = 0; unread[u]; u++)
        if (!strcmp(nm, unread[u]))
          sp_raise_cls("NotImplementedError", sp_sprintf("String#encode with the %s: option", unread[u]));
  }
}

sp_RbVal sp_poly_iter_elem(sp_RbVal recv, sp_int i) {
  if (sp_enum_is_walker(recv)) return sp_enum_walk_at(recv, i);
  if (recv.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(recv.cls_id)) {
    sp_RbVal k, v;
    sp_poly_hash_pair_i(recv, i, &k, &v);
    SP_GC_ROOT_RBVAL(k); SP_GC_ROOT_RBVAL(v);
    sp_PolyArray *pr = sp_PolyArray_new(); SP_GC_ROOT(pr);
    sp_PolyArray_push(pr, k);
    sp_PolyArray_push(pr, v);
    sp_RbVal out; out.tag = SP_TAG_OBJ; out.cls_id = SP_BUILTIN_POLY_ARRAY; out.v.p = pr;
    return out;
  }
  /* a user object with #to_a (a container-read Set, #3234) */
  if (recv.tag == SP_TAG_OBJ && !sp_poly_is_array_kind(recv.cls_id)) {
    sp_RbVal _a = sp_obj_walk_a(recv);
    if (_a.tag == SP_TAG_OBJ) return sp_poly_arr_get(_a, i);
  }
  return sp_poly_arr_get_hash(recv, i);
}

void sp_poly_puts_to(sp_RbVal recv, sp_RbVal v) {
  if (recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_IO && recv.v.p) { sp_File_puts_val((sp_File *)recv.v.p, v); return; }
  SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(v);
  /* an object answering to_ary with an Array is that Array's lines, as
     CRuby's rb_io_puts asks before it writes and as the IO path above asks
     (sp_File_puts_val); nil keeps the object's to_s, any other answer is
     the conversion's TypeError. The fresh Array stays rooted in v. */
  v = sp_poly_puts_operand(v);
  if (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id)) {
    /* one element per line, recursively; an Array holding itself prints
       CRuby's one `[...]` line instead of an endless descent */
    if (sp_poly_recur_seen(SP_POLY_RECUR_PUTS, v.v.p, NULL)) { sp_poly_puts_line_to(recv, sp_box_nil(), SPL("[...]"), 5); return; }
    int pm = sp_poly_recur_push(SP_POLY_RECUR_PUTS, v.v.p, NULL);
    /* (the length read each time: a write of the program's may shorten it) */
    for (sp_int i = 0; i < sp_poly_length(v); i++) sp_poly_puts_to(recv, sp_poly_arr_get(v, i));
    sp_poly_recur_pop(pm);
    return;
  }
  const char *txt = sp_rbval_string_bytes(v);
  if (txt) { sp_poly_puts_line_to(recv, v, txt, sp_str_byte_len(txt)); return; }
  /* a to_s result keeps every byte, a NUL among them (sp_str_byte_len) */
  txt = v.tag == SP_TAG_NIL ? SPL("") : sp_poly_to_s(v);
  if (!txt) txt = SPL("");
  SP_GC_ROOT_STR(txt);
  sp_poly_puts_line_to(recv, sp_box_nil(), txt, sp_str_byte_len(txt));
}

void sp_poly_hash_dproc_ctx_scan(void *p) {
  sp_poly_hash_dproc_ctx *ctx = (sp_poly_hash_dproc_ctx *)p;
  sp_mark_rbval(ctx->source);
}

sp_OpenStruct *sp_openstruct_from_poly(sp_RbVal h) {
  SP_GC_ROOT_RBVAL(h);   /* h may be the caller's bare temporary; the copy allocates */
  sp_SymPolyHash *tbl = sp_SymPolyHash_new();
  SP_GC_ROOT(tbl);
  if (h.tag == SP_TAG_OBJ && h.cls_id == SP_BUILTIN_SYM_POLY_HASH) {
    sp_SymPolyHash *s = (sp_SymPolyHash *)h.v.p;
    for (sp_int i = 0; i < s->len; i++)
      sp_SymPolyHash_set(tbl, s->order[i], sp_SymPolyHash_get(s, s->order[i]));
  }
  else if (h.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(h.cls_id)) {
    sp_PolyArray *pairs = sp_poly_to_a_arr(h);
    SP_GC_ROOT(pairs);
    for (sp_int i = 0; pairs && i < pairs->len; i++) {
      sp_RbVal pair = pairs->data[i], k = sp_poly_arr_get(pair, 0);
      sp_sym sym = (k.tag == SP_TAG_SYM) ? (sp_sym)k.v.i : sp_sym_intern(sp_poly_to_s(k));
      sp_SymPolyHash_set(tbl, sym, sp_poly_arr_get(pair, 1));
    }
  }
  return sp_OpenStruct_new_from(tbl);
}

void sp_enum_cmp_raise_scan(void *p) { sp_mark_rbval(((sp_enum_cmp_raise_cap *)p)->lim); }

void sp_int_step_cap_scan(void *p) { sp_mark_rbval(((sp_int_step_cap *)p)->lim); }

void sp_big_step_cap_scan(void *p) {
  sp_big_step_cap *cap = (sp_big_step_cap *)p;
  sp_mark_rbval(cap->recv); sp_mark_rbval(cap->lim);
}

sp_RbVal sp_enum_walk_result(sp_Enumerator *e) {
  if (!e) return sp_box_nil();
  /* an enumerator of a method that answers by the block's values (a stored
     `a.reject`, `h.map`) does not answer its collection: the walk here
     keeps no block values, so say so rather than hand back the source */
  if (e->meth) {
    static const char *const by_block[] = { "select", "filter", "find_all", "reject", "map", "collect",
      "flat_map", "collect_concat", "filter_map", "sort_by", "min_by", "max_by", "group_by",
      "partition", "find", "detect", "find_index", "sum", "count", NULL };
    for (int k = 0; by_block[k]; k++)
      if (!strcmp(e->meth, by_block[k]))
        sp_raise_cls("NotImplementedError",
                     sp_sprintf("the value of a walk over a stored %s enumerator", e->meth));
  }
  /* a blockless each_with_object's each answers its memo (sp_enum_pairs_ewo) */
  if (e->meth && !strcmp(e->meth, "each_with_object")) return e->gen_result;
  /* an Enumerator's each_with_index or with_index answers what that
     Enumerator's each answers */
  if (e->meth && (!strcmp(e->meth, "each_with_index") || !strncmp(e->meth, "with_index", 10)) &&
      e->source.tag == SP_TAG_OBJ && e->source.cls_id == SP_BUILTIN_ENUMERATOR && e->source.v.p)
    return sp_enum_walk_result((sp_Enumerator *)e->source.v.p);
  if (e->has_src || e->source.tag != SP_TAG_NIL) return e->source;
  return sp_box_poly_array(sp_Enumerator_to_a(e));
}

sp_PolyArray *sp_poly_to_a_call(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_MATCHDATA && v.v.p) return sp_MatchData_to_a((sp_MatchData *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FLOAT_RANGE && v.v.p) { sp_frange_iter_raise((*(sp_FloatRange *)v.v.p), 1); return NULL; }
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OBJ_RANGE && v.v.p) return SP_ORANGE_WALK((sp_ObjRange *)v.v.p);
  if (!(v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME && v.v.p)) return sp_poly_to_a_arr(v);
  sp_Time t = *(sp_Time *)v.v.p;
  sp_PolyArray *a = sp_PolyArray_new(); SP_GC_ROOT(a);
  sp_PolyArray_push(a, sp_box_int(sp_timev_sec(t)));
  sp_PolyArray_push(a, sp_box_int(sp_timev_min(t)));
  sp_PolyArray_push(a, sp_box_int(sp_timev_hour(t)));
  sp_PolyArray_push(a, sp_box_int(sp_timev_mday(t)));
  sp_PolyArray_push(a, sp_box_int(sp_timev_mon(t)));
  sp_PolyArray_push(a, sp_box_int(sp_timev_year(t)));
  sp_PolyArray_push(a, sp_box_int(sp_timev_wday(t)));
  sp_PolyArray_push(a, sp_box_int(sp_timev_yday(t)));
  sp_PolyArray_push(a, sp_box_bool(sp_timev_isdst(t) != 0));
  sp_PolyArray_push(a, sp_box_str_new(sp_timev_zone(t)));
  return a;
}

sp_Enumerator *sp_Enumerator_new_slices(sp_RbVal arr, sp_int n) {
  SP_GC_ROOT_RBVAL(arr);   /* published into the enumerator below, after several allocations */
  if (n < 1) sp_raise_cls("ArgumentError", "invalid slice size");
  sp_PolyArray *items = sp_enum_items_from(arr); SP_GC_ROOT(items);
  sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
  sp_int len = items ? items->len : 0;
  /* `len - i` and the `i + n <= len` guard keep every sum in range, so a large
     n can't overflow sp_int (undefined behavior). */
  for (sp_int i = 0; i < len; ) {
    sp_PolyArray *slice = sp_PolyArray_new(); SP_GC_ROOT(slice);
    sp_int limit = len - i < n ? len : i + n;
    for (sp_int j = i; j < limit; j++) sp_PolyArray_push(slice, items->data[j]);
    sp_PolyArray_push(out, sp_box_poly_array(slice));
    if (len - i <= n) break;
    i += n;
  }
  { sp_Enumerator *e = sp_Enumerator_new_from_items(out); SP_GC_ROOT(e); /* sp_sprintf allocates, and can age e: the barrier follows it */ const char *m = sp_sprintf("each_slice(%lld)", (long long)n); sp_gc_wb((void*)e); e->source = arr; e->meth = m; return e; }
}

void sp_proc_wide_scan(void *p) {
  sp_ProcWide *w = (sp_ProcWide *)p;
  for (sp_int i = 0; i < w->n; i++) sp_mark_rbval(w->v[i]);
}

sp_RbVal sp_str_to_i_promote(const char *s, sp_int base, int mode) {
  SP_GC_ROOT_STR(s);
  /* Integer() reads a negative radix before anything else (sp_core.c) */
  if (mode != 0) base = sp_int_negative_base(s, base);
  int bare = base == -1;   /* #to_i with no base */
  if (bare) base = 10;
  if (!s || !sp_str_int_overflows(s, base)) {
    if (mode == 0) return sp_box_int(bare ? sp_str_to_i_cruby(s) : sp_str_to_i_base(s, base));
    if (mode == 1) return sp_box_int(base ? sp_str_to_i_strict_base(s, base) : sp_str_to_i_strict(s));
    return sp_box_oint(sp_str_to_i_lenient_base(s, base));
  }
  intptr_t b = base;
  const char *rest = NULL;
  char *d = sp_int_digits_dup(s, &b, &rest);
  if (!d) sp_oom_die();
  if (mode != 0) {
    while (isspace((unsigned char)*rest)) rest++;
    if (*rest || strlen(s) != sp_str_byte_len(s)) {
      free(d);
      if (mode == 2) return sp_box_nil();
      sp_raise_cls("ArgumentError", sp_sprintf("invalid value for Integer(): \"%s\"", s));
    }
  }
  sp_Bigint *bi = sp_bigint_new_str(d, (int)b);
  free(d);
  return sp_box_bigint(bi);
}

sp_ofloat sp_poly_Float_ex(sp_RbVal v, int raise) {
  if (sp_poly_is_user_obj(v)) {
    sp_RbVal r = sp_obj_Float_val(v, raise);
    return r.tag == SP_TAG_NIL ? sp_ofloat_nil() : sp_ofloat_of(r.v.f);
  }
  if (raise) return sp_ofloat_of(sp_poly_Float(v));
  if (v.tag == SP_TAG_FLT) return sp_ofloat_of(v.v.f);
  if (v.tag == SP_TAG_INT) return sp_ofloat_of((sp_float)v.v.i);
  if (v.tag == SP_TAG_BIGINT) return sp_ofloat_of(sp_poly_to_f(v));
  if (sp_poly_is_rat_kind(v)) return sp_ofloat_of(sp_poly_to_f_with_rational(v));
  if (sp_rbval_is_string(v)) return sp_str_to_f_lenient(sp_rbval_string_bytes(v) ? sp_rbval_string_bytes(v) : sp_str_empty);
  /* a Complex is its real part when the imaginary part is an exact zero,
     as the strict form's Complex#to_f; nil otherwise */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX && v.v.p) {
    sp_Complex c = *(sp_Complex *)v.v.p;
    return sp_complex_im_f(c) != 0.0 || sp_complex_im_is_f(c) ? sp_ofloat_nil() : sp_ofloat_of(sp_complex_re_f(c));
  }
  return sp_ofloat_nil();
}

int sp_enum_collector_op(sp_RbVal v) {
  if (!(v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p)) return -1;
  const sp_Enumerator *e = (const sp_Enumerator *)v.v.p;
  const char *m = e->meth;
  /* a generator (`Enumerator.new { |y| y.yield(v) }`, a blockless
     take_while): y.yield answers what the block answers for v, and each
     the body's value, which the inline walk feeding y.yield nil does not
     compute */
  sp_bool gen = e->gen && !e->is_bsearch;
  if (!m || (e->source.tag == SP_TAG_NIL && !e->has_src)) return gen ? SP_ENUM_GEN_OP : -1;
  if (((e->sub_pat.tag == SP_TAG_OBJ && e->sub_pat.cls_id == SP_BUILTIN_REGEX) || sp_rbval_is_string(e->sub_pat)) &&
      (strncmp(m, "gsub(", 5) == 0 || strncmp(m, "gsub!(", 6) == 0))
    return SP_ENUM_GSUB_OP;
  static const struct { const char *name; int op; } ops[] = {
    { "map", SP_PENUM_MAP }, { "collect", SP_PENUM_MAP },
    { "select", SP_PENUM_SELECT }, { "filter", SP_PENUM_SELECT }, { "find_all", SP_PENUM_SELECT },
    { "reject", SP_PENUM_REJECT }, { "sort_by", SP_PENUM_SORT_BY },
    { "index", SP_PENUM_FIND_INDEX }, { "find_index", SP_PENUM_FIND_INDEX },
    { "rindex", SP_PENUM_RINDEX }, { "find", SP_PENUM_FIND }, { "detect", SP_PENUM_FIND },
    { "min_by", SP_PENUM_MIN_BY }, { "max_by", SP_PENUM_MAX_BY }, { "minmax_by", SP_PENUM_MINMAX_BY },
    { "flat_map", SP_PENUM_FLAT_MAP }, { "collect_concat", SP_PENUM_FLAT_MAP },
    { "filter_map", SP_PENUM_FILTER_MAP }, { "group_by", SP_PENUM_GROUP_BY },
    { "partition", SP_PENUM_PARTITION }, { "each_with_object", SP_ENUM_EWO_OP },
    /* the in-place ones (sp_enum_bang_new), run on the receiver itself */
    { "map!", SP_PENUM_MAP_BANG }, { "collect!", SP_PENUM_MAP_BANG }, { "sort_by!", SP_PENUM_SORT_BY_BANG },
    { "select!", SP_PENUM_SELECT_BANG }, { "filter!", SP_PENUM_FILTER_BANG }, { "reject!", SP_PENUM_REJECT_BANG },
    { "keep_if", SP_PENUM_KEEP_IF }, { "delete_if", SP_PENUM_DELETE_IF },
    { "transform_values", SP_PENUM_TRANSFORM_VALUES }, { "transform_keys", SP_PENUM_TRANSFORM_KEYS },
    { "transform_values!", SP_PENUM_TRANSFORM_VALUES_BANG }, { "transform_keys!", SP_PENUM_TRANSFORM_KEYS_BANG } };
  for (size_t i = 0; i < sizeof ops / sizeof ops[0]; i++)
    if (strcmp(m, ops[i].name) == 0) return ops[i].op;
  return gen ? SP_ENUM_GEN_OP : -1;
}

void sp_proc_compose_scan(void *p) { sp_gc_mark(p); sp_ProcCompose *c = (sp_ProcCompose *)p; if (c->outer) sp_gc_mark(c->outer); if (c->inner) sp_gc_mark(c->inner); }

void sp_curry_proc_scan(void *p) { sp_gc_mark(p); sp_curry_scan(p); }

void sp_hashproc_cap_scan(void *p) { sp_gc_mark(p); }

int sp_bigint_cmp_f(sp_Bigint *a, double d) {
  if (isnan(d)) return 2;
  if (isinf(d)) return d < 0 ? 1 : -1;
  SP_GC_ROOT(a);
  double fi = trunc(d);
  sp_Bigint *bi;
  if (fi > -9223372036854775808.0 && fi < 9223372036854775808.0) bi = sp_bigint_new_int((int64_t)fi);
  else {
    char buf[400];
    snprintf(buf, sizeof buf, "%.0f", fi);
    bi = sp_bigint_new_str(buf, 10);
  }
  int c = sp_bigint_cmp(a, bi);
  if (c != 0) return c > 0 ? 1 : -1;
  if (d > fi) return -1;
  if (d < fi) return 1;
  return 0;
}

/* ---- Cold pure boxed/IO/enumerator/range/sort helpers evicted from spinel_rt.h ---- */
SP_NOINLINE sp_RbVal sp_poly_bitop_slow(sp_RbVal a, sp_RbVal b, int op) {
  /* a user class's own &/|/^ comes first: coercing the object to an integer
     answered a builtin result for a method the class had written (#3501) */
  if (a.tag == SP_TAG_OBJ && a.cls_id >= 0)
    return sp_poly_binop_bad(op == 0 ? "&" : op == 1 ? "|" : "^", a, b);
  if (a.tag == SP_TAG_NIL || a.tag == SP_TAG_BOOL) {
    sp_bool av = sp_poly_truthy(a), bv = sp_poly_truthy(b);
    return sp_box_bool(op == 0 ? (av && bv) : op == 1 ? (av || bv) : (av != bv));
  }
  /* Two ARRAYS: `&` and `|` are Array's set operations, as `+` and `-` already
     are on this path. Read as integer arithmetic they answered 0, so a fold
     over an array of arrays lost its result silently (#3966). An object
     operand converts through its #to_ary first, as sp_poly_add's does. */
  if (a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id) && sp_poly_is_user_obj(b) && op != 2)
    b = sp_poly_ary_operand(b);
  if (a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id) &&
      b.tag == SP_TAG_OBJ && sp_poly_is_array_kind(b.cls_id) && op != 2) {
    SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
    sp_PolyArray *pa = sp_poly_to_poly_array(a); SP_GC_ROOT(pa);
    sp_PolyArray *pb = sp_poly_to_poly_array(b); SP_GC_ROOT(pb);
    return sp_box_poly_array(op == 0 ? sp_PolyArray_intersect(pa, pb)
                                     : sp_PolyArray_union(pa, pb));
  }
  /* Integer's own reading of the operator, and Integer's alone: a Float,
     Rational or Complex receiver has no `&`, `|` or `^` in Ruby at all, and
     reading it as an integer answered a bitwise result for the truncated
     value. This has to come BEFORE the bignum arm below, which converts BOTH
     sides with sp_poly_as_bigint -- a Bignum on either side otherwise carried
     a Float or a String receiver into it as a zero. Everything with a meaning
     of its own for the operator was answered above. */
  if (a.tag != SP_TAG_INT && a.tag != SP_TAG_BIGINT)
    return sp_poly_binop_bad(op == 0 ? "&" : op == 1 ? "|" : "^", a, b);
  /* ... and only an Integer operand: any other is coerced (a user class's
     #coerce) or fails to be, where reading it as an integer answered
     `1 & true` as 1 */
  if (b.tag != SP_TAG_INT && b.tag != SP_TAG_BIGINT)
    return sp_poly_binop_bad(op == 0 ? "&" : op == 1 ? "|" : "^", a, b);
  /* A bignum operand keeps its width: truncating both sides to int64 first
     turned `x ^ (x << 17)` into a negative int once the shift had promoted,
     which is how a masked xorshift diverged from CRuby for good (#3371). `&`
     is the exception the other way -- masking a bignum with a 64-bit constant
     is the truncation idiom, and its result fits an int by construction, so it
     still goes through the bignum path and lands back in range. */
  if (a.tag == SP_TAG_BIGINT || b.tag == SP_TAG_BIGINT) {
    sp_Bigint *ba = sp_poly_as_bigint(a), *bb = sp_poly_as_bigint(b);
    if (ba && bb) {
      sp_Bigint *r = op == 0 ? sp_bigint_and(ba, bb)
                   : op == 1 ? sp_bigint_or(ba, bb) : sp_bigint_xor(ba, bb);
      return sp_box_bigint(r);
    }
  }
  sp_int ai = sp_poly_to_i(a), bi = sp_poly_to_i(b);
  return sp_box_int(op == 0 ? (ai & bi) : op == 1 ? (ai | bi) : (ai ^ bi));
}

int sp_sock_rl_flag(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return -1;
  if (v.tag == SP_TAG_BOOL) return v.v.i ? 1 : 0;
  if (v.tag == SP_TAG_SYM) {
    const char *n = sp_sym_to_s((sp_sym)v.v.i);
    if (strcmp(n, "hostname") == 0) return 1;
    if (strcmp(n, "numeric") == 0) return 0;
    sp_raise_cls("ArgumentError", sp_sprintf("invalid reverse_lookup flag: :%s", n));
  }
  sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Symbol)", sp_poly_class_name(v)));
  return -1;
}

sp_Tms sp_process_times(void) {
  sp_Tms t;
  struct tms b;
  double hz = (double)sysconf(_SC_CLK_TCK);
  if (hz <= 0) hz = 100.0;
  if (times(&b) == (clock_t)-1) { t.utime = t.stime = t.cutime = t.cstime = 0.0; return t; }
  t.utime  = (sp_float)b.tms_utime  / hz;
  t.stime  = (sp_float)b.tms_stime  / hz;
  t.cutime = (sp_float)b.tms_cutime / hz;
  t.cstime = (sp_float)b.tms_cstime / hz;
  return t;
}

sp_RbVal sp_poly_complex_soft_obj(sp_RbVal v) {
  sp_RbVal a;
  if (sp_obj_conv(v, 9, 1, &a) == 1 && a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_COMPLEX && a.v.p) return a;
  return sp_box_nil();
}
sp_Complex sp_poly_complex_arg(sp_RbVal v, int *cplx, int lone) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX && v.v.p) { *cplx = 1; return *(sp_Complex *)v.v.p; }
  if (sp_rbval_is_string(v)) { *cplx = 1; return sp_str_to_c_strict(sp_rbval_string_bytes(v) ? sp_rbval_string_bytes(v) : sp_str_empty); }
  if (v.tag == SP_TAG_NIL) sp_raise_cls("TypeError", "can't convert nil into Complex");
  if (v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT) return sp_complex_new(sp_poly_to_f(v), 0.0, 0);
  if (v.tag == SP_TAG_FLT || (v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_RATIONAL || v.cls_id == SP_BUILTIN_BIG_RATIONAL)))
    return sp_complex_new(sp_poly_to_f(v), 0.0, SP_CPLX_RE_F);
  /* a lone object converts through its #to_c (row 9 of the generated
     bridge), which must answer a Complex (rb_convert_type_with_id) */
  if (lone && sp_poly_is_user_obj(v) && v.v.p) {
    sp_RbVal a;
    if (sp_obj_conv(v, 9, 0, &a) == 1) {
      if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_COMPLEX && a.v.p) { *cplx = 1; return *(sp_Complex *)a.v.p; }
      const char *cn = sp_poly_class_name(v);
      sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Complex (%s#to_c gives %s)", cn, cn, sp_poly_class_name(a)));
    }
  }
  if (lone) sp_raise_cls("TypeError", sp_sprintf("can't convert %s into Complex", sp_convert_src_name(v)));
  sp_raise_cls("TypeError", "not a real");
  return sp_complex_new(0, 0, 0);
}

sp_bool sp_frange_cover_poly(sp_FloatRange r, sp_RbVal v) {
  if (v.tag == SP_TAG_INT) return sp_frange_cover_i(r, v.v.i);   /* exactly (#7505) */
  if (v.tag == SP_TAG_FLT || v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT ||
      (v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_RATIONAL || v.cls_id == SP_BUILTIN_BIG_RATIONAL)))
    return sp_frange_cover(r, sp_poly_to_f(v));
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX && v.v.p) {
    sp_Complex z = *(sp_Complex *)v.v.p;
    return sp_complex_im_f(z) == 0 && sp_frange_cover(r, sp_complex_re_f(z));
  }
  return 0;
}

SP_UNUSED sp_int sp_poly_cmp_ans(sp_RbVal r, sp_RbVal a, sp_RbVal b) {
  if (SP_UNLIKELY(r.tag == SP_TAG_NIL))
    sp_raise_cls("ArgumentError", sp_sprintf("comparison of %s with %s failed", sp_poly_class_name(a), sp_cmperr_desc(b)));
  /* a Bignum, a Float or a Rational answer counts by its sign, as
     rb_cmpint reads it (a Rational's denominator is positive) */
  if (SP_UNLIKELY(r.tag == SP_TAG_BIGINT && r.v.p)) { int s = sp_bigint_sign((sp_Bigint *)r.v.p); return (s > 0) - (s < 0); }
  if (SP_UNLIKELY(r.tag == SP_TAG_FLT)) return (r.v.f > 0) - (r.v.f < 0);
  if (SP_UNLIKELY(sp_poly_is_rational(r) && r.v.p)) { sp_int n = ((sp_Rational *)r.v.p)->num; return (n > 0) - (n < 0); }
  if (SP_UNLIKELY(sp_poly_is_brat(r) && r.v.p)) { int s = sp_bigint_sign(((sp_BigRational *)r.v.p)->num); return (s > 0) - (s < 0); }
  if (SP_LIKELY(r.tag == SP_TAG_INT)) return r.v.i;
  /* anything else is asked `> 0` and `< 0`, as rb_cmpint asks it: a String
     or a Symbol fails the comparison with 0, an Array or true has no `>` */
  if (sp_poly_gt(r, sp_box_int(0))) return 1;
  if (sp_poly_lt(r, sp_box_int(0))) return -1;
  return 0;
}

SP_UNUSED sp_bool sp_frange_cover_frange(sp_FloatRange a, sp_FloatRange b) {
  int abn = (a.omitted & SP_FRANGE_NO_BEGIN) != 0, aen = (a.omitted & SP_FRANGE_NO_END) != 0;
  int bbn = (b.omitted & SP_FRANGE_NO_BEGIN) != 0, ben = (b.omitted & SP_FRANGE_NO_END) != 0;
  int aex = a.excl != 0, bex = b.excl != 0;
  /* (a NaN bound compares with nothing, so it is never covered) */
  if (!bbn && !ben && !(b.first < b.last || (b.first == b.last && !bex))) return 0;
  if (!abn && (bbn || !(b.first >= a.first))) return 0;
  /* two open ends are equal: an excluded one covers only an excluded one */
  if (aen) return !(ben && aex && !bex);
  if (ben) return 0;
  if (aex && !bex) return b.last < a.last;
  return b.last <= a.last;
}

SP_UNUSED sp_bool sp_range_poly_cover(sp_RbVal lo, sp_RbVal hi, sp_int excl, sp_RbVal x) {
  sp_bool ok = TRUE;
  /* (not handed to sp_poly_cmp as it is: a Complex reads there as no number, where Ruby compares a real one and refuses the rest) */
  if (x.tag == SP_TAG_OBJ && x.cls_id == SP_BUILTIN_COMPLEX && x.v.p) {
    sp_Complex *z = (sp_Complex *)x.v.p;
    if (sp_complex_im_f(*z) != 0) return FALSE;
    x = sp_box_float(sp_complex_re_f(*z));
  }
  if (lo.tag != SP_TAG_NIL) { sp_int c = sp_poly_cmp(lo, x, &ok); if (!ok || c > 0) return FALSE; }
  if (hi.tag == SP_TAG_NIL) return TRUE;
  sp_int c = sp_poly_cmp(x, hi, &ok);
  return ok && (excl ? c < 0 : c <= 0);
}

SP_UNUSED sp_bool sp_range_cover_srange(sp_Range a, sp_StrRange b) {
  int a_end = a.fe || !a.noend;
  if (a_end && !b.last) return 0;
  if (!a.nobeg && !b.first) return 0;
  if (b.first && b.last && (b.excl ? sp_str_cmp_bytes(sp_srange_first(b), sp_srange_last(b)) >= 0 : sp_str_cmp_bytes(sp_srange_first(b), sp_srange_last(b)) > 0)) return 0;
  /* b's begin against a's ends: an Integer never compares with it */
  if (b.first && (!a.nobeg || a_end)) return 0;
  if (b.last && a_end) return 0;
  /* a has no end: b's end is below it, or both are open (equal) */
  if (a.excl == b.excl) return 1;
  return a.excl ? b.last != NULL : 1;
}

SP_UNUSED int64_t sp_time_sec_split_f(double s, int32_t *nsec) {
  if (SP_UNLIKELY(!isfinite(s))) sp_raise_cls("FloatDomainError", isnan(s) ? "NaN" : s > 0 ? "Infinity" : "-Infinity");
  double w = floor(s);
  if (SP_UNLIKELY(w >= 9223372036854775808.0 || w < -9223372036854775808.0))
    sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
  double f = s - w, n = floor(f * 1e9);
  /* f * 1e9 rounds, so the floor of the exact product may be one off */
  if (fma(f, 1e9, -n) < 0) n -= 1;
  else if (fma(f, 1e9, -(n + 1)) >= 0) n += 1;
  *nsec = (int32_t)n;
  return (int64_t)w;
}

SP_NORETURN void sp_complex_reject_bool(sp_RbVal re, sp_RbVal im, int argc) {
  SP_GC_ROOT_RBVAL(re); SP_GC_ROOT_RBVAL(im);
  if (re.tag == SP_TAG_NIL || (argc == 2 && im.tag == SP_TAG_NIL))
    sp_raise_cls("TypeError", "can't convert nil into Complex");
  if (argc == 2) {
    if (sp_rbval_is_string(re)) (void)sp_str_to_c_strict(sp_rbval_string_bytes(re));
    if (sp_rbval_is_string(im)) (void)sp_str_to_c_strict(sp_rbval_string_bytes(im));
    sp_raise_cls("TypeError", "not a real");
  }
  sp_raise_cls("TypeError", re.v.b ? "can't convert true into Complex" :
                                  "can't convert false into Complex");
}

sp_bool sp_poly_hash_subset(sp_RbVal a, sp_RbVal b, int strict) {
  if (a.tag != SP_TAG_OBJ || !a.v.p || b.tag != SP_TAG_OBJ || !b.v.p) return FALSE;
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  sp_int na = sp_poly_length(a), nb = sp_poly_length(b);
  if (strict ? (na >= nb) : (na > nb)) return FALSE;
  if (na == 0) return TRUE;
  if (a.v.p == b.v.p && a.cls_id == b.cls_id) return !strict;
  sp_RbVal k = sp_box_nil(), va = sp_box_nil(), vb = sp_box_nil();
  SP_GC_ROOT_RBVAL(k); SP_GC_ROOT_RBVAL(va); SP_GC_ROOT_RBVAL(vb);
  int a_str = (a.cls_id == SP_BUILTIN_STR_INT_HASH || a.cls_id == SP_BUILTIN_STR_STR_HASH);
  if (sp_poly_is_prim_hash_kind(a.cls_id) &&
      (sp_poly_is_prim_hash_kind(b.cls_id) || (a_str && b.cls_id == SP_BUILTIN_STR_POLY_HASH))) {
    int b_str = (b.cls_id == SP_BUILTIN_STR_INT_HASH || b.cls_id == SP_BUILTIN_STR_STR_HASH ||
                 b.cls_id == SP_BUILTIN_STR_POLY_HASH);
    if (a_str != b_str) return FALSE;
    if (a_str) {
      int fallback = 0;
      for (sp_int i = 0; i < na; i++) {
        const char *sk;
        if (a.cls_id == SP_BUILTIN_STR_INT_HASH) {
          sp_StrIntHash *ah = (sp_StrIntHash *)a.v.p;
          sk = ah->order[i];
          sp_int ai = sp_StrIntHash_find_slot(ah, sk);
          if (ai < 0) continue;
          va = (SP_UNLIKELY(ah->vnil != NULL) && sp_nilbit_get(ah->vnil, ai))
                   ? sp_box_nil() : sp_box_int(ah->vals[ai]);
        } else {
          sp_StrStrHash *ah = (sp_StrStrHash *)a.v.p;
          sk = ah->order[i];
          sp_int ai = sp_StrStrHash_find_slot(ah, sk);
          if (ai < 0) continue;
          va = SP_SEBOX(ah->vals[ai]);
        }
        if (b.cls_id == SP_BUILTIN_STR_INT_HASH) {
          sp_StrIntHash *bh = (sp_StrIntHash *)b.v.p;
          sp_int bi = sp_StrIntHash_find_slot(bh, sk);
          if (bi < 0) return FALSE;
          vb = (SP_UNLIKELY(bh->vnil != NULL) && sp_nilbit_get(bh->vnil, bi))
                   ? sp_box_nil() : sp_box_int(bh->vals[bi]);
        } else if (b.cls_id == SP_BUILTIN_STR_STR_HASH) {
          sp_StrStrHash *bh = (sp_StrStrHash *)b.v.p;
          sp_int bi = sp_StrStrHash_find_slot(bh, sk);
          if (bi < 0) return FALSE;
          vb = SP_SEBOX(bh->vals[bi]);
        } else {
          sp_StrPolyHash *bh = (sp_StrPolyHash *)b.v.p;
          sp_int bi = sp_StrPolyHash_find_slot(bh, sk);
          if (bi < 0) return FALSE;
          vb = bh->vals[bi];
          if (vb.tag == SP_TAG_OBJ &&
              (vb.cls_id != SP_BUILTIN_STRBUF ||
               (SP_UNLIKELY(sp_bsub_cls_fn != NULL) && sp_bsub_cls_fn(vb) >= 0))) {
            fallback = 1;
            break;
          }
        }
        if (!sp_poly_rb_equal(va, vb)) return FALSE;
      }
      if (!fallback) return TRUE;
    } else {
      for (sp_int i = 0; i < na; i++) {
        sp_int ik;
        if (a.cls_id == SP_BUILTIN_INT_INT_HASH) {
          sp_IntIntHash *ah = (sp_IntIntHash *)a.v.p;
          ik = ah->order[i];
          sp_int ai = sp_IntIntHash_find_slot(ah, ik);
          if (ai < 0) continue;
          va = (SP_UNLIKELY(ah->vnil != NULL) && sp_nilbit_get(ah->vnil, ai))
                   ? sp_box_nil() : sp_box_int(ah->vals[ai]);
        } else {
          sp_IntStrHash *ah = (sp_IntStrHash *)a.v.p;
          ik = ah->order[i];
          sp_int ai = sp_IntStrHash_find_slot(ah, ik);
          if (ai < 0) continue;
          va = SP_SEBOX(ah->vals[ai]);
        }
        if (b.cls_id == SP_BUILTIN_INT_INT_HASH) {
          sp_IntIntHash *bh = (sp_IntIntHash *)b.v.p;
          sp_int bi = sp_IntIntHash_find_slot(bh, ik);
          if (bi < 0) return FALSE;
          vb = (SP_UNLIKELY(bh->vnil != NULL) && sp_nilbit_get(bh->vnil, bi))
                   ? sp_box_nil() : sp_box_int(bh->vals[bi]);
        } else {
          sp_IntStrHash *bh = (sp_IntStrHash *)b.v.p;
          sp_int bi = sp_IntStrHash_find_slot(bh, ik);
          if (bi < 0) return FALSE;
          vb = SP_SEBOX(bh->vals[bi]);
        }
        if (!sp_poly_rb_equal(va, vb)) return FALSE;
      }
      return TRUE;
    }
  }
  sp_PolyArray *ks = sp_poly_hash_snapshot_keys(a);
  SP_GC_ROOT(ks);
  sp_raw_key_idx raw_idx;
  memset(&raw_idx, 0, sizeof(raw_idx));
  SP_GC_ROOT(raw_idx.tab);
  sp_int live_cur = 0;
  for (sp_int i = 0; i < ks->len; i++) {
    k = ks->data[i];
    if (!sp_poly_hash_find_live_by_raw_key_cur(a, &live_cur, &raw_idx, k, &va)) continue;
    sp_bool found = FALSE;
    vb = sp_poly_hash_probe(b, k, &found);
    if (!found || !sp_poly_rb_equal(va, vb)) return FALSE;
  }
  return TRUE;
}

sp_float sp_poly_Float(sp_RbVal v) {
  if (v.tag == SP_TAG_FLT) return v.v.f;
  if (v.tag == SP_TAG_INT) return (sp_float)v.v.i;
  if (v.tag == SP_TAG_BIGINT) return sp_poly_to_f(v);
  /* a Rational is a real number Kernel#Float converts (Float(1/2r) is 0.5);
     without an arm it reached the raise below as "can't convert Rational" */
  if (sp_poly_is_rational(v) || sp_poly_is_brat(v)) return sp_poly_to_f(v);
  /* a Time by its #to_f, and a Complex by its real part when its imaginary
     part is an exact zero (RangeError otherwise), as sp_poly_to_f converts */
  if (v.tag == SP_TAG_OBJ && v.v.p && (v.cls_id == SP_BUILTIN_TIME || v.cls_id == SP_BUILTIN_COMPLEX)) return sp_poly_to_f(v);
  if (sp_rbval_is_string(v)) return sp_str_to_f_strict(sp_rbval_string_bytes(v) ? sp_rbval_string_bytes(v) : sp_str_empty);
  /* a user object converts through its own #to_f */
  if (sp_poly_is_user_obj(v)) return sp_poly_Float_ex(v, 1).v;   /* raise: never nil */
  sp_raise_cls("TypeError", sp_sprintf("can't convert %s into Float", sp_convert_src_name(v)));
  return 0.0;
}

sp_RbVal sp_poly_int_powmod(sp_RbVal v, sp_RbVal e, sp_RbVal m) {
  if (v.tag != SP_TAG_INT && v.tag != SP_TAG_BIGINT) sp_raise_poly_nomethod("pow", v);
  sp_powmod_args_chk(e, m);
  if (v.tag == SP_TAG_INT && e.tag == SP_TAG_INT && m.tag == SP_TAG_INT) return sp_box_int(sp_powmod(v.v.i, e.v.i, m.v.i));
  sp_Bigint *base = sp_poly_int_operand(v, "pow"); SP_GC_ROOT(base);
  sp_Bigint *mod = sp_poly_int_operand(m, "pow"); SP_GC_ROOT(mod);
  if (sp_bigint_sign(mod) == 0) sp_raise_cls("ZeroDivisionError", "divided by 0");
  if (e.tag == SP_TAG_BIGINT) return sp_box_bigint(sp_bigint_powmod_big(base, (sp_Bigint *)e.v.p, mod));
  sp_int ei = sp_poly_to_i(e);
  if (ei < 0) sp_raise_cls("RangeError", "Integer#pow() 1st argument cannot be negative when 2nd argument specified");
  return sp_box_bigint(sp_bigint_powmod(base, ei, mod));
}

sp_RbVal sp_num_step_chk(sp_RbVal s, int nil_raises) {
  if (s.tag == SP_TAG_INT || s.tag == SP_TAG_FLT) return s;
  if (s.tag == SP_TAG_NIL) {
    if (nil_raises) sp_raise_cls("TypeError", "step must be numeric");
    return sp_box_int(1);
  }
  if (sp_rbval_is_string(s) || s.tag == SP_TAG_SYM || (s.tag == SP_TAG_OBJ && s.cls_id == SP_BUILTIN_TIME))
    sp_raise_cls("ArgumentError", sp_sprintf("comparison of %s with 0 failed", sp_poly_class_name(s)));
  if (s.tag == SP_TAG_BOOL)
    sp_raise_cls("TypeError", s.v.b ? "0 can't be coerced into TrueClass" : "0 can't be coerced into FalseClass");
  if (s.tag != SP_TAG_OBJ) return s;
  if (sp_poly_is_hash_kind(s.cls_id)) sp_raise_cls("TypeError", "no implicit conversion of Integer into Hash");
  if (sp_poly_is_array_kind(s.cls_id) || s.cls_id == SP_BUILTIN_RANGE || s.cls_id == SP_BUILTIN_FLOAT_RANGE ||
      s.cls_id == SP_BUILTIN_STR_RANGE || s.cls_id == SP_BUILTIN_TIME_RANGE || s.cls_id == SP_BUILTIN_OBJ_RANGE)
    sp_raise_cls("TypeError", sp_sprintf("0 can't be coerced into %s", sp_poly_class_name(s)));
  return s;
}

sp_bool sp_poly_int_bits_test(sp_RbVal v, sp_RbVal m, int which) {
  static const char *const names[] = { "allbits?", "anybits?", "nobits?" };
  if (v.tag != SP_TAG_INT && v.tag != SP_TAG_BIGINT) sp_raise_poly_nomethod(names[which], v);
  if (v.tag == SP_TAG_INT && m.tag == SP_TAG_INT) {
    sp_int x = v.v.i & m.v.i;
    return which == 0 ? x == m.v.i : which == 1 ? x != 0 : x == 0;
  }
  sp_Bigint *a = sp_poly_int_operand(v, names[which]); SP_GC_ROOT(a);
  sp_Bigint *b = sp_poly_int_operand(m, names[which]); SP_GC_ROOT(b);
  sp_Bigint *x = sp_bigint_and(a, b); SP_GC_ROOT(x);
  return which == 0 ? sp_bigint_cmp(x, b) == 0 : which == 1 ? sp_bigint_sign(x) != 0 : sp_bigint_sign(x) == 0;
}

SP_UNUSED sp_int sp_powmod_box(sp_int b, sp_RbVal e, sp_RbVal m) {
  sp_powmod_args_chk(e, m);
  if (e.tag != SP_TAG_BIGINT) return sp_powmod_arg(b, sp_poly_arg_int_chk(e), m);
  SP_GC_ROOT_RBVAL(m);
  sp_Bigint *bb = sp_bigint_new_int(b); SP_GC_ROOT(bb);
  sp_Bigint *mb = m.tag == SP_TAG_BIGINT ? (sp_Bigint *)m.v.p : sp_bigint_new_int(m.v.i); SP_GC_ROOT(mb);
  sp_Bigint *r = sp_bigint_powmod_big(bb, (sp_Bigint *)e.v.p, mb);
  if (!sp_bigint_fits_int(r))
    sp_raise_cls("NotImplementedError", "Integer#pow with this Bignum modulus answers a Bignum, which this Integer-typed call cannot hold");
  return (sp_int)sp_bigint_to_int(r);
}

sp_int sp_poly_bit_index_arg(sp_RbVal v) {
  if (v.tag == SP_TAG_BIGINT && v.v.p && !sp_bigint_fits_int((sp_Bigint *)v.v.p))
    return sp_bigint_sign((sp_Bigint *)v.v.p) > 0 ? INTPTR_MAX : INTPTR_MIN + 1;
  if (v.tag == SP_TAG_FLT) {
    sp_poly_flo_domain_ck(v.v.f);
    if (v.v.f >= -(sp_float)INTPTR_MIN) return INTPTR_MAX;
    if (v.v.f <= (sp_float)INTPTR_MIN) return INTPTR_MIN + 1;
    return (sp_int)v.v.f;
  }
  return sp_poly_to_int_arg(v);
}

sp_IntArray *sp_poly_int_digits(sp_RbVal v, sp_int base) {
  if (v.tag == SP_TAG_INT) return sp_int_digits(v.v.i, base);
  if (v.tag != SP_TAG_BIGINT) sp_raise_poly_nomethod("digits", v);
  /* the receiver is checked before the radix, as on a Fixnum */
  if (sp_bigint_sign((sp_Bigint *)v.v.p) < 0) sp_raise_cls("Math::DomainError", "out of domain");
  if (base < 0) sp_raise_cls("ArgumentError", "negative radix");
  if (base < 2) sp_raise_cls("ArgumentError", sp_sprintf("invalid radix %lld", (long long)base));
  sp_int *buf = NULL;
  sp_int n = sp_bigint_digits_buf((sp_Bigint *)v.v.p, base, &buf);
  if (n < 0) sp_raise_cls("Math::DomainError", "out of domain");
  sp_IntArray *r = sp_IntArray_new(); SP_GC_ROOT(r);
  for (sp_int i = 0; i < n; i++) sp_IntArray_push(r, buf[i]);
  free(buf);
  return r;
}

SP_UNUSED sp_int sp_int_bit_range_of(sp_int n, sp_Range r) {
  if (r.nobeg) {
    if (r.noend) sp_raise_cls("ArgumentError", "comparison of NilClass with 0 failed");
    if (r.last < 0) return 0;
    sp_int w = r.last + (r.excl ? 0 : 1);
    uint64_t mask = w >= 64 ? ~(uint64_t)0 : (((uint64_t)1 << w) - 1);
    if (((uint64_t)n & mask) == 0) return 0;
    sp_raise_cls("ArgumentError", "The beginless range for Integer#[] results in infinity");
  }
  return sp_int_bit_range(n, r.first, sp_range_bit_width(r, r.first));
}

int sp_poly_bsub_cmp(sp_RbVal a, sp_RbVal b, sp_int *r, sp_bool *comparable) {
  sp_RbVal u;
  if (!sp_poly_user_cmp("<=>", a, b, &u)) return 0;
  sp_poly_bsub_ran = 1;
  if (u.tag == SP_TAG_INT) { *comparable = TRUE; *r = (u.v.i > 0) - (u.v.i < 0); return 1; }
  /* (nil: not comparable; a Float, Bignum or Rational by its sign) */
  sp_bool ok = FALSE;
  sp_int c = u.tag == SP_TAG_NIL ? 0 : sp_poly_cmp(u, sp_box_int(0), &ok);
  *comparable = ok; *r = ok ? (c > 0) - (c < 0) : 0;
  return 1;
}

sp_RbVal sp_obj_clamp(sp_RbVal v, sp_RbVal lo, sp_RbVal hi) {
  /* Each operand can be a heap object and sp_poly_cmp_ck dispatches the user
     `<=>` (which allocates), so root all three -- v is live but unused across
     the first lo<=>hi comparison, lo/hi across the later ones. */
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(lo); SP_GC_ROOT_RBVAL(hi);
  sp_obj_clamp_bounds_ck(lo, hi);
  if (lo.tag != SP_TAG_NIL) {
    sp_int c1 = sp_poly_cmp_ck(v, lo);
    if (c1 == 0) return v;
    if (c1 < 0) return lo;
  }
  if (hi.tag != SP_TAG_NIL && sp_poly_cmp_ck(v, hi) > 0) return hi;
  return v;
}

sp_RbVal sp_PolyArray_delete(sp_PolyArray *a, sp_RbVal v) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("delete");
  /* sp_poly_eq can allocate (bigint promotion) and so trigger a collection
     mid-loop; a and v may be reachable only through the call expression. */
  SP_GC_ROOT(a); SP_GC_ROOT_RBVAL(v);
  if (a->frozen) { sp_poly_frozen_delete_scan(a, v, a, SP_BUILTIN_POLY_ARRAY); return sp_box_nil(); }
  sp_int w = 0; int found = 0;
  sp_RbVal removed = sp_box_nil(); SP_GC_ROOT_RBVAL(removed);
  for (sp_int i = 0; i < a->len; i++) {
    sp_RbVal e = a->data[i]; SP_GC_ROOT_RBVAL(e);
    if (sp_poly_rb_equal(e, v)) { removed = e; found = 1; continue; }
    if (w != i) {
      if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_POLY_ARRAY); return sp_box_nil(); }
      while (a->len < w) sp_PolyArray_push(a, sp_box_nil());
      if (w < a->len) a->data[w] = e; else sp_PolyArray_push(a, e);
    }
    w++;
  }
  if (a->len == w) return sp_box_nil();
  if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_POLY_ARRAY); return sp_box_nil(); }
  if (w < a->len) a->len = w;
  return found ? removed : v;
}

sp_PolyArray *sp_poly_to_poly_array(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_POLY_ARRAY) return (sp_PolyArray *)v.v.p;
  /* v is read AFTER the allocation below, and every caller hands it over as a
     bare temporary -- a freshly built typed array whose only root was the
     frame that returned it. Without this the new array's allocation collected
     the source, the pool handed the block on, and the copy read a different
     object. The early return above stays free of the root. */
  SP_GC_ROOT_RBVAL(v);
  sp_int n = sp_poly_arr_len(v);
  sp_PolyArray *r = n > 0 ? sp_PolyArray_new_cap(n) : sp_PolyArray_new();
  n = sp_poly_arr_len(v);
  while (SP_UNLIKELY(r->cap < n)) sp_PolyArray_grow_to(r, n);
  if (n > 0) {
    sp_poly_copy_arr_elems(v, r->data, n);
    r->len = n;
  }
  return r;
}

SP_UNUSED sp_StrRange sp_poly_srange_recv(sp_RbVal v, const char *m) {
  sp_StrRange r = {0};
  /* the Range as kept: its readers take the endpoints off the handles */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STR_RANGE && v.v.p) {
    r = *(sp_StrRange *)v.v.p;
    /* the String Range's bsearch names the String class */
    if (r.sym && r.first && strcmp(m, "bsearch") == 0) sp_raise_cls("TypeError", "can't do binary search for Symbol");
    return r;
  }
  sp_raise_nomethod(sp_nomethod_msg(m, v));
  return r;
}

void sp_poly_arr_fit_check(int cls, sp_RbVal v) {
  switch (cls) {
    case SP_BUILTIN_INT_ARRAY:
      if (v.tag != SP_TAG_INT && v.tag != SP_TAG_NIL) sp_raise_writeback_kind(v, "Integer");
      return;
    case SP_BUILTIN_SYM_ARRAY:
      if (v.tag != SP_TAG_SYM) sp_raise_writeback_kind(v, "Symbol");
      return;
    case SP_BUILTIN_FLT_ARRAY:
      if (v.tag != SP_TAG_FLT && v.tag != SP_TAG_INT && v.tag != SP_TAG_NIL) sp_raise_writeback_kind(v, "Float");
      return;
    case SP_BUILTIN_STR_ARRAY:
      if (!sp_rbval_is_string(v)) sp_raise_writeback_kind(v, "String");
      return;
  }
}

sp_bool sp_poly_array_frozen(sp_RbVal v) {
  switch (v.cls_id) {
    case SP_BUILTIN_INT_ARRAY:
    case SP_BUILTIN_SYM_ARRAY:  return ((sp_IntArray *)v.v.p)->frozen != 0;
    case SP_BUILTIN_FLT_ARRAY:  return ((sp_FloatArray *)v.v.p)->frozen != 0;
    case SP_BUILTIN_STR_ARRAY:  return ((sp_StrArray *)v.v.p)->frozen != 0;
    case SP_BUILTIN_POLY_ARRAY: return ((sp_PolyArray *)v.v.p)->frozen != 0;
    case SP_BUILTIN_PTR_ARRAY:  return ((sp_PtrArray *)v.v.p)->frozen != 0;
  }
  return FALSE;
}

void sp_poly_arr_live_truncate(sp_RbVal a, sp_int n) {
  if (a.tag != SP_TAG_OBJ || !a.v.p || n < 0 || n >= sp_poly_arr_len(a)) return;
  if (sp_poly_array_frozen(a)) sp_raise_frozen_array_at(a.v.p, a.cls_id);
  switch (a.cls_id) {
    case SP_BUILTIN_INT_ARRAY:
    case SP_BUILTIN_SYM_ARRAY:  ((sp_IntArray *)a.v.p)->len = n; return;
    case SP_BUILTIN_FLT_ARRAY:  ((sp_FloatArray *)a.v.p)->len = n; return;
    case SP_BUILTIN_STR_ARRAY:  ((sp_StrArray *)a.v.p)->len = n; return;
    case SP_BUILTIN_POLY_ARRAY: ((sp_PolyArray *)a.v.p)->len = n; return;
    case SP_BUILTIN_PTR_ARRAY:  ((sp_PtrArray *)a.v.p)->len = n; return;
  }
}

void sp_poly_arr_live_grow(sp_RbVal a, sp_int n) {
  if (a.tag != SP_TAG_OBJ || !a.v.p || n <= sp_poly_arr_len(a)) return;
  switch (a.cls_id) {
    case SP_BUILTIN_INT_ARRAY:
    case SP_BUILTIN_SYM_ARRAY:  sp_IntArray_set_nil((sp_IntArray *)a.v.p, n - 1); return;
    case SP_BUILTIN_FLT_ARRAY:  sp_FloatArray_set_nil((sp_FloatArray *)a.v.p, n - 1); return;
    case SP_BUILTIN_STR_ARRAY:  sp_StrArray_set_e((sp_StrArray *)a.v.p, n - 1, NULL); return;
    case SP_BUILTIN_POLY_ARRAY: sp_PolyArray_set((sp_PolyArray *)a.v.p, n - 1, sp_box_nil()); return;
    case SP_BUILTIN_PTR_ARRAY:  sp_PtrArray_set_grow((sp_PtrArray *)a.v.p, n - 1, NULL); return;
  }
}

sp_int sp_poly_arr_misfit(sp_RbVal orig, const sp_PolyArray *work) {
  for (sp_int i = 0; i < work->len; i++) {
    sp_RbVal e = work->data[i];
    switch (orig.cls_id) {
      case SP_BUILTIN_INT_ARRAY: if (e.tag != SP_TAG_INT && e.tag != SP_TAG_NIL) return i; break;
      case SP_BUILTIN_FLT_ARRAY: if (e.tag != SP_TAG_FLT && e.tag != SP_TAG_NIL) return i; break;
      case SP_BUILTIN_STR_ARRAY: if (!sp_rbval_is_string(e)) return i; break;
      default: return i;
    }
  }
  return -1;
}

void sp_str_aset_range_span(sp_Range original, sp_int len, sp_int *first, sp_int *count) {
  sp_Range r = sp_range_ix(original);
  *first = r.nobeg ? 0 : (r.first < 0 ? r.first + len : r.first);
  if (*first < 0 || *first > len)
    sp_raise_cls("RangeError", sp_sprintf("%s out of range", sp_range_str(original)));
  if (r.noend || r.last >= len) {
    *count = len - *first;
  } else {
    sp_int last = r.last < 0 ? r.last + len : r.last;
    *count = last >= *first ? last - *first + (r.excl ? 0 : 1) : 0;
  }
}

sp_PolyArray *sp_PolyArray_slice_bang(sp_PolyArray *a, sp_int from, sp_int n) {SP_GC_ROOT(a);
  if (SP_UNLIKELY(!a)) sp_nil_recv("slice!");
  if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_POLY_ARRAY); return sp_PolyArray_new(); }
  /* a start past the end is nil, not an empty slice (#3607) */
  if (from < 0) from += a->len;
  if (from < 0 || from > a->len) return NULL;
  if (n < 0) return NULL;   /* slice!(start, -1) is nil, not an empty slice */
  if (n > a->len - from) n = a->len - from;
  sp_PolyArray *r = sp_PolyArray_new_cap(n);
  if (n > 0) {
    memcpy(r->data, a->data + from, (size_t)n * sizeof(sp_RbVal));
    r->len = n;
    sp_int tail = a->len - from - n;
    if (tail > 0) memmove(a->data + from, a->data + from + n, (size_t)tail * sizeof(sp_RbVal));
    a->len -= n;
  }
  return r;
}

sp_PolyArray *sp_PolyArray_replace_from(sp_PolyArray *dst, sp_RbVal src) {
  if (SP_UNLIKELY(!dst)) sp_nil_recv("replace");
  SP_GC_ROOT(dst);
  SP_GC_ROOT_RBVAL(src);
  if (dst->frozen) { sp_raise_frozen_array_at(dst, SP_BUILTIN_POLY_ARRAY); return dst; }
  if (src.tag == SP_TAG_OBJ && src.v.p == (void *)dst) return dst;
  sp_gc_wb((void *)dst);
  sp_int n = sp_poly_arr_len(src);
  dst->len = 0;
  if (dst->head > 0) SP_ARR_REBASE(dst);
  if (n > 0) {
    if (n > dst->cap) sp_PolyArray_grow_to(dst, n);
    sp_poly_copy_arr_elems(src, dst->data, n);
    dst->len = n;
  }
  return dst;
}

void sp_PolyArray_uniq_eql_bang(sp_PolyArray *a) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("uniq!");
  if (a->frozen) sp_raise_frozen_array_at(a, SP_BUILTIN_POLY_ARRAY);
  if (a->len <= 1) return;
  SP_GC_ROOT(a);
  sp_PolyArray *u = sp_PolyArray_uniq(a); SP_GC_ROOT(u);
  if (u->len == a->len) return;
  if (a->frozen) sp_raise_frozen_array_at(a, SP_BUILTIN_POLY_ARRAY);
  sp_gc_wb((void *)a);
  a->len = 0;
  if (a->head > 0) SP_ARR_REBASE(a);
  sp_int n = u->len;
  if (n > 0) {
    if (n > a->cap) sp_PolyArray_grow_to(a, n);
    memcpy(a->data, u->data, (size_t)n * sizeof(sp_RbVal));
    a->len = n;
  }
}

sp_PolyArray *sp_PolyArray_flatten(sp_PolyArray *a) {
  SP_GC_ROOT(a);
  sp_PolyArray *b = sp_PolyArray_new(); SP_GC_ROOT(b);
  if (SP_UNLIKELY(!a)) sp_nil_recv("flatten");
  /* the receiver is on the path as much as any nested array is: `a << a;
     a.flatten` has to raise, and only this frame can catch that */
  int mark = sp_poly_recur_push(SP_POLY_RECUR_FLATTEN, a, NULL);
  for (sp_int i = 0; i < a->len; i++) sp_PolyArray_flatten_into(b, a->data[i]);
  sp_poly_recur_pop(mark);
  return b;
}

sp_PolyArray *sp_bigint_range_array(sp_Bigint *lo, sp_Bigint *hi, int up) {
  SP_GC_ROOT(lo); SP_GC_ROOT(hi);   /* the bound is a nested call's result: nobody else's root */
  sp_PolyArray *a = sp_PolyArray_new(); SP_GC_ROOT(a);
  sp_Bigint *one = sp_bigint_new_int(1); SP_GC_ROOT(one);
  sp_Bigint *cur = lo; SP_GC_ROOT(cur);
  while (up ? sp_bigint_cmp(cur, hi) <= 0 : sp_bigint_cmp(cur, hi) >= 0) {
    sp_PolyArray_push(a, sp_box_bigint(cur));
    cur = up ? sp_bigint_add(cur, one) : sp_bigint_sub(cur, one);
  }
  return a;
}

sp_RbVal sp_poly_pattern_chk(sp_RbVal v, int nil_ok) {
  if (v.tag == SP_TAG_NIL ? !nil_ok : v.tag != SP_TAG_OBJ || (v.cls_id < 0 && !sp_rbval_is_string(v)))
    sp_scan_bad_pattern(v);
  /* a user object without #to_str is no pattern either */
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0) {
    SP_GC_ROOT_RBVAL(v);
    sp_String *r = v.v.p && sp_obj_to_str_fn ? sp_obj_to_str_handle((int)v.cls_id, v.v.p) : NULL;
    if (!r) sp_scan_bad_pattern(v);
    return sp_box_obj(r, SP_BUILTIN_STRBUF);
  }
  return v;
}

sp_RbVal sp_poly_match_call(sp_RbVal recv, sp_RbVal arg) {
  SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(arg);
  if (recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_MATCHDATA && recv.v.p) {
    const char *g = sp_MatchData_match_poly((sp_MatchData *)recv.v.p, arg);
    return g ? sp_box_str_new(g) : sp_box_nil();
  }
  sp_RbVal args[1] = { arg };
  SP_GC_ROOT_RBVAL(args[0]);
  sp_poly_match_check(recv, "match", 1, args);
  sp_MatchData *md = sp_poly_match_data(recv, args[0]);
  return sp_box_nullable_obj(md, SP_BUILTIN_MATCHDATA);
}

sp_bool sp_poly_match_p_at_arg(sp_RbVal subject, mrb_regexp_pattern *pattern, sp_RbVal position) {
  SP_GC_ROOT_RBVAL(subject);
  SP_GC_ROOT_RBVAL(position);
  sp_RbVal boxed_pattern = sp_box_nullable_obj(pattern, SP_BUILTIN_REGEX);
  if (subject.tag != SP_TAG_SYM && !sp_rbval_is_string(subject)) {
    sp_RbVal args[] = {boxed_pattern, position};
    sp_poly_match_check(subject, "match?", 2, args);
    return FALSE;
  }
  sp_int offset = sp_poly_arg_int_chk(position);
  return sp_poly_match_p_at(subject, boxed_pattern, offset);
}

sp_RbVal sp_PolyArray_max(sp_PolyArray *a) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("max"); if (a->len == 0) return sp_box_nil();
  SP_GC_ROOT(a);  /* sp_poly_cmp can allocate; keep a (and best, which is one of
                     its elements) reachable across the comparisons. */
  sp_RbVal best = a->data[0];
  for (sp_int i = 1; i < a->len; i++) {
    sp_bool ok = FALSE;
    sp_int r = sp_poly_order_cmp(a->data[i], best, &ok);
    if (!ok) sp_raise_cls("ArgumentError", sp_sprintf("comparison of %s with %s failed", sp_poly_class_name(best), sp_cmperr_desc(a->data[i])));
    if (r > 0) best = a->data[i];
  }
  return best;
}

sp_RbVal sp_PolyArray_min(sp_PolyArray *a) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("min"); if (a->len == 0) return sp_box_nil();
  SP_GC_ROOT(a);  /* sp_poly_cmp can allocate; keep a (and best, which is one of
                     its elements) reachable across the comparisons. */
  sp_RbVal best = a->data[0];
  for (sp_int i = 1; i < a->len; i++) {
    sp_bool ok = FALSE;
    sp_int r = sp_poly_order_cmp(a->data[i], best, &ok);
    if (!ok) sp_raise_cls("ArgumentError", sp_sprintf("comparison of %s with %s failed", sp_poly_class_name(best), sp_cmperr_desc(a->data[i])));
    if (r < 0) best = a->data[i];
  }
  return best;
}

sp_RbVal sp_PolyArray_minmax_lit(sp_PolyArray *a, int want_max) {
  if (!a || a->len == 0) return sp_box_nil();
  SP_GC_ROOT(a);
  sp_RbVal best = a->data[0];
  for (sp_int i = 1; i < a->len; i++) {
    sp_bool ok = FALSE;
    sp_int r = sp_poly_order_cmp(a->data[i], best, &ok);
    if (!ok) sp_raise_cls("ArgumentError", sp_sprintf("comparison of %s with %s failed", sp_poly_class_name(a->data[i]), sp_cmperr_desc(best)));
    if (want_max ? r > 0 : r < 0) best = a->data[i];
  }
  return best;
}

sp_PtrArray *sp_PtrArray_sort_obj(sp_PtrArray *a, int cls_id, int dyn) {
  SP_GC_ROOT(a);
  if (SP_UNLIKELY(!a)) sp_nil_recv("sort");
  sp_PolyArray *p = sp_ptr_array_box(a, cls_id, dyn);
  SP_GC_ROOT(p);   /* box's own root is popped on its return; sort + new_scan below allocate */
  sp_PolyArray_sort_bang(p);
  sp_PtrArray *r = sp_PtrArray_new_scan(a->scan_elem);
  SP_GC_ROOT(r);
  for (sp_int i = 0; i < p->len; i++) sp_PtrArray_push(r, p->data[i].v.p);
  return r;
}

void *sp_PtrArray_minmax_obj(sp_PtrArray *a, int cls_id, int dyn, int want_max) {
  if (SP_UNLIKELY(!a)) sp_nil_recv(want_max ? "max" : "min"); if (a->len == 0) return NULL;
  SP_GC_ROOT(a);
  void *best = a->data[0];
  SP_GC_ROOT(best);
  for (sp_int i = 1; i < a->len; i++) {
    sp_bool ok = FALSE;
    /* (the candidate held across its comparison, as CRuby's: a `<=>` that
       writes the Array leaves the element it compared the answer) */
    void *cand = a->data[i];
    SP_GC_ROOT(cand);
    /* (dyn: the class has subclasses, so each element boxes by the class it is) */
    sp_RbVal bi = dyn ? sp_box_nullable_obj_dyn(cand, cls_id) : sp_box_nullable_obj(cand, cls_id);
    sp_RbVal bb = dyn ? sp_box_nullable_obj_dyn(best, cls_id) : sp_box_nullable_obj(best, cls_id);
    /* (the best so far is the receiver, the candidate the argument, as
       CRuby's optimized max/min call `best <=> candidate`) */
    sp_int r = sp_poly_order_cmp(bb, bi, &ok);
    if (!ok) sp_raise_cls("ArgumentError", sp_sprintf("comparison of %s with %s failed", sp_poly_class_name(bb), sp_cmperr_desc(bi)));
    if (want_max ? (r < 0) : (r > 0)) best = cand;
  }
  return best;
}

void *sp_PtrArray_delete_obj(sp_PtrArray *a, sp_RbVal v, int cls_id, int dyn) {sp_gc_wb((void*)a);
  if (SP_UNLIKELY(!a)) sp_nil_recv("delete");
  SP_GC_ROOT(a); SP_GC_ROOT_RBVAL(v);
  if (a->frozen) {   /* as sp_poly_frozen_delete_scan: raise at the first write, a miss answers nil */
    int found = 0;
    for (sp_int i = 0; i < a->len; i++) {
      void *e = a->data[i];
      if (sp_poly_rb_equal(dyn ? sp_box_nullable_obj_dyn(e, cls_id) : sp_box_nullable_obj(e, cls_id), v)) found = 1;
      else if (found) break;
    }
    if (found) sp_raise_frozen_array_at(a, SP_BUILTIN_PTR_ARRAY);
    return NULL;
  }
  void *removed = NULL; SP_GC_ROOT(removed);
  sp_int w = 0;
  for (sp_int i = 0; i < a->len; i++) {
    void *e = a->data[i]; SP_GC_ROOT(e);
    if (sp_poly_rb_equal(dyn ? sp_box_nullable_obj_dyn(e, cls_id) : sp_box_nullable_obj(e, cls_id), v)) { removed = e; continue; }
    if (w != i) {
      if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_PTR_ARRAY); return NULL; }
      while (a->len < w) sp_PtrArray_push(a, NULL);
      if (w < a->len) a->data[w] = e; else sp_PtrArray_push(a, e);
    }
    w++;
  }
  if (a->len == w) return NULL;
  if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_PTR_ARRAY); return NULL; }
  if (w < a->len) a->len = w;
  return removed;
}

int _sp_poly_pair_cmp(const void *pa, const void *pb, sp_sort_ctx *x) {
  /* Once a pair is found incomparable the sort result is discarded and we
     raise, so skip the remaining comparisons (and any work they would do). */
  if (x->incomparable) return 0;
  sp_RbVal a = *(const sp_RbVal *)pa, b = *(const sp_RbVal *)pb;
  sp_int na = sp_poly_arr_len(a), nb = sp_poly_arr_len(b);
  sp_int n = na < nb ? na : nb;
  for (sp_int i = 0; i < n; i++) {
    sp_bool ok = FALSE;
    sp_int r = sp_poly_cmp(sp_poly_arr_get(a, i), sp_poly_arr_get(b, i), &ok);
    if (!ok) { x->incomparable = 1; return 0; }
    if (r != 0) return r < 0 ? -1 : 1;
  }
  return (na > nb) - (na < nb);
}

sp_PolyArray *sp_PolyArray_sort_by_first_ck(sp_PolyArray *a) {
  SP_GC_ROOT(a);
  sp_int n = a ? a->len : 0;
  if (n == 0) return sp_PolyArray_new();
  sp_PolyArray *keys = sp_PolyArray_new_cap(n); SP_GC_ROOT(keys);
  sp_PolyArray *vals = sp_PolyArray_new_cap(n); SP_GC_ROOT(vals);
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal e = a->data[i];
    if (e.tag == SP_TAG_OBJ && e.cls_id == SP_BUILTIN_POLY_ARRAY && e.v.p) {
      sp_PolyArray *pe = (sp_PolyArray *)e.v.p;
      keys->data[i] = pe->len > 0 ? pe->data[0] : sp_box_nil();
      vals->data[i] = pe->len > 1 ? pe->data[1] : sp_box_nil();
    } else {
      keys->data[i] = sp_poly_arr_get(e, 0);
      vals->data[i] = sp_poly_arr_get(e, 1);
    }
  }
  keys->len = n; sp_gc_wb((void *)keys);
  vals->len = n; sp_gc_wb((void *)vals);
  return sp_PolyArray_by_keys_ck(vals, keys);
}

sp_RbVal sp_PolyArray_flatten_bangq_depth(sp_PolyArray *a, sp_int d) {sp_gc_wb((void*)a); 
  if (SP_UNLIKELY(!a)) sp_nil_recv("flatten!");
  if (a->frozen) sp_raise_frozen_array_at(a, SP_BUILTIN_POLY_ARRAY);
  sp_flatten_level(d);
  SP_GC_ROOT(a);
  int ch = 0;
  for (sp_int i = 0; i < a->len && !ch; i++)
    if (a->data[i].tag == SP_TAG_OBJ && sp_poly_is_array_kind(a->data[i].cls_id)) ch = 1;
  if (!ch || d == 0) return sp_box_nil();
  sp_PolyArray *f = sp_PolyArray_flatten_depth(a, d); SP_GC_ROOT(f);
  if (a->frozen) sp_raise_frozen_array_at(a, SP_BUILTIN_POLY_ARRAY);
  if (a->head > 0) { a->len = 0; SP_ARR_REBASE(a); }
  if (f->len > a->cap) sp_PolyArray_grow_to(a, f->len);
  if (f->len > 0) memcpy(a->data, f->data, sizeof(sp_RbVal) * (size_t)f->len);
  a->len = f->len;
  sp_gc_wb((void *)a);
  return sp_box_poly_array(a);
}

sp_bool sp_PolyArray_eq(sp_PolyArray *a, sp_PolyArray *b) {
  if (!a || !b) return a == b;
  /* An array is == to itself in O(1), which also ends `x == x` for one that
     holds itself -- CRuby's rb_ary_equal starts the same way. */
  if (a == b) return TRUE;
  if (a->len != b->len) return FALSE;
  /* Reached directly from generated code as well as through sp_poly_eq, so it
     carries the pair guard itself: two distinct self-containing arrays walk
     into the same pair one level down, and a repeated pair is equal. */
  if (sp_poly_recur_seen(SP_POLY_RECUR_EQ, a, b)) return TRUE;
  /* An element's own == allocates, and either side may be held only by the
     call expression (a new Array the caller passed straight in). */
  SP_GC_ROOT(a); SP_GC_ROOT(b);
  int mark = sp_poly_recur_push(SP_POLY_RECUR_EQ, a, b);
  sp_bool r = TRUE;
  for (sp_int i = 0; r && i < a->len; i++) r = sp_poly_rb_equal(a->data[i], b->data[i]);
  sp_poly_recur_pop(mark);
  return r;
}

sp_PolyArray *sp_typed_to_poly(void *tp, int kind) {
  if (!tp) return sp_PolyArray_new();
  SP_GC_ROOT(tp);
  if (kind == SP_BUILTIN_STR_ARRAY) {
    sp_StrArray *a = (sp_StrArray *)tp;
    if (a->len == 0) return sp_PolyArray_new();
    sp_PolyArray *tb = sp_PolyArray_new_cap(a->len);
    for (sp_int i = 0; i < a->len; i++) tb->data[i] = SP_SEBOX(a->data[i]);
    tb->len = a->len;
    sp_gc_wb((void *)tb);
    return tb;
  }
  else if (kind == SP_BUILTIN_FLT_ARRAY) {
    sp_FloatArray *a = (sp_FloatArray *)tp;
    if (a->len == 0) return sp_PolyArray_new();
    sp_PolyArray *tb = sp_PolyArray_new_cap(a->len);
    if (SP_UNLIKELY(a->nilbits != NULL)) {
      for (sp_int i = 0; i < a->len; i++) tb->data[i] = sp_FloatArray_box_elem(a, i);
    } else {
      for (sp_int i = 0; i < a->len; i++) tb->data[i] = sp_box_float(a->data[i]);
    }
    tb->len = a->len;
    sp_gc_wb((void *)tb);
    return tb;
  }
  else {
    sp_IntArray *a = (sp_IntArray *)tp;
    if (a->len == 0) return sp_PolyArray_new();
    sp_PolyArray *tb = sp_PolyArray_new_cap(a->len);
    if (SP_UNLIKELY(a->nilbits != NULL)) {
      for (sp_int i = 0; i < a->len; i++) tb->data[i] = sp_IntArray_box_elem(a, i);
    } else {
      const sp_int *d = a->data + a->start;
      for (sp_int i = 0; i < a->len; i++) tb->data[i] = sp_box_int(d[i]);
    }
    tb->len = a->len;
    sp_gc_wb((void *)tb);
    return tb;
  }
}

sp_StrStrHash *sp_StrIntHash_to_s_values(sp_StrIntHash *h) {
  SP_GC_ROOT(h);
  sp_String *default_value = h && !h->default_nil ? sp_String_new_shared(sp_int_to_s(h->default_v)) : NULL;
  sp_StrStrHash *r = sp_StrStrHash_new_with_default_e(default_value);
  SP_GC_ROOT(r);
  if (h) for (sp_int i = 0; i < h->len; i++) {
    const char *k = h->order[i];
    { sp_oint v = sp_StrIntHash_vget(h, k); sp_StrStrHash_set_e(r, k, v.nil ? sp_String_new_shared(sp_str_empty) : sp_String_new_shared(sp_int_to_s(v.v))); }   /* nil.to_s is "" */
  }
  return r;
}

sp_RbVal sp_fmt_named_ref(sp_PolyArray *a, const char *nm, char nclose, char *own) {
  sp_RbVal h = (a && a->len > 0) ? a->data[a->len - 1] : sp_box_nil();
  SP_GC_ROOT_RBVAL(h);
  sp_sym name = sp_sym_intern(nm);
  sp_RbVal value;
  if (sp_fmt_hash_lookup(h, name, &value)) return value;
  { const char *m = sp_sprintf(nclose == '}' ? "key{%s} not found" : "key<%s> not found", nm);
    free(own);
    sp_exc_stage_recv(h);
    sp_exc_stage_key(sp_box_sym(name));
    sp_raise_cls("KeyError", m); }
}

sp_String *sp_io_read_buffer(sp_File *f, sp_int n, sp_RbVal buffer,
                                   int read, int rest, int sysread) {
  SP_GC_ROOT(f);
  SP_GC_ROOT_RBVAL(buffer);
  if (!sysread && n < 0)
    sp_raise_cls("ArgumentError", sp_sprintf("negative length %lld given", (long long)n));
  /* (sysread's negative length too is refused before the buffer is looked
     at, since CRuby 4.0.10: before, a buffer of another class or a frozen
     one raised first, and a good one reached the read with that length) */
  if (sysread && n < 0) sp_raise_cls("ArgumentError", "negative string size (or size too big)");
  sp_String *out = sp_poly_nil_p(buffer) ? NULL : sp_poly_arg_str_handle(buffer);
  SP_GC_ROOT(out);
  if (out && sp_String_is_immutable(out)) sp_raise_frozen_str(out->data);
  if (sysread && !n) return out ? out : sp_String_new_shared(sp_str_empty_binary());
  const char *bytes;
  if (read) {
    bytes = rest ? sp_File_read(f) : sp_File_read_n(f, n);
    if (out && rest) sp_String_set_bin_enc(out, bytes ? bytes : sp_str_empty);
    else if (out) sp_String_set_bin(out, bytes ? bytes : sp_str_empty);
  } else if (out) {
    bytes = sp_File_readpartial_into(f, n, out);
  } else {
    bytes = sp_File_readpartial_or_nil(f, n);
  }
  if (!bytes) {
    if (!read) sp_raise_cls("EOFError", "end of file reached");
    return NULL;
  }
  return out ? out : sp_String_new_shared(bytes);
}

sp_String *sp_io_pread_buffer(sp_File *f, sp_int length, sp_int offset,
                                     sp_RbVal buffer, sp_bool *eof) {
  SP_GC_ROOT(f);
  SP_GC_ROOT_RBVAL(buffer);
  *eof = FALSE;
  /* (a negative length is refused before the buffer is looked at, as
     sysread's is, since CRuby 4.0.10) */
  if (length < 0) sp_raise_cls("ArgumentError", "negative string size (or size too big)");
  if (sp_poly_nil_p(buffer))
    return sp_String_new_fresh(sp_File_pread_checked(f, length, offset));
  sp_String *result = sp_poly_arg_str_handle(buffer);
  SP_GC_ROOT(result);
  if (sp_String_is_immutable(result)) sp_raise_frozen_str(result->data);
  const char *bytes = sp_File_pread_or_nil(f, length, offset);
  *eof = bytes == NULL;
  if (length) sp_String_set_bin(result, bytes ? bytes : sp_str_empty);
  return result;
}

sp_String *sp_io_read_nonblock_buffer(sp_File *f, sp_int n, sp_RbVal buffer,
                                             const sp_RbVal *exception, sp_bool *eof) {
  SP_GC_ROOT(f);
  SP_GC_ROOT_RBVAL(buffer);
  if (n < 0) sp_raise_cls("ArgumentError", sp_sprintf("negative length %lld given", (long long)n));
  sp_String *out = sp_poly_nil_p(buffer) ? NULL : sp_poly_arg_str_handle(buffer);
  SP_GC_ROOT(out);
  if (out && sp_String_is_immutable(out)) sp_raise_frozen_str(out->data);
  if (exception && exception->tag != SP_TAG_BOOL)
    sp_raise_cls("ArgumentError", sp_sprintf("expected true or false as exception: %s", sp_poly_inspect(*exception)));
  const char *bytes = sp_sock_read_nb(f, n, 0, 0, eof);
  if (out && (bytes || *eof)) sp_String_set_bin(out, bytes ? bytes : sp_str_empty);
  if (!bytes) {
    if (!exception || sp_poly_truthy(*exception)) {
      if (*eof) sp_raise_cls("EOFError", "end of file reached");
      sp_raise_cls("IO::EAGAINWaitReadable", "Resource temporarily unavailable - read would block");
    }
    return NULL;
  }
  return out ? out : sp_String_new_shared(bytes);
}

sp_RbVal sp_poly_iter_walk(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_DIR && v.v.p)
    return sp_enum_walker_boxed(sp_dir_each_enumerator((sp_Dir *)v.v.p));
  if (sp_poly_io_lines_p(v)) return sp_enum_walker_boxed(sp_poly_io_as_lines(v));
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p) {
    sp_RbVal w = sp_enum_walker_boxed(v);
    if (w.tag != SP_TAG_NIL) return w;
  }
  if (sp_poly_range_walks(v)) return v;
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OBJ_RANGE && v.v.p) return sp_orange_walker((sp_ObjRange *)v.v.p);
  /* an endless String Range is walked by succ until a block breaks out,
     where its items were an Array it cannot become */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STR_RANGE && v.v.p && !sp_srange_value(v.v.p).last)
    return sp_srange_endless_walker(v);
  return sp_poly_iter_subject(v);
}

sp_PolyArray *sp_poly_product_n(sp_RbVal a, sp_PolyArray *ops) {
  SP_GC_ROOT_RBVAL(a);
  SP_GC_ROOT(ops);
  /* the receiver is operand 0, so the tuples are drawn in source order */
  sp_PolyArray *all = sp_PolyArray_new();
  SP_GC_ROOT(all);
  sp_PolyArray_push(all, a);
  /* (sp_poly_product converts each operand, or raises CRuby's TypeError) */
  for (sp_int i = 0; i < ops->len; i++)
    sp_PolyArray_push(all, ops->data[i]);
  return sp_poly_product(all->data, all->len);
}

sp_StrArray *sp_exc_backtrace_arg(sp_RbVal v) {
  static const char bad[] = "backtrace must be an Array of String or an Array of Thread::Backtrace::Location";
  if (v.tag == SP_TAG_NIL) return (sp_StrArray *)0;
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STR_ARRAY) return sp_exc_backtrace_strs((sp_StrArray *)v.v.p);
  if (sp_rbval_is_string(v)) {
    SP_GC_ROOT_RBVAL(v);
    sp_StrArray *a = sp_StrArray_new(); SP_GC_ROOT(a);
    sp_StrArray_push_e(a, sp_poly_elem_e(v));
    return a;
  }
  if (v.tag != SP_TAG_OBJ || !sp_poly_is_array_kind(v.cls_id)) sp_raise_cls("TypeError", bad);
  sp_int n = sp_poly_length(v);
  /* an Array of Thread::Backtrace::Location (packages/backtrace_locations):
     their Strings, and the exception's backtrace_locations answers them
     again (sp_exc_bt_arg_locations, read by sp_Exception_set_backtrace) */
  int locs = n > 0;
  for (sp_int i = 0; i < n && locs; i++) {
    sp_RbVal e = sp_poly_arr_get(v, i);
    locs = e.tag == SP_TAG_OBJ && e.v.p && !strcmp(sp_poly_class_name(e), "Thread::Backtrace::Location");
  }
  if (locs) {
    SP_GC_ROOT_RBVAL(v);
    sp_StrArray *a = sp_StrArray_new(); SP_GC_ROOT(a);
    for (sp_int i = 0; i < n; i++) sp_StrArray_push_e(a, sp_String_new_shared(sp_poly_to_s(sp_poly_arr_get(v, i))));
    sp_exc_bt_arg_locations = 1;
    return a;
  }
  for (sp_int i = 0; i < n; i++)
    { sp_RbVal e = sp_poly_arr_get(v, i); if (!(sp_rbval_is_string(e))) sp_raise_cls("TypeError", bad); }
  return sp_poly_as_str_array(v);
}

sp_RbVal sp_poly_dig_step_key(sp_RbVal a, sp_RbVal k) {
  if (a.tag == SP_TAG_NIL) return sp_box_nil();
  { sp_RbVal r; if (sp_poly_user_dig_step(a, 1, &k, &r)) return r; }
  if (a.tag == SP_TAG_OBJ && a.v.p &&
      (sp_poly_is_array_kind(a.cls_id) || sp_poly_is_hash_kind(a.cls_id) ||
       (a.cls_id >= 0 && sp_obj_to_h_fn &&
        !(sp_obj_is_data_fn && sp_obj_is_data_fn(a.cls_id)))))   /* Data has no #dig (#3919) */
    return sp_poly_dig_index(a, k);
  sp_raise_cls("TypeError",
               sp_sprintf("%s does not have #dig method", sp_poly_class_name(a)));
  return sp_box_nil();
}

sp_bool sp_poly_has_key(sp_RbVal recv, sp_RbVal key) {
  if (recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_THREAD) {
    SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(key);
    return sp_Thread_tls_key((sp_thread *)recv.v.p, sp_thread_local_key(key));
  }
  if (recv.tag != SP_TAG_OBJ) return FALSE;
  switch (recv.cls_id) {
    case SP_BUILTIN_POLY_POLY_HASH: return sp_PolyPolyHash_has_key((sp_PolyPolyHash *)recv.v.p, key);
    case SP_BUILTIN_STR_POLY_HASH:  return sp_rbval_is_string(key) && sp_StrPolyHash_has_key((sp_StrPolyHash *)recv.v.p, sp_rbval_string_bytes(key));
    case SP_BUILTIN_STR_STR_HASH:   return sp_rbval_is_string(key) && sp_StrStrHash_has_key((sp_StrStrHash *)recv.v.p, sp_rbval_string_bytes(key));
    case SP_BUILTIN_STR_INT_HASH:   return sp_rbval_is_string(key) && sp_StrIntHash_has_key((sp_StrIntHash *)recv.v.p, sp_rbval_string_bytes(key));
    case SP_BUILTIN_SYM_POLY_HASH:  return key.tag == SP_TAG_SYM && sp_SymPolyHash_has_key((sp_SymPolyHash *)recv.v.p, (sp_sym)key.v.i);
    case SP_BUILTIN_INT_STR_HASH:   return key.tag == SP_TAG_INT && sp_IntStrHash_has_key((sp_IntStrHash *)recv.v.p, key.v.i);
    case SP_BUILTIN_INT_INT_HASH:   return key.tag == SP_TAG_INT && sp_IntIntHash_has_key((sp_IntIntHash *)recv.v.p, key.v.i);
    default: return FALSE;
  }
}

/* A computed instance_variable_set records, beside a new name, how many of the class's declared ivars were set
   then (the name's cut), under the hidden key "@\x01name": the listings put the name after that many of them */
int sp_bivar_marker_p(sp_sym k) {
  const char *n = sp_sym_to_s(k);
  return n[0] == '@' && n[1] == 1;
}
static sp_sym sp_bivar_marker_sym(sp_sym k) {
  const char *s = sp_sym_to_s(k);
  size_t n = strlen(s);
  char sbuf[256];
  char *buf = n + 2 <= sizeof sbuf ? sbuf : malloc(n + 2);
  if (!buf) sp_oom_die();
  buf[0] = '@'; buf[1] = '\x01';
  memcpy(buf + 2, s, n);
  sp_sym r = sp_sym_intern_n(buf, n + 2);
  if (buf != sbuf) free(buf);
  return r;
}
sp_sym sp_bivar_marker_of(sp_sym k) { return sp_bivar_marker_sym(k); }
sp_int sp_bivar_cut(sp_SymPolyHash *t, sp_sym k) {
  sp_int i = sp_SymPolyHash_find_slot(t, sp_bivar_marker_sym(k));
  return i >= 0 && t->vals[i].tag == SP_TAG_INT ? t->vals[i].v.i : -1;
}

/* The table's names, values and cuts, in order, as one Array [name, value, cut, ...] (-1: no cut) */
sp_PolyArray *sp_bivar_tbl_pairs(sp_SymPolyHash *t) {
  SP_GC_ROOT(t);
  sp_PolyArray *a = sp_PolyArray_new(); SP_GC_ROOT(a);
  sp_ivtbl_tables_lock();
  for (sp_int i = 0; t && i < t->len; i++) {
    if (sp_bivar_marker_p(t->order[i])) continue;
    sp_PolyArray_push(a, sp_box_sym(t->order[i]));
    sp_PolyArray_push(a, sp_SymPolyHash_get(t, t->order[i]));
    sp_PolyArray_push(a, sp_box_int(sp_bivar_cut(t, t->order[i])));
  }
  sp_ivtbl_tables_unlock();
  return a;
}

/* The names whose cut is pos (every name with no cut or one past npos, when pos is -1) into s, ", "-separated,
   after sep ivars shown ahead of them */
static void sp_bivar_inspect_cut(sp_String *s, const void *obj, int sep, sp_int pos, sp_int npos) {
  sp_SymPolyHash *t = obj ? (sp_SymPolyHash *)sp_ivtbl_get(obj) : NULL;
  if (!t) return;
  SP_GC_ROOT(s); SP_GC_ROOT(t);
  sp_PolyArray *pr = sp_bivar_tbl_pairs(t); SP_GC_ROOT(pr);
  int shown = sep;
  for (sp_int i = 0; i + 2 < sp_PolyArray_length(pr); i += 3) {
    sp_int cut = sp_PolyArray_get(pr, i + 2).v.i;
    if (pos >= 0 ? cut != pos : (cut >= 0 && cut < npos)) continue;
    sp_String_append(s, shown ? ", " : " ");
    shown = 1;
    sp_String_append(s, sp_sym_to_s((sp_sym)sp_PolyArray_get(pr, i).v.i));
    sp_String_append(s, "=");
    sp_String_append(s, sp_poly_inspect(sp_PolyArray_get(pr, i + 1)));
  }
}
void sp_bivar_inspect_at(sp_String *s, const void *obj, sp_int pos, int sep) {
  sp_bivar_inspect_cut(s, obj, sep, pos, 0);
}
void sp_bivar_inspect_into(sp_String *s, const void *obj, int sep, sp_int npos) {
  sp_bivar_inspect_cut(s, obj, sep, -1, npos);
}

sp_RbVal sp_poly_arr_set(sp_RbVal v, sp_int idx, sp_RbVal val) {
  sp_poly_coll_chk(v, "[]=");
  /* a Symbol has `[]` but no `[]=`: the store was a silent no-op */
  if (v.tag == SP_TAG_SYM) sp_raise_poly_nomethod("[]=", v);
  if (v.tag != SP_TAG_OBJ) return val;
  switch (v.cls_id) {
    case SP_BUILTIN_INT_ARRAY:  sp_IntArray_oset((sp_IntArray*)v.v.p, idx,
                                                 sp_poly_elem_i(val)); break;
    case SP_BUILTIN_FLT_ARRAY:  sp_FloatArray_oset((sp_FloatArray*)v.v.p, idx,
                                                   sp_poly_elem_f(val)); break;
    case SP_BUILTIN_STR_ARRAY:  sp_StrArray_set_e((sp_StrArray*)v.v.p, idx,
                                                 sp_poly_elem_e(val)); break;
    case SP_BUILTIN_POLY_ARRAY: sp_PolyArray_set((sp_PolyArray*)v.v.p, idx, val); break;
    case SP_BUILTIN_PTR_ARRAY: { sp_PtrArray *_pa = (sp_PtrArray*)v.v.p; sp_PtrArray_set_grow(_pa, idx, sp_PtrArray_elem_unbox(_pa, val)); break; }
    /* an Integer key into a boxed hash: stored, or refused by its variant;
       a user object's own []=, or the NoMethodError of one with none */
    default:
      if (sp_poly_is_hash_kind(v.cls_id)) sp_poly_set_poly(v, sp_box_int(idx), val);
      else if (sp_poly_is_user_obj(v) && sp_user_aset_hook) { sp_bool h = FALSE; sp_user_aset_hook(v, sp_box_int(idx), val, &h); }
      else sp_poly_aset_none_chk(v);
      break;
  }
  return val;
}

void sp_poly_shuffle_bang_r(sp_RbVal a, sp_Random *g) {
  SP_GC_ROOT_RBVAL(a);
  if (a.tag == SP_TAG_OBJ && a.v.p && sp_gc_is_frozen(a.v.p)) sp_raise_frozen_array_at(a.v.p, a.cls_id);
  sp_int n = sp_poly_length(a);
  for (sp_int i = n - 1; i > 0; i--) {
    sp_int j = sp_Random_rand_int(g, i + 1);
    sp_RbVal x = sp_poly_arr_get(a, i); SP_GC_ROOT_RBVAL(x);
    sp_RbVal y = sp_poly_arr_get(a, j); SP_GC_ROOT_RBVAL(y);
    sp_poly_arr_set(a, i, y);
    sp_poly_arr_set(a, j, x);
  }
}

sp_RbVal sp_poly_arr_widen_and_set(sp_RbVal v, sp_int idx, sp_RbVal val) {
  void *_pe;
  if (v.tag == SP_TAG_OBJ &&
      ((v.cls_id == SP_BUILTIN_INT_ARRAY && val.tag != SP_TAG_INT) ||
       (v.cls_id == SP_BUILTIN_FLT_ARRAY && val.tag != SP_TAG_FLT) ||
       (v.cls_id == SP_BUILTIN_STR_ARRAY && !sp_rbval_is_string(val)) ||
       (v.cls_id == SP_BUILTIN_PTR_ARRAY && !sp_PtrArray_elem_ok((sp_PtrArray *)v.v.p, val, &_pe)))) {
    if (sp_typed_arr_frozen(v)) sp_raise_frozen_array_v(v);
    SP_GC_ROOT_RBVAL(val);
    sp_PolyArray *pa = sp_poly_to_poly_array(v);
    SP_GC_ROOT(pa);
    sp_PolyArray_set(pa, idx, val);
    return sp_box_poly_array(pa);
  }
  /* `h[i] = v` on a poly value that is actually a HASH (a param widened to poly
     from an empty `{}`): an integer key is a hash key, not an array index. Set
     it in place through the hash so the mutation lands on the caller's hash
     (sp_poly_arr_set treats a hash as no-op) (#2871). */
  if (v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id)) {
    sp_poly_set_poly(v, sp_box_int(idx), val);
    return v;
  }
  if (sp_rbval_is_string(v)) return sp_poly_splice(v, idx, 1, val);
  sp_poly_arr_set(v, idx, val);
  return v;
}

sp_RbVal sp_kw_member_val(sp_RbVal h, const char *name) {
  SP_GC_ROOT_RBVAL(h);
  sp_RbVal r = sp_box_nil();
  sp_int nk = sp_poly_length(h);
  for (sp_int j = 0; j < nk; j++) {
    sp_RbVal k, v;
    sp_poly_hash_pair(h, j, &k, &v);
    if (sp_kw_key_names(sp_kw_key_name_data(k), name)) r = v;
  }
  return r;
}

int sp_poly_dir_include(sp_RbVal v, sp_RbVal x) {
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(x);
  sp_Dir *d = (sp_Dir *)v.v.p;
  sp_Dir_rewind(d);
  const char *entry = NULL; SP_GC_ROOT_STR(entry);
  while ((entry = sp_Dir_read(d)) != NULL) {
    sp_RbVal item = sp_box_str_new(entry); SP_GC_ROOT_RBVAL(item);
    if (sp_poly_rb_equal(item, x)) return 1;
  }
  return 0;
}

int sp_poly_user_include(sp_RbVal recv, sp_RbVal x) {
  SP_GC_ROOT_RBVAL(x);
  SP_POLY_IO_AS_LINES(recv);
  if (recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_DIR) return sp_poly_dir_include(recv, x);
  /* an Enumerator stops at the first hit, so an endless one answers too */
  if (recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_ENUMERATOR && recv.v.p)
    return !sp_enum_find_index_val(recv, x).nil;
  { sp_RbVal g = sp_poly_user_gen(recv);
    if (g.tag == SP_TAG_OBJ) return !sp_enum_find_index_val(g, x).nil; }
  sp_PolyArray *ue = sp_poly_user_elems(recv);
  if (!ue) return -1;
  for (sp_int i = 0; i < ue->len; i++) if (sp_poly_rb_equal(ue->data[i], x)) return 1;
  return 0;
}

/* Range#last(n) on an Integer Range, as CRuby's rb_int_range_last answers
   it: the count is read against the members, and the last n of them are
   made from the end without listing the Range, which a Range to the word's
   end could not. An empty Range answers [] before the count is looked at;
   a beginless one has members without end below it. */
sp_IntArray *sp_range_last_n(sp_Range r, sp_int n) {
  if (r.noend) sp_raise_cls("RangeError", "cannot get the last element of endless range");
  if (r.nobeg && r.fe) sp_raise_cls("TypeError", "can't iterate from NilClass");
  sp_int e = r.last;
  if (r.excl) {
    if (e == INTPTR_MIN || (!r.nobeg && e <= r.first)) return sp_IntArray_new();
    e--;
  }
  else if (!r.nobeg && e < r.first) return sp_IntArray_new();
  if (n < 0) sp_raise_cls("ArgumentError", "negative array size");
  /* the members less one, as a word: exact for any two ends */
  if (!r.nobeg && (uintptr_t)n > (uintptr_t)e - (uintptr_t)r.first) n = (sp_int)((uintptr_t)e - (uintptr_t)r.first) + 1;
  if (n > SP_ARY_MAX_SIZE) sp_ary_size_too_big();
  sp_IntArray *out = sp_IntArray_new_cap(n);
  sp_int x = n ? (sp_int)((uintptr_t)e - (uintptr_t)(n - 1)) : 0;
  for (sp_int i = 0; i < n; i++) out->data[i] = (sp_int)((uintptr_t)x + (uintptr_t)i);
  out->len = n;
  return out;
}

sp_RbVal sp_poly_arr_last_n(sp_RbVal v, sp_int n) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RANGE && v.v.p)
    return sp_box_poly_array(sp_IntArray_to_poly(sp_range_last_n(*(sp_Range *)v.v.p, n)));
  sp_poly_ary_chk(v, "last", 1);
  if (n < 0) sp_raise_cls("ArgumentError", "negative array size");
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RANGE && v.v.p &&
      ((sp_Range *)v.v.p)->noend)
    sp_raise_cls("RangeError", "cannot get the last element of endless range");
  v = sp_poly_span_subject(v);
  sp_int alen = sp_poly_length(v);
  if (n > alen) n = alen;
  return sp_poly_arr_span(v, alen - n, n);
}

/* last(n) with a count typed Bignum: an endless Integer Range has no last
   element, an empty one answers [] and a Float Range cannot iterate before
   the count is converted, as CRuby's rb_int_range_last and rb_Array do; any
   other receiver converts it first */
sp_RbVal sp_poly_arr_last_n_big(sp_RbVal v, sp_Bigint *n) {
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT(n);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RANGE && v.v.p) {
    sp_Range r = *(sp_Range *)v.v.p;
    if (r.noend) sp_raise_cls("RangeError", "cannot get the last element of endless range");
    if (!r.nobeg && !r.fe && (r.excl ? r.last <= r.first : r.last < r.first))
      return sp_box_poly_array(sp_PolyArray_new());
  }
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FLOAT_RANGE && v.v.p) sp_poly_iter_check(v, "last");
  return sp_poly_arr_last_n(v, sp_bigint_arg_int_chk(n));
}

sp_int sp_poly_count(sp_RbVal v) {
  if (sp_poly_io_lines_p(v)) return sp_io_lines_count((sp_File *)v.v.p, 0, sp_box_nil());
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_DIR) return sp_poly_dir_count(v);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FLOAT_RANGE && v.v.p) return sp_frange_poly_count((*(sp_FloatRange *)v.v.p));
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OBJ_RANGE && v.v.p) return SP_ORANGE_WALK((sp_ObjRange *)v.v.p)->len;
  sp_poly_enum_name_chk(v, "count");
  /* String#count needs the character set to count */
  if (sp_rbval_is_string(v))
    sp_raise_cls("ArgumentError", "wrong number of arguments (given 0, expected 1+)");
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RANGE && v.v.p)
    return sp_poly_range_count_ck(*(sp_Range *)v.v.p, "count");
  /* a Symbol has a length but no count, and a user object counts its
     elements or is count's NoMethodError (it answered its length, or 0) */
  if (v.tag == SP_TAG_SYM) { sp_raise_poly_nomethod("count", v); return 0; }
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0) return sp_poly_to_a_arr_as(v, "count", 0)->len;
  return sp_poly_length(sp_poly_span_subject(v));
}

sp_RbVal sp_poly_first_n(sp_RbVal v, sp_int n) {
  /* a String Range (a Range of Symbols too) has no element read: its members */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STR_RANGE && v.v.p) v = sp_poly_iter_subject(v);
  SP_GC_ROOT_RBVAL(v);
  sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
  if (n < 0) sp_raise_cls("ArgumentError", "negative array size");
  /* a Range of objects walks its members by succ, n of them */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OBJ_RANGE && v.v.p) return sp_box_poly_array(sp_orange_first_n((sp_ObjRange *)v.v.p, n));
  /* an Enumerator (a program Enumerable's #each, sp_poly_enum_chk) runs only n far */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p) return sp_box_poly_array(sp_enum_take_boxed(v, n));
  sp_int len = sp_poly_arr_len_ex(v);
  if (n > len) n = len;
  for (sp_int i = 0; i < n; i++) sp_PolyArray_push(out, sp_poly_each_elem(v, i));
  return sp_box_poly_array(out);
}

void sp_poly_with_kw_merge(sp_PolyPolyHash *h, sp_RbVal s) {
  s = sp_kw_splat_conv(s, 0);
  if (s.tag == SP_TAG_NIL) return;
  SP_GC_ROOT_RBVAL(s);
  sp_int n = sp_poly_length(s);
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal k, v;
    sp_poly_hash_pair_i(s, i, &k, &v);
    sp_PolyPolyHash_set(h, k, v);
  }
}

int sp_poly_queue_push_n(sp_RbVal v, int argc, const sp_RbVal *args) {
  if (!(v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_QUEUE && v.v.p)) return 0;
  sp_queue *q = (sp_queue *)v.v.p;
  int sized = sp_Queue_max(q) > 0;
  if (argc == 1) sp_Queue_push(q, args[0]);
  else if (argc == 2 && sized) {
    if (sp_poly_truthy(args[1])) sp_Queue_push_nb(q, args[0]); else sp_Queue_push(q, args[0]);
  }
  else sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected %s)",
                                                argc, sized ? "1..2" : "1"));
  return 1;
}

sp_File *sp_File_set_timeout(sp_File *f, sp_RbVal value) {
  SP_GC_ROOT(f); SP_GC_ROOT_RBVAL(value);
  double seconds = 0.0;
  if (sp_poly_truthy(value)) {
    seconds = sp_poly_time_interval(value);
    if (seconds < 0.0) sp_raise_cls("ArgumentError", "time interval must not be negative");
    if (isnan(seconds)) sp_raise_cls("RangeError", "NaN out of Time range");
    if (isinf(seconds)) sp_raise_cls("RangeError", "Inf out of Time range");
  }
  return sp_io_set_timeout(f, value, seconds);
}

sp_RbVal sp_io_wait_timeout_value(sp_File *f, sp_RbVal value, sp_int kind, sp_bool explicit_wait) {
  SP_GC_ROOT(f); SP_GC_ROOT_RBVAL(value);
  double seconds = explicit_wait ? sp_io_wait_interval(value) : -1.0;
  SP_IO_OPEN(f);
  int buffered;
  (void)sp_io_readiness_fd(f, &buffered);
  if (kind != 1 && buffered) return sp_box_bool(1);
  if (!explicit_wait)
    seconds = value.tag == SP_TAG_NIL ? sp_io_timeout_seconds(f) : sp_io_wait_interval(value);
  return sp_box_nullable_obj(sp_io_wait_events(f, seconds, kind), SP_BUILTIN_IO);
}

sp_RbVal sp_poly_fiber_join(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_THREAD) {
    sp_Thread_join((sp_thread *)v.v.p);
    return v;
  }
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FIBER) {
    sp_Fiber *f = (sp_Fiber *)v.v.p;
    if (f->state != 3) sp_Fiber_resume(f, sp_box_nil());
  }
  return v;
}

void sp_poly_hash_pair_i(sp_RbVal h, sp_int i, sp_RbVal *k, sp_RbVal *v) {
  SP_GC_ROOT_RBVAL(h);
  switch (h.cls_id) {
    case SP_BUILTIN_STR_INT_HASH: { sp_StrIntHash *x=(sp_StrIntHash*)h.v.p; *k=sp_box_str_new(x->order[i]); *v=sp_box_oint(sp_StrIntHash_vget(x,x->order[i])); return; }
    case SP_BUILTIN_STR_STR_HASH: { sp_StrStrHash *x=(sp_StrStrHash*)h.v.p; *k=sp_box_str_new(x->order[i]); *v=SP_SEBOX(sp_StrStrHash_get_e(x,x->order[i])); return; }
    case SP_BUILTIN_INT_STR_HASH: { sp_IntStrHash *x=(sp_IntStrHash*)h.v.p; *k=sp_box_int(x->order[i]); *v=SP_SEBOX(sp_IntStrHash_get_e(x,x->order[i])); return; }
    case SP_BUILTIN_INT_INT_HASH: { sp_IntIntHash *x=(sp_IntIntHash*)h.v.p; *k=sp_box_int(x->order[i]); *v=sp_box_oint(sp_IntIntHash_vget(x,x->order[i])); return; }
    case SP_BUILTIN_STR_POLY_HASH: { sp_StrPolyHash *x=(sp_StrPolyHash*)h.v.p; *k=sp_box_str_new(x->order[i]); *v=sp_StrPolyHash_get(x,x->order[i]); return; }
    case SP_BUILTIN_SYM_POLY_HASH: { sp_SymPolyHash *x=(sp_SymPolyHash*)h.v.p; *k=sp_box_sym(x->order[i]); *v=sp_SymPolyHash_get(x,x->order[i]); return; }
    case SP_BUILTIN_POLY_POLY_HASH: { sp_PolyPolyHash *x=(sp_PolyPolyHash*)h.v.p; sp_int oi=x->order[i]; *k=x->keys[oi]; *v=x->vals[oi]; return; }
    default: *k = sp_box_nil(); *v = sp_box_nil(); return;
  }
}

sp_RbVal sp_poly_hash_probe(sp_RbVal h, sp_RbVal k, sp_bool *found) {
  *found = FALSE;
  if (h.tag != SP_TAG_OBJ || !h.v.p) return sp_box_nil();
  switch (h.cls_id) {
    case SP_BUILTIN_STR_INT_HASH: {
      sp_StrIntHash *x = (sp_StrIntHash *)h.v.p;
      if (!sp_rbval_is_string(k)) return sp_box_nil();
      sp_int idx = sp_StrIntHash_find_slot(x, sp_rbval_string_bytes(k));
      if (idx < 0) return sp_box_nil();
      *found = TRUE;
      return (SP_UNLIKELY(x->vnil != NULL) && sp_nilbit_get(x->vnil, idx))
                 ? sp_box_nil() : sp_box_int(x->vals[idx]);
    }
    case SP_BUILTIN_STR_STR_HASH: {
      sp_StrStrHash *x = (sp_StrStrHash *)h.v.p;
      if (!sp_rbval_is_string(k)) return sp_box_nil();
      sp_int idx = sp_StrStrHash_find_slot(x, sp_rbval_string_bytes(k));
      if (idx < 0) return sp_box_nil();
      *found = TRUE;
      return SP_SEBOX(x->vals[idx]);
    }
    case SP_BUILTIN_INT_STR_HASH: {
      sp_IntStrHash *x = (sp_IntStrHash *)h.v.p;
      if (k.tag != SP_TAG_INT) return sp_box_nil();
      sp_int idx = sp_IntStrHash_find_slot(x, k.v.i);
      if (idx < 0) return sp_box_nil();
      *found = TRUE;
      return SP_SEBOX(x->vals[idx]);
    }
    case SP_BUILTIN_INT_INT_HASH: {
      sp_IntIntHash *x = (sp_IntIntHash *)h.v.p;
      if (k.tag != SP_TAG_INT) return sp_box_nil();
      sp_int idx = sp_IntIntHash_find_slot(x, k.v.i);
      if (idx < 0) return sp_box_nil();
      *found = TRUE;
      return (SP_UNLIKELY(x->vnil != NULL) && sp_nilbit_get(x->vnil, idx))
                 ? sp_box_nil() : sp_box_int(x->vals[idx]);
    }
    case SP_BUILTIN_STR_POLY_HASH: { sp_StrPolyHash *x=(sp_StrPolyHash*)h.v.p; if (!sp_rbval_is_string(k)||!sp_rbval_string_bytes(k)) return sp_box_nil(); sp_int idx=sp_StrPolyHash_find_slot(x,sp_rbval_string_bytes(k)); if (idx<0) return sp_box_nil(); *found=TRUE; return x->vals[idx]; }
    case SP_BUILTIN_SYM_POLY_HASH: { sp_SymPolyHash *x=(sp_SymPolyHash*)h.v.p; if (k.tag!=SP_TAG_SYM) return sp_box_nil(); sp_int idx=sp_SymPolyHash_find_slot(x,(sp_sym)k.v.i); if (idx<0) return sp_box_nil(); *found=TRUE; return x->vals[idx]; }
    case SP_BUILTIN_POLY_POLY_HASH: { sp_PolyPolyHash *x=(sp_PolyPolyHash*)h.v.p; sp_int idx=sp_PolyPolyHash_find_slot(x,k); if (idx<0) return sp_box_nil(); *found=TRUE; return x->vals[idx]; }
    default: return sp_box_nil();
  }
}

static sp_bool sp_str_poly_hash_eq_impl(sp_StrPolyHash *a, sp_StrPolyHash *b, sp_bool eql);
static sp_bool sp_sym_poly_hash_eq_impl(sp_SymPolyHash *a, sp_SymPolyHash *b, sp_bool eql);

sp_bool sp_poly_hash_eq_cross(sp_RbVal a, sp_RbVal b, sp_bool eql) {
  if (!a.v.p || !b.v.p) return a.v.p == b.v.p;
  if (a.cls_id == b.cls_id && a.v.p == b.v.p) return TRUE;
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  sp_int alen = sp_poly_length(a);
  if (alen != sp_poly_length(b)) return FALSE;
  if (alen == 0) return TRUE;
  sp_bool a_ident = (a.cls_id == SP_BUILTIN_POLY_POLY_HASH) ? ((sp_PolyPolyHash *)a.v.p)->ident
                  : (a.cls_id == SP_BUILTIN_SYM_POLY_HASH)  ? ((sp_SymPolyHash *)a.v.p)->ident : FALSE;
  sp_bool b_ident = (b.cls_id == SP_BUILTIN_POLY_POLY_HASH) ? ((sp_PolyPolyHash *)b.v.p)->ident
                  : (b.cls_id == SP_BUILTIN_SYM_POLY_HASH)  ? ((sp_SymPolyHash *)b.v.p)->ident : FALSE;
  if (a_ident != b_ident) return FALSE;
  if (a.cls_id == SP_BUILTIN_STR_POLY_HASH && b.cls_id == SP_BUILTIN_STR_POLY_HASH)
    return sp_str_poly_hash_eq_impl((sp_StrPolyHash *)a.v.p, (sp_StrPolyHash *)b.v.p, eql);
  if (a.cls_id == SP_BUILTIN_SYM_POLY_HASH && b.cls_id == SP_BUILTIN_SYM_POLY_HASH)
    return sp_sym_poly_hash_eq_impl((sp_SymPolyHash *)a.v.p, (sp_SymPolyHash *)b.v.p, eql);
  if (a.cls_id == SP_BUILTIN_POLY_POLY_HASH && b.cls_id == SP_BUILTIN_POLY_POLY_HASH) {
    sp_PolyPolyHash *pa = (sp_PolyPolyHash *)a.v.p;
    sp_PolyPolyHash *pb = (sp_PolyPolyHash *)b.v.p;
    for (sp_int i = 0; i < pa->len; i++) {
      sp_int oi = pa->order[i];
      sp_RbVal k = pa->keys[oi];
      sp_RbVal va = pa->vals[oi];
      if (pb->ident || sp_poly_val_no_cb(k)) {
        sp_int bi = sp_pph_find_slot_prehashed(pb, k, pa->hs[oi]);
        if (bi < 0) return FALSE;
        sp_RbVal vb = pb->vals[bi];
        if (va.tag == SP_TAG_INT && vb.tag == SP_TAG_INT) {
          if (va.v.i != vb.v.i) return FALSE;
          continue;
        }
        if (va.tag == SP_TAG_OBJ && vb.tag == SP_TAG_OBJ && va.cls_id == vb.cls_id && va.v.p && va.v.p == vb.v.p)
          continue;
        if (sp_poly_val_no_cb(va) && sp_poly_val_no_cb(vb)) {
          if (!sp_poly_prim_eq(va, vb, eql)) return FALSE;
          continue;
        }
      }
      /* Callback-capable key or value at i: snapshot remaining keys [i..len-1]
         so a mutating #hash/#eql?/#== callback cannot corrupt iteration. */
      sp_int rem = pa->len - i;
      sp_PolyArray *ks = sp_PolyArray_new_cap(rem);
      SP_GC_ROOT(ks);
      while (SP_UNLIKELY(ks->cap < rem)) sp_PolyArray_grow_to(ks, rem);
      for (sp_int j = i; j < pa->len; j++)
        ks->data[j - i] = pa->keys[pa->order[j]];
      ks->len = rem;
      sp_RbVal rk = sp_box_nil(), rva = sp_box_nil();
      SP_GC_ROOT_RBVAL(rk); SP_GC_ROOT_RBVAL(rva);
      for (sp_int j = 0; j < ks->len; j++) {
        rk = ks->data[j];
        if (!sp_poly_hash_find_live_by_raw_key(a, i + j, rk, &rva)) continue;
        sp_bool found = FALSE;
        sp_RbVal rvb = sp_poly_hash_probe(b, rk, &found);
        if (!found) return FALSE;
        if (!(eql ? sp_poly_rb_eql(rva, rvb) : sp_poly_rb_equal(rva, rvb))) return FALSE;
      }
      return TRUE;
    }
    return TRUE;
  }
  /* Cross-variant comparison: walk a directly without snapshotting while
     keys and values cannot invoke Ruby callbacks; snapshot remaining keys
     only if a callback-capable key or value is encountered. */
  sp_RbVal k = sp_box_nil(), va = sp_box_nil();
  SP_GC_ROOT_RBVAL(k); SP_GC_ROOT_RBVAL(va);
  for (sp_int i = 0; i < alen; i++) {
    sp_poly_hash_pair_i(a, i, &k, &va);
    if (b.cls_id != SP_BUILTIN_POLY_POLY_HASH || b_ident || sp_poly_val_no_cb(k)) {
      sp_bool found = FALSE;
      sp_RbVal vb = sp_poly_hash_probe(b, k, &found);
      if (!found) return FALSE;
      if (sp_poly_val_no_cb(va) && sp_poly_val_no_cb(vb)) {
        if (!sp_poly_prim_eq(va, vb, eql)) return FALSE;
        continue;
      }
    }
    sp_PolyArray *ks = sp_poly_hash_snapshot_keys(a);
    SP_GC_ROOT(ks);
    for (sp_int j = i; j < ks->len; j++) {
      k = ks->data[j];
      if (!sp_poly_hash_find_live_by_raw_key(a, j, k, &va)) continue;
      sp_bool found = FALSE;
      sp_RbVal vb = sp_poly_hash_probe(b, k, &found);
      if (!found) return FALSE;
      if (!(eql ? sp_poly_rb_eql(va, vb) : sp_poly_rb_equal(va, vb))) return FALSE;
    }
    return TRUE;
  }
  return TRUE;
}

void sp_poly_hash_pair(sp_RbVal v, sp_int i, sp_RbVal *k, sp_RbVal *out) {
  SP_GC_ROOT_RBVAL(v);
  *k = sp_box_nil(); *out = sp_box_nil();
  if (v.tag != SP_TAG_OBJ) return;
  switch (v.cls_id) {
    case SP_BUILTIN_STR_INT_HASH: { sp_StrIntHash *h=(sp_StrIntHash*)v.v.p; const char *key=h->order[i]; *k=sp_box_str_new(key); *out=sp_box_oint(sp_StrIntHash_vget(h,key)); break; }
    case SP_BUILTIN_STR_STR_HASH: { sp_StrStrHash *h=(sp_StrStrHash*)v.v.p; const char *key=h->order[i]; *k=sp_box_str_new(key); *out=SP_SEBOX(sp_StrStrHash_get_e(h,key)); break; }
    case SP_BUILTIN_INT_STR_HASH: { sp_IntStrHash *h=(sp_IntStrHash*)v.v.p; sp_int key=h->order[i]; *k=sp_box_int(key); *out=SP_SEBOX(sp_IntStrHash_get_e(h,key)); break; }
    case SP_BUILTIN_INT_INT_HASH: { sp_IntIntHash *h=(sp_IntIntHash*)v.v.p; sp_int key=h->order[i]; *k=sp_box_int(key); *out=sp_box_oint(sp_IntIntHash_vget(h,key)); break; }
    case SP_BUILTIN_STR_POLY_HASH: { sp_StrPolyHash *h=(sp_StrPolyHash*)v.v.p; const char *key=h->order[i]; *k=sp_box_str_new(key); *out=sp_StrPolyHash_get(h,key); break; }
    case SP_BUILTIN_SYM_POLY_HASH: { sp_SymPolyHash *h=(sp_SymPolyHash*)v.v.p; sp_sym key=h->order[i]; *k=sp_box_sym(key); *out=sp_SymPolyHash_get(h,key); break; }
    case SP_BUILTIN_POLY_POLY_HASH: { sp_PolyPolyHash *h=(sp_PolyPolyHash*)v.v.p; sp_int oi=h->order[i]; *k=h->keys[oi]; *out=h->vals[oi]; break; }
    default: break;
  }
}

/* Hash#to_proc of a boxed Hash: a lambda of one key answering h[key], the
   Hash held in a cell the proc closes over */
static sp_int sp_poly_hash_proc_fn(void *cap, sp_int argc, sp_int *args) {
  (void)args;
  if (argc != 1)
    sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %lld, expected 1)", (long long)argc));
  _sp_proc_poly_ret = sp_poly_index_poly(*(sp_RbVal *)cap, _sp_proc_poly_args[0]);
  return 0;
}
sp_Proc *sp_poly_hash_to_proc(sp_RbVal h) {
  SP_GC_ROOT_RBVAL(h);
  sp_RbVal *cell = (sp_RbVal *)sp_gc_alloc(sizeof(sp_RbVal), NULL, sp_cell_scan_rbval);
  *cell = h;
  SP_GC_ROOT(cell);
  return sp_proc_new_meta((void *)sp_poly_hash_proc_fn, cell, sp_hashproc_cap_scan, 1, TRUE, 1, NULL, NULL);
}

sp_Proc *sp_poly_to_proc(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_PROC) return (sp_Proc *)v.v.p;
  /* a curried Proc converts to the deferring wrapper, so &partial drives a
     block wherever a proc would (#3864) */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_CURRY)
    return sp_curry_to_proc((sp_Curry *)v.v.p);
  /* a Method converts through Method#to_proc, as CRuby's `&m` does */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_METHOD)
    return sp_method_to_proc((sp_BoundMethod *)v.v.p);
  sp_raise_cls("TypeError", "callable object is expected");
  return NULL;
}

/* Hash#default_proc= with a value of any class: nil clears (NULL), a Proc or
   Method installs, anything else is CRuby's TypeError */
sp_Proc *sp_poly_default_proc_arg(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return NULL;
  if (v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_PROC || v.cls_id == SP_BUILTIN_CURRY ||
                              v.cls_id == SP_BUILTIN_METHOD))
    return sp_poly_to_proc(v);
  sp_raise_cls("TypeError", sp_sprintf("wrong default_proc type %s (expected Proc)", sp_poly_class_name(v)));
  return NULL;
}

sp_PolyArray *sp_proc_source_location(sp_Proc *p) {
  /* (a block parameter no block was passed to is nil, which has no such method) */
  if (!p) { sp_raise_nomethod(sp_nomethod_msg("source_location", sp_box_nil())); return NULL; }
  if (p->cap_scan == sp_method_proc_scan && p->cap) return sp_bm_source_location((sp_BoundMethod *)p->cap);
  if (!p->src_file) return NULL;
  SP_GC_ROOT(p);
  sp_PolyArray *a = sp_PolyArray_new(); SP_GC_ROOT(a);
  sp_PolyArray_push(a, sp_box_str_new(p->src_file));
  sp_PolyArray_push(a, sp_box_int(p->src_line));
  return a;
}

sp_RbVal sp_poly_source_location(sp_RbVal v) {
  sp_PolyArray *a = NULL;
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_PROC) a = sp_proc_source_location((sp_Proc *)v.v.p);
  else if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_METHOD) a = sp_bm_source_location((sp_BoundMethod *)v.v.p);
  else if (!(v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_CURRY)) sp_raise_nomethod(sp_nomethod_msg("source_location", v));
  return a ? sp_box_poly_array(a) : sp_box_nil();
}

/* Proc#binding.receiver: the self the proc's block was made in, which its
   literal stamped (sp_proc_self). A Method's proc (its capture the Method,
   scanned by sp_method_proc_scan) answers the Method's receiver, as CRuby's
   does, where the Method keeps one; one that keeps none (a class method's,
   whose class value it does not keep; a self-less object one, nil's or a
   top level def's main, which nothing here tells apart) raises rather than
   answer nil. Any other proc no block of the program made (Symbol#to_proc,
   Hash#to_proc) has no Ruby-level binding, and CRuby raises ArgumentError. */
sp_RbVal sp_proc_binding_receiver(sp_Proc *p) {
  if (!p) sp_raise_nomethod(sp_nomethod_msg("binding", sp_box_nil()));
  if (p->self_set) return p->self_rb;
  if (p->cap_scan == sp_method_proc_scan && p->cap) {
    const sp_BoundMethod *m = (const sp_BoundMethod *)p->cap;
    if (m->held || (m->self_kind == SP_BM_SELF_OBJ && m->self) ||
        m->self_kind == SP_BM_SELF_STR || m->self_kind == SP_BM_SELF_BOOL || m->self_kind == SP_BM_SELF_SYM ||
        m->self_kind == SP_BM_SELF_MAIN || m->self_kind == SP_BM_SELF_INT || m->self_kind == SP_BM_SELF_CLASS ||
        (m->self_kind == SP_BM_SELF_RBVAL && m->self))
      return sp_bm_receiver(m);
    sp_raise_cls("NotImplementedError", "spinel: Proc#binding.receiver of a proc made from a Method that keeps no receiver (a class method's, a top level def's, nil's) is not supported");
  }
  sp_raise_cls("ArgumentError", "Can't create Binding from C level Proc");
  return sp_box_nil();
}
/* ...of a boxed receiver, which answers by its class: a curry has no
   binding of its own, and anything else no #binding at all */
sp_RbVal sp_poly_binding_receiver(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_PROC) return sp_proc_binding_receiver((sp_Proc *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_CURRY) sp_raise_cls("ArgumentError", "Can't create Binding from C level Proc");
  return sp_raise_nomethod(sp_nomethod_msg("binding", v));
}

sp_PolyArray *sp_bm_parameters(sp_BoundMethod *m) {
  SP_GC_ROOT(m);   /* `1.5.method(:round).parameters` hands over a Method nothing else holds */
  sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
  const char *p = m ? m->params : NULL;
  while (p && *p) {
    const char *e = p;
    while (*e && *e != ' ') e++;
    const char *colon = memchr(p, ':', (size_t)(e - p));
    sp_PolyArray *pair = sp_PolyArray_new(); SP_GC_ROOT(pair);
    sp_PolyArray_push(pair, sp_box_sym(sp_sym_intern_n(p, (size_t)((colon ? colon : e) - p))));
    if (colon) sp_PolyArray_push(pair, sp_box_sym(sp_sym_intern_n(colon + 1, (size_t)(e - colon - 1))));
    sp_PolyArray_push(out, sp_box_poly_array(pair));
    p = *e ? e + 1 : e;
  }
  return out;
}

SP_UNUSED sp_RbVal sp_kwargs_one_key(sp_RbVal h, const char *name) {
  sp_RbVal found = sp_box_nil();
  char list[256]; int used = 0, cnt = 0; list[0] = 0;
  sp_int n = sp_poly_length(h);
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal k = sp_box_nil(), v = sp_box_nil();
    sp_poly_hash_pair_i(h, i, &k, &v);
    const char *kn = k.tag == SP_TAG_SYM ? sp_sym_to_s((sp_sym)k.v.i) : NULL;
    /* (the whole name: a Symbol's text can have a NUL byte) */
    if (kn && sp_str_byte_len(kn) == strlen(name) && strcmp(kn, name) == 0) found = v;
    else sp_kwargs_list_add(list, &used, &cnt, sp_poly_inspect(k));
  }
  if (cnt) sp_raise_kw_error("unknown", cnt, list);
  return found;
}

sp_Exception *sp_syserr_build(const char *cls, sp_int argc, const sp_RbVal *av) {
  if (sp_syserr_kind(cls, NULL) == SP_SYSERR_BASE) return sp_syserr_new_v(argc, av);
  const char *t = sp_syserr_msg_a(cls, argc, av);
  SP_GC_ROOT(t);
  sp_Exception *e = sp_exc_new(cls, t);
  if (sp_user_exc_parent_fn && sp_user_exc_parent_fn(cls)) {
    e->parent_cls_name = sp_user_exc_parent_fn(cls);
    sp_exc_syserr_init(e);
  }
  return e;
}

void sp_poly_puts_line_to(sp_RbVal recv, sp_RbVal line, const char *txt, size_t n) {
  int need_nl = n == 0 || txt[n - 1] != '\n';
  if (line.tag == SP_TAG_NIL && n > 0) line = sp_box_str_new(sp_str_dup(txt));
  SP_GC_ROOT_RBVAL(line);
  sp_RbVal nl = sp_box_str_new(sp_str_dup(SPL("\n")));
  SP_GC_ROOT_RBVAL(nl);
  sp_RbVal av[2]; int ac = 0;
  if (n > 0) av[ac++] = line;
  if (need_nl) av[ac++] = nl;
  sp_poly_write_through(recv, "puts", ac, av);
}

sp_StrArray *sp_dir_glob_keywords(sp_RbVal pattern, sp_RbVal base, sp_RbVal flags,
                                         int flags_given, sp_RbVal sort, int sort_given) {
  SP_GC_ROOT_RBVAL(pattern);
  int many = pattern.tag == SP_TAG_OBJ && sp_poly_is_array_kind(pattern.cls_id);
  const char *p = many ? NULL : sp_poly_arg_path(pattern); SP_GC_ROOT_STR(p);
  const char *bp = base.tag == SP_TAG_NIL ? NULL : sp_poly_arg_path(base); SP_GC_ROOT_STR(bp);
  sp_int f = flags_given ? sp_poly_arg_int_chk(flags) : 0;
  sp_RbVal sv = sort_given ? sort : sp_box_bool(TRUE);
  if (many) {
    if (sv.tag != SP_TAG_BOOL)
      sp_raise_cls("ArgumentError", sp_sprintf("expected true or false as sort: %s", sp_poly_inspect(sv)));
    sp_StrArray *out = sp_StrArray_new(); SP_GC_ROOT(out);
    for (sp_int i = 0; i < sp_poly_length(pattern); i++) {
      const char *pi = sp_poly_arg_path(sp_poly_arr_get(pattern, i)); SP_GC_ROOT_STR(pi);
      sp_StrArray *one = sp_dir_glob_flags(pi, bp, f, sv); SP_GC_ROOT(one);
      for (sp_int j = 0; one && j < one->len; j++) sp_StrArray_push_e(out, sp_StrArray_get_e(one, j));
    }
    return out;
  }
  return sp_dir_glob_flags(p, bp, f, sv);
}

sp_PolyArray *sp_poly_ewi_items(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ &&
      (sp_poly_is_hash_kind(v.cls_id) || v.cls_id == SP_BUILTIN_RANGE ||
       v.cls_id == SP_BUILTIN_STR_RANGE || v.cls_id == SP_BUILTIN_OBJ_RANGE || (v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p)))
    return sp_enum_items_from(v);
  /* anything but an Array is no collection here: each_with_index's
     NoMethodError, where it walked nil or a String as empty */
  if (!(v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id)))
    return sp_poly_to_a_arr_as(v, "each_with_index", 0);
  return sp_poly_to_poly_array(v);
}

SP_UNUSED sp_PolyArray *sp_orange_to_a(const sp_ObjRange *r) {
  SP_GC_ROOT(r);
  if (r->first.tag == SP_TAG_NIL) sp_raise_cls("TypeError", "can't iterate from NilClass");
  if (r->last.tag == SP_TAG_NIL) sp_raise_cls("RangeError", "cannot convert endless range to an array");
  sp_PolyArray *a = sp_PolyArray_new(); SP_GC_ROOT(a);
  sp_RbVal v = r->first; SP_GC_ROOT_RBVAL(v);
  sp_bool ok = FALSE;
  if (sp_obj_succ_hook && v.tag == SP_TAG_OBJ && v.cls_id >= 0) sp_obj_succ_hook(v, 1, &ok);
  if (!ok) sp_raise_cls("TypeError", sp_sprintf("can't iterate from %s", sp_poly_class_name(v)));
  int st;
  while ((st = sp_orange_walk_on(r, v)) != 0) {
    sp_PolyArray_push(a, v);
    if (st == 2) break;
    v = sp_obj_succ_hook(v, 0, &ok);
    if (!ok) sp_raise_nomethod(sp_nomethod_msg("succ", v));
  }
  return a;
}

SP_UNUSED sp_int sp_orange_walk_len(sp_ObjRange *w) {
  SP_GC_ROOT(w);
  while (!w->wdone && w->wbuf->len <= w->wnext) {
    /* the last member's succ waits for the next pull, after its block ran */
    if (w->wbuf->len > 0) { sp_RbVal n = sp_orange_walk_succ(w->wcur); sp_gc_wb((void *)w); w->wcur = n; }
    int st = sp_orange_walk_on(w, w->wcur);
    if (!st) { w->wdone = 1; break; }
    sp_PolyArray_push(w->wbuf, w->wcur);
    if (st == 2) { w->wdone = 1; break; }
  }
  return w->wbuf->len;
}

sp_PolyArray *sp_poly_entries(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ &&
      (sp_poly_is_array_kind(v.cls_id) || sp_poly_is_hash_kind(v.cls_id) ||
       v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_STR_RANGE || v.cls_id == SP_BUILTIN_OBJ_RANGE ||
       (v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p)))
    return sp_enum_items_from(v);
  /* a Dir is Enumerable too: its names, as the typed Dir's entries reads them */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_DIR && v.v.p)
    return sp_StrArray_to_poly_fmt(sp_Dir_entries_h((sp_Dir *)v.v.p, 0));
  sp_RbVal sv = sp_poly_struct_values(v);
  if (sv.tag == SP_TAG_OBJ && sv.cls_id == SP_BUILTIN_POLY_ARRAY) return (sp_PolyArray *)sv.v.p;
  sp_raise_nomethod(sp_nomethod_msg("entries", v));
  return NULL;
}

SP_UNUSED sp_PolyPolyHash *sp_poly_hash_merge_m(sp_RbVal a, sp_RbVal b) {
  if (!(a.tag == SP_TAG_OBJ && a.v.p && sp_poly_is_hash_kind(a.cls_id))) {
    sp_raise_nomethod(sp_nomethod_msg_args("merge", a, 1, &b));
    return NULL;
  }
  /* The receiver is copied before the argument converts, as in CRuby: a
     to_hash that changes the receiver does not show in the result. */
  SP_GC_ROOT_RBVAL(b);
  sp_PolyPolyHash *r = sp_poly_hash_merge(a, sp_box_nil());
  SP_GC_ROOT(r);
  sp_poly_hash_merge_into(sp_box_obj(r, SP_BUILTIN_POLY_POLY_HASH), sp_poly_hash_merge_arg(b));
  return r;
}

sp_RbVal sp_poly_pat_keyed(sp_RbVal v) {
  /* a MatchData read out of a box answers its named captures (a no-match
     one is nil, which a hash pattern does not match) */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_MATCHDATA && v.v.p)
    return sp_box_obj(sp_md_named_captures_sym((sp_MatchData *)v.v.p), SP_BUILTIN_SYM_POLY_HASH);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME && v.v.p)
    return sp_box_obj(sp_timev_deconstruct_all(*(sp_Time *)v.v.p), SP_BUILTIN_SYM_POLY_HASH);
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0 && !sp_poly_is_hash_kind(v.cls_id) && sp_obj_to_h_fn)
    return sp_obj_to_h_fn(v);
  return v;
}

sp_RbVal sp_poly_arr_min_max_n(sp_RbVal v, sp_int n, int want_max) {
  if (n < 0) sp_raise_cls("ArgumentError", sp_sprintf("negative size (%lld)", (long long)n));
  v = sp_poly_span_subject(v);
  SP_GC_ROOT_RBVAL(v);
  if (!(v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id)))
    return sp_box_poly_array(sp_PolyArray_nmin(sp_poly_arr_recv(v, want_max ? "max" : "min"), n, want_max));
  sp_PolyArray *s = sp_PolyArray_sort_pairs(sp_poly_to_a_arr(v));
  SP_GC_ROOT(s);
  if (want_max) sp_PolyArray_reverse_bang(s);
  return sp_box_poly_array(sp_PolyArray_slice(s, 0, n));
}

sp_bool sp_poly_range_is_endless(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ || !v.v.p) return 0;
  if (v.cls_id == SP_BUILTIN_RANGE) {
    sp_Range *r = (sp_Range *)v.v.p;
    return !r->fe && r->noend && r->nobeg == 0;
  }
  if (v.cls_id == SP_BUILTIN_FLOAT_RANGE) {
    sp_FloatRange *f = (sp_FloatRange *)v.v.p;
    return (f->omitted & SP_FRANGE_NO_END) && !(f->omitted & SP_FRANGE_NO_BEGIN);
  }
  return 0;
}

sp_Enumerator *sp_poly_lazy_src(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ || !v.v.p) sp_raise_nomethod(sp_nomethod_msg("lazy", v));
  if (v.cls_id == SP_BUILTIN_ENUMERATOR) return (sp_Enumerator *)v.v.p;
  int ok = sp_poly_is_array_kind(v.cls_id) || sp_poly_is_hash_kind(v.cls_id) ||
           v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_STR_RANGE || v.cls_id == SP_BUILTIN_OBJ_RANGE;
  /* a user object streams through its #each one element at a time, as a
     typed receiver's lazy does, or else through its own #to_a, as
     sp_enum_items_from reads it */
  if (!ok && v.cls_id >= 0) { sp_RbVal g = sp_poly_user_gen(v); if (g.tag == SP_TAG_OBJ) return (sp_Enumerator *)g.v.p; }
  if (!ok && v.cls_id >= 0) ok = sp_obj_walk_a(v).tag == SP_TAG_OBJ;
  if (!ok) sp_raise_nomethod(sp_nomethod_msg("lazy", v));
  return sp_Enumerator_new_from(v);
}

sp_PolyArray *sp_yielded_args(int pair, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  sp_PolyArray *r = sp_PolyArray_new();
  SP_GC_ROOT(r);
  if (pair == SP_PAIR_PACKED && sp_poly_is_empty_step(v)) return r;
  if (sp_yielded_packed(pair, v)) {
    sp_int n = sp_poly_length(v);
    for (sp_int i = 0; i < n; i++) sp_PolyArray_push(r, sp_poly_arr_get(v, i));
  }
  else sp_PolyArray_push(r, v);
  return r;
}

sp_Enumerator *sp_enum_pairs_ewo(sp_RbVal arr, sp_RbVal src, sp_RbVal memo) {
  SP_GC_ROOT_RBVAL(arr); SP_GC_ROOT_RBVAL(src); SP_GC_ROOT_RBVAL(memo);
  if (src.tag == SP_TAG_OBJ && src.v.p && sp_poly_is_array_kind(src.cls_id)) return sp_enum_ewo_live(src, memo);
  sp_Enumerator *e = sp_enum_pairs_new(arr); SP_GC_ROOT(e);
  sp_gc_wb((void *)e);
  e->source = src; e->has_src = TRUE; e->meth = SPL("each_with_object"); e->gen_result = memo;
  /* no size where the receiver has none: a String Range or one of the
     program's objects, or an Enumerator over one */
  if (src.tag == SP_TAG_OBJ && src.v.p &&
      (src.cls_id == SP_BUILTIN_STR_RANGE || src.cls_id == SP_BUILTIN_OBJ_RANGE ||
       (src.cls_id == SP_BUILTIN_ENUMERATOR && ((sp_Enumerator *)src.v.p)->size_nil)))
    e->size_nil = TRUE;
  return e;
}

sp_Enumerator *sp_Enumerator_with_object_enum(sp_Enumerator *e, sp_RbVal memo) {
  if (e && (e->gen || e->endless)) return sp_Enumerator_with_object_gen(e, memo);
  SP_GC_ROOT(e); SP_GC_ROOT_RBVAL(memo);
  sp_PolyArray *items = sp_Enumerator_to_a(e); SP_GC_ROOT(items);
  sp_PolyArray *pairs = sp_PolyArray_new(); SP_GC_ROOT(pairs);
  for (sp_int i = 0; i < items->len; i++) {
    sp_PolyArray *pair = sp_PolyArray_new(); SP_GC_ROOT(pair);
    sp_PolyArray_push(pair, sp_enum_step_item(e ? e->yields_pair : 0, items->data[i]));
    sp_PolyArray_push(pair, memo);
    sp_PolyArray_push(pairs, sp_box_poly_array(pair));
  }
  return sp_enum_pairs_ewo(sp_box_poly_array(pairs), sp_box_obj(e, SP_BUILTIN_ENUMERATOR), memo);
}

sp_RbVal sp_yield_splat_pack(sp_RbVal a) {
  if (a.tag != SP_TAG_OBJ || !sp_poly_is_array_kind(a.cls_id)) return sp_yield_one(a);
  SP_GC_ROOT_RBVAL(a);
  sp_int n = sp_poly_length(a);
  if (n == 0) return sp_box_empty_step();
  if (n == 1) return sp_yield_one(sp_poly_arr_get(a, 0));
  sp_PolyArray *r = sp_PolyArray_new_pack();
  SP_GC_ROOT(r);
  for (sp_int i = 0; i < n; i++) sp_PolyArray_push(r, sp_poly_arr_get(a, i));
  return sp_box_poly_array(r);
}

sp_Enumerator *sp_Enumerator_new_cycle(sp_RbVal arr, sp_int n) {
  SP_GC_ROOT_RBVAL(arr);   /* published into the enumerator below, after several allocations */
  sp_PolyArray *items = sp_enum_items_from(arr); SP_GC_ROOT(items);
  sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
  sp_int len = items ? items->len : 0;
  for (sp_int r = 0; r < n; r++)
    for (sp_int i = 0; i < len; i++) sp_PolyArray_push(out, items->data[i]);
  { sp_Enumerator *e = sp_Enumerator_new_from_items(out); SP_GC_ROOT(e);
    sp_gc_wb((void*)e); e->source = arr;
    const char *m = sp_sprintf("cycle(%lld)", (long long)n); sp_gc_wb((void*)e); e->meth = m; return e; }
}

sp_Enumerator *sp_Enumerator_ewi(sp_Enumerator *e) {
  if (e && (e->gen || e->endless || sp_enum_live(e))) {
    sp_Enumerator *r = sp_Enumerator_with_index(e, 0);
    r->meth = SPL("each_with_index");
    return r;
  }
  SP_GC_ROOT(e);
  sp_Enumerator *r = sp_enum_inherit_size(sp_Enumerator_new_ewi(sp_box_poly_array(sp_Enumerator_to_a(e)), 0), e);
  /* its receiver is that Enumerator, which its inspect nests and whose
     each's answer its each answers (`(1..3).each.each_with_index`'s Range,
     sp_enum_walk_result), as with_index's is */
  if (e) { sp_gc_wb((void *)r); r->source = sp_box_obj(e, SP_BUILTIN_ENUMERATOR); }
  return r;
}

sp_RbVal sp_poly_io_codepoint_enum(sp_RbVal v, sp_bool str_enum) {SP_GC_ROOT_RBVAL(v);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_IO && v.v.p) {
    sp_File *io = (sp_File *)v.v.p;
    if (io->mode && (strcmp(io->mode, "stat") == 0 || strcmp(io->mode, "lstat") == 0))
      sp_raise_poly_nomethod("each_codepoint", v);
    return sp_box_obj(sp_io_codepoint_enumerator(io), SP_BUILTIN_ENUMERATOR);
  }
  if (str_enum) return sp_box_obj(sp_poly_str_each_enum(v, SPL("each_codepoint")), SP_BUILTIN_ENUMERATOR);
  const char *s = sp_poly_recv_s(v, "each_codepoint"); SP_GC_ROOT_STR(s);
  return sp_box_int_array(sp_str_codepoints(s));
}

void sp_enum_product_rec(sp_PolyArray *out, const sp_RbVal *fs, sp_int n,
                                sp_int k, sp_PolyArray *prefix) {
  if (k == n) {
    sp_PolyArray *t = sp_PolyArray_new(); SP_GC_ROOT(t);
    for (sp_int i = 0; i < prefix->len; i++) sp_PolyArray_push(t, prefix->data[i]);
    sp_PolyArray_push(out, sp_box_poly_array(t));
    return;
  }
  sp_RbVal f = fs[k];
  if (f.tag == SP_TAG_OBJ && f.cls_id == SP_BUILTIN_RANGE && f.v.p &&
      ((sp_Range *)f.v.p)->noend)
    sp_raise_cls("RangeError", "cannot convert endless range to an array");
  sp_PolyArray *items = sp_enum_items_from(f); SP_GC_ROOT(items);
  for (sp_int i = 0; i < items->len; i++) {
    sp_PolyArray_push(prefix, items->data[i]);
    sp_enum_product_rec(out, fs, n, k + 1, prefix);
    prefix->len--;
  }
}

sp_PolyArray *sp_zip_arg(sp_RbVal v) {
  /* every OBJ tag that carries an each: the array kinds, a Range, the hashes
     (which enumerate as their [key, value] pairs), an Enumerator, and a user
     object with #to_a -- exactly what sp_poly_arr_recv already walks. */
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENUMERATOR)
    return sp_Enumerator_to_a((sp_Enumerator *)v.v.p);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RANGE)
    return sp_poly_to_poly_array(v);
  /* (the value kinds have no each: a Rational, a Complex, a Time) */
  if (v.tag == SP_TAG_OBJ && (!sp_rbval_is_string(v) || sp_poly_is_str_subclass(v)) &&
      v.cls_id != SP_BUILTIN_RATIONAL && v.cls_id != SP_BUILTIN_BIG_RATIONAL &&
      v.cls_id != SP_BUILTIN_COMPLEX && v.cls_id != SP_BUILTIN_TIME) return sp_poly_arr_recv(v, "each");
  sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (must respond to :each)",
                                       sp_poly_class_name(v)));
  return sp_PolyArray_new();
}

sp_oint sp_poly_Integer_ex(sp_RbVal v, sp_int base, int raise) {
  sp_RbVal r = sp_kernel_Integer_val(v, base, raise);
  if (r.tag == SP_TAG_NIL) return sp_oint_nil();
  if (r.tag == SP_TAG_BIGINT) {
    sp_Bigint *bg = (sp_Bigint *)r.v.p;
    if (sp_bigint_fits_int(bg)) return sp_oint_of((sp_int)sp_bigint_to_int(bg));
    if (raise) sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
    return sp_oint_nil();
  }
  return sp_oint_of(sp_poly_to_i(r));
}

sp_Class sp_exc_class(sp_Class k) {
  if (sp_is_exc_subclass_cls(k.cls_id)) return k;
  const char *cn = sp_class_to_s(k);
  for (sp_int i = 0; cn && i < sp_exc_subclass_count; i++) {
    sp_Class u = { sp_exc_subclass_ids[i], NULL };
    if (!strcmp(cn, sp_class_to_s(u))) return u;
  }
  if (!(cn && (sp_syserr_kind(cn, NULL) != SP_SYSERR_NONE || !strcmp(cn, "Exception") || sp_exc_parent_of_name(cn))))
    sp_raise_nomethod(sp_nomethod_msg("exception", sp_box_class(k)));
  return k;
}

sp_Proc *sp_proc_compose(sp_Proc *outer, sp_Proc *inner) { SP_GC_ROOT(outer); SP_GC_ROOT(inner);
  /* Both operands are usually freshly built at the call site -- `f >> g` emits
     sp_proc_compose(sp_proc_new_meta(...), sp_proc_new_meta(...)) -- and C does
     not order those two, so whichever runs first is held by nothing while the
     second allocates. Rooting the parameters at entry is too late for that: the
     collection happens before the call. Publish them into the capture FIRST,
     with the capture itself rooted, so the allocation in sp_proc_new_meta below
     has something to find them through. */
  SP_GC_ROOT(outer);
  SP_GC_ROOT(inner);
  sp_ProcCompose *c = (sp_ProcCompose *)sp_gc_alloc(sizeof(sp_ProcCompose), NULL, sp_proc_compose_scan);
  SP_GC_ROOT(c);
  c->outer = outer;
  c->inner = inner;
  /* CRuby (4.0): the composed proc's lambda? follows the FIRST-CALLED proc
     (the receiver for >>, the argument for <<) -- our inner; arity is -1
     regardless (#3051). */
  return sp_proc_new_meta((void *)sp_proc_compose_fn, c, sp_proc_compose_scan,
                          -1, inner ? inner->lambda_p : FALSE, 1, NULL, NULL);
}

sp_int sp_proc_curry_max(sp_Proc *p, sp_sym req_id, sp_sym opt_id, sp_sym rest_id,
                                sp_sym key_id, sp_sym keyreq_id, sp_sym keyrest_id) {
  if (!p || p->param_count <= 0 || !p->param_kinds) return -1;
  sp_int n = 0, kw = 0;
  for (sp_int i = 0; i < p->param_count; i++) {
    sp_sym k = p->param_kinds[i];
    if (k == rest_id) return -1;
    if (k == req_id || k == opt_id) n++;
    if (k == key_id || k == keyreq_id || k == keyrest_id) kw = 1;
  }
  return n + kw;
}

/* Evicted PolyArray / EqlSet / sort / boxed-receiver cold helpers from spinel_rt.h. */
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC visibility push(hidden)
#endif
sp_RbVal sp_ary_lift_kinds(sp_RbVal a, int kinds) {
  if (a.tag != SP_TAG_OBJ || !a.v.p) return a;
  int fits = a.cls_id == SP_BUILTIN_INT_ARRAY ? 1 : a.cls_id == SP_BUILTIN_FLT_ARRAY ? (1 | 2)
           : a.cls_id == SP_BUILTIN_STR_ARRAY ? 4 : a.cls_id == SP_BUILTIN_SYM_ARRAY ? 8 : -1;
  if (fits < 0 || !(kinds & ~fits)) return a;
  return sp_box_poly_array(sp_poly_to_poly_array(a));
}
sp_PolyArray *sp_poly_as_poly_array(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return NULL;
  if (SP_LIKELY(v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_POLY_ARRAY)) return (sp_PolyArray *)v.v.p;
  if (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id)) return sp_poly_to_poly_array(v);
  sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Array)", sp_poly_class_name(v)));
  return NULL;
}
sp_RbVal sp_poly_ary_arg_ck(sp_RbVal v) {
  v = sp_poly_ary_operand(v);
  if (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id)) return v;
  sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Array", sp_convert_src_name(v)));
  return v;
}
sp_PolyArray *sp_poly_set_operand(sp_RbVal v) {
  v = sp_poly_ary_operand(v);
  if (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id))
    return sp_poly_to_poly_array(v);
  sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Array",
                                       sp_convert_src_name(v)));
  return NULL;  /* unreachable: sp_raise_cls is noreturn */
}
sp_float sp_poly_float_recv(sp_RbVal v, const char *m) {
  if (v.tag == SP_TAG_FLT) return v.v.f;
  sp_raise_nomethod(sp_nomethod_msg(m, v));
  return 0.0;
}
sp_Range sp_poly_range_recv(sp_RbVal v, const char *m) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RANGE && v.v.p) return *(sp_Range *)v.v.p;
  sp_raise_nomethod(sp_nomethod_msg(m, v));
  return sp_range_new(0, 0, 0);
}
sp_FloatRange sp_poly_frange_recv(sp_RbVal v, const char *m) {
  sp_FloatRange r = {0};
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_FLOAT_RANGE && v.v.p) return *(sp_FloatRange *)v.v.p;
  sp_raise_nomethod(sp_nomethod_msg(m, v));
  return r;
}
sp_TimeRange *sp_poly_trange_recv(sp_RbVal v, const char *m) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_TIME_RANGE && v.v.p) return (sp_TimeRange *)v.v.p;
  sp_raise_nomethod(sp_nomethod_msg(m, v));
  return NULL;
}
sp_ObjRange *sp_poly_orange_recv(sp_RbVal v, const char *m) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OBJ_RANGE && v.v.p) return (sp_ObjRange *)v.v.p;
  sp_raise_nomethod(sp_nomethod_msg(m, v));
  return NULL;
}
sp_bool sp_poly_parity_p(sp_RbVal v, const char *m, int odd) {
  if (v.tag == SP_TAG_INT) return (v.v.i % 2 != 0) == odd;
  if (v.tag == SP_TAG_BIGINT) return (!sp_bigint_even_p((sp_Bigint *)v.v.p)) == odd;
  sp_raise_nomethod(sp_nomethod_msg(m, v));
  return FALSE;
}
sp_int sp_poly_int_recv(sp_RbVal v, const char *m) {
  if (v.tag == SP_TAG_INT) return v.v.i;
  /* a Bignum has the method, but this loop counts in an sp_int: say what
     cannot be done rather than deny the method (#4665) */
  if (v.tag == SP_TAG_BIGINT) sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
  sp_raise_nomethod(sp_nomethod_msg(m, v));
  return 0;  /* unreachable: sp_raise_nomethod does not return */
}
sp_int sp_poly_upto_recv(sp_RbVal v, const char *lim_cls) {
  if (sp_rbval_is_string(v))
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into String", lim_cls));
  return sp_poly_int_recv(v, "upto");
}
SP_NORETURN SP_COLD void sp_raise_writeback_kind(sp_RbVal v, const char *into) {
  sp_raise_cls("TypeError", sp_sprintf("can't store %s in an Array of %s through a boxed receiver",
                                       sp_poly_class_name(v), into));
}
sp_PolyArray *sp_poly_array_recv(sp_RbVal v, const char *m, int mut) {
  if (sp_poly_face_array_ok(v)) {
    if (mut && sp_poly_array_frozen(v)) sp_raise_frozen_array_at(v.v.p, v.cls_id);
    return sp_poly_to_poly_array(v);
  }
  sp_raise_nomethod(sp_nomethod_msg(m, v));
  return NULL;  /* unreachable: sp_raise_nomethod does not return */
}
sp_RbVal sp_poly_arr_live_recv(sp_RbVal v, const char *m) {
  if (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id)) {
    if (sp_poly_array_frozen(v)) sp_raise_frozen_array_at(v.v.p, v.cls_id);
    return v;
  }
  sp_raise_nomethod(sp_nomethod_msg(m, v));
  return v;
}
sp_PolyArray *sp_poly_enum_recv(sp_RbVal v, const char *m) {
  if (!sp_poly_face_enum_ok(v)) sp_raise_nomethod(sp_nomethod_msg(m, v));
  return sp_enum_items_from(v);
}
sp_PolyArray *sp_format_args(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id)) return sp_poly_to_poly_array(v);
  SP_GC_ROOT_RBVAL(v);
  sp_PolyArray *a = sp_PolyArray_new(); SP_GC_ROOT(a);
  sp_PolyArray_push(a, v);
  return a;
}
static SP_NOINLINE SP_COLD void sp_kernel_array_bad(sp_RbVal x, sp_RbVal a, const char *m) {
  const char *cn = sp_poly_class_name(x);
  sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Array (%s#%s gives %s)", cn, cn, m, sp_poly_class_name(a)));
}
sp_PolyArray *sp_kernel_array(sp_RbVal x) {
  if (x.tag == SP_TAG_NIL) return sp_PolyArray_new();
  if (x.tag == SP_TAG_OBJ) {
    /* An existing poly array is returned as-is, preserving object identity as
       CRuby's Array(arr) does. A typed array cannot be returned directly (the
       result is a poly array), so its elements are copied. */
    if (x.cls_id == SP_BUILTIN_POLY_ARRAY) return (sp_PolyArray *)x.v.p;
    if (x.cls_id == SP_BUILTIN_INT_ARRAY || x.cls_id == SP_BUILTIN_STR_ARRAY ||
        x.cls_id == SP_BUILTIN_FLT_ARRAY || x.cls_id == SP_BUILTIN_PTR_ARRAY) {
      sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
      sp_int n = sp_poly_arr_len(x);
      for (sp_int i = 0; i < n; i++) sp_PolyArray_push(r, sp_poly_arr_get(x, i));
      return r;
    }
    /* Array(hash) is the pair list and Array(range) enumerates -- the answers
       the statically-typed arm gives; through an untyped parameter the hash
       was wrapped whole instead (#4187). */
    if (sp_poly_is_hash_kind(x.cls_id) ||
        x.cls_id == SP_BUILTIN_RANGE || x.cls_id == SP_BUILTIN_STR_RANGE)
      return sp_enum_items_from(x);
  }
  /* A USER object is asked for #to_ary, then #to_a, before being wrapped --
     the same order the statically-typed arm uses (#3721). The static arm only
     runs when the call site can see the class; an argument arriving through
     an untyped parameter reached here and was silently wrapped instead, so
     one object answered two different arrays depending on the route (#4187).
     A poly-array answer is returned as itself (identity, as CRuby returns
     to_ary's array); a typed one materializes, as the array cases above do. */
  if (x.tag == SP_TAG_OBJ && x.cls_id >= 0 && x.v.p) {
    sp_RbVal a = sp_box_nil();
    if (sp_obj_to_ary_fn) a = sp_obj_to_ary_fn(x);
    /* an answer that is no Array and not nil is the conversion's TypeError,
       as CRuby's rb_check_array_type raises it; nil is to_a's turn */
    if (a.tag != SP_TAG_NIL && !(a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id))) sp_kernel_array_bad(x, a, "to_ary");
    if (a.tag == SP_TAG_NIL && sp_obj_to_a_fn) {
      a = sp_obj_to_a_fn(x);
      if (a.tag != SP_TAG_NIL && !(a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id))) sp_kernel_array_bad(x, a, "to_a");
    }
    if (a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id))
      return sp_poly_to_poly_array(a);
  }
  sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
  sp_PolyArray_push(r, x);
  return r;
}
SP_NOINLINE SP_COLD void sp_PolyArray_set_cold(sp_PolyArray *a, sp_int i, sp_RbVal v) { if (!a) return; sp_gc_wb((void*)a); if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_POLY_ARRAY); return; } sp_int orig=i; if (i < 0) i += a->len; if (i < 0) sp_raise_cls("IndexError", sp_sprintf("index %lld too small for array; minimum: %lld",(long long)orig,(long long)-a->len)); if (i > a->len) { /* a gap fills with nil, as in every typed array (#3615) */ sp_RbVal _nil = sp_box_nil(); while (a->len < i) sp_PolyArray_push(a, _nil); } if (i == a->len) { sp_PolyArray_push(a, v); return; } a->data[i] = v; }
sp_PolyArray *sp_PolyArray_slice(sp_PolyArray *a, sp_int start, sp_int len) {
  SP_GC_ROOT(a);
  if (start < 0) start += a->len;
  if (start < 0) start = 0;
  if (start >= a->len || len <= 0) return sp_PolyArray_new();
  if (len > a->len - start) len = a->len - start;
  sp_PolyArray *b = sp_PolyArray_new_cap(len);
  if (SP_UNLIKELY(start >= a->len)) return b;
  if (SP_UNLIKELY(len > a->len - start)) len = a->len - start;
  if (len > 0) {
    memcpy(b->data, a->data + start, (size_t)len * sizeof(sp_RbVal));
    b->len = len;
  }
  return b;
}
sp_PolyArray *sp_PolyArray_slice_range(sp_PolyArray *a, sp_int start, sp_int end_, sp_int excl) { if (end_ < 0) end_ += a->len; if (start < 0) start += a->len; if (start < 0 || start > a->len) return NULL; /* a start outside [-len, len] is nil (#4524) */ sp_int n = end_ - start + (excl ? 0 : 1); if (n < 0) n = 0; return sp_PolyArray_slice(a, start, n); }
sp_RbVal sp_bm_call_boxed(void *m, sp_int n) {
  sp_int slots[16];
  for (sp_int i = 0; i < n && i < 16; i++) slots[i] = _sp_proc_poly_args[i].v.i;
  _sp_proc_blk = NULL;   /* entered as sp_proc_call enters a proc: no block */
  sp_method_proc_tramp(m, n < 16 ? n : 16, slots);
  return _sp_proc_poly_ret;
}
sp_PolyArray *sp_PolyArray_combination(sp_PolyArray *a, sp_int k) {
  SP_GC_ROOT(a);
  sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
  if (SP_UNLIKELY(!a)) sp_nil_recv("combination"); if (k < 0 || k > a->len) return out;
  sp_PolyArray *acc = sp_PolyArray_new(); SP_GC_ROOT(acc);
  sp_poly_combination_recur(a, 0, k, acc, out);
  return out;
}
sp_PolyArray *sp_PolyArray_repeated_combination(sp_PolyArray *a, sp_int k) {
  SP_GC_ROOT(a);
  sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
  if (SP_UNLIKELY(!a)) sp_nil_recv("repeated_combination"); if (k < 0) return out;
  sp_PolyArray *acc = sp_PolyArray_new(); SP_GC_ROOT(acc);
  sp_poly_repeated_combination_recur(a, 0, k, acc, out);
  return out;
}
sp_PolyArray *sp_PolyArray_repeated_permutation(sp_PolyArray *a, sp_int k) {
  SP_GC_ROOT(a);
  sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
  if (SP_UNLIKELY(!a)) sp_nil_recv("repeated_permutation"); if (k < 0) return out;
  sp_PolyArray *acc = sp_PolyArray_new(); SP_GC_ROOT(acc);
  sp_poly_repeated_permutation_recur(a, k, acc, out);
  return out;
}
sp_PolyArray *sp_PolyArray_permutation(sp_PolyArray *a, sp_int k) {
  SP_GC_ROOT(a);
  sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
  if (SP_UNLIKELY(!a)) sp_nil_recv("permutation"); if (k < 0 || k > a->len) return out;
  sp_IntArray *used = sp_IntArray_new(); SP_GC_ROOT(used);
  for (sp_int i = 0; i < a->len; i++) sp_IntArray_push(used, 0);
  sp_PolyArray *acc = sp_PolyArray_new(); SP_GC_ROOT(acc);
  sp_poly_permutation_recur(a, k, used, acc, out);
  return out;
}
sp_PolyArray *sp_PolyArray_dup(sp_PolyArray *a) {
  if (!a) return NULL;
  SP_GC_ROOT(a);
  sp_PolyArray *b = a->len > 0 ? sp_PolyArray_new_cap(a->len) : sp_PolyArray_new();
  while (SP_UNLIKELY(b->cap < a->len)) sp_PolyArray_grow_to(b, a->len);
  if (a->len > 0) {
    memcpy(b->data, a->data, (size_t)a->len * sizeof(sp_RbVal));
    b->len = a->len;
  }
  return b;
}
sp_PolyArray *sp_PolyArray_entries(sp_PolyArray *a) { if (SP_UNLIKELY(!a)) sp_nil_recv("entries"); return sp_PolyArray_dup(a); }
sp_PolyArray *sp_PolyArray_replace(sp_PolyArray *dst, sp_PolyArray *src) {
  if (SP_UNLIKELY(!dst)) sp_nil_recv("replace");
  if (dst->frozen) { sp_raise_frozen_array_at(dst, SP_BUILTIN_POLY_ARRAY); return dst; }
  if (!src || dst == src) return dst;
  sp_gc_wb((void *)dst);
  dst->len = 0;
  if (dst->head > 0) SP_ARR_REBASE(dst);
  sp_int n = src->len;
  if (n > 0) {
    if (n > dst->cap) sp_PolyArray_grow_to(dst, n);
    memcpy(dst->data, src->data, (size_t)n * sizeof(sp_RbVal));
    dst->len = n;
  }
  return dst;
}
sp_PolyArray *sp_PolyArray_concat_into(sp_PolyArray *a, sp_RbVal other) {
  if (!a) return a;
  if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_POLY_ARRAY); return a; }
  sp_int n = sp_poly_arr_len(other);
  if (n <= 0) return a;
  if (n > SP_ARY_MAX_SIZE - a->len) sp_ary_size_too_big();
  sp_gc_wb((void *)a);
  sp_int alen = a->len;
  sp_PolyArray_ensure_cap(a, alen + n);
  if (other.tag == SP_TAG_OBJ && other.cls_id == SP_BUILTIN_POLY_ARRAY && other.v.p == (void *)a) {
    memcpy(a->data + alen, a->data, (size_t)n * sizeof(sp_RbVal));
  } else {
    sp_poly_copy_arr_elems(other, a->data + alen, n);
  }
  a->len = alen + n;
  return a;
}
sp_PolyArray *sp_PolyArray_concat(sp_PolyArray *a, sp_PolyArray *b) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("+");
  SP_GC_ROOT(a); SP_GC_ROOT(b);
  sp_int an = a->len, bn = b ? b->len : 0;
  if (bn > SP_ARY_MAX_SIZE - an) sp_ary_size_too_big();
  sp_int total = an + bn;
  sp_PolyArray *r = total > 0 ? sp_PolyArray_new_cap(total) : sp_PolyArray_new();
  an = a->len; bn = b ? b->len : 0;
  if (bn > SP_ARY_MAX_SIZE - an) sp_ary_size_too_big();
  total = an + bn;
  while (SP_UNLIKELY(r->cap < total)) sp_PolyArray_grow_to(r, total);
  if (an > 0) memcpy(r->data, a->data, (size_t)an * sizeof(sp_RbVal));
  if (bn > 0) memcpy(r->data + an, b->data, (size_t)bn * sizeof(sp_RbVal));
  r->len = total;
  return r;
}
sp_PolyArray *sp_poly_array_repeat(sp_RbVal a, sp_int n) {
  if (n < 0) sp_raise_cls("ArgumentError", "negative argument");
  SP_GC_ROOT_RBVAL(a);
  sp_PolyArray *src = sp_poly_to_poly_array(a); SP_GC_ROOT(src);
  sp_int len = src ? src->len : 0;
  n = sp_ary_times_chk(n, len);
  if (n == 0 || len == 0) return sp_PolyArray_new();
  sp_int total = n * len;
  sp_PolyArray *r = sp_PolyArray_new_cap(total);
  len = src->len;
  if (len == 0) return r;
  n = sp_ary_times_chk(n, len);
  total = n * len;
  while (SP_UNLIKELY(r->cap < total)) sp_PolyArray_grow_to(r, total);
  memcpy(r->data, src->data, (size_t)len * sizeof(sp_RbVal));
  sp_int filled = len;
  while (filled < total) {
    sp_int chunk = filled <= total - filled ? filled : total - filled;
    memcpy(r->data + filled, r->data, (size_t)chunk * sizeof(sp_RbVal));
    filled += chunk;
  }
  r->len = total;
  return r;
}
sp_PtrArray *sp_PolyArray_to_obj_ptr(sp_PolyArray *a) {
  if (!a || a->len <= 0) return sp_PtrArray_new();
  SP_GC_ROOT(a);
  sp_PtrArray *r = sp_PtrArray_new_cap(a->len); SP_GC_ROOT(r);
  for (sp_int i = 0; i < a->len; i++)
    sp_PtrArray_push(r, a->data[i].tag == SP_TAG_OBJ ? a->data[i].v.p : NULL);
  return r;
}
sp_PolyArray *sp_PolyArray_append_all(sp_PolyArray *a, sp_PolyArray *b) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("concat");
  if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_POLY_ARRAY); return a; }
  if (!b || b->len <= 0) return a;
  sp_int alen = a->len, bn = b->len;
  if (bn > SP_ARY_MAX_SIZE - alen) sp_ary_size_too_big();
  sp_gc_wb((void *)a);
  sp_PolyArray_ensure_cap(a, alen + bn);
  /* Self-concat (a == b): ensure_cap already rebased/grew a to >= 2 * alen,
     and [0..alen-1] is disjoint from [alen..2*alen-1], so no temp copy needed. */
  memcpy(a->data + alen, b->data, (size_t)bn * sizeof(sp_RbVal));
  a->len = alen + bn;
  return a;
}
sp_int sp_PolyArray_rindex(sp_PolyArray *a, sp_RbVal v) { if (SP_UNLIKELY(!a)) sp_nil_recv("rindex"); for (sp_int i = a->len - 1; i >= 0; i--) if (sp_poly_rb_equal(a->data[i], v)) return i; return -1; }
sp_oint sp_poly_arr_index_val(sp_RbVal a, sp_RbVal v, int rev) {
  sp_int n = sp_poly_arr_len(a);
  if (rev) { for (sp_int i = n - 1; i >= 0; i--) if (sp_poly_rb_equal(sp_poly_arr_get(a, i), v)) return sp_oint_of(i); }
  else     { for (sp_int i = 0; i < n; i++)      if (sp_poly_rb_equal(sp_poly_arr_get(a, i), v)) return sp_oint_of(i); }
  return sp_oint_nil();
}
sp_bool sp_PolyArray_include_eql(sp_PolyArray *a, sp_RbVal v) { if (SP_UNLIKELY(!a)) sp_nil_recv("include?"); for (sp_int i = 0; i < a->len; i++) if (sp_poly_eql(a->data[i], v)) return TRUE; return FALSE; }
void sp_eqlset_init(sp_EqlSet *s) {
  s->tbl = NULL;
  s->slots = SP_EQLSET_INL_SLOTS;
  memset(s->inl, 0, sizeof s->inl);
  s->vals = sp_PolyArray_new();
}
sp_int sp_eqlset_slot(sp_EqlSet *s, sp_RbVal v, sp_int h) {
  sp_int mask = s->slots - 1, *d = sp_eqlset_data(s);   /* an eql? runs Ruby, but nothing it runs reaches s */
  for (sp_int i = sp_hash_slot(h) & mask;; i = (i + 1) & mask) {
    sp_int k = d[2 * i];
    if (!k) return i;
    if (d[2 * i + 1] == h && sp_poly_eql_strict(v, s->vals->data[(k < 0 ? -k : k) - 1])) return i;
  }
}
void sp_eqlset_put(sp_EqlSet *s, sp_int at, sp_RbVal v, sp_int h) {
  sp_PolyArray_push(s->vals, v);
  sp_int *d = sp_eqlset_data(s);
  d[2 * at] = s->vals->len;
  d[2 * at + 1] = h;
  if (s->vals->len * 2 > s->slots) sp_eqlset_grow(s);
}
void sp_eqlset_add(sp_EqlSet *s, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);   /* a #hash may drop it from the array it came from */
  sp_int h = sp_rbval_hash_key(v);
  sp_int at = sp_eqlset_slot(s, v, h);
  if (!sp_eqlset_data(s)[2 * at]) sp_eqlset_put(s, at, v, h);
}
sp_bool sp_eqlset_insert(sp_EqlSet *s, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  sp_int h = sp_rbval_hash_key(v);
  sp_int at = sp_eqlset_slot(s, v, h);
  if (sp_eqlset_data(s)[2 * at]) return FALSE;
  sp_eqlset_put(s, at, v, h);
  return TRUE;
}
sp_bool sp_eqlset_has(sp_EqlSet *s, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  sp_int h = sp_rbval_hash_key(v);
  sp_int at = sp_eqlset_slot(s, v, h);
  return sp_eqlset_data(s)[2 * at] != 0;
}
void sp_eqlset_of(sp_EqlSet *s, sp_RbVal ary) {
  SP_GC_ROOT_RBVAL(ary);
  if (ary.tag == SP_TAG_OBJ && ary.cls_id == SP_BUILTIN_POLY_ARRAY && ary.v.p) {
    sp_PolyArray *pa = (sp_PolyArray *)ary.v.p;
    sp_eqlset_init_cap(s, pa->len);
    for (sp_int i = 0; i < pa->len; i++) sp_eqlset_add(s, pa->data[i]);
    return;
  }
  sp_eqlset_init_cap(s, sp_poly_arr_len(ary));
  for (sp_int i = 0; i < sp_poly_arr_len(ary); i++) sp_eqlset_add(s, sp_poly_arr_get(ary, i));
}
sp_bool sp_poly_arr_includes_eql(sp_RbVal ary, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(ary); SP_GC_ROOT_RBVAL(v);
  for (sp_int i = 0; i < sp_poly_arr_len(ary); i++) if (sp_poly_eql_strict(v, sp_poly_arr_get(ary, i))) return TRUE;
  return FALSE;
}
sp_PolyArray *sp_PolyArray_uniq(sp_PolyArray *a) {
  SP_GC_ROOT(a);
  if (SP_UNLIKELY(!a)) sp_nil_recv("uniq");
  if (a->len <= 1) return sp_PolyArray_dup(a);
  sp_EqlSet s = { NULL }; SP_GC_ROOT(s.vals); SP_GC_ROOT(s.tbl);
  sp_eqlset_init_cap(&s, a->len);
  for (sp_int i = 0; i < a->len; i++) sp_eqlset_add(&s, a->data[i]);
  return s.vals;
}
sp_bool sp_PolyArray_intersect_p_eql(sp_PolyArray *a, sp_PolyArray *b) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("intersect?"); if (!b) return 0;
  return sp_poly_intersect_p_eql(sp_box_poly_array(a), sp_box_poly_array(b));
}
sp_PolyArray *sp_PolyArray_intersect(sp_PolyArray *a, sp_PolyArray *b) { return sp_PolyArray_intersect_eql(a, b); }
sp_bool sp_PolyArray_intersect_p(sp_PolyArray *a, sp_PolyArray *b) { if (SP_UNLIKELY(!a)) sp_nil_recv("intersect?"); if (!b) return 0; for (sp_int i = 0; i < a->len; i++) if (sp_PolyArray_include_eql(b, a->data[i])) return 1; return 0; }
sp_bool sp_poly_intersect_p(sp_RbVal a, sp_RbVal b) {
  sp_PolyArray *pb = sp_poly_to_poly_array(b); SP_GC_ROOT(pb);
  sp_int na = sp_poly_arr_len(a);
  for (sp_int i = 0; i < na; i++) if (sp_PolyArray_include_eql(pb, sp_poly_arr_get(a, i))) return 1;
  return 0;
}
sp_PolyArray *sp_PolyArray_union(sp_PolyArray *a, sp_PolyArray *b) { return sp_PolyArray_union_eql(a, b); }
sp_PolyArray *sp_PolyArray_difference(sp_PolyArray *a, sp_PolyArray *b) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("-");
  if (SP_UNLIKELY(!b)) sp_raise_cls("TypeError", "no implicit conversion of nil into Array");
  return sp_PolyArray_difference_eql(a, b);
}
sp_PolyArray *sp_PolyArray_compact(sp_PolyArray *a) {
  SP_GC_ROOT(a);
  if (SP_UNLIKELY(!a)) sp_nil_recv("compact");
  sp_int n = a->len, keep = 0;
  for (sp_int i = 0; i < n; i++) if (a->data[i].tag != SP_TAG_NIL) keep++;
  if (keep == 0) return sp_PolyArray_new();
  sp_PolyArray *b = sp_PolyArray_new_cap(keep);
  if (keep == n) {
    memcpy(b->data, a->data, sizeof(sp_RbVal) * (size_t)n);
  } else {
    sp_int w = 0;
    for (sp_int i = 0; i < n; i++) if (a->data[i].tag != SP_TAG_NIL) b->data[w++] = a->data[i];
  }
  b->len = keep;
  sp_gc_wb((void *)b);
  return b;
}
sp_PolyArray *sp_PolyArray_compact_bang(sp_PolyArray *a) {sp_gc_wb((void*)a);  if (SP_UNLIKELY(!a)) sp_nil_recv("compact!"); sp_int w = 0; for (sp_int i = 0; i < a->len; i++) { if (a->data[i].tag != SP_TAG_NIL) a->data[w++] = a->data[i]; } a->len = w; return a; }
SP_NORETURN SP_COLD SP_NOINLINE void sp_poly_recur_raise(int kind, const char *msg) {
  sp_poly_recur_drop_kind(kind);
  sp_raise_cls("ArgumentError", msg);
}
sp_int sp_flatten_level(sp_int n) {
  if ((long long)n > 2147483647LL) sp_raise_cls("RangeError", sp_sprintf("integer %lld too big to convert to 'int'", (long long)n));
  if ((long long)n < -2147483647LL - 1) sp_raise_cls("RangeError", sp_sprintf("integer %lld too small to convert to 'int'", (long long)n));
  return n;
}
sp_PolyArray *sp_PolyArray_flatten_depth(sp_PolyArray *a, sp_int d) {
  SP_GC_ROOT(a);
  sp_PolyArray *b = sp_PolyArray_new(); SP_GC_ROOT(b);
  if (SP_UNLIKELY(!a)) sp_nil_recv("flatten");
  int mark = d < 0 ? sp_poly_recur_push(SP_POLY_RECUR_FLATTEN, a, NULL) : sp_poly_recur_save();
  for (sp_int i = 0; i < a->len; i++) sp_PolyArray_flatten_into_d(b, a->data[i], d);
  sp_poly_recur_pop(mark);
  return b;
}
sp_PolyArray *sp_PolyArray_flatten_bang(sp_PolyArray *a) {sp_gc_wb((void*)a); 
  if (SP_UNLIKELY(!a)) sp_nil_recv("flatten!");
  if (a->frozen) sp_raise_frozen_array_at(a, SP_BUILTIN_POLY_ARRAY);
  SP_GC_ROOT(a);
  sp_PolyArray *f = sp_PolyArray_flatten(a); SP_GC_ROOT(f);
  if (a->frozen) sp_raise_frozen_array_at(a, SP_BUILTIN_POLY_ARRAY);
  if (a->head > 0) { a->len = 0; SP_ARR_REBASE(a); }
  if (f->len > a->cap) sp_PolyArray_grow_to(a, f->len);
  if (f->len > 0) memcpy(a->data, f->data, sizeof(sp_RbVal) * (size_t)f->len);
  a->len = f->len;
  sp_gc_wb((void *)a);
  return a;
}
sp_RbVal sp_poly_str_mod(sp_RbVal a, sp_RbVal b) {
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  sp_PolyArray *ar = (b.tag == SP_TAG_OBJ && sp_poly_is_array_kind(b.cls_id))
                       ? sp_poly_to_poly_array(b) : sp_PolyArray_new();
  SP_GC_ROOT(ar);
  if (!(b.tag == SP_TAG_OBJ && sp_poly_is_array_kind(b.cls_id))) sp_PolyArray_push(ar, b);
  const char *format = sp_rbval_string_bytes(a);
  return sp_box_str_new(sp_str_format_polyarr(format ? format : sp_str_empty, ar));
}
const char *sp_str_format_splat(sp_RbVal a) {
  SP_GC_ROOT_RBVAL(a);
  sp_int n = sp_poly_arr_len(a);
  const char *fmt = n > 0 ? sp_poly_to_s(sp_poly_arr_get(a, 0)) : sp_str_empty;
  SP_GC_ROOT_STR(fmt);
  sp_PolyArray *rest = sp_PolyArray_new(); SP_GC_ROOT(rest);
  for (sp_int i = 1; i < n; i++) sp_PolyArray_push(rest, sp_poly_arr_get(a, i));
  return sp_str_format_polyarr(fmt ? fmt : sp_str_empty, rest);
}
sp_PolyArray *sp_pair_to_poly(sp_RbVal el) {
  if (el.tag == SP_TAG_OBJ && el.cls_id == SP_BUILTIN_POLY_ARRAY) return (sp_PolyArray *)el.v.p;
  sp_int n = sp_array_kind_len(el);
  if (n < 0) n = 0;
  sp_PolyArray *r = sp_PolyArray_new();
  SP_GC_ROOT(r);
  for (sp_int j = 0; j < n; j++) sp_PolyArray_push(r, sp_poly_arr_get(el, j));
  return r;
}
sp_PolyArray *sp_PolyArray_assoc(sp_PolyArray *a, sp_RbVal key) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("assoc");
  for (sp_int i = 0; i < a->len; i++) {
    sp_RbVal el = a->data[i];
    if (sp_array_kind_len(el) >= 1 && sp_poly_rb_equal(sp_poly_arr_get(el, 0), key))
      return sp_pair_to_poly(el);
  }
  return NULL;
}
sp_PolyArray *sp_PolyArray_rassoc(sp_PolyArray *a, sp_RbVal val) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("rassoc");
  for (sp_int i = 0; i < a->len; i++) {
    sp_RbVal el = a->data[i];
    if (sp_array_kind_len(el) >= 2 && sp_poly_rb_equal(sp_poly_arr_get(el, 1), val))
      return sp_pair_to_poly(el);
  }
  return NULL;
}
sp_PolyArray *sp_PolyArray_flatten_n(sp_PolyArray *a, sp_int depth) {
  SP_GC_ROOT(a);
  sp_PolyArray *b = sp_PolyArray_new();
  SP_GC_ROOT(b);
  if (SP_UNLIKELY(!a)) sp_nil_recv("flatten");
  sp_flatten_level(depth);
  int mark = depth < 0 ? sp_poly_recur_push(SP_POLY_RECUR_FLATTEN, a, NULL) : sp_poly_recur_save();
  for (sp_int i = 0; i < a->len; i++) sp_PolyArray_flatten_into_n(b, a->data[i], depth);
  sp_poly_recur_pop(mark);
  return b;
}
sp_int sp_PolyArray_sum_int(sp_PolyArray *a) { if (SP_UNLIKELY(!a)) sp_nil_recv("sum"); sp_int s = 0; for (sp_int i = 0; i < a->len; i++) { if (a->data[i].tag == SP_TAG_INT) s += a->data[i].v.i; } return s; }
sp_int sp_IntArray_sum_checked(sp_IntArray *a, sp_int seed) {
  sp_int sum;
  if (sp_IntArray_sum_prefix(a, seed, &sum) != a->len)
    sp_raise_cls("RangeError", "integer overflow in +");
  return sum;
}
const char *sp_PolyArray_sum_str(sp_PolyArray *a, const char *init) {
  SP_GC_ROOT(a); SP_GC_ROOT_STR(init);
  if (SP_UNLIKELY(!a)) sp_nil_recv("sum");
  const char *s0 = init ? init : sp_str_empty;
  size_t total = sp_str_byte_len(s0);
  sp_int n = a->len;
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal e = a->data[i];
    if (sp_rbval_is_string(e)) {
      const char *es = sp_rbval_string_bytes(e);
      if (es) {
        size_t el = sp_str_byte_len(es);
        if (el > SIZE_MAX - total) sp_oom_die();
        total += el;
      }
    }
  }
  char *r = sp_str_alloc(total);
  s0 = init ? init : sp_str_empty;
  size_t off = sp_str_byte_len(s0);
  if (off > 0) memcpy(r, s0, off);
  int st = sp_str_is_binary(s0);
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal e = a->data[i];
    if (sp_rbval_is_string(e)) {
      const char *es = sp_rbval_string_bytes(e);
      if (es) {
        size_t el = sp_str_byte_len(es);
        if (el > 0) {
          memcpy(r + off, es, el);
          st = sp_str_enc_step_i(st, r, off, es, el, sp_str_is_binary(es));
          off += el;
        }
      }
    }
  }
  if (st == 1) sp_str_mark_binary(r);
  return r;
}
sp_PolyArray *sp_PolyArray_sum_concat(sp_PolyArray *a, sp_RbVal init) {
  SP_GC_ROOT(a);
  sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
  sp_PolyArray_flatten_into_n(r, init, 1);
  if (SP_UNLIKELY(!a)) sp_nil_recv("sum");
  for (sp_int i = 0; i < a->len; i++) sp_PolyArray_flatten_into_n(r, a->data[i], 1);
  return r;
}
sp_PolyArray *sp_PolyArray_from_int_array(sp_IntArray *a) {
  if (!a) return sp_PolyArray_new();
  SP_GC_ROOT(a);
  sp_PolyArray *p = a->len > 0 ? sp_PolyArray_new_cap(a->len) : sp_PolyArray_new();
  sp_int n = a->len;
  while (SP_UNLIKELY(p->cap < n)) sp_PolyArray_grow_to(p, n);
  if (SP_UNLIKELY(a->nilbits)) {
    for (sp_int i = 0; i < n; i++) p->data[i] = sp_IntArray_box_elem(a, i);
  } else {
    const sp_int *d = a->data + a->start;
    for (sp_int i = 0; i < n; i++) p->data[i] = sp_box_int(d[i]);
  }
  p->len = n;
  p->frozen = a->frozen;
  return p;
}
sp_PolyArray *sp_PolyArray_from_str_array(sp_StrArray *a) {
  if (!a) return sp_PolyArray_new();
  SP_GC_ROOT(a);
  sp_PolyArray *p = a->len > 0 ? sp_PolyArray_new_cap(a->len) : sp_PolyArray_new();
  sp_int n = a->len;
  while (SP_UNLIKELY(p->cap < n)) sp_PolyArray_grow_to(p, n);
  for (sp_int i = 0; i < n; i++) p->data[i] = SP_SEBOX(a->data[i]);
  p->len = n;
  p->frozen = a->frozen;
  return p;
}
SP_NORETURN void sp_scan_bad_pattern(sp_RbVal pat) {
  const char *n = pat.tag == SP_TAG_NIL ? "nil" : pat.tag == SP_TAG_BOOL ? (pat.v.b ? "true" : "false")
                : sp_poly_class_name(pat);
  sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Regexp)", n));
}
/* The caller holds all arguments, evaluated in order. Only candidates up
   to the first match convert. A to_str may replace the receiver's buffer,
   so read its bytes after the conversion, on every turn. */
sp_bool sp_poly_str_affix(sp_RbVal recv, sp_bool prefix, sp_int n, const sp_RbVal *args) {
  if (!sp_rbval_is_string(recv) && recv.tag != SP_TAG_SYM)
    sp_raise_nomethod(sp_nomethod_msg(prefix ? "start_with?" : "end_with?", recv));
  SP_GC_ROOT_RBVAL(recv);
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal arg = args[i];
    int regexp = prefix && arg.tag == SP_TAG_OBJ && arg.cls_id == SP_BUILTIN_REGEX;
    const char *part = NULL;
    if (!regexp) {
      part = sp_strface_b_box(arg);
      if (!part) part = sp_poly_arg_str_chk(arg);
    }
    SP_GC_ROOT_STR(part);
    const char *s = recv.tag == SP_TAG_SYM ? sp_sym_to_s((sp_sym)recv.v.i) : sp_rbval_string_bytes(recv);
    if (regexp ? sp_re_start_with((mrb_regexp_pattern *)arg.v.p, s)
               : prefix ? sp_str_start_with(s, part) : sp_str_end_with(s, part)) return TRUE;
  }
  return FALSE;
}
sp_bool sp_str_start_with_boxed(const char *s, sp_RbVal pat) {
  if (pat.tag == SP_TAG_OBJ && pat.cls_id == SP_BUILTIN_REGEX)
    return sp_re_start_with((mrb_regexp_pattern *)pat.v.p, s);
  return sp_str_start_with(s, sp_poly_arg_str_chk(pat));
}
sp_StrArray *sp_scan_boxed(const char *s, sp_RbVal pat) {
  if (pat.tag == SP_TAG_OBJ && pat.cls_id >= 0) { SP_GC_ROOT_STR(s); pat = sp_poly_pattern_conv(pat); }
  if (pat.tag == SP_TAG_OBJ && pat.cls_id == SP_BUILTIN_REGEX)
    return sp_re_scan((mrb_regexp_pattern *)pat.v.p, s);
  if (sp_rbval_is_string(pat)) return sp_str_scan(s, sp_poly_to_s(pat));
  sp_scan_bad_pattern(pat);
}
sp_PolyArray *sp_scan_boxed_poly(const char *s, sp_RbVal pat) {
  if (pat.tag == SP_TAG_OBJ && pat.cls_id >= 0) { SP_GC_ROOT_STR(s); pat = sp_poly_pattern_conv(pat); }
  if (pat.tag == SP_TAG_OBJ && pat.cls_id == SP_BUILTIN_REGEX)
    return sp_re_scan_poly((mrb_regexp_pattern *)pat.v.p, s);
  if (sp_rbval_is_string(pat)) {
    sp_StrArray *r = sp_str_scan(s, sp_poly_to_s(pat)); SP_GC_ROOT(r);
    return sp_PolyArray_from_str_array(r);
  }
  sp_scan_bad_pattern(pat);
}
sp_PolyArray *sp_PolyArray_from_float_array(sp_FloatArray *a) {
  if (!a) return sp_PolyArray_new();
  SP_GC_ROOT(a);
  sp_PolyArray *p = a->len > 0 ? sp_PolyArray_new_cap(a->len) : sp_PolyArray_new();
  sp_int n = a->len;
  while (SP_UNLIKELY(p->cap < n)) sp_PolyArray_grow_to(p, n);
  if (SP_UNLIKELY(a->nilbits)) {
    for (sp_int i = 0; i < n; i++) p->data[i] = sp_FloatArray_box_elem(a, i);
  } else {
    const sp_float *d = a->data;
    for (sp_int i = 0; i < n; i++) p->data[i] = sp_box_float(d[i]);
  }
  p->len = n;
  p->frozen = a->frozen;
  return p;
}
sp_StrArray *sp_StrArray_from_poly_array(sp_PolyArray *a) {
  if (!a) return sp_StrArray_new();
  SP_GC_ROOT(a);
  sp_StrArray *r = a->len > 0 ? sp_poly_str_arr_new_cap(a->len) : sp_StrArray_new();
  SP_GC_ROOT(r);
  for (sp_int i = 0; i < a->len; i++) sp_StrArray_push_e(r, sp_String_new_shared(sp_poly_to_s(a->data[i])));
  return r;
}
sp_IntArray *sp_IntArray_from_poly_array(sp_PolyArray *a) {
  if (!a) return sp_IntArray_new();
  SP_GC_ROOT(a);
  sp_IntArray *r = a->len > 0 ? sp_IntArray_new_cap(a->len) : sp_IntArray_new();
  SP_GC_ROOT(r);
  for (sp_int i = 0; i < a->len; i++) sp_IntArray_push_o(r, sp_unbox_oint(a->data[i]));
  return r;
}
sp_FloatArray *sp_FloatArray_from_poly_array(sp_PolyArray *a) {
  if (!a) return sp_FloatArray_new();
  SP_GC_ROOT(a);
  sp_FloatArray *r = a->len > 0 ? sp_FloatArray_new_cap(a->len) : sp_FloatArray_new();
  SP_GC_ROOT(r);
  for (sp_int i = 0; i < a->len; i++) sp_FloatArray_push_o(r, sp_unbox_ofloat(a->data[i]));
  return r;
}
void sp_PolyArray_reverse_bang(sp_PolyArray *a) {sp_gc_wb((void*)a);  if (SP_UNLIKELY(!a)) sp_nil_recv("reverse!");if (a->frozen) {sp_raise_frozen_array_at(a, SP_BUILTIN_POLY_ARRAY);return;} for (sp_int i = 0, j = a->len - 1; i < j; i++, j--) { sp_RbVal t = a->data[i]; a->data[i] = a->data[j]; a->data[j] = t; } }
void sp_PolyArray_shuffle_bang(sp_PolyArray *a) {sp_gc_wb((void*)a);  if (SP_UNLIKELY(!a)) sp_nil_recv("shuffle!");if (a->frozen) {sp_raise_frozen_array_at(a, SP_BUILTIN_POLY_ARRAY);return;} for (sp_int i = a->len - 1; i > 0; i--) { sp_int j = sp_krand_below(i + 1); sp_RbVal t = a->data[i]; a->data[i] = a->data[j]; a->data[j] = t; } }
sp_RbVal sp_poly_reverse(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id)) {
    SP_GC_ROOT_RBVAL(v);
    sp_PolyArray *r = sp_PolyArray_dup(sp_poly_to_poly_array(v));
    sp_PolyArray_reverse_bang(r);
    return sp_box_poly_array(r);
  }
  return sp_box_str_new(sp_str_reverse(sp_poly_recv_s(v, "reverse")));
}
sp_PolyArray *sp_PolyArray_shuffle(sp_PolyArray *a) { if (SP_UNLIKELY(!a)) sp_nil_recv("shuffle"); sp_PolyArray *b = sp_PolyArray_dup(a); sp_PolyArray_shuffle_bang(b); return b; }
sp_int sp_poly_order_cmp(sp_RbVal a, sp_RbVal b, sp_bool *ok) {
  sp_poly_bsub_ran = 0;
  sp_int r = sp_poly_cmp(a, b, ok);
  /* (not when a Time or Array subclass's own <=> gave nil) */
  if (!*ok && !sp_poly_bsub_ran) r = sp_poly_cmp_int_arrays(a, b, ok);
  if (!*ok && a.tag == SP_TAG_NIL && b.tag == SP_TAG_NIL) { *ok = TRUE; r = 0; }
  /* a Complex orders by its <=>, which sp_poly_cmp leaves to the operator */
  if (!*ok && sp_poly_complex_cmp_p(a, b)) {
    sp_oint o = sp_poly_complex_cmp(a, b);
    if (!o.nil) { *ok = TRUE; r = o.v; }
  }
  return r;
}
int _sp_poly_cmp_rec(const void *pa, const void *pb, sp_sort_ctx *x) {
  if (x->incomparable) return 0;
  sp_bool ok = FALSE;
  sp_int r = sp_poly_order_cmp(*(const sp_RbVal *)pa, *(const sp_RbVal *)pb, &ok);
  if (!ok) { x->incomparable = 1; x->a = *(const sp_RbVal *)pa; x->b = *(const sp_RbVal *)pb; return 0; }
  /* the sign only: a <=> answer of 2**32 must not turn into 0 as an int */
  return (r > 0) - (r < 0);
}
sp_PolyArray *sp_PolyArray_sort(sp_PolyArray *a) { if (SP_UNLIKELY(!a)) sp_nil_recv("sort"); sp_PolyArray *b = sp_PolyArray_dup(a); sp_PolyArray_sort_bang(b); return b; }
sp_int sp_nmin_cmp(sp_RbVal a, sp_RbVal b, int rev) {
  sp_bool ok = FALSE;
  sp_int r = sp_poly_order_cmp(a, b, &ok);
  if (!ok) sp_raise_cls("ArgumentError", sp_sprintf("comparison of %s with %s failed", sp_poly_class_name(a), sp_cmperr_desc(b)));
  r = r < 0 ? -1 : r > 0;
  return rev ? -r : r;
}
sp_PolyArray *sp_ptr_array_box(sp_PtrArray *a, int cls_id, int dyn) {
  if (!a || a->len <= 0) return sp_PolyArray_new();
  SP_GC_ROOT(a);
  sp_PolyArray *p = sp_PolyArray_new_cap(a->len);
  sp_int n = a->len;
  while (SP_UNLIKELY(p->cap < n)) sp_PolyArray_grow_to(p, n);
  for (sp_int i = 0; i < n; i++)
    p->data[i] = dyn ? sp_box_nullable_obj_dyn(a->data[i], cls_id) : sp_box_nullable_obj(a->data[i], cls_id);
  p->len = n;
  return p;
}
void sp_PtrArray_sort_obj_bang(sp_PtrArray *a, int cls_id, int dyn) {sp_gc_wb((void*)a); 
  if (SP_UNLIKELY(!a)) sp_nil_recv("sort!");
  if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_PTR_ARRAY); return; }
  SP_GC_ROOT(a);
  sp_PolyArray *p = sp_ptr_array_box(a, cls_id, dyn);
  SP_GC_ROOT(p);   /* box's own root is popped on its return; sort_bang runs the user <=> (allocates) */
  sp_PolyArray_sort_bang(p);
  /* (the receiver becomes the sorted copy, as CRuby's: a `<=>` that grew,
     shrank or froze it meanwhile changes neither the copy's length nor what
     is read from it) */
  if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_PTR_ARRAY); return; }
  sp_int n = p->len;
  while (SP_UNLIKELY(a->cap < n)) sp_PtrArray_push_grow(a);
  for (sp_int i = 0; i < n; i++) a->data[i] = p->data[i].v.p;
  a->len = n;
}
sp_int sp_PtrArray_index_obj(sp_PtrArray *a, sp_RbVal v, int cls_id, int dyn, const char *name) {
  if (SP_UNLIKELY(!a)) sp_nil_recv(name);
  SP_GC_ROOT(a); SP_GC_ROOT_RBVAL(v);
  for (sp_int i = 0; i < a->len; i++)
    if (sp_poly_rb_equal(dyn ? sp_box_nullable_obj_dyn(a->data[i], cls_id) : sp_box_nullable_obj(a->data[i], cls_id), v)) return i;
  return -1;
}
sp_int sp_PtrArray_count_obj(sp_PtrArray *a, sp_RbVal v, int cls_id, int dyn) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("count");
  SP_GC_ROOT(a); SP_GC_ROOT_RBVAL(v);
  sp_int n = 0;
  for (sp_int i = 0; i < a->len; i++)
    if (sp_poly_rb_equal(dyn ? sp_box_nullable_obj_dyn(a->data[i], cls_id) : sp_box_nullable_obj(a->data[i], cls_id), v)) n++;
  return n;
}
static int _sp_poly_first_cmp(const void *pa, const void *pb, sp_sort_ctx *x) {
  (void)x;
  sp_bool ok = FALSE;
  sp_int r = sp_poly_cmp(sp_poly_arr_get(*(const sp_RbVal *)pa, 0),
                          sp_poly_arr_get(*(const sp_RbVal *)pb, 0), &ok);
  return ok ? (r < 0 ? -1 : (r > 0 ? 1 : 0)) : 0;
}
sp_PolyArray *sp_PolyArray_sort_by_first(sp_PolyArray *a) {
  SP_GC_ROOT(a);
  sp_PolyArray *b = sp_PolyArray_dup(a); SP_GC_ROOT(b);
  if (b && b->len > 1) { sp_sort_ctx x = { 0, sp_box_nil(), sp_box_nil() }; _sp_poly_msort(b, _sp_poly_first_cmp, &x); }
  if (!b || b->len <= 0) return sp_PolyArray_new();
  sp_PolyArray *r = sp_PolyArray_new_cap(b->len); SP_GC_ROOT(r);
  sp_int n = b->len;
  while (SP_UNLIKELY(r->cap < n)) sp_PolyArray_grow_to(r, n);
  for (sp_int i = 0; i < n; i++) r->data[i] = sp_poly_arr_get(b->data[i], 1);
  r->len = n;
  return r;
}
sp_PolyArray *sp_PolyArray_by_keys_ck(sp_PolyArray *elems, sp_PolyArray *keys) {
  SP_GC_ROOT(elems); SP_GC_ROOT(keys);
  sp_int n = elems->len;
  if (n <= 0) return sp_PolyArray_new();
  sp_IntArray *idx = sp_IntArray_new_cap(n); SP_GC_ROOT(idx);
  for (sp_int i = 0; i < n; i++) idx->data[i] = i;
  idx->len = n;
  sp_sort_idx_by_poly_ck(idx->data + idx->start, keys->data, n);
  sp_PolyArray *r = sp_PolyArray_new_cap(n); SP_GC_ROOT(r);
  while (SP_UNLIKELY(r->cap < n)) sp_PolyArray_grow_to(r, n);
  const sp_int *id = idx->data + idx->start;
  sp_int elen = elems->len;
  for (sp_int i = 0; i < n; i++) {
    sp_int j = id[i];
    r->data[i] = (j >= 0 && j < elen) ? elems->data[j] : sp_box_nil();
  }
  r->len = n;
  return r;
}
sp_RbVal sp_PolyArray_uniq_bangq(sp_PolyArray *a) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("uniq!");
  sp_int n = a->len;
  sp_PolyArray_uniq_eql_bang(a);
  return a->len != n ? sp_box_poly_array(a) : sp_box_nil();
}
sp_RbVal sp_PolyArray_compact_bangq(sp_PolyArray *a) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("compact!");
  sp_int n = a->len;
  sp_PolyArray_compact_bang(a);
  return a->len != n ? sp_box_poly_array(a) : sp_box_nil();
}
sp_RbVal sp_PolyArray_flatten_bangq(sp_PolyArray *a) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("flatten!");
  int ch = 0;
  for (sp_int i = 0; i < a->len && !ch; i++)
    if (a->data[i].tag == SP_TAG_OBJ && sp_poly_is_array_kind(a->data[i].cls_id)) ch = 1;
  if (!ch) return sp_box_nil();
  sp_PolyArray_flatten_bang(a);
  return sp_box_poly_array(a);
}
sp_RbVal sp_IntArray_uniq_bangq(sp_IntArray *a) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("uniq!");
  sp_int n = a->len;
  sp_IntArray_uniq_bang(a);
  return a->len != n ? sp_box_int_array(a) : sp_box_nil();
}
sp_RbVal sp_FloatArray_uniq_bangq(sp_FloatArray *a) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("uniq!");
  sp_int n = a->len;
  sp_FloatArray_uniq_bang(a);
  return a->len != n ? sp_box_float_array(a) : sp_box_nil();
}
void sp_PolyArray_uniq_bang(sp_PolyArray*a){sp_gc_wb((void*)a); if (SP_UNLIKELY(!a)) sp_nil_recv("uniq!");if (a->frozen) {sp_raise_frozen_array_at(a, SP_BUILTIN_POLY_ARRAY);return;}
  sp_int w=0;
  for(sp_int i=0;i<a->len;i++){
    sp_RbVal v=a->data[i];
    int dup=0;
    for(sp_int j=0;j<w&&!dup;j++)dup=sp_poly_eql(a->data[j],v);
    if(!dup)a->data[w++]=v;
  }
  a->len=w;
}
sp_RbVal sp_PolyArray_sample(sp_PolyArray *a) { if (a->len <= 0) return sp_box_nil(); return a->data[sp_krand_below(a->len)]; }
const char*sp_ObjPtrArray_inspect(sp_PtrArray*a,int cls){SP_GC_ROOT(a);sp_String*s=sp_String_new("[");SP_GC_ROOT(s);for(sp_int i=0;i<a->len;i++){if(i>0)sp_String_append(s,", ");void*e=a->data[i];sp_String_append(s,sp_poly_inspect(cls>=0?sp_box_nullable_obj(e,cls):sp_box_nullable_obj_dyn(e,0)));}sp_String_append(s,"]");return sp_str_dup(s->data);}
const char*sp_PolyArrayPtrArray_inspect(sp_PtrArray*a){SP_GC_ROOT(a);sp_String*s=sp_String_new("[");SP_GC_ROOT(s);for(sp_int i=0;i<a->len;i++){if(i>0)sp_String_append(s,", ");sp_String_append(s,sp_PolyArray_inspect((sp_PolyArray*)a->data[i]));}sp_String_append(s,"]");return sp_str_dup(s->data);}
struct sp_key_insp { sp_RbVal key; const char *text; };
static void sp_key_insp_run(void *p) {
  struct sp_key_insp *k = (struct sp_key_insp *)p;
  k->text = sp_poly_inspect(k->key);
}
SP_NORETURN void sp_raise_key_not_found_at(const sp_raise_site_t *site, sp_RbVal key) {
  /* The caller staged the receiver; a raise inside the key's inspect clears it. */
  sp_RbVal recv = sp_pending_exc_recv;
  int has_recv = sp_pending_exc_flags & 1;
  SP_GC_ROOT_RBVAL(key);
  SP_GC_ROOT_RBVAL(recv);
  struct sp_key_insp k = { key, NULL };
  const char *ins;
  if (key.tag != SP_TAG_OBJ || !key.v.p) ins = sp_poly_inspect(key);
  else if (!sp_exc_protect(sp_key_insp_run, &k)) ins = k.text;
  else ins = sp_sprintf("#<%s:0x%016llx>", sp_poly_class_name(key), (unsigned long long)(uintptr_t)key.v.p);
  SP_GC_ROOT_STR(ins);
  if (has_recv) sp_exc_stage_recv(recv);
  sp_exc_stage_key(key);
  const char *text = sp_sprintf("key not found: %s", ins);
  sp_raise_site = site;
  sp_raise_cls("KeyError", text);
}
SP_NORETURN void sp_raise_key_not_found(sp_RbVal key) { sp_raise_key_not_found_at(NULL, key); }
sp_PolyArray *sp_typed_to_poly_unheld(void *tp, int kind) {
  SP_GC_ROOT(tp);
  return sp_typed_to_poly(tp, kind);
}
sp_bool sp_PolyArray_eq_typed(sp_PolyArray *pa, void *tp, int kind) {
  if (!pa || !tp) return FALSE;
  SP_GC_ROOT(pa); SP_GC_ROOT(tp);  /* sp_typed_to_poly allocates */
  /* An element's own == allocates. The slot holds the boxed copy from here,
     and the copy holds the Strings of a source nothing else holds. */
  tp = sp_typed_to_poly(tp, kind);
  return sp_PolyArray_eq(pa, (sp_PolyArray *)tp);
}
sp_bool sp_PolyArray_include(sp_PolyArray *a, sp_RbVal v) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("include?");
  for (sp_int i = 0; i < a->len; i++) {
    if (sp_poly_rb_equal(a->data[i], v)) return TRUE;
  }
  return FALSE;
}
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC visibility pop
#endif
/* Evicted ORange / Enumerator / boxed-collection cold helpers from spinel_rt.h. */
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC visibility push(hidden)
#endif
sp_Enumerator *sp_enum_with_gsub(sp_Enumerator *e, sp_RbVal src, sp_RbVal pat, const char *meth) {
  SP_GC_ROOT(e); SP_GC_ROOT_RBVAL(src); SP_GC_ROOT_RBVAL(pat); SP_GC_ROOT_STR(meth);
  sp_enum_with_src(e, src, meth);
  sp_gc_wb((void *)e);
  e->sub_pat = pat;
  return e;
}
sp_Enumerator *sp_poly_bsearch_enum(sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  sp_PolyArray *items = sp_enum_items_from(v); SP_GC_ROOT(items);
  sp_Enumerator *e = sp_Enumerator_new_from_items(items); SP_GC_ROOT(e);
  sp_enum_with_src(e, v, SPL("bsearch"));
  e->is_bsearch = TRUE; e->bsearch_lo = 0; e->bsearch_hi = items->len - 1;
  e->bsearch_mid = -1; e->bsearch_result = sp_box_nil();
  return e;
}
int sp_range_end_cmp(sp_range_end_t a, sp_range_end_t b) {
  if (!a.flt && !b.flt) return (a.i > b.i) - (a.i < b.i);
  if (a.flt && b.flt) return (a.f > b.f) - (a.f < b.f);
  /* an Integer against a Float exactly (#7505); a NaN orders as equal, as
     the double comparison answered */
  int c = a.flt ? -sp_int_flt_cmp(b.i, a.f) : sp_int_flt_cmp(a.i, b.f);
  return c == 2 || c == -2 ? 0 : c;
}
int sp_range_empty_region(sp_range_end_t b, sp_range_end_t e, int excl) {
  if (b.nil || e.nil) return 0;
  int c = sp_range_end_cmp(b, e);
  return c > 0 || (c == 0 && excl);
}
int sp_srange_end_cmp(sp_srange_end_t a, sp_srange_end_t b) {
  if (a.nil || b.nil) return a.nil && b.nil ? 0 : 2;
  if (a.num != b.num) return 2;
  if (a.num) return sp_range_end_cmp(a.n, b.n);
  int c = sp_str_cmp_bytes(a.s, b.s);
  return (c > 0) - (c < 0);
}
int sp_srange_empty_region(sp_srange_end_t b, sp_srange_end_t e, int excl) {
  if (b.nil || e.nil) return 0;
  int c = sp_srange_end_cmp(b, e);
  if (c == 2) return 1;
  return excl ? c >= 0 : c > 0;
}
int sp_orange_le(sp_RbVal a, sp_RbVal b, int strict) {
  sp_bool ok = FALSE; sp_int c = sp_poly_cmp(a, b, &ok);
  return ok && (strict ? c < 0 : c <= 0);
}
sp_RbVal sp_orange_walk_start(const sp_ObjRange *r) {
  SP_GC_ROOT(r);
  if (r->first.tag == SP_TAG_NIL) sp_raise_cls("TypeError", "can't iterate from NilClass");
  sp_bool ok = FALSE;
  if (sp_obj_succ_hook && r->first.tag == SP_TAG_OBJ && r->first.cls_id >= 0) sp_obj_succ_hook(r->first, 1, &ok);
  if (!ok) sp_raise_cls("TypeError", sp_sprintf("can't iterate from %s", sp_poly_class_name(r->first)));
  return r->first;
}
sp_RbVal sp_orange_walker(const sp_ObjRange *r) {
  SP_GC_ROOT(r);
  sp_RbVal v = sp_orange_walk_start(r); SP_GC_ROOT_RBVAL(v);
  sp_ObjRange *w = sp_orange_new(r->first, r->last, r->excl); SP_GC_ROOT(w);
  sp_PolyArray *buf = sp_PolyArray_new();
  sp_gc_wb((void *)w); w->wbuf = buf; w->wcur = v;
  return sp_box_obj(w, SP_BUILTIN_OBJ_RANGE);
}
sp_RbVal sp_orange_walk_at(sp_ObjRange *w, sp_int i) {
  if (i + 1 > w->wnext) w->wnext = i + 1;
  return i >= 0 && i < w->wbuf->len ? w->wbuf->data[i] : sp_box_nil();
}
sp_PolyArray *sp_orange_first_n(const sp_ObjRange *r, sp_int n) {
  if (n < 0) sp_raise_cls("ArgumentError", "negative array size (or size too big)");
  return sp_orange_walk_n(r, n, 1);
}
sp_PolyArray *sp_orange_take(const sp_ObjRange *r, sp_int n) {
  if (n < 0) sp_raise_cls("ArgumentError", "attempt to take negative size");
  return sp_orange_walk_n(r, n, 0);
}
sp_ObjRange *sp_orange_new_typed(sp_RbVal f, sp_RbVal l, sp_int x) {
  if (f.tag != SP_TAG_NIL && l.tag != SP_TAG_NIL) {
    sp_bool ok = FALSE; sp_poly_cmp(f, l, &ok);
    if (!ok) sp_raise_cls("ArgumentError", "bad value for range");
  }
  return sp_orange_new(f, l, x);
}
sp_bool sp_orange_eq(const sp_ObjRange *a, const sp_ObjRange *b) {
  if (!a || !b) return a == b;
  SP_GC_ROOT(a); SP_GC_ROOT(b);
  return a->excl == b->excl && sp_poly_eq(a->first, b->first) && sp_poly_eq(a->last, b->last);
}
sp_int sp_orange_hash(const sp_ObjRange *r) {
  SP_GC_ROOT(r);   /* an end's #hash may allocate, and r may be a temporary */
  uint64_t h = r->excl ? 0x5bd1e995u : 0x1b873593u;
  /* each end by its own #hash, as an Array's elements hash */
  h = h * 31 + (uint64_t)sp_rbval_hash_member(r->first);
  return (sp_int)(h * 31 + (uint64_t)sp_rbval_hash_member(r->last));
}
sp_bool sp_orange_case_eq(const sp_ObjRange *r, sp_RbVal v) {
  if (!r) return v.tag == SP_TAG_NIL;
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_OBJ_RANGE) return FALSE;
  return sp_orange_cover(r, v);
}
int sp_orange_end_linear(sp_RbVal v) {
  if (v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT || v.tag == SP_TAG_FLT) return 1;
  if (v.tag != SP_TAG_OBJ) return 0;
  if (v.cls_id == SP_BUILTIN_TIME || v.cls_id == SP_BUILTIN_RATIONAL || v.cls_id == SP_BUILTIN_COMPLEX) return 1;
  sp_bool ok = FALSE;
  if (v.cls_id >= 0 && sp_obj_succ_hook) sp_obj_succ_hook(v, 2, &ok);
  return ok;
}
int sp_orange_end_to_int(sp_RbVal v) {
  sp_bool ok = FALSE;
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0 && sp_obj_succ_hook) sp_obj_succ_hook(v, 3, &ok);
  return ok;
}
sp_RbVal sp_orange_min(const sp_ObjRange *r) {
  if (r->first.tag == SP_TAG_NIL) sp_raise_cls("RangeError", "cannot get the minimum of beginless range");
  if (r->last.tag != SP_TAG_NIL && !sp_orange_le(r->first, r->last, (int)r->excl)) return sp_box_nil();
  return r->first;
}
sp_RbVal sp_orange_max(const sp_ObjRange *r) {
  if (r->last.tag == SP_TAG_NIL) sp_raise_cls("RangeError", "cannot get the maximum of endless range");
  if (r->excl) {
    if (r->first.tag == SP_TAG_NIL) sp_raise_cls("RangeError", "cannot get the maximum of beginless range with custom comparison method");
    return sp_PolyArray_max(SP_ORANGE_WALK(r));
  }
  if (r->first.tag != SP_TAG_NIL && !sp_orange_le(r->first, r->last, 0)) return sp_box_nil();
  return r->last;
}
int sp_orange_empty_region(sp_RbVal b, sp_RbVal e, int excl) {
  if (b.tag == SP_TAG_NIL || e.tag == SP_TAG_NIL) return 0;
  sp_bool ok = FALSE;
  sp_int c = sp_poly_cmp(b, e, &ok);
  return !ok || c > 0 || (excl && c == 0);
}
int sp_orange_step_cmp(sp_RbVal a, sp_RbVal b) {
  sp_bool ok = FALSE; sp_int c = sp_poly_cmp(a, b, &ok);
  return !ok ? 2 : c < 0 ? -1 : c > 0;
}
sp_RbVal sp_poly_hash_merge_arg(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) sp_raise_cls("TypeError", "no implicit conversion of nil into Hash");
  return sp_kw_splat_conv(v, 0);
}
sp_RbVal sp_poly_kept_result(sp_RbVal orig, sp_PolyArray *kept) {
  if (!(orig.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(orig.cls_id)))
    return sp_box_poly_array(kept);
  SP_GC_ROOT(kept);   /* walked below, across the hash allocation and its growth */
  sp_PolyPolyHash *h = sp_PolyPolyHash_new();
  SP_GC_ROOT(h);
  for (sp_int i = 0; kept && i < kept->len; i++) {
    sp_RbVal pair = kept->data[i];
    sp_PolyPolyHash_set(h, sp_poly_arr_get(pair, 0), sp_poly_arr_get(pair, 1));
  }
  return sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
}
sp_PolyPolyHash *sp_poly_hash_recv(sp_RbVal v, const char *m, int mut) {
  if (mut && v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id) && sp_gc_is_frozen(v.v.p))
    sp_raise_frozen_hash_at(v.v.p, v.cls_id);
  return sp_poly_as_pp_hash(v, m);
}
const char *sp_re_sub_v(mrb_regexp_pattern *pat, const char *str, sp_RbVal r) {
  if (r.tag == SP_TAG_OBJ && r.v.p && sp_poly_is_hash_kind(r.cls_id))
    return sp_re_sub_poly_hash(pat, str, sp_poly_hash_recv(r, "sub", 0));
  return sp_re_sub(pat, str, sp_poly_arg_str_chk(r));
}
const char *sp_re_gsub_v(mrb_regexp_pattern *pat, const char *str, sp_RbVal r) {
  if (r.tag == SP_TAG_OBJ && r.v.p && sp_poly_is_hash_kind(r.cls_id))
    return sp_re_gsub_poly_hash(pat, str, sp_poly_hash_recv(r, "gsub", 0));
  return sp_re_gsub(pat, str, sp_poly_arg_str_chk(r));
}
SP_NORETURN SP_COLD void sp_raise_hash_writeback_kind(sp_RbVal v, const char *what, const char *into) {
  sp_raise_cls("TypeError", sp_sprintf("can't store %s as a %s in a Hash of %s through a boxed receiver",
                                       v.tag == SP_TAG_BIGINT ? "a bignum" : sp_poly_class_name(v), what, into));
}
void sp_hash_wb_want(sp_RbVal v, int tag, int nil_ok, const char *what, const char *into) {
  if (v.tag == tag || (nil_ok && v.tag == SP_TAG_NIL)) return;
  sp_raise_hash_writeback_kind(v, what, into);
}
void sp_hash_wb_want_string(sp_RbVal v, int nil_ok, const char *what, const char *into) {
  if (sp_rbval_is_string(v) || (nil_ok && v.tag == SP_TAG_NIL)) return;
  sp_raise_hash_writeback_kind(v, what, into);
}
sp_RbVal sp_poly_hash_splice(sp_RbVal recv, sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ || !v.v.p || !sp_poly_is_hash_kind(v.cls_id)) return v;
  if (recv.tag == SP_TAG_OBJ && recv.v.p && sp_poly_is_hash_kind(recv.cls_id)) return sp_poly_hash_replace(recv, v, 1);
  return sp_poly_replace(recv, v);
}
sp_PolyArray *sp_poly_sort(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id))
    return sp_PolyArray_sort_pairs(sp_poly_to_a_arr(v));
  return sp_PolyArray_sort(sp_poly_arr_recv(v, "sort"));
}
sp_PolyArray *sp_poly_compact(sp_RbVal v) {
  sp_PolyArray *src = sp_poly_arr_recv(v, "compact");
  SP_GC_ROOT(src);
  return sp_PolyArray_compact(src);
}
sp_PolyArray *sp_poly_flatten_d(sp_RbVal v, sp_int d, int has_d) {
  int hash = v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id);
  if (!hash) sp_poly_ary_chk(v, "flatten", 0);
  sp_PolyArray *src = sp_poly_arr_recv(v, "flatten");
  SP_GC_ROOT(src);
  if (has_d) sp_flatten_level(d);
  if (!has_d && !hash) return sp_PolyArray_flatten(src);
  return sp_PolyArray_flatten_depth(src, has_d ? d : 1);
}
const char *sp_poly_pat_gsub(sp_RbVal pat, const char *s, const char *rep, int once) {
  if (pat.tag == SP_TAG_OBJ && pat.cls_id >= 0) {
    SP_GC_ROOT_STR(s); SP_GC_ROOT_STR(rep);
    pat = sp_poly_pattern_conv(pat);
  }
  if (pat.tag == SP_TAG_OBJ && pat.cls_id == SP_BUILTIN_REGEX && pat.v.p)
    return once ? sp_re_sub((mrb_regexp_pattern *)pat.v.p, s, rep)
                : sp_re_gsub((mrb_regexp_pattern *)pat.v.p, s, rep);
  if (sp_rbval_is_string(pat)) {
    const char *ps = sp_poly_recv_s(pat, once ? "sub" : "gsub");
    return once ? sp_str_sub(s, ps, rep) : sp_str_gsub(s, ps, rep);
  }
  sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Regexp)", sp_poly_class_name(pat)));
  return s;
}
const char *sp_poly_pat_gsub_v(sp_RbVal pat, const char *s, sp_RbVal r, int once) {
  SP_GC_ROOT_STR(s); SP_GC_ROOT_RBVAL(r); SP_GC_ROOT_RBVAL(pat);
  if (pat.tag == SP_TAG_OBJ && pat.cls_id >= 0) pat = sp_poly_pattern_conv(pat);
  mrb_regexp_pattern *re = NULL;
  if (pat.tag == SP_TAG_OBJ && pat.cls_id == SP_BUILTIN_REGEX && pat.v.p) re = (mrb_regexp_pattern *)pat.v.p;
  else if (sp_rbval_is_string(pat)) {
    const char *es = sp_re_escape(sp_poly_recv_s(pat, once ? "sub" : "gsub"));
    re = re_compile(es, (int64_t)sp_str_byte_len(es), 0);
  }
  else sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Regexp)", sp_poly_class_name(pat)));
  return once ? sp_re_sub_v(re, s, r) : sp_re_gsub_v(re, s, r);
}
int64_t sp_time_unit_nsec(sp_RbVal u) {
  if (u.tag == SP_TAG_SYM && sp_sym_name_fn) {
    const char *n = sp_sym_name_fn((sp_sym)u.v.i);
    if (n && !strcmp(n, "millisecond")) return 1000000;
    if (n && (!strcmp(n, "usec") || !strcmp(n, "microsecond"))) return 1000;
    if (n && (!strcmp(n, "nsec") || !strcmp(n, "nanosecond"))) return 1;
  }
  sp_raise_cls("ArgumentError", sp_sprintf("unexpected unit: %s", sp_poly_to_s(u)));
  return 0;
}
sp_PolyArray *sp_poly_uniq(sp_RbVal v) {
  sp_PolyArray *src = sp_poly_arr_recv(v, "uniq");
  SP_GC_ROOT(src);
  return sp_PolyArray_uniq(src);
}
void sp_enum_raise_gen(sp_Fiber *f) {
  sp_enum_raise_cap *cap = (sp_enum_raise_cap *)f->user_data;
  sp_raise_cls(cap->cls, cap->msg);
}
sp_Enumerator *sp_enum_raise_lazy(const char *cls, const char *msg) {
  sp_enum_raise_cap *cap = (sp_enum_raise_cap *)sp_gc_alloc(sizeof *cap, NULL, NULL);
  SP_GC_ROOT(cap);
  cap->cls = cls; cap->msg = msg;
  return sp_Enumerator_new_gen(sp_enum_raise_gen, cap, sp_box_nil());
}
void sp_enum_cmp_raise_gen(sp_Fiber *f) {
  sp_enum_cmp_raise_cap *cap = (sp_enum_cmp_raise_cap *)f->user_data;
  sp_raise_cls("ArgumentError", sp_sprintf("comparison of Integer with %s failed", sp_poly_cmp_err_repr(cap->lim)));
}
sp_Enumerator *sp_enum_int_cmp_raise_lazy(sp_RbVal lim) {
  SP_GC_ROOT_RBVAL(lim);
  sp_enum_cmp_raise_cap *cap = (sp_enum_cmp_raise_cap *)sp_gc_alloc(sizeof *cap, NULL, sp_enum_cmp_raise_scan);
  SP_GC_ROOT(cap);
  cap->lim = lim;
  return sp_Enumerator_new_gen(sp_enum_cmp_raise_gen, cap, sp_box_nil());
}
void sp_endless_range_gen(sp_Fiber *f) {
  sp_endless_range_cap *cap = (sp_endless_range_cap *)f->user_data;
  /* a step past 2**63 - 1 goes on into Bignums, as CRuby's walk and the
     arithmetic sequence of an endless step (sp_aseq) do, where the plain
     add wrapped to -2**63. (The generator runs in the runtime's own
     translation unit, which knows no overflow mode.) */
  sp_RbVal v = sp_box_int(cap->first);
  SP_GC_ROOT_RBVAL(v);
  for (;;) {
    sp_int n;
    sp_Fiber_yield(v);
    if (v.tag == SP_TAG_INT && !__builtin_add_overflow(v.v.i, cap->step, &n)) v = sp_box_int(n);
    else v = sp_box_bigint(sp_bigint_add(v.tag == SP_TAG_INT ? sp_bigint_new_int((int64_t)v.v.i) : (sp_Bigint *)v.v.p,
                                         sp_bigint_new_int((int64_t)cap->step)));
  }
}
void sp_long_range_gen(sp_Fiber *f) {
  sp_long_range_cap *cap = (sp_long_range_cap *)f->user_data;
  for (sp_int v = cap->from;; v += cap->down ? -1 : 1) {
    sp_Fiber_yield(sp_box_int(v));
    if (v == cap->to) break;
  }
}
void sp_endless_fstep_gen(sp_Fiber *f) {
  sp_endless_fstep_cap *cap = (sp_endless_fstep_cap *)f->user_data;
  for (sp_int i = 0;; i++) sp_Fiber_yield(sp_box_float(cap->first + (sp_float)i * cap->step));
}
sp_RbVal sp_range_endless_step_v(sp_RbVal first, sp_RbVal step) {
  return sp_box_obj(sp_range_endless_step(first, step), SP_BUILTIN_ENUMERATOR);
}
sp_RbVal sp_poly_range_endless_step(sp_RbVal v, sp_RbVal step) {
  if (v.cls_id == SP_BUILTIN_RANGE) return sp_range_endless_step_v(sp_box_int(((sp_Range *)v.v.p)->first), step);
  return sp_range_endless_step_v(sp_box_float(((sp_FloatRange *)v.v.p)->first), step);
}
void sp_srange_step_fixnum_chk(sp_int n, int sym) {
#if INTPTR_MAX > 0x7fffffff
  if (n > (sp_int)0x3fffffffffffffffLL || n < -(sp_int)0x4000000000000000LL) {
    if (sym) sp_raise_cls("NoMethodError", "undefined method '+' for an instance of Symbol");
    sp_raise_cls("TypeError", "no implicit conversion of Integer into String");
  }
#else
  (void)n; (void)sym;
#endif
}
void sp_srange_float_step_gen(sp_Fiber *f) {
  (void)f;
  sp_raise_cls("TypeError", "no implicit conversion of Float into String");
}
void sp_srange_sym_float_step_gen(sp_Fiber *f) {
  (void)f;
  sp_raise_cls("NoMethodError", "undefined method '+' for an instance of Symbol");
}
void sp_srange_sym_begin_step_gen(sp_Fiber *f) {
  sp_sym *cap = (sp_sym *)f->user_data;
  sp_Fiber_yield(sp_box_sym(*cap));
  sp_raise_cls("NoMethodError", "undefined method '+' for an instance of Symbol");
}
sp_RbVal sp_poly_srange_pct(sp_RbVal a, sp_RbVal b) {
  return sp_box_obj(sp_srange_step_enum(a, b, SPL("%")), SP_BUILTIN_ENUMERATOR);
}
sp_PolyArray *sp_enum_hash_side(sp_RbVal h, int keyside) {
  sp_int n = sp_poly_length(h);
  sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal pair = sp_poly_each_elem(h, i); SP_GC_ROOT_RBVAL(pair);
    sp_PolyArray_push(r, sp_poly_arr_get(pair, keyside ? 0 : 1));
  }
  return r;
}
sp_Enumerator *sp_poly_enum_for_each(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.v.p) {
    if (v.cls_id == SP_BUILTIN_ENUMERATOR) return (sp_Enumerator *)v.v.p;
    if (sp_poly_is_array_kind(v.cls_id) || sp_poly_is_hash_kind(v.cls_id) ||
        v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_STR_RANGE || v.cls_id == SP_BUILTIN_OBJ_RANGE)
      return sp_Enumerator_new_from(v);
  }
  sp_raise_cls("NoMethodError", sp_nomethod_msg("each", v));
  return NULL;
}
sp_Enumerator *sp_poly_blockless_enum(sp_RbVal v, const char *m, sp_bool hash_filter) {
  if (v.tag != SP_TAG_OBJ || !v.v.p || v.cls_id == SP_BUILTIN_STRBUF)
    sp_raise_cls("NoMethodError", sp_nomethod_msg(m, v));
  /* a user object with no #each answers the NoMethodError of the call (it
     enumerated as an empty one); one with an #each is walked once, here */
  if (v.cls_id >= 0) return sp_Enumerator_new_from(sp_box_poly_array(sp_poly_to_a_arr_as(v, m, 0)));
  if (hash_filter && sp_poly_is_hash_kind(v.cls_id)) return sp_enum_pairs_new(v);
  return sp_Enumerator_new_from(v);
}
sp_int sp_int_step_lim(sp_RbVal v, int up) {
  if (v.tag == SP_TAG_INT) return v.v.i;
  if (v.tag == SP_TAG_FLT) return sp_flt_range_bound(v.v.f, up);
  if (v.tag == SP_TAG_BIGINT) return sp_bigint_sign(sp_poly_as_bigint(v)) > 0 ? INTPTR_MAX : INTPTR_MIN;
  sp_raise_cls("ArgumentError", sp_sprintf("comparison of Integer with %s failed", sp_poly_cmp_err_repr(v)));
  return 0;
}
sp_Range sp_int_step_range(sp_int recv, sp_RbVal lim, int up) {
  if (lim.tag == SP_TAG_BIGINT) {
    if ((sp_bigint_sign(sp_poly_as_bigint(lim)) > 0) == (up != 0))
      sp_raise_cls("NotImplementedError", sp_sprintf("Integer#%s toward a Bignum limit is not supported in this call chain", up ? "upto" : "downto"));
    return (sp_Range){ .first = 0, .last = 0, .excl = 1 };
  }
  sp_int l = sp_int_step_lim(lim, up);
  return up ? (sp_Range){ .first = recv, .last = l, .excl = 0 } : sp_range_new_step(recv, l, 0, -1LL);
}
const char *sp_enum_class_name(void *p) {
  sp_Enumerator *e = (sp_Enumerator *)p;
  return e && e->is_chain ? SPL("Enumerator::Chain")
       : e && e->is_product ? SPL("Enumerator::Product")
       : e && e->is_aseq ? SPL("Enumerator::ArithmeticSequence") : SPL("Enumerator");
}
sp_Enumerator *sp_enum_chain_new(sp_RbVal arr) {
  SP_GC_ROOT_RBVAL(arr);
  sp_PolyArray *items = sp_enum_items_from(arr); SP_GC_ROOT(items);   /* the enumerator below is an allocation */
  sp_Enumerator *e = sp_Enumerator_new_from_items(items);
  e->is_chain = TRUE;
  return e;
}
SP_COLD SP_NOINLINE sp_RbVal sp_yielded_first_packed(int pair, sp_RbVal v) {
  if (!sp_yielded_packed(pair, v)) return v;
  return sp_poly_arr_get(v, 0);   /* nil for an empty step */
}
sp_Enumerator *sp_enum_pairs_new(sp_RbVal arr) {
  sp_Enumerator *e = sp_Enumerator_new_from(arr);
  e->yields_pair = TRUE;
  return e;
}
sp_RbVal sp_poly_each_answer(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p)
    return sp_enum_walk_result((sp_Enumerator *)v.v.p);
  return v;
}
sp_RbVal sp_poly_each_walk_answer(sp_RbVal v, sp_RbVal walk) {
  if (sp_enum_is_walker(walk)) {
    sp_Enumerator *w = (sp_Enumerator *)walk.v.p;
    if (w->gen && w->walk_done) return w->gen_result;
  }
  return sp_poly_each_answer(v);
}
sp_Enumerator *sp_enum_mark_pair(sp_Enumerator *e) {
  e->yields_pair = SP_PAIR_PACKED;
  return e;
}
sp_Enumerator *sp_Enumerator_new_indices(sp_RbVal arr) {
  SP_GC_ROOT_RBVAL(arr);   /* published into the enumerator below, after several allocations */
  sp_PolyArray *items = sp_enum_items_from(arr);
  SP_GC_ROOT(items);
  sp_PolyArray *idx = sp_PolyArray_new();
  SP_GC_ROOT(idx);
  sp_int n = items ? items->len : 0;
  for (sp_int i = 0; i < n; i++) sp_PolyArray_push(idx, sp_box_int(i));
  { sp_Enumerator *e = sp_Enumerator_new_from_items(idx); e->source = arr; e->meth = SPL("each_index"); return e; }
}
sp_RbVal sp_poly_hop_recv(sp_RbVal v, const char *m) {
  if (v.tag != SP_TAG_OBJ && !sp_rbval_is_string(v)) sp_raise_poly_nomethod(m, v);
  return v;
}
sp_PolyArray *sp_poly_to_a_yielded(sp_RbVal v, sp_bool as_args) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p)
    return sp_Enumerator_to_a_yielded((sp_Enumerator *)v.v.p, as_args);
  sp_PolyArray *items = sp_poly_to_a_call(v);
  if (!as_args || !items) return items;
  SP_GC_ROOT(items);
  sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
  for (sp_int i = 0; i < items->len; i++) sp_PolyArray_push(r, sp_box_poly_array(sp_yielded_args(0, items->data[i])));
  return r;
}
void sp_to_h_pair(sp_RbVal p, sp_RbVal *k, sp_RbVal *v) {
  if (!(p.tag == SP_TAG_OBJ && p.v.p && sp_poly_is_array_kind(p.cls_id)))
    sp_raise_cls("TypeError", sp_sprintf("wrong element type %s (expected array)", sp_poly_class_name(p)));
  sp_PolyArray *a = sp_poly_to_poly_array(p);
  if (a->len != 2) sp_raise_cls("ArgumentError", sp_sprintf("element has wrong array length (expected 2, was %lld)", (long long)a->len));
  *k = a->data[0]; *v = a->data[1];
}
sp_PolyArray *sp_pm_deconstruct_arr(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.v.p && sp_poly_is_array_kind(v.cls_id)) return sp_poly_to_poly_array(v);
  sp_raise_cls("TypeError", "deconstruct must return Array");
  return NULL;
}
sp_RbVal sp_poly_to_a_self(const char *m, sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id)) return v;
  if (!strcmp(m, "deconstruct")) return sp_box_poly_array(sp_poly_deconstruct_call(v));
  if (strcmp(m, "to_a") != 0) sp_raise_nomethod(sp_nomethod_msg(m, v));
  return sp_box_poly_array(sp_poly_to_a_call(v));
}
sp_Enumerator *sp_Enumerator_new_cycle_endless(sp_RbVal arr) {
  SP_GC_ROOT_RBVAL(arr);
  sp_PolyArray *items = sp_enum_items_from(arr); SP_GC_ROOT(items);
  sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
  sp_int len = items ? items->len : 0;
  for (sp_int i = 0; i < len; i++) sp_PolyArray_push(out, items->data[i]);
  { sp_Enumerator *e = sp_Enumerator_new_from_items(out); e->source = arr; e->endless = TRUE; return e; }
}
void sp_poly_cycle_recv_chk(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ &&
      (sp_poly_is_array_kind(v.cls_id) || sp_poly_is_hash_kind(v.cls_id) ||
       v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_STR_RANGE ||
       (v.cls_id == SP_BUILTIN_ENUMERATOR && v.v.p)))
    return;
  sp_raise_nomethod(sp_nomethod_msg("cycle", v));
}
sp_int sp_poly_cycle_count(sp_RbVal v, sp_RbVal n) {
  sp_poly_cycle_recv_chk(v);
  if (n.tag == SP_TAG_BIGINT) sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
  return sp_poly_arg_int_chk(n);
}
sp_Enumerator *sp_poly_cycle_n(sp_RbVal v, sp_int n) {
  sp_poly_cycle_recv_chk(v);
  return sp_Enumerator_new_cycle(v, n);
}
sp_bool sp_range_cover_val(sp_Range *r, sp_RbVal x) {
  if (x.tag == SP_TAG_OBJ && x.v.p && x.cls_id == SP_BUILTIN_RANGE) return sp_range_cover_rng(*r, *(sp_Range *)x.v.p);
  if (x.tag == SP_TAG_OBJ && x.v.p && x.cls_id == SP_BUILTIN_FLOAT_RANGE) return sp_range_cover_frange(*r, *(sp_FloatRange *)x.v.p);
  if (x.tag == SP_TAG_OBJ && x.v.p && x.cls_id == SP_BUILTIN_STR_RANGE) return sp_range_cover_srange(*r, sp_srange_value(x.v.p));
  return sp_range_cover_poly(r, x);
}
sp_Enumerator *sp_Enumerator_entries_enum(sp_Enumerator *e) {
  if (e && (e->gen || e->endless)) return sp_Enumerator_entries_gen(e);
  SP_GC_ROOT(e);
  return sp_Enumerator_new_from(sp_box_poly_array(sp_Enumerator_to_a(e)));
}
sp_Enumerator *sp_Enumerator_regroup(sp_Enumerator *e, sp_int n, sp_bool cons) {
  if (n < 1) sp_raise_cls("ArgumentError", cons ? "invalid size" : "invalid slice size");
  /* (one over a String handle groups its items again at each walk) */
  if (sp_enum_live(e)) return sp_enum_derive(e, cons ? SP_ENUM_DER_CONS : SP_ENUM_DER_SLICES, n);
  if (e && (e->gen || e->endless)) return sp_Enumerator_regroup_gen(e, n, cons);
  SP_GC_ROOT(e);
  sp_RbVal a = sp_box_poly_array(sp_Enumerator_to_a(e));
  return sp_enum_inherit_size(cons ? sp_Enumerator_new_cons(a, n) : sp_Enumerator_new_slices(a, n), e);
}
sp_Enumerator *sp_srange_each(sp_RbVal box) {
  SP_GC_ROOT_RBVAL(box);
  sp_StrRange r = sp_srange_value(box.v.p);
  if (!r.last) return sp_enum_size_nil(sp_Enumerator_new_from(box));
  sp_StrArray *a = sp_srange_to_a(r); SP_GC_ROOT(a);
  return sp_enum_size_nil(sp_Enumerator_new_from(sp_box_str_array(a)));
}
sp_Enumerator *sp_srange_ewi(sp_RbVal box) {
  SP_GC_ROOT_RBVAL(box);
  sp_StrRange r = sp_srange_value(box.v.p);
  if (!r.last) return sp_enum_size_nil(sp_Enumerator_ewi(sp_Enumerator_new_from(box)));
  sp_StrArray *a = sp_srange_to_a(r); SP_GC_ROOT(a);
  return sp_enum_size_nil(sp_Enumerator_new_ewi(sp_box_str_array(a), 0));
}
sp_Enumerator *sp_srange_regroup(sp_RbVal box, sp_int n, sp_bool cons) {
  SP_GC_ROOT_RBVAL(box);
  sp_StrRange r = sp_srange_value(box.v.p);
  if (!r.last) return sp_enum_size_nil(sp_Enumerator_regroup(sp_Enumerator_new_from(box), n, cons));
  sp_StrArray *a = sp_srange_to_a(r); SP_GC_ROOT(a);
  return sp_enum_size_nil(cons ? sp_Enumerator_new_cons(sp_box_str_array(a), n) : sp_Enumerator_new_slices(sp_box_str_array(a), n));
}
sp_File *sp_poly_each_io(sp_RbVal v, const char *meth) {
  if (v.tag != SP_TAG_OBJ || v.cls_id != SP_BUILTIN_IO || !v.v.p) return NULL;
  sp_File *io = (sp_File *)v.v.p;
  if (io->mode && (strcmp(io->mode, "stat") == 0 || strcmp(io->mode, "lstat") == 0)) sp_raise_poly_nomethod(meth, v);
  return io;
}
sp_Enumerator *sp_enum_product_new(sp_PolyArray *factors) {
  SP_GC_ROOT(factors);
  sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
  sp_PolyArray *prefix = sp_PolyArray_new(); SP_GC_ROOT(prefix);
  sp_enum_product_rec(out, factors->data, factors->len, 0, prefix);
  sp_Enumerator *e = sp_Enumerator_new_from_items(out);
  e->is_product = TRUE;
  e->source = sp_box_poly_array(factors); e->has_src = TRUE;
  return e;
}
void sp_enum_product_kw_check(sp_RbVal kw) {
  if (kw.tag != SP_TAG_OBJ) return;
  SP_GC_ROOT_RBVAL(kw);
  sp_PolyArray *ks = sp_poly_keys(kw); SP_GC_ROOT(ks);
  if (ks->len == 0) return;
  char list[256]; int n = 0, cnt = 0; list[0] = 0;
  for (sp_int i = 0; i < ks->len; i++) sp_kwargs_list_add(list, &n, &cnt, sp_poly_inspect(ks->data[i]));
  sp_raise_kw_error("unknown", cnt, list);
}
sp_RbVal sp_Enumerator_next(sp_Enumerator *e) {
  SP_GC_ROOT(e);
  sp_RbVal v = sp_enum_next_item(sp_enum_cursor_receiver(e, "next", 0, NULL));
  return sp_enum_step_item(e->yields_pair, v);
}
sp_RbVal sp_Enumerator_peek(sp_Enumerator *e) {
  SP_GC_ROOT(e);
  sp_RbVal v = sp_enum_peek_item(sp_enum_cursor_receiver(e, "peek", 0, NULL));
  return sp_enum_step_item(e->yields_pair, v);
}
sp_PolyArray *sp_Enumerator_next_values(sp_Enumerator *e) {
  SP_GC_ROOT(e);
  sp_RbVal v = sp_enum_next_item(sp_enum_cursor_receiver(e, "next_values", 0, NULL));
  return sp_yielded_args(e->yields_pair, v);
}
sp_PolyArray *sp_Enumerator_peek_values(sp_Enumerator *e) {
  SP_GC_ROOT(e);
  sp_RbVal v = sp_enum_peek_item(sp_enum_cursor_receiver(e, "peek_values", 0, NULL));
  return sp_yielded_args(e->yields_pair, v);
}
sp_RbVal sp_Enumerator_feed(sp_Enumerator *e, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  return sp_enum_feed_value(sp_enum_cursor_receiver(e, "feed", 1, &v), v);
}
sp_RbVal sp_zip_block_arg(sp_RbVal v, sp_int n) {
  SP_GC_ROOT_RBVAL(v);
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RANGE) return v;
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_ENUMERATOR)
    return sp_box_poly_array(sp_Enumerator_take((sp_Enumerator *)v.v.p, n));
  return sp_box_poly_array(sp_PolyArray_slice(sp_zip_arg(v), 0, n));
}
sp_RbVal sp_zip_block_row(sp_RbVal recv, sp_PolyArray *ops, sp_int i, sp_int n) {
  SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT(ops);
  sp_PolyArray *row = sp_PolyArray_new(); SP_GC_ROOT(row);
  sp_PolyArray_push(row, sp_poly_arr_get(recv, i));
  for (sp_int j = 0; j < ops->len; j++) {
    sp_RbVal v = ops->data[j];
    sp_PolyArray_push(row, i < n && i < sp_poly_arr_len_ex(v) ? sp_poly_each_elem(v, i) : sp_box_nil());
  }
  return sp_box_poly_array(row);
}
sp_PolyArray *sp_enum_to_a_boxed(sp_RbVal v) {
  return sp_Enumerator_to_a((sp_Enumerator *)v.v.p);
}
sp_PolyArray *sp_yielded_item_args(int pair, sp_RbVal step, sp_RbVal item) {
  if (sp_poly_is_empty_step(step)) return sp_PolyArray_new();
  return sp_yielded_args(pair, item);
}
sp_Enumerator *sp_enum_fresh_run(sp_Enumerator *e) {
  if (!e) return e;
  /* (a live one's run is a walk copy, laid out from its String now) */
  if (SP_UNLIKELY(e->live)) return sp_enum_walk_copy(e);
  sp_Enumerator *w = sp_enum_prepare_run(e);
  if (w == e) w = sp_Enumerator_dup(e);
  w->fib = NULL; w->gen_finished = FALSE; w->cursor = 0; w->peeked = FALSE; w->has_feed = FALSE;
  w->walk_buf = NULL; w->walk_next = 0; w->walk_base = 0; w->walk_done = FALSE;
  return w;
}
void sp_enum_walk_close(sp_RbVal v) {
  sp_Enumerator *w = (sp_Enumerator *)v.v.p;
  if (w->walk_done) return;
  sp_Fiber *f = w->fib;
  w->fib = NULL; w->walk_done = TRUE;
  sp_enum_run_close(w, f);
}
sp_RbVal sp_enum_walk_at(sp_RbVal v, sp_int i) {
  return sp_enum_step_item(sp_poly_yields_pair(v), sp_enum_walk_step(v, i));
}
sp_oint sp_srange_find_index(sp_RbVal box, sp_RbVal x) {
  SP_GC_ROOT_RBVAL(box); SP_GC_ROOT_RBVAL(x);
  sp_Enumerator *e = sp_Enumerator_new_from(box);
  SP_GC_ROOT(e);
  return sp_enum_find_index_val(sp_box_obj(e, SP_BUILTIN_ENUMERATOR), x);
}
sp_PolyArray *sp_enum_take_boxed(sp_RbVal v, sp_int n) {
  return sp_Enumerator_take((sp_Enumerator *)v.v.p, n);
}
sp_RbVal sp_enum_first_boxed(sp_RbVal v) {
  /* an arithmetic sequence's is its begin as written (sp_aseq_first) */
  if (((sp_Enumerator *)v.v.p)->is_aseq) return sp_aseq_first((sp_Enumerator *)v.v.p);
  sp_PolyArray *a = sp_Enumerator_take((sp_Enumerator *)v.v.p, 1);
  return a->len > 0 ? a->data[0] : sp_box_nil();
}
sp_RbVal sp_enum_next_boxed(sp_RbVal v) {
  return sp_Enumerator_next((sp_Enumerator *)v.v.p);
}
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC visibility pop
#endif
/* Evicted PolyHash / OpenStruct / Object-ivar cold helpers from spinel_rt.h. */
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC visibility push(hidden)
#endif
sp_bool sp_poly_arr_include_eq(sp_RbVal recv, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(v);
  if (SP_UNLIKELY(recv.tag == SP_TAG_OBJ && !recv.v.p)) sp_nil_recv("include?");
  for (sp_int i = 0; i < sp_poly_arr_len(recv); i++)
    if (sp_poly_rb_equal(sp_poly_arr_get(recv, i), v)) return TRUE;
  return FALSE;
}
static sp_StrArray *sp_poly_str_arr_new_cap(sp_int n) {
  sp_StrArray *a = sp_StrArray_new();
  if (n > SP_STRARR_INLINE) {
    if ((uintmax_t)n > SIZE_MAX / sizeof(sp_strelem)) sp_oom_die();
    sp_strelem *nd = (sp_strelem *)sp_pl_alloc(sizeof(sp_strelem) * (size_t)n);
    if (!nd) sp_oom_die();
    a->data = nd;
    a->cap = n;
    sp_gc_payload_resize(a, 0, sizeof(sp_strelem) * (size_t)n);
  }
  return a;
}
void sp_StrPolyHash_init_cap(sp_StrPolyHash *h, sp_int cap) {
  sp_StrPolyHash_alloc_buf(h, cap, 1);
  h->cap = cap;
  h->mask = cap - 1;
  h->len = 0;
  h->default_v = sp_box_nil();
  sp_gc_payload_resize(h, 0, (size_t)cap * SP_STRPOLYHASH_SLOT);
}
void sp_StrPolyHash_init_embedded(sp_StrPolyHash*h){sp_StrPolyHash_init_cap(h,SP_HASH_INIT_CAP);}
sp_StrPolyHash*sp_StrPolyHash_new(void){sp_StrPolyHash*h=(sp_StrPolyHash*)sp_gc_alloc(sizeof(sp_StrPolyHash),sp_StrPolyHash_fin,sp_StrPolyHash_scan);sp_StrPolyHash_init_embedded(h);return h;}
sp_StrPolyHash*sp_StrPolyHash_new_cap(sp_int n){sp_StrPolyHash*h=(sp_StrPolyHash*)sp_gc_alloc(sizeof(sp_StrPolyHash),sp_StrPolyHash_fin,sp_StrPolyHash_scan);sp_StrPolyHash_init_cap(h,sp_hash_cap_for(n));return h;}
sp_StrPolyHash*sp_StrPolyHash_new_with_default(sp_RbVal d){SP_GC_ROOT_RBVAL(d);sp_StrPolyHash*h=sp_StrPolyHash_new();h->default_v=d;return h;}
sp_StrPolyHash*sp_StrPolyHash_new_dproc(sp_strpoly_dproc_t fn,void*self){sp_StrPolyHash*h=sp_StrPolyHash_new();h->dproc=fn;h->dproc_self=self;return h;}
void sp_StrPolyHash_grow(sp_StrPolyHash *h) {
  sp_int oc = h->cap, olen = h->len;
  if (oc > INTPTR_MAX / 2 || (uintmax_t)(oc * 2) > SIZE_MAX / SP_STRPOLYHASH_SLOT) sp_oom_die();
  sp_int nc = oc * 2;
  const char **ok = h->keys, **oo = h->order;
  sp_RbVal *ov = h->vals;
  sp_StrPolyHash_alloc_buf(h, nc, 1);
  h->cap = nc;
  h->mask = nc - 1;
  if (olen > 0) memcpy(h->order, oo, (size_t)olen * sizeof(const char *));
  h->len = 0;
  for (sp_int i = 0; i < oc; i++) {
    if (ok[i]) {
      sp_int idx = (sp_int)(sp_str_hash(ok[i]) & h->mask);
      while (h->keys[idx]) idx = (idx + 1) & h->mask;
      h->keys[idx] = ok[i];
      h->vals[idx] = ov[i];
      h->len++;
    }
  }
  sp_pl_free(ok);
  sp_gc_payload_resize(h, (size_t)oc * SP_STRPOLYHASH_SLOT, (size_t)nc * SP_STRPOLYHASH_SLOT);
}
void sp_StrPolyHash_set(sp_StrPolyHash *h, const char *k, sp_RbVal v) {
  sp_gc_wb((void *)h);
  if (!k) {
    sp_raise_cls("TypeError", "no implicit conversion of nil into String");
    return;
  }
  if (h->len * 2 >= h->cap) sp_StrPolyHash_grow(h);
  sp_int idx;
  for (;;) {
    sp_bool kf = sp_str_slice_arg_frozen(k);
    uint64_t hv = sp_str_hash(k);
    idx = (sp_int)(hv & h->mask);
    while (h->keys[idx]) {
      if (sp_str_probe_eq(h->keys[idx], k)) {
        h->vals[idx] = v;
        return;
      }
      idx = (idx + 1) & h->mask;
    }
    sp_hash_iter_check_add(h);
    if (kf) break;
    SP_GC_ROOT(h);
    SP_GC_ROOT_STR(k);
    SP_GC_ROOT_RBVAL(v);
    k = sp_hash_key_from_str(k);
    /* Allocating the frozen copy can collect and clear the remembered set. */
    sp_gc_wb((void *)h);
    /* a mutation that raced the copy moved its hash off the probed
       bucket: probe again with the copy's own hash. The probe above
       compared the pre-copy bytes, so a copy under the same hash
       re-walks the chain before it is stored. */
    if (sp_str_hash(k) != hv) continue;
    idx = (sp_int)(hv & h->mask);
    while (h->keys[idx]) {
      if (sp_str_probe_eq(h->keys[idx], k)) {
        h->vals[idx] = v;
        return;
      }
      idx = (idx + 1) & h->mask;
    }
    break;
  }
  h->keys[idx] = k;
  h->vals[idx] = v;
  h->order[h->len++] = k;
}
sp_StrArray *sp_StrPolyHash_keys(sp_StrPolyHash *h) {
  if (SP_UNLIKELY(!h)) sp_nil_recv("keys");
  SP_GC_ROOT(h);
  sp_StrArray *a = sp_poly_str_arr_new_cap(h->len);
  SP_GC_ROOT(a);
  for (sp_int i = 0; i < h->len; i++) sp_StrArray_push_e(a, sp_String_key_handle(h->order[i]));
  return a;
}
static inline sp_bool sp_poly_hash_no_eq_hooks(void) {
  return !sp_user_binop_hook && !sp_obj_eq_hook && !sp_obj_eql_hook &&
         !sp_user_eql_hook && !sp_obj_hash_hook;
}
sp_PolyArray *sp_StrPolyHash_values(sp_StrPolyHash *h) {
  if (SP_UNLIKELY(!h)) sp_nil_recv("values");
  SP_GC_ROOT(h);
  sp_PolyArray *a = sp_PolyArray_new_cap(h->len);
  SP_GC_ROOT(a);
  while (SP_UNLIKELY(a->cap < h->len)) sp_PolyArray_grow_to(a, h->len);
  for (sp_int i = 0; i < h->len; i++) {
    sp_int idx = sp_StrPolyHash_slot_ord(h, h->order[i]);
    a->data[i] = idx >= 0 ? h->vals[idx] : sp_box_nil();
  }
  a->len = h->len;
  return a;
}
sp_bool sp_StrPolyHash_has_value(sp_StrPolyHash *h, sp_RbVal v) {
  if (SP_UNLIKELY(!h)) sp_nil_recv("value?");
  if (h->len == 0) return FALSE;
  SP_GC_ROOT(h); SP_GC_ROOT_RBVAL(v);
  if ((h->cap <= 32 || h->len * 4 >= h->cap) && sp_poly_hash_no_eq_hooks()) {
    for (sp_int i = 0; i < h->cap; i++)
      if (h->keys[i] && sp_poly_rb_equal(h->vals[i], v)) return TRUE;
    return FALSE;
  }
  for (sp_int i = 0; i < h->len; i++) {
    sp_int idx = sp_StrPolyHash_slot_ord(h, h->order[i]);
    if (idx >= 0 && sp_poly_rb_equal(h->vals[idx], v)) return TRUE;
  }
  return FALSE;
}
void sp_StrPolyHash_delete(sp_StrPolyHash *h, const char *k) {
  (void)sp_StrPolyHash_delete_value(h, k);
}
void sp_StrPolyHash_update(sp_StrPolyHash *a, sp_StrPolyHash *b) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("update");
  if (!b || a == b) return;
  SP_GC_ROOT(a); SP_GC_ROOT(b);
  for (sp_int i = 0; i < b->len; i++) {
    const char *k = b->order[i];
    sp_int bi = sp_StrPolyHash_slot_ord(b, k);
    if (bi >= 0) sp_StrPolyHash_set(a, k, b->vals[bi]);
  }
}
sp_StrPolyHash *sp_StrPolyHash_replace(sp_StrPolyHash *h, sp_StrPolyHash *o) {
  if (SP_UNLIKELY(!h)) sp_nil_recv("replace");
  if (h == o) return h;
  SP_GC_ROOT(h); SP_GC_ROOT(o);
  sp_gc_wb((void *)h);
  memset(h->keys, 0, (size_t)h->cap * sizeof(const char *));
  h->len = 0;
  if (o) {
    for (sp_int i = 0; i < o->len; i++) {
      const char *k = o->order[i];
      sp_int oi = sp_StrPolyHash_slot_ord(o, k);
      if (oi >= 0) sp_StrPolyHash_set(h, k, o->vals[oi]);
    }
  }
  return h;
}
static sp_bool sp_str_poly_hash_eq_impl(sp_StrPolyHash *a, sp_StrPolyHash *b, sp_bool eql) {
  if (a == b) return TRUE;
  if (!a || !b || a->len != b->len) return FALSE;
  if (a->len == 0) return TRUE;
  SP_GC_ROOT(a); SP_GC_ROOT(b);
  if (SP_LIKELY(sp_poly_hash_no_eq_hooks())) {
    if (a->len * 16 < a->cap) {
      for (sp_int i = 0; i < a->len; i++) {
        const char *k = a->order[i];
        sp_int ai = sp_StrPolyHash_slot_ord(a, k);
        if (ai < 0) continue;
        sp_int bi = sp_StrPolyHash_find_slot(b, k);
        if (bi < 0) return FALSE;
        if (!sp_poly_fast_eq_no_hooks(a->vals[ai], b->vals[bi], eql)) return FALSE;
      }
    } else {
      /* Check first insertion-order key first for O(1) early exit on neq-at-0. */
      const char *k0 = a->order[0];
      sp_int a0 = sp_StrPolyHash_slot_ord(a, k0);
      if (a0 >= 0) {
        sp_int b0 = sp_StrPolyHash_find_slot(b, k0);
        if (b0 < 0) return FALSE;
        if (!sp_poly_fast_eq_no_hooks(a->vals[a0], b->vals[b0], eql)) return FALSE;
      }
      sp_bool same_cap = (a->cap == b->cap);
      for (sp_int i = 0; i < a->cap; i++) {
        if (i == a0) continue;
        const char *k = a->keys[i];
        if (!k) continue;
        sp_int bi;
        if (same_cap && b->keys[i] && (b->keys[i] == k || sp_str_probe_eq(b->keys[i], k)))
          bi = i;
        else
          bi = sp_StrPolyHash_find_slot(b, k);
        if (bi < 0) return FALSE;
        if (!sp_poly_fast_eq_no_hooks(a->vals[i], b->vals[bi], eql)) return FALSE;
      }
    }
    return TRUE;
  }
  /* User ==/eql? hooks exist in this program: walk a->order in insertion order
     with zero allocations while values cannot invoke Ruby callbacks; only
     snapshot remaining keys if a callback-capable value is reached. */
  for (sp_int i = 0; i < a->len; i++) {
    const char *k = a->order[i];
    sp_int ai = sp_StrPolyHash_slot_ord(a, k);
    if (ai < 0) continue;
    sp_int bi = sp_StrPolyHash_find_slot(b, k);
    if (bi < 0) return FALSE;
    sp_RbVal va = a->vals[ai], vb = b->vals[bi];
    if (sp_poly_val_no_cb(va) && sp_poly_val_no_cb(vb)) {
      if (!sp_poly_prim_eq(va, vb, eql)) return FALSE;
      continue;
    }
    sp_int rem = a->len - i;
    sp_StrArray *ks = sp_poly_str_arr_new_cap(rem);
    SP_GC_ROOT(ks);
    for (sp_int j = i; j < a->len; j++)
      sp_StrArray_push_e(ks, sp_String_key_handle(a->order[j]));
    if (!(eql ? sp_poly_rb_eql(va, vb) : sp_poly_rb_equal(va, vb))) return FALSE;
    for (sp_int j = 1; j < ks->len; j++) {
      const char *kj = SP_SEB(ks->data[j]);
      sp_int aj = sp_StrPolyHash_find_slot(a, kj);
      if (aj < 0) continue;
      sp_int bj = sp_StrPolyHash_find_slot(b, kj);
      if (bj < 0) return FALSE;
      if (!(eql ? sp_poly_rb_eql(a->vals[aj], b->vals[bj]) : sp_poly_rb_equal(a->vals[aj], b->vals[bj]))) return FALSE;
    }
    return TRUE;
  }
  return TRUE;
}
sp_bool sp_StrPolyHash_eq(sp_StrPolyHash *a, sp_StrPolyHash *b) {
  return sp_str_poly_hash_eq_impl(a, b, FALSE);
}
const char *sp_str_replace_hash_values(const char *subject, const char *pattern, sp_RbVal replacement, int global) {
  SP_GC_ROOT_STR(subject);
  SP_GC_ROOT_STR(pattern);
  SP_GC_ROOT_RBVAL(replacement);
  sp_StrStrHash *h = replacement.cls_id == SP_BUILTIN_STR_INT_HASH
    ? sp_StrIntHash_to_s_values((sp_StrIntHash *)replacement.v.p)
    : sp_StrPolyHash_to_s_values((sp_StrPolyHash *)replacement.v.p);
  return global ? sp_str_gsub_str_str_hash(subject, pattern, h) : sp_str_sub_str_str_hash(subject, pattern, h);
}
sp_StrPolyHash*sp_StrPolyHash_from_str_str_hash(sp_StrStrHash*h){SP_GC_ROOT(h);sp_StrPolyHash*r=sp_StrPolyHash_new();if(!h)return r;if(h->default_v)r->default_v=SP_SEBOX(h->default_v);for(sp_int i=0;i<h->len;i++){const char*k=h->order[i];sp_StrPolyHash_set(r,k,SP_SEBOX(sp_StrStrHash_get_e(h,k)));}if(sp_gc_is_frozen(h))sp_gc_freeze(r);return r;}
sp_RbVal sp_MatchData_match_length(sp_MatchData *m, sp_int i) {
  if (!m) return sp_box_nil();
  /* a negative n or one past the groups is CRuby's IndexError */
  if (i < 0 || i >= m->ncap)
    sp_raise_cls("IndexError", sp_sprintf("index %lld out of matches", (long long)i));
  if (m->caps[i * 2] < 0) return sp_box_nil();
  sp_oint e = sp_md_char_off(m, m->caps[i * 2 + 1]), b = sp_md_char_off(m, m->caps[i * 2]);
  return sp_box_int(e.v - b.v);
}
sp_RbVal sp_MatchData_match_length_name(sp_MatchData *m, const char *name) {
  if (!m || !name) return sp_box_nil();
  int g = sp_re_name_group(m->pat, name, m->caps, m->ncap * 2);
  if (g < 0) sp_raise_cls("IndexError", sp_sprintf("undefined group name reference: %s", name));
  return sp_MatchData_match_length(m, g);
}
sp_int sp_gc_stat_key(sp_RbVal k) {
  const char *kn = k.tag == SP_TAG_SYM ? sp_sym_to_s((sp_sym)k.v.i) : sp_rbval_is_string(k) ? sp_rbval_string_bytes(k) : NULL;
  if (!kn) sp_raise_cls("TypeError", sp_sprintf("non-hash or symbol given"));
  sp_StrIntHash *h = sp_gc_stat();
  if (!sp_StrIntHash_has_key(h, kn)) sp_raise_cls("ArgumentError", sp_sprintf("unknown key: %s", kn));
  return sp_StrIntHash_get(h, kn);
}
sp_StrPolyHash*sp_StrPolyHash_from_str_int_hash(sp_StrIntHash*h){SP_GC_ROOT(h);sp_StrPolyHash*r=sp_StrPolyHash_new();if(!h)return r;/* the int hash's nil default is nil in the boxed hash: read as a number, a missing key answered a number + 100 through `h[k] &&= h[k] + 100` */ r->default_v=h->default_nil?sp_box_nil():sp_box_int(h->default_v);for(sp_int i=0;i<h->len;i++){const char*k=h->order[i];sp_StrPolyHash_set(r,k,sp_box_oint(sp_StrIntHash_vget(h,k)));}if(sp_gc_is_frozen(h))sp_gc_freeze(r);return r;}
void sp_SymPolyHash_init_cap(sp_SymPolyHash *h, sp_int cap) {
  sp_SymPolyHash_alloc_buf(h, cap, 1);
  h->cap = cap;
  h->mask = cap - 1;
  h->len = 0;
  h->default_v = sp_box_nil();
  h->ident = FALSE;
  sp_gc_payload_resize(h, 0, (size_t)cap * SP_SYMPOLYHASH_SLOT);
}
void sp_SymPolyHash_init_embedded(sp_SymPolyHash*h){sp_SymPolyHash_init_cap(h,SP_HASH_INIT_CAP);}
sp_SymPolyHash*sp_SymPolyHash_new(void){sp_SymPolyHash*h=(sp_SymPolyHash*)sp_gc_alloc(sizeof(sp_SymPolyHash),sp_SymPolyHash_fin,sp_SymPolyHash_scan);sp_SymPolyHash_init_embedded(h);return h;}
sp_SymPolyHash*sp_SymPolyHash_new_cap(sp_int n){sp_SymPolyHash*h=(sp_SymPolyHash*)sp_gc_alloc(sizeof(sp_SymPolyHash),sp_SymPolyHash_fin,sp_SymPolyHash_scan);sp_SymPolyHash_init_cap(h,sp_hash_cap_for(n));return h;}
sp_SymPolyHash*sp_SymPolyHash_new_with_default(sp_RbVal d){SP_GC_ROOT_RBVAL(d);sp_SymPolyHash*h=sp_SymPolyHash_new();h->default_v=d;return h;}
sp_SymPolyHash*sp_SymPolyHash_new_dproc(sp_sympoly_dproc_t fn,void*self){sp_SymPolyHash*h=sp_SymPolyHash_new();h->dproc=fn;h->dproc_self=self;return h;}
void sp_SymPolyHash_grow(sp_SymPolyHash *h) {
  sp_int oc = h->cap, olen = h->len;
  /* `1 << 40` is 0 in a 32-bit sp_int, which refused every growth */
  if (oc <= 0 || oc > (INTPTR_MAX >> 9) || (uintmax_t)(oc * 2) > SIZE_MAX / SP_SYMPOLYHASH_SLOT) sp_oom_die();
  sp_int nc = oc * 2;
  sp_sym *ok = h->keys, *oo = h->order;
  sp_RbVal *ov = h->vals;
  sp_SymPolyHash_alloc_buf(h, nc, 1);
  h->cap = nc;
  h->mask = nc - 1;
  if (olen > 0) memcpy(h->order, oo, (size_t)olen * sizeof(sp_sym));
  h->len = 0;
  for (sp_int i = 0; i < oc; i++) {
    if (ok[i] >= 0) {
      sp_int idx = (sp_int)(((sp_int)ok[i]) & h->mask);
      while (h->keys[idx] >= 0) idx = (idx + 1) & h->mask;
      h->keys[idx] = ok[i];
      h->vals[idx] = ov[i];
      h->len++;
    }
  }
  sp_pl_free(ok);
  sp_gc_payload_resize(h, (size_t)oc * SP_SYMPOLYHASH_SLOT, (size_t)nc * SP_SYMPOLYHASH_SLOT);
}
SP_NOINLINE sp_RbVal sp_SymPolyHash_miss(sp_SymPolyHash*h,sp_sym k){if(h->dproc)return h->dproc(h,k,h->dproc_self);return h->default_v;}
sp_IntArray *sp_SymPolyHash_keys(sp_SymPolyHash *h) {
  if (SP_UNLIKELY(!h)) sp_nil_recv("keys");
  SP_GC_ROOT(h);
  sp_IntArray *a = sp_IntArray_new_cap(h->len);
  SP_GC_ROOT(a);
  while (SP_UNLIKELY(a->cap < h->len)) sp_IntArray_set_cap(a, h->len);
  if (h->len > 0) {
    memcpy(a->data, h->order, (size_t)h->len * sizeof(sp_int));
    a->len = h->len;
  }
  return a;
}
sp_PolyArray *sp_SymPolyHash_values(sp_SymPolyHash *h) {
  if (SP_UNLIKELY(!h)) sp_nil_recv("values");
  SP_GC_ROOT(h);
  sp_PolyArray *a = sp_PolyArray_new_cap(h->len);
  SP_GC_ROOT(a);
  while (SP_UNLIKELY(a->cap < h->len)) sp_PolyArray_grow_to(a, h->len);
  for (sp_int i = 0; i < h->len; i++) {
    sp_int idx = sp_SymPolyHash_find_slot(h, h->order[i]);
    a->data[i] = idx >= 0 ? h->vals[idx] : sp_box_nil();
  }
  a->len = h->len;
  return a;
}
sp_bool sp_SymPolyHash_has_value(sp_SymPolyHash *h, sp_RbVal v) {
  if (SP_UNLIKELY(!h)) sp_nil_recv("value?");
  if (h->len == 0) return FALSE;
  SP_GC_ROOT(h); SP_GC_ROOT_RBVAL(v);
  for (sp_int i = 0; i < h->len; i++) {
    sp_int idx = sp_SymPolyHash_find_slot(h, h->order[i]);
    if (idx >= 0 && sp_poly_rb_equal(h->vals[idx], v)) return TRUE;
  }
  return FALSE;
}
sp_sym sp_SymPolyHash_key(sp_SymPolyHash *h, sp_RbVal v) {
  if (SP_UNLIKELY(!h)) sp_nil_recv("key");
  SP_GC_ROOT(h); SP_GC_ROOT_RBVAL(v);
  for (sp_int i = 0; i < h->len; i++) {
    sp_sym k = h->order[i];
    sp_int idx = sp_SymPolyHash_find_slot(h, k);
    if (idx >= 0 && sp_poly_rb_equal(h->vals[idx], v)) return k;
  }
  return (sp_sym)-1;
}
void sp_SymPolyHash_update(sp_SymPolyHash *a, sp_SymPolyHash *b) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("update");
  if (!b || a == b) return;
  SP_GC_ROOT(a); SP_GC_ROOT(b);
  for (sp_int i = 0; i < b->len; i++) {
    sp_sym k = b->order[i];
    sp_int bi = sp_SymPolyHash_find_slot(b, k);
    if (bi >= 0) sp_SymPolyHash_set(a, k, b->vals[bi]);
  }
}
sp_OpenStruct *sp_OpenStruct_new(void){
  sp_OpenStruct *o=(sp_OpenStruct*)sp_gc_alloc(sizeof(sp_OpenStruct),NULL,sp_OpenStruct_scan);
  /* the table's allocation can collect and promote the new object: it is
     rooted across it, and the store takes the barrier */
  SP_GC_ROOT(o); o->tbl=NULL; sp_SymPolyHash *t=sp_SymPolyHash_new(); sp_gc_wb((void*)o); o->tbl=t; return o;
}
void sp_OpenStruct_set(sp_OpenStruct *o, sp_sym k, sp_RbVal v){
  if(o&&sp_gc_is_frozen(o)){
    SP_GC_ROOT(o);   /* o may be a bare temporary; the message allocates */
    /* CRuby: a new member fails on the object, an existing one on its member
       table, which froze with it; the receiver here is a frozen copy of it */
    if(o->tbl&&sp_SymPolyHash_has_key(o->tbl,k)){
      sp_SymPolyHash *tc=sp_OpenStruct_to_h(o); SP_GC_ROOT(tc);
      sp_gc_freeze(tc);
      sp_raise_frozen_obj(sp_box_obj(tc,SP_BUILTIN_SYM_POLY_HASH),(&("\xff" "can't modify frozen Hash")[1]));
    }
    sp_raise_frozen_obj(sp_box_obj(o,SP_BUILTIN_OPENSTRUCT),(&("\xff" "can't modify frozen OpenStruct")[1]));
  }
  if(o&&o->tbl) sp_SymPolyHash_set(o->tbl,k,v);
}
sp_OpenStruct *sp_OpenStruct_new_from(sp_SymPolyHash *h){
  SP_GC_ROOT(h);
  sp_OpenStruct *o=(sp_OpenStruct*)sp_gc_alloc(sizeof(sp_OpenStruct),NULL,sp_OpenStruct_scan);
  SP_GC_ROOT(o);
  sp_SymPolyHash *t = h ? h : sp_SymPolyHash_new();
  sp_gc_wb((void*)o);
  o->tbl = t;
  return o;
}
sp_SymPolyHash *sp_OpenStruct_to_h(sp_OpenStruct *o){
  /* a fresh copy so mutating the returned hash does not alter the object */
  if (!o || !o->tbl) return sp_SymPolyHash_new();
  sp_SymPolyHash *r = sp_SymPolyHash_dup(o->tbl);
  r->default_v = sp_box_nil();
  r->dproc = NULL;
  r->dproc_self = NULL;
  r->ident = FALSE;
  return r;
}
sp_bool sp_OpenStruct_eq(sp_OpenStruct *a, sp_OpenStruct *b){
  SP_GC_ROOT(a); SP_GC_ROOT(b);   /* either may be the caller's bare temporary; a member's == can allocate */
  if(a==b) return 1;
  if(!a||!b||!a->tbl||!b->tbl) return 0;
  sp_SymPolyHash *at = a->tbl, *bt = b->tbl;
  if(at->len!=bt->len) return 0;
  if(at->len==0) return 1;
  for(sp_int i=0;i<at->len;i++){
    sp_sym k=at->order[i];
    sp_int bi=sp_SymPolyHash_find_slot(bt,k);
    if(bi<0) return 0;
    sp_int ai=sp_SymPolyHash_find_slot(at,k);
    if(ai<0) return 0;
    if(!sp_poly_rb_equal(at->vals[ai],bt->vals[bi])) return 0;
  }
  return 1;
}
sp_bool sp_OpenStruct_eql(sp_OpenStruct *a, sp_OpenStruct *b){
  SP_GC_ROOT(a); SP_GC_ROOT(b);   /* either may be the caller's bare temporary; a member's eql? can allocate */
  if(a==b) return 1;
  if(!a||!b||!a->tbl||!b->tbl) return 0;
  sp_SymPolyHash *at = a->tbl, *bt = b->tbl;
  if(at->len!=bt->len) return 0;
  if(at->len==0) return 1;
  for(sp_int i=0;i<at->len;i++){
    sp_sym k=at->order[i];
    sp_int bi=sp_SymPolyHash_find_slot(bt,k);
    if(bi<0) return 0;
    sp_int ai=sp_SymPolyHash_find_slot(at,k);
    if(ai<0) return 0;
    if(!sp_poly_eql(at->vals[ai],bt->vals[bi])) return 0;
  }
  return 1;
}
sp_sym sp_thread_local_key_bytes(const char *key) {
  if (!key) sp_raise_cls("TypeError", "nil is not a symbol nor a string");
  return sp_sym_intern_n(key, sp_str_byte_len(key));
}
sp_PolyArray *sp_warning_categories(void) {
  sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
  for (int i = 0; sp_warning_category(i); i++)
    sp_PolyArray_push(r, sp_box_sym(sp_sym_intern(sp_warning_category(i))));
  r->frozen = 1;
  return r;
}
const char *sp_warning_sym_name(sp_sym y) {
  const char *n = sp_sym_to_s(y);
  if (strlen(n) != sp_str_byte_len(n)) sp_raise_cls("ArgumentError", "string contains null byte");
  return n;
}
const char *sp_warning_cat_name(sp_RbVal v) {
  if (v.tag == SP_TAG_SYM) return sp_warning_sym_name((sp_sym)v.v.i);
  sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Symbol)",
    v.tag == SP_TAG_NIL ? "nil" : v.tag == SP_TAG_BOOL ? (v.v.i ? "true" : "false") : sp_poly_class_name(v)));
  return NULL;
}
void sp_warning_str_cat(void) {
  sp_raise_cls("TypeError", SPL("wrong argument type String (expected Symbol)"));
}
sp_PolyArray *sp_errno_constants(void) {
  sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
  for (int i = 0; sp_errno_const_name(i); i++)
    sp_PolyArray_push(r, sp_box_sym(sp_sym_intern(sp_errno_const_name(i))));
  return r;
}
sp_RbVal sp_srange_box_end(sp_StrRange r, const char *s) {
  if (!s) return sp_box_nil();
  return r.sym ? sp_box_sym(sp_sym_intern(s)) : sp_box_str_new(s);
}
sp_PolyArray *sp_srange_face_items(sp_StrRange r, sp_StrArray *a) {
  if (!r.sym) return sp_poly_to_poly_array(sp_box_nullable_obj((void *)a, SP_BUILTIN_STR_ARRAY));
  SP_GC_ROOT(a);
  sp_PolyArray *p = sp_PolyArray_new(); SP_GC_ROOT(p);
  for (sp_int i = 0; i < sp_StrArray_length(a); i++) sp_PolyArray_push(p, sp_srange_box_end(r, sp_StrArray_get(a, i)));
  return p;
}
sp_PolyArray *sp_srange_items_poly(sp_StrRange r) {
  sp_StrArray *sa = sp_srange_to_a(r); SP_GC_ROOT(sa);
  if (!r.sym) return sp_StrArray_to_poly_fmt(sa);
  sp_PolyArray *a = sp_PolyArray_new(); SP_GC_ROOT(a);
  for (sp_int i = 0; i < sp_StrArray_length(sa); i++) sp_PolyArray_push(a, sp_srange_box_end(r, sp_StrArray_get(sa, i)));
  return a;
}
void sp_SymPolyHash_delete(sp_SymPolyHash*h,sp_sym k){(void)sp_SymPolyHash_delete_value(h,k);}
sp_RbVal sp_Object_ivar_set(sp_Object *o, sp_sym k, sp_RbVal v){
  if(!o) return v;
  if(sp_gc_is_frozen(o)){ SP_GC_ROOT(o); sp_raise_frozen_obj(sp_box_obj(o,SP_BUILTIN_OBJECT),(&("\xff" "can't modify frozen Object")[1])); }
  SP_GC_ROOT(o); SP_GC_ROOT_RBVAL(v);
  if(!o->ivars){ sp_SymPolyHash *t=sp_SymPolyHash_new(); sp_gc_wb((void*)o); o->ivars=t; }
  sp_SymPolyHash_set(o->ivars,k,v);
  return v;
}
/* Object.new instance's remove_instance_variable: the value removed, FrozenError
   on a frozen object, NameError for a name it has not set */
sp_RbVal sp_Object_ivar_remove(sp_Object *o, sp_sym k){
  SP_GC_ROOT(o);
  if(o&&sp_gc_is_frozen(o)) sp_raise_frozen_obj(sp_box_obj(o,SP_BUILTIN_OBJECT),(&("\xff" "can't modify frozen Object")[1]));
  if(!o||!o->ivars||!sp_SymPolyHash_has_key(o->ivars,k)){
    sp_exc_stage_recv(sp_box_obj(o,SP_BUILTIN_OBJECT));   /* NameError#receiver = the object */
    sp_exc_stage_name(sp_sym_to_s(k));   /* and #name, whole: the message holds it to 127 bytes */
    sp_raise_cls("NameError", sp_sprintf("instance variable %s not defined", sp_sym_to_s(k)));
  }
  return sp_SymPolyHash_delete_value(o->ivars,k);
}
sp_PolyArray *sp_Object_ivars(sp_Object *o){
  SP_GC_ROOT(o);
  sp_int n = (o && o->ivars) ? o->ivars->len : 0;
  sp_PolyArray *a = sp_PolyArray_new_cap(n);
  for(sp_int i = 0; i < n; i++) a->data[i] = sp_box_sym(o->ivars->order[i]);
  a->len = n;
  return a;
}
sp_SymPolyHash *sp_SymPolyHash_replace(sp_SymPolyHash *h, sp_SymPolyHash *o) {
  if (SP_UNLIKELY(!h)) sp_nil_recv("replace");
  if (h == o) return h;
  SP_GC_ROOT(h); SP_GC_ROOT(o);
  memset(h->keys, -1, (size_t)h->cap * sizeof(sp_sym));
  h->len = 0;
  if (o) {
    for (sp_int i = 0; i < o->len; i++) {
      sp_sym k = o->order[i];
      sp_int oi = sp_SymPolyHash_find_slot(o, k);
      if (oi >= 0) sp_SymPolyHash_set(h, k, o->vals[oi]);
    }
  }
  return h;
}
static sp_bool sp_sym_poly_hash_eq_impl(sp_SymPolyHash *a, sp_SymPolyHash *b, sp_bool eql) {
  if (a == b) return TRUE;
  if (!a || !b || a->len != b->len) return FALSE;
  if (a->len == 0) return TRUE;
  if (a->ident != b->ident) return FALSE;
  SP_GC_ROOT(a); SP_GC_ROOT(b);
  if (SP_LIKELY(sp_poly_hash_no_eq_hooks())) {
    for (sp_int i = 0; i < a->len; i++) {
      sp_sym k = a->order[i];
      sp_int ai = sp_SymPolyHash_find_slot(a, k);
      if (ai < 0) continue;
      sp_int bi = sp_SymPolyHash_find_slot(b, k);
      if (bi < 0) return FALSE;
      if (!sp_poly_fast_eq_no_hooks(a->vals[ai], b->vals[bi], eql)) return FALSE;
    }
    return TRUE;
  }
  for (sp_int i = 0; i < a->len; i++) {
    sp_sym k = a->order[i];
    sp_int ai = sp_SymPolyHash_find_slot(a, k);
    if (ai < 0) continue;
    sp_int bi = sp_SymPolyHash_find_slot(b, k);
    if (bi < 0) return FALSE;
    sp_RbVal va = a->vals[ai], vb = b->vals[bi];
    if (sp_poly_val_no_cb(va) && sp_poly_val_no_cb(vb)) {
      if (!sp_poly_prim_eq(va, vb, eql)) return FALSE;
      continue;
    }
    sp_int rem = a->len - i;
    sp_IntArray *ks = sp_IntArray_new_cap(rem);
    SP_GC_ROOT(ks);
    while (SP_UNLIKELY(ks->cap < rem)) sp_IntArray_set_cap(ks, rem);
    memcpy(ks->data, a->order + i, (size_t)rem * sizeof(sp_int));
    ks->len = rem;
    if (!(eql ? sp_poly_rb_eql(va, vb) : sp_poly_rb_equal(va, vb))) return FALSE;
    for (sp_int j = 1; j < ks->len; j++) {
      sp_sym kj = (sp_sym)ks->data[j];
      sp_int aj = sp_SymPolyHash_find_slot(a, kj);
      if (aj < 0) continue;
      sp_int bj = sp_SymPolyHash_find_slot(b, kj);
      if (bj < 0) return FALSE;
      if (!(eql ? sp_poly_rb_eql(a->vals[aj], b->vals[bj]) : sp_poly_rb_equal(a->vals[aj], b->vals[bj]))) return FALSE;
    }
    return TRUE;
  }
  return TRUE;
}
sp_bool sp_SymPolyHash_eq(sp_SymPolyHash *a, sp_SymPolyHash *b) {
  return sp_sym_poly_hash_eq_impl(a, b, FALSE);
}
void sp_PolyPolyHash_init_cap(sp_PolyPolyHash *h, sp_int cap) {
  sp_PolyPolyHash_alloc_buf(h, cap, 1);
  h->cap = cap;
  h->mask = cap - 1;
  h->len = 0;
  h->default_v = sp_box_nil();
  h->ident = FALSE;
  h->mod_gen = 0;
  sp_gc_payload_resize(h, 0, (size_t)cap * SP_POLYPOLYHASH_SLOT);
}
void sp_PolyPolyHash_init_embedded(sp_PolyPolyHash*h){sp_PolyPolyHash_init_cap(h,SP_HASH_INIT_CAP);}
sp_PolyPolyHash*sp_PolyPolyHash_new(void){sp_PolyPolyHash*h=(sp_PolyPolyHash*)sp_gc_alloc(sizeof(sp_PolyPolyHash),sp_PolyPolyHash_fin,sp_PolyPolyHash_scan);sp_PolyPolyHash_init_embedded(h);return h;}
sp_PolyPolyHash*sp_PolyPolyHash_new_cap(sp_int n){sp_PolyPolyHash*h=(sp_PolyPolyHash*)sp_gc_alloc(sizeof(sp_PolyPolyHash),sp_PolyPolyHash_fin,sp_PolyPolyHash_scan);sp_PolyPolyHash_init_cap(h,sp_hash_cap_for(n));return h;}
sp_PolyPolyHash*sp_PolyPolyHash_new_with_default(sp_RbVal d){SP_GC_ROOT_RBVAL(d);sp_PolyPolyHash*h=sp_PolyPolyHash_new();h->default_v=d;return h;}
sp_PolyPolyHash*sp_PolyPolyHash_new_dproc(sp_polypoly_dproc_t fn,void*self){sp_PolyPolyHash*h=sp_PolyPolyHash_new();h->dproc=fn;h->dproc_self=self;return h;}
void sp_PolyPolyHash_grow(sp_PolyPolyHash *h) {
  sp_int oc = h->cap, olen = h->len;
  if (oc > INTPTR_MAX / 2 || (uintmax_t)(oc * 2) > SIZE_MAX / SP_POLYPOLYHASH_SLOT) sp_oom_die();
  sp_int nc = oc * 2;
  sp_RbVal *ok = h->keys, *ov = h->vals;
  sp_int *ohs = h->hs, *oord = h->order;
  sp_PolyPolyHash_alloc_buf(h, nc, 1);
  h->cap = nc;
  h->mask = nc - 1;
  for (sp_int i = 0; i < olen; i++) {
    sp_int oi = oord[i];
    sp_int idx = (sp_int)(ohs[oi] & h->mask);
    while (h->occ[idx]) idx = (idx + 1) & h->mask;
    h->keys[idx] = ok[oi];
    h->vals[idx] = ov[oi];
    h->hs[idx] = ohs[oi];
    h->occ[idx] = TRUE;
    h->order[i] = idx;
  }
  h->mod_gen++;
  sp_pl_free(ok);
  sp_gc_payload_resize(h, (size_t)oc * SP_POLYPOLYHASH_SLOT, (size_t)nc * SP_POLYPOLYHASH_SLOT);
}
SP_NOINLINE sp_RbVal sp_PolyPolyHash_miss(sp_PolyPolyHash*h,sp_RbVal k){if(h->dproc)return h->dproc(h,k,h->dproc_self);return h->default_v;}
sp_bool sp_PolyPolyHash_has_value(sp_PolyPolyHash*h,sp_RbVal v){if (SP_UNLIKELY(!h)) sp_nil_recv("value?");SP_GC_ROOT(h);SP_GC_ROOT_RBVAL(v);for(sp_int i=0;i<h->len;i++)if(sp_poly_rb_equal(h->vals[h->order[i]],v))return TRUE;return FALSE;}
sp_RbVal sp_poly_call_aref_kw(sp_RbVal v, sp_RbVal arg, int kwpos) {
  _sp_proc_poly_args[0] = arg;
  sp_int slot = sp_poly_slot_i(arg);
  return sp_poly_callable_call_kw(v, 1, &slot, kwpos);
}
sp_RbVal sp_poly_call_aref(sp_RbVal v, sp_RbVal arg) {
  return sp_poly_call_aref_kw(v, arg, 1);
}
sp_RbVal sp_poly_call_aref_held(sp_RbVal v, sp_RbVal arg) {
  SP_GC_ROOT_RBVAL(arg);
  return sp_poly_call_aref(v, arg);
}
sp_RbVal sp_poly_index_kw(sp_RbVal recv, sp_RbVal idx) {
  if (recv.tag == SP_TAG_OBJ && recv.v.p && recv.cls_id == SP_BUILTIN_PROC) {
    SP_GC_ROOT_RBVAL(idx);
    return sp_poly_call_aref_kw(recv, idx, 2);
  }
  return sp_poly_index_poly(recv, idx);
}
sp_RbVal sp_poly_to_h_subject(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0 && v.v.p && sp_obj_to_h_fn) {
    sp_RbVal h = sp_obj_to_h_fn(v);
    if (h.tag == SP_TAG_OBJ && h.cls_id == SP_BUILTIN_SYM_POLY_HASH) return h;
  }
  return v;
}
sp_RbVal sp_marv_hash_new(void) { return sp_box_obj(sp_PolyPolyHash_new(), SP_BUILTIN_POLY_POLY_HASH); }
void sp_PolyPolyHash_update(sp_PolyPolyHash *a, sp_PolyPolyHash *b) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("update"); if (!b || a == b) return;
  SP_GC_ROOT(a); SP_GC_ROOT(b);
  for (sp_int i = 0; i < b->len; i++) {
    sp_int idx = b->order[i];
    sp_PolyPolyHash_set(a, b->keys[idx], b->vals[idx]);
  }
}
void sp_marv_hash_set(sp_RbVal h, sp_RbVal k, sp_RbVal v) { sp_PolyPolyHash_set((sp_PolyPolyHash *)h.v.p, k, v); }
void sp_marv_hash_set_default(sp_RbVal h, sp_RbVal d) {
  sp_gc_wb(h.v.p);
  ((sp_PolyPolyHash *)h.v.p)->default_v = d;
}
sp_PolyPolyHash *sp_PolyPolyHash_rehash(sp_PolyPolyHash *h) {
  if (SP_UNLIKELY(!h)) sp_nil_recv("rehash");
  if (sp_gc_is_frozen(h)) sp_raise_frozen_hash_at(h, SP_BUILTIN_POLY_POLY_HASH);
  if (h->len == 0) return h;
  SP_GC_ROOT(h);
  sp_PolyPolyHash *t = sp_PolyPolyHash_new_cap(h->len);
  SP_GC_ROOT(t);
  t->ident = h->ident;
  sp_RbVal k = sp_box_nil(), v = sp_box_nil();
  SP_GC_ROOT_RBVAL(k); SP_GC_ROOT_RBVAL(v);
  for (sp_int i = 0; i < h->len; i++) {
    sp_int oi = h->order[i];
    k = h->keys[oi];
    v = h->vals[oi];
    sp_int hs = sp_hash_slot(sp_pph_hash_key(t, k));
    if (SP_UNLIKELY(t->len * 2 >= t->cap)) sp_PolyPolyHash_grow(t);
    sp_int idx = (sp_int)(hs & t->mask);
    sp_bool hit = FALSE;
    while (t->occ[idx]) {
      if (t->hs[idx] == hs && sp_pph_eql_key(t, t->keys[idx], k)) {
        sp_gc_wb((void *)t);
        t->vals[idx] = v;
        hit = TRUE;
        break;
      }
      idx = (idx + 1) & t->mask;
    }
    if (!hit) {
      sp_gc_wb((void *)t);
      t->keys[idx] = k;
      t->vals[idx] = v;
      t->hs[idx] = hs;
      t->occ[idx] = TRUE;
      t->order[t->len++] = idx;
      t->mod_gen++;
    }
  }
  if (h->ident != t->ident) sp_raise_cls("RuntimeError", "compare_by_identity during iteration");
  if (sp_gc_is_frozen(h)) sp_raise_frozen_hash_at(h, SP_BUILTIN_POLY_POLY_HASH);
  sp_gc_wb((void *)h);
  sp_pl_free(h->keys);
  sp_gc_payload_resize(h, (size_t)h->cap * SP_POLYPOLYHASH_SLOT, (size_t)t->cap * SP_POLYPOLYHASH_SLOT);
  sp_gc_payload_resize(t, (size_t)t->cap * SP_POLYPOLYHASH_SLOT, 0);
  h->keys = t->keys; h->vals = t->vals; h->hs = t->hs; h->order = t->order; h->occ = t->occ;
  h->len = t->len; h->cap = t->cap; h->mask = t->mask;
  h->mod_gen++;
  t->keys = NULL; t->vals = NULL; t->hs = NULL; t->order = NULL; t->occ = NULL;
  t->len = 0; t->cap = 0;
  return h;
}
sp_SymPolyHash*sp_SymPolyHash_compare_by_identity(sp_SymPolyHash*h){if (SP_UNLIKELY(!h)) sp_nil_recv("compare_by_identity"); if (h->ident)return h;if(sp_gc_is_frozen(h))sp_raise_frozen_hash_at(h,SP_BUILTIN_SYM_POLY_HASH);h->ident=TRUE;return h;}
sp_PolyPolyHash*sp_PolyPolyHash_compare_by_identity(sp_PolyPolyHash*h){if (SP_UNLIKELY(!h)) sp_nil_recv("compare_by_identity"); if (h->ident)return h;if(sp_gc_is_frozen(h))sp_raise_frozen_hash_at(h,SP_BUILTIN_POLY_POLY_HASH);h->ident=TRUE;if(h->len>0)sp_PolyPolyHash_rehash(h);return h;}

/* ---- Enumerable on a builtin Array, Hash, Range or Enumerator receiver,
   driven by a real sp_Proc (the header's sp_poly_enum_proc) ----
   The walk itself does not depend on the program: only sum { } adds, and
   Integer addition is the generated unit's (its overflow mode), so the unit
   hands its own sp_poly_add in as `add`. */
/* Range#min / #max with a block refuse what they cannot walk before asking
   the block, as CRuby's do: a beginless Range, and an endless one for max */
static void sp_penum_minmax_range_ck(sp_RbVal recv, int is_max) {
  if (!(recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_RANGE && recv.v.p)) return;
  sp_Range *r = (sp_Range *)recv.v.p;
  if (r->nobeg)
    sp_raise_cls("RangeError", is_max ? "cannot get the maximum of beginless range with custom comparison method"
                                      : "cannot get the minimum of beginless range");
  if (is_max && r->noend) sp_raise_cls("RangeError", "cannot get the maximum of endless range");
}
static void sp_poly_arr_store_kept(sp_RbVal recv, sp_int i2, sp_RbVal elem) {
  if (recv.tag != SP_TAG_OBJ || !recv.v.p) return;
  switch (recv.cls_id) {
    case SP_BUILTIN_POLY_ARRAY:
      sp_PolyArray_set((sp_PolyArray *)recv.v.p, i2, elem);
      return;
    case SP_BUILTIN_INT_ARRAY: {
      sp_IntArray *a = (sp_IntArray *)recv.v.p;
      if (SP_LIKELY(elem.tag == SP_TAG_INT)) sp_IntArray_set(a, i2, elem.v.i);
      else sp_IntArray_set_nil(a, i2);
      return;
    }
    case SP_BUILTIN_SYM_ARRAY: {
      sp_IntArray *a = (sp_IntArray *)recv.v.p;
      if (SP_UNLIKELY(a->frozen)) sp_raise_frozen_array_at(a, SP_BUILTIN_SYM_ARRAY);
      sp_IntArray_set(a, i2, elem.tag == SP_TAG_SYM ? elem.v.i : (sp_int)(sp_sym)-1);
      return;
    }
    case SP_BUILTIN_FLT_ARRAY: {
      sp_FloatArray *a = (sp_FloatArray *)recv.v.p;
      if (SP_LIKELY(elem.tag == SP_TAG_FLT)) sp_FloatArray_set(a, i2, elem.v.f);
      else sp_FloatArray_set_nil(a, i2);
      return;
    }
    case SP_BUILTIN_STR_ARRAY: {
      sp_StrArray *a = (sp_StrArray *)recv.v.p;
      sp_strelem se = (elem.tag == SP_TAG_OBJ && elem.cls_id == SP_BUILTIN_STRBUF) ? (sp_strelem)elem.v.p : NULL;
      if (SP_LIKELY(!a->frozen && (uint64_t)i2 < (uint64_t)a->len)) {
        sp_gc_wb((void *)a);
        a->data[i2] = se;
      } else {
        sp_StrArray_set_e(a, i2, se);
      }
      return;
    }
    case SP_BUILTIN_PTR_ARRAY: {
      sp_PtrArray *a = (sp_PtrArray *)recv.v.p;
      void *ptr = elem.tag == SP_TAG_NIL ? NULL : elem.v.p;
      if (SP_LIKELY(!a->frozen && (uint64_t)i2 < (uint64_t)a->len)) {
        sp_gc_wb((void *)a);
        a->data[i2] = ptr;
      } else {
        sp_PtrArray_set_grow(a, i2, ptr);
      }
      return;
    }
  }
}
static void sp_poly_arr_compact_tail(sp_RbVal recv, sp_int i1, sp_int i2) {
  if (recv.tag != SP_TAG_OBJ || !recv.v.p) return;
  sp_int len = sp_poly_arr_len(recv);
  if (i2 >= len || i2 >= i1) return;
  if (sp_poly_array_frozen(recv)) sp_raise_frozen_array_at(recv.v.p, recv.cls_id);
  sp_int tail = i1 < len ? len - i1 : 0;
  sp_int new_len = i2 + tail;
  switch (recv.cls_id) {
    case SP_BUILTIN_POLY_ARRAY: {
      sp_PolyArray *a = (sp_PolyArray *)recv.v.p;
      if (tail > 0) {
        sp_gc_wb((void *)a);
        memmove(a->data + i2, a->data + i1, (size_t)tail * sizeof(sp_RbVal));
      }
      a->len = new_len;
      return;
    }
    case SP_BUILTIN_INT_ARRAY:
    case SP_BUILTIN_SYM_ARRAY: {
      sp_IntArray *a = (sp_IntArray *)recv.v.p;
      if (tail > 0) {
        memmove(a->data + a->start + i2, a->data + a->start + i1, (size_t)tail * sizeof(sp_int));
        if (SP_UNLIKELY(a->nilbits))
          SP_NILBITS_MOVE_A(a, a->cap, a->start + i1, a->start + i2, tail);
      }
      if (SP_UNLIKELY(a->nilbits))
        sp_nilbits_clear_range(a->nilbits, a->start + new_len, a->start + len);
      a->len = new_len;
      return;
    }
    case SP_BUILTIN_FLT_ARRAY: {
      sp_FloatArray *a = (sp_FloatArray *)recv.v.p;
      if (tail > 0) {
        memmove(a->data + i2, a->data + i1, (size_t)tail * sizeof(sp_float));
        if (SP_UNLIKELY(a->nilbits))
          SP_NILBITS_MOVE_A(a, a->cap, i1, i2, tail);
      }
      if (SP_UNLIKELY(a->nilbits))
        sp_nilbits_clear_range(a->nilbits, new_len, len);
      a->len = new_len;
      return;
    }
    case SP_BUILTIN_STR_ARRAY: {
      sp_StrArray *a = (sp_StrArray *)recv.v.p;
      if (tail > 0) {
        sp_gc_wb((void *)a);
        memmove(a->data + i2, a->data + i1, (size_t)tail * sizeof(sp_strelem));
      }
      a->len = new_len;
      return;
    }
    case SP_BUILTIN_PTR_ARRAY: {
      sp_PtrArray *a = (sp_PtrArray *)recv.v.p;
      if (tail > 0) {
        sp_gc_wb((void *)a);
        memmove(a->data + i2, a->data + i1, (size_t)tail * sizeof(void *));
      }
      a->len = new_len;
      return;
    }
  }
}
sp_RbVal sp_poly_enum_proc_add(sp_RbVal recv, int op, sp_Proc *blk, sp_RbVal (*add)(sp_RbVal, sp_RbVal)) {
  if (op == SP_PENUM_MAP_BANG || op == SP_PENUM_SORT_BY_BANG) {
    if (!(recv.tag == SP_TAG_OBJ && recv.v.p && sp_poly_is_array_kind(recv.cls_id))) {
      sp_raise_nomethod(sp_nomethod_msg(op == SP_PENUM_MAP_BANG ? "map!" : "sort_by!", recv));
      return sp_box_nil();
    }
    SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT(blk);
    /* frozen is refused before the block runs */
    if (sp_poly_array_frozen(recv)) sp_raise_frozen_array_at(recv.v.p, recv.cls_id);
    if (op == SP_PENUM_SORT_BY_BANG) {
      sp_RbVal sorted = sp_poly_enum_proc_add(recv, SP_PENUM_SORT_BY, blk, add); SP_GC_ROOT_RBVAL(sorted);
      sp_poly_replace_any(recv, sorted);
      return recv;
    }
    /* each element replaced by the block's answer for it, read at its step */
    for (sp_int i = 0; i < sp_poly_length(recv); i++) {
      sp_RbVal v = sp_penum_call1(blk, sp_poly_arr_get(recv, i)); SP_GC_ROOT_RBVAL(v);
      sp_poly_arr_set(recv, i, v);
    }
    return recv;
  }
  if (op >= SP_PENUM_SELECT_BANG && op <= SP_PENUM_FILTER_BANG) {
    const char *opname = op == SP_PENUM_SELECT_BANG ? "select!" : op == SP_PENUM_FILTER_BANG ? "filter!" :
                         op == SP_PENUM_REJECT_BANG ? "reject!" : op == SP_PENUM_KEEP_IF ? "keep_if" : "delete_if";
    if (op == SP_PENUM_FILTER_BANG) op = SP_PENUM_SELECT_BANG;
    int keep = op == SP_PENUM_SELECT_BANG || op == SP_PENUM_KEEP_IF;   /* the block says keep */
    int nil_if_same = op == SP_PENUM_SELECT_BANG || op == SP_PENUM_REJECT_BANG;
    SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT(blk);
    int is_hash = recv.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(recv.cls_id);
    if (!is_hash && !(recv.tag == SP_TAG_OBJ && sp_poly_is_array_kind(recv.cls_id))) {
      sp_raise_nomethod(sp_nomethod_msg(opname, recv));
      return sp_box_nil();
    }
    /* frozen is refused before the block runs */
    if (is_hash && sp_gc_is_frozen(recv.v.p)) sp_raise_frozen_hash_at(recv.v.p, recv.cls_id);
    if (!is_hash && sp_poly_array_frozen(recv)) sp_raise_frozen_array_at(recv.v.p, recv.cls_id);
    if (is_hash) {
      /* walk a copy of the entries and remove as the block decides, so a
         break keeps what went before it and the block may change the
         receiver without the walk reading past its end */
      sp_PolyArray *snap = sp_PolyArray_new(); SP_GC_ROOT(snap);
      sp_int n = sp_poly_length(recv);
      for (sp_int i = 0; i < n; i++) {
        sp_RbVal k, v;
        sp_poly_hash_pair(recv, i, &k, &v);
        sp_PolyArray_push(snap, k);
        sp_PolyArray_push(snap, v);
      }
      sp_int removed = 0;
      for (sp_int i = 0; i + 1 < snap->len; i += 2) {
        sp_RbVal ans = sp_penum_call2(blk, snap->data[i], snap->data[i + 1]);
        if (sp_poly_truthy(ans) != keep && sp_poly_has_key(recv, snap->data[i])) {
          sp_poly_delete_key(recv, snap->data[i]);
          removed++;
        }
      }
      return (nil_if_same && removed == 0) ? sp_box_nil() : recv;
    }
    /* Array: O(N) two-cursor in-place compaction (i1 read, i2 write), with
       unwind ensure shifting the unprocessed tail [i1..len-1] down to i2. */
    if (!recv.v.p) return nil_if_same ? sp_box_nil() : recv;
    sp_RbVal elem = sp_box_nil(); SP_GC_ROOT_RBVAL(elem);
    const char *ecls = NULL, *emsg = NULL; void *eobj = NULL;
    SP_GC_ROOT_STR(emsg); SP_GC_ROOT(eobj);
    volatile sp_int u_i1 = 0, u_i2 = 0;
    volatile int excf = 0;
    sp_exc_check_depth();
    sp_exc_rootmark[sp_exc_top] = sp_gc_nroots; sp_rescue_mark[sp_exc_top] = sp_rescue_sp;
    sp_exc_msg[sp_exc_top] = 0; sp_exc_obj[sp_exc_top] = 0; sp_exc_top++;
    if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
      sp_int i1 = 0, i2 = 0;
      for (; i1 < sp_poly_arr_len(recv); i1++) {
        elem = sp_poly_arr_get(recv, i1);
        u_i1 = i1; u_i2 = i2;
        sp_RbVal ans = sp_penum_call1(blk, elem);
        if (sp_poly_truthy(ans) != keep) continue;
        if (i1 != i2) sp_poly_arr_store_kept(recv, i2, elem);
        i2++;
      }
      u_i1 = i1; u_i2 = i2;
      sp_exc_top--;
    }
    else {
      sp_exc_top--;
      sp_gc_nroots = sp_exc_rootmark[sp_exc_top]; sp_rescue_sp = sp_rescue_mark[sp_exc_top];
      if (sp_unwind_kind == SP_UNWIND_NONE) {
        excf = 1; emsg = sp_exc_msg[sp_exc_top]; ecls = sp_exc_cls[sp_exc_top]; eobj = sp_exc_obj[sp_exc_top];
      }
    }
    {
      sp_unwind_state uw = sp_unwind_pause();
      SP_GC_ROOT_RBVAL(uw.value);
      void *ic_prev = sp_inflight_cause;
      void *ic_guard SP_CLEANUP(sp_inflight_restore) = ic_prev; (void)ic_guard;
      if (excf && u_i2 < u_i1 && u_i2 < sp_poly_arr_len(recv) && sp_poly_array_frozen(recv))
        sp_inflight_cause = sp_exc_ensure_obj(&eobj, &emsg, ecls);
      sp_poly_arr_compact_tail(recv, u_i1, u_i2);
      sp_unwind_restore(&uw);
    }
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    if (excf) { sp_pending_exc_obj = eobj; sp_reraise_continues = 1; sp_raise_cls(ecls, emsg); }
    return (nil_if_same && u_i2 == u_i1) ? sp_box_nil() : recv;
  }
  if (op >= SP_PENUM_TRANSFORM_KEYS && op <= SP_PENUM_TRANSFORM_VALUES_BANG) {
    int keys = op == SP_PENUM_TRANSFORM_KEYS || op == SP_PENUM_TRANSFORM_KEYS_BANG;
    int bang = op == SP_PENUM_TRANSFORM_KEYS_BANG || op == SP_PENUM_TRANSFORM_VALUES_BANG;
    if (recv.tag != SP_TAG_OBJ || !sp_poly_is_hash_kind(recv.cls_id)) {
      sp_raise_nomethod(sp_nomethod_msg(keys ? (bang ? "transform_keys!" : "transform_keys")
                                             : (bang ? "transform_values!" : "transform_values"), recv));
      return sp_box_nil();
    }
    SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT(blk);
    if (bang && sp_gc_is_frozen(recv.v.p)) sp_raise_frozen_hash_at(recv.v.p, recv.cls_id);
    sp_PolyPolyHash *out = sp_PolyPolyHash_new(); SP_GC_ROOT(out);
    for (sp_int i = 0; i < sp_poly_length(recv); i++) {   /* the block may change it */
      sp_RbVal k, v;
      sp_poly_hash_pair(recv, i, &k, &v);
      SP_GC_ROOT_RBVAL(k); SP_GC_ROOT_RBVAL(v);
      if (keys) sp_PolyPolyHash_set(out, sp_penum_call1(blk, k), v);
      else sp_PolyPolyHash_set(out, k, sp_penum_call1(blk, v));
    }
    sp_RbVal r = sp_box_obj(out, SP_BUILTIN_POLY_POLY_HASH);
    return bang ? sp_poly_hash_replace(recv, r, 1) : r;
  }
  if (op == SP_PENUM_TO_H) {
    /* Hash#to_h yields the key and the value as two values, where map
       yields the pair as one: a one-parameter block takes the key */
    if (recv.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(recv.cls_id)) {
      SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT(blk);
      sp_PolyArray *hp = sp_PolyArray_new(); SP_GC_ROOT(hp);
      for (sp_int i = 0; i < sp_poly_length(recv); i++) {   /* the block may change it */
        sp_RbVal k, v;
        sp_poly_hash_pair(recv, i, &k, &v);
        SP_GC_ROOT_RBVAL(k); SP_GC_ROOT_RBVAL(v);
        sp_PolyArray_push(hp, sp_penum_call2(blk, k, v));
      }
      return sp_poly_to_h_val(sp_box_obj(hp, SP_BUILTIN_POLY_ARRAY));
    }
    sp_RbVal pairs = sp_poly_enum_proc_add(recv, SP_PENUM_MAP, blk, add);
    SP_GC_ROOT_RBVAL(pairs);
    return sp_poly_to_h_val(pairs);
  }
  SP_GC_ROOT_RBVAL(recv);
  /* a boxed IO is walked as its line Enumerator; each_with_index and
     reverse_each return the IO itself, and map and count run as each line is read */
  sp_RbVal self = recv; SP_GC_ROOT_RBVAL(self);
  /* The block is this loop's only handle on its own captures: the caller's
     temp holding it can be dead by now, and everything the block
     accumulates into hangs off its capture cells. Rooted here, before the
     line Enumerator below allocates, rather than in sp_penum_call1, which
     runs per element. */
  SP_GC_ROOT(blk);
  int io_lines = sp_poly_io_lines_p(recv);
  recv = sp_poly_io_as_lines(recv);
  /* sp_poly_arr_len_ex / sp_poly_each_elem, the pair the spliced poly-each
     loop uses: they render a Hash entry as a boxed [k, v] pair, so a hash
     receiver walks its entries here exactly as it would there. */
  /* An Enumerator walks the items it yields. A step that yields several
     values is one packed item; map and the predicates hand a one-param block
     its first value, as CRuby's multi-value yield does, where select, find
     and sort_by hand it the packed Array. */
  /* each_pair / each_key / each_value are Hash methods: any other receiver
     reaching the dispatch's builtin arm has no such method */
  if ((op == SP_PENUM_EACH_PAIR || op == SP_PENUM_EACH_KEY || op == SP_PENUM_EACH_VALUE) &&
      !(recv.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(recv.cls_id))) {
    sp_raise_nomethod(sp_nomethod_msg(op == SP_PENUM_EACH_PAIR ? "each_pair" :
                                      op == SP_PENUM_EACH_KEY ? "each_key" : "each_value", self));
    return sp_box_nil();
  }
  /* a Float Range cannot be walked (from Float, or from NilClass when it is
     beginless): CRuby's TypeError, as the inline walk raises it
     (sp_poly_iter_check) */
  if (recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_FLOAT_RANGE && recv.v.p) {
    sp_frange_iter_raise(*(sp_FloatRange *)recv.v.p, 0);
    return sp_box_nil();
  }
  /* a String Range (a Range of Symbols too) walks its members */
  sp_RbVal walk = recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_STR_RANGE ? sp_poly_iter_subject(recv) : recv;
  sp_bool first_of_pair = FALSE, spread_pair = FALSE;
  int pair = sp_poly_yields_pair(recv);
  if (recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_ENUMERATOR) {
    /* a generator's each hands the block's value back to its y.yield */
    if (op == SP_PENUM_EACH && blk && sp_enum_collector_op(recv) == SP_ENUM_GEN_OP)
      return sp_enum_gen_each((sp_Enumerator *)recv.v.p, blk);
    first_of_pair = sp_poly_yields_pair(recv) && blk && blk->arity == 1 &&
      (op == SP_PENUM_MAP || op == SP_PENUM_FIND_INDEX || op == SP_PENUM_COUNT ||
       op == SP_PENUM_ANY || op == SP_PENUM_ALL || op == SP_PENUM_NONE);
    /* a `|*r|` block of map takes the values spread */
    spread_pair = sp_poly_yields_pair(recv) && blk && blk->arity < 0 && op == SP_PENUM_MAP;
    walk = sp_poly_iter_walk(recv);
    /* The names that can stop early run the block as each item is pulled,
       so an endless generator stops where CRuby's does. */
    if (sp_enum_is_walker(walk) &&
        (op == SP_PENUM_EACH || op == SP_PENUM_EACH_WITH_INDEX || op == SP_PENUM_FIND ||
         op == SP_PENUM_FIND_INDEX || op == SP_PENUM_ANY || op == SP_PENUM_ALL ||
         op == SP_PENUM_NONE || (io_lines && (op == SP_PENUM_MAP || op == SP_PENUM_COUNT)))) {
      SP_GC_ROOT_RBVAL(walk);
      sp_PolyArray *mapped = op == SP_PENUM_MAP ? sp_PolyArray_new() : NULL; SP_GC_ROOT(mapped);
      sp_int k = 0;
      for (sp_int i = 0; i < sp_poly_arr_len_ex(walk); i++) {
        sp_RbVal e = sp_enum_walk_step(walk, i);
        sp_RbVal a = first_of_pair ? sp_yielded_first(pair, e) : sp_enum_step_item(pair, e);
        SP_GC_ROOT_RBVAL(a);
        switch (op) {
          case SP_PENUM_EACH: sp_penum_call1(blk, a); break;
          case SP_PENUM_EACH_WITH_INDEX: sp_penum_call2(blk, a, sp_box_int(i)); break;
          case SP_PENUM_FIND: if (sp_poly_truthy(sp_penum_call1(blk, a))) return a; break;
          case SP_PENUM_FIND_INDEX: if (sp_poly_truthy(sp_penum_call1(blk, a))) return sp_box_int(i); break;
          case SP_PENUM_ANY: if (sp_poly_truthy(SP_PENUM_TEST(blk, a))) { sp_enum_walk_close(walk); return sp_box_bool(TRUE); } break;
          case SP_PENUM_ALL: if (!sp_poly_truthy(SP_PENUM_TEST(blk, a))) { sp_enum_walk_close(walk); return sp_box_bool(FALSE); } break;
          case SP_PENUM_NONE: if (sp_poly_truthy(SP_PENUM_TEST(blk, a))) { sp_enum_walk_close(walk); return sp_box_bool(FALSE); } break;
          case SP_PENUM_MAP: sp_PolyArray_push(mapped, sp_penum_call1(blk, a)); break;
          case SP_PENUM_COUNT: if (sp_poly_truthy(sp_penum_call1(blk, a))) k++; break;
        }
      }
      if (op == SP_PENUM_MAP) return sp_box_poly_array(mapped);
      if (op == SP_PENUM_COUNT) return sp_box_int(k);
      /* each answers what the Enumerator's walk does (its body's value, or
         its source), each_with_index the Enumerator */
      if (op == SP_PENUM_EACH) return sp_poly_each_walk_answer(recv, walk);
      if (op == SP_PENUM_EACH_WITH_INDEX) return self;
      if (op == SP_PENUM_FIND || op == SP_PENUM_FIND_INDEX) return sp_box_nil();
      return sp_box_bool(op != SP_PENUM_ANY);
    }
  }
  SP_GC_ROOT_RBVAL(walk);
  /* a program object that is Enumerable walks the elements its #each
     yields, which may not be what its own #to_a answers; one without that
     hook walks its #to_a, as sp_poly_arr_recv does (#3761) */
  if (sp_poly_is_user_obj(walk) && walk.v.p) {
    sp_RbVal a = sp_obj_walk_a(walk);
    if (a.tag == SP_TAG_OBJ) walk = a;
  }
  /* An Array is walked live, as CRuby's Array methods walk it: the length
     and the element are read at every step, so the block sees what it
     appends to the receiver (`args.each { args.concat more }`) or removes
     from it. A Hash's entries, a Range's members and an Enumerator's items
     are walked from a copy taken before the block runs. */
  int live = recv.tag == SP_TAG_OBJ && sp_poly_is_array_kind(recv.cls_id);
  if (op == SP_PENUM_MIN || op == SP_PENUM_MAX) sp_penum_minmax_range_ck(recv, op == SP_PENUM_MAX);
  sp_int n = live ? 0 : sp_poly_arr_len_ex(walk);
  sp_PolyArray *src = sp_PolyArray_new(); SP_GC_ROOT(src);
  /* a walker's length is only what it has pulled so far, so it is read
     again at each step until the source runs out */
  if (!live && sp_enum_is_walker(walk)) {
    for (sp_int i = 0; i < sp_poly_arr_len_ex(walk); i++) {
      sp_RbVal e = sp_enum_walk_step(walk, i);
      sp_PolyArray_push(src, first_of_pair || spread_pair ? e : sp_enum_step_item(pair, e));
    }
    n = src->len;
  }
  else
    for (sp_int i = 0; i < n; i++) sp_PolyArray_push(src, sp_poly_each_elem(walk, i));
  if (first_of_pair)
    for (sp_int i = 0; i < n; i++) { sp_gc_wb((void *)src); src->data[i] = sp_yielded_first(pair, src->data[i]); }
  /* the element being handed to the block, rooted: walked live, the array
     is its only other holder, and the block may remove it and allocate
     while its parameter still reads it */
  sp_RbVal cur = sp_box_nil(); SP_GC_ROOT_RBVAL(cur);
#define SP_PENUM_LEN (live ? sp_poly_arr_len(walk) : n)
#define SP_PENUM_AT(i) (cur = live ? sp_poly_arr_get(walk, (i)) : src->data[(i)])
  switch (op) {
    case SP_PENUM_EACH:
      for (sp_int i = 0; i < SP_PENUM_LEN; i++) sp_penum_call1(blk, SP_PENUM_AT(i));
      /* Array#each answers the receiver; an Enumerator's each, its source */
      return sp_poly_each_answer(recv);
    case SP_PENUM_EACH_WITH_INDEX:
      for (sp_int i = 0; i < SP_PENUM_LEN; i++) sp_penum_call2(blk, SP_PENUM_AT(i), sp_box_int(i));
      return self;
    case SP_PENUM_EACH_PAIR:
      for (sp_int i = 0; i < n; i++) sp_penum_call1(blk, src->data[i]);
      return recv;
    case SP_PENUM_EACH_KEY: case SP_PENUM_EACH_VALUE:
      /* a Hash entry is a boxed [k, v] pair (sp_poly_each_elem) */
      for (sp_int i = 0; i < n; i++)
        sp_penum_call1(blk, sp_poly_arr_get(src->data[i], op == SP_PENUM_EACH_KEY ? 0 : 1));
      return recv;
    case SP_PENUM_REVERSE_EACH:
      /* from the last element down; a block that shortens the receiver
         moves the walk to its new end, and what it appends is not reached */
      for (sp_int i = SP_PENUM_LEN - 1; i >= 0; i--) {
        sp_penum_call1(blk, SP_PENUM_AT(i));
        if (live && sp_poly_arr_len(walk) < i) i = sp_poly_arr_len(walk);
      }
      return self;
    case SP_PENUM_UNIQ: {
      /* Array#uniq with <= 1 elements returns a copy without yielding or hashing
         (CRuby's rb_ary_uniq); Enumerable#uniq still yields and hashes. */
      sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
      if (live) {
        sp_int alen = sp_poly_arr_len(walk);
        if (alen <= 1) {
          if (alen == 1) sp_PolyArray_push(out, sp_poly_arr_get(walk, 0));
          return sp_box_poly_array(out);
        }
      }
      /* the first element of each block value, in order, keyed by #hash/#eql? */
      sp_EqlSet seen = { NULL }; SP_GC_ROOT(seen.vals); SP_GC_ROOT(seen.tbl);
      sp_eqlset_init(&seen);
      sp_RbVal e = sp_box_nil(), k = sp_box_nil();
      SP_GC_ROOT_RBVAL(e); SP_GC_ROOT_RBVAL(k);
      for (sp_int i = 0; i < SP_PENUM_LEN; i++) {
        e = SP_PENUM_AT(i);
        k = sp_penum_call1(blk, e);
        if (sp_eqlset_insert(&seen, k)) sp_PolyArray_push(out, e);
      }
      return sp_box_poly_array(out);
    }
    case SP_PENUM_MAP: {
      sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
      for (sp_int i = 0; i < SP_PENUM_LEN; i++) {
        sp_RbVal e = SP_PENUM_AT(i);
        if (spread_pair && sp_yielded_packed(pair, e)) {
          _sp_proc_poly_ret = sp_box_nil();
          sp_proc_call_spread(blk, sp_poly_is_empty_step(e) ? sp_box_poly_array(sp_PolyArray_new()) : e, 0);
          sp_PolyArray_push(out, _sp_proc_poly_ret);
        }
        else sp_PolyArray_push(out, sp_penum_call1(blk, e));
      }
      return sp_box_poly_array(out);
    }
    case SP_PENUM_FIND_ALL: case SP_PENUM_SELECT: case SP_PENUM_REJECT: {
      int keep_true = op != SP_PENUM_REJECT;
      /* Hash#select / #reject answer a Hash, not the pair array every other
         name here answers (find_all included). */
      if (op != SP_PENUM_FIND_ALL && recv.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(recv.cls_id)) {
        sp_PolyPolyHash *h = sp_PolyPolyHash_new(); SP_GC_ROOT(h);
        for (sp_int i = 0; i < n; i++) {
          sp_RbVal e = src->data[i];
          if (sp_poly_truthy(sp_penum_call1(blk, e)) != keep_true) continue;
          sp_PolyPolyHash_set(h, sp_poly_arr_get(e, 0), sp_poly_arr_get(e, 1));
        }
        return sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
      }
      /* the array form; Array#select keeps the element as it reads after
         the block, which may have replaced or removed it */
      sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
      for (sp_int i = 0; i < SP_PENUM_LEN; i++) {
        sp_RbVal e = SP_PENUM_AT(i); SP_GC_ROOT_RBVAL(e);
        int t = sp_poly_truthy(sp_penum_call1(blk, e));
        if (t == keep_true)
          sp_PolyArray_push(out, live && keep_true ? SP_PENUM_AT(i) : e);
      }
      return sp_box_poly_array(out);
    }
    case SP_PENUM_FIND:
      for (sp_int i = 0; i < SP_PENUM_LEN; i++) {
        sp_RbVal e = SP_PENUM_AT(i); SP_GC_ROOT_RBVAL(e);
        if (sp_poly_truthy(sp_penum_call1(blk, e))) return e;
      }
      return sp_box_nil();
    case SP_PENUM_FIND_INDEX:
      for (sp_int i = 0; i < SP_PENUM_LEN; i++)
        if (sp_poly_truthy(sp_penum_call1(blk, SP_PENUM_AT(i)))) return sp_box_int(i);
      return sp_box_nil();
    case SP_PENUM_ANY: case SP_PENUM_ALL: case SP_PENUM_NONE: {
      for (sp_int i = 0; i < SP_PENUM_LEN; i++) {
        int t = sp_poly_truthy(SP_PENUM_TEST(blk, SP_PENUM_AT(i)));
        if (op == SP_PENUM_ANY && t) return sp_box_bool(TRUE);
        if (op == SP_PENUM_ALL && !t) return sp_box_bool(FALSE);
        if (op == SP_PENUM_NONE && t) return sp_box_bool(FALSE);
      }
      return sp_box_bool(op != SP_PENUM_ANY);
    }
    case SP_PENUM_COUNT: {
      sp_int k = 0;
      for (sp_int i = 0; i < SP_PENUM_LEN; i++) if (sp_poly_truthy(sp_penum_call1(blk, SP_PENUM_AT(i)))) k++;
      return sp_box_int(k);
    }
    case SP_PENUM_SUM: {
      sp_RbVal acc = sp_box_int(0); SP_GC_ROOT_RBVAL(acc);
      for (sp_int i = 0; i < SP_PENUM_LEN; i++) acc = add(acc, sp_penum_call1(blk, SP_PENUM_AT(i)));
      return acc;
    }
    case SP_PENUM_SORT_BY: {
      /* the block answers every element first, in order, as CRuby's does;
         the keys are ordered after, by the checked merge sort (a key's own
         <=> included), so a pair that does not compare raises only then */
      sp_PolyArray *keys = sp_PolyArray_new(); SP_GC_ROOT(keys);
      sp_PolyArray *elems = sp_PolyArray_new(); SP_GC_ROOT(elems);
      for (sp_int i = 0; i < SP_PENUM_LEN; i++) {
        sp_RbVal e = SP_PENUM_AT(i); SP_GC_ROOT_RBVAL(e);
        sp_RbVal k = sp_penum_call1(blk, e); SP_GC_ROOT_RBVAL(k);
        sp_PolyArray_push(keys, k);
        sp_PolyArray_push(elems, e);
      }
      return sp_box_poly_array(sp_PolyArray_by_keys_ck(elems, keys));
    }
    case SP_PENUM_MIN: case SP_PENUM_MAX: {
      /* the block is asked (element, best so far), as Array#max and
         Enumerable#max ask it; a nil answer raises as rb_cmpint does */
      sp_RbVal best = sp_box_nil(); SP_GC_ROOT_RBVAL(best);
      for (sp_int i = 0; i < SP_PENUM_LEN; i++) {
        sp_RbVal e = SP_PENUM_AT(i); SP_GC_ROOT_RBVAL(e);
        if (i == 0) { best = e; continue; }
        sp_oint c = sp_sort_cmpint(sp_penum_call2(blk, e, best));
        if (c.nil) sp_poly_cmp_fail(e, best);
        if (op == SP_PENUM_MAX ? c.v > 0 : c.v < 0) best = e;
      }
      return best;
    }
    case SP_PENUM_RINDEX:
      /* from the last element down; a block that shortens the receiver
         moves the walk to its new end, as Array#rindex does */
      for (sp_int i = SP_PENUM_LEN - 1; i >= 0; i--) {
        if (sp_poly_truthy(sp_penum_call1(blk, SP_PENUM_AT(i)))) return sp_box_int(i);
        if (live && sp_poly_arr_len(walk) < i) i = sp_poly_arr_len(walk);
      }
      return sp_box_nil();
    case SP_PENUM_FLAT_MAP: case SP_PENUM_FILTER_MAP: {
      /* flat_map splices an Array answer, or the Array a program object's
         #to_ary answers, and keeps any other as one element; filter_map
         keeps the truthy answers */
      sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
      for (sp_int i = 0; i < SP_PENUM_LEN; i++) {
        sp_RbVal r = sp_penum_call1(blk, SP_PENUM_AT(i)); SP_GC_ROOT_RBVAL(r);
        if (op == SP_PENUM_FILTER_MAP) { if (sp_poly_truthy(r)) sp_PolyArray_push(out, r); continue; }
        /* a program object answering #to_ary is spliced as that Array (nil
           keeps it, anything else is CRuby's TypeError) */
        r = sp_poly_ary_operand(r);
        if (r.tag == SP_TAG_OBJ && sp_poly_is_array_kind(r.cls_id)) sp_PolyArray_concat_into(out, r);
        else sp_PolyArray_push(out, r);
      }
      return sp_box_poly_array(out);
    }
    case SP_PENUM_GROUP_BY: {
      /* the elements under the key the block answers, keys in the order
         they first came */
      sp_PolyPolyHash *h = sp_PolyPolyHash_new(); SP_GC_ROOT(h);
      sp_RbVal e = sp_box_nil(), k = sp_box_nil();
      sp_PolyArray *g = NULL;
      SP_GC_ROOT_RBVAL(e); SP_GC_ROOT_RBVAL(k); SP_GC_ROOT(g);
      for (sp_int i = 0; i < SP_PENUM_LEN; i++) {
        e = SP_PENUM_AT(i);
        k = sp_penum_call1(blk, e);
        sp_int slot = h->len > 0 ? sp_PolyPolyHash_find_slot(h, k) : -1;
        if (slot >= 0) {
          g = (sp_PolyArray *)h->vals[slot].v.p;
        } else {
          g = sp_PolyArray_new();
          sp_PolyPolyHash_set(h, k, sp_box_poly_array(g));
        }
        sp_PolyArray_push(g, e);
      }
      return sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
    }
    case SP_PENUM_PARTITION: {
      sp_PolyArray *yes = sp_PolyArray_new(); SP_GC_ROOT(yes);
      sp_PolyArray *no = sp_PolyArray_new(); SP_GC_ROOT(no);
      for (sp_int i = 0; i < SP_PENUM_LEN; i++) {
        sp_RbVal e = SP_PENUM_AT(i); SP_GC_ROOT_RBVAL(e);
        sp_PolyArray_push(sp_poly_truthy(sp_penum_call1(blk, e)) ? yes : no, e);
      }
      sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
      sp_PolyArray_push(r, sp_box_poly_array(yes));
      sp_PolyArray_push(r, sp_box_poly_array(no));
      return sp_box_poly_array(r);
    }
    case SP_PENUM_MINMAX_BY: {
      /* the first element of the least key and the first of the greatest,
         [nil, nil] for none */
      sp_RbVal mn = sp_box_nil(), mx = sp_box_nil(); SP_GC_ROOT_RBVAL(mn); SP_GC_ROOT_RBVAL(mx);
      sp_RbVal mnk = sp_box_nil(), mxk = sp_box_nil(); SP_GC_ROOT_RBVAL(mnk); SP_GC_ROOT_RBVAL(mxk);
      for (sp_int i = 0; i < SP_PENUM_LEN; i++) {
        sp_RbVal e = SP_PENUM_AT(i); SP_GC_ROOT_RBVAL(e);
        sp_RbVal k = sp_penum_call1(blk, e); SP_GC_ROOT_RBVAL(k);
        if (i == 0) { mn = mx = e; mnk = mxk = k; continue; }
        sp_oint c = sp_sort_key_cmp(k, mnk);
        if (c.nil) sp_poly_cmp_fail(k, mnk);
        if (c.v < 0) { mn = e; mnk = k; }
        c = sp_sort_key_cmp(k, mxk);
        if (c.nil) sp_poly_cmp_fail(k, mxk);
        if (c.v > 0) { mx = e; mxk = k; }
      }
      sp_PolyArray *r = sp_PolyArray_new(); SP_GC_ROOT(r);
      sp_PolyArray_push(r, mn);
      sp_PolyArray_push(r, mx);
      return sp_box_poly_array(r);
    }
    case SP_PENUM_MIN_BY: case SP_PENUM_MAX_BY: {
      sp_RbVal best = sp_box_nil(); SP_GC_ROOT_RBVAL(best);
      sp_RbVal bestk = sp_box_nil(); SP_GC_ROOT_RBVAL(bestk);
      for (sp_int i = 0; i < SP_PENUM_LEN; i++) {
        sp_RbVal e = SP_PENUM_AT(i); SP_GC_ROOT_RBVAL(e);
        sp_RbVal k = sp_penum_call1(blk, e); SP_GC_ROOT_RBVAL(k);
        if (i == 0) { best = e; bestk = k; continue; }
        sp_oint c = sp_sort_key_cmp(k, bestk);
        if (c.nil) sp_poly_cmp_fail(k, bestk);
        if (op == SP_PENUM_MAX_BY ? c.v > 0 : c.v < 0) { best = e; bestk = k; }
      }
      return best;
    }
  }
#undef SP_PENUM_LEN
#undef SP_PENUM_AT
  return sp_box_nil();
}
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC visibility pop
#endif
