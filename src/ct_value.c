/* Compile-time values and the operations on them (ct_value.h). */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ct_value.h"
#include "types.h"

static void *mv_alloc(void *p, size_t n) {
  void *r = sp_xrealloc(p, n);
  return r;
}
static void *mv_calloc(size_t n, size_t size) {
  void *r = sp_xcalloc(n, size);
  return r;
}

void mvb_putn(MvBuf *b, const char *s, size_t n) {
  if (b->len + n + 1 > b->cap) {
    b->cap = (b->len + n + 1) * 2 + 64;
    b->p = mv_alloc(b->p, b->cap);
  }
  memcpy(b->p + b->len, s, n);
  b->len += n;
  b->p[b->len] = 0;
}

void mvb_puts(MvBuf *b, const char *s) { mvb_putn(b, s, strlen(s)); }

Mv mv_nil(void) { Mv v; memset(&v, 0, sizeof v); v.k = MV_NIL; return v; }

Mv mv_str(const char *s, size_t n, MvKind k) {
  Mv v; memset(&v, 0, sizeof v); v.k = k;
  v.s = mv_alloc(NULL, n + 1); memcpy(v.s, s, n); v.s[n] = 0;
  v.slen = n;
  return v;
}

int mv_truthy(Mv v) { return v.k != MV_NIL && v.k != MV_FALSE && v.k != MV_UNDEF; }

Mv mv_undef(void) { Mv v; memset(&v, 0, sizeof v); v.k = MV_UNDEF; return v; }

Mv mv_hash(int n) {
  Mv v = mv_nil(); v.k = MV_HASH; v.n = n;
  v.a = mv_calloc((size_t)n * 2 + 1, sizeof(Mv));
  return v;
}

int mv_hash_get(Mv h, Mv key, Mv *out) {
  for (int i = 0; h.k == MV_HASH && i < h.n; i++)
    if (mv_eq(h.a[2 * i], key)) { *out = h.a[2 * i + 1]; return 1; }
  return 0;
}

/* the distinct Arrays and Hashes v is or holds, by their element storage,
   each once: a child two elements share (`x1 = [x0, x0]`) is expanded once,
   not once per path to it (the lookup in the set is a scan, so the work
   grows with the containers and the references to them, which a frame's
   64 locals and self's state bound) */
typedef struct { const Mv **p; int n, cap; } MvSet;
static void mv_containers(Mv v, MvSet *s) {
  if (v.k != MV_ARR && v.k != MV_HASH) return;
  for (int i = 0; i < s->n; i++) if (s->p[i] == v.a) return;
  if (s->n == s->cap) { s->cap = s->cap ? s->cap * 2 : 16; s->p = sp_xrealloc(s->p, sizeof *s->p * (size_t)s->cap); }
  s->p[s->n++] = v.a;
  for (int i = 0; i < (v.k == MV_HASH ? 2 : 1) * v.n; i++) mv_containers(v.a[i], s);
}

int mv_holds_float(Mv v) {
  if (v.k == MV_FLT) return 1;
  int n = v.k == MV_ARR ? v.n : v.k == MV_HASH ? 2 * v.n : 0;
  for (int i = 0; i < n; i++) if (mv_holds_float(v.a[i])) return 1;
  return 0;
}
int mv_holds_container(Mv v) {
  for (int i = 0; (v.k == MV_ARR || v.k == MV_HASH) && i < (v.k == MV_HASH ? 2 : 1) * v.n; i++)
    if (v.a[i].k == MV_ARR || v.a[i].k == MV_HASH || v.a[i].k == MV_REF) return 1;
  return 0;
}
/* (past a depth, or a number of containers -- a child two elements share
   is walked once per path to it -- it may) */
static int mv_holds_ref_in(Mv v, int depth, int *budget) {
  if (v.k == MV_REF) return 1;
  if (v.k != MV_ARR && v.k != MV_HASH) return 0;
  if (depth > 16 || --*budget < 0) return 1;
  for (int i = 0; i < (v.k == MV_HASH ? 2 : 1) * v.n; i++) if (mv_holds_ref_in(v.a[i], depth + 1, budget)) return 1;
  return 0;
}
int mv_holds_ref(Mv v) { int budget = 4096; return mv_holds_ref_in(v, 0, &budget); }
int mv_holds_mutable(Mv v) {
  if (v.k != MV_ARR && v.k != MV_HASH) return 0;
  int n = v.k == MV_HASH ? 2 * v.n : v.n;
  for (int i = 0; i < n; i++) {
    Mv x = v.a[i];
    if (x.k == MV_ARR || x.k == MV_HASH || x.k == MV_REF || (x.k == MV_STR && !x.frozen)) return 1;
  }
  return 0;
}

int mv_shares(Mv a, Mv b) {
  if ((a.k != MV_ARR && a.k != MV_HASH) || (b.k != MV_ARR && b.k != MV_HASH)) return 0;
  MvSet sa = {0}, sb = {0};
  mv_containers(a, &sa); mv_containers(b, &sb);
  int hit = 0;
  for (int i = 0; i < sa.n && !hit; i++)
    for (int j = 0; j < sb.n && !hit; j++) hit = sa.p[i] == sb.p[j];
  free(sa.p); free(sb.p);
  return hit;
}

void mv_to_s(Mv v, MvBuf *b) {
  char tmp[32];
  switch (v.k) {
  case MV_NIL: break;
  case MV_TRUE: mvb_puts(b, "true"); break;
  case MV_FALSE: mvb_puts(b, "false"); break;
  case MV_INT: snprintf(tmp, sizeof tmp, "%lld", v.i); mvb_puts(b, tmp); break;
  case MV_STR: case MV_SYM: mvb_puts(b, v.s); break;
  default: break;
  }
}

int mv_sym_plain(const char *s) {
  if (!*s) return 0;
  if (!(isalpha((unsigned char)s[0]) || s[0] == '_')) return 0;
  for (const char *p = s; *p; p++) {
    if (isalnum((unsigned char)*p) || *p == '_') continue;
    if ((*p == '?' || *p == '!' || *p == '=') && p[1] == 0) continue;
    return 0;
  }
  return 1;
}

static void mv_quote(const char *s, MvBuf *b) {
  mvb_puts(b, "\"");
  for (const char *p = s; *p; p++) {
    char e[8];
    unsigned char ch = (unsigned char)*p;
    if (ch == '"' || ch == '\\' || ch == '#') { e[0] = '\\'; e[1] = (char)ch; e[2] = 0; }
    else if (ch == '\n') memcpy(e, "\\n", 3);
    else if (ch == '\t') memcpy(e, "\\t", 3);
    else if (ch < 0x20) snprintf(e, sizeof e, "\\x%02x", ch);
    else { e[0] = (char)ch; e[1] = 0; }
    mvb_puts(b, e);
  }
  mvb_puts(b, "\"");
}

void mv_inspect(Mv v, MvBuf *b) {
  switch (v.k) {
  case MV_NIL: mvb_puts(b, "nil"); break;
  case MV_STR: mv_quote(v.s, b); break;
  case MV_SYM:
    mvb_puts(b, ":");
    if (mv_sym_plain(v.s)) mvb_puts(b, v.s); else mv_quote(v.s, b);
    break;
  case MV_ARR:
    mvb_puts(b, "[");
    for (int i = 0; i < v.n; i++) { if (i) mvb_puts(b, ", "); mv_inspect(v.a[i], b); }
    mvb_puts(b, "]");
    break;
  case MV_HASH:   /* CRuby 3.4's: `{a: 1, "b" => 2}` */
    mvb_puts(b, "{");
    for (int i = 0; i < v.n; i++) {
      if (i) mvb_puts(b, ", ");
      if (v.a[2 * i].k == MV_SYM && mv_sym_plain(v.a[2 * i].s)) { mvb_puts(b, v.a[2 * i].s); mvb_puts(b, ": "); }
      else { mv_inspect(v.a[2 * i], b); mvb_puts(b, " => "); }
      mv_inspect(v.a[2 * i + 1], b);
    }
    mvb_puts(b, "}");
    break;
  default: mv_to_s(v, b); break;
  }
}

/* It quotes for Ruby source (`"\#"`, `"\x1b"`), which reads back as the
   same value but is not the text CRuby prints, and quotes every operator
   Symbol (`:"+"`), so a value whose inspect becomes program DATA (output, a
   constant) is followed only when it is plain: printable ASCII Strings with
   nothing to escape, Symbols spelled as identifiers, integers, nil, booleans
   and Arrays of them. */
int mv_inspect_exact(Mv v) {
  switch (v.k) {
  case MV_NIL: case MV_TRUE: case MV_FALSE: case MV_INT: return 1;
  case MV_STR:
    for (const char *p = v.s; *p; p++) {
      unsigned char ch = (unsigned char)*p;
      if (ch < 0x20 || ch > 0x7e || ch == '"' || ch == '\\' || ch == '#') return 0;
    }
    return 1;
  case MV_SYM: return mv_sym_plain(v.s);
  case MV_ARR:
    for (int i = 0; i < v.n; i++) if (!mv_inspect_exact(v.a[i])) return 0;
    return 1;
  case MV_HASH:   /* (a Symbol key that needs quotes is printed `"a b": 1`, as is one ending in `=`, `"a=": 1`: not followed) */
    for (int i = 0; i < 2 * v.n; i++)
      if (!mv_inspect_exact(v.a[i]) ||
          (i % 2 == 0 && v.a[i].k == MV_SYM && (!mv_sym_plain(v.a[i].s) || v.a[i].s[strlen(v.a[i].s) - 1] == '=')))
        return 0;
    return 1;
  default: return 0;
  }
}

int mv_eq(Mv a, Mv b) {
  if (a.k != b.k) return 0;
  switch (a.k) {
  case MV_INT: return a.i == b.i;
  case MV_STR: case MV_SYM: case MV_FLT: return a.slen == b.slen && (a.slen == 0 || memcmp(a.s, b.s, a.slen) == 0);
  case MV_ARR:
    if (a.n != b.n) return 0;
    for (int i = 0; i < a.n; i++) if (!mv_eq(a.a[i], b.a[i])) return 0;
    return 1;
  case MV_HASH: {   /* the same pairs, in any order */
    if (a.n != b.n) return 0;
    for (int i = 0; i < a.n; i++) {
      Mv bv;
      if (!mv_hash_get(b, a.a[2 * i], &bv) || !mv_eq(a.a[2 * i + 1], bv)) return 0;
    }
    return 1;
  }
  default: return 1;
  }
}

int mv_ascii(const char *s) {
  for (; *s; s++) if ((unsigned char)*s >= 0x80) return 0;
  return 1;
}

static int mv_pat_class(const char *p, const char *e, MvPat *pt) {
  /* p after the `[`; e the end of the pattern */
  int neg = 0;
  memset(pt->set, 0, sizeof pt->set);
  if (p < e && *p == '^') { neg = 1; p++; }
  int first = 1;
  while (p < e && (*p != ']' || first)) {
    unsigned char ch;
    if (*p == '\\') {
      if (p + 1 >= e || isalnum((unsigned char)p[1])) return -1;
      ch = (unsigned char)p[1]; p += 2;
    }
    else if (*p == '[' || (*p == '&' && p + 1 < e && p[1] == '&')) return -1;   /* nested, or an intersection */
    else ch = (unsigned char)*p++;
    if (ch >= 0x80) return -1;
    if (p + 1 < e && *p == '-' && p[1] != ']') {
      unsigned char hi;
      if (p[1] == '\\') {
        if (p + 2 >= e || isalnum((unsigned char)p[2])) return -1;
        hi = (unsigned char)p[2]; p += 3;
      }
      else { hi = (unsigned char)p[1]; p += 2; }
      if (hi < ch || hi >= 0x80) return -1;
      for (unsigned x = ch; x <= hi; x++) pt->set[x] = 1;
    }
    else pt->set[ch] = 1;
    first = 0;
  }
  if (p >= e) return -1;
  if (neg) for (int x = 0; x < 256; x++) pt->set[x] = !pt->set[x];
  return 0;
}

int mv_pat_regexp(const char *p, const char *e, MvPat *pt) {
  memset(pt, 0, sizeof *pt);
  if (p >= e) return 0;
  const char *q = NULL;
  if (*p == '[') {
    const char *r = p + 1;
    int first = 1;
    while (r < e && (*r != ']' || first)) { if (*r == '\\') r++; r++; first = 0; }
    if (r >= e) return 0;
    if (mv_pat_class(p + 1, e, pt) < 0) return 0;
    q = r + 1;
  }
  else if (*p == '\\' && p + 1 < e && !isalnum((unsigned char)p[1]) && (unsigned char)p[1] < 0x80) {
    pt->set[(unsigned char)p[1]] = 1; q = p + 2;
  }
  else if (*p == '/' && p + 1 < e && p[1] == '+') {
    pt->set['/'] = 1; q = p + 1;
  }
  if (q) {
    if (q < e && *q == '+') { pt->plus = 1; q++; }
    return q == e;
  }
  /* a run of literal characters */
  for (const char *r = p; r < e; r++)
    if (strchr(".^$|()?*+{}[]\\#", *r) || (unsigned char)*r >= 0x80) return 0;
  pt->lit = 1; pt->text = p; pt->tn = (size_t)(e - p);
  return 1;
}

static size_t mv_pat_at(const MvPat *pt, const char *s) {
  if (pt->lit) return strncmp(s, pt->text, pt->tn) == 0 ? pt->tn : 0;
  size_t n = 0;
  while (s[n] && pt->set[(unsigned char)s[n]]) { n++; if (!pt->plus) break; }
  return n;
}

/* ---- the methods the evaluators run on a value ---- */

enum { MV_SUB_LONGEST = 1 << 20 };   /* (each match may put in a String as long as the receiver: not known past it) */
int mv_sub(Mv r, const MvPat *pt, const char *rep, int all, Mv *out) {
  if (r.k != MV_STR || !mv_ascii(r.s) || strchr(rep, '\\')) return 0;
  MvBuf b = {0};
  int did = 0;
  for (const char *p = r.s; *p; ) {
    size_t m = (all || !did) ? mv_pat_at(pt, p) : 0;
    if (m) { mvb_puts(&b, rep); p += m; did = 1; }
    else mvb_putn(&b, p++, 1);
    if (b.len > MV_SUB_LONGEST) { free(b.p); return 0; }
  }
  *out = mv_str(b.p ? b.p : "", b.len, MV_STR); free(b.p);
  return 1;
}

typedef enum {
  MVOP_NIL_P, MVOP_NOT, MVOP_TO_S, MVOP_TO_SYM, MVOP_INSPECT, MVOP_CASE, MVOP_COMPACT, MVOP_REVERSE,
  MVOP_SIZE, MVOP_FIRST, MVOP_LAST, MVOP_JOIN, MVOP_CMP, MVOP_EQ, MVOP_ADD, MVOP_MUL, MVOP_POW, MVOP_SUB, MVOP_AREF,
  MVOP_INCLUDE, MVOP_FETCH, MVOP_EMPTY, MVOP_KEYS, MVOP_VALUES, MVOP_TO_H, MVOP_ANY, MVOP_FREEZE,
  MVOP_FLATTEN, MVOP_UNIQ, MVOP_SORT, MVOP_TO_A, MVOP_UNION, MVOP_INTERSECT, MVOP_MERGE, MVOP_EXCEPT, MVOP_SLICE, MVOP_TAKE, MVOP_DROP,
  MVOP_ZIP, MVOP_STARTS, MVOP_ENDS, MVOP_CUT_PREFIX, MVOP_CUT_SUFFIX,
  MVOP_DELETE, MVOP_CHOMP, MVOP_STRIP, MVOP_SPLIT, MVOP_DUP, MVOP_INDEX, MVOP_COUNT
} MvOp;
static const struct { const char *name; int argc; MvOp op; } mv_ops[] = {
  { "nil?", 0, MVOP_NIL_P }, { "!", 0, MVOP_NOT }, { "to_s", 0, MVOP_TO_S }, { "to_sym", 0, MVOP_TO_SYM },
  { "intern", 0, MVOP_TO_SYM },
  { "inspect", 0, MVOP_INSPECT }, { "downcase", 0, MVOP_CASE }, { "upcase", 0, MVOP_CASE },
  { "capitalize", 0, MVOP_CASE }, { "compact", 0, MVOP_COMPACT }, { "reverse", 0, MVOP_REVERSE },
  { "size", 0, MVOP_SIZE }, { "length", 0, MVOP_SIZE }, { "first", 0, MVOP_FIRST }, { "last", 0, MVOP_LAST },
  { "join", 0, MVOP_JOIN }, { "join", 1, MVOP_JOIN },
  { "<", 1, MVOP_CMP }, { ">", 1, MVOP_CMP }, { "<=", 1, MVOP_CMP }, { ">=", 1, MVOP_CMP },
  { "==", 1, MVOP_EQ }, { "!=", 1, MVOP_EQ }, { "+", 1, MVOP_ADD }, { "*", 1, MVOP_MUL }, { "**", 1, MVOP_POW },
  { "-", 1, MVOP_SUB }, { "[]", 1, MVOP_AREF },
  { "include?", 1, MVOP_INCLUDE }, { "member?", 1, MVOP_INCLUDE }, { "key?", 1, MVOP_INCLUDE }, { "has_key?", 1, MVOP_INCLUDE },
  { "fetch", 1, MVOP_FETCH }, { "empty?", 0, MVOP_EMPTY }, { "keys", 0, MVOP_KEYS }, { "values", 0, MVOP_VALUES },
  { "to_h", 0, MVOP_TO_H }, { "any?", 0, MVOP_ANY }, { "freeze", 0, MVOP_FREEZE },
  { "flatten", 0, MVOP_FLATTEN }, { "uniq", 0, MVOP_UNIQ }, { "sort", 0, MVOP_SORT }, { "to_a", 0, MVOP_TO_A },
  { "|", 1, MVOP_UNION }, { "union", 1, MVOP_UNION }, { "&", 1, MVOP_INTERSECT }, { "merge", 1, MVOP_MERGE },
  { "except", 1, MVOP_EXCEPT }, { "slice", 1, MVOP_SLICE }, { "first", 1, MVOP_TAKE }, { "take", 1, MVOP_TAKE }, { "drop", 1, MVOP_DROP },
  { "zip", 1, MVOP_ZIP }, { "start_with?", 1, MVOP_STARTS }, { "end_with?", 1, MVOP_ENDS },
  { "delete_prefix", 1, MVOP_CUT_PREFIX }, { "delete_suffix", 1, MVOP_CUT_SUFFIX },
  { "delete", 1, MVOP_DELETE }, { "chomp", 0, MVOP_CHOMP }, { "chomp", 1, MVOP_CUT_SUFFIX }, { "strip", 0, MVOP_STRIP },
  { "split", 1, MVOP_SPLIT }, { "dup", 0, MVOP_DUP }, { "index", 1, MVOP_INDEX }, { "find_index", 1, MVOP_INDEX }, { "count", 0, MVOP_COUNT },
};

int mv_call_index(const char *name, size_t len) {
  static const char *const subs[] = { "sub", "gsub" };
  int n = (int)(sizeof mv_ops / sizeof mv_ops[0]);
  _Static_assert(sizeof mv_ops / sizeof mv_ops[0] + 2 <= MV_CALL_NAMES, "a number for each name");
  for (int i = 0; i < n + 2; i++) {
    const char *s = i < n ? mv_ops[i].name : subs[i - n];
    if (strlen(s) == len && memcmp(s, name, len) == 0) return i;
  }
  return -1;
}

/* r's elements joined, with sep between them (NULL: none); 0 for a nested
   Array, which CRuby flattens, and for a Hash, which CRuby spells with
   Hash#to_s (mv_to_s writes nothing for one) */
static int mv_join(Mv r, const char *sep, Mv *out) {
  for (int i = 0; i < r.n; i++) if (r.a[i].k == MV_ARR || r.a[i].k == MV_HASH) return 0;
  MvBuf b = {0};
  for (int i = 0; i < r.n; i++) {
    if (i && sep) mvb_puts(&b, sep);
    mv_to_s(r.a[i], &b);
  }
  *out = mv_str(b.p ? b.p : "", b.len, MV_STR); free(b.p);
  return 1;
}

static int mv_str_contains(const char *hay, size_t hlen, const char *ndl, size_t nlen) {
  if (nlen == 0) return 1;
  if (nlen > hlen) return 0;
  for (size_t i = 0; i <= hlen - nlen; i++)
    if (memcmp(hay + i, ndl, nlen) == 0) return 1;
  return 0;
}

/* a new Array with room for n elements, none yet */
static Mv mv_arr(int n) {
  Mv v = mv_nil();
  v.k = MV_ARR; v.a = mv_calloc((size_t)n + 1, sizeof(Mv));
  return v;
}
static int mv_arr_has(Mv v, Mv x) {
  for (int i = 0; i < v.n; i++) if (mv_eq(v.a[i], x)) return 1;
  return 0;
}
/* the elements of Array r and of the Arrays it holds: how many, and into out where it is given */
static int mv_flatten(Mv r, Mv *out, int depth) {
  int n = 0;
  if (depth > 32) return 1 << 20;   /* (an Array that holds itself among them) */
  for (int i = 0; i < r.n; i++) {
    if (r.a[i].k == MV_ARR) n += mv_flatten(r.a[i], out, depth + 1);
    else { if (out) out->a[out->n++] = r.a[i]; n++; }
    if (n > (1 << 16)) return 1 << 20;
  }
  return n;
}
/* a <=> b of two Integers, two Strings or two Symbols; 0 for another pair, which is not compared here */
static int mv_order(Mv a, Mv b, int *cmp) {
  if (a.k != b.k || (a.k != MV_INT && a.k != MV_STR && a.k != MV_SYM)) return 0;
  if (a.k == MV_INT) { *cmp = a.i < b.i ? -1 : a.i > b.i; return 1; }
  size_t m = a.slen < b.slen ? a.slen : b.slen;
  int c = m ? memcmp(a.s, b.s, m) : 0;
  *cmp = c ? c : a.slen < b.slen ? -1 : a.slen > b.slen;
  return 1;
}
/* Hash h with the pairs of `with` set in it (keep NULL), or its pairs whose key is `*keep` (only) or is not */
static Mv mv_hash_with(Mv h, Mv with, const Mv *key, int only) {
  Mv v = mv_hash(h.n + with.n);
  v.n = 0;
  for (int i = 0; i < h.n; i++) {
    if (key && mv_eq(h.a[2 * i], *key) != only) continue;
    v.a[2 * v.n] = h.a[2 * i]; v.a[2 * v.n + 1] = h.a[2 * i + 1]; v.n++;
  }
  for (int i = 0; i < with.n; i++) {
    int at = 0;
    while (at < v.n && !mv_eq(v.a[2 * at], with.a[2 * i])) at++;
    if (at == v.n) { v.a[2 * at] = with.a[2 * i]; v.n++; }
    v.a[2 * at + 1] = with.a[2 * i + 1];
  }
  return v;
}

int mv_call(const char *name, Mv r, int argc, Mv a0, Mv *out) {
  if (r.k == MV_UNDEF || (argc == 1 && a0.k == MV_UNDEF)) return 0;
  int op = -1;
  for (size_t i = 0; i < sizeof mv_ops / sizeof mv_ops[0] && op < 0; i++)
    if (mv_ops[i].argc == argc && strcmp(mv_ops[i].name, name) == 0) op = (int)mv_ops[i].op;
  /* (an MV_REF's value is not known: only a reader that hands it back, or
     answers by the container alone -- a Hash's keys are never one) */
  if (r.k == MV_REF || (argc == 1 && mv_holds_ref(a0))) return 0;
  if (mv_holds_ref(r) &&
      !(op == MVOP_AREF || op == MVOP_FETCH || op == MVOP_SIZE || op == MVOP_EMPTY || op == MVOP_KEYS ||
        op == MVOP_VALUES || op == MVOP_FIRST || op == MVOP_LAST || ((op == MVOP_INCLUDE || op == MVOP_ANY) && r.k == MV_HASH)))
    return 0;
  if ((argc == 1 && op != MVOP_MERGE && mv_holds_float(a0)) ||
      (mv_holds_float(r) &&
       !(op == MVOP_NIL_P || op == MVOP_NOT || op == MVOP_AREF || op == MVOP_FETCH || op == MVOP_SIZE || op == MVOP_EMPTY || op == MVOP_KEYS ||
         op == MVOP_VALUES || op == MVOP_FIRST || op == MVOP_LAST || op == MVOP_DUP || op == MVOP_MERGE || (op == MVOP_INCLUDE && r.k == MV_HASH))))
    return 0;
  switch (op) {
  case MVOP_NIL_P: *out = mv_nil(); out->k = r.k == MV_NIL ? MV_TRUE : MV_FALSE; return 1;
  case MVOP_NOT: *out = mv_nil(); out->k = mv_truthy(r) ? MV_FALSE : MV_TRUE; return 1;
  case MVOP_TO_S: {
    if (r.k == MV_ARR || r.k == MV_HASH) return 0;
    if (r.k == MV_STR) { *out = r; return 1; }   /* String#to_s answers the String itself */
    MvBuf b = {0}; mv_to_s(r, &b); *out = mv_str(b.p ? b.p : "", b.len, MV_STR); free(b.p);
    /* (nil's, true's and false's are each one frozen String CRuby shares) */
    out->frozen = r.k == MV_NIL || r.k == MV_TRUE || r.k == MV_FALSE;
    return 1;
  }
  case MVOP_TO_SYM:
    if (r.k != MV_STR && (r.k != MV_SYM || name[0] == 'i')) return 0;   /* (Symbol has no intern) */
    *out = r; out->k = MV_SYM; out->frozen = out->lit = 0;
    return 1;
  case MVOP_INSPECT: {
    if (!mv_inspect_exact(r)) return 0;
    MvBuf b = {0}; mv_inspect(r, &b); *out = mv_str(b.p ? b.p : "", b.len, MV_STR); free(b.p);
    out->frozen = r.k == MV_TRUE || r.k == MV_FALSE;   /* (as their to_s; nil's is a new String) */
    return 1;
  }
  case MVOP_CASE:
    /* case mapping and length only over ASCII: CRuby's are by character,
       with Unicode case rules */
    if ((r.k != MV_STR && r.k != MV_SYM) || !mv_ascii(r.s)) return 0;
    *out = mv_str(r.s, strlen(r.s), r.k);
    for (char *p = out->s; *p; p++) {
      if (name[0] == 'd') *p = (char)tolower((unsigned char)*p);
      else if (name[0] == 'u') *p = (char)toupper((unsigned char)*p);
      else *p = (char)(p == out->s ? toupper((unsigned char)*p) : tolower((unsigned char)*p));
    }
    return 1;
  case MVOP_COMPACT: {
    if (r.k == MV_HASH) {   /* (its pairs whose value is not nil) */
      Mv h = mv_hash(r.n);
      h.n = 0;
      for (int i = 0; i < r.n; i++)
        if (r.a[2 * i + 1].k != MV_NIL) { h.a[2 * h.n] = r.a[2 * i]; h.a[2 * h.n + 1] = r.a[2 * i + 1]; h.n++; }
      *out = h;
      return 1;
    }
    if (r.k != MV_ARR) return 0;
    Mv v = r; v.a = mv_calloc((size_t)r.n + 1, sizeof(Mv)); v.n = 0; v.frozen = 0;   /* (a new Array) */
    for (int i = 0; i < r.n; i++) if (r.a[i].k != MV_NIL) v.a[v.n++] = r.a[i];
    *out = v;
    return 1;
  }
  case MVOP_REVERSE: {
    if (r.k != MV_ARR) return 0;
    Mv v = r; v.a = mv_calloc((size_t)r.n + 1, sizeof(Mv)); v.frozen = 0;
    for (int i = 0; i < r.n; i++) v.a[i] = r.a[r.n - i - 1];
    *out = v;
    return 1;
  }
  case MVOP_SIZE:
    if (r.k == MV_NIL) return 0;
    *out = mv_nil(); out->k = MV_INT;
    out->i = (r.k == MV_ARR || r.k == MV_HASH) ? r.n : (r.k == MV_STR || r.k == MV_SYM) ? (long long)strlen(r.s) : 0;
    return r.k == MV_ARR || r.k == MV_HASH || ((r.k == MV_STR || r.k == MV_SYM) && mv_ascii(r.s));
  case MVOP_FIRST: case MVOP_LAST:
    if (r.k != MV_ARR) return 0;
    *out = r.n == 0 ? mv_nil() : r.a[op == MVOP_FIRST ? 0 : r.n - 1];
    return 1;
  case MVOP_JOIN:
    if (r.k != MV_ARR || (argc == 1 && a0.k != MV_STR && a0.k != MV_NIL)) return 0;
    return mv_join(r, argc == 1 && a0.k == MV_STR ? a0.s : NULL, out);
  case MVOP_CMP: {
    int cmp;
    if (r.k == MV_INT && a0.k == MV_INT)
      cmp = r.i < a0.i ? -1 : r.i > a0.i ? 1 : 0;
    else if (r.k == MV_STR && a0.k == MV_STR) {
      size_t m = r.slen < a0.slen ? r.slen : a0.slen;
      int c = m ? memcmp(r.s, a0.s, m) : 0;
      cmp = c != 0 ? (c < 0 ? -1 : 1) : (r.slen < a0.slen ? -1 : r.slen > a0.slen ? 1 : 0);
    }
    else return 0;
    int t = name[0] == '<' ? (name[1] ? cmp <= 0 : cmp < 0) : (name[1] ? cmp >= 0 : cmp > 0);
    *out = mv_nil(); out->k = t ? MV_TRUE : MV_FALSE;
    return 1;
  }
  case MVOP_EQ: {
    int eq = mv_eq(r, a0);
    *out = mv_nil(); out->k = (eq == (name[0] == '=')) ? MV_TRUE : MV_FALSE;
    return 1;
  }
  /* an Integer result past 64 bits is a Bignum in CRuby: not followed */
  case MVOP_ADD:
    if (r.k == MV_INT && a0.k == MV_INT) { *out = r; return !__builtin_add_overflow(r.i, a0.i, &out->i); }
    if (r.k == MV_STR && a0.k == MV_STR) {
      MvBuf b = {0}; mvb_puts(&b, r.s); mvb_puts(&b, a0.s);
      *out = mv_str(b.p, b.len, MV_STR); free(b.p);
      return 1;
    }
    if (r.k == MV_ARR && a0.k == MV_ARR) {
      Mv v = r; v.a = mv_calloc((size_t)r.n + (size_t)a0.n + 1, sizeof(Mv)); v.n = 0; v.frozen = 0;
      for (int i = 0; i < r.n; i++) v.a[v.n++] = r.a[i];
      for (int i = 0; i < a0.n; i++) v.a[v.n++] = a0.a[i];
      *out = v;
      return 1;
    }
    return 0;
  case MVOP_MUL:
    if (r.k != MV_INT || a0.k != MV_INT) return 0;
    *out = r;
    return !__builtin_mul_overflow(r.i, a0.i, &out->i);
  case MVOP_POW: {
    if (r.k != MV_INT || a0.k != MV_INT || a0.i < 0 || a0.i >= 64) return 0;
    long long v = 1; int of = 0;
    for (long long q = 0; q < a0.i && !of; q++) of = __builtin_mul_overflow(v, r.i, &v);
    *out = r; out->i = v;
    return !of;
  }
  case MVOP_SUB:
    if (r.k == MV_ARR && a0.k == MV_ARR) {
      Mv v = mv_arr(r.n);
      for (int i = 0; i < r.n; i++) if (!mv_arr_has(a0, r.a[i])) v.a[v.n++] = r.a[i];
      *out = v;
      return 1;
    }
    if (r.k != MV_INT || a0.k != MV_INT) return 0;
    *out = r;
    return !__builtin_sub_overflow(r.i, a0.i, &out->i);
  case MVOP_AREF: {
    if (r.k == MV_HASH) {   /* (the value of a key the Hash holds; nil for one it does not: no default) */
      if (!mv_hash_get(r, a0, out)) *out = mv_nil();
      return 1;
    }
    if (a0.k == MV_INT && (r.k == MV_STR || r.k == MV_SYM) && mv_ascii(r.s) && strlen(r.s) == r.slen) {   /* (the character there, a new String) */
      long long at = a0.i < 0 ? (long long)r.slen + a0.i : a0.i;
      *out = at >= 0 && at < (long long)r.slen ? mv_str(r.s + at, 1, MV_STR) : mv_nil();
      return 1;
    }
    if (r.k != MV_ARR || a0.k != MV_INT) return 0;
    long long ix = a0.i < 0 ? r.n + a0.i : a0.i;
    *out = (ix >= 0 && ix < r.n) ? r.a[ix] : mv_nil();
    return 1;
  }
  /* Hash#key? (has_key?, member?, include?) and Array#include? (member?);
     String#include? of a String */
  case MVOP_INCLUDE: {
    int hit = 0;
    if (r.k == MV_HASH) { Mv v; if (name[0] != 'i' && name[0] != 'm' && name[0] != 'k' && name[0] != 'h') return 0; hit = mv_hash_get(r, a0, &v); }
    else if (r.k == MV_ARR) { if (name[0] == 'k' || name[0] == 'h') return 0; for (int i = 0; i < r.n && !hit; i++) hit = mv_eq(r.a[i], a0); }
    else if (r.k == MV_STR && a0.k == MV_STR && name[0] == 'i') hit = mv_str_contains(r.s, r.slen, a0.s, a0.slen);
    else return 0;
    *out = mv_nil(); out->k = hit ? MV_TRUE : MV_FALSE;
    return 1;
  }
  case MVOP_FETCH:   /* Hash#fetch of a key it holds (a missing one raises KeyError: not followed) */
    return r.k == MV_HASH && mv_hash_get(r, a0, out);
  case MVOP_EMPTY:
    if (r.k != MV_ARR && r.k != MV_HASH && r.k != MV_STR) return 0;
    *out = mv_nil(); out->k = (r.k == MV_STR ? r.slen == 0 : r.n == 0) ? MV_TRUE : MV_FALSE;
    return 1;
  case MVOP_KEYS: case MVOP_VALUES: {
    if (r.k != MV_HASH) return 0;
    Mv v = mv_nil(); v.k = MV_ARR; v.n = r.n; v.a = mv_calloc((size_t)r.n + 1, sizeof(Mv));
    for (int i = 0; i < r.n; i++) v.a[i] = r.a[2 * i + (op == MVOP_VALUES)];
    *out = v;
    return 1;
  }
  case MVOP_TO_H:   /* Hash#to_h without a block answers the Hash itself */
    if (r.k != MV_HASH) return 0;
    *out = r;
    return 1;
  case MVOP_ANY:   /* Array#any? without a block: an element is truthy; Hash#any?: a pair */
    if (r.k != MV_ARR && r.k != MV_HASH) return 0;
    *out = mv_nil(); out->k = MV_FALSE;
    if (r.k == MV_HASH) out->k = r.n ? MV_TRUE : MV_FALSE;
    else for (int i = 0; i < r.n; i++) if (mv_truthy(r.a[i])) out->k = MV_TRUE;
    return 1;
  case MVOP_FREEZE:   /* Array#freeze, Hash#freeze: the receiver itself, frozen (a String's is ct_exec_call's) */
    if (r.k != MV_ARR && r.k != MV_HASH) return 0;
    *out = r; out->frozen = 1;
    return 1;
  case MVOP_FLATTEN: {
    int n = r.k == MV_ARR ? mv_flatten(r, NULL, 0) : 1 << 20;
    if (n >= 1 << 20) return 0;
    *out = mv_arr(n);
    mv_flatten(r, out, 0);
    return 1;
  }
  case MVOP_UNIQ: case MVOP_UNION: case MVOP_INTERSECT: {
    if (r.k != MV_ARR || (argc == 1 && a0.k != MV_ARR)) return 0;
    Mv v = mv_arr(r.n + (argc ? a0.n : 0));
    for (int i = 0; i < r.n; i++) if (!mv_arr_has(v, r.a[i]) && (op != MVOP_INTERSECT || mv_arr_has(a0, r.a[i]))) v.a[v.n++] = r.a[i];
    for (int i = 0; op == MVOP_UNION && i < a0.n; i++) if (!mv_arr_has(v, a0.a[i])) v.a[v.n++] = a0.a[i];
    *out = v;
    return 1;
  }
  case MVOP_SORT: {
    if (r.k != MV_ARR || r.n > 1024) return 0;
    Mv v = mv_arr(r.n);
    for (int i = 0; i < r.n; i++) {
      int c = 0, at = v.n;
      if (!mv_order(r.a[i], r.a[0], &c)) return 0;   /* (every element of one kind) */
      while (at > 0 && mv_order(v.a[at - 1], r.a[i], &c) && c > 0) { v.a[at] = v.a[at - 1]; at--; }
      v.a[at] = r.a[i]; v.n++;
    }
    *out = v;
    return 1;
  }
  case MVOP_TO_A: {   /* (an Array's answers the Array itself) */
    if (r.k == MV_ARR) { *out = r; return 1; }
    if (r.k != MV_HASH) return 0;
    Mv v = mv_arr(r.n);
    for (int i = 0; i < r.n; i++) {
      Mv p = mv_arr(2);
      p.a[0] = r.a[2 * i]; p.a[1] = r.a[2 * i + 1]; p.n = 2;
      v.a[v.n++] = p;
    }
    *out = v;
    return 1;
  }
  case MVOP_MERGE:
    if (r.k != MV_HASH || a0.k != MV_HASH) return 0;
    *out = mv_hash_with(r, a0, NULL, 0);
    return 1;
  case MVOP_EXCEPT: case MVOP_SLICE:   /* (Hash's; Array#slice and String#slice are [] by another name) */
    if (r.k != MV_HASH) return 0;
    *out = mv_hash_with(r, mv_hash(0), &a0, op == MVOP_SLICE);
    return 1;
  case MVOP_TAKE: case MVOP_DROP: {
    if (r.k != MV_ARR || a0.k != MV_INT || a0.i < 0) return 0;
    int cut = a0.i > r.n ? r.n : (int)a0.i;
    Mv v = mv_arr(r.n);
    for (int i = op == MVOP_DROP ? cut : 0; i < (op == MVOP_DROP ? r.n : cut); i++) v.a[v.n++] = r.a[i];
    *out = v;
    return 1;
  }
  case MVOP_ZIP: {
    if (r.k != MV_ARR || a0.k != MV_ARR) return 0;
    Mv v = mv_arr(r.n);
    for (int i = 0; i < r.n; i++) {
      Mv p = mv_arr(2);
      p.a[0] = r.a[i]; p.a[1] = i < a0.n ? a0.a[i] : mv_nil(); p.n = 2;
      v.a[v.n++] = p;
    }
    *out = v;
    return 1;
  }
  /* (a String's or a Symbol's own text, by bytes: ASCII alone) */
  case MVOP_STARTS: case MVOP_ENDS: case MVOP_CUT_PREFIX: case MVOP_CUT_SUFFIX: {
    if (name[0] == 'c' && (!a0.slen || !strcmp(a0.s, "\n"))) return 0;   /* (chomp of a line's end) */
    int cut = op == MVOP_CUT_PREFIX || op == MVOP_CUT_SUFFIX, front = op == MVOP_STARTS || op == MVOP_CUT_PREFIX;
    if ((r.k != MV_STR && (cut || r.k != MV_SYM)) || a0.k != MV_STR || !mv_ascii(r.s) || !mv_ascii(a0.s)) return 0;
    int hit = a0.slen <= r.slen && memcmp(front ? r.s : r.s + (r.slen - a0.slen), a0.s, a0.slen) == 0;
    if (cut) *out = mv_str(r.s + (hit && front ? a0.slen : 0), r.slen - (hit ? a0.slen : 0), MV_STR);
    else { *out = mv_nil(); out->k = hit ? MV_TRUE : MV_FALSE; }
    return 1;
  }
  /* (the characters of a set that names no range, no complement and no escape) */
  case MVOP_DELETE: {
    if (r.k != MV_STR || a0.k != MV_STR || !mv_ascii(r.s) || !mv_ascii(a0.s) || strlen(r.s) != r.slen || strlen(a0.s) != a0.slen ||
        strpbrk(a0.s, "^-\\")) return 0;
    MvBuf b = {0};
    for (const char *p = r.s; *p; p++) if (!strchr(a0.s, *p)) mvb_putn(&b, p, 1);
    *out = mv_str(b.p ? b.p : "", b.len, MV_STR); free(b.p);
    return 1;
  }
  case MVOP_CHOMP: case MVOP_STRIP: {
    if (r.k != MV_STR || !mv_ascii(r.s) || strlen(r.s) != r.slen) return 0;
    size_t from = 0, n = r.slen;
    if (op == MVOP_CHOMP) {   /* (one "\n", "\r\n" or "\r") */
      int nl = n && r.s[n - 1] == '\n';
      n -= nl;
      if (n && r.s[n - 1] == '\r') n--;
    }
    else {
      while (from < n && isspace((unsigned char)r.s[from])) from++;
      while (n > from && isspace((unsigned char)r.s[n - 1])) n--;
    }
    *out = mv_str(r.s + from, n - from, MV_STR);
    return 1;
  }
  case MVOP_SPLIT: {   /* (at a separator that is no single space, which splits as awk does: the empty fields at the end go) */
    if (r.k != MV_STR || a0.k != MV_STR || !mv_ascii(r.s) || !mv_ascii(a0.s) || !a0.slen || strlen(r.s) != r.slen || strlen(a0.s) != a0.slen ||
        !strcmp(a0.s, " ")) return 0;
    Mv v = mv_arr((int)r.slen + 1);
    const char *p = r.s;
    for (const char *q; (q = strstr(p, a0.s)); p = q + a0.slen) v.a[v.n++] = mv_str(p, (size_t)(q - p), MV_STR);
    v.a[v.n++] = mv_str(p, strlen(p), MV_STR);
    while (v.n && !v.a[v.n - 1].slen) v.n--;
    *out = v;
    return 1;
  }
  case MVOP_DUP:
    if (r.k == MV_STR) { *out = mv_str(r.s, r.slen, MV_STR); return 1; }
    if (r.k == MV_ARR || r.k == MV_HASH) {
      Mv v = r.k == MV_ARR ? mv_arr(r.n) : mv_hash(r.n);
      v.n = r.n;
      memcpy(v.a, r.a, sizeof(Mv) * (size_t)(r.k == MV_ARR ? r.n : 2 * r.n));
      *out = v;
      return 1;
    }
    return 0;
  case MVOP_INDEX: {
    if (r.k != MV_ARR) return 0;
    *out = mv_nil();
    for (int i = 0; i < r.n && out->k == MV_NIL; i++) if (mv_eq(r.a[i], a0)) { out->k = MV_INT; out->i = i; }
    return 1;
  }
  case MVOP_COUNT:
    if (r.k != MV_ARR && r.k != MV_HASH) return 0;
    *out = mv_nil(); out->k = MV_INT; out->i = r.n;
    return 1;
  default: return 0;
  }
}
