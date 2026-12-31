/* host.c -- the classes and the entries of the kernel, in the host build.

   The kernel is the AOT program in the TU of the host build
   (docs/design.md, section 3.6). Each class of the kernel becomes a
   FxClass with the id of the kernel, so a constant names it and an AOT
   object has it as its class. Each entry (tools/entry_gen.rb) becomes a
   singleton method of its module (FX_M_ENTRY).

   With no kernel, fx_host_init does nothing. */

#include "fluxpinel.h"

#ifdef FX_KERNEL

/* The name that the kernel gives the class id, or "" past its classes. */
static const char *fx_host_class_name(sp_int id) {
  return fx_kernel_hooks.class_name((sp_Class){ id, NULL });
}

/* The class of the kernel that an entry spells by the last part of its
   name (D for C::D), or NULL. */
static FxClass *fx_host_module(const char *mod) {
  size_t n = strlen(mod);
  for (int i = 0; i < L.nbuiltins; i++) {
    FxClass *k = L.builtins[i];
    if (!fx_kernel_cls(k->cls_id)) continue;
    size_t kn = strlen(k->name);
    if (!strcmp(k->name, mod) || (kn > n + 2 && !strcmp(k->name + kn - n, mod) && k->name[kn - n - 1] == ':'))
      return k;
  }
  return NULL;
}

/* Whether the kernel's class of the name is a builtin class the walker
   has of its own, which the kernel reopened (Time, Set): the walker's
   class answers the name, as a reopened builtin of a program does, and
   the kernel's entry would hide it (fx_builtin makes a builtin class at
   its first use, so the first class of the name in L.builtins wins). */
static int fx_host_builtin_name(const char *name) {
  /* the autoloads of Object (fx_global_init, which runs after this) */
  static const char *const autoloads[] = { "Set", "RbConfig", "Gem", "ThreadGroup", "ObjectSpace", "MonitorMixin" };
  for (size_t i = 0; i < sizeof autoloads / sizeof autoloads[0]; i++)
    if (!strcmp(name, autoloads[i])) return 1;
  return fx_builtin_id(name) != 0 || sp_exc_parent_of_name(name) != NULL;
}

/* Whether the kernel's class id is a builtin module that the table does not
   have (Process, which spinel's own Ruby opens for Process.pid), opened
   again. The walker's module answers the name (fx_host_modules). Fcntl is
   one only once a script requires it. */
static int fx_host_opens_module(sp_int id) {
  const char *name = fx_host_class_name(id);
  return fx_builtin_named_module(name) && strcmp(name, "Fcntl") != 0;
}

/* The singleton methods that the kernel gives such a module, beside the
   functions of the walker's. The names of spinel's own helpers stay out. */
static void fx_host_modules(void) {
  for (sp_int id = 0; id < FX_CLS_BASE && *fx_host_class_name(id); id++) {
    if (!fx_host_opens_module(id)) continue;
    FxClass *k = fx_builtin(fx_host_class_name(id));
    for (const sp_ext_method *row = sp_ext_methods((int)id); row && row->name; row++) {
      if (!row->singleton || row->block || row->owner != (int)id || !strncmp(row->name, "__sp_", 5)) continue;
      if (fx_process_responds(fx_class_box(k), row->name)) continue;
      sp_sym name = sp_sym_intern(row->name);
      FxMethod *had = fx_table_get(&k->smethods, name);
      if (had) {   /* another count of arguments, as in fx_host_init */
        int a = had->argc < 0 ? -had->argc - 1 : had->argc, b = row->argc < 0 ? -row->argc - 1 : row->argc;
        had->argc = -((a < b ? a : b) + 1);
        continue;
      }
      FxMethod *m = fx_method_new(FX_M_EXTM, name, NULL, 0, k);
      m->argc = row->argc;
      m->entry = (int)id + 1;
      fx_define_method(k, m, 1);
    }
  }
}

static void fx_host_init(void) {
  int first = L.nbuiltins;
  for (sp_int id = 0; id < FX_CLS_BASE && *fx_host_class_name(id); id++) {
    if (fx_host_builtin_name(fx_host_class_name(id)) || fx_host_opens_module(id)) continue;
    sp_Class c = { id, NULL };
    int is_module = fx_kernel_hooks.class_is_module && fx_kernel_hooks.class_is_module(c);
    FxClass *k = fx_class_alloc(id, fx_name_dup(fx_host_class_name(id)), is_module, NULL, NULL);
    fx_push_class(&L.builtins, &L.nbuiltins, &L.builtins_cap, k);
  }
  /* the superclasses, once each class of the kernel has its FxClass. A
     superclass can be a builtin class that the kernel reopened, which the
     walker makes at this first use, after the classes of the kernel:
     such a class has its superclass already, and the loops end before it */
  int last = L.nbuiltins;
  for (int i = first; i < last; i++) {
    FxClass *k = L.builtins[i];
    if (k->is_module) continue;
    sp_Class s = sp_class_superclass((sp_Class){ k->cls_id, NULL });
    FxClass *sk = s.cls_id == k->cls_id ? NULL : fx_class_by_id(s.cls_id);
    fx_class_set_super(k, sk ? sk : L.object);
  }
  fx_methods_gen++;   /* the ancestors changed */
  for (int i = 0; i < FX_NENTRIES; i++) {
    FxClass *k = fx_host_module(fx_kernel_entries[i].module);
    if (!k) continue;
    FxMethod *m = fx_method_new(FX_M_ENTRY, sp_sym_intern(fx_kernel_entries[i].name), NULL, 0, k);
    m->entry = i;
    fx_define_method(k, m, 1);
  }
#ifdef FX_EXT_RECORD
  /* the members of a Struct or a Data (struct.c) */
  for (int i = first; i < last; i++) {
    FxClass *k = L.builtins[i];
    const sp_ext_record *rec = sp_ext_record_of((int)k->cls_id);
    if (!rec) continue;
    k->ext_rec = rec;
    k->nmembers = rec->nmembers;
    k->members = malloc(sizeof *k->members * (size_t)(rec->nmembers > 0 ? rec->nmembers : 1));
    if (!k->members) sp_raise_cls("NoMemoryError", "failed to allocate the members of a class");
    for (int j = 0; j < rec->nmembers; j++) k->members[j] = sp_sym_intern(rec->members[j].name);
  }
#endif
  /* the methods of the table of --ext-class (sp_ext_methods): each class
     defines the rows it owns, and the ancestors of Fluxpinel reach the
     inherited ones, except a row of an ancestor that has no table of its
     own (a class the flag does not name), which the class defines itself;
     an entry of the name keeps its wrapper, which converts a Hash to the
     kind of the parameter */
  for (int i = first; i < last; i++) {
    FxClass *k = L.builtins[i];
    for (const sp_ext_method *row = sp_ext_methods((int)k->cls_id); row && row->name; row++) {
      if (row->owner != (int)k->cls_id && sp_ext_methods(row->owner)) continue;
      /* a method that takes a block has its rows twice, for a call with no
         block and for a call with one: the first set gives the counts */
      if (row->block) continue;
      sp_sym name = sp_sym_intern(row->name);
      /* a method with optional or rest parameters has a row for each count
         of arguments, and a negative count for "that many or more": the
         rows of a name are one method, whose arity is -(n + 1) for the
         fewest arguments n, as Method#arity counts optional arguments */
      /* `new` of a class: the rows are the counts that its initialize
         takes, and Method#arity answers -1, as Class#new has in CRuby */
      int is_new = row->singleton && !strcmp(row->name, "new");
      FxMethod *had = fx_table_get(row->singleton ? &k->smethods : &k->methods, name);
      if (had && had->kind == FX_M_EXTM && had->owner == k) {
        int a = had->argc < 0 ? -had->argc - 1 : had->argc, b = row->argc < 0 ? -row->argc - 1 : row->argc;
        if (!is_new) had->argc = -((a < b ? a : b) + 1);
        continue;
      }
      if (row->singleton && had) continue;
      FxMethod *m = fx_method_new(FX_M_EXTM, name, NULL, 0, k);
      m->argc = is_new ? -1 : row->argc;
      fx_define_method(k, m, row->singleton);
    }
  }
  fx_host_modules();
}

/* The class of the kernel that k is: k itself, or the builtin class of the
   walker that the kernel reopens (fx_host_builtin_name). -1 for none. */
static sp_int fx_host_class_id(const FxClass *k) {
  if (fx_kernel_cls(k->cls_id)) return k->cls_id;
  if (k->cls_id >= FX_CLS_BASE || k->singleton || k->refined) return -1;
  for (sp_int id = 0; id < FX_CLS_BASE && *fx_host_class_name(id); id++)
    if (!strcmp(fx_host_class_name(id), k->name)) return id;
  return -1;
}

/* The row of the name in the list of the class id (sp_ext_names), or NULL.
   The id -1 is the top level. */
static const sp_ext_name *fx_host_row(sp_int id, int singleton, const char *name) {
  const sp_ext_name *row = sp_ext_names((int)id);
  while (row && row->name && (row->singleton != singleton || strcmp(row->name, name))) row++;
  return row && row->name ? row : NULL;
}

/* Whether k is a builtin class or module: one of the runtime, a native one,
   or one that Fluxpinel or spinel writes in Ruby. A class that a script
   makes is none, also under the name of one. */
static int fx_host_is_builtin(const FxClass *k) {
  if (k->singleton || k->refined || fx_kernel_cls(k->cls_id)) return 0;
  return k->cls_id < 0 || (fx_rs_has_row(k->name) && fx_library_class(k));
}

/* A hook that does nothing in CRuby, with the name it has in Class and Module. */
static int fx_host_idle_hook(const char *name) {
  return fx_class_hook_name(L.object, name) || !strcmp(name, "const_added") || !strncmp(name, "singleton_method_", 17);
}

/* Whether a class or a module of the kernel has the method of the name from
   a builtin class. The hooks that do nothing are left out: a script that
   defines one hears of its own classes and methods. */
static int fx_host_from_builtin(const FxClass *k, int singleton, const char *name) {
  if (!strncmp(name, "singleton_method_", 17)) return 0;
  if (singleton) {
    if (fx_class_hook_name(k, name) || !strcmp(name, "const_added")) return 0;
    const FxClass *b = k;
    while (b && b->cls_id >= 0) b = b->super;
    return fx_object_method_name(name) || fx_kernel_private(name) ||
           (k->is_module ? fx_row_method("Module", name) : fx_builtin_smethod(b ? b : L.object, name));
  }
  if (k->is_module) return 0;
  return fx_rs_defined(k, name, 1) == 1 || fx_rs_private_defined(k, name, 1) || fx_basic_private(name) ||
         fx_object_method_name(name) || fx_kernel_private(name);
}

/* How class k has the compiled method of the name: 2 for its own, 1 for one
   of a superclass, a module, the top level or a builtin class, 0 for none.
   A builtin class has the methods that the kernel gives it, and those that
   CRuby has (fx_rs_redefines): whether the kernel calls one does not count,
   so the script alone tells what is an error. */
static int fx_host_has(const FxClass *k, int singleton, const char *name) {
  const sp_int id = fx_host_class_id(k);
  const sp_ext_name *row = id < 0 ? NULL : fx_host_row(id, singleton, name);
  if (row) return row->owner == (int)id ? 2 : 1;
  if (k == L.object && !singleton && fx_host_row(-1, 0, name)) return 2;
  if (fx_host_is_builtin(k)) return fx_host_idle_hook(name) ? 0 : fx_rs_redefines(k, singleton, name);
  if (id < 0 || !fx_kernel_cls(k->cls_id)) return 0;
  if (!singleton && !k->is_module && (fx_host_row(-1, 0, name) || fx_host_has(L.object, 0, name))) return 1;
  return fx_host_from_builtin(k, singleton, name);
}

/* Whether the bytes of s are those of a file of a kernel that `xpin
   compile --select` made: spinel read a changed copy of some of them, and
   the binary has them all as the user wrote them. */
static int fx_host_kernel_file(const FxSource *s) {
#ifdef FX_KERNEL_SOURCES
  const size_t n = (size_t)(s->end - s->start);
  for (const char *const *f = fx_kernel_sources; *f; f++) {
    size_t len = 0;
    const char *bytes = fx_embed_bytes(*f, &len);
    if (bytes && len == n && !memcmp(bytes, s->start, n)) return 1;
  }
#else
  (void)s;
#endif
  return 0;
}

/* Whether the code at is the kernel's own, which defines again what is
   compiled: a file the kernel was compiled from, read as it is (a file that
   changed is a script), a text the kernel handed over, and the libraries
   of spinel and of Fluxpinel, with those of --irb. */
static int fx_host_own_code(const pm_node_t *at) {
  if (!at) return 1;
  FxSource *s = fx_source_of(at);
  if (!s->of_kernel) s->of_kernel = sp_ext_compiled_source(s->start, (size_t)(s->end - s->start)) || fx_host_kernel_file(s) ? 2 : 3;
  return s->of_kernel != 3 || fx_library_code(at) || fx_irb_library(s->real);
}

/* Whether the call at, of the kernel's own code, takes the name of the
   method or the module from a script: an argument is no literal and no
   constant (`define_method(option)`, `include(m)`), and a script called
   the method of the kernel that has the call. The frame of that script is
   the first one below those of the kernel. A file of the kernel that a
   script loads gives its own names. */
static int fx_host_given(const pm_node_t *at) {
  if (!at || !PM_NODE_TYPE_P(at, PM_CALL_NODE)) return 0;
  const pm_call_node_t *c = (const pm_call_node_t *)at;
  const char *name = sp_sym_to_s(fx_sym(c->name));
  const size_t from = !strcmp(name, "send") || !strcmp(name, "__send__") || !strcmp(name, "public_send");
  const int first = !strcmp(name, "define_method") || !strcmp(name, "define_singleton_method") || !strcmp(name, "alias_method");
  int given = 0;
  for (size_t i = from; c->arguments && i < c->arguments->arguments.size && !given && !(first && i > from); i++) {
    const pm_node_t *a = c->arguments->arguments.nodes[i];
    given = !PM_NODE_TYPE_P(a, PM_SYMBOL_NODE) && !PM_NODE_TYPE_P(a, PM_STRING_NODE) &&
            !PM_NODE_TYPE_P(a, PM_CONSTANT_READ_NODE) && !PM_NODE_TYPE_P(a, PM_CONSTANT_PATH_NODE);
  }
  if (!given) return 0;
  const FxFrameStack *s = fx_fs();
  for (int i = s->depth - 1; i >= 0; i--) {
    const FxTrace *t = &s->tr[i];
    const pm_node_t *n = t->at ? t->at : t->body;
    if (!n) continue;
    if (!fx_host_own_code(n)) return 1;
    if (t->kind != FX_TR_METHOD && t->kind != FX_TR_BLOCK && t->kind != FX_TR_BUILTIN && fx_source_of(n)->of_kernel != 1) return 0;
  }
  return 0;
}

/* (of Object and a builtin class, the method alone is compiled) */
static __attribute__((noreturn)) void fx_host_refuse(const char *cls, int compiled, int singleton, const char *name) {
  sp_raise_cls("NotImplementedError",
               sp_sprintf("cannot redefine %s%s%s: %s is compiled, and compiled code keeps the old method", cls,
                          singleton ? "." : "#", name, compiled ? cls : "it"));
}

static __attribute__((noreturn)) void fx_host_refuse_builtin(const FxClass *k, int singleton, const char *name) {
  sp_raise_cls("NotImplementedError",
               sp_sprintf("cannot redefine %s%s%s: it is a builtin method, and compiled code keeps the old one. "
                          "Give the method another name", k->name, singleton ? "." : "#", name));
}

/* Whether the method that fx_host_has found in k is one of CRuby, not one of the kernel. */
static int fx_host_builtin_method(const FxClass *k, int singleton, const char *name) {
  const sp_int id = fx_host_class_id(k);
  if (id >= 0 && fx_host_row(id, singleton, name)) return 0;
  return fx_host_is_builtin(k) && !(k == L.object && !singleton && fx_host_row(-1, 0, name));
}

/* The compiled class whose method a new method of the name in the module k
   of the kernel hides, or NULL: the class has k, and its method of the name
   is behind k in its ancestors. */
static const char *fx_host_hides_in(const FxClass *k, const char *name) {
  for (sp_int id = 0; id < FX_CLS_BASE && *fx_host_class_name(id); id++) {
    const FxClass *c = fx_class_by_id(id);
    if (!c || c->is_module || !fx_kernel_cls(c->cls_id)) continue;
    const int has = fx_host_has(c, 0, name);
    if (!has) continue;
    const sp_ext_name *row = fx_host_row(id, 0, name);
    SP_GC_SAVE();
    sp_PolyArray *a = sp_class_ancestors((sp_Class){ id, NULL });
    SP_GC_ROOT(a);
    sp_int at = -1, own = row ? -1 : a->len;
    for (sp_int i = 0; i < a->len; i++) {
      if (a->data[i].cls_id == k->cls_id && at < 0) at = i;
      if (row && a->data[i].cls_id == row->owner && own < 0) own = i;
    }
    if (at >= 0 && own > at) return fx_host_class_name(id);
  }
  return NULL;
}

/* Compiled code calls a method of the kernel directly, or has it in place
   of the call: a change of a script would count for scripts alone. So a
   change that replaces or hides a method that a compiled class has is an
   error. The methods that the class has are its own ones, and the ones of
   a superclass, a module, the top level and a builtin class
   (fx_host_has). over says where the change goes: FX_OVER_ALL in front of
   each method of k, FX_OVER_BEHIND behind the own methods of k (an
   include), and FX_OVER_OWN at the own methods alone (remove_method). */
static void fx_redefines_compiled(const FxClass *k, int singleton, sp_sym name, const pm_node_t *at, int over) {
  if (fx_fill) return;
  const char *nm = sp_sym_to_s(name);
  if (k->singleton && k->attached) {   /* the singleton class of a class */
    k = k->attached;
    singleton = 1;
  } else if (k->singleton) {   /* of an object: in front of its class */
    sp_RbVal of;
    if (!fx_singleton_owner(k, &of)) return;
    if (over != FX_OVER_OWN) over = FX_OVER_ALL;
    k = of.v.p == L.main.v.p ? L.object : fx_class_of(of);
    if (k == L.object && of.v.p != L.main.v.p) return;
    while (k && k->singleton) k = k->super;
    if (!k) return;
  }
  const int has = fx_host_has(k, singleton, nm);
  const char *cls = NULL;
  if (has && (over == FX_OVER_ALL || (over == FX_OVER_BEHIND) == (has == 1))) cls = k->name;
  else if (over != FX_OVER_OWN && k->is_module && !singleton && fx_kernel_cls(k->cls_id)) cls = fx_host_hides_in(k, nm);
  if (cls) {
    if (fx_host_own_code(at) && !fx_host_given(at)) return;
    if (cls == k->name && fx_host_builtin_method(k, singleton, nm)) fx_host_refuse_builtin(k, singleton, nm);
    fx_host_refuse(cls, cls != k->name || fx_kernel_cls(k->cls_id), singleton, nm);
  }
  /* the classes and the objects that a script gave the module k */
  for (int i = 0; over != FX_OVER_OWN && k->is_module && !singleton && i < k->nuses; i++) {
    const FxEntry *u = k->uses[i];
    int front = 0;
    for (const FxEntry *e = u; e && u->holder != k; e = e->next) front |= e == u->holder->chain->origin;
    if (u->holder != k) fx_redefines_compiled(u->holder, 0, name, at, front ? FX_OVER_ALL : FX_OVER_BEHIND);
  }
}

/* The same for a module m that is put in k: each method of m, and of the
   modules in m, counts as a definition. A script puts it there, itself or
   by a method of the kernel (fx_host_given), or the kernel does alone (an
   `include(m)` that `xpin compile --select` gave to the interpreter): then
   the methods that a script wrote count. */
static void fx_mixes_compiled(const FxClass *k, const FxClass *m, const pm_node_t *at, int over) {
  if (fx_fill) return;
  const int own = fx_host_own_code(at) && !fx_host_given(at);
  const FxClass *c = k->singleton && k->attached ? k->attached : k;
  const int singleton = c != k;
  if (over == FX_OVER_BEHIND && !k->singleton && fx_kernel_cls(k->cls_id)) {   /* one that k has already stays where it is */
    SP_GC_SAVE();
    sp_PolyArray *a = sp_class_ancestors((sp_Class){ k->cls_id, NULL });
    SP_GC_ROOT(a);
    for (sp_int i = 0; i < a->len; i++) if (a->data[i].cls_id == m->cls_id) return;
  }
  for (const FxEntry *e = m->chain; e; e = e->next) {
    const FxClass *x = e->mod;
    if (e->bare) continue;
    for (int i = 0; i < x->methods.n; i++)
      if (x->methods.items[i]->kind != FX_M_UNDEF)
        fx_redefines_compiled(k, 0, x->methods.items[i]->name, own ? x->methods.items[i]->at : at, over);
    if (own) continue;
    const sp_int xid = fx_host_class_id(x);
    for (const sp_ext_name *r = xid < 0 ? NULL : sp_ext_names((int)xid); r && r->name; r++)
      if (!r->singleton) fx_redefines_compiled(k, 0, sp_sym_intern(r->name), at, over);
    if (x->cls_id >= 0) continue;
    /* a builtin module: its methods that the program wrote for the class, and == of Comparable */
    const sp_int id = fx_host_class_id(c);
    for (const sp_ext_name *r = id < 0 ? NULL : sp_ext_names((int)id); r && r->name; r++)
      if (r->singleton == singleton && fx_rs_instance(x->name, r->name))
        fx_redefines_compiled(k, 0, sp_sym_intern(r->name), at, over);
    if (!strcmp(x->name, "Comparable")) fx_redefines_compiled(k, 0, sp_sym_intern("=="), at, over);
  }
}

/* The block of a script that a call of a method of the table passes. The
   kernel gets a Proc of the runtime whose fn yields to the block, and this
   record is the cap of that Proc.

   A jump out of the block (a break, or a return of the method around the
   call) must leave the frames of the kernel first. The call opens a break
   scope of the runtime (sp_brk_push). fn keeps the jump here and breaks to
   the scope, so the ensure clauses of the kernel run. fx_extm_invoke lands
   and puts the jump back, and the walker goes on with it as after a block
   of a builtin method. */
/* The landing of a call of the kernel (fx_extm_invoke_landed): the jump
   that breaks to its scope, which the landing gives back to the walker.
   It is a local of the call, so it is of the call alone: the `ensure`
   clauses of the kernel run between the break and the landing, and they
   can run another jump, or park the thread. The last jump that breaks to
   the scope is the one that lands. */
typedef struct {
  int depth;             /* of the frame stack of the walker at the call */
  FxCtl ctl;
  const void *target;
} FxLand;

typedef struct {
  FxProc *proc;          /* the block of the script */
  sp_int scope;          /* the serial of the break scope of the call */
  FxLand *land;          /* the landing of the call, live while scope is */
} FxExtmBlock;

static void fx_extm_block_scan(void *p) { sp_gc_mark(((FxExtmBlock *)p)->proc); }

/* The block of the script that the cap of fx_extm_block_fn carries. */
static FxProc *fx_extm_block_proc(void *cap) { return ((FxExtmBlock *)cap)->proc; }

/* Whether the break scope of the call is live in the running thread. It
   is not when the kernel kept the Proc and calls it after the call, or
   calls it in another thread. */
static int fx_extm_scope_live(sp_int scope) {
  for (int i = sp_brk_top - 1; i >= 0; i--)
    if (sp_brk_serial[i] == scope) return 1;
  return 0;
}

/* The yield, under the walker lock. A jump that is left pending moves to
   the record: another thread of the walker runs while this one leaves the
   kernel. Only the thread of the call writes the record (live). Answers
   the value of the block or of the jump, and the jump in *ctl. */
static sp_RbVal fx_extm_block_yield(FxExtmBlock *xb, int live, int argc, sp_RbVal *argv, const sp_RbVal *self,
                                    int mod, FxCtl *ctl) {
  /* self: the receiver of a compiled instance_eval or instance_exec, or
     NULL. mod: the call is a compiled class_eval */
  sp_RbVal r = self ? fx_yield_instance(&xb->proc->b, self, mod, argc, argv, NULL)
                    : fx_yield(&xb->proc->b, argc, argv);
  *ctl = L.ctl;
  if (L.ctl == FX_CTL_NONE) return r;
  if (live) {
    xb->land->ctl = L.ctl;
    xb->land->target = L.ctl_target;
  }
  L.ctl = FX_CTL_NONE;
  return L.ctl_val;
}

/* The fn of the Proc: the kernel calls it with no walker lock, from the
   thread of the call or from any other. A jump breaks to the scope of the
   call. With no live scope the jump has no call to end, and the answer is
   LocalJumpError, as in CRuby. */
static sp_int fx_extm_block_fn(void *cap, sp_int argc, sp_int *args) {
  (void)args;
  SP_GC_SAVE();
  FxExtmBlock *xb = (FxExtmBlock *)cap;
  SP_GC_ROOT(xb);
  /* the self that a compiled instance_eval bound (sp_ie_bind): taken
     first, before anything enters another Proc */
  const int bound = sp_ie_rself_bound();
  /* (set when the binding is that of a compiled class_eval) */
  const int mod = sp_ie_class_take();
  sp_RbVal self = sp_ie_rself(sp_box_nil());
  SP_GC_ROOT_RBVAL(self);
  /* the channel of the arguments serves the next call of a Proc too */
  sp_RbVal argv[SP_PROC_ARG_SLOTS];
  int n = argc > SP_PROC_ARG_SLOTS ? SP_PROC_ARG_SLOTS : (int)argc;
  for (int i = 0; i < n; i++) {
    argv[i] = sp_proc_arg(i);
    _sp_gc_root_push((void **)((uintptr_t)&argv[i] | (uintptr_t)1));
  }
  const int live = fx_extm_scope_live(xb->scope);
  sp_RbVal r = sp_box_nil();
  FxCtl ctl = FX_CTL_NONE;
  FX_LOCKED(r = fx_extm_block_yield(xb, live, n, argv, bound ? &self : NULL, mod, &ctl));
  if (ctl == FX_CTL_RETURN && !live) sp_raise_cls("LocalJumpError", "unexpected return");
  /* the runtime raises LocalJumpError (break from proc-closure) for a
     scope that is not live */
  if (ctl != FX_CTL_NONE) sp_brk_throw(xb->scope, r);
  sp_proc_ret_set(r);
  return 0;
}

/* The mark of a landing in the value of its break scope: the address of
   its FxLand. The value of a scope of the kernel is nil until a jump
   lands there, and no value of a program has this cls_id with the tag of
   an Integer. The runtime keeps the value with the scope when a fiber
   switches. A break to the scope writes its value over the mark, so the
   scope is no landing for a second jump while the first is on its way. */
#define FX_LAND_MAGIC 0x464c
static sp_RbVal fx_land_mark(FxLand *land) {
  sp_RbVal r;
  r.tag = SP_TAG_INT;
  r.cls_id = FX_LAND_MAGIC;
  r.v.i = (sp_int)(intptr_t)land;
  return r;
}

/* The innermost landing of the running thread, for a jump that a run of
   the walker at the depth of the frame stack `depth` left pending. The
   landing is at that depth when only frames of the kernel are between the
   two. With another depth, frames of the walker are between (a call of
   the kernel with no landing: an entry, a Proc of the kernel), and a
   break to the scope would pass them: there is no landing then. */
static FxLand *fx_land_find(int depth, sp_int *serial) {
  for (int i = sp_brk_top - 1; i >= 0; i--) {
    const sp_RbVal v = sp_brk_val[i];
    if (v.tag != SP_TAG_INT || v.cls_id != FX_LAND_MAGIC) continue;
    FxLand *land = (FxLand *)(intptr_t)v.v.i;
    if (land->depth != depth) return NULL;
    *serial = sp_brk_serial[i];
    return land;
  }
  return NULL;
}

/* A call of a method of the kernel, with the block blk or with none
   (NULL): the method runs in a break scope, where a jump lands. The jump
   comes out of the block (fx_extm_block_fn), or out of a run of the
   walker that the method started (fx_api_jump). */
static sp_RbVal fx_extm_invoke_landed(sp_RbVal self, const char *name, int argc, sp_RbVal *argv, sp_RbVal kw,
                                      const FxBlock *blk) {
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(kw);
  FxExtmBlock *xb = NULL;
  SP_GC_ROOT(xb);
  sp_RbVal b = sp_box_nil();
  SP_GC_ROOT_RBVAL(b);
  if (blk) {
    sp_RbVal pv = fx_block_proc(blk);
    SP_GC_ROOT_RBVAL(pv);
    xb = (FxExtmBlock *)sp_gc_alloc(sizeof *xb, NULL, fx_extm_block_scan);
    xb->proc = (FxProc *)pv.v.p;
    sp_Proc *bp = sp_proc_new((void *)fx_extm_block_fn, xb, sp_bm_cap_scan);
    /* a compiled instance_eval hands its receiver to fx_extm_block_fn */
    bp->ie_cls = -1;
    b = sp_box_proc(bp);
  }
  sp_RbVal r = sp_box_nil();
  SP_GC_ROOT_RBVAL(r);
  const int depth = fx_fs()->depth, lockmark = fx_lock_depth();
  const int exc_top = sp_exc_top, catch_top = sp_catch_top, nroots = sp_gc_nroots;
  void *const cause = sp_inflight_cause;
  const int rescue_sp = sp_rescue_sp;
  FxLand land = { depth, FX_CTL_NONE, NULL };
  const sp_int scope = sp_brk_push();
  const int slot = sp_brk_top;
  if (xb) {
    xb->scope = scope;
    xb->land = &land;
  }
  sp_brk_val[slot - 1] = fx_land_mark(&land);
  if (setjmp(sp_brk_stack[slot - 1]) == 0) {
    int found;
#ifdef FX_EXT_KW
    /* with no block, the caller keeps the Hash of the keywords: it is
       still in argv, after the last positional argument */
    if (blk || kw.tag != SP_TAG_NIL) FX_UNLOCKED(found = sp_ext_send_kw(self, name, argc, argv, kw, b, &r));
    else FX_UNLOCKED(found = sp_ext_send(self, name, argc, argv, &r));
#else
    if (blk) FX_UNLOCKED(found = sp_ext_send_block(self, name, argc, argv, b, &r));
    else FX_UNLOCKED(found = sp_ext_send(self, name, argc, argv, &r));
#endif
    sp_brk_top = slot - 1;
    if (!found) fx_no_method_args(self, name, argc + (!blk && kw.tag != SP_TAG_NIL ? 1 : 0), argv, FX_MISS_METHOD);
    return r;
  }
  /* the landing of a jump: the state of the runtime and of the walker as
     at the call, as the landing of a catch has it. The value of the jump
     stays in the scope, which the GC marks, until the walker lock is back:
     a lock can park and collect. */
  sp_exc_top = exc_top;
  sp_catch_top = catch_top;
  sp_brk_top = slot;
  sp_gc_nroots = nroots;
  sp_inflight_cause = cause;
  sp_rescue_sp = rescue_sp;
  fx_lock_set_depth(lockmark);
  fx_fs()->depth = depth;
  fx_load_path_landed(__builtin_frame_address(0));
  L.kwhash = NULL;
  L.ctl = land.ctl;
  L.ctl_target = land.target;
  L.ctl_val = sp_brk_val[slot - 1];
  sp_brk_top = slot - 1;
  return sp_box_nil();
}

/* A call of a method of the table: the thunk converts self and the
   arguments (ArgumentError and TypeError are its), and the kernel runs
   without the walker lock, as an entry does. */
static sp_RbVal fx_extm_invoke(const FxMethod *m, sp_RbVal self, int argc, sp_RbVal *argv, const FxBlock *blk) {
  /* (an alias, and a define_method of the method: the table has the name of the method alone) */
  const char *name = sp_sym_to_s(m->orig != FX_NO_SYM ? m->orig : m->name);
  /* a builtin module that the kernel opened again (fx_host_modules): the
     table has the rows under the id of the kernel */
  if (m->entry && self.tag == SP_TAG_CLASS) self = sp_box_class((sp_Class){ m->entry - 1, NULL });
  /* a class of the script under a class of the kernel inherits the method,
     and the table has no row for it (`new` of such a class, a method of
     its object) */
  if ((self.tag == SP_TAG_OBJ || self.tag == SP_TAG_CLASS) && !fx_kernel_cls(self.cls_id) && fx_kernel_bsub(self) < 0)
    fx_gap(sp_sprintf("%s of a class of the kernel, called on a class of the script", name));
  /* The keywords of the call (`m(a, k: 1)`): the walker has them as the
     last argument, a Hash that L.kwhash marks. A kernel with the rows of
     the keywords takes them apart from the positional arguments
     (sp_ext_send_kw): a method with a keyword parameter binds them, with
     the ArgumentError of a missing or an unknown one, and a method with
     none takes the Hash as its last positional argument, as in a call of
     the kernel itself. A kernel with no such row takes the Hash as an
     argument. */
  sp_RbVal kw = sp_box_nil();
#ifdef FX_EXT_KW
  const void *kwp = L.kwhash, *none = L.kwnone;
  L.kwhash = L.kwnone = NULL;
  if (kwp && argc > 0 && argv[argc - 1].tag == SP_TAG_OBJ && argv[argc - 1].v.p == kwp) kw = argv[--argc];
  else if (none) kw = sp_box_obj((void *)none, SP_BUILTIN_POLY_POLY_HASH);
#endif
  return fx_extm_invoke_landed(self, name, argc, argv, kw, blk);
}

/* A call of an entry: the arguments go as they are, and the wrapper
   converts each one. */
static sp_RbVal fx_entry_invoke(int i, int argc, sp_RbVal *argv) {
  if (argc != fx_kernel_entries[i].argc) fx_arity_error(argc, fx_kernel_entries[i].argc, 0, 0);
  /* the kernel runs without the walker lock: an entry can run long (a
     server), and it calls Fluxpinel again from any of its threads */
  sp_RbVal r;
  FX_UNLOCKED_ROOT(r = fx_kernel_entries[i].fn(argv), SP_GC_ROOT_RBVAL(r));
  return r;
}

/* ---- the calls of the kernel into Fluxpinel (kernel/fluxpinel.rb) ----

   AOT code calls these by name (native_func), from any of its threads:
   each runs under the walker lock (FX_LOCKED). The kernel runs its top
   level before Fluxpinel starts, so a call from there starts Fluxpinel.
   The start allocates, and a thread can wait in it: each call roots its
   arguments first. */

static void fx_api_check(void) {
  fx_start();
}

/* A jump that a run of the walker for the kernel left pending: a `return`
   or a `break` of a block or a Proc of a script, to a frame of the walker
   above the frames of the kernel. depth is that of the frame stack at the
   end of the run. */
typedef struct {
  FxCtl ctl;
  const void *target;
  sp_RbVal val;
  int depth;
} FxApiJump;

/* The end of such a run, under the walker lock. The jump goes to *j, and
   the walker has none: the code of the kernel that comes next would run
   on with it. */
static sp_RbVal fx_api_end(sp_RbVal r, FxApiJump *j) {
  j->ctl = L.ctl;
  j->target = L.ctl_target;
  j->val = L.ctl_val;
  j->depth = fx_fs()->depth;
  L.ctl = FX_CTL_NONE;
  return r;
}

/* The jump of fx_api_end, with the walker lock given up. It breaks to the
   landing of the call of the kernel (fx_extm_invoke_landed): the `ensure`
   clauses of the kernel run, and the walker goes on with the jump there.
   With no landing the jump has no call to end, and the call raises, as a
   call of such a Proc from the kernel does (fx_proc_fn). */
static void fx_api_jump(const FxApiJump *j) {
  if (j->ctl == FX_CTL_NONE) return;
  sp_int serial;
  FxLand *land = fx_land_find(j->depth, &serial);
  if (land) {
    land->ctl = j->ctl;
    land->target = j->target;
    sp_brk_throw(serial, j->val);
  }
  if (j->ctl == FX_CTL_RETURN) sp_raise_cls("LocalJumpError", "unexpected return");
  sp_raise_cls("LocalJumpError", "break from proc-closure");
}

/* A read of $LOAD_PATH by compiled code: the list of the runtime, up to what
   the program has in its own. Called while the list holds an object that has
   given no path yet; each object is asked once, and again by a require. */
static sp_RbVal fx_load_path_read(void) {
  if (!fx_fs()->asking) fx_load_path_as(1);
  else fx_load_path_sync();
  return sp_box_nil();
}
static void fx_load_path_hook(void) {
  FxApiJump j = { FX_CTL_NONE, NULL, sp_box_nil(), 0 };
  SP_GC_ROOT_RBVAL(j.val);
  FX_LOCKED(fx_api_end(fx_load_path_read(), &j));
  fx_api_jump(&j);
}

/* Runs a new source at the top level and answers the value of its last
   statement. The source stays: a method of it can run later. */
static sp_RbVal fx_api_run(const char *path, char *buf, size_t len) {
  FxSource *s;
  /* a path of the files in the binary (EMBED=1) is one of the table */
  char *real = fx_real_path(path);
  const char *err = fx_parse(strdup(path), real ? real : strdup(path), buf, len, &s);
  if (err) sp_raise_cls("SyntaxError", err);
  return fx_run_source_as(s, FX_RUN_API);
}

/* Fluxpinel.load(path): Kernel#load, but it answers the value of the file. */
sp_RbVal fx_api_load(const char *path) {
  SP_GC_ROOT_STR(path);
  fx_api_check();
  size_t len;
  char *buf = fx_read_file(path, &len);
  if (!buf) sp_raise_load_error(path);
  sp_RbVal r;
  FxApiJump j = { FX_CTL_NONE, NULL, sp_box_nil(), 0 };
  SP_GC_ROOT_RBVAL(j.val);
  FX_LOCKED(r = fx_api_end(fx_api_run(path, buf, len), &j));
  fx_api_jump(&j);
  return r;
}

/* Fluxpinel.eval(src): with no binding, so the locals of the caller are not
   seen. */
sp_RbVal fx_api_eval(const char *src) {
  SP_GC_ROOT_STR(src);
  fx_api_check();
  size_t len = sp_str_byte_len(src);
  char *buf = malloc(len + 1);
  memcpy(buf, src, len);
  buf[len] = 0;
  sp_RbVal r;
  FxApiJump j = { FX_CTL_NONE, NULL, sp_box_nil(), 0 };
  SP_GC_ROOT_RBVAL(j.val);
  FX_LOCKED(r = fx_api_end(fx_api_run("(eval)", buf, len), &j));
  fx_api_jump(&j);
  return r;
}

/* Fluxpinel.call(obj, name, args): args is an Array, or nil for none. */
sp_RbVal fx_api_call(sp_RbVal obj, const char *name, sp_RbVal args) {
  SP_GC_ROOT_RBVAL(obj);
  SP_GC_ROOT_RBVAL(args);
  SP_GC_ROOT_STR(name);
  fx_api_check();
  int argc = args.tag == SP_TAG_NIL ? 0 : (int)sp_poly_length(args);
  if (args.tag != SP_TAG_NIL && !fx_is_array(args))
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Array", sp_poly_class_name(args)));
  sp_RbVal argv[argc > 0 ? argc : 1];
  for (int i = 0; i < argc; i++) argv[i] = sp_poly_arr_get(args, i);
  sp_RbVal r;
  FxApiJump j = { FX_CTL_NONE, NULL, sp_box_nil(), 0 };
  SP_GC_ROOT_RBVAL(j.val);
  FX_LOCKED(r = fx_api_end(fx_send(obj, name, argc, argv), &j));
  fx_api_jump(&j);
  return r;
}

/* Fluxpinel.defines?(obj, name): the walker runs the method name of obj
   itself, an object of the kernel: a def or a define_method of code that
   the walker ran, in a class other than Object, Kernel and BasicObject.
   A method of the kernel (a row of the table of --ext-class) is none.
   `xpin compile --select` asks it ahead of a send with a name of the run
   (lib/fluxpinel/xpin/select/sends.rb): a compiled send does not see such
   a method. */
static int fx_api_defines_in(sp_RbVal obj, const char *name) {
  if (!fx_is_kernel_object(obj)) return 0;
  const FxMethod *m = fx_find_method(fx_lookup_class(obj), fx_name_sym(name));
  if (!m || m->kind == FX_M_EXTM || m->kind == FX_M_ENTRY || m->kind == FX_M_BUILTIN) return 0;
  return m->owner != L.object && strcmp(m->owner->name, "Kernel") && strcmp(m->owner->name, "BasicObject");
}

sp_bool fx_api_defines(sp_RbVal obj, const char *name) {
  SP_GC_ROOT_RBVAL(obj);
  SP_GC_ROOT_STR(name);
  fx_api_check();
  int has;
  FX_LOCKED(has = fx_api_defines_in(obj, name));
  return has ? TRUE : FALSE;
}

/* Fluxpinel.constant(mod, name, value): the constant name of the module
   mod, for the code that the walker runs. The kernel keeps the constant
   in a C variable of its own, so the walker has the value from this call
   only. An object is the same object on the two sides. */
static void fx_api_constant_set(sp_RbVal mod, const char *name, sp_RbVal value) {
  FxClass *k = fx_class_value(mod);
  if (!k) sp_raise_cls("TypeError", sp_sprintf("%s is not a class/module", sp_poly_inspect(mod)));
  fx_const_set(k, sp_sym_intern(name), value);
}

sp_RbVal fx_api_constant(sp_RbVal mod, const char *name, sp_RbVal value) {
  SP_GC_ROOT_RBVAL(mod);
  SP_GC_ROOT_RBVAL(value);
  SP_GC_ROOT_STR(name);
  fx_api_check();
  FX_LOCKED(fx_api_constant_set(mod, name, value));
  return value;
}

/* The list of the names of a call of Fluxpinel.eval_with, as the names
   of a frame. A frame keeps its list, so one list serves each call with
   the same names. */
static const pm_constant_id_list_t *fx_api_names(sp_RbVal names, int n) {
  static pm_constant_id_list_t **lists;
  static int nlists, cap;
  /* The names are in the pool of the sources, which the first parse
     makes: a call from a class body of the kernel can be before it. */
  if (L.nsources == 0) {
    FxSource *s;
    fx_parse(strdup("(fluxpinel)"), strdup("(fluxpinel)"), strdup(""), 0, &s);
  }
  pm_constant_id_t ids[n > 0 ? n : 1];
  for (int i = 0; i < n; i++) {
    const char *s = sp_sym_to_s(sp_sym_intern(sp_poly_arg_str_chk(sp_poly_arr_get(names, i))));
    ids[i] = pm_constant_pool_insert_constant(&L.pool, (const uint8_t *)s, strlen(s));
  }
  for (int i = 0; i < nlists; i++)
    if (lists[i]->size == (size_t)n && (n == 0 || !memcmp(lists[i]->ids, ids, sizeof *ids * (size_t)n)))
      return lists[i];
  pm_constant_id_list_t *list = calloc(1, sizeof *list);
  pm_constant_id_list_init(list);
  for (int i = 0; i < n; i++) pm_constant_id_list_append(list, ids[i]);
  if (nlists == cap) {
    cap = cap ? cap * 2 : 8;
    lists = realloc(lists, sizeof *lists * (size_t)cap);
  }
  lists[nlists++] = list;
  return list;
}

/* The class or module of a path from the top level ("A::B"): the n bytes
   at path. scope is the text for an error. */
static FxClass *fx_api_scope_path(const char *path, size_t n, const char *scope) {
  FxClass *k = L.object;
  for (const char *p = path, *end = path + n; p < end;) {
    const char *e = p;
    while (e < end && !(e + 1 < end && e[0] == ':' && e[1] == ':')) e++;
    size_t len = (size_t)(e - p);
    if (len) {
      char *part = strndup(p, len);
      sp_sym name = sp_sym_intern(part);
      free(part);
      sp_RbVal v;
      if (!fx_const_path(k, name, &v)) sp_raise_cls("NameError", sp_sprintf("uninitialized constant %s", scope));
      k = fx_class_value(v);
      if (!k) sp_raise_cls("TypeError", sp_sprintf("%s is not a class/module", scope));
    }
    p = e < end ? e + 2 : end;
  }
  return k;
}

/* The lexical scopes of a place of the kernel. scope has the paths of the
   classes and modules around the place, the outermost first, with a space
   between two ("A A::B", or "Object" for the top level). The answer has
   the class of each path, the last one first: NULL for the top level.
   Object with another path is a scope as each class is: a body of Object
   in a module, or a class body in a body of Object. */
static const FxNest *fx_api_scope(const char *scope) {
  const FxNest *nest = NULL;
  for (const char *p = scope; *p;) {
    size_t len = strcspn(p, " ");
    if (len) {
      FxClass *k = fx_api_scope_path(p, len, scope);
      nest = fx_nest(k, nest);
    }
    p += len;
    while (*p == ' ') p++;
  }
  /* Object alone is the top level */
  return nest && nest->klass == L.object && !nest->outer ? NULL : nest;
}

/* Fluxpinel.eval_with(recv, scope, src, names, values, path, line): the
   code src runs as code at a place of the kernel does. self is recv, and
   the lexical scopes are the classes of scope (fx_api_scope): a def of
   the code is one of the last class, and a constant of the code comes
   from each of them, the last one first. The code reads the locals of the
   place: names has their names, and values their values at the call. A
   write of one of them in the code stays in the code. path and line name
   the place in a backtrace. blk is the block of the method of the place,
   a Proc or nil: a yield of the code calls it. */
static sp_RbVal fx_api_eval_with_run(sp_RbVal recv, const char *scope, const char *src, sp_RbVal names,
                                     sp_RbVal values, const char *path, sp_RbVal line, sp_RbVal blk) {
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(blk);
  if (blk.tag != SP_TAG_NIL && !fx_is_rt_proc(blk))
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Proc", sp_poly_class_name(blk)));
  blk = fx_proc_in(blk);
  const FxNest *nest = fx_api_scope(scope);
  FxClass *k = nest ? nest->klass : L.object;
  if (names.tag != SP_TAG_NIL && !fx_is_array(names))
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Array", sp_poly_class_name(names)));
  if (values.tag != SP_TAG_NIL && !fx_is_array(values))
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Array", sp_poly_class_name(values)));
  int n = names.tag == SP_TAG_NIL ? 0 : (int)sp_poly_length(names);
  int nv = values.tag == SP_TAG_NIL ? 0 : (int)sp_poly_length(values);
  if (n != nv) sp_raise_cls("ArgumentError", sp_sprintf("%d names for %d values", n, nv));
  int at = (int)sp_poly_arg_int_chk(line);
  const pm_constant_id_list_t *list = fx_api_names(names, n);
  FxFrame ctx;
  memset(&ctx, 0, sizeof ctx);
  ctx.self = recv;
  ctx.cref = k;
  ctx.nest = nest;
  ctx.definee = k;
  ctx.vis = FX_VIS_PUBLIC;
  ctx.vis_scope = 1;
  ctx.block = blk.tag == SP_TAG_NIL ? NULL : &((FxProc *)blk.v.p)->b;
  FX_FRAME(vars, list, recv, k);
  fx_frame_context(&vars, &ctx);
  for (int i = 0; i < n; i++) vars.locals[i] = sp_poly_arr_get(values, i);
  fx_eval_of_kernel = 1;
  return fx_eval_in(&vars, &ctx, src, path, at, NULL);
}

/* Fluxpinel.eval_with_block: eval_with, and the code has the block blk */
sp_RbVal fx_api_eval_with_block(sp_RbVal recv, const char *scope, const char *src, sp_RbVal names, sp_RbVal values,
                                const char *path, sp_RbVal line, sp_RbVal blk) {
  SP_GC_ROOT_RBVAL(recv);
  SP_GC_ROOT_RBVAL(names);
  SP_GC_ROOT_RBVAL(values);
  SP_GC_ROOT_RBVAL(blk);
  SP_GC_ROOT_STR(scope);
  SP_GC_ROOT_STR(src);
  SP_GC_ROOT_STR(path);
  fx_api_check();
  sp_RbVal r;
  FxApiJump j = { FX_CTL_NONE, NULL, sp_box_nil(), 0 };
  SP_GC_ROOT_RBVAL(j.val);
  FX_LOCKED(r = fx_api_end(fx_api_eval_with_run(recv, scope, src, names, values, path, line, blk), &j));
  fx_api_jump(&j);
  return r;
}

sp_RbVal fx_api_eval_with(sp_RbVal recv, const char *scope, const char *src, sp_RbVal names, sp_RbVal values,
                          const char *path, sp_RbVal line) {
  return fx_api_eval_with_block(recv, scope, src, names, values, path, line, sp_box_nil());
}

#else

static void fx_host_init(void) {}

static void fx_redefines_compiled(const FxClass *k, int singleton, sp_sym name, const pm_node_t *at, int over) {
  (void)k, (void)singleton, (void)name, (void)at, (void)over;
}

static void fx_mixes_compiled(const FxClass *k, const FxClass *m, const pm_node_t *at, int over) {
  (void)k, (void)m, (void)at, (void)over;
}

static sp_RbVal fx_entry_invoke(int i, int argc, sp_RbVal *argv) {
  (void)i, (void)argc, (void)argv;
  return sp_box_nil();
}

static sp_RbVal fx_extm_invoke(const FxMethod *m, sp_RbVal self, int argc, sp_RbVal *argv, const FxBlock *blk) {
  (void)m, (void)self, (void)argc, (void)argv, (void)blk;
  return sp_box_nil();
}

#endif
