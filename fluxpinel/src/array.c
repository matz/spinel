/* array.c -- the methods of Array that spinel emits from codegen code.

   spinel inlines most methods of Array at the call site, so the generated
   table (builtin.c) has no wrapper for them. On a receiver of unknown type,
   the AOT code calls the sp_poly_* helpers of the runtime, or takes the
   Array as a poly array, runs the poly form and writes the result back
   (sp_poly_arr_writeback). Fluxpinel does the same here.

   A mutator takes its receiver through sp_poly_array_recv, which raises
   FrozenError before any change. A poly array is its own work array; a
   typed one is a copy that the write-back puts back in its own form.

   The Enumerable methods that take a block are in iter.c. */

#include "fluxpinel.h"

#define FX_IS(s) (!strcmp(name, (s)))

/* An Integer or nil argument, as the nullable Integer of the runtime */
static int fx_is_int_or_nil(sp_RbVal v) { return v.tag == SP_TAG_INT || v.tag == SP_TAG_NIL; }
static sp_oint fx_oint(sp_RbVal v) { return v.tag == SP_TAG_INT ? sp_oint_of(v.v.i) : sp_oint_nil(); }

/* The arguments as a new poly array. */
static sp_PolyArray *fx_ary_args(int argc, sp_RbVal *argv) {
  sp_PolyArray *a = sp_PolyArray_new_cap(argc);
  SP_GC_ROOT(a);
  for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
  return a;
}

/* Array#transpose: CRuby's IndexError when the rows differ in length. */
/* Whether v can answer the conversion: an object of the program with the method, or with a method_missing. */
static int fx_may_convert(sp_RbVal v, const char *name) {
  if (!fx_is_fx_object(v)) return 0;
  FxClass *k = fx_lookup_class(v);
  return fx_find_method(k, sp_sym_intern(name)) || fx_find_method(k, sp_sym_intern("method_missing"));
}

/* The to_ary of an object of the program, or v: a block with two parameters,
   flat_map, <=> and transpose take the elements. */
static sp_RbVal fx_to_ary_of(sp_RbVal v) {
  if (!fx_may_convert(v, "to_ary")) return v;
  SP_GC_ROOT_RBVAL(v);
  sp_RbVal a = fx_try_convert_by(v, "to_ary", "Array", fx_is_array);
  return a.tag == SP_TAG_NIL ? v : a;
}

/* The objects of a with a to_ary as their Arrays, for flatten!: the runtime
   looks for an Array among the elements before it flattens. */
static void fx_ary_spread_objects(sp_PolyArray *a) {
  if (a->frozen) return;
  for (sp_int i = 0; i < a->len; i++) {
    if (!fx_is_fx_object(a->data[i])) continue;
    sp_RbVal v = fx_to_ary_of(a->data[i]);
    if (i < a->len && fx_is_array(v)) sp_PolyArray_set(a, i, v);
  }
}

static sp_RbVal fx_ary_transpose(sp_RbVal r) {
  sp_PolyArray *a = sp_PolyArray_dup(sp_poly_to_poly_array(r));
  SP_GC_ROOT(a);
  fx_ary_spread_objects(a);
  sp_PolyArray *out = sp_PolyArray_new();
  SP_GC_ROOT(out);
  sp_int m = -1;
  for (sp_int i = 0; i < a->len; i++) {
    sp_int n = sp_poly_set_operand(a->data[i])->len;
    if (m >= 0 && n != m)
      sp_raise_cls("IndexError", sp_sprintf("element size differs (%lld should be %lld)", (long long)n, (long long)m));
    m = n;
  }
  for (sp_int j = 0; j < m; j++) {
    sp_PolyArray *col = sp_PolyArray_new();
    sp_PolyArray_push(out, sp_box_poly_array(col));
    for (sp_int i = 0; i < a->len; i++) sp_PolyArray_push(col, sp_poly_arr_get(a->data[i], j));
  }
  return sp_box_poly_array(out);
}

/* union, intersection and difference of one Array or more, and | & - of
   one. Each operand converts as CRuby converts it, or raises TypeError. */
static sp_RbVal fx_ary_setop(sp_RbVal r, char op, int argc, sp_RbVal *argv) {
  sp_PolyArray *acc = sp_PolyArray_dup(sp_poly_to_poly_array(r));
  SP_GC_ROOT(acc);
  if (op == '|') acc = sp_PolyArray_uniq(acc);
  for (int i = 0; i < argc; i++) {
    sp_PolyArray *b = sp_poly_set_operand(argv[i]);
    acc = op == '|' ? sp_PolyArray_union(acc, b) : op == '&' ? sp_PolyArray_intersect(acc, b)
                                                           : sp_PolyArray_difference(acc, b);
  }
  return sp_box_poly_array(acc);
}

/* Array.new, Array.new(ary), Array.new(n), Array.new(n, v) and
   Array.new(n) { |i| }, as the AOT code makes them. A copy of ary ignores
   the block, as CRuby does. */
static int fx_array_class(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                            sp_RbVal *out) {
  FxClass *k = fx_class_value(r);
  if (k && k->cls_id < 0 && !strcmp(k->name, "Array") && FX_IS("try_convert"))
    return fx_try_convert_call(argc, argv, "to_ary", "Array", fx_is_array, out);
  if (!k || k->cls_id >= 0 || strcmp(k->name, "Array") || !FX_IS("new")) return 0;
  if (argc > 2) sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 0..2)", argc));
  /* (an object with a to_ary is an Array here, ahead of a size) */
  sp_RbVal from = argc == 1 && !fx_is_integer(argv[0]) ? fx_try_convert_by(argv[0], "to_ary", "Array", fx_is_array) : sp_box_nil();
  if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
  if (from.tag != SP_TAG_NIL) {
    *out = sp_box_poly_array(sp_PolyArray_dup(sp_poly_to_poly_array(from)));
    return 1;
  }
  sp_int n = argc ? sp_poly_arg_int_chk(argv[0]) : 0;
  if (n < 0) sp_raise_cls("ArgumentError", "negative array size");
  /* A block can break before a large Array fills. */
  sp_PolyArray *a = n <= (1 << 20) ? sp_PolyArray_new_cap(n) : sp_PolyArray_new();
  SP_GC_ROOT(a);
  *out = sp_box_poly_array(a);
  for (sp_int i = 0; i < n; i++) {
    sp_RbVal v = argc == 2 ? argv[1] : sp_box_nil();
    if (blk) {
      sp_RbVal iv = sp_box_int(i);
      v = fx_yield(blk, 1, &iv);
      if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
    }
    sp_PolyArray_push(a, v);
  }
  return 1;
}

/* The methods of Array with no block, and Array#fetch with one. Answers
   1 and sets *out when it handles the call. */
/* permutation(k = size), repeated_combination(k) and
   repeated_permutation(k): each row to the block, or an Enumerator over
   the rows of the runtime */
static int fx_array_permutation(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                                sp_RbVal *out) {
  SP_GC_ROOT_RBVAL(r);
  int perm = FX_IS("permutation");
  if (!perm && argc != 1) return 0;
  sp_int k = argc ? sp_poly_arg_int_chk(argv[0]) : sp_poly_length(r);
  sp_PolyArray *src = sp_poly_to_poly_array(r);
  SP_GC_ROOT(src);
  sp_PolyArray *rows = perm ? sp_PolyArray_permutation(src, k)
                     : FX_IS("repeated_combination") ? sp_PolyArray_repeated_combination(src, k)
                     : sp_PolyArray_repeated_permutation(src, k);
  SP_GC_ROOT(rows);
  if (blk) {
    for (sp_int i = 0; i < rows->len; i++) {
      fx_y1(blk, rows->data[i]);
      if (L.ctl != FX_CTL_NONE) return 1;
    }
    *out = r;
    return 1;
  }
  const char *m = argc ? sp_sprintf("%s(%lld)", name, (long long)k) : sp_sprintf("%s", name);
  SP_GC_ROOT_STR(m);
  sp_Enumerator *e = sp_Enumerator_new_from_items(rows);
  SP_GC_ROOT(e);
  sp_enum_with_src(e, r, m);
  *out = sp_box_obj(e, SP_BUILTIN_ENUMERATOR);
  return 1;
}

static int fx_array_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                           sp_RbVal *out) {
  if (r.tag == SP_TAG_CLASS) return fx_array_class(r, name, argc, argv, blk, out);
  if (!fx_is_array(r)) return 0;
  SP_GC_ROOT_RBVAL(r);
  if (blk) {
    /* fetch(i) { |i| }: the block answers for an index outside the Array */
    if (argc == 1 && FX_IS("fetch")) {
      sp_int n = sp_poly_length(r), i = sp_poly_arg_int_chk(argv[0]);
      if (i < 0) i += n;
      *out = i >= 0 && i < n ? sp_poly_arr_get(r, i) : fx_y1(blk, argv[0]);
      return 1;
    }
    if (argc <= 1 && (FX_IS("permutation") || FX_IS("repeated_combination") || FX_IS("repeated_permutation")))
      return fx_array_permutation(r, name, argc, argv, blk, out);
    return 0;
  }
  sp_PolyArray *w = NULL;
  SP_GC_ROOT(w);
  if (argc == 0) {
    if (FX_IS("empty?")) { *out = sp_box_bool(sp_poly_length(r) == 0); return 1; }
    if (FX_IS("count")) { *out = sp_box_int(sp_poly_length(r)); return 1; }
    /* each and each_with_index with no block: an Enumerator */
    if (FX_IS("each")) { *out = sp_box_obj(sp_Enumerator_new_from(r), SP_BUILTIN_ENUMERATOR); return 1; }
    if (FX_IS("each_with_index")) { *out = sp_box_obj(sp_Enumerator_new_ewi(r, 0), SP_BUILTIN_ENUMERATOR); return 1; }
    if (FX_IS("reverse_each")) {
      *out = sp_box_obj(sp_Enumerator_new_from_items(sp_poly_to_poly_array(sp_poly_reverse(r))), SP_BUILTIN_ENUMERATOR);
      return 1;
    }
    /* any?, all?, none? and one? with no block: the truthy elements */
    if (FX_IS("any?") || FX_IS("all?") || FX_IS("none?") || FX_IS("one?")) {
      sp_int n = 0, len = sp_poly_length(r);
      for (sp_int i = 0; i < len; i++) n += sp_poly_truthy(sp_poly_arr_get(r, i));
      *out = sp_box_bool(name[0] == 'a' && name[1] == 'n' ? n > 0 : name[0] == 'a' ? n == len : name[0] == 'n' ? n == 0 : n == 1);
      return 1;
    }
    if (FX_IS("entries")) { *out = sp_box_poly_array(sp_PolyArray_dup(sp_poly_to_poly_array(r))); return 1; }
    if (FX_IS("pop") || FX_IS("shift")) {
      sp_poly_array_recv(r, name, 1);
      *out = name[0] == 'p' ? sp_poly_pop(r) : sp_poly_shift(r);
      return 1;
    }
    if (FX_IS("sort")) { *out = sp_box_poly_array(sp_poly_sort(r)); return 1; }
    if (FX_IS("uniq")) { *out = sp_box_poly_array(sp_poly_uniq(r)); return 1; }
    if (FX_IS("flatten")) { *out = sp_box_poly_array(sp_poly_flatten(r)); return 1; }
    if (FX_IS("min")) { *out = sp_poly_min(r); return 1; }
    if (FX_IS("max")) { *out = sp_poly_max(r); return 1; }
    if (FX_IS("minmax")) {
      sp_PolyArray *p = sp_PolyArray_new();
      SP_GC_ROOT(p);
      sp_PolyArray_push(p, sp_poly_min(r));
      sp_PolyArray_push(p, sp_poly_max(r));
      *out = sp_box_poly_array(p);
      return 1;
    }
    if (FX_IS("transpose")) { *out = fx_ary_transpose(r); return 1; }
    if (FX_IS("sort!")) {
      w = sp_poly_array_recv(r, name, 1);
      sp_PolyArray_sort_bang(w);
      sp_poly_arr_writeback(r, w);
      *out = r;
      return 1;
    }
    /* the bang forms answer nil when nothing changes */
    if (FX_IS("compact!") || FX_IS("flatten!")) {
      w = sp_poly_array_recv(r, name, 1);
      if (name[0] == 'f') { SP_GC_ROOT(w); fx_ary_spread_objects(w); }
      sp_RbVal c = name[0] == 'c' ? sp_PolyArray_compact_bangq(w) : sp_PolyArray_flatten_bangq(w);
      sp_poly_arr_writeback(r, w);
      *out = c.tag == SP_TAG_NIL ? c : r;
      return 1;
    }
  }
  /* fetch_values(*indexes) without a block: fetch each index in turn */
  if (FX_IS("fetch_values")) {
    sp_PolyArray *out_a = sp_PolyArray_new();
    SP_GC_ROOT(out_a);
    for (int i = 0; i < argc; i++) {
      sp_RbVal v = fx_send(r, "fetch", 1, &argv[i]);
      sp_PolyArray_push(out_a, v);
    }
    *out = sp_box_poly_array(out_a);
    return 1;
  }
  /* shuffle, shuffle! and sample given random: draw from that Random */
  if (argc >= 1 && argc <= 2 && fx_is_hash(argv[argc - 1]) && argv[argc - 1].v.p == L.kwhash &&
      (FX_IS("shuffle") || FX_IS("shuffle!") || FX_IS("sample"))) {
    sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(argv[argc - 1]);
    sp_RbVal key = sp_box_sym(sp_sym_intern("random"));
    if (h->len != 1 || !sp_PolyPolyHash_has_key(h, key)) return 0;
    sp_Random *g = sp_poly_random_recv(sp_PolyPolyHash_get(h, key), name);
    if (FX_IS("sample")) *out = argc == 2 ? sp_poly_sample_n_r(r, sp_poly_arg_int_chk(argv[0]), g) : sp_poly_sample_r(r, g);
    else if (argc == 2) return 0;
    else if (FX_IS("shuffle")) *out = sp_poly_shuffle_r(r, g);
    else { sp_poly_shuffle_bang_r(r, g); *out = r; }
    return 1;
  }
  if (argc == 1) {
    sp_RbVal a = argv[0];
    /* an object of the program converts by its to_int */
    if ((FX_IS("[]") || FX_IS("slice")) && fx_is_fx_object(a)) {
      *out = sp_poly_arr_get(r, sp_poly_arg_int_chk(a));
      return 1;
    }
    if (FX_IS("[]") || FX_IS("slice")) { *out = sp_poly_index_poly(r, a); return 1; }
    if (FX_IS("at")) { *out = sp_poly_arr_get(r, sp_poly_arg_int_chk(a)); return 1; }
    if (FX_IS("member?")) { *out = sp_box_bool(sp_PolyArray_include(sp_poly_to_poly_array(r), a)); return 1; }
    if (FX_IS("index") || FX_IS("find_index") || FX_IS("rindex")) {
      *out = sp_box_oint(sp_poly_arr_index_val(r, a, name[0] == 'r'));
      return 1;
    }
    if (FX_IS("count")) { *out = sp_box_int(sp_poly_count_val(r, a)); return 1; }
    if (FX_IS("pop") || FX_IS("shift")) {
      sp_poly_array_recv(r, name, 1);
      *out = sp_poly_pop_any(r, a, name[0] == 's');
      return 1;
    }
    if (FX_IS("flatten")) { *out = sp_box_poly_array(sp_poly_flatten_d(r, sp_poly_arg_int_chk(a), 1)); return 1; }
    if (FX_IS("min")) { *out = sp_poly_arr_min_n(r, sp_poly_arg_int_chk(a)); return 1; }
    if (FX_IS("max")) { *out = sp_poly_arr_max_n(r, sp_poly_arg_int_chk(a)); return 1; }
    if (FX_IS("sample")) { *out = sp_poly_arr_sample_n(r, sp_poly_arg_int_chk(a)); return 1; }
    if (FX_IS("sum")) { *out = sp_poly_sum_seed(r, a); return 1; }
    if (FX_IS("replace") || FX_IS("initialize_copy")) {
      /* (the receiver as the argument: its elements, which replace would clear first) */
      *out = sp_poly_replace_any(r, a.tag == SP_TAG_OBJ && r.tag == SP_TAG_OBJ && a.v.p == r.v.p ? sp_poly_dup(a, 0) : a);
      return 1;
    }
    if (FX_IS("intersect?")) {
      sp_PolyArray *b = sp_poly_set_operand(a);
      SP_GC_ROOT(b);
      *out = sp_box_bool(sp_PolyArray_intersect_p(sp_poly_to_poly_array(r), b));
      return 1;
    }
    if (FX_IS("|") || FX_IS("&")) { *out = fx_ary_setop(r, name[0], 1, argv); return 1; }
    if (FX_IS("assoc") || FX_IS("rassoc")) {
      sp_PolyArray *p = sp_poly_to_poly_array(r);
      p = name[0] == 'a' ? sp_PolyArray_assoc(p, a) : sp_PolyArray_rassoc(p, a);
      *out = p ? sp_box_poly_array(p) : sp_box_nil();
      return 1;
    }
    if (FX_IS("delete")) {
      w = sp_poly_array_recv(r, name, 1);
      *out = sp_PolyArray_delete(w, a);
      sp_poly_arr_writeback(r, w);
      return 1;
    }
    if (FX_IS("flatten!")) {
      w = sp_poly_array_recv(r, name, 1);
      SP_GC_ROOT(w);
      if (sp_poly_arg_int_chk(a) != 0) fx_ary_spread_objects(w);
      sp_RbVal c = sp_PolyArray_flatten_bangq_depth(w, sp_poly_arg_int_chk(a));
      sp_poly_arr_writeback(r, w);
      *out = c.tag == SP_TAG_NIL ? c : r;
      return 1;
    }
  }
  if ((argc == 1 || argc == 2) && FX_IS("fetch")) {
    *out = sp_poly_fetch(r, argv[0], argc == 2, argc == 2 ? argv[1] : sp_box_nil());
    return 1;
  }
  /* a[x] = v on a frozen Array raises before the index converts, and an
     index with a to_int converts */
  if ((argc == 2 || argc == 3) && FX_IS("[]=")) {
    if (sp_poly_array_frozen(r)) sp_raise_frozen_array_at(r.v.p, r.cls_id);
    if (argc == 2 && fx_is_fx_object(argv[0])) {
      sp_RbVal args[2] = { sp_box_int(sp_poly_arg_int_chk(argv[0])), argv[1] };
      *out = fx_send(r, "[]=", 2, args);
      return 1;
    }
  }
  /* a[x] = v with an index of no kind the wrappers take: the TypeError of
     its conversion, as CRuby raises it */
  if (argc == 2 && FX_IS("[]=") && !fx_is_integer(argv[0]) && argv[0].tag != SP_TAG_FLT && !fx_is_range(argv[0]) &&
      !fx_is_fx_object(argv[0])) {
    if (argv[0].tag == SP_TAG_NIL) sp_raise_cls("TypeError", "no implicit conversion from nil to integer");
    sp_poly_arg_int_chk(argv[0]);
    return 0;
  }
  /* a[f] = v with a Float index truncates it */
  if (argc == 2 && FX_IS("[]=") && argv[0].tag == SP_TAG_FLT) {
    sp_RbVal args[2] = { sp_box_int(sp_poly_to_int_arg(argv[0])), argv[1] };
    *out = fx_send(r, "[]=", 2, args);
    return 1;
  }
  /* slice!(range) and slice!(f) with a Float index: the elements taken
     out, or nil for a start outside the Array. The table has
     slice!(start, len) and slice!(i) with an Integer. */
  if (argc == 1 && FX_IS("slice!") && argv[0].tag != SP_TAG_INT) {
    sp_poly_array_recv(r, name, 1);   /* FrozenError before any change */
    sp_int n = sp_poly_length(r), start, len, one = !fx_is_range(argv[0]);
    if (one) {
      start = sp_poly_arg_int_chk(argv[0]);
      len = 1;
    } else {
      const sp_Range *g = (const sp_Range *)argv[0].v.p;
      start = g->nobeg ? 0 : g->first;
      sp_int last = g->noend ? n - 1 : g->excl ? g->last - 1 : g->last;
      if (last < 0) last += n;
      if (start < 0) start += n;
      len = last - start + 1;
    }
    if (start < 0) start += n;
    if (start < 0 || start > n || len < 0 || (one && start >= n)) { *out = sp_box_nil(); return 1; }
    if (len > n - start) len = n - start;
    sp_PolyArray *taken = sp_PolyArray_new();
    SP_GC_ROOT(taken);
    for (sp_int i = start; i < start + len; i++) sp_PolyArray_push(taken, sp_poly_arr_get(r, i));
    sp_poly_splice(r, start, len, sp_box_poly_array(sp_PolyArray_new()));
    *out = one ? taken->data[0] : sp_box_poly_array(taken);
    return 1;
  }
  if (argc <= 1 && (FX_IS("permutation") || FX_IS("repeated_combination") || FX_IS("repeated_permutation")))
    return fx_array_permutation(r, name, argc, argv, NULL, out);
  /* pack(fmt, buffer: s): the bytes go after those of s */
  if (argc == 2 && FX_IS("pack") && fx_is_hash(argv[1]) && argv[1].v.p == L.kwhash) {
    sp_RbVal k = sp_box_sym(sp_sym_intern("buffer"));
    sp_RbVal buf = sp_PolyPolyHash_get(sp_poly_as_poly_poly_hash(argv[1]), k);
    SP_GC_ROOT_RBVAL(buf);
    *out = sp_poly_pack_buffer(r, argv[0], buf);
    return 1;
  }
  /* a[range] = v and a[start, len] = v: v converts by its to_ary, and the
     call answers v as it was */
  if (argc == 2 && FX_IS("[]=") && fx_is_range(argv[0])) {
    sp_poly_array_recv(r, name, 1);
    sp_poly_splice_range(r, *(sp_Range *)argv[0].v.p, sp_poly_ary_operand(argv[1]));
    *out = argv[1];
    return 1;
  }
  if (argc == 3 && FX_IS("[]=")) {
    sp_poly_array_recv(r, name, 1);
    sp_poly_splice(r, sp_poly_arg_int_chk(argv[0]), sp_poly_arg_int_chk(argv[1]), sp_poly_ary_operand(argv[2]));
    *out = argv[2];
    return 1;
  }
  /* fill(v), fill(v, start) and fill(v, start, len) with Integer or nil
     offsets: a nil start is 0, a nil length runs to the end */
  if (argc >= 1 && argc <= 3 && FX_IS("fill") && (argc < 2 || fx_is_int_or_nil(argv[1])) &&
      (argc < 3 || fx_is_int_or_nil(argv[2]))) {
    sp_oint start = argc >= 2 ? fx_oint(argv[1]) : sp_oint_nil();
    sp_oint len = argc == 3 ? fx_oint(argv[2]) : sp_oint_nil();
    *out = sp_poly_fill(r, argv[0], argc, start, len);
    return 1;
  }
  /* fill(v, range), and offsets given as Floats, which truncate */
  if (argc >= 2 && argc <= 3 && FX_IS("fill") && !fx_is_fx_object(argv[1])) {
    sp_int n = sp_poly_length(r);
    sp_oint start, len = sp_oint_nil();
    int frange = argc == 2 && argv[1].tag == SP_TAG_OBJ && argv[1].cls_id == SP_BUILTIN_FLOAT_RANGE;
    if (argc == 2 && (fx_is_range(argv[1]) || frange)) {
      /* the span of the Range over n elements, as CRuby's rb_range_beg_len
         reads it: a negative bound counts from the end, a start before
         the first element is RangeError, an end before the start fills
         nothing, and a length the Array cannot hold is ArgumentError */
      sp_int s, last;
      int max_end = 0;   /* an inclusive end of the largest Integer */
      if (frange) {
        const sp_FloatRange *g = (const sp_FloatRange *)argv[1].v.p;
        s = g->omitted & SP_FRANGE_NO_BEGIN ? 0 : (sp_int)g->first;
        last = g->omitted & SP_FRANGE_NO_END ? n - 1 : g->excl ? (sp_int)g->last - 1 : (sp_int)g->last;
      } else {
        const sp_Range *g = (const sp_Range *)argv[1].v.p;
        s = g->nobeg ? 0 : g->first;
        last = g->noend ? n - 1 : g->excl ? g->last - 1 : g->last;
        max_end = !g->noend && !g->excl && g->last == INT64_MAX;
      }
      if (s < 0) s += n;
      if (s < 0) sp_raise_cls("RangeError", sp_sprintf("%s out of range", sp_poly_inspect(argv[1])));
      /* CRuby 4.0.10: the end + 1 of such a Range does not wrap to an empty span */
      if (max_end) sp_raise_cls("ArgumentError", "argument too big");
      if (last < 0) last += n;
      sp_int span = (sp_int)((uint64_t)last - (uint64_t)s + 1);   /* wraps as CRuby's long does */
      if (span > INT64_MAX / 8) sp_raise_cls("ArgumentError", "argument too big");
      start = sp_oint_of(s);
      len = sp_oint_of(span < 0 ? 0 : span);
    } else {
      start = argv[1].tag == SP_TAG_NIL ? sp_oint_nil() : sp_oint_of(sp_poly_to_int_arg(argv[1]));
      if (argc == 3) len = argv[2].tag == SP_TAG_NIL ? sp_oint_nil() : sp_oint_of(sp_poly_to_int_arg(argv[2]));
    }
    *out = sp_poly_fill(r, argv[0], len.nil && argc == 2 ? 2 : 3, start, len);
    return 1;
  }
  /* with no argument, the table answers push, append, unshift, prepend
     and concat, and insert with an index only */
  if ((argc >= 1 && (FX_IS("push") || FX_IS("append"))) || (argc == 1 && FX_IS("<<"))) {
    w = sp_poly_array_recv(r, name, 1);
    for (int i = 0; i < argc; i++) sp_PolyArray_push(w, argv[i]);
    sp_poly_arr_writeback(r, w);
    *out = r;
    return 1;
  }
  if (argc >= 1 && (FX_IS("unshift") || FX_IS("prepend"))) {
    sp_poly_array_recv(r, name, 1);
    *out = sp_poly_insert_n(r, 0, fx_ary_args(argc, argv));
    return 1;
  }
  if (argc >= 2 && FX_IS("insert")) {
    sp_poly_array_recv(r, name, 1);
    *out = sp_poly_insert_n(r, sp_poly_arg_int_chk(argv[0]), fx_ary_args(argc - 1, argv + 1));
    return 1;
  }
  /* concat(*arrays): each operand is read before any append, as a.concat(a).
     An empty operand does not write to the receiver: a to_ary that freezes
     the receiver and gives no member raises nothing, as in CRuby */
  if (argc >= 1 && FX_IS("concat")) {
    w = sp_poly_array_recv(r, name, 1);
    sp_PolyArray *ops = sp_PolyArray_new();
    SP_GC_ROOT(ops);
    for (int i = 0; i < argc; i++) sp_PolyArray_push(ops, sp_box_poly_array(sp_PolyArray_dup(sp_poly_set_operand(argv[i]))));
    for (sp_int i = 0; i < ops->len; i++) {
      sp_PolyArray *op = (sp_PolyArray *)ops->data[i].v.p;
      if (op->len > 0) sp_PolyArray_append_all(w, op);
    }
    sp_poly_arr_writeback(r, w);
    *out = r;
    return 1;
  }
  /* union, intersection, difference, dig and values_at with arguments:
     the table has the form with none (dig: with one) */
  if (argc >= 1 && FX_IS("union")) { *out = fx_ary_setop(r, '|', argc, argv); return 1; }
  if (argc >= 1 && FX_IS("intersection")) { *out = fx_ary_setop(r, '&', argc, argv); return 1; }
  if (argc >= 1 && FX_IS("difference")) { *out = fx_ary_setop(r, '-', argc, argv); return 1; }
  if (argc >= 2 && FX_IS("dig")) {
    SP_GC_ROOT_RBVAL(r);
    *out = fx_dig_rest(sp_poly_dig_n(r, 1, argv), argc - 1, argv + 1);
    return 1;
  }
  if (argc >= 1 && FX_IS("values_at")) { *out = sp_poly_values_at_n(r, argc, argv); return 1; }
  /* zip(*others): a Range, an Enumerator or an object with an each of the
     program gives its first members, as many as the receiver has (it can be
     endless). With no element here, CRuby does not ask an operand that is no
     Array for each. */
  if (FX_IS("zip")) {
    sp_PolyArray *ops = fx_ary_args(argc, argv);
    SP_GC_ROOT(ops);
    sp_int n = sp_poly_length(r);
    for (sp_int i = 0; i < ops->len; i++) {
      sp_RbVal o = fx_to_ary_of(ops->data[i]);
      sp_PolyArray_set(ops, i, o);
      if (!n && !fx_is_array(o)) { sp_PolyArray_set(ops, i, sp_box_poly_array(sp_PolyArray_new())); continue; }
      if (fx_is_fx_object(o) || (!fx_is_array(o) && fx_find_hook(o, "each"))) {
        if (n > 0 && (!fx_check_respond_to(o, "each") ||
                      !sp_poly_truthy(fx_respond_to(o, sp_box_sym(sp_sym_intern("each")), sp_box_bool(0)))))
          sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (must respond to :each)", sp_poly_class_name(o)));
        w = fx_enum_first_n(o, n);
        if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
        sp_PolyArray_set(ops, i, sp_box_poly_array(w));
        continue;
      }
      if (!fx_is_range(o) && !(o.tag == SP_TAG_OBJ && o.cls_id == SP_BUILTIN_ENUMERATOR && o.v.p)) continue;
      w = sp_PolyArray_new();
      FxSeq s;
      sp_RbVal v;
      fx_seq_open(ops->data[i], &s);
      FX_SEQ_ROOT(s);
      while (w->len < n && fx_seq_next(&s, &v)) sp_PolyArray_push(w, v);
      sp_PolyArray_set(ops, i, sp_box_poly_array(w));
    }
    *out = sp_box_poly_array(sp_poly_zip_n(r, ops));
    return 1;
  }
  if (FX_IS("product")) { *out = sp_box_poly_array(sp_poly_product_n(r, fx_ary_args(argc, argv))); return 1; }
  return 0;
}

/* ---- the methods of a user object that the helpers above call ----

   The runtime calls each hook from any thread of the kernel, so the hook
   runs under the walker lock (FX_HOOKED). The part before the lock asks
   the hook of the kernel for a class of the kernel. */

/* The method name of the class of a user object, else NULL. v.v.p can be
   NULL: the runtime asks whether the class has the method. */
static FxMethod *fx_hook_method(sp_RbVal v, const char *name) {
  if (v.tag != SP_TAG_OBJ || v.cls_id < FX_CLS_BASE) return NULL;
  FxClass *k = fx_singletons ? fx_singleton_of(v, 0) : NULL;
  if (!k) k = fx_class_by_id(v.cls_id);
  return k ? fx_find_method(k, sp_sym_intern(name)) : NULL;
}

/* The answer of an implicit conversion (to_int, to_str ...) that a class has by
   method_missing: its respond_to_missing? says yes to the name, as a delegator
   does (ActiveSupport::Duration). 0 for a class with none. */
static int fx_hook_missing(sp_RbVal v, const char *name, sp_RbVal *out) {
  if (v.tag != SP_TAG_OBJ || v.cls_id < FX_CLS_BASE || !v.v.p || !fx_hook_method(v, "respond_to_missing?") ||
      !fx_hook_method(v, "method_missing"))
    return 0;
  return fx_check_funcall(v, name, 0, NULL, out);
}

/* a <=> b, for sort, min, max and their kin with no block. With no <=> in
   the program, the default of Object: 0 for the same object, else nil. */
static sp_int fx_hook_cmp_u(sp_RbVal a, sp_RbVal b, sp_bool *comparable) {
  FxMethod *m = fx_hook_method(a, "<=>");
  *comparable = !m && a.tag == b.tag && a.v.p == b.v.p;
  /* Object#<=> is 0 also for an == of the program that answers true */
  FxMethod *eq = m || *comparable || !a.v.p ? NULL : fx_hook_method(a, "==");
  if (eq) {
    SP_GC_ROOT_RBVAL(a);
    SP_GC_ROOT_RBVAL(b);
    *comparable = sp_poly_truthy(fx_invoke(eq, a, 1, &b));
  }
  if (!m || !a.v.p) return 0;
  SP_GC_ROOT_RBVAL(a);
  SP_GC_ROOT_RBVAL(b);
  sp_RbVal c = fx_class_cmp_int(fx_invoke(m, a, 1, &b));
  *comparable = c.tag == SP_TAG_INT;
  return *comparable ? c.v.i : 0;
}

/* The <=> that the script gives a class of the kernel; *found says whether there is one. */
static sp_int fx_script_cmp_u(sp_RbVal a, sp_RbVal b, sp_bool *comparable, sp_bool *found) {
  sp_RbVal c = fx_script_binop_u("<=>", a, b, found);
  if (!*found) return 0;
  c = fx_class_cmp_int(c);
  *comparable = c.tag == SP_TAG_INT;
  return *comparable ? c.v.i : 0;
}

static sp_int fx_hook_cmp(sp_RbVal a, sp_RbVal b, sp_bool *comparable) {
  if (a.tag == SP_TAG_OBJ && a.v.p && fx_kernel_cls(a.cls_id)) {
    sp_bool found = FALSE;
    sp_int own;
    FX_HOOKED(own = fx_script_cmp_u(a, b, comparable, &found));
    if (found) return own;
    if (fx_kernel_hooks.cmp) return fx_kernel_hooks.cmp(a, b, comparable);
  }
  sp_int r;
  FX_HOOKED(r = fx_hook_cmp_u(a, b, comparable));
  return r;
}

/* to_ary and to_a: the Array, or nil for a class with no such method. To
   the question with no object, to_ary answers true for a class with it. */
static sp_RbVal fx_hook_to_ary_u(sp_RbVal v) {
  FxMethod *m = fx_hook_method(v, "to_ary");
  sp_RbVal r;
  if (!m) return fx_hook_missing(v, "to_ary", &r) ? r : sp_box_nil();
  if (!v.v.p) return sp_box_bool(1);
  SP_GC_ROOT_RBVAL(v);
  return fx_invoke(m, v, 0, NULL);
}

static sp_RbVal fx_hook_to_ary(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && fx_kernel_cls(v.cls_id) && fx_kernel_hooks.to_ary)
    return fx_kernel_hooks.to_ary(v);
  sp_RbVal r;
  FX_HOOKED(r = fx_hook_to_ary_u(v));
  return r;
}

/* Whether v answers a public to_ary, which Array#== asks of an operand that
   is no Array (sp_obj_has_to_ary_fn). It does not call to_ary. */
static int fx_hook_has_to_ary(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && fx_kernel_cls(v.cls_id))
    return fx_kernel_hooks.has_to_ary ? fx_kernel_hooks.has_to_ary(v) : 0;
  int r;
  SP_GC_ROOT_RBVAL(v);
  FX_HOOKED(r = fx_responds_to_conv(v, "to_ary"));
  return r;
}

static sp_RbVal fx_hook_to_a_u(sp_RbVal v) {
  if (!v.v.p) return sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  FxMethod *m = fx_hook_method(v, "to_a");
  if (m) return fx_invoke(m, v, 0, NULL);
  if (!fx_is_a(v, fx_builtin("Enumerable")) || !fx_check_respond_to(v, "to_a") ||
      !sp_poly_truthy(fx_respond_to(v, sp_box_sym(sp_sym_intern("to_a")), sp_box_bool(1))))
    return sp_box_nil();
  /* (a call by name finds no method of Enumerable on an object under BasicObject or String) */
  sp_RbVal r;
  if ((fx_basic_only(v, "to_a") || fx_is_string(v)) && fx_enum_core_of(v, "to_a", 0, NULL, NULL, &r, 1)) return r;
  return fx_send(v, "to_a", 0, NULL);
}

static sp_RbVal fx_hook_to_a(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && fx_kernel_cls(v.cls_id) && fx_kernel_hooks.to_a)
    return fx_kernel_hooks.to_a(v);
  sp_RbVal r;
  FX_HOOKED(r = fx_hook_to_a_u(v));
  return r;
}

/* to_int and to_str, for an implicit conversion of an argument. A to_int
   that answers no Integer raises the TypeError of CRuby, which names the
   method and the class of its answer. */
static sp_int fx_hook_to_int_u(int cls_id, void *p, int *ok) {
  sp_RbVal v = sp_box_obj(p, cls_id);
  FxMethod *m = fx_hook_method(v, "to_int");
  *ok = 0;
  SP_GC_ROOT_RBVAL(v);
  sp_RbVal i;
  if (m) i = fx_invoke(m, v, 0, NULL);
  else if (!fx_hook_missing(v, "to_int", &i)) return 0;
  if (i.tag != SP_TAG_INT && L.ctl == FX_CTL_NONE) {
    SP_GC_ROOT_RBVAL(i);
    if (fx_is_integer(i)) sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
    const char *c = sp_poly_class_name(v);
    SP_GC_ROOT_STR(c);
    sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Integer (%s#to_int gives %s)", c, c, sp_poly_class_name(i)));
  }
  *ok = i.tag == SP_TAG_INT;
  return *ok ? i.v.i : 0;
}

static sp_int fx_hook_to_int(int cls_id, void *p, int *ok) {
  if (fx_kernel_cls(cls_id) && fx_kernel_hooks.to_int) return fx_kernel_hooks.to_int(cls_id, p, ok);
  sp_int r;
  FX_HOOKED(r = fx_hook_to_int_u(cls_id, p, ok));
  return r;
}

/* As in sp_obj_to_str_sw, a NULL receiver is a class probe. An actual
   receiver can also have a singleton to_str. */
static sp_RbVal fx_hook_to_str_u(int cls_id, void *p, int *found) {
  sp_RbVal v = sp_box_obj(p, cls_id);
  FxMethod *m = p ? fx_find_method(fx_lookup_class(v), sp_sym_intern("to_str")) : fx_hook_method(v, "to_str");
  *found = m != NULL;
  if (m && !p) return sp_box_bool(1);
  SP_GC_ROOT_RBVAL(v);
  sp_RbVal s;
  if (m) s = fx_invoke(m, v, 0, NULL);
  else if (!(*found = fx_hook_missing(v, "to_str", &s))) return sp_box_nil();
  SP_GC_ROOT_RBVAL(s);
  return sp_str_cmp_conv(s, v) ? s : sp_box_nil();
}

static sp_RbVal fx_hook_to_str(int cls_id, void *p, int *found) {
  if (cls_id < 0) { *found = 1; return sp_box_nil(); }   /* (Array#join asks whether there can be one) */
  if (fx_kernel_cls(cls_id) && fx_kernel_hooks.to_str) return fx_kernel_hooks.to_str(cls_id, p, found);
  sp_RbVal r;
  FX_HOOKED(r = fx_hook_to_str_u(cls_id, p, found));
  return r;
}

/* A class or module with a singleton to_str or to_path, for a Class value in
   a String or path slot (sp_poly_arg_str_chk_slow, sp_poly_arg_path_slow):
   found is 0 for a class with none. */
static sp_RbVal fx_hook_class_conv_u(sp_Class c, const char *name, int *found) {
  sp_RbVal v = sp_box_class(c);
  FxClass *k = fx_class_value(v);
  FxMethod *m = k ? fx_find_smethod(k, sp_sym_intern(name)) : NULL;
  *found = m != NULL;
  if (!m) return sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  return fx_invoke(m, v, 0, NULL);
}

static sp_RbVal fx_hook_class_to_str(sp_Class c, int *found) {
  sp_RbVal r;
  FX_HOOKED(r = fx_hook_class_conv_u(c, "to_str", found));
  return r;
}

static sp_RbVal fx_hook_class_to_path(sp_Class c, int *found) {
  sp_RbVal r;
  FX_HOOKED(r = fx_hook_class_conv_u(c, "to_path", found));
  return r;
}

/* A class with a to_s or an inspect of the program, where the runtime
   prints a Class value ("#{k}", p k, [k].join): found is 0 for a class with
   none, which prints its name. */
static sp_RbVal fx_hook_class_text(sp_Class c, const char *name, int *found) {
  sp_RbVal v = sp_box_class(c), r = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  FX_HOOKED({
    FxClass *k = fx_class_value(v);
    int undef;
    FxMethod *m = k ? fx_module_method(k, sp_sym_intern(name), &undef) : NULL;
    *found = m != NULL;
    if (m) r = fx_invoke(m, v, 0, NULL);
    /* a to_s that returns no String leaves the text of Object#to_s, and an
       inspect that returns none is converted with to_s */
    if (m && !fx_is_string(r))
      r = name[0] == 'i' ? sp_poly_to_s_box(r)
                         : sp_box_str_new(sp_sprintf("#<%s:0x%016llx>", k->is_module ? "Module" : "Class",
                                                     (unsigned long long)(uintptr_t)k));
  });
  return r;
}

static sp_RbVal fx_hook_class_to_s(sp_Class c, int *found) { return fx_hook_class_text(c, "to_s", found); }
static sp_RbVal fx_hook_class_inspect(sp_Class c, int *found) { return fx_hook_class_text(c, "inspect", found); }

/* The == of a class or module that the program defines, for the searches and
   comparisons of an Array or a Hash (sp_class_eq_fn). The same class is
   equal to itself with no call, as in CRuby. */
static int fx_hook_class_eq(sp_RbVal a, sp_RbVal b, sp_bool *eq) {
  int found = 0;
  FX_HOOKED({
    FxClass *k = fx_class_value(a);
    int undef = 0;
    if (k && k != fx_class_value(b) && (fx_module_method(k, sp_sym_intern("=="), &undef) || undef)) {
      SP_GC_ROOT_RBVAL(a);
      SP_GC_ROOT_RBVAL(b);
      *eq = sp_poly_truthy(fx_send(a, "==", 1, &b));
      found = 1;
    }
  });
  return found;
}

/* The answer of a class's <=> as sort reads it (rb_cmpint): nil stays nil, an Integer or a Bignum by its sign, any
   other value by its > 0 and < 0 (a Float, a Rational; a NaN is 0), which raises for a value with no such order. */
static sp_RbVal fx_class_cmp_int(sp_RbVal c) {
  if (c.tag == SP_TAG_NIL) return c;
  if (c.tag == SP_TAG_INT) return sp_box_int((c.v.i > 0) - (c.v.i < 0));
  if (c.tag == SP_TAG_BIGINT) return sp_box_int(sp_bigint_sign((sp_Bigint *)c.v.p));
  SP_GC_ROOT_RBVAL(c);
  sp_RbVal zero = sp_box_int(0);
  if (sp_poly_truthy(fx_send(c, ">", 1, &zero))) return sp_box_int(1);
  if (sp_poly_truthy(fx_send(c, "<", 1, &zero))) return sp_box_int(-1);
  return sp_box_int(0);
}

/* Class or Module comparison (sp_class_cmp_fn): a singleton <=> of the class
   or module comes first, then a reopened Class/Module#<=>, then Module#<=>
   (subclass and ancestor ordering). A <=> that an undef removed is sent as a
   call: NoMethodError, or the method_missing of the class. */
static sp_RbVal fx_hook_class_cmp_u(sp_RbVal a, sp_RbVal b) {
  FxClass *ka = fx_class_value(a);
  if (!ka) return sp_box_nil();
  sp_sym cmp = sp_sym_intern("<=>");
  FxMethod *m = fx_find_smethod(ka, cmp);
  int undef = 0;
  if (!m) {
    undef = fx_undef_in(ka, cmp, 1);
    if (!undef) {
      m = fx_find_method(fx_lookup_class(a), cmp);
      undef = !m && fx_undef_in(fx_lookup_class(a), cmp, 0);
    }
  }
  if (m || undef) {
    SP_GC_ROOT_RBVAL(a);
    SP_GC_ROOT_RBVAL(b);
    return fx_class_cmp_int(m ? fx_invoke(m, a, 1, &b) : fx_send(a, "<=>", 1, &b));
  }
  FxClass *kb = fx_class_value(b);
  if (!kb) return sp_box_nil();
  if (ka == kb) return sp_box_int(0);
  if (fx_class_inherits(ka, kb)) return sp_box_int(-1);
  if (fx_class_inherits(kb, ka)) return sp_box_int(1);
  return sp_box_nil();
}

static sp_RbVal fx_hook_class_cmp(sp_RbVal a, sp_RbVal b) {
  if (a.tag == SP_TAG_CLASS && fx_kernel_cls(a.cls_id) &&
      (b.tag != SP_TAG_CLASS || fx_kernel_cls(b.cls_id) || b.cls_id < 0) &&
      fx_kernel_hooks.class_cmp) {
    sp_RbVal r = fx_kernel_hooks.class_cmp(a, b);
    SP_GC_ROOT_RBVAL(r);
    return fx_class_cmp_int(r);
  }
  sp_RbVal r;
  FX_HOOKED(r = fx_hook_class_cmp_u(a, b));
  return r;
}

static const char *fx_conv_name(sp_RbVal v);   /* iter.c */
/* to_path, for a path argument (sp_poly_arg_path): NULL for a class with
   no to_path, which then takes to_str. */
static const char *fx_hook_to_path_u(int cls_id, void *p) {
  sp_RbVal v = sp_box_obj(p, cls_id);
  FxMethod *m = fx_hook_method(v, "to_path");
  SP_GC_ROOT_RBVAL(v);
  sp_RbVal s;
  if (m) s = fx_invoke(m, v, 0, NULL);
  else if (!fx_hook_missing(v, "to_path", &s)) return NULL;
  if (!fx_is_string(s)) sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into String", fx_conv_name(s)));
  return sp_poly_recv_s(s, "to_path");
}

static const char *fx_hook_to_path(int cls_id, void *p) {
  if (fx_kernel_cls(cls_id) && fx_kernel_hooks.to_path) return fx_kernel_hooks.to_path(cls_id, p);
  const char *r;
  FX_HOOKED(r = fx_hook_to_path_u(cls_id, p));
  return r;
}

/* The conversions of a program object that the runtime asks for by number
   (sp_obj_conv): 0 to_int, 1 to_i, 2 to_f, 3 to_str, 4 to_f of a Numeric
   of the program (TypeError when it has none), 5 to_hash, 8 to_r. Returns 0
   when the class defines none; with out, the result of the call. For 8 with
   NULL out, returns 1 for a public to_r with default respond_to? and 2 when
   visibility, respond_to? or method_missing needs row 11. 10 and 11 check a
   public to_hash or to_r, and 13 checks a public to_str (String#==; 2 yes,
   -1 no), calling none of the converters. */
static int fx_hook_conv_u(int cls_id, void *p, int which, sp_RbVal *out) {
  static const char *const names[] = { "to_int", "to_i", "to_f", "to_str", "to_f", "to_hash" };
  sp_RbVal v = (which == 13 && cls_id == -1) ? *(const sp_RbVal *)p : sp_box_obj(p, cls_id);
  SP_GC_ROOT_RBVAL(v);
  if (which == 10) return fx_responds_to_conv(v, "to_hash");
  if (which == 11) return fx_responds_to_conv(v, "to_r");
  if (which == 13) return fx_responds_to_conv(v, "to_str") ? 2 : -1;
  if (which == 8) {
    FxMethod *m = fx_hook_method(v, "to_r");
    if (!m && !fx_hook_method(v, "method_missing")) return 0;
    if (!out) return (m && m->vis == FX_VIS_PUBLIC && !fx_hook_method(v, "respond_to?")) ? 1 : 2;
    return fx_check_funcall(v, "to_r", 0, NULL, out);
  }
  if (which == 4 && !fx_is_a(v, fx_builtin("Numeric"))) return 0;
  FxMethod *m = fx_hook_method(v, names[which]);
  if (!m && which == 4)
    sp_raise_cls("TypeError", sp_sprintf("can't convert %s into Float", sp_poly_class_name(v)));
  if (!m) {
    /* the implicit ones by method_missing too */
    sp_RbVal r;
    if ((which != 0 && which != 3 && which != 5) || !fx_hook_missing(v, names[which], &r)) return 0;
    if (out) *out = r;
    return 1;
  }
  if (out) *out = fx_invoke(m, v, 0, NULL);
  return 1;
}

static int fx_hook_conv(int cls_id, void *p, int which, sp_RbVal *out) {
  /* A direct boxed integer request can also reach the compiled host's
     implicit conversion. A presence-only probe must never invoke it. */
  if (which == SP_CONV_TO_INT && out && fx_kernel_cls(cls_id) && fx_kernel_hooks.to_int) {
    int ok = 0;
    sp_int n = fx_kernel_hooks.to_int(cls_id, p, &ok);
    if (ok) *out = sp_box_int(n);
    return ok;
  }
  if (which < 0 || (which > 5 && which != 8 && which != 10 && which != 11 && which != 13) ||
      (cls_id >= 0 && fx_kernel_cls(cls_id))) return 0;
  int r;
  FX_HOOKED(r = fx_hook_conv_u(cls_id, p, which, out));
  return r;
}

static void fx_array_init(void) {
  sp_obj_conv_fn = fx_hook_conv;
  /* the <=> hook has a library twin from spinel 268fb1885 on (FX_HOOK_LIB, Makefile) */
#ifdef FX_HOOK_LIB
  SP_INSTALL_HOOK(sp_obj_cmp_hook, fx_hook_cmp);
#else
  sp_obj_cmp_hook = fx_hook_cmp;
#endif
  sp_obj_to_ary_fn = fx_hook_to_ary;
  sp_obj_has_to_ary_fn = fx_hook_has_to_ary;
  sp_obj_to_a_fn = fx_hook_to_a;
  sp_obj_to_int_fn = fx_hook_to_int;
  sp_obj_to_str_fn = fx_hook_to_str;
  sp_class_user_to_str_fn = fx_hook_class_to_str;
  sp_class_user_to_path_fn = fx_hook_class_to_path;
  sp_class_user_to_s_fn = fx_hook_class_to_s;
  sp_class_user_inspect_fn = fx_hook_class_inspect;
  sp_class_eq_fn = fx_hook_class_eq;
  sp_class_cmp_fn = fx_hook_class_cmp;
  sp_obj_to_path_fn = fx_hook_to_path;
  sp_bm_desc_fn = fx_method_desc_hook;
}

#undef FX_IS
