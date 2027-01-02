/* Leaving out the generated functions nothing calls.

   Which methods, wrappers and dispatchers are written is decided before the
   code that calls them is: a method is reached by its name, a Method's
   wrapper by its capture, and the call is then bound to another version, a
   copy for the types it is given, or nothing. What is left is a static
   function no code names, which cc drops too, but reads first, and which
   compiles in full where the unit is split (csplit.c makes it external).

   c_drop_unused reads the finished text as csplit does, item by item at file
   scope, and erases each static function defined past `from`, with its
   prototypes, that no kept item names, directly or through another function.
   A name in any other item counts: a table's initializer, a macro's body.
   Only the functions past `from` are looked at, for the ones before it are
   the fixed ones the runtime's header may name in its macros. Anything the
   reader does not recognise leaves the text as it is. */
#include <string.h>
#include "cdrop.h"
#include "sp_xalloc.h"

typedef struct { size_t st, en, name; int nlen, body, fn; } CdItem;
typedef struct { size_t name; int nlen, item, twice, live, *ref, nref, cap, seen; } CdFn;
typedef struct {
  const char *s;
  size_t n;
  CdItem *it; int nit, itcap;
  CdFn *fn; int nfn, fncap;
  int *tab; unsigned mask;
} Cd;

static int cd_idc(char ch) {
  return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_';
}
/* past the literal, the comment or the name at i; i where none starts there */
static size_t cd_token(const char *s, size_t n, size_t i) {
  char ch = s[i];
  if (ch == '"' || ch == '\'') {
    for (i++; i < n && s[i] != ch; i++) if (s[i] == '\\') i++;
    return i < n ? i + 1 : n;
  }
  if (ch == '/' && i + 1 < n && s[i + 1] == '*') {
    const char *e = strstr(s + i + 2, "*/");
    return e ? (size_t)(e - s) + 2 : n;
  }
  if (ch == '/' && i + 1 < n && s[i + 1] == '/') {
    while (i < n && s[i] != '\n') i++;
    return i;
  }
  if (cd_idc(ch)) while (i < n && cd_idc(s[i])) i++;
  return i;
}
static size_t cd_directive_end(const char *s, size_t n, size_t i) {
  while (i < n && s[i] != '\n') i += s[i] == '\\' && i + 1 < n ? 2 : 1;
  return i < n ? i + 1 : n;
}
static int cd_word(const char *s, size_t st, size_t en, const char *w) {
  return en - st == strlen(w) && !memcmp(s + st, w, en - st);
}
/* The items of the text; 0 where it does not read as a run of them */
static int cd_items(Cd *d) {
  const char *s = d->s;
  size_t n = d->n, i = 0;
  while (i < n) {
    if (s[i] == ' ' || s[i] == '\t' || s[i] == '\n') { i++; continue; }
    CdItem t = { i, 0, 0, 0, 0, -1 };
    if (s[i] == '#') t.en = cd_directive_end(s, n, i);
    else if (s[i] == '/') {
      t.en = cd_token(s, n, i);
      if (t.en == i) return 0;
    }
    else {
      int depth = 0, is_static = 0, eq = 0, parens = 0;
      size_t ws = 0, we = 0;   /* the last name read at file scope */
      while (i < n && !t.en) {
        char ch = s[i];
        size_t e = cd_token(s, n, i);
        if (e != i) {
          if (!depth && cd_idc(ch)) {
            ws = i; we = e;
            if (cd_word(s, i, e, "static")) is_static = 1;
          }
          i = e;
          continue;
        }
        if (ch == '#' && (i == 0 || s[i - 1] == '\n')) { i = cd_directive_end(s, n, i); continue; }
        if (ch == '=' && !depth) eq = 1;
        if (ch == '(' && !depth && !parens++ && we > ws && is_static && !eq && !cd_word(s, ws, we, "__attribute__")) {
          t.name = ws; t.nlen = (int)(we - ws);
        }
        if (ch == '{' && !depth && parens && !eq) t.body = 1;
        if (ch == '(' || ch == '[' || ch == '{') depth++;
        if (ch == ')' || ch == ']' || ch == '}') {
          if (--depth < 0) return 0;
          if (ch == '}' && !depth && t.body) t.en = i + 1;
        }
        if (ch == ';' && !depth) t.en = i + 1;
        i++;
      }
      if (!t.en) return 0;
      if (eq) t.nlen = 0;
    }
    i = t.en;
    if (d->nit == d->itcap) {
      d->itcap = d->itcap ? 2 * d->itcap : 1024;
      d->it = sp_xrealloc(d->it, sizeof *d->it * (size_t)d->itcap);
    }
    d->it[d->nit++] = t;
  }
  return 1;
}
static unsigned cd_hash(const char *p, size_t n) {
  unsigned h = 2166136261u;
  for (size_t i = 0; i < n; i++) h = (h ^ (unsigned char)p[i]) * 16777619u;
  return h;
}
/* the slot of the name in the table: -1 in it where no function is named so */
static int *cd_slot(Cd *d, size_t name, size_t nlen) {
  unsigned h = cd_hash(d->s + name, nlen) & d->mask;
  while (d->tab[h] >= 0) {
    const CdFn *f = &d->fn[d->tab[h]];
    if ((size_t)f->nlen == nlen && !memcmp(d->s + f->name, d->s + name, nlen)) break;
    h = (h + 1) & d->mask;
  }
  return &d->tab[h];
}
static void cd_collect(Cd *d, size_t from) {
  for (int k = 0; k < d->nit; k++) {
    CdItem *t = &d->it[k];
    if (!t->body || !t->nlen || t->st < from) continue;
    if (d->nfn == d->fncap) {
      d->fncap = d->fncap ? 2 * d->fncap : 256;
      d->fn = sp_xrealloc(d->fn, sizeof *d->fn * (size_t)d->fncap);
    }
    d->fn[d->nfn++] = (CdFn){ .name = t->name, .nlen = t->nlen, .item = k, .seen = -1 };
  }
  unsigned cap = 64;
  while (cap < 4u * (unsigned)d->nfn) cap *= 2;
  d->mask = cap - 1;
  d->tab = sp_xmalloc(sizeof(int) * cap);
  for (unsigned i = 0; i < cap; i++) d->tab[i] = -1;
  for (int f = 0; f < d->nfn; f++) {
    int *at = cd_slot(d, d->fn[f].name, (size_t)d->fn[f].nlen);
    if (*at < 0) *at = f;
    else d->fn[*at].twice = 1;   /* (one of each arm of an #if, or a name a macro takes over: both stay) */
  }
  for (int k = 0; k < d->nit; k++)
    if (d->it[k].nlen) d->it[k].fn = *cd_slot(d, d->it[k].name, (size_t)d->it[k].nlen);
}
/* What each item names: a function's into its list, any other's makes it live */
static void cd_refs(Cd *d) {
  for (int k = 0; k < d->nit; k++) {
    const CdItem *t = &d->it[k];
    int by = t->body && t->fn >= 0 && d->fn[t->fn].item == k ? t->fn : -1;
    for (size_t i = t->st; i < t->en;) {
      size_t e = cd_token(d->s, d->n, i);
      if (e == i) { i++; continue; }
      if (cd_idc(d->s[i]) && !(t->fn >= 0 && i == t->name)) {
        int f = *cd_slot(d, i, e - i);
        if (f >= 0 && by < 0) d->fn[f].live = 1;
        else if (f >= 0 && f != by && d->fn[f].seen != k) {
          CdFn *o = &d->fn[by];
          if (o->nref == o->cap) {
            o->cap = o->cap ? 2 * o->cap : 8;
            o->ref = sp_xrealloc(o->ref, sizeof(int) * (size_t)o->cap);
          }
          o->ref[o->nref++] = f;
          d->fn[f].seen = k;
        }
      }
      i = e;
    }
  }
}
static void cd_mark(Cd *d) {
  int *q = sp_xmalloc(sizeof(int) * (size_t)(d->nfn + 1)), n = 0;
  for (int f = 0; f < d->nfn; f++) if (d->fn[f].live || d->fn[f].twice) { d->fn[f].live = 1; q[n++] = f; }
  while (n > 0) {
    const CdFn *f = &d->fn[q[--n]];
    for (int r = 0; r < f->nref; r++)
      if (!d->fn[f->ref[r]].live) { d->fn[f->ref[r]].live = 1; q[n++] = f->ref[r]; }
  }
  free(q);
}
void c_drop_unused(Buf *b, size_t from) {
  Cd d = { .s = b->p, .n = b->len };
  if (b->p && cd_items(&d)) {
    cd_collect(&d, from);
    cd_refs(&d);
    cd_mark(&d);
    BufRange *r = sp_xmalloc(sizeof *r * (size_t)(d.nit + 1));
    int n = 0;
    for (int k = 0; k < d.nit; k++) {
      const CdItem *t = &d.it[k];
      if (t->fn < 0 || d.fn[t->fn].live) continue;
      size_t en = t->en;
      if (en < d.n && d.s[en] == '\n') en++;
      r[n++] = (BufRange){ t->st, en - t->st };
    }
    if (n) buf_erase_ranges(b, r, n);
    free(r);
  }
  for (int f = 0; f < d.nfn; f++) free(d.fn[f].ref);
  free(d.it); free(d.fn); free(d.tab);
}
