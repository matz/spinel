/* encoding.c -- the class Encoding, its constants and its methods.

   An Encoding is an SP_TAG_ENCODING value of the runtime, which holds the
   name of the encoding. The runtime gives String#encoding, inspect, ==
   and hash. spinel's codegen gives the constants (codegen_expr.c) and a
   few methods; Fluxpinel gives them here. The runtime keeps one internal
   representation of a String (UTF-8 or ASCII-8BIT): an Encoding of
   another name does not change the bytes. */

#include "fluxpinel.h"

#define FX_IS(s) (!strcmp(name, (s)))

/* the names and aliases of the encodings, and the encoding each names */
static const char *const fx_enc_names[][2] = {
#include "sp_encoding_names.h"
  { NULL, NULL } };

/* Whether the encoding name n gives the constant c, as CRuby names them
   (set_encoding_const): n with "_" for each byte other than a letter or a
   digit, with an uppercase first letter when n starts with a lowercase
   one and has an uppercase one; or that in uppercase. A constant starts
   with an uppercase letter. */
static int fx_enc_const_of(const char *n, const char *c) {
  if (!(c[0] >= 'A' && c[0] <= 'Z')) return 0;
  int has_upper = 0, as = 1, up = 1;
  size_t j = 0;
  for (; n[j]; j++) {
    if (n[j] >= 'A' && n[j] <= 'Z') has_upper = 1;
    char ch = isalnum((unsigned char)n[j]) ? n[j] : '_';
    if ((j ? ch : (char)toupper((unsigned char)ch)) != c[j]) as = 0;
    if (toupper((unsigned char)ch) != c[j]) up = 0;
    if (!c[j]) return 0;
  }
  if (c[j]) return 0;
  /* a lowercase first letter stays only in the uppercase form */
  if (n[0] >= 'a' && n[0] <= 'z' && !has_upper) as = 0;
  return as || up;
}

/* The constant name of Encoding, at its first read: the Encoding of a
   name or an alias, or UNICODE_VERSION. Answers 0 for no such constant.
   The constants are made on demand, so a program that does not read them
   interns no names of them. */
static int fx_encoding_const(FxClass *enc, sp_sym name, sp_RbVal *out) {
  const char *c = sp_sym_to_s(name);
  sp_RbVal v = sp_box_nil();
  /* the Unicode version of the tables of the runtime (lib/regexp/unicase.h) */
  if (!strcmp(c, "UNICODE_VERSION")) {
    if (fx_unicode_version.tag == SP_TAG_NIL) fx_unicode_version = fx_frozen_cstr("17.0.0");
    v = fx_unicode_version;
  }
  for (int i = 0; v.tag == SP_TAG_NIL && fx_enc_names[i][0]; i++)
    if (fx_enc_const_of(fx_enc_names[i][0], c)) v = sp_encoding_find(sp_box_str_fresh(fx_enc_names[i][0]));
  if (v.tag == SP_TAG_NIL) return 0;
  SP_GC_ROOT_RBVAL(v);
  if (!enc->frozen) {
    fx_const_set(enc, name, v);
    FxConst *k = fx_const_own(enc, name);
    if (k) {
      k->at = NULL;
      if (k->loading) k->loading->c.at = NULL;
    }
  }
  *out = v;
  return 1;
}

/* CRuby's Encoding#dummy? and #ascii_compatible?: the encodings that answer
   true and false */
static int fx_enc_in(const char *n, const char *const *list) {
  for (int i = 0; list[i]; i++)
    if (!strcmp(n, list[i])) return 1;
  return 0;
}
static const char *const fx_enc_dummy[] = { "UTF-16", "UTF-32", "IBM037", "ISO-2022-JP", "ISO-2022-JP-2",
                                            "CP50220", "CP50221", "UTF-7", "ISO-2022-JP-KDDI", NULL };
static const char *const fx_enc_not_ascii[] = { "UTF-16BE", "UTF-16LE", "UTF-32BE", "UTF-32LE", NULL };

/* Whether the encoding named n is ASCII-compatible: not a dummy, and not
   one of the wide encodings. */
static int fx_enc_ascii_compat(const char *n) { return !fx_enc_in(n, fx_enc_dummy) && !fx_enc_in(n, fx_enc_not_ascii); }

static const char *const fx_enc_special_names[] = { "locale", "external", "filesystem", "internal" };

static const char *fx_enc_special_target(int k) {
  if (k == 0) return "UTF-8";
  if (k < 3) return sp_encoding_default_external().v.s;
  sp_RbVal d = sp_encoding_default_internal();
  return d.tag == SP_TAG_ENCODING ? d.v.s : NULL;
}

static sp_RbVal fx_enc_names_of(sp_RbVal e) {
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  const char *n = e.tag == SP_TAG_ENCODING ? e.v.s : NULL;
  if (!n) return sp_box_poly_array(a);
  sp_PolyArray_push(a, fx_frozen_cstr(n));
  for (int i = 0; fx_enc_names[i][0]; i++)
    if (!strcmp(fx_enc_names[i][1], n) && strcmp(fx_enc_names[i][0], n))
      sp_PolyArray_push(a, fx_frozen_cstr(fx_enc_names[i][0]));
  for (int k = 0; k < 4; k++) {
    const char *t = fx_enc_special_target(k);
    if (t && !strcmp(t, n)) sp_PolyArray_push(a, fx_frozen_cstr(fx_enc_special_names[k]));
  }
  return sp_box_poly_array(a);
}

static sp_RbVal fx_enc_name_list(void) {
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (int i = 0; fx_enc_names[i][0]; i++) sp_PolyArray_push(a, fx_frozen_cstr(fx_enc_names[i][0]));
  for (int k = 0; k < 4; k++) sp_PolyArray_push(a, fx_frozen_cstr(fx_enc_special_names[k]));
  return sp_box_poly_array(a);
}

static sp_RbVal fx_enc_aliases(void) {
  sp_PolyPolyHash *h = sp_PolyPolyHash_new();
  SP_GC_ROOT(h);
  for (int i = 0; fx_enc_names[i][0]; i++) {
    if (!strcmp(fx_enc_names[i][0], fx_enc_names[i][1])) continue;
    sp_RbVal k = fx_frozen_cstr(fx_enc_names[i][0]);
    SP_GC_ROOT_RBVAL(k);
    sp_PolyPolyHash_set(h, k, fx_frozen_cstr(fx_enc_names[i][1]));
  }
  for (int k = 0; k < 4; k++) {
    const char *t = fx_enc_special_target(k);
    if (!t) continue;
    sp_RbVal kn = fx_frozen_cstr(fx_enc_special_names[k]);
    SP_GC_ROOT_RBVAL(kn);
    sp_PolyPolyHash_set(h, kn, fx_frozen_cstr(t));
  }
  return sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
}

/* A method of an Encoding. Answers 1 and sets *out when it handles the
   call. */
static int fx_encoding_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (r.tag != SP_TAG_ENCODING) return 0;
  /* one Encoding for each encoding, as in CRuby: two values of one name
     are the same object, though the runtime may hold two copies of it */
  if (argc == 1 && FX_IS("equal?")) {
    *out = sp_box_bool(argv[0].tag == SP_TAG_ENCODING && sp_poly_eq(r, argv[0]));
    return 1;
  }
  if (argc) return 0;
  const char *n = r.v.s ? r.v.s : "";
  if (FX_IS("name") || FX_IS("to_s")) { *out = fx_frozen_cstr(n); return 1; }
  if (FX_IS("names")) { *out = fx_enc_names_of(r); return 1; }
  if (FX_IS("dummy?")) { *out = sp_box_bool(fx_enc_in(n, fx_enc_dummy)); return 1; }
  if (FX_IS("ascii_compatible?")) { *out = sp_box_bool(fx_enc_ascii_compat(n)); return 1; }
  return 0;
}

/* The Encoding of a value for Encoding.compatible?: a String's (the
   runtime's UTF-8 or BINARY), a Symbol's and a Regexp's (US-ASCII for
   ASCII bytes, else UTF-8, as CRuby gives them), an Encoding itself; nil
   for a value with none. *str gets a String's value, *ascii whether the
   bytes are all ASCII. */
static sp_RbVal fx_enc_of(sp_RbVal v, int *str, int *ascii) {
  SP_GC_ROOT_RBVAL(v);
  *str = 0;
  *ascii = 1;
  if (v.tag == SP_TAG_ENCODING) return v;
  const char *bytes = NULL;
  if (fx_is_string(v)) { *str = 1; bytes = sp_poly_recv_s(v, "compatible?"); }
  else if (v.tag == SP_TAG_SYM) bytes = sp_sym_to_s((sp_sym)v.v.i);
  else if (fx_is_regexp(v)) bytes = sp_poly_recv_s(fx_send(v, "source", 0, NULL), "compatible?");
  else return sp_box_nil();
  SP_GC_ROOT_STR(bytes);
  *ascii = sp_str_ascii_only(bytes);   /* by the byte length: a NUL is a byte of the value */
  if (*str) return fx_send(v, "encoding", 0, NULL);
  return *ascii ? sp_encoding_find(sp_box_str_fresh("US-ASCII")) : sp_box_encoding(sp_encoding_utf8());
}

/* Encoding.compatible?(a, b): the Encoding a String of the two would have,
   or nil, as CRuby decides it (enc_compatible_latter): one Encoding is it;
   an empty String takes the other's; two ASCII-compatible encodings go
   by the ASCII-only side, and a value that is no String counts as its
   encoding's contents. */
static sp_RbVal fx_enc_compatible(sp_RbVal a, sp_RbVal b) {
  SP_GC_ROOT_RBVAL(a);
  SP_GC_ROOT_RBVAL(b);
  int str1, str2, ascii1, ascii2;
  sp_RbVal e1 = fx_enc_of(a, &str1, &ascii1);
  SP_GC_ROOT_RBVAL(e1);
  sp_RbVal e2 = fx_enc_of(b, &str2, &ascii2);
  SP_GC_ROOT_RBVAL(e2);
  if (e1.tag != SP_TAG_ENCODING || e2.tag != SP_TAG_ENCODING) return sp_box_nil();
  if (sp_poly_eq(e1, e2)) return e1;
  if (str2 && sp_poly_length(b) == 0) return e1;
  if (str1 && str2 && sp_poly_length(a) == 0) return fx_enc_ascii_compat(e1.v.s) && ascii2 ? e1 : e2;
  if (!fx_enc_ascii_compat(e1.v.s) || !fx_enc_ascii_compat(e2.v.s)) return sp_box_nil();
  /* a value that is no String has the encoding of its contents */
  if (!str2 && !strcmp(e2.v.s, "US-ASCII")) return e1;
  if (!str1 && !strcmp(e1.v.s, "US-ASCII")) return e2;
  /* the flags of the String side first, while e1 and e2 stay with their
     arguments: an ASCII-only String yields to the encoding of the other
     side, whichever side that is, as CRuby's enc_compatible_latter has it
     ("a".b beside Encoding::UTF_8 answers UTF-8; Encoding::BINARY beside
     "a" answers UTF-8 too, the String's, which is then e2) */
  if (!str1) { int t = str1; str1 = str2; str2 = t; t = ascii1; ascii1 = ascii2; ascii2 = t; }
  if (str1) {
    if (str2) {
      if (ascii1 != ascii2) return ascii1 ? e2 : e1;
      if (ascii2) return e1;
    }
    if (ascii1) return e2;
  }
  return sp_box_nil();
}

/* The special names match without regard to case, as CRuby's setters do. */
static int fx_enc_name_ieq(const char *a, const char *b) {
  for (; *a && *b; a++, b++)
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
  return *a == *b;
}

/* Encoding.default_external= and default_internal=: an Encoding or a name.
   "internal", "external", "locale" and "filesystem" name the default they
   stand for, as CRuby 4.0.10 resolves them; "internal" with no default
   internal set is BINARY. Answers the argument. */
static sp_RbVal fx_enc_set_default(int internal, sp_RbVal v) {
  if (sp_rbval_is_string(v)) {
    const char *n = sp_rbval_string_bytes(v);
    for (int k = 0; k < 4; k++) {
      if (!fx_enc_name_ieq(n, fx_enc_special_names[k])) continue;
      const char *t = fx_enc_special_target(k);
      if (!t) t = "ASCII-8BIT";
      sp_RbVal name = fx_new_string((const uint8_t *)t, strlen(t));
      SP_GC_ROOT_RBVAL(name);
      sp_RbVal e = sp_encoding_find(name);
      if (internal) sp_encoding_set_default_internal(e);
      else sp_encoding_set_default_external(e);
      return v;
    }
  }
  if (internal) sp_encoding_set_default_internal(v);
  else sp_encoding_set_default_external(v);
  return v;
}

/* A class method of Encoding. Answers 1 and sets *out when it handles the
   call. */
static int fx_encoding_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (k->cls_id >= 0 || strcmp(k->name, "Encoding")) return 0;
  if (FX_IS("compatible?") && argc == 2) { *out = fx_enc_compatible(argv[0], argv[1]); return 1; }
  if (FX_IS("find") && argc == 1) { *out = sp_encoding_find(argv[0]); return 1; }
  if (FX_IS("list") && argc == 0) { *out = sp_box_poly_array(sp_encoding_list()); return 1; }
  if (FX_IS("name_list") && argc == 0) { *out = fx_enc_name_list(); return 1; }
  if (FX_IS("aliases") && argc == 0) { *out = fx_enc_aliases(); return 1; }
  if (FX_IS("default_external") && argc == 0) { *out = sp_encoding_default_external(); return 1; }
  if (FX_IS("default_internal") && argc == 0) { *out = sp_encoding_default_internal(); return 1; }
  if (FX_IS("default_external=") && argc == 1) { *out = fx_enc_set_default(0, argv[0]); return 1; }
  if (FX_IS("default_internal=") && argc == 1) { *out = fx_enc_set_default(1, argv[0]); return 1; }
  /* an Encoding is made only by the runtime */
  if (FX_IS("new")) sp_raise_nomethod(sp_nomethod_msg(name, fx_class_box(k)));
  if (FX_IS("allocate")) sp_raise_cls("TypeError", "allocator undefined for Encoding");
  return 0;
}

#undef FX_IS
