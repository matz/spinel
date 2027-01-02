/* object.c -- classes, modules, objects and constants of Fluxpinel.

   A Fluxpinel class is a FxClass with an id at or above FX_CLS_BASE. Its
   instance is a FxObject on the spinel heap, boxed as SP_TAG_OBJ with
   that id. The runtime reaches Fluxpinel objects through its hooks for user
   objects (sp_obj_to_s_fn and the others), which fx_object_init sets. */

#include "fluxpinel.h"

/* The scheduler reads class ancestry while holding its own locks. These
   critical sections must not enter the walker or park a green thread. */
#ifdef SP_THREADS
#include <pthread.h>
static pthread_mutex_t fx_ancestry_mutex = PTHREAD_MUTEX_INITIALIZER;
/* A stack that runs out raises SystemStackError by a jump out of the frame
   that faulted (sp_fiber_fault_handler), which would leave the lock held for
   good. The frames under the lock are smaller than the room here, so an
   overflow comes in the call that takes it. A change that allocates asks
   fx_ancestry_room first, for the room that the allocator needs. */
static __attribute__((noinline)) SP_NO_CANARY void fx_ancestry_lock(void) {
  char room[3072];
  __asm__ volatile("" : : "r"(room) : "memory");   /* (keeps the room in the frame) */
  *(volatile char *)room = 0;   /* (its far end: a stack without the room faults here) */
  pthread_mutex_lock(&fx_ancestry_mutex);
}
static void fx_ancestry_room(void) {
  if (SP_UNLIKELY(sp_stack_headroom_low())) sp_stack_too_deep();
}
#define FX_ANCESTRY_LOCK() fx_ancestry_lock()
#define FX_ANCESTRY_UNLOCK() pthread_mutex_unlock(&fx_ancestry_mutex)
#else
#define FX_ANCESTRY_LOCK() ((void)0)
static void fx_ancestry_room(void) {}
#define FX_ANCESTRY_UNLOCK() ((void)0)
#endif

/* ---- method tables ---- */

/* The generation of the method tables and of the ancestors: each change
   of either makes it one more, and so every entry of the lookup cache
   (fx_find_method) goes stale at once. */
static unsigned fx_methods_gen = 1;

static FxMethod *fx_table_get(const FxMethodTable *t, sp_sym name) {
  for (int i = 0; i < t->n; i++)
    if (t->items[i]->name == name) return t->items[i];
  return NULL;
}

static const FxClass *fx_builtin_method_owner(const FxClass *start, sp_sym name, int is_meta);
static void fx_display_note(const FxMethod *m);
static void fx_re_note_method(const FxMethod *m);   /* re.c */
static void fx_table_put(FxMethodTable *t, FxMethod *m) {
  fx_methods_gen++;
  fx_display_note(m);
  fx_re_note_method(m);
  static sp_sym const_added = -1;
  if (const_added < 0) const_added = sp_sym_intern("const_added");
  if (m->name == const_added) fx_const_added_seen = 1;
  /* a raise looks for a set_backtrace of the program only once it has one */
  static sp_sym set_backtrace = -1;
  if (set_backtrace < 0) set_backtrace = sp_sym_intern("set_backtrace");
  if (m->name == set_backtrace) fx_set_backtrace_seen = 1;
  static sp_sym exception = -1;
  if (exception < 0) exception = sp_sym_intern("exception");
  if (m->name == exception) fx_exception_seen = 1;
  for (int i = 0; i < t->n; i++)
    if (t->items[i]->name == m->name) { t->items[i] = m; return; }
  if (t->n == t->cap) {
    t->cap = t->cap ? t->cap * 2 : 8;
    t->items = realloc(t->items, sizeof *t->items * (size_t)t->cap);
  }
  t->items[t->n++] = m;
}

/* Makes m a definition of its own for Method#==. */
static void fx_method_defn(FxMethod *m) {
  static int last;
  m->defn.id = ++last;
  m->defn.hkey = last;
}

static FxMethod *fx_method_new(FxMethodKind kind, sp_sym name, const pm_def_node_t *def,
                                   sp_sym ivar, FxClass *owner) {
  FxMethod *m = calloc(1, sizeof *m);
  *m = (FxMethod){ .name = name, .kind = kind, .def = def, .at = def ? &def->base : fx_const_here(), .ivar = ivar, .owner = owner,
                   .builtin = FX_NO_SYM, .orig = FX_NO_SYM };
  fx_method_defn(m);
  return m;
}

/* A copy of m with the visibility vis. */
static FxMethod *fx_method_copy(const FxMethod *m, int vis) {
  FxMethod *c = malloc(sizeof *c);
  *c = *m;
  c->vis = vis;
  return c;
}

/* The instance methods that are private whatever the scope says. */
static int fx_always_private(sp_sym name) {
  const char *n = sp_sym_to_s(name);
  return !strcmp(n, "initialize") || !strcmp(n, "initialize_copy") || !strcmp(n, "initialize_clone") ||
         !strcmp(n, "initialize_dup") || !strcmp(n, "respond_to_missing?");
}

/* the number of builtin classes that the program reopened with a def */
static int fx_reopened_builtins;

/* 1 after a change that can give a call of fx_fast_call (builtin.c) to a
   method of the program: a def, an undef or a remove_method of one of its
   names, and an include or a prepend. fx_fast_call then looks again. */
static int fx_fast_dirty;
static int fx_fast_name(sp_sym name);

/* the number of singleton classes of an Array, Hash or String: fx_fast_call
   leaves a value that has one to the lookup of its methods */
static int fx_fast_singletons;

/* 1 after a require of a feature of the runtime (io/console, ...): it
   gives builtin classes methods that the table of responds.c lacks */
static int fx_feature_loaded;

/* 1 after a require of ostruct: OpenStruct is a constant, as in CRuby; a
   program that defines its own OpenStruct without the require keeps it */
static int fx_ostruct_loaded;
/* require "fcntl" has run: Fcntl is a module (fx_fcntl_consts) */
static int fx_fcntl_loaded;

/* 1 after a require of io/console: IO#winsize and its kin answer */
static int fx_console_loaded;

/* The features of the runtime the program required (io/console, ...): a
   row of the generated table that a feature gives answers after its
   require only, as spinel's bop_row_fits reads sp_feature_enabled. */
static const char *fx_features[16];
static int fx_nfeatures;

static void fx_feature_add(const char *name) {
  for (int i = 0; i < fx_nfeatures; i++) if (!strcmp(fx_features[i], name)) return;
  if (fx_nfeatures < (int)(sizeof fx_features / sizeof fx_features[0])) fx_features[fx_nfeatures++] = strdup(name);
}

static int fx_feature_required(const char *name) {
  for (int i = 0; i < fx_nfeatures; i++) if (!strcmp(fx_features[i], name)) return 1;
  return 0;
}

static int fx_singleton_owner(const FxClass *c, sp_RbVal *out);

static __attribute__((noreturn)) void fx_raise_frozen(sp_RbVal self);
static void fx_define_method(FxClass *c, FxMethod *m, int singleton) {
  if (c->frozen) fx_raise_frozen(fx_class_box(c));
  if (!singleton && fx_always_private(m->name)) m->vis = FX_VIS_PRIVATE;
  m->single = singleton != 0;
  fx_table_put(singleton ? &c->smethods : &c->methods, m);
  if (!singleton && c->cls_id < 0 && c != L.object) fx_reopened_builtins++;
  if (!singleton && fx_fast_name(m->name)) fx_fast_dirty = 1;
  /* the hook of the class: singleton_method_added for a singleton method of an
     object or a class, else method_added(name) on the class or module */
  if (!singleton) {
    sp_RbVal owner;
    if (fx_singleton_owner(c, &owner)) {
      SP_GC_ROOT_RBVAL(owner);
      FxMethod *hook = fx_find_method(fx_lookup_class(owner), sp_sym_intern("singleton_method_added"));
      if (hook) {
        sp_RbVal arg = sp_box_sym(m->name);
        fx_invoke(hook, owner, 1, &arg);
      }
    } else {
      FxMethod *hook = fx_find_smethod(c, sp_sym_intern("method_added"));
      if (hook) {
        sp_RbVal arg = sp_box_sym(m->name);
        fx_invoke(hook, fx_class_box(c), 1, &arg);
      }
    }
  } else {
    FxMethod *hook = fx_find_smethod(c, sp_sym_intern("singleton_method_added"));
    if (hook) {
      sp_RbVal arg = sp_box_sym(m->name);
      fx_invoke(hook, fx_class_box(c), 1, &arg);
    }
  }
}

static int fx_no_builtin_method(const FxClass *k, const char *name);
static int fx_row_singleton(const char *cls, const char *name);
static int fx_row_direct_singleton(const char *cls, const char *name);
static int fx_row_own_singleton(const char *cls, const char *name);
static int fx_row_method(const char *cls, const char *name);
static int fx_kernel_private(const char *name);
static int fx_object_method_name(const char *name);

/* alias and alias_method: a copy of the method from under the name to. A
   builtin method has no entry to copy: the alias is an entry that calls
   the builtin method by its name (FX_M_BUILTIN), private when Kernel
   keeps it private. */
static int fx_builtin_module_has(const FxClass *k, sp_sym name);
static int fx_builtin_module_private(const FxClass *k, sp_sym name);
static FxEntry *fx_entry_up(const FxEntry *e);
static FxClass *fx_builtin(const char *name);

/* Whether mod is among the ancestors of k, and not only by a bare entry. */
static int fx_class_includes_mod(const FxClass *k, const FxClass *mod) {
  for (const FxEntry *e = k->chain; e; e = fx_entry_up(e))
    if (e->mod == mod && !e->bare) return 1;
  return 0;
}

/* The to_h that a builtin entry of name in k answers, as data_to_h records
   it: Enumerable's when k is a Data that includes Enumerable now, Data's
   when it does not yet; 0 for any other method. */
static unsigned char fx_data_to_h_choice(const FxClass *k, int singleton, const char *name) {
  const FxClass *rk = singleton ? NULL : fx_record_of(k);
  if (!rk || rk->record != FX_REC_DATA || strcmp(name, "to_h")) return 0;
  return fx_class_includes_mod(k, fx_builtin("Enumerable")) ? FX_DATA_TO_H_ENUM : FX_DATA_TO_H_DATA;
}

static void fx_alias(FxClass *k, int singleton, sp_sym to, sp_sym from) {
  if (to != from) fx_redefines_compiled(k, singleton, to, fx_const_here(), FX_OVER_ALL);
  FxMethod *m = singleton ? fx_find_smethod(k, from) : fx_find_method(k, from);
  FxMethod *c;
  if (m) {
    c = fx_method_copy(m, m->vis);
    /* A visibility change gives a builtin an entry under its own name. The
       alias keeps the to_h of a Data as it is now, as below. */
    if (c->kind == FX_M_BUILTIN && c->builtin == FX_NO_SYM) {
      c->builtin = from;
      c->data_to_h = fx_data_to_h_choice(k, singleton, sp_sym_to_s(from));
    }
    /* as in CRuby, an alias of a method that comes from a module is not ==
       to it when another class makes the alias */
    if (m->owner->is_module && m->owner != k) fx_method_defn(c);
  } else {
    const char *n = sp_sym_to_s(from);
    if (!singleton && fx_no_builtin_method(k, n))
      sp_raise_cls("NameError", sp_sprintf("undefined method '%s' for %s '%s'", n,
                                           k->is_module ? "module" : "class", k->name));
    c = fx_method_new(FX_M_BUILTIN, to, NULL, 0, k);
    c->builtin = from;
    /* (a module function of Kernel, on Kernel itself, is public) */
    c->vis = fx_kernel_private(n) && !(singleton && k->cls_id < 0 && fx_row_singleton(k->name, n)) ? FX_VIS_PRIVATE : FX_VIS_PUBLIC;
    /* select of Enumerable, which the class includes, is before the
       private one of Kernel */
    for (const FxEntry *e = singleton ? NULL : k->chain; e && c->vis == FX_VIS_PRIVATE; e = fx_entry_up(e))
      if (!e->bare && fx_builtin_module_has(e->mod, from)) c->vis = FX_VIS_PUBLIC;
    /* to_h of a Data answers Enumerable's when the class includes Enumerable
       now, and Data's when it did not include it yet; the alias keeps that */
    c->data_to_h = fx_data_to_h_choice(k, singleton, n);
  }
  c->name = to;
  c->orig = m && m->orig != FX_NO_SYM ? m->orig : from;
  c->home = c->owner != k ? k : NULL;
  c->home_single = singleton != 0;
  /* the alias is at the entry of the method it copies: a method of a
     module that extends itself is not a class method */
  int single = m ? m->single : singleton != 0;
  fx_define_method(k, c, singleton);
  c->single = single;
}

/* The private hooks of Class and Module that do nothing by default, on the
   class or module k. inherited is a hook of Class, which a module does not
   have. const_added has a lookup of its own (fx_const_added_hook). */
static int fx_class_hook_name(const FxClass *k, const char *name) {
  static const char *const names[] = { "included", "extended", "prepended", "method_added", "method_removed",
                                       "method_undefined", NULL };
  if (!strcmp(name, "inherited")) return !k->is_module;
  for (int i = 0; names[i]; i++) if (!strcmp(name, names[i])) return 1;
  return 0;
}

/* Generated singleton APIs of a Struct.new / Data.define record class. */
static int fx_record_smethod_name(int record, const char *s) {
  if (!record) return 0;
  if (!strcmp(s, "new") || !strcmp(s, "[]") || !strcmp(s, "members") || !strcmp(s, "inspect")) return 1;
  return record == FX_REC_STRUCT && !strcmp(s, "keyword_init?");
}

static int fx_builtin_anc_has(const FxClass *k, sp_sym name);
static int fx_undef_in(const FxClass *k, sp_sym name, int singleton);
static int fx_record_smethod_defined(const FxClass *k, sp_sym name, int inherit);
static int fx_basic_private(const char *name);
/* Whether CRuby has a builtin method of the name for the class or module k itself. */
static int fx_builtin_smethod(const FxClass *k, const char *name) {
  const sp_sym s = sp_sym_intern(name);
  if (fx_record_smethod_defined(k, s, 1)) return 1;
  while (k && k->cls_id >= FX_CLS_BASE && !k->is_module) k = k->super;
  if (!k) k = L.object;
  if (fx_row_own_singleton(k->name, name)) return 1;   /* (ahead of Class and Module: Struct.new) */
  if (fx_undef_in(fx_builtin("Module"), s, 0) || (!k->is_module && fx_undef_in(fx_builtin("Class"), s, 0))) return 0;
  /* (Class undefines what is for a module alone, and some classes have no new or allocate) */
  static const char *const of_module[] = { "refine", "module_function", "append_features", "prepend_features", "extend_object", NULL };
  for (int i = 0; !k->is_module && of_module[i]; i++) if (!strcmp(name, of_module[i])) return 0;
  /* (private ones, which no program calls) */
  static const char *const hidden[][2] = { { "ObjectSpace", "count_objects" }, { "ObjectSpace", "garbage_collect" },
                                            { "ObjectSpace", "_id2ref" }, { "Random", "state" }, { "Random", "left" },
                                            { "Rational", "convert" }, { "Complex", "convert" }, { "Time", "_load" } };
  for (size_t i = 0; i < sizeof hidden / sizeof hidden[0]; i++)
    if (!strcmp(k->name, hidden[i][0]) && !strcmp(name, hidden[i][1])) return 1;
  if (k && k->cls_id >= FX_CLS_BASE) return fx_row_method("Module", name);
  if (k && (!strcmp(name, "new") || !strcmp(name, "allocate"))) {
    static const char *const no_allocate[] = { "Module", "Rational", "Complex", NULL };
    for (int i = 0; name[0] == 'a' && no_allocate[i]; i++) if (!strcmp(k->name, no_allocate[i])) return 0;
    if (!fx_rs_responds(fx_class_box(k), name)) return 0;
  }
  return fx_row_singleton(k ? k->name : "Object", name);
}

/* undef and undef_method: an entry that stops the lookup of name at k, so
   the method of a superclass or a builtin method is no longer there.
   NameError when k has no such method to undefine. */
static void fx_undef(FxClass *k, int singleton, sp_sym name) {
  FxMethod *m = singleton ? fx_find_smethod(k, name) : fx_find_method(k, name);
  const char *n = sp_sym_to_s(name);
  /* (every class and module has Module#const_added as a singleton method,
     unless Class or Module undefines it) */
  int hidden = 0;
  if (!m && singleton && !strcmp(n, "const_added")) fx_const_added_hook(k, &hidden);
  /* a module has no Object among its ancestors, so only its own ancestors answer for a name */
  /* a name that the module or an ancestor already undefines is missing too, as CRuby finds the undef entry */
  const int missing = k->is_module && !singleton ? !m && (fx_undef_in(k, name, 0) || !fx_builtin_anc_has(k, name))
                    : !m && (fx_undef_in(k, name, singleton) ||
                             ((singleton ? hidden || (strcmp(n, "const_added") && !fx_builtin_smethod(k, n)) : fx_no_builtin_method(k, n)) && !fx_object_method_name(n) && !fx_kernel_private(n)));
  if (missing)
    sp_raise_cls("NameError", sp_sprintf("undefined method '%s' for %s '%s'", n,
                                         k->is_module && !singleton ? "module" : "class", k->name));
  fx_redefines_compiled(k, singleton, name, fx_const_here(), FX_OVER_ALL);
  fx_table_put(singleton ? &k->smethods : &k->methods, fx_method_new(FX_M_UNDEF, name, NULL, 0, k));
  L.nundefs++;
  if (!singleton && fx_fast_name(name)) fx_fast_dirty = 1;
  if (!singleton) {
    sp_RbVal owner;
    if (fx_singleton_owner(k, &owner)) {
      SP_GC_ROOT_RBVAL(owner);
      FxMethod *hook = fx_find_method(fx_lookup_class(owner), sp_sym_intern("singleton_method_undefined"));
      if (hook) {
        sp_RbVal arg = sp_box_sym(name);
        fx_invoke(hook, owner, 1, &arg);
      }
    }
  }
}

/* remove_method: the entry of name leaves the table of k itself, and the
   lookup goes on to the superclasses. NameError when k has no entry. */
static void fx_remove_method(FxClass *k, int singleton, sp_sym name) {
  fx_redefines_compiled(k, singleton, name, fx_const_here(), FX_OVER_OWN);
  FxMethodTable *t = singleton ? &k->smethods : &k->methods;
  int i = 0;
  while (i < t->n && (t->items[i]->name != name || t->items[i]->kind == FX_M_UNDEF)) i++;
  /* A private function of Kernel has no entry until the program
     replaces it. Removing the replacement also hides the builtin.
     The module function remains available. */
  if (!singleton && k == fx_builtin("Kernel") && fx_kernel_private(sp_sym_to_s(name)) &&
      (i < t->n || !fx_undef_in(k, name, 0))) {
    fx_undef(k, 0, name);
    return;
  }
  if (i == t->n)
    sp_raise_cls("NameError", sp_sprintf("method '%s' not defined in %s", sp_sym_to_s(name), k->name));
  for (; i + 1 < t->n; i++) t->items[i] = t->items[i + 1];
  t->n--;
  fx_methods_gen++;
  if (!singleton && fx_fast_name(name)) fx_fast_dirty = 1;
}

/* Whether an undef hides name from recv: the lookup found no method of
   the program, and a class on the way has the undef entry, so the builtin
   method of the name must not answer either. */
static int fx_builtin_module_has(const FxClass *k, sp_sym name);
/* Set when a class, a module or an object takes Math in (include Math,
   extend Math): a call of a function of Math with self as the receiver
   looks for it then (fx_math_self). */
static int fx_math_mixed;
static FxClass *fx_meta_of(FxClass *k);
static FxEntry *fx_entry_up(const FxEntry *e);
static const FxMethodTable *fx_entry_table(const FxEntry *e);
static int fx_entry_meta(const FxEntry *e);
static int fx_record_smethod_has(const FxClass *mod, sp_sym name) {
  const FxClass *att = mod->attached;
  return att && fx_record_smethod_name(att->record, sp_sym_to_s(name));
}

/* Follow class method tables until an existing singleton class supplies
   the rest of the chain, including extended modules. */
typedef struct {
  const FxClass *next;          /* the class that comes next, while no singleton class was met */
  const FxEntry *e;             /* then the entry of this place */
  const FxMethodTable *table;   /* the methods of this place */
  const FxClass *own;           /* the class whose class methods they are, or NULL */
  const FxClass *mod;           /* else the module (or the Module subclass) that has them */
} FxClassWalk;

static int fx_class_walk(FxClassWalk *w) {
  const FxClass *c = w->next;
  if (c && !c->meta && !c->mod_class) {
    w->next = c->super;
    w->table = &c->smethods;
    w->own = c;
    w->mod = NULL;
    return 1;
  }
  if (c) {
    w->next = NULL;
    w->e = fx_meta_of((FxClass *)c)->chain;
  } else if (w->e) w->e = fx_entry_up(w->e);
  while (w->e && w->e->bare) w->e = fx_entry_up(w->e);
  if (!w->e || !fx_entry_meta(w->e)) return 0;
  w->table = fx_entry_table(w->e);
  w->own = w->e->mod->attached;
  w->mod = w->own ? NULL : w->e->mod;
  return 1;
}

/* Whether k's singleton chain resolves name to a generated record singleton
   method before a user definition, undef, or builtin module method.
   When inherit is 0, checks k's own singleton class alone. */
static int fx_record_smethod_defined(const FxClass *k, sp_sym name, int inherit) {
  if (!k) return 0;
  if (!inherit)
    return fx_record_smethod_name(k->record, sp_sym_to_s(name)) && !fx_table_get(&k->smethods, name);
  const FxClass *rk = fx_record_of(k);
  if (!rk || !fx_record_smethod_name(rk->record, sp_sym_to_s(name))) return 0;
  for (FxClassWalk w = { .next = k }; fx_class_walk(&w);) {
    if (fx_table_get(w.table, name)) return 0;
    if (w.own ? fx_record_smethod_name(w.own->record, sp_sym_to_s(name)) : fx_builtin_module_has(w.mod, name))
      return w.own != NULL;
  }
  return 0;
}

static int fx_builtin_entry_has(const FxClass *mod, sp_sym name);
static int fx_undef_in(const FxClass *k, sp_sym name, int singleton) {
  if (!L.nundefs) return 0;
  if (singleton) {
    /* as fx_find_smethod: an undef in a module that a class extends is one of the places */
    for (FxClassWalk w = { .next = k }; fx_class_walk(&w);) {
      const FxMethod *m = fx_table_get(w.table, name);
      if (m) return m->kind == FX_M_UNDEF;
      if (w.own ? fx_record_smethod_name(w.own->record, sp_sym_to_s(name))
                : w.mod->is_module && fx_builtin_entry_has(w.mod, name)) return 0;
    }
    return 0;
  }
  for (const FxEntry *e = fx_anc_first(k); e; e = fx_anc_next(e)) {
    const FxMethod *m = fx_table_get(&e->mod->methods, name);
    if (m) return m->kind == FX_M_UNDEF;
    /* a builtin definition ahead of an undef entry answers for the name */
    if (fx_builtin_entry_has(e->mod, name)) return 0;
  }
  return 0;
}

/* Whether a builtin module among the ancestors of k has name. */
static int fx_builtin_anc_has(const FxClass *k, sp_sym name) {
  for (const FxEntry *e = fx_anc_first(k); e; e = fx_anc_next(e))
    if (e->mod->is_module && fx_builtin_entry_has(e->mod, name)) return 1;
  return 0;
}

static int fx_undef_hides(sp_RbVal recv, sp_sym name) {
  if (!L.nundefs) return 0;
  if (recv.tag == SP_TAG_CLASS) {
    FxClass *k = fx_class_value(recv);
    return k && fx_undef_in(k, name, 1);
  }
  return fx_undef_in(fx_lookup_class(recv), name, 0);
}

static const char *fx_name_arg(sp_RbVal v);
/* The method name an argument of alias_method and its kin gives. */
static sp_sym fx_method_name_arg(sp_RbVal v, const char *name) {
  (void)name;
  return v.tag == SP_TAG_SYM ? (sp_sym)v.v.i : sp_sym_intern(fx_name_arg(v));
}

/* ---- classes ---- */

static void fx_push_class(FxClass ***arr, int *n, int *cap, FxClass *c) {
  fx_methods_gen++;   /* an include or an extend changes the ancestors */
  if (*n == *cap) fx_ancestry_room();
  FX_ANCESTRY_LOCK();
  if (*n == *cap) {
    *cap = *cap ? *cap * 2 : 8;
    *arr = realloc(*arr, sizeof **arr * (size_t)*cap);
  }
  (*arr)[(*n)++] = c;
  FX_ANCESTRY_UNLOCK();
}

static const char *fx_name_dup(const char *s);
/* A super call can be the first use of the singleton class. Keep the
   name allocation outside the GC while the caller holds arguments. */
static const char *fx_meta_name(const char *s) {
  size_t n = strlen(s) + sizeof "#<Class:>";
  char *m = malloc(n + 1);
  if (!m) sp_oom_die();
  m[0] = (char)SP_STR_MARKER_STATIC;
  snprintf(m + 1, n, "#<Class:%s>", s);
  return m + 1;
}
static void fx_class_set_name(FxClass *c, const char *name) {
  const char *old = c->name;
  if (old && old != name) fx_ancestry_room();
  /* a singleton class made before the name names the class by it now, as
     CRuby's #<Class:B> does (first, as what can raise comes before the
     change of c) */
  if (c->meta && c->meta != c && c->meta->name && old && old != name && strncmp(c->meta->name, "#<Class:", 8) == 0) {
    size_t n = strlen(old);
    const char *mn = c->meta->name + 8;
    if (strncmp(mn, old, n) == 0 && mn[n] == '>' && mn[n + 1] == 0)
      fx_class_set_name(c->meta, fx_meta_name(name));
  }
  FX_ANCESTRY_LOCK();
  if (c->name && c->name != name) {
    const char **on = realloc(c->old_names, sizeof *on * (size_t)(c->nold_names + 1));
    if (on) {
      on[c->nold_names] = c->name;
      c->old_names = on;
      c->nold_names++;
    }
  }
  c->name = name;
  FX_ANCESTRY_UNLOCK();
}

static void fx_class_set_super(FxClass *c, FxClass *super) {
  FX_ANCESTRY_LOCK();
  c->super = super;
  if (super && super->native) {
    c->native = 1;
    c->native_sub = super->native_sub;
  }
  FX_ANCESTRY_UNLOCK();
}

/* A copy of the class name s for the life of the program. The runtime gets
   the name of a class (sp_class_name_fn) and reads it as a String, with
   the marker byte before its first character. The copy has the marker of a
   literal (0xff: no header, never freed). A strdup has a byte of the
   allocator there, which another allocator than glibc's fills with the
   bytes of another block. */
static const char *fx_name_dup(const char *s) {
  size_t n = strlen(s);
  char *m = malloc(n + 2);
  m[0] = (char)SP_STR_MARKER_STATIC;
  memcpy(m + 1, s, n + 1);
  return m + 1;
}

static FxEntry *fx_entry_new(FxClass *mod, FxClass *holder) {
  FxEntry *e = calloc(1, sizeof *e);
  e->mod = mod;
  e->holder = holder;
  e->origin = e;
  e->born = fx_methods_gen;
  return e;
}

static FxClass *fx_class_alloc(sp_int cls_id, const char *name, int is_module,
                                   FxClass *super, FxClass *lexical) {
  FxClass *c = calloc(1, sizeof *c);
  c->ivar_obj = sp_box_nil();
  c->cls_id = cls_id;
  c->inst_id = cls_id;
  c->name = name;
  c->is_module = is_module;
  c->super = super;
  c->lexical = lexical;
  if (super && super->native) {
    c->native = 1;
    c->native_sub = super->native_sub;
  }
  c->chain = fx_entry_new(c, c);
  /* (here, as fx_class_key is read under the lock of the ancestry) */
  if (cls_id >= FX_CLS_BASE) {
    char *k = c->mask_key;
    *k++ = 1;
    for (uintptr_t p = (uintptr_t)c; p; p >>= 4) *k++ = "0123456789abcdef"[p & 15];
  }
  return c;
}

/* The entry after e in the ancestors: the next one of its holder, then the
   first one of the superclass of the holder. */
static FxEntry *fx_entry_up(const FxEntry *e) {
  if (e->next) return e->next;
  return e->holder->super ? e->holder->super->chain : NULL;
}

/* The ancestors of a class, in method lookup order: the entries of the
   class, then those of its superclass. An include and a prepend put the
   entries in their order (fx_entries_add). A bare entry is not an
   ancestor. fx_anc_first gives the first ancestor of c and fx_anc_next
   the one after e; e->mod is the class or module. */
static const FxEntry *fx_anc_from(const FxEntry *e) {
  while (e && e->origin != e) e = fx_entry_up(e);
  return e;
}
static const FxEntry *fx_anc_first(const FxClass *c) { return fx_anc_from(c->chain); }
static const FxEntry *fx_anc_next(const FxEntry *e) { return fx_anc_from(fx_entry_up(e)); }

/* Whether e is a copy: an entry of a module in the list of a class that
   has it, or the origin of a class. The first entry of a class or of a
   module is the class or the module itself. */
static int fx_entry_copy(const FxEntry *e) {
  return e != e->mod->chain;
}

static void fx_entry_use(FxClass *m, FxEntry *e) {
  if (m->nuses == m->uses_cap) {
    m->uses_cap = m->uses_cap ? m->uses_cap * 2 : 4;
    m->uses = realloc(m->uses, sizeof *m->uses * (size_t)m->uses_cap);
  }
  m->uses[m->nuses++] = e;
}

/* Whether the entries of the module have the class or module of klass with
   its methods: the include or the prepend would make a cycle. */
static int fx_entry_cyclic(const FxEntry *klass, const FxClass *module) {
  for (const FxEntry *x = module->chain; x; x = x->next)
    if (x->mod == klass->mod && !x->bare) return 1;
  return 0;
}

/* The entries of the module go into the list of klass, after the entry c:
   a copy of each one, in their order. klass is a class or a module, or a
   copy of a module in another list (an include into the module after the
   list took it). The rule is that of CRuby (do_include_modules_at of
   class.c), so the order of the ancestors is the same:

   - With search_super (an include), a module that is in the ancestors of
     klass already has no second copy. When its copy is in the list of
     klass and after c, the next copy goes after it, which keeps the
     order of the module.
   - Without (a prepend), the check is on the entries before the origin
     of klass alone: a module that klass includes can be prepended too.

   Answers -1 for a cycle, when check_cyclic asks. */
static int fx_entries_add(FxEntry *klass, FxEntry *c, FxClass *module, int search_super, int check_cyclic) {
  FxEntry *klass_origin = klass->origin;
  if (check_cyclic && fx_entry_cyclic(klass, module)) return -1;
  if (module->cls_id < 0 && !strcmp(module->name, "Math")) fx_math_mixed = 1;
  /* the bare copies whose origin is not copied yet, each with the entry of
     the module that is its origin */
  int nbare = 0, nheads = 0;
  for (const FxEntry *x = module->chain; x; x = x->next) nbare += x->bare;
  /* (on the heap: the caller holds the lock of the ancestry) */
  FxEntry **heads = nbare ? malloc(sizeof *heads * (size_t)nbare) : NULL;
  const FxEntry **origins = nbare ? malloc(sizeof *origins * (size_t)nbare) : NULL;
  if (nbare && (!heads || !origins)) sp_oom_die();
  for (const FxEntry *x = module->chain; x; x = x->next) {
    int c_seen = klass == c, superclass_seen = 0, skip = 0;
    if (klass_origin != c || search_super) {
      for (FxEntry *p = fx_entry_up(klass); p; p = fx_entry_up(p)) {
        if (klass_origin == p && !search_super) break;
        if (c == p) c_seen = 1;
        if (fx_entry_copy(p)) {
          if (p->mod == x->mod && p->bare == x->bare) {
            if (!superclass_seen && c_seen) c = p;   /* the next copy goes after this one */
            skip = 1;
            break;
          }
        } else if (!p->mod->is_module) {
          superclass_seen = 1;
        }
      }
    }
    if (skip) continue;
    FxEntry *n = fx_entry_new(x->mod, c->holder);
    n->bare = x->bare;
    n->next = c->next;
    c->next = n;
    c = n;
    if (x != x->origin) {
      heads[nheads] = n;
      origins[nheads++] = x->origin;
    } else if (nheads && origins[nheads - 1] == x) {
      heads[--nheads]->origin = n;
      n->is_origin = 1;
    }
    fx_entry_use(x->mod, n);
  }
  free(heads);
  free(origins);
  return 1;
}

/* k includes the module m. A module k is in the lists of the classes that
   have it: each of its entries there takes m too, unless m is in the
   ancestors after that entry already. The newest entry is first, as in
   CRuby: an entry in the list of a superclass takes m before the one of a
   subclass looks for m after itself. */
static void fx_include_module(FxClass *k, FxClass *m) {
  if (fx_entry_cyclic(k->chain, m)) sp_raise_cls("ArgumentError", "cyclic include detected");
  fx_methods_gen++;   /* the new entries are after each lookup so far */
  fx_ancestry_room();
  FX_ANCESTRY_LOCK();
  fx_entries_add(k->chain, k->chain->origin, m, 1, 0);
  for (int i = (k->is_module ? k->nuses : 0) - 1; i >= 0; i--) {
    FxEntry *u = k->uses[i];
    int have = 0;
    for (const FxEntry *w = u; w; w = fx_entry_up(w)) have |= fx_entry_copy(w) && w->mod == m;
    if (!have) fx_entries_add(u, u->origin, m, 1, 1);
  }
  FX_ANCESTRY_UNLOCK();
}

/* The class or module k gets an entry for its methods after its first
   entry, which becomes bare: the modules that k prepends go between the
   two. Answers 1 when k had none. */
static int fx_entry_ensure_origin(FxClass *k) {
  FxEntry *head = k->chain;
  if (head->origin != head) return 0;
  FxEntry *o = fx_entry_new(k, k);
  o->is_origin = 1;
  o->next = head->next;
  head->next = o;
  head->origin = o;
  head->bare = 1;
  return 1;
}

/* k prepends the module m. Each entry of a module k in another list takes
   m too, before the methods of k there: an entry from before the first
   prepend gets an origin of its own first. */
static void fx_prepend_module(FxClass *k, FxClass *m) {
  if (fx_entry_cyclic(k->chain, m)) sp_raise_cls("ArgumentError", "cyclic prepend detected");
  fx_methods_gen++;   /* the new entries are after each lookup so far */
  fx_ancestry_room();
  FX_ANCESTRY_LOCK();
  int had_no_origin = fx_entry_ensure_origin(k);
  fx_entries_add(k->chain, k->chain, m, 0, 0);
  for (int i = (k->is_module ? k->nuses : 0) - 1; i >= 0; i--) {
    FxEntry *u = k->uses[i];
    if (u->is_origin) continue;
    if (had_no_origin && !u->bare) {
      FxEntry *o = fx_entry_new(k, u->holder);
      o->is_origin = 1;
      o->next = u->next;
      u->next = o;
      u->origin = o;
      u->bare = 1;
      fx_entry_use(k, o);
    }
    fx_entries_add(u, u, m, 0, 1);
  }
  FX_ANCESTRY_UNLOCK();
}

/* The inclusion of the module m into into (kind 'i') or its prepend ('p'), by
   a call on recv. A module in a builtin class reopens it, as a def does. */
static __attribute__((noreturn)) void fx_raise_frozen(sp_RbVal self);
static void fx_add_module(FxClass *into, FxClass *m, char kind, const FxClass *recv) {
  if (into->frozen) fx_raise_frozen(fx_class_box(into));
  fx_mixes_compiled(into, m, fx_const_here(), kind == 'p' ? FX_OVER_ALL : FX_OVER_BEHIND);
  if (kind == 'p') fx_prepend_module(into, m);
  else fx_include_module(into, m);
  if (recv->cls_id < 0 && recv != L.object) fx_reopened_builtins++;
  fx_fast_dirty = 1;
}

/* The builtin hierarchy that Fluxpinel knows: superclass and mixins. A builtin
   class with no row is a class under Object. */
static const struct {
  const char *name, *super, *mixin;
  int is_module;
} fx_builtin_tree[] = {
  { "BasicObject", NULL, NULL, 0 },
  { "Object", "BasicObject", "Kernel", 0 },
  { "Kernel", NULL, NULL, 1 },
  { "Comparable", NULL, NULL, 1 },
  { "Enumerable", NULL, NULL, 1 },
  { "Math", NULL, NULL, 1 },
  { "Signal", NULL, NULL, 1 },
  { "Module", "Object", NULL, 0 },
  { "Class", "Module", NULL, 0 },
  { "Numeric", "Object", "Comparable", 0 },
  { "Integer", "Numeric", NULL, 0 },
  { "Float", "Numeric", NULL, 0 },
  { "Rational", "Numeric", NULL, 0 },
  { "Complex", "Numeric", NULL, 0 },
  { "String", "Object", "Comparable", 0 },
  { "Symbol", "Object", "Comparable", 0 },
  { "Array", "Object", "Enumerable", 0 },
  { "Hash", "Object", "Enumerable", 0 },
  { "Range", "Object", "Enumerable", 0 },
  { "Struct", "Object", "Enumerable", 0 },
  { "Time", "Object", "Comparable", 0 },
  { "Enumerator", "Object", "Enumerable", 0 },
  /* the IO family, as CRuby has it: File and the sockets descend from IO,
     which is Enumerable */
  { "IO", "Object", "Enumerable", 0 },
  { "File", "IO", NULL, 0 },
  { "File::Stat", "Object", "Comparable", 0 },
  { "Dir", "Object", "Enumerable", 0 },
  { "BasicSocket", "IO", NULL, 0 },
  { "IPSocket", "BasicSocket", NULL, 0 },
  { "TCPSocket", "IPSocket", NULL, 0 },
  { "TCPServer", "TCPSocket", NULL, 0 },
  { "UDPSocket", "IPSocket", NULL, 0 },
  { "UNIXSocket", "BasicSocket", NULL, 0 },
  { "UNIXServer", "UNIXSocket", NULL, 0 },
  { "Socket", "BasicSocket", NULL, 0 },
};

/* Core classes of CRuby that spinel's class table does not name. A class
   body for one of them reopens the builtin in CRuby; Fluxpinel cannot. */
static int fx_unknown_builtin(const char *name) {
  static const char *const names[] = { "Binding",
                                       "Mutex", "Queue", "SizedQueue", "ConditionVariable",
                                       "RubyVM", NULL };
  for (int i = 0; names[i]; i++)
    if (!strcmp(names[i], name)) return 1;
  return 0;
}

static void fx_const_set(FxClass *c, sp_sym name, sp_RbVal v);   /* the constants section */
static int fx_const_scoped(const FxClass *scope, sp_sym name, sp_RbVal *out);
static __attribute__((noreturn)) void fx_const_missing(const FxClass *scope, sp_sym name);
static sp_RbVal fx_const_missed(const FxClass *scope, sp_sym name);
static sp_RbVal fx_ivar_get(sp_RbVal self, sp_sym name);          /* the objects section */
static void fx_ivar_set(sp_RbVal self, sp_sym name, sp_RbVal v);
static const char *fx_name_arg(sp_RbVal v);
static const char *fx_gem_roots_read(int default_dir);   /* load.c */
static char *fx_lock_dirs;   /* load.c */
static void fx_gem_lock(const char *dirs, const char *missing);
static const char *fx_gem_platform(void);
static int fx_library_known(const char *name);

/* Whether name is a module that spinel's codegen answers by name (process.c,
   marshal.c), or Errno, whose classes (Errno::ENOENT) the runtime names: the
   table of the builtin classes has none of them. */
static int fx_builtin_named_module(const char *name) {
  static const char *const names[] = { "Process", "GC", "Errno", "Marshal", "FileTest", "Fcntl", "File::Constants" };
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
    if (!strcmp(name, names[i])) return 1;
  return 0;
}

/* The FxClass of a builtin class name, made on first use, or NULL. */
static FxClass *fx_builtin(const char *name) {
  /* the top-level names of the thread classes */
  static const char *const alias[][2] = { { "Queue", "Thread::Queue" }, { "SizedQueue", "Thread::SizedQueue" },
                                          { "Mutex", "Thread::Mutex" },
                                          { "ConditionVariable", "Thread::ConditionVariable" } };
  for (size_t i = 0; i < sizeof alias / sizeof alias[0]; i++)
    if (!strcmp(name, alias[i][0])) name = alias[i][1];
#if defined(ELAST) && defined(ENOTCAPABLE)
  /* macOS: <errno.h> defines ELAST as ENOTCAPABLE, and CRuby has one class
     for the two names. The table of the runtime has ENOTCAPABLE only. */
  if (ELAST == ENOTCAPABLE && !strcmp(name, "Errno::ELAST")) name = "Errno::ENOTCAPABLE";
#endif
  if (!fx_ostruct_loaded && !strcmp(name, "OpenStruct")) return NULL;
  if (!fx_fcntl_loaded && !strcmp(name, "Fcntl")) return NULL;
  for (int i = 0; i < L.nbuiltins; i++)
    if (!strcmp(L.builtins[i]->name, name)) return L.builtins[i];
  sp_int id = fx_builtin_id(name);
  /* an exception class that only the runtime knows (LoadError, ...): an id
     of its own below the table, and the runtime's superclass */
  const char *exc_parent = sp_exc_parent_of_name(name);
  /* the runtime takes any name under Errno; a class of Errno is one that
     has a number, as CRuby defines them (Errno::ENOENT::Errno) */
  sp_int errnum = strncmp(name, "Errno::", 7) ? -1 : sp_errno_num(name);
  /* a name that CRuby has and the system gives no number (EDEADLOCK on
     macOS) is Errno::NOERROR, the class of the number 0 */
  if (errnum == 0 && strcmp(name, "Errno::NOERROR"))
    return fx_rs_errno_name(name + 7) ? fx_builtin("Errno::NOERROR") : NULL;
  /* two names of one number are one class (EWOULDBLOCK is EAGAIN) */
  if (errnum > 0 && strcmp(sp_errno_class_name((int)errnum), name)) return fx_builtin(sp_errno_class_name((int)errnum));
  if (!id && exc_parent) {
    /* the superclass is set before the class is published: a mask match on
       another thread (fx_exc_mask_match) walks its ancestors */
    FxClass *sup = fx_builtin(exc_parent);
    /* a nonblocking error of IO includes its wait module: IO::EAGAINWaitReadable
       is an Errno::EAGAIN that is an IO::WaitReadable (global.c makes the two
       modules). The module is found and included before the class is
       published, so a lookup on another thread sees the class with it. */
    const char *wait = strncmp(name, "IO::", 4) ? NULL : strstr(name, "Wait");
    sp_RbVal mod;
    FxClass *wm = wait && fx_const_scoped(fx_builtin("IO"), sp_sym_intern(wait), &mod) ? fx_class_value(mod) : NULL;
    FxClass *c = fx_class_alloc(FX_EXC_CLS_BASE - L.nbuiltins, fx_name_dup(name), 0, sup, NULL);
    if (wm) fx_include_module(c, wm);
    fx_push_class(&L.builtins, &L.nbuiltins, &L.builtins_cap, c);
    if (errnum >= 0) fx_const_set(c, sp_sym_intern("Errno"), sp_box_int(errnum));
    return c;
  }
  /* an id of its own below the table too */
  if (!id && fx_builtin_named_module(name)) {
    FxClass *c = fx_class_alloc(FX_EXC_CLS_BASE - L.nbuiltins, fx_name_dup(name), 1, NULL, NULL);
    fx_push_class(&L.builtins, &L.nbuiltins, &L.builtins_cap, c);
    if (name[0] == 'P') fx_process_consts(c);
    if (!strcmp(name, "Fcntl")) fx_fcntl_consts(c);
    if (name[0] == 'M') {
      fx_const_set(c, sp_sym_intern("MAJOR_VERSION"), sp_box_int(4));
      fx_const_set(c, sp_sym_intern("MINOR_VERSION"), sp_box_int(8));
    }
    return c;
  }
  /* Encoding, the class of an SP_TAG_ENCODING value (encoding.c); Method
     and UnboundMethod, the classes of a method value (iter.c), which the
     runtime names by the unbound flag */
  if (!id && (!strcmp(name, "Encoding") || !strcmp(name, "Method") || !strcmp(name, "UnboundMethod"))) {
    FxClass *c = fx_class_alloc(FX_EXC_CLS_BASE - L.nbuiltins, fx_name_dup(name), 0, L.object, NULL);
    fx_push_class(&L.builtins, &L.nbuiltins, &L.builtins_cap, c);
    return c;
  }
  if (!id) return NULL;
  const char *super = exc_parent ? exc_parent : "Object", *mixin = NULL;
  int is_module = 0;
  for (size_t i = 0; i < sizeof fx_builtin_tree / sizeof fx_builtin_tree[0]; i++) {
    if (strcmp(fx_builtin_tree[i].name, name)) continue;
    super = fx_builtin_tree[i].super;
    mixin = fx_builtin_tree[i].mixin;
    is_module = fx_builtin_tree[i].is_module;
  }
  FxClass *sup = super ? fx_builtin(super) : NULL;
  FxClass *c = fx_class_alloc(id, fx_builtin_name_of_id(id), is_module, sup, NULL);
  fx_push_class(&L.builtins, &L.nbuiltins, &L.builtins_cap, c);
  if (mixin) fx_include_module(c, fx_builtin(mixin));
  /* IO includes File::Constants, which comes before Enumerable */
  if (!strcmp(name, "IO")) fx_include_module(c, fx_builtin("File::Constants"));
  return c;
}

/* The builtin classes and modules that remove_const took out of their
   scope. No table keeps the constant of a builtin class, so the removal is
   a row here, and a read of the constant finds none. */
static struct FxGoneConst { const FxClass *scope; sp_sym name; } *fx_gone_consts;
static int fx_ngone_consts;

static int fx_const_gone(const FxClass *scope, sp_sym name) {
  for (int i = 0; i < fx_ngone_consts; i++)
    if (fx_gone_consts[i].scope == scope && fx_gone_consts[i].name == name) return 1;
  return 0;
}

/* The builtin class that is the constant name of scope, or NULL. The path
   is a buffer of the stack: a lookup that finds nothing allocates nothing. */
static FxClass *fx_builtin_in(const FxClass *scope, sp_sym name) {
  if (fx_const_gone(scope, name)) return NULL;
  if (scope == L.object) return fx_builtin(sp_sym_to_s(name));
  char path[256];
  if ((size_t)snprintf(path, sizeof path, "%s::%s", scope->name, sp_sym_to_s(name)) >= sizeof path) return NULL;
  return fx_builtin(path);
}

static void fx_kernel_const_names(const FxClass *k, sp_PolyArray *a);

/* Top-level names without a slot of their own, including aliases for
   the nested thread classes. */
static const char *const fx_builtin_top_names[] = {
  "Process", "GC", "Errno", "Marshal", "FileTest", "Encoding", "Method", "UnboundMethod",
  "Queue", "SizedQueue", "Mutex", "ConditionVariable", "LoadError", "NoMemoryError", "SystemStackError", NULL
};

/* ObjectSpace needs the full registry, including nested classes without
   a hierarchy row. Leave optional classes lazy until their feature loads.
   Kernel classes are already in L.builtins. */
static void fx_materialize_builtins(void) {
  for (int i = 0; i < FX_BUILTIN_NAME_SLOTS; i++) {
    const char *name = fx_builtin_name_at(i);
    if (!name) continue;
    if (!strcmp(name, "Socket::Option") && !fx_feature_required("socket")) continue;
    fx_builtin(name);
  }
  for (int i = 0; fx_builtin_top_names[i]; i++) fx_builtin(fx_builtin_top_names[i]);
}

/* Object.constants lists only the top-level names still in scope. */
static void fx_builtin_const_names(sp_PolyArray *a) {
  for (int i = 0; i < FX_BUILTIN_NAME_SLOTS; i++) {
    const char *nm = fx_builtin_name_at(i);
    if (nm && !strstr(nm, "::") && !fx_const_gone(L.object, sp_sym_intern(nm)))
      fx_names_push(a, sp_sym_intern(nm));
  }
  for (int i = 0; fx_builtin_top_names[i]; i++) {
    sp_sym sym = sp_sym_intern(fx_builtin_top_names[i]);
    if (!fx_const_gone(L.object, sym)) fx_names_push(a, sym);
  }
  fx_kernel_const_names(NULL, a);
}

/* The names of the classes and modules of the kernel (host.c) that k
   holds: with k NULL, those at the top level; else those one level under
   k, by their names (K::Counter under K). */
static void fx_kernel_const_names(const FxClass *k, sp_PolyArray *a) {
  size_t n = k ? strlen(k->name) : 0;
  for (int i = 0; i < L.nbuiltins; i++) {
    const FxClass *c = L.builtins[i];
    if (!fx_kernel_cls(c->cls_id)) continue;
    const char *rest = c->name;
    if (k) {
      if (strncmp(rest, k->name, n) || strncmp(rest + n, "::", 2)) continue;
      rest += n + 2;
    }
    if (strstr(rest, "::")) continue;
    fx_names_push(a, sp_sym_intern(rest));
  }
}

static FxClass *fx_class_by_id(sp_int cls_id) {
  if (cls_id >= FX_CLS_BASE && cls_id < FX_CLS_BASE + L.nclasses) return L.classes[cls_id - FX_CLS_BASE];
  /* a singleton class that the kernel answered: that of the class here */
  if (sp_sclass_id_p(cls_id)) {
    FxClass *base = fx_class_by_id(sp_sclass_base_id(cls_id));
    return base ? fx_meta_of(base) : NULL;
  }
  const char *bn = fx_builtin_name_of_id(cls_id);
  if (bn) return fx_builtin(bn);
  /* a class that only the runtime names, or a class of the kernel (host.c) */
  for (int j = 0; (cls_id <= FX_EXC_CLS_BASE || fx_kernel_cls(cls_id)) && j < L.nbuiltins; j++)
    if (L.builtins[j]->cls_id == cls_id) return L.builtins[j];
  /* a builtin class that the kernel reopened (class Object): the kernel
     gives it an id of its own, and the class of the walker answers the
     name, so the id has no FxClass (fx_host_init) */
  if (fx_kernel_cls(cls_id) && fx_kernel_hooks.class_name) {
    const char *name = fx_kernel_hooks.class_name((sp_Class){ cls_id, NULL });
    if (name && *name) return fx_builtin(name);
  }
  return NULL;
}

static const FxClass *fx_builtin_base(const FxClass *k);

static FxClass *fx_class_new(const char *name, int is_module, FxClass *super, FxClass *lexical) {
  FxClass *c = fx_class_alloc(FX_CLS_BASE + L.nclasses, name, is_module, super, lexical);
  const FxClass *b = is_module ? NULL : fx_builtin_base(c);
  if (b && (!strcmp(b->name, "Array") || !strcmp(b->name, "Hash") || !strcmp(b->name, "String") || !strcmp(b->name, "Time")))
    sp_ext_sub_live = 1;   /* (fx_hook_ext_sub) */
  fx_push_class(&L.classes, &L.nclasses, &L.classes_cap, c);
  fx_set_subclass_compat(c);
  return c;
}

static sp_RbVal fx_class_box(const FxClass *c) {
  return sp_box_class((sp_Class){ c->cls_id, NULL });
}

/* The class or module that a Class value names, or NULL. */
static FxClass *fx_class_value(sp_RbVal v) {
  if (v.tag != SP_TAG_CLASS) return NULL;
  if (v.cls_id == SP_CLASS_BY_NAME) return v.v.s ? fx_builtin(v.v.s) : NULL;
  return fx_class_by_id(v.cls_id);
}

static int fx_class_inherits(const FxClass *k, const FxClass *o);

static int fx_class_unfinished(const FxClass *c) {
  return !c->name || c->copying || (c->attached && (!c->attached->name || c->attached->copying));
}

/* The classes and modules that are a kind of mod, for
   ObjectSpace.each_object (lib/fluxpinel/object_space.rb binds it with
   native_func). */
__attribute__((used)) sp_RbVal fx_class_list(sp_RbVal mod) {
  const FxClass *of = fx_class_value(mod);
  fx_materialize_builtins();
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  /* the class of each one, and not its singleton class (fx_is_a), which
     would be made here and join the list */
  const FxClass *cls = fx_builtin("Class"), *module = fx_builtin("Module");
  for (int i = 0; i < L.nbuiltins + L.nclasses; i++) {
    const FxClass *c = i < L.nbuiltins ? L.builtins[i] : L.classes[i - L.nbuiltins];
    if (i >= L.nbuiltins && c == L.object) continue;   /* Object is in both tables */
    if (fx_class_unfinished(c)) continue;
    const FxClass *k = c->mod_class ? c->mod_class : c->is_module ? module : cls;
    if (of->attached ? fx_class_inherits(c, of->attached) : fx_class_inherits(k, of)) sp_PolyArray_push(a, fx_class_box(c));
  }
  return sp_box_poly_array(a);
}

static int fx_is_fx_object(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id >= FX_CLS_BASE && v.v.p;
}

/* X.try_convert(v), as CRuby's rb_check_convert_type makes it: v itself when
   is holds it, else the answer of v's meth (to_hash, to_ary, to_regexp or
   to_io), private ones included. A converter that the class lacks is asked
   of a method_missing as CRuby's rb_check_funcall asks it: a
   respond_to_missing? that answers false leaves it absent. A NoMethodError
   from method_missing propagates when a hook advertised the converter.
   An absent converter answers nil, and nil stays nil. An answer of the
   wrong class raises TypeError. */
static FxMethod *fx_find_hook(sp_RbVal r, const char *hook);
/* the IO that IO.try_convert takes: a File::Stat is an IO handle too */
static int fx_is_io_conv(sp_RbVal v) {
  return fx_is_io(v) && !sp_poly_io_is_stat(v);
}

static int fx_params_arity(const pm_parameters_node_t *ps, int lambda);
/* respond_to?(name, include_all) gets both arguments, unless the method of the
   program takes exactly one, as rb_check_funcall passes them. */
static int fx_respond_to_two_args(const FxMethod *m) {
  if (m->kind == FX_M_PROC) {
    /* (the block as a method counts its parameters as a lambda does) */
    FxBlock b = ((FxProc *)m->proc)->b;
    b.lambda = 1;
    return fx_proc_arity(&b) != 1;
  }
  if (m->kind == FX_M_WRITER) return 0;
  if (m->kind != FX_M_DEF || !m->def->parameters) return 1;
  return fx_params_arity(m->def->parameters, 1) != 1;
}

static int fx_check_missing(sp_RbVal v, const char *meth, int argc, sp_RbVal *argv, int advertised, sp_RbVal *out) {
  FxMethod *rtm = fx_find_hook(v, "respond_to_missing?");
  if (rtm) {
    SP_GC_SAVE();
    sp_RbVal args[2] = { sp_box_sym(sp_sym_intern(meth)), sp_box_bool(1) };
    if (!sp_poly_truthy(fx_invoke(rtm, v, 2, args)) || L.ctl != FX_CTL_NONE) return 0;
    advertised = 1;
  }
  if (!fx_find_hook(v, "method_missing")) return 0;   /* (asked after respond_to_missing?, as in CRuby) */
  SP_GC_ROOT_RBVAL(v);
  if (advertised) {
    *out = fx_send(v, meth, argc, argv);
    return 1;
  }
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    *out = fx_send(v, meth, argc, argv);
    sp_exc_top--;
    return 1;
  } else {
    FX_TRY_LANDED(depth);
    FxCaught c = fx_caught();
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    if (!sp_exc_cls_matches(c.cls, "NoMethodError")) fx_reraise(c);
    return 0;
  }
}

/* Whether ENV answers meth: it forwards a name it does not handle to the
   Hash snapshot of the environment, so ENV's to_hash is the snapshot's. Other
   values have no runtime-backed converter here. */
static int fx_env_responds(sp_RbVal v, const char *meth) {
  if (!fx_is_env(v)) return 0;
  SP_GC_SAVE();
  sp_RbVal snap = fx_env_hash();
  SP_GC_ROOT_RBVAL(snap);
  return fx_builtin_responds(snap, meth);
}

/* Whether the respond_to? of the program, if v has one, answers true for meth, private methods included. */
static int fx_check_respond_to(sp_RbVal v, const char *meth) {
  FxMethod *rt = fx_find_hook(v, "respond_to?");
  if (!rt) return 1;
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(v);
  sp_RbVal args[2] = { sp_box_sym(sp_sym_intern(meth)), sp_box_bool(1) };
  return sp_poly_truthy(fx_invoke(rt, v, fx_respond_to_two_args(rt) ? 2 : 1, args)) && L.ctl == FX_CTL_NONE;
}

static int fx_is_numeric_obj(sp_RbVal r);
/* rb_check_funcall: the call of meth when v has it, by the respond_to? of the
   program, by the method, private too, or by its method_missing. Answers 0
   when v does not have it. A jump out of the methods is in L.ctl. */
static int fx_check_funcall(sp_RbVal v, const char *meth, int argc, sp_RbVal *argv, sp_RbVal *out) {
  SP_GC_ROOT_RBVAL(v);
  FxMethod *rt = fx_find_hook(v, "respond_to?");
  if (!fx_check_respond_to(v, meth)) return 0;
  if (fx_find_hook(v, meth) || fx_env_responds(v, meth) ||
      (!strcmp(meth, "coerce") && fx_is_numeric_obj(v) && !fx_undef_hides(v, sp_sym_intern(meth)))) {
    *out = fx_send(v, meth, argc, argv);
    return 1;
  }
  return fx_check_missing(v, meth, argc, argv, rt != NULL, out);
}
static sp_RbVal fx_try_convert_by(sp_RbVal v, const char *meth, const char *cls, int (*is)(sp_RbVal)) {
  if (is(v)) return v;
  SP_GC_ROOT_RBVAL(v);
  sp_RbVal r;
  if (!fx_check_funcall(v, meth, 0, NULL, &r)) return sp_box_nil();
  if (r.tag == SP_TAG_NIL || is(r)) return r;
  sp_raise_cls("TypeError", sp_sprintf("can't convert %s to %s (%s#%s gives %s)", fx_class_of(v)->name, cls,
                                       fx_class_of(v)->name, meth, sp_poly_class_name(r)));
  return r;
}

/* X.try_convert(v): one argument, as CRuby checks it. */
static int fx_try_convert_call(int argc, sp_RbVal *argv, const char *meth, const char *cls, int (*is)(sp_RbVal),
                               sp_RbVal *out) {
  if (argc != 1) sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 1)", argc));
  *out = fx_try_convert_by(argv[0], meth, cls, is);
  return 1;
}

/* An object of the kernel of the host build: its class is a FxClass with
   the id of the kernel (host.c), whose methods are the rows of the table
   of --ext-class. */
static int fx_is_kernel_object(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.v.p && fx_kernel_cls(v.cls_id);
}

/* An instance of a native class (native_struct): a C struct of a package,
   which is no FxObject. */
static int fx_is_native_obj(sp_RbVal v) {
  if (!fx_is_fx_object(v)) return 0;
  FxClass *c = fx_class_by_id(v.cls_id);
  return c && c->native;
}

/* The class of the program with this full name ("A::B"), or NULL. A class
   is published before it is named (fx_class_new, then fx_class_set_name),
   and the scheduler looks names up from another thread (fx_exc_mask_match),
   so an entry with no name yet is passed over. */
static FxClass *fx_class_named(const char *name) {
  for (int i = 0; i < L.nclasses; i++)
    if (L.classes[i]->name && !strcmp(L.classes[i]->name, name)) return L.classes[i];
  return NULL;
}

/* The class of the program with this name now, else the one that had it
   last: an exception built before a constant named its class carries the
   name the class had then. */
static FxClass *fx_class_named_any(const char *name) {
  /* (by the name's own string first: an exception holds its class's, which
     a second class given the same name does not share) */
  for (int i = L.nclasses - 1; i >= 0; i--) {
    if (L.classes[i]->name == name) return L.classes[i];
    for (int j = L.classes[i]->nold_names - 1; j >= 0; j--)
      if (L.classes[i]->old_names[j] == name) return L.classes[i];
  }
  FxClass *c = fx_class_named(name);
  for (int i = L.nclasses - 1; !c && i >= 0; i--)
    for (int j = L.classes[i]->nold_names - 1; j >= 0 && !c; j--)
      if (!strcmp(L.classes[i]->old_names[j], name)) c = L.classes[i];
  return c;
}

/* The key a mask holds the class by: a builtin's name, and for a class of
   the program one of its own, which neither a later constant nor
   set_temporary_name changes, and which a second class of the same name
   does not share. */
static const char *fx_class_key(const FxClass *c) {
  if (c->cls_id < FX_CLS_BASE) return c->name;
  return c->mask_key;
}

/* ---- singleton classes of objects ---- */

/* The singleton class of an object (def obj.m, class << obj, extend,
   define_singleton_method): an anonymous class under the class of the
   object, which only the object has. The object keeps its class id; a
   table keyed by the heap pointer gives the singleton class, and the
   lookup of a method of a value asks it first (fx_lookup_class). The
   table keeps the object alive, as a class is never freed. A value with
   no heap pointer (an Integer, a Symbol, nil) has none, as in CRuby. */
static sp_PolyArray *fx_singletons;   /* [object, class value, ...]; marked by the hook */

/* The place of the class in fx_singletons by the address of its object, 0
   for none: open addressing, at most half full. An entry stays for good and
   keeps its object, so no address comes to stand for another one. */
static sp_int *fx_singleton_tab;
static size_t fx_singleton_cap;

static sp_int *fx_singleton_slot(const void *p) {
  size_t h = (size_t)(((uint64_t)(uintptr_t)p >> 4) * 0x9E3779B97F4A7C15ull >> 20) & (fx_singleton_cap - 1);
  while (fx_singleton_tab[h] && fx_singletons->data[fx_singleton_tab[h] - 1].v.p != p) h = (h + 1) & (fx_singleton_cap - 1);
  return &fx_singleton_tab[h];
}

/* The last entry of fx_singletons goes into the table, or all of them into a larger one. */
static void fx_singleton_index(void) {
  const size_t n = (size_t)fx_singletons->len;   /* twice the entries */
  sp_int from = fx_singletons->len - 2;
  if (n > fx_singleton_cap) {
    const size_t cap = fx_singleton_cap ? fx_singleton_cap * 2 : 64;
    sp_int *tab = calloc(cap, sizeof *tab);
    if (!tab) sp_oom_die();
    free(fx_singleton_tab);
    fx_singleton_tab = tab;
    fx_singleton_cap = cap;
    from = 0;
  }
  for (sp_int i = from; i + 1 < fx_singletons->len; i += 2) *fx_singleton_slot(fx_singletons->data[i].v.p) = i + 1;
}

/* A clear bit rules out a singleton class. Class ids that share a bit
   still go through the address table. */
static uint64_t fx_singleton_ids[64];
static uint64_t *fx_singleton_word(sp_int id) { return &fx_singleton_ids[(unsigned)id >> 6 & 63]; }
static uint64_t fx_singleton_bit(sp_int id) { return (uint64_t)1 << ((unsigned)id & 63); }

static FxClass *fx_singleton_of(sp_RbVal v, int create) {
  if (v.tag != SP_TAG_OBJ || !v.v.p) return NULL;
  if (!create && !(*fx_singleton_word(v.cls_id) & fx_singleton_bit(v.cls_id))) return NULL;
  if (fx_singleton_cap) {
    const sp_int i = *fx_singleton_slot(v.v.p);
    if (i) return fx_class_value(fx_singletons->data[i]);
  }
  if (!create) return NULL;
  /* the String of a literal, or of `-s`, is the object of each literal of
     its text */
  if (fx_str_interned(v)) sp_raise_cls("TypeError", "can't define singleton");
  SP_GC_ROOT_RBVAL(v);
  FxClass *base = fx_class_of(v);
  FxClass *k = fx_class_new(NULL, 0, base, base);
  k->by_program = 1;
  fx_class_set_name(k, fx_name_dup(sp_sprintf("#<Class:#<%s:0x%016llx>>", base->name,
                                            (unsigned long long)(uintptr_t)v.v.p)));
  k->singleton = 1;
  if (sp_poly_is_array_kind(v.cls_id) || v.cls_id == SP_BUILTIN_POLY_POLY_HASH || v.cls_id == SP_BUILTIN_STRBUF)
    fx_fast_singletons++;
  if (!fx_singletons) fx_singletons = sp_PolyArray_new();
  sp_PolyArray_push(fx_singletons, v);
  sp_PolyArray_push(fx_singletons, fx_class_box(k));
  fx_singleton_index();
  /* A builtin subclass can reach a hook under the builtin or subclass id. */
  *fx_singleton_word(v.cls_id) |= fx_singleton_bit(v.cls_id);
  *fx_singleton_word(base->cls_id) |= fx_singleton_bit(base->cls_id);
  *fx_singleton_word(base->inst_id) |= fx_singleton_bit(base->inst_id);
  return k;
}

static int fx_singleton_owner(const FxClass *c, sp_RbVal *out) {
  if (!c->singleton || c->attached || !fx_singletons) return 0;
  for (sp_int i = 0; i + 1 < fx_singletons->len; i += 2) {
    if (fx_class_value(fx_singletons->data[i + 1]) == c) {
      *out = fx_singletons->data[i];
      return 1;
    }
  }
  return 0;
}

/* The singleton class of a class or module (M.singleton_class): a class
   that stands for the class methods of M, which Fluxpinel keeps in the
   smethods of M (fx_entry_table). A definition through it
   (fx_class_core) and a def in its class_eval (fx_eval_block) go to the
   smethods of M, as in `class << self`, and instance_methods lists them.
   Its superclass is the singleton class of the superclass of M, as in
   CRuby, else Class or Module. Its entries are the ancestors of the class
   methods of M: a module that M extends is a module that the singleton
   class includes. */
/* Make the module c an instance of the Module subclass k. */
static void fx_module_instance(FxClass *c, FxClass *k) {
  c->mod_class = k;
  fx_class_set_name(c, fx_name_dup(sp_sprintf("#<%s:0x%016llx>", k->name, (unsigned long long)(uintptr_t)c)));
}

static int fx_is_module_subclass(const FxClass *k) {
  for (const FxClass *s = k ? k->super : NULL; s; s = s->super)
    if (s->cls_id < 0 && !strcmp(s->name, "Module")) return 1;
  return 0;
}

static FxClass *fx_meta_of(FxClass *k) {
  if (k->meta) return k->meta;
  FxClass *sup = k->super ? fx_meta_of(k->super)
                          : k->mod_class ? k->mod_class : fx_builtin(k->is_module ? "Module" : "Class");
  FxClass *m = fx_class_new(fx_meta_name(k->name), 0, sup, L.object);
  m->singleton = 1;
  m->attached = k;
  m->chain->born = 0;  /* A class method already running can call super. */
  k->meta = m;
  return m;
}

/* The methods of the entry e: the class methods of M for an entry of the
   singleton class of M, else the instance methods of its class or
   module. */
static const FxMethodTable *fx_entry_table(const FxEntry *e) {
  return e->mod->attached ? &e->mod->attached->smethods : &e->mod->methods;
}

/* Whether the entry e is in the list of a singleton class of a class, or in a
   Module subclass above an instance of it (before the builtin Module/Class). */
static int fx_entry_meta(const FxEntry *e) {
  return e->holder->attached != NULL || (e->holder->cls_id >= 0 && fx_is_module_subclass(e->holder));
}

/* The class where the methods of a value are found: its singleton class
   when it has one, else its class. */
static FxClass *fx_lookup_class(sp_RbVal v) {
  if (fx_singletons) {
    FxClass *k = fx_singleton_of(v, 0);
    if (k) return k;
  }
  return fx_class_of(v);
}

static int fx_hook_bsub_cls(sp_RbVal v);

/* Where fx_class_of keeps the class of v, for a value whose tag or class id
   alone tells it, else NULL. The class stays right: L.builtins only grows,
   and fx_builtin answers its first class of a name. An instance of a
   subclass of Array, Hash or String (fx_bsub_tail) is not asked here. */
static FxClass **fx_class_kept(sp_RbVal v) {
  static FxClass *kept[15];
  switch (v.tag) {
  case SP_TAG_INT: case SP_TAG_BIGINT: return &kept[0];
  case SP_TAG_FLT: return &kept[1];
  case SP_TAG_SYM: return &kept[2];
  case SP_TAG_NIL: return &kept[3];
  case SP_TAG_BOOL: return &kept[v.v.b ? 8 : 7];
  case SP_TAG_OBJ:
    if (sp_bsub_cls_fn != fx_hook_bsub_cls) return NULL;   /* a kernel's hook can name a subclass */
    if (v.cls_id == SP_BUILTIN_MUTEX && v.v.p) {
      static FxClass *locks[2];
      return &locks[!strcmp(sp_Mutex_class_name((sp_mutex *)v.v.p), "Monitor")];
    }
    switch (v.cls_id) {
    case SP_BUILTIN_POLY_ARRAY: return &kept[4];
    case SP_BUILTIN_POLY_POLY_HASH: return &kept[5];
    case SP_BUILTIN_STRBUF: return &kept[6];
    case SP_BUILTIN_REGEX: return &kept[9];
    case SP_BUILTIN_PROC: return &kept[10];
    case SP_BUILTIN_TIME: return &kept[11];
    case SP_BUILTIN_MATCHDATA: return &kept[12];
    case SP_BUILTIN_RANGE: case SP_BUILTIN_FLOAT_RANGE: case SP_BUILTIN_STR_RANGE: return &kept[13];
    case SP_BUILTIN_FIBER: return &kept[14];
    }
  }
  return NULL;
}

/* The class of any value. An exception names its class, which can be a
   class of the program. */
static FxClass *fx_class_of(sp_RbVal v) {
  if (fx_is_fx_object(v)) return fx_class_by_id(v.cls_id);
  if (v.tag == SP_TAG_CLASS) {
    FxClass *k = fx_class_value(v);
    if (k && k->mod_class) return k->mod_class;
    if (k) {
      static FxClass *kept[2];
      FxClass **of = &kept[k->is_module != 0];
      return *of ? *of : (*of = fx_builtin(k->is_module ? "Module" : "Class"));
    }
  }
  const FxSubTail *sub = fx_bsub_tail(v);
  if (sub) return fx_class_by_id(sub->inst_id);
  int ksub = fx_kernel_bsub(v);
  if (ksub >= 0) return fx_class_by_id(ksub);
  FxClass **kept = fx_class_kept(v);
  if (kept && *kept) return *kept;
  const char *name = sp_poly_class_name(v);
  FxClass *c = fx_builtin(name);
  if (kept) *kept = c;
  /* Fluxpinel has no class of an arithmetic sequence: it is an Enumerator */
  if (!c && !strcmp(name, "Enumerator::ArithmeticSequence")) c = fx_builtin("Enumerator");
  if (!c && v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_EXCEPTION) {
    FX_ANCESTRY_LOCK();
    /* (by the exception's own pointer to its class's name) */
    const char *own = v.v.p ? ((const sp_Exception *)v.v.p)->cls_name : NULL;
    c = fx_class_named_any(own ? own : name);
    FX_ANCESTRY_UNLOCK();
  }
  return c ? c : L.object;
}

/* The wrap module of the self of a wrapped load (a copy of main that the
   module extends), else NULL. */
static FxClass *fx_wrap_of(sp_RbVal self) {
  if (!fx_is_fx_object(self) || self.v.p == L.main.v.p) return NULL;
  const FxClass *sc = fx_singleton_of(self, 0);
  return sc ? sc->wrapof : NULL;
}

/* main, or the self of a wrapped load, which CRuby makes a copy of main. */
static int fx_main_like(sp_RbVal self) {
  return fx_is_fx_object(self) && (self.v.p == L.main.v.p || fx_wrap_of(self));
}

/* The receiver in the words of CRuby: "main", "nil", "class C", "an
   instance of C". */
static const char *fx_recv_words(sp_RbVal self) {
  if (fx_main_like(self)) return "main";
  if (self.tag == SP_TAG_NIL) return "nil";
  if (self.tag == SP_TAG_BOOL) return self.v.b ? "true" : "false";
  if (self.tag == SP_TAG_CLASS) {
    FxClass *k = fx_class_value(self);
    return sp_sprintf("%s %s", k && k->is_module ? "module" : "class", k ? k->name : sp_poly_inspect(self));
  }
  return sp_sprintf("an instance of %s", sp_poly_class_name(self));
}

/* The error of a call that missed for the reason why (FX_MISS_*):
   NameError for a bare name, else NoMethodError. */
static __attribute__((noreturn)) void fx_no_method(sp_RbVal self, const char *name, int why) {
  if (L.fs) fx_fs()->mm_why = why;
  /* the receiver of the NameError or NoMethodError (#receiver), as the
     runtime stages it for its own raise (sp_nomethod_msg) */
  sp_exc_stage_recv(self);
  const char *on = fx_recv_words(self);
  if (why == FX_MISS_VCALL)
    sp_raise_cls("NameError", sp_sprintf("undefined local variable or method '%s' for %s", name, on));
  if (why == FX_MISS_PRIVATE || why == FX_MISS_PROTECTED)
    sp_raise_cls("NoMethodError", sp_sprintf("%s method '%s' called for %s",
                                             why == FX_MISS_PRIVATE ? "private" : "protected", name, on));
  if (why == FX_MISS_SUPER) {
    sp_exc_stage_name(name);
    sp_raise_cls("NoMethodError", sp_sprintf("super: no superclass method '%s' for %s", name, on));
  }
  sp_raise_cls("NoMethodError", sp_sprintf("undefined method '%s' for %s", name, on));
}

/* The same, with the arguments of the call (NoMethodError#args). */
static __attribute__((noreturn)) void fx_no_method_args(sp_RbVal self, const char *name, int argc, sp_RbVal *argv,
                                                        int why) {
  /* the builtin method_missing itself: the error is about the name it is given */
  if (!strcmp(name, "method_missing") && why == FX_MISS_METHOD) {
    if (!argc) sp_raise_cls("ArgumentError", "no method name given");
    if (argv[0].tag != SP_TAG_SYM)
      sp_raise_cls("ArgumentError", sp_sprintf("method name must be a Symbol but %s is given", sp_poly_class_name(argv[0])));
    name = sp_sym_to_s((sp_sym)argv[0].v.i);
    argc--;
    argv++;
  }
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
  sp_exc_stage_key(sp_box_poly_array(a));
  fx_no_method(self, name, why);
}

/* The NoMethodError of a super that finds no method, with the name, the
   arguments and the receiver. */
static __attribute__((noreturn)) void fx_no_super(sp_RbVal self, const char *name, int argc, sp_RbVal *argv) {
  fx_no_method_args(self, name, argc, argv, FX_MISS_SUPER);
}

/* Whether name is a method of Object or Kernel in CRuby. Such a call does
   not miss in CRuby, so when Fluxpinel has no such builtin, the call is a
   gap of Fluxpinel and not one for method_missing. */
static int fx_object_method_name(const char *name) {
  static const char *const names[] = {
    "!", "!=", "!~", "<=>", "==", "===", "Array", "Complex",
    "Float", "Hash", "Integer", "Rational", "String", "__callee__", "__dir__", "__id__",
    "__method__", "__send__", "`", "abort", "at_exit", "autoload", "autoload?", "binding",
    "block_given?", "caller", "caller_locations", "catch", "class", "clone", "define_singleton_method", "display",
    "dup", "enum_for", "eql?", "equal?", "eval", "exec", "exit", "exit!",
    "extend", "fail", "fork", "format", "freeze", "frozen?", "gets", "global_variables",
    "hash", "inspect", "instance_eval", "instance_exec", "instance_of?", "instance_variable_defined?",
    "instance_variable_get", "instance_variable_set", "instance_variables", "is_a?", "iterator?", "itself",
    "kind_of?", "lambda", "load", "local_variables", "loop", "method", "methods", "nil?",
    "object_id", "open", "p", "pp", "print", "printf", "private_methods", "proc",
    "protected_methods", "public_method", "public_methods", "public_send", "putc", "puts", "raise", "rand",
    "readline", "readlines", "remove_instance_variable", "require", "require_relative", "respond_to?", "select",
    "send", "set_trace_func", "singleton_class", "singleton_method", "singleton_methods", "sleep", "spawn",
    "sprintf", "srand", "syscall", "system", "tap", "test", "then", "throw",
    "to_enum", "to_s", "trace_var", "trap", "untrace_var", "warn", "yield_self", NULL
  };
  for (int i = 0; names[i]; i++)
    if (!strcmp(name, names[i])) return 1;
  return 0;
}

static FxMethod *fx_find_hook(sp_RbVal r, const char *hook) {
  sp_sym s = sp_sym_intern(hook);
  FxClass *k = fx_class_value(r);
  FxMethod *m = k ? fx_find_smethod(k, s) : NULL;
  return m ? m : fx_find_method(fx_lookup_class(r), s);
}

/* The function or the variable of the ffi gem that a module attached under
   name: spinel defines `def self.name(*a, &b) = __ffi_call(:name, a, b)`
   for each attach_function at compile time (analyze_desugar.c of spinel),
   and the reader and the writer of an attach_variable. Fluxpinel looks in
   the tables that the ffi package keeps on the module (@ffi_functions,
   @ffi_variables) when the module extends FFI::Library (__ffi_call). The
   fiddle package keeps the functions of Fiddle::Importer#extern in a
   table of its own and answers __ffi_attached?(name) for it, so a module
   that has that method is asked. Answers 0 for no such name, 1 for a
   function, 2 for a variable. */
static int fx_ffi_attached(sp_RbVal r, const char *name, sp_RbVal *key) {
  if (r.tag != SP_TAG_CLASS) return 0;
  FxClass *k = fx_class_value(r);
  if (!k || !fx_find_smethod(k, sp_sym_intern("__ffi_call"))) return 0;
  size_t n = strlen(name);
  int setter = n > 1 && name[n - 1] == '=' && name[0] != '=';
  *key = sp_box_sym(setter ? sp_sym_intern(sp_sprintf("%.*s", (int)(n - 1), name)) : sp_sym_intern(name));
  static const char *const tables[] = { "@ffi_functions", "@ffi_variables" };
  for (int t = setter ? 1 : 0; t < 2; t++) {
    sp_RbVal h = fx_ivar_get(r, sp_sym_intern(tables[t]));
    if (fx_is_hash(h) && sp_poly_truthy(fx_send(h, "key?", 1, key))) return t + 1;
  }
  if (!setter && fx_find_smethod(k, sp_sym_intern("__ffi_attached?")) &&
      sp_poly_truthy(fx_send(r, "__ffi_attached?", 1, key)))
    return 1;
  return 0;
}

static int fx_ffi_attached_call(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                                  sp_RbVal *out) {
  sp_RbVal key;
  int what = fx_ffi_attached(r, name, &key);
  if (!what) return 0;
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(key);
  if (what == 2) {
    int setter = name[strlen(name) - 1] == '=';
    sp_RbVal args[2] = { key, setter && argc ? argv[0] : sp_box_nil() };
    *out = fx_send(r, setter ? "__ffi_var_set" : "__ffi_var_get", setter ? 2 : 1, args);
    return 1;
  }
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
  sp_RbVal args[3] = { key, sp_box_poly_array(a), sp_box_nil() };
  if (blk) {
    FxBlock l = *blk;
    l.site = NULL;
    args[2] = fx_block_proc(&l);
  }
  SP_GC_ROOT_RBVAL(args[2]);
  *out = fx_send(r, "__ffi_call", 3, args);
  return 1;
}

/* The hook of a missing method: method_missing(:name, *args) of the
   receiver, with the block of the call. Answers 0 when the program
   defines no method_missing for the receiver. why (FX_MISS_*) is the
   reason of the miss, for the error of a super from the hook
   (fx_fs()->mm_why). A miss of a name of Object is a gap of Fluxpinel, which the
   hook does not take; a call that the visibility of the method refuses is
   a miss in CRuby too, for any name. */
static int fx_method_missing(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                               int why, sp_RbVal *out) {
  if (fx_ffi_attached_call(r, name, argc, argv, blk, out)) return 1;
  int refused = why == FX_MISS_PRIVATE || why == FX_MISS_PROTECTED;
  /* (a method of Object that the class undefined, or that a BasicObject lacks, is missing too) */
  int object = fx_object_method_name(name) && !fx_basic_only(r, name) && !fx_undef_hides(r, sp_sym_intern(name));
  FxMethod *m = !refused && object ? NULL : fx_find_hook(r, "method_missing");
  if (!m) return 0;
  SP_GC_SAVE();
  /* Keep the name and a short argument list in one root frame. A splat
     can be arbitrarily long, so larger calls still use a heap Array. */
  sp_RbVal sym = sp_box_sym(sp_sym_intern(name));
  /* the reason stays after the hook, as CRuby's last one does: a super from the outer hook reads it */
  fx_fs()->mm_why = why;
  if (argc < 4) {
    struct { sp_gc_frame_hdr h; sp_RbVal v[4]; } args;
    args.h = (sp_gc_frame_hdr){argc + 1, 0};
    args.v[0] = sym;
    for (int i = 0; i < argc; i++) args.v[i + 1] = argv[i];
    SP_GC_ROOT_FRAME(args);
    *out = fx_invoke_b(m, r, argc + 1, args.v, blk);
  } else {
    sp_PolyArray *a = sp_PolyArray_new_cap(argc + 1);
    SP_GC_ROOT(a);
    sp_PolyArray_push(a, sym);
    for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
    *out = fx_invoke_b(m, r, (int)a->len, a->data, blk);
  }
  return 1;
}

/* The Kernel methods that are private in CRuby. A call of one with a
   receiver is a private call, unless the receiver has a public method of
   the name (IO#puts, Array#select). */
static const char *const fx_kernel_private_names[] = {
  "Array", "Complex", "Float", "Hash", "Integer", "Rational", "String", "__callee__", "__dir__", "__method__",
  "`", "abort", "at_exit", "autoload", "autoload?", "binding", "block_given?", "caller", "caller_locations",
  "catch", "eval", "exec", "exit", "exit!", "fail", "fork", "format", "gem", "gets", "global_variables", "iterator?",
  "lambda", "load", "local_variables", "loop", "open", "p", "pp", "print", "printf", "proc", "putc", "puts",
  "raise", "rand", "readline", "readlines", "require", "require_relative", "select", "sleep", "spawn",
  "sprintf", "srand", "syscall", "system", "test", "throw", "trap", "warn", "initialize", "initialize_copy",
  "initialize_clone", "initialize_dup", "respond_to_missing?", "method_missing", NULL
};

/* The functions of Kernel that take no notice of a block (`puts a.map do ... end`
   gives the block to puts). */
static int fx_kernel_drops_block(const char *name) {
  static const char *const names[] = {
    "Array", "Complex", "Float", "Hash", "Integer", "Rational", "String", "`", "abort", "exec", "exit", "exit!", "fail",
    "format", "gets", "p", "print", "printf", "putc", "puts", "raise", "rand", "readline", "readlines",
    "sleep", "spawn", "sprintf", "srand", "system", "throw", "warn", NULL
  };
  for (int i = 0; names[i]; i++)
    if (!strcmp(name, names[i])) return 1;
  return 0;
}

/* The public methods of Object that take no block and ignore one: a bare
   super hands on the block of its method (def dup; super.tap { ... }; end). */
static int fx_object_no_block(const char *name) {
  static const char *const names[] = {
    "!", "!=", "!~", "<=>", "==", "===", "__id__", "class", "clone", "display", "dup", "eql?", "equal?", "extend",
    "freeze", "frozen?", "hash", "inspect", "instance_of?", "instance_variable_defined?", "instance_variable_get",
    "instance_variable_set", "instance_variables", "is_a?", "itself", "kind_of?", "method", "methods", "nil?",
    "object_id", "private_methods", "protected_methods", "public_method", "public_methods",
    "remove_instance_variable", "respond_to?", "singleton_class", "singleton_method", "singleton_methods", "to_s", NULL
  };
  for (int i = 0; names[i]; i++)
    if (!strcmp(name, names[i])) return 1;
  return 0;
}

/* The private methods of BasicObject. */
static const char *const fx_basic_private_names[] = { "initialize", "method_missing", "singleton_method_added",
                                                      "singleton_method_removed", "singleton_method_undefined",
                                                      NULL };

static int fx_basic_private(const char *name) {
  for (int i = 0; fx_basic_private_names[i]; i++)
    if (!strcmp(name, fx_basic_private_names[i])) return 1;
  return 0;
}

static int fx_kernel_private(const char *name) {
  for (int i = 0; fx_kernel_private_names[i]; i++)
    if (!strcmp(name, fx_kernel_private_names[i])) return 1;
  return 0;
}

/* ---- the names of methods ---- */

/* The visibilities that methods, public_methods, protected_methods and
   private_methods list, as a mask of 1 << FX_VIS_*; 0 for another name. */
static int fx_names_mask(const char *name) {
  if (!strcmp(name, "methods")) return 1 << FX_VIS_PUBLIC | 1 << FX_VIS_PROTECTED;
  if (!strcmp(name, "public_methods")) return 1 << FX_VIS_PUBLIC;
  if (!strcmp(name, "protected_methods")) return 1 << FX_VIS_PROTECTED;
  if (!strcmp(name, "private_methods")) return 1 << FX_VIS_PRIVATE;
  return 0;
}

/* A Symbol into a list of names, once. */
static void fx_names_push(sp_PolyArray *a, sp_sym s) {
  for (sp_int j = 0; j < a->len; j++)
    if (a->data[j].v.i == (sp_int)s) return;
  sp_PolyArray_push(a, sp_box_sym(s));
}

/* A name that a list of method names does not take: the name is in the
   list as an Integer, so a later fx_names_push of it does nothing.
   fx_names_done takes those out at the end. */
static void fx_names_hide(sp_PolyArray *a, sp_sym s) {
  for (sp_int j = 0; j < a->len; j++)
    if (a->data[j].v.i == (sp_int)s) return;
  sp_PolyArray_push(a, sp_box_int((sp_int)s));
}

/* The names of a from the index from on become hidden names. */
static void fx_names_hide_from(sp_PolyArray *a, sp_int from) {
  for (sp_int j = from; j < a->len; j++)
    if (a->data[j].tag == SP_TAG_SYM) a->data[j] = sp_box_int(a->data[j].v.i);
}

static sp_RbVal fx_names_done(sp_PolyArray *a) {
  sp_int n = 0;
  for (sp_int j = 0; j < a->len; j++)
    if (a->data[j].tag == SP_TAG_SYM) a->data[n++] = a->data[j];
  a->len = n;
  return sp_box_poly_array(a);
}

/* The names of the methods of a table with a visibility of mask. The
   lists go from the nearest ancestor on, and the first entry of a name
   decides: an undef, or a method with another visibility, hides the
   methods of the name in the ancestors after it. */
static void fx_table_names(sp_PolyArray *a, const FxMethodTable *t, int mask) {
  for (int i = 0; i < t->n; i++) {
    const FxMethod *m = t->items[i];
    if (m->kind != FX_M_UNDEF && (mask >> m->vis) & 1) fx_names_push(a, m->name);
    else fx_names_hide(a, m->name);
  }
}

/* The builtin methods of the class or module c of CRuby, from the table
   of responds.c. The private ones of Kernel and of BasicObject are from
   the lists here, which have the names that Fluxpinel answers. */
static void fx_builtin_names(sp_PolyArray *a, const FxClass *c, int mask) {
  /* the names of the other visibility are in the list as hidden names:
     a builtin method hides a method of a later ancestor too */
  sp_int from = a->len;
  fx_rs_own_names(a, c->name);
  if (!((mask >> FX_VIS_PUBLIC) & 1)) fx_names_hide_from(a, from);
  from = a->len;
  const char *const *names = !strcmp(c->name, "Kernel") ? fx_kernel_private_names
                             : !strcmp(c->name, "BasicObject") ? fx_basic_private_names : NULL;
  for (int i = 0; names && names[i]; i++) fx_names_push(a, sp_sym_intern(names[i]));
  if (!names) fx_rs_private_names(a, c->name);
  if (!((mask >> FX_VIS_PRIVATE) & 1)) fx_names_hide_from(a, from);
}

/* Adds the names of the methods of the entry e of a singleton class of a
   class, with a visibility of mask. The entry of the singleton class
   itself has the class methods of the program, then the builtin ones of
   the class, which are public. The entry of a module that the class
   extends has the methods of the module. */
static void fx_entry_names(sp_PolyArray *a, const FxEntry *e, int mask) {
  const FxClass *c = e->mod;
  fx_table_names(a, fx_entry_table(e), mask);
  if (!c->attached) {
    if (c->cls_id < FX_CLS_BASE || (c->native && fx_rs_has_row(c->name))) fx_builtin_names(a, c, mask);
  } else if (c->attached->cls_id < FX_CLS_BASE || (c->attached->native && fx_rs_has_row(c->attached->name))) {
    sp_int from = a->len;
    fx_rs_singleton_names(a, c->attached->name);
    if (!((mask >> FX_VIS_PUBLIC) & 1)) fx_names_hide_from(a, from);
  }
}

/* Adds the names of the methods of c itself with a visibility of mask:
   those of the program, and for a builtin class those of CRuby. */
static void fx_class_names(sp_PolyArray *a, const FxClass *c, int mask) {
  fx_table_names(a, &c->methods, mask);
  if (c->cls_id < FX_CLS_BASE || (c->native && fx_rs_has_row(c->name))) fx_builtin_names(a, c, mask);
}

/* Kernel#methods and its kin on r. With all, the methods of the ancestors.
   methods(false) lists those of the singleton class alone. The others
   without all list those of the singleton class, of the modules that it
   prepends and that r extends, and of the class of r, as CRuby lists
   them. A class value lists its singleton methods, those of its
   superclasses and of the modules they extend, and the methods of Class
   or Module: with all the ancestors of Class or Module too. */
/* (CRuby's OpenStruct lists its members' accessors and @table, which the object that holds one does not) */
static void fx_ostruct_list_gap(sp_RbVal r) {
  if (fx_is_fx_object(r) && fx_queue_kind(fx_class_of(r)) == 6) fx_gap("list of a subclass of OpenStruct's members");
}

static sp_RbVal fx_method_names(sp_RbVal r, const char *name, int mask, int all) {
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  FxClass *k = fx_class_value(r);
  int own = !all && !strcmp(name, "methods");
  if (k) {
    for (const FxClass *c = k; c; c = own ? NULL : c->super) {
      /* methods(false) reads the entry of the singleton class alone */
      const FxEntry *first = fx_meta_of((FxClass *)c)->chain;
      for (const FxEntry *e = own ? first->origin : first; e; e = own ? NULL : e->next)
        if (!e->bare) fx_entry_names(a, e, mask);
    }
    /* with all, the methods of Class or Module and their ancestors; else
       (but for methods(false)) the own methods of Class or Module */
    FxClass *meta = fx_builtin(k->is_module ? "Module" : "Class");
    if (own) return fx_names_done(a);
    if (all) for (const FxEntry *e = fx_anc_first(meta); e; e = fx_anc_next(e)) fx_class_names(a, e->mod, mask);
    else fx_class_names(a, meta, mask);
  } else if (all) {
    fx_ostruct_list_gap(r);
    for (const FxEntry *e = fx_anc_first(fx_lookup_class(r)); e; e = fx_anc_next(e)) fx_class_names(a, e->mod, mask);
  } else {
    fx_ostruct_list_gap(r);
    FxClass *sg = fx_singleton_of(r, 0);
    for (const FxEntry *e = !sg ? NULL : own ? sg->chain->origin : sg->chain; e; e = own ? NULL : e->next)
      if (!e->bare) fx_class_names(a, e->mod, mask);
    /* the class of r itself: no module that the class prepends */
    if (!own) fx_class_names(a, fx_class_of(r), mask);
  }
  /* the private methods of the main object of CRuby */
  static const char *const mainp[] = { "define_method", "include", "private", "public", "ruby2_keywords", "using",
                                       NULL };
  if (!k && ((mask >> FX_VIS_PRIVATE) & 1) && fx_main_like(r))
    for (int i = 0; mainp[i]; i++) fx_names_push(a, sp_sym_intern(mainp[i]));
  return fx_names_done(a);
}

/* Whether the method m comes before the class c in the ancestors of c: a
   method of c, or of a module that c prepends. */
static int fx_method_before(const FxClass *c, const FxMethod *m) {
  if (m->owner == c) return 1;
  for (const FxEntry *e = fx_anc_first(c); e && e->mod != c; e = fx_anc_next(e))
    if (e->mod == m->owner) return 1;
  return 0;
}

/* Whether the builtin class of recv answers name itself ahead of m, a
   method of a module that the class includes: the own methods of a
   builtin class come before its included modules, as in CRuby. */
static int fx_builtin_shadows(sp_RbVal recv, const FxMethod *m, const char *name) {
  if (fx_is_fx_object(recv) || !m) return 0;
  /* A Process.detach waiter's #pid shadows a reopened Thread#pid (as
     Process::Waiter < Thread does in CRuby), unless the waiter itself has
     an explicit singleton method or extended module defining #pid. */
  if (!strcmp(name, "pid") && fx_is_waiter_thread(recv)) {
    const FxClass *sg = fx_singleton_of(recv, 0);
    if (!sg) return 1;
    const FxClass *thr = fx_builtin("Thread");
    for (const FxEntry *e = fx_anc_first(sg); e && e->mod != thr; e = fx_anc_next(e))
      if (e->mod == m->owner && !fx_method_before(thr, m)) return 0;
    return 1;
  }
  if (!m->owner->is_module) return 0;
  const FxClass *cls = fx_class_of(recv);
  if (fx_method_before(cls, m)) return 0;
  /* a module extended onto or prepended to recv's singleton class comes before cls */
  const FxClass *sg = fx_singleton_of(recv, 0);
  if (sg) {
    for (const FxEntry *e = fx_anc_first(sg); e && e->mod != cls; e = fx_anc_next(e))
      if (e->mod == m->owner) return 0;
  }
  return fx_rs_own(recv, name);
}

/* Whether the builtin module k (Enumerable, Comparable, ...) answers name
   in CRuby. Its methods are not in its table, so a lookup stops at it and
   the builtin methods answer. Kernel is left out. */
static int fx_builtin_module_has(const FxClass *k, sp_sym name) {
  return k->is_module && k->cls_id < 0 && strcmp(k->name, "Kernel") && fx_rs_instance(k->name, sp_sym_to_s(name));
}

/* Whether the builtin module k has name as a private method of its own, as Math has sqrt. */
static int fx_builtin_module_private(const FxClass *k, sp_sym name) {
  return k->is_module && k->cls_id < 0 && strcmp(k->name, "Kernel") && fx_rs_private(k->name, sp_sym_to_s(name));
}

/* Whether the builtin class k has the instance method name of its own in
   CRuby (public or private). Its own methods come before modules that k
   includes, so a lookup stops at k unless k's table overrides name. */
static int fx_builtin_own_has(const FxClass *k, sp_sym name) {
  if (k->is_module || k->cls_id >= 0) return 0;
  const char *mn = sp_sym_to_s(name);
  return fx_rs_own_bound_of(k->name, mn) || fx_rs_own_private_of(k->name, mn);
}

/* Whether the entry of mod in a lookup is a builtin definition of name: a
   method of a builtin module or class, which has no entry in its table. */
static int fx_builtin_entry_has(const FxClass *mod, sp_sym name) {
  if (mod->cls_id >= 0) return 0;
  const char *n = sp_sym_to_s(name);
  if (!strcmp(mod->name, "Kernel")) return (fx_kernel_private(n) && !fx_basic_private(n)) || fx_rs_instance("Kernel", n);
  if (mod->is_module) return fx_builtin_module_has(mod, name) || fx_builtin_module_private(mod, name);
  return fx_builtin_own_has(mod, name);
}

/* Whether the builtin class k, Class or Module, has the public method name
   of its own in CRuby. */
static int fx_builtin_class_has(const FxClass *k, sp_sym name) {
  if (k->is_module || k->cls_id >= 0 || (strcmp(k->name, "Class") && strcmp(k->name, "Module"))) return 0;
  return fx_rs_class_own(k->name, sp_sym_to_s(name));
}

/* The walk of the entries themselves: a lookup has no limit on the count
   of the ancestors. */
static SP_NOINLINE FxMethod *fx_find_method_slow(const FxClass *c, sp_sym name) {
  for (const FxEntry *e = c->chain; e; e = fx_entry_up(e)) {
    if (e->bare) continue;
    FxMethod *m = fx_table_get(&e->mod->methods, name);
    if (m) return m->kind == FX_M_UNDEF ? NULL : m;
    if (fx_builtin_module_has(e->mod, name)) return NULL;
    if (!c->attached && fx_builtin_own_has(e->mod, name)) return NULL;
  }
  return NULL;
}

/* The lookup cache: one entry for each (class, name) slot, with the answer
   of the walk of the ancestors, a miss included. An entry of an older
   fx_methods_gen is stale. */
#define FX_MCACHE_SIZE 4096
#define FX_SCACHE_SIZE 512
typedef struct {
  const FxClass *c;
  sp_sym name;
  unsigned gen;
  FxMethod *m;
} FxMethodCache;

static inline FxMethod *fx_cached_lookup(FxMethodCache *cache, size_t mask, const FxClass *c, sp_sym name,
                                         FxMethod *(*lookup)(const FxClass *, sp_sym)) {
  size_t i = (((uintptr_t)c >> 4) ^ ((size_t)name * 2654435761u)) & mask;
  FxMethodCache *slot = &cache[i];
  if (slot->gen == fx_methods_gen && slot->c == c && slot->name == name) return slot->m;
  FxMethod *m = lookup(c, name);
  *slot = (FxMethodCache){ c, name, fx_methods_gen, m };
  return m;
}

static FxMethod *fx_find_method(const FxClass *c, sp_sym name) {
  static FxMethodCache cache[FX_MCACHE_SIZE];
  return fx_cached_lookup(cache, FX_MCACHE_SIZE - 1, c, name, fx_find_method_slow);
}

/* A class method: the singleton methods of c and its superclasses, and the
   methods of the modules that they extend (fx_class_walk). The methods of
   Class and Module are not class methods here, since the builtin ones
   come before those that the program gives to Class, Module or Object. */
static FxMethod *fx_find_smethod_slow(const FxClass *c, sp_sym name) {
  for (FxClassWalk w = { .next = c }; fx_class_walk(&w);) {
    FxMethod *m = fx_table_get(w.table, name);
    if (m) return m->kind == FX_M_UNDEF ? NULL : m;
    /* a generated record class's own singleton APIs shadow parent overrides; a
       builtin module has the method: it answers, not a later place */
    if (w.own ? fx_record_smethod_name(w.own->record, sp_sym_to_s(name)) : fx_builtin_module_has(w.mod, name))
      return NULL;
  }
  return NULL;
}

static FxMethod *fx_find_smethod(const FxClass *c, sp_sym name) {
  static FxMethodCache cache[FX_SCACHE_SIZE];
  return fx_cached_lookup(cache, FX_SCACHE_SIZE - 1, c, name, fx_find_smethod_slow);
}

/* Whether the entry e is one of the owner from of a method: an entry of
   from, or of the singleton class of from for a class method (single). */
static int fx_entry_of(const FxEntry *e, const FxClass *from, int single);

/* The hook (included, extended, prepended) of the module m: a singleton
   method of its own or of a module that it extends, or one of its class. */
static FxMethod *fx_module_method(FxClass *c, sp_sym sym, int *undef);
static FxMethod *fx_module_hook(FxClass *m, const char *name) {
  int undef;
  return fx_module_method(m, sp_sym_intern(name), &undef);
}

static int fx_entry_of(const FxEntry *e, const FxClass *from, int single) {
  return single ? e->mod->attached == from : e->mod == from;
}

/* The first entry that a super from m searches, as fx_find_super tells. */
static const FxEntry *fx_super_start(const FxClass *c, const FxMethod *m, const FxEntry *at, unsigned gen) {
  const FxClass *from = m->owner->refined ? m->owner->refined : m->owner;
  /* a class method of from is at the entry of the singleton class of from */
  int single = m->single;
  const FxEntry *e = at ? at : c->chain;
  int alias = at && !fx_entry_of(at, from, single);
  if (alias && at->is_origin) {
    /* the entry before the prepended modules, whose origin is at */
    for (const FxEntry *h = c->chain; h; h = fx_entry_up(h))
      if (h->origin == at && h != at) { e = h; break; }
  }
  while (e && (!fx_entry_of(e, from, single) || e->born > gen)) e = fx_entry_up(e);
  /* an owner that is not after the entry of the alias: the first entry of
     the owner, as for a call */
  if (!e && alias)
    for (e = c->chain; e && (!fx_entry_of(e, from, single) || e->born > gen);) e = fx_entry_up(e);
  if (!e) return NULL;
  /* the methods of a class that prepends a module are at its origin */
  e = e->origin;
  if (!m->owner->refined) e = fx_entry_up(e);
  return e;
}

/* The method that super calls from m, for a receiver of class c. The
   search goes on after the entry of the method in the ancestors:

   - at is that entry, when a super found m there.
   - A call found m at the first entry of its owner. An include or a
     prepend since then can have put a newer entry of the owner before
     it, so an entry that is newer than the call (gen) does not count.
   - An alias is in the table of a class or a module with the owner of its
     first method. The alias was made with the ancestors of that class,
     so the entry of the owner is after the first entry of the class: a
     module that the class prepends, the class itself, or a later one.
     With an at of another class than the owner, the search starts at
     that first entry.

   A module that is in the ancestors two times thus has its method called
   two times, each time with the next entries after it. From a method of a
   refinement, super starts at the refined class itself. *found is the
   entry of the answer. */
static SP_NOINLINE FxMethod *fx_find_super_slow(const FxClass *c, const FxMethod *m, const FxEntry *at, unsigned gen,
                                   const FxEntry **found) {
  const FxEntry *e = fx_super_start(c, m, at, gen);
  /* under the name the method was written with: an alias and a copy of
     define_method go on to the original name, as in CRuby */
  sp_sym name = m->orig != FX_NO_SYM ? m->orig : m->name;
  for (; e; e = fx_entry_up(e)) {
    if (e->bare) continue;
    FxMethod *s = fx_table_get(fx_entry_table(e), name);
    if (s) {
      *found = e;
      return s->kind == FX_M_UNDEF ? NULL : s;
    }
    if (c->attached && fx_record_smethod_has(e->mod, name)) return NULL;
    if (fx_builtin_module_has(e->mod, name)) return NULL;
    /* a builtin class's own native method comes before modules included in
       that class (or later ancestors), unless overridden in the class's table */
    if (!c->attached && fx_builtin_own_has(e->mod, name)) return NULL;
    /* (const_added is private in Module, and comes before Object too) */
    if (c->attached && !fx_entry_meta(e) && e->mod == fx_builtin("Module") && !strcmp(sp_sym_to_s(name), "const_added"))
      return NULL;
    /* a class method: after the singleton classes, a builtin method of
       Class or Module comes before a method that the program gives to
       a later class (Object#inspect is after Module#inspect) */
    if (c->attached && !fx_entry_meta(e) && fx_builtin_class_has(e->mod, name)) return NULL;
  }
  return NULL;
}

/* A module can occur twice in a chain. The starting entry and the
   generation of the call distinguish the two searches. */
static FxMethod *fx_find_super(const FxClass *c, const FxMethod *m, const FxEntry *at, unsigned gen,
                               const FxEntry **found) {
  static struct {
    const FxClass *c;
    const FxMethod *m;
    const FxEntry *at, *found;
    FxMethod *answer;
    unsigned call_gen, lookup_gen;
  } cache[512];
  size_t i = ((uintptr_t)c >> 4 ^ (uintptr_t)m >> 5 ^ (uintptr_t)at >> 4) & (sizeof cache / sizeof *cache - 1);
  if (cache[i].lookup_gen != fx_methods_gen || cache[i].c != c || cache[i].m != m ||
      cache[i].at != at || cache[i].call_gen != gen) {
    const FxEntry *entry = NULL;
    FxMethod *answer = fx_find_super_slow(c, m, at, gen, &entry);
    cache[i].c = c;
    cache[i].m = m;
    cache[i].at = at;
    cache[i].call_gen = gen;
    cache[i].answer = answer;
    cache[i].found = entry;
    cache[i].lookup_gen = fx_methods_gen;
  }
  *found = cache[i].found;
  return cache[i].answer;
}

static int fx_is_a(sp_RbVal v, const FxClass *k) {
  /* the singleton class of v, when it has one, for the modules it extends:
     that of a class value has Class or Module after it. The entries
     themselves, so the count of the ancestors has no limit. */
  FxClass *sk = v.tag == SP_TAG_CLASS ? fx_class_value(v) : NULL;
  for (const FxEntry *e = (sk ? fx_meta_of(sk) : fx_lookup_class(v))->chain; e; e = fx_entry_up(e))
    if (e->mod == k && !e->bare) return 1;
  return 0;
}

/* Whether the builtin methods do not reach a call of name on r: an
   instance of a class under BasicObject that is not under Object has the
   methods of BasicObject alone, not those of Kernel and Object, as the
   builtin tree has them. Such a call is a NoMethodError (or goes to
   method_missing), where a method of the program does not answer it. */
static int fx_basic_only(sp_RbVal r, const char *name) {
  static const char *const basic[] = { "!", "!=", "==", "equal?", "instance_eval", "instance_exec", "__send__",
                                       "__id__", "initialize", "method_missing", "singleton_method_added",
                                       "singleton_method_removed", "singleton_method_undefined", NULL };
  if (!fx_is_fx_object(r) || fx_is_a(r, L.object)) return 0;
  for (int i = 0; basic[i]; i++) if (!strcmp(name, basic[i])) return 0;
  /* (a class under BasicObject that includes Kernel has the methods of Kernel) */
  return !fx_is_a(r, fx_builtin("Kernel")) || !(fx_object_method_name(name) || fx_kernel_private(name) || fx_rs_instance("Kernel", name));
}

/* Whether the builtin Kernel is after the module of m in the ancestors c:
   the builtin methods of Kernel are then above m. A refinement is above
   the class that it refines. */
static int fx_kernel_after(const FxClass *c, const FxMethod *m) {
  const FxClass *from = m->owner->refined ? m->owner->refined : m->owner;
  int past = 0;
  for (const FxEntry *e = c->chain; e; e = fx_entry_up(e)) {
    if (e->bare) continue;
    int own = fx_entry_of(e, from, m->single);
    if ((past || (own && m->owner->refined)) && e->mod->cls_id < 0 && !strcmp(e->mod->name, "Kernel")) return 1;
    past |= own;
  }
  return 0;
}

/* ---- constants ---- */

/* The autoloads whose files run now (marked by fx_hook_mark) */
static FxLoading *fx_loadings;

/* Whether the running fiber is the one whose autoload of k loads the file */
static int fx_const_loader(const FxConst *k) { return k->loading && fx_load_mine(k->loading->fiber); }

static FxConst *fx_const_own(const FxClass *c, sp_sym name) {
  for (int i = 0; i < c->nconsts; i++)
    if (c->consts[i].name == name) return &c->consts[i];
  return NULL;
}

/* The statement or the call that runs now (the frame tag of the walker);
   none at the start of the program, when the builtin constants are made */
static const pm_node_t *fx_const_here(void) {
  const FxFrameStack *s = L.nsources > 0 ? fx_fs() : NULL;
  return s && s->depth ? s->tr[s->depth - 1].at : NULL;
}

static FxConst *fx_const_add(FxClass *c, sp_sym name, sp_RbVal v) {
  if (c->nconsts == c->consts_cap) {
    c->consts_cap = c->consts_cap ? c->consts_cap * 2 : 8;
    c->consts = realloc(c->consts, sizeof *c->consts * (size_t)c->consts_cap);
  }
  c->consts[c->nconsts] = (FxConst){ .name = name, .value = v, .at = fx_const_here() };
  return &c->consts[c->nconsts++];
}

/* The name of the anonymous class n that the constant name of c holds: a
   provisional "c::name" while c is anonymous, else permanent. With reset
   (set_temporary_name(nil) on c), n is anonymous again. */
static void fx_name_under(FxClass *c, sp_sym name, FxClass *n, int reset) {
  if (reset) {
    fx_class_set_name(n, fx_name_dup(sp_sprintf("#<%s:0x%016llx>", n->is_module ? "Module" : "Class",
                                              (unsigned long long)(uintptr_t)n)));
    n->tmpname = 0;
  } else if (c->anon) {
    fx_class_set_name(n, fx_name_dup(sp_sprintf("%s::%s", c->name, sp_sym_to_s(name))));
    n->tmpname = 1;
  } else {
    /* fx_class_named_any identifies an exception class by the name pointer. */
    const char *leaf = sp_sym_to_s(name);
    fx_class_set_name(n, fx_name_dup(c == L.object ? leaf : sp_sprintf("%s::%s", c->name, leaf)));
    n->anon = 0;   /* (after the name, which can raise) */
    n->tmpname = 0;
  }
}

/* The names of the anonymous classes in the constants of c, after the name
   of c changed. The walk renames a class once, from the last constant that
   holds it. */
static void fx_name_walk(FxClass *c, int walk) {
  c->name_walk = walk;
  for (int i = c->nconsts - 1; i >= 0; i--) {
    FxClass *n = fx_class_value(c->consts[i].value);
    if (!n || !n->anon || n->name_walk == walk) continue;
    fx_name_under(c, c->consts[i].name, n, c->anon && !c->tmpname);
    fx_name_walk(n, walk);
  }
}

static void fx_name_nested(FxClass *c) {
  static int walks;
  fx_name_walk(c, ++walks);
}

static void fx_const_set(FxClass *c, sp_sym name, sp_RbVal v) {
  if (c->frozen) {
    SP_GC_ROOT_RBVAL(v);
    fx_raise_frozen(fx_class_box(c));
  }
  /* an anonymous class takes the name of the first constant that holds it */
  FxClass *anon = fx_class_value(v);
  /* a temporary name stays until the module of the constant is named */
  if (anon && anon->anon && anon != c && !(c->anon && anon->tmpname)) {
    fx_name_under(c, name, anon, 0);
    /* a provisional name leaves the names under the value as they are */
    if (!c->anon) fx_name_nested(anon);
  }
  FxConst *k = fx_const_own(c, name);
  if (k) {
    /* the file of an autoload defines it: only the loading fiber sees it until the file has run */
    if (fx_const_loader(k)) {
      k->loading->c.value = v;
      k->loading->c.at = fx_const_here();
      k->loading->defined = 1;
      return;
    }
    /* the definition that an autoload waited for; one that comes from outside the autoload is public */
    if (k->autoload && !k->loading) k->priv = 0;
    free((char *)k->autoload);
    k->autoload = NULL;
    /* a constant stays the runtime's only when its own file defines it (fx_raise_not_kind) */
    if (!k->loading) k->internal = 0;
    k->loading = NULL;
    k->value = v;
    k->at = fx_const_here();   /* the definition in the file, not the autoload call */
    return;
  }
  fx_const_add(c, name, v);
}

/* The name of a constant of a path in a message: "A::B", or "B" in Object. */
static const char *fx_const_full(const FxClass *scope, sp_sym name) {
  return scope == L.object ? sp_sym_to_s(name) : sp_sprintf("%s::%s", scope->name, sp_sym_to_s(name));
}

/* The method sym that the program gives to the class or module c, ahead of
   the builtin one of Module: on the singleton class of c, on a module or a
   superclass of it, or on Class or Module (for example Module.prepend).
   NULL with *undef when an undef hides it. */
static FxMethod *fx_module_method(FxClass *c, sp_sym sym, int *undef) {
  FxMethod *hook = fx_find_smethod(c, sym);
  *undef = !hook && fx_undef_in(c, sym, 1);
  if (hook || *undef) return hook;
  /* up to Module, whose builtin comes before Object, Kernel and BasicObject */
  const FxClass *module = fx_builtin("Module");
  for (const FxEntry *e = fx_builtin(c->is_module ? "Module" : "Class")->chain; e; e = fx_entry_up(e)) {
    if (e->bare) continue;
    hook = fx_table_get(&e->mod->methods, sym);
    if (hook) {
      *undef = hook->kind == FX_M_UNDEF;
      return *undef ? NULL : hook;
    }
    if (e->mod == module) break;
  }
  return NULL;
}

static FxMethod *fx_const_added_hook(FxClass *c, int *undef) {
  return fx_module_method(c, sp_sym_intern("const_added"), undef);
}

/* Module#const_added(name): fires after a constant or autoload is set on c
   from Ruby code. An undefined one is a missing method, as for a call. v is
   the value written, which the hook can take out of the constant. */
static SP_NOINLINE void fx_const_added_call(FxClass *c, sp_sym name, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  int undef;
  FxMethod *hook = fx_const_added_hook(c, &undef);
  sp_RbVal arg = sp_box_sym(name);
  if (hook) {
    fx_invoke(hook, fx_class_box(c), 1, &arg);
  } else if (undef) {
    sp_RbVal r = fx_class_box(c), out;
    SP_GC_ROOT_RBVAL(r);
    if (!fx_method_missing(r, "const_added", 1, &arg, NULL, FX_MISS_METHOD, &out))
      fx_no_method_args(r, "const_added", 1, &arg, FX_MISS_METHOD);
  }
}

/* autoload(name, path): the first read of the constant loads the file, as
   a require of path does, and the file defines the constant. A constant
   that is defined already keeps its value. Answers 1 when an autoload was
   registered or updated, 0 when the constant was already defined. */
static int fx_autoload_set(FxClass *c, sp_sym name, const char *path) {
  FxConst *k = fx_const_own(c, name);
  if (k && (!k->autoload || (fx_const_loader(k) && k->loading->defined))) return 0;
  if (k && k->loading) {
    /* the file of the path runs: its constant is still to come. Another path
       takes the place of the one that runs, for the loading fiber too */
    FxLoading *p = k->loading;
    if (!strcmp(k->autoload, path) || fx_autoload_same(p, path)) { p->again = 1; return 1; }
    k->loading = NULL;
  }
  if (!k) k = fx_const_add(c, name, sp_box_nil());
  else k->priv = 0;   /* a second autoload call makes the entry public */
  free((char *)k->autoload);
  k->autoload = strdup(path);
  k->internal = 0;
  sp_StrArray *feats = sp_get_loaded_features();   /* (a frozen list is no place to look: the rebuild of CRuby's index raises) */
  const int provided = feats && !feats->frozen && fx_autoload_provided_quiet(path);
  k->provided = provided;
  return 1;
}

static void fx_autoload_builtin(FxClass *c, sp_sym name, const char *path) {
  fx_autoload_set(c, name, path);
  FxConst *k = fx_const_own(c, name);
  if (k && k->autoload) k->internal = 1;
}

/* The path of the autoload of c for autoload?: NULL for a constant that
   c does not have as an autoload, and for one whose file is loading or has
   run. A constant that is defined is not an autoload, and the search goes
   on past it; *stop is set at an autoload that ends the search. */
static const char *fx_autoload_entry(const FxClass *c, sp_sym name, int *stop) {
  FxConst *k = fx_const_own(c, name);
  if (!k || !k->autoload) return NULL;
  *stop = 1;
  if (fx_const_loader(k) || (k->loading && k->loading->again)) return NULL;
  const char *path = sp_sprintf("%s", k->autoload);   /* (a to_path of $LOAD_PATH can take the autoload away) */
  SP_GC_ROOT_STR(path);
  return fx_autoload_provided(path) ? NULL : path;
}

/* autoload?(name, inherit = true): the path of an autoload that has not
   run, else NULL. With inherit, the search follows the constant lookup:
   each class of the chain of superclasses, then the modules that the class
   includes or prepends, and it ends at the first autoload. */
static const char *fx_autoload_path(const FxClass *c, sp_sym name, int inherit) {
  int stop = 0;
  const char *path = fx_autoload_entry(c, name, &stop);
  if (stop || !inherit) return path;
  for (const FxClass *k = c; k; k = k->super) {
    if (k != c) {
      path = fx_autoload_entry(k, name, &stop);
      if (stop) return path;
    }
    for (const FxEntry *e = k->chain; e; e = e->next) {
      if (e->mod == k || e->bare) continue;
      path = fx_autoload_entry(e->mod, name, &stop);
      if (stop) return path;
    }
  }
  return NULL;
}

/* Loads the file of an autoload constant k of c, and answers the constant
   with its value. When the file raises, or a throw leaves it, the constant
   keeps its autoload, and the next read runs the file again (fx_load_once),
   as in CRuby; the landing goes on with the jump first. When the file does
   not define the constant, or a require loaded it already (a `class Set` in
   the file of Set, which a require runs now), the autoload goes and the
   constant is not defined: NULL. A to_path of $LOAD_PATH can define or remove
   the constant while the file is looked for: the file runs all the same. */
static void fx_autoload_require(const char *path) {
  SP_GC_SAVE();
  sp_RbVal arg = fx_new_string((const uint8_t *)path, strlen(path));
  SP_GC_ROOT_RBVAL(arg);
  fx_send(L.main, "require", 1, &arg);
}

/* The paths whose file an autoload ran. A module statement on another constant that waits for such a file is no
   reopening, and CRuby raises NameError for it. */
static char **fx_autoloaded;
static int fx_nautoloaded, fx_cautoloaded;
static int fx_autoloaded_has(const char *path) {
  for (int i = 0; i < fx_nautoloaded; i++)
    if (!strcmp(fx_autoloaded[i], path)) return 1;
  return 0;
}
static void fx_autoloaded_add(const char *path) {
  if (fx_autoloaded_has(path)) return;
  if (fx_nautoloaded == fx_cautoloaded) fx_autoloaded = realloc(fx_autoloaded, sizeof *fx_autoloaded * (size_t)(fx_cautoloaded = fx_cautoloaded ? fx_cautoloaded * 2 : 8));
  fx_autoloaded[fx_nautoloaded++] = strdup(path);
}

static void fx_loading_clear_copies(const FxLoading *p) {
  if (!p->copied) return;
  for (int i = 0; i < L.nclasses; i++) {
    FxClass *cls = L.classes[i];
    for (int j = 0; j < cls->nconsts; j++)
      if (cls->consts[j].loading == p) cls->consts[j].loading = NULL;
  }
}

static void fx_loading_end(FxLoading *p) {
  fx_loading_clear_copies(p);
  FxLoading **at = &fx_loadings;
  while (*at != p) at = &(*at)->next;
  *at = p->next;
  sp_Mutex_unlock(p->lock);
  free(p->real);
  free(p);
}

static FxConst *fx_const_find(const FxClass *c, sp_sym name, int load);

/* Waits for the fiber that loads autoload constant c::name, then reads the
   constant again: the file may have raised, and the autoload is this one's */
static FxConst *fx_const_wait(const FxClass *c, sp_sym name, const FxConst *k) {
  fx_load_wait(k->loading->lock);
  return fx_const_find(c, name, 1);
}

static FxConst *fx_const_load(FxClass *c, sp_sym name, FxConst *k) {
  if (k->loading) return fx_const_wait(c, name, k);
  /* a copy: the definition of the constant in the file frees k->autoload,
     and the require reads the path after the file ran */
  const char *own = sp_sprintf("%s", k->autoload);
  SP_GC_ROOT_STR(own);
  const int internal = k->internal, priv = k->priv;
  if (!internal) {
    const int provided = fx_autoload_provided(own);
    k = fx_const_own(c, name);
    if (k && k->loading) return fx_const_wait(c, name, k);   /* (a to_path let another thread in) */
    if (provided) return k && !k->autoload ? k : NULL;
  }
  const int waits = k && k->autoload, gone = !k;
  char *path = strdup(waits ? k->autoload : own);
  FxLoading *p = NULL;
  if (waits) {
    p = calloc(1, sizeof *p);
    p->of = c;
    p->c = *k;
    p->c.autoload = NULL;
    p->path = path;
    p->next = fx_loadings;
    fx_loadings = p;
    p->lock = sp_Mutex_new();
    p->fiber = sp_fiber_current_uid();
    (void)sp_Mutex_try_lock(p->lock);   /* (a new mutex: taken at once) */
    k->loading = p;
  }
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    /* a feature that a require provided already runs no require, nor the hook of one */
    if (!internal) {
      if (!fx_autoload_provided(path)) fx_autoload_require(path);
    }
    else if (fx_path_abs(path) || fx_path_explicit_rel(path)) fx_require(NULL, path, 0);
    else fx_require_lib(path);
    sp_exc_top--;
    fx_autoload_ran(path);
    fx_autoloaded_add(path);
    free(path);
  } else {
    FX_TRY_LANDED(depth);
    /* a file that raised leaves the autoload, also where it defined the constant first */
    k = waits ? fx_const_own(c, name) : NULL;
    if (k && k->loading == p) {
      k->loading = NULL;
      k->priv = (uint8_t)priv;
    }
    if (p) fx_loading_end(p);
    free(path);
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    fx_reraise(fx_caught());
  }
  k = fx_const_own(c, name);   /* the file may have grown the table */
  if (p) {
    const int other = k && k->loading && k->loading != p;
    /* the file has run: what it defined is there for the other threads */
    if (k && k->loading == p) {
      if (p->defined) {
        const uint8_t pv = k->priv;
        free((char *)k->autoload);
        *k = p->c;
        k->priv = pv;
      }
      k->loading = NULL;
    }
    fx_loading_end(p);
    /* another fiber loads the file of an autoload that was set while this one ran */
    if (other) return fx_const_find(c, name, 1);
  }
  /* the constant stays private whatever its file did to the visibility */
  if (k && priv && waits) k->priv = 1;
  if (!k && gone) {
    sp_exc_stage_recv(fx_class_box(c));
    sp_exc_stage_name(sp_sym_to_s(name));
    sp_raise_cls("NameError", sp_sprintf("constant %s::%s not defined", c->name, sp_sym_to_s(name)));
  }
  if (!k || !k->autoload) return k;
  free((char *)k->autoload);
  memmove(k, k + 1, sizeof *k * (size_t)(&c->consts[c->nconsts] - (k + 1)));
  c->nconsts--;
  return NULL;
}

/* The own constant of c for a read (load: an autoload loads its file) or
   for defined? (an autoload counts as defined). NULL when c has none. While
   the file of an autoload runs, the constant is the file's definition for
   the loading fiber, and a pending autoload for another thread, which waits
   for it to read. */
static int fx_const_autoload_dead(const FxClass *c, sp_sym name) {
  const FxConst *k = fx_const_own(c, name);
  if (!k || !k->autoload) return 0;
  if (fx_const_loader(k)) return !k->loading->defined;
  return fx_autoload_provided(k->autoload);
}

/* (out of line: a read of a constant that is no autoload stays small) */
static __attribute__((noinline)) FxConst *fx_const_find_autoload(const FxClass *c, sp_sym name, FxConst *k, int load) {
  if (k->loading) {
    if (fx_const_loader(k)) return k->loading->defined ? &k->loading->c : NULL;
    if (!load) return k;
    /* (a require of this fiber runs the file, and waiting would wait for itself) */
    if (fx_autoload_running_here(k->loading, k->autoload)) return NULL;
    return fx_const_load((FxClass *)c, name, k);
  }
  if (load) return fx_const_load((FxClass *)c, name, k);
  /* (a question is false for a provided feature, also where a to_path has just defined the constant, as in CRuby) */
  return fx_autoload_provided(k->autoload) ? NULL : fx_const_own(c, name);
}

static FxConst *fx_const_find(const FxClass *c, sp_sym name, int load) {
  FxConst *k = fx_const_own(c, name);
  if (!k || !k->autoload) return k;
  return fx_const_find_autoload(c, name, k, load);
}

/* A direct subclass of Set includes Set::SubclassCompatible, as CRuby's does (the package defines the module) */
static void fx_set_subclass_compat(FxClass *c) {
  FxClass *s = c->super;
  if (c->is_module || !s || !s->name || strcmp(s->name, "Set") || !s->super || s->nconsts == 0) return;
  FxConst *k = fx_const_own(s, sp_sym_intern("SubclassCompatible"));
  if (!k || k->autoload || k->value.tag != SP_TAG_CLASS) return;
  FxClass *m = fx_class_value(k->value);
  if (m && m->is_module) fx_include_module(c, m);
}

/* ---- class variables ---- */

/* The class variable of c or of its ancestors, the nearest one first;
   *owner is the class that holds it. */
static FxConst *fx_cvar_find(const FxClass *c, sp_sym name, FxClass **owner) {
  for (const FxEntry *e = fx_anc_first(c); e; e = fx_anc_next(e))
    for (int j = 0; j < e->mod->ncvars; j++)
      if (e->mod->cvars[j].name == name) {
        if (owner) *owner = e->mod;
        return &e->mod->cvars[j];
      }
  return NULL;
}

/* The lexical scopes of a place in the body of k, with the scopes outer
   around that body (NULL for the top level). One pair has one node. */
static const FxNest *fx_nest(FxClass *k, const FxNest *outer) {
  for (int i = 0; i < k->nnests; i++)
    if (k->nests[i]->outer == outer) return k->nests[i];
  FxNest *n = malloc(sizeof *n);
  n->klass = k;
  n->outer = outer;
  if (k->nnests == k->nests_cap) {
    k->nests_cap = k->nests_cap ? k->nests_cap * 2 : 2;
    k->nests = realloc(k->nests, sizeof *k->nests * (size_t)k->nests_cap);
  }
  k->nests[k->nnests++] = n;
  return n;
}

/* The lexical scopes that the classes keep: k, then the class around its
   first body, and so on out to the top level. They are the scopes of a
   frame that has none of its own. */
static const FxNest *fx_nest_kept(FxClass *k) {
  if (!k || k == L.object) return NULL;
  return fx_nest(k, k->lexical == k ? NULL : fx_nest_kept(k->lexical));
}

/* The lexical scopes of a frame, the innermost first. A class body, a
   def and a String of an eval give a frame the scopes of the place where
   the code is written. */
static const FxNest *fx_frame_nest(const FxFrame *f) {
  return f->nest ? f->nest : fx_nest_kept(f->cref);
}

/* The class of the class variables of a scope: the lexical class. At the
   top level there is none, as in CRuby. A singleton class has none of its
   own: in the body of `class << self`, @@x is the variable of the scope
   around it, as in CRuby. */
static FxClass *fx_cvar_base(const FxFrame *f) {
  const FxNest *n = fx_frame_nest(f);
  while (n && n->klass->singleton) n = n->outer;
  if (!n || n->klass == L.object) sp_raise_cls("RuntimeError", "class variable access from toplevel");
  return n->klass;
}

static void fx_cvar_check_name(const char *n) {
  if (!(n[0] == '@' && n[1] == '@' && n[2] && !isdigit((unsigned char)n[2])))
    sp_raise_cls("NameError", sp_sprintf("'%s' is not allowed as a class variable name", n));
}

/* Whether k is Set (from packages/set) or a subclass of it. */
static const FxClass *fx_set_base(const FxClass *k);
static int fx_is_set_class(const FxClass *k) {
  return fx_set_base(k) != NULL;
}

/* The class Set of packages/set that k is or inherits from, else NULL. */
static const FxClass *fx_set_base(const FxClass *k) {
  for (; k; k = k->super)
    if (!k->is_module && k->name && !strcmp(k->name, "Set") && k->super == L.object &&
        fx_const_own(k, sp_sym_intern("SubclassCompatible")) != NULL)
      return k;
  return NULL;
}

/* Initializes the internal ivars of a Set allocated without Set#initialize
   (Set.allocate, Marshal.load, or a subclass whose initialize skips super).
   With marshal set, @iter is -1 until the ivars of the `o` record arrive
   (fx_set_fresh), and 0 after. */
static void fx_set_init(sp_RbVal v, int marshal) {
  SP_GC_ROOT_RBVAL(v);
  sp_PolyArray *d = sp_PolyArray_new();
  SP_GC_ROOT(d);
  fx_ivar_set(v, sp_sym_intern("@data"), sp_box_poly_array(d));
  fx_ivar_set(v, sp_sym_intern("@hashes"), sp_box_nil());
  fx_ivar_set(v, sp_sym_intern("@index"), sp_box_nil());
  fx_ivar_set(v, sp_sym_intern("@ident"), sp_box_bool(0));
  fx_ivar_set(v, sp_sym_intern("@iter"), sp_box_int(marshal ? -1 : 0));
}

/* Whether v is a Set that Marshal.load made, before the ivars of its `o`
   record (@iter is -1). The call sets @iter to 0. */
static int fx_set_fresh(sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  sp_sym it = sp_sym_intern("@iter");
  sp_RbVal i = fx_ivar_get(v, it);
  if (i.tag != SP_TAG_INT || i.v.i != -1) return 0;
  fx_ivar_set(v, it, sp_box_int(0));
  return 1;
}

static sp_RbVal fx_cvar_get(FxClass *c, sp_sym name) {
  FxConst *v = fx_cvar_find(c, name, NULL);
  if (!v)
    sp_raise_cls("NameError", sp_sprintf("uninitialized class variable %s in %s", sp_sym_to_s(name), c->name));
  return v->value;
}

/* Writes the class variable where an ancestor holds it, else in c. */
static void fx_cvar_set(FxClass *c, sp_sym name, sp_RbVal v) {
  if (c->frozen) fx_raise_frozen(fx_class_box(c));
  FxConst *k = fx_cvar_find(c, name, NULL);
  if (k) { k->value = v; return; }
  if (c->ncvars == c->cvars_cap) {
    c->cvars_cap = c->cvars_cap ? c->cvars_cap * 2 : 4;
    c->cvars = realloc(c->cvars, sizeof *c->cvars * (size_t)c->cvars_cap);
  }
  c->cvars[c->ncvars++] = (FxConst){ name, v };
}

/* class_variables: the names of c, then of its ancestors (inherit) */
static sp_RbVal fx_cvar_names(const FxClass *c, int inherit) {
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (const FxEntry *e = inherit ? fx_anc_first(c) : c->chain->origin; e; e = inherit ? fx_anc_next(e) : NULL)
    for (int j = 0; j < e->mod->ncvars; j++) {
      sp_RbVal s = sp_box_sym(e->mod->cvars[j].name);
      int seen = 0;
      for (sp_int k = 0; k < a->len; k++) seen |= a->data[k].v.i == s.v.i;
      if (!seen) sp_PolyArray_push(a, s);
    }
  return sp_box_poly_array(a);
}

/* A constant of scope, then one of its ancestors, then a builtin class.
   With top, the lookup goes on to Object and its ancestors. With load, an
   autoload constant loads its file; without, it counts as defined
   (defined?). */
static int fx_const_in_owner(const FxClass *scope, sp_sym name, sp_RbVal *out, const FxClass **priv_owner,
                             int top, int load) {
  if (priv_owner) *priv_owner = NULL;
  /* The own constants of a class or module come before the modules that
     it prepends, the builtin classes of the class among them (String of
     Object, Thread::Queue, Encoding::UTF_8). */
  if (top || scope != L.object) {
    if (!load && fx_const_autoload_dead(scope, name)) return 0;
    FxConst *own = fx_const_find(scope, name, load);
    if (own) {
      if (priv_owner) *priv_owner = own->priv ? scope : NULL;
      *out = own->value;
      return 1;
    }
    /* a builtin class of Object, or one nested in a builtin class or in a
       class of the kernel */
    if (scope == L.object || scope->cls_id < 0 || fx_kernel_cls(scope->cls_id)) {
      FxClass *b = fx_builtin_in(scope, name);
      if (b) { *out = fx_class_box(b); return 1; }
    }
    /* Encoding::UTF_8 and the other constants of Encoding, made at the
       first read */
    if (scope->cls_id < 0 && !strcmp(scope->name, "Encoding") && fx_encoding_const((FxClass *)scope, name, out))
      return 1;
  }
  int has_object = scope == L.object;
  for (const FxEntry *e = fx_anc_first(scope); e && (top || e->mod != L.object); e = fx_anc_next(e)) {
    if (e->mod == scope) continue;
    if (!load && fx_const_autoload_dead(e->mod, name)) return 0;
    FxConst *k = fx_const_find(e->mod, name, load);
    if (k) {
      if (priv_owner) *priv_owner = k->priv ? e->mod : NULL;
      *out = k->value;
      return 1;
    }
    has_object |= e->mod == L.object;
  }
  if (top && (scope == L.object || scope->is_module || has_object)) {
    FxConst *k = fx_const_find(L.object, name, load);
    if (k) {
      if (priv_owner) *priv_owner = k->priv ? L.object : NULL;
      *out = k->value;
      return 1;
    }
    FxClass *b = fx_builtin_in(L.object, name);
    if (b) { *out = fx_class_box(b); return 1; }
  }
  /* a builtin class nested in a builtin ancestor (SubThread < Thread, Queue) */
  for (const FxEntry *e = fx_anc_first(scope); e; e = fx_anc_next(e))
    if (e->mod != scope && e->mod != L.object && (e->mod->cls_id < 0 || fx_kernel_cls(e->mod->cls_id))) {
      FxClass *b = fx_builtin_in(e->mod, name);
      if (b) { *out = fx_class_box(b); return 1; }
    }
  return 0;
}

static int fx_const_in(const FxClass *scope, sp_sym name, sp_RbVal *out, int top, int load) {
  return fx_const_in_owner(scope, name, out, NULL, top, load);
}

static int fx_const_scoped(const FxClass *scope, sp_sym name, sp_RbVal *out) {
  return fx_const_in(scope, name, out, 1, 1);
}

/* fx_const_scoped for defined?: an autoload constant is defined, and its
   file does not load. */
static int fx_const_scoped_peek(const FxClass *scope, sp_sym name, sp_RbVal *out) {
  return fx_const_in(scope, name, out, 1, 0);
}

/* A constant of a path (A::B), as CRuby reads it: the ancestors of A,
   but not Object and its ancestors unless A is Object. Thus M::String of
   a module M is a NameError, and so is a RUBY_ENGINE that only Object
   has. */
static int fx_const_path(const FxClass *scope, sp_sym name, sp_RbVal *out) {
  return fx_const_in(scope, name, out, scope == L.object, 1);
}

static int fx_const_path_checked(const FxClass *scope, sp_sym name, sp_RbVal *out, const FxClass **priv_owner) {
  return fx_const_in_owner(scope, name, out, priv_owner, scope == L.object, 1);
}

/* The module of the private constant that a path (A::B) reaches, else NULL.
   const_get and const_defined? take no notice of private_constant. */
static const FxClass *fx_const_private(const FxClass *scope, sp_sym name) {
  const FxConst *own = fx_const_own(scope, name);
  if (own) return own->priv ? scope : NULL;
  if ((scope == L.object || scope->cls_id < 0 || fx_kernel_cls(scope->cls_id)) && fx_builtin_in(scope, name))
    return NULL;
  sp_RbVal ev;
  if (scope->cls_id < 0 && !strcmp(scope->name, "Encoding") && fx_encoding_const((FxClass *)scope, name, &ev))
    return NULL;
  for (const FxEntry *e = fx_anc_first(scope); e && (scope == L.object || e->mod != L.object); e = fx_anc_next(e)) {
    if (e->mod == scope) continue;
    const FxConst *k = fx_const_own(e->mod, name);
    if (k) return k->priv ? e->mod : NULL;
  }
  return NULL;
}

static void fx_const_raise_private(const FxClass *owner, sp_sym name) {
  sp_exc_stage_recv(fx_class_box((FxClass *)owner));
  sp_exc_stage_name(sp_sym_to_s(name));
  sp_raise_cls("NameError", sp_sprintf("private constant %s referenced",
                                       owner == L.object ? sp_sprintf("Object::%s", sp_sym_to_s(name)) : fx_const_full(owner, name)));
}

static void fx_const_check_private(const FxClass *scope, sp_sym name) {
  const FxClass *owner = fx_const_private(scope, name);
  if (!owner) return;
  fx_const_raise_private(owner, name);
}

/* The own constant of scope for const_get(name, false) and its kin: a constant of the
   program, or a builtin class of Object or of a builtin class. */
static int fx_const_own_read(const FxClass *scope, sp_sym name, sp_RbVal *out, int load) {
  FxConst *k = fx_const_find(scope, name, load);
  if (k) { *out = k->value; return 1; }
  if (scope->cls_id < 0 && !strcmp(scope->name, "Encoding") && fx_encoding_const((FxClass *)scope, name, out)) return 1;
  FxClass *b = NULL;
  if (scope == L.object || scope->cls_id < 0 || fx_kernel_cls(scope->cls_id)) b = fx_builtin_in(scope, name);
  if (!b) return 0;
  *out = fx_class_box(b);
  return 1;
}

/* A constant name starts with an uppercase letter: a byte of ASCII, or the
   character of a UTF-8 sequence whose lowercase differs from it. */
static int fx_const_name_upper(const char *s) {
  unsigned char c = (unsigned char)s[0];
  if (c < 0x80) return isupper(c) != 0;
  size_t n = c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : c >= 0xc0 ? 2 : 0;
  if (!n) return 0;
  char ch[5] = {0};
  for (size_t i = 0; i < n && s[i]; i++) ch[i] = s[i];
  const char *own = sp_str_dup_external(ch);
  SP_GC_ROOT_STR(own);
  return strcmp(sp_str_downcase(own), own) != 0;
}

/* A name that a constant can have: such a letter, then letters, digits and _. */
static int fx_const_name_ok(const char *s) {
  if (!fx_const_name_upper(s) || strlen(s) != sp_str_byte_len(s)) return 0;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++)
    if (*p < 0x80 && !isalnum(*p) && *p != '_') return 0;
  return 1;
}

static __attribute__((noreturn)) void fx_const_wrong_name(const FxClass *scope, const char *s) {
  SP_GC_ROOT_STR(s);
  const char *msg = sp_str_concat(SPL("wrong constant name "), s);
  SP_GC_ROOT_STR(msg);
  sp_exc_stage_recv(fx_class_box((FxClass *)scope));
  sp_exc_stage_name(s);
  sp_raise_cls("NameError", sp_exc_msg_given(msg));
}

/* The path of const_get, const_defined? and const_source_location: each
   segment is read in the module that the segment before it gives. The first
   segment reads the ancestors of the receiver and Object (inherit), the later
   ones the ancestors of their module but not Object, as for A::B. Answers the
   module of the last segment, and the name of that segment in *last; *first
   tells whether the path has one segment. A segment before the last that has
   no constant answers NULL with peek, and raises without. */
static const FxClass *fx_const_walk(const FxClass *scope, const char *path, int is_sym, int inherit, int peek,
                                    sp_sym *last, int *first) {
  SP_GC_ROOT_STR(path);
  if (strlen(path) != sp_str_byte_len(path)) fx_const_wrong_name(scope, path);
  const char *p = path;
  if (!is_sym && p[0] == ':' && p[1] == ':' && p[2]) { scope = L.object; p += 2; }
  *first = 1;
  for (;;) {
    const char *e = p;
    while (*e && !(e[0] == ':' && e[1] == ':')) e++;
    size_t len = (size_t)(e - p);
    if (!len || (*e && (is_sym || !e[2]))) fx_const_wrong_name(scope, path);
    const char *seg = sp_sprintf("%.*s", (int)len, p);
    SP_GC_ROOT_STR(seg);
    if (!fx_const_name_ok(seg)) fx_const_wrong_name(scope, seg);
    sp_sym s = sp_sym_intern(seg);
    if (!*e) { *last = s; return scope; }
    sp_RbVal v;
    int ok = !inherit ? fx_const_own_read(scope, s, &v, 1) : *first ? fx_const_scoped(scope, s, &v) : fx_const_path(scope, s, &v);
    if (!ok && peek) return NULL;
    if (!ok) v = fx_const_missed(scope, s);
    const FxClass *next = fx_class_value(v);
    if (!next) sp_raise_cls("TypeError", sp_sprintf("%s does not refer to class/module", path));
    scope = next;
    p = e + 2;
    *first = 0;
  }
}

/* Module#const_get */
static sp_RbVal fx_const_get_path(const FxClass *scope, const char *path, int is_sym, int inherit) {
  sp_sym s;
  int first;
  scope = fx_const_walk(scope, path, is_sym, inherit, 0, &s, &first);
  sp_RbVal v;
  int ok = !inherit ? fx_const_own_read(scope, s, &v, 1) : first ? fx_const_scoped(scope, s, &v) : fx_const_path(scope, s, &v);
  if (!ok) v = fx_const_missed(scope, s);
  return v;
}

/* A constant as a bare name reads it: the lexical scopes nest from the
   innermost out, then the ancestors of cref, the innermost one, then
   Object. The top level is no scope of nest. Object is one when a place
   is in a body of Object (`class ::Object` in a module) or in a String
   of an eval on it, and its constants then come before those of the
   scopes around, as in CRuby. A builtin class is a constant of Object
   that no table keeps (fx_const_in). A class of the kernel nested in
   another one is in no table too: the kernel names it by its full
   name. */
static int fx_const_lookup_load(const FxNest *nest, const FxClass *cref, sp_sym name, sp_RbVal *out, int load) {
  for (const FxNest *n = nest; n; n = n->outer) {
    /* defined? answers for an autoload of a scope whatever its file did, as in CRuby */
    const FxConst *a = load ? NULL : fx_const_own(n->klass, name);
    if (a && a->autoload && !fx_const_loader(a)) { *out = sp_box_nil(); return 1; }
    FxConst *c = fx_const_find(n->klass, name, load);
    if (c) { *out = c->value; return 1; }
    FxClass *b = NULL;
    if (n->klass == L.object || fx_kernel_cls(n->klass->cls_id)) b = fx_builtin_in(n->klass, name);
    if (b) { *out = fx_class_box(b); return 1; }
  }
  if (fx_const_in(cref, name, out, 1, load)) return 1;
  return fx_const_in(L.object, name, out, 1, load);
}

/* a constant that the code of a frame reads as a bare name */
static int fx_const_lookup_frame(const FxFrame *f, sp_sym name, sp_RbVal *out) {
  return fx_const_lookup_load(fx_frame_nest(f), f->cref, name, out, 1);
}

/* the same for defined?, which loads no file of an autoload */
static int fx_const_lookup_peek(const FxFrame *f, sp_sym name, sp_RbVal *out) {
  return fx_const_lookup_load(fx_frame_nest(f), f->cref, name, out, 0);
}

/* a constant as a bare name with no frame: cref and the scopes that its
   class keeps */
static int fx_const_lookup(const FxClass *cref, sp_sym name, sp_RbVal *out) {
  return fx_const_lookup_load(fx_nest_kept((FxClass *)cref), cref, name, out, 1);
}

/* The class of k that is no singleton class: k itself, else the class of
   the object, or Class or Module for the singleton class of a class or a
   module (rb_class_real). */
static const FxClass *fx_class_real(const FxClass *k) {
  while (k && k->singleton && k->super) k = k->super;
  return k;
}

/* The NameError of a constant that scope does not have: the class or
   module of a path or of const_get, or the scope of the body that reads a
   bare name. The message names the scope when its real class is not
   Object, as CRuby writes it: "A::B" in the body of A, for A::B and for
   A.const_get(:B); "#<Class:A>::B" in the body of `class << A` and in an
   instance_eval String on A. The receiver of the error is the scope
   (NameError#receiver, which did_you_mean reads). */
static __attribute__((noreturn)) void fx_const_missing(const FxClass *scope, sp_sym name) {
  if (!scope) scope = L.object;
  const char *shown = fx_class_real(scope) == L.object ? sp_sym_to_s(name) : fx_const_full(scope, name);
  fx_trace_missing("const#", shown, 0);
  sp_exc_stage_recv(fx_class_box((FxClass *)scope));
  sp_raise_cls("NameError", sp_sprintf("uninitialized constant %s", shown));
}

/* A constant that no lookup found: the const_missing of the program for the
   scope, else the NameError. */
static sp_RbVal fx_const_missed(const FxClass *scope, sp_sym name) {
  if (!scope) scope = L.object;
  FxMethod *m = fx_find_smethod((FxClass *)scope, sp_sym_intern("const_missing"));
  if (!m) fx_const_missing(scope, name);
  sp_RbVal arg = sp_box_sym(name);
  return fx_invoke(m, fx_class_box((FxClass *)scope), 1, &arg);
}

/* ---- objects and instance variables ---- */

static void fx_obj_scan(void *p) {
  FxObject *o = (FxObject *)p;
  if (o->iv) sp_gc_mark(o->iv);
  if (o->iv_order) sp_gc_mark(o->iv_order);
}

static sp_RbVal fx_new_object(FxClass *c) {
  FxObject *o = (FxObject *)sp_gc_alloc(sizeof *o, NULL, fx_obj_scan);
  o->cls_id = c->inst_id;
  o->iv = NULL;
  o->iv_order = NULL;
  return sp_box_obj(o, (int)c->inst_id);
}

/* ---- instances of a subclass of Array ---- */

/* An instance of a class of the program under Array or Hash is its Array
   or Hash, with the class and its ivars after it (FxArraySub, FxHashSub),
   as spinel lays one out (#7449). The runtime sees an Array or a Hash,
   and sp_bsub_cls_fn gives it the class; the walker finds the class by
   the scan function of the heap object. */
static void fx_arysub_scan(void *p) {
  FxArraySub *s = (FxArraySub *)p;
  sp_PolyArray_scan(p);
  sp_mark_rbval(s->t.ivars);
}

static void fx_hashsub_scan(void *p) {
  FxHashSub *s = (FxHashSub *)p;
  sp_PolyPolyHash_scan(p);
  sp_mark_rbval(s->t.ivars);
}

static FxArraySub *fx_arysub_of(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ || v.cls_id != SP_BUILTIN_POLY_ARRAY || !v.v.p) return NULL;
  const sp_gc_hdr *h = (const sp_gc_hdr *)v.v.p - 1;
  return h->scan == fx_arysub_scan ? (FxArraySub *)v.v.p : NULL;
}

static FxHashSub *fx_hashsub_of(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ || v.cls_id != SP_BUILTIN_POLY_POLY_HASH || !v.v.p) return NULL;
  const sp_gc_hdr *h = (const sp_gc_hdr *)v.v.p - 1;
  return h->scan == fx_hashsub_scan ? (FxHashSub *)v.v.p : NULL;
}

/* An instance of a class under String is its String handle, as spinel
   lays one out (sp_String_init_embedded): the runtime sees a String, and
   asks sp_bsub_cls_fn whether it is an instance (sp_poly_is_str_subclass),
   for a to_s that answers a plain String. A plain handle has no scan
   function; the one of an instance marks its ivars. */
static void fx_strsub_scan(void *p) {
  sp_mark_rbval(((FxStrSub *)p)->t.ivars);
}

static FxStrSub *fx_strsub_of(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ || v.cls_id != SP_BUILTIN_STRBUF || !v.v.p) return NULL;
  const sp_gc_hdr *h = (const sp_gc_hdr *)v.v.p - 1;
  return h->scan == fx_strsub_scan ? (FxStrSub *)v.v.p : NULL;
}

static void fx_timesub_scan(void *p) {
  sp_mark_rbval(((FxTimeSub *)p)->t.ivars);
}

static FxTimeSub *fx_timesub_of(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ || v.cls_id != SP_BUILTIN_TIME || !v.v.p) return NULL;
  const sp_gc_hdr *h = (const sp_gc_hdr *)v.v.p - 1;
  return h->scan == fx_timesub_scan ? (FxTimeSub *)v.v.p : NULL;
}

/* The bytes of v on the heap, for ObjectSpace.memsize_of (lib/objspace.rb
   binds it with native_func): the object with its header, which counts the
   buffer of an Array or a Hash, and the bytes of a String. 0 for a value
   with no object, as in CRuby. */
__attribute__((used)) sp_int fx_memsize_of(sp_RbVal v) {
  if (v.tag == SP_TAG_CLASS) return (sp_int)sizeof(FxClass);
  if (v.tag != SP_TAG_OBJ || !v.v.p) return 0;
  sp_int n = (sp_int)sizeof(sp_gc_hdr);
  if (fx_is_string(v)) return n + (sp_int)sizeof(sp_String) + (sp_int)sp_str_byte_len(sp_rbval_string_bytes(v)) + 1;
  if (sp_poly_is_array_kind(v.cls_id) || sp_poly_is_hash_kind(v.cls_id) || fx_is_fx_object(v))
    n += (sp_int)((const sp_gc_hdr *)v.v.p - 1)->size;
  return n;
}

/* The class and the ivars of an instance of a subclass of Array, Hash,
   String or Time, or NULL for any other value. */
static FxSubTail *fx_bsub_tail(sp_RbVal v) {
  FxArraySub *a = fx_arysub_of(v);
  if (a) return &a->t;
  FxHashSub *h = fx_hashsub_of(v);
  if (h) return &h->t;
  FxStrSub *s = fx_strsub_of(v);
  if (s) return &s->t;
  FxTimeSub *tm = fx_timesub_of(v);
  return tm ? &tm->t : NULL;
}

/* The runtime hands a hook an instance of a class under Array, Hash, String
   or Time boxed under its class (sp_poly_bsub_obj); the value of the program
   is the box of its handle. Any other value comes back as it was. */
static sp_RbVal fx_bsub_unview(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ || v.cls_id < FX_CLS_BASE || !v.v.p) return v;
  const sp_gc_hdr *h = (const sp_gc_hdr *)v.v.p - 1;
  if (h->scan == fx_arysub_scan) v.cls_id = SP_BUILTIN_POLY_ARRAY;
  else if (h->scan == fx_hashsub_scan) v.cls_id = SP_BUILTIN_POLY_POLY_HASH;
  else if (h->scan == fx_strsub_scan) v.cls_id = SP_BUILTIN_STRBUF;
  else if (h->scan == fx_timesub_scan) v.cls_id = SP_BUILTIN_TIME;
  return v;
}

/* Whether v is an instance of a class of the program under Array, Hash or
   String that has its own method of the name, or has it undefined */
static int fx_bsub_has(sp_RbVal v, const char *name) {
  if (!fx_bsub_tail(v)) return 0;
  const FxClass *k = fx_class_of(v);
  const FxMethod *m = fx_find_method(k, sp_sym_intern(name));
  return m ? m->owner->cls_id >= FX_CLS_BASE : fx_undef_in(k, sp_sym_intern(name), 0);
}
/* The class of an instance, for the runtime; -1 for a plain value. */
/* The count of the super operators that run now, in any fiber: the frame stack is read only while one runs. */
static int fx_plain_live;

static int fx_hook_bsub_cls(sp_RbVal v) {
  /* the receiver and the argument of a builtin operator that super calls are plain to the runtime while it runs
     in the fiber of the call */
  if (fx_plain_live && v.v.p) {
    const void *const *pl = fx_fs()->plain;
    if (v.v.p == pl[0] || v.v.p == pl[1]) return -1;
  }
  const FxSubTail *t = fx_bsub_tail(v);
  if (t) return (int)t->inst_id;
  int k = fx_kernel_bsub(v);
  /* (the operator hooks get the instance boxed under its class: fx_kernel_unview puts this box back) */
  FxClass *kc = k >= 0 ? fx_class_by_id(k) : NULL;
  if (kc) kc->kernel_box = sp_poly_is_range_kind(v.cls_id) ? SP_BUILTIN_RANGE_SUB : (int)v.cls_id;
  return k;
}

/* A call in compiled code of a method that has a name of a builtin one
   (sp_ext_sub_recv): it runs the builtin method. Where a class of the script
   under Array, Hash, String or Time has its own, or has none by an undef,
   that is another answer than CRuby's, so it is an error. */
static int fx_rs_in(const char *const *list, const char *mn);
static const char *fx_rs_owner(const char *cls, const char *mn);
static void fx_hook_ext_sub_u(sp_RbVal v, const char *name, int typed, const char *at) {
  /* the operators whose hook runs the script's method, beside those that no call asks of (ext_sub_receiver) */
  static const char *const text_or_time[] = { "<", "<=", ">", ">=", NULL };
  static const char *const time[] = { "eql?", "hash", NULL };
  const FxClass *k = fx_class_of(v);
  if (!k || k->cls_id < FX_CLS_BASE) return;
  if (name[0] == '?')   /* the class of a value that is in no variable (ext_sub_class_views) */
    sp_raise_cls("NotImplementedError",
                 sp_sprintf("compiled code asks an object of %s for its class where it has it as %s: put it in a local variable first",
                            k->name, fx_builtin_base(k)->name));
  const char *second = strchr(name, ' ');
  if (second) {   /* two names: "[] []=" of `r[i] op= v`, "method size" of `x.method(:size)` */
    char first[32];
    snprintf(first, sizeof first, "%.*s", (int)(second - name), name);
    fx_hook_ext_sub_u(v, first, typed, at);
    fx_hook_ext_sub_u(v, second + 1, typed, at);
    return;
  }
  const int text = v.cls_id == SP_BUILTIN_STRBUF, time_value = v.cls_id == SP_BUILTIN_TIME;
  if (typed) ;
  else if (((text || time_value) && fx_rs_in(text_or_time, name)) || (time_value && fx_rs_in(time, name)) || (text && !strcmp(name, "<<"))) return;
  const sp_sym nm = sp_sym_intern(name);
  const FxMethod *m = fx_find_method(k, nm);
  const char *base = fx_builtin_base(k)->name;
  if (m ? m->owner->cls_id < FX_CLS_BASE : !fx_undef_in(k, nm, 0)) {
    /* (a method of Enumerable goes over the each of the class) */
    if (strcmp(name, "each") && !strcmp(fx_rs_owner(base, name), "Enumerable")) fx_hook_ext_sub_u(v, "each", typed, at);
    return;
  }
  if (at && m)
    sp_raise_cls("NotImplementedError",
                 sp_sprintf("%s takes a copy of an object of %s, and can run %s#%s on it, not %s#%s of the script: give the method of the script another name",
                            at, k->name, base, name, m->owner->name, name));
  sp_raise_cls("NotImplementedError",
               m ? sp_sprintf("compiled code runs %s#%s on an object of %s, not %s#%s of the script: give the method of the script another name",
                              base, name, k->name, m->owner->name, name)
                 : sp_sprintf("compiled code runs %s#%s on an object of %s, where the script has the method undefined", base, name, k->name));
}
static void fx_hook_ext_sub(sp_RbVal v, const char *name, int typed) {
  FX_HOOKED(fx_hook_ext_sub_u(v, name, typed, NULL));
}
static int fx_ivar_defined(sp_RbVal self, sp_sym name);
static sp_RbVal fx_respond_to(sp_RbVal r, sp_RbVal a, sp_RbVal all);
static int fx_class_inherits(const FxClass *k, const FxClass *o);
/* Whether a copy of v, of class k, answers otherwise than v whether it is an
   instance of mod: the class has mod and its builtin superclass does not */
static int fx_copy_isa_differs(sp_RbVal v, const FxClass *k, const FxClass *mod) {
  return mod && fx_class_inherits(fx_lookup_class(v), mod) && !fx_class_inherits(fx_builtin_base(k), mod);
}
/* ...and whether it responds to the name (NULL: any name) */
static int fx_copy_responds_differs(sp_RbVal v, const FxClass *k, const char *name) {
  static const char *const hook = "respond_to_missing?";
  if (!name) {
    const FxClass *base = fx_builtin_base(k);
    for (const FxEntry *e = fx_anc_first(fx_lookup_class(v)); e && e->mod != base; e = fx_anc_next(e))
      if (e->mod->methods.n) return 1;
    return 0;
  }
  sp_RbVal plain = v.cls_id == SP_BUILTIN_POLY_POLY_HASH ? sp_box_obj(sp_PolyPolyHash_new(), SP_BUILTIN_POLY_POLY_HASH)
                                                         : sp_box_poly_array(sp_PolyArray_new());
  SP_GC_ROOT_RBVAL(plain);
  const int has = sp_poly_truthy(fx_respond_to(plain, sp_box_sym(sp_sym_intern(name)), sp_box_bool(0)));
  const FxClass *lk = fx_lookup_class(v);
  const FxMethod *own = fx_find_method(lk, sp_sym_intern(name));
  if (own && own->owner->cls_id >= FX_CLS_BASE) return has != (own->vis == FX_VIS_PUBLIC);
  if (fx_undef_in(lk, sp_sym_intern(name), 0)) return has;
  own = fx_find_method(lk, sp_sym_intern(hook));
  return !has && own && own->owner->cls_id >= FX_CLS_BASE;
}
/* A question that a compiled method asks of its copy of v (ext_ask): an error
   where v answers it otherwise */
static int fx_ext_sub_asked(sp_RbVal v, const FxClass *k, const char *q, const char **what) {
  const char *name = q + 1;
  if (*q == '<') {
    const FxClass *mod = *name >= '0' && *name <= '9' ? fx_class_by_id(atoi(name)) : fx_builtin(name);
    if (!fx_copy_isa_differs(v, k, mod)) return 0;
    *what = sp_sprintf("whether it is a %s", mod->name);
    return 1;
  }
  if (*q == '=') {
    if (fx_builtin_base(k) != fx_builtin(name)) return 0;
    *what = "for its class";
    return 1;
  }
  if (*q == '?') {
    if (!fx_copy_responds_differs(v, k, *name ? name : NULL)) return 0;
    *what = *name ? sp_sprintf("for respond_to?(:%s)", name) : "for respond_to?";
    return 1;
  }
  if (*name ? !fx_ivar_defined(v, sp_sym_intern(name)) : sp_poly_length(fx_send(v, "instance_variables", 0, NULL)) == 0) return 0;
  *what = *name ? sp_sprintf("for its %s", name) : "for its instance variables";
  return 1;
}
static __attribute__((noreturn)) void fx_ext_sub_ask_raise(sp_RbVal v, const FxClass *k, const char *at, const char *what) {
  const char *base = fx_builtin_base(k)->name;
  sp_raise_cls("NotImplementedError",
               sp_sprintf("%s takes a copy of an object of %s, and can ask it %s, which a plain %s answers otherwise: give it a plain %s (%s)",
                          at, k->name, what, base, base, v.cls_id == SP_BUILTIN_POLY_POLY_HASH ? "to_h" : "to_a"));
}
static void fx_ext_sub_isa_u(sp_RbVal v, sp_RbVal mod, const char *at) {
  if (v.tag != SP_TAG_OBJ || v.cls_id >= 0 || !v.v.p) return;
  const FxClass *k = fx_class_of(v);
  if (!k || k->cls_id < FX_CLS_BASE) return;
  if (mod.tag == SP_TAG_CLASS ? fx_copy_isa_differs(v, k, fx_class_value(mod)) : mod.tag == SP_TAG_OBJ)
    fx_ext_sub_ask_raise(v, k, at, mod.tag == SP_TAG_CLASS ? sp_sprintf("whether it is a %s", sp_class_val_name(mod)) : "for its class");
}
static void fx_hook_ext_sub_isa(sp_RbVal v, sp_RbVal mod, const char *at) { FX_HOOKED(fx_ext_sub_isa_u(v, mod, at)); }
/* The same for an argument that the compiled method `at` has as a copy: each
   name that it can call on it (sp_ext_sub_pass_fn) */
static sp_RbVal fx_ext_sub_pass_u(sp_RbVal v, sp_RbVal copy, const char *at, const char *const *names, int kept) {
  if (v.tag != SP_TAG_OBJ || v.cls_id >= 0 || !v.v.p) return sp_box_nil();
  const FxClass *k = fx_class_of(v);
  if (!k || k->cls_id < FX_CLS_BASE) return sp_box_nil();
  for (; *names; names++) {
    const char *what = NULL;
    if (**names != 1) fx_hook_ext_sub_u(v, *names, 1, at);
    else if (fx_ext_sub_asked(v, k, *names + 1, &what)) fx_ext_sub_ask_raise(v, k, at, what);
  }
  const int hash = v.cls_id == SP_BUILTIN_POLY_POLY_HASH;
  if (kept == 2) fx_ext_sub_ask_raise(v, k, at, "for its class");
  if (kept) {
    const char *base = fx_builtin_base(k)->name;
    sp_raise_cls("NotImplementedError",
                 sp_sprintf("%s takes a copy of an object of %s, and can keep it or hand it on as a plain %s, with no class %s: give it a plain %s (%s)",
                            at, k->name, base, k->name, base, hash ? "to_h" : "to_a"));
  }
  if (copy.tag != SP_TAG_OBJ) return sp_box_nil();
  if (sp_poly_frozen(v)) sp_poly_freeze(copy);
  return hash ? sp_box_obj(sp_PolyPolyHash_dup((sp_PolyPolyHash *)v.v.p), SP_BUILTIN_POLY_POLY_HASH)
              : sp_box_poly_array(sp_PolyArray_dup((sp_PolyArray *)v.v.p));
}
static sp_RbVal fx_hook_ext_sub_pass(sp_RbVal v, sp_RbVal copy, const char *at, const char *const *names, int kept) {
  sp_RbVal was = sp_box_nil();
  FX_HOOKED(was = fx_ext_sub_pass_u(v, copy, at, names, kept));
  return was;
}
/* Whether Arrays or Hashes a and b hold the same, a Hash in the same order */
static int fx_same_contents(sp_RbVal a, sp_RbVal b, int hash) {
  if (!sp_poly_eq(a, b)) return 0;
  if (!hash) return 1;
  const sp_PolyPolyHash *x = (const sp_PolyPolyHash *)a.v.p, *y = (const sp_PolyPolyHash *)b.v.p;
  for (sp_int i = 0; i < SP_HLEN(x); i++)
    if (!sp_poly_eq(x->keys[x->order[i]], y->keys[y->order[i]])) return 0;
  return 1;
}
/* The object v, in place of the result r of a compiled method, which is the
   copy that it had of v (sp_ext_sub_back_fn): what the method changed in the
   copy is stored in v. */
static sp_RbVal fx_ext_sub_back_u(sp_RbVal v, sp_RbVal was, sp_RbVal r) {
  const int hash = v.cls_id == SP_BUILTIN_POLY_POLY_HASH;
  /* (boxed as a plain one: no method of the script runs) */
  sp_RbVal now = hash ? sp_box_obj(sp_poly_as_poly_poly_hash(r), SP_BUILTIN_POLY_POLY_HASH) : sp_box_poly_array(sp_poly_as_poly_array(r));
  SP_GC_ROOT_RBVAL(now);
  sp_RbVal own = hash ? sp_box_obj(sp_PolyPolyHash_dup((sp_PolyPolyHash *)v.v.p), SP_BUILTIN_POLY_POLY_HASH)
                      : sp_box_poly_array(sp_PolyArray_dup((sp_PolyArray *)v.v.p));
  SP_GC_ROOT_RBVAL(own);
  if (fx_same_contents(now, was, hash)) return v;
  if (!fx_same_contents(own, was, hash))
    sp_raise_cls("NotImplementedError",
                 sp_sprintf("an object of %s changed while a compiled method changed its copy of it: give the method a plain %s (%s)",
                            fx_class_of(v)->name, hash ? "Hash" : "Array", hash ? "to_h" : "to_a"));
  if (hash) sp_PolyPolyHash_replace((sp_PolyPolyHash *)v.v.p, (sp_PolyPolyHash *)now.v.p);
  else sp_PolyArray_replace((sp_PolyArray *)v.v.p, (sp_PolyArray *)now.v.p);
  return v;
}
static sp_RbVal fx_hook_ext_sub_back(sp_RbVal v, sp_RbVal was, sp_RbVal r) {
  sp_RbVal out = r;
  FX_HOOKED(out = fx_ext_sub_back_u(v, was, r));
  return out;
}

/* The builtin class under k other than Object and BasicObject, or NULL. */
static const FxClass *fx_builtin_base(const FxClass *k) {
  for (const FxClass *s = k->super; s; s = s->super)
    if (s->cls_id < 0 && s != L.object && strcmp(s->name, "BasicObject")) return s;
  return NULL;
}

static int fx_is_array_class(const FxClass *k) {
  const FxClass *b = fx_builtin_base(k);
  return b && !strcmp(b->name, "Array");
}

static int fx_is_hash_class(const FxClass *k) {
  const FxClass *b = fx_builtin_base(k);
  return b && !strcmp(b->name, "Hash");
}

/* A new empty instance of k, a subclass of Array. */
static sp_RbVal fx_arysub_new(FxClass *k) {
  FxArraySub *s = (FxArraySub *)sp_gc_alloc(sizeof *s, NULL, fx_arysub_scan);
  s->a.data = s->a.inl;
  s->a.cap = SP_POLYARR_INLINE;
  s->a.len = 0;
  s->a.frozen = 0;
  s->a.head = 0;
  s->t.inst_id = k->inst_id;
  s->t.ivars = sp_box_nil();
  return sp_box_obj(s, SP_BUILTIN_POLY_ARRAY);
}

/* A new empty instance of k, a subclass of Hash, with the finalizer of a
   Hash for its tables. */
static sp_RbVal fx_hashsub_new(FxClass *k) {
  FxHashSub *s = (FxHashSub *)sp_gc_alloc(sizeof *s, sp_PolyPolyHash_fin, fx_hashsub_scan);
  s->t.inst_id = k->inst_id;
  s->t.ivars = sp_box_nil();
  sp_PolyPolyHash_init_embedded(&s->h);
  return sp_box_obj(s, SP_BUILTIN_POLY_POLY_HASH);
}

static int fx_is_string_class(const FxClass *k) {
  const FxClass *b = fx_builtin_base(k);
  return b && !strcmp(b->name, "String");
}

static int fx_is_time_class(const FxClass *k) {
  const FxClass *b = fx_builtin_base(k);
  return b && !strcmp(b->name, "Time");
}

static int fx_bsub_cls_id(const FxClass *k) {
  return fx_is_array_class(k) ? SP_BUILTIN_POLY_ARRAY
       : fx_is_hash_class(k) ? SP_BUILTIN_POLY_POLY_HASH
       : fx_is_string_class(k) ? SP_BUILTIN_STRBUF
       : SP_BUILTIN_TIME;
}

/* Whether an instance of k is its Array, Hash, String or Time (fx_bsub_new). */
static int fx_is_bsub_class(const FxClass *k) {
  return fx_is_array_class(k) || fx_is_hash_class(k) || fx_is_string_class(k) || fx_is_time_class(k);
}

/* A new empty instance of k, a subclass of String, with the finalizer of
   a String handle for its bytes. */
static sp_RbVal fx_strsub_new(FxClass *k) {
  FxStrSub *s = (FxStrSub *)sp_gc_alloc(sizeof *s, sp_String_fin, fx_strsub_scan);
  s->t.inst_id = k->inst_id;
  s->t.ivars = sp_box_nil();
  sp_String_init_embedded(&s->s);
  return sp_box_obj(s, SP_BUILTIN_STRBUF);
}

/* The bytes and the encoding of the String from into the instance to. */
static void fx_strsub_fill(sp_RbVal to, sp_RbVal from) {
  SP_GC_ROOT_RBVAL(to);
  const char *bytes = sp_poly_to_s(from);
  SP_GC_ROOT_STR(bytes);
  sp_String_set_bin_enc(&((FxStrSub *)to.v.p)->s, bytes);
}

/* -s and +s of an instance of a subclass of String: a String of the same
   class with the same bytes, and with no ivars and no singleton methods,
   as CRuby's str_duplicate */
static sp_RbVal fx_strsub_bare_copy(sp_RbVal v, const FxStrSub *from) {
  SP_GC_ROOT_RBVAL(v);
  FxStrSub *s = (FxStrSub *)sp_gc_alloc(sizeof *s, sp_String_fin, fx_strsub_scan);
  s->t.inst_id = from->t.inst_id;
  s->t.ivars = sp_box_nil();
  sp_String_init_embedded(&s->s);
  sp_RbVal to = sp_box_obj(s, SP_BUILTIN_STRBUF);
  fx_strsub_fill(to, v);
  return to;
}

/* String#initialize on an instance (super in its initialize, or a class
   with none): the bytes of String.new with the same arguments. */
static void fx_strsub_init(sp_RbVal v, int argc, sp_RbVal *argv, const FxBlock *blk) {
  SP_GC_ROOT_RBVAL(v);
  sp_RbVal plain = fx_send_b(fx_class_box(fx_builtin("String")), "new", argc, argv, blk);
  SP_GC_ROOT_RBVAL(plain);
  fx_strsub_fill(v, plain);
}

/* A new empty instance of k, a subclass of Time (the epoch, local). */
static sp_RbVal fx_timesub_new(FxClass *k) {
  FxTimeSub *s = (FxTimeSub *)sp_gc_alloc(sizeof *s, NULL, fx_timesub_scan);
  s->t.inst_id = k->inst_id;
  s->t.ivars = sp_box_nil();
  sp_Time_init_embedded(&s->tm);
  s->inited = 0;
  return sp_box_obj(s, SP_BUILTIN_TIME);
}

static sp_RbVal fx_timesub_wrap(FxClass *k, const sp_Time *src) {
  sp_Time copy = *src;
  sp_RbVal v = fx_timesub_new(k);
  FxTimeSub *s = (FxTimeSub *)v.v.p;
  s->tm = copy;
  s->inited = 1;
  return v;
}

static void fx_timesub_check(sp_RbVal v) {
  const FxTimeSub *sub = fx_timesub_of(v);
  if (sub && !sub->inited)
    sp_raise_cls("TypeError", sp_sprintf("uninitialized %s", fx_class_of(v)->name));
}

/* two Times that the runtime compares itself */
static void fx_hook_time_cmp_check(sp_RbVal a, sp_RbVal b) {
  fx_timesub_check(a);
  fx_timesub_check(b);
}

/* Time#initialize and #initialize_copy on a frozen instance: TypeError for
   an uninitialized one, else FrozenError. */
static void fx_timesub_check_frozen(sp_RbVal v) {
  if (!sp_gc_is_frozen(v.v.p)) return;
  fx_timesub_check(v);
  fx_raise_frozen(v);
}

static void fx_timesub_copy_init(sp_RbVal dst_v, sp_RbVal src_v) {
  if (dst_v.v.p == src_v.v.p) return;
  fx_timesub_check_frozen(dst_v);
  if (fx_class_of(src_v) != fx_class_of(dst_v))
    sp_raise_cls("TypeError", "initialize_copy should take same class object");
  FxTimeSub *dst = (FxTimeSub *)dst_v.v.p;
  if (dst->inited)
    sp_raise_cls("TypeError", sp_sprintf("already initialized %s", fx_class_of(dst_v)->name));
  fx_timesub_check(src_v);
  dst->tm = *(const sp_Time *)src_v.v.p;
  dst->inited = 1;
}

/* Time#initialize on an instance (super in its initialize, or a class
   with none): native Time construction with the same arguments. */
static void fx_timesub_init(sp_RbVal v, int argc, sp_RbVal *argv, const FxBlock *blk) {
  (void)blk;
  FxTimeSub *s = (FxTimeSub *)v.v.p;
  if (s->inited && !sp_gc_is_frozen(v.v.p))
    sp_raise_cls("TypeError", sp_sprintf("already initialized %s", fx_class_of(v)->name));
  SP_GC_ROOT_RBVAL(v);
  sp_RbVal plain = sp_box_nil();
  if (!fx_time_class(fx_builtin("Time"), "new", argc, argv, &plain)) {
    if (argc > 0 && fx_is_hash(argv[argc - 1]) && argv[argc - 1].v.p == L.kwhash)
      sp_raise_cls("ArgumentError", "unknown keyword");
    fx_arity_error(argc, 0, 7, 0);
  }
  fx_timesub_check_frozen(v);
  s = (FxTimeSub *)v.v.p;
  if (s->inited)
    sp_raise_cls("TypeError", sp_sprintf("already initialized %s", fx_class_of(v)->name));
  s->tm = *(const sp_Time *)plain.v.p;
  s->inited = 1;
}

/* A new empty instance of k, a subclass of Array, Hash, String or Time. */
static sp_RbVal fx_bsub_new(FxClass *k) {
  if (fx_is_array_class(k)) return fx_arysub_new(k);
  if (fx_is_hash_class(k)) return fx_hashsub_new(k);
  if (fx_is_string_class(k)) return fx_strsub_new(k);
  return fx_timesub_new(k);
}

/* Array#initialize on an instance (super in its initialize, or a class
   with none): the elements of Array.new with the same arguments. */
static void fx_arysub_init(sp_RbVal v, int argc, sp_RbVal *argv, const FxBlock *blk) {
  SP_GC_ROOT_RBVAL(v);
  sp_RbVal plain = fx_send_b(fx_class_box(fx_builtin("Array")), "new", argc, argv, blk);
  SP_GC_ROOT_RBVAL(plain);
  FxArraySub *s = (FxArraySub *)v.v.p;
  s->a.len = 0;
  sp_int n = sp_poly_length(plain);
  for (sp_int i = 0; i < n; i++) sp_PolyArray_push(&s->a, sp_poly_arr_get(plain, i));
}

/* The entries and the default of the Hash from into the instance to; one with no entries yet takes them as stored,
   with no hash of a key computed again. */
static void fx_hashsub_fill(sp_RbVal to, sp_RbVal from) {
  SP_GC_ROOT_RBVAL(to);
  SP_GC_ROOT_RBVAL(from);
  sp_PolyPolyHash *h = &((FxHashSub *)to.v.p)->h;
  sp_PolyPolyHash *o = (sp_PolyPolyHash *)from.v.p;
  sp_gc_wb(h);
  h->default_v = o->default_v;
  h->dproc = o->dproc;
  h->dproc_self = o->dproc_self;
  h->ident = o->ident;
  if (h->len) {
    for (sp_int i = 0; i < SP_HLEN(o); i++) sp_PolyPolyHash_set(h, o->keys[o->order[i]], o->vals[o->order[i]]);
    return;
  }
  while (h->cap < sp_hash_cap_for(SP_HLEN(o))) sp_PolyPolyHash_grow(h);
  for (sp_int i = 0; i < SP_HLEN(o); i++) {
    sp_int from_i = o->order[i], at = (sp_int)(o->hs[from_i] & h->mask);
    while (h->occ[at]) at = (at + 1) & h->mask;
    h->keys[at] = o->keys[from_i];
    h->vals[at] = o->vals[from_i];
    h->hs[at] = o->hs[from_i];
    h->occ[at] = TRUE;
    SP_HORD_APPEND(h, at, at);
  }
}

/* Hash#initialize on an instance: the default of Hash.new with the same
   arguments and block. */
static void fx_hashsub_init(sp_RbVal v, int argc, sp_RbVal *argv, const FxBlock *blk) {
  SP_GC_ROOT_RBVAL(v);
  sp_RbVal plain = fx_send_b(fx_class_box(fx_builtin("Hash")), "new", argc, argv, blk);
  SP_GC_ROOT_RBVAL(plain);
  fx_hashsub_fill(v, plain);
}

/* A new instance of the class of v with the ivars of v (dup, merge). */
static sp_RbVal fx_bsub_like(sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  const FxSubTail *t = fx_bsub_tail(v);
  FxClass *k = fx_class_by_id(t->inst_id);
  sp_RbVal c = fx_bsub_new(k);
  SP_GC_ROOT_RBVAL(c);
  if (t->ivars.tag == SP_TAG_NIL) return c;
  /* the hidden object of the ivars, with the same slots */
  sp_RbVal iv = fx_new_object(k);
  SP_GC_ROOT_RBVAL(iv);
  const FxObject *from = (const FxObject *)t->ivars.v.p;
  if (from->iv) {
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    for (sp_int i = 0; i < from->iv->len; i++) sp_PolyArray_push(a, from->iv->data[i]);
    FxObject *to = (FxObject *)iv.v.p;
    sp_gc_wb(to);
    to->iv = a;
    if (from->iv_order) {
      sp_IntArray *ord = sp_IntArray_dup(from->iv_order);
      sp_gc_wb(to);
      to->iv_order = ord;
    }
  }
  sp_gc_wb(c.v.p);
  fx_bsub_tail(c)->ivars = iv;
  return c;
}

static sp_RbVal fx_clone_kwargs(sp_RbVal h);

/* dup and clone of an instance: the class, the elements and the ivars. */
static sp_RbVal fx_bsub_copy_kw(sp_RbVal v, int clone, sp_RbVal kw) {
  SP_GC_ROOT_RBVAL(v);
  SP_GC_ROOT_RBVAL(kw);
  sp_RbVal c = fx_bsub_like(v);
  SP_GC_ROOT_RBVAL(c);
  const FxArraySub *s = fx_arysub_of(v);
  if (s) {
    for (sp_int i = 0; i < s->a.len; i++) sp_PolyArray_push(&((FxArraySub *)c.v.p)->a, s->a.data[i]);
    if (clone && s->a.frozen) ((FxArraySub *)c.v.p)->a.frozen = 1;
  } else if (fx_strsub_of(v)) {
    fx_strsub_fill(c, v);
    if (clone && sp_String_is_frozen((sp_String *)v.v.p)) sp_String_freeze((sp_String *)c.v.p);
  } else if (fx_timesub_of(v)) {
    sp_RbVal fz = kw.tag != SP_TAG_NIL ? fx_clone_kwargs(kw) : sp_box_nil();
    if (clone) fx_singleton_copy(v, c);
    FxClass *lk = fx_lookup_class(c);
    const char *hook = clone ? "initialize_clone" : "initialize_dup";
    /* (an undefined hook is sent too: NoMethodError, with no fallback) */
    if (fx_find_method(lk, sp_sym_intern(hook)) || fx_undef_in(lk, sp_sym_intern(hook), 0)) {
      sp_RbVal av[2] = { v, kw };
      if (fz.tag != SP_TAG_NIL) L.kwhash = kw.v.p;
      fx_send(c, hook, fz.tag != SP_TAG_NIL ? 2 : 1, av);
    } else if (fx_find_method(lk, sp_sym_intern("initialize_copy")) || fx_undef_in(lk, sp_sym_intern("initialize_copy"), 0)) {
      fx_send(c, "initialize_copy", 1, &v);
    } else {
      fx_timesub_copy_init(c, v);
    }
    if (clone && (fz.tag == SP_TAG_NIL ? sp_gc_is_frozen(v.v.p) : fz.v.b)) sp_gc_freeze(c.v.p);
  } else {
    fx_hashsub_fill(c, v);
  }
  return c;
}

static sp_RbVal fx_bsub_copy(sp_RbVal v, int clone) {
  return fx_bsub_copy_kw(v, clone, sp_box_nil());
}

/* The slot cache: one entry for each (class, name) slot. A slot of a class
   never moves, so an entry stays right; a miss of the list is not kept,
   since a later set adds the slot. */
#define FX_ICACHE_SIZE 4096
static struct {
  const FxClass *c;
  sp_sym name;
  int slot;
} fx_icache[FX_ICACHE_SIZE];

static int fx_ivar_slot(FxClass *c, sp_sym name, int create) {
  size_t h = (((uintptr_t)c >> 4) ^ ((size_t)name * 2654435761u)) & (FX_ICACHE_SIZE - 1);
  if (fx_icache[h].c == c && fx_icache[h].name == name) return fx_icache[h].slot;
  int slot = -1;
  for (int i = 0; i < c->nivars; i++)
    if (c->ivars[i] == name) { slot = i; break; }
  if (slot < 0) {
    if (!create) return -1;
    if (c->nivars == c->ivars_cap) {
      c->ivars_cap = c->ivars_cap ? c->ivars_cap * 2 : 8;
      c->ivars = realloc(c->ivars, sizeof *c->ivars * (size_t)c->ivars_cap);
    }
    c->ivars[c->nivars] = name;
    slot = c->nivars++;
  }
  fx_icache[h].c = c;
  fx_icache[h].name = name;
  fx_icache[h].slot = slot;
  return slot;
}

static sp_RbVal fx_ivar_holder(sp_RbVal self) {
  if (fx_is_fx_object(self)) return self;
  /* an instance of a subclass of Array or Hash keeps its ivars after it */
  FxSubTail *sub = fx_bsub_tail(self);
  if (sub) {
    if (sub->ivars.tag == SP_TAG_NIL) {
      SP_GC_ROOT_RBVAL(self);
      /* an object of the class itself, so that the slots are the class's */
      sp_RbVal holder = fx_new_object(fx_class_by_id(sub->inst_id));
      sp_gc_wb(self.v.p);
      sub->ivars = holder;
    }
    return sub->ivars;
  }
  if (self.tag != SP_TAG_CLASS) return sp_box_nil();
  FxClass *c = fx_class_value(self);
  if (!c) return sp_box_nil();
  if (c->ivar_obj.tag == SP_TAG_NIL) c->ivar_obj = fx_new_object(fx_builtin("Object"));
  return c->ivar_obj;
}

/* ---- the ivars of an object of the kernel ----

   spinel writes a table for the default inspect into the kernel
   (sp_insp_tab): the field of each ivar and its kind. tools/ivar_gen.rb
   writes a box for each kind (fx_iv_box). An ivar that the object has not
   set reads as nil, and instance_variables leaves it out.

   An ivar with no field is one that the kernel does not name: a method
   that the walker runs on the object sets it (`@memo ||= ...` in a file
   that the program loads). Such an ivar lives in the table of the object
   in the runtime (sp_bivar), with the ivars that a computed
   instance_variable_set of the kernel adds. */

#ifdef FX_KERNEL_IVARS
/* The row of an object of the kernel, or NULL for any other value. */
static const sp_insp_cls *fx_kernel_ivrow(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ || !v.v.p || !fx_kernel_cls(v.cls_id)) return NULL;
  const sp_insp_cls *d = v.cls_id < FX_KERNEL_NINSP ? sp_insp_tab[v.cls_id] : NULL;
  if (!d) fx_gap("the ivars of an object of the kernel whose class defines inspect");
  return d;
}

static sp_RbVal fx_kernel_iv_value(const sp_insp_iv *v, char *o) {
  void *s = o + v->off;
  if (v->obj == 2) return sp_box_nullable_obj_dyn(*(void **)s, v->arg);
  if (v->obj) return *(void **)s ? sp_box_obj(*(void **)s, v->arg) : sp_box_nil();
  return fx_iv_box[v->arg](s, v->nb >= 0 ? (const uint8_t *)(o + v->nb) : NULL);
}

static sp_RbVal fx_kernel_ivar_get(const sp_insp_cls *d, sp_RbVal self, sp_sym name) {
  char *o = (char *)self.v.p;
  const char *nm = sp_sym_to_s(name);
  for (int i = 0; i < d->niv; i++) {
    const sp_insp_iv *v = &d->ivs[i];
    if (strcmp(sp_insp_pool + v->name, nm)) continue;
    return d->any1 && !sp_insp_set(v, o) ? sp_box_nil() : fx_kernel_iv_value(v, o);
  }
  return sp_bivar_get(self, name);
}

/* whether the ivar is a field of the object */
static int fx_kernel_iv_field(const sp_insp_cls *d, sp_sym name) {
  const char *nm = sp_sym_to_s(name);
  for (int i = 0; i < d->niv; i++)
    if (!strcmp(sp_insp_pool + d->ivs[i].name, nm)) return 1;
  return 0;
}

/* whether the object has the ivar: a field that is not nil, or a name in
   the table of the object */
static int fx_kernel_ivar_defined(const sp_insp_cls *d, sp_RbVal self, sp_sym name) {
  if (fx_kernel_iv_field(d, name)) return fx_kernel_ivar_get(d, self, name).tag != SP_TAG_NIL;
  return sp_bivar_defined(self, name);
}

/* the names of the ivars that the object has set, in the order of inspect */
static sp_RbVal fx_kernel_ivars(const sp_insp_cls *d, sp_RbVal self) {
  char *o = (char *)self.v.p;
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  int ix[d->niv > 0 ? d->niv : 1];
  int n = d->niv;
  if (d->ranked) n = d->order(o, ix);
  else for (int i = 0; i < n; i++) ix[i] = i;
  for (int k = 0; k < n; k++) {
    const sp_insp_iv *v = &d->ivs[ix[k]];
    if (d->any1 && !d->ranked && !sp_insp_set(v, o)) continue;
    sp_PolyArray_push(a, sp_box_sym(sp_sym_intern(sp_insp_pool + v->name)));
  }
  /* the ivars with no field come after the fields */
  sp_PolyArray *more = sp_bivar_list(self);
  SP_GC_ROOT(more);
  for (sp_int i = 0; i < more->len; i++) sp_PolyArray_push(a, more->data[i]);
  return sp_box_poly_array(a);
}
#endif

/* Whether the ivars of self live in the map of the runtime (sp_bivar):
   an Array, a Hash, a String with a handle, a Random, a Proc or an exception, as in a
   program that spinel compiles. The map does not keep the value alive.
   A class value keeps its ivars in a hidden object
   (fx_ivar_holder), and an object of the program in its slots. */
static int fx_ivar_in_map(sp_RbVal self, sp_RbVal holder) {
  if (fx_is_fx_object(holder) && !fx_is_native_obj(holder)) return 0;
  return self.tag == SP_TAG_OBJ && self.v.p && sp_bivar_keyed(self);
}

static sp_RbVal fx_ivar_get(sp_RbVal self, sp_sym name) {
#ifdef FX_KERNEL_IVARS
  const sp_insp_cls *d = fx_kernel_ivrow(self);
  if (d) return fx_kernel_ivar_get(d, self, name);
#endif
  sp_RbVal h = fx_ivar_holder(self);
  if (fx_ivar_in_map(self, h)) return sp_bivar_get(self, name);
  if (!fx_is_fx_object(h) || fx_is_native_obj(h)) return sp_box_nil();
  FxObject *o = (FxObject *)h.v.p;
  int slot = fx_ivar_slot(fx_class_by_id(o->cls_id), name, 0);
  if (slot < 0 || !o->iv || slot >= o->iv->len || fx_ivar_gone(o->iv->data[slot])) return sp_box_nil();
  return o->iv->data[slot];
}

/* Whether self has the ivar: its slot is there, as instance_variables
   lists it. An ivar of a kernel object is there when it is not nil. */
static int fx_ivar_defined(sp_RbVal self, sp_sym name) {
#ifdef FX_KERNEL_IVARS
  const sp_insp_cls *d = fx_kernel_ivrow(self);
  if (d) return fx_kernel_ivar_defined(d, self, name);
#endif
  sp_RbVal h = fx_ivar_holder(self);
  if (fx_ivar_in_map(self, h)) return sp_bivar_defined(self, name);
  if (!fx_is_fx_object(h) || fx_is_native_obj(h)) return 0;
  FxObject *o = (FxObject *)h.v.p;
  int slot = fx_ivar_slot(fx_class_by_id(o->cls_id), name, 0);
  return slot >= 0 && o->iv && slot < o->iv->len && !fx_ivar_gone(o->iv->data[slot]);
}

/* The FrozenError of a write to a frozen value, as CRuby words it. */
static __attribute__((noreturn)) void fx_raise_frozen(sp_RbVal self) {
  SP_GC_ROOT_RBVAL(self);
  const char *msg = sp_sprintf("can't modify frozen %s: %s", fx_class_of(self)->name, sp_poly_inspect(self));
  sp_exc_stage_recv(self);
  sp_raise_cls("FrozenError", msg);
}

#ifdef FX_KERNEL_IVARS
/* Writes v to the field of the ivar of an object of the kernel, as the
   compiled code does: the store, then the write barrier. 1 for a write,
   0 for a field with no write. A value that does not fit the C type of
   the field raises TypeError, with no conversion. The fields with no
   write:
   - an Array, a Hash, and each other kind that tools/ivar_gen.rb has no
     write for
   - an object of a class with subclasses in use (obj 2), and an Array of
     objects (obj 3)
   - in a class that keeps the order of the first writes (ranked), an
     ivar that the object has not set: the table has no way to the order
   nil does not fit a field that is a pointer. The compiled code calls a
   method on a pointer that it holds as never nil with no test, and the
   table does not tell which pointer that is. */
static int fx_kernel_ivar_put(const sp_insp_cls *d, sp_RbVal self, sp_sym name, sp_RbVal v) {
  char *o = (char *)self.v.p;
  const char *nm = sp_sym_to_s(name);
  for (int i = 0; i < d->niv; i++) {
    const sp_insp_iv *f = &d->ivs[i];
    if (strcmp(sp_insp_pool + f->name, nm)) continue;
    if (sp_gc_is_frozen(o)) fx_raise_frozen(self);
    if (d->ranked) {
      int ix[d->niv], set = 0;
      const int n = d->order(o, ix);
      for (int k = 0; k < n; k++) set |= ix[k] == i;
      if (!set) return 0;
    }
    void *s = o + f->off;
    int put;
    if (f->obj == 1) {
      put = v.tag == SP_TAG_OBJ && v.v.p && (int)v.cls_id == f->arg;
      if (put) *(void **)s = v.v.p;
    } else if (f->obj) {
      put = -1;
    } else {
      put = fx_iv_put[f->arg](s, f->nb >= 0 ? (uint8_t *)(o + f->nb) : NULL, v);
    }
    if (put < 0) return 0;
    if (!put)
      sp_raise_cls("TypeError", sp_sprintf("%s of a native %s takes no %s", nm, sp_poly_class_name(self),
                                           v.tag == SP_TAG_NIL ? "nil" : sp_poly_class_name(v)));
    if (f->set == SP_INSP_SET_FLAG) *(sp_bool *)(o + f->setoff) = 1;
    sp_gc_wb_stored(o);
    return 1;
  }
  return 0;
}
#endif

static void fx_ivar_set(sp_RbVal self, sp_sym name, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(self);
  SP_GC_ROOT_RBVAL(v);
  /* An object of the kernel keeps an ivar that the kernel names in a
     field of a C type. The walker writes the field when the value fits
     that type (fx_kernel_ivar_put). An ivar with no field goes to the
     table of the object. A class with an inspect of its own has no row,
     so the walker does not know its fields. */
#ifdef FX_KERNEL
  if (self.tag == SP_TAG_OBJ && fx_kernel_cls(self.cls_id)) {
#ifdef FX_KERNEL_IVARS
    const sp_insp_cls *d = self.v.p && self.cls_id < FX_KERNEL_NINSP ? sp_insp_tab[self.cls_id] : NULL;
    if (d && !fx_kernel_iv_field(d, name)) {
      sp_bivar_set(self, name, v);
      return;
    }
    if (d && fx_kernel_ivar_put(d, self, name, v)) return;
#endif
    sp_raise_cls("NotImplementedError",
                 sp_sprintf("the interpreter does not write %s of a native %s", sp_sym_to_s(name),
                            sp_poly_class_name(self)));
  }
#endif
  if (fx_timesub_of(self) && sp_gc_is_frozen(self.v.p)) fx_raise_frozen(self);
  if (self.tag == SP_TAG_CLASS) {
    const FxClass *k = fx_class_value(self);
    if (k && k->frozen) fx_raise_frozen(self);
  }
  sp_RbVal h = fx_ivar_holder(self);
  if (!fx_is_fx_object(h) || fx_is_native_obj(h)) {
    /* a builtin value: the map of the runtime keeps the ivar, and a
       frozen value (an Integer, a Symbol, a frozen Array) raises
       FrozenError there. A value with no identity to key on is a gap. */
    if (fx_ivar_in_map(self, h) || (self.tag != SP_TAG_CLASS && sp_poly_frozen(self))) {
      sp_bivar_set(self, name, v);
      return;
    }
    fx_gap(sp_sprintf("ivar on a %s", sp_poly_class_name(self)));
  }
  SP_GC_ROOT_RBVAL(h);
  FxObject *o = (FxObject *)h.v.p;
  /* a frozen object: an ivar, an attr writer or a Struct member */
  if (fx_is_fx_object(self) ? sp_gc_is_frozen(self.v.p) : fx_bsub_tail(self) && sp_poly_frozen(self)) fx_raise_frozen(self);
  int slot = fx_ivar_slot(fx_class_by_id(o->cls_id), name, 1);
  int old_len = o->iv ? (int)o->iv->len : 0;
  int was_absent = slot >= old_len || fx_ivar_gone(o->iv->data[slot]);
  if (!o->iv) {
    sp_PolyArray *iv = sp_PolyArray_new();
    sp_gc_wb(o);
    o->iv = iv;
  }
  /* the slots passed over are gone, not nil: the object has no variable
     of theirs until a write */
  if (slot >= old_len) {
    sp_RbVal gone = sp_box_nil();
    gone.cls_id = FX_IVAR_GONE;
    sp_PolyArray_ensure_cap(o->iv, (sp_int)slot + 1);
    for (int i = old_len; i <= slot; i++) o->iv->data[i] = gone;
    o->iv->len = (sp_int)slot + 1;
  }
  if (was_absent) {
    if (o->iv_order) {
      sp_IntArray_push(o->iv_order, slot);
    } else if (slot != old_len) {
      sp_IntArray *ord = sp_IntArray_new();
      SP_GC_ROOT(ord);
      for (int i = 0; i < old_len; i++)
        if (!fx_ivar_gone(o->iv->data[i])) sp_IntArray_push(ord, i);
      sp_IntArray_push(ord, slot);
      sp_gc_wb(o);
      o->iv_order = ord;
    }
  }
  sp_PolyArray_set(o->iv, slot, v);
}

/* A name as a Symbol or a String, which a to_str gives once. */
static sp_RbVal fx_name_value(sp_RbVal v) {
  if (v.tag == SP_TAG_SYM || fx_is_string(v)) return v;
  sp_RbVal s = fx_try_convert_by(v, "to_str", "String", fx_is_string);
  if (s.tag == SP_TAG_NIL) sp_raise_cls("TypeError", sp_sprintf("%s is not a symbol nor a string", sp_poly_inspect(v)));
  return s;
}
/* The NameError for a name, which keeps it as it was given. */
SP_NORETURN static void fx_bad_name(sp_RbVal recv, sp_RbVal v, const char *n, const char *message) {
  sp_exc_stage_recv(recv);
  if (fx_is_string(v)) sp_exc_stage_name_str(n);
  else sp_exc_stage_name(n);
  sp_raise_cls("NameError", sp_exc_msg_given(message));
}
/* Whether n, the text of v, is a name after the skip characters of its sigil. */
static const char *fx_name_message(const char *before, const char *n, const char *after) {
  const char *m = sp_str_concat(before, n);
  SP_GC_ROOT_STR(m);
  return sp_str_concat(m, after);
}
static int fx_plain_name(sp_RbVal v, const char *n, int skip) {
  return sp_sym_plain_name_p(n + skip, FALSE) && sp_str_byte_len(n) == strlen(n) &&
         (!fx_is_string(v) || sp_str_valid_encoding(n));
}
static sp_sym fx_ivar_name(sp_RbVal recv, sp_RbVal v) {
  v = fx_name_value(v);
  SP_GC_ROOT_RBVAL(v);
  const char *n = fx_name_arg(v);
  if (n[0] != '@' || !fx_plain_name(v, n, 1))
    fx_bad_name(recv, v, n, fx_name_message(SPL("'"), n, SPL("' is not allowed as an instance variable name")));
  return sp_sym_intern(n);
}
/* Object#remove_instance_variable: the value, and the slot marked gone
   (FX_IVAR_GONE). NameError for a name the object has no variable of and
   for a name that is no ivar's; FrozenError for a frozen object, which
   an immediate value is. */
static sp_RbVal fx_ivar_remove(sp_RbVal self, sp_RbVal namev) {
  SP_GC_ROOT_RBVAL(self);
  namev = fx_name_value(namev);
  SP_GC_ROOT_RBVAL(namev);
  const char *name = sp_sym_to_s(fx_ivar_name(self, namev));
  SP_GC_ROOT_STR(name);
  sp_RbVal h = fx_ivar_holder(self);
  FxObject *o = fx_is_fx_object(h) && !fx_is_native_obj(h) ? (FxObject *)h.v.p : NULL;
  /* an immediate value or a frozen object raises FrozenError */
  if (self.tag == SP_TAG_CLASS) {
    const FxClass *k = fx_class_value(self);
    if (k && k->frozen) fx_raise_frozen(self);
  } else if (fx_is_fx_object(self) || fx_timesub_of(self) ? sp_gc_is_frozen(self.v.p) : sp_poly_frozen(self)) {
    fx_raise_frozen(self);
  }
  /* a builtin value: its variable is in the map of the runtime */
  if (fx_ivar_in_map(self, h)) {
    if (!sp_bivar_defined(self, sp_sym_intern(name)))
      fx_bad_name(self, namev, name, sp_sprintf("instance variable %s not defined", name));
    return sp_bivar_remove_obj(sp_bivar_key(self), sp_sym_intern(name), self);
  }
  int slot = o ? fx_ivar_slot(fx_class_by_id(o->cls_id), sp_sym_intern(name), 0) : -1;
  if (slot < 0 || !o->iv || slot >= o->iv->len || fx_ivar_gone(o->iv->data[slot])) {
    fx_bad_name(self, namev, name, sp_sprintf("instance variable %s not defined", name));
  }
  sp_RbVal v = o->iv->data[slot];
  sp_RbVal gone = sp_box_nil();
  gone.cls_id = FX_IVAR_GONE;
  sp_PolyArray_set(o->iv, slot, gone);
  if (o->iv_order) {
    sp_IntArray *ord = o->iv_order;
    for (sp_int i = 0; i < ord->len; i++) {
      if (ord->data[ord->start + i] == slot) {
        for (sp_int j = i + 1; j < ord->len; j++)
          ord->data[ord->start + j - 1] = ord->data[ord->start + j];
        ord->len--;
        break;
      }
    }
  }
  /* the last slots gone: the list is shorter, as before their writes */
  while (o->iv->len > 0 && fx_ivar_gone(o->iv->data[o->iv->len - 1])) o->iv->len--;
  return v;
}

/* Keeps the slot of name in ic, when self is an object of the program
   that has the slot. Only such an object keeps its ivars in o->iv. */
static void fx_ivar_learn(sp_RbVal self, sp_sym name, FxIvarCache *ic) {
  if (!fx_is_fx_object(self) || fx_is_native_obj(self)) return;
  int slot = fx_ivar_slot(fx_class_by_id(self.cls_id), name, 0);
  if (slot < 0) return;
  ic->cls_id = self.cls_id;
  ic->slot = slot;
}

/* fx_ivar_get and fx_ivar_set with the cache ic of one site. A hit needs
   only the class id of the box: ic keeps the id of an object of the
   program, which is no native object. */
#define FX_IC_HIT(self, ic) ((self).tag == SP_TAG_OBJ && (self).cls_id == (ic)->cls_id && (self).cls_id >= FX_CLS_BASE && (self).v.p)

static SP_NOINLINE sp_RbVal fx_ivar_get_missed(sp_RbVal self, sp_sym name, FxIvarCache *ic) {
  sp_RbVal v = fx_ivar_get(self, name);
  fx_ivar_learn(self, name, ic);
  return v;
}

static SP_NOINLINE void fx_ivar_set_missed(sp_RbVal self, sp_sym name, sp_RbVal v, FxIvarCache *ic) {
  SP_GC_ROOT_RBVAL(self);
  fx_ivar_set(self, name, v);
  fx_ivar_learn(self, name, ic);
}

static sp_RbVal fx_ivar_get_c(sp_RbVal self, sp_sym name, FxIvarCache *ic) {
  if (FX_IC_HIT(self, ic)) {
    const FxObject *o = (const FxObject *)self.v.p;
    if (!o->iv || ic->slot >= o->iv->len) return sp_box_nil();
    sp_RbVal v = o->iv->data[ic->slot];
    return fx_ivar_gone(v) ? sp_box_nil() : v;
  }
  return fx_ivar_get_missed(self, name, ic);
}

static void fx_ivar_set_c(sp_RbVal self, sp_sym name, sp_RbVal v, FxIvarCache *ic) {
  if (FX_IC_HIT(self, ic)) {
    FxObject *o = (FxObject *)self.v.p;
    if (o->iv && ic->slot < o->iv->len && !fx_ivar_gone(o->iv->data[ic->slot]) && !sp_gc_is_frozen(o)) {
      sp_PolyArray_set(o->iv, ic->slot, v);
      return;
    }
    /* A new variable in slot order needs no gaps or order entry. */
    if (o->iv && ic->slot == o->iv->len && !o->iv_order && !sp_gc_is_frozen(o)) {
      sp_PolyArray_push(o->iv, v);
      return;
    }
  }
  fx_ivar_set_missed(self, name, v, ic);
}

/* ---- the runtime hooks ----

   The runtime calls each hook from any thread of the kernel, so the hook
   runs under the walker lock (FX_HOOKED). Each hook calls the hook of the
   kernel for a class of the kernel (fx_tu.c) before the lock. */

/* The name of a class by its id: fx_class_by_id makes the FxClass of a
   builtin class at its first use. */
static const char *fx_hook_class_name(sp_int cls_id) {
  const char *r;
  FX_HOOKED({
    FxClass *c = fx_class_by_id(cls_id);
    r = c ? c->name : sp_str_empty;
  });
  return r;
}

/* What the class table of the kernel does not have, of a class of the
   script: the name, the superclass, and whether b is among a's ancestors.
   The start reads the names of the kernel's classes up to an id that has
   none (fx_host_init), so another id than the script's has no name. */
static const char *fx_hook_ext_cls_name(sp_int cls_id);
/* A method of Object on an object of a class of the script, for compiled
   code (sp_ext_object_fn). With no name: whether v is one. */
static sp_RbVal fx_hook_ext_object(sp_RbVal v, const char *name, int argc, sp_RbVal *argv, sp_bool *ok) {
  sp_RbVal r = sp_box_nil();
  *ok = v.cls_id >= FX_CLS_BASE || (v.cls_id < 0 && fx_bsub_tail(v));
  /* (the walker asks the runtime for the copy that it makes the object from, and for the ivars that the map keeps) */
  if (*ok && name && fx_lock_depth()) { *ok = FALSE; return r; }
  if (*ok && name && !strcmp(name, "**")) FX_HOOKED(r = fx_bsub_copy(v, 0));   /* the keywords of `**v` */
  else if (*ok && name) FX_HOOKED(r = fx_send(v, name, argc, argv));
  return r;
}
static const char *fx_hook_ext_cls_name(sp_int cls_id) {
  return cls_id >= FX_CLS_BASE ? fx_hook_class_name(cls_id) : sp_str_empty;
}
static sp_Class fx_hook_cls_super(sp_Class c) {
  const FxClass *k = fx_class_by_id(c.cls_id);
  while (k && (k = k->super) && k->attached) ;
  return k ? sp_unbox_class(fx_class_box(k)) : SP_CLASS_NIL;
}
static int fx_hook_cls_le(sp_Class a, sp_Class b) {
  int r = 0;
  FX_HOOKED({
    const FxClass *k = fx_class_by_id(a.cls_id);
    const FxClass *up = fx_class_value(sp_box_class(b));
    for (const FxEntry *e = k && up ? k->chain : NULL; e && !r; e = fx_entry_up(e)) r = e->mod == up && !e->bare;
  });
  return r;
}

static const char *fx_hook_obj_cls_name(int cls_id) {
  if (fx_kernel_cls(cls_id) && fx_kernel_hooks.obj_cls_name)
    return fx_kernel_hooks.obj_cls_name(cls_id);
  return fx_hook_class_name(cls_id);
}

/* A user method on obj answers a String, or NULL when there is none. */
static const char *fx_user_string(sp_RbVal obj, const char *name) {
  FxMethod *m = fx_find_method(fx_lookup_class(obj), sp_sym_intern(name));
  if (!m) return NULL;
  sp_RbVal v = fx_invoke(m, obj, 0, NULL);
  return sp_poly_to_s(v);
}

/* Object#to_s and Object#inspect, in the format of CRuby and spinel. */
static const char *fx_default_to_s(int cls_id, void *p) {
  if (fx_main_like(sp_box_obj(p, cls_id))) return SPL("main");
  if (fx_record_of(fx_class_by_id(cls_id))) return fx_record_inspect(sp_box_obj(p, cls_id));
  return sp_sprintf("#<%s:0x%016llx>", fx_hook_class_name(cls_id), (unsigned long long)(uintptr_t)p);
}

/* The Array that instance_variables_to_inspect returns, or NULL for nil or
   when the object has no such method */
static sp_PolyArray *fx_ivars_to_inspect(sp_RbVal obj) {
  FxMethod *m = fx_find_method(fx_lookup_class(obj), sp_sym_intern("instance_variables_to_inspect"));
  if (!m) return NULL;
  sp_RbVal v = fx_invoke(m, obj, 0, NULL);
  if (v.tag == SP_TAG_NIL) return NULL;
  if (v.tag != SP_TAG_OBJ || !sp_poly_is_array_kind(v.cls_id))
    sp_raise_cls("TypeError", sp_sprintf("Expected #instance_variables_to_inspect to return an Array or nil, but it returned %s",
                                         sp_poly_class_name(v)));
  return sp_poly_to_poly_array(v);
}

static int fx_ivar_names_has(const sp_PolyArray *a, sp_sym s) {
  for (sp_int j = 0; j < a->len; j++)
    if (a->data[j].tag == SP_TAG_SYM && a->data[j].v.i == (sp_int)s) return 1;
  return 0;
}

static const char *fx_default_inspect(int cls_id, void *p) {
  if (fx_main_like(sp_box_obj(p, cls_id))) return SPL("main");
  FxClass *c = fx_class_by_id(cls_id);
  if (fx_record_of(c)) return fx_record_inspect(sp_box_obj(p, cls_id));
  if (c->native) {
    /* the hook runs first: it can set the ivars it lists, and so make the table */
    sp_PolyArray *only = fx_ivars_to_inspect(sp_box_obj(p, cls_id));
    SP_GC_ROOT(only);
    sp_SymPolyHash *t = (sp_SymPolyHash *)sp_ivtbl_get(p);
    if (!t) return fx_default_to_s(cls_id, p);
    SP_GC_ROOT(t);
    if (only && only->len == 0) return fx_default_to_s(cls_id, p);
    sp_PolyArray *pr = sp_bivar_tbl_pairs(t);
    SP_GC_ROOT(pr);
    if (!pr || pr->len == 0) return fx_default_to_s(cls_id, p);
    if (sp_poly_recur_seen(SP_POLY_RECUR_INSPECT, p, NULL))
      return sp_sprintf("#<%s:0x%016llx ...>", c->name, (unsigned long long)(uintptr_t)p);
    int mark = sp_poly_recur_push(SP_POLY_RECUR_INSPECT, p, NULL);
    sp_String *out = sp_String_new(sp_sprintf("#<%s:0x%016llx", c->name, (unsigned long long)(uintptr_t)p));
    SP_GC_ROOT(out);
    int first = 1;
    for (sp_int i = 0; i + 2 < pr->len; i += 3) {
      sp_sym k = (sp_sym)pr->data[i].v.i;
      if (only && !fx_ivar_names_has(only, k)) continue;
      sp_String_append(out, first ? " " : ", ");
      sp_String_append(out, sp_sym_to_s(k));
      sp_String_append(out, "=");
      sp_String_append(out, sp_poly_inspect(pr->data[i + 1]));
      first = 0;
    }
    sp_String_append(out, ">");
    sp_poly_recur_pop(mark);
    return out->data;
  }
  FxObject *o = (FxObject *)p;
  /* CRuby asks the hook before its recursion check */
  sp_PolyArray *only = fx_ivars_to_inspect(sp_box_obj(p, cls_id));
  SP_GC_ROOT(only);
  /* an empty list: the identity alone, at each visit */
  if (only && only->len == 0) return fx_default_to_s(cls_id, p);
  if (sp_poly_recur_seen(SP_POLY_RECUR_INSPECT, p, NULL))
    return sp_sprintf("#<%s:0x%016llx ...>", c->name, (unsigned long long)(uintptr_t)p);
  int mark = sp_poly_recur_push(SP_POLY_RECUR_INSPECT, p, NULL);
  sp_String *out = sp_String_new(sp_sprintf("#<%s:0x%016llx", c->name, (unsigned long long)(uintptr_t)p));
  SP_GC_ROOT(out);
  int first = 1;
  int n = o->iv_order ? (int)o->iv_order->len : (o->iv ? (c->nivars < o->iv->len ? c->nivars : (int)o->iv->len) : 0);
  for (int j = 0; o->iv && j < n; j++) {
    int i = o->iv_order ? (j < o->iv_order->len ? (int)o->iv_order->data[o->iv_order->start + j] : -1) : j;
    if (i < 0 || i >= c->nivars || i >= o->iv->len) continue;
    if (fx_ivar_gone(o->iv->data[i]) || sp_sym_to_s(c->ivars[i])[0] != '@') continue;
    if (only && !fx_ivar_names_has(only, c->ivars[i])) continue;
    sp_String_append(out, first ? " " : ", ");
    sp_String_append(out, sp_sym_to_s(c->ivars[i]));
    sp_String_append(out, "=");
    sp_String_append(out, sp_poly_inspect(o->iv->data[i]));
    first = 0;
  }
  sp_String_append(out, ">");
  sp_poly_recur_pop(mark);
  return out->data;
}

/* to_s or inspect of the program, else the default */
static const char *fx_obj_text(int cls_id, void *p, const char *name) {
  sp_RbVal obj = sp_box_obj(p, cls_id);
  SP_GC_ROOT_RBVAL(obj);
  const FxMethod *m = fx_is_location(obj) ? fx_find_method(fx_lookup_class(obj), sp_sym_intern(name)) : NULL;
  if (fx_is_location(obj) && (!m || m->owner == L.object)) {
    sp_RbVal r = sp_box_nil();
    if (fx_location_core(obj, name, 0, NULL, NULL, &r)) return sp_poly_to_s(r);
  }
  const char *s = fx_main_like(obj) ? NULL : SP_PP_USER(fx_user_string(obj, name));
  if (s) return s;
  return name[0] == 't' ? fx_default_to_s(cls_id, p) : fx_default_inspect(cls_id, p);
}

/* to_s or inspect of an instance of a subclass of Array, Hash or String,
   which the runtime asks with the class of the instance: the method of
   the program on the instance, or *found = 0 for a class with none, and
   the runtime then writes the Array, the Hash or the String. */
static sp_RbVal fx_bsub_text(FxClass *k, void *p, const char *name, int *found) {
  FxMethod *m = fx_find_method(k, sp_sym_intern(name));
  *found = m != NULL;
  if (!m) {
    /* the runtime would print the zero Time of an uninitialized instance */
    if (fx_is_time_class(k)) fx_timesub_check(sp_box_obj(p, fx_bsub_cls_id(k)));
    return sp_box_nil();
  }
  sp_RbVal v = sp_box_obj(p, fx_bsub_cls_id(k));
  SP_GC_ROOT_RBVAL(v);
  return sp_box_str_new(SP_PP_USER(sp_poly_to_s(fx_invoke(m, v, 0, NULL))));
}

/* The builtin value whose own to_s ('t') or inspect ('i') runs now, or 0: the hook below leaves it to the runtime once */
static SP_TLS sp_RbVal fx_display_own;
static SP_TLS char fx_display_skip;

static sp_RbVal fx_display_builtin(sp_RbVal v, char which) {
  fx_display_own = v;
  fx_display_skip = which;
  sp_RbVal r = which == 't' ? (fx_bsub_tail(v) ? sp_box_str_new(sp_poly_to_s_builtin(v)) : sp_poly_to_s_box(v)) : sp_box_str_new(sp_str_dup(sp_poly_inspect_builtin(v)));
  fx_display_skip = 0;
  return r;
}

/* The inspect, or the to_s, that the program gives a builtin value (sp_builtin_display_fn): by a subclass, by a
   method of the object alone, or by the builtin class opened again. */
static sp_RbVal fx_display_text(sp_RbVal v, int inspect, int *found) {
  const sp_sym s = sp_sym_intern(inspect ? "inspect" : "to_s");
  FxClass *k = fx_lookup_class(v);
  FxMethod *m = k ? fx_find_method(k, s) : NULL;
  if (!m) return sp_box_nil();
  /* one of Object or Kernel comes after that of the builtin class */
  const char *on = m->owner->name;
  if (m->owner == L.object || !strcmp(on, "Kernel") || !strcmp(on, "BasicObject")) {
    const FxClass *b = fx_builtin_method_owner(fx_class_of(v), s, 0);
    if (b && b != L.object && strcmp(b->name, "Kernel")) return sp_box_nil();
  }
  SP_GC_ROOT_RBVAL(v);
  *found = 1;
  return sp_box_str_new(SP_PP_USER(sp_poly_to_s(fx_invoke(m, v, 0, NULL))));
}

static sp_RbVal (*fx_display_kernel)(sp_RbVal v, int inspect, int *found);
static int fx_display_plain;   /* a builtin class or a module has such a method, so an Integer or nil can have it */

static sp_RbVal fx_hook_display(sp_RbVal v, int inspect, int *found) {
  if (v.tag != SP_TAG_OBJ && !fx_display_plain && !fx_display_kernel && !fx_is_string(v)) {
    *found = 0;
    return v;
  }
  const int own = fx_display_skip == (inspect ? 'i' : 't') && fx_display_own.tag == v.tag && fx_display_own.v.p == v.v.p;
  fx_display_skip = 0;
  *found = 0;
  /* a class and an object of the program have hooks of their own, a String is its to_s, and pp lays out an Array, a
     Hash, a Range and a MatchData itself */
  if (own || v.tag == SP_TAG_CLASS || fx_is_fx_object(v) || (!inspect && fx_is_string(v)) ||
      (v.tag == SP_TAG_OBJ && sp_pp_printing && (sp_poly_is_array_kind(v.cls_id) || sp_poly_is_hash_kind(v.cls_id) ||
                                                      sp_poly_is_range_kind(v.cls_id) || v.cls_id == SP_BUILTIN_MATCHDATA)))
    goto runtime;
  /* (a value of a builtin class itself, with no method of its own) */
  if (!fx_display_plain && !fx_display_kernel && !fx_bsub_tail(v) && fx_kernel_bsub(v) < 0 && !fx_is_exc(v) && !(fx_singletons && fx_singleton_of(v, 0))) goto runtime;
  sp_RbVal r = sp_box_nil();
  if (!(v.tag == SP_TAG_OBJ && fx_kernel_cls(v.cls_id))) FX_HOOKED(r = fx_display_text(v, inspect, found));
  if (!*found && fx_display_kernel) r = fx_display_kernel(v, inspect, found);
  if (*found) return r;
runtime:
  /* the runtime writes the to_s of these by sp_poly_inspect, which is not their inspect of the program */
  if (!inspect && v.tag == SP_TAG_OBJ && (sp_poly_is_hash_kind(v.cls_id) || v.cls_id == SP_BUILTIN_MUTEX ||
                                          v.cls_id == SP_BUILTIN_QUEUE || v.cls_id == SP_BUILTIN_CONDVAR)) {
    fx_display_own = v;
    fx_display_skip = 'i';
  }
  return sp_box_nil();
}

/* The KeyError of a fetch, with the receiver and the key. An error in the inspect of the key leaves the default text
   of the key, and an inspect of more than 65 characters is cut, as in CRuby. */
static __attribute__((noreturn)) void fx_key_missing(sp_RbVal r, sp_RbVal key) {
  SP_GC_ROOT_RBVAL(r);
  SP_GC_ROOT_RBVAL(key);
  const char *text = NULL;
  SP_GC_ROOT_STR(text);
  if (key.tag != SP_TAG_OBJ) text = sp_poly_inspect(key);
  else {
    const int depth = fx_fs()->depth, catch_top = sp_catch_top, brk_top = sp_brk_top;
    sp_proc_home *ret_head = sp_proc_ret_head;
    FX_TRY_PUSH();
    if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
      text = sp_poly_inspect(key);
      sp_exc_top--;
    } else {
      FX_TRY_LANDED(depth);
      if (sp_unwind_kind == SP_UNWIND_NONE && !strcmp(fx_caught().cls, "FiberKillSignal")) fx_reraise(fx_caught());
      sp_catch_top = catch_top;
      sp_brk_top = brk_top;
      sp_proc_ret_head = ret_head;
      sp_unwind_kind = SP_UNWIND_NONE;
      text = sp_sprintf("#<%s:0x%016llx>", fx_class_of(key)->name, (unsigned long long)(uintptr_t)key.v.p);
    }
  }
  size_t chars = 0, cut = 0;
  for (size_t i = 0; text[i]; i++)
    if (((unsigned char)text[i] & 0xC0) != 0x80 && ++chars == 63) cut = i;
  if (chars > 65) text = sp_sprintf("%.*s...", (int)cut, text);
  sp_exc_stage_recv(r);
  sp_exc_stage_key(key);
  sp_raise_cls("KeyError", sp_sprintf("key not found: %s", text));
}

/* The hook costs a call for each value that the runtime writes, so it is there only once the program has such a method. */
static void fx_display_note(const FxMethod *m) {
  static sp_sym inspect = -1, to_s = -1;
  if (inspect < 0) { inspect = sp_sym_intern("inspect"); to_s = sp_sym_intern("to_s"); }
  if (m->name != inspect && m->name != to_s) return;
  const FxClass *k = m->owner;
  while (k && !k->is_module && !k->singleton && k->cls_id >= FX_CLS_BASE && k != L.object) k = k->super;
  if (!k || (k == L.object && m->owner != L.object)) return;
  if (k == m->owner && !k->singleton) fx_display_plain = 1;
  if (sp_builtin_display_fn == fx_hook_display) return;
  fx_display_kernel = sp_builtin_display_fn;
  sp_builtin_display_fn = fx_hook_display;
}

/* The hooks answer a String box and set *found, as the runtime asks
   (sp_obj_to_s_fn, sp_obj_inspect_fn): Fluxpinel has a text for every
   object of the program, its own or the default one. */
static sp_RbVal fx_hook_obj_text(int cls_id, void *p, const char *name, int *found) {
  FxClass *k = fx_class_by_id(cls_id);
  sp_RbVal r;
  if (k && fx_is_bsub_class(k)) {
    FX_HOOKED(r = fx_bsub_text(k, p, name, found));
    return r;
  }
  /* a subclass of OpenStruct with no method of its own shows its members, as inspect on it does, and one of
     Fiber or Thread its state */
  if (k && (fx_queue_kind(k) == 6 || fx_queue_kind(k) == 4 || fx_queue_kind(k) == 9 || (fx_queue_kind(k) == 7 && !strcmp(name, "inspect"))) &&
      !fx_find_method(fx_lookup_class(sp_box_obj(p, cls_id)), sp_sym_intern(name))) {
    sp_RbVal out = sp_box_nil();
    int hit = 0;
    FX_HOOKED(hit = fx_queue_delegate(sp_box_obj(p, cls_id), name, 0, NULL, NULL, &out));
    if (hit) {
      *found = 1;
      return out;
    }
  }
  const char *s;
  FX_HOOKED(s = fx_obj_text(cls_id, p, name));
  *found = 1;
  return sp_box_str_new(s);
}

static sp_RbVal fx_hook_obj_to_s(int cls_id, void *p, int *found) {
  if (fx_kernel_cls(cls_id) && fx_kernel_hooks.obj_to_s)
    return fx_kernel_hooks.obj_to_s(cls_id, p, found);
  return fx_hook_obj_text(cls_id, p, "to_s", found);
}

static sp_RbVal fx_hook_obj_inspect(int cls_id, void *p, int *found) {
  if (fx_kernel_cls(cls_id) && fx_kernel_hooks.obj_inspect)
    return fx_kernel_hooks.obj_inspect(cls_id, p, found);
  return fx_hook_obj_text(cls_id, p, "inspect", found);
}

/* JSON.generate and JSON.dump: the #to_json of the program on an object of
   the program or a Symbol, called with a JSON::State as json calls it, or
   NULL for a class with none (sp_obj_to_json_fn, packages/json/sp_json.c).
   The State is made at the first call of the walk w, kept in the walk, at
   the depth of the value, with max_nesting 0 and allow_nan true in a dump. */
extern void *sp_json_walk_state(void *);
extern void sp_json_walk_keep(void *, void *);
extern int sp_json_walk_depth(void *);
extern int sp_json_walk_dump(void *);
extern int sp_json_walk_limit(void *);
extern const char *sp_json_user_answer(sp_RbVal);
/* A #to_json of lib/fluxpinel/json.rb, which the hook leaves to the walk:
   the method calls the walk of the package, which would come back to the
   hook for an instance of a subclass of Hash, Array or String. */
static int fx_json_shim_method(const FxMethod *m) {
  static const char tail[] = "/lib/fluxpinel/json.rb";
  if (m->kind != FX_M_DEF || !m->def) return 0;
  const char *path = fx_source_of((const pm_node_t *)m->def)->path;
  size_t n = path ? strlen(path) : 0, t = sizeof tail - 1;
  return n >= t && !strcmp(path + n - t, tail);
}
static const char *fx_obj_to_json(sp_RbVal v, void *w) {
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(v);
  sp_sym to_json = sp_sym_intern("to_json");
  FxClass *k = NULL;
  FxMethod *m = NULL;
  if (v.tag == SP_TAG_CLASS) {
    FxClass *kc = fx_class_value(v);
    if (kc) m = fx_find_smethod(kc, to_json);
    if (!m) m = fx_find_method(fx_lookup_class(v), to_json);
  } else {
    k = v.tag == SP_TAG_SYM ? fx_builtin("Symbol") : v.tag == SP_TAG_OBJ && v.v.p ? fx_lookup_class(v) : NULL;
    if (k) m = fx_find_method(k, to_json);
  }
  if (!m || m->vis != FX_VIS_PUBLIC || fx_json_shim_method(m)) return NULL;
  /* (a plain String, Array or Hash of the runtime, which json writes itself;
     fx_is_array_class and fx_is_hash_class match subclasses of Array and Hash) */
  if (k && !fx_is_fx_object(v) && v.tag == SP_TAG_OBJ &&
      (k == fx_builtin("String") || k == fx_builtin("Array") || k == fx_builtin("Hash")))
    return NULL;
  /* (an instance of a subclass of Array, Hash or String, which the walk
     hands over under the id of its class: the method takes it under the
     id of the builtin, as fx_bsub_text does) */
  if (k && fx_is_fx_object(v) && fx_is_bsub_class(k))
    v = sp_box_obj(v.v.p, fx_bsub_cls_id(k));
  sp_RbVal json, scls;
  if (!fx_const_scoped_peek(L.object, sp_sym_intern("JSON"), &json) || json.tag != SP_TAG_CLASS ||
      !fx_const_scoped_peek(fx_class_value(json), sp_sym_intern("State"), &scls) || scls.tag != SP_TAG_CLASS)
    return NULL;
  FxObject *so = (FxObject *)sp_json_walk_state(w);
  sp_RbVal st = so ? sp_box_obj(so, (int)so->cls_id) : fx_send(scls, "new", 0, NULL);
  SP_GC_ROOT_RBVAL(st);
  if (!so) {
    sp_json_walk_keep(w, st.v.p);
    if (sp_json_walk_dump(w)) {
      sp_RbVal a = sp_box_int(sp_json_walk_limit(w)), t = sp_box_bool(1);
      fx_send(st, "max_nesting=", 1, &a);
      fx_send(st, "allow_nan=", 1, &t);
    }
  }
  sp_RbVal d = sp_box_int(sp_json_walk_depth(w));
  fx_send(st, "depth=", 1, &d);
  return sp_json_user_answer(fx_invoke(m, v, 1, &st));
}

static const char *fx_hook_obj_to_json(sp_RbVal v, void *w) {
  const char *r;
  FX_HOOKED(r = fx_obj_to_json(v, w));
  return r;
}

/* The runtime asks a user object for an operator (==, <=>, + ...) through
   this hook, for example inside Array#include? or Array#sort. */
static __attribute__((noreturn)) void fx_cmp_failed(sp_RbVal a, sp_RbVal b) {
  /* (rb_cmperr names a special constant -- nil, true, false, a Symbol, a small
     Integer, a Float -- by its inspect, any other value by its class) */
  int special = b.tag == SP_TAG_NIL || b.tag == SP_TAG_BOOL || b.tag == SP_TAG_INT || b.tag == SP_TAG_FLT ||
                b.tag == SP_TAG_SYM;
  sp_raise_cls("ArgumentError", sp_sprintf("comparison of %s with %s failed", sp_poly_class_name(a),
                                           special ? sp_poly_inspect(b) : sp_poly_class_name(b)));
}

/* The TypeError of a clamp with one argument that is no Range */
static __attribute__((noreturn)) void fx_range_expected(sp_RbVal g) {
  sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Range)",
               g.tag == SP_TAG_NIL ? "nil" : g.tag == SP_TAG_BOOL ? (g.v.b ? "true" : "false") : sp_poly_class_name(g)));
}

/* a <=> b as CRuby reads it for an order (rb_cmpint): nil raises */
static sp_int fx_clamp_cmp(sp_RbVal a, sp_RbVal b) {
  SP_GC_ROOT_RBVAL(a);
  SP_GC_ROOT_RBVAL(b);
  sp_RbVal c = fx_class_cmp_int(fx_send(a, "<=>", 1, &b));
  if (c.tag == SP_TAG_NIL) fx_cmp_failed(a, b);
  return c.v.i;
}

/* Comparable#clamp(min, max) and clamp(range) on a Fluxpinel object. A nil
   side is open, and an exclusive Range with an end cannot clamp. The values
   of a Range are the ones it holds, whatever its begin and end methods do.
   Each comparison is a <=>, in the order of CRuby. */
static sp_RbVal fx_object_clamp(sp_RbVal r, int argc, sp_RbVal *argv) {
  sp_RbVal lo = argv[0], hi = argc == 2 ? argv[1] : sp_box_nil();
  SP_GC_ROOT_RBVAL(r);
  SP_GC_ROOT_RBVAL(lo);
  SP_GC_ROOT_RBVAL(hi);
  if (argc == 1) {
    sp_RbVal g = argv[0];
    if (!fx_is_a(g, fx_builtin("Range"))) fx_range_expected(g);
    g = fx_bsub_unview(g);
    lo = sp_poly_range_begin_v(g);
    hi = sp_poly_range_end_v(g);
    if (hi.tag != SP_TAG_NIL && sp_poly_range_exclude_end_p(g))
      sp_raise_cls("ArgumentError", "cannot clamp with an exclusive range");
  }
  if (lo.tag != SP_TAG_NIL && hi.tag != SP_TAG_NIL && fx_clamp_cmp(lo, hi) > 0)
    sp_raise_cls("ArgumentError", "min argument must be less than or equal to max argument");
  if (lo.tag != SP_TAG_NIL) {
    sp_int c = fx_clamp_cmp(r, lo);
    if (c == 0) return r;
    if (c < 0) return lo;
  }
  if (hi.tag != SP_TAG_NIL && fx_clamp_cmp(r, hi) > 0) return hi;
  return r;
}

/* Comparable on a Fluxpinel object: an operator that the class does not define
   answers from its <=>. Answers 0 when it does not apply: a class with a <=>
   that does not include Comparable has no such operator. */
static int fx_comparable(const char *op, sp_RbVal a, sp_RbVal b, sp_RbVal *out) {
  int lt = !strcmp(op, "<"), le = !strcmp(op, "<="), gt = !strcmp(op, ">"), ge = !strcmp(op, ">=");
  int eq = !strcmp(op, "==");
  if (!(lt || le || gt || ge || eq)) return 0;
  FxClass *comparable = fx_builtin("Comparable");
  /* an instance of a subclass of Time: its handle, under Time's id */
  sp_RbVal tu = fx_bsub_unview(a);
  int tsub = fx_timesub_of(tu) != NULL;
  if (tsub) {
    a = tu;
    b = fx_bsub_unview(b);
    if (eq && b.tag == a.tag && b.v.p == a.v.p) { *out = sp_box_bool(1); return 1; }
  }
  /* String#== is its own method: an instance of a subclass of String is
     == by its bytes, whatever <=> the program wrote */
  if (eq && (!fx_is_a(a, comparable) || fx_is_string_class(fx_lookup_class(a)))) return 0;
  FxMethod *cmp = fx_find_method(fx_lookup_class(a), sp_sym_intern("<=>"));
  /* plain Time falls through to its builtin compare unless <=> is reopened */
  if (!tsub && a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_TIME) {
    if (!cmp) return 0;
    if (eq) {
      if (b.tag == a.tag && b.v.p == a.v.p) { *out = sp_box_bool(1); return 1; }
      *out = sp_box_bool(fx_time_eq_cmp(a, b, cmp));
      return 1;
    }
  }
  if (tsub && eq && cmp) {
    *out = sp_box_bool(fx_time_eq_cmp(a, b, cmp));
    return 1;
  }
  if (!fx_is_a(a, comparable)) return 0;
  if (eq && cmp) { fx_comparable_eq(a, b, out); return 1; }
  /* no <=> in the program: Object#<=>, 0 for the same object or for an
     == of the program that answers true (Comparable#== would come back
     here), else nil */
  int same = a.tag == b.tag && a.v.p == b.v.p;
  /* (of a subclass of Time: Time#<=>, by the instant, whatever its == is) */
  FxMethod *eqm = cmp || same || tsub ? NULL : fx_find_method(fx_lookup_class(a), sp_sym_intern("=="));
  if (eqm && sp_poly_truthy(fx_invoke(eqm, a, 1, &b))) same = 1;
  /* a subclass of String compares as String#<=> does */
  int strcmpm = !cmp && fx_is_string_class(fx_lookup_class(a));
  /* (the hook gets the instance under its class id, over the same String handle) */
  sp_RbVal as = a;
  as.cls_id = SP_BUILTIN_STRBUF;
  const char *sa = strcmpm ? sp_rbval_string_bytes(as) : NULL, *sb = strcmpm && sp_rbval_is_string(b) ? sp_rbval_string_bytes(b) : NULL;
  int strok = sa && sb;
  sp_int strc = strok ? sp_str_cmp_bytes(sa, sb) : 0;
  if (!cmp && tsub && b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_TIME) {
    fx_timesub_check(a);
    fx_timesub_check(b);
    strok = 1;
    strc = sp_time_cmp((sp_Time *)a.v.p, (sp_Time *)b.v.p);
  }
  sp_RbVal c = cmp ? fx_invoke(cmp, a, 1, &b) : strok ? sp_box_int(strc) : same ? sp_box_int(0) : sp_box_nil();
  c = fx_class_cmp_int(c);
  if (c.tag == SP_TAG_NIL) {
    if (eq) { *out = sp_box_bool(0); return 1; }
    fx_cmp_failed(a, b);
  }
  sp_int s = c.v.i;
  *out = sp_box_bool(lt ? s < 0 : le ? s <= 0 : gt ? s > 0 : ge ? s >= 0 : s == 0);
  return 1;
}

static sp_RbVal fx_hook_binop_u(const char *op, sp_RbVal a, sp_RbVal b, sp_bool *handled) {
  SP_GC_ROOT_RBVAL(a);
  SP_GC_ROOT_RBVAL(b);
  FxMethod *m = fx_find_method(fx_lookup_class(a), sp_sym_intern(op));
  sp_RbVal out;
  /* a Struct or a Data compares by its members */
  if (!m && !strcmp(op, "==") && fx_record_of(fx_class_of(a))) {
    *handled = TRUE;
    return fx_send(a, op, 1, &b);
  }
  /* (Time#<=> of a subclass that defines none) */
  if (!m && !strcmp(op, "<=>") && fx_timesub_of(fx_bsub_unview(a))) {
    sp_RbVal other = fx_bsub_unview(b);
    *handled = TRUE;
    return fx_send(fx_bsub_unview(a), op, 1, &other);
  }
  /* an object that explicitly undefined == or != delegates through
     method_missing (or raises NoMethodError) rather than falling back to
     BasicObject#== identity */
  if (!m && (!strcmp(op, "==") || !strcmp(op, "!=")) && fx_undef_in(fx_lookup_class(a), sp_sym_intern(op), 0)) {
    *handled = TRUE;
    return fx_send(a, op, 1, &b);
  }
  if (!m) {
    /* an Array has no <, <=, > or >= (a Hash has, as subset tests) */
    if ((!strcmp(op, "<") || !strcmp(op, "<=") || !strcmp(op, ">") || !strcmp(op, ">=")) &&
        fx_is_array_class(fx_lookup_class(a)) && !fx_is_a(a, fx_builtin("Comparable")))
      fx_no_method(a, op, FX_MISS_METHOD);
    if (!fx_comparable(op, a, b, &out)) return sp_box_nil();
    *handled = TRUE;
    return out;
  }
  *handled = TRUE;
  return fx_invoke(m, a, 1, &b);
}

static sp_RbVal fx_time_op_u(const char *op, sp_RbVal t, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(t);
  sp_RbVal n = fx_time_exact(v);
  SP_GC_ROOT_RBVAL(n);
  return fx_send(t, op, 1, &n);
}

/* An instance of a class of the kernel under a builtin class, which the runtime hands a hook boxed under its class,
   as the program has it. Any other value comes back as it was. */
static sp_RbVal fx_kernel_unview(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ || !v.v.p || !fx_kernel_cls(v.cls_id)) return v;
  const FxClass *k = fx_class_by_id(v.cls_id);
  return k && k->kernel_box ? sp_box_obj(v.v.p, k->kernel_box) : v;
}

/* The method op of an object of the kernel that the script defines, in its class, a module or its singleton class;
   NULL for one of the kernel's own, and for one of Object or above, which come after the builtin class's. */
static FxMethod *fx_script_op(sp_RbVal a, const char *op) {
  FxClass *k = fx_lookup_class(a);
  FxMethod *m = k ? fx_find_method(k, sp_sym_intern(op)) : NULL;
  if (!m || m->kind == FX_M_EXTM || m->kind == FX_M_ENTRY || m->owner == L.object ||
      !strcmp(m->owner->name, "Kernel") || !strcmp(m->owner->name, "BasicObject")) return NULL;
  return m;
}
static sp_RbVal fx_script_binop_u(const char *op, sp_RbVal a, sp_RbVal b, sp_bool *handled) {
  a = fx_kernel_unview(a);
  b = fx_kernel_unview(fx_bsub_unview(b));
  SP_GC_ROOT_RBVAL(a);
  SP_GC_ROOT_RBVAL(b);
  FxMethod *m = fx_script_op(a, op);
  if (!m) return sp_box_nil();
  *handled = TRUE;
  return fx_invoke(m, a, 1, &b);
}

static sp_RbVal fx_hook_binop(const char *op, sp_RbVal a, sp_RbVal b, sp_bool *handled) {
  *handled = FALSE;
  if (a.tag == SP_TAG_OBJ && a.v.p && fx_kernel_cls(a.cls_id)) {
    sp_RbVal own;
    FX_HOOKED(own = fx_script_binop_u(op, a, b, handled));
    if (*handled) return own;
  }
  if (a.tag == SP_TAG_OBJ && fx_kernel_cls(a.cls_id) && fx_kernel_hooks.binop)
    return fx_kernel_hooks.binop(op, a, b, handled);
  sp_RbVal r;
  /* Time#+ and Time#- take an object of the program as a number of seconds */
  if ((!strcmp(op, "+") || !strcmp(op, "-")) && fx_is_fx_object(b) && !fx_timesub_of(fx_bsub_unview(b))) {
    sp_RbVal t = fx_bsub_unview(a);
    if (t.tag == SP_TAG_OBJ && t.cls_id == SP_BUILTIN_TIME &&
        (!fx_is_fx_object(a) || !fx_find_method(fx_lookup_class(a), sp_sym_intern(op)))) {
      *handled = TRUE;
      FX_HOOKED(r = fx_time_op_u(op, t, b));
      return r;
    }
  }
  if (!fx_is_fx_object(a) && !(a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_TIME && a.v.p && !strcmp(op, "==")))
    return sp_box_nil();
  FX_HOOKED(r = fx_hook_binop_u(op, a, b, handled));
  return r;
}

/* The hash of an instance of a subclass of Array, Hash or Time whose class
   defines or undefines hash, converted as Hash converts what a hash method answers. */
static sp_int fx_time_user_hash(FxMethod *m, sp_RbVal v) {
  sp_RbVal h = m ? fx_invoke(m, v, 0, NULL) : fx_send(v, "hash", 0, NULL);
  if (h.tag == SP_TAG_INT) return h.v.i;
  if (h.tag == SP_TAG_BIGINT) return sp_rbval_hash_key(h);
  if (h.tag == SP_TAG_NIL) sp_raise_cls("TypeError", "no implicit conversion of nil into Integer");
  return sp_poly_arg_int_chk(h);
}
static sp_bool fx_hook_time_hash(sp_RbVal v, sp_int *h) {
  if (!fx_timesub_of(v) && (!fx_bsub_tail(v) || fx_hook_bsub_cls(v) < 0)) return FALSE;
  FxClass *k = fx_lookup_class(v);
  FxMethod *m = fx_find_method(k, sp_sym_intern("hash"));
  /* the instant decides: it has to be there */
  if (!m && !fx_undef_in(k, sp_sym_intern("hash"), 0)) {
    if (fx_timesub_of(v)) fx_timesub_check(v);
    return FALSE;
  }
  SP_GC_ROOT_RBVAL(v);
  FX_HOOKED(*h = fx_time_user_hash(m, v));
  return TRUE;
}

/* The eql? of an instance of a program's subclass of String or Time, which
   the runtime asks where it compares two String or Time handles. */
static sp_RbVal fx_hook_eql_user_u(sp_RbVal a, sp_RbVal b, sp_bool *handled) {
  SP_GC_ROOT_RBVAL(a);
  SP_GC_ROOT_RBVAL(b);
  FxMethod *m = fx_find_method(fx_lookup_class(a), sp_sym_intern("eql?"));
  if (!m) {
    /* a class that undefines eql? sends it: NoMethodError, or its method_missing */
    if (!fx_undef_in(fx_lookup_class(a), sp_sym_intern("eql?"), 0)) return sp_box_nil();
    *handled = TRUE;
    return fx_send(fx_bsub_unview(a), "eql?", 1, &b);
  }
  *handled = TRUE;
  return fx_invoke(m, a, 1, &b);
}

static sp_RbVal fx_hook_eql_user(const char *op, sp_RbVal a, sp_RbVal b, sp_bool *handled) {
  (void)op;
  *handled = FALSE;
  if (!fx_is_fx_object(a)) return sp_box_nil();
  sp_RbVal r;
  FX_HOOKED(r = fx_hook_eql_user_u(a, b, handled));
  return r;
}

/* The coerce protocol: `5 * obj` is `x, y = obj.coerce(5); x * y`. */
static sp_RbVal fx_hook_coerce_u(const char *op, sp_RbVal num, sp_RbVal obj, sp_bool *handled) {
  SP_GC_ROOT_RBVAL(num);
  SP_GC_ROOT_RBVAL(obj);
  sp_RbVal pair;
  if (!fx_check_funcall(obj, "coerce", 1, &num, &pair)) return sp_box_nil();
  SP_GC_ROOT_RBVAL(pair);
  /* a comparison goes on with a nil answer, as CRuby's does */
  if (pair.tag == SP_TAG_NIL && sp_coerce_cmp_op_p(op)) return sp_box_nil();
  if (!(pair.tag == SP_TAG_OBJ && sp_poly_is_array_kind(pair.cls_id)) || sp_poly_length(pair) != 2)
    sp_raise_cls("TypeError", "coerce must return [x, y]");
  sp_RbVal x = sp_poly_arr_get(pair, 0), y = sp_poly_arr_get(pair, 1);
  SP_GC_ROOT_RBVAL(x);
  SP_GC_ROOT_RBVAL(y);
  *handled = TRUE;
  return fx_send(x, op, 1, &y);
}

static sp_RbVal fx_hook_coerce(const char *op, sp_RbVal num, sp_RbVal obj, sp_bool *handled) {
  *handled = FALSE;
  if (obj.tag == SP_TAG_OBJ && fx_kernel_cls(obj.cls_id) && fx_kernel_hooks.coerce)
    return fx_kernel_hooks.coerce(op, num, obj, handled);
  if (!fx_is_fx_object(obj)) return sp_box_nil();
  sp_RbVal r;
  FX_HOOKED(r = fx_hook_coerce_u(op, num, obj, handled));
  return r;
}

/* An infinite Float's <=> asks the object infinite? before coerce */
static sp_RbVal fx_hook_infinite(sp_RbVal obj, sp_bool *ok) {
  *ok = FALSE;
  if (!fx_is_fx_object(obj) || !fx_find_method(fx_lookup_class(obj), sp_sym_intern("infinite?"))) return sp_box_nil();
  *ok = TRUE;
  sp_RbVal r;
  FX_HOOKED(r = fx_send(obj, "infinite?", 0, NULL));
  return r;
}

/* Runtime readers such as sp_strface_b_box ask about a builtin ancestor.
   The kernel's class table cannot interpret the walker's class ids. */
static int fx_hook_class_kind_of_name(int cls_id, const char *name) {
  if (fx_kernel_cls(cls_id) && fx_kernel_hooks.class_kind_of_name)
    return fx_kernel_hooks.class_kind_of_name(cls_id, name);
  int found = 0;
  FX_HOOKED({
    const FxClass *k = fx_class_by_id(cls_id);
    /* A constant can be rebound to a module with the same name. Only
       the builtin itself justifies a runtime reader using its layout. */
    sp_int builtin = fx_builtin_id(name);
    for (const FxEntry *e = k ? fx_anc_first(k) : NULL; e; e = fx_anc_next(e)) {
      if (e->mod == k) continue;
      if (builtin ? e->mod->cls_id == builtin : !strcmp(e->mod->name, name)) { found = 1; break; }
    }
  });
  return found;
}

static int fx_hook_class_is_module(sp_Class c) {
  if (fx_kernel_cls(c.cls_id) && fx_kernel_hooks.class_is_module)
    return fx_kernel_hooks.class_is_module(c);
  int r;
  FX_HOOKED({
    FxClass *k = fx_class_by_id(c.cls_id);
    r = k && k->is_module;
  });
  return r;
}

static void fx_hook_mark(void) {
  fx_time_zones_mark();
  for (const FxLoading *p = fx_loadings; p; p = p->next) {
    if (p->lock) sp_gc_mark(p->lock);
    sp_mark_rbval(p->c.value);
  }
  for (FxSource *s = L.running; s; s = s->running_next) sp_gc_mark(s->lock);
  for (int i = 0; i < L.nclasses; i++) {
    FxClass *c = L.classes[i];
    sp_mark_rbval(c->ivar_obj);
    for (int j = 0; j < c->nconsts; j++) sp_mark_rbval(c->consts[j].value);
    for (int j = 0; j < c->ncvars; j++) sp_mark_rbval(c->cvars[j].value);
  }
  for (int i = 0; i < L.nbuiltins; i++) {
    FxClass *c = L.builtins[i];
    sp_mark_rbval(c->ivar_obj);
    for (int j = 0; j < c->nconsts; j++) sp_mark_rbval(c->consts[j].value);
    for (int j = 0; j < c->ncvars; j++) sp_mark_rbval(c->cvars[j].value);
  }
  if (fx_singletons) sp_gc_mark(fx_singletons);
  for (int i = 0; i < L.nglobals; i++) sp_mark_rbval(L.globals[i].value);
  if (fx_lp.own) sp_gc_mark(fx_lp.own);   /* (an alias can take the slot of the variable) */
  if (fx_lp.from) sp_gc_mark(fx_lp.from);
  if (fx_lp.seen) sp_gc_mark(fx_lp.seen);
  for (int i = 0; i < L.nprocs; i++) sp_gc_mark(L.procs[i]);
  if (L.bt) sp_gc_mark(L.bt);
  sp_mark_rbval(L.bt_locs);
  sp_mark_rbval(fx_argf.file);
  sp_mark_rbval(fx_argf.name);
  sp_mark_rbval(fx_unicode_version);
  fx_lit_mark();
  fx_ffi_mark();
}

static void fx_object_init(void) {
  L.object = fx_builtin("Object");
  /* An instance of Object (main, Object.new) carries an id in the Fluxpinel
     range, so that the runtime sees a user object and calls the hooks. */
  L.object->inst_id = FX_CLS_BASE + L.nclasses;
  fx_push_class(&L.classes, &L.nclasses, &L.classes_cap, L.object);
  fx_class_name_hook = fx_hook_class_name;
  fx_mark_hook = fx_hook_mark;
  sp_obj_cls_name_fn = fx_hook_obj_cls_name;
  sp_bsub_cls_fn = fx_hook_bsub_cls;
  sp_ext_sub_check_fn = fx_hook_ext_sub;
  sp_ext_cls_name_fn = fx_hook_ext_cls_name;
  sp_ext_object_fn = fx_hook_ext_object;
  sp_ext_cls_super_fn = fx_hook_cls_super;
  sp_ext_cls_le_fn = fx_hook_cls_le;
  sp_ext_sub_pass_fn = fx_hook_ext_sub_pass;
  sp_ext_sub_isa_fn = fx_hook_ext_sub_isa;
  sp_ext_sub_back_fn = fx_hook_ext_sub_back;
  sp_time_hash_fn = fx_hook_time_hash;
  sp_time_cmp_check_fn = fx_hook_time_cmp_check;
  sp_obj_to_s_fn = fx_hook_obj_to_s;
  sp_obj_to_json_fn = fx_hook_obj_to_json;
  sp_obj_inspect_fn = fx_hook_obj_inspect;
  sp_class_is_module_fn = fx_hook_class_is_module;
  sp_class_kind_of_name_fn = fx_hook_class_kind_of_name;
  SP_INSTALL_HOOK(sp_user_binop_hook, fx_hook_binop);
  SP_INSTALL_HOOK(sp_user_eql_hook, fx_hook_eql_user);
  /* the coerce hook has a library twin from spinel 268fb1885 on, which the
     runtime's arithmetic reads (FX_HOOK_LIB, Makefile) */
#ifdef FX_HOOK_LIB
  SP_INSTALL_HOOK(sp_user_coerce_hook, fx_hook_coerce);
  SP_INSTALL_HOOK(sp_obj_infinite_hook, fx_hook_infinite);
#else
  sp_user_coerce_hook = fx_hook_coerce;
  sp_obj_infinite_hook = fx_hook_infinite;
#endif
  L.main = fx_new_object(L.object);   /* a root of fx_body */
}

/* ---- builtin methods of every object ---- */

static const char *fx_conv_name(sp_RbVal v);   /* iter.c */
static const char *fx_name_arg_as(sp_RbVal v, int constant) {
  if (v.tag == SP_TAG_SYM) return sp_sym_to_s((sp_sym)v.v.i);
  if (fx_is_string(v)) return sp_poly_recv_s(v, "send");
  sp_RbVal s = fx_try_convert_by(v, "to_str", "String", fx_is_string);
  if (s.tag == SP_TAG_NIL)
    sp_raise_cls("TypeError", constant ? sp_sprintf("no implicit conversion of %s into String", fx_conv_name(v))
                                       : sp_sprintf("%s is not a symbol nor a string", sp_poly_inspect(v)));
  const char *t = sp_poly_recv_s(s, "send");
  return sp_sym_to_s(sp_sym_intern_n(t, sp_str_byte_len(t)));   /* (the String can go) */
}
static const char *fx_name_arg(sp_RbVal v) { return fx_name_arg_as(v, 0); }
/* The same for const_get and const_defined?, whose TypeError has the words of a conversion. */
static const char *fx_const_name_arg(sp_RbVal v) { return fx_name_arg_as(v, 1); }

/* Whether name is a private method of Module or Class (ruby2_keywords, inherited), for a class or module r. */
static int fx_module_private(sp_RbVal r, const char *name) {
  const FxClass *k = fx_class_value(r);
  int via;
  /* (main has a few of them as private methods of its own) */
  if (!k)
    return fx_main_like(r) && (!strcmp(name, "ruby2_keywords") || !strcmp(name, "define_method") || !strcmp(name, "include") ||
                               !strcmp(name, "private") || !strcmp(name, "public") || !strcmp(name, "using"));
  /* (Class undefines what is for a module alone) */
  if (!k->is_module && (!strcmp(name, "module_function") || !strcmp(name, "refine") || !strcmp(name, "append_features") ||
                        !strcmp(name, "prepend_features") || !strcmp(name, "extend_object")))
    return 0;
  return sp_core_method_vis(k->is_module ? "Module" : "Class", name, 1, &via) == 4;
}

/* Whether r has a public builtin method of the name, with no method or hook of the program asked. */
static int fx_responds_builtin(sp_RbVal r, const char *mn) {
  return fx_builtin_responds(r, mn) || fx_record_responds(r, mn) || fx_process_responds(r, mn) || fx_file_responds(r, mn) ||
         fx_prelude_has(r, mn) || fx_rs_responds(r, mn);
}
/* The same for a function that FFI or Fiddle attached to the class k: the hook of a program is not asked. */
static int fx_ffi_attached_own(FxClass *k, const char *name) {
  const FxMethod *hook = fx_find_smethod(k, sp_sym_intern("__ffi_attached?"));
  if (hook && !(hook->kind == FX_M_DEF && hook->def && fx_library_code(&hook->def->base))) return 0;
  sp_RbVal key;
  return fx_ffi_attached(fx_class_box(k), name, &key) != 0;
}

/* respond_to?(name, include_all): a method of the program or a builtin
   method, a private or protected one with include_all only, else what
   respond_to_missing?(name, include_all) answers, as in CRuby. */
/* defined? and public_method do not take the hook for a name that is a
   private or protected method: hook_past_private is 0 for them. */
static int fx_complex_lacks(const char *mn);   /* responds.c */
static sp_RbVal fx_respond_to_as(sp_RbVal r, sp_RbVal a, sp_RbVal all, int hook_past_private) {
  const char *mn = fx_name_arg(a);
  sp_sym s = sp_sym_intern(mn);
  FxMethod *pm = r.tag == SP_TAG_CLASS ? fx_find_smethod(fx_class_value(r), s) : NULL;
  if (r.tag == SP_TAG_CLASS && !pm && fx_record_smethod_defined(fx_class_value(r), s, 1))
    return sp_box_bool(1);
  /* an undef of the name hides the builtin answers, and the hook still runs for it, as in CRuby */
  const int hidden = !pm && fx_undef_hides(r, s);
  if (!pm && !hidden) pm = fx_find_method(fx_lookup_class(r), s);
  int yes = pm && pm->vis == FX_VIS_PUBLIC;
  if (!yes && !pm && !hidden && !(fx_is_complex(r) && fx_complex_lacks(mn)))
    yes = fx_responds_builtin(r, mn);
  if (!yes && !pm && !hidden) {
    sp_RbVal key;
    yes = fx_ffi_attached(r, mn, &key) != 0;
  }
  if (yes) return sp_box_bool(1);
  if (pm || (!hidden && (fx_kernel_private(mn) || fx_module_private(r, mn)))) {
    if (sp_poly_truthy(all)) return sp_box_bool(1);
    if (!hook_past_private) return sp_box_bool(0);
  }
  FxMethod *m = fx_find_hook(r, "respond_to_missing?");
  if (!m) return sp_box_bool(0);
  SP_GC_SAVE();
  sp_RbVal args[2] = { sp_box_sym(s), sp_box_bool(sp_poly_truthy(all)) };
  SP_GC_ROOT_RBVAL(args[1]);
  return sp_box_bool(sp_poly_truthy(fx_invoke(m, r, 2, args)));
}

static sp_RbVal fx_respond_to(sp_RbVal r, sp_RbVal a, sp_RbVal all) { return fx_respond_to_as(r, a, all, 1); }

/* Raises ArgumentError when the keywords kw have another key than fk. */
static void fx_only_keyword(sp_PolyPolyHash *kw, sp_RbVal fk) {
  sp_int unknown = 0;
  const char *s = "";
  SP_GC_ROOT_STR(s);
  for (sp_int i = 0; i < SP_HLEN(kw); i++) {
    sp_RbVal key = kw->keys[kw->order[i]];
    /* the Symbol fk itself: no == of the program runs */
    if (key.tag == SP_TAG_SYM && key.v.i == fk.v.i) continue;
    s = sp_sprintf("%s%s%s", s, *s ? ", " : "", sp_poly_inspect(key));
    unknown++;
  }
  if (unknown > 0) sp_raise_cls("ArgumentError", sp_sprintf("unknown keyword%s: %s", unknown > 1 ? "s" : "", s));
}

/* The keywords of clone, and of initialize_clone of Object: freeze: alone, which is nil, true or false. Its value,
   nil for none. */
static sp_RbVal fx_clone_kwargs(sp_RbVal h) {
  sp_PolyPolyHash *kw = sp_poly_as_poly_poly_hash(h);
  sp_RbVal fk = sp_box_sym(sp_sym_intern("freeze")), fz = sp_box_nil();
  fx_only_keyword(kw, fk);
  if (sp_PolyPolyHash_has_key(kw, fk)) fz = sp_PolyPolyHash_get(kw, fk);
  if (fz.tag != SP_TAG_NIL && fz.tag != SP_TAG_BOOL)
    sp_raise_cls("ArgumentError", sp_sprintf("unexpected value for freeze: %s", fx_class_of(fz)->name));
  return fz;
}

/* The class of an object of the program under Numeric. */
static int fx_is_numeric_obj(sp_RbVal r) {
  if (!fx_is_fx_object(r)) return 0;
  for (const FxClass *k = fx_class_of(r)->super; k; k = k->super)
    if (k->cls_id < 0) return !strcmp(k->name, "Numeric");
  return 0;
}

static sp_RbVal fx_call1(sp_RbVal r, const char *name, sp_RbVal a) { return fx_send(r, name, 1, &a); }

static const char *const fx_numeric_names[] = {
  "zero?", "nonzero?", "positive?", "negative?", "integer?", "real?", "real", "imaginary", "imag", "finite?", "infinite?",
  "-@", "+@", "abs", "magnitude", "abs2", "to_int", "conj", "conjugate", "rect", "rectangular", "polar", "arg", "angle",
  "phase", "div", "%", "modulo", "divmod", "remainder", "numerator", "denominator", "fdiv", "quo", "floor", "ceil",
  "round", "truncate", "step", "coerce", "eql?", "dup", "clone", NULL };

/* The Float or the Rational that r converts to, as rb_Float and
   rb_convert_type raise. */
static sp_RbVal fx_numeric_to(sp_RbVal r, const char *meth, const char *cls) {
  SP_GC_ROOT_RBVAL(r);
  sp_RbVal x;
  if (!fx_check_funcall(r, meth, 0, NULL, &x)) sp_raise_cls("TypeError", sp_sprintf("can't convert %s into %s", fx_class_of(r)->name, cls));
  if (strcmp(sp_poly_class_name(x), cls))
    sp_raise_cls("TypeError", sp_sprintf("can't convert %s to %s (%s#%s gives %s)", fx_class_of(r)->name, cls,
                                         fx_class_of(r)->name, meth, sp_poly_class_name(x)));
  return x;
}

static int fx_num_prec(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
/* The methods of Numeric on an object of a subclass that the program
   writes, by the operators of the object, as CRuby's Numeric calls them. */
static int fx_numeric_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  int hit = 0;
  for (int i = 0; fx_numeric_names[i] && !hit; i++) hit = !strcmp(name, fx_numeric_names[i]);
  if (!hit || !fx_is_numeric_obj(r)) return 0;
  const sp_RbVal zero = sp_box_int(0);
  SP_GC_ROOT_RBVAL(r);
  if (!strcmp(name, "step")) return 0;   /* (src/prelude.rb has it) */
  /* those of the Float, or of the Rational, that the object converts to */
  if (!strcmp(name, "floor") || !strcmp(name, "ceil") || !strcmp(name, "round") || !strcmp(name, "truncate")) {
    const void *kw = L.kwhash;
    sp_RbVal x = fx_numeric_to(r, "to_f", "Float");
    L.kwhash = kw;   /* (half: of round) */
    if (!argc && name[0] == 'f') *out = sp_poly_floor(x);
    else if (!argc && name[0] == 'c') *out = sp_poly_ceil(x);
    else return fx_num_prec(x, name, argc, argv, out);
    return 1;
  }
  if (!strcmp(name, "numerator") || !strcmp(name, "denominator") || !strcmp(name, "fdiv") || !strcmp(name, "quo")) {
    const int two = name[0] == 'f' || name[0] == 'q';
    if (argc != two) fx_arity_error(argc, two, 0, 0);
    if (name[0] == 'q' && argv[0].tag == SP_TAG_FLT) { *out = fx_call1(r, "fdiv", argv[0]); return 1; }
    sp_RbVal x = name[0] == 'f' ? fx_numeric_to(r, "to_f", "Float")
               : two ? fx_numeric_to(r, "to_r", "Rational") : fx_send(r, "to_r", 0, NULL);
    SP_GC_ROOT_RBVAL(x);
    *out = two ? fx_call1(x, "/", argv[0]) : fx_send(x, name, 0, NULL);
    return 1;
  }
  /* a Numeric is a value: a copy is itself */
  if (!strcmp(name, "dup") || !strcmp(name, "clone")) {
    const int kw = argc == 1 && name[0] == 'c' && fx_is_hash(argv[0]) && argv[0].v.p == L.kwhash;
    if (argc != kw) fx_arity_error(argc, 0, 0, 0);
    sp_RbVal fz = kw ? fx_clone_kwargs(argv[0]) : sp_box_nil();
    if (fz.tag == SP_TAG_BOOL && !fz.v.i) sp_raise_cls("ArgumentError", sp_sprintf("can't unfreeze %s", fx_class_of(r)->name));
    *out = r;
    return 1;
  }
  if (!strcmp(name, "coerce") || !strcmp(name, "eql?")) {
    if (argc != 1) fx_arity_error(argc, 1, 0, 0);
    const int same = fx_class_of(argv[0]) == fx_class_of(r);
    if (name[0] == 'e') {
      *out = sp_box_bool(fx_is_fx_object(argv[0]) && sp_poly_truthy(fx_call1(r, "==", argv[0])));
      return 1;
    }
    /* two values of one class as they are, and any others as two Floats */
    sp_RbVal x = argv[0], y = r;
    SP_GC_ROOT_RBVAL(x);
    SP_GC_ROOT_RBVAL(y);
    if (!same) {
      y = fx_send(sp_box_nil(), "Float", 1, &y);
      x = fx_send(sp_box_nil(), "Float", 1, &x);
    }
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    sp_PolyArray_push(a, x);
    sp_PolyArray_push(a, y);
    *out = sp_box_poly_array(a);
    return 1;
  }
  int want = !strcmp(name, "div") || !strcmp(name, "%") || !strcmp(name, "modulo") || !strcmp(name, "divmod") || !strcmp(name, "remainder");
  if (argc != want) fx_arity_error(argc, want, 0, 0);
#define FX_N(s) (!strcmp(name, (s)))
  if (want) {
    if (FX_N("div")) {
      if (sp_poly_truthy(fx_call1(zero, "==", argv[0]))) sp_raise_cls("ZeroDivisionError", "divided by 0");
      *out = fx_send(fx_call1(r, "/", argv[0]), "floor", 0, NULL);
    }
    else if (FX_N("%") || FX_N("modulo")) {
      sp_RbVal q = fx_call1(r, "div", argv[0]);
      *out = fx_call1(r, "-", fx_call1(argv[0], "*", q));
    } else if (FX_N("divmod")) {
      sp_RbVal q = fx_call1(r, "div", argv[0]);
      SP_GC_ROOT_RBVAL(q);
      sp_RbVal m = fx_call1(r, "%", argv[0]);
      SP_GC_ROOT_RBVAL(m);
      sp_PolyArray *a = sp_PolyArray_new();
      SP_GC_ROOT(a);
      sp_PolyArray_push(a, q);
      sp_PolyArray_push(a, m);
      *out = sp_box_poly_array(a);
    } else {
      sp_RbVal m = fx_call1(r, "%", argv[0]);
      SP_GC_ROOT_RBVAL(m);
      int neg = sp_poly_truthy(fx_call1(r, "<", zero)), oneg = sp_poly_truthy(fx_call1(argv[0], "<", zero));
      *out = !sp_poly_truthy(fx_call1(m, "==", zero)) && neg != oneg ? fx_call1(m, "-", argv[0]) : m;
    }
    return 1;
  }
  if (FX_N("zero?")) *out = sp_box_bool(sp_poly_truthy(fx_call1(r, "==", zero)));
  else if (FX_N("nonzero?")) *out = sp_poly_truthy(fx_send(r, "zero?", 0, NULL)) ? sp_box_nil() : r;
  else if (FX_N("positive?")) *out = fx_call1(r, ">", zero);
  else if (FX_N("negative?")) *out = sp_box_bool(sp_poly_truthy(fx_call1(r, "<", zero)));   /* a Boolean, where positive? is the value of > */
  else if (FX_N("integer?")) *out = sp_box_bool(0);
  else if (FX_N("real?") || FX_N("finite?")) *out = sp_box_bool(1);
  else if (FX_N("infinite?")) *out = sp_box_nil();
  else if (FX_N("imaginary") || FX_N("imag")) *out = zero;
  else if (FX_N("to_int")) *out = fx_send(r, "to_i", 0, NULL);
  else if (FX_N("abs2")) *out = fx_call1(r, "*", r);
  else if (FX_N("abs") || FX_N("magnitude")) *out = sp_poly_truthy(fx_call1(r, "<", zero)) ? fx_send(r, "-@", 0, NULL) : r;
  else if (FX_N("arg") || FX_N("angle") || FX_N("phase"))
    *out = sp_poly_truthy(fx_call1(r, "<", zero)) ? sp_box_float(3.141592653589793) : zero;
  else if (FX_N("-@")) {
    /* 0 - r, as the coerce of r converts the 0 */
    sp_RbVal p = fx_call1(r, "coerce", zero);
    SP_GC_ROOT_RBVAL(p);
    if (!fx_is_array(p) || sp_poly_length(p) != 2) sp_raise_cls("TypeError", "coerce must return [x, y]");
    *out = fx_call1(sp_poly_arr_get(p, 0), "-", sp_poly_arr_get(p, 1));
  } else if (FX_N("rect") || FX_N("rectangular") || FX_N("polar")) {
    int polar = name[0] == 'p';
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    sp_PolyArray_push(a, polar ? fx_send(r, "abs", 0, NULL) : r);
    sp_PolyArray_push(a, polar ? fx_send(r, "arg", 0, NULL) : zero);
    *out = sp_box_poly_array(a);
  } else *out = r;   /* +@, real, conj */
#undef FX_N
  return 1;
}

static int fx_object_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (fx_is_fx_object(r) && fx_numeric_core(r, name, argc, argv, out)) return 1;
  /* Kernel#display: the value, to the write of a port or of $stdout */
  if (!strcmp(name, "display")) {
    if (argc > 1) fx_arity_error(argc, 0, 1, 0);
    SP_GC_ROOT_RBVAL(r);
    fx_send(argc ? argv[0] : fx_gvar_get("$stdout"), "write", 1, &r);
    *out = sp_box_nil();
    return 1;
  }
  if (argc == 2 && !strcmp(name, "respond_to?")) {
    *out = fx_respond_to(r, argv[0], argv[1]);
    return 1;
  }
  /* methods(all = true) and its kin */
  int nmask = fx_names_mask(name);
  if (nmask && argc <= 1) {
    *out = fx_method_names(r, name, nmask, argc == 0 || sp_poly_truthy(argv[0]));
    return 1;
  }
  /* a dup or clone of an object of the program takes no argument, but the keywords of clone */
  if (argc > 0 && (!strcmp(name, "dup") || !strcmp(name, "clone")) && fx_is_fx_object(r) && !fx_is_native_obj(r) &&
      !(argc == 1 && name[0] == 'c' && fx_is_hash(argv[0]) && argv[0].v.p == L.kwhash))
    fx_arity_error(argc, 0, 0, 0);
  if (argc > 0 && (!strcmp(name, "dup") || !strcmp(name, "clone")) && r.tag == SP_TAG_CLASS && fx_class_value(r) &&
      !(argc == 1 && name[0] == 'c' && fx_is_hash(argv[0]) && argv[0].v.p == L.kwhash) && fx_class_copyable(fx_class_value(r)))
    fx_arity_error(argc, 0, 0, 0);
  /* clone(freeze: v) goes with the calls of no argument */
  if (argc == 0 || (argc == 1 && !strcmp(name, "clone") && fx_is_hash(argv[0]) && argv[0].v.p == L.kwhash)) {
    if (!strcmp(name, "class")) {
      *out = fx_class_box(fx_class_of(r));
      return 1;
    }
    /* an immediate value is frozen, and so is a number on the heap (a
       Bignum, a Rational, a Complex); another heap value carries the flag,
       and a class keeps its own */
    if (!strcmp(name, "frozen?")) {
      int heap = r.tag == SP_TAG_OBJ && r.v.p && !sp_poly_is_rat_kind(r) && r.cls_id != SP_BUILTIN_COMPLEX;
      FxClass *k = fx_class_value(r);
      *out = sp_box_bool(k ? k->frozen : heap ? sp_gc_is_frozen(r.v.p) || fx_proc_frozen(r) : 1);
      return 1;
    }
    if (!strcmp(name, "freeze")) {
      if ((r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_QUEUE) ||
          (fx_is_fx_object(r) && (fx_queue_kind(fx_class_of(r)) == 2 || fx_queue_kind(fx_class_of(r)) == 3)))
        sp_raise_cls("TypeError", sp_sprintf("cannot freeze %s", sp_poly_inspect(r)));
      FxClass *k = fx_class_value(r);
      if (k) k->frozen = 1;
      else if (fx_is_fx_object(r) || (r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_EXCEPTION && r.v.p))
        { sp_gc_freeze(r.v.p); fx_native_freeze(r); }
      /* an object of the kernel: the stores of the kernel's code ask the same bit */
      else if (fx_is_kernel_object(r)) sp_gc_freeze(r.v.p);
      else if (r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_PROC && r.v.p) ((FxProc *)r.v.p)->p.frozen = 1;
      /* a Thread, a Fiber, a Mutex and a ConditionVariable keep the bit in
         the header of the runtime; the main thread and the root fiber are
         statics with such a header */
      else if (r.tag == SP_TAG_OBJ && r.v.p &&
               (r.cls_id == SP_BUILTIN_THREAD || r.cls_id == SP_BUILTIN_FIBER || r.cls_id == SP_BUILTIN_MUTEX ||
                r.cls_id == SP_BUILTIN_CONDVAR || r.cls_id == SP_BUILTIN_METHOD || r.cls_id == SP_BUILTIN_TIME))
        sp_gc_freeze(r.v.p);
      *out = r;
      return 1;
    }
    if (!strcmp(name, "itself")) { *out = r; return 1; }
    /* dup and clone of an object of the program: a new instance with the
       ivars, then initialize_dup or initialize_clone of the program, else
       its initialize_copy. clone keeps the singleton class and the frozen
       flag, which freeze: sets or clears; a Data stays frozen. */
    int ckw = argc == 1 && !strcmp(name, "clone") && fx_is_hash(argv[0]) && argv[0].v.p == L.kwhash;
    /* an object of the kernel: the runtime copies its fields and runs the
       initialize_copy of the kernel (sp_user_init_copy_hook). clone keeps
       the singleton class, and a Data stays frozen. */
    if (argc == ckw && (!strcmp(name, "dup") || !strcmp(name, "clone")) && fx_is_kernel_object(r)) {
      SP_GC_ROOT_RBVAL(r);
      sp_RbVal fz = ckw ? fx_clone_kwargs(argv[0]) : sp_box_nil();
      sp_RbVal cp;
      FX_UNLOCKED_ROOT(cp = name[0] == 'd' ? sp_poly_dup(r, 0)
                                           : sp_poly_clone_freeze(r, fz.tag == SP_TAG_NIL ? -1 : sp_poly_truthy(fz)),
                       SP_GC_ROOT_RBVAL(cp));
      if (name[0] == 'c') fx_singleton_copy(r, cp);
      if (fx_is_a(r, fx_builtin("Data"))) sp_gc_freeze(cp.v.p);
      *out = cp;
      return 1;
    }
    if (argc == ckw && (!strcmp(name, "dup") || !strcmp(name, "clone")) && fx_is_fx_object(r) && !fx_is_native_obj(r) &&
        !fx_bsub_tail(r)) {
      SP_GC_ROOT_RBVAL(r);
      FxObject *o = (FxObject *)r.v.p;
      FxClass *c = fx_class_by_id(o->cls_id);
      sp_RbVal cp = fx_new_object(c);
      SP_GC_ROOT_RBVAL(cp);
      if (o->iv) {
        sp_PolyArray *iv = sp_PolyArray_dup(o->iv);
        sp_gc_wb(cp.v.p);
        ((FxObject *)cp.v.p)->iv = iv;
        if (o->iv_order) {
          sp_IntArray *ord = sp_IntArray_dup(o->iv_order);
          sp_gc_wb(cp.v.p);
          ((FxObject *)cp.v.p)->iv_order = ord;
        }
      }
      fx_native_copy(cp);
      sp_RbVal fz = ckw ? fx_clone_kwargs(argv[0]) : sp_box_nil();
      if (name[0] == 'c') fx_singleton_copy(r, cp);
      FxClass *lk = fx_lookup_class(cp);
      const char *hook = name[0] == 'd' ? "initialize_dup" : "initialize_clone";
      if (fx_find_method(lk, sp_sym_intern(hook))) {
        sp_RbVal av[2] = { r, ckw ? argv[0] : sp_box_nil() };
        if (fz.tag != SP_TAG_NIL) L.kwhash = argv[0].v.p;
        fx_send(cp, hook, fz.tag != SP_TAG_NIL ? 2 : 1, av);
      } else if (fx_find_method(lk, sp_sym_intern("initialize_copy"))) {
        fx_send(cp, "initialize_copy", 1, &r);
      }
      int data = fx_record_of(c) && fx_record_of(c)->record == FX_REC_DATA;
      if (data || (name[0] == 'c' && (fz.tag == SP_TAG_NIL ? sp_gc_is_frozen(r.v.p) : fz.v.b))) { sp_gc_freeze(cp.v.p); fx_native_freeze(cp); }
      *out = cp;
      return 1;
    }
    /* (a class or a module; the kinds that fx_class_copyable leaves out stay without the method) */
    if (argc == ckw && (!strcmp(name, "dup") || !strcmp(name, "clone")) && r.tag == SP_TAG_CLASS) {
      FxClass *k = fx_class_value(r);
      if (k && k->singleton) sp_raise_cls("TypeError", "can't copy singleton class");
      if (k && fx_class_copyable(k)) {
        sp_RbVal fz = ckw ? fx_clone_kwargs(argv[0]) : sp_box_nil();
        *out = fx_class_copy(r, k, name[0] == 'c', fz, ckw ? argv[0] : sp_box_nil());
        return 1;
      }
    }
    /* the ids of CRuby for an Integer, nil, true and false; the identity
       of any other value */
    if (!strcmp(name, "object_id") || !strcmp(name, "__id__")) {
      if (r.tag == SP_TAG_INT) *out = sp_box_int(2 * r.v.i + 1);
      else if (r.tag == SP_TAG_NIL) *out = sp_box_int(4);
      else if (r.tag == SP_TAG_BOOL) *out = sp_box_int(r.v.b ? 20 : 0);
      else *out = sp_box_int((sp_int)(uintptr_t)sp_poly_identity_ptr(r));
      return 1;
    }
    if (!strcmp(name, "nil?")) { *out = sp_box_bool(r.tag == SP_TAG_NIL); return 1; }
    /* the defaults, also for super from a user to_s or inspect */
    if (fx_is_fx_object(r) && !strcmp(name, "to_s")) {
      *out = sp_box_str_new(sp_str_dup(fx_default_to_s(r.cls_id, r.v.p)));
      return 1;
    }
    if (fx_is_fx_object(r) && !strcmp(name, "inspect")) {
      *out = sp_box_str_new(sp_str_dup(fx_default_inspect(r.cls_id, r.v.p)));
      return 1;
    }
    if (!strcmp(name, "instance_variables")) {
      fx_ostruct_list_gap(r);
#ifdef FX_KERNEL_IVARS
      const sp_insp_cls *d = fx_kernel_ivrow(r);
      if (d) { *out = fx_kernel_ivars(d, r); return 1; }
#endif
      sp_RbVal h = fx_ivar_holder(r);
      if (fx_ivar_in_map(r, h)) { *out = sp_box_poly_array(sp_bivar_list(r)); return 1; }
      sp_PolyArray *a = sp_PolyArray_new();
      SP_GC_ROOT(a);
      if (fx_is_fx_object(h) && !fx_is_native_obj(h)) {
        FxObject *o = (FxObject *)h.v.p;
        FxClass *c = fx_class_by_id(o->cls_id);
        /* the members of a Struct have slots too, under names with no @ */
        if (o->iv && o->iv_order) {
          for (sp_int j = 0; j < o->iv_order->len; j++) {
            int i = (int)o->iv_order->data[o->iv_order->start + j];
            if (i >= 0 && i < c->nivars && i < o->iv->len &&
                sp_sym_to_s(c->ivars[i])[0] == '@' && !fx_ivar_gone(o->iv->data[i]))
              sp_PolyArray_push(a, sp_box_sym(c->ivars[i]));
          }
        } else {
          for (int i = 0; o->iv && i < c->nivars && i < o->iv->len; i++)
            if (sp_sym_to_s(c->ivars[i])[0] == '@' && !fx_ivar_gone(o->iv->data[i]))
              sp_PolyArray_push(a, sp_box_sym(c->ivars[i]));
        }
      }
      *out = sp_box_poly_array(a);
      return 1;
    }
  }
  if (argc == 1) {
    sp_RbVal a = argv[0];
    if (!strcmp(name, "instance_variable_defined?")) {
      *out = sp_box_bool(fx_ivar_defined(r, fx_ivar_name(r, a)));
      return 1;
    }
    if (!strcmp(name, "is_a?") || !strcmp(name, "kind_of?") || !strcmp(name, "instance_of?")) {
      FxClass *k = fx_class_value(a);
      if (!k) sp_raise_cls("TypeError", "class or module required");
      *out = sp_box_bool(name[0] == 'i' && name[1] == 'n' ? fx_class_of(r) == k : fx_is_a(r, k));
      return 1;
    }
    if (fx_is_fx_object(r) && (!strcmp(name, "==") || !strcmp(name, "equal?") || !strcmp(name, "eql?"))) {
      *out = sp_box_bool(fx_is_fx_object(a) && a.v.p == r.v.p);
      return 1;
    }
    /* equal?: the same object; an immediate value by its bits */
    if (!strcmp(name, "equal?")) {
      *out = sp_box_bool(r.tag == a.tag && r.cls_id == a.cls_id && r.v.i == a.v.i);
      return 1;
    }
    if (fx_is_fx_object(r) && !strcmp(name, "!=")) {
      *out = sp_box_bool(!sp_poly_truthy(fx_send(r, "==", 1, argv)));
      return 1;
    }
    if (!strcmp(name, "respond_to?")) {
      *out = fx_respond_to(r, a, sp_box_bool(0));
      return 1;
    }
    /* Object#===: the same object, or ==; Range, Regexp, Proc and a class
       answer their own before this */
    if (!strcmp(name, "===")) {
      int same = r.tag == a.tag && r.cls_id == a.cls_id && r.v.i == a.v.i;
      *out = sp_box_bool(same || sp_poly_truthy(fx_send(r, "==", 1, argv)));
      return 1;
    }
    /* method and public_method: a Method value (iter.c) */
    if (!strcmp(name, "method") || !strcmp(name, "public_method")) {
      /* (a to_str runs once, and before the text of the class is made, which it could free) */
      a = sp_box_sym(sp_sym_intern(fx_name_arg(a)));
      if (fx_method_value_new(r, a, name[0] == 'p', out)) return 1;
      FxClass *on = r.tag == SP_TAG_CLASS ? fx_meta_of(fx_class_value(r)) : fx_lookup_class(r);
      sp_sym sym = (sp_sym)a.v.i;
      const char *mn = sp_sym_to_s(sym);
      const FxMethod *hidden = NULL;
      if (name[0] == 'p')
        hidden = r.tag == SP_TAG_CLASS ? fx_find_smethod(fx_class_value(r), sym) : fx_find_method(on, sym);
      sp_exc_stage_recv(fx_class_box(on));
      sp_exc_stage_name(mn);
      if (hidden && hidden->vis != FX_VIS_PUBLIC)
        sp_raise_cls("NameError", sp_sprintf("method '%s' for class '%s' is %s", mn, on->name,
                                             hidden->vis == FX_VIS_PRIVATE ? "private" : "protected"));
      sp_raise_cls("NameError", sp_sprintf("undefined method '%s' for class '%s'", mn, on->name));
    }
    if (!strcmp(name, "singleton_method")) {
      sp_sym s = sp_sym_intern(fx_name_arg(a));
      FxClass *k = fx_class_value(r), *sg = k ? NULL : fx_singleton_of(r, 0);
      FxMethod *m = k ? fx_table_get(&k->smethods, s) : NULL;
      for (const FxEntry *e = sg ? sg->chain : NULL; e && !m; e = e->next) m = fx_table_get(&e->mod->methods, s);
      if (m && m->kind != FX_M_UNDEF) { *out = fx_method_value_make(r, m, s, NULL, 0); return 1; }
      SP_GC_ROOT_RBVAL(r);
      sp_exc_stage_recv(r);
      sp_exc_stage_name(sp_sym_to_s(s));
      sp_raise_cls("NameError", sp_sprintf("undefined singleton method '%s' for '%s'", sp_sym_to_s(s), sp_poly_to_s(r)));
    }
    if (!strcmp(name, "instance_variable_get")) {
      *out = fx_ivar_get(r, fx_ivar_name(r, a));
      return 1;
    }
    if (!strcmp(name, "remove_instance_variable")) { *out = fx_ivar_remove(r, a); return 1; }
  }
  /* Comparable#between? and #clamp from the operators, which answer from
     <=> (fx_comparable) */
  if (argc == 2 && (fx_is_fx_object(r) || fx_is_stat(r)) && !strcmp(name, "between?") && fx_is_a(r, fx_builtin("Comparable"))) {
    *out = sp_box_bool(!sp_poly_truthy(fx_send(r, "<", 1, &argv[0])) && !sp_poly_truthy(fx_send(r, ">", 1, &argv[1])));
    return 1;
  }
  if ((argc == 1 || argc == 2) && (fx_is_fx_object(r) || fx_is_stat(r)) && !strcmp(name, "clamp") && fx_is_a(r, fx_builtin("Comparable"))) {
    *out = fx_object_clamp(r, argc, argv);
    return 1;
  }
  if (argc == 2 && !strcmp(name, "instance_variable_set")) {
    fx_ivar_set(r, fx_ivar_name(r, argv[0]), argv[1]);
    *out = argv[1];
    return 1;
  }
  if (argc >= 1 && (!strcmp(name, "send") || !strcmp(name, "__send__") || !strcmp(name, "public_send"))) {
    *out = fx_send_v(r, fx_name_arg(argv[0]), argc - 1, argv + 1, NULL, name[0] == 'p' ? 2 : 0, NULL);
    return 1;
  }
  return 0;
}

/* ---- builtin methods of a Class or Module value ---- */

/* Whether the lookup of name from k stops at an undef (FX_M_UNDEF) before
   it finds a method */
static int fx_undef_hit(const FxClass *k, sp_sym name) {
  for (const FxEntry *e = fx_anc_first(k); e; e = fx_anc_next(e)) {
    FxMethod *m = fx_table_get(fx_entry_table(e), name);
    if (m) return m->kind == FX_M_UNDEF;
  }
  return 0;
}

/* The frame that holds the default visibility for a def in frame f: a
   block frame shares that of its scope. */
static FxFrame *fx_vis_frame(FxFrame *f) {
  while (f->parent && !f->vis_scope) f = f->parent;
  return f;
}

/* The visibility of a method that frame f defines. A definition through
   a receiver (f is NULL) is public. */
static int fx_scope_vis(FxFrame *f) {
  return f ? fx_vis_frame(f)->vis : FX_VIS_PUBLIC;
}

/* Set the default visibility of the scope of frame f, which a Proc that
   kept the frame (its heap copy, FxEnv) and the frame on the C stack
   share: both are set. */
static void fx_set_scope_vis(FxFrame *f, int vis) {
  FxFrame *vf = fx_vis_frame(f);
  vf->vis = vis;
  if (vf->env) vf->env->frame.vis = vis;
  else if (vf->heap && vf->depth < vf->fs->depth && vf->fs->serial[vf->depth] == vf->serial) ((FxEnv *)vf)->stack->vis = vis;
}

static void fx_define_vis(FxClass *k, FxMethod *m, int singleton, int vis) {
  m->vis = vis;
  fx_define_method(k, m, singleton);
}

/* attr_*; inside class << self, the accessors are class methods. */
/* Answers the names of the methods: [:x, :x=] for attr_accessor :x */
static sp_RbVal fx_attr(FxClass *k, int reader, int writer, int singleton, int vis, int argc, sp_RbVal *argv) {
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (int i = 0; i < argc; i++) {
    sp_RbVal v = fx_name_value(argv[i]);
    SP_GC_ROOT_RBVAL(v);
    const char *n = fx_name_arg(v);
    if (!fx_plain_name(v, n, 0)) fx_bad_name(fx_class_box(singleton ? fx_meta_of(k) : k), v, n, fx_name_message(SPL("invalid attribute name '"), n, SPL("'")));
    sp_sym name = sp_sym_intern(n), ivar = sp_sym_intern(sp_sprintf("@%s", n));
    if (reader) {
      fx_redefines_compiled(k, singleton, name, fx_const_here(), FX_OVER_ALL);
      fx_define_vis(k, fx_method_new(FX_M_READER, name, NULL, ivar, k), singleton, vis);
      sp_PolyArray_push(a, sp_box_sym(name));
    }
    if (writer) {
      sp_sym set = sp_sym_intern(sp_sprintf("%s=", sp_sym_to_s(name)));
      fx_redefines_compiled(k, singleton, set, fx_const_here(), FX_OVER_ALL);
      fx_define_vis(k, fx_method_new(FX_M_WRITER, set, NULL, ivar, k), singleton, vis);
      sp_PolyArray_push(a, sp_box_sym(set));
    }
  }
  return sp_box_poly_array(a);
}

/* Whether an ancestor of k is a builtin class or module other than
   Object, Kernel and BasicObject (Comparable, Exception, ...). */
static int fx_builtin_ancestor(const FxClass *k) {
  for (const FxEntry *e = fx_anc_first(k); e; e = fx_anc_next(e))
    if ((e->mod->cls_id < 0 || (e->mod->native && fx_rs_has_row(e->mod->name))) && e->mod != L.object &&
        strcmp(e->mod->name, "Kernel") && strcmp(e->mod->name, "BasicObject"))
      return 1;
  return 0;
}

/* Whether k has no builtin method of the name: a class or a module of
   the program, and a name that Object, Kernel and BasicObject do not
   define. The ancestors are of the program, or CRuby gives the builtin
   ones no public method of the name. */
static int fx_no_builtin_method(const FxClass *k, const char *name) {
  if (k->cls_id < FX_CLS_BASE || k == L.object || k->record || k->native) return 0;
  if (fx_object_method_name(name) || fx_kernel_private(name) || fx_basic_private(name)) return 0;
  if (!fx_builtin_ancestor(k)) return 1;
  /* a builtin ancestor: the table of the public methods of CRuby tells,
     but after a require of a feature and for a class with no row */
  if (fx_feature_loaded || fx_rs_defined(k, name, 1) != 0) return 0;
  /* the private methods of the builtin ancestors (Module#included,
     Random#marshal_dump, and sqrt for a class that includes Math) */
  for (const FxEntry *e = fx_anc_first(k); e; e = fx_anc_next(e))
    if (e->mod->cls_id < 0 && fx_rs_private(e->mod->name, name)) return 0;
  return 1;
}

/* Whether a builtin ancestor of k has a private method of the name that a
   super reaches. With owner in the ancestors, only the ancestors after it
   count: a method that the program gives to a builtin class stands in for
   the builtin one. A singleton method (single) has its owner in no entry
   of k. A super does not reach the private methods of a builtin module
   but Kernel (Math#sqrt), so they do not count. */
static int fx_builtin_private(const FxClass *k, const FxClass *owner, int single, const char *name) {
  int after = 1;
  for (const FxEntry *e = fx_anc_first(k); e; e = fx_anc_next(e))
    if (!single && e->mod == owner) after = 0;
  for (const FxEntry *e = fx_anc_first(k); e; e = fx_anc_next(e)) {
    const FxClass *c = e->mod;
    if (!after) {
      after = c == owner;
      continue;
    }
    if (c->cls_id >= FX_CLS_BASE || (c->is_module && strcmp(c->name, "Kernel"))) continue;
    if (!strcmp(c->name, "Kernel") ? fx_kernel_private(name)
        : !strcmp(c->name, "BasicObject") ? fx_basic_private(name) : fx_rs_private(c->name, name))
      return 1;
  }
  return 0;
}

/* A parameter list, and that of a block, that can take the ruby2_keywords flag. */
static int fx_r2k_params(const pm_parameters_node_t *ps) {
  return ps && ps->rest && PM_NODE_TYPE_P(ps->rest, PM_REST_PARAMETER_NODE) && !ps->keywords.size &&
         !ps->keyword_rest && !ps->posts.size;
}
static int fx_r2k_block(const pm_node_t *node) {
  const pm_node_t *bp = NULL, *body;
  const pm_constant_id_list_t *locals;
  fx_block_parts(node, &locals, &bp, &body);
  return bp && PM_NODE_TYPE_P(bp, PM_BLOCK_PARAMETERS_NODE) &&
         fx_r2k_params(((const pm_block_parameters_node_t *)bp)->parameters);
}

/* Whether a method has a rest parameter, and no keyword, keyword rest or
   post parameter: a def, or a define_method body. */
static int fx_r2k_eligible(const FxMethod *m) {
  const pm_parameters_node_t *ps = NULL;
  if (m->kind == FX_M_DEF && m->def) ps = m->def->parameters;
  else if (m->kind == FX_M_PROC && m->proc) {
    const FxBlock *b = &((FxProc *)m->proc)->b;
    return b->node && fx_r2k_block(b->node);
  }
  return fx_r2k_params(ps);
}

/* Sets the visibility of the method name of k, or of the singleton
   method: a method of an ancestor gets a copy in k, and a builtin method
   gets an entry (FX_M_BUILTIN). */
static int fx_library_class(const FxClass *k);   /* load.c */
/* singleton: 1 for the class methods of k, 2 for those of its singleton class, which are not modeled: no name is
   refused there. */
static void fx_set_vis(FxClass *k, int singleton, int vis, sp_sym name) {
  const int check = singleton == 1;
  singleton = singleton != 0;
  FxMethod *m = fx_table_get(singleton ? &k->smethods : &k->methods, name);
  if (m) { m->vis = vis; return; }
  m = singleton ? fx_find_smethod(k, name) : fx_find_method(k, name);
  if (m) {
    /* the copy is at the entry of the method it copies, as an alias is: a
       method of a module that k extends is not a class method */
    FxMethod *c = fx_method_copy(m, vis);
    if (c->owner != k) c->home = k, c->home_single = (uint8_t)singleton;
    fx_define_method(k, c, singleton);
    c->single = m->single;
    return;
  }
  const char *n = sp_sym_to_s(name);
  if (!singleton && fx_no_builtin_method(k, n))
    sp_raise_cls("NameError", sp_sprintf("undefined method '%s' for %s '%s'", n, k->is_module ? "module" : "class",
                                         k->name));
  int via;
  /* (a builtin class can lack a method here that CRuby has) */
  if (check && k->by_program && !fx_library_class(k) &&
      !fx_responds_builtin(fx_class_box(k), n) && !fx_ffi_attached_own(k, n) && !fx_kernel_private(n) && !fx_module_private(fx_class_box(k), n) &&
      /* (Class undefines what is for a module alone) */
      (!sp_core_method_vis(k->is_module ? "Module" : "Class", n, 1, &via) ||
       (!k->is_module && (!strcmp(n, "module_function") || !strcmp(n, "refine") || !strcmp(n, "append_features") ||
                          !strcmp(n, "prepend_features") || !strcmp(n, "extend_object")))) &&
      strcmp(n, "singleton_method_added") && strcmp(n, "gem_original_require"))
    sp_raise_cls("NameError", sp_sprintf("undefined method '%s' for class '#<Class:%s>'", n, k->name));
  fx_define_vis(k, fx_method_new(FX_M_BUILTIN, name, NULL, 0, k), singleton, vis);
}

/* The names of private :a, "b", [:c, :d] (what attr_* answers). */
static void fx_set_vis_args(FxClass *k, int singleton, int vis, int argc, sp_RbVal *argv) {
  for (int i = 0; i < argc; i++) {
    sp_RbVal a = argv[i];
    if (a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id)) {
      SP_GC_ROOT_RBVAL(a);
      for (sp_int j = 0; j < sp_poly_length(a); j++) {
        sp_RbVal e = sp_poly_arr_get(a, j);
        fx_set_vis_args(k, singleton, vis, 1, &e);
      }
      continue;
    }
    fx_set_vis(k, singleton, vis, sp_sym_intern(fx_name_arg(a)));
  }
}

/* What private and its kin answer: nil, the argument, or the arguments. */
static sp_RbVal fx_vis_answer(int argc, sp_RbVal *argv) {
  if (argc == 0) return sp_box_nil();
  if (argc == 1) return argv[0];
  sp_PolyArray *a = sp_PolyArray_new();
  for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
  return sp_box_poly_array(a);
}

/* The visibilities that a reflection method asks about, as a mask of
   1 << FX_VIS_*: method_defined? and instance_methods take public and
   protected, public_method_defined? only public, and so on. 0 when name
   is no such method. */
static int fx_vis_mask(const char *name) {
  static const struct { const char *prefix; int mask; } kinds[] = {
    { "public_", 1 << FX_VIS_PUBLIC }, { "private_", 1 << FX_VIS_PRIVATE },
    { "protected_", 1 << FX_VIS_PROTECTED }, { "", 1 << FX_VIS_PUBLIC | 1 << FX_VIS_PROTECTED }
  };
  for (size_t i = 0; i < sizeof kinds / sizeof kinds[0]; i++) {
    size_t n = strlen(kinds[i].prefix);
    if (strncmp(name, kinds[i].prefix, n)) continue;
    if (!strcmp(name + n, "method_defined?") || !strcmp(name + n, "instance_methods")) return kinds[i].mask;
  }
  return 0;
}

/* Whether Kernel is among the ancestors of k: a class has it through
   Object, and a class of BasicObject has not. */
static int fx_has_kernel(const FxClass *k) {
  for (const FxClass *c = k; c; c = c->super)
    if (c == L.object) return 1;
  for (const FxEntry *e = fx_anc_first(k); e; e = fx_anc_next(e))
    if (!strcmp(e->mod->name, "Kernel")) return 1;
  return 0;
}

/* Whether the table tells the methods of the native class k: k has a row,
   or a native superclass of k has one (a subclass of
   Thread::Backtrace::Location or of Binding). */
static int fx_native_has_row(const FxClass *k) {
  for (; k && k->native; k = k->super) if (fx_rs_has_row(k->name)) return 1;
  return 0;
}

/* method_defined?(name, inherit = true) and its kin. A method of the
   program answers by its visibility. With no such method, a class of the
   program has the methods of Object and Kernel only; any other builtin
   method is not known here, which is a gap. */
static int fx_method_defined(FxClass *k, int mask, sp_sym name, int inherit) {
  FxMethod *m = inherit ? fx_find_method(k, name) : fx_table_get(&k->methods, name);
  if (m) return m->kind != FX_M_UNDEF && (mask >> m->vis) & 1;
  /* a record defines the accessors of its members in its table: a Data
     class has no writer */
  const FxClass *rec = fx_record_of(k);
  for (int i = 0; rec && i < rec->nmembers; i++) {
    const char *mn = sp_sym_to_s(rec->members[i]), *n = sp_sym_to_s(name);
    size_t len = strlen(mn);
    if (!strncmp(n, mn, len) && (!n[len] || !strcmp(n + len, "="))) return 0;
  }
  const char *n = sp_sym_to_s(name);
  if (inherit && fx_undef_in(k, name, 0)) return 0;
  if (k->cls_id < FX_CLS_BASE || (k->native && !k->native_sub) || (inherit && fx_builtin_ancestor(k))) {
    /* the public builtin methods of CRuby answer from the table, which has
       the methods of the features of the runtime too (tools/responds_gen.rb);
       a miss is no method for a query without private, as CRuby has few
       protected builtin methods */
    int d = (k->native && !k->native_sub && !fx_native_has_row(k)) ? -1 : fx_rs_defined(k, n, inherit);
    if (d == 1) return (mask >> FX_VIS_PUBLIC) & 1;
    if (d < 0) fx_gap(sp_sprintf("%s.method_defined? of a builtin method", k->name));
    /* the private builtin methods of the class and its ancestors, which
       the table has apart from the public ones, and those of Kernel and
       BasicObject that a class inherits */
    if (fx_rs_private_defined(k, n, inherit) || (inherit && !k->is_module && ((fx_kernel_private(n) && fx_has_kernel(k)) || fx_basic_private(n))))
      return (mask >> FX_VIS_PRIVATE) & 1;
    return 0;
  }
  /* a method of Object or Kernel, which a class inherits and a module
     does not */
  if (!inherit || k->is_module) return 0;
  if (fx_basic_private(n)) return (mask >> FX_VIS_PRIVATE) & 1;
  if (fx_rs_instance("BasicObject", n)) return (mask >> FX_VIS_PUBLIC) & 1;
  if (!fx_has_kernel(k) || !(fx_object_method_name(n) || fx_kernel_private(n))) return 0;
  return (mask >> (fx_kernel_private(n) ? FX_VIS_PRIVATE : FX_VIS_PUBLIC)) & 1;
}

/* instance_methods(false) and its kin: the methods that k itself defines,
   in the order of definition, and for a builtin class its builtin methods
   (fx_builtin_names). With inherit, those of the ancestors too, as
   Kernel#methods lists them. A native class of a package keeps its
   methods in C, which the tables do not know. */
static sp_RbVal fx_instance_methods(FxClass *k, int mask, int inherit) {
  if (k->native && !k->native_sub && !fx_native_has_row(k)) fx_gap(sp_sprintf("%s.instance_methods of a native class", k->name));
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  if (inherit) for (const FxEntry *e = fx_anc_first(k); e; e = fx_anc_next(e)) fx_class_names(a, e->mod, mask);
  else fx_class_names(a, k, mask);
  return fx_names_done(a);
}

/* Whether k is o or has o among its ancestors. */
static int fx_class_inherits(const FxClass *k, const FxClass *o) {
  if (k == o) return 1;
  for (const FxEntry *e = fx_anc_first(k); e; e = fx_anc_next(e)) if (e->mod == o) return 1;
  return 0;
}

/* define_method(name, method) and define_singleton_method: the body of a
   Method or an UnboundMethod becomes a method of k. CRuby's rule for what
   binds: a method of a module to any class; a method of a class to that
   class and its subclasses; a class method (an entry of a singleton table)
   to the singleton side of its class and its subclasses alone; a Method of
   a builtin to its class and its subclasses. A builtin method becomes an
   entry that calls it by name, as an alias of one does. Answers the
   name. */
static sp_RbVal fx_define_from_method(FxClass *k, int singleton, int vis, sp_sym name, const FxMethodValue *mv) {
  const FxMethod *m = mv->m;
  FxMethod *c;
  if (m) {
    FxClass *owner = m->owner;
    /* a class method: the entry of the singleton table of its owner, or of
       the singleton class of an object */
    int smeth = owner->singleton || m->single || fx_table_get(&owner->smethods, m->name) == m;
    int ok;
    if (owner->is_module) ok = 1;   /* a method of a module binds to any class, as in CRuby */
    else if (smeth) ok = (singleton || k->singleton) && fx_class_inherits(k, owner);   /* onto the singleton side of its class or a subclass */
    else ok = singleton ? owner == L.object || fx_class_inherits(fx_meta_of(k), owner) : fx_class_inherits(k, owner);
    if (!ok) {
      if (smeth) sp_raise_cls("TypeError", "can't bind singleton method to a different class");
      sp_raise_cls("TypeError", sp_sprintf("bind argument must be a subclass of %s", owner->name));
    }
    c = fx_method_copy(m, m->vis);
    if (m->owner != k) fx_method_defn(c);
    c->orig = m->orig != FX_NO_SYM ? m->orig : m->name;
    /* the copy is a method of k: super goes on from k (fx_find_super), while
       the constants of the body stay those of where it was written */
    if (!c->lexical) c->lexical = m->owner;
    c->owner = k;
    c->home = NULL;
  } else {
    /* a method of a builtin module binds to any class or module, as in CRuby;
       a method of a builtin class binds to that class and its subclasses */
    const FxClass *bo = mv->bowner ? mv->bowner : (mv->bm.unbound ? mv->klass : fx_class_of(mv->recv));
    int ok = !bo || bo->is_module ||
             (singleton ? fx_class_inherits(fx_meta_of(k), bo) : fx_class_inherits(k, bo));
    if (!ok)
      sp_raise_cls("TypeError", sp_sprintf("bind argument must be a subclass of %s", bo->name));
    c = fx_method_new(FX_M_BUILTIN, name, NULL, 0, k);
    c->builtin = mv->name;
    c->data_to_h = fx_data_to_h_choice(k, singleton, sp_sym_to_s(mv->name));
    c->bound_mod = !bo ? 0 : !strcmp(bo->name, "Enumerable") ? FX_BOUND_ENUM : !strcmp(bo->name, "Comparable") ? FX_BOUND_CMP : 0;
    c->vis = FX_VIS_PUBLIC;
  }
  c->name = name;
  fx_define_vis(k, c, singleton, vis);
  return sp_box_sym(name);
}

/* define_method(name) { ... } and define_method(name, proc): a method whose
   body is the block (FX_M_PROC), or a copy of a Method's
   (fx_define_from_method). Answers the name. */
static sp_RbVal fx_define_proc_method(FxClass *k, int singleton, int vis, int argc, sp_RbVal *argv,
                                        const FxBlock *blk) {
  if (argc != 1 && argc != 2) fx_arity_error(argc, 1, 1, 0);
  sp_sym name = sp_sym_intern(fx_name_arg(argv[0]));
  sp_RbVal body, of;
  if (argc == 2 || blk) fx_redefines_compiled(k, singleton, name, fx_const_here(), FX_OVER_ALL);
  if ((argc == 2 || blk) && fx_singleton_owner(k, &of) && fx_singleton_frozen(of)) fx_raise_frozen(of);
  if (argc == 2) {
    body = argv[1];
    if (fx_is_method_value(body)) return fx_define_from_method(k, singleton, vis, name, (const FxMethodValue *)body.v.p);
    body = fx_proc_in(body);
    if (!fx_is_proc(body)) {
      const char *cls = sp_poly_class_name(body);
      sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Proc/Method/UnboundMethod)", cls));
    }
  } else {
    if (!blk) sp_raise_cls("ArgumentError", "tried to create Proc object without a block");
    body = fx_block_proc(blk);
  }
  if (L.nprocs == L.procs_cap) {
    L.procs_cap = L.procs_cap ? L.procs_cap * 2 : 16;
    L.procs = realloc(L.procs, sizeof *L.procs * (size_t)L.procs_cap);
  }
  L.procs[L.nprocs++] = body.v.p;
  FxMethod *m = fx_method_new(FX_M_PROC, name, NULL, 0, k);
  m->proc = body.v.p;
  fx_define_vis(k, m, singleton, vis);
  return sp_box_sym(name);
}

/* CRuby names nil, true and false by their literal in this message. */
static const char *fx_not_module_msg(sp_RbVal v, const FxClass *m) {
  const char *n = m ? "Class" : v.tag == SP_TAG_NIL ? "nil" : v.tag == SP_TAG_BOOL ? (v.v.b ? "true" : "false") : sp_poly_class_name(v);
  return sp_sprintf("wrong argument type %s (expected Module)", n);
}

/* The singleton class that extend of obj changes: that of a class is its
   metaclass. */
static FxClass *fx_extend_target(sp_RbVal obj) {
  FxClass *c = fx_class_value(obj);
  if (c) {
    if (c->frozen) fx_raise_frozen(obj);
    return fx_meta_of(c);
  }
  /* nil, true and false extend their own classes; an Integer, a Float and a
     Symbol have no singleton class */
  if (obj.tag == SP_TAG_NIL || obj.tag == SP_TAG_BOOL) return fx_class_of(obj);
  if (obj.tag != SP_TAG_OBJ || !obj.v.p) sp_raise_cls("TypeError", "can't define singleton");
  if (fx_str_interned(obj)) sp_raise_cls("TypeError", "can't define singleton");
  if (obj.cls_id == SP_BUILTIN_REGEX || sp_poly_frozen(obj)) fx_raise_frozen(obj);
  return fx_singleton_of(obj, 1);
}

/* The inclusion of m into the singleton class of obj; for nil, true and false
   a module in their builtin class reopens it. */
static void fx_extend_include(sp_RbVal obj, FxClass *m) {
  FxClass *t = fx_extend_target(obj);
  fx_mixes_compiled(t, m, fx_const_here(), FX_OVER_BEHIND);
  fx_include_module(t, m);
  if (obj.tag == SP_TAG_NIL || obj.tag == SP_TAG_BOOL) {
    fx_reopened_builtins++;
    fx_fast_dirty = 1;
  }
}

/* ---- Class#clone and Class#dup, and the same of a Module ---- */

/* Whether k is a module or a class that fx_class_copy can copy whole. A
   native class, a Struct or a Data of the kernel, a module with refinements
   and one that binds C functions are left out:
   they have state that a copy would lose. */
static int fx_class_copyable(const FxClass *k) {
  if (k->cls_id < FX_CLS_BASE || k->singleton || k->refined || k->nrefines) return 0;
  for (const FxClass *c = k; c && c != L.object && strcmp(c->name, "BasicObject"); c = c->super)
    if (c->ext_rec || c->native) return 0;
  /* (with a prepend into the singleton class CRuby's copy shares the source's methods there) */
  if (k->meta && (k->meta == k || k->meta->chain->origin != k->meta->chain)) return 0;
  /* (a method_added of Module itself is not run on the copy) */
  if ((k->methods.n || (!k->is_module && k->smethods.n)) && fx_find_hook(fx_class_box(k), "method_added") &&
      !fx_find_smethod(k, sp_sym_intern("method_added")))
    return 0;
  const FxClass *tables[2] = { k, k->meta };
  for (int t = 0; t < 2 && tables[t]; t++) {
    const FxMethodTable *mt[2] = { &tables[t]->methods, &tables[t]->smethods };
    for (int u = 0; u < 2; u++)
      for (int i = 0; i < mt[u]->n; i++) {
        FxMethodKind mk = mt[u]->items[i]->kind;
        if (mk == FX_M_FFI || mk == FX_M_ENTRY || mk == FX_M_EXTM) return 0;
      }
  }
  return 1;
}

/* The scopes n with the class from replaced by to. */
static const FxNest *fx_nest_moved(const FxNest *n, const FxClass *from, FxClass *to) {
  if (!n || !from) return n;
  return fx_nest(n->klass == from ? to : n->klass, fx_nest_moved(n->outer, from, to));
}

/* The methods of src, or with single those of its singleton class, defined
   in the copy. As CRuby does, only the scope of the class copied moves: an
   instance method looks up its constants and class variables in the copy,
   and a def self.name in the source. */
static void fx_copy_methods(FxClass *src, FxClass *dst, int single) {
  const FxMethodTable *from = single ? &src->smethods : &src->methods;
  FxClass *old = single ? src->meta : src;
  FxClass *now = !old ? NULL : single ? fx_meta_of(dst) : dst;
  for (int i = 0; i < from->n; i++) {
    FxMethod *m = fx_method_copy(from->items[i], from->items[i]->vis);
    if (!m->lexical) m->lexical = m->owner;
    if (old && m->lexical == old) m->lexical = now;
    m->nest = fx_nest_moved(m->nest, old, now);
    if (m->owner == src) m->owner = dst;
    else if (m->owner == src->meta) m->owner = fx_meta_of(dst);
    if (m->home == src) m->home = dst;
    fx_table_put(single ? &dst->smethods : &dst->methods, m);
  }
}

static void fx_copy_vars(FxConst **to, int *n, int *cap, const FxConst *from, int count) {
  if (!count) return;
  *to = malloc(sizeof **to * (size_t)count);
  memcpy(*to, from, sizeof **to * (size_t)count);
  *n = *cap = count;
}

/* The entries of the list of src, made again as that of dst: the same
   modules in the same places, before and after its methods. */
static void fx_copy_chain(const FxClass *src, FxClass *dst) {
  int n = 0;
  for (const FxEntry *x = src->chain; x; x = x->next) n++;
  /* (on the heap: the caller holds the lock of the ancestry) */
  const FxEntry **from = malloc(sizeof *from * (size_t)n);
  FxEntry **to = malloc(sizeof *to * (size_t)n);
  if (!from || !to) sp_oom_die();
  int i = 0;
  for (const FxEntry *x = src->chain; x; x = x->next, i++) {
    from[i] = x;
    to[i] = i ? fx_entry_new(x->mod == src ? dst : x->mod, dst) : dst->chain;
    to[i]->bare = x->bare;
    to[i]->is_origin = x->is_origin;
    if (i) to[i - 1]->next = to[i];
  }
  for (i = 0; i < n; i++) {
    for (int j = 0; j < n; j++)
      if (from[j] == from[i]->origin) to[i]->origin = to[j];
    /* (a module keeps the list of its entries, for a later include into it) */
    if (i && from[i]->mod != src) fx_entry_use(from[i]->mod, to[i]);
  }
  free(from);
  free(to);
}

/* The method_added of the copy dv for each method of t, as CRuby calls it. */
static void fx_copy_added(sp_RbVal dv, const FxMethodTable *t) {
  FxMethod *hook = fx_find_smethod(fx_class_value(dv), sp_sym_intern("method_added"));
  if (!hook || !t->n) return;
  SP_GC_ROOT_RBVAL(dv);
  /* (the names first: the hook can define a method) */
  sp_PolyArray *names = sp_PolyArray_new();
  SP_GC_ROOT(names);
  for (int i = 0; i < t->n; i++) sp_PolyArray_push(names, sp_box_sym(t->items[i]->name));
  for (sp_int i = 0; i < names->len; i++) {
    sp_RbVal arg = names->data[i];
    fx_invoke(hook, dv, 1, &arg);
  }
}

/* Copy instance variables from src to dst (both class or module values). */
static void fx_copy_class_ivars(sp_RbVal src, sp_RbVal dst) {
  sp_RbVal from = fx_ivar_holder(src);
  SP_GC_ROOT_RBVAL(from);
  if (fx_is_fx_object(from) && ((FxObject *)from.v.p)->iv) {
    sp_RbVal to = fx_ivar_holder(dst);
    SP_GC_ROOT_RBVAL(to);
    sp_PolyArray *iv = sp_PolyArray_dup(((FxObject *)from.v.p)->iv);
    sp_gc_wb(to.v.p);
    ((FxObject *)to.v.p)->iv = iv;
    ((FxObject *)to.v.p)->iv_order = NULL;   /* (a hook can have written an ivar) */
    if (((FxObject *)from.v.p)->iv_order) {
      sp_IntArray *ord = sp_IntArray_dup(((FxObject *)from.v.p)->iv_order);
      sp_gc_wb(to.v.p);
      ((FxObject *)to.v.p)->iv_order = ord;
    }
  }
}

/* For a copied class's singleton methods, CRuby calls method_added on the new
   singleton class before it is marked singleton, with lookup walking the
   copied class's singleton chain. */
static void fx_copy_added_meta(FxClass *d) {
  if (d->is_module || !d->smethods.n) return;
  FxMethod *hook = fx_find_smethod(d, sp_sym_intern("method_added"));
  if (!hook) return;
  FxClass *dm = fx_meta_of(d);
  sp_RbVal dmv = fx_class_box(dm);
  SP_GC_ROOT_RBVAL(dmv);
  sp_PolyArray *names = sp_PolyArray_new();
  SP_GC_ROOT(names);
  for (int i = 0; i < d->smethods.n; i++) sp_PolyArray_push(names, sp_box_sym(d->smethods.items[i]->name));
  FxClass *prev_meta = dm->meta;
  int prev_singleton = dm->singleton;
  dm->meta = dm;
  dm->singleton = 0;
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    for (sp_int i = 0; i < names->len; i++) {
      sp_RbVal arg = names->data[i];
      fx_invoke(hook, dmv, 1, &arg);
    }
    sp_exc_top--;
    dm->meta = prev_meta;
    dm->singleton = prev_singleton;
  } else {
    FX_TRY_LANDED(depth);
    dm->meta = prev_meta;
    dm->singleton = prev_singleton;
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    fx_reraise(fx_caught());
  }
}

/* The path of a pending autoload is freed with its entry, so that of the copy
   is its own. A copy made while the file runs shares its loading state until
   the file ends (fx_loading_end). */
static void fx_copy_autoloads(FxClass *d) {
  for (int i = 0; i < d->nconsts; i++) {
    if (!d->consts[i].autoload) continue;
    d->consts[i].autoload = strdup(d->consts[i].autoload);
    if (d->consts[i].loading) d->consts[i].loading->copied = 1;
  }
}

/* r.clone or r.dup of the class or module k: an anonymous one with the
   superclass of k, and copies of its methods, constants, class variables,
   class level ivars and ancestry, its singleton class included. Then the
   initialize_copy of the program, and for a clone the frozen flag. */
static sp_RbVal fx_class_copy(sp_RbVal r, FxClass *k, int clone, sp_RbVal fz, sp_RbVal kw) {
  SP_GC_ROOT_RBVAL(r);
  SP_GC_ROOT_RBVAL(fz);
  SP_GC_ROOT_RBVAL(kw);
  FxClass *d = fx_class_anon(k->is_module, k->super, k->lexical);
  d->copying = 1;
  if (k->mod_class) fx_module_instance(d, k->mod_class);
  sp_RbVal dv = fx_class_box(d);
  SP_GC_ROOT_RBVAL(dv);
  if (k->record) {
    d->record = k->record;
    d->keyword_init = k->keyword_init;
    d->nmembers = k->nmembers;
    if (k->nmembers) {
      d->members = malloc(sizeof *d->members * (size_t)k->nmembers);
      memcpy(d->members, k->members, sizeof *d->members * (size_t)k->nmembers);
    }
  }
  fx_ancestry_room();
  FX_ANCESTRY_LOCK();
  fx_copy_chain(k, d);
  FX_ANCESTRY_UNLOCK();
  fx_copy_methods(k, d, 0);
  fx_copy_methods(k, d, 1);
  fx_copy_vars(&d->consts, &d->nconsts, &d->consts_cap, k->consts, k->nconsts);
  fx_copy_autoloads(d);
  fx_copy_vars(&d->cvars, &d->ncvars, &d->cvars_cap, k->cvars, k->ncvars);
  if (k->meta) {
    FxClass *dm = fx_meta_of(d);
    fx_ancestry_room();
    FX_ANCESTRY_LOCK();
    fx_copy_chain(k->meta, dm);
    FX_ANCESTRY_UNLOCK();
    fx_copy_vars(&dm->consts, &dm->nconsts, &dm->consts_cap, k->meta->consts, k->meta->nconsts);
    fx_copy_autoloads(dm);
    fx_copy_class_ivars(fx_class_box(k->meta), fx_class_box(dm));
  }
  fx_methods_gen++;
  fx_fast_dirty = 1;
  /* (CRuby copies the singleton class before the ivars, and the methods after them) */
  fx_copy_added_meta(d);
  fx_copy_class_ivars(r, dv);
  fx_copy_added(dv, &d->methods);
  d->copying = 0;
  const char *hook = clone ? "initialize_clone" : "initialize_dup";
  if (fx_find_hook(dv, hook)) {
    sp_RbVal av[2] = { r, kw };
    if (fz.tag != SP_TAG_NIL) L.kwhash = kw.v.p;
    fx_send(dv, hook, fz.tag != SP_TAG_NIL ? 2 : 1, av);
  } else if (fx_find_hook(dv, "initialize_copy")) {
    fx_send(dv, "initialize_copy", 1, &r);
  }
  if (clone) d->frozen = fz.tag == SP_TAG_NIL ? k->frozen : fz.v.b;
  return dv;
}

/* The singleton class of src copied onto dst, as clone does: the methods
   (each a copy owned by the new singleton class) and the modules the
   singleton class includes, with no link to the singleton class of src. */
static void fx_singleton_copy(sp_RbVal src, sp_RbVal dst) {
  FxClass *sg = fx_singleton_of(src, 0);
  if (!sg) return;
  SP_GC_ROOT_RBVAL(src);
  SP_GC_ROOT_RBVAL(dst);
  FxClass *dg = fx_singleton_of(dst, 1);
  fx_copy_vars(&dg->consts, &dg->nconsts, &dg->consts_cap, sg->consts, sg->nconsts);
  fx_copy_autoloads(dg);
  /* the modules before the singleton class in its ancestry (prepended) and after it (included), in order */
  int n = 0, cap = 8, at = -1;
  FxClass **mods = malloc(sizeof *mods * (size_t)cap);
  for (const FxEntry *e = fx_anc_first(sg); e; e = fx_anc_next(e)) {
    if (e->mod != sg && !e->mod->is_module) break;
    if (n == cap) mods = realloc(mods, sizeof *mods * (size_t)(cap *= 2));
    if (e->mod == sg) at = n;
    mods[n++] = e->mod;
  }
  if (at == 0 && sg->super && sg->super->singleton && !sg->super->attached) {
    /* the clone of a clone with no prepends of its own: the source's singleton class stands in for itself, whose own methods and extends are
       copied over its superclass, the source singleton class the first clone was made from */
    fx_class_set_super(dg, sg->super);
    for (int i = n - 1; i > at; i--)
      if (!fx_class_inherits(sg->super, mods[i])) fx_include_module(dg, mods[i]);
    fx_copy_methods(sg, dg, 0);
    fx_methods_gen++;
  } else if (at > 0) {
    /* CRuby's layout when the source singleton class has prepended modules: the clone's singleton class is empty
       and its superclass is the live source singleton class, so a method the source defines later is found, and
       the ancestors read [clone's, prepends, source's, extends, ...] */
    fx_class_set_super(dg, sg);
    fx_methods_gen++;
  } else {
    /* otherwise an independent copy: the included modules (an include adds right after the class, so the last of
       them goes first) and the methods, each a copy owned by the new class */
    for (int i = n - 1; i > at; i--) fx_include_module(dg, mods[i]);
    fx_copy_methods(sg, dg, 0);
  }
  free(mods);
  /* the ivars of the singleton class, a holder of their own */
  sp_RbVal sgv = fx_class_box(sg), dgv = fx_class_box(dg);
  SP_GC_ROOT_RBVAL(sgv);
  SP_GC_ROOT_RBVAL(dgv);
  sp_RbVal names = fx_send(sgv, "instance_variables", 0, NULL);
  SP_GC_ROOT_RBVAL(names);
  if (sp_poly_is_array_kind(names.cls_id)) {
    sp_PolyArray *na = sp_poly_to_poly_array(names);
    for (sp_int i = 0; i < na->len; i++) {
      sp_RbVal kv[2] = { na->data[i], sp_box_nil() };
      kv[1] = fx_send(sgv, "instance_variable_get", 1, kv);
      fx_send(dgv, "instance_variable_set", 2, kv);
    }
  }
  fx_methods_gen++;
}

/* obj.extend(m): the extend_object of the module, as the program defines
   it (a super reaches the builtin one), else the inclusion into the
   singleton class of obj. */
static void fx_extend_object(sp_RbVal obj, sp_RbVal modv) {
  SP_GC_ROOT_RBVAL(obj);
  SP_GC_ROOT_RBVAL(modv);
  FxClass *m = fx_class_value(modv);
  FxMethod *feat = fx_find_smethod(m, sp_sym_intern("extend_object"));
  if (feat) fx_invoke(feat, modv, 1, &obj);
  else fx_extend_include(obj, m);
}

/* The methods of a heap value about its singleton class: singleton_class,
   singleton_methods, define_singleton_method and extend. Answers 1 and
   sets *out when it handles the call. */
static int fx_singleton_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                               sp_RbVal *out) {
  if (name[0] != 's' && name[0] != 'd' && name[0] != 'e') return 0;
  if (argc == 0 && !blk && !strcmp(name, "singleton_class")) {
    if (r.tag == SP_TAG_CLASS && fx_class_value(r)) { *out = fx_class_box(fx_meta_of(fx_class_value(r))); return 1; }
    /* nil, true and false have their class for one; an Integer and a Symbol have none */
    if (r.tag == SP_TAG_NIL || r.tag == SP_TAG_BOOL) { *out = fx_class_box(fx_class_of(r)); return 1; }
    if (r.tag != SP_TAG_OBJ || !r.v.p) sp_raise_cls("TypeError", "can't define singleton");
    *out = fx_class_box(fx_singleton_of(r, 1));
    return 1;
  }
  /* extend(M, ...): M among the ancestors of the singleton class, as an
     include there, and the hook extended(obj) of M */
  if (!strcmp(name, "extend")) {
    if (argc == 0) fx_arity_error(0, 1, 0, 1);
    SP_GC_ROOT_RBVAL(r);
    for (int i = 0; i < argc; i++) {
      FxClass *m = fx_class_value(argv[i]);
      if (!m || !m->is_module)
        sp_raise_cls("TypeError", fx_not_module_msg(argv[i], m));
    }
    for (int i = argc - 1; i >= 0; i--) {
      FxClass *m = fx_class_value(argv[i]);
      fx_extend_object(r, argv[i]);
      FxMethod *hook = fx_module_hook(m, "extended");
      if (hook) fx_invoke(hook, argv[i], 1, &r);
    }
    *out = r;
    return 1;
  }
  if (!strcmp(name, "singleton_methods")) {
    /* (BasicObject.new and an instance of a class under it lack the method) */
    if (r.tag == SP_TAG_OBJ && r.v.p && !fx_is_a(r, L.object)) return 0;
    /* (a definition of the program takes its own arguments) */
    if (argc > 1 && !fx_find_hook(r, "singleton_methods")) fx_arity_error(argc, 0, 1, 0);
  }
  if (r.tag != SP_TAG_OBJ || !r.v.p) return 0;
  if (argc <= 1 && !blk && !strcmp(name, "singleton_methods")) {
    fx_ostruct_list_gap(r);
    int all = argc == 0 || sp_poly_truthy(argv[0]);
    const FxClass *k = fx_singleton_of(r, 0);
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    /* main has a to_s and an inspect of its own */
    for (int j = 0; j < 2 && fx_is_fx_object(r) && r.v.p == L.main.v.p; j++) {
      sp_sym own_s = sp_sym_intern(j ? "to_s" : "inspect");
      const FxMethod *def = k ? fx_table_get(&k->methods, own_s) : NULL;
      if (!def || (def->vis == FX_VIS_PUBLIC && def->kind != FX_M_UNDEF)) fx_names_push(a, own_s);
    }
    /* the methods of the singleton class, then those of the modules that
       the object extends: the entries of the singleton class. Without
       all, the entry with the methods of the singleton class alone, which
       is after the modules that the class prepends. */
    /* The entry of the singleton class itself comes first: a method of a
       module that the class prepends does not hide its methods. */
    const FxEntry *own = k ? k->chain->origin : NULL;
    if (own && !own->bare) fx_class_names(a, own->mod, 1 << FX_VIS_PUBLIC | 1 << FX_VIS_PROTECTED);
    for (const FxEntry *e = k && all ? k->chain : NULL; e; e = e->next)
      if (!e->bare && e != own) fx_class_names(a, e->mod, 1 << FX_VIS_PUBLIC | 1 << FX_VIS_PROTECTED);
    /* a clone of an object with prepends has the source singleton class as
       its superclass (fx_singleton_copy): its entries are listed too */
    for (const FxClass *c = k && all ? k->super : NULL; c && c->singleton && !c->attached; c = c->super)
      for (const FxEntry *e = c->chain; e; e = e->next)
        if (!e->bare) fx_class_names(a, e->mod, 1 << FX_VIS_PUBLIC | 1 << FX_VIS_PROTECTED);
    *out = fx_names_done(a);
    return 1;
  }
  if (!strcmp(name, "define_singleton_method") && (argc == 1 || argc == 2)) {
    SP_GC_ROOT_RBVAL(r);
    if ((argc == 2 || blk) && fx_singleton_frozen(r)) fx_raise_frozen(r);
    *out = fx_define_proc_method(fx_singleton_of(r, 1), 0, FX_VIS_PUBLIC, argc, argv, blk);
    return 1;
  }
  return 0;
}

/* The builtin classes whose singleton methods (try_convert, sqrt, exist?) answer the same for a subclass */
static int fx_inherit_singleton_ok(const char *cls) {
  static const char *const ok[] = { "Array", "Hash", "IO", "File", "Dir", "Integer", "Random", "Regexp", "Fiber", "Thread", NULL };
  for (int i = 0; ok[i]; i++)
    if (!strcmp(cls, ok[i])) return 1;
  return 0;
}

/* The public copy that module_function makes of m: a method of the singleton class of k, wherever m comes from. */
static FxMethod *fx_module_copy(FxClass *k, const FxMethod *m) {
  FxMethod *c = fx_method_copy(m, FX_VIS_PUBLIC);
  if (!c->lexical) c->lexical = m->owner;
  c->owner = k;
  c->home = NULL;
  return c;
}

/* Whether the call changes the class or module that it is made on, which a frozen one refuses. */
static int fx_class_changes(const char *name, int argc) {
  static const char *const names[] = { "define_method", "attr", "attr_reader", "attr_writer", "attr_accessor", "alias_method",
    "undef_method", "remove_method", "private", "public", "protected", "module_function", "private_class_method",
    "public_class_method", "remove_const", "const_set", "class_variable_set", "remove_class_variable", "autoload", NULL };
  for (int i = 0; argc && names[i]; i++)
    if (!strcmp(name, names[i])) return 1;
  return 0;
}

static int fx_class_core(FxFrame *f, sp_RbVal r, const char *name, int argc, sp_RbVal *argv,
                           const FxBlock *blk, sp_RbVal *out) {
  FxClass *k = fx_class_value(r);
  if (!k) return 0;
  if (SP_UNLIKELY(k->frozen) && fx_class_changes(name, argc) && (k->is_module || strcmp(name, "module_function"))) {
    if (!strstr(name, "_class_method")) fx_raise_frozen(r);
    sp_exc_stage_recv(fx_class_box(fx_meta_of(k)));
    sp_raise_cls("FrozenError", sp_sprintf("can't modify frozen Class: #<Class:%s>", k->name));
  }
  if (argc && (!strcmp(name, "name") || (!k->is_module &&
      (!strcmp(name, "superclass") || !strcmp(name, "subclasses") || !strcmp(name, "allocate")))))
    fx_arity_error(argc, 0, 0, 0);
  if (argc == 0 && !blk && !strcmp(name, "singleton_class")) { *out = fx_class_box(fx_meta_of(k)); return 1; }
  if (argc == 0 && !strcmp(name, "singleton_class?")) { *out = sp_box_bool(k->singleton); return 1; }
  if (!k->is_module && !strcmp(name, "attached_object")) {
    if (argc != 0) fx_arity_error(argc, 0, 0, 0);
    if (!k->singleton) sp_raise_cls("TypeError", sp_sprintf("'%s' is not a singleton class", k->name));
    if (k->attached) { *out = fx_class_box(k->attached); return 1; }
    if (fx_singletons)
      for (sp_int i = 0; i + 1 < fx_singletons->len; i += 2)
        if (fx_class_value(fx_singletons->data[i + 1]) == k) {
          *out = fx_singletons->data[i];
          return 1;
        }
    sp_raise_cls("TypeError", sp_sprintf("'%s' is not a singleton class", k->name));
  }
  /* the singleton class of a class (fx_meta_of) answers for itself by
     name, and lists the smethods of its class; any other call through it
     is a singleton definition in that class */
  int meta = k->attached != NULL, meta_include = 0;
  /* the constants are the receiver's own: a singleton class has a table
     of constants of its own, as in CRuby (kc), and the rest of a call
     through it goes to its class (k) */
  FxClass *kc = k;
  if (meta) {
    if (!strcmp(name, "new") || !strcmp(name, "allocate")) sp_raise_cls("TypeError", "can't create instance of singleton class");
    if (argc == 0 && (!strcmp(name, "name") || !strcmp(name, "to_s") || !strcmp(name, "inspect"))) {
      *out = name[0] == 'n' ? sp_box_nil() : sp_box_str_new(sp_str_dup(k->name));
      return 1;
    }
    if (argc == 0 && !strcmp(name, "superclass")) { *out = k->super ? fx_class_box(k->super) : sp_box_nil(); return 1; }
    int mask = fx_vis_mask(name);
    if (mask && name[strlen(name) - 1] == 's' && argc <= 1) {
      sp_PolyArray *a = sp_PolyArray_new();
      SP_GC_ROOT(a);
      /* with false, the methods of the singleton class alone; else those
         of the singleton classes of the superclasses too, then those of
         Class or Module and their ancestors */
      int all = argc == 0 || sp_poly_truthy(argv[0]);
      for (const FxEntry *e = all ? k->chain : k->chain->origin; e; e = all ? fx_entry_up(e) : NULL) {
        if (!e->bare) fx_entry_names(a, e, mask);
      }
      *out = fx_names_done(a);
      return 1;
    }
    /* the entries of the singleton class, then those of Class or Module */
    if (argc == 0 && (!strcmp(name, "ancestors") || !strcmp(name, "included_modules"))) {
      sp_PolyArray *a = sp_PolyArray_new();
      SP_GC_ROOT(a);
      for (const FxEntry *e = fx_anc_first(k); e; e = fx_anc_next(e))
        if (name[0] == 'a' || (e->mod->is_module && e->mod != k)) sp_PolyArray_push(a, fx_class_box(e->mod));
      *out = sp_box_poly_array(a);
      return 1;
    }
    if (mask && name[strlen(name) - 1] == '?' && (argc == 1 || argc == 2)) {
      const char *mn = fx_name_arg(argv[0]);
      const sp_sym ms = sp_sym_intern(mn);
      const int inherit = argc == 1 || sp_poly_truthy(argv[1]);
      FxMethod *m = inherit ? fx_find_smethod(k->attached, ms) : fx_table_get(&k->attached->smethods, ms);
      if (m && m->kind == FX_M_UNDEF) m = NULL;
      int vis = m ? (int)m->vis : fx_record_smethod_defined(k->attached, ms, inherit) ? FX_VIS_PUBLIC : -1;
      /* past the singleton classes, the methods of Module or Class: of the program, then the builtin ones */
      const int up = inherit && vis < 0 && !fx_undef_in(k->attached, ms, 1);
      const FxClass *of = fx_builtin(k->attached->is_module ? "Module" : "Class");
      if (up) {
        m = fx_find_method(of, ms);
        if (m) vis = (int)m->vis;
      }
      if (vis < 0 && (up || (!inherit && k->attached->cls_id < FX_CLS_BASE && !fx_table_get(&k->attached->smethods, ms))) &&
          !(up && fx_undef_in(of, ms, 0))) {
        /* (a builtin class has its own first, Kernel.puts and File.open, and Integer has no new) */
        const FxClass *own = k->attached;
        if (inherit) while (own && own->cls_id >= FX_CLS_BASE) own = own->super;
        const int own_sing = own && own->cls_id < FX_CLS_BASE &&
                             (inherit ? fx_row_own_singleton(own->name, mn) : fx_row_direct_singleton(own->name, mn));
        const int function = fx_kernel_private(mn);
        const int hook = !strncmp(mn, "initialize", 10) || !strcmp(mn, "respond_to_missing?") || !strcmp(mn, "pp") ||
                         !strcmp(mn, "gem");
        if (own_sing || (function && own && !strcmp(own->name, "Kernel") && !hook) ||
            (up && fx_rs_instance(of->name, mn)))
          vis = (!strcmp(mn, "new") && !fx_rs_responds(fx_class_box(k->attached), mn)) ||
                        (!strcmp(mn, "allocate") && !strcmp(k->attached->name, "Module"))
                    ? -1 : FX_VIS_PUBLIC;
        else if (up && (function || fx_module_private(fx_class_box(k->attached), mn)))
          vis = FX_VIS_PRIVATE;
      }
      *out = sp_box_bool(vis >= 0 && ((mask >> vis) & 1));
      return 1;
    }
    if (argc == 1 && (!strcmp(name, "==") || !strcmp(name, "equal?") || !strcmp(name, "eql?"))) {
      *out = sp_box_bool(fx_class_value(argv[0]) == k);
      return 1;
    }
    if (!strcmp(name, "include")) name = "extend", meta_include = 1;
    /* include? and the order of two classes read the entries of the
       singleton class itself */
    if (strcmp(name, "include?") && strcmp(name, "<") && strcmp(name, "<=") && strcmp(name, ">") &&
        strcmp(name, ">=") && strcmp(name, "<=>"))
      k = k->attached;
  }
  /* start and fork of a subclass of Thread: an instance whose initialize does not run */
  if (!meta && !k->is_module && !k->singleton && k->cls_id >= FX_CLS_BASE && (!strcmp(name, "start") || !strcmp(name, "fork")) &&
      fx_queue_kind(k) == 9) {
    sp_RbVal obj = fx_new_object(k);
    SP_GC_ROOT_RBVAL(obj);
    fx_queue_init(obj, argc, argv, blk);
    *out = obj;
    return 1;
  }
  /* a builtin singleton method that a subclass of a builtin class inherits (A.try_convert for class A < Array,
     B.exist? for class B < File): the builtin class answers the call when its handler takes it, and a call it
     does not take goes on with the subclass. Only the classes whose results do not depend on the receiver. */
  if (!meta && k->cls_id >= FX_CLS_BASE && strcmp(name, "new") && strcmp(name, "allocate") && strcmp(name, "[]")) {
    const FxClass *b = k;
    while (b && b->cls_id >= FX_CLS_BASE) b = b->super;
    /* (the Enumerator of a blockless foreach of File, IO or Dir names the receiver) */
    if (b && !blk && ((!strcmp(name, "foreach") && (!strcmp(b->name, "File") || !strcmp(b->name, "IO") || !strcmp(b->name, "Dir"))) ||
                      (!strcmp(name, "each_child") && !strcmp(b->name, "Dir")))) b = NULL;
    const char *so = b ? fx_rs_sing_owner_name(b->name, name) : NULL;
    if (so && fx_inherit_singleton_ok(so)) {
      sp_RbVal bc = fx_class_box(fx_builtin(so));
      if (fx_class_core(f, bc, name, argc, argv, blk, out) || fx_builtin_call(bc, name, argc, argv, blk, out)) return 1;
    }
  }
  /* Class.new, Module.new, Struct.new, Data.define and a record class */
  if (fx_struct_class(f, k, name, argc, argv, blk, out)) return 1;
  /* Module#refine with its block */
  if (fx_refine(f, k, name, argc, argv, blk, out)) return 1;
  /* Signal.trap(sig) { } and Kernel.trap(sig) { } */
  if (blk && k->cls_id < 0 && k->is_module && (!strcmp(k->name, "Signal") || !strcmp(k->name, "Kernel")) &&
      !strcmp(name, "trap")) {
    *out = fx_trap(argc, argv, blk);
    return 1;
  }
  /* The module functions of Kernel that take the block of the call, on
     Kernel as the receiver: Kernel.proc { }, Kernel.lambda { },
     Kernel.loop { }, Kernel.catch { }, Kernel.at_exit { } and
     Kernel.open { }. None of them reads the frame of the call. Kernel.proc and Kernel.lambda with
     no block go there too, for their ArgumentError. */
  if (k->cls_id < 0 && k->is_module && !strcmp(k->name, "Kernel") &&
      (!strcmp(name, "proc") || !strcmp(name, "lambda") ||
       (blk && (!strcmp(name, "loop") || !strcmp(name, "catch") || !strcmp(name, "at_exit") || !strcmp(name, "open")))) &&
      fx_kernel_block(f, name, argc, argv, blk, out))
    return 1;
  if (!blk && !argc && k->cls_id < 0 && k->is_module && !strcmp(k->name, "Kernel") && !strcmp(name, "loop")) {
    *out = fx_loop_enum(fx_class_box(k));
    return 1;
  }
  /* ffi_func and its kin in a module body */
  if (!blk && fx_ffi_class(k, name, argc, argv, out)) return 1;
  /* Process.fork { } */
  if (blk && argc == 0 && k->cls_id < 0 && k->is_module && !strcmp(k->name, "Process") && !strcmp(name, "fork")) {
    *out = fx_fork(blk);
    return 1;
  }
  /* the module functions of Process and GC */
  if (!blk && fx_process_class(k, name, argc, argv, out)) return 1;
  /* the class methods of File on paths */
  if (fx_file_class(k, name, argc, argv, blk, out)) return 1;
  /* TCPServer.new and the other socket constructors */
  if (fx_sock_class(k, name, argc, argv, blk, out)) return 1;
  /* Time.now, Time.at, Time.new and the civil forms */
  if (!blk && fx_time_class(k, name, argc, argv, out)) return 1;
  /* Random.new, Random.rand, Random.srand, ... */
  if (!blk && fx_random_class(k, name, argc, argv, out)) return 1;
  if (!blk && fx_ostruct_class(k, name, argc, argv, out)) return 1;
  /* Complex.rect and Complex.polar */
  if (!blk && fx_complex_class(k, name, argc, argv, out)) return 1;
  /* Encoding.find, Encoding.list, ... */
  if (!blk && fx_encoding_class(k, name, argc, argv, out)) return 1;
  if (fx_location_class(k, name, out)) return 1;
  /* Integer.sqrt */
  if (!blk && fx_integer_class(k, name, argc, argv, out)) return 1;
  if (!blk && fx_symbol_class(k, name, argc, out)) return 1;
  /* Range.new, which takes no notice of a block, as CRuby's does */
  if (fx_range_class(k, name, argc, argv, out)) return 1;
  /* Kernel.send(:require, path) and its kin: the loaders need no call node */
  const int kernel = k->cls_id < 0 && !strcmp(k->name, "Kernel") && (!blk || fx_kernel_drops_block(name));
  if (kernel && (!strcmp(name, "require") || !strcmp(name, "load")) &&
      fx_load_call(NULL, r, 1, name, argc, argv, out))
    return 1;
  /* Kernel.format, Kernel.puts, ...: a module function of Kernel */
  if (kernel && fx_kernel(name, argc, argv, out)) return 1;
  if (!blk && k->cls_id < 0 && !strcmp(name, "[]") && !strcmp(k->name, "Array")) {
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
    *out = sp_box_poly_array(a);
    return 1;
  }
  /* X[a, b] of a subclass X of Array: an instance of the elements; of a
     subclass of Hash, an instance of the entries of Hash[a, b] */
  if (!strcmp(name, "[]") && !k->is_module && (fx_is_array_class(k) || fx_is_hash_class(k))) {
    sp_RbVal obj = fx_bsub_new(k);
    SP_GC_ROOT_RBVAL(obj);
    if (fx_is_array_class(k)) {
      for (int i = 0; i < argc; i++) sp_PolyArray_push(&((FxArraySub *)obj.v.p)->a, argv[i]);
    } else {
      sp_RbVal plain = fx_send(fx_class_box(fx_builtin("Hash")), "[]", argc, argv);
      SP_GC_ROOT_RBVAL(plain);
      fx_hashsub_fill(obj, plain);
    }
    *out = obj;
    return 1;
  }
  /* exception(...) of an exception class is new(...) without the new of the program */
  if (!strcmp(name, "exception") && !k->is_module && !k->singleton && !meta && fx_is_exc_class(k)) {
    *out = fx_exc_new(k, argc, argv, blk);
    return 1;
  }
  if (!strcmp(name, "new") || !strcmp(name, "allocate")) {
    if (k->is_module) return 0;
    if (k->singleton || meta) sp_raise_cls("TypeError", "can't create instance of singleton class");
    /* an exception is a runtime sp_Exception, for a builtin class too */
    if (name[0] == 'n' && fx_is_exc_class(k)) {
      *out = fx_exc_new(k, argc, argv, blk);
      return 1;
    }
    /* allocate of an exception class: the exception with no initialize,
       whose message is the name of its class */
    if (name[0] == 'a' && argc == 0 && fx_is_exc_class(k)) {
      sp_RbVal v = fx_exc_box(sp_exc_new(k->name, NULL));
      sp_Exception *e = (sp_Exception *)v.v.p;
      e->has_recv = 0;
      e->has_key = 0;
      *out = v;
      return 1;
    }
    /* a builtin class other than Object and BasicObject makes its own
       instances */
    if (k->cls_id < 0 && k != L.object && strcmp(k->name, "BasicObject")) return 0;
    /* a class of the kernel with a row of `new` in the table of
       --ext-class answered before (a singleton method of the class). A
       class with no row (an initialize with a keyword parameter), and
       allocate, have no constructor that the walker can call */
    if (fx_kernel_cls(k->cls_id))
      sp_raise_cls("NotImplementedError",
                   sp_sprintf("the interpreter does not have %s.%s of the native class", k->name, name));
    /* a native class of a package and its subclasses: allocate uses the
       native constructor with defaults so a Ruby initialize can run on it */
    if (name[0] == 'a' && k->native) {
      if (!k->native_sub) fx_gap(sp_sprintf("allocate of the native class %s", k->name));
      if (argc != 0) fx_arity_error(argc, 0, 0, 0);
      *out = fx_native_allocate(k);
      return 1;
    }
    /* an instance of a subclass of Module is a real FxClass module whose
       mod_class points to k, so include/prepend/define_method/super all work */
    if (fx_is_module_subclass(k)) {
      if (name[0] == 'a') return 0;
      FxClass *c = fx_class_anon(1, NULL, f ? f->cref : L.object);
      fx_module_instance(c, k);
      sp_RbVal cv = fx_class_box(c);
      SP_GC_ROOT_RBVAL(cv);
      FxMethod *init = fx_find_method(k, sp_sym_intern("initialize"));
      if (init) fx_invoke_b(init, cv, argc, argv, blk);
      else if (argc > 0)
        sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0)", argc));
      else if (blk) fx_yield_under(blk, cv, c, 1, &cv);
      *out = cv;
      return 1;
    }
    /* an instance of a subclass of Array, Hash or String is its Array,
       Hash or String */
    if (fx_is_bsub_class(k)) {
      sp_RbVal obj = fx_bsub_new(k);
      SP_GC_ROOT_RBVAL(obj);
      if (name[0] == 'n') {
        FxMethod *init = fx_find_method(k, sp_sym_intern("initialize"));
        if (init) fx_invoke_b(init, obj, argc, argv, blk);
        else if (fx_is_array_class(k)) fx_arysub_init(obj, argc, argv, blk);
        else if (fx_is_hash_class(k)) fx_hashsub_init(obj, argc, argv, blk);
        else if (fx_is_string_class(k)) fx_strsub_init(obj, argc, argv, blk);
        else fx_timesub_init(obj, argc, argv, blk);
      }
      *out = obj;
      return 1;
    }
    /* an instance of a subclass of Exception, Struct ... needs the
       builtin part, which a FxObject does not have */
    /* Enumerator::Lazy and Enumerator::Chain of lib/fluxpinel and their
       subclasses write every method they answer in Ruby, and need no
       builtin part */
    int lazy = 0;
    for (const FxClass *s = k; s && !lazy; s = s->super) lazy = !strcmp(s->name, "Enumerator::Lazy") || !strcmp(s->name, "Enumerator::Chain");
    /* a subclass of Thread::Queue or Fiber holds one of the runtime (fiber.c) */
    int qsub = fx_queue_kind(k) != 1;
    if (name[0] == 'a' && fx_queue_kind(k) == 9) sp_raise_cls("TypeError", sp_sprintf("allocator undefined for %s", k->name));
    lazy |= qsub;
    /* Numeric keeps no state in its instance: an object of the program
       stands for an instance of its subclass */
    for (const FxClass *s = k->super; s && !lazy; s = s->super)
      if (s->cls_id < 0 && s != L.object && strcmp(s->name, "BasicObject") && strcmp(s->name, "Numeric"))
        fx_gap(sp_sprintf("instance of a subclass of %s", s->name));
    sp_RbVal obj = fx_new_object(k);
    SP_GC_ROOT_RBVAL(obj);
    if (fx_is_set_class(k)) fx_set_init(obj, 0);
    if (name[0] == 'n') {
      FxMethod *init = fx_find_method(k, sp_sym_intern("initialize"));
      if (init) {
        fx_invoke_b(init, obj, argc, argv, blk);
        if (L.ctl == FX_CTL_NONE && fx_queue_kind(k) == 9) fx_queue_inner(obj);   /* raises when no super ran */
      }
      else if (qsub) fx_queue_init(obj, argc, argv, blk);
      else if (argc > 0)
        sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0)", argc));
    }
    *out = obj;
    return 1;
  }
  if (argc == 0 && (!strcmp(name, "name") || !strcmp(name, "to_s") || !strcmp(name, "inspect"))) {
    *out = sp_box_str_new(sp_str_dup(k->name));
    /* Module#name answers a frozen String; to_s and inspect do not */
    if (name[0] == 'n') *out = fx_send(*out, "freeze", 0, NULL);
    return 1;
  }
  if (!k->is_module && !strcmp(name, "superclass")) {
    /* the singleton class of a clone is linked to the source's, which CRuby does not answer as the superclass */
    FxClass *sc = k->super;
    if (k->singleton && !k->attached)
      while (sc && sc->singleton && !sc->attached) sc = sc->super;
    *out = sc ? fx_class_box(sc) : sp_box_nil();
    return 1;
  }
  /* subclasses: the classes of the program whose superclass is kc, the
     latest first, as CRuby lists them. Singleton classes have no
     subclasses (CRuby excludes singleton classes from Class#subclasses),
     and a module's singleton class is a Class, not a Module. */
  if (argc == 0 && !strcmp(name, "subclasses") && !kc->is_module) {
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    if (!kc->singleton) {
      for (int i = L.nclasses - 1; i >= 0; i--) {
        const FxClass *c = L.classes[i];
        if (c->super == kc && !c->is_module && !c->singleton && !fx_class_unfinished(c))
          sp_PolyArray_push(a, fx_class_box((FxClass *)c));
      }
    }
    *out = sp_box_poly_array(a);
    return 1;
  }
  if (argc == 1 && !strcmp(name, "const_missing")) {
    const sp_sym s = sp_sym_intern(fx_name_arg(argv[0]));
    FxFrameStack *fs = fx_fs();
    const FxClass *ref = fs->const_private_ref;
    fs->const_private_ref = NULL;
    if (ref == k) fx_const_check_private(k, s);
    fx_const_missing(k, s);
  }
  if (argc == 0 && (!strcmp(name, "ancestors") || !strcmp(name, "included_modules"))) {
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    for (const FxEntry *e = fx_anc_first(k); e; e = fx_anc_next(e))
      if (name[0] == 'a' || (e->mod->is_module && e->mod != k)) sp_PolyArray_push(a, fx_class_box(e->mod));
    *out = sp_box_poly_array(a);
    return 1;
  }
  /* include?(mod): a module among the ancestors other than k itself */
  if (argc == 1 && !strcmp(name, "include?")) {
    FxClass *m = fx_class_value(argv[0]);
    if (!m || !m->is_module)
      sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Module)",
                                           m ? "Class" : sp_poly_class_name(argv[0])));
    *out = sp_box_bool(m != k && fx_class_inherits(k, m));
    return 1;
  }
  if (!strcmp(name, "attr_accessor") || !strcmp(name, "attr_reader") || !strcmp(name, "attr_writer") ||
      !strcmp(name, "attr")) {
    int reader = name[5] != 'w', writer = name[5] != 'r' && name[4] != 0;
    /* attr(name, true) is a reader and a writer; attr(*names) readers */
    if (name[4] == 0 && argc == 2 && argv[1].tag == SP_TAG_BOOL) {
      writer = argv[1].v.b;
      argc = 1;
    }
    *out = fx_attr(k, reader, writer, meta || (f && f->singleton_defs == 1), fx_scope_vis(f), argc, argv);
    return 1;
  }
  if (!strcmp(name, "alias_method") && argc == 2) {
    sp_sym s[2];
    for (int i = 0; i < 2; i++) s[i] = fx_method_name_arg(argv[i], name);
    fx_alias(k, meta || (f && f->singleton_defs == 1), s[0], s[1]);
    *out = sp_box_sym(s[0]);
    return 1;
  }
  if (!strcmp(name, "undef_method") || !strcmp(name, "remove_method")) {
    for (int i = 0; i < argc; i++) {
      sp_sym s = fx_method_name_arg(argv[i], name);
      if (name[0] == 'u') fx_undef(k, meta || (f && f->singleton_defs == 1), s);
      else fx_remove_method(k, meta || (f && f->singleton_defs == 1), s);
    }
    *out = r;
    return 1;
  }
  if (!strcmp(name, "define_method") || !strcmp(name, "define_singleton_method")) {
    int own = name[7] == 's';
    /* after module_function, as a def: a private instance method and a public copy for the module */
    if (!own && !meta && f && f->singleton_defs == 2) {
      *out = fx_define_proc_method(k, 0, FX_VIS_PRIVATE, argc, argv, blk);
      FxMethod *m = fx_table_get(&k->methods, (sp_sym)out->v.i);
      if (m) fx_define_method(k, fx_method_copy(m, FX_VIS_PUBLIC), 1);
      return 1;
    }
    *out = fx_define_proc_method(k, own || meta || (f && f->singleton_defs == 1), own ? FX_VIS_PUBLIC : fx_scope_vis(f),
                                 argc, argv, blk);
    return 1;
  }
  /* the builtin extend_object of a module: the inclusion into the singleton
     class of the argument */
  if (argc == 1 && k->is_module && !strcmp(name, "extend_object")) {
    fx_extend_include(argv[0], k);
    *out = argv[0];
    return 1;
  }
  /* the builtin append_features and prepend_features of a module: the
     inclusion into the argument */
  if (argc == 1 && k->is_module && (!strcmp(name, "append_features") || !strcmp(name, "prepend_features"))) {
    FxClass *into = fx_class_value(argv[0]);
    if (!into) sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Class)", sp_poly_class_name(argv[0])));
    fx_add_module(into, k, name[0] == 'p' ? 'p' : 'i', into);
    *out = r;
    return 1;
  }
  if (!strcmp(name, "include") || !strcmp(name, "extend") || !strcmp(name, "prepend")) {
    if (argc == 0) fx_arity_error(0, 1, 0, 1);
    /* each argument is checked before the first hook runs */
    for (int i = 0; i < argc; i++) {
      FxClass *m = fx_class_value(argv[i]);
      if (!m || !m->is_module)
        sp_raise_cls("TypeError", fx_not_module_msg(argv[i], m));
    }
    for (int i = argc - 1; i >= 0; i--) {
      SP_GC_ROOT_RBVAL(r);
      FxClass *m = fx_class_value(argv[i]);
      /* a module among the ancestors already stays where it is
         (fx_entries_add) */
      /* an extend, and an include or a prepend through the singleton
         class: the entries of the singleton class */
      FxClass *into = meta || name[0] == 'e' ? fx_meta_of(k) : k;
      /* a module that defines append_features or prepend_features (a
         Concern) does the inclusion itself, by super */
      const char *fname = name[0] == 'p' ? "prepend_features" : "append_features";
      FxMethod *feat = name[0] == 'e' && !meta_include ? NULL : fx_find_smethod(m, sp_sym_intern(fname));
      if ((name[0] != 'e' || meta_include) && !feat && fx_undef_hides(argv[i], sp_sym_intern(fname)))
        fx_no_method(argv[i], fname, FX_MISS_METHOD);
      if (name[0] == 'e' && !meta_include) fx_extend_object(r, argv[i]);
      else if (feat) {
        sp_RbVal base = fx_class_box(into);
        SP_GC_ROOT_RBVAL(base);
        fx_invoke(feat, argv[i], 1, &base);
      }
      else if (name[0] == 'e') {
        fx_mixes_compiled(into, m, fx_const_here(), FX_OVER_BEHIND);
        fx_include_module(into, m);
      }
      else fx_add_module(into, m, name[0], k);
      /* the hook of the module: included(base), prepended(base) or
         extended(base) */
      const char *hk = name[0] == 'i' || meta_include ? "included" : name[0] == 'p' ? "prepended" : "extended";
      FxMethod *hook = fx_module_hook(m, hk);
      if (hook) fx_invoke(hook, argv[i], 1, &r);
    }
    *out = r;
    return 1;
  }
  /* Class ordering: k < o when o is an ancestor of k; nil when unrelated */
  if (argc == 1 && (!strcmp(name, "<") || !strcmp(name, "<=") || !strcmp(name, ">") || !strcmp(name, ">=") ||
                    !strcmp(name, "<=>"))) {
    FxClass *o = fx_class_value(argv[0]);
    if (!o && name[2] == '>') { *out = sp_box_nil(); return 1; }
    if (!o) sp_raise_cls("TypeError", "compared with non class/module");
    /* a prepended module comes before the class in its ancestors */
    int below = o != k && fx_class_inherits(k, o), above = o != k && fx_class_inherits(o, k);
    int strict = name[1] == 0;
    if (name[2] == '>') *out = k == o ? sp_box_int(0) : below ? sp_box_int(-1) : above ? sp_box_int(1) : sp_box_nil();
    else if (k == o) *out = sp_box_bool(!strict);
    else if (below || above) *out = sp_box_bool(name[0] == '<' ? below : above);
    else *out = sp_box_nil();
    return 1;
  }
  /* ruby2_keywords(*names): a method with a rest parameter and no keywords
     takes the keywords of a call as a flagged Hash at the end of the rest.
     The flag is that of the definition, which the aliases of the method
     share. A method of an ancestor, or one that cannot take it, is skipped
     with a warning, as in CRuby. */
  if (!strcmp(name, "ruby2_keywords")) {
    if (argc == 0) fx_arity_error(0, 1, 0, 1);
    if (k->frozen || (r.tag != SP_TAG_CLASS && sp_poly_frozen(r)))
      sp_raise_cls("FrozenError", sp_sprintf("can't modify frozen %s: %s", k->is_module ? "Module" : "Class",
                                             sp_poly_inspect(fx_class_box(k))));
    int sing = meta || (f && f->singleton_defs == 1);
    for (int i = 0; i < argc; i++) {
      sp_sym s = fx_method_name_arg(argv[i], name);
      FxMethod *m = fx_table_get(sing ? &k->smethods : &k->methods, s);
      const char *why = NULL;
      if (!m) {
        m = sing ? fx_find_smethod(k, s) : fx_find_method(k, s);
        if (!m)
          sp_raise_cls("NameError", sp_sprintf("undefined method '%s' for %s '%s'", sp_sym_to_s(s),
                                               k->is_module ? "module" : "class", k->name));
        why = "can only set in method defining module";
      } else if (!fx_r2k_eligible(m)) {
        why = "method accepts keywords or post arguments or method does not accept argument splat";
      } else {
        const pm_node_t *node = m->kind == FX_M_DEF ? (const pm_node_t *)m->def : ((FxProc *)m->proc)->b.node;
        fx_side(node)->r2k = 1;
        fx_r2k_used = 1;
      }
      if (why && fx_gvar_get("$VERBOSE").tag != SP_TAG_NIL) {
        sp_RbVal msg = sp_box_str_new(sp_sprintf("warning: Skipping set of ruby2_keywords flag for %s (%s)\n",
                                                 sp_sym_to_s(s), why));
        SP_GC_ROOT_RBVAL(msg);
        fx_send(fx_gvar_get("$stderr"), "write", 1, &msg);
      }
    }
    *out = sp_box_nil();
    return 1;
  }
  if (!strcmp(name, "module_function") && k->is_module) {
    /* with no frame (through an alias of it in a method of the program), the call marks no scope */
    if (argc == 0) { if (f) f->singleton_defs = 2; *out = sp_box_nil(); return 1; }
    /* a public copy for the module, and the instance method turns private */
    for (int i = 0; i < argc; i++) {
      sp_sym s = sp_sym_intern(fx_name_arg(argv[i]));
      FxMethod *m = fx_find_method(k, s);
      /* an undef in the module or its ancestors ends the search */
      if (!m && fx_undef_hit(k, s))
        sp_raise_cls("NameError", sp_sprintf("undefined method '%s' for module '%s'", sp_sym_to_s(s), k->name));
      if (!m || m->kind == FX_M_UNDEF) {
        /* a module's ancestors are searched, then Object, so a method of
           the program on Object or a method of Kernel is found too */
        const char *mn = sp_sym_to_s(s);
        FxMethod *om = fx_find_method(L.object, s);
        if (om && om->kind != FX_M_UNDEF) { m = om; }
        else if (fx_kernel_private(mn) || fx_object_method_name(mn)) {
          FxMethod *pub = fx_method_new(FX_M_BUILTIN, s, NULL, 0, k);
          pub->builtin = s; pub->vis = FX_VIS_PUBLIC;
          fx_define_method(k, pub, 1);
          if (!fx_kernel_private(mn)) {
            FxMethod *priv = fx_method_new(FX_M_BUILTIN, s, NULL, 0, k);
            priv->builtin = s; priv->vis = FX_VIS_PRIVATE;
            fx_define_method(k, priv, 0);
          }
          continue;
        }
      }
      if (!m || m->kind == FX_M_UNDEF) {
        /* a method of a builtin module (Kernel) is no entry of the table */
        int builtin = 0;
        /* a builtin module that has the name, or one whose methods no row tells */
        for (const FxEntry *e = fx_anc_next(fx_anc_first(k)); e; e = fx_anc_next(e))
          if (e->mod->cls_id < 0 && e->mod->is_module) {
            int d = fx_rs_defined(e->mod, sp_sym_to_s(s), 1);
            builtin |= d != 0 || fx_rs_private(e->mod->name, sp_sym_to_s(s));
          }
        if (builtin) continue;
        sp_raise_cls("NameError", sp_sprintf("undefined method '%s' for module '%s'", sp_sym_to_s(s), k->name));
      }
      fx_define_method(k, fx_module_copy(k, m), 1);
      /* the instance method turns private; an inherited one that is not
         private yet gets a private entry in the module */
      if (m->owner == k) m->vis = FX_VIS_PRIVATE;
      else if (m->vis != FX_VIS_PRIVATE) {
        FxMethod *c = fx_method_copy(m, FX_VIS_PRIVATE);
        if (c->owner != k) c->home = k, c->home_single = 0;
        fx_define_method(k, c, 0);
      }
    }
    *out = fx_vis_answer(argc, argv);
    return 1;
  }
  /* private, public and protected: with no names, the default of the scope
     for the definitions after it, which also ends module_function */
  if (!strcmp(name, "private") || !strcmp(name, "public") || !strcmp(name, "protected") ||
      !strcmp(name, "private_class_method") || !strcmp(name, "public_class_method")) {
    int vis = name[1] == 'u' ? FX_VIS_PUBLIC : name[2] == 'i' ? FX_VIS_PRIVATE : FX_VIS_PROTECTED;
    int cm = strchr(name, '_') != NULL;
    if (argc == 0 && !cm && f) {
      fx_set_scope_vis(f, vis);
      if (f->singleton_defs == 2) f->singleton_defs = 0;
    }
    fx_set_vis_args(k, cm && meta ? 2 : cm || meta || (f && f->singleton_defs == 1), vis, argc, argv);
    *out = cm ? r : fx_vis_answer(argc, argv);
    return 1;
  }
  if (!strcmp(name, "private_constant") || !strcmp(name, "public_constant")) {
    if (kc->frozen) fx_raise_frozen(r);
    for (int i = 0; i < argc; i++) {
      sp_RbVal n = argv[i];
      if (n.tag != SP_TAG_SYM && !fx_is_string(n)) {
        n = fx_try_convert_by(n, "to_str", "String", fx_is_string);
        if (n.tag == SP_TAG_NIL)
          sp_raise_cls("TypeError", sp_sprintf("%s is not a symbol nor a string", sp_poly_inspect(argv[i])));
      }
      sp_sym s = sp_sym_intern(fx_name_arg(n));
      FxConst *c = fx_const_own(kc, s);
      if (c) c->priv = name[1] == 'r';
      else if (kc != L.object || !fx_builtin_in(kc, s)) {
        sp_exc_stage_recv(r);
        sp_exc_stage_name(sp_sym_to_s(s));
        sp_raise_cls("NameError", sp_sprintf("constant %s not defined", fx_const_full(kc, s)));
      }
    }
    *out = r;
    return 1;
  }
  if (argc == 1 && !strcmp(name, "===")) { *out = sp_box_bool(fx_is_a(argv[0], k)); return 1; }
  if (argc == 1 && (!strcmp(name, "==") || !strcmp(name, "equal?"))) {
    *out = sp_box_bool(fx_class_value(argv[0]) == k);
    return 1;
  }
  /* method_defined?(name, inherit = true), instance_methods(inherit = true)
     and their kin for one visibility */
  int mask = fx_vis_mask(name);
  if (mask && name[strlen(name) - 1] == '?' && (argc == 1 || argc == 2)) {
    int inherit = argc == 1 || sp_poly_truthy(argv[1]);
    *out = sp_box_bool(fx_method_defined(k, mask, fx_method_name_arg(argv[0], name), inherit));
    return 1;
  }
  if (mask && name[strlen(name) - 1] == 's' && argc <= 1) {
    *out = fx_instance_methods(k, mask, argc == 0 || sp_poly_truthy(argv[0]));
    return 1;
  }
  /* the reflection of class variables */
  if (argc == 1 && (!strcmp(name, "class_variable_get") || !strcmp(name, "class_variable_defined?") ||
                    !strcmp(name, "remove_class_variable"))) {
    const char *cn = fx_name_arg(argv[0]);
    fx_cvar_check_name(cn);
    sp_sym s = sp_sym_intern(cn);
    if (!strcmp(name, "class_variable_defined?")) { *out = sp_box_bool(fx_cvar_find(k, s, NULL) != NULL); return 1; }
    if (!strcmp(name, "class_variable_get")) { *out = fx_cvar_get(k, s); return 1; }
    for (int i = 0; i < k->ncvars; i++)
      if (k->cvars[i].name == s) {
        *out = k->cvars[i].value;
        memmove(&k->cvars[i], &k->cvars[i + 1], sizeof *k->cvars * (size_t)(k->ncvars - i - 1));
        k->ncvars--;
        return 1;
      }
    sp_raise_cls("NameError", sp_sprintf("class variable %s not defined for %s", cn, k->name));
  }
  if (argc == 2 && !strcmp(name, "class_variable_set")) {
    const char *cn = fx_name_arg(argv[0]);
    fx_cvar_check_name(cn);
    fx_cvar_set(k, sp_sym_intern(cn), argv[1]);
    *out = argv[1];
    return 1;
  }
  if (argc <= 1 && !strcmp(name, "class_variables")) {
    *out = fx_cvar_names(k, argc == 0 || sp_poly_truthy(argv[0]));
    return 1;
  }
  /* singleton_methods(all = true): the public singleton methods of k and
     of the modules it extends, and with all those of its superclasses */
  if (!strcmp(name, "singleton_methods") && (argc <= 1 || !fx_find_hook(fx_class_box(k), "singleton_methods"))) {
    if (argc > 1) fx_arity_error(argc, 0, 1, 0);
    int all = argc == 0 || sp_poly_truthy(argv[0]);
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    for (const FxClass *c = k; c; c = all && c->cls_id >= FX_CLS_BASE ? c->super : NULL) {
      /* the entry of the singleton class itself comes first: a method of
         a module that the class prepends does not hide its methods */
      const FxEntry *first = fx_meta_of((FxClass *)c)->chain, *own = c == k ? first->origin : NULL;
      if (own && !own->bare) fx_entry_names(a, own, 1 << FX_VIS_PUBLIC | 1 << FX_VIS_PROTECTED);
      for (const FxEntry *e = all ? first : NULL; e; e = e->next)
        if (!e->bare && e != own) fx_entry_names(a, e, 1 << FX_VIS_PUBLIC | 1 << FX_VIS_PROTECTED);
    }
    *out = fx_names_done(a);
    return 1;
  }
  /* const_get(name, inherit = true): a String name may be a path (A::B,
     or ::A::B from Object); a Symbol is one constant name */
  if ((argc == 1 || argc == 2) && !strcmp(name, "const_get")) {
    const char *cn = fx_const_name_arg(argv[0]);
    *out = fx_const_get_path(kc, cn, argv[0].tag == SP_TAG_SYM, argc == 1 || sp_poly_truthy(argv[1]));
    return 1;
  }
  /* const_set(name, value): a constant name starts with a capital */
  if (argc == 2 && !strcmp(name, "const_set")) {
    const char *cn = fx_is_string(argv[0]) ? fx_const_name_arg(argv[0]) : fx_name_arg(argv[0]);
    if (!fx_const_name_ok(cn)) fx_const_wrong_name(kc, cn);
    sp_sym sym = sp_sym_intern(cn);
    sp_RbVal val = argv[1];
    fx_const_set(kc, sym, val);
    fx_const_added(kc, sym, val);
    *out = val;
    return 1;
  }
  /* const_defined?(name, inherit = true): without inherit, the own
     constants of k; an autoload constant counts, and its file stays unread */
  if ((argc == 1 || argc == 2) && !strcmp(name, "const_defined?")) {
    sp_sym s;
    sp_RbVal v;
    int first, inherit = argc == 1 || sp_poly_truthy(argv[1]);
    const FxClass *in = fx_const_walk(kc, fx_const_name_arg(argv[0]), argv[0].tag == SP_TAG_SYM, inherit, 1, &s, &first);
    *out = sp_box_bool(in && (inherit ? fx_const_in(in, s, &v, first || in == L.object, 0) : fx_const_own_read(in, s, &v, 0)));
    return 1;
  }
  /* const_source_location(name, inherit = true): the file and the line
     where the program made the constant; an empty Array for a constant
     with no place in the program (a builtin class); nil for no constant */
  if ((argc == 1 || argc == 2) && !strcmp(name, "const_source_location")) {
    sp_sym s;
    int first, inherit = argc == 1 || sp_poly_truthy(argv[1]);
    const FxClass *in = fx_const_walk(kc, fx_name_arg(argv[0]), argv[0].tag == SP_TAG_SYM, inherit, 1, &s, &first);
    if (!in) { *out = sp_box_nil(); return 1; }
    /* The walk is the one of CRuby's rb_const_source_location: a class or
       module comes before the modules that it prepends (its bare entry),
       for the receiver and for each ancestor. A builtin class of the class
       has no place in the program. */
    const FxConst *found = NULL;
    int top = first || in == L.object;
    for (const FxEntry *e = in->chain; e && !found; e = inherit ? fx_entry_up(e) : NULL) {
      if (e->mod == L.object && !top) break;
      found = fx_const_find(e->mod, s, 0);
      if (!found && (e->mod == L.object || e->mod->cls_id < 0 || fx_kernel_cls(e->mod->cls_id)) &&
          fx_builtin_in(e->mod, s))
        break;
      sp_RbVal ev;
      if (!found && e->mod->cls_id < 0 && !strcmp(e->mod->name, "Encoding") &&
          fx_encoding_const((FxClass *)e->mod, s, &ev))
        break;
    }
    sp_RbVal v;
    if (!found && !(inherit ? fx_const_in(in, s, &v, top, 0) : fx_const_own_read(in, s, &v, 0))) { *out = sp_box_nil(); return 1; }
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    if (found && found->at) {
      sp_PolyArray_push(a, sp_box_str_new(sp_str_dup_external(fx_source_of(found->at)->path)));
      sp_PolyArray_push(a, sp_box_int(fx_line(found->at)));
    }
    *out = sp_box_poly_array(a);
    return 1;
  }
  /* constants(inherit = true): the names of the own constants, then those
     of the ancestors but Object and its own */
  if (argc <= 1 && !strcmp(name, "constants")) {
    int inherit = argc == 0 || sp_poly_truthy(argv[0]);
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    /* the walk ends before the ancestors of Object, which are Object and
       the modules ahead of it (a prepend): the entries of the list of
       Object, unless Object is the receiver */
    int stop = inherit && kc != L.object;
    for (const FxEntry *e = inherit ? fx_anc_first(kc) : kc->chain->origin; e && !(stop && e->holder == L.object);
         e = inherit ? fx_anc_next(e) : NULL) {
      const FxClass *c = e->mod;
      for (int j = 0; j < c->nconsts; j++) {
        if (c->consts[j].priv) continue;
        fx_names_push(a, c->consts[j].name);
      }
      /* the builtin classes and modules, which Object answers by name
         (fx_builtin) and keeps in no table */
      if (c == L.object) fx_builtin_const_names(a);
      /* and the nested ones (Process::Status) */
      else if (c->cls_id < 0) {
        const size_t len = strlen(c->name);
        for (int j = 0; j < FX_BUILTIN_NAME_SLOTS; j++) {
          const char *full = fx_builtin_name_at(j);
          if (!full || strncmp(full, c->name, len) || strncmp(full + len, "::", 2) || strstr(full + len + 2, "::"))
            continue;
          if (!fx_const_gone(c, sp_sym_intern(full + len + 2))) fx_names_push(a, sp_sym_intern(full + len + 2));
        }
      }
      /* the classes of the kernel under a class or module of the kernel */
      else if (fx_kernel_cls(c->cls_id)) fx_kernel_const_names(c, a);
      /* the classes of Errno, which fx_builtin makes at their first use */
      if (c->cls_id < 0 && c->is_module && !strcmp(c->name, "Errno")) fx_rs_errno_names_push(a);
    }
    *out = sp_box_poly_array(a);
    return 1;
  }
  /* remove_const(name): the value, and the constant goes; a builtin class
     that a constant of the program hides goes with it */
  if (argc == 1 && !strcmp(name, "remove_const")) {
    const char *cn = fx_name_arg(argv[0]);
    FxConst *c = fx_const_own(kc, sp_sym_intern(cn));
    FxClass *b = kc == L.object || kc->cls_id < 0 ? fx_builtin_in(kc, sp_sym_intern(cn)) : NULL;
    if (b) {
      fx_gone_consts = realloc(fx_gone_consts, sizeof *fx_gone_consts * (size_t)(fx_ngone_consts + 1));
      fx_gone_consts[fx_ngone_consts++] = (struct FxGoneConst){ kc, sp_sym_intern(cn) };
      if (!c) { *out = fx_class_box(b); return 1; }
    }
    if (!c) sp_raise_cls("NameError", sp_sprintf("constant %s::%s not defined", kc->name, cn));
    *out = fx_const_loader(c) && c->loading->defined ? c->loading->c.value : c->autoload ? sp_box_nil() : c->value;
    free((char *)c->autoload);
    memmove(c, c + 1, sizeof *c * (size_t)(&kc->consts[kc->nconsts] - (c + 1)));
    kc->nconsts--;
    return 1;
  }
  /* deprecate_constant(*names): CRuby warns at a read of the constant
     under -W:deprecated, which is off by default; here it checks the names */
  if (argc >= 1 && !strcmp(name, "deprecate_constant")) {
    for (int i = 0; i < argc; i++) {
      sp_sym s = sp_sym_intern(fx_name_arg(argv[i]));
      if (!fx_const_own(kc, s)) sp_raise_cls("NameError", sp_sprintf("constant %s not defined", fx_const_full(kc, s)));
    }
    *out = r;
    return 1;
  }
  /* instance_method(name): an UnboundMethod of a method of the program
     (fx_find_method, as a call finds it) or of a builtin method that the
     table of responds.c knows, with the private methods of Kernel */
  if (argc == 1 && (!strcmp(name, "instance_method") || !strcmp(name, "public_instance_method"))) {
    const char *mn = fx_name_arg(argv[0]);
    sp_sym s = sp_sym_intern(mn);
    /* through a singleton class: a class method of its class, along the
       entries of the singleton class */
    const FxMethod *m = meta ? fx_find_smethod(k, s) : fx_find_method(k, s);
    const char *what = k->is_module ? "module" : "class";
    if (m && name[0] == 'p' && m->vis != FX_VIS_PUBLIC)
      sp_raise_cls("NameError", sp_sprintf("method '%s' for %s '%s' is %s", mn, what, k->name,
                                           m->vis == FX_VIS_PRIVATE ? "private" : "protected"));
    int priv_ok = name[0] != 'p' &&
                  ((!k->is_module && fx_basic_private(mn)) ||
                   ((fx_class_inherits(k, L.object) || !strcmp(k->name, "Kernel")) && fx_kernel_private(mn)));
    if (!m && (fx_undef_in(k, s, meta ? 1 : 0) || (fx_rs_defined(k, mn, 1) != 1 && !priv_ok)))
      sp_raise_cls("NameError", sp_sprintf("undefined method '%s' for %s '%s'", mn, what, k->name));
    *out = fx_method_value_make(sp_box_nil(), m, s, k, 1);
    return 1;
  }
  if (argc == 2 && !strcmp(name, "autoload")) {
    const char *cn = fx_name_arg(argv[0]);
    if (!isupper((unsigned char)cn[0]))
      sp_raise_cls("NameError", sp_sprintf("autoload must be constant name: %s", cn));
    if (!fx_is_string(argv[1]))
      sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into String",
                                           argv[1].tag == SP_TAG_NIL ? "nil" : sp_poly_class_name(argv[1])));
    const char *path = sp_poly_recv_s(argv[1], name);
    if (!path[0]) sp_raise_cls("ArgumentError", "empty feature name");
    sp_sym sym = sp_sym_intern(cn);
    if (fx_autoload_set(kc, sym, path)) fx_const_added(kc, sym, sp_box_nil());
    *out = sp_box_nil();
    return 1;
  }
  /* the gem directories, for Gem.find_files (lib/fluxpinel/gem.rb) */
  if (argc <= 1 && !strcmp(name, "__fx_gem_roots__") && !strcmp(k->name, "Gem")) {
    *out = sp_box_str_new(sp_str_dup_external(fx_gem_roots_read(argc && sp_poly_truthy(argv[0]))));
    return 1;
  }
  /* the gems of Gemfile.lock (lib/bundler/setup.rb) */
  if (!strcmp(name, "__fx_lock__") && !strcmp(k->name, "Gem") && (argc == 0 || argc == 2)) {
    if (argc) fx_gem_lock(sp_poly_recv_s(argv[0], name), sp_poly_recv_s(argv[1], name));
    *out = fx_lock_dirs ? sp_box_str_new(sp_str_dup_external(fx_lock_dirs)) : sp_box_nil();
    return 1;
  }
  if (argc == 0 && !strcmp(name, "__fx_compiled?") && !strcmp(k->name, "Gem")) {
#ifdef FX_PROGRAM_NAME
    *out = sp_box_bool(1);   /* (a binary of `xpin compile` reads no Gemfile) */
#else
    *out = sp_box_bool(0);
#endif
    return 1;
  }
  if (argc == 0 && !strcmp(name, "__fx_platform__") && !strcmp(k->name, "Gem")) {
    *out = sp_box_str_new(sp_str_dup_external(fx_gem_platform()));
    return 1;
  }
  if (argc == 1 && !strcmp(name, "__fx_library?") && !strcmp(k->name, "Gem")) {
    *out = sp_box_bool(fx_library_known(sp_poly_recv_s(argv[0], name)));
    return 1;
  }
  /* the builtin const_added, where the program has none to run */
  int hidden;
  if (!strcmp(name, "const_added") && !fx_const_added_hook(kc, &hidden) && !hidden) {
    if (argc != 1) fx_arity_error(argc, 1, 0, 0);
    *out = sp_box_nil();
    return 1;
  }
  if ((argc == 1 || argc == 2) && !strcmp(name, "autoload?")) {
    int inherit = argc == 1 || sp_poly_truthy(argv[1]);
    const char *path = fx_autoload_path(kc, sp_sym_intern(fx_name_arg(argv[0])), inherit);
    SP_GC_ROOT_STR(path);
    *out = path ? fx_new_string((const uint8_t *)path, strlen(path)) : sp_box_nil();
    return 1;
  }
  return 0;
}
