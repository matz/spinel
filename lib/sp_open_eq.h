#ifndef SP_OPEN_EQ_H
#define SP_OPEN_EQ_H
/* The compares of a container's members in a program that reopens the == of
   Integer, Float, Symbol, nil, true, false or Range (lib/sp_open_eq.c): they
   ask that == where lib/sp_poly_cold.c's read the values. The generated C of
   such a program includes this header after spinel_rt.h, and the names it
   calls then mean these; another program's C and the runtime's own loops do
   not change. */
extern sp_bool (*sp_prim_eq_fn)(sp_RbVal a, sp_RbVal b);   /* sp_open_rb_equal in such a program (defined in lib/sp_poly_cold.c, which asks it) */
/* which of those classes the program reopens */
enum { SP_OPEN_EQ_INT = 1, SP_OPEN_EQ_FLT = 2, SP_OPEN_EQ_SYM = 4, SP_OPEN_EQ_NIL = 8, SP_OPEN_EQ_BOOL = 16, SP_OPEN_EQ_RANGE = 32,
       SP_OPEN_EQQ_NIL = 64, SP_OPEN_EQQ_TRUE = 128, SP_OPEN_EQQ_FALSE = 256 };   /* (the === it gives them) */
extern int sp_prim_eq_open;
sp_bool sp_prim_eqq(sp_RbVal pat, sp_RbVal e);
sp_bool sp_open_rb_equal(sp_RbVal a, sp_RbVal b);
int sp_open_container_eq(sp_RbVal a, sp_RbVal b, sp_bool *eq);
sp_bool sp_open_PolyArray_eq(sp_PolyArray *a, sp_PolyArray *b);
sp_bool sp_open_PolyArray_eq_typed(sp_PolyArray *a, void *tp, int kind);
sp_bool sp_open_StrPolyHash_eq(sp_StrPolyHash *a, sp_StrPolyHash *b);
sp_bool sp_open_SymPolyHash_eq(sp_SymPolyHash *a, sp_SymPolyHash *b);
sp_bool sp_open_PolyPolyHash_eq(sp_PolyPolyHash *a, sp_PolyPolyHash *b);
sp_bool sp_open_OpenStruct_eq(sp_OpenStruct *a, sp_OpenStruct *b);
sp_oint sp_open_items_index(sp_PolyArray *a, sp_RbVal v);
sp_int sp_open_PolyArray_rindex(sp_PolyArray *a, sp_RbVal v);
sp_oint sp_open_arr_index_val(sp_RbVal a, sp_RbVal v, int rev);
sp_bool sp_open_PolyArray_include(sp_PolyArray *a, sp_RbVal v);
sp_bool sp_open_arr_include_eq(sp_RbVal recv, sp_RbVal v);
sp_int sp_open_count_val(sp_RbVal v, sp_RbVal x);
sp_int sp_open_PtrArray_index_obj(sp_PtrArray *a, sp_RbVal v, int cls_id, int dyn, const char *name);
sp_int sp_open_PtrArray_count_obj(sp_PtrArray *a, sp_RbVal v, int cls_id, int dyn);
void *sp_open_PtrArray_delete_obj(sp_PtrArray *a, sp_RbVal v, int cls_id, int dyn);
sp_RbVal sp_open_PolyArray_delete_found(sp_PolyArray *a, sp_RbVal v, int *matched);
sp_RbVal sp_open_delete_found(sp_RbVal a, sp_RbVal v, int *matched);
sp_oint sp_open_IntArray_delete_eq(sp_IntArray *a, sp_RbVal v);
sp_ofloat sp_open_FloatArray_delete_eq(sp_FloatArray *a, sp_RbVal v);
sp_RbVal sp_open_delete_key(sp_RbVal recv, sp_RbVal key);
sp_PolyArray *sp_open_PolyArray_assoc(sp_PolyArray *a, sp_RbVal v, int at);
sp_bool sp_open_hash_has_value(sp_RbVal h, sp_RbVal v);
sp_RbVal sp_open_hash_key(sp_RbVal h, sp_RbVal v);
sp_sym sp_open_SymPolyHash_key(sp_SymPolyHash *h, sp_RbVal v);
sp_bool sp_open_hash_subset(sp_RbVal a, sp_RbVal b, int strict);
int sp_open_enum_find_index_val(sp_RbVal v, sp_RbVal x, sp_oint *out);
int sp_open_user_include(sp_RbVal recv, sp_RbVal x);

#ifndef SP_OPEN_EQ_LIB
/* rb_equal by the builtin compare: a pattern's === */
static SP_UNUSED sp_bool sp_poly_rb_equal_core(sp_RbVal a, sp_RbVal b) { return sp_poly_rb_equal(a, b); }
static SP_UNUSED sp_RbVal sp_open_eq_value(sp_RbVal a, sp_RbVal b, int ne) {
  sp_bool r;
  /* (an Array or Hash subclass's own != or ==, whose result is the call's) */
  if (a.tag == SP_TAG_OBJ && a.cls_id < 0 && sp_poly_is_user_obj(sp_poly_bsub_obj(a))) {
    sp_RbVal u;
    if (ne && sp_poly_user_cmp("!=", a, b, &u)) return u;
    if (sp_poly_user_cmp("==", a, b, &u)) return ne ? sp_box_bool(!sp_poly_truthy(u)) : u;
  }
  return sp_open_container_eq(a, b, &r) ? sp_box_bool(r != (ne != 0)) : sp_poly_eq_value(a, b, ne);
}
static SP_UNUSED sp_bool sp_open_eq(sp_RbVal a, sp_RbVal b) { sp_bool r; return sp_open_container_eq(a, b, &r) ? r : sp_poly_eq(a, b); }
/* (=== of the same object is true ahead of its ==: the builtin's test) */
static SP_UNUSED int sp_open_case_pair(sp_RbVal a, sp_RbVal b, sp_bool *r) {
  if (a.tag == SP_TAG_NIL || a.tag == SP_TAG_BOOL) { *r = sp_prim_eqq(a, b); return 1; }
  return !(a.tag == SP_TAG_OBJ && b.tag == SP_TAG_OBJ && a.v.p == b.v.p) && sp_open_container_eq(a, b, r);
}
static SP_UNUSED sp_bool sp_open_case_eq(sp_RbVal a, sp_RbVal b) { sp_bool r; return sp_open_case_pair(a, b, &r) ? r : sp_poly_case_eq(a, b); }
static SP_UNUSED sp_RbVal sp_open_case_eq_val(sp_RbVal a, sp_RbVal b) { sp_bool r; return sp_open_case_pair(a, b, &r) ? sp_box_bool(r) : sp_poly_case_eq_val(a, b); }
static SP_UNUSED sp_bool sp_open_case_eq_match(sp_RbVal a, sp_RbVal b) { sp_bool r; return sp_open_case_pair(a, b, &r) ? r : sp_poly_case_eq_match(a, b); }
static SP_UNUSED sp_RbVal sp_open_case_eq_val_match(sp_RbVal a, sp_RbVal b) { sp_bool r; return sp_open_case_pair(a, b, &r) ? sp_box_bool(r) : sp_poly_case_eq_val_match(a, b); }
/* sp_case_splat_match by these */
static SP_UNUSED sp_bool sp_open_splat_match(sp_RbVal scrut, sp_RbVal arr) {
  arr = sp_arr_res(arr);
  SP_GC_ROOT_RBVAL(scrut); SP_GC_ROOT_RBVAL(arr);
  if (!(arr.tag == SP_TAG_OBJ && sp_poly_is_array_kind(arr.cls_id))) arr = sp_splat_to_array(arr);
  sp_int n = sp_poly_length(arr);
  for (sp_int i = 0; i < n; i++)
    if (sp_open_case_eq_match(sp_poly_arr_get(arr, i), scrut)) return TRUE;
  return FALSE;
}
/* a nil, true or false label of a `case` whose labels are all literals: CRuby looks a String, a Symbol, a number, nil,
   true or false up in a table of the labels, and asks === of another subject alone */
static SP_UNUSED sp_bool sp_poly_case_eq_lit(sp_RbVal pat, sp_RbVal e) {
  if (sp_prim_eq_open & (SP_OPEN_EQQ_NIL | SP_OPEN_EQQ_TRUE | SP_OPEN_EQQ_FALSE)) return sp_open_case_eq(pat, e);
  return e.tag != SP_TAG_OBJ && e.tag != SP_TAG_CLASS ? pat.tag == e.tag && (e.tag != SP_TAG_BOOL || pat.v.b == e.v.b) : !sp_rbval_is_string(e) && sp_open_case_eq(pat, e);
}
/* a number label of a `case` beside an === the program gives one of them: no table then, and a number's === asks the ==
   of a nil, true or false subject */
static SP_UNUSED sp_bool sp_case_num_asks(sp_RbVal num, sp_RbVal e) {
  return (sp_prim_eq_open & (SP_OPEN_EQQ_NIL | SP_OPEN_EQQ_TRUE | SP_OPEN_EQQ_FALSE)) && (e.tag == SP_TAG_NIL || e.tag == SP_TAG_BOOL) && sp_prim_eq_fn(e, num);
}
static SP_UNUSED sp_bool sp_open_hash_rel(sp_RbVal a, sp_RbVal b, int rel) {
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  if (sp_poly_is_user_obj(b) && b.v.p) b = sp_kw_splat_conv(b, 0);
  if (!(b.tag == SP_TAG_OBJ && b.v.p && sp_poly_is_hash_kind(b.cls_id))) return sp_poly_hash_rel(a, b, rel);   /* (raises) */
  return rel < 2 ? sp_open_hash_subset(a, b, rel == 0) : sp_open_hash_subset(b, a, rel == 2);
}
static SP_UNUSED sp_RbVal sp_open_delete_key_blk(sp_RbVal recv, sp_RbVal key, sp_Proc *blk) {
  SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT_RBVAL(key); SP_GC_ROOT(blk);
  if (!(recv.tag == SP_TAG_OBJ && sp_poly_is_array_kind(recv.cls_id))) return sp_poly_delete_key_blk(recv, key, blk);
  recv = sp_arr_res(recv);
  if (recv.cls_id == SP_BUILTIN_STR_ARRAY) return sp_poly_delete_key_blk(recv, key, blk);
  int hit;
  sp_RbVal r = sp_open_delete_found(recv, key, &hit);
  return hit || !blk ? r : sp_penum_call1(blk, key);
}
static SP_UNUSED sp_RbVal sp_open_delete_key_bytes(sp_RbVal recv, sp_RbVal key) {
  return recv.tag == SP_TAG_OBJ && sp_poly_is_array_kind(recv.cls_id) ? sp_open_delete_key(recv, key) : sp_poly_delete_key_bytes(recv, key);
}
static SP_UNUSED sp_RbVal sp_open_delete_key_blk_bytes(sp_RbVal recv, sp_RbVal key, sp_Proc *blk) {
  return recv.tag == SP_TAG_OBJ && sp_poly_is_array_kind(recv.cls_id) ? sp_open_delete_key_blk(recv, key, blk) : sp_poly_delete_key_blk_bytes(recv, key, blk);
}
#define sp_poly_hash_rel sp_open_hash_rel
#define sp_poly_delete_key_blk sp_open_delete_key_blk
#define sp_poly_delete_key_bytes sp_open_delete_key_bytes
#define sp_poly_delete_key_blk_bytes sp_open_delete_key_blk_bytes
#define sp_poly_eq_value sp_open_eq_value
#define sp_poly_eq_op(a, b) sp_poly_truthy(sp_open_eq_value(a, b, 0))
#define sp_poly_ne_value(a, b) sp_poly_truthy(sp_open_eq_value(a, b, 1))
#define sp_poly_eq sp_open_eq
#define sp_poly_case_eq sp_open_case_eq
#define sp_poly_case_eq_val sp_open_case_eq_val
#define sp_case_splat_match sp_open_splat_match
#define sp_poly_case_eq_match sp_open_case_eq_match
#define sp_poly_case_eq_val_match sp_open_case_eq_val_match
#define sp_poly_rb_equal sp_open_rb_equal
#define sp_PolyArray_eq sp_open_PolyArray_eq
#define sp_PolyArray_eq_typed sp_open_PolyArray_eq_typed
#define sp_StrPolyHash_eq sp_open_StrPolyHash_eq
#define sp_SymPolyHash_eq sp_open_SymPolyHash_eq
#define sp_PolyPolyHash_eq sp_open_PolyPolyHash_eq
#define sp_OpenStruct_eq sp_open_OpenStruct_eq
#define sp_PolyArray_rindex sp_open_PolyArray_rindex
#define sp_poly_arr_index_val sp_open_arr_index_val
#define sp_PolyArray_include sp_open_PolyArray_include
#define sp_poly_arr_include_eq sp_open_arr_include_eq
#define sp_poly_count_val sp_open_count_val
#define sp_PtrArray_index_obj sp_open_PtrArray_index_obj
#define sp_PtrArray_count_obj sp_open_PtrArray_count_obj
#define sp_PtrArray_delete_obj sp_open_PtrArray_delete_obj
#define sp_PolyArray_delete_found sp_open_PolyArray_delete_found
#define sp_PolyArray_delete(a, v) sp_open_PolyArray_delete_found(a, v, NULL)
#define sp_IntArray_delete_eq sp_open_IntArray_delete_eq
#define sp_FloatArray_delete_eq sp_open_FloatArray_delete_eq
#define sp_FloatArray_delete_any sp_open_FloatArray_delete_eq
#define sp_poly_delete_key sp_open_delete_key
#define sp_PolyArray_assoc(a, v) sp_open_PolyArray_assoc(a, v, 0)
#define sp_PolyArray_rassoc(a, v) sp_open_PolyArray_assoc(a, v, 1)
#define sp_StrPolyHash_has_value(h, v) sp_open_hash_has_value(sp_box_nullable_obj(h, SP_BUILTIN_STR_POLY_HASH), v)
#define sp_SymPolyHash_has_value(h, v) sp_open_hash_has_value(sp_box_nullable_obj(h, SP_BUILTIN_SYM_POLY_HASH), v)
#define sp_PolyPolyHash_has_value(h, v) sp_open_hash_has_value(sp_box_nullable_obj(h, SP_BUILTIN_POLY_POLY_HASH), v)
#define sp_SymPolyHash_key sp_open_SymPolyHash_key
#define sp_poly_hash_subset sp_open_hash_subset
#define sp_poly_enum_find_index_val sp_open_enum_find_index_val
#define sp_poly_user_include sp_open_user_include
#endif
#endif
