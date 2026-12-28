/*
** re_spinel.c - the regexp engine's entry points for spinel
**
** The engine in this directory is mruby-regexp's, taken from mruby as mruby
** carries it (see shim/mruby.h). This file is the part that is spinel's own:
** the mruby API the engine calls, answered with the C library, and the
** re_compile / spinel_re_exec / re_free surface the runtime (lib/sp_re.c, the
** strscan package) and the compiler's literal check (src/re_lit_check.c)
** have always called. A compiled pattern is the engine's mrb_regexp_pattern
** inside a record that also keeps the pattern text, for Regexp#source and
** #inspect. What re_compile hands out is a Regexp's own object, which points
** at the record (see sp_re_obj): the callers pass it back as they got it and
** read nothing through it.
*/
#include <stdarg.h>
#include <stdio.h>
#include <stdbool.h>
#include "re_spinel.h"
#include <mruby/string.h>
#include <mruby/error.h>

#ifdef SP_THREADS
# define RE_TLS _Thread_local
#else
# define RE_TLS
#endif

static mrb_state re_mrb;   /* nothing reads it; the engine passes it along */

/* ---- memory ---- */

static __attribute__((noreturn)) void re_nomem(void) {
  fputs("[FATAL] regexp: failed to allocate memory\n", stderr);
  abort();
}
void *mrb_malloc(mrb_state *mrb, size_t len) {
  (void)mrb;
  void *p = malloc(len ? len : 1);
  if (!p) re_nomem();
  return p;
}
void *mrb_malloc_simple(mrb_state *mrb, size_t len) {
  (void)mrb;
  return malloc(len ? len : 1);
}
void *mrb_calloc(mrb_state *mrb, size_t nelem, size_t len) {
  (void)mrb;
  void *p = calloc(nelem ? nelem : 1, len ? len : 1);
  if (!p) re_nomem();
  return p;
}
void *mrb_realloc(mrb_state *mrb, void *p, size_t len) {
  (void)mrb;
  void *q = realloc(p, len ? len : 1);
  if (!q) re_nomem();
  return q;
}
void *mrb_realloc_simple(mrb_state *mrb, void *p, size_t len) {
  (void)mrb;
  return realloc(p, len ? len : 1);
}
void mrb_free(mrb_state *mrb, void *p) { (void)mrb; free(p); }

/* ---- the strings a compile makes ----
   mruby's GC collects these; here every one made while a compile runs is on
   one list, and the compile releases the list when it returns or raises. */

static RE_TLS struct sp_re_str *re_strs;

static mrb_value re_str_alloc(mrb_int capa) {
  struct sp_re_str *s = (struct sp_re_str *)mrb_malloc(NULL, sizeof *s);
  s->capa = capa < 16 ? 16 : capa;
  s->ptr = (char *)mrb_malloc(NULL, (size_t)s->capa + 1);
  s->len = 0;
  s->ptr[0] = 0;
  s->next = re_strs;
  re_strs = s;
  return s;
}
static void re_strs_release(void) {
  while (re_strs) {
    struct sp_re_str *n = re_strs->next;
    free(re_strs->ptr);
    free(re_strs);
    re_strs = n;
  }
}
static void re_str_reserve(mrb_value s, mrb_int need) {
  if (need <= s->capa) return;
  mrb_int capa = s->capa;
  while (capa < need) capa *= 2;
  s->ptr = (char *)mrb_realloc(NULL, s->ptr, (size_t)capa + 1);
  s->capa = capa;
}
mrb_value mrb_str_cat(mrb_state *mrb, mrb_value str, const char *p, size_t len) {
  (void)mrb;
  re_str_reserve(str, str->len + (mrb_int)len);
  memcpy(str->ptr + str->len, p, len);
  str->len += (mrb_int)len;
  str->ptr[str->len] = 0;
  return str;
}
mrb_value mrb_str_new(mrb_state *mrb, const char *p, size_t len) {
  mrb_value s = re_str_alloc((mrb_int)len);
  if (p) mrb_str_cat(mrb, s, p, len);
  else { s->len = (mrb_int)len; memset(s->ptr, 0, len + 1); }
  return s;
}
mrb_value mrb_str_new_cstr(mrb_state *mrb, const char *p) {
  return mrb_str_new(mrb, p, strlen(p));
}
mrb_value mrb_str_resize(mrb_state *mrb, mrb_value str, mrb_int len) {
  (void)mrb;
  re_str_reserve(str, len);
  if (len > str->len) memset(str->ptr + str->len, 0, (size_t)(len - str->len));
  str->len = len;
  str->ptr[len] = 0;
  return str;
}
void *mrb_temp_alloc(mrb_state *mrb, size_t size) {
  return RSTRING_PTR(mrb_str_new(mrb, NULL, size));
}

/* mruby's format, for the directives the engine uses: %l (a pointer and a
   size_t length), %v (a String), %c (a char, passed as an int), %d (an int),
   and a backslash that takes the next character literally */
mrb_value mrb_format(mrb_state *mrb, const char *fmt, ...) {
  mrb_value s = re_str_alloc(64);
  va_list ap;
  va_start(ap, fmt);
  for (const char *p = fmt; *p; p++) {
    /* a backslash takes the next character as it is, as mruby's does */
    if (*p == '\\' && p[1]) { p++; mrb_str_cat(mrb, s, p, 1); continue; }
    if (*p != '%' || !p[1]) { mrb_str_cat(mrb, s, p, 1); continue; }
    p++;
    switch (*p) {
      case 'l': {
        const char *q = va_arg(ap, const char *);
        size_t n = va_arg(ap, size_t);
        mrb_str_cat(mrb, s, q, n);
        break;
      }
      case 'v': {
        mrb_value v = va_arg(ap, mrb_value);
        if (v) mrb_str_cat(mrb, s, v->ptr, (size_t)v->len);
        break;
      }
      case 'c': { char ch = (char)va_arg(ap, int); mrb_str_cat(mrb, s, &ch, 1); break; }
      case 'd': {
        char buf[24];
        int n = snprintf(buf, sizeof buf, "%d", va_arg(ap, int));
        mrb_str_cat(mrb, s, buf, (size_t)n);
        break;
      }
      default: mrb_str_cat(mrb, s, p, 1); break;
    }
  }
  va_end(ap);
  return s;
}

/* ---- the one exception the engine raises ---- */

/* Issue #781: the program installs a handler at startup that raises its
   RegexpError (sp_raise_cls is per translation unit, so the library reaches
   it through this pointer); it does not return. Without one the message is
   printed and the process exits, as it was. */
static void (*sp_re_error_handler)(const char *msg) = NULL;
void sp_re_set_error_handler(void (*fn)(const char *msg)) {
  sp_re_error_handler = fn;
}

static RE_TLS char re_errbuf[1024];

/* The record re_compile is filling. A compile that raises longjmps past
   re_compile, so the raise frees the record and what the engine hung off
   it (see mrb_re_compile in re_internal.h). */
struct sp_re_record;
static RE_TLS struct sp_re_record *re_compiling;
static void re_record_free(struct sp_re_record *r);

static __attribute__((noreturn)) void re_raise_msg(const char *msg, size_t len) {
  if (len >= sizeof re_errbuf) len = sizeof re_errbuf - 1;
  memcpy(re_errbuf, msg, len);
  re_errbuf[len] = 0;
  re_strs_release();   /* the message is copied out: nothing reads the list now */
  if (re_compiling) {
    struct sp_re_record *r = re_compiling;
    re_compiling = NULL;
    re_record_free(r);
  }
  if (sp_re_error_handler) sp_re_error_handler(re_errbuf);
  fprintf(stderr, "RegexpError: %s\n", re_errbuf);
  exit(1);
}

struct RClass *mrb_exc_get_id(mrb_state *mrb, mrb_sym name) {
  (void)mrb; (void)name;
  return NULL;
}
mrb_value mrb_exc_new_str(mrb_state *mrb, struct RClass *c, mrb_value str) {
  (void)mrb; (void)c;
  return str;
}
void mrb_exc_raise(mrb_state *mrb, mrb_value exc) {
  (void)mrb;
  re_raise_msg(exc ? exc->ptr : "invalid pattern", exc ? (size_t)exc->len : 15);
}

/* A compile error quotes the pattern as Regexp#inspect would, `/src/flags`.
   Ruby's `m` is RE_FLAG_DOTALL to spinel, which is the bit spinel passes. */
void mrb_re_flags_cat(mrb_state *mrb, mrb_value str, uint32_t flags) {
  if (flags & RE_FLAG_DOTALL)     mrb_str_cat(mrb, str, "m", 1);
  if (flags & RE_FLAG_IGNORECASE) mrb_str_cat(mrb, str, "i", 1);
  if (flags & RE_FLAG_EXTENDED)   mrb_str_cat(mrb, str, "x", 1);
}

/* ---- UTF-8 ---- */

#include "re_spinel_utf8.inc"

int re_utf8_charlen(const char *s, const char *end) {
  return (int)mrb_re_charlen(s, end, FALSE);
}

/* ---- spinel's surface ---- */

/* The engine's pattern and the text it was compiled from. */
typedef struct sp_re_record {
  mrb_regexp_pattern pat;
  char *source;
  uint32_t source_len;
  uint32_t key_flags;   /* the flags re_compile was called with, for re_tab */
  uint64_t hash;        /* of the source and key_flags, for re_tab */
  /* the group names as C strings: the engine keeps each as a pointer and a
     length into one arena, with nothing between them, and spinel's side
     reads a name up to its NUL */
  char **names;
  uint32_t nobj;        /* the Regexps that point here; written under the re_tab lock */
} sp_re_record;

/* A Regexp: what re_compile returns, as a mrb_regexp_pattern pointer the
   runtime passes around and compares for identity. Two compiles of one
   source and flags are two of these with one record, so `equal?` and
   `object_id` are each object's own while the compiled program is made
   once. The record stays while a Regexp points at it. */
typedef struct { sp_re_record *rec; int nregs; uint32_t unfrozen; } sp_re_obj;   /* sp_re_head in sp_re.h */
_Static_assert(offsetof(sp_re_obj, nregs) == sizeof(void *), "sp_re_head");
static inline sp_re_record *re_rec(const void *vpat) {
  return vpat ? ((const sp_re_obj *)vpat)->rec : NULL;
}
static inline const mrb_regexp_pattern *re_prog(const mrb_regexp_pattern *pat) {
  return &((const sp_re_obj *)pat)->rec->pat;
}

/* ---- the patterns compiled so far ----
   A Regexp the program compiles has no owner to free it (the runtime holds
   it as a plain pointer the collector does not follow), so a compile of a
   source and flags seen before makes a Regexp of the record made then:
   `/#{w}/` in a loop makes one record per distinct w, and one sp_re_obj
   per compile. re_free takes a record out of the table once its last Regexp
   is freed, for the compiler's literal check, which frees the Regexp it
   makes. Open addressing with linear
   probing; the lock is held for a lookup or an insert, never across a
   compile, which may raise. */
static sp_re_record **re_tab;
static size_t re_tab_cap, re_tab_n;
#ifdef SP_THREADS
static int re_tab_busy;
static void re_tab_lock(void) {
  while (__atomic_exchange_n(&re_tab_busy, 1, __ATOMIC_ACQUIRE)) {}
}
static void re_tab_unlock(void) { __atomic_store_n(&re_tab_busy, 0, __ATOMIC_RELEASE); }
#else
static void re_tab_lock(void) {}
static void re_tab_unlock(void) {}
#endif

static uint64_t re_key_hash(const char *s, mrb_int len, uint32_t flags) {
  uint64_t h = 1469598103934665603ULL;
  for (mrb_int i = 0; i < len; i++) { h ^= (unsigned char)s[i]; h *= 1099511628211ULL; }
  h ^= flags; h *= 1099511628211ULL;
  return h;
}
static sp_re_record *re_tab_get(const char *s, mrb_int len, uint32_t flags, uint64_t h) {
  if (!re_tab) return NULL;
  size_t mask = re_tab_cap - 1;
  for (size_t i = (size_t)h & mask; re_tab[i]; i = (i + 1) & mask) {
    sp_re_record *r = re_tab[i];
    if (r->hash == h && r->key_flags == flags && r->source_len == (uint32_t)len &&
        memcmp(r->source, s, (size_t)len) == 0)
      return r;
  }
  return NULL;
}
static void re_tab_slot(sp_re_record **tab, size_t cap, sp_re_record *r) {
  size_t i = (size_t)r->hash & (cap - 1);
  while (tab[i]) i = (i + 1) & (cap - 1);
  tab[i] = r;
}
static void re_tab_put(sp_re_record *r) {
  if ((re_tab_n + 1) * 2 > re_tab_cap) {
    size_t cap = re_tab_cap ? re_tab_cap * 2 : 64;
    sp_re_record **tab = (sp_re_record **)mrb_calloc(NULL, cap, sizeof *tab);
    for (size_t i = 0; i < re_tab_cap; i++) if (re_tab[i]) re_tab_slot(tab, cap, re_tab[i]);
    free(re_tab);
    re_tab = tab;
    re_tab_cap = cap;
  }
  re_tab_slot(re_tab, re_tab_cap, r);
  re_tab_n++;
}
/* takes r out, moving each later record of its run back into the gap a
   lookup would otherwise stop at */
static void re_tab_del(sp_re_record *r) {
  if (!re_tab) return;
  size_t mask = re_tab_cap - 1, i = (size_t)r->hash & mask;
  while (re_tab[i] && re_tab[i] != r) i = (i + 1) & mask;
  if (!re_tab[i]) return;
  for (size_t j = (i + 1) & mask; re_tab[j]; j = (j + 1) & mask) {
    size_t k = (size_t)re_tab[j]->hash & mask;
    if (((j - k) & mask) >= ((j - i) & mask)) { re_tab[i] = re_tab[j]; i = j; }
  }
  re_tab[i] = NULL;
  re_tab_n--;
}

static void re_record_free(sp_re_record *r) {
  free(r->source);
  if (r->names) {
    for (uint16_t i = 0; i < r->pat.num_named; i++) free(r->names[i]);
    free(r->names);
  }
  /* mrb_re_free() releases the pattern block too, which is the record */
  mrb_re_free(&re_mrb, &r->pat);
}

/* A new Regexp of the record r, which the caller has counted (r->nobj)
   under the lock */
static mrb_regexp_pattern *re_obj_new(sp_re_record *r) {
  sp_re_obj *o = (sp_re_obj *)mrb_malloc(NULL, sizeof *o);
  o->rec = r;
  o->nregs = r->pat.num_captures > RE_FIXED_CAPTURES ? r->pat.num_captures * 2 : RE_FIXED_CAPTURES * 2;
  o->unfrozen = 0;
  return (mrb_regexp_pattern *)o;
}

mrb_regexp_pattern *re_compile(const char *pattern, mrb_int len, uint32_t flags) {
  for (mrb_int i = 0; i < len; i++) {
    if ((unsigned char)pattern[i] >= 0x80) {
      flags |= RE_FLAG_FIXEDENCODING;
      break;
    }
  }
  uint64_t h = re_key_hash(pattern, len, flags);
  re_tab_lock();
  sp_re_record *hit = re_tab_get(pattern, len, flags, h);
  if (hit) hit->nobj++;
  re_tab_unlock();
  if (hit) return re_obj_new(hit);
  sp_re_record *r = (sp_re_record *)mrb_calloc(NULL, 1, sizeof *r);
  r->source = (char *)mrb_malloc(NULL, (size_t)len + 1);
  memcpy(r->source, pattern, (size_t)len);
  r->source[len] = 0;
  r->source_len = (uint32_t)len;
  r->key_flags = flags;
  r->hash = h;
  re_compiling = r;
  mrb_re_compile(&re_mrb, &r->pat, pattern, len, flags, FALSE);
  re_compiling = NULL;
  re_strs_release();
  if (r->pat.num_named) {
    r->names = (char **)mrb_calloc(NULL, r->pat.num_named, sizeof(char *));
    for (uint16_t i = 0; i < r->pat.num_named; i++) {
      const re_named_capture *nc = &r->pat.named_captures[i];
      r->names[i] = (char *)mrb_malloc(NULL, (size_t)nc->name_len + 1);
      memcpy(r->names[i], nc->name, nc->name_len);
      r->names[i][nc->name_len] = 0;
    }
  }
  /* another thread may have compiled the same pattern meanwhile */
  re_tab_lock();
  hit = re_tab_get(pattern, len, flags, h);
  if (hit) hit->nobj++;
  else { re_tab_put(r); r->nobj = 1; }
  re_tab_unlock();
  if (hit) { re_record_free(r); r = hit; }
  return re_obj_new(r);
}

void re_free(mrb_regexp_pattern *pat) {
  if (!pat) return;
  sp_re_record *r = re_rec(pat);
  free(pat);
  re_tab_lock();
  int last = --r->nobj == 0;
  if (last) re_tab_del(r);
  re_tab_unlock();
  if (last) re_record_free(r);
}

/* A search that stops at one of the engine's limits has no answer to give:
   what it found by then is neither a shorter nor a later match. mruby raises
   RegexpError there, and so does this; the engine used to answer no match. */
__attribute__((noreturn)) void spinel_re_raise_err(int err) {
  if (err == RE_NOMEM) re_nomem();
  const char *m = err == RE_OVER_STEP_LIMIT ? "step limit over (MRB_REGEXP_STEP_LIMIT)"
                                            : "stack limit over (MRB_REGEXP_STACK_LIMIT)";
  re_raise_msg(m, strlen(m));
}

int spinel_re_exec(const mrb_regexp_pattern *pat, const char *str, mrb_int len, mrb_int start,
            int *captures, int captures_size, int binary) {
  int n = mrb_re_exec(&re_mrb, re_prog(pat), str, len, start, captures, captures_size, (mrb_bool)(binary != 0));
  if (n >= 0) return n;
  spinel_re_raise_err(n);
}

/* Fast-reject (and literal fast-accept) when an exec_range probe is pinned to a
   single start position (start == start_limit): mirrors the engine's own
   prefix / first_bytes pre-checks without scanning the rest of the subject. */
static inline int re_single_pos_fast(const mrb_regexp_pattern *p, const char *str,
                                     mrb_int len, mrb_int start,
                                     int *captures, int captures_size, int binary,
                                     int *handled) {
  *handled = 0;
  if (start < 0 || start > len) return 0;
  if (p->prefix_len > 0 && p->is_literal != 2) {
    if (len - start < (mrb_int)p->prefix_len ||
        memcmp(str + start, RE_PAT_PREFIX(p), p->prefix_len) != 0) {
      *handled = 1;
      return 0;
    }
    if (p->is_literal == 1 && (start == 0 || binary)) {
      if (captures && captures_size >= 2) {
        captures[0] = (int)start;
        captures[1] = (int)(start + p->prefix_len);
      }
      *handled = 1;
      return 2;
    }
  } else if (p->has_first_bytes) {
    if (start >= len) { *handled = 1; return 0; }
    uint8_t b = (uint8_t)str[start];
    int ok;
    if (p->first_byte_count > 0) {
      ok = 0;
      for (uint8_t i = 0; i < p->first_byte_count; i++) {
        if (b == p->first_byte[i]) { ok = 1; break; }
      }
    } else {
      ok = (p->first_bytes[b >> 3] & (1u << (b & 7))) != 0;
    }
    if (!ok) {
      *handled = 1;
      return 0;
    }
  }
  return 0;
}

int spinel_re_exec_range(const mrb_regexp_pattern *pat, const char *str, mrb_int len,
                         mrb_int start, mrb_int start_limit, mrb_int gpos,
                         int *captures, int captures_size, int binary) {
  const mrb_regexp_pattern *p = re_prog(pat);
  if (start == start_limit) {
    int handled;
    int r = re_single_pos_fast(p, str, len, start, captures, captures_size, binary, &handled);
    if (handled) return r;
  }
  int n = mrb_re_exec_range(&re_mrb, p, str, len, start, start_limit, gpos,
                            captures, captures_size, (mrb_bool)(binary != 0));
  if (n >= 0) return n;
  spinel_re_raise_err(n);
}

/* Non-raising range probe with explicit start_limit and \G position `gpos`.
   Returns >0 on match (setting *attempt), 0 on miss, or a negative engine
   limit code (RE_OVER_STEP_LIMIT / RE_OVER_STACK_LIMIT); OOM aborts immediately. */
int re_exec_attempt_range_raw(const mrb_regexp_pattern *pat, const char *str, mrb_int len,
                              mrb_int start, mrb_int start_limit, mrb_int gpos,
                              int *captures, int captures_size, int binary, int *attempt) {
  const mrb_regexp_pattern *p = re_prog(pat);
  if (start == start_limit) {
    int handled;
    int r = re_single_pos_fast(p, str, len, start, captures, captures_size, binary, &handled);
    if (handled) {
      *attempt = r > 0 ? (int)start : -1;
      return r;
    }
  }
  uint16_t keep_slot = p->keep_slot;
  if (!keep_slot) {
    int n = mrb_re_exec_range(&re_mrb, p, str, len, start, start_limit, gpos,
                              captures, captures_size, (mrb_bool)(binary != 0));
    if (n == RE_NOMEM) re_nomem();
    *attempt = n > 0 && captures_size > 0 ? captures[0] : -1;
    return n;
  }
  int full_fix[RE_FIXED_CAPTURES * 2 + 2];
  int *full = keep_slot <= RE_FIXED_CAPTURES * 2 ? full_fix
            : (int *)__builtin_alloca(sizeof(int) * (size_t)(keep_slot + 2));
  int n = mrb_re_exec_range(&re_mrb, p, str, len, start, start_limit, gpos,
                            full, keep_slot + 2, (mrb_bool)(binary != 0));
  if (n == RE_NOMEM) re_nomem();
  *attempt = n > 0 ? full[keep_slot] : -1;
  if (n > 0) memcpy(captures, full, sizeof(int) * (size_t)(n < captures_size ? n : captures_size));
  return n;
}

/* spinel_re_exec, answering besides where the attempt that matched began: group
   0's start, unless a \K moved that later. `=~` answers the attempt, and a
   search tied to a position (rindex, a scanner's scan) tests it. The engine
   leaves it in the \K's own pair (keep_apply()), which a caller's array may
   be too short to hold, so the search is made into one that is not. */
int re_exec_attempt(const mrb_regexp_pattern *pat, const char *str, mrb_int len, mrb_int start,
                    int *captures, int captures_size, int binary, int *attempt) {
  uint16_t keep_slot = re_prog(pat)->keep_slot;
  if (!keep_slot) {
    int n = spinel_re_exec(pat, str, len, start, captures, captures_size, binary);
    *attempt = n > 0 && captures_size > 0 ? captures[0] : -1;
    return n;
  }
  int full_fix[RE_FIXED_CAPTURES * 2 + 2];
  int *full = keep_slot <= RE_FIXED_CAPTURES * 2 ? full_fix
            : (int *)__builtin_alloca(sizeof(int) * (size_t)(keep_slot + 2));
  int n = spinel_re_exec(pat, str, len, start, full, keep_slot + 2, binary);
  *attempt = n > 0 ? full[keep_slot] : -1;
  if (n > 0) memcpy(captures, full, sizeof(int) * (size_t)(n < captures_size ? n : captures_size));
  return n;
}

/* ---- named captures ---- */

int re_num_named(const mrb_regexp_pattern *pat) {
  return pat ? (int)re_prog(pat)->num_named : 0;
}
const char *re_named_name(const mrb_regexp_pattern *pat, int i, int *group_out) {
  if (!pat || i < 0 || i >= (int)re_prog(pat)->num_named) return NULL;
  if (group_out) *group_out = (int)re_prog(pat)->named_captures[i].group;
  return re_rec(pat)->names[i];
}
/* group index -> its name (NUL-terminated copy in a static rotating buffer),
   or NULL when the group is positional. For MatchData#inspect. */
const char *re_group_name(const mrb_regexp_pattern *pat, int group) {
  static RE_TLS char buf[4][64];
  static RE_TLS int rot = 0;
  if (!pat) return NULL;
  pat = re_prog(pat);
  for (int k = 0; k < pat->num_named; k++) {
    if (pat->named_captures[k].group == group) {
      size_t n = pat->named_captures[k].name_len;
      if (n > 63) n = 63;
      char *o = buf[rot = (rot + 1) & 3];
      memcpy(o, pat->named_captures[k].name, n);
      o[n] = 0;
      return o;
    }
  }
  return NULL;
}
/* A name may repeat across alternation branches; CRuby resolves to the last
   declared group, so keep scanning and take the final match. */
int re_named_group(const mrb_regexp_pattern *pat, const char *name) {
  if (!pat || !name) return -1;
  pat = re_prog(pat);
  size_t nlen = strlen(name);
  int group = -1;
  for (uint16_t i = 0; i < pat->num_named; i++) {
    const re_named_capture *nc = &pat->named_captures[i];
    if (nc->name_len == nlen && memcmp(nc->name, name, nlen) == 0)
      group = (int)nc->group;
  }
  return group;
}

/* ---- Regexp's readers ---- */

const char *sp_re_source(void *vpat) {
  sp_re_record *r = re_rec(vpat);
  return (r && r->source) ? r->source : "";
}
/* ...and its byte length: the text may hold a NUL, which a strlen stops at */
uint32_t sp_re_source_len(void *vpat) {
  sp_re_record *r = re_rec(vpat);
  return (r && r->source) ? r->source_len : 0;
}
/* Regexp#options: CRuby's public option bits IGNORECASE=1, EXTENDED=2,
   MULTILINE=4 (the /m "dot matches newline", RE_FLAG_DOTALL here),
   FIXEDENCODING=16, NOENCODING=32. Returns the runtime's sp_int (intptr_t),
   as sp_re.h declares it. */
intptr_t sp_re_options(void *vpat) {
  sp_re_record *r = re_rec(vpat);
  uint32_t f = r ? r->pat.flags : 0;
  intptr_t o = 0;
  if (f & RE_FLAG_IGNORECASE)    o |= 1;
  if (f & RE_FLAG_EXTENDED)      o |= 2;
  if (f & RE_FLAG_DOTALL)        o |= 4;
  if (f & RE_FLAG_FIXEDENCODING) o |= 16;
  if (f & RE_FLAG_NOENCODING)    o |= 32;
  return o;
}
bool sp_re_fixed_encoding_p(void *vpat) {
  sp_re_record *r = re_rec(vpat);
  return (r && (r->pat.flags & RE_FLAG_FIXEDENCODING)) ? true : false;
}
/* 0 = US-ASCII, 1 = UTF-8, 2 = ASCII-8BIT (BINARY), 3 = EUC-JP, 4 = Windows-31J. */
int sp_re_encoding_kind(void *vpat) {
  sp_re_record *r = re_rec(vpat);
  uint32_t f = r ? r->pat.flags : 0;
  if (f & RE_FLAG_ENC_EUCJP) return 3;
  if (f & RE_FLAG_ENC_SJIS)  return 4;
  if (f & RE_FLAG_ENC_BINARY) return 2;
  if (f & RE_FLAG_NOENCODING)
    return (f & RE_FLAG_FIXEDENCODING) ? 2 : 0;
  return (f & RE_FLAG_FIXEDENCODING) ? 1 : 0;
}
/* The flags a Regexp.union takes from one Regexp operand: a BINARY one makes
   the union BINARY and fixed, with no //n of its own (options 16), as CRuby's
   rb_reg_s_union answers. */
uint32_t sp_re_union_flag(void *vpat) {
  return sp_re_encoding_kind(vpat) == 2 ? (RE_FLAG_ENC_BINARY | RE_FLAG_FIXEDENCODING) : 0;
}
/* Regexp#== / #eql? is source, mix options, fixed_encoding? and encoding:
   /ab/ and /ab/i differ (#3631); /a/ == /a/n is true, /a/ == /a/u is false.
   Declared sp_bool (a C bool) by the runtime. */
bool sp_re_eq(void *a, void *b) {
  if (a == b) return 1;
  if (!a || !b) return 0;
  uint32_t la = sp_re_source_len(a), lb = sp_re_source_len(b);
  return la == lb && memcmp(sp_re_source(a), sp_re_source(b), la) == 0 &&
         (sp_re_options(a) & 7) == (sp_re_options(b) & 7) &&
         sp_re_fixed_encoding_p(a) == sp_re_fixed_encoding_p(b) &&
         sp_re_encoding_kind(a) == sp_re_encoding_kind(b);
}
bool sp_re_casefold_p(void *vpat) {
  sp_re_record *r = re_rec(vpat);
  return (r && (r->pat.flags & RE_FLAG_IGNORECASE)) ? true : false;
}
/* The engine's own flag word, for re-compiling a copy (Regexp.new(re)) with
   the source pattern's exact options. */
uint32_t sp_re_raw_flags(void *vpat) {
  sp_re_record *r = re_rec(vpat);
  return r ? r->pat.flags : 0;
}
/* The flag an inline option letter turns on or off, 0 for any other byte. */
static uint32_t re_option_letter(char c) {
  switch (c) {
  case 'i': return RE_FLAG_IGNORECASE;
  case 'm': return RE_FLAG_DOTALL;
  case 'x': return RE_FLAG_EXTENDED;
  default:  return 0;
  }
}
/* The source and flags Regexp#to_s writes. A leading option group becomes the
   flags, as in CRuby (rb_reg_str_with_term) and mruby-regexp: each toggle
   (?i), and then a scoped (?i:...) that holds all of the rest. Where a "(?"
   that is neither follows, the source stays as written, toggles included:
   /(?i)(?=a)/ is (?-mix:(?i)(?=a)). Answers the source; its length and the
   flags go to *lenp and *flagsp. */
const char *sp_re_to_s_source(void *vpat, uint32_t *lenp, uint32_t *flagsp) {
  const char *src = sp_re_source(vpat);
  const char *end = src + sp_re_source_len(vpat);
  uint32_t flags = sp_re_raw_flags(vpat);
  *lenp = (uint32_t)(end - src);
  *flagsp = flags;
  const char *p = src;
  while (end - p >= 4 && p[0] == '(' && p[1] == '?') {
    uint32_t bit;
    p += 2;
    while (p < end && (bit = re_option_letter(*p)) != 0) { flags |= bit; p++; }
    if (p < end && *p == '-') {
      p++;
      while (p < end && (bit = re_option_letter(*p)) != 0) { flags &= ~bit; p++; }
    }
    if (p < end && *p == ')') { p++; continue; }
    if (end - p < 2 || *p != ':' || end[-1] != ')') return src;
    p++;
    end--;
    bool whole = mrb_re_group_body_p(&re_mrb, p, end - p, (flags & RE_FLAG_EXTENDED) != 0);
    re_strs_release();
    if (!whole) return src;
    break;
  }
  *lenp = (uint32_t)(end - p);
  *flagsp = flags;
  return p;
}
/* The public Regexp option bits Regexp.new's second argument carries, as the
   flag bits re_compile takes (#3055). */
uint32_t sp_re_opts_to_flags(intptr_t o) {
  uint32_t f = 0;
  if (o & 1)  f |= RE_FLAG_IGNORECASE;
  if (o & 2)  f |= RE_FLAG_EXTENDED;
  if (o & 4)  f |= RE_FLAG_DOTALL;   /* Ruby MULTILINE == "dot matches newline" */
  if (o & 16) f |= RE_FLAG_FIXEDENCODING;
  if (o & 32) f |= RE_FLAG_NOENCODING;
  return f;
}
/* Is the codepoint above ASCII a digit (2) or a letter (1) by the types the
   POSIX brackets read (Unicode's decimal digits and Alphabetic), or neither
   (0)? String#succ steps those (lib/sp_str_cold.c). A build without the
   Unicode type table has none above ASCII. */
int sp_re_char_alnum(uint32_t cp) {
#ifdef RE_UNICODE_CTYPE
  uint16_t t = mrb_re_ctype(cp);
  return (t & RE_CTYPE_DIGIT) ? 2 : (t & RE_CTYPE_ALPHA) ? 1 : 0;
#else
  (void)cp;
  return 0;
#endif
}
/* Can the codepoint above ASCII begin a constant's name: an uppercase
   letter, or a titlecase one, which has a lowercase mapping too (the
   compiler's question; the runtime asks sp_const_initial_p)? */
int sp_re_char_const_initial(uint32_t cp) {
#ifdef RE_UNICODE_CTYPE
  char buf[MRB_UNI_CASE_MAX_BYTES];
  return (mrb_re_ctype(cp) & RE_CTYPE_UPPER) || mrb_uni_case_map(MRB_CASE_KIND_LOWER, cp, buf) > 0;
#else
  (void)cp;
  return 0;
#endif
}

/* Regexp#frozen? (lib/sp_re.h): zero is a literal's frozen state */
mrb_regexp_pattern *sp_re_unfrozen(mrb_regexp_pattern *pat) { if (pat) ((sp_re_obj *)pat)->unfrozen = 1; return pat; }
mrb_regexp_pattern *sp_re_freeze(mrb_regexp_pattern *pat) { if (pat) ((sp_re_obj *)pat)->unfrozen = 0; return pat; }
int sp_re_frozen(const mrb_regexp_pattern *pat) { return !pat || !((const sp_re_obj *)pat)->unfrozen; }
