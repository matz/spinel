/* location.c -- Thread::Backtrace::Location: a frame of Kernel#caller_locations.

   A Location keeps what the line of Kernel#caller says of the frame
   (fx_bt_build): the path, the line and the label, and the base label
   beside them. The frames live on the C stack, which the call leaves, so
   a Location is made at the call and holds the strings. */

#include "fluxpinel.h"

typedef struct {
  sp_int cls_id;            /* first, as in an object of spinel */
  const char *path;         /* the path of the file, as the backtrace writes it */
  const char *real;         /* the real path of a loaded file (absolute_path), else NULL */
  const char *label;        /* "block in A#m" (a heap String) */
  const char *base_label;   /* "m" (a heap String) */
  int line;                 /* 0 for a frame before its first statement */
  uint8_t file;             /* 1 for a file on disk, 0 for eval, -e or stdin */
} FxLocation;

static FxClass *fx_location_cls;

static void fx_location_scan(void *p) {
  FxLocation *l = (FxLocation *)p;
  sp_mark_string(l->label);
  sp_mark_string(l->base_label);
}

/* The class Thread::Backtrace::Location, under the module Thread::Backtrace:
   a native class, whose instance is a C struct. */
static void fx_location_init(void) {
  FxClass *thread = fx_builtin("Thread");
  FxClass *bt = fx_class_new("Thread::Backtrace", 1, NULL, thread);
  fx_const_set(thread, sp_sym_intern("Backtrace"), fx_class_box(bt));
  fx_location_cls = fx_class_new("Thread::Backtrace::Location", 0, L.object, bt);
  fx_location_cls->native = 1;
  fx_const_set(bt, sp_sym_intern("Location"), fx_class_box(fx_location_cls));
}

/* A Location is made only by the runtime: new and allocate of it, and of a subclass, refuse */
static int fx_location_class(const FxClass *k, const char *name, sp_RbVal *out) {
  (void)out;
  if (!fx_location_cls || (strcmp(name, "new") && strcmp(name, "allocate")) ||
      !fx_class_inherits((FxClass *)k, fx_location_cls))
    return 0;
  if (name[0] == 'n') sp_raise_nomethod(sp_nomethod_msg(name, fx_class_box(k)));
  sp_raise_cls("TypeError", sp_sprintf("allocator undefined for %s", k->name));
}

static int fx_is_location(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && fx_location_cls && v.cls_id == fx_location_cls->inst_id && v.v.p;
}

/* The base label of a frame, as CRuby gives it: the name of the method of
   a method frame or of a block in one, "<main>" for the main program and
   its blocks, the label of the others. A heap String. */
static const char *fx_bt_base_label(const FxTrace *t) {
  switch (t->kind) {
    case FX_TR_METHOD:
    case FX_TR_BLOCK:
      return t->method ? sp_sprintf("%s", sp_sym_to_s(t->method->name)) : fx_bt_scope(t);
    case FX_TR_CLASS:
    case FX_TR_MODULE:
    case FX_TR_SCLASS: return fx_bt_scope(t);
    case FX_TR_BUILTIN: return sp_sprintf("%s", t->bname);
    default: return sp_sprintf(t->kind == FX_TR_TOP && t->levels ? "<top (required)>" : "<main>");
  }
}

/* One Location for the trace frame t. */
static sp_RbVal fx_location_at(const FxTrace *t) {
  SP_GC_SAVE();
  const pm_node_t *n = t->at ? t->at : t->body;
  const char *label = fx_bt_label(t);
  SP_GC_ROOT_STR(label);
  const char *base = fx_bt_base_label(t);
  SP_GC_ROOT_STR(base);
  FxLocation *l = (FxLocation *)sp_gc_alloc(sizeof *l, NULL, fx_location_scan);
  l->cls_id = fx_location_cls->inst_id;
  l->label = label;
  l->base_label = base;
  const FxSource *src = n ? fx_source_of(n) : NULL;
  l->path = src ? src->path : L.path;
  l->real = src && src->file ? src->real : NULL;
  l->file = (uint8_t)(src ? src->file : 0);
  l->line = n ? fx_line(n) : 0;
  return sp_box_obj(l, (int)l->cls_id);
}

/* Kernel#caller_locations: the Locations of the frames of s below top, the
   innermost first, after the skip innermost ones, at most len of them
   (-1 for all), as fx_bt_build lists their lines. */
static sp_RbVal fx_locations_build(const FxFrameStack *s, int top, int skip, sp_int len) {
  SP_GC_SAVE();
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (int d = top - 1 - skip; d >= 0 && (len < 0 || a->len < len); d--) {
    if (fx_bt_unstarted(&s->tr[d])) continue;
    sp_PolyArray_push(a, fx_location_at(&s->tr[d]));
  }
  return sp_box_poly_array(a);
}

/* The frames a raise unwinds, copied as they are: the Locations are made of
   them only when backtrace_locations is read (fx_bt_locations), so a raise
   makes one object. The copy is boxed to live in the exception. */
typedef struct {
  sp_int cls_id;
  int depth;
  FxTrace tr[];
} FxBtFrames;

static sp_RbVal fx_bt_frames(const FxFrameStack *s) {
  size_t n = sizeof(FxTrace) * (size_t)s->depth;
  FxBtFrames *f = (FxBtFrames *)sp_gc_alloc(sizeof *f + n, NULL, NULL);
  f->cls_id = fx_location_cls->inst_id;
  f->depth = s->depth;
  if (n) memcpy(f->tr, s->tr, n);
  return sp_box_obj(f, (int)f->cls_id);
}

static sp_RbVal fx_bt_locations(sp_Exception *e) {
  if (!e->has_bt_locs) return sp_box_nil();
  if (e->bt_locs.tag != SP_TAG_OBJ || e->bt_locs.cls_id == SP_BUILTIN_POLY_ARRAY) return e->bt_locs;
  SP_GC_SAVE();
  SP_GC_ROOT(e);
  FxBtFrames *f = (FxBtFrames *)e->bt_locs.v.p;
  FxFrameStack s = { 0 };
  s.tr = f->tr;
  sp_RbVal a = fx_locations_build(&s, f->depth, 0, -1);
  sp_gc_wb(e);
  e->bt_locs = a;
  return a;
}

/* Thread.each_caller_location([start = 1[, length]] | [range]) { |loc| ... }:
   yields each caller Location lazily, innermost first, and answers nil (or
   the break value). Accepts the same range/start/length arguments as
   Kernel#caller_locations and raises LocalJumpError only when a frame is
   actually yielded without a block, as CRuby does. */
static int fx_each_caller_location(int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  if (argc > 2) fx_arity_error(argc, 0, 2, 0);
  FxFrameStack *s = fx_fs();
  int top = s->depth;
  /* direct calls push a builtin trace frame for Thread.each_caller_location;
     step past it so start=0 is the calling Ruby frame and start=1 its caller */
  if (top > 0 && s->tr[top - 1].kind == FX_TR_BUILTIN && s->tr[top - 1].bname &&
      !strcmp(s->tr[top - 1].bname, "each_caller_location"))
    top--;
  sp_int start = 1, len = -1;
  int is_fr = argc == 1 && argv[0].tag == SP_TAG_OBJ && argv[0].cls_id == SP_BUILTIN_FLOAT_RANGE && argv[0].v.p;
  if (argc == 1 && (fx_is_range(argv[0]) || is_fr)) {
    sp_int total = 0;
    for (int d = top - 1; d >= 0; d--)
      if (!fx_bt_unstarted(&s->tr[d])) total++;
    sp_Range rg = is_fr ? sp_frange_ix(*(const sp_FloatRange *)argv[0].v.p)
                        : sp_range_ix(*(const sp_Range *)argv[0].v.p);
    const sp_Range *g = &rg;
    sp_int b = g->nobeg ? 0 : g->first, e = g->noend ? -1 : g->last;
    if (b < 0) b += total;
    if (e < 0) e += total;
    if (g->noend || !g->excl) e++;
    if (b < 0 || b >= total || e <= b) { *out = sp_box_nil(); return 1; }
    start = b;
    len = e - b;
  } else if (argc >= 1) {
    start = sp_poly_arg_int_chk(argv[0]);
    if (start < 0) sp_raise_cls("ArgumentError", sp_sprintf("negative level (%d)", (int)start));
    if (argc == 2 && argv[1].tag != SP_TAG_NIL) {
      len = sp_poly_arg_int_chk(argv[1]);
      if (len < 0) sp_raise_cls("ArgumentError", sp_sprintf("negative size (%d)", (int)len));
    }
  }
  sp_int skipped = 0, yielded = 0;
  for (int d = top - 1; d >= 0 && (len < 0 || yielded < len); d--) {
    if (fx_bt_unstarted(&s->tr[d])) continue;
    if (skipped < start) { skipped++; continue; }
    if (!blk) sp_raise_cls("LocalJumpError", "no block given");
    /* re-index s->tr[d] before yielding: the block may grow s->tr */
    sp_RbVal loc = fx_location_at(&s->tr[d]);
    SP_GC_ROOT_RBVAL(loc);
    fx_yield(blk, 1, &loc);
    if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
    yielded++;
  }
  *out = sp_box_nil();
  return 1;
}

static sp_RbVal fx_location_str(const char *s) { return fx_new_string((const uint8_t *)s, strlen(s)); }

/* The methods of a Location. */
static int fx_location_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                            sp_RbVal *out) {
  (void)argv; (void)blk;
  if (argc != 0) return 0;
  FxLocation *l = (FxLocation *)r.v.p;
  SP_GC_ROOT(l);
  if (!strcmp(name, "path")) { *out = fx_location_str(l->path); return 1; }
  /* the real path of a loaded file, which a require through a link names
     by the link in path; the main program's path, as given, from the
     working directory; nil for a frame of eval, -e or stdin */
  if (!strcmp(name, "absolute_path")) {
    if (l->real) { *out = fx_location_str(l->real); return 1; }
    if (!l->file) { *out = sp_box_nil(); return 1; }
    const char *s = sp_file_expand_path(l->path, NULL);
    SP_GC_ROOT_STR(s);
    *out = fx_location_str(s);
    return 1;
  }
  if (!strcmp(name, "lineno")) { *out = sp_box_int(l->line); return 1; }
  if (!strcmp(name, "label")) { *out = fx_location_str(l->label); return 1; }
  if (!strcmp(name, "base_label")) { *out = fx_location_str(l->base_label); return 1; }
  if (!strcmp(name, "to_s") || !strcmp(name, "inspect")) {
    const char *s = l->line ? sp_sprintf("%s:%d:in '%s'", l->path, l->line, l->label)
                            : sp_sprintf("%s:in '%s'", l->path, l->label);
    SP_GC_ROOT_STR(s);
    *out = fx_location_str(s);
    if (name[0] == 'i') *out = fx_send(*out, "inspect", 0, NULL);
    return 1;
  }
  return 0;
}

static int fx_location_responds(const char *name) {
  static const char *const names[] = { "path", "absolute_path", "lineno", "label", "base_label", "to_s", "inspect",
                                       NULL };
  for (int i = 0; names[i]; i++)
    if (!strcmp(name, names[i])) return 1;
  return 0;
}
