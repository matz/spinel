/* global.c -- global variables and the IO methods of the standard streams.

   A global variable of the program lives in a table of Fluxpinel (L.globals),
   which the mark hook of object.c marks. A global that no code has
   assigned reads nil.

   A special global reads the state of the runtime, as the code that
   spinel emits does: the standard streams, $?, $0, $LOAD_PATH, ... An
   assignment to a writable special global goes into the table, and a read
   prefers the table. After `$stdout = obj`, Kernel#puts, #print and #p
   write to obj.

   A thread can have $stdout and $stderr of its own: the thread-local
   slots :fluxpinel_stdout and :fluxpinel_stderr (Thread#[]=) come before
   the table in a read. A remote IRB session (lib/fluxpinel/remote_irb.rb)
   sends the output of its thread to the client this way, and the other
   threads of the program keep theirs. */

#include "fluxpinel.h"
#include <sys/ioctl.h>
#ifdef _WIN32
/* The console of Windows has no termios: IO#raw and IO#noecho set the mode
   of the console handle. Only the calls the file makes are declared, as
   <windows.h> would bring its own sockets next to the shim's. */
#include <io.h>
__declspec(dllimport) int __stdcall GetConsoleMode(void *h, unsigned long *mode);
__declspec(dllimport) int __stdcall SetConsoleMode(void *h, unsigned long mode);
#define FX_CON_PROCESSED_INPUT 0x0001
#define FX_CON_LINE_INPUT      0x0002
#define FX_CON_ECHO_INPUT      0x0004
#define FX_CON_VT_INPUT        0x0200
typedef unsigned long fx_tty_state;
#else
#include <termios.h>
typedef struct termios fx_tty_state;
#endif

#define FX_IS(s) (!strcmp(name, (s)))

/* The name that an alias stands for: the aliases of CRuby, then those of
   the program (alias $new $old). */
static const char *fx_gvar_canon(const char *name) {
  if (FX_IS("$-v") || FX_IS("$-w")) return "$VERBOSE";
  if (FX_IS("$-d")) return "$DEBUG";
  if (FX_IS("$PROGRAM_NAME")) return "$0";
  if (FX_IS("$:") || FX_IS("$-I")) return "$LOAD_PATH";
  if (FX_IS("$\"")) return "$LOADED_FEATURES";
  if (FX_IS("$>")) return "$stdout";
  if (FX_IS("$-0")) return "$/";
  if (FX_IS("$-F")) return "$;";
  if (L.ngvar_aliases) {
    sp_sym s = sp_sym_intern(name);
    for (int i = 0; i < L.ngvar_aliases; i++)
      if (L.gvar_aliases[i].from == s) return sp_sym_to_s(L.gvar_aliases[i].to);
  }
  return name;
}

/* alias $from $old: from names the variable that old names, by the name
   old stands for, so a later alias of old does not move it. A value that
   from had of its own goes, as CRuby replaces the entry. */
static void fx_gvar_alias(sp_sym from, const char *old) {
  const char *to = fx_gvar_canon(old);
  if (!strcmp(sp_sym_to_s(from), to)) return;
  fx_gvar_alias_gen++;
  for (int i = 0; i < L.nglobals; i++)
    if (L.globals[i].name == from) { L.globals[i] = L.globals[--L.nglobals]; break; }
  for (int i = 0; i < L.ngvar_aliases; i++)
    if (L.gvar_aliases[i].from == from) { L.gvar_aliases[i].to = sp_sym_intern(to); return; }
  if (L.ngvar_aliases == L.gvar_aliases_cap) {
    L.gvar_aliases_cap = L.gvar_aliases_cap ? L.gvar_aliases_cap * 2 : 8;
    L.gvar_aliases = realloc(L.gvar_aliases, sizeof *L.gvar_aliases * (size_t)L.gvar_aliases_cap);
  }
  L.gvar_aliases[L.ngvar_aliases].from = from;
  L.gvar_aliases[L.ngvar_aliases++].to = sp_sym_intern(to);
}

static FxConst *fx_gvar_slot(sp_sym s) {
  for (int i = 0; i < L.nglobals; i++)
    if (L.globals[i].name == s) return &L.globals[i];
  return NULL;
}

static sp_RbVal fx_io_box(sp_File *f) {
  return sp_box_obj(f, SP_BUILTIN_IO);
}

static int fx_is_io(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_IO && v.v.p;
}

/* A File::Stat, which the runtime keeps as a closed handle with the mode "stat" or "lstat". */
static int fx_is_stat(sp_RbVal v) {
  return fx_is_io(v) && sp_poly_io_is_stat(v);
}

/* The stream of the current thread for $stdout or $stderr, when the thread
   has one in its slot key (:fluxpinel_stdout, :fluxpinel_stderr). */
static int fx_thread_stream(const char *key, sp_RbVal *out) {
  sp_thread *t = sp_Thread_current();
  if (!t) return 0;
  sp_sym k = sp_sym_intern(key);
  if (!sp_Thread_tls_key(t, k)) return 0;
  *out = sp_Thread_tls_get(t, k);
  return out->tag != SP_TAG_NIL;
}

/* Sets the slot of the global s, a new one if it has none. */
static void fx_gvar_put(sp_sym s, sp_RbVal v) {
  FxConst *g = fx_gvar_slot(s);
  if (g) { g->value = v; return; }
  if (L.nglobals == L.globals_cap) {
    L.globals_cap = L.globals_cap ? L.globals_cap * 2 : 16;
    L.globals = realloc(L.globals, sizeof *L.globals * (size_t)L.globals_cap);
  }
  L.globals[L.nglobals++] = (FxConst){ s, v };
}

/* $LOAD_PATH as the program has it: an Array that holds any object, a
   Pathname too, where the one of the runtime holds Strings alone, which the
   compiled code of a kernel reads and changes. The first read makes it, and
   it stays in the slot of the variable. fx_load_path_sync brings the two
   together, entry by entry. It runs for a require, and where one of the two
   can have changed:
   - the walker lock passes to compiled code after the program used its Array
     (a read of the variable, or a method of the Array)
   - the program uses its Array after compiled code ran
   - the lock passes, and the length or the storage of either is another one,
     or compiled code has read the list once, so that it can have kept it, and
     an element is another one
   The two hold the same String objects. For another object the list of the
   runtime has a String of its own, with the path. */
static sp_StrArray *fx_load_path_raw(void) {
  if (sp_load_path_cache) return sp_load_path_cache;
  const int read = sp_load_path_read;   /* (of compiled code, which this is not) */
  sp_StrArray *lp = sp_get_load_path();
  sp_load_path_read = read;
  return lp;
}
static sp_PolyArray *fx_load_path_own(void) { return fx_lp.own; }
/* Whether an entry of fx_lp.from is an object that has given no path yet */
static char *fx_load_path_unasked;
static int fx_load_path_used;
static int fx_load_path_same_entry(sp_RbVal x, sp_RbVal y) {
  return x.tag == y.tag && x.cls_id == y.cls_id && x.v.i == y.v.i;
}
/* How many entries list and a have alike from the start */
static sp_int fx_load_path_alike(const sp_PolyArray *list, const sp_PolyArray *a) {
  sp_int n = 0;
  while (list && n < list->len && n < a->len && fx_load_path_same_entry(list->data[n], a->data[n])) n++;
  return n;
}
/* The index in list of the entry a[i]: the same occurrence of the object, as
   its to_path can give another path each time; -1 for none. The two lists
   have alike entries alike from the start. */
static sp_int fx_load_path_entry_at(const sp_PolyArray *list, const sp_PolyArray *a, sp_int i, sp_int alike) {
  if (i < alike) return i;
  sp_int k = 0;
  for (sp_int j = alike; j < i; j++) k += fx_load_path_same_entry(a->data[i], a->data[j]);
  for (sp_int j = alike; j < list->len; j++)
    if (fx_load_path_same_entry(a->data[i], list->data[j]) && !k--) return j;
  return -1;
}
/* The entries of a list that were asked for their paths, with the paths they
   gave: NULL for one that was not asked. */
typedef struct { const sp_PolyArray *list; const sp_StrArray *paths; sp_int alike, from_alike; } FxAsked;
static sp_strelem fx_load_path_given(const FxAsked *q, const sp_PolyArray *a, sp_int i) {
  const sp_int at = q->list ? fx_load_path_entry_at(q->list, a, i, q->alike) : -1;
  return at < 0 ? NULL : q->paths->data[at];
}
static void fx_load_path_see(sp_PolyArray *a, const FxAsked *q) {
  sp_StrArray *lp = fx_load_path_raw(), *seen = fx_lp.seen;
  sp_PolyArray *from = fx_lp.from;
  char *unasked = calloc((size_t)a->len + 1, 1);
  for (sp_int i = 0; i < a->len; i++) {
    if (sp_rbval_is_string(a->data[i]) || fx_load_path_given(q, a, i)) continue;
    const sp_int was = fx_load_path_entry_at(from, a, i, q->from_alike);
    unasked[i] = was < 0 || fx_load_path_unasked[was];
  }
  free(fx_load_path_unasked);
  fx_load_path_unasked = unasked;
  seen->len = from->len = 0;
  for (sp_int i = 0; i < lp->len; i++) sp_StrArray_push_e(seen, lp->data[i]);
  for (sp_int i = 0; i < a->len; i++) sp_PolyArray_push(from, a->data[i]);
}
static int fx_load_path_unmoved(void) {
  const sp_StrArray *lp = fx_load_path_raw(), *seen = fx_lp.seen;
  return lp->len == seen->len && !(lp->len && memcmp(lp->data, seen->data, sizeof *lp->data * (size_t)lp->len));
}
/* Takes what compiled code changed in the list of the runtime. An entry that
   it kept, at any place, keeps its object. */
static void fx_load_path_in(sp_PolyArray *a) {
  sp_StrArray *lp = fx_load_path_raw(), *seen = fx_lp.seen;
  if (!fx_load_path_unmoved() && !a->frozen) {
    char *taken = calloc((size_t)seen->len + 1, 1);
    a->len = 0;
    for (sp_int i = 0; i < lp->len; i++) {
      sp_int j = 0;
      while (j < seen->len && (taken[j] || seen->data[j] != lp->data[i])) j++;
      if (j < seen->len && j < fx_lp.from->len) { taken[j] = 1; sp_PolyArray_push(a, fx_lp.from->data[j]); }
      else sp_PolyArray_push(a, sp_StrArray_box_handle(lp, i));
    }
    free(taken);
    const FxAsked none = { .from_alike = fx_load_path_alike(fx_lp.from, a) };
    fx_load_path_see(a, &none);
  }
  if (lp->frozen) a->frozen = 1;
}
/* The String that stands for the entry a[i] in the list of the runtime,
   without running code: a String is itself, so that a change of it in place
   is one in both lists, and an object is the path that its to_path gave,
   just now where it was asked. 0 for an object that has given none. */
static SP_NOINLINE int fx_load_path_object_word(const sp_PolyArray *a, sp_int i, const FxAsked *q, sp_strelem *word) {
  const sp_int was = fx_load_path_entry_at(fx_lp.from, a, i, q->from_alike);
  const sp_strelem now = fx_load_path_given(q, a, i);
  if (was >= 0 && was < fx_lp.seen->len) *word = fx_lp.seen->data[was];
  if (now && !(*word && !strcmp(SP_SEB(*word), SP_SEB(now)))) *word = now;
  return *word != NULL;
}
static inline int fx_load_path_word(const sp_PolyArray *a, sp_int i, const FxAsked *q, sp_strelem *word) {
  const sp_RbVal v = a->data[i];
  *word = sp_rbval_is_string(v) ? (sp_strelem)v.v.p : NULL;
  if (*word || v.tag == SP_TAG_NIL) return 1;
  return fx_load_path_object_word(a, i, q, word);
}
#ifdef FX_KERNEL
static void fx_load_path_hook(void);   /* host.c */
#endif
static FxListShape fx_load_path_own_shape(void) {
  return (FxListShape){ fx_lp.own->data, fx_lp.own->len, fx_lp.own->frozen };
}
static FxListShape fx_load_path_raw_shape(void) {
  const sp_StrArray *lp = fx_load_path_raw();
  return (FxListShape){ lp->data, lp->len, lp->frozen };
}
static int fx_load_path_same_shape(FxListShape x, FxListShape y) {
  return x.data == y.data && x.len == y.len && x.frozen == y.frozen;
}
/* Gives the runtime what the program changed. With no change nothing is
   allocated. The hook of a compiled read stays set while an entry has given
   no path yet. */
static void fx_load_path_out(sp_PolyArray *a, sp_PolyArray *asked, sp_StrArray *paths) {
  sp_StrArray *lp = fx_load_path_raw();
  const FxAsked q = { asked, paths, fx_load_path_alike(asked, a), fx_load_path_alike(fx_lp.from, a) };
  sp_strelem word;
  int same = a->len == lp->len;
  for (sp_int i = 0; same && i < a->len; i++)
    same = fx_load_path_word(a, i, &q, &word) && word == lp->data[i];
  if (!same) {
    sp_StrArray *now = sp_StrArray_new();
    SP_GC_ROOT(now);
    for (sp_int i = 0; i < a->len; i++) {
      if (fx_load_path_word(a, i, &q, &word)) sp_StrArray_push_e(now, word);
      else fx_strs_push(now, sp_sprintf("#<%s>", sp_poly_class_name(a->data[i])));
    }
    lp->frozen = 0;
    lp->len = 0;
    for (sp_int i = 0; i < now->len; i++) sp_StrArray_push_e(lp, now->data[i]);
  }
  if (!same || asked || fx_lp.from->len != a->len || q.from_alike != a->len) fx_load_path_see(a, &q);
  if (a->frozen) lp->frozen = 1;
  fx_lp.own_was = fx_load_path_own_shape();
  fx_lp.raw_was = fx_load_path_raw_shape();
  fx_lp.touched = fx_lp.in != NULL;   /* (a method under way has writes to come) */
  fx_lp.stale = 0;
#ifdef FX_KERNEL
  sp_load_path_hook = memchr(fx_load_path_unasked, 1, (size_t)a->len) ? fx_load_path_hook : NULL;
#endif
}
/* Both ways, running no code of the program. The collector waits: the lock
   passes where a caller holds a value that no root names. */
static void fx_load_path_sync(void) {
  sp_PolyArray *a = fx_load_path_own();
  if (!a) return;
  const int gc_off = sp_gc_set_disabled(1);
  fx_load_path_in(a);
  fx_load_path_out(a, NULL, NULL);
  sp_gc_set_disabled(gc_off);
}
/* The program uses its Array: what compiled code changed goes in first */
static SP_COLD SP_NOINLINE void fx_load_path_touch(void) {
  if (fx_lp.stale || !fx_load_path_same_shape(fx_load_path_raw_shape(), fx_lp.raw_was)) fx_load_path_sync();
  fx_lp.touched = 1;
}
#ifdef FX_KERNEL
/* The walker lock passes to the interpreter, and to compiled code */
static SP_COLD SP_NOINLINE void fx_load_path_enter(void) {
  int same = fx_load_path_same_shape(fx_load_path_raw_shape(), fx_lp.raw_was) &&
             fx_load_path_same_shape(fx_load_path_own_shape(), fx_lp.own_was);
  if (sp_load_path_read) same = same && fx_load_path_unmoved();
  if (!same) fx_load_path_sync();
  fx_lp.stale = 1;
}
static SP_COLD SP_NOINLINE void fx_load_path_leave(void) {
  if (fx_lp.touched || fx_lp.in || fx_lp.loose || !fx_load_path_same_shape(fx_load_path_own_shape(), fx_lp.own_was)) fx_load_path_sync();
}
#endif
static sp_RbVal fx_load_path_array(void) {
  sp_StrArray *lp = fx_load_path_raw();
  sp_PolyArray *a = sp_PolyArray_new();
  sp_RbVal v = sp_box_poly_array(a);
  SP_GC_ROOT_RBVAL(v);
  fx_lp.from = sp_PolyArray_new();   /* (marked by the scan of the walker's state) */
  fx_lp.seen = sp_StrArray_new();
  for (sp_int i = 0; i < lp->len; i++) sp_PolyArray_push(a, sp_StrArray_box_handle(lp, i));
  if (lp->frozen) a->frozen = 1;
  fx_gvar_put(sp_sym_intern("$LOAD_PATH"), v);
  fx_lp.key = fx_lp.own = a;
  fx_load_path_see(a, &(FxAsked){ 0 });
  fx_lp.touched = 1;   /* (the first handoff records the shapes) */
  fx_load_path_used = 1;
  return v;
}

/* The directories of $LOAD_PATH for a require: the Strings of the runtime,
   brought to what the Array of the program holds now, an object by its
   to_path, which can run any code. Each entry of the Array as it was is
   asked once; what that code changes, in either list, stays. A read of
   $LOAD_PATH by compiled code inside that code asks nothing again. With
   unasked, for a read by compiled code: only the entries that have given no
   path yet. */
/* The path of an entry: it can hold no null byte */
static int fx_load_path_nul(const char *path) { return strlen(path) != sp_str_byte_len(path); }
static const char *fx_load_path_dir(sp_RbVal v) {
  const char *path = sp_poly_arg_path(v);
  if (fx_load_path_nul(path)) sp_raise_cls("ArgumentError", "path name contains null byte");
  return path;
}
static sp_StrArray *fx_load_path_as(int unasked) {
  sp_StrArray *lp = fx_load_path_raw();
  sp_PolyArray *a = fx_load_path_own();
  if (!a) return lp;
  fx_load_path_sync();
  int strings = 1;
  for (sp_int i = 0; strings && i < a->len; i++) {
    const sp_RbVal v = sp_PolyArray_get(a, i);
    strings = sp_rbval_is_string(v);
    if (strings && !unasked) fx_load_path_dir(v);
  }
  if (strings) return lp;
  sp_PolyArray *asked = sp_PolyArray_new();
  SP_GC_ROOT(asked);
  sp_IntArray *ask = sp_IntArray_new();
  SP_GC_ROOT(ask);
  for (sp_int i = 0; i < a->len; i++) {
    sp_PolyArray_push(asked, a->data[i]);
    sp_IntArray_push(ask, !unasked || fx_load_path_unasked[i]);
  }
  sp_StrArray *paths = sp_StrArray_new();
  SP_GC_ROOT(paths);
  FxFrameStack *const fs = fx_fs();
  const int asking = fs->asking, depth = fs->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    fs->asking = 1;
    for (sp_int i = 0; i < asked->len; i++) {
      if (!sp_IntArray_get(ask, i)) { sp_StrArray_push_e(paths, NULL); continue; }
      const sp_RbVal v = sp_PolyArray_get(asked, i);   /* (a read by compiled code raises for no null byte) */
      fx_strs_push(paths, sp_str_dup(unasked ? sp_poly_arg_path(v) : fx_load_path_dir(v)));
    }
    sp_exc_top--;
    fs->asking = asking;
  } else {
    FX_TRY_LANDED(depth);
    fs->asking = asking;
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    fx_reraise(fx_caught());
  }
  fx_load_path_in(a);
  fx_load_path_out(a, asked, paths);
  return lp;
}
static sp_StrArray *fx_load_path(void) { return fx_load_path_as(0); }

/* ...and for a lookup that runs no code of the program and does not raise for
   a bad entry: the entries that are Strings */
static sp_StrArray *fx_load_path_strings(void) {
  fx_load_path_sync();
  sp_PolyArray *a = fx_load_path_own();
  int all = 1;
  for (sp_int i = 0; a && all && i < a->len; i++) {
    const sp_RbVal v = sp_PolyArray_get(a, i);
    all = fx_is_string(v) && !fx_load_path_nul(sp_poly_arg_path(v));
  }
  if (all) return fx_load_path();
  sp_StrArray *now = sp_StrArray_new();
  SP_GC_ROOT(now);
  for (sp_int i = 0; i < a->len; i++) {
    const sp_RbVal v = sp_PolyArray_get(a, i);
    if (fx_is_string(v) && !fx_load_path_nul(sp_poly_arg_path(v))) fx_strs_push(now, sp_str_dup(sp_poly_arg_path(v)));
  }
  return now;
}

/* A directory that Fluxpinel adds to $LOAD_PATH, at index at, or at the end for -1 */
static void fx_load_path_put(const char *dir, int at) {
  SP_GC_ROOT_STR(dir);
  sp_StrArray *lp = fx_load_path();
  sp_PolyArray *a = fx_load_path_own();
  if (a) {   /* (first: a frozen one raises) */
    sp_RbVal v = sp_box_str_new(sp_str_dup(dir));
    SP_GC_ROOT_RBVAL(v);
    if (at < 0) sp_PolyArray_push(a, v);
    else sp_PolyArray_insert(a, at, v);
    fx_lp.touched = 1;
    return;
  }
  if (at < 0) fx_strs_push(lp, dir);
  else fx_strs_insert(lp, at, dir);
}

static sp_RbVal fx_gvar_get(const char *name) {
  name = fx_gvar_canon(name);
  sp_RbVal ts;
  if (FX_IS("$stdout") && fx_thread_stream("fluxpinel_stdout", &ts)) return ts;
  if (FX_IS("$stderr") && fx_thread_stream("fluxpinel_stderr", &ts)) return ts;
  /* the runtime's line readers set it */
  if (FX_IS("$.")) return sp_box_int(sp_last_lineno);
  FxConst *g = fx_gvar_slot(sp_sym_intern(name));
  if (g) {
    if (SP_UNLIKELY(g->value.v.p == fx_lp.key)) fx_load_path_touch();
    return g->value;
  }
  /* a back reference under an alias ($MATCH of English); the node of the
     name itself is a back reference node (fx_re_backref) */
  if (FX_IS("$&") || FX_IS("$`") || FX_IS("$'") || FX_IS("$+")) return fx_re_backref(name);
  if (FX_IS("$stdout")) return fx_io_box(sp_io_stdout());
  if (FX_IS("$stderr")) return fx_io_box(sp_io_stderr());
  if (FX_IS("$stdin")) return fx_io_box(sp_io_stdin());
  if (FX_IS("$/")) return fx_new_string((const uint8_t *)"\n", 1);
  if (FX_IS("$?")) return sp_box_nullable_obj((void *)sp_last_process_status(), SP_BUILTIN_PROCESS_STATUS);
  if (FX_IS("$~")) return fx_re_last();
  if (FX_IS("$$")) return sp_box_int((sp_int)getpid());
  if (FX_IS("$0")) return fx_new_string((const uint8_t *)L.path, strlen(L.path));
  if (FX_IS("$LOAD_PATH")) return fx_load_path_array();
  sp_RbVal argv;
  if (FX_IS("$*") && fx_const_lookup(L.object, sp_sym_intern("ARGV"), &argv)) return argv;
  if (FX_IS("$LOADED_FEATURES"))
    return sp_box_nullable_obj((void *)sp_get_loaded_features(), SP_BUILTIN_STR_ARRAY);
  if (FX_IS("$VERBOSE") || FX_IS("$DEBUG")) return sp_box_bool(0);
  return sp_box_nil();
}

/* Kernel#global_variables: the special globals that Fluxpinel reads, with
   their aliases, and the globals that the program assigned. The order is
   not CRuby's. */
static sp_RbVal fx_global_names(void) {
  static const char *const special[] = {
    "$stdout", "$stderr", "$stdin", "$>", "$/", "$?", "$$", "$0", "$PROGRAM_NAME", "$LOAD_PATH", "$:", "$-I",
    "$LOADED_FEATURES", "$\"", "$VERBOSE", "$-v", "$-w", "$DEBUG", "$-d", "$!", "$@", "$~", "$_", "$&", "$`",
    "$'", "$+", "$;", "$,", "$.", "$*", NULL
  };
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (int i = 0; special[i]; i++) fx_names_push(a, sp_sym_intern(special[i]));
  for (int i = 0; i < L.nglobals; i++) fx_names_push(a, L.globals[i].name);
  for (int i = 0; i < L.ngvar_aliases; i++) fx_names_push(a, L.gvar_aliases[i].from);
  return sp_box_poly_array(a);
}

/* Whether v responds to write, as CRuby asks of $stdout and $stderr: a public
   method, or what respond_to? or respond_to_missing? says. */
static int fx_gvar_writable(sp_RbVal v) {
  if (fx_is_io(v)) return 1;
  sp_RbVal write = sp_box_sym(sp_sym_intern("write"));
  if (fx_output_method(v, "respond_to?"))
    return sp_poly_truthy(fx_send(v, "respond_to?", 1, &write));
  return sp_poly_truthy(fx_respond_to(v, write, sp_box_bool(0)));
}

static void fx_gvar_set(const char *name, sp_RbVal v) {
  const char *given = name;   /* the error names the variable as written */
  name = fx_gvar_canon(name);
  if (FX_IS("$?") || FX_IS("$$") || FX_IS("$LOAD_PATH") || FX_IS("$LOADED_FEATURES"))
    sp_raise_cls("NameError", sp_sprintf("%s is a read-only variable", given));
  if ((FX_IS("$stdout") || FX_IS("$stderr")) && !fx_gvar_writable(v))
    sp_raise_cls("TypeError", sp_sprintf("%s must have write method, %s given", given,
                                         v.tag == SP_TAG_NIL ? "NilClass" : sp_poly_class_name(v)));
  if (FX_IS("$~")) { fx_re_set_last(v); return; }
  if (FX_IS("$.")) { sp_last_lineno = sp_poly_arg_int_chk(v); return; }
  fx_gvar_put(sp_sym_intern(name), v);
}

/* The object that Kernel#puts writes to, when the thread has a $stdout of
   its own or the program has assigned $stdout another one than the
   standard output. */
static int fx_gvar_stdout(sp_RbVal *out) {
  if (fx_thread_stream("fluxpinel_stdout", out)) return 1;
  FxConst *g = fx_gvar_slot(sp_sym_intern("$stdout"));
  if (!g || (fx_is_io(g->value) && g->value.v.p == (void *)sp_io_stdout())) return 0;
  *out = g->value;
  return 1;
}

/* An alias removes a slot and moves the last one. Check the name at the
   cached index before using it. L.globals can move when it grows. */
static FxConst *fx_gvar_cached(const pm_node_t *n, sp_sym s) {
  int *slot = &fx_side(n)->gvar;
  if (*slot < 0) return NULL;
  if (*slot && *slot <= L.nglobals && L.globals[*slot - 1].name == s) return &L.globals[*slot - 1];
  const char *name = sp_sym_to_s(s);
  if (!((name[1] >= 'a' && name[1] <= 'z') || (name[1] >= 'A' && name[1] <= 'Z') || name[1] == '_') ||
      FX_IS("$stdout") || FX_IS("$stderr") || FX_IS("$VERBOSE") || FX_IS("$LOAD_PATH") ||
      FX_IS("$LOADED_FEATURES") || strcmp(fx_gvar_canon(name), name)) {
    *slot = -1;
    return NULL;
  }
  FxConst *g = fx_gvar_slot(s);
  *slot = g ? (int)(g - L.globals) + 1 : 0;
  return g;
}

/* The global variable nodes. */
static sp_RbVal fx_gvar_eval(FxFrame *f, const pm_node_t *n) {
  switch (PM_NODE_TYPE(n)) {
  case PM_GLOBAL_VARIABLE_READ_NODE:
    return fx_gvar_get(sp_sym_to_s(fx_sym(((const pm_global_variable_read_node_t *)n)->name)));
  case PM_GLOBAL_VARIABLE_WRITE_NODE: {
    const pm_global_variable_write_node_t *w = (const pm_global_variable_write_node_t *)n;
    sp_RbVal v = fx_eval(f, w->value);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    SP_GC_ROOT_RBVAL(v);
    sp_sym s = fx_sym(w->name);
    FxConst *g = fx_gvar_cached(n, s);
    if (g) g->value = v;
    else fx_gvar_set(sp_sym_to_s(s), v);
    return v;
  }
  case PM_GLOBAL_VARIABLE_OPERATOR_WRITE_NODE: {
    const pm_global_variable_operator_write_node_t *w = (const pm_global_variable_operator_write_node_t *)n;
    const char *name = sp_sym_to_s(fx_sym(w->name));
    /* $x OP= v reads $x before v runs, as CRuby does */
    sp_RbVal cur = fx_gvar_get(name);
    SP_GC_ROOT_RBVAL(cur);
    sp_RbVal v = fx_eval(f, w->value);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    v = fx_op(cur, w->binary_operator, v);
    SP_GC_ROOT_RBVAL(v);
    fx_gvar_set(name, v);
    return v;
  }
  case PM_GLOBAL_VARIABLE_OR_WRITE_NODE:
  case PM_GLOBAL_VARIABLE_AND_WRITE_NODE: {
    /* the two nodes have the same fields */
    const pm_global_variable_or_write_node_t *w = (const pm_global_variable_or_write_node_t *)n;
    const char *name = sp_sym_to_s(fx_sym(w->name));
    sp_RbVal cur = fx_gvar_get(name);
    int or = PM_NODE_TYPE_P(n, PM_GLOBAL_VARIABLE_OR_WRITE_NODE);
    if (sp_poly_truthy(cur) == or) return cur;
    sp_RbVal v = fx_eval(f, w->value);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    SP_GC_ROOT_RBVAL(v);
    fx_gvar_set(name, v);
    return v;
  }
  default:
    fx_unsupported(n, "node");
  }
}

/* STDIN, STDOUT and STDERR: the streams that $stdin and the others start as. */
/* ---- ENV ---- */

/* ENV: an Object whose methods read and write the environment of the
   process, as the ENV arms of spinel codegen do. Any other method reads a
   Hash snapshot of the environment, as spinel desugars it (sp_env_to_h).
   The constant ENV keeps the object alive. */
static sp_RbVal fx_env;

static int fx_is_env(sp_RbVal r) {
  return r.tag == SP_TAG_OBJ && r.v.p && r.v.p == fx_env.v.p;
}

static const char *fx_env_key(sp_RbVal k) {
  return sp_env_chk(sp_poly_arg_str_chk(k), 0);
}

static sp_RbVal fx_env_get(const char *k) {
  const char *v = getenv(k);
  return v ? fx_box_str_frozen(sp_env_str(v)) : sp_box_nil();
}

/* A Hash of the environment, in the order of environ. */
static sp_RbVal fx_env_hash(void) {
  sp_StrStrHash *s = sp_env_to_h();
  SP_GC_ROOT(s);
  sp_PolyPolyHash *h = sp_PolyPolyHash_new();
  SP_GC_ROOT(h);
  for (sp_int i = 0; i < s->len; i++)
    sp_PolyPolyHash_set(h, fx_box_str_frozen(s->order[i]), fx_box_str_frozen(sp_StrStrHash_get(s, s->order[i])));
  return fx_hash_box(h);
}

/* ENV.update, merge! and replace with a Hash. replace then deletes each
   variable that the Hash does not name. */
static void fx_env_update(sp_RbVal hv, int replace) {
  sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(hv);
  SP_GC_ROOT(h);
  for (sp_int i = 0; i < SP_HLEN(h); i++)
    sp_env_aset(h->keys[h->order[i]], h->vals[h->order[i]], 1);
  if (!replace) return;
  sp_StrStrHash *s = sp_env_to_h();
  SP_GC_ROOT(s);
  for (sp_int i = 0; i < s->len; i++)
    if (!sp_PolyPolyHash_has_key(h, sp_box_str_fresh(s->order[i]))) unsetenv(s->order[i]);
}

static int fx_env_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                         sp_RbVal *out) {
  if (!fx_is_env(r)) return 0;
  if (argc == 1 && FX_IS("[]")) { *out = fx_env_get(fx_env_key(argv[0])); return 1; }
  if ((argc == 1 || argc == 2) && FX_IS("fetch")) {
    *out = fx_env_get(fx_env_key(argv[0]));
    if (out->tag != SP_TAG_NIL) return 1;
    if (blk) { *out = fx_yield(blk, 1, argv); return 1; }
    if (argc == 2) { *out = argv[1]; return 1; }
    sp_exc_stage_recv(r);
    sp_exc_stage_key(argv[0]);
    sp_raise_cls("KeyError", sp_sprintf("key not found: \"%s\"", sp_poly_to_s(argv[0])));
  }
  if (argc == 2 && (FX_IS("[]=") || FX_IS("store"))) {
    sp_env_aset(argv[0], argv[1], 1);
    *out = argv[1];
    return 1;
  }
  if (argc == 1 && (FX_IS("key?") || FX_IS("has_key?") || FX_IS("include?") || FX_IS("member?"))) {
    *out = sp_box_bool(getenv(fx_env_key(argv[0])) != NULL);
    return 1;
  }
  if (argc == 1 && FX_IS("delete")) {
    const char *k = fx_env_key(argv[0]);
    SP_GC_ROOT_STR(k);
    *out = fx_env_get(k);
    if (out->tag == SP_TAG_NIL) {
      if (blk) *out = fx_yield(blk, 1, argv);
      return 1;
    }
    unsetenv(k);
    return 1;
  }
  if (argc == 1 && !blk && fx_is_hash(argv[0]) &&
      (FX_IS("update") || FX_IS("merge!") || FX_IS("replace"))) {
    fx_env_update(argv[0], FX_IS("replace"));
    *out = r;
    return 1;
  }
  if (argc == 0 && !blk) {
    if (FX_IS("to_s")) { *out = sp_box_str_new(sp_str_dup("ENV")); return 1; }
    if (FX_IS("size") || FX_IS("length")) { *out = sp_box_int(sp_env_size()); return 1; }
    if (FX_IS("empty?")) { *out = sp_box_bool(sp_env_size() == 0); return 1; }
    if (FX_IS("clear")) { sp_env_clear(); *out = r; return 1; }
  }
  /* what an Object answers for itself */
  if (FX_IS("class") || FX_IS("is_a?") || FX_IS("kind_of?") || FX_IS("instance_of?") ||
      FX_IS("equal?") || FX_IS("object_id") || FX_IS("nil?") || FX_IS("frozen?"))
    return 0;
  sp_RbVal snap = fx_env_hash();
  SP_GC_ROOT_RBVAL(snap);
  *out = fx_send_b(snap, name, argc, argv, blk);
  /* each and its kin answer ENV itself */
  if (!strncmp(name, "each", 4) && blk) *out = r;
  return 1;
}

/* A frozen String, as the String constants of CRuby are. */
static sp_RbVal fx_frozen_cstr(const char *s) {
  sp_RbVal v = fx_new_string((const uint8_t *)s, strlen(s));
  SP_GC_ROOT_RBVAL(v);
  return fx_send(v, "freeze", 0, NULL);
}

/* The constants of the builtin classes, with the values that spinel gives
   a program ("well-known module constants" of codegen_expr.c). */
static void fx_builtin_consts(void) {
  FxClass *fl = fx_builtin("Float");
  const struct { const char *name; double v; } floats[] = {
    { "MAX", DBL_MAX }, { "MIN", DBL_MIN }, { "EPSILON", DBL_EPSILON },
    { "INFINITY", 1.0 / 0.0 }, { "NAN", 0.0 / 0.0 },
  };
  for (size_t i = 0; i < sizeof floats / sizeof floats[0]; i++)
    fx_const_set(fl, sp_sym_intern(floats[i].name), sp_box_float(floats[i].v));
  const struct { const char *name; sp_int v; } float_ints[] = {
    { "DIG", DBL_DIG }, { "MANT_DIG", DBL_MANT_DIG }, { "RADIX", FLT_RADIX },
    { "MAX_EXP", DBL_MAX_EXP }, { "MIN_EXP", DBL_MIN_EXP },
    { "MAX_10_EXP", DBL_MAX_10_EXP }, { "MIN_10_EXP", DBL_MIN_10_EXP },
  };
  for (size_t i = 0; i < sizeof float_ints / sizeof float_ints[0]; i++)
    fx_const_set(fl, sp_sym_intern(float_ints[i].name), sp_box_int(float_ints[i].v));

  fx_const_set(fx_builtin("Complex"), sp_sym_intern("I"), sp_box_complex(sp_complex_ii(0, 1)));

  FxClass *math = fx_builtin("Math");
  fx_const_set(math, sp_sym_intern("PI"), sp_box_float(M_PI));
  fx_const_set(math, sp_sym_intern("E"), sp_box_float(M_E));

  /* IO#seek whence, in IO and in File, as spinel takes them of both
     (is_io_class_name): the File of Fluxpinel is no subclass of IO */
  FxClass *file = fx_builtin("File");
  FxClass *ios[] = { fx_builtin("IO"), file };
  const char *const seeks[] = { "SEEK_SET", "SEEK_CUR", "SEEK_END" };
  for (int k = 0; k < 2; k++)
    for (int i = 0; i < 3; i++) fx_const_set(ios[k], sp_sym_intern(seeks[i]), sp_box_int(i));

  sp_RbVal sep = fx_frozen_cstr("/");
  SP_GC_ROOT_RBVAL(sep);
  fx_const_set(file, sp_sym_intern("SEPARATOR"), sep);
  fx_const_set(file, sp_sym_intern("Separator"), sep);
  fx_const_set(file, sp_sym_intern("PATH_SEPARATOR"), fx_frozen_cstr(FX_PATH_SEP_S));
  /* the null device is IO's, and File's through it; the File of Fluxpinel is
     no subclass of IO, so both are set, as the seek whences above */
  fx_const_set(ios[0], sp_sym_intern("NULL"), fx_frozen_cstr("/dev/null"));
  fx_const_set(file, sp_sym_intern("NULL"), fx_frozen_cstr("/dev/null"));
  fx_const_set(file, sp_sym_intern("ALT_SEPARATOR"), sp_box_nil());
  /* the flags of open(2) and flock(2), and the flags of File.fnmatch with
     the values of CRuby (SP_FNM_*) */
  const struct { const char *name; sp_int v; } file_ints[] = {
    { "RDONLY", O_RDONLY }, { "WRONLY", O_WRONLY }, { "RDWR", O_RDWR },
    { "CREAT", O_CREAT }, { "EXCL", O_EXCL }, { "TRUNC", O_TRUNC },
    { "APPEND", O_APPEND }, { "NONBLOCK", O_NONBLOCK }, { "NOFOLLOW", O_NOFOLLOW },
    { "NOCTTY", O_NOCTTY }, { "SYNC", O_SYNC }, { "DSYNC", O_DSYNC }, { "BINARY", 0 },
    { "SHARE_DELETE", 0 },
    { "LOCK_SH", LOCK_SH }, { "LOCK_EX", LOCK_EX }, { "LOCK_UN", LOCK_UN }, { "LOCK_NB", LOCK_NB },
    { "FNM_NOESCAPE", SP_FNM_NOESCAPE }, { "FNM_PATHNAME", SP_FNM_PATHNAME },
    { "FNM_DOTMATCH", SP_FNM_DOTMATCH }, { "FNM_CASEFOLD", SP_FNM_CASEFOLD },
    { "FNM_EXTGLOB", SP_FNM_EXTGLOB }, { "FNM_SYSCASE", 0 }, { "FNM_SHORTNAME", 0 },
  };
  FxClass *fconst = fx_builtin("File::Constants");
  fx_const_set(fconst, sp_sym_intern("NULL"), fx_frozen_cstr("/dev/null"));
  for (size_t i = 0; i < sizeof file_ints / sizeof file_ints[0]; i++)
    fx_const_set(fconst, sp_sym_intern(file_ints[i].name), sp_box_int(file_ints[i].v));

  /* the encoding bits that Regexp#options reports; re.c sets the others */
  FxClass *re = fx_builtin("Regexp");
  fx_const_set(re, sp_sym_intern("FIXEDENCODING"), sp_box_int(16));
  fx_const_set(re, sp_sym_intern("NOENCODING"), sp_box_int(32));
}

static sp_File *fx_hook_to_io(sp_RbVal v);   /* the IO methods below */

static void fx_global_init(void) {
  sp_user_to_io_hook = fx_hook_to_io;
  fx_const_set(L.object, sp_sym_intern("STDIN"), fx_io_box(sp_io_stdin()));
  fx_const_set(L.object, sp_sym_intern("STDOUT"), fx_io_box(sp_io_stdout()));
  fx_const_set(L.object, sp_sym_intern("STDERR"), fx_io_box(sp_io_stderr()));
  fx_env = fx_new_object(L.object);
  fx_const_set(L.object, sp_sym_intern("ENV"), fx_env);
  /* spinel loads the package of Set when a program names it, with no
     require (sp_require_preloaded of spinel_parse.c), and splices the
     files of its builtins directory for RbConfig and Gem, which CRuby has
     before the program (sp_splice_named_builtin) */
  fx_autoload_builtin(L.object, sp_sym_intern("Set"), "set");
  if (fx_gems && fx_did_you_mean) fx_autoload_builtin(L.object, sp_sym_intern("DidYouMean"), "did_you_mean");
  /* --disable-gems: neither is defined before the program, as in CRuby
     with no RubyGems (a require of rbconfig or rubygems defines them) */
  if (fx_gems) {
    fx_autoload_builtin(L.object, sp_sym_intern("RbConfig"), fx_dir_path(FX_BUILTINS_DIR, "/rbconfig.rb"));
    fx_autoload_builtin(L.object, sp_sym_intern("Gem"), fx_dir_path(FX_BUILTINS_DIR, "/gem.rb"));
  }
  /* ThreadGroup and ObjectSpace: files of the builtins directory that
     spinel splices when a program names them (the finalizers of
     ObjectSpace bind to the runtime with native_func) */
  fx_autoload_builtin(L.object, sp_sym_intern("ThreadGroup"), fx_dir_path(FX_BUILTINS_DIR, "/thread_group.rb"));
  fx_autoload_builtin(L.object, sp_sym_intern("ObjectSpace"), fx_dir_path(FX_BUILTINS_DIR, "/object_space.rb"));
  fx_autoload_builtin(L.object, sp_sym_intern("MonitorMixin"), fx_dir_path(FX_BUILTINS_DIR, "/monitor_mixin.rb"));
  /* Enumerator::Lazy: lib/fluxpinel/lazy.rb of Fluxpinel. spinel compiles
     a lazy chain to a loop and has no Lazy object in its runtime. */
  fx_autoload_builtin(fx_builtin("Enumerator"), sp_sym_intern("Lazy"), fx_dir_path(FX_LIB_DIR, "/fluxpinel/lazy.rb"));
  /* Enumerator::Chain: lib/fluxpinel/chain.rb of Fluxpinel. The chain of
     the runtime reads its sources to the end when it is made. */
  fx_autoload_builtin(fx_builtin("Enumerator"), sp_sym_intern("Chain"), fx_dir_path(FX_LIB_DIR, "/fluxpinel/chain.rb"));
  fx_autoload_builtin(L.object, sp_sym_intern("TracePoint"), fx_dir_path(FX_LIB_DIR, "/fluxpinel/trace_point.rb"));
  fx_autoload_builtin(L.object, sp_sym_intern("ErrorHighlight"), fx_dir_path(FX_LIB_DIR, "/error_highlight.rb"));
  /* Warning: lib/fluxpinel/warning.rb of Fluxpinel. spinel has none. */
  fx_autoload_builtin(L.object, sp_sym_intern("Warning"), fx_dir_path(FX_LIB_DIR, "/fluxpinel/warning.rb"));
  /* ARGV: the arguments after the path, as frozen Strings (CRuby 4.0) */
  sp_PolyArray *argv = sp_PolyArray_new();
  SP_GC_ROOT(argv);
  for (int i = 0; i < L.nargs; i++) {
    sp_RbVal s = fx_new_string((const uint8_t *)L.args[i], strlen(L.args[i]));
    sp_PolyArray_push(argv, fx_send(s, "freeze", 0, NULL));
  }
  fx_const_set(L.object, sp_sym_intern("ARGV"), sp_box_poly_array(argv));
  /* ARGF: the pseudo-IO over the files of ARGV (fx_argf_core); the value
     is the marker of the runtime, whose class name and inspect it answers */
  fx_const_set(L.object, sp_sym_intern("ARGF"), sp_box_obj(&sp_argf_obj, SP_BUILTIN_ARGF));
  /* the engine constants, frozen Strings with the values that spinel gives
     a program (emit_engine_const_str of codegen_expr.c), but the
     description of Fluxpinel itself */
  const char *const engine[][2] = {
    { "RUBY_VERSION", FX_RUBY_VERSION },
    { "RUBY_ENGINE", "spinel" },
    { "RUBY_ENGINE_VERSION", FX_RUBY_VERSION },
    { "RUBY_PLATFORM", SP_RUBY_ARCH "-" SP_RUBY_OS },
    { "RUBY_RELEASE_DATE", FX_RUBY_RELEASE_DATE },
    { "RUBY_REVISION", FX_RUBY_REVISION },
    { "RUBY_COPYRIGHT", FX_RUBY_COPYRIGHT },
    { "RUBY_DESCRIPTION", FX_DESCRIPTION },
  };
  /* a host build's kernel that reopens Ruby has its class already, with the entries (fx_host_init) */
  FxClass *ruby_mod = NULL;
  for (int i = 0; i < L.nbuiltins && !ruby_mod; i++)
    if (!strcmp(L.builtins[i]->name, "Ruby")) ruby_mod = L.builtins[i];
  if (!ruby_mod) ruby_mod = fx_class_new("Ruby", 1, NULL, NULL);
  fx_const_set(L.object, sp_sym_intern("Ruby"), fx_class_box(ruby_mod));
  for (size_t i = 0; i < sizeof engine / sizeof engine[0]; i++) {
    sp_RbVal val = fx_frozen_cstr(engine[i][1]);
    SP_GC_ROOT_RBVAL(val);
    fx_const_set(L.object, sp_sym_intern(engine[i][0]), val);
    fx_const_set(ruby_mod, sp_sym_intern(engine[i][0] + 5), val);
  }
  fx_const_set(L.object, sp_sym_intern("RUBY_PATCHLEVEL"), sp_box_int(0));
  fx_const_set(ruby_mod, sp_sym_intern("PATCHLEVEL"), sp_box_int(0));
  fx_builtin_consts();
  /* the modules that a nonblocking error includes, which the class table
     of the runtime does not name */
  FxClass *io = fx_builtin("IO");
  const char *const waits[] = { "WaitReadable", "WaitWritable" };
  for (int i = 0; i < 2; i++) {
    FxClass *m = fx_class_new(fx_name_dup(sp_sprintf("IO::%s", waits[i])), 1, NULL, io);
    fx_const_set(io, sp_sym_intern(waits[i]), fx_class_box(m));
  }
  /* EWOULDBLOCK is EAGAIN, so its two classes are those of EAGAIN */
  fx_const_set(io, sp_sym_intern("EWOULDBLOCKWaitReadable"), fx_class_box(fx_builtin("IO::EAGAINWaitReadable")));
  fx_const_set(io, sp_sym_intern("EWOULDBLOCKWaitWritable"), fx_class_box(fx_builtin("IO::EAGAINWaitWritable")));
  fx_const_set(io, sp_sym_intern("READABLE"), sp_box_int(1));
  fx_const_set(io, sp_sym_intern("PRIORITY"), sp_box_int(2));
  fx_const_set(io, sp_sym_intern("WRITABLE"), sp_box_int(4));
}

/* ---- IO ---- */

/* The writes of an IO that spinel emits from codegen code. */
/* The IO of an object of the program for the runtime (sp_user_to_io_hook):
   the answer of its to_io, as IO.select and the IO methods ask of a
   wrapper. NULL for an object with no to_io. */
static sp_File *fx_hook_to_io_u(sp_RbVal v) {
  if (!fx_find_method(fx_lookup_class(v), sp_sym_intern("to_io"))) return NULL;
  sp_RbVal io = fx_send(v, "to_io", 0, NULL);
  return fx_is_io(io) ? (sp_File *)io.v.p : NULL;
}

static sp_File *fx_hook_to_io(sp_RbVal v) {
  if (!fx_is_fx_object(v) || fx_is_native_obj(v)) return NULL;
  sp_File *r;
  FX_HOOKED(r = fx_hook_to_io_u(v));
  return r;
}

/* IO.select and Kernel#select(read, write = nil, error = nil, timeout =
   nil), as codegen emits the boxed form (emit_io_select): each set nil or
   an Array, the timeout nil (no limit), Float::INFINITY (no limit), or an
   interval. The interval reads through sp_io_select_interval, so a negative
   value raises ArgumentError and NaN raises RangeError. Returns
   [readers, writers, errors], or nil at the timeout. */
static sp_RbVal fx_io_select(int argc, sp_RbVal *argv) {
  sp_PolyArray *sets[3] = { NULL, NULL, NULL };
  for (int k = 0; k < 3 && k < argc; k++) {
    sp_RbVal v = argv[k];
    if (v.tag == SP_TAG_NIL) continue;
    if (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id)) sets[k] = sp_poly_to_poly_array(v);
    else sp_bm_arg_mismatch(v, "Array");
  }
  SP_GC_ROOT(sets[0]);
  SP_GC_ROOT(sets[1]);
  SP_GC_ROOT(sets[2]);
  double timeout = argc < 4 || argv[3].tag == SP_TAG_NIL ? -1.0 : fx_time_interval(argv[3], 1);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  sp_RbVal r;
  FX_UNLOCKED_ROOT(r = sp_io_select(sets[0], sets[1], sets[2], timeout), SP_GC_ROOT_RBVAL(r));
  return r;
}

/* The terminal modes of io/console, once it is required: CRuby's
   set_rawmode and set_noecho over termios(3). The options of IO#raw: min:
   and time: set VMIN and VTIME, and intr: true keeps the signal keys
   (BRKINT, ISIG and OPOST stay). A handle that is not a terminal raises the
   Errno of tcgetattr (ENOTTY), as CRuby does. Fluxpinel keeps the saved
   settings itself, on the C stack of the block form, so a raw! (which
   restores nothing) takes no slot of the runtime. */
static __attribute__((noreturn)) void fx_tty_raise(void) {
  int e = errno;
  sp_raise_cls(sp_errno_class_name(e), strerror(e));
}

/* the keywords of IO#raw and IO#raw! */
static void fx_tty_opts(sp_RbVal kw, int *min, int *time, int *intr) {
  sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(kw);
  for (sp_int i = 0; i < SP_HLEN(h); i++) {
    sp_RbVal k = h->keys[h->order[i]];
    const char *kn = k.tag == SP_TAG_SYM ? sp_sym_to_s((sp_sym)k.v.i) : "";
    sp_RbVal v = sp_PolyPolyHash_get(h, k);
    if (!strcmp(kn, "min")) *min = (int)sp_poly_arg_int_chk(v);
    else if (!strcmp(kn, "time")) *time = (int)sp_poly_arg_int_chk(v);
    else if (!strcmp(kn, "intr")) *intr = sp_poly_truthy(v);
    else sp_raise_cls("ArgumentError", sp_sprintf("unknown keyword: :%s", kn));
  }
}

/* Sets the mode kind (1 raw, 2 noecho) on fd and leaves the settings before
   it in *saved. */
#ifdef _WIN32
static void fx_tty_set(int fd, const fx_tty_state *st) {
  SetConsoleMode((void *)_get_osfhandle(fd), *st);
}

/* min: and time: have no console mode; they are read and left. intr: keeps
   Ctrl-C as a signal. */
static void fx_tty_mode(int fd, fx_tty_state *saved, int kind, sp_RbVal kw) {
  void *h = (void *)_get_osfhandle(fd);
  if (h == (void *)-1 || !GetConsoleMode(h, saved)) { errno = ENOTTY; fx_tty_raise(); }
  unsigned long m = *saved;
  if (kind == 1) {
    int min = -1, time = -1, intr = 0;
    if (kw.tag != SP_TAG_NIL) fx_tty_opts(kw, &min, &time, &intr);
    m &= ~(unsigned long)(FX_CON_LINE_INPUT | FX_CON_ECHO_INPUT);
    /* set, not kept: an outer raw (or a raw!) has cleared it */
    if (intr) m |= FX_CON_PROCESSED_INPUT;
    else m &= ~(unsigned long)FX_CON_PROCESSED_INPUT;
    m |= FX_CON_VT_INPUT;
  } else {
    m &= ~(unsigned long)FX_CON_ECHO_INPUT;
  }
  if (!SetConsoleMode(h, m)) { errno = ENOTTY; fx_tty_raise(); }
}
#else
static void fx_tty_set(int fd, const fx_tty_state *st) {
  tcsetattr(fd, TCSANOW, st);
}

static void fx_tty_mode(int fd, fx_tty_state *saved, int kind, sp_RbVal kw) {
  if (tcgetattr(fd, saved) != 0) fx_tty_raise();
  struct termios t = *saved;
  if (kind == 1) {
    int min = -1, time = -1, intr = 0;
    if (kw.tag != SP_TAG_NIL) fx_tty_opts(kw, &min, &time, &intr);
    cfmakeraw(&t);
    t.c_lflag &= ~(tcflag_t)(ECHOE | ECHOK);
    if (min >= 0) t.c_cc[VMIN] = (cc_t)min;
    if (time >= 0) t.c_cc[VTIME] = (cc_t)time;
    if (intr) {
      t.c_iflag |= BRKINT;
      t.c_lflag |= ISIG;
      t.c_oflag |= OPOST;
    }
  } else {
    t.c_lflag &= ~(tcflag_t)(ECHO | ECHOE | ECHOK | ECHONL);
  }
  if (tcsetattr(fd, TCSANOW, &t) != 0) fx_tty_raise();
}
#endif

/* The block form: the block takes the IO, and the settings come back when
   the block ends, also by a raise or a jump. Answers the value of the
   block. */
static sp_RbVal fx_tty_with(sp_RbVal r, int kind, sp_RbVal kw, const FxBlock *blk) {
  int fd = (int)sp_File_fileno((sp_File *)r.v.p);
  fx_tty_state saved;
  fx_tty_mode(fd, &saved, kind, kw);
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  SP_GC_ROOT_RBVAL(r);
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    v = fx_y1(blk, r);
    sp_exc_top--;
  } else {
    FX_TRY_LANDED(depth);
    fx_tty_set(fd, &saved);
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    fx_reraise(fx_caught());
  }
  fx_tty_set(fd, &saved);
  return v;
}

/* IO#raw(**opts) { |io| }, IO#raw!(**opts) and IO#noecho { |io| }. Answers
   1 and sets *out when it handles the call. */
static int fx_io_console(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                         sp_RbVal *out) {
  if (!fx_console_loaded || !fx_is_io(r)) return 0;
  int raw = FX_IS("raw"), bang = FX_IS("raw!");
  if (!raw && !bang && !FX_IS("noecho")) return 0;
  int kw = argc > 0 && fx_is_hash(argv[argc - 1]) && argv[argc - 1].v.p == L.kwhash;
  if (argc - kw != 0)
    sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0)", argc - kw));
  if (kw && !raw && !bang) sp_raise_cls("ArgumentError", "wrong number of arguments (given 1, expected 0)");
  sp_RbVal opts = kw ? argv[0] : sp_box_nil();
  if (bang) {
    fx_tty_state saved;
    fx_tty_mode((int)sp_File_fileno((sp_File *)r.v.p), &saved, 1, opts);
    *out = r;
    return 1;
  }
  if (!blk) sp_raise_cls("LocalJumpError", "no block given (yield)");
  *out = fx_tty_with(r, raw ? 1 : 2, opts, blk);
  return 1;
}

extern sp_File *sp_File_reopen(sp_File *f, const char *path, const char *mode);   /* lib/sp_io.c of spinel */
/* The children of IO.popen: L.popens maps each IO still open to the pid of
   its child (file.c puts a pair in). The Hash holds the IO, so a child is
   waited for when its IO closes, not before. */
static sp_RbVal fx_popen_pid(sp_RbVal io) {
  if (L.popens.tag == SP_TAG_NIL) return sp_box_nil();
  sp_PolyPolyHash *h = (sp_PolyPolyHash *)L.popens.v.p;
  return sp_PolyPolyHash_has_key(h, io) ? sp_PolyPolyHash_get(h, io) : sp_box_nil();
}

/* The close of an IO of IO.popen: the handle closes, then the child is
   waited for, which sets $?, as CRuby's does. nil. */
static sp_RbVal fx_popen_close(sp_RbVal io) {
  SP_GC_ROOT_RBVAL(io);
  sp_RbVal pid = fx_popen_pid(io);
  sp_File *f = (sp_File *)io.v.p;
  if (pid.tag == SP_TAG_INT) SP_STACK_ASK(2048);   /* (the wait below) */
  if (!sp_File_closed_p(f)) FX_UNLOCKED(sp_File_close(f));
  if (pid.tag == SP_TAG_INT) {
    sp_PolyPolyHash_delete((sp_PolyPolyHash *)L.popens.v.p, io);
    FX_UNLOCKED(sp_process_waitpid(pid.v.i));
  }
  return sp_box_nil();
}

static int fx_io_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (!fx_is_io(r)) return 0;
  sp_File *io = (sp_File *)r.v.p;
  /* the IO of an IO.popen: its child's pid, and a close that waits for the
     child; any other IO's pid and close are the runtime's (nil, and the
     IOError of a closed stream) */
  if (argc == 0 && (FX_IS("pid") || FX_IS("close")) && fx_popen_pid(r).tag == SP_TAG_INT) {
    *out = name[0] == 'p' ? fx_popen_pid(r) : fx_popen_close(r);
    return 1;
  }
  /* a File::Stat is a handle whose mode is "stat" or "lstat"; the rows of
     the table answer its readers */
  if (io->mode && (!strcmp(io->mode, "stat") || !strcmp(io->mode, "lstat"))) return 0;
  /* each_line and its kin with no block: an Enumerator over the call, as
     to_enum makes it, which keeps the arguments and the keywords for the
     block form (the prelude's). each_char and each_byte take no argument,
     which CRuby checks at the call; each_line reads its own when it runs. */
  int chars = FX_IS("each_char") || FX_IS("each_byte");
  if (chars || FX_IS("each_line") || FX_IS("each")) {
    if (chars && argc) fx_arity_error(argc, 0, 0, 0);
    sp_RbVal args[argc + 1];
    args[0] = sp_box_sym(sp_sym_intern(name));
    for (int i = 0; i < argc; i++) args[i + 1] = argv[i];
    *out = fx_to_enum(r, argc + 1, args);
    return 1;
  }
  /* accept, addr and the other methods of a socket (socket.c) */
  if (io->is_sock && fx_sock_core(io, name, argc, argv, out)) return 1;
  /* external_encoding is the row of the runtime (the generated wrapper).
     The runtime converts nothing, so internal_encoding is nil. */
  if (argc == 0 && FX_IS("internal_encoding")) { *out = sp_box_nil(); return 1; }
  /* reopen(path[, mode]): the row of the table takes an IO only, so a
     path goes to the runtime's sp_File_reopen; with no mode the handle
     keeps its own, as CRuby's does. The argument follows sp_poly_arg_path
     (a String, a to_path, else TypeError). The open of a FIFO waits for
     the other end and lets the other green threads run meanwhile, so the
     walker lock is given up for its time (FX_UNLOCKED); the handle is the
     receiver, which the caller's frame roots. */
  /* reopen(obj) where obj has to_io: the IO it gives, ahead of a path */
  if (FX_IS("reopen") && argc == 1 && !fx_is_io(argv[0]) &&
      sp_poly_truthy(fx_respond_to(argv[0], sp_box_sym(sp_sym_intern("to_io")), sp_box_bool(0)))) {
    sp_RbVal to = fx_send(argv[0], "to_io", 0, NULL);
    SP_GC_ROOT_RBVAL(to);
    /* a to_io that gives nil leaves the argument to the path branch */
    if (to.tag != SP_TAG_NIL) {
      if (!fx_is_io(to))
        sp_raise_cls("TypeError", sp_sprintf("can't convert %s to IO (%s#to_io gives %s)", fx_class_of(argv[0])->name,
                                             fx_class_of(argv[0])->name, fx_class_of(to)->name));
      *out = fx_send(r, "reopen", 1, &to);
      return 1;
    }
  }
  if (FX_IS("reopen") && (argc == 1 || argc == 2) && !fx_is_io(argv[0])) {
    const char *path = fx_path_arg(argv[0]);
    SP_GC_ROOT_STR(path);
    const char *mode = argc == 2 && argv[1].tag != SP_TAG_NIL ? sp_poly_arg_str_chk(argv[1]) : NULL;
    SP_GC_ROOT_STR(mode);
    sp_File *nf;
    FX_UNLOCKED(nf = sp_File_reopen(io, path, mode));
    *out = sp_box_nullable_obj((void *)nf, SP_BUILTIN_IO);
    return 1;
  }
  /* IO#dup and #clone: the runtime's copy of the handle (sp_File_dup, what
     IO#initialize_copy does): dup(2) of the descriptor, close-on-exec,
     with the path, the mode, the line number, the sync flag, the encoding
     and the kind of this one, a socket's too, and what stdio has read
     already given back to the descriptor first; the copy closes on its
     own. clone(freeze: true) freezes the copy. A frozen IO cannot be
     copied, by dup or by clone, as in CRuby. */
  if ((FX_IS("dup") || FX_IS("clone")) &&
      (argc == 0 || (argc == 1 && FX_IS("clone") && fx_is_hash(argv[0]) && argv[0].v.p == L.kwhash))) {
    if (io->frozen) fx_raise_frozen(r);
    int freeze = 0;
    if (argc == 1) {
      sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(argv[0]);
      sp_RbVal k = sp_box_sym(sp_sym_intern("freeze"));
      freeze = sp_PolyPolyHash_has_key(h, k) && sp_poly_truthy(sp_PolyPolyHash_get(h, k));
    }
    sp_File *nf = sp_File_dup(io, 0);
    if (freeze) nf->frozen = 1;
    *out = sp_box_obj(nf, SP_BUILTIN_IO);
    return 1;
  }
  /* freeze and frozen?: the runtime keeps the flag of a handle in the
     handle, not in the header of the collector that Object#frozen? reads */
  if (argc == 0 && FX_IS("frozen?")) { *out = sp_box_bool(io->frozen); return 1; }
  if (FX_IS("chown") && fx_is_a(r, fx_builtin("File"))) {
    if (argc != 2) fx_arity_error(argc, 2, 0, 0);
    sp_int id[2];
    for (int i = 0; i < 2; i++) id[i] = argv[i].tag == SP_TAG_NIL ? -1 : sp_poly_arg_int_chk(argv[i]);
    *out = sp_box_int(sp_File_chown(io, id[0], id[1]));
    return 1;
  }
  if (argc == 0 && FX_IS("freeze")) { sp_io_freeze(io); *out = r; return 1; }
#ifndef FX_KERNEL
  /* flock that waits: one OS thread runs every thread of a standalone
     program (Thread.new in fiber.c), so a wait inside flock(2) stops them
     all, and the thread that holds the lock among them. The call asks
     with LOCK_NB and sleeps between two asks, so the other threads run. */
  if (argc == 1 && FX_IS("flock") && fx_is_integer(argv[0])) {
    sp_int op = sp_poly_arg_int_chk(argv[0]);
    if (!(op & LOCK_NB) && (op & (LOCK_SH | LOCK_EX))) {
      for (;;) {
        sp_RbVal v;
        FX_UNLOCKED(v = sp_File_flock(io, op | LOCK_NB));
        if (sp_poly_truthy(v)) { *out = v; return 1; }
        /* a signal that came between two sleeps: its trap runs, or the
           default SIGINT raises, while the call waits */
        fx_poll();
        FX_UNLOCKED(sp_sleep(0.001));
      }
    }
  }
#endif
  /* autoclose=: whether a close or the collector closes the descriptor,
     by the truth of the value, which is the answer (autoclose? is a row of
     the generated table); a closed stream is the runtime's IOError */
  if (FX_IS("autoclose=")) {
    if (argc != 1) fx_arity_error(argc, 1, 0, 0);
    sp_File_set_autoclose(io, sp_poly_truthy(argv[0]));
    *out = argv[0];
    return 1;
  }
  /* close_on_exec=: the FD_CLOEXEC flag of the descriptor, set or cleared
     by the truth of the value, which is the answer (close_on_exec? is a
     row of the generated table); a closed stream is the runtime's IOError */
  if (FX_IS("close_on_exec=")) {
    if (argc != 1) fx_arity_error(argc, 1, 0, 0);
    sp_File_set_close_on_exec(io, sp_poly_truthy(argv[0]));
    *out = argv[0];
    return 1;
  }
  /* io/console, once it is required: winsize= (winsize is a row of the
     generated table), from the terminal (Errno::ENOTTY for a pipe or a
     file, as CRuby raises) */
  if (fx_console_loaded && argc == 1 && FX_IS("winsize=")) {
    if (!fx_is_array(argv[0]) || (sp_poly_length(argv[0]) != 2 && sp_poly_length(argv[0]) != 4))
      sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 2 or 4)",
                                               fx_is_array(argv[0]) ? (int)sp_poly_length(argv[0]) : 1));
    sp_File_set_winsize(io, sp_poly_as_int_array(argv[0]));
    *out = argv[0];
    return 1;
  }
  /* ioctl(request, arg = 0): the request on the descriptor, with an
     Integer argument as its value, or a String as the buffer the call reads
     and writes. The String comes back with the bytes of the call, grown to
     the length the request encodes plus a sentinel byte when it was
     shorter, as CRuby grows it (an 8-byte winsize buffer is 9 bytes after
     TIOCGWINSZ on macOS, 257 on Linux, whose length is 256 at least); a
     call that wrote past that length is CRuby's ArgumentError. The answer of ioctl(2); the Errno of a request the
     descriptor does not take (ENOTTY for a pipe); the runtime's IOError for
     a closed stream. A program that makes a pty its controlling terminal
     (TIOCSCTTY) needs it. */
  if (FX_IS("ioctl") && (argc == 1 || argc == 2)) {
    unsigned long req = (unsigned long)sp_poly_arg_int_chk(argv[0]);
    int fd = sp_File_fileno(io);
    long val = 0;
    char *buf = NULL;
    size_t slen = 0;
    int bin = 0;
    if (argc == 2 && argv[1].tag != SP_TAG_NIL) {
      if (fx_is_string(argv[1])) {
        const char *s = sp_poly_arg_str_chk(argv[1]);
        size_t len = sp_str_byte_len(s);
#ifdef IOCPARM_LEN
        size_t need = IOCPARM_LEN(req);
#elif defined(_IOC_SIZE)
        size_t need = _IOC_SIZE(req);   /* 0 for the old requests of Linux (TIOCGWINSZ is 0x5413): 256 at least, as CRuby takes there */
        if (need < 256) need = 256;
#else
        size_t need = 256;   /* Windows: a request does not encode its length */
#endif
        bin = sp_str_is_binary(s);
        slen = len < need + 1 ? need + 1 : len;
        buf = calloc(slen + 1, 1);
        memcpy(buf, s, len);
        buf[slen - 1] = 17;   /* the sentinel CRuby plants past the data */
      } else {
        val = (long)sp_poly_arg_int_chk(argv[1]);
      }
    }
    int rc;
    int ie = 0;
#ifdef FIONBIO
    extern void sp_io_nb_lock(void), sp_io_nb_unlock(void), sp_io_nb_flags_cleared(void);
    int nb_req = (req == (unsigned long)FIONBIO);
#endif
    FX_UNLOCKED({
#ifdef FIONBIO
      if (nb_req) sp_io_nb_lock();
#endif
      rc = buf ? ioctl(fd, req, buf) : ioctl(fd, req, val);
      ie = errno;
#ifdef FIONBIO
      if (nb_req) {
        if (rc >= 0) sp_io_nb_flags_cleared();
        sp_io_nb_unlock();
      }
#endif
    });
    errno = ie;
    if (rc < 0) {
      int e = errno;
      free(buf);
      sp_raise_cls(sp_errno_class_name(e), strerror(e));
    }
    if (buf) {
      if (buf[slen - 1] != 17) { free(buf); sp_raise_cls("ArgumentError", "return value overflowed string"); }
      buf[slen - 1] = 0;
      char *back = (char *)sp_str_from_bytes(buf, slen);
      if (bin) sp_str_mark_binary(back);
      sp_poly_str_become(argv[1], back);
      free(buf);
    }
    *out = sp_box_int(rc);
    return 1;
  }
  /* a read or a write of a socket, a pipe or a terminal parks the thread:
     the walker lock is given up for its time (FX_UNLOCKED) */
  if (FX_IS("puts")) {
    if (argc == 0) FX_UNLOCKED(sp_File_puts(io, ""));
    for (int i = 0; i < argc; i++) FX_UNLOCKED(sp_File_puts_val(io, argv[i]));
    *out = sp_box_nil();
    return 1;
  }
  if (FX_IS("print")) {
    for (int i = 0; i < argc; i++) FX_UNLOCKED(sp_File_write_poly(io, argv[i]));
    *out = sp_box_nil();
    return 1;
  }
  if (FX_IS("write")) {
    sp_int n = 0;
    for (int i = 0; i < argc; i++) FX_UNLOCKED(n += sp_File_write_poly(io, argv[i]));
    *out = sp_box_int(n);
    return 1;
  }
  if (FX_IS("<<") && argc == 1) {
    FX_UNLOCKED(sp_File_write_poly(io, argv[0]));
    *out = r;
    return 1;
  }
  /* read(length[, buffer]), gets(sep[, limit], chomp:), readline(...) and
     readlines(...): the arguments read as CRuby reads them
     (sp_io_read_splat, sp_io_line_args) */
  int kw = argc > 0 && fx_is_hash(argv[argc - 1]) && argv[argc - 1].v.p == L.kwhash;
  if (FX_IS("read") && argc >= 1 && !kw) {
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
    const char *s;
    FX_UNLOCKED_ROOT(s = sp_io_read_splat(io, a), SP_GC_ROOT_STR(s));
    *out = s ? sp_box_str_new(s) : sp_box_nil();
    return 1;
  }
  if (!kw && FX_IS("timeout=")) {
    if (argc != 1) fx_arity_error(argc, 1, 0, 0);
    SP_GC_ROOT_RBVAL(r);
    SP_GC_ROOT(io);
    sp_File_set_timeout(io, argv[0]);
    *out = r;
    return 1;
  }
  if (!kw && FX_IS("wait")) {
    SP_GC_ROOT(io);
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    int masked = argc == 2 && argv[0].tag != SP_TAG_SYM && argv[1].tag != SP_TAG_SYM;
    if (masked) {
      sp_RbVal evv = argv[0];
      if (!fx_is_integer(evv)) {
        evv = fx_try_convert_by(evv, "to_int", "Integer", fx_is_integer);
        if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
        if (evv.tag == SP_TAG_NIL)
          sp_raise_cls("TypeError", argv[0].tag == SP_TAG_NIL
            ? "no implicit conversion from nil to integer"
            : sp_sprintf("no implicit conversion of %s into Integer", sp_poly_class_name(argv[0])));
      }
      int ev = sp_int_to_cint(sp_poly_arg_int_chk(evv));
      if (ev <= 0) sp_raise_cls("ArgumentError", "Events must be positive integer!");
      SP_IO_OPEN(io);
      int buffered;
      (void)sp_io_readiness_fd(io, &buffered);
      if ((ev & 1) && buffered) {
        *out = sp_box_int(1);
        return 1;
      }
      sp_PolyArray_push(a, sp_box_int(ev));
      if (argv[1].tag != SP_TAG_NIL) {
        sp_RbVal tv = sp_box_float(fx_time_interval(argv[1], 0));
        if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
        sp_PolyArray_push(a, tv);
      } else {
        sp_PolyArray_push(a, argv[1]);
      }
    } else {
      int given = 0;
      for (int i = 0; i < argc; i++) {
        sp_RbVal v = argv[i];
        if (v.tag == SP_TAG_SYM) {
          const char *m = sp_sym_to_s((sp_sym)v.v.i);
          if (strcmp(m, "r") && strcmp(m, "read") && strcmp(m, "readable") &&
              strcmp(m, "w") && strcmp(m, "write") && strcmp(m, "writable") &&
              strcmp(m, "rw") && strcmp(m, "read_write") && strcmp(m, "readable_writable"))
            sp_raise_cls("ArgumentError", sp_sprintf("unsupported mode: %s", m));
          sp_PolyArray_push(a, v);
        } else if (!given) {
          given = 1;
          sp_RbVal tv = sp_box_float(fx_time_interval(v, 0));
          if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
          sp_PolyArray_push(a, tv);
        } else {
          sp_PolyArray_push(a, v);
        }
      }
    }
    FX_UNLOCKED_ROOT(*out = sp_io_wait_args(io, a), SP_GC_ROOT_RBVAL(*out));
    return 1;
  }
  /* wait_readable(t), wait_writable(t) and wait_priority(t), as codegen emits
     them (emit_io_wait): the IO when it is ready, nil at the timeout */
  if (!kw && argc <= 1 && (FX_IS("wait_readable") || FX_IS("wait_writable") || FX_IS("wait_priority"))) {
    SP_GC_ROOT(io);
    sp_RbVal t = argc >= 1 ? argv[0] : sp_box_nil();
    if (FX_IS("wait_writable")) {
      sp_io_check_writable(io);
      if (t.tag != SP_TAG_NIL) {
        t = sp_box_float(fx_time_interval(t, 0));
        if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
      }
      sp_File *w;
      FX_UNLOCKED_ROOT(w = sp_io_wait_writable_timeout(io, t), SP_GC_ROOT(w));
      *out = sp_box_nullable_obj(w, SP_BUILTIN_IO);
      return 1;
    }
    int ev = FX_IS("wait_priority") ? 2 : 0;
    SP_IO_OPEN(io);
    int buffered;
    (void)sp_io_readiness_fd(io, &buffered);
    if (buffered) {
      *out = sp_box_bool(1);
      return 1;
    }
    if (t.tag != SP_TAG_NIL) {
      t = sp_box_float(fx_time_interval(t, 0));
      if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
    }
    FX_UNLOCKED_ROOT(*out = sp_io_wait_timeout_value(io, t, ev, 0), SP_GC_ROOT_RBVAL(*out));
    return 1;
  }
  /* pread(len, offset), pwrite(str, offset), readpartial(n), sysread(n)
     and syswrite(str), with the checks of the runtime */
  if (!kw && FX_IS("pread") && (argc < 2 || argc > 3)) fx_arity_error(argc, 2, 1, 0);
  if (!kw && argc == 3 && FX_IS("pread") && argv[2].tag != SP_TAG_NIL) {
    /* pread(len, offset, buf): the bytes go into buf, which is the answer. At the end of the file buf is
       emptied, and a length of 0 leaves it. */
    sp_int len = sp_poly_arg_int_chk(argv[0]), off = sp_poly_arg_int_chk(argv[1]);
    sp_RbVal buf = fx_is_string(argv[2]) ? argv[2] : fx_try_convert_by(argv[2], "to_str", "String", fx_is_string);
    if (buf.tag == SP_TAG_NIL) sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into String", fx_conv_name(argv[2])));
    SP_GC_ROOT_RBVAL(buf);
    sp_str_check_mutable(sp_poly_arg_str_chk(buf));
    const char *s;
    if (len <= 0) {
      FX_UNLOCKED_ROOT(s = sp_File_pread_checked(io, len, off), SP_GC_ROOT_STR(s));
      *out = buf;
      return 1;
    }
    FX_UNLOCKED_ROOT(s = sp_File_pread_or_nil(io, len, off), SP_GC_ROOT_STR(s));
    *out = sp_poly_str_become(buf, s ? s : sp_str_empty);
    if (!s) sp_raise_cls("EOFError", "end of file reached");
    return 1;
  }
  if (!kw && (argc == 2 || argc == 3) && FX_IS("pread")) {
    sp_int len = sp_poly_arg_int_chk(argv[0]), off = sp_poly_arg_int_chk(argv[1]);
    const char *s;
    FX_UNLOCKED_ROOT(s = sp_File_pread_checked(io, len, off), SP_GC_ROOT_STR(s));
    *out = sp_box_str_new(s);
    return 1;
  }
  if (!kw && FX_IS("pos=")) {
    if (argc != 1) fx_arity_error(argc, 1, 0, 0);
    const sp_int at = sp_poly_arg_int_chk(argv[0]);
    FX_UNLOCKED(sp_File_seek(io, at, 0));
    *out = argv[0];
    return 1;
  }
  if (!kw && argc == 2 && FX_IS("pwrite")) {
    /* a String writes all of its bytes, NUL too, as IO#write does */
    int str = fx_is_string(argv[0]);
    const char *s = str ? sp_poly_arg_str_chk(argv[0]) : sp_poly_to_s(argv[0]);
    SP_GC_ROOT_STR(s);
    sp_int off = sp_poly_arg_int_chk(argv[1]), n;
    FX_UNLOCKED(n = str ? sp_File_pwrite_bin(io, s, off) : sp_File_pwrite(io, s, off));
    *out = sp_box_int(n);
    return 1;
  }
  /* read_nonblock(n, buf = nil, exception: true): the runtime function
     that the code spinel generates calls (sp_sock_read_nb), which no
     wrapper of the table names. It serves what the handle holds, else one
     read of at most n bytes with the descriptor nonblocking. With
     exception: false, :wait_readable when the read would block, and nil
     at the end of the stream; buf is emptied at the end and kept when the
     read would block, as CRuby leaves it. */
  if ((argc - kw == 1 || argc - kw == 2) && FX_IS("read_nonblock")) {
    int exc = kw ? fx_kw_exception(argv[argc - 1]) : 1;
    sp_int n = sp_poly_arg_int_chk(argv[0]);
    int into = argc - kw == 2 && argv[1].tag != SP_TAG_NIL;
    if (into) sp_str_check_mutable(sp_poly_arg_str_chk(argv[1]));
    const char *s;
    sp_bool eof = 0;
    FX_UNLOCKED_ROOT(s = sp_sock_read_nb(io, n, exc, 0, &eof), SP_GC_ROOT_STR(s));
    if (!s && !eof) { *out = sp_box_sym(sp_sym_intern("wait_readable")); return 1; }
    if (into) sp_poly_str_become(argv[1], s ? s : sp_str_empty);
    *out = !s ? sp_box_nil() : into ? argv[1] : sp_box_str_new(s);
    return 1;
  }
  /* write_nonblock(str, exception: true): one write with the descriptor
     nonblocking, by the runtime function that the code spinel generates
     calls (sp_sock_write_nb_poly): the count of bytes written, and with
     exception: false :wait_writable when the write would block. */
  if (argc - kw == 1 && FX_IS("write_nonblock")) {
    int exc = kw ? fx_kw_exception(argv[argc - 1]) : 1;
    sp_RbVal v = argv[0];
    SP_GC_ROOT_RBVAL(v);
    sp_oint n;
    FX_UNLOCKED(n = sp_sock_write_nb_poly(io, v, exc));
    *out = n.nil ? sp_box_sym(sp_sym_intern("wait_writable")) : sp_box_int(n.v);
    return 1;
  }
  if (!kw && argc == 1 && (FX_IS("readpartial") || FX_IS("sysread"))) {
    sp_int n = sp_poly_arg_int_chk(argv[0]);
    const char *s;
    FX_UNLOCKED_ROOT(s = name[0] == 'r' ? sp_File_readpartial_checked(io, n) : sp_File_sysread_checked(io, n),
                     SP_GC_ROOT_STR(s));
    *out = sp_box_str_new(s);
    return 1;
  }
  /* readpartial(n, buf) and sysread(n, buf): the bytes go into the String
     buffer, which is the answer; at EOF the buffer is emptied before the
     EOFError, as CRuby leaves it; a nil buffer reads as none */
  if (!kw && argc == 2 && (FX_IS("readpartial") || FX_IS("sysread"))) {
    if (argv[1].tag == SP_TAG_NIL) return fx_io_core(r, name, 1, argv, out);
    sp_int n = sp_poly_arg_int_chk(argv[0]);
    if (n < 0) sp_raise_cls("ArgumentError", sp_sprintf("negative length %lld given", (long long)n));
    sp_str_check_mutable(sp_poly_arg_str_chk(argv[1]));
    const char *s;
    FX_UNLOCKED_ROOT(s = sp_File_readpartial_or_nil(io, n), SP_GC_ROOT_STR(s));
    *out = sp_poly_str_become(argv[1], s ? s : sp_str_empty);
    if (!s) sp_raise_cls("EOFError", "end of file reached");
    return 1;
  }
  if (!kw && argc == 1 && FX_IS("syswrite")) {
    const char *s = sp_poly_to_s(argv[0]);
    SP_GC_ROOT_STR(s);
    sp_int n;
    FX_UNLOCKED(n = sp_File_syswrite(io, s, sp_str_byte_len(s)));
    *out = sp_box_int(n);
    return 1;
  }
  if ((FX_IS("gets") && argc >= 1) || FX_IS("readlines") || FX_IS("readline")) {
    int chomp = 0;
    if (kw) {
      sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(argv[argc - 1]);
      sp_RbVal kc = sp_box_sym(sp_sym_intern("chomp"));
      if (h->len != 1 || !sp_PolyPolyHash_has_key(h, kc)) return 0;
      chomp = sp_poly_truthy(sp_PolyPolyHash_get(h, kc));
      argc--;
    }
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
    const char *sep;
    if (FX_IS("gets")) {
      sp_oint lim = sp_io_gets_args(a, &sep);
      const char *s;
      FX_UNLOCKED_ROOT(s = sp_File_gets_limit(io, sep, lim, chomp), SP_GC_ROOT_STR(s));
      *out = s ? sp_box_str_new(s) : sp_box_nil();
      return 1;
    }
    /* readline: gets, with EOFError at the end */
    if (FX_IS("readline")) {
      sp_oint lim = sp_io_gets_args(a, &sep);
      const char *s;
      FX_UNLOCKED_ROOT(s = sp_File_readline_limit(io, sep, lim, chomp), SP_GC_ROOT_STR(s));
      *out = sp_box_str_new(s);
      return 1;
    }
    sp_int lim;
    sp_io_line_args(a, &sep, &lim, "readlines");
    SP_GC_ROOT_STR(sep);
    sp_StrArray *lines = sp_StrArray_new();
    SP_GC_ROOT(lines);
    for (const char *s;;) {
      FX_UNLOCKED_ROOT(s = sp_File_gets_sep(io, sep, lim, chomp), SP_GC_ROOT_STR(s));
      if (!s) break;
      fx_strs_push(lines, s);
    }
    *out = fx_box_poly_arr(sp_box_nullable_obj((void *)lines, SP_BUILTIN_STR_ARRAY));
    return 1;
  }
  if (FX_IS("sync=") && argc == 1) {
    sp_File_set_sync(io, sp_poly_truthy(argv[0]));
    *out = argv[0];
    return 1;
  }
  return 0;
}

/* ---- ARGF ---- */

/* The stream ARGF reads now, or none: the next file of ARGV (the constant
   of the program, which loses the name as CRuby's ARGF shifts it), or
   $stdin when ARGV was empty before any file. A file that does not open
   raises. Answers 0 at the end of every input. */
static int fx_argf_ensure(void) {
  if (fx_argf.file.tag != SP_TAG_NIL && !sp_File_closed_p((sp_File *)fx_argf.file.v.p)) return 1;
  sp_RbVal av;
  if (!fx_const_scoped(L.object, sp_sym_intern("ARGV"), &av) || !fx_is_array(av)) return 0;
  SP_GC_ROOT_RBVAL(av);
  if (sp_poly_length(av) == 0) {
    if (fx_argf.started) return 0;
    fx_argf.started = 1;
    fx_argf.file = fx_gvar_get("$stdin");
    fx_argf.name = sp_box_str_new(sp_str_dup("-"));
    return 1;
  }
  sp_RbVal fn = fx_send(av, "shift", 0, NULL);
  SP_GC_ROOT_RBVAL(fn);
  fx_argf.started = 1;
  const char *path = sp_poly_arg_str_chk(fn);
  SP_GC_ROOT_STR(path);
  fx_argf.name = sp_box_str_new(sp_str_dup(path));
  if (!strcmp(path, "-")) { fx_argf.file = fx_gvar_get("$stdin"); return 1; }
  sp_File *f;
  FX_UNLOCKED_ROOT(f = sp_File_open(path, SPL("r")), SP_GC_ROOT(f));
  fx_argf.file = sp_box_obj(f, SP_BUILTIN_IO);
  return 1;
}

/* The current file is done: closed unless it is $stdin, and ARGF moves on. */
static void fx_argf_next(void) {
  sp_File *f = (sp_File *)fx_argf.file.v.p;
  if (fx_argf.file.v.p != fx_gvar_get("$stdin").v.p && !sp_File_closed_p(f)) FX_UNLOCKED(sp_File_close(f));
  fx_argf.file = sp_box_nil();
}

/* A line of ARGF, across its files; NULL at the end of every input. */
static const char *fx_argf_gets(const char *sep, sp_int limit, int chomp) {
  for (;;) {
    if (!fx_argf_ensure()) return NULL;
    const char *s;
    FX_UNLOCKED_ROOT(s = sp_File_gets_sep((sp_File *)fx_argf.file.v.p, sep, limit, chomp), SP_GC_ROOT_STR(s));
    if (s) { sp_last_lineno = ++fx_argf.lineno; return s; }
    fx_argf_next();
  }
}

/* The methods of ARGF: the lines (gets, readline, readlines, each_line),
   read, eof?, filename and file, lineno, argv, and close and skip. */
static int fx_argf_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  if (r.tag != SP_TAG_OBJ || r.cls_id != SP_BUILTIN_ARGF) return 0;
  int kw = argc > 0 && fx_is_hash(argv[argc - 1]) && argv[argc - 1].v.p == L.kwhash;
  if (!blk && (FX_IS("gets") || FX_IS("readline") || FX_IS("readlines") || FX_IS("to_a") ||
               FX_IS("each_line") || FX_IS("each") || FX_IS("each_string"))) {
    int chomp = 0;
    if (kw) {
      chomp = sp_poly_truthy(sp_PolyPolyHash_get(sp_poly_as_poly_poly_hash(argv[argc - 1]),
                                                 sp_box_sym(sp_sym_intern("chomp"))));
      argc--;
    }
    sp_PolyArray *rest = sp_PolyArray_new();
    SP_GC_ROOT(rest);
    for (int i = 0; i < argc; i++) sp_PolyArray_push(rest, argv[i]);
    const char *sep;
    sp_int limit;
    sp_io_line_args(rest, &sep, &limit, name);
    SP_GC_ROOT_STR(sep);
    if (FX_IS("gets") || FX_IS("readline")) {
      const char *s = fx_argf_gets(sep, limit, chomp);
      if (!s && name[0] == 'r') sp_raise_cls("EOFError", "end of file reached");
      *out = s ? sp_box_str_new(s) : sp_box_nil();
      return 1;
    }
    sp_StrArray *a = sp_StrArray_new();
    SP_GC_ROOT(a);
    for (const char *s; (s = fx_argf_gets(sep, limit, chomp)) != NULL;) fx_strs_push(a, s);
    if (FX_IS("readlines") || FX_IS("to_a")) {
      *out = fx_box_poly_arr(sp_box_nullable_obj((void *)a, SP_BUILTIN_STR_ARRAY));
      return 1;
    }
    sp_RbVal items = sp_box_nullable_obj((void *)a, SP_BUILTIN_STR_ARRAY);
    SP_GC_ROOT_RBVAL(items);
    *out = sp_box_obj(sp_Enumerator_new_from_items(sp_poly_to_poly_array(items)), SP_BUILTIN_ENUMERATOR);
    return 1;
  }
  if (blk && argc == 0 && (FX_IS("each_line") || FX_IS("each") || FX_IS("each_string"))) {
    sp_PolyArray *none = sp_PolyArray_new();
    SP_GC_ROOT(none);
    const char *sep;
    sp_int limit;
    sp_io_line_args(none, &sep, &limit, name);
    SP_GC_ROOT_STR(sep);
    const char *s = NULL;
    SP_GC_ROOT_STR(s);
    while ((s = fx_argf_gets(sep, limit, 0)) != NULL) {
      fx_y1(blk, sp_box_str_new(s));
      if (L.ctl != FX_CTL_NONE) break;
    }
    *out = r;
    return 1;
  }
  if (blk || kw) return 0;
  if (FX_IS("read") && argc == 0) {
    sp_String *acc = sp_String_new("");
    SP_GC_ROOT(acc);
    while (fx_argf_ensure()) {
      const char *s;
      FX_UNLOCKED_ROOT(s = sp_File_read((sp_File *)fx_argf.file.v.p), SP_GC_ROOT_STR(s));
      if (s) sp_String_append(acc, s);
      fx_argf_next();
    }
    *out = sp_box_str_new(sp_str_dup(sp_String_cstr(acc)));
    return 1;
  }
  if ((FX_IS("eof?") || FX_IS("eof")) && argc == 0) {
    int eof = 1;
    if (fx_argf_ensure()) FX_UNLOCKED(eof = sp_File_eof_p((sp_File *)fx_argf.file.v.p));   /* a pipe waits */
    *out = sp_box_bool(eof);
    return 1;
  }
  if ((FX_IS("filename") || FX_IS("path")) && argc == 0) {
    if (fx_argf.name.tag == SP_TAG_NIL) fx_argf_ensure();
    *out = fx_argf.name.tag == SP_TAG_NIL ? sp_box_str_new(sp_str_dup("-")) : fx_argf.name;
    return 1;
  }
  if (FX_IS("file") && argc == 0) {
    fx_argf_ensure();
    *out = fx_argf.file.tag == SP_TAG_NIL ? fx_gvar_get("$stdin") : fx_argf.file;
    return 1;
  }
  if (FX_IS("lineno") && argc == 0) { *out = sp_box_int(fx_argf.lineno); return 1; }
  if (FX_IS("lineno=") && argc == 1) { sp_last_lineno = fx_argf.lineno = sp_poly_arg_int_chk(argv[0]); *out = argv[0]; return 1; }
  if (FX_IS("argv") && argc == 0) { fx_const_scoped(L.object, sp_sym_intern("ARGV"), out); return 1; }
  if ((FX_IS("to_s") || FX_IS("inspect")) && argc == 0) { *out = sp_box_str_new(sp_str_dup("ARGF")); return 1; }
  if ((FX_IS("close") || FX_IS("skip")) && argc == 0) {
    if (fx_argf.file.tag != SP_TAG_NIL) fx_argf_next();
    *out = r;
    return 1;
  }
  if (FX_IS("closed?") && argc == 0) { *out = sp_box_bool(fx_argf.file.tag == SP_TAG_NIL); return 1; }
  return 0;
}

#undef FX_IS
