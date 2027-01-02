/* lib/sp_open_eq.c -- the compares of a container's members for a program
   that reopens the == of Integer, Float, Symbol, nil, true, false or Range.

   lib/sp_poly_cold.c and spinel_rt.h compare such members by value. These
   ask the program's ==, after the identity test CRuby's rb_equal makes
   first; each is the function of the like name there with that compare. The
   generated C calls them only in such a program (lib/sp_open_eq.h), so in
   an object of their own they change nothing for another one, which does
   not link them; but for sp_open_own_eq, which any program runs for the
   Array#== or Hash#== of a subclass with an == of its own. */
/* the header as a host, as lib/sp_poly_cold.c includes it: the symbol and
   class-name tables are the program's, reached through its hooks */
#define SPINEL_EXT_HOST 1
#include "sp_compat.h"
#undef SP_CONSTRUCTOR
#define SP_CONSTRUCTOR SP_UNUSED
#define sp_sym_to_s sp_poly_cold_sym_to_s
#define sp_class_to_s sp_poly_cold_class_to_s
#define sp_sym_intern sp_poly_cold_sym_intern
#define sp_sym_intern_n sp_poly_cold_sym_intern_n
#include "spinel_rt.h"
#define SP_OPEN_EQ_LIB 1
#include "sp_open_eq.h"

/* May v's == be one the program reopens, or a container's, whose members' is? */
static inline int sp_open_asks(sp_RbVal v) {
  switch (v.tag) {
    case SP_TAG_INT: return sp_prim_eq_open & SP_OPEN_EQ_INT;
    case SP_TAG_FLT: return sp_prim_eq_open & SP_OPEN_EQ_FLT;
    case SP_TAG_SYM: return sp_prim_eq_open & SP_OPEN_EQ_SYM;
    case SP_TAG_NIL: return sp_prim_eq_open & SP_OPEN_EQ_NIL;
    case SP_TAG_BOOL: return sp_prim_eq_open & SP_OPEN_EQ_BOOL;
    case SP_TAG_OBJ: return v.cls_id != SP_BUILTIN_STRBUF;
    default: return 1;
  }
}
/* Are the members of a, an Integer, Float or Symbol Array (nil among them), of no class the program reopens? */
static int sp_open_plain_array(sp_RbVal a) {
  if (a.tag != SP_TAG_OBJ) return 0;
  int el = a.cls_id == SP_BUILTIN_INT_ARRAY ? SP_OPEN_EQ_INT : a.cls_id == SP_BUILTIN_FLT_ARRAY ? SP_OPEN_EQ_FLT :
           a.cls_id == SP_BUILTIN_SYM_ARRAY ? SP_OPEN_EQ_SYM : 0;
  return el && !(sp_prim_eq_open & (el | SP_OPEN_EQ_NIL));
}
/* ...so that a search of a for v asks no such ==? (A number's own == asks v's where v is no number.) */
static int sp_open_plain_search(sp_RbVal a, sp_RbVal v) { return !sp_open_asks(v) && sp_open_plain_array(a); }
/* The same Integer, Symbol, Float, true, false or nil is equal before any ==
   runs, as the same object is; another one asks the class's ==. */
sp_bool sp_open_rb_equal(sp_RbVal a, sp_RbVal b) {
  if (a.tag == b.tag) {
    if (a.tag == SP_TAG_NIL) return TRUE;
    if (a.tag == SP_TAG_BOOL && a.v.b == b.v.b) return TRUE;
    if ((a.tag == SP_TAG_INT || a.tag == SP_TAG_SYM) && a.v.i == b.v.i) return TRUE;
    if (a.tag == SP_TAG_FLT && memcmp(&a.v.f, &b.v.f, sizeof a.v.f) == 0) return TRUE;
    if (a.tag == SP_TAG_CLASS && sp_class_eq(sp_unbox_class(a), sp_unbox_class(b))) return TRUE;
    if (a.tag == SP_TAG_OBJ && a.cls_id == b.cls_id && a.v.p && a.v.p == b.v.p) return TRUE;
  }
  if (!sp_open_asks(a) && !sp_open_asks(b)) return sp_poly_rb_equal(a, b);
  /* (a number whose own == is the builtin's asks another kind's, `:a == 1`) */
  if (SP_UNLIKELY(b.tag == SP_TAG_SYM || b.tag == SP_TAG_BOOL) && (a.tag == SP_TAG_INT || a.tag == SP_TAG_FLT) && !sp_open_asks(a)) {
    sp_RbVal t = a; a = b; b = t;
  }
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  if (a.tag == SP_TAG_INT || a.tag == SP_TAG_FLT || a.tag == SP_TAG_SYM || a.tag == SP_TAG_NIL || a.tag == SP_TAG_BOOL)
    return sp_poly_truthy(sp_poly_eq_value(a, b, 0));
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_RANGE) {
    sp_RbVal u;
    if (sp_poly_user_cmp("==", a, b, &u)) return sp_poly_truthy(u);
  }
  sp_bool r;
  if (sp_open_container_eq(a, b, &r)) return r;
  return sp_poly_rb_equal(a, b);
}

static sp_bool sp_open_hash_ident(sp_RbVal h) {
  return h.cls_id == SP_BUILTIN_POLY_POLY_HASH ? ((sp_PolyPolyHash *)h.v.p)->ident
       : h.cls_id == SP_BUILTIN_SYM_POLY_HASH  ? ((sp_SymPolyHash *)h.v.p)->ident : FALSE;
}
/* a's pairs, by its keys before the first ==, which may change a */
static sp_bool sp_open_hash_pairs_in(sp_RbVal a, sp_RbVal b) {
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  sp_RbVal k = sp_box_nil(), va = sp_box_nil(), vb = sp_box_nil();
  SP_GC_ROOT_RBVAL(k); SP_GC_ROOT_RBVAL(va); SP_GC_ROOT_RBVAL(vb);
  int SP_CLEANUP(sp_hash_iter_leave) mark = sp_poly_recur_push(SP_POLY_RECUR_HASH_ITER, a.v.p, NULL);
  sp_hash_cursor cur = {0};
  SP_GC_ROOT(cur.hashes);
  sp_PolyArray *ks = sp_hash_snapshot_begin(a, &cur);
  SP_GC_ROOT(ks);
  for (sp_int i = 0; i < sp_PolyArray_length(ks); i++) {
    k = ks->data[i];
    if (!sp_hash_snapshot_value(a, &cur, k, &va)) continue;
    sp_bool found = FALSE;
    vb = sp_poly_hash_probe(b, k, &found);
    if (!found || !sp_open_rb_equal(va, vb)) return FALSE;
  }
  return TRUE;
}
/* Two Arrays, two Hashes or two OpenStructs: 1, and whether they are equal in
   *eq. A == the program defines on the class (or on a subclass of it) is
   asked first, as sp_poly_eq_slow does, but not for `own`, that =='s super. */
static int sp_open_container_eq_by(sp_RbVal a, sp_RbVal b, sp_bool *eq, int own) {
  a = sp_arr_res(a); b = sp_arr_res(b);
  if (a.tag != SP_TAG_OBJ || b.tag != SP_TAG_OBJ || (!own && sp_open_plain_array(a) && sp_open_plain_array(b))) return 0;
  { sp_RbVal u; if (a.cls_id == SP_BUILTIN_OPENSTRUCT && !own && sp_poly_is_user_obj(b) && sp_poly_user_cmp("==", a, b, &u)) { *eq = sp_poly_truthy(u); return 1; } }
  sp_ostruct_sub_pair(&a, &b);
  int ary = sp_poly_is_array_kind(a.cls_id) && sp_poly_is_array_kind(b.cls_id);
  int hash = !ary && sp_poly_is_hash_kind(a.cls_id) && sp_poly_is_hash_kind(b.cls_id);
  if (!ary && !hash && !(a.cls_id == SP_BUILTIN_OPENSTRUCT && b.cls_id == SP_BUILTIN_OPENSTRUCT)) return 0;
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  { sp_RbVal u; if (!own && sp_poly_user_cmp("==", a, b, &u)) { *eq = sp_poly_truthy(u); return 1; } }
  if (!a.v.p || !b.v.p || a.v.p == b.v.p) { *eq = a.v.p == b.v.p; return 1; }
  if (!ary && !hash) { *eq = sp_open_OpenStruct_eq((sp_OpenStruct *)a.v.p, (sp_OpenStruct *)b.v.p); return 1; }
  if (sp_poly_length(a) != sp_poly_length(b) || (hash && sp_open_hash_ident(a) != sp_open_hash_ident(b))) { *eq = FALSE; return 1; }
  if (sp_poly_recur_seen(SP_POLY_RECUR_EQ, a.v.p, b.v.p)) { *eq = TRUE; return 1; }
  int mark = sp_poly_recur_push(SP_POLY_RECUR_EQ, a.v.p, b.v.p);
  sp_bool r = TRUE;
  if (hash) r = sp_poly_length(a) == 0 || sp_open_hash_pairs_in(a, b);
  else for (sp_int i = 0; r && i < sp_poly_length(a); i++)   /* (an == that leaves the two of different lengths makes them unequal) */
    r = sp_open_rb_equal(sp_poly_arr_get(a, i), sp_poly_arr_get(b, i)) && sp_poly_length(a) == sp_poly_length(b);
  sp_poly_recur_pop(mark);
  *eq = r;
  return 1;
}
int sp_open_container_eq(sp_RbVal a, sp_RbVal b, sp_bool *eq) { return sp_open_container_eq_by(a, b, eq, 0); }
/* Array#== and Hash#== of a: an object that converts to one is asked `b == a`, as sp_poly_eq_slow does. (A nil a, that of
   a variable of such a class, is compared as nil where the program reopens no == above.) */
sp_bool sp_open_own_eq(sp_RbVal a, sp_RbVal b) {
  sp_bool r;
  sp_RbVal u;
  if (a.tag == SP_TAG_NIL && !(sp_prim_eq_open & SP_OPEN_EQ_NIL)) return sp_poly_eq(a, b);
  if (sp_open_container_eq_by(a, b, &r, 1)) return r;
  if (a.tag != SP_TAG_OBJ || !sp_poly_is_user_obj(b) || !b.v.p) return FALSE;
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  int conv = sp_poly_is_array_kind(a.cls_id)
    ? sp_obj_to_ary_fn && sp_obj_to_ary_fn((sp_RbVal){ .tag = SP_TAG_OBJ, .cls_id = b.cls_id }).tag == SP_TAG_BOOL
    : sp_obj_conv_fn && sp_obj_conv_fn((int)b.cls_id, b.v.p, 10, NULL);
  return conv && sp_poly_user_cmp("==", b, a, &u) && sp_poly_truthy(u);
}
static sp_bool sp_open_boxed_eq(void *a, void *b, int cls) {
  sp_bool r = FALSE;
  if (!a || !b) return a == b;
  sp_open_container_eq(sp_box_obj(a, cls), sp_box_obj(b, cls), &r);
  return r;
}
sp_bool sp_open_PolyArray_eq(sp_PolyArray *a, sp_PolyArray *b) { return sp_open_boxed_eq(a, b, SP_BUILTIN_POLY_ARRAY); }
sp_bool sp_open_StrPolyHash_eq(sp_StrPolyHash *a, sp_StrPolyHash *b) { return sp_open_boxed_eq(a, b, SP_BUILTIN_STR_POLY_HASH); }
sp_bool sp_open_SymPolyHash_eq(sp_SymPolyHash *a, sp_SymPolyHash *b) { return sp_open_boxed_eq(a, b, SP_BUILTIN_SYM_POLY_HASH); }
sp_bool sp_open_PolyPolyHash_eq(sp_PolyPolyHash *a, sp_PolyPolyHash *b) { return sp_open_boxed_eq(a, b, SP_BUILTIN_POLY_POLY_HASH); }
sp_bool sp_open_OpenStruct_eq(sp_OpenStruct *a, sp_OpenStruct *b) {
  SP_GC_ROOT(a); SP_GC_ROOT(b);
  if (a == b) return TRUE;
  if (!a || !b || !a->tbl || !b->tbl) return FALSE;
  return sp_open_SymPolyHash_eq(a->tbl, b->tbl);
}
sp_bool sp_open_PolyArray_eq_typed(sp_PolyArray *a, void *tp, int kind) {
  if (!a || !tp) return FALSE;
  SP_GC_ROOT(a); SP_GC_ROOT(tp);
  tp = sp_typed_to_poly(tp, kind);
  return sp_open_PolyArray_eq(a, (sp_PolyArray *)tp);
}

sp_oint sp_open_items_index(sp_PolyArray *a, sp_RbVal v) {
  SP_GC_ROOT(a); SP_GC_ROOT_RBVAL(v);
  for (sp_int i = 0; a && i < a->len; i++) if (sp_open_rb_equal(a->data[i], v)) return sp_oint_of(i);
  return sp_oint_nil();
}
sp_int sp_open_PolyArray_rindex(sp_PolyArray *a, sp_RbVal v) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("rindex");
  SP_GC_ROOT(a); SP_GC_ROOT_RBVAL(v);
  for (sp_int i = a->len - 1; i >= 0 && i < a->len; i--) {   /* (an == that shrinks the array below i ends the search) */
    if (sp_open_rb_equal(a->data[i], v)) return i;
  }
  return -1;
}
sp_oint sp_open_arr_index_val(sp_RbVal a, sp_RbVal v, int rev) {
  if (sp_open_plain_search(a, v)) {
    if (a.cls_id == SP_BUILTIN_INT_ARRAY && v.tag == SP_TAG_INT && a.v.p)
      return (rev ? sp_IntArray_rindex_o : sp_IntArray_index_o)((sp_IntArray *)a.v.p, sp_oint_of(v.v.i));
    return sp_poly_arr_index_val(a, v, rev);
  }
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(v);
  if (rev) {
    for (sp_int i = sp_poly_arr_len(a) - 1; i >= 0 && i < sp_poly_arr_len(a); i--) {   /* (as in sp_open_PolyArray_rindex) */
      if (sp_open_rb_equal(sp_poly_arr_get(a, i), v)) return sp_oint_of(i);
    }
  }
  else     { for (sp_int i = 0; i < sp_poly_arr_len(a); i++) if (sp_open_rb_equal(sp_poly_arr_get(a, i), v)) return sp_oint_of(i); }
  return sp_oint_nil();
}
sp_bool sp_open_PolyArray_include(sp_PolyArray *a, sp_RbVal v) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("include?");
  return !sp_open_items_index(a, v).nil;
}
sp_bool sp_open_arr_include_eq(sp_RbVal recv, sp_RbVal v) {
  if (SP_UNLIKELY(recv.tag == SP_TAG_OBJ && !recv.v.p)) sp_nil_recv("include?");
  if (sp_open_plain_search(recv, v))
    return recv.cls_id == SP_BUILTIN_INT_ARRAY && v.tag == SP_TAG_INT ? sp_IntArray_include_o((sp_IntArray *)recv.v.p, sp_oint_of(v.v.i))
                                                                      : sp_poly_arr_include_eq(recv, v);
  return !sp_open_arr_index_val(recv, v, 0).nil;
}
sp_int sp_open_count_val(sp_RbVal v, sp_RbVal x) {
  v = sp_arr_res(v);
  if (sp_open_plain_search(v, x))
    return v.cls_id == SP_BUILTIN_INT_ARRAY && x.tag == SP_TAG_INT ? sp_IntArray_count_o((sp_IntArray *)v.v.p, sp_oint_of(x.v.i))
                                                                   : sp_poly_count_val(v, x);
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(x);
  sp_int n = 0;
  if (v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id)) {
    for (sp_int i = 0; i < sp_poly_length(v); i++) n += sp_open_rb_equal(sp_poly_arr_get(v, i), x);
    return n;
  }
  if (v.tag != SP_TAG_OBJ || sp_poly_io_lines_p(v) ||
      !(v.cls_id >= 0 || sp_poly_is_hash_kind(v.cls_id) || v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_STR_RANGE ||
        v.cls_id == SP_BUILTIN_OBJ_RANGE || v.cls_id == SP_BUILTIN_ENUMERATOR)) return sp_poly_count_val(v, x);
  sp_PolyArray *items = v.cls_id >= 0 ? sp_poly_to_a_arr_as(v, "count", 0) : sp_enum_items_from(v);
  SP_GC_ROOT(items);
  for (sp_int i = 0; i < items->len; i++) n += sp_open_rb_equal(items->data[i], x);
  return n;
}
static sp_RbVal sp_open_ptr_box(void *p, int cls_id, int dyn) {
  return dyn ? sp_box_nullable_obj_dyn(p, cls_id) : sp_box_nullable_obj(p, cls_id);
}
sp_int sp_open_PtrArray_index_obj(sp_PtrArray *a, sp_RbVal v, int cls_id, int dyn, const char *name) {
  if (SP_UNLIKELY(!a)) sp_nil_recv(name);
  SP_GC_ROOT(a); SP_GC_ROOT_RBVAL(v);
  for (sp_int i = 0; i < a->len; i++) if (sp_open_rb_equal(sp_open_ptr_box(a->data[i], cls_id, dyn), v)) return i;
  return -1;
}
sp_int sp_open_PtrArray_count_obj(sp_PtrArray *a, sp_RbVal v, int cls_id, int dyn) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("count");
  SP_GC_ROOT(a); SP_GC_ROOT_RBVAL(v);
  sp_int n = 0;
  for (sp_int i = 0; i < a->len; i++) n += sp_open_rb_equal(sp_open_ptr_box(a->data[i], cls_id, dyn), v);
  return n;
}

/* Array#delete: as sp_PolyArray_delete_found in lib/sp_poly_cold.c, whose
   comments say what an == that changes the array leaves. */
static void sp_open_frozen_delete_scan(sp_PolyArray *a, sp_RbVal v, void *owner, sp_int cls) {
  SP_GC_ROOT(a); SP_GC_ROOT_RBVAL(v); SP_GC_ROOT(owner);
  int found = 0;
  for (sp_int i = 0; i < a->len; i++) {
    if (sp_open_rb_equal(a->data[i], v)) found = 1;
    else if (found) break;
  }
  if (found) sp_raise_frozen_array_at(owner, cls);
}
sp_RbVal sp_open_PolyArray_delete_found(sp_PolyArray *a, sp_RbVal v, int *matched) {
  if (matched) *matched = 0;
  if (SP_UNLIKELY(!a)) sp_nil_recv("delete");
  SP_GC_ROOT(a); SP_GC_ROOT_RBVAL(v);
  if (a->frozen) { sp_open_frozen_delete_scan(a, v, a, SP_BUILTIN_POLY_ARRAY); return sp_box_nil(); }
  sp_int w = 0;
  sp_RbVal removed = v; SP_GC_ROOT_RBVAL(removed);
  for (sp_int i = 0; i < a->len; i++) {
    sp_RbVal e = a->data[i]; SP_GC_ROOT_RBVAL(e);
    if (sp_open_rb_equal(e, v)) { removed = e; continue; }
    if (w != i) {
      if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_POLY_ARRAY); return sp_box_nil(); }
      while (a->len < w) sp_PolyArray_push(a, sp_box_nil());
      if (w < a->len) { sp_gc_wb((void *)a); a->data[w] = e; } else sp_PolyArray_push(a, e);
    }
    w++;
  }
  if (a->len == w) return sp_box_nil();
  if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_POLY_ARRAY); return sp_box_nil(); }
  if (w < a->len) a->len = w;
  if (matched) *matched = 1;
  return removed;
}
/* ...on a boxed Array of any kind, in place; *matched is 0 where nothing was removed */
sp_RbVal sp_open_delete_found(sp_RbVal a, sp_RbVal v, int *matched) {
  *matched = 0;
  a = sp_arr_res(a);
  if (SP_UNLIKELY(!a.v.p)) sp_nil_recv("delete");
  if (a.cls_id == SP_BUILTIN_POLY_ARRAY) return sp_open_PolyArray_delete_found((sp_PolyArray *)a.v.p, v, matched);
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(v);
  sp_int w = 0;
  sp_RbVal removed = v; SP_GC_ROOT_RBVAL(removed);
  for (sp_int i = 0; i < sp_poly_arr_len(a); i++) {
    sp_RbVal e = sp_poly_arr_get(a, i); SP_GC_ROOT_RBVAL(e);
    if (sp_open_rb_equal(e, v)) { removed = e; continue; }
    if (w != i) {
      a = sp_arr_res(a);
      if (sp_poly_array_frozen(a)) sp_raise_frozen_array_at(a.v.p, a.cls_id);
      sp_poly_arr_live_set(a, w, e);
    }
    w++;
  }
  a = sp_arr_res(a);
  if (sp_poly_arr_len(a) == w) return sp_box_nil();
  if (sp_poly_array_frozen(a)) sp_raise_frozen_array_at(a.v.p, a.cls_id);
  if (w < sp_poly_arr_len(a)) {
    if (a.cls_id == SP_BUILTIN_INT_ARRAY) sp_IntArray_cut((sp_IntArray *)a.v.p, w);
    else if (a.cls_id == SP_BUILTIN_FLT_ARRAY) sp_FloatArray_cut((sp_FloatArray *)a.v.p, w);
    else sp_poly_arr_live_truncate(a, w);
  }
  *matched = 1;
  return removed;
}
/* delete's value where the call's C type has no place for it: an argument of another class, after an == that shortened the Array */
static void sp_open_delete_misfit(void) {
  sp_raise_cls("NotImplementedError", "Array#delete of a value of another class whose == shortens the array");
}
sp_oint sp_open_IntArray_delete_eq(sp_IntArray *a, sp_RbVal v) {
  int m;
  sp_RbVal r = sp_open_delete_found(sp_box_nullable_obj(a, SP_BUILTIN_INT_ARRAY), v, &m);
  if (r.tag != SP_TAG_INT && r.tag != SP_TAG_NIL) sp_open_delete_misfit();
  return r.tag == SP_TAG_INT ? sp_oint_of(r.v.i) : sp_oint_nil();
}
sp_ofloat sp_open_FloatArray_delete_eq(sp_FloatArray *a, sp_RbVal v) {
  int m;
  sp_RbVal r = sp_open_delete_found(sp_box_nullable_obj(a, SP_BUILTIN_FLT_ARRAY), v, &m);
  if (r.tag != SP_TAG_FLT && r.tag != SP_TAG_NIL) sp_open_delete_misfit();
  return r.tag == SP_TAG_FLT ? sp_ofloat_of(r.v.f) : sp_ofloat_nil();
}
void *sp_open_PtrArray_delete_obj(sp_PtrArray *a, sp_RbVal v, int cls_id, int dyn) {
  if (SP_UNLIKELY(!a)) sp_nil_recv("delete");
  sp_gc_wb((void *)a);
  SP_GC_ROOT(a); SP_GC_ROOT_RBVAL(v);
  if (a->frozen) {
    int found = 0;
    for (sp_int i = 0; i < a->len; i++) {
      if (sp_open_rb_equal(sp_open_ptr_box(a->data[i], cls_id, dyn), v)) found = 1;
      else if (found) break;
    }
    if (found) sp_raise_frozen_array_at(a, SP_BUILTIN_PTR_ARRAY);
    return NULL;
  }
  void *removed = NULL; SP_GC_ROOT(removed);
  int hit = 0;
  sp_int w = 0;
  for (sp_int i = 0; i < a->len; i++) {
    void *e = a->data[i]; SP_GC_ROOT(e);
    if (sp_open_rb_equal(sp_open_ptr_box(e, cls_id, dyn), v)) { removed = e; hit = 1; continue; }
    if (w != i) {
      if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_PTR_ARRAY); return NULL; }
      while (a->len < w) sp_PtrArray_push(a, NULL);
      if (w < a->len) { sp_gc_wb((void *)a); a->data[w] = e; } else sp_PtrArray_push(a, e);
    }
    w++;
  }
  if (a->len == w) return NULL;
  if (a->frozen) { sp_raise_frozen_array_at(a, SP_BUILTIN_PTR_ARRAY); return NULL; }
  if (w < a->len) a->len = w;
  if (!hit && v.tag != SP_TAG_NIL) {   /* (the argument, as in sp_open_PolyArray_delete_found) */
    int fits = v.tag == SP_TAG_OBJ && (v.cls_id == cls_id || (dyn && v.cls_id >= 0 && sp_class_le_id_fn && sp_class_le_id_fn(v.cls_id, cls_id)));
    return fits ? v.v.p : NULL;
  }
  return removed;
}
/* `delete` on a boxed receiver: an Array's asks ==, a Hash's or a String's does not */
sp_RbVal sp_open_delete_key(sp_RbVal recv, sp_RbVal key) {
  recv = sp_arr_res(recv);
  if (recv.tag != SP_TAG_OBJ || !recv.v.p) return sp_poly_delete_key(recv, key);
  switch (recv.cls_id) {
    case SP_BUILTIN_INT_ARRAY: case SP_BUILTIN_FLT_ARRAY: case SP_BUILTIN_POLY_ARRAY: case SP_BUILTIN_SYM_ARRAY: case SP_BUILTIN_PTR_ARRAY: {
      int m;
      return sp_open_delete_found(recv, key, &m);
    }
    default: return sp_poly_delete_key(recv, key);
  }
}

/* assoc (at 0) and rassoc (at 1) */
sp_PolyArray *sp_open_PolyArray_assoc(sp_PolyArray *a, sp_RbVal v, int at) {
  if (SP_UNLIKELY(!a)) sp_nil_recv(at ? "rassoc" : "assoc");
  SP_GC_ROOT(a); SP_GC_ROOT_RBVAL(v);
  for (sp_int i = 0; i < a->len; i++) {
    sp_RbVal el = a->data[i]; SP_GC_ROOT_RBVAL(el);
    if (sp_array_kind_len(el) > at && sp_open_rb_equal(sp_poly_arr_get(el, at), v)) return sp_pair_to_poly(el);
  }
  return NULL;
}

/* The first pair of h whose value is v, its key in *key. The walk follows the keys h has at the
   start, so an == that deletes entries skips no other; one that adds a key raises, as in each */
static sp_bool sp_open_hash_find_value(sp_RbVal h, sp_RbVal v, sp_RbVal *key) {
  SP_GC_ROOT_RBVAL(h); SP_GC_ROOT_RBVAL(v);
  sp_RbVal k = sp_box_nil(), e = sp_box_nil();
  SP_GC_ROOT_RBVAL(k); SP_GC_ROOT_RBVAL(e);
  int SP_CLEANUP(sp_hash_iter_leave) mark = sp_poly_recur_push(SP_POLY_RECUR_HASH_ITER, h.v.p, NULL);
  sp_hash_cursor cur = {0};
  SP_GC_ROOT(cur.hashes);
  sp_PolyArray *ks = sp_hash_snapshot_begin(h, &cur);
  SP_GC_ROOT(ks);
  for (sp_int i = 0; i < sp_PolyArray_length(ks); i++) {
    k = ks->data[i];
    if (sp_hash_snapshot_value(h, &cur, k, &e) && sp_open_rb_equal(e, v)) { *key = k; return TRUE; }
  }
  return FALSE;
}
sp_bool sp_open_hash_has_value(sp_RbVal h, sp_RbVal v) {
  sp_RbVal k;
  if (SP_UNLIKELY(h.tag != SP_TAG_OBJ)) sp_nil_recv("value?");
  return sp_open_hash_find_value(h, v, &k);
}
sp_RbVal sp_open_hash_key(sp_RbVal h, sp_RbVal v) {
  sp_RbVal k;
  if (SP_UNLIKELY(h.tag != SP_TAG_OBJ)) sp_nil_recv("key");
  return sp_open_hash_find_value(h, v, &k) ? k : sp_box_nil();
}
sp_sym sp_open_SymPolyHash_key(sp_SymPolyHash *h, sp_RbVal v) {
  if (SP_UNLIKELY(!h)) sp_nil_recv("key");
  sp_RbVal k;
  return sp_open_hash_find_value(sp_box_obj(h, SP_BUILTIN_SYM_POLY_HASH), v, &k) ? (sp_sym)k.v.i : (sp_sym)-1;
}
sp_bool sp_open_hash_subset(sp_RbVal a, sp_RbVal b, int strict) {
  if (a.tag != SP_TAG_OBJ || !a.v.p || b.tag != SP_TAG_OBJ || !b.v.p) return FALSE;
  sp_int na = sp_poly_length(a), nb = sp_poly_length(b);
  if (strict ? na >= nb : na > nb) return FALSE;
  if (na == 0) return TRUE;
  if (a.v.p == b.v.p && a.cls_id == b.cls_id) return !strict;
  return sp_open_hash_pairs_in(a, b);
}

/* find_index(x) and include?(x) of a program's Enumerable; an Enumerator's
   walk (sp_enum_find_index_val) asks sp_prim_eq_fn itself */
int sp_open_enum_find_index_val(sp_RbVal v, sp_RbVal x, sp_oint *out) {
  if (v.tag != SP_TAG_OBJ || sp_poly_io_lines_p(v)) return sp_poly_enum_find_index_val(v, x, out);
  SP_GC_ROOT_RBVAL(x);
  /* (an endless Range has no list of its members) */
  if (sp_poly_range_endless(v)) {
    SP_GC_ROOT_RBVAL(v);
    for (sp_int i = 0; ; i++)
      if (sp_open_rb_equal(sp_poly_each_elem(v, i), x)) { *out = sp_oint_of(i); return 1; }
  }
  sp_PolyArray *items = NULL;
  if (sp_poly_is_hash_kind(v.cls_id) || v.cls_id == SP_BUILTIN_RANGE || v.cls_id == SP_BUILTIN_STR_RANGE ||
      v.cls_id == SP_BUILTIN_OBJ_RANGE || v.cls_id == SP_BUILTIN_ENUMERATOR)
    items = sp_enum_items_from(v);
  else {
    sp_RbVal g = sp_poly_user_gen(v);
    if (g.tag == SP_TAG_OBJ) { *out = sp_enum_find_index_val(g, x); return 1; }
    items = sp_poly_user_elems(v);
  }
  if (!items) return 0;
  *out = sp_open_items_index(items, x);
  return 1;
}
int sp_open_user_include(sp_RbVal recv, sp_RbVal x) {
  if (recv.tag == SP_TAG_OBJ && recv.v.p && sp_poly_is_array_kind(recv.cls_id)) return sp_open_arr_include_eq(recv, x);
  if (recv.tag != SP_TAG_OBJ || recv.cls_id < 0) return sp_poly_user_include(recv, x);
  SP_GC_ROOT_RBVAL(x);
  sp_RbVal g = sp_poly_user_gen(recv);
  if (g.tag == SP_TAG_OBJ) return !sp_enum_find_index_val(g, x).nil;
  sp_PolyArray *items = sp_poly_user_elems(recv);
  return items ? !sp_open_items_index(items, x).nil : -1;
}
