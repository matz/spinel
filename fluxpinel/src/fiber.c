/* fiber.c -- Fiber, Thread, Enumerator.new and the thread primitives.

   The runtime runs a fiber body on a C stack of its own, and a green
   thread or a generator Enumerator is a fiber too. Fluxpinel gives each of
   them one body, fx_fiber_body, which calls a block of the program on
   that stack. The fiber carries the block in its user_data (a
   FxFiberData), so the collector keeps it.

   Each fiber that runs walker code has a frame stack of its own
   (FxFrameStack, walk.c): fx_fiber_body makes it, and fx_fs finds
   it again after a switch. Everything else that a switch must swap, the
   GC roots and the rescue handlers, the runtime swaps itself. */

#include "fluxpinel.h"

#define FX_IS(s) (!strcmp(name, (s)))

enum { FX_FIB_FIBER, FX_FIB_THREAD, FX_FIB_GEN, FX_FIB_TOENUM, FX_FIB_SLICE };
enum { FX_SLICE_BEFORE, FX_SLICE_AFTER, FX_SLICE_WHEN, FX_SLICE_CHUNK_WHILE };

typedef struct {
  FxProc *proc;        /* the block that the fiber runs; NULL for to_enum / pattern slice */
  sp_PolyArray *args;    /* a Thread: the arguments of Thread.new; to_enum: of the method */
  int kind;
  int mm_why;            /* a Fiber: the miss reason of the fiber that made it (FxFrameStack) */
  const FxClass *const_private_ref; /* a Fiber: private-constant scope captured at Fiber.new */
  sp_RbVal recv;         /* to_enum / slice: the receiver */
  const char *meth;
  int kw;                /* to_enum, Thread.new: the last of args is the keywords of the call */
  FxProc *size;          /* to_enum: the block of the call, which Enumerator#size calls */
  sp_RbVal self;         /* a Fiber: the instance of a subclass of Fiber that holds it, else nil */
  sp_RbVal pat;          /* slice_before / slice_after: pattern (===) when no block is given */
  unsigned char is_waiter; /* Process.detach waiter thread: exposes #pid from [:pid] */
  unsigned char slice_kind;
} FxFiberData;

static void fx_fiber_data_scan(void *p) {
  FxFiberData *d = (FxFiberData *)p;
  if (d->proc) sp_gc_mark(d->proc);
  if (d->args) sp_gc_mark(d->args);
  if (d->size) sp_gc_mark(d->size);
  sp_mark_rbval(d->recv);
  sp_mark_rbval(d->self);
  sp_mark_rbval(d->pat);
  if (d->meth) sp_mark_string(d->meth);
}

static sp_RbVal fx_toenum_step(void *ctx, int argc, sp_RbVal *argv);

typedef struct {
  FxFiberData *d;
  sp_PolyArray *cur;
  sp_RbVal prev;
  FxProc *out_proc;      /* boxed output block for direct caller-context iteration, else NULL */
  unsigned char direct;  /* 1 for direct caller-context iteration; 0 for generator fiber */
} FxSliceCtx;

static void fx_slice_ctx_scan(void *p) {
  FxSliceCtx *c = (FxSliceCtx *)p;
  if (c->d) sp_gc_mark(c->d);
  if (c->cur) sp_gc_mark(c->cur);
  sp_mark_rbval(c->prev);
  if (c->out_proc) sp_gc_mark(c->out_proc);
}

static void fx_slice_emit(FxSliceCtx *c, sp_RbVal chunk) {
  SP_GC_ROOT_RBVAL(chunk);
  if (c->direct) {
    if (c->out_proc) fx_y1(&c->out_proc->b, chunk);
  } else {
    FX_YIELD(sp_Fiber_yield(chunk));
  }
}

/* The Proc that a fiber runs, from the block of the call. A break in it
   has no call to end. */
static FxProc *fx_fiber_proc(const FxBlock *blk) {
  FxBlock b = *blk;
  if (b.node && !b.proc) b.site = NULL;
  return (FxProc *)fx_block_proc(&b).v.p;
}

static FxFiberData *fx_fiber_data(const FxBlock *blk, int kind) {
  FxProc *p = fx_fiber_proc(blk);
  SP_GC_ROOT(p);
  FxFiberData *d = (FxFiberData *)sp_gc_alloc(sizeof *d, NULL, fx_fiber_data_scan);
  d->proc = p;
  d->args = NULL;
  d->kind = kind;
  d->mm_why = L.fs ? fx_fs()->mm_why : FX_MISS_METHOD;
  d->const_private_ref = L.fs ? fx_fs()->const_private_ref : NULL;
  d->recv = sp_box_nil();
  d->meth = NULL;
  d->self = sp_box_nil();
  d->pat = sp_box_nil();
  d->is_waiter = 0;
  d->slice_kind = 0;
  return d;
}

static void fx_thread_set_waiter(sp_RbVal thr, sp_int pid) {
  sp_thread *t = (sp_thread *)thr.v.p;
  if (t->fiber && t->fiber->user_data) ((FxFiberData *)t->fiber->user_data)->is_waiter = 1;
  sp_Thread_tls_set(t, sp_sym_intern("pid"), sp_box_int(pid));
}

static int fx_is_waiter_thread(sp_RbVal r) {
  if (r.tag != SP_TAG_OBJ || r.cls_id != SP_BUILTIN_THREAD || !r.v.p) return 0;
  sp_thread *t = (sp_thread *)r.v.p;
  return t->fiber && t->fiber->user_data && ((FxFiberData *)t->fiber->user_data)->is_waiter;
}

/* Thread#backtrace and backtrace_locations: the frames of the thread, which
   stands still while this one runs; nil for a dead one. The arguments
   select levels as those of caller do, from 0. */
static sp_RbVal fx_thread_backtrace(sp_RbVal r, int locs, int argc, sp_RbVal *argv) {
  if (argc > 2) fx_arity_error(argc, 0, 2, 0);
  for (int i = 0; i < argc; i++)
    if (argv[i].tag == SP_TAG_INT && argv[i].v.i < 0)
      sp_raise_cls("ArgumentError", sp_sprintf("negative %s (%lld)", i ? "size" : "level", (long long)argv[i].v.i));
  sp_thread *t = (sp_thread *)r.v.p;
  if (!sp_poly_truthy(fx_send(r, "alive?", 0, NULL))) return sp_box_nil();
  const FxFrameStack *fs = NULL;
  if (t == sp_Thread_current()) fs = fx_fs();
  else if (t == sp_Thread_main()) fs = L.main_fs;
  else if (t->fiber && L.fstacks_cap) {
    int i = fx_fs_slot(t->fiber);
    if (L.fstacks[i].fiber) fs = L.fstacks[i].fs;
  }
  sp_RbVal all = !fs ? sp_box_poly_array(sp_PolyArray_new())
                 : locs ? fx_locations_build(fs, fs->depth, 0, -1)
                        : fx_box_poly_arr(sp_box_nullable_obj((void *)fx_bt_build(fs, fs->depth, 0), SP_BUILTIN_STR_ARRAY));
  if (argc == 0) return all;
  SP_GC_ROOT_RBVAL(all);
  sp_RbVal av[2] = { argv[0], argc == 2 ? argv[1] : sp_box_nil() };
  if (!fx_is_range(av[0]) && av[1].tag == SP_TAG_NIL) av[1] = sp_box_int(sp_poly_length(all));
  return fx_send(all, "[]", fx_is_range(av[0]) ? 1 : 2, av);
}

/* The value that resume, Fiber.yield and the like pass: nil, the one
   argument, or an Array of them. */
static sp_RbVal fx_fiber_pack(int argc, sp_RbVal *argv) {
  if (argc == 0) return sp_box_nil();
  if (argc == 1) return argv[0];
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
  return sp_box_poly_array(a);
}

/* The body of every fiber that Fluxpinel starts. */
static void fx_fiber_body(sp_Fiber *f) {
  SP_GC_SAVE();
  FxFiberData *d = (FxFiberData *)f->user_data;
  SP_GC_ROOT(d);
  /* a Thread runs on a green thread of its own, which takes the walker
     lock; a Fiber or a generator runs on the thread of its resume, which
     holds it */
  if (d->kind == FX_FIB_THREAD) fx_lock();
  FxFrameStack *fs = fx_fs_new(f);
  fx_fs_put(f, fs);
  L.fs = fs;
  /* a Fiber takes the miss reason of its maker; a generator, which CRuby makes at its first value, that of the
     fiber that asks for the value; a Thread starts with none */
  if (d->kind == FX_FIB_FIBER) {
    fs->mm_why = d->mm_why;
    fs->const_private_ref = d->const_private_ref;
  } else if (d->kind != FX_FIB_THREAD && f->resumer) {
    int i = fx_fs_slot(f->resumer);
    if (L.fstacks[i].fiber) fs->mm_why = L.fstacks[i].fs->mm_why;
  }
  /* the arguments of the block: Thread.new's, the yielder of a generator,
     or what the first resume passed */
  sp_PolyArray *args = sp_PolyArray_new();
  SP_GC_ROOT(args);
  if (d->kind == FX_FIB_THREAD) {
    for (sp_int i = 0; d->args && i < d->args->len; i++) sp_PolyArray_push(args, d->args->data[i]);
  } else if (d->kind == FX_FIB_GEN) {
    sp_PolyArray_push(args, sp_box_obj(f, SP_BUILTIN_YIELDER));
  } else if (d->kind == FX_FIB_TOENUM || d->kind == FX_FIB_SLICE) {
    /* to_enum reads d->args below; slice walks d->recv.each below */
  } else if (f->pass_argc > 1 && fx_is_array(f->resumed_value)) {
    for (sp_int i = 0; i < sp_poly_length(f->resumed_value); i++)
      sp_PolyArray_push(args, sp_poly_arr_get(f->resumed_value, i));
  } else if (f->pass_argc != 0) {
    sp_PolyArray_push(args, f->resumed_value);
  }
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  /* a raise that leaves the body ends its frames, so a Proc made in them
     does not read the stack of a dead fiber */
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    if (d->kind == FX_FIB_TOENUM) {
      FxBlock cb = { .cfn = fx_toenum_step, .ctx = f };
      for (sp_int i = 0; d->args && i < d->args->len; i++) sp_PolyArray_push(args, d->args->data[i]);
      /* the keywords of the to_enum call are the method's keywords: the
         binder of a method of the program takes the Hash L.kwhash names,
         and a builtin leaves it, so it is cleared after the call */
      if (d->kw) L.kwhash = args->data[args->len - 1].v.p;
      v = fx_send_b(d->recv, d->meth, (int)args->len, args->data, &cb);
      L.kwhash = NULL;
    } else if (d->kind == FX_FIB_SLICE) {
      FxSliceCtx *sc = (FxSliceCtx *)sp_gc_alloc(sizeof *sc, NULL, fx_slice_ctx_scan);
      SP_GC_ROOT(sc);
      sc->d = d;
      sc->cur = NULL;
      sc->prev = sp_box_nil();
      sc->out_proc = NULL;
      sc->direct = 0;
      FxBlock cb = { .cfn = fx_slice_step, .ctx = sc };
      fx_send_b(d->recv, "each", 0, NULL, &cb);
      if (L.ctl == FX_CTL_NONE && sc->cur) {
        sp_RbVal chunk = sp_box_poly_array(sc->cur);
        SP_GC_ROOT_RBVAL(chunk);
        sc->cur = NULL;
        fx_slice_emit(sc, chunk);
      }
      v = sp_box_nil();
    } else {
      if (d->kw) L.kwhash = args->data[args->len - 1].v.p;
      v = fx_yield(&d->proc->b, (int)args->len, args->data);
    }
    sp_exc_top--;
  } else {
    FX_TRY_LANDED(0);
    L.ctl = FX_CTL_NONE;
    FxCaught c = fx_caught();
    if (d->kind == FX_FIB_THREAD) fx_lock_set_depth(0);
    fx_reraise(c);
  }
  fs->depth = 0;
  FxCtl ctl = L.ctl;
  L.ctl = FX_CTL_NONE;
  if (d->kind == FX_FIB_THREAD) fx_lock_set_depth(0);
  if (ctl == FX_CTL_BREAK || ctl == FX_CTL_BREAK_BLOCK)
    sp_raise_cls("LocalJumpError", "break from proc-closure");
  if (ctl == FX_CTL_RETURN) sp_raise_cls("LocalJumpError", "unexpected return");
  sp_gc_wb(f);
  f->yielded_value = v;
}

/* ---- the scheduler ---- */

static int fx_sched_started;

static void fx_sched_start(void) {
  if (fx_sched_started) return;
  fx_sched_started = 1;
  /* A kernel that uses threads starts the scheduler in its init. A second
     sp_sched_init would chain the GC hook of the scheduler to itself
     through fx_mark_globals, and a collection would recurse forever. */
  if (sp_Thread_current()) return;
  sp_sched_init();
}

/* At the end of the program: the threads that still run finish first. */
static void fx_sched_end(void) {
#if defined(FX_KERNEL) && defined(SP_THREADS)
  fx_sig_end_begin();
#endif
  if (fx_sched_started) sp_sched_drain();
}

/* The exception object that Fiber#raise and Thread#raise inject: no
   argument, a message, a class with an optional message, or an object,
   plus an optional cause: keyword argument. */
static sp_Exception *fx_fiber_exc(int argc, sp_RbVal *argv) {
  int has_cause = 0;
  sp_RbVal cause = sp_box_nil();
  SP_GC_ROOT_RBVAL(cause);
  sp_RbVal rest = sp_box_nil();
  SP_GC_ROOT_RBVAL(rest);
  if (argc > 0 && argv[argc - 1].tag == SP_TAG_OBJ && argv[argc - 1].v.p == L.kwhash) {
    sp_PolyPolyHash *kw = sp_poly_as_poly_poly_hash(argv[argc - 1]);
    sp_RbVal key = sp_box_sym(sp_sym_intern("cause"));
    if (kw && sp_PolyPolyHash_has_key(kw, key)) {
      cause = sp_PolyPolyHash_get(kw, key);
      has_cause = 1;
      /* the other keywords are one Hash argument, as CRuby passes them */
      sp_PolyPolyHash *others = sp_PolyPolyHash_dup(kw);
      rest = sp_box_obj(others, SP_BUILTIN_POLY_POLY_HASH);
      sp_PolyPolyHash_delete(others, key);
      if (others->len == 0) argc--;
      else argv[argc - 1] = rest;
    }
    if (has_cause && argc == 0) sp_raise_cls("ArgumentError", "only cause is given with no arguments");
  }
  sp_RbVal e;
  if (argc > 3) fx_arity_error(argc, 0, 3, 0);
  if (argc == 0) {
    sp_RbVal m = fx_new_string((const uint8_t *)"unhandled exception", 19);
    SP_GC_ROOT_RBVAL(m);
    e = fx_send(fx_class_box(fx_builtin("RuntimeError")), "new", 1, &m);
  } else if (fx_is_string(argv[0])) {
    e = fx_send(fx_class_box(fx_builtin("RuntimeError")), "new", 1, argv);
  } else if (fx_is_exc(argv[0])) {
    e = argc > 1 ? fx_send(argv[0], "exception", 1, argv + 1) : argv[0];
  } else if (argv[0].tag == SP_TAG_CLASS && fx_class_value(argv[0]) && fx_is_exc_class(fx_class_value(argv[0]))) {
    e = fx_exc_of_class(argv[0], argc, argv);
  } else {
    fx_exc_from_object(argc, argv);
    e = argv[0];
  }
  /* NULL: a return or break out of new or exception goes on, with no raise */
  if (L.ctl != FX_CTL_NONE) return NULL;
  if (!fx_is_exc(e)) sp_raise_cls("TypeError", "exception object expected");
  SP_GC_ROOT_RBVAL(e);
  fx_exc_given_bt(e, argc, argv);
  if (L.ctl != FX_CTL_NONE) return NULL;
  void *cz = NULL;
  if (has_cause) {
    if (cause.tag != SP_TAG_NIL && !fx_is_exc(cause)) sp_raise_cls("TypeError", "exception object expected");
    cz = cause.tag == SP_TAG_NIL ? NULL : cause.v.p;
  }
  SP_GC_ROOT(cz);
  sp_Exception *ex = (sp_Exception *)e.v.p;
  SP_GC_ROOT(ex);
  return sp_exc_prepare_cause(ex->cls_name, sp_exc_message(ex), ex, has_cause, cz);
}

/* The block of C that to_enum's method yields to: each value goes to the
   Enumerator, as `y << v` does */
/* (several values are marked as one step's, for next_values) */
static sp_RbVal fx_toenum_step(void *ctx, int argc, sp_RbVal *argv) {
  (void)ctx;
  sp_RbVal v;
  if (argc < 2) v = fx_fiber_pack(argc, argv);
  else {
    sp_PolyArray *a = sp_PolyArray_new_pack();
    SP_GC_ROOT(a);
    for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
    v = sp_box_poly_array(a);
  }
  SP_GC_ROOT_RBVAL(v);
  sp_RbVal got;
  FX_YIELD(got = sp_Fiber_yield(v));
  return got;
}

/* Kernel#to_enum(meth = :each, *args, **kw) and enum_for: an Enumerator
   that runs the method of the receiver as a generator, each value it
   yields an item; its size is nil, and inspect names the call
   (#<Enumerator: [1, 2]:each_slice(2)>). The keywords of the call reach
   the method as keywords, and inspect writes them without braces
   (#<Enumerator: io:each_line(chomp: true)>); an empty set is no
   argument, as `**{}` passes none. Also the Enumerator of a builtin
   iterator with no block (IO#each_line, global.c). */
/* The method and receiver of r where it is an Enumerator of to_enum, else NULL */
static FxFiberData *fx_toenum_data(sp_RbVal r) {
  if (r.tag != SP_TAG_OBJ || r.cls_id != SP_BUILTIN_ENUMERATOR || !r.v.p) return NULL;
  const sp_Enumerator *e = (const sp_Enumerator *)r.v.p;
  if (e->gen != fx_fiber_body || !e->gen_cap) return NULL;
  FxFiberData *d = (FxFiberData *)e->gen_cap;
  return d->kind == FX_FIB_TOENUM ? d : NULL;
}

/* each with a block on an Enumerator of to_enum: the method of the
   receiver with that block, as Enumerator#each calls it. The answer of
   the method is the answer of the call (`a.to_enum.each { }` is a). */
static int fx_toenum_each(sp_RbVal r, const FxBlock *blk, sp_RbVal *out) {
  FxFiberData *d = fx_toenum_data(r);
  if (!d) return 0;
  SP_GC_ROOT(d);
  sp_PolyArray *args = sp_PolyArray_new();
  SP_GC_ROOT(args);
  for (sp_int i = 0; d->args && i < d->args->len; i++) sp_PolyArray_push(args, d->args->data[i]);
  if (d->kw) L.kwhash = args->data[args->len - 1].v.p;
  *out = fx_send_b(d->recv, d->meth, (int)args->len, args->data, blk);
  L.kwhash = NULL;
  return 1;
}

/* (on the heap: a method that binds &b keeps a Proc of this block, which may be called after the call has
   returned) */
typedef struct {
  FxProc *blk;   /* the block of with_index or with_object */
  sp_int idx;
  sp_RbVal memo;
  int with_memo;
} FxWithIndexCtx;

static void fx_with_index_scan(void *p) {
  sp_gc_mark(((FxWithIndexCtx *)p)->blk);
  sp_mark_rbval(((FxWithIndexCtx *)p)->memo);
}

static sp_RbVal fx_with_index_step(void *ctx, int argc, sp_RbVal *argv) {
  FxWithIndexCtx *wi = (FxWithIndexCtx *)ctx;
  SP_GC_ROOT(wi);
  sp_RbVal v = fx_fiber_pack(argc, argv);
  SP_GC_ROOT_RBVAL(v);
  return fx_y2(&wi->blk->b, v, wi->with_memo ? wi->memo : sp_box_int(wi->idx++));
}

/* each of the Enumerator r with a block that gives blk the values and the index, or the values and *memo */
static void fx_with_step(sp_RbVal r, sp_int from, const sp_RbVal *memo, const FxBlock *blk, sp_RbVal *out) {
  SP_GC_ROOT_RBVAL(r);
  sp_RbVal pv = fx_block_proc(blk);
  SP_GC_ROOT_RBVAL(pv);
  FxWithIndexCtx *wi = (FxWithIndexCtx *)sp_gc_alloc(sizeof *wi, NULL, fx_with_index_scan);
  SP_GC_ROOT(wi);
  wi->blk = (FxProc *)pv.v.p;
  wi->idx = from;
  wi->memo = memo ? *memo : sp_box_nil();
  wi->with_memo = memo != NULL;
  FxBlock wblk = { .cfn = fx_with_index_step, .ctx = wi };
  if (!fx_toenum_each(r, &wblk, out)) *out = fx_send_b(r, "each", 0, NULL, &wblk);
}

/* The slice data of r where it is an Enumerator of slice_before, slice_after,
   slice_when or chunk_while, else NULL */
static FxFiberData *fx_slice_data(sp_RbVal r) {
  if (r.tag != SP_TAG_OBJ || r.cls_id != SP_BUILTIN_ENUMERATOR || !r.v.p) return NULL;
  const sp_Enumerator *e = (const sp_Enumerator *)r.v.p;
  if (e->gen != fx_fiber_body || !e->gen_cap) return NULL;
  FxFiberData *d = (FxFiberData *)e->gen_cap;
  return d->kind == FX_FIB_SLICE ? d : NULL;
}

/* A 0-arg runtime re-enumerator (sp_enum_reenum or sp_enum_reenum_named)
   over another Enumerator, else NULL. */
static const sp_Enumerator *fx_reenum_data(sp_RbVal r) {
  if (r.tag != SP_TAG_OBJ || r.cls_id != SP_BUILTIN_ENUMERATOR || !r.v.p) return NULL;
  const sp_Enumerator *e = (const sp_Enumerator *)r.v.p;
  if (!e->gen || e->gen == fx_fiber_body || !e->has_src || !e->meth) return NULL;
  if (e->source.tag != SP_TAG_OBJ || e->source.cls_id != SP_BUILTIN_ENUMERATOR || !e->source.v.p) return NULL;
  if (!strcmp(e->meth, "each_with_object") || !strcmp(e->meth, "with_object") ||
      !strncmp(e->meth, "each_slice", 10) || !strncmp(e->meth, "each_cons", 9) ||
      !strncmp(e->meth, "cycle", 5) || !strncmp(e->meth, "with_index", 10))
    return NULL;
  return e;
}

/* Whether r is a slice Enumerator or a chain of Enumerators (to_enum or
   runtime re-enumerator) backed by one. */
static int fx_is_slice_enum(sp_RbVal r) {
  for (int depth = 0; depth < 64; depth++) {
    if (fx_slice_data(r)) return 1;
    const FxFiberData *td = fx_toenum_data(r);
    if (td) { r = td->recv; continue; }
    const sp_Enumerator *re = fx_reenum_data(r);
    if (re) { r = re->source; continue; }
    return 0;
  }
  return 0;
}

/* each with a block on a 0-arg runtime re-enumerator (map, select, to_enum,
   ...) over a slice-backed Enumerator: run the method in caller context. */
static int fx_reenum_each(sp_RbVal r, const FxBlock *blk, sp_RbVal *out) {
  const sp_Enumerator *e = fx_reenum_data(r);
  if (!e || !fx_is_slice_enum(e->source)) return 0;
  SP_GC_ROOT_RBVAL(r);
  *out = fx_send_b(e->source, e->meth, 0, NULL, blk);
  return 1;
}

/* Whether b (or a with_index wrapper around it) holds a stack-bound
   FxEnumWalk or FxFor pointer that becomes invalid once fx_slice_each returns. */
static int fx_block_ephemeral(const FxBlock *b) {
  while (b) {
    if (b->cfn == fx_enum_walk_step || b->cfn == fx_for_step) return 1;
    if (b->cfn == fx_with_index_step) { b = &((const FxWithIndexCtx *)b->ctx)->blk->b; continue; }
    return 0;
  }
  return 0;
}

/* each with a block on a slice Enumerator: run the predicate and yield each
   chunk in the caller context instead of the generator fiber so a non-local
   return in the predicate returns from the enclosing method, while break and
   early stops (first, take, find) halt d->recv.each lazily. The output block
   is boxed on the GC heap so a custom each(&b) can save and invoke &b after
   fx_slice_each returns. Hand-written because the slice predicate is a block
   of the interpreter (docs/guidelines/builtins.md). */
static int fx_slice_each(sp_RbVal r, const FxBlock *blk, sp_RbVal *out) {
  FxFiberData *d = fx_slice_data(r);
  if (!d) return 0;
  SP_GC_SAVE();
  SP_GC_ROOT(d);
  sp_RbVal pv = fx_block_proc(blk);
  SP_GC_ROOT_RBVAL(pv);
  FxSliceCtx *sc = (FxSliceCtx *)sp_gc_alloc(sizeof *sc, NULL, fx_slice_ctx_scan);
  SP_GC_ROOT(sc);
  sc->d = d;
  sc->cur = NULL;
  sc->prev = sp_box_nil();
  sc->out_proc = (FxProc *)pv.v.p;
  sc->direct = 1;
  FxBlock cb = { .cfn = fx_slice_step, .ctx = sc };
  if (fx_block_ephemeral(blk)) {
    const int depth = fx_fs()->depth;
    FX_TRY_PUSH();
    if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
      fx_send_b(d->recv, "each", 0, NULL, &cb);
      if (L.ctl == FX_CTL_NONE && sc->cur) {
        sp_RbVal chunk = sp_box_poly_array(sc->cur);
        SP_GC_ROOT_RBVAL(chunk);
        sc->cur = NULL;
        fx_slice_emit(sc, chunk);
      }
      sp_exc_top--;
    } else {
      FX_TRY_LANDED(depth);
      sc->out_proc = NULL;
      L.ctl = FX_CTL_NONE;
      if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
      fx_reraise(fx_caught());
    }
    sc->out_proc = NULL;
  } else {
    fx_send_b(d->recv, "each", 0, NULL, &cb);
    if (L.ctl == FX_CTL_NONE && sc->cur) {
      sp_RbVal chunk = sp_box_poly_array(sc->cur);
      SP_GC_ROOT_RBVAL(chunk);
      sc->cur = NULL;
      fx_slice_emit(sc, chunk);
    }
  }
  *out = sp_box_nil();
  return 1;
}

static sp_RbVal fx_slice_collect_step(void *ctx, int argc, sp_RbVal *argv) {
  sp_PolyArray *acc = (sp_PolyArray *)ctx;
  SP_GC_ROOT(acc);
  sp_RbVal v = fx_fiber_pack(argc, argv);
  sp_PolyArray_push(acc, v);
  return sp_box_nil();
}

static int fx_toenum_with_index(sp_RbVal r, sp_int from, const FxBlock *blk, sp_RbVal *out) {
  if (!fx_toenum_data(r) && !fx_is_slice_enum(r)) return 0;
  fx_with_step(r, from, NULL, blk, out);
  return 1;
}

/* Whether d calls a method of fx_blockless_name, directly or through a chain, on a receiver which
   fx_blockless takes: an each of the program is not passed by */
static int fx_toenum_blockless(const FxFiberData *d) {
  while (d && (!strcmp(d->meth, "with_index") || !strcmp(d->meth, "each_with_index") || !strcmp(d->meth, "with_object")))
    d = fx_toenum_data(d->recv);
  if (!d || !fx_blockless_name(d->meth) || fx_find_hook(d->recv, d->meth)) return 0;
  if (!strncmp(d->meth, "transform_", 10)) return fx_is_hash(d->recv);
  return (fx_is_array(d->recv) || fx_is_hash(d->recv) || fx_is_range(d->recv)) && !fx_find_hook(d->recv, "each");
}

/* with_object answers the object, and the method still reads what the block answers */
static int fx_toenum_with_object(sp_RbVal r, sp_RbVal memo, const FxBlock *blk, sp_RbVal *out) {
  if (r.tag != SP_TAG_OBJ || r.cls_id != SP_BUILTIN_ENUMERATOR || !r.v.p) return 0;
  SP_GC_ROOT_RBVAL(memo);
  fx_with_step(r, 0, &memo, blk, out);
  *out = memo;
  return 1;
}

typedef struct {
  sp_Enumerator *src;
  sp_int n;
  int cons;
} FxRegroupSize;

static void fx_regroup_size_scan(void *p) {
  FxRegroupSize *s = (FxRegroupSize *)p;
  if (s->src) sp_gc_mark(s->src);
}

static sp_int fx_recv_size_fn(void *cap, sp_int argc, sp_int *argv);
static sp_int fx_toenum_size_fn(void *cap, sp_int argc, sp_int *args) {
  (void)argc;
  (void)args;
  FxFiberData *d = (FxFiberData *)cap;
  SP_GC_ROOT(d);
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (sp_int i = 0; d->args && i < d->args->len; i++) sp_PolyArray_push(a, d->args->data[i]);
  if (d->kw) L.kwhash = a->data[a->len - 1].v.p;
  sp_RbVal r = fx_yield_x(&d->size->b, (int)a->len, a->data, 1);
  L.kwhash = NULL;
  sp_proc_ret_set(r);
  return 0;
}

static sp_RbVal fx_regroup_size_calc(sp_RbVal z, sp_int n, int cons) {
  SP_GC_ROOT_RBVAL(z);
  if (z.tag == SP_TAG_INT) {
    sp_int v = z.v.i;
    if (v <= 0) return sp_box_int(0);
    return sp_box_int(cons ? (v >= n ? v - n + 1 : 0) : (v / n + (v % n != 0)));
  }
  if (z.tag == SP_TAG_BIGINT) {
    sp_RbVal zero = sp_box_int(0), bn = sp_box_int(n);
    if (sp_poly_truthy(fx_send(z, "<=", 1, &zero))) return zero;
    if (cons) {
      if (!sp_poly_truthy(fx_send(z, ">=", 1, &bn))) return zero;
      sp_RbVal diff = fx_send(z, "-", 1, &bn);
      SP_GC_ROOT_RBVAL(diff);
      sp_RbVal one = sp_box_int(1);
      return fx_send(diff, "+", 1, &one);
    }
    sp_RbVal one = sp_box_int(1);
    sp_RbVal q = fx_send(z, "-", 1, &one);
    SP_GC_ROOT_RBVAL(q);
    q = fx_send(q, "/", 1, &bn);
    SP_GC_ROOT_RBVAL(q);
    return fx_send(q, "+", 1, &one);
  }
  if (z.tag == SP_TAG_FLT && isinf(z.v.f) && z.v.f > 0) return z;
  return sp_box_nil();
}

static sp_RbVal fx_cycle_size_calc(sp_RbVal z, int bounded, sp_int cn) {
  SP_GC_ROOT_RBVAL(z);
  int inf = z.tag == SP_TAG_FLT && isinf(z.v.f) && z.v.f > 0;
  if (z.tag != SP_TAG_INT && z.tag != SP_TAG_BIGINT && !inf) return sp_box_nil();
  sp_RbVal zero = sp_box_int(0);
  int z_le0 = (z.tag == SP_TAG_INT && z.v.i <= 0) ||
              (z.tag == SP_TAG_BIGINT && sp_poly_truthy(fx_send(z, "<=", 1, &zero)));
  if (z_le0) return zero;
  if (!bounded) return sp_box_float(HUGE_VAL);
  if (cn <= 0) return zero;
  if (inf) return z;
  sp_RbVal bn = sp_box_int(cn);
  return fx_send(z, "*", 1, &bn);
}

static sp_int fx_regroup_size_fn(void *cap, sp_int argc, sp_int *args) {
  (void)argc;
  (void)args;
  FxRegroupSize *s = (FxRegroupSize *)cap;
  SP_GC_ROOT(s);
  sp_RbVal z = sp_box_nil();
  if (!fx_toenum_size(sp_box_obj(s->src, SP_BUILTIN_ENUMERATOR), &z)) z = sp_Enumerator_size(s->src);
  if (L.ctl != FX_CTL_NONE) {
    sp_proc_ret_set(sp_box_nil());
    return 0;
  }
  sp_proc_ret_set(fx_regroup_size_calc(z, s->n, s->cons));
  return 0;
}

static int fx_is_size_proc(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ || v.cls_id != SP_BUILTIN_PROC || !v.v.p) return 0;
  const sp_Proc *p = (const sp_Proc *)v.v.p;
  return p->fn == (void *)fx_toenum_size_fn || p->fn == (void *)fx_regroup_size_fn || p->fn == (void *)fx_recv_size_fn;
}

/* Enumerator#size of an Enumerator carrying a Fluxpinel size proc (from
   to_enum with a size block, or derived via with_index / each_slice /
   each_cons). */
static int fx_toenum_size(sp_RbVal r, sp_RbVal *out) {
  if (r.tag != SP_TAG_OBJ || r.cls_id != SP_BUILTIN_ENUMERATOR || !r.v.p) return 0;
  const sp_Enumerator *e = (const sp_Enumerator *)r.v.p;
  if (!fx_is_size_proc(e->size)) return 0;
  (void)sp_proc_call((sp_Proc *)e->size.v.p, 0, NULL);
  *out = _sp_proc_poly_ret;
  return 1;
}

static void fx_regroup_size_attach(sp_Enumerator *res, sp_Enumerator *src, sp_int n, int cons) {
  if (!res || !src || !res->gen || !src->gen || res->size.tag != SP_TAG_NIL || src->size.tag == SP_TAG_NIL) return;
  if (src->size_nil && !fx_is_size_proc(src->size)) return;
  SP_GC_ROOT(res);
  SP_GC_ROOT(src);
  FxRegroupSize *s = (FxRegroupSize *)sp_gc_alloc(sizeof *s, NULL, fx_regroup_size_scan);
  s->src = src;
  s->n = n;
  s->cons = cons;
  SP_GC_ROOT(s);
  sp_RbVal sz = sp_box_proc(sp_proc_new((void *)fx_regroup_size_fn, s, sp_bm_cap_scan));
  sp_gc_wb(res);
  res->size = sz;
}

static sp_RbVal fx_to_enum_b(sp_RbVal recv, int argc, sp_RbVal *argv, const FxBlock *blk) {
  SP_GC_ROOT_RBVAL(recv);
  /* a String of the heap: the scan of d marks it */
  const char *meth = sp_sprintf("%s", argc ? fx_name_arg(argv[0]) : "each");
  SP_GC_ROOT_STR(meth);
  int kw = argc > 1 && fx_is_hash(argv[argc - 1]) && argv[argc - 1].v.p == L.kwhash;
  if (kw && sp_poly_length(argv[argc - 1]) == 0) { kw = 0; argc--; }
  FxFiberData *d = (FxFiberData *)sp_gc_alloc(sizeof *d, NULL, fx_fiber_data_scan);
  SP_GC_ROOT(d);
  d->proc = NULL;
  d->args = NULL;
  d->kind = FX_FIB_TOENUM;
  d->recv = recv;
  d->meth = meth;
  d->kw = kw;
  d->size = NULL;
  d->self = sp_box_nil();
  d->pat = sp_box_nil();
  d->is_waiter = 0;
  d->slice_kind = 0;
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (int i = 1; i < argc; i++) sp_PolyArray_push(a, argv[i]);
  FxProc *sz = blk ? fx_fiber_proc(blk) : NULL;
  SP_GC_ROOT(sz);
  sp_gc_wb(d);
  d->args = a;
  d->size = sz;
  sp_RbVal size = sp_box_nil();
  SP_GC_ROOT_RBVAL(size);
  if (sz) size = sp_box_proc(sp_proc_new((void *)fx_toenum_size_fn, d, sp_bm_cap_scan));
  sp_Enumerator *e = sp_Enumerator_new_gen(fx_fiber_body, d, size);
  SP_GC_ROOT(e);
  sp_enum_with_src(e, recv, meth);
  if (a->len > 0) {
    if (kw) sp_enum_set_insp(e, recv, d->meth, -a->len, sp_box_poly_array(a));
    else if (a->len == 1) sp_enum_set_insp(e, recv, d->meth, 1, a->data[0]);
    else sp_enum_set_insp(e, recv, d->meth, a->len, sp_box_poly_array(a));
  }
  e->yields_pair = SP_PAIR_PACKED;
  return sp_box_obj(e, SP_BUILTIN_ENUMERATOR);
}

static sp_RbVal fx_to_enum(sp_RbVal recv, int argc, sp_RbVal *argv) {
  return fx_to_enum_b(recv, argc, argv, NULL);
}

/* One element from recv.each for slice_before, slice_after, slice_when or
   chunk_while. Packs multiple yielded arguments and builds chunks in C so
   overridden Array#size, Array#empty? or Array#<< do not affect slicing. */
static sp_RbVal fx_slice_step(void *ctx, int argc, sp_RbVal *argv) {
  FxSliceCtx *c = (FxSliceCtx *)ctx;
  SP_GC_ROOT(c);
  sp_RbVal v = fx_fiber_pack(argc, argv);
  SP_GC_ROOT_RBVAL(v);
  FxFiberData *d = c->d;
  switch (d->slice_kind) {
  case FX_SLICE_BEFORE: {
    sp_RbVal hit = d->proc ? fx_yield(&d->proc->b, 1, &v) : fx_send(d->pat, "===", 1, &v);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    if (c->cur && sp_poly_truthy(hit)) {
      sp_RbVal chunk = sp_box_poly_array(c->cur);
      SP_GC_ROOT_RBVAL(chunk);
      sp_PolyArray *next = sp_PolyArray_new();
      SP_GC_ROOT(next);
      sp_PolyArray_push(next, v);
      sp_gc_wb(c);
      c->cur = next;
      fx_slice_emit(c, chunk);
    } else if (c->cur) {
      sp_PolyArray_push(c->cur, v);
    } else {
      sp_PolyArray *next = sp_PolyArray_new();
      SP_GC_ROOT(next);
      sp_PolyArray_push(next, v);
      sp_gc_wb(c);
      c->cur = next;
    }
    return sp_box_nil();
  }
  case FX_SLICE_AFTER: {
    if (!c->cur) {
      sp_PolyArray *next = sp_PolyArray_new();
      sp_gc_wb(c);
      c->cur = next;
    }
    sp_PolyArray_push(c->cur, v);
    sp_RbVal hit = d->proc ? fx_yield(&d->proc->b, 1, &v) : fx_send(d->pat, "===", 1, &v);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    if (sp_poly_truthy(hit)) {
      sp_RbVal chunk = sp_box_poly_array(c->cur);
      SP_GC_ROOT_RBVAL(chunk);
      c->cur = NULL;
      fx_slice_emit(c, chunk);
    }
    return sp_box_nil();
  }
  case FX_SLICE_WHEN:
  case FX_SLICE_CHUNK_WHILE: {
    if (!c->cur) {
      sp_PolyArray *next = sp_PolyArray_new();
      SP_GC_ROOT(next);
      sp_PolyArray_push(next, v);
      sp_gc_wb(c);
      c->cur = next;
      c->prev = v;
      return sp_box_nil();
    }
    sp_RbVal pair[2] = { c->prev, v };
    SP_GC_ROOT_RBVAL(pair[0]);
    SP_GC_ROOT_RBVAL(pair[1]);
    sp_RbVal hit = fx_yield(&d->proc->b, 2, pair);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    int cut = d->slice_kind == FX_SLICE_WHEN ? sp_poly_truthy(hit) : !sp_poly_truthy(hit);
    if (cut) {
      sp_RbVal chunk = sp_box_poly_array(c->cur);
      SP_GC_ROOT_RBVAL(chunk);
      sp_PolyArray *next = sp_PolyArray_new();
      SP_GC_ROOT(next);
      sp_PolyArray_push(next, v);
      sp_gc_wb(c);
      c->cur = next;
      c->prev = v;
      fx_slice_emit(c, chunk);
    } else {
      sp_PolyArray_push(c->cur, v);
      sp_gc_wb(c);
      c->prev = v;
    }
    return sp_box_nil();
  }
  }
  return sp_box_nil();
}

/* Lazy Enumerator for Enumerable#slice_before, slice_after, slice_when and
   chunk_while. Validates arguments eagerly and walks recv.each on demand. */
static int fx_slice_enum(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                         sp_RbVal *out) {
  int skind;
  if (!strcmp(name, "slice_before")) skind = FX_SLICE_BEFORE;
  else if (!strcmp(name, "slice_after")) skind = FX_SLICE_AFTER;
  else if (!strcmp(name, "slice_when")) skind = FX_SLICE_WHEN;
  else if (!strcmp(name, "chunk_while")) skind = FX_SLICE_CHUNK_WHILE;
  else return 0;
  if (skind == FX_SLICE_BEFORE) {
    if (blk) {
      if (argc != 0) sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0)", argc));
    } else if (argc != 1) {
      sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 1)", argc));
    }
  } else if (skind == FX_SLICE_AFTER) {
    if (blk) {
      if (argc != 0) sp_raise_cls("ArgumentError", "both pattern and block are given");
    } else if (argc != 1) {
      sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 1)", argc));
    }
  } else {
    if (argc != 0) sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0)", argc));
    if (!blk) sp_raise_cls("ArgumentError", "tried to create Proc object without a block");
  }
  SP_GC_ROOT_RBVAL(recv);
  sp_RbVal pat = !blk && argc == 1 ? argv[0] : sp_box_nil();
  SP_GC_ROOT_RBVAL(pat);
  FxProc *p = blk ? fx_fiber_proc(blk) : NULL;
  SP_GC_ROOT(p);
  FxFiberData *d = (FxFiberData *)sp_gc_alloc(sizeof *d, NULL, fx_fiber_data_scan);
  SP_GC_ROOT(d);
  d->proc = p;
  d->args = NULL;
  d->kind = FX_FIB_SLICE;
  d->mm_why = L.fs ? fx_fs()->mm_why : FX_MISS_METHOD;
  d->recv = recv;
  d->meth = NULL;
  d->kw = 0;
  d->size = NULL;
  d->self = sp_box_nil();
  d->pat = pat;
  d->is_waiter = 0;
  d->slice_kind = (unsigned char)skind;
  *out = sp_box_obj(sp_Enumerator_new_gen(fx_fiber_body, d, sp_box_nil()), SP_BUILTIN_ENUMERATOR);
  return 1;
}

/* Enumerator#size of a blockless call: the size of the receiver, adjusted for
   each_slice, each_cons and cycle */
static sp_int fx_recv_size_fn(void *cap, sp_int argc, sp_int *argv) {
  (void)argc; (void)argv;
  const FxFiberData *d = (const FxFiberData *)cap;
  SP_GC_ROOT(d);
  int is_cycle = !strcmp(d->meth, "cycle");
  int cyc_bounded = 0;
  sp_int cyc_n = 0;
  if (is_cycle && d->args && d->args->len == 1 && d->args->data[0].tag != SP_TAG_NIL) {
    cyc_bounded = 1;
    cyc_n = sp_poly_arg_int_chk(d->args->data[0]);
  }
  sp_RbVal r = d->recv, n;
  if (fx_is_range(r)) {
    const sp_Range *g = (const sp_Range *)r.v.p;
    if (g->nobeg) sp_raise_cls("TypeError", "can't iterate from NilClass");
    if (g->noend || (g->fe && g->fend == HUGE_VAL)) n = sp_box_float(HUGE_VAL);
    else {
      sp_int c = g->last - g->first + (g->excl ? 0 : 1);
      n = sp_box_int(c > 0 ? c : 0);
    }
  } else if (fx_is_hash(r) && !strncmp(d->meth, "transform_", 10)) n = sp_box_int(sp_poly_length(r));
  else n = fx_send(r, "size", 0, NULL);
  SP_GC_ROOT_RBVAL(n);
  if (!strcmp(d->meth, "each_slice") || !strcmp(d->meth, "each_cons")) {
    if (d->args && d->args->len == 1 && d->args->data[0].tag == SP_TAG_INT)
      n = fx_regroup_size_calc(n, d->args->data[0].v.i, !strcmp(d->meth, "each_cons"));
  } else if (is_cycle) {
    n = fx_cycle_size_calc(n, cyc_bounded, cyc_n);
  }
  sp_proc_ret_set(n);
  return 0;
}

static void fx_recv_size_attach(sp_Enumerator *e) {
  SP_GC_ROOT(e);
  sp_RbVal size = sp_box_proc(sp_proc_new((void *)fx_recv_size_fn, e->gen_cap, sp_bm_cap_scan));
  sp_gc_wb(e);
  e->size = size;
}

static sp_int fx_loop_size_fn(void *cap, sp_int argc, sp_int *argv) {
  (void)cap; (void)argc; (void)argv;
  sp_proc_ret_set(sp_box_float(HUGE_VAL));
  return 0;
}

/* loop with no block: the Enumerator of enum_for(:loop), of size Infinity */
static sp_RbVal fx_loop_enum(sp_RbVal recv) {
  SP_GC_ROOT_RBVAL(recv);
  sp_RbVal sym = sp_box_sym(sp_sym_intern("loop"));
  sp_RbVal e = fx_to_enum(recv, 1, &sym);
  SP_GC_ROOT_RBVAL(e);
  sp_Enumerator *en = (sp_Enumerator *)e.v.p;
  sp_RbVal size = sp_box_proc(sp_proc_new((void *)fx_loop_size_fn, en->gen_cap, sp_bm_cap_scan));
  sp_gc_wb(en);
  en->size = size;
  return e;
}

/* recv.enum_for(:each_with_object, memo), which inspects memo when it is inspected and not before */
static sp_RbVal fx_to_enum_memo(sp_RbVal recv, sp_RbVal memo, int sized) {
  SP_GC_ROOT_RBVAL(recv);
  SP_GC_ROOT_RBVAL(memo);
  sp_RbVal meth = sp_box_sym(sp_sym_intern("each_with_object"));
  sp_RbVal e = fx_to_enum(recv, 1, &meth);
  SP_GC_ROOT_RBVAL(e);
  sp_Enumerator *en = (sp_Enumerator *)e.v.p;
  sp_PolyArray_push(((FxFiberData *)en->gen_cap)->args, memo);
  sp_enum_set_insp(en, recv, SPL("each_with_object"), 1, memo);
  if (sized) fx_recv_size_attach(en);
  return e;
}

/* Whether d calls each_with_object or a method of fx_blockless_name, directly or through a chain */
static int fx_toenum_chained(const FxFiberData *d) {
  if (fx_toenum_blockless(d)) return 1;
  while (d && (!strcmp(d->meth, "with_index") || !strcmp(d->meth, "each_with_index"))) d = fx_toenum_data(d->recv);
  return d && !strcmp(d->meth, "each_with_object");
}

/* with_index, each_with_index and with_object with no block on such an Enumerator: an Enumerator of that
   call, so that a block given to it later reaches the method as CRuby's does. with_object is taken only
   over a method which reads what the block answers */
static int fx_toenum_chain(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (!strcmp(name, "with_index") ? argc > 1 || (argc == 1 && argv[0].tag != SP_TAG_INT)
      : !strcmp(name, "with_object") ? argc != 1
      : strcmp(name, "each_with_index") || argc)
    return 0;
  int slice = fx_is_slice_enum(r);
  if (!slice) {
    const FxFiberData *d = fx_toenum_data(r);
    if (!fx_toenum_chained(d)) return 0;
    if (argc && !strcmp(name, "with_object")) {
      while (d && strcmp(d->meth, "each_with_object")) d = fx_toenum_data(d->recv);
      if (d) return 0;
    }
  }
  SP_GC_ROOT_RBVAL(r);
  sp_RbVal args[2] = { sp_box_sym(sp_sym_intern(name)), argc ? argv[0] : sp_box_nil() };
  SP_GC_ROOT_RBVAL(args[1]);
  *out = fx_to_enum(r, argc + 1, args);
  if (!slice) fx_recv_size_attach((sp_Enumerator *)out->v.p);
  return 1;
}

/* ---- the class methods ---- */

static sp_RbVal fx_interrupt_body(void *ctx) {
  sp_RbVal arg = sp_box_nil();
  return fx_yield((const FxBlock *)ctx, 1, &arg);
}

static sp_RbVal fx_handle_interrupt(sp_RbVal mask, const FxBlock *blk) {
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(mask);
  if (!(mask.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(mask.cls_id))) {
    sp_PolyPolyHash *h = fx_hash_arg(mask);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    if (h) mask = fx_hash_box(h);
  }
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    sp_RbVal result = sp_Thread_handle_interrupt(mask, fx_interrupt_body, (void *)blk);
    sp_exc_top--;
    return result;
  }
  FX_TRY_LANDED(depth);
  /* An interrupt at the end of the block can replace a break or return. */
  L.ctl = FX_CTL_NONE;
  if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
  fx_reraise(fx_caught());
}

/* The Thread of a program: the instance of a subclass of Thread that holds t, else t. */
static sp_RbVal fx_thread_box(sp_thread *t) {
  const FxFiberData *d = t && t->fiber && t->fiber->body == fx_fiber_body ? (const FxFiberData *)t->fiber->user_data : NULL;
  return d && d->self.tag != SP_TAG_NIL ? d->self : sp_box_obj(t, SP_BUILTIN_THREAD);
}

static int fx_fiber_class(FxClass *k, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                            sp_RbVal *out) {
  if (k->cls_id >= 0) return 0;
  const char *cn = k->name;
  if (!strcmp(cn, "Fiber")) {
    if (FX_IS("new")) {
      /* storage: and blocking:, which the runtime checks before the block */
      sp_RbVal kw = argc > 0 && fx_is_hash(argv[argc - 1]) && argv[argc - 1].v.p == L.kwhash ? argv[argc - 1] : sp_box_nil();
      SP_GC_ROOT_RBVAL(kw);
      if (kw.tag != SP_TAG_NIL && argc > 1) fx_arity_error(argc - 1, 0, 0, 0);
      sp_Fiber_init_opts(NULL, kw);
      if (!blk) sp_raise_cls("ArgumentError", "tried to create Proc object without a block");
      FxFiberData *d = fx_fiber_data(blk, FX_FIB_FIBER);
      SP_GC_ROOT(d);
      sp_Fiber *f = sp_Fiber_new(fx_fiber_body);
      sp_gc_wb(f);
      f->user_data = d;
      *out = sp_box_obj(f, SP_BUILTIN_FIBER);
      sp_Fiber_init_opts(f, kw);
      return 1;
    }
    if (FX_IS("yield")) { FX_YIELD(*out = sp_Fiber_yield(fx_fiber_pack(argc, argv))); return 1; }
    if (FX_IS("current") && argc == 0) {
      const FxFiberData *d = sp_fiber_current->body == fx_fiber_body ? (const FxFiberData *)sp_fiber_current->user_data : NULL;
      *out = d && d->self.tag != SP_TAG_NIL ? d->self : sp_box_obj(sp_fiber_current, SP_BUILTIN_FIBER);
      return 1;
    }
    if (FX_IS("[]") && argc == 1 && argv[0].tag == SP_TAG_SYM) {
      *out = sp_Fiber_storage_get(sp_fiber_current, (sp_sym)argv[0].v.i);
      return 1;
    }
    if (FX_IS("[]=") && argc == 2 && argv[0].tag == SP_TAG_SYM) {
      sp_Fiber_storage_set(sp_fiber_current, (sp_sym)argv[0].v.i, argv[1]);
      *out = argv[1];
      return 1;
    }
    return 0;
  }
  if (!strcmp(cn, "Thread") && FX_IS("each_caller_location"))
    return fx_each_caller_location(argc, argv, blk, out);
  /* the main thread exists once the scheduler runs */
  if (!strncmp(cn, "Thread", 6)) fx_sched_start();
  if (!strcmp(cn, "Thread")) {
    if (FX_IS("handle_interrupt")) {
      if (argc != 1) fx_arity_error(argc, 1, 0, 0);
      if (!blk) sp_raise_cls("ArgumentError", "block is needed.");
      *out = fx_handle_interrupt(argv[0], blk);
      return 1;
    }
    if (FX_IS("pending_interrupt?")) {
      if (argc > 1) {
        if (sp_Thread_pending_interrupt_p(0, sp_box_nil())) fx_arity_error(argc, 0, 1, 0);
        *out = sp_box_bool(0);
      } else {
        *out = sp_box_bool(sp_Thread_pending_interrupt_p(argc, argc ? argv[0] : sp_box_nil()));
      }
      return 1;
    }
    if (FX_IS("new") || FX_IS("start") || FX_IS("fork")) {
      if (!blk) sp_raise_cls("ThreadError", "must be called with a block");
      FxFiberData *d = fx_fiber_data(blk, FX_FIB_THREAD);
      SP_GC_ROOT(d);
      sp_PolyArray *a = sp_PolyArray_new();
      sp_gc_wb(d);
      d->args = a;
      for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
      d->kw = argc > 0 && argv[argc - 1].tag == SP_TAG_OBJ && argv[argc - 1].v.p == L.kwhash;
      sp_Fiber *f = sp_Fiber_new(fx_fiber_body);
      SP_GC_ROOT(f);
      sp_gc_wb(f);
      f->user_data = d;
#ifndef FX_KERNEL
      /* The runtime reads SPINEL_WORKERS at the first spawn. The walker
         runs all the Ruby code of a standalone program, one thread at a
         time under the walker lock, so more OS threads would not run in
         parallel: Fluxpinel asks for one, whatever the program wrote to
         ENV, and main then runs every thread. The host build keeps the
         workers of the kernel. */
      setenv("SPINEL_WORKERS", "1", 1);
      /* SIGINT and SIGTERM with no trap go on to the main thread (walk.c) */
#ifdef SP_THREADS
      fx_sig_defaults_threaded();
#endif
#endif
      *out = sp_box_obj(sp_Thread_spawn_fiber(f, sp_box_nil()), SP_BUILTIN_THREAD);
      return 1;
    }
    if (FX_IS("current") && argc == 0) { *out = fx_thread_box(sp_Thread_current()); return 1; }
    if (FX_IS("main") && argc == 0) { *out = sp_box_obj(sp_Thread_main(), SP_BUILTIN_THREAD); return 1; }
    /* Thread.exit and Thread.kill use Thread#kill. A Fiber has its own
       kill method, but Thread.kill accepts only a Thread. */
    if (FX_IS("exit")) {
      if (argc != 0) fx_arity_error(argc, 0, 0, 0);
      *out = sp_poly_thread_kill(sp_box_obj(sp_Thread_current(), SP_BUILTIN_THREAD));
      return 1;
    }
    if (FX_IS("kill")) {
      if (argc != 1) fx_arity_error(argc, 1, 0, 0);
      sp_RbVal t = argv[0];
      if (fx_is_fx_object(t) && fx_queue_kind(fx_class_of(t)) == 9) {
        *out = fx_send(t, "kill", 0, NULL);
        return 1;
      }
      if (t.tag != SP_TAG_OBJ || t.cls_id != SP_BUILTIN_THREAD || !t.v.p)
        sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected VM/thread)",
                                             t.tag == SP_TAG_OBJ && t.cls_id == SP_BUILTIN_FIBER ? "fiber" : fx_conv_name(t)));
      *out = sp_poly_thread_kill(t);
      return 1;
    }
    if (FX_IS("stop") && argc == 0) { FX_UNLOCKED(sp_Thread_stop()); *out = sp_box_nil(); return 1; }
    if (FX_IS("pass") && argc == 0) { FX_UNLOCKED(sp_Thread_pass()); *out = sp_box_nil(); return 1; }
    if (FX_IS("list") && argc == 0) {
      sp_PolyArray *a = sp_PolyArray_new();
      SP_GC_ROOT(a);
      for (sp_int i = 0; i < sp_Thread_list_count(); i++)
        sp_PolyArray_push(a, fx_thread_box(sp_Thread_list_at(i)));
      *out = sp_box_poly_array(a);
      return 1;
    }
    if (FX_IS("report_on_exception=") && argc == 1) {
      *out = sp_box_bool(sp_Thread_set_report_default(sp_poly_truthy(argv[0])));
      return 1;
    }
    if (FX_IS("report_on_exception") && argc == 0) {
      *out = sp_box_bool(sp_Thread_get_report_default());
      return 1;
    }
    if (FX_IS("abort_on_exception=") && argc == 1) {
      *out = sp_box_bool(sp_Thread_set_abort_default(sp_poly_truthy(argv[0])));
      return 1;
    }
    if (FX_IS("abort_on_exception") && argc == 0) {
      *out = sp_box_bool(sp_Thread_get_abort_default());
      return 1;
    }
    return 0;
  }
  if ((!strcmp(cn, "Thread::Queue") || !strcmp(cn, "Thread::SizedQueue")) && FX_IS("new")) {
    if (cn[8] == 'S') {
      if (argc != 1) fx_arity_error(argc, 1, 0, 0);
      *out = sp_box_obj(sp_SizedQueue_new(sp_poly_arg_int_chk(argv[0])), SP_BUILTIN_QUEUE);
      return 1;
    }
    if (argc > 1) fx_arity_error(argc, 0, 1, 0);
    if (argc == 1 && argv[0].tag == SP_TAG_NIL) argc = 0;
    /* the items: an Array, or what the to_a of another object answers */
    sp_RbVal items = argc == 1 ? argv[0] : sp_box_nil();
    SP_GC_ROOT_RBVAL(items);
    if (argc == 1 && !fx_is_array(items)) {
      if (!fx_check_funcall(items, "to_a", 0, NULL, &items) &&
          sp_poly_truthy(fx_respond_to(items, sp_box_sym(sp_sym_intern("to_a")), sp_box_bool(1))))
        items = fx_send(items, "to_a", 0, NULL);
      if (!fx_is_array(items))
        sp_raise_cls("TypeError", sp_sprintf("can't convert %s into Array", fx_class_of(argv[0])->name));
    }
    sp_queue *q = sp_Queue_new();
    SP_GC_ROOT(q);
    if (argc == 1)
      for (sp_int i = 0; i < sp_poly_length(items); i++) sp_Queue_push(q, sp_poly_arr_get(items, i));
    *out = sp_box_obj(q, SP_BUILTIN_QUEUE);
    return 1;
  }
  if (!strcmp(cn, "Thread::Mutex") && FX_IS("new")) {
    if (argc) fx_arity_error(argc, 0, 0, 0);
    *out = sp_box_obj(sp_Mutex_new(), SP_BUILTIN_MUTEX);
    return 1;
  }
  /* Monitor: a Mutex of the runtime that its owner takes again
     (sp_Monitor_new); the runtime names its class "Monitor" */
  if (!strcmp(cn, "Monitor") && FX_IS("new") && argc == 0) {
    *out = sp_box_obj(sp_Monitor_new(), SP_BUILTIN_MUTEX);
    return 1;
  }
  if (!strcmp(cn, "Thread::ConditionVariable") && FX_IS("new") && argc == 0) {
    *out = sp_box_obj(sp_CondVar_new(), SP_BUILTIN_CONDVAR);
    return 1;
  }
  if (!strcmp(cn, "Enumerator") && FX_IS("new")) {
    if (!blk) sp_raise_cls("ArgumentError", "tried to create Proc object without a block");
    if (argc > 1) fx_arity_error(argc, 0, 1, 0);
    FxFiberData *d = fx_fiber_data(blk, FX_FIB_GEN);
    SP_GC_ROOT(d);
    *out = sp_box_obj(sp_Enumerator_new_gen(fx_fiber_body, d, argc ? argv[0] : sp_box_nil()), SP_BUILTIN_ENUMERATOR);
    return 1;
  }
  return 0;
}

/* a thread made as the runtime makes it, for the waiter of Process.detach:
   a Thread.new that the program redefines is not called */
static sp_RbVal fx_thread_spawn(const FxBlock *blk) {
  sp_RbVal out = sp_box_nil();
  fx_fiber_class(fx_builtin("Thread"), "new", 0, NULL, blk, &out);
  return out;
}

/* ---- an instance of a subclass of a class of the runtime ---- */

/* The kind of the class: 2 for a subclass of Thread::Queue, 3 for one of
   Thread::SizedQueue, 4 for Fiber, 5 for Monitor, 6 for OpenStruct, 7 for
   Enumerator, 8 for Thread::Mutex, 9 for Thread, else 1. The instance is an object of the program that holds an
   instance of the runtime class in a slot named "queue" (no @, so
   instance_variables and inspect skip it), and the methods of that class run
   on it. */
static int fx_queue_kind(FxClass *k) {
  if (k->qkind) return k->qkind;
  int kind = 1, ruby = 0;
  for (const FxClass *s = k; s; s = s->super) {
    /* Lazy and Chain are Enumerator subclasses that Fluxpinel writes in Ruby */
    if (!strcmp(s->name, "Enumerator::Lazy") || !strcmp(s->name, "Enumerator::Chain")) ruby = 1;
    if (s == k || kind != 1 || s->cls_id >= FX_CLS_BASE) continue;
    if (!strcmp(s->name, "Thread::Queue")) kind = 2;
    else if (!strcmp(s->name, "Thread::SizedQueue")) kind = 3;
    else if (!strcmp(s->name, "Fiber")) kind = 4;
    else if (!strcmp(s->name, "Monitor")) kind = 5;
    else if (!strcmp(s->name, "OpenStruct")) kind = 6;
    else if (!strcmp(s->name, "Enumerator")) kind = 7;
    else if (!strcmp(s->name, "Thread::Mutex")) kind = 8;
    else if (!strcmp(s->name, "Thread")) kind = 9;
  }
  return k->qkind = ruby ? 1 : kind;
}

static sp_RbVal fx_queue_inner(sp_RbVal self) {
  sp_sym slot = sp_sym_intern("queue");
  if (!fx_ivar_defined(self, slot)) {
    /* (an initialize with no super, or an allocate) */
    const int kind = fx_queue_kind(fx_class_of(self));
    if (kind == 9)
      sp_raise_cls("ThreadError", sp_sprintf("uninitialized thread - check '%s#initialize'", fx_class_of(self)->name));
    if (kind == 4) sp_raise_cls("FiberError", "uninitialized fiber");
    if (kind == 7) sp_raise_cls("ArgumentError", "uninitialized enumerator");
    if (kind == 2 || kind == 3) sp_raise_cls("TypeError", sp_sprintf("%s not initialized", sp_poly_inspect(self)));
    fx_queue_init(self, 0, NULL, NULL);
  }
  return fx_ivar_get(self, slot);
}

/* The instance an OpenStruct or an Enumerator subclass's object holds, else nil */
static sp_RbVal fx_native_held(sp_RbVal v) {
  if (!fx_is_fx_object(v) || fx_queue_kind(fx_class_of(v)) < 6 || fx_queue_kind(fx_class_of(v)) > 7) return sp_box_nil();
  if (fx_queue_kind(fx_class_of(v)) == 7 && !fx_ivar_defined(v, sp_sym_intern("queue"))) return sp_box_nil();
  return fx_queue_inner(v);
}
/* a dup or clone has its own held instance, frozen where the clone is */
static void fx_native_copy(sp_RbVal cp) {
  SP_GC_ROOT_RBVAL(cp);
  sp_RbVal in = fx_native_held(cp);
  if (in.tag == SP_TAG_NIL) return;
  SP_GC_ROOT_RBVAL(in);
  fx_ivar_set(cp, sp_sym_intern("queue"), fx_send(in, "dup", 0, NULL));
}
static void fx_native_freeze(sp_RbVal v) {
  sp_RbVal in = fx_native_held(v), tmp = sp_box_nil();
  if (in.tag != SP_TAG_NIL) fx_builtin_call_0(in, "freeze", 0, NULL, NULL, &tmp);
}
/* Enumerable's methods, which run the object's own each where its class has one */
static int fx_enum_name(const char *name) {
  static const char *const names[] = {
    "all?", "any?", "chain", "chunk", "chunk_while", "collect", "collect_concat", "compact", "count", "cycle",
    "detect", "drop", "drop_while", "each_cons", "each_entry", "each_slice", "each_with_index", "each_with_object",
    "entries", "filter", "filter_map", "find", "find_all", "find_index", "first", "flat_map", "grep", "grep_v",
    "group_by", "include?", "inject", "lazy", "map", "max", "max_by", "member?", "min", "min_by", "minmax",
    "minmax_by", "none?", "one?", "partition", "reduce", "reject", "reverse_each", "select", "slice_after",
    "slice_before", "slice_when", "sort", "sort_by", "sum", "take", "take_while", "tally", "to_a", "to_h",
    "to_set", "uniq", "zip", NULL };
  for (int i = 0; names[i]; i++)
    if (!strcmp(name, names[i])) return 1;
  return 0;
}

/* The initialize of the runtime class (Thread::Queue takes an Array of the
   items, Thread::SizedQueue the limit, Fiber the block): the instance that
   the object holds. */
static void fx_queue_init(sp_RbVal self, int argc, sp_RbVal *argv, const FxBlock *blk) {
  SP_GC_ROOT_RBVAL(self);
  int kind = fx_queue_kind(fx_class_of(self));
  if (kind == 4) {
    sp_RbVal in = sp_box_nil();
    SP_GC_ROOT_RBVAL(in);
    fx_fiber_class(fx_builtin("Fiber"), "new", argc, argv, blk, &in);
    FxFiberData *d = (FxFiberData *)((sp_Fiber *)in.v.p)->user_data;
    sp_gc_wb(d);
    d->self = self;
    fx_ivar_set(self, sp_sym_intern("queue"), in);
    return;
  }
  if (kind == 9) {
    if (fx_ivar_defined(self, sp_sym_intern("queue"))) sp_raise_cls("ThreadError", "already initialized thread");
    sp_RbVal in = sp_box_nil();
    SP_GC_ROOT_RBVAL(in);
    fx_fiber_class(fx_builtin("Thread"), "new", argc, argv, blk, &in);
    /* (the thread does not run before this one gives up the walker lock) */
    FxFiberData *d = (FxFiberData *)((sp_thread *)in.v.p)->fiber->user_data;
    sp_gc_wb(d);
    d->self = self;
    fx_ivar_set(self, sp_sym_intern("queue"), in);
    return;
  }
  /* (a program's method_missing comes ahead of OpenStruct's own, which the held instance would not give way to) */
  if (kind == 6) {
    FxClass *lk = fx_lookup_class(self);
    if (fx_find_method(lk, sp_sym_intern("method_missing")) || fx_find_method(lk, sp_sym_intern("respond_to_missing?")))
      fx_gap("instance of a subclass of OpenStruct with method_missing");
  }
  if (kind == 3 && argc == 0) sp_raise_cls("ArgumentError", "wrong number of arguments (given 0, expected 1)");
  static const char *const cls[] = { "", "", "Thread::Queue", "Thread::SizedQueue", "", "Monitor", "OpenStruct", "Enumerator",
                                    "Thread::Mutex" };
  sp_RbVal in = fx_send_b(fx_class_box(fx_builtin(cls[kind])), "new", argc, argv, blk);
  SP_GC_ROOT_RBVAL(in);
  fx_ivar_set(self, sp_sym_intern("queue"), in);
}

/* The methods that stay on the object of the program: those of Object and
   Kernel, which the held instance would answer about itself. */
static int fx_native_own(const char *name) {
  static const char *const own[] = {
    "class", "is_a?", "kind_of?", "instance_of?", "send", "__send__", "public_send", "object_id", "__id__",
    "instance_variable_get", "instance_variable_set", "instance_variables", "instance_variable_defined?",
    "remove_instance_variable", "nil?", "frozen?", "freeze", "dup", "clone", "tap", "then", "yield_self", "method",
    "methods", "public_methods", "singleton_methods", "singleton_class", "extend", "instance_eval", "instance_exec",
    "equal?", "!", "!=", "itself", "display", "define_singleton_method", "public_method", "singleton_method", "=~",
    "===", "to_enum", "enum_for", NULL };
  for (int i = 0; own[i]; i++)
    if (!strcmp(name, own[i])) return 1;
  return 0;
}

/* Whether the class of the kind answers the method with the held instance. */
static int fx_native_hit(int kind, const char *name) {
  static const char *const queue[] = { "push", "<<", "enq", "pop", "shift", "deq", "close", "closed?", "empty?",
                                       "size", "length", "num_waiting", "clear", "max", "max=", NULL };
  static const char *const monitor[] = { "enter", "exit", "try_enter", "mon_enter", "mon_exit", "mon_try_enter",
                                         "try_mon_enter", "synchronize", "mon_synchronize", "new_cond",
                                         "mon_locked?", "mon_owned?", "mon_check_owner", "wait_for_cond", NULL };
  static const char *const mutex[] = { "lock", "unlock", "try_lock", "locked?", "owned?", "synchronize", "sleep", NULL };
  static const char *const thread[] = {
    "[]", "[]=", "abort_on_exception", "abort_on_exception=", "add_trace_func", "alive?", "backtrace",
    "backtrace_locations", "exit", "fetch", "group", "inspect", "join", "key?", "keys", "kill", "name", "name=",
    "native_thread_id", "pending_interrupt?", "priority", "priority=", "raise", "report_on_exception",
    "report_on_exception=", "run", "set_trace_func", "status", "stop?", "terminate", "thread_variable?",
    "thread_variable_get", "thread_variable_set", "thread_variables", "to_s", "value", "wakeup", NULL };
  const char *const *names = kind == 9 ? thread : kind == 4 ? fx_fibersub_names : kind == 5 ? monitor : kind == 8 ? mutex : queue;
  if (kind == 6 || kind == 7) return !fx_native_own(name) && strcmp(name, "initialize");
  for (int i = 0; names[i]; i++)
    if (!strcmp(name, names[i])) return 1;
  return 0;
}

/* A method of the runtime class on an instance of such a subclass: the held
   instance answers it, and an answer that is that instance is the object. */
static int fx_queue_delegate(sp_RbVal self, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                             sp_RbVal *out) {
  /* the cached kind of the class of the object, ahead of the name tests */
  const FxClass *ck = fx_class_by_id(self.cls_id);
  int kind = ck->qkind ? ck->qkind : fx_queue_kind(fx_class_by_id(self.cls_id));
  if (kind == 1) return 0;
  int fib = kind == 4;
  /* a copy of a held instance has no initialize_copy: CRuby's NoMethodError
     for a Queue or a Fiber, a Monitor copies */
  if (kind <= 4 && (!strcmp(name, "dup") || !strcmp(name, "clone"))) {
    sp_RbVal st = self;
    fx_no_method_args(st, "initialize_copy", 0, NULL, FX_MISS_METHOD);
  }
  if (kind == 9 && (!strcmp(name, "dup") || !strcmp(name, "clone")))
    sp_raise_cls("TypeError", sp_sprintf("allocator undefined for %s", ck->name));
  /* (an OpenStruct's != is the negation of its ==; an Enumerator's == is the object's identity) */
  int ne = kind == 6 && argc == 1 && !strcmp(name, "!=");
  if (ne) name = "==";
  if (kind == 7 && (!strcmp(name, "==") || !strcmp(name, "eql?") || !strcmp(name, "hash"))) return 0;
  if (!ne && !fx_native_hit(kind, name)) return 0;
  SP_GC_ROOT_RBVAL(self);
  /* respond_to? asks the class of the program as well: for an Enumerator that
     is Object's own, for an OpenStruct what the held one has no yes for */
  if ((kind == 6 || kind == 7) && !strcmp(name, "respond_to?")) {
    if (kind == 7 || (argc != 1 && argc != 2)) return 0;
    if (!fx_builtin_call(fx_queue_inner(self), name, argc, argv, blk, out)) return 0;
    return sp_poly_truthy(*out);
  }
  if (kind == 2 && !strncmp(name, "max", 3)) return 0;
  /* (what a Queue that is not initialized answers) */
  if ((kind == 2 || kind == 3) && !argc && !fx_ivar_defined(self, sp_sym_intern("queue"))) {
    if (!strcmp(name, "closed?")) { *out = sp_box_bool(0); return 1; }
    if (!strcmp(name, "num_waiting") || !strcmp(name, "max")) { *out = sp_box_int(0); return 1; }
    if (!strcmp(name, "close")) { *out = self; return 1; }
  }
  sp_RbVal in = kind == 7 && fx_enum_name(name) && fx_find_method(fx_lookup_class(self), sp_sym_intern("each"))
                  ? fx_send(self, "to_enum", 0, NULL) : fx_queue_inner(self);
  SP_GC_ROOT_RBVAL(in);
  /* an argument that is itself such an object compares by what it holds */
  sp_RbVal other = argc == 1 ? argv[0] : sp_box_nil();
  if (kind == 6 && argc == 1 && (!strcmp(name, "==") || !strcmp(name, "eql?")) && fx_is_fx_object(other) &&
      fx_class_by_id(other.cls_id)->qkind == 6) {
    SP_GC_ROOT_RBVAL(other);
    other = fx_queue_inner(other);
    SP_GC_ROOT_RBVAL(other);
    argv = &other;
  }
  if (!fx_builtin_call(in, name, argc, argv, blk, out)) return 0;
  if (ne) { *out = sp_box_bool(!sp_poly_truthy(*out)); return 1; }
  /* (each with a block of a generator returns what the generator's block did) */
  if (kind == 7 && blk && !argc && !strcmp(name, "each") && ((sp_Enumerator *)in.v.p)->gen) {
    *out = ((sp_Enumerator *)in.v.p)->gen_result;
    return 1;
  }
  /* "#<Fiber:0x..." under the name of the class of the instance */
  if (fib && (!strcmp(name, "inspect") || !strcmp(name, "to_s"))) {
    const char *s = sp_poly_recv_s(*out, name);
    if (!strncmp(s, "#<Fiber:", 8)) *out = sp_box_str_new(sp_sprintf("#<%s:%s", ck->name, s + 8));
    return 1;
  }
  if (kind == 9 && (!strcmp(name, "inspect") || !strcmp(name, "to_s"))) {
    const char *s = sp_poly_recv_s(*out, name);
    if (!strncmp(s, "#<Thread:", 9)) *out = sp_box_str_new(sp_sprintf("#<%s:%s", ck->name, s + 9));
    return 1;
  }
  if (out->tag == SP_TAG_OBJ && out->v.p == in.v.p) *out = self;
  /* (and so does an Enumerator's) */
  if (kind == 7 && (!strcmp(name, "inspect") || !strcmp(name, "to_s")) && fx_is_string(*out)) {
    const char *t = sp_poly_recv_s(*out, name);
    if (!strncmp(t, "#<Enumerator: ", 14))
      *out = sp_box_str_new(sp_sprintf("#<%s: %s", fx_class_of(self)->name, t + 14));
  }
  /* the text of an OpenStruct names the class of the object */
  if (kind == 6 && (!strcmp(name, "inspect") || !strcmp(name, "to_s")) && fx_is_string(*out)) {
    const char *t = sp_poly_recv_s(*out, name);
    if (!strncmp(t, "#<OpenStruct", 12))
      *out = sp_box_str_new(sp_sprintf("#<%s%s", fx_class_of(self)->name, t + 12));
  }
  return 1;
}

/* ---- the instance methods ---- */

static int fx_fiber_is(sp_RbVal v, sp_int cls) {
  return v.tag == SP_TAG_OBJ && v.cls_id == cls && v.v.p;
}

/* Mutex#synchronize: the lock is released when the block ends, also by a
   raise. */
static sp_RbVal fx_synchronize(sp_mutex *m, const FxBlock *blk) {
  SP_GC_SAVE();
  SP_GC_ROOT(m);
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  const int depth = fx_fs()->depth;
  volatile int held = 0;   /* the walker's lock, taken back after m, can raise */
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    FX_UNLOCKED(sp_Mutex_lock(m); held = 1);
    v = fx_yield(blk, 0, NULL);
    sp_exc_top--;
  } else {
    /* first, as the landing can raise again where the stack ran out */
    if (held && sp_Mutex_owned(m)) { sp_Mutex_unlock(m); held = 0; }
    FX_TRY_LANDED(depth);
    if (held) sp_Mutex_unlock(m);   /* (its error: the block let go of m) */
    /* a throw or a proc return goes on to its target */
    if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
    fx_reraise(fx_caught());
  }
  sp_Mutex_unlock(m);
  return v;
}

static sp_sym fx_thread_key(sp_RbVal v, const char *name) {
  if (v.tag == SP_TAG_SYM) return (sp_sym)v.v.i;
  if (fx_is_string(v)) {
    const char *s = sp_poly_recv_s(v, name);
    return sp_sym_intern_n(s, sp_str_byte_len(s));
  }
  return sp_thread_local_key(v);
}

/* An element of divmod(1) as a 64-bit integer, as CRuby's NUM2LONG reads it. */
static int64_t fx_interval_long(sp_RbVal x) {
  SP_GC_ROOT_RBVAL(x);
  if (x.tag == SP_TAG_INT) return x.v.i;
  if (x.tag == SP_TAG_BIGINT) sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
  if (x.tag == SP_TAG_FLT) {
    if (isnan(x.v.f)) sp_raise_cls("RangeError", "float NaN out of range of integer");
    if (isinf(x.v.f))
      sp_raise_cls("RangeError", x.v.f < 0 ? "float -Inf out of range of integer" : "float Inf out of range of integer");
    if (x.v.f >= 9223372036854775808.0 || x.v.f < -9223372036854775808.0)
      sp_raise_cls("RangeError", sp_sprintf("float %.10g out of range of integer", x.v.f));
    return (int64_t)x.v.f;
  }
  if (sp_poly_is_rat_kind(x)) {
    sp_RbVal i = fx_send(x, "to_i", 0, NULL);
    if (L.ctl != FX_CTL_NONE) return 0;
    if (i.tag == SP_TAG_INT) return i.v.i;
    sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
  }
  if (x.tag == SP_TAG_NIL) sp_raise_cls("TypeError", "no implicit conversion from nil to integer");
  if (fx_is_string(x)) sp_raise_cls("TypeError", "no implicit conversion of String into Integer");
  sp_RbVal n = fx_try_convert_by(x, "to_int", "Integer", fx_is_integer);
  if (L.ctl != FX_CTL_NONE) return 0;
  if (n.tag == SP_TAG_NIL)
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Integer", sp_poly_class_name(x)));
  if (n.tag == SP_TAG_BIGINT) sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
  return n.v.i;
}

/* A time interval in seconds, as CRuby's rb_time_interval reads it: a number,
   or an object whose divmod(1) returns [sec, subsec] (method_missing too).
   With inf_ok set (IO.select), +Infinity returns -1.0. A negative interval
   raises ArgumentError. NaN, finite Floats >= 2^63, and +Infinity (while
   inf_ok is 0) raise RangeError. */
static double fx_time_interval(sp_RbVal v, int inf_ok) {
  if (v.tag == SP_TAG_INT) {
    if (v.v.i < 0) sp_raise_cls("ArgumentError", "time interval must not be negative");
    return (double)v.v.i;
  }
  if (v.tag == SP_TAG_FLT) {
    if (isnan(v.v.f)) sp_raise_cls("RangeError", "NaN out of Time range");
    if (v.v.f < 0.0) sp_raise_cls("ArgumentError", "time interval must not be negative");
    if (isinf(v.v.f)) {
      if (inf_ok) return -1.0;
      sp_raise_cls("RangeError", "Inf out of Time range");
    }
    if (v.v.f >= 9223372036854775808.0)
      sp_raise_cls("RangeError", sp_sprintf("%f out of Time range", v.v.f));
    return v.v.f;
  }
  if (v.tag == SP_TAG_BIGINT)
    sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
  if (sp_poly_is_rational(v)) {
    double s = sp_poly_to_f_with_rational(v);
    if (s < 0.0) sp_raise_cls("ArgumentError", "time interval must not be negative");
    return s;
  }
  SP_GC_ROOT_RBVAL(v);
  sp_RbVal one = sp_box_int(1);
  sp_RbVal dm = sp_box_nil();
  int has = 0;
  if (sp_poly_is_brat(v) ||
      (fx_is_numeric_obj(v) && !fx_find_hook(v, "respond_to?") && !fx_find_hook(v, "divmod") &&
       !fx_undef_hides(v, sp_sym_intern("divmod")))) {
    dm = fx_send(v, "divmod", 1, &one);
    has = 1;
  } else {
    has = fx_check_funcall(v, "divmod", 1, &one, &dm);
  }
  if (L.ctl != FX_CTL_NONE) return 0.0;
  if (!has)
    sp_raise_cls("TypeError", sp_sprintf("can't convert %s into time interval", sp_poly_class_name(v)));
  SP_GC_ROOT_RBVAL(dm);
  if (!fx_is_array(dm)) {
    dm = fx_try_convert_by(dm, "to_ary", "Array", fx_is_array);
    if (L.ctl != FX_CTL_NONE) return 0.0;
    if (dm.tag == SP_TAG_NIL)
      sp_raise_cls("TypeError", sp_sprintf("can't convert %s into time interval", sp_poly_class_name(v)));
  }
  sp_int len = sp_poly_length(dm);
  sp_RbVal sec_v = len >= 1 ? sp_poly_arr_get(dm, 0) : sp_box_nil();
  sp_RbVal sub_v = len >= 2 ? sp_poly_arr_get(dm, 1) : sp_box_nil();
  SP_GC_ROOT_RBVAL(sec_v);
  SP_GC_ROOT_RBVAL(sub_v);
  int64_t sec = fx_interval_long(sec_v);
  if (L.ctl != FX_CTL_NONE) return 0.0;
  if (sec < 0) sp_raise_cls("ArgumentError", "time interval must not be negative");
  if (fx_is_string(sub_v))
    sp_raise_cls("TypeError", "no implicit conversion of String into Integer");
  sp_RbVal scale = sp_box_int(1000000000LL);
  sp_RbVal ns_v = fx_send(sub_v, "*", 1, &scale);
  if (L.ctl != FX_CTL_NONE) return 0.0;
  int64_t nsec = fx_interval_long(ns_v);
  if (L.ctl != FX_CTL_NONE) return 0.0;
  double s = (double)sec + (double)nsec / 1e9;
  if (s < 0.0) sp_raise_cls("ArgumentError", "time interval must not be negative");
  return s;
}

/* A timeout in seconds, as CRuby's rb_num2dbl reads it: a number, or an
   object whose to_f (method_missing too) returns a Float. A String, nil,
   true or false raises TypeError. */
static double fx_timeout_dbl(sp_RbVal v) {
  if (v.tag == SP_TAG_FLT) return v.v.f;
  if (v.tag == SP_TAG_INT) return (double)v.v.i;
  if (v.tag == SP_TAG_BIGINT) return sp_poly_to_f(v);
  if (fx_is_string(v)) sp_raise_cls("TypeError", "no implicit conversion to float from string");
  if (v.tag == SP_TAG_NIL) sp_raise_cls("TypeError", "no implicit conversion to float from nil");
  if (v.tag == SP_TAG_BOOL)
    sp_raise_cls("TypeError", v.v.b ? "no implicit conversion to float from true"
                                    : "no implicit conversion to float from false");
  if (sp_poly_is_rat_kind(v)) return sp_poly_to_f_with_rational(v);
  SP_GC_ROOT_RBVAL(v);
  sp_RbVal f = sp_box_nil();
  SP_GC_ROOT_RBVAL(f);
  int has = 0;
  if ((v.tag == SP_TAG_OBJ && (v.cls_id == SP_BUILTIN_COMPLEX || v.cls_id == SP_BUILTIN_TIME)) || fx_timesub_of(v)) {
    if (!fx_undef_hides(v, sp_sym_intern("to_f"))) {
      f = fx_send(v, "to_f", 0, NULL);
      has = 1;
    }
  } else {
    has = fx_check_funcall(v, "to_f", 0, NULL, &f);
  }
  if (L.ctl != FX_CTL_NONE) return 0.0;
  if (!has)
    sp_raise_cls("TypeError", sp_sprintf("can't convert %s into Float", sp_poly_class_name(v)));
  if (f.tag != SP_TAG_FLT) {
    const char *cn = sp_poly_class_name(v);
    sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Float (%s#to_f gives %s)", cn, cn, sp_poly_class_name(f)));
  }
  return f.v.f;
}

static int fx_fiber_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                           sp_RbVal *out) {
  if (r.tag == SP_TAG_CLASS) {
    FxClass *k = fx_class_value(r);
    return k && fx_fiber_class(k, name, argc, argv, blk, out);
  }
  if (r.tag != SP_TAG_OBJ || !r.v.p) return 0;
  switch (r.cls_id) {
  case SP_BUILTIN_FIBER: {
    sp_Fiber *f = (sp_Fiber *)r.v.p;
    if (FX_IS("resume")) { FX_SWITCH(*out = sp_Fiber_resume_n(f, fx_fiber_pack(argc, argv), argc)); return 1; }
    if (FX_IS("transfer")) { FX_SWITCH(*out = sp_Fiber_transfer_n(f, fx_fiber_pack(argc, argv), argc)); return 1; }
    if (FX_IS("raise")) {
      sp_Exception *e = fx_fiber_exc(argc, argv);
      if (!e) { *out = sp_box_nil(); return 1; }
      SP_GC_ROOT(e);
      *out = sp_Fiber_raise(f, e->cls_name, sp_exc_message(e), e);
      return 1;
    }
    return 0;
  }
  case SP_BUILTIN_THREAD: {
    sp_thread *t = (sp_thread *)r.v.p;
    if (FX_IS("pid") && fx_is_waiter_thread(r)) {
      if (argc != 0) fx_arity_error(argc, 0, 0, 0);
      *out = sp_Thread_tls_get(t, sp_sym_intern("pid"));
      return 1;
    }
    if (FX_IS("raise")) {
      if (!sp_Thread_alive(t)) { *out = sp_box_nil(); return 1; }   /* (its arguments are not looked at) */
      sp_Exception *e = fx_fiber_exc(argc, argv);
      if (!e) { *out = sp_box_nil(); return 1; }
      SP_GC_ROOT(e);
      sp_Thread_raise(t, e->cls_name, sp_exc_message(e), e);
      *out = sp_box_nil();
      return 1;
    }
    /* a thread that waits for the walker lock waits for its turn to run, and does not sleep. The lock is asked
       about after the state, as the thread can start to wait for it in between. */
    if (argc == 0 && (FX_IS("stop?") || FX_IS("status"))) {
      const int stop = name[2] == 'o';
      sp_RbVal v = stop ? sp_box_bool(sp_Thread_stop_p(t)) : sp_Thread_status(t);
      if (stop ? v.v.b : fx_is_string(v) && !strcmp(sp_poly_to_s(v), "sleep")) {
        if (fx_lock_waits(t)) v = stop ? sp_box_bool(0) : sp_box_str_new(sp_str_dup(t->aborting ? "aborting" : "run"));
      }
      *out = v;
      return 1;
    }
    if (FX_IS("backtrace") || FX_IS("backtrace_locations")) {
      *out = fx_thread_backtrace(r, name[9] == '_', argc, argv);
      return 1;
    }
    /* fiber-local slots (t->tls) and thread-local variables (t->tvars). The generated wrapper answers a slot
       with a Symbol as its key. */
    int sym_key = argc >= 1 && argv[0].tag == SP_TAG_SYM;
    if ((FX_IS("[]") || FX_IS("key?")) && !(argc == 1 && sym_key)) {
      if (argc != 1) fx_arity_error(argc, 1, 0, 0);
      sp_sym k = fx_thread_key(argv[0], name);
      *out = name[0] == 'k' ? sp_box_bool(sp_Thread_tls_key(t, k)) : sp_Thread_tls_get(t, k);
      return 1;
    }
    if (FX_IS("[]=") && !(argc == 2 && sym_key)) {
      if (argc != 2) fx_arity_error(argc, 2, 0, 0);
      sp_sym k = fx_thread_key(argv[0], name);
      *out = sp_Thread_tls_set(t, k, argv[1]);
      return 1;
    }
    if (FX_IS("thread_variable_get") || FX_IS("thread_variable?")) {
      if (argc != 1) fx_arity_error(argc, 1, 0, 0);
      sp_sym k = fx_thread_key(argv[0], name);
      int is_q = name[strlen(name) - 1] == '?';
      *out = is_q ? sp_box_bool(sp_Thread_tvar_key(t, k)) : sp_Thread_tvar_get(t, k);
      return 1;
    }
    if (FX_IS("thread_variable_set")) {
      if (argc != 2) fx_arity_error(argc, 2, 0, 0);
      sp_sym k = fx_thread_key(argv[0], name);
      *out = sp_Thread_tvar_set(t, k, argv[1]);
      return 1;
    }
    /* the group: thread_group.rb of the builtins keeps the threads of each */
    if (FX_IS("group")) {
      sp_RbVal groups;
      if (argc != 0) fx_arity_error(argc, 0, 0, 0);
      if (!fx_const_lookup(L.object, sp_sym_intern("ThreadGroup"), &groups)) return 0;
      *out = fx_send(groups, "__of", 1, &r);
      return 1;
    }
    if (FX_IS("thread_variables")) {
      if (argc != 0) fx_arity_error(argc, 0, 0, 0);
      *out = sp_box_poly_array(sp_Thread_tvar_keys(t));
      return 1;
    }
    /* The generated wrapper handles join() and join(Integer|Float); handle nil and
       other timeout objects (to_f, TypeError) here so common join calls do not shadow. */
    if (FX_IS("join") && !(argc == 0 || (argc == 1 && (argv[0].tag == SP_TAG_INT || argv[0].tag == SP_TAG_FLT)))) {
      if (argc > 1) fx_arity_error(argc, 0, 1, 0);
      SP_GC_ROOT(t);
      sp_thread *res;
      if (argv[0].tag == SP_TAG_NIL) {
        FX_UNLOCKED_ROOT(res = sp_Thread_join(t), SP_GC_ROOT(res));
      } else {
        double secs = fx_timeout_dbl(argv[0]);
        if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
        FX_UNLOCKED_ROOT(res = sp_Thread_join_timeout(t, secs), SP_GC_ROOT(res));
      }
      *out = sp_box_nullable_obj(res, SP_BUILTIN_THREAD);
      return 1;
    }
    if (FX_IS("fetch")) {
      if (argc < 1 || argc > 2) fx_arity_error(argc, 1, 1, 0);
      sp_sym k = fx_thread_key(argv[0], name);
      if (sp_Thread_tls_key(t, k)) { *out = sp_Thread_tls_get(t, k); return 1; }
      if (blk) { *out = fx_yield(blk, 1, &argv[0]); return 1; }
      if (argc == 2) { *out = argv[1]; return 1; }
      sp_exc_stage_recv(r);
      sp_raise_key_not_found(argv[0]);
    }
    return 0;
  }
  case SP_BUILTIN_QUEUE: {
    sp_queue *q = (sp_queue *)r.v.p;
    if (FX_IS("push") || FX_IS("<<") || FX_IS("enq")) {
      SP_GC_ROOT_RBVAL(r);
      SP_GC_ROOT(q);
      if (sp_Queue_max(q) == 0) {
        /* Queue#push takes one argument and no keywords; a keyword hash is that argument unless empty */
        if (argc == 1 && fx_is_kwhash(argv[0]) && sp_poly_length(argv[0]) == 0) fx_arity_error(0, 1, 0, 0);
        int n = argc;
        if (n == 2 && fx_is_kwhash(argv[1]) && sp_poly_length(argv[1]) == 0) n = 1;
        if (n != 1) fx_arity_error(n, 1, 0, 0);
        FX_UNLOCKED(sp_Queue_push(q, argv[0]));
        *out = r;
        return 1;
      }
      /* SizedQueue#push(obj, non_block = false, timeout: nil) */
      int has_kw = argc > 0 && fx_is_kwhash(argv[argc - 1]);
      int npos = has_kw ? argc - 1 : argc;
      if (npos < 1 || npos > 2) fx_arity_error(npos, 1, 1, 0);
      sp_RbVal item = argv[0];
      SP_GC_ROOT_RBVAL(item);
      sp_RbVal timeout = has_kw ? sp_kwargs_one_key(argv[argc - 1], "timeout") : sp_box_nil();
      SP_GC_ROOT_RBVAL(timeout);
      int nb = npos == 2 && sp_poly_truthy(argv[1]);
      if (nb && sp_poly_truthy(timeout))
        sp_raise_cls("ArgumentError", "can't set a timeout if non_block is enabled");
      if (nb) {
        FX_UNLOCKED(sp_Queue_push_nb(q, item));
        *out = r;
      } else if (timeout.tag == SP_TAG_NIL) {
        FX_UNLOCKED(sp_Queue_push(q, item));
        *out = r;
      } else {
        double secs = fx_timeout_dbl(timeout);
        if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
        sp_bool ok;
        FX_UNLOCKED(ok = sp_Queue_push_timeout(q, item, secs));
        *out = ok ? r : sp_box_nil();
      }
      return 1;
    }
    if (FX_IS("pop") || FX_IS("shift") || FX_IS("deq")) {
      SP_GC_ROOT(q);
      int has_kw = argc > 0 && fx_is_kwhash(argv[argc - 1]);
      int npos = has_kw ? argc - 1 : argc;
      if (npos > 1) fx_arity_error(npos, 0, 1, 0);
      sp_RbVal timeout = has_kw ? sp_kwargs_one_key(argv[argc - 1], "timeout") : sp_box_nil();
      SP_GC_ROOT_RBVAL(timeout);
      int nb = npos == 1 && sp_poly_truthy(argv[0]);
      if (nb && sp_poly_truthy(timeout))
        sp_raise_cls("ArgumentError", "can't set a timeout if non_block is enabled");
      if (nb) {
        *out = sp_Queue_pop_nb(q);
      } else if (timeout.tag == SP_TAG_NIL) {
        FX_UNLOCKED_ROOT(*out = sp_Queue_pop(q), SP_GC_ROOT_RBVAL(*out));
      } else {
        double secs = fx_timeout_dbl(timeout);
        if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
        FX_UNLOCKED_ROOT(*out = sp_Queue_pop_timeout(q, secs), SP_GC_ROOT_RBVAL(*out));
      }
      return 1;
    }
    return 0;
  }
  case SP_BUILTIN_MUTEX: {
    sp_mutex *m = (sp_mutex *)r.v.p;
    if ((FX_IS("synchronize") || FX_IS("mon_synchronize")) && argc == 0 && blk) {
      *out = fx_synchronize(m, blk);
      return 1;
    }
    if (strcmp(sp_Mutex_class_name(m), "Monitor")) {
      if (!FX_IS("sleep")) return 0;
      if (argc > 1) fx_arity_error(argc, 0, 1, 0);
      SP_GC_ROOT_RBVAL(r);
      int timed = argc == 1 && argv[0].tag != SP_TAG_NIL;
      sp_RbVal limit = timed ? sp_box_float(fx_time_interval(argv[0], 0)) : sp_box_nil();
      if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
      FX_UNLOCKED_ROOT(*out = sp_poly_mutex_sleep(r, timed, limit), SP_GC_ROOT_RBVAL(*out));
      return 1;
    }
    /* enter, exit, try_enter and their mon_ names are the runtime's (the
       generated wrappers).
       new_cond: MonitorMixin::ConditionVariable.new(self), the condition
       variable of spinel's builtins/monitor_mixin.rb (autoloaded) */
    if (argc == 0 && FX_IS("new_cond")) {
      sp_RbVal mm, cv;
      if (!fx_const_scoped(L.object, sp_sym_intern("MonitorMixin"), &mm) ||
          !fx_const_scoped(fx_class_value(mm), sp_sym_intern("ConditionVariable"), &cv))
        sp_raise_cls("NameError", "uninitialized constant MonitorMixin::ConditionVariable");
      *out = fx_send(cv, "new", 1, &r);
      return 1;
    }
    return 0;
  }
  case SP_BUILTIN_CONDVAR: {
    sp_condvar *cv = (sp_condvar *)r.v.p;
    /* an object of a subclass of Mutex: the Mutex that it holds */
    sp_RbVal held = sp_box_nil();
    SP_GC_ROOT_RBVAL(held);
    if (FX_IS("wait") && argc >= 1 && fx_is_fx_object(argv[0]) && fx_queue_kind(fx_class_of(argv[0])) == 8) {
      held = fx_queue_inner(argv[0]);
      sp_RbVal in[2] = { held, argc == 2 ? argv[1] : sp_box_nil() };
      if (!fx_fiber_core(r, name, argc, in, blk, out)) return 0;
      if (out->tag == SP_TAG_OBJ && out->v.p == held.v.p) *out = argv[0];
      return 1;
    }
    if (FX_IS("wait") && (argc == 1 || argc == 2) && fx_fiber_is(argv[0], SP_BUILTIN_MUTEX)) {
      sp_mutex *m = (sp_mutex *)argv[0].v.p;
      SP_GC_ROOT(cv);
      SP_GC_ROOT(m);
      if (argc == 2 && argv[1].tag != SP_TAG_NIL) {
        double t = fx_time_interval(argv[1], 0);
        if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
        FX_UNLOCKED_ROOT(*out = sp_CondVar_wait_timeout(cv, m, t), SP_GC_ROOT_RBVAL(*out));
      } else {
        FX_UNLOCKED_ROOT(*out = sp_CondVar_wait(cv, m), SP_GC_ROOT_RBVAL(*out));
      }
      return 1;
    }
    return 0;
  }
  case SP_BUILTIN_ENUMERATOR:
    if ((FX_IS("to_a") || FX_IS("entries") || FX_IS("force")) && argc == 0 && !blk) {
      if (fx_is_slice_enum(r)) {
        sp_PolyArray *acc = sp_PolyArray_new();
        SP_GC_ROOT(acc);
        FxBlock cb = { .cfn = fx_slice_collect_step, .ctx = acc };
        fx_send_b(r, "each", 0, NULL, &cb);
        *out = L.ctl == FX_CTL_NONE ? sp_box_poly_array(acc) : sp_box_nil();
        return 1;
      }
      *out = sp_box_poly_array(fx_seq_array(r));
      return 1;
    }
    return 0;
  case SP_BUILTIN_YIELDER:
    /* y << v answers y; y.yield(v) answers what the next #feed gives */
    if (FX_IS("<<") && argc == 1) { FX_YIELD(sp_Fiber_yield(argv[0])); *out = r; return 1; }
    if (FX_IS("yield") || FX_IS("call")) {
      sp_RbVal v = argc == 1 ? argv[0] : sp_box_nil();
      if (argc > 1) {
        sp_PolyArray *a = sp_PolyArray_new_pack();
        SP_GC_ROOT(a);
        for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
        v = sp_box_poly_array(a);
      }
      FX_YIELD(*out = sp_Fiber_yield(v));
      return 1;
    }
    return 0;
  default:
    return 0;
  }
}

/* Kernel#sleep: a green thread parks, and the others run. */
static int fx_fiber_kernel(const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (!FX_IS("sleep") || argc > 1) return 0;
  /* the threaded runtime parks the sleeper, and the others run */
  if (argc == 0 || argv[0].tag == SP_TAG_NIL) {
    FX_UNLOCKED(sp_sleep_forever());
    *out = sp_box_int(0);
    return 1;
  }
  double s = fx_time_interval(argv[0], 0);
  if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
  FX_UNLOCKED(sp_sleep(s));
  *out = sp_box_int((sp_int)(s + 0.5));
  return 1;
}

#undef FX_IS
