/* sp_rtclass.c -- the records of classes made at run time (sp_rtclass.h).
 *
 * Compiled into libspinel_rt.a: only a program that makes a class at run
 * time calls sp_rtclass_new, so only such a program links this file.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef SP_THREADS
#include <pthread.h>
#endif

#include "sp_alloc.h"   /* sp_raise_cls, SP_ATOMIC_* */
#include "sp_str.h"     /* sp_str_downcase */

sp_RtClass *sp_rtclass_chunks[SP_RTCLASS_CHUNKS];
static sp_int sp_rtclass_count;
#ifdef SP_THREADS
static pthread_mutex_t sp_rtclass_lock = PTHREAD_MUTEX_INITIALIZER;
#endif

/* a name and whether it is temporary change together */
void sp_class_name_lock(void) {
#ifdef SP_THREADS
  sp_mutex_rt_lock(&sp_rtclass_lock);
#endif
}
void sp_class_name_unlock(void) {
#ifdef SP_THREADS
  sp_mutex_rt_unlock(&sp_rtclass_lock);
#endif
}

static unsigned char *sp_rtclass_frozen_flag(sp_int id) { return &sp_rtclass_at(id)->frozen; }

/* A text kept for good: the 0xff marker in front of it is a literal's, which
   the collector leaves alone, so a message staged before anything roots it
   can hold it. NULL when it cannot be allocated. */
static const char *sp_rtclass_text(const char *fmt, int is_module, const void *p) {
  char *m = (char *)malloc(48);
  if (!m) return NULL;
  m[0] = (char)SP_STR_MARKER_STATIC;
  snprintf(m + 1, 47, fmt, is_module ? "Module" : "Class", (unsigned long long)(uintptr_t)p);
  return m + 1;
}

sp_Class sp_rtclass_new(sp_int site, int is_module) {
#ifdef SP_THREADS
  sp_mutex_rt_lock(&sp_rtclass_lock);
#endif
  sp_int n = sp_rtclass_count;
  sp_RtClass *chunk = n / SP_RTCLASS_CHUNK < SP_RTCLASS_CHUNKS ? sp_rtclass_chunks[n / SP_RTCLASS_CHUNK] : NULL;
  if (!chunk && n / SP_RTCLASS_CHUNK < SP_RTCLASS_CHUNKS)
    chunk = sp_rtclass_chunks[n / SP_RTCLASS_CHUNK] = (sp_RtClass *)calloc(SP_RTCLASS_CHUNK, sizeof(sp_RtClass));
  sp_RtClass *r = chunk ? &chunk[n % SP_RTCLASS_CHUNK] : NULL;
  const char *key = r ? sp_rtclass_text("#<%s:0x%016llx>", is_module, r) : NULL;
  /* the lock is released before the raise, which can longjmp past this
     frame; the count stays, so a later call takes the same slot */
  if (!key) {
#ifdef SP_THREADS
    sp_mutex_rt_unlock(&sp_rtclass_lock);
#endif
    sp_raise_cls("NoMemoryError", "failed to allocate a class");
  }
  r->site = site;
  r->key = key;
  SP_ATOMIC_STORE(&sp_rtclass_count, n + 1, __ATOMIC_RELEASE);
  /* (read without the lock, sp_class_freeze_id) */
  SP_ATOMIC_STORE(&sp_rtclass_frozen_fn, sp_rtclass_frozen_flag, __ATOMIC_RELEASE);
#ifdef SP_THREADS
  sp_mutex_rt_unlock(&sp_rtclass_lock);
#endif
  return (sp_Class){ SP_RTCLASS_BASE + n, NULL };
}

void sp_class_site_once(sp_int key) {
  static sp_int *made;
  static int n, cap;
  int again = 0;
#ifdef SP_THREADS
  sp_mutex_rt_lock(&sp_rtclass_lock);
#endif
  for (int i = 0; i < n && !again; i++) again = made[i] == key;
  if (!again && n == cap) {
    cap = cap ? cap * 2 : 8;
    made = realloc(made, sizeof *made * (size_t)cap);
    if (!made) { fprintf(stderr, "out of memory\n"); exit(1); }
  }
  if (!again) made[n++] = key;
#ifdef SP_THREADS
  sp_mutex_rt_unlock(&sp_rtclass_lock);
#endif
  if (again)
    sp_raise_cls("NotImplementedError", "spinel: a class made more than once by a call on a held Class, Module or Struct, "
                 "where each evaluation would give the same class, is not supported");
}

sp_int sp_rtclass_made(void) { return SP_ATOMIC_LOAD(&sp_rtclass_count, __ATOMIC_ACQUIRE); }

/* to_s and inspect: the first constant that names it, else its key */
const char *sp_rtclass_display(sp_int id) {
  sp_RtClass *r = sp_rtclass_at(id);
  const char *nm = SP_ATOMIC_LOAD(&r->name, __ATOMIC_ACQUIRE);
  return nm ? nm : r->key;
}

/* `A = k`: the first name stays, as CRuby's does */
void sp_rtclass_assign_name(sp_int id, const char *name) {
  sp_RtClass *r = sp_rtclass_at(id);
  sp_class_name_lock();
  const char *e = r->tmpname ? r->name : NULL;
  if (SP_ATOMIC_CAS(&r->name, &e, name, 0, __ATOMIC_RELEASE, __ATOMIC_RELAXED)) r->tmpname = 0;
  sp_class_name_unlock();
}

int sp_rtclass_set_temporary_name(sp_int id, const char *name) {
  sp_RtClass *r = sp_rtclass_at(id);
  sp_class_name_lock();
  int ok = !r->name || r->tmpname;
  if (ok) {
    SP_ATOMIC_STORE(&r->name, name, __ATOMIC_RELEASE);
    r->tmpname = name != NULL;
  }
  sp_class_name_unlock();
  return ok;
}

/* Is s a constant path (`A`, `::A`, `A::B`)? */
static int sp_constant_path_p(const char *s) {
  if (s[0] == ':' && s[1] == ':') s += 2;
  for (;;) {
    if (!(*s >= 'A' && *s <= 'Z')) return 0;
    while ((*s >= 'A' && *s <= 'Z') || (*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9') || *s == '_' ||
           (unsigned char)*s >= 0x80)
      s++;
    if (!*s) return 1;
    if (s[0] != ':' || s[1] != ':') return 0;
    s += 2;
  }
}

/* A constant may also start with a capital beyond ASCII: is the name such a
   path, one whose first character has a lower case of its own? */
static int sp_capital_constant_path_p(const char *s) {
  if (s[0] == ':' && s[1] == ':') s += 2;
  if ((unsigned char)*s < 0xC0) return 0;
  char first[8] = { (char)SP_STR_MARKER_STATIC };
  size_t n = 1;
  while (n < 4 && ((unsigned char)s[n] & 0xC0) == 0x80) n++;
  memcpy(first + 1, s, n);
  if (!strcmp(sp_str_downcase(first + 1), first + 1)) return 0;
  /* the rest reads as after an ASCII capital */
  size_t rest = strlen(s + n);
  char *t = (char *)malloc(rest + 2);
  if (!t) return 0;
  t[0] = 'A';
  memcpy(t + 1, s + n, rest + 1);
  int r = sp_constant_path_p(t);
  free(t);
  return r;
}

/* The copy is made before the check, which may allocate and so collect the caller's `name`. */
const char *sp_temporary_name(const char *name) {
  if (!name) return NULL;
  if (!*name) sp_raise_cls("ArgumentError", "empty class/module name");
  size_t n = strlen(name);
  char *m = (char *)malloc(n + 2);
  if (!m) sp_raise_cls("NoMemoryError", "failed to allocate a name");
  m[0] = (char)SP_STR_MARKER_STATIC;
  memcpy(m + 1, name, n + 1);
  if (sp_constant_path_p(m + 1) || sp_capital_constant_path_p(m + 1)) {
    free(m);
    sp_raise_cls("ArgumentError", "the temporary name must not be a constant path to avoid confusion");
  }
  return m + 1;
}
