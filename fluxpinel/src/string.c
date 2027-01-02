/* string.c -- the methods of String that spinel emits from codegen code.

   As for Array (array.c), the generated table has no wrapper for most
   methods of String. On a receiver of unknown type, the AOT code calls a
   sp_poly_* helper, or reads the bytes (sp_poly_recv_s), runs the C
   function of the typed String and writes the new bytes back into the
   handle (sp_poly_str_become). Fluxpinel does the same here.

   Every String is a handle (STRBUF). A frozen one raises FrozenError in
   a mutator.

   A bang method that has a plain form (upcase!, strip!, ...) runs the
   plain form and writes its result back. It answers nil when nothing
   changes, as CRuby does. The methods with a regexp are in re.c. */

#include "fluxpinel.h"

#define FX_IS(s) (!strcmp(name, (s)))

/* The bytes of a String to change: FrozenError for a frozen one. */
static const char *fx_str_mut(sp_RbVal r, const char *name) {
  const char *s = sp_poly_recv_s_mut(r, name);
  if (!sp_rbval_is_string(r)) {
    sp_str_check_mutable(s);
    fx_gap(sp_sprintf("String#%s on a String of the runtime", name));
  }
  return s;
}

/* The bytes of scrub!(repl) on s: s itself when nothing was invalid, else
   the scrubbed copy, which the caller stores (the runtime emits scrub! as
   the other String bangs and keeps no function for it). */
static const char *fx_str_scrub_bang(const char *s, const char *repl) {
  SP_GC_ROOT_STR(s);
  SP_GC_ROOT_STR(repl);
  const char *r = sp_str_scrub(s, repl);
  return r == s || sp_str_eq(r, s) ? s : r;
}

/* The bang methods that answer the plain form of the name. */
static const char *const fx_str_bangs[] = {
  "upcase!", "downcase!", "capitalize!", "swapcase!", "strip!", "lstrip!", "rstrip!", "chomp!", "chop!",
  "squeeze!", "tr!", "tr_s!", "delete!", "delete_prefix!", "delete_suffix!", "succ!", "next!", "reverse!",
  NULL
};

static int fx_str_bang(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  int i = 0;
  while (fx_str_bangs[i] && strcmp(fx_str_bangs[i], name)) i++;
  if (!fx_str_bangs[i]) return 0;
  const char *s = fx_str_mut(r, name);
  SP_GC_ROOT(s);
  char plain[32];
  snprintf(plain, sizeof plain, "%.*s", (int)strlen(name) - 1, name);
  /* the builtin plain form, not a send: a singleton method of the plain name does not change the bang's result */
  sp_RbVal t;
  if (!fx_builtin_call_1(r, plain, argc, argv, NULL, &t)) t = fx_send(r, plain, argc, argv);
  SP_GC_ROOT_RBVAL(t);
  const char *ts = sp_poly_recv_s(t, name);
  /* tr! can change the coderange or encoding without changing any bytes. */
  int translate = FX_IS("tr!") || FX_IS("tr_s!");
  int changed = translate ? sp_str_tr_hit : !sp_str_eq(s, ts);
  if (changed) sp_poly_str_become_ex(r, ts, translate);
  /* succ!, next! and reverse! answer self in any case */
  int self = FX_IS("succ!") || FX_IS("next!") || FX_IS("reverse!");
  *out = changed || self ? r : sp_box_nil();
  return 1;
}

/* The name of an Encoding or of an encoding as a String, for
   force_encoding: 1 for binary, 0 for UTF-8 and US-ASCII, -1 else. */
static int fx_str_enc_mode(sp_RbVal e) {
  const char *n = sp_poly_to_s(e);
  if (!strcasecmp(n, "BINARY") || !strcasecmp(n, "ASCII-8BIT")) return 1;
  if (!strcasecmp(n, "UTF-8") || !strcasecmp(n, "US-ASCII") || !strcasecmp(n, "ASCII")) return 0;
  return -1;
}

/* to_i, and to_i(base) when base is not -1. In promote mode a value past
   the machine word is a Bignum, as the AOT code answers. */
static sp_RbVal fx_str_to_i(const char *s, sp_int base) {
#ifdef SP_INT_OVERFLOW_MODE_PROMOTE
  return sp_str_to_i_promote(s, base, 0);
#else
  return sp_box_int(base == -1 ? sp_str_to_i_cruby(s) : sp_str_to_i_base(s, base));
#endif
}

/* String.new and String.new(s), as the AOT code makes them: a new handle,
   ASCII-8BIT when empty and a copy of s otherwise. encoding: sets the
   encoding of the copy. capacity: has no visible effect. */
static int fx_string_class(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  FxClass *k = fx_class_value(r);
  if (!k || k->cls_id >= 0 || strcmp(k->name, "String")) return 0;
  /* String.try_convert(v): a String as it is, an object's to_str (nil
     stays nil, another kind is TypeError), nil for anything else */
  if (FX_IS("try_convert") && argc == 1) {
    sp_RbVal v = argv[0];
    if (fx_is_string(v)) { *out = v; return 1; }
    *out = sp_box_nil();
    if (!fx_is_fx_object(v) || !fx_find_method(fx_lookup_class(v), sp_sym_intern("to_str"))) return 1;
    SP_GC_ROOT_RBVAL(v);
    sp_RbVal s = fx_send(v, "to_str", 0, NULL);
    if (s.tag == SP_TAG_NIL || fx_is_string(s)) { *out = s; return 1; }
    sp_raise_cls("TypeError", sp_sprintf("can't convert %s to String (%s#to_str gives %s)", fx_class_of(v)->name,
                                         fx_class_of(v)->name, sp_poly_class_name(s)));
  }
  if (!FX_IS("new")) return 0;
  sp_RbVal enc = sp_box_nil();
  SP_GC_ROOT_RBVAL(enc);
  if (argc > 0 && fx_is_hash(argv[argc - 1]) && argv[argc - 1].v.p == L.kwhash) {
    sp_PolyPolyHash *kw = sp_poly_as_poly_poly_hash(argv[--argc]);
    sp_RbVal key = sp_box_sym(sp_sym_intern("encoding"));
    if (sp_PolyPolyHash_has_key(kw, key)) enc = sp_PolyPolyHash_get(kw, key);
  }
  if (argc > 1) sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0..1)", argc));
  const char *s = argc ? sp_poly_arg_str_chk(argv[0]) : NULL;
  SP_GC_ROOT_STR(s);
  *out = sp_box_str_new(s ? sp_str_dup(s) : sp_str_empty_binary());
  if (enc.tag != SP_TAG_NIL && sp_rbval_is_string(*out))
    sp_String_force_encoding((sp_String *)out->v.p, fx_str_enc_mode(enc));
  return 1;
}

const char *sp_encoding_canon_name(const char *n);   /* lib/sp_cold.c */
/* The mode of an encoding that encode is given (a String or an Encoding), -1
   for one that the runtime does not have */
static int fx_str_encode_mode(sp_RbVal e) {
  const sp_RbVal known = fx_is_string(e) && !sp_encoding_canon_name(sp_poly_to_s(e)) ? sp_box_nil() : e;
  return known.tag == SP_TAG_NIL ? -1 : sp_force_encoding_mode(known);
}

/* What the fallback: of an encode gives for the character c, as CRuby asks
   it: the value of a Hash (its own [], also in a subclass), the call of a
   Proc or a Method, or the [] of another object. */
static sp_RbVal fx_str_encode_ask(sp_RbVal fallback, sp_RbVal c) {
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(c);
  if (fx_is_hash(fallback)) {
    const FxMethod *own = fx_find_method(fx_lookup_class(fallback), sp_sym_intern("[]"));
    if (own && own->kind == FX_M_DEF) { fx_hash_core(fallback, "[]", 1, &c, NULL, &v); return v; }
  }
  else if (fx_is_rt_proc(fallback) || fx_is_method_value(fallback)) return fx_send(fallback, "call", 1, &c);
  return fx_send(fallback, "[]", 1, &c);
}

/* Whether encode asks v: CRuby takes no notice of a fallback: with no [] */
static int fx_str_encode_asks(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL || v.tag == SP_TAG_BOOL) return 0;
  return fx_is_hash(v) || fx_is_rt_proc(v) || fx_is_method_value(v) ||
         sp_poly_truthy(fx_respond_to(v, sp_box_sym(sp_sym_intern("[]")), sp_box_bool(0)));
}

/* n bytes at p of a String in the encoding mode, as a String */
static const char *fx_str_encode_part(const char *p, size_t n, int mode) {
  return sp_str_apply_encoding(sp_str_from_bytes(p, n), mode);
}

/* The result of an encode with a fallback: as it is built, n bytes of cap */
typedef struct { const char *p; size_t n, cap; } FxStrOut;
static void fx_str_out_add(FxStrOut *o, const char *p, size_t n) {
  if (o->n + n + 1 > o->cap) {
    SP_GC_ROOT_STR(p);
    const size_t cap = (o->n + n + 1) * 2;
    char *q = sp_str_alloc_raw(cap);
    memcpy(q, o->p, o->n);
    o->p = q;
    o->cap = cap;
  }
  memcpy((char *)o->p + o->n, p, n);
  o->n += n;
}

/* The newline options on an encoded text, which keeps its encoding. */
static const char *fx_str_newline(const char *s, int mode) {
  const int enc = sp_str_encoding_mode_of(s);
  return sp_str_apply_encoding(sp_str_newline_apply(s, mode), enc);
}

static const char *fx_str_encode_xml(const char *s, int attr, int mode) {
  SP_GC_ROOT_STR(s);
  FxStrOut out = { SPL(""), 0, 0 };
  SP_GC_ROOT_STR(out.p);
  if (attr) fx_str_out_add(&out, SPL("\""), 1);
  size_t start = 0, len = sp_str_byte_len(s);
  for (size_t i = 0; i < len; i++) {
    const char *escaped = NULL;
    switch (s[i]) {
      case '&': escaped = SPL("&amp;"); break;
      case '<': escaped = SPL("&lt;"); break;
      case '>': escaped = SPL("&gt;"); break;
      case '"': if (attr) escaped = SPL("&quot;"); break;
      case '\'': if (attr) escaped = SPL("&apos;"); break;
      default: break;
    }
    if (!escaped) continue;
    fx_str_out_add(&out, s + start, i - start);
    fx_str_out_add(&out, escaped, strlen(escaped));
    start = i + 1;
  }
  fx_str_out_add(&out, s + start, len - start);
  if (attr) fx_str_out_add(&out, SPL("\""), 1);
  return fx_str_encode_part(out.p, out.n, mode);
}

/* The encode of r from one encoding of the runtime to another, where
   fallback gives the text for each character that the destination lacks.
   opt holds dst, src, invalid:, undef: and replace: for sp_str_encode, which
   makes the replacement of an invalid byte and raises each error. */
static sp_RbVal fx_str_encode_ask_each(sp_RbVal r, const char *name, const sp_RbVal *opt, int from, int to,
                                       sp_RbVal fallback, int mode) {
  SP_GC_SAVE();
#define FX_ENCODE_REST(s) sp_str_encode(s, 2, opt[0], opt[1], opt[2], opt[3], opt[4])
  const char *s = sp_poly_recv_s(r, name);
  const size_t len = sp_str_byte_len(s);
  s = sp_str_from_bytes(s, len);   /* (the fallback may change r) */
  SP_GC_ROOT_STR(s);
  const int replaces = from == SP_STR_UTF8 && sp_poly_truthy(opt[2]);
  const char *bad = FX_ENCODE_REST(replaces ? SPL("\xFF") : SPL(""));   /* (raises for a wrong option, ahead of the fallback) */
  SP_GC_ROOT_STR(bad);
  FxStrOut out = { NULL, 0, len + 1 };
  SP_GC_ROOT_STR(out.p);
  out.p = sp_str_alloc_raw(out.cap);
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  sp_int nbad = 0, at = from == SP_STR_UTF8 ? sp_str_scrub_bad(s, (sp_int)len, 0, &nbad) : (sp_int)len;
  for (size_t i = 0, w; i < len; i += w) {
    for (w = 0; i + w < len && (unsigned char)s[i + w] < 0x80;) w++;
    if (w) { fx_str_out_add(&out, s + i, w); continue; }
    if ((sp_int)i == at) {
      w = (size_t)nbad;
      if (!replaces) FX_ENCODE_REST(fx_str_encode_part(s + i, i + w < len ? w + 1 : w, from));   /* (raises, and names the next byte) */
      fx_str_out_add(&out, bad, sp_str_byte_len(bad));
      at = sp_str_scrub_bad(s, (sp_int)len, (sp_int)(i + w), &nbad);
      continue;
    }
    w = from == SP_STR_UTF8 ? (size_t)sp_utf8_advance(s + i) : 1;
    v = fx_str_encode_ask(fallback, sp_box_str_new(fx_str_encode_part(s + i, w, from)));
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    if (sp_str_byte_len(sp_poly_recv_s(r, name)) != len) sp_raise_cls("RuntimeError", "string modified");
    if (v.tag == SP_TAG_NIL) FX_ENCODE_REST(fx_str_encode_part(s + i, w, from));   /* (raises) */
    const char *t = sp_poly_arg_str_chk(v);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    const size_t n = sp_str_byte_len(t);
    if (sp_str_encoding_mode_of(t) != to && !sp_bytes_all_ascii(t, n)) sp_raise_cls("ArgumentError", "too big fallback string");
    fx_str_out_add(&out, t, n);
  }
#undef FX_ENCODE_REST
  return sp_box_str_new(fx_str_newline(fx_str_encode_part(out.p, out.n, to), mode));
}

/* String#encode(dst = nil, src = nil, invalid:, undef:, replace:, fallback:), as
   codegen passes them to sp_str_encode: the destination and the source
   encodings, and the keywords that put a replacement in for a bad byte or
   an unmappable character. fallback: gives the text for such a character
   (fx_str_encode_ask_each). xml: escapes the markup characters where no
   byte has to change for the destination. Apply newline options to the
   result. */
static sp_RbVal fx_str_encode(sp_RbVal r, const char *name, int argc, sp_RbVal *argv) {
  sp_RbVal nil = sp_box_nil(), invalid = nil, undef = nil, replace = nil, fallback = nil, xml = nil;
  sp_RbVal nl[5] = { nil, nil, nil, nil, nil };
  if (argc > 0 && fx_is_hash(argv[argc - 1]) && argv[argc - 1].v.p == L.kwhash) {
    sp_PolyPolyHash *kw = sp_poly_as_poly_poly_hash(argv[--argc]);
    SP_GC_ROOT(kw);
    for (sp_int i = 0; i < SP_HLEN(kw); i++) {
      sp_RbVal k = kw->keys[kw->order[i]];
      const char *kn = k.tag == SP_TAG_SYM ? sp_sym_to_s((sp_sym)k.v.i) : "";
      sp_RbVal v = sp_PolyPolyHash_get(kw, k);
      if (!strcmp(kn, "invalid")) invalid = v;
      else if (!strcmp(kn, "undef")) undef = v;
      else if (!strcmp(kn, "replace")) replace = v;
      else if (!strcmp(kn, "fallback")) fallback = v;
      else if (!strcmp(kn, "newline")) nl[0] = v;
      else if (!strcmp(kn, "universal_newline")) nl[1] = v;
      else if (!strcmp(kn, "crlf_newline")) nl[2] = v;
      else if (!strcmp(kn, "cr_newline")) nl[3] = v;
      else if (!strcmp(kn, "lf_newline")) nl[4] = v;
      else if (!strcmp(kn, "xml")) xml = v;
      else fx_gap(sp_sprintf("String#encode with the keyword %s", kn));
    }
  }
  if (argc > 2)
    sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0..2)", argc));
  int mode = sp_enc_newline_mode(nl[0], nl[1], nl[2], nl[3], nl[4]);
  SP_GC_ROOT_RBVAL(invalid);
  SP_GC_ROOT_RBVAL(undef);
  SP_GC_ROOT_RBVAL(replace);
  SP_GC_ROOT_RBVAL(fallback);
  SP_GC_ROOT_RBVAL(xml);
  const char *s = sp_poly_recv_s(r, name);
  const char *result;
  if (xml.tag != SP_TAG_NIL) {
    if (xml.tag != SP_TAG_SYM) sp_raise_cls("ArgumentError", "unexpected value for xml option");
    int attr = xml.v.i == (sp_int)sp_sym_intern("attr");
    if (!attr && xml.v.i != (sp_int)sp_sym_intern("text"))
      sp_raise_cls("ArgumentError", sp_sprintf("unexpected value for xml option: %s", sp_sym_to_s((sp_sym)xml.v.i)));
    if (invalid.tag != SP_TAG_NIL || undef.tag != SP_TAG_NIL ||
        replace.tag != SP_TAG_NIL || fallback.tag != SP_TAG_NIL)
      fx_gap("String#encode with xml and conversion options");
    int enc = sp_str_encoding_mode_of(s);
    if (argc) {
      /* (a nil source encoding is one left out) */
      const int src = argc > 1 && argv[1].tag != SP_TAG_NIL;
      for (int i = 0; i <= src; i++)
        if (argv[i].tag != SP_TAG_ENCODING && !fx_is_string(argv[i]))
          fx_gap("String#encode with xml and conversion options");
      int to = fx_str_encode_mode(argv[0]), from = src ? fx_str_encode_mode(argv[1]) : enc;
      if (to < 0 || from < 0 || (to != from && !sp_bytes_all_ascii(s, sp_str_byte_len(s))))
        fx_gap("String#encode with xml and transcoding");
      enc = to;
    }
    else {
      sp_RbVal internal = sp_encoding_default_internal();
      if (internal.tag != SP_TAG_NIL) {
        enc = fx_str_encode_mode(internal);
        if (enc < 0 || (enc != sp_str_encoding_mode_of(s) && !sp_bytes_all_ascii(s, sp_str_byte_len(s))))
          fx_gap("String#encode with xml and transcoding");
      }
    }
    return sp_box_str_new(fx_str_newline(fx_str_encode_xml(s, attr, enc), mode));
  }
  /* undef: :replace, and a replace: with no invalid: :replace, win over a fallback: */
  if (argc > 0 && sp_poly_truthy(argv[0]) && !sp_poly_truthy(undef) && (replace.tag == SP_TAG_NIL || sp_poly_truthy(invalid)) &&
      !sp_bytes_all_ascii(s, sp_str_byte_len(s)) && fx_str_encode_asks(fallback)) {
    sp_RbVal opt[5] = { argv[0], argc > 1 ? argv[1] : nil, invalid, undef, replace };
    SP_GC_ROOT_RBVAL(opt[0]);
    SP_GC_ROOT_RBVAL(opt[1]);
    for (int i = 0; i < 2; i++)
      if (opt[i].tag != SP_TAG_NIL && opt[i].tag != SP_TAG_ENCODING && !fx_is_string(opt[i]))
        opt[i] = sp_box_str_new(sp_poly_arg_str_chk(opt[i]));   /* (its to_str runs once) */
    s = sp_poly_recv_s(r, name);
    if (opt[1].tag == SP_TAG_NIL)
      opt[1] = sp_box_str_new(sp_str_is_binary(s) ? SPL("ASCII-8BIT") : sp_str_ascii_name(s) ? SPL("US-ASCII") : SPL("UTF-8"));
    const int to = fx_str_encode_mode(opt[0]), from = fx_str_encode_mode(opt[1]);
    /* (each high byte of US-ASCII is invalid, so it has no character to ask for) */
    if (from >= 0 && to >= 0 && from != to && from != SP_STR_US_ASCII)
      return fx_str_encode_ask_each(r, name, opt, from, to, fallback, mode);
    result = sp_str_encode(s, 2, opt[0], opt[1], invalid, undef, replace);
  }
  else result = sp_str_encode(s, argc, argc > 0 ? argv[0] : nil, argc > 1 ? argv[1] : nil, invalid, undef, replace);
  return sp_box_str_new(fx_str_newline(result, mode));
}

/* A field of s in the encoding of s (the shared empty String cannot be
   marked as binary). */
static const char *fx_str_field(const char *s, sp_int at, sp_int n) {
  if (!sp_str_is_binary(s)) return sp_str_from_bytes(s + at, (size_t)n);
  if (!n) return sp_str_empty_binary();
  return sp_str_bin_like(s, (char *)sp_str_from_bytes(s + at, (size_t)n));
}

/* split on runs of whitespace, as CRuby's awk mode: the leading
   whitespace goes, a positive limit keeps the rest in the last field, and
   a negative one keeps the empty field after trailing whitespace */
static sp_StrArray *fx_str_split_ws(const char *s, sp_int limit) {
  SP_GC_ROOT_STR(s);
  sp_StrArray *a = sp_StrArray_new();
  SP_GC_ROOT(a);
  sp_int len = (sp_int)sp_str_byte_len(s), i = 0;
  /* a limit of 1 is the String as it is */
  if (limit == 1) {
    if (len) fx_strs_push(a, s);
    return a;
  }
  while (i < len && isspace((unsigned char)s[i])) i++;
  while (i < len) {
    if (limit > 0 && a->len == limit - 1) {
      fx_strs_push(a, fx_str_field(s, i, len - i));
      return a;
    }
    sp_int j = i;
    while (j < len && !isspace((unsigned char)s[j])) j++;
    fx_strs_push(a, fx_str_field(s, i, j - i));
    i = j;
    while (i < len && isspace((unsigned char)s[i])) i++;
    if (i == len && j < len && limit < 0) fx_strs_push(a, fx_str_field(s, len, 0));
  }
  return a;
}

/* upcase, downcase, capitalize and swapcase with options, checked as
   CRuby's check_case_options: :ascii alone, :turkic with :lithuanian,
   :fold for downcase only. :ascii takes the ASCII helpers, :turkic the
   Turkic ones (capitalize has none), any other option the plain method. */
static int fx_str_case_opts(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  int up = FX_IS("upcase"), down = FX_IS("downcase"), cap = FX_IS("capitalize"), swap = FX_IS("swapcase");
  if (!(up || down || cap || swap) || argc < 1 || argc > 2) return 0;
  int ascii = 0, turkic = 0, fold = 0, lith = 0;
  for (int i = 0; i < argc; i++) {
    const char *o = argv[i].tag == SP_TAG_SYM ? sp_sym_to_s((sp_sym)argv[i].v.i) : "";
    if (!strcmp(o, "ascii")) ascii = 1;
    else if (!strcmp(o, "turkic")) turkic = 1;
    else if (!strcmp(o, "lithuanian")) lith = 1;
    else if (!strcmp(o, "fold")) fold = 1;
    else sp_raise_cls("ArgumentError", "invalid option");
  }
  if (argc == 2 && (ascii || fold)) sp_raise_cls("ArgumentError", "too many options");
  if (fold && !down) sp_raise_cls("ArgumentError", "option :fold only allowed for downcasing");
  (void)lith;
  const char *(*fn)(const char *) = NULL;
  if (ascii) fn = up ? sp_str_upcase_ascii : down ? sp_str_downcase_ascii : cap ? sp_str_capitalize_ascii : sp_str_swapcase_ascii;
  else if (turkic && !cap) fn = up ? sp_str_upcase_turkic : down ? sp_str_downcase_turkic : sp_str_swapcase_turkic;
  else if (!cap) fn = up ? sp_str_upcase : down ? sp_str_downcase : sp_str_swapcase;
  *out = fn ? sp_poly_case_conv(r, fn, name) : fx_send(r, name, 0, NULL);
  return 1;
}

/* The methods of String with no block. Answers 1 and sets *out when it
   handles the call. */
static FxClass *fx_unicode_normalize_mod;

/* String#unicode_normalize, #unicode_normalize!, #unicode_normalized?:
   load spinel's unicode_normalize/normalize.rb on first call (as CRuby
   loads unicode_normalize/normalize.rb without reopening String) and call
   UnicodeNormalize.normalize / UnicodeNormalize.normalized? directly. */
static int fx_str_unicode_normalize(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  int bang = FX_IS("unicode_normalize!");
  int pred = FX_IS("unicode_normalized?");
  if (!bang && !pred && !FX_IS("unicode_normalize")) return 0;
  if (argc > 1) fx_arity_error(argc, 0, 1, 0);
  sp_RbVal form = argc == 1 ? argv[0] : sp_box_sym(sp_sym_intern("nfc"));
  SP_GC_ROOT_RBVAL(r);
  SP_GC_ROOT_RBVAL(form);
  L.kwhash = NULL;
  if (!fx_unicode_normalize_mod) {
    fx_require_exact(fx_dir_path(FX_PACKAGES_DIR, "/unicode_normalize/unicode_normalize/normalize.rb"));
    FxConst *k = fx_const_own(L.object, sp_sym_intern("UnicodeNormalize"));
    FxClass *mod = k ? fx_class_value(k->value) : NULL;
    if (!mod) sp_raise_cls("LoadError", "UnicodeNormalize not defined");
    fx_unicode_normalize_mod = mod;
  }
  sp_RbVal args[2] = { r, form };
  sp_RbVal res = fx_send(fx_class_box(fx_unicode_normalize_mod), pred ? "normalized?" : "normalize", 2, args);
  if (bang) {
    SP_GC_ROOT_RBVAL(res);
    fx_str_mut(r, name);
    *out = sp_poly_replace_any(r, res);
  } else {
    *out = res;
  }
  return 1;
}

/* byteindex and byterindex with a Regexp: the runtime's search by byte
   offset, which sets $~ and raises IndexError off a character boundary.
   The offset converts first (to_int can change the String), and no method
   of the String is called, so a reopened String#index does not run. */
static sp_RbVal fx_byteindex_re(sp_RbVal r, const char *name, int argc, sp_RbVal *argv) {
  SP_GC_ROOT_RBVAL(r);
  int rev = name[4] == 'r';
  sp_RbVal re = argv[0];
  SP_GC_ROOT_RBVAL(re);
  sp_int b = 0;
  if (argc == 2) b = sp_poly_arg_int_chk(fx_index_end(argv[1]));
  const char *s = sp_poly_arg_str_chk(r);
  SP_GC_ROOT_STR(s);
  if (argc == 1 && rev) b = (sp_int)sp_str_byte_len(s);
  sp_oint o = rev ? sp_re_byterindex_opt((mrb_regexp_pattern *)re.v.p, s, b)
                  : sp_re_byteindex_opt((mrb_regexp_pattern *)re.v.p, s, b);
  return o.nil ? sp_box_nil() : sp_box_int(o.v);
}

/* strip, lstrip and rstrip with selector arguments (Ruby 4.0): the
   generated table handles the zero-argument whitespace form. Unused blocks
   are ignored, as in CRuby. */
static int fx_str_strip_sets(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (argc < 1 || !(FX_IS("strip") || FX_IS("lstrip") || FX_IS("rstrip"))) return 0;
  SP_GC_ROOT_RBVAL(r);
  sp_StrArray *sa = sp_StrArray_new();
  SP_GC_ROOT(sa);
  for (int i = 0; i < argc; i++) fx_strs_push(sa, sp_poly_arg_str_chk(argv[i]));
  const char *s = sp_poly_recv_s(r, name);
  SP_GC_ROOT_STR(s);
  const char *sbuf[16];
  void *hsets = NULL;
  SP_GC_ROOT(hsets);
  const char **sets = sbuf;
  if (argc > 16) {
    hsets = sp_gc_alloc(sizeof(const char *) * (size_t)argc, NULL, NULL);
    sets = (const char **)hsets;
  }
  for (int i = 0; i < argc; i++) sets[i] = SP_SEB(sa->data[i]);
  const char *res = FX_IS("lstrip") ? sp_str_lstrip_n(s, sets, argc)
                  : FX_IS("rstrip") ? sp_str_rstrip_n(s, sets, argc)
                                    : sp_str_strip_n(s, sets, argc);
  *out = sp_box_str_new(res);
  return 1;
}

static int fx_string_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                            sp_RbVal *out) {
  if (r.tag == SP_TAG_CLASS) return blk ? 0 : fx_string_class(r, name, argc, argv, out);
  if (!fx_is_string(r)) return 0;
  if ((FX_IS("index") || FX_IS("rindex") || FX_IS("byteindex") || FX_IS("byterindex")) && (argc < 1 || argc > 2))
    fx_arity_error(argc, 1, 1, 0);
  if (fx_str_unicode_normalize(r, name, argc, argv, out)) return 1;
  if (fx_str_strip_sets(r, name, argc, argv, out)) return 1;
  if (blk && FX_IS("each_line")) {
    sp_RbVal kw = sp_box_nil();
    if (argc && fx_is_hash(argv[argc - 1]) && argv[argc - 1].v.p == L.kwhash) kw = argv[--argc];
    sp_StringLineWalk walk = {0};
    SP_GC_ROOT_STR(walk.text);
    SP_GC_ROOT_STR(walk.separator);
    SP_GC_ROOT(walk.whole);
    sp_string_line_begin(&walk, r, argc ? argv[0] : sp_box_nil(), kw, argc, name);
    const size_t len = argc && fx_is_string(argv[0]) && walk.separator ? sp_str_byte_len(walk.separator) : 0;
    for (sp_String *line; (line = sp_string_line_step(&walk));) {
      /* Ruby checks a separator after a match, but not after the tail. */
      int matched = len && walk.offset >= len && !memcmp(walk.text + walk.offset - len, walk.separator, len);
      SP_GC_ROOT(line);
      fx_y1(blk, sp_box_obj(line, SP_BUILTIN_STRBUF));
      if (L.ctl != FX_CTL_NONE) break;
      if (matched) {
        walk.separator = sp_poly_recv_s(argv[0], name);
        if (sp_str_byte_len(walk.separator) != len) sp_raise_cls("RuntimeError", "string modified");
      }
    }
    *out = L.ctl == FX_CTL_NONE ? r : sp_box_nil();
    return 1;
  }
  if (blk) return 0;
  SP_GC_ROOT_RBVAL(r);
  if (fx_str_bang(r, name, argc, argv, out)) return 1;
  /* encode with an encoding or options: the table has encode with none */
  if (argc >= 1 && FX_IS("encode")) { *out = fx_str_encode(r, name, argc, argv); return 1; }
  /* encode!: the String takes the bytes and the encoding of its encode */
  if (FX_IS("encode!")) {
    fx_str_mut(r, name);
    sp_RbVal t = fx_str_encode(r, name, argc, argv);
    if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
    SP_GC_ROOT_RBVAL(t);
    fx_str_mut(r, name);   /* (a fallback: may freeze it) */
    const char *bytes = sp_poly_to_s(t);
    const int mode = sp_str_encoding_mode_of(bytes);
    sp_poly_str_become(r, bytes);
    sp_String_force_encoding((sp_String *)r.v.p, mode);
    *out = r;
    return 1;
  }
  if (fx_str_case_opts(r, name, argc, argv, out)) return 1;
  /* lines(sep = $/, chomp: false): the row of the table is an emitter of
     spinel, with no function to call, so the lines of the runtime */
  if (FX_IS("lines") && argc <= 2) {
    int n = argc;
    sp_RbVal kw = sp_box_nil();
    if (n && fx_is_hash(argv[n - 1]) && argv[n - 1].v.p == L.kwhash) kw = argv[--n];
    if (n > 1) fx_arity_error(n, 0, 1, 0);
    *out = fx_box_poly_arr(sp_box_nullable_obj((void *)sp_poly_string_lines(r, n == 1 ? argv[0] : sp_box_nil(), kw, n, name),
                                               SP_BUILTIN_STR_ARRAY));
    return 1;
  }
  /* each_line(sep, chomp:) with no block: an Enumerator over the lines */
  if (FX_IS("each_line") && argc >= 1 && argc <= 2) {
    int chomp = 0, n = argc;
    if (fx_is_hash(argv[n - 1]) && argv[n - 1].v.p == L.kwhash) {
      sp_RbVal k = sp_box_sym(sp_sym_intern("chomp"));
      chomp = sp_poly_truthy(sp_PolyPolyHash_get(sp_poly_as_poly_poly_hash(argv[n - 1]), k));
      n--;
    }
    if (n > 1) return 0;
    /* the lines of the runtime, which reads the separator and chomp: */
    sp_RbVal kw = sp_box_nil();
    SP_GC_ROOT_RBVAL(kw);
    if (chomp) {
      sp_PolyPolyHash *h = sp_PolyPolyHash_new();
      kw = sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
      sp_PolyPolyHash_set(h, sp_box_sym(sp_sym_intern("chomp")), sp_box_bool(1));
    }
    sp_StrArray *lines = sp_poly_string_lines(r, n == 1 ? argv[0] : sp_box_nil(), kw, n, name);
    SP_GC_ROOT(lines);
    /* the label names the arguments: each_line("c", chomp: true) */
    const char *m = "";
    SP_GC_ROOT_STR(m);
    for (int i = 0; i < argc; i++) {
      const char *x = sp_poly_inspect(argv[i]);
      SP_GC_ROOT_STR(x);
      if (i == argc - 1 && n < argc) x = sp_str_from_bytes(x + 1, sp_str_byte_len(x) - 2);   /* the braces off a keyword Hash */
      m = sp_sprintf("%s%s%s", m, i ? ", " : "", x);
    }
    m = sp_sprintf("each_line(%s)", m);
    sp_Enumerator *e = sp_Enumerator_new_from(sp_box_str_array(lines));
    SP_GC_ROOT(e);
    sp_enum_with_src(e, r, m);
    *out = sp_box_obj(e, SP_BUILTIN_ENUMERATOR);
    return 1;
  }
  /* unpack(fmt, offset:) and unpack1(fmt, offset:): from the byte offset */
  if ((FX_IS("unpack") || FX_IS("unpack1")) && argc == 2 && fx_is_hash(argv[1]) && argv[1].v.p == L.kwhash) {
    const char *s = sp_poly_recv_s(r, name);
    SP_GC_ROOT_STR(s);
    sp_RbVal k = sp_box_sym(sp_sym_intern("offset"));
    sp_int off = sp_poly_arg_int_chk(sp_PolyPolyHash_get(sp_poly_as_poly_poly_hash(argv[1]), k));
    if (off < 0 || off > (sp_int)sp_str_byte_len(s)) sp_raise_cls("ArgumentError", "offset outside of string");
    sp_PolyArray *p = sp_str_unpack_off(s, sp_poly_arg_str_chk(argv[0]), off);
    *out = name[6] ? sp_PolyArray_get(p, 0) : sp_box_poly_array(p);
    return 1;
  }
  /* split with nil or " " as the pattern: on runs of whitespace, with a
     limit. The table has the form with no argument. */
  if (FX_IS("split") && argc >= 1 && argc <= 2 && (argv[0].tag == SP_TAG_NIL || (fx_is_string(argv[0]) && !strcmp(sp_poly_recv_s(argv[0], name), " "))) &&
      (argc < 2 || argv[1].tag == SP_TAG_INT)) {
    const char *s = sp_poly_recv_s(r, name);
    SP_GC_ROOT_STR(s);
    *out = fx_box_poly_arr(sp_box_nullable_obj(fx_str_split_ws(s, argc == 2 ? argv[1].v.i : 0), SP_BUILTIN_STR_ARRAY));
    return 1;
  }
  /* scan and split with a pattern of no kind: TypeError, as CRuby words it */
  if ((FX_IS("scan") || FX_IS("split")) && argc >= 1 && argc <= 2 && !fx_is_string(argv[0]) && argv[0].tag != SP_TAG_NIL &&
      !(argv[0].tag == SP_TAG_OBJ && argv[0].cls_id == SP_BUILTIN_REGEX))
    sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Regexp)", sp_poly_class_name(argv[0])));
  if ((FX_IS("byteindex") || FX_IS("byterindex")) && argc >= 1 && argc <= 2 &&
      argv[0].tag == SP_TAG_OBJ && argv[0].cls_id == SP_BUILTIN_REGEX) {
    *out = fx_byteindex_re(r, name, argc, argv);
    return 1;
  }
  if ((FX_IS("byteindex") || FX_IS("byterindex")) && argc >= 1 && argc <= 2 && !fx_is_string(argv[0]))
    sp_poly_arg_str_chk(argv[0]);   /* TypeError */
  if (argc == 0) {
    if (FX_IS("dup")) { *out = sp_poly_dup(r, 0); return 1; }
    if (FX_IS("to_str")) { *out = r; return 1; }
    if (FX_IS("clone")) { *out = sp_poly_dup(r, 1); return 1; }
    /* -s: deduplicate plain Strings even when frozen (matching CRuby 3+);
       a frozen subclass or singleton-extended String keeps its own object. */
    if (FX_IS("-@") || FX_IS("dedup")) {
      const FxStrSub *sub = fx_strsub_of(r);
      if (sp_poly_frozen(r) && (r.cls_id != SP_BUILTIN_STRBUF || sub || fx_singleton_of(r, 0))) *out = r;
      else *out = sub ? sp_poly_freeze(fx_strsub_bare_copy(r, sub)) : sp_poly_neg_chk(r);
      return 1;
    }
    if (FX_IS("freeze")) { *out = sp_poly_freeze(r); return 1; }
    if (FX_IS("frozen?")) { *out = sp_box_bool(sp_poly_frozen(r)); return 1; }
    if (FX_IS("object_id")) { *out = sp_box_int((sp_int)(uintptr_t)sp_poly_identity_ptr(r)); return 1; }
    if (FX_IS("to_i")) { *out = fx_str_to_i(sp_poly_recv_s(r, name), -1); return 1; }
    if (FX_IS("clear")) { fx_str_mut(r, name); *out = sp_poly_clear(r); return 1; }
    /* each_char and its kin with no block: an Enumerator, which keeps the
       name of the method for its inspect */
    const char *each = FX_IS("each_char") ? SPL("each_char") : FX_IS("each_byte") ? SPL("each_byte")
                     : FX_IS("each_line") ? SPL("each_line") : FX_IS("each_codepoint") ? SPL("each_codepoint")
                     : NULL;
    if (each) { *out = sp_box_obj(sp_poly_str_each_enum(r, each), SP_BUILTIN_ENUMERATOR); return 1; }
    /* the clusters of \X (re.c); each_grapheme_cluster with a block is in
       fx_str_iter */
    if (FX_IS("grapheme_clusters") || FX_IS("each_grapheme_cluster")) {
      sp_RbVal a = sp_box_poly_array(sp_str_gclusters_poly(sp_poly_recv_s(r, name)));
      SP_GC_ROOT_RBVAL(a);
      *out = name[0] == 'g' ? a : fx_send(a, "each", 0, NULL);
      return 1;
    }
    if (FX_IS("scrub!")) {
      const char *s = fx_str_mut(r, name);
      const char *t = fx_str_scrub_bang(s, NULL);
      if (!sp_poly_str_is_own(r, t)) sp_poly_str_become(r, t);
      *out = r;
      return 1;
    }
  }
  if (argc == 1) {
    sp_RbVal a = argv[0];
    if (FX_IS("[]") || FX_IS("slice")) {
      /* an index that is an object of the program converts by its to_int */
      if (fx_is_fx_object(a)) a = sp_box_int(sp_poly_arg_int_chk(a));
      *out = fx_is_string(a) ? sp_poly_get_str(r, sp_poly_recv_s(a, name)) : sp_poly_index_poly(r, a);
      return 1;
    }
    if (FX_IS("to_i")) { *out = fx_str_to_i(sp_poly_recv_s(r, name), sp_poly_arg_int_chk(a)); return 1; }
    if (FX_IS("getbyte")) { *out = sp_poly_getbyte(r, sp_poly_arg_int_chk(a)); return 1; }
    /* scrub(repl) and scrub!(repl): the invalid byte sequences replaced */
    if (FX_IS("scrub") || FX_IS("scrub!")) {
      const char *rep = sp_poly_arg_str_chk(a);
      SP_GC_ROOT_STR(rep);
      if (FX_IS("scrub")) { *out = sp_box_str_new(sp_str_scrub(sp_poly_recv_s(r, name), rep)); return 1; }
      const char *s = fx_str_mut(r, name);
      const char *t = fx_str_scrub_bang(s, rep);
      if (!sp_poly_str_is_own(r, t)) sp_poly_str_become(r, t);
      *out = r;
      return 1;
    }
    /* (the row of unpack in the table of spinel has an emitter that types
       the answer from a literal format, and so no wrapper) */
    if (FX_IS("unpack")) {
      *out = sp_box_poly_array(sp_str_unpack(sp_poly_recv_s(r, name), sp_poly_arg_str_chk(a)));
      return 1;
    }
    if (FX_IS("unpack1")) {
      *out = sp_PolyArray_get(sp_str_unpack(sp_poly_recv_s(r, name), sp_poly_arg_str_chk(a)), 0);
      return 1;
    }
    /* a Regexp is re.c's; the helper raises TypeError for anything else
       that is no String */
    if (FX_IS("index") || FX_IS("rindex")) {
      *out = sp_box_oint(sp_poly_str_index_val(r, a, name[0] == 'r'));
      return 1;
    }
    if (fx_is_string(a) && (FX_IS("byteindex") || FX_IS("byterindex"))) {
      const char *s = sp_poly_recv_s(r, name), *x = sp_poly_recv_s(a, name);
      *out = sp_box_oint(name[4] == 'r' ? sp_str_byterindex(s, x) : sp_str_byteindex(s, x));
      return 1;
    }
    if (fx_is_string(a) && (FX_IS("partition") || FX_IS("rpartition"))) {
      const char *s = sp_poly_recv_s(r, name), *x = sp_poly_recv_s(a, name);
      *out = fx_box_poly_arr(sp_box_nullable_obj(name[0] == 'r' ? sp_str_rpartition(s, x) : sp_str_partition(s, x),
                                                 SP_BUILTIN_STR_ARRAY));
      return 1;
    }
    /* casecmp and casecmp?: the rows of the table are emitters of spinel;
       the function of the runtime for a boxed receiver */
    if (FX_IS("casecmp") || FX_IS("casecmp?")) { *out = sp_poly_casecmp(r, a, name[7] == '?'); return 1; }
    if (fx_is_string(a) && FX_IS("chomp")) {
      *out = sp_box_str_new(sp_str_chomp_sep(sp_poly_recv_s(r, name), sp_poly_recv_s(a, name)));
      return 1;
    }
    /* the frozen flag of the handle, without a read of its bytes, which
       would make a run of appends quadratic. The append is the builtin
       one: sp_poly_shl looks for a << of the program first, which a super
       from that method would call again. */
    if (FX_IS("<<")) {
      if (!sp_rbval_is_string(r)) fx_str_mut(r, name);
      if (sp_String_is_frozen((sp_String *)r.v.p)) sp_raise_frozen_str(sp_String_cstr((sp_String *)r.v.p));
      if (fx_int_past_fixnum(a)) sp_raise_cls("RangeError", "bignum out of char range");
      *out = sp_poly_str_shl_builtin(r, a);
      return 1;
    }
    if (FX_IS("replace") || FX_IS("initialize_copy")) { fx_str_mut(r, name); *out = sp_poly_replace_any(r, a); return 1; }
    if (FX_IS("force_encoding")) {
      /* a frozen String raises before a bad argument does, as in
         emit_strbuf_force_encoding_mode */
      if (sp_rbval_is_string(r)) {
        sp_String *h = (sp_String *)r.v.p;
        sp_String_force_encoding(h, sp_String_is_frozen(h) ? -1 : sp_force_encoding_mode(a));
      }
      *out = r;
      return 1;
    }
  }
  if (argc == 2) {
    sp_RbVal a = argv[0], b = argv[1];
    if (FX_IS("[]") || FX_IS("slice")) {
      if (fx_is_fx_object(a)) a = sp_box_int(sp_poly_arg_int_chk(a));
      if (fx_is_fx_object(b)) b = sp_box_int(sp_poly_arg_int_chk(b));
    }
    if ((FX_IS("[]") || FX_IS("slice")) && a.tag == SP_TAG_INT && b.tag == SP_TAG_INT) {
      *out = sp_poly_slice(r, a.v.i, b.v.i);
      return 1;
    }
    if (FX_IS("index") || FX_IS("rindex")) {
      *out = sp_box_oint(sp_poly_str_index_from_val(r, a, b, name[0] == 'r'));
      return 1;
    }
    if (fx_is_string(a) && (FX_IS("byteindex") || FX_IS("byterindex"))) {
      const char *s = sp_poly_recv_s(r, name), *x = sp_poly_recv_s(a, name);
      sp_int i = sp_poly_arg_int_chk(b);
      *out = sp_box_oint(name[4] == 'r' ? sp_str_byterindex_from(s, x, i) : sp_str_byteindex_from(s, x, i));
      return 1;
    }
    if (FX_IS("between?")) {
      sp_poly_recv_ck(r, name);
      *out = sp_box_bool(sp_poly_cmp_ck(r, a) >= 0 && sp_poly_cmp_ck(r, b) <= 0);
      return 1;
    }
    if (FX_IS("clamp")) { *out = sp_poly_clamp(r, a, b); return 1; }
    if (fx_is_string(a) && b.tag == SP_TAG_INT && FX_IS("split") && strcmp(sp_poly_recv_s(a, name), " ")) {
      sp_StrArray *p = sp_str_split_limit(sp_poly_recv_s(r, name), sp_poly_recv_s(a, name), b.v.i);
      *out = fx_box_poly_arr(sp_box_nullable_obj(p, SP_BUILTIN_STR_ARRAY));
      return 1;
    }
    if (FX_IS("setbyte")) {
      /* Either conversion can freeze or resize the receiver. Check it
         and resolve negative offsets against the resulting String. */
      sp_int index = sp_poly_arg_int_chk(a);
      sp_int byte = sp_poly_arg_int_chk(b);
      fx_str_mut(r, name);
      sp_String_setbyte(sp_poly_recv_strbuf(r, name), index, byte);
      *out = b;
      return 1;
    }
    if (FX_IS("insert")) { fx_str_mut(r, name); *out = sp_poly_insert(r, sp_poly_arg_int_chk(a), b); return 1; }
    /* s[i] = v, s[range] = v and s["key"] = v */
    if (FX_IS("[]=") && (a.tag == SP_TAG_INT || fx_is_range(a) || fx_is_string(a))) {
      fx_str_mut(r, name);
      if (a.tag == SP_TAG_INT) sp_poly_arr_widen_and_set(r, a.v.i, b);
      else if (fx_is_range(a)) sp_poly_splice_range(r, *(sp_Range *)a.v.p, b);
      else sp_poly_str_aset_key(r, a, b);
      *out = b;
      return 1;
    }
  }
  if (argc == 3 && FX_IS("[]=")) {
    fx_str_mut(r, name);
    sp_poly_splice(r, sp_poly_arg_int_chk(argv[0]), sp_poly_arg_int_chk(argv[1]), argv[2]);
    *out = argv[2];
    return 1;
  }
  /* bytesplice(start, len, str[, sstart, slen]) and bytesplice(range, str[, srange]) */
  if (FX_IS("bytesplice")) {
    if (argc < 2 || argc > 5 || argc == 4)
      sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected %s)", argc,
                                               argc == 4 ? "2, 3, or 5" : "2..5"));
    fx_str_mut(r, name);
    sp_String_bytesplice_vals((sp_String *)r.v.p, argc, argv);
    *out = r;
    return 1;
  }
  /* slice!(...): the part that [] answers, then that part removed */
  if (argc >= 1 && argc <= 2 && FX_IS("slice!")) {
    fx_str_mut(r, name);
    sp_RbVal part = fx_send(r, "[]", argc, argv);
    SP_GC_ROOT_RBVAL(part);
    if (part.tag != SP_TAG_NIL) {
      sp_RbVal args[3] = { argv[0], argc == 2 ? argv[1] : sp_box_nil(), fx_new_string(NULL, 0) };
      SP_GC_ROOT_RBVAL(args[2]);
      if (argc == 1) args[1] = args[2];
      fx_send(r, "[]=", argc + 1, args);
    }
    *out = part;
    return 1;
  }
  /* count, delete and squeeze with two sets or more: the table has the
     one-set form */
  if (argc >= 2) {
    if (FX_IS("count")) { *out = sp_poly_str_setop_n(r, 0, argc, argv); return 1; }
    if (FX_IS("delete")) { *out = sp_poly_str_setop_n(r, 1, argc, argv); return 1; }
    if (FX_IS("squeeze")) { *out = sp_poly_str_setop_n(r, 2, argc, argv); return 1; }
  }
  /* append_as_bytes(*parts): the runtime checks the parts (a String gives
     its bytes, an Integer its low byte, any other value is a TypeError) and
     the frozen state, and grows the receiver once */
  if (FX_IS("append_as_bytes")) {
    fx_str_mut(r, name);
    sp_strbuf_append_as_bytes((sp_String *)r.v.p, argc, argv);
    *out = r;
    return 1;
  }
  /* concat(*parts) and prepend(*parts): the runtime reads all the parts
     before the change (s.concat(s)), takes an Integer of concat as a
     codepoint, and gives the receiver the encoding that the parts make,
     as CRuby does: an empty binary String and a UTF-8 part with a
     character past ASCII make a UTF-8 String. The runtime takes each
     part in its turn, so an Integer of concat that is a Bignum of CRuby
     goes to it as a Bignum: its RangeError comes after the error of a
     part before it. The runtime stops at that part, so it gets the parts
     up to there, in an Array: a call can have more parts than the C
     stack holds. */
  if (FX_IS("concat") || FX_IS("prepend")) {
    fx_str_mut(r, name);
    const sp_RbVal *parts = argv;
    sp_int nparts = argc;
    sp_PolyArray *upto = NULL;
    SP_GC_ROOT(upto);
    for (int i = 0; name[0] == 'c' && i < argc; i++) {
      if (!fx_int_past_fixnum(argv[i])) continue;
      upto = sp_PolyArray_new();
      for (int j = 0; j < i; j++) sp_PolyArray_push(upto, argv[j]);
      sp_PolyArray_push(upto, sp_box_u64(UINT64_MAX));
      parts = upto->data;
      nparts = i + 1;
      break;
    }
    sp_strbuf_concat_list((sp_String *)r.v.p, nparts, parts, name[0] == 'p');
    *out = r;
    return 1;
  }
  return 0;
}

#undef FX_IS
