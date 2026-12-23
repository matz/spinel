/* codegen_iter.c -- block invocation, inline-call, and iteration/loop
   lowering, split out of codegen_call.c. Pure code movement, no logic change. */

#include "codegen_internal.h"

#include "codegen_call_arms.h"
#include "codegen_poly.h"
#include "repr.h"
#include "call_plan.h"
#include "implied_calls.h"
#include "value_pos.h"
#include <errno.h>

/* Table-driven method dispatch for iteration and block lowering. */
enum {
  ITER_OP_NONE = 0,
  ITER_OP_EACH,
  ITER_OP_EACH_PAIR,
  ITER_OP_EACH_VALUE,
  ITER_OP_EACH_KEY,
  ITER_OP_EACH_WITH_INDEX,
  ITER_OP_REVERSE_EACH,
  ITER_OP_EACH_ENTRY,
  ITER_OP_EACH_SLICE,
  ITER_OP_EACH_CONS,
  ITER_OP_WITH_INDEX,
  ITER_OP_TAP,
  ITER_OP_SPLIT,
  ITER_OP_SCAN,
  ITER_OP_CHARS,
  ITER_OP_BYTES,
  ITER_OP_CODEPOINTS,
  ITER_OP_GRAPHEME_CLUSTERS,
  ITER_OP_STEP,
  ITER_OP_TIMES,
  ITER_OP_UPTO,
  ITER_OP_DOWNTO,
  ITER_OP_PERMUTATION,
  ITER_OP_COMBINATION,
  ITER_OP_REPEATED_PERMUTATION,
  ITER_OP_REPEATED_COMBINATION,
  ITER_OP_DELETE_IF,
  ITER_OP_REJECT_BANG
};

enum {
  ITF_ANSWERS_RECV      = 1 << 0, /* iter_value_answers_recv unconditional */
  ITF_POLY_EACH_WALK    = 1 << 1, /* iter_ewi_zip_poly_arms boxed walk */
  ITF_BOXED_STR_BLOCK   = 1 << 2, /* iter_boxed_str_block_arm */
  ITF_BOXED_STR_ANSWERS = 1 << 3, /* iter_value_answers_recv boxed String arm */
  ITF_WINDOW            = 1 << 4, /* each_slice, each_cons */
  ITF_COMBINATION       = 1 << 5, /* combination / permutation family */
  ITF_FILTER_REJECT     = 1 << 6  /* delete_if, reject! */
};

typedef struct {
  const char *method;
  uint8_t op;
  uint8_t flags;
} IterNameRow;

static const IterNameRow *iter_row_find(const IterNameRow *tbl, size_t n, const char *s) {
  if (!s) return NULL;
  for (size_t i = 0; i < n; i++)
    if (sp_streq(s, tbl[i].method)) return &tbl[i];
  return NULL;
}

static int iter_name_in(const char *s, const char *const *tbl, size_t n) {
  if (!s) return 0;
  for (size_t i = 0; i < n; i++)
    if (sp_streq(s, tbl[i])) return 1;
  return 0;
}

#define ITER_ROW_FIND(tbl, s) iter_row_find((tbl), sizeof(tbl) / sizeof((tbl)[0]), (s))
#define ITER_NAME_IN(s, tbl)  iter_name_in((s), (tbl), sizeof(tbl) / sizeof((tbl)[0]))

static const IterNameRow *iter_method_find(const char *s) {
  static const IterNameRow T[] = {
    {"each",                 ITER_OP_EACH,                 ITF_ANSWERS_RECV | ITF_POLY_EACH_WALK},
    {"each_pair",            ITER_OP_EACH_PAIR,            ITF_ANSWERS_RECV | ITF_POLY_EACH_WALK},
    {"each_value",           ITER_OP_EACH_VALUE,           ITF_ANSWERS_RECV | ITF_POLY_EACH_WALK},
    {"each_key",             ITER_OP_EACH_KEY,             ITF_ANSWERS_RECV | ITF_POLY_EACH_WALK},
    {"each_with_index",      ITER_OP_EACH_WITH_INDEX,      ITF_ANSWERS_RECV | ITF_POLY_EACH_WALK},
    {"reverse_each",         ITER_OP_REVERSE_EACH,         ITF_ANSWERS_RECV | ITF_POLY_EACH_WALK},
    {"each_entry",           ITER_OP_EACH_ENTRY,           ITF_ANSWERS_RECV | ITF_POLY_EACH_WALK},
    {"each_slice",           ITER_OP_EACH_SLICE,           ITF_WINDOW},
    {"each_cons",            ITER_OP_EACH_CONS,            ITF_WINDOW},
    {"with_index",           ITER_OP_WITH_INDEX,           0},
    {"tap",                  ITER_OP_TAP,                  0},
    {"split",                ITER_OP_SPLIT,                ITF_ANSWERS_RECV | ITF_BOXED_STR_BLOCK},
    {"scan",                 ITER_OP_SCAN,                 0},
    {"chars",                ITER_OP_CHARS,                ITF_BOXED_STR_BLOCK | ITF_BOXED_STR_ANSWERS},
    {"bytes",                ITER_OP_BYTES,                ITF_BOXED_STR_BLOCK | ITF_BOXED_STR_ANSWERS},
    {"codepoints",           ITER_OP_CODEPOINTS,           ITF_BOXED_STR_BLOCK | ITF_BOXED_STR_ANSWERS},
    {"grapheme_clusters",    ITER_OP_GRAPHEME_CLUSTERS,    ITF_BOXED_STR_BLOCK | ITF_BOXED_STR_ANSWERS},
    {"step",                 ITER_OP_STEP,                 0},
    {"times",                ITER_OP_TIMES,                0},
    {"upto",                 ITER_OP_UPTO,                 0},
    {"downto",               ITER_OP_DOWNTO,               0},
    {"permutation",          ITER_OP_PERMUTATION,          ITF_COMBINATION},
    {"combination",          ITER_OP_COMBINATION,          ITF_COMBINATION},
    {"repeated_permutation", ITER_OP_REPEATED_PERMUTATION, ITF_COMBINATION},
    {"repeated_combination", ITER_OP_REPEATED_COMBINATION, ITF_COMBINATION},
    {"delete_if",            ITER_OP_DELETE_IF,            ITF_FILTER_REJECT},
    {"reject!",              ITER_OP_REJECT_BANG,          ITF_FILTER_REJECT},
  };
  return ITER_ROW_FIND(T, s);
}

static uint8_t iter_op_of(const char *s) {
  const IterNameRow *r = iter_method_find(s);
  return r ? r->op : ITER_OP_NONE;
}

static int iter_is_filter_reject(const char *s) {
  const IterNameRow *r = iter_method_find(s);
  return r && (r->flags & ITF_FILTER_REJECT);
}

static int iter_cob_open(Compiler *c, int arr, int oint_slot, TyKind ek, int t, Buf *b);   /* the element in place, in a versioned walk */

/* Is `s` the C text of an integer literal (`589LL`, `-8LL`, `(-8LL)`)? Its
   value in *v. */
static int c_int_literal_text(const char *s, long long *v) {
  if (!s) return 0;
  while (*s == '(') s++;
  char *end = NULL;
  errno = 0;
  long long x = strtoll(s, &end, 10);
  if (end == s || errno) return 0;
  if (*end == 'L') end++;
  if (*end == 'L') end++;
  while (*end == ')') end++;
  if (*end) return 0;
  *v = x;
  return 1;
}

/* A fused loop names the receiver expression twice: once in the bound check
   (re-run on every iteration) and once in each element read. That is only
   sound while re-evaluating it is free and yields the same container. A call
   runs again per step, so `Dir.children(d).each { ... }` re-reads the
   directory mid-loop and a block that deletes entries skips half of them.
   Evaluate once into a rooted temp and rewrite the buffer to name it; a bare
   lvalue (`lv_x`, `sp_self->iv_a`) is left alone so the common loop keeps its
   current shape. */
static void hoist_loop_recv_as(Compiler *c, TyKind rt, Buf *rb, Buf *b, int indent, int always);
static void hoist_loop_recv(Compiler *c, TyKind rt, Buf *rb, Buf *b, int indent) {
  hoist_loop_recv_as(c, rt, rb, b, indent, 0);
}
/* ...and, `always`, a bare lvalue too: one the loop's body may rebind, where
   the walk goes on over the object the call was made on */
static void hoist_loop_recv_as(Compiler *c, TyKind rt, Buf *rb, Buf *b, int indent, int always) {
  if (!rb->p || (!always && !strchr(rb->p, '('))) return;
  int t = ++g_tmp;
  Buf ct; memset(&ct, 0, sizeof ct); emit_ctype(c, rt, &ct);
  emit_indent(b, indent);
  buf_printf(b, "%s _t%d = %s;", ct.p ? ct.p : "sp_RbVal", t, rb->p);
  free(ct.p);
  if (rt != TY_STR_RANGE) emit_operand_root(c, rt, 1, t, b);
  buf_puts(b, "\n");
  free(rb->p); memset(rb, 0, sizeof *rb);
  buf_printf(rb, "_t%d", t);
}

/* Inline a call to a free-function yielding method `foo(args) { |bp| ... }`:
   declare the method's locals (renamed to avoid clashing with the call
   site), bind params to args, then emit the method body with yield
   expanding to the block. Returns 1 if handled. */
/* Depth of yielding-method inlining in flight. Legitimate re-entry (a yielded
   block that calls the same method again, `c.with_state { c.with_state { ... } }`)
   is bounded by the source's finite nesting, but a method whose OWN body calls
   itself (`rec` calling `rec`, base case a runtime `n`) inlines without bound
   and hangs the compiler. Cap the depth: real nesting is shallow, so exceeding
   the cap means unbounded self-recursion -- report it instead of looping (#2908). */
#define SP_INLINE_DEPTH_MAX 64
static int g_inline_depth = 0;
static int g_inline_mi[SP_INLINE_DEPTH_MAX], g_inline_id[SP_INLINE_DEPTH_MAX], g_inline_blk[SP_INLINE_DEPTH_MAX];   /* each depth's method, call and block in scope */
int inline_splice_depth(void) { return g_inline_depth; }
int inline_splice_call(void) { return g_inline_depth > 0 ? g_inline_id[g_inline_depth - 1] : -1; }
/* The innermost call spliced in flight that is not one of a run-time-name send's builtin helper (`__dtb send
   Hash`, desugar_dynamic_send's): the call a send in the helper is reached through, as it was before the send moved
   there (emit_dynamic_send's re-entry). */
int inline_splice_call_past_dtb(Compiler *c) {
  for (int d = g_inline_depth - 1; d >= 0; d--) {
    int id = g_inline_id[d];
    const char *nm = id >= 0 && nt_kind(c->nt, id) == NK_CallNode ? nt_str(c->nt, id, "name") : NULL;
    if (nm && strncmp(nm, "__dtb ", 6) == 0) continue;
    return id;
  }
  return -1;
}
void inline_splice_depth_reset(int d) { g_inline_depth = d; }

/* The block a spliced block's own `yield` reaches, per enclosing inline: a
   literal block passed to an inlined method yields to the block that was
   current where it is written (g_yield_block_fallback while its body is
   spliced). Kept as a stack, since the fallback names one level only, and
   `def run2(x) = run(x) { |u| yield u }` asks it of the block a level out.
   Each entry also keeps what the block's splice runs under, the context the
   inliner hands g_block_id and its fallback: its rename depth, the &block
   name of the scope it is written in, its break scope, its self, the
   forwarded proc and the lowered context its own yields bind. `up` is the
   entry of its target, and g_ytgt_cur the entry of g_block_id while it
   names one. With them emit_block_invoke moves the whole context out a
   level, where the fallback globals record one level only: a block yielding
   on from three inlined methods deep (`run3(x) { |w| ... }` over
   `def run3(x) = run2(x) { |v| yield v }`) found no block two splices out
   and raised LocalJumpError. */
typedef struct {
  int blk, up;
  const char *owner;
  int nren;
  const char *brk; int brk_ebase;
  const char *self, *self_deref; int emcls, ie;
  const char *ypr; TyKind yslot; int yslot_h;
  int lowered; const char *lowered_blk;
} YieldTarget;
static YieldTarget g_ytgt[SP_INLINE_DEPTH_MAX + 1];
static int g_nytgt;
static int g_ytgt_cur = -1;
/* The block `k` levels out from g_block_id along the yield targets (0 is
   g_block_id, 1 its fallback), or -1 where none is recorded: what a chain of
   blocks whose tails are yields answers at this site. */
int yield_block_out(int k) {
  if (k <= 0) return g_cg.yield.block_id;
  if (k == 1) return g_cg.yield.fallback;
  int e = (g_ytgt_cur >= 0 && g_ytgt[g_ytgt_cur].blk == g_cg.yield.block_id) ? g_ytgt[g_ytgt_cur].up : -1;
  if (e < 0 || g_ytgt[e].blk != g_cg.yield.fallback) return -1;
  for (int i = 1; i < k && e >= 0; i++) e = g_ytgt[e].up;
  return e >= 0 ? g_ytgt[e].blk : -1;
}
/* Snapshot and restore of the block context (InlineBlockCtx, codegen_internal.h). */
void inline_block_ctx_save(InlineBlockCtx *s) {
  s->yield = g_cg.yield;
  s->ytgt_cur = g_ytgt_cur;
  s->lowered = g_cg.fn.current_scope_is_lowered;
  s->lowered_blk = g_cg.fn.lowered_blk_name;
  s->ser_var = g_cg.loop.brk_ser_var;
}
void inline_block_ctx_restore(const InlineBlockCtx *s) {
  g_cg.yield = s->yield;
  g_ytgt_cur = s->ytgt_cur;
  g_cg.fn.current_scope_is_lowered = s->lowered;
  g_cg.fn.lowered_blk_name = s->lowered_blk;
  g_cg.loop.brk_ser_var = s->ser_var;
}
/* The break context a splice gives the block it makes current, the one
   rule of every inliner (emit_inline_call_x, the super splice,
   emit_ctor_yield_inline): a literal block's top-level `break` leaves the
   spliced call, so it addresses the call site's wrapper (g_brk_ser_var as
   the splice starts) under the call site's ensure, exception and rescue
   bases; a forwarded block (`&b` of the method spliced around it) keeps
   the context it was written under. The spliced body's own breaks (a
   while inside the method) never target the caller. */
void inline_block_brk_bind(int forwarded) {
  if (!forwarded) {
    g_cg.yield.block_brk_var = g_cg.loop.brk_ser_var; g_cg.yield.block_brk_ebase = g_cg.loop.brk_ensure_base;
    g_cg.yield.block_brk_exc_base = g_cg.loop.brk_exc_base; g_cg.yield.block_brk_rescue_base = g_cg.loop.brk_rescue_base;
  }
  g_cg.loop.brk_ser_var = NULL;
}
/* Entry `fe` is the block a splice makes current: its own yields bind its
   lowered context (the spliced block's was what the fallback held), and
   its target, when recorded, becomes the fallback with that target's own
   context, one level further out. */
static void yield_target_enter(int fe) {
  const YieldTarget *f = &g_ytgt[fe];
  g_cg.yield.lowered_fallback = f->lowered; g_cg.yield.lowered_blk_fallback = f->lowered_blk;
  if (f->up < 0) return;
  const YieldTarget *t = &g_ytgt[f->up];
  g_cg.yield.fallback = t->blk;
  g_cg.yield.fallback_nren = t->nren; g_cg.yield.fallback_param_name = t->owner;
  g_cg.yield.blk_brk_fallback = t->brk; g_cg.yield.blk_brk_efallback = t->brk_ebase;
  g_cg.yield.self_fallback2 = t->self; g_cg.yield.self_deref_fallback2 = t->self_deref;
  g_cg.yield.emitting_class_fallback2 = t->emcls;
  g_cg.yield.ie_class_fallback2 = t->ie;
  g_cg.yield.proc_ref_fallback2 = t->ypr; g_cg.yield.slot_ty_fallback2 = t->yslot; g_cg.yield.slot_handle_fallback2 = t->yslot_h;
}
/* Record a literal block passed to an inline, which yields to the block
   current at the call site (saved_block): its context is that call site's,
   as the inliner hands it to g_block_id -- caller code at the depth before
   the inline's renames. Answers whether an entry was pushed; the caller
   keeps g_ytgt_cur to hand back to yield_target_pop. */
/* Where a literal block's `return` goes. The block's code belongs to the
   method being emitted where the block is written: when that method is
   itself spliced into its caller (a yielding method), its return funnel is
   the inline's `_yretN`, not the real function's. Recorded per block node
   while the call holding the block is spliced, and given back after (the
   splices nest, so the recording does too). */
static BlockRetHome *g_blk_ret_home; static int g_blk_ret_cap;

BlockRetHome block_ret_home_enter(int block, int saved_block) {
  BlockRetHome none; memset(&none, 0, sizeof none);
  if (block < 0 || block == saved_block) return none;   /* a forwarded block keeps its own */
  if (block >= g_blk_ret_cap) {
    int nc = block + 64;
    g_blk_ret_home = sp_xrealloc(g_blk_ret_home,
                                 sizeof(BlockRetHome) * (size_t)nc);
    memset(g_blk_ret_home + g_blk_ret_cap, 0, sizeof(BlockRetHome) * (size_t)(nc - g_blk_ret_cap));
    g_blk_ret_cap = nc;
  }
  BlockRetHome old = g_blk_ret_home[block];
  BlockRetHome h; memset(&h, 0, sizeof h);
  /* only an inline's funnel (the inliners name it `_yretN`); otherwise the
     block's return is the real function's, as before */
  if (g_cg.fn.method_pr_label && strncmp(g_cg.fn.method_pr_label, "_yret", 5) == 0) {
    h = current_return_home();
  }
  g_blk_ret_home[block] = h;
  old.set |= 2;   /* a slot to give back */
  return old;
}

void block_ret_home_leave(int block, BlockRetHome old) {
  if (!(old.set & 2)) return;
  old.set &= 1;
  g_blk_ret_home[block] = old;
}

static const BlockRetHome *block_ret_home(int block) {
  return block >= 0 && block < g_blk_ret_cap && g_blk_ret_home[block].set ? &g_blk_ret_home[block] : NULL;
}

int yield_target_push(int block, int saved_block, const char *owner, int nren,
                      const char *brk, int brk_ebase) {
  if (block >= 0 && block != saved_block && g_nytgt <= SP_INLINE_DEPTH_MAX) {
    YieldTarget *yt = &g_ytgt[g_nytgt];
    yt->blk = block;
    yt->up = (g_ytgt_cur >= 0 && g_ytgt[g_ytgt_cur].blk == saved_block) ? g_ytgt_cur : -1;
    yt->owner = owner;
    yt->nren = nren;
    yt->brk = brk; yt->brk_ebase = brk_ebase;
    yt->self = g_cg.self.self; yt->self_deref = g_cg.self.self_deref; yt->emcls = g_cg.self.emitting_class_id; yt->ie = g_cg.self.ie_class_id;
    yt->ypr = g_cg.yield.proc_ref; yt->yslot = g_cg.yield.slot_ty; yt->yslot_h = g_cg.yield.slot_handle;
    yt->lowered = g_cg.fn.current_scope_is_lowered; yt->lowered_blk = g_cg.fn.lowered_blk_name;
    g_ytgt_cur = g_nytgt++;
    return 1;
  }
  if (block != saved_block) g_ytgt_cur = -1;
  return 0;
}
int yield_target_cur(void) { return g_ytgt_cur; }
void yield_target_pop(int pushed, int saved_cur) {
  if (pushed) g_nytgt--;
  g_ytgt_cur = saved_cur;
}
/* Does `name` call `call` to yielding method `mi` on a `disp_cls` receiver
   go through the cls_id switch rather than being spliced? */
static int takes_class_dispatch(Compiler *c, int call, int mi, int disp_cls, const char *name) {
  return disp_cls >= 0 && !c->scopes[mi].is_cmethod && scope_proc_form_of(c, mi) >= 0 &&
         dispatch_impl_count(c, call, disp_cls, name) > 1;
}

/* A block-driving call emit_inline_call_x leaves to the cls_id switch: the
   plain call it falls back to calls the proc-form clones, so it is no call to
   refuse. */
int block_call_takes_class_dispatch(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!name) return 0;
  int recv = nt_ref(nt, id, "receiver");
  int cls = -1;
  if (recv < 0) {
    Scope *encl = comp_scope_of(c, id);
    if (!encl || encl->class_id < 0 || encl->is_cmethod) return 0;
    cls = encl->class_id;
  }
  else {
    TyKind rt = repr_as_ty(c, recv);
    if (!ty_is_object(rt)) return 0;
    cls = ty_object_class(rt);
  }
  int mi = cplan_method_target(c, id, cls, name, 0, NULL);
  return mi >= 0 && c->scopes[mi].yields && takes_class_dispatch(c, id, mi, cls, name);
}

/* Is `a` a read of a local that is the shared String handle? */
int local_is_handle(Compiler *c, int a) {
  if (a < 0 || nt_kind(c->nt, a) != NK_LocalVariableReadNode) return 0;
  const char *vn = nt_str(c->nt, a, "name");
  Scope *vs = vn ? comp_scope_of(c, a) : NULL;
  LocalVar *lv = vs ? scope_local(vs, vn) : NULL;
  return repr_of_slot(c, lv).handle;
}
/* A local that is the shared handle, as a reference to the handle itself
   rather than the copy a plain read of it takes. 0 when it is none. */
/* An iterator's element text `src` (of type `want`, handle face when `want_h`)
   bound to block parameter pv: a parameter that holds the String handle takes
   a fresh handle of a String element, which keeps a frozen one frozen, or the
   handle a boxed element holds; any other takes `src`. When `want_h` is set,
   `src` is the handle a typed container holds: the handle itself into a handle
   slot, its bytes into any other. */
void emit_strbuf_param_bind_h(Compiler *c, const LocalVar *pv, TyKind want, int want_h, const char *src, Buf *b) {
  int h = repr_of_slot(c, pv).handle;
  if (want_h) buf_printf(b, h ? "%s" : "sp_strbuf_read(%s)", src);
  else if (h && want == TY_STRING) buf_printf(b, "sp_strface_h_bytes(%s)", src);
  else if (h && want == TY_POLY) buf_printf(b, "sp_poly_as_strbuf(%s)", src);
  else buf_puts(b, src);
}
void emit_strbuf_param_bind(Compiler *c, const LocalVar *pv, TyKind want, const char *src, Buf *b) {
  emit_strbuf_param_bind_h(c, pv, want, 0, src, b);
}
int emit_handle_var_ref(Compiler *c, int a, Buf *b) {
  /* so is a write whose slot holds the rule's handle */
  if (emit_strbuf_write_handle(c, a, b)) return 1;
  /* a global or an ivar holding the handle is one too.
     A String reopening's self has the handle selected by its receiver ABI. */
  if (!local_is_handle(c, a) && !repr_static_share(c, a) &&
      !repr_self_shared(c, a) &&
      !(a >= 0 && nt_kind(c->nt, a) == NK_InstanceVariableReadNode))
    return 0;
  /* a value that ran first, ahead of a later one that rebinds the local
     (`yield(s, (s = +"q"; 1))`), is the handle it read then: the slot holds
     the new String by now (ran_first_handle, as emit_boxed asks it) */
  int th = ran_first_handle(a);
  if (th >= 0) { buf_printf(b, "_t%d", th); return 1; }
  if (ty_is_string(repr_of(c, a).as_ty))
    for (int i = g_argov.n - 1; i >= 0; i--)
      if (g_argov.node[i] == a) { emit_argov_handle(i, b); return 1; }
  return strbuf_slot_text(c, a, b);
}
/* Bind an inlined yielding method's parameters from a call's arguments:
   a splat spread at run time, a keyword hash by name, a rest and its posts
   packed, as the ordinary call paths bind them. The expansion's renames
   above saved_nren are hidden while argument code is emitted. */
void emit_inline_bind_params(Compiler *c, Scope *m, int id, const int *argv, int argc,
                             const ArgLayout *L, InlineMatchFrame frame, int saved_nren,
                             int din, Buf *b, const InlineBlockCtx *caller_bc) {
  int tag = frame.tag;
  const NodeTable *nt = c->nt;
  int args = nt_ref(nt, id, "arguments");
  /* `bar(...)` inside a `def foo(...)` forwarder: bind this (inlined) target's
     params from the enclosing forwarder's synth __fwd_* params, not from a
     literal ForwardingArgumentsNode (which has no value of its own). */
  Scope *fwd_encl = NULL;
  if (nt_argv_only_forwarding(nt, argv, argc))
    fwd_encl = comp_scope_of(c, argv[0]);
  /* A trailing keyword-hash arg binds by param name, not positionally. */
  int kwh = -1;
  if (nt_argv_kwh(nt, argv, argc) >= 0) {
    kwh = argv[argc - 1];
  }
  /* The `**` operands, the positionals evaluated ahead of them and a splat
     spread below are call-site code, like each argument the loop binds:
     this inline's renames are off for them, and an inlined call inside any
     of them pushes its own at this depth, so the entries are parked across
     them all. A `**h` read under them named the callee's own `h` if it had
     one, a renamed local nothing declares here. */
  RenPark park0 = ren_park(saved_nren);
  /* A `**hash` inside the keyword-hash arg (`m(**h)`) carries no literal keys,
     so keyword params bind from a runtime lookup on the materialized hash, the
     same way emit_dispatch/emit_args_filled do -- without this each keyword
     param fell through to a fabricated default. */
  int kw_merged = kwh_merged(c, m, kwh);
  int argov_saved = g_argov.n;
  int ran_first = 1;
  /* A super call has already entered the parent block context. Its
     operands still see the caller's block, including a nested yield. */
  InlineBlockCtx callee_bc;
  if (caller_bc) {
    inline_block_ctx_save(&callee_bc);
    inline_block_ctx_restore(caller_bc);
  }
  int staged = emit_args_before_nil_block(c, id, m, argv, argc);
  if (caller_bc) inline_block_ctx_restore(&callee_bc);
  if (!staged) {
    if (L->kw.args_first || kwh_runs_ahead(c, m, kwh)) emit_args_run(c, argv, argc);
    else ran_first = emit_args_before_binding(c, m, argv, argc, g_pre);
  }
  if (frame.deferred) {
    if (!ran_first) emit_args_before_match_regs(c, argv, argc, g_pre);
    emit_inline_match_frame(c, m, frame, b, din);
  }
  TyKind ds_type = TY_UNKNOWN;
  int ds_tmp = emit_ds_hash_materialize(c, m, kwh, &ds_type);
  /* The count and the keys, by the rule the ordinary call path follows. The
     loop below walks the PARAMETERS, so an argument none of them reads --
     a key naming no parameter (#4419), a positional past the last one --
     was simply dropped, and a missing one bound its zero value: `y1 { }` on
     `def y1(x)` ran with x padded, `y(1, 2) { }` on `def y(x, k: 1)`
     dropped the 2. A `...` forward carries the forwarder's own params. */
  if (fwd_encl) emit_unknown_kwarg_raise(c, m, argv, argc);
  else emit_call_arity_check(c, m, argc, argv);
  /* The options-hash idiom: a braceless keyword hash no keyword parameter
     claims packs into the first unfilled positional (`def check(sel, opts =
     nil)` called `check(".x", count: 0)`). The other two call paths have done
     this since #3191; this one looked the keys up by parameter NAME only, so
     `opts` kept its default and every `assert_select(sel, count: 0)` in a
     yielding helper asserted presence instead (#4436). */
  int gather_tmp = -1;
  if (L->gather && !fwd_encl) gather_tmp = emit_splat_gather(c, m, argv, L);
  /* the keywords a `**` brings, once the count has been judged, which
     CRuby judges first */
  emit_ds_kwarg_check(c, m, kwh, ds_tmp, ds_type);
  ren_unpark(&park0);
  for (int i = 0; i < m->nparams; i++) {
    emit_indent(b, din);
    int pc = 0;
    { Buf rn; memset(&rn, 0, sizeof rn); buf_printf(&rn, "_y%d_%s", tag, m->pnames[i]);
      pc = emit_inlined_param_target(c, m, m->pnames[i], rn.p, b); free(rn.p); }
    /* hide THIS inline's renames only: args are call-site expressions,
       and the call site may itself be an outer inlined body whose locals
       are renamed (nested yield-method inlines) -- zeroing the whole
       table emitted the unrenamed lv_<name> (undeclared identifier, or a
       silent capture of a same-named caller local). */
    /* The argument expression is call-site code, so the callee's renames are
       switched off for it. A nested inline INSIDE that expression pushes its
       own entries at this very depth and overwrites the callee's, so restoring
       the count alone brought back another method's names -- this body then
       emitted the unrenamed `lv_<name>` for whatever had been clobbered, which
       nothing declares (#3943). Park the entries across the argument, not just
       the count. */
    RenPark park = ren_park(saved_nren);
    if (fwd_encl && i < fwd_encl->nparams) {
      LocalVar *ep = scope_local(fwd_encl, fwd_encl->pnames[i]);
      LocalVar *mp = scope_local(m, m->pnames[i]);
      TyKind et = ep ? ep->type : TY_POLY;
      TyKind mt = mp ? mp->type : TY_POLY;
      Buf txt; memset(&txt, 0, sizeof txt); buf_printf(&txt, "lv_%s", rename_local(fwd_encl->pnames[i]));
      if (mt == TY_POLY && et != TY_POLY) emit_boxed_repr(c, repr_rendered(c, et, ep && repr_of_slot(c, ep).handle), txt.p, b);
      else buf_puts(b, txt.p);
      free(txt.p);
    }
    else if (gather_tmp >= 0 && L->from[i] == ARG_GATHERED)
      emit_gathered_param(c, m, i, gather_tmp, b);
    /* A rest param collects the middle arguments into an Array. Without this
       the first argument was assigned straight into the rest slot -- a
       pointer of the wrong type, so the rest read back empty (or crashed).
       A keyword hash no parameter takes is its last element, as on the other
       call paths; it was dropped here, `rs(a: 1) { }` binding `[]`. */
    else if (L->from[i] == ARG_REST) {
      /* (typed from the calls that splice the method: spliced_rest_join) */
      LocalVar *rp = scope_local(m, m->pnames[i]);
      TyKind rt = rp ? rp->type : TY_POLY_ARRAY;
      if ((rt == TY_INT_ARRAY || rt == TY_FLOAT_ARRAY || rt == TY_STR_ARRAY) && L->rest_kwh < 0 && !L->gather)
        emit_rest_pack_typed(c, rt, i, L->rest_argc - m->npost_rest, argv, b);
      else emit_rest_pack_kwh(c, i, L->rest_argc - m->npost_rest, argv, L->rest_kwh, b);
    }
    /* a post, from the end of the call's arguments */
    else if (m->rest_idx >= 0 && i > m->rest_idx && i <= m->rest_idx + m->npost_rest)
      emit_arg_or_default(c, m, i, L->from[i] == ARG_NODE ? argv[L->arg[i]] : -1, b);
    /* Anything past the rest that is not one of its posts is a keyword (or
       **kwrest) param: it binds by name, never positionally. */
    /* a **kwrest collects the keywords no declared keyword param takes, as
       on the other call paths; it bound its nil default here */
    else if (i == m->kwrest_idx) {
      int krhash = emit_kwrest_collect(c, m, kwh, ds_tmp, ds_type, args);
      LocalVar *krp = scope_local(m, m->pnames[i]);
      if (krp && krp->type == TY_POLY) buf_printf(b, "sp_box_obj(_t%d, SP_BUILTIN_SYM_POLY_HASH)", krhash);
      else buf_printf(b, "_t%d", krhash);
    }
    /* a keyword or **kwrest param never takes a positional: a surplus one
       (refused above) bound `ykw(1, 2)`'s 2 into the kwrest's hash slot, a
       C type error */
    else if (L->from[i] == ARG_NODE)
      emit_arg_or_default(c, m, i, argv[L->arg[i]], b);
    else if (L->from[i] == ARG_KWH)
      emit_arg_or_default(c, m, i, kwh, b);
    else {
      /* (a positional parameter may share a keyword's name, `def m(mode = nil, **opts)`: the keyword is not its) */
      int kv = kwh >= 0 && !kw_merged && callee_has_kwarg(c, m, m->pnames[i]) ? kwh_lookup(nt, kwh, m->pnames[i]) : -1;
      /* No literal key for this keyword param, but a `**hash` was splatted:
         extract it by name from the materialized hash (falls back to the
         param default when the key is absent). */
      if (kv < 0 && ds_tmp >= 0 && callee_has_kwarg(c, m, m->pnames[i]))
        emit_ds_param_extract(c, m, i, ds_tmp, ds_type, b);
      else
        emit_arg_or_default(c, m, i, kv, b);
    }
    ren_unpark(&park);
    buf_puts(b, pc ? ");\n" : ";\n");
  }
  view_unbind(argov_saved);
}

/* The method a call with a block is spliced from, and the self it binds: the
   inline's own lookup, which the plan stands in for (inline_target_plan) and
   --plan-check keeps as the assertion. */
typedef struct {
  int mi;
  int recv_class;   /* the instance self is bound to */
  /* the class a CLASS METHOD is inlined for: no instance self to bind (which
     is what recv_class drives), but its body's bare `new` must still build
     this class rather than the host method's */
  int cm_class, cm_self_id;
  int implicit_self;
  /* a bare call the plan pins to a method of a class below self's (an entry's arm whose receiver its class test
     proves: ver_end_mm_arms, ver_kern_mm_arm): self is bound to that class, recv_class */
  int self_below;
} InlineTarget;

/* The class a bare call id in a method of class ecls binds self to where the plan pins it to mi, a method of a class
   below ecls (cplan_pinned): that class; -1 for any other call */
static int inline_self_below(Compiler *c, int id, int mi, int ecls) {
  int k = mi >= 0 ? c->scopes[mi].class_id : -1;
  return k >= 0 && ecls >= 0 && k != ecls && !c->classes[k].is_value_type && is_descendant(c, k, ecls) && cplan_pinned(c, id) ? k : -1;
}

static void emit_inline_receiver(Compiler *c, int mi, int recv, Buf *b) {
  if (g_cg.self.inline_recv_expr) buf_puts(b, g_cg.self.inline_recv_expr);  /* pre-hoisted cast (#2448) */
  else if (repr_self_handle(c, mi)) emit_strbuf_handle_of(c, recv, b);
  else emit_expr(c, recv, b);
}

/* Resolve the inlineable target of call `id` from the call plan (call_plan.c):
   a bare call on the enclosing class's chain, its class methods in a class
   method, a class body's class method, a top-level method or an included
   module's; a class constant's class method (a Class reopen's for a builtin
   class); an instance receiver's own lookup. An instance_exec self and a poly
   arm's receiver class are read into the plan (cplan_user_in). `narrow` is
   call_targets_yielding_method's shorter query: a constant receiver only, and
   no Class reopen. */
static int inline_target_plan(Compiler *c, int id, const char *name, int recv, int narrow,
                              InlineTarget *t) {
  const NodeTable *nt = c->nt;
  t->mi = -1; t->recv_class = -1; t->cm_class = -1; t->cm_self_id = 0; t->implicit_self = 0; t->self_below = 0;
  CallPlan p;
  if (recv < 0 && g_cg.self.ie_class_id >= 0) {
    /* inside an instance_eval/exec splice self is the rebound receiver: its
       class's lookup first, then the call as its own */
    p = cplan_user_in(c, id, g_cg.self.ie_class_id, CPX_IE);
    if (p.chain && p.via == UC_INST && p.owner_ci == g_cg.self.ie_class_id) {
      t->mi = p.mi; t->recv_class = g_cg.self.ie_class_id;
      return 1;
    }
  }
  else if (recv >= 0 && !narrow && g_cg.self.inline_recv_expr && g_cg.self.inline_recv_class >= 0 &&
           !ty_is_object(repr_as_ty(c, recv)) && self_class_static_ci(c, recv) < 0 &&
           !(nt_is_const_ref_kind(nt_kind(nt, recv)))) {
    /* a poly arm (#2448): self is pre-bound to a cast of the boxed receiver,
       and the concrete class is supplied out of band */
    CallPlan q = cplan_user_in(c, id, g_cg.self.inline_recv_class, CPX_ARM);
    t->recv_class = g_cg.self.inline_recv_class;
    if (q.chain && q.via == UC_INST && q.owner_ci == g_cg.self.inline_recv_class) t->mi = q.mi;
    return 1;
  }
  else p = cplan_user(c, id);
  if (p.mi < 0) return 0;
  if (recv < 0) {
    Scope *encl = comp_scope_of(c, id);
    int ecls = encl ? encl->class_id : -1;
    /* a class body's own class methods come first (codegen's
       g_class_body_id); the plan asked them first too when the call is that
       body's (comp_cbody_call_mi) */
    /* (and a call in a top-level method spliced into a class body, a version entry's arm: self is the
       body's class, whose own class method of the name, where it has one, keeps the plain call) */
    int top_ok = ecls >= 0 || g_cg.self.class_body_id < 0 ||
                 (c->node_cbody[id] == g_cg.self.class_body_id && !(encl && encl->name)) ||
                 (encl && encl->name && !encl->is_cmethod &&
                  !cplan_has_method(c, id, g_cg.self.class_body_id, name, CT_CMETHOD));
    if (ecls >= 0 && p.via == UC_INST && p.chain && p.owner_ci == ecls) {
      /* a switch whose default is a top-level def or Object's method
         (cplan_self_root_override): the def is the free function the
         lookup names, Object's method no target of self's chain */
      int rcls = c->scopes[p.mi].class_id;
      if (rcls < 0 && c->scopes[p.mi].yields) return 0;   /* (its arms take the block as a proc) */
      if (rcls < 0) { t->mi = p.mi; return 1; }
      if (rcls == comp_core_class(c, CORE_OBJECT) && rcls != ecls) return 0;
      t->mi = p.mi; t->implicit_self = 1;
      if ((t->recv_class = inline_self_below(c, id, p.mi, ecls)) >= 0) t->self_below = 1;
      return 1;
    }
    if (ecls >= 0 && encl->is_cmethod && p.via == UC_CMETH && p.owner_ci == ecls &&
        c->scopes[p.mi].is_cmethod) {
      t->mi = p.mi;
      return 1;
    }
    if (ecls < 0 && g_cg.self.class_body_id >= 0 && p.via == UC_CMETH && p.owner_ci == g_cg.self.class_body_id &&
        emit_self_class_body(c, id) >= 0) {
      t->mi = p.mi; t->cm_class = g_cg.self.class_body_id;
      return 1;
    }
    if (top_ok && p.via == UC_TOP) { t->mi = p.mi; return 1; }
    if (top_ok && p.via == UC_INCLUDED) {
      if (!scope_uses_ivars(c, p.mi)) {
        t->mi = p.mi;
        if (c->scopes[p.mi].is_cmethod) t->cm_class = c->scopes[p.mi].class_id;
      }
      return 1;
    }
    return 0;
  }
  NodeKind rk = nt_kind(nt, recv);
  const char *cname = ((nt_is_const_ref_kind(rk)))
                      ? key_name(c, recv) : NULL;
  /* a class body's self is that class, as a constant naming it is */
  int bci = rk == NK_SelfNode ? class_body_self_ci(c, recv) : -1;
  if (narrow && !cname && bci < 0) {
    TyKind rt = repr_as_ty(c, recv);
    if (p.via == UC_INST && p.chain && ty_is_object(rt) && p.owner_ci == ty_object_class(rt)) {
      t->mi = p.mi; t->recv_class = p.owner_ci;
      return 1;
    }
    return 0;
  }
  /* (the class the node names: an alias's too) */
  int ci = cname ? const_node_class_index(c, recv) : bci >= 0 ? bci : self_class_static_ci(c, recv);
  if (p.via == UC_CMETH && !p.by_name && (cname || ci >= 0)) {
    if (ci >= 0 && p.owner_ci == ci) { t->mi = p.mi; t->cm_class = ci; return 1; }
    if (!narrow && cname && builtin_class_id(cname) && p.owner_ci == c->scopes[p.mi].class_id &&
        p.owner_ci != ci) {
      t->mi = p.mi; t->cm_class = p.owner_ci; t->cm_self_id = builtin_class_id(cname);
      return 1;
    }
    return 0;
  }
  if (ci < 0 && p.via == UC_INST && p.chain) {
    TyKind rt = repr_as_ty(c, recv);
    /* Object's method as the default of a switch on self's class
       (cplan_self_root_override): no target of the receiver's chain */
    int rcls = c->scopes[p.mi].class_id;
    if (rcls == comp_core_class(c, CORE_OBJECT) && rcls != p.owner_ci) return 0;
    if (ty_is_object(rt) && p.owner_ci == ty_object_class(rt)) {
      t->mi = p.mi; t->recv_class = p.owner_ci;
      return 1;
    }
  }
  return 0;
}

/* The call whose switch's default arm splices top-level def g_root_splice_mi
   (emit_root_arm_splice), read by the splice's entry; -1 otherwise */
static int g_root_splice_id = -1, g_root_splice_mi = -1;
int emit_inline_call_x(Compiler *c, int id, Buf *b, int indent, int as_expr) {
  if (g_plan_check) ucall_emitted(id);
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (!name) return 0;
  /* a `&.` call reaches its safe-navigation guard first, which re-enters
     here on the non-nil receiver (g_sn_skip): spliced ahead of the guard,
     the body ran on a nil receiver, where the call answers nil */
  if (sn_guard_pending(c, id)) return 0;
  InlineTarget it;
  int root_arm = g_root_splice_id == id;
  g_root_splice_id = -1;
  int served = root_arm || inline_target_plan(c, id, name, recv, 0, &it);
  if (root_arm) it = (InlineTarget){ .mi = g_root_splice_mi, .recv_class = -1, .cm_class = -1 };
  if (g_plan_check && served) cplan_served("inline-call");
  int mi = it.mi, recv_class = it.recv_class, cm_class = it.cm_class;
  int cm_self_id = it.cm_self_id, implicit_self = it.implicit_self;
  if (mi < 0) return 0;
  /* `fwd(args) { block }` where fwd just forwards `target(...)`: a literal
     block can't reach a real-function forwarder, so retarget to `target`
     with this call's args + block (target then splices the block normally). */
  {
    int blk0 = nt_ref(nt, id, "block");
    if (blk0 >= 0 && nt_kind(nt, blk0) == NK_BlockNode) {
      int t = cplan_forwarded_yield_target(c, mi);
      if (t >= 0) mi = t;
    }
  }
  Scope *m = &c->scopes[mi];
  if (!m->yields) return 0;
  if (reopen_self_defaults(c, mi) && !repr_self_handle(c, mi)) return 0;
  /* A block parameter a block of the body captures as a proc (`def m(&b) =
     list.map { |x| b.call(x) }` where map runs a real proc) needs a cell the
     splice has none of -- it names the caller's block only where it is
     spliced: the call runs the proc form, which takes the block as a proc */
  if (m->blk_param) {
    LocalVar *bl = scope_local(m, m->blk_param);
    int pf = bl && bl->is_cell ? scope_proc_form_of(c, mi) : -1;    if (pf >= 0 && proc_form_live(c, pf)) return 0;
  }
  /* A subclass overriding the method takes its own arm of the cls_id switch;
     splicing this body answered for every class with the base's method. The
     switch reaches this one through its proc-form clone. A bare call counts
     the overrides from the class whose method is being emitted, as the plain
     call does (emit_call_class's dispatch_cid): a base method spliced into a
     subclass's method runs with that subclass's self, whose descendants may
     share one implementation where the base's do not. Counted from the base,
     label_tag's `content_tag ..., &block` spliced into Label#render was left
     to the plain call, which named the yielding content_tag's function --
     one that is never emitted -- because another Base subclass takes
     content_tag from a module included after it. */
  int disp_cls = recv_class;
  if (implicit_self) {
    disp_cls = comp_scope_of(c, id)->class_id;
    if (g_cg.self.emitting_class_id >= 0 && disp_cls >= 0 && is_descendant(c, g_cg.self.emitting_class_id, disp_cls) &&
        g_cg.self.emitting_class_id != disp_cls) {
      disp_cls = g_cg.self.emitting_class_id;
      /* self is that subclass here, whose own method of the name is the one
         the call runs: the plan's target is the lookup from the class the
         body is written in (`relay(&b) = keep(&b)` inherited by a Child
         that overrides keep spliced the base's keep) */
      int own = cplan_method_target(c, id, disp_cls, name, 0, NULL);
      /* (compared as mi was found: past a forwarder a literal block is handed through) */
      int blk1 = nt_ref(nt, id, "block");
      if (own >= 0 && blk1 >= 0 && nt_kind(nt, blk1) == NK_BlockNode) {
        int t = cplan_forwarded_yield_target(c, own);
        if (t >= 0) own = t;
      }
      if (own >= 0 && own != mi) {
        if (!c->scopes[own].yields) return 0;
        mi = own;
        m = &c->scopes[mi];
      }
    }
  }
  if (takes_class_dispatch(c, id, mi, disp_cls, name)) return 0;
  /* a private or protected method refuses an outside receiver before its body
     is spliced in, as the plain call does */
  {
    Buf vb; memset(&vb, 0, sizeof vb);
    if (emit_vis_refusal(c, id, &vb)) {
      if (as_expr) buf_puts(b, vb.p);
      else { emit_indent(b, indent); buf_puts(b, vb.p); buf_puts(b, ";\n"); }
      free(vb.p);
      return 1;
    }
    free(vb.p);
    /* ... and a protected one whose owner is below the caller's class raises under the test of self, ahead of
       the body */
    if (as_expr ? g_pre != NULL : 1) emit_protected_self_closed_ahead(c, id, as_expr ? g_pre : b, as_expr ? g_indent : indent);
  }
  /* A `return` inside the yielding method used to bail here -- but a bailed
     block call falls back to a plain function call against a symbol that is
     never emitted (yielding methods have no standalone function), an
     undefined-symbol link error (doom's PlayerPhysics#each_nearby_linedef:
     an early `@map.linedefs.each { |ld| yield ld }; return` branch). Inline
     anyway, funneling the method's own returns to a per-inline exit label;
     the caller block spliced at yield sites is exempted by
     emit_block_invoke, which restores the real function's funnel. */
  int m_has_ret = scope_has_return(c, mi);
  int block = nt_ref(nt, id, "block");   /* may be -1: no block passed */
  /* the forwarded proc's C name: an enclosing proc form's parameter is as
     long as its Ruby name */
  Buf yprocbuf; memset(&yprocbuf, 0, sizeof yprocbuf);
  const char *fwd_yield_proc = NULL;
  int fwd_proc_expr = -1, fwd_proc_tmp = 0;
  int fwd_value = -1;   /* the block argument's value, for g_yield_proc_expr */
  /* `inner(&)` / `inner(&block)`: a BlockArgumentNode forwards the block
     active at this (already-inlined) site, not a fresh literal. */
  if (block >= 0 && nt_kind(nt, block) == NK_BlockArgumentNode) {
    /* A forwarded `&blk` whose blk is a real (materialized) proc local -- e.g.
       the enclosing method nil-checks its &block, so it can't be an inlined
       literal block -- has no block body to splice; the inlined callee's
       `yield` must call the proc instead. */
    int fexpr = nt_ref(nt, block, "expression");
    const char *pn = (fexpr >= 0 &&
                      nt_kind(nt, fexpr) == NK_LocalVariableReadNode)
                     ? nt_str(nt, fexpr, "name") : NULL;
    Scope *encl = pn ? comp_scope_of(c, id) : NULL;
    LocalVar *plv = encl ? scope_local(encl, pn) : NULL;
    /* Only an anonymous `&` or the enclosing method's own block parameter
       forwards the block this site runs under. Any other `&x` is a value --
       a proc read out of a list, a local -- even inside an inline that has a
       literal block: taken as a forward, `measure(&item)` inside Benchmark's
       bmbm spliced the user's block given to bmbm and ran it with no
       argument. */
    int fwd_encl = fexpr < 0 || (pn && g_cg.yield.block_param_name && sp_streq(pn, g_cg.yield.block_param_name));
    int no_encl = g_cg.yield.block_id < 0 || !fwd_encl;
    /* `def outer(&b); inner(&b); end`: the name is the ENCLOSING inlined
       method's own block parameter, which has no local of its own -- the
       inliner skips it as a virtual slot. It is the proc reference this
       inline is already running under, and reading it as a local named an
       undeclared `lv_b`. */
    if (g_cg.yield.block_id < 0 && pn && g_cg.yield.proc_ref &&
        g_cg.yield.block_param_name && sp_streq(pn, g_cg.yield.block_param_name)) {
      buf_puts(&yprocbuf, g_cg.yield.proc_ref);
      fwd_yield_proc = yprocbuf.p;
      if (g_cg.yield.proc_expr_ref == g_cg.yield.proc_ref) fwd_value = g_cg.yield.proc_expr;
    }
    /* The same forward at a site that has NO block and no proc either: the
       enclosing method was called blockless, so the callee's `yield` has
       nothing to run. Such a site is normally dead (`capture(&__blk) unless
       __blk.nil?`) but is emitted all the same, and reading the virtual
       parameter as a local named an undeclared lv_<blk> (#4477). */
    else if (g_cg.yield.block_id < 0 && pn && !g_cg.yield.proc_ref &&
             g_cg.yield.block_param_name && sp_streq(pn, g_cg.yield.block_param_name)) {
      /* nothing to forward: fall through with block = -1 below */
    }
    else if (no_encl && plv && plv->type == TY_PROC && !plv->is_cell) {
      buf_printf(&yprocbuf, "lv_%s", rename_local(pn));
      fwd_yield_proc = yprocbuf.p;
      fwd_value = fexpr;
    }
    /* Any other first-class callable passed with `&` -- a lambda literal, a
       `method(:m)`, a Proc read out of a container -- is hoisted into a temp
       and driven the same way; without this the splice found no block at all
       and the call answered nil (#3688). */
    else if (no_encl && fexpr >= 0 && !fwd_yield_proc) {
      TyKind fkt = repr_as_ty(c, fexpr);
      if (fkt == TY_PROC || fkt == TY_METHOD || fkt == TY_POLY) {
        fwd_proc_expr = fexpr;
        fwd_proc_tmp = ++g_tmp;
        buf_printf(&yprocbuf, "_t%d", fwd_proc_tmp);
        fwd_yield_proc = yprocbuf.p;
        fwd_value = fexpr;
      }
    }
    /* a proc value drives the yields; the site's own block is not this one */
    block = !fwd_encl && (fwd_yield_proc || block_arg_typed_nil(c, id)) ? -1 : g_cg.yield.block_id;
  }
  /* (past the budget the call runs the method's proc form; where that clone is not written -- none was made, or no
     call was found to run it (pf_settle_blk_cell_clones) -- the splice is the only code there is, and the table grows
     to hold it) */
  int pfm = scope_proc_form_of(c, mi);
  if ((g_ren.n + m->nlocals >= MAX_RENAME || nt_int(nt, id, "no_splice", 0)) && pfm >= 0 && proc_form_live(c, pfm)) {
    free(yprocbuf.p);
    return 0;
  }
  /* Pre-check: every body local must have an emittable type. Bail BEFORE
     writing anything (a mid-emit bail would leave an unbalanced `{`). */
  for (int i = 0; i < m->nlocals; i++) {
    LocalVar *lv = &m->locals[i];
    if (m->blk_param && lv->name && sp_streq(lv->name, m->blk_param)) continue;
    if (!is_scalar_ret(lv->type)) { free(yprocbuf.p); return 0; }
  }

  int tag = ++g_tmp;
  /* (the same call splicing the same method under the same block inside
     its own copy splices the same copy again at each depth: two such calls
     in a body made 2^depth copies before the depth bound. A yield to
     another block nests. A call that forwards `&block` keeps the bound:
     its proc-form call would name the splice's block parameter.) */
  int reenters = g_inline_depth >= SP_INLINE_DEPTH_MAX;
  int fwd_blk = nt_ref(nt, id, "block") >= 0 && nt_kind(nt, nt_ref(nt, id, "block")) == NK_BlockArgumentNode;
  for (int k = 0; k < g_inline_depth && !reenters && !fwd_blk; k++)
    reenters = g_inline_mi[k] == mi && g_inline_id[k] == id && g_inline_blk[k] == g_cg.yield.block_id;
  /* (a re-entry that has a proc form calls it, as an uninlined call does) */
  if (reenters && g_inline_depth < SP_INLINE_DEPTH_MAX && scope_proc_form_of(c, mi) >= 0) { free(yprocbuf.p); return 0; }
  if (reenters)
    unsupported_feature(c, id, "a method that uses its block (yield or block.call) and calls itself recursively (inlining cannot terminate; no standalone function to fall back to)");
  g_inline_mi[g_inline_depth] = mi; g_inline_id[g_inline_depth] = id; g_inline_blk[g_inline_depth] = g_cg.yield.block_id;
  /* --plan-check: the call is spliced from mi (observed at the call's own
     depth, before the body's) */
  if (g_plan_check) ucall_observe(c, id, mi, recv_class >= 0 ? recv_class : cm_class, 0);
  g_inline_depth++;
  /* this copy's own nodes start unbound (view_bind_park) */
  int parked = view_bind_park(c, m, id);
  int saved_nren = g_ren.n;
  CgYieldState sv_yield = g_cg.yield;
  CgSelfState sv_self = g_cg.self;
  CgLoopState sv_loop = g_cg.loop;
  int saved_block = sv_yield.block_id;
  int saved_low = g_cg.fn.current_scope_is_lowered;
  const char *saved_lbn = g_cg.fn.lowered_blk_name;
  /* Stack-local, not static: emit_inline_call_x recurses (a yielded block can
     call the same yielding method), and g_self points into this buffer. A
     shared static would be clobbered by the nested inline, so the outer frame's
     ensure/trailing-self would emit the inner receiver temp (undeclared here). */
  char selfbuf[64];
  char cm_selfbuf[32];   /* the class token an inlined class method's self names */
  /* Nested `yield` inside the block body should chain to the block that was
     active before this inline, not to the inner block. A forwarded block
     (`def run2(x, &b) = run(x, &b)`) with a yield-target entry is the block
     current here, and the fallback already names its own target, with the
     proc and lowered context its yields bind: they stay. Set to the block
     itself, its body's `yield` found no block (LocalJumpError). */
  int fwd_kept = block >= 0 && block == saved_block && g_ytgt_cur >= 0 &&
                 g_ytgt[g_ytgt_cur].blk == block;
  /* the caller's block context, before the lines below switch to the
     callee's: the receiver and the arguments are emitted under it */
  InlineBlockCtx caller_bc;
  inline_block_ctx_save(&caller_bc);
  if (!fwd_kept) {
    g_cg.yield.fallback = saved_block;
    g_cg.yield.fallback_nren = sv_yield.block_nren;
    g_cg.yield.fallback_param_name = sv_yield.block_owner_param_name;
  }
  /* a literal block yields to the block current here (a forwarded one keeps
     the target it was given where it was written) */
  int saved_ytgt_cur = g_ytgt_cur;
  int pushed_ytgt = yield_target_push(block, saved_block, sv_yield.block_param_name, saved_nren,
                                      sv_loop.brk_ser_var, sv_loop.brk_ensure_base);
  if (!fwd_kept) {
    g_cg.yield.blk_brk_fallback = sv_yield.block_brk_var;
    g_cg.yield.blk_brk_efallback = sv_yield.block_brk_ebase;
    g_cg.yield.lowered_fallback = g_cg.fn.current_scope_is_lowered;
    g_cg.yield.lowered_blk_fallback = g_cg.fn.lowered_blk_name;
    g_cg.yield.proc_ref_fallback = g_cg.yield.proc_ref;
    g_cg.yield.slot_ty_fallback = g_cg.yield.slot_ty;
    g_cg.yield.slot_handle_fallback = g_cg.yield.slot_handle;
  }
  g_cg.fn.current_scope_is_lowered = 0;
  g_cg.fn.lowered_blk_name = NULL;
  /* the block that was current keeps its own self one level out; a literal
     block written here runs under the self of this call site */
  if (block != saved_block) {
    g_cg.yield.self_fallback2 = sv_yield.self_fallback;
    g_cg.yield.self_deref_fallback2 = sv_yield.self_deref_fallback;
    g_cg.yield.emitting_class_fallback2 = sv_yield.emitting_class_fallback;
    g_cg.yield.ie_class_fallback2 = sv_yield.ie_class_fallback;
    g_cg.yield.self_fallback = g_cg.self.self;
    g_cg.yield.self_deref_fallback = g_cg.self.self_deref;
    /* captured here, BEFORE the receiver-context switch below, so it holds the
       caller's class for the spliced (caller-code) block body */
    g_cg.yield.emitting_class_fallback = g_cg.self.emitting_class_id;
    g_cg.yield.ie_class_fallback = g_cg.self.ie_class_id;
    g_cg.yield.proc_ref_fallback2 = sv_yield.proc_ref_fallback;
    g_cg.yield.slot_ty_fallback2 = sv_yield.slot_ty_fallback;
    g_cg.yield.slot_handle_fallback2 = sv_yield.slot_handle_fallback;
  }
  g_cg.yield.block_id = block;
  /* a forwarded outer block keeps ITS definition depth; a literal block is
     call-site code at the depth BEFORE this inline's renames */
  g_cg.yield.block_nren = (block == saved_block) ? sv_yield.block_nren : saved_nren;
  /* ... and, the same way, the &block name of the scope that owns it */
  g_cg.yield.block_owner_param_name = (block == saved_block) ? sv_yield.fallback_param_name : sv_yield.block_param_name;
  g_cg.yield.proc_ref = fwd_yield_proc;   /* NULL clears it for a normal inline */
  g_cg.yield.proc_expr = fwd_yield_proc ? fwd_value : -1;
  g_cg.yield.proc_expr_ref = fwd_yield_proc;
  g_cg.yield.slot_ty = TY_UNKNOWN; g_cg.yield.slot_handle = 0;  /* set to the inline's return type below */
  /* the literal block binds to THIS call site's break scope; a forwarded
     BlockArgumentNode block keeps its original definition-site scope */
  inline_block_brk_bind(block == saved_block);
  g_cg.yield.block_param_name = m->blk_param;
  BlockRetHome saved_brh = block_ret_home_enter(block, saved_block);
  /* The receiver, the `&callable` and the arguments below are call-site
     code, and run under the CALLER's block context, as they do under its
     self and class (deferred the same way further down) */
  InlineBlockCtx callee_bc;
  inline_block_ctx_save(&callee_bc);
  inline_block_ctx_restore(&caller_bc);

  if (as_expr) buf_puts(b, "({\n");
  else { emit_indent(b, indent); buf_puts(b, "{\n"); }
  if (nt_str(nt, id, "vis_enforce")) {
    CallPlan vpl = cplan_user(c, id);
    Buf vref_priv = {0}, vref_prot = {0};
    const LocalVar *vg = emit_vis_cell_guard_pair(c, id, &vpl, &vref_priv, &vref_prot);
    if (vg) {
      emit_indent(b, indent + 1);
      buf_puts(b, "if ("); emit_vis_cell_eq(c, vg, SP_VIS_PRIVATE, b);
      buf_printf(b, ") { (void)(%s); } else if (", vref_priv.p);
      emit_vis_cell_eq(c, vg, SP_VIS_PROTECTED, b);
      buf_printf(b, ") { (void)(%s); }\n", vref_prot.p);
      free(vref_priv.p); free(vref_prot.p);
    }
  }
  /* the `&callable` argument, evaluated once for the whole inlined body */
  if (fwd_proc_expr >= 0) {
    emit_indent(b, indent + 1);
    buf_printf(b, "sp_Proc *_t%d = ", fwd_proc_tmp);
    if (repr_as_ty(c, fwd_proc_expr) == TY_PROC) emit_expr(c, fwd_proc_expr, b);
    /* nil here is "no block", not a TypeError: see sp_poly_to_block */
    else { buf_puts(b, "sp_poly_to_block("); emit_boxed(c, fwd_proc_expr, b); buf_puts(b, ")"); }
    buf_printf(b, "; SP_GC_ROOT(_t%d);\n", fwd_proc_tmp);
  }
  /* The receiver-context switch (g_self / g_self_deref / g_emitting_class_id)
     is DEFERRED until after the argument binding below: those arg
     expressions are call-site code and must resolve against the caller's
     self and class. */
  const char *recv_self_deref = NULL;
  if ((recv >= 0 || it.self_below) && recv_class >= 0) {
    int self_is_val = c->classes[recv_class].is_value_type;
    int st = ++g_tmp;
    emit_indent(b, indent + 1);
    buf_printf(b, "sp_%s %s_t%d = ", c->classes[recv_class].c_name, self_is_val ? "" : "*", st);
    if (recv >= 0) emit_inline_receiver(c, mi, recv, b);
    else buf_printf(b, "(sp_%s *)%s", c->classes[recv_class].c_name, g_cg.self.self ? g_cg.self.self : "self");   /* (self_below: the arm's test proves it) */
    g_cg.self.inline_recv_expr = NULL; g_cg.self.inline_recv_class = -1;
    buf_puts(b, ";");
    /* Root it: for the whole inlined body this temp is the only handle on the
       receiver, and every ivar read in the body goes through it. The body
       allocates and so does the caller block spliced at each yield, so a
       receiver nothing else holds -- `make_ledger.each { churn }`, `Set#each`
       on a set the call itself built, or a local the block clears partway
       through -- was collected while the body still ran, and the walk stopped
       early: 25 of 200 turns on a plain release build, 1 of 200 under
       SPINEL_GC_STRESS=1, with no error either way.
       A value-type receiver is a struct copy that lives in the temp itself
       rather than behind it, so it must not be rooted; emit_gc_root_tmp
       declines it on its own account, and the test here is only so that the
       separating space is not emitted when it does. */
    if (!self_is_val) { buf_puts(b, " "); emit_gc_root_tmp(c, ty_object(recv_class), st, b); }
    buf_puts(b, "\n");
    snprintf(selfbuf, sizeof selfbuf, "_t%d", st);
    recv_self_deref = self_is_val ? "." : "->";
  }
  int din = indent + 1;

  int args = nt_ref(nt, id, "arguments");
  int argc = 0;
  const int *argv = args >= 0 ? nt_arr(nt, args, "arguments", &argc) : NULL;
  ArgLayout L;
  {
    int pargc = argc;
    if (nt_argv_kwh(nt, argv, argc) >= 0) pargc = argc - 1;
    arg_layout(c, m, argv, pargc, pargc < argc ? argv[pargc] : -1, 1, &L);
  }

  InlineMatchFrame frame = emit_inlined_locals(c, m, tag, b, din, fwd_yield_proc ? -2 : block, fwd_blk, argv, argc);

  char dflt_cm_self[32];
  const char *dflt_self = recv_self_deref ? selfbuf : NULL, *dflt_deref = recv_self_deref;
  if (!recv_self_deref && cm_class >= 0) {
    snprintf(dflt_cm_self, sizeof dflt_cm_self, "((sp_Class){%d})", cm_self_id ? cm_self_id : cm_class);
    dflt_self = dflt_cm_self;
  }
  InlDflt sv_dflt = inl_dflt_enter(m, g_ren.n, dflt_self, dflt_deref,
                                   recv_class >= 0 ? recv_class : cm_class);
  emit_inline_bind_params(c, m, id, argv, argc, &L, frame, saved_nren, din, b, NULL);
  arg_layout_free(&L);
  inl_dflt_leave(sv_dflt);
  /* the call-site code is bound: the body runs under the callee's block context */
  inline_block_ctx_restore(&callee_bc);
  /* a run-time undef of the name, read as the method's own entry would (emit_dedit_entry) */
  if (!dedit_on(c) || mi < 0) {}
  else if (recv_self_deref && sp_streq(recv_self_deref, "->")) {
    /* (and, a call from outside, the visibility an edit by a run-time name gave it: emit_dedit_inline_site) */
    if (recv >= 0) emit_dedit_inline_site(c, id, selfbuf, b);
    emit_dedit_entry(c, &c->scopes[mi], selfbuf, 1, b);
  }
  else if (!recv_self_deref && recv < 0 && cm_class < 0 && g_cg.self.self && g_cg.self.self_deref && sp_streq(g_cg.self.self_deref, "->") &&
           comp_scope_of(c, id) && !comp_scope_of(c, id)->is_cmethod && comp_scope_of(c, id)->class_id >= 0)
    emit_dedit_entry(c, &c->scopes[mi], g_cg.self.self, 1, b);

  /* Now switch into the RECEIVER's context for the method BODY. Both the
     self binding and the emitting-class must move together, and only here
     -- AFTER argument binding -- so that implicit-self references inside the
     body (`to_a` in `def map; to_a.map { |x| yield x }; end`) resolve
     against the receiver, while call-site arg expressions above stayed in
     the caller's context (a caller's attr_reader interpolated into a
     `fetch(key) { ... }` cache key must call the caller's method on the
     caller's self, not the receiver temp). Mirrors how a normal method-
     body emission sets g_self + g_emitting_class_id to its own object and
     class (codegen.c). */
  if (recv_self_deref) {
    g_cg.self.self = selfbuf;
    g_cg.self.self_deref = recv_self_deref;
  }
  if (recv_class >= 0) g_cg.self.emitting_class_id = recv_class;
  /* A class method's body inlined into another class's method: its bare `new`
     asks g_emitting_class_id, which was still the HOST's. `Http.start { }`
     from `Fetch#go` built a Fetch -- clang refused on the pointer type, and two
     layout-compatible classes would have got the wrong object silently
     (#4430). The instance branch above has always set this; the class-method
     branch set only `mi`. */
  else if (cm_class >= 0) {
    g_cg.self.emitting_class_id = cm_class;
    /* and `self` in that body is the CLASS, the way the method's own function
       spells it -- not the host's instance. `yield self.new` from the same
       shape was refused as `initializing 'sp_Class' with 'sp_Fetch *'`. */
    snprintf(cm_selfbuf, sizeof cm_selfbuf, "((sp_Class){%d})", cm_self_id ? cm_self_id : cm_class);
    g_cg.self.self = cm_selfbuf;
    g_cg.self.self_deref = NULL;
  }

  /* per-inline return funnel (stack storage: the inliner recurses, and the
     saved outer label pointer must stay valid across a nested inline). */
  char inl_lbl[32];
  const char *sv_prl = g_cg.fn.method_pr_label, *sv_prv = g_cg.fn.method_pr_var;
  TyKind sv_prt = g_cg.fn.ret_type; int sv_prh = g_cg.fn.ret_handle;
  int sv_prexc = g_cg.fn.method_pr_exc_depth, sv_prrsc = g_cg.fn.method_pr_rescue_depth;
  int sv_prens = g_cg.fn.method_pr_ensure_depth;
  if (as_expr) {
    /* Use a result var so the tail uses assignment, not `return`, in the
       GCC statement-expression ({ ... result_var; }) context. */
    Repr rr = repr_of(c, id);
    TyKind rt = rr.as_ty;
    int rt_h = (rt == TY_STRING);
    if (fwd_yield_proc) { g_cg.yield.slot_ty = rt; g_cg.yield.slot_handle = rt_h; }  /* value-position yield unboxes to this */
    int rtag = ++g_tmp;
    char rvbuf[32]; snprintf(rvbuf, sizeof rvbuf, "_t%d", rtag);
    /* the callee's nullable Integer / Float answer is its oint */
    Repr result = repr_result_slot(c, id, rt, rt_h, m);
    /* (also where no route reads the method's value, an_unread_returns, and this site does all the same, as a
       break's wrapper takes the no-break answer: the body's tail is what it is) */
    if (result.kind != RK_OPT && oint_kind(rt) && m && m->ret_unread && m->ret_nullable_int && rt == m->ret) {
      result.kind = RK_OPT; result.opt_producer = 1; result.may_nil = 1;
    }
    int ro = result.kind == RK_OPT;
    emit_indent(b, din); emit_result_ctype(c, result, b);
    /* a value-type object is a struct, whose zero is `{0}`, not NULL */
    buf_printf(b, " _t%d = %s;\n", rtag, ro ? oint_nil(rt) : comp_ty_value_obj(c, rt) ? "{0}" : default_value_from_compiler(c, rt));
    const char *sv_rv = g_cg.fn.res.var; g_cg.fn.res.var = rvbuf;
    int sp = g_cg.fn.res.poly; g_cg.fn.res.poly = (rr.kind == RK_BOXED);
    int sv_ro = g_cg.fn.res.oint; g_cg.fn.res.oint = ro;
    int sv_rro = g_cg.fn.ret_oint;
    /* g_result_ty is the slot type a tail statement reads to pick its own
       nil (a bare `nil` feeding a nullable Integer/Float slot,
       #4692-class): every OTHER place that sets g_result_var (begin/rescue)
       keeps it in sync, and this inliner did not, so a body whose only
       fall-through value was a literal `nil` (find_index's "not found" arm)
       read whatever g_result_ty happened to hold from an outer, unrelated
       context and picked that type's default instead of this call's. */
    TyKind sv_rty = g_cg.fn.res.ty; int sv_rh = g_cg.fn.res.handle;
    g_cg.fn.res.ty = rt; g_cg.fn.res.handle = rt_h;
    if (m_has_ret) {
      /* Only a new return target changes the return representation.
         A yield-only inline still returns through its caller's slot. */
      g_cg.fn.ret_oint = ro;
      snprintf(inl_lbl, sizeof inl_lbl, "_yret%d", tag);
      g_cg.fn.method_pr_label = inl_lbl; g_cg.fn.method_pr_var = rvbuf; g_cg.fn.ret_type = rt; g_cg.fn.ret_handle = rt_h;
      g_cg.fn.method_pr_exc_depth = g_cg.fn.exc_frame_depth; g_cg.fn.method_pr_rescue_depth = g_cg.fn.rescue_save_depth;
      g_cg.fn.method_pr_ensure_depth = g_cg.fn.ensure_depth;
      /* body in its own scope: the funnel goto then EXITS the scopes of any
         cleanup-attributed GC roots the body declares (legal, cleanups run)
         instead of jumping over them in the same scope (a C error). */
      emit_indent(b, din); buf_puts(b, "{\n");
    }
    emit_stmts_tail(c, m->body, b, m_has_ret ? din + 1 : din);
    if (m_has_ret) {
      g_cg.fn.method_pr_label = sv_prl; g_cg.fn.method_pr_var = sv_prv; g_cg.fn.ret_type = sv_prt; g_cg.fn.ret_handle = sv_prh;
      g_cg.fn.method_pr_exc_depth = sv_prexc; g_cg.fn.method_pr_rescue_depth = sv_prrsc;
      g_cg.fn.method_pr_ensure_depth = sv_prens;
      emit_indent(b, din); buf_puts(b, "}\n");
      emit_indent(b, din); buf_printf(b, "_yret%d: ;\n", tag);
    }
    g_cg.fn.res.var = sv_rv; g_cg.fn.res.poly = sp; g_cg.fn.res.ty = sv_rty; g_cg.fn.res.handle = sv_rh; g_cg.fn.res.oint = sv_ro; g_cg.fn.ret_oint = sv_rro;
    /* the frame answers in the call's form (node_is_oint), whatever form
       the callee's slot took */
    int co = oint_kind(rt) && repr_opt_producer(c, id);
    emit_indent(b, din);
    /* (a value no route reads, which a break's wrapper takes all the same: its nil is no operand) */
    if (ro && !co && m->ret_unread && rt == m->ret) buf_printf(b, "_t%d.v;\n", rtag);
    else if (ro && !co) buf_printf(b, "%s(_t%d);\n", oint_arg(rt), rtag);
    else if (!ro && co) buf_printf(b, "%s(_t%d);\n", oint_of(rt), rtag);
    else if (rt_h && call_handle_read_as_bytes(c, id))
      buf_printf(b, "sp_strbuf_read(_t%d);\n", rtag);
    else buf_printf(b, "_t%d;\n", rtag);
  }
  else {
    if (m_has_ret) {
      snprintf(inl_lbl, sizeof inl_lbl, "_yret%d", tag);
      g_cg.fn.method_pr_label = inl_lbl; g_cg.fn.method_pr_var = NULL;
      g_cg.fn.method_pr_exc_depth = g_cg.fn.exc_frame_depth; g_cg.fn.method_pr_rescue_depth = g_cg.fn.rescue_save_depth;
      g_cg.fn.method_pr_ensure_depth = g_cg.fn.ensure_depth;
      emit_indent(b, din); buf_puts(b, "{\n");   /* see expr-path comment */
    }
    emit_stmts(c, m->body, b, m_has_ret ? din + 1 : din);
    if (m_has_ret) {
      g_cg.fn.method_pr_label = sv_prl; g_cg.fn.method_pr_var = sv_prv;
      g_cg.fn.method_pr_exc_depth = sv_prexc; g_cg.fn.method_pr_rescue_depth = sv_prrsc;
      g_cg.fn.method_pr_ensure_depth = sv_prens;
      emit_indent(b, din); buf_puts(b, "}\n");
      emit_indent(b, din); buf_printf(b, "_yret%d: ;\n", tag);
    }
  }
  if (as_expr) { emit_indent(b, indent); buf_puts(b, "})"); }
  else { emit_indent(b, indent); buf_puts(b, "}\n"); }

  g_ren.n = saved_nren;
  block_ret_home_leave(block, saved_brh);
  yield_target_pop(pushed_ytgt, saved_ytgt_cur);
  g_cg.yield = sv_yield;
  g_cg.self = sv_self;
  g_cg.loop = sv_loop;
  g_cg.fn.current_scope_is_lowered = saved_low;
  g_cg.fn.lowered_blk_name = saved_lbn;
  view_bind_unpark(c, parked);
  if (g_inline_depth > 0) g_inline_depth--;
  free(yprocbuf.p);
  return 1;
}

/* See codegen_internal.h. */
int emit_root_arm_splice(Compiler *c, int id, int mi, Repr slot, int rtmp, Buf *b) {
  int value = is_scalar_ret(slot.ty);
  Buf pre = {0}, body = {0};
  CgPre sv_pre = cg_pre_enter(&pre, g_indent + 1);
  int v = value ? view_push(c, id, slot.as_ty) : -1;
  g_root_splice_id = id; g_root_splice_mi = mi;
  int ok = emit_inline_call_x(c, id, &body, g_indent + 1, value);
  g_root_splice_id = -1;
  Repr from = repr_of(c, id);
  int opt = oint_kind(slot.as_ty) && repr_opt_producer(c, id);
  int bytes = slot.as_ty == TY_STRING && call_handle_read_as_bytes(c, id);
  if (v >= 0) view_pop(c, v);
  cg_pre_leave(sv_pre);
  if (ok && value && (from.kind == RK_BOXED) != (slot.kind == RK_BOXED)) ok = 0;
  if (ok) {
    buf_puts(b, "{ ");
    if (pre.p) buf_puts(b, pre.p);
    if (!value) buf_printf(b, "%s _t%d = 0; ", body.p, rtmp);
    else {
      buf_printf(b, "_t%d = ", rtmp);
      if (ty_is_string(slot.as_ty)) buf_printf(b, "%s%s%s", str_face_conv_open(!bytes, slot.handle), body.p, str_face_conv_close(!bytes, slot.handle));
      else if (opt && slot.kind != RK_OPT) buf_printf(b, "%s(%s)", oint_arg(slot.as_ty), body.p);
      else if (!opt && slot.kind == RK_OPT) buf_printf(b, "%s(%s)", oint_of(slot.as_ty), body.p);
      else buf_puts(b, body.p);
      buf_puts(b, "; ");
    }
    buf_puts(b, "break; }");
  }
  free(pre.p); free(body.p);
  return ok;
}

int emit_inline_call(Compiler *c, int id, Buf *b, int indent) {
  return emit_inline_call_x(c, id, b, indent, 0);
}

/* Does `node`, a `yield` or a call of the method's own block (`b.call`) as
   this splice emits it, run a literal block that leaves only by a jump
   (block_leaving_jump: no `next` hands it a value), so that it never
   produces a value here? A consumer runs such a node for its
   effect and keeps its own nil, whatever type the node itself was given:
   the node is typed for every site of its method, this answer for one. */
int yield_hands_no_value(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  int n = nt_paren_single(nt, node);
  if (g_cg.yield.proc_ref || (nt_kind(nt, n) != NK_YieldNode && !is_block_call(c, n))) return 0;
  if (nt_kind(nt, g_cg.yield.block_id) != NK_BlockNode) return 0;
  return block_leaving_jump(c, g_cg.yield.block_id) >= 0;
}
/* Both forms call the current inline's block parameter. A generator's
   yielder has its own Fiber.yield path when splicing a supplied block. */
static int current_block_call(Compiler *c, int id, int supplied) {
  const NodeTable *nt = c->nt;
  const char *param = g_cg.yield.block_param_name;
  if (!param || !param[0] || nt_kind(nt, id) != NK_CallNode) return 0;
  const char *name = nt_str(nt, id, "name");
  if (!name || !(supplied ? is_call_or_yield(name) : is_call_alias(name))) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || nt_kind(nt, recv) != NK_LocalVariableReadNode) return 0;
  const char *rn = nt_str(nt, recv, "name");
  if (supplied && g_cg.fn.yielder_name && rn && sp_streq(rn, g_cg.fn.yielder_name)) return 0;
  /* (a redefined Proc#call or `[]` is sent to the forwarded Proc, not run as the parameter's native call) */
  if (!supplied && comp_proc_method_redefined(c, name)) return 0;
  return rn && sp_streq(rn, param);
}

int is_block_call(Compiler *c, int id) {
  return g_cg.yield.block_id >= 0 && current_block_call(c, id, 1);
}

/* Without a spliced block the parameter is a forwarded Proc or nil. */
int is_blockless_block_param_call(Compiler *c, int id) {
  return g_cg.yield.block_id < 0 && current_block_call(c, id, 0);
}

/* The method name CRuby's NoMethodError names for such a call on nil:
   `b.()` is sugar for `b.call`, `b[x]` is its own method, and a `b.yield`
   was renamed to `call` by inference but keeps what it was written as. */
const char *blockless_block_param_call_name(Compiler *c, int id) {
  const char *nm = nt_str(c->nt, id, "name");
  const char *wn = nt_str(c->nt, id, "written_name");
  return is_aref_name(nm) ? "[]" : wn ? wn : "call";
}

/* A missing &block is a nil receiver. Use the ordinary missing-method
   path so argument effects and NoMethodError#args agree in both forms. */
void emit_missing_block_call(Compiler *c, int id, Buf *b) {
  const char *name = blockless_block_param_call_name(c, id);
  if (nt_ref(c->nt, id, "arguments") < 0 && nt_ref(c->nt, id, "block") < 0) {
    buf_printf(b, "sp_nil_recv_raise(\"%s\"); ", name);
    return;
  }
  int tr = ++g_tmp;
  buf_printf(b, "sp_RbVal _t%d = sp_box_nil(); ", tr);
  emit_held_receiver_nomethod(c, id, name, 0, tr, b);
}

/* A lowered method keeps its block in the synthetic __yblk__ Proc. */
void emit_lowered_yield(Compiler *c, int id, Buf *b) {
  int argc;
  const int *argv = nt_call_args(c->nt, id, &argc);
  Buf ref = {0};
  emit_yblk_ref(&ref);
  emit_proc_yield(c, ref.p ? ref.p : "NULL", argc, argv, b);
  free(ref.p);
}

static TyKind builtin_yield_self_pair(Compiler *c, int arg, int *item_step);
/* The call of a block proc `ref` with the yielded args. A splat, or a
   trailing `**h` that passes nothing when empty, makes the count dynamic:
   the args are collected into an array and spread at run time. */
void emit_proc_yield(Compiler *c, const char *ref, int yargc, const int *yargv, Buf *b) {
  int pf_src = 0;   /* the proc form whose own block this yields to, + 1 */
  /* a proc form's own block: the blocks its source method's calls pass */
  { Scope *ys = yargc > 0 ? comp_scope_of(c, yargv[0]) : NULL;
    if (ref && ys && ys->is_proc_form && ys->blk_param && !strncmp(ref, "lv_", 3) && sp_streq(ref + 3, ys->blk_param))
      pf_src = (int)(ys - c->scopes) + 1; }
  if (call_args_need_spread(c->nt, yargv, yargc)) {
    char kwp[24];
    int ta = emit_spread_args_kw(c, yargv, yargc, kwp, sizeof kwp);
    buf_printf(b, "sp_proc_yield_spread(%s, sp_box_poly_array(_t%d), %s)", ref, ta, kwp);
    return;
  }
  /* (a builtin that hands its block every value of a step of a receiver
     known only at run time, builtin_yield_self_pair, forwarding the step
     it took to the program's block: a step that yielded several values
     is spread into them, as the block binds the values of an
     Enumerator's step) */
  {
    int item = 0;
    TyKind st = yargc == 1 && nt_kind(c->nt, yargv[0]) == NK_LocalVariableReadNode
                ? builtin_yield_self_pair(c, yargv[0], &item) : TY_UNKNOWN;
    if (st != TY_UNKNOWN && !item) {
      /* (the generator's pack of the step's values, or its empty step:
         told apart by the value itself, where the receiver is out of
         reach in the block's Proc) */
      Buf vb; memset(&vb, 0, sizeof vb);
      emit_boxed(c, yargv[0], &vb);
      const char *v = vb.p ? vb.p : "sp_box_nil()";
      buf_printf(b, "(sp_yielded_packed(SP_PAIR_PACKED, %s) ? (void)sp_proc_yield_spread(%s, sp_box_poly_array(sp_yielded_args(SP_PAIR_PACKED, %s)), 1) : (void)",
                 v, ref, v);
      free(vb.p);
      buf_printf(b, "sp_proc_yield(%s, ", ref);
      c->proc_arg_src = pf_src;
      emit_proc_call_args(c, -1, yargc, yargv, b, 1);
      buf_puts(b, ")");
      return;
    }
  }
  int empty_tmp = g_cg.loop.enum_item_empty_tmp > 0 && yargc == 1 ? g_cg.loop.enum_item_empty_tmp : 0;
  if (empty_tmp) buf_printf(b, "(_t%d ? sp_proc_yield(%s, 0, NULL) : ", empty_tmp, ref);
  buf_printf(b, "sp_proc_yield(%s, ", ref);
  c->proc_arg_src = pf_src;
  emit_proc_call_args(c, -1, yargc, yargv, b, 1);
  if (empty_tmp) buf_puts(b, ")");
}

static const char *used_block_param(Compiler *c, int block) {
  int pn = proc_params_node(c, block), bp = pn >= 0 ? nt_ref(c->nt, pn, "block") : -1;
  const char *name = nt_kind(c->nt, bp) == NK_BlockParameterNode ? nt_str(c->nt, bp, "name") : NULL;
  return name && subtree_reads_local(c->nt, proc_body_node(c, block), name) ? name : NULL;
}
/* Forwarded literals and unsupported nested inline captures keep the base path. */
static int call_literal_block(Compiler *c, int site) {
  int block = nt_kind(c->nt, site) == NK_CallNode ? nt_ref(c->nt, site, "block") : -1;
  /* (a block that breaks, but for the call the break wrapper around it
     catches, emit_brk_wrapped_call: its Proc carries the wrapper's home) */
  if (nt_kind(c->nt, block) != NK_BlockNode ||
      (vp_first_jump(c->nt, proc_body_node(c, block), VJ_BREAK) >= 0 && g_cg.loop.brk_skip_id != site)) return -1;
  int n = 0, *ids = nt_subtree_ids((NodeTable *)c->nt, &block, 1, &n), nested = 0;
  for (int i = 0; i < n; i++)
    if (nt_kind(c->nt, ids[i]) == NK_CallNode && call_targets_yielding_method(c, ids[i]) &&
        used_block_param(c, nt_ref(c->nt, ids[i], "block"))) nested = 1;
  free(ids);
  return nested ? -1 : block;
}

/* Emit a call to the forwarded real-proc block (g_yield_proc_ref) with the
   given args -- shared by `yield` and `<blk>.call` inside a method inlined with
   a forwarded materialized proc. as_expr=0 emits a statement (value discarded);
   as_expr=1 emits a value expression, unboxed to result_ty when concrete.
   sp_proc_call returns a raw carrier; the poly result rides _sp_proc_poly_ret. */
void emit_yield_proc_call_h(Compiler *c, int site, TyKind result_ty, int result_h, Buf *b, int indent, int as_expr) {
  const NodeTable *nt = c->nt;
  int yargc; const int *yargv = nt_call_args(nt, site, &yargc);
  int literal = call_literal_block(c, site), ks[16], nk = literal >= 0 ? pivs_callables(c, site, ks, 16) : 0;
  int needed = nk < 0;
  for (int i = 0; i < nk; i++) needed |= proc_body_node(c, ks[i]) < 0 || used_block_param(c, ks[i]) != NULL;
  if (proc_body_node(c, g_cg.yield.proc_expr) >= 0) needed = used_block_param(c, g_cg.yield.proc_expr) != NULL;
  int blk = needed ? literal : -1;
  /* (also a forwarded proc's `blk&.call`: a super into a block-taking
     parent drives its yields through the caller's &blk, which is nil
     when the caller got no block) */
  if (nt_safe_nav(nt, site) && g_cg.arm.sn_skip != site) {
    int receiver = nt_ref(nt, site, "receiver"), rv = view_push(c, receiver, TY_PROC);
    int slot = view_bind(receiver, "%s", g_cg.yield.proc_ref);
    int view = view_push(c, site, as_expr ? result_ty : TY_POLY);
    int guarded = emit_call_safe_nav_arms(c, site, b, nt, nt_str(nt, site, "name"), receiver);
    view_pop(c, view);
    view_unbind(slot); view_pop(c, rv);
    if (guarded) { if (!as_expr) buf_puts(b, ";\n"); return; }
  }
  Buf recv = {0};
  /* (a `b.call` on the spliced method's block parameter at a site with no block runs the proc forwarded to it, a
     real proc that is nil where the caller had no block: the call raises NoMethodError then, as `nil.call` does,
     where a `yield` raises LocalJumpError. Whether it may be nil is the forwarding call's fact, the splice's
     (an_fwd_block_may_be_nil), unless a `&.` arm around the site has tested it already) */
  int fwd = inline_splice_call();
  int fwd_may_nil = g_cg.arm.sn_skip != site && fwd >= 0 && is_blockless_block_param_call(c, site) && an_fwd_block_may_be_nil(c, fwd);
  if (literal >= 0 || fwd_may_nil) {
    buf_puts(&recv, "sp_proc_recv(");
    if (g_cg.arm.sn_skip == site) emit_expr(c, nt_ref(nt, site, "receiver"), &recv);
    else buf_puts(&recv, g_cg.yield.proc_ref);
    buf_printf(&recv, ", \"%s\")", blockless_block_param_call_name(c, site));
  }
  const char *ref = recv.p ? recv.p : g_cg.yield.proc_ref;
  if (!as_expr && blk < 0) {
    emit_indent(b, indent);
    emit_proc_yield(c, ref, yargc, yargv, b);
    buf_puts(b, ";\n");
    free(recv.p);
    return;
  }
  Buf cb; memset(&cb, 0, sizeof cb);
  buf_puts(&cb, "((void)");
  if (blk >= 0) {
    Buf ab; memset(&ab, 0, sizeof ab);
    char kwp[24];
    int spread = call_args_need_spread(nt, yargv, yargc);
    int ta = spread ? emit_spread_args_kw(c, yargv, yargc, kwp, sizeof kwp) : -1;
    if (!spread) emit_proc_call_args(c, site, yargc, yargv, &ab, 1);
    int t = hoist_block_proc(c, blk);
    buf_printf(&cb, "%s(%s, _t%d, ", spread ? "sp_proc_call_spread_blk" : "sp_proc_call_blk", ref, t);
    if (spread) buf_printf(&cb, "sp_box_poly_array(_t%d), %s)", ta, kwp);
    else buf_puts(&cb, ab.p);
    free(ab.p);
  }
  else emit_proc_yield(c, ref, yargc, yargv, &cb);
  free(recv.p);
  buf_puts(&cb, ", _sp_proc_poly_ret)");
  if (!as_expr) {
    emit_indent(b, indent); buf_puts(b, cb.p); buf_puts(b, ";\n");
    free(cb.p);
    return;
  }
  /* The result rides a single global, so two yields in one expression race:
     C does not sequence a call's arguments, and `yield(1) + yield(2)` could
     run both calls before either read _sp_proc_poly_ret. Capture each into
     its own temp in the statement prelude, where the call and the read stay
     adjacent. (#3399) */
  if (g_pre) {
    int yt = ++g_tmp;
    emit_indent(g_pre, g_indent);
    emit_root_rbval(g_pre, yt, cb.p, "\n");
    char tref[24]; snprintf(tref, sizeof tref, "_t%d", yt);
    if (ty_is_untyped(result_ty)) buf_puts(b, tref);
    else emit_unbox_repr(c, repr_rendered(c, result_ty, result_h), tref, b);
    free(cb.p);
    return;
  }
  if (ty_is_untyped(result_ty)) buf_puts(b, cb.p ? cb.p : "");
  else emit_unbox_repr(c, repr_rendered(c, result_ty, result_h), cb.p ? cb.p : "", b);
  free(cb.p);
}

void emit_yield_proc_call(Compiler *c, int site, TyKind result_ty, Buf *b, int indent, int as_expr) {
  emit_yield_proc_call_h(c, site, result_ty, 0, b, indent, as_expr);
}

/* Expand the active block's body, binding its params to the given call
   args. Shared by YieldNode and `block.call`. `as_expr` wraps in ({...}). */
/* Emit a block-arg source node coerced to the block param's slot type,
   mirroring the box/unbox handling of the requireds binding arm. */
/* True when the literal keys of the yielded keyword hash `ykw` do not come in
   the order the keyword params of block `blk` bind them, as kwh_out_of_order
   judges a method's: one names a param ahead of an earlier key's, or the one
   before it again, or a param after a key the `**kw` rest takes. */
static int ykw_out_of_order(Compiler *c, int blk, int ykw) {
  const NodeTable *nt = c->nt;
  int nkw = 0; while (block_keyword_name(c, blk, nkw)) nkw++;
  int en = 0; const int *el = nt_arr(nt, ykw, "elements", &en);
  int last = -1;
  for (int e = 0; e < en; e++) {
    int key = nt_ref(nt, el[e], "key");
    if (nt_kind(nt, el[e]) != NK_AssocNode || nt_kind(nt, key) != NK_SymbolNode) continue;
    const char *kn = nt_str(nt, key, "value");
    int at = nkw;
    for (int ki = 0; ki < nkw; ki++)
      if (sp_streq(nt_wname(nt, block_keyword_node(c, blk, ki)), kn)) { at = ki; break; }
    if (at < last || (at == last && at < nkw)) return 1;
    last = at;
  }
  return 0;
}

static void emit_block_arg_coerced_h(Compiler *c, int node, TyKind ot, int ot_h, Buf *b);
/* the same into parameter slot `lv`: one that holds its nil takes the oint */
static void emit_block_arg_coerced_lv(Compiler *c, int node, LocalVar *lv, TyKind ot, Buf *b) {
  if (lv && slot_is_oint(lv)) emit_oint_expr(c, node, lv->type, b);
  else {
    int ot_h = (lv && ot == lv->type) ? repr_of_slot(c, lv).handle : 0;
    emit_block_arg_coerced_h(c, node, ot, ot_h, b);
  }
}
/* the yield being emitted in value position is wanted as an oint (set by
   the yield emitter, consumed by emit_block_invoke) */
static void emit_block_arg_coerced_h(Compiler *c, int node, TyKind ot, int ot_h, Buf *b) {
  Repr ar = repr_of(c, node);
  TyKind at = ar.as_ty;
  /* an empty `{}` / `[]` stays untyped, and emit_boxed gives it the poly form */
  NodeKind nk = nt_kind(c->nt, node);
  int empty_lit = 0;
  if (at == TY_UNKNOWN && (nk == NK_HashNode || nk == NK_ArrayNode)) {
    nt_arr(c->nt, node, "elements", &empty_lit);
    empty_lit = empty_lit == 0;
  }
  if (ot == TY_POLY && ((ar.kind != RK_BOXED && at != TY_UNKNOWN) || empty_lit)) emit_boxed(c, node, b);
  /* a literal nil into an Integer or a Float parameter (one
     block_settle_types kept nullable, bs_join_val) is the slot's own nil,
     not the 0 it emits as; so is one into a Symbol or a Class parameter,
     whose nil is (sp_sym)-1 (0 is the first Symbol literal) or SP_CLASS_NIL */
  else if (nk == NK_NilNode && oint_kind(ot)) buf_puts(b, oint_nil(ot));
  else if (nk == NK_NilNode && (ot == TY_SYMBOL || ot == TY_CLASS)) buf_puts(b, default_value(ot));
  /* an untyped value (a call no class answers, which raises NoMethodError
     before it binds anything) or a void one (a call that raises, as a
     pruned method's body does) into a typed parameter: the raise, and the
     slot's own value after it, as any typed store takes it */
  else if ((ty_is_unknown_or_void(at)) && !empty_lit && ot != TY_POLY && ot != TY_UNKNOWN && ot != TY_VOID)
    emit_unresolved_into(c, node, repr_rendered(c, ot, ot_h), b);
  /* and so is a boxed nil: under --int-overflow=promote an Integer slot
     that can hold nil (an ivar, a local, a method's parameter) is widened
     to the box, while a block parameter it feeds keeps its Integer type,
     and `.v.i` read the 0 under the nil tag, so `y(@u) { |a| a }` bound
     0 for a nil @u */
  else if (ar.kind == RK_BOXED && !ty_is_untyped(ot)) {
    Buf t; memset(&t, 0, sizeof t); emit_expr(c, node, &t);
    /* a parameter slot holding its nil took the oint above
       (emit_block_arg_coerced_lv); this one is plain: the value, a nil
       raised (the analysis said none reaches it) rather than read as 0 */
    if (oint_kind(ot)) emit_unbox_text(c, ot, t.p ? t.p : "", b);
    else emit_unbox_nilable_repr(c, repr_rendered(c, ot, ot_h), t.p ? t.p : "", b);
    free(t.p);
  }
  /* a String into a parameter whose slot holds a String handle takes the
     handle face */
  else if (ot_h && at == TY_STRING) emit_str_form_handle(c, node, b);
  /* an Integer into a parameter a write in the block widened to a Bignum
     (`|n| ... n = 1 << 70`): the value as a Bignum */
  else if (ot == TY_BIGINT && at == TY_INT && ar.kind != RK_BOXED) {
    buf_puts(b, "sp_bigint_new_int(");
    emit_expr(c, node, b);
    buf_puts(b, ")");
  }
  /* an object of a class below the parameter's: the store spells the cast
     (not every value: a nil-typed one into a plain Integer slot would take
     an oint's nil there) */
  else if (ar.kind != RK_BOXED && slot_takes_subclass(c, ot, at)) emit_expr_slot(c, node, ot, b);
  else emit_expr(c, node, b);
}

/* A tail CALL whose STATEMENT form drops the value the splice is read for:
   tap/then/yield_self answer the receiver or the block's value, and an
   iterator that answers its receiver cannot re-read a computed one. The
   method-tail path already routes both to the value path (codegen_stmt.c);
   a spliced block's tail needed the same, or the statement expression took
   whatever the last emitted statement happened to leave (#4155). */
int call_targets_yielding_method(Compiler *c, int id);
/* Does call id's `&` argument raise TypeError, its type no block
   (cplan_block_arg's CB_RAISE)? */
static int block_tail_arg_raises(Compiler *c, int id) {
  const char *cn;
  int blk = nt_ref(c->nt, id, "block");
  return blk >= 0 && nt_kind(c->nt, blk) == NK_BlockArgumentNode && cplan_block_arg(c, id, &cn) == CB_RAISE;
}
enum {
  BTV_STR_MUT    = 1 << 0,
  BTV_ARR_ADD    = 1 << 1,
  BTV_ARR_CLEAR  = 1 << 2,
  BTV_HASH_STORE = 1 << 3,
  BTV_ASET       = 1 << 4
};

static uint8_t block_tail_mutator_flags(const char *s) {
  static const IterNameRow T[] = {
    {"concat",  0, BTV_STR_MUT | BTV_ARR_ADD},
    {"replace", 0, BTV_STR_MUT},
    {"insert",  0, BTV_STR_MUT | BTV_ARR_ADD},
    {"prepend", 0, BTV_STR_MUT | BTV_ARR_ADD},
    {"push",    0, BTV_ARR_ADD},
    {"append",  0, BTV_ARR_ADD},
    {"<<",      0, BTV_STR_MUT | BTV_ARR_ADD},
    {"unshift", 0, BTV_ARR_ADD},
    {"clear",   0, BTV_ARR_CLEAR},
    {"store",   0, BTV_HASH_STORE},
    {"[]=",     0, BTV_ASET},
  };
  const IterNameRow *r = ITER_ROW_FIND(T, s);
  return r ? r->flags : 0;
}

/* Is the tail `id` a write of a String to a variable (a local, an
   instance, global or class variable, a constant), whose statement form's
   value is the variable's handle? */
static int block_tail_writes_string_var(Compiler *c, int id) {
  NodeKind k = nt_kind(c->nt, id);
  if (k != NK_LocalVariableWriteNode && k != NK_InstanceVariableWriteNode && k != NK_GlobalVariableWriteNode &&
      k != NK_ClassVariableWriteNode && k != NK_ConstantWriteNode)
    return 0;
  return repr_as_ty(c, id) == TY_STRING;
}
/* Is the tail `id` a plain write to a variable held as an oint (an Integer
   or Float local, instance, global or class variable that can be nil)?
   The statement form's value is the variable's sp_oint, while a yield whose
   value is not wanted as an oint takes the written number. */
static int block_tail_writes_oint_var(Compiler *c, int id) {
  NodeKind k = nt_kind(c->nt, id);
  /* (an operator write too, `n += 1`: as statements its value is the
     variable's oint as well) */
  if (k != NK_LocalVariableWriteNode && k != NK_InstanceVariableWriteNode && k != NK_GlobalVariableWriteNode &&
      k != NK_ClassVariableWriteNode && k != NK_LocalVariableOperatorWriteNode &&
      k != NK_InstanceVariableOperatorWriteNode && k != NK_GlobalVariableOperatorWriteNode &&
      k != NK_ClassVariableOperatorWriteNode)
    return 0;
  HolderRef h;
  return holder_of_node(c, id, &h) && h.r.kind == RK_OPT;
}
static int block_tail_needs_value_form(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  /* a tail `yield`: the splice is read for the block's value, and that is
     whatever the yield's own block answers. The statement form drops it,
     as a bare sp_proc_yield call when the block is a forwarded proc, and
     as a statement-form splice of the inner block when it is a literal one:
     an inner tail that is a value-less statement (`x if x != 2`, an
     if-modifier) left the outer splice void (`{ |__fwd| yield __fwd }`, the
     forward of a named &block, handed on to a builtin). */
  if (nt_kind(nt, id) == NK_YieldNode) return 1;
  /* a tail `super` into a parent that yields: the statement form splices
     the parent's body as a compound statement, whose value is void
     (`tx { super }`, the parent using its &block) */
  if (nt_is_super_kind(nt_kind(nt, id))) return 1;
  /* a `for` as the tail: the statement form is a compound statement, whose
     value is void, while the expression answers its collection (`{ |y| for
     x in [y]; end }`) */
  if (nt_kind(nt, id) == NK_ForNode) return 1;
  /* a definition as the tail (`{ def m = 1 }`, `{ attr_reader :a }`,
     `{ private def m = 1 }`): the definition emits with its class and its
     statement form is nothing, while the expression is the name as a
     Symbol, or the Array of names, which the block answers */
  if (nt_kind(nt, id) == NK_DefNode || attr_decl_call(c, id) || vis_decl_call(c, id)) return 1;
  /* a variable's `||=`, `&&=` or `op=` (a local's, an instance, global or
     class variable's, a constant's) or a multiple write: the statement form is
     an if over the write, whose value is void, and the block answers the
     variable. A plain write to an instance, global or class variable is the
     same: its statement form's value is the slot's, which may be the
     nullable or boxed form of the value the block answers (`{ @g = 5 }`
     into an Integer) */
  { NodeKind wk = nt_kind(nt, id);
    uint32_t wt = nt_kind_traits(wk);
    if (wk == NK_MultiWriteNode ||
        ((wt & (NTK_IVAR | NTK_GVAR | NTK_CVAR | NTK_CONST)) && (wt & NTK_ASSIGN_W)) ||
        ((wt & NTK_LOCAL) && (wt & NTK_LOGICAL_W)))
      return 1;
    /* a plain write of an Integer or a Float: the statement form ends in
       the write to the variable, which may hold the oint (`$g = q` where
       $g starts nil), while the block answers the value; the expression
       form answers it in the form the write's value has */
    if ((wk == NK_LocalVariableWriteNode || wk == NK_InstanceVariableWriteNode ||
         wk == NK_GlobalVariableWriteNode || wk == NK_ClassVariableWriteNode) &&
        oint_kind(repr_as_ty(c, id)))
      return 1; }
  /* a global's plain write: the statement form's value is the slot's, an
     oint where the global can hold nil (`{ $g = 5 }` read as an Integer),
     while the expression answers the value written */
  if (nt_kind(nt, id) == NK_GlobalVariableWriteNode) return 1;
  if (nt_kind(nt, id) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, id, "name");
  if (!nm) return 0;
  /* `obj.x = v` as the tail: the block answers v, as every assignment does.
     The statement form of a class's writer (`Klass.x = v`) runs it for its
     effect, and the statement expression's value was what the writer's body
     returns (`try { Config.limit = 5 }` read a String as an Integer) */
  if (call_is_setter_assign(nt, id)) return 1;
  /* a call that answers a String subclass instance: its statement form
     ends in the String's box (a mutator's, String.new's), while the block
     answers the instance (`t { a.dup.concat(b) }`) */
  { TyKind vt = repr_as_ty(c, id);
    if (ty_is_object(vt) && comp_ary_is_str(c, ty_object_class(vt))) return 1; }
  int recv = nt_ref(nt, id, "receiver");
  /* `system(cmd)` as the tail: its statement form is a compound (the argv
     array is built inside braces), whose value is void, while the call has
     a value (the exit status as a boolean) that the block answers with.
     `with_retries { system(cmd) }` did not build (#4802). The expression
     form is the same compound as a statement expression. */
  if (recv < 0 && is_system_name(nm)) return 1;
  /* `loop { break v }`: the statement form drops v and leaves the splice
     void; the expression form holds it in a slot of its own (and nil where
     no break has a value) */
  if (cplan_kernel_loop(c, id) && !cplan_top_self_held(c, id) && nt_ref(nt, id, "arguments") < 0) return 1;
  /* receiver mutators whose statement form is void while the Ruby call answers
     the receiver or stored value: String <</concat/replace/insert/prepend (#8400),
     Array push/append/<</concat/insert/unshift/prepend/clear, Hash store, and
     Array/Hash []= */
  if (recv >= 0) {
    uint8_t mf = block_tail_mutator_flags(nm);
    if (mf) {
      TyKind rt = repr_of(c, recv).as_ty;
      if ((mf & BTV_STR_MUT) && ty_is_string(rt)) return 1;
      if (nt_ref(nt, id, "block") < 0) {
        if ((mf & BTV_ARR_ADD) && nt_ref(nt, id, "arguments") >= 0 && ty_is_array(rt)) return 1;
        if ((mf & BTV_ARR_CLEAR) && nt_ref(nt, id, "arguments") < 0 && ty_is_array(rt)) return 1;
        if ((mf & BTV_HASH_STORE) && ty_is_hash(rt)) return 1;
        if ((mf & BTV_ASET) && (ty_is_hash(rt) || ty_is_array(rt)) &&
            !cplan_program_defines_builtin_aset(c, ty_is_hash(rt) ? CORE_HASH : CORE_ARRAY))
          return 1;
      }
    }
    /* a Hash's keep_if / delete_if / select! / filter! / reject! with a
       block: the statement form is the filter loop alone, whose value is
       void, while the call answers the Hash (or nil) */
    if (is_select_bang(nm) && nt_ref(nt, id, "block") >= 0 && ty_is_hash(repr_of(c, recv).as_ty)) return 1;
  }
  /* a call desugar_builtin_enum_calls made of an Enumerable name (`v.minmax`
     on a boxed v is `__enum_minmax(v)`) is spliced, and its statement form
     ends in the definition's tail `if`, whose value is void
     (`t { v.minmax }` did not build) */
  if (recv < 0 && strncmp(nm, "__enum_", 7) == 0) return 1;
  /* `p x` / `pp x` as the tail: the statement form prints and yields
     nothing, while the call answers its argument (or the argument array),
     which a predicate iterator reads as the block's truthiness
     (`h.any? { |pa| p pa }` did not build). */
  if (recv < 0 && (is_inspect_print(nm)) &&
      nt_ref(nt, id, "block") < 0 && !cplan_kernel_owned(c, id, g_cg.self.ie_class_id, g_cg.self.emitting_class_id)) {
    int pa = nt_ref(nt, id, "arguments"), pn = 0;
    if (pa >= 0) nt_arr(nt, pa, "arguments", &pn);
    return pn >= 1;
  }
  /* and a String mutator on a String held as the sp_String buffer (a block
     parameter that is the shared handle): the statement form appends
     through a void C call, while the call answers the String */
  { int r = nt_ref(nt, id, "receiver");
    if (r >= 0 && nt_kind(nt, r) == NK_LocalVariableReadNode && an_str_mutator_name(nm) &&
        nt_ref(nt, id, "block") < 0) {
      const char *rn = nt_str(nt, r, "name");
      Scope *rs = rn ? comp_scope_of(c, r) : NULL;
      LocalVar *rl = rs ? scope_local(rs, rn) : NULL;
      if (repr_of_slot(c, rl).handle) return 1;
    } }
  /* a blockless call to a method that yields (one asking block_given?) is
     spliced too, and its statement form is the same void compound */
  if (nt_ref(nt, id, "block") < 0) return call_targets_yielding_method(c, id);
  if (is_tap_alias(nm))
    return nt_ref(nt, id, "receiver") >= 0;
  /* a block-driving call to a user method that yields is spliced inline;
     its STATEMENT form is a plain compound whose value is void, so a block
     whose value it is must take the expression form (`wrap { M.build(n) {
     ... } }` assigned a void ({...}) to wrap's slot). */
  if (call_targets_yielding_method(c, id)) return 1;
  /* and a `scan` with a block on a subject that is not a plain read answers
     that subject, which the statement form leaves out */
  if (is_scan_name(nm) && tail_iter_receiver(c, id) < 0) return 1;
  /* ...and `2.times { }`, `1.upto(3) { }`, `x.step(..) { }` on a receiver
     that is not a plain read: the statement form ends in the loop (in a
     pure loop's signal counter, whose value the block answered: 1), and the
     value form answers the receiver */
  return (iter_value_answers_recv(c, id) || num_iter_answers_recv(c, id)) &&
         tail_iter_receiver(c, id) < 0;
}

/* The rename entries a spliced block's text and its yield's argument text
   each resolve against (see emit_block_invoke); NULL for a block bound in
   place, whose parameters need no switching. */
void bi_block_side(BiRen *r) {
  if (!r) return;
  if (r->cnt > 0 && !r->parked) {
    ren_copy_out(&r->k, r->bi_nren, r->cnt);
    r->parked = 1;
  }
  g_ren.n = r->bi_nren;
}

void bi_method_side(BiRen *r) {
  if (!r) return;
  if (r->cnt > 0 && r->parked) {
    ren_copy_in(&r->k, r->bi_nren);
    r->parked = 0;
  }
  g_ren.n = r->cs_nren;
}

/* The default dv of block parameter pl (of type pt), on the block side.
   a parameter that is the shared handle takes the
   handle a default reads off a variable (`|v = s|`, `|v: s|`), as it takes
   a yielded one: coerced, the default bound a copy of s. The default build
   coerces it as before. */
static void emit_block_default(Compiler *c, LocalVar *pl, int dv, TyKind pt, BiRen *bi, Buf *b) {
  int sv_es = g_cg.loop.enum_item_empty_tmp;
  g_cg.loop.enum_item_empty_tmp = 0;
  bi_block_side(bi);
  if (!(repr_of_slot(c, pl).handle && emit_handle_var_ref(c, dv, b)))
    emit_block_arg_coerced_lv(c, dv, pl, pt, b);
  bi_method_side(bi);
  g_cg.loop.enum_item_empty_tmp = sv_es;
}

/* Keep setup for both positional and keyword defaults inside the
   branch that binds a missing argument. */
static void emit_block_default_arm(Compiler *c, LocalVar *pl, int dv, TyKind pt, BiRen *bi, int indent, Buf *b) {
  Buf pre = {0}, val = {0};
  CgPre sv = cg_pre_enter(&pre, indent);
  emit_block_default(c, pl, dv, pt, bi, &val);
  cg_pre_leave(sv);
  int wrapped = pre.len != 0;
  if (wrapped) buf_puts(b, "({ ");
  buf_drain_to(&pre, b);
  buf_drain_to(&val, b);
  if (wrapped) buf_puts(b, "; })");
}

/* Bind block `blk`'s keyword parameters and **kwrest from a call's trailing
   keyword hash `ykw` (-1: the call passes none), for a yield or block.call
   and for instance_exec. `bsc` holds the parameters' slots. */
void emit_block_kw_binds(Compiler *c, int blk, int ykw, Scope *bsc, Buf *b, int indent,
                         int as_expr, BiRen *bi) {
  const NodeTable *nt = c->nt;
  /* Keyword block params (`|a:, b: 5|`) and a `**kw` keyword-rest take the
     trailing yielded kwargs hash. Literal pairs match by name at compile
     time. A hash carrying a `**h` is known only at run time, so it is built
     whole -- its merge order decides whether a literal or a splatted key
     wins -- and each keyword is looked up in it. CRuby checks a block's
     keywords as it checks a method's: a required keyword the hash lacks
     raises `missing keyword`, and with no **kwrest a key naming no keyword
     raises `unknown keyword`. */
  int nkw = 0; while (block_keyword_name(c, blk, nkw)) nkw++;
  int ykw_splat = 0;
  if (ykw >= 0) {
    int en = 0; const int *els = nt_arr(nt, ykw, "elements", &en);
    for (int e = 0; e < en; e++) {
      if (nt_kind(nt, els[e]) == NK_AssocSplatNode) {
        ykw_splat = 1;
      }
      /* so is one whose key is an expression: what it names is the run
         time's (`yield(key(1) => v)`) */
      int key = nt_kind(nt, els[e]) == NK_AssocNode ? nt_ref(nt, els[e], "key") : -1;
      if (key >= 0 && nt_kind(nt, key) != NK_SymbolNode && nt_kind(nt, key) != NK_StringNode) ykw_splat = 1;
    }
  }
  int kwh_tmp = -1;
  if (ykw_splat) {
    kwh_tmp = ++g_tmp;
    kwh_tmp = hold_operand_pre(c, ykw, TY_POLY, 1, kwh_tmp, 1);
  }
  if (nkw > 0) {
    int kw_bad = ykw_splat;
    int lit_n = 0; const int *lit_els = ykw >= 0 && !ykw_splat ? nt_arr(nt, ykw, "elements", &lit_n) : NULL;
    for (int ki = 0; ki < nkw && !kw_bad; ki++) {
      const char *kn = nt_wname(nt, block_keyword_node(c, blk, ki));
      if (block_keyword_default(c, blk, ki) < 0 && (ykw < 0 || ie_kwhash_value(c, ykw, kn) < 0)) kw_bad = 1;
    }
    for (int e = 0; e < lit_n && !kw_bad && !block_kwrest_name(c, blk); e++) {
      int key = nt_ref(nt, lit_els[e], "key");
      const char *ks = key >= 0 && nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
      int known = 0;
      for (int ki = 0; ks && ki < nkw; ki++)
        if (sp_streq(nt_wname(nt, block_keyword_node(c, blk, ki)), ks)) known = 1;
      if (!known) kw_bad = 1;
    }
    if (kw_bad) {
      int chk = ++g_tmp;
      if (!as_expr) emit_indent(b, indent);
      buf_printf(b, "static const char *const _kw%d[] = {", chk);
      for (int ki = 0; ki < nkw; ki++) buf_printf(b, "\"%s\", ", nt_wname(nt, block_keyword_node(c, blk, ki)));
      buf_printf(b, "0}, *const _kr%d[] = {", chk);
      for (int ki = 0; ki < nkw; ki++)
        if (block_keyword_default(c, blk, ki) < 0)
          buf_printf(b, "\"%s\", ", nt_wname(nt, block_keyword_node(c, blk, ki)));
      buf_printf(b, "0}, *const _kl%d[] = {", chk);
      for (int e = 0; e < lit_n; e++) {
        int key = nt_ref(nt, lit_els[e], "key");
        const char *ks = key >= 0 && nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
        if (ks) buf_printf(b, "\"%s\", ", ks);
      }
      buf_puts(b, "0}; ");
      if (kwh_tmp >= 0) buf_printf(b, "sp_kwargs_verify(_t%d, ", kwh_tmp);
      else buf_puts(b, "sp_kwargs_verify(sp_box_nil(), ");
      buf_printf(b, "_kw%d, _kr%d, _kl%d, %d)%s", chk, chk, chk,
                 block_kwrest_name(c, blk) ? 0 : 1, as_expr ? "; " : ";\n");
    }
  }
  Buf kprbuf; memset(&kprbuf, 0, sizeof kprbuf);
  for (int ki = 0; ; ki++) {
    const char *kp = block_keyword_name(c, blk, ki);
    if (!kp) break;
    bi_block_side(bi);
    buf_setf(&kprbuf, "%s", rename_local(kp));
    bi_method_side(bi);
    const char *kpr = kprbuf.p;
    const char *kn = nt_wname(nt, block_keyword_node(c, blk, ki));
    LocalVar *kl = bsc ? scope_local(bsc, kp) : NULL;
    Repr kr = kl ? repr_of_slot(c, kl) : (Repr){ .as_ty = TY_UNKNOWN };
    TyKind kt = kr.as_ty; int kh = kr.handle;
    int vn = ykw >= 0 && !ykw_splat ? ie_kwhash_value(c, ykw, kn) : -1;
    int dv = block_keyword_default(c, blk, ki);
    /* A walk may have no slot for an unused keyword. Its default
       still runs at the point where it would have been bound. */
    if (ykw < 0 && kt == TY_UNKNOWN) {
      if (dv >= 0) {
        if (!as_expr) emit_indent(b, indent);
        buf_puts(b, "(void)(");
        emit_block_default_arm(c, kl, dv, TY_POLY, bi, indent, b);
        buf_puts(b, as_expr ? "); " : ");\n");
      }
      continue;
    }
    /* a keyword that is the shared handle takes a handle yielded to it
       itself (yield_splice_kw_handles), as a positional one does */
    if (vn >= 0 && kl && kwh_tmp < 0 && kh &&
        nt_kind(nt, vn) == NK_LocalVariableReadNode) {
      Buf hb; memset(&hb, 0, sizeof hb);
      if (emit_handle_var_ref(c, vn, &hb)) {
        if (!as_expr) emit_indent(b, indent);
        buf_printf(b, "lv_%s = %s%s", kpr, hb.p, as_expr ? "; " : ";\n");
        free(hb.p);
        continue;
      }
      free(hb.p);
    }
    if (!as_expr) emit_indent(b, indent);
    buf_printf(b, "lv_%s = ", kpr);
    /* a keyword slot that holds its nil takes the value with it */
    int ko = kl && oint_kind(kt) && slot_is_oint(kl);
    if (kwh_tmp >= 0) {
      buf_printf(b, "({ sp_bool _f = 0; sp_RbVal _v = sp_poly_hash_get_pair_val(_t%d, "
                    "sp_box_sym(sp_sym_intern(\"%s\")), &_f); _f ? ", kwh_tmp, kn);
      if (ty_is_untyped(kt)) buf_puts(b, "_v");
      else if (ko) buf_printf(b, "%s(_v)", oint_unbox(kt));
      else emit_unbox_repr(c, repr_rendered(c, kt, kh), "_v", b);
      buf_puts(b, " : ");
      if (dv >= 0) emit_block_default_arm(c, kl, dv, kt, bi, indent, b);
      else buf_puts(b, ko ? oint_nil(kt) : kt == TY_RANGE ? "(sp_Range){0}" : default_value_from_compiler(c, kt));
      buf_puts(b, "; })");
    }
    else if (vn >= 0) emit_block_arg_coerced_lv(c, vn, kl, kt, b);
    else if (dv >= 0) emit_block_default_arm(c, kl, dv, kt, bi, indent, b);
    else buf_puts(b, ko ? oint_nil(kt) : kt == TY_RANGE ? "(sp_Range){0}" : default_value_from_compiler(c, kt));
    buf_puts(b, as_expr ? "; " : ";\n");
  }
  free(kprbuf.p);
  /* `**kw` keyword-rest: the remaining pairs of the trailing yielded kwargs
     hash (those no named keyword param consumed), or a fresh empty hash --
     CRuby binds {}, never nil. Built into a temp and assigned last, like the
     positional rest below. */
  {
    const char *kwr = block_kwrest_name(c, blk);
    LocalVar *kwl = kwr && bsc ? scope_local(bsc, kwr) : NULL;
    Repr slot = repr_of_slot(c, kwl);
    if (kwr && (ykw >= 0 || slot.as_ty != TY_UNKNOWN)) {
      Buf kwrrbuf; memset(&kwrrbuf, 0, sizeof kwrrbuf);
      bi_block_side(bi);
      buf_setf(&kwrrbuf, "%s", rename_local(kwr));
      bi_method_side(bi);
      const char *kwrr = kwrrbuf.p;
      /* An empty keyword rest can be born in its destination layout.
         With actual keywords the collection below needs general keys. */
      const char *empty = ykw < 0 && slot.kind != RK_BOXED ? ty_hash_cname(slot.as_ty) : NULL;
      if (!empty) empty = "PolyPoly";
      int tkw = ++g_tmp;
      if (!as_expr) emit_indent(b, indent);
      if (kwh_tmp >= 0)
        buf_printf(b, "sp_PolyPolyHash *_t%d = sp_PolyPolyHash_from_poly(_t%d);%s",
                   tkw, kwh_tmp, as_expr ? " " : "\n");
      else
        buf_printf(b, "sp_%sHash *_t%d = sp_%sHash_new();%s", empty, tkw, empty, as_expr ? " " : "\n");
      if (!as_expr) emit_indent(b, indent);
      buf_printf(b, "SP_GC_ROOT(_t%d);%s", tkw, as_expr ? " " : "\n");
      for (int ki = 0; kwh_tmp >= 0 && ki < nkw; ki++) {
        if (!as_expr) emit_indent(b, indent);
        buf_printf(b, "sp_PolyPolyHash_delete(_t%d, sp_box_sym(sp_sym_intern(\"%s\")));%s", tkw,
                   nt_wname(nt, block_keyword_node(c, blk, ki)), as_expr ? " " : "\n");
      }
      if (ykw >= 0 && kwh_tmp < 0) {
        int en2 = 0; const int *els2 = nt_arr(nt, ykw, "elements", &en2);
        for (int e2 = 0; e2 < en2; e2++) {
          if (nt_kind(nt, els2[e2]) != NK_AssocNode) continue;
          int kn2 = nt_ref(nt, els2[e2], "key");
          int vn2 = nt_ref(nt, els2[e2], "value");
          if (kn2 < 0 || vn2 < 0) continue;
          if (kwh_elem_dropped(nt, ykw, e2)) {
            Buf *sv_pre = g_pre; g_pre = b;
            emit_dropped_value(c, vn2, b);
            g_pre = sv_pre;
            continue;
          }
          /* a pair consumed by a named keyword param stays out of the rest */
          const char *ksym = nt_kind(nt, kn2) == NK_SymbolNode
                               ? nt_str(nt, kn2, "value") : NULL;
          int consumed = 0;
          for (int ki2 = 0; ksym; ki2++) {
            int kp2 = block_keyword_node(c, blk, ki2);
            if (kp2 < 0) break;
            if (sp_streq(nt_wname(nt, kp2), ksym)) { consumed = 1; break; }
          }
          if (consumed) continue;
          if (!as_expr) emit_indent(b, indent);
          buf_printf(b, "sp_PolyPolyHash_set(_t%d, ", tkw);
          emit_boxed(c, kn2, b);
          buf_puts(b, ", ");
          emit_boxed(c, vn2, b);
          buf_puts(b, as_expr ? "); " : ");\n");
        }
      }
      if (!as_expr) emit_indent(b, indent);
      /* a boxed slot (the walks of a boxed receiver type the parameters
         they bind poly, emit_boxed_step_binds) takes the Hash boxed */
      char kwt[32]; snprintf(kwt, sizeof kwt, "_t%d", tkw);
      buf_printf(b, "lv_%s = ", kwrr);
      if (kwl && slot.kind == RK_BOXED) emit_boxed_text(c, TY_POLY_POLY_HASH, kwt, b);
      else buf_puts(b, kwt);
      buf_puts(b, as_expr ? "; " : ";\n");
      free(kwrrbuf.p);
    }
  }}

/* Is `arg` yielded by one of the builtins/ methods whose block CRuby hands
   every value a step of the receiver yields (enum_pair_spread_iter), or an
   item-yielding Enumerable method (0 args for an empty step, 1 projected
   item otherwise), over a receiver whose steps are known only at run time:
   a boxed one, or an Enumerator the method walks itself? Sets *item_step = 1
   for the item-yielding methods. Answers the receiver's type, TY_UNKNOWN for
   none. */
static TyKind builtin_yield_self_pair(Compiler *c, int arg, int *item_step) {
  if (item_step) *item_step = 0;
  Scope *s = comp_scope_of(c, arg);
  if (!s || !s->name || strncmp(s->name, "__enum_", 7) != 0) return TY_UNKNOWN;
  static const char *const spread[] = {
    "flat_map", "collect_concat", "filter_map", "count", "any?", "all?", "none?", "one?",
    "find_index", "take_while", NULL };
  static const char *const item[] = {
    "drop_while", "find", "detect", "partition", "group_by",
    "min_by", "max_by", "minmax_by", "__nmin_by", NULL };
  int hit = 0;
  /* the method's name, or a clone's (`__enum_any?__12`) */
  for (int k = 0; spread[k]; k++) {
    size_t n = strlen(spread[k]);
    const char *tail = s->name + 7 + n;
    if (strncmp(s->name + 7, spread[k], n) == 0 && (!*tail || strncmp(tail, "__", 2) == 0)) hit = 1;
  }
  if (!hit) {
    for (int k = 0; item[k]; k++) {
      size_t n = strlen(item[k]);
      const char *tail = s->name + 7 + n;
      if (strncmp(s->name + 7, item[k], n) == 0 && (!*tail || strncmp(tail, "__", 2) == 0)) {
        hit = 1;
        if (item_step) *item_step = 1;
      }
    }
  }
  if (!hit) return TY_UNKNOWN;
  LocalVar *self = scope_local(s, "__self");
  if (!self || (self->type != TY_POLY && self->type != TY_ENUMERATOR)) return TY_UNKNOWN;
  return self->type;
}

/* Bind block `blk`'s parameters from the values `yargs` (yc positionals,
   and `ykw`, the trailing keyword hash the block's keywords take, or -1),
   by CRuby's proc distribution: requireds (leading and post) first,
   optionals left to right from what remains, a rest the middle, extras
   dropped but still run, missing positions nil or their default, and a
   lone Array auto-splatted when the block takes more than one parameter
   (block_auto_splats) and the call passed no keywords. A count known only at run time -- a splat, a `**`
   that may be empty -- gathers every value into one array first. The yield
   of a spliced block (emit_block_invoke) and instance_exec's literal block
   bind through here; `bi` switches the rename tables for the former (NULL
   for a block bound in place). */
static int block_rest_boxed(Compiler *c, Scope *sc, const char *name) {
  return sc && name && repr_of_slot(c, scope_local(sc, name)).kind == RK_BOXED;
}

/* A write in the block can widen its rest slot beyond Array. */
static void emit_bound_rest(Compiler *c, int blk, Scope *sc, int temp, const char *local,
                            Buf *b, int indent, int as_expr) {
  if (temp < 0) return;
  if (!as_expr) emit_indent(b, indent);
  const char *rn = block_rest_name(c, blk);
  int boxed = block_rest_boxed(c, sc, rn);
  /* (its cell where a proc made of the same block has it in one: under its own name, not a splice's) */
  if (rn && sp_streq(local, rn) && sp_streq(rename_local(rn), rn)) emit_scope_local_ref(c, sc, rn, b);
  else buf_printf(b, "lv_%s", local);
  buf_printf(b, boxed ? " = sp_box_poly_array(_t%d);%s" : " = _t%d;%s", temp, as_expr ? " " : "\n");
}

static void emit_block_binds_close(Compiler *c, int blk, int ykw, Scope *bsc, int rest_tmp, const char *rest_lv,
                                   Buf *b, int indent, int as_expr, BiRen *bi) {
  /* With no supplied keywords the rest is ready before the defaults,
     which can read it. An explicit keyword argument may still need the
     caller's slot when an inlined block shadows its name. */
  if (ykw < 0) emit_bound_rest(c, blk, bsc, rest_tmp, rest_lv, b, indent, as_expr);
  /* The keywords come last in the call, so they run after every positional
     (the dropped ones above among them): a missing keyword raised before
     `yield(lit(1))` into `|k:|` had evaluated its argument. */
  if (block_no_keywords(c, blk) && ykw >= 0) {
    /* `|**nil|` refuses keywords, an empty `**h` among them excepted */
    Buf hb; memset(&hb, 0, sizeof hb);
    Buf *sv_pre = g_pre; g_pre = b;
    emit_boxed(c, ykw, &hb);
    g_pre = sv_pre;
    if (!as_expr) emit_indent(b, indent);
    buf_printf(b, "if (sp_poly_length(%s) > 0) sp_raise_cls(\"ArgumentError\", \"no keywords accepted\");%s",
               hb.p ? hb.p : "sp_box_nil()", as_expr ? " " : "\n");
    free(hb.p);
  }
  else emit_block_kw_binds(c, blk, ykw, bsc, b, indent, as_expr, bi);
  if (ykw >= 0) emit_bound_rest(c, blk, bsc, rest_tmp, rest_lv, b, indent, as_expr);
}

/* Read the stored element at a run-time index. A String Array already
   holds the handle that a block parameter or a box needs. */
static void gathered_element(char *out, size_t size, TyKind at, int array, int index) {
  const char *kind = at == TY_POLY_ARRAY ? "Poly" : array_kind(at);
  snprintf(out, size, "sp_%sArray_get%s(_t%d, _t%d)", kind ? kind : "Int",
           typed_elem_store_sfx(at), array, index);
}

/* Bind block `blk`'s parameters from values whose count only the run time
   knows, gathered into one array in temp `_t<t>` of type `at` (its first
   `sure_n` elements surely there), by the proc distribution sp_proc_fill
   computes: each leading required takes its element or nil, the optionals
   what the requireds leave, a rest the middle, the posts the end. `ykw` is
   the yield's keyword hash for the block's keywords (-1: none), and `site`
   the node a refusal names. The array
   is bound as it stands: an auto-splat of a lone Array is the caller's,
   which knows whether the values allow one. emit_block_binds binds a yield
   with a splat through here, and the walks of a boxed receiver bind the
   values of each step (emit_boxed_step_binds). */
static void emit_block_binds_gathered(Compiler *c, int blk, int t, TyKind at, int sure_n, int ykw, int site,
                                      Buf *b, int indent, int as_expr, BiRen *bi) {
  Scope *bsc = comp_scope_of(c, blk);
  int P = 0; while (block_param_name(c, blk, P)) P++;
  int O = 0; while (block_opt_name(c, blk, O)) O++;
  int Q = 0; while (block_post_name(c, blk, Q)) Q++;
  int R = block_rest_marker(c, blk);
  TyKind et = ty_array_elem(at);
  Buf bprbuf; memset(&bprbuf, 0, sizeof bprbuf);
  for (int k = 0; ; k++) {
    const char *bp = block_param_name(c, blk, k);
    if (!bp) break;
    bi_block_side(bi);
    buf_setf(&bprbuf, "%s", rename_local(bp));
    bi_method_side(bi);
    if (!as_expr) emit_indent(b, indent);
    buf_printf(b, "lv_%s = ", bprbuf.p);
    /* element k of the gathered array, guarded: when the array is shorter
       than the param list the surplus params bind nil (CRuby auto-splat),
       using the same per-slot default the non-splat under-fill path does. */
    LocalVar *bl = bsc ? scope_local(bsc, bp) : NULL;
    Repr br = bl ? repr_of_slot(c, bl) : (Repr){ .as_ty = TY_UNKNOWN };
    TyKind bt = br.as_ty; int bh = br.handle;
    /* a parameter that takes the handle (block_splat_pull_args), bound
       from a gathered Array of plain Strings: no value there was pulled
       into the handle (`yield(*[a[0]])`), so the block would append to
       a copy */
    Buf eb; memset(&eb, 0, sizeof eb);
    int sure = k < sure_n;
    if (sure) emit_array_elem_sure(at, t, k, &eb);
    else {
      emit_array_elem_at(at, t, k, &eb);
      buf_printf(b, "(%d < (_t%d ? _t%d->len : 0) ? ", k, t, t);
    }
    if (bt == TY_POLY && !ty_is_untyped(et))
      emit_boxed_repr(c, repr_rendered(c, et, typed_elem_is_handle(at)), eb.p ? eb.p : "0", b);
    /* a nil element (`yield(*[1, nil])`) into a nullable Integer or
       Float is its nil flag, where `.v.i` / `.v.f` read the 0 under the
       nil tag. Such a parameter holds no other kind: an Integer and a
       Float element box it (ty_unify). */
    else if (et == TY_POLY && !ty_is_untyped(bt) && slot_is_oint(bl))
      emit_unbox_nilable_repr(c, br, eb.p ? eb.p : "", b);
    else if (et == TY_POLY && !ty_is_untyped(bt))
      emit_unbox_repr(c, br, eb.p ? eb.p : "", b);
    /* a plain element into a parameter that holds its nil: wrapped */
    else if (oint_kind(et) && slot_is_oint(bl))
      buf_printf(b, "%s(%s)", oint_of(bt), eb.p ? eb.p : "0");
    else
      buf_puts(b, eb.p ? eb.p : "");
    if (!sure) buf_printf(b, " : %s)", slot_is_oint(bl) ? oint_nil(bt) : bt == TY_RANGE ? "(sp_Range){0}" : default_value_from_compiler(c, bt));
    free(eb.p);
    buf_puts(b, as_expr ? "; " : ";\n");
  }
  free(bprbuf.p);
  /* Distribution counts: the array's length is the run time's, so the
     optional-take count and the post start index are runtime temps
     (sp_proc_fill, which a proc's prologue binds by too). */
  const char *brest = block_rest_name(c, blk);
  int t_ot = -1, t_ps = -1;
  if (O > 0 || Q > 0 || brest) {
    t_ot = ++g_tmp; t_ps = ++g_tmp;
    if (!as_expr) emit_indent(b, indent);
    buf_printf(b, "sp_int _t%d, _t%d; sp_proc_fill(%d, %d, %d, %d, _t%d ? _t%d->len : 0, &_t%d, &_t%d);%s",
               t_ot, t_ps, P, O, Q, R, t, t, t_ot, t_ps, as_expr ? " " : "\n");
  }
  /* A default can mutate the Array a lone value supplied through to_ary.
     Keep the post parameters' values as they were at the yield. */
  if (at == TY_POLY_ARRAY && O && Q) {
    if (!as_expr) emit_indent(b, indent);
    buf_printf(b, "if (_t%d < %d && _t%d) _t%d = sp_PolyArray_dup(_t%d);%s",
               t_ot, O, t, t, t, as_expr ? " " : "\n");
  }
  /* Optional block params (`|a, b=10|`): bind from the args left over after
     the requireds (pre AND post) are satisfied, else the declared default. */
  Buf oprbuf; memset(&oprbuf, 0, sizeof oprbuf);
  for (int oi = 0; ; oi++) {
    const char *op = block_opt_name(c, blk, oi);
    if (!op) break;
    bi_block_side(bi);
    buf_setf(&oprbuf, "%s", rename_local(op));
    bi_method_side(bi);
    LocalVar *ol = bsc ? scope_local(bsc, op) : NULL;
    Repr orr = ol ? repr_of_slot(c, ol) : (Repr){ .as_ty = TY_UNKNOWN };
    TyKind ot = orr.as_ty; int oh = orr.handle;
    int dv = block_opt_default(c, blk, oi);
    const char *odflt = slot_is_oint(ol) ? oint_nil(ot) : ot == TY_RANGE ? "(sp_Range){0}" : default_value_from_compiler(c, ot);
    if (!as_expr) emit_indent(b, indent);
    buf_printf(b, "lv_%s = ", oprbuf.p);
    Buf eb; memset(&eb, 0, sizeof eb);
    emit_array_elem_at(at, t, P + oi, &eb);
    buf_printf(b, "(%d < _t%d ? ", oi, t_ot);
    if (ot == TY_POLY && !ty_is_untyped(et)) emit_boxed_repr(c, repr_rendered(c, et, typed_elem_is_handle(at)), eb.p ? eb.p : "0", b);
    else if (et == TY_POLY && !ty_is_untyped(ot) && slot_is_oint(ol))
      emit_unbox_nilable_repr(c, orr, eb.p ? eb.p : "", b);
    else if (et == TY_POLY && !ty_is_untyped(ot)) emit_unbox_repr(c, orr, eb.p ? eb.p : "", b);
    else if (oint_kind(et) && slot_is_oint(ol)) buf_printf(b, "%s(%s)", oint_of(ot), eb.p ? eb.p : "0");
    else buf_puts(b, eb.p ? eb.p : "");
    buf_puts(b, " : ");
    if (dv >= 0) emit_block_default_arm(c, ol, dv, ot, bi, indent, b);
    else buf_puts(b, odflt);
    buf_puts(b, ")");
    free(eb.p);
    buf_puts(b, as_expr ? "; " : ";\n");
  }
  free(oprbuf.p);
  /* A trailing rest parameter (`|*a|`) collects the leftover middle, past
     the pre-requireds and the taken optionals, up to the first post's
     value, into a fresh array, assigned last (see emit_block_binds). */
  int rest_tmp = -1; Buf rest_lv; memset(&rest_lv, 0, sizeof rest_lv);
  if (brest) {
    bi_block_side(bi);
    buf_setf(&rest_lv, "%s", rename_local(brest));
    bi_method_side(bi);
    rest_tmp = ++g_tmp;
    if (!as_expr) emit_indent(b, indent);
    buf_printf(b, "sp_PolyArray *_t%d = sp_PolyArray_new();%s", rest_tmp, as_expr ? " " : "\n");
    if (!as_expr) emit_indent(b, indent);
    buf_printf(b, "SP_GC_ROOT(_t%d);%s", rest_tmp, as_expr ? " " : "\n");
    int jj = ++g_tmp;
    if (!as_expr) emit_indent(b, indent);
    buf_printf(b, "for (sp_int _t%d = %d + _t%d; _t%d < _t%d; _t%d++) sp_PolyArray_push(_t%d, ",
               jj, P, t_ot, jj, t_ps, jj, rest_tmp);
    char acc[96];
    gathered_element(acc, sizeof acc, at, t, jj);
    if (at == TY_POLY_ARRAY) buf_puts(b, acc);
    else emit_boxed_repr(c, repr_rendered(c, et, typed_elem_is_handle(at)), acc, b);
    buf_puts(b, as_expr ? "); " : ");\n");
  }
  /* Post-required params (`|a, *b, c, d|`): bind from the post start index
     on, left-to-right; missing positions bind the slot nil. */
  Buf qprbuf; memset(&qprbuf, 0, sizeof qprbuf);
  for (int qi = 0; qi < Q; qi++) {
    const char *qp = block_post_name(c, blk, qi);
    if (!qp) continue;   /* anonymous post: consumes a slot, binds nothing */
    bi_block_side(bi);
    buf_setf(&qprbuf, "%s", rename_local(qp));
    bi_method_side(bi);
    LocalVar *ql = bsc ? scope_local(bsc, qp) : NULL;
    Repr qr = ql ? repr_of_slot(c, ql) : (Repr){ .as_ty = TY_UNKNOWN };
    TyKind qt = qr.as_ty; int qh = qr.handle;
    const char *qdflt = qt == TY_RANGE ? "(sp_Range){0}" : default_value_from_compiler(c, qt);
    if (!as_expr) emit_indent(b, indent);
    buf_printf(b, "lv_%s = ", qprbuf.p);
    int te = ++g_tmp;
    buf_printf(b, "({ sp_int _t%d = _t%d + %d; (_t%d < (_t%d ? _t%d->len : 0) ? ",
               te, t_ps, qi, te, t, t);
    char acc[96];
    gathered_element(acc, sizeof acc, at, t, te);
    /* a post that holds its nil takes the element with it, nil past the end */
    int qo = ql && oint_kind(qt) && slot_is_oint(ql);
    if (qo && at == TY_POLY_ARRAY) buf_printf(b, "%s(%s)", oint_unbox(qt), acc);
    else if (qo && array_kind(at) && oint_kind(et))
      buf_printf(b, "sp_%sArray_oget(_t%d, _t%d)", array_kind(at), t, te);
    else if (qo) buf_printf(b, "%s(%s)", oint_of(qt), acc);
    else if (qt == TY_POLY && !ty_is_untyped(et))
      emit_boxed_repr(c, repr_rendered(c, et, typed_elem_is_handle(at)), acc, b);
    else if (et == TY_POLY && !ty_is_untyped(qt))
      emit_unbox_repr(c, qr, acc, b);
    else buf_puts(b, acc);
    buf_printf(b, " : %s); })", qo ? oint_nil(qt) : qdflt);
    buf_puts(b, as_expr ? "; " : ";\n");
  }
  free(qprbuf.p);
  emit_block_binds_close(c, blk, ykw, bsc, rest_tmp, rest_lv.p, b, indent, as_expr, bi);
  free(rest_lv.p);
}

/* A scalar walk can fill a named rest directly. Defaults, trailing
   parameters and keywords need the ordinary block argument binder. */
static int block_needs_argument_binding(Compiler *c, int blk) {
  if (block_opt_name(c, blk, 0) || block_post_name(c, blk, 0) || block_keyword_name(c, blk, 0))
    return 1;
  int bp = nt_ref(c->nt, blk, "parameters");
  int pn = bp >= 0 ? nt_ref(c->nt, bp, "parameters") : -1;
  return pn >= 0 && nt_ref(c->nt, pn, "keyword_rest") >= 0;
}

/* Does block `blk` take more than plain leading requireds: an optional, a
   rest (`|a, *|` too, which spreads an Array), a post, a keyword or a `**`? A walk over a boxed receiver binds
   such a block through emit_boxed_step_binds, and a plain one (a trailing
   comma's implicit rest among them) by its own reads. */
int block_binds_gathered(Compiler *c, int blk) {
  const char *rest = block_rest_name(c, blk);
  int bp = nt_ref(c->nt, blk, "parameters");
  int pn = bp >= 0 && nt_kind(c->nt, bp) == NK_BlockParametersNode ? nt_ref(c->nt, bp, "parameters") : -1;
  int star = pn >= 0 && block_param_name(c, blk, 0) && nt_kind(c->nt, nt_ref(c->nt, pn, "rest")) == NK_RestParameterNode;
  return (rest && *rest) || star || block_needs_argument_binding(c, blk);
}

/* Convert a lone yielded value through the block parameters' implied
   to_ary before auto-splat. A step with no values has nothing to convert. */
static void emit_lone_yield_to_ary(Compiler *c, int blk, int splat_tmp, Buf *b, int indent) {
  int e0 = ++g_tmp;
  size_t at = b->len;
  emit_indent(b, indent);
  buf_printf(b, "if (_t%d->len == 1) {\n", splat_tmp);
  emit_indent(b, indent + 1);
  emit_root_rbvalf(b, e0, "\n", "sp_PolyArray_get(_t%d, 0)", splat_tmp);
  int e1 = emit_boxed_to_ary(c, nt_ref(c->nt, blk, "parameters"), NTI_YIELDED, e0, b, indent + 1);
  if (e1 != e0) {
    emit_indent(b, indent + 1);
    buf_printf(b, "sp_PolyArray_set(_t%d, 0, _t%d);\n", splat_tmp, e1);
    emit_indent(b, indent);
    buf_puts(b, "}\n");
  }
  else buf_erase(b, at, b->len - at);
}

/* Bind the values of one yield, including the implicit destructuring
   of a lone Array when the parameter list calls for it. */
static void emit_boxed_yield_binds(Compiler *c, int blk, const char *vals, Buf *b, int indent, int as_expr) {
  int P = 0; while (block_param_name(c, blk, P)) P++;
  int O = 0; while (block_opt_name(c, blk, O)) O++;
  int Q = 0; while (block_post_name(c, blk, Q)) Q++;
  int t = ++g_tmp;
  if (!as_expr) emit_indent(b, indent);
  buf_printf(b, "sp_PolyArray *_t%d = %s; SP_GC_ROOT(_t%d);%s", t, vals, t, as_expr ? " " : "\n");
  if (block_auto_splats(P, O, Q, block_rest_marker(c, blk))) {
    emit_lone_yield_to_ary(c, blk, t, b, indent);
    if (!as_expr) emit_indent(b, indent);
    buf_printf(b, "if (_t%d->len == 1) { sp_RbVal _e = sp_PolyArray_get(_t%d, 0); "
                  "if (_e.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_e.cls_id)) "
                  "_t%d = sp_poly_to_poly_array(_e); }%s",
               t, t, t, as_expr ? " " : "\n");
  }
  emit_block_binds_gathered(c, blk, t, TY_POLY_ARRAY, 0, -1, blk, b, indent, as_expr, NULL);
}

/* A single boxed value can bind directly to a lone required parameter.
   Other shapes need the usual yield distribution, even a trailing comma. */
int emit_single_yield_binds(Compiler *c, int blk, int value, Buf *b, int indent, int as_expr) {
  if (!block_binds_gathered(c, blk) && !block_param_name(c, blk, 1) && !block_rest_marker(c, blk)) return 0;
  char vals[64];
  snprintf(vals, sizeof vals, "sp_yielded_args(0, _t%d)", value);
  emit_boxed_yield_binds(c, blk, vals, b, indent, as_expr);
  return 1;
}

/* Bind block `blk`'s parameters from one step of a walk over a boxed
   receiver. How many values a step yields is the run time's: one for an
   Array element or a Hash entry's pair, two for the pair Hash#select
   yields, as many as the step yielded for an Enumerator. `vals` is a C
   expression answering them as a fresh sp_PolyArray *; they bind by the
   proc distribution, a lone Array auto-splatted where the block's shape
   asks for it, as the yield of each value would bind them. Answers 0,
   binding nothing, for a plain block (block_binds_gathered), which the
   walks bind by their own reads. */
int emit_boxed_step_binds(Compiler *c, int blk, const char *vals, Buf *b, int indent, int as_expr) {
  if (!block_binds_gathered(c, blk)) return 0;
  emit_boxed_yield_binds(c, blk, vals, b, indent, as_expr);
  return 1;
}

void emit_block_binds(Compiler *c, int blk, const int *yargs, int yc,
                      Buf *b, int indent, int as_expr, BiRen *bi) {
  const NodeTable *nt = c->nt;
  Scope *bsc = comp_scope_of(c, blk);
  /* A trailing kwargs hash (`k: 1`, `**h`) goes to a block that declares
     keyword params, a **kwrest or `**nil`, never to its positionals: CRuby
     binds `yield(k: 1)` into `|a, k:|` as a = nil. It stays positional only
     for a block that takes no keywords. */
  int ykw = -1, nokw = block_no_keywords(c, blk);
  if (nt_argv_kwh(nt, yargs, yc) >= 0 &&
      (block_keyword_name(c, blk, 0) || block_kwrest_name(c, blk) || nokw)) {
    ykw = yargs[yc - 1];
    yc--;
  }
  /* CRuby's argument distribution needs the parameter shape up front:
     P pre-required, O optionals, Q post-required, R any rest marker
     (`*name`, bare `*`, or the implicit rest of a trailing comma `|a, |`).
     Requireds (pre and post) bind first, optionals take what remains
     left-to-right, a rest collects the leftover middle, extras drop. */
  int P = 0; while (block_param_name(c, blk, P)) P++;
  int O = 0; while (block_opt_name(c, blk, O)) O++;
  int Q = 0; while (block_post_name(c, blk, Q)) Q++;
  int R = block_rest_marker(c, blk);
  /* CRuby runs every value before it binds any, and the binds below run in
     the parameters' order, the block's defaults among them: keywords out
     of that order, an optional's default that runs ahead of a later post's
     value (`yield(1, lit(2))` into `|a, b = lit(9), c|`), two values with
     an effect, one's setup draining ahead of the other's bind
     (`yield(lit(1), **h(x))`), and a read a later value or a default can
     change (`yield(@v, **h(x))`, `yield(k: @v)` into `|a = (@v = 9), k:|`)
     run the values first, in source order, into temps the binds read (the
     caller restores g_argov.n). A value no later one can change stays
     where it is. */
  int nk = 0; while (block_keyword_name(c, blk, nk)) nk++;
  int *dfl = sp_xmalloc(sizeof(int) * (size_t)(O + nk + 1)), nd = 0;
  for (int oi = 0; oi < O; oi++) dfl[nd++] = block_opt_default(c, blk, oi);
  for (int ki = 0; ki < nk; ki++) dfl[nd++] = block_keyword_default(c, blk, ki);
  if (ykw >= 0 && !nt_hash_has_splat(nt, ykw) && ykw_out_of_order(c, blk, ykw))
    emit_args_before(c, yargs, yc + 1, dfl, nd, g_pre);
  else if (yargs && !call_args_need_spread(nt, yargs, yc)) {
    int ot = 0, ps = 0;
    block_fill(P, O, Q, R, yc, &ot, &ps);
    if ((ot < O && Q > 0 && yc > ps) || args_order_matters(c, yargs, yc + (ykw >= 0), dfl, nd))
      emit_args_before(c, yargs, yc + (ykw >= 0), dfl, nd, g_pre);
  }
  free(dfl);
  /* `yield(*arr)`: a single splat spreads the array across the block params
     (auto-splat). Evaluate it once into a rooted temp and bind each param (and
     any rest param) from its elements rather than from the splat AST node. */
  int splat_tmp = -1; TyKind splat_at = TY_UNKNOWN;
  int splat_sure = 0;   /* leading elements the splatted array surely holds */
  /* Keywords the block's keywords take turn the auto-splat off, empty ones
     too: CRuby spreads a lone Array only for a yield that passed none, bar
     the only-leading-requireds block, which takes no keywords (the `**h`
     arm below). `yield([1], **h)` into `|a, b, **kw|` binds a = [1]. A
     block bound in place (bi NULL) is instance_exec's, a method that drops
     an empty `**h` before it yields, so there a `**` alone keeps it on. */
  int autosplat = (ykw < 0 || ((!bi || bi->ie_exec) && kwh_only_spreads(nt, ykw))) && block_auto_splats(P, O, Q, R);
  /* ...but only an EMPTY one: a `**h` that spreads keywords turns it off as
     any keywords do, and only the run time knows which. The values are
     gathered and the lone Array spread there when every `**` is empty; a
     non-empty `**h` bound [1, 2] across `|a, b, **kw|`. The `**` values run
     first, in source order, so the test and the keywords' bind read them
     once. */
  int ie_kw = autosplat && ykw >= 0;
  if (ie_kw) emit_args_before(c, yargs, yc + 1, NULL, 0, g_pre);
  int lone_splat_typed = 0;
  if (yc == 1 && yargs && nt_kind(nt, yargs[0]) == NK_SplatNode) {
    TyKind lt = repr_as_ty(c, nt_ref(nt, yargs[0], "expression"));
    lone_splat_typed = ty_is_array(lt) || lt == TY_POLY_ARRAY;
  }
  /* A boxed value auto-splatted into a block with optionals, posts or a
     rest is gathered like a splat, so those bind by the distribution: bound
     by index, `yield(x)` with x = [1, 2, 3] into `|a, b = 5, c|` answered
     [1, 5, nil]. Leading requireds alone keep the lighter per-index read
     below. */
  /* An object of the program's, or a String, yielded alone converts through
     its own to_ary, as a boxed one does (its parameters' row): it is boxed,
     and the Array its to_ary answers splats */
  int yobj_to_ary = 0;
  if (autosplat && yc == 1 && yargs && nt_kind(nt, yargs[0]) != NK_SplatNode) {
    Repr yr = repr_of(c, yargs[0]);
    if (yr.kind != RK_BOXED && cplan_to_ary_class_of(c, yr.as_ty) >= 0) {
      int *ks = sp_xmalloc(sizeof(int) * (size_t)(c->nclasses + 1));
      int nk = cplan_boxed_to_ary_classes(c, nt_ref(nt, blk, "parameters"), NTI_YIELDED, ks, NULL, c->nclasses + 1);
      for (int q = 0; q < nk; q++) yobj_to_ary |= cplan_to_ary_takes(c, ks[q], yr.as_ty);
      free(ks);
    }
  }
  int boxed_spread = autosplat && yc == 1 && yargs && nt_kind(nt, yargs[0]) != NK_SplatNode &&
                     (repr_of(c, yargs[0]).kind == RK_BOXED || yobj_to_ary) &&
                     (O > 0 || Q > 0 || block_rest_name(c, blk));
  int poly_splat_tmp = -1;   /* a boxed yielded value splatted at run time */
  TyKind self_ty = TY_UNKNOWN;
  /* One step of a boxed or Enumerator receiver, which a builtins/ method
     yields packed as one value where CRuby hands the block every value the
     step yielded (builtin_yield_self_pair): an optional, a post or a rest
     binds the values themselves, gathered (sp_yielded_args). Spread as
     the one value, `count { |*r| }` over each_with_index bound [[3, 0]]. */
  int step_item = 0;
  TyKind step_ty = (ykw < 0 && yc == 1 && yargs && nt_kind(nt, yargs[0]) != NK_SplatNode &&
                    (O > 0 || Q > 0 || block_rest_name(c, blk)))
                   ? builtin_yield_self_pair(c, yargs[0], &step_item) : TY_UNKNOWN;
  /* A trailing hash made only of `**h` splats, into a block taking no
     keywords, is a positional only when it is non-empty: `yield(1, **{})`
     yields just 1. The count is known at run time, so the arguments are
     collected into an array and bound as a splat. */
  if (ykw < 0 && yc > 0 && yargs && kwh_only_spreads(nt, yargs[yc - 1])) {
    splat_at = TY_POLY_ARRAY;
    splat_tmp = emit_spread_args(c, yargs, yc);
    /* instance_exec (bi NULL) drops an empty `**h` before it yields, so
       its auto-splat is the usual one */
    if (yc == 2 && (!bi ? autosplat : block_lead_only(c, blk))) {
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "if (_t%d->len == 1) { sp_RbVal _e = sp_PolyArray_get(_t%d, 0); "
                        "if (_e.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_e.cls_id)) "
                        "_t%d = sp_poly_to_poly_array(_e); }\n",
                 splat_tmp, splat_tmp, splat_tmp);
    }
  }
  else if (step_ty != TY_UNKNOWN) {
    splat_at = TY_POLY_ARRAY;
    splat_tmp = ++g_tmp;
    Buf pb2; memset(&pb2, 0, sizeof pb2); emit_boxed(c, yargs[0], &pb2);
    if (step_item) {
      int tstep = ++g_tmp;
      emit_indent(g_pre, g_indent);
      emit_root_rbval(g_pre, tstep, pb2.p, "\n");
      emit_indent(g_pre, g_indent);
      if (g_cg.loop.enum_item_empty_tmp > 0)
        emit_root_ptrf(g_pre, "sp_PolyArray", splat_tmp, "\n", "sp_yielded_item_args(0, _t%d ? sp_box_empty_step() : _t%d, _t%d)", g_cg.loop.enum_item_empty_tmp, tstep, tstep);
      else
        emit_root_ptrf(g_pre, "sp_PolyArray", splat_tmp, "\n", "sp_yielded_item_args(0, _t%d, sp_poly_is_empty_step(_t%d) ? sp_box_nil() : _t%d)", tstep, tstep, tstep);
    }
    else {
      emit_indent(g_pre, g_indent);
      if (step_ty == TY_POLY)
        emit_root_ptrf(g_pre, "sp_PolyArray", splat_tmp, "\n", "sp_yielded_args(sp_poly_yields_pair(lv_%s), %s)", rename_local("__self"), pb2.p ? pb2.p : "sp_box_nil()");
      else
        emit_root_ptrf(g_pre, "sp_PolyArray", splat_tmp, "\n", "sp_yielded_args(lv_%s ? lv_%s->yields_pair : 0, %s)", rename_local("__self"), rename_local("__self"), pb2.p ? pb2.p : "sp_box_nil()");
    }
    free(pb2.p);
    emit_lone_yield_to_ary(c, blk, splat_tmp, g_pre, g_indent);
    if (autosplat) {
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "if (_t%d->len == 1) { sp_RbVal _e = sp_PolyArray_get(_t%d, 0); "
                        "if (_e.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_e.cls_id)) "
                        "_t%d = sp_poly_to_poly_array(_e); }\n",
                 splat_tmp, splat_tmp, splat_tmp);
    }
  }
  /* A splat beside other yielded values spreads by a length only the run
     time knows, as a method call's gather does (arg_layout): the values go
     into one array, bound as a splat. Each parameter took the value at its
     own index, the splat's whole array among them, so `yield(*s, 2)` bound
     the array into the first parameter (a C type error for a typed one)
     and `yield(*[], 1)` bound nil. A lone value left is auto-splatted as a
     lone yielded Array would be. A lone splat of something that is neither
     a typed array nor boxed (`yield(*[])`, `*nil`, a Hash, a Range) is
     gathered too: the path below binds only those, and the splat node
     itself was bound as a positional (an sp_PolyArray * into a slot). A
     boxed one gathers as well (sp_enum_items_from), and its lone element
     auto-splats: bound by index, `yield(*x)` bound only the requireds, and
     a post took the splat node itself (a C type error). */
  else if (yargs && (ie_kw || (call_args_need_spread(nt, yargs, yc) && !lone_splat_typed) || boxed_spread)) {
    splat_at = TY_POLY_ARRAY;
    splat_tmp = emit_spread_args(c, yargs, yc);
    /* a lone value converts as the parameters' implied to_ary of it */
    if (boxed_spread) {
      int e0 = ++g_tmp;
      size_t at = g_pre->len;
      emit_indent(g_pre, g_indent);
      emit_root_rbvalf(g_pre, e0, "\n", "sp_PolyArray_get(_t%d, 0)", splat_tmp);
      int e1 = emit_boxed_to_ary(c, nt_ref(nt, blk, "parameters"), NTI_YIELDED, e0, g_pre, g_indent);
      if (e1 != e0) {
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "sp_PolyArray_set(_t%d, 0, _t%d);\n", splat_tmp, e1);
      }
      else buf_erase(g_pre, at, g_pre->len - at);   /* no class converts: take the read back */
    }
    if (autosplat) {
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "if (_t%d->len == 1", splat_tmp);
      int kn = 0; const int *kv = ie_kw ? nt_arr(nt, ykw, "elements", &kn) : NULL;
      for (int e = 0; kv && e < kn; e++) {
        Buf hb; memset(&hb, 0, sizeof hb);
        emit_boxed(c, nt_ref(nt, kv[e], "value"), &hb);
        buf_printf(g_pre, " && sp_poly_length(%s) == 0", hb.p ? hb.p : "sp_box_nil()");
        free(hb.p);
      }
      buf_printf(g_pre, ") { sp_RbVal _e = sp_PolyArray_get(_t%d, 0); "
                        "if (_e.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_e.cls_id)) "
                        "_t%d = sp_poly_to_poly_array(_e); }\n",
                 splat_tmp, splat_tmp);
    }
  }
  if (splat_tmp < 0 && yc == 1 && yargs) {
    int inner = -1;
    if (nt_kind(nt, yargs[0]) == NK_SplatNode)
      inner = nt_ref(nt, yargs[0], "expression");
    /* CRuby auto-splat: a single (non-splat) Array yielded to a block taking
       more than one binding slot destructures across the params
       (block_auto_splats). */
    else if (autosplat)
      inner = yargs[0];
    Repr ar = repr_of(c, inner);
    TyKind at = ar.as_ty;
    /* an empty `[]`, untyped, spreads nothing (block_site_place) */
    if (inner == yargs[0] && ty_is_untyped(at) && is_empty_array_lit(nt, inner)) at = TY_POLY_ARRAY;
    int obj_to_ary = yobj_to_ary && inner >= 0 && inner == yargs[0];
    /* A BOXED yielded value can be an array too, and CRuby splats it just the
       same. Only a statically typed array was splatted, so a method yielding
       what it read out of a boxed container -- Set#each over its element array
       -- bound the whole element to the first parameter and nil to the rest
       (#3944). Decide it at run time. */
    if ((ar.kind == RK_BOXED || obj_to_ary) && inner >= 0) {
      poly_splat_tmp = ++g_tmp;
      Buf pb2; memset(&pb2, 0, sizeof pb2);
      if (obj_to_ary) emit_boxed(c, inner, &pb2); else emit_expr(c, inner, &pb2);
      emit_indent(g_pre, g_indent);
      emit_root_rbval(g_pre, poly_splat_tmp, pb2.p, "\n");
      if (inner == yargs[0]) {
        int as_item = 0;
        TyKind as_ty = builtin_yield_self_pair(c, yargs[0], &as_item);
        if (as_ty != TY_UNKNOWN && as_item) {
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "if (SP_UNLIKELY(sp_poly_is_empty_step(_t%d))) _t%d = sp_box_nil();\n",
                     poly_splat_tmp, poly_splat_tmp);
        }
        /* a lone value, not a `*x` (to_a's), converts as the parameters'
           implied to_ary of it (its row) */
        poly_splat_tmp = emit_boxed_to_ary(c, nt_ref(nt, blk, "parameters"), NTI_YIELDED, poly_splat_tmp, g_pre, g_indent);
      }
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "int _fs%d = (_t%d.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_t%d.cls_id));\n",
                 poly_splat_tmp, poly_splat_tmp, poly_splat_tmp);
      free(pb2.p);
    }
    else if (inner < 0 && P == 1 && !O && !Q && !R &&
             (self_ty = builtin_yield_self_pair(c, yargs[0], &step_item)) != TY_UNKNOWN) {
      /* A builtin whose block CRuby hands the values one step of an
         Enumerator yields, walking a receiver known only at run time: a
         lone parameter takes the first of a step that yielded several (or
         the projected item itself for item-yielding methods). */
      poly_splat_tmp = ++g_tmp;
      Buf pb2; memset(&pb2, 0, sizeof pb2); emit_boxed(c, yargs[0], &pb2);
      emit_indent(g_pre, g_indent);
      emit_root_rbval(g_pre, poly_splat_tmp, pb2.p, "\n");
      emit_indent(g_pre, g_indent);
      if (step_item) {
        buf_printf(g_pre, "if (SP_UNLIKELY(sp_poly_is_empty_step(_t%d))) _t%d = sp_box_nil(); int _fs%d = 0;\n",
                   poly_splat_tmp, poly_splat_tmp, poly_splat_tmp);
      }
      /* (a step that yielded no value binds the parameter nil) */
      else if (self_ty == TY_POLY)
        buf_printf(g_pre, "if (SP_UNLIKELY(sp_poly_is_empty_step(_t%d))) _t%d = sp_box_nil(); "
                          "int _fs%d = sp_yielded_packed(sp_poly_yields_pair(lv_%s), _t%d);\n",
                   poly_splat_tmp, poly_splat_tmp, poly_splat_tmp, rename_local("__self"), poly_splat_tmp);
      else
        buf_printf(g_pre, "if (SP_UNLIKELY(sp_poly_is_empty_step(_t%d))) _t%d = sp_box_nil(); "
                          "int _fs%d = sp_yielded_packed(lv_%s ? lv_%s->yields_pair : 0, _t%d);\n",
                   poly_splat_tmp, poly_splat_tmp, poly_splat_tmp, rename_local("__self"), rename_local("__self"), poly_splat_tmp);
      free(pb2.p);
    }
    else if (ty_is_array(at) || ar.elem == TY_POLY) {
      splat_at = at;
      splat_tmp = ++g_tmp;
      Buf sb; memset(&sb, 0, sizeof sb);
      if (!emit_empty_literal_as(c, inner, at, &sb)) emit_expr(c, inner, &sb);
      emit_indent(g_pre, g_indent);
      emit_ctype(c, at, g_pre);
      buf_printf(g_pre, " _t%d = %s;\n", splat_tmp, sb.p ? sb.p : "");
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", splat_tmp);
      free(sb.p);
      /* a local whose length nothing can change holds every element of the
         literal it was assigned (splat_local_sure_lit): the parameters those
         reach bind them without a length test, as the analysis bound them
         without a nil */
      if (inner != yargs[0] && (ar.elem == TY_INT || ar.elem == TY_FLOAT || ar.elem == TY_STRING)) {
        int lit = splat_local_sure_lit(c, inner);
        if (lit >= 0) nt_arr(nt, lit, "elements", &splat_sure);
      }
      /* the one value a splat leaves is auto-splatted, as a lone yielded
         Array is: `yield(*[[1, 2]])` into `|a, b|` binds 1 and 2 */
      if (inner != yargs[0] && ar.elem == TY_POLY && autosplat) {
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "if (_t%d && _t%d->len == 1) { sp_RbVal _e = sp_PolyArray_get(_t%d, 0); "
                          "if (_e.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_e.cls_id)) "
                          "_t%d = sp_poly_to_poly_array(_e); }\n",
                   splat_tmp, splat_tmp, splat_tmp, splat_tmp);
      }
    }
  }
  if (splat_tmp >= 0) {
    emit_block_binds_gathered(c, blk, splat_tmp, splat_at, splat_sure, ykw, yargs && yc > 0 ? yargs[0] : blk,
                              b, indent, as_expr, bi);
    return;
  }
  Buf bprbuf; memset(&bprbuf, 0, sizeof bprbuf);
  for (int k = 0; ; k++) {
    const char *bp = block_param_name(c, blk, k);
    if (!bp) break;
    /* The block's own param name resolves at the block's definition depth:
       renames pushed by the enclosing method-inline must not capture it. */
    bi_block_side(bi);
    buf_setf(&bprbuf, "%s", rename_local(bp));
    bi_method_side(bi);
    const char *bpr = bprbuf.p;
    if (!as_expr) emit_indent(b, indent);
    buf_printf(b, "lv_%s = ", bpr);
    if (poly_splat_tmp >= 0) {
      LocalVar *bl = bsc ? scope_local(bsc, bp) : NULL;
      if (!bl && bsc) bl = scope_local(bsc, bpr);
      Repr br = bl ? repr_of_slot(c, bl) : (Repr){ .as_ty = TY_UNKNOWN };
      TyKind bt = br.as_ty; int bh = br.handle;
      char psrc[160];
      if (k == 0)
        snprintf(psrc, sizeof psrc, "(_fs%d ? sp_poly_index_poly(_t%d, sp_box_int(0)) : _t%d)",
                 poly_splat_tmp, poly_splat_tmp, poly_splat_tmp);
      else
        snprintf(psrc, sizeof psrc, "(_fs%d ? sp_poly_index_poly(_t%d, sp_box_int(%d)) : sp_box_nil())",
                 poly_splat_tmp, poly_splat_tmp, k);
      if (ty_is_untyped(bt)) buf_puts(b, psrc);
      else emit_unbox_repr(c, br, psrc, b);
    }
    else if (k < yc) {
      /* boxed into a poly slot, unboxed into a typed one, and an empty `[]`
         or `{}` (untyped) given its poly form, as every arm binds a value;
         a parameter that is the shared handle takes a handle yielded to it
         itself (yield_splice_handles) */
      LocalVar *bl = bsc ? scope_local(bsc, bp) : NULL;
      if (!bl && bsc) bl = scope_local(bsc, bpr);
      Buf hb; memset(&hb, 0, sizeof hb);
      if (repr_of_slot(c, bl).handle && emit_handle_var_ref(c, yargs[k], b)) {}
      /* a boxed parameter takes the handle's own box, or nil when the
         variable holds none (the handle is NULL for a nil) */
      else if (bl && bl->type == TY_POLY && emit_handle_var_ref(c, yargs[k], &hb))
        buf_printf(b, "sp_box_nullable_obj(%s, SP_BUILTIN_STRBUF)", hb.p);
      else emit_block_arg_coerced_lv(c, yargs[k], bl, bl ? bl->type : TY_UNKNOWN, b);
      free(hb.p);
    }
    else {
      LocalVar *bl = scope_local(bsc, bp);
      if (!bl && bsc) bl = scope_local(bsc, bpr);
      TyKind bt = bl ? bl->type : TY_INT;
      /* a parameter the yield leaves out is nil: an oint slot holds that */
      if (bl && oint_kind(bt) && slot_is_oint(bl)) buf_puts(b, oint_nil(bt));
      else buf_puts(b, bt == TY_RANGE ? "(sp_Range){0}" : default_value_from_compiler(c, bt));
    }
    buf_puts(b, as_expr ? "; " : ";\n");
  }
  free(bprbuf.p);
  /* Distribution counts: the yields are direct, so they resolve statically
     from yc (a splat's gather binds by emit_block_binds_gathered). */
  int ot_static = 0, ps_static = 0;
  block_fill(P, O, Q, R, yc, &ot_static, &ps_static);
  const char *brest = block_rest_name(c, blk);
  /* Optional block params (`|a, b=10|`): bind from the args left over after
     the requireds (pre AND post) are satisfied, else the declared default. */
  Buf oprbuf; memset(&oprbuf, 0, sizeof oprbuf);
  for (int oi = 0; ; oi++) {
    const char *op = block_opt_name(c, blk, oi);
    if (!op) break;
    bi_block_side(bi);
    buf_setf(&oprbuf, "%s", rename_local(op));
    bi_method_side(bi);
    const char *opr = oprbuf.p;
    LocalVar *ol = bsc ? scope_local(bsc, op) : NULL;
    TyKind ot = ol ? repr_of_slot(c, ol).as_ty : TY_UNKNOWN;
    int dv = block_opt_default(c, blk, oi);
    int yi = P + oi;
    const char *odflt = ot == TY_RANGE ? "(sp_Range){0}" : default_value_from_compiler(c, ot);
    if (!as_expr) emit_indent(b, indent);
    buf_printf(b, "lv_%s = ", opr);
    if (oi < ot_static) {
      /* an optional that is the shared handle takes a handle yielded to it
         itself (yield_splice_handles), as a required one does */
      if (!(repr_of_slot(c, ol).handle && emit_handle_var_ref(c, yargs[yi], b)))
        emit_block_arg_coerced_lv(c, yargs[yi], ol, ot, b);
    }
    else if (dv >= 0) {
      emit_block_default_arm(c, ol, dv, ot, bi, indent, b);
    }
    else {
      buf_puts(b, odflt);
    }
    buf_puts(b, as_expr ? "; " : ";\n");
  }
  free(oprbuf.p);
  /* A trailing rest parameter (`|*a|`) collects the yielded arguments past the
     requireds into a fresh array. */
  int rest_tmp = -1; Buf rest_lv; memset(&rest_lv, 0, sizeof rest_lv);
  if (brest) {
    bi_block_side(bi);
    buf_setf(&rest_lv, "%s", rename_local(brest));
    bi_method_side(bi);
    /* Build into a fresh temp, assign the rest param LAST: a yielded arg can
       reference the same (renamed) C slot the rest param occupies -- e.g. a
       sole-rest block whose name collides with the inlined method's own
       param (`def m(a) yield a end; m(x) { |*a| a }`). Assigning the slot
       first made the push read the fresh empty array as its own element. */
    int trest = ++g_tmp;
    if (!as_expr) emit_indent(b, indent);
    buf_printf(b, "sp_PolyArray *_t%d = sp_PolyArray_new();%s", trest, as_expr ? " " : "\n");
    if (!as_expr) emit_indent(b, indent);
    buf_printf(b, "SP_GC_ROOT(_t%d);%s", trest, as_expr ? " " : "\n");
    for (int j = P + ot_static; j < yc - Q; j++) {
      if (!as_expr) emit_indent(b, indent);
      buf_printf(b, "sp_PolyArray_push(_t%d, ", trest);
      emit_boxed(c, yargs[j], b);
      buf_puts(b, as_expr ? "); " : ");\n");
    }
    rest_tmp = trest;
  }
  /* Post-required params (`|a, *b, c, d|`): bind after the pre/optional/rest
     consumption point, left-to-right; missing positions bind the slot nil. */
  if (Q > 0) {
    Buf qprbuf; memset(&qprbuf, 0, sizeof qprbuf);
    for (int qi = 0; qi < Q; qi++) {
      const char *qp = block_post_name(c, blk, qi);
      if (!qp) continue;   /* anonymous post: consumes a slot, binds nothing */
      bi_block_side(bi);
      buf_setf(&qprbuf, "%s", rename_local(qp));
      bi_method_side(bi);
      const char *qpr = qprbuf.p;
      LocalVar *ql = bsc ? scope_local(bsc, qp) : NULL;
      TyKind qt = ql ? ql->type : TY_UNKNOWN;
      const char *qdflt = qt == TY_RANGE ? "(sp_Range){0}" : default_value_from_compiler(c, qt);
      if (!as_expr) emit_indent(b, indent);
      buf_printf(b, "lv_%s = ", qpr);
      int idx = ps_static + qi;
      /* a post that is the shared handle takes a handle yielded to it
         itself (yield_splice_handles), as a required one does */
      if (idx < yc && repr_of_slot(c, ql).handle && emit_handle_var_ref(c, yargs[idx], b)) {}
      else if (idx < yc) emit_block_arg_coerced_lv(c, yargs[idx], ql, qt, b);
      else buf_puts(b, ql && oint_kind(qt) && slot_is_oint(ql) ? oint_nil(qt) : qdflt);
      buf_puts(b, as_expr ? "; " : ";\n");
    }
    free(qprbuf.p);
  }
  /* Ruby evaluates every yielded argument for its side effects, even ones no
     block param binds -- an empty or under-arity block still runs the arg
     expression (`yield(@f = Foo.new)` must set @f). The loops above emitted only
     the bound args; a rest param collects and thereby evaluates the middle, but
     with no rest those dropped middle args would be lost. Evaluate them here for
     effect (#3209). */
  if (!brest) {
    /* with no rest the posts take the values right after the optionals, so
       the dropped ones are those past the posts: counted back from the end,
       a post's own value ran twice and the last extra never did */
    for (int j = ps_static + Q; j < yc; j++) {
      Buf vb; memset(&vb, 0, sizeof vb); emit_expr_for_effect(c, yargs[j], &vb);
      if (!as_expr) emit_indent(b, indent);
      buf_printf(b, "(void)(%s)%s", vb.p ? vb.p : "0", as_expr ? "; " : ";\n");
      free(vb.p);
    }
  }
  emit_block_binds_close(c, blk, ykw, bsc, rest_tmp, rest_lv.p, b, indent, as_expr, bi);
  free(rest_lv.p);
}

/* Is a block's tail a raise of no type, which the splice coerces into the
   yield's slot of type want_ty: a call no class answers (the gate's
   NoMethodError, an sp_RbVal, which a boxed slot takes as it is unless
   --int-overflow=promote made the slot boxed), or a read of a constant
   defined nowhere (a Class placeholder, which no other slot takes, a boxed
   one included)? */
static int block_tail_raises_untyped(Compiler *c, int tail, TyKind want_ty) {
  if (ty_is_nil_void_or_unknown(want_ty)) return 0;
  /* (a parenthesized sequence answers its last statement: `(p 1;
     Gadget.new).save(1)`, whose call is moved into the parentheses) */
  for (int d = 0; d < 64 && tail >= 0 && nt_kind(c->nt, tail) == NK_ParenthesesNode; d++) {
    int body = nt_ref(c->nt, tail, "body"), n = 0;
    const int *bs = body >= 0 && nt_kind(c->nt, body) == NK_StatementsNode ? nt_arr(c->nt, body, "body", &n) : NULL;
    if (n <= 0 || !bs) return 0;
    tail = bs[n - 1];
  }
  if (const_read_raises(c, tail)) return 1;
  if (nt_kind(c->nt, tail) != NK_CallNode) return 0;
  /* a Method's call with no value into a boxed slot (`(1..2).method(:initialize).call(1, 3)`, which
     raises FrozenError): it is called through its target's raw carrier, an sp_int, not a box */
  int recv = nt_ref(c->nt, tail, "receiver");
  if (want_ty == TY_POLY && ty_is_unknown_or_void(repr_as_ty(c, tail)) && recv >= 0 &&
      repr_as_ty(c, recv) == TY_METHOD && is_call_or_yield(nt_str(c->nt, tail, "name"))) return 1;
  if (repr_as_ty(c, tail) != TY_UNKNOWN) return 0;
  /* a boxed slot takes the gate's raise as it is, but not a call that
     answers no value (a `super` with no method above, `(const char *)0`
     after it), one that never returns, or one no class answers (`nil.at(0)`,
     its placeholder 0) */
  return want_ty != TY_POLY || g_promote_mode ||
         call_answers_no_value(c, tail) || call_never_returns(c, tail) || call_unanswered_boxed(c, tail) ||
         /* (a number's operator over such a raise, `2 * b.missing`: the C number, not a box) */
         (recv >= 0 && ty_is_int_or_float(repr_as_ty(c, recv)) && is_arith_op(nt_str(c->nt, tail, "name")));
}

/* Is id an ivar write whose statement form ends in its assigned mark
   (ivar_write_mark: the program asks defined? of the ivar)? */
static int ivar_write_tail_marked(Compiler *c, int id) {
  NodeKind k = id >= 0 ? nt_kind(c->nt, id) : NK_NONE;
  if (k != NK_InstanceVariableWriteNode && k != NK_InstanceVariableOrWriteNode &&
      k != NK_InstanceVariableOperatorWriteNode) return 0;
  char mk[300];
  const char *m = ivar_write_mark(c, id, mk, sizeof mk);
  if (m && m != mk) free((void *)m);
  return m != NULL;
}
static int block_tail_lacks_value(Compiler *c, int id, int poly) {
  if (id < 0 || nt_kind(c->nt, id) != NK_CallNode) return 0;
  if (repr_as_ty(c, id) != TY_VOID && repr_as_ty(c, id) != TY_UNKNOWN) return 0;
  const char *nm = nt_str(c->nt, id, "name");
  int recv = nt_ref(c->nt, id, "receiver");
  if (cplan_kernel_raise(c, id, g_cg.self.ie_class_id, g_cg.self.emitting_class_id)) return 0;
  if (call_never_returns(c, id)) return 1;
  if (!poly || !nm) return 0;
  /* a call bound to a void method through a constant or an object receiver
     (`g { C.unknown(x) }`, C.unknown only raising): its value form is the
     String's nil, `(const char *)0`, which the boxed slot does not take */
  if (call_answers_no_value(c, id)) return 1;
  if (recv >= 0 && nt_kind(c->nt, recv) != NK_SelfNode) return 0;
  int mi = comp_self_call_mi(c, id, nm);
  return mi >= 0 && method_is_void(&c->scopes[mi]);
}

/* Whether the block a site passes (g_block_id) is empty, or its last
   statement is nil or has no type: the block whose call a forwarder's arm
   ends in. */
static int block_site_tail_untyped(Compiler *c) {
  const NodeTable *nt = c->nt;
  if (g_cg.yield.block_id < 0 || nt_kind(nt, g_cg.yield.block_id) != NK_BlockNode) return 0;
  int body = nt_ref(nt, g_cg.yield.block_id, "body"), n = 0;
  const int *bd = body >= 0 ? nt_arr(nt, body, "body", &n) : NULL;
  return !bd || n == 0 || ty_is_nil_void_or_unknown(repr_as_ty(c, bd[n - 1]));
}

/* The body of a caller's block, spliced into the callee, is the caller's
   code: `self` and the emitting class, the lowered context and the block proc
   a yield in it calls go back to the caller's, and each fallback moves up to
   the block one level further out. */
static void yield_hand_to_caller(void) {
  if (g_cg.yield.self_fallback) {
    g_cg.self.self = g_cg.yield.self_fallback;
    g_cg.self.self_deref = g_cg.yield.self_deref_fallback;
    g_cg.self.emitting_class_id = g_cg.yield.emitting_class_fallback;
    g_cg.self.ie_class_id = g_cg.yield.ie_class_fallback;
  }
  /* the block one level out is now g_block_id: its self comes with it */
  g_cg.yield.self_fallback = g_cg.yield.self_fallback2;
  g_cg.yield.self_deref_fallback = g_cg.yield.self_deref_fallback2;
  g_cg.yield.emitting_class_fallback = g_cg.yield.emitting_class_fallback2;
  g_cg.yield.ie_class_fallback = g_cg.yield.ie_class_fallback2;
  /* ... and the caller's lowered context & forwarded proc */
  g_cg.fn.current_scope_is_lowered = g_cg.yield.lowered_fallback;
  g_cg.fn.lowered_blk_name = g_cg.yield.lowered_blk_fallback;
  g_cg.yield.proc_ref = g_cg.yield.proc_ref_fallback;
  g_cg.yield.slot_ty = g_cg.yield.slot_ty_fallback;
  g_cg.yield.slot_handle = g_cg.yield.slot_handle_fallback;
  g_cg.yield.proc_ref_fallback = g_cg.yield.proc_ref_fallback2;
  g_cg.yield.slot_ty_fallback = g_cg.yield.slot_ty_fallback2;
  g_cg.yield.slot_handle_fallback = g_cg.yield.slot_handle_fallback2;
}
/* The fallback level that spliced block `was` consumed, refilled from the
   yield-target entries when the block now current has one. */
static void yield_refill_fallback(int was) {
  int fe = (g_ytgt_cur >= 0 && g_ytgt[g_ytgt_cur].blk == was) ? g_ytgt[g_ytgt_cur].up : -1;
  if (fe >= 0 && g_ytgt[fe].blk != g_cg.yield.block_id) fe = -1;
  g_ytgt_cur = fe;
  if (fe >= 0) yield_target_enter(fe);
}

/* The splice of the literal block g_block_id where a yield (or a call of
   the block) runs it: its parameters bound to site's arguments and its
   body emitted in place, as statements at `indent`, or with as_expr as a
   statement expression whose value is the block's, read into a slot of
   type want_ty. */
static void emit_block_invoke_spliced(Compiler *c, int site, Buf *b, int indent, int as_expr,
                                      TyKind want_ty, int want_h, int want_oint, const char *frame, int frame_first) {
  /* want_ty: the consumer's slot type for the block's value (the YieldNode's
     unified type). A poly slot must receive sp_RbVal even when THIS block's
     tail is concrete (a yield-result union of an rbs-seeded Hash and a class
     instance reached the boxed slot without a box, #3278). */
  int want_poly = as_expr && want_ty == TY_POLY;
  /* the yield's value is wanted as an oint (an Integer / Float that can be nil) */
  int ywo = want_oint && as_expr && oint_kind(want_ty);
  const NodeTable *nt = c->nt;
  int blk = g_cg.yield.block_id;
  int bbody = nt_ref(nt, blk, "body");
  int yc; const int *yargs = nt_call_args(nt, site, &yc);
  /* emit_block_binds may run the values first into temps the binds read */
  int argov_saved = g_argov.n;
  /* The spliced body and the block's own parameter NAMES resolve at the
     block's DEFINITION-site rename depth (g_block_nren): the entries the
     enclosing method-inline pushed above that mark must not capture
     same-named block locals (a numbered `_1` used by both the callee's own
     block and the caller's, #3281). Block-side text emits with the callee's
     entries PARKED (copied out, count truncated) so a nested inline inside
     the body cannot clobber them; method-side (yield-arg) text restores
     them. */
  BiRen bi = { .cs_nren = g_ren.n };
  bi.bi_nren = g_cg.yield.block_nren < bi.cs_nren ? g_cg.yield.block_nren : bi.cs_nren;
  bi.cnt = bi.cs_nren - bi.bi_nren;
  #define BI_BLOCK_SIDE() bi_block_side(&bi)
  #define BI_METHOD_SIDE() bi_method_side(&bi)
  if (as_expr) buf_puts(b, "({ ");
  if (frame && frame_first) {
    /* the values that do something or read the registers run ahead, out of the block's frame */
    emit_args_before_match_regs(c, yargs, yc, g_pre);
    buf_puts(b, frame);
  }
  /* Bind the call's literal block as a value; lexical yield stays unchanged. */
  const char *bpn = used_block_param(c, blk);
  if (bpn && bpn[0]) {
    int cb = call_literal_block(c, site), t = -1;
    if (cb >= 0) {
      emit_args_before(c, yargs, yc, NULL, 0, g_pre);
      int kw = nt_argv_kwh(nt, yargs, yc);
      if (kw >= 0 && nt_hash_has_splat(nt, kw)) {
        int kt = hold_operand_pre_repr(c, kw, repr_of(c, kw), ++g_tmp, 1);
        view_hold(view_bind_temp(kw, kt));
      }
      t = hoist_block_proc(c, cb);
    }
    char ref[32] = "NULL"; if (t >= 0) snprintf(ref, sizeof ref, "_t%d", t);
    BI_BLOCK_SIDE();
    Scope *bsc = comp_scope_of(c, blk); LocalVar *blv = bsc ? scope_local(bsc, bpn) : NULL;
    emit_param_cell_fresh(c, blk, bpn, b, as_expr ? 0 : indent);
    if (emit_proc_cell_lvalue(c, blk, bpn, b)) buf_printf(b, "%s);\n", ref);
    else if (blv && blv->is_cell) {
      emit_local_ref(c, blk, bpn, b); buf_puts(b, " = ");
      emit_boxed_text(c, TY_PROC, ref, b); buf_puts(b, ";\n");
    }
    else emit_iter_param_assign(c, blk, bpn, rename_local(bpn), TY_PROC, ref, b, indent);
    BI_METHOD_SIDE();
  }
  emit_block_binds(c, blk, yargs, yc, b, indent, as_expr, &bi);
  /* the binds ran the yielded values, in the yielding method's `$~` frame */
  if (frame && !frame_first) buf_puts(b, frame);
  /* a parameter bound from a versioned loop's index reads as that index in
     the body (hcv_alias_param), on the block's side below; a yield that
     spreads binds its parameters from the gathered values, not argument k
     to parameter k (`yield(*pre, i)`), so it has none */
  int hcv_amark = hcv_alias_mark(), hcv_idx[4], hcv_nidx = 0;
  int hcv_spread = yargs && call_args_need_spread(c->nt, yargs, yc);
  for (int k = 0; !hcv_spread && k < yc && hcv_nidx < 4; k++)
    if (hcv_yield_arg_is_index(c, yargs[k])) hcv_idx[hcv_nidx++] = k;
  /* Keep the rename table active for the block body: the block's variable
     references are in the same lexical scope as the surrounding inlined
     method, so renames like x → _y3_x must stay visible. Nested inlines
     inside the block body append at the current g_nren and self-restore.
     Set g_block_id to the fallback (the block active before the enclosing
     inline started) so that a nested `yield` inside the block chains to
     the outermost caller's block rather than going dead. */
  CgEmitState sv_cg = cg_frame_enter();
  int sv_ytgt_cur = g_ytgt_cur;
  int svb = sv_cg.yield.block_id;
  g_cg.yield.block_id = g_cg.yield.fallback;
  g_cg.yield.fallback = -1;
  g_cg.loop.enum_item_empty_tmp = 0;
  /* the body is block-definition-site code: emit it below the callee's
     rename entries, and pair the fallback block with ITS depth so a nested
     yield inside the body splices at the right level */
  BI_BLOCK_SIDE();
  g_cg.yield.block_nren = g_cg.yield.fallback_nren;
  for (int q = 0; q < hcv_nidx; q++) hcv_alias_param(c, blk, hcv_idx[q]);
  /* The block body about to be emitted is g_block_owner_param_name's own code */
  g_cg.yield.block_param_name = g_cg.yield.block_owner_param_name;
  g_cg.yield.block_owner_param_name = g_cg.yield.fallback_param_name;
  /* the block body executes in its DEFINITION site's break scope */
  g_cg.loop.brk_ser_var = g_cg.yield.block_brk_var;
  g_cg.loop.brk_ensure_base = g_cg.yield.block_brk_ebase;
  g_cg.loop.brk_exc_base = g_cg.yield.block_brk_exc_base;
  g_cg.loop.brk_rescue_base = g_cg.yield.block_brk_rescue_base;
  g_cg.yield.block_brk_var = g_cg.yield.blk_brk_fallback;
  g_cg.yield.block_brk_ebase = g_cg.yield.blk_brk_efallback;
  /* The block body lexically belongs to the REAL enclosing function: a
     `return` inside it exits that method, not the inlined region. */
  g_cg.fn.method_pr_label = g_cg.fn.fn_pr_label; g_cg.fn.method_pr_var = g_cg.fn.fn_pr_var;
  /* (and the slot's form: an inline answering its oint set g_ret_oint) */
  g_cg.fn.ret_type = g_cg.fn.fn_ret_type; g_cg.fn.ret_handle = g_cg.fn.fn_ret_handle; g_cg.fn.ret_oint = g_cg.fn.fn_ret_oint;
  g_cg.fn.method_pr_exc_depth = 0;   /* the real function's funnel sits at depth 0 */
  g_cg.fn.method_pr_rescue_depth = 0;
  g_cg.fn.method_pr_ensure_depth = 0;
  /* ... unless the block was written in a method body that is itself
     spliced: its `return` leaves that inline */
  { const BlockRetHome *h = block_ret_home(blk);
    if (h) set_return_home(*h);
  }
  yield_hand_to_caller();
  yield_refill_fallback(svb);
  /* A `next` in a yielded block leaves the BLOCK with its value */
  int nx_own = vp_first_jump(nt, bbody, VJ_NEXT) >= 0;
  char nxbuf[32]; int nx_tmp = 0;
  int nx_carried = 0;   /* the splice ends in the `next` carrier, its value */
  int bn3 = 0; const int *bd3 = bbody >= 0 ? nt_arr(nt, bbody, "body", &bn3) : NULL;
  TyKind nx_bt = TY_NIL; int nx_h = 0; int nx_tail_stmt = 0;
  if (nx_own) {
    g_cg.loop.exc_base = g_cg.fn.exc_frame_depth; g_cg.loop.rescue_base = g_cg.fn.rescue_save_depth;
    g_cg.loop.ensure_base = g_cg.fn.ensure_depth;
    g_cg.loop.c_depth++;
    if (as_expr) {
      nx_bt = bn3 > 0 ? repr_as_ty(c, bd3[bn3 - 1]) : TY_NIL;
      /* A void tail (a call to a method that always raises) produces no
         value, and method_call_ret types it nil for the call. Joined raw,
         VOID and an Integer `next` made the carrier poly while the call was
         typed Integer, and the boxed carrier did not fit the call's sp_int.
         An untyped tail stays as it is: method_call_ret takes the `next`
         type alone for it, and so does the join below. */
      if (nx_bt == TY_VOID) nx_bt = TY_NIL;
      /* the block's value is its tail OR a `next v`: a nil tail with an
         Integer next is the nullable Integer, not nil */
      { TyKind nxv = block_next_value_ntype(c, bbody);
        if (!ty_is_unknown_or_void(nxv)) nx_bt = ty_unify(nx_bt, nxv); }
      /* a yield read as the shared handle: the carrier
         is the handle, which each `next` and the tail hand on */
      if (want_h) { nx_bt = TY_STRING; nx_h = 1; }
      if (bn3 > 0) {
        NodeKind tty3_k = nt_kind(nt, bd3[bn3 - 1]);
        nx_tail_stmt = (tty3_k == NK_IfNode || tty3_k == NK_CaseNode ||
                                nt_is_while_or_until_kind(tty3_k) ||
                                tty3_k == NK_BeginNode || tty3_k == NK_NextNode ||
                                tty3_k == NK_ReturnNode);
      }
      nx_tmp = ++g_tmp;
      snprintf(nxbuf, sizeof nxbuf, "_t%d", nx_tmp);
      g_cg.loop.next_var = nxbuf;
      /* (a number carrier read where the yield is boxed is boxed too) */
      /* (and so is any carrier of a body that diverges: its tail types no
         site, the boxed slot reads the splice as it is, and the carrier is
         the splice's value) */
      int string_result = ty_is_string(nx_bt);
      /* (an Array or a Hash too, beside a tail that raises: `{ next [1] if c; P::A }` at a yield boxed for another
         site's block) */
      g_cg.loop.res_poly = nx_bt == TY_POLY || (want_poly && (string_result || ty_is_object(nx_bt) ||
                                                       oint_kind(nx_bt) || stmts_diverge(c, bbody) ||
                                                       ((ty_is_array(nx_bt) || ty_is_hash(nx_bt)) && bn3 > 0 &&
                                                        const_read_raises(c, nt_paren_single(nt, bd3[bn3 - 1])))));
      /* a `next nil` into an Integer or Float slot is the slot's nil, and
         a `next` into the handle carrier adopts its value */
      g_cg.loop.next_ty = (nx_bt == TY_INT || nx_bt == TY_FLOAT || nx_bt == TY_STRING || nx_h ||
                      nx_bt == TY_BOOL || ty_is_array(nx_bt) || ty_is_hash(nx_bt)) ? nx_bt : TY_UNKNOWN;
      if ((nx_bt == TY_SYMBOL || nx_bt == TY_NIL) && next_value_emitted_boxed(c, bbody)) g_cg.loop.next_ty = nx_bt;
      g_cg.loop.next_handle = nx_h;
      g_cg.loop.next_oint = ywo && oint_kind(nx_bt);
      /* the carrier holds the value while an `ensure` the block leaves
         through runs, before the yield's caller takes it: rooted then
         (emit_bv_root), whatever it holds */
      if (g_cg.loop.res_poly) {
        buf_printf(b, "sp_RbVal _t%d = sp_box_nil(); ", nx_tmp);
        if (string_result) buf_printf(b, "SP_GC_ROOT_RBVAL(_t%d); ", nx_tmp);
        else if (emit_bv_root(c, bbody, TY_POLY, nx_tmp, b)) buf_puts(b, " ");
      }
      else if (g_cg.loop.next_oint) buf_printf(b, "%s _t%d = %s; ", oint_ctype(nx_bt), nx_tmp, oint_nil(nx_bt));
      else if (nx_bt == TY_INT || nx_bt == TY_BOOL || nx_bt == TY_SYMBOL)
        buf_printf(b, "sp_int _t%d = 0; ", nx_tmp);
      else if (proc_slot_is_ptr(nx_bt)) {
        /* (a by-value object has no NULL: its slot starts zeroed) */
        emit_repr_ctype(c, repr_rendered(c, nx_bt, nx_h), b);
        buf_printf(b, " _t%d = %s; ", nx_tmp, comp_ty_value_obj(c, nx_bt) ? res_zero(c, nx_bt, 0) : "NULL");
        if (ty_is_array(nx_bt) || ty_is_hash(nx_bt)) {
          emit_gc_root_tmp(c, nx_bt, nx_tmp, b); buf_puts(b, " ");
        }
        else if (emit_bv_root_h(c, bbody, nx_bt, nx_h, nx_tmp, b)) buf_puts(b, " ");
      }
      /* a Float, a Range, a Rational ...: the carrier is the value's own C
         type, not the sp_int it was declared as (a Float next truncated, a
         Range one did not build) */
      else if (nx_bt != TY_UNKNOWN && nx_bt != TY_VOID && nx_bt != TY_NIL && nx_bt != TY_POLY && is_scalar_ret(nx_bt) &&
               (nx_bt == TY_FLOAT || nx_bt == TY_RANGE || nx_bt == TY_FLOAT_RANGE || nx_bt == TY_STR_RANGE ||
                nx_bt == TY_RATIONAL || nx_bt == TY_COMPLEX || nx_bt == TY_TIME || nx_bt == TY_CLASS)) {
        emit_ctype(c, nx_bt, b);
        buf_printf(b, " _t%d = %s; ", nx_tmp, res_zero(c, nx_bt, 0));
        if (emit_bv_root(c, bbody, nx_bt, nx_tmp, b)) buf_puts(b, " ");   /* a String Range's ends */
      }
      else {
        /* type-opaque tail (e.g. the body IS the `next`): ride a plain
           sp_int carrier starting at 0; the next-var stays active so a
           valued `next` still delivers. */
        buf_printf(b, "sp_int _t%d = 0; ", nx_tmp);
      }
      buf_puts(b, "do { ");
    }
    else {
      g_cg.loop.next_var = NULL; g_cg.loop.res_poly = 0; g_cg.loop.next_ty = TY_UNKNOWN; g_cg.loop.next_handle = 0; g_cg.loop.next_oint = 0;
      emit_indent(b, indent); buf_puts(b, "do {\n");
    }
  }
  /* A `redo` in the block re-runs the block's body with the same arguments,
     not the loop around the yield: the label goes on the splice, after the
     parameters are bound. The loop's own label re-ran the callee's loop body
     (a builtin's `buf << x` pushed the element again), and a yield outside
     any loop had none at all (`continue` outside a loop). */
  int rd_lbl = (bbody >= 0 && vp_first_jump(nt, bbody, VJ_REDO) >= 0) ? redo_label_push(bbody) : 0;
  /* ...and after the body's setup, its locals' reset and the parameter
     rebindings (block_param_rebind_len), which a redo does not re-run. The
     arms below that emit the statements one by one place it after the
     rebindings; emit_stmts places it for the last arm. */
  int rd_head = rd_lbl ? block_param_rebind_len(nt, bbody) : 0;
  if (nx_own && as_expr && g_cg.loop.next_var && !nx_tail_stmt && bn3 > 0) {
    /* the block's locals are fresh on every call, as in the arms below
       (block_of_body builds the map on first use: read off the compiler
       before any block body had been emitted, it was not there yet, and a
       block spliced into an expression kept the previous call's locals) */
    if (block_of_body(c, bbody) >= 0) emit_block_locals_reset(c, block_of_body(c, bbody), b, 0);
    for (int k3 = 0; k3 < bn3 - 1; k3++) {
      if (rd_lbl && k3 == rd_head) buf_printf(b, "_redo_%d: ; ", rd_lbl);
      emit_stmt(c, bd3[k3], b, 0);
    }
    if (rd_lbl && rd_head >= bn3 - 1) buf_printf(b, "_redo_%d: ; ", rd_lbl);
    /* the tail's prelude stays inside the splice, after the parameter
       bindings: hoisted to the enclosing statement, an array literal tail
       (`{ |x| next [] if x == 2; [x] }`) was built from the parameter's
       slot before the element was bound into it */
    /* An untyped call tail (a method no class answers) is lowered to its
       NoMethodError raise, or to a nil placeholder on a dynamic receiver. It
       has no value to store: the slot the `next` values type already holds
       nil. Assigned, the raise's sp_RbVal went into an sp_int slot for
       `{ next 5 if c; obj.missing }`, and the C did not compile. */
    int tl3 = bd3[bn3 - 1];
    TyKind tlt3 = repr_as_ty(c, tl3);
    /* (so does a parenthesized sequence of no type ending in one: `(a; obj.missing)`) */
    int tl3v = tl3;
    if (nt_kind(nt, tl3) == NK_ParenthesesNode && (vp_one(nt, tl3, VPS_NONE, &tl3v) != VP1_NODE ||
                                                   !ty_is_unknown_or_void(repr_as_ty(c, tl3v))))
      tl3v = tl3;
    int void_tail = (ty_is_unknown_or_void(tlt3)) &&
                    nt_kind(nt, tl3v) == NK_CallNode && nt_ref(nt, tl3v, "receiver") >= 0;
    /* nor does a tail whose value, like every `next`'s, is nil: the carrier
       is opaque, and an inlined method's own result slot (sp_RbVal when its
       body holds a bare `return`) did not fit the sp_int carrier */
    if (nx_bt == TY_NIL) void_tail = 1;
    /* nor does a raise: it never returns, and stored, its void went into
       the carrier (`{ next "n" if c; raise "b" }` did not build) */
    if (nt_kind(nt, nt_paren_single(nt, tl3)) == NK_CallNode && stmts_diverge(c, bbody)) void_tail = 1;
    /* nor does a read of a constant that raises (one defined nowhere, a private one read through its scope): its
       Class placeholder went into the carrier (`{ next [1] if c; P::A }` did not build) */
    if (const_read_raises(c, nt_paren_single(nt, tl3))) void_tail = 1;
    { Buf tb; memset(&tb, 0, sizeof tb);
      CgPre svp3 = cg_pre_enter(b, 0);
      if (void_tail) emit_expr(c, tl3, &tb);
      else if (g_cg.loop.res_poly) emit_boxed(c, tl3, &tb);
      else if (g_cg.loop.next_oint && oint_kind(nx_bt)) emit_oint_expr(c, tl3, nx_bt, &tb);   /* the next-var is the oint */
      else if (nx_h) emit_strbuf_handle_of(c, tl3, &tb);
      else emit_expr_slot(c, tl3, nx_bt, &tb);
      cg_pre_leave(svp3);
      if (void_tail) buf_puts(b, "(void)(");
      else buf_printf(b, "%s = ", nxbuf);
      buf_drain_to(&tb, b);
      if (void_tail) buf_puts(b, ")");
      }
    buf_puts(b, "; ");
  }
  else if (nx_own && as_expr && g_cg.loop.next_var && bn3 > 0 &&
           (nt_kind(nt, bd3[bn3 - 1]) == NK_IfNode || nt_kind(nt, bd3[bn3 - 1]) == NK_UnlessNode ||
            nt_kind(nt, bd3[bn3 - 1]) == NK_CaseNode || nt_kind(nt, bd3[bn3 - 1]) == NK_BeginNode)) {
    /* (a begin tail is the same: its body's and its rescues' values, `begin;
       c ? (next v) : w; end`, were run and dropped) */
    /* A conditional tail after a `next` guard (`next unless ok; k if c`):
       emitted as a plain statement, its arms computed the value and dropped
       it, so the block answered the carrier's nil and filter_map/select kept
       nothing (#7283). Emit it as a tail whose arms store into the carrier,
       as a `next` in one of them already does. */
    if (block_of_body(c, bbody) >= 0) emit_block_locals_reset(c, block_of_body(c, bbody), b, 0);
    for (int k3 = 0; k3 < bn3 - 1; k3++) {
      if (rd_lbl && k3 == rd_head) buf_printf(b, "_redo_%d: ; ", rd_lbl);
      emit_stmt(c, bd3[k3], b, 0);
    }
    if (rd_lbl && rd_head >= bn3 - 1) buf_printf(b, "_redo_%d: ; ", rd_lbl);
    const char *sv_rv = g_cg.fn.res.var; int sv_rp = g_cg.fn.res.poly; TyKind sv_rty = g_cg.fn.res.ty;
    int sv_rh = g_cg.fn.res.handle; int sv_ro = g_cg.fn.res.oint;
    g_cg.fn.res.var = nxbuf; g_cg.fn.res.poly = g_cg.loop.res_poly;
    g_cg.fn.res.ty = g_cg.loop.res_poly ? TY_POLY : nx_bt; g_cg.fn.res.handle = g_cg.loop.res_poly ? 0 : nx_h;
    g_cg.fn.res.oint = g_cg.loop.next_oint && !g_cg.loop.res_poly && oint_kind(nx_bt);   /* the carrier is the oint: the arms store that form */
    emit_stmt_tail(c, bd3[bn3 - 1], b, 0);
    g_cg.fn.res.var = sv_rv; g_cg.fn.res.poly = sv_rp; g_cg.fn.res.ty = sv_rty; g_cg.fn.res.handle = sv_rh; g_cg.fn.res.oint = sv_ro;
  }
  else if (as_expr && !nx_own && want_h && bn3 > 0 && !stmts_diverge(c, bbody)) {
    /* a yield read as the shared handle
       answers its block's String as one */
    /* (a block that ends in a raise has no String to answer: asked for its
       handle, `raise "b"` was wrapped as one, a void in sp_strface_h_bytes, and the
       C did not build. Its statements run in the arms below, and the slot
       takes the nil the end of the splice gives a body that diverges.) */
    if (block_of_body(c, bbody) >= 0) emit_block_locals_reset(c, block_of_body(c, bbody), b, 0);
    for (int k3 = 0; k3 < bn3 - 1; k3++) {
      if (rd_lbl && k3 == rd_head) buf_printf(b, "_redo_%d: ; ", rd_lbl);
      emit_stmt(c, bd3[k3], b, 0);
    }
    if (rd_lbl && rd_head >= bn3 - 1) buf_printf(b, "_redo_%d: ; ", rd_lbl);
    /* the tail's own setup stays inside the splice, after the parameter
       bindings (as the arms below keep it) */
    { Buf tb; memset(&tb, 0, sizeof tb);
      CgPre svp3 = cg_pre_enter(b, 0);
      emit_strbuf_handle_of(c, bd3[bn3 - 1], &tb);
      cg_pre_leave(svp3);
      buf_drain_to(&tb, b);
      }
    buf_puts(b, "; ");
  }
  else if (as_expr && !nx_own && bn3 > 0 &&
           nt_type(nt, bd3[bn3 - 1]) &&
           (nt_kind(nt, bd3[bn3 - 1]) == NK_IfNode ||
            nt_kind(nt, bd3[bn3 - 1]) == NK_UnlessNode ||
            nt_kind(nt, bd3[bn3 - 1]) == NK_CaseNode ||
            nt_kind(nt, bd3[bn3 - 1]) == NK_CaseMatchNode ||
            /* `wrap { risky rescue fallback }`: the statement form of a
               rescue modifier is an if/else over setjmp, whose two arms
               compute the value and drop it. Same void tail as the rest. */
            nt_kind(nt, bd3[bn3 - 1]) == NK_RescueModifierNode ||
            nt_kind(nt, bd3[bn3 - 1]) == NK_BeginNode ||
            /* a loop's value is nil: into a boxed slot, the boxed nil its
               expression form ends in (as statements the splice's value was
               the loop's trailing counter decrement, an int, #9488) */
            (want_poly && (nt_kind(nt, bd3[bn3 - 1]) == NK_WhileNode ||
                           nt_kind(nt, bd3[bn3 - 1]) == NK_UntilNode)) ||
            /* a String written to a variable, read as the String's text:
               the statement form's value is the variable's shared handle */
            (want_ty == TY_STRING && !want_h && block_tail_writes_string_var(c, bd3[bn3 - 1])) ||
            /* a number written to a variable that can be nil: the statement
               form's value is the variable's oint */
            (!ywo && block_tail_writes_oint_var(c, bd3[bn3 - 1])) ||
            block_tail_needs_value_form(c, bd3[bn3 - 1]))) {
    /* A GNU statement-expression's value is its last statement only when that
       statement is an EXPRESSION; a trailing if/case/begin STATEMENT yields
       void, so a block whose value is such a construct (`wrap { if c then a
       else b end }`) produced a void ({...}). Emit the tail value-compound as
       an expression (a bare-expression tail already carries its value). */
    if (block_of_body(c, bbody) >= 0) emit_block_locals_reset(c, block_of_body(c, bbody), b, 0);
    for (int k3 = 0; k3 < bn3 - 1; k3++) {
      if (rd_lbl && k3 == rd_head) buf_printf(b, "_redo_%d: ; ", rd_lbl);
      emit_stmt(c, bd3[k3], b, 0);
    }
    if (rd_lbl && rd_head >= bn3 - 1) buf_printf(b, "_redo_%d: ; ", rd_lbl);
    /* the tail's own prelude stays INSIDE the splice, after the parameter
       bindings above it: hoisted to the enclosing statement, a forwarded
       proc's yield read the block parameter before it was bound */
    /* the expression itself is rendered aside first: an emitter writes its
       prelude while it is part-way through the expression text, and with
       the prelude buffer being `b` that text would have landed in the
       middle of a call's argument list (a proc-forwarded yield's rooted
       argument temp, #4662) */
    { Buf tb; memset(&tb, 0, sizeof tb);
      CgPre svp3 = cg_pre_enter(b, 0);
      /* into a boxed slot the tail goes boxed unless it already is one: a
         String mutator on a String held as the shared handle (`buf << x`)
         answered its bytes where the box was read (#8399), and an if or case
         over Strings (`b.call` answering `c ? s : t`) handed the bytes to
         an sp_RbVal slot. The box carries the handle, as `yield`'s does. */
      if (want_poly && repr_of(c, bd3[bn3 - 1]).kind != RK_BOXED)
        emit_boxed(c, bd3[bn3 - 1], &tb);
      else if (ywo) emit_oint_expr(c, bd3[bn3 - 1], want_ty, &tb);
      /* (a boxed tail into a slot of a settled scalar type, a begin over a call no class answers beside a block
         that yields an Integer: unboxed to it, as the slot reads it) */
      else if (!want_poly && repr_of(c, bd3[bn3 - 1]).kind == RK_BOXED && nt_kind(nt, bd3[bn3 - 1]) == NK_BeginNode &&
               is_scalar_ret(want_ty) && !ty_is_nil_void_or_unknown(want_ty)) {
        Buf eb; memset(&eb, 0, sizeof eb);
        emit_expr(c, bd3[bn3 - 1], &eb);
        emit_unbox_text(c, want_ty, eb.p ? eb.p : "sp_box_nil()", &tb);
        free(eb.p);
      }
      /* (a tail of no type that raises, `p a.missing` beside a block that yields true: run for the raise, the
         slot's placeholder after it, which the raise never reaches) */
      else if (!want_poly && !ywo && block_tail_raises_untyped(c, nt_paren_single(c->nt, bd3[bn3 - 1]), want_ty)) {
        Buf eb; memset(&eb, 0, sizeof eb);
        emit_expr(c, bd3[bn3 - 1], &eb);
        buf_printf(&tb, "((void)(%s), %s)", eb.p ? eb.p : "0", default_value_from_compiler(c, want_ty));
        free(eb.p);
      }
      /* (an if whose arms only raise is rendered boxed too) */
      else if (!want_poly && !ty_is_nil_void_or_unknown(want_ty) && untyped_cond_node(c, bd3[bn3 - 1]))
        emit_unresolved_coerced(c, bd3[bn3 - 1], want_ty, &tb);
      else emit_expr(c, bd3[bn3 - 1], &tb);
      cg_pre_leave(svp3);
      buf_drain_to(&tb, b);
      }
    buf_puts(b, "; ");
  }
  else if (as_expr && !nx_own && want_poly && bn3 > 0 &&
           nt_kind(nt, bd3[bn3 - 1]) == NK_CallNode && block_tail_arg_raises(c, bd3[bn3 - 1])) {
    /* a call whose `&` argument cannot become a block raises TypeError
       before it runs (`t { xs.each(&[1]) }`): its value never comes, and
       the boxed slot takes nil, where the statement form re-read the
       iterator's receiver into it */
    if (block_of_body(c, bbody) >= 0) emit_block_locals_reset(c, block_of_body(c, bbody), b, 0);
    for (int k3 = 0; k3 < bn3 - 1; k3++) {
      if (rd_lbl && k3 == rd_head) buf_printf(b, "_redo_%d: ; ", rd_lbl);
      emit_stmt(c, bd3[k3], b, 0);
    }
    if (rd_lbl && rd_head >= bn3 - 1) buf_printf(b, "_redo_%d: ; ", rd_lbl);
    { Buf tb; memset(&tb, 0, sizeof tb);
      CgPre svp3 = cg_pre_enter(b, 0);
      emit_expr(c, bd3[bn3 - 1], &tb);
      cg_pre_leave(svp3);
      buf_puts(b, "(void)(");
      buf_drain_to(&tb, b);
      buf_puts(b, "); sp_box_nil(); ");
      }
  }
  else if (as_expr && !nx_own && want_poly && bn3 > 0 &&
           (ty_is_object(repr_as_ty(c, bd3[bn3 - 1])) ||
            /* A CALL whose value the statement form does not carry: `p x`
               emits as fputs + putchar, so the statement expression's value is
               putchar's int rather than the call's own. Emitting the tail as an
               expression is what makes the splice's value the block's value
               (#3781). */
            (nt_kind(nt, bd3[bn3 - 1]) == NK_CallNode &&
             repr_of(c, bd3[bn3 - 1]).kind == RK_BOXED) ||
            /* a scalar tail into the poly slot the yield was typed for (a
               block answering an Integer where another site's answers a
               String): boxed, or the splice handed the raw sp_int to an
               sp_RbVal (`groups[yield(x)] ||= []` under two block kinds) */
            repr_as_ty(c, bd3[bn3 - 1]) == TY_INT || repr_as_ty(c, bd3[bn3 - 1]) == TY_FLOAT ||
            repr_as_ty(c, bd3[bn3 - 1]) == TY_STRING || repr_is_strbuf(repr_of(c, bd3[bn3 - 1])) ||
            repr_as_ty(c, bd3[bn3 - 1]) == TY_BOOL ||
            repr_as_ty(c, bd3[bn3 - 1]) == TY_SYMBOL ||
            /* an Array or a Hash tail likewise (`{ |x| [x, nil] }` beside a
               site whose block answers an Integer) */
            ty_is_array(repr_as_ty(c, bd3[bn3 - 1])) || ty_is_hash(repr_as_ty(c, bd3[bn3 - 1]))) &&
           nt_type(nt, bd3[bn3 - 1]) &&
           nt_kind(nt, bd3[bn3 - 1]) != NK_ReturnNode) {
    /* concrete-typed bare tail into a poly slot: box it (#3278) */
    if (block_of_body(c, bbody) >= 0) emit_block_locals_reset(c, block_of_body(c, bbody), b, 0);
    for (int k3 = 0; k3 < bn3 - 1; k3++) {
      if (rd_lbl && k3 == rd_head) buf_printf(b, "_redo_%d: ; ", rd_lbl);
      emit_stmt(c, bd3[k3], b, 0);
    }
    if (rd_lbl && rd_head >= bn3 - 1) buf_printf(b, "_redo_%d: ; ", rd_lbl);
    /* the tail's prelude stays inside the splice here too: a forwarded
       proc's `f.call(__fwd)` read its parameter's slot ahead of the binding
       when the read was hoisted to the enclosing statement */
    { Buf tb; memset(&tb, 0, sizeof tb);
      CgPre svp3 = cg_pre_enter(b, 0);
      emit_boxed(c, bd3[bn3 - 1], &tb);
      cg_pre_leave(svp3);
      buf_drain_to(&tb, b);
      }
    buf_puts(b, "; ");
  }
  else if (as_expr && !nx_own && bn3 > 0 &&
           block_tail_raises_untyped(c, nt_paren_single(c->nt, bd3[bn3 - 1]), want_ty)) {
    /* An untyped call tail (a method no class answers) lowers to the gate's
       NoMethodError raise, an sp_RbVal; spliced bare, it became the value of
       a statement expression read into the yield's typed slot, and the C did
       not compile when another site's block typed that slot (`try { 1 }` then
       `try { obj.missing }`). The raise never returns, so coerce it to the
       slot as emit_unresolved_coerced does for any typed store; the `next`
       arm above drops the same tail for the same reason. A read of a
       constant defined nowhere is the same raise, valued as a Class
       (`try { 1 }` then `try { Nope }`). */
    /* Under --int-overflow=promote the slot is poly where it was an
       Integer, and a raise arm of no type answers a placeholder of its own
       (`nil.at(0)`'s 0): evaluated for the raise, the slot gets its nil. */
    if (block_of_body(c, bbody) >= 0) emit_block_locals_reset(c, block_of_body(c, bbody), b, 0);
    for (int k3 = 0; k3 < bn3 - 1; k3++) {
      if (rd_lbl && k3 == rd_head) buf_printf(b, "_redo_%d: ; ", rd_lbl);
      emit_stmt(c, bd3[k3], b, 0);
    }
    if (rd_lbl && rd_head >= bn3 - 1) buf_printf(b, "_redo_%d: ; ", rd_lbl);
    { Buf tb; memset(&tb, 0, sizeof tb);
      CgPre svp3 = cg_pre_enter(b, 0);
      if (want_ty == TY_POLY) {
        buf_puts(&tb, "((void)(");
        emit_expr_for_effect(c, bd3[bn3 - 1], &tb);
        buf_puts(&tb, "), sp_box_nil())");
      }
      else emit_unresolved_coerced(c, bd3[bn3 - 1], want_ty, &tb);
      cg_pre_leave(svp3);
      /* a slot holding its nil beside the value takes the raise's dummy as
         its nil: the raise never returns */
      if (ywo) buf_printf(b, "((void)(%s), %s)", tb.p ? tb.p : "0", oint_nil(want_ty));
      else if (tb.p) buf_puts(b, tb.p);
      free(tb.p); }
    buf_puts(b, "; ");
  }
  else if (as_expr && !nx_own && bn3 > 0 && ywo && !nx_tail_stmt && !nt_is_jump(nt, bd3[bn3 - 1])) {
    /* a bare tail wanted as the yield's oint: its oint form is the value (a
       jump has none: the splice below runs it and gives the slot its nil) */
    if (block_of_body(c, bbody) >= 0) emit_block_locals_reset(c, block_of_body(c, bbody), b, 0);
    for (int k3 = 0; k3 < bn3 - 1; k3++) {
      if (rd_lbl && k3 == rd_head) buf_printf(b, "_redo_%d: ; ", rd_lbl);
      emit_stmt(c, bd3[k3], b, 0);
    }
    if (rd_lbl && rd_head >= bn3 - 1) buf_printf(b, "_redo_%d: ; ", rd_lbl);
    { Buf tb; memset(&tb, 0, sizeof tb);
      CgPre svp3 = cg_pre_enter(b, 0);
      emit_oint_expr(c, bd3[bn3 - 1], want_ty, &tb);
      cg_pre_leave(svp3);
      buf_drain_to(&tb, b);
      }
    buf_puts(b, "; ");
  }
  else if (as_expr && !rd_lbl && !nx_own && bn3 > 0 && !nx_tail_stmt &&
           (nt_kind(nt, bd3[bn3 - 1]) == NK_CallOrWriteNode || nt_kind(nt, bd3[bn3 - 1]) == NK_CallAndWriteNode ||
            nt_kind(nt, bd3[bn3 - 1]) == NK_IndexOrWriteNode || nt_kind(nt, bd3[bn3 - 1]) == NK_IndexAndWriteNode ||
            nt_kind(nt, bd3[bn3 - 1]) == NK_IndexOperatorWriteNode ||
            /* (and `m[0] = 1` on an Array subclass's instance, whose statement form is the in-place set's) */
            (c->has_arysub && nt_kind(nt, bd3[bn3 - 1]) == NK_CallNode && nt_str(nt, bd3[bn3 - 1], "name") &&
             sp_streq(nt_str(nt, bd3[bn3 - 1], "name"), "[]=")))) {
    /* a conditional attribute write (`o.a ||= v`) as the tail: its statement
       form casts the write to void, the calls being its point there, which
       left the statement expression without a value where the yield's was
       read (`r = yield` over `try { o.v ||= 1 }`: the C build stopped). The
       value form runs the write and answers the attribute. An element's
       (`h[k] ||= v`, `&&=`, `+=`) is the same: its statement form is a
       block of C statements (#9123's cache, `@store[k] ||= render`). */
    if (block_of_body(c, bbody) >= 0) emit_block_locals_reset(c, block_of_body(c, bbody), b, 0);
    for (int k3 = 0; k3 < bn3 - 1; k3++) emit_stmt(c, bd3[k3], b, 0);
    { Buf tb; memset(&tb, 0, sizeof tb);
      CgPre svp3 = cg_pre_enter(b, 0);
      emit_expr(c, bd3[bn3 - 1], &tb);
      cg_pre_leave(svp3);
      buf_drain_to(&tb, b);
      }
    buf_puts(b, "; ");
  }
  else if (as_expr && !nx_own && bn3 > 0 && !nx_tail_stmt &&
           (stmt_form_drops_value(c, bd3[bn3 - 1]) ||
            (nt_kind(nt, bd3[bn3 - 1]) == NK_CallNode &&
             ((repr_of(c, bd3[bn3 - 1]).opt_producer && tail_iter_receiver(c, bd3[bn3 - 1]) < 0) ||
              sn_guard_pending(c, bd3[bn3 - 1]) ||
              (iter_fwd_proc_to_driver(c, bd3[bn3 - 1]) && !an_fwd_block_may_be_nil(c, bd3[bn3 - 1])) ||
              cplan_nil(c, bd3[bn3 - 1]) == CN_ANSWER || cplan_nil(c, bd3[bn3 - 1]) == CN_PROGRAM ||
              output_tail_drops_block(c, bd3[bn3 - 1]))) ||
            (!ty_is_nil_void_or_unknown(repr_as_ty(c, bd3[bn3 - 1])) && upl_call_site(c, bd3[bn3 - 1])) ||
            ivar_write_tail_marked(c, bd3[bn3 - 1]))) {
    /* a tail call answering its oint, read as the statement expression's
       value in the plain form: emitted as the value, not as a statement
       (which discards an oint); an ivar write whose statement ends in its
       assigned mark (`civ_C_x__set = 1;`, which the statement expression
       would read as its value) the same; a `&.` call whose nil guard is pending is the
       same, its statement form being the guard around a call whose value is
       dropped, and so is a callable handed to the enumerable driver on a
       boxed receiver (`t { a.map(&pr) }`, iter_fwd_proc_to_driver) when the
       callable is never nil; and a call that records its site for a
       warn(uplevel:) below it, whose statement form is a C block */
    if (block_of_body(c, bbody) >= 0) emit_block_locals_reset(c, block_of_body(c, bbody), b, 0);
    for (int k3 = 0; k3 < bn3 - 1; k3++) {
      if (rd_lbl && k3 == rd_head) buf_printf(b, "_redo_%d: ; ", rd_lbl);
      emit_stmt(c, bd3[k3], b, 0);
    }
    if (rd_lbl && rd_head >= bn3 - 1) buf_printf(b, "_redo_%d: ; ", rd_lbl);
    { Buf tb; memset(&tb, 0, sizeof tb);
      CgPre svp3 = cg_pre_enter(b, 0);
      emit_expr(c, bd3[bn3 - 1], &tb);
      cg_pre_leave(svp3);
      buf_drain_to(&tb, b);
      }
    buf_puts(b, "; ");
  }
  else {
    if (rd_lbl && block_of_body(c, bbody) >= 0) g_redo.pending = rd_lbl;
    else if (rd_lbl && as_expr) buf_printf(b, "_redo_%d: ; ", rd_lbl);
    else if (rd_lbl) { emit_indent(b, indent); buf_printf(b, "_redo_%d: ;\n", rd_lbl); }
    emit_stmts(c, bbody, b, as_expr ? 0 : (nx_own ? indent + 1 : indent));
    /* The block's value is its last statement, and this splice is read as the
       value of a statement expression. A receiver-returning iterator there
       emits as a loop with no value, so the slot it feeds gets void (or, for
       an Array receiver, the loop counter). Put the receiver back. */
    if (as_expr && bbody >= 0) {
      int bn4 = 0; const int *bd4 = nt_arr(c->nt, bbody, "body", &bn4);
      int rr4 = (bd4 && bn4 > 0) ? tail_iter_receiver(c, bd4[bn4 - 1]) : -1;
      if (rr4 >= 0) { emit_tail_recv_value(c, bd4[bn4 - 1], rr4, b); buf_puts(b, "; "); }
      /* a tail that jumps (`helper { break :x }`) leaves the statement
         expression without a value: give it the slot's nil, never reached,
         or the expression was void where the yield's value was read (#8215) */
      if (rr4 < 0 && bd4 && bn4 > 0 && nt_is_jump(c->nt, bd4[bn4 - 1])) {
        if (want_poly || ty_is_untyped(want_ty)) buf_puts(b, "sp_box_nil(); ");
        else if (ywo) buf_printf(b, "%s; ", oint_nil(want_ty));
        else if (want_ty != TY_VOID) buf_printf(b, "%s; ", default_value_from_compiler(c, want_ty));
      }
      else if (bd4 && bn4 > 0 && (want_poly || (!ty_is_nil_void_or_unknown(want_ty))) &&
               block_tail_lacks_value(c, nt_paren_single(c->nt, bd4[bn4 - 1]), want_poly))
        buf_printf(b, "%s; ", want_poly ? "sp_box_nil()" : default_value_from_compiler(c, want_ty));
      /* a call of the method's block as the tail (`{ |v| b.call(v) }`, a
         forwarder's arm) where this site's block answers nil: the call is
         spliced as that block's statements, which have no value for the
         boxed slot. Only where that block's own last statement has no typed
         value (block_site_tail_untyped): a typed one is never given nil. */
      else if (bd4 && bn4 > 0 && want_poly && is_block_call(c, bd4[bn4 - 1]) &&
               ty_is_nil_void_or_unknown(repr_as_ty(c, bd4[bn4 - 1])) && block_site_tail_untyped(c))
        buf_puts(b, "sp_box_nil(); ");
    }
  }
  if (rd_lbl) g_cg.fn.redo_depth--;
  if (nx_own) {
    if (as_expr) { nx_carried = g_cg.loop.next_var != NULL; buf_printf(b, "} while(0); %s; ", nx_carried ? nxbuf : "(void)0"); }
    else { emit_indent(b, indent); buf_puts(b, "} while(0);\n"); }
  }
  cg_frame_leave(&sv_cg);
  g_ytgt_cur = sv_ytgt_cur;
  BI_METHOD_SIDE();
  hcv_alias_drop(hcv_amark);
  if (as_expr) {
    /* `{ return e }`: the block exits the enclosing function, so the
       statement-expr's tail is unreachable -- but C still needs a value
       expression there (a trailing `return;` makes the ({...}) void).
       `{ raise "x" }` leaves the same hole: the block never produces a value,
       and the slot it feeds is typed from the OTHER call sites' blocks, so
       the splice landed a void where an sp_int was wanted and the C did not
       build -- `@v = yield`, `t += yield i`, and a bare `yield` in a method
       carrying a rescue all stopped a program that CRuby runs. */
    int bn2 = 0; const int *bd2 = bbody >= 0 ? nt_arr(nt, bbody, "body", &bn2) : NULL;
    int tail_ret = bn2 > 0 &&
                   nt_kind(nt, bd2[bn2 - 1]) == NK_ReturnNode;
    /* (a `break` leaves the call the yield is in, as a return leaves the method) */
    int tail_brk = bn2 > 0 && nt_kind(nt, bd2[bn2 - 1]) == NK_BreakNode;
    /* ...or the last statement of parentheses or a plain `begin` it ends in
       (`{ begin break v end }`, `{ (break v) }`) */
    for (int tl = bn2 > 0 ? bd2[bn2 - 1] : -1, guard = 0; !tail_brk && tl >= 0 && guard < 64; guard++) {
      NodeKind tk = nt_kind(nt, tl);
      int inner = -1;
      if (tk == NK_ParenthesesNode) inner = nt_ref(nt, tl, "body");
      else if (tk == NK_BeginNode && nt_ref(nt, tl, "rescue_clause") < 0 && nt_ref(nt, tl, "ensure_clause") < 0 &&
               nt_ref(nt, tl, "else_clause") < 0) inner = nt_ref(nt, tl, "statements");
      else break;
      if (inner >= 0 && nt_kind(nt, inner) == NK_StatementsNode) {
        int in = 0; const int *iv = nt_arr(nt, inner, "body", &in);
        inner = in > 0 ? iv[in - 1] : -1;
      }
      tl = inner;
      if (tl >= 0 && nt_kind(nt, tl) == NK_BreakNode) tail_brk = 1;
    }
    /* (not after a `next` carrier: the splice already ends in it, the value
       of the block's `next`s, and a filler after it answered the slot's nil
       for `{ next v if c; raise "x" }` where `next v` was taken) */
    if (!nx_carried && (tail_ret || tail_brk || stmts_diverge(c, bbody))) {
      /* The filler is read as the value of the statement expression, so the
         type it has to have is the CONSUMER's -- want_ty -- not the type of
         the value the unreachable return carries. Taking the return's own put
         a String literal in a poly yield slot and stopped the build: the two
         only agree when the block's value and the method's return happen to
         be the same type, which is the case that had been tried. */
      TyKind ft = want_ty;
      /* Only a `return` carries a value whose type can stand in; a raise's
         argument is its MESSAGE, and taking that put a String where an int
         slot was wanted. */
      if ((ty_is_nil_void_or_unknown(ft)) && tail_ret) {
        int rn; const int *rv = nt_call_args(nt, bd2[bn2 - 1], &rn);
        TyKind rt2 = rn > 0 ? repr_as_ty(c, rv[0]) : TY_INT;
        ft = is_scalar_ret(rt2) ? rt2 : TY_INT;
      }
      if (ty_is_nil_void_or_unknown(ft)) ft = TY_INT;
      /* a yield wanted as its oint (an Integer or a Float beside a nil) takes
         the oint's nil: the bare 0 did not fit it (`m { 1 }` then
         `m { raise "x" }`, the second read by `p`) */
      if (ywo && oint_kind(ft)) buf_printf(b, " %s;", oint_nil(ft));
      /* a by-value object is a bare struct: default_value's NULL is ill-typed */
      else if (ty_is_object(ft) && comp_ty_value_obj(c, ft))
        buf_printf(b, " (sp_%s){0};", c->classes[ty_object_class(ft)].c_name);
      else
        buf_printf(b, " %s;", default_value_from_compiler(c, ft));
    }
    buf_puts(b, "})");
  }
  view_unbind(argov_saved);
  ren_copy_free(&bi.k);
  #undef BI_BLOCK_SIDE
  #undef BI_METHOD_SIDE
}

/* Does binding block blk's parameters itself run in the block's `$~` frame: a `&` parameter, whose proc records
   the frame, or a default that reads or sets the registers? */
static int block_binds_in_match_frame(Compiler *c, int blk) {
  const char *bpn = used_block_param(c, blk);
  if (bpn && bpn[0]) return 1;
  for (int i = 0; block_opt_name(c, blk, i); i++)
    if (subtree_touches_match_regs(c, block_opt_default(c, blk, i))) return 1;
  for (int i = 0; block_keyword_name(c, blk, i); i++)
    if (subtree_touches_match_regs(c, block_keyword_default(c, blk, i))) return 1;
  return 0;
}

/* A literal block that reads or writes `$~` and its derived registers runs
   in its caller's, where the method yielding to it has a frame of its own
   (inline_block_re_frame) */
void emit_block_invoke_h(Compiler *c, int site, Buf *b, int indent, int as_expr,
                         TyKind want_ty, int want_h, int want_oint) {
  int blk = g_cg.yield.block_id;
  int rf = inline_block_re_frame(blk);
  if (!rf || (!subtree_touches_match_regs(c, nt_ref(c->nt, blk, "body")) && !block_binds_in_match_frame(c, blk))) {
    emit_block_invoke_spliced(c, site, b, indent, as_expr, want_ty, want_h, want_oint, NULL, 0);
    return;
  }
  int t = ++g_tmp;
  char frame[160];
  snprintf(frame, sizeof frame, "sp_re_frame _sp_ry%d SP_CLEANUP(sp_re_frame_pop); sp_re_yield_enter(&_sp_ry%d, &_sp_rf_y%d);%s",
           t, t, rf - 1, as_expr ? " " : "\n");
  if (!as_expr) { emit_indent(b, indent); buf_puts(b, "{\n"); }
  emit_block_invoke_spliced(c, site, b, as_expr ? indent : indent + 1, as_expr, want_ty, want_h, want_oint,
                            frame, block_binds_in_match_frame(c, blk));
  if (!as_expr) { emit_indent(b, indent); buf_puts(b, "}\n"); }
}

void emit_block_invoke(Compiler *c, int site, Buf *b, int indent, int as_expr,
                       TyKind want_ty) {
  emit_block_invoke_h(c, site, b, indent, as_expr, want_ty, 0, 0);
}

/* Inline a yielding method call in expression position: ({ ...; value; }).
   The method must return a usable value (its body's last statement). */
/* poly-receiver block dispatch (#2448): `x.m { block }` where x is a poly
   value (a heterogeneous-array element, an un-narrowed hash value) and m is a
   block-forwarding/yielding user method. The per-arm inline needs a concrete
   self, so hoist the boxed receiver once, then emit a cls_id switch inlining m
   per instantiated user class that defines it -- self bound to the cast
   pointer via g_inline_recv_expr. Returns 1 if handled. */
/* the call whose builtin default arm is being emitted: it must not come
   back here and build the same switch again */
/* Does a statement-level block call on a poly receiver take the block
   dispatch (#2448), and through which user classes? Their count into cand
   (at most max), or 0 when the dispatch does not apply. Shared with the
   resolver (cplan_poly_block). */
enum {
  PSI_CALL_RECV = 1 << 0,
  PSI_STR_ITER  = 1 << 1,
  PSI_IO_ITER   = 1 << 2
};

static uint8_t poly_stream_iter_flags(const char *s) {
  static const IterNameRow T[] = {
    {"each_char",             0, PSI_CALL_RECV | PSI_STR_ITER | PSI_IO_ITER},
    {"each_byte",             0, PSI_CALL_RECV | PSI_STR_ITER | PSI_IO_ITER},
    {"each_line",             0, PSI_CALL_RECV | PSI_STR_ITER | PSI_IO_ITER},
    {"each_grapheme_cluster", 0, PSI_CALL_RECV | PSI_STR_ITER},
    {"each_codepoint",        0, PSI_STR_ITER},
  };
  const IterNameRow *r = ITER_ROW_FIND(T, s);
  return r ? r->flags : 0;
}

int poly_block_dispatch_cands(Compiler *c, int id, int *cand, int max) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  int block = nt_ref(nt, id, "block");
  if (!name || recv < 0 || block < 0) return 0;
  if (nt_kind(nt, block) != NK_BlockNode) return 0;
  if (repr_of(c, recv).kind != RK_BOXED) return 0;
  /* Only receivers whose poly value comes out of a BUILTIN container -- an
     index read (`arr[i]`) or an element accessor (first/last/fetch/...) -- or
     a plain local/ivar holding such. A constant (its own const-inline path),
     or a USER method-call receiver (an accessor returning a class/object, with
     its own direct / Stage-2 dispatch), must not be preempted by this runtime
     cls_id switch (#2448). */
  {
    NodeKind rvk = nt_kind(nt, recv);
    if (rvk == NK_NONE) return 0;
    if (nt_is_lvar_or_ivar_read_kind(rvk)) {
      /* ok: a plain variable holding a poly value */
    }
    else if (rvk == NK_CallNode) {
      const char *rmn = nt_str(nt, recv, "name");
      static const char *const CONT[] = {"[]", "first", "last", "fetch", "sample",
        "dig", "shift", "pop", "min", "max", "at", NULL};
      int ok = 0;
      for (int i = 0; rmn && CONT[i]; i++) if (sp_streq(rmn, CONT[i])) { ok = 1; break; }
      /* the receiver of that accessor must itself be a container, not a class */
      if (ok) {
        int rr = nt_ref(nt, recv, "receiver");
        TyKind rrt = rr >= 0 ? repr_as_ty(c, rr) : TY_UNKNOWN;
        if (!ty_is_array(rrt) && !ty_is_hash(rrt) && rrt != TY_POLY_ARRAY) ok = 0;
      }
      /* A String's own iterators take any call's poly answer as well
         (`x.to_s.each_byte { }` where a user to_s answers it): the default
         arm below serves the String, and the ordinary poly dispatch has no
         String arm for a call with a block. The receiver is read once, into
         the switch's temp. */
      if (!ok && (poly_stream_iter_flags(name) & PSI_CALL_RECV))
        ok = 1;
      if (!ok) return 0;
    }
    else return 0;
  }
  /* single-param block only: a multi-param block forwarded to a builtin
     hash `each` (a [k,v] pair) needs its params registered on the poly path,
     which they are not yet -- gate to |x| so the un-handled multi-param case
     falls through to the loud unsupported error, not a silent empty body. */
  {
    int np = 0; while (block_param_name(c, block, np)) np++;
    /* A native Ruby target also takes a plain block that binds no values. */
    if (np == 0) {
      int npc = 0;
      const PolyCand *pc = comp_poly_candidates(c, name, &npc);
      if (!cplan_native_block_possible(c, id, pc, npc)) return 0;
      if (block_rest_marker(c, block) || block_opt_name(c, block, 0) ||
          block_post_name(c, block, 0)) return 0;
    }
    else if (np != 1 || block_rest_marker(c, block) || block_opt_name(c, block, 0) ||
             block_post_name(c, block, 0)) return 0;
  }
  /* candidate user classes: instantiated, define m, and m yields or forwards a
     block (a plain method wouldn't consume the block anyway) */
  int nc = 0;
  for (int k = 0; k < c->nclasses; k++) {
    if (!c->classes[k].instantiated || class_is_builtin_reopen(c, k)) continue;
    int km = cplan_method_target(c, id, k, name, 0, NULL);
    if (km < 0) continue;
    if (cplan_forwarded_yield_target(c, km) < 0) return 0;
    /* More classes than the switch takes: one left out would reach the
       default arm, which raises NoMethodError for a method it has. The
       ordinary poly dispatch serves every class. */
    if (nc == max) return 0;
    cand[nc++] = k;
  }
  if (nc == 0) return 0;
  /* a class method of the name: the value may be a Class, which only the
     ordinary poly dispatch's class-side arms answer */
  { int ncc = 0; comp_cmethod_candidates(c, name, &ncc); if (ncc > 0) return 0; }
  /* names that a BUILTIN container also answers (each/map/...) are unsafe: a
     poly value here can be an Array/Hash at run time, not one of our user
     classes, and the cls_id switch would miss it silently. Only dispatch names
     that are exclusively user methods. */
  static const char *const BUILTIN_BLOCK_NAMES[] = {
    "each", "each_pair", "each_with_index", "map", "select", "reject",
    "each_value", "each_key", "find", "detect"
  };
  if (is_reduce_alias(name) || ITER_NAME_IN(name, BUILTIN_BLOCK_NAMES))
    return 0;
  return nc;
}

/* Does the builtin arm `text` raise NoMethodError for `name` other than as
   the last branch of a kind test (`if (<an Array>) ... else if (<a Hash>)
   ... else <raise>`, the builtin emission of a boxed receiver)? Then the
   builtin surface declined the call, or the arm rebuilt a dispatch of its
   own; the raise only a receiver of no kind with the method reaches is
   the builtin's answer, as CRuby's. */
static int builtin_arm_raises_name(const char *text, const char *name) {
  char rtok[300];
  snprintf(rtok, sizeof rtok, "sp_raise_nomethod(sp_nomethod_msg(\"%s\"", name);
  static const char tail[] = "else ";
  for (const char *p = strstr(text, rtok); p; p = strstr(p + 1, rtok))
    if ((size_t)(p - text) < sizeof tail - 1 || strncmp(p - (sizeof tail - 1), tail, sizeof tail - 1) != 0)
      return 1;
  /* a declining emitter that names the method another way */
  char ntok[300];
  snprintf(ntok, sizeof ntok, "sp_nomethod_msg(\"%s\"", name);
  for (const char *p = strstr(text, ntok); p; p = strstr(p + 1, ntok))
    if ((size_t)(p - text) < strlen("sp_raise_nomethod(") ||
        strncmp(p - strlen("sp_raise_nomethod("), "sp_raise_nomethod(", strlen("sp_raise_nomethod(")) != 0)
      return 1;
  return 0;
}

static int emit_poly_recv_block_dispatch_x(Compiler *c, int id, Buf *b, int indent, int result) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  int block = nt_ref(nt, id, "block");
  if (g_arm.prbd_skip == id) return 0;
  int cand[CPB_MAX_CANDS];
  unsigned char no_send[CPB_MAX_CANDS];
  const PolyPlan plan = cplan_poly_block(c, id);
  int nc = 0;
  for (int i = 0; i < plan.n; i++)
    if ((plan.arm[i].kind == PA_USER || plan.arm[i].kind == PA_NO_SEND) && nc < CPB_MAX_CANDS) {
      no_send[nc] = plan.arm[i].kind == PA_NO_SEND;
      cand[nc++] = plan.arm[i].key;
    }
  if (nc == 0) return 0;
  int trecv = ++g_tmp;
  /* Build the whole switch into a scratch buffer first. `emit_inline_call`
     can DECLINE an arm -- a candidate that consumes its block through a
     declared `&blk` rather than `yield` is not an inlining target: it has a
     standalone C function instead, which is the point of that spelling. Its
     return value was discarded here, so the arm was opened and nothing was
     put in it (`case 29: { break; }`) and the call silently disappeared: a
     poly-receiver `Net::HTTP#request` with a block did exactly this, and so
     does any mix where one candidate yields and another declares `&blk`.
     Nothing is written to `b` until every arm has emitted a body; if one
     declines, discard the lot and return 0 so the ordinary poly dispatch
     emits the call and threads the block, the way it already does for a
     typed receiver. Same policy as the |x| gate above: hand it to a path
     that emits something, never leave a silent empty body. */
  Buf sw; memset(&sw, 0, sizeof sw);
  emit_indent(&sw, indent);
  buf_printf(&sw, "sp_RbVal _t%d = ", trecv); emit_boxed(c, recv, &sw); buf_puts(&sw, ";\n");
  emit_indent(&sw, indent);
  buf_printf(&sw, "SP_GC_ROOT_RBVAL(_t%d);\n", trecv);
  emit_indent(&sw, indent);
  buf_puts(&sw, "switch ("); emit_obj_switch_key(c, trecv, &sw); buf_puts(&sw, ") {\n");
  const char *sv_expr = g_cg.self.inline_recv_expr;
  int sv_class = g_cg.self.inline_recv_class;
  int pa_frame = g_plan_check ? pa_begin(id) : -1;
  for (int i = 0; i < nc; i++) {
    int k = cand[i];
    emit_indent(&sw, indent);
    buf_printf(&sw, "case %d: {\n", k);
    /* (the plan's PA_NO_SEND: the blank slate raises for the send the call
       was rewritten from, after its arguments, as the call's guard does in
       value position; the method and the block do not run) */
    if (no_send[i]) {
      emit_indent(&sw, indent + 1);
      Buf rs = {0};
      CgPre sv_pre = cg_pre_enter(&rs, 0);
      emit_held_receiver_nomethod(c, id, nt_str(nt, id, "sent_by"), 1, trecv, &rs);
      cg_pre_leave(sv_pre);
      buf_printf(&sw, "{ %s }\n", rs.p ? rs.p : "");
      free(rs.p);
      emit_indent(&sw, indent + 1); buf_puts(&sw, "break;\n");
      emit_indent(&sw, indent); buf_puts(&sw, "}\n");
      if (g_plan_check) {
        pa_resume(pa_frame);
        pa_observe(PA_NO_SEND, k, cplan_method_target(c, id, k, name, 0, NULL), TY_UNKNOWN, PC_VOID);
      }
      continue;
    }
    char castbuf[96];
    /* a by-value (value-type) class is stored inline: the inline entry binds
       self as `sp_X _tN = <expr>`, so hand it the struct, not the pointer */
    snprintf(castbuf, sizeof castbuf, "%s(sp_%s *)_t%d.v.p",
             c->classes[k].is_value_type ? "*" : "", c->classes[k].c_name, trecv);
    g_cg.self.inline_recv_expr = castbuf;
    g_cg.self.inline_recv_class = k;
    int v = view_push(c, recv, ty_object(k));  /* so the inline entry classifies the receiver */
    size_t before = sw.len;
    int rv = result >= 0 ? view_push(c, id, TY_POLY) : -1;
    /* an arm's value form: the raise under the test of self goes in the arm, ahead of the store, where the arm's
       receiver is declared (the inlined value's own goes to the caller's prelude, outside the switch) */
    int sv_gid = g_prot_guard_id;
    if (result >= 0 && emit_protected_self_closed_ahead(c, id, &sw, indent + 1)) g_prot_guard_id = id;
    /* what the inlined call puts ahead of itself (its arguments, the
       count check of this arm's method) is this arm's: ahead of the
       switch it ran for every class, raising the ArgumentError of a
       method another arm's receiver never reaches */
    Buf ab = {0}, ap = {0};
    CgPre sv_arm_pre = cg_pre_enter(&ap, indent + 1);
    int armed = emit_inline_call_x(c, id, &ab, indent + 1, result >= 0);
    cg_pre_leave(sv_arm_pre);
    if (ap.len) buf_puts(&sw, ap.p);
    if (result >= 0) buf_printf(&sw, "_t%d = ", result);
    if (ab.len) buf_puts(&sw, ab.p);
    free(ap.p); free(ab.p);
    g_prot_guard_id = sv_gid;
    if (result >= 0) { buf_puts(&sw, ";\n"); view_pop(c, rv); }
    int empty = !armed || sw.len == before;
    g_cg.self.inline_recv_expr = sv_expr;
    g_cg.self.inline_recv_class = sv_class;
    view_pop(c, v);
    if (empty) { free(sw.p); if (g_plan_check) pa_drop(pa_frame); return 0; }
    emit_indent(&sw, indent + 1); buf_puts(&sw, "break;\n");
    emit_indent(&sw, indent); buf_puts(&sw, "}\n");
    if (g_plan_check) {
      pa_resume(pa_frame);
      pa_observe(PA_USER, k, cplan_method_target(c, id, k, name, 0, NULL), TY_UNKNOWN, PC_VOID);
    }
  }
  int emitted_default = 0;
  /* map!/collect!: the poly value can also be a BUILTIN array at run time
     (a nested-array element) -- without this default arm the switch missed
     it silently and the mutation vanished (#3234). Rewrite in place on the
     Array itself (sp_poly_arr_live_recv), so what the block does to the
     receiver is what the next step reads, and stays. */
  if (is_map_bang_alias(name)) {
    const char *dp0 = block_param_name(c, block, 0);
    const char *dp0r = dp0 ? rename_local(dp0) : NULL;
    int dbody = nt_ref(nt, block, "body");
    int dbn = 0; const int *dbb = dbody >= 0 ? nt_arr(nt, dbody, "body", &dbn) : NULL;
    if (dbn >= 1 && dp0r) {
      int tw = ++g_tmp, ti2 = ++g_tmp;
      emit_indent(&sw, indent); buf_puts(&sw, "default: {\n");
      /* (written `x.map!.each { }`: its Enumerator's receiver check) */
      if (nt_int(nt, id, "bang_each_recv", 0)) {
        emit_indent(&sw, indent + 1);
        buf_printf(&sw, "sp_poly_bang_recv_check(_t%d, SPL(\"%s\"));\n", trecv, name);
      }
      emit_indent(&sw, indent + 1);
      emit_root_rbvalf(&sw, tw, "\n", "sp_poly_arr_live_recv(_t%d, \"map!\")", trecv);
      /* The block can collect between stores, so each store needs the
         runtime setter's barrier, not a single barrier before the loop. */
      emit_indent(&sw, indent + 1);
      buf_printf(&sw, "for (sp_int _t%d = 0; _t%d < sp_poly_arr_len(_t%d); _t%d++) {\n", ti2, ti2, tw, ti2);
      emit_indent(&sw, indent + 2);
      buf_printf(&sw, "lv_%s = sp_poly_arr_get(_t%d, _t%d);\n", dp0r, tw, ti2);
      /* The block's statements and its value's preludes belong to this
         arm's loop. The statements went to the caller's buffer and the
         preludes to g_pre, so both ran once, ahead of the switch, with the
         block parameter not yet bound. */
      emit_block_lead(c, dbody, dbn - 1, &sw, indent + 2);
      { CgPre svp = cg_pre_enter(&sw, indent + 2);
        Buf vb2; memset(&vb2, 0, sizeof vb2); emit_boxed(c, dbb[dbn - 1], &vb2);
        cg_pre_leave(svp);
        emit_indent(&sw, indent + 2);
        buf_printf(&sw, "sp_poly_arr_live_set(_t%d, _t%d, %s);\n", tw, ti2, vb2.p ? vb2.p : "sp_box_nil()");
        free(vb2.p); }
      emit_indent(&sw, indent + 1); buf_puts(&sw, "}\n");
      emit_indent(&sw, indent + 1); buf_puts(&sw, "break;\n");
      emit_indent(&sw, indent); buf_puts(&sw, "}\n");
      emitted_default = 1;
      if (g_plan_check) pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_BD_MAP_BANG, -1, TY_UNKNOWN, PC_SAME);
    }
  }
  /* A String's own iterators: the switch exists because a user class owns
     the name (packages/stringio's StringIO#each_char), and its arms are that
     class's, so a String reaching it raised NoMethodError for a method String
     has (#5083, the block-taking sibling of #4816). The default arm serves a
     String with the ordinary String emission: the receiver is handed over as
     the string's bytes, typed String for the length of the emission, so the
     typed iterator runs the block exactly as it would with no user class of
     that name in the program. */
  /* A File's line, char and byte iterators are the same case: StringIO
     defines them in Ruby, and a File sharing the slot (a parameter taking
     either stream) raised NoMethodError. Its arm is the typed File
     emission, the receiver handed over as the unboxed handle. */
  uint8_t psi = poly_stream_iter_flags(name);
  int str_iter = (psi & PSI_STR_ITER) != 0;
  int io_iter = (psi & PSI_IO_ITER) != 0;
  /* the default the chain below settles on (PT_BD_DEFAULT): 1 a String or
     IO iterator, 2 the builtin surface, 0 the raise */
  int pa_answer = 0, pa_offered = !emitted_default;
  if (!emitted_default && nt_ref(nt, id, "arguments") < 0 && (str_iter || io_iter) &&
      g_argov.n + 1 <= MAX_ARG_OVERRIDE) {
    int ts = ++g_tmp, tf = ++g_tmp;
    Buf ab = {0}, fb = {0};
    /* the arm's own call declines where it is the gap (the String or IO
       emission has no route for it), not where a call in the block it
       splices is (ArmCtx.gap_watch) */
    int str_gap = 0, io_gap = 0;
    if (str_iter) {
      ViewMark vm = view_bind_typed_temp(c, recv, ts, TY_STRING);
      view_push_gap_watch(id, &str_gap);
      emit_stmt(c, id, &ab, indent + 2);
      view_unwind(vm);
    }
    if (io_iter) {
      ViewMark vm = view_bind_typed_temp(c, recv, tf, TY_IO);
      view_push_gap_watch(id, &io_gap);
      emit_stmt(c, id, &fb, indent + 2);
      view_unwind(vm);
    }
    int str_arm = ab.p && !strstr(ab.p, "sp_raise_nomethod(") && !str_gap;
    int io_arm = fb.p && !strstr(fb.p, "sp_raise_nomethod(") && !io_gap;
    if (str_arm || io_arm) {
      emit_indent(&sw, indent); buf_puts(&sw, "default: {\n");
      if (str_arm) {
        emit_indent(&sw, indent + 1);
        buf_printf(&sw, "if (sp_rbval_is_string(_t%d)) {\n", trecv);
        emit_indent(&sw, indent + 2);
        emit_root_cstrf(&sw, ts, "\n", "sp_poly_recv_s(_t%d, \"%s\")", trecv, name);
        buf_puts(&sw, ab.p);
        emit_indent(&sw, indent + 2); buf_puts(&sw, "break;\n");
        emit_indent(&sw, indent + 1); buf_puts(&sw, "}\n");
      }
      if (io_arm) {
        emit_indent(&sw, indent + 1);
        buf_printf(&sw, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_IO) {\n", trecv, trecv);
        emit_indent(&sw, indent + 2);
        buf_printf(&sw, "sp_File *_t%d = (sp_File *)_t%d.v.p;\n", tf, trecv);
        buf_puts(&sw, fb.p);
        emit_indent(&sw, indent + 2); buf_puts(&sw, "break;\n");
        emit_indent(&sw, indent + 1); buf_puts(&sw, "}\n");
      }
      emit_indent(&sw, indent + 1);
      buf_printf(&sw, "sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)); break;\n", name, trecv);
      emit_indent(&sw, indent); buf_puts(&sw, "}\n");
      emitted_default = 1;
      pa_answer = 1;
    }
    free(ab.p);
    free(fb.p);
  }
  /* Every other poly dispatch closes with a raising default; this one closed
     with nothing, so a runtime class outside the candidate set fell through
     the switch and the call silently did nothing -- CRuby raises NoMethodError
     there. The candidate set is the INSTANTIATED user classes that define the
     name, so an instance of a class that does not is exactly the case: real,
     and previously silent. (#3234 is the same hole in this switch, found from
     the builtin-array side and patched only for map!/collect!.) */
  /* Any other builtin receiver: the switch exists because a user class owns
     the name, and a user class owning a name must not change what a builtin
     does. Re-enter the statement's ordinary emission with the receiver read
     from the hoisted temp and g_poly_builtin_arm set, so the builtin surface
     serves it -- Array#each_slice(2) { } beside a user each_slice(n, &blk)
     -- exactly as in a program with no user class of that name. The block is
     spliced into this arm as it is into the user arms; only one arm runs. */
  if (!emitted_default && g_arm.prbd_skip != id && g_argov.n + 1 <= MAX_ARG_OVERRIDE) {
    /* on the heap: the probe may longjmp back after the emitter wrote to it */
    Buf *ab = sp_xcalloc(1, sizeof *ab);
    int slot = view_bind_temp(recv, trecv);
    int va = view_push_arm(g_arm.pd_skip, id, 1);
    /* this call's gap (emit_unrouted_gap) is the builtin declining too: it
       reaches the gap reader outside the probe, which warns. A gap of another
       call, in an operand or the block the arm splices, is that call's own
       raise, which the arm runs (ArmCtx.gap_watch) */
    int gap = 0;
    int gw = view_push_gap_watch(id, &gap);
    /* under the silent probe: a builtin emitter that refuses the call drops
       this arm, not the build */
    Buf *sv_gpre = g_pre;
    int sv_probe = g_unsup.probe, sv_open_defaults = g_cg.fn.open_defaults;
    int sv_nren = g_ren.n, sv_block = g_cg.yield.block_id;
    ConvHold *sv_hold = g_conv.hold;
    jmp_buf sv_jb; memcpy(sv_jb, g_unsup.recover, sizeof(jmp_buf));
    volatile int ok = 1;
    EmitUnitState *sv_state = emit_state_snapshot(c);
    g_unsup.probe = 1;
    if (setjmp(g_unsup.recover) == 0) {
      /* where the call's value is used, the builtin's own answer is it */
      if (result >= 0) {
        emit_indent(ab, indent + 1);
        buf_printf(ab, "_t%d = ", result);
        emit_boxed(c, id, ab);
        buf_puts(ab, ";\n");
      }
      else emit_stmt(c, id, ab, indent + 1);
    }
    else ok = 0;
    int keep = ok && ab->p && !gap && !builtin_arm_raises_name(ab->p, name);
    emit_state_release(c, sv_state, !keep);
    memcpy(g_unsup.recover, sv_jb, sizeof(jmp_buf));
    g_conv.hold = sv_hold; g_cg.fn.open_defaults = sv_open_defaults;
    g_ren.n = sv_nren; g_cg.yield.block_id = sv_block;
    g_unsup.probe = sv_probe; g_pre = sv_gpre;
    view_pop(c, gw);
    view_pop(c, va);
    view_unbind(slot);
    if (keep) {
      emit_indent(&sw, indent); buf_puts(&sw, "default: {\n");
      buf_puts(&sw, ab->p);
      emit_indent(&sw, indent + 1); buf_puts(&sw, "break;\n");
      emit_indent(&sw, indent); buf_puts(&sw, "}\n");
      emitted_default = 1;
      pa_answer = 2;
    }
    free(ab->p); free(ab);
  }
  if (!emitted_default) {
    emit_indent(&sw, indent); buf_puts(&sw, "default: ");
    buf_printf(&sw, "sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)); break;\n", name, trecv);
  }
  emit_indent(&sw, indent); buf_puts(&sw, "}\n");
  if (g_plan_check) {
    pa_resume(pa_frame);
    if (pa_offered) pa_observe(PA_TRIAL, PA_KEY_TRIAL + PT_BD_DEFAULT, -1, TY_UNKNOWN, pa_answer);
    pa_end(c, pa_frame, cplan_poly_block(c, id));
  }
  /* Committed only now: every arm emitted a body, so the switch is complete
     and the caller's buffer sees it for the first time here. */
  buf_drain_to(&sw, b);
  return 1;
}

int emit_poly_recv_block_dispatch(Compiler *c, int id, Buf *b, int indent) {
  return emit_poly_recv_block_dispatch_x(c, id, b, indent, -1);
}

/* The same dispatch where the call's value is used (`def f(io) =
   io.each_line { }`), for a name a native class defines in Ruby
   (StringIO#each_line): its arms come from no binding, so the value-position
   poly dispatch had none. Those iterators answer their receiver, so the
   switch runs as a statement over the evaluated receiver, which is the
   value. User arms instead retain their planned method's actual answer,
   including a program's reopened native method with a different result. */
int emit_poly_recv_block_value(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (!name || recv < 0 || nt_ref(nt, id, "block") < 0 || repr_of(c, id).kind != RK_BOXED ||
      repr_of(c, recv).kind != RK_BOXED || g_argov.n + 1 > MAX_ARG_OVERRIDE) return 0;
  const PolyPlan plan = cplan_poly_block(c, id);
  if (!plan.native_block) return 0;
  int tr = ++g_tmp;
  Buf rb; memset(&rb, 0, sizeof rb);
  emit_boxed(c, recv, &rb);
  Buf sb; memset(&sb, 0, sizeof sb);
  view_bind_temp(recv, tr);
  int ok = emit_poly_recv_block_dispatch_x(c, id, &sb, 1, tr);
  view_unbind(g_argov.n - 1);
  if (ok && sb.p)
    buf_printf(b, "({ sp_RbVal _t%d = %s; SP_GC_ROOT_RBVAL(_t%d);\n%s _t%d; })",
               tr, rb.p ? rb.p : "sp_box_nil()", tr, sb.p, tr);
  free(rb.p); free(sb.p);
  return ok;
}

/* Does this call target a user method that yields (so it has no standalone C
   function -- it is only ever inlined at its call sites)? A compact echo of
   emit_inline_call_x's own method resolution. (#2948) */
int call_targets_yielding_method(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!name) return 0;
  int recv = nt_ref(nt, id, "receiver");
  InlineTarget it;
  int served = inline_target_plan(c, id, name, recv, 1, &it);
  if (g_plan_check && served) cplan_served("yielding-target");
  return it.mi >= 0 && c->scopes[it.mi].yields;
}
/* ...one whose proc-form clone is written out, which a call that cannot
   splice it calls with its block as a proc (emit_dispatch_in), as a version
   entry's arm calls a yielding version the entry does not splice */
static int call_yield_target_has_pf(Compiler *c, int id) {
  const char *name = nt_str(c->nt, id, "name");
  if (!name) return 0;
  InlineTarget it;
  inline_target_plan(c, id, name, nt_ref(c->nt, id, "receiver"), 1, &it);
  return it.mi >= 0 && c->scopes[it.mi].yields && scope_needs_proc_form(c, it.mi);
}

static int emit_inline_expr_held(Compiler *c, int id, Buf *b);
/* ...with the enclosing call's conversion hold suspended: a conversion the
   inlined body makes (the String a regex match reads from a boxed local of
   the body) is of the body's own locals, declared inside the splice, and
   held in front of the enclosing call it read them before they were. */
int emit_inline_expr(Compiler *c, int id, Buf *b) {
  ConvHold *sv_hold = g_conv.hold;
  g_conv.hold = NULL;
  int ok = emit_inline_expr_held(c, id, b);
  g_conv.hold = sv_hold;
  return ok;
}
static int emit_inline_expr_held(Compiler *c, int id, Buf *b) {
  /* a `&.` call is spliced from its guard (emit_inline_call_x) */
  if (sn_guard_pending(c, id)) return 0;
  /* only when a value is actually produced (scalar return) */
  TyKind rt = repr_as_ty(c, id);
  if (!is_scalar_ret(rt)) {
    /* A block that always raises leaves the call with no value type at all,
       but the call itself still inlines: hold the (dead) result boxed so the
       yielding method needs no standalone function (#3716). A call with no
       block has none to fall back to either: a method whose only value is
       its `return nil unless block_given?` called a symbol never emitted
       (#5097). */
    if ((ty_is_nil_void_or_unknown(rt)) &&
        call_targets_yielding_method(c, id)) {
      int v = view_push(c, id, TY_POLY);
      int ok = emit_inline_call_x(c, id, b, g_indent + 1, 1);
      view_pop(c, v);
      if (ok) return 1;
    }
    /* a block-driving call to a yielding method that can't be inlined here (a
       non-scalar result) has no standalone function to fall back to: the plain
       call would emit an undefined symbol (invalid C). Fail loud (#2948). */
    if (nt_ref(c->nt, id, "block") >= 0 && call_targets_yielding_method(c, id) &&
        !block_call_takes_class_dispatch(c, id) && !call_yield_target_has_pf(c, id))
      unsupported_feature(c, id,
        "a block-driving call to a method that yields could not be inlined "
        "(a yielding method has no standalone function to call)");
    return 0;
  }
  return emit_inline_call_x(c, id, b, g_indent + 1, 1);
}

/* Box `src`, a value of type `et`, into a poly value. A whole Integer or
   Float array element read (`sp_IntArray_get(a, i)`) reads with its nil bit
   (`_oget`), so a nil element boxes as nil rather than 0. */
void emit_boxed_elem_read(Compiler *c, TyKind et, const char *src, Buf *b) {
  const char *get = et == TY_INT ? "sp_IntArray_get(" : et == TY_FLOAT ? "sp_FloatArray_get(" : NULL;
  size_t gl = get ? strlen(get) : 0, n = strlen(src);
  int depth = 1, whole = get && !strncmp(src, get, gl);
  for (size_t i = gl; whole && i < n; i++) {
    if (src[i] == '(') depth++;
    else if (src[i] == ')' && --depth == 0 && i != n - 1) whole = 0;
  }
  if (whole && depth == 0)
    buf_printf(b, "%s(%.*soget(%s)", oint_box(et), (int)(gl - 4), src, src + gl);
  else emit_boxed_text(c, et, src, b);
}

/* A native String element goes into the block's own slot. A nested write
   or another dispatch arm can require a box even on the String arm. */
void emit_str_elem_param(Compiler *c, int block, const char *param, const char *local,
                         const char *element, Buf *b) {
  Scope *scope = param ? comp_scope_of(c, block) : NULL;
  LocalVar *slot = scope ? scope_local(scope, param) : NULL;
  if (slot && slot->type == TY_POLY)
    buf_printf(b, " lv_%s = SP_SEBOX(%s);", local, element);
  else if (elem_param_is_handle(c, slot, TY_STRING))
    buf_printf(b, " lv_%s = %s;", local, element);
  else
    buf_printf(b, " const char *lv_%s = sp_strbuf_read(%s);", local, element);
}
/* The same for an element made fresh each turn (`bytes`, the step's answer),
   which no list holds: as bytes it is rooted for the turn */
void emit_fresh_str_elem_param(Compiler *c, int block, const char *param, const char *local,
                               const char *bytes, Buf *b) {
  Scope *scope = param ? comp_scope_of(c, block) : NULL;
  LocalVar *slot = scope ? scope_local(scope, param) : NULL;
  if ((slot && slot->type == TY_POLY) || elem_param_is_handle(c, slot, TY_STRING)) {
    char element[128];
    snprintf(element, sizeof element, "sp_String_new_shared(%s)", bytes);
    emit_str_elem_param(c, block, param, local, element, b);
  }
  else buf_printf(b, " const char *lv_%s = %s; SP_GC_ROOT_STR(lv_%s);", local, bytes, local);
}

/* Block iteration lowered to an inline C for-loop. Handles n.times,
   array.each, range.each, n.upto/downto. Returns 1 if handled. */
/* Emit `lv_<p0> = <expr_src>` boxing if p0 is poly and src is concrete. */
void emit_iter_param_assign(Compiler *c, int block, const char *p0_orig,
                                   const char *p0_ren, TyKind src_type,
                                   const char *src_expr, Buf *b, int indent) {
  Scope *sc = comp_scope_of(c, block);
  LocalVar *lv = sc ? scope_local(sc, p0_orig) : NULL;
  /* A parameter the analyzer never registered has no C declaration -- an
     unused one over an empty literal, where there is no element type to infer
     from. Binding it referenced an undeclared variable (#3853); skipping the
     binding is what the instance_eval path already does with its unused
     parameter, and an unbound name cannot be read. */
  if (!lv || lv->type == TY_UNKNOWN) return;
  TyKind pt = lv->type;
  emit_indent(b, indent);
  if (pt == TY_POLY && src_type != TY_POLY) {
    Buf bx; memset(&bx, 0, sizeof bx);
    emit_boxed_elem_read(c, src_type, src_expr, &bx);
    buf_printf(b, "lv_%s = %s;\n", p0_ren, bx.p ? bx.p : src_expr);
    free(bx.p);
  }
  /* a param that holds its nil beside the value takes the source with it:
     an element read through `_oget`, a box through its oint unbox, a
     plain value lifted */
  else if (oint_kind(pt) && slot_is_oint(lv)) {
    const char *g = strstr(src_expr, "Array_get(");
    if (src_type == TY_NIL) buf_printf(b, "lv_%s = %s;\n", p0_ren, oint_nil(pt));
    else if (src_type == TY_POLY) buf_printf(b, "lv_%s = %s(%s);\n", p0_ren, oint_unbox(pt), src_expr);
    else if (g && !strncmp(src_expr, "sp_", 3) && !strstr(src_expr, "PolyArray_get("))
      buf_printf(b, "lv_%s = %.*sArray_oget(%s;\n", p0_ren, (int)(g - src_expr), src_expr, g + 10);
    else buf_printf(b, "lv_%s = %s(%s);\n", p0_ren, oint_of(pt), src_expr);
  }
  /* a boxed source into a scalar param unboxes (the boxed upto/downto loop
     of a receiver --int-overflow=promote boxes, `(n = 4).upto(n) { |i| }`):
     assigned as it was, the C did not build */
  else if (src_type == TY_POLY && (pt == TY_INT || pt == TY_FLOAT || pt == TY_BOOL)) {
    Buf ub; memset(&ub, 0, sizeof ub);
    emit_unbox_text(c, pt, src_expr, &ub);
    buf_printf(b, "lv_%s = %s;\n", p0_ren, ub.p ? ub.p : src_expr);
    free(ub.p);
  }
  /* an Integer element into a parameter the body widened to Bignum (a
     write of `x.gcd(boxed)` in an inner block): the element lifted, as a
     local's write converts (emit_coerce); assigned as it was, the C did not
     build */
  else if (src_type == TY_INT && pt == TY_BIGINT) {
    buf_printf(b, "lv_%s = sp_bigint_new_int(%s);\n", p0_ren, src_expr);
  }
  else if (src_type == TY_POLY && pt == TY_BIGINT) {
    buf_printf(b, "lv_%s = sp_poly_as_bigint(%s);\n", p0_ren, src_expr);
  }
  else {
    buf_printf(b, "lv_%s = %s;\n", p0_ren, src_expr);
  }
}

/* A splat-only block takes the whole yielded value. With a leading
   parameter, a single scalar leaves a fresh empty Array on every pass. */
static void emit_iter_rest_array(Compiler *c, int block, const char *rn, TyKind elem_t, const char *elem_src, Buf *b, int indent) {
  emit_indent(b, indent);
  /* Assign the prologue-declared slot (type_block_rest_params registers the
     rest param as a TY_POLY_ARRAY method local, so `lv_<rest>` is declared and
     GC-rooted once in the prologue). SP_GC_ROOT roots the slot address `&lv_x`,
     so this per-iteration reassignment is covered without re-rooting -- no
     shadow declaration, no per-iteration root accumulation. (Its cell where a proc made of the same block has it
     in one.) */
  emit_local_ref(c, block, rn, b);
  buf_puts(b, " = sp_PolyArray_new();\n");
  if (elem_src) {
    emit_indent(b, indent);
    Buf bx; memset(&bx, 0, sizeof bx);
    if (elem_t == TY_POLY) buf_printf(&bx, "%s", elem_src);
    else emit_boxed_elem_read(c, elem_t, elem_src, &bx);
    buf_puts(b, "sp_PolyArray_push(");
    emit_local_ref(c, block, rn, b);
    buf_printf(b, ", %s);\n", bx.p ? bx.p : elem_src);
    free(bx.p);
  }
}

/* A general boxed element may distribute over several parameters. Its
   caller handles that case with the poly autosplat path. */
int emit_iter_bind_rest(Compiler *c, int block, int np, TyKind elem_t,
                        const char *elem_src, Buf *b, int indent) {
  const char *rn = block_rest_name(c, block);
  if (!rn || !*rn) return 0;
  if (np >= 1 && elem_t == TY_POLY) return -1;
  emit_iter_rest_array(c, block, rn, elem_t, np ? NULL : elem_src, b, indent);
  return 1;
}

/* A numeric walk yields one number even when the slot is boxed (a
   Rational, a wide Integer, or a step with runtime-dependent types). */
static void emit_scalar_member(Compiler *c, int block, const char *orig, const char *param,
                               TyKind type, const char *value, Buf *b, int indent) {
  const char *rn = block_rest_name(c, block);
  if (block_needs_argument_binding(c, block) || (rn && block_rest_boxed(c, comp_scope_of(c, block), rn))) {
    Buf args = {0};
    buf_puts(&args, "sp_yielded_args(0, ");
    if (type == TY_POLY) buf_puts(&args, value);
    else emit_boxed_elem_read(c, type, value, &args);
    buf_puts(&args, ")");
    emit_boxed_yield_binds(c, block, args.p, b, indent, 0);
    free(args.p);
    return;
  }
  if (param) emit_iter_param_assign(c, block, orig, param, type, value, b, indent);
  if (rn && *rn) emit_iter_rest_array(c, block, rn, type, param ? NULL : value, b, indent);
}

static void emit_scalar_temp(Compiler *c, int block, const char *orig, const char *param,
                             TyKind type, int temp, Buf *b, int indent) {
  char value[32]; snprintf(value, sizeof value, "_t%d", temp);
  emit_scalar_member(c, block, orig, param, type, value, b, indent);
}

/* Mark every `next` written where the value of `id` is: `id` itself, the
   last statement of a sequence, an arm of an `if`, `unless`, `case` or
   `begin`, the right of an `and` or `or`. An `ensure` clause, a condition
   and every other operand are not: their value is not the node's. The arms
   are read through the iterator; `&&` and `||` are leaves of it, whose right
   operand is walked from here (the left is not the block's value). */
typedef struct { const NodeTable *nt; char *mark; } MarkNexts;
static int mark_next_leaf(const VpLeaf *lf, void *ud) {
  const MarkNexts *m = ud;
  if (lf->reach) return 0;   /* left of `||`: `next` leaves the block before `||` tests it */
  if ((lf->kind == VPK_EXPR || lf->kind == VPK_JUMP) && nt_kind(m->nt, lf->node) == NK_NextNode)
    m->mark[lf->node] = 1;
  return 0;
}
static void mark_value_nexts(const NodeTable *nt, int id, char *mark) {
  if (id < 0 || id >= nt->count) return;
  MarkNexts m = { nt, mark };
  for_each_value_position(nt, id, VPS_ALL, mark_next_leaf, &m);
}

/* Is this `next` the value of the block it leaves: written where the block's
   last expression is, so that leaving the block with v and answering v are
   the same thing? The expression emitter takes such a `next v` as v (#3026).
   Any other `next` an expression holds -- an operand, an argument, the value
   of an assignment, `c && (next)` ahead of more statements -- has to leave
   the block from where it is. The marks are built once per node table. */
int next_is_block_value(Compiler *c, int next) {
  static char *mark; static const NodeTable *mark_nt; static int mark_n = -1; static unsigned mark_ver;
  const NodeTable *nt = c->nt;
  if (!mark || mark_nt != nt || mark_n != nt->count || mark_ver != nt->version) {
    free(mark);
    mark = sp_xcalloc((size_t)nt->count + 1, 1);
    NT_FOREACH_KIND(nt, NK_BlockNode, blk) mark_value_nexts(nt, nt_ref(nt, blk, "body"), mark);
    NT_FOREACH_KIND(nt, NK_LambdaNode, lam) mark_value_nexts(nt, nt_ref(nt, lam, "body"), mark);
    mark_nt = nt; mark_n = nt->count; mark_ver = nt->version;
  }
  return next >= 0 && next < nt->count && mark[next];
}

/* Emit a loop body, prefixing a `_redo_N:` label (and pushing it on the redo
   stack) when the body contains a `redo` that targets this loop. The label
   sits at the body top so `redo` re-runs the body without advancing. */
/* A loop that may not end (loop, an unproved while) polls for a delivered
   signal at its back-edge; a counted one only when no loop of its function
   encloses it, so an inner counted loop keeps no poll in its body (#9222),
   unless loop_keeps_sig_poll */
CgLoopPollState g_loop_poll;
/* The signal poll of the loop whose body is being emitted sits at its latch
   (emit_loop_body): after the body, and ahead of each next and redo that
   starts its next pass, once the frames the jump leaves are popped. At the
   top of the body it sat where the pass begins, and a pass that began with
   a call read back every value the body keeps in memory (a local the GC
   frame holds) after the join, though the call was taken almost never:
   a counter carried from one pass to the next went to the stack and came
   straight back. Either place is a point between two statements. */
void emit_loop_latch_poll(Buf *b, const char *end) {
  if (g_cg.loop.sig_latch)
    buf_printf(b, "%s%s%s;%s%s", hc_iter_poll_mark(g_loop_poll.poll_nest, 0), sig_poll_stmt(), hc_mark(),
               hc_iter_poll_mark(g_loop_poll.poll_nest, 1), end);
}
/* The polls at the top of a loop body (emit_loop_body): `uncounted`, the
   loop may not end; `nest`, how many loops of its function hold the body,
   the loop's own included. With `latch`, the signal poll is left to the
   caller, who puts it at the loop's latch; the answer says whether the loop
   takes one. */
static int emit_polls(Compiler *c, int body, Buf *b, int indent, int uncounted, int nest, int latch, int quiet);
int emit_loop_polls(Compiler *c, int body, Buf *b, int indent, int uncounted, int nest, int latch) {
  /* an array's walk an enclosing loop polls for (hcv_begin) */
  int quiet = g_loop_poll.quiet; g_loop_poll.quiet = 0;
  return emit_polls(c, body, b, indent, uncounted, nest, latch, quiet);
}
/* A builtin iterator's step (map, select, inject, sort_by, each_char, ...
   in its own C loop, emitted by the step helpers) whose pass may take as
   long as what a String holds (loop_pass_grows) polls at the step's head,
   as a loop body does: one pass may take milliseconds, so the iterator
   would hold a collection, a thread switch or a signal for the whole walk.
   Any other step takes none: its pass is short, and the iterator yields,
   as a runtime call over the array does, when it returns. Nor does a block
   the runtime calls back (`merge`'s, for a key both hashes hold): a poll
   there would run a collection inside the runtime's own walk. */
void emit_step_polls(Compiler *c, int body, Buf *b, int indent) {
  if (body >= 0 && loop_pass_grows(c, body)) emit_polls(c, body, b, indent, 0, g_loop_poll.poll_nest + 1, 0, 0);
}
static int emit_polls(Compiler *c, int body, Buf *b, int indent, int uncounted, int nest, int latch, int quiet) {
  /* (a block loop's region marks its own polls: hc_iter_poll_mark) */
  const char *mo = hc_iter_poll_mark(nest, 0), *mc = hc_iter_poll_mark(nest, 1);
  if (g_cgp.uses_threads && !quiet) { emit_indent(b, indent); buf_printf(b, "%sif (SP_UNLIKELY(SP_SAFEPOINT_POLL())) sp_safepoint()%s;%s\n", mo, hc_mark(), mc); }
  /* and for pending finalizers (sp_gc.h), when the program defines any. A
     finalizer is Ruby code that may resize an array this loop has cached, so
     the cache reloads after one runs, as after a safepoint. */
  if (g_cgp.uses_finalizers && !quiet) { emit_indent(b, indent); buf_printf(b, "%sif (SP_UNLIKELY(SP_ATOMIC_LOAD(&sp_fin_pending_flag, __ATOMIC_RELAXED))) sp_fin_run_pending()%s;%s\n", mo, hc_mark(), mc); }
  /* and for a delivered Signal.trap, Ruby code as a finalizer is */
  if (sig_polls() && (uncounted || nest == 1 || loop_keeps_sig_poll(c, body)) && !poll_in_pure(c, body)) {
    if (latch) return 1;
    emit_indent(b, indent); buf_printf(b, "%s%s%s;%s\n", mo, sig_poll_stmt(), hc_mark(), mc);
  }
  return 0;
}

/* The body of the caller's literal block, when a loop runs it in place of a
   forwarded `&` (emit_iteration_stmt_body: `def each(&block) =
   @items.each(&block)` with @items not typed when the forward desugar ran).
   That body is the caller's code, as a yield's spliced block is: it runs
   with the caller's renames, self and break target, and a yield in it goes
   to the block one level out, as emit_block_invoke switches them. Run
   under the callee's, a yield in the body came back to this same block
   (map's `__enum_acc << yield(e)` pushed its own accumulator), and an ivar
   in it was read off the callee's self. */
static int g_fwd_splice_body = -1;
void emit_loop_body(Compiler *c, int body, Buf *b, int indent) {
  if (body >= 0 && body == g_fwd_splice_body) {
    g_fwd_splice_body = -1;
    InlineBlockCtx svx; inline_block_ctx_save(&svx);
    CgSelfBind svs = { g_cg.self.self, g_cg.self.self_deref, g_cg.self.emitting_class_id };
    BiRen bi = { .cs_nren = g_ren.n };
    bi.bi_nren = g_cg.yield.block_nren < bi.cs_nren ? g_cg.yield.block_nren : bi.cs_nren;
    bi.cnt = bi.cs_nren - bi.bi_nren;
    bi_block_side(&bi);
    int svb = g_cg.yield.block_id;
    g_cg.yield.block_id = g_cg.yield.fallback; g_cg.yield.fallback = -1;
    g_cg.yield.block_nren = g_cg.yield.fallback_nren;
    g_cg.yield.block_param_name = g_cg.yield.block_owner_param_name;
    g_cg.yield.block_owner_param_name = g_cg.yield.fallback_param_name;
    int sv_ie_cls = g_cg.self.ie_class_id;
    /* (in a proc form -- map's own, which takes its block as a proc -- a
       yield in the body calls that proc) */
    yield_hand_to_caller();
    CgLoopState svl = g_cg.loop;
    g_cg.loop.brk_ser_var = g_cg.yield.block_brk_var;
    g_cg.loop.brk_ensure_base = g_cg.yield.block_brk_ebase;
    g_cg.loop.brk_exc_base = g_cg.yield.block_brk_exc_base;
    g_cg.loop.brk_rescue_base = g_cg.yield.block_brk_rescue_base;
    g_cg.yield.block_brk_var = g_cg.yield.blk_brk_fallback;
    g_cg.yield.block_brk_ebase = g_cg.yield.blk_brk_efallback;
    /* the fallback level just consumed, refilled from the yield targets as
       emit_block_invoke does, after the break scope above is taken (the
       refill moves the fallback's own break scope one block further out): a
       yield or a block parameter's call in the caller's block finds the
       caller's own block, not none */
    yield_refill_fallback(svb);
    emit_loop_body(c, body, b, indent);
    g_cg.loop = svl;
    bi_method_side(&bi); ren_copy_free(&bi.k);
    inline_block_ctx_restore(&svx); g_cg.self.self = svs.self; g_cg.self.self_deref = svs.deref; g_cg.self.emitting_class_id = svs.cls; g_cg.self.ie_class_id = sv_ie_cls;
    g_fwd_splice_body = body;
    return;
  }
  int poll_uncounted = g_loop_poll.uncounted; g_loop_poll.uncounted = 0;
  int poll_nest = ++g_loop_poll.poll_nest;
  /* break/next inside this body exit THIS C loop: record the live
     begin/rescue frame depth at loop entry so their emission can pop the
     frames opened inside the body (mirrors emit_return's accounting). */
  CgLoopState sv_loop = g_cg.loop;
  g_cg.loop.exc_base = g_cg.fn.exc_frame_depth; g_cg.loop.rescue_base = g_cg.fn.rescue_save_depth;
  g_cg.loop.ensure_base = g_cg.fn.ensure_depth;
  g_cg.loop.c_depth++;
  /* A `next <v>` in this body leaves THIS loop's iteration, so the value slot
     an enclosing collecting block opened (g_ie_next_var) is not its target.
     g_ie_res_poly stays: the while-as-value emitter sets it for its `break`. */
  g_cg.loop.next_var = NULL; g_cg.loop.next_ty = TY_UNKNOWN; g_cg.loop.next_handle = 0;
  int lbl = vp_first_jump(c->nt, body, VJ_REDO) >= 0 ? redo_label_push(body) : 0;
  int has_redo = lbl != 0;
  /* a block body's label goes after its setup, where emit_stmts puts it */
  if (has_redo && block_of_body(c, body) >= 0) g_redo.pending = lbl;
  else if (has_redo) { emit_indent(b, indent); buf_printf(b, "_redo_%d: ;\n", lbl); }
  /* A loop whose condition already polls (hc_loop_polls_in_cond) takes them
     there instead: see emit_while. */
  int polls_here = !g_loop_poll.polls_in_cond;
  g_loop_poll.polls_in_cond = 0;
  g_cg.loop.sig_latch = polls_here && emit_loop_polls(c, body, b, indent, poll_uncounted, poll_nest, 1);
  /* a dispatch's builtin arm reads its RECEIVER as no object of the
     program's (g_poly_builtin_arm); the block's own calls are not that
     receiver's, and a user class owns their names as it does anywhere */
  int sv_arm = g_arm.builtin_arm ? view_push_arm(g_arm.pd_skip, g_arm.prbd_skip, 0) : -1;
  emit_stmts(c, body, b, indent);
  if (sv_arm >= 0) view_pop(c, sv_arm);
  if (g_cg.loop.sig_latch) { emit_indent(b, indent); emit_loop_latch_poll(b, "\n"); }
  if (has_redo) g_cg.fn.redo_depth--;
  g_loop_poll.poll_nest--;
  g_cg.loop = sv_loop;
}

/* Only the block reads the narrowed local. The receiver, parameter
   declaration and loop bookkeeping keep their ordinary types. */
static void emit_iteration_arm_body(Compiler *c, int block, TyKind kind, Buf *b, int indent) {
  int tok = view_push_iteration(c, block, kind, -1);
  emit_loop_body(c, nt_ref(c->nt, block, "body"), b, indent);
  view_pop(c, tok);
}

/* `recv.tap { |x| body }` / `recv.then { |x| body }` (alias yield_self) in
   expression position. tap runs the block for its side effect and yields the
   (unchanged) receiver; then yields the block's value. The loop body emits into
   the statement prelude (g_pre); the result temp is the expression value. */
int emit_tap_then_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!name) return 0;
  int is_tap = is_tap_name(name);
  int is_then = is_then_alias(name);
  if (!is_tap && !is_then) return 0;
  int block = nt_ref(nt, id, "block");
  if (block < 0 || nt_kind(nt, block) != NK_BlockNode) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return 0;
  TyKind et = repr_as_ty(c, recv);
  /* `x&.then { }` on a pointer whose NULL is nil (a Regexp, a Proc, an
     Exception a nil-defaulted parameter holds): the safe-navigation guard
     comes first and re-enters here for the non-nil arm (#11851) */
  if (nt_safe_nav(nt, id) && g_cg.arm.sn_skip != id &&
      ((ty_null_is_nil(et) && et != TY_POLY && et != TY_STRING && !ty_is_object(et) && node_may_be_null_nil(c, recv)) ||
       et == TY_CLASS)) return 0;   /* (a Class slot holds its nil as the nil class value: the guard's sn_cls arm) */
  /* an object whose class writes its own tap / then is called */
  if (ty_is_object(et) && cplan_has_method(c, id, ty_object_class(et), name, 0)) return 0;
  /* a boxed receiver that may be one goes through the dispatch, whose
     builtin arm comes back here (user_defines_or_reads is 0 inside it) */
  if (et == TY_POLY && user_defines_or_reads(c, name)) return 0;
  LocalVar *empty = is_tap ? tap_empty_array_slot(c, block, recv) : NULL;
  int empty_arr_adopt = empty && ty_is_array(empty->type);
  if (empty_arr_adopt) et = empty->type;
  /* (a call of a method with no value, call_answers_no_value, is void
     whatever type it reads as) */
  int no_val_call = call_answers_no_value(c, recv) || boxed_dispatch_no_value(c, recv);
  if (no_val_call) et = TY_VOID;
  if (et == TY_UNKNOWN) return 0;
  /* a nil receiver (`nil.tap { }`) has no scalar C type: carry it boxed.
     A receiver with no value (void: a method answering nothing usable, or
     one that always raises) is run as a statement and yields nil. */
  int et_nil = (et == TY_NIL), et_void = (et == TY_VOID);
  if (et_nil || et_void) et = TY_POLY;
  int body = nt_ref(nt, block, "body");
  int bn = 0;
  const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  if (is_then && bn < 1) return 0;  /* then must yield a value */
  const char *p0 = block_param_name(c, block, 0);
  if (p0) p0 = rename_local(p0);

  int tr = ++g_tmp;
  Buf rb; memset(&rb, 0, sizeof rb);
  int et_h = 0;
  /* the adopted empty-literal receiver materializes as a FRESH mutable container
     of the block-param type -- emit_expr would render `[]` as its own untyped
     default (sp_IntArray_new()), mismatching et (#3200). */
  if (empty_arr_adopt) {
    if (et == TY_POLY_ARRAY) buf_puts(&rb, "sp_PolyArray_new()");
    else buf_printf(&rb, "sp_%sArray_new()", array_kind(et) ? array_kind(et) : "Int");
  }
  else if (et == TY_STRING) {
    emit_strbuf_handle_of(c, recv, &rb);
    et_h = 1;
  }
  /* a receiver that can be nil is held as its oint: the parameter gets
     the nil (`x = nil; x.then { |y| y.nil? }`), and unwrapping it here
     raised before the block ran */
  int ro = !empty_arr_adopt && !et_h && !et_nil && !et_void && oint_kind(et) && repr_opt_producer(c, recv);
  if (empty_arr_adopt || et_h) ;
  else if (et_void) {
    Buf vb; memset(&vb, 0, sizeof vb);
    emit_expr(c, recv, &vb);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "%s;\n", vb.p ? vb.p : ""); free(vb.p);
    buf_puts(&rb, "sp_box_nil()");
  }
  else if (ro) emit_oint_expr(c, recv, et, &rb);
  else if (et_nil) emit_boxed(c, recv, &rb); else emit_expr_face(c, recv, et, &rb);
  emit_indent(g_pre, g_indent);
  if (ro) buf_puts(g_pre, oint_ctype(et)); else emit_repr_ctype(c, repr_rendered(c, et, et_h), g_pre);
  buf_printf(g_pre, " _t%d = %s;\n", tr, rb.p ? rb.p : ""); free(rb.p);
  if (needs_root(et)) { emit_indent(g_pre, g_indent); emit_gc_root_tmp_h(c, et, et_h, tr, g_pre); buf_puts(g_pre, "\n"); }

  /* a then result temp is declared outside the (optional) shadow block so the
     block value escapes it. */
  int tres = 0, tres_o = 0; TyKind rett = TY_VOID; int rett_h = 0;
  /* `then` read as the handle, or stored as one (a call
     marked to hand out the handle), answers its block's value as one */
  int hres = is_then && native_handle_wanted(c, id);
  /* (one representation: a String value of either face is collected as the handle) */
  if (is_then && repr_as_ty(c, id) == TY_STRING) hres = 1;
  if (is_then) {
    rett = hres ? TY_STRING : repr_as_ty(c, id);
    rett_h = hres;
    /* A body that always `break`s completes normally nowhere, so it publishes
       no result type and `void` cannot declare the slot the substrate writes
       (#3986). The break itself delivers its value through sp_brk_val, and the
       slot is dead on that path, so a boxed one keeps the C valid. */
    /* TY_NIL joins them: `then { }` desugars to `then { nil }`, whose result
       type has no C slot either -- emit_ctype spells it `void` (#4028). */
    if (ty_is_nil_void_or_unknown(rett)) rett = TY_POLY;
    tres = ++g_tmp;
    /* a number the block can answer nil for (a `next`, a nil tail): the
       slot is its oint, the substrate stores that form (BvDest.oint) */
    tres_o = oint_kind(rett) && repr_opt_producer(c, id);
    emit_indent(g_pre, g_indent);
    if (tres_o) buf_puts(g_pre, oint_ctype(rett)); else emit_repr_ctype(c, repr_rendered(c, rett, rett_h), g_pre);
    buf_printf(g_pre, " _t%d = %s;\n", tres, tres_o ? oint_nil(rett) : default_value_from_compiler(c, rett));
    if (needs_root(rett)) { emit_indent(g_pre, g_indent); emit_gc_root_tmp_h(c, rett, rett_h, tres, g_pre); buf_puts(g_pre, "\n"); }
  }

  Scope *tsc = p0 ? comp_scope_of(c, block) : NULL;
  ArmBinding binding = tap_binding(c, block, et);
  LocalVar *tlv0 = binding.slot[0];
  Repr tlvr = tlv0 ? repr_of_slot(c, tlv0) : (Repr){0};
  int unbox_scalar = et == TY_POLY && ty_is_int_or_float(binding.type[0]);
  const char *unbox = NULL;
  if (unbox_scalar && binding.type[0] == TY_INT)
    unbox = slot_is_oint(tlv0) ? "sp_unbox_oint" : "sp_poly_to_i";
  else if (unbox_scalar)
    unbox = slot_is_oint(tlv0) ? "sp_unbox_ofloat" : "sp_poly_to_f";
  int use_shadow = tlv0 && !unbox && (tlvr.as_ty != et || tlvr.handle != et_h);
  /* a receiver held as its oint into a boxed parameter is boxed with its
     nil: a shadow of the receiver's type unwrapped the nil and raised */
  int box_ro = use_shadow && ro && tlvr.as_ty == TY_POLY && tlvr.kind == RK_BOXED;
  if (box_ro) use_shadow = 0;
  int view = use_shadow || unbox ? view_push_binding(c, block, &binding, bb, bn) : -1;
  int din = g_indent;
  if (use_shadow) {
    emit_indent(g_pre, g_indent); buf_puts(g_pre, "{\n");
    din = g_indent + 1;
    emit_indent(g_pre, din); emit_repr_ctype(c, repr_rendered(c, et, et_h), g_pre);
    if (ro) buf_printf(g_pre, " lv_%s = %s(_t%d);\n", p0, oint_arg(et), tr);
    else buf_printf(g_pre, " lv_%s = _t%d;\n", p0, tr);
    if (!(cg_is_captured(p0)))
      emit_cell_shadow_store(c, tsc, p0, g_pre, din);
  }
  else if (p0) {
    emit_indent(g_pre, g_indent);
    if (unbox) buf_printf(g_pre, "lv_%s = %s(_t%d);\n", p0, unbox, tr);
    else if (box_ro) {
      char s2[64]; snprintf(s2, sizeof s2, "%s(_t%d)", oint_arg(et), tr);
      buf_printf(g_pre, "lv_%s = _t%d.nil ? sp_box_nil() : ", p0, tr);
      emit_boxed_text(c, et, s2, g_pre);
      buf_puts(g_pre, ";\n");
    }
    /* a block parameter holding its nil beside the value takes the plain
       receiver temp wrapped (the receiver's own nil was guarded away) */
    else if (ro && !slot_is_oint(tlv0)) buf_printf(g_pre, "lv_%s = %s(_t%d);\n", p0, oint_arg(et), tr);
    else if (ro) buf_printf(g_pre, "lv_%s = _t%d;\n", p0, tr);
    else if (oint_kind(et) && slot_is_oint(tlv0)) buf_printf(g_pre, "lv_%s = %s(_t%d);\n", p0, oint_of(et), tr);
    else buf_printf(g_pre, "lv_%s = _t%d;\n", p0, tr);
    /* The block's parameter may be CELLED -- something inside the body needs it
       as a proc's capture, which here means a dispatch arm that hands the inner
       block over as a proc rather than splicing it. The arms that DO splice read
       the cell, and nothing had written it: the binding above fills the plain
       slot only, so the cell kept its NULL and `body << chunk` dereferenced it
       (#4418, SIGSEGV; a String receiver made it a nil instead). The publish
       belongs at the binding, which is the one point every arm passes through --
       the capture fill, where it used to be, is only reached when a proc is
       actually built. */
    /* Inlined inside a real proc function the cell is reachable only through
       the capture struct and is not this frame's to name, which is the guard
       the loop emitters carry for the same publish. */
    if (!(cg_is_captured(p0)))
      emit_cell_shadow_store(c, tsc, p0, g_pre, g_indent);
  }

  /* the block's own calls are not the arm's: a builtin arm's reading of
     its value (g_poly_builtin_arm) stays outside it (step_arm_begin) */
  int sv = g_indent; g_indent = din;
  int arm = step_arm_begin();
  if (is_then) {
    /* The body goes through the next-aware substrate: `next <v>` inside a
       `then` block leaves the block WITH that value, and this splice has no
       loop of its own, so a bare `continue` was both value-dropping and
       invalid C (#3978). The do{}while(0) wrapper it emits makes the
       continue exit exactly this block. */
    char destbuf[24]; snprintf(destbuf, sizeof destbuf, "_t%d", tres);
    /* The slot is the poly array a `next` arm of another kind widened the
       value to while the tail is still typed: say so, or the substrate keys
       the arms and the tail on the tail's kind (#4747). */
    Repr tailr = repr_of(c, bb[bn - 1]);
    TyKind tailt = tailr.as_ty;
    BvDest bv = {
      .ty = hres ? TY_STRING
          : (rett == TY_POLY_ARRAY && tailr.elem != TY_POLY && array_to_poly_fn(tailt)) ? rett : TY_UNKNOWN,
      .handle = hres,
      .oint = tres_o,
    };
    emit_block_value_into(c, block, destbuf, rett == TY_POLY, bv, din);
  }
  else {
    /* tap discards the block's value, but a `next` still leaves the block --
       same wrapper, no destination. */
    CgLoopState sv_loop = cg_loop_enter();
    g_cg.loop.next_var = NULL;
    emit_indent(g_pre, din); buf_puts(g_pre, "do {\n");
    int bi = din + 1; g_indent = bi;
    emit_iter_step_body(c, block, g_pre, bi);
    g_indent = din;
    emit_indent(g_pre, din); buf_puts(g_pre, "} while (0);\n");
    cg_loop_leave(sv_loop);
  }
  step_arm_end(c, arm);
  g_indent = sv;
  if (use_shadow) { emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n"); }
  if (view >= 0) view_pop(c, view);

  /* a tap boxed where its receiver is not (a yield's value at one inlined
     site, typed by that site's block, where the sites' blocks differ)
     answers the receiver boxed */
  if (is_tap && repr_as_ty(c, id) == TY_POLY && et != TY_POLY && !et_nil && !et_void && !empty_arr_adopt) {
    char src[64];
    if (et_h) snprintf(src, sizeof src, "sp_strbuf_read(_t%d)", tr);
    else if (ro) snprintf(src, sizeof src, "%s(_t%d)", oint_arg(et), tr);
    else snprintf(src, sizeof src, "_t%d", tr);
    /* (a receiver held as its oint boxes its nil as nil) */
    if (ro) buf_printf(b, "(_t%d.nil ? sp_box_nil() : ", tr);
    emit_boxed_text(c, et, src, b);
    if (ro) buf_puts(b, ")");
    return 1;
  }
  /* The retained receiver supplies tap's result after the block. Its
     bytes view uses the live payload so a subsequent box keeps the
     same String object. */
  if (is_tap && et_h && repr_as_ty(c, id) == TY_STRING &&
      !native_handle_wanted(c, id))
    buf_printf(b, "sp_strbuf_read(_t%d)", tr);
  /* tap's value is the receiver's oint, unwrapped for a plain reader */
  else if (is_tap && ro && !repr_opt_producer(c, id)) buf_printf(b, "%s(_t%d)", oint_arg(et), tr);
  /* (one representation: a then the mode collected as the handle answers
     its bytes face where the node is a String) */
  else if (!is_tap && !native_handle_wanted(c, id) && repr_as_ty(c, id) == TY_STRING) buf_printf(b, "sp_strbuf_read(_t%d)", tres);
  else buf_printf(b, "_t%d", is_tap ? tr : tres);
  return 1;
}

/* The nil a block param of type `pt` receives when an auto-splat
   source array has no item at the param's index. Mirrors the proc-literal
   convention in codegen.c (a missing arg binds nil, not a typed zero).
   `pt` is only ever TY_POLY or a scalar slot type (int/bool/float/symbol/
   string) here: these params are bound from poly-container elements, and a
   value-type (Range/Time/Complex/Rational/object value-type) boxes to poly
   inside a container, so it never arrives as a typed struct slot. */
static void emit_block_param_nil(Compiler *c, TyKind pt, Buf *b) {
  (void)c;
  switch (pt) {
  case TY_POLY:              buf_puts(b, "sp_box_nil()"); break;
  case TY_BOOL:              buf_puts(b, "0"); break;
  case TY_INT: case TY_FLOAT: buf_puts(b, oint_nil(pt)); break;   /* the parameter's slot holds its nil */
  case TY_SYMBOL:            buf_puts(b, "((sp_sym)-1)"); break;
  default:                   buf_puts(b, "NULL"); break;  /* string / heap ptr */
  }
}

/* Bind block param `pname` (already renamed) of type `pt` from a boxed
   sp_RbVal source `src`: a poly param takes the box directly; a scalar param
   unboxes down to its slot type. As in emit_block_param_nil, `pt` is TY_POLY
   or a scalar slot type only -- a value-type element is boxed to poly in its
   container, so emit_unbox_text is never asked for a struct-by-value slot. */
void emit_block_param_from_boxed(Compiler *c, const char *pname, TyKind pt,
                                 const char *src, const LocalVar *lv, Buf *b) {
  int is_h = (pt == TY_STRING);
  buf_printf(b, "lv_%s = ", pname);
  if (pt == TY_POLY) buf_puts(b, src);
  /* an Integer or Float slot that holds its nil takes the element with it */
  else if (lv && oint_kind(pt) && slot_is_oint(lv)) buf_printf(b, "%s(%s)", pt == TY_FLOAT ? "sp_unbox_ofloat" : "sp_unbox_oint", src);
  else emit_unbox_repr(c, repr_rendered(c, pt, is_h), src, b);
  buf_puts(b, ";\n");
}

/* A block iterator in VALUE position returns its receiver (each,
   each_value/each_key/each_pair, each_with_index, reverse_each): evaluate the
   receiver into a temp, run the statement emitter with the receiver's
   emission overridden to the temp, and yield the temp. Statement position
   never reaches this (emit_stmt claims iterators first). */
/* `<array>.take_while.with_index { |v, i| pred }` (and drop_while): a blockless
   take_while/drop_while returns an Enumerator whose with_index feeds the index
   to the predicate. Emit the take/drop-while loop with a running index over the
   typed array source, collecting into a fresh array of the same kind (#3182). */
int emit_takewhile_with_index(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (iter_op_of(name) != ITER_OP_WITH_INDEX) return 0;
  int block = nt_ref(nt, id, "block");
  if (block < 0 || nt_kind(nt, block) != NK_BlockNode) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || nt_kind(nt, recv) != NK_CallNode) return 0;
  const char *rnm = nt_str(nt, recv, "name");
  int is_take = rnm && sp_streq(rnm, "take_while");
  int is_drop = rnm && sp_streq(rnm, "drop_while");
  if ((!is_take && !is_drop) || nt_ref(nt, recv, "block") >= 0 || nt_ref(nt, recv, "arguments") >= 0)
    return 0;
  int src = nt_ref(nt, recv, "receiver");
  if (src < 0) return 0;
  Repr sr = repr_of(c, src);
  TyKind srt = sr.as_ty;
  if (!ty_is_array(srt)) return 0;
  const char *k = (sr.elem == TY_POLY) ? "Poly" : array_kind(srt);
  if (!k) return 0;
  int body = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  if (bn < 1) return 0;
  int wargc; const int *wargv = call_args(nt, id, &wargc);
  Scope *bs = comp_scope_of(c, block);
  const char *p0 = block_param_name(c, block, 0);
  const char *p1 = block_param_name(c, block, 1);
  LocalVar *p0lv = (p0 && bs) ? scope_local(bs, p0) : NULL;
  LocalVar *p1lv = (p1 && bs) ? scope_local(bs, p1) : NULL;

  int ta = ++g_tmp, tr = ++g_tmp, ti = ++g_tmp, toff = ++g_tmp;
  int tdrop = is_drop ? ++g_tmp : -1;
  Buf sb = expr_buf(c, src);
  emit_indent(g_pre, g_indent);
  emit_root_ptr_kind(g_pre, k, "Array", ta, sb.p, "\n");
  free(sb.p);
  emit_indent(g_pre, g_indent);
  emit_root_new_kind(g_pre, k, "Array", tr, "\n");
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_int _t%d = ", toff);
  if (wargc == 1 && wargv) emit_int_expr(c, wargv[0], g_pre); else buf_puts(g_pre, "0");
  buf_puts(g_pre, ";\n");
  if (is_drop) { emit_indent(g_pre, g_indent); buf_printf(g_pre, "int _t%d = 1;\n", tdrop); }
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < sp_%sArray_length(_t%d); _t%d++) {\n", ti, ti, k, ta, ti);
  char es[64]; typed_elem_getf(es, sizeof es, srt, k, "_t%d, _t%d", ta, ti);
  TyKind et = sr.elem;
  if (p0lv) {
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "lv_%s = ", rename_local(p0));
    /* coerce the typed element to the param's declared type: box when the
       param widened to poly, else assign the typed value directly. */
    if (p0lv->type == TY_POLY && et != TY_POLY) { Buf bx; memset(&bx, 0, sizeof bx); emit_boxed_elem_read(c, et, es, &bx); buf_puts(g_pre, bx.p ? bx.p : "sp_box_nil()"); free(bx.p); }
    else buf_puts(g_pre, es);
    buf_puts(g_pre, ";\n");
  }
  if (p1lv) {
    emit_indent(g_pre, g_indent + 1);
    if (p1lv->type == TY_POLY) buf_printf(g_pre, "lv_%s = sp_box_int(_t%d + _t%d);\n", rename_local(p1), ti, toff);
    else buf_printf(g_pre, "lv_%s = _t%d + _t%d;\n", rename_local(p1), ti, toff);
  }
  emit_iter_step_lead(c, body, bn - 1, g_pre, g_indent + 1);
  int sv = g_indent; g_indent++;
  Buf cb; memset(&cb, 0, sizeof cb); emit_cond(c, bb[bn - 1], &cb); g_indent = sv;
  emit_indent(g_pre, g_indent + 1);
  if (is_take) {
    buf_printf(g_pre, "if (!(%s)) break;\n", cb.p ? cb.p : "0");
    emit_indent(g_pre, g_indent + 1);
    if (et == TY_STRING) buf_printf(g_pre, "sp_StrArray_push_e(_t%d, sp_StrArray_get_e(_t%d, _t%d));\n", tr, ta, ti);
    else { emit_array_entry(g_pre, k, "push"); buf_printf(g_pre, "(_t%d, %s);\n", tr, es); }
  }
  else {
    buf_printf(g_pre, "if (_t%d && (%s)) continue;\n", tdrop, cb.p ? cb.p : "0");
    emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "_t%d = 0;\n", tdrop);
    emit_indent(g_pre, g_indent + 1);
    if (et == TY_STRING) buf_printf(g_pre, "sp_StrArray_push_e(_t%d, sp_StrArray_get_e(_t%d, _t%d));\n", tr, ta, ti);
    else { emit_array_entry(g_pre, k, "push"); buf_printf(g_pre, "(_t%d, %s);\n", tr, es); }
  }
  free(cb.p);
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
  /* the kept elements carry the receiver's nils */
  if (is_numeric_literal_tag(k)) {
    emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_%sArray_nil_from(_t%d, _t%d);\n", k, tr, ta);
  }
  buf_printf(b, "_t%d", tr);
  return 1;
}

/* The iterator names whose value IS the receiver and which emit_iter_value_expr
   lowers by hoisting that receiver into a temp. Shared with the tail-statement
   emitter, which has to know whether this path can carry the value before it
   commits to the statement form. */
int iter_value_answers_recv(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  const IterNameRow *row = iter_method_find(name);
  if (!row) return 0;
  if (row->flags & ITF_ANSWERS_RECV) return 1;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return 0;
  int has_blk = nt_ref(nt, id, "block") >= 0;
  /* each_slice / each_cons answer the receiver too; over a Hash or a
     Range that receiver is the marked `to_a` hop's own receiver (or a Range
     materialized in place, #3920); with a block over an Array they answer it */
  if (row->flags & ITF_WINDOW) {
    if ((nt_kind(nt, recv) == NK_CallNode && nt_str(nt, recv, "enum_recv")) ||
        repr_of(c, recv).as_ty == TY_RANGE)
      return 1;
    return has_blk && ty_is_array(repr_of(c, recv).as_ty);
  }
  if (!has_blk) return 0;
  TyKind rt = repr_of(c, recv).as_ty;
  /* combination, permutation, and their repeated forms with a block over an
     Array answer that Array */
  if (row->flags & ITF_COMBINATION) return ty_is_array(rt);
  /* a boxed receiver's chars, bytes, codepoints or grapheme_clusters with a
     block answers the receiver (iter_boxed_str_block_arm walks it) */
  if (row->flags & ITF_BOXED_STR_ANSWERS) return rt == TY_POLY && !user_defines_or_reads(c, name);
  switch (row->op) {
  case ITER_OP_STEP:
    return rt == TY_RANGE || rt == TY_FLOAT_RANGE || rt == TY_STR_RANGE ||
           rt == TY_TIME_RANGE || rt == TY_OBJ_RANGE;
  case ITER_OP_UPTO:
    return rt == TY_STRING;
  default:
    return 0;
  }
}

/* A receiver the value of an iteration answers is read twice, once under the
   `to_a` hop the call walks and once as the answer, and one that acts
   (`(z = lit(1); 1..2).each_entry { }`) ran twice. Bind it once, ahead of the
   statement where the hop's own receiver temps go, and push an override so
   both reads take the binding; answers 1 when the caller must pop it. */
int iter_recv_bind_once(Compiler *c, int node) {
  if (!g_pre || g_argov.n >= MAX_ARG_OVERRIDE || !subtree_has_side_effect(c, node)) return 0;
  Repr otr = repr_of(c, node);
  TyKind ot = otr.as_ty;
  if (ot == TY_UNKNOWN) return 0;
  int t = ++g_tmp;
  Buf ob = expr_buf(c, node);
  emit_indent(g_pre, g_indent);
  emit_ctype(c, ot, g_pre);
  buf_printf(g_pre, " _t%d = %s;", t, ob.p ? ob.p : "");
  free(ob.p);
  emit_operand_root(c, otr.kind == RK_BOXED ? TY_POLY : ot, 1, t, g_pre);
  buf_puts(g_pre, "\n");
  view_bind_temp(node, t);
  return 1;
}

/* Set by emit_iter_value_expr around the Enumerator walk in emit_iteration_stmt: the temp
   that receives what `e.each { }` answers. */
static int g_enum_walk_res = 0;
void set_enum_walk_result(int tmp) { g_enum_walk_res = tmp; }
int enum_walk_result_pending(void) { return g_enum_walk_res != 0; }

/* A boxed receiver's `each { }` that the run-time dispatch serves because a
   class of the program takes a block for `each` built a proc and called
   the dispatch for every receiver, an Array's too. Where the plan splits it
   (cplan_each_split), the receiver is read once into a temp, the kinds the
   dispatch's enum-proc arm serves walk inline, as the call emits in a
   program with no such class, and any other value takes the dispatch. An
   Enumerator's walk answers from the walk it ran (sp_poly_each_walk_answer),
   as the dispatch's does. Each arm is emitted under an arm view naming the
   call (ArmCtx.each_inline, each_dispatch), so neither splits it again. */
int each_split_applies(Compiler *c, int id) {
  /* none inside a split's dispatch arm: its block is a proc of its own, so
     a boxed `each` in it split there as well as in the inline arm, and the
     C doubled at every level of nesting. An inner `each` there takes the
     dispatch's way, as before the split; the inline arm, where the builtins
     run, keeps its inner splits. */
  return g_arm.each_inline != id && g_arm.each_dispatch < 0 && g_argov.n < MAX_ARG_OVERRIDE &&
         cplan_each_split(c, id).n > 0;
}
/* an arm of the split, emitted into `out` under its arm view */
static int emit_each_split_arm(Compiler *c, int id, int inline_arm, int as_value, Buf *out, int indent) {
  int va = view_push_arm(g_arm.pd_skip, g_arm.prbd_skip, g_arm.builtin_arm);
  if (inline_arm) g_arm.each_inline = id; else g_arm.each_dispatch = id;
  int ok = 1;
  if (as_value && inline_arm) ok = emit_iter_value_expr(c, id, out);
  else if (as_value) emit_boxed(c, id, out);
  else if (inline_arm) ok = emit_iteration_stmt(c, id, out, indent);
  else emit_stmt(c, id, out, indent);
  view_pop(c, va);
  return ok;
}
/* both arms over the receiver read once: a statement, or (as_value) the
   value of whichever arm ran. The dispatch arm's own set-up (its proc, the
   captures it hands on) goes inside that arm, so the inline arm builds
   none of it. */
static int emit_each_split(Compiler *c, int id, int as_value, Buf *b, int indent) {
  int recv = nt_ref(c->nt, id, "receiver");
  int frame = g_plan_check ? pa_begin(id) : -1;
  int t = ++g_tmp;
  Buf rb; memset(&rb, 0, sizeof rb);
  emit_expr(c, recv, &rb);
  view_bind_temp(recv, t);
  Buf ib, db, dp;
  memset(&ib, 0, sizeof ib); memset(&db, 0, sizeof db); memset(&dp, 0, sizeof dp);
  /* (a statement whose caller reads what the walk answers, a break
     wrapper's: the inline arm records its walk's answer there, and the
     dispatch arm the value of the program's own each) */
  int wres = as_value ? 0 : g_enum_walk_res;
  int ok = emit_each_split_arm(c, id, 1, as_value, &ib, indent + 2);
  if (ok && wres && g_enum_walk_res == 0) {
    Buf *sv_pre = g_pre;
    g_pre = &dp;
    Buf dv; memset(&dv, 0, sizeof dv);
    emit_each_split_arm(c, id, 0, 1, &dv, indent + 2);
    g_pre = sv_pre;
    if (dp.p) buf_puts(&db, dp.p);
    emit_indent(&db, indent + 2);
    buf_printf(&db, "_t%d = %s;\n", wres, dv.p ? dv.p : "sp_box_nil()");
    free(dv.p); free(dp.p); memset(&dp, 0, sizeof dp);
  }
  else if (ok) {
    Buf *sv_pre = g_pre;
    if (as_value) g_pre = &dp;
    emit_each_split_arm(c, id, 0, as_value, &db, indent + 2);
    g_pre = sv_pre;
  }
  view_unbind(g_argov.n - 1);
  /* a block `index` runs find_index's copy: an instance of a class of the program has no index to walk
     (a Struct, a Set) nor has nil, unless the program defines one */
  const char *iwn = enum_walk_name(c, id, recv, NULL);
  if (ok && iwn && sp_streq(iwn, "index") && !an_user_defines_method(c, "index")) {
    char chk[160];
    snprintf(chk, sizeof chk, "if (_t%d.tag == SP_TAG_NIL || (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id >= 0)) sp_raise_nomethod(sp_nomethod_msg(\"index\", _t%d));\n", t, t, t, t);
    Buf *dst = as_value ? &dp : &db, nb;
    memset(&nb, 0, sizeof nb);
    buf_puts(&nb, chk); buf_puts(&nb, dst->p ? dst->p : "");
    free(dst->p); *dst = nb;
  }
  if (ok && as_value) {
    buf_printf(b, "({ sp_RbVal _t%d = %s; SP_GC_ROOT_RBVAL(_t%d); (", t, rb.p ? rb.p : "sp_box_nil()", t);
    emit_penum_kind_test(c, id, nt_str(c->nt, id, "name"), b, t);
    emit_arysub_own_name_exclusions(c, id, nt_str(c->nt, id, "name"), b, t);
    buf_printf(b, ") ? %s : ({ %s %s; }); })", ib.p ? ib.p : "sp_box_nil()", dp.p ? dp.p : "",
               db.p ? db.p : "sp_box_nil()");
  }
  else if (ok) {
    emit_indent(b, indent); buf_puts(b, "{\n");
    emit_indent(b, indent + 1);
    emit_root_rbval(b, t, rb.p, "\n");
    emit_indent(b, indent + 1); buf_puts(b, "if ("); emit_penum_kind_test(c, id, nt_str(c->nt, id, "name"), b, t);
    emit_arysub_own_name_exclusions(c, id, nt_str(c->nt, id, "name"), b, t);
    buf_puts(b, ") {\n");
    buf_puts(b, ib.p ? ib.p : "");
    emit_indent(b, indent + 1); buf_puts(b, "} else {\n");
    buf_puts(b, db.p ? db.p : "");
    emit_indent(b, indent + 1); buf_puts(b, "}\n");
    emit_indent(b, indent); buf_puts(b, "}\n");
  }
  free(rb.p); free(ib.p); free(db.p); free(dp.p);
  if (g_plan_check) {
    if (ok) { pa_resume(frame); pa_observe(PA_BUILTIN, PA_KEY_BUILTIN + PB_ENUM_INLINE, -1, TY_UNKNOWN, PC_SAME);
              pa_end(c, frame, cplan_each_split(c, id)); }
    else pa_drop(frame);
  }
  return ok;
}
int emit_iter_value_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!name) return 0;
  /* A `&.` call has to reach the safe-nav guard first: this lowering answers
     the receiver and never looks at the operator, so `v&.each { }` walked a
     nil receiver and raised where CRuby answers nil. Stand down only BEFORE
     the guard runs -- it re-enters this emission on the guarded temp with
     g_sn_skip set, and that pass has to lower normally. */
  { int sn_recv = nt_ref(nt, id, "receiver");
    if (nt_safe_nav(nt, id) && g_cg.arm.sn_skip != id &&
        sn_recv >= 0 && repr_of(c, sn_recv).kind == RK_BOXED) return 0; }
  if (!iter_value_answers_recv(c, id)) return 0;
  int block = nt_ref(nt, id, "block");
  int recv = nt_ref(nt, id, "receiver");
  if (block < 0 || recv < 0) return 0;
  if (nt_kind(nt, block) != NK_BlockNode) return 0;
  /* the value: the inline walk's answer or the dispatch's */
  if (each_split_applies(c, id)) return emit_each_split(c, id, 1, b, 0);
  /* `e.each { }` over an Enumerator answers what its underlying each does:
     a generator's body value, a materialized one's collection. The walk
     runs once; the `to_a` hop in front of it is never evaluated. */
  if ((is_each_or_index(name)) &&
      nt_kind(nt, recv) == NK_CallNode && nt_str(nt, recv, "enum_each_wrap") &&
      nt_ref(nt, recv, "receiver") >= 0 &&
      repr_as_ty(c, nt_ref(nt, recv, "receiver")) == TY_ENUMERATOR &&
      repr_of(c, id).kind == RK_BOXED) {
    int enum_node = nt_ref(nt, recv, "receiver");
    int tres = ++g_tmp;
    Buf wb; memset(&wb, 0, sizeof wb);
    g_enum_walk_res = tres;
    int wok = emit_iteration_stmt(c, id, &wb, 0);
    g_enum_walk_res = 0;
    if (!wok) { free(wb.p); return 0; }
    /* (a bsearch Enumerator's walk takes the block as a proc, which a
       program that makes none needs no arm for) */
    if (is_each_name(name) && an_program_makes_bsearch_enum(c)) {
      Buf eb; memset(&eb, 0, sizeof eb); emit_boxed(c, enum_node, &eb);
      Buf pb; memset(&pb, 0, sizeof pb); emit_proc_literal(c, block, &pb);
      int tenum = ++g_tmp, tproc = ++g_tmp;
      buf_printf(b, "({ sp_RbVal _t%d = %s; SP_GC_ROOT_RBVAL(_t%d); sp_RbVal _t%d = sp_box_nil(); SP_GC_ROOT_RBVAL(_t%d); if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_ENUMERATOR && _t%d.v.p && ((sp_Enumerator *)_t%d.v.p)->is_bsearch) { sp_Proc *_t%d = %s; SP_GC_ROOT(_t%d); _t%d = sp_enum_bsearch_each_proc((sp_Enumerator *)_t%d.v.p, _t%d); } else { %s } _t%d; })",
                 tenum, eb.p ? eb.p : "sp_box_nil()", tenum,
                 tres, tres, tenum, tenum, tenum, tenum,
                 tproc, pb.p ? pb.p : "NULL", tproc,
                 tres, tenum, tproc,
                 wb.p ? wb.p : "", tres);
      free(eb.p); free(pb.p);
    }
    else {
      buf_printf(b, "({ sp_RbVal _t%d = sp_box_nil(); SP_GC_ROOT_RBVAL(_t%d); %s _t%d; })",
                 tres, tres, wb.p ? wb.p : "", tres);
    }
    free(wb.p);
    return 1;
  }
  Repr rr = repr_of(c, recv);
  TyKind rt = rr.as_ty;
  /* A poly receiver is allowed: `each` answers the receiver whatever kind it
     turns out to hold, and the loop below walks it through the poly surface.
     Bails on its own below when the iteration cannot be emitted. */
  if (rt == TY_UNKNOWN) return 0;
  if (g_argov.n >= MAX_ARG_OVERRIDE) return 0;
  /* When the receiver was rewritten to `obj.__enum_to_a` (a user Enumerable or
     Struct routed through its synthesized member array, #2546/#2547), the block
     iterator must still yield the ORIGINAL receiver `obj`, not the intermediate
     array: Enumerable#reverse_each / #each_with_index return the enumerable.
     Bind obj once, materialize the array from that binding, iterate, yield obj. */
  int objn = -1;
  if (nt_kind(nt, recv) == NK_CallNode) {
    const char *rnm = nt_str(nt, recv, "name");
    if (rnm && sp_streq(rnm, "__enum_to_a")) objn = nt_ref(nt, recv, "receiver");
    else if (nt_str(nt, recv, "enum_recv")) objn = nt_ref(nt, recv, "receiver");
  }
  /* run the statement emitter against the temp into a scratch buffer first:
     splice only when it handles the shape, else leave the node to the
     later handlers untouched */
  int ta = ++g_tmp;
  view_bind_temp(recv, ta);
  Buf body; memset(&body, 0, sizeof body);
  /* a boxed `each` answers from the walk it runs (sp_poly_each_walk_answer) */
  int twres = rr.kind == RK_BOXED && is_each_name(name) ? ++g_tmp : 0;
  g_enum_walk_res = twres;
  int ok = emit_iteration_stmt(c, id, &body, 0);
  int walked = twres && g_enum_walk_res == 0;
  g_enum_walk_res = 0;
  view_unbind(g_argov.n - 1);
  if (!ok) { free(body.p); return 0; }
  /* The original receiver is read twice, once under the hop and once as the
     answer */
  int to = objn >= 0 ? iter_recv_bind_once(c, objn) : 0;
  buf_puts(b, "({ ");
  emit_ctype(c, rt, b);
  buf_printf(b, " _t%d = ", ta);
  emit_expr(c, recv, b);
  buf_puts(b, "; ");
  /* Root the hoisted receiver on the same test hoist_loop_recv uses: it lives
     across the whole loop body, which allocates. is_scalar_ret() answers TRUE
     for arrays, hashes and objects (it asks how a value is RETURNED, not
     whether it is collectable), so this rooted almost nothing. */
  TyKind rroot = rr.kind == RK_BOXED ? TY_POLY : rt;
  if (ty_gc_holds_refs(c, rroot) && (rroot != TY_STR_RANGE || !walked)) {
    emit_gc_root_tmp_refs_h(c, rroot, 1, ta, b);
    buf_puts(b, " ");
  }
  if (walked) emit_root_rbval(b, twres, NULL, " ");
  buf_puts(b, body.p ? body.p : "");
  free(body.p);
  /* yield the original Enumerable receiver, not the intermediate member array:
     `obj` is already materialized inside the `obj.__enum_to_a` emission above
     (hoisted into a temp for GC when non-trivial, else a plain lvalue), so
     re-emitting it here references that same value rather than re-evaluating. */
  if (objn >= 0) { buf_puts(b, " "); emit_expr(c, objn, b); buf_puts(b, "; })"); }
  /* a boxed Enumerator's `each { }` answers its walk's result -- the
     collection an `each` Enumerator was made from -- not the Enumerator */
  else if (walked) buf_printf(b, " _t%d; })", twres);
  else if (rr.kind == RK_BOXED && nt_name_is(nt, id, SYM_EACH))
    buf_printf(b, " sp_poly_each_answer(_t%d); })", ta);
  else buf_printf(b, " _t%d; })", ta);
  if (to) view_unbind(g_argov.n - 1);
  return 1;
}

/* Bind such a value (`src`, an sp_oint) to block parameter pv: as is into
   an oint slot, boxed into a boxed one; a plain Integer slot takes it
   through sp_oint_arg, whose nil is the TypeError */
static void iter_bind_hash_oval(Compiler *c, LocalVar *pv, const char *src, Buf *b) {
  (void)c;
  if (pv && slot_is_oint(pv) && pv->type == TY_INT) buf_puts(b, src);
  else if (pv && pv->type == TY_POLY) buf_printf(b, "sp_box_oint(%s)", src);
  else buf_printf(b, "sp_oint_arg(%s)", src);
}
static void emit_filter_body(Compiler *c, int body, int tnv, int tk, int is_rej, Buf *b, int indent) {
  const NodeTable *nt = c->nt;
  int bn = 0; const int *bb = nt_arr(nt, body, "body", &bn);
  CgLoopState sv_loop = g_cg.loop;
  char nxbuf[32]; snprintf(nxbuf, sizeof nxbuf, "_t%d", tnv);
  g_cg.loop.next_var = nxbuf; g_cg.loop.res_poly = 1; g_cg.loop.next_ty = TY_UNKNOWN; g_cg.loop.next_handle = 0;
  g_cg.loop.exc_base = g_cg.fn.exc_frame_depth; g_cg.loop.rescue_base = g_cg.fn.rescue_save_depth; g_cg.loop.ensure_base = g_cg.fn.ensure_depth;
  g_cg.loop.c_depth++;
  /* The loop may be the builtin arm of a poly dispatch, beside a class's
     own reject!, which reads its receiver as no object of the program's
     (g_poly_builtin_arm). Drop it for the step, as the step helpers do. */
  int arm = step_arm_begin();
  /* the step's setup: locals fresh, and a redo's label after them */
  if (block_of_body(c, body) >= 0) emit_block_locals_reset(c, block_of_body(c, body), b, indent + 1);
  int rd_lbl = emit_iter_step_stmts(c, body, b, indent + 1, NULL);
  if (nt_kind(nt, bb[bn - 1]) == NK_NextNode) emit_stmt(c, bb[bn - 1], b, indent + 1);
  else {
    /* the predicate in its own buffer: a multi-statement terminal (a block
       ending in an if/else expression) lowers its statements through g_pre,
       and they belong inside the loop body, before the verdict */
    Buf cpre = {0}, cexpr = {0};
    CgPre svp = cg_pre_enter(&cpre, indent + 1);
    emit_cond(c, bb[bn - 1], &cexpr);
    cg_pre_leave(svp);
    buf_drain_to(&cpre, b);
    emit_indent(b, indent + 1);
    buf_printf(b, "_t%d = %s(%s);\n", tk, is_rej ? "!" : "", cexpr.p ? cexpr.p : "0");
    free(cexpr.p);
  }
  step_arm_end(c, arm);
  if (rd_lbl) g_cg.fn.redo_depth--;
  g_cg.loop = sv_loop;
}

/* The frame that marks the hash in `h` as walked while the loop runs, so a
   new key the block stores raises before it is stored
   (sp_hash_iter_check_add); the cleanup pops it on a return, and the pop
   after the loop on the way out of it. Answers the mark's temp. */
static int emit_hash_iter_push(const char *h, Buf *b, int indent) {
  int tm = ++g_tmp;
  emit_indent(b, indent);
  buf_printf(b, "int SP_CLEANUP(sp_hash_iter_leave) _t%d = %s;\n", tm, h);
  return tm;
}
static void emit_hash_iter_pop(int tm, Buf *b, int indent) {
  emit_indent(b, indent); buf_printf(b, "sp_poly_recur_pop(_t%d);\n", tm);
}

/* A filter compacts its Array and an Enumerator closes its generator
   on every exit. Both wrap the loop in an ensure, so next stays local
   to the loop. Emit the Array or generator cleanup after popping the frame. */
void emit_walk_ensure_open(Compiler *c, int eid, Buf *b, int indent) {
  emit_indent(b, indent); buf_printf(b, "int _retf%d = 0;\n", eid);
  emit_restart_region_open(b, eid, indent);
  emit_indent(b, indent); buf_printf(b, "int _excf%d = 0;\n", eid);
  emit_indent(b, indent); buf_printf(b, "const char *_excmsg%d = NULL; SP_GC_ROOT_STR(_excmsg%d);\n", eid, eid);
  emit_indent(b, indent); buf_printf(b, "const char *_exccls%d = NULL;\n", eid);
  emit_indent(b, indent); buf_printf(b, "void *_excobj%d = NULL; SP_GC_ROOT(_excobj%d);\n", eid, eid);
  emit_ensure_push(c, eid, ensure_region_has_retval(), b, indent);
  emit_indent(b, indent); buf_puts(b, "sp_exc_check_depth();\n");
  emit_indent(b, indent); buf_puts(b, "sp_exc_rootmark[sp_exc_top] = sp_gc_nroots; sp_rescue_mark[sp_exc_top] = sp_rescue_sp;\n");
  emit_indent(b, indent); buf_puts(b, "sp_exc_msg[sp_exc_top] = 0; sp_exc_obj[sp_exc_top] = 0; sp_exc_top++;\n");
  emit_indent(b, indent); buf_puts(b, "if (setjmp(sp_exc_stack[sp_exc_top-1]) == 0) {\n");
  g_cg.fn.exc_frame_depth++;
}

EnsureCtx emit_walk_ensure_cleanup(int eid, Buf *b, int indent) {
  g_cg.fn.exc_frame_depth--;
  emit_indent(b, indent + 1); buf_puts(b, "SP_EXC_POP(1);\n");
  emit_indent(b, indent); buf_puts(b, "}\n");
  emit_indent(b, indent); buf_puts(b, "else {\n");
  emit_indent(b, indent + 1); buf_puts(b, "sp_exc_top--;\n");
  emit_indent(b, indent + 1); buf_puts(b, "sp_gc_nroots = sp_exc_rootmark[sp_exc_top]; sp_rescue_sp = sp_rescue_mark[sp_exc_top];\n");
  emit_indent(b, indent + 1); buf_puts(b, "if (sp_unwind_kind == SP_UNWIND_NONE) {\n");
  emit_indent(b, indent + 2);
  buf_printf(b, "_excf%d = 1; _excmsg%d = sp_exc_msg[sp_exc_top]; _exccls%d = sp_exc_cls[sp_exc_top]; _excobj%d = sp_exc_caught_obj();\n",
             eid, eid, eid, eid);
  emit_indent(b, indent + 1); buf_puts(b, "}\n");
  emit_indent(b, indent); buf_puts(b, "}\n");
  EnsureCtx completed = g_eh.ensure[--g_cg.fn.ensure_depth];
  buf_printf(b, "_ensure%d: ;\n", eid);
  return completed;
}

void emit_walk_ensure_finish(Compiler *c, const EnsureCtx *completed, Buf *b, int indent) {
  emit_indent(b, indent); buf_puts(b, "if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();\n");
  emit_restart_region_close(b, completed, indent);
  emit_ensure_exit(c, completed, b, indent);
}

/* The region of a boxed receiver's walk, whose generator is closed however the block leaves it. The
   region and the close are emitted only where the program can tell. */
PolyWalkRegion emit_poly_walk_open(Compiler *c, Buf *b, int indent) {
  PolyWalkRegion r = { .loop = g_cg.loop };
  if (g_exc_abort || g_cg.fn.ensure_depth >= MAX_ENSURE_DEPTH || !an_program_sees_close(c)) return r;
  r.eid = ++g_tmp;
  emit_walk_ensure_open(c, r.eid, b, indent);
  /* (an ensure in the block ends its own jumps there, not in this region) */
  g_cg.loop.exc_base = g_cg.fn.exc_frame_depth; g_cg.loop.rescue_base = g_cg.fn.rescue_save_depth;
  g_cg.loop.ensure_base = g_cg.fn.ensure_depth;
  return r;
}
void emit_poly_walk_close(Compiler *c, const PolyWalkRegion *r, int walk, Buf *b, int indent) {
  if (!r->eid) return;
  g_cg.loop = r->loop;
  EnsureCtx completed = emit_walk_ensure_cleanup(r->eid, b, indent);
  emit_indent(b, indent); buf_printf(b, "sp_poly_walk_close(_t%d);\n", walk);
  emit_walk_ensure_finish(c, &completed, b, indent);
}

/* The in-place filter loop of select! / filter! / reject! / keep_if /
   delete_if on a hash of any variant, into `b` at `indent`, over the receiver
   text `rs`: the hash in `_t<tr>`, its pair count before the loop in
   `_t<torig>` and after it in `_t<twp>`, for the caller to answer from.
   The block's parameters take the variant's key and value types, so a
   general hash's block sees sp_RbVals; a one-parameter block takes the key
   alone. The predicate is read by Ruby truthiness.

   The loop's state lives outside it, and the advance or the delete is the
   for's own third clause, not a statement at the end of the body: `next` in
   the block is a C `continue`, which runs the third clause and skips whatever
   the body ends with -- as a trailing statement it was skipped and the same
   pair ran forever (the each loop's #3782). The verdict is the predicate's,
   or the value a `next` left, or nil for a bare one. CRuby refuses a new key
   during the iteration, and permits deleting one: a pair the block deleted
   slides the next pair into its slot, so the index advances only while the
   slot still holds the key the block was given (#3569), and a drop deletes
   by that key, which a block that deleted it already made a no-op.
   Answers 0 for a block with no body to read. */
int emit_hash_filter_loop(Compiler *c, int recv, int block, TyKind rt, const char *name,
                          const char *rs, Buf *b, int indent, int *tr, int *torig, int *twp) {
  const NodeTable *nt = c->nt;
  const char *hn = ty_hash_cname(rt);
  int is_rej = iter_is_filter_reject(name);
  const char *p0_raw = block_param_name(c, block, 0);
  const char *p1_raw = block_param_name(c, block, 1);
  const char *kp = p0_raw ? rename_local(p0_raw) : NULL;
  const char *vp = p1_raw ? rename_local(p1_raw) : NULL;
  int body = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  if (!hn || bn < 1) return 0;
  (void)recv;
  ArmBinding binding = filter_binding(c, block, rt);
  TyKind hkt = binding.type[0], hvt = binding.type[1];
  LocalVar *klv = binding.slot[0], *vlv = binding.slot[1];
  int view = view_push_binding(c, block, &binding, bb, bn);
  int t = ++g_tmp, ti = ++g_tmp, to = ++g_tmp, tw = ++g_tmp;
  int tn = ++g_tmp, tk = ++g_tmp, tkey = ++g_tmp, tnv = ++g_tmp;
  /* rooted: a receiver that is a temporary has no other holder once its own
     expression is done, and the block body, or the general hash's delete,
     may collect before the loop is through */
  emit_indent(b, indent); emit_ctype(c, rt, b);
  buf_printf(b, " _t%d = %s; ", t, rs); emit_gc_root_tmp(c, rt, t, b); buf_puts(b, "\n");
  emit_indent(b, indent);
  buf_printf(b, "if (sp_gc_is_frozen(_t%d)) sp_raise_frozen_hash_at(_t%d, %s);\n", t, t, hash_box_cls(rt));
  emit_indent(b, indent);
  buf_printf(b, "sp_int _t%d = _t%d ? _t%d->len : 0;\n", to, t, t);
  emit_indent(b, indent);
  buf_printf(b, "sp_int _t%d = 0, _t%d = 0; sp_RbVal _t%d = sp_box_nil();\n", tn, tk, tnv);
  emit_indent(b, indent); emit_ctype(c, hkt, b);
  if (hkt == TY_POLY) buf_printf(b, " _t%d = sp_box_nil(); SP_GC_ROOT_RBVAL(_t%d);\n", tkey, tkey);
  else if (hkt == TY_STRING) buf_printf(b, " _t%d = NULL; SP_GC_ROOT_STR(_t%d);\n", tkey, tkey);
  else buf_printf(b, " _t%d = 0;\n", tkey);
  Buf hp = {0}; buf_printf(&hp, "sp_poly_recur_push(SP_POLY_RECUR_HASH_ITER, _t%d, NULL)", t);
  int tm = emit_hash_iter_push(hp.p, b, indent);
  free(hp.p);
  emit_indent(b, indent);
  buf_printf(b, "for (sp_int _t%d = 0; _t%d && _t%d < SP_HLEN(_t%d); ({", ti, t, ti, t);
  buf_printf(b, " if (_t%d->len > _t%d) sp_raise_cls(\"RuntimeError\","
                " \"can't add a new key into hash during iteration\");", t, tn);
  buf_printf(b, " if (_t%d < 0) _t%d = %ssp_poly_truthy(_t%d);", tk, tk, is_rej ? "!" : "", tnv);
  buf_printf(b, " if (!_t%d) sp_%sHash_delete(_t%d, _t%d);", tk, hn, t, tkey);
  buf_printf(b, " else if (_t%d < SP_HLEN(_t%d) && ", ti, t);
  if (hkt == TY_POLY) buf_printf(b, "sp_rbval_eql_key(_t%d->keys[_t%d->order[_t%d]], _t%d)", t, t, ti, tkey);
  else if (hkt == TY_STRING) buf_printf(b, "sp_str_eq(_t%d->order[_t%d], _t%d)", t, ti, tkey);
  else buf_printf(b, "_t%d->order[_t%d] == _t%d", t, ti, tkey);
  buf_printf(b, ") _t%d++; })) {\n", ti);
  emit_indent(b, indent + 1);
  buf_printf(b, "_t%d = _t%d->len; _t%d = -1; _t%d = sp_box_nil(); _t%d = %s;\n",
             tn, t, tk, tnv, tkey, hash_order_key(rt, t, ti));
  /* A rest, an optional or a post reaches here only over a boxed receiver,
     whose Hash arm this is (emit_array_filter_loop's Array arm says why):
     the key and the value bind from the two values the step yields, as
     CRuby's block binds them; by name alone, `|*kv|` read nil. */
  /* a block the desugar lowered to one boxed value it takes apart at run
     time (bs_lowered, over a receiver that may be an Array or a Hash) takes
     the pair here, as the Array arm's element */
  int pair1 = kp && !vp && nt_int(nt, block, "bs_lowered", 0) && klv && klv->type == TY_POLY;
  if (pair1 || block_binds_gathered(c, block)) {
    int tp = ++g_tmp;
    char ks[32]; snprintf(ks, sizeof ks, "_t%d", tkey);
    emit_indent(b, indent + 1);
    emit_root_new(b, "sp_PolyArray", tp, "\n");
    emit_indent(b, indent + 1);
    buf_printf(b, "sp_PolyArray_push(_t%d, ", tp); emit_boxed_text(c, hkt, ks, b); buf_puts(b, ");\n");
    emit_indent(b, indent + 1);
    buf_printf(b, "sp_PolyArray_push(_t%d, ", tp);
    if (hash_int_vals_nil(c, recv, rt)) buf_printf(b, "sp_box_oint(%s)", hash_order_oval(rt, t, ti));
    else if (rt == TY_POLY_POLY_HASH) buf_puts(b, hash_order_val(rt, t, ti));
    else {
      char hs2[32], ks2[64];
      snprintf(hs2, sizeof hs2, "_t%d", t);
      snprintf(ks2, sizeof ks2, "_t%d->order[_t%d]", t, ti);
      emit_hash_val_box_text(c, rt, hs2, ks2, b);
    }
    buf_puts(b, ");\n");
    if (pair1) {
      emit_indent(b, indent + 1);
      buf_printf(b, "sp_RbVal lv_%s = sp_box_poly_array(_t%d); SP_GC_ROOT_RBVAL(lv_%s);\n", kp, tp, kp);
    }
    else {
      char vals[32]; snprintf(vals, sizeof vals, "_t%d", tp);
      emit_boxed_step_binds(c, block, vals, b, indent + 1, 0);
    }
    kp = vp = NULL;
  }
  /* a key or a value the block holds outlives its pair when the block drops
     the pair itself, or is reassigned, and then allocates, so a collectable
     one is rooted, as the each loop's are */
  if (kp) {
    emit_indent(b, indent + 1);
    if (hkt == TY_STRING) {
      buf_printf(b, "sp_String *lv_%s = sp_String_key_handle(_t%d); SP_GC_ROOT(lv_%s);\n", kp, tkey, kp);
    }
    else {
      emit_ctype(c, hkt, b);
      buf_printf(b, " lv_%s = _t%d;", kp, tkey);
      if (hkt == TY_POLY) buf_printf(b, " SP_GC_ROOT_RBVAL(lv_%s);", kp);
      buf_puts(b, "\n");
    }
  }
  if (vp && hash_int_vals_nil(c, recv, rt)) {
    /* a value that can be nil (D3b-ii), bound as the parameter holds it */
    emit_indent(b, indent + 1);
    buf_puts(b, vlv && slot_is_oint(vlv) ? "sp_oint" : "sp_int");
    buf_printf(b, " lv_%s = ", vp);
    iter_bind_hash_oval(c, vlv && slot_is_oint(vlv) ? vlv : NULL, hash_order_oval(rt, t, ti), b);
    buf_puts(b, ";\n");
  }
  else if (vp) {
    /* a value of a Hash that holds the handle (elem_held) binds as that
       handle into a parameter whose slot is one, its bytes into any other */
    int vh = typed_elem_is_handle(rt) && repr_of_slot(c, vlv).handle;
    emit_indent(b, indent + 1);
    if (vh) buf_puts(b, "sp_String *"); else emit_ctype(c, hvt, b);
    buf_printf(b, " lv_%s = ", vp);
    if (typed_elem_is_handle(rt)) emit_strbuf_param_bind_h(c, vlv, TY_STRING, 1, hash_order_val(rt, t, ti), b);
    else buf_puts(b, hash_order_val(rt, t, ti));
    buf_puts(b, ";");
    if (hvt == TY_POLY) buf_printf(b, " SP_GC_ROOT_RBVAL(lv_%s);", vp);
    else if (vh) buf_printf(b, " SP_GC_ROOT(lv_%s);", vp);
    else if (hvt == TY_STRING) buf_printf(b, " SP_GC_ROOT_STR(lv_%s);", vp);
    buf_puts(b, "\n");
  }
  emit_filter_body(c, body, tnv, tk, is_rej, b, indent);
  emit_indent(b, indent); buf_puts(b, "}\n");
  emit_hash_iter_pop(tm, b, indent);
  emit_indent(b, indent);
  buf_printf(b, "sp_int _t%d = _t%d ? _t%d->len : 0;\n", tw, t, t);
  if (view >= 0) view_pop(c, view);
  *tr = t; *torig = to; *twp = tw;
  return 1;
}

/* The in-place filter loop of select! / filter! / reject! / keep_if /
   delete_if on an array of any kind, into `b` at `indent`: the array in
   `_t<tr>`, its length before the loop in `_t<torig>` and after it in
   `_t<twp>`, for the caller to answer from. The block's parameter takes the
   element type, and the predicate is read by Ruby truthiness.

   The kept elements are written down over the dropped ones as the loop
   goes, and the length is cut once at the end. The advance and the keep are
   the for's own third clause, not the end of the body: `next` in the block
   is a C `continue`, which runs the third clause and skips whatever the
   body ends with -- as a trailing statement the keep was skipped, and a
   `next` dropped the element whatever value it carried. The verdict is the
   predicate's, or the value a `next` left, or nil for a bare one.

   The loop runs inside an ensure region, the protocol of emit_begin's ensure
   clause with an ensure body that is C alone: whatever leaves the loop
   early -- a `break`, a `raise`, a `return`, a `throw` -- lands here, the
   elements the block never saw are moved down behind the kept ones, the
   one it was given among them, and the length is cut, as CRuby's
   select_bang_ensure does; then the exit goes on its way. Without it the
   array was left as the compaction had it, the kept elements over the
   first slots and the old length in force. At the ensure stack's limit the
   loop goes without the region, as emit_begin's clause does, and an early
   exit leaves the array as before. The ensure body can raise only for an
   array the block froze under it, and then the FrozenError goes out in
   place of whatever was on its way, with no cause. The verdict slot, -1
   until the predicate or a `next` sets it, is what lets the keep sit in
   the third clause; emit_block_value_into's do-while cannot give that.
   Answers 0 for a block with no body to read, or an array of no typed
   kind, having emitted nothing. */
int emit_array_filter_loop(Compiler *c, int recv, int block, TyKind rt, const char *name,
                           Buf *b, int indent, int *tr, int *torig, int *twp) {
  const NodeTable *nt = c->nt;
  /* (an object array, which narrow_object_arrays admits, is an sp_PtrArray
     of sp_X * elements) */
  const char *kk = (rt == TY_POLY_ARRAY) ? "Poly" : ty_is_obj_array(rt) ? "Ptr" : array_kind(rt);
  int is_rej = iter_is_filter_reject(name);
  const char *bp0 = block_param_name(c, block, 0);
  const char *bp = bp0 ? rename_local(bp0) : NULL;
  int body = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  if (!kk || bn < 1) return 0;
  int region = g_cg.fn.ensure_depth < MAX_ENSURE_DEPTH;
  ArmBinding binding = filter_binding(c, block, rt);
  TyKind et = binding.type[0], fsaved = binding.saved[0];
  LocalVar *flv = binding.slot[0];
  /* Binding the element handle lets a mutator in the block change
     the String in the Array. */
  int one_h = et == TY_STRING && flv && repr_of_slot(c, flv).handle &&
              !block_binds_gathered(c, block) && !(g_face_live.box && g_face_live.recv == recv);
  /* a boxed parameter that a nested block captures lives in a cell, which
     the frame declares boxed. A shadow cannot retype that cell, so an
     object element binds boxed into the parameter (as in emit_collect_expr). */
  /* (so a boxed parameter a nested block writes, over an element of another kind: arm_param_kept_boxed) */
  int boxed_cell = flv && !one_h && fsaved == TY_POLY &&
                   ((flv->is_cell && ty_is_object(et)) || (et != TY_POLY && arm_param_kept_boxed(c, block, &binding)));
  /* A String Array that holds the handle (a flat_map's result, whose block
     parameter the scope left widened): the parameter shadowed over it is
     the handle too, as one the scope holds so is (one_h), not the bytes */
  int held_h = flv && !one_h && !boxed_cell && et == TY_STRING && typed_elem_is_handle(rt) &&
               !block_binds_gathered(c, block) && !(g_face_live.box && g_face_live.recv == recv);
  int view = flv && !one_h && !boxed_cell ? view_push_binding(c, block, &binding, bb, bn) : -1;
  int t = ++g_tmp, ti = ++g_tmp, to = ++g_tmp, tw = ++g_tmp, tk = ++g_tmp, tnv = ++g_tmp, te = ++g_tmp;
  int eid = ++g_tmp, tj = ++g_tmp;
  /* Over a boxed Array (emit_face_arm), the loop reads, writes and cuts the
     box itself through the boxed accessors, where the receiver here is the
     poly copy the face made: a block that pushes onto the receiver or writes
     an element of it has the next step see that, as CRuby's live loop does,
     and nothing is written back over it from the copy. The copy stays the
     receiver's temp for the result text alone. */
  int live = g_face_live.box && g_face_live.recv == recv && rt == TY_POLY_ARRAY;
  /* an Integer or Float element is held with its nil, so a kept nil is
     written down as nil */
  int ote = oint_kind(et) && !live;
  /* an Array that holds the handle compacts by moving the handles, whatever its block's parameter binds
     (one_h): the row's `_e` entries */
  TyKind hrt = live || ote ? TY_UNKNOWN : rt;   /* (what the entries are asked of: the container row) */
  char lv[32], lenf[48], getf[48], setf[48];
  snprintf(lv, sizeof lv, "_t%d", live ? g_face_live.box : t);
  if (live) {
    snprintf(lenf, sizeof lenf, "sp_poly_arr_len");
    snprintf(getf, sizeof getf, "sp_poly_arr_get");
    snprintf(setf, sizeof setf, "sp_poly_arr_live_set");
    g_face_live.used = 1;
  }
  else {
    snprintf(lenf, sizeof lenf, "sp_%sArray_length", kk);
    { Buf ge = {0}; emit_elem_entry(&ge, 0, hrt, kk, ote ? "oget" : "get", ""); snprintf(getf, sizeof getf, "%s", ge.p); free(ge.p); }
    /* (a kept element written past the end of an array the block cut
       fills the gap with nil, as CRuby's store does, and as the setters of
       the other kinds do; the plain pointer setter drops it) */
    { Buf se = {0}; emit_elem_entry(&se, 0, hrt, kk, ote ? "oset" : ty_is_obj_array(rt) ? "set_grow" : "set", "");
      snprintf(setf, sizeof setf, "%s", se.p); free(se.p); }
  }
  Buf rb = expr_buf(c, recv);
  /* rooted: a receiver that is a temporary has no other holder once its own
     expression is done, and the block body may collect before the loop is
     through; so are the element, which the block can drop from the array,
     and the value a `next` leaves. The indexes are volatile: an early exit
     lands past the setjmp and reads them. */
  emit_indent(b, indent); emit_ctype(c, rt, b);
  buf_printf(b, " _t%d = %s; ", t, rb.p ? rb.p : ""); emit_gc_root_tmp(c, rt, t, b); buf_puts(b, "\n");
  free(rb.p);
  /* a frozen receiver is refused before the block runs, as CRuby's
     modify check refuses it; the first kept element's write did, after */
  emit_indent(b, indent);
  buf_printf(b, "if (_t%d && _t%d->frozen) sp_raise_frozen_array_at(_t%d, %s);\n", t, t, t,
             sp_streq(kk, "Poly") ? "SP_BUILTIN_POLY_ARRAY" : sp_streq(kk, "Str") ? "SP_BUILTIN_STR_ARRAY"
             : sp_streq(kk, "Float") ? "SP_BUILTIN_FLT_ARRAY" : sp_streq(kk, "Ptr") ? "SP_BUILTIN_PTR_ARRAY"
             : "SP_BUILTIN_INT_ARRAY");
  emit_indent(b, indent);
  buf_printf(b, "sp_int _t%d = %s(%s); volatile sp_int _t%d = 0, _t%d = 0; sp_int _t%d = 0;", to, lenf, lv, ti, tw, tk);
  buf_puts(b, " "); emit_root_rbval(b, tnv, NULL, "\n");
  emit_indent(b, indent);
  if (ote) buf_printf(b, "%s _t%d = %s;\n", oint_ctype(et), te, oint_nil(et));
  else if (typed_elem_is_handle(hrt)) emit_root_ptr(b, "sp_String", te, NULL, "\n");
  else {
    emit_ctype(c, et, b);
    if (et == TY_POLY) buf_printf(b, " _t%d = sp_box_nil(); SP_GC_ROOT_RBVAL(_t%d);\n", te, te);
    else if (et == TY_STRING) buf_printf(b, " _t%d = NULL; SP_GC_ROOT_STR(_t%d);\n", te, te);
    else if (ty_gc_rootable(c, et)) { buf_printf(b, " _t%d = NULL; ", te); emit_gc_root_tmp(c, et, te, b); buf_puts(b, "\n"); }
    else buf_printf(b, " _t%d = 0;\n", te);
  }
  if (region) emit_walk_ensure_open(c, eid, b, indent);
  int li = indent + region;   /* the loop's own indent */
  emit_indent(b, li);
  buf_printf(b, "for (; _t%d < %s(%s); ({", ti, lenf, lv);
  buf_printf(b, " if (_t%d < 0) _t%d = %ssp_poly_truthy(_t%d);", tk, tk, is_rej ? "!" : "", tnv);
  /* a kept element is written down only when it moves, as CRuby's is: a
     block that wrote to its receiver at this index keeps what it wrote */
  buf_printf(b, " if (_t%d) { if (_t%d != _t%d) %s(%s, _t%d, _t%d); _t%d++; } _t%d++; })) {\n",
             tk, tw, ti, setf, lv, tw, te, tw, ti);
  emit_indent(b, li + 1);
  buf_printf(b, "_t%d = -1; _t%d = sp_box_nil(); _t%d = %s(%s, _t%d);\n", tk, tnv, te, getf, lv, ti);
  /* A rest, an optional or a post, or plain requireds an Array element
     spreads across, reach here only over a boxed receiver, whose Array arm
     this is: desugar_builtin_iter_block_shapes lowers them for a typed
     receiver, and leaves a box alone, whose Hash arm takes a pair instead.
     They bind from the step's one value as CRuby's block binds it. Bound by
     the first name alone, `|*qs|` was never bound and read nil, and
     `|a, b|` took the whole element. */
  char es[32]; snprintf(es, sizeof es, "_t%d", te);
  /* the elements of a PolyArray of handles (a fresh String
     Array's, emit_array_filter_loop_handles) are Strings, not tuples to
     spread, bound to a parameter the scope holds as the handle */
  int handle_param = et == TY_POLY && (ty_is_string(fsaved));
  if (block_binds_gathered(c, block)) {
    Buf eb; memset(&eb, 0, sizeof eb);
    if (et == TY_POLY) buf_puts(&eb, es);
    else if (ote) buf_printf(&eb, "%s(%s)", oint_box(et), es);
    else emit_boxed_text(c, et, es, &eb);
    Buf vals; memset(&vals, 0, sizeof vals);
    buf_printf(&vals, "sp_yielded_args(0, %s)", eb.p ? eb.p : es);
    emit_boxed_step_binds(c, block, vals.p, b, li + 1, 0);
    free(eb.p); free(vals.p);
  }
  else if (et == TY_POLY && block_lead_only(c, block) && !block_param_is_multi(c, block, 0) && !handle_param) {
    Buf pb; memset(&pb, 0, sizeof pb);
    emit_tuple_block_params(c, block, block, es, &pb);
    if (pb.p) { emit_indent(b, li + 1); buf_printf(b, "%s\n", pb.p + (pb.p[0] == ' ')); }
    free(pb.p);
  }
  else if (bp && one_h) {
    emit_indent(b, li + 1);
    buf_printf(b, "lv_%s = _t%d;\n", bp, te);
  }
  /* (a String Array's entry is the handle: boxed as the handle, so the block's mutation is the element's) */
  else if (bp && boxed_cell && et == TY_STRING && sp_streq(kk, "Str") && !live) {
    emit_indent(b, li + 1);
    buf_printf(b, "lv_%s = sp_box_nullable_obj((void *)(%s), SP_BUILTIN_STRBUF);\n", bp, es);
  }
  /* (an Integer or Float entry is held with its nil: boxed through it) */
  else if (bp && boxed_cell && ote) {
    emit_indent(b, li + 1);
    buf_printf(b, "lv_%s = %s(%s);\n", bp, oint_box(et), es);
  }
  else if (bp && boxed_cell) emit_iter_param_assign(c, block, bp0, bp, et, es, b, li + 1);
  else if (bp) {
    /* a poly parameter is the hoisted local, rooted where it is declared; a
       typed one shadows it at the element type, and a String is rooted */
    emit_indent(b, li + 1);
    /* a parameter slot that holds its nil reads the element with it */
    Scope *fbs = comp_scope_of(c, block);
    LocalVar *fpl = fbs && bp0 ? scope_local(fbs, bp0) : NULL;
    /* a parameter the scope holds as the handle over
       a PolyArray of handles (emit_array_filter_loop_handles) is shadowed
       boxed, as a typed one is */
    /* (so is one typed for another receiver of the block: the element here is boxed) */
    int boxed_shadow = handle_param || (et == TY_POLY && fsaved != TY_POLY && fsaved != TY_UNKNOWN);
    if (ote && fpl && slot_is_oint(fpl))
      buf_printf(b, "%s lv_%s = _t%d;", oint_ctype(et), bp, te);
    else if (ote) {
      emit_ctype(c, et, b); buf_printf(b, " lv_%s = _t%d.v;", bp, te);
    }
    else if (held_h) {
      /* the step holds the element as the Array holds it, the handle, and
         so does the parameter shadowed over a widened slot: a bang in the
         block changes the element */
      buf_printf(b, "sp_String *lv_%s = _t%d; SP_GC_ROOT(lv_%s);", bp, te, bp);
    }
    else {
      if (et != TY_POLY || boxed_shadow) { emit_ctype(c, et, b); buf_puts(b, " "); }
      buf_printf(b, "lv_%s = _t%d;", bp, te);
    }
    if (held_h) { }
    else if (et == TY_STRING) buf_printf(b, " SP_GC_ROOT_STR(lv_%s);", bp);
    else if (boxed_shadow) buf_printf(b, " SP_GC_ROOT_RBVAL(lv_%s);", bp);
    buf_puts(b, "\n");
  }
  emit_filter_body(c, body, tnv, tk, is_rej, b, li);
  emit_indent(b, li); buf_puts(b, "}\n");
  if (!region) {
    emit_indent(b, indent);
    /* live: CRuby answers nil when every element the loop reached was kept */
    if (live) buf_printf(b, "sp_poly_arr_live_truncate(%s, _t%d); _t%d = _t%d;\n", lv, tw, to, ti);
    else if (ote) buf_printf(b, "if (_t%d) sp_%sArray_cut(_t%d, _t%d);\n", t, kk, t, tw);
    /* (a block that cut the array leaves it cut, as CRuby does: the kept
       elements past its new end are gone) */
    else buf_printf(b, "if (_t%d && _t%d->len > _t%d) _t%d->len = _t%d;\n", t, t, tw, t, tw);
    if (view >= 0) view_pop(c, view);
    *tr = t; *torig = to; *twp = tw;
    return 1;
  }
  EnsureCtx completed = emit_walk_ensure_cleanup(eid, b, indent);
  /* the ensure body: the elements from the one the block was given on are
     moved down behind the kept ones, and the length is cut */
  emit_indent(b, indent);
  if (live) {
    buf_printf(b, "{ for (sp_int _t%d = _t%d; _t%d < %s(%s); _t%d++, _t%d++)", tj, ti, tj, lenf, lv, tj, tw);
    buf_printf(b, " if (_t%d != _t%d) %s(%s, _t%d, %s(%s, _t%d)); sp_poly_arr_live_truncate(%s, _t%d); _t%d = _t%d; }\n",
               tw, tj, setf, lv, tw, getf, lv, tj, lv, tw, to, ti);
  }
  else {
    buf_printf(b, "if (_t%d) { for (sp_int _t%d = _t%d; _t%d < sp_%sArray_length(_t%d); _t%d++, _t%d++)", t, tj, ti, tj, kk, t, tj, tw);
    buf_printf(b, " if (_t%d != _t%d) %s(_t%d, _t%d, %s(_t%d, _t%d));", tw, tj, setf, t, tw, getf, t, tj);
    if (ote) buf_printf(b, " sp_%sArray_cut(_t%d, _t%d); }\n", kk, t, tw);
    else buf_printf(b, " if (_t%d->len > _t%d) _t%d->len = _t%d; }\n", t, tw, t, tw);
  }
  emit_walk_ensure_finish(c, &completed, b, indent);
  if (view >= 0) view_pop(c, view);
  *tr = t; *torig = to; *twp = tw;
  return 1;
}


void emit_int_block_local(Buf *b, const LocalVar *slot, const char *local, int temp) {
  if (slot && slot->type == TY_POLY) buf_printf(b, "sp_RbVal lv_%s = sp_box_int(_t%d);", local, temp);
  else if (slot_is_oint(slot)) buf_printf(b, "sp_oint lv_%s = sp_oint_of(_t%d);", local, temp);
  else buf_printf(b, "sp_int lv_%s = _t%d;", local, temp);
}

/* Bind one zip block param. A poly slot takes a boxed source; a concrete
   slot takes a typed array read as-is. The remaining case is a concrete
   slot fed by a poly operand (`ai.zip(tj)` where `ai` is Array[Float] and
   `tj` is only an array at run time): the read is an sp_RbVal, and the
   param was still inferred as the receiver's element type. Assigning the
   box into that slot does not compile. Narrow it, keeping nil as the
   slot's own nil so a shorter operand still yields nil. */
void emit_zip_block_param(Compiler *c, TyKind slot, TyKind src_ty,
                          const char *src, Buf *b) {
  int slot_h = (slot == TY_STRING);
  if (slot == TY_POLY && src_ty != TY_POLY) emit_boxed_elem_read(c, src_ty, src, b);
  /* a String element into a param held as a String handle (one the block
     stores or mutates), as the each walk binds it */
  else if (slot_h && src_ty == TY_STRING) buf_printf(b, "sp_String_new_shared(%s)", src);
  else if (src_ty == TY_POLY && !ty_is_untyped(slot))
    emit_unbox_nilable_repr(c, repr_rendered(c, slot, slot_h), src, b);
  else buf_puts(b, src);
}

static void emit_poly_auto_splat(Compiler *c, int block, int telem, Buf *b, int indent) {
  Scope *bs = comp_scope_of(c, block);
  int npp = 0; while (block_param_name(c, block, npp)) npp++;
  /* (the parameters' implied to_ary of the value: its row); an Array of
     any kind splats, as sp_poly_ary_operand answers it */
  telem = emit_boxed_to_ary(c, nt_ref(c->nt, block, "parameters"), NTI_YIELDED, telem, b, indent + 1);
  emit_indent(b, indent + 1);
  buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_t%d.cls_id)) {\n", telem, telem);
  for (int pj = 0; pj < npp; pj++) {
    const char *pnj = block_param_name(c, block, pj);
    if (!pnj) break;
    LocalVar *plv = bs ? scope_local(bs, pnj) : NULL;
    TyKind pt = plv ? plv->type : TY_POLY;
    char src[64]; snprintf(src, sizeof src, "sp_poly_arr_get(_t%d, %d)", telem, pj);
    emit_indent(b, indent + 2);
    emit_block_param_from_boxed(c, rename_local(pnj), pt, src, plv, b);
  }
  emit_indent(b, indent + 1); buf_puts(b, "}\nelse {\n");
  for (int pj = 0; pj < npp; pj++) {
    const char *pnj = block_param_name(c, block, pj);
    if (!pnj) break;
    LocalVar *plv = bs ? scope_local(bs, pnj) : NULL;
    TyKind pt = plv ? plv->type : TY_POLY;
    emit_indent(b, indent + 2);
    if (pj == 0) {
      char src[32]; snprintf(src, sizeof src, "_t%d", telem);
      emit_block_param_from_boxed(c, rename_local(pnj), pt, src, plv, b);
    }
    /* (a slot typed from another arm of the call's dispatch may hold no nil) */
    else if (plv && oint_kind(pt) && repr_of_slot(c, plv).kind != RK_OPT)
      emit_block_param_from_boxed(c, rename_local(pnj), pt, "sp_box_nil()", plv, b);
    else {
      buf_printf(b, "lv_%s = ", rename_local(pnj));
      emit_block_param_nil(c, pt, b);
      buf_puts(b, ";\n");
    }
  }
  emit_indent(b, indent + 1); buf_puts(b, "}\n");
}

/* Save the entry hash alongside the synthetic key binding. Use the
   local's actual storage, including a capture cell for a lifted block. */
static void emit_transform_entry(Compiler *c, int block, const char *table, int boxed, int index, Buf *b, int indent) {
  int hash = nt_ref(c->nt, block, "tf_entry");
  if (hash < 0) return;
  emit_indent(b, indent);
  emit_local_ref(c, hash, nt_str(c->nt, hash, "name"), b);
  int poly = repr_as_ty(c, hash) == TY_POLY;
  buf_puts(b, poly ? " = sp_box_int(" : " = ");
  if (boxed) buf_printf(b, "(_cur%d.hashes ? _cur%d.hashes->data[_t%d] : 0)", index, index, index);
  else buf_printf(b, "%s->hs[%s->order[_t%d]]", table, table, index);
  buf_puts(b, poly ? ");\n" : ";\n");
}

/* `each { |k, v| }` (each_pair) over the boxed receiver _t<ta>, at index
   _t<ti>: a builtin Hash binds its entry's key and value straight from the
   snapshot, the values sp_poly_each_elem would put in a
   [k, v] Array for emit_poly_auto_splat to take apart again -- an Array per
   entry, which a MessagePack packer paid on every map it wrote. Any other
   receiver takes that path. _t<th> is whether the receiver is a builtin
   Hash, read once before the loop so the other receivers' walk tests only
   it. Parameters past the second bind nil, as a splat of the pair does. */
static void emit_poly_hash_pair_or_splat(Compiler *c, int block, int ta, int ti, int th, int tk, int half, Buf *b, int indent) {
  Scope *bs = comp_scope_of(c, block);
  int npp = 0; while (block_param_name(c, block, npp)) npp++;
  /* (each_key / each_value, half 0 / 1: the one parameter takes that half of the entry, or a non-pair element itself) */
  if (half >= 0) npp = 1;
  int tv = ++g_tmp;
  emit_indent(b, indent + 1);
  buf_printf(b, "if (_t%d) {\n", th);
  emit_indent(b, indent + 2);
  buf_printf(b, "sp_RbVal _t%d;\n", tv);
  emit_indent(b, indent + 2);
  buf_printf(b, "_t%d = _keys%d->data[_t%d];"
                " if (!sp_hash_snapshot_value(_t%d, &_cur%d, _t%d, &_t%d)) continue;\n",
             tk, ti, ti, ta, ti, tk, tv);
  for (int pj = 0; pj < npp; pj++) {
    const char *pnj = block_param_name(c, block, pj);
    if (!pnj) break;
    LocalVar *plv = bs ? scope_local(bs, pnj) : NULL;
    TyKind pt = plv ? plv->type : TY_POLY;
    emit_indent(b, indent + 2);
    if (pj < 2) {
      char src[32]; snprintf(src, sizeof src, "_t%d", (half >= 0 ? half : pj) == 0 ? tk : tv);
      emit_block_param_from_boxed(c, rename_local(pnj), pt, src, plv, b);
    }
    else {
      buf_printf(b, "lv_%s = ", rename_local(pnj));
      emit_block_param_nil(c, pt, b);
      buf_puts(b, ";\n");
    }
  }
  emit_indent(b, indent + 1); buf_puts(b, "}\n");
  emit_indent(b, indent + 1); buf_puts(b, "else {\n");
  int telem = ++g_tmp;
  emit_indent(b, indent + 2);
  buf_printf(b, "sp_RbVal _t%d = sp_poly_each_elem(_t%d, _t%d);\n", telem, ta, ti);
  if (half >= 0) {
    const char *p0 = block_param_name(c, block, 0);
    LocalVar *plv = bs && p0 ? scope_local(bs, p0) : NULL;
    TyKind pt = plv && plv->type != TY_UNKNOWN ? plv->type : TY_POLY;
    emit_indent(b, indent + 2);
    buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && SP_IS_BUILTIN_ARRAY(_t%d.cls_id)) _t%d = sp_poly_arr_get(_t%d, %d);\n",
               telem, telem, telem, telem, half);
    if (plv) {
      char src[32]; snprintf(src, sizeof src, "_t%d", telem);
      emit_indent(b, indent + 2);
      emit_block_param_from_boxed(c, rename_local(p0), pt, src, plv, b);
    }
  }
  else emit_poly_auto_splat(c, block, telem, b, indent + 1);
  emit_indent(b, indent + 1); buf_puts(b, "}\n");
}

/* the outer slot's own C type: an Integer / Float slot holding its nil
   beside the value is saved as its sp_oint */
static int emit_shadow_save(Compiler *c, const LocalVar *lv, const char *name, Buf *b, int indent) {
  int ts = ++g_tmp; Buf ot; memset(&ot, 0, sizeof ot); emit_slot_ctype(c, lv, &ot);
  emit_indent(b, indent); buf_printf(b, "%s _t%d = lv_%s;\n", ot.p ? ot.p : "sp_RbVal", ts, name); free(ot.p);
  return ts;
}

static int emit_iteration_stmt_body(Compiler *c, int id, Buf *b, int indent);
/* A `&.` iterator in statement or tail position (`v&.upto(3) { }`,
   `v&.times { }`) whose nil guard is pending (sn_guard_pending): the loop
   emitters never look at the operator, so they walked the nil -- upto and
   step counted up from the Integer sentinel, times raised TypeError. Read the
   receiver once into a temp, and emit the loop over it inside an `if` that
   skips a nil, re-entering with g_sn_skip set so the guard is not asked
   again. Answers what the inner emission answers; when it declines, nothing
   is written. */
static int emit_iteration_stmt_sn(Compiler *c, int id, Buf *b, int indent) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || g_argov.n >= MAX_ARG_OVERRIDE) return -1;
  Repr rr = repr_of(c, recv);
  TyKind rt = rr.as_ty;
  int boxed = rr.kind == RK_BOXED;
  int t = ++g_tmp;
  Buf gb = {0}, rb = {0};
  /* an Integer / Float receiver is held as its oint, the nil the guard tests;
     what its emission hoists is kept apart, and dropped with the rest when
     the call is no loop (it ran the receiver a second time ahead of the
     statement that runs it) */
  Buf rpre; memset(&rpre, 0, sizeof rpre);
  Buf *sv_pre = g_pre;
  /* (what the guarded form put ahead of the statement goes
     with a declined guard too) */
  size_t pre0_mark = sv_pre ? sv_pre->len : 0;
  g_pre = &rpre;
  if (boxed) emit_boxed(c, recv, &rb); else if (oint_kind(rt)) emit_oint_expr(c, recv, rt, &rb); else emit_expr(c, recv, &rb);
  g_pre = sv_pre;
  emit_indent(&gb, indent);
  buf_puts(&gb, "{ ");
  if (boxed) buf_puts(&gb, "sp_RbVal"); else emit_res_ctype(c, rt, oint_kind(rt), &gb);
  buf_printf(&gb, " _sn%d = %s;", t, rb.p ? rb.p : "0");
  free(rb.p);
  if (boxed) buf_printf(&gb, " SP_GC_ROOT_RBVAL(_sn%d);", t);
  else if (needs_root(rt)) buf_printf(&gb, " SP_GC_ROOT(_sn%d);", t);
  if (boxed) buf_printf(&gb, " if (_sn%d.tag != SP_TAG_NIL) {\n", t);
  else if (oint_kind(rt)) buf_printf(&gb, " if (!_sn%d.nil) {\n", t);   /* an Integer / Float receiver is held as its oint */
  else buf_printf(&gb, " if (_sn%d != NULL) {\n", t);
  int slot = oint_kind(rt) && !boxed ? view_bind(recv, "_sn%d.v", t) : view_bind(recv, "_sn%d", t);
  int sv = g_cg.arm.sn_skip; g_cg.arm.sn_skip = id;
  Buf ip = {0}, ib = {0};
  g_pre = &ip;
  int ok = emit_ivar_nil_guarded(c, id, &ib, indent + 1, emit_iteration_stmt_body);
  g_pre = sv_pre;
  g_cg.arm.sn_skip = sv;
  view_unbind(slot);
  buf_puts(&gb, ip.p ? ip.p : "");
  buf_puts(&gb, ib.p ? ib.p : "");
  free(ip.p); free(ib.p);
  emit_indent(&gb, indent);
  buf_puts(&gb, "} }\n");
  if (ok && rpre.p) buf_puts(g_pre ? g_pre : b, rpre.p);
  if (ok) buf_puts(b, gb.p ? gb.p : "");
  else if (sv_pre && g_pre == sv_pre && sv_pre->len > pre0_mark) {
    sv_pre->len = pre0_mark;
    sv_pre->p[pre0_mark] = '\0';
  }
  free(gb.p); free(rpre.p);
  return ok;
}

int emit_iteration_stmt(Compiler *c, int id, Buf *b, int indent) {
  /* a reopened builtin's method of the name runs, through its proc form
     when it yields, as in CRuby: the builtin's loop is no answer for it */
  { CallPlan pl = cplan_user(c, id);
    if (pl.mi >= 0 && (pl.via == UC_REOPEN || cplan_plan_root_switch(c, &pl, pl.owner_ci))) return 0; }
  if (sn_guard_pending(c, id)) {
    /* a count the row refuses raises where the receiver is not nil: the call
       is left to the `&.` guard, whose non-nil arm carries the arity guard */
    if (builtin_arity_violation(c, id, 1)) return 0;
    int r = emit_iteration_stmt_sn(c, id, b, indent);
    if (r >= 0) return r;
  }
  /* an Integer block loop keeps its arrays' headers as a while does */
  void *hc = hc_iter_begin(c, id, &b);
  int sv_fwd = g_fwd_splice_body;
  int r = emit_ivar_nil_guarded(c, id, b, indent, emit_iteration_stmt_body);
  g_fwd_splice_body = sv_fwd;
  hc_iter_end(hc, &b, indent, r);
  return r;
}
/* Block parameter pj of an each_slice / each_cons row: element pj of the
   row that starts at `_t<ti>` of the array `_t<ta>` (of kind k and type rt)
   and is `_t<tn>` long (`lit` when the size is written out, else 0). A
   parameter past the row is nil, where it read the next row's element; the
   array's end is a missed read, nil already. An element of a boxed row
   into a scalar parameter that is an oint keeps its nil: under
   --int-overflow=promote the row is boxed while the parameter is not, and
   the plain assignment did not build. */
/* The element at pj of a row of rt (_t<ta> from _t<ti>) as parameter slot
   lv of type pt takes it, into `out` */
static void row_param_value(Compiler *c, LocalVar *lv, TyKind pt, const char *k, TyKind rt, int ta, int ti,
                            int pj, Buf *out) {
  char get[200];
  if (rt == TY_POLY_ARRAY && (ty_is_int_or_float(pt)))
    snprintf(get, sizeof get, "%s(sp_PolyArray_get(_t%d, _t%d + %d))",
             slot_is_oint(lv) ? oint_unbox(pt) : pt == TY_INT ? "sp_poly_to_i" : "sp_poly_to_f", ta, ti, pj);
  /* an Integer / Float row read with its nil (a short final slice, a nil
     element) into an oint slot or a box */
  else if ((ty_is_num_array(rt)) && (pt == TY_POLY || (oint_kind(pt) && slot_is_oint(lv))))
    snprintf(get, sizeof get, "sp_%sArray_oget(_t%d, _t%d + %d)", k, ta, ti, pj);
  else typed_elem_getf(get, sizeof get, rt, k, "_t%d, _t%d + %d", ta, ti, pj);
  /* A typed row can feed a boxed parameter. Keep missed reads nil when
     boxing the element, including the short final slice. */
  if (pt == TY_POLY && (ty_is_num_array(rt)))
    buf_printf(out, "%s(%s)", oint_box(ty_array_elem(rt)), get);
  else if (pt == TY_POLY && rt != TY_POLY_ARRAY)
    emit_boxed_text(c, ty_array_elem(rt), get, out);
  else buf_puts(out, get);
}
static void emit_row_param_bind(Compiler *c, int block, int pj, const char *k, TyKind rt,
                                int ta, int ti, int tn, long long lit, int indent, Buf *b) {
  const char *pn = block_param_name(c, block, pj);
  if (!pn) return;
  const char *rpn = rename_local(pn);
  Scope *sc = comp_scope_of(c, block);
  LocalVar *lv = sc ? scope_local(sc, pn) : NULL;
  if (!lv && sc) lv = scope_local(sc, rpn);
  TyKind pt = lv ? lv->type : TY_UNKNOWN;
  Buf val; memset(&val, 0, sizeof val);
  /* (one representation: a String element into the parameter's face) */
  if (k && sp_streq(k, "Str") && (ty_is_string(pt))) {
    int dh = repr_of_slot(c, lv).handle;
    buf_printf(&val, "%ssp_StrArray_get_e(_t%d, _t%d + %d)%s", str_handle_face_open(dh), ta, ti, pj, str_handle_face_close(dh));
  }
  else
  row_param_value(c, lv, pt, k, rt, ta, ti, pj, &val);
  const char *value = val.p ? val.p : "0";
  const char *nil = pt == TY_UNKNOWN ? NULL : (oint_kind(pt) && lv && slot_is_oint(lv)) ? oint_nil(pt)
                  : nil_value(pt) ? nil_value(pt) : default_value_from_compiler(c, pt);
  emit_indent(b, indent);
  if (pj == 0 || pj < lit || !nil) buf_printf(b, "lv_%s = %s;\n", rpn, value);
  else buf_printf(b, "lv_%s = %d < _t%d ? %s : %s;\n", rpn, pj, tn, value, nil);
  free(val.p);
}
/* The optional parameters of `block` (`|a, b = 0|`), their nodes in *opts */
static int row_block_optionals(const NodeTable *nt, int block, const int **opts) {
  int bpn = nt_ref(nt, block, "parameters");
  int ppn = bpn >= 0 ? nt_ref(nt, bpn, "parameters") : -1;
  int on = 0;
  *opts = ppn >= 0 ? nt_arr(nt, ppn, "optionals", &on) : NULL;
  return *opts ? on : 0;
}
/* A row's optional parameters, after the np required ones: a block with one
   destructures each row as one with two required does, and an optional past
   the row (_t<tn> long, and the array's end) takes its default, as CRuby
   binds `|a, b = 0|` to a row of one. */
static void emit_row_optional_binds(Compiler *c, int block, int np, const char *k, TyKind rt, int ta, int ti,
                                    int tn, int indent, Buf *b) {
  const NodeTable *nt = c->nt;
  const int *opts = NULL;
  int on = row_block_optionals(nt, block, &opts);
  Scope *sc = comp_scope_of(c, block);
  for (int j = 0; j < on; j++) {
    const char *pn = nt_str(nt, opts[j], "name");
    if (!pn) continue;
    const char *rpn = rename_local(pn);
    LocalVar *lv = sc ? scope_local(sc, rpn) : NULL;
    TyKind pt = lv ? lv->type : TY_POLY;
    int pj = np + j;
    Buf val; memset(&val, 0, sizeof val);
    row_param_value(c, lv, pt, k, rt, ta, ti, pj, &val);
    Buf dv; memset(&dv, 0, sizeof dv);
    int dn = nt_ref(nt, opts[j], "value");
    if (dn < 0) buf_puts(&dv, pt == TY_POLY ? "sp_box_nil()" : default_value_from_compiler(c, pt));
    else if (pt == TY_POLY) emit_boxed(c, dn, &dv);
    else emit_expr(c, dn, &dv);
    emit_indent(b, indent);
    buf_printf(b, "lv_%s = (%d < _t%d && _t%d + %d < sp_%sArray_length(_t%d)) ? %s : %s;\n", rpn, pj, tn, ti, pj,
               k, ta, val.p ? val.p : "0", dv.p ? dv.p : "0");
    free(val.p); free(dv.p);
  }
}

/* A String receiver that builds a String (`s.b`, a method's result) beside
   an argument that allocates too (a separator or pattern built the same
   way): held and rooted first, its text in rb replaced by the temp's, as
   the expression arms hold it (operand_allocates_beside). The block forms
   below splice the receiver into one call with the argument, and C
   evaluates them in no set order: the one built first was nobody's while
   the other allocated. */
static void iter_hold_built_str_recv(Compiler *c, int recv, const int *argv, int argc, Buf *rb, Buf *b, int indent) {
  if (!operand_may_allocate(c, recv)) return;
  int beside = 0;
  for (int ai = 0; ai < argc && !beside; ai++) beside = operand_allocates_beside(c, argv[ai]);
  if (!beside) return;
  int th = ++g_tmp;
  emit_indent(b, indent);
  buf_printf(b, "const char *_t%d = %s; SP_GC_ROOT(_t%d);\n", th, rb->p ? rb->p : "", th);
  free(rb->p); memset(rb, 0, sizeof *rb);
  buf_printf(rb, "_t%d", th);
}

/* emit_iteration_stmt_body's tap, Array#each_slice, and String#split / scan
   with a block (answers 1 emitted, 0 declined, -1 to go on) */
/* a begin with an ensure clause (nt_walk_preorder: stops at the first) */
static NtWalkAction tap_ensure_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth; (void)ud;
  return nt_kind(nt, id) == NK_BeginNode && nt_ref(nt, id, "ensure_clause") >= 0 ? NT_WALK_STOP : NT_WALK_CONTINUE;
}
static int iter_tap_slice_string_arms(Compiler *c, int id, Buf *b, int indent, const NodeTable *nt, int block, const char *name, int recv, int body, const char *p0_orig, const char *p0, TyKind rt) {
  uint8_t op = iter_op_of(name);
  /* recv.tap { |p| body } -- run block for side effects, preserve outer var */
  /* a tap the program writes, its class's own or one every object answers,
     is called (the expression path), and one closed to the call raises
     there */
  if (op == ITER_OP_TAP && recv >= 0) {
    const CallPlan tp = cplan_user(c, id);
    if ((tp.mi >= 0 && tp.via != UC_POLY) || cplan_root_closed(c, id, NULL) >= 0) return -1;   /* (a boxed receiver's dispatch keeps its statement form) */
    TyKind et = repr_of(c, recv).as_ty;
    /* a receiver of no type -- a call proven to raise NoMethodError -- is
       the raise's sp_RbVal; `void _t` did not compile (#6213). A receiver
       with no value (nil, or void: a method answering nothing usable, or
       one that always raises) may be a void C call: it is run as a
       statement, and the block gets nil. */
    /* (so has a call of a method with no value, `throw` or `exit` at its
       end: its text is a void C call, call_answers_no_value) */
    int no_value = ty_is_nil_or_void(et) || call_answers_no_value(c, recv) || boxed_dispatch_no_value(c, recv) ||
                   paren_tail_answers_no_value(c, recv);
    if (et == TY_UNKNOWN || no_value) et = TY_POLY;
    Scope *tsc = p0_orig ? comp_scope_of(c, block) : NULL;
    LocalVar *tlv0 = (tsc && p0_orig) ? scope_local(tsc, p0_orig) : NULL;
    TyKind tsaved0 = tlv0 ? tlv0->type : TY_UNKNOWN;
    Repr tlvr_t = tlv0 ? repr_of_slot(c, tlv0) : (Repr){0};
    int et_h = (et == TY_STRING);
    int use_shadow_t = tlv0 && (tlvr_t.as_ty != et || tlvr_t.handle != et_h) && et != TY_UNKNOWN;
    int tr = ++g_tmp;
    /* a receiver that can be nil is held as its oint, the parameter's nil
       (emit_tap_then_expr) */
    int ro = oint_kind(et) && repr_opt_producer(c, recv);
    Buf rb; memset(&rb, 0, sizeof rb);
    if (no_value) {
      emit_expr(c, recv, &rb);
      emit_indent(b, indent);
      buf_printf(b, "%s;\n", rb.p ? rb.p : ""); free(rb.p);
      memset(&rb, 0, sizeof rb);
      buf_puts(&rb, "sp_box_nil()");
    }
    else if (et_h) emit_strbuf_handle_of(c, recv, &rb);
    else if (ro) emit_oint_expr(c, recv, et, &rb); else emit_expr(c, recv, &rb);
    emit_indent(b, indent);
    if (ro) buf_puts(b, oint_ctype(et)); else emit_repr_ctype(c, repr_rendered(c, et, et_h), b);
    buf_printf(b, " _t%d = %s;\n", tr, rb.p ? rb.p : ""); free(rb.p);
    if (et_h) { emit_indent(b, indent); emit_gc_root_tmp_h(c, et, et_h, tr, b); buf_puts(b, "\n"); }
    /* An OBJECT-receiver tap whose param widened to poly (it escaped through
       yield(_1) / a store) cannot be shadowed with a concrete object slot;
       box the receiver into the poly param instead (#3140). An array/hash
       receiver keeps its shadow path -- boxing would strip its methods and
       break `nums.tap { |a| a.sort! }`. */
    int tap_escapes = tlv0 && tsaved0 == TY_POLY && ty_is_object(et);
    /* A boxed receiver over a SCALAR param: keep the param typed and unbox
       the value into it (raising past the word, as the other typed sinks
       do) rather than shadowing it as boxed -- the body was inferred against
       the scalar, and the shadow's retype does not reach the cached node
       types, so `v.negative?` read an sp_int out of an sp_RbVal and the C did
       not build. Under --int-overflow=promote every Integer local is boxed
       while a block param is not, which is where the shape lives (#4730).
       The expression-form emitter (emit_tap_then_expr) does the same. */
    const char *tap_unbox = NULL;
    /* a parameter slot holding its nil unboxes with it */
    if (use_shadow_t && et == TY_POLY && tsaved0 == TY_INT) tap_unbox = slot_is_oint(tlv0) ? "sp_unbox_oint" : "sp_poly_to_i";
    else if (use_shadow_t && et == TY_POLY && tsaved0 == TY_FLOAT) tap_unbox = slot_is_oint(tlv0) ? "sp_unbox_ofloat" : "sp_poly_to_f";
    if (tap_unbox) use_shadow_t = 0;
    /* tap runs the block once, not in a loop, so a `next` in it has no C loop
       to continue out of: give it one (#3978). */
    /* (so does an ensure, whose deferred `next` and `break` the body's loop
       context spells as the C continue and break) */
    int tap_next = vp_first_jump(nt, body, VJ_NEXT) >= 0 || nt_walk_preorder(nt, body, tap_ensure_cb, NULL);
    const char *sv_tap_nx = g_cg.loop.next_var;
    if (tap_next) g_cg.loop.next_var = NULL;
    if (use_shadow_t && !tap_escapes) {
      emit_indent(b, indent); buf_puts(b, tap_next ? "do {\n" : "{\n");
      emit_indent(b, indent + 1); emit_repr_ctype(c, repr_rendered(c, et, et_h), b);
      if (ro) buf_printf(b, " lv_%s = %s(_t%d);\n", p0, oint_arg(et), tr);
      else buf_printf(b, " lv_%s = _t%d;\n", p0, tr);
      emit_iteration_arm_body(c, block, et, b, indent + 1);
      emit_indent(b, indent); buf_puts(b, tap_next ? "} while (0);\n" : "}\n");
    }
    else {
      if (p0) {
        emit_indent(b, indent);
        /* the param's declared slot may be wider than the receiver -- a `_1`
           that escapes through `yield(_1)` widens to poly, so box the object
           into it rather than assigning the raw pointer (#3140) */
        TyKind ptt = tlv0 ? tlv0->type : et;
        if (ptt == TY_POLY && ty_is_object(et)) {
          char src[32]; snprintf(src, sizeof src, "_t%d", tr);
          buf_printf(b, "lv_%s = ", p0);
          emit_boxed_text(c, et, src, b);
          buf_puts(b, ";\n");
        }
        else if (tap_unbox) {
          buf_printf(b, "lv_%s = %s(_t%d);\n", p0, tap_unbox, tr);
        }
        else if (ro && !slot_is_oint(tlv0)) buf_printf(b, "lv_%s = %s(_t%d);\n", p0, oint_arg(et), tr);
        else if (!ro && oint_kind(et) && slot_is_oint(tlv0)) buf_printf(b, "lv_%s = %s(_t%d);\n", p0, oint_of(et), tr);
        else {
          buf_printf(b, "lv_%s = _t%d;\n", p0, tr);
        }
      }
      if (tap_next) { emit_indent(b, indent); buf_puts(b, "do {\n"); }
      emit_loop_body(c, body, b, indent + (tap_next ? 1 : 0));
      if (tap_next) { emit_indent(b, indent); buf_puts(b, "} while (0);\n"); }
    }
    g_cg.loop.next_var = sv_tap_nx;
    return 1;
  }

  /* array.each_slice(n) { |p| body } -- yield subarrays of size n. Rooted
     hoist, as each_cons above. */
  if (op == ITER_OP_EACH_SLICE && ty_is_array(rt)) {
    int args = nt_ref(nt, id, "arguments");
    int es_argc = 0; const int *es_argv = args >= 0 ? nt_arr(nt, args, "arguments", &es_argc) : NULL;
    if (es_argc != 1) return 0;
    const char *k = (rt == TY_POLY_ARRAY) ? "Poly" : array_kind(rt);
    if (!k) return 0;
    int np_es = 0; while (block_param_name(c, block, np_es)) np_es++;
    const int *es_opts = NULL;
    int nopt_es = row_block_optionals(nt, block, &es_opts);
    Scope *csc = p0 ? comp_scope_of(c, block) : NULL;
    /* (looked up by the block's own name: p0 is renamed where the method
       holding the loop is inlined, `_y48___fwd_..`, and with no local found
       the slice was stored raw into a boxed slot) */
    const char *es_p0_orig = p0 ? block_param_name(c, block, 0) : NULL;
    LocalVar *clv0 = (csc && es_p0_orig) ? scope_local(csc, es_p0_orig) : NULL;
    int use_shadow_es = np_es == 1 && clv0 && clv0->type != rt && rt != TY_UNKNOWN;
    int ta = ++g_tmp, ts = ++g_tmp, ti = ++g_tmp;
    Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, recv, &rb);
    emit_indent(b, indent); emit_ctype(c, rt, b);
    buf_printf(b, " _t%d = %s; ", ta, rb.p ? rb.p : ""); free(rb.p);
    emit_gc_root_tmp(c, rt, ta, b); buf_puts(b, "\n");
    emit_indent(b, indent); buf_printf(b, "sp_int _t%d = ", ts);
    emit_int_expr(c, es_argv[0], b); buf_puts(b, ";\n");
    /* a size of 0 stepped the loop by nothing, forever */
    emit_indent(b, indent);
    buf_printf(b, "if (_t%d <= 0) sp_raise_cls(\"ArgumentError\", \"invalid slice size\");\n", ts);
    emit_indent(b, indent);
    buf_printf(b, "for (sp_int _t%d = 0; _t%d < sp_%sArray_length(_t%d); _t%d += _t%d) {\n",
               ti, ti, k, ta, ti, ts);
    int bodyIndent = indent + 1;
    if (np_es > 1 || (np_es == 1 && nopt_es > 0)) {
      /* multi-param: destructure slice elements into individual params */
      long long lit = nt_kind(nt, es_argv[0]) == NK_IntegerNode ? nt_int(nt, es_argv[0], "value", 0) : 0;
      for (int pj = 0; pj < np_es; pj++)
        emit_row_param_bind(c, block, pj, k, rt, ta, ti, ts, lit, bodyIndent, b);
      emit_row_optional_binds(c, block, np_es, k, rt, ta, ti, ts, bodyIndent, b);
      emit_loop_body(c, body, b, bodyIndent);
    }
    else if (use_shadow_es) {
      emit_indent(b, bodyIndent); buf_puts(b, "{\n"); bodyIndent++;
      emit_indent(b, bodyIndent); emit_ctype(c, rt, b);
      buf_printf(b, " lv_%s = sp_%sArray_slice(_t%d, _t%d, _t%d);\n", p0, k, ta, ti, ts);
      /* the window is a new Array only this slot holds, and the loop's
         poll (sp_sig_poll_raise) can run a collection before the body
         reads it */
      { char vn[300]; snprintf(vn, sizeof vn, "lv_%s", p0);
        emit_indent(b, bodyIndent); emit_gc_root_var(c, rt, vn, b); buf_puts(b, "\n"); }
      emit_iteration_arm_body(c, block, rt, b, bodyIndent);
      bodyIndent--;
      emit_indent(b, bodyIndent); buf_puts(b, "}\n");
    }
    else {
      if (p0) { emit_indent(b, bodyIndent); buf_printf(b, "lv_%s = sp_%sArray_slice(_t%d, _t%d, _t%d);\n", p0, k, ta, ti, ts); }
      emit_loop_body(c, body, b, bodyIndent);
    }
    emit_indent(b, indent); buf_puts(b, "}\n");
    return 1;
  }

  /* str.split(sep) { |piece| body } -- iterate over the substrings; the call
     yields each piece and evaluates to the receiver (handled in statement
     position, where the value is discarded). */
  if (op == ITER_OP_SPLIT && rt == TY_STRING) {
    int args = nt_ref(nt, id, "arguments");
    int sp_argc = 0; const int *sp_argv = args >= 0 ? nt_arr(nt, args, "arguments", &sp_argc) : NULL;
    if (sp_argc > 2) return 0;
    Scope *csc = p0_orig ? comp_scope_of(c, block) : NULL;
    LocalVar *slot = csc ? scope_local(csc, p0_orig) : NULL;
    int use_shadow_sp = slot && slot->type != TY_STRING && slot->type != TY_POLY;
    int tm = ++g_tmp, ti = ++g_tmp;
    Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, recv, &rb);
    iter_hold_built_str_recv(c, recv, sp_argv, sp_argc, &rb, b, indent);
    /* (a block that reads or sets `$~` meets the match of each field's search) */
    int rx = sp_argc > 0 && (re_lit_index(c, sp_argv[0]) >= 0 || repr_as_ty(c, sp_argv[0]) == TY_REGEX);
    int turns = rx && g_cgp.reads_match_regs && (subtree_reads_match_globals(c, body) || block_may_set_match(c, block));
    int ts = 0, tp = 0, tk = 0, tl = 0;
    if (turns) {
      /* (a limit that changes the String in a local runs ahead of the copy of it) */
      const char *rv = nt_kind(nt, recv) == NK_LocalVariableReadNode ? nt_str(nt, recv, "name") : NULL;
      if (rv && sp_argc == 2 && nt_kind(nt, sp_argv[1]) != NK_IntegerNode && !subtree_writes_var(c, sp_argv[1], rv, VW_LOCAL) &&
          re_lit_index(c, sp_argv[0]) >= 0) {
        tl = ++g_tmp;
        Buf lb = {0, 0, 0};
        emit_int_expr(c, sp_argv[1], &lb);
        emit_indent(b, indent);
        buf_printf(b, "sp_int _t%d = %s;\n", tl, lb.p ? lb.p : "0");
        free(lb.p);
      }
      ts = ++g_tmp; tp = ++g_tmp; tk = ++g_tmp;
      emit_indent(b, indent);
      emit_root_cstrf(b, ts, "\n", "sp_str_frozen_snapshot(%s)", rb.p ? rb.p : "");   /* (one copy for the MatchData of each field) */
      emit_indent(b, indent);
      int reli = re_lit_index(c, sp_argv[0]);
      buf_printf(b, "mrb_regexp_pattern *_t%d = ", tp);
      if (reli >= 0) buf_puts(b, re_pat_name(reli)); else emit_expr(c, sp_argv[0], b);
      buf_printf(b, "; sp_IntArray *_t%d = sp_IntArray_new(); SP_GC_ROOT(_t%d);\n", tk, tk);
    }
    emit_indent(b, indent);
    buf_printf(b, "sp_StrArray *_t%d = ", tm);
    if (turns) {
      buf_printf(b, "sp_re_split_marked(_t%d, _t%d, ", tp, ts);
      if (tl) buf_printf(b, "_t%d", tl);
      else if (sp_argc == 2) emit_int_expr(c, sp_argv[1], b);
      else buf_puts(b, "0");
      buf_printf(b, ", _t%d);\n", tk);
    }
    else if (sp_argc == 0) buf_printf(b, "sp_str_split_ws(%s);\n", rb.p ? rb.p : "");
    else if (sp_argc == 1) {
      NodeKind ak = nt_kind(nt, sp_argv[0]);
      int ws = (ak == NK_NilNode) ||
               (ak == NK_StringNode && nt_str(nt, sp_argv[0], "content") &&
                sp_streq(nt_str(nt, sp_argv[0], "content"), " ") && nt_str_len(nt, sp_argv[0], "content") == 1);
      int reli = re_lit_index(c, sp_argv[0]);
      if (ws) buf_printf(b, "sp_str_split_ws(%s);\n", rb.p ? rb.p : "");
      /* a Regexp separator splits with the engine, the way the expression
         arm does; it is the one class the pattern slot must not word as a
         wrong argument */
      else if (reli >= 0) buf_printf(b, "sp_re_split(%s, %s);\n", re_pat_name(reli), rb.p ? rb.p : "");
      else if (repr_as_ty(c, sp_argv[0]) == TY_REGEX) {
        buf_puts(b, "sp_re_split("); emit_expr(c, sp_argv[0], b);
        buf_printf(b, ", %s);\n", rb.p ? rb.p : "");
      }
      /* (a boxed one may hold a Regexp) */
      else if (emit_str_split_boxed(c, id, recv, sp_argc, sp_argv, rb.p ? rb.p : "", b)) buf_puts(b, ";\n");
      else {
        buf_printf(b, "sp_str_split_drop_trailing(%s, ", rb.p ? rb.p : ""); emit_str_pattern_expr(c, sp_argv[0], b); buf_puts(b, ");\n");
      }
    }
    else {
      int reli = re_lit_index(c, sp_argv[0]);
      if (reli >= 0) buf_printf(b, "sp_re_split_limit(%s, %s, ", re_pat_name(reli), rb.p ? rb.p : "");
      else if (repr_as_ty(c, sp_argv[0]) == TY_REGEX) {
        buf_puts(b, "sp_re_split_limit("); emit_expr(c, sp_argv[0], b);
        buf_printf(b, ", %s, ", rb.p ? rb.p : "");
      }
      else {
        if (!emit_str_split_boxed(c, id, recv, sp_argc, sp_argv, rb.p ? rb.p : "", b))
          emit_str_split_limit(c, rb.p ? rb.p : "", sp_argv[0], sp_argv[1], b);
        buf_puts(b, ";\n");
      }
      if (reli >= 0 || repr_as_ty(c, sp_argv[0]) == TY_REGEX) { emit_int_expr(c, sp_argv[1], b); buf_puts(b, ");\n"); }
    }
    free(rb.p);
    emit_indent(b, indent); buf_printf(b, "SP_GC_ROOT(_t%d);\n", tm);
    emit_indent(b, indent);
    buf_printf(b, "for (sp_int _t%d = 0; _t%d < sp_StrArray_length(_t%d)", ti, ti, tm);
    if (turns) buf_printf(b, " || sp_re_split_end(_t%d, _t%d, _t%d)", tp, ts, tk);
    buf_printf(b, "; _t%d++) {\n", ti);
    int spIndent = indent + 1;
    if (turns) { emit_indent(b, spIndent); buf_printf(b, "sp_re_split_turn(_t%d, _t%d, _t%d, _t%d);\n", tp, ts, tk, ti); }
    if (use_shadow_sp) {
      /* (the element is the handle the Array keeps, so a change through the
         parameter shows in the Array, and so is the parameter that holds
         it, its body inferred over that slot) */
      emit_indent(b, spIndent); buf_puts(b, "{\n"); spIndent++;
      emit_indent(b, spIndent); buf_printf(b, "sp_String *lv_%s = sp_StrArray_get_e(_t%d, _t%d);\n", p0, tm, ti);
      emit_iteration_arm_body(c, block, TY_STRING, b, spIndent);
      spIndent--;
      emit_indent(b, spIndent); buf_puts(b, "}\n");
    }
    else {
      if (p0) {
        char elem[64];
        snprintf(elem, sizeof elem, "sp_StrArray_get_e(_t%d, _t%d)", tm, ti);
        emit_indent(b, spIndent);
        emit_str_elem_param(c, block, p0_orig, p0, elem, b);
        buf_puts(b, "\n");
      }
      emit_loop_body(c, body, b, spIndent);
    }
    emit_indent(b, indent); buf_puts(b, "}\n");
    return 1;
  }

  /* str.scan(pattern) { |m| body } -- iterate over matches. A regexp pattern
     with capture groups yields group rows, not whole matches: that shape
     is handled by the value-form emitter (which binds/destructures the
     rows), so defer to it. */
  if (op == ITER_OP_SCAN && rt == TY_STRING) {
    int sc_argc; const int *sc_argv = nt_call_args(nt, id, &sc_argc);
    if (sc_argc != 1) return 0;
    int sc_re = re_lit_index(c, sc_argv[0]);
    if (sc_re < 0 && repr_as_ty(c, sc_argv[0]) != TY_STRING) return 0;
    if (sc_re >= 0 && an_re_has_captures(re_lit_src(c, sc_argv[0]))) return 0;
    /* a body that reads `$~` or a capture global sees its own turn's match,
       which the value-form emitter walks the subject for (#3601) */
    if (subtree_reads_match_globals(c, body)) return 0;
    TyKind et = TY_STRING;
    Scope *csc = p0 ? comp_scope_of(c, block) : NULL;
    LocalVar *clv0 = (csc && p0) ? scope_local(csc, p0) : NULL;
    /* a parameter that is the shared handle takes each
       match, a fresh String, as a handle of its own (a plain String under
       a String-typed shadow would hand the body a copy) */
    LocalVar *sclv = (csc && p0_orig) ? scope_local(csc, p0_orig) : NULL;
    int sc_handle = sclv && repr_of_slot(c, sclv).handle;
    int use_shadow_sc = clv0 && clv0->type != et && et != TY_UNKNOWN && !sc_handle;
    int tm = ++g_tmp, ti = ++g_tmp;
    /* (one representation: the subject is one String the block can change:
       each turn searches it as it is then, and a turn that changed its
       length or moved its bytes raises, as rb_str_scan does) */
    int live = sc_re >= 0;
    char sc_get[96], sc_get_e[96];
    Buf rb; memset(&rb, 0, sizeof rb);
    if (live) emit_strbuf_handle_of(c, recv, &rb);
    else {
      emit_expr(c, recv, &rb);
      iter_hold_built_str_recv(c, recv, sc_argv, 1, &rb, b, indent);
    }
    emit_indent(b, indent);
    if (live) {
      int th = ++g_tmp;
      emit_root_ptr(b, "sp_String", th, rb.p, "\n");
      emit_indent(b, indent);
      buf_printf(b, "sp_re_scan_it _t%d; sp_re_scan_begin(&_t%d, _t%d);\n", tm, tm, th);
      emit_indent(b, indent);
      emit_root_cstr(b, ti, NULL, "\n");
      emit_indent(b, indent);
      buf_printf(b, "while ((_t%d = sp_re_scan_next(%s, &_t%d)) != NULL) {\n", ti, re_pat_name(sc_re), tm);
      snprintf(sc_get, sizeof sc_get, "_t%d", ti);
      snprintf(sc_get_e, sizeof sc_get_e, "sp_strface_h_bytes(_t%d)", ti);
    }
    else {
    if (sc_re >= 0)
      buf_printf(b, "sp_StrArray *_t%d = sp_re_scan(%s, %s);\n",
                 tm, re_pat_name(sc_re), rb.p ? rb.p : "");
    else {
      buf_printf(b, "sp_StrArray *_t%d = sp_str_scan(%s, ", tm, rb.p ? rb.p : "");
      emit_expr(c, sc_argv[0], b); buf_puts(b, ");\n");
    }
    emit_indent(b, indent); buf_printf(b, "SP_GC_ROOT(_t%d);\n", tm);
    char sc_step[512], sc_end[64] = "";
    emit_scan_rtcheck_open(c, id, recv, b, indent, sc_step, sizeof sc_step);
    emit_indent(b, indent);
    if (block_may_set_match(c, block)) {
      emit_scan_kept_match(++g_tmp, b, sc_end, sizeof sc_end);
      buf_puts(b, "\n"); emit_indent(b, indent);
    }
    buf_printf(b, "for (sp_int _t%d = 0; _t%d < sp_StrArray_length(_t%d)%s; _t%d++%s) {\n",
               ti, ti, tm, sc_end, ti, sc_step);
    snprintf(sc_get_e, sizeof sc_get_e, "sp_StrArray_get_e(_t%d, _t%d)", tm, ti);
    }
    free(rb.p);
    int bodyIndent = indent + 1;
    if (use_shadow_sc) {
      emit_indent(b, bodyIndent); buf_puts(b, "{\n"); bodyIndent++;
      emit_indent(b, bodyIndent); buf_printf(b, "sp_String *lv_%s = %s;\n", p0, sc_get_e);
      emit_iteration_arm_body(c, block, TY_STRING, b, bodyIndent);
      bodyIndent--;
      emit_indent(b, bodyIndent); buf_puts(b, "}\n");
    }
    else {
      if (p0) {
        emit_indent(b, bodyIndent); buf_printf(b, "lv_%s = ", p0);
        /* (a match of the live scan is bytes, an element of the built Array its handle) */
        /* (a boxed parameter of a method body spliced in under a name of its own, which clv0 does not find) */
        if (sclv && repr_of_slot(c, sclv).kind == RK_BOXED) buf_printf(b, "%s%s)", live ? "sp_box_str_new(" : ONE_SA_BOXO, live ? sc_get : sc_get_e);
        else if (live) emit_strbuf_param_bind(c, sclv, TY_STRING, sc_get, b);
        else buf_printf(b, "%s%s%s", str_handle_face_open(sc_handle), sc_get_e, str_handle_face_close(sc_handle));
        buf_puts(b, ";\n");
      }
      /* keyword parameters take their defaults, a **kwrest an empty Hash */
      if (block_keyword_name(c, block, 0) || block_kwrest_name(c, block))
        emit_block_kw_binds(c, block, -1, comp_scope_of(c, block), b, bodyIndent, 0, NULL);
      emit_loop_body(c, body, b, bodyIndent);
    }
    emit_indent(b, indent); buf_puts(b, "}\n");
    return 1;
  }
  return -1;
}

/* emit_iteration_stmt_body's Range#each with and without a block parameter,
   Integer#upto / downto, and String#upto (answers 1 emitted, 0 declined, -1
   to go on) */
static int iter_range_upto_arms(Compiler *c, int id, Buf *b, int indent, const NodeTable *nt, int block, const char *name, int recv, int body, const char *p0_orig, const char *p0, TyKind rt) {
  uint8_t op = iter_op_of(name);
  /* ("a".."e").each { |s| ... } -- a string-endpoint range has no int sp_Range
     representation, so materialize the succ-sequence as a StrArray and loop over
     it. The block param is shadow-typed String for the body. */
  /* `(1..2).each { body }` with no block parameter iterates just the same: the
     emitter required one, so a paramless block fell through to NoMethodError
     (the `throw` idiom under catch is written that way) (#3858). */
  if (op == ITER_OP_EACH && rt == TY_RANGE && !p0 && block >= 0 &&
      nt_kind(nt, block) == NK_BlockNode &&
      !range_float_begin(c, recv)) {
    int t0 = ++g_tmp, ts0 = ++g_tmp, te0 = ++g_tmp, ti0 = ++g_tmp;
    Buf rb0; memset(&rb0, 0, sizeof rb0); emit_expr(c, recv, &rb0);
    emit_indent(b, indent);
    buf_printf(b, "sp_Range _t%d = %s;\n", t0, rb0.p ? rb0.p : "");
    free(rb0.p);
    /* a Range that may be endless walks on past 2**63 - 1, where the
       walk stopped at its sentinel end: the values are not read, so the
       walk goes back to its begin (range_lit_int_end tells the others) */
    int open0 = !range_lit_int_end(c, recv);
    emit_indent(b, indent);
    buf_printf(b, "sp_int _t%d = sp_range_step(_t%d); sp_int _t%d = sp_range_walk_lim(_t%d, _t%d);\n",
               ts0, t0, te0, t0, ts0);
    /* (a beginless Range cannot be enumerated from nil, as with a parameter below) */
    emit_indent(b, indent);
    buf_printf(b, "if (_t%d.nobeg && _t%d > 0) sp_range_nil_begin_raise();\n", t0, ts0);
    int g0 = 0, wl0 = 0;
    char lbl0[32] = "";
    if (open0) { wl0 = ++g_tmp; snprintf(lbl0, sizeof lbl0, "_wl%d", wl0); emit_indent(b, indent); buf_printf(b, "sp_int _t%d;\n", ti0); }
    if (!open0 && range_lit_int_span(c, recv) >= 0) {
      /* one with an Integer begin counts its passes, which a block loop's
         region takes in runs (emit_int_count_walk_head) */
      char cnt[48], from[48];
      snprintf(cnt, sizeof cnt, "sp_range_count(_t%d)", t0); snprintf(from, sizeof from, "sp_range_count_from(_t%d)", t0);
      emit_int_count_walk_head(b, indent, cnt, from, NULL, NULL, NULL, 0);
    }
    else {
      char v[32], f[40], s[32], l[32], ne[48];
      snprintf(v, sizeof v, "_t%d", ti0); snprintf(f, sizeof f, "_t%d.first", t0);
      snprintf(s, sizeof s, "_t%d", ts0); snprintf(l, sizeof l, "_t%d", te0);
      snprintf(ne, sizeof ne, "!sp_range_none(_t%d, _t%d)", t0, ts0);
      emit_indent(b, indent);
      if (open0) g0 = emit_range_walk_head_at(b, indent, v, 0, f, s, l, lbl0, ne);
      else emit_range_walk_head(b, indent, v, 1, f, s, l, ne);
    }
    emit_loop_body(c, body, b, indent + 1);
    emit_indent(b, indent); buf_puts(b, "}\n");
    if (open0) {
      emit_indent(b, indent);
      buf_printf(b, "if (!_g%d && _t%d.noend && _t%d > 0) { _g%d = 1; goto %s; }\n", g0, t0, ts0, g0, lbl0);
    }
    return 1;
  }
  if (op == ITER_OP_EACH && rt == TY_RANGE && p0) {
    if (range_float_begin(c, recv)) {
      emit_indent(b, indent);
      buf_puts(b, "sp_raise_cls(\"TypeError\", \"can't iterate from Float\");\n");
      return 1;
    }
    {
      /* a beginless range cannot be enumerated from nil (#3066) */
      int rn0 = nt_paren_single(c->nt, recv);
      if (rn0 >= 0 && nt_kind(nt, rn0) == NK_RangeNode &&
          nt_ref(nt, rn0, "left") < 0) {
        emit_indent(b, indent);
        buf_puts(b, "sp_raise_cls(\"TypeError\", \"can't iterate from NilClass\");\n");
        return 1;
      }
    }
    int rnode = nt_paren_single(c->nt, recv);
    if (rnode >= 0 && nt_kind(nt, rnode) == NK_RangeNode) {
      int lo = nt_ref(nt, rnode, "left"), hi = nt_ref(nt, rnode, "right");
      if (lo >= 0 && hi >= 0 && repr_as_ty(c, lo) == TY_STRING && repr_as_ty(c, hi) == TY_STRING) {
        int excl = nt_range_excl(nt, rnode);
        int ta = ++g_tmp, ti = ++g_tmp;
        emit_indent(b, indent);
        buf_printf(b, "sp_StrArray *_t%d = sp_StrArray_from_string_range(", ta);
        emit_expr(c, lo, b); buf_puts(b, ", "); emit_expr(c, hi, b); buf_printf(b, ", %d);\n", excl);
        /* Root the materialized array: the loop body can allocate (and trigger
           GC), which would otherwise sweep it out from under sp_StrArray_get. */
        emit_indent(b, indent); buf_printf(b, "SP_GC_ROOT(_t%d);\n", ta);
        Scope *ssc = comp_scope_of(c, block);
        LocalVar *slv = (ssc && p0_orig) ? scope_local(ssc, p0_orig) : NULL;
        int use_shadow = slv && slv->type != TY_STRING;
        emit_indent(b, indent);
        buf_printf(b, "for (sp_int _t%d = 0; _t%d < _t%d->len; _t%d++) {\n", ti, ti, ta, ti);
        if (use_shadow) {
          emit_indent(b, indent + 1);
          buf_printf(b, "sp_String *lv_%s = sp_StrArray_get_e(_t%d, _t%d);\n", p0, ta, ti);
          emit_iteration_arm_body(c, block, TY_STRING, b, indent + 1);
        }
        else {
          emit_indent(b, indent + 1);
          int slh = repr_of_slot(c, slv).handle;
          buf_printf(b, "lv_%s = %ssp_StrArray_get_e(_t%d, _t%d)%s;\n", p0,
                     str_handle_face_open(slh), ta, ti, str_handle_face_close(slh));
          emit_loop_body(c, body, b, indent + 1);
        }
        emit_indent(b, indent); buf_puts(b, "}\n");
        return 1;
      }
    }
    int t = ++g_tmp;
    Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, recv, &rb);
    emit_indent(b, indent);
    buf_printf(b, "sp_Range _t%d = ", t); buf_puts(b, rb.p ? rb.p : ""); buf_puts(b, ";\n");
    free(rb.p);
    /* Under --int-overflow=promote the loop var is widened to poly; drive the
       loop with a fresh sp_int temp and re-box the counter each iteration
       (mirrors emit_for's poly-counter arm). */
    LocalVar *clv = p0_orig ? scope_local(comp_scope_of(c, block), p0_orig) : NULL;
    /* Direction-aware bounds: a descending range (n.downto(m)) walks by its
       negative step, which the plain ascending loop would skip entirely. */
    int ts = ++g_tmp, te = ++g_tmp;
    /* A Range that may be endless (range_lit_int_end) walks on past 2**63 -
       1, where the walk stopped at its sentinel end, the last value an
       exclusive one never reached: a boxed parameter takes the Integers
       past the word as an Integer result there does (the Bignums of
       promote, a RangeError of the default mode), and any other parameter,
       which cannot hold them, raises the RangeError past its last value. */
    int open = !range_lit_int_end(c, recv);
    emit_indent(b, indent);
    buf_printf(b, "sp_int _t%d = sp_range_step(_t%d); sp_int _t%d = sp_range_walk_lim(_t%d, _t%d);\n",
               ts, t, te, t, ts);
    /* a beginless Range held in a variable or built at run time cannot be
       enumerated from nil, as the literal `(..3).each` above refuses; it
       walked up from INTPTR_MIN, whose first value read back as nil */
    emit_indent(b, indent);
    buf_printf(b, "if (_t%d.nobeg && _t%d > 0) sp_range_nil_begin_raise();\n", t, ts);
    /* a param boxed, or holding its nil beside the value: a plain counter
       drives the walk and the param is rebound from it */
    if (clv && (clv->type == TY_POLY || (clv->type == TY_INT && slot_is_oint(clv)))) {
      int tc = ++g_tmp;
      int pbox = open && clv->type == TY_POLY;
      int g = 0, wl = 0, tpv = 0;
      char lbl[32] = "";
      if (open) { emit_indent(b, indent); buf_printf(b, "sp_int _t%d;\n", tc); }
      if (pbox) {
        /* the value past the word, nil until the walk gets there */
        tpv = ++g_tmp; wl = ++g_tmp; snprintf(lbl, sizeof lbl, "_wl%d", wl);
        emit_indent(b, indent); emit_root_rbval(b, tpv, NULL, "\n");
      }
      emit_indent(b, indent);
      { char v[32], f[40], s[32], l[32], ne[48];
        snprintf(v, sizeof v, "_t%d", tc); snprintf(f, sizeof f, "_t%d.first", t);
        snprintf(s, sizeof s, "_t%d", ts); snprintf(l, sizeof l, "_t%d", te);
        snprintf(ne, sizeof ne, "!sp_range_none(_t%d, _t%d)", t, ts);
        if (open) g = emit_range_walk_head_at(b, indent, v, 0, f, s, l, pbox ? lbl : NULL, ne);
        else emit_range_walk_head(b, indent, v, 1, f, s, l, ne); }
      emit_indent(b, indent + 1);
      if (pbox)
        buf_printf(b, "lv_%s = _t%d.tag == SP_TAG_NIL ? sp_box_int(_t%d) : (_t%d = sp_poly_add(_t%d, sp_box_int(_t%d)));\n",
                   p0, tpv, tc, tpv, tpv, ts);
      else
        buf_printf(b, "lv_%s = %s(_t%d);\n", p0, clv->type == TY_POLY ? "sp_box_int" : "sp_oint_of", tc);
      emit_loop_body(c, body, b, indent + 1);
      emit_indent(b, indent); buf_puts(b, "}\n");
      if (pbox) {
        emit_indent(b, indent);
        buf_printf(b, "if (!_g%d && _t%d.noend && _t%d > 0) { if (_t%d.tag == SP_TAG_NIL) _t%d = sp_box_int(INTPTR_MAX); _g%d = 1; goto %s; }\n",
                   g, t, ts, tpv, tpv, g, lbl);
      }
      else if (open) {
        emit_indent(b, indent);
        buf_printf(b, "if (!_g%d && _t%d.noend && _t%d > 0) sp_raise_cls(\"RangeError\", \"integer overflow in Range#each\");\n", g, t, ts);
      }
      return 1;
    }
    /* other arrays read at the counter, in place (hcv_begin): an ascending
       walk from 0 or past it, with an end, counts in [0, last + 1) */
    char rtrip[200];
    snprintf(rtrip, sizeof rtrip, "_t%d > 0 && _t%d.first >= 0 && !_t%d.noend && _t%d < INTPTR_MAX ? _t%d + 1 : INTPTR_MAX",
             ts, t, t, te, te);
    char rbic[300]; snprintf(rbic, sizeof rbic, "lv_%s", p0);
    void *hcv = hcv_begin(c, id, body, block, p0_orig, rbic, rtrip, -1, 0, &b);
    int g = 0;
    int span = open ? -1 : range_lit_int_span(c, recv);
    if (span == 1) {
      /* `(a...b).each`: a step of one up to an end it stops short of, so
         a counter climbs to it with no guard against the word's end, and
         a walk in a block loop's region polls once per run of passes as
         `n.times` does (cp_chunk_loops) */
      int tw = ++g_tmp;
      emit_indent(b, indent);
      buf_printf(b, "for (sp_int _t%d = _t%d.first; _t%d < _t%d.last; _t%d++) {\n", tw, t, tw, t, tw);
      emit_indent(b, indent + 1); buf_printf(b, "lv_%s = _t%d;\n", p0, tw);
    }
    else if (span == 0) {
      /* `(a..b).each`: its end may be the word's last value, which a
         counter past it would overflow, so the walk counts its passes */
      char cnt[48], from[48], f[40], val[200];
      snprintf(cnt, sizeof cnt, "sp_range_count(_t%d)", t); snprintf(from, sizeof from, "sp_range_count_from(_t%d)", t);
      snprintf(f, sizeof f, "_t%d.first", t);
      emit_int_count_walk_head(b, indent, cnt, from, f, "1", val, sizeof val);
      emit_indent(b, indent + 1); buf_printf(b, "lv_%s = %s;\n", p0, val);
    }
    else { Buf v; memset(&v, 0, sizeof v); char f[40], s[32], l[32], ne[48];
      buf_printf(&v, "lv_%s", p0); snprintf(f, sizeof f, "_t%d.first", t);
      snprintf(s, sizeof s, "_t%d", ts); snprintf(l, sizeof l, "_t%d", te);
      snprintf(ne, sizeof ne, "!sp_range_none(_t%d, _t%d)", t, ts);
      g = emit_range_walk_head_at(b, indent, v.p, 0, f, s, l, NULL, ne); free(v.p); }
    emit_loop_body(c, body, b, indent + 1);
    emit_indent(b, indent); buf_puts(b, "}\n");
    if (open) {
      emit_indent(b, indent);
      buf_printf(b, "if (!_g%d && _t%d.noend && _t%d > 0) sp_raise_cls(\"RangeError\", \"integer overflow in Range#each\");\n", g, t, ts);
    }
    hcv_end(c, hcv, indent);
    return 1;
  }

  /* n.upto(m) / n.downto(m) { [|i|] ... } -- a fresh temp drives the loop and
     the block param (if any) is rebound from it each iteration, like n.times.
     A blockless-param form (`1.upto(5) { body }`) must still run the body.
     A receiver typed Bignum (an Integer the program also gives one past the
     word, `pass(3)` beside `pass(2**64)`) counts in the same sp_int counter:
     sp_bigint_walk_recv takes its value once. */
  int big_recv = rt == TY_BIGINT && repr_of(c, recv).kind != RK_BOXED;
  if ((op == ITER_OP_UPTO || op == ITER_OP_DOWNTO) && (rt == TY_INT || big_recv)) {
    int up = (op == ITER_OP_UPTO);
    int args = nt_ref(nt, id, "arguments");
    int argc = 0;
    const int *argv = NULL;
    if (args >= 0) argv = nt_arr(nt, args, "arguments", &argc);
    if (argc != 1) return 0;
    Buf lo; memset(&lo, 0, sizeof lo);
    if (big_recv || !emit_scalar_recv_maybe_nil(c, recv, name, &lo)) emit_expr(c, recv, &lo);
    /* a limit of a kind that never compares with an Integer (a String, a
       Symbol, nil, true, a container, ...) is CRuby's comparison
       ArgumentError, raised once the receiver and the limit are evaluated
       and before the block runs; read as the counter's sp_int, it did not
       compile */
    {
      if (ty_never_compares_int(repr_as_ty(c, argv[0]))) {
        int tl = ++g_tmp;
        emit_indent(b, indent);
        buf_printf(b, "{ (void)(%s); sp_RbVal _t%d = ", lo.p ? lo.p : "0", tl);
        emit_boxed(c, argv[0], b);
        buf_printf(b, "; sp_raise_cls(\"ArgumentError\", sp_sprintf(\"comparison of Integer with %%s failed\", sp_poly_cmp_err_repr(_t%d))); }\n", tl);
        free(lo.p);
        return 1;
      }
    }
    /* a boxed limit (the receiver reached this arm through the poly face,
       and its limit is boxed too) is unboxed to the counter's sp_int; it did
       not compile against it (#4665). A typed limit stays as it is: a Float
       one compares as a Float (`-5.upto(-1.3)` stops at -2). */
    Buf hi; memset(&hi, 0, sizeof hi);
    int own_lim = repr_of(c, argv[0]).kind == RK_BOXED || ty_is_object(repr_as_ty(c, argv[0]));
    int taway = 0;   /* a boxed limit behind the counter and past the word: the count excludes its end */
    if (own_lim && big_recv) emit_boxed(c, argv[0], &hi);   /* (bounded by sp_bigint_walk_from) */
    else if (own_lim) {
      /* a boxed limit, or an object, which its own comparison bounds: a Float or a Rational stops at its floor (upto) or
         ceiling (downto), and one that is no number is the comparison's
         ArgumentError (sp_poly_walk_limit) */
      taway = ++g_tmp;
      emit_indent(b, indent);
      buf_printf(b, "int _t%d = 0;\n", taway);
      buf_puts(&hi, "sp_poly_walk_limit_away("); emit_boxed(c, argv[0], &hi); buf_printf(&hi, ", %d, &_t%d)", up, taway);
    }
    else emit_expr(c, argv[0], &hi);
    int ti = ++g_tmp;
    /* a Bignum receiver: it is taken first, then the limit, both once.
       Whether the walk has a value is read against the limit as it came,
       before a Bignum one is held at the word's end below: a Bignum limit
       by sp_bigint_cmp, a Float one as a Float, and an Integer one lies
       behind a receiver past the word on that receiver's side. */
    int tbr = 0;
    if (big_recv && own_lim) {
      int tr = ++g_tmp, tv = ++g_tmp, tl = ++g_tmp, tc = ++g_tmp;
      tbr = ++g_tmp;
      emit_indent(b, indent);
      emit_root_ptr(b, "sp_Bigint", tr, lo.p, "\n");
      emit_indent(b, indent);
      emit_root_rbval(b, tv, hi.p, "\n");
      emit_indent(b, indent);
      buf_printf(b, "int _t%d; sp_int _t%d; sp_int _t%d = sp_bigint_walk_from(_t%d, _t%d, %d, &_t%d, &_t%d);\n",
                 tbr, tl, tc, tr, tv, up, tl, tbr);
      free(lo.p); memset(&lo, 0, sizeof lo); buf_printf(&lo, "_t%d", tc);
      free(hi.p); memset(&hi, 0, sizeof hi); buf_printf(&hi, "_t%d", tl);
    }
    else if (big_recv) {
      TyKind ht = repr_as_ty(c, argv[0]);
      int big_hi = repr_of(c, argv[0]).kind != RK_BOXED && ht == TY_BIGINT;
      int tr = ++g_tmp, tl = ++g_tmp, tc = ++g_tmp;
      tbr = ++g_tmp;
      emit_indent(b, indent);
      buf_printf(b, "sp_Bigint *_t%d = %s;\n", tr, lo.p ? lo.p : "NULL");
      emit_indent(b, indent);
      buf_printf(b, "%s _t%d = %s;\n", big_hi ? "sp_Bigint *" : ht == TY_FLOAT ? "sp_float" : "sp_int", tl, hi.p ? hi.p : "0");
      emit_indent(b, indent);
      buf_printf(b, "int _t%d; sp_int _t%d = sp_bigint_walk_recv(_t%d, ", tbr, tc, tr);
      if (big_hi) buf_printf(b, "sp_bigint_cmp(_t%d, _t%d) %s 0", tl, tr, up ? ">=" : "<=");
      else if (ht == TY_FLOAT) buf_printf(b, "_t%d %s sp_bigint_to_double(_t%d)", tl, up ? ">=" : "<=", tr);
      else buf_printf(b, "(sp_bigint_sign(_t%d) > 0) != %d", tr, up);
      buf_printf(b, ", &_t%d);\n", tbr);
      free(lo.p); memset(&lo, 0, sizeof lo); buf_printf(&lo, "_t%d", tc);
      free(hi.p); memset(&hi, 0, sizeof hi); buf_printf(&hi, "_t%d", tl);
    }
    /* a Bignum limit is held at the word's end on its side
       (sp_bigint_walk_limit): one behind the counter walks nothing, and one
       ahead of it walks to the word's end, where the next value is past the
       Integer slot. It is computed once, as the receiver is first. */
    int tbw = 0;
    /* Under promote a counter whose Bignum limit lies ahead walks on past
       the word in a boxed value (tpv, nil until it gets there) to the limit
       (tbl), when the block has no parameter or a boxed one */
    int tpv = 0, tbl = 0;
    if (repr_of(c, argv[0]).kind != RK_BOXED && repr_as_ty(c, argv[0]) == TY_BIGINT) {
      int tr = ++g_tmp, th = ++g_tmp;
      tbw = ++g_tmp;
      emit_indent(b, indent);
      buf_printf(b, "__typeof__(%s) _t%d = %s;\n", lo.p ? lo.p : "0", tr, lo.p ? lo.p : "0");
      LocalVar *plv = p0_orig ? scope_local(comp_scope_of(c, block), p0_orig) : NULL;
      if (g_promote_mode && !tbr && (!p0 || (plv && plv->type == TY_POLY))) {
        tbl = ++g_tmp; tpv = ++g_tmp;
        emit_indent(b, indent);
        emit_root_ptr(b, "sp_Bigint", tbl, hi.p, "\n");
        emit_indent(b, indent);
        emit_root_rbval(b, tpv, NULL, "\n");
        free(hi.p); memset(&hi, 0, sizeof hi); buf_printf(&hi, "_t%d", tbl);
      }
      emit_indent(b, indent);
      buf_printf(b, "int _t%d; sp_int _t%d = sp_bigint_walk_limit(%s, %d, &_t%d);\n", tbw, th, hi.p ? hi.p : "NULL", up, tbw);
      free(lo.p); memset(&lo, 0, sizeof lo); buf_printf(&lo, "_t%d", tr);
      free(hi.p); memset(&hi, 0, sizeof hi); buf_printf(&hi, "_t%d", th);
    }
    /* the limit sits in the loop condition, so one with a side effect, or one
       the block writes (`1.upto(n) { n -= 1 }`), would be re-evaluated every
       round: it is computed once in Ruby. Only a literal stays in place. A
       Float limit keeps its type, as the comparison below reads it. Ruby
       evaluates the receiver first, so a receiver that is no literal is
       taken before the limit: `(n = 4).upto(n)` counts from 4 to 4. */
    if (!tbw && !tbr && nt_kind(nt, argv[0]) != NK_IntegerNode) {
      if (nt_kind(nt, recv) != NK_IntegerNode) {
        int tr = ++g_tmp;
        emit_indent(b, indent);
        buf_printf(b, "__typeof__(%s) _t%d = %s;\n", lo.p ? lo.p : "0", tr, lo.p ? lo.p : "0");
        free(lo.p); memset(&lo, 0, sizeof lo);
        buf_printf(&lo, "_t%d", tr);
      }
      int th = ++g_tmp;
      emit_indent(b, indent);
      buf_printf(b, "%s _t%d = %s;\n", repr_as_ty(c, argv[0]) == TY_FLOAT ? "sp_float" : "sp_int", th, hi.p ? hi.p : "0");
      free(hi.p); memset(&hi, 0, sizeof hi);
      buf_printf(&hi, "_t%d", th);
    }
    /* other arrays read at the counter, in place (hcv_begin): counting up
       from a literal 0 or past it to an Integer limit, in [0, limit + 1) */
    void *hcv = NULL;
    if (up && p0 && !tbw && repr_as_ty(c, argv[0]) != TY_FLOAT && nt_kind(nt, recv) == NK_IntegerNode &&
        !nt_str(nt, recv, "bigval") && nt_int(nt, recv, "value", -1) >= 0 && hi.p) {
      char utrip[200];
      snprintf(utrip, sizeof utrip, "%s < INTPTR_MAX ? %s + 1 : INTPTR_MAX", hi.p, hi.p);
      char ubic[300]; snprintf(ubic, sizeof ubic, "lv_%s", p0);
      hcv = hcv_begin(c, id, body, block, p0_orig, ubic, utrip, -1, 0, &b);
    }
    char cval[200] = "";
    if (!tbw && !tbr && !tpv && repr_as_ty(c, argv[0]) != TY_FLOAT) {
      /* an Integer limit within the word: the walk counts its passes,
         which a block loop's region takes in runs (emit_int_count_walk_head);
         the receiver is taken once, as the head above took it */
      char f[48], cnt[256], from[256];
      if (nt_kind(nt, recv) == NK_IntegerNode) snprintf(f, sizeof f, "%s", lo.p);
      else { int tf = ++g_tmp; emit_indent(b, indent); buf_printf(b, "sp_int _t%d = %s;\n", tf, lo.p); snprintf(f, sizeof f, "_t%d", tf); }
      char ex[24] = "0";
      if (taway) snprintf(ex, sizeof ex, "_t%d", taway);
      snprintf(cnt, sizeof cnt, "sp_range_walk_count(%s, %s, %s, %s)", f, hi.p, ex, up ? "1" : "-1");
      snprintf(from, sizeof from, "sp_range_walk_from(%s, %s, %s, %s)", f, hi.p, ex, up ? "1" : "-1");
      emit_int_count_walk_head(b, indent, cnt, from, f, up ? "1" : "-1", cval, sizeof cval);
    }
    else {
      emit_indent(b, indent);
      if (repr_as_ty(c, argv[0]) == TY_FLOAT) {
        buf_printf(b, "for (sp_int _t%d = ", ti); buf_puts(b, lo.p);
        buf_puts(b, "; ");
        if (tbr) buf_printf(b, "_t%d >= 0 && ", tbr);
        buf_printf(b, "_t%d %s ", ti, up ? "<=" : ">="); buf_puts(b, hi.p);
        buf_printf(b, "; _t%d%s) {\n", ti, up ? "++" : "--");
      }
      else {
        /* an Integer limit is the counter's last value: the loop steps only
           while the next one is within it, so a limit of 2**63-1 ends the
           loop where `_t <= limit; _t++` went past it and round forever */
        int tg = ++g_tmp;
        buf_printf(b, "for (sp_int _t%d = ", ti); buf_puts(b, lo.p);
        buf_printf(b, ", _t%d = ", tg);
        if (tbw) buf_printf(b, "_t%d >= 0 && ", tbw);
        if (tbr) buf_printf(b, "_t%d >= 0 && ", tbr);
        buf_printf(b, "_t%d %s ", ti, up ? "<=" : ">="); buf_puts(b, hi.p);
        if (tpv) {
          /* past the word: the boxed value steps on while it is within the
             limit (the first one past is, as the limit lies ahead) */
          buf_printf(b, "; _t%d; _t%d = _t%d.tag == SP_TAG_NIL ? (sp_int_loop_next(&_t%d, ", tg, tg, tpv, ti); buf_puts(b, hi.p);
          buf_printf(b, ", %s) || (_t%d > 0 && (_t%d = sp_poly_add(sp_box_int(_t%d), sp_box_int(%s)), 1)))",
                     up ? "1" : "-1", tbw, tpv, ti, up ? "1" : "-1");
          buf_printf(b, " : (_t%d = sp_poly_add(_t%d, sp_box_int(%s)), sp_bigint_cmp((sp_Bigint *)_t%d.v.p, _t%d) %s 0)) {\n",
                     tpv, tpv, up ? "1" : "-1", tpv, tbl, up ? "<=" : ">=");
        }
        else {
          buf_printf(b, "; _t%d; _t%d = sp_int_loop_next(&_t%d, ", tg, tg, ti); buf_puts(b, hi.p);
          buf_printf(b, ", %s)", up ? "1" : "-1");
          if (tbw) buf_printf(b, " || (_t%d > 0 && sp_int_walk_past(%d))", tbw, up);
          buf_puts(b, ") {\n");
        }
      }
    }
    /* the walk's value: the counted walk's, else its counter */
    if (tpv) snprintf(cval, sizeof cval, "(_t%d.tag == SP_TAG_NIL ? sp_box_int(_t%d) : _t%d)", tpv, ti, tpv);
    else if (!cval[0]) snprintf(cval, sizeof cval, "_t%d", ti);
    emit_scalar_member(c, block, p0_orig, p0, tpv ? TY_POLY : TY_INT, cval, b, indent + 1);
    emit_loop_body(c, body, b, indent + 1);
    emit_indent(b, indent); buf_puts(b, "}\n");
    hcv_end(c, hcv, indent);
    free(lo.p); free(hi.p);
    return 1;
  }

  /* "a".upto("e") { |c| ... }: the members the range walk lists
     (sp_StrArray_from_string_range), the receiver evaluated first */
  if (op == ITER_OP_UPTO && rt == TY_STRING) {
    int argc; const int *argv = nt_call_args(nt, id, &argc);
    if (argc != 1 && argc != 2) return 0;
    if (!p0 && !ty_is_object(repr_as_ty(c, argv[0]))) return -1;
    /* the end and the exclusive flag as they come: a boxed end is checked
       for a String as CRuby's conversion does, a flag is its truth */
    for (int k = 0; k < argc; k++) {
      NodeKind ak = nt_kind(nt, argv[k]);
      if (ak == NK_SplatNode || ak == NK_KeywordHashNode || ak == NK_BlockArgumentNode) return 0;
    }
    TyKind ht = repr_as_ty(c, argv[0]);
    /* (an object answering to_str converts as the blockless form's end does) */
    if (ht != TY_STRING && ht != TY_POLY && !ty_is_object(ht)) return 0;
    int tc = ++g_tmp, ta = ++g_tmp, ti = ++g_tmp;
    emit_indent(b, indent); buf_printf(b, "const char *_t%d = ", tc); emit_expr(c, recv, b); buf_puts(b, ";\n");
    emit_indent(b, indent); buf_printf(b, "SP_GC_ROOT_STR(_t%d);\n", tc);
    emit_indent(b, indent); buf_printf(b, "sp_StrArray *_t%d = sp_StrArray_from_string_range(_t%d, ", ta, tc);
    if (ht == TY_POLY) { buf_puts(b, "sp_poly_arg_str_chk("); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
    else if (ht == TY_STRING) emit_expr(c, argv[0], b);
    else emit_str_expr(c, argv[0], b);
    if (argc == 2) { buf_puts(b, ", ("); emit_cond(c, argv[1], b); buf_puts(b, ") ? 1 : 0);\n"); }
    else buf_puts(b, ", 0);\n");
    emit_indent(b, indent); buf_printf(b, "SP_GC_ROOT(_t%d);\n", ta);
    emit_indent(b, indent); buf_printf(b, "for (sp_int _t%d = 0; _t%d < _t%d->len; _t%d++) {\n", ti, ti, ta, ti);
    if (p0) { Scope *usc = comp_scope_of(c, block);
      LocalVar *ulv = usc ? scope_local(usc, p0_orig ? p0_orig : p0) : NULL;
      emit_indent(b, indent + 1);
      Repr ur = repr_of_slot(c, ulv);
      /* (a boxed parameter takes the member's String object in a box) */
      if (ur.kind == RK_BOXED) buf_printf(b, "lv_%s = SP_SEBOX(_t%d->data[_t%d]);\n", p0, ta, ti);
      else buf_printf(b, "lv_%s = %s_t%d->data[_t%d]%s;\n", p0, str_handle_face_open(ur.handle), ta, ti, str_handle_face_close(ur.handle)); }
    emit_loop_body(c, body, b, indent + 1);
    emit_indent(b, indent); buf_puts(b, "}\n");
    return 1;
  }
  return -1;
}

/* Combinatorial rows are boxed PolyArrays even when the parameter keeps
   the element-array type inferred from a yield-set receiver. Convert that
   row to the parameter's array representation before binding it. */
static void emit_poly_combination_param(Compiler *c, int block, const char *pn,
                                        int tc, int ti, int indent, Buf *b) {
  /* (pn is the C name, renamed where a yield inlined the block; the scope
     knows the parameter by its own name) */
  Scope *sc = comp_scope_of(c, block);
  const char *own = block_param_name(c, block, 0);
  LocalVar *lv = sc && own ? scope_local(sc, own) : NULL;
  TyKind pt = lv ? lv->type : TY_UNKNOWN;
  emit_indent(b, indent);
  if (pt == TY_POLY_ARRAY)
    buf_printf(b, "lv_%s = (sp_PolyArray *)sp_PolyArray_get(_t%d, _t%d).v.p;\n", pn, tc, ti);
  else if (ty_is_array(pt)) {
    char src[80]; snprintf(src, sizeof src, "sp_PolyArray_get(_t%d, _t%d)", tc, ti);
    emit_block_param_from_boxed(c, pn, pt, src, lv, b);
  }
  else buf_printf(b, "lv_%s = sp_PolyArray_get(_t%d, _t%d);\n", pn, tc, ti);
}

typedef struct {
  uint8_t op;
  uint8_t allow_zero_argc;
  const char *int_fn;
  const char *poly_fn;
} IterCombArm;

static const IterCombArm *iter_comb_arm_find(uint8_t op) {
  static const IterCombArm T[] = {
    {ITER_OP_PERMUTATION,          1, "sp_IntArray_permutation",          "sp_PolyArray_permutation"},
    {ITER_OP_COMBINATION,          0, "sp_IntArray_combination",          "sp_PolyArray_combination"},
    {ITER_OP_REPEATED_PERMUTATION, 0, "sp_IntArray_repeated_permutation", "sp_PolyArray_repeated_permutation"},
    {ITER_OP_REPEATED_COMBINATION, 0, "sp_IntArray_repeated_combination", "sp_PolyArray_repeated_combination"},
  };
  for (size_t i = 0; i < sizeof(T) / sizeof(T[0]); i++)
    if (T[i].op == op) return &T[i];
  return NULL;
}

/* emit_iteration_stmt_body's combination / permutation family with a block
   (its refusals and its forms) and Array#each_cons (answers 1 emitted, 0
   declined, -1 to go on) */
static int iter_combination_cons_arms(Compiler *c, int id, Buf *b, int indent, const NodeTable *nt, int block, const char *name, int recv, int body, const char *p0, TyKind rt) {
  uint8_t op = iter_op_of(name);
  const IterCombArm *ca = iter_comb_arm_find(op);
  /* The arms below bind the tuple to the first parameter only. CRuby
     spreads it across a block taking two or more parameters (or a rest, an
     optional or a post). desugar_builtin_iter_block_shapes lowers such a
     block to one parameter; a block it leaves as written (a splatted
     argument, a destructuring parameter it does not take) would bind m to
     the whole tuple and n to nil, so it is refused rather than answered
     differently. */
  if (ca &&
      ty_is_array(rt) && block >= 0 &&
      (block_lead_only(c, block) || block_rest_marker(c, block) ||
       block_opt_name(c, block, 0) || block_post_name(c, block, 0)))
    unsupported_feature(c, id, "a block taking more than one parameter on combination, permutation or their repeated forms");

  /* int_array.combination(k)/permutation(k) { |c| ... } -- yield each k-element
     sub-array as a fresh int_array. permutation also accepts the argless
     (full-length) form. */
  if (ca && rt == TY_INT_ARRAY) {
    int is_perm = ca->allow_zero_argc;
    const char *genfn = ca->int_fn;
    int args = nt_ref(nt, id, "arguments");
    int ac = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &ac) : NULL;
    if (ac != 1 && !(is_perm && ac == 0)) return 0;
    int ta = ++g_tmp, tc = ++g_tmp, ti = ++g_tmp;
    Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, recv, &rb);
    emit_indent(b, indent); buf_printf(b, "{ sp_IntArray *_t%d = ", ta); buf_puts(b, rb.p ? rb.p : ""); buf_puts(b, ";\n"); free(rb.p);
    emit_indent(b, indent + 1); buf_printf(b, "sp_PtrArray *_t%d = %s(_t%d, ", tc, genfn, ta);
    if (ac == 1) emit_int_expr(c, av[0], b); else buf_printf(b, "_t%d ? _t%d->len : 0", ta, ta);
    buf_puts(b, "); SP_GC_ROOT(_t"); buf_printf(b, "%d);\n", tc);
    emit_indent(b, indent + 1); buf_printf(b, "for (sp_int _t%d = 0; _t%d < _t%d->len; _t%d++) {\n", ti, ti, tc, ti);
    if (p0) {
      Scope *cbsc = comp_scope_of(c, block);
      LocalVar *clv = cbsc ? scope_local(cbsc, block_param_name(c, block, 0)) : NULL;
      TyKind cpt = clv ? clv->type : TY_UNKNOWN;
      emit_indent(b, indent + 2);
      if (ty_is_untyped(cpt))
        buf_printf(b, "lv_%s = sp_box_obj((sp_IntArray *)_t%d->data[_t%d], SP_BUILTIN_INT_ARRAY);\n", p0, tc, ti);
      else
        buf_printf(b, "lv_%s = (sp_IntArray *)_t%d->data[_t%d];\n", p0, tc, ti);
    }
    emit_loop_body(c, body, b, indent + 2);
    emit_indent(b, indent + 1); buf_puts(b, "}\n");
    emit_indent(b, indent); buf_puts(b, "}\n");
    return 1;
  }

  /* the same over a poly array: the runtime builds each sub-array boxed, and
     the block binds it boxed, or as the poly array a typed parameter holds
     (#4919) */
  if (ca && rt == TY_POLY_ARRAY) {
    int is_perm = ca->allow_zero_argc;
    const char *genfn = ca->poly_fn;
    int args = nt_ref(nt, id, "arguments");
    int ac = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &ac) : NULL;
    if (ac != 1 && !(is_perm && ac == 0)) return 0;
    int ta = ++g_tmp, tc = ++g_tmp, ti = ++g_tmp;
    Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, recv, &rb);
    emit_indent(b, indent); buf_printf(b, "{ sp_PolyArray *_t%d = ", ta); buf_puts(b, rb.p ? rb.p : ""); buf_printf(b, "; SP_GC_ROOT(_t%d);\n", ta); free(rb.p);
    emit_indent(b, indent + 1); buf_printf(b, "sp_PolyArray *_t%d = %s(_t%d, ", tc, genfn, ta);
    if (ac == 1) emit_int_expr(c, av[0], b); else buf_printf(b, "_t%d ? _t%d->len : 0", ta, ta);
    buf_puts(b, "); SP_GC_ROOT(_t"); buf_printf(b, "%d);\n", tc);
    emit_indent(b, indent + 1); buf_printf(b, "for (sp_int _t%d = 0; _t%d < _t%d->len; _t%d++) {\n", ti, ti, tc, ti);
    if (p0) emit_poly_combination_param(c, block, p0, tc, ti, indent + 2, b);
    emit_loop_body(c, body, b, indent + 2);
    emit_indent(b, indent + 1); buf_puts(b, "}\n");
    emit_indent(b, indent); buf_puts(b, "}\n");
    return 1;
  }

  /* the same over a Float array: the boxed implementation builds the
     sub-arrays, and a parameter typed Float array takes each one unboxed
     (the block was not emitted at all, and the call fell to the unresolved
     NoMethodError); and over any other typed Array (a String or Symbol
     Array's), whose block binds each sub-array as the poly arm's does */
  if (ca && ty_is_array(rt) && rt != TY_INT_ARRAY && rt != TY_POLY_ARRAY) {
    int is_perm = ca->allow_zero_argc;
    const char *genfn = ca->poly_fn;
    int args = nt_ref(nt, id, "arguments");
    int ac = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &ac) : NULL;
    if (ac != 1 && !(is_perm && ac == 0)) return 0;
    int ta = ++g_tmp, tc = ++g_tmp, ti = ++g_tmp;
    Buf rb; memset(&rb, 0, sizeof rb); emit_boxed(c, recv, &rb);
    emit_indent(b, indent);
    buf_printf(b, "{ sp_PolyArray *_t%d = sp_poly_to_poly_array(%s); SP_GC_ROOT(_t%d);\n", ta, rb.p ? rb.p : "sp_box_nil()", ta);
    free(rb.p);
    emit_indent(b, indent + 1); buf_printf(b, "sp_PolyArray *_t%d = %s(_t%d, ", tc, genfn, ta);
    if (ac == 1) emit_int_expr(c, av[0], b); else buf_printf(b, "_t%d ? _t%d->len : 0", ta, ta);
    buf_puts(b, "); SP_GC_ROOT(_t"); buf_printf(b, "%d);\n", tc);
    emit_indent(b, indent + 1); buf_printf(b, "for (sp_int _t%d = 0; _t%d < _t%d->len; _t%d++) {\n", ti, ti, tc, ti);
    if (p0 && rt != TY_FLOAT_ARRAY) emit_poly_combination_param(c, block, p0, tc, ti, indent + 2, b);
    else if (p0) {
      Scope *cbsc = comp_scope_of(c, block);
      LocalVar *clv = cbsc ? scope_local(cbsc, block_param_name(c, block, 0)) : NULL;
      TyKind cpt = clv ? clv->type : TY_UNKNOWN;
      emit_indent(b, indent + 2);
      if (cpt == TY_FLOAT_ARRAY)
        buf_printf(b, "lv_%s = sp_FloatArray_from_poly_array((sp_PolyArray *)sp_PolyArray_get(_t%d, _t%d).v.p);\n", p0, tc, ti);
      else if (cpt == TY_POLY_ARRAY)
        buf_printf(b, "lv_%s = (sp_PolyArray *)sp_PolyArray_get(_t%d, _t%d).v.p;\n", p0, tc, ti);
      else
        buf_printf(b, "lv_%s = sp_PolyArray_get(_t%d, _t%d);\n", p0, tc, ti);
    }
    emit_loop_body(c, body, b, indent + 2);
    emit_indent(b, indent + 1); buf_puts(b, "}\n");
    emit_indent(b, indent); buf_puts(b, "}\n");
    return 1;
  }

  /* array.each_cons(n) { |a, b, ...| } -- sliding window of n consecutive
     elements; a single param binds the n-element sub-array, multiple params
     destructure the window. The hoisted receiver is rooted for the same
     reason Hash#each's above is: its length is the loop bound, re-read every
     turn, and a receiver the program does not name has no other holder. */
  if (op == ITER_OP_EACH_CONS && ty_is_array(rt)) {
    int ec; const int *eav = nt_call_args(nt, id, &ec);
    if (ec != 1) return 0;
    const char *k = (rt == TY_POLY_ARRAY) ? "Poly" : array_kind(rt);
    if (!k) return 0;
    int np = 0; while (block_param_name(c, block, np)) np++;
    const int *ec_opts = NULL;
    int nopt_ec = row_block_optionals(nt, block, &ec_opts);
    int ta = ++g_tmp, tnn = ++g_tmp, ti = ++g_tmp;
    Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, recv, &rb);
    emit_indent(b, indent); emit_ctype(c, rt, b); buf_printf(b, " _t%d = %s; ", ta, rb.p ? rb.p : ""); free(rb.p);
    emit_gc_root_tmp(c, rt, ta, b); buf_puts(b, "\n");
    emit_indent(b, indent); buf_printf(b, "sp_int _t%d = ", tnn); emit_int_expr(c, eav[0], b); buf_puts(b, ";\n");
    emit_indent(b, indent);
    buf_printf(b, "if (_t%d <= 0) sp_raise_cls(\"ArgumentError\", \"invalid size\");\n", tnn);
    emit_indent(b, indent);
    buf_printf(b, "for (sp_int _t%d = 0; _t%d + _t%d - 1 < sp_%sArray_length(_t%d); _t%d++) {\n", ti, ti, tnn, k, ta, ti);
    if (np == 1 && nopt_ec == 0) {
      const char *pn = block_param_name(c, block, 0);
      const char *rpn = rename_local(pn);
      Scope *csc_ec = comp_scope_of(c, block);
      LocalVar *clv_ec = csc_ec ? scope_local(csc_ec, pn) : NULL;
      int use_shadow_ec = clv_ec && clv_ec->type != rt && rt != TY_UNKNOWN;
      if (use_shadow_ec) {
        emit_indent(b, indent + 1); buf_puts(b, "{\n");
        emit_indent(b, indent + 2); emit_ctype(c, rt, b);
        buf_printf(b, " lv_%s = sp_%sArray_slice(_t%d, _t%d, _t%d);\n", rpn, k, ta, ti, tnn);
        /* (held, as each_slice's window is) */
        { char vn[300]; snprintf(vn, sizeof vn, "lv_%s", rpn);
          emit_indent(b, indent + 2); emit_gc_root_var(c, rt, vn, b); buf_puts(b, "\n"); }
        emit_iteration_arm_body(c, block, rt, b, indent + 2);
        emit_indent(b, indent + 1); buf_puts(b, "}\n");
      }
      else {
        emit_indent(b, indent + 1);
        buf_printf(b, "lv_%s = sp_%sArray_slice(_t%d, _t%d, _t%d);\n", rpn, k, ta, ti, tnn);
        emit_loop_body(c, body, b, indent + 1);
      }
    }
    else {
      long long lit = nt_kind(nt, eav[0]) == NK_IntegerNode ? nt_int(nt, eav[0], "value", 0) : 0;
      for (int pj = 0; pj < np; pj++)
        emit_row_param_bind(c, block, pj, k, rt, ta, ti, tnn, lit, indent + 1, b);
      emit_row_optional_binds(c, block, np, k, rt, ta, ti, tnn, indent + 1, b);
      emit_loop_body(c, body, b, indent + 1);
    }
    emit_indent(b, indent); buf_puts(b, "}\n");
    return 1;
  }
  return -1;
}

/* emit_iteration_stmt_body's Enumerator#with_index, each over a poly array
   or an Enumerator, and the each / each_entry / reverse_each walk over a
   container (answers 1 emitted, 0 declined, -1 to go on) */
/* The slot of block parameter j of `block` holds its nil beside the value
   (an sp_oint): a plain element bound into it is wrapped in its oint. */
static int block_param_slot_is_oint(Compiler *c, int block, int j) {
  const char *pn = block_param_name(c, block, j);
  Scope *bs = pn ? comp_scope_of(c, block) : NULL;
  return slot_is_oint(bs ? scope_local(bs, pn) : NULL);
}

static int iter_enum_poly_walk_arms(Compiler *c, int id, Buf *b, int indent, const NodeTable *nt, int block, const char *name, int recv, int body, const char *p0_orig, const char *p0, TyKind rt) {
  uint8_t op = iter_op_of(name);
  /* <stored enumerator>.with_index(off) { |x, i| }: drain the enumerator once
     and drive the block with the offset index alongside each element.
     (with_object desugars to to_a.each_with_object in analyze.) */
  if (rt == TY_ENUMERATOR && op == ITER_OP_WITH_INDEX) {
    /* ...but not `arr.each.with_index(off) { }`, the immediate chain over
       an Array: emit_with_index_expr walks the array itself, by its own
       kind, where draining the enumerator copied and boxed every element
       first and unboxed it again for the block (9x a while loop over a
       Float Array). The statement declines here and the expression path
       takes the chain. (An Integer Range's chain stays here: the expression
       form answers the Range itself, which a method's tail typed for a
       boxed value cannot return.) */
    int ewa = with_index_each_array(c, id);
    if (ewa >= 0 && ty_is_array(repr_as_ty(c, ewa))) return 0;
    /* ...nor `str.gsub(pat).with_index { }` and its gsub!: the expression path sets the match variables to each
       match before its block call and runs the substitution, which a gsub! writes to the receiver
       (emit_enum_with_index_expr). A boxed receiver too, a String among its kinds */
    if (nt_kind(nt, recv) == NK_CallNode && nt_ref(nt, recv, "block") < 0) {
      const char *gm = nt_str(nt, recv, "name");
      int gx = nt_ref(nt, recv, "receiver");
      TyKind gt = gx >= 0 ? repr_as_ty(c, gx) : TY_UNKNOWN;
      if (gm && (sp_streq(gm, "gsub") || sp_streq(gm, "gsub!")) && (gt == TY_STRING || gt == TY_POLY)) return 0;
    }
    /* (nor `r.bsearch.with_index { }`: the block's answers steer the search, which the expression path's walk
       feeds back) */
    if (nt_kind(nt, recv) == NK_CallNode && nt_ref(nt, recv, "block") < 0 &&
        sp_streq(nt_str(nt, recv, "name"), "bsearch")) return 0;
    /* (nor `a.map!.with_index { }`: the block's values change the receiver,
       which the expression path's sp_enum_with_index_kept applies) */
    if (nt_kind(nt, recv) == NK_CallNode && nt_ref(nt, recv, "block") < 0 &&
        an_blockless_bang_enum_name(nt_str(nt, recv, "name")) && nt_ref(nt, recv, "receiver") >= 0 &&
        repr_of(c, nt_ref(nt, recv, "receiver")).kind == RK_BOXED) return 0;
    /* (nor a receiver that is no call, a local or a sequence holding the
       Enumerator: it may be a gsub!'s or a map!'s, whose block's values
       the expression path's walk writes back, as it asks at run time; nor
       a method of the program's own, which may answer any of these) */
    { int rv = nt_paren_single(nt, recv);
      if (nt_kind(nt, rv) != NK_CallNode || an_user_defines_method(c, nt_str(nt, rv, "name"))) return 0; }
    int wargc; const int *wargv = nt_call_args(nt, id, &wargc);
    if (wargc <= 1) {
      const char *p1_orig = block_param_name(c, block, 1);
      const char *p1 = p1_orig ? rename_local(p1_orig) : NULL;
      int ta = ++g_tmp, ti = ++g_tmp, toff = ++g_tmp;
      Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, recv, &rb);
      emit_indent(b, indent);
      emit_root_ptrf(b, "sp_PolyArray", ta, "\n", "sp_Enumerator_to_a(%s)", rb.p ? rb.p : "");
      free(rb.p);
      emit_indent(b, indent);
      buf_printf(b, "sp_int _t%d = ", toff);
      if (wargc == 1 && wargv) emit_int_expr(c, wargv[0], b);
      else buf_puts(b, "0");
      buf_puts(b, ";\n");
      emit_indent(b, indent);
      buf_printf(b, "for (sp_int _t%d = 0; _t%d < sp_PolyArray_length(_t%d); _t%d++) {\n", ti, ti, ta, ti);
      if (p0) {
        Scope *bs0 = comp_scope_of(c, block);
        LocalVar *b0 = p0_orig ? scope_local(bs0, p0_orig) : NULL;
        Repr p0r = (b0 && b0->type != TY_UNKNOWN) ? repr_of_slot(c, b0) : (Repr){ .as_ty = TY_POLY };
        TyKind p0t = p0r.as_ty; int p0h = p0r.handle;
        char vb0[48];
        snprintf(vb0, sizeof vb0, "sp_PolyArray_get(_t%d, _t%d)", ta, ti);
        emit_indent(b, indent + 1);
        buf_printf(b, "lv_%s = ", p0);
        if (p0t == TY_POLY) buf_puts(b, vb0);
        /* an element that is nil binds a nullable parameter's own nil, where
           `.v.i` read the 0 under the tag */
        else if (b0->nullable_int) emit_unbox_nilable_repr(c, p0r, vb0, b);
        else emit_unbox_repr(c, p0r, vb0, b);
        buf_puts(b, ";\n");
      }
      if (p1) {
        Scope *bs1 = comp_scope_of(c, block);
        LocalVar *b1 = p1_orig ? scope_local(bs1, p1_orig) : NULL;
        TyKind p1t = (b1 && b1->type != TY_UNKNOWN) ? b1->type : TY_POLY;
        emit_indent(b, indent + 1);
        if (p1t == TY_POLY)
          buf_printf(b, "lv_%s = sp_box_int(_t%d + _t%d);\n", p1, ti, toff);
        else
          buf_printf(b, "lv_%s = _t%d + _t%d;\n", p1, ti, toff);
      }
      emit_loop_body(c, body, b, indent + 1);
      emit_indent(b, indent); buf_puts(b, "}\n");
      return 1;
    }
  }

  /* array.each { |x| ... } */
  /* Also drives a materialized or generator Enumerator: `enum.each { }` drains
     it to a poly array once (a generator runs its fiber to completion -- an
     infinite generator loops here, matching Ruby's eager Enumerator#each) and
     reuses the poly-array param binding below. */
  if (op == ITER_OP_EACH && (rt == TY_POLY_ARRAY || rt == TY_ENUMERATOR)) {
    int t = ++g_tmp;
    Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, recv, &rb);
    int ta = ++g_tmp;
    /* Detect block param shadowing an outer variable; save/restore to preserve outer value */
    Scope *cs_pa = p0 ? comp_scope_of(c, id) : NULL;
    LocalVar *outer_pa = (p0 && cs_pa) ? scope_local(cs_pa, p0) : NULL;
    int ts_pa = 0;
    if (outer_pa) ts_pa = emit_shadow_save(c, outer_pa, p0, b, indent);
    emit_indent(b, indent);
    if (rt == TY_ENUMERATOR)
      buf_printf(b, "sp_PolyArray *_t%d = sp_Enumerator_to_a(%s);\n", ta, rb.p ? rb.p : "");
    /* a receiver that can be nil raises on it, as the typed walks' do (an
       Array of Integers under promote is one of these) */
    else if (!nt_safe_nav(c->nt, id) && repr_of(c, recv).may_nil && !view_nil_tested(c, recv))
      buf_printf(b, "sp_PolyArray *_t%d = %s; if (SP_UNLIKELY(!_t%d)) sp_nil_recv(\"each\");\n", ta, rb.p ? rb.p : "", ta);
    else
      buf_printf(b, "sp_PolyArray *_t%d = %s;\n", ta, rb.p ? rb.p : "");
    free(rb.p);
    /* Root the receiver: a freshly-built array referenced only by this temp
       is otherwise freed if the loop body triggers GC mid-iteration, leaving
       the next element fetch dangling. */
    emit_indent(b, indent);
    buf_printf(b, "SP_GC_ROOT(_t%d);\n", ta);
    emit_indent(b, indent);
    buf_printf(b, "for (sp_int _t%d = 0; _t%d < sp_PolyArray_length(_t%d); _t%d++) {\n", t, t, ta, t);
    if (p0) {
      /* Destructuring: 2+ params over poly_array where params are scalar-typed */
      const char *orig_p0n = block_param_name(c, block, 0);
      Scope *blk_sp = comp_scope_of(c, block);
      LocalVar *bp0p = orig_p0n ? scope_local(blk_sp, orig_p0n) : NULL;
      TyKind bp0_tp = bp0p ? bp0p->type : TY_UNKNOWN;
      int npp = 0; while (block_param_name(c, block, npp)) npp++;
      int did_destruct = 0;
      /* An Enumerator's items are boxed PolyArray pairs (each_with_index etc.),
         never a typed inner array, so reading them as an sp_<K>Array would
         misinterpret the memory (#2622). Route those through the poly auto-splat
         below, which unboxes each sub-element. */
      if (npp >= 2 && !ty_is_untyped(bp0_tp) && rt != TY_ENUMERATOR) {
        const char *inner_kk = array_kind(ty_array_of(bp0_tp));
        if (inner_kk) {
          int tsub = ++g_tmp;
          emit_indent(b, indent + 1);
          buf_printf(b, "sp_%sArray *_t%d = (sp_%sArray *)sp_PolyArray_get(_t%d, _t%d).v.p;\n",
                     inner_kk, tsub, inner_kk, ta, t);
          for (int pj = 0; pj < npp; pj++) {
            const char *pnj = block_param_name(c, block, pj);
            if (!pnj) continue;
            emit_indent(b, indent + 1);
            int oj = (sp_streq(inner_kk, "Int") || sp_streq(inner_kk, "Float")) && block_param_slot_is_oint(c, block, pj);
            /* an oint slot reads the element with its nil (oget) */
            /* (one representation: the element into the parameter slot's face) */
            if (sp_streq(inner_kk, "Str")) {
              Scope *bsc = comp_scope_of(c, block);
              LocalVar *plvj = bsc ? scope_local(bsc, pnj) : NULL;
              int pjh = repr_of_slot(c, plvj).handle;
              buf_printf(b, "lv_%s = %ssp_StrArray_get_e(_t%d, %d)%s;\n", rename_local(pnj),
                         str_handle_face_open(pjh), tsub, pj, str_handle_face_close(pjh));
            }
            else
            buf_printf(b, "lv_%s = sp_%sArray_%s(_t%d, %d);\n",
                       rename_local(pnj), inner_kk, oj ? "oget" : "get", tsub, pj);
          }
          did_destruct = 1;
        }
      }
      /* Poly-param auto-splat: a 2+ param block whose params weren't proven to
         be a typed inner array (so they're poly/unknown). Ruby auto-splats each
         element ONLY when it is itself an Array -- destructure item k into param
         k (missing item -> nil); a non-array element binds param 0, rest nil. */
      if (!did_destruct && npp >= 2) {
        int telem = ++g_tmp;
        emit_indent(b, indent + 1);
        buf_printf(b, "sp_RbVal _t%d = sp_PolyArray_get(_t%d, _t%d);\n", telem, ta, t);
        emit_poly_auto_splat(c, block, telem, b, indent);
        did_destruct = 1;
      }
      if (!did_destruct) {
        /* an unregistered parameter has no C declaration (see
           emit_iter_param_assign): binding it would name a variable that does
           not exist (#3853) */
        Scope *bsc = comp_scope_of(c, block);
        LocalVar *plv = bsc ? scope_local(bsc, block_param_name(c, block, 0)) : NULL;
        if (plv && plv->type != TY_UNKNOWN) {
          /* A parameter typed from an earlier, narrower answer of the
             receiver (a String array, before the method returning it widened
             to a boxed one) takes the element unboxed, as the destructuring
             binding above does (#5521). */
          char src[64]; snprintf(src, sizeof src, "sp_PolyArray_get(_t%d, _t%d)", ta, t);
          emit_indent(b, indent + 1);
          emit_block_param_from_boxed(c, p0, plv->type, src, plv, b);
        }
      }
    }
    /* a splat-only block (`|*a|`, the generator step's `|*__ev|` reached
       through a forwarding each) takes the element wrapped, as the typed
       walks' emit_iter_bind_rest binds it: unbound, it read NULL */
    if (!p0 && rt == TY_POLY_ARRAY) {
      char src[64]; snprintf(src, sizeof src, "sp_PolyArray_get(_t%d, _t%d)", ta, t);
      emit_iter_bind_rest(c, block, 0, TY_POLY, src, b, indent + 1);
    }
    emit_loop_body(c, body, b, indent + 1);
    emit_indent(b, indent); buf_puts(b, "}\n");
    if (outer_pa) { emit_indent(b, indent); buf_printf(b, "lv_%s = _t%d;\n", p0, ts_pa); }
    return 1;
  }
  if (is_each_walk(name) &&
      (ty_is_array(rt) || ty_is_obj_array(rt))) {   /* an object array walks as sp_PtrArray (#4846) */
    const char *k = array_iter_kind(rt);
    if (!k) return 0;
    int rev = (op == ITER_OP_REVERSE_EACH);
    int t = ++g_tmp, tn = ++g_tmp;
    Buf rb; memset(&rb, 0, sizeof rb);
    /* a receiver the nil fact says can be nil, which nothing tested ahead
       (a safe navigation guards it itself), raises CRuby's NoMethodError:
       the walk read the NULL Array as an empty one */
    int rnn = !nt_safe_nav(c->nt, id) && repr_of(c, recv).may_nil && !view_nil_tested(c, recv);
    int trn = rnn ? ++g_tmp : 0;
    if (rnn) buf_printf(&rb, "({ __auto_type _t%d = ", trn);
    emit_expr(c, recv, &rb);
    if (rnn) buf_printf(&rb, "; if (SP_UNLIKELY(!_t%d)) sp_nil_recv(\"%s\"); _t%d; })", trn, name, trn);
    /* (a variable the block may rebind is read once: the walk is over the
       object the call was made on) */
    NodeKind rk = nt_kind(nt, recv);
    int rvar = rk == NK_LocalVariableReadNode || rk == NK_InstanceVariableReadNode ||
               rk == NK_GlobalVariableReadNode || rk == NK_ClassVariableReadNode;
    hoist_loop_recv_as(c, rt, &rb, b, indent, rvar && read_code_rebound_by(c, recv, body));
    /* Detect block param shadowing an outer variable; save/restore to preserve outer value */
    TyKind et = p0 ? ty_array_elem(rt) : TY_UNKNOWN;
    Scope *cs = p0 ? comp_scope_of(c, id) : NULL;
    LocalVar *outer = (p0 && cs) ? scope_local(cs, p0) : NULL;
    int box_to_poly = outer && outer->type == TY_POLY && et != TY_POLY;
    /* the parameter's own slot can be boxed while the receiver stays a typed
       array (a widened slot, #4188): the element binds boxed into it, the
       way the shadowed outer's would (the take_while of a Ruby definition
       whose block parameter widened assigned a const char * to it) */
    int to_strbuf = repr_of_slot(c, outer).handle && et == TY_STRING;
    if (!box_to_poly && p0 && et != TY_POLY) {
      Scope *bsc = comp_scope_of(c, block);
      LocalVar *blv = bsc ? scope_local(bsc, p0_orig ? p0_orig : p0) : NULL;
      if (blv && blv->type == TY_POLY) box_to_poly = 1;
      /* a slot a mutating callee made a String buffer takes a String
         element as one, as a plain assignment to it does (#6038) */
      if (repr_of_slot(c, blv).handle && et == TY_STRING) to_strbuf = 1;
    }
    int ts = 0;
    if (outer) {
      /* Block params shadow outer variables in Ruby; save and restore */
      ts = emit_shadow_save(c, outer, p0, b, indent);
    }
    if (rev) { emit_indent(b, indent); buf_printf(b, "sp_int _t%d = sp_%sArray_length(%s);\n", tn, k, rb.p); }
    /* an Integer or Float array the loop's region caches (hc_iter_begin)
       is walked through that header, as a while loop's reads are: its
       length and, below it, its elements in place (a slot that holds an
       oint takes the element's nil by the accessor). A String or object
       array (or a table) is held the same way (hc_ptr_array, hp): every
       element below the held length is read where the header holds it. */
    char hd[48] = "", hl[48], hw[48];
    int hp = 0;
    int hn = !rev && ty_is_num_array(rt) && hc_array(c, recv, rt == TY_FLOAT_ARRAY, hd, hl, hw, sizeof hd);
    if (!hn && !rev && hc_ptr_array(c, recv, hd, hl, sizeof hd)) hp = 1;
    /* the element and other arrays read at the index -- a counter the body
       steps once per pass, `i = 0` ahead of the walk -- in place, behind one
       test (hcv_begin_walk), as a while over the same array reads them */
    void *ehcv = hd[0] && !rev && is_each_name(name) ? hcv_begin_walk(c, id, body, block, hl, recv, &b) : NULL;
    emit_indent(b, indent);
    /* (reverse_each steps from the length the block leaves, as CRuby's does: a block that shrinks the
       receiver goes on below its new end, where the held position read past it) */
    if (rev) {
      buf_printf(b, "for (sp_int _t%d = _t%d - 1; _t%d >= 0; _t%d = (_t%d < sp_%sArray_length(", t, tn, t, t, t, k);
      buf_puts(b, rb.p); buf_printf(b, ") ? _t%d : sp_%sArray_length(", t, k);
      buf_puts(b, rb.p); buf_puts(b, ")) - 1) {\n");
    }
    else if (hd[0]) buf_printf(b, "for (sp_int _t%d = 0; _t%d < %s; _t%d++) {\n", t, t, hl, t);
    else {
      buf_printf(b, "for (sp_int _t%d = 0; _t%d < sp_%sArray_length(", t, t, k);
      buf_puts(b, rb.p); buf_printf(b, "); _t%d++) {\n", t);
    }
    if (p0) {
      /* Destructuring: 2+ params over poly_array where params are scalar-typed
         (e.g. `[[1,2],[3,4]].each { |a,b| }` or numbered `{ _1; _2 }`).
         The poly element is an inner typed array; unbox and destructure. */
      Scope *blk_s = comp_scope_of(c, block);
      /* Use original (unrenameD) name for scope lookup; p0 is already renamed */
      const char *orig_p0_name = block_param_name(c, block, 0);
      LocalVar *bp0 = orig_p0_name ? scope_local(blk_s, orig_p0_name) : NULL;
      TyKind bp0_type = bp0 ? bp0->type : TY_UNKNOWN;
      int np = 0; while (block_param_name(c, block, np)) np++;
      /* a table of Integer or Float rows: each param its element of the row */
      if (np >= 2) {
        Buf row; memset(&row, 0, sizeof row);
        buf_printf(&row, "sp_PtrArray_get(%s, _t%d)", rb.p ? rb.p : "NULL", t);
        int bound = emit_table_row_params(c, block, rt, row.p, b, indent + 1);
        free(row.p);
        if (bound) goto each_body;
      }
      if (np >= 2 && sp_streq(k, "Poly") && !ty_is_untyped(bp0_type)) {
        /* Get the inner array kind from the first param's element type */
        const char *inner_k = array_kind(ty_array_of(bp0_type));
        if (inner_k) {
          int tsub = ++g_tmp;
          emit_indent(b, indent + 1);
          buf_printf(b, "sp_%sArray *_t%d = (sp_%sArray *)sp_PolyArray_get(", inner_k, tsub, inner_k);
          buf_puts(b, rb.p); buf_printf(b, ", _t%d).v.p;\n", t);
          for (int pj = 0; pj < np; pj++) {
            const char *pname2 = block_param_name(c, block, pj);
            if (!pname2) continue;
            emit_indent(b, indent + 1);
            int oj = (sp_streq(inner_k, "Int") || sp_streq(inner_k, "Float")) && block_param_slot_is_oint(c, block, pj);
            if (sp_streq(inner_k, "Str")) {
              LocalVar *plvj = blk_s ? scope_local(blk_s, pname2) : NULL;
              int pjh = repr_of_slot(c, plvj).handle;
              buf_printf(b, "lv_%s = %ssp_StrArray_get_e(_t%d, %d)%s;\n", rename_local(pname2),
                         str_handle_face_open(pjh), tsub, pj, str_handle_face_close(pjh));
            }
            /* (a parameter whose slot is boxed, `|x, i| i << 2.5`, takes its element boxed) */
            else if ((sp_streq(inner_k, "Int") || sp_streq(inner_k, "Float")) &&
                     repr_of_slot(c, blk_s ? scope_local(blk_s, pname2) : NULL).kind == RK_BOXED)
              buf_printf(b, "lv_%s = %s(sp_%sArray_oget(_t%d, %d));\n", rename_local(pname2),
                         oint_box(sp_streq(inner_k, "Int") ? TY_INT : TY_FLOAT), inner_k, tsub, pj);
            else
            buf_printf(b, "lv_%s = sp_%sArray_%s(_t%d, %d);\n",
                       rename_local(pname2), inner_k, oj ? "oget" : "get", tsub, pj);
          }
          goto each_body;
        }
      }
      /* Poly-typed params over poly elements auto-splat, which is what `each`
         already does through its own lowering: without it
         `each_with_index.to_a.reverse_each { |x, i| }` bound the whole
         [value, index] pair to x and left i nil (#4326). The helper writes
         through g_pre, so point it at this statement buffer. */
      if (np >= 2 && sp_streq(k, "Poly")) {
        char es_as[600];
        typed_elem_getf(es_as, sizeof es_as, rt, k, "%s, _t%d", rb.p ? rb.p : "NULL", t);
        Buf *sv_pre = g_pre; g_pre = b;
        int did = emit_iter_autosplat(c, block, rt, es_as, indent + 1);
        g_pre = sv_pre;
        if (did) goto each_body;
      }
      emit_indent(b, indent + 1);
      if (box_to_poly) {
        /* A nested row is a pointer, not one of the scalar boxes. The same
           helper each_with_index uses covers that and the scalars. */
        char src[600];
        typed_elem_getf(src, sizeof src, rt, k, "%s, _t%d", rb.p ? rb.p : "NULL", t);
        buf_printf(b, "lv_%s = ", p0);
        emit_boxed_elem_read(c, et, src, b);
        buf_puts(b, ";\n");
      }
      else if (to_strbuf) {
        buf_printf(b, "lv_%s = sp_StrArray_get%s(", p0, typed_elem_store_sfx(TY_STR_ARRAY));
        buf_puts(b, rb.p); buf_printf(b, ", _t%d);\n", t);
      }
      else if (et == TY_POLY && repr_of_slot(c, bp0).handle) {
        /* Sharing can box the source array after the parameter has
           settled as a String handle. Bind the box through its slot. */
        Buf src = {0};
        buf_printf(&src, "sp_PolyArray_get(%s, _t%d)", rb.p, t);
        emit_block_param_from_boxed(c, p0, TY_STRING, src.p, NULL, b);
        free(src.p);
      }
      else {
        int o0 = (sp_streq(k, "Int") || sp_streq(k, "Float")) && block_param_slot_is_oint(c, block, 0);
        /* an oint slot reads the element with its nil (oget) */
        /* (one representation: the element into a slot of either face) */
        if (sp_streq(k, "Str") && hp)
          { int dh = repr_of_slot(c, outer ? outer : bp0).handle;
          buf_printf(b, "lv_%s = %s(sp_strelem)%s[_t%d]%s;\n", p0,
                     str_handle_face_open(dh), hd, t, str_handle_face_close(dh)); }
        else if (sp_streq(k, "Str")) {
          int dh = repr_of_slot(c, outer ? outer : bp0).handle;
          buf_printf(b, "lv_%s = %ssp_StrArray_get_e(", p0, str_handle_face_open(dh));
          buf_puts(b, rb.p); buf_printf(b, ", _t%d)%s;\n", t, str_handle_face_close(dh));
        }
        else if (hp) buf_printf(b, "lv_%s = %s[_t%d];\n", p0, hd, t);
        else if (hd[0] && !o0) {
          /* the walk's own bound is the cached length, so _t is in range,
             and an in-range get is the cached element whatever its nil bit
             (an oint slot, below, takes the nil): the element itself, as a
             while's read below its own bound is */
          buf_printf(b, "lv_%s = ", p0);
          int cob = ehcv ? iter_cob_open(c, recv, 0, et, t, b) : 0;
          buf_printf(b, "%s[_t%d]", hd, t);
          if (cob) hc_cob_mark(b, 2);
          buf_puts(b, ";\n");
        }
        else {
        /* an Integer element into a parameter a nested block's write widened
           to Bignum (`x = x.gcd(boxed)` in a `times` block): lifted, as a
           local's write converts it (CF_INT2BIG); assigned as it was, the C
           did not build */
        int lift_big = !o0 && bp0_type == TY_BIGINT && et == TY_INT;
        buf_printf(b, "lv_%s = %s", p0, lift_big ? "sp_bigint_new_int(" : "");
        /* (an oint slot's element in place, its nil a nil-free length rules out) */
        int cob = ehcv && hd[0] ? iter_cob_open(c, recv, o0, et, t, b) : 0;
        buf_printf(b, "sp_%sArray_%s(", k, o0 ? "oget" : "get");
        buf_puts(b, rb.p); buf_printf(b, ", _t%d)", t);
        if (cob) hc_cob_mark(b, 2);
        buf_puts(b, lift_big ? ");\n" : ";\n");
        }
      }
    }
    /* a `*rest` param (splat-only wraps the element; alongside requireds it
       binds empty for scalar elements) */
    { char rs_es[600]; typed_elem_getf(rs_es, sizeof rs_es, rt, k, "%s, _t%d", rb.p ? rb.p : "NULL", t);
      int rs_np = 0; while (block_param_name(c, block, rs_np)) rs_np++;
      TyKind rs_et = ty_array_elem(rt);
      if (emit_iter_bind_rest(c, block, rs_np, rs_et, rs_es, b, indent + 1) < 0) {
        unsupported(c, id, "block splat parameter alongside required params over a poly element");
        return 1;
      } }
    each_body:
    emit_loop_body(c, body, b, indent + 1);
    emit_indent(b, indent); buf_puts(b, "}\n");
    hcv_end(c, ehcv, indent);
    if (outer) { emit_indent(b, indent); buf_printf(b, "lv_%s = _t%d;\n", p0, ts); }
    free(rb.p);
    return 1;
  }
  return -1;
}

/* Zip yields one freshly built row at a time. Bind complex parameter
   shapes through the same distribution as other boxed iterator steps. */
static void emit_zip_many_block(Compiler *c, int recv, int block, int body,
                                const int *zargv, int zargc, const char *p0,
                                Buf *b, int indent) {
  const NodeTable *nt = c->nt;
  int tr = ++g_tmp, to = ++g_tmp, ti = ++g_tmp, te = ++g_tmp;
  emit_indent(b, indent); emit_root_boxed_node(c, recv, tr, "\n", b);
  emit_indent(b, indent);
  emit_root_new(b, "sp_PolyArray", to, "\n");
  for (int j = 0; j < zargc; j++) {
    emit_indent(b, indent);
    if (nt_kind(nt, zargv[j]) == NK_SplatNode) {
      int ts = ++g_tmp, tj = ++g_tmp;
      buf_printf(b, "{ sp_RbVal _t%d = sp_splat_to_array(", ts);
      emit_boxed(c, nt_ref(nt, zargv[j], "expression"), b);
      buf_printf(b, "); SP_GC_ROOT_RBVAL(_t%d); for (sp_int _t%d = 0; _t%d < sp_poly_arr_len(_t%d); _t%d++)"
                    " sp_PolyArray_push(_t%d, sp_poly_arr_get(_t%d, _t%d)); }\n",
                 ts, tj, tj, ts, tj, to, ts, tj);
    }
    else {
      buf_printf(b, "sp_PolyArray_push(_t%d, ", to);
      emit_boxed(c, zargv[j], b); buf_puts(b, ");\n");
    }
  }
  if (repr_of(c, recv).kind == RK_BOXED) {
    emit_indent(b, indent);
    /* (any other receiver walks the elements its #each yields, a Hash its
       pairs: sp_poly_enum_recv_arr raises the NoMethodError for one that
       has none) */
    buf_printf(b, "if (_t%d.tag != SP_TAG_OBJ || !SP_IS_BUILTIN_ARRAY(_t%d.cls_id)) _t%d = sp_box_poly_array(sp_poly_enum_recv_arr(_t%d, \"zip\"));\n", tr, tr, tr, tr);
  }
  /* Operands are captured before yielding. The receiver is read again
     per row, so the block can change its later elements. */
  int tj = ++g_tmp, tn = ++g_tmp;
  emit_indent(b, indent);
  buf_printf(b, "sp_int _t%d = sp_poly_arr_len(_t%d);\n", tn, tr);
  emit_indent(b, indent);
  buf_printf(b, "for (sp_int _t%d = 0; _t%d < _t%d->len; _t%d++)"
                " sp_PolyArray_set(_t%d, _t%d, sp_zip_block_arg(_t%d->data[_t%d], _t%d));\n",
             tj, tj, to, tj, to, tj, to, tj, tn);
  emit_indent(b, indent);
  buf_printf(b, "for (sp_int _t%d = 0; _t%d < sp_poly_arr_len(_t%d); _t%d++) {\n", ti, ti, tr, ti);
  emit_indent(b, indent + 1);
  emit_root_rbvalf(b, te, "\n", "sp_zip_block_row(_t%d, _t%d, _t%d, _t%d)", tr, to, ti, tn);
  if (block_lone_rest(c, block)) {
    char src[32]; snprintf(src, sizeof src, "_t%d", te);
    emit_iter_bind_rest(c, block, 0, TY_POLY, src, b, indent + 1);
  }
  else if (block_binds_gathered(c, block)) {
    char vals[64]; snprintf(vals, sizeof vals, "sp_yielded_args(0, _t%d)", te);
    emit_boxed_step_binds(c, block, vals, b, indent + 1, 0);
  }
  else if (block_lead_only(c, block) || (p0 && block_rest_marker(c, block)))
    emit_poly_auto_splat(c, block, te, b, indent);
  else if (p0) {
    Scope *zs = comp_scope_of(c, block);
    LocalVar *lv = zs ? scope_local(zs, block_param_name(c, block, 0)) : NULL;
    if (lv) {
      char src[32]; snprintf(src, sizeof src, "_t%d", te);
      emit_indent(b, indent + 1);
      emit_block_param_from_boxed(c, p0, lv->type, src, lv, b);
    }
  }
  emit_loop_body(c, body, b, indent + 1);
  emit_indent(b, indent); buf_puts(b, "}\n");
}

/* Is `t` a temp's name (`_t12`): a receiver hoist_loop_recv bound ahead
   of the loop, which no pass assigns again? */
static int iter_text_is_temp(const char *t) {
  return t && t[0] == '_' && t[1] == 't' && t[2] >= '0' && t[2] <= '9' && strspn(t + 2, "0123456789") == strlen(t + 2);
}
/* The element _t<t> of array node `arr`, bound to a block parameter of a
   loop hcv_begin is versioning: the element in place (hc_cob_entry_of), an
   oint lifted for a slot that holds one, as the first of the two forms. 1
   when it opened them: the caller writes the read as it was, then
   hc_cob_mark(b, 2). */
static int iter_cob_open(Compiler *c, int arr, int oint_slot, TyKind ek, int t, Buf *b) {
  char d[48];
  if (!hc_cob_entry_of(c, arr, d, sizeof d)) return 0;
  hc_cob_mark(b, 0);
  if (oint_slot) buf_printf(b, "%s(%s[_t%d])", oint_of(ek), d, t);
  else buf_printf(b, "%s[_t%d]", d, t);
  hc_cob_mark(b, 1);
  return 1;
}

/* A native walk keeps a generator's feed and takes each_with_object's
   pair as one item. The proc path would spread the pair into two args. */
/* The proc of block, which a collector's each calls with each item
   (sp_enum_collector_each), into pb. A block shaped to take a step's
   values as one Array (enum_hop_yield_view's "args" view: `|*r|`, or the
   gathering parameter of a Symbol's block) takes them as the rest they
   were, gathered from the proc's arguments, where its one parameter read
   the item as that Array. */
static void emit_collector_proc(Compiler *c, int block, Buf *pb) {
  NodeTable *nt = (NodeTable *)c->nt;
  int rv = (int)nt_int(nt, block, "spa_restv", 0) - 1;
  int bp = rv >= 0 ? nt_ref(nt, block, "parameters") : -1;
  int pn = bp >= 0 && nt_kind(nt, bp) == NK_BlockParametersNode ? nt_ref(nt, bp, "parameters") : -1;
  int nr = 0; const int *rq = pn >= 0 ? nt_arr(nt, pn, "requireds", &nr) : NULL;
  if (nr != 1 || nt_ref(nt, pn, "rest") >= 0) { emit_proc_literal(c, block, pb); return; }
  int req = rq[0];
  nt_node_set_arr(nt, pn, "requireds", NULL, 0);
  nt_node_set_ref(nt, pn, "rest", rv);
  emit_proc_literal(c, block, pb);
  nt_node_set_ref(nt, pn, "rest", -1);
  nt_node_set_arr(nt, pn, "requireds", &req, 1);
}
static void emit_collector_test(Buf *b, int op, int walk) {
  buf_printf(b, "if (_t%d != -1", op);
  if (walk) buf_printf(b, " && _t%d != SP_ENUM_GEN_OP && _t%d != SP_ENUM_EWO_OP", op, op);
  buf_puts(b, ") ");
}

/* emit_iteration_stmt_body's Array#each_with_index, zip with a block, and
   each / each_pair on a poly value dispatched at run time (answers 1
   emitted, 0 declined, -1 to go on) */
static int iter_ewi_zip_poly_arms(Compiler *c, int id, Buf *b, int indent, const NodeTable *nt, int block, const char *name, int recv, int body, const char *p0_orig, const char *p0, TyKind rt) {
  const IterNameRow *row = iter_method_find(name);
  uint8_t op = row ? row->op : ITER_OP_NONE;
  /* array.each_with_index { |x, i| ... } */
  if (op == ITER_OP_EACH_WITH_INDEX && (ty_is_array(rt) || ty_is_obj_array(rt))) {
    const char *k = array_iter_kind(rt);
    if (!k) return 0;
    const char *p1 = block_param_name(c, block, 1); if (p1) p1 = rename_local(p1);
    int t = ++g_tmp;
    Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, recv, &rb);
    hoist_loop_recv(c, rt, &rb, b, indent);
    Scope *cs_ewi = comp_scope_of(c, id);
    LocalVar *clv_ewi_p1 = (p1 && cs_ewi) ? scope_local(cs_ewi, p1) : NULL;
    LocalVar *clv_ewi_p0 = (p0 && cs_ewi) ? scope_local(cs_ewi, p0) : NULL;
    TyKind ewi_et = ty_array_elem(rt);
    int p0_box_poly = clv_ewi_p0 && clv_ewi_p0->type == TY_POLY && ewi_et != TY_POLY;
    int p1_box_poly = clv_ewi_p1 && clv_ewi_p1->type == TY_POLY;
    /* Save outer variables before loop */
    int ts_p0 = 0, ts_p1 = 0;
    if (p0 && clv_ewi_p0) ts_p0 = emit_shadow_save(c, clv_ewi_p0, p0, b, indent);
    if (p1 && clv_ewi_p1) ts_p1 = emit_shadow_save(c, clv_ewi_p1, p1, b, indent);
    /* the element and other arrays read at the index, in place (hcv_begin):
       every pass's index lies below the receiver's length */
    char etrip[160]; snprintf(etrip, sizeof etrip, "sp_%sArray_length(%s)", k, rb.p ? rb.p : "NULL");
    char ebic[300]; snprintf(ebic, sizeof ebic, "lv_%s", p1 ? p1 : "");
    void *hcv = hcv_begin(c, id, body, block, p1 ? block_param_name(c, block, 1) : NULL, p1 ? ebic : NULL, etrip,
                          iter_text_is_temp(rb.p) ? -1 : recv, 1, &b);
    emit_indent(b, indent);
    buf_printf(b, "for (sp_int _t%d = 0; _t%d < sp_%sArray_length(", t, t, k);
    buf_puts(b, rb.p); buf_printf(b, "); _t%d++) {\n", t);
    /* an unused parameter is pruned by liveness and has no declaration, so
       binding it would name an undeclared C variable (#3853) */
    { Scope *ewsc = comp_scope_of(c, block);
      const char *p0o = block_param_name(c, block, 0);
      if (p0 && (!ewsc || !p0o || !scope_local(ewsc, p0o))) p0 = NULL;
      const char *p1o = block_param_name(c, block, 1);
      if (p1 && (!ewsc || !p1o || !scope_local(ewsc, p1o))) p1 = NULL; }
    if (p0) {
      emit_indent(b, indent + 1);
      if (p0_box_poly) {
        char src[512]; typed_elem_getf(src, sizeof src, rt, k, "%s, _t%d", rb.p ? rb.p : "NULL", t);
        buf_printf(b, "lv_%s = ", p0); emit_boxed_elem_read(c, ewi_et, src, b); buf_puts(b, ";\n");
      }
      else {
        int o0 = (sp_streq(k, "Int") || sp_streq(k, "Float")) && block_param_slot_is_oint(c, block, 0);
        /* an oint slot reads the element with its nil (oget) */
        /* (one representation: the element into a slot of either face) */
        if (sp_streq(k, "Str")) {
          Scope *ewsc2 = comp_scope_of(c, block);
          const char *p0o2 = block_param_name(c, block, 0);
          LocalVar *ewlv = (ewsc2 && p0o2) ? scope_local(ewsc2, p0o2) : NULL;
          int dh = repr_of_slot(c, clv_ewi_p0 ? clv_ewi_p0 : ewlv).handle;
          buf_printf(b, "lv_%s = %ssp_StrArray_get_e(", p0, str_handle_face_open(dh));
          buf_puts(b, rb.p); buf_printf(b, ", _t%d)%s;\n", t, str_handle_face_close(dh));
        }
        else {
        buf_printf(b, "lv_%s = ", p0);
        int cob = iter_cob_open(c, recv, o0, ewi_et, t, b);
        buf_printf(b, "sp_%sArray_%s(", k, o0 ? "oget" : "get");
        buf_puts(b, rb.p); buf_printf(b, ", _t%d)", t);
        if (cob) hc_cob_mark(b, 2);
        buf_puts(b, ";\n");
        }
      }
    }
    if (p1) {
      emit_indent(b, indent + 1);
      if (p1_box_poly) buf_printf(b, "lv_%s = sp_box_int(_t%d);\n", p1, t);
      else buf_printf(b, "lv_%s = _t%d;\n", p1, t);
    }
    /* splat-only block packs BOTH yielded values: [element, index] */
    if (!p0 && !p1 && block_rest_name(c, block) && *block_rest_name(c, block)) {
      Buf rr = {0};
      emit_local_ref(c, block, block_rest_name(c, block), &rr);
      emit_indent(b, indent + 1);
      /* assign the prologue-declared, slot-rooted rest local (see
         emit_iter_bind_rest) rather than shadow-declaring a fresh one */
      buf_printf(b, "%s = sp_PolyArray_new();\n", rr.p);
      char rsrc[512]; typed_elem_getf(rsrc, sizeof rsrc, rt, k, "%s, _t%d", rb.p ? rb.p : "NULL", t);
      emit_indent(b, indent + 1);
      buf_printf(b, "sp_PolyArray_push(%s, ", rr.p);
      emit_boxed_elem_read(c, ewi_et, rsrc, b);
      buf_puts(b, ");\n");
      emit_indent(b, indent + 1);
      buf_printf(b, "sp_PolyArray_push(%s, sp_box_int(_t%d));\n", rr.p, t);
      free(rr.p);
    }
    emit_loop_body(c, body, b, indent + 1);
    emit_indent(b, indent); buf_puts(b, "}\n");
    hcv_end(c, hcv, indent);
    /* Restore outer variables */
    if (p0 && ts_p0 > 0) { emit_indent(b, indent); buf_printf(b, "lv_%s = _t%d;\n", p0, ts_p0); }
    if (p1 && ts_p1 > 0) { emit_indent(b, indent); buf_printf(b, "lv_%s = _t%d;\n", p1, ts_p1); }
    free(rb.p);
    return 1;
  }

  /* array.zip(other) { |a, b| ... } -- block form, returns nil */
  /* (an Array of one class, narrow_object_arrays, is walked as a typed one:
     its element read as its sp_X *, nil past its end) */
  if (is_zip_name(name) && (ty_is_array(rt) || ty_is_obj_array(rt) || rt == TY_POLY) && block >= 0) {
    int zargc; const int *zargv = nt_call_args(nt, id, &zargc);
    /* The receiver, too, can be an array only at run time (a row read out of a
       poly table): walk it through the boxed accessors. Without this the call
       fell to the runtime dispatch, which has no zip arm at all. */
    int recv_poly = !ty_is_array(rt) && !ty_is_obj_array(rt);
    const char *k = recv_poly ? "Poly" : array_iter_kind(rt);
    int zsplat = nt_argv_has_splat(nt, zargv, zargc);
    if (k && (zargc != 1 || zsplat)) {
      emit_zip_many_block(c, recv, block, body, zargv, zargc, p0, b, indent);
      return 1;
    }
    if (k && zargc == 1 && zargv) {
      TyKind a0t = repr_as_ty(c, zargv[0]);
      int a0_typed = ty_is_array(a0t) || ty_is_obj_array(a0t);
      const char *k2 = a0_typed ? array_iter_kind(a0t) : NULL;
      /* The other operand may be an array only at run time (a poly element of
         a table of rows). Read it through the boxed accessor rather than
         handing an sp_RbVal to the typed one. */
      int arg_poly = (k2 == NULL);
      if (!k2) k2 = k;
      TyKind et = recv_poly ? TY_POLY : ty_array_elem(rt);
      TyKind et2 = a0_typed ? ty_array_elem(a0t) : (arg_poly ? TY_POLY : et);
      const char *p1n_orig = block_param_name(c, block, 1), *p1n = p1n_orig ? rename_local(p1n_orig) : NULL;
      int t = ++g_tmp;
      Buf rb; memset(&rb, 0, sizeof rb);
      if (recv_poly) emit_boxed(c, recv, &rb); else emit_expr(c, recv, &rb);
      Buf ob; memset(&ob, 0, sizeof ob);
      if (recv_poly) {
        int trz = ++g_tmp;
        emit_indent(b, indent);
        emit_root_rbval(b, trz, rb.p, "\n");
        free(rb.p); memset(&rb, 0, sizeof rb);
        buf_printf(&rb, "_t%d", trz);
        /* Arguments run before method lookup can reject the receiver. Keep
           an operand's own prelude after the receiver snapshot too. */
        Buf *pre = g_pre;
        g_pre = b;
        if (arg_poly) emit_boxed(c, zargv[0], &ob); else emit_expr(c, zargv[0], &ob);
        g_pre = pre;
        hoist_loop_recv_as(c, arg_poly ? TY_POLY : a0t, &ob, b, indent,
                           !arg_poly && !hcv_node_stable(c, body, block, zargv[0]));
        emit_indent(b, indent);
        buf_printf(b, "if (_t%d.tag != SP_TAG_OBJ || !SP_IS_BUILTIN_ARRAY(_t%d.cls_id)) _t%d = sp_box_poly_array(sp_poly_enum_recv_arr(_t%d, \"zip\"));\n", trz, trz, trz, trz);
      }
      else {
        if (arg_poly) emit_boxed(c, zargv[0], &ob); else emit_expr(c, zargv[0], &ob);
        /* (a receiver or operand the block may rebind is read once: the
           walk is over the objects the call was made with) */
        hoist_loop_recv_as(c, rt, &rb, b, indent, !hcv_node_stable(c, body, block, recv));
        if (a0_typed) hoist_loop_recv_as(c, a0t, &ob, b, indent, !hcv_node_stable(c, body, block, zargv[0]));
      }
      /* An operand that is no typed array is taken as CRuby's block zip
         takes it, once ahead of the walk (sp_zip_block_arg, as
         emit_zip_many_block does): an Array's first n elements, n the
         receiver's length, a Range as it is, a Hash's pairs, an
         Enumerator's first n values. Its element is then read as
         sp_zip_block_row reads it: nil past its end or past n. */
      int tzn = 0;
      if (arg_poly) {
        int tz = ++g_tmp;
        tzn = ++g_tmp;
        emit_indent(b, indent);
        if (recv_poly) buf_printf(b, "sp_int _t%d = sp_poly_arr_len(%s);\n", tzn, rb.p ? rb.p : "sp_box_nil()");
        else buf_printf(b, "sp_int _t%d = sp_%sArray_length(%s);\n", tzn, k, rb.p ? rb.p : "NULL");
        emit_indent(b, indent);
        emit_root_rbvalf(b, tz, "\n", "sp_zip_block_arg(%s, _t%d)", ob.p ? ob.p : "sp_box_nil()", tzn);
        free(ob.p); memset(&ob, 0, sizeof ob);
        buf_printf(&ob, "_t%d", tz);
      }
      Scope *zs = comp_scope_of(c, id);
      /* (the locals by their own names: an inlined frame renames a method's locals, the
         forwarded-callable desugar's lowered parameters among them, and the scope holds the originals) */
      LocalVar *zlv0 = (p0_orig && zs) ? scope_local(zs, p0_orig) : NULL;
      LocalVar *zlv1 = (p1n_orig && zs) ? scope_local(zs, p1n_orig) : NULL;
      int zs0 = 0, zs1 = 0;
      if (p0 && zlv0) zs0 = emit_shadow_save(c, zlv0, p0, b, indent);
      if (p1n && zlv1) zs1 = emit_shadow_save(c, zlv1, p1n, b, indent);
      /* both arrays' elements in place (hcv_begin): the walk's count lies
         below the receiver's length */
      void *hcv = NULL;
      if (!recv_poly && !arg_poly) {
        char ztrip[SP_NAMES_BUF]; snprintf(ztrip, sizeof ztrip, "sp_%sArray_length(%s)", k, rb.p ? rb.p : "NULL");
        hcv = hcv_begin(c, id, body, block, NULL, NULL, ztrip, iter_text_is_temp(rb.p) ? -1 : recv, 1, &b);
      }
      emit_indent(b, indent);
      if (recv_poly)
        buf_printf(b, "for (sp_int _t%d = 0; _t%d < sp_poly_arr_len(%s); _t%d++) {\n",
                   t, t, rb.p ? rb.p : "sp_box_nil()", t);
      else
        buf_printf(b, "for (sp_int _t%d = 0; _t%d < sp_%sArray_length(%s); _t%d++) {\n",
                   t, t, k, rb.p ? rb.p : "NULL", t);
      if (p0 && zlv0 && !p1n) {
        /* SOLO param: the boxed [e1, e2] tuple (two params auto-splat it) */
        int tpz = ++g_tmp;
        char s1[512], s2[512];
        if (recv_poly) snprintf(s1, sizeof s1, "sp_poly_arr_get(%s, _t%d)", rb.p ? rb.p : "sp_box_nil()", t);
        else typed_elem_getf(s1, sizeof s1, rt, k, "%s, _t%d", rb.p ? rb.p : "NULL", t);
        if (arg_poly) snprintf(s2, sizeof s2, "(_t%d < _t%d && _t%d < sp_poly_arr_len_ex(%s) ? sp_poly_each_elem(%s, _t%d) : sp_box_nil())",
                               t, tzn, t, ob.p, ob.p, t);
        else typed_elem_getf(s2, sizeof s2, a0t, k2, "%s, _t%d", ob.p ? ob.p : "NULL", t);
        emit_indent(b, indent + 1);
        buf_printf(b, "lv_%s = ({ sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d); ", p0, tpz, tpz);
        Buf bx; memset(&bx, 0, sizeof bx);
        emit_boxed_elem_read(c, et, s1, &bx);
        buf_printf(b, "sp_PolyArray_push(_t%d, %s); ", tpz, bx.p ? bx.p : ""); free(bx.p);
        memset(&bx, 0, sizeof bx);
        /* a number argument shorter than the receiver pads with nil */
        if (!arg_poly && oint_kind(et2) && ob.p)
          buf_printf(&bx, "%s(sp_%sArray_oget(%s, _t%d))", oint_box(et2), k2, ob.p, t);
        else emit_boxed_text(c, et2, s2, &bx);
        buf_printf(b, "sp_PolyArray_push(_t%d, %s); ", tpz, bx.p ? bx.p : ""); free(bx.p);
        buf_printf(b, "sp_box_poly_array(_t%d); });\n", tpz);
      }
      else if (p0 && zlv0) {
        char src[512];
        if (recv_poly) snprintf(src, sizeof src, "sp_poly_arr_get(%s, _t%d)", rb.p ? rb.p : "sp_box_nil()", t);
        else typed_elem_getf(src, sizeof src, rt, k, "%s, _t%d", rb.p ? rb.p : "NULL", t);
        emit_indent(b, indent + 1); buf_printf(b, "lv_%s = ", p0);
        int ox = !recv_poly && oint_kind(et) && slot_is_oint(zlv0);
        int cobx = hcv && (ox || zlv0->type == et) && iter_cob_open(c, recv, ox, et, t, b);
        if (ox)
          buf_printf(b, "sp_%sArray_oget(%s, _t%d)", k, rb.p ? rb.p : "NULL", t);
        else emit_zip_block_param(c, zlv0->type, et, src, b);
        if (cobx) hc_cob_mark(b, 2);
        buf_puts(b, ";\n");
      }
      if (p1n && zlv1 && ob.p) {
        char src2[512];
        if (arg_poly) snprintf(src2, sizeof src2, "(_t%d < _t%d && _t%d < sp_poly_arr_len_ex(%s) ? sp_poly_each_elem(%s, _t%d) : sp_box_nil())",
                               t, tzn, t, ob.p, ob.p, t);
        else typed_elem_getf(src2, sizeof src2, a0t, k2, "%s, _t%d", ob.p, t);
        emit_indent(b, indent + 1); buf_printf(b, "lv_%s = ", p1n);
        /* below the receiver's length, which the loop tested the argument
           reaches, its element in place (hcv_begin) */
        int oy = !arg_poly && oint_kind(et2) && slot_is_oint(zlv1);
        int coby = hcv && (oy || zlv1->type == et2) && iter_cob_open(c, zargv[0], oy, et2, t, b);
        /* a number argument shorter than the receiver pads with nil: read
           with its nil into a boxed or nil-holding param */
        if (!arg_poly && oint_kind(et2) && (zlv1->type == TY_POLY || slot_is_oint(zlv1))) {
          char hd[48], hl[48], hw[48], hr[48];
          if (zlv1->type == TY_POLY) buf_printf(b, "%s(sp_%sArray_oget(%s, _t%d))", oint_box(et2), k2, ob.p, t);
          /* below the nil-free length of the header the loop's region
             holds (_hcr), the element, with no test of its own (as a
             while's read is); past it, oget's nil */
          else if (hc_array(c, zargv[0], et2 == TY_FLOAT, hd, hl, hw, sizeof hd)) {
            hc_read_len(hd, hr, sizeof hr);
            buf_printf(b, "SP_LIKELY(_t%d < %s) ? %s(%s[_t%d]) : sp_%sArray_oget(%s, _t%d)",
                       t, hr, oint_of(et2), hd, t, k2, ob.p, t);
          }
          else buf_printf(b, "sp_%sArray_oget(%s, _t%d)", k2, ob.p, t);
        }
        else emit_zip_block_param(c, zlv1->type, et2, src2, b);
        if (coby) hc_cob_mark(b, 2);
        buf_puts(b, ";\n");
      }
      emit_loop_body(c, body, b, indent + 1);
      emit_indent(b, indent); buf_puts(b, "}\n");
      hcv_end(c, hcv, indent);
      if (p0 && zs0 > 0) { emit_indent(b, indent); buf_printf(b, "lv_%s = _t%d;\n", p0, zs0); }
      if (p1n && zs1 > 0) { emit_indent(b, indent); buf_printf(b, "lv_%s = _t%d;\n", p1n, zs1); }
      free(rb.p); free(ob.p);
      return 1;
    }
  }

  /* poly_val.each { |v| ... }: runtime-dispatch over a boxed array or hash.
     Not where the program defines the name on Array or Hash (`class Array;
     def each`): the walk never reaches that method, and the dispatch picks
     it or the builtin by the value's class. Nor where it defines #each on Range: a boxed Range walks it. */
  if (row && (row->flags & ITF_POLY_EACH_WALK) &&
      rt == TY_POLY && block >= 0 && an_poly_builtin_owner(c, id, name) < 0 &&
      !(is_each_name(name) && an_builtin_reopen_owner(c, id, CORE_RANGE, name) >= 0)) {
    /* each/each_pair walk the elements (sp_poly_each_elem renders a hash
       entry as a boxed [k, v] pair); each_value/each_key bind one half of
       that pair (the receiver is a hash when these names dispatch);
       each_with_index binds the whole element plus the loop index (no splat). */
    int pv_half = (op == ITER_OP_EACH_VALUE) ? 1 :
                  (op == ITER_OP_EACH_KEY) ? 0 : -1;
    int is_ewi = (op == ITER_OP_EACH_WITH_INDEX);
    int is_rev = (op == ITER_OP_REVERSE_EACH);
    /* the value form's answer (emit_iter_value_expr): an `each` reads it
       from the walk it ran, so a generator's body runs once */
    int twres = is_each_name(name) ? g_enum_walk_res : 0;
    if (twres) g_enum_walk_res = 0;
    int ta = ++g_tmp, tn = ++g_tmp, ti = ++g_tmp;
    Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, recv, &rb);
    emit_indent(b, indent); buf_printf(b, "sp_RbVal _t%d = %s;\n", ta, rb.p ? rb.p : "sp_box_nil()"); free(rb.p);
    /* Root the boxed receiver so a GC fired by the loop body doesn't free a
       freshly-built collection held only by this temp. */
    emit_indent(b, indent); buf_printf(b, "SP_GC_ROOT_RBVAL(_t%d);\n", ta);
    /* a Class value in the slot (`@k = K; @k.each { }`, each a method of K's
       singleton class): the class-side arms of the poly dispatch take it,
       the block hoisted as a proc, and the walk below is the other kinds'.
       The walk's check raised NoMethodError for the class (#12861). */
    int clsw = 0, sv_cls_skip = g_cg.fn.cls_tag_skip, cls_res = 0;
    { int ncc = 0; comp_cmethod_candidates(c, name, &ncc);
      if (ncc > 0 && g_cg.fn.cls_tag_skip != id) {
        int trc = cls_res = ++g_tmp;
        /* the call's positional arguments, boxed, for the class-side arms
           (`@k.each(10) { }`): they were passed none, and the method saw
           its defaults (nil), or raised ArgumentError */
        int cargc = 0, catmp[8]; TyKind catty[8];
        Buf ab; memset(&ab, 0, sizeof ab);
        { int an = 0; const int *av = nt_call_args(nt, id, &an);
          if (an > 0 && an <= 8 && nt_call_args_plain(nt, id))
            for (int a = 0; a < an; a++) {
              catmp[a] = ++g_tmp; catty[a] = TY_POLY;
              emit_root_boxed_node(c, av[a], catmp[a], "\n", &ab);
              cargc++;
            } }
        Buf pb; memset(&pb, 0, sizeof pb);
        if (emit_poly_cls_value_prearm(c, id, name, cargc, cargc ? catmp : NULL, cargc ? catty : NULL, NULL, NULL, NULL,
                                       ta, trc, TY_POLY, -1, &pb)) {
          if (ab.p) { emit_indent(b, indent); buf_puts(b, ab.p); }
          emit_indent(b, indent); buf_printf(b, "sp_RbVal _t%d = sp_box_nil(); (void)_t%d;\n", trc, trc);
          emit_indent(b, indent); buf_puts(b, pb.p ? pb.p : ""); buf_puts(b, "{\n");
          clsw = 1;
        }
        free(pb.p); free(ab.p);
      }
    }
    /* inside an Enumerable definition the walk of its own receiver reports
       the method called (enum_walk_name) */
    const char *wn = enum_walk_name(c, id, recv, name);
    int memo_walk = is_with_object_alias(wn);
    emit_indent(b, indent); emit_poly_iter_obj_reject_as(c, id, ta, name, wn, b);
    emit_indent(b, indent); emit_poly_iter_obj_normalize(c, id, ta, b);
    emit_walk_arity_raise(c, id, recv, name, ta, indent, b);
    /* a boxed Dir walks its entries under `each` (sp_poly_block_iter_check);
       only a program that names Dir can hold one, so any other keeps the
       plain check and its generated C, and so does one that defines an
       `each` of its own, which a reopened Dir could answer */
    const char *chk = is_each_name(wn) && an_program_makes_dir(c) && !an_user_recv_defines_method(c, "each")
                      ? "sp_poly_block_iter_check" : "sp_poly_iter_check";
    /* a blockless collector's Enumerator (`[1, 2].map`) answers what the
       collector answers, which the walk below does not compute: its each
       takes the block as a proc, run by the collector on the Enumerator's
       source (sp_enum_collector_each). Only a program that makes one has
       the arm, and analysis celled the block's captures for it. */
    int coll = an_each_collector_arm(c, id) && repr_of(c, recv).as_ty == TY_POLY;
    if (coll) {
      int top = ++g_tmp, tproc = ++g_tmp;
      Buf pb; memset(&pb, 0, sizeof pb); emit_collector_proc(c, block, &pb);
      emit_indent(b, indent); buf_printf(b, "int _t%d = sp_enum_collector_op(_t%d);\n", top, ta);
      emit_indent(b, indent);
      emit_collector_test(b, top, memo_walk);
      buf_printf(b, "{ sp_Proc *_t%d = %s; SP_GC_ROOT(_t%d); ", tproc, pb.p ? pb.p : "NULL", tproc);
      if (twres) buf_printf(b, "_t%d = ", twres);
      buf_printf(b, "sp_enum_collector_each(_t%d, _t%d, _t%d); }\n", ta, top, tproc);
      emit_indent(b, indent); buf_puts(b, "else {\n");
      free(pb.p);
    }
    /* (a beginless Integer Range's reverse_each counts down from its end until the block breaks: it walks as the
       Range from that end down to the least Integer the walk can count, which is not made into an array) */
    int trev = 0;
    if (is_rev) {
      trev = ++g_tmp;
      emit_indent(b, indent); buf_printf(b, "int _t%d = sp_poly_rev_beginless(&_t%d);\n", trev, ta);
      emit_indent(b, indent); buf_printf(b, "if (!_t%d) ", trev);
    }
    else emit_indent(b, indent);
    buf_printf(b, "%s(_t%d, \"%s\");\n", chk, ta, wn);
    /* `each { |x| }` over an Enumerator yielding several values in a step
       binds x the first of them; the builtins/ walks (`each { |x| yield x }`)
       hand the step on whole */
    int tpair = 0, forwarded_pair = 0, forwarded_item = 0;
    int gather = block_binds_gathered(c, block);
    {
      Scope *ss = comp_scope_of(c, id);
      const char *sn = ss ? ss->name : NULL;
      const char *rest = block_rest_name(c, block);
      if (op == ITER_OP_EACH &&
          ((p0 && !block_param_name(c, block, 1) && !(rest && *rest)) || block_lone_rest(c, block) || gather) &&
          !(sn && strncmp(sn, "__enum", 6) == 0 && (an_enum_walk_scope(c, ss) || nt_str(nt, id, "written_name")))) {
        tpair = ++g_tmp;
        emit_indent(b, indent); buf_printf(b, "int _t%d = sp_poly_yields_pair(_t%d);\n", tpair, ta);
      }
      if (builtin_yield_self_pair(c, id, &forwarded_item) == TY_POLY) {
        forwarded_pair = ++g_tmp;
        emit_indent(b, indent);
        buf_printf(b, "int _t%d = sp_poly_yields_pair(_t%d);\n", forwarded_pair, ta);
      }
    }
    /* an Enumerator (or a String Range) has no element read of its own: walk
       the items it yields, so a Ruby-defined Enumerable method (find, count,
       each_with_object, ...) over a boxed one saw no elements. A generator
       is walked one item ahead, so a block that breaks out stops an endless
       one; reverse_each needs them all first, and a user Enumerable's are
       read as its to_a answers them (sp_poly_enum_chk, its #each unless the
       class has a to_a of its own), its object having no length or element
       read of its own. */
    emit_indent(b, indent);
    if (is_rev)
      buf_printf(b, "if (!_t%d) _t%d = sp_poly_iter_subject(sp_poly_enum_chk(_t%d, \"%s\"));\n", trev, ta, ta, wn);
    else
      buf_printf(b, "_t%d = sp_poly_iter_walk(_t%d);\n", ta, ta);
    /* (a generator's walk is closed however the block leaves it, as the typed walk's is) */
    PolyWalkRegion region = { 0 };
    if (!is_rev) region = emit_poly_walk_open(c, b, indent);
    emit_indent(b, indent); buf_printf(b, "sp_int _t%d = sp_poly_arr_len_ex(_t%d);\n", tn, ta);
    int npp_poly = 0; while (block_param_name(c, block, npp_poly)) npp_poly++;
    int thash = 0, titer = 0, walk_key = 0;
    /* `each { |pair| }`: the same walk, the entry bound whole */
    int whole = p0 && npp_poly == 1 && pv_half < 0 && !is_rev && !is_ewi && !gather &&
                (op == ITER_OP_EACH || op == ITER_OP_EACH_PAIR) && !block_lone_rest(c, block);
    /* (and each_key / each_value of one parameter: a block that deletes the entry it is given walks on
       through the rest, as the typed walk does) */
    if (!is_ewi && !gather && ((npp_poly >= 2 && (op == ITER_OP_EACH || op == ITER_OP_EACH_PAIR)) ||
                               (npp_poly == 1 && pv_half >= 0 && !tpair && !block_lone_rest(c, block)) || whole)) {
      thash = ++g_tmp;
      emit_indent(b, indent);
      buf_printf(b, "int _t%d = _t%d.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(_t%d.cls_id);\n", thash, ta, ta);
    }
    emit_indent(b, indent);
    if (is_rev)
      /* (stepping from the length the block leaves, as the typed walk does) */
      buf_printf(b, "for (sp_int _t%d = _t%d - 1; _t%d >= 0; _t%d = (_t%d < sp_poly_arr_len_ex(_t%d) ? _t%d : sp_poly_arr_len_ex(_t%d)) - 1) {\n",
                 ti, tn, ti, ti, ti, ta, ti, ta);
    else
      /* the length is read again every turn, as the typed loops read theirs:
         a block that shrinks the receiver (`a.clear`, `a.pop`) stops the
         walk where the array now ends, where the hoisted count walked on
         past it and yielded nils, and one that grows it is followed (every
         Ruby-defined Enumerable method iterates through this loop on a
         boxed receiver) */
    {
      /* a Hash that grows past its starting size raises at the step, as
         the typed loops' check does, where reading the length again
         walked on through each new key without end */
      int th = thash ? thash : ++g_tmp;
      if (thash) {
        walk_key = ++g_tmp;
        emit_root_rbval(b, walk_key, NULL, "\n");
      }
      else
        buf_printf(b, "int _t%d = _t%d.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(_t%d.cls_id);\n", th, ta, ta);
      /* (in a buffer that grows: a fixed one cut the text short once the two temp numbers passed some 10
         digits, `_t1102682 = ... : sp_poly_recur_sav;` in a large method) */
      Buf hp = {0};
      buf_printf(&hp, "_t%d ? sp_poly_recur_push(SP_POLY_RECUR_HASH_ITER, _t%d.v.p, NULL) : sp_poly_recur_save()", th, ta);
      titer = emit_hash_iter_push(hp.p, b, indent);
      free(hp.p);
      emit_indent(b, indent);
      /* A callback may delete the current entry and any number of
         earlier ones. Walk original keys, reading only surviving values.
         The Array arm still follows its live length. */
      if (thash) {
        buf_printf(b, "sp_hash_cursor _cur%d = {0}; SP_GC_ROOT(_cur%d.hashes);"
                      " sp_PolyArray *_keys%d = _t%d ? sp_hash_snapshot_begin(_t%d, &_cur%d) : NULL;"
                      " SP_GC_ROOT(_keys%d);\n", ti, ti, ti, thash, ta, ti, ti);
        emit_indent(b, indent);
        buf_printf(b, "for (sp_int _t%d = 0; _t%d < (_t%d ? sp_PolyArray_length(_keys%d) : sp_poly_arr_len_ex(_t%d)); _t%d++) {\n",
                   ti, ti, thash, ti, ta, ti);
      }
      else
        buf_printf(b, "for (sp_int _t%d = 0; _t%d < sp_poly_arr_len_ex(_t%d); ({ if (_t%d && sp_poly_arr_len_ex(_t%d) > _t%d)"
                      " sp_raise_cls(\"RuntimeError\", \"can't add a new key into hash during iteration\"); _t%d++; })) {\n",
                   ti, ti, ta, th, ta, tn, ti);
    }
    /* multi-param: auto-splat each poly element into params. Ruby splats only
       when the element is itself an Array (sp_poly_each_elem already renders a
       hash pair as a 2-element array, so |k, v| over a hash still splats); a
       non-array element binds param 0 with the rest nil. */
    int item_empty_tmp = 0;
    if (is_ewi) {
      /* each_with_index { |v, i| }: bind param 0 to the WHOLE element (never
         splatting a nested array, unlike `each`) and param 1 to the loop index;
         any further params bind to nil each iteration. Every binding is gated on
         the param actually being a declared local -- an UNUSED block param is
         pruned by liveness (scope_local returns NULL and no `lv_<name>` is
         declared), so emitting an assignment to it would reference an undeclared
         C identifier. This mirrors the `each` sibling, which binds only live
         params. */
      Scope *ews = comp_scope_of(c, block);
      const char *e0_orig = block_param_name(c, block, 0);
      LocalVar *e0lv = (e0_orig && ews) ? scope_local(ews, e0_orig) : NULL;
      if (e0lv) {
        TyKind e0t = e0lv->type != TY_UNKNOWN ? e0lv->type : TY_POLY;
        char esrc[64]; snprintf(esrc, sizeof esrc, "sp_poly_each_elem(_t%d, _t%d)", ta, ti);
        emit_indent(b, indent + 1);
        emit_block_param_from_boxed(c, rename_local(e0_orig), e0t, esrc, e0lv, b);
      }
      const char *i1_orig = block_param_name(c, block, 1);
      LocalVar *i1lv = (i1_orig && ews) ? scope_local(ews, i1_orig) : NULL;
      if (i1lv) {
        TyKind i1t = i1lv->type != TY_UNKNOWN ? i1lv->type : TY_POLY;
        emit_indent(b, indent + 1);
        if (i1t == TY_POLY) buf_printf(b, "lv_%s = sp_box_int(_t%d);\n", rename_local(i1_orig), ti);
        /* (a slot that may hold nil, which the block's other caller can
           leave there, takes the index as its Integer) */
        else if (slot_is_oint(i1lv)) buf_printf(b, "lv_%s = sp_oint_of(_t%d);\n", rename_local(i1_orig), ti);
        else buf_printf(b, "lv_%s = _t%d;\n", rename_local(i1_orig), ti);
      }
      for (int pj = 2; pj < npp_poly; pj++) {
        const char *pnj = block_param_name(c, block, pj);
        LocalVar *pjlv = (pnj && ews) ? scope_local(ews, pnj) : NULL;
        if (!pjlv) continue;
        TyKind pjt = pjlv->type != TY_UNKNOWN ? pjlv->type : TY_POLY;
        emit_indent(b, indent + 1);
        buf_printf(b, "lv_%s = ", rename_local(pnj));
        emit_block_param_nil(c, pjt, b);
        buf_puts(b, ";\n");
      }
    }
    else if (thash && !whole) {
      emit_poly_hash_pair_or_splat(c, block, ta, ti, thash, walk_key, pv_half, b, indent);
      emit_transform_entry(c, block, NULL, ta, ti, b, indent + 1);
    }
    else if (npp_poly >= 2 && !gather) {
      int telem = ++g_tmp;
      emit_indent(b, indent + 1);
      buf_printf(b, "sp_RbVal _t%d = sp_poly_each_elem(_t%d, _t%d);\n", telem, ta, ti);
      emit_poly_auto_splat(c, block, telem, b, indent);
    }
    else if (pv_half < 0 && block_lone_rest(c, block)) {
      /* `each { |*r| }`: the element, a Hash entry's [k, v] pair included,
         is the one value the rest array holds; an Enumerator that yields
         several values per step gives them all */
      if (tpair) {
        emit_indent(b, indent + 1);
        emit_local_ref(c, block, block_rest_name(c, block), b);
        buf_printf(b, " = sp_yielded_args(_t%d, sp_poly_yield_step(_t%d, _t%d, _t%d, sp_poly_each_elem));\n", tpair, ta, ti, tpair);
      }
      else {
        char rsrc[64]; snprintf(rsrc, sizeof rsrc, "sp_poly_each_elem(_t%d, _t%d)", ta, ti);
        emit_iter_bind_rest(c, block, 0, TY_POLY, rsrc, b, indent + 1);
      }
    }
    else if (gather) {
      /* any other shape binds the step's values by the proc distribution:
         the element (a Hash entry's [k, v] pair), the half of the pair
         each_value / each_key yield, or every value an Enumerator's step
         yielded */
      char elem[96];
      if (tpair) snprintf(elem, sizeof elem, "sp_poly_yield_step(_t%d, _t%d, _t%d, sp_poly_each_elem)", ta, ti, tpair);
      else snprintf(elem, sizeof elem, "sp_poly_each_elem(_t%d, _t%d)", ta, ti);
      if (pv_half >= 0) {
        int tel = ++g_tmp;
        emit_indent(b, indent + 1);
        buf_printf(b, "sp_RbVal _t%d = %s;\n", tel, elem);
        emit_indent(b, indent + 1);
        buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && SP_IS_BUILTIN_ARRAY(_t%d.cls_id)) _t%d = sp_poly_arr_get(_t%d, %d);\n",
                   tel, tel, tel, tel, pv_half);
        snprintf(elem, sizeof elem, "_t%d", tel);
      }
      char vals[160];
      if (tpair) snprintf(vals, sizeof vals, "sp_yielded_args(_t%d, %s)", tpair, elem);
      else snprintf(vals, sizeof vals, "sp_yielded_args(0, %s)", elem);
      emit_boxed_step_binds(c, block, vals, b, indent + 1, 0);
    }
    else if (p0 && pv_half >= 0) {
      /* each_value / each_key: the element is a [k, v] pair; bind one half
         (a non-pair element binds itself, mirroring the splat fallback) */
      Scope *pvs = comp_scope_of(c, block);
      LocalVar *pvl = pvs ? scope_local(pvs, block_param_name(c, block, 0)) : NULL;
      TyKind pvt = (pvl && pvl->type != TY_UNKNOWN) ? pvl->type : TY_POLY;
      int tel = ++g_tmp;
      emit_indent(b, indent + 1);
      buf_printf(b, "sp_RbVal _t%d = sp_poly_each_elem(_t%d, _t%d);\n", tel, ta, ti);
      emit_indent(b, indent + 1);
      buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && SP_IS_BUILTIN_ARRAY(_t%d.cls_id)) _t%d = sp_poly_arr_get(_t%d, %d);\n",
                 tel, tel, tel, tel, pv_half);
      emit_indent(b, indent + 1);
      {
        char src[32]; snprintf(src, sizeof src, "_t%d", tel);
        emit_block_param_from_boxed(c, p0, pvt, src, pvl, b);
      }
    }
    else if (p0) {
      /* Coerce the boxed element to the block param's declared type: a param
         inferred as a concrete scalar (String from a would-be str_array whose
         producer actually diverged, #3147) must not take a raw sp_RbVal into a
         const char* slot. emit_block_param_from_boxed inserts the conversion. */
      Scope *e0s = comp_scope_of(c, block);
      LocalVar *e0lv = e0s ? scope_local(e0s, block_param_name(c, block, 0)) : NULL;
      TyKind e0t = (e0lv && e0lv->type != TY_UNKNOWN) ? e0lv->type : TY_POLY;
      char src[192], elem[96];
      snprintf(elem, sizeof elem, "sp_poly_each_elem(_t%d, _t%d)", ta, ti);
      if (whole) {
        /* a Hash's entry, by the key it had when the walk began: none where the block has deleted it */
        int ten = ++g_tmp;
        emit_indent(b, indent + 1);
        emit_root_rbval(b, ten, NULL, "\n");
        emit_indent(b, indent + 1);
        buf_printf(b, "if (_t%d) { _t%d = _keys%d->data[_t%d]; if (!sp_hash_snapshot_value(_t%d, &_cur%d, _t%d, &_t%d)) continue;"
                      " _t%d = sp_poly_entry_pair(_t%d, _t%d); }\n",
                   thash, walk_key, ti, ti, ta, ti, walk_key, ten, ten, walk_key, ten);
        int stepped = tpair ? tpair : forwarded_pair;
        emit_indent(b, indent + 1);
        if (stepped) buf_printf(b, "else _t%d = sp_poly_yield_step(_t%d, _t%d, _t%d, sp_poly_each_elem);\n", ten, ta, ti, stepped);
        else buf_printf(b, "else _t%d = %s;\n", ten, elem);
        snprintf(elem, sizeof elem, "_t%d", ten);
      }
      else if (tpair || forwarded_pair)
        snprintf(elem, sizeof elem, "sp_poly_yield_step(_t%d, _t%d, _t%d, sp_poly_each_elem)", ta, ti, tpair ? tpair : forwarded_pair);
      if (tpair) snprintf(src, sizeof src, "sp_yielded_first(_t%d, %s)", tpair, elem);
      else if (forwarded_pair && forwarded_item) {
        int traw = ++g_tmp;
        item_empty_tmp = ++g_tmp;
        emit_indent(b, indent + 1);
        emit_root_rbvalf(b, traw, "\n", "%s", elem);
        emit_indent(b, indent + 1);
        buf_printf(b, "int _t%d = sp_poly_is_empty_step(_t%d);\n", item_empty_tmp, traw);
        snprintf(src, sizeof src, "(_t%d ? sp_box_nil() : sp_enum_step_item(_t%d, _t%d))",
                 item_empty_tmp, forwarded_pair, traw);
      }
      else snprintf(src, sizeof src, "%s", elem);
      emit_indent(b, indent + 1);
      emit_block_param_from_boxed(c, p0, e0t, src, e0lv, b);
    }
    /* a paramless block (`each { ... }`) binds nothing; the loop still runs the
       body once per element for its side effect. A walker (a boxed
       Enumerator's or Dir's) is stepped to its next value by reading the
       element, so for one the element is still read: unread, the walk ends
       after the first. An Array or a Hash is not read, which would build a
       pair per Hash entry for nothing. */
    else {
      emit_indent(b, indent + 1);
      buf_printf(b, "if (sp_enum_is_walker(_t%d)) (void)sp_poly_each_elem(_t%d, _t%d);\n", ta, ta, ti);
    }
    /* the walk's value is read (twres): a generator's `y.yield` answers the
       block's value, as CRuby's each hands it back, so a step with no
       break, next or redo of its own runs as a value and feeds the walker
       its answer (the walk pulled the element; nil was fed before). A
       `x.n += 1` still written as one is a store with no value, kept where
       no y.yield reads the answer (cow_statement_dropped). A receiver the
       call plan proves holds no Enumerator has no generator to feed
       (cplan_block_value_ignored): the step runs as statements, its last
       call free to be a void one (an_unread_returns) */
    int last_bn = 0;
    const int *last_b = body >= 0 ? nt_arr(c->nt, body, "body", &last_bn) : NULL;
    int feed_walk = twres && !(last_bn > 0 && nt_kind(c->nt, last_b[last_bn - 1]) == NK_CallOperatorWriteNode) && block >= 0 && nt_kind(nt, block) == NK_BlockNode &&
                    !iter_step_needs_frame(c, block) && vp_first_jump(c->nt, body, VJ_BREAK) < 0 &&
                    !cplan_block_value_ignored(c, id);
    if (feed_walk) {
      Buf *sv_pre = g_pre; Buf sp = {0}, vb = {0};
      g_pre = &sp;
      IterStep st; emit_iter_step_open(c, block, 1, indent + 1, &st);
      int sv_ind = g_indent; g_indent = indent + 1;
      emit_iter_step_tail(c, &st, &vb);
      g_indent = sv_ind;
      g_pre = sv_pre;
      buf_puts(b, sp.p ? sp.p : "");
      emit_indent(b, indent + 1);
      buf_printf(b, "sp_poly_walk_feed(_t%d, %s);\n", ta, vb.p ? vb.p : "sp_box_nil()");
      free(sp.p); free(vb.p);
    }
    else { int sv_es = g_cg.loop.enum_item_empty_tmp;
      g_cg.loop.enum_item_empty_tmp = item_empty_tmp;
      emit_loop_body(c, body, b, indent + 1);
      g_cg.loop.enum_item_empty_tmp = sv_es; }
    emit_indent(b, indent); buf_puts(b, "}\n");
    if (titer) emit_hash_iter_pop(titer, b, indent);
    if (!is_rev) emit_poly_walk_close(c, &region, ta, b, indent);
    if (twres) {
      Buf ob; memset(&ob, 0, sizeof ob); emit_expr(c, recv, &ob);
      emit_indent(b, indent);
      buf_printf(b, "_t%d = sp_poly_each_walk_answer(%s, _t%d);\n", twres, ob.p ? ob.p : "sp_box_nil()", ta);
      free(ob.p);
    }
    if (coll) { emit_indent(b, indent); buf_puts(b, "}\n"); }
    if (clsw) {
      emit_indent(b, indent); buf_puts(b, "}\n"); g_cg.fn.cls_tag_skip = sv_cls_skip;
      /* the value of the call: the class method's answer where a class-side
         arm ran (`p @k.each(10) { |x| x }`), the walk's otherwise */
      if (twres) { emit_indent(b, indent); buf_printf(b, "if (_t%d.tag == SP_TAG_CLASS) _t%d = _t%d;\n", ta, twres, cls_res); }
    }
    return 1;
  }
  return -1;
}

int emit_hash_walk_begin(TyKind rt, int th, int ti, Buf *b, int indent) {
  char h[24]; snprintf(h, sizeof h, "_t%d", th);
  int len = ++g_tmp;
  (void)rt;
  emit_indent(b, indent);
  buf_printf(b, "sp_int _t%d = %s->len;\n", len, h);
  Buf guard = {0};
  buf_printf(&guard, "sp_poly_recur_push(SP_POLY_RECUR_HASH_ITER, %s, NULL)", h);
  int mark = emit_hash_iter_push(guard.p, b, indent);
  free(guard.p);
  emit_indent(b, indent);
  /* A valued next can continue directly to the increment. */
  buf_printf(b, "for (sp_int _t%d = 0; _t%d < SP_HLEN(%s); ", ti, ti, h);
  buf_printf(b, "({ if (%s->len > _t%d) sp_raise_hash_iter_add(); ", h, len);
  buf_printf(b, " _t%d = SP_HLEN(%s); _t%d = sp_poly_recur_stack[_t%d].hash_next; })) {\n", len, h, ti, mark);
  emit_indent(b, indent + 1);
  buf_printf(b, "sp_poly_recur_stack[_t%d].hash_next = _t%d + 1;\n", mark, ti);
  return mark;
}

void emit_hash_walk_end(int mark, Buf *b, int indent) {
  emit_indent(b, indent);
  buf_puts(b, "}\n");
  emit_hash_iter_pop(mark, b, indent);
}

static int iter_hash_arms(Compiler *c, Buf *b, int indent, int block, const char *name, int recv, int body, const char *p0, TyKind rt) {
  /* hash.each / each_pair { |k, v| ... } */
  if ((is_each_or_pair(name)) && ty_is_hash(rt)) {
    const char *hn = ty_hash_cname(rt);
    if (!hn) return 0;
    const char *p1 = block_param_name(c, block, 1); if (p1) p1 = rename_local(p1);
    int t = ++g_tmp;
    /* Hoist the receiver into one temp instead of splicing its text into the
       loop bound and every key/val access. When the receiver is an inlined
       block-method statement-expression (e.g. a Ruby-defined `group_by` that
       lowers to `({ ...produce hash... })`), re-emitting it per access both
       truncates into invalid C and re-runs its side effects. The temp is a
       root, as each_key's and each_value's hoist below already is: the loop
       reads its `len` as the bound on every turn and its `order` on every
       yield, and a receiver that is itself a temporary -- the hash a method
       call returned -- has no other holder while the block allocates. */
    int th = ++g_tmp;
    emit_indent(b, indent);
    buf_printf(b, "sp_%sHash *_t%d = ", hn, th);
    emit_expr(c, recv, b);
    buf_printf(b, "; SP_GC_ROOT(_t%d);\n", th);
    Buf rb; memset(&rb, 0, sizeof rb);
    buf_printf(&rb, "_t%d", th);
    int tm = emit_hash_walk_begin(rt, th, t, b, indent);
    if (rt == TY_POLY_POLY_HASH) emit_transform_entry(c, block, rb.p, 0, t, b, indent + 1);
    if (p0 && !p1) {
      /* a SOLO block param receives the boxed [k, v] PAIR (CRuby yields the
         pair as one argument; two params auto-splat it below) */
      int tpp = ++g_tmp;
      emit_indent(b, indent + 1);
      buf_printf(b, "lv_%s = ({ sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d); ", p0, tpp, tpp);
      if (rt == TY_POLY_POLY_HASH) {
        buf_printf(b, "sp_PolyArray_push(_t%d, %s->keys[%s->order[_t%d]]); ", tpp, rb.p, rb.p, t);
        buf_printf(b, "sp_PolyArray_push(_t%d, %s->vals[%s->order[_t%d]]); ", tpp, rb.p, rb.p, t);
      }
      else {
        char kx[256], vx[288];
        int vn = hash_int_vals_nil(c, recv, rt);
        snprintf(kx, sizeof kx, "%s->order[_t%d]", rb.p, t);
        snprintf(vx, sizeof vx, "sp_%sHash_%s%s(%s, %s->order[_t%d])", hn, vn ? "vget" : "get",
                 vn ? "" : typed_elem_store_sfx(rt), rb.p, rb.p, t);
        Buf bx; memset(&bx, 0, sizeof bx);
        emit_boxed_text(c, ty_hash_key(rt), kx, &bx);
        buf_printf(b, "sp_PolyArray_push(_t%d, %s); ", tpp, bx.p ? bx.p : ""); free(bx.p);
        memset(&bx, 0, sizeof bx);
        if (vn) buf_printf(&bx, "sp_box_oint(%s)", vx);
        else emit_held_boxed_text(c, typed_elem_held(rt), vx, &bx);
        buf_printf(b, "sp_PolyArray_push(_t%d, %s); ", tpp, bx.p ? bx.p : ""); free(bx.p);
      }
      buf_printf(b, "sp_box_poly_array(_t%d); })", tpp);
      buf_puts(b, ";\n");
    }
    else if (p0) {
      /* The param may be poly (a name shared across hashes of differing element
         types); box a concrete key into the poly slot. */
      const char *raw0 = block_param_name(c, block, 0);
      LocalVar *pv0 = raw0 ? scope_local(comp_scope_of(c, block), raw0) : NULL;
      TyKind want0 = ty_hash_key(rt);
      int box0 = pv0 && pv0->type == TY_POLY && want0 != TY_POLY;
      char src0[256];
      if (rt == TY_POLY_POLY_HASH)
        snprintf(src0, sizeof src0, "%s->keys[%s->order[_t%d]]", rb.p, rb.p, t);
      else
        snprintf(src0, sizeof src0, "%s->order[_t%d]", rb.p, t);
      emit_indent(b, indent + 1);
      buf_printf(b, "lv_%s = ", p0);
      if (box0) emit_boxed_text(c, want0, src0, b);
      /* a boxed key into a typed parameter: unboxed, with its nil where the
         parameter holds one */
      else if (want0 == TY_POLY && pv0 && !ty_is_untyped(pv0->type)) {
        if (slot_is_oint(pv0) && oint_kind(pv0->type)) buf_printf(b, "%s(%s)", oint_unbox(pv0->type), src0);
        else { Repr r0 = repr_of_slot(c, pv0); emit_unbox_repr(c, r0, src0, b); }
      }
      /* (a typed key into a parameter that holds its nil beside it, one the block writes nil: lifted) */
      else if (pv0 && slot_is_oint(pv0) && oint_kind(want0) && pv0->type == want0)
        buf_printf(b, "%s(%s)", oint_of(want0), src0);
      else emit_strbuf_param_bind(c, pv0, want0, src0, b);
      buf_puts(b, ";\n");
    }
    if (p1) {
      const char *raw1 = block_param_name(c, block, 1);
      LocalVar *pv1 = raw1 ? scope_local(comp_scope_of(c, block), raw1) : NULL;
      TyKind want1 = ty_hash_val(rt);
      int box1 = pv1 && pv1->type == TY_POLY && want1 != TY_POLY;
      char src1[256];
      int vn1 = hash_int_vals_nil(c, recv, rt);
      if (rt == TY_POLY_POLY_HASH)
        snprintf(src1, sizeof src1, "%s->vals[%s->order[_t%d]]", rb.p, rb.p, t);
      else
        snprintf(src1, sizeof src1, "sp_%sHash_%s%s(%s, %s->order[_t%d])", hn, vn1 ? "vget" : "get",
                 vn1 ? "" : typed_elem_store_sfx(rt), rb.p, rb.p, t);
      /* (the value as the Hash holds it, elem_held) */
      want1 = typed_elem_held(rt);
      int want1_h = typed_elem_is_handle(rt);
      emit_indent(b, indent + 1);
      buf_printf(b, "lv_%s = ", p1);
      /* a value that can be nil (D3b-ii): already the oint */
      if (vn1) iter_bind_hash_oval(c, pv1, src1, b);
      /* a value parameter that holds its nil (an oint slot): the typed
         value lifted, a boxed one unboxed with its nil */
      else if (pv1 && slot_is_oint(pv1) && oint_kind(pv1->type) && !box1) {
        if (want1 == TY_POLY) buf_printf(b, "%s(%s)", oint_unbox(pv1->type), src1);
        else buf_printf(b, "%s(%s)", oint_of(pv1->type), src1);
      }
      /* a boxed value into a typed parameter: unboxed to its type */
      else if (want1 == TY_POLY && pv1 && !ty_is_untyped(pv1->type) && !box1)
        { Repr r1 = repr_of_slot(c, pv1); emit_unbox_repr(c, r1, src1, b); }
      else if (box1) emit_held_boxed_text(c, want1, src1, b);
      else emit_strbuf_param_bind_h(c, pv1, want1, want1_h, src1, b);
      buf_puts(b, ";\n");
    }
    emit_loop_body(c, body, b, indent + 1);
    emit_hash_walk_end(tm, b, indent);
    free(rb.p);
    return 1;
  }

  /* hash.each_value { |v| ... } / each_key { |k| ... } -- single param */
  if ((is_hash_key_value_each(name)) && ty_is_hash(rt)) {
    const char *hn = ty_hash_cname(rt);
    if (!hn) return 0;
    int is_val = (iter_op_of(name) == ITER_OP_EACH_VALUE);
    int t = ++g_tmp, th2 = ++g_tmp;
    /* Evaluate the receiver ONCE into a rooted temp: a call receiver (the ENV
       snapshot) re-evaluated per access built a fresh unrooted hash each time
       and the GC swept the earlier ones mid-loop (#2842). */
    {
      Buf hb0; memset(&hb0, 0, sizeof hb0);
      emit_expr(c, recv, &hb0);
      emit_indent(b, indent);
      buf_printf(b, "%s _t%d = %s; SP_GC_ROOT(_t%d);\n",
                 c_type_name(rt), th2, hb0.p ? hb0.p : "NULL", th2);
      free(hb0.p);
    }
    Buf rb; memset(&rb, 0, sizeof rb);
    buf_printf(&rb, "_t%d", th2);
    int tm = emit_hash_walk_begin(rt, th2, t, b, indent);
    if (p0) {
      /* The param may be poly (shared name across hashes of differing
         element types); box a concrete element into the poly slot. */
      const char *raw = block_param_name(c, block, 0);
      LocalVar *pv = raw ? scope_local(comp_scope_of(c, block), raw) : NULL;
      TyKind want = is_val ? ty_hash_val(rt) : ty_hash_key(rt);
      int box = pv && pv->type == TY_POLY && want != TY_POLY;
      /* the other way: a one-class hash binds its boxed values unboxed into
         the class-typed parameter (#4846) */
      int unbox = is_val && pv && ty_is_object(pv->type) && want == TY_POLY;
      char src[256];
      if (rt == TY_POLY_POLY_HASH) {
        /* PolyPolyHash: ->order[i] is an index; keys/vals hold sp_RbVal */
        if (is_val)
          snprintf(src, sizeof src, "%s->vals[%s->order[_t%d]]", rb.p, rb.p, t);
        else
          snprintf(src, sizeof src, "%s->keys[%s->order[_t%d]]", rb.p, rb.p, t);
      }
      else if (is_val) {
        int vn = hash_int_vals_nil(c, recv, rt);
        snprintf(src, sizeof src, "sp_%sHash_%s%s(%s, %s->order[_t%d])", hn, vn ? "vget" : "get",
                 vn ? "" : typed_elem_store_sfx(rt), rb.p, rb.p, t);
        /* (the value as the Hash holds it, elem_held) */
        want = typed_elem_held(rt);
      }
      else
        snprintf(src, sizeof src, "%s->order[_t%d]", rb.p, t);
      emit_indent(b, indent + 1);
      buf_printf(b, "lv_%s = ", p0);
      if (is_val && hash_int_vals_nil(c, recv, rt)) iter_bind_hash_oval(c, pv, src, b);
      /* (a String key is held as its text: boxed as the key's handle, as each_pair boxes it) */
      else if (box && !is_val && want == TY_STRING) buf_printf(b, "SP_SEBOX(sp_String_key_handle(%s))", src);
      else if (box) emit_held_boxed_text(c, want, src, b);
      else if (unbox) { Repr rp = repr_of_slot(c, pv); emit_unbox_repr(c, rp, src, b); }
      else emit_strbuf_param_bind_h(c, pv, want, is_val && rt != TY_POLY_POLY_HASH && typed_elem_is_handle(rt), src, b);
      buf_puts(b, ";\n");
    }
    emit_loop_body(c, body, b, indent + 1);
    emit_hash_walk_end(tm, b, indent);
    free(rb.p);
    return 1;
  }

  /* hash.delete_if / reject! / select! / filter! / keep_if { |k, v| cond }
     as a statement: the loop alone, its value unread (the expression form
     lives in emit_hash_call) */
  if (is_select_bang(name) && ty_is_hash(rt) && block >= 0) {
    Buf rb2; memset(&rb2, 0, sizeof rb2); emit_expr(c, recv, &rb2);
    int tr2, to2, tw2;
    int ok = emit_hash_filter_loop(c, recv, block, rt, name, rb2.p ? rb2.p : "NULL", b, indent, &tr2, &to2, &tw2);
    free(rb2.p);
    if (ok) return 1;
  }
  return -1;
}

/* The walk over a String Range's members that each, step and for share: a
   bounded range's members materialize once, an endless one's (last NULL)
   follow by succ. `stride` is the node of an Integer stride (-1 for one); a
   stride of zero or less yields the begin alone. A shared endpoint is read
   off its handle as it is now (sp_srange_first). Each turn
   takes its member and computes the next before the body runs, as CRuby does,
   so a body that changes the member does not move the walk. Opens the `for`
   and sets `elem` to the member's expression. Return the range temp for
   callers that need to distinguish Symbols from Strings when binding. */
int emit_srange_walk_open(Compiler *c, int recv, int stride, int is_step, char *elem, size_t elemcap, Buf *b, int indent) {
  int tr = ++g_tmp, tk = ++g_tmp, ta = ++g_tmp, tx = ++g_tmp, ti = ++g_tmp, tn = ++g_tmp, tc = ++g_tmp;
  emit_indent(b, indent);
  buf_printf(b, "sp_StrRange _t%d = ", tr); emit_expr(c, recv, b);
  buf_printf(b, "; SP_GC_ROOT_SRANGE(_t%d);\n", tr);
  emit_indent(b, indent);
  buf_printf(b, "sp_int _t%d = ", tk);
  if (stride >= 0) emit_int_expr(c, stride, b); else buf_puts(b, "1");
  buf_puts(b, ";\n");
  emit_indent(b, indent);
  emit_root_cstrf(b, tx, "\n", "sp_srange_first(_t%d)", tr);
  emit_indent(b, indent);
  /* (a beginless Range: each's TypeError, or step's own ArgumentError,
     which CRuby's range_step raises before it looks at the stride) */
  if (is_step)
    buf_printf(b, "if (!_t%d) sp_raise_cls(\"ArgumentError\", \"#step iteration for beginless ranges is meaningless\");\n", tx);
  else
    buf_printf(b, "if (!_t%d) sp_raise_cls(\"TypeError\", \"can't iterate from NilClass\");\n", tx);
  if (stride >= 0) { emit_indent(b, indent); buf_printf(b, "sp_srange_step_fixnum_chk(_t%d, _t%d.sym);\n", tk, tr); }
  emit_indent(b, indent);
  emit_root_ptrf(b, "sp_StrArray", ta, "\n", "_t%d.last ? sp_srange_to_a(_t%d) : NULL", tr, tr);
  emit_indent(b, indent);
  buf_printf(b, "const char *_t%d = NULL; SP_GC_ROOT(_t%d);\n", tn, tn);
  emit_indent(b, indent);
  buf_printf(b, "for (sp_int _t%d = 0; (_t%d > 0 || _t%d == 0) && (_t%d ? _t%d < sp_StrArray_length(_t%d) : 1);"
                " _t%d += _t%d > 0 ? _t%d : 1, _t%d = _t%d ? _t%d : _t%d) {\n",
             ti, tk, ti, ta, ti, ta, ti, tk, tk, tx, ta, tx, tn);
  emit_indent(b, indent + 1);
  /* (the typed Array's element is a handle, read as its bytes here) */
  buf_printf(b, "const char *_t%d = _t%d ? sp_strbuf_read(sp_StrArray_get%s(_t%d, _t%d)) : _t%d;\n", tc, ta,
             typed_elem_store_sfx(TY_STR_ARRAY), ta, ti, tx);
  emit_indent(b, indent + 1);
  buf_printf(b, "if (!_t%d) _t%d = sp_str_succ_n(_t%d, _t%d);\n", ta, tn, tx, tk);
  snprintf(elem, elemcap, "_t%d", tc);
  return tr;
}

/* The same walk can produce Strings or Symbols. Keep direct bindings
   for plain blocks and pass the actual member to the yield binder. */
static void emit_srange_member(Compiler *c, int block, int tr, int faced, const char *elem, Buf *b, int indent) {
  char vals[128];
  snprintf(vals, sizeof vals, "sp_yielded_args(0, sp_srange_box_end(_t%d, %s))", tr, elem);
  if (emit_boxed_step_binds(c, block, vals, b, indent, 0)) return;

  const char *p0_orig = block_param_name(c, block, 0);
  if (!p0_orig) return;
  const char *p0 = rename_local(p0_orig);
  LocalVar *lv = scope_local(comp_scope_of(c, block), p0_orig);
  if (lv && elem_param_is_handle(c, lv, TY_STRING)) {
    emit_indent(b, indent);
    buf_printf(b, "lv_%s = sp_strface_h_bytes(%s);\n", p0, elem);
  }
  else if (faced && lv && lv->type == TY_POLY) {
    char belem[160]; snprintf(belem, sizeof belem, "sp_srange_box_end(_t%d, %s)", tr, elem);
    emit_iter_param_assign(c, block, p0_orig, p0, TY_POLY, belem, b, indent);
  }
  else emit_iter_param_assign(c, block, p0_orig, p0, TY_STRING, elem, b, indent);
}

/* each and each_entry use the same String Range walk as step(1). A step by
   what is no Integer adds the stride or raises (sp_srange_step_open); a
   direct call's stride of no known class is its Enumerator's instead. */
static int emit_string_range_walk(Compiler *c, int id, int recv, int block, int step, Buf *b, int indent) {
  int argc;
  const int *args = nt_call_args(c->nt, id, &argc);
  if (argc > (step ? 1 : 0)) return 0;
  int stride = argc ? args[0] : -1;
  int fnode = -1; TyKind fkind = TY_UNKNOWN;
  int faced = view_face_top(&fnode, &fkind) && fnode == recv && fkind == TY_STR_RANGE;
  TyKind st = stride < 0 ? TY_INT : repr_as_ty(c, stride);
  int dynamic = st != TY_INT && st != TY_POLY;
  int tr;
  char elem[32];
  if (dynamic) {
    tr = ++g_tmp;
    int ts = ++g_tmp, tc = ++g_tmp;
    emit_indent(b, indent);
    buf_printf(b, "{ sp_StrRange _t%d = ", tr); emit_expr(c, recv, b);
    buf_printf(b, "; SP_GC_ROOT_SRANGE(_t%d);\n", tr);
    emit_indent(b, indent + 1);
    emit_root_boxed_node(c, stride, ts, "\n", b);
    emit_indent(b, indent + 1);
    emit_root_cstr(b, tc, NULL, "\n");
    emit_indent(b, indent + 1);
    buf_printf(b, "for (_t%d = sp_srange_step_open(_t%d, _t%d); _t%d; _t%d = sp_srange_step_after(_t%d, _t%d, _t%d)) {\n",
               tc, tr, ts, tc, tc, tr, ts, tc);
    snprintf(elem, sizeof elem, "_t%d", tc);
    indent++;
  }
  else {
    /* A promoted Integer may reach the String face with its block
       parameter still typed as an Integer. */
    if (step && g_promote_mode) {
      const char *p0 = block_param_name(c, block, 0);
      LocalVar *lv = p0 ? scope_local(comp_scope_of(c, block), p0) : NULL;
      if (lv && lv->type == TY_INT) return 0;
    }
    tr = emit_srange_walk_open(c, recv, stride, step, elem, sizeof elem, b, indent);
  }
  emit_srange_member(c, block, tr, faced, elem, b, indent + 1);
  emit_loop_body(c, nt_ref(c->nt, block, "body"), b, indent + 1);
  emit_indent(b, indent); buf_puts(b, "}\n");
  if (dynamic) { emit_indent(b, indent - 1); buf_puts(b, "}\n"); }
  return 1;
}

/* Object ranges advance by succ for each and by + for step. Either
   yields a single object, subject to normal block destructuring. */
static int emit_object_range_walk(Compiler *c, int id, int recv, int block, int step, Buf *b, int indent) {
  int argc;
  const int *args = nt_call_args(c->nt, id, &argc);
  if (argc != (step ? 1 : 0) || (step && nt_kind(c->nt, args[0]) == NK_SplatNode)) return 0;
  int tr = ++g_tmp, tn = step ? ++g_tmp : -1, tv = ++g_tmp, ts = ++g_tmp;
  emit_indent(b, indent);
  emit_root_ptr_node(c, "sp_ObjRange", recv, tr, "\n", b);
  emit_indent(b, indent);
  if (step) {
    emit_root_boxed_node(c, args[0], tn, "\n", b);
    emit_indent(b, indent);
    emit_root_rbvalf(b, tv, "\n", "_t%d->first", tr);
    emit_indent(b, indent);
    buf_printf(b, "for (int _t%d = sp_orange_step_init(_t%d, _t%d, 1); _t%d; _t%d = sp_orange_step_next(_t%d, &_t%d, _t%d, _t%d)) {\n",
               ts, tr, tn, ts, ts, tr, tv, tn, ts);
  }
  else {
    emit_root_rbvalf(b, tv, "\n", "sp_orange_walk_start(_t%d)", tr);
    emit_indent(b, indent);
    buf_printf(b, "for (int _t%d = sp_orange_walk_on(_t%d, _t%d); _t%d; _t%d = _t%d == 2 ? 0 : (_t%d = sp_orange_walk_succ(_t%d), sp_orange_walk_on(_t%d, _t%d))) {\n",
               ts, tr, tv, ts, ts, ts, tv, tv, tr, tv);
  }

  if (!emit_single_yield_binds(c, block, tv, b, indent + 1, 0)) {
    const char *p0 = block_param_name(c, block, 0);
    if (p0) {
      char elem[32]; snprintf(elem, sizeof elem, "_t%d", tv);
      emit_iter_param_assign(c, block, p0, rename_local(p0), TY_POLY, elem, b, indent + 1);
    }
  }
  emit_loop_body(c, nt_ref(c->nt, block, "body"), b, indent + 1);
  emit_indent(b, indent); buf_puts(b, "}\n");
  return 1;
}

static int step_recv_hoists(Compiler *c, int id, int argc, const int *argv) {
  int paren = 0;
  for (int i = 0; i < argc && !paren; i++) paren = nt_kind(c->nt, argv[i]) == NK_ParenthesesNode;
  return paren && g_pre && g_cg.arm.sn_skip != id;
}

/* The receiver of an Integer or Float `step`: a nil one is the NoMethodError
   its call raises (emit_scalar_recv_maybe_nil), not the argument's TypeError */
static void emit_step_recv_int(Compiler *c, int recv, Buf *b) {
  if (!emit_scalar_recv_maybe_nil(c, recv, "step", b)) emit_int_expr(c, recv, b);
}
static void emit_step_recv_float(Compiler *c, int recv, Buf *b) {
  Buf rb; memset(&rb, 0, sizeof rb);
  if (!emit_scalar_recv_maybe_nil(c, recv, "step", &rb)) { emit_float_expr(c, recv, b); return; }
  buf_printf(b, repr_as_ty(c, recv) == TY_INT ? "(sp_float)(%s)" : "%s", rb.p ? rb.p : "0");
  free(rb.p);
}

static int step_bind_recv(Compiler *c, int id, int recv, const char *cty, void (*emit)(Compiler *, int, Buf *),
                          int argc, const int *argv, Buf *b, int indent) {
  int t = ++g_tmp;
  Buf rb; memset(&rb, 0, sizeof rb);
  emit(c, recv, &rb);
  Buf *to = step_recv_hoists(c, id, argc, argv) ? g_pre : b;
  emit_indent(to, to == b ? indent : g_indent);
  buf_printf(to, "%s _t%d = %s;\n", cty, t, rb.p ? rb.p : "0");
  free(rb.p);
  return t;
}

/* Does iteration call `id` hand a callable it forwards (`xs.sum(&h)`) to
   the enumerable driver, its receiver known only at run time? The driver's
   answer is the call's, and the statement form below drops it: at a
   method's tail the value form carries it (emit_stmt_tail_inner), and at a
   block's tail an inlined yield reads (emit_block_invoke). */
/* Does call id hand a callable it forwards to the driver from a typed
   Array, one the forward desugar did not reach because its slot was typed
   after that pass (`@items = other.items` elsewhere, or an empty `[]` no
   element types, read as an Array only after it: `xs = []; xs.each(&pr)`)?
   The callable is the method's block parameter or a Proc, Method or Curry
   value (`&->(x) { }`, `&method(:puts)`). Only where the
   callable is never nil (an_fwd_block_may_be_nil, a guard such as `return
   to_enum unless block` included): with none the call answers as written
   blockless (an Enumerator, a count, a sum), which the driver does not
   build, and the call stays unrouted. Any other local or instance variable typed as a callable, or boxed,
   (`def go(v, f) = v.is_a?(Array) ? v.map(&f) : v`, v an Array only under
   its guard, so the desugar saw a boxed receiver and kept the `&f`) is
   taken too, and the driver's emitters raise for a nil the desugar's own
   test left (emit_fwd_proc_nil_check). */
static int self_method_object(Compiler *c, int ex) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, ex) != NK_CallNode || nt_ref(nt, ex, "block") >= 0) return 0;
  const char *nm = nt_str(nt, ex, "name");
  int recv = nt_ref(nt, ex, "receiver"), argc = 0;
  const int *argv = nt_call_args(nt, ex, &argc);
  return nm && sp_streq(nm, "method") && !an_user_defines_method(c, "method") && argc == 1 && nt_kind(nt, argv[0]) == NK_SymbolNode &&
         (recv < 0 || nt_kind(nt, recv) == NK_SelfNode);
}
static int fwd_block_typed_callable(Compiler *c, int id) {
  int blk = nt_ref(c->nt, id, "block");
  int ex = blk >= 0 && nt_kind(c->nt, blk) == NK_BlockArgumentNode ? nt_ref(c->nt, blk, "expression") : -1;
  /* (only a read, or self's own `method(:m)`: the driver evaluates its callable before the receiver) */
  if (ex < 0 || an_fwd_block_is_named_param(c, id) ||
      (nt_kind(c->nt, ex) != NK_LocalVariableReadNode && nt_kind(c->nt, ex) != NK_InstanceVariableReadNode &&
       !self_method_object(c, ex)))
    return 0;
  Repr xr = repr_of(c, ex);
  return xr.kind == RK_BOXED || xr.ty == TY_PROC || xr.ty == TY_METHOD || xr.ty == TY_CURRY;   /* (a boxed one is converted as it is for a boxed receiver) */
}
int fwd_typed_ary_to_driver(Compiler *c, int id) {
  int recv = nt_ref(c->nt, id, "receiver");
  /* (the driver takes no positional argument: `a.each(1, &blk)` is not its call) */
  if (recv < 0 || nt_ref(c->nt, id, "arguments") >= 0 ||
      !ty_is_array(repr_as_ty(c, recv)) ||
      (!((an_fwd_block_is_named_param(c, id) || an_fwd_block_callable_value(c, id)) && !an_fwd_block_may_be_nil(c, id)) &&
       !fwd_block_typed_callable(c, id)))
    return 0;
  return repr_of(c, recv).kind != RK_BOXED;
}
int iter_fwd_proc_to_driver(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int rfb = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (!(rfb >= 0 && nt_kind(nt, rfb) == NK_BlockArgumentNode && nm && poly_enum_op_for(nm) && recv >= 0)) return 0;
  Repr rr = repr_of(c, recv);
  return rr.kind == RK_BOXED || fwd_typed_ary_to_driver(c, id);
}

/* The block attached to Kernel#loop breaks out of its own loop. */
/* The body Kernel#loop's emitters run, a literal block's. A `&x` that desugar_value_callable_forwards left as
   written has none, and the loop would run with an empty body. */
int kernel_loop_body(Compiler *c, int id, int blk) {
  if (nt_kind(c->nt, blk) != NK_BlockNode)
    unsupported_feature(c, id, "loop with this block-pass value is not supported; write the block out, "
                               "`loop { value.call }`");
  return nt_ref(c->nt, blk, "body");
}
static void emit_kernel_loop_body(Compiler *c, int body, Buf *b, int indent) {
  const char *saved_serial = g_cg.loop.brk_ser_var, *saved_result = g_cg.loop.break_var;
  g_cg.loop.brk_ser_var = NULL;
  g_cg.loop.break_var = NULL;
  g_loop_poll.uncounted = 1;
  emit_loop_body(c, body, b, indent);
  g_cg.loop.brk_ser_var = saved_serial;
  g_cg.loop.break_var = saved_result;
}

/* split, chars, bytes, codepoints and grapheme_clusters with a block on a
   boxed receiver: a String in the box runs the String's own block form, the
   receiver handed over as its bytes and typed String for the length of that
   emission (as the user-dispatch default's String arm does); any other value
   is CRuby's NoMethodError. No other route took the call, which was an
   unconditional NoMethodError. -1 to go on. */
static int iter_boxed_str_block_arm(Compiler *c, int id, Buf *b, int indent, const char *name, int recv, TyKind rt) {
  if (rt != TY_POLY || recv < 0 || !name || g_argov.n + 1 > MAX_ARG_OVERRIDE) return -1;
  const IterNameRow *row = iter_method_find(name);
  if (!row || !(row->flags & ITF_BOXED_STR_BLOCK)) return -1;
  /* (a class of the program's that answers the name takes the dispatch) */
  if (user_defines_or_reads(c, name)) return -1;
  int tr = ++g_tmp, ts = ++g_tmp;
  Buf rb; memset(&rb, 0, sizeof rb);
  emit_boxed(c, recv, &rb);
  Buf ab; memset(&ab, 0, sizeof ab);
  int gap = 0;
  ViewMark vm = view_bind_typed_temp(c, recv, ts, TY_STRING);
  view_push_gap_watch(id, &gap);
  emit_stmt(c, id, &ab, indent + 2);
  view_unwind(vm);
  if (!ab.p || gap || strstr(ab.p, "sp_raise_nomethod(")) { free(rb.p); free(ab.p); return -1; }
  if (node_is_grapheme(c->nt, id) && nt_str(c->nt, id, "written_name")) name = nt_str(c->nt, id, "written_name");
  emit_indent(b, indent); buf_puts(b, "{\n");
  emit_indent(b, indent + 1);
  emit_root_rbval(b, tr, rb.p, "\n");
  emit_indent(b, indent + 1);
  buf_printf(b, "if (sp_rbval_is_string(_t%d)) {\n", tr);
  emit_indent(b, indent + 2);
  emit_root_cstrf(b, ts, "\n", "sp_poly_recv_s(_t%d, \"%s\")", tr, name);
  buf_puts(b, ab.p);
  emit_indent(b, indent + 1); buf_puts(b, "}\n");
  emit_indent(b, indent + 1);
  buf_printf(b, "else sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d));\n", name, tr);
  emit_indent(b, indent); buf_puts(b, "}\n");
  free(rb.p); free(ab.p);
  return 1;
}
/* True when `id` is an Enumerator `each` / `each_with_index` block walk routed
   through `enum_each_wrap` that emits an inline setjmp ensure region to close
   suspended generator fibers on early exit. */
int is_enum_stream_walk(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_CallNode) return 0;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver"), block = nt_ref(nt, id, "block");
  if (!name || !is_each_or_index(name) || recv < 0 || block < 0 ||
      nt_kind(nt, block) != NK_BlockNode) return 0;
  if (nt_kind(nt, recv) != NK_CallNode || !nt_str(nt, recv, "enum_each_wrap")) return 0;
  int er = nt_ref(nt, recv, "receiver");
  return er >= 0 && repr_as_ty(c, er) == TY_ENUMERATOR;
}

/* A collector's each runs the block as a proc on its source. A
   generator needs the reply at each yield, and each_with_object
   needs to keep the item and memo together. Both use the else arm. */
static void emit_stream_collector(Compiler *c, int block, int te, int tres, Buf *b, int indent) {
  int top = ++g_tmp, tproc = ++g_tmp;
  Buf pb; memset(&pb, 0, sizeof pb); emit_collector_proc(c, block, &pb);
  emit_indent(b, indent);
  buf_printf(b, "int _t%d = _t%d ? sp_enum_collector_op(sp_box_obj(_t%d, SP_BUILTIN_ENUMERATOR)) : -1;\n", top, te, te);
  emit_indent(b, indent);
  emit_collector_test(b, top, 1);
  buf_printf(b, "{ sp_Proc *_t%d = %s; SP_GC_ROOT(_t%d); ", tproc, pb.p ? pb.p : "NULL", tproc);
  if (tres) buf_printf(b, "_t%d = ", tres);
  buf_printf(b, "sp_enum_collector_each(sp_box_obj(_t%d, SP_BUILTIN_ENUMERATOR), _t%d, _t%d); }\n", te, top, tproc);
  emit_indent(b, indent); buf_puts(b, "else {\n");
  free(pb.p);
}

static void emit_stream_block(Compiler *c, int id, int recv, int block, int ewi_walk,
                              int te, int tv, int ti2, int tbv, Buf *b, int indent) {
  Scope *bsc = comp_scope_of(c, block);
  int body = nt_ref(c->nt, block, "body");
  /* one parameter binds the element; two autosplat an array element,
     or for each_with_index take the element and its index */
  const char *qs[2] = { block_param_name(c, block, 0), block_param_name(c, block, 1) };
  /* a lone `|x|` / `|*r|` over an Enumerator yielding two values
     (desugar's enum_hop_yield_view) */
  const char *view = ewi_walk ? NULL : nt_str(c->nt, recv, "enum_yield_view");
  int enum_item_step = 0, enum_empty_tmp = 0;
  if (!ewi_walk && !qs[1] && !view && builtin_yield_self_pair(c, id, &enum_item_step) == TY_ENUMERATOR && enum_item_step) {
    enum_empty_tmp = ++g_tmp;
    emit_indent(b, indent);
    buf_printf(b, "int _t%d = sp_poly_is_empty_step(_t%d);\n", enum_empty_tmp, tv);
  }
  for (int k = 0; k < 2; k++) {
    if (!qs[k]) continue;
    LocalVar *lvq = bsc ? scope_local(bsc, qs[k]) : NULL;
    if (!lvq) continue;
    char vx[128];
    if (view && sp_streq(view, "first"))
      snprintf(vx, sizeof vx, "sp_yielded_first(_t%d->yields_pair, _t%d)", te, tv);
    else if (view)
      snprintf(vx, sizeof vx, "sp_box_poly_array(sp_yielded_args(_t%d->yields_pair, _t%d))", te, tv);
    else if (ewi_walk && k == 1) snprintf(vx, sizeof vx, "sp_box_int(_t%d - 1)", ti2);
    else if (qs[1] && !ewi_walk) snprintf(vx, sizeof vx, "sp_poly_massign_get(_t%d, %d)", tv, k);
    else if (enum_empty_tmp > 0 && k == 0)
      snprintf(vx, sizeof vx, "(_t%d ? sp_box_nil() : sp_enum_step_item(_t%d->yields_pair, _t%d))",
               enum_empty_tmp, te, tv);
    else snprintf(vx, sizeof vx, "_t%d", tv);
    emit_indent(b, indent);
    buf_printf(b, "lv_%s = ", rename_local(qs[k]));
    if (ty_is_untyped(lvq->type)) buf_puts(b, vx);
    /* (a parameter the block may set to nil, `i = nil if c`, is held as the oint) */
    else if (slot_is_oint(lvq)) emit_unbox_nilable_repr(c, repr_of_slot(c, lvq), vx, b);
    else { Repr rq = repr_of_slot(c, lvq); emit_unbox_repr(c, rq, vx, b); }
    buf_puts(b, ";\n");
  }
  if (body >= 0) {
    char dst[24]; snprintf(dst, sizeof dst, "_t%d", tbv);
    CgPre sv_pre = cg_pre_enter(b, indent);
    int sv_es = g_cg.loop.enum_item_empty_tmp;
    g_cg.loop.enum_item_empty_tmp = enum_empty_tmp;
    emit_block_value_into(c, block, dst, 1, BV_DEST_DEFAULT, indent);
    g_cg.loop.enum_item_empty_tmp = sv_es;
    cg_pre_leave(sv_pre);
  }
}

/* `e.each { }` on an Enumerator, as a statement: the analysis routed it
   through a `to_a` it marked, which never ends for an endless or generator
   Enumerator ([1, 2].cycle, Enumerator.new { loop { } }). Pull the elements
   one at a time instead, from a walk of its own (the Enumerator's #next
   cursor is not touched), so a `break` in the block ends it. */
static int emit_enum_stream_walk(Compiler *c, int id, int recv, int block, int ewi_walk, Buf *b, int indent) {
  int er = nt_ref(c->nt, recv, "receiver");
  int tres = g_enum_walk_res; g_enum_walk_res = 0;
  int te = ++g_tmp, tf = ++g_tmp, ti = ++g_tmp, tv = ++g_tmp, ti2 = ++g_tmp, tbv = ++g_tmp;
  Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, er, &rb);
  emit_indent(b, indent);
  buf_printf(b, "{ sp_Enumerator *_t%d = %s; SP_GC_ROOT(_t%d);\n", te, rb.p ? rb.p : "NULL", te);
  free(rb.p);
  int coll = !ewi_walk && an_each_collector_arm(c, id);
  if (coll) emit_stream_collector(c, block, te, tres, b, indent + 1);
  /* a gsub or gsub! Enumerator's substitution, walked match by match with the block's values
     (sp_enum_gsub_walk_next, as with_index walks it): each's block is the replacement's, where a
     Ruby-written builtin (each_with_object's) runs it. Only a program that calls gsub has the walk. */
  int tgw = (an_calls_named_first(c, "gsub") >= 0 || an_calls_named_first(c, "gsub!") >= 0) ? ++g_tmp : 0;
  int tga = tgw ? ++g_tmp : 0, tgp = tgw ? ++g_tmp : 0, tgd = tgw ? ++g_tmp : 0;
  if (tgw) {
    emit_indent(b, indent + 1);
    buf_printf(b, "sp_GsubWalk _t%d; sp_enum_gsub_walk_init(&_t%d, _t%d); SP_GC_ROOT_RBVAL(_t%d.pat); SP_GC_ROOT_STR(_t%d.s); SP_GC_ROOT(_t%d.out);\n",
               tgw, tgw, te, tgw, tgw, tgw);
    emit_indent(b, indent + 1);
    buf_printf(b, "sp_PolyArray *_t%d = _t%d.e ? sp_PolyArray_new() : NULL; SP_GC_ROOT(_t%d); int _t%d = 0, _t%d = 0;\n",
               tga, tgw, tga, tgp, tgd);
  }
  /* the walk starts here and reads a copy of its own
     (sp_enum_walk) */
  int live_walk = str_enum_h_made(c);
  int tbw = live_walk ? ++g_tmp : 0;
  if (live_walk) {
    emit_indent(b, indent + 1);
    buf_printf(b, "_t%d = sp_enum_walk(_t%d); sp_bool _t%d = _t%d ? _t%d->str_bytewise : 0;\n", te, te, tbw, te, te);
  }
  emit_indent(b, indent + 1);
  buf_printf(b, "_t%d = sp_enum_prepare_run(_t%d); sp_Fiber *_t%d = sp_enum_run_fiber(_t%d); SP_GC_ROOT(_t%d);\n",
             te, te, tf, te, tf);
  emit_indent(b, indent + 1);
  buf_printf(b, "sp_int _t%d = 0, _t%d = 0; sp_RbVal _t%d = sp_box_nil(); SP_GC_ROOT_RBVAL(_t%d);\n", ti, ti2, tv, tv);
  /* a bsearch Enumerator (Array#bsearch without a block) visits the
     elements its block's answers lead to, as its proc walk does
     (sp_enum_bsearch_each_proc): [lo, hi] and the element last given */
  int tlo = ++g_tmp, thi = ++g_tmp, tmid = ++g_tmp, tbs = ++g_tmp, tsat = ++g_tmp, tbf = tres ? ++g_tmp : 0;
  emit_indent(b, indent + 1);
  buf_printf(b, "sp_bool _t%d = _t%d && _t%d->is_bsearch && _t%d->bsearch_src, _t%d = 0",
             tbs, te, te, te, tsat);
  if (tbf) buf_printf(b, ", _t%d = 0", tbf);
  buf_printf(b, "; sp_int _t%d = 0, _t%d = _t%d ? _t%d->bsearch_src->len : 0, _t%d = -1;\n",
             tlo, thi, tbs, te, tmid);
  /* the block's value, which the generator's `y.yield` answers when the
     fiber resumes */
  emit_indent(b, indent + 1);
  emit_root_rbval(b, tbv, NULL, "\n");
  /* An early exit (`break`, `return`, `raise`, `throw`) leaves a generator
     source fiber suspended. Close the run in an ensure region so any
     generator `ensure` blocks run before returning, matching CRuby. */
  int region = !g_exc_abort && g_cg.fn.ensure_depth < MAX_ENSURE_DEPTH;
  int eid = region ? ++g_tmp : 0;
  if (region) emit_walk_ensure_open(c, eid, b, indent + 1);
  int li = indent + 1 + region;
  emit_indent(b, li);
  buf_puts(b, "for (;;) {\n");
  emit_indent(b, li + 1);
  /* (the match before's block value goes in ahead of the next search) */
  if (tgw) {
    buf_printf(b, "if (SP_UNLIKELY(_t%d.e != NULL)) { if (_t%d) sp_enum_gsub_walk_put(&_t%d, _t%d); _t%d = 1; "
                  "if (!sp_enum_gsub_walk_next(&_t%d, _t%d)) { _t%d = 1; break; } _t%d = sp_PolyArray_get(_t%d, sp_PolyArray_length(_t%d) - 1); }\n",
               tgw, tgp, tgw, tbv, tgp, tgw, tga, tgd, tv, tga, tga);
    emit_indent(b, li + 1);
    buf_puts(b, "else ");
  }
  /* The live String byte walk and bsearch each have a separate cursor. */
  if (live_walk) {
    buf_printf(b, "if (SP_UNLIKELY(_t%d)) { if (!sp_enum_str_byte_at(_t%d, _t%d, &_t%d)) break; _t%d++; }\n",
               tbw, te, ti, tv, ti);
    emit_indent(b, li + 1);
    buf_puts(b, "else ");
  }
  buf_printf(b, "if (_t%d) { if (_t%d >= 0 && sp_enum_bsearch_narrow(&_t%d, &_t%d, _t%d, _t%d, &_t%d)) { ",
             tbs, tmid, tlo, thi, tmid, tbv, tsat);
  if (tbf) buf_printf(b, "_t%d = 1; ", tbf);
  buf_printf(b, "break; } if (_t%d >= _t%d) break; _t%d = _t%d + (_t%d - _t%d) / 2; _t%d = _t%d->bsearch_src->data[_t%d]; }\n",
             tlo, thi, tmid, tlo, thi, tlo, tv, te, tmid);
  emit_indent(b, li + 1);
  if (tres)
    buf_printf(b, "else { sp_EnumRunStep step = sp_enum_run_pull(_t%d, &_t%d, &_t%d, _t%d, &_t%d);"
                  " if (step != SP_ENUM_RUN_YIELD) { if (step == SP_ENUM_RUN_RETURN) _t%d = _t%d; break; } }\n",
               te, tf, ti, tbv, tv, tres, tv);
  else
    buf_printf(b, "else if (sp_enum_run_pull(_t%d, &_t%d, &_t%d, _t%d, &_t%d) != SP_ENUM_RUN_YIELD) break;\n",
               te, tf, ti, tbv, tv);
  emit_indent(b, li + 1);
  buf_printf(b, "_t%d++;\n", ti2);   /* the element's index, for each_with_index */
  emit_stream_block(c, id, recv, block, ewi_walk, te, tv, ti2, tbv, b, li + 1);
  emit_indent(b, li);
  buf_puts(b, "}\n");
  /* (a substitution walked to its end: gsub! changes the receiver, and each answers what gsub answers) */
  if (tgw) {
    emit_indent(b, li);
    buf_printf(b, "if (_t%d) { ", tgd);
    if (tres) buf_printf(b, "_t%d = ", tres);
    buf_printf(b, "sp_enum_gsub_walk_finish(&_t%d); }\n", tgw);
  }
  EnsureCtx completed;
  if (region) completed = emit_walk_ensure_cleanup(eid, b, indent + 1);
  emit_indent(b, indent + 1); buf_printf(b, "sp_enum_run_close(_t%d, _t%d);\n", te, tf);
  if (region) emit_walk_ensure_finish(c, &completed, b, indent + 1);
  if (tres) {
    emit_indent(b, indent + 1);
    buf_printf(b, "if (_t%d) _t%d = _t%d ? _t%d : (_t%d && _t%d < _t%d->bsearch_src->len ? _t%d->bsearch_src->data[_t%d] : sp_box_nil());\n",
               tbs, tres, tbf, tv, tsat, tlo, te, te, tlo);
    emit_indent(b, indent + 1);
    buf_printf(b, "else if (!_t%d || !_t%d->gen) _t%d = sp_enum_walk_result(_t%d);\n", te, te, tres, te);
    /* an arithmetic sequence's each_with_index answers what the step
       call with a block does, its receiver */
    if (ewi_walk) {
      emit_indent(b, indent + 1);
      buf_printf(b, "else if (_t%d->is_aseq) _t%d = sp_aseq_receiver(_t%d);\n", te, tres, te);
    }
  }
  if (coll) { emit_indent(b, indent + 1); buf_puts(b, "}\n"); }
  emit_indent(b, indent);
  buf_puts(b, "}\n");
  return 1;
}

/* A typed Array's call the driver runs has no answer for a nil block */
void emit_fwd_proc_nil_check(int proc, const char *name, Buf *b) {
  buf_printf(b, "if (SP_UNLIKELY(!_t%d)) sp_raise_unrouted(\"NotImplementedError\", \"spinel: Array#%s with a nil block is not supported\"); ",
             proc, name);
}
/* Dispatch a real callable through the Enumerable driver. A user
   class that owns the name gets first refusal in the caller. */
static int emit_forwarded_iteration(Compiler *c, int id, int irecv, const char *inm, int rfb, Buf *b, int indent) {
  if (!iter_fwd_proc_to_driver(c, id)) return 0;
  const char *pen = poly_enum_op_for(inm);
  Buf pb0; memset(&pb0, 0, sizeof pb0);
  if (!emit_forwarded_proc_arg(c, rfb, &pb0)) { free(pb0.p); return 0; }
  int tp0 = ++g_tmp;
  emit_indent(b, indent);
  emit_root_ptr(b, "sp_Proc", tp0, pb0.p, "\n");
  free(pb0.p);
  if (repr_of(c, irecv).kind != RK_BOXED && an_fwd_block_may_be_nil(c, id)) { emit_indent(b, indent); emit_fwd_proc_nil_check(tp0, inm, b); buf_puts(b, "\n"); }
  Buf rb0; memset(&rb0, 0, sizeof rb0); emit_boxed(c, irecv, &rb0);
  /* a Class value in the slot (`@k.each(&pr)`, each a method of K's
     singleton class): the class-side arms of the poly dispatch take it
     with the proc, where the driver walked no elements and answered
     nothing (#12861) */
  int clsw = 0, sv_cls_skip = g_cg.fn.cls_tag_skip;
  { int ncc = 0; comp_cmethod_candidates(c, inm, &ncc);
    if (ncc > 0 && g_cg.fn.cls_tag_skip != id) {
      int tv = ++g_tmp, trc = ++g_tmp;
      Buf pb; memset(&pb, 0, sizeof pb);
      if (emit_poly_cls_value_prearm(c, id, inm, 0, NULL, NULL, NULL, NULL, NULL, tv, trc, TY_POLY, tp0, &pb)) {
        emit_indent(b, indent);
        buf_printf(b, "sp_RbVal _t%d = %s; SP_GC_ROOT_RBVAL(_t%d); sp_RbVal _t%d = sp_box_nil(); (void)_t%d;\n",
                   tv, rb0.p ? rb0.p : "sp_box_nil()", tv, trc, trc);
        free(rb0.p); memset(&rb0, 0, sizeof rb0); buf_printf(&rb0, "_t%d", tv);
        emit_indent(b, indent); buf_puts(b, pb.p ? pb.p : ""); buf_puts(b, "{\n");
        clsw = 1;
      }
      free(pb.p);
    }
  }
  /* a Class value no class method of the name answers (`@n = N;
     @n.each(&pr)`): CRuby's NoMethodError, where the driver walked
     nothing. Written only where the receiver's class fact holds a
     Class value, so a slot that cannot hold one keeps its C. */
  if (!clsw) {
    const ClsSet *cs = cls_fact_node(c, irecv);
    if (cs && !cs->all && cls_set_next(cs, c->cls_fact_ncls - 1) >= 0) {
      int tv = ++g_tmp;
      emit_indent(b, indent);
      emit_root_rbval(b, tv, rb0.p, "\n");
      emit_indent(b, indent);
      buf_printf(b, "if (_t%d.tag == SP_TAG_CLASS) sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d));\n", tv, inm, tv);
      free(rb0.p); memset(&rb0, 0, sizeof rb0); buf_printf(&rb0, "_t%d", tv);
    }
  }
  /* a class with no Enumerable raises before the proc is handed on */
  emit_poly_iter_recv_reject(c, id, inm, &rb0, b, indent);
  emit_indent(b, indent);
  buf_printf(b, "(void)sp_poly_enum_proc(%s, %s, _t%d);\n", rb0.p ? rb0.p : "sp_box_nil()", pen, tp0);
  free(rb0.p);
  if (clsw) { emit_indent(b, indent); buf_puts(b, "}\n"); g_cg.fn.cls_tag_skip = sv_cls_skip; }
  return 1;
}

static int emit_kernel_loop_stmt(Compiler *c, int id, int block, Buf *b, int indent) {
  int lbody = kernel_loop_body(c, id, block);
  /* a body nothing in which can raise StopIteration is a plain C loop: no
     handler to open, and its locals stay out of memory */
  if (!loop_may_stop(c, id)) {
    emit_indent(b, indent); buf_puts(b, "for (;;) {\n");
    emit_kernel_loop_body(c, lbody, b, indent + 1);
    emit_indent(b, indent); buf_puts(b, "}\n");
    return 1;
  }
  /* Kernel#loop rescues StopIteration to terminate normally (e.g. an external
     Enumerator's #next at the end). Wrap the loop in a setjmp handler; a
     StopIteration falls through, any other exception re-raises. */
  int gcl = ++g_tmp;
  emit_indent(b, indent); buf_printf(b, "int _gcb%d = sp_gc_nroots; (void)_gcb%d;\n", gcl, gcl);
  emit_indent(b, indent); buf_puts(b, "sp_exc_check_depth();\n");
  emit_indent(b, indent); buf_puts(b, "sp_rescue_mark[sp_exc_top] = sp_rescue_sp; sp_exc_msg[sp_exc_top] = 0; sp_exc_obj[sp_exc_top] = 0; sp_exc_top++;\n");
  emit_indent(b, indent); buf_puts(b, "if (setjmp(sp_exc_stack[sp_exc_top-1]) == 0) {\n");
  emit_indent(b, indent + 1); buf_puts(b, "for (;;) {\n");
  /* The frame this loop opened is live for its body: a `return` from inside
     has to pop it on the way out, like any begin/rescue frame. Without the
     accounting the handler stack grew by one per call and eventually wrote
     past its end (#3781). */
  g_cg.fn.exc_frame_depth++;
  emit_kernel_loop_body(c, lbody, b, indent + 2);
  g_cg.fn.exc_frame_depth--;
  emit_indent(b, indent + 1); buf_puts(b, "}\n");
  emit_indent(b, indent + 1); buf_puts(b, "SP_EXC_POP(1);\n");
  emit_indent(b, indent); buf_puts(b, "}\n");
  emit_indent(b, indent); buf_puts(b, "else {\n");
  emit_indent(b, indent + 1); buf_puts(b, "sp_exc_top--;\n");
  emit_indent(b, indent + 1); buf_printf(b, "sp_gc_nroots = _gcb%d; sp_rescue_sp = sp_rescue_mark[sp_exc_top];\n", gcl);
  /* a non-local unwind (throw / valued break) lands here only because this
     frame sits between the thrower and its target -- pass it through, like
     every begin/rescue handler does. */
  emit_indent(b, indent + 1);
  buf_puts(b, "if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();\n");
  emit_indent(b, indent + 1);
  buf_puts(b, "if (!sp_exc_cls_matches((const char *)sp_last_exc_cls, \"StopIteration\")) { sp_pending_exc_obj = sp_exc_obj[sp_exc_top]; sp_bt_keep = 1; sp_raise_cls(sp_exc_cls[sp_exc_top], sp_exc_msg[sp_exc_top]); }\n");
  emit_indent(b, indent); buf_puts(b, "}\n");
  return 1;
}

/* The Float range Range#step walks in Floats. A literal whose begin
   arrives boxed is an Integer in one call and a Float in another: walked
   from its ends as written, it never builds the Integer Range that cannot
   hold a Float begin (sp_range_lo_bound). A receiver already held in a
   temp (a break's no-break answer) is that Range. */
static void emit_step_frange_recv(Compiler *c, int recv, TyKind rt, Buf *b) {
  const NodeTable *nt = c->nt;
  int rn = rt == TY_RANGE && view_value_slot(c, recv) < 0 ? nt_paren_single(nt, recv) : -1;
  int rlo = rn >= 0 && nt_kind(nt, rn) == NK_RangeNode ? nt_ref(nt, rn, "left") : -1;
  if (rlo >= 0 && repr_of(c, rlo).kind == RK_BOXED) {
    int rhi = nt_ref(nt, rn, "right"), tf = ++g_tmp, tl = ++g_tmp;
    Buf rpre = {0}, rval = {0};
    if (rhi >= 0) emit_split_pre(c, rhi, emit_boxed, &rpre, &rval);
    buf_puts(b, "({ ");
    emit_root_boxed_node(c, rlo, tf, " ", b);
    buf_drain_to(&rpre, b);
    buf_printf(b, "sp_RbVal _t%d = %s; sp_range_frange_box(_t%d, _t%d, %d); })",
               tl, rval.p ? rval.p : "sp_box_nil()", tf, tl, nt_range_excl(nt, rn));
    free(rval.p);
  }
  else if (rt == TY_RANGE) { buf_puts(b, "sp_range_frange("); emit_expr(c, recv, b); buf_puts(b, ")"); }
  else emit_expr(c, recv, b);
}

/* The resolved block can belong to a forwarded call. Keep its binding
   with the receiver and the call whose arguments drive this walk. */
typedef struct {
  int id, recv, block, body;
  const char *param, *local;
} IterWalk;

static void emit_walk_body(Compiler *c, const IterWalk *w, Buf *b, int indent) {
  emit_loop_body(c, w->body, b, indent + 1);
  emit_indent(b, indent); buf_puts(b, "}\n");
}

static void emit_walk_member(Compiler *c, const IterWalk *w, TyKind type, const char *value, Buf *b, int indent) {
  emit_scalar_member(c, w->block, w->param, w->local, type, value, b, indent + 1);
  emit_walk_body(c, w, b, indent);
}

static void emit_walk_temp(Compiler *c, const IterWalk *w, TyKind type, int temp, Buf *b, int indent) {
  emit_scalar_temp(c, w->block, w->param, w->local, type, temp, b, indent + 1);
  emit_walk_body(c, w, b, indent);
}

/* Re-enter the Array walk with a materialized Range unless the
   receiver can be walked directly in reverse. */
static int emit_range_redispatch(Compiler *c, const IterWalk *w, uint8_t op, Repr rr, Buf *b, int indent) {
  if (range_float_begin(c, w->recv)) {
    emit_indent(b, indent);
    buf_puts(b, "sp_raise_cls(\"TypeError\", \"can't iterate from Float\");\n");
    return 1;
  }
  /* reverse_each { |x| } on a Range only the run time holds: count down from its end, to its begin where it has
     one (a beginless one has no array to make, and a `break` in the block is what ends it, as in CRuby) */
  if (op == ITER_OP_REVERSE_EACH && w->local && !block_param_name(c, w->block, 1) && rr.kind != RK_BOXED && w->body >= 0) {
    int bn = 0; nt_arr(c->nt, w->body, "body", &bn);
    Scope *bsc = comp_scope_of(c, w->block);
    LocalVar *lv = bsc ? scope_local(bsc, w->param) : NULL;
    if (bn >= 1) {
      int tr = ++g_tmp, ti = ++g_tmp;
      Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, w->recv, &rb);
      emit_indent(b, indent);
      buf_printf(b, "sp_Range _t%d = %s;\n", tr, rb.p ? rb.p : "");
      free(rb.p);
      emit_indent(b, indent);
      buf_printf(b, "if (_t%d.noend || (_t%d.nobeg && _t%d.fe)) sp_raise_cls(\"TypeError\", \"can't iterate from NilClass\");\n",
                 tr, tr, tr);
      emit_indent(b, indent);
      buf_printf(b, "for (sp_int _t%d = _t%d.fe ? (sp_int)floor(_t%d.fend) - ((_t%d.excl && floor(_t%d.fend) == _t%d.fend) ? 1 : 0) "
                    ": _t%d.last - (_t%d.excl ? 1 : 0); _t%d.nobeg || _t%d >= _t%d.first; _t%d--) {\n",
                 ti, tr, tr, tr, tr, tr, tr, tr, tr, ti, tr, ti);
      emit_indent(b, indent + 1);
      if (lv && lv->type == TY_POLY) buf_printf(b, "lv_%s = sp_box_int(_t%d);\n", w->local, ti);
      else buf_printf(b, "lv_%s = _t%d;\n", w->local, ti);
      CgLoopState sv_loop = cg_loop_enter();
      emit_iter_step_lead(c, w->body, bn, b, indent + 1);
      cg_loop_leave(sv_loop);
      emit_indent(b, indent); buf_puts(b, "}\n");
      return 1;
    }
  }
  int ta = ++g_tmp, tr = ++g_tmp;
  Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, w->recv, &rb);
  emit_indent(b, indent);
  buf_printf(b, "sp_IntArray *_t%d = ({ sp_Range _t%d = %s; sp_range_to_ia(_t%d); }); SP_GC_ROOT(_t%d);\n",
             ta, tr, rb.p ? rb.p : "", tr, ta);
  free(rb.p);
  ViewMark v = view_bind_typed_temp(c, w->recv, ta, TY_INT_ARRAY);
  int done = emit_iteration_stmt(c, w->id, b, indent);
  view_unwind(v);
  return done;
}

static int emit_time_range_step(Compiler *c, const IterWalk *w, int sargc, const int *sargv, Buf *b, int indent) {
  if (sargc != 1) return 0;
  /* a parameter whose slot holds no Time (the face's arm of a boxed
     receiver whose block was typed by another owner, an Integer's step):
     no Range of Times reaches this call, and the arm is left out */
  if (w->local) {
    Scope *bs = comp_scope_of(c, w->block);
    LocalVar *lv = bs ? scope_local(bs, w->param) : NULL;
    if (lv && lv->type != TY_UNKNOWN && lv->type != TY_TIME && lv->type != TY_POLY) return 0;
  }
  /* a stride that is no number (`step([])`, in the arm of a boxed receiver that may be a Range of Times): Time#+'s
     TypeError, which names the stride's class, after the receiver and the stride ran */
  int boxed_stride = repr_of(c, sargv[0]).kind == RK_BOXED;
  {
    TyKind st = repr_as_ty(c, sargv[0]);
    const char *cn = !boxed_stride && !ty_is_numeric(st) ? conv_cls_name_of_node(c, sargv[0]) : NULL;
    if (!boxed_stride && st == TY_BOOL) cn = "bool";
    if (cn) {
      emit_indent(b, indent);
      buf_puts(b, "(void)("); emit_expr_for_effect(c, w->recv, b); buf_puts(b, "); ");
      if (st == TY_BOOL) {
        buf_puts(b, "sp_raise_cls(\"TypeError\", (");
        emit_expr(c, sargv[0], b);
        buf_puts(b, ") ? \"can't convert TrueClass into an exact number\" : \"can't convert FalseClass into an exact number\");\n");
      }
      else {
        buf_puts(b, "(void)("); emit_expr_for_effect(c, sargv[0], b);
        buf_printf(b, "); sp_raise_cls(\"TypeError\", \"can't convert %s into an exact number\");\n",
                   st == TY_NIL ? "NilClass" : cn);
      }
      return 1;
    }
  }
  int tr = ++g_tmp, ts = ++g_tmp, tv = ++g_tmp;
  emit_indent(b, indent);
  emit_root_ptr_node(c, "sp_TimeRange", w->recv, tr, "\n", b);
  emit_indent(b, indent);
  buf_printf(b, "sp_float _t%d = ", ts);
  if (boxed_stride) {
    /* (a boxed stride takes the tower's numbers, as sp_trange_step_gen does) */
    int sv = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", sv); emit_boxed(c, sargv[0], b);
    buf_printf(b, "; if (!(_t%d.tag == SP_TAG_INT || _t%d.tag == SP_TAG_FLT || _t%d.tag == SP_TAG_BIGINT || sp_poly_is_rational(_t%d))) "
                  "sp_raise_cls(\"TypeError\", sp_sprintf(\"can't convert %%s into an exact number\", sp_poly_class_name(_t%d))); "
                  "sp_poly_to_d_with_rational(_t%d); })", sv, sv, sv, sv, sv, sv);
  }
  else emit_float_expr(c, sargv[0], b);
  buf_printf(b, "; sp_trange_step_check_blk(_t%d);\n", tr);
  emit_indent(b, indent);
  emit_root_ptrf(b, "sp_Time", tv, "\n", "_t%d->first", tr);
  emit_indent(b, indent);
  buf_printf(b, "for (; sp_trange_step_on(_t%d, _t%d, _t%d); _t%d = sp_trange_step_next(_t%d, _t%d, _t%d)) {\n",
             tr, tv, ts, tv, tr, tv, ts);
  emit_walk_temp(c, w, TY_TIME, tv, b, indent);
  return 1;
}

/* Stream the span so that a break works even for an endless Range. */
static int emit_integer_range_step(Compiler *c, const IterWalk *w, int sargc, const int *sargv, Buf *b, int indent) {
  int tr = ++g_tmp, ts2 = ++g_tmp, tl2 = ++g_tmp, tv2 = ++g_tmp;
  emit_indent(b, indent);
  buf_printf(b, "sp_Range _t%d = ", tr); emit_expr(c, w->recv, b); buf_puts(b, ";\n");
  /* over a Float end CRuby yields Floats: the walk's values are those
     Floats exactly, so a Float parameter (a literal the inference saw)
     takes them as they are; any other says it cannot. A block that
     takes no value (block_takes_no_values) never sees
     them, and counts the walk as CRuby does */
  { Scope *bsc = comp_scope_of(c, w->block);
    LocalVar *plv = (bsc && w->param) ? scope_local(bsc, w->param) : NULL;
    if (!block_takes_no_values(c, w->block) && (!plv || plv->type != TY_FLOAT)) {
      emit_indent(b, indent);
      buf_printf(b, "sp_range_int_only(_t%d, \"Range#step\");\n", tr);
    } }
  emit_indent(b, indent);
  /* (the block form: CRuby's range_step raises the iteration's message for
     a beginless Range once the step is evaluated, before it looks at it) */
  buf_printf(b, "if (_t%d.nobeg) { ", tr);
  if (sargc >= 1) { buf_puts(b, "(void)("); emit_expr_for_effect(c, sargv[0], b); buf_puts(b, "); "); }
  buf_puts(b, "sp_raise_cls(\"ArgumentError\", \"#step iteration for beginless ranges is meaningless\"); }\n");
  emit_indent(b, indent);
  buf_printf(b, "sp_int _t%d = ", ts2); emit_range_step_stride(c, sargc, sargv, 0, b); buf_puts(b, ";\n");
  emit_indent(b, indent);
  /* a zero step never advances; a negative one walks DOWN from the
     begin to the end, as CRuby 4.0 does ((5..1).step(-1) is 5,4,3,2,1;
     (1..5).step(-1) nothing), and forever from an endless range */
  buf_printf(b, "if (_t%d == 0) sp_raise_cls(\"ArgumentError\", \"step can't be 0\");\n", ts2);
  char elem[200];
  snprintf(elem, sizeof elem, "_t%d", tv2);
  if (range_lit_int_span(c, w->recv) >= 0) {
    /* one with an Integer begin and end counts its passes, which a
       block loop's region takes in runs (emit_int_count_walk_head) */
    /* (an endless one stepping down walks to the word's bottom:
       sp_range_step_last) */
    char cnt[256], from[256], f[40], s[32];
    snprintf(cnt, sizeof cnt, "sp_range_walk_count(_t%d.first, sp_range_step_last(_t%d, _t%d), sp_range_step_excl(_t%d, _t%d), _t%d)",
             tr, tr, ts2, tr, ts2, ts2);
    snprintf(from, sizeof from, "sp_range_walk_from(_t%d.first, sp_range_step_last(_t%d, _t%d), sp_range_step_excl(_t%d, _t%d), _t%d)",
             tr, tr, ts2, tr, ts2, ts2);
    snprintf(f, sizeof f, "_t%d.first", tr); snprintf(s, sizeof s, "_t%d", ts2);
    emit_int_count_walk_head(b, indent, cnt, from, f, s, elem, sizeof elem);
  }
  else {
    emit_indent(b, indent);
    /* (a bound at either end of the word has nothing past it to stop at:
       the Range that leaves empty is the guard's) */
    buf_printf(b, "sp_int _t%d = _t%d.last - (_t%d.excl && !_t%d.noend && _t%d.last != INTPTR_MIN ? 1 : 0);\n", tl2, tr, tr, tr, tr);
    int td2 = ++g_tmp;
    emit_indent(b, indent);
    buf_printf(b, "sp_int _t%d = _t%d.noend ? INTPTR_MIN : _t%d.last + (_t%d.excl && _t%d.last != INTPTR_MAX ? 1 : 0);\n",
               td2, tr, tr, tr, tr);
    char ne[240];
    snprintf(ne, sizeof ne, "(_t%d.noend || (_t%d > 0 ? _t%d.first < _t%d.last : _t%d.first > _t%d.last) || (!_t%d.excl && _t%d.first == _t%d.last))",
             tr, ts2, tr, tr, tr, tr, tr, tr, tr);
    char v[32], f[40], s[32], l[80];
    snprintf(v, sizeof v, "_t%d", tv2); snprintf(f, sizeof f, "_t%d.first", tr);
    snprintf(s, sizeof s, "_t%d", ts2); snprintf(l, sizeof l, "(_t%d > 0 ? _t%d : _t%d)", ts2, tl2, td2);
    emit_indent(b, indent);
    emit_range_walk_head(b, indent, v, 1, f, s, l, ne);
  }
  emit_walk_member(c, w, TY_INT, elem, b, indent);
  return 1;
}

static int emit_float_range_step(Compiler *c, const IterWalk *w, TyKind rt, int sargc, const int *sargv, Buf *b, int indent) {
  int tr = ++g_tmp, ts2 = ++g_tmp, tn2 = ++g_tmp, ti2 = ++g_tmp;
  emit_indent(b, indent);
  buf_printf(b, "sp_FloatRange _t%d = ", tr);
  emit_step_frange_recv(c, w->recv, rt, b);
  buf_puts(b, ";\n");
  emit_indent(b, indent);
  buf_printf(b, "sp_float _t%d = ", ts2); emit_range_step_stride(c, sargc, sargv, 1, b); buf_puts(b, ";\n");
  emit_indent(b, indent);
  buf_printf(b, "sp_float _t%d = sp_frange_step_count(_t%d, _t%d);\n", tn2, tr, ts2);
  emit_indent(b, indent);
  buf_printf(b, "for (sp_int _t%d = 0; (sp_float)_t%d < _t%d; _t%d++) {\n", ti2, ti2, tn2, ti2);
  char elem[96]; snprintf(elem, sizeof elem, "sp_frange_step_at(_t%d, _t%d, _t%d)", tr, ts2, ti2);
  emit_walk_member(c, w, TY_FLOAT, elem, b, indent);
  return 1;
}

static int emit_number_range_step(Compiler *c, const IterWalk *w, TyKind rt, int sargc, const int *sargv, Buf *b, int indent) {
  /* a Rational step walks the boxed sequence from the begin */
  if (rt == TY_RANGE && an_range_step_rat(c, w->id, 0)) {
    emit_indent(b, indent); buf_puts(b, "{ ");
    int tc = emit_range_rat_step_for(c, w->recv, sargc ? sargv[0] : -1, 0, b);
    buf_puts(b, " {\n");
    emit_scalar_temp(c, w->block, w->param, w->local, TY_POLY, tc, b, indent + 1);
    emit_loop_body(c, w->body, b, indent + 1);
    emit_indent(b, indent); buf_puts(b, "} }\n");
    return 1;
  }
  /* CRuby's range_step walks an Integer range with ruby_float_step when
     the step or the end is a Float, as the Float range below: its bounds
     as written, which the Integer walk's first / last / excl do not hold
     for a walk down (5..-2.5 stops at -1.0, 1..-Float::INFINITY never
     stops) nor for an end past the word */
  int fwalk = rt == TY_FLOAT_RANGE ||
              (rt == TY_RANGE && ((sargc == 1 && repr_as_ty(c, sargv[0]) == TY_FLOAT) || range_lit_steps_floats(c, w->recv)));
  if (sargc <= 1) {
    if (fwalk) return emit_float_range_step(c, w, rt, sargc, sargv, b, indent);
    return emit_integer_range_step(c, w, sargc, sargv, b, indent);
  }
  /* Preserve the materialized fallback for other call shapes. */
  int t = ++g_tmp, ti = ++g_tmp;
  Buf ab; memset(&ab, 0, sizeof ab);
  TyKind at, et; const char *aty;
  if (rt == TY_FLOAT_RANGE) {
    /* (1.0..2.0).step(0.5) { } -> the float step array, then iterate it */
    int trf = ++g_tmp;
    buf_printf(&ab, "({ sp_FloatRange _t%d = ", trf); emit_expr(c, w->recv, &ab);
    buf_printf(&ab, "; sp_FloatArray_from_step(_t%d.first, _t%d.last, ", trf, trf); emit_float_expr(c, sargv[0], &ab);
    buf_printf(&ab, ", _t%d.excl); })", trf);
    at = TY_FLOAT_ARRAY; et = TY_FLOAT; aty = "sp_FloatArray";
  }
  else {
    at = emit_range_step_array(c, w->id, &ab);
    aty = at == TY_FLOAT_ARRAY ? "sp_FloatArray" : "sp_IntArray";
    et = at == TY_FLOAT_ARRAY ? TY_FLOAT : TY_INT;
  }
  emit_indent(b, indent);
  buf_printf(b, "%s *_t%d = %s; SP_GC_ROOT(_t%d);\n", aty, t, ab.p ? ab.p : "", t);
  free(ab.p);
  emit_indent(b, indent);
  buf_printf(b, "for (sp_int _t%d = 0; _t%d < _t%d->len; _t%d++) {\n", ti, ti, t, ti);
  char elem[64]; snprintf(elem, sizeof elem, "_t%d->data[_t%d]", t, ti);
  emit_walk_member(c, w, et, elem, b, indent);
  return 1;
}

static int emit_times_walk(Compiler *c, const IterWalk *w, int big, Buf *b, int indent) {
  int t = ++g_tmp;
  Buf rb; memset(&rb, 0, sizeof rb);
  if (big || !emit_scalar_recv_maybe_nil(c, w->recv, "times", &rb)) emit_int_expr(c, w->recv, &rb);
  /* The count is evaluated ONCE, so a receiver that can change (or change
     something) between rounds has to be hoisted: spliced into the loop
     condition, `rng.next_int(n).times` re-rolled the die every round, and
     `k.times { k = 1 }` read the block's k and ran once. Only a literal
     stays in place, as a Range's or a for loop's bound is hoisted. */
  if (nt_kind(c->nt, w->recv) != NK_IntegerNode) {
    int tn = ++g_tmp;
    emit_indent(b, indent);
    buf_printf(b, "sp_int _t%d = %s;\n", tn, rb.p ? rb.p : "0");
    free(rb.p); memset(&rb, 0, sizeof rb);
    buf_printf(&rb, "_t%d", tn);
  }
  /* an IO::Buffer loop element by element runs its chunks first (hv_emit) */
  char vs[32] = "0", vn[32];
  int hv = !big && hv_emit(c, w->id, rb.p, b, indent, vs, vn, sizeof vs);
  /* other arrays read at the count, in place (hcv_begin): every pass's
     count lies in [0, n) */
  char tbic[300]; snprintf(tbic, sizeof tbic, "lv_%s", w->local ? w->local : "");
  void *hcv = w->local && !big ? hcv_begin(c, w->id, w->body, w->block, w->param, tbic, rb.p, -1, 0, &b) : NULL;
  /* `a.size.times` inside another loop's cached region: a proved loop
     over a (hc_count_loop_begin) */
  HcCountSave hcs; memset(&hcs, 0, sizeof hcs);
  if (w->local && !big && !hv) hc_count_loop_begin(c, w->recv, w->body, w->param, tbic, &hcs);
  emit_indent(b, indent);
  buf_printf(b, "for (sp_int _t%d = %s; _t%d < ", t, vs, t);
  buf_puts(b, hv ? vn : rb.p); buf_printf(b, "; _t%d++) {\n", t);
  emit_walk_temp(c, w, TY_INT, t, b, indent);
  hc_count_loop_end(&hcs);
  hcv_end(c, hcv, indent);
  free(rb.p);
  return 1;
}

/* Keep the exact boxed sequence for finite Rational walks. A boxed
   limit may be nil even when the receiver is a Float. */
static int emit_numeric_step_boxed(Compiler *c, const IterWalk *w, TyKind rt, int sargc, const int *sargv, Buf *b, int indent) {
  int tc = ++g_tmp, tl = ++g_tmp, ts = ++g_tmp;
  emit_indent(b, indent); buf_printf(b, "sp_RbVal _t%d = ", tc);
  if (rt == TY_RATIONAL) { buf_puts(b, "sp_box_rational("); emit_expr(c, w->recv, b); buf_puts(b, ")"); }
  else emit_boxed(c, w->recv, b);
  buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d);\n", tc);
  emit_indent(b, indent);
  if (sargc) emit_root_boxed_node(c, sargv[0], tl, "\n", b);
  else emit_root_rbval(b, tl, NULL, "\n");
  emit_indent(b, indent); buf_printf(b, "sp_RbVal _t%d = ", ts);
  if (sargc >= 2) { if (!emit_num_step_poly(c, sargv[1], TY_POLY, w->id, b)) emit_boxed(c, sargv[1], b); } else buf_puts(b, "sp_box_int(1)");
  buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d);\n", ts);
  emit_indent(b, indent);
  emit_boxed_step_head(b, tc, tl, ts, "0", NULL, 1);
  buf_puts(b, " {\n");
  emit_walk_temp(c, w, TY_POLY, tc, b, indent);
  return 1;
}

static int emit_open_integer_step(Compiler *c, const IterWalk *w, int sargc, const int *sargv, Buf *b, int indent) {
  int tr = step_recv_hoists(c, w->id, sargc, sargv) ? step_bind_recv(c, w->id, w->recv, "sp_int", emit_step_recv_int, sargc, sargv, b, indent) : 0;
  int t = ++g_tmp, ts = ++g_tmp;
  emit_indent(b, indent); buf_printf(b, "sp_int _t%d = ", ts);
  if (sargc >= 2) { if (!emit_num_step_poly(c, sargv[1], TY_INT, w->id, b)) emit_int_expr(c, sargv[1], b); } else buf_puts(b, "1");
  buf_puts(b, ";\n");
  emit_indent(b, indent);
  buf_printf(b, "if (_t%d == 0) sp_raise_cls(\"ArgumentError\", \"step can't be 0\");\n", ts);
  emit_indent(b, indent);
  buf_printf(b, "for (sp_int _t%d = ", t); if (tr) buf_printf(b, "_t%d", tr); else emit_step_recv_int(c, w->recv, b);
  buf_printf(b, "; ; _t%d += _t%d) {\n", t, ts);
  emit_walk_temp(c, w, TY_INT, t, b, indent);
  return 1;
}

static int emit_integer_step(Compiler *c, const IterWalk *w, int sargc, const int *sargv, Buf *b, int indent) {
  int t = ++g_tmp, tl = ++g_tmp, ts = ++g_tmp, tv = 0;
  int tr = nt_kind(c->nt, w->recv) == NK_IntegerNode ? 0 : step_bind_recv(c, w->id, w->recv, "sp_int", emit_step_recv_int, sargc, sargv, b, indent);
  if (repr_of(c, sargv[0]).kind == RK_BOXED) {
    char tvs[32]; tv = ++g_tmp; snprintf(tvs, sizeof tvs, "_t%d", tv);
    emit_indent(b, indent); emit_root_boxed_node(c, sargv[0], tv, "\n", b);
    emit_indent(b, indent); buf_printf(b, "sp_int _t%d = _t%d.tag == SP_TAG_NIL ? 0 : ", tl, tv);
    emit_unbox_text(c, TY_INT, tvs, b); buf_puts(b, ";\n");
  }
  long long lit_l = 0, lit_s = 1;
  int lit_l_ok = 0, lit_s_ok = sargc < 2;
  if (!tv) {
    Buf lb; memset(&lb, 0, sizeof lb); emit_int_expr(c, sargv[0], &lb);
    lit_l_ok = c_int_literal_text(lb.p, &lit_l);
    emit_indent(b, indent); buf_printf(b, "sp_int _t%d = %s;\n", tl, lb.p ? lb.p : "0");
    free(lb.p);
  }
  /* a step typed Bignum: the counter steps by its magnitude
     (sp_int_loop_next_by), where the conversion to the counter's
     sp_int raised for one past the word */
  if (!tv && sargc >= 2 && repr_of(c, sargv[1]).kind != RK_BOXED && repr_as_ty(c, sargv[1]) == TY_BIGINT) {
    int tu = ++g_tmp, tp = ++g_tmp, tg = ++g_tmp;
    emit_indent(b, indent); buf_printf(b, "int _t%d, _t%d; uintptr_t _t%d = sp_bigint_step_by(", tu, tp, ts);
    emit_expr(c, sargv[1], b); buf_printf(b, ", &_t%d, &_t%d);\n", tu, tp);
    emit_indent(b, indent);
    buf_printf(b, "if (_t%d == 0 && !_t%d) sp_raise_cls(\"ArgumentError\", \"step can't be 0\");\n", ts, tp);
    emit_indent(b, indent);
    buf_printf(b, "for (sp_int _t%d = ", t); if (tr) buf_printf(b, "_t%d", tr); else emit_expr(c, w->recv, b);
    buf_printf(b, ", _t%d = _t%d ? _t%d <= _t%d : _t%d >= _t%d; _t%d; _t%d = sp_int_loop_next_by(&_t%d, _t%d, _t%d, _t%d, _t%d)) {\n",
               tg, tu, t, tl, t, tl, tg, tg, t, tl, tu, ts, tp);
    emit_walk_temp(c, w, TY_INT, t, b, indent);
    return 1;
  }
  emit_indent(b, indent); buf_printf(b, "sp_int _t%d = ", ts);
  if (sargc >= 2) {
    Buf sbf; memset(&sbf, 0, sizeof sbf);
    if (!emit_num_step_poly(c, sargv[1], TY_INT, w->id, &sbf)) emit_int_expr(c, sargv[1], &sbf);
    lit_s_ok = c_int_literal_text(sbf.p, &lit_s);
    buf_puts(b, sbf.p ? sbf.p : "0");
    free(sbf.p);
  }
  else buf_puts(b, "1");
  buf_puts(b, ";\n");
  emit_indent(b, indent);
  buf_printf(b, "if (_t%d == 0) sp_raise_cls(\"ArgumentError\", \"step can't be 0\");\n", ts);
  emit_indent(b, indent);
  /* the limit is the counter's last value: it steps only while the
     next one is within it (sp_int_loop_next), so a limit near 2**63-1
     ends the loop where `_t += step` went past it and round forever;
     a nil limit has no last value and steps on */
  int tg = ++g_tmp;
  buf_printf(b, "for (sp_int _t%d = ", t); if (tr) buf_printf(b, "_t%d", tr); else emit_expr(c, w->recv, b);
  if (tv) buf_printf(b, ", _t%d = _t%d.tag == SP_TAG_NIL || (_t%d >= 0 ? _t%d <= _t%d : _t%d >= _t%d);"
                        " _t%d; _t%d = _t%d.tag == SP_TAG_NIL ? (_t%d += _t%d, 1) : sp_int_loop_next(&_t%d, _t%d, _t%d)) {\n",
                     tg, tv, ts, t, tl, t, tl, tg, tg, tv, t, ts, t, tl, ts);
  /* a literal last value and step whose sum is an sp_int on every target,
     32-bit ones too (`341.step(589, 8)`): the counter cannot pass the last
     value by wrapping, so it steps by `+=` and is tested against it, as
     before sp_int_loop_next, which cost a hot loop (optcarrot's PPU main
     loop) its folded test */
  else if (lit_l_ok && lit_s_ok && lit_s != 0 &&
           lit_l > -(1LL << 30) && lit_l < (1LL << 30) && lit_s > -(1LL << 30) && lit_s < (1LL << 30))
    buf_printf(b, "; _t%d %s _t%d; _t%d += _t%d) {\n", t, lit_s > 0 ? "<=" : ">=", tl, t, ts);
  else buf_printf(b, ", _t%d = _t%d >= 0 ? _t%d <= _t%d : _t%d >= _t%d; _t%d; _t%d = sp_int_loop_next(&_t%d, _t%d, _t%d)) {\n",
                  tg, ts, t, tl, t, tl, tg, tg, t, tl, ts);
  emit_walk_temp(c, w, TY_INT, t, b, indent);
  return 1;
}

static int emit_float_step(Compiler *c, const IterWalk *w, int no_limit, int sargc, const int *sargv, Buf *b, int indent) {
  int tb = step_bind_recv(c, w->id, w->recv, "sp_float", emit_step_recv_float, sargc, sargv, b, indent), tl = ++g_tmp, ts = ++g_tmp, tn = ++g_tmp, ti = ++g_tmp;
  /* the limit and the step through the Float slot's conversion: a BOXED
     one (an Integer local under --int-overflow=promote, the argument of a
     boxed receiver's Float arm) unboxes, a typed Integer widens, and a
     non-Numeric is CRuby's TypeError rather than a C build error (#4774) */
  /* Evaluate an explicit limit before the stride. An omitted limit
     has no expression and takes its sign from the stride. */
  if (!no_limit) {
    emit_indent(b, indent); buf_printf(b, "sp_float _t%d = ", tl);
    emit_float_expr(c, sargv[0], b); buf_puts(b, ";\n");
  }
  emit_indent(b, indent); buf_printf(b, "sp_float _t%d = ", ts);
  if (sargc >= 2) { if (!emit_num_step_poly(c, sargv[1], TY_FLOAT, w->id, b)) emit_float_expr(c, sargv[1], b); } else buf_puts(b, "SP_FLT(1.0)");
  buf_puts(b, ";\n");
  if (no_limit) {
    emit_indent(b, indent);
    buf_printf(b, "sp_float _t%d = _t%d < 0 ? -HUGE_VAL : HUGE_VAL;\n", tl, ts);
  }
  /* a zero step never advances, so CRuby rejects it outright (#3648) */
  emit_indent(b, indent);
  buf_printf(b, "if (_t%d == 0) sp_raise_cls(\"ArgumentError\", \"step can't be 0\");\n", ts);
  emit_indent(b, indent);
  /* keep the count as a float: NaN begin/limit/step makes `i < NaN` false
     (0 iterations, matching CRuby) instead of UB from casting NaN to int
     (#3010) */
  buf_printf(b, "sp_float _t%d = sp_float_step_size(_t%d, _t%d, _t%d, 0);\n", tn, tb, tl, ts);
  emit_indent(b, indent);
  buf_printf(b, "for (sp_int _t%d = 0; (sp_float)_t%d < _t%d; _t%d++) {\n", ti, ti, tn, ti);
  char elem[96]; snprintf(elem, sizeof elem, "sp_float_step_at(_t%d, _t%d, _t%d, _t%d)", tb, tl, ts, ti);
  emit_walk_member(c, w, TY_FLOAT, elem, b, indent);
  return 1;
}

/* Return -1 to leave a different receiver to the remaining arms. */
static int emit_step_walk(Compiler *c, const IterWalk *w, Repr rr, Buf *b, int indent) {
  int argc;
  const int *args = nt_call_args(c->nt, w->id, &argc);
  TyKind rt = rr.as_ty;
  if (rt == TY_TIME_RANGE) return emit_time_range_step(c, w, argc, args, b, indent);
  if (rt == TY_RANGE || rt == TY_FLOAT_RANGE)
    return emit_number_range_step(c, w, rt, argc, args, b, indent);
  if (rt == TY_RATIONAL || rr.big || (rt == TY_POLY && an_rat_value(c, w->recv)) ||
      (rt == TY_INT && an_int_step_boxed(c, w->id, 0)) ||
      (rt == TY_FLOAT && an_float_step_dynamic_limit(c, w->id)))
    return emit_numeric_step_boxed(c, w, rt, argc, args, b, indent);
  if (!ty_is_int_or_float(rt)) return -1;

  int open = !argc || nt_kind(c->nt, args[0]) == NK_NilNode;
  int floating = rt == TY_FLOAT || (!open && repr_as_ty(c, args[0]) == TY_FLOAT) ||
                 (argc >= 2 && repr_as_ty(c, args[1]) == TY_FLOAT);
  if (floating) return emit_float_step(c, w, open, argc, args, b, indent);
  if (open) return emit_open_integer_step(c, w, argc, args, b, indent);
  return emit_integer_step(c, w, argc, args, b, indent);
}

static int emit_iteration_stmt_body(Compiler *c, int id, Buf *b, int indent) {
  const NodeTable *nt = c->nt;
  int block = nt_ref(nt, id, "block");
  if (block < 0) return 0;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (!name) return 0;
  /* A `&.` call has to reach the safe-nav guard first: this lowering walks the
     receiver and never looks at the operator, so `v&.each { }` handed a nil to
     sp_poly_iter_check and raised where CRuby answers nil. Stand down only
     BEFORE the guard runs -- it re-enters this emission on the guarded temp
     with g_sn_skip set, and that pass has to lower normally. */
  if (nt_safe_nav(nt, id) && g_cg.arm.sn_skip != id &&
      recv >= 0 && repr_of(c, recv).kind == RK_BOXED) return 0;
  /* CRuby checks arity and argument classes at dispatch, before the
     iteration starts: a loop emitted here never reaches emit_call, so both
     guards run here too (3.step(4, 1, 2) { } ran the loop with the extra
     argument dropped; 1.upto("a") { } emitted a pointer/int comparison). */
  { Buf gb; memset(&gb, 0, sizeof gb);
    if (emit_builtin_arity_guard(c, id, &gb) || emit_arg_type_guards(c, id, &gb)) {
      emit_indent(b, indent);
      buf_printf(b, "%s;\n", gb.p ? gb.p : "");
      free(gb.p);
      return 1;
    }
    free(gb.p); }
  /* A poly receiver whose name a user class also owns as a block-taking
     method: the loops below walk the receiver as a builtin container, which
     answers empty when the value is the user object. The cls_id dispatch is
     the only emitter with arms for both (#3409). */
  if (g_arm.each_inline != id && poly_block_call_needs_dispatch(c, id))
    return each_split_applies(c, id) ? emit_each_split(c, id, 0, b, indent) : 0;

  uint8_t op = iter_op_of(name);
  if (is_enum_stream_walk(c, id))
    return emit_enum_stream_walk(c, id, recv, block, op == ITER_OP_EACH_WITH_INDEX, b, indent);

  int rfb = resolve_forwarded_block(c, block);
  if (rfb < 0 || nt_kind(nt, rfb) == NK_BlockArgumentNode)
    return emit_forwarded_iteration(c, id, recv, name, rfb, b, indent);
  /* An inlined anonymous & uses the caller's literal block (#4618). */
  if (rfb != block) {
    block = rfb;
    g_fwd_splice_body = nt_ref(nt, block, "body");
  }
  if (cplan_kernel_loop(c, id)) return emit_kernel_loop_stmt(c, id, block, b, indent);

  if (recv < 0) return 0;
  int body = nt_ref(nt, block, "body");
  const char *p0_orig = block_param_name(c, block, 0);
  const char *p0 = p0_orig ? rename_local(p0_orig) : NULL;
  Repr rr = repr_of(c, recv);
  TyKind rt = rr.as_ty;

  IterWalk walk = {id, recv, block, body, p0_orig, p0};
  /* An Integer's upto, downto or step to an object of a class with no
     #coerce: the walk's first comparison fails, CRuby's ArgumentError naming
     the object's class (its #to_int is not asked) */
  if ((op == ITER_OP_UPTO || op == ITER_OP_DOWNTO || op == ITER_OP_STEP) && rt == TY_INT &&
      repr_of(c, recv).kind != RK_BOXED) {
    int ac; const int *av = call_args(c->nt, id, &ac);
    if (ac == 1 && av && num_arg_cannot_coerce(c, id, av[0])) {
      emit_indent(b, indent); buf_puts(b, "(void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, ");\n");
      emit_indent(b, indent); buf_puts(b, "(void)("); emit_expr_for_effect(c, av[0], b); buf_puts(b, ");\n");
      emit_indent(b, indent);
      buf_printf(b, "sp_raise_cls(\"ArgumentError\", \"comparison of Integer with %s failed\");\n",
                 class_ruby_name(c, ty_object_class(repr_as_ty(c, av[0]))));
      return 1;
    }
  }
  if (rt == TY_RANGE && range_enum_redispatch(c, id) && g_argov.n < MAX_ARG_OVERRIDE)
    return emit_range_redispatch(c, &walk, op, rr, b, indent);
  if (rt == TY_STR_RANGE && is_range_member_walk(name))
    return emit_string_range_walk(c, id, recv, block, op == ITER_OP_STEP, b, indent);
  if (rt == TY_OBJ_RANGE && (is_each_name(name) || op == ITER_OP_STEP))
    return emit_object_range_walk(c, id, recv, block, op == ITER_OP_STEP, b, indent);

  if (op == ITER_OP_TIMES && (rt == TY_INT || rr.big))
    return emit_times_walk(c, &walk, rr.big, b, indent);
  if (op == ITER_OP_STEP) {
    Buf bad; memset(&bad, 0, sizeof bad);
    if (emit_num_step_bad_step(c, id, &bad)) {
      emit_indent(b, indent);
      buf_printf(b, "(void)%s;\n", bad.p);
      free(bad.p);
      return 1;
    }
    free(bad.p);
    int rv = emit_step_walk(c, &walk, rr, b, indent);
    if (rv >= 0) return rv;
  }

  { int rv = iter_boxed_str_block_arm(c, id, b, indent, name, recv, rt); if (rv >= 0) return rv; }

  { int rv = iter_hash_arms(c, b, indent, block, name, recv, body, p0, rt); if (rv >= 0) return rv; }

  { int rv = iter_ewi_zip_poly_arms(c, id, b, indent, nt, block, name, recv, body, p0_orig, p0, rt); if (rv >= 0) return rv; }

  { int rv = iter_enum_poly_walk_arms(c, id, b, indent, nt, block, name, recv, body, p0_orig, p0, rt); if (rv >= 0) return rv; }

  { int rv = iter_combination_cons_arms(c, id, b, indent, nt, block, name, recv, body, p0, rt); if (rv >= 0) return rv; }

  { int rv = iter_range_upto_arms(c, id, b, indent, nt, block, name, recv, body, p0_orig, p0, rt); if (rv >= 0) return rv; }

  { int rv = iter_tap_slice_string_arms(c, id, b, indent, nt, block, name, recv, body, p0_orig, p0, rt); if (rv >= 0) return rv; }

  return 0;
}

/* ---- interpolation ---- */

/* _t<t>, the match a gsub or a scan puts back into the registers when its
   block has run for the last time (sp_re_kept_match) */
void emit_kept_match(int t, Buf *b) {
  buf_printf(b, "sp_re_kept_match _t%d; _t%d.str = NULL; _t%d.gen = 0; SP_GC_ROOT_STR(_t%d.str);"
                " _t%d.big = NULL; SP_GC_ROOT(_t%d.big);", t, t, t, t, t, t);
}

/* ...for a scan that took its matches before the first turn, so `$~` is the
   last of them already. *end goes after the loop's condition: it puts the
   match back when the matches run out, not when the block breaks. */
void emit_scan_kept_match(int t, Buf *b, char *end, size_t n) {
  emit_kept_match(t, b);
  buf_printf(b, " sp_re_keep_match(&_t%d);", t);
  snprintf(end, n, " || (sp_re_put_back_match(&_t%d), 0)", t);
}

/* a scan whose subject the run-time check watches
   (scan_rtcheck, set where the share facts cannot vouch that its block
   leaves the subject alone, and the block changes Strings only by growing
   or clearing the subject's own local, which it never rebinds): the
   length of that local's String is taken before the first turn, and
   *step, which the loop runs after each turn the block returns from,
   raises CRuby's RuntimeError when it changed (rb_str_scan's
   str_mod_check). A `break` leaves the loop without it, as CRuby's does.
   The matches are taken before the first turn; with no change that keeps
   the length allowed, an unchanged length is unchanged bytes. *step is
   empty for any other scan. */
void emit_scan_rtcheck_open(Compiler *c, int id, int recv, Buf *pre, int indent, char *step, size_t n) {
  step[0] = 0;
  int mark = (int)nt_int(c->nt, id, "scan_rtcheck", 0);
  if (!mark) return;
  int tl = ++g_tmp;
  if (mark == 2) {
    /* (the subject's String itself, held across the turns) */
    int th = ++g_tmp;
    Buf hb; memset(&hb, 0, sizeof hb);
    emit_strbuf_handle_of(c, recv, &hb);
    emit_indent(pre, indent);
    emit_root_ptr(pre, "sp_String", th, hb.p ? hb.p : "NULL", "\n");
    free(hb.p);
    emit_indent(pre, indent);
    buf_printf(pre, "int64_t _t%d = sp_str_byte_len(sp_strbuf_read(_t%d));\n", tl, th);
    snprintf(step, n, ", (SP_UNLIKELY(sp_str_byte_len(sp_strbuf_read(_t%d)) != _t%d) ? sp_raise_cls(\"RuntimeError\", \"string modified\") : (void)0)",
             th, tl);
    return;
  }
  Buf rb; memset(&rb, 0, sizeof rb);
  /* (a boxed subject, the String arm of a dispatch, is read as its String) */
  if (repr_as_ty(c, recv) == TY_POLY) emit_str_expr(c, recv, &rb);
  else emit_expr(c, recv, &rb);
  emit_indent(pre, indent);
  buf_printf(pre, "int64_t _t%d = sp_str_byte_len(%s);\n", tl, rb.p ? rb.p : "NULL");
  snprintf(step, n, ", (SP_UNLIKELY(sp_str_byte_len(%s) != _t%d) ? sp_raise_cls(\"RuntimeError\", \"string modified\") : (void)0)",
           rb.p ? rb.p : "NULL", tl);
  free(rb.p);
}
