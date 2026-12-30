/* iter.c -- the builtin methods that take a block, Proc and Range.

   spinel emits a builtin method with a block as an inline C loop, so no
   runtime function or generated wrapper calls a block. Fluxpinel writes these
   methods here, on the poly API, and calls the block with fx_yield.

   After each block call, a method returns at once when a jump is pending
   (L.ctl): a break ends the call that passed the block, and a return
   ends a method further out. */

#include "fluxpinel.h"

static sp_RbVal fx_pair(sp_RbVal a, sp_RbVal b);

/* ---- sequences: the elements of an Array, an Integer Range or a Hash ---- */

typedef struct {
  sp_RbVal src;           /* rooted by the caller: the receiver, the items of a
                             finite Enumerator, or a walker over a generator */
  int range;
  int walk;               /* src is a walker (sp_enum_walker_boxed) */
  sp_PolyPolyHash *hash;  /* a Hash: src itself, or a poly copy of a typed one */
  sp_int i, last;
  int mark;               /* the frame of a Hash on the path of the walks, which holds the
                             next place (sp_hash_iter_relocate), or -1 */
} FxSeq;

/* A Hash that a block walks: a new key raises, and a delete moves the place
   of the walk. */
static int fx_hash_walk(const void *h) {
  return h ? sp_poly_recur_push(SP_POLY_RECUR_HASH_ITER, h, NULL) : -1;
}
static void fx_hash_walked(int *mark) {
  if (*mark >= 0) sp_poly_recur_pop(*mark);
}
#define FX_HASH_WALK(m, h) int SP_CLEANUP(fx_hash_walked) m = fx_hash_walk(h)

/* The next entry of h for the walk of the frame mark: its slot, or -1 at the end. */
static sp_int fx_hash_step(sp_PolyPolyHash *h, int mark) {
  const sp_int n = SP_HLEN(h);
  const sp_int i = sp_poly_recur_stack[mark].hash_next;
  if (i >= n) return -1;
  sp_poly_recur_stack[mark].hash_next = i + 1;
  return h->order[i];
}

/* The caller roots a FxSeq with this, after fx_seq_open. */
#define FX_SEQ_ROOT(s) SP_GC_ROOT((s).hash); SP_GC_ROOT_RBVAL((s).src); \
  FX_HASH_WALK(fx_seq_mark, (s).hash); (s).mark = fx_seq_mark

static int fx_is_range(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_RANGE && v.v.p;
}

static int fx_is_hash(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(v.cls_id) && v.v.p;
}

/* The caller roots s->src. A typed Hash gives a poly copy, which the
   caller must root through s->hash when it allocates. */
/* What each { } answers: the receiver, or for an Enumerator made from a
   value (`4.times`, `[1, 2].each`) that value, as the walk of the runtime
   answers it (sp_enum_walk_result). A generator would run again, so it
   answers itself, and so does an Enumerator of a method that answers by
   the values of its block (a stored `a.map`) and an arithmetic sequence
   (`1.step(5, 2)`). */
static sp_RbVal fx_each_answer(sp_RbVal r) {
  if (r.tag != SP_TAG_OBJ || r.cls_id != SP_BUILTIN_ENUMERATOR || !r.v.p) return r;
  const sp_Enumerator *e = (const sp_Enumerator *)r.v.p;
  if (e->gen || !(e->has_src || e->source.tag != SP_TAG_NIL)) return r;
  static const char *const by_block[] = { "select", "filter", "find_all", "reject", "map", "collect",
                                          "flat_map", "collect_concat", "filter_map", "sort_by", "min_by",
                                          "max_by", "group_by", "partition", "find", "rfind", "detect", "find_index",
                                          "sum", "count", NULL };
  for (int k = 0; e->meth && by_block[k]; k++)
    if (!strcmp(e->meth, by_block[k])) return r;
  /* the label of a sequence holds its arguments: "step(5, 2)", "%(2)" */
  if (e->meth && (!strncmp(e->meth, "step", 4) || e->meth[0] == '%')) return r;
  return sp_enum_source_answer(e);
}

/* The same after a walk to the end, whose Enumerator is src: that of
   Enumerator.new answers what its block did. */
static sp_RbVal fx_walk_answer(sp_RbVal r, sp_RbVal src) {
  if (r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_ENUMERATOR && r.v.p && ((const sp_Enumerator *)r.v.p)->gen &&
      src.tag == SP_TAG_OBJ && src.cls_id == SP_BUILTIN_ENUMERATOR && src.v.p)
    return ((const sp_Enumerator *)src.v.p)->gen_result;
  return fx_each_answer(r);
}

static int fx_seq_open(sp_RbVal r, FxSeq *s) {
  s->src = r;
  s->i = 0;
  s->range = 0;
  s->walk = 0;
  s->hash = NULL;
  if (fx_is_array(r)) return 1;
  /* a String or Symbol Range: the Enumerator of the runtime that steps one
     element at a time (sp_srange_endless_enum for an endless one,
     sp_srange_each for a bounded one; beginless raises TypeError) */
  if (r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_STR_RANGE && r.v.p) {
    const sp_StrRange *g = (const sp_StrRange *)r.v.p;
    if (!g->first) sp_raise_cls("TypeError", "can't iterate from NilClass");
    /* For one-byte ASCII endpoints the count is known without stepping
       the range. A small Array costs less than the generator Fiber. */
    if (g->last) {
      const char *a = sp_srange_first(*g), *b = sp_srange_last(*g);
      if (sp_str_byte_len(a) == 1 && sp_str_byte_len(b) == 1 &&
          (unsigned char)*a < 128 && (unsigned char)*b < 128 && *b - *a + !g->excl <= 64) {
        SP_GC_ROOT_RBVAL(r);
        s->src = sp_box_poly_array(sp_srange_items_poly(*g));
        return 1;
      }
    }
    r = s->src = sp_box_obj(g->last ? sp_srange_each(r) : sp_srange_endless_enum(r, 1), SP_BUILTIN_ENUMERATOR);
  }
  /* an Enumerator: its items, or one item at a time from a generator, so
     that an endless one stops where the block breaks */
  if (r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_ENUMERATOR && r.v.p) {
    /* a live one (each_char of a String handle) is read as a copy that
       holds its items as they are now */
    r = s->src = sp_box_obj(sp_enum_walk((sp_Enumerator *)r.v.p), SP_BUILTIN_ENUMERATOR);
    SP_GC_ROOT_RBVAL(s->src);
    sp_PolyArray *items = sp_enum_finite_items(r);
    if (items) { s->src = sp_box_poly_array(items); return 1; }
    s->src = sp_enum_walker_boxed(r);
    if (s->src.tag == SP_TAG_NIL) s->src = sp_box_poly_array(sp_Enumerator_to_a((sp_Enumerator *)r.v.p));
    else s->walk = 1;
    return 1;
  }
  if (fx_is_hash(r)) {
    s->hash = sp_poly_as_poly_poly_hash(r);
    return 1;
  }
  if (r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_FLOAT_RANGE && r.v.p) {
    const sp_FloatRange *g = (const sp_FloatRange *)r.v.p;
    sp_raise_cls("TypeError", g->omitted & SP_FRANGE_NO_BEGIN ? "can't iterate from NilClass"
                                                               : "can't iterate from Float");
  }
  if (!fx_is_range(r)) return 0;
  const sp_Range *g = (const sp_Range *)r.v.p;
  if (g->nobeg) sp_raise_cls("TypeError", "can't iterate from NilClass");
  s->range = 1;
  s->i = g->first;
  /* a Float end walks the Integers up to its floor ((1..2.5) gives 1, 2;
     (1...3.0) gives 1, 2), and an infinite one has no end */
  if (g->fe && g->fend == HUGE_VAL) s->last = INT64_MAX;
  else if (g->fe) s->last = (sp_int)floor(g->fend) - (g->excl && floor(g->fend) == g->fend);
  else s->last = g->noend ? INT64_MAX : g->excl ? g->last - 1 : g->last;
  /* (INT64_MIN...INT64_MIN) is empty: its last word minus one would wrap
     to INT64_MAX and the walk would never end */
  if (g->excl && !g->noend && !g->fe && g->last == INT64_MIN) { s->i = 0; s->last = -1; }
  return 1;
}

/* An Array is read live, so that elements that the block appends are seen. */
static int fx_seq_next(FxSeq *s, sp_RbVal *v) {
  if (s->range) {
    if (s->i > s->last) return 0;
    *v = sp_box_int(s->i);
    if (s->i == INT64_MAX) s->last = INT64_MIN;   /* an endless Range stops at the last word */
    else s->i++;
    return 1;
  }
  if (s->walk) {
    if (s->i >= sp_enum_walk_len(s->src)) return 0;
    *v = sp_enum_walk_at(s->src, s->i++);
    return 1;
  }
  if (s->hash) {
    const sp_int slot = fx_hash_step(s->hash, s->mark);
    if (slot < 0) return 0;
    *v = fx_pair(s->hash->keys[slot], s->hash->vals[slot]);
    return 1;
  }
  if (s->i >= sp_poly_length(s->src)) return 0;
  *v = sp_poly_arr_get(s->src, s->i++);
  return 1;
}

/* The elements of a sequence as a new Array. */
static sp_PolyArray *fx_seq_array(sp_RbVal r) {
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  FxSeq s;
  sp_RbVal v;
  fx_seq_open(r, &s);
  FX_SEQ_ROOT(s);
  while (fx_seq_next(&s, &v)) {
    /* a generator step that yielded several values is an Array as a value */
    if (SP_UNLIKELY(sp_poly_is_pack(v))) v = sp_box_poly_array(sp_PolyArray_dup((sp_PolyArray *)v.v.p));
    sp_PolyArray_push(a, v);
  }
  return a;
}

/* ---- helpers ---- */

static sp_RbVal fx_y1(const FxBlock *b, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  /* the item of a generator step that yielded several values: the block
     takes them as several arguments */
  if (SP_UNLIKELY(sp_poly_is_pack(v))) return fx_yield(b, (int)sp_poly_length(v), ((sp_PolyArray *)v.v.p)->data);
  return fx_yield(b, 1, &v);
}

static sp_RbVal fx_y2(const FxBlock *b, sp_RbVal v, sp_RbVal w) {
  sp_RbVal argv[2] = { v, w };
  SP_GC_ROOT_RBVAL(argv[0]);
  SP_GC_ROOT_RBVAL(argv[1]);
  return fx_yield(b, 2, argv);
}

static sp_RbVal fx_pair(sp_RbVal a, sp_RbVal b) {
  SP_GC_ROOT_RBVAL(a);
  SP_GC_ROOT_RBVAL(b);
  sp_PolyArray *p = sp_PolyArray_new();
  SP_GC_ROOT(p);
  sp_PolyArray_push(p, a);
  sp_PolyArray_push(p, b);
  return sp_box_poly_array(p);
}

/* a <=> b as a C int, through the methods of the program. */
static sp_int fx_cmp(sp_RbVal a, sp_RbVal b) {
  SP_GC_ROOT_RBVAL(a);
  SP_GC_ROOT_RBVAL(b);
  sp_RbVal c = fx_class_cmp_int(fx_send(a, "<=>", 1, &b));
  if (c.tag == SP_TAG_NIL) fx_cmp_failed(a, b);
  return c.v.i;
}

/* The result of a sort block: an Integer, or a value that compares with 0. */
static sp_int fx_cmp_result(sp_RbVal c, sp_RbVal a, sp_RbVal b) {
  if (c.tag == SP_TAG_INT) return c.v.i;
  if (c.tag == SP_TAG_NIL) fx_cmp_failed(a, b);
  return fx_cmp(c, sp_box_int(0));
}

/* A stable merge sort of the indexes idx[0..n) of vals. With blk, the
   block compares two values; else keys (or vals) compare with <=>. */
typedef struct {
  sp_PolyArray *vals, *keys;
  const FxBlock *blk;
} FxSortCtx;

static sp_int fx_sort_cmp(const FxSortCtx *c, sp_int i, sp_int j) {
  if (L.ctl != FX_CTL_NONE) return 0;
  sp_RbVal a = c->vals->data[i], b = c->vals->data[j];
  if (c->blk) {
    /* a break or a return of the block: the sort ends with no more calls */
    sp_RbVal y = fx_y2(c->blk, a, b);
    return L.ctl != FX_CTL_NONE ? 0 : fx_cmp_result(y, a, b);
  }
  if (c->keys) return fx_cmp(c->keys->data[i], c->keys->data[j]);
  return fx_cmp(a, b);
}

static void fx_merge_sort(const FxSortCtx *c, sp_int *idx, sp_int *tmp, sp_int n) {
  if (n < 2) return;
  sp_int h = n / 2;
  fx_merge_sort(c, idx, tmp, h);
  fx_merge_sort(c, idx + h, tmp, n - h);
  sp_int i = 0, j = h, k = 0;
  while (i < h && j < n) tmp[k++] = fx_sort_cmp(c, idx[j], idx[i]) < 0 ? idx[j++] : idx[i++];
  while (i < h) tmp[k++] = idx[i++];
  while (j < n) tmp[k++] = idx[j++];
  memcpy(idx, tmp, sizeof *idx * (size_t)n);
}

static sp_RbVal fx_sorted(sp_PolyArray *vals, sp_PolyArray *keys, const FxBlock *blk) {
  SP_GC_ROOT(vals);
  SP_GC_ROOT(keys);
  sp_int n = vals->len;
  sp_int *idx = malloc(sizeof *idx * (size_t)(n ? n : 1)), *tmp = malloc(sizeof *tmp * (size_t)(n ? n : 1));
  for (sp_int i = 0; i < n; i++) idx[i] = i;
  FxSortCtx c = { vals, keys, blk };
  fx_merge_sort(&c, idx, tmp, n);
  sp_PolyArray *out = sp_PolyArray_new();
  SP_GC_ROOT(out);
  for (sp_int i = 0; i < n; i++) sp_PolyArray_push(out, vals->data[idx[i]]);
  free(idx);
  free(tmp);
  return sp_box_poly_array(out);
}

/* FrozenError for a frozen Array. */
static void fx_array_mut(sp_RbVal r) {
  if (sp_poly_array_frozen(r)) sp_raise_frozen_array_at(r.v.p, r.cls_id);
}

/* Replaces the elements of a mutable Array with those of src. */
static void fx_array_replace(sp_RbVal r, sp_PolyArray *src) {
  sp_PolyArray *a = (sp_PolyArray *)r.v.p;
  a->len = 0;
  for (sp_int i = 0; i < src->len; i++) sp_PolyArray_push(a, src->data[i]);
}

/* ---- the methods ---- */

#define FX_IS(s) (!strcmp(name, (s)))
#define FX_STOP() do { if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; } } while (0)

/* The collectors: the methods that run the block on each element and
   answer a new Array. 1 map, 2 flat_map, 3 select, 4 reject, 5 filter_map;
   0 for another name. */
static int fx_collector_kind(const char *name) {
  if (FX_IS("map") || FX_IS("collect")) return 1;
  if (FX_IS("flat_map") || FX_IS("collect_concat")) return 2;
  if (FX_IS("select") || FX_IS("filter") || FX_IS("find_all")) return 3;
  if (FX_IS("reject")) return 4;
  if (FX_IS("filter_map")) return 5;
  if (FX_IS("sort_by")) return 6;
  return 0;
}

/* The collector (fx_collector_kind) that a blockless call answered as an
   Enumerator, which remembers the method as CRuby does
   (#<Enumerator: [1, 2]:map>); 0 for any other value. */
static int fx_enum_collector(sp_RbVal r) {
  if (r.tag != SP_TAG_OBJ || r.cls_id != SP_BUILTIN_ENUMERATOR || !r.v.p) return 0;
  const char *m = ((const sp_Enumerator *)r.v.p)->meth;
  return m ? fx_collector_kind(m) : 0;
}

/* One step of the collector k: the element v and the answer y of the block. */
static void fx_collect(int k, sp_PolyArray *acc, sp_RbVal v, sp_RbVal y) {
  if (k == 1) sp_PolyArray_push(acc, y);
  else if (k == 5) { if (sp_poly_truthy(y)) sp_PolyArray_push(acc, y); }
  else if (k == 6) { sp_PolyArray_push(acc, y); sp_PolyArray_push(acc, v); }   /* the key, then the element */
  else if (k == 2) {
    y = fx_to_ary_of(y);
    if (!fx_is_array(y)) { sp_PolyArray_push(acc, y); return; }
    SP_GC_ROOT_RBVAL(y);
    for (sp_int i = 0; i < sp_poly_length(y); i++) sp_PolyArray_push(acc, sp_poly_arr_get(y, i));
  } else if (sp_poly_truthy(y) == (k == 3)) sp_PolyArray_push(acc, v);
}

/* The answer of the collector k over what fx_collect gathered: sort_by
   sorts the elements by their keys. The sort of many elements is long and
   has no poll, so a signal that comes in it waits; the poll after it runs
   the trap before sort_by returns, as CRuby does, and not after the next
   statement of the caller. */
static sp_RbVal fx_collect_done(int k, sp_PolyArray *acc) {
  if (k != 6) return sp_box_poly_array(acc);
  SP_GC_ROOT(acc);
  sp_PolyArray *keys = sp_PolyArray_new(), *vals = NULL;
  SP_GC_ROOT(keys);
  vals = sp_PolyArray_new();
  SP_GC_ROOT(vals);
  for (sp_int i = 0; i + 1 < acc->len; i += 2) {
    sp_PolyArray_push(keys, acc->data[i]);
    sp_PolyArray_push(vals, acc->data[i + 1]);
  }
  sp_RbVal sorted = fx_sorted(vals, keys, NULL);
  SP_GC_ROOT_RBVAL(sorted);
  fx_poll();
  return sorted;
}

static int fx_enum_include(sp_RbVal r, sp_RbVal x, sp_RbVal *out);

/* The pairs of the step of an endless Range of objects (with_index,
   each_with_index, each_with_object) have no size in CRuby, though the step
   itself counts to Infinity */
static int fx_endless_step(const sp_Enumerator *src) {
  const sp_RbVal s = src->is_aseq ? sp_aseq_receiver((sp_Enumerator *)src) : src->source;
  return s.tag == SP_TAG_OBJ && s.cls_id == SP_BUILTIN_OBJ_RANGE && s.v.p && ((const sp_ObjRange *)s.v.p)->last.tag == SP_TAG_NIL;
}

static sp_RbVal fx_indexed_enum(const sp_Enumerator *src, sp_Enumerator *e) {
  if (fx_endless_step(src)) sp_enum_size_nil(e);
  return sp_box_obj(e, SP_BUILTIN_ENUMERATOR);
}

/* each_with_object with no block: the Enumerator of enum_for, which calls the method when a block reaches
   it. Not taken: a lazy Enumerator, whose own is lazy, and an Array or Range with an each of the
   program */
static int fx_blockless_memo(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (!FX_IS("each_with_object")) return 0;
  int own = fx_is_fx_object(r);
  /* (CRuby's Lazy answers a lazy one) */
  if (own)
    for (const FxClass *k = fx_lookup_class(r); k; k = k->super)
      if (!strcmp(k->name, "Enumerator::Lazy")) return 0;
  if ((fx_is_array(r) || fx_is_range(r)) && fx_find_hook(r, "each")) return 0;
  if (argc != 1) sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 1)", argc));
  int sized = !own || fx_is_hash(r) || fx_record_of(fx_class_of(r)) || fx_find_hook(r, "size");
  if (r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_ENUMERATOR && r.v.p && fx_endless_step((const sp_Enumerator *)r.v.p)) sized = 0;
  *out = fx_to_enum_memo(r, argv[0], sized);
  return 1;
}

/* Methods which run the block on each element, build their answer from what it answers and change nothing,
   so that enum_for stands for a call with no block */
static int fx_blockless_name(const char *name) {
  return FX_IS("partition") || FX_IS("group_by") || FX_IS("transform_keys") || FX_IS("transform_values");
}

/* The other calls with no block that enum_for stands for: those that change
   an Array or a Hash, and those that can stop early (*sized is 0, as their
   Enumerator has no size). */
static int fx_blockless_other(sp_RbVal r, const char *name, int *sized) {
  int any = fx_is_array(r) || fx_is_hash(r) || fx_is_range(r);
  *sized = 1;
  if (FX_IS("min_by") || FX_IS("max_by") || FX_IS("minmax_by")) return any;
  if (FX_IS("select!") || FX_IS("filter!") || FX_IS("reject!") || FX_IS("keep_if") || FX_IS("delete_if"))
    return fx_is_array(r) || fx_is_hash(r);
  if (FX_IS("sort_by!") || FX_IS("map!") || FX_IS("collect!")) return fx_is_array(r);
  if (FX_IS("transform_values!") || FX_IS("transform_keys!")) return fx_is_hash(r);
  *sized = 0;
  if (FX_IS("find_index") || FX_IS("take_while") || FX_IS("drop_while")) return any;
  return FX_IS("rindex") && fx_is_array(r);
}

static int fx_blockless(sp_RbVal r, const char *name, sp_RbVal *out) {
  int own = FX_IS("transform_keys") || FX_IS("transform_values");
  int sized = 1, other = fx_blockless_other(r, name, &sized);
  if (!other) sized = 1;
  if (!other &&
      (!fx_blockless_name(name) || (own ? !fx_is_hash(r) : !fx_is_array(r) && !fx_is_hash(r) && !fx_is_range(r))))
    return 0;
  if (fx_is_range(r) && ((const sp_Range *)r.v.p)->nobeg) return 0;
  /* (an Enumerator of enum_for passes by an each of the program, and Enumerable's size calls size) */
  /* (the methods of Array and Hash themselves read no each) */
  int direct = other && !strstr(name, "min") && !strstr(name, "max") && (fx_is_array(r) || sized);
  if (!direct && (fx_find_hook(r, "each") || (!own && fx_find_hook(r, "size")))) return 0;
  SP_GC_ROOT_RBVAL(r);
  sp_RbVal sym = sp_box_sym(sp_sym_intern(name));
  *out = fx_to_enum(r, 1, &sym);
  if (sized) fx_recv_size_attach((sp_Enumerator *)out->v.p);
  return 1;
}

/* A collector with no block: an Enumerator over the elements that
   remembers the method, so that with_index, with_object and each collect
   as the method does (fx_seq_iter). */
static int fx_seq_collector(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  /* Enumerator#with_index(offset) with no block: the pairs [element, index] */
  if (FX_IS("with_index") && r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_ENUMERATOR && r.v.p &&
      (argc == 0 || (argc == 1 && argv[0].tag == SP_TAG_INT))) {
    *out = fx_indexed_enum((sp_Enumerator *)r.v.p, sp_Enumerator_with_index((sp_Enumerator *)r.v.p, argc ? argv[0].v.i : 0));
    return 1;
  }
  /* Enumerator#include? and member?: each of it, stopped at the hit, so
     that an endless one ends */
  if ((FX_IS("include?") || FX_IS("member?")) && r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_ENUMERATOR && r.v.p &&
      argc == 1)
    return fx_enum_include(r, argv[0], out);
  /* Enumerator#count, and count(x): over its items */
  if (FX_IS("count") && r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_ENUMERATOR && r.v.p && argc <= 1) {
    SP_GC_ROOT_RBVAL(r);
    sp_PolyArray *a = sp_Enumerator_to_a((sp_Enumerator *)r.v.p);
    SP_GC_ROOT(a);
    *out = argc == 0 ? sp_box_int(a->len) : sp_box_int(sp_poly_count_val(sp_box_poly_array(a), argv[0]));
    return 1;
  }
  /* Enumerator#to_h: of its items */
  if (FX_IS("to_h") && r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_ENUMERATOR && r.v.p && argc == 0) {
    SP_GC_ROOT_RBVAL(r);
    sp_RbVal a = sp_box_poly_array(sp_Enumerator_to_a((sp_Enumerator *)r.v.p));
    SP_GC_ROOT_RBVAL(a);
    *out = fx_send(a, "to_h", 0, NULL);
    return 1;
  }
  /* Enumerator#each_with_index with no block: the pairs */
  if (FX_IS("each_with_index") && r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_ENUMERATOR && r.v.p && argc == 0) {
    *out = fx_indexed_enum((sp_Enumerator *)r.v.p, sp_Enumerator_ewi((sp_Enumerator *)r.v.p));
    return 1;
  }
  /* tally(hash = {}): element counts into a new Hash or into hash */
  if (FX_IS("tally") &&
      (fx_is_array(r) || fx_is_hash(r) ||
       (r.tag == SP_TAG_OBJ && r.v.p &&
        (r.cls_id == SP_BUILTIN_RANGE || r.cls_id == SP_BUILTIN_STR_RANGE || r.cls_id == SP_BUILTIN_FLOAT_RANGE)))) {
    if (argc > 1) fx_arity_error(argc, 0, 1, 0);
    SP_GC_ROOT_RBVAL(r);
    sp_RbVal arr = fx_is_array(r) ? r : fx_send(r, "to_a", 0, NULL);
    SP_GC_ROOT_RBVAL(arr);
    sp_PolyArray *a = sp_poly_to_poly_array(arr);
    SP_GC_ROOT(a);
    sp_RbVal res;
    sp_PolyPolyHash *h;
    if (argc == 1) {
      sp_RbVal target = argv[0];
      if (!fx_is_hash(target))
        sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Hash",
                                             target.tag == SP_TAG_NIL || target.tag == SP_TAG_BOOL ? sp_poly_inspect(target)
                                                                                                   : sp_poly_class_name(target)));
      h = fx_hash_mut(target, "tally");
      res = target;
    } else {
      h = sp_PolyPolyHash_new();
      res = fx_hash_box(h);
    }
    SP_GC_ROOT(h);
    SP_GC_ROOT_RBVAL(res);
    for (sp_int i = 0; i < a->len; i++) {
      sp_RbVal e = a->data[i];
      sp_bool found = FALSE;
      sp_RbVal c = sp_poly_hash_probe(res, e, &found);
      if (found && !fx_is_integer(c))
        sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Integer)", sp_poly_class_name(c)));
      sp_PolyPolyHash_set(h, e, found ? sp_poly_add(c, sp_box_int(1)) : sp_box_int(1));
    }
    *out = res;
    return 1;
  }
  /* to_set: Set.new(self), Set autoloaded */
  if (FX_IS("to_set") && argc == 0 &&
      (fx_is_array(r) || fx_is_hash(r) || (r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_ENUMERATOR && r.v.p))) {
    SP_GC_ROOT_RBVAL(r);
    sp_RbVal set;
    if (!fx_const_scoped(L.object, sp_sym_intern("Set"), &set)) return 0;
    *out = fx_send(set, "new", 1, &r);
    return 1;
  }
  /* lazy: Enumerator::Lazy.new(self), Enumerator::Lazy autoloaded
     (lib/fluxpinel/lazy.rb). The receiver is a builtin collection, or an
     object whose class includes Enumerable. */
  if (FX_IS("lazy") && argc == 0 &&
      (fx_is_array(r) || fx_is_hash(r) || fx_is_range(r) ||
       (r.tag == SP_TAG_OBJ && r.v.p &&
        (r.cls_id == SP_BUILTIN_ENUMERATOR || r.cls_id == SP_BUILTIN_STR_RANGE || r.cls_id == SP_BUILTIN_FLOAT_RANGE)) ||
       ((fx_is_fx_object(r) || r.tag == SP_TAG_CLASS) && fx_is_a(r, fx_builtin("Enumerable"))))) {
    SP_GC_ROOT_RBVAL(r);
    sp_RbVal lazy;
    if (!fx_const_scoped(fx_builtin("Enumerator"), sp_sym_intern("Lazy"), &lazy)) return 0;
    *out = fx_send(lazy, "new", 1, &r);
    return 1;
  }
  /* chain(*others) of an Enumerable value, and + of an Enumerator:
     Enumerator::Chain.new(self, *others), Enumerator::Chain autoloaded
     (lib/fluxpinel/chain.rb) */
  if (FX_IS("chain") ? fx_is_a(r, fx_builtin("Enumerable"))
                     : argc == 1 && FX_IS("+") && r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_ENUMERATOR && r.v.p) {
    SP_GC_ROOT_RBVAL(r);
    sp_RbVal chain;
    if (!fx_const_scoped(fx_builtin("Enumerator"), sp_sym_intern("Chain"), &chain)) return 0;
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    sp_PolyArray_push(a, r);
    for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
    *out = fx_send(chain, "new", (int)a->len, a->data);
    return 1;
  }
  /* Range#to_a of a beginless Range cannot start, and of an endless one
     cannot end; drop(n) of a Range goes through its Array; sum(init) of
     a Range with no block */
  if (fx_is_range(r) && (((argc == 0 && (FX_IS("to_a") || FX_IS("entries"))) || (argc == 1 && FX_IS("drop"))))) {
    const sp_Range *g = (const sp_Range *)r.v.p;
    if (g->nobeg) sp_raise_cls("TypeError", "can't iterate from NilClass");
    if (g->noend) sp_raise_cls("RangeError", "cannot convert endless range to an array");
    if (argc == 1) {
      SP_GC_ROOT_RBVAL(r);
      sp_RbVal a = sp_box_poly_array(fx_seq_array(r));
      SP_GC_ROOT_RBVAL(a);
      *out = fx_send(a, name, argc, argv);
      return 1;
    }
  }
  if (r.tag == SP_TAG_OBJ && r.v.p &&
      (r.cls_id == SP_BUILTIN_RANGE || r.cls_id == SP_BUILTIN_STR_RANGE || r.cls_id == SP_BUILTIN_FLOAT_RANGE) &&
      argc == 1 && FX_IS("sum")) {
    *out = sp_poly_sum_seed(r, argv[0]);
    return 1;
  }
  /* each, each_pair and each_with_index with no block on a Hash or a
     Range, and each_key and each_value on a Hash: an Enumerator over the
     elements (the keys, the values) that remembers the method
     (#<Enumerator: {a: 1}:each>); a Range with no end, or with an infinite
     Float end, gives the endless generator of the runtime, read only as
     far as first(n) or next pulls it. The Array arms are in array.c. */
  int hash_each = fx_is_hash(r) && (FX_IS("each_pair") || FX_IS("each_key") || FX_IS("each_value"));
  if (argc == 0 && (FX_IS("each") || FX_IS("each_with_index") || hash_each) && (fx_is_hash(r) || fx_is_range(r))) {
    SP_GC_ROOT_RBVAL(r);
    const sp_Range *g = fx_is_range(r) ? (const sp_Range *)r.v.p : NULL;
    if (g && g->nobeg) sp_raise_cls("TypeError", "can't iterate from NilClass");
    const char *m = sp_sprintf("%s", name);
    SP_GC_ROOT_STR(m);
    sp_Enumerator *e;
    if (g && (g->noend || (g->fe && g->fend == HUGE_VAL))) e = sp_range_endless_step(sp_box_int(g->first), sp_box_int(1));
    else if (hash_each && !FX_IS("each_pair")) {
      sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(r);
      sp_PolyArray *a = sp_PolyArray_new();
      SP_GC_ROOT(a);
      for (sp_int i = 0; i < SP_HLEN(h); i++) sp_PolyArray_push(a, name[5] == 'k' ? h->keys[h->order[i]] : h->vals[h->order[i]]);
      e = sp_Enumerator_new_from_items(a);
    } else e = sp_Enumerator_new_from_items(fx_seq_array(r));
    SP_GC_ROOT(e);
    if (FX_IS("each_with_index")) e = sp_Enumerator_with_index(e, 0);
    sp_enum_with_src(e, r, m);
    *out = sp_box_obj(e, SP_BUILTIN_ENUMERATOR);
    return 1;
  }
  /* the blockless forms that the runtime builds for a boxed receiver:
     each_slice(n) and each_cons(n) (an Enumerator or an endless Range
     regroups as it is pulled), cycle and cycle(n), each_index, and
     combination(k) over the rows of the runtime */
  int seq = fx_is_array(r) || fx_is_hash(r) || fx_is_range(r) || (r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_ENUMERATOR && r.v.p);
  if (seq && argc == 1 && (FX_IS("each_slice") || FX_IS("each_cons"))) {
    SP_GC_ROOT_RBVAL(r);
    sp_int n = sp_poly_arg_int_chk(argv[0]);
    int cons = FX_IS("each_cons");
    sp_Enumerator *res = sp_poly_regroup(r, n, cons);
    SP_GC_ROOT(res);
    if (r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_ENUMERATOR && r.v.p)
      fx_regroup_size_attach(res, (sp_Enumerator *)r.v.p, n, cons);
    *out = sp_box_obj(res, SP_BUILTIN_ENUMERATOR);
    return 1;
  }
  if (seq && FX_IS("cycle") && (argc == 0 || argc == 1)) {
    SP_GC_ROOT_RBVAL(r);
    sp_Enumerator *e = argc == 0 ? sp_poly_cycle(r) : sp_poly_cycle_arg(r, argv[0]);
    *out = sp_box_obj(e, SP_BUILTIN_ENUMERATOR);
    return 1;
  }
  if (argc == 0 && (FX_IS("bsearch") || FX_IS("bsearch_index")) && fx_is_array(r)) {
    sp_RbVal meth = sp_box_sym(sp_sym_intern(name));
    *out = fx_to_enum(r, 1, &meth);
    return 1;
  }
  if (fx_is_array(r) && argc == 0 && FX_IS("each_index")) {
    *out = sp_box_obj(sp_Enumerator_new_indices(r), SP_BUILTIN_ENUMERATOR);
    return 1;
  }
  if (fx_is_array(r) && argc == 1 && FX_IS("combination")) {
    SP_GC_ROOT_RBVAL(r);
    sp_int k = sp_poly_arg_int_chk(argv[0]);
    sp_PolyArray *rows = sp_PolyArray_combination(sp_poly_to_poly_array(r), k);
    SP_GC_ROOT(rows);
    const char *m = sp_sprintf("combination(%lld)", (long long)k);
    SP_GC_ROOT_STR(m);
    sp_Enumerator *e = sp_Enumerator_new_from_items(rows);
    SP_GC_ROOT(e);
    sp_enum_with_src(e, r, m);
    *out = sp_box_obj(e, SP_BUILTIN_ENUMERATOR);
    return 1;
  }
  /* reverse_each with no block on a Hash or a Range; the Array arm is in
     array.c */
  if ((fx_is_hash(r) || fx_is_range(r)) && argc == 0 && FX_IS("reverse_each")) {
    SP_GC_ROOT_RBVAL(r);
    sp_PolyArray *a = fx_seq_array(r);
    SP_GC_ROOT(a);
    sp_PolyArray *rev = sp_PolyArray_new();
    SP_GC_ROOT(rev);
    for (sp_int i = a->len - 1; i >= 0; i--) sp_PolyArray_push(rev, a->data[i]);
    const char *m = sp_sprintf("reverse_each");
    SP_GC_ROOT_STR(m);
    sp_Enumerator *e = sp_Enumerator_new_from_items(rev);
    SP_GC_ROOT(e);
    sp_enum_with_src(e, r, m);
    *out = sp_box_obj(e, SP_BUILTIN_ENUMERATOR);
    return 1;
  }
  if (argc <= 1 && ((seq && (FX_IS("find") || FX_IS("detect"))) || (fx_is_array(r) && FX_IS("rfind")))) {
    SP_GC_ROOT_RBVAL(r);
    sp_RbVal a0 = argc ? argv[0] : sp_box_nil();
    SP_GC_ROOT_RBVAL(a0);
    sp_RbVal args[2] = { sp_box_sym(sp_sym_intern(name)), a0 };
    *out = fx_to_enum(r, argc + 1, args);
    return 1;
  }
  if ((fx_is_array(r) || fx_is_hash(r) || fx_is_range(r) || (r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_ENUMERATOR)) &&
      fx_blockless_memo(r, name, argc, argv, out))
    return 1;
  if (argc == 0 && fx_blockless(r, name, out)) return 1;
  if (argc != 0 || !fx_collector_kind(name) || (!fx_is_array(r) && !fx_is_hash(r) && !fx_is_range(r))) return 0;
  SP_GC_ROOT_RBVAL(r);
  sp_PolyArray *a = fx_seq_array(r);
  SP_GC_ROOT(a);
  const char *m = sp_sprintf("%s", name);
  SP_GC_ROOT_STR(m);
  sp_Enumerator *e = sp_Enumerator_new_from_items(a);
  SP_GC_ROOT(e);
  sp_enum_with_src(e, r, m);
  *out = sp_box_obj(e, SP_BUILTIN_ENUMERATOR);
  return 1;
}

/* A single element follows the live Array. Larger combinations use the
   original elements even when the block changes the receiver. */
static int fx_array_combination(sp_RbVal r, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  if (argc != 1) fx_arity_error(argc, 1, 0, 0);
  sp_int k = sp_poly_arg_int_chk(argv[0]);
  sp_int n = sp_poly_length(r);
  *out = r;
  if (k < 0 || k > n) return 1;
  if (k == 1) {
    for (sp_int i = 0; i < sp_poly_length(r); i++) {
      sp_PolyArray *row = sp_PolyArray_new();
      SP_GC_ROOT(row);
      sp_PolyArray_push(row, sp_poly_arr_get(r, i));
      fx_y1(blk, sp_box_poly_array(row));
      FX_STOP();
    }
    return 1;
  }
  sp_PolyArray *items = k ? fx_seq_array(r) : NULL;
  SP_GC_ROOT(items);
  sp_IntArray *at = sp_IntArray_new();
  SP_GC_ROOT(at);
  for (sp_int i = 0; i < k; i++) sp_IntArray_push(at, i);
  for (;;) {
    sp_PolyArray *row = sp_PolyArray_new();
    SP_GC_ROOT(row);
    for (sp_int i = 0; i < k; i++) sp_PolyArray_push(row, items->data[sp_IntArray_get(at, i)]);
    fx_y1(blk, sp_box_poly_array(row));
    FX_STOP();
    /* Advance the rightmost index with room and reset the suffix. */
    sp_int j = k - 1;
    while (j >= 0 && sp_IntArray_get(at, j) == n - k + j) j--;
    if (j < 0) return 1;
    sp_int next = sp_IntArray_get(at, j) + 1;
    for (sp_int i = j; i < k; i++) sp_IntArray_set(at, i, next++);
  }
}

/* The methods of an Array or a Range that take a block. */
static int fx_seq_iter(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                         sp_RbVal *out) {
  FxSeq s;
  sp_RbVal v = sp_box_nil(), y = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  SP_GC_ROOT_RBVAL(y);
  sp_PolyArray *acc = NULL;
  SP_GC_ROOT(acc);
  int k;
  if (FX_IS("cycle") && fx_is_array(r)) {
    if (argc > 1) fx_arity_error(argc, 0, 1, 0);
    const int endless = !argc || argv[0].tag == SP_TAG_NIL;
    sp_int n = endless ? 1 : sp_poly_arg_int_chk(argv[0]);
    while (n > 0 && sp_poly_length(r) > 0) {
      for (sp_int i = 0; i < sp_poly_length(r); i++) {
        fx_y1(blk, sp_poly_arr_get(r, i));
        FX_STOP();
      }
      if (!endless) n--;
    }
    *out = sp_box_nil();
    return 1;
  }
  /* a beginless Range counts down from its end */
  if (argc == 0 && FX_IS("reverse_each") && fx_is_range(r) && ((const sp_Range *)r.v.p)->nobeg) {
    const sp_Range *g = (const sp_Range *)r.v.p;
    if (g->noend) sp_raise_cls("TypeError", "can't iterate from NilClass");
    for (sp_int i = g->excl ? g->last - 1 : g->last;; i--) {
      fx_y1(blk, sp_box_int(i));
      FX_STOP();
      if (i == INT64_MIN) break;
    }
    *out = r;
    return 1;
  }
  if (FX_IS("combination") && fx_is_array(r)) return fx_array_combination(r, argc, argv, blk, out);
  if (!fx_seq_open(r, &s)) return 0;
  FX_SEQ_ROOT(s);
  if ((FX_IS("bsearch") || FX_IS("bsearch_index")) && fx_is_array(r)) {
    if (argc) fx_arity_error(argc, 0, 0, 0);
    sp_int lo = 0, hi = sp_poly_length(r);
    int found = 0;
    while (lo < hi) {
      sp_int mid = lo + (hi - lo) / 2;
      y = fx_y1(blk, sp_poly_arr_get(r, mid));
      FX_STOP();
      if (y.tag == SP_TAG_BOOL || y.tag == SP_TAG_NIL) {
        if (sp_poly_truthy(y)) { found = 1; hi = mid; }
        else lo = mid + 1;
        continue;
      }
      sp_int side;
      if (y.tag == SP_TAG_INT) side = y.v.i;
      else if (y.tag == SP_TAG_FLT && !isnan(y.v.f)) side = (y.v.f > 0) - (y.v.f < 0);
      else if (fx_is_a(y, fx_builtin("Numeric"))) side = fx_cmp(y, sp_box_int(0));
      else sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (must be numeric, true, false or nil)",
                                               sp_poly_class_name(y)));
      if (!side) { found = 1; lo = mid; break; }
      if (side > 0) lo = mid + 1;
      else hi = mid;
    }
    *out = !found ? sp_box_nil() : FX_IS("bsearch_index") ? sp_box_int(lo) : sp_poly_arr_get(r, lo);
    return 1;
  }
  /* the Enumerator of a blockless collector (`a.map.with_index { }`): each,
     with_index and with_object run the block and collect as the method does */
  int memo = FX_IS("with_object") || FX_IS("each_with_object");
  if ((k = fx_enum_collector(r)) &&
      ((argc == 0 && (FX_IS("each") || FX_IS("each_with_index"))) ||
       (FX_IS("with_index") && (argc == 0 || (argc == 1 && argv[0].tag == SP_TAG_INT))) ||
       (memo && argc == 1))) {
    sp_int i = argc == 1 && !memo ? argv[0].v.i : 0;
    acc = sp_PolyArray_new();
    while (fx_seq_next(&s, &v)) {
      y = FX_IS("each") ? fx_y1(blk, v) : fx_y2(blk, v, memo ? argv[0] : sp_box_int(i++));
      FX_STOP();
      fx_collect(k, acc, v, y);
    }
    *out = memo ? argv[0] : fx_collect_done(k, acc);
    return 1;
  }
  if (argc == 0 && (FX_IS("each") || FX_IS("each_entry") || (s.hash && FX_IS("each_pair")))) {
    while (fx_seq_next(&s, &v)) { fx_y1(blk, v); FX_STOP(); }
    /* each_entry is a method of Enumerable: it answers its receiver, an
       Enumerator too */
    *out = FX_IS("each_entry") ? r : fx_walk_answer(r, s.src);
    return 1;
  }
  if (FX_IS("uniq!") && fx_is_array(r)) fx_array_mut(r);
  if (FX_IS("uniq")) {
    if (argc) fx_arity_error(argc, 0, 0, 0);
    if (fx_is_array(r) && sp_poly_length(r) < 2) {
      *out = sp_box_poly_array(fx_seq_array(r));
      return 1;
    }
    acc = sp_PolyArray_new();
    sp_PolyPolyHash *seen = sp_PolyPolyHash_new();
    SP_GC_ROOT(seen);
    while (fx_seq_next(&s, &v)) {
      y = fx_y1(blk, v);
      FX_STOP();
      /* A separate membership test would call hash twice for a new key. */
      sp_int before = seen->len;
      sp_PolyPolyHash_set(seen, y, sp_box_nil());
      if (seen->len > before) {
        if (sp_poly_is_pack(v)) v = sp_box_poly_array(sp_PolyArray_dup((sp_PolyArray *)v.v.p));
        sp_PolyArray_push(acc, v);
      }
    }
    *out = sp_box_poly_array(acc);
    return 1;
  }
  /* each_with_index, and Enumerator#with_index(offset) */
  if ((argc == 0 && FX_IS("each_with_index")) ||
      (FX_IS("with_index") && (argc == 0 || (argc == 1 && argv[0].tag == SP_TAG_INT)))) {
    sp_int from = argc == 1 ? argv[0].v.i : 0;
    for (sp_int i = from; fx_seq_next(&s, &v); i++) { fx_y2(blk, v, sp_box_int(i)); FX_STOP(); }
    *out = fx_walk_answer(r, s.src);
    return 1;
  }
  if (FX_IS("each_index") && fx_is_array(r)) {
    if (argc) fx_arity_error(argc, 0, 0, 0);
    for (sp_int i = 0; i < sp_poly_length(r); i++) {
      fx_y1(blk, sp_box_int(i));
      FX_STOP();
    }
    *out = r;
    return 1;
  }
  if (argc == 0 && FX_IS("reverse_each")) {
    acc = fx_seq_array(r);
    /* (from here on a Hash is not walked, its Array is) */
    fx_hash_walked(&fx_seq_mark);
    fx_seq_mark = -1;
    for (sp_int i = acc->len - 1; i >= 0; i--) {
      fx_y1(blk, acc->data[i]);
      FX_STOP();
    }
    *out = r;
    return 1;
  }
  if (argc == 1 && FX_IS("each_with_object")) {
    sp_RbVal memo = argv[0];
    while (fx_seq_next(&s, &v)) { fx_y2(blk, v, memo); FX_STOP(); }
    *out = memo;
    return 1;
  }
  if (argc == 0 && (k = fx_collector_kind(name))) {
    /* The block may break early or change the length during map. */
    sp_int n = 0;
    if (k == 1) {
      if (s.hash) n = s.hash->len;
      else if (fx_is_array(s.src)) n = sp_poly_length(s.src);
    }
    acc = sp_PolyArray_new_cap(n <= (1 << 20) ? n : 0);
    while (fx_seq_next(&s, &v)) {
      y = fx_y1(blk, v);
      FX_STOP();
      fx_collect(k, acc, v, y);
    }
    *out = fx_collect_done(k, acc);
    return 1;
  }
  int find = FX_IS("find") || FX_IS("detect");
  if ((find && argc <= 1) || (argc == 0 && (FX_IS("find_index") || FX_IS("index")))) {
    for (sp_int i = 0; fx_seq_next(&s, &v); i++) {
      y = fx_y1(blk, v);
      FX_STOP();
      if (sp_poly_truthy(y)) { *out = find ? v : sp_box_int(i); return 1; }
    }
    /* The fallback runs after the walk and can add a key. */
    fx_hash_walked(&fx_seq_mark);
    fx_seq_mark = -1;
    *out = (find && argc == 1 && argv[0].tag != SP_TAG_NIL) ? fx_send(argv[0], "call", 0, NULL) : sp_box_nil();
    return 1;
  }
  if (argc == 0 && (FX_IS("count") || FX_IS("any?") || FX_IS("all?") || FX_IS("none?") || FX_IS("one?"))) {
    sp_int n = 0, total = 0;
    while (fx_seq_next(&s, &v)) {
      y = fx_y1(blk, v);
      FX_STOP();
      total++;
      if (sp_poly_truthy(y)) n++;
      if (FX_IS("any?") && n) break;
      if (FX_IS("all?") && n < total) break;
      if (FX_IS("none?") && n) break;
    }
    if (name[0] == 'c') *out = sp_box_int(n);
    else if (FX_IS("any?")) *out = sp_box_bool(n > 0);
    else if (FX_IS("all?")) *out = sp_box_bool(n == total);
    else if (FX_IS("none?")) *out = sp_box_bool(n == 0);
    else *out = sp_box_bool(n == 1);
    return 1;
  }
  if (argc <= 1 && (FX_IS("inject") || FX_IS("reduce"))) {
    int have = argc == 1;
    sp_RbVal a = have ? argv[0] : sp_box_nil();
    SP_GC_ROOT_RBVAL(a);
    while (fx_seq_next(&s, &v)) {
      if (!have) { a = v; have = 1; continue; }
      a = fx_y2(blk, a, v);
      FX_STOP();
    }
    *out = a;
    return 1;
  }
  if (argc <= 1 && FX_IS("sum")) {
    acc = sp_PolyArray_new();
    int numeric = argc == 0 || fx_is_integer(argv[0]) || argv[0].tag == SP_TAG_FLT;
    while (fx_seq_next(&s, &v)) {
      y = fx_y1(blk, v);
      FX_STOP();
      sp_PolyArray_push(acc, y);
      if (!fx_is_integer(y) && y.tag != SP_TAG_FLT) numeric = 0;
    }
    /* numbers sum as the runtime sums them (Kahan-Babuska for Float);
       other values fold with +, from the seed */
    if (numeric) {
      y = sp_poly_sum(sp_box_poly_array(acc));
      *out = argc == 1 ? fx_send(argv[0], "+", 1, &y) : y;
      return 1;
    }
    y = argc == 1 ? argv[0] : sp_box_int(0);
    for (sp_int i = 0; i < acc->len; i++) y = fx_send(y, "+", 1, &acc->data[i]);
    *out = y;
    return 1;
  }
  if (argc == 0 && (FX_IS("min_by") || FX_IS("max_by"))) {
    sp_RbVal best = sp_box_nil(), bkey = sp_box_nil();
    SP_GC_ROOT_RBVAL(best);
    SP_GC_ROOT_RBVAL(bkey);
    int have = 0, max = name[1] == 'a';
    while (fx_seq_next(&s, &v)) {
      y = fx_y1(blk, v);
      FX_STOP();
      if (!have || (max ? fx_cmp(y, bkey) > 0 : fx_cmp(y, bkey) < 0)) { best = v; bkey = y; have = 1; }
    }
    *out = best;
    return 1;
  }
  if (argc == 0 && (FX_IS("min") || FX_IS("max"))) {
    sp_RbVal best = sp_box_nil();
    SP_GC_ROOT_RBVAL(best);
    int have = 0, max = name[1] == 'a';
    while (fx_seq_next(&s, &v)) {
      if (have) {
        y = fx_y2(blk, v, best);
        FX_STOP();
        sp_int c = fx_cmp_result(y, v, best);
        if (max ? c <= 0 : c >= 0) continue;
      }
      best = v;
      have = 1;
    }
    *out = best;
    return 1;
  }
  /* minmax with a block: min and max with the same block */
  if (argc == 0 && FX_IS("minmax")) {
    sp_RbVal lo = sp_box_nil(), hi = sp_box_nil();
    SP_GC_ROOT_RBVAL(lo);
    SP_GC_ROOT_RBVAL(hi);
    int have = 0;
    while (fx_seq_next(&s, &v)) {
      if (!have) { lo = hi = v; have = 1; continue; }
      y = fx_y2(blk, v, lo);
      FX_STOP();
      if (fx_cmp_result(y, v, lo) < 0) lo = v;
      y = fx_y2(blk, v, hi);
      FX_STOP();
      if (fx_cmp_result(y, v, hi) > 0) hi = v;
    }
    *out = fx_pair(lo, hi);
    return 1;
  }
  if (argc == 0 && (FX_IS("sort_by") || FX_IS("sort"))) {
    acc = fx_seq_array(r);
    if (name[4] != '_') { fx_hash_walked(&fx_seq_mark); fx_seq_mark = -1; }
    sp_PolyArray *keys = NULL;
    SP_GC_ROOT(keys);
    if (name[4] == '_') {
      keys = sp_PolyArray_new();
      for (sp_int i = 0; i < acc->len; i++) {
        y = fx_y1(blk, acc->data[i]);
        FX_STOP();
        sp_PolyArray_push(keys, y);
      }
    }
    *out = fx_sorted(acc, keys, keys ? NULL : blk);
    FX_STOP();
    return 1;
  }
  if (argc == 0 && (FX_IS("group_by") || FX_IS("to_h"))) {
    sp_PolyPolyHash *h = sp_PolyPolyHash_new();
    SP_GC_ROOT(h);
    int group = name[0] == 'g';
    sp_int nel = 0;
    while (fx_seq_next(&s, &v)) {
      nel++;
      y = fx_y1(blk, v);
      FX_STOP();
      if (group) {
        sp_RbVal list = sp_PolyPolyHash_get(h, y);
        if (list.tag == SP_TAG_NIL) {
          acc = sp_PolyArray_new();
          sp_PolyPolyHash_set(h, y, sp_box_poly_array(acc));
          list = sp_box_poly_array(acc);
        }
        sp_PolyArray_push((sp_PolyArray *)list.v.p, v);
      } else {
        y = fx_to_h_pair(y, fx_is_array(r) ? nel - 1 : -1);
        sp_PolyPolyHash_set(h, sp_poly_arr_get(y, 0), sp_poly_arr_get(y, 1));
      }
    }
    *out = sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH);
    return 1;
  }
  if (argc == 0 && FX_IS("partition")) {
    sp_PolyArray *yes = sp_PolyArray_new(), *no = NULL;
    SP_GC_ROOT(yes);
    SP_GC_ROOT(no);
    no = sp_PolyArray_new();
    while (fx_seq_next(&s, &v)) {
      y = fx_y1(blk, v);
      FX_STOP();
      sp_PolyArray_push(sp_poly_truthy(y) ? yes : no, v);
    }
    *out = fx_pair(sp_box_poly_array(yes), sp_box_poly_array(no));
    return 1;
  }
  if (argc == 0 && (FX_IS("take_while") || FX_IS("drop_while"))) {
    acc = sp_PolyArray_new();
    int take = name[0] == 't', dropping = 1;
    while (fx_seq_next(&s, &v)) {
      if (take || dropping) {
        y = fx_y1(blk, v);
        FX_STOP();
        if (take && !sp_poly_truthy(y)) break;
        if (!take && sp_poly_truthy(y)) continue;
        dropping = 0;
      }
      sp_PolyArray_push(acc, v);
    }
    *out = sp_box_poly_array(acc);
    return 1;
  }
  if (argc == 1 && (FX_IS("each_slice") || FX_IS("each_cons")) && argv[0].tag == SP_TAG_INT) {
    sp_int n = argv[0].v.i;
    if (n <= 0) sp_raise_cls("ArgumentError", sp_sprintf("invalid %s", name[5] == 's' ? "slice size" : "size"));
    /* one item at a time, so that an endless generator stops at a break */
    int cons = name[5] == 'c';
    sp_PolyArray *win = sp_PolyArray_new();
    SP_GC_ROOT(win);
    while (fx_seq_next(&s, &v)) {
      sp_PolyArray_push(win, v);
      if (win->len < n) continue;
      acc = win;
      win = sp_PolyArray_new();
      /* each_cons keeps the last n - 1 items for the next window */
      for (sp_int j = 1; cons && j < acc->len; j++) sp_PolyArray_push(win, acc->data[j]);
      fx_y1(blk, sp_box_poly_array(acc));
      FX_STOP();
    }
    fx_hash_walked(&fx_seq_mark);
    fx_seq_mark = -1;
    if (!cons && win->len) {
      fx_y1(blk, sp_box_poly_array(win));
      FX_STOP();
    }
    *out = r;
    return 1;
  }
  /* the mutators of an Array. The block can freeze the receiver, so each
     change of it checks again. map! stores element by element, as CRuby
     does. The others write once, at the end, and only when an element goes:
     a poly Array takes the elements itself; a typed one (`str.chars`) takes
     them through the write-back of the runtime. */
  int mmap = FX_IS("map!") || FX_IS("collect!");
  int msel = FX_IS("select!") || FX_IS("filter!") || FX_IS("keep_if");
  int mrej = FX_IS("reject!") || FX_IS("delete_if");
  if (argc == 0 && (mmap || msel || mrej)) {
    if (!fx_is_array(r)) return 0;
    sp_poly_array_recv(r, name, 1);   /* FrozenError before any change */
    if (mmap) {
      for (sp_int i = 0; fx_seq_next(&s, &v); i++) {
        y = fx_y1(blk, v);
        FX_STOP();
        fx_array_mut(r);
        sp_poly_arr_live_set(r, i, y);
      }
      *out = r;
      return 1;
    }
    acc = sp_PolyArray_new();
    sp_int before = sp_poly_length(r), gone = 0;
    while (fx_seq_next(&s, &v)) {
      y = fx_y1(blk, v);
      FX_STOP();
      if (sp_poly_truthy(y) != msel) { gone++; continue; }
      if (gone) fx_array_mut(r);   /* CRuby moves the element down here */
      sp_PolyArray_push(acc, v);
    }
    if (gone) {
      fx_array_mut(r);
      if (r.cls_id == SP_BUILTIN_POLY_ARRAY) fx_array_replace(r, acc);
      else sp_poly_arr_writeback(r, acc);
    }
    int bang = name[strlen(name) - 1] == '!';
    *out = bang && acc->len == before ? sp_box_nil() : r;
    return 1;
  }
  return 0;
}

static int fx_big_upto(sp_RbVal r, const char *name, sp_RbVal lim, const FxBlock *blk, sp_RbVal *out);

/* Numeric#step with no block, of an Integer or a Float: an Enumerator over
   the values that the step with a block (Numeric#step of the prelude)
   gives, with the same errors. CRuby answers an
   Enumerator::ArithmeticSequence, which spinel does not have. An Integer
   walk goes to sp_int_step_enum, as a blockless upto does; a Float walk
   takes the count of CRuby's ruby_float_step. */
static int fx_num_step(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (!FX_IS("step") || (r.tag != SP_TAG_INT && r.tag != SP_TAG_FLT)) return 0;
  sp_RbVal by = sp_box_nil(), to = sp_box_nil();
  int has_by = 0, has_to = 0;
  if (argc && fx_is_hash(argv[argc - 1]) && argv[argc - 1].v.p == L.kwhash) {
    sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(argv[argc - 1]);
    sp_RbVal kb = sp_box_sym(sp_sym_intern("by")), kt = sp_box_sym(sp_sym_intern("to"));
    if ((has_by = sp_PolyPolyHash_has_key(h, kb))) by = sp_PolyPolyHash_get(h, kb);
    if ((has_to = sp_PolyPolyHash_has_key(h, kt))) to = sp_PolyPolyHash_get(h, kt);
    if (h->len > has_by + has_to) fx_gap("Numeric#step with a keyword other than by: and to:");
    argc--;
  }
  if (argc > 2) sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0..2)", argc));
  if (argc >= 1 && has_to) sp_raise_cls("ArgumentError", "to is given twice");
  if (argc == 2 && has_by) sp_raise_cls("ArgumentError", "step is given twice");
  sp_RbVal lim = argc ? argv[0] : to;
  sp_RbVal st = argc == 2 ? argv[1] : by.tag == SP_TAG_NIL ? sp_box_int(1) : by;
  /* with no block, a nil step is 1 (with a block it is a TypeError) */
  if (st.tag == SP_TAG_NIL) st = sp_box_int(1);
  SP_GC_ROOT_RBVAL(lim);
  SP_GC_ROOT_RBVAL(st);
  /* CRuby raises for a step or a limit that is not a number only when
     the walk starts: the answer is an Enumerator over the step with a
     block (Numeric#step of the prelude), which raises at its start */
  int st_num = fx_is_integer(st) || st.tag == SP_TAG_FLT || sp_poly_is_rat_kind(st);
  int lim_num = fx_is_integer(lim) || lim.tag == SP_TAG_FLT || sp_poly_is_rat_kind(lim);
  if (!st_num || (lim.tag != SP_TAG_NIL && !lim_num)) {
    sp_RbVal args[3] = { sp_box_sym(sp_sym_intern("step")), lim, st };
    *out = fx_send(r, "enum_for", 3, args);
    return 1;
  }
  if (sp_poly_eq(st, sp_box_int(0))) sp_raise_cls("ArgumentError", "step can't be 0");
  if (r.tag == SP_TAG_FLT || lim.tag == SP_TAG_FLT || st.tag == SP_TAG_FLT) {
    if (sp_poly_is_rat_kind(lim) || sp_poly_is_rat_kind(st)) fx_gap("Numeric#step of a Float and a Rational");
    double b = sp_poly_to_f(r), u = sp_poly_to_f(st);
    if (lim.tag == SP_TAG_NIL || (isinf(sp_poly_to_f(lim)) && (sp_poly_to_f(lim) > 0) == (u > 0))) {
      *out = sp_range_endless_step_v(sp_box_float(b), sp_box_float(u));
      return 1;
    }
    double e = sp_poly_to_f(lim), n = (e - b) / u;
    double err = (fabs(b) + fabs(e) + fabs(e - b)) / fabs(u) * 2.220446049250313e-16;
    if (err > 0.5) err = 0.5;
    sp_PolyArray *acc = sp_PolyArray_new();
    SP_GC_ROOT(acc);
    /* an infinite step gives the start alone, when it heads to the limit */
    if (isinf(u)) {
      if (u > 0 ? b <= e : b >= e) sp_PolyArray_push(acc, sp_box_float(b));
    } else if (n >= 0) {
      sp_int k = (sp_int)floor(n + err);
      for (sp_int i = 0; i <= k; i++) {
        double d = i * u + b;
        if (u >= 0 ? e < d : d < e) d = e;
        sp_PolyArray_push(acc, sp_box_float(d));
      }
    }
    *out = sp_box_obj(sp_Enumerator_new_from_items(acc), SP_BUILTIN_ENUMERATOR);
    return 1;
  }
  if (st.tag != SP_TAG_INT || (lim.tag != SP_TAG_NIL && !fx_is_integer(lim)))
    fx_gap("Numeric#step with a Bignum or a Rational step or limit");
  if (lim.tag == SP_TAG_NIL) {
    *out = sp_range_endless_step_v(r, st);
    return 1;
  }
  sp_int l = sp_int_step_lim(lim, st.v.i > 0);
  sp_Range rng = sp_range_new_step(r.v.i, l, 0, st.v.i);
  *out = sp_box_obj(sp_int_step_enum(rng, r.v.i, "step", lim), SP_BUILTIN_ENUMERATOR);
  return 1;
}

/* Integer#times, #upto, #downto and #step with Integer bounds. */
static int fx_int_iter(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                         sp_RbVal *out) {
  if (argc == 1 && (FX_IS("upto") || FX_IS("downto")) && fx_is_integer(r) && fx_is_integer(argv[0]) &&
      (r.tag == SP_TAG_BIGINT || argv[0].tag == SP_TAG_BIGINT) && (blk || r.tag == SP_TAG_BIGINT))
    return fx_big_upto(r, name, argv[0], blk, out);
  if (r.tag != SP_TAG_INT) return 0;
  /* a blockless upto or downto: the Enumerator of the runtime, which walks
     a long span lazily and reads a Float or a Bignum limit */
  if (!blk && argc == 1 && (FX_IS("upto") || FX_IS("downto"))) {
    int up = name[0] == 'u';
    sp_Range rng = sp_range_new_step(r.v.i, sp_int_step_lim(argv[0], up), 0, up ? 1 : -1);
    *out = sp_box_obj(sp_int_step_enum(rng, r.v.i, name, argv[0]), SP_BUILTIN_ENUMERATOR);
    return 1;
  }
  sp_int from = r.v.i, to, step = 1;
  if (argc == 0 && FX_IS("times")) {
    from = 0;
    to = r.v.i - 1;
  } else if (argc == 1 && (FX_IS("upto") || FX_IS("downto")) && argv[0].tag == SP_TAG_INT) {
    to = argv[0].v.i;
    if (name[0] == 'd') step = -1;
  } else if (argc == 2 && FX_IS("step") && argv[0].tag == SP_TAG_INT && argv[1].tag == SP_TAG_INT) {
    to = argv[0].v.i;
    step = argv[1].v.i;
    if (step == 0) sp_raise_cls("ArgumentError", "step can't be 0");
  } else {
    return 0;
  }
  /* with no block: an Enumerator over the values */
  sp_PolyArray *a = blk ? NULL : sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (sp_int i = from; step > 0 ? i <= to : i >= to; i += step) {
    if (a) {
      sp_PolyArray_push(a, sp_box_int(i));
    } else {
      fx_y1(blk, sp_box_int(i));
      FX_STOP();
    }
    if ((step > 0 && i > INT64_MAX - step) || (step < 0 && i < INT64_MIN - step)) break;
  }
  if (!a) { *out = r; return 1; }
  /* each on the Enumerator answers the Integer, as `4.times.each { }` does */
  sp_Enumerator *e = sp_Enumerator_new_from_items(a);
  sp_gc_wb(e);
  e->source = r;
  e->has_src = TRUE;
  *out = sp_box_obj(e, SP_BUILTIN_ENUMERATOR);
  return 1;
}

/* String#each_char: one String per character. String#each_grapheme_cluster:
   one per match of \X (re.c). */
static int fx_str_iter(sp_RbVal r, const char *name, int argc, const FxBlock *blk, sp_RbVal *out) {
  if (!fx_is_string(r) || !blk) return 0;
  if (FX_IS("each_byte")) {
    if (argc) fx_arity_error(argc, 0, 0, 0);
    SP_GC_ROOT_RBVAL(r);
    for (size_t i = 0;; i++) {
      const char *s = sp_poly_recv_s(r, name);
      if (i >= sp_str_byte_len(s)) break;
      fx_y1(blk, sp_box_int((unsigned char)s[i]));
      FX_STOP();
    }
    *out = r;
    return 1;
  }
  if (argc) return 0;
  if (!FX_IS("each_char") && !FX_IS("each_grapheme_cluster") && !FX_IS("scrub") && !FX_IS("scrub!")) return 0;
  SP_GC_ROOT_RBVAL(r);
  /* scrub { |bad| } and scrub! { }: the block answers the replacement of
     each invalid byte sequence (sp_str_scrub_bad finds them). The bytes
     are read once, as the block can change the String. */
  if (name[0] == 's') {
    const char *s = FX_IS("scrub!") ? fx_str_mut(r, name) : sp_poly_recv_s(r, name);
    sp_int bl = (sp_int)sp_str_byte_len(s);
    char *src = malloc((size_t)bl + 1), *o = malloc((size_t)bl + 1);
    memcpy(src, s, (size_t)bl);
    sp_int n = 0, cap = bl + 1;
    for (sp_int i = 0; i < bl;) {
      sp_int len, bad = sp_str_scrub_bad(src, bl, i, &len);
      memcpy(o + n, src + i, (size_t)(bad - i));
      n += bad - i;
      i = bad;
      if (bad >= bl) break;
      char *c = sp_str_alloc((size_t)len);
      memcpy(c, src + i, (size_t)len);
      c[len] = 0;
      sp_RbVal y = fx_y1(blk, sp_box_str_new(c));
      if (L.ctl != FX_CTL_NONE) { free(src); free(o); *out = sp_box_nil(); return 1; }
      const char *rep = sp_str_scrub_repl(sp_poly_arg_str_chk(y));
      sp_int rl = (sp_int)sp_str_byte_len(rep);
      if (n + rl + (bl - i) >= cap) o = realloc(o, (size_t)(cap = (n + rl + bl - i) * 2 + 1));
      memcpy(o + n, rep, (size_t)rl);
      n += rl;
      i += len;
    }
    free(src);
    char *t = sp_str_alloc((size_t)n);
    memcpy(t, o, (size_t)n);
    t[n] = 0;
    free(o);
    if (FX_IS("scrub!")) {
      sp_poly_str_become(r, t);
      *out = r;
    } else {
      *out = sp_box_str_new(t);
    }
    return 1;
  }
  if (FX_IS("each_grapheme_cluster")) {
    sp_RbVal a = fx_re_graphemes(sp_poly_recv_s(r, name));
    SP_GC_ROOT_RBVAL(a);
    const sp_PolyArray *pa = (const sp_PolyArray *)a.v.p;
    for (sp_int i = 0; i < pa->len; i++) {
      fx_y1(blk, pa->data[i]);
      FX_STOP();
    }
    *out = r;
    return 1;
  }
  /* read the bytes again after each block call, which can collect; the
     length is the byte length, as a String can hold a NUL */
  for (size_t i = 0; i < sp_str_byte_len(sp_poly_recv_s(r, name));) {
    const char *s = sp_poly_recv_s(r, name);
    fx_y1(blk, sp_box_str_new(sp_str_char_step(s, sp_str_byte_len(s), &i)));
    FX_STOP();
  }
  *out = r;
  return 1;
}

static sp_RbVal fx_srange_side(sp_StrRange g, int end);
static sp_RbVal fx_srange_to_a(sp_StrRange g);

/* How CRuby names a value in a TypeError of a coercion: the inspect of
   nil, true, false and a Symbol, else the class name. */
static const char *fx_coerce_name(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL || v.tag == SP_TAG_BOOL || v.tag == SP_TAG_SYM) return sp_poly_inspect(v);
  return sp_poly_class_name(v);
}

/* How CRuby names a value in "no implicit conversion of X into Y": nil,
   true and false by their inspect, else the class name. */
static const char *fx_conv_name(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL || v.tag == SP_TAG_BOOL) return sp_poly_inspect(v);
  return sp_poly_class_name(v);
}

/* One value of a step: to the block, or to the Array of a blockless step. */
#define FX_STEP_PUT(x)                          \
  do {                                          \
    sp_RbVal x_ = (x);                          \
    if (acc) {                                  \
      sp_PolyArray_push(acc, x_);               \
    } else {                                    \
      fx_y1(blk, x_);                           \
      FX_STOP();                                \
    }                                           \
  } while (0)

/* The Enumerator of a blockless step over the values in acc, labeled
   as the call: #<Enumerator: "a".."e":step(2)>. */
static sp_RbVal fx_step_enum(sp_RbVal r, const char *op, sp_RbVal stride, sp_PolyArray *acc) {
  SP_GC_ROOT_RBVAL(r);
  SP_GC_ROOT_RBVAL(stride);
  sp_Enumerator *e = sp_Enumerator_new_from_items(acc);
  return sp_box_obj(sp_enum_step_labeled(e, r, op, &stride, 1), SP_BUILTIN_ENUMERATOR);
}

/* Integer#upto and #downto from a Bignum: the values one at a time, with
   the helpers of a boxed number. With no block, an Enumerator over them,
   labeled as CRuby labels it. */
static int fx_big_upto(sp_RbVal r, const char *name, sp_RbVal lim, const FxBlock *blk, sp_RbVal *out) {
  int up = name[0] == 'u';
  SP_GC_ROOT_RBVAL(r);
  SP_GC_ROOT_RBVAL(lim);
  sp_RbVal span = up ? sp_poly_sub(lim, r) : sp_poly_sub(r, lim);
  if (!blk && span.tag == SP_TAG_BIGINT) fx_gap(sp_sprintf("Integer#%s over more values than a word counts", name));
  sp_PolyArray *acc = blk ? NULL : sp_PolyArray_new();
  SP_GC_ROOT(acc);
  sp_RbVal i = r;
  SP_GC_ROOT_RBVAL(i);
  for (; sp_poly_cmp_ck(i, lim) * (up ? 1 : -1) <= 0; i = sp_poly_add(i, sp_box_int(up ? 1 : -1))) FX_STEP_PUT(i);
  *out = acc ? fx_step_enum(r, name, lim, acc) : r;
  return 1;
}

/* Range#step and #% of an Integer, a Float or a String Range, with a block
   or as an Enumerator. An endless Range walks until the block breaks; with
   no block, the Enumerator of the runtime walks it. */
static int fx_range_step(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                         sp_RbVal *out) {
  if (!(FX_IS("step") || FX_IS("%")) || r.tag != SP_TAG_OBJ || !r.v.p) return 0;
  int cls = r.cls_id;
  if (cls != SP_BUILTIN_RANGE && cls != SP_BUILTIN_FLOAT_RANGE && cls != SP_BUILTIN_STR_RANGE) return 0;
  if (argc > 1) sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0..1)", argc));
  SP_GC_ROOT_RBVAL(r);
  sp_RbVal n = argc ? argv[0] : sp_box_int(1);
  SP_GC_ROOT_RBVAL(n);
  sp_PolyArray *acc = blk ? NULL : sp_PolyArray_new();
  SP_GC_ROOT(acc);
  if (cls == SP_BUILTIN_STR_RANGE) {
    /* with no block: the Enumerator of the runtime, which has the error
       of a stride that is nil, true, false, a Symbol or a Float, for a
       Range of Strings or Symbols. The table has step; % comes here,
       because fx_core answers % before the table. */
    int rt_stride = n.tag == SP_TAG_INT || n.tag == SP_TAG_FLT || n.tag == SP_TAG_NIL || n.tag == SP_TAG_BOOL ||
                    n.tag == SP_TAG_SYM;
    if (!blk && rt_stride) {
      if (FX_IS("step")) return 0;
      *out = sp_box_obj(sp_srange_step_enum(r, n, name), SP_BUILTIN_ENUMERATOR);
      return 1;
    }
    if (n.tag != SP_TAG_INT && n.tag != SP_TAG_FLT)
      sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into String",
                                           n.tag == SP_TAG_NIL ? "nil" : n.tag == SP_TAG_BOOL ? (n.v.b ? "true" : "false")
                                                                                              : sp_poly_class_name(n)));
    if (n.tag == SP_TAG_FLT) sp_raise_cls("TypeError", "no implicit conversion of Float into String");
    sp_StrRange g = sp_srange_value(r.v.p);
    SP_GC_ROOT_SRANGE(g);
    if (!g.first) sp_raise_cls("TypeError", "can't iterate from NilClass");
    sp_RbVal v = fx_srange_side(g, 0);
    SP_GC_ROOT_RBVAL(v);
    if (n.v.i <= 0) {
      /* a step of zero or less gives the begin alone, as CRuby 4.0 does */
      if (!g.last || sp_poly_length(fx_srange_to_a(g)) > 0) FX_STEP_PUT(v);
    } else if (g.last) {
      sp_RbVal all = fx_srange_to_a(g);
      SP_GC_ROOT_RBVAL(all);
      for (sp_int i = 0; i < sp_poly_length(all); i += n.v.i) FX_STEP_PUT(sp_poly_arr_get(all, i));
    } else {
      /* an endless String Range: succ until the block breaks */
      for (;;) {
        FX_STEP_PUT(v);
        for (sp_int k = 0; k < n.v.i; k++) v = fx_send(v, "succ", 0, NULL);
      }
    }
    *out = r;
    return 1;
  }
  const sp_Range *ig = cls == SP_BUILTIN_RANGE ? (const sp_Range *)r.v.p : NULL;
  int flt = cls == SP_BUILTIN_FLOAT_RANGE || n.tag == SP_TAG_FLT || (ig && ig->fe);
  if (n.tag != SP_TAG_INT && n.tag != SP_TAG_FLT)
    sp_raise_cls("TypeError", sp_sprintf("%s can't be coerced into %s", fx_coerce_name(n), flt ? "Float" : "Integer"));
  if (n.tag == SP_TAG_INT ? n.v.i == 0 : n.v.f == 0.0) sp_raise_cls("ArgumentError", "step can't be 0");
  if (!flt) {
    if (ig->nobeg) sp_raise_cls("ArgumentError", "#step iteration for beginless ranges is meaningless");
    if (!blk && ig->noend) { *out = sp_range_endless_step_v(sp_box_int(ig->first), n); return 1; }
    sp_int s = n.v.i;
    for (sp_int i = ig->first;; i += s) {
      if (!ig->noend && (s > 0 ? (ig->excl ? i >= ig->last : i > ig->last)
                                : (ig->excl ? i <= ig->last : i < ig->last)))
        break;
      FX_STEP_PUT(sp_box_int(i));
      if ((s > 0 && i > INT64_MAX - s) || (s < 0 && i < INT64_MIN - s)) break;
    }
  } else {
    /* the Float walk of CRuby (ruby_float_step) over the sides as Floats */
    sp_FloatRange fr;
    if (ig) {
      if (ig->nobeg) sp_raise_cls("ArgumentError", "#step iteration for beginless ranges is meaningless");
      fr = sp_frange_new_o((sp_float)ig->first, ig->noend ? HUGE_VAL : ig->fe ? ig->fend : (sp_float)ig->last,
                           ig->excl, ig->noend && !ig->fe ? SP_FRANGE_NO_END : 0);
    } else {
      fr = *(const sp_FloatRange *)r.v.p;
    }
    sp_float unit = n.tag == SP_TAG_FLT ? n.v.f : (sp_float)n.v.i;
    /* an infinite stride or a begin that equals the infinite end walks once or not at all, as the count answers */
    int toward_infinity = isfinite(unit) && fr.first != fr.last && ((unit > 0 && fr.last == HUGE_VAL) || (unit < 0 && fr.last == -HUGE_VAL));
    if (!blk && !(fr.omitted & SP_FRANGE_NO_BEGIN) && ((fr.omitted & SP_FRANGE_NO_END) || toward_infinity)) {
      *out = sp_range_endless_step_v(sp_box_float(fr.first), n);
      return 1;
    }
    sp_float cnt = sp_frange_step_count(fr, unit);
    for (sp_int i = 0; (sp_float)i < cnt; i++) FX_STEP_PUT(sp_box_float(sp_frange_step_at(fr, unit, i)));
  }
  *out = acc ? fx_step_enum(r, name, n, acc) : r;
  return 1;
}

#undef FX_STEP_PUT

/* find_index(v) of an Integer Range with no block: the position of the
   first element that equals v, or nil. An Integer answers by its distance
   from the begin, and a Float with no fraction as that Integer. Any other
   value is compared with each element by ==, as Enumerable does. An
   endless Range answers only a value that it has: for a value that it
   does not have, CRuby walks without end, and this call is left out. */
static int fx_range_find_index(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (!FX_IS("find_index") || argc != 1 || !fx_is_range(r)) return 0;
  const sp_Range *g = (const sp_Range *)r.v.p;
  if (g->nobeg || g->fe) return 0;
  sp_RbVal v = argv[0];
  sp_int first = g->first, last = g->excl ? g->last - 1 : g->last;
  if (v.tag == SP_TAG_FLT && v.v.f >= -9e18 && v.v.f <= 9e18 && v.v.f == (sp_float)(sp_int)v.v.f)
    v = sp_box_int((sp_int)v.v.f);
  if (v.tag == SP_TAG_INT) {
    int has = v.v.i >= first && (g->noend || v.v.i <= last);
    if (!has && g->noend) return 0;
    *out = has ? sp_box_int(v.v.i - first) : sp_box_nil();
    return 1;
  }
  if (g->noend) return 0;
  if (v.tag != SP_TAG_FLT) {
    SP_GC_ROOT_RBVAL(v);
    for (sp_int i = first; i <= last; i++) {
      sp_RbVal e = sp_box_int(i);
      if (sp_poly_truthy(fx_send(e, "==", 1, &v))) { *out = sp_box_int(i - first); return 1; }
    }
  }
  *out = sp_box_nil();
  return 1;
}

/* min, max and minmax with an argument or a block, last(n) and count with
   an argument or a block: the same call on the elements of the Range, as
   Enumerable gives it. to_a raises for a Range that cannot walk. */
static int fx_range_via_array(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                              sp_RbVal *out) {
  if (r.tag != SP_TAG_OBJ || !r.v.p ||
      (r.cls_id != SP_BUILTIN_RANGE && r.cls_id != SP_BUILTIN_FLOAT_RANGE && r.cls_id != SP_BUILTIN_STR_RANGE))
    return 0;
  int hit = ((FX_IS("min") || FX_IS("max") || FX_IS("minmax") || FX_IS("count")) && (argc > 0 || blk)) ||
            (FX_IS("last") && argc == 1);
  if (!hit) return 0;
  /* a Float Range goes to Enumerable, which cannot walk it; max checks the
     open end first, as CRuby's range_max */
  if (r.cls_id == SP_BUILTIN_FLOAT_RANGE) {
    const sp_FloatRange *g = (const sp_FloatRange *)r.v.p;
    if (FX_IS("max") && (g->omitted & SP_FRANGE_NO_END))
      sp_raise_cls("RangeError", "cannot get the maximum of endless range");
    sp_raise_cls("TypeError", g->omitted & SP_FRANGE_NO_BEGIN ? "can't iterate from NilClass"
                                                               : "can't iterate from Float");
  }
  if (argc == 1 && argv[0].tag == SP_TAG_INT && argv[0].v.i < 0 && !FX_IS("count"))
    sp_raise_cls("ArgumentError", FX_IS("last") ? "negative array size" : "negative array size (or size too big)");
  /* max(n) of a beginless Integer Range counts down from the end */
  if (r.cls_id == SP_BUILTIN_RANGE && ((const sp_Range *)r.v.p)->nobeg && FX_IS("max") && argc == 1 && !blk &&
      argv[0].tag == SP_TAG_INT) {
    const sp_Range *g = (const sp_Range *)r.v.p;
    if (g->noend) sp_raise_cls("RangeError", "cannot get the maximum of endless range");
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    sp_int top = g->fe ? (sp_int)floor(g->fend) - (g->excl && floor(g->fend) == g->fend) : g->excl ? g->last - 1 : g->last;
    for (sp_int i = 0; i < argv[0].v.i; i++) sp_PolyArray_push(a, sp_box_int(top - i));
    *out = sp_box_poly_array(a);
    return 1;
  }
  if (r.cls_id == SP_BUILTIN_RANGE && ((const sp_Range *)r.v.p)->nobeg)
    sp_raise_cls("TypeError", "can't iterate from NilClass");
  sp_RbVal a = fx_send(r, "to_a", 0, NULL);
  SP_GC_ROOT_RBVAL(a);
  /* minmax with a block: min and max with the same block */
  if (FX_IS("minmax") && blk) {
    sp_RbVal hi = fx_send_b(a, "max", argc, argv, blk);
    SP_GC_ROOT_RBVAL(hi);
    sp_RbVal lo = fx_send_b(a, "min", argc, argv, blk);
    SP_GC_ROOT_RBVAL(lo);
    *out = fx_pair(lo, hi);
    return 1;
  }
  *out = fx_send_b(a, name, argc, argv, blk);
  return 1;
}

/* any?(pattern), all?, none? and one? of a sequence: pattern === each
   value, in place of a block. */
static int fx_seq_pattern(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (argc != 1 || !(FX_IS("any?") || FX_IS("all?") || FX_IS("none?") || FX_IS("one?"))) return 0;
  FxSeq s;
  if (!fx_seq_open(r, &s)) return 0;
  FX_SEQ_ROOT(s);
  sp_RbVal pat = argv[0], v = sp_box_nil();
  SP_GC_ROOT_RBVAL(pat);
  SP_GC_ROOT_RBVAL(v);
  sp_int n = 0, total = 0;
  while (fx_seq_next(&s, &v)) {
    total++;
    if (sp_poly_truthy(fx_send(pat, "===", 1, &v))) n++;
    if ((FX_IS("any?") || FX_IS("none?")) && n) break;
    if (FX_IS("all?") && n < total) break;
    if (FX_IS("one?") && n > 1) break;
  }
  *out = sp_box_bool(FX_IS("any?") ? n > 0 : FX_IS("all?") ? n == total : FX_IS("none?") ? n == 0 : n == 1);
  return 1;
}

/* ---- Enumerable on a Fluxpinel object ---- */

/* What a block of C does with each value that each yields. */
enum {
  FX_EN_COLLECT, FX_EN_FIND, FX_EN_INCLUDE, FX_EN_INDEX, FX_EN_TAKE_WHILE, FX_EN_TO_H, FX_EN_SELECT,
  FX_EN_FLAT_MAP, FX_EN_GROUP_BY, FX_EN_DROP_WHILE, FX_EN_SLICE, FX_EN_CONS,
  FX_EN_MIN_BY, FX_EN_MAX_BY, FX_EN_MINMAX_BY, FX_EN_MIN_BY_N, FX_EN_MAX_BY_N
};

typedef struct {
  int mode;
  sp_int limit;            /* FX_EN_COLLECT/SLICE/CONS/MIN_BY_N/MAX_BY_N: count or window size; -1 for all */
  sp_PolyArray *acc;       /* values kept (or pending window) */
  sp_PolyArray *keys;      /* FX_EN_MIN_BY_N / FX_EN_MAX_BY_N: keys parallel to acc */
  const FxBlock *user;     /* block of the call */
  sp_RbVal arg;            /* search target, or min/best key */
  sp_RbVal found;          /* found value, or min/best element */
  sp_RbVal hi;             /* FX_EN_MINMAX_BY: max element */
  sp_RbVal hi_key;         /* FX_EN_MINMAX_BY: max key */
  sp_int index;
  int hit;
  sp_PolyPolyHash *hash;   /* FX_EN_TO_H / FX_EN_GROUP_BY */
  int reject;              /* FX_EN_SELECT: keep values where the block is falsy */
  const FxBlock *self;     /* block of C, which a stop targets */
} FxEnumWalk;

/* Ends the each that got the block of C, as a break of it does. */
static sp_RbVal fx_cblock_stop(const FxBlock *b) {
  L.ctl = FX_CTL_BREAK_BLOCK;
  L.ctl_target = b;
  L.ctl_val = sp_box_nil();
  return sp_box_nil();
}

/* The pair that the block of to_h answers, or an element of Array#to_h: an Array, or the Array that its to_ary gives
   (through a method_missing too, rb_check_array_type), of two values. An Array's messages name the index (idx >= 0);
   an Enumerable's write nil, true and false as themselves. */
static sp_RbVal fx_to_h_pair(sp_RbVal pair, sp_int idx) {
  SP_GC_ROOT_RBVAL(pair);
  sp_RbVal a = fx_try_convert_by(pair, "to_ary", "Array", fx_is_array);
  SP_GC_ROOT_RBVAL(a);
  if (a.tag == SP_TAG_NIL) {
    const char *cn = sp_poly_class_name(pair);
    if (idx >= 0) sp_raise_cls("TypeError", sp_sprintf("wrong element type %s at %lld (expected array)", cn, (long long)idx));
    if (pair.tag == SP_TAG_NIL) cn = "nil";
    else if (pair.tag == SP_TAG_BOOL) cn = pair.v.i ? "true" : "false";
    sp_raise_cls("TypeError", sp_sprintf("wrong element type %s (expected array)", cn));
  }
  if (sp_poly_length(a) != 2) {
    if (idx >= 0)
      sp_raise_cls("ArgumentError", sp_sprintf("wrong array length at %lld (expected 2, was %d)", (long long)idx, (int)sp_poly_length(a)));
    sp_raise_cls("ArgumentError", sp_sprintf("element has wrong array length (expected 2, was %d)", (int)sp_poly_length(a)));
  }
  return a;
}

/* One value of each: several yielded values are one Array, as each_entry
   gives them. */
static sp_RbVal fx_enum_walk_step(void *ctx, int argc, sp_RbVal *argv) {
  FxEnumWalk *w = (FxEnumWalk *)ctx;
  sp_RbVal v = argc == 0 ? sp_box_nil() : argv[0];
  SP_GC_ROOT_RBVAL(v);
  if (argc > 1) {
    sp_PolyArray *p = sp_PolyArray_new();
    v = sp_box_poly_array(p);
    for (int i = 0; i < argc; i++) sp_PolyArray_push(p, argv[i]);
  }
  switch (w->mode) {
  case FX_EN_COLLECT:
    sp_PolyArray_push(w->acc, v);
    if (w->limit >= 0 && w->acc->len >= w->limit) return fx_cblock_stop(w->self);
    return sp_box_nil();
  case FX_EN_SELECT: {
    /* the block runs as each yields its value, so a change of the state that each makes shows in it */
    sp_RbVal t = fx_y1(w->user, v);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    if (sp_poly_truthy(t) != w->reject) sp_PolyArray_push(w->acc, v);
    return sp_box_nil();
  }
  case FX_EN_TO_H: {
    sp_RbVal pair = fx_yield(w->user, argc, argv);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    pair = fx_to_h_pair(pair, -1);
    sp_PolyPolyHash_set(w->hash, sp_poly_arr_get(pair, 0), sp_poly_arr_get(pair, 1));
    return sp_box_nil();
  }
  case FX_EN_FLAT_MAP: {
    sp_RbVal res = fx_yield(w->user, argc, argv);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    SP_GC_ROOT_RBVAL(res);
    fx_collect(2, w->acc, v, res);
    return sp_box_nil();
  }
  case FX_EN_GROUP_BY: {
    sp_RbVal k = argc == 0 ? fx_yield(w->user, 0, NULL) : fx_y1(w->user, v);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    SP_GC_ROOT_RBVAL(k);
    sp_RbVal list = sp_PolyPolyHash_get(w->hash, k);
    if (list.tag == SP_TAG_NIL) {
      sp_PolyArray *bucket = sp_PolyArray_new();
      SP_GC_ROOT(bucket);
      list = sp_box_poly_array(bucket);
      sp_PolyPolyHash_set(w->hash, k, list);
    }
    sp_PolyArray_push((sp_PolyArray *)list.v.p, v);
    return sp_box_nil();
  }
  case FX_EN_DROP_WHILE: {
    if (!w->hit) {
      sp_RbVal t = argc == 0 ? fx_yield(w->user, 0, NULL) : fx_y1(w->user, v);
      if (L.ctl != FX_CTL_NONE) return sp_box_nil();
      if (sp_poly_truthy(t)) return sp_box_nil();
      w->hit = 1;
    }
    sp_PolyArray_push(w->acc, v);
    return sp_box_nil();
  }
  case FX_EN_MIN_BY:
  case FX_EN_MAX_BY: {
    sp_RbVal k = argc == 0 ? fx_yield(w->user, 0, NULL) : fx_y1(w->user, v);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    SP_GC_ROOT_RBVAL(k);
    int max = w->mode == FX_EN_MAX_BY;
    if (!w->hit || (max ? fx_cmp(k, w->arg) > 0 : fx_cmp(k, w->arg) < 0)) {
      w->found = v;
      w->arg = k;
      w->hit = 1;
    }
    return sp_box_nil();
  }
  case FX_EN_MINMAX_BY: {
    sp_RbVal k = argc == 0 ? fx_yield(w->user, 0, NULL) : fx_y1(w->user, v);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    SP_GC_ROOT_RBVAL(k);
    if (!w->hit) {
      w->found = w->hi = v;
      w->arg = w->hi_key = k;
      w->hit = 1;
    } else {
      if (fx_cmp(k, w->arg) < 0) { w->found = v; w->arg = k; }
      if (fx_cmp(k, w->hi_key) > 0) { w->hi = v; w->hi_key = k; }
    }
    return sp_box_nil();
  }
  case FX_EN_MIN_BY_N:
  case FX_EN_MAX_BY_N: {
    sp_RbVal k = argc == 0 ? fx_yield(w->user, 0, NULL) : fx_y1(w->user, v);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    SP_GC_ROOT_RBVAL(k);
    int max = w->mode == FX_EN_MAX_BY_N;
    sp_int len = w->acc->len;
    if (len == w->limit && (max ? fx_cmp(k, w->keys->data[len - 1]) <= 0 : fx_cmp(k, w->keys->data[len - 1]) >= 0))
      return sp_box_nil();
    sp_int pos = len;
    while (pos > 0 && (max ? fx_cmp(k, w->keys->data[pos - 1]) > 0 : fx_cmp(k, w->keys->data[pos - 1]) < 0))
      pos--;
    if (len < w->limit) {
      sp_PolyArray_push(w->acc, v);
      sp_PolyArray_push(w->keys, k);
      len++;
    }
    for (sp_int j = len - 1; j > pos; j--) {
      sp_PolyArray_set(w->acc, j, w->acc->data[j - 1]);
      sp_PolyArray_set(w->keys, j, w->keys->data[j - 1]);
    }
    sp_PolyArray_set(w->acc, pos, v);
    sp_PolyArray_set(w->keys, pos, k);
    return sp_box_nil();
  }
  case FX_EN_SLICE: {
    sp_PolyArray_push(w->acc, v);
    if (w->acc->len < w->limit) return sp_box_nil();
    sp_PolyArray *chunk = w->acc;
    SP_GC_ROOT(chunk);
    w->acc = sp_PolyArray_new();
    fx_y1(w->user, sp_box_poly_array(chunk));
    return sp_box_nil();
  }
  case FX_EN_CONS: {
    sp_PolyArray_push(w->acc, v);
    if (w->acc->len < w->limit) return sp_box_nil();
    sp_PolyArray *chunk = w->acc;
    SP_GC_ROOT(chunk);
    w->acc = sp_PolyArray_new();
    for (sp_int j = 1; j < chunk->len; j++) sp_PolyArray_push(w->acc, chunk->data[j]);
    fx_y1(w->user, sp_box_poly_array(chunk));
    return sp_box_nil();
  }
  case FX_EN_FIND:
  case FX_EN_TAKE_WHILE: {
    sp_RbVal t = fx_y1(w->user, v);
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    if (w->mode == FX_EN_TAKE_WHILE) {
      if (!sp_poly_truthy(t)) return fx_cblock_stop(w->self);
      sp_PolyArray_push(w->acc, v);
      return sp_box_nil();
    }
    if (!sp_poly_truthy(t)) return sp_box_nil();
    w->found = v;
    w->hit = 1;
    return fx_cblock_stop(w->self);
  }
  default: {
    int eq = w->user ? sp_poly_truthy(fx_y1(w->user, v))
                     : (v.tag == SP_TAG_CLASS && sp_poly_equal(v, w->arg)) || sp_poly_truthy(fx_send(v, "==", 1, &w->arg));
    if (L.ctl != FX_CTL_NONE) return sp_box_nil();
    if (!eq) { w->index++; return sp_box_nil(); }
    w->hit = 1;
    return fx_cblock_stop(w->self);
  }
  }
}

/* Calls each of r with a block of C for w. Returns 0 when a jump of the
   program (a break of a block of the call) is pending. */
static int fx_enum_walk_args(sp_RbVal r, FxEnumWalk *w, int argc, sp_RbVal *argv) {
  FxBlock cb = { .cfn = fx_enum_walk_step, .ctx = w };
  w->self = &cb;
  fx_send_b(r, "each", argc, argv, &cb);
  if (L.ctl == FX_CTL_BREAK_BLOCK && L.ctl_target == &cb) L.ctl = FX_CTL_NONE;
  return L.ctl == FX_CTL_NONE;
}
static int fx_enum_walk(sp_RbVal r, FxEnumWalk *w) {
  return fx_enum_walk_args(r, w, 0, NULL);
}

/* The first n values that the each of r yields: the each stops there. */
static sp_PolyArray *fx_enum_first_n(sp_RbVal r, sp_int n) {
  SP_GC_ROOT_RBVAL(r);
  FxEnumWalk w = { .mode = FX_EN_COLLECT, .limit = n };
  w.acc = sp_PolyArray_new();
  SP_GC_ROOT(w.acc);
  if (n > 0) fx_enum_walk(r, &w);
  return w.acc;
}

/* include?(x) of an Enumerator: each of it, stopped at the hit, so that an
   endless one ends. Answers 0 when a jump of the program is pending. */
static int fx_enum_include(sp_RbVal r, sp_RbVal x, sp_RbVal *out) {
  SP_GC_ROOT_RBVAL(r);
  FxEnumWalk w = { .mode = FX_EN_INCLUDE, .limit = -1, .arg = x, .found = sp_box_nil() };
  SP_GC_ROOT_RBVAL(w.arg);
  w.acc = sp_PolyArray_new();
  SP_GC_ROOT(w.acc);
  if (!fx_enum_walk(r, &w)) { *out = sp_box_nil(); return 1; }
  *out = sp_box_bool(w.hit);
  return 1;
}

/* Whether the prelude's Enumerable takes the call: the block, or the pattern
   of any? and its kin, then runs inside each. A count of arguments it has no
   method for stays with the Array of the values (max(2), count(x)). */
static int fx_enum_streams(const char *name, int argc, const FxBlock *blk) {
  if (FX_IS("any?") || FX_IS("all?") || FX_IS("none?") || FX_IS("one?")) return argc <= 1;
  if (!blk) return 0;
  if (FX_IS("each_with_index") || FX_IS("each_entry")) return 1;
  if (FX_IS("each_with_object")) return argc == 1;
  /* (in bytecode these take several times the CPU of the walk in C) */
  if (FX_IS("flat_map") || FX_IS("collect_concat") || FX_IS("group_by") ||
      FX_IS("each_slice") || FX_IS("each_cons") || FX_IS("drop_while"))
    return 0;
  if (FX_IS("cycle") || FX_IS("sum") || FX_IS("inject") || FX_IS("reduce") ||
      FX_IS("find") || FX_IS("detect"))
    return argc <= 1;
  if (FX_IS("min_by") || FX_IS("max_by") || FX_IS("minmax_by")) return 0;
  return argc == 0;
}

/* The methods of Enumerable on an object whose class includes Enumerable
   and defines each, but not the method. A method that can stop early
   (first, take, find, include?, find_index, take_while) stops the each;
   any other one makes the same call on the Array of all the values. */
static int fx_enum_core_of(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                           sp_RbVal *out, int bound);
static const FxClass *fx_method_value_owner(const FxMethodValue *mv);
static int fx_mv_enum_owner(const FxClass *k);
/* Whether the method of Enumerable answers an Enumerator when it is called with no block. */
static int fx_enum_blockless_enumerator(const char *name, int argc) {
  static const char *const names[] = { "each_slice", "each_cons", "each_with_index", "each_with_object", "each_entry",
    "reverse_each", "map", "collect", "flat_map", "collect_concat", "select", "filter", "find_all", "filter_map",
    "reject", "partition", "group_by", "min_by", "max_by", "minmax_by", "sort_by", "take_while", "drop_while", "find",
    "detect", "chunk", "cycle", "uniq_by", NULL };
  if (!strcmp(name, "find_index")) return argc == 0;
  for (int i = 0; names[i]; i++) if (!strcmp(name, names[i])) return 1;
  return 0;
}
/* min_by and the like with no block: an Enumerator over r, which runs no each
   before a block is there. min_by and its kin have the size of r. */
static int fx_enum_over(sp_RbVal r, const char *name, sp_RbVal *out) {
  const int by = FX_IS("min_by") || FX_IS("max_by") || FX_IS("minmax_by");
  if (!by && !FX_IS("find_index") && !FX_IS("take_while") && !FX_IS("drop_while")) return 0;
  SP_GC_ROOT_RBVAL(r);
  sp_RbVal call = sp_box_sym(sp_sym_intern(name));
  *out = fx_to_enum(r, 1, &call);
  if (by && sp_poly_truthy(fx_respond_to(r, sp_box_sym(sp_sym_intern("size")), sp_box_bool(1))))
    fx_recv_size_attach((sp_Enumerator *)out->v.p);
  return 1;
}
static int fx_enum_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                        sp_RbVal *out) {
  return fx_enum_core_of(r, name, argc, argv, blk, out, 0);
}

/* The Enumerable methods that Hash defines (CRuby 4.0:
   Hash.instance_methods(false) & Enumerable.instance_methods). On a Hash
   whose each is the program's, the other Enumerable methods call that each. */
static int fx_hash_own_enum(const char *name) {
  return FX_IS("any?") || FX_IS("compact") || FX_IS("filter") || FX_IS("include?") ||
         FX_IS("member?") || FX_IS("reject") || FX_IS("select") || FX_IS("to_a") || FX_IS("to_h");
}

/* fx_enum_core; bound: for a Method of Enumerable (Enumerable.instance_method(:select).bind(x)), which takes any
   object whose class defines each: an instance of a class with no Enumerable among its ancestors, or of one under
   Array, Hash or String. */
static int fx_enum_core_of(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                           sp_RbVal *out, int bound) {
  /* a class or module of the program that extends Enumerable, too;
     and a Hash whose each is the program's, for an Enumerable method
     outside fx_hash_own_enum */
  const FxClass *rk = r.tag == SP_TAG_CLASS ? fx_class_value(r) : NULL;
  if (rk && rk->cls_id < FX_CLS_BASE) return 0;
  int hash_each = !bound && fx_is_hash(r) && !fx_hash_own_enum(name) && fx_find_hook(r, "each") != NULL;
  /* A slice Enumerator runs its predicate in the caller context through
     fx_slice_each so a non-local return returns from the enclosing method,
     while external iteration (next, peek, rewind) runs on its generator fiber.
     Hand-written for first/take because the generated wrapper resumes the
     generator fiber (docs/guidelines/builtins.md, kinds 1 and 3). */
  int slice_enum = !bound && fx_is_slice_enum(r);
  if (bound ? FX_IS("each") || !fx_builtin_module_has(fx_builtin("Enumerable"), sp_sym_intern(name))
            : (!rk && !fx_is_fx_object(r) && !hash_each && !slice_enum) || FX_IS("each") || !fx_builtin_module_name(r, name) ||
                !fx_builtin_module_has(fx_builtin("Enumerable"), sp_sym_intern(name))) return 0;   /* (Comparable's <) */
  /* a method of Kernel (class, inspect, ...) is not one of Enumerable;
     select is both, and Enumerable comes first in the ancestors */
  if (!bound && fx_object_method_name(name) && !FX_IS("select")) return 0;
  /* lazy makes an Enumerator::Lazy of the object (fx_seq_collector), and
     an each with no end has no Array of all the values */
  if (FX_IS("lazy") || FX_IS("chain")) return 0;
  /* a bound method that answers an Enumerator with no block: the Enumerator calls the method by name on the
     receiver. That is the method of Enumerable, which the Array of the values stands for, only where Enumerable is
     the first ancestor with the name (Array#map reads the storage; a NoMethodError in CRuby for a class with no
     Enumerable). */
  if (bound && !blk && fx_enum_blockless_enumerator(name, argc)) {
    FxMethodValue byname = { .recv = r, .name = sp_sym_intern(name) };
    if (fx_find_method(fx_lookup_class(r), byname.name) || !fx_mv_enum_owner(fx_method_value_owner(&byname))) return 0;
  }
  sp_sym each = sp_sym_intern("each");
  if ((!bound && !fx_is_a(r, fx_builtin("Enumerable"))) ||
      (!hash_each && !slice_enum && !fx_data_enum_to_h(r, name) && !(rk ? fx_find_smethod(rk, each) : fx_find_method(fx_lookup_class(r), each))))
    return 0;
  if (!blk && fx_blockless_memo(r, name, argc, argv, out)) return 1;
  /* (an Enumerator of the Array of the values would not be one over r) */
  if (!blk && FX_IS("each_with_object")) return 0;
  /* On a slice-backed Enumerator, delegate Enumerator#each_with_index,
     each_with_object with a block, and 0-arg to_a/entries to fx_iter /
     fx_fiber_core so return values, chaining and GC-heap collection match. */
  if (slice_enum &&
      ((FX_IS("each_with_index") && argc == 0) ||
       (blk && argc == 1 && FX_IS("each_with_object")) ||
       (!blk && argc == 0 && (FX_IS("to_a") || FX_IS("entries")))))
    return 0;
  /* Blockless Enumerator-returning methods that have a generated wrapper
     stay on the wrapper so no shadow is introduced. */
  if (slice_enum && !blk && fx_enum_blockless_enumerator(name, argc) && fx_bop_find(r, name, argc, argv))
    return 0;
  SP_GC_ROOT_RBVAL(r);
  /* Deferred receiver-backed Enumerator for blockless calls: converts and
     validates numeric arguments eagerly, and attaches a receiver size proc
     where CRuby provides a size. */
  if (!blk && !bound && fx_enum_blockless_enumerator(name, argc)) {
    sp_RbVal conv_arg = sp_box_nil();
    SP_GC_ROOT_RBVAL(conv_arg);
    int is_slice = FX_IS("each_slice") || FX_IS("each_cons");
    int is_cycle = FX_IS("cycle");
    int is_find = FX_IS("find") || FX_IS("detect");
    int is_vararg = FX_IS("each_with_index") || FX_IS("each_entry") || FX_IS("reverse_each");
    int is_by_n = FX_IS("min_by") || FX_IS("max_by");
    if (is_slice) {
      if (argc != 1)
        sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 1)", argc));
      sp_int n = sp_poly_arg_int_chk(argv[0]);
      if (n <= 0) sp_raise_cls("ArgumentError", sp_sprintf("invalid %s", FX_IS("each_cons") ? "size" : "slice size"));
      conv_arg = sp_box_int(n);
      argv = &conv_arg;
    } else if (is_cycle) {
      if (argc > 1)
        sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0..1)", argc));
    } else if (is_find || is_by_n) {
      if (argc > 1)
        sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0..1)", argc));
    } else if (!is_vararg) {
      if (argc != 0)
        sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0)", argc));
    }
    int unsized = is_find || FX_IS("find_index") || FX_IS("take_while") || FX_IS("drop_while");
    int has_size = hash_each || (!slice_enum && fx_find_method(fx_lookup_class(r), sp_sym_intern("size")) != NULL);
    int sized = !unsized && has_size;
    int regroup = argc == 0 && (FX_IS("partition") || FX_IS("group_by"));
    if (regroup || hash_each || !sized || argc > 0 || is_cycle) {
      sp_PolyArray *ea = sp_PolyArray_new();
      SP_GC_ROOT(ea);
      sp_PolyArray_push(ea, sp_box_sym(sp_sym_intern(name)));
      for (int i = 0; i < argc; i++) sp_PolyArray_push(ea, argv[i]);
      *out = fx_to_enum(r, (int)ea->len, ea->data);
      if (sized) fx_recv_size_attach((sp_Enumerator *)out->v.p);
      return 1;
    }
  }
  if (!blk && !bound && argc == 0 && fx_enum_over(r, name, out)) return 1;
  if (fx_slice_enum(r, name, argc, argv, blk, out)) return 1;
  if (fx_enum_streams(name, argc, blk) && fx_enum_helpers_builtin() &&
      fx_prelude_enum_call(r, name, argc, argv, blk, out))
    return 1;
  FxEnumWalk w = { .mode = FX_EN_COLLECT, .limit = -1, .arg = sp_box_nil(), .found = sp_box_nil(),
                   .hi = sp_box_nil(), .hi_key = sp_box_nil() };
  w.acc = sp_PolyArray_new();
  SP_GC_ROOT(w.acc);
  SP_GC_ROOT(w.keys);
  SP_GC_ROOT_RBVAL(w.arg);
  SP_GC_ROOT_RBVAL(w.found);
  SP_GC_ROOT_RBVAL(w.hi);
  SP_GC_ROOT_RBVAL(w.hi_key);
  if ((FX_IS("select") || FX_IS("filter") || FX_IS("reject")) && argc == 0 && blk) {
    w.mode = FX_EN_SELECT;
    w.user = blk;
    w.reject = FX_IS("reject");
    if (!fx_enum_walk(r, &w)) { *out = sp_box_nil(); return 1; }
    *out = sp_box_poly_array(w.acc);
    return 1;
  }
  if (FX_IS("to_h") && argc == 0 && blk) {
    /* the block of to_h runs for each pair as the each yields it, so a break of it ends the each */
    w.mode = FX_EN_TO_H;
    w.user = blk;
    w.hash = sp_PolyPolyHash_new();
    SP_GC_ROOT(w.hash);
    if (!fx_enum_walk(r, &w)) { *out = sp_box_nil(); return 1; }
    *out = sp_box_obj(w.hash, SP_BUILTIN_POLY_POLY_HASH);
    return 1;
  }
  if ((FX_IS("flat_map") || FX_IS("collect_concat")) && blk) {
    if (argc != 0)
      sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0)", argc));
    w.mode = FX_EN_FLAT_MAP;
    w.user = blk;
    if (!fx_enum_walk(r, &w)) { *out = sp_box_nil(); return 1; }
    *out = sp_box_poly_array(w.acc);
    return 1;
  }
  if (FX_IS("group_by") && blk) {
    if (argc != 0)
      sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0)", argc));
    w.mode = FX_EN_GROUP_BY;
    w.user = blk;
    w.hash = sp_PolyPolyHash_new();
    SP_GC_ROOT(w.hash);
    if (!fx_enum_walk(r, &w)) { *out = sp_box_nil(); return 1; }
    *out = sp_box_obj(w.hash, SP_BUILTIN_POLY_POLY_HASH);
    return 1;
  }
  if (FX_IS("drop_while") && blk) {
    if (argc != 0)
      sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0)", argc));
    w.mode = FX_EN_DROP_WHILE;
    w.user = blk;
    if (!fx_enum_walk(r, &w)) { *out = sp_box_nil(); return 1; }
    *out = sp_box_poly_array(w.acc);
    return 1;
  }
  if ((FX_IS("min_by") || FX_IS("max_by")) && blk) {
    if (argc > 1)
      sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0..1)", argc));
    int max = name[1] == 'a';
    if (argc == 1) {
      sp_int n = sp_poly_arg_int_chk(argv[0]);
      if (n < 0) sp_raise_cls("ArgumentError", sp_sprintf("negative size (%lld)", (long long)n));
      if (n == 0) { *out = sp_box_poly_array(sp_PolyArray_new()); return 1; }
      w.mode = max ? FX_EN_MAX_BY_N : FX_EN_MIN_BY_N;
      w.limit = n;
      w.user = blk;
      w.keys = sp_PolyArray_new();
      if (!fx_enum_walk(r, &w)) { *out = sp_box_nil(); return 1; }
      *out = sp_box_poly_array(w.acc);
      return 1;
    }
    w.mode = max ? FX_EN_MAX_BY : FX_EN_MIN_BY;
    w.user = blk;
    if (!fx_enum_walk(r, &w)) { *out = sp_box_nil(); return 1; }
    *out = w.found;
    return 1;
  }
  if (FX_IS("minmax_by") && blk) {
    if (argc != 0)
      sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0)", argc));
    w.mode = FX_EN_MINMAX_BY;
    w.user = blk;
    if (!fx_enum_walk(r, &w)) { *out = sp_box_nil(); return 1; }
    *out = fx_pair(w.found, w.hi);
    return 1;
  }
  if ((FX_IS("each_slice") || FX_IS("each_cons")) && blk) {
    if (argc != 1)
      sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 1)", argc));
    sp_int n = sp_poly_arg_int_chk(argv[0]);
    int cons = FX_IS("each_cons");
    if (n <= 0) sp_raise_cls("ArgumentError", sp_sprintf("invalid %s", cons ? "size" : "slice size"));
    int has_size = hash_each || (!slice_enum && fx_find_method(fx_lookup_class(r), sp_sym_intern("size")) != NULL);
    if (has_size) {
      sp_RbVal szv = fx_send(r, "size", 0, NULL);
      if (szv.tag == SP_TAG_INT) {
        if (cons && szv.v.i >= 0 && szv.v.i < n) { *out = r; return 1; }
        if (!cons && szv.v.i > 0 && szv.v.i < n) n = szv.v.i;
      }
    }
    w.mode = cons ? FX_EN_CONS : FX_EN_SLICE;
    w.limit = n;
    w.user = blk;
    if (!fx_enum_walk(r, &w)) { *out = sp_box_nil(); return 1; }
    if (!cons && w.acc->len > 0) {
      fx_y1(blk, sp_box_poly_array(w.acc));
      if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
    }
    *out = r;
    return 1;
  }
  if (FX_IS("reverse_each") && blk) {
    if (!fx_enum_walk_args(r, &w, argc, argv)) { *out = sp_box_nil(); return 1; }
    for (sp_int i = w.acc->len - 1; i >= 0; i--) {
      fx_y1(blk, w.acc->data[i]);
      if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
    }
    *out = r;
    return 1;
  }
  if (FX_IS("to_a") || FX_IS("entries")) {
    if (!fx_enum_walk_args(r, &w, argc, argv)) { *out = sp_box_nil(); return 1; }
    *out = sp_box_poly_array(w.acc);
    return 1;
  }
  if ((FX_IS("first") || FX_IS("take")) && argc <= 1) {
    if (argc == 1) {
      sp_int n = sp_poly_arg_int_chk(argv[0]);
      if (n < 0) sp_raise_cls("ArgumentError", "attempt to take negative size");
      w.limit = n;
    } else {
      if (FX_IS("take")) return 0;
      w.limit = 1;
    }
    if (w.limit > 0 && !fx_enum_walk(r, &w)) { *out = sp_box_nil(); return 1; }
    *out = argc == 1 ? sp_box_poly_array(w.acc) : w.acc->len ? w.acc->data[0] : sp_box_nil();
    return 1;
  }
  int find = (FX_IS("find") || FX_IS("detect")) && argc == 0 && blk;
  int incl = (FX_IS("include?") || FX_IS("member?")) && argc == 1;
  int index = FX_IS("find_index") && ((argc == 1 && !blk) || (argc == 0 && blk));
  int twhile = FX_IS("take_while") && argc == 0 && blk;
  if (find || incl || index || twhile) {
    w.mode = find ? FX_EN_FIND : twhile ? FX_EN_TAKE_WHILE : incl ? FX_EN_INCLUDE : FX_EN_INDEX;
    w.user = argc == 0 ? blk : NULL;
    if (argc == 1) w.arg = argv[0];
    if (!fx_enum_walk(r, &w)) { *out = sp_box_nil(); return 1; }
    *out = find ? w.found : twhile ? sp_box_poly_array(w.acc) : incl ? sp_box_bool(w.hit)
                                   : w.hit ? sp_box_int(w.index) : sp_box_nil();
    return 1;
  }
  if (!fx_enum_walk(r, &w)) { *out = sp_box_nil(); return 1; }
  sp_RbVal a = sp_box_poly_array(w.acc);
  SP_GC_ROOT_RBVAL(a);
  if (FX_IS("zip") && fx_zip_empty(w.acc->len, argc, argv, blk, out)) return 1;
  /* (an Enumerator of these would be over the Array, not over r) */
  if (!blk && argc == 0 && fx_blockless_name(name)) return 0;
  /* each_with_index { } and its kin answer the receiver, as CRuby does;
     each_with_object answers the memo */
  sp_RbVal v = fx_send_b(a, FX_IS("each_entry") ? "each" : name, argc, argv, blk);
  *out = blk && ((!strncmp(name, "each_", 5) && !FX_IS("each_with_object")) || FX_IS("reverse_each")) ? r : v;
  return 1;
}

/* inject(:sym) and inject(init, :sym): a method name in place of a block. */
static int fx_inject_sym(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (!(FX_IS("inject") || FX_IS("reduce")) || argc < 1 || argc > 2) return 0;
  if (argv[argc - 1].tag != SP_TAG_SYM) return 0;
  FxSeq s;
  if (!fx_seq_open(r, &s)) return 0;
  FX_SEQ_ROOT(s);
  const char *op = sp_sym_to_s((sp_sym)argv[argc - 1].v.i);
  sp_RbVal a = argc == 2 ? argv[0] : sp_box_nil(), v = sp_box_nil();
  SP_GC_ROOT_RBVAL(a);
  SP_GC_ROOT_RBVAL(v);
  int have = argc == 2;
  while (fx_seq_next(&s, &v)) {
    if (!have) { a = v; have = 1; continue; }
    a = fx_send(a, op, 1, &v);
  }
  *out = a;
  return 1;
}

/* ---- a Range of objects ----

   A Range whose ends are no Integer, Float, String or Symbol is the
   sp_ObjRange of the runtime: the two ends as boxed values, nil for an end
   that is not there (fx_range_make, walk.c). The table has the methods
   that read the ends (begin, end, first, last, min, max, inspect, to_s,
   hash, dup). The methods here ask the ends, as CRuby does: <=> to compare
   (cover?, ===), succ to walk (each, and with it the methods of
   Enumerable), and + for step. */

static int fx_is_orange(sp_RbVal r) {
  return r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_OBJ_RANGE && r.v.p;
}

/* a <=> b as -1, 0 or 1, or 2 when they do not compare */
static int fx_orange_cmp(sp_RbVal a, sp_RbVal b) {
  sp_RbVal c = fx_class_cmp_int(fx_send(a, "<=>", 1, &b));
  return c.tag == SP_TAG_NIL ? 2 : (int)c.v.i;
}

/* Whether the Range covers v by <=>, as CRuby's r_cover_p: an end that
   does not compare with v does not cover it. */
static int fx_orange_covers(sp_RbVal r, sp_RbVal v) {
  const sp_ObjRange *g = (const sp_ObjRange *)r.v.p;
  if (g->first.tag != SP_TAG_NIL) {
    int c = fx_orange_cmp(g->first, v);
    if (c == 2 || c > 0) return 0;
    g = (const sp_ObjRange *)r.v.p;
  }
  if (g->last.tag != SP_TAG_NIL) {
    int c = fx_orange_cmp(v, g->last);
    if (c == 2 || c > 0 || (c == 0 && g->excl)) return 0;
  }
  return 1;
}

/* The Range walks from its begin with succ: TypeError for a Range with no
   begin, and for a begin with no succ. */
static void fx_orange_walks(sp_RbVal r) {
  sp_RbVal first = ((const sp_ObjRange *)r.v.p)->first;
  if (first.tag == SP_TAG_NIL) sp_raise_cls("TypeError", "can't iterate from NilClass");
  if (!sp_poly_truthy(fx_respond_to(first, sp_box_sym(sp_sym_intern("succ")), sp_box_bool(0))))
    sp_raise_cls("TypeError", sp_sprintf("can't iterate from %s", fx_class_of(first)->name));
}

/* The walk of the Range, as CRuby's range_each_func: each element goes to
   the block, or into acc, at most limit of them (-1: all). step is the
   value that + adds for Range#step, or nil for succ. Answers 0 when the
   block stopped the walk (a break, a throw). */
static int fx_orange_walk(sp_RbVal r, const FxBlock *blk, sp_PolyArray *acc, sp_int limit, sp_RbVal step) {
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(r);
  SP_GC_ROOT(acc);
  SP_GC_ROOT_RBVAL(step);
  sp_RbVal v = ((const sp_ObjRange *)r.v.p)->first, last = ((const sp_ObjRange *)r.v.p)->last;
  SP_GC_ROOT_RBVAL(v);
  SP_GC_ROOT_RBVAL(last);
  const int excl = ((const sp_ObjRange *)r.v.p)->excl != 0;
  for (sp_int n = 0; limit < 0 || n < limit; n++) {
    int c = -1;
    if (last.tag != SP_TAG_NIL) {
      c = fx_orange_cmp(v, last);
      if (c == 2 || c > 0 || (c == 0 && excl)) break;
    }
    if (acc) sp_PolyArray_push(acc, v);
    if (blk) {
      fx_y1(blk, v);
      if (L.ctl != FX_CTL_NONE) return 0;
    }
    if (c == 0) break;
    v = step.tag == SP_TAG_NIL ? fx_send(v, "succ", 0, NULL) : fx_send(v, "+", 1, &step);
  }
  return 1;
}

/* Is v a number, one that CRuby's Range#step counts? */
static int fx_orange_real(sp_RbVal v) {
  return v.tag == SP_TAG_INT || v.tag == SP_TAG_FLT || v.tag == SP_TAG_BIGINT || sp_poly_is_rat_kind(v);
}

/* The count of values of a blockless step with a Rational end or step, for
   which spinel has no arithmetic sequence: CRuby's arith_seq_size */
static sp_RbVal fx_orange_count(sp_RbVal first, sp_RbVal last, sp_RbVal step, int excl) {
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(first);
  SP_GC_ROOT_RBVAL(last);
  SP_GC_ROOT_RBVAL(step);
  if (first.tag == SP_TAG_NIL) return sp_box_nil();
  if (last.tag == SP_TAG_NIL) return sp_box_float(INFINITY);
  if (first.tag == SP_TAG_FLT || last.tag == SP_TAG_FLT || step.tag == SP_TAG_FLT) {
    double fn = sp_float_step_size(sp_poly_to_f(first), sp_poly_to_f(last), sp_poly_to_f(step), excl);
    return isnan(fn) ? sp_box_nil() : isinf(fn) ? sp_box_float(fn) : sp_box_f_to_int(fn);
  }
  sp_RbVal diff = fx_send(last, "-", 1, &first);
  SP_GC_ROOT_RBVAL(diff);
  sp_RbVal n = fx_send(diff, "div", 1, &step);
  SP_GC_ROOT_RBVAL(n);
  sp_RbVal zero = sp_box_int(0), one = sp_box_int(1);
  if (fx_orange_cmp(n, zero) < 0) return zero;
  if (excl) {
    sp_RbVal at = fx_send(step, "*", 1, &n);
    SP_GC_ROOT_RBVAL(at);
    at = fx_send(first, "+", 1, &at);
    if (fx_orange_cmp(at, last) == 0) return n;
  }
  return fx_send(n, "+", 1, &one);
}

/* step and % of a Range with a numeric end: Integers, Bignums and Floats
   are spinel's arithmetic sequence, and a Rational walks as any other value
   with its count as the size of a blockless call. Answers 0 for a Range or
   a step that is no number. */
static int fx_orange_num_step(sp_RbVal r, const char *name, sp_RbVal step, const FxBlock *blk, sp_RbVal *out) {
  const sp_ObjRange *g = (const sp_ObjRange *)r.v.p;
  sp_RbVal first = g->first, last = g->last;
  const int excl = g->excl != 0;
  if (!fx_orange_real(step) || !(fx_orange_real(first) || first.tag == SP_TAG_NIL) ||
      !(fx_orange_real(last) || last.tag == SP_TAG_NIL) || (first.tag == SP_TAG_NIL && (last.tag == SP_TAG_NIL || blk)))
    return 0;
  if (fx_orange_cmp(step, sp_box_int(0)) == 0) sp_raise_cls("ArgumentError", "step can't be 0");
  if (!sp_poly_is_rat_kind(first) && !sp_poly_is_rat_kind(last) && !sp_poly_is_rat_kind(step)) {
    sp_RbVal seq = sp_box_obj(sp_aseq_new(r, step, sp_box_nil(), SP_ASEQ_RANGE | 1 | (FX_IS("%") ? SP_ASEQ_PCT : 0)),
                              SP_BUILTIN_ENUMERATOR);
    if (!blk) { *out = seq; return 1; }
    SP_GC_ROOT_RBVAL(seq);
    fx_send_b(seq, "each", 0, NULL, blk);
    *out = L.ctl == FX_CTL_NONE ? r : sp_box_nil();
    return 1;
  }
  if (blk) return 0;
  SP_GC_ROOT_RBVAL(step);
  sp_RbVal ea[2] = { sp_box_sym(sp_sym_intern(name)), step };
  sp_RbVal en = fx_to_enum(r, 2, ea);
  SP_GC_ROOT_RBVAL(en);
  sp_RbVal n = fx_orange_count(first, last, step, excl);
  sp_Enumerator *e = (sp_Enumerator *)en.v.p;
  sp_gc_wb(e);
  e->size = n;
  e->size_nil = FALSE;   /* sp_enum_with_src set it for a Range of objects */
  *out = en;
  return 1;
}

/* The nanoseconds from first to last, two Times, as an Integer: Time#- gives
   a Float, which rounds past 2**53 seconds */
static sp_RbVal fx_time_span_ns(sp_RbVal first, sp_RbVal last) {
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(first);
  SP_GC_ROOT_RBVAL(last);
  sp_RbVal a = fx_send(first, "to_i", 0, NULL);
  SP_GC_ROOT_RBVAL(a);
  sp_RbVal sec = fx_send(last, "to_i", 0, NULL);
  SP_GC_ROOT_RBVAL(sec);
  sec = fx_send(sec, "-", 1, &a);
  sp_RbVal billion = sp_box_int(1000000000);
  sec = fx_send(sec, "*", 1, &billion);
  a = fx_send(first, "nsec", 0, NULL);
  sp_RbVal ns = fx_send(last, "nsec", 0, NULL);
  ns = fx_send(ns, "-", 1, &a);
  return fx_send(sec, "+", 1, &ns);
}

/* Whether step(n) of a Range of Times or of numbers yields more than its
   begin, told by the sign of n before an addition: -1 nothing to yield (a
   Float sum may round to the far side of the begin), 1 the begin alone (n
   is longer than the Range of Times by over a second, and begin + n may be
   past what a Time holds), 0 walk: within a second the addition decides,
   as a Time cuts n to its own precision. */
static int fx_orange_step_reach(sp_RbVal first, sp_RbVal last, sp_RbVal step, int dir) {
  const int time = first.tag == SP_TAG_OBJ && first.cls_id == SP_BUILTIN_TIME;
  if (!fx_orange_real(step) || !(time || (fx_orange_real(first) && fx_orange_real(last)))) return 0;
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(first);
  SP_GC_ROOT_RBVAL(last);
  SP_GC_ROOT_RBVAL(step);
  /* a Time takes no step that is not finite: the addition raises */
  if (time && step.tag == SP_TAG_FLT && !isfinite(step.v.f)) return 0;
  int way = fx_orange_cmp(step, sp_box_int(0));
  if (way == 0 || way != -dir) return -1;
  if (!time) return 0;
  sp_RbVal span = fx_time_span_ns(first, last);
  SP_GC_ROOT_RBVAL(span);
  sp_RbVal by = fx_send(step, "to_r", 0, NULL), billion = sp_box_int(1000000000);
  SP_GC_ROOT_RBVAL(by);
  by = fx_send(by, "*", 1, &billion);
  sp_RbVal second = sp_box_int(way * 1000000000);
  span = fx_send(span, "+", 1, &second);
  int c = fx_orange_cmp(span, by);
  return c != 0 && c != way ? 1 : 0;
}

/* The walk of step(n), as CRuby's: toward the end only. Nothing when begin + n
   is on the other side of begin from the end, or is begin; a Range of one
   value yields it. Answers 0 when the block left the walk. */
static int fx_orange_step(sp_RbVal r, const FxBlock *blk, sp_RbVal step) {
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(r);
  SP_GC_ROOT_RBVAL(step);
  sp_RbVal v = ((const sp_ObjRange *)r.v.p)->first, last = ((const sp_ObjRange *)r.v.p)->last;
  SP_GC_ROOT_RBVAL(v);
  SP_GC_ROOT_RBVAL(last);
  const int excl = ((const sp_ObjRange *)r.v.p)->excl != 0, endless = last.tag == SP_TAG_NIL;
  int dir = 0;
  if (!endless) {
    dir = fx_orange_cmp(v, last);
    if (dir == 2) return 1;
    if (dir == 0) {
      if (!excl) fx_y1(blk, v);
      return L.ctl == FX_CTL_NONE;
    }
    const int reach = fx_orange_step_reach(v, last, step, dir);
    if (reach < 0) return 1;
    if (reach > 0) {
      fx_y1(blk, v);
      return L.ctl == FX_CTL_NONE;
    }
    sp_RbVal next = fx_send(v, "+", 1, &step);
    SP_GC_ROOT_RBVAL(next);
    if (L.ctl != FX_CTL_NONE) return 0;
    if (fx_orange_cmp(v, next) != dir) return 1;
  }
  for (;;) {
    int c = endless ? dir : fx_orange_cmp(v, last);
    if (c != dir && (c != 0 || excl)) break;
    fx_y1(blk, v);
    if (L.ctl != FX_CTL_NONE) return 0;
    if (c != dir) break;
    v = fx_send(v, "+", 1, &step);
    if (L.ctl != FX_CTL_NONE) return 0;
  }
  return 1;
}

/* The elements of the Range, as CRuby's to_a: RangeError for a Range with
   no end. */
static sp_PolyArray *fx_orange_array(sp_RbVal r) {
  SP_GC_ROOT_RBVAL(r);
  fx_orange_walks(r);
  if (((const sp_ObjRange *)r.v.p)->last.tag == SP_TAG_NIL)
    sp_raise_cls("RangeError", "cannot convert endless range to an array");
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  fx_orange_walk(r, NULL, a, -1, sp_box_nil());
  return a;
}

/* The methods of Enumerable that the Array of the elements answers. */
static int fx_orange_enumerable(const char *name) {
  static const char *const names[] = {
    "to_a", "entries", "map", "collect", "flat_map", "collect_concat", "select", "filter", "filter_map", "reject",
    "each_with_index", "each_with_object", "each_slice", "each_cons", "each_entry", "take_while", "drop",
    "drop_while", "count", "find", "detect", "find_index", "find_all", "any?", "all?", "none?", "one?", "minmax",
    "min_by", "max_by", "minmax_by", "reduce", "inject", "sum", "sort", "sort_by", "zip", "group_by", "partition",
    "tally", "uniq", "to_h", "to_set", "include?", "member?", "reverse_each", "cycle",
    "lazy", NULL
  };
  for (int i = 0; names[i]; i++)
    if (FX_IS(names[i])) return 1;
  return 0;
}

/* An end that CRuby's include? compares with, where another end is walked:
   a number, or an object with to_int. */
static int fx_orange_linear(sp_RbVal v) {
  if (fx_orange_real(v) || fx_is_a(v, fx_builtin("Numeric"))) return 1;
  return sp_poly_is_user_obj(v) && sp_poly_truthy(fx_respond_to(v, sp_box_sym(sp_sym_intern("to_int")), sp_box_bool(1)));
}

static int fx_orange_int(sp_RbVal v) { return v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT; }

/* a op b of two numbers */
static sp_RbVal fx_orange_op(sp_RbVal a, const char *op, sp_RbVal b) {
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(a);
  SP_GC_ROOT_RBVAL(b);
  return fx_send(a, op, 1, &b);
}

/* The methods CRuby computes from the ends of a Range of Integers, one of
   them past a fixnum, where the walk would not end. */
static int fx_orange_computed(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                              sp_RbVal *out) {
  SP_GC_SAVE();
  const sp_ObjRange *g = (const sp_ObjRange *)r.v.p;
  sp_RbVal first = g->first, last = g->last;
  const int excl = g->excl != 0, endless = last.tag == SP_TAG_NIL;
  if (blk || !(fx_orange_int(first) || first.tag == SP_TAG_NIL)) return 0;
  SP_GC_ROOT_RBVAL(first);
  SP_GC_ROOT_RBVAL(last);
  sp_RbVal zero = sp_box_int(0), one = sp_box_int(1);
  if (argc == 0 && (FX_IS("count") || FX_IS("size"))) {
    if (first.tag == SP_TAG_NIL) {
      if (FX_IS("size")) return 0;   /* TypeError, as for each */
      *out = sp_box_float(INFINITY);
      return 1;
    }
    if (endless || (last.tag == SP_TAG_FLT && !isfinite(last.v.f))) {
      *out = endless || last.v.f > 0 ? sp_box_float(INFINITY) : zero;
      return 1;
    }
    if (!fx_orange_real(last)) return 0;
    sp_RbVal diff = fx_orange_op(last, "-", first);
    SP_GC_ROOT_RBVAL(diff);
    sp_RbVal n = fx_send(diff, "floor", 0, NULL);
    SP_GC_ROOT_RBVAL(n);
    if (!excl || fx_orange_cmp(n, diff) != 0) n = fx_orange_op(n, "+", one);
    *out = fx_orange_cmp(n, zero) < 0 ? zero : n;
    return 1;
  }
  const int sum = FX_IS("sum") && argc <= 1, minmax = FX_IS("minmax") && argc == 0;
  const int top = FX_IS("max") && argc == 0 && excl;
  const int tail = argc == 1 && (FX_IS("max") || FX_IS("last"));
  if (argc == 1 && FX_IS("min") && first.tag != SP_TAG_NIL) {
    *out = fx_send(r, "first", 1, argv);
    return 1;
  }
  if (!(sum || minmax || top || tail)) return 0;
  if (endless) {
    if (tail)
      sp_raise_cls("RangeError", FX_IS("max") ? "cannot get the maximum of endless range"
                                              : "cannot get the last element of endless range");
    return 0;
  }
  if (!fx_orange_int(last) || ((sum || minmax) && first.tag == SP_TAG_NIL)) return 0;
  if (sum && argc == 1 && !fx_orange_int(argv[0])) return 0;
  sp_RbVal hi = excl ? fx_orange_op(last, "-", one) : last;
  SP_GC_ROOT_RBVAL(hi);
  const int none = first.tag != SP_TAG_NIL && fx_orange_cmp(first, hi) > 0;
  if (top) {
    *out = none ? sp_box_nil() : hi;
    return 1;
  }
  if (minmax) {
    *out = fx_pair(none ? sp_box_nil() : first, none ? sp_box_nil() : hi);
    return 1;
  }
  if (sum) {
    sp_RbVal acc = argc == 1 ? argv[0] : zero;
    SP_GC_ROOT_RBVAL(acc);
    if (!none) {
      sp_RbVal ends = fx_orange_op(hi, "+", first);
      SP_GC_ROOT_RBVAL(ends);
      sp_RbVal n = fx_orange_op(fx_orange_op(hi, "-", first), "+", one);
      SP_GC_ROOT_RBVAL(n);
      sp_RbVal all = fx_orange_op(ends, "*", n);
      SP_GC_ROOT_RBVAL(all);
      acc = fx_orange_op(acc, "+", fx_orange_op(all, "/", sp_box_int(2)));
    }
    *out = acc;
    return 1;
  }
  sp_int want = sp_poly_arg_int_chk(argv[0]);
  if (want < 0)
    sp_raise_cls("ArgumentError", FX_IS("max") ? "negative array size (or size too big)" : "negative array size");
  if (first.tag != SP_TAG_NIL) {
    sp_RbVal n = none ? zero : fx_orange_op(fx_orange_op(hi, "-", first), "+", one);
    SP_GC_ROOT_RBVAL(n);
    if (fx_orange_cmp(n, sp_box_int(want)) < 0) want = sp_poly_arg_int_chk(n);
  }
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  const int down = FX_IS("max");
  sp_RbVal v = down || want == 0 ? hi : fx_orange_op(hi, "-", sp_box_int(want - 1));
  SP_GC_ROOT_RBVAL(v);
  for (sp_int i = 0; i < want; i++) {
    sp_PolyArray_push(a, v);
    if (i + 1 < want) v = fx_orange_op(v, down ? "-" : "+", one);
  }
  *out = sp_box_poly_array(a);
  return 1;
}

static int fx_orange_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                          sp_RbVal *out) {
  if (!fx_is_orange(r)) return 0;
  SP_GC_ROOT_RBVAL(r);
  const sp_ObjRange *g = (const sp_ObjRange *)r.v.p;
  if (argc == 1 && (FX_IS("cover?") || FX_IS("==="))) {
    *out = sp_box_bool(fx_orange_covers(r, argv[0]));
    return 1;
  }
  /* include? and member? compare too where an end is a number; other ends
     are walked, which a Range with a side open cannot be */
  if (argc == 1 && (FX_IS("include?") || FX_IS("member?"))) {
    if (fx_orange_linear(g->first) || fx_orange_linear(g->last)) {
      *out = sp_box_bool(fx_orange_covers(r, argv[0]));
      return 1;
    }
    g = (const sp_ObjRange *)r.v.p;
    if (g->first.tag == SP_TAG_NIL || g->last.tag == SP_TAG_NIL)
      sp_raise_cls("TypeError", "cannot determine inclusion in beginless/endless ranges");
  }
  if (fx_orange_computed(r, name, argc, argv, blk, out)) return 1;
  g = (const sp_ObjRange *)r.v.p;
  /* ==: a Range of the same ends by ==, and eql? by eql? */
  if (argc == 1 && (FX_IS("==") || FX_IS("eql?"))) {
    sp_RbVal o = argv[0];
    int same = fx_is_orange(o) && (((const sp_ObjRange *)o.v.p)->excl != 0) == (g->excl != 0);
    if (same) {
      sp_RbVal a = g->first, b = g->last;
      SP_GC_ROOT_RBVAL(a);
      SP_GC_ROOT_RBVAL(b);
      sp_RbVal oa = ((const sp_ObjRange *)o.v.p)->first, ob = ((const sp_ObjRange *)o.v.p)->last;
      SP_GC_ROOT_RBVAL(oa);
      SP_GC_ROOT_RBVAL(ob);
      same = sp_poly_truthy(fx_send(a, name, 1, &oa)) && sp_poly_truthy(fx_send(b, name, 1, &ob));
    }
    *out = sp_box_bool(same);
    return 1;
  }
  /* each: the walk, or an Enumerator of it with no block */
  if (argc == 0 && FX_IS("each")) {
    if (!blk) {
      sp_RbVal m = sp_box_sym(sp_sym_intern("each"));
      *out = fx_to_enum(r, 1, &m);
      return 1;
    }
    fx_orange_walks(r);
    *out = fx_orange_walk(r, blk, NULL, -1, sp_box_nil()) ? r : sp_box_nil();
    return 1;
  }
  /* step(n) and %: the walk by +, as CRuby adds the step to an end that
     is no number and no String; with no block, an Enumerator over step so
     an endless Range does not loop forever */
  if (argc == 1 && (FX_IS("step") || FX_IS("%"))) {
    if (fx_orange_num_step(r, name, argv[0], blk, out)) return 1;
    if (g->first.tag == SP_TAG_NIL)
      sp_raise_cls("ArgumentError", blk ? "#step iteration for beginless ranges is meaningless"
                                        : "#step for non-numeric beginless ranges is meaningless");
    if (blk) {
      *out = fx_orange_step(r, blk, argv[0]) ? r : sp_box_nil();
      return 1;
    }
    sp_RbVal ea[2] = { sp_box_sym(sp_sym_intern(name)), argv[0] };
    *out = fx_to_enum(r, 2, ea);
    return 1;
  }
  /* size: nil for a Range that walks, as CRuby counts only numbers */
  if (argc == 0 && FX_IS("size")) {
    fx_orange_walks(r);
    *out = sp_box_nil();
    return 1;
  }
  /* first with no argument is the begin, and the table has it; a Range
     with no begin has none */
  if (argc == 0 && FX_IS("first") && g->first.tag == SP_TAG_NIL)
    sp_raise_cls("RangeError", "cannot get the first element of beginless range");
  /* first(n) and take(n): n elements of the walk, also of a Range with
     no end */
  if (argc == 1 && (FX_IS("first") || FX_IS("take"))) {
    sp_int n = sp_poly_arg_int_chk(argv[0]);
    if (n < 0) sp_raise_cls("ArgumentError", FX_IS("take") ? "attempt to take negative size" : "negative array size (or size too big)");
    fx_orange_walks(r);
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    fx_orange_walk(r, NULL, a, n, sp_box_nil());
    *out = sp_box_poly_array(a);
    return 1;
  }
  /* the methods of Enumerable, and last(n), min and max with an argument
     or a block: the same call on the Array of the elements */
  int listed = fx_orange_enumerable(name) || (argc == 1 && FX_IS("last")) ||
               ((FX_IS("min") || FX_IS("max")) && (argc > 0 || blk)) ||
               /* max of a Range that leaves its end out: the last element of the walk */
               (FX_IS("max") && g->excl && g->last.tag != SP_TAG_NIL);
  if (!listed) return 0;
  if (blk && FX_IS("uniq")) return fx_prelude_enum_call(r, name, argc, argv, blk, out);
  sp_RbVal av = sp_box_poly_array(fx_orange_array(r));
  SP_GC_ROOT_RBVAL(av);
  /* to_a and entries: the table has rows for them, which find succ only
     in a class of the runtime and raise TypeError for an end of a class
     of the walker (tools/shadowed_known.txt) */
  if (argc == 0 && !blk && (FX_IS("to_a") || FX_IS("entries"))) {
    *out = av;
    return 1;
  }
  if (FX_IS("zip") && fx_zip_empty(sp_poly_length(av), argc, argv, blk, out)) return 1;
  *out = fx_send_b(av, name, argc, argv, blk);
  return 1;
}

/* Range#to_set on every builtin Range kind, with or without a block:
   endless ranges raise RangeError before iteration begins, beginless ranges
   raise TypeError, and finite ranges construct a Set via Set.new. */
static int fx_range_to_set(sp_RbVal r, const char *name, int argc, const FxBlock *blk, sp_RbVal *out) {
  if (!FX_IS("to_set") || argc != 0 || r.tag != SP_TAG_OBJ || !r.v.p) return 0;
  if (r.cls_id == SP_BUILTIN_RANGE) {
    const sp_Range *g = (const sp_Range *)r.v.p;
    if (g->noend) sp_raise_cls("RangeError", "cannot convert endless range to a set");
    if (g->nobeg) sp_raise_cls("TypeError", "can't iterate from NilClass");
  } else if (r.cls_id == SP_BUILTIN_FLOAT_RANGE) {
    const sp_FloatRange *g = (const sp_FloatRange *)r.v.p;
    if (g->omitted & SP_FRANGE_NO_END) sp_raise_cls("RangeError", "cannot convert endless range to a set");
    if (g->omitted & SP_FRANGE_NO_BEGIN) sp_raise_cls("TypeError", "can't iterate from NilClass");
    sp_raise_cls("TypeError", "can't iterate from Float");
  } else if (r.cls_id == SP_BUILTIN_STR_RANGE) {
    sp_StrRange g = sp_srange_value(r.v.p);
    if (!g.last) sp_raise_cls("RangeError", "cannot convert endless range to a set");
    if (!g.first) sp_raise_cls("TypeError", "can't iterate from NilClass");
  } else if (r.cls_id == SP_BUILTIN_OBJ_RANGE) {
    const sp_ObjRange *g = (const sp_ObjRange *)r.v.p;
    if (g->last.tag == SP_TAG_NIL) sp_raise_cls("RangeError", "cannot convert endless range to a set");
    if (g->first.tag == SP_TAG_NIL) sp_raise_cls("TypeError", "can't iterate from NilClass");
    fx_orange_walks(r);
  } else {
    return 0;
  }
  SP_GC_ROOT_RBVAL(r);
  sp_RbVal set;
  if (!fx_const_scoped(L.object, sp_sym_intern("Set"), &set)) return 0;
  *out = fx_send_b(set, "new", 1, &r, blk);
  return 1;
}

static int fx_str_upto_cb(const char *s, void *arg) {
  const FxBlock *blk = (const FxBlock *)arg;
  sp_RbVal v = sp_box_str_new(s);
  SP_GC_ROOT_RBVAL(v);
  fx_y1(blk, v);
  return L.ctl != FX_CTL_NONE;
}

/* String#upto(other, exclusive = false): yields strings via sp_str_upto_each,
   or returns an Enumerator when called without a block. */
static int fx_str_upto(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  if (!fx_is_string(r) || !FX_IS("upto")) return 0;
  if (argc < 1 || argc > 2) fx_arity_error(argc, 1, 1, 0);
  SP_GC_ROOT_RBVAL(r);
  if (!blk) {
    sp_RbVal ea[3] = { sp_box_sym(sp_sym_intern("upto")), argv[0], argc == 2 ? argv[1] : sp_box_bool(0) };
    *out = fx_to_enum(r, argc + 1, ea);
    return 1;
  }
  const char *s = sp_poly_recv_s(r, name);
  SP_GC_ROOT_STR(s);
  const char *e = sp_poly_arg_str_chk(argv[0]);
  SP_GC_ROOT_STR(e);
  sp_int excl = argc == 2 && sp_poly_truthy(argv[1]);
  sp_str_upto_each(s, e, excl, fx_str_upto_cb, (void *)blk);
  FX_STOP();
  *out = r;
  return 1;
}

/* The builtin methods that take a block, and inject with a Symbol. */
static int fx_iter(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  const int range = r.tag == SP_TAG_OBJ && sp_poly_is_range_kind(r.cls_id);
  if (range && (fx_range_to_set(r, name, argc, blk, out) || fx_orange_core(r, name, argc, argv, blk, out))) return 1;
  if (fx_str_upto(r, name, argc, argv, blk, out)) return 1;
  if (r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_ENUMERATOR) {
    /* each { } and with_index { } of an Enumerator of to_enum or slice_* run in caller context */
    if (blk && argc == 0 && FX_IS("each") &&
        (fx_toenum_each(r, blk, out) || fx_slice_each(r, blk, out) || fx_reenum_each(r, blk, out)))
      return 1;
    if (blk && ((argc == 0 && FX_IS("each_with_index")) ||
                (FX_IS("with_index") && (argc == 0 || (argc == 1 && argv[0].tag == SP_TAG_INT)))) &&
        fx_toenum_with_index(r, argc == 1 ? argv[0].v.i : 0, blk, out))
      return 1;
    if (!blk && fx_toenum_chain(r, name, argc, argv, out)) return 1;
    if (blk && argc == 1 && (FX_IS("with_object") || FX_IS("each_with_object")) && fx_toenum_with_object(r, argv[0], blk, out)) return 1;
    if (!blk && argc == 0 && FX_IS("size") && fx_toenum_size(r, out)) return 1;
  }
  /* then with no block: an Enumerator over the receiver, #<Enumerator: 1:then> */
  if (!blk && argc == 0 && (FX_IS("then") || FX_IS("yield_self"))) {
    SP_GC_ROOT_RBVAL(r);
    sp_PolyArray *one = sp_PolyArray_new();
    SP_GC_ROOT(one);
    sp_PolyArray_push(one, r);
    /* CRuby names yield_self by its alias then */
    const char *m = sp_sprintf("then");
    SP_GC_ROOT_STR(m);
    sp_Enumerator *e = sp_Enumerator_new_from_items(one);
    sp_gc_wb(e);
    e->source = r;
    e->has_src = TRUE;
    e->meth = m;
    *out = sp_box_obj(e, SP_BUILTIN_ENUMERATOR);
    return 1;
  }
  if (!blk)
    return fx_inject_sym(r, name, argc, argv, out) || fx_num_step(r, name, argc, argv, out) ||
           fx_seq_collector(r, name, argc, argv, out) || fx_int_iter(r, name, argc, argv, NULL, out) ||
           (range && (fx_range_step(r, name, argc, argv, NULL, out) || fx_range_find_index(r, name, argc, argv, out) ||
                      fx_range_via_array(r, name, argc, argv, NULL, out))) || fx_seq_pattern(r, name, argc, argv, out);
  if (range && (fx_range_step(r, name, argc, argv, blk, out) || fx_range_via_array(r, name, argc, argv, blk, out))) return 1;
  if (argc == 0 && FX_IS("tap")) {
    fx_y1(blk, r);
    FX_STOP();
    *out = r;
    return 1;
  }
  if (argc == 0 && (FX_IS("then") || FX_IS("yield_self"))) {
    *out = fx_y1(blk, r);
    return 1;
  }
  if (r.tag == SP_TAG_CLASS) {
    FxClass *k = fx_class_value(r);
    if (k && !strcmp(k->name, "Proc") && FX_IS("new") && argc == 0) {
      *out = fx_block_proc(blk);
      return 1;
    }
    if (k && !strcmp(k->name, "Array") && FX_IS("new") && argc == 1 && argv[0].tag == SP_TAG_INT) {
      if (argv[0].v.i < 0) sp_raise_cls("ArgumentError", "negative array size");
      sp_PolyArray *a = sp_PolyArray_new();
      SP_GC_ROOT(a);
      for (sp_int i = 0; i < argv[0].v.i; i++) {
        sp_RbVal y = fx_y1(blk, sp_box_int(i));
        FX_STOP();
        sp_PolyArray_push(a, y);
      }
      *out = sp_box_poly_array(a);
      return 1;
    }
    return 0;
  }
  return fx_seq_iter(r, name, argc, argv, blk, out) || fx_int_iter(r, name, argc, argv, blk, out) ||
         fx_str_iter(r, name, argc, blk, out);
}

/* ---- Proc ---- */

static int fx_params_arity(const pm_parameters_node_t *ps, int lambda);

static int fx_proc_arity(const FxBlock *b) {
  if (b->cfn == fx_method_value_step) return fx_method_value_arity((const FxMethodValue *)b->ctx);
  if (b->cfn == fx_hash_proc_step) return 1;
  if (b->cfn == fx_native_block_step) return (int)sp_proc_arity((sp_Proc *)b->ctx);
  if (b->cfn == fx_curry_step || b->cfn == fx_compose_step) return -1;
  if (!b->node) return -2;   /* &:sym, as CRuby answers for a lambda from a Symbol */
  const pm_constant_id_list_t *locals;
  const pm_node_t *params, *body;
  fx_block_parts(b->node, &locals, &params, &body);
  if (!params) return 0;
  if (PM_NODE_TYPE_P(params, PM_IT_PARAMETERS_NODE)) return 1;
  if (PM_NODE_TYPE_P(params, PM_NUMBERED_PARAMETERS_NODE)) return ((const pm_numbered_parameters_node_t *)params)->maximum;
  return fx_params_arity(((const pm_block_parameters_node_t *)params)->parameters, b->lambda);
}

/* The arity of a parameter list, of a lambda or a method when lambda is 1.
   CRuby: min counts the required parameters, plus 1 for any required
   keyword. A lambda with an optional part, or a proc with *rest, answers
   -(min + 1). */
static int fx_params_arity(const pm_parameters_node_t *ps, int lambda) {
  if (!ps) return 0;
  int req = (int)(ps->requireds.size + ps->posts.size);
  int rest = ps->rest && PM_NODE_TYPE_P(ps->rest, PM_REST_PARAMETER_NODE);
  int reqkw = 0, optkw = ps->keyword_rest && !PM_NODE_TYPE_P(ps->keyword_rest, PM_NO_KEYWORDS_PARAMETER_NODE);
  for (size_t i = 0; i < ps->keywords.size; i++) {
    if (PM_NODE_TYPE_P(ps->keywords.nodes[i], PM_REQUIRED_KEYWORD_PARAMETER_NODE)) reqkw = 1;
    else optkw = 1;
  }
  int min = req + reqkw;
  int opt = lambda ? rest || ps->optionals.size || (!reqkw && optkw) : rest;
  return opt ? -(min + 1) : min;
}

/* A curried Proc: the arguments so far, and the Proc that runs when their
   count reaches the arity (Proc#curry) */
typedef struct {
  sp_RbVal fn;
  sp_PolyArray *args;
  sp_int arity;
} FxCurry;

static void fx_curry_scan(void *p) {
  FxCurry *c = (FxCurry *)p;
  sp_mark_rbval(c->fn);
  if (c->args) sp_gc_mark(c->args);
}

static sp_RbVal fx_curry_proc(sp_RbVal fn, sp_PolyArray *args, sp_int arity, int lambda) {
  SP_GC_ROOT_RBVAL(fn);
  SP_GC_ROOT(args);
  FxCurry *c = (FxCurry *)sp_gc_alloc(sizeof *c, NULL, fx_curry_scan);
  SP_GC_ROOT(c);   /* the Proc's allocation collects */
  c->fn = fn;
  c->args = args;
  c->arity = arity;
  FxBlock cb = { .cfn = fx_curry_step, .ctx = c, .lambda = lambda };
  return fx_block_proc(&cb);
}

static sp_RbVal fx_curry_step(void *ctx, int argc, sp_RbVal *argv) {
  L.kwhash = L.kwnone = NULL;   /* (keywords are a last positional Hash here) */
  fx_flagged_kw = NULL;
  FxCurry *c = (FxCurry *)ctx;
  SP_GC_ROOT(c);
  sp_PolyArray *a = sp_PolyArray_dup(c->args);
  SP_GC_ROOT(a);
  for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
  if (a->len >= c->arity) return fx_send(c->fn, "call", (int)a->len, a->data);
  return fx_curry_proc(c->fn, a, c->arity, fx_is_proc(c->fn) && ((FxProc *)c->fn.v.p)->b.lambda);
}

/* f >> g and f << g: the two Procs (or Methods) in a row */
typedef struct {
  sp_RbVal first, second;
} FxCompose;

static void fx_compose_scan(void *p) {
  FxCompose *c = (FxCompose *)p;
  sp_mark_rbval(c->first);
  sp_mark_rbval(c->second);
}

static sp_RbVal fx_compose_step(void *ctx, int argc, sp_RbVal *argv) {
  FxCompose *c = (FxCompose *)ctx;
  SP_GC_ROOT(c);
  fx_flagged_kw = L.kwnone = NULL;
  sp_RbVal v = fx_send(c->first, "call", argc, argv);
  SP_GC_ROOT_RBVAL(v);
  return fx_send(c->second, "call", 1, &v);
}

/* r >> g or r << g, for a Proc or a Method r: a lambda when r is one */
static sp_RbVal fx_compose(sp_RbVal r, const char *name, sp_RbVal g, int lambda) {
  SP_GC_ROOT_RBVAL(r);
  SP_GC_ROOT_RBVAL(g);
  if (!fx_is_rt_proc(g) && !fx_is_method_value(g) && !sp_poly_truthy(fx_respond_to(g, sp_box_sym(sp_sym_intern("call")), sp_box_bool(1))))
    sp_raise_cls("TypeError", "callable object is expected");
  FxCompose *c = (FxCompose *)sp_gc_alloc(sizeof *c, NULL, fx_compose_scan);
  SP_GC_ROOT(c);   /* the Proc's allocation collects */
  int fwd = name[0] == '>';
  c->first = fwd ? r : g;
  c->second = fwd ? g : r;
  FxBlock cb = { .cfn = fx_compose_step, .ctx = c, .lambda = lambda };
  return fx_block_proc(&cb);
}

/* Proc#curry and curry(n): a lambda takes n only as its arity; the arity
   of a Proc with optional arguments is its required count */
static sp_RbVal fx_curry(sp_RbVal r, int argc, sp_RbVal *argv) {
  FxProc *p = (FxProc *)r.v.p;
  sp_int ar = fx_proc_arity(&p->b), req = ar < 0 ? -ar - 1 : ar, n = req;
  if (argc == 1) {
    n = sp_poly_arg_int_chk(argv[0]);
    if (p->b.lambda && (ar >= 0 ? n != ar : n < req))
      sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %lld, expected %lld%s)", (long long)n,
                                               (long long)req, ar >= 0 ? "" : "+"));
  }
  return fx_curry_proc(r, sp_PolyArray_new(), n, p->b.lambda);
}

/* The lines of the source that holds the node n, each with its newline:
   the file, or the String of the eval. */
static sp_RbVal fx_script_lines(const pm_node_t *n) {
  const FxSource *s = fx_source_of(n);
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  for (const uint8_t *p = s->start; p < s->end;) {
    const uint8_t *nl = memchr(p, '\n', (size_t)(s->end - p));
    const uint8_t *q = nl ? nl + 1 : s->end;
    sp_PolyArray_push(a, fx_new_string(p, (size_t)(q - p)));
    p = q;
  }
  return sp_box_poly_array(a);
}

static int fx_proc_frozen(sp_RbVal r) { return r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_PROC && r.v.p && ((FxProc *)r.v.p)->p.frozen; }

static int fx_proc_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                        sp_RbVal *out) {
  FxProc *p = (FxProc *)r.v.p;
  if (FX_IS("call") || FX_IS("()") || FX_IS("yield") || FX_IS("[]") || FX_IS("===")) {
    SP_GC_ROOT_RBVAL(r);
    *out = fx_yield_xb(&p->b, argc, argv, blk);
    return 1;
  }
  if (FX_IS("curry") && argc <= 1) { *out = fx_curry(r, argc, argv); return 1; }
  if (FX_IS("ruby2_keywords") && argc == 0) {
    FxProc *p = (FxProc *)r.v.p;
    if (sp_poly_truthy(fx_send(r, "frozen?", 0, NULL)))
      sp_raise_cls("FrozenError", sp_sprintf("can't modify frozen Proc: %s", sp_poly_inspect(r)));
    if (p->b.node && fx_r2k_block(p->b.node)) {
      fx_side(p->b.node)->r2k = 1;
      fx_r2k_used = 1;
    } else if (fx_gvar_get("$VERBOSE").tag != SP_TAG_NIL) {
      sp_RbVal msg = sp_box_str_new(sp_sprintf("warning: Skipping set of ruby2_keywords flag for proc (%s)\n", p->b.node
        ? "proc accepts keywords or post arguments or proc does not accept argument splat" : "proc not defined in Ruby"));
      SP_GC_ROOT_RBVAL(msg);
      fx_send(fx_gvar_get("$stderr"), "write", 1, &msg);
    }
    *out = r;
    return 1;
  }
  if ((FX_IS(">>") || FX_IS("<<")) && argc == 1) { *out = fx_compose(r, name, argv[0], p->b.lambda); return 1; }
  if (argc == 0 && FX_IS("to_proc")) { *out = r; return 1; }
  /* dup and clone: a Proc of its own with the same block */
  if (argc == 0 && (FX_IS("dup") || FX_IS("clone"))) {
    SP_GC_ROOT_RBVAL(r);
    FxProc *q = (FxProc *)sp_gc_alloc(sizeof *q, NULL, fx_proc_scan);
    *q = *(FxProc *)r.v.p;
    q->p.cap = q;
    if (FX_IS("dup")) q->p.frozen = 0;
    q->p.origin = sp_proc_root(&((FxProc *)r.v.p)->p);
    q->b.proc = q;
    *out = sp_box_obj(q, SP_BUILTIN_PROC);
    return 1;
  }
  if (argc == 0 && FX_IS("lambda?")) { *out = sp_box_bool(p->b.lambda); return 1; }
  /* inspect and to_s of a Proc of a block: the file and the line, as
     CRuby writes them; any other Proc has the text of the runtime */
  if (argc == 0 && (FX_IS("inspect") || FX_IS("to_s")) && p->b.node && !p->b.cfn) {
    *out = sp_box_str_new(sp_sprintf("#<Proc:0x%016llx %s:%d%s>", (unsigned long long)(uintptr_t)p,
                                     fx_source_of(p->b.node)->path, fx_line(p->b.node),
                                     p->b.lambda ? " (lambda)" : ""));
    return 1;
  }
  if (argc == 0 && FX_IS("__fx_script_lines__")) {
    *out = p->b.node && !p->b.cfn ? fx_script_lines(p->b.node) : sp_box_nil();
    return 1;
  }
  /* source_location: the file and the line of the block, or nil for a
     Proc with no block in the program (a Symbol, a method of the runtime) */
  if (argc == 0 && FX_IS("source_location")) {
    if (!p->b.node || p->b.cfn) { *out = sp_box_nil(); return 1; }
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    sp_PolyArray_push(a, sp_box_str_new(sp_str_dup_external(fx_source_of(p->b.node)->path)));
    sp_PolyArray_push(a, sp_box_int(fx_line(p->b.node)));
    *out = sp_box_poly_array(a);
    return 1;
  }
  /* binding: the scope where the block was written */
  if (argc == 0 && FX_IS("binding")) {
    if (!p->b.node || p->b.cfn || !p->b.home) sp_raise_cls("ArgumentError", "Can't create Binding from C level Proc");
    SP_GC_ROOT_RBVAL(r);
    *out = fx_binding_new(p->b.home, p->b.re_home, fx_source_of(p->b.node)->path, fx_line(p->b.node));
    return 1;
  }
  if (argc == 0 && FX_IS("arity")) { *out = sp_box_int(fx_proc_arity(&p->b)); return 1; }
  /* parameters(lambda: bool): a proc lists a required parameter as :opt,
     unless lambda: true asks for the list of a lambda */
  if (FX_IS("parameters") && (argc == 0 || (argc == 1 && fx_is_hash(argv[0]) && argv[0].v.p == L.kwhash))) {
    int as_lambda = p->b.lambda;
    if (argc == 1) {
      sp_RbVal v = sp_PolyPolyHash_get(sp_poly_as_poly_poly_hash(argv[0]), sp_box_sym(sp_sym_intern("lambda")));
      if (v.tag != SP_TAG_NIL) as_lambda = sp_poly_truthy(v);
    }
    *out = fx_proc_params(&p->b, as_lambda);
    return 1;
  }
  return 0;
}

/* ---- Method ---- */

static int fx_is_method_value(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_METHOD && v.v.p;
}

static const char *fx_method_value_inspect(const FxMethodValue *mv);

static void fx_method_value_scan(void *p) {
  FxMethodValue *mv = (FxMethodValue *)p;
  sp_mark_rbval(mv->recv);
  if (mv->proc) sp_gc_mark(mv->proc);
}

/* obj.method(:name), and public_method when public_only is 1: answers 0
   when r has no such method. A method of the program comes first, as a
   call finds it; a builtin method of the name is the other case. */
static int fx_method_value_new(sp_RbVal r, sp_RbVal name, int public_only, sp_RbVal *out) {
  const char *mn = fx_name_arg(name);
  sp_sym s = sp_sym_intern(mn);
  const FxMethod *m = r.tag == SP_TAG_CLASS ? fx_find_smethod(fx_class_value(r), s) : NULL;
  /* (an instance of a program's subclass of a builtin class: its methods come first) */
  if (!m && (fx_is_fx_object(r) || fx_is_kernel_object(r) || r.tag == SP_TAG_CLASS || fx_reopened_builtins ||
             fx_is_exc(r) || fx_lookup_class(r)->cls_id >= FX_CLS_BASE)) {
    m = fx_find_method(fx_lookup_class(r), s);
    /* a top-level def does not hide a builtin method of the value */
    if (m && m->owner == L.object && !fx_is_fx_object(r) && fx_builtin_responds(r, mn)) m = NULL;
    if (m && fx_builtin_shadows(r, m, mn)) m = NULL;
  }
  if (m && public_only && m->vis != FX_VIS_PUBLIC) return 0;
  if (!m && !sp_poly_truthy(fx_respond_to_as(r, name, sp_box_bool(!public_only), 0))) return 0;
  *out = fx_method_value_make(r, m, s, NULL, 0);
  if (m) {
    /* the entry that has m now: a prepend after this does not move the
       super of the Method */
    const FxClass *rk = r.tag == SP_TAG_CLASS ? fx_class_value(r) : NULL;
    const FxEntry *e = (rk ? fx_meta_of((FxClass *)rk) : fx_lookup_class(r))->chain;
    while (e && (e->bare || fx_table_get(fx_entry_table(e), s) != m)) e = fx_entry_up(e);
    ((FxMethodValue *)out->v.p)->at = e;
  }
  /* a class method: the one that the class of r keeps, not an instance method of Class */
  if (m && (m->single || (m->home && m->home_single)) && r.tag == SP_TAG_CLASS && m == fx_find_smethod(fx_class_value(r), s)) ((FxMethodValue *)out->v.p)->sing = 1;
  return 1;
}

static const FxClass *fx_method_value_owner(const FxMethodValue *mv);

/* Whether CRuby has an initialize of k or of a superclass that the lookup does not know. */
static int fx_init_below(const FxClass *k) {
  static const char *const names[] = { "Random", "ClosedQueueError", "Process::Tms", NULL };
  for (; k; k = k->super)
    for (int i = 0; names[i]; i++)
      if (!strcmp(k->name, names[i])) return 1;
  return 0;
}

/* A Method of recv, or an UnboundMethod of the class or module k. */
static sp_RbVal fx_method_value_make(sp_RbVal recv, const FxMethod *m, sp_sym name, const FxClass *k, int unbound) {
  SP_GC_ROOT_RBVAL(recv);
  FxMethodValue *mv = (FxMethodValue *)sp_gc_alloc(sizeof *mv, NULL, fx_method_value_scan);
  mv->bm.self = recv.v.p;
  mv->bm.name = sp_sym_to_s(name);
  mv->bm.unbound = unbound;
  mv->bm.definition = m ? &m->defn : NULL;
  mv->recv = recv;
  mv->m = m;
  mv->at = NULL;
  mv->name = name;
  mv->klass = k;
  mv->sing = 0;
  mv->waiter_pid = 0;
  mv->own_init = !m && !strcmp(mv->bm.name, "initialize") && fx_init_below(unbound ? k : fx_class_of(recv));
  mv->bowner = NULL;
  /* a builtin method keeps the owner that it had when the value was made:
     a module that the class includes later does not take it over */
  if (!m) mv->bowner = fx_method_value_owner(mv);
  return sp_box_obj(mv, SP_BUILTIN_METHOD);
}

/* The singleton class of an object (fx_singleton_of), not of a class */
static int fx_object_singleton(const FxClass *k) { return k && k->singleton && !k->attached; }

/* The first builtin class or module in start's ancestor chain that owns name. */
static const FxClass *fx_builtin_method_owner(const FxClass *start, sp_sym name, int is_meta) {
  const char *mn = sp_sym_to_s(name);
  const FxEntry *e = is_meta ? start->chain : fx_anc_first(start);
  for (; e && (!is_meta || fx_entry_meta(e)); e = is_meta ? fx_entry_up(e) : fx_anc_next(e)) {
    if (e->bare) continue;
    if ((e->mod->cls_id < 0 || (e->mod->native && fx_rs_has_row(e->mod->name))) &&
        (fx_rs_own_of(e->mod->name, mn) || fx_rs_own_private_of(e->mod->name, mn)))
      return e->mod;
    if (e->mod->is_module && e->mod->cls_id < 0 && !strcmp(e->mod->name, "Kernel") &&
        fx_kernel_private(mn) && !fx_basic_private(mn))
      return e->mod;
    if (e->mod->cls_id < 0 && !strcmp(e->mod->name, "BasicObject") && fx_basic_private(mn))
      return e->mod;
  }
  return NULL;
}

/* The class or module that owns the method: of the program, else the one
   that gave an UnboundMethod, else the class of the receiver. */
static const FxClass *fx_method_value_owner(const FxMethodValue *mv) {
  if (mv->bowner) return mv->bowner;
  if (mv->m) {
    /* a class method of a class: the singleton class of the class */
    const FxClass *k = mv->m->single ? fx_meta_of(mv->m->owner) : mv->m->owner;
    /* a singleton method of an object, which a clone has through the super
       of its singleton class: the singleton class of the receiver, or the
       one that gave the UnboundMethod, as the copy of CRuby */
    if (!fx_object_singleton(k)) return k;
    const FxClass *own = mv->bm.unbound ? mv->klass : fx_singleton_of(mv->recv, 0);
    return fx_object_singleton(own) ? own : k;
  }
  if (mv->klass) {
    /* a builtin method through the singleton class of an object: the class
       of the object, then the first builtin ancestor owning the method */
    const FxClass *k = mv->klass;
    while (fx_object_singleton(k)) k = k->super;
    const FxClass *own = fx_builtin_method_owner(k, mv->name, 0);
    return own ? own : k;
  }
  /* a private method of Kernel (puts, format, require) that the class of
     the receiver does not replace */
  const char *mn = sp_sym_to_s(mv->name);
  /* a builtin method: the first ancestor that has it in CRuby, a builtin
     class with the method of its own or a builtin module (Comparable for
     clamp, Kernel for frozen?). A class value has the entries of its singleton class. */
  const FxClass *rk = mv->recv.tag == SP_TAG_CLASS ? fx_class_value(mv->recv) : NULL;
  /* a singleton method of a builtin class (Array.try_convert, File.join): the singleton class of the nearest
     builtin class of the receiver whose table has the method */
  if (rk) {
    const FxClass *b = rk;
    while (b && b->cls_id >= FX_CLS_BASE) b = b->super;
    const char *so = b ? fx_rs_sing_owner_name(b->name, mn) : NULL;
    if (so) { const FxClass *sc = fx_builtin(so); if (sc) return fx_meta_of((FxClass *)sc); }
    /* Module has these of its own, ahead of those of Kernel */
    static const char *const module[] = { "<=>", "==", "===", "freeze", "inspect", "to_s", NULL };
    for (int i = 0; module[i]; i++)
      if (!strcmp(mn, module[i])) return fx_builtin("Module");
  }
  const FxClass *start = rk ? (rk->cls_id >= FX_CLS_BASE ? fx_meta_of((FxClass *)rk) : NULL) : fx_lookup_class(mv->recv);
  if (start) {
    const FxClass *own = fx_builtin_method_owner(start, mv->name, rk != NULL);
    if (own) return own;
  }
  if (fx_kernel_private(mn) && !fx_basic_private(mn) && (fx_is_fx_object(mv->recv) || fx_rs_lacks(mv->recv, mn)))
    return fx_builtin("Kernel");
  /* a class or module receiver takes an instance method of Class or Module through its ancestors: Kernel.send is
     Kernel's */
  if (rk) {
    const FxClass *io = fx_builtin(fx_rs_owner(rk->is_module ? "Module" : "Class", mn));
    if (io) return io;
  }
  return fx_class_of(mv->recv);
}

/* super_method: the method that a super from this one reaches, or nil. A
   method of the program comes first, then a builtin one of a class after
   the owner. */
static sp_RbVal fx_method_value_super(const FxMethodValue *mv) {
  const FxClass *owner = fx_method_value_owner(mv);
  const FxClass *rk = !mv->bm.unbound && mv->recv.tag == SP_TAG_CLASS ? fx_class_value(mv->recv) : NULL;
  const FxClass *c = mv->bm.unbound ? (mv->klass ? mv->klass : owner) : rk ? fx_meta_of((FxClass *)rk) : fx_lookup_class(mv->recv);
  const FxEntry *found = NULL;
  const FxMethod *s = mv->m ? fx_find_super(c, mv->m, mv->at, fx_methods_gen, &found) : NULL;
  if (s) {
    sp_RbVal v = fx_method_value_make(mv->recv, s, mv->name, mv->bm.unbound ? c : NULL, mv->bm.unbound);
    ((FxMethodValue *)v.v.p)->at = found;
    return v;
  }
  if (rk) {
    /* the builtin method that the class has under those of the program */
    const char *mn = sp_sym_to_s(mv->name);
    if (mv->m) return fx_rs_responds(mv->recv, mn) ? fx_method_value_make(mv->recv, NULL, mv->name, NULL, 0) : sp_box_nil();
    if (fx_object_method_name(mn) || fx_kernel_private(mn)) fx_gap(sp_sprintf("super_method of the builtin %s of a class", mn));
    return sp_box_nil();
  }
  const FxEntry *e = fx_anc_first(c);
  while (e && e->mod != owner) e = fx_anc_next(e);
  for (e = e ? fx_anc_next(e) : NULL; e; e = fx_anc_next(e)) {
    const FxMethod *u = fx_table_get(fx_entry_table(e), mv->name);
    if (u) return sp_box_nil();
    const FxClass *b = e->mod->cls_id < 0 || e->mod == L.object ? fx_builtin_method_owner(e->mod, mv->name, 0) : NULL;
    if (!b) continue;
    sp_RbVal v = fx_method_value_make(mv->recv, NULL, mv->name, b, mv->bm.unbound);
    ((FxMethodValue *)v.v.p)->bowner = b;
    return v;
  }
  return sp_box_nil();
}

/* Whether v can be the receiver of a method of k (UnboundMethod#bind):
   any value for Kernel, Object and BasicObject, else an instance of k. */
static int fx_method_value_bindable(sp_RbVal v, const FxClass *k) {
  if (k == L.object || k->is_module || !strcmp(k->name, "Kernel") || !strcmp(k->name, "BasicObject")) return 1;
  /* the singleton class of an object: the object alone, and no clone of
     it, whose singleton class has k as its super */
  if (fx_object_singleton(k)) return fx_singleton_of(v, 0) == k;
  return fx_is_a(v, k);
}

/* The class method of k (def self.name) takes k and the classes below it */
static int fx_method_value_bindable_class(sp_RbVal v, const FxClass *k) {
  if (k->singleton && k->attached) k = k->attached;
  if (v.tag != SP_TAG_CLASS || !fx_class_value(v)) return 0;
  /* a module method takes the module alone: an include gives no class method */
  return k->is_module ? fx_class_value(v) == k : fx_class_inherits(fx_class_value(v), k);
}

/* Whether the class k is Object, Kernel or BasicObject, which share the methods of every object. */
static int fx_object_root(const FxClass *k) {
  /* (a class of the program owns the builtin method that a singleton class of its object gave a Method: Object's) */
  return !strcmp(k->name, "Object") || !strcmp(k->name, "Kernel") || !strcmp(k->name, "BasicObject") ||
         (!k->is_module && k->cls_id >= FX_CLS_BASE);
}

/* Whether the value v answers the conversion name (to_ary, to_hash) as a public method, by the respond_to? of the
   program where it has one, which gets the name alone (rb_respond_to). */
static int fx_responds_to_conv(sp_RbVal v, const char *name) {
  FxMethod *rt = fx_find_hook(v, "respond_to?");
  if (rt) {
    SP_GC_SAVE();
    SP_GC_ROOT_RBVAL(v);
    sp_RbVal arg = sp_box_sym(sp_sym_intern(name));
    return sp_poly_truthy(fx_invoke(rt, v, 1, &arg)) && L.ctl == FX_CTL_NONE;
  }
  return sp_poly_truthy(fx_respond_to(v, sp_box_sym(sp_sym_intern(name)), sp_box_bool(0)));
}

/* Hash#eql? as the runtime compares two Hashes: the same key mode and size, and each key of a in b with a value
   eql? to it (sp_poly_hash_eq_cross, which keeps the keys and values live across a hash or eql? of the program). */
static int fx_hash_eql_core(sp_RbVal a, sp_RbVal b) {
  return fx_hash_eql(a, b);
}

/* Array#eql?: the same length, and each element eql? to the one at its index, the same object first (sp_poly_rb_eql).
   An eql? of the program may change either Array: the lengths are read again at each index, and the two elements
   are rooted across the call. */
static int fx_array_eql_core(sp_RbVal a, sp_RbVal b) {
  sp_PolyArray *x = (sp_PolyArray *)a.v.p, *y = (sp_PolyArray *)b.v.p;
  if (x == y) return 1;
  if (x->len != y->len) return 0;
  sp_RbVal v = sp_box_nil(), w = sp_box_nil();
  SP_GC_ROOT_RBVAL(a);
  SP_GC_ROOT_RBVAL(b);
  SP_GC_ROOT_RBVAL(v);
  SP_GC_ROOT_RBVAL(w);
  for (sp_int i = 0; i < x->len; i++) {
    if (i >= y->len) return 0;
    v = x->data[i];
    w = y->data[i];
    if (!sp_poly_rb_eql(v, w)) return 0;
  }
  return x->len == y->len;
}

/* Whether the class k is the builtin module Enumerable. */
static int fx_mv_enum_owner(const FxClass *k) {
  return k->is_module && k->cls_id < FX_CLS_BASE && !strcmp(k->name, "Enumerable");
}

/* Whether the class of the value v, a class of the program, defines each: a Method of Enumerable runs over it. */
static int fx_mv_each_defined(sp_RbVal v) {
  const FxClass *k = v.tag == SP_TAG_CLASS ? NULL : fx_lookup_class(v);
  return k && k->cls_id >= FX_CLS_BASE && fx_find_method(k, sp_sym_intern("each")) != NULL;
}

/* Whether the <=> of a, of the program, finds a and b equal. */
static sp_bool fx_comparable_eq_body(sp_RbVal a, sp_RbVal b) {
  SP_GC_SAVE();
  sp_RbVal c = fx_send(a, "<=>", 1, &b);
  SP_GC_ROOT_RBVAL(c);
  /* rb_cmpint: nil is false, an Integer is compared with 0, anything else is asked > 0 and < 0 */
  sp_RbVal zero = sp_box_int(0);
  return c.tag == SP_TAG_INT ? c.v.i == 0
       : c.tag == SP_TAG_NIL ? 0
       : !sp_poly_truthy(fx_send(c, ">", 1, &zero)) && !sp_poly_truthy(fx_send(c, "<", 1, &zero));
}

/* Comparable#==: the same object, else the <=> of the receiver answering 0.
   A <=> that asks == of the same pair again (its super, Object#<=>, does)
   unwinds to the outermost == of the pair, which answers false
   (sp_cmp_eq_outer). That landing is deeper in the frame stack than here,
   and the state of the walker goes back as after a throw (fx_catch). */
static void fx_comparable_eq(sp_RbVal r, sp_RbVal arg, sp_RbVal *out) {
  if (r.tag == arg.tag && r.cls_id == arg.cls_id && r.v.i == arg.v.i) { *out = sp_box_bool(1); return; }
  const int depth = fx_fs()->depth, lockmark = fx_lock_depth(), brk_top = sp_brk_top;
  sp_bool eq = sp_cmp_eq_outer(r, arg, fx_comparable_eq_body);
  if (fx_fs()->depth != depth) {
    fx_lock_set_depth(lockmark);
    sp_brk_top = brk_top;
    fx_fs()->depth = depth;
    fx_load_path_landed(__builtin_frame_address(0));
    L.ctl = FX_CTL_NONE;
    L.kwhash = NULL;
  }
  *out = sp_box_bool(eq);
}

/* A builtin method that a Method calls on a receiver whose class defines
   the name, which a call by name would find first: the core of the
   builtin, as a super from the method of the program reaches it. Answers 0
   for a method with no such core here. */
static int fx_mv_builtin_core(const FxMethodValue *mv, const FxClass *ok, const char *mn, int argc, sp_RbVal *argv,
                                const FxBlock *blk, sp_RbVal *out) {
  sp_RbVal r = mv->recv;
  SP_GC_ROOT_RBVAL(r);
  /* the identity hash of Object */
  if (argc == 0 && !strcmp(mn, "hash") && fx_object_root(ok) && fx_is_fx_object(r) && r.v.p) {
    *out = sp_box_int(fx_identity_hash(r));
    return 1;
  }
  /* BasicObject#!= answers the opposite of the == that the receiver has */
  if (argc == 1 && !strcmp(mn, "!=")) {
    *out = sp_box_bool(!sp_poly_truthy(fx_send(r, "==", 1, argv)));
    return 1;
  }
  if (argc == 1 && !strcmp(mn, "==") && ok->is_module && !strcmp(ok->name, "Comparable")) {
    fx_comparable_eq(r, argv[0], out);
    return 1;
  }
  /* a method of Enumerable, over the each of the receiver */
  if (fx_mv_enum_owner(ok) && fx_enum_core_of(r, mn, argc, argv, blk, out, 1)) return 1;
  /* the instance of a subclass of Array or Hash: to_s and the equalities of the elements */
  if (fx_arysub_of(r) && !strcmp(ok->name, "Array")) {
    int other = argc == 1 && argv[0].tag == SP_TAG_OBJ && argv[0].v.p && sp_poly_is_array_kind(argv[0].cls_id);
    if (argc == 0 && !strcmp(mn, "to_s")) { *out = sp_box_str_new(sp_str_dup(sp_PolyArray_inspect((sp_PolyArray *)r.v.p))); return 1; }
    if (argc == 1 && !strcmp(mn, "==")) {
      /* an argument that is no Array but answers to_ary: its == with the receiver */
      if (!other && fx_responds_to_conv(argv[0], "to_ary")) { *out = sp_box_bool(sp_poly_truthy(fx_send(argv[0], "==", 1, &r))); return 1; }
      *out = sp_box_bool(other && sp_PolyArray_eq((sp_PolyArray *)r.v.p, (sp_PolyArray *)argv[0].v.p));
      return 1;
    }
    if (argc == 1 && !strcmp(mn, "eql?")) {
      *out = sp_box_bool(other && fx_array_eql_core(r, argv[0]));
      return 1;
    }
  }
  if (fx_hashsub_of(r) && !strcmp(ok->name, "Hash")) {
    int other = argc == 1 && argv[0].tag == SP_TAG_OBJ && argv[0].v.p && sp_poly_is_hash_kind(argv[0].cls_id);
    if (argc == 0 && !strcmp(mn, "to_s")) { *out = sp_box_str_new(sp_str_dup(sp_PolyPolyHash_inspect((sp_PolyPolyHash *)r.v.p))); return 1; }
    if (argc == 1 && !strcmp(mn, "==")) {
      if (!other && fx_responds_to_conv(argv[0], "to_hash")) { *out = sp_box_bool(sp_poly_truthy(fx_send(argv[0], "==", 1, &r))); return 1; }
      *out = sp_box_bool(other && sp_PolyPolyHash_eq((sp_PolyPolyHash *)r.v.p, (sp_PolyPolyHash *)argv[0].v.p));
      return 1;
    }
    if (argc == 1 && !strcmp(mn, "eql?")) {
      *out = sp_box_bool(other && fx_hash_eql_core(r, argv[0]));
      return 1;
    }
  }
  /* Object#to_s of an Array, a Hash or a String, or an instance of a class under one: its class, past a singleton
     class of the object */
  if (argc == 0 && !strcmp(mn, "to_s") && r.tag == SP_TAG_OBJ && r.v.p && ok->cls_id < FX_CLS_BASE &&
      (fx_bsub_tail(r) || r.cls_id == SP_BUILTIN_POLY_ARRAY || r.cls_id == SP_BUILTIN_POLY_POLY_HASH || r.cls_id == SP_BUILTIN_STRBUF) &&
      (!strcmp(ok->name, "Object") || !strcmp(ok->name, "Kernel") || !strcmp(ok->name, "BasicObject"))) {
    const FxClass *k = fx_lookup_class(r);
    while (fx_object_singleton(k)) k = k->super;
    *out = sp_box_str_new(sp_str_dup(sp_sprintf("#<%s:0x%016llx>", k->name, (unsigned long long)(uintptr_t)r.v.p)));
    return 1;
  }
  /* Kernel#tap */
  if (argc == 0 && !strcmp(mn, "tap") && fx_object_root(ok)) {
    if (!blk) sp_raise_cls("LocalJumpError", "no block given (yield)");
    fx_y1(blk, r);
    if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
    *out = r;
    return 1;
  }
  /* extend and define_singleton_method */
  if (fx_object_root(ok) && (!strcmp(mn, "extend") || !strcmp(mn, "define_singleton_method")) &&
      fx_singleton_core(r, mn, argc, argv, blk, out))
    return 1;
  return 0;
}

static sp_RbVal fx_method_value_call(const FxMethodValue *mv, int argc, sp_RbVal *argv, const FxBlock *blk) {
  fx_flagged_kw = NULL;   /* (as in CRuby, kept keywords do not go through a Method) */
  L.kwnone = NULL;        /* (nor does an empty `**h`) */
  if (mv->m) return fx_invoke_at(mv->m, mv->at, mv->recv, argc, argv, blk);
  const char *mn = sp_sym_to_s(mv->name);
  /* respond_to_missing? of Kernel, false for each receiver: a call by name
     would find the method of the program, or none */
  if (!strcmp(mn, "respond_to_missing?")) {
    if (argc != 2) fx_arity_error(argc, 2, 0, 0);
    return sp_box_bool(0);
  }
  /* the initialize of Struct or Data, past one of the class, as its super */
  if (!strcmp(mn, "initialize") && fx_is_fx_object(mv->recv) && fx_record_of(fx_class_of(mv->recv)) &&
      (!strcmp(fx_method_value_owner(mv)->name, "Data") || !strcmp(fx_method_value_owner(mv)->name, "Struct"))) {
    fx_record_init(mv->recv, argc, argv);
    return sp_box_nil();
  }
  /* a builtin method on a receiver whose class or singleton class defines
     the name (def y.frozen?, a clamp of the class): the builtin, not the
     method that a call by name finds */
  const FxClass *rk = mv->recv.tag == SP_TAG_CLASS ? fx_class_value(mv->recv) : NULL;
  /* a method of Enumerable on a receiver whose class defines each (with no Enumerable among its ancestors, or under
     Array, whose builtin reads the storage): over that each */
  if (!rk && fx_mv_each_defined(mv->recv) && fx_mv_enum_owner(fx_method_value_owner(mv))) {
    sp_RbVal out;
    if (fx_enum_core_of(mv->recv, mn, argc, argv, blk, &out, 1)) return out;
  }
  /* (nor would a call by name find one that the class undefines, or that a BasicObject does not have) */
  const int away = fx_is_fx_object(mv->recv) && (fx_object_method_name(mn) || fx_kernel_private(mn)) && fx_object_root(fx_method_value_owner(mv)) &&
                   (fx_basic_only(mv->recv, mn) || fx_undef_hides(mv->recv, mv->name));
  if (away && !strcmp(mn, "class") && argc == 0) return fx_class_box(fx_class_of(mv->recv));
  /* a function of Kernel does not read its receiver: with a block, the module function of the name */
  if (blk && fx_is_fx_object(mv->recv) && fx_kernel_private(mn) && fx_row_singleton("Kernel", mn) &&
      !strcmp(fx_method_value_owner(mv)->name, "Kernel")) {
    if (!strcmp(mn, "lambda")) sp_raise_cls("ArgumentError", "the lambda method requires a literal block");
    return fx_send_b(fx_class_box(fx_builtin("Kernel")), mn, argc, argv, fx_kernel_drops_block(mn) ? NULL : blk);
  }
  if (away || (rk ? fx_find_smethod(rk, mv->name) != NULL : fx_find_method(fx_lookup_class(mv->recv), mv->name) != NULL)) {
    sp_RbVal out;
    /* a method of Comparable or Enumerable that Object has too (==), hash,
       and to_s and the equalities of an instance of a subclass of Array
       or Hash, which the runtime reads through the method of the
       receiver: no path here leads to the builtin */
    const FxClass *ok = fx_method_value_owner(mv);
    if (fx_mv_builtin_core(mv, ok, mn, argc, argv, blk, &out)) return out;
    int direct = !(ok->is_module && fx_builtin_module_has(ok, mv->name) && fx_object_method_name(mn)) && strcmp(mn, "hash");
    if ((fx_arysub_of(mv->recv) || fx_hashsub_of(mv->recv)) &&
        (!strcmp(mn, "to_s") || !strcmp(mn, "==") || !strcmp(mn, "!=") || !strcmp(mn, "eql?")))
      direct = 0;
    /* != of an exception calls the == of the program in CRuby */
    if (fx_is_exc(mv->recv) && !strcmp(mn, "!=")) direct = 0;
    /* an object of the program: the defaults of Object first, as a super
       from its method (fx_super_call), which call no hook of the name */
    if (direct && fx_is_fx_object(mv->recv) && !blk &&
        (fx_queue_delegate(mv->recv, mn, argc, argv, blk, &out) || fx_object_core(mv->recv, mn, argc, argv, &out)))
      return out;
    if (direct && rk && fx_class_core(NULL, mv->recv, mn, argc, argv, blk, &out)) return out;
    if (direct && fx_builtin_call(mv->recv, mn, argc, argv, blk, &out)) return out;
    /* a function of Kernel does not read its receiver: the module function of the name */
    if (fx_kernel_private(mn) && !strcmp(ok->name, "Kernel") && fx_row_singleton("Kernel", mn))
      return fx_send_b(fx_class_box(fx_builtin("Kernel")), mn, argc, argv, blk);
    sp_raise_cls("NotImplementedError",
                 sp_sprintf("the builtin method '%s' of a Method on a receiver that defines '%s' is not supported", mn, mn));
  }
  return fx_send_b(mv->recv, mn, argc, argv, blk);
}

/* The C block of the Proc of a Method: a yield calls the method. */
static sp_RbVal fx_method_value_step(void *ctx, int argc, sp_RbVal *argv) {
  return fx_method_value_call((const FxMethodValue *)ctx, argc, argv, NULL);
}

/* The block for `&m`, from the Proc of the Method: a lambda. */
static const FxBlock *fx_method_value_block(sp_RbVal v) {
  FxMethodValue *mv = (FxMethodValue *)v.v.p;
  if (!mv->proc) {
    SP_GC_ROOT_RBVAL(v);
    FxBlock b = { .cfn = fx_method_value_step, .ctx = mv, .lambda = 1 };
    FxProc *p = (FxProc *)fx_block_proc(&b).v.p;
    sp_gc_wb(mv);
    mv->proc = p;
  }
  return &mv->proc->b;
}

/* CRuby's Method#arity of the class methods that are not -1 and that
   fx_arity_table, whose class rows are the fixed counts of
   builtin_arity.inc, has no row for */
static int fx_class_method_arity(const char *cls, const char *name, int *out) {
  static const struct { const char *cls, *name; int arity; } rows[] = {
    { "File", "executable_real?", 1 }, { "File", "readable_real?", 1 }, { "File", "writable_real?", 1 },
    { "Dir", "chroot", 1 }, { "Dir", "fchdir", 1 }, { "Dir", "for_fd", 1 },
    { "Dir", "glob", -2 }, { "Dir", "open", -2 },
    { "Hash", "ruby2_keywords_hash", 1 }, { "Hash", "ruby2_keywords_hash?", 1 },
    { "Time", "at", -2 },
    { "Process", "_fork", 0 }, { "Process", "argv0", 0 }, { "Process", "detach", 1 },
    { "Process", "egid=", 1 }, { "Process", "euid=", 1 }, { "Process", "fork", 0 },
    { "Process", "getpgid", 1 }, { "Process", "getpgrp", 0 }, { "Process", "gid=", 1 },
    { "Process", "groups", 0 }, { "Process", "groups=", 1 }, { "Process", "initgroups", 2 },
    { "Process", "maxgroups", 0 }, { "Process", "maxgroups=", 1 }, { "Process", "setpgid", 2 },
    { "Process", "setpgrp", 0 }, { "Process", "setsid", 0 }, { "Process", "uid=", 1 },
    { "Process", "waitall", 0 }, { "Process", "warmup", 0 },
    { "Kernel", "Float", -2 }, { "Kernel", "Integer", -2 }, { "Kernel", "Pathname", 1 },
    { "Kernel", "__callee__", 0 }, { "Kernel", "__dir__", 0 }, { "Kernel", "__method__", 0 },
    { "Kernel", "`", 1 }, { "Kernel", "at_exit", 0 }, { "Kernel", "autoload", 2 },
    { "Kernel", "fork", 0 }, { "Kernel", "iterator?", 0 }, { "Kernel", "loop", 0 },
    { "Kernel", "putc", 1 }, { "Kernel", "require", 1 }, { "Kernel", "require_relative", 1 },
    { "Kernel", "set_trace_func", 1 },
#ifdef __APPLE__
    /* CRuby has no syscall on Darwin (lib/sp_core_methods.c); elsewhere
       the arity is -1 */
    { "Kernel", "syscall", 0 },
#endif
    { "GC", "auto_compact", 0 }, { "GC", "auto_compact=", 1 }, { "GC", "latest_compact_info", 0 },
    { "GC", "measure_total_time", 0 }, { "GC", "measure_total_time=", 1 }, { "GC", "stress=", 1 },
    { "GC", "total_time", 0 }, { "GC", "verify_internal_consistency", 0 },
    { "Symbol", "all_symbols", 0 },
    { "Regexp", "timeout", 0 }, { "Regexp", "timeout=", 1 },
    { "Marshal", "load", -2 }, { "Marshal", "restore", -2 },

    { "Thread", "abort_on_exception=", 1 }, { "Thread", "exit", 0 }, { "Thread", "ignore_deadlock", 0 },
    { "Thread", "ignore_deadlock=", 1 }, { "Thread", "kill", 1 },
    { "Fiber", "[]", 1 }, { "Fiber", "[]=", 2 }, { "Fiber", "blocking", 0 },
    { "Fiber", "blocking?", 0 }, { "Fiber", "current_scheduler", 0 }, { "Fiber", "scheduler", 0 },
    { "Fiber", "set_scheduler", 1 },
    { "Encoding", "_load", 1 }, { "Encoding", "aliases", 0 }, { "Encoding", "compatible?", 2 },
    { "Encoding", "default_external", 0 }, { "Encoding", "default_external=", 1 }, { "Encoding", "default_internal", 0 },
    { "Encoding", "default_internal=", 1 }, { "Encoding", "find", 1 }, { "Encoding", "list", 0 },
    { "Encoding", "locale_charmap", 0 }, { "Encoding", "name_list", 0 },
    { "Random", "bytes", 1 }, { "Random", "new_seed", 0 }, { "Random", "seed", 0 },
    { "Random", "urandom", 1 },
    { "Class", "allocate", 0 },
    { "Module", "nesting", 0 }, { "Module", "used_modules", 0 }, { "Module", "used_refinements", 0 },
    { "Exception", "to_tty?", 0 },
  };
  for (size_t i = 0; cls && i < sizeof rows / sizeof *rows; i++)
    if (!strcmp(rows[i].cls, cls) && !strcmp(rows[i].name, name)) { *out = rows[i].arity; return 1; }
  return 0;
}

/* CRuby's Method#arity of builtin method name of class or module cls, its
   class method when side is 1 (fx_arity_table); 0 if the table has none */
static int fx_builtin_arity(const char *cls, const char *name, int side, int *out) {
  for (const FxArity *a = fx_arity_table; cls && a->cls; a++)
    if (a->side == side && !strcmp(a->cls, cls) && !strcmp(a->name, name)) { *out = a->arity; return 1; }
  return side == 1 && fx_class_method_arity(cls, name, out);
}

/* a builtin method's arity: by the owner the lookup found, then by the
   classes of the receiver up from its own; -1 where the table has none */
static int fx_method_value_builtin_arity(const FxMethodValue *mv) {
  const char *mn = sp_sym_to_s(mv->name);
  const FxClass *own = fx_method_value_owner(mv);
  int a;
  /* (the builtin respond_to_missing?, under an alias too) */
  const FxMethod *m = mv->m;
  if (!strcmp(m && m->builtin != FX_NO_SYM ? sp_sym_to_s(m->builtin) : m ? sp_sym_to_s(m->name) : mn,
              "respond_to_missing?"))
    return 2;
  if (m && m->builtin != FX_NO_SYM) mn = sp_sym_to_s(m->builtin);   /* (an alias has that of its method) */
  /* (the #pid of a Process.detach waiter takes no argument) */
  if (!strcmp(mn, "pid") && (mv->bm.unbound ? mv->waiter_pid : fx_is_waiter_thread(mv->recv))) return 0;
  /* (a class method of a builtin class: by the class and its superclasses) */
  if (!mv->bm.unbound && mv->recv.tag == SP_TAG_CLASS)
    for (const FxClass *k = fx_class_value(mv->recv); k; k = k->super)
      if (fx_builtin_arity(k->name, mn, 1, &a)) return a;
  if (own && !own->attached && !strcmp(mn, "initialize")) {
    static const struct { const char *cls; int arity; } rows[] = {
      { "BasicObject", 0 }, { "Module", 0 }, { "Thread::Mutex", 0 }, { "Thread::ConditionVariable", 0 }, { "Thread::SizedQueue", 1 } };
    for (size_t i = 0; !mv->own_init && i < sizeof rows / sizeof *rows; i++)
      if (!strcmp(own->name, rows[i].cls)) return rows[i].arity;
  }
  if (own && own->attached) return fx_builtin_arity(own->attached->name, mn, 1, &a) ? a : -1;
  if (own && fx_builtin_arity(own->name, mn, 0, &a)) return a;
  if (mv->bm.unbound) return -1;
  for (const FxClass *k = fx_class_of(mv->recv); k; k = k->super)
    if (!k->singleton && fx_builtin_arity(k->name, mn, 0, &a)) return a;
  return -1;
}

static int fx_method_value_arity(const FxMethodValue *mv) {
  const FxMethod *m = mv->m;
  if (!m || m->kind == FX_M_BUILTIN) return fx_method_value_builtin_arity(mv);
  switch (m->kind) {
  case FX_M_DEF: return fx_params_arity(m->def->parameters, 1);
  case FX_M_READER: return 0;
  case FX_M_WRITER: return 1;
  case FX_M_PROC: return fx_proc_arity(&((FxProc *)m->proc)->b);
  case FX_M_EXTM: return m->argc;
  default: return -1;
  }
}

/* what p, to_s and interpolation print: rendered when asked, since the
   receiver's inspect can raise or change, as CRuby's is run each time */
static const char *fx_method_desc_hook(void *bm) {
  return fx_method_value_inspect((const FxMethodValue *)bm);
}

/* The parameters of a def, as Method#inspect writes them. */
static void fx_params_text(sp_String *o, const pm_parameters_node_t *ps) {
  if (!ps) return;
  /* an unnamed *, ** and & together are written as (...) */
  if (!ps->requireds.size && !ps->optionals.size && !ps->posts.size && !ps->keywords.size && ps->rest &&
      PM_NODE_TYPE_P(ps->rest, PM_REST_PARAMETER_NODE) && !((const pm_rest_parameter_node_t *)ps->rest)->name &&
      ps->keyword_rest && PM_NODE_TYPE_P(ps->keyword_rest, PM_KEYWORD_REST_PARAMETER_NODE) &&
      !((const pm_keyword_rest_parameter_node_t *)ps->keyword_rest)->name && ps->block && !ps->block->name) {
    sp_String_append(o, "...");
    return;
  }
  int n = 0;
#define FX_SEP() (n++ ? sp_String_append(o, ", ") : (void)0)
  for (size_t i = 0; i < ps->requireds.size; i++) {
    const pm_node_t *p = ps->requireds.nodes[i];
    FX_SEP();
    sp_String_append(o, PM_NODE_TYPE_P(p, PM_REQUIRED_PARAMETER_NODE)
                          ? sp_sym_to_s(fx_sym(((const pm_required_parameter_node_t *)p)->name)) : "_");
  }
  for (size_t i = 0; i < ps->optionals.size; i++) {
    FX_SEP();
    sp_String_append(o, sp_sym_to_s(fx_sym(((const pm_optional_parameter_node_t *)ps->optionals.nodes[i])->name)));
    sp_String_append(o, "=...");
  }
  if (ps->rest && PM_NODE_TYPE_P(ps->rest, PM_REST_PARAMETER_NODE)) {
    pm_constant_id_t rn = ((const pm_rest_parameter_node_t *)ps->rest)->name;
    FX_SEP();
    sp_String_append(o, "*");
    if (rn) sp_String_append(o, sp_sym_to_s(fx_sym(rn)));
  }
  for (size_t i = 0; i < ps->posts.size; i++) {
    const pm_node_t *p = ps->posts.nodes[i];
    FX_SEP();
    sp_String_append(o, PM_NODE_TYPE_P(p, PM_REQUIRED_PARAMETER_NODE)
                          ? sp_sym_to_s(fx_sym(((const pm_required_parameter_node_t *)p)->name)) : "_");
  }
  for (size_t i = 0; i < ps->keywords.size; i++) {
    const pm_node_t *p = ps->keywords.nodes[i];
    int req = PM_NODE_TYPE_P(p, PM_REQUIRED_KEYWORD_PARAMETER_NODE);
    pm_constant_id_t kn = req ? ((const pm_required_keyword_parameter_node_t *)p)->name
                              : ((const pm_optional_keyword_parameter_node_t *)p)->name;
    FX_SEP();
    sp_String_append(o, sp_sym_to_s(fx_sym(kn)));
    sp_String_append(o, req ? ":" : ": ...");
  }
  const pm_node_t *kr = ps->keyword_rest;
  if (kr && PM_NODE_TYPE_P(kr, PM_FORWARDING_PARAMETER_NODE)) {
    FX_SEP();
    sp_String_append(o, "...");
  } else if (kr && PM_NODE_TYPE_P(kr, PM_KEYWORD_REST_PARAMETER_NODE)) {
    pm_constant_id_t rn = ((const pm_keyword_rest_parameter_node_t *)kr)->name;
    FX_SEP();
    sp_String_append(o, "**");
    if (rn) sp_String_append(o, sp_sym_to_s(fx_sym(rn)));
  } else if (kr && PM_NODE_TYPE_P(kr, PM_NO_KEYWORDS_PARAMETER_NODE)) {
    FX_SEP();
    sp_String_append(o, "**nil");
  }
  if (ps->block) {
    pm_constant_id_t bn = ps->block->name;
    FX_SEP();
    sp_String_append(o, "&");
    if (bn) sp_String_append(o, sp_sym_to_s(fx_sym(bn)));
  }
#undef FX_SEP
}

/* One entry of Method#parameters: [kind, name], or [kind] for a name of
   0 with no stand-in (a destructuring parameter). */
static void fx_param_push(sp_PolyArray *a, const char *kind, pm_constant_id_t name, const char *anon) {
  /* the name is interned before the allocations: anon can be a string of
     the heap (sp_sprintf) that the collector would take */
  int named = name || anon;   /* a symbol can be 0 in the table of the kernel */
  sp_sym s = name ? fx_sym(name) : anon ? sp_sym_intern(anon) : 0;
  sp_PolyArray *e = sp_PolyArray_new();
  SP_GC_ROOT(e);
  sp_PolyArray_push(e, sp_box_sym(sp_sym_intern(kind)));
  if (named) sp_PolyArray_push(e, sp_box_sym(s));
  sp_PolyArray_push(a, sp_box_poly_array(e));
}

/* Method#parameters of a parameter list, as CRuby lists them: an
   anonymous *, ** or & has the name :*, :** or :&. */
static sp_RbVal fx_params_list(const pm_parameters_node_t *ps) {
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  if (!ps) return sp_box_poly_array(a);
  for (size_t i = 0; i < ps->requireds.size; i++) {
    const pm_node_t *p = ps->requireds.nodes[i];
    fx_param_push(a, "req", PM_NODE_TYPE_P(p, PM_REQUIRED_PARAMETER_NODE)
                              ? ((const pm_required_parameter_node_t *)p)->name : 0, NULL);
  }
  for (size_t i = 0; i < ps->optionals.size; i++)
    fx_param_push(a, "opt", ((const pm_optional_parameter_node_t *)ps->optionals.nodes[i])->name, NULL);
  if (ps->rest && PM_NODE_TYPE_P(ps->rest, PM_REST_PARAMETER_NODE))
    fx_param_push(a, "rest", ((const pm_rest_parameter_node_t *)ps->rest)->name, "*");
  for (size_t i = 0; i < ps->posts.size; i++) {
    const pm_node_t *p = ps->posts.nodes[i];
    fx_param_push(a, "req", PM_NODE_TYPE_P(p, PM_REQUIRED_PARAMETER_NODE)
                              ? ((const pm_required_parameter_node_t *)p)->name : 0, NULL);
  }
  for (size_t i = 0; i < ps->keywords.size; i++) {
    const pm_node_t *p = ps->keywords.nodes[i];
    if (PM_NODE_TYPE_P(p, PM_REQUIRED_KEYWORD_PARAMETER_NODE))
      fx_param_push(a, "keyreq", ((const pm_required_keyword_parameter_node_t *)p)->name, NULL);
    else
      fx_param_push(a, "key", ((const pm_optional_keyword_parameter_node_t *)p)->name, NULL);
  }
  const pm_node_t *kr = ps->keyword_rest;
  if (kr && PM_NODE_TYPE_P(kr, PM_FORWARDING_PARAMETER_NODE)) {
    fx_param_push(a, "rest", 0, "*");
    fx_param_push(a, "keyrest", 0, "**");
    fx_param_push(a, "block", 0, "&");
  } else if (kr && PM_NODE_TYPE_P(kr, PM_KEYWORD_REST_PARAMETER_NODE)) {
    fx_param_push(a, "keyrest", ((const pm_keyword_rest_parameter_node_t *)kr)->name, "**");
  } else if (kr && PM_NODE_TYPE_P(kr, PM_NO_KEYWORDS_PARAMETER_NODE)) {
    fx_param_push(a, "nokey", 0, NULL);
  }
  if (ps->block) fx_param_push(a, "block", ps->block->name, "&");
  return sp_box_poly_array(a);
}

/* Method#parameters: of a def or of the block of define_method; a
   reader has none and a writer one; a builtin method takes a rest, as
   CRuby answers for a method of C with an arity of -1. */
/* The parameters of a block, as a method lists them (a required one is
   :req). */
static sp_RbVal fx_block_params(const FxBlock *b) {
  const pm_constant_id_list_t *locals;
  const pm_node_t *params, *body;
  if (b->cfn == fx_native_block_step) return sp_box_poly_array(sp_proc_parameters((sp_Proc *)b->ctx));
  if (!b->node) return fx_params_list(NULL);
  fx_block_parts(b->node, &locals, &params, &body);
  if (params && PM_NODE_TYPE_P(params, PM_BLOCK_PARAMETERS_NODE))
    return fx_params_list(((const pm_block_parameters_node_t *)params)->parameters);
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  if (params && PM_NODE_TYPE_P(params, PM_IT_PARAMETERS_NODE)) fx_param_push(a, "req", 0, NULL);
  if (params && PM_NODE_TYPE_P(params, PM_NUMBERED_PARAMETERS_NODE))
    for (int i = 1; i <= ((const pm_numbered_parameters_node_t *)params)->maximum; i++)
      fx_param_push(a, "req", 0, sp_sprintf("_%d", i));
  return sp_box_poly_array(a);
}

/* Proc#parameters: the parameters of the block, each required one as
   :opt unless as_lambda; [[:req], [:rest]] for a Symbol proc; those of the
   method for the proc of a Method. */
static sp_RbVal fx_proc_params(const FxBlock *b, int as_lambda) {
  if (b->cfn == fx_method_value_step) return fx_method_value_params((const FxMethodValue *)b->ctx);
  sp_PolyArray *a;
  if (b->cfn == fx_hash_proc_step) {
    a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    fx_param_push(a, as_lambda ? "req" : "opt", 0, NULL);
    return sp_box_poly_array(a);
  }
  /* a Symbol proc, as fx_yield_run tells it: sym can be the id 0 */
  if (!b->node && !b->cfn) {
    a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    fx_param_push(a, "req", 0, NULL);
    fx_param_push(a, "rest", 0, NULL);
    return sp_box_poly_array(a);
  }
  sp_RbVal v = fx_block_params(b);
  SP_GC_ROOT_RBVAL(v);
  a = sp_poly_to_poly_array(v);
  for (sp_int i = 0; !as_lambda && i < a->len; i++) {
    sp_PolyArray *e = sp_poly_to_poly_array(a->data[i]);
    if (e->data[0].v.i == (sp_int)sp_sym_intern("req")) e->data[0] = sp_box_sym(sp_sym_intern("opt"));
  }
  return v;
}

static sp_RbVal fx_method_value_params(const FxMethodValue *mv) {
  const FxMethod *m = mv->m;
  sp_PolyArray *a;
  if (m && m->kind == FX_M_DEF) return fx_params_list(m->def->parameters);
  if (m && m->kind == FX_M_PROC) return fx_block_params(&((FxProc *)m->proc)->b);
  a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  if (m && m->kind == FX_M_READER) return sp_box_poly_array(a);
  if (!m && !strcmp(sp_sym_to_s(mv->name), "pid") &&
      (mv->bm.unbound ? mv->waiter_pid : fx_is_waiter_thread(mv->recv)))
    return sp_box_poly_array(a);
  /* Kernel#warn is Ruby code in CRuby, with parameters that have names */
  if (!m && !strcmp(sp_sym_to_s(mv->name), "warn") &&
      (fx_is_kernel(mv->recv) || !strcmp(fx_method_value_owner(mv)->name, "Kernel"))) {
    fx_param_push(a, "rest", 0, "msgs");
    fx_param_push(a, "key", 0, "uplevel");
    fx_param_push(a, "key", 0, "category");
    return sp_box_poly_array(a);
  }
  /* a method in C with a fixed count has that many with no name */
  const int n = !m || m->kind == FX_M_BUILTIN ? fx_method_value_builtin_arity(mv) : -1;
  for (int i = 0; i < n; i++) fx_param_push(a, "req", 0, NULL);
  if (n < 0) fx_param_push(a, m && m->kind == FX_M_WRITER ? "req" : "rest", 0, NULL);
  return sp_box_poly_array(a);
}

/* #<Method: C#name(params) file:line>, as CRuby writes it: C.name for a
   singleton method (the receiver of an object's), C(Owner)#name when
   another class defines it, name(original) for an alias. A builtin method
   shows (*) for its parameters, since the table has no parameter lists.
   An UnboundMethod shows the class or module that defines the method. */
static const char *fx_method_value_inspect(const FxMethodValue *mv) {
  const FxMethod *m = mv->m;
  sp_String *o = sp_String_new(mv->bm.unbound ? "#<UnboundMethod: " : "#<Method: ");
  SP_GC_ROOT(o);
  int meta = !mv->bm.unbound && m && mv->recv.tag == SP_TAG_CLASS && fx_find_smethod(fx_class_value(mv->recv), mv->name) == m;
  /* (an alias in the singleton class of an object is that object's, wherever the method comes from) */
  int single = !mv->bm.unbound && m && m->owner && (m->owner->singleton || meta || (m->home && m->home->singleton));
  /* a builtin singleton method of a class (Array.try_convert): its owner is the singleton class of the class */
  const FxClass *bo = !mv->bm.unbound && !m && mv->recv.tag == SP_TAG_CLASS ? fx_method_value_owner(mv) : NULL;
  if (bo && bo->singleton && bo->attached) single = 1;
  const FxClass *k = mv->bm.unbound ? (m ? m->owner : mv->klass) : fx_class_of(mv->recv);
  if (single) {
    sp_String_append(o, sp_poly_inspect(mv->recv));
    const FxClass *home = m ? (m->owner->attached ? m->owner->attached : m->owner) : bo->attached;
    if (mv->recv.tag == SP_TAG_CLASS && home != fx_class_value(mv->recv)) {
      sp_String_append(o, "(");
      sp_String_append(o, home->name);
      sp_String_append(o, ")");
    }
    sp_String_append(o, ".");
  } else if (bo) {
    /* an instance method of a builtin class, run on a class value (Object.method(:new)): the singleton of the
       receiver, then its owner */
    sp_String_append(o, "#<Class:");
    sp_String_append(o, fx_class_value(mv->recv)->name);
    sp_String_append(o, ">(");
    sp_String_append(o, bo->name);
    sp_String_append(o, ")#");
  } else {
    sp_String_append(o, k->name);
    if (!mv->bm.unbound && m && m->owner != k) {
      sp_String_append(o, "(");
      sp_String_append(o, m->owner->name);
      sp_String_append(o, ")");
    }
    sp_String_append(o, "#");
  }
  sp_String_append(o, sp_sym_to_s(mv->name));
  if (m && m->orig != FX_NO_SYM) sp_String_append(o, sp_sprintf("(%s)", sp_sym_to_s(m->orig)));
  sp_String_append(o, "(");
  if (!m) sp_String_append(o, "*");
  else if (m->kind == FX_M_DEF) fx_params_text(o, m->def->parameters);
  else if (m->kind == FX_M_WRITER) sp_String_append(o, "_");
  sp_String_append(o, ")");
  if (m && m->kind == FX_M_DEF) {
    const pm_node_t *d = (const pm_node_t *)m->def;
    sp_String_append(o, sp_sprintf(" %s:%d", fx_source_of(d)->path, fx_line(d)));
  }
  sp_String_append(o, ">");
  return sp_String_cstr(o);
}

static int fx_method_value_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                                  sp_RbVal *out) {
  const FxMethodValue *mv = (const FxMethodValue *)r.v.p;
  if (mv->bm.unbound) {
    /* bind(obj) and bind_call(obj, *args): the Method of obj */
    if (FX_IS("bind") && argc != 1) fx_arity_error(argc, 1, 0, 0);
    if (FX_IS("bind_call") && argc < 1) fx_arity_error(argc, 1, 0, 1);
    if (argc >= 1 && (FX_IS("bind") || FX_IS("bind_call"))) {
      FxClass *in = mv->m ? (FxClass *)mv->m->home : NULL;
      const FxClass *k = in ? (mv->m->home_single ? fx_meta_of(in) : in) : fx_method_value_owner(mv);
      if (mv->sing ? !fx_method_value_bindable_class(argv[0], k) : !fx_method_value_bindable(argv[0], k)) {
        if (mv->sing || k->singleton) sp_raise_cls("TypeError", "singleton method called for a different object");
        sp_raise_cls("TypeError", sp_sprintf("bind argument must be an instance of %s", k->name));
      }
      SP_GC_ROOT_RBVAL(r);
      sp_RbVal bound = fx_method_value_make(argv[0], mv->m, mv->name, mv->klass, 0);
      if (FX_IS("bind") && argc == 1) { *out = bound; return 1; }
      if (FX_IS("bind")) return 0;
      SP_GC_ROOT_RBVAL(bound);
      *out = fx_method_value_call((const FxMethodValue *)bound.v.p, argc - 1, argv + 1, blk);
      return 1;
    }
    if (FX_IS("call") || FX_IS("()") || FX_IS("[]") || FX_IS("===") || FX_IS("to_proc") || FX_IS("receiver") ||
        FX_IS("unbind"))
      return 0;
  } else if (FX_IS("call") || FX_IS("()") || FX_IS("[]") || FX_IS("===")) {
    SP_GC_ROOT_RBVAL(r);
    *out = fx_method_value_call(mv, argc, argv, blk);
    return 1;
  }
  /* the same method of the same receiver, by its name or an alias */
  if (argc == 1 && !blk && (FX_IS("==") || FX_IS("eql?"))) {
    const FxMethodValue *o = fx_is_method_value(argv[0]) ? (const FxMethodValue *)argv[0].v.p : NULL;
    *out = sp_box_bool(o && (o->m && mv->m ? o->m->defn.id == mv->m->defn.id : o->m == mv->m && o->name == mv->name) &&
                       o->recv.tag == mv->recv.tag &&
                       o->recv.cls_id == mv->recv.cls_id && o->recv.v.i == mv->recv.v.i &&
                       o->bm.unbound == mv->bm.unbound && fx_method_value_owner(o) == fx_method_value_owner(mv));
    return 1;
  }
  /* curry, >> and << of a Method: those of its Proc */
  if (!blk && ((FX_IS("curry") && argc <= 1) || ((FX_IS(">>") || FX_IS("<<")) && argc == 1))) {
    SP_GC_ROOT_RBVAL(r);
    sp_RbVal pr = sp_box_obj(fx_method_value_block(r)->proc, SP_BUILTIN_PROC);
    SP_GC_ROOT_RBVAL(pr);
    *out = fx_send(pr, name, argc, argv);
    return 1;
  }
  /* dup and clone of a Method or UnboundMethod */
  if (!blk && (FX_IS("dup") || FX_IS("clone"))) {
    if (argc != 0) fx_arity_error(argc, 0, 0, 0);
    SP_GC_ROOT_RBVAL(r);
    FxMethodValue *cp = (FxMethodValue *)sp_gc_alloc(sizeof *cp, NULL, fx_method_value_scan);
    *cp = *(const FxMethodValue *)r.v.p;
    cp->proc = NULL;
    if (FX_IS("clone")) {
      FxClass *sg = fx_singleton_of(r, 0);
      if (sg) {
        sp_RbVal cv = sp_box_obj(cp, SP_BUILTIN_METHOD);
        SP_GC_ROOT_RBVAL(cv);
        fx_class_set_super(fx_singleton_of(cv, 1), sg);
        fx_methods_gen++;
      }
      if (sp_gc_is_frozen(r.v.p)) sp_gc_freeze(cp);
    }
    *out = sp_box_obj(cp, SP_BUILTIN_METHOD);
    return 1;
  }
  if (blk || argc) return 0;
  if (FX_IS("to_proc")) { *out = sp_box_obj(fx_method_value_block(r)->proc, SP_BUILTIN_PROC); return 1; }
  if (FX_IS("unbind")) {
    *out = fx_method_value_make(sp_box_nil(), mv->m, mv->name, fx_method_value_owner(mv), 1);
    FxMethodValue *um = (FxMethodValue *)out->v.p;
    um->sing = mv->sing;
    um->own_init = mv->own_init;
    um->waiter_pid = !mv->m && !strcmp(sp_sym_to_s(mv->name), "pid") && fx_is_waiter_thread(mv->recv);
    return 1;
  }
  if (FX_IS("arity")) { *out = sp_box_int(fx_method_value_arity(mv)); return 1; }
  if (FX_IS("parameters")) { *out = fx_method_value_params(mv); return 1; }
  if (FX_IS("name")) { *out = sp_box_sym(mv->name); return 1; }
  /* original_name: the name an alias copies, else the name */
  if (FX_IS("original_name")) {
    *out = sp_box_sym(mv->m && mv->m->orig != FX_NO_SYM ? mv->m->orig : mv->m ? mv->m->name : mv->name);
    return 1;
  }
  if (FX_IS("receiver")) { *out = mv->recv; return 1; }
  if (FX_IS("super_method")) { *out = fx_method_value_super(mv); return 1; }
  /* (an alias of an inherited method: the class of the alias, while a super goes on from the method's) */
  if (FX_IS("owner") && mv->m && mv->m->home) {
    FxClass *in = (FxClass *)mv->m->home;
    *out = fx_class_box(mv->m->home_single ? fx_meta_of(in) : in);
    return 1;
  }
  if (FX_IS("owner")) { *out = fx_class_box(fx_method_value_owner(mv)); return 1; }
  /* the lines of the source that holds the def, for the
     RubyVM::InstructionSequence of lib/fluxpinel/irb_script_lines.rb */
  if (FX_IS("__fx_script_lines__")) {
    *out = mv->m && mv->m->kind == FX_M_DEF ? fx_script_lines((const pm_node_t *)mv->m->def) : sp_box_nil();
    return 1;
  }
  /* source_location: the file and the line of the def, or of the block of
     define_method; nil for a method with neither */
  if (FX_IS("source_location")) {
    const pm_node_t *d = mv->m && mv->m->kind == FX_M_DEF ? (const pm_node_t *)mv->m->def : NULL;
    if (mv->m && mv->m->kind == FX_M_PROC && mv->m->proc) {
      const FxBlock *b = &((const FxProc *)mv->m->proc)->b;
      if (!b->cfn) d = b->node;
    }
    if (!d) { *out = sp_box_nil(); return 1; }
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    sp_PolyArray_push(a, sp_box_str_new(sp_str_dup_external(fx_source_of(d)->path)));
    sp_PolyArray_push(a, sp_box_int(fx_line(d)));
    *out = sp_box_poly_array(a);
    return 1;
  }
  if (FX_IS("inspect") || FX_IS("to_s")) { *out = sp_box_str_new(sp_str_dup(fx_method_value_inspect(mv))); return 1; }
  return 0;
}

/* ---- Range ---- */

/* The indexes [*beg, *end) that values_at reads for an Integer Range over
   n values, as CRuby's rb_range_beg_len with err = 1 reads them: a begin
   before index 0 raises, and an index past the last reads nil. */
static void fx_range_span(sp_RbVal r, sp_int n, sp_int *beg, sp_int *end) {
  const sp_Range *g = (const sp_Range *)r.v.p;
  sp_int b = g->nobeg ? 0 : g->first, e = g->noend ? -1 : g->last;
  if (b < 0 && (b += n) < 0) sp_raise_cls("RangeError", sp_sprintf("%s out of range", sp_poly_inspect(r)));
  if (e < 0) e += n;
  if (g->noend || !g->excl) e++;
  *beg = b;
  *end = e;
}

/* The methods of an Integer Range with no block. */
/* The begin or end of a Float Range: nil for an open side, an Integer for
   an Integer side, else the Float. */
static sp_RbVal fx_frange_side(const sp_FloatRange *g, int end) {
  if (g->omitted & (end ? SP_FRANGE_NO_END : SP_FRANGE_NO_BEGIN)) return sp_box_nil();
  sp_float v = end ? g->last : g->first;
  if (g->omitted & (end ? SP_FRANGE_INT_END : SP_FRANGE_INT_BEGIN)) return sp_box_int((sp_int)v);
  return sp_box_float(v);
}

/* The methods of a Float Range that the generated wrappers do not cover:
   the sides, and the tests that compare a value with them. A Float Range
   does not walk, as in CRuby. */
static int fx_frange_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  const sp_FloatRange *g = (const sp_FloatRange *)r.v.p;
  if (argc == 0) {
    if (FX_IS("begin")) { *out = fx_frange_side(g, 0); return 1; }
    if (FX_IS("end")) { *out = fx_frange_side(g, 1); return 1; }
    if (FX_IS("first") || FX_IS("last")) {
      int end = FX_IS("last");
      if (g->omitted & (end ? SP_FRANGE_NO_END : SP_FRANGE_NO_BEGIN))
        sp_raise_cls("RangeError", end ? "cannot get the last element of endless range"
                                       : "cannot get the first element of beginless range");
      *out = fx_frange_side(g, end);
      return 1;
    }
    if (FX_IS("exclude_end?")) { *out = sp_box_bool(g->excl); return 1; }
    /* min and max read the sides, in the order of the checks of CRuby's
       range_min and range_max; minmax calls max first, as CRuby does */
    if (FX_IS("min") || FX_IS("max") || FX_IS("minmax")) {
      int nobeg = g->omitted & SP_FRANGE_NO_BEGIN, noend = g->omitted & SP_FRANGE_NO_END;
      sp_RbVal lo = sp_box_nil(), hi = sp_box_nil();
      if (!FX_IS("min")) {
        if (noend) sp_raise_cls("RangeError", "cannot get the maximum of endless range");
        int c = nobeg ? -1 : g->first > g->last ? 1 : g->first == g->last ? 0 : -1;
        if (c <= 0) {
          if (g->excl && !(g->omitted & SP_FRANGE_INT_END))
            sp_raise_cls("TypeError", "cannot exclude non Integer end value");
          if (!(g->excl && c == 0)) {
            if (g->excl) sp_raise_cls("TypeError", "cannot exclude end value with non Integer begin value");
            hi = fx_frange_side(g, 1);
          }
        }
      }
      SP_GC_ROOT_RBVAL(hi);
      if (!FX_IS("max")) {
        if (nobeg) sp_raise_cls("RangeError", "cannot get the minimum of beginless range");
        if (noend || !(g->first > g->last || (g->excl && g->first == g->last))) lo = fx_frange_side(g, 0);
      }
      SP_GC_ROOT_RBVAL(lo);
      *out = FX_IS("minmax") ? fx_pair(lo, hi) : FX_IS("min") ? lo : hi;
      return 1;
    }
    if (FX_IS("to_a") || FX_IS("entries")) {
      if (g->omitted & SP_FRANGE_NO_BEGIN) sp_raise_cls("TypeError", "can't iterate from NilClass");
      if (g->omitted & SP_FRANGE_NO_END) sp_raise_cls("RangeError", "cannot convert endless range to an array");
      sp_raise_cls("TypeError", "can't iterate from Float");
    }
    /* count of an open Range is Infinity, as CRuby's range_count */
    if (FX_IS("count") && (g->omitted & (SP_FRANGE_NO_BEGIN | SP_FRANGE_NO_END))) {
      *out = sp_box_float(HUGE_VAL);
      return 1;
    }
    if (FX_IS("size") || FX_IS("count")) {
      if (g->omitted & SP_FRANGE_NO_BEGIN) sp_raise_cls("TypeError", "can't iterate from NilClass");
      sp_raise_cls("TypeError", "can't iterate from Float");
    }
    return 0;
  }
  if (argc == 1 && (FX_IS("include?") || FX_IS("member?") || FX_IS("cover?") || FX_IS("==="))) {
    sp_RbVal a = argv[0];
    if (a.tag == SP_TAG_INT) *out = sp_box_bool(sp_frange_cover_i(*g, a.v.i));
    else if (a.tag == SP_TAG_FLT) *out = sp_box_bool(sp_frange_cover(*g, a.v.f));
    else *out = sp_box_bool(sp_frange_cover_poly(*g, a));
    return 1;
  }
  if (argc == 1 && (FX_IS("==") || FX_IS("eql?"))) {
    sp_RbVal o = argv[0];
    int same = o.tag == SP_TAG_OBJ && o.cls_id == SP_BUILTIN_FLOAT_RANGE && o.v.p &&
               sp_frange_eq(*g, *(const sp_FloatRange *)o.v.p);
    /* == compares the sides as numbers with an Integer Range: (1..5) == (1.0..5.0) */
    if (FX_IS("==") && fx_is_range(o)) {
      SP_GC_ROOT_RBVAL(r);
      SP_GC_ROOT_RBVAL(o);
      sp_RbVal a = fx_send(r, "begin", 0, NULL), b = fx_send(o, "begin", 0, NULL);
      SP_GC_ROOT_RBVAL(a);
      SP_GC_ROOT_RBVAL(b);
      same = sp_poly_eq(a, b) && sp_poly_eq(fx_send(r, "end", 0, NULL), fx_send(o, "end", 0, NULL)) &&
             g->excl == ((const sp_Range *)o.v.p)->excl;
    }
    *out = sp_box_bool(same);
    return 1;
  }
  return 0;
}

/* An end of a String Range as a value: nil, a String, or a Symbol. */
static sp_RbVal fx_srange_side(sp_StrRange g, int end) {
  sp_String *s = end ? g.last : g.first;
  if (!s) return sp_box_nil();
  return g.sym ? sp_box_sym(sp_sym_intern(s->data)) : sp_box_obj(s, SP_BUILTIN_STRBUF);
}

/* The text of a value that a String Range compares, or NULL when the value
   is of another kind: a String for a String Range, a Symbol for a Symbol
   Range. */
static const char *fx_srange_arg(sp_StrRange g, sp_RbVal a) {
  if (g.sym) return a.tag == SP_TAG_SYM ? sp_sym_to_s((sp_sym)a.v.i) : NULL;
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_STRBUF && a.v.p) return sp_strbuf_read((sp_String *)a.v.p);
  return NULL;
}

/* The elements of a String Range, as Strings, or as Symbols for a Symbol
   Range. */
static sp_RbVal fx_srange_to_a(sp_StrRange g) {
  if (!g.first) sp_raise_cls("TypeError", "can't iterate from NilClass");
  if (!g.last) sp_raise_cls("RangeError", "cannot convert endless range to an array");
  SP_GC_ROOT_SRANGE(g);
  sp_StrArray *a = sp_srange_to_a(g);
  SP_GC_ROOT(a);
  sp_PolyArray *p = sp_PolyArray_new();
  SP_GC_ROOT(p);
  for (sp_int i = 0; i < a->len; i++)
    sp_PolyArray_push(p, g.sym ? sp_box_sym(sp_sym_intern(SP_SEB(a->data[i]))) : sp_box_str_new(sp_str_dup(SP_SEB(a->data[i]))));
  return sp_box_poly_array(p);
}

/* The methods of a String Range that the generated wrappers do not cover.
   include? walks the elements, as CRuby does, unless both ends and the
   value are one character; cover? and === compare with the ends. */
static int fx_srange_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  sp_StrRange g = sp_srange_value(r.v.p);
  SP_GC_ROOT_SRANGE(g);
  if (argc == 0) {
    if (FX_IS("begin")) { *out = fx_srange_side(g, 0); return 1; }
    if (FX_IS("end")) { *out = fx_srange_side(g, 1); return 1; }
    if (FX_IS("first") || FX_IS("last")) {
      int end = FX_IS("last");
      if (!(end ? g.last : g.first))
        sp_raise_cls("RangeError", end ? "cannot get the last element of endless range"
                                       : "cannot get the first element of beginless range");
      *out = fx_srange_side(g, end);
      return 1;
    }
    if (FX_IS("exclude_end?")) { *out = sp_box_bool(g.excl); return 1; }
    /* min and max of a Symbol Range with both ends: the wrappers answer a
       String. As CRuby's Range#min and #max: nil for an empty Range, the
       begin, and the end, or the greatest element when the end is
       excluded. */
    if (g.sym && g.first && g.last && (FX_IS("min") || FX_IS("max"))) {
      int c = strcmp(g.first->data, g.last->data);
      if (c > 0 || (c == 0 && g.excl)) { *out = sp_box_nil(); return 1; }
      if (FX_IS("min") || !g.excl) { *out = fx_srange_side(g, FX_IS("max")); return 1; }
      sp_RbVal all = fx_srange_to_a(g);
      SP_GC_ROOT_RBVAL(all);
      sp_RbVal top = sp_box_nil();
      for (sp_int i = 0; i < sp_poly_length(all); i++) {
        sp_RbVal e = sp_poly_arr_get(all, i);
        if (top.tag == SP_TAG_NIL || strcmp(sp_sym_to_s((sp_sym)e.v.i), sp_sym_to_s((sp_sym)top.v.i)) > 0) top = e;
      }
      *out = top;
      return 1;
    }
    if (FX_IS("to_a") || FX_IS("entries")) { *out = fx_srange_to_a(g); return 1; }
    if (FX_IS("minmax")) {
      sp_RbVal hi = fx_send(r, "max", 0, NULL);
      SP_GC_ROOT_RBVAL(hi);
      sp_RbVal lo = fx_send(r, "min", 0, NULL);
      SP_GC_ROOT_RBVAL(lo);
      *out = fx_pair(lo, hi);
      return 1;
    }
    if (FX_IS("count")) { *out = sp_box_int(sp_poly_length(fx_srange_to_a(g))); return 1; }
    return 0;
  }
  /* first(n) of a Symbol Range with both ends: the wrapper answers Strings */
  if (g.sym && g.first && g.last && argc == 1 && FX_IS("first") && argv[0].tag == SP_TAG_INT && argv[0].v.i >= 0) {
    sp_RbVal all = fx_srange_to_a(g);
    SP_GC_ROOT_RBVAL(all);
    sp_PolyArray *p = sp_PolyArray_new();
    SP_GC_ROOT(p);
    for (sp_int i = 0; i < sp_poly_length(all) && i < argv[0].v.i; i++) sp_PolyArray_push(p, sp_poly_arr_get(all, i));
    *out = sp_box_poly_array(p);
    return 1;
  }
  if (argc == 1 && (FX_IS("include?") || FX_IS("member?") || FX_IS("cover?") || FX_IS("==="))) {
    if ((FX_IS("include?") || FX_IS("member?")) && (!g.first || !g.last))
      sp_raise_cls("TypeError", "cannot determine inclusion in beginless/endless ranges");
    const char *x = fx_srange_arg(g, argv[0]);
    if (!x) { *out = sp_box_bool(0); return 1; }
    int walk = (FX_IS("include?") || FX_IS("member?")) && g.first && g.last &&
               !(g.first->len == 1 && g.last->len == 1 && strlen(x) == 1);
    if (!walk) { *out = sp_box_bool(sp_srange_cover(g, x)); return 1; }
    sp_RbVal all = fx_srange_to_a(g);
    SP_GC_ROOT_RBVAL(all);
    int hit = 0;
    for (sp_int i = 0; i < sp_poly_length(all) && !hit; i++) hit = sp_poly_eq(sp_poly_arr_get(all, i), argv[0]);
    *out = sp_box_bool(hit);
    return 1;
  }
  if (argc == 1 && (FX_IS("==") || FX_IS("eql?"))) {
    sp_RbVal o = argv[0];
    int same = o.tag == SP_TAG_OBJ && o.cls_id == SP_BUILTIN_STR_RANGE && o.v.p &&
               ((const sp_StrRange *)o.v.p)->sym == g.sym && sp_srange_eq(g, sp_srange_value(o.v.p));
    *out = sp_box_bool(same);
    return 1;
  }
  return 0;
}

static int fx_is_any_range(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.v.p &&
         (v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_FLOAT_RANGE || v.cls_id == SP_BUILTIN_STR_RANGE);
}

/* The same, with a Range of Times or of other objects. */
static int fx_is_overlap_range(sp_RbVal v) {
  return fx_is_any_range(v) || (v.tag == SP_TAG_OBJ && v.v.p &&
                                (v.cls_id == SP_BUILTIN_TIME_RANGE || v.cls_id == SP_BUILTIN_OBJ_RANGE));
}

/* a <=> b as -1, 0 or 1, or 2 when they do not compare */
static int fx_range_cmp(sp_RbVal a, sp_RbVal b) {
  sp_RbVal c = fx_class_cmp_int(fx_send(a, "<=>", 1, &b));
  return c.tag == SP_TAG_NIL ? 2 : (int)c.v.i;
}

/* Whether no value lies between b and e: a nil side is open. */
static int fx_range_empty(sp_RbVal b, sp_RbVal e, int excl) {
  if (b.tag == SP_TAG_NIL || e.tag == SP_TAG_NIL) return 0;
  int c = fx_range_cmp(b, e);
  return c == 2 || c > 0 || (c == 0 && excl);
}

/* Range#overlap?: neither Range is empty, and each begins before the
   other ends. */
static sp_RbVal fx_range_overlap(sp_RbVal r, sp_RbVal o) {
  if (!fx_is_overlap_range(o))
    sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (expected Range)", sp_poly_class_name(o)));
  SP_GC_ROOT_RBVAL(r);
  SP_GC_ROOT_RBVAL(o);
  sp_RbVal ab = fx_send(r, "begin", 0, NULL), ae = sp_box_nil(), bb = sp_box_nil(), be = sp_box_nil();
  SP_GC_ROOT_RBVAL(ab);
  SP_GC_ROOT_RBVAL(ae);
  SP_GC_ROOT_RBVAL(bb);
  SP_GC_ROOT_RBVAL(be);
  ae = fx_send(r, "end", 0, NULL);
  bb = fx_send(o, "begin", 0, NULL);
  be = fx_send(o, "end", 0, NULL);
  int ax = sp_poly_truthy(fx_send(r, "exclude_end?", 0, NULL));
  int bx = sp_poly_truthy(fx_send(o, "exclude_end?", 0, NULL));
  if (fx_range_empty(ab, ae, ax) || fx_range_empty(bb, be, bx)) return sp_box_bool(0);
  /* two beginless (or two endless) Ranges overlap when their ends compare */
  if (ab.tag == SP_TAG_NIL && bb.tag == SP_TAG_NIL && ae.tag != SP_TAG_NIL && be.tag != SP_TAG_NIL &&
      fx_range_cmp(ae, be) == 2)
    return sp_box_bool(0);
  if (ae.tag == SP_TAG_NIL && be.tag == SP_TAG_NIL && ab.tag != SP_TAG_NIL && bb.tag != SP_TAG_NIL &&
      fx_range_cmp(ab, bb) == 2)
    return sp_box_bool(0);
  return sp_box_bool(!fx_range_empty(ab, be, bx) && !fx_range_empty(bb, ae, ax));
}

/* Whether the value v lies in the sides b and e (nil is open). */
static int fx_range_covers(sp_RbVal b, sp_RbVal e, int excl, sp_RbVal v) {
  if (b.tag != SP_TAG_NIL) {
    int c = fx_range_cmp(b, v);
    if (c == 2 || c > 0) return 0;
  }
  if (e.tag != SP_TAG_NIL) {
    int c = fx_range_cmp(v, e);
    if (c == 2 || (excl ? c >= 0 : c > 0)) return 0;
  }
  return 1;
}

/* cover?(range) on any Range, as CRuby's r_cover_range_p: the other Range
   is not empty and lies inside this one. */
static sp_RbVal fx_range_cover_range(sp_RbVal r, sp_RbVal o) {
  SP_GC_ROOT_RBVAL(r);
  SP_GC_ROOT_RBVAL(o);
  sp_RbVal b = fx_send(r, "begin", 0, NULL), e = sp_box_nil(), ob = sp_box_nil(), oe = sp_box_nil();
  SP_GC_ROOT_RBVAL(b);
  SP_GC_ROOT_RBVAL(e);
  SP_GC_ROOT_RBVAL(ob);
  SP_GC_ROOT_RBVAL(oe);
  e = fx_send(r, "end", 0, NULL);
  ob = fx_send(o, "begin", 0, NULL);
  oe = fx_send(o, "end", 0, NULL);
  int x = sp_poly_truthy(fx_send(r, "exclude_end?", 0, NULL));
  int ox = sp_poly_truthy(fx_send(o, "exclude_end?", 0, NULL));
  if ((e.tag != SP_TAG_NIL && oe.tag == SP_TAG_NIL) || (b.tag != SP_TAG_NIL && ob.tag == SP_TAG_NIL))
    return sp_box_bool(0);
  if (ob.tag != SP_TAG_NIL && oe.tag != SP_TAG_NIL && fx_range_empty(ob, oe, ox)) return sp_box_bool(0);
  if (ob.tag != SP_TAG_NIL && !fx_range_covers(b, e, x, ob)) return sp_box_bool(0);
  /* (3...nil).cover?(3..nil): two endless Ranges compare by exclude_end? */
  if (e.tag == SP_TAG_NIL) return sp_box_bool(oe.tag != SP_TAG_NIL || !x || ox);
  int c = fx_range_cmp(e, oe);
  if (c == 2) return sp_box_bool(0);
  if (x == ox) return sp_box_bool(c >= 0);
  if (x) return sp_box_bool(c > 0);
  if (c >= 0) return sp_box_bool(1);
  /* (1..3).cover?(1...4): the last Integer of the other Range */
  if (o.cls_id == SP_BUILTIN_RANGE && !((const sp_Range *)o.v.p)->fe && oe.tag == SP_TAG_INT) {
    sp_RbVal m = sp_box_int(oe.v.i - 1);
    return sp_box_bool(fx_range_cmp(e, m) >= 0 && fx_range_cmp(e, m) != 2);
  }
  return sp_box_bool(0);
}

static int fx_range_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (argc == 1 && FX_IS("overlap?") && fx_is_overlap_range(r)) {
    *out = fx_range_overlap(r, argv[0]);
    return 1;
  }
  /* cover?(range) with a side that is not an Integer; an Integer Range
     given an Integer Range takes the path below */
  if (argc == 1 && FX_IS("cover?") && fx_is_overlap_range(r) && fx_is_overlap_range(argv[0]) &&
      !(fx_is_range(r) && fx_is_range(argv[0]) && !((const sp_Range *)r.v.p)->fe &&
        !((const sp_Range *)argv[0].v.p)->fe)) {
    *out = fx_range_cover_range(r, argv[0]);
    return 1;
  }
  if (r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_FLOAT_RANGE && r.v.p)
    return fx_frange_core(r, name, argc, argv, out);
  if (r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_STR_RANGE && r.v.p)
    return fx_srange_core(r, name, argc, argv, out);
  if (!fx_is_range(r)) return 0;
  const sp_Range *g = (const sp_Range *)r.v.p;
  sp_int last = g->excl ? g->last - 1 : g->last;
  sp_int size = g->nobeg || g->noend ? -1 : last >= g->first ? last - g->first + 1 : 0;
  /* a Float end keeps its exclusion in fe: 2 for `...`, where excl is of the walk (sp_range_new_fend) */
  const int excl = g->fe ? g->fe == 2 : g->excl != 0;
  if (argc == 0) {
    if (FX_IS("begin") || (FX_IS("first") && !g->nobeg)) {
      *out = g->nobeg ? sp_box_nil() : sp_box_int(g->first);
      return 1;
    }
    if (FX_IS("end")) {
      *out = g->fe ? sp_box_float(g->fend) : g->noend ? sp_box_nil() : sp_box_int(g->last);
      return 1;
    }
    if (FX_IS("exclude_end?")) { *out = sp_box_bool(excl); return 1; }
    /* min and max of an open Range or of a Float end, as CRuby's range_min
       and range_max; minmax calls max first, as CRuby does */
    if (FX_IS("min") || FX_IS("max") || FX_IS("minmax")) {
      sp_RbVal lo = sp_box_nil(), hi = sp_box_nil();
      if (!FX_IS("min")) {
        /* (a Float end of infinity is an end, and the maximum) */
        if (g->noend && !g->fe) sp_raise_cls("RangeError", "cannot get the maximum of endless range");
        if (g->fe) {
          if (g->nobeg || (double)g->first <= g->fend) {
            if (excl) sp_raise_cls("TypeError", "cannot exclude non Integer end value");
            hi = sp_box_float(g->fend);
          }
        } else if (g->nobeg || size > 0) {
          hi = sp_box_int(last);
        }
      }
      SP_GC_ROOT_RBVAL(hi);
      if (!FX_IS("max")) {
        if (g->nobeg) sp_raise_cls("RangeError", "cannot get the minimum of beginless range");
        int empty = g->noend ? 0 : g->fe ? ((double)g->first > g->fend || (excl && (double)g->first == g->fend))
                                         : size <= 0;
        if (!empty) lo = sp_box_int(g->first);
      }
      SP_GC_ROOT_RBVAL(lo);
      *out = FX_IS("minmax") ? fx_pair(lo, hi) : FX_IS("min") ? lo : hi;
      return 1;
    }
    /* an infinite Float end: the size has no bound, and last is the end */
    if (g->noend && g->fe && !g->nobeg && (FX_IS("size") || FX_IS("count"))) { *out = sp_box_float(HUGE_VAL); return 1; }
    if (g->fe && FX_IS("last")) { *out = sp_box_float(g->fend); return 1; }
    if (size < 0) return 0;
    if (FX_IS("to_a") || FX_IS("entries")) { *out = sp_box_poly_array(fx_seq_array(r)); return 1; }
    if (FX_IS("size") || FX_IS("count")) { *out = sp_box_int(size); return 1; }
    if (FX_IS("last")) { *out = sp_box_int(g->last); return 1; }
    /* the runtime has the sum of a Range of Integers with no Array of its
       elements, which a long Range has no memory for */
    if (FX_IS("sum")) {
      *out = r.cls_id == SP_BUILTIN_RANGE && !g->fe ? sp_poly_sum(r) : sp_poly_sum(sp_box_poly_array(fx_seq_array(r)));
      return 1;
    }
    return 0;
  }
  /* cover?(range): the other Range lies inside this one */
  if (argc == 1 && FX_IS("cover?") && fx_is_range(argv[0])) {
    const sp_Range *o = (const sp_Range *)argv[0].v.p;
    sp_int olast = o->excl ? o->last - 1 : o->last;
    int lo = g->nobeg || (!o->nobeg && o->first >= g->first);
    int hi = g->noend ? !(o->noend && g->excl && !o->excl) : !o->noend && olast <= last;
    *out = sp_box_bool(lo && hi && (o->nobeg || o->noend || o->first <= olast));
    return 1;
  }
  /* (1..5) == (1.0..5.0): the Float Range compares the sides as numbers */
  if (argc == 1 && FX_IS("==") && argv[0].tag == SP_TAG_OBJ && argv[0].cls_id == SP_BUILTIN_FLOAT_RANGE &&
      argv[0].v.p)
    return fx_frange_core(argv[0], name, 1, &r, out);
  if (argc == 1 && (FX_IS("include?") || FX_IS("member?") || FX_IS("cover?") || FX_IS("==="))) {
    sp_RbVal a = argv[0];
    /* nil..nil covers any value, and includes a number or a Time */
    if (g->nobeg && g->noend) {
      if (!FX_IS("cover?") && !FX_IS("===") && !fx_is_a(a, fx_builtin("Numeric")) && !fx_is_a(a, fx_builtin("Time")))
        sp_raise_cls("TypeError", "cannot determine inclusion in beginless/endless ranges");
      *out = sp_box_bool(1);
      return 1;
    }
    /* a Rational compares exactly with the ends, a Bignum lies past every
       finite end, and an object (a BigDecimal) compares by <=> */
    if (a.tag == SP_TAG_BIGINT || sp_poly_is_rat_kind(a) || sp_poly_is_user_obj(a)) {
      *out = sp_box_bool(sp_range_cover_poly((sp_Range *)g, a));
      return 1;
    }
    if (a.tag != SP_TAG_INT && a.tag != SP_TAG_FLT) { *out = sp_box_bool(0); return 1; }
    double x = a.tag == SP_TAG_INT ? (double)a.v.i : a.v.f;
    double e = g->fe ? g->fend : (double)g->last;
    int lo = g->nobeg || x >= (double)g->first;
    int hi = g->noend || (g->excl ? x < e : x <= e);
    *out = sp_box_bool(lo && hi);
    return 1;
  }
  if (argc == 1 && FX_IS("first") && argv[0].tag == SP_TAG_INT && argv[0].v.i < 0)
    sp_raise_cls("ArgumentError", "negative array size (or size too big)");
  if (argc == 1 && (FX_IS("first") || FX_IS("take")) && argv[0].tag == SP_TAG_INT && !g->nobeg) {
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    FxSeq s;
    sp_RbVal v;
    fx_seq_open(r, &s);
    FX_SEQ_ROOT(s);
    for (sp_int i = 0; i < argv[0].v.i && fx_seq_next(&s, &v); i++) sp_PolyArray_push(a, v);
    *out = sp_box_poly_array(a);
    return 1;
  }
  return 0;
}

#undef FX_IS
#undef FX_STOP
