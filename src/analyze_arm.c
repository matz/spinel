/* analyze_arm.c -- per-arm facts (#7483).

   A block given to an iteration on a value of more than one kind is
   emitted inside each arm of the receiver's dispatch, with its first
   parameter typed by that arm (the parameter of `xs.each_slice(2) { |s| }`
   is the slice of whichever Array the arm holds; a `map` over a boxed
   receiver pins its parameter to the box). Analysis records these types after the ordinary
   answer has settled. An arm read borrows them or computes a private
   result for a synthetic call or --arm-check. Both paths give the
   emitter the same data. The independent computation restores its
   node and call metadata before the emitter can apply the result.
   A bound block also depends on the local slots read by its body. */

#include "analyze_internal.h"
#include "repr.h"
#include "call_plan.h"

static void arm_slot(ArmBinding *b, Scope *sc, int i, const char *name, TyKind type) {
  b->type[i] = type;
  LocalVar *lv = sc && name ? scope_local(sc, name) : NULL;
  if (!lv) return;
  b->slot[i] = lv;
  b->saved[i] = lv->type;
  if (lv->type != type) b->changed = 1;
}

static ArmBinding uniform_binding(Compiler *c, int block, int count, TyKind type) {
  ArmBinding b = {0};
  Scope *sc = comp_scope_of(c, block);
  for (int i = 0; i < count && i < 3; i++)
    arm_slot(&b, sc, i, block_param_name(c, block, i), type);
  return b;
}

ArmBinding iteration_binding(Compiler *c, int block, TyKind kind) {
  return uniform_binding(c, block, 1, kind);
}

ArmBinding element_binding(Compiler *c, int block, int recv) {
  /* A Range projection walks the materialized Integer array. */
  Repr r = repr_of(c, recv);
  return iteration_binding(c, block, r.as_ty == TY_RANGE ? TY_INT : r.elem);
}

/* (analyze.h) `|x| ARGV.each { x = 5 }`: the write lands in the parameter's slot, which takes the value boxed, as
   hash_block_binding keeps a written value parameter */
int arm_param_kept_boxed(Compiler *c, int block, const ArmBinding *b) {
  const char *p0 = b->slot[0] ? block_param_name(c, block, 0) : NULL;
  return p0 && b->saved[0] == TY_POLY && b->type[0] != TY_POLY && b->type[0] != TY_UNKNOWN &&
         subtree_writes_var(c, nt_ref(c->nt, block, "body"), p0, VW_LOCAL);
}

/* Pushes through the parameter can give [].tap its array kind. Both
   inference and materialization need the original, unrenamed slot. */
LocalVar *tap_empty_array_slot(Compiler *c, int block, int recv) {
  if (block < 0 || nt_kind(c->nt, recv) != NK_ArrayNode) return NULL;
  int n = 0;
  nt_arr(c->nt, recv, "elements", &n);
  if (n) return NULL;
  const char *name = block_param_name(c, block, 0);
  Scope *sc = name ? comp_scope_of(c, block) : NULL;
  return sc ? scope_local(sc, name) : NULL;
}

ArmBinding tap_binding(Compiler *c, int block, TyKind receiver) {
  if (receiver == TY_NIL || receiver == TY_VOID) receiver = TY_POLY;
  ArmBinding b = iteration_binding(c, block, receiver);
  /* A boxed receiver delivered to a scalar parameter is unboxed into
     the original slot, including its nil flag. Its body stays typed. */
  if (receiver == TY_POLY && b.slot[0] && ty_is_int_or_float(b.saved[0])) {
    b.type[0] = b.saved[0];
    /* The receiver was boxed, so the settled body can still describe
       a boxed value even though the parameter keeps its scalar slot. */
    b.changed = 1;
  }
  return b;
}

ArmBinding filter_binding(Compiler *c, int block, TyKind receiver) {
  if (ty_is_hash(receiver))
    return fold_binding(c, block, ty_hash_key(receiver), ty_hash_val(receiver), 0);
  TyKind elem = ty_array_elem(receiver);
  ArmBinding b = iteration_binding(c, block, elem);
  if (b.slot[0] && b.saved[0] == TY_POLY && ty_is_int_or_float(elem)) {
    b.nullable_element = 1;
    b.saved_nullable = b.slot[0]->nullable_int;
  }
  return b;
}

ArmBinding comparator_binding(Compiler *c, int block, TyKind elem) {
  return uniform_binding(c, block, 2, elem);
}

ArmBinding boxed_merge_binding(Compiler *c, int block) {
  return uniform_binding(c, block, 3, TY_POLY);
}

ArmBinding hash_block_binding(Compiler *c, int block, TyKind hash_ty, int solo_mode) {
  TyKind kt = ty_hash_key(hash_ty), vt = ty_hash_val(hash_ty);
  const char *p0 = block_param_name(c, block, 0);
  const char *p1 = block_param_name(c, block, 1);
  TyKind p0_ty = p1 ? kt : solo_mode == 2 ? TY_POLY : solo_mode ? vt : kt;
  Scope *sc = comp_scope_of(c, block);
  ArmBinding b = {0};
  if (p0 && p0_ty != TY_UNKNOWN) arm_slot(&b, sc, 0, p0, p0_ty);
  if (p1 && vt != TY_UNKNOWN) arm_slot(&b, sc, 1, p1, vt);
  /* (a boxed value parameter the body writes, `|k, v| v = 1 if c`, stays
     boxed: the write lands in its slot, which takes the value boxed) */
  if (p1 && b.slot[1] && b.saved[1] == TY_POLY && vt != TY_POLY &&
      subtree_writes_var(c, block, p1, VW_LOCAL))
    b.type[1] = TY_POLY;
  return b;
}

ArmBinding int_elem_binding(Compiler *c, int block, int count) {
  ArmBinding b = uniform_binding(c, block, count, TY_INT);
  b.changed = 0;
  for (int i = 0; i < count && i < 3; i++) {
    if (!b.slot[i]) continue;
    if (b.saved[i] == TY_POLY) b.type[i] = TY_POLY;
    else if (b.saved[i] != TY_INT) b.changed = 1;
  }
  return b;
}

ArmBinding fold_binding(Compiler *c, int block, TyKind acc, TyKind elem, int indexed) {
  Scope *sc = comp_scope_of(c, block);
  ArmBinding b = {0};
  arm_slot(&b, sc, 0, block_param_name(c, block, 0), acc);
  if (indexed && block_param_is_multi(c, block, 1)) {
    arm_slot(&b, sc, 1, block_param_multi_leaf(c, block, 1, 0), elem);
    arm_slot(&b, sc, 2, block_param_multi_leaf(c, block, 1, 1), TY_INT);
  }
  else {
    if (indexed) elem = elem == TY_INT ? TY_INT_ARRAY : TY_POLY_ARRAY;
    arm_slot(&b, sc, 1, block_param_name(c, block, 1), elem);
  }
  return b;
}

void arm_bind_slots(const ArmBinding *b, int restore) {
  if (b->nullable_element) b->slot[0]->nullable_int = restore ? b->saved_nullable : 1;
  for (int j = 0; j < 3; j++) {
    int i = restore ? 2 - j : j;
    if (b->slot[i]) lv_set_storage_type(b->slot[i], restore ? b->saved[i] : b->type[i]);
  }
}

/* A captured index lives in the cell the outer frame declared. Keep
   its box even though the loop counter itself is an Integer. */
ArmBinding indexed_terminal_binding(Compiler *c, int block, TyKind elem) {
  ArmBinding b = fold_binding(c, block, elem, TY_INT, 0);
  if (b.slot[1] && b.slot[1]->is_cell && b.saved[1] == TY_POLY) {
    b.type[1] = TY_POLY;
    b.changed = b.slot[0] && b.saved[0] != elem;
  }
  return b;
}

/* The tail under the loop's parameter types decides whether the seed's
   slot can take the next value. An Array of another element kind needs
   a general Array (#3854, #3966). Under --int-overflow=promote a numeric
   operation can answer a box or a Bignum (#4681). */
TyKind fold_accumulator_after_body(Compiler *c, TyKind acc, int tail) {
  Repr br = repr_of(c, tail);
  if (ty_is_array(acc)) {
    if (br.kind == RK_BOXED || (ty_is_array(br.as_ty) && br.elem != ty_array_elem(acc))) return TY_POLY_ARRAY;
  }
  else if (br.kind == RK_BOXED || br.big) return TY_POLY;
  return acc;
}

/* The seed, result and parameter cell constrain the loop's accumulator.
   Both the arm pass and a call under a view ask the same question. */
FoldSeed fold_seed(Compiler *c, int id, int block, int init, int tail, TyKind et, int indexed) {
  const NodeTable *nt = c->nt;
  if (indexed) {
    TyKind acc = init >= 0 ? repr_as_ty(c, init) : TY_UNKNOWN;
    if (acc == TY_UNKNOWN) acc = et;
    acc = fold_accumulator_type(acc, repr_as_ty(c, tail));
    return (FoldSeed){ .acc = acc };
  }
  const char *p0_orig = block_param_name(c, block, 0);
  /* Accumulator type comes from the seed init when provided, else from the element type. */
  TyKind acc_ty = et;
  int init_empty_arr = 0, init_empty_hash = 0;
  if (init >= 0) {
    TyKind it = repr_as_ty(c, init);
    /* an empty array-literal seed accumulates a poly array (mirrors the
       inference rule; the block decides the element mix) */
    if (it == TY_UNKNOWN && nt_kind(nt, init) == NK_ArrayNode) {
      int sen = 0; nt_arr(nt, init, "elements", &sen);
      /* (or the Integer or Float Array the block's pushes give it,
         reduce_empty_seed_kind) */
      if (sen == 0) {
        TyKind sk = reduce_empty_seed_kind(c, id);
        it = ty_is_num_array(sk) ? sk : TY_POLY_ARRAY;
        init_empty_arr = 1;
      }
    }
    /* an empty `{}` seed accumulates a general (boxed key/value) hash so any
       key type the block writes fits -- matches each_with_object({}) (#2958) */
    else if (it == TY_UNKNOWN && nt_kind(nt, init) == NK_HashNode) {
      int sen = 0; nt_arr(nt, init, "elements", &sen);
      if (sen == 0) { it = TY_POLY_POLY_HASH; init_empty_hash = 1; }
    }
    if (it != TY_UNKNOWN) acc_ty = it;
    /* a nil seed carries no accumulator type -- TY_NIL emits as `void` -- and
       the fold really is "nothing yet, then whatever the block returns", so
       accumulate boxed (#3356); a seed held as nil that is no written one
       (an ivar nothing sets, a method answering nil) too */
    if (nt_kind(nt, init) == NK_NilNode || repr_as_ty(c, init) == TY_NIL) acc_ty = TY_POLY;
  }
  /* The slot holds successive Ruby values. An array builder is
     separate: before binding, its append may look like an int shift. */
  if (init >= 0 && (ty_is_array(acc_ty) || ty_is_hash(acc_ty)) &&
      (repr_as_ty(c, tail) == TY_BOOL ||
       (repr_as_ty(c, id) == TY_POLY && fold_value_leaves_container(acc_ty, repr_as_ty(c, tail))))) acc_ty = TY_POLY;
  else if (!ty_is_array(acc_ty) && !ty_is_hash(acc_ty)) {
    Repr br = repr_of(c, tail);
    TyKind bt = br.as_ty;
    TyKind bt0 = bt;
    /* (a value a `next` hands back of another kind than the tail's: `next "s" if c; a + 1` answers either, boxed) */
    { int bd = block >= 0 && nt_kind(nt, block) == NK_BlockNode ? nt_ref(nt, block, "body") : -1;
      /* (an untyped last value always raises: the `next` values alone) */
      if (bd >= 0 && br.kind != RK_BOXED && bt == TY_UNKNOWN && init >= 0) bt = br.as_ty = block_value_join_ty(c, bd, bt);
      if (bt == TY_POLY && br.kind != RK_BOXED) br.kind = RK_BOXED;
      if (bd >= 0 && br.kind != RK_BOXED && bt != TY_UNKNOWN && block_value_join_ty(c, bd, bt) == TY_POLY && bt != TY_POLY) {
        br.kind = RK_BOXED; bt = br.as_ty = TY_POLY;
      } }
    /* With no seed over an Array of one class, the accumulator starts as an
       element: a block answering anything else rides boxed, as the
       inference has it (infer_array_reduce), the first element boxed too. */
    if (ty_is_object(et) && init < 0 && (br.kind == RK_BOXED || bt != et)) acc_ty = TY_POLY;
    /* ...and so over an Array of numbers or Strings: a block answering a value of another kind (`r << x`, an
       Array; `x.to_s` over Integers) has no place in the element's slot */
    else if (init < 0 && acc_ty != TY_POLY && bt != TY_UNKNOWN && bt != TY_NIL && !ty_is_numeric(bt) &&
             bt != acc_ty)
      acc_ty = TY_POLY;
    else if (ty_is_numeric(bt)) acc_ty = fold_accumulator_type(acc_ty, bt);
    /* The binding, result and slot see the same successive values.
       A boxed tail cannot be assigned to a concrete object pointer. */
    else if (init >= 0 && (ty_is_numeric(acc_ty) || ty_is_object(acc_ty) || et == TY_POLY || bt == TY_BOOL || bt0 == TY_UNKNOWN))
      acc_ty = fold_accumulator_type(acc_ty, br.kind == RK_BOXED ? TY_POLY : bt);
    /* With no seed the accumulator starts at the first element and kept that
       type however the block answered. A body that is an UNRESOLVED call --
       `inject(:nope)`, whose value is the NoMethodError raise -- answers the
       boxed token, and assigning it into the scalar slot did not build
       (#3831). Codegen runs after inference settles, so an unknown body type
       here means genuinely unresolved, not not-yet-inferred. */
    else if (acc_ty != TY_POLY && init < 0 && ty_is_numeric(acc_ty) &&
             (br.kind == RK_BOXED || bt == TY_UNKNOWN))
      acc_ty = TY_POLY;
  }
  /* (a seed beside a `next` of another kind, `next 1..2 if c; m.push(v)`: either, boxed, as the
     inference has it, fold_next_other_kind) */
  if (init >= 0 && block >= 0 && nt_kind(nt, block) == NK_BlockNode &&
      fold_next_other_kind(c, nt_ref(nt, block, "body"), acc_ty))
    acc_ty = TY_POLY;
  /* A block that may answer nil leaves nil in the accumulator, which the
     slot of a number, a Symbol or a boolean seed cannot hold: accumulate
     boxed, as the inference types the fold (fold_block_may_answer_nil) */
  if (init >= 0 && acc_ty != TY_POLY && fold_seed_slot_has_no_nil(acc_ty) && fold_block_may_answer_nil(c, block))
    acc_ty = TY_POLY;
  /* A seed of any kind (a hash, an array, an object, a String, a Symbol, ...)
     whose block body evaluates to a boxed poly value
     (e.g. a method returning poly because it is also folded in a poly context)
     cannot take that value back into the concrete accumulator slot -- keep the
     accumulator boxed (mirrors the inference widening, #3240). A body that just
     returns the accumulator param (`h[x]=...; h`) keeps the seed's type. */
  if (acc_ty != TY_POLY && init >= 0 &&
      !reduce_tail_from_acc(c, tail, p0_orig, acc_ty) &&
      repr_of(c, tail).kind == RK_BOXED)
    acc_ty = TY_POLY;
  /* (and a Hash of another kind than a Hash seed, as the inference has it) */
  if (ty_is_hash(acc_ty) && init >= 0 && ty_is_hash(repr_as_ty(c, tail)) && repr_as_ty(c, tail) != acc_ty)
    acc_ty = TY_POLY;
  int bacc = 0;
  if (acc_ty == TY_STRING && init >= 0 && p0_orig) {
    Scope *hsc = comp_scope_of(c, block);
    int hacc = repr_of_slot(c, hsc ? scope_local(hsc, p0_orig) : NULL).handle;
    bacc = repr_of_slot(c, hsc ? scope_local(hsc, p0_orig) : NULL).kind == RK_BOXED &&
           repr_as_ty(c, id) == TY_STRING;
    if (!hacc && bacc) acc_ty = TY_POLY;
  }
  /* Not the seed's own kind for an accumulator a nested block captures boxed:
     its cell is declared at the frame's top with the parameter's own type
     (emit_cell_decl), and the fresh cell each turn and every read through it
     have to agree with that, so it accumulates boxed */
  {
    Scope *csc = comp_scope_of(c, block);
    LocalVar *cl0 = (csc && p0_orig) ? scope_local(csc, p0_orig) : NULL;
    if (cl0 && cl0->is_cell && cl0->type == TY_POLY) acc_ty = TY_POLY;
  }
  return (FoldSeed){ acc_ty, init_empty_arr, init_empty_hash, bacc };
}

/* the iterations whose block codegen retypes per arm (codegen_iter.c,
   codegen_fold.c, codegen_call_object.c), and the parameter type each
   asks with: the box, the receiver's own kind, or a String */
enum { AK_POLY = 1, AK_RECV = 2, AK_STRING = 4, AK_THEN = 8 };
static int arm_kinds_of(const char *nm) {
  static const struct { const char *name; int kinds; } tab[] = {
    { "map", AK_POLY }, { "collect", AK_POLY }, { "sum", AK_POLY },
    { "tap", AK_RECV }, { "then", AK_THEN }, { "yield_self", AK_THEN },
    { "each_slice", AK_RECV }, { "each_cons", AK_RECV },
    { "combination", AK_RECV }, { "permutation", AK_RECV },
    { "repeated_combination", AK_RECV }, { "repeated_permutation", AK_RECV },
    { "each", AK_STRING }, { "split", AK_STRING }, { "scan", AK_STRING }, { "upto", AK_STRING },
    { NULL, 0 } };
  for (int i = 0; tab[i].name; i++) if (sp_streq(nm, tab[i].name)) return tab[i].kinds;
  return 0;
}

static void arm_collect(const NodeTable *nt, int n, int **out, int *len, int *cap, int depth) {
  if (n < 0 || depth > 4096) return;
  if (*len >= *cap) {
    *cap = *cap ? *cap * 2 : 64;
    *out = sp_xrealloc(*out, sizeof **out * (size_t)*cap);
  }
  (*out)[(*len)++] = n;
  if (nt_kind(nt, n) == NK_DefNode) return;
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) arm_collect(nt, _ch, out, len, cap, depth + 1); }
}

/* The independent retyping in --arm-check and an unrecorded forward
   need the same rollback as the arm pass. Take the snapshot before
   pinning anything. A second inference with the pins removed cannot
   reconstruct the types of an enclosing view. */
typedef struct {
  int node, origin;
  TyKind type;
  UCallInf user;
  const struct BuiltinOp *row;
} ArmSavedNode;

typedef struct ArmSnapshot {
  int n;
  ArmSavedNode state[];
} ArmSnapshot;

static ArmSnapshot *arm_snapshot_nodes(Compiler *c, const int *nodes, int n) {
  ArmSnapshot *saved = sp_xmalloc(sizeof *saved + (size_t)n * sizeof *saved->state);
  saved->n = 0;
  for (int i = 0; i < n; i++) {
    int id = nodes[i];
    if (!comp_node_in(c, id)) continue;
    ArmSavedNode *v = &saved->state[saved->n++];
    v->node = id;
    v->type = comp_ntype_settled(c, id);
    v->origin = c->norigin[id];
    if (c->ucall_inf) v->user = c->ucall_inf[id];
    v->row = c->bop_inf[id];
  }
  return saved;
}

static ArmSnapshot *arm_snapshot_body(Compiler *c, const int *body, int n) {
  int *nodes = NULL, len = 0, cap = 0;
  for (int j = 0; j < n; j++) arm_collect(c->nt, body[j], &nodes, &len, &cap, 0);
  ArmSnapshot *saved = arm_snapshot_nodes(c, nodes, len);
  free(nodes);
  return saved;
}

static void arm_restore(Compiler *c, ArmSnapshot *saved) {
  for (int i = 0; i < saved->n; i++) {
    const ArmSavedNode *v = &saved->state[i];
    comp_set_ntype(c, v->node, v->type);
    c->norigin[v->node] = v->origin;
    if (c->ucall_inf) c->ucall_inf[v->node] = v->user;
    c->bop_inf[v->node] = v->row;
  }
  free(saved);
}

void arm_facts_free(Compiler *c) {
  for (int i = 0; i < c->narm_facts; i++) {
    free(c->arm_facts[i].inputs);
    free(c->arm_facts[i].nodes);
    free(c->arm_facts[i].types);
  }
  free(c->arm_facts);
  c->arm_facts = NULL;
  c->narm_facts = c->carm_facts = 0;
}

const ArmFact *arm_fact_find(const Compiler *c, int block, TyKind kind) {
  for (int i = 0; i < c->narm_facts; i++)
    if (!c->arm_facts[i].bound && c->arm_facts[i].block == block && c->arm_facts[i].kind == kind) return &c->arm_facts[i];
  return NULL;
}

/* The same binding can run inside different outer arms. Key on the
   local slots the body reads in addition to the parameters we pin.
   Resolve through the read's own scope, including for a nested block. */
static TyKind arm_input(Compiler *c, int read) {
  const char *name = nt_str(c->nt, read, "name");
  LocalVar *lv = name ? scope_local(comp_scope_of(c, read), name) : NULL;
  return lv ? lv->type : TY_UNKNOWN;
}

static int arm_inputs_match(Compiler *c, const ArmFact *f) {
  for (int i = 0; i < f->ninputs; i++)
    if (arm_input(c, f->inputs[i].read) != f->inputs[i].type) return 0;
  return 1;
}

static const ArmFact *arm_binding_fact(Compiler *c, int block, const ArmBinding *b) {
  for (int i = 0; i < c->narm_facts; i++) {
    const ArmFact *f = &c->arm_facts[i];
    if (f->bound && f->block == block && f->kind == b->type[0] &&
        f->second == b->type[1] && f->third == b->type[2] && arm_inputs_match(c, f)) return f;
  }
  return NULL;
}

/* Children-first refresh so compound expressions and rescue operands
   (`infer_type` does not descend into NK_RescueNode's exceptions) see the
   arm's bound parameter types. */
static void measure_arm(Compiler *c, ArmFact *f, const ArmBinding *binding,
                        const int *body, int n, int extra) {
  for (int j = 0; j < n; j++) infer_subtree(c, body[j]);
  if (extra >= 0) infer_subtree(c, extra);
  for (int i = 0; i < f->n; i++) f->types[i] = comp_ntype_settled(c, f->nodes[i]);
  if (binding) f->accumulator = n ? fold_accumulator_after_body(c, f->kind, body[n - 1]) : f->kind;
}

/* The arm pass owns both the replay and its independent check. A
   synthetic call can lack a fact. Measure it locally, undoing method
   and builtin selections before the caller can observe them. Never
   publish a result obtained under an emission view in the permanent
   table. */
ArmRead arm_read(Compiler *c, int block, TyKind kind, const ArmBinding *binding,
                 const int *body, int n) {
  const ArmFact *stored = binding ? arm_binding_fact(c, block, binding) : arm_fact_find(c, block, kind);
  if (stored && !g_arm_check) return (ArmRead){ .fact = *stored };
  ArmRead read = { .owned = 1 };
  ArmFact *f = &read.fact;
  f->block = block;
  f->kind = kind;
  int cap = 0;
  for (int i = 0; i < n; i++) arm_collect(c->nt, body[i], &f->nodes, &f->n, &cap, 0);
  f->types = sp_xmalloc((size_t)(f->n ? f->n : 1) * sizeof *f->types);
  ArmSnapshot *saved = arm_snapshot_nodes(c, f->nodes, f->n);
  if (binding) arm_bind_slots(binding, 0);
  measure_arm(c, f, binding, body, n, -1);
  if (binding) arm_bind_slots(binding, 1);
  arm_restore(c, saved);
  if (g_arm_check && (!binding || binding->changed)) {
    if (!stored)
      fprintf(stderr, "arm-check: MISSING block %d line %lld kind %s\n", block,
              (long long)(block >= 0 ? nt_int(c->nt, block, "node_line", 0) : 0), ty_name(kind));
    else if (stored->n != f->n)
      fprintf(stderr, "arm-check: MISMATCH block %d node count %d vs %d\n", block, stored->n, f->n);
    else for (int i = 0; i < f->n; i++) {
      if (stored->nodes[i] == f->nodes[i] && stored->types[i] == f->types[i]) continue;
      fprintf(stderr, "arm-check: MISMATCH block %d kind %s node %d (%s vs %s)\n",
              block, ty_name(kind), f->nodes[i], ty_name(stored->types[i]), ty_name(f->types[i]));
      break;
    }
  }
  return read;
}

static int arm_key(int block, int pair) { return pair < 0 ? block : -2 - pair; }

ArmRead iteration_read(Compiler *c, int block, TyKind kind, int pair) {
  if (pair >= 0) return arm_read(c, arm_key(block, pair), kind, NULL, &pair, 1);
  int body = nt_ref(c->nt, block, "body"), n = 0;
  const int *bb = body >= 0 ? nt_arr(c->nt, body, "body", &n) : NULL;
  return arm_read(c, block, kind, NULL, bb, n);
}

void arm_read_release(ArmRead *read) {
  if (read->owned) {
    free(read->fact.nodes);
    free(read->fact.types);
  }
}

/* A widening query only needs the measured tail. It does not open a
   codegen view or expose different node types to its caller. */
TyKind fold_probe(Compiler *c, int block, TyKind acc, TyKind elem, int indexed, const int *bb, int bn) {
  ArmBinding b = fold_binding(c, block, acc, elem, indexed);
  if (!b.changed && !g_arm_check) return fold_accumulator_after_body(c, acc, bb[bn - 1]);
  ArmRead r = arm_read(c, block, acc, &b, bb, bn);
  TyKind result = r.fact.accumulator;
  arm_read_release(&r);
  return result;
}

static int record_iteration_site(Compiler *c, int id);

/* Visit nested iterations under the active outer slots. When an
   iteration records its own view, that view visits its body. Visiting
   the same body here too would enumerate subsets of enclosing arms
   that codegen can never see. Still visit the receiver and arguments. */
static void record_nested(Compiler *c, int n, int depth) {
  const NodeTable *nt = c->nt;
  if (n < 0 || depth > 4096 || nt_kind(nt, n) == NK_DefNode) return;
  int skip = nt_kind(nt, n) == NK_CallNode && record_iteration_site(c, n) ? nt_ref(nt, n, "block") : -1;
  int child;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &child); )
    if (child != skip) record_nested(c, child, depth + 1);
}

/* the fact for (block, kind), or with `extra` >= 0 the one for that node
   typed after the body (a `map(&:sym)` pair's call), keyed by -2 - extra */
static void arm_record_x(Compiler *c, int block, LocalVar *lv, TyKind kind, int extra, const ArmBinding *binding) {
  const NodeTable *nt = c->nt;
  int key = arm_key(block, extra);
  if (binding ? arm_binding_fact(c, key, binding) : arm_fact_find(c, key, kind)) return;
  int body = nt_ref(nt, block, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  int *nodes = NULL, len = 0, cap = 0;
  /* the extra node's fact holds its own subtree; the body is typed first,
     as the site types it, and put back with the rest */
  ArmSnapshot *body_saved = NULL;
  if (extra >= 0) {
    arm_collect(nt, extra, &nodes, &len, &cap, 0);
    body_saved = arm_snapshot_body(c, bb, bn);
  }
  else for (int j = 0; j < bn; j++) arm_collect(nt, bb[j], &nodes, &len, &cap, 0);
  ArmSnapshot *saved = arm_snapshot_nodes(c, nodes, len);
  TyKind *types = sp_xmalloc(sizeof *types * (size_t)(len ? len : 1));
  TyKind lsaved = lv ? lv->type : TY_UNKNOWN;
  ArmFact fact = { .block = key, .kind = kind, .n = len, .nodes = nodes, .types = types };
  if (binding) {
    int cap = 0;
    for (int i = 0; i < len; i++) {
      int n = nodes[i];
      /* Writes consult the destination slot too, even where an
         operator assignment contains no separate read of the local. */
      if (!nt_is_lvar_kind(nt_kind(nt, n))) continue;
      SP_VEC_ENSURE(fact.inputs, cap, fact.ninputs + 1, 4);
      fact.inputs[fact.ninputs++] = (struct ArmInput){ n, arm_input(c, n) };
    }
  }
  if (lv) lv_set_storage_type(lv, kind);
  if (binding) arm_bind_slots(binding, 0);
  measure_arm(c, &fact, binding, bb, bn, extra);
  if (extra < 0)
    for (int j = 0; j < bn; j++) record_nested(c, bb[j], 0);
  if (binding) {
    fact.bound = 1;
    fact.second = binding->type[1];
    fact.third = binding->type[2];
    arm_bind_slots(binding, 1);
  }
  if (lv) lv_set_storage_type(lv, lsaved);
  arm_restore(c, saved);
  if (body_saved) arm_restore(c, body_saved);
  SP_VEC_ENSURE(c->arm_facts, c->carm_facts, c->narm_facts + 1, 16);
  c->arm_facts[c->narm_facts++] = fact;
}
static void arm_record(Compiler *c, int block, LocalVar *lv, TyKind kind) {
  arm_record_x(c, block, lv, kind, -1, NULL);
}

/* Only a different binding needs a second set of node types. A probe
   that widens the accumulator needs the body under the wider type too. */
static int record_fold(Compiler *c, int id, int block, int recv) {
  const NodeTable *nt = c->nt;
  int arr = nt_kind(nt, recv) == NK_CallNode && nt_ref(nt, recv, "block") < 0
            ? an_indexed_each_source(nt, recv) : -1;
  int indexed = arr >= 0;
  Repr rr = repr_of(c, indexed ? arr : recv);
  if (indexed && !ty_is_array(rr.as_ty)) return 0;
  /* A Hash walks its pairs and a boxed receiver or Enumerable walks
     its materialized Array (sp_poly_arr_recv). */
  TyKind elem = rr.as_ty == TY_RANGE ? TY_INT :
                ty_is_array(rr.as_ty) || ty_is_ptr_array(rr.as_ty) ? rr.elem : TY_POLY;
  if (!indexed && elem == TY_POLY && comp_is_nested_int_array_literal(c, recv)) elem = TY_INT_ARRAY;
  int body = nt_ref(nt, block, "body"), bn = 0, argc = 0;
  const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  if (!bn) return 0;
  const int *args = nt_call_args(nt, id, &argc);
  int init = argc ? args[0] : -1;
  TyKind acc = fold_seed(c, id, block, init, bb[bn - 1], elem, indexed).acc;
  ArmBinding b = fold_binding(c, block, acc, elem, indexed);
  if (b.changed) arm_record_x(c, block, NULL, acc, -1, &b);
  if ((!indexed && init >= 0 && ty_is_array(acc) && acc != TY_POLY_ARRAY) ||
      (g_promote_mode && ty_is_numeric(acc) && acc != TY_BIGINT)) {
    const ArmFact *f = b.changed ? arm_binding_fact(c, block, &b) : NULL;
    TyKind next = f ? f->accumulator : fold_accumulator_after_body(c, acc, bb[bn - 1]);
    if (next != acc) {
      b = fold_binding(c, block, next, elem, indexed);
      if (b.changed) arm_record_x(c, block, NULL, next, -1, &b);
    }
  }
  return b.changed;
}

static int record_binding(Compiler *c, int block, ArmBinding b) {
  if (b.changed) arm_record_x(c, block, NULL, b.type[0], -1, &b);
  return b.changed;
}

/* A method may pass its caller's literal block on to an iterator. The
   slots belong to the caller, the receiver and arguments to the forward. */
static int record_iteration(Compiler *c, int id, int block) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  int r = nt_ref(nt, id, "receiver");
  if (!nm || r < 0) return 0;
  if (is_reduce_alias(nm)) return record_fold(c, id, block, r);
  if (is_tap_alias(nm)) {
    LocalVar *empty = is_tap_name(nm) ? tap_empty_array_slot(c, block, r) : NULL;
    TyKind rt = empty && ty_is_array(empty->type) ? empty->type : repr_as_ty(c, r);
    ArmBinding b = tap_binding(c, block, rt);
    /* A per-yield receiver can be boxed in one inlining of the
       method even if the joined receiver and slot are scalar. */
    if (rt != TY_POLY && b.slot[0] && ty_is_int_or_float(b.saved[0]))
      record_binding(c, block, tap_binding(c, block, TY_POLY));
    return rt != TY_UNKNOWN && record_binding(c, block, b);
  }
  if (is_select_bang(nm)) {
    TyKind rt = repr_as_ty(c, r);
    if (rt == TY_POLY) {
      /* A single boxed filter can have both arms. Record both even
         when the first one needs a different parameter binding. */
      int array = record_binding(c, block, filter_binding(c, block, TY_POLY_ARRAY));
      int hash = record_binding(c, block, filter_binding(c, block, TY_POLY_POLY_HASH));
      return array && hash;
    }
    return (ty_is_array(rt) || ty_is_hash(rt) || ty_is_obj_array(rt)) &&
           record_binding(c, block, filter_binding(c, block, rt));
  }
  if (is_map_bang_alias(nm)) {
    if (repr_as_ty(c, r) == TY_POLY_ARRAY) return 0;
    ArmBinding b = element_binding(c, block, r);
    return b.type[0] != TY_UNKNOWN && record_binding(c, block, b);
  }
  if (sp_streq(nm, "merge")) {
    int argc;
    nt_call_args(nt, id, &argc);
    TyKind rt = repr_as_ty(c, r);
    if (argc != 1 || (rt != TY_POLY && !ty_is_hash(rt))) return 0;
    Repr result = repr_of(c, id);
    if (result.kind != RK_BOXED && !repr_hash_is(result, TY_POLY, TY_POLY)) return 0;
    /* A boxed receiver or a cross-layout merge passes all three
       values boxed. A typed merge keeps its ordinary block types. */
    return record_binding(c, block, boxed_merge_binding(c, block));
  }
  if (is_sort_family(nm) || is_minmax_query(nm)) {
    Repr rr = repr_of(c, r);
    /* A Hash sorts its pairs. A boxed collection and a materialized
       Range compare the elements of the Array they are walked as. */
    TyKind elem = rr.as_ty == TY_RANGE ? TY_INT :
                  ty_is_obj_array(rr.as_ty) ? ty_object(ty_obj_array_class(rr.as_ty)) :
                  ty_is_array(rr.as_ty) ? rr.elem : TY_POLY;
    return record_binding(c, block, comparator_binding(c, block, elem));
  }
  if (nt_kind(nt, r) == NK_CallNode && nt_ref(nt, r, "block") < 0 &&
      (is_map_alias(nm) || ty_iter_shape(nm) == TY_ITER_SELECT || ty_iter_shape(nm) == TY_ITER_REJECT ||
       is_quantifier_or_count(nm) || is_each_name(nm))) {
    int src = an_indexed_each_source(nt, r);
    if (src >= 0) {
      Repr rr = repr_of(c, src);
      if (ty_is_array(rr.as_ty) || rr.kind == RK_BOXED) {
        TyKind elem = rr.kind == RK_BOXED ? TY_POLY : rr.elem;
        return record_binding(c, block, indexed_terminal_binding(c, block, elem));
      }
    }
  }
  {
    TyKind rt = repr_as_ty(c, r), base;
    if (cplan_sub_over_builtin_rt(c, id, rt)) rt = TY_POLY;
    else if (ty_is_object(rt) && comp_arysub_call(c, id, rt, &base)) rt = base;
    if (ty_hash_cname(rt)) {
      TyIterShape shp = ty_iter_shape(nm);
      if (shp == TY_ITER_SELECT || shp == TY_ITER_REJECT)
        return record_binding(c, block, hash_block_binding(c, block, rt, 0));
      int argc = 0;
      nt_call_args(nt, id, &argc);
      int is_sum = sp_streq(nm, "sum");
      int is_scalar = is_sum || is_quantifier_or_count(nm);
      if (shp == TY_ITER_MAP || sp_streq(nm, "sort_by") ||
          ((is_find_alias(nm) || sp_streq(nm, "min_by") || sp_streq(nm, "max_by")) && argc == 0) ||
          (is_scalar && (is_sum ? argc <= 1 : argc == 0) && an_reopen_owner(c, id, CORE_HASH) < 0))
        return record_binding(c, block, hash_block_binding(c, block, rt, 2));
    }
    else if (rt == TY_POLY && ty_poly_hash_face_name(nm)) {
      /* A boxed receiver reaching the Hash poly face re-enters the Hash
         block emitter with TY_POLY_POLY_HASH; return 0 so another poly
         path still visits nested iterations under the settled slots. */
      TyIterShape shp = ty_iter_shape(nm);
      if (shp == TY_ITER_SELECT || shp == TY_ITER_REJECT) {
        record_binding(c, block, hash_block_binding(c, block, TY_POLY_POLY_HASH, 0));
        return 0;
      }
      int argc = 0;
      nt_call_args(nt, id, &argc);
      if ((sp_streq(nm, "none?") || sp_streq(nm, "one?")) && argc == 0 &&
          an_reopen_owner(c, id, CORE_HASH) < 0) {
        record_binding(c, block, hash_block_binding(c, block, TY_POLY_POLY_HASH, 2));
        return 0;
      }
    }
  }
  if (sp_streq(nm, "slice_when") && repr_of(c, r).elem == TY_INT && !an_adjacent_predicate_mode(c, id)) {
    /* `.inspect` opens this binding; `.to_a` / Enumerator runs under the
       settled slots (emit_chunk_family_runs), so return 0 to visit nested
       iterations under both. */
    record_binding(c, block, int_elem_binding(c, block, 2));
    return 0;
  }
  if (sp_streq(nm, "chunk") && repr_of(c, r).elem == TY_INT && !an_adjacent_predicate_mode(c, id)) {
    /* `.inspect` / first-class chunk opens this binding; `.to_a` via
       emit_chunk_family_runs uses the settled slots, so return 0. */
    record_binding(c, block, int_elem_binding(c, block, 1));
    return 0;
  }
  /* Indexed terminals above bind the source element and its index.
     Ordinary projections and uniqueness keys see one element. */
  if (ty_iter_shape(nm) != TY_ITER_NONE || is_uniq_family(nm)) {
    ArmBinding b = element_binding(c, block, r);
    /* A window Enumerator over a box can be materialized as an Array
       of boxed slices. The ordinary Enumerator has no element kind. */
    if (b.type[0] == TY_UNKNOWN && nt_kind(nt, r) == NK_CallNode &&
        nt_name_is2(nt, r, SYM_EACH_CONS, SYM_EACH_SLICE) && nt_ref(nt, r, "block") < 0)
      b = iteration_binding(c, block, TY_POLY);
    return b.type[0] != TY_UNKNOWN && record_binding(c, block, b);
  }
  return 0;
}

static int record_iteration_site(Compiler *c, int id) {
  int block = nt_ref(c->nt, id, "block");
  if (block < 0 || nt_kind(c->nt, block) != NK_BlockNode) return 0;
  int own = record_iteration(c, id, block);
  int mi = cplan_user(c, id).mi;
  const int *sites;
  int n = block_forward_sites(mi, &sites);
  int all = n > 0;
  for (int j = 0; j < n; j++)
    if (!record_iteration(c, sites[j], block)) all = 0;
  return own || all;
}

void an_arm_facts(Compiler *c) {
  const NodeTable *nt = c->nt;
  block_sites_index(c);
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    int block = nt_ref(nt, id, "block");
    int r = nt_ref(nt, id, "receiver");
    if (!nm || block < 0 || nt_kind(nt, block) != NK_BlockNode) continue;
    record_iteration_site(c, id);
    if (r < 0) continue;
    int kinds = arm_kinds_of(nm);
    if (!kinds) continue;
    /* then / yield_self (codegen_call_object.c): the parameter typed by the
       receiver's representation where its slot says otherwise */
    if (kinds & AK_THEN) {
      const char *q0 = block_param_name(c, block, 0);
      Scope *qs = q0 ? comp_scope_of(c, block) : NULL;
      LocalVar *qv = qs ? scope_local(qs, q0) : NULL;
      TyKind rk = repr_as_ty(c, r);
      if (qv && qv->type != rk && rk != TY_UNKNOWN) arm_record(c, block, qv, rk);
      continue;
    }
    /* the sites run in the arms of a dispatch over a boxed value, or over
       a boxed Array's elements */
    TyKind rt = comp_ntype(c, r);
    /* The receiver of an inherited builtin is seen through its base
       representation (arysub_view_open). In particular a Range subclass
       maps over the boxed Range, even with a concrete receiver slot. */
    TyKind base;
    if (cplan_sub_over_builtin_rt(c, id, rt)) rt = TY_POLY;
    else if (ty_is_object(rt) && comp_arysub_call(c, id, rt, &base)) rt = base;
    if (rt != TY_POLY && rt != TY_POLY_ARRAY) continue;
    const char *p0 = block_param_name(c, block, 0);
    Scope *bs = p0 ? comp_scope_of(c, block) : NULL;
    LocalVar *lv = bs ? scope_local(bs, p0) : NULL;
    if (kinds & AK_POLY) {
      arm_record(c, block, lv, TY_POLY);
      int pair = nt_ref(nt, block, "sym_proc_pair");
      if (pair >= 0) arm_record_x(c, block, lv, TY_POLY, pair, NULL);
    }
    /* the receiver's own kind; a boxed one's arm is the boxed Array's */
    if ((kinds & AK_RECV) && rt != TY_UNKNOWN) arm_record(c, block, lv, rt == TY_POLY ? TY_POLY_ARRAY : rt);
    if (kinds & AK_STRING) arm_record(c, block, lv, TY_STRING);
  }
}
