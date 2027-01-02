/* walk.c -- the AST evaluator of Fluxpinel.

   The walker evaluates the prism AST directly. Every value is an sp_RbVal.
   A C local that holds a value across a call that can allocate is rooted
   with SP_GC_ROOT_RBVAL, as the code that spinel generates does. */

#include "fluxpinel.h"

/* The source index: the sources by the pages of their bytes, in a hash
   table of page numbers with open addressing. Each eval adds a source, and
   a walk over all of them for the source of a node grew with the count of
   evals: a program that evals in a loop, or calls a method an eval defined
   that evals in turn, paid for every eval before (rubish evaluates
   arithmetic with Kernel.eval, Rails defines methods from Strings). The
   entry of a page is the chain of the sources with bytes in it: the parse
   buffers of evals are small and share pages, so a chain has several
   sources, but no more than a page holds. */
#define FX_SRC_PAGE_BITS 12

/* The slot of a page key (page number + 1): its own, or the empty one its
   probe ends at. */
static size_t fx_srcidx_slot(uintptr_t key) {
  size_t mask = L.srcidx.cap - 1;
  size_t i = (size_t)((key * 0x9E3779B97F4A7C15ull) >> 24) & mask;
  while (L.srcidx.pages[i] && L.srcidx.pages[i] != key) i = (i + 1) & mask;
  return i;
}

static void fx_srcidx_grow(void) {
  size_t ocap = L.srcidx.cap;
  uintptr_t *op = L.srcidx.pages;
  FxSrcLink **oc = L.srcidx.chains;
  L.srcidx.cap = ocap ? ocap * 2 : 1024;
  L.srcidx.pages = calloc(L.srcidx.cap, sizeof *L.srcidx.pages);
  L.srcidx.chains = calloc(L.srcidx.cap, sizeof *L.srcidx.chains);
  for (size_t i = 0; i < ocap; i++) {
    if (!op[i]) continue;
    size_t j = fx_srcidx_slot(op[i]);
    L.srcidx.pages[j] = op[i];
    L.srcidx.chains[j] = oc[i];
  }
  free(op);
  free(oc);
}

/* A parsed source joins the index: one link on each page its bytes touch. */
static void fx_source_index(FxSource *s) {
  uintptr_t last = (uintptr_t)s->end >> FX_SRC_PAGE_BITS;
  for (uintptr_t pg = (uintptr_t)s->start >> FX_SRC_PAGE_BITS; pg <= last; pg++) {
    if ((L.srcidx.n + 1) * 2 > L.srcidx.cap) fx_srcidx_grow();
    size_t i = fx_srcidx_slot(pg + 1);
    if (!L.srcidx.pages[i]) {
      L.srcidx.pages[i] = pg + 1;
      L.srcidx.n++;
    }
    FxSrcLink *l = malloc(sizeof *l);
    l->s = s;
    l->next = L.srcidx.chains[i];
    L.srcidx.chains[i] = l;
  }
}

/* The source file that holds node n, by the bytes it points into: the last
   answer first (a source lives to the end of the process, so it never
   dangles), then the chain of the node's page. A node in no source, which
   should not happen, is the main one's. */
static FxSource *fx_source_of(const pm_node_t *n) {
  const uint8_t *at = n->location.start;
  static FxSource *last;
  FxSource *l = last;
  if (l && at >= l->start && at <= l->end) return l;
  if (L.srcidx.cap) {
    size_t i = fx_srcidx_slot(((uintptr_t)at >> FX_SRC_PAGE_BITS) + 1);
    for (FxSrcLink *k = L.srcidx.chains[i]; k; k = k->next)
      if (at >= k->s->start && at <= k->s->end) {
        last = k->s;
        return k->s;
      }
  }
  return L.sources[0];
}

static int fx_line(const pm_node_t *n) {
  const FxSource *p = fx_source_of(n);
  const uint8_t *at = n->location.start;
  if (PM_NODE_TYPE_P(n, PM_CALL_NODE)) {
    const pm_call_node_t *c = (const pm_call_node_t *)n;
    if (c->message_loc.start) at = c->message_loc.start;
  }
  return pm_newline_list_line_column(&p->newline_list, at, p->start_line).line;
}

static void fx_unsupported(const pm_node_t *n, const char *what) {
  sp_raise_cls("NotImplementedError",
               sp_sprintf("fluxpinel: unsupported %s (%s)", what, pm_node_type_to_str(PM_NODE_TYPE(n))));
}

/* A semantics that Fluxpinel does not model yet, met at run time with no node
   at hand. It raises NotImplementedError as fx_unsupported does, which the
   program can rescue. The oracle reads the message of one that ends the
   program, and counts the test as a gap of Fluxpinel. */
static void fx_gap(const char *what) {
  sp_raise_cls("NotImplementedError", sp_sprintf("fluxpinel: unsupported %s", what));
}

/* The Symbol of each constant id of L.pool, plus 1 (0: not interned yet).
   Every file shares the pool, so one table serves them all. It grows when
   a file adds constants. */
static struct {
  sp_sym *syms;
  size_t cap;
} fx_sym_cache;

static SP_NOINLINE sp_sym fx_sym_slow(pm_constant_id_t id) {
  if (id >= fx_sym_cache.cap) {
    size_t cap = fx_sym_cache.cap ? fx_sym_cache.cap : 1024;
    while (cap <= id) cap *= 2;
    fx_sym_cache.syms = realloc(fx_sym_cache.syms, sizeof *fx_sym_cache.syms * cap);
    memset(fx_sym_cache.syms + fx_sym_cache.cap, 0, sizeof *fx_sym_cache.syms * (cap - fx_sym_cache.cap));
    fx_sym_cache.cap = cap;
  }
  const pm_constant_t *c = pm_constant_pool_id_to_constant(&L.pool, id);
  sp_sym s = fx_sym_intern_n((const char *)c->start, c->length);
  fx_sym_cache.syms[id] = s + 1;
  return s;
}

static inline sp_sym fx_sym(pm_constant_id_t id) {
  if (id < fx_sym_cache.cap && fx_sym_cache.syms[id]) return fx_sym_cache.syms[id] - 1;
  return fx_sym_slow(id);
}

/* The Symbol of a name. Most names are the text of a Symbol itself
   (sp_sym_to_s), which never moves or goes: a cache keyed by that pointer
   answers them with no intern. Another text, such as a formatted one,
   takes the intern each time and stays out of the cache. */
static struct {
  const char *p;
  sp_sym s;
} fx_name_cache[1024];

static inline sp_sym fx_name_sym(const char *name) {
  size_t h = ((uintptr_t)name ^ (uintptr_t)name >> 10) & 1023;
  if (fx_name_cache[h].p == name) return fx_name_cache[h].s;
  sp_sym s = sp_sym_intern(name);
  if (sp_sym_to_s(s) == name) {
    fx_name_cache[h].p = name;
    fx_name_cache[h].s = s;
  }
  return s;
}

/* The write barrier of a frame whose slots are on the heap (FxEnv): the
   collector is generational, and an env that is old already must join the
   remembered set before a slot of it takes a young value. */
static void fx_frame_wb(const FxFrame *f) {
  if (f->heap) sp_gc_wb((void *)f);
  else if (f->env) sp_gc_wb(f->env);
}

/* The slot of a local variable. depth counts the block scopes between the
   reference and the scope that owns the variable. The caller can store
   into the slot, so the frame takes the write barrier. */
static sp_RbVal *fx_local(FxFrame *f, const pm_node_t *n, pm_constant_id_t name, uint32_t depth) {
  for (uint32_t d = 0; d < depth; d++)
    if (!(f = f->parent)) fx_unsupported(n, "local variable of an outer scope");
  fx_frame_wb(f);
  for (size_t i = 0; i < f->names->size; i++)
    if (f->names->ids[i] == name) return &f->locals[i];
  fx_unsupported(n, "local variable with no slot");
}

/* A capture can move the locals, and eval can supply a different binding.
   Check the slot name and take the address from the current frame. */
static inline sp_RbVal *fx_local_cached(FxFrame *f, const pm_node_t *n, pm_constant_id_t name, uint32_t depth, int write) {
  for (uint32_t d = 0; d < depth; d++)
    if (!(f = f->parent)) fx_unsupported(n, "local variable of an outer scope");
  uint32_t *slot = &fx_side(n)->local;
  size_t i = (size_t)*slot - 1;
  if (SP_UNLIKELY(i >= f->names->size || f->names->ids[i] != name)) {
    sp_RbVal *p = fx_local(f, n, name, 0);
    *slot = (uint32_t)(p - f->locals) + 1;
    return p;
  }
  if (write) fx_frame_wb(f);
  return &f->locals[i];
}

/* Declares the slots of a frame on the C stack, and sets the self and the
   lexical class of the scope. Three slots follow the locals: `it`, the
   anonymous *rest and the anonymous **kwrest. The slots are one root
   frame of the runtime (SP_GC_ROOT_FRAME): its header sits at the end of
   element 0, and the slots follow from element 1, so that one push roots
   them all. The heap copy of the frame (env) is a root too. The roots stay
   until the enclosing SP_GC_SAVE scope ends. */
_Static_assert(sizeof(sp_gc_frame_hdr) <= sizeof(sp_RbVal), "a frame header fits in one slot");
#define FX_FRAME(f, namelist, self_, cref_)                                     \
  size_t f##_n = (namelist)->size;                                                \
  sp_RbVal f##_buf[f##_n + 4];                                                    \
  sp_RbVal *f##_slots = &f##_buf[1];                                              \
  sp_gc_frame_hdr *f##_hdr = (sp_gc_frame_hdr *)((char *)f##_slots - sizeof(sp_gc_frame_hdr)); \
  f##_hdr->nv = (int)(f##_n + 3);                                                 \
  f##_hdr->np = 0;                                                                \
  for (size_t f##_i = 0; f##_i < f##_n + 3; f##_i++) f##_slots[f##_i] = sp_box_nil(); \
  SP_GC_ROOT_FRAME(*f##_hdr);                                                     \
  uint64_t f##_serial = ++L.serial;                                             \
  FxFrame f __attribute__((cleanup(fx_frame_exit))) = {                       \
    .locals = f##_slots, .names = (namelist), .self = (self_), .cref = (cref_),   \
    .it = &f##_slots[f##_n], .anon = &f##_slots[f##_n + 1], .serial = f##_serial, \
    .depth = fx_frame_enter(f##_serial), .fs = fx_fs() };                       \
  _sp_gc_root_push((void **)&f.env)

/* The frame stacks tell whether the home frame of a block is live. They
   are on the heap, so a check never reads the stack memory of a frame
   that has ended. */

static FxFrameStack *fx_fs_new(const void *fiber) {
  FxFrameStack *s = calloc(1, sizeof *s);
  s->fiber = fiber;
  return s;
}

/* The table slot of a fiber, in a table with open addressing. */
static int fx_fs_slot(const void *fiber) {
  int mask = L.fstacks_cap - 1, i = (int)(((uintptr_t)fiber >> 4) & (uintptr_t)mask);
  while (L.fstacks[i].fiber && L.fstacks[i].fiber != fiber) i = (i + 1) & mask;
  return i;
}

static void fx_fs_put(const void *fiber, FxFrameStack *s) {
  if (2 * (L.nfstacks + 1) > L.fstacks_cap) {
    int ocap = L.fstacks_cap;
    __typeof__(L.fstacks) old = L.fstacks;
    L.fstacks_cap = ocap ? ocap * 2 : 64;
    L.fstacks = calloc((size_t)L.fstacks_cap, sizeof *L.fstacks);
    for (int i = 0; i < ocap; i++)
      if (old[i].fiber) L.fstacks[fx_fs_slot(old[i].fiber)] = old[i];
    free(old);
  }
  int i = fx_fs_slot(fiber);
  if (!L.fstacks[i].fiber) L.nfstacks++;
  L.fstacks[i].fiber = fiber;
  L.fstacks[i].fs = s;
}

/* The frame stack of the running fiber. A fiber that Fluxpinel started got one
   in fx_fiber_body; any other is a root fiber (the main program, or a
   root that the scheduler adopted), whose frames are the main ones. */
static FxFrameStack *fx_fs(void) {
  const void *cur = sp_fiber_current;
  if (L.fs->fiber == cur) return L.fs;
  int i = L.fstacks_cap ? fx_fs_slot(cur) : 0;
  if (L.fstacks_cap && L.fstacks[i].fiber) {
    L.fs = L.fstacks[i].fs;
  } else {
    /* a fiber that Fluxpinel did not start: a thread of the kernel that
       calls into the walker. Its frames are its own, since two such
       threads interleave in the walker as the threads of the walker do. */
    L.fs = fx_fs_new(cur);
    fx_fs_put(cur, L.fs);
  }
  return L.fs;
}

static void fx_fs_init(void) {
  L.main_fs = L.fs = fx_fs_new(sp_fiber_current);
  fx_fs_put(sp_fiber_current, L.main_fs);
}

static int fx_frame_enter(uint64_t serial) {
  FxFrameStack *s = fx_fs();
  if (s->depth == s->cap) {
    s->cap = s->cap ? s->cap * 2 : (s == L.main_fs ? 256 : 32);
    s->serial = realloc(s->serial, sizeof *s->serial * (size_t)s->cap);
    s->tr = realloc(s->tr, sizeof *s->tr * (size_t)s->cap);
  }
  s->serial[s->depth] = serial;
  s->tr[s->depth] = (FxTrace){ 0 };   /* a top frame, until fx_frame_tag */
  return s->depth++;
}

/* What the backtrace says of the frame f (FxTrace). */
static void fx_frame_tag(FxFrame *f, int kind, const FxMethod *m, const char *cls, const pm_node_t *body,
                         int singleton, int levels) {
  FxTrace *t = &f->fs->tr[f->depth];
  t->kind = (uint8_t)kind;
  t->method = m;
  t->cls = cls;
  t->body = body;
  t->singleton = (uint8_t)singleton;
  t->levels = (uint8_t)levels;
  t->scope = (uint8_t)kind;
  f->bt_method = m;
  f->bt_cls = kind == FX_TR_TOP && levels ? "<top (required)>" : cls;
  f->bt_scope = (uint8_t)kind;
  f->bt_single = (uint8_t)singleton;
  f->bt_levels = 0;
}

/* The frame of a block that was written in the frame h. */
static void fx_frame_tag_block(FxFrame *f, const FxFrame *h, const pm_node_t *body) {
  const int lv = h->bt_levels < 255 ? h->bt_levels + 1 : 255;
  fx_frame_tag(f, FX_TR_BLOCK, h->bt_method, h->bt_cls, body, h->bt_single, lv);
  f->fs->tr[f->depth].scope = f->bt_scope = h->bt_scope;
  f->bt_levels = (uint8_t)lv;
}

/* The scope of a class body, or of a block in no method. A heap String. */
static const char *fx_bt_scope(const FxTrace *t) {
  /* (the name that the class statement has, which for C = A::B is C) */
  switch (t->scope) {
    case FX_TR_CLASS: return sp_sprintf("<class:%s>", t->cls);
    case FX_TR_MODULE: return sp_sprintf("<module:%s>", t->cls);
    case FX_TR_SCLASS: return sp_sprintf("singleton class");
    default: return sp_sprintf("%s", t->kind == FX_TR_BLOCK && t->cls ? t->cls : "<main>");
  }
}

/* The label of a frame in a backtrace, as CRuby writes it: "A#m", "A.m",
   "block in A#m", "block (2 levels) in A#m", "<class:A>", "<module:A>",
   "singleton class" and "<main>". A heap String. */
static const char *fx_bt_label(const FxTrace *t) {
  SP_GC_SAVE();
  const char *in;
  switch (t->kind) {
    case FX_TR_METHOD:
    case FX_TR_BLOCK:
      in = t->method ? sp_sprintf("%s%s%s", t->method->owner->name ? t->method->owner->name : "#<Class>",
                                  t->singleton ? "." : "#", sp_sym_to_s(t->method->name))
                     : fx_bt_scope(t);
      break;
    case FX_TR_CLASS:
    case FX_TR_MODULE:
    case FX_TR_SCLASS: in = fx_bt_scope(t); break;
    /* a builtin method: the class or module that owns it in CRuby */
    case FX_TR_BUILTIN:
      in = t->singleton ? sp_sprintf("%s.%s", fx_rs_sing_owner(t->cls, t->bname), t->bname)
                        : sp_sprintf("%s#%s", fx_rs_owner(t->cls, t->bname), t->bname);
      break;
    /* the top level of the main program, or of a file that a require or a
       load runs (levels, load.c) */
    default: in = sp_sprintf(t->kind == FX_TR_TOP && t->levels ? "<top (required)>" : "<main>");
  }
  if (t->kind != FX_TR_BLOCK) return in;
  SP_GC_ROOT_STR(in);
  return t->levels > 1 ? sp_sprintf("block (%d levels) in %s", t->levels, in) : sp_sprintf("block in %s", in);
}

/* A builtin method that the walker calls gets an entry of the frame stack,
   with no frame: the backtrace then has `Array#each` or `Kernel#Integer`
   where CRuby has it. cls is the builtin class of the receiver and name
   the method, two Strings that live on. The line is that of the call,
   which the entry below has. Answers the depth to give back at the return
   (fx_bt_builtin_exit); a raise leaves the entry to the landing.

   The fast path of the operators (fx_fast_call) makes no entry; a division
   by 0 leaves that path, so `Integer#/` is in the backtrace of its error.
   The frames that CRuby shows for the inside of a builtin method
   (`Array#each` under `Enumerable#sort_by`) are not there. */
static int fx_bt_builtin_enter(const char *cls, const char *name, int singleton) {
  int d = fx_frame_enter(++L.serial);
  FxFrameStack *s = fx_fs();
  FxTrace *t = &s->tr[d];
  t->kind = FX_TR_BUILTIN;
  t->cls = cls;
  t->bname = name;
  t->singleton = (uint8_t)singleton;
  t->at = d ? s->tr[d - 1].at : NULL;
  return d;
}

static void fx_bt_builtin_exit(int *d) {
  if (*d >= 0) fx_fs()->depth = *d;
}

/* The entry of a function of Kernel in a call with no receiver, or -1 for
   a name that is no private method of Kernel and for the names that read
   the frame of the call or that CRuby shows no frame for. */
static int fx_bt_kernel_enter(const char *name) {
  static const char *const skip[] = { "raise", "fail", "binding", "caller", "caller_locations", "block_given?",
                                      "iterator?", "__method__", "__callee__", "__dir__", "local_variables",
                                      "eval", "require", "require_relative", "load", "autoload", "autoload?",
                                      "global_variables", "exit!", NULL };
  if (!fx_kernel_private(name)) return -1;
  for (int i = 0; skip[i]; i++)
    if (!strcmp(name, skip[i])) return -1;
  return fx_bt_builtin_enter("Kernel", name, 0);
}

/* A top frame that has run no statement: it has no line, and a backtrace
   does not name it. The libraries of -r load in the frame of the main
   program before its first statement (fx_before_main of load.c), where
   CRuby has no frame of the main program. */
static int fx_bt_unstarted(const FxTrace *t) {
  return t->kind == FX_TR_TOP && !t->levels && !t->at && !t->body;
}

/* Whether a backtrace has the same text for two frames. */
static int fx_bt_same(const FxTrace *a, const FxTrace *b) {
  return a->at == b->at && a->body == b->body && a->kind == b->kind && a->scope == b->scope &&
         a->singleton == b->singleton && a->levels == b->levels && a->method == b->method && a->cls == b->cls &&
         a->bname == b->bname;
}

/* The backtrace of the frames of s below top, the innermost first, after
   the skip innermost ones: "file:line:in 'label'" for each, as CRuby
   writes a frame. */
static sp_StrArray *fx_bt_build(const FxFrameStack *s, int top, int skip) {
  SP_GC_SAVE();
  sp_StrArray *a = sp_StrArray_new();
  SP_GC_ROOT(a);
  enum { CACHE = 4 };
  struct { const FxTrace *frame; sp_int index; } made[CACHE] = {0};
  int next = 0;
  for (int d = top - 1 - skip; d >= 0; d--) {
    const FxTrace *t = &s->tr[d];
    if (fx_bt_unstarted(t)) continue;
    /* Recursion repeats frames. Keep the text in the rooted array. */
    int k = 0;
    while (k < CACHE && made[k].frame && !fx_bt_same(t, made[k].frame)) k++;
    if (k < CACHE && made[k].frame) {
      fx_strs_push(a, sp_str_dup(sp_StrArray_get(a, made[k].index)));
      continue;
    }
    SP_GC_SAVE();
    const pm_node_t *n = t->at ? t->at : t->body;
    const char *label = fx_bt_label(t);
    SP_GC_ROOT_STR(label);
    const char *text = n ? sp_sprintf("%s:%d:in '%s'", fx_source_of(n)->path, fx_line(n), label)
                         : sp_sprintf("%s:in '%s'", L.path, label);
    fx_strs_push(a, text);
    made[next].frame = t;
    made[next].index = a->len - 1;
    next = (next + 1) % CACHE;
  }
  return a;
}

/* The path and line of the innermost frame of s below top after the skip
   innermost ones, as fx_bt_build lists it: NULL when there is none. The
   line is -1 for a frame with no source node. */
static const char *fx_bt_site(const FxFrameStack *s, int top, int skip, int *line) {
  for (int d = top - 1 - skip; d >= 0; d--) {
    const FxTrace *t = &s->tr[d];
    if (fx_bt_unstarted(t)) continue;
    const pm_node_t *n = t->at ? t->at : t->body;
    *line = n ? fx_line(n) : -1;
    return n ? fx_source_of(n)->path : L.path;
  }
  return NULL;
}

/* Whether the innermost frame of s below top is the builtin method name,
   in either form (Kernel#warn, Kernel.warn) */
static int fx_bt_top_builtin(const FxFrameStack *s, int top, const char *name) {
  for (int d = top - 1; d >= 0; d--) {
    const FxTrace *t = &s->tr[d];
    if (fx_bt_unstarted(t)) continue;
    return t->kind == FX_TR_BUILTIN && t->bname && !strcmp(t->bname, name);
  }
  return 0;
}

/* At a landing (FX_TRY_LANDED): the backtrace of the frames that the
   raise unwound, read before the landing cuts them. It goes on the
   exception, when it has none yet (a raise of a caught exception keeps
   its own). The runtime raises by name with no object: fx_caught_obj
   makes the object later and takes the trace from L.bt. e is the object
   of the landed exception, or NULL for a raise by name. */
static void fx_bt_land(sp_Exception *e, const char *cls) {
  /* a raise by name that an inner landing raised again (fx_reraise): the
     trace of that landing has the frames that are cut by now */
  int keep = L.bt_keep && L.bt_keep == cls && !e && L.bt;
  L.bt_keep = NULL;
  if (keep) return;
  L.bt = NULL;
  L.bt_locs = sp_box_nil();
  L.bt_node = NULL;
  /* a frozen exception takes no trace, as in the code of spinel: the
     runtime raises a frozen exception that has one as a copy */
  if (e && (e->backtrace || sp_gc_is_frozen(e))) return;
  SP_GC_SAVE();
  if (e) { SP_GC_ROOT(e); }
  FxFrameStack *s = fx_fs();
  sp_StrArray *bt = fx_bt_build(s, s->depth, 0);
  SP_GC_ROOT(bt);
  sp_RbVal locs = fx_bt_frames(s);
  SP_GC_ROOT_RBVAL(locs);
  /* the node of the innermost frame, the first line of the trace, for the
     mark of a NameError (fx_mark_note) */
  const FxTrace *t = s->depth ? &s->tr[s->depth - 1] : NULL;
  const pm_node_t *n = t ? (t->at ? t->at : t->body) : NULL;
  if (e) {
    sp_Exception_set_backtrace(e, bt);
    sp_gc_wb(e);
    e->bt_locs = locs;
    e->has_bt_locs = 1;
    fx_mark_note(e, n);
  } else {
    L.bt = bt;
    L.bt_locs = locs;
    L.bt_node = n;
  }
}

/* The runtime holds signals for the whole process. One is held only while
   the main thread runs the methods of fx_bt_raise, and not while another
   fiber runs: fx_sig_release before a switch, fx_sig_hold after it. */
static void fx_sig_hold(FxFrameStack *s) {
  extern void sp_sig_hold_begin(void);   /* lib/sp_cold.c */
  s->sig_held = 1;
  sp_sig_hold_begin();
}

static int fx_sig_release(FxFrameStack *s) {
  extern void sp_sig_hold_end(void);
  extern volatile int sp_sig_hold;
  if (!s->sig_held) return 0;
  s->sig_held = 0;
  if (sp_sig_hold > 0) sp_sig_hold_end();   /* a fork inside the method clears the holds */
  return 1;
}

static void fx_sig_release_run(FxFrameStack *s) {
  extern void sp_sig_hold_end_run(void);
  extern volatile int sp_sig_hold;
  if (!s->sig_held) return;
  s->sig_held = 0;
  if (sp_sig_hold > 0) FX_UNLOCKED(sp_sig_hold_end_run());
}

/* A Fiber#raise into a method that yields is raised at the yield. The
   count of the fiber is given back once, also when the yield raises. */
static int fx_defer_release(FxFrameStack *s) {
  if (!s->deferred) return 0;
  s->deferred = 0;
  sp_fiber_undefer_inject();
  return 1;
}

static void fx_defer_hold(FxFrameStack *s) {
  s->deferred = 1;
  sp_fiber_defer_inject();
}

static void fx_bt_raise_end(FxFrameStack *s) {
  s->in_bt_raise = 0;
  fx_defer_release(s);
}

static void fx_exc_set_locs(sp_Exception *e, sp_RbVal locs) {
  sp_gc_wb(e);
  e->bt_locs = locs;
  e->has_bt_locs = 1;
}

/* A raise of the exception v, which has no backtrace, calls the
   set_backtrace of the program where the class has one, as CRuby does. The
   backtrace of the program, where the class has one, says whether v has
   none, and backtrace_locations are those of the raise, whatever the
   method does with the trace. The landing sets the trace of any other
   exception. */
static void fx_bt_raise(sp_RbVal v) {
  sp_Exception *e = (sp_Exception *)v.v.p;
  if (!fx_set_backtrace_seen || sp_gc_is_frozen(e) || fx_fs()->in_bt_raise) return;
  const FxClass *k = fx_lookup_class(v);
  FxMethod *m = fx_find_method(k, fx_name_sym("set_backtrace"));
  if (!m || m->kind == FX_M_BUILTIN) return;
  const sp_sym read = fx_name_sym("backtrace");
  FxMethod *g = fx_find_method(k, read);
  if (g && g->kind == FX_M_BUILTIN) g = NULL;
  if (!g && (e->backtrace || fx_undef_in(k, read, 0))) return;
  SP_GC_ROOT_RBVAL(v);
  FxFrameStack *s = fx_fs();
  const FxTrace *t = s->depth ? &s->tr[s->depth - 1] : NULL;
  fx_mark_note(e, t ? (t->at ? t->at : t->body) : NULL);
  sp_RbVal bt = sp_box_obj(fx_bt_build(s, s->depth, 0), SP_BUILTIN_STR_ARRAY);
  SP_GC_ROOT_RBVAL(bt);
  sp_RbVal locs = fx_bt_frames(s);
  SP_GC_ROOT_RBVAL(locs);
  const int depth = s->depth;
  volatile int told = 0;
  /* As CRuby does: a raise inside the methods calls none of them again, a
     Thread#raise or a kill from outside waits for their end, and so does a
     signal of the main thread */
  s->in_bt_raise = 1;
  fx_defer_hold(s);
  if (sp_Thread_current() == sp_Thread_main()) fx_sig_hold(s);
  /* an error in one of the methods is dropped, as in CRuby */
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    if (!g || fx_invoke(g, v, 0, NULL).tag == SP_TAG_NIL) {
      told = 1;
      fx_exc_set_locs(e, locs);
      fx_invoke(m, v, 1, &bt);
    }
    sp_exc_top--;
    fx_bt_raise_end(s);
  } else {
    FX_TRY_LANDED(depth);
    fx_bt_raise_end(s);
    if (sp_unwind_kind != SP_UNWIND_NONE) { fx_sig_release(s); sp_unwind_resume(); }
    /* a fiber or thread that kills itself is no error to drop */
    if (!strcmp(fx_caught().cls, "FiberKillSignal")) { fx_sig_release(s); fx_reraise(fx_caught()); }
  }
  /* (a set_backtrace of Strings, which super reaches, drops them) */
  if (told) fx_exc_set_locs(e, locs);
  if (L.ctl != FX_CTL_NONE) { fx_sig_release(s); return; }
  /* what waited is raised in the place of v */
  if (sp_fiber_inject_pending(sp_fiber_current) || sp_fiber_pending_interrupt(NULL)) {
    const int held = fx_sig_release(s);
    sp_fiber_fire_inject_at_check();
    if (held) FX_UNLOCKED(sp_sig_run_pending());
  } else {
    fx_sig_release_run(s);
    sp_fiber_fire_inject_at_check();
  }
}

/* A frame that ends pops its entry. A raise skips this cleanup; the
   rescue that lands cuts the stack back to its own depth. */
static void fx_frame_exit(FxFrame *f) {
  f->fs->depth = f->depth;
}

static int fx_frame_live(const FxBlock *b) {
  return b->depth < b->fs->depth && b->fs->serial[b->depth] == b->serial;
}

/* Whether the frame on the C stack of a heap frame f is live. */
static int fx_env_live(const FxFrame *f) {
  return f->depth < f->fs->depth && f->fs->serial[f->depth] == f->serial;
}

static void fx_env_scan(void *p) {
  FxEnv *e = (FxEnv *)p;
  for (size_t i = 0; i < e->nslots; i++) sp_mark_rbval(e->slots[i]);
  sp_mark_rbval(e->frame.self);
  if (e->frame.parent) sp_gc_mark(e->frame.parent);
  if (e->frame.block && e->frame.block->proc) sp_gc_mark(e->frame.block->proc);
}

static sp_RbVal fx_block_proc(const FxBlock *b);

/* The heap copy of the frame f, which a Proc keeps (FxEnv). The first
   call for a frame on the C stack copies its slots to the heap, and the
   frame runs on with the heap slots. The parent frames move too, since a
   block reads their locals, and so does the block of the frame, which
   yield calls: a block literal of the caller becomes a Proc. */
static FxFrame *fx_frame_heap(FxFrame *f) {
  if (f->heap) return f;
  if (f->env) return &f->env->frame;
  size_t n = f->names->size + (f->extra_slots ? 3 : 0);
  FxEnv *e = (FxEnv *)sp_gc_alloc(sizeof *e + sizeof(sp_RbVal) * n, NULL, fx_env_scan);
  memcpy(e->slots, f->locals, sizeof(sp_RbVal) * n);
  e->nslots = n;
  e->frame = *f;
  e->frame.locals = e->slots;
  e->frame.it = f->extra_slots ? &e->slots[n - 3] : NULL;
  e->frame.anon = f->extra_slots ? &e->slots[n - 2] : NULL;
  e->frame.heap = 1;
  e->frame.env = NULL;
  e->frame.parent = NULL;
  e->frame.block = NULL;
  e->stack = f;
  f->env = e;   /* the root of e */
  f->locals = e->slots;
  if (f->extra_slots) { f->it = e->frame.it; f->anon = e->frame.anon; }
  /* each can collect, and e can be old by the store */
  if (f->parent) {
    FxFrame *parent = fx_frame_heap(f->parent);
    sp_gc_wb(e);
    e->frame.parent = parent;
  }
  if (f->block) {
    const FxBlock *blk = f->block->proc ? f->block : &((FxProc *)fx_block_proc(f->block).v.p)->b;
    sp_gc_wb(e);
    e->frame.block = blk;
  }
  return &e->frame;
}

/* ---- methods ---- */

/* The class or singleton class that alias and undef modify in frame f: in
   instance_eval / instance_exec of an object (singleton_defs == 3), its
   singleton class (or class for nil/true/false), matching fx_define;
   otherwise f->definee or f->cref. */
static FxClass *fx_eval_method_target(const FxFrame *f, int *singleton) {
  if (f->singleton_defs == 3) {
    int own_class = f->self.tag == SP_TAG_NIL || f->self.tag == SP_TAG_BOOL;
    if (!own_class) {
      if (f->self.tag != SP_TAG_OBJ || !f->self.v.p || fx_str_interned(f->self))
        sp_raise_cls("TypeError", "can't define singleton");
      if (sp_poly_frozen(f->self)) fx_raise_frozen(f->self);
    }
    FxClass *sk = own_class ? fx_class_of(f->self) : fx_singleton_of(f->self, 1);
    if (!sk) sp_raise_cls("TypeError", "can't define singleton");
    if (sk->frozen) fx_raise_frozen(fx_class_box(sk));
    *singleton = 0;
    return sk;
  }
  *singleton = f->singleton_defs == 1 || f->singleton_defs == 4;
  FxClass *k = f->definee ? f->definee : f->cref;
  if (k->frozen) fx_raise_frozen(fx_class_box(k));
  return k;
}

/* Whether v takes no singleton method because it is frozen: for a def on it,
   class << v, define_singleton_method, and define_method in its singleton
   class. A Regexp and a String do take one: the runtime also calls each
   Regexp and the String of Symbol#to_s frozen, which CRuby does not. */
static int fx_singleton_frozen(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && !fx_is_regexp(v) && !fx_is_string(v) && sp_poly_frozen(v) &&
         sp_poly_truthy(fx_send(v, "frozen?", 0, NULL));
}

static void fx_define(FxFrame *f, const pm_def_node_t *def) {
  sp_sym name = fx_sym(def->name);
  if (def->receiver) {
    /* def self.m in a class body, and def Const.m (def IRB.conf) or
       def expr.m where the receiver is a class or a module: a method of
       its singleton. def obj.m: a method of the singleton class of the
       object (fx_singleton_of). */
    sp_RbVal rv = f->self;
    if (!PM_NODE_TYPE_P(def->receiver, PM_SELF_NODE)) {
      rv = fx_eval(f, def->receiver);
      if (L.ctl != FX_CTL_NONE) return;
    }
    FxClass *k = fx_class_value(rv);
    int single = k != NULL;
    if (rv.tag == SP_TAG_NIL || rv.tag == SP_TAG_BOOL) k = fx_class_of(rv);
    if (!single && fx_singleton_frozen(rv)) fx_raise_frozen(rv);
    if (!k) k = fx_singleton_of(rv, 1);
    if (!k) sp_raise_cls("TypeError", "can't define singleton");
    fx_redefines_compiled(k, single, name, &def->base, FX_OVER_ALL);
    FxMethod *sm = fx_method_new(FX_M_DEF, name, def, 0, k);
    sm->lexical = f->cref;
    sm->nest = fx_frame_nest(f);
    fx_define_method(k, sm, single);
    return;
  }
  /* in instance_eval of an object: a method of its singleton class. The
     singleton class of nil, true and false is their class, as in CRuby. */
  if (f->singleton_defs == 3) {
    int own_class = f->self.tag == SP_TAG_NIL || f->self.tag == SP_TAG_BOOL;
    FxClass *sk = own_class ? fx_class_of(f->self) : fx_singleton_of(f->self, 1);
    if (!sk) sp_raise_cls("TypeError", "can't define singleton");
    fx_redefines_compiled(sk, 0, name, &def->base, FX_OVER_ALL);
    FxMethod *sm = fx_method_new(FX_M_DEF, name, def, 0, sk);
    sm->lexical = f->cref;
    sm->nest = fx_frame_nest(f);
    fx_define_method(sk, sm, 0);
    return;
  }
  FxClass *k = f->definee ? f->definee : f->cref;
  /* in class << obj of a frozen object */
  sp_RbVal of;
  if (k->singleton && !k->attached && fx_singleton_owner(k, &of) && fx_singleton_frozen(of)) fx_raise_frozen(of);
  fx_redefines_compiled(k, f->singleton_defs == 1 || f->singleton_defs == 4, name, &def->base, FX_OVER_ALL);
  FxMethod *m = fx_method_new(FX_M_DEF, name, def, 0, k);
  m->lexical = f->cref;
  m->nest = fx_frame_nest(f);
  /* after module_function: a private instance method and a public copy
     for the module */
  if (f->singleton_defs == 2) {
    fx_define_vis(k, m, 0, FX_VIS_PRIVATE);
    fx_define_method(k, fx_method_copy(m, FX_VIS_PUBLIC), 1);
    return;
  }
  /* 1: inside class << self; 4: instance_eval of a class */
  fx_define_vis(k, m, f->singleton_defs == 1 || f->singleton_defs == 4, fx_scope_vis(f));
}

/* kws is "; required keyword: k" or "" (fx_required_keywords) */
static __attribute__((noreturn)) void fx_arity_error_kw(int argc, int nreq, int nopt, int rest, const char *kws) {
  if (rest)
    sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected %d+%s)", argc, nreq, kws));
  if (nopt)
    sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected %d..%d%s)", argc, nreq,
                                             nreq + nopt, kws));
  sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected %d%s)", argc, nreq, kws));
}

static __attribute__((noreturn)) void fx_arity_error(int argc, int nreq, int nopt, int rest) {
  fx_arity_error_kw(argc, nreq, nopt, rest, "");
}

/* The tail that CRuby adds to an arity error when the method has required
   keywords: all of them, given or not. */
static const char *fx_required_keywords(const pm_parameters_node_t *ps) {
  sp_String *s = sp_String_new("");
  SP_GC_ROOT(s);
  int n = 0;
  for (size_t i = 0; i < ps->keywords.size; i++) {
    const pm_node_t *p = ps->keywords.nodes[i];
    if (!PM_NODE_TYPE_P(p, PM_REQUIRED_KEYWORD_PARAMETER_NODE)) continue;
    sp_String_append(s, n++ ? ", " : "");
    sp_String_append(s, sp_sym_to_s(fx_sym(((const pm_required_keyword_parameter_node_t *)p)->name)));
  }
  if (!n) return "";
  return sp_sprintf("; required keyword%s: %s", n > 1 ? "s" : "", s->data);
}

static int fx_is_array_value(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id);
}

static sp_RbVal fx_to_ary_of(sp_RbVal v);

/* Binds one value to a required parameter or to a pattern `(a, *b, c)`.
   A pattern takes the elements of an Array; any other value is one element. */
static void fx_bind_target(FxFrame *f, const pm_node_t *p, sp_RbVal v) {
  if (PM_NODE_TYPE_P(p, PM_REQUIRED_PARAMETER_NODE)) {
    /* a repeated `_x` takes its argument, but the name reads the first one */
    if (PM_NODE_FLAG_P(p, PM_PARAMETER_FLAGS_REPEATED_PARAMETER)) return;
    *fx_local(f, p, ((const pm_required_parameter_node_t *)p)->name, 0) = v;
    return;
  }
  if (!PM_NODE_TYPE_P(p, PM_MULTI_TARGET_NODE)) fx_unsupported(p, "parameter pattern");
  SP_GC_ROOT_RBVAL(v);
  v = fx_to_ary_of(v);
  const pm_multi_target_node_t *mt = (const pm_multi_target_node_t *)p;
  sp_int len = fx_is_array_value(v) ? sp_poly_length(v) : 1;
  sp_int nl = (sp_int)mt->lefts.size, nr = (sp_int)mt->rights.size;
#define FX_ELT(i) (fx_is_array_value(v) ? sp_poly_arr_get(v, (i)) : (i) == 0 ? v : sp_box_nil())
  for (sp_int i = 0; i < nl; i++) fx_bind_target(f, mt->lefts.nodes[i], i < len ? FX_ELT(i) : sp_box_nil());
  sp_int rstart = len - nr > nl ? len - nr : nl;
  if (mt->rest && PM_NODE_TYPE_P(mt->rest, PM_SPLAT_NODE)) {
    const pm_node_t *e = ((const pm_splat_node_t *)mt->rest)->expression;
    if (e) {
      sp_PolyArray *a = sp_PolyArray_new();
      SP_GC_ROOT(a);
      for (sp_int i = nl; i < rstart; i++) sp_PolyArray_push(a, FX_ELT(i));
      fx_bind_target(f, e, sp_box_poly_array(a));
    }
  }
  for (sp_int i = 0; i < nr; i++)
    fx_bind_target(f, mt->rights.nodes[i], rstart + i < len ? FX_ELT(rstart + i) : sp_box_nil());
#undef FX_ELT
}

/* Simple parameters are visible to defaults. Destructuring (including
   calls to to_ary) runs only after all defaults have finished. */
static int fx_bind_requireds(FxFrame *f, const pm_node_list_t *list, int start, int argc,
                             sp_RbVal *argv, int patterns) {
  int pending = 0;
  for (size_t i = 0; i < list->size; i++) {
    const pm_node_t *p = list->nodes[i];
    if (PM_NODE_TYPE_P(p, PM_MULTI_TARGET_NODE) != patterns) {
      pending = 1;
      continue;
    }
    int at = start + (int)i;
    fx_bind_target(f, p, at < argc ? argv[at] : sp_box_nil());
    if (L.ctl != FX_CTL_NONE) break;
  }
  return pending;
}

static sp_RbVal fx_block_proc(const FxBlock *b);

/* ": a, :b" for an ArgumentError message. */
static const char *fx_key_list(sp_PolyArray *keys) {
  sp_String *s = sp_String_new("");
  SP_GC_ROOT(s);
  for (sp_int i = 0; i < keys->len; i++) {
    if (i) sp_String_append(s, ", ");
    sp_String_append(s, sp_poly_inspect(keys->data[i]));
  }
  return s->data;
}

/* A literal keyword value is visible to an earlier default through binding. */
static int fx_keyword_literal(const pm_node_t *n) {
  switch (PM_NODE_TYPE(n)) {
  case PM_NIL_NODE: case PM_TRUE_NODE: case PM_FALSE_NODE:
  case PM_INTEGER_NODE: case PM_FLOAT_NODE: case PM_RATIONAL_NODE: case PM_IMAGINARY_NODE:
  case PM_SYMBOL_NODE: case PM_REGULAR_EXPRESSION_NODE:
  case PM_SOURCE_LINE_NODE: case PM_SOURCE_ENCODING_NODE:
    return 1;
  case PM_STRING_NODE:
    return PM_NODE_FLAG_P(n, PM_STRING_FLAGS_FROZEN);
  default:
    return 0;
  }
}

/* Does an empty `**h` still give `**k` something of h: its class, that of a
   script, or its ivars? */
static int fx_kw_kept(sp_RbVal h) {
  return h.tag == SP_TAG_OBJ && h.v.p && (fx_hashsub_of(h) || sp_ivtbl_get(h.v.p));
}

/* Binds the keyword parameters from the Hash kw (nil for none): each
   keyword, then **rest. A missing required keyword and an unknown key
   raise ArgumentError, as CRuby does. */
static sp_PolyArray *fx_bind_keywords(FxFrame *f, const pm_parameters_node_t *ps, sp_RbVal kw) {
  sp_PolyPolyHash *h = kw.tag == SP_TAG_NIL ? NULL : sp_poly_as_poly_poly_hash(kw);
  SP_GC_ROOT(h);
  sp_PolyArray *missing = NULL, *used = NULL, *later = NULL;
  SP_GC_ROOT(missing);
  SP_GC_ROOT(used);
  SP_GC_ROOT(later);
  used = sp_PolyArray_new();
  later = sp_PolyArray_new();
  sp_int matched = 0;
  for (size_t i = 0; i < ps->keywords.size; i++) {
    const pm_node_t *p = ps->keywords.nodes[i];
    int req = PM_NODE_TYPE_P(p, PM_REQUIRED_KEYWORD_PARAMETER_NODE);
    pm_constant_id_t name = req ? ((const pm_required_keyword_parameter_node_t *)p)->name
                                : ((const pm_optional_keyword_parameter_node_t *)p)->name;
    sp_RbVal key = sp_box_sym(fx_sym(name));
    sp_int slot = sp_PolyPolyHash_find_slot(h, key);
    if (slot >= 0) {
      *fx_local(f, p, name, 0) = h->vals[slot];
      /* (`_: 1, _: 2, **r`: one key for two declarations; without **r CRuby counts it twice) */
      if (!ps->keyword_rest || *sp_sym_to_s((sp_sym)key.v.i) != '_' || !sp_PolyArray_include(used, key)) matched++;
      sp_PolyArray_push(used, key);
    } else if (req) {
      if (!missing) missing = sp_PolyArray_new();
      sp_PolyArray_push(missing, key);
    } else {
      const pm_node_t *value = ((const pm_optional_keyword_parameter_node_t *)p)->value;
      if (fx_keyword_literal(value)) {
        sp_RbVal v = fx_eval(f, value);
        *fx_local(f, p, name, 0) = v;
        sp_PolyArray_push(used, key);
      } else {
        sp_PolyArray_push(later, sp_box_int((sp_int)i));
      }
    }
  }
  if (missing)
    sp_raise_cls("ArgumentError", sp_sprintf("missing keyword%s: %s", missing->len > 1 ? "s" : "",
                                             fx_key_list(missing)));
  const int own = kw.tag != SP_TAG_NIL && fx_hashsub_of(kw) != NULL;   /* (`**h` of a class of the script: so is the rest) */
  int extra = h && matched < h->len;
  sp_PolyPolyHash *rest = !ps->keyword_rest && !extra ? NULL
                          : own ? sp_poly_as_poly_poly_hash(fx_bsub_copy(kw, 0)) : sp_PolyPolyHash_new();
  SP_GC_ROOT(rest);
  for (sp_int i = 0; own && rest && i < used->len; i++) sp_PolyPolyHash_delete(rest, used->data[i]);
  for (sp_int i = 0; !own && extra && i < SP_HLEN(h); i++) {
    sp_RbVal k = h->keys[h->order[i]];
    if (!sp_PolyArray_include(used, k)) sp_PolyPolyHash_set(rest, k, h->vals[h->order[i]]);
  }
  if (!own && h) sp_bivar_copy(kw, sp_box_obj(rest, SP_BUILTIN_POLY_POLY_HASH));   /* (as `**h` alone gave them) */
  const pm_node_t *kr = ps->keyword_rest;
  if (kr && PM_NODE_TYPE_P(kr, PM_KEYWORD_REST_PARAMETER_NODE)) {
    pm_constant_id_t rn = ((const pm_keyword_rest_parameter_node_t *)kr)->name;
    fx_frame_wb(f);
    *(rn ? fx_local(f, kr, rn, 0) : &f->anon[1]) = sp_box_obj(rest, SP_BUILTIN_POLY_POLY_HASH);
    return later;
  }
  if (kr && PM_NODE_TYPE_P(kr, PM_FORWARDING_PARAMETER_NODE)) {
    fx_frame_wb(f);
    f->anon[1] = sp_box_obj(rest, SP_BUILTIN_POLY_POLY_HASH);
    return later;
  }
  if (rest && rest->len) {
    sp_PolyArray *unknown = sp_PolyArray_new();
    SP_GC_ROOT(unknown);
    for (sp_int i = 0; i < rest->len; i++) sp_PolyArray_push(unknown, rest->keys[rest->order[i]]);
    sp_raise_cls("ArgumentError", sp_sprintf("unknown keyword%s: %s", unknown->len > 1 ? "s" : "",
                                             fx_key_list(unknown)));
  }
  return later;
}

/* The keywords of the call in L.kwhash when a flagged Hash of a splat gave
   them, else NULL. A call sets the two together, after its block argument. */
static const void *fx_flagged_kw;

/* Binds the arguments to the parameters: the required ones, the optional
   ones (a default is evaluated in the callee frame), *rest, the required
   ones after it and &block. With loose set (a block that is not a lambda),
   a missing argument is nil and an extra one is dropped. */
static void fx_bind_list(FxFrame *f, const pm_parameters_node_t *ps, int argc, sp_RbVal *argv, int loose, int r2k,
                         const FxBlock *call_blk) {
  const void *kwp = L.kwhash;
  const int kept = kwp && fx_flagged_kw == kwp;
  const void *none = L.kwnone;
  L.kwhash = L.kwnone = NULL;
  fx_flagged_kw = NULL;   /* (a later Hash can have the address) */
  if (!ps) {
    if (argc != 0 && !loose) fx_arity_error(argc, 0, 0, 0);
    return;
  }
  if (ps->requireds.size == (size_t)argc && !ps->optionals.size && !ps->rest && !ps->posts.size &&
      !ps->keywords.size && !ps->keyword_rest && !ps->block) {
    for (int i = 0; i < argc; i++) fx_bind_target(f, ps->requireds.nodes[i], argv[i]);
    return;
  }
  /* keyword parameters (and `...`) take the keyword Hash of the call, the
     last argument; a Hash literal in that place stays positional */
  const pm_node_t *kr = ps->keyword_rest;
  int fwd = kr && PM_NODE_TYPE_P(kr, PM_FORWARDING_PARAMETER_NODE);
  /* A default can capture the frame before the rest arguments are bound. */
  if (fwd || (ps->rest && PM_NODE_TYPE_P(ps->rest, PM_REST_PARAMETER_NODE) &&
              !((const pm_rest_parameter_node_t *)ps->rest)->name) ||
      (kr && PM_NODE_TYPE_P(kr, PM_KEYWORD_REST_PARAMETER_NODE) &&
       !((const pm_keyword_rest_parameter_node_t *)kr)->name))
    f->extra_slots = 1;
  int haskw = ps->keywords.size || fwd || (kr && PM_NODE_TYPE_P(kr, PM_KEYWORD_REST_PARAMETER_NODE));
  if (kr && PM_NODE_TYPE_P(kr, PM_NO_KEYWORDS_PARAMETER_NODE) && kwp && argc > 0 && argv[argc - 1].tag == SP_TAG_OBJ &&
      argv[argc - 1].v.p == kwp && !kept)   /* a flagged Hash of a splat stays positional */
    sp_raise_cls("ArgumentError", "no keywords accepted");
  sp_RbVal kw = sp_box_nil();
  SP_GC_ROOT_RBVAL(kw);
  if (haskw && argc > 0 && argv[argc - 1].tag == SP_TAG_OBJ && argv[argc - 1].v.p == kwp) kw = argv[--argc];
  else if (haskw && none) kw = sp_box_obj((void *)none, SP_BUILTIN_POLY_POLY_HASH);
  int npre = (int)ps->requireds.size, npost = (int)ps->posts.size, nopt = (int)ps->optionals.size;
  int rest = ps->rest != NULL || fwd;
  /* Splats and super treat empty anonymous slots as empty argument lists. */
  if (haskw && !ps->keywords.size && kw.tag == SP_TAG_NIL &&
      (fwd || !((const pm_keyword_rest_parameter_node_t *)kr)->name)) haskw = 0;
  if (!loose && (argc < npre + npost || (!rest && argc > npre + npost + nopt)))
    fx_arity_error_kw(argc, npre + npost, nopt, rest, fx_required_keywords(ps));
  /* a block drops the extra arguments from the end */
  if (loose && !rest && argc > npre + nopt + npost) argc = npre + nopt + npost;
  int pre_patterns = fx_bind_requireds(f, &ps->requireds, 0, argc, argv, 0);
  int ai = npre;
  int nfill = argc - npre - npost;
  int supplied = nfill < 0 ? 0 : nfill > nopt ? nopt : nfill;
  for (int i = 0; i < supplied; i++) {
    const pm_optional_parameter_node_t *p = (const pm_optional_parameter_node_t *)ps->optionals.nodes[i];
    *fx_local(f, (const pm_node_t *)p, p->name, 0) = argv[ai++];
  }
  int take_rest = fwd || (ps->rest && PM_NODE_TYPE_P(ps->rest, PM_REST_PARAMETER_NODE));
  if (!take_rest && ps->rest && !PM_NODE_TYPE_P(ps->rest, PM_IMPLICIT_REST_NODE))
    fx_unsupported(ps->rest, "rest parameter");
  if (take_rest && (ai < argc - npost || (ps->rest && ((const pm_rest_parameter_node_t *)ps->rest)->name))) {
    sp_PolyArray *a = sp_PolyArray_new_cap(argc - npost - ai);
    SP_GC_ROOT(a);
    /* a ruby2_keywords method takes the keywords of the call as a flagged Hash at the end */
    int flagkw = r2k && kwp && !npost && argc > 0 && argv[argc - 1].tag == SP_TAG_OBJ &&
                 argv[argc - 1].v.p == kwp && fx_is_hash(argv[argc - 1]);
    while (ai < argc - npost) {
      if (flagkw && ai == argc - 1) {
        sp_RbVal fl = fx_r2k_flag_copy(sp_poly_as_poly_poly_hash(argv[ai++]));
        sp_PolyArray_push(a, fl);
      } else {
        sp_PolyArray_push(a, argv[ai++]);
      }
    }
    pm_constant_id_t rn = ps->rest ? ((const pm_rest_parameter_node_t *)ps->rest)->name : 0;
    fx_frame_wb(f);
    *(rn ? fx_local(f, ps->rest, rn, 0) : &f->anon[0]) = sp_box_poly_array(a);
  }
  if (ai < argc - npost) ai = argc - npost;
  int post_patterns = fx_bind_requireds(f, &ps->posts, ai, argc, argv, 0);
  if (ps->block) {
    pm_constant_id_t bn = ((const pm_block_parameter_node_t *)ps->block)->name;
    if (bn) *fx_local(f, (const pm_node_t *)ps->block, bn, 0) = call_blk ? fx_block_proc(call_blk) : sp_box_nil();
  }
  /* Check the call and bind the supplied arguments before running defaults.
     A default can move the slots, so find the destination after fx_eval. */
  if (!haskw && supplied == nopt && !pre_patterns && !post_patterns) return;
  sp_PolyArray *later = haskw ? fx_bind_keywords(f, ps, kw) : NULL;
  SP_GC_ROOT(later);
  for (int i = supplied; i < nopt; i++) {
    const pm_optional_parameter_node_t *p = (const pm_optional_parameter_node_t *)ps->optionals.nodes[i];
    sp_RbVal v = fx_eval(f, p->value);
    if (L.ctl != FX_CTL_NONE) return;
    *fx_local(f, (const pm_node_t *)p, p->name, 0) = v;
  }
  /* by index: two parameters can have the name _ */
  for (sp_int i = 0; later && i < later->len; i++) {
    const pm_node_t *p = ps->keywords.nodes[later->data[i].v.i];
    const pm_optional_keyword_parameter_node_t *opt = (const pm_optional_keyword_parameter_node_t *)p;
    sp_RbVal v = fx_eval(f, opt->value);
    if (L.ctl != FX_CTL_NONE) return;
    *fx_local(f, p, opt->name, 0) = v;
  }
  if (pre_patterns) fx_bind_requireds(f, &ps->requireds, 0, argc, argv, 1);
  if (post_patterns && L.ctl == FX_CTL_NONE) fx_bind_requireds(f, &ps->posts, ai, argc, argv, 1);
}

static int fx_method_slots(const pm_constant_id_list_t *names, const pm_parameters_node_t *ps) {
  if (ps->optionals.size || ps->rest || ps->posts.size || ps->keywords.size || ps->keyword_rest || ps->block ||
      ps->requireds.size > names->size) return 0;
  for (size_t i = 0; i < ps->requireds.size; i++) {
    const pm_node_t *p = ps->requireds.nodes[i];
    if (!PM_NODE_TYPE_P(p, PM_REQUIRED_PARAMETER_NODE) || PM_NODE_FLAG_P(p, PM_PARAMETER_FLAGS_REPEATED_PARAMETER) ||
        names->ids[i] != ((const pm_required_parameter_node_t *)p)->name) return 0;
  }
  return 1;
}

static void fx_bind_params(FxFrame *f, const pm_parameters_node_t *ps, int argc, sp_RbVal *argv, int r2k) {
  if (ps && !r2k && !L.kwhash && ps->requireds.size == (size_t)argc) {
    uint8_t *slots = &fx_side((const pm_node_t *)ps)->param_slots;
    if (!*slots) *slots = fx_method_slots(f->names, ps) ? 1 : 2;
    if (*slots == 1) {
      fx_flagged_kw = NULL;
      for (int i = 0; i < argc; i++) f->locals[i] = argv[i];
      return;
    }
  }
  fx_bind_list(f, ps, argc, argv, 0, r2k, f->block);
}

/* The slot of the numbered parameter _i (1..9) of a block frame. */
static sp_RbVal *fx_numbered(FxFrame *f, const pm_node_t *n, int i) {
  char name[3] = { '_', (char)('0' + i), 0 };
  pm_constant_id_t id = pm_constant_pool_find(&L.pool, (const uint8_t *)name, 2);
  if (!id) fx_unsupported(n, "numbered parameter");
  return fx_local(f, n, id, 0);
}

/* A plain block can take its arguments in order when the parameter names
   match the first local slots. Destructuring and repeated names need binding. */
static int fx_block_slots(const FxFrame *f, const pm_parameters_node_t *ps, int argc) {
  if (ps->requireds.size != (size_t)argc || ps->optionals.size || ps->rest || ps->posts.size ||
      ps->keywords.size || ps->keyword_rest || ps->block || (size_t)argc > f->names->size) return 0;
  for (int i = 0; i < argc; i++) {
    const pm_node_t *p = ps->requireds.nodes[i];
    if (!PM_NODE_TYPE_P(p, PM_REQUIRED_PARAMETER_NODE) || PM_NODE_FLAG_P(p, PM_PARAMETER_FLAGS_REPEATED_PARAMETER) ||
        f->names->ids[i] != ((const pm_required_parameter_node_t *)p)->name) return 0;
  }
  return 1;
}

/* Binds the arguments of a block call. A block spreads one Array argument
   over two or more parameters. A lambda does so only when a method yields
   to it (`h.map(&l)`), not when Proc#call calls it (strict). */
static void fx_bind_block(FxFrame *f, const pm_node_t *params, int argc, sp_RbVal *argv, int lambda,
                            int strict, int r2k, const FxBlock *call_blk) {
  SP_GC_SAVE();
  if (!params) {
    if (lambda && argc != 0) fx_arity_error(argc, 0, 0, 0);
    return;
  }
  if (PM_NODE_TYPE_P(params, PM_IT_PARAMETERS_NODE)) {
    if (lambda && argc != 1) fx_arity_error(argc, 1, 0, 0);
    f->extra_slots = 1;
    *f->it = argc ? argv[0] : sp_box_nil();
    return;
  }
  int many;
  const pm_parameters_node_t *ps = NULL;
  if (PM_NODE_TYPE_P(params, PM_NUMBERED_PARAMETERS_NODE)) {
    many = ((const pm_numbered_parameters_node_t *)params)->maximum;
  } else {
    ps = ((const pm_block_parameters_node_t *)params)->parameters;
    if (!ps) {
      if (lambda && argc != 0) fx_arity_error(argc, 0, 0, 0);
      return;
    }
    if (!lambda && !r2k && !L.kwhash && fx_block_slots(f, ps, argc)) {
      fx_flagged_kw = NULL;
      for (int i = 0; i < argc; i++) f->locals[i] = argv[i];
      return;
    }
    int n = (int)(ps->requireds.size + ps->optionals.size + ps->posts.size);
    many = n >= 2 || (n >= 1 && ps->rest) ? 2 : n;
  }
  sp_RbVal one = argc == 1 ? argv[0] : sp_box_nil();
  SP_GC_ROOT_RBVAL(one);
  if (!lambda && argc == 1 && many >= 2 && fx_is_fx_object(one)) {
    one = fx_to_ary_of(one);
    if (L.ctl != FX_CTL_NONE) return;
    if (fx_is_array_value(one)) argv = &one;
  }
  int spread = !(lambda && strict) && argc == 1 && many >= 2 && fx_is_array_value(argv[0]);
  sp_int length = spread ? sp_poly_length(argv[0]) : 0;
  /* A loose block with only required parameters drops the tail. */
  if (spread && !lambda && ps && !ps->optionals.size && !ps->rest && !ps->posts.size &&
      !ps->keywords.size && !ps->keyword_rest && length > (sp_int)ps->requireds.size)
    length = (sp_int)ps->requireds.size;
  int len = (int)length;
  sp_RbVal elts[len ? len : 1];
  if (spread) {
    one = argv[0];   /* (rooted above: a root of this scope would take one of elts with it) */
    for (int i = 0; i < len; i++) {
      elts[i] = sp_poly_arr_get(one, i);
      _sp_gc_root_push((void **)((uintptr_t)&elts[i] | (uintptr_t)1));
    }
    argc = len;
    argv = elts;
  }
  if (ps) {
    fx_bind_list(f, ps, argc, argv, !lambda, r2k, call_blk);
    return;
  }
  if (lambda && argc != many) fx_arity_error(argc, many, 0, 0);
  for (int i = 0; i < many; i++) *fx_numbered(f, params, i + 1) = i < argc ? argv[i] : sp_box_nil();
}

static sp_RbVal fx_yield_at(const FxBlock *b, int argc, sp_RbVal *argv, int strict, const sp_RbVal *self,
                              FxClass *definee, int sdefs, const FxMethod *m, const FxBlock *mblk,
                              const FxEntry *at, unsigned gen);
static sp_RbVal fx_invoke_at(const FxMethod *m, const FxEntry *at, sp_RbVal self, int argc, sp_RbVal *argv,
                               const FxBlock *blk);

/* Whether the builtin entry m answers to_h of a Data as Enumerable's: the choice
   that its alias made, or else the one the class has now. */
static int fx_alias_data_enum_to_h(const FxMethod *m, sp_RbVal self, const char *name) {
  if (m->data_to_h) return m->data_to_h == FX_DATA_TO_H_ENUM;
  return fx_data_enum_to_h(self, name);
}

static sp_RbVal fx_invoke(const FxMethod *m, sp_RbVal self, int argc, sp_RbVal *argv) {
  return fx_invoke_at(m, NULL, self, argc, argv, NULL);
}

/* Object#<=> returns 0 for the same object or an equal one, else nil. */
static sp_RbVal fx_object_cmp(sp_RbVal self, int argc, sp_RbVal *argv) {
  if (argc != 1) fx_arity_error(argc, 1, 0, 0);
  int same = self.tag == argv[0].tag && self.cls_id == argv[0].cls_id && self.v.i == argv[0].v.i;
  return same || sp_poly_truthy(fx_send(self, "==", 1, argv)) ? sp_box_int(0) : sp_box_nil();
}

static sp_RbVal fx_invoke_b(const FxMethod *m, sp_RbVal self, int argc, sp_RbVal *argv, const FxBlock *blk) {
  return fx_invoke_at(m, NULL, self, argc, argv, blk);
}

static int fx_singleton_query(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (name[0] != 's') return 0;
  int methods = !strcmp(name, "singleton_methods");
  if (!methods && strcmp(name, "singleton_class")) return 0;
  if (argc > methods) fx_arity_error(argc, 0, methods, 0);
  return fx_singleton_core(r, name, argc, argv, NULL, out);
}

static int fx_eval_block(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                         sp_RbVal *out);

/* Calls the method m. at is the entry of the ancestors where a super found
   m, and NULL for a call: a super in m goes on after that entry
   (fx_find_super). */
static sp_RbVal fx_invoke_at(const FxMethod *m, const FxEntry *at, sp_RbVal self, int argc, sp_RbVal *argv,
                               const FxBlock *blk) {
  self = fx_bsub_unview(self);
  /* an accessor keeps the slot of its ivar in the method, which is heap
     memory that the callers see as const */
  if (m->kind == FX_M_READER) {
    if (argc != 0) fx_arity_error(argc, 0, 0, 0);
    return fx_ivar_get_c(self, m->ivar, (FxIvarCache *)&m->ic);
  }
  if (m->kind == FX_M_WRITER) {
    if (argc != 1) fx_arity_error(argc, 1, 0, 0);
    fx_ivar_set_c(self, m->ivar, argv[0], (FxIvarCache *)&m->ic);
    return argv[0];
  }
  if (m->kind == FX_M_FFI) return fx_ffi_invoke(m->ffi, self, argc, argv, blk);
  if (m->kind == FX_M_ENTRY) return fx_entry_invoke(m->entry, argc, argv);
  if (m->kind == FX_M_EXTM) return fx_extm_invoke(m, self, argc, argv, blk);
  if (m->kind == FX_M_BUILTIN) {
    /* as super does: an object of the program takes the defaults of
       Object, which do not call the hooks. An alias calls the builtin
       method of its original name. */
    const char *name = sp_sym_to_s(m->builtin != FX_NO_SYM ? m->builtin : m->name);
    sp_RbVal out;
    /* an alias of the builtin const_added runs no hook, and one of
       inherited and its kin does nothing, as the hook does */
    if (self.tag == SP_TAG_CLASS && (!strcmp(name, "const_added") || !strcmp(name, "singleton_method_added") ||
                                      fx_class_hook_name(fx_class_value(self), name))) {
      if (argc != 1) fx_arity_error(argc, 1, 0, 0);
      return sp_box_nil();
    }
    if (fx_singleton_query(self, name, argc, argv, &out)) return out;
    if (self.tag == SP_TAG_CLASS && fx_class_core(NULL, self, name, argc, argv, blk, &out)) return out;
    if ((!strcmp(name, "extend") || !strcmp(name, "define_singleton_method")) &&
        fx_singleton_core(self, name, argc, argv, blk, &out))
      return out;
    if (!strcmp(name, "tap") || !strcmp(name, "then") || !strcmp(name, "yield_self")) {
      if (argc) fx_arity_error(argc, 0, 0, 0);
      if (!blk && !strcmp(name, "tap")) sp_raise_cls("LocalJumpError", "no block given (yield)");
      if (fx_iter(self, name, argc, argv, blk, &out)) return out;
    }
    if (m->bound_mod == FX_BOUND_ENUM && fx_enum_core_of(self, name, argc, argv, blk, &out, 1)) return out;
    if ((!strcmp(name, "instance_eval") || !strcmp(name, "instance_exec")) &&
        fx_eval_block(self, name, argc, argv, blk, &out)) return out;
    if (m->bound_mod == FX_BOUND_CMP && argc == 1 && !strcmp(name, "==")) {
      fx_comparable_eq(self, argv[0], &out);
      return out;
    }
    if (!strcmp(name, "<=>") && fx_is_fx_object(self)) return fx_object_cmp(self, argc, argv);
    /* an alias of an operator of Comparable, from the <=> of the program */
    if (!m->bound_mod && argc == 1 && fx_is_fx_object(self) &&
        (!strcmp(name, "<") || !strcmp(name, "<=") || !strcmp(name, ">") || !strcmp(name, ">=") || !strcmp(name, "==")) &&
        fx_find_method(fx_lookup_class(self), sp_sym_intern("<=>")) && fx_comparable(name, self, argv[0], &out))
      return out;
    if (!strcmp(name, "hash") && fx_is_fx_object(self) && !fx_record_of(fx_class_of(self))) {
      if (argc) fx_arity_error(argc, 0, 0, 0);
      return sp_box_int(fx_identity_hash(self));
    }
    /* after the methods of a Struct, a method of Enumerable under an
       alias, over the each of the object */
    if (fx_is_fx_object(self) ? (!fx_alias_data_enum_to_h(m, self, name) && fx_record_core(self, name, argc, argv, blk, &out)) ||
                                    fx_enum_core(self, name, argc, argv, blk, &out) ||
                                    fx_object_core(self, name, argc, argv, &out)
                              : fx_builtin_call(self, name, argc, argv, blk, &out))
      return out;
    if (!strcmp(name, "to_enum") || !strcmp(name, "enum_for")) return fx_to_enum_b(self, argc, argv, blk);
    /* a function of Kernel (puts, format, ...) under an alias */
    const int no_blk = !blk || fx_kernel_drops_block(name);
    if (no_blk && fx_kernel(name, argc, argv, &out)) return out;
    /* require and load of a path, which need no call node */
    if (no_blk && (!strcmp(name, "require") || !strcmp(name, "load") || !strcmp(name, "require_relative"))) {
      /* require_relative reads from the file of the call that runs now */
      const FxFrameStack *fs = fx_fs();
      const pm_node_t *at = fs->depth > 0 ? fs->tr[fs->depth - 1].at : NULL;
      if ((at || strcmp(name, "require_relative")) && fx_load_call(at, self, 1, name, argc, argv, &out)) return out;
    }
    /* respond_to_missing? of Kernel, which a class under BasicObject has by
       define_method */
    if (!strcmp(name, "respond_to_missing?")) {
      if (argc != 2) fx_arity_error(argc, 2, 0, 0);
      return sp_box_bool(0);
    }
    fx_no_method_args(self, name, argc, argv, FX_MISS_METHOD);
  }
  /* the generation of the lookup that found m: fx_poll can run another
     thread, whose include or prepend is after that lookup */
  unsigned gen = fx_methods_gen;
  SP_GC_SAVE();
  fx_poll();
  sp_RbVal me = self;
  SP_GC_ROOT_RBVAL(me);
  if (m->kind == FX_M_PROC) {
    /* the body is a lambda: a strict arity, and a return ends the method */
    FxBlock b = ((FxProc *)m->proc)->b;
    b.lambda = 1;
    return fx_yield_at(&b, argc, argv, 1, &me, NULL, 0, m, blk, at, gen);
  }
  const pm_def_node_t *def = m->def;
  /* $~ is local to the method: the caller's registers come back on exit */
  sp_re_frame rf;
  int rx = fx_re_frame_enter(m, &rf);
  FX_FRAME(f, &def->locals, me, m->lexical ? m->lexical : m->owner);
  f.nest = m->nest;
  f.method = m;
  f.entry = at;
  f.gen = gen;
  f.block = blk;
  fx_frame_tag(&f, FX_TR_METHOD, m, NULL, (const pm_node_t *)def, me.tag == SP_TAG_CLASS, 0);
  fx_bind_params(&f, def->parameters, argc, argv, fx_r2k_used && fx_side((const pm_node_t *)def)->r2k);
  /* a default can return: no body then, and a :return event with no :call */
  const int bound = L.ctl == FX_CTL_NONE;
  const pm_node_t *body = bound ? def->body : NULL;
  sp_RbVal v = SP_UNLIKELY(fx_tp_on)
               ? fx_tp_eval(&f, (const pm_node_t *)def, body, bound ? FX_TP_CALL : 0, FX_TP_RETURN)
               : body ? fx_eval(&f, body) : sp_box_nil();
  if (L.ctl == FX_CTL_RETURN && L.ctl_target == &f) { v = L.ctl_val; L.ctl = FX_CTL_NONE; }
  if (rx) sp_re_frame_pop(&rf);
  return v;
}

/* ---- blocks ---- */

static void fx_block_parts(const pm_node_t *n, const pm_constant_id_list_t **locals, const pm_node_t **params,
                             const pm_node_t **body) {
  if (PM_NODE_TYPE_P(n, PM_LAMBDA_NODE)) {
    const pm_lambda_node_t *l = (const pm_lambda_node_t *)n;
    *locals = &l->locals, *params = l->parameters, *body = l->body;
  } else if (PM_NODE_TYPE_P(n, PM_POST_EXECUTION_NODE)) {
    /* END { }: a block with no parameter and no local of its own */
    static const pm_constant_id_list_t none;
    *locals = &none, *params = NULL, *body = (const pm_node_t *)((const pm_post_execution_node_t *)n)->statements;
  } else {
    const pm_block_node_t *b = (const pm_block_node_t *)n;
    *locals = &b->locals, *params = b->parameters, *body = b->body;
  }
}

static sp_RbVal fx_native_block_step(void *ctx, int argc, sp_RbVal *argv);

/* The self of the next call of the Proc p of compiled code: instance_exec,
   instance_eval and a body of define_method (lambda is 1) run a Proc with
   another self. The compiler marks a Proc that can take one (ie_cls), and
   the runtime binds it (sp_ie_bind). A Proc with no mark reads its self
   as compiled, and nothing tells whether it reads one, so the call
   raises: the answer on the old self is not that of CRuby. Compiled code
   reads the ivars of an object of the kernel only: no other self has
   them where it looks (an object or a class of the walker, a value of a
   builtin class). Such a self raises too, but for a Proc that reads no
   self (ie_cls -3). */
static void fx_native_block_bind(sp_Proc *p, sp_RbVal self, int lambda) {
  if (!p->ie_cls || (p->ie_cls != -3 && !fx_is_kernel_object(self)))
    sp_raise_cls("NotImplementedError", "a Proc of compiled code does not run with another self "
                                        "(instance_exec, instance_eval, define_method)");
  if (lambda) sp_ie_bind_lambda(p, self);
  else sp_ie_bind(p, self);
}

/* Calls a block with the arguments. A next ends the block call; a break
   ends the call that passed the block; a return ends the method that
   holds the block, or the lambda. strict is set for Proc#call. self
   replaces that of the home frame when it is set; the caller roots
   *self. definee, when it is set, replaces the def target of the home
   frame, with sdefs for its singleton_defs (the body of Class.new,
   class_eval and instance_eval); constants stay those of the home. m is
   set for the body of a method that define_method made: the block is the
   body, super starts from m at the entry at with the generation gen (as
   fx_invoke_at), and mblk is the block of the call. With no
   m, mblk is the block that Proc#call got: the block parameter of the
   block takes it (nil when there is none), and a yield in the body still
   goes to the block of the home. */
static sp_RbVal fx_yield_run(const FxBlock *b, int argc, sp_RbVal *argv, int strict, const sp_RbVal *self,
                               FxClass *definee, int sdefs, const FxMethod *m, const FxBlock *mblk,
                               const FxEntry *at, unsigned gen) {
  if (b->cfn) {
    if (self && b->cfn == fx_native_block_step) fx_native_block_bind((sp_Proc *)b->ctx, *self, m != NULL);
    return b->cfn(b->ctx, argc, argv);
  }
  if (!b->node) {
    if (argc < 1) sp_raise_cls("ArgumentError", "no receiver given");
    if (argc == 1) L.kwhash = NULL;
    sp_RbVal result;
    if (!mblk && !L.kwhash && fx_fast_call(argv[0], b->sym, argc - 1, argv + 1, &result)) return result;
    /* A Symbol block calls a public method. The receiver supplies the builtin backtrace frame. */
    return fx_send_v(argv[0], sp_sym_to_s(b->sym), argc - 1, argv + 1, mblk, 2, argv);
  }
  /* a home on the heap outlives its scope; one on the C stack does not */
  FxFrame *h = b->home;
  int live = fx_frame_live(b);
  if (!live && !h->heap) fx_gap("a call of a block whose scope has returned");
  SP_GC_SAVE();
  const pm_constant_id_list_t *locals;
  const pm_node_t *params, *body;
  fx_block_parts(b->node, &locals, &params, &body);
  fx_poll();
  /* END { }: its statements are in the scope of the statement itself, with
     no scope of their own */
  if (PM_NODE_TYPE_P(b->node, PM_POST_EXECUTION_NODE)) return body ? fx_eval(h, body) : sp_box_nil();
  FX_FRAME(bf, locals, self ? *self : h->self, h->cref);
  bf.nest = h->nest;
  bf.definee = definee ? definee : h->definee;
  bf.singleton_defs = definee ? sdefs : h->singleton_defs;
  bf.method = m ? m : h->method;
  bf.entry = m ? at : h->entry;
  bf.gen = m ? gen : h->gen;
  bf.vis_scope = definee || m;
  bf.parent = h;
  bf.block = h->block;
  bf.lambda = b->lambda;
  fx_frame_tag_block(&bf, h, b->node);
  fx_bind_block(&bf, params, argc, argv, b->lambda, strict, fx_r2k_used && b->node && fx_side(b->node)->r2k, mblk);
  sp_RbVal v = sp_box_nil();
  if (L.ctl == FX_CTL_NONE) {
    for (;;) {
      if (SP_UNLIKELY(fx_tp_on)) v = fx_tp_eval(&bf, b->node, body, m ? FX_TP_CALL : FX_TP_B_CALL, m ? FX_TP_RETURN : FX_TP_B_RETURN);
      else v = body ? fx_eval(&bf, body) : sp_box_nil();
      if (L.ctl != FX_CTL_REDO) break;
      L.ctl = FX_CTL_NONE;   /* the body again, with the same arguments */
    }
  }
  switch (L.ctl) {
  case FX_CTL_NEXT:
    L.ctl = FX_CTL_NONE;
    return L.ctl_val;
  case FX_CTL_BREAK:
    if (b->lambda) { L.ctl = FX_CTL_NONE; return L.ctl_val; }
    /* the call that a break leaves is in the home scope, and it runs:
       a block that a Proc keeps can run after its call has returned */
    if (!b->site || !live || b->fs != fx_fs() || b->fs->tr[b->depth].call != b->call) {
      L.ctl = FX_CTL_NONE;
      sp_raise_cls("LocalJumpError", "break from proc-closure");
    }
    L.ctl = FX_CTL_BREAK_BLOCK;
    L.ctl_target = b->site;
    return sp_box_nil();
  case FX_CTL_RETURN:
    if (L.ctl_target == &bf) { L.ctl = FX_CTL_NONE; return L.ctl_val; }
    return v;
  default:
    return v;
  }
}

/* $~ in a block is the registers of the scope it was written in: a block
   that a method with a frame of its own yields to runs in the registers of
   the frame it was made in, and leaves its matches there. */
static int fx_re_block_touches(const pm_node_t *n);
static sp_RbVal fx_yield_at(const FxBlock *b, int argc, sp_RbVal *argv, int strict, const sp_RbVal *self,
                              FxClass *definee, int sdefs, const FxMethod *m, const FxBlock *mblk,
                              const FxEntry *at, unsigned gen) {
  /* (a Symbol block, &:sym or Symbol#to_proc, has no node and no home of its
     own: its call runs in the registers of the method that calls it) */
  if ((!sp_re_frame_top && !b->re_home) || b->cfn || !b->node || !fx_re_block_touches(b->node)) return fx_yield_run(b, argc, argv, strict, self, definee, sdefs, m, mblk, at, gen);
  sp_re_frame lf;
  sp_re_lex_enter(&lf, b->re_home);
  sp_RbVal v = fx_yield_run(b, argc, argv, strict, self, definee, sdefs, m, mblk, at, gen);
  sp_re_frame_pop(&lf);   /* (kind 2 pushed nothing; kind 1 and 3 are on the chain) */
  return v;
}

static sp_RbVal fx_yield_in(const FxBlock *b, int argc, sp_RbVal *argv, int strict, const sp_RbVal *self,
                              FxClass *definee, int sdefs, const FxMethod *m, const FxBlock *mblk) {
  return fx_yield_at(b, argc, argv, strict, self, definee, sdefs, m, mblk, NULL, fx_methods_gen);
}

static sp_RbVal fx_yield_x(const FxBlock *b, int argc, sp_RbVal *argv, int strict) {
  return fx_yield_in(b, argc, argv, strict, NULL, NULL, 0, NULL, NULL);
}

/* Proc#call with a block: blk goes to the block parameter of b. */
static sp_RbVal fx_yield_xb(const FxBlock *b, int argc, sp_RbVal *argv, const FxBlock *blk) {
  return fx_yield_in(b, argc, argv, 1, NULL, NULL, 0, NULL, blk);
}

static sp_RbVal fx_yield(const FxBlock *b, int argc, sp_RbVal *argv) {
  return fx_yield_x(b, argc, argv, 0);
}

/* Calls a block with self and the definee replaced: a def in it defines a
   method of k. */
static sp_RbVal fx_yield_under(const FxBlock *b, sp_RbVal self, FxClass *k, int argc, sp_RbVal *argv) {
  SP_GC_ROOT_RBVAL(self);
  return fx_yield_in(b, argc, argv, 0, &self, k, 0, NULL, NULL);
}

/* instance_eval, class_eval and module_eval of a String: the code runs
   with r as self, under the frame of the call when it is known, where it
   reads and writes the locals of the caller as a block would (NULL for a
   call by send, which has no frame: then it sees none). A def in it goes
   where the block form puts one: an instance method of the class for
   class_eval, a singleton method of r for instance_eval, a class method
   when r is a class. Constants are those of the class for class_eval, and
   of the singleton class for instance_eval on a class, as CRuby reads them
   (fx_meta_scope). Answers 0 for another call. */
static int fx_eval_string_on(FxFrame *under, sp_RbVal r, const char *name, int argc, sp_RbVal *argv,
                             sp_RbVal *out) {
  int inst = !strcmp(name, "instance_eval");
  int mod = !strcmp(name, "class_eval") || !strcmp(name, "module_eval");
  FxClass *k = fx_class_value(r);
  if (!(inst || (mod && k)) || argc < 1 || argc > 3) return 0;
  const char *src = sp_poly_arg_str_chk(argv[0]);
  SP_GC_ROOT_STR(src);
  const char *path = argc >= 2 && argv[1].tag != SP_TAG_NIL ? sp_poly_arg_str_chk(argv[1]) : fx_eval_source_name(under);
  SP_GC_ROOT_STR(path);
  int line = argc == 3 && argv[2].tag != SP_TAG_NIL ? (int)sp_poly_arg_int_chk(argv[2]) : 1;
  FxFrame ctx;
  memset(&ctx, 0, sizeof ctx);
  ctx.self = r;
  ctx.vis = FX_VIS_PUBLIC;
  ctx.vis_scope = 1;   /* a def is public, whatever the caller's default */
  if (under) ctx.block = under->block;   /* the block of the method around the call: block_given? and yield */
  FxClass *around = under ? under->cref : L.object;
  if (mod) {
    ctx.cref = k;
    ctx.definee = k;
    /* class_eval of a singleton class: as the body of `class << A` */
    if (k->attached) {
      ctx.cref = fx_meta_scope(k->attached, around);
      ctx.definee = k->attached;
      ctx.singleton_defs = 1;
    }
  } else {
    ctx.cref = k ? k : fx_class_of(r);
    ctx.definee = ctx.cref;
    ctx.singleton_defs = k ? 4 : 3;
    if (k && k->attached) {
      ctx.definee = k->attached;
      ctx.singleton_defs = 1;
    } else if (k) {
      /* instance_eval of a class: the String runs in its singleton class,
         as the body of `class << A` does */
      ctx.cref = fx_meta_scope(k, around);
    }
  }
  /* the class of the String, then the scopes of the call, as in CRuby */
  ctx.nest = fx_nest(ctx.cref, under ? fx_frame_nest(under) : NULL);
  *out = fx_eval_in(under, &ctx, src, path, line, NULL);
  return 1;
}

/* Whether the program defines a method of the name sym on recv: on the
   class (from an extend) for a class, or on the object. */
static const FxMethod *fx_own_method(sp_RbVal recv, sp_sym sym) {
  FxClass *k = fx_class_value(recv);
  return k ? fx_find_smethod(k, sym) : fx_find_method(fx_lookup_class(recv), sym);
}

/* The same at a call node, with the frame of the call for the locals of
   the caller, unless the program defines a method of the name on the
   receiver. A send, __send__ or public_send of one of the names at the
   node is the same call. */
static int fx_eval_string_call(FxFrame *f, const pm_call_node_t *c, sp_RbVal recv, sp_sym sym, int argc, sp_RbVal *argv, sp_RbVal *out) {
  static struct { int ready; sp_sym inst, cls, mod, send, usend, psend; } s;
  if (SP_UNLIKELY(!s.ready)) {
    s.inst = sp_sym_intern("instance_eval");
    s.cls = sp_sym_intern("class_eval");
    s.mod = sp_sym_intern("module_eval");
    s.send = sp_sym_intern("send");
    s.usend = sp_sym_intern("__send__");
    s.psend = sp_sym_intern("public_send");
    s.ready = 1;
  }
  if (argc < 1) return 0;
  sp_sym via = sym;
  if (sym == s.send || sym == s.usend || sym == s.psend) {
    if (argc < 2 || !(argv[0].tag == SP_TAG_SYM || fx_is_string(argv[0]))) return 0;
    sym = fx_name_sym(fx_name_arg(argv[0]));
    argc--;
    argv++;
  }
  if (sym != s.inst && sym != s.cls && sym != s.mod) return 0;
  /* the program's own method of the name, or its own send, takes the call */
  if (via != sym && fx_own_method(recv, via)) return 0;
  const FxMethod *m = fx_own_method(recv, sym);
  if (m) {
    if (sym != s.inst || m->kind != FX_M_BUILTIN || m->builtin != FX_NO_SYM) return 0;
    /* A visibility entry still evaluates the string in the caller's frame. */
    if (m->vis != FX_VIS_PUBLIC && (via == s.psend ||
        (via == sym && c->receiver && !PM_NODE_TYPE_P(c->receiver, PM_SELF_NODE)))) return 0;
  }
  return fx_eval_string_on(f, recv, sp_sym_to_s(sym), argc, argv, out);
}

/* instance_eval and instance_exec with a block: self is r. A def in the
   block defines a singleton method of r: a class method for a class.
   class_eval, module_eval and their _exec kin: self is the class, and a
   def defines an instance method. The _exec forms pass their arguments,
   the others pass r. Answers 0 for any other call. */
static int fx_eval_block(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                           sp_RbVal *out) {
  int inst = !strcmp(name, "instance_eval") || !strcmp(name, "instance_exec");
  int mod = !strcmp(name, "class_eval") || !strcmp(name, "module_eval") || !strcmp(name, "class_exec") ||
            !strcmp(name, "module_exec");
  FxClass *k = fx_class_value(r);
  if (!(inst || (mod && k))) return 0;
  int exec = strstr(name, "_exec") != NULL;
  /* a String from a call that did not come through its node (send): with
     no locals of a caller */
  if (!exec && !blk && argc > 0 && fx_eval_string_on(NULL, r, name, argc, argv, out)) return 1;
  /* a String with a block, or more than a String, a file and a line */
  if (!exec && argc > 0) fx_arity_error(argc, blk ? 0 : 1, blk ? 0 : 2, 0);
  if (!blk && exec) sp_raise_cls("LocalJumpError", "no block given");
  if (!blk) sp_raise_cls("ArgumentError", "wrong number of arguments (given 0, expected 1..3)");
  SP_GC_SAVE();
  sp_RbVal self = r;
  SP_GC_ROOT_RBVAL(self);
  FxClass *definee = k ? k : fx_class_of(r);
  int sdefs = mod ? 0 : k ? 4 : 3;
  /* the singleton class of a class: a def in the block is a class method
     of that class, as in `class << self` */
  if (k && k->attached) {
    definee = k->attached;
    sdefs = 1;
  }
  L.kwnone = NULL;   /* (CRuby's instance_exec drops an empty `**h`) */
  *out = fx_yield_in(blk, exec ? argc : 1, exec ? argv : &self, 0, &self, definee, sdefs, NULL, NULL);
  return 1;
}

/* Calls a block as a compiled instance_eval or instance_exec of *r does:
   self is *r, and the definee is that of fx_eval_block (a def defines a
   singleton method of an object, and a class method of a class or a
   module). mod is set for a compiled class_eval, module_eval, class_exec
   or module_exec (sp_ie_bind_class): a def is then an instance method of
   the class. mblk goes to the block parameter of b. */
static sp_RbVal fx_yield_instance(const FxBlock *b, const sp_RbVal *r, int mod, int argc, sp_RbVal *argv,
                                  const FxBlock *mblk) {
  L.kwnone = NULL;   /* (CRuby's instance_exec drops an empty `**h`) */
  FxClass *k = fx_class_value(*r);
  FxClass *definee = k ? k : fx_class_of(*r);
  int sdefs = mod && k ? 0 : k ? 4 : 3;
  if (k && k->attached) {
    definee = k->attached;
    sdefs = 1;
  }
  return fx_yield_in(b, argc, argv, 0, r, definee, sdefs, NULL, mblk);
}

static sp_int fx_proc_fn(void *cap, sp_int argc, sp_int *args);

/* Any Proc: one of the walker, or one that compiled code made. */
static int fx_is_rt_proc(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_PROC && v.v.p;
}

/* A Proc of the walker (FxProc): its fn is fx_proc_fn and it is its own
   cap. A Proc that compiled code made has no FxBlock, and neither has a
   dup that the runtime made of a Proc of the walker (sp_proc_dup).
   fx_proc_in gives the Proc of the walker for those. */
static int fx_is_proc(sp_RbVal v) {
  return fx_is_rt_proc(v) && ((sp_Proc *)v.v.p)->fn == (void *)fx_proc_fn && ((sp_Proc *)v.v.p)->cap == v.v.p;
}

/* A block of native code as a block of the walker (ctx is its Proc of the
   runtime): native code calls a Proc of a script with a block, and the
   Proc yields to it or calls its block parameter. The arguments go to the
   Proc of the runtime as an Array, so their count has no limit, and the
   native code runs with the walker lock given up, as a method of the
   kernel does. */
static sp_RbVal fx_native_block_step(void *ctx, int argc, sp_RbVal *argv) {
  sp_Proc *blk = (sp_Proc *)ctx;
  SP_GC_ROOT(blk);
  /* what the last argument is, for the keyword parameters of the block
     (_sp_proc_kwpos): 2 keywords, 1 a positional argument */
  int kw = !argc ? 0 : fx_is_hash(argv[argc - 1]) && argv[argc - 1].v.p == L.kwhash ? 2 : 1;
  sp_RbVal none = sp_box_nil();   /* the empty `**h` of the call */
  if (L.kwnone && kw != 2) {
    none = sp_box_obj((void *)L.kwnone, SP_BUILTIN_POLY_POLY_HASH);
    kw = 3;
  }
  SP_GC_ROOT_RBVAL(none);
  L.kwnone = NULL;
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
  sp_RbVal r = sp_box_nil();
  FX_UNLOCKED_ROOT({ sp_proc_call_spread(blk, sp_box_poly_array(a), kw == 3 ? sp_kw_none_give(3, none) : kw); r = _sp_proc_poly_ret; },
                   SP_GC_ROOT_RBVAL(r));
  return r;
}

static void fx_proc_scan(void *p) {
  const FxBlock *b = &((FxProc *)p)->b;
  if (b->home && b->home->heap) sp_gc_mark(b->home);
  /* (and the $~ box of the frame it was written in, which outlives it) */
  if (b->re_home) sp_gc_mark(b->re_home);
  /* the Proc of a Method keeps the Method, the Proc of a block of native
     code keeps the Proc of the runtime, and the Proc of a with_index or
     slice callback keeps its context */
  if (b->cfn == fx_method_value_step || b->cfn == fx_curry_step || b->cfn == fx_compose_step ||
      b->cfn == fx_hash_proc_step || b->cfn == fx_native_block_step || b->cfn == fx_with_index_step ||
      b->cfn == fx_slice_step || b->cfn == fx_slice_collect_step)
    sp_gc_mark(b->ctx);
  /* a dup keeps its origin, by which the runtime compares two Procs */
  if (((FxProc *)p)->p.origin) sp_gc_mark(((FxProc *)p)->p.origin);
}

/* A dup of a Proc of Fluxpinel: a Proc of its own with the block of src.
   It has the origin of src, as a dup of the runtime has (sp_proc_dup), so
   Proc#== and the key of a Hash take the two for one, and equal? does
   not. */
static FxProc *fx_proc_dup(FxProc *src) {
  SP_GC_ROOT(src);
  FxProc *p = (FxProc *)sp_gc_alloc(sizeof *p, NULL, fx_proc_scan);
  *p = *src;
  p->p.cap = p;
  p->p.frozen = 0;
  p->p.origin = sp_proc_root(&src->p);
  p->b.proc = p;
  return p;
}

/* The call of a Proc from the runtime or from native code, under the walker
   lock: the call of Proc#call, with the keywords of the caller when its
   last argument is keywords (kw is 2, _sp_proc_kwpos) and with the block
   of the caller (blk, or NULL for none). A jump that the call leaves
   pending goes to *ctl. */
static sp_RbVal fx_proc_fn_call(FxProc *p, int argc, sp_RbVal *argv, int kw, sp_RbVal none, const FxBlock *blk,
                                const sp_RbVal *self, int mod, FxCtl *ctl) {
  L.kwhash = kw == 2 && argc > 0 && fx_is_hash(argv[argc - 1]) ? argv[argc - 1].v.p : NULL;
  L.kwnone = !self && fx_kw_kept(none) ? none.v.p : NULL;   /* (instance_exec gives a plain Hash, as in CRuby) */
  /* self: the receiver of a compiled instance_eval or instance_exec, or
     NULL */
  sp_RbVal r = self ? fx_yield_instance(&p->b, self, mod, argc, argv, blk) : fx_yield_xb(&p->b, argc, argv, blk);
  *ctl = L.ctl;
  L.ctl = FX_CTL_NONE;
  return r;
}

/* The fn of each Proc of Fluxpinel (cap is the Proc). The runtime and
   native code call a Proc through its fn (sp_proc_call): native code that
   gets a Proc of a script as a plain argument and calls it comes here. The
   arguments are in the boxed channel of the call (sp_proc_arg), and the
   answer goes back in it (sp_proc_ret_set), as the fn of a Proc that a
   host makes does. The caller holds the walker lock (a function of the
   runtime that walker code called) or does not (native code).

   The arguments past the slots of the channel are in the wide store of
   the call, and a call with more arguments than the slots copies them all
   to an Array. The block of the call (`pr.call(v) { }`, _sp_proc_blk) is
   the block of the Proc: a Proc of Fluxpinel gives its own block, and a
   block of native code becomes a block of C (fx_native_block_step).

   A break or a return of a Proc that is no lambda would leave the frames
   of the caller, and the call has no scope to land in: LocalJumpError.
   CRuby raises the same for the break, and for the return of a Proc whose
   method has ended. A block that a call passes has a scope (host.c). */
static sp_int fx_proc_fn(void *cap, sp_int argc, sp_int *args) {
  (void)args;
  SP_GC_SAVE();
  FxProc *p = (FxProc *)cap;
  SP_GC_ROOT(p);
  /* the self that a compiled instance_eval bound (sp_ie_bind): taken
     first, before anything enters another Proc */
  const int bound = sp_ie_rself_bound();
  /* (set when the binding is that of a compiled class_eval) */
  const int mod = sp_ie_class_take();
  sp_RbVal iself = sp_ie_rself(sp_box_nil());
  SP_GC_ROOT_RBVAL(iself);  const int kw = _sp_proc_kwpos;
  sp_RbVal none = kw == 4 ? _sp_proc_kwnone : sp_box_nil();
  SP_GC_ROOT_RBVAL(none);
  _sp_proc_kwpos = 0;
  /* the block of the call, which the next call of a Proc replaces */
  sp_Proc *nblk = _sp_proc_blk;
  _sp_proc_blk = NULL;
  SP_GC_ROOT(nblk);
  /* the channel of the arguments serves the next call of a Proc too. The
     collector marks the channel and the wide store, so the Array of a
     wide call fills from them. */
  sp_RbVal slots[SP_PROC_ARG_SLOTS], *argv = slots;
  sp_PolyArray *wide = NULL;
  SP_GC_ROOT(wide);
  const int n = (int)argc;
  if (n > SP_PROC_ARG_SLOTS) {
    wide = sp_PolyArray_new();
    for (int i = 0; i < n; i++) sp_PolyArray_push(wide, sp_proc_arg(i));
    argv = wide->data;
  } else {
    for (int i = 0; i < n; i++) {
      slots[i] = sp_proc_arg(i);
      _sp_gc_root_push((void **)((uintptr_t)&slots[i] | (uintptr_t)1));
    }
  }
  FxBlock cb = { .cfn = fx_native_block_step, .ctx = nblk, .lambda = nblk && nblk->lambda_p };
  /* the Proc of Fluxpinel is the cap: a dup that the runtime makes
     (sp_proc_dup) has the fn and the cap of its origin, and no block. The
     walker cannot hold that dup as a Proc, so the block is that of a dup
     of Fluxpinel: the block parameter of the Proc is then a Proc other
     than the origin, as in CRuby. */
  const FxBlock *blk = !nblk ? NULL : nblk->fn == (void *)fx_proc_fn ? &((FxProc *)nblk->cap)->b : &cb;
  FxProc *dup = NULL;
  SP_GC_ROOT(dup);
  if (nblk && nblk->fn == (void *)fx_proc_fn && nblk->cap != (void *)nblk) {
    dup = fx_proc_dup((FxProc *)nblk->cap);
    blk = &dup->b;
  }
  sp_RbVal r = sp_box_nil();
  SP_GC_ROOT_RBVAL(r);
  FxCtl ctl = FX_CTL_NONE;
  FX_HOOKED(r = fx_proc_fn_call(p, n, argv, kw, none, blk, bound ? &iself : NULL, mod, &ctl));
  if (ctl == FX_CTL_RETURN) sp_raise_cls("LocalJumpError", "unexpected return");
  if (ctl != FX_CTL_NONE) sp_raise_cls("LocalJumpError", "break from proc-closure");
  sp_proc_ret_set(r);
  return 0;
}

/* A Proc value for a block. A block that a Proc carries answers that Proc.
   The Proc can outlive the scope of the block, so its home frame moves to
   the heap. */
static sp_RbVal fx_block_proc(const FxBlock *b) {
  if (b->proc) return sp_box_obj(b->proc, SP_BUILTIN_PROC);
  /* Repeated captures of a literal through & compare equal but have
     distinct identities. Only the original block owns the caller's slot. */
  sp_RbVal *first = b->node && b->site == b ? b->ctx : NULL;
  if (first && first->tag == SP_TAG_OBJ)
    return sp_box_obj(fx_proc_dup((FxProc *)first->v.p), SP_BUILTIN_PROC);
  /* the env of a home on the C stack stays a root of that frame here */
  FxFrame *home = b->node && fx_frame_live(b) ? fx_frame_heap(b->home) : b->home;
  FxProc *p = (FxProc *)sp_gc_alloc(sizeof *p, NULL, fx_proc_scan);
  p->p.fn = (void *)fx_proc_fn;
  p->p.cap = p;
  p->p.lambda_p = b->lambda ? TRUE : FALSE;
  /* a compiled instance_eval hands its receiver to fx_proc_fn (sp_ie_bind) */
  p->p.ie_cls = -1;
  p->b = *b;
  p->b.home = home;
  p->b.proc = p;
  if (b->node) p->b.ctx = NULL;
  sp_RbVal v = sp_box_obj(p, SP_BUILTIN_PROC);
  if (first) *first = v;
  return v;
}

#ifdef FX_KERNEL
static sp_int fx_extm_block_fn(void *cap, sp_int argc, sp_int *args);
static FxProc *fx_extm_block_proc(void *cap);
#endif

/* The Proc of the walker for the Proc v, at the place that uses v as one
   (a method of Proc, `&v`, a body of define_method). A value that is no
   Proc comes back as it is. A Proc that compiled code made comes from a
   compiled method, also inside an Array or a Hash, so no boundary sees
   all of them.
   - A dup that the runtime made of a Proc of the walker: a dup of the
     walker with the same block.
   - The Proc that carried a block of the script into a compiled method
     (fx_extm_invoke_block): the Proc of that block.
   - Any other Proc: a Proc of the walker whose block calls it
     (fx_native_block_step). Each call here makes one of its own. */
static sp_RbVal fx_proc_in(sp_RbVal v) {
  if (!fx_is_rt_proc(v) || fx_is_proc(v)) return v;
  sp_Proc *p = (sp_Proc *)v.v.p;
  SP_GC_ROOT(p);
  if (p->fn == (void *)fx_proc_fn) return sp_box_obj(fx_proc_dup((FxProc *)p->cap), SP_BUILTIN_PROC);
#ifdef FX_KERNEL
  if (p->fn == (void *)fx_extm_block_fn) return sp_box_obj(fx_extm_block_proc(p->cap), SP_BUILTIN_PROC);
#endif
  FxBlock cb = { .cfn = fx_native_block_step, .ctx = p, .lambda = p->lambda_p ? 1 : 0 };
  sp_RbVal w = fx_block_proc(&cb);
  /* Proc#== of the runtime takes the two for one, as a dup and its origin */
  ((sp_Proc *)w.v.p)->origin = sp_proc_root(p);
  return w;
}

/* The block that a call passes: a block literal (into *lit), `&expr` or
   `&`. *holder roots the first capture of a literal or the Proc of
   `&expr`. Answers NULL for no block or a pending jump. */
static const FxBlock *fx_make_block(FxFrame *f, const pm_node_t *bn, FxBlock *lit, sp_RbVal *holder) {
  if (!bn) return NULL;
  if (PM_NODE_TYPE_P(bn, PM_BLOCK_NODE)) {
    *lit = (FxBlock){ .node = bn, .home = f, .serial = f->serial, .fs = f->fs, .depth = f->depth, .re_home = sp_re_home(), .site = lit,
                      .call = ++L.serial, .ctx = holder };
    /* the call of f with this block runs from here to fx_catch_break */
    f->fs->tr[f->depth].call = lit->call;
    return lit;
  }
  const pm_node_t *e = ((const pm_block_argument_node_t *)bn)->expression;
  if (!e) return f->block;   /* def m(&) ... n(&) */
  sp_RbVal v = fx_eval(f, e);
  if (L.ctl != FX_CTL_NONE) return NULL;
  *holder = v;
  if (v.tag == SP_TAG_NIL) return NULL;
  if (v.tag == SP_TAG_SYM) {
    *lit = (FxBlock){ .sym = (sp_sym)v.v.i, .lambda = 1 };
    return lit;
  }
  if (fx_is_rt_proc(v)) {
    *holder = v = fx_proc_in(v);
    return &((FxProc *)v.v.p)->b;
  }
  if (fx_is_method_value(v)) return fx_method_value_block(v);
  /* any other value: the Proc that its to_proc answers, as CRuby asks
     for it. A to_proc of the program is called; a value with none is a
     TypeError, as is a to_proc that answers no Proc. A Hash's to_proc
     is the lambda of fx_hash_core. */
  if (fx_find_hook(v, "to_proc") || fx_is_hash(v)) {
    sp_RbVal pv = fx_send(v, "to_proc", 0, NULL);
    if (L.ctl != FX_CTL_NONE) return NULL;
    pv = fx_proc_in(pv);
    if (!fx_is_proc(pv))
      sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Proc (%s#to_proc gives %s)", fx_class_of(v)->name,
                                           fx_class_of(v)->name, fx_class_of(pv)->name));
    *holder = pv;
    return &((FxProc *)pv.v.p)->b;
  }
  if (fx_rs_responds(v, "to_proc")) fx_unsupported(bn, "block argument that is not a Proc or a Symbol");
  sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Proc", fx_class_of(v)->name));
}

/* ---- calls ---- */

/* A keyword Hash of only `**h`, which passes nothing when it is empty. */
static int fx_kwsplat_only(const pm_node_t *a) {
  if (!PM_NODE_TYPE_P(a, PM_KEYWORD_HASH_NODE)) return 0;
  const pm_node_list_t *e = &((const pm_keyword_hash_node_t *)a)->elements;
  for (size_t i = 0; i < e->size; i++)
    if (!PM_NODE_TYPE_P(e->nodes[i], PM_ASSOC_SPLAT_NODE)) return 0;
  return 1;
}

/* Whether the count of the arguments is known at run time only: a splat,
   `...`, or a keyword Hash of only `**h`. */
static int fx_args_dynamic(const pm_arguments_node_t *args) {
  if (!args) return 0;
  for (size_t i = 0; i < args->arguments.size; i++) {
    const pm_node_t *a = args->arguments.nodes[i];
    if (PM_NODE_TYPE_P(a, PM_SPLAT_NODE) || PM_NODE_TYPE_P(a, PM_FORWARDING_ARGUMENTS_NODE) || fx_kwsplat_only(a))
      return 1;
  }
  return 0;
}

static int fx_has_forwarding(const pm_arguments_node_t *args) {
  for (size_t i = 0; args && i < args->arguments.size; i++)
    if (PM_NODE_TYPE_P(args->arguments.nodes[i], PM_FORWARDING_ARGUMENTS_NODE)) return 1;
  return 0;
}

/* The argument count of a call site that needs a fixed count. */
static int fx_argc(const pm_arguments_node_t *args) {
  if (!args) return 0;
  if (fx_args_dynamic(args)) fx_unsupported((const pm_node_t *)args, "argument kind");
  return (int)args->arguments.size;
}

/* The frame of the method (or the program) that holds frame f. */
static FxFrame *fx_method_frame(FxFrame *f) {
  while (f->parent) f = f->parent;
  return f;
}

/* The number of a flip-flop in its source, which is its bit in FxFrame.flips. */
typedef struct { const pm_node_t *want; int n, found; } FxFlipScan;
static bool fx_flip_scan(const pm_node_t *n, void *data) {
  FxFlipScan *s = (FxFlipScan *)data;
  if (PM_NODE_TYPE_P(n, PM_FLIP_FLOP_NODE)) {
    if (n == s->want) s->found = s->n;
    s->n++;
  }
  return s->found < 0;
}
static uint64_t fx_flip_bit(const pm_node_t *n) {
  static struct { const pm_node_t *n; int bit; } cache[64];
  const size_t h = ((uintptr_t)n >> 4) % 64;
  if (cache[h].n != n) {
    FxFlipScan s = { n, 0, -1 };
    pm_visit_node(fx_source_of(n)->root, fx_flip_scan, &s);
    if (s.found >= 64) sp_raise_cls("NotImplementedError", "more than 64 flip-flops in a file");
    cache[h].n = n;
    cache[h].bit = s.found;
  }
  return (uint64_t)1 << cache[h].bit;
}

/* Whether an end of a flip-flop is true. CRuby compares an Integer literal with $., the number of the last line read,
   which a read of an IO does not set here. */
static int fx_flip_end(FxFrame *f, const pm_node_t *n) {
  if (!n) return 0;
  if (PM_NODE_TYPE_P(n, PM_INTEGER_NODE)) fx_unsupported(n, "Integer literal as an end of a flip-flop");
  return sp_poly_truthy(fx_eval(f, n));
}

/* a..b as a condition: false until a is true, then true up to the time that b is. With .., b is asked at once when a
   turns it on; with ..., from the next time. The state is that of the call of the method, as in CRuby. */
static sp_RbVal fx_flip_flop(FxFrame *f, const pm_flip_flop_node_t *n) {
  const uint64_t bit = fx_flip_bit((const pm_node_t *)n);
  FxFrame *m = f;
  while (m->parent && !m->eval_top) m = m->parent;
#define FX_FLIPS() (m->env ? &m->env->frame.flips : &m->flips)
  if (!(*FX_FLIPS() & bit)) {
    const int on = fx_flip_end(f, n->left);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    if (!on) return sp_box_bool(0);
    *FX_FLIPS() |= bit;
    if (PM_NODE_FLAG_P((const pm_node_t *)n, PM_RANGE_FLAGS_EXCLUDE_END)) return sp_box_bool(1);
  }
  const int off = fx_flip_end(f, n->right);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  if (off) *FX_FLIPS() &= ~bit;
#undef FX_FLIPS
  return sp_box_bool(1);
}


/* Pushes the elements of a splat: an Array spreads, nil passes nothing
   and any other value passes itself. */
static void fx_spread(sp_PolyArray *out, sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return;
  SP_GC_ROOT_RBVAL(v);
  /* a value that is not an Array spreads its to_a, as CRuby's splat does;
     a value with no to_a is one element */
  if (!fx_is_array_value(v)) {
    /* the builtin kinds that have to_a, which respond_to? may not see */
    int seq = v.tag == SP_TAG_OBJ && v.v.p &&
              (v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_FLOAT_RANGE || v.cls_id == SP_BUILTIN_STR_RANGE ||
               v.cls_id == SP_BUILTIN_ENUMERATOR || sp_poly_is_hash_kind(v.cls_id));
    if (!seq && !sp_poly_truthy(fx_respond_to(v, sp_box_sym(sp_sym_intern("to_a")), sp_box_bool(1)))) {
      sp_PolyArray_push(out, v);
      return;
    }
    sp_RbVal a = fx_send(v, "to_a", 0, NULL);
    /* nil declines conversion. The operand itself is the single element. */
    if (a.tag == SP_TAG_NIL) {
      sp_PolyArray_push(out, v);
      return;
    }
    if (!fx_is_array_value(a)) {
      const char *c = sp_poly_class_name(v);
      sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Array (%s#to_a gives %s)", c, c,
                                           sp_poly_class_name(a)));
    }
    v = a;
  }
  for (sp_int i = 0; i < sp_poly_length(v); i++) sp_PolyArray_push(out, sp_poly_arr_get(v, i));
}

/* A sole short Array splat fits in the caller's argument slots. Copy the
   elements before evaluating &block, which can change the Array. */
#define FX_SPLAT_MAX 8
static int fx_args_spread(FxFrame *f, const pm_arguments_node_t *args, sp_PolyArray **heap,
                          sp_RbVal *slots, int *argc, const void **kw) {
  int single = args->arguments.size == 1 && PM_NODE_TYPE_P(args->arguments.nodes[0], PM_SPLAT_NODE);
  sp_PolyArray *out = single ? NULL : (*heap = sp_PolyArray_new());
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  int last_splat = 0;   /* the last element of out came from a splat */
  sp_RbVal none = sp_box_nil();   /* the empty `**h` */
  SP_GC_ROOT_RBVAL(none);
  for (size_t i = 0; i < args->arguments.size; i++) {
    const pm_node_t *a = args->arguments.nodes[i];
    *kw = NULL;
    if (!PM_NODE_TYPE_P(a, PM_SPLAT_NODE)) last_splat = 0;
    if (PM_NODE_TYPE_P(a, PM_SPLAT_NODE)) {
      const pm_node_t *e = ((const pm_splat_node_t *)a)->expression;
      v = e ? fx_eval(f, e) : fx_method_frame(f)->anon[0];
      if (L.ctl != FX_CTL_NONE) return 0;
      if (!out) {
        if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_POLY_ARRAY && v.v.p) {
          const sp_PolyArray *array = (const sp_PolyArray *)v.v.p;
          if (array->len <= FX_SPLAT_MAX && !(fx_r2k_used && array->len && fx_r2k_flagged(array->data[array->len - 1]))) {
            for (sp_int j = 0; j < array->len; j++) slots[j] = array->data[j];
            *argc = (int)array->len;
            fx_flagged_kw = L.kwnone = NULL;
            return 1;
          }
        }
        out = *heap = sp_PolyArray_new();
      }
      sp_int before = out->len;
      fx_spread(out, v);
      if (out->len > before) last_splat = 1;
    } else if (PM_NODE_TYPE_P(a, PM_FORWARDING_ARGUMENTS_NODE)) {
      FxFrame *mf = fx_method_frame(f);
      fx_spread(out, mf->anon[0]);
      v = mf->anon[1];
      if (v.tag != SP_TAG_NIL && sp_poly_length(v) > 0) {
        sp_PolyArray_push(out, v);
        *kw = v.v.p;
      } else {
        none = v;
      }
    } else {
      v = fx_eval(f, a);
      if (L.ctl != FX_CTL_NONE) return 0;
      if (fx_kwsplat_only(a) && sp_poly_length(v) == 0) {
        none = v;
        continue;
      }
      sp_PolyArray_push(out, v);
      if (PM_NODE_TYPE_P(a, PM_KEYWORD_HASH_NODE)) *kw = v.v.p;
    }
  }
  fx_flagged_kw = NULL;
  /* a flagged Hash at the end of the splats that end the arguments (a
     trailing empty splat adds nothing) is the keywords of the call */
  if (fx_r2k_used && last_splat && out->len > 0 && fx_r2k_flagged(out->data[out->len - 1])) {
    sp_RbVal kv = fx_hash_box(fx_hash_dup(sp_poly_as_poly_poly_hash(out->data[out->len - 1])));
    if (sp_poly_length(kv) == 0) {
      out->len--;
    } else {
      out->data[out->len - 1] = kv;
      sp_gc_wb(out);
      *kw = kv.v.p;
      fx_flagged_kw = kv.v.p;
    }
  }
  L.kwnone = NULL;
  if (fx_kw_kept(none)) {
    sp_PolyArray_push(out, none);
    L.kwnone = none.v.p;
  }
  return 1;
}

/* Declares argc and argv for a call site and evaluates the arguments: into
   a C array for fixed counts and short splats, else a rooted Array. kw is the
   keyword Hash of the call, or NULL. dyn is fx_args_dynamic(args), which a
   call node keeps in its record. */
#define FX_ARGS(f, args, argc, argv, kw, ok) FX_ARGS_DYN(f, args, fx_args_dynamic(args), argc, argv, kw, ok)
#define FX_ARGS_DYN(f, args, dyn, argc, argv, kw, ok)                                    \
  int argc = (dyn) ? -1 : (args) ? (int)(args)->arguments.size : 0;                        \
  sp_RbVal argc##_vla[argc < 0 ? FX_SPLAT_MAX : argc > 0 ? argc : 1];                      \
  sp_RbVal *argv = argc##_vla;                                                             \
  sp_PolyArray *argc##_spread = NULL;                                                      \
  SP_GC_ROOT(argc##_spread);                                                               \
  const void *kw = NULL, *kw##_none = NULL;                                                \
  int ok;                                                                                  \
  if (argc >= 0) {                                                                         \
    ok = fx_args(f, args, argc, argv);                                                   \
    if (ok && argc > 0 && PM_NODE_TYPE_P((args)->arguments.nodes[argc - 1], PM_KEYWORD_HASH_NODE)) \
      kw = argv[argc - 1].v.p;                                                             \
  } else {                                                                                 \
    ok = fx_args_spread(f, args, &argc##_spread, argv, &argc, &kw);                         \
    if (ok) kw##_none = L.kwnone;                                                          \
    L.kwnone = NULL;                                                                       \
    if (argc##_spread) {                                                                   \
      argc = (int)argc##_spread->len - (kw##_none != NULL);                                \
      argv = argc##_spread->data;                                                          \
    } else if (ok) {                                                                       \
      for (int i = 0; i < argc; i++)                                                       \
        _sp_gc_root_push((void **)((uintptr_t)&argv[i] | (uintptr_t)1));                     \
    }                                                                                      \
  }                                                                                        \
  const void *const kw##_flagged __attribute__((unused)) = argc##_spread && kw && fx_flagged_kw == kw ? kw : NULL;

/* Roots argv[0..argc) and evaluates the arguments into it. Answers 0 when
   a jump is pending. The roots stay until the caller's SP_GC_SAVE ends. */
static int fx_args(FxFrame *f, const pm_arguments_node_t *args, int argc, sp_RbVal *argv) {
  for (int i = 0; i < argc; i++) {
    argv[i] = sp_box_nil();
    _sp_gc_root_push((void **)((uintptr_t)&argv[i] | (uintptr_t)1));
  }
  for (int i = 0; i < argc; i++) {
    argv[i] = fx_eval(f, args->arguments.nodes[i]);
    if (L.ctl != FX_CTL_NONE) return 0;
  }
  return 1;
}

/* A call that passed the block lit ends here when the block breaks. The
   frame f is back in the call that ran before (outer, read before the
   block was made): a break of a copy of the block (a Proc) is
   LocalJumpError from here. */
static sp_RbVal fx_catch_break(const FxFrame *f, uint64_t outer, const FxBlock *lit, sp_RbVal v) {
  f->fs->tr[f->depth].call = outer;
  if (L.ctl == FX_CTL_BREAK_BLOCK && L.ctl_target == lit) {
    L.ctl = FX_CTL_NONE;
    return L.ctl_val;
  }
  return v;
}

static int fx_vis_denied(const FxMethod *m, int check, const sp_RbVal *caller);   /* builtin.c */

/* Whether m is block_given? of Kernel, given to a class by define_method. */
static int fx_is_block_given(const FxMethod *m, int argc) {
  static sp_sym name = -1;
  if (name < 0) name = sp_sym_intern("block_given?");
  return m->kind == FX_M_BUILTIN && argc == 0 && m->builtin == name;
}

/* A call on an object of the program, with the method that the cache cc
   of the call node keeps for the class of the object. The object is recv,
   or self for a call with no receiver. For such an object, fx_call_self
   and fx_send_v also look up the method first, so the cache changes no
   order. Answers 0 for any other value, for no method and for a method
   that the visibility denies: the general path then takes the call. */
static int fx_call_cached(FxFrame *f, const pm_call_node_t *c, FxCallCache *cc, sp_sym sym, sp_RbVal recv,
                          int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  sp_RbVal r = c->receiver ? recv : f->self;
  if (!fx_is_fx_object(r)) return 0;
  /* the cache is keyed by the class: an object with a singleton class
     takes the general path, which asks that class first */
  if (fx_singletons && fx_singleton_of(r, 0)) return 0;
  if (cc->cls_id != r.cls_id || cc->gen != fx_methods_gen) {
    cc->m = fx_find_method(fx_class_by_id(r.cls_id), sym);
    cc->cls_id = r.cls_id;
    cc->gen = fx_methods_gen;
  }
  const FxMethod *m = cc->m;
  if (!m) return 0;
  /* a receiver other than `self.` sees the public methods, and the
     protected ones of a class of self */
  if (c->receiver && fx_vis_denied(m, !PM_NODE_TYPE_P(c->receiver, PM_SELF_NODE), &f->self)) return 0;
  if (!c->receiver && fx_is_block_given(m, argc)) { *out = sp_box_bool(f->block != NULL); return 1; }
  *out = fx_invoke_b(m, r, argc, argv, blk);
  return 1;
}

/* The name of the source of an eval with no file of its own: "(eval at
   FILE:LINE)" of the call under evaluation in the frame f, as CRuby names
   it; "(eval)" for a frame with no call yet. */
static const char *fx_eval_source_name(const FxFrame *f) {
  if (!f) return fx_eval_source_name_top();
  const pm_node_t *at = f->fs->tr[f->depth].at;
  if (!at) return SPL("(eval)");
  return sp_sprintf("(eval at %s:%d)", fx_source_of(at)->path, fx_line(at));
}

/* The same for a call with no frame of its own at hand (Binding#eval): the
   call under evaluation at the top of the frame stack. */
static const char *fx_eval_source_name_top(void) {
  FxFrameStack *s = fx_fs();
  const pm_node_t *at = s->depth > 0 ? s->tr[s->depth - 1].at : NULL;
  if (!at) return SPL("(eval)");
  return sp_sprintf("(eval at %s:%d)", fx_source_of(at)->path, fx_line(at));
}

/* The module Kernel as a receiver (`::Kernel.load`). */
static int fx_is_kernel(sp_RbVal v) {
  FxClass *k = fx_class_value(v);
  return k && k->cls_id < 0 && !strcmp(k->name, "Kernel");
}

/* The module functions of Kernel that read the frame of their call, on
   Kernel as the receiver (Kernel.eval, Kernel.caller,
   Kernel.block_given?, Kernel.sleep): the
   same as with no receiver. require and binding have arms of their own
   (fx_load_call, fx_binding_call). */
static int fx_kernel_frame_call(FxFrame *f, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (argc >= 1 && !strcmp(name, "eval")) { *out = fx_eval_string(f, argc, argv); return 1; }
  if (!strcmp(name, "caller") || !strcmp(name, "caller_locations") || !strcmp(name, "block_given?"))
    return fx_kernel_block(f, name, argc, argv, NULL, out);
  return fx_fiber_kernel(name, argc, argv, out);
}

/* Kernel#binding at the call node n: with no receiver, or on Kernel
   (`::Kernel.binding`). It needs the frame of the call, so it is answered
   here, unless the program defines a method of the name. */
static int fx_binding_call(FxFrame *f, const pm_node_t *n, int has_recv, sp_RbVal recv, const char *name, int argc,
                           const FxBlock *blk, sp_RbVal *out) {
  /* Module.nesting: the classes and modules of the scope of the call, the
     innermost first (fx_frame_nest) */
  if (has_recv && !argc && !blk && name[0] == 'n' && !strcmp(name, "nesting") && recv.tag == SP_TAG_CLASS) {
    FxClass *k = fx_class_value(recv);
    if (!k || k->cls_id >= 0 || strcmp(k->name, "Module")) return 0;
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    for (const FxNest *s = fx_frame_nest(f); s; s = s->outer) sp_PolyArray_push(a, fx_class_box(s->klass));
    *out = sp_box_poly_array(a);
    return 1;
  }
  if (argc || blk || name[0] != 'b' || strcmp(name, "binding")) return 0;
  if (has_recv) {
    if (!fx_is_kernel(recv)) return 0;
  } else if (fx_undef_hides(f->self, sp_sym_intern(name)) || fx_find_method(fx_lookup_class(f->self), sp_sym_intern(name))) {
    return 0;
  }
  *out = fx_binding_new(f, sp_re_home(), fx_source_of(n)->path, fx_line(n));
  return 1;
}

/* ---- refinements ----

   Module#refine C { ... } makes a refinement of C: an anonymous class
   under C, whose methods the block defines, kept in the module. `using M`
   makes the refinements of M active in the file of the call, from that
   call to the end of the file. A call in such a file asks the active
   refinements of a class of its receiver first (fx_refined_call); super
   in a refined method starts at C (fx_find_super). send, respond_to? and
   method at such a call see the refinement too, as in CRuby; Symbol#to_proc
   does not. A `using` in a class body ends with the body: the scope is a
   range of bytes of the file, as the nodes in it tell. */

/* Module#refine, in a module body. */
static int fx_refine(FxFrame *f, FxClass *k, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                     sp_RbVal *out) {
  if (strcmp(name, "refine") || argc != 1 || !k->is_module) return 0;
  FxClass *c = fx_class_value(argv[0]);
  if (!c)
    sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Class or Module)", fx_class_of(argv[0])->name));
  if (!blk) sp_raise_cls("ArgumentError", "no block given");
  /* a second refine of the same class in the module adds to the first */
  FxClass *r = NULL;
  for (int i = 0; i < k->nrefines; i++)
    if (k->refines[i]->refined == c) r = k->refines[i];
  if (!r) {
    r = fx_class_anon(0, c, f ? f->cref : k);
    fx_class_set_name(r, fx_name_dup(sp_sprintf("#<refinement:%s@%s>", c->name, k->name)));
    r->refined = c;
    fx_push_class(&k->refines, &k->nrefines, &k->refines_cap, r);
  }
  sp_RbVal rv = fx_class_box(r);
  fx_yield_under(blk, rv, r, 0, NULL);
  *out = rv;
  return 1;
}

/* `using M` at the call node n: at the top level or in a class body, with
   no receiver, unless the program defines a method of the name. */
static int fx_using_call(FxFrame *f, const pm_node_t *n, int has_recv, const char *name, int argc, sp_RbVal *argv,
                         const FxBlock *blk, sp_RbVal *out) {
  if (has_recv || argc != 1 || blk || name[0] != 'u' || strcmp(name, "using")) return 0;
  sp_RbVal self = f->self;
  FxClass *k = fx_class_value(self);
  int top = fx_main_like(self);
  if (!top && !k) return 0;
  if (k ? fx_find_smethod(k, sp_sym_intern(name)) != NULL : fx_find_method(fx_lookup_class(self), sp_sym_intern(name)) != NULL)
    return 0;
  if (fx_frame_method(f))
    sp_raise_cls("RuntimeError", top ? "main.using is permitted only at toplevel" : "Module#using is not permitted in methods");
  FxClass *m = fx_class_value(argv[0]);
  if (!m || !m->is_module)
    sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Module)", m ? "Class" : fx_class_of(argv[0])->name));
  FxSource *s = fx_source_of(n);
  /* to the end of the innermost class body around the call, or of the file */
  const uint8_t *to = s->end;
  for (const FxFrame *p = f; p; p = p->parent)
    if (p->body) { to = p->body->location.end; break; }
  for (int i = 0; i < m->nrefines; i++) {
    if (s->nusing == s->using_cap) {
      s->using_cap = s->using_cap ? s->using_cap * 2 : 4;
      s->using = realloc(s->using, sizeof *s->using * (size_t)s->using_cap);
    }
    s->using[s->nusing].r = m->refines[i];
    s->using[s->nusing].from = n->location.end;
    s->using[s->nusing].to = to;
    s->nusing++;
    L.nusing++;
  }
  *out = self;
  return 1;
}

/* A call at the node n under an active refinement: the newest active
   refinement of a class of recv that has the method answers it. A send,
   respond_to? or method with a Symbol asks for that name. The record cc of
   the call keeps the answer that no refinement is active at n, until the
   next using. */
static int fx_refined_call(FxCallCache *cc, const pm_node_t *n, sp_RbVal recv, sp_sym sym, int argc,
                           sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  const FxSource *s = fx_source_of(n);
  const char *name = sp_sym_to_s(sym);
  int dyn = argc >= 1 && argv[0].tag == SP_TAG_SYM &&
            (!strcmp(name, "send") || !strcmp(name, "__send__") || !strcmp(name, "public_send") ||
             !strcmp(name, "respond_to?") || !strcmp(name, "method"));
  sp_sym look = dyn ? (sp_sym)argv[0].v.i : sym;
  int active = 0;
  for (int i = s->nusing - 1; i >= 0 && !active; i--)
    active = n->location.start >= s->using[i].from && n->location.start < s->using[i].to;
  if (!active) {
    cc->no_using = L.nusing;
    return 0;
  }
  for (int i = s->nusing - 1; i >= 0; i--) {
    if (n->location.start < s->using[i].from || n->location.start >= s->using[i].to) continue;
    FxClass *r = s->using[i].r;
    FxMethod *m = fx_table_get(&r->methods, look);
    if (!m || !fx_is_a(recv, r->refined)) continue;
    if (!dyn) *out = fx_invoke_b(m, recv, argc, argv, blk);
    else if (name[0] == 'r') *out = sp_box_bool(1);
    else if (name[0] == 'm') *out = fx_method_value_make(recv, m, look, NULL, 0);
    else *out = fx_invoke_b(m, recv, argc - 1, argv + 1, blk);
    return 1;
  }
  return 0;
}

/* `self.private`, `self.public` and `self.protected` with no arguments in a
   class body set the default visibility of the scope, as the bare call does */
static int fx_self_vis_call(const pm_call_node_t *c, const FxFrame *f, const char *name, int argc) {
  if (argc != 0 || !PM_NODE_TYPE_P(c->receiver, PM_SELF_NODE) || f->self.tag != SP_TAG_CLASS ||
      (strcmp(name, "private") && strcmp(name, "public") && strcmp(name, "protected")))
    return 0;
  /* not in a method, whose self is a class for a class method: the scope that holds the default is a class
     body, or a block with a scope of its own that is not a method's (Class.new) */
  const FxFrame *vf = f;
  while (vf->parent && !vf->vis_scope) vf = vf->parent;
  return !vf->method || (vf->parent && vf->method == vf->parent->method);
}

/* `[a, b].min` and `[a, b].max`: CRuby compares the elements of a literal
   with no splat without a call of the method, unless the program has one
   of its own. */
static int fx_literal_extreme(const pm_call_node_t *c, sp_RbVal recv, const char *name, sp_RbVal *out) {
  const pm_node_t *r = c->receiver;
  while (r && PM_NODE_TYPE_P(r, PM_PARENTHESES_NODE)) {
    const pm_node_t *b = ((const pm_parentheses_node_t *)r)->body;
    if (!b || !PM_NODE_TYPE_P(b, PM_STATEMENTS_NODE)) return 0;
    const pm_node_list_t *l = &((const pm_statements_node_t *)b)->body;
    r = l->size ? l->nodes[l->size - 1] : NULL;
  }
  if (!r || !PM_NODE_TYPE_P(r, PM_ARRAY_NODE) || PM_NODE_FLAG_P(r, PM_ARRAY_NODE_FLAGS_CONTAINS_SPLAT) ||
      PM_NODE_FLAG_P((const pm_node_t *)c, PM_CALL_NODE_FLAGS_SAFE_NAVIGATION) || name[0] != 'm') return 0;
  sp_sym s = fx_sym(c->name);
  if ((fx_reopened_builtins && fx_find_method(fx_lookup_class(recv), s)) || fx_undef_hides(recv, s)) return 0;
  return fx_newest_extreme(recv, name, 0, NULL, out);
}
static sp_RbVal fx_dispatch_call(FxFrame *f, const pm_call_node_t *c, FxCallCache *cc, sp_sym sym,
                                 sp_RbVal recv, int argc, sp_RbVal *argv, const void *kw, const FxBlock *blk) {
  const char *name = sp_sym_to_s(sym);
  f->fs->tr[f->depth].at = (const pm_node_t *)c;   /* the line of this frame in a backtrace */
  sp_RbVal v;
  /* A splatted String#<< keeps its builtin frame in a backtrace. */
  /* require_relative and __dir__ answer from the file of the call, unless
     the program defines its own */
  if (L.nusing && cc->no_using != L.nusing &&
      fx_refined_call(cc, (const pm_node_t *)c, c->receiver ? recv : f->self, sym, argc, argv, blk, &v)) {
  } else if (c->receiver && !c->arguments && !c->block && fx_literal_extreme(c, recv, name, &v)) {
  } else if (c->receiver && !blk && !kw && !(cc->dyn && recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_STRBUF) &&
             fx_fast_call(recv, sym, argc, argv, &v)) {
  } else if (!blk && !kw && fx_eval_string_call(f, c, c->receiver ? recv : f->self, sym, argc, argv, &v)) {
  } else if ((!c->receiver || fx_is_kernel(recv)) && !blk &&
             fx_load_call((const pm_node_t *)c, f->self, c->receiver != NULL, name, argc, argv, &v)) {
  } else if (fx_binding_call(f, (const pm_node_t *)c, c->receiver != NULL, recv, name, argc, blk, &v)) {
  } else if (c->receiver && !blk && fx_is_kernel(recv) && !fx_find_smethod(fx_class_value(recv), sym) &&
             fx_kernel_frame_call(f, name, argc, argv, &v)) {
  } else if (fx_using_call(f, (const pm_node_t *)c, c->receiver != NULL, name, argc, argv, blk, &v)) {
  } else if (fx_call_cached(f, c, cc, sym, recv, argc, argv, blk, &v)) {
  } else {
    L.vcall = PM_NODE_FLAG_P((const pm_node_t *)c, PM_CALL_NODE_FLAGS_VARIABLE_CALL);
    /* a receiver other than `self.` sees the public methods, and the
       protected ones of a class of self */
    if (!c->receiver || fx_self_vis_call(c, f, name, argc)) v = fx_call_self(f, name, argc, argv, blk);
    else v = fx_send_v(recv, name, argc, argv, blk, !PM_NODE_TYPE_P(c->receiver, PM_SELF_NODE), &f->self);
  }
  L.kwhash = L.kwnone = NULL;
  return v;
}

/* A cached public reader needs only the receiver. Leave calls that
   could select a refinement or singleton method to the usual lookup. */
static inline int fx_cached_reader(FxFrame *f, const pm_call_node_t *c, FxCallCache *cc, sp_RbVal recv, sp_RbVal *v) {
  if (!c->receiver || c->arguments || c->block || cc->gen != fx_methods_gen ||
      !cc->m || cc->m->kind != FX_M_READER || cc->m->vis != FX_VIS_PUBLIC ||
      cc->cls_id != recv.cls_id || !fx_is_fx_object(recv) ||
      (L.nusing && cc->no_using != L.nusing) || (fx_singletons && fx_singleton_of(recv, 0)))
    return 0;
  L.kwhash = fx_flagged_kw = NULL;
  f->fs->tr[f->depth].at = (const pm_node_t *)c;
  *v = fx_ivar_get_c(fx_bsub_unview(recv), cc->m->ivar, &cc->m->ic);
  return 1;
}

static SP_NOINLINE sp_RbVal fx_call_full(FxFrame *f, const pm_call_node_t *c, FxCallCache *cc, sp_sym sym) {
  SP_GC_SAVE();
  sp_RbVal recv = sp_box_nil();
  SP_GC_ROOT_RBVAL(recv);
  if (c->receiver) {
    recv = fx_eval(f, c->receiver);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    if (PM_NODE_FLAG_P((const pm_node_t *)c, PM_CALL_NODE_FLAGS_SAFE_NAVIGATION) && recv.tag == SP_TAG_NIL)
      return recv;
  }
  sp_RbVal v;
  if (fx_cached_reader(f, c, cc, recv, &v)) return v;
  FX_ARGS_DYN(f, c->arguments, cc->dyn, argc, argv, kw, ok);
  if (!ok) return sp_box_nil();
  FxBlock lit;
  sp_RbVal holder = sp_box_nil();
  SP_GC_ROOT_RBVAL(holder);
  uint64_t outer = f->fs->tr[f->depth].call;
  const FxBlock *blk = fx_make_block(f, c->block, &lit, &holder);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  if (!c->block && cc->fwd) blk = fx_method_frame(f)->block;
  /* the callee's binder takes the keyword Hash; a builtin leaves it, so
     it is cleared after the call, before its address can be reused */
  L.kwhash = kw;
  L.kwnone = kw_none;
  fx_flagged_kw = kw_flagged;
  v = fx_dispatch_call(f, c, cc, sym, recv, argc, argv, kw, blk);
  v = fx_catch_break(f, outer, &lit, v);
  if (!c->receiver) return v;
  /* `obj.x = v` answers v, whatever x= returns */
  if (PM_NODE_FLAG_P((const pm_node_t *)c, PM_CALL_NODE_FLAGS_ATTRIBUTE_WRITE) && argc > 0) return argv[argc - 1];
  return v;
}

static sp_RbVal fx_call(FxFrame *f, const pm_call_node_t *c) {
  const sp_sym sym = fx_sym(c->name);
  FxCallCache *cc = &fx_side((const pm_node_t *)c)->call;
  if (!cc->ready) {
    cc->dyn = (uint8_t)fx_args_dynamic(c->arguments);
    cc->fwd = (uint8_t)fx_has_forwarding(c->arguments);
    cc->ready = 1;
  }
  size_t argc = c->arguments ? c->arguments->arguments.size : 0;
  if (c->block || cc->dyn || argc > 3 ||
      PM_NODE_FLAG_P((const pm_node_t *)c, PM_CALL_NODE_FLAGS_ATTRIBUTE_WRITE) ||
      PM_NODE_FLAG_P((const pm_node_t *)c, PM_CALL_NODE_FLAGS_SAFE_NAVIGATION) ||
      (argc && PM_NODE_TYPE_P(c->arguments->arguments.nodes[argc - 1], PM_KEYWORD_HASH_NODE)))
    return fx_call_full(f, c, cc, sym);

  /* Keep the receiver and positional arguments in one root frame. */
  SP_GC_SAVE();
  sp_RbVal buf[5];
  sp_RbVal *slots = &buf[1];
  sp_gc_frame_hdr *hdr = (sp_gc_frame_hdr *)((char *)slots - sizeof(sp_gc_frame_hdr));
  hdr->nv = (int)argc + 1;
  hdr->np = 0;
  for (size_t i = 0; i <= argc; i++) slots[i] = sp_box_nil();
  SP_GC_ROOT_FRAME(*hdr);
  if (c->receiver) {
    slots[0] = fx_eval(f, c->receiver);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    sp_RbVal v;
    if (fx_cached_reader(f, c, cc, slots[0], &v)) return v;
  }
  for (size_t i = 0; i < argc; i++) {
    slots[i + 1] = fx_eval(f, c->arguments->arguments.nodes[i]);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  }
  L.kwhash = L.kwnone = fx_flagged_kw = NULL;
  return fx_dispatch_call(f, c, cc, sym, slots[0], (int)argc, slots + 1, NULL, NULL);
}

static sp_RbVal fx_loop(const FxBlock *blk);   /* the exceptions section */
static sp_RbVal fx_catch(int argc, sp_RbVal *argv, const FxBlock *blk);

/* The hook of at_exit: the runtime keeps a Proc of its own in its table of
   hooks (sp_at_exit_push), whose fn yields to the block of the Proc of
   Fluxpinel (cap). A jump out of the hook ends there. */
static sp_int fx_at_exit_fn(void *cap, sp_int argc, sp_int *args) {
  (void)argc;
  (void)args;
  fx_yield(&((FxProc *)cap)->b, 0, NULL);
  L.ctl = FX_CTL_NONE;
  return 0;
}

/* END { }: the block is a hook of at_exit, over the scope where the
   statement runs. The statement registers it once, whatever times it runs
   (in a loop, in a method called twice). */
static sp_RbVal fx_end_block(FxFrame *f, const pm_node_t *n) {
  static const pm_node_t **seen;
  static int nseen, cap;
  for (int i = 0; i < nseen; i++)
    if (seen[i] == n) return sp_box_nil();
  if (nseen == cap) {
    cap = cap ? cap * 2 : 8;
    seen = realloc(seen, sizeof *seen * (size_t)cap);
  }
  seen[nseen++] = n;
  FxBlock b = { .node = n, .home = f, .serial = f->serial, .fs = f->fs, .depth = f->depth, .re_home = sp_re_home() };
  sp_RbVal pv = fx_block_proc(&b);
  SP_GC_ROOT_RBVAL(pv);
  sp_Proc *h = sp_proc_new((void *)fx_at_exit_fn, pv.v.p, sp_bm_cap_scan);
  sp_at_exit_push(h);
  return sp_box_nil();
}

/* The hook of trap: as at_exit, a Proc of the runtime whose fn yields to the
   block of the Proc of Fluxpinel (cap), with the number of the signal. The
   runtime runs it on its trap thread once the program has a thread, which
   is no thread of the walker: the yield takes the walker lock as an entry
   from the runtime does (FX_HOOKED), and the frame stack of the trap thread
   is made at its first frame (fx_fs). Main runs it at its own poll with the
   lock given up (fx_poll), and takes it back the same way. */
static sp_int fx_trap_fn(void *cap, sp_int argc, sp_int *args) {
  sp_RbVal no = sp_box_int(argc ? args[0] : 0);
  FX_HOOKED(fx_yield(&((FxProc *)cap)->b, 1, &no));
  L.ctl = FX_CTL_NONE;
  return 0;
}

#ifdef SP_THREADS
/* SIGINT and SIGTERM with no trap, where the raise does not reach the main
   thread. The standalone command raises in the OS thread that gets the
   signal, or records it for the next poll (main.c). With a second thread the
   main thread can wait where neither holds (TCPServer#accept beside a thread
   that sleeps). A host build hands the raise to the main thread through the
   trap thread of the runtime, and main does not take it inside a long C call
   (a File#flock, the digits of a large Integer) or while another thread holds
   the walker lock in one. The program did not end.

   A watch ends it: an OS thread that is no thread of the runtime. The handler
   tells it of the signal. It looks at the program FX_SIG_WATCH_TICKS times in
   FX_SIG_WATCH_SEC, and when the raise waited each time, it ends the process
   with the default of the system. A raise in that time is the one of CRuby,
   and the watch does nothing. It also does nothing while the program holds
   the signal back: set_backtrace runs (fx_bt_raise), the block of a trap
   runs, or a Thread.handle_interrupt mask is on.

   The first Thread.new starts the watch of the standalone command, whose trap
   thread could give the raise to the main thread, but a thread that waits for
   signals stops the deadlock check of Thread#join. The watch of a host build
   starts with Fluxpinel, since its kernel can compute with no poll, and again
   in the child of a fork. */
#define FX_SIG_WATCH_SEC 1
#define FX_SIG_WATCH_TICKS 20
static int fx_sig_watch_pipe[2] = { -1, -1 };
static pid_t fx_sig_watch_owner;   /* the process of the watch: the child of a fork has none */
enum { FX_SIG_REACHED, FX_SIG_WAITS, FX_SIG_HELD };

static void fx_sig_watch_tell(int no) {
  if (fx_sig_watch_owner != getpid()) return;
  int e = errno;
  char b = (char)no;
  ssize_t w = write(fx_sig_watch_pipe[1], &b, 1);
  (void)w;
  errno = e;
}

#ifdef FX_KERNEL
extern int sp_sig_dflt_waits(int no);         /* lib/sp_cold.c */
extern int sp_sig_trap_runs(void);
extern int sp_sched_unreached(int ending);    /* lib/sp_sched.c */
static volatile int fx_sig_told;   /* the last signal the watch was told of */
static volatile int fx_sig_ending;
static volatile unsigned fx_sig_tells;   /* how many times it was told, */
static unsigned fx_sig_heard;            /* and how many of them it has read */

static int fx_sig_state(int no) {
  static unsigned turns;
  if (SP_ATOMIC_LOAD(&sp_sig_hold, __ATOMIC_SEQ_CST)) return FX_SIG_HELD;
  /* a second signal ends a program whose trap block does not end */
  if (sp_sig_trap_runs() && fx_sig_tells == fx_sig_heard) return FX_SIG_HELD;
  if (sp_sig_dflt_waits(no)) return FX_SIG_WAITS;
  int u = sp_sched_unreached(fx_sig_ending);
  if (u) return u == 1 ? FX_SIG_WAITS : FX_SIG_HELD;
  /* main has the raise and waits for the walker lock: a lock that goes from
     thread to thread comes to main */
  if (!SP_ATOMIC_LOAD(&fx_lock_main_waits, __ATOMIC_ACQUIRE)) return FX_SIG_REACHED;
  unsigned was = turns;
  turns = SP_ATOMIC_LOAD(&fx_lock_turns, __ATOMIC_ACQUIRE);
  return turns == was ? FX_SIG_WAITS : FX_SIG_HELD;
}
#else
static int fx_sig_state(int no) {
  if (!sp_sig_default_pending[no == SIGTERM]) return FX_SIG_REACHED;
  return SP_ATOMIC_LOAD(&sp_sig_hold, __ATOMIC_SEQ_CST) ? FX_SIG_HELD : FX_SIG_WAITS;
}
#endif

static void *fx_sig_watch_body(void *arg) {
  (void)arg;
  for (;;) {
    char b;
    ssize_t n = read(fx_sig_watch_pipe[0], &b, 1);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) return NULL;
#ifdef FX_KERNEL
    fx_sig_heard++;
#endif
    int no = (unsigned char)b, waits = 0, reached = 0;
    /* (a raise on its way is in no place for a moment, so one look that
       finds none does not end the watch of this signal) */
    while (waits < FX_SIG_WATCH_TICKS && reached < FX_SIG_WATCH_TICKS) {
      struct timespec ts = { 0, FX_SIG_WATCH_SEC * 1000000000L / FX_SIG_WATCH_TICKS };
      while (nanosleep(&ts, &ts) < 0 && errno == EINTR) {}
      int st = fx_sig_state(no);
      waits = st == FX_SIG_WAITS ? waits + 1 : 0;
      reached = st == FX_SIG_REACHED ? reached + 1 : 0;
    }
    if (!waits) continue;
    signal(no, SIG_DFL);
    kill(getpid(), no);
  }
}

/* Starts the watch once for each process; 0 when there is none. */
static int fx_sig_watch_start(void) {
  if (fx_sig_watch_owner == getpid()) return 1;
  /* (the pipe of a child is the one of its parent) */
  if (fx_sig_watch_owner) { close(fx_sig_watch_pipe[0]); close(fx_sig_watch_pipe[1]); }
  fx_sig_watch_owner = 0;
  if (pipe(fx_sig_watch_pipe) != 0) return 0;
  for (int e = 0; e < 2; e++) {
    /* out of the way of a program that names low descriptors (spawn with 3 => io) */
    int up = fcntl(fx_sig_watch_pipe[e], F_DUPFD_CLOEXEC, 100);
    if (up >= 0) { close(fx_sig_watch_pipe[e]); fx_sig_watch_pipe[e] = up; }
    else fcntl(fx_sig_watch_pipe[e], F_SETFD, FD_CLOEXEC);
  }
  fcntl(fx_sig_watch_pipe[1], F_SETFL, O_NONBLOCK);
  fx_sig_watch_owner = getpid();
  /* the watch gets no signal: each one goes to a thread of the program */
  sigset_t all, old;
  sigfillset(&all);
  pthread_sigmask(SIG_BLOCK, &all, &old);
  pthread_t th;
  int made = pthread_create(&th, NULL, fx_sig_watch_body, NULL) == 0;
  pthread_sigmask(SIG_SETMASK, &old, NULL);
  if (made) pthread_detach(th);
  return made;
}

#ifdef FX_KERNEL
static void fx_sig_told_host(int no) {
  fx_sig_told = no;
  SP_ATOMIC_FETCH_ADD(&fx_sig_tells, 1, __ATOMIC_RELAXED);
  fx_sig_watch_tell(no);
}

/* The end of the process. An at_exit block that ends by a SignalException
   decides the end of the program, as in CRuby, by its signal and not by a
   status. (One that main raised has ended the process before this.) */
static void *fx_sig_end_parent;   /* what ended the parent of a fork, at the fork */
static void fx_sig_exit(void) {
  sp_Exception *e = (sp_Exception *)sp_at_exit_errinfo;
  if (e && e != fx_sig_end_parent) sp_exc_resignal(sp_exc_signal_of(e->cls_name, e->msg, e));
}

static int fx_sig_owns_fd(int fd) {
  return fx_sig_watch_owner && (fd == fx_sig_watch_pipe[0] || fd == fx_sig_watch_pipe[1]);
}

static void fx_sig_fork_child(void) {
  fx_sig_told = 0;
  fx_sig_tells = fx_sig_heard = 0;
  fx_sig_end_parent = sp_at_exit_errinfo;
  fx_sig_watch_start();
}

/* The end of the program kills the other threads and waits for them. After a
   signal, the watch looks at that wait too: a thread in a long C call does
   not take its kill. */
static void (*fx_exc_kill_threads)(void);
static void fx_sig_end_begin(void) {
  fx_sig_ending = 1;
  if (fx_sig_told) fx_sig_told_host(fx_sig_told);
}
static void fx_sig_kill_threads(void) {
  fx_sig_end_begin();
  if (fx_exc_kill_threads) fx_exc_kill_threads();
}

/* The threaded default of the runtime, with the watch. A trap that the kernel
   set, an ignored signal, and a handler that C code of the kernel set with
   sigaction stay. */
static void fx_sig_defaults_host(void) {
  extern void (*sp_sig_dflt_told_fn)(int);
  extern void (*sp_sig_fork_child_fn)(void);
  extern int (*sp_fd_owned_fn)(int);
  extern int sp_fd_floor;
  extern void (*sp_exc_kill_threads_fn)(void);
  static const int sigs[] = { SIGINT, SIGTERM };
  struct sigaction old[2];
  for (int i = 0; i < 2; i++) sigaction(sigs[i], NULL, &old[i]);
  if (fx_sig_watch_start()) {
    sp_sig_dflt_told_fn = fx_sig_told_host;
    fx_exc_kill_threads = sp_exc_kill_threads_fn;
    sp_exc_kill_threads_fn = fx_sig_kill_threads;
  }
  sp_sig_fork_child_fn = fx_sig_fork_child;
  sp_fd_owned_fn = fx_sig_owns_fd;
  sp_fd_floor = 100;   /* the trap thread starts here, and not at the first Thread.new */
  atexit(fx_sig_exit);
  sp_sig_install_thread_defaults();
  for (int i = 0; i < 2; i++)
    if (old[i].sa_handler != SIG_DFL) sigaction(sigs[i], &old[i], NULL);
}
#else
/* On a thread that is not main the signal is recorded: main raises it at its
   next poll, or takes it in its wait (sp_sched_sig_exc_fn). */
static void fx_sig_watch_handler(int no) {
  fx_sig_watch_tell(no);
  const sp_thread *cur = sp_Thread_current();
  if (cur && cur != sp_Thread_main()) {
    sp_sig_default_pending[no == SIGTERM] = 1;
    SP_ATOMIC_STORE(&sp_sig_pending_flag, 1, __ATOMIC_RELEASE);
    return;
  }
  sp_sig_default_handler(no);
}

static void fx_sig_defaults_threaded(void) {
  extern void sp_sig_default_exception(const char **, const char **, void **);
  extern void (*sp_sched_sig_exc_fn)(const char **, const char **, void **);
  sp_sched_sig_exc_fn = sp_sig_default_exception;
  if (!fx_sig_watch_start()) return;
  static const int sigs[] = { SIGINT, SIGTERM };
  for (int i = 0; i < 2; i++) {
    struct sigaction sa;
    if (sigaction(sigs[i], NULL, &sa) != 0) continue;
    if (sa.sa_handler != sp_sig_default_handler && sa.sa_handler != fx_sig_watch_handler) continue;
    sa.sa_handler = fx_sig_watch_handler;
    sigaction(sigs[i], &sa, NULL);
  }
}
#endif
#endif

/* trap(sig) { }, trap(sig, handler) and Signal.trap: the runtime keeps
   the handler (sp_signal_trap) and runs it on the main thread. A Proc of
   Fluxpinel goes in a Proc of the runtime that yields to it; the previous
   handler comes back as the Proc of Fluxpinel it holds, or as a String. */
static sp_RbVal fx_trap(int argc, sp_RbVal *argv, const FxBlock *blk) {
  if (argc < 1 || argc > 2) fx_arity_error(argc, 1, 1, 0);
  sp_RbVal h = argc == 2 ? argv[1] : sp_box_nil();
  SP_GC_ROOT_RBVAL(h);
  if (blk) {
    FxBlock l = *blk;
    l.site = NULL;
    h = fx_block_proc(&l);
  } else if (argc == 1) {
    sp_raise_cls("ArgumentError", "tried to create Proc object without a block");
  }
  /* fx_trap_fn yields to the block of a Proc of the walker */
  h = fx_proc_in(h);
  if (fx_is_rt_proc(h) && ((sp_Proc *)h.v.p)->fn != (void *)fx_trap_fn)
    h = sp_box_proc(sp_proc_new((void *)fx_trap_fn, h.v.p, sp_bm_cap_scan));
  sp_RbVal prev = sp_signal_trap(argv[0], h);
  if (fx_is_rt_proc(prev) && ((sp_Proc *)prev.v.p)->fn == (void *)fx_trap_fn)
    prev = sp_box_proc(((sp_Proc *)prev.v.p)->cap);
  return prev;
}

/* The names of the locals that the frame f sees, as Symbols: those of f,
   then those of each scope out of it, each name once (Kernel#local_variables
   and Binding#local_variables). */
static sp_RbVal fx_frame_locals(FxFrame *f) {
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (FxFrame *p = f; p; p = p->parent)
    for (size_t i = 0; i < p->names->size; i++) {
      sp_sym s = fx_sym(p->names->ids[i]);
      int seen = 0;
      for (sp_int j = 0; j < a->len && !seen; j++) seen = (sp_sym)a->data[j].v.i == s;
      if (!seen) sp_PolyArray_push(a, sp_box_sym(s));
    }
  return sp_box_poly_array(a);
}

/* A literal at this call belongs to the caller, below the builtin frames.
   A block passed on by & or ... belongs to an earlier call. */
static int fx_block_written(const FxBlock *blk) {
  if (!blk->node || blk->proc) return 0;
  const FxFrameStack *s = fx_fs();
  int d = s->depth - 1;
  while (d >= 0 && s->tr[d].kind == FX_TR_BUILTIN) d--;
  return d >= 0 && blk->fs == s && s->serial[d] == blk->serial;
}

/* The Kernel methods that take the block of the call. Answers 1 and sets
   *out when it handles the call. */
static int fx_kernel_block(FxFrame *f, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                             sp_RbVal *out) {
  if (argc == 0 && (!strcmp(name, "block_given?") || !strcmp(name, "iterator?"))) {
    *out = sp_box_bool(f->block != NULL);
    return 1;
  }
  if (!strcmp(name, "local_variables")) {
    if (argc) fx_arity_error(argc, 0, 0, 0);
    *out = fx_frame_locals(f);
    return 1;
  }
  /* __method__ and __callee__: the name of the running method, through
     the frames of its blocks; nil outside a method. For an alias,
     __method__ gives the original name and __callee__ the alias. */
  if (argc == 0 && (!strcmp(name, "__method__") || !strcmp(name, "__callee__"))) {
    const FxMethod *m = fx_frame_method(f);
    if (m && m->orig != FX_NO_SYM && !strcmp(name, "__method__")) *out = sp_box_sym(m->orig);
    else *out = m ? sp_box_sym(m->name) : sp_box_nil();
    return 1;
  }
  /* caller(start = 1, length = nil) or caller(range): the backtrace of the
     frames out of this one (fx_bt_build); nil when start is past the
     outermost. A range takes the levels as Array#[] takes indexes.
     caller_locations takes the same and answers Locations (location.c). */
  int locs = !strcmp(name, "caller_locations");
  if (!blk && (locs || !strcmp(name, "caller")) && argc <= 2) {
    if (argc == 1 && (fx_is_range(argv[0]) || (argv[0].tag == SP_TAG_OBJ && argv[0].cls_id == SP_BUILTIN_FLOAT_RANGE))) {
      SP_GC_ROOT_RBVAL(argv[0]);
      sp_RbVal all = locs ? fx_locations_build(f->fs, f->fs->depth, 0, -1)
                          : fx_box_poly_arr(sp_box_nullable_obj((void *)fx_bt_build(f->fs, f->fs->depth, 0), SP_BUILTIN_STR_ARRAY));
      SP_GC_ROOT_RBVAL(all);
      *out = fx_send(all, "[]", 1, argv);
      return 1;
    }
    sp_int start = argc >= 1 ? sp_poly_arg_int_chk(argv[0]) : 1;
    sp_int len = -1;   /* all */
    if (start < 0) sp_raise_cls("ArgumentError", sp_sprintf("negative level (%d)", (int)start));
    if (argc == 2 && argv[1].tag != SP_TAG_NIL) {
      len = sp_poly_arg_int_chk(argv[1]);
      if (len < 0) sp_raise_cls("ArgumentError", sp_sprintf("negative size (%d)", (int)len));
    }
    if (start > f->fs->depth) { *out = sp_box_nil(); return 1; }
    if (locs) { *out = fx_locations_build(f->fs, f->fs->depth, (int)start, len); return 1; }
    sp_StrArray *a = fx_bt_build(f->fs, f->fs->depth, (int)start);
    if (len >= 0 && a->len > len) a->len = len;
    *out = fx_box_poly_arr(sp_box_nullable_obj((void *)a, SP_BUILTIN_STR_ARRAY));
    return 1;
  }
  if (!strcmp(name, "trap")) {
    *out = fx_trap(argc, argv, blk);
    return 1;
  }
  if (blk && !strcmp(name, "open")) {
    *out = fx_kernel_open(argc, argv, blk);
    return 1;
  }
  /* proc and lambda with no block */
  if (!blk && argc == 0 && (!strcmp(name, "proc") || !strcmp(name, "lambda")))
    sp_raise_cls("ArgumentError", "tried to create Proc object without a block");
  if (!blk) return 0;
  if (argc == 0 && !strcmp(name, "proc")) {
    *out = fx_block_proc(blk);
    return 1;
  }
  if (argc == 0 && !strcmp(name, "lambda")) {
    if (!blk->lambda && !fx_block_written(blk))
      sp_raise_cls("ArgumentError", "the lambda method requires a literal block");
    FxBlock l = *blk;
    l.lambda = 1;
    *out = fx_block_proc(&l);
    return 1;
  }
  if (argc == 0 && !strcmp(name, "loop")) {
    *out = fx_loop(blk);
    return 1;
  }
  if (argc <= 1 && !strcmp(name, "catch")) {
    *out = fx_catch(argc, argv, blk);
    return 1;
  }
  /* at_exit: the Proc of the block, which the runtime runs as a hook when
     the program ends (sp_at_exit_run) */
  if (argc == 0 && !strcmp(name, "at_exit")) {
    FxBlock l = *blk;
    l.site = NULL;
    sp_RbVal pv = fx_block_proc(&l);
    SP_GC_ROOT_RBVAL(pv);
    sp_Proc *h = sp_proc_new((void *)fx_at_exit_fn, pv.v.p, sp_bm_cap_scan);
    sp_at_exit_push(h);
    *out = pv;
    return 1;
  }
  return 0;
}

/* A call with no receiver: a method of self, then Kernel, then a builtin
   method of self. In a class body or a class method, self is the class. */
static int fx_math_fn(const char *name, int argc, sp_RbVal *argv, sp_RbVal *out);
static int fx_enumerable_name(const char *name);

/* Whether Math is among the ancestors of self, for a call; for a super
   from the instance method m, among those of the owner of m, as Math is
   after m then. */
static int fx_math_in(sp_RbVal self, const FxMethod *m) {
  if (!fx_math_mixed) return 0;
  const FxClass *math = fx_builtin("Math");
  if (!m || m->single) return fx_is_a(self, math);
  for (const FxEntry *e = m->owner->chain; e; e = fx_entry_up(e))
    if (e->mod == math && !e->bare) return 1;
  return 0;
}

/* A function of Math as a private method of self: sqrt(x) in a class or
   a module that includes or extends Math, and at the top level after
   include Math. */
static int fx_math_self(sp_RbVal self, const FxMethod *m, const char *name, int argc, sp_RbVal *argv,
                        const FxBlock *blk, sp_RbVal *out) {
  return !blk && fx_math_in(self, m) && fx_math_fn(name, argc, argv, out);
}

/* The builtin classes with no new, as CRuby 4.0 has them. */
static int fx_class_without_new(const FxClass *k) {
  static const char *const names[] = { "Binding", "Complex", "Data", "Encoding", "Enumerator::ArithmeticSequence",
    "FalseClass", "Float", "Integer", "MatchData", "Method", "NilClass", "Process::Status", "Process::Waiter",
    "Rational", "Symbol", "Thread::Backtrace", "Thread::Backtrace::Location", "TrueClass", "UnboundMethod", NULL };
  for (int i = 0; names[i]; i++)
    if (!strcmp(k->name, names[i])) return 1;
  return 0;
}

/* The methods that main has in its singleton class: an undef in Object does not reach them. */
static int fx_main_own(sp_RbVal self, const char *name) {
  static const char *const names[] = { "to_s", "inspect", "include", "using", "public", "private", "define_method",
                                       "ruby2_keywords", NULL };
  for (int i = 0; names[i]; i++)
    if (!strcmp(name, names[i])) return fx_main_like(self);
  return 0;
}

static int fx_has_builtin_initialize(sp_RbVal v) {
  return fx_is_fx_object(v) || fx_is_exc(v) || fx_bsub_tail(v);
}

static sp_RbVal fx_builtin_initialize(sp_RbVal self, int argc, sp_RbVal *argv, const FxBlock *blk);

static sp_RbVal fx_call_self(FxFrame *f, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk) {
  /* fx_call marks a call with no arguments and no parentheses */
  int why = L.vcall ? FX_MISS_VCALL : FX_MISS_METHOD;
  L.vcall = 0;
  sp_sym s = fx_name_sym(name);
  sp_RbVal self = f->self, out;
  /* an undefined name is not Kernel's or Module's to run: a method the program still has, method_missing, or a
     NoMethodError */
  if (L.nundefs && fx_undef_hides(self, s) && !fx_main_own(self, name) &&
      !(self.tag == SP_TAG_CLASS ? fx_find_smethod(fx_class_value(self), s) : fx_find_method(fx_lookup_class(self), s))) {
    if (fx_method_missing(self, name, argc, argv, blk, why, &out)) return out;
    if (why == FX_MISS_VCALL) {   /* (NameError#local_variables, as at the end) */
      sp_exc_stage_key(fx_frame_locals(f));
      fx_no_method(self, name, why);
    }
    fx_no_method_args(self, name, argc, argv, why);
  }
  if (self.tag == SP_TAG_CLASS) {
    FxClass *k = fx_class_value(self);
    FxMethod *m = k ? fx_find_smethod(k, s) : NULL;
    /* include and the like that the program gives to Module */
    int gone;
    if (!m && k && fx_reopened_builtins) m = fx_module_method(k, s, &gone);
    /* Class has these itself, ahead of Module */
    if (m && !k->is_module && m->owner == fx_builtin("Module") &&
        (!strcmp(name, "new") || !strcmp(name, "allocate") || !strcmp(name, "superclass") ||
         !strcmp(name, "subclasses") || !strcmp(name, "attached_object")))
      m = NULL;
    if (m) return fx_invoke_b(m, self, argc, argv, blk);
    /* Enumerable comes ahead of Module among the ancestors of the singleton class, for a module that extends it */
    if ((!strcmp(name, "include?") || !strcmp(name, "member?")) && !fx_undef_hides(self, s) &&
        fx_enum_core(self, name, argc, argv, blk, &out))
      return out;
    if (fx_class_core(f, self, name, argc, argv, blk, &out)) return out;
    /* new of a builtin class, in a class method that the program gives it */
    if (k && k->cls_id < 0 && !k->is_module && !strcmp(name, "new") && !fx_class_without_new(k)) return fx_send_b(self, name, argc, argv, blk);
  }
  FxMethod *m = fx_find_method(fx_lookup_class(self), s);
  /* (block_given? of Kernel under define_method reads the frame of the call) */
  if (m && fx_is_block_given(m, argc)) return sp_box_bool(f->block != NULL);
  if (m) return fx_invoke_b(m, self, argc, argv, blk);
  /* a class with no initialize of its own has the builtin one, by its name on self too */
  if (!strcmp(name, "initialize") && fx_has_builtin_initialize(self) && !fx_undef_hides(self, s))
    return fx_builtin_initialize(self, argc, argv, blk);
  /* define_method, private, public and autoload of main act on Object, as
     a top-level def does; define_method there is public */
  if (fx_main_like(self)) {
    FxClass *wrap = fx_wrap_of(self);
    FxClass *target = wrap ? wrap : L.object;
    if (!strcmp(name, "define_method")) return fx_define_proc_method(target, 0, FX_VIS_PUBLIC, argc, argv, blk);
    /* extend M at the top level: M among the ancestors of main's singleton
       class, ahead of the includes of Object */
    if ((!strcmp(name, "singleton_methods") || (!strcmp(name, "extend") && !fx_undef_hides(self, s))) &&
        fx_singleton_core(self, name, argc, argv, blk, &out))
      return out;
    if ((!strcmp(name, "private") || !strcmp(name, "public") || !strcmp(name, "autoload") ||
         !strcmp(name, "autoload?") || !strcmp(name, "include") || !strcmp(name, "ruby2_keywords")) &&
        fx_class_core(f, fx_class_box(target), name, argc, argv, blk, &out))
      return out;
  }
  /* an instance of a subclass of BasicObject has no builtin method of
     Kernel or Object: method_missing, or a NoMethodError */
  if (fx_basic_only(self, name) &&
      !(fx_enumerable_name(name) && fx_is_a(self, fx_builtin("Enumerable")) && !fx_undef_hides(self, s))) {
    if (fx_method_missing(self, name, argc, argv, blk, why, &out)) return out;
    fx_no_method_args(self, name, argc, argv, why);
  }
  /* extend M in a method of an object, unless its class undefines extend */
  if (!strcmp(name, "extend") && !fx_undef_hides(self, s) && fx_singleton_core(self, name, argc, argv, blk, &out)) return out;
  /* a method of Queue, called on self in a subclass of Thread::Queue */
  if (fx_is_fx_object(self) && fx_class_by_id(self.cls_id)->qkind != 1 && fx_queue_delegate(self, name, argc, argv, blk, &out))
    return out;
  /* a method of a Struct or a Data, called on self in a class of the
     program below it (`to_a` in a method of class Opts < Struct) */
  if (fx_is_fx_object(self) && fx_record_own(self, name, argc, argv, blk, &out)) return out;
  /* a method of Enumerable, over the each of self: an object, or a class or module that extends Enumerable */
  if ((fx_is_fx_object(self) || self.tag == SP_TAG_CLASS) && fx_enumerable_name(name) && !fx_undef_hides(self, s)) {
    if (fx_enum_core(self, name, argc, argv, blk, &out)) return out;
    /* lazy and chain are not over the Array of the values: the call with self as the receiver */
    if ((!strcmp(name, "lazy") || !strcmp(name, "chain")) && fx_is_a(self, fx_builtin("Enumerable")))
      return fx_send_b(self, name, argc, argv, blk);
  }
  /* define_singleton_method of self with a Proc or a Method as the body
     (with a block it is among the methods that take the block, below) */
  if (argc == 2 && !blk && !strcmp(name, "define_singleton_method") && !fx_undef_hides(self, s) &&
      fx_singleton_core(self, name, argc, argv, blk, &out))
    return out;
  /* singleton_class of self in a method of an object */
  if (!argc && !strcmp(name, "singleton_class") && fx_singleton_core(self, name, argc, argv, blk, &out)) return out;
  if (fx_math_self(self, NULL, name, argc, argv, blk, &out)) return out;
  /* a function of Kernel is in the backtrace from here to the return */
  int kd __attribute__((cleanup(fx_bt_builtin_exit))) = fx_bt_kernel_enter(name);
  if (fx_kernel_block(f, name, argc, argv, blk, &out)) return out;
  /* loop with no block (`loop(&nil)`): an Enumerator of self */
  if (!blk && !argc && !strcmp(name, "loop")) return fx_loop_enum(self);
  /* Kernel#eval needs the frame of the call for its locals */
  if (argc >= 1 && !blk && !strcmp(name, "eval")) return fx_eval_string(f, argc, argv);
  /* to_enum and enum_for of self (`return to_enum(:each) unless block_given?`) */
  if (!strcmp(name, "to_enum") || !strcmp(name, "enum_for")) return fx_to_enum_b(self, argc, argv, blk);
  /* class_eval "src" and its kin in a class body */
  if (fx_eval_block(self, name, argc, argv, blk, &out)) return out;
  if (blk && fx_kernel_drops_block(name)) blk = NULL;
  if (blk) return fx_send_b(self, name, argc, argv, blk);
  if (fx_exc_kernel(name, argc, argv, &out)) return out;
  if (fx_fiber_kernel(name, argc, argv, &out)) return out;
  if (fx_kernel(name, argc, argv, &out)) return out;
  if (fx_object_core(self, name, argc, argv, &out)) return out;
  /* a method of a Binding from a method that a refinement gives it */
  if (fx_is_binding(self) && fx_binding_core(self, name, argc, argv, blk, &out)) return out;
  /* a builtin value as self: its builtin method. A bare name that the
     value has no method for stays here, for the NameError of a name that
     could be a local variable. */
  if (!fx_is_fx_object(self) && self.tag != SP_TAG_CLASS && !(why == FX_MISS_VCALL && fx_rs_lacks(self, name)))
    return fx_send(self, name, argc, argv);
  /* a method that a class has as an object (eql?, singleton_method): the call with self as the receiver */
  if (self.tag == SP_TAG_CLASS && fx_rs_responds(self, name) && !fx_undef_hides(self, s)) return fx_send(self, name, argc, argv);
  /* Public Object methods such as hash and singleton_methods use the
     same lookup as an explicit call on self. */
  if (fx_is_fx_object(self) && fx_object_method_name(name) && !fx_kernel_private(name) && !fx_undef_hides(self, s))
    return fx_send(self, name, argc, argv);
  if (fx_method_missing(self, name, argc, argv, NULL, why, &out)) return out;
  fx_trace_missing("Kernel#", name, argc);
  /* a bare name that could be a local variable is a NameError, which
     keeps the names of the locals of the scope (NameError#local_variables,
     for did_you_mean) where a NoMethodError keeps its arguments */
  if (why == FX_MISS_VCALL) {
    sp_exc_stage_key(fx_frame_locals(f));
    fx_no_method(self, name, why);
  }
  fx_no_method_args(self, name, argc, argv, why);
}

/* The arguments that a bare super passes, into slots or out: the current values of
   the parameters, in order, with *rest spread, then a keyword Hash of the
   keywords and **rest. Answers that Hash, or NULL for none. */
static const void *fx_zsuper_args(FxFrame *f, const pm_node_t *n, const pm_parameters_node_t *ps,
                                  sp_PolyArray *out, sp_RbVal *slots) {
  if (!ps) return NULL;
  const pm_node_list_t *lists[3] = { &ps->requireds, &ps->optionals, NULL };
  for (int l = 0; lists[l]; l++)
    for (size_t i = 0; i < lists[l]->size; i++) {
      const pm_node_t *p = lists[l]->nodes[i];
      pm_constant_id_t name = PM_NODE_TYPE_P(p, PM_OPTIONAL_PARAMETER_NODE)
                                ? ((const pm_optional_parameter_node_t *)p)->name
                                : ((const pm_required_parameter_node_t *)p)->name;
      if (!PM_NODE_TYPE_P(p, PM_OPTIONAL_PARAMETER_NODE) && !PM_NODE_TYPE_P(p, PM_REQUIRED_PARAMETER_NODE))
        fx_unsupported(n, "bare super with a parameter pattern");
      sp_RbVal v = *fx_local(f, n, name, 0);
      if (out) sp_PolyArray_push(out, v);
      else *slots++ = v;
    }
  if (!out) return NULL;
  const pm_node_t *kr = ps->keyword_rest;
  int fwd = kr && PM_NODE_TYPE_P(kr, PM_FORWARDING_PARAMETER_NODE);
  if (fwd || (ps->rest && PM_NODE_TYPE_P(ps->rest, PM_REST_PARAMETER_NODE))) {
    pm_constant_id_t rn = ps->rest ? ((const pm_rest_parameter_node_t *)ps->rest)->name : 0;
    fx_spread(out, rn ? *fx_local(f, n, rn, 0) : f->anon[0]);
  }
  for (size_t i = 0; i < ps->posts.size; i++)
    sp_PolyArray_push(out, *fx_local(f, n, ((const pm_required_parameter_node_t *)ps->posts.nodes[i])->name, 0));
  /* **rest, then the keywords with their current values, which replace its
     entries, as CRuby orders them */
  if (!ps->keywords.size && !kr) {
    /* the flagged Hash of a ruby2_keywords method is the keywords again */
    if (!fx_r2k_used || !ps->rest || ps->posts.size || !out->len || !fx_r2k_flagged(out->data[out->len - 1])) return NULL;
    sp_RbVal kv = fx_hash_box(fx_hash_dup(sp_poly_as_poly_poly_hash(out->data[out->len - 1])));
    if (sp_poly_length(kv) == 0) {
      out->len--;
      return NULL;
    }
    out->data[out->len - 1] = kv;
    sp_gc_wb(out);
    fx_flagged_kw = kv.v.p;
    return kv.v.p;
  }
  sp_PolyPolyHash *h = sp_PolyPolyHash_new();
  SP_GC_ROOT(h);
  sp_RbVal kwrest = sp_box_nil();
  if (fwd) kwrest = f->anon[1];
  else if (kr && PM_NODE_TYPE_P(kr, PM_KEYWORD_REST_PARAMETER_NODE)) {
    pm_constant_id_t rn = ((const pm_keyword_rest_parameter_node_t *)kr)->name;
    kwrest = rn ? *fx_local(f, n, rn, 0) : f->anon[1];
  }
  const int own = kwrest.tag != SP_TAG_NIL && fx_hashsub_of(kwrest) != NULL;   /* (`**k` of a class of the script stays of it) */
  if (own) {
    kwrest = ps->keywords.size ? fx_send(kwrest, "dup", 0, NULL) : fx_bsub_copy(kwrest, 0);
    h = sp_poly_as_poly_poly_hash(kwrest);
  }
  sp_PolyPolyHash *r = own || kwrest.tag == SP_TAG_NIL ? NULL : sp_poly_as_poly_poly_hash(kwrest);
  for (sp_int i = 0; r && i < SP_HLEN(r); i++) sp_PolyPolyHash_set(h, r->keys[r->order[i]], r->vals[r->order[i]]);
  for (size_t i = 0; i < ps->keywords.size; i++) {
    const pm_node_t *p = ps->keywords.nodes[i];
    pm_constant_id_t name = PM_NODE_TYPE_P(p, PM_REQUIRED_KEYWORD_PARAMETER_NODE)
                              ? ((const pm_required_keyword_parameter_node_t *)p)->name
                              : ((const pm_optional_keyword_parameter_node_t *)p)->name;
    sp_PolyPolyHash_set(h, sp_box_sym(fx_sym(name)), *fx_local(f, n, name, 0));
  }
  if (!own) {
    sp_RbVal hv = sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
    sp_bivar_copy(kwrest, hv);
    kwrest = hv;
  }
  if (h->len == 0) {
    if (fx_kw_kept(kwrest)) {
      sp_PolyArray_push(out, kwrest);
      L.kwnone = kwrest.v.p;
    }
    return NULL;
  }
  sp_PolyArray_push(out, kwrest);
  return own ? kwrest.v.p : (void *)h;
}

static int fx_builtin_above(const char *cls, const char *name);
static sp_RbVal fx_super_call(FxFrame *f, const pm_node_t *n, const pm_arguments_node_t *args, int forward,
                                const pm_node_t *bnode, FxBlock *lit, sp_RbVal *holder);

/* The builtin method_missing: the error of the method that was missing. */
static __attribute__((noreturn)) void fx_super_of_hook(sp_RbVal self, int argc, sp_RbVal *argv, int why) {
  if (!argc) sp_raise_cls("ArgumentError", "no method name given");
  if (argv[0].tag != SP_TAG_SYM)
    sp_raise_cls("ArgumentError", sp_sprintf("method name must be a Symbol but %s is given", sp_poly_class_name(argv[0])));
  fx_no_method_args(self, sp_sym_to_s((sp_sym)argv[0].v.i), argc - 1, argv + 1, why);
}

/* A super that finds no method: method_missing, or a NoMethodError. A
   super from the method_missing hook does not call the hook again. */
static sp_RbVal fx_super_missing(sp_RbVal self, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk) {
  sp_RbVal out;
  if (!strcmp(name, "method_missing")) fx_super_of_hook(self, argc, argv, FX_MISS_SUPER);
  if (fx_method_missing(self, name, argc, argv, blk, FX_MISS_SUPER, &out)) return out;
  fx_trace_missing("super#", name, argc);
  fx_no_super(self, name, argc, argv);
}

/* Whether CRuby has a builtin method of name for a super in f. */
static int fx_super_has(const FxFrame *f, const char *name) {
  const FxClass *sk = f->self.tag == SP_TAG_CLASS ? fx_class_value(f->self) : NULL;
  return fx_super_has_builtin(sk ? fx_meta_of((FxClass *)sk) : fx_lookup_class(f->self), f->method, f->entry, f->gen, name);
}

/* super, and super with no arguments, which passes the parameters. Both
   pass the block of the method, unless the super has its own. */
static sp_RbVal fx_super(FxFrame *f, const pm_node_t *n, const pm_arguments_node_t *args, int forward,
                           const pm_node_t *bnode) {
  SP_GC_SAVE();
  if (!f->method) fx_unsupported(n, "super outside a method");
  FxBlock lit;
  sp_RbVal holder = sp_box_nil();
  SP_GC_ROOT_RBVAL(holder);
  uint64_t outer = f->fs->tr[f->depth].call;
  sp_RbVal v = fx_super_call(f, n, args, forward, bnode, &lit, &holder);
  L.kwhash = NULL;
  return fx_catch_break(f, outer, &lit, v);
}

/* The builtin initialize of an object of the program: an exception takes its message, a Struct or a Data its
   members */
static sp_RbVal fx_builtin_initialize(sp_RbVal self, int argc, sp_RbVal *argv, const FxBlock *blk) {
  if (fx_is_exc(self)) { fx_exc_init(self, argc, argv); return self; }
  else if (fx_arysub_of(self)) { fx_arysub_init(self, argc, argv, blk); return self; }
  else if (fx_hashsub_of(self)) { fx_hashsub_init(self, argc, argv, blk); return self; }
  else if (fx_strsub_of(self)) { fx_strsub_init(self, argc, argv, blk); return self; }
  else if (fx_timesub_of(self)) { fx_timesub_init(self, argc, argv, blk); return self; }
  else if (fx_is_fx_object(self) && fx_record_of(fx_class_of(self))) fx_record_init(self, argc, argv);
  else if (fx_is_fx_object(self) && fx_queue_kind(fx_class_of(self)) != 1) fx_queue_init(self, argc, argv, blk);
  else if (self.tag == SP_TAG_CLASS && fx_class_value(self)->mod_class) {
    if (argc > 0) fx_arity_error(argc, 0, 0, 0);
    if (blk) {
      sp_RbVal cv = self;
      SP_GC_ROOT_RBVAL(cv);
      fx_yield_under(blk, cv, fx_class_value(cv), 1, &cv);
    }
  } else if (argc > 0) fx_arity_error(argc, 0, 0, 0);
  return sp_box_nil();
}

/* The plain Times that dup and clone made and whose copy hook has not read
   its source yet: super from that hook is Time's initialize_copy, which
   fills a copy once. A ring, since a hook need not call super. */
static const void *fx_time_fresh[16];
static unsigned fx_time_fresh_n;

static void fx_time_fresh_drop(sp_RbVal t) {
  for (unsigned i = 0; i < 16; i++)
    if (fx_time_fresh[i] == t.v.p) fx_time_fresh[i] = NULL;
}

/* (a copy that is gone can have had the address, with a hook that did not call super) */
static void fx_time_fresh_add(sp_RbVal t) {
  fx_time_fresh_drop(t);
  fx_time_fresh[fx_time_fresh_n++ % 16] = t.v.p;
}

static void fx_time_copy_super(sp_RbVal self, sp_RbVal from) {
  unsigned i = 0;
  while (i < 16 && fx_time_fresh[i] != self.v.p) i++;
  if (i == 16) sp_raise_cls("TypeError", "already initialized Time");
  if (!fx_is_plain_time(from)) sp_raise_cls("TypeError", "initialize_copy should take same class object");
  if (from.v.p == self.v.p) sp_raise_cls("TypeError", "uninitialized Time");
  *(sp_Time *)self.v.p = *(const sp_Time *)from.v.p;
  fx_time_fresh[i] = NULL;
}

static sp_RbVal fx_super_call(FxFrame *f, const pm_node_t *n, const pm_arguments_node_t *args, int forward,
                                const pm_node_t *bnode, FxBlock *lit, sp_RbVal *holder) {
  SP_GC_SAVE();
  FX_ARGS(f, forward ? NULL : args, argc, argv, kw, ok);
  if (!ok) return sp_box_nil();
  const void *flagged = kw_flagged;   /* (a block argument can run other calls) */
  if (forward && f->method->kind == FX_M_PROC)
    sp_raise_cls("RuntimeError", "implicit argument passing of super from method defined by define_method() is "
                                 "not supported. Specify all arguments explicitly.");
  /* A super in a block reads the method's parameters. */
  FxFrame *mf = forward ? fx_method_frame(f) : NULL;
  const pm_parameters_node_t *ps = mf && mf->method->def ? mf->method->def->parameters : NULL;
  int fixed = forward && (!ps || (!ps->rest && !ps->posts.size && !ps->keywords.size && !ps->keyword_rest));
  int count = fixed && ps ? (int)(ps->requireds.size + ps->optionals.size) : 0;
  sp_RbVal slots[count ? count : 1];
  if (forward) {
    if (!fixed) argc_spread = sp_PolyArray_new();
    fx_flagged_kw = NULL;
    kw = fx_zsuper_args(mf, n, ps, argc_spread, slots);
    flagged = fx_flagged_kw;
    kw_none = L.kwnone;
    L.kwnone = NULL;
    argc = fixed ? count : (int)argc_spread->len - (kw_none != NULL);
    argv = fixed ? slots : argc_spread->data;
    if (fixed)
      for (int i = 0; i < argc; i++) _sp_gc_root_push(SP_GC_ENTRY_RBVAL(slots[i]));
  }
  /* the block after the arguments, as a call does: `super((s = :b; a), &s)`
     reads the s that the argument wrote */
  const FxBlock *blk = bnode ? fx_make_block(f, bnode, lit, holder) : f->block;
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  L.kwhash = kw;
  L.kwnone = kw_none;
  fx_flagged_kw = flagged;
  const FxMethod *m = f->method;
  /* a class value: the entries of its singleton class, which go on with
     those of Class or Module */
  FxClass *sk = f->self.tag == SP_TAG_CLASS ? fx_class_value(f->self) : NULL;
  const FxEntry *at = NULL;
  FxMethod *s = fx_find_super(sk ? fx_meta_of(sk) : fx_lookup_class(f->self), m, f->entry, f->gen, &at);
  if (s) return fx_invoke_at(s, at, f->self, argc, argv, blk);
  /* an undef at the entry at: no method after it answers, a builtin one
     neither */
  if (at) {
    const char *undef = sp_sym_to_s(m->orig != FX_NO_SYM ? m->orig : m->name);
    return fx_super_missing(f->self, undef, argc, argv, blk);
  }
  /* the builtin method of the name the method was written with, as the
     search above: an alias goes on to its first name */
  const char *name = sp_sym_to_s(m->orig != FX_NO_SYM ? m->orig : m->name);
  sp_RbVal out;
  /* the builtin method_missing: the error of the method that was missing;
     the builtin respond_to_missing?: false */
  if (!strcmp(name, "method_missing")) fx_super_of_hook(f->self, argc, argv, fx_fs()->mm_why);
  /* an instance of BasicObject with no builtin method of the name above:
     the defaults of Object are not its own */
  if (fx_is_fx_object(f->self) && !fx_is_a(f->self, L.object) && !fx_super_has(f, name))
    return fx_super_missing(f->self, name, argc, argv, blk);
  if (!strcmp(name, "respond_to_missing?")) return sp_box_bool(0);
  /* the builtin instance_variables_to_inspect: nil, each variable */
  if (!strcmp(name, "instance_variables_to_inspect") && argc == 0) return sp_box_nil();
  if (!strcmp(name, "initialize")) return fx_builtin_initialize(f->self, argc, argv, blk);
  if (fx_math_self(f->self, m, name, argc, argv, blk, &out)) return out;
  /* the builtin const_added does nothing, with a block or with none */
  if (f->self.tag == SP_TAG_CLASS && !strcmp(name, "const_added")) {
    if (argc != 1) fx_arity_error(argc, 1, 0, 0);
    return sp_box_nil();
  }
  /* the [] that the program gives to Array itself has none above it */
  if (sk && sk->cls_id < 0 && !strcmp(name, "[]") && !strcmp(sk->name, "Array") && !m->owner->is_module)
    return fx_super_missing(f->self, name, argc, argv, blk);
  /* a method that the program gives to a builtin class is in the place of the builtin one, so a super goes on past
     the class */
  if (!m->single && !m->owner->is_module && m->owner->cls_id < FX_CLS_BASE && !m->owner->singleton &&
      m->owner != L.object && !fx_super_has(f, name) && !fx_builtin_above(m->owner->name, name))
    return fx_super_missing(f->self, name, argc, argv, blk);
  /* Kernel#require_relative goes by the file that holds the super */
  if ((!strcmp(name, "to_enum") || !strcmp(name, "enum_for")) && fx_super_has(f, name))
    return fx_to_enum_b(f->self, argc, argv, blk);
  if (!strcmp(name, "require_relative") && fx_super_has(f, name)) {
    if (argc != 1) fx_arity_error(argc, 1, 0, 0);
    if (fx_load_call(n, f->self, 1, name, argc, argv, &out)) return out;
  }
  if (f->self.tag == SP_TAG_CLASS && fx_class_core(NULL, f->self, name, argc, argv, blk, &out)) return out;
  /* The default Class and Module hooks return nil, including with a block. */
  if (sk && argc == 1 && (fx_class_hook_name(sk, name) || !strcmp(name, "singleton_method_added")))
    return sp_box_nil();
  /* an object of the program: the defaults of Object, which do not call
     the hooks (to_s through a hook would call the program's to_s again) */
  if (fx_is_fx_object(f->self)) {
    /* Comparable must occur after the method that calls super. */
    if (argc == 1 && (!strcmp(name, "<") || !strcmp(name, "<=") || !strcmp(name, ">") ||
                      !strcmp(name, ">=") || !strcmp(name, "=="))) {
      const FxClass *k = fx_lookup_class(f->self), *cmp = fx_builtin("Comparable");
      for (const FxEntry *e = fx_super_start(k, m, f->entry, f->gen); e; e = fx_entry_up(e))
        if (!e->bare && e->mod == cmp && fx_comparable(name, f->self, argv[0], &out)) return out;
    }
    /* a Struct's or a Data's own method (each, to_a, select, ...) reads the members; the names of Enumerable alone
       go over the each of the object */
    /* (a Data that includes Enumerable answers to_h from Enumerable, which comes before Data's own) */
    const FxClass *rk = fx_record_of(fx_class_of(f->self));
    int data_enum_to_h = fx_data_enum_to_h(f->self, name);
    if (rk && !data_enum_to_h && (!fx_record_enum(name) || !strcmp(name, "select") || !strcmp(name, "filter")) &&
        fx_record_core(f->self, name, argc, argv, blk, &out))
      return out;
    /* Object#hash, by identity (a call by name would find the hash of the program again) */
    if (!rk && !strcmp(name, "hash") && fx_kernel_after(fx_lookup_class(f->self), m)) {
      if (argc) fx_arity_error(argc, 0, 0, 0);
      return sp_box_int(fx_identity_hash(f->self));
    }
    if ((!strcmp(name, "extend") || !strcmp(name, "define_singleton_method")) &&
        fx_super_has(f, name) && fx_singleton_core(f->self, name, argc, argv, blk, &out))
      return out;
    /* a method of Enumerable, over the each of the object */
    if (fx_enum_core(f->self, name, argc, argv, blk, &out)) return out;
    /* (a record whose class has no each of the program: the members) */
    if (rk && !data_enum_to_h && fx_record_core(f->self, name, argc, argv, blk, &out)) return out;
    if (fx_queue_delegate(f->self, name, argc, argv, blk, &out)) return out;
    /* the methods of Kernel and BasicObject that take the block: tap and then, instance_eval and instance_exec,
       loop and catch, define_singleton_method, and send and its kin */
    if (blk && fx_kernel_drops_block(name)) blk = NULL;
    if (blk && fx_super_has(f, name)) {
      if (argc >= 1 && (!strcmp(name, "send") || !strcmp(name, "__send__") || !strcmp(name, "public_send")))
        return fx_send_v(f->self, fx_name_arg(argv[0]), argc - 1, argv + 1, blk, name[0] == 'p' ? 2 : 0, NULL);
      if (fx_iter(f->self, name, argc, argv, blk, &out) || fx_eval_block(f->self, name, argc, argv, blk, &out) ||
          fx_kernel_block(f, name, argc, argv, blk, &out) || fx_singleton_core(f->self, name, argc, argv, blk, &out))
        return out;
      if (!fx_object_no_block(name)) fx_gap(sp_sprintf("super with a block to the builtin %s", name));
      blk = NULL;
    }
    if (fx_object_core(f->self, name, argc, argv, &out)) return out;
  } else if (fx_bsub_tail(f->self) && (argc == 1 ? !strcmp(name, "<=>") || !strcmp(name, "==") || !strcmp(name, "eql?")
                                                 : argc == 0 && !strcmp(name, "hash"))) {
    /* the builtin operator reads the values: on the instance it would run
       the operator of the program again */
    FxFrameStack *fs = fx_fs();
    const void *saved[2] = { fs->plain[0], fs->plain[1] };
    const int depth = fs->depth;
    FX_TRY_PUSH();
    if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
      fs->plain[0] = f->self.v.p;
      fs->plain[1] = argc && fx_bsub_tail(argv[0]) ? argv[0].v.p : NULL;
      fx_plain_live++;
      int done = fx_builtin_call(f->self, name, argc, argv, NULL, &out);
      sp_exc_top--;
      fx_plain_live--;
      fs->plain[0] = saved[0];
      fs->plain[1] = saved[1];
      if (done) return out;
    } else {
      FX_TRY_LANDED(depth);
      fx_plain_live--;
      fs->plain[0] = saved[0];
      fs->plain[1] = saved[1];
      if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
      fx_reraise(fx_caught());
    }
  } else if (fx_builtin_call(f->self, name, argc, argv, blk, &out)) {
    return out;
  } else if (blk && !fx_kernel_drops_block(name) && fx_super_has(f, name)) {
    /* the method that CRuby finds is not a builtin one that Fluxpinel
       knows (a method of a module that a singleton class includes) */
    fx_gap(sp_sprintf("super with a block to the builtin %s", name));
  }
  /* a function of Kernel (warn, puts, ...): the super of a method of a
     module that Kernel or Object prepends, as prism's polyfill of warn; a
     BasicObject has no Kernel */
  if ((!blk || fx_kernel_drops_block(name)) && !fx_basic_only(f->self, name)) {
    if (fx_kernel(name, argc, argv, &out)) return out;
    if ((!strcmp(name, "require") || !strcmp(name, "load")) &&
        fx_load_call(NULL, f->self, 1, name, argc, argv, &out))
      return out;
  }
  /* initialize_copy and its kin of Object do nothing: a super from the
     program's answers the object */
  int tsub = fx_timesub_of(f->self) != NULL;
  /* (initialize_copy of a Time is Time's own, so not that of a plain one) */
  const int ptime = fx_is_plain_time(f->self) && strcmp(name, "initialize_copy");
  if ((fx_is_fx_object(f->self) || fx_is_array(f->self) || fx_is_hash(f->self) || fx_is_string(f->self) || fx_is_md(f->self) || tsub ||
       ptime) &&
      (!strcmp(name, "initialize_copy") || !strcmp(name, "initialize_dup") || !strcmp(name, "initialize_clone"))) {
    /* one argument, and for initialize_clone the keywords of clone after it */
    int ckw = argc == 2 && !strcmp(name, "initialize_clone") && fx_is_hash(argv[1]) && argv[1].v.p == L.kwhash;
    if (argc != 1 && !ckw) sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 1)", argc));
    if (ckw) fx_clone_kwargs(argv[1]);
    /* initialize_dup and initialize_clone of Object call initialize_copy */
    /* (the copy of an Array, a Hash, a String or a MatchData ends in its builtin initialize_copy, which replaces the contents) */
    if (name[12] != 'o' && ((!fx_is_fx_object(f->self) && !tsub && !ptime) || fx_find_method(fx_lookup_class(f->self), sp_sym_intern("initialize_copy")) ||
                            ((tsub || ptime) && fx_undef_in(fx_lookup_class(f->self), sp_sym_intern("initialize_copy"), 0))))
      fx_send(f->self, "initialize_copy", 1, argv);
    else if (tsub) fx_timesub_copy_init(f->self, argv[0]);
    else if (ptime) fx_time_copy_super(f->self, argv[0]);
    return f->self;
  }
  /* the same of a class or a module, for the copy that clone and dup make */
  if (f->self.tag == SP_TAG_CLASS && argc >= 1 &&
      (!strcmp(name, "initialize_copy") || !strcmp(name, "initialize_dup") || !strcmp(name, "initialize_clone"))) {
    if (name[12] != 'o' && fx_find_hook(f->self, "initialize_copy"))
      fx_send(f->self, "initialize_copy", 1, argv);
    return f->self;
  }
  /* the hooks of BasicObject for a singleton method do the same on any
     receiver, but from a method that the program gives to BasicObject
     itself: no hook is after that one */
  if (argc == 1 && (m->single || m->owner->cls_id >= FX_CLS_BASE || strcmp(m->owner->name, "BasicObject")) &&
      (!strcmp(name, "singleton_method_added") || !strcmp(name, "singleton_method_removed") ||
       !strcmp(name, "singleton_method_undefined")))
    return sp_box_nil();
  if (!strcmp(name, "<=>") && fx_super_has(f, name)) return fx_object_cmp(f->self, argc, argv);
  if (fx_super_has(f, name)) {
    if (fx_singleton_query(f->self, name, argc, argv, &out)) return out;
    /* a builtin method that Fluxpinel lacks */
    fx_trace_missing("super#", name, argc);
    fx_no_super(f->self, name, argc, argv);
  }
  L.kwhash = kw;
  fx_flagged_kw = flagged;
  return fx_super_missing(f->self, name, argc, argv, blk);
}

/* ---- control flow ---- */

/* ---- the fill of the kernel (docs/design.md, section 3.3.19) ----

   A binary of `xpin build` reads each source file of its kernel once more,
   in fill mode (fx_fill_kernel, load.c). The table of the kernel has no
   row for some methods of a class: a method with a keyword parameter, and
   a private method. Fill mode defines those methods from the source, so
   the walker runs them on the object of the kernel. It runs nothing else
   of the file: a statement that is not a class body, a def or a call of
   visibility has its effect in the kernel already. */

static int fx_fill;   /* a source of the kernel runs in fill mode */

/* A method of the fill, for the list of FLUXPINEL_FILLS. kind is 'i' for
   an instance method, 's' for a method of the class, and 'n' for an
   initialize whose class the walker cannot make (no row of `new`). */
typedef struct {
  const char *cls, *name, *file;
  int line, kind, writes;
} FxFill;
static FxFill *fx_fills;
static int fx_nfills, fx_fills_cap;

static bool fx_fill_writes_visit(const pm_node_t *n, void *data) {
  switch (PM_NODE_TYPE(n)) {
  case PM_INSTANCE_VARIABLE_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_OPERATOR_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_OR_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_AND_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_TARGET_NODE:
    *(int *)data = 1;
    return false;
  default:
    return true;
  }
}

static void fx_fill_note(FxClass *k, const pm_def_node_t *d, int kind) {
  if (fx_nfills == fx_fills_cap) {
    fx_fills_cap = fx_fills_cap ? fx_fills_cap * 2 : 16;
    fx_fills = realloc(fx_fills, sizeof *fx_fills * (size_t)fx_fills_cap);
  }
  int writes = 0;
  if (d->body) pm_visit_node(d->body, fx_fill_writes_visit, &writes);
  fx_fills[fx_nfills++] = (FxFill){ k->name, strdup(sp_sym_to_s(fx_sym(d->name))), fx_source_of(&d->base)->real,
                                    fx_line(&d->base), kind, writes };
}

/* Whether the kernel has the method as native code. */
static int fx_fill_native(FxClass *k, sp_sym name, int single) {
  FxMethod *m = fx_table_get(single ? &k->smethods : &k->methods, name);
  return m && (m->kind == FX_M_EXTM || m->kind == FX_M_ENTRY);
}

/* Whether the def has a keyword parameter (k:, k: 1 or **rest). */
static __attribute__((unused)) int fx_fill_keywords(const pm_def_node_t *d) {
  const pm_parameters_node_t *p = d->parameters;
  if (!p) return 0;
  return p->keywords.size > 0 || (p->keyword_rest && PM_NODE_TYPE_P(p->keyword_rest, PM_KEYWORD_REST_PARAMETER_NODE));
}

/* Whether the node names state of the top level that the kernel keeps in
   C variables of its own, so the walker has another copy of it: an
   instance variable of main, or a global variable. A read of a global
   that the walker takes from the runtime ($stdout, $0) is no such node. */
static bool fx_fill_state_visit(const pm_node_t *n, void *data) {
  static const char *const shared[] = { "$stdout", "$stderr", "$stdin", "$?", "$$", "$0", "$PROGRAM_NAME",
                                        "$LOAD_PATH", "$:", "$-I", "$LOADED_FEATURES", "$\"" };
  switch (PM_NODE_TYPE(n)) {
  case PM_GLOBAL_VARIABLE_READ_NODE: {
    const char *name = sp_sym_to_s(fx_sym(((const pm_global_variable_read_node_t *)n)->name));
    for (size_t i = 0; i < sizeof shared / sizeof shared[0]; i++)
      if (!strcmp(name, shared[i])) return true;
    *(int *)data = 1;
    return false;
  }
  case PM_GLOBAL_VARIABLE_WRITE_NODE:
  case PM_GLOBAL_VARIABLE_OPERATOR_WRITE_NODE:
  case PM_GLOBAL_VARIABLE_OR_WRITE_NODE:
  case PM_GLOBAL_VARIABLE_AND_WRITE_NODE:
  case PM_GLOBAL_VARIABLE_TARGET_NODE:
  case PM_INSTANCE_VARIABLE_READ_NODE:
  case PM_INSTANCE_VARIABLE_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_OPERATOR_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_OR_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_AND_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_TARGET_NODE:
    *(int *)data = 1;
    return false;
  default:
    return true;
  }
}

/* Whether fill mode defines a def of the top level of a file of the
   kernel. The kernel has the method as a C function with no row in a
   table, so the walker calls a copy of its own, a private method of
   Object. A method that names state of the top level stays undefined:
   its copy would read another value than the native method does. The
   list has such a method with the kind 'g'. */
static int fx_fill_wants_top(const pm_def_node_t *d) {
  int state = 0;
  if (d->parameters) pm_visit_node((const pm_node_t *)d->parameters, fx_fill_state_visit, &state);
  if (d->body) pm_visit_node(d->body, fx_fill_state_visit, &state);
  /* The last def of a name is the method of the kernel. The list has one
     row for the name, that of the last def: the row of an earlier def
     goes. When fill mode leaves this def, the copy of an earlier def
     goes too. */
  const char *name = sp_sym_to_s(fx_sym(d->name));
  int copy = 0;
  for (int i = 0; i < fx_nfills;) {
    if (fx_fills[i].cls != L.object->name || strcmp(fx_fills[i].name, name)) { i++; continue; }
    if (fx_fills[i].kind == 'i') copy = 1;
    for (int j = i; j + 1 < fx_nfills; j++) fx_fills[j] = fx_fills[j + 1];
    fx_nfills--;
  }
  if (state && copy) fx_remove_method(L.object, 0, fx_sym(d->name));
  fx_fill_note(L.object, d, state ? 'g' : 'i');
  return !state;
}

/* Whether fill mode defines the def: a method of a class of the kernel
   that the table does not have, or a method of the top level. It notes
   the method for the list. */
static int fx_fill_wants(FxFrame *f, const pm_def_node_t *d) {
  FxClass *k;
  int single;
  if (d->receiver) {
    if (!PM_NODE_TYPE_P(d->receiver, PM_SELF_NODE)) return 0;
    k = fx_class_value(f->self);
    single = 1;
  } else {
    k = f->definee ? f->definee : f->cref;
    single = f->singleton_defs == 1;
  }
  /* fill mode enters no body of Object, so the frame is the top level */
  if (k == L.object && !d->receiver) return fx_fill_wants_top(d);
  if (!k || !fx_kernel_cls(k->cls_id)) return 0;
  sp_sym name = fx_sym(d->name);
  /* A method with a keyword parameter has no row, or a row that takes
     the keywords as one positional Hash (a method whose keywords are all
     required). The fill defines it in both cases. A kernel of a spinel
     with the rows of the keywords (FX_EXT_KW, Makefile) has a row that
     works, also for `new`, and the fill leaves the method to it. */
#ifdef FX_EXT_KW
  int kw = 0;
#else
  int kw = fx_fill_keywords(d);
#endif
  /* initialize runs in `new` of the kernel. With a keyword parameter,
     `new` has no row that works, the walker cannot make the object, and
     a def of initialize does not change that. */
  if (!single && !strcmp(sp_sym_to_s(name), "initialize")) {
    if (kw || !fx_fill_native(k, sp_sym_intern("new"), 1)) fx_fill_note(k, d, 'n');
    return 0;
  }
  if (!kw) {
    if (fx_fill_native(k, name, single)) return 0;
    /* after module_function, the def is the method of the module too */
    if (f->singleton_defs == 2 && fx_fill_native(k, name, 1)) return 0;
  }
  fx_fill_note(k, d, single || f->singleton_defs == 2 ? 's' : 'i');
  return 1;
}

/* Whether the call is `private`, `public`, ... with no receiver. */
static int fx_fill_vis_call(const pm_call_node_t *c) {
  static const char *const names[] = { "private", "public", "protected", "module_function", "private_class_method",
                                       "public_class_method" };
  if (c->receiver || c->block) return 0;
  const char *name = sp_sym_to_s(fx_sym(c->name));
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
    if (!strcmp(name, names[i])) return 1;
  return 0;
}

/* Whether each argument of the call of visibility is the Symbol of a
   method that the fill defined in the class of the frame. */
static int fx_fill_vis_args(FxFrame *f, const pm_call_node_t *c) {
  FxClass *k = f->definee ? f->definee : f->cref;
  const pm_node_list_t *args = &c->arguments->arguments;
  int single = f->singleton_defs == 1 || strstr(sp_sym_to_s(fx_sym(c->name)), "class_method") != NULL;
  for (size_t i = 0; i < args->size; i++) {
    if (!PM_NODE_TYPE_P(args->nodes[i], PM_SYMBOL_NODE)) return 0;
    sp_RbVal s = fx_eval(f, args->nodes[i]);
    FxMethod *m = fx_table_get(single ? &k->smethods : &k->methods, (sp_sym)s.v.i);
    if (!m || m->kind != FX_M_DEF) return 0;
  }
  return 1;
}

/* The statements of the top level or of a class body, in fill mode. */
static sp_RbVal fx_fill_stmts(FxFrame *f, const pm_statements_node_t *s) {
  for (size_t i = 0; i < s->body.size && L.ctl == FX_CTL_NONE; i++) {
    const pm_node_t *n = s->body.nodes[i];
    f->fs->tr[f->depth].at = n;
    switch (PM_NODE_TYPE(n)) {
    case PM_CLASS_NODE:
    case PM_MODULE_NODE:
      fx_eval(f, n);   /* fx_class_def enters a class of the kernel only */
      break;
    case PM_SINGLETON_CLASS_NODE: {
      FxClass *k = fx_class_value(f->self);
      if (PM_NODE_TYPE_P(((const pm_singleton_class_node_t *)n)->expression, PM_SELF_NODE) && k && fx_kernel_cls(k->cls_id))
        fx_eval(f, n);
      break;
    }
    case PM_DEF_NODE:
      if (fx_fill_wants(f, (const pm_def_node_t *)n)) fx_define(f, (const pm_def_node_t *)n);
      break;
    case PM_CALL_NODE: {
      const pm_call_node_t *c = (const pm_call_node_t *)n;
      if (!fx_fill_vis_call(c)) break;
      size_t argc = c->arguments ? c->arguments->arguments.size : 0;
      if (argc == 0) {
        fx_eval(f, n);   /* the visibility of the defs that follow */
      } else if (argc == 1 && PM_NODE_TYPE_P(c->arguments->arguments.nodes[0], PM_DEF_NODE)) {
        /* private def m: the call defines the method, then hides it */
        if (fx_fill_wants(f, (const pm_def_node_t *)c->arguments->arguments.nodes[0])) fx_eval(f, n);
      } else if (fx_fill_vis_args(f, c)) {
        fx_eval(f, n);
      }
      break;
    }
    default:
      break;
    }
  }
  return sp_box_nil();
}

static sp_RbVal fx_eval_stmts(FxFrame *f, const pm_statements_node_t *s) {
  sp_RbVal v = sp_box_nil();
  if (!s) return v;
  if (fx_fill) return fx_fill_stmts(f, s);
  for (size_t i = 0; i < s->body.size; i++) {
    f->fs->tr[f->depth].at = s->body.nodes[i];
    v = fx_eval(f, s->body.nodes[i]);
    if (L.ctl != FX_CTL_NONE) break;
  }
  return v;
}

/* while and until. post is set for `begin ... end while c`, whose body
   runs once before the first test. A redo runs the body again with no
   test. */
static sp_RbVal fx_while(FxFrame *f, const pm_node_t *pred, const pm_statements_node_t *body, int until,
                         int post) {
  for (int first = 1;; first = 0) {
    /* a back-edge lets another green thread run, as in AOT code */
    fx_poll();
    if (!(post && first)) {
      sp_RbVal c = fx_eval(f, pred);
      if (L.ctl != FX_CTL_NONE) return sp_box_nil();
      if (sp_poly_truthy(c) == until) return sp_box_nil();
    }
    do {
      if (L.ctl == FX_CTL_REDO) L.ctl = FX_CTL_NONE;
      fx_eval_stmts(f, body);
    } while (L.ctl == FX_CTL_REDO);
    if (L.ctl == FX_CTL_BREAK) { L.ctl = FX_CTL_NONE; return L.ctl_val; }
    if (L.ctl == FX_CTL_NEXT) { L.ctl = FX_CTL_NONE; continue; }
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  }
}

/* for x in c: each of c with a block of C. The index and the locals of the
   body are those of the scope, as in CRuby. A break ends the each, and
   answers its value; the loop answers what each answers. */
static int fx_mw_prepare(FxFrame *f, const pm_node_t *t, sp_PolyArray *pre);
static void fx_mw_assign(FxFrame *f, const pm_node_t *t, sp_RbVal v, sp_PolyArray *pre, sp_int *pi);

typedef struct {
  FxFrame *f;
  const pm_for_node_t *n;
  const FxBlock *self;
} FxFor;

static sp_RbVal fx_for_step(void *ctx, int argc, sp_RbVal *argv) {
  SP_GC_SAVE();
  FxFor *w = (FxFor *)ctx;
  /* as the parameters of a block: one index takes the first value that
     each yields, and `for a, b` takes them all */
  sp_RbVal v = argc >= 1 ? argv[0] : sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  if (argc > 1 && PM_NODE_TYPE_P(w->n->index, PM_MULTI_TARGET_NODE)) {
    sp_PolyArray *p = sp_PolyArray_new();
    v = sp_box_poly_array(p);
    for (int i = 0; i < argc; i++) sp_PolyArray_push(p, argv[i]);
  }
  sp_PolyArray *pre = sp_PolyArray_new();
  SP_GC_ROOT(pre);
  if (!fx_mw_prepare(w->f, w->n->index, pre)) return sp_box_nil();
  sp_int pi = 0;
  fx_mw_assign(w->f, w->n->index, v, pre, &pi);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  do {
    if (L.ctl == FX_CTL_REDO) L.ctl = FX_CTL_NONE;
    fx_eval_stmts(w->f, w->n->statements);
  } while (L.ctl == FX_CTL_REDO);
  if (L.ctl == FX_CTL_NEXT) L.ctl = FX_CTL_NONE;
  if (L.ctl == FX_CTL_BREAK) {
    L.ctl = FX_CTL_BREAK_BLOCK;
    L.ctl_target = w->self;
  }
  return sp_box_nil();
}

static sp_RbVal fx_for(FxFrame *f, const pm_for_node_t *n) {
  sp_RbVal c = fx_eval(f, n->collection);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  SP_GC_ROOT_RBVAL(c);
  FxFor w = { .f = f, .n = n };
  FxBlock cb = { .cfn = fx_for_step, .ctx = &w };
  w.self = &cb;
  sp_RbVal v = fx_send_b(c, "each", 0, NULL, &cb);
  if (L.ctl == FX_CTL_BREAK_BLOCK && L.ctl_target == &cb) {
    L.ctl = FX_CTL_NONE;
    return L.ctl_val;
  }
  return v;
}

/* Whether the value v of a when clause takes the subject: v === subject,
   or v itself for a case with no subject. */
static int fx_when_hit(sp_RbVal v, const sp_RbVal *subject) {
  if (!subject) return sp_poly_truthy(v);
  sp_RbVal s = *subject, out;
  if (fx_fast_eqq(v, s, &out)) return sp_poly_truthy(out);
  return sp_poly_truthy(fx_send(v, "===", 1, &s));
}

/* case / when: the first when with a value that takes the subject runs,
   else the else clause. A splat (`when *list`) tests each element. */
static sp_RbVal fx_case(FxFrame *f, const pm_case_node_t *c) {
  SP_GC_SAVE();
  sp_RbVal subject = sp_box_nil(), v = sp_box_nil();
  SP_GC_ROOT_RBVAL(subject);
  SP_GC_ROOT_RBVAL(v);
  if (c->predicate) {
    subject = fx_eval(f, c->predicate);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  }
  const sp_RbVal *sp = c->predicate ? &subject : NULL;
  for (size_t i = 0; i < c->conditions.size; i++) {
    const pm_when_node_t *w = (const pm_when_node_t *)c->conditions.nodes[i];
    for (size_t j = 0; j < w->conditions.size; j++) {
      const pm_node_t *cn = w->conditions.nodes[j];
      int hit = 0;
      if (PM_NODE_TYPE_P(cn, PM_SPLAT_NODE)) {
        sp_PolyArray *list = sp_PolyArray_new();
        SP_GC_ROOT(list);
        v = fx_eval(f, ((const pm_splat_node_t *)cn)->expression);
        if (L.ctl != FX_CTL_NONE) return sp_box_nil();
        fx_spread(list, v);
        for (sp_int k = 0; k < list->len && !hit; k++) hit = fx_when_hit(list->data[k], sp);
      } else {
        v = fx_eval(f, cn);
        if (L.ctl != FX_CTL_NONE) return sp_box_nil();
        hit = fx_when_hit(v, sp);
      }
      if (hit) return fx_eval_stmts(f, w->statements);
    }
  }
  return c->else_clause ? fx_eval(f, (const pm_node_t *)c->else_clause) : sp_box_nil();
}

/* The state of one pattern match. With want set (a single pattern: `=>`,
   or a case/in with one `in` and no else), why keeps the check that failed
   last, for the message of NoMatchingPatternError, as CRuby gives it. */
typedef struct {
  int want;
  int key_missing;  /* why is a missing key: NoMatchingPatternKeyError */
  const char *why;
} FxPat;

/* a ++ b ++ c, in one allocation. The arguments stay rooted across it, so
   a long inspect survives. */
static const char *fx_cat3(const char *a, const char *b, const char *c) {
  SP_GC_ROOT_STR(a);
  SP_GC_ROOT_STR(b);
  SP_GC_ROOT_STR(c);
  size_t la = strlen(a), lb = strlen(b), lc = strlen(c);
  char *s = sp_str_alloc(la + lb + lc);
  memcpy(s, a, la);
  memcpy(s + la, b, lb);
  memcpy(s + la + lb, c, lc);
  s[la + lb + lc] = 0;
  return s;
}

static int fx_pat_fail(FxPat *p, const char *why, int key) {
  p->why = why;
  p->key_missing = key;
  return 0;
}

/* "<inspect of v><tail>", for a check on one value. */
static int fx_pat_fail_on(FxPat *p, sp_RbVal v, const char *tail) {
  if (!p->want) return 0;
  const char *s = sp_poly_inspect(v);
  return fx_pat_fail(p, fx_cat3(s, tail, ""), 0);
}

/* A value pattern (a literal, a constant, a Range, a pin, ...): pat === v. */
static int fx_pat_value(FxFrame *f, FxPat *p, const pm_node_t *n, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  sp_RbVal pv = fx_eval(f, n);
  if (L.ctl != FX_CTL_NONE) return 0;
  SP_GC_ROOT_RBVAL(pv);
  sp_RbVal arg = v;
  if (sp_poly_truthy(fx_send(pv, "===", 1, &arg))) return 1;
  if (!p->want) return 0;
  const char *a = sp_poly_inspect(pv);
  SP_GC_ROOT(a);
  const char *b = sp_poly_inspect(v);
  SP_GC_ROOT(b);
  return fx_pat_fail(p, fx_cat3(fx_cat3(a, " === ", b), " does not return true", ""), 0);
}

static int fx_pattern(FxFrame *f, FxPat *p, const pm_node_t *n, sp_RbVal v);

/* The Array that v.deconstruct gives, or nil when v has no deconstruct.
   An Array is its own. */
static sp_RbVal fx_pat_deconstruct(FxPat *p, sp_RbVal v) {
  if (fx_is_array_value(v) && !fx_bsub_has(v, "deconstruct")) return v;
  SP_GC_ROOT_RBVAL(v);
  if (!sp_poly_truthy(fx_respond_to(v, sp_box_sym(sp_sym_intern("deconstruct")), sp_box_bool(0)))) {
    fx_pat_fail_on(p, v, " does not respond to #deconstruct");
    return sp_box_nil();
  }
  sp_RbVal d = fx_send(v, "deconstruct", 0, NULL);
  if (!fx_is_array_value(d)) sp_raise_cls("TypeError", "deconstruct must return Array");
  return d;
}

/* Matches the elements [from, from + list->size) of the Array d. */
static int fx_pat_elems(FxFrame *f, FxPat *p, const pm_node_list_t *list, sp_RbVal d, sp_int from) {
  for (size_t i = 0; i < list->size; i++)
    if (!fx_pattern(f, p, list->nodes[i], sp_poly_arr_get(d, from + (sp_int)i))) return 0;
  return 1;
}

/* Binds the splat `*name` to the elements [from, to) of the Array d. A
   splat with no name, or an implicit rest (`in a,`), binds nothing. */
static void fx_pat_rest(FxFrame *f, const pm_node_t *rest, sp_RbVal d, sp_int from, sp_int to) {
  if (!rest || !PM_NODE_TYPE_P(rest, PM_SPLAT_NODE)) return;
  const pm_node_t *t = ((const pm_splat_node_t *)rest)->expression;
  if (!t) return;
  SP_GC_ROOT_RBVAL(d);
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (sp_int i = from; i < to; i++) sp_PolyArray_push(a, sp_poly_arr_get(d, i));
  const pm_local_variable_target_node_t *x = (const pm_local_variable_target_node_t *)t;
  *fx_local(f, t, x->name, x->depth) = sp_box_poly_array(a);
}

/* [a, *rest, b] and Const(a, b): the constant takes v, then the elements
   of v.deconstruct take the patterns. */
static int fx_pat_array(FxFrame *f, FxPat *p, const pm_array_pattern_node_t *n, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  if (n->constant && !fx_pat_value(f, p, n->constant, v)) return 0;
  sp_RbVal d = fx_pat_deconstruct(p, v);
  if (d.tag == SP_TAG_NIL) return 0;
  SP_GC_ROOT_RBVAL(d);
  sp_int len = sp_poly_length(d), pre = (sp_int)n->requireds.size, post = (sp_int)n->posts.size;
  if (n->rest ? len < pre + post : len != pre + post) {
    if (!p->want) return 0;
    const char *s = sp_poly_inspect(d);
    SP_GC_ROOT(s);
    return fx_pat_fail(p, fx_cat3(s, sp_sprintf(" length mismatch (given %lld, expected %lld%s)", (long long)len,
                                                (long long)(pre + post), n->rest ? "+" : ""), ""), 0);
  }
  if (!fx_pat_elems(f, p, &n->requireds, d, 0)) return 0;
  if (!fx_pat_elems(f, p, &n->posts, d, len - post)) return 0;
  fx_pat_rest(f, n->rest, d, pre, len - post);
  return 1;
}

/* [*, a, b, *]: the first run of elements that takes the patterns. */
static int fx_pat_find(FxFrame *f, FxPat *p, const pm_find_pattern_node_t *n, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  if (n->constant && !fx_pat_value(f, p, n->constant, v)) return 0;
  sp_RbVal d = fx_pat_deconstruct(p, v);
  if (d.tag == SP_TAG_NIL) return 0;
  SP_GC_ROOT_RBVAL(d);
  sp_int len = sp_poly_length(d), k = (sp_int)n->requireds.size;
  if (len < k) {
    if (!p->want) return 0;
    const char *s = sp_poly_inspect(d);
    SP_GC_ROOT(s);
    return fx_pat_fail(p, fx_cat3(s, sp_sprintf(" length mismatch (given %lld, expected %lld+)", (long long)len,
                                                (long long)k), ""), 0);
  }
  /* a failed try is not the reason: the message names the find pattern */
  int want = p->want;
  p->want = 0;
  for (sp_int at = 0; at + k <= len; at++) {
    int hit = fx_pat_elems(f, p, &n->requireds, d, at);
    if (L.ctl != FX_CTL_NONE) { p->want = want; return 0; }
    if (hit) {
      p->want = want;
      fx_pat_rest(f, (const pm_node_t *)n->left, d, 0, at);
      fx_pat_rest(f, n->right, d, at + k, len);
      return 1;
    }
  }
  p->want = want;
  return fx_pat_fail_on(p, d, " does not match to find pattern");
}

/* {a:, b: pat, **rest} and Const(a:): the constant takes v, then
   v.deconstruct_keys gives a Hash. Each key must be there, and its value
   takes the pattern. `**rest` binds the other pairs, and `**nil` wants
   none. A Hash is its own deconstruct_keys. */
static int fx_pat_hash(FxFrame *f, FxPat *p, const pm_hash_pattern_node_t *n, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  if (n->constant && !fx_pat_value(f, p, n->constant, v)) return 0;
  const pm_node_t *rest = n->rest;
  int named_rest = rest && PM_NODE_TYPE_P(rest, PM_ASSOC_SPLAT_NODE) && ((const pm_assoc_splat_node_t *)rest)->value;
  sp_RbVal d = v;
  SP_GC_ROOT_RBVAL(d);
  if (!fx_is_hash(v) || fx_bsub_has(v, "deconstruct_keys")) {
    if (!sp_poly_truthy(fx_respond_to(v, sp_box_sym(sp_sym_intern("deconstruct_keys")), sp_box_bool(0))))
      return fx_pat_fail_on(p, v, " does not respond to #deconstruct_keys");
    /* the keys of the pattern, or nil for `**rest` and for no keys, as in
       CRuby: a Struct answers all its members for nil */
    sp_RbVal keys = sp_box_nil();
    SP_GC_ROOT_RBVAL(keys);
    if (!named_rest && n->elements.size > 0) {
      sp_PolyArray *a = sp_PolyArray_new();
      keys = sp_box_poly_array(a);
      for (size_t i = 0; i < n->elements.size; i++) {
        sp_RbVal k = fx_eval(f, ((const pm_assoc_node_t *)n->elements.nodes[i])->key);
        if (L.ctl != FX_CTL_NONE) return 0;
        sp_PolyArray_push(a, k);
      }
    }
    d = fx_send(v, "deconstruct_keys", 1, &keys);
    if (!fx_is_hash(d)) sp_raise_cls("TypeError", "deconstruct_keys must return Hash");
  }
  if (n->elements.size == 0 && !rest) {
    if (sp_poly_truthy(fx_send(d, "empty?", 0, NULL))) return 1;
    return fx_pat_fail_on(p, d, " is not empty");
  }
  sp_RbVal left = sp_box_nil();
  SP_GC_ROOT_RBVAL(left);
  if (rest) left = fx_send(d, "dup", 0, NULL);
  for (size_t i = 0; i < n->elements.size; i++) {
    const pm_assoc_node_t *a = (const pm_assoc_node_t *)n->elements.nodes[i];
    sp_RbVal k = fx_eval(f, a->key);
    if (L.ctl != FX_CTL_NONE) return 0;
    SP_GC_ROOT_RBVAL(k);
    if (!sp_poly_truthy(fx_send(d, "key?", 1, &k))) {
      if (!p->want) return 0;
      const char *s = sp_poly_inspect(k);
      return fx_pat_fail(p, fx_cat3("key not found: ", s, ""), 1);
    }
    sp_RbVal e = fx_send(d, "[]", 1, &k);
    if (!fx_pattern(f, p, a->value, e)) return 0;
    if (rest) fx_send(left, "delete", 1, &k);
  }
  if (named_rest) return fx_pattern(f, p, ((const pm_assoc_splat_node_t *)rest)->value, left);
  if (rest && PM_NODE_TYPE_P(rest, PM_NO_KEYWORDS_PARAMETER_NODE) &&
      !sp_poly_truthy(fx_send(left, "empty?", 0, NULL))) {
    if (!p->want) return 0;
    const char *s = sp_poly_inspect(left);
    return fx_pat_fail(p, fx_cat3("rest of ", s, " is not empty"), 0);
  }
  return 1;
}

/* Whether v takes the pattern n. A name in the pattern binds as the match
   goes, as in CRuby. Answers 0 also when a jump is pending. */
static int fx_pattern(FxFrame *f, FxPat *p, const pm_node_t *n, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  switch (PM_NODE_TYPE(n)) {
  case PM_LOCAL_VARIABLE_TARGET_NODE: {
    const pm_local_variable_target_node_t *x = (const pm_local_variable_target_node_t *)n;
    *fx_local(f, n, x->name, x->depth) = v;
    return 1;
  }
  case PM_IMPLICIT_NODE:
    return fx_pattern(f, p, ((const pm_implicit_node_t *)n)->value, v);
  case PM_CAPTURE_PATTERN_NODE: {
    const pm_capture_pattern_node_t *c = (const pm_capture_pattern_node_t *)n;
    if (!fx_pattern(f, p, c->value, v)) return 0;
    *fx_local(f, (const pm_node_t *)c->target, c->target->name, c->target->depth) = v;
    return 1;
  }
  case PM_ALTERNATION_PATTERN_NODE: {
    const pm_alternation_pattern_node_t *a = (const pm_alternation_pattern_node_t *)n;
    if (fx_pattern(f, p, a->left, v)) return 1;
    if (L.ctl != FX_CTL_NONE) return 0;
    return fx_pattern(f, p, a->right, v);
  }
  case PM_PINNED_VARIABLE_NODE:
    return fx_pat_value(f, p, ((const pm_pinned_variable_node_t *)n)->variable, v);
  case PM_PINNED_EXPRESSION_NODE:
    return fx_pat_value(f, p, ((const pm_pinned_expression_node_t *)n)->expression, v);
  case PM_ARRAY_PATTERN_NODE:
    return fx_pat_array(f, p, (const pm_array_pattern_node_t *)n, v);
  case PM_FIND_PATTERN_NODE:
    return fx_pat_find(f, p, (const pm_find_pattern_node_t *)n, v);
  case PM_HASH_PATTERN_NODE:
    return fx_pat_hash(f, p, (const pm_hash_pattern_node_t *)n, v);
  default:
    return fx_pat_value(f, p, n, v);
  }
}

/* Raises the NoMatchingPatternError of a subject that no pattern took:
   "<inspect>: <why>" for a single pattern, else the inspect alone. */
static __attribute__((noreturn)) void fx_pat_raise(FxPat *p, sp_RbVal subject) {
  SP_GC_ROOT_RBVAL(subject);
  const char *s = sp_poly_inspect(subject);
  SP_GC_ROOT(s);
  const char *msg = p->want && p->why ? fx_cat3(s, ": ", p->why) : s;
  sp_raise_cls(p->key_missing ? "NoMatchingPatternKeyError" : "NoMatchingPatternError", msg);
}

/* case / in: the first `in` whose pattern takes the subject, and whose
   guard (`if` / `unless`) holds, runs. With no else, no match raises. */
static sp_RbVal fx_case_match(FxFrame *f, const pm_case_match_node_t *c) {
  SP_GC_SAVE();
  sp_RbVal subject = fx_eval(f, c->predicate);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  SP_GC_ROOT_RBVAL(subject);
  FxPat p = { c->conditions.size == 1 && !c->else_clause, 0, NULL };
  SP_GC_ROOT(p.why);
  for (size_t i = 0; i < c->conditions.size; i++) {
    const pm_in_node_t *in = (const pm_in_node_t *)c->conditions.nodes[i];
    const pm_node_t *pat = in->pattern, *guard = NULL;
    int unless = PM_NODE_TYPE_P(pat, PM_UNLESS_NODE);
    if (PM_NODE_TYPE_P(pat, PM_IF_NODE) || unless) {
      const pm_statements_node_t *st = unless ? ((const pm_unless_node_t *)pat)->statements
                                              : ((const pm_if_node_t *)pat)->statements;
      guard = unless ? ((const pm_unless_node_t *)pat)->predicate : ((const pm_if_node_t *)pat)->predicate;
      pat = st->body.nodes[0];
    }
    int hit = fx_pattern(f, &p, pat, subject);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    if (hit && guard) {
      sp_RbVal g = fx_eval(f, guard);
      if (L.ctl != FX_CTL_NONE) return sp_box_nil();
      hit = sp_poly_truthy(g) != unless;
      if (!hit && p.want) fx_pat_fail(&p, "guard clause does not return true", 0);
    }
    if (hit) return fx_eval_stmts(f, in->statements);
  }
  if (c->else_clause) return fx_eval(f, (const pm_node_t *)c->else_clause);
  fx_pat_raise(&p, subject);
}

/* `v in pat` answers whether v takes pat; `v => pat` raises when not. */
static sp_RbVal fx_match(FxFrame *f, const pm_node_t *value, const pm_node_t *pat, int required) {
  SP_GC_SAVE();
  sp_RbVal v = fx_eval(f, value);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  FxPat p = { required, 0, NULL };
  SP_GC_ROOT(p.why);
  int hit = fx_pattern(f, &p, pat, v);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  if (required) {
    if (!hit) fx_pat_raise(&p, v);
    return sp_box_nil();
  }
  return sp_box_bool(hit);
}

/* The value that return / break / next carry: nil, one value, or an Array.
   A splat (`next *x`) makes an Array of the values it spreads. */
static sp_RbVal fx_jump_value(FxFrame *f, const pm_arguments_node_t *args) {
  if (!args || args->arguments.size == 0) return sp_box_nil();
  if (args->arguments.size == 1 && !PM_NODE_TYPE_P(args->arguments.nodes[0], PM_SPLAT_NODE))
    return fx_eval(f, args->arguments.nodes[0]);
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (size_t i = 0; i < args->arguments.size; i++) {
    const pm_node_t *e = args->arguments.nodes[i];
    if (PM_NODE_TYPE_P(e, PM_SPLAT_NODE)) {
      const pm_node_t *x = ((const pm_splat_node_t *)e)->expression;
      sp_RbVal v = x ? fx_eval(f, x) : fx_method_frame(f)->anon[0];
      if (L.ctl != FX_CTL_NONE) return sp_box_nil();
      fx_spread(a, v);
      continue;
    }
    sp_RbVal v = fx_eval(f, e);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    sp_PolyArray_push(a, v);
  }
  return sp_box_poly_array(a);
}

static sp_RbVal fx_jump(FxFrame *f, FxCtl kind, const pm_arguments_node_t *args) {
  sp_RbVal v = fx_jump_value(f, args);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  L.ctl_val = v;
  L.ctl = kind;
  if (kind == FX_CTL_RETURN) {
    /* a return in a block leaves the method that holds it, or the lambda */
    FxFrame *t = f;
    while (t->parent && !t->lambda) t = t->parent;
    /* a heap frame returns from its frame on the C stack, which a Proc can
       outlive (CRuby: LocalJumpError) */
    if (t->heap) {
      if (!fx_env_live(t)) {
        L.ctl = FX_CTL_NONE;
        sp_raise_cls("LocalJumpError", "unexpected return");
      }
      t = ((FxEnv *)t)->stack;
    }
    L.ctl_target = t;
  }
  return sp_box_nil();
}

/* ---- literals ---- */

/* An Integer literal: an Integer, or a Bignum when it does not fit 64 bits
   (in every mode, as in CRuby). The Bignum comes from the decimal text, as
   spinel's codegen makes it (sp_bigint_new_str). */
static sp_RbVal fx_integer(const pm_integer_t *iv) {
  uint64_t u = 0;
  int big = iv->values && iv->length > 2;
  if (!iv->values) u = iv->value;
  else if (iv->length == 2) u = (uint64_t)iv->values[1] << 32 | iv->values[0];
  if (big || u > (uint64_t)INT64_MAX + (iv->negative ? 1 : 0)) {
    pm_buffer_t buf;
    pm_buffer_init(&buf);
    pm_integer_string(&buf, iv);
    const char *s = sp_sprintf("%.*s", (int)pm_buffer_length(&buf), pm_buffer_value(&buf));
    pm_buffer_free(&buf);
    SP_GC_ROOT_STR(s);
    return sp_box_bigint(sp_bigint_new_str(s, 10));
  }
  return sp_box_int(iv->negative ? (sp_int)(0 - u) : (sp_int)u);
}

/* A new mutable String with the given bytes, as a literal makes one. */
static sp_RbVal fx_new_string(const uint8_t *p, size_t len) {
  char *d = sp_str_alloc(len);
  if (len) memcpy(d, p, len);
  d[len] = 0;
  return sp_box_str_new(d);
}

/* The same, in the encoding of the String src that the bytes come from: a
   substring of a binary String is binary. */
static sp_RbVal fx_new_string_like(const char *src, const uint8_t *p, size_t len) {
  char *d = sp_str_alloc(len);
  if (len) memcpy(d, p, len);
  d[len] = 0;
  sp_str_bin_like(src, d);
  return sp_box_str_new(d);
}

/* The frozen String of a literal. One text has one String, as in CRuby
   with frozen literals and in the code that spinel emits: two literals of
   the same bytes are equal?, and a literal answers the same object at each
   run. The String is the one of the table of the runtime (String#-@). The
   table here finds it with no new String at each run of a literal, and
   keeps it for the life of the process, as the loader keeps the tree of
   each source. */
typedef struct {
  uint64_t hash;
  size_t len;
  sp_RbVal str;   /* the frozen String supplies the key bytes */
} FxLit;
static struct {
  FxLit *v;
  size_t n, cap;   /* cap is 0 or a power of 2 */
} fx_lits;

static uint64_t fx_lit_hash(const uint8_t *p, size_t len) {
  uint64_t h = 1469598103934665603ULL;   /* FNV-1a */
  for (size_t i = 0; i < len; i++) h = (h ^ p[i]) * 1099511628211ULL;
  return h;
}

static FxLit *fx_lit_slot(FxLit *v, size_t cap, uint64_t h, const uint8_t *p, size_t len) {
  for (size_t i = (size_t)h & (cap - 1);; i = (i + 1) & (cap - 1)) {
    FxLit *e = &v[i];
    if (!sp_rbval_is_string(e->str) ||
        (e->hash == h && e->len == len && memcmp(sp_rbval_string_bytes(e->str), p, len) == 0)) return e;
  }
}

static sp_RbVal fx_frozen_literal(const uint8_t *p, size_t len) {
  uint64_t h = fx_lit_hash(p, len);
  if (fx_lits.cap) {
    const FxLit *e = fx_lit_slot(fx_lits.v, fx_lits.cap, h, p, len);
    if (sp_rbval_is_string(e->str)) return e->str;
  }
  if ((fx_lits.n + 1) * 2 > fx_lits.cap) {
    size_t cap = fx_lits.cap ? fx_lits.cap * 2 : 256;
    FxLit *v = calloc(cap, sizeof *v);
    if (!v) sp_oom_die();
    for (size_t i = 0; i < fx_lits.cap; i++) {
      const FxLit *o = &fx_lits.v[i];
      if (sp_rbval_is_string(o->str))
        *fx_lit_slot(v, cap, o->hash, (const uint8_t *)sp_rbval_string_bytes(o->str), o->len) = *o;
    }
    FxLit *old = fx_lits.v;
    fx_lits.v = v;
    fx_lits.cap = cap;
    free(old);
  }
  /* the String that String#-@ answers for the text: `-s` of the same bytes
     is the object of the literal, as in CRuby */
  sp_RbVal str = sp_poly_neg_chk(fx_new_string(p, len));
  FxLit *e = fx_lit_slot(fx_lits.v, fx_lits.cap, h, p, len);
  e->hash = h;
  e->len = len;
  e->str = str;
  fx_lits.n++;
  return str;
}

/* Whether the literal n is a BINARY String: a high \x escape in a US-ASCII
   source, or a literal of a BINARY source with no \u escape. */
static int fx_lit_binary(const pm_node_t *n) {
  if (!fx_other_encodings || PM_NODE_FLAG_P(n, PM_STRING_FLAGS_FORCED_UTF8_ENCODING)) return 0;
  return PM_NODE_FLAG_P(n, PM_STRING_FLAGS_FORCED_BINARY_ENCODING) ||
         fx_source_of(n)->encoding == PM_ENCODING_ASCII_8BIT_ENTRY;
}

static sp_RbVal fx_binary_literal(const pm_string_t *s) {
  size_t len = pm_string_length(s);
  char *d = sp_str_alloc(len);
  if (len) memcpy(d, pm_string_source(s), len);
  d[len] = 0;
  sp_str_mark_binary(d);
  return sp_box_str_new(d);
}

/* The collector keeps the Strings of the table (fx_hook_mark). */
static void fx_lit_mark(void) {
  for (size_t i = 0; i < fx_lits.cap; i++)
    if (sp_rbval_is_string(fx_lits.v[i].str)) sp_mark_rbval(fx_lits.v[i].str);
}

/* v is the String that String#-@ answers for its text, in the table of
   the runtime: each literal of the text is this object, and so is `-s` of
   a String of the same bytes. Many places of the program share it, so it
   takes no singleton class (fx_singleton_of), as in CRuby. A literal that
   runs after the `-s` gets the same String, so the test reads the table
   of the runtime and not the table of the literals. */
static int fx_str_interned(sp_RbVal v) {
  if (!fx_is_string(v)) return 0;
  const char *s = sp_rbval_string_bytes(v);
  if (!sp_str_is_frozen_val(s)) return 0;
  return sp_fstr_find(&sp_fstr_tab, &sp_fzl_lits, s) == s;
}

/* prism marks each plain literal frozen: by default (the option is on, and
   a file with no comment gets the mark), or with `# frozen_string_literal:
   true` at the top of the file. A file that says `false` leaves its
   literals mutable, as CRuby does. --disable=frozen-string-literal leaves
   the comment of the file to decide. A literal with a `#{}` part has no
   mark, and is a new mutable String at each run. */
static inline int fx_lit_frozen_p(const pm_node_t *n, pm_node_flags_t frozen) {
  return PM_NODE_FLAG_P(n, frozen);
}

/* As CRuby does, a part that is not a String converts with to_s when it
   is evaluated, and the parts join after the last one: a String part
   shows a change that a later part makes to it. */
static sp_RbVal fx_interpolate(FxFrame *f, const pm_node_list_t *parts) {
  sp_PolyArray *vals = sp_PolyArray_new();
  SP_GC_ROOT(vals);
  sp_RbVal acc = sp_box_nil(), v = sp_box_nil();
  SP_GC_ROOT_RBVAL(acc);
  SP_GC_ROOT_RBVAL(v);
  for (size_t i = 0; i < parts->size; i++) {
    const pm_node_t *p = parts->nodes[i];
    if (PM_NODE_TYPE_P(p, PM_STRING_NODE)) {
      const pm_string_t *s = &((const pm_string_node_t *)p)->unescaped;
      v = fx_lit_binary(p) ? fx_binary_literal(s) : fx_new_string(pm_string_source(s), pm_string_length(s));
    } else if (PM_NODE_TYPE_P(p, PM_EMBEDDED_STATEMENTS_NODE)) {
      v = fx_eval_stmts(f, ((const pm_embedded_statements_node_t *)p)->statements);
      if (L.ctl != FX_CTL_NONE) return sp_box_nil();
      if (!fx_is_string(v)) v = sp_poly_to_s_box(v);
    } else if (PM_NODE_TYPE_P(p, PM_EMBEDDED_VARIABLE_NODE)) {
      /* "#@x", "#@@x" and "#$x": as "#{@x}" */
      v = fx_eval(f, ((const pm_embedded_variable_node_t *)p)->variable);
      if (L.ctl != FX_CTL_NONE) return sp_box_nil();
      if (!fx_is_string(v)) v = sp_poly_to_s_box(v);
    } else if (PM_NODE_TYPE_P(p, PM_INTERPOLATED_STRING_NODE)) {
      /* a literal adjacent to this one ("a#{x}" "b#{y}"), a part of its
         own kind: it interpolates in turn */
      v = fx_interpolate(f, &((const pm_interpolated_string_node_t *)p)->parts);
      if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    } else {
      fx_unsupported(p, "interpolation part");
    }
    sp_PolyArray_push(vals, v);
  }
  acc = fx_new_string(NULL, 0);
  for (sp_int i = 0; i < vals->len; i++) acc = sp_poly_add(acc, vals->data[i]);
  return acc;
}

/* An Array literal. Reserve space for the elements unless a splat changes the count. `*x` spreads x
   (fx_spread), and a bare `*` the anonymous rest of the method. */
static sp_RbVal fx_array(FxFrame *f, const pm_array_node_t *n) {
  const int splat = PM_NODE_FLAG_P(n, PM_ARRAY_NODE_FLAGS_CONTAINS_SPLAT);
  sp_PolyArray *a = splat ? sp_PolyArray_new() : sp_PolyArray_new_cap((sp_int)n->elements.size);
  SP_GC_ROOT(a);
  for (size_t i = 0; i < n->elements.size; i++) {
    const pm_node_t *e = n->elements.nodes[i];
    if (PM_NODE_TYPE_P(e, PM_SPLAT_NODE)) {
      const pm_node_t *x = ((const pm_splat_node_t *)e)->expression;
      sp_RbVal v = x ? fx_eval(f, x) : fx_method_frame(f)->anon[0];
      if (L.ctl != FX_CTL_NONE) return sp_box_nil();
      fx_spread(a, v);
      continue;
    }
    sp_RbVal v = fx_eval(f, e);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    sp_PolyArray_push(a, v);
  }
  return sp_box_poly_array(a);
}

/* A Hash literal, or the keyword arguments of a call (`m(a: 1)`), as a
   poly Hash. `**h` copies the entries of h. The table has the size of the
   entries in the source, as the table of compiled code has. An empty literal
   keeps the default size: a program fills it later. The keywords of `**h`
   alone (kw) are a copy of h, of its class, as in CRuby. */
static sp_RbVal fx_hash_lit(FxFrame *f, const pm_node_list_t *elts, int kw) {
  sp_PolyPolyHash *h = elts->size ? sp_PolyPolyHash_new_cap((sp_int)elts->size) : sp_PolyPolyHash_new();
  SP_GC_ROOT(h);
  sp_RbVal k = sp_box_nil(), v = sp_box_nil();
  SP_GC_ROOT_RBVAL(k);
  SP_GC_ROOT_RBVAL(v);
  for (size_t i = 0; i < elts->size; i++) {
    const pm_node_t *e = elts->nodes[i];
    if (PM_NODE_TYPE_P(e, PM_ASSOC_SPLAT_NODE)) {
      const pm_node_t *x = ((const pm_assoc_splat_node_t *)e)->value;
      v = x ? fx_eval(f, x) : fx_method_frame(f)->anon[1];   /* `**` passes the method's **kwrest */
      if (L.ctl != FX_CTL_NONE) return sp_box_nil();
      if (v.tag == SP_TAG_NIL) continue;
      if (fx_is_fx_object(v)) v = fx_send(v, "to_hash", 0, NULL);
      if (kw && elts->size == 1 && fx_hashsub_of(v)) return fx_bsub_copy(v, 0);
      sp_PolyPolyHash *o = sp_poly_as_poly_poly_hash(v);
      if (!o) sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Hash", sp_poly_class_name(v)));
      for (sp_int j = 0; j < SP_HLEN(o); j++) sp_PolyPolyHash_set(h, o->keys[o->order[j]], o->vals[o->order[j]]);
      if (kw && elts->size == 1) sp_bivar_copy(v, sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH));   /* and its ivars */
      continue;
    }
    const pm_assoc_node_t *a = (const pm_assoc_node_t *)e;
    k = fx_eval(f, a->key);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    /* `{x:}` reads x */
    v = PM_NODE_TYPE_P(a->value, PM_IMPLICIT_NODE) ? fx_eval(f, ((const pm_implicit_node_t *)a->value)->value)
                                                   : fx_eval(f, a->value);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    sp_PolyPolyHash_set(h, k, v);
  }
  return sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
}

/* The handle of a String end of a Range, or NULL for nil. The Range holds
   the String itself, as in CRuby. */
static sp_String *fx_range_text(sp_RbVal v) {
  return v.tag == SP_TAG_NIL ? NULL : (sp_String *)v.v.p;
}

/* A Range in the form of the runtime that spinel gives the same ends. A
   missing end makes a beginless or endless one.

   - Integer ends (or nil): sp_Range
   - an Integer begin and a Float end: sp_Range with the Float end
   - other Float ends (an Integer or nil on one side): sp_FloatRange
   - String or Symbol ends: sp_StrRange
   - other ends that compare by <=>: sp_ObjRange

   lit says both ends are String literals, whose Range CRuby makes once,
   with frozen ends. Ends that do not compare are ArgumentError, as CRuby
   raises. */
static sp_RbVal fx_range_make(sp_RbVal lo, sp_RbVal hi, int excl, int lit, const pm_node_t *at) {
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(lo);
  SP_GC_ROOT_RBVAL(hi);
  int lt = lo.tag, ht = hi.tag;
  int lnum = lt == SP_TAG_INT || lt == SP_TAG_FLT || lt == SP_TAG_NIL;
  int hnum = ht == SP_TAG_INT || ht == SP_TAG_FLT || ht == SP_TAG_NIL;
  if ((lt == SP_TAG_INT || lt == SP_TAG_NIL) && (ht == SP_TAG_INT || ht == SP_TAG_NIL)) {
    sp_oint first = { lt == SP_TAG_INT ? lo.v.i : 0, lt == SP_TAG_NIL };
    sp_oint last = { ht == SP_TAG_INT ? hi.v.i : 0, ht == SP_TAG_NIL };
    return sp_box_range(sp_range_new_o(first, last, excl));
  }
  if (lt == SP_TAG_INT && ht == SP_TAG_FLT) return sp_box_range(sp_range_new_fend(lo.v.i, hi.v.f, excl));
  if (lnum && hnum) return sp_box_frange(sp_frange_new_box(lo, hi, excl));
  int lsym = lt == SP_TAG_SYM, hsym = ht == SP_TAG_SYM;
  if ((lsym || lt == SP_TAG_NIL) && (hsym || ht == SP_TAG_NIL)) {
    sp_String *a = lsym ? sp_sym_name_handle((sp_sym)lo.v.i) : NULL;
    SP_GC_ROOT(a);
    sp_String *b = hsym ? sp_sym_name_handle((sp_sym)hi.v.i) : NULL;
    sp_StrRange r = sp_srange_new(a, b, excl);
    r.sym = 1;
    return sp_box_srange(r);
  }
  if ((fx_is_string(lo) || lt == SP_TAG_NIL) && (fx_is_string(hi) || ht == SP_TAG_NIL)) {
    sp_String *a = fx_range_text(lo);
    sp_String *b = fx_range_text(hi);
    if (lit) {
      sp_String_freeze(a);
      sp_String_freeze(b);
    }
    return sp_box_srange(sp_srange_new(a, b, excl));
  }
  /* Other ends (objects of the program, a Time): the Range of objects of
     the runtime, which keeps the two values. A pair that does not compare
     by <=> is CRuby's ArgumentError; a Range with one end takes any value.
     The methods are in iter.c (fx_orange_core). */
  (void)at;
  if (lt != SP_TAG_NIL && ht != SP_TAG_NIL) {
    sp_RbVal c = fx_send(lo, "<=>", 1, &hi);
    if (c.tag == SP_TAG_NIL) sp_raise_cls("ArgumentError", "bad value for range");
  }
  return sp_box_orange(sp_orange_new(lo, hi, excl));
}

/* A Range literal: its ends, then fx_range_make. */
static sp_RbVal fx_range(FxFrame *f, const pm_range_node_t *n) {
  SP_GC_SAVE();
  sp_RbVal lo = n->left ? fx_eval(f, n->left) : sp_box_nil();
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  SP_GC_ROOT_RBVAL(lo);
  sp_RbVal hi = n->right ? fx_eval(f, n->right) : sp_box_nil();
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  SP_GC_ROOT_RBVAL(hi);
  int excl = PM_NODE_FLAG_P((const pm_node_t *)n, PM_RANGE_FLAGS_EXCLUDE_END);
  int lit = n->left && n->right && PM_NODE_TYPE_P(n->left, PM_STRING_NODE) && PM_NODE_TYPE_P(n->right, PM_STRING_NODE);
  return fx_range_make(lo, hi, excl, lit, (const pm_node_t *)n);
}

/* Range.new(first, last, exclude_end = false): the Range the literal of
   the ends makes; ArgumentError for ends the literal does not take. */
static int fx_range_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (k->cls_id >= 0 || strcmp(k->name, "Range") || strcmp(name, "new")) return 0;
  if (argc < 2 || argc > 3) fx_arity_error(argc, 2, 1, 0);
  *out = fx_range_make(argv[0], argv[1], argc == 3 && sp_poly_truthy(argv[2]), 0, NULL);
  return 1;
}

/* ---- classes, modules and constants ---- */

/* The scope and the name that a constant path writes or defines. */
static void fx_const_target(FxFrame *f, const pm_node_t *path, FxClass **scope, sp_sym *name) {
  if (PM_NODE_TYPE_P(path, PM_CONSTANT_READ_NODE)) {
    *scope = f->cref;
    *name = fx_sym(((const pm_constant_read_node_t *)path)->name);
    return;
  }
  if (!PM_NODE_TYPE_P(path, PM_CONSTANT_PATH_NODE)) fx_unsupported(path, "constant target");
  const pm_constant_path_node_t *cp = (const pm_constant_path_node_t *)path;
  *name = fx_sym(cp->name);
  if (!cp->parent) { *scope = L.object; return; }
  sp_RbVal pv = fx_eval(f, cp->parent);
  *scope = fx_class_value(pv);
  if (!*scope) sp_raise_cls("TypeError", sp_sprintf("%s is not a class/module", sp_poly_inspect(pv)));
}

/* `class N` over a constant that is no class, or `module N` over a class (and the reverse): TypeError, with the
   line of the earlier definition as CRuby gives it. */
static void fx_raise_not_kind(const FxConst *prev, const char *cname, int is_module) {
  const char *want = is_module ? "module" : "class";
  if (prev->internal)   /* a constant of the runtime (ObjectSpace): CRuby gives it no file */
    sp_raise_cls("TypeError", sp_sprintf("%s is not a %s\n:: previous definition of %s was here", cname, want, cname));
  if (prev->at)
    sp_raise_cls("TypeError", sp_sprintf("%s is not a %s\n%s:%d: previous definition of %s was here", cname, want,
                                         fx_source_of(prev->at)->path, fx_line(prev->at), cname));
  sp_raise_cls("TypeError", sp_sprintf("%s is not a %s", cname, want));
}

static sp_RbVal fx_class_def(FxFrame *f, const pm_node_t *path, const pm_node_t *super_node,
                               const pm_node_t *body, const pm_constant_id_list_t *locals, int is_module) {
  SP_GC_SAVE();
  FxClass *scope;
  sp_sym name;
  fx_const_target(f, path, &scope, &name);
  const char *cname = sp_sym_to_s(name);
  FxClass *k = NULL;
  /* an autoload constant loads its file first, so that the body reopens
     the class of the file */
  const FxConst *pre = is_module && !fx_fill ? fx_const_own(scope, name) : NULL;
  int autoloads = pre && pre->autoload && !pre->loading && !pre->provided;
  if (autoloads && fx_autoload_provided(pre->autoload)) {
    pre = fx_const_own(scope, name);
    autoloads = pre && pre->autoload && fx_autoloaded_has(pre->autoload);
  }
  FxConst *own = fx_const_find(scope, name, 1);
  /* a module whose autoload file defines no such constant is no new one, as in CRuby (a class is) */
  if (autoloads && !own)
    sp_raise_cls("NameError", sp_sprintf("uninitialized constant %s%s%s", scope == L.object ? "" : scope->name,
                                         scope == L.object ? "" : "::", cname));
  if (own) {
    k = fx_class_value(own->value);
    if (!k || k->is_module != is_module) fx_raise_not_kind(own, cname, is_module);
  } else if (scope == L.object) {
    k = fx_builtin_in(scope, name);   /* reopen a builtin class */
    if (!k && !fx_fill && fx_unknown_builtin(cname)) fx_gap(sp_sprintf("reopening of the builtin %s", cname));
  } else if (scope->cls_id < 0 || fx_kernel_cls(scope->cls_id)) {
    /* A builtin class nested in another one (Process::Status), or a class
       of the kernel, is no constant of scope: it is found by its full name,
       as a read of the constant finds it (fx_const_read). The body reopens
       that class. */
    k = fx_builtin_in(scope, name);
  }
  /* (a builtin reopened with the other keyword: `class Math`, `module String`) */
  if (k && k->cls_id < FX_CLS_BASE && !fx_fill && !k->is_module != !is_module)
    sp_raise_cls("TypeError", sp_sprintf("%s is not a %s\n:: previous definition of %s was here", cname,
                                         is_module ? "module" : "class", cname));
  /* fill mode enters a class of the kernel, and makes no class. The
     kernel names a nested class by its full name. */
  if (fx_fill && !k && scope != L.object) k = fx_builtin(sp_sprintf("%s::%s", scope->name, cname));
  if (fx_fill && (!k || !fx_kernel_cls(k->cls_id))) return sp_box_nil();
  /* the superclass is evaluated for a class that is there as well; one that does not match is not refused then */
  FxClass *super = is_module ? NULL : L.object;
  if (super_node && !is_module && (!fx_fill || !k)) {
    sp_RbVal sv = fx_eval(f, super_node);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    super = fx_class_value(sv);
    if (!super || super->is_module)
      sp_raise_cls("TypeError", sp_sprintf("superclass must be an instance of Class (given an instance of %s)",
                                           super ? "Module" : fx_class_of(sv)->name));
  }
  if (!k) {
    if (super_node && !is_module) fx_check_super(super);
    const char *full = scope == L.object ? cname : sp_sprintf("%s::%s", scope->name, cname);
    k = fx_class_new(fx_name_dup(full), is_module, super, scope);
    k->by_program = !fx_library_code(path);
    fx_const_set(scope, name, fx_class_box(k));
    fx_const_added(scope, name, fx_class_box(k));
    /* the hook of the superclass: inherited(subclass), before the body */
    FxMethod *hook = super ? fx_find_smethod(super, sp_sym_intern("inherited")) : NULL;
    if (hook) {
      sp_RbVal sub = fx_class_box(k);
      fx_invoke(hook, fx_class_box(super), 1, &sub);
    }
  }
  if (!body) return sp_box_nil();
  FX_FRAME(cf, locals, fx_class_box(k), k);
  cf.nest = fx_nest(k, fx_frame_nest(f));
  cf.body = body;
  fx_frame_tag(&cf, k->is_module ? FX_TR_MODULE : FX_TR_CLASS, NULL, cname, body, 0, 0);
  sp_re_frame rf;   /* ($~ of a body is its own, and that of the blocks in it) */
  sp_re_frame_push_fresh(&rf);
  sp_RbVal v = fx_eval(&cf, body);
  sp_re_frame_pop(&rf);
  return v;
}

/* The singleton class of k as the scope of a body: `class << k`, an
   instance_eval String on k, a class_eval String on the singleton class.
   A constant that the body reads comes from the singleton class, then from
   the scope around the body (around), as in CRuby. As a class keeps the
   scope of its first body, the singleton class keeps the first around
   that is not the top level. */
static FxClass *fx_meta_scope(FxClass *k, FxClass *around) {
  FxClass *m = fx_meta_of(k);
  if (!m->lexical || m->lexical == L.object) m->lexical = around ? around : L.object;
  return m;
}

static sp_RbVal fx_singleton_class(FxFrame *f, const pm_singleton_class_node_t *n) {
  SP_GC_SAVE();
  sp_RbVal target = fx_eval(f, n->expression);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  FxClass *k = fx_class_value(target);
  if (k) {
    /* class << self in a class body: self is the singleton class (mc =
       class << self; self; end), the body reads and makes the constants
       of the singleton class, with the scope around it as the next one
       (fx_meta_scope), and the defs are the class methods of k */
    if (!n->body) return sp_box_nil();
    FX_FRAME(sf, &n->locals, fx_class_box(fx_meta_of(k)), fx_meta_scope(k, f->cref));
    sf.nest = fx_nest(sf.cref, fx_frame_nest(f));
    sf.body = n->body;
    sf.definee = k;
    sf.singleton_defs = 1;
    fx_frame_tag(&sf, FX_TR_SCLASS, NULL, NULL, n->body, 0, 0);
    sp_re_frame rf;   /* ($~ of a body is its own, and that of the blocks in it) */
    sp_re_frame_push_fresh(&rf);
    sp_RbVal v = fx_eval(&sf, n->body);
    sp_re_frame_pop(&rf);
    return v;
  }
  /* class << obj: the body runs in the singleton class of the object, and
     its defs are the methods of that class */
  /* nil, true and false have their class for one */
  int own_class = target.tag == SP_TAG_NIL || target.tag == SP_TAG_BOOL;
  k = own_class ? fx_class_of(target) : fx_singleton_of(target, 1);
  if (!k) sp_raise_cls("TypeError", "can't define singleton");
  if (!n->body) return sp_box_nil();
  /* the body reads a constant from the scope where it is written, as a
     class body does. A frame with no scopes of its own reads the scope of
     the last `class << obj` that ran. */
  if (!own_class) k->lexical = f->cref;
  FX_FRAME(of, &n->locals, fx_class_box(k), k);
  of.nest = fx_nest(k, fx_frame_nest(f));
  fx_frame_tag(&of, FX_TR_SCLASS, NULL, NULL, n->body, 0, 0);
  sp_re_frame rf;   /* ($~ of a body is its own, and that of the blocks in it) */
  sp_re_frame_push_fresh(&rf);
  sp_RbVal v = fx_eval(&of, n->body);
  sp_re_frame_pop(&rf);
  return v;
}

static sp_RbVal fx_const_missed_marked(const FxClass *scope, sp_sym name) {
  FxFrameStack *fs = fx_fs();
  const FxClass *prev = fs->const_private_ref;
  const int depth = fs->depth;
  sp_RbVal v = sp_box_nil();
  FX_TRY_PUSH();
  fs->const_private_ref = scope;
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    v = fx_const_missed(scope, name);
    sp_exc_top--;
    fs->const_private_ref = prev;
  } else {
    FX_TRY_LANDED(depth);
    fs->const_private_ref = prev;
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    fx_reraise(fx_caught());
  }
  return v;
}

static sp_RbVal fx_const_read(FxFrame *f, const pm_node_t *n) {
  sp_RbVal v;
  if (PM_NODE_TYPE_P(n, PM_CONSTANT_READ_NODE)) {
    sp_sym name = fx_sym(((const pm_constant_read_node_t *)n)->name);
    if (!fx_const_lookup_frame(f, name, &v)) return fx_const_missed(f->cref, name);
    return v;
  }
  const pm_constant_path_node_t *cp = (const pm_constant_path_node_t *)n;
  sp_sym name = fx_sym(cp->name);
  FxClass *scope = L.object;
  if (cp->parent) {
    sp_RbVal pv = fx_eval(f, cp->parent);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    scope = fx_class_value(pv);
    if (!scope) sp_raise_cls("TypeError", sp_sprintf("%s is not a class/module", sp_poly_inspect(pv)));
  }
  /* a private constant goes to the const_missing of the program too, as an absent one */
  if (fx_const_private(scope, name) && fx_find_smethod((FxClass *)scope, sp_sym_intern("const_missing")))
    return fx_const_missed_marked(scope, name);
  fx_const_check_private(scope, name);
  const FxClass *priv_owner = NULL;
  if (!fx_const_path_checked(scope, name, &v, &priv_owner)) return fx_const_missed(scope, name);
  if (priv_owner) {
    if (fx_find_smethod((FxClass *)scope, sp_sym_intern("const_missing")))
      return fx_const_missed_marked(scope, name);
    fx_const_raise_private(priv_owner, name);
  }
  return v;
}

/* A OP= v, A ||= v and A &&= v, also on a path X::A. A ||= v reads an
   undefined A as nil, as CRuby does (defined?); the others raise
   NameError for it. */
static sp_RbVal fx_op(sp_RbVal cur, pm_constant_id_t op, sp_RbVal v);

/* CRuby makes the value of a constant shareable; here it is frozen (the
   elements of a container stay as they are: a program with no Ractor
   shares nothing). */
static SP_NOINLINE void fx_make_shareable(sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  fx_send(v, "freeze", 0, NULL);
}

static sp_RbVal fx_const_logic_write(FxFrame *f, const pm_node_t *n, int share) {
  SP_GC_SAVE();
  const pm_node_t *path = NULL, *value;
  pm_constant_id_t id = 0, op = 0;
  int kind;   /* 0: OP=, 1: ||=, 2: &&= */
  switch (PM_NODE_TYPE(n)) {
  case PM_CONSTANT_OPERATOR_WRITE_NODE: {
    const pm_constant_operator_write_node_t *w = (const pm_constant_operator_write_node_t *)n;
    id = w->name, value = w->value, op = w->binary_operator, kind = 0;
    break;
  }
  case PM_CONSTANT_OR_WRITE_NODE: {
    const pm_constant_or_write_node_t *w = (const pm_constant_or_write_node_t *)n;
    id = w->name, value = w->value, kind = 1;
    break;
  }
  case PM_CONSTANT_AND_WRITE_NODE: {
    const pm_constant_and_write_node_t *w = (const pm_constant_and_write_node_t *)n;
    id = w->name, value = w->value, kind = 2;
    break;
  }
  case PM_CONSTANT_PATH_OPERATOR_WRITE_NODE: {
    const pm_constant_path_operator_write_node_t *w = (const pm_constant_path_operator_write_node_t *)n;
    path = (const pm_node_t *)w->target, value = w->value, op = w->binary_operator, kind = 0;
    break;
  }
  case PM_CONSTANT_PATH_OR_WRITE_NODE: {
    const pm_constant_path_or_write_node_t *w = (const pm_constant_path_or_write_node_t *)n;
    path = (const pm_node_t *)w->target, value = w->value, kind = 1;
    break;
  }
  default: {
    const pm_constant_path_and_write_node_t *w = (const pm_constant_path_and_write_node_t *)n;
    path = (const pm_node_t *)w->target, value = w->value, kind = 2;
    break;
  }
  }
  FxClass *scope;
  sp_sym name;
  sp_RbVal cur = sp_box_nil();
  int hit;
  if (path) {
    fx_const_target(f, path, &scope, &name);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    /* ||= takes a private constant as undefined, as its defined? does */
    if (kind != 1) fx_const_check_private(scope, name);
    const FxClass *priv_owner = NULL;
    hit = !fx_const_private(scope, name) && fx_const_path_checked(scope, name, &cur, &priv_owner);
    if (hit && priv_owner) {
      if (fx_find_smethod((FxClass *)scope, sp_sym_intern("const_missing"))) {
        cur = fx_const_missed_marked(scope, name);
        if (L.ctl != FX_CTL_NONE) return sp_box_nil();
      } else {
        fx_const_raise_private(priv_owner, name);
      }
    }
  } else {
    scope = f->cref, name = fx_sym(id);
    hit = fx_const_lookup_frame(f, name, &cur);
  }
  if (!hit && kind != 1) cur = fx_const_missed(scope, name);
  SP_GC_ROOT_RBVAL(cur);
  if (kind == 1 && sp_poly_truthy(cur)) return cur;
  if (kind == 2 && !sp_poly_truthy(cur)) return cur;
  sp_RbVal v = fx_eval(f, value);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  if (kind == 0) v = fx_op(cur, op, v);
  /* (CRuby leaves the result of an operator write as it is) */
  if (share && kind != 0) fx_make_shareable(v);
  fx_const_set(scope, name, v);
  fx_const_added(scope, name, v);
  return v;
}

/* A constant write. With share, under `# shareable_constant_value:`, the
   value is frozen before the store, so const_added sees it frozen. */
static sp_RbVal fx_const_write(FxFrame *f, const pm_node_t *n, int share) {
  FxClass *scope = f->cref;
  sp_sym name;
  const pm_node_t *value;
  if (PM_NODE_TYPE_P(n, PM_CONSTANT_WRITE_NODE)) {
    const pm_constant_write_node_t *w = (const pm_constant_write_node_t *)n;
    name = fx_sym(w->name);
    value = w->value;
  } else if (PM_NODE_TYPE_P(n, PM_CONSTANT_PATH_WRITE_NODE)) {
    const pm_constant_path_write_node_t *w = (const pm_constant_path_write_node_t *)n;
    fx_const_target(f, (const pm_node_t *)w->target, &scope, &name);
    value = w->value;
  } else {
    return fx_const_logic_write(f, n, share);
  }
  sp_RbVal v = fx_eval(f, value);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  if (share) fx_make_shareable(v);
  fx_const_set(scope, name, v);
  fx_const_added(scope, name, v);
  return v;
}

/* x op= v on a local, an ivar or an attribute: read, send op, write. */
static sp_RbVal fx_op(sp_RbVal cur, pm_constant_id_t op, sp_RbVal v) {
  sp_RbVal out;
  if (fx_fast_call(cur, fx_sym(op), 1, &v, &out)) return out;
  SP_GC_ROOT_RBVAL(cur);
  SP_GC_ROOT_RBVAL(v);
  return fx_send(cur, sp_sym_to_s(fx_sym(op)), 1, &v);
}

static sp_RbVal fx_call_op_write(FxFrame *f, const pm_call_operator_write_node_t *n) {
  SP_GC_SAVE();
  if (!n->receiver) fx_unsupported((const pm_node_t *)n, "attribute op-assign with no receiver");
  sp_RbVal recv = fx_eval(f, n->receiver);
  SP_GC_ROOT_RBVAL(recv);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  /* a private reader and writer take `self.a`, not `(self).a` (prism's
     IGNORE_VISIBILITY) */
  int check = !PM_NODE_FLAG_P((const pm_node_t *)n, PM_CALL_NODE_FLAGS_IGNORE_VISIBILITY);
  sp_RbVal cur = fx_send_v(recv, sp_sym_to_s(fx_sym(n->read_name)), 0, NULL, NULL, check, &f->self);
  SP_GC_ROOT_RBVAL(cur);
  sp_RbVal v = fx_eval(f, n->value);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  sp_RbVal nv = fx_op(cur, n->binary_operator, v);
  SP_GC_ROOT_RBVAL(nv);
  fx_send_v(recv, sp_sym_to_s(fx_sym(n->write_name)), 1, &nv, NULL, check, &f->self);
  return nv;
}

static inline int fx_plain_array(sp_RbVal r);   /* builtin.c */

static sp_RbVal fx_index_op_write(FxFrame *f, const pm_index_operator_write_node_t *n) {
  SP_GC_SAVE();
  if (n->block) fx_unsupported((const pm_node_t *)n, "block");
  sp_RbVal recv = fx_eval(f, n->receiver);
  SP_GC_ROOT_RBVAL(recv);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  int argc = fx_argc(n->arguments);
  sp_RbVal argv[argc + 1];
  if (!fx_args(f, n->arguments, argc, argv)) return sp_box_nil();
  static sp_sym aref = -1, aset = -1;
  if (aref < 0) {
    aref = sp_sym_intern("[]");
    aset = sp_sym_intern("[]=");
  }
  sp_RbVal cur;
  int plain = argc == 1 && argv[0].tag == SP_TAG_INT && fx_plain_array(recv);
  if (plain) cur = sp_PolyArray_get(recv.v.p, argv[0].v.i);
  else if (!fx_fast_call(recv, aref, argc, argv, &cur)) cur = fx_send(recv, "[]", argc, argv);
  SP_GC_ROOT_RBVAL(cur);
  sp_RbVal v = fx_eval(f, n->value);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  argv[argc] = fx_op(cur, n->binary_operator, v);
  _sp_gc_root_push((void **)((uintptr_t)&argv[argc] | (uintptr_t)1));
  /* The right hand side or the operator can freeze the Array or change []=. */
  if (plain && fx_plain_array(recv)) {
    sp_PolyArray *a = recv.v.p;
    sp_int i = argv[0].v.i;
    if (i >= 0 && i < a->len && !a->frozen && !sp_gc_is_frozen(a)) {
      sp_PolyArray_set(a, i, argv[1]);
      return argv[1];
    }
  }
  sp_RbVal set;
  if (!fx_fast_call(recv, aset, argc + 1, argv, &set)) fx_send(recv, "[]=", argc + 1, argv);
  return argv[argc];
}

/* ---- multiple assignment ----

   As CRuby does, the receivers and the arguments of the targets come
   first, left to right, then the value, then each target takes its part.
   fx_mw_prepare keeps in pre what a target needs at its write: the
   receiver of `x.a`, the receiver and an Array of the arguments of
   `x[i]`, and the scope of `X::A` (nil for `::A`). */
static int fx_mw_prepare(FxFrame *f, const pm_node_t *t, sp_PolyArray *pre);

static int fx_mw_prepare_list(FxFrame *f, const pm_node_list_t *lefts, const pm_node_t *rest,
                                const pm_node_list_t *rights, sp_PolyArray *pre) {
  for (size_t i = 0; i < lefts->size; i++)
    if (!fx_mw_prepare(f, lefts->nodes[i], pre)) return 0;
  if (rest && !fx_mw_prepare(f, rest, pre)) return 0;
  for (size_t i = 0; i < rights->size; i++)
    if (!fx_mw_prepare(f, rights->nodes[i], pre)) return 0;
  return 1;
}

/* Evaluates n into pre. */
static int fx_mw_keep(FxFrame *f, const pm_node_t *n, sp_PolyArray *pre) {
  SP_GC_SAVE();
  sp_RbVal v = n ? fx_eval(f, n) : sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  sp_PolyArray_push(pre, v);
  return L.ctl == FX_CTL_NONE;
}

/* x[i]: the receiver, then an Array of the arguments. */
static int fx_mw_prepare_index(FxFrame *f, const pm_index_target_node_t *x, sp_PolyArray *pre) {
  SP_GC_SAVE();
  if (x->block) fx_unsupported((const pm_node_t *)x, "block");
  if (!fx_mw_keep(f, x->receiver, pre)) return 0;
  int argc = fx_argc(x->arguments);
  sp_RbVal argv[argc > 0 ? argc : 1];
  if (!fx_args(f, x->arguments, argc, argv)) return 0;
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
  sp_PolyArray_push(pre, sp_box_poly_array(a));
  return 1;
}

static int fx_mw_prepare(FxFrame *f, const pm_node_t *t, sp_PolyArray *pre) {
  switch (PM_NODE_TYPE(t)) {
  case PM_CALL_TARGET_NODE:
    return fx_mw_keep(f, ((const pm_call_target_node_t *)t)->receiver, pre);
  case PM_INDEX_TARGET_NODE:
    return fx_mw_prepare_index(f, (const pm_index_target_node_t *)t, pre);
  case PM_CONSTANT_PATH_TARGET_NODE:
    return fx_mw_keep(f, ((const pm_constant_path_target_node_t *)t)->parent, pre);
  case PM_MULTI_TARGET_NODE: {
    const pm_multi_target_node_t *mt = (const pm_multi_target_node_t *)t;
    return fx_mw_prepare_list(f, &mt->lefts, mt->rest, &mt->rights, pre);
  }
  case PM_SPLAT_NODE: {
    const pm_node_t *e = ((const pm_splat_node_t *)t)->expression;
    return e ? fx_mw_prepare(f, e, pre) : 1;
  }
  default:
    break;
  }
  return L.ctl == FX_CTL_NONE;
}

/* The elements that the targets take from v: an Array as it is, the
   to_ary of an object of the program, else [v]. */
static sp_RbVal fx_mw_array(sp_RbVal v) {
  if (fx_is_array_value(v)) return v;
  SP_GC_ROOT_RBVAL(v);
  sp_RbVal c = fx_to_ary_of(v);
  if (fx_is_array_value(c)) return c;
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  sp_PolyArray_push(a, v);
  return sp_box_poly_array(a);
}

static void fx_mw_split(FxFrame *f, const pm_node_t *n, const pm_node_list_t *lefts, const pm_node_t *rest,
                          const pm_node_list_t *rights, sp_RbVal arr, sp_PolyArray *pre, sp_int *pi);

/* Writes v to the target t, with what fx_mw_prepare kept for it. */
static void fx_mw_assign(FxFrame *f, const pm_node_t *t, sp_RbVal v, sp_PolyArray *pre, sp_int *pi) {
  SP_GC_ROOT_RBVAL(v);
  switch (PM_NODE_TYPE(t)) {
  case PM_LOCAL_VARIABLE_TARGET_NODE: {
    const pm_local_variable_target_node_t *x = (const pm_local_variable_target_node_t *)t;
    *fx_local(f, t, x->name, x->depth) = v;
    return;
  }
  case PM_INSTANCE_VARIABLE_TARGET_NODE:
    fx_ivar_set_c(f->self, fx_sym(((const pm_instance_variable_target_node_t *)t)->name), v, &fx_side(t)->ivar);
    return;
  case PM_CLASS_VARIABLE_TARGET_NODE:
    fx_cvar_set(fx_cvar_base(f), fx_sym(((const pm_class_variable_target_node_t *)t)->name), v);
    return;
  case PM_GLOBAL_VARIABLE_TARGET_NODE:
    fx_gvar_set(sp_sym_to_s(fx_sym(((const pm_global_variable_target_node_t *)t)->name)), v);
    return;
  case PM_CONSTANT_TARGET_NODE: {
    sp_sym sym = fx_sym(((const pm_constant_target_node_t *)t)->name);
    fx_const_set(f->cref, sym, v);
    fx_const_added(f->cref, sym, v);
    return;
  }
  case PM_CONSTANT_PATH_TARGET_NODE: {
    sp_RbVal sv = pre->data[(*pi)++];
    FxClass *scope = sv.tag == SP_TAG_NIL ? L.object : fx_class_value(sv);
    if (!scope) sp_raise_cls("TypeError", sp_sprintf("%s is not a class/module", sp_poly_inspect(sv)));
    sp_sym sym = fx_sym(((const pm_constant_path_target_node_t *)t)->name);
    fx_const_set(scope, sym, v);
    fx_const_added(scope, sym, v);
    return;
  }
  case PM_CALL_TARGET_NODE: {
    sp_RbVal recv = pre->data[(*pi)++];
    fx_send(recv, sp_sym_to_s(fx_sym(((const pm_call_target_node_t *)t)->name)), 1, &v);
    return;
  }
  case PM_INDEX_TARGET_NODE: {
    sp_RbVal recv = pre->data[(*pi)++], args = pre->data[(*pi)++];
    sp_int argc = sp_poly_length(args);
    sp_RbVal argv[argc + 1];
    for (sp_int i = 0; i < argc; i++) argv[i] = sp_poly_arr_get(args, i);
    argv[argc] = v;
    fx_send(recv, "[]=", (int)argc + 1, argv);
    return;
  }
  case PM_MULTI_TARGET_NODE: {
    const pm_multi_target_node_t *mt = (const pm_multi_target_node_t *)t;
    fx_mw_split(f, t, &mt->lefts, mt->rest, &mt->rights, fx_mw_array(v), pre, pi);
    return;
  }
  default:
    fx_unsupported(t, "target of a multiple assignment");
  }
}

/* What the writes of some targets can do to the array they read: store a
   constant, whose const_added can change it, and run code of the program,
   which can define that hook on the way. A nested target runs code only
   for a value with a to_ary, which the values tell (FX_MW_NEST). */
#define FX_MW_READY 1   /* the record of the node has the answer */
#define FX_MW_CONST 2
#define FX_MW_CODE  4
#define FX_MW_NEST  8

static int fx_mw_list_kinds(const pm_node_list_t *lefts, const pm_node_t *rest, const pm_node_list_t *rights);

static int fx_mw_kinds(const pm_node_t *t) {
  switch (PM_NODE_TYPE(t)) {
  case PM_LOCAL_VARIABLE_TARGET_NODE:
  case PM_INSTANCE_VARIABLE_TARGET_NODE:
  case PM_CLASS_VARIABLE_TARGET_NODE:
    return 0;
  case PM_CONSTANT_TARGET_NODE:
  case PM_CONSTANT_PATH_TARGET_NODE:
    return FX_MW_CONST;
  case PM_SPLAT_NODE: {
    const pm_node_t *e = ((const pm_splat_node_t *)t)->expression;
    return e ? fx_mw_kinds(e) : 0;
  }
  case PM_MULTI_TARGET_NODE: {
    const pm_multi_target_node_t *mt = (const pm_multi_target_node_t *)t;
    int kinds = fx_mw_list_kinds(&mt->lefts, mt->rest, &mt->rights);
    /* (the values of a target nested twice are not looked at) */
    return kinds | (kinds & FX_MW_NEST ? FX_MW_CODE : FX_MW_NEST);
  }
  default:
    return FX_MW_CODE;
  }
}

static int fx_mw_list_kinds(const pm_node_list_t *lefts, const pm_node_t *rest, const pm_node_list_t *rights) {
  int kinds = rest ? fx_mw_kinds(rest) : 0;
  for (size_t i = 0; i < lefts->size; i++) kinds |= fx_mw_kinds(lefts->nodes[i]);
  for (size_t i = 0; i < rights->size; i++) kinds |= fx_mw_kinds(rights->nodes[i]);
  return kinds;
}

/* arr, or a copy of it where a const_added can change it: the later
   targets take the elements it had, as in CRuby. */
static SP_NOINLINE sp_RbVal fx_mw_elements(int kinds, sp_RbVal arr) {
  sp_int len = sp_poly_length(arr);
  int copy = fx_const_added_seen || (kinds & FX_MW_CODE);
  if (!copy && (kinds & FX_MW_NEST))
    for (sp_int i = 0; i < len && !copy; i++) copy = fx_is_fx_object(sp_poly_arr_get(arr, i));
  if (!copy) return arr;
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (sp_int i = 0; i < len; i++) sp_PolyArray_push(a, sp_poly_arr_get(arr, i));
  return sp_box_poly_array(a);
}

/* The targets take the elements of arr: the lefts from the start, the
   rights from the end, and a splat the rest. */
static void fx_mw_split(FxFrame *f, const pm_node_t *n, const pm_node_list_t *lefts, const pm_node_t *rest,
                          const pm_node_list_t *rights, sp_RbVal arr, sp_PolyArray *pre, sp_int *pi) {
  SP_GC_ROOT_RBVAL(arr);
  uint8_t *kinds = &fx_side(n)->mw;
  if (!*kinds) *kinds = (uint8_t)(FX_MW_READY | fx_mw_list_kinds(lefts, rest, rights));
  if ((*kinds & FX_MW_CONST) && (fx_const_added_seen || (*kinds & (FX_MW_CODE | FX_MW_NEST))))
    arr = fx_mw_elements(*kinds, arr);
  sp_int len = sp_poly_length(arr), nl = (sp_int)lefts->size, nr = (sp_int)rights->size;
  for (sp_int i = 0; i < nl && L.ctl == FX_CTL_NONE; i++)
    fx_mw_assign(f, lefts->nodes[i], i < len ? sp_poly_arr_get(arr, i) : sp_box_nil(), pre, pi);
  sp_int rstart = len - nr > nl ? len - nr : nl;
  if (rest && PM_NODE_TYPE_P(rest, PM_SPLAT_NODE) && ((const pm_splat_node_t *)rest)->expression) {
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    for (sp_int i = nl; i < rstart; i++) sp_PolyArray_push(a, sp_poly_arr_get(arr, i));
    if (L.ctl == FX_CTL_NONE)
      fx_mw_assign(f, ((const pm_splat_node_t *)rest)->expression, sp_box_poly_array(a), pre, pi);
  }
  for (sp_int i = 0; i < nr && L.ctl == FX_CTL_NONE; i++)
    fx_mw_assign(f, rights->nodes[i], rstart + i < len ? sp_poly_arr_get(arr, rstart + i) : sp_box_nil(), pre, pi);
}

/* a, b = v: answers v. */
static sp_RbVal fx_multi_write(FxFrame *f, const pm_multi_write_node_t *w) {
  SP_GC_SAVE();
  sp_PolyArray *pre = sp_PolyArray_new();
  SP_GC_ROOT(pre);
  if (!fx_mw_prepare_list(f, &w->lefts, w->rest, &w->rights, pre)) return sp_box_nil();
  sp_RbVal v = fx_eval(f, w->value);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  sp_int pi = 0;
  fx_mw_split(f, (const pm_node_t *)w, &w->lefts, w->rest, &w->rights, fx_mw_array(v), pre, &pi);
  return v;
}

/* x.a ||= v and x.a &&= v: read, test, and write only when needed. x&.a
   answers nil for a nil x, and does not evaluate v. */
static sp_RbVal fx_call_logic_write(FxFrame *f, const pm_node_t *n) {
  SP_GC_SAVE();
  int is_or = PM_NODE_TYPE_P(n, PM_CALL_OR_WRITE_NODE);
  const pm_node_t *recv_n, *value;
  pm_constant_id_t read, write;
  if (is_or) {
    const pm_call_or_write_node_t *w = (const pm_call_or_write_node_t *)n;
    recv_n = w->receiver, value = w->value, read = w->read_name, write = w->write_name;
  } else {
    const pm_call_and_write_node_t *w = (const pm_call_and_write_node_t *)n;
    recv_n = w->receiver, value = w->value, read = w->read_name, write = w->write_name;
  }
  if (!recv_n) fx_unsupported(n, "attribute logic-assign with no receiver");
  sp_RbVal recv = fx_eval(f, recv_n);
  SP_GC_ROOT_RBVAL(recv);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  if (PM_NODE_FLAG_P(n, PM_CALL_NODE_FLAGS_SAFE_NAVIGATION) && recv.tag == SP_TAG_NIL) return recv;
  int check = !PM_NODE_FLAG_P(n, PM_CALL_NODE_FLAGS_IGNORE_VISIBILITY);
  sp_RbVal cur = fx_send_v(recv, sp_sym_to_s(fx_sym(read)), 0, NULL, NULL, check, &f->self);
  if (sp_poly_truthy(cur) == is_or) return cur;
  sp_RbVal v = fx_eval(f, value);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  fx_send_v(recv, sp_sym_to_s(fx_sym(write)), 1, &v, NULL, check, &f->self);
  return v;
}

/* x[i] ||= v and x[i] &&= v: read, test, and write only when needed. */
static sp_RbVal fx_index_logic_write(FxFrame *f, const pm_node_t *n) {
  SP_GC_SAVE();
  int is_or = PM_NODE_TYPE_P(n, PM_INDEX_OR_WRITE_NODE);
  const pm_node_t *recv_n, *value, *block;
  const pm_arguments_node_t *args;
  if (is_or) {
    const pm_index_or_write_node_t *w = (const pm_index_or_write_node_t *)n;
    recv_n = w->receiver, args = w->arguments, value = w->value, block = (const pm_node_t *)w->block;
  } else {
    const pm_index_and_write_node_t *w = (const pm_index_and_write_node_t *)n;
    recv_n = w->receiver, args = w->arguments, value = w->value, block = (const pm_node_t *)w->block;
  }
  if (block) fx_unsupported(n, "block");
  sp_RbVal recv = fx_eval(f, recv_n);
  SP_GC_ROOT_RBVAL(recv);
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  int argc = fx_argc(args);
  sp_RbVal argv[argc + 1];
  if (!fx_args(f, args, argc, argv)) return sp_box_nil();
  sp_RbVal cur = fx_send(recv, "[]", argc, argv);
  if (sp_poly_truthy(cur) == is_or) return cur;
  argv[argc] = fx_eval(f, value);
  _sp_gc_root_push((void **)((uintptr_t)&argv[argc] | (uintptr_t)1));
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  fx_send(recv, "[]=", argc + 1, argv);
  return argv[argc];
}

/* ---- exceptions ---- */

/* The exception that a handler caught, as the runtime left it at the
   landing: the class of the last raise, and the message and the object of
   the slot past top. FX_TRY_LANDED reads it before anything that can park
   (fluxpinel.h), and the sites read its copy, fx_caught(). */
static FxCaught fx_caught_slot(void) {
  return (FxCaught){ (const char *)sp_last_exc_cls, sp_exc_msg[sp_exc_top], sp_exc_obj[sp_exc_top] };
}

/* The object of a caught exception, made now when the runtime raised by
   name. It takes as its cause the exception that a rescue handled when
   the raise happened (sp_pending_cause), as the code of spinel does. */
static sp_Exception *fx_caught_obj(FxCaught *c) {
  int made = !c->obj;
  sp_Exception *e = made ? sp_exc_new_for_catch(c->cls, c->msg) : (sp_Exception *)c->obj;
  /* The caught message is in the handler stack of the runtime only, in the
     slot that the next handler takes: nothing else holds it. The object
     keeps a message of its own, a copy for a raise by name. *c reads the
     message of the object from here on, so a re-raise after code that can
     collect (an ensure clause, the classes of a rescue clause) gives a live
     String, as sp_exc_ensure_obj of the runtime does. The caller roots the
     object. */
  if (c->msg && !sp_exc_msg_empty_given(c->msg) && e->msg) c->msg = e->msg;
  c->obj = e;
  /* the backtrace that the landing read (fx_bt_land) for a raise by name */
  if (!e->backtrace && L.bt && !sp_gc_is_frozen(e)) {
    sp_Exception_set_backtrace(e, L.bt);
    if (L.bt_locs.tag != SP_TAG_NIL) {
      sp_gc_wb(e);
      e->bt_locs = L.bt_locs;
      e->has_bt_locs = 1;
    }
    fx_mark_note(e, L.bt_node);
  }
  L.bt = NULL;
  L.bt_locs = sp_box_nil();
  L.bt_node = NULL;
  if (!e->cause) {
    sp_gc_wb(e);
    e->cause = (sp_Exception *)sp_pending_cause;
  }
  sp_pending_cause = NULL;
  return e;
}

/* Raises a caught exception again, the same object. */
static __attribute__((noreturn)) void fx_reraise(FxCaught c) {
  L.bt_keep = c.obj ? NULL : c.cls;
  sp_pending_exc_obj = c.obj;
  sp_bt_keep = 1;
  sp_raise_cls(c.cls, c.msg);
}

/* Binds `=> target` of a rescue clause. */
static void fx_rescue_bind(FxFrame *f, const pm_node_t *t, sp_RbVal v) {
  if (PM_NODE_TYPE_P(t, PM_LOCAL_VARIABLE_TARGET_NODE)) {
    const pm_local_variable_target_node_t *l = (const pm_local_variable_target_node_t *)t;
    *fx_local(f, t, l->name, l->depth) = v;
    return;
  }
  SP_GC_ROOT_RBVAL(v);
  sp_PolyArray *pre = sp_PolyArray_new();
  SP_GC_ROOT(pre);
  sp_int pi = 0;
  if (fx_mw_prepare(f, t, pre)) fx_mw_assign(f, t, v, pre, &pi);
}

/* Whether a rescue clause takes the exception ev of class cls. A clause
   with no class takes a StandardError. */
static int fx_rescue_takes(FxFrame *f, const pm_rescue_node_t *r, const char *cls, sp_RbVal ev) {
  /* Fiber#kill unwinds with this: ensure clauses run, no rescue takes it */
  if (!strcmp(cls, "FiberKillSignal")) return 0;
  if (r->exceptions.size == 0) return sp_exc_is_standard_error(cls);
  sp_RbVal t = sp_box_nil();
  SP_GC_ROOT_RBVAL(t);
  for (size_t i = 0; i < r->exceptions.size; i++) {
    const pm_node_t *x = r->exceptions.nodes[i];
    if (PM_NODE_TYPE_P(x, PM_SPLAT_NODE)) {
      t = fx_eval(f, ((const pm_splat_node_t *)x)->expression);
      for (sp_int j = 0; fx_is_array_value(t) && j < sp_poly_length(t); j++)
        if (fx_exc_matches(cls, ev, sp_poly_arr_get(t, j))) return 1;
      continue;
    }
    t = fx_eval(f, x);
    if (fx_exc_matches(cls, ev, t)) return 1;
  }
  return 0;
}

/* The rescue clauses for a caught exception: the first that takes it
   runs, else the exception goes on. Sets *retry for a retry. */
static sp_RbVal fx_rescue_run(FxFrame *f, const pm_rescue_node_t *r, FxCaught c, int *retry) {
  sp_Exception *e = fx_caught_obj(&c);
  SP_GC_ROOT(e);
  sp_RbVal ev = fx_exc_box(e);
  SP_GC_ROOT_RBVAL(ev);
  for (; r; r = r->subsequent) {
    sp_rescue_push(e);   /* $! in the classes of the clause and their === */
    const int takes = fx_rescue_takes(f, r, c.cls, ev);
    sp_rescue_sp--;
    if (!takes) continue;
    sp_rescue_push(e);
    if (r->reference) fx_rescue_bind(f, r->reference, ev);
    sp_RbVal v = fx_eval_stmts(f, r->statements);
    sp_rescue_sp--;
    if (L.ctl == FX_CTL_RETRY) {
      L.ctl = FX_CTL_NONE;
      *retry = 1;
    }
    return v;
  }
  fx_reraise(c);
}

/* begin/rescue/else: the body under a handler, then the else clause when
   nothing was raised. A rescue clause runs outside the handler, so a raise
   in it goes to the next handler out. */
static sp_RbVal fx_rescue(FxFrame *f, const pm_begin_node_t *b) {
  SP_GC_SAVE();
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  const int depth = fx_fs()->depth;
  /* the empty statement: FX_TRY_PUSH starts with a declaration, which a
     label cannot stand before */
retry:;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    v = fx_eval_stmts(f, b->statements);
    sp_exc_top--;
  } else {
    FX_TRY_LANDED(depth);
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    FxCaught c = fx_caught();
    int again = 0;
    v = fx_rescue_run(f, b->rescue_clause, c, &again);
    if (again) goto retry;
    return v;
  }
  if (L.ctl == FX_CTL_NONE && b->else_clause) v = fx_eval(f, (const pm_node_t *)b->else_clause);
  return v;
}

/* begin/ensure: the ensure clause runs after the body, after a jump out of
   it, and after a raise, which then goes on. A jump in the ensure clause
   takes the place of the jump or the raise that was passing. */
static sp_RbVal fx_begin(FxFrame *f, const pm_begin_node_t *b) {
  if (!b->ensure_clause) return b->rescue_clause ? fx_rescue(f, b) : fx_eval_stmts(f, b->statements);
  SP_GC_SAVE();
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  const int depth = fx_fs()->depth;
  FxCaught c = { NULL, NULL, NULL };
  sp_Exception *exc = NULL;
  SP_GC_ROOT(exc);
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    v = b->rescue_clause ? fx_rescue(f, b) : fx_eval_stmts(f, b->statements);
    sp_exc_top--;
  } else {
    FX_TRY_LANDED(depth);
    if (sp_unwind_kind != SP_UNWIND_NONE) {
      /* the throw waits while the clause runs, which can catch, throw, rescue
         and switch threads itself; a jump out of the clause replaces it */
      sp_unwind_state uw = sp_unwind_pause();
      SP_GC_ROOT_RBVAL(uw.value);
      L.ctl = FX_CTL_NONE;
      fx_eval_stmts(f, b->ensure_clause->statements);
      if (L.ctl != FX_CTL_NONE) return sp_box_nil();
      sp_unwind_restore(&uw);
      sp_unwind_resume();
    }
    c = fx_caught();
    exc = fx_caught_obj(&c);
  }
  /* the jump that passes through the ensure clause */
  FxCtl ctl = L.ctl;
  sp_RbVal ctl_val = L.ctl_val;
  SP_GC_ROOT_RBVAL(ctl_val);
  const void *ctl_target = L.ctl_target;
  L.ctl = FX_CTL_NONE;
  if (exc) sp_rescue_push(exc);
  fx_eval_stmts(f, b->ensure_clause->statements);
  if (exc) sp_rescue_sp--;
  if (L.ctl != FX_CTL_NONE) return sp_box_nil();
  L.ctl = ctl;
  L.ctl_val = ctl_val;
  L.ctl_target = ctl_target;
  if (exc) fx_reraise(c);
  return v;
}

/* Kernel#loop: a StopIteration ends the loop, as Enumerator#next raises
   it at the end, and the loop answers its result. Any other exception
   goes on. */
static sp_RbVal fx_loop(const FxBlock *blk) {
  SP_GC_SAVE();
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    for (;;) {
      fx_yield(blk, 0, NULL);
      if (L.ctl != FX_CTL_NONE) break;
    }
    sp_exc_top--;
    return sp_box_nil();
  }
  FX_TRY_LANDED(depth);
  if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
  FxCaught c = fx_caught();
  if (!sp_exc_cls_matches(c.cls, "StopIteration")) fx_reraise(c);
  return sp_exc_result(fx_caught_obj(&c));
}

/* Kernel#catch: the block under a catch entry, as the code that spinel
   emits does (src/codegen_call_kernel.c). A throw of the tag lands here,
   and the catch answers the value of the throw. With no tag, a new Object
   is the tag. The landing restores the GC roots, the frame stack, and the
   exception that an ensure clause had in flight when it threw. */
static sp_RbVal fx_catch(int argc, sp_RbVal *argv, const FxBlock *blk) {
  SP_GC_SAVE();
  sp_RbVal tag = argc ? argv[0] : fx_new_object(L.object);
  SP_GC_ROOT_RBVAL(tag);
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  const int depth = fx_fs()->depth, lockmark = fx_lock_depth();
  void *const cause = sp_inflight_cause;
  const int rescue_sp = sp_rescue_sp;
  sp_catch_check_depth();
  const int top = sp_catch_top;
  /* a throw out of a method of the kernel leaves the break scope of its
     call (fx_extm_invoke_landed): the landing drops the scopes above */
  const int brk_top = sp_brk_top;
  sp_catch_tag[top] = sp_catch_tag_of(tag, &sp_catch_tag_kind[top]);
  sp_catch_val[top] = sp_box_nil();
  sp_catch_exc_top[top] = sp_exc_top;
  sp_catch_rootmark[top] = sp_gc_nroots;
  sp_catch_top++;
  if (setjmp(sp_catch_stack[top]) == 0) {
    v = fx_yield(blk, 1, &tag);
    sp_catch_top = top;
    return v;
  }
  sp_gc_nroots = sp_catch_rootmark[top];
  sp_inflight_cause = cause;
  sp_rescue_sp = rescue_sp;
  /* a throw from a script that the kernel ran gave the walker lock up on
     its way (FX_LOCKED). The entry marks the value of the throw until the
     lock is back: a lock can park and collect. */
  fx_lock_set_depth(lockmark);
  sp_catch_top = top;
  sp_brk_top = brk_top;
  fx_fs()->depth = depth;
  fx_load_path_landed(__builtin_frame_address(0));
  L.ctl = FX_CTL_NONE;
  L.kwhash = NULL;
  return sp_catch_val[top];
}

/* expr rescue fallback: a StandardError from expr gives fallback. */
static sp_RbVal fx_rescue_modifier(FxFrame *f, const pm_rescue_modifier_node_t *n) {
  SP_GC_SAVE();
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    v = fx_eval(f, n->expression);
    sp_exc_top--;
    return v;
  }
  FX_TRY_LANDED(depth);
  if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
  FxCaught c = fx_caught();
  if (!sp_exc_is_standard_error(c.cls) || !strcmp(c.cls, "FiberKillSignal")) fx_reraise(c);
  /* $! is the exception while the fallback runs */
  sp_Exception *e = fx_caught_obj(&c);
  SP_GC_ROOT(e);
  sp_rescue_push(e);
  v = fx_eval(f, n->rescue_expression);
  sp_rescue_sp--;
  return v;
}

/* ---- defined? ---- */

/* Evaluates n for defined?: 0 when it raises a StandardError, which
   defined? answers as nil. */
static int fx_defined_eval(FxFrame *f, const pm_node_t *n, sp_RbVal *out) {
  SP_GC_SAVE();
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    *out = fx_eval(f, n);
    sp_exc_top--;
    return L.ctl == FX_CTL_NONE;
  }
  FX_TRY_LANDED(depth);
  if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
  FxCaught c = fx_caught();
  if (!sp_exc_is_standard_error(c.cls) || !strcmp(c.cls, "FiberKillSignal")) fx_reraise(c);
  return 0;
}

/* The name of the global variable of an alias: $x, or a back reference
   ($&), whose node is its own kind. */
static pm_constant_id_t fx_gvar_node_name(const pm_node_t *n) {
  if (PM_NODE_TYPE_P(n, PM_GLOBAL_VARIABLE_READ_NODE)) return ((const pm_global_variable_read_node_t *)n)->name;
  if (PM_NODE_TYPE_P(n, PM_BACK_REFERENCE_READ_NODE)) return ((const pm_back_reference_read_node_t *)n)->name;
  fx_unsupported(n, "alias of a global variable of this kind");
}

/* The globals that are there with no assignment (the back references
   among them for an alias of one: the node of the name itself is its
   own kind, defined by the last match). */
static int fx_gvar_builtin(const char *g) {
  static const char *const names[] = { "$!", "$~", "$_", "$stdout", "$stderr", "$stdin", "$/", "$?", "$$",
                                       "$0", "$PROGRAM_NAME", "$*", "$LOAD_PATH", "$LOADED_FEATURES",
                                       "$VERBOSE", "$DEBUG", "$,", "$;", "$\\", "$@", "$&", "$`", "$'", "$+",
                                       NULL };
  for (int i = 0; names[i]; i++) if (!strcmp(g, names[i])) return 1;
  return 0;
}

static const char *fx_defined(FxFrame *f, const pm_node_t *n);

/* Whether each of the nodes is defined. */
static int fx_defined_all(FxFrame *f, const pm_node_list_t *list) {
  for (size_t i = 0; i < list->size; i++) {
    const pm_node_t *e = list->nodes[i];
    if (PM_NODE_TYPE_P(e, PM_SPLAT_NODE)) e = ((const pm_splat_node_t *)e)->expression;
    if (e && !fx_defined(f, e)) return 0;
  }
  return 1;
}

/* Whether a call with no receiver reaches a method: one of the program, a
   builtin one, a method of Kernel, or a method of Module (and Class) when
   self is a module (or a class). */
/* An instance of a subclass of BasicObject has the methods of its class
   and those of BasicObject, but not those of Kernel. */
static int fx_defined_basic(sp_RbVal self, sp_RbVal name, int priv, int *hit) {
  if (fx_is_a(self, L.object)) return 0;
  const FxMethod *m = fx_find_method(fx_lookup_class(self), (sp_sym)name.v.i);
  *hit = (m && (priv || m->vis == FX_VIS_PUBLIC)) || !fx_basic_only(self, sp_sym_to_s((sp_sym)name.v.i));
  return 1;
}

static int fx_defined_fcall(sp_RbVal self, sp_RbVal name) {
  int hit;
  if (fx_defined_basic(self, name, 1, &hit)) return hit;
  const char *n = sp_sym_to_s((sp_sym)name.v.i);
  FxClass *k = fx_class_value(self);
  /* a module has no superclass, new or allocate */
  if (k && k->is_module && (!strcmp(n, "superclass") || !strcmp(n, "new") || !strcmp(n, "allocate"))) return 0;
  if (sp_poly_truthy(fx_respond_to(self, name, sp_box_bool(1)))) return 1;
  if (fx_object_method_name(n)) return 1;
  if (!k) return 0;
  static const char *const mod[] = {
    "name", "to_s", "inspect", "ancestors", "attr", "attr_accessor", "attr_reader", "attr_writer",
    "private", "public", "protected", "module_function", "private_constant", "public_constant",
    "private_class_method", "public_class_method", "define_method", "alias_method", "remove_method",
    "undef_method", "instance_method", "public_instance_method", "method_defined?", "instance_methods",
    "include", "include?", "prepend", "extend", "const_get", "const_set", "const_defined?", "constants",
    "class_eval", "module_eval", "class_exec", "module_exec", "class_variable_get", "class_variable_set",
    "class_variable_defined?", "class_variables", "remove_class_variable", NULL };
  static const char *const cls[] = { "new", "allocate", "superclass", "subclasses", NULL };
  for (int i = 0; mod[i]; i++) if (!strcmp(n, mod[i])) return strcmp(n, "module_function") || k->is_module;
  if (!k->is_module)
    for (int i = 0; cls[i]; i++) if (!strcmp(n, cls[i])) return 1;
  return 0;
}

/* The method of the running frame, through the frames of its blocks. */
static const FxMethod *fx_frame_method(const FxFrame *f) {
  for (; f; f = f->parent) if (f->method) return f->method;
  return NULL;
}

/* What defined?(n) answers, as CRuby's defined_expr: the kind of the
   expression, or NULL (nil) when a name in it is not defined. A receiver
   runs; a StandardError that it raises answers nil. */
static const char *fx_defined(FxFrame *f, const pm_node_t *n) {
  switch (PM_NODE_TYPE(n)) {
  case PM_NIL_NODE:
    return "nil";
  case PM_TRUE_NODE:
    return "true";
  case PM_FALSE_NODE:
    return "false";
  case PM_SELF_NODE:
    return "self";
  case PM_PARENTHESES_NODE: {
    const pm_node_t *b = ((const pm_parentheses_node_t *)n)->body;
    if (!b) return "nil";
    if (b && PM_NODE_TYPE_P(b, PM_STATEMENTS_NODE) && ((const pm_statements_node_t *)b)->body.size == 1)
      return fx_defined(f, ((const pm_statements_node_t *)b)->body.nodes[0]);
    return "expression";
  }
  case PM_ARRAY_NODE:
    return fx_defined_all(f, &((const pm_array_node_t *)n)->elements) ? "expression" : NULL;
  case PM_LOCAL_VARIABLE_READ_NODE:
  case PM_IT_LOCAL_VARIABLE_READ_NODE:
    return "local-variable";
  case PM_INSTANCE_VARIABLE_READ_NODE: {
    return fx_ivar_defined(f->self, fx_sym(((const pm_instance_variable_read_node_t *)n)->name)) ? "instance-variable"
                                                                                                 : NULL;
  }
  case PM_CLASS_VARIABLE_READ_NODE: {
    if (!f->cref || f->cref == L.object) return NULL;
    return fx_cvar_find(f->cref, fx_sym(((const pm_class_variable_read_node_t *)n)->name), NULL) ? "class variable"
                                                                                                 : NULL;
  }
  case PM_GLOBAL_VARIABLE_READ_NODE: {
    const char *g = fx_gvar_canon(sp_sym_to_s(fx_sym(((const pm_global_variable_read_node_t *)n)->name)));
    return fx_gvar_builtin(g) || fx_gvar_slot(sp_sym_intern(g)) ? "global-variable" : NULL;
  }
  case PM_BACK_REFERENCE_READ_NODE:
    return fx_re_last().tag == SP_TAG_NIL ? NULL : "global-variable";
  case PM_NUMBERED_REFERENCE_READ_NODE: {
    sp_RbVal m = fx_re_last();
    if (m.tag == SP_TAG_NIL) return NULL;
    SP_GC_ROOT_RBVAL(m);
    sp_RbVal i = sp_box_int((sp_int)((const pm_numbered_reference_read_node_t *)n)->number);
    return fx_send(m, "[]", 1, &i).tag == SP_TAG_NIL ? NULL : "global-variable";
  }
  case PM_CONSTANT_READ_NODE: {
    /* a lookup with no read, so that a missing constant is not a gap of
       Fluxpinel (fx_const_missing) */
    sp_RbVal v;
    return fx_const_lookup_peek(f, fx_sym(((const pm_constant_read_node_t *)n)->name), &v) ? "constant" : NULL;
  }
  case PM_CONSTANT_PATH_NODE: {
    const pm_constant_path_node_t *p = (const pm_constant_path_node_t *)n;
    FxClass *scope = L.object;
    if (p->parent) {
      if (!fx_defined(f, p->parent)) return NULL;
      sp_RbVal pv;
      if (!fx_defined_eval(f, p->parent, &pv)) return NULL;
      scope = fx_class_value(pv);
      if (!scope) return NULL;
    }
    sp_RbVal v;
    sp_sym name = fx_sym(p->name);
    if (fx_const_private(scope, name)) return NULL;
    if (scope == L.object) return fx_const_scoped_peek(L.object, name, &v) ? "constant" : NULL;
    /* A::X looks in A and its ancestors, but not in Object, as CRuby's
       rb_const_defined_from; a builtin class also has its nested ones */
    for (const FxEntry *e = fx_anc_first(scope); e; e = fx_anc_next(e)) {
      if (e->mod == L.object) continue;
      if (fx_const_autoload_dead(e->mod, name)) return NULL;
      if (fx_const_find(e->mod, name, 0)) return "constant";
    }
    if ((scope->cls_id < 0 || fx_kernel_cls(scope->cls_id)) && fx_const_scoped_peek(scope, name, &v)) return "constant";
    return NULL;
  }
  case PM_CALL_NODE: {
    const pm_call_node_t *c = (const pm_call_node_t *)n;
    if (c->arguments && !fx_defined_all(f, &c->arguments->arguments)) return NULL;
    sp_RbVal name = sp_box_sym(fx_sym(c->name));
    if (!c->receiver) return fx_defined_fcall(f->self, name) ? "method" : NULL;
    if (!fx_defined(f, c->receiver)) return NULL;
    sp_RbVal r;
    if (!fx_defined_eval(f, c->receiver, &r)) return NULL;
    SP_GC_ROOT_RBVAL(r);
    /* a call with a receiver, self.x too, asks for a public method, as CRuby */
    int hit;
    if (fx_defined_basic(r, name, 0, &hit)) return hit ? "method" : NULL;
    return sp_poly_truthy(fx_respond_to_as(r, name, sp_box_bool(0), 0)) ? "method" : NULL;
  }
  case PM_YIELD_NODE:
    return f->block ? "yield" : NULL;
  case PM_SUPER_NODE:
  case PM_FORWARDING_SUPER_NODE: {
    const FxFrame *mf = f;
    while (mf && !mf->method) mf = mf->parent;
    const FxMethod *m = mf ? mf->method : NULL;
    if (!m) return NULL;
    const FxEntry *at = NULL;
    FxClass *sk = f->self.tag == SP_TAG_CLASS ? fx_class_value(f->self) : NULL;
    if (fx_find_super(sk ? fx_meta_of(sk) : fx_lookup_class(f->self), m, mf->entry, mf->gen, &at)) return "super";
    if (at) return NULL;   /* an undef */
    /* the builtin method of the first name of an alias, as the super does;
       a private one counts too */
    const char *sn = sp_sym_to_s(m->orig != FX_NO_SYM ? m->orig : m->name);
    if (fx_builtin_responds(f->self, sn)) return "super";
    /* a method of a builtin module that the class includes (clamp of
       Comparable, map of Enumerable), or a function of Math */
    if (fx_is_fx_object(f->self) && !m->single && fx_rs_responds(f->self, sn)) return "super";
    if (fx_math_in(f->self, m) && fx_rs_singleton("Math", sn)) return "super";
    return fx_builtin_private(sk ? fx_builtin(sk->is_module ? "Module" : "Class") : fx_class_of(f->self), m->owner,
                              m->single, sn) ? "super" : NULL;
  }
  case PM_LOCAL_VARIABLE_WRITE_NODE:
  case PM_LOCAL_VARIABLE_OPERATOR_WRITE_NODE:
  case PM_LOCAL_VARIABLE_OR_WRITE_NODE:
  case PM_LOCAL_VARIABLE_AND_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_OPERATOR_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_OR_WRITE_NODE:
  case PM_INSTANCE_VARIABLE_AND_WRITE_NODE:
  case PM_CLASS_VARIABLE_WRITE_NODE:
  case PM_CLASS_VARIABLE_OPERATOR_WRITE_NODE:
  case PM_CLASS_VARIABLE_OR_WRITE_NODE:
  case PM_CLASS_VARIABLE_AND_WRITE_NODE:
  case PM_GLOBAL_VARIABLE_WRITE_NODE:
  case PM_GLOBAL_VARIABLE_OPERATOR_WRITE_NODE:
  case PM_GLOBAL_VARIABLE_OR_WRITE_NODE:
  case PM_GLOBAL_VARIABLE_AND_WRITE_NODE:
  case PM_CONSTANT_WRITE_NODE:
  case PM_CONSTANT_OPERATOR_WRITE_NODE:
  case PM_CONSTANT_OR_WRITE_NODE:
  case PM_CONSTANT_AND_WRITE_NODE:
  case PM_CONSTANT_PATH_WRITE_NODE:
  case PM_CONSTANT_PATH_OPERATOR_WRITE_NODE:
  case PM_CONSTANT_PATH_OR_WRITE_NODE:
  case PM_CONSTANT_PATH_AND_WRITE_NODE:
  case PM_CALL_OPERATOR_WRITE_NODE:
  case PM_CALL_OR_WRITE_NODE:
  case PM_CALL_AND_WRITE_NODE:
  case PM_INDEX_OPERATOR_WRITE_NODE:
  case PM_INDEX_OR_WRITE_NODE:
  case PM_INDEX_AND_WRITE_NODE:
  case PM_MULTI_WRITE_NODE:
    return "assignment";
  default:
    return "expression";
  }
}

/* ---- the evaluator ---- */

static SP_NOINLINE sp_RbVal fx_eval_slow(FxFrame *f, const pm_node_t *n) {
  switch (PM_NODE_TYPE(n)) {
  case PM_RATIONAL_NODE: {
    /* prism gives the parts reduced: 1.5r is 3/2 */
    const pm_rational_node_t *r = (const pm_rational_node_t *)n;
    sp_RbVal num = fx_integer(&r->numerator);
    SP_GC_ROOT_RBVAL(num);
    sp_RbVal den = fx_integer(&r->denominator);
    SP_GC_ROOT_RBVAL(den);
    /* a part beyond 64 bits makes a big Rational */
    if (num.tag == SP_TAG_BIGINT || den.tag == SP_TAG_BIGINT) {
      sp_Bigint *bn = sp_poly_as_bigint(num);
      SP_GC_ROOT(bn);
      return sp_box_brat(bn, sp_poly_as_bigint(den));
    }
    return sp_box_rational(sp_rational_new(num.v.i, den.v.i));
  }
  case PM_IMAGINARY_NODE: {
    /* 2i, 1.5i and 3ri: the number is the imaginary part, of its kind */
    sp_RbVal v = fx_eval(f, ((const pm_imaginary_node_t *)n)->numeric);
    return sp_poly_i(v);
  }
  case PM_STRING_NODE: {
    const pm_string_t *s = &((const pm_string_node_t *)n)->unescaped;
    if (fx_lit_binary(n)) {
      sp_RbVal v = fx_binary_literal(s);
      return fx_lit_frozen_p(n, PM_STRING_FLAGS_FROZEN) ? sp_poly_neg_chk(v) : v;
    }
    if (fx_lit_frozen_p(n, PM_STRING_FLAGS_FROZEN))
      return fx_frozen_literal(pm_string_source(s), pm_string_length(s));
    return fx_new_string(pm_string_source(s), pm_string_length(s));
  }
  case PM_INTERPOLATED_STRING_NODE: {
    const pm_node_list_t *parts = &((const pm_interpolated_string_node_t *)n)->parts;
    sp_RbVal v = fx_interpolate(f, parts);
    /* adjacent literals ("a" "b") and "a" "#{'b'}" are one frozen String of
       the joined text: prism sets the mark only when every part is a static
       string. A `#{}` of another kind, or the mark of a file that says
       `false`, leaves the literal mutable. */
    if (fx_lit_frozen_p(n, PM_INTERPOLATED_STRING_NODE_FLAGS_FROZEN) &&
        L.ctl == FX_CTL_NONE && fx_is_string(v)) {
      SP_GC_ROOT_RBVAL(v);
      const char *s = sp_rbval_string_bytes(v);
      return fx_frozen_literal((const uint8_t *)s, sp_str_byte_len(s));
    }
    return v;
  }
  /* a backtick literal is a call of the method ` of self with the command,
     frozen when it is a plain literal, as in CRuby: a method of the program
     by that name answers it, else Kernel's runs the command */
  case PM_X_STRING_NODE: {
    SP_GC_SAVE();
    const pm_string_t *s = &((const pm_x_string_node_t *)n)->unescaped;
    sp_RbVal cmd = fx_new_string(pm_string_source(s), pm_string_length(s));
    SP_GC_ROOT_RBVAL(cmd);
    cmd = fx_send(cmd, "freeze", 0, NULL);
    return fx_call_self(f, "`", 1, &cmd, NULL);
  }
  case PM_INTERPOLATED_X_STRING_NODE: {
    SP_GC_SAVE();
    sp_RbVal cmd = fx_interpolate(f, &((const pm_interpolated_x_string_node_t *)n)->parts);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    SP_GC_ROOT_RBVAL(cmd);
    return fx_call_self(f, "`", 1, &cmd, NULL);
  }
  case PM_INTERPOLATED_SYMBOL_NODE: {
    sp_RbVal s = fx_interpolate(f, &((const pm_interpolated_symbol_node_t *)n)->parts);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    return fx_send(s, "to_sym", 0, NULL);
  }
  case PM_SYMBOL_NODE: {
    FxSide *side = fx_side(n);
    if (!side->symbol.known) {
      const pm_string_t *s = &((const pm_symbol_node_t *)n)->unescaped;
      side->symbol.id = fx_sym_intern_n((const char *)pm_string_source(s), pm_string_length(s));
      side->symbol.known = 1;
    }
    return sp_box_sym(side->symbol.id);
  }
  case PM_ARRAY_NODE:
    return fx_array(f, (const pm_array_node_t *)n);
  case PM_LOCAL_VARIABLE_WRITE_NODE: {
    const pm_local_variable_write_node_t *w = (const pm_local_variable_write_node_t *)n;
    sp_RbVal v = fx_eval(f, w->value);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    *fx_local_cached(f, n, w->name, w->depth, 1) = v;
    return v;
  }
  case PM_LOCAL_VARIABLE_OPERATOR_WRITE_NODE: {
    const pm_local_variable_operator_write_node_t *w = (const pm_local_variable_operator_write_node_t *)n;
    /* x OP= v reads x before v runs, as CRuby does. The operand can make
       a Proc, which moves the slots: the write looks the slot up again. */
    sp_RbVal cur = *fx_local_cached(f, n, w->name, w->depth, 0);
    SP_GC_ROOT_RBVAL(cur);
    sp_RbVal v = fx_eval(f, w->value);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    sp_RbVal r = fx_op(cur, w->binary_operator, v);
    return *fx_local_cached(f, n, w->name, w->depth, 1) = r;
  }
  case PM_AND_NODE: {
    const pm_and_node_t *a = (const pm_and_node_t *)n;
    sp_RbVal l = fx_eval(f, a->left);
    if (L.ctl != FX_CTL_NONE || !sp_poly_truthy(l)) return l;
    return fx_eval(f, a->right);
  }
  case PM_OR_NODE: {
    const pm_or_node_t *o = (const pm_or_node_t *)n;
    sp_RbVal l = fx_eval(f, o->left);
    if (L.ctl != FX_CTL_NONE || sp_poly_truthy(l)) return l;
    return fx_eval(f, o->right);
  }
  case PM_UNLESS_NODE: {
    const pm_unless_node_t *u = (const pm_unless_node_t *)n;
    sp_RbVal c = fx_eval(f, u->predicate);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    if (!sp_poly_truthy(c)) return fx_eval_stmts(f, u->statements);
    return u->else_clause ? fx_eval(f, (const pm_node_t *)u->else_clause) : sp_box_nil();
  }
  case PM_ELSE_NODE:
    return fx_eval_stmts(f, ((const pm_else_node_t *)n)->statements);
  case PM_CASE_NODE:
    return fx_case(f, (const pm_case_node_t *)n);
  case PM_CASE_MATCH_NODE:
    return fx_case_match(f, (const pm_case_match_node_t *)n);
  case PM_DEFINED_NODE: {
    const char *k = fx_defined(f, ((const pm_defined_node_t *)n)->value);
    /* CRuby answers a frozen String */
    return fx_box_str_frozen(k);
  }
  case PM_MATCH_PREDICATE_NODE: {
    const pm_match_predicate_node_t *m = (const pm_match_predicate_node_t *)n;
    return fx_match(f, m->value, m->pattern, 0);
  }
  case PM_MATCH_REQUIRED_NODE: {
    const pm_match_required_node_t *m = (const pm_match_required_node_t *)n;
    return fx_match(f, m->value, m->pattern, 1);
  }
  case PM_WHILE_NODE: {
    const pm_while_node_t *w = (const pm_while_node_t *)n;
    return fx_while(f, w->predicate, w->statements, 0, PM_NODE_FLAG_P(n, PM_LOOP_FLAGS_BEGIN_MODIFIER));
  }
  case PM_UNTIL_NODE: {
    const pm_until_node_t *u = (const pm_until_node_t *)n;
    return fx_while(f, u->predicate, u->statements, 1, PM_NODE_FLAG_P(n, PM_LOOP_FLAGS_BEGIN_MODIFIER));
  }
  case PM_FOR_NODE:
    return fx_for(f, (const pm_for_node_t *)n);
  case PM_REDO_NODE:
    L.ctl = FX_CTL_REDO;
    L.ctl_val = sp_box_nil();
    return sp_box_nil();
  case PM_RETURN_NODE:
    return fx_jump(f, FX_CTL_RETURN, ((const pm_return_node_t *)n)->arguments);
  case PM_BREAK_NODE:
    return fx_jump(f, FX_CTL_BREAK, ((const pm_break_node_t *)n)->arguments);
  case PM_NEXT_NODE:
    return fx_jump(f, FX_CTL_NEXT, ((const pm_next_node_t *)n)->arguments);
  case PM_DEF_NODE: {
    const pm_def_node_t *d = (const pm_def_node_t *)n;
    fx_define(f, d);
    return sp_box_sym(fx_sym(d->name));
  }
  case PM_ALIAS_METHOD_NODE: {
    const pm_alias_method_node_t *a = (const pm_alias_method_node_t *)n;
    if (!PM_NODE_TYPE_P(a->new_name, PM_SYMBOL_NODE) || !PM_NODE_TYPE_P(a->old_name, PM_SYMBOL_NODE))
      fx_unsupported(n, "alias of an interpolated name");
    sp_RbVal to = fx_eval(f, a->new_name), from = fx_eval(f, a->old_name);
    int sing = 0;
    FxClass *k = fx_eval_method_target(f, &sing);
    fx_alias(k, sing, (sp_sym)to.v.i, (sp_sym)from.v.i);
    return sp_box_nil();
  }
  /* alias $new $old: the names are one variable (fx_gvar_alias); a name
     of a back reference ($&) is a node of its own */
  case PM_ALIAS_GLOBAL_VARIABLE_NODE: {
    const pm_alias_global_variable_node_t *a = (const pm_alias_global_variable_node_t *)n;
    fx_gvar_alias(fx_sym(fx_gvar_node_name(a->new_name)), sp_sym_to_s(fx_sym(fx_gvar_node_name(a->old_name))));
    return sp_box_nil();
  }
  /* `# shareable_constant_value:` wraps each constant write */
  case PM_SHAREABLE_CONSTANT_NODE:
    return fx_const_write(f, ((const pm_shareable_constant_node_t *)n)->write, 1);
  case PM_UNDEF_NODE: {
    const pm_undef_node_t *u = (const pm_undef_node_t *)n;
    int sing = 0;
    FxClass *k = fx_eval_method_target(f, &sing);
    for (size_t i = 0; i < u->names.size; i++) {
      if (!PM_NODE_TYPE_P(u->names.nodes[i], PM_SYMBOL_NODE)) fx_unsupported(n, "undef of an interpolated name");
      sp_RbVal s = fx_eval(f, u->names.nodes[i]);
      fx_undef(k, sing, (sp_sym)s.v.i);
    }
    return sp_box_nil();
  }
  case PM_CALL_OPERATOR_WRITE_NODE:
    return fx_call_op_write(f, (const pm_call_operator_write_node_t *)n);
  case PM_INDEX_OPERATOR_WRITE_NODE:
    return fx_index_op_write(f, (const pm_index_operator_write_node_t *)n);
  case PM_MULTI_WRITE_NODE:
    return fx_multi_write(f, (const pm_multi_write_node_t *)n);
  case PM_SUPER_NODE: {
    const pm_super_node_t *s = (const pm_super_node_t *)n;
    return fx_super(f, n, s->arguments, 0, s->block);
  }
  case PM_FORWARDING_SUPER_NODE:
    return fx_super(f, n, NULL, 1, (const pm_node_t *)((const pm_forwarding_super_node_t *)n)->block);
  case PM_YIELD_NODE: {
    SP_GC_SAVE();
    const pm_arguments_node_t *args = ((const pm_yield_node_t *)n)->arguments;
    FX_ARGS(f, args, argc, argv, kw, ok);
    if (!ok) return sp_box_nil();
    if (!f->block) sp_raise_cls("LocalJumpError", "no block given (yield)");
    L.kwhash = kw;
    L.kwnone = kw_none;
    fx_flagged_kw = kw_flagged;
    sp_RbVal v = fx_yield(f->block, argc, argv);
    L.kwhash = L.kwnone = NULL;
    return v;
  }
  case PM_LAMBDA_NODE: {
    FxBlock b = { .node = n, .home = f, .serial = f->serial, .fs = f->fs, .depth = f->depth, .re_home = sp_re_home(), .lambda = 1 };
    return fx_block_proc(&b);
  }
  case PM_IT_LOCAL_VARIABLE_READ_NODE:
    return *f->it;
  case PM_RANGE_NODE:
    return fx_range(f, (const pm_range_node_t *)n);
  case PM_HASH_NODE:
    return fx_hash_lit(f, &((const pm_hash_node_t *)n)->elements, 0);
  case PM_KEYWORD_HASH_NODE:
    return fx_hash_lit(f, &((const pm_keyword_hash_node_t *)n)->elements, 1);
  case PM_INDEX_OR_WRITE_NODE:
  case PM_INDEX_AND_WRITE_NODE:
    return fx_index_logic_write(f, n);
  case PM_CALL_OR_WRITE_NODE:
  case PM_CALL_AND_WRITE_NODE:
    return fx_call_logic_write(f, n);
  case PM_CLASS_NODE: {
    const pm_class_node_t *c = (const pm_class_node_t *)n;
    return fx_class_def(f, c->constant_path, c->superclass, c->body, &c->locals, 0);
  }
  case PM_MODULE_NODE: {
    const pm_module_node_t *m = (const pm_module_node_t *)n;
    return fx_class_def(f, m->constant_path, NULL, m->body, &m->locals, 1);
  }
  case PM_SINGLETON_CLASS_NODE:
    return fx_singleton_class(f, (const pm_singleton_class_node_t *)n);
  case PM_CONSTANT_READ_NODE:
  case PM_CONSTANT_PATH_NODE:
    return fx_const_read(f, n);
  case PM_CONSTANT_WRITE_NODE:
  case PM_CONSTANT_PATH_WRITE_NODE:
  case PM_CONSTANT_OPERATOR_WRITE_NODE:
  case PM_CONSTANT_OR_WRITE_NODE:
  case PM_CONSTANT_AND_WRITE_NODE:
  case PM_CONSTANT_PATH_OPERATOR_WRITE_NODE:
  case PM_CONSTANT_PATH_OR_WRITE_NODE:
  case PM_CONSTANT_PATH_AND_WRITE_NODE:
    return fx_const_write(f, n, 0);
  case PM_CLASS_VARIABLE_READ_NODE:
    return fx_cvar_get(fx_cvar_base(f), fx_sym(((const pm_class_variable_read_node_t *)n)->name));
  case PM_CLASS_VARIABLE_WRITE_NODE: {
    const pm_class_variable_write_node_t *w = (const pm_class_variable_write_node_t *)n;
    FxClass *c = fx_cvar_base(f);
    sp_RbVal v = fx_eval(f, w->value);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    fx_cvar_set(c, fx_sym(w->name), v);
    return v;
  }
  case PM_CLASS_VARIABLE_OPERATOR_WRITE_NODE: {
    const pm_class_variable_operator_write_node_t *w = (const pm_class_variable_operator_write_node_t *)n;
    FxClass *c = fx_cvar_base(f);
    sp_sym name = fx_sym(w->name);
    sp_RbVal cur = fx_cvar_get(c, name);
    SP_GC_ROOT_RBVAL(cur);
    sp_RbVal v = fx_eval(f, w->value);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    sp_RbVal nv = fx_op(cur, w->binary_operator, v);
    fx_cvar_set(c, name, nv);
    return nv;
  }
  case PM_CLASS_VARIABLE_OR_WRITE_NODE:
  case PM_CLASS_VARIABLE_AND_WRITE_NODE: {
    /* @@x ||= v reads an undefined @@x as nil, as CRuby does (defined?) */
    int is_or = PM_NODE_TYPE_P(n, PM_CLASS_VARIABLE_OR_WRITE_NODE);
    pm_constant_id_t id = is_or ? ((const pm_class_variable_or_write_node_t *)n)->name
                                : ((const pm_class_variable_and_write_node_t *)n)->name;
    const pm_node_t *value = is_or ? ((const pm_class_variable_or_write_node_t *)n)->value
                                   : ((const pm_class_variable_and_write_node_t *)n)->value;
    FxClass *c = fx_cvar_base(f);
    sp_sym name = fx_sym(id);
    FxConst *k = fx_cvar_find(c, name, NULL);
    if (!k && !is_or) fx_cvar_get(c, name);
    sp_RbVal cur = k ? k->value : sp_box_nil();
    if (sp_poly_truthy(cur) == is_or) return cur;
    sp_RbVal v = fx_eval(f, value);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    fx_cvar_set(c, name, v);
    return v;
  }
  case PM_INSTANCE_VARIABLE_WRITE_NODE: {
    const pm_instance_variable_write_node_t *w = (const pm_instance_variable_write_node_t *)n;
    sp_RbVal v = fx_eval(f, w->value);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    fx_ivar_set_c(f->self, fx_sym(w->name), v, &fx_side(n)->ivar);
    return v;
  }
  case PM_INSTANCE_VARIABLE_OPERATOR_WRITE_NODE: {
    const pm_instance_variable_operator_write_node_t *w = (const pm_instance_variable_operator_write_node_t *)n;
    sp_sym name = fx_sym(w->name);
    FxIvarCache *ic = &fx_side(n)->ivar;
    /* @x OP= v reads @x before v runs, as CRuby does */
    sp_RbVal cur = fx_ivar_get_c(f->self, name, ic);
    SP_GC_ROOT_RBVAL(cur);
    sp_RbVal v = fx_eval(f, w->value);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    sp_RbVal nv = fx_op(cur, w->binary_operator, v);
    fx_ivar_set_c(f->self, name, nv, ic);
    return nv;
  }
  case PM_INSTANCE_VARIABLE_OR_WRITE_NODE: {
    const pm_instance_variable_or_write_node_t *w = (const pm_instance_variable_or_write_node_t *)n;
    sp_sym name = fx_sym(w->name);
    FxIvarCache *ic = &fx_side(n)->ivar;
    sp_RbVal cur = fx_ivar_get_c(f->self, name, ic);
    if (sp_poly_truthy(cur)) return cur;
    sp_RbVal v = fx_eval(f, w->value);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    fx_ivar_set_c(f->self, name, v, ic);
    return v;
  }
  case PM_INSTANCE_VARIABLE_AND_WRITE_NODE: {
    const pm_instance_variable_and_write_node_t *w = (const pm_instance_variable_and_write_node_t *)n;
    sp_sym name = fx_sym(w->name);
    FxIvarCache *ic = &fx_side(n)->ivar;
    sp_RbVal cur = fx_ivar_get_c(f->self, name, ic);
    if (!sp_poly_truthy(cur)) return cur;
    sp_RbVal v = fx_eval(f, w->value);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    fx_ivar_set_c(f->self, name, v, ic);
    return v;
  }
  case PM_LOCAL_VARIABLE_OR_WRITE_NODE: {
    const pm_local_variable_or_write_node_t *w = (const pm_local_variable_or_write_node_t *)n;
    sp_RbVal cur = *fx_local_cached(f, n, w->name, w->depth, 0);
    if (sp_poly_truthy(cur)) return cur;
    sp_RbVal v = fx_eval(f, w->value);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    *fx_local_cached(f, n, w->name, w->depth, 1) = v;   /* after: the slots can move */
    return v;
  }
  case PM_LOCAL_VARIABLE_AND_WRITE_NODE: {
    const pm_local_variable_and_write_node_t *w = (const pm_local_variable_and_write_node_t *)n;
    sp_RbVal cur = *fx_local_cached(f, n, w->name, w->depth, 0);
    if (!sp_poly_truthy(cur)) return cur;
    sp_RbVal v = fx_eval(f, w->value);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    *fx_local_cached(f, n, w->name, w->depth, 1) = v;   /* after: the slots can move */
    return v;
  }
  case PM_BEGIN_NODE:
    return fx_begin(f, (const pm_begin_node_t *)n);
  case PM_RESCUE_MODIFIER_NODE:
    return fx_rescue_modifier(f, (const pm_rescue_modifier_node_t *)n);
  case PM_RETRY_NODE:
    L.ctl = FX_CTL_RETRY;
    L.ctl_val = sp_box_nil();
    return sp_box_nil();
  case PM_GLOBAL_VARIABLE_READ_NODE: {
    /* $!: the exception that a rescue handles; $~: the last match; an
       alias of either reads the same */
    sp_sym s = fx_sym(((const pm_global_variable_read_node_t *)n)->name);
    const FxConst *slot = fx_gvar_cached(n, s);
    if (slot) {
      if (SP_UNLIKELY(slot->value.v.p == fx_lp.key)) fx_load_path_touch();
      return slot->value;
    }
    const char *g = fx_gvar_canon(sp_sym_to_s(s));
    if (!strcmp(g, "$~")) return fx_re_last();
    if (strcmp(g, "$!")) return fx_gvar_eval(f, n);
    /* nil while a kill unwinds the thread (sp_errinfo) */
    void *e = sp_errinfo();
    return e ? fx_exc_box((sp_Exception *)e) : sp_box_nil();
  }
  case PM_GLOBAL_VARIABLE_WRITE_NODE:
  case PM_GLOBAL_VARIABLE_OPERATOR_WRITE_NODE:
  case PM_GLOBAL_VARIABLE_OR_WRITE_NODE:
  case PM_GLOBAL_VARIABLE_AND_WRITE_NODE:
    return fx_gvar_eval(f, n);
  case PM_REGULAR_EXPRESSION_NODE:
  case PM_INTERPOLATED_REGULAR_EXPRESSION_NODE:
    return fx_re_literal(f, n);
  /* a regexp literal as a condition: a match with $_ */
  case PM_MATCH_LAST_LINE_NODE:
  case PM_INTERPOLATED_MATCH_LAST_LINE_NODE: {
    sp_RbVal re = fx_re_literal(f, n);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    SP_GC_ROOT_RBVAL(re);
    sp_RbVal line = fx_gvar_get("$_");
    return fx_send(re, "=~", 1, &line);
  }
  case PM_FLIP_FLOP_NODE:
    return fx_flip_flop(f, (const pm_flip_flop_node_t *)n);
  case PM_SOURCE_ENCODING_NODE:
    return sp_encoding_find(sp_box_str_fresh(fx_source_of(n)->encoding->name));
  case PM_SOURCE_FILE_NODE: {
    const pm_string_t *s = &((const pm_source_file_node_t *)n)->filepath;
    if (fx_lit_frozen_p(n, PM_STRING_FLAGS_FROZEN))
      return fx_frozen_literal(pm_string_source(s), pm_string_length(s));
    return fx_new_string(pm_string_source(s), pm_string_length(s));
  }
  case PM_SOURCE_LINE_NODE:
    return sp_box_int(fx_line(n));
  case PM_MATCH_WRITE_NODE:
    return fx_re_match_write(f, (const pm_match_write_node_t *)n);
  case PM_NUMBERED_REFERENCE_READ_NODE:
    return fx_re_nth((int)((const pm_numbered_reference_read_node_t *)n)->number);
  case PM_BACK_REFERENCE_READ_NODE:
    return fx_re_backref(sp_sym_to_s(fx_sym(((const pm_back_reference_read_node_t *)n)->name)));
  case PM_PRE_EXECUTION_NODE:
    /* BEGIN { }: it ran before the first statement (fx_run_begin_blocks) */
    return sp_box_nil();
  case PM_POST_EXECUTION_NODE:
    return fx_end_block(f, n);
  default:
    fx_unsupported(n, "node");
  }
}

/* Keep frequent nodes out of the larger evaluator's stack frame. */
static sp_RbVal fx_eval(FxFrame *f, const pm_node_t *n) {
  switch (PM_NODE_TYPE(n)) {
  case PM_CALL_NODE:
    return fx_call(f, (const pm_call_node_t *)n);
  case PM_LOCAL_VARIABLE_READ_NODE: {
    const pm_local_variable_read_node_t *r = (const pm_local_variable_read_node_t *)n;
    return *fx_local_cached(f, n, r->name, r->depth, 0);
  }
  case PM_STATEMENTS_NODE:
    return fx_eval_stmts(f, (const pm_statements_node_t *)n);
  case PM_PARENTHESES_NODE: {
    const pm_node_t *b = ((const pm_parentheses_node_t *)n)->body;
    return b ? fx_eval(f, b) : sp_box_nil();
  }
  case PM_INTEGER_NODE:
    return fx_integer(&((const pm_integer_node_t *)n)->value);
  case PM_FLOAT_NODE:
    return sp_box_float(((const pm_float_node_t *)n)->value);
  case PM_SELF_NODE:
    return f->self;
  case PM_TRUE_NODE: return sp_box_bool(1);
  case PM_FALSE_NODE: return sp_box_bool(0);
  case PM_NIL_NODE: return sp_box_nil();
  case PM_INSTANCE_VARIABLE_READ_NODE:
    return fx_ivar_get_c(f->self, fx_sym(((const pm_instance_variable_read_node_t *)n)->name), &fx_side(n)->ivar);
  case PM_IF_NODE: {
    const pm_if_node_t *i = (const pm_if_node_t *)n;
    sp_RbVal c = fx_eval(f, i->predicate);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    if (sp_poly_truthy(c)) return fx_eval_stmts(f, i->statements);
    return i->subsequent ? fx_eval(f, i->subsequent) : sp_box_nil();
  }
  default:
    return fx_eval_slow(f, n);
  }
}
