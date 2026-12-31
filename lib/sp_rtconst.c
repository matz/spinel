/* sp_rtconst.c -- the table of constants set by a name only the run gives
 * (sp_rtconst.h).
 *
 * Compiled into libspinel_rt.a: only a program with a const_set of a
 * computed name calls into it, so only such a program links this file.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE   /* memmem on glibc / musl */
#endif
/* (the generated unit owns the header's state, as for lib/sp_poly_cold.c) */
#define SPINEL_EXT_HOST 1
#include "sp_compat.h"
#undef SP_CONSTRUCTOR
#define SP_CONSTRUCTOR SP_UNUSED
#define sp_sym_to_s sp_poly_cold_sym_to_s
#define sp_class_to_s sp_poly_cold_class_to_s
#define sp_sym_intern sp_poly_cold_sym_intern
#define sp_sym_intern_n sp_poly_cold_sym_intern_n
#include "spinel_rt.h"
#include "sp_rtconst.h"
#ifdef SP_THREADS
#include <pthread.h>
#endif

/* An entry is never removed; one set again takes the new value where it is */
typedef struct { sp_Class in; const char *name; sp_RbVal v; } sp_RtConst;
static sp_RtConst *sp_rtconst_tab;
static sp_int sp_rtconst_n, sp_rtconst_cap;
/* Held over the table. Nothing under it allocates from the collector or
   raises: a thread stopped for a collection never holds it. */
#ifdef SP_THREADS
static pthread_mutex_t sp_rtconst_mutex = PTHREAD_MUTEX_INITIALIZER;
#endif
static void sp_rtconst_lock(void) {
#ifdef SP_THREADS
  sp_mutex_rt_lock(&sp_rtconst_mutex);
#endif
}
static void sp_rtconst_unlock(void) {
#ifdef SP_THREADS
  sp_mutex_rt_unlock(&sp_rtconst_mutex);
#endif
}

void sp_rtconst_mark(void) {
  for (sp_int i = 0; i < sp_rtconst_n; i++) sp_mark_rbval(sp_rtconst_tab[i].v);
}

/* The entry of `name` in k (any class with `anywhere`), or -1; the lock is held */
static sp_int sp_rtconst_at(const sp_RtConstProg *pg, sp_Class k, const char *name, sp_bool anywhere) {
  for (sp_int i = 0; i < sp_rtconst_n; i++)
    if (!strcmp(sp_rtconst_tab[i].name, name) && (anywhere || pg->eq(sp_rtconst_tab[i].in, k))) return i;
  return -1;
}
static sp_bool sp_rtconst_read(const sp_RtConstProg *pg, sp_Class k, const char *name, sp_bool anywhere, sp_RbVal *out) {
  sp_rtconst_lock();
  sp_int at = sp_rtconst_at(pg, k, name, anywhere);
  if (at >= 0 && out) *out = sp_rtconst_tab[at].v;
  sp_rtconst_unlock();
  return at >= 0;
}

/* The first row of `name`, or nrows */
static int sp_rtconst_rows(const sp_RtConstProg *pg, const char *name) {
  int lo = 0, hi = pg->nrows;
  while (lo < hi) {
    int mid = lo + (hi - lo) / 2;
    if (strcmp(pg->rows[mid].name, name) < 0) lo = mid + 1;
    else hi = mid;
  }
  return lo;
}
#define SP_RTCONST_EACH(pg, nm, r) \
  for (int _i = sp_rtconst_rows(pg, nm); _i < (pg)->nrows && !strcmp((pg)->rows[_i].name, nm); _i++) \
    for (const sp_RtConstRow *r = &(pg)->rows[_i]; r; r = NULL)

/* Does class k hold `name` other than in the table? */
static sp_bool sp_rtconst_static_own(const sp_RtConstProg *pg, sp_Class k, const char *name) {
  SP_RTCONST_EACH(pg, name, r)
    if (r->kind == SP_RTC_OWN && pg->eq(k, (sp_Class){r->cls})) return 1;
  return pg->is_object(k) ? pg->boot_name(name) : pg->builtin_own(k, name);
}
static sp_Class sp_rtconst_core(const char *name) { return sp_unbox_class(sp_box_class_name(name)); }
/* Is k class c or one of its ancestors, modules mixed in among them? */
static sp_bool sp_rtconst_above(const sp_RtConstProg *pg, sp_Class k, sp_Class c) {
  if (pg->eq(k, c)) return 1;
  sp_PolyArray *a = pg->ancestors(c);
  for (sp_int i = 0; i < a->len; i++) if (pg->eq(k, sp_unbox_class(a->data[i]))) return 1;
  return 0;
}
/* May a read the source spells find `name` in k? */
static sp_bool sp_rtconst_spelled(const sp_RtConstProg *pg, sp_Class k, const char *name) {
  SP_RTCONST_EACH(pg, name, r)
    switch (r->kind) {
      case SP_RTC_OWN: break;
      case SP_RTC_SCOPE: if (pg->eq(k, (sp_Class){r->cls})) return 1; break;
      case SP_RTC_BELOW: if (sp_rtconst_above(pg, k, (sp_Class){r->cls})) return 1; break;
      case SP_RTC_OBJECT: if (sp_rtconst_above(pg, k, sp_rtconst_core(SPL("Object")))) return 1; break;
      case SP_RTC_META:
        if (pg->is_module(k) || pg->eq(k, sp_rtconst_core(SPL("Class"))) || pg->eq(k, sp_rtconst_core(SPL("Module")))) return 1;
        break;
      default: return 1;
    }
  return 0;
}

/* `mod::name`, as a message spells it */
static const char *sp_rtconst_path(const sp_RtConstProg *pg, sp_RbVal mod, const char *name) {
  if (pg->is_object(sp_unbox_class(mod))) return name;
  const char *mn = sp_class_val_display(mod);
  return sp_sprintf("%s::%s", mn, name);
}

/* The text of a const_set's name; kind 1 a Symbol, 2 a String */
static const char *sp_rtconst_name(sp_RbVal name, int *kind) {
  if (name.tag == SP_TAG_SYM) { *kind = 1; return sp_sym_name_fn((sp_sym)name.v.i); }
  *kind = 2;
  if (sp_rbval_is_string(name)) return sp_rbval_string_bytes(name);
  SP_GC_ROOT_RBVAL(name);
  sp_RbVal s = sp_poly_check_str_box(name);
  if (sp_rbval_is_string(s)) return sp_rbval_string_bytes(s);
  const char *t = sp_strface_b_box(s);
  if (!t) sp_raise_cls("TypeError", sp_sprintf("%s is not a symbol nor a string", sp_poly_inspect(name)));
  return t;
}

/* A class with no name takes its first constant's, kept for good behind a literal's marker */
static void sp_rtconst_name_class(const sp_RtConstProg *pg, sp_Class k, sp_RbVal mod, const char *n) {
  sp_Class in = sp_unbox_class(mod);
  if (pg->assign_name && (pg->is_object(in) || !pg->lacks_name(in))) {
    const char *path = sp_rtconst_path(pg, mod, n);
    size_t len = strlen(path);
    char *m = (char *)malloc(len + 2);
    if (!m) sp_raise_cls("NoMemoryError", "failed to allocate a name");
    m[0] = (char)SP_STR_MARKER_STATIC;
    memcpy(m + 1, path, len + 1);
    pg->assign_name(k, m + 1);
    if (!pg->lacks_name(k)) return;
    free(m);
  }
  sp_raise_cls("NotImplementedError", sp_sprintf("spinel: naming a class by a const_set of a name known only at run time (%s) is "
               "not supported for this class; see docs/limitations.md", n));
}

void sp_rtconst_set(const sp_RtConstProg *pg, sp_RbVal mod, sp_RbVal name, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(mod);
  SP_GC_ROOT_RBVAL(name);
  SP_GC_ROOT_RBVAL(v);
  if (mod.tag != SP_TAG_CLASS) {
    sp_RbVal av[2] = { name, v };
    sp_raise_nomethod(sp_nomethod_msg_args("const_set", mod, 2, av));
  }
  int kind;
  const char *n = sp_rtconst_name(name, &kind);
  SP_GC_ROOT_STR(n);
  if (!sp_const_name_plain_p(n)) {
    const char *msg = sp_sprintf("wrong constant name %s", n);
    sp_exc_stage_recv(mod);
    if (kind == 1) sp_exc_stage_name(n);
    else sp_exc_stage_name_str(n);
    sp_raise_cls("NameError", msg);
  }
  sp_Class k = sp_unbox_class(mod);
  if (sp_poly_frozen(mod))
    sp_raise_frozen_obj(mod, pg->is_module(k) ? SPL("can't modify frozen Module") : SPL("can't modify frozen Class"));
  if (sp_rtconst_static_own(pg, k, n))
    sp_raise_cls("NotImplementedError", sp_sprintf("spinel: const_set of a name known only at run time (%s) that is a constant "
                 "already is not supported; see docs/limitations.md", sp_rtconst_path(pg, mod, n)));
  if (sp_rtconst_spelled(pg, k, n))
    sp_raise_cls("NotImplementedError", sp_sprintf("spinel: const_set of a name known only at run time (%s) that the program also "
                 "reads by its name is not supported; see docs/limitations.md", sp_rtconst_path(pg, mod, n)));
  if (v.tag == SP_TAG_CLASS && pg->lacks_name(sp_unbox_class(v))) sp_rtconst_name_class(pg, sp_unbox_class(v), mod, n);
  /* (the table keeps the copy for good, unless it holds the name already) */
  size_t len = strlen(n);
  char *copy = (char *)malloc(len + 1);
  sp_bool ok = copy != NULL;
  if (ok) {
    memcpy(copy, n, len + 1);
    sp_rtconst_lock();
    sp_int at = sp_rtconst_at(pg, k, n, 0);
    if (at >= 0) { sp_rtconst_tab[at].v = v; }
    else {
      if (sp_rtconst_n == sp_rtconst_cap) {
        sp_int cap = sp_rtconst_cap ? sp_rtconst_cap * 2 : 16;
        sp_RtConst *t = (sp_RtConst *)realloc(sp_rtconst_tab, sizeof *t * (size_t)cap);
        if (t) { sp_rtconst_tab = t; sp_rtconst_cap = cap; }
        else ok = 0;
      }
      if (ok) { sp_rtconst_tab[sp_rtconst_n++] = (sp_RtConst){ k, copy, v }; copy = NULL; }
    }
    sp_rtconst_unlock();
    free(copy);
  }
  if (!ok) sp_raise_cls("NoMemoryError", "failed to allocate a constant");
}

sp_bool sp_rtconst_get(const sp_RtConstProg *pg, sp_Class k, const char *name, sp_bool sym, sp_bool inherit, sp_RbVal *out) {
  if (!sp_rtconst_n || memchr(name, 0, sp_str_byte_len(name))) return 0;
  SP_GC_ROOT_STR(name);
  if (!sym && strstr(name, "::")) {
    /* (a path: its segments are bound by the arms, which know the static constants alone) */
    for (const char *s = name; ; ) {
      const char *e = strstr(s, "::");
      const char *seg = e ? sp_str_byteslice(name, (sp_int)(s - name), (sp_int)(e - s)) : s;
      if (sp_rtconst_read(pg, k, seg, 1, NULL))
        sp_raise_cls("NotImplementedError", sp_sprintf("spinel: a constant path (%s) through a name set at run time is not "
                     "supported; see docs/limitations.md", name));
      if (!e) return 0;
      s = e + 2;
    }
  }
  if (!sp_rtconst_read(pg, k, name, 1, NULL)) return 0;
  if (sp_rtconst_read(pg, k, name, 0, out)) return 1;
  if (!inherit || sp_rtconst_static_own(pg, k, name)) return 0;
  sp_PolyArray *a = pg->ancestors(k);
  SP_GC_ROOT(a);
  sp_bool obj = 0;
  for (sp_int i = 0; i < a->len; i++) {
    sp_Class c = sp_unbox_class(a->data[i]);
    if (pg->is_object(c)) obj = 1;
    if (sp_rtconst_read(pg, c, name, 0, out)) return 1;
    if (sp_rtconst_static_own(pg, c, name)) return 0;
  }
  /* (a module's lookup goes on to Object) */
  if (obj || !pg->is_module(k)) return 0;
  return sp_rtconst_read(pg, sp_rtconst_core(SPL("Object")), name, 0, out);
}

void sp_rtconst_unasked(const sp_RtConstProg *pg, const char *name) {
  if (sp_rtconst_n && !memchr(name, 0, sp_str_byte_len(name)) && sp_rtconst_read(pg, SP_CLASS_NIL, name, 1, NULL))
    sp_raise_cls("NotImplementedError", sp_sprintf("spinel: this read of a constant set under a name known only at run time (%s) is "
                 "not supported; see docs/limitations.md", name));
}

void sp_rtconst_list(const sp_RtConstProg *pg, sp_PolyArray *a, sp_Class k, sp_bool inherit) {
  if (!sp_rtconst_n) return;
  SP_GC_ROOT(a);
  sp_PolyArray *up = inherit ? pg->ancestors(k) : NULL;
  SP_GC_ROOT(up);
  sp_int nu = up ? up->len : 1;
  sp_bool self_object = pg->is_object(k);
  for (sp_int u = 0; u < nu; u++) {
    sp_Class c = up ? sp_unbox_class(up->data[u]) : k;
    if (pg->is_object(c) && !self_object) break;
    /* (entries are only added, so an index stays one; the name is the table's for good) */
    for (sp_int i = 0; ; i++) {
      const char *nm = NULL;
      sp_rtconst_lock();
      sp_bool more = i < sp_rtconst_n;
      if (more && pg->eq(sp_rtconst_tab[i].in, c)) nm = sp_rtconst_tab[i].name;
      sp_rtconst_unlock();
      if (!more) break;
      if (!nm) continue;
      sp_RbVal s = sp_box_sym(sp_json_sym_intern_fn(nm));
      sp_bool had = 0;
      for (sp_int j = 0; j < a->len && !had; j++) had = a->data[j].tag == SP_TAG_SYM && a->data[j].v.i == s.v.i;
      if (!had) sp_PolyArray_push(a, s);
    }
  }
}
