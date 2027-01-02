/* analyze_obj_array.c -- monomorphic object-array and table narrowing
 * (narrow_object_arrays, narrow_int_table_ivars, narrow_locals_from_arrays,
 * settle_returned_tables, and companion widening/unread-return passes),
 * split out of analyze.c. */
#include <ctype.h>
#include <limits.h>
#include "analyze_internal.h"
#include "call_plan.h"
#include "cext_bridge.h"
#include "implicit_calls.h"
#include "method_table_check.h"
#include "value_pos.h"

static int oa_enum_copy_value(Compiler *c, int v);

/* An Array literal of Array literals (`[[a, b], [c]]`): rows the build of
   the table makes itself, which a value read from elsewhere is not */
static int oa_rows_literal(const NodeTable *nt, int node) {
  if (node < 0 || nt_kind(nt, node) != NK_ArrayNode) return 0;
  int en = 0; const int *el = nt_arr(nt, node, "elements", &en);
  for (int e = 0; e < en; e++) if (nt_kind(nt, el[e]) != NK_ArrayNode) return 0;
  return en > 0;
}

/* ===== Post-fixpoint: narrow monomorphic object arrays to TY_OBJ_ARRAY =====
   A POLY_ARRAY local/param whose every element is an instance of one user
   class X, and whose every use is in a small supported op set (index, push,
   length, ...), is narrowed to ty_obj_array(X) -- the runtime sp_PtrArray of
   unboxed sp_X*, dropping the per-element boxing and cls-id dispatch that a
   poly array pays on every `arr[i]` / `arr[i].field`. Interprocedural soundness
   is by an optimistic-then-revoke union-find: a slot flowing (as a positional
   arg, or an alias `b = a`) into another slot shares one C container type, so
   the two are unioned and the whole component narrows together or not at all.
   Strictly conservative: any unmodeled use, class conflict, unresolved flow, or
   absent object evidence kills the component, leaving it TY_POLY_ARRAY. Runs
   during inference and once more after the fixpoint. */

/* A slot is a local (lv), a method's value (lv NULL, sidx the method), an
   @ivar of one class (ici/iiv, sidx -1; #4444), or a constant (lv its
   entry, sidx OA_CONST).
   row_cls / row_escape / odd_elem: the evidence the rows a slot's element
   reads answer give (oa_row_use), for a table whose rows are empty literals.
   printed: a printer is handed the slot (oa_printer_takes_args).
   row_mut: a walk's block may store into the row it binds a value an
   Integer (bit 1), Float (bit 2) or String (bit 16) row cannot hold. Bits
   4 and 8, a store into the row itself (oa_row_use), which a seed rules. */
typedef struct OaInput {
  int slot, node;
  struct OaInput *next;
} OaInput;

typedef struct {
  OaInput *v;
  int n, cap;
} OaInputs;

typedef struct {
  int sidx;
  LocalVar *lv;
  int cls, alive, uf, needs_cmp, removes, poly_elem, row_iter, saw_call;
  TyKind old_pin;
  int ici, iiv;
  int row_cls, row_escape, odd_elem, printed, row_mut;
  int seeded, last_member;
  /* an element boxed with class facts that leave it open (oa_boxed_class_of's
     -1): it may be a builtin value, which oa_elem_call_evidence must not
     narrow the slot over */
  int open_elem;
  /* a call's value leaves a method by a branch tail: fine for a nested table only */
  int branch_out;
  OaInput *rows, *sources;
} OAS;
#define OA_CONST (-2)

/* The (sidx, lv) -> first slot index map, so a lookup is not a scan of every
   slot: the pass asks once per node, and the slot list grows with the
   program. Built on first use for a given (sl, n) and dropped by
   oa_index_reset() when the pass starts over; an index is the FIRST matching
   slot, which is what the scan answered. */
static struct { const OAS *sl; int n, cap; int *tab; } g_oa_ix;
static void oa_index_reset(void) { g_oa_ix.sl = NULL; g_oa_ix.n = -1; }
static unsigned oa_hash(int sidx, const LocalVar *lv) {
  uint64_t h = (uint64_t)(uintptr_t)lv * 0x9E3779B97F4A7C15ull ^ (uint64_t)(uint32_t)sidx * 0xC2B2AE3D27D4EB4Full;
  return (unsigned)(h ^ (h >> 29));
}
static int oa_find(OAS *sl, int n, int sidx, LocalVar *lv) {
  if (g_oa_ix.sl != sl || g_oa_ix.n != n) {
    int cap = 16; while (cap < 2 * n) cap <<= 1;
    if (cap > g_oa_ix.cap) { free(g_oa_ix.tab); g_oa_ix.tab = (int *)sp_xmalloc(sizeof(int) * cap); g_oa_ix.cap = cap; }
    for (int i = 0; i < g_oa_ix.cap; i++) g_oa_ix.tab[i] = -1;
    unsigned mask = (unsigned)g_oa_ix.cap - 1;
    for (int i = 0; i < n; i++) {
      if (!sl[i].lv) continue;
      unsigned h = oa_hash(sl[i].sidx, sl[i].lv) & mask;
      while (g_oa_ix.tab[h] >= 0 && !(sl[g_oa_ix.tab[h]].sidx == sl[i].sidx && sl[g_oa_ix.tab[h]].lv == sl[i].lv)) h = (h + 1) & mask;
      if (g_oa_ix.tab[h] < 0) g_oa_ix.tab[h] = i;   /* keep the first */
    }
    g_oa_ix.sl = sl; g_oa_ix.n = n;
  }
  unsigned mask = (unsigned)g_oa_ix.cap - 1;
  for (unsigned h = oa_hash(sidx, lv) & mask; g_oa_ix.tab[h] >= 0; h = (h + 1) & mask) {
    const OAS *e = &sl[g_oa_ix.tab[h]];
    if (e->sidx == sidx && e->lv == lv) return g_oa_ix.tab[h];
  }
  return -1;
}
/* The slot of the local lv as a node of scope s names it. A define_method
   block reads and writes its definer's locals from a scope of its own
   (Scope.env_host), and the slot is the definer's: looked up under the
   block's scope, a write there (`rows = [[1.5]]`) was no evidence and the
   table it replaced was still read as one of Integer rows. */
static int oa_find_named(Compiler *c, OAS *sl, int n, int s, LocalVar *lv) {
  return oa_find(sl, n, c->scopes[s].env_host > 0 ? lv->owner : s, lv);
}
static int oa_uf_find(OAS *sl, int i) {
  while (sl[i].uf != i) { sl[i].uf = sl[sl[i].uf].uf; i = sl[i].uf; }
  return i;
}
static void oa_uf_union(OAS *sl, int a, int b) {
  int ra = oa_uf_find(sl, a), rb = oa_uf_find(sl, b);
  if (ra != rb) sl[ra].uf = rb;
}
/* Each row kind has its own sentinel, distinct from user class ids,
   -1 (none) and -2 (conflict). Mixing row kinds keeps the table boxed. */
#define OA_CLS_IA (-1000)
#define OA_CLS_FA (-1001)
#define OA_CLS_SA (-1003)   /* string rows (-1002 is OA_CLS_PIA, below) */
#define OA_CLS_IS_NESTED(x) ((x) == OA_CLS_IA || (x) == OA_CLS_FA || (x) == OA_CLS_SA)
/* The row a nested sentinel stands for, and the table of such rows. */
static TyKind oa_row_kind(int cls) {
  return cls == OA_CLS_IA ? TY_INT_ARRAY : cls == OA_CLS_FA ? TY_FLOAT_ARRAY : TY_STR_ARRAY;
}
static TyKind oa_table_kind(int cls) {
  return cls == OA_CLS_IA ? TY_INT_ARRAY_ARRAY : cls == OA_CLS_FA ? TY_FLOAT_ARRAY_ARRAY : TY_STR_ARRAY_ARRAY;
}
/* --int-overflow=promote: a row of Integers some of which are boxed (`[a, a + b]`
   once the widening made them poly). It is an Integer row as the program and an
   `Array[Array[Integer]]` seed mean it, but no unboxed table holds it: an int
   row joins it to this, and the component stays the boxed table. */
#define OA_CLS_PIA (-1002)
#define OA_CLS_IS_ROW(x) (OA_CLS_IS_NESTED(x) || (x) == OA_CLS_PIA)
/* Does the builtin part of node's facts name classes some path of the program's gives it? One of any builtin class is a
   walk with no answer; and so is the Array of a builtin's own call (`queue[i]`, which a Range index would slice). */
static int oa_builtin_part_named(Compiler *c, int node, const ClsSet *s) {
  int n = 0, all = 1;
  for (int k = 0; k <= CLS_BK_OTHER; k++) { if (cls_bk_has(s, k)) n += k != CORE_ARRAY; else all = 0; }
  if (all) return 0;
  if (nt_kind(c->nt, node) == NK_CallNode) {
    /* (an attribute's read is its writes, whose Array no slice gives) */
    const char *nm = nt_str(c->nt, node, "name");
    return an_user_defines_method(c, nm) || (n > 0 && nt_ref(c->nt, node, "arguments") < 0 && an_user_defines_or_reads(c, nm));
  }
  return n > 0;
}
/* What a boxed value's class facts say of the class of a pointer array it
   is put in: the one class of the program's it is an instance of, -2 for a
   value that is no object of the program or is one of several classes, and
   -1 where the facts leave it open (it may be a builtin value as well). */
static int oa_boxed_class_of(Compiler *c, int node) {
  const ClsSet *s = cls_fact_node(c, node);
  if (!s || s->all) return -1;
  int builtin = s->bv || cls_bk_any(s);
  if (s->n == 0) return s->os ? -1 : builtin ? -2 : -1;
  /* Several classes of the program, or a Class object, can never be the
     one class of a pointer array, whatever builtin the value may also be:
     left neutral, a box that may be a builtin as well as an Ok or an Ng
     let a push of Skip narrow the array to Skip, and the Ok and the Ng
     pushed into it were read as Skips. So too where it may be an OpenStruct
     besides, as what a send by a run-time name answers may be. */
  int k = cls_set_next(s, -1);
  if (s->n != 1 || k >= c->nclasses) return -2;
  if (s->os) return -1;
  /* (a builtin part that names its classes is a value seen on some path, `n == 1 ? 9 : self`: the pointer array held it
     as nil. One of any builtin class is a walk with no answer, and no evidence.) */
  if (builtin) return oa_builtin_part_named(c, node, s) ? -2 : -1;
  return k;
}
/* the single user-object class of a node's value, a nested scalar-array
   sentinel, or -1 if neither a lone object nor a lone scalar array. */
static int oa_obj_class_of(Compiler *c, int node) {
  TyKind t = infer_type(c, node);
  /* an Array subclass instance is no pointer array's element: its box is
     its Array's, and the pointer array boxes by the class id it reads first
     in the object (#7449) */
  if (comp_ty_ary_root(c, t) >= 0) return -2;
  if (ty_is_object(t)) return ty_object_class(t);
  /* a new Array boxed as the general Array (box_lift_arr) */
  int boxed = node >= 0 ? nt_paren_single(c->nt, node) : node;
  if (c->box_lift_arr && boxed >= 0 && boxed < c->node_cap && c->box_lift_arr[boxed]) return -2;
  if (ty_is_num_array(t) || t == TY_STR_ARRAY) {
    /* A literal whose elements are not all settled reads as a scalar array
       while the fixpoint runs -- an UNKNOWN element unifies away -- and
       `[obj, -1]` looked like one until `obj` acquired its class. Narrowing on
       that evidence pinned the container to a table of int arrays, and the pin
       survived the rounds that knew better (#3781). Take no evidence until
       every element has a type. */
    const NodeTable *nt = c->nt;
    NodeKind nk = nt_kind(nt, node);
    if (nk == NK_ArrayNode) {
      int en = 0; const int *els = nt_arr(nt, node, "elements", &en);
      for (int k = 0; k < en; k++)
        if (infer_type(c, els[k]) == TY_UNKNOWN) return -1;
    }
    return t == TY_INT_ARRAY ? OA_CLS_IA : t == TY_FLOAT_ARRAY ? OA_CLS_FA : OA_CLS_SA;
  }
  if (g_promote_mode && t == TY_POLY_ARRAY && nt_kind(c->nt, node) == NK_ArrayNode) {
    int en = 0; const int *els = nt_arr(c->nt, node, "elements", &en);
    int ints = en > 0;
    for (int k = 0; k < en && ints; k++) {
      TyKind et = nt_kind(c->nt, els[k]) == NK_SplatNode ? TY_UNKNOWN : infer_type(c, els[k]);
      ints = et == TY_INT || et == TY_POLY || et == TY_BIGINT;
    }
    if (ints) return OA_CLS_PIA;
  }
  /* A value of another CONCRETE type is evidence against one class: a String
     or an Integer pushed or `[]=`-stored into the array puts something in it
     the pointer array cannot hold (`a[0] = "x"` was joined as "nothing seen"
     and the store then initialised an sp_Vec * from a string, #4444). A type
     not known yet and nil (a NULL element) stay neutral. A boxed value may
     well be the class (a widened return, #4293), and the push emitter
     unboxes it with the class check at run time: it is evidence only as far
     as its class facts go (oa_boxed_class_of). */
  if (t == TY_UNKNOWN || t == TY_NIL) return -1;
  if (t == TY_POLY) return oa_boxed_class_of(c, node);
  return -2;
}
/* class evidence join: -1 = none seen, -2 = conflicting classes. */
/* The classes this round's stores were joined at (oa_cls_join), by class. */
static unsigned char *g_oa_joined; static int g_oa_joined_cap;
static int oa_join_family(Compiler *c, int a, int b) {
  int j = cls_fact_join_elems(c, a, b);
  if (j < 0) return -2;
  if (j >= g_oa_joined_cap) {
    g_oa_joined = sp_xrealloc(g_oa_joined, (size_t)c->nclasses);
    memset(g_oa_joined + g_oa_joined_cap, 0, (size_t)(c->nclasses - g_oa_joined_cap));
    g_oa_joined_cap = c->nclasses;
  }
  g_oa_joined[j] = 1;
  return j;
}
static int oa_cls_join(Compiler *c, int a, int b) {
  if (b == -1) return a;
  if (a == -1) return b;
  if (a == b) return a;
  if ((a == OA_CLS_PIA && b == OA_CLS_IA) || (a == OA_CLS_IA && b == OA_CLS_PIA)) return OA_CLS_PIA;
  /* two classes of one family: the parent they share, where every use of an element is one it holds for */
  if (a >= 0 && b >= 0) return oa_join_family(c, a, b);
  return -2;   /* two classes, or a foreign element (-2) from either side */
}
/* The empty `[]` literals that flowed into a slot as ELEMENTS this round: a
   row of `Array.new(n) { [] }`, an element of `[[], []]`, the value of a
   push or a `[]=`. An empty literal is no evidence about the element kind
   (it infers UNKNOWN until a use fixes it) and is neutral in the join; when
   the component does narrow to a table, from another row or from an
   `Array[Array[Float]]` seed, the literal has to be BUILT as a row of that
   kind, or the table would hold a poly array where its reader casts an
   sp_FloatArray *. arr_want is the durable pin an empty literal takes its
   kind from (mark_empty_array_operands uses the same one), so a stamp here
   is seen by the next round's inference and by codegen (#4484). */
static OaInputs g_oa_empt;
/* The empty literals this pass itself stamped a row kind on, kept across
   rounds: each round clears them on the way in, beside its map sources, and
   stamps again only the rows of a component that still narrows. Only its own
   -- other producers stamp empty `[]` literals too. */
static unsigned char *g_oa_empt_mine; static int g_oa_empt_mine_cap;
static int *g_oa_empt_mine_ids, g_oa_empt_mine_n, g_oa_empt_mine_ids_cap;
/* its bits: this pass stamped the row; a seed built it (oa_mark_seed_row);
   the node is a literal table of rows handed to a parameter, which this pass
   stamped a table's kind on (oa_mark_table_literal) */
#define OA_MINE 1
#define OA_SEED_ROW 2
#define OA_TABLE_LIT 4
static void oa_mark_empty_mine(int lit) {
  if (lit >= g_oa_empt_mine_cap) {
    int nc = g_oa_empt_mine_cap ? g_oa_empt_mine_cap : 256;
    while (nc <= lit) nc *= 2;
    g_oa_empt_mine = (unsigned char *)realloc(g_oa_empt_mine, (size_t)nc);
    if (!g_oa_empt_mine) { fprintf(stderr, "oom\n"); exit(1); }
    memset(g_oa_empt_mine + g_oa_empt_mine_cap, 0, (size_t)(nc - g_oa_empt_mine_cap));
    g_oa_empt_mine_cap = nc;
  }
  if (!g_oa_empt_mine[lit]) {
    SP_VEC_ENSURE(g_oa_empt_mine_ids, g_oa_empt_mine_ids_cap, g_oa_empt_mine_n + 1, 32);
    g_oa_empt_mine_ids[g_oa_empt_mine_n++] = lit;
  }
  g_oa_empt_mine[lit] |= OA_MINE;
}
/* An empty row a seed built at its kind (oa_seeded_literal_rows) carries a
   second mark: the seed is trusted, so widen_nested_literals leaves it to
   the seed's kind as it leaves the rows of `Array.new(n) { [] }`, and the
   push into it converts its value or is refused, as a push into those does */
static void oa_mark_seed_row(int lit) { oa_mark_empty_mine(lit); g_oa_empt_mine[lit] |= OA_SEED_ROW; }
/* A literal of rows passed to a parameter (`f([[5, 6], [7, 8]])`) is built
   at the table's kind only while the parameter narrows: other producers
   stamp table kinds on literals too, so the round's clearing knows this
   pass's own by the mark, as it knows its empty rows. Left in place, a
   stamp from a round in which the parameter narrowed outlived it: the
   literal was built as a table while another call kept the parameter the
   general Array, and the two met as two Array kinds (a boxed value). */
static void oa_mark_table_literal(int lit) { oa_mark_empty_mine(lit); g_oa_empt_mine[lit] |= OA_TABLE_LIT; }
int oa_seed_row_literal(int lit) { return lit >= 0 && lit < g_oa_empt_mine_cap && (g_oa_empt_mine[lit] & OA_SEED_ROW); }
/* Nodes whose own emitted type has to follow the slot they feed: a
   `idx.map { |k| cols[k] }` builds the table in place, so narrowing the slot
   without retyping the map leaves the emitter building a poly array and
   assigning it to a narrowed one -- which does not compile. The empty-literal
   list beside this one does the same job for `[]`. */
static OaInputs g_oa_src;

static void oa_add_input(OaInputs *inputs, int slot, int node) {
  SP_VEC_ENSURE(inputs->v, inputs->cap, inputs->n + 1, 64);
  inputs->v[inputs->n++] = (OaInput){ .slot = slot, .node = node };
}

static void oa_note_src(int S, int node) {
  if (node >= 0) oa_add_input(&g_oa_src, S, node);
}
/* A parameter T funded by another call's value, node a: step 4 meets the
   outer call first, so the slot a answers (call_ret) is settled in step 4b,
   and T dies there if a answers none. */
static int *g_oa_carg_slot, *g_oa_carg_node, g_oa_carg_n, g_oa_carg_cap;
static void oa_note_call_arg(int T, int a) {
  if (g_oa_carg_n >= g_oa_carg_cap) {
    g_oa_carg_cap = g_oa_carg_cap ? g_oa_carg_cap * 2 : 16;
    g_oa_carg_slot = (int *)realloc(g_oa_carg_slot, sizeof(int) * (size_t)g_oa_carg_cap);
    g_oa_carg_node = (int *)sp_xrealloc(g_oa_carg_node, sizeof(int) * (size_t)g_oa_carg_cap);
    if (!g_oa_carg_slot || !g_oa_carg_node) { fprintf(stderr, "oom\n"); exit(1); }
  }
  g_oa_carg_slot[g_oa_carg_n] = T; g_oa_carg_node[g_oa_carg_n] = a; g_oa_carg_n++;
}
/* The receiver of a bare `RECV.freeze` (no arguments, no block), else -1. */
int freeze_receiver(const NodeTable *nt, int v) {
  if (v < 0 || nt_kind(nt, v) != NK_CallNode) return -1;
  const char *nm = nt_str(nt, v, "name");
  if (!nm || !is_freeze_name(nm) ||
      nt_ref(nt, v, "arguments") >= 0 || nt_ref(nt, v, "block") >= 0)
    return -1;
  return nt_ref(nt, v, "receiver");
}
/* The literal that `LITERAL.freeze` freezes, else v itself: the literal
   gives the table its kind, and the constant write sets the frozen flag
   (emit_const_ptr_array_build). */
static int oa_frozen_literal(const NodeTable *nt, int v) {
  int recv = freeze_receiver(nt, v);
  return recv >= 0 && nt_kind(nt, recv) == NK_ArrayNode ? recv : v;
}
/* Element evidence taken from another slot's last decision (oa_elem_evidence):
   slot T took class K from an element of slot A, which holds only if A
   narrows to K again this round (checked at resolution). Cleared with the
   two lists above. `call`: the evidence is a call's answer on such an element
   (oa_elem_call_evidence). */
static int *g_oa_efrom_tgt, *g_oa_efrom_src, *g_oa_efrom_cls, *g_oa_efrom_call, g_oa_efrom_n, g_oa_efrom_cap;
static void oa_note_elem_from(int T, int A, int K, int call) {
  if (g_oa_efrom_n >= g_oa_efrom_cap) {
    g_oa_efrom_cap = g_oa_efrom_cap ? g_oa_efrom_cap * 2 : 32;
    g_oa_efrom_tgt = (int *)sp_xrealloc(g_oa_efrom_tgt, sizeof(int) * (size_t)g_oa_efrom_cap);
    g_oa_efrom_src = (int *)sp_xrealloc(g_oa_efrom_src, sizeof(int) * (size_t)g_oa_efrom_cap);
    g_oa_efrom_cls = (int *)sp_xrealloc(g_oa_efrom_cls, sizeof(int) * (size_t)g_oa_efrom_cap);
    g_oa_efrom_call = (int *)sp_xrealloc(g_oa_efrom_call, sizeof(int) * (size_t)g_oa_efrom_cap);
    if (!g_oa_efrom_tgt || !g_oa_efrom_src || !g_oa_efrom_cls || !g_oa_efrom_call) { fprintf(stderr, "oom\n"); exit(1); }
  }
  g_oa_efrom_tgt[g_oa_efrom_n] = T; g_oa_efrom_src[g_oa_efrom_n] = A; g_oa_efrom_cls[g_oa_efrom_n] = K;
  g_oa_efrom_call[g_oa_efrom_n] = call; g_oa_efrom_n++;
}
static void oa_note_empty(Compiler *c, int S, int node) {
  if (!is_empty_array_literal(c->nt, node, c->node_cap)) return;
  oa_add_input(&g_oa_empt, S, node);
}
/* The class evidence of a boxed local's writes. A boxed value is neutral
   evidence (oa_obj_class_of), but a local is boxed because its writes
   disagree: `t = buf.last` and `t = Text.new` both reach `buf << t`, and the
   Text is an element of another class that the pointer array would hold
   under the wrong struct. Its writes are the evidence it has: a plain `=`,
   `||=` or `&&=` gives its value's class. A value that comes in another way
   (a parameter's or a block parameter's, a multiple-assignment or rescue
   target, an op-assign) is not seen here, so the local is no evidence of
   one class (-2): taken as its writes alone, `t = A.new if t.nil?; a << t`
   narrowed `a` to A while t could hold the B a caller passed. */
static int oa_local_write_evidence(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  int s = c->nscope[node];
  const char *nm = nt_str(nt, node, "name");
  if (!nm || s < 0 || s >= c->nscopes) return -2;
  LocalVar *lv = scope_local(&c->scopes[s], nm);
  if (!lv || lv->is_param || lv->is_block_param) return -2;
  int cls = -1;
  for (int w = comp_lvw_first_sc(c, s, nm); w >= 0 && cls != -2; w = comp_lvw_next_sc(c, w)) {
    const char *wn = nt_str(nt, w, "name");
    if (c->nscope[w] != s || !wn || !sp_streq(wn, nm)) continue;
    NodeKind wk = nt_kind(nt, w);
    if (wk == NK_LocalVariableWriteNode || wk == NK_LocalVariableOrWriteNode || wk == NK_LocalVariableAndWriteNode)
      cls = oa_cls_join(c, cls, oa_obj_class_of(c, nt_ref(nt, w, "value")));
    else cls = -2;
  }
  return cls;
}
static int oa_elem_recv_slot(Compiler *c, int recv, const int *read_slot, const int *par, int nc,
                             LocalVar **wlv, int nwlv);
/* oa_elem_evidence's case of a call whose receiver is an element of another
   slot A that narrowed to class K last round: *ec becomes the program class
   the call answers on a K, noted to hold only if A narrows to K again. Left
   as it is for any other answer. */
static void oa_elem_call_evidence(Compiler *c, OAS *sl, int S, int node, const int *read_slot, int *ec) {
  int recv = nt_ref(c->nt, node, "receiver");
  if (recv < 0 || recv >= c->nt->count || face_of(recv) != TY_UNKNOWN || an_face_pinned(recv)) return;
  int A = oa_elem_recv_slot(c, recv, read_slot, comp_parent_map(c), c->nt->count, NULL, 0);
  if (A < 0 || A == S || !ty_is_obj_array(sl[A].old_pin)) return;
  int K = ty_obj_array_class(sl[A].old_pin);
  an_pure_read_begin();
  an_face_push(recv, ty_object(K));
  TyKind r = infer_call(c, node);
  an_face_pop();
  an_pure_read_end();
  if (!ty_is_object(r) || comp_ty_ary_root(c, r) >= 0) return;
  *ec = ty_object_class(r);
  oa_note_elem_from(S, A, K, 1);
}
/* element evidence from one value flowing into slot S, noting an empty
   literal for the stamp above and a boxed element for the row check at
   resolution. An element of another slot (`node.links << nodes[j]`) reads
   boxed while that slot is decided again this round, though it holds the
   class the slot narrowed to last round: that class is the evidence, as a
   local written from the read already gives it (`nb = nodes[j]` keeps the
   type of last round), noted to hold only if the slot narrows to it again */
/* A row literal whose every element is boxed: it tells no kind */
static int oa_boxed_row(Compiler *c, int node) {
  if (g_promote_mode || node < 0 || nt_kind(c->nt, node) != NK_ArrayNode || infer_type(c, node) != TY_POLY_ARRAY) return 0;
  int en = 0; const int *els = nt_arr(c->nt, node, "elements", &en);
  int boxed = en > 0;
  for (int k = 0; k < en && boxed; k++) boxed = nt_kind(c->nt, els[k]) != NK_SplatNode && infer_type(c, els[k]) == TY_POLY;
  return boxed;
}
/* A boxed parameter or block parameter: oa_local_write_evidence sees no write of it, so its kind is unknown, not another. */
static int oa_boxed_param(Compiler *c, int node) {
  if (node < 0 || nt_kind(c->nt, node) != NK_LocalVariableReadNode || infer_type(c, node) != TY_POLY) return 0;
  const char *nm = nt_str(c->nt, node, "name");
  int s = c->nscope[node];
  LocalVar *lv = nm && s >= 0 && s < c->nscopes ? scope_local(&c->scopes[s], nm) : NULL;
  return lv && (lv->is_param || lv->is_block_param);
}
/* A boxed value, or the general Array a value other than a literal has: nothing says it is a row of the kind the other
   rows are, and nothing that it is of another. The Array it is put in stays boxed, which holds and reads any row. */
static int oa_untold_row(Compiler *c, int node) {
  TyKind t = node >= 0 ? infer_type(c, node) : TY_UNKNOWN;
  return t == TY_POLY || (t == TY_POLY_ARRAY && nt_kind(c->nt, node) != NK_ArrayNode);
}
/* Is call node an element read of slot S (`t[i]`, `t.first`)? (Not a
   removal: a table of rows has no typed one, and a removed row a local holds
   may be widened where the table's own rows are not.) */
static int oa_own_taken(Compiler *c, OAS *sl, int S, int node, const int *read_slot, const int *par) {
  /* (an index that is not an Integer may take a slice, which is no row) */
  int argc; const int *argv = nt_call_args(c->nt, node, &argc);
  if (argc == 1 && infer_type(c, argv[0]) != TY_INT) return 0;
  int A = oa_elem_recv_slot(c, node, read_slot, par, c->nt->count, NULL, 0);
  return A >= 0 && oa_uf_find(sl, A) == oa_uf_find(sl, S);
}
/* Is node an element of slot S itself: an element read of S (oa_own_taken), or
   a local whose every write is one (`r = t[i]`)? Put back into S, such a row (or
   object) is one of S's own kind, whatever S narrows to. */
static int oa_own_elem(Compiler *c, OAS *sl, int S, int node, const int *read_slot) {
  const NodeTable *nt = c->nt;
  if (node < 0 || node >= c->nt->count) return 0;
  const int *par = comp_parent_map(c);
  NodeKind k = nt_kind(nt, node);
  if (k == NK_CallNode) return oa_own_taken(c, sl, S, node, read_slot, par);
  if (k != NK_LocalVariableReadNode) return 0;
  int s = c->nscope[node];
  const char *nm = nt_str(nt, node, "name");
  if (!nm || s < 0 || s >= c->nscopes) return 0;
  LocalVar *lv = scope_local(&c->scopes[s], nm);
  if (!lv || lv->is_param || lv->is_block_param) return 0;
  int any = 0;
  for (int w = comp_lvw_first_sc(c, s, nm); w >= 0; w = comp_lvw_next_sc(c, w)) {
    const char *wn = nt_str(nt, w, "name");
    if (c->nscope[w] != s || !wn || !sp_streq(wn, nm)) continue;
    if (nt_kind(nt, w) != NK_LocalVariableWriteNode) return 0;
    int v = nt_ref(nt, w, "value");
    if (v < 0 || nt_kind(nt, v) != NK_CallNode || !oa_own_taken(c, sl, S, v, read_slot, par)) return 0;
    any = 1;
  }
  return any;
}
static int oa_elem_evidence(Compiler *c, OAS *sl, int S, int node, const int *read_slot) {
  int whole = node;
  /* a sequence's value is its last statement's (`t << (f; x)`): the rows
     before it are run for their effects, and are no element */
  while (node >= 0 && nt_kind(c->nt, node) == NK_ParenthesesNode) {
    int body = nt_ref(c->nt, node, "body"), bn = 0;
    const int *bb = body >= 0 && nt_kind(c->nt, body) == NK_StatementsNode ? nt_arr(c->nt, body, "body", &bn) : NULL;
    if (!bb || bn < 1) break;
    node = bb[bn - 1];
  }
  oa_note_empty(c, S, node);
  /* a row moved within its own table (`t << t[0]`, `r = t[2]; t.insert(0, r)`,
     a swap through two locals) is no evidence either way: it is of the kind
     the table is, typed with it once the table narrows */
  if (oa_own_elem(c, sl, S, node, read_slot)) return -1;
  /* (not a row of another kind against a seed: the slot stays the boxed array) */
  if (oa_boxed_row(c, node) || oa_boxed_param(c, node)) { sl[S].alive = 0; return -1; }
  int ec, boxed = 0;
  if (node >= 0 && infer_type(c, node) == TY_POLY) {
    sl[S].poly_elem = 1; boxed = 1;
    ec = nt_kind(c->nt, node) == NK_LocalVariableReadNode ? oa_local_write_evidence(c, node) : oa_obj_class_of(c, node);
  }
  else ec = oa_obj_class_of(c, node);
  /* (a call a pass split into a sequence, a method_missing's among them, keeps its class facts on the sequence) */
  if (ec == -1 && boxed && whole != node && oa_boxed_class_of(c, whole) == -2) ec = -2;
  if (ec == -2 && oa_untold_row(c, node)) { sl[S].alive = 0; return -1; }
  if (ec == -1 && node >= 0 && nt_kind(c->nt, node) == NK_CallNode) {
    int A = oa_elem_recv_slot(c, node, read_slot, comp_parent_map(c), c->nt->count, NULL, 0);
    if (A >= 0 && A != S && ty_is_obj_array(sl[A].old_pin)) {
      ec = ty_obj_array_class(sl[A].old_pin);
      oa_note_elem_from(S, A, ec, 0);
    }
    /* A call on such an element (`bt << @fits[0].encode(n)`) reads boxed for
       the same reason: its answer is the one the call has on the class A
       narrowed to last round, asked with the receiver pinned to it (as
       widen_hashsub_copy_answer asks), and holds only as that does */
    else oa_elem_call_evidence(c, sl, S, node, read_slot, &ec);
  }
  /* a neutral element that is no empty row (a nil, a value with no type
     yet): the rows' own pushes cannot decide such a table (oa_row_use) */
  if (ec == -1 && !is_empty_array_literal(c->nt, node, c->node_cap)) sl[S].odd_elem = 1;
  if (ec == -1 && boxed) sl[S].open_elem = 1;
  return ec;
}
/* Is node an Array built where it stands, with nothing it holds yet seen
   elsewhere: an empty `[]`, or the builtin `Array.new(n) { ... }` whose
   block's value, the element evidence (oa_classify_value), is an object (a
   block of rows is a table's, which infer_new_call does not build at the
   kind the pass settles)? */
static int oa_built_array_arg(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (node < 0) return 0;
  if (nt_kind(nt, node) == NK_ArrayNode) return is_empty_array_literal(nt, node, c->node_cap);
  if (nt_kind(nt, node) != NK_CallNode) return 0;
  int r = nt_ref(nt, node, "receiver");
  if (r < 0 || nt_kind(nt, r) != NK_ConstantReadNode || !is_array_new(nt_str(nt, r, "name"), nt_str(nt, node, "name")))
    return 0;
  if (cplan_const_user(c, node, r, 1).mi >= 0) return 0;
  int blk = nt_ref(nt, node, "block");
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return 0;
  /* (the block builds the elements only after an Integer size or none:
     `Array.new(xs) { ... }` copies xs and drops the block) */
  int an = 0; const int *av = nt_call_args(nt, node, &an);
  if (an > 1 || (an == 1 && infer_type(c, av[0]) != TY_INT)) return 0;
  int body = nt_ref(nt, blk, "body"), bn = 0;
  const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  return bn > 0 && bb && ty_is_object(infer_type(c, bb[bn - 1]));
}
/* `[A.new, A.new]` or `[[5, 6], [7, 8]]` passed straight to a method: a
   literal of objects, or with `rows` of Integer or Float rows, only, built
   at the parameter's kind when that narrows (oa_note_src). Which of them it
   holds, and whether they agree, is the evidence oa_classify_value reads. */
static int oa_vetted_literal(Compiler *c, int node, int rows) {
  const NodeTable *nt = c->nt;
  if (node < 0 || nt_kind(nt, node) != NK_ArrayNode) return 0;
  int en = 0; const int *el = nt_arr(nt, node, "elements", &en);
  for (int e = 0; e < en; e++) {
    TyKind et = nt_kind(nt, el[e]) == NK_SplatNode ? TY_UNKNOWN : infer_type(c, el[e]);
    if (!ty_is_object(et) && !(rows && (ty_is_num_array(et)))) return 0;
  }
  return en > 0;
}
/* Is blk a comparator block: the two elements it orders, each a plain
   parameter (sort's, min's and max's)? */
static int oa_comparator_block(Compiler *c, int blk) {
  return !(block_param_name(c, blk, 2) || block_param_is_multi(c, blk, 0) || block_param_is_multi(c, blk, 1) ||
           block_opt_name(c, blk, 0) || block_post_name(c, blk, 0) || block_keyword_name(c, blk, 0) ||
           block_rest_marker(c, blk));
}
/* The filters: 1 for reject!, select! and filter!, which answer the array
   or nil, and for delete_if, keep_if, sort_by! and sort!, which answer the
   array, and 2 for select, filter, reject, sort_by and sort, which answer a
   new array of the same elements. A sort's block is its comparator (below);
   any other block takes the element as one plain parameter, or
   none, and is not a block whose parameters desugar_builtin_iter_block_shapes
   lowered; 0 for any other call. */
static int oa_filter_name_kind(const char *nm) {
  if (!nm) return 0;
  if (sp_streq(nm, "sort!") || is_select_reject_bang(nm) || sp_streq(nm, "delete_if") ||
      sp_streq(nm, "keep_if") || sp_streq(nm, "sort_by!")) return 1;
  if (sp_streq(nm, "sort") || is_select_alias(nm) || sp_streq(nm, "reject") ||
      sp_streq(nm, "sort_by")) return 2;
  return 0;
}
static int oa_filter_call(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  int kind = oa_filter_name_kind(nm);
  if (!kind) return 0;
  int blk = nt_ref(nt, id, "block");
  int args = nt_ref(nt, id, "arguments"), argc = 0;
  if (args >= 0) nt_arr(nt, args, "arguments", &argc);
  if (argc != 0 || blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return 0;
  if (nt_pass_flag(nt, blk, NT_PF_BS_LOWERED)) return 0;
  /* a comparator takes the two elements it orders, each a plain parameter:
     sort answers a new array of them, sort! the array itself */
  if (is_sort_family(nm))
    return oa_comparator_block(c, blk) ? kind : 0;
  if (block_param_name(c, blk, 1) || block_param_is_multi(c, blk, 0) || block_opt_name(c, blk, 0) ||
      block_post_name(c, blk, 0) || block_keyword_name(c, blk, 0) || block_rest_marker(c, blk)) return 0;
  return kind;
}
/* narrow_object_arrays' last arm for a call on slot S: a filter claims its
   receiver recv, and any other call answers 0, which kills the slot. The
   filters bind an sp_X * element, as the walks do (bit 1), and have
   emitters for an object array only (the removes bit). A filter with a bang
   answers the array or nil, which a consumer would read as the boxed array:
   it narrows only where its value is thrown away (walk_disc). A filter
   without a bang answers a new array of the same class, an edge to the slot
   that takes it (call_ret), or a value thrown away: value_ok also passes
   the last statement of a block, whose value the block's caller reads, so
   the copy needs walk_disc too. delete_if, keep_if, sort! and sort_by! never
   answer nil: their value is the receiver itself, the same edge to the slot
   as a copy's. Killed with the nil-answering bangs, `def drop(n) =
   @items.delete_if { ... }` left @items a poly array wherever drop's value
   was read, an --ext-entry's return among them. */
/* Per-round state for narrow_object_arrays and its static helpers:
   flags[id] packs walk_disc state (bits 0..1: 0 uncomputed, 1 yes, 2 no),
   OA_VOK_NONRET_TAIL (bit 2: last statement of a method body without a return
   slot), OA_VOK_FORBID (bit 3: filter arm with !disc), and on-demand direct
   walk_disc memo (bits 4..5: 0 uncomputed, 0x10 yes, 0x20 no). */
#define OA_WD_MASK         3u
#define OA_WD_YES          1u
#define OA_WD_NO           2u
#define OA_VOK_NONRET_TAIL 4u
#define OA_VOK_FORBID      8u
#define OA_WD_DIR_MASK     0x30u
#define OA_WD_DIR_YES      0x10u
#define OA_WD_DIR_NO       0x20u
typedef struct {
  OAS *sl;
  int n, nc;
  int *read_slot, *rnodes, nrnodes, crnodes;
  int *call_ret, *ret_nodes, nret_nodes, cret_nodes;
  char *claimed;
  unsigned char *flags;
  const int *par;
  int walk_disc_built;
  unsigned char *dead, *has_lv_slot;
  int **ivslot, *return_slot;
  int has_const_slot;
  ANameHash ivnames, const_names;
  struct OaSpelled *named;   /* the round's names (oa_call_value_dropped), from step 4 on */
} OaCtx;
static int oa_ignores_block_value(Compiler *c, int call);
static void oa_walk_disc(Compiler *c, unsigned char *flags, int nc);
static inline void oa_set_read_slot(OaCtx *ctx, int nid, int si) {
  if (si < 0 || nid < 0 || nid >= ctx->nc) return;
  if (ctx->read_slot[nid] < 0) {
    SP_VEC_ENSURE(ctx->rnodes, ctx->crnodes, ctx->nrnodes + 1, 128);
    ctx->rnodes[ctx->nrnodes++] = nid;
  }
  ctx->read_slot[nid] = si;
}
static inline void oa_set_call_ret(OaCtx *ctx, int nid, int R) {
  if (R < 0 || nid < 0 || nid >= ctx->nc) return;
  if (ctx->call_ret[nid] < 0) {
    SP_VEC_ENSURE(ctx->ret_nodes, ctx->cret_nodes, ctx->nret_nodes + 1, 64);
    ctx->ret_nodes[ctx->nret_nodes++] = nid;
  }
  ctx->call_ret[nid] = R;
}
static void oa_walk_disc_ensure_built(Compiler *c, OaCtx *ctx) {
  if (ctx->walk_disc_built) return;
  for (int i = 0; i < ctx->nc; i++) ctx->flags[i] &= (unsigned char)~(OA_WD_MASK | OA_WD_DIR_MASK);
  oa_walk_disc(c, ctx->flags, ctx->nc);
  ctx->walk_disc_built = 1;
}
static inline int oa_par_shared(const NodeTable *nt, int id) {
  return id >= 0 && nt->par_nref && id < nt->par_cap && nt->par_nref[id] > 1;
}
static int oa_is_walk_disc_direct(Compiler *c, OaCtx *ctx, int cur, int depth) {
  if (cur < 0 || cur >= ctx->nc || depth > 64) return 0;
  if (ctx->walk_disc_built) return (ctx->flags[cur] & OA_WD_YES) != 0;
  unsigned dm = ctx->flags[cur] & OA_WD_DIR_MASK;
  if (dm) return dm == OA_WD_DIR_YES;
  const NodeTable *nt = c->nt;
  if (!ctx->par || oa_par_shared(nt, cur)) goto fallback;
  int yes = 0;
  int p = ctx->par[cur];
  if (p >= 0 && p < ctx->nc && nt_kind(nt, p) == NK_StatementsNode) {
    int bn = 0; const int *bl = nt_arr(nt, p, "body", &bn);
    if (bn > 0 && bl[bn - 1] != cur) {
      yes = 1;
    }
    else if (bn > 0 && bl[bn - 1] == cur) {
      if (oa_par_shared(nt, p)) goto fallback;
      int gp = ctx->par[p];
      if (gp >= 0 && gp < ctx->nc) {
        NodeKind gk = nt_kind(nt, gp);
        if (gk == NK_ProgramNode && nt_ref(nt, gp, "statements") == p) yes = 1;
        else if (nt_is_while_or_until_kind(gk) && nt_ref(nt, gp, "statements") == p) yes = 1;
        else if (gk == NK_BlockNode && nt_ref(nt, gp, "body") == p) {
          if (oa_par_shared(nt, gp)) goto fallback;
          int call = ctx->par[gp];
          if (call >= 0 && call < ctx->nc && nt_kind(nt, call) == NK_CallNode &&
              nt_ref(nt, call, "block") == gp && oa_ignores_block_value(c, call))
            yes = 1;
        }
        else if (gk == NK_LambdaNode && nt_int(nt, gp, "cap_iife", 0) && nt_ref(nt, gp, "body") == p) {
          if (oa_par_shared(nt, gp)) goto fallback;
          int call = ctx->par[gp];
          if (call >= 0 && call < ctx->nc && nt_kind(nt, call) == NK_CallNode &&
              nt_ref(nt, call, "receiver") == gp)
            yes = oa_is_walk_disc_direct(c, ctx, call, depth + 1);
        }
      }
    }
  }
  if (!ctx->walk_disc_built)
    ctx->flags[cur] = (unsigned char)((ctx->flags[cur] & ~OA_WD_DIR_MASK) | (yes ? OA_WD_DIR_YES : OA_WD_DIR_NO));
  return yes;
fallback:
  oa_walk_disc_ensure_built(c, ctx);
  return (ctx->flags[cur] & OA_WD_YES) != 0;
}
static int oa_is_walk_disc(Compiler *c, OaCtx *ctx, int id) {
  if (id < 0 || id >= ctx->nc) return 0;
  unsigned wd = ctx->flags[id] & OA_WD_MASK;
  if (wd) return wd == OA_WD_YES;
  if (oa_is_walk_disc_direct(c, ctx, id, 0)) {
    ctx->flags[id] = (unsigned char)((ctx->flags[id] & ~OA_WD_MASK) | OA_WD_YES);
    return 1;
  }
  const NodeTable *nt = c->nt;
  if (!ctx->par || nt_kind(nt, id) != NK_CallNode) return 0;
  int cur = id;
  for (int budget = nt->count; budget > 0; budget--) {
    int p = ctx->par[cur];
    if (p < 0 || p >= ctx->nc || !vp_is_value_edge(nt, p, cur, VPS_ALL)) break;
    if ((nt_kind(nt, p) == NK_OrNode || nt_kind(nt, p) == NK_AndNode) &&
        cur == nt_ref(nt, p, "left")) break;
    cur = p;
    unsigned pwd = ctx->flags[cur] & OA_WD_MASK;
    if (pwd) {
      ctx->flags[id] = (unsigned char)((ctx->flags[id] & ~OA_WD_MASK) | pwd);
      return pwd == OA_WD_YES;
    }
    if (oa_is_walk_disc_direct(c, ctx, cur, 0)) {
      ctx->flags[id] = (unsigned char)((ctx->flags[id] & ~OA_WD_MASK) | OA_WD_YES);
      return 1;
    }
  }
  ctx->flags[id] = (unsigned char)((ctx->flags[id] & ~OA_WD_MASK) | OA_WD_NO);
  return 0;
}
static int oa_instance_slot(Compiler *c, OaCtx *ctx, int id);
/* Is `w` a write of an ivar the pass tracks, which step 5 classifies the value of, whose own value is dropped? */
static int oa_ivar_write_tracked(Compiler *c, const OaCtx *ctx, int w) {
  if (!ctx->ivnames.n || nt_kind(c->nt, w) != NK_InstanceVariableWriteNode || (ctx->dead && ctx->dead[w]) || !ctx->par ||
      w >= ctx->nc)
    return 0;
  /* (the write's own value goes nowhere the pass models unless the write is a statement with a statement after
     it: an argument, a return or block value, an element or the right side of another write is a use) */
  int p = ctx->par[w], bn = 0;
  if (p < 0 || p >= ctx->nc || nt_kind(c->nt, p) != NK_StatementsNode) return 0;
  const int *bl = nt_arr(c->nt, p, "body", &bn);
  if (bn < 2 || bl[bn - 1] == w) return 0;
  return oa_instance_slot(c, (OaCtx *)ctx, w) >= 0;
}
static int oa_branches_all_valued(const NodeTable *nt, int v);
static int oa_local_slot(Compiler *c, const OaCtx *ctx, int id);
static int oa_is_walk_disc(Compiler *c, OaCtx *ctx, int id);
static int oa_call_value_dropped(Compiler *c, const int *par, struct OaSpelled *named, int v, int depth);
/* A tail's value is thrown away: where it stands, by a walk that drops it,
   or by a block of the program's own iterator whose yields drop theirs. */
static int oa_tail_value_dropped(Compiler *c, const OaCtx *ctx, int id) {
  if (oa_value_dropped(c, id) || oa_is_walk_disc(c, (OaCtx *)ctx, id)) return 1;
  return ctx->named && oa_call_value_dropped(c, ctx->par, ctx->named, id, 0);
}
/* Does the path from `st` up to `top` (inclusive) stay inside the if/unless
   shapes that oa_classify_value descends into for a local-variable slot? */
static int oa_only_if_chain(const NodeTable *nt, const int *par, int nc, int st, int top) {
  int cur = st;
  for (int budget = nc; budget > 0 && cur >= 0 && cur < nc; budget--) {
    NodeKind k = nt_kind(nt, cur);
    if (k != NK_IfNode && k != NK_UnlessNode && k != NK_ElseNode && k != NK_StatementsNode) return 0;
    if (cur == top) return 1;
    cur = par[cur];
  }
  return 0;
}
/* Is `id` a statement that is no block's or lambda's tail? A branch's tail that lands in a method's value is one. */
static int oa_branch_tail(Compiler *c, const OaCtx *ctx, int id) {
  const NodeTable *nt = c->nt;
  int p = id >= 0 && id < ctx->nc && ctx->par ? ctx->par[id] : -1;
  if (p < 0 || nt_kind(nt, p) != NK_StatementsNode || (ctx->flags[id] & (OA_VOK_FORBID | OA_VOK_NONRET_TAIL))) return 0;
  VpUp up;
  if (vp_climb(nt, ctx->par, id, VPS_ALL, &up) != VPU_ENDED || up.parent < 0) return 0;
  return nt_kind(nt, up.parent) == NK_DefNode;
}
/* Is `id`, a statement of `st` (NK_StatementsNode), either dropped or consumed
   only by a slot that step 5 models? A non-tail statement is always dropped;
   the last statement of `st` flows up through branches, begins or parens to
   its consumer, so a tail ending a branch of a method body (including a
   version entry's if-chain), an untracked write, a call argument, a return,
   or a value-read block or class body must not pass as a discarded statement. */
static int oa_stmt_value_ok(Compiler *c, const OaCtx *ctx, int st, int id) {
  const NodeTable *nt = c->nt;
  int bn = 0;
  const int *bl = nt_arr(nt, st, "body", &bn);
  if (bn == 0 || bl[bn - 1] != id) return 1;
  if (oa_tail_value_dropped(c, ctx, id)) return 1;
  VpUp up;
  if (vp_climb(nt, ctx->par, id, VPS_ALL, &up) != VPU_ENDED || up.parent < 0 || up.reach) return 0;
  NodeKind ek = nt_kind(nt, up.parent);
  for (int depth = 0; depth < 64 &&
       (ek == NK_ClassNode || ek == NK_ModuleNode || ek == NK_SingletonClassNode) &&
       nt_ref(nt, up.parent, "body") == up.node; depth++) {
    int cls_n = up.parent;
    if (oa_tail_value_dropped(c, ctx, cls_n)) return 1;
    if (vp_climb(nt, ctx->par, cls_n, VPS_ALL, &up) != VPU_ENDED || up.parent < 0 || up.reach) return 0;
    ek = nt_kind(nt, up.parent);
  }
  if (ek == NK_DefNode && nt_ref(nt, up.parent, "body") == up.node) {
    int s = id < c->node_cap ? c->nscope[id] : -1;
    if (s >= 0 && s < c->nscopes && c->scopes[s].def_node == up.parent) {
      if (scope_is_initialize(&c->scopes[s]) && !c->scopes[s].init_value) return 1;
      if (up.node == st && up.branches == 0 && ctx->return_slot && ctx->return_slot[s]) return 1;
    }
    return 0;
  }
  if (ek == NK_LocalVariableWriteNode && nt_ref(nt, up.parent, "value") == up.node) {
    return oa_local_slot(c, (OaCtx *)ctx, up.parent) >= 0 &&
           oa_only_if_chain(nt, ctx->par, ctx->nc, st, up.node) &&
           oa_branches_all_valued(nt, up.node);
  }
  return 0;
}
static int oa_is_value_ok(Compiler *c, const OaCtx *ctx, int id) {
  if (id < 0 || id >= ctx->nc) return 0;
  if (ctx->flags[id] & OA_VOK_FORBID) return 0;
  const NodeTable *nt = c->nt;
  if (ctx->par && !oa_par_shared(nt, id)) {
    int p = ctx->par[id];
    if (p < 0 || p >= ctx->nc) return 0;
    NodeKind pk = nt_kind(nt, p);
    if (pk == NK_StatementsNode) {
      if (ctx->flags[id] & OA_VOK_NONRET_TAIL) return 0;
      /* the last statement in parentheses is their value: where they are
         an operand, it is used as the parentheses are (`[x] + (list)`
         passes list's Array on). A method's body or a statement of its own
         keeps the reading below, which the method's return slot covers. */
      { int bn = 0; const int *bl = nt_arr(nt, p, "body", &bn);
        int pp = ctx->par[p];
        if (bn > 0 && bl[bn - 1] == id && pp >= 0 && pp < ctx->nc && nt_kind(nt, pp) == NK_ParenthesesNode) {
          int gp = ctx->par[pp];
          NodeKind gk = gp >= 0 && gp < ctx->nc ? nt_kind(nt, gp) : NK_StatementsNode;
          if (gk != NK_DefNode && gk != NK_StatementsNode) return oa_is_value_ok(c, ctx, pp);
        } }
      return oa_stmt_value_ok(c, ctx, p, id);
    }
    if (pk == NK_LocalVariableWriteNode && ctx->has_lv_slot && nt_ref(nt, p, "value") == id &&
        oa_local_slot(c, ctx, p) >= 0) return 1;
    if (pk == NK_InstanceVariableWriteNode && nt_ref(nt, p, "value") == id && oa_ivar_write_tracked(c, ctx, p)) return 1;
    return 0;
  }
  if (ctx->ivnames.n) {
    NT_FOREACH_KIND(nt, NK_InstanceVariableWriteNode, w)
      if (nt_ref(nt, w, "value") == id && oa_ivar_write_tracked(c, ctx, w)) return 1;
  }
  if (ctx->has_lv_slot) {
    NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, w) {
      if (nt_ref(nt, w, "value") == id && oa_local_slot(c, ctx, w) >= 0) return 1;
    }
  }
  if (ctx->flags[id] & OA_VOK_NONRET_TAIL) return 0;
  NT_FOREACH_KIND(nt, NK_StatementsNode, st) {
    int bn = 0; const int *bl = nt_arr(nt, st, "body", &bn);
    for (int i = 0; i < bn; i++) if (bl[i] == id) return 1;
  }
  return 0;
}
static int oa_filter_arm(Compiler *c, OaCtx *ctx, int id, int recv, int S) {
  int fk = oa_filter_call(c, id);
  if (!fk) return 0;
  ctx->claimed[recv] = 1;
  ctx->sl[S].removes = 1;
  ctx->sl[S].row_iter |= 1;
  int disc = oa_is_walk_disc(c, ctx, id);
  const char *fnm = nt_str(c->nt, id, "name");
  int self_ans = fk == 1 && fnm && !is_select_reject_bang(fnm);
  if (fk == 1 && !self_ans && !disc) ctx->sl[S].alive = 0;
  if ((fk == 2 || self_ans) && id < ctx->nc) {
    oa_set_call_ret(ctx, id, S);
    if (!disc) ctx->flags[id] |= OA_VOK_FORBID;
  }
  return 1;
}
/* Is call id one of Kernel's printers (`p t`, `puts t`, `print t`, `pp t`)
   that takes its arguments as they are? It only reads them, boxed: a table
   of Integer, Float or String rows goes in by reference with what its rows are
   (sp_box_ptr_array_k), which the boxed inspect and puts render, so a
   local or ivar read of it, or a method's value, handed to one does not
   escape (an Array of objects does: an exception among them would render
   as an Object). `p` and `pp` answer their argument, so only where that
   value is thrown away (walk_disc). Not where the program defines a method
   of the printer's name, at the top or one the call reaches in a class, or
   an Array#inspect or #to_s the boxed rendering would not call. */
/* Is method scope mi the pp package's Kernel#pp (packages/pp/pp.rb, a pre-installed package's file)? It
   prints its arguments as p does, laid out over lines, and reads them only through their own inspect and
   pretty_print: a table handed it is read boxed by reference as p's is. */
static int oa_package_pp(Compiler *c, int mi) {
  const NodeTable *nt = c->nt;
  Scope *m = mi >= 0 && mi < c->nscopes ? &c->scopes[mi] : NULL;
  if (!m || !m->name || !sp_streq(m->name, "pp") || m->def_node < 0) return 0;
  int fid = (int)nt_int(nt, m->def_node, "node_file", -1);
  const char *path = fid >= 0 ? nt_file_path(nt, fid) : NULL;
  size_t pl = path ? strlen(path) : 0;
  return fid >= 0 && nt_file_tier(nt, fid) == SP_LIB_PACKAGE && pl >= 9 && strcmp(path + pl - 9, "/pp/pp.rb") == 0;
}
/* ...and is there one, the method a bare `pp` given its `self` receiver runs where no method of the program
   answers it (asked once per scope table) */
static struct { const Compiler *at; int nsc, yes; } g_oa_pkg_pp = { NULL, -1, 0 };
static int oa_has_package_pp(Compiler *c) {
  if (g_oa_pkg_pp.at != c || g_oa_pkg_pp.nsc != c->nscopes) {
    g_oa_pkg_pp.at = c; g_oa_pkg_pp.nsc = c->nscopes; g_oa_pkg_pp.yes = 0;
    for (int i = 0; i < c->nscopes && !g_oa_pkg_pp.yes; i++) g_oa_pkg_pp.yes = oa_package_pp(c, i);
  }
  return g_oa_pkg_pp.yes;
}
static int oa_printer_takes_args(Compiler *c, OaCtx *ctx, int id) {
  const NodeTable *nt = c->nt;
  /* (--int-overflow=promote: a row's Integer may widen to a boxed one after
     this pass, `[x, i]` with i a promoted counter, and the row is then built
     boxed, which a table of unboxed rows cannot hold: the printer keeps
     reading the table as an escape there) */
  if (g_promote_mode) return 0;
  /* (a bare call of the pp package's pp is given its `self` receiver once the package's Kernel#pp answers it) */
  int r = nt_kind(nt, id) == NK_CallNode ? nt_ref(nt, id, "receiver") : -1, self_recv = r >= 0 && nt_kind(nt, r) == NK_SelfNode;
  if (nt_kind(nt, id) != NK_CallNode || (r >= 0 && !self_recv) || nt_ref(nt, id, "block") >= 0) return 0;
  const char *nm = nt_str(nt, id, "name");
  if (!nm) return 0;
  int answers_arg = is_inspect_print(nm);
  if (!answers_arg && !sp_streq(nm, "puts") && !sp_streq(nm, "print")) return 0;
  if (answers_arg && !oa_is_walk_disc(c, ctx, id)) return 0;
  int own = call_target(c, id, -1, nm, CT_TOP, NULL);
  if (own < 0) own = comp_self_call_mi(c, id, nm);
  if (own >= 0 ? !oa_package_pp(c, own) : self_recv && !oa_has_package_pp(c)) return 0;
  if (cplan_builtin_overridden(c, "Array", "inspect") || cplan_builtin_overridden(c, "Array", "to_s")) return 0;
  int args = nt_ref(nt, id, "arguments");
  if (args < 0 || nt_args_has_splat(nt, args) || nt_args_has_keywords(nt, args)) return 0;
  int argc = 0; nt_arr(nt, args, "arguments", &argc);
  return argc > 0;
}
/* Does the block parameter `nm` (a local of scope s) that a walk binds to
   each row of a table keep that row a row of kind `row`? A typed row holds
   one kind of element. `r.unshift(1.5)`, `r.fill(2.5)`, `r.map! { |v| v *
   1.5 }` or `x = r; x << 2.5` in the walk put another kind of value in the
   row: CRuby's row holds it, and the typed row cut it to an Integer or lost
   it. So a read of the parameter (or of a local it is written to) must not
   be the receiver of a store of a value whose type is known and is not the
   element's. Numeric stores check a boxed value at runtime. A String
   store expects a String handle, so a mixed result needs a boxed row. */
static int walk_row_value_fits(TyKind vt, TyKind et) {
  if (et == TY_STRING && vt == TY_POLY) return 0;
  return vt == et || ty_is_untyped(vt);
}
/* ...and a value whose own shape says its kind, whatever the round has
   typed so far: a literal, or arithmetic on a Float literal (`i * 0.5`) */
static TyKind walk_row_literal_kind(const NodeTable *nt, int v, int depth) {
  switch (nt_kind(nt, v)) {
  case NK_IntegerNode: return TY_INT;
  case NK_FloatNode: return TY_FLOAT;
  case NK_StringNode: case NK_InterpolatedStringNode: return TY_STRING;
  case NK_SymbolNode: case NK_ArrayNode:
  case NK_HashNode: case NK_NilNode: case NK_TrueNode: case NK_FalseNode: case NK_RationalNode:
  case NK_ImaginaryNode: case NK_RangeNode:
    return TY_POLY;   /* no row's element */
  case NK_ParenthesesNode: {
    int b = nt_ref(nt, v, "body"), n = 0;
    const int *bb = b >= 0 && nt_kind(nt, b) == NK_StatementsNode ? nt_arr(nt, b, "body", &n) : NULL;
    return n == 1 && depth < 8 ? walk_row_literal_kind(nt, bb[0], depth + 1) : TY_UNKNOWN;
  }
  case NK_CallNode: {
    const char *op = nt_str(nt, v, "name");
    int rv = nt_ref(nt, v, "receiver"), a = nt_ref(nt, v, "arguments"), an = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
    if (!op || rv < 0 || an != 1 || depth >= 8 ||
        !(sp_streq(op, "+") || sp_streq(op, "-") || sp_streq(op, "*") || sp_streq(op, "/") || sp_streq(op, "**")))
      return TY_UNKNOWN;
    TyKind l = walk_row_literal_kind(nt, rv, depth + 1), r = walk_row_literal_kind(nt, av[0], depth + 1);
    return l == TY_FLOAT || r == TY_FLOAT ? TY_FLOAT : TY_UNKNOWN;
  }
  default: return TY_UNKNOWN;
  }
}
static int walk_row_store_fits(Compiler *c, int v, TyKind et) {
  TyKind lk = walk_row_literal_kind(c->nt, v, 0);
  if (lk != TY_UNKNOWN && lk != et) return 0;
  return walk_row_value_fits(infer_type(c, v), et);
}
static int walk_row_param_kept(Compiler *c, int s, const char *nm, TyKind row, int depth, int local);
static int walk_row_variable_kept(Compiler *c, int w, TyKind row, int depth);
static int walk_row_answers_kept(Compiler *c, int ms, const char *mn, int any_args, TyKind row, int depth);
/* A read r yielded by a method of the program (an Enumerable method a
   builtin defines in Ruby, `yield x, i` in each_with_index): the row goes
   to the block of each call of that method, whose parameter at the same
   place decides. */
/* The yield each node is a direct argument of (-1 for none), made once per
   state of the tree: walk_row_yield_kept asks it of every read, and a walk
   of every yield per read grew with the yields times the reads (scale-test) */
static int walk_row_yield_of(Compiler *c, int r) {
  AnMainCaches *am = an_main_get(c);
  const NodeTable *nt = c->nt;
  if (!am->wry_of.of || am->wry_of.nt != nt || am->wry_of.n_of != nt->count ||
      am->wry_of.ver != nt->version || am->wry_of.edits != nt->edits) {
    free(am->wry_of.of);
    am->wry_of.of = sp_xmalloc(sizeof(int) * ((size_t)nt->count + 1));
    for (int i = 0; i < nt->count; i++) am->wry_of.of[i] = -1;
    for (int y = comp_kind_first(c, NK_YieldNode); y >= 0; y = comp_kind_next(c, y)) {
      if (nt_kind(nt, y) != NK_YieldNode) continue;
      int an; const int *av = nt_call_args(nt, y, &an);
      for (int k = 0; k < an; k++) if (av[k] >= 0 && av[k] < nt->count && am->wry_of.of[av[k]] < 0) am->wry_of.of[av[k]] = y;
    }
    am->wry_of.nt = nt; am->wry_of.n_of = nt->count; am->wry_of.ver = nt->version; am->wry_of.edits = nt->edits;
  }
  return r >= 0 && r < am->wry_of.n_of ? am->wry_of.of[r] : -1;
}
/* walk_row_yield_kept's answers at depth 0, per (method name, single-arg
   yield, place, row kind), for one state of the tree: put >= 0 stores it,
   -1 asks (-1: not known). Keyed by method name rather than scope because
   walk_row_yield_kept scans all calls of mn regardless of the yielding
   scope. */
static int walk_row_yield_memo(Compiler *c, const char *mn, int single, int at, TyKind row, int put) {
  AnMainCaches *am = an_main_get(c);
  const NodeTable *nt = c->nt;
  if (am->wry_memo.nt != nt || am->wry_memo.count != nt->count || am->wry_memo.ver != nt->version ||
      am->wry_memo.edits != nt->edits || am->wry_memo.ty_edits != comp_ty_edits) {
    if (am->wry_memo.tab && am->wry_memo.cap) memset(am->wry_memo.tab, 0, sizeof *am->wry_memo.tab * (size_t)am->wry_memo.cap);
    am->wry_memo.used = 0; am->wry_memo.nt = nt; am->wry_memo.count = nt->count;
    am->wry_memo.ver = nt->version; am->wry_memo.edits = nt->edits; am->wry_memo.ty_edits = comp_ty_edits;
  }
  unsigned h = sp_strhash(mn) ^ ((unsigned)single * 2654435761u) ^ ((unsigned)at * 2246822519u) ^ ((unsigned)row * 3266489917u);
  if (am->wry_memo.cap) {
    unsigned mask = (unsigned)(am->wry_memo.cap - 1), j = h & mask;
    while (am->wry_memo.tab[j].mn) {
      if (am->wry_memo.tab[j].hash == h && am->wry_memo.tab[j].single == single &&
          am->wry_memo.tab[j].at == at && am->wry_memo.tab[j].row == (int)row && sp_streq(am->wry_memo.tab[j].mn, mn)) {
        if (put >= 0) am->wry_memo.tab[j].v = put;
        return am->wry_memo.tab[j].v;
      }
      j = (j + 1) & mask;
    }
    if (put < 0) return -1;
    if ((am->wry_memo.used + 1) * 3 <= am->wry_memo.cap) {
      am->wry_memo.tab[j] = (WrySlot){ mn, h, single, at, (int)row, put };
      am->wry_memo.used++;
      return put;
    }
  } else if (put < 0) return -1;
  int ncap = am->wry_memo.cap ? am->wry_memo.cap * 2 : 256;
  WrySlot *ntab = sp_xcalloc((size_t)ncap, sizeof *ntab);
  unsigned nmask = (unsigned)(ncap - 1);
  for (int i = 0; i < am->wry_memo.cap; i++) {
    if (!am->wry_memo.tab[i].mn) continue;
    unsigned k = am->wry_memo.tab[i].hash & nmask;
    while (ntab[k].mn) k = (k + 1) & nmask;
    ntab[k] = am->wry_memo.tab[i];
  }
  free(am->wry_memo.tab); am->wry_memo.tab = ntab; am->wry_memo.cap = ncap;
  unsigned j = h & nmask;
  while (am->wry_memo.tab[j].mn) j = (j + 1) & nmask;
  am->wry_memo.tab[j] = (WrySlot){ mn, h, single, at, (int)row, put };
  am->wry_memo.used++;
  return put;
}
static int walk_row_yield_kept(Compiler *c, int s, int r, TyKind row, int depth) {
  const NodeTable *nt = c->nt;
  for (int y = walk_row_yield_of(c, r); y >= 0; y = -1) {
    if (nt_kind(nt, y) != NK_YieldNode || c->nscope[y] != s) continue;
    int a = nt_ref(nt, y, "arguments"), an = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
    int at = -1;
    for (int k = 0; k < an; k++) if (av[k] == r) at = k;
    if (at < 0) continue;
    int def = c->scopes[s].def_node;
    const char *mn = def >= 0 ? nt_str(nt, def, "name") : NULL;
    if (!mn || depth >= 4) return 0;
    /* (what the calls of the method do with the row at place `at` is the
       answer of every read any method of that name yields there: asked from a
       walk, at depth 0, it is kept per (method name, single-arg, place, row
       kind) for the state of the tree, as a walk of every call of the name per
       read grew with the program squared) */
    int single = an == 1;
    int memo = depth == 0 ? walk_row_yield_memo(c, mn, single, at, row, -1) : -1;
    if (memo >= 0) return memo;
    /* (the calls of that name, by the name index: not every call of the
       program for each such yield) */
    for (int id = an_calls_named_first(c, mn); id >= 0; id = an_calls_named_next(id)) {
      const char *cn = nt_kind(nt, id) == NK_CallNode ? nt_str(nt, id, "name") : NULL;
      int blk = cn && sp_streq(cn, mn) ? nt_ref(nt, id, "block") : -1;
      if (blk < 0) continue;
      if (nt_kind(nt, blk) != NK_BlockNode) {
        if (depth == 0) walk_row_yield_memo(c, mn, single, at, row, 0);
        return 0;
      }
      const char *pn = single && block_param_is_multi(c, blk, 0) ? NULL : block_param_name(c, blk, at);
      if (!pn) {
        if (depth == 0) walk_row_yield_memo(c, mn, single, at, row, 0);
        return 0;
      }
      if (!walk_row_param_kept(c, c->nscope[blk], pn, row, depth + 1, 0)) {
        if (depth == 0) walk_row_yield_memo(c, mn, single, at, row, 0);
        return 0;
      }
    }
    if (depth == 0) walk_row_yield_memo(c, mn, single, at, row, 1);
  }
  return 1;
}
/* The names one walk has found to keep the row (walk_row_param_kept answered 1), each walked once however many copies of
   it there are. Emptied by each walk's first ask, as a round's types decide it. `local` is a local's flag, or tells a
   method's name (its calls' answers) and the other variables (by the kind of their reads) apart. */
enum { WALK_ROW_ANSWERS = 2, WALK_ROW_VARIABLE = 4 };
static int walk_row_kept_has(Compiler *c, int s, const char *nm, TyKind row, int local) {
  const AnMainCaches *am = c->an_main;
  if (!am) return 0;
  for (int i = 0; i < am->walk_row_kept.n; i++) {
    const WalkRowKept *k = &am->walk_row_kept.v[i];
    if (k->s == s && k->row == row && k->local == local && sp_streq(k->nm, nm)) return 1;
  }
  return 0;
}
static void walk_row_kept_add(Compiler *c, int s, const char *nm, TyKind row, int local) {
  AnMainCaches *am = an_main_get(c);
  SP_VEC_ENSURE(am->walk_row_kept.v, am->walk_row_kept.cap, am->walk_row_kept.n + 1, 16);
  am->walk_row_kept.v[am->walk_row_kept.n++] = (WalkRowKept){ s, local, row, nm };
}
/* May the value of n be the value of its parent p: the last of a statement list, a conditional's arm and not its test,
   either side of a `||`, the right one of a `&&` (the left is its value only where it is nil or false)? */
static int walk_row_value_of(const NodeTable *nt, int n, int p) {
  switch (nt_kind(nt, p)) {
  case NK_StatementsNode: {
    int bn = 0;
    const int *b = nt_arr(nt, p, "body", &bn);
    return bn > 0 && b[bn - 1] == n;
  }
  case NK_IfNode: case NK_UnlessNode: return nt_ref(nt, p, "predicate") != n;
  case NK_AndNode: return nt_ref(nt, p, "left") != n;
  case NK_OrNode: case NK_ElseNode: case NK_ParenthesesNode: return 1;
  default: return 0;
  }
}
/* Do the locals the value of node n is written to keep it a typed row: written as it is (`x = row`), or as what a `||`,
   a conditional or parentheses may answer (`x = row || []`)? nm is the local n reads, if any; `local` as
   walk_row_param_kept takes it for a plain write, 1 for the others, whose slot is no typed row's. */
static int walk_row_written_kept(Compiler *c, int n, const char *nm, TyKind row, int depth, int local) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int ms = n >= 0 ? c->nscope[n] : -1, ln = 0, lv[16];
  if (ms >= 0 && c->scopes[ms].def_node >= 0 && c->scopes[ms].name) ln = method_value_leaves(c, ms, lv, 16);
  for (; n >= 0; local = 1) {
    for (int w = comp_lwrite_of_value(c, n); w >= 0; w = comp_lwrite_next(c, w)) {
      const char *wn = nt_str(nt, w, "name");
      if (nt_kind(nt, w) != NK_LocalVariableWriteNode || !wn || (nm && sp_streq(wn, nm))) continue;
      if (walk_row_kept_has(c, c->nscope[w], wn, row, local)) continue;
      if (depth >= 4 || !walk_row_param_kept(c, c->nscope[w], wn, row, depth + 1, local)) return 0;
      walk_row_kept_add(c, c->nscope[w], wn, row, local);
    }
    /* a method's value: what its calls do with it */
    for (int i = 0; i < ln; i++)
      if (lv[i] == n && (depth >= 4 || !walk_row_answers_kept(c, ms, c->scopes[ms].name, 1, row, depth))) return 0;
    int p = par && n < nt->count ? par[n] : -1;
    if (p >= 0 && nt_ref(nt, p, "value") == n && !walk_row_variable_kept(c, p, row, depth)) return 0;
    n = p >= 0 && walk_row_value_of(nt, n, p) ? p : -1;
  }
  return 1;
}
static int walk_row_read_kept(Compiler *c, int r, const char *nm, TyKind row, int depth, int local);
static int walk_row_param_kept(Compiler *c, int s, const char *nm, TyKind row, int depth, int local) {
  const NodeTable *nt = c->nt;
  for (int e = comp_vsite_first(c, VS_READ, NK_LocalVariableReadNode, nm, s); e >= 0; e = comp_vsite_next(c, e)) {
    int r = comp_vsite_var(c, e);
    if (nt_kind(nt, r) != NK_LocalVariableReadNode || c->nscope[r] != s || !sp_streq(nt_str(nt, r, "name"), nm))
      continue;
    if (!walk_row_read_kept(c, r, nm, row, depth, local)) return 0;
  }
  return 1;
}
/* Is one of classes a and b the other, or above it? */
static int walk_row_same_family(const Compiler *c, int a, int b) {
  for (int k = a, n = 0; k >= 0 && n < c->nclasses; k = c->classes[k].parent, n++) if (k == b) return 1;
  for (int k = b, n = 0; k >= 0 && n < c->nclasses; k = c->classes[k].parent, n++) if (k == a) return 1;
  return a == b;
}
/* May call id run method ms, by what its receiver is typed? Not an instance method of a class of the program's own on
   a builtin value (`@rows[i]` beside `def [](i)`), or on an object of a class neither above nor below it. */
static int walk_row_call_may_run(Compiler *c, int id, int ms) {
  const Scope *m = &c->scopes[ms];
  int k = m->class_id, r = nt_ref(c->nt, id, "receiver");
  if (k < 0 || m->is_cmethod || comp_class_is_module(c, &c->classes[k]) ||
      is_builtin_reopen(c->classes[k].name) || comp_ary_root(c, k) >= 0) return 1;
  if (r < 0 || nt_kind(c->nt, r) == NK_SelfNode) {
    int sc = c->nscope[id], own = sc >= 0 ? c->scopes[sc].class_id : -1;
    return own < 0 || c->scopes[sc].is_cmethod || comp_class_is_module(c, &c->classes[own]) || walk_row_same_family(c, own, k);
  }
  TyKind rt = infer_type(c, r);
  if (ty_is_object(rt)) return walk_row_same_family(c, ty_object_class(rt), k);
  return ty_is_untyped(rt) || !(ty_is_array(rt) || ty_is_ptr_array(rt) || ty_is_hash(rt) || rt == TY_STRING || rt == TY_INT);
}
/* The calls of name mn (any_args: also ones with arguments), each of which may answer the row: what is done to the
   answer decides. ms is the method whose value the row is, -1 where the name alone is known (a reader). */
static int walk_row_answers_kept(Compiler *c, int ms, const char *mn, int any_args, TyKind row, int depth) {
  const NodeTable *nt = c->nt;
  int as = WALK_ROW_ANSWERS + any_args;
  if (walk_row_kept_has(c, ms, mn, row, as)) return 1;
  /* (put first: a call in the method's own value (`def [](i) = @rows[i]`) asks for these answers again, which add
     nothing; a call that does not keep the row ends the whole ask) */
  walk_row_kept_add(c, ms, mn, row, as);
  for (int id = an_calls_named_first(c, mn); id >= 0; id = an_calls_named_next(id)) {
    int an = 0;
    if (nt_kind(nt, id) != NK_CallNode || !sp_streq(nt_str(nt, id, "name"), mn)) continue;
    nt_call_args(nt, id, &an);
    if ((an == 0 || any_args) && (ms < 0 || walk_row_call_may_run(c, id, ms)) &&
        !walk_row_read_kept(c, id, NULL, row, depth + 1, 1)) return 0;
  }
  return 1;
}
/* Does the instance, class or global variable or the constant that write w gives the row keep it a typed one? Its
   reads decide, as a local's do, and for an instance variable those in the subclasses and superclasses of its class,
   and the calls of its name, which a reader answers (`o.row << "s"`). */
static int walk_row_variable_kept(Compiler *c, int w, TyKind row, int depth) {
  const NodeTable *nt = c->nt;
  NodeKind rk;
  switch (nt_kind(nt, w)) {
  case NK_InstanceVariableWriteNode: case NK_InstanceVariableOrWriteNode: case NK_InstanceVariableAndWriteNode:
    rk = NK_InstanceVariableReadNode; break;
  case NK_GlobalVariableWriteNode: case NK_GlobalVariableOrWriteNode: case NK_GlobalVariableAndWriteNode:
    rk = NK_GlobalVariableReadNode; break;
  case NK_ClassVariableWriteNode: case NK_ClassVariableOrWriteNode: case NK_ClassVariableAndWriteNode:
    rk = NK_ClassVariableReadNode; break;
  case NK_ConstantWriteNode: case NK_ConstantOrWriteNode: rk = NK_ConstantReadNode; break;
  default: return 1;
  }
  const char *wn = nt_str(nt, w, "name");
  if (!wn) return 1;
  int as = WALK_ROW_VARIABLE + (int)rk, own = rk == NK_InstanceVariableReadNode ? comp_ivar_owner(c, w) : -1;
  if (walk_row_kept_has(c, own, wn, row, as)) return 1;
  if (depth >= 4) return 0;
  /* (a name alone is asked, whatever class or scope the read is in: a table kept general is only slower) */
  for (int r = comp_kind_first(c, rk); r >= 0; r = comp_kind_next(c, r)) {
    const char *rn = nt_kind(nt, r) == rk ? nt_str(nt, r, "name") : NULL;
    if (!rn) continue;
    int same = rk == NK_GlobalVariableReadNode && rn[0] == '$' && wn[0] == '$'
                 ? sp_streq(comp_resolve_gvar(c, rn + 1), comp_resolve_gvar(c, wn + 1)) : sp_streq(rn, wn);
    if (same && rk == NK_InstanceVariableReadNode) same = walk_row_same_family(c, own, comp_ivar_owner(c, r));
    if (same && !walk_row_read_kept(c, r, NULL, row, depth + 1, 1)) return 0;
  }
  if (rk == NK_InstanceVariableReadNode && !walk_row_answers_kept(c, -1, wn + 1, 0, row, depth)) return 0;
  walk_row_kept_add(c, own, wn, row, as);
  return 1;
}
/* One read r of a name of the row (nm: the local's, or NULL), as walk_row_param_kept and walk_row_variable_kept ask */
static int walk_row_read_kept(Compiler *c, int r, const char *nm, TyKind row, int depth, int local) {
  const NodeTable *nt = c->nt;
  TyKind et = ty_array_elem(row);
  /* the value of a local's write (`x = row`, or the program block's
     parameter an inlined each_with_index binds): that local's reads
     decide too */
  if (!walk_row_written_kept(c, r, nm, row, depth, 1)) return 0;
  int p = comp_recv_parent(c, r);
  if (p < 0 && !walk_row_yield_kept(c, c->nscope[r], r, row, depth)) return 0;
  const char *cn = p >= 0 && nt_kind(nt, p) == NK_CallNode ? nt_str(nt, p, "name") : NULL;
  if (!cn) return 1;
  int blk = nt_ref(nt, p, "block");
  int a = nt_ref(nt, p, "arguments"), an = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
  int first = -1;   /* the first argument stored, -1 for a call that stores none */
  /* A String row can come from split. Check its direct stores too, so a
     different element kind keeps the table boxed. A push or `r[i] = 0.5`
     on a numeric row itself is left to the typed row:
     the emitter refuses it there, and a boxed row built typed
     (`Array.new(n) { Array.new(m, 0) }`) would store it into a widened
     copy. On a local the row was written to, the local widened to a copy
     and the store was lost. */
  if ((is_push_alias(cn) || sp_streq(cn, "[]=")) && !local && row != TY_STR_ARRAY) {
    /* (a pushed nil widens the local instead, to a copy the push went into) */
    for (int k = 0; is_push_alias(cn) && k < an; k++) if (nt_kind(nt, av[k]) == NK_NilNode) return 0;
    return 1;
  }
  if (is_push_alias(cn) || sp_streq(cn, "unshift") || sp_streq(cn, "prepend")) first = 0;
  else if (sp_streq(cn, "insert")) first = 1;
  else if (sp_streq(cn, "[]=")) first = an - 1;
  else if (sp_streq(cn, "fill")) first = blk >= 0 ? an : 0;
  else if (sp_streq(cn, "concat") || sp_streq(cn, "replace")) {
    /* another Array's elements: one of the row's own kind */
    for (int k = 0; k < an; k++) {
      TyKind at = nt_kind(nt, av[k]) == NK_SplatNode ? TY_UNKNOWN : infer_type(c, av[k]);
      if (at != row && !ty_is_untyped(at)) return 0;
    }
    return 1;
  }
  else if (sp_streq(cn, "map!") || sp_streq(cn, "collect!")) first = an;
  else return 1;
  if (first < 0) return 1;
  for (int k = first; k < an; k++) {
    if (nt_kind(nt, av[k]) == NK_SplatNode) return 0;
    if (!walk_row_store_fits(c, av[k], et)) return 0;
  }
  /* a block's value is stored: map!, collect!, fill with a block. A local that is a general Array by now
     (`x = row || []`) stays one through such a call, and would take the typed row as a copy. */
  if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode && first == an &&
      (infer_type(c, r) == TY_POLY_ARRAY || !walk_row_value_fits(infer_map_block_elem_ty(c, blk), et))) return 0;
  return 1;
}
/* narrow_object_arrays' arm for a walk on slot S that yields the row: each,
   each_with_index, zip, map and reduce (nested_row_iter_call). Admitted so
   the slot can still narrow. A nested numeric table takes all of them, and a
   walk whose block takes the row apart (ROW_WALK_SPLITS, bit 16). An object
   array takes the walks -- each, reverse_each, each_entry,
   each_with_index, map, collect -- whose emitters bind an sp_X * element
   (#4846), a reduce or an inject (bit 32), whose fold binds one too, and a
   zip (bit 2), which binds the receiver's element and its operand's. An
   each-family walk answers its receiver: one whose value is used hands the
   array on (bit 8). A map answers a new array, a fold its accumulator, a
   block zip nil. Answers 0 for any other call. */
static int oa_walk_arm(Compiler *c, OaCtx *ctx, int id, int recv, int S) {
  OAS *sl = ctx->sl;
  const char *name = nt_str(c->nt, id, "name");
  int walk = nested_row_iter_call(c, id), splits = walk == ROW_WALK_SPLITS;
  if (walk == ROW_WALK_NONE) return 0;
  ctx->claimed[recv] = 1;
  int red = name && is_reduce_alias(name), zip = name && sp_streq(name, "zip"), fold = red || zip;
  if (splits) sl[S].row_iter |= 16;
  else {
    sl[S].row_escape = 1;   /* the block binds each row */
    sl[S].row_iter |= zip ? 2 : red ? 32 : 1;
    /* and what the block does to the row it binds decides whether a table
       may type its rows: a store of another kind keeps it boxed */
    const NodeTable *nt = c->nt;
    int blk = nt_ref(nt, id, "block");
    int pi = name && (is_reduce_alias(name)) ? 1 : 0;
    const char *pn = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode ? block_param_name(c, blk, pi) : NULL;
    int bs = pn ? c->nscope[blk] : -1;
    if (!pn || bs < 0 || block_param_is_multi(c, blk, pi)) sl[S].row_mut = 19;
    else {
      if (c->an_main) c->an_main->walk_row_kept.n = 0;
      if (!walk_row_param_kept(c, bs, pn, TY_INT_ARRAY, 0, 0)) sl[S].row_mut |= 1;
      if (!walk_row_param_kept(c, bs, pn, TY_FLOAT_ARRAY, 0, 0)) sl[S].row_mut |= 2;
      if (!walk_row_param_kept(c, bs, pn, TY_STR_ARRAY, 0, 0)) sl[S].row_mut |= 16;
    }
  }
  if (!fold && !(name && is_map_alias(name)) && !oa_is_walk_disc(c, ctx, id)) sl[S].row_iter |= 8;
  return 1;
}
/* delete, include?, index and count with a value, and their aliases */
static int oa_search_name(const char *nm) {
  return sp_streq(nm, "delete") || is_membership_alias(nm) || sp_streq(nm, "index") ||
         sp_streq(nm, "find_index") || sp_streq(nm, "count");
}
static int oa_recv_op_ok(const char *nm, int argc, int has_block) {
  if (!nm || has_block) return 0;
  if ((is_element_at_alias(nm)) && argc == 1) return 1;
  if (sp_streq(nm, "[]=") && argc == 2) return 1;
  if (is_push_alias(nm) && argc >= 1) return 1;
  /* unshift and prepend add at the front, insert at an Integer index (step 4
     checks its type): each value is an element, as a push's is */
  if (is_prepend_alias(nm) && argc >= 1) return 1;
  if (is_insert_name(nm) && argc >= 2) return 1;
  /* concat splices its operands' elements in: each operand is an array of
     the slot's own kind (step 4) */
  if (sp_streq(nm, "concat") && argc >= 1) return 1;
  if (is_len_alias(nm) && argc == 0) return 1;
  if (sp_streq(nm, "empty?") && argc == 0) return 1;
  /* a class test hands out nothing (flat_map's `v.is_a?(Array)`) */
  if (sp_streq(nm, "is_a?") && argc == 1) return 1;
  if ((is_endpoint_query(nm)) && argc == 0) return 1;
  /* the removals: pop and shift answer an element, delete_at the element at
     an Integer index (step 4 checks the type), and clear the array itself */
  if ((sp_streq(nm, "pop") || sp_streq(nm, "shift") || sp_streq(nm, "clear")) && argc == 0) return 1;
  if (sp_streq(nm, "delete_at") && argc == 1) return 1;
  /* sample answers an element at random, nil when there is none */
  if (sp_streq(nm, "sample") && argc == 0) return 1;
  /* the searches, which compare each element with == */
  if (oa_search_name(nm) && argc == 1) return 1;
  /* no-block comparisons: usable when the element class has `<=>` (the
     needs_cmp bit, checked at component resolution). sort's RESULT must
     also land in a modeled place (slot alias or statement position) --
     step 4 kills the component otherwise, so an escaping `arr.sort.map`
     keeps today's boxed poly path instead of becoming a reject. */
  if ((is_minmax_query(nm)) && argc == 0) return 1;
  if ((is_sort_family(nm)) && argc == 0) return 1;
  /* dup answers a new array of the same elements: like sort's, its result
     must land in a modeled place */
  if (sp_streq(nm, "dup") && argc == 0) return 1;
  return 0;
}

/* A row an element read `rd` of slot S answers (`t[i]`, `t.first`). The rows
   of `Array.new(n) { [] }` are empty literals, which say nothing of their
   kind; the pushes into them do, and a table of them narrows on that alone
   (step 7) when the pass sees every use of every row. So a row may be:
   - pushed Integers or Floats (`t[i] << v`): evidence, a row kind per value,
     and the push answers the row, so its value must be thrown away;
   - read in a way its typed row answers (an element, a length, a walk);
   - thrown away.
   Anything else hands the row on, where a push the pass does not see could
   store a value of another kind into a typed row: row_escape. */
static void oa_row_use(Compiler *c, OaCtx *ctx, int S, int rd) {
  const NodeTable *nt = c->nt;
  OAS *sl = ctx->sl;
  int p = ctx->par[rd];
  /* a local that takes the row, as a walk's block parameter does: a store of another kind through a second name of it
     (`r = t[0]; q = r; q << "s"`) went to a widened copy and was lost */
  if (c->an_main) c->an_main->walk_row_kept.n = 0;
  if (!walk_row_written_kept(c, rd, NULL, TY_INT_ARRAY, 0, 0)) sl[S].row_mut |= 1;
  if (!walk_row_written_kept(c, rd, NULL, TY_FLOAT_ARRAY, 0, 0)) sl[S].row_mut |= 2;
  if (!walk_row_read_kept(c, rd, NULL, TY_STR_ARRAY, 0, 0)) sl[S].row_mut |= 16;
  if (p < 0 || nt_kind(nt, p) != NK_CallNode || nt_ref(nt, p, "receiver") != rd) {
    if (!oa_is_walk_disc(c, ctx, rd)) sl[S].row_escape = 1;
    return;
  }
  const char *nm = nt_str(nt, p, "name");
  int argc; const int *argv = nt_call_args(nt, p, &argc);
  int blk = nt_ref(nt, p, "block");
  if (!nm || (blk >= 0 && nt_kind(nt, blk) != NK_BlockNode)) { sl[S].row_escape = 1; return; }
  /* `t[i] << 0.5`, `t[i][j] = "s"`: a value of another kind stored into the row itself. A typed row has no place for
     it and the emitter refuses the program, though the store may never run: a boxed row checks it where it is stored.
     (4 and 8: a seeded table keeps its rows, and the store contradicts the seed) */
  if (blk < 0 && argc >= 1 && (is_push_alias(nm) || sp_streq(nm, "[]=")))
    for (int a = is_push_alias(nm) ? 0 : argc - 1; a < argc; a++) {
      if (nt_kind(nt, argv[a]) == NK_SplatNode) continue;
      if (!walk_row_store_fits(c, argv[a], TY_INT)) sl[S].row_mut |= 4;
      if (!walk_row_store_fits(c, argv[a], TY_FLOAT)) sl[S].row_mut |= 8;
    }
  if (is_push_alias(nm) && argc >= 1 && blk < 0) {
    for (int a = 0; a < argc; a++) {
      TyKind at = nt_kind(nt, argv[a]) == NK_SplatNode ? TY_UNKNOWN : infer_type(c, argv[a]);
      sl[S].row_cls = oa_cls_join(c, sl[S].row_cls, at == TY_INT ? OA_CLS_IA : at == TY_FLOAT ? OA_CLS_FA : at == TY_STRING ? OA_CLS_SA : -2);
    }
    if (!oa_is_walk_disc(c, ctx, p)) sl[S].row_escape = 1;
    return;
  }
  if (blk < 0 && ((is_element_at_alias(nm) && argc == 1) ||
                  ((is_len_alias(nm) || is_endpoint_query(nm) || sp_streq(nm, "empty?") ||
                    is_minmax_query(nm) || sp_streq(nm, "sum")) && argc == 0) ||
                  (sp_streq(nm, "include?") && argc == 1)))
    return;
  /* a walk answers the row, so its value too must be thrown away */
  if (blk >= 0 && argc == 0 && (sp_streq(nm, "each") || sp_streq(nm, "each_with_index")) &&
      oa_is_walk_disc(c, ctx, p))
    return;
  sl[S].row_escape = 1;
}

/* An @ivar (or a bare attr_reader that returns one) passed to a helper whose
   parameter was push-widened (a `<<` inside pushed an element the bound type
   could not hold, e.g. an object into an empty-`[]` int array) shares its
   backing storage with that parameter, so the ivar must widen to the poly
   array too -- otherwise the call copy-converts the narrow int array and the
   helper's push lands on the throwaway copy. Runs post-fixpoint, when
   push_widened is final (during the fixpoint it is set only after
   bind_call_params has already observed the param). Monotone: typed array ->
   poly array only. (#3154) */
/* The sibling of the pass below, for the other way an ivar's storage escapes:
   read out through a READER into a slot that is a poly array.

   `e = m.a` over `def initialize; @a = ["seed"]; end` binds a poly local,
   because `e << 7` puts an Integer in it. The ivar stayed a str array, so the
   emitter widened at the assignment -- and widening an array is a COPY, so
   the push landed on the copy and `equal?` was false where CRuby says true
   (#4412). Widening the ivar removes the conversion instead of copying
   through it, which is what the sibling pass already does for the argument
   shape (#3154).

   Monotone and narrow: only a typed array becomes a poly array, only when the
   slot it is read into is already one. A reader is a method whose body is a
   bare ivar read, which is what both `attr_reader :a` and `def a; @a; end`
   come to. */
static const char *an_reader_ivar_name(Compiler *c, int call, const char *mname, int cls) {
  if (cls < 0 || !mname) return NULL;
  /* attr_reader is synthesized, so it has no scope to read a body out of:
     call_target is what knows the name is an attribute, and its backing
     ivar is the name with an @ in front (see the attr_reader backing-ivar
     rule). */
  { MethodLookup ml = { .def_class = -1 };
    if (call_attr_target(c, -1, cls, mname, 0, &ml)) {
      return ivar_name_of(mname);
    } }
  int mi = call_target(c, call, cls, mname, 0, NULL);
  if (mi < 0) return NULL;
  Scope *m = &c->scopes[mi];
  if (m->body < 0) return NULL;
  int n = 0; const int *st = nt_arr(c->nt, m->body, "body", &n);
  if (n != 1 || !st) return NULL;
  NodeKind bk = nt_kind(c->nt, st[0]);
  if (bk != NK_InstanceVariableReadNode) return NULL;
  return nt_str(c->nt, st[0], "name");
}
void widen_ivars_read_into_poly(Compiler *c) {
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, id) {
    /* the slot being written must already be a poly array: that is what says
       the program puts something in it the ivar's element type cannot hold */
    Scope *ws = comp_scope_of(c, id);
    const char *wn = nt_str(nt, id, "name");
    LocalVar *wl = (ws && wn) ? scope_local(ws, wn) : NULL;
    if (!wl || wl->type != TY_POLY_ARRAY) continue;
    int v = nt_ref(nt, id, "value");
    if (v < 0 || nt_kind(nt, v) != NK_CallNode) continue;
    { int ca = nt_ref(nt, v, "arguments");
      int an = 0; if (ca >= 0) nt_arr(nt, ca, "arguments", &an);
      if (an > 0 || nt_ref(nt, v, "block") >= 0) continue; }
    int recv = nt_ref(nt, v, "receiver");
    if (recv < 0) continue;
    TyKind rt = infer_type(c, recv);
    if (!ty_is_object(rt)) continue;
    const char *mname = nt_str(nt, v, "name");
    if (!mname) continue;
    int rcls = ty_object_class(rt);
    const char *ivn = an_reader_ivar_name(c, v, mname, rcls);
    if (!ivn) continue;
    int ivi = comp_ivar_index(&c->classes[rcls], ivn);
    if (ivi < 0) continue;
    TyKind ivt = c->classes[rcls].ivar_types[ivi];
    if (!ty_is_array(ivt) || ivt == TY_POLY_ARRAY) continue;
    ivar_set_type(&c->classes[rcls], ivi, TY_POLY_ARRAY);
  }
}

void widen_ivars_from_pushed_params(Compiler *c) {
  const NodeTable *nt = c->nt;
  /* An ivar a caller's array comes from through locals and method values
     (`x = box.items; fill(x)`, `def get(i) = @a`): the binding marked it and
     pinned the slots on the way, and the ivar widens here with them. */
  for (int id = 0; c->ivar_widen_src && id < nt->count && id < c->node_cap; id++) {
    if (!c->ivar_widen_src[id]) continue;
    const char *ivn = NULL;
    IvarSlots isl;
    int ncl = ivar_value_slots(c, id, &ivn, &isl);
    for (int q = 0; q < ncl; q++) {
      ClassInfo *k = &c->classes[isl.cls[q]];
      int ivi = comp_ivar_index(k, ivn);
      if (ivi < 0) continue;
      TyKind ivt = k->ivar_types[ivi];
      if (ty_is_array(ivt) && !ty_is_ptr_array(ivt) && ivt != TY_POLY_ARRAY) {
        ivar_set_type(k, ivi, TY_POLY_ARRAY);
      }
    }
    ivar_slots_free(&isl);
  }
  /* Pre-collect the scopes (and their callable names, including aliases and
     `new` for `initialize`) that actually have a push-widened or boxed-hazard
     parameter, so only calls that can target them are inspected. */
  unsigned char *sc_haz = sp_xcalloc((size_t)c->nscopes + 1, 1);
  ANameHash haz_names = { 0 };
  for (int s = 0; s < c->nscopes; s++) {
    Scope *m = &c->scopes[s];
    int has = 0;
    for (int k = 0; k < m->nparams && !has; k++) {
      LocalVar *p = m->pnames[k] ? scope_local(m, m->pnames[k]) : NULL;
      if (!p) continue;
      if (p->push_widened ||
          (p->type == TY_POLY && (p->boxed_push_elem != TY_UNKNOWN || p->store_val_src ||
                                  p->store_elems_src || p->store_splat_src || p->store_rest_src)))
        has = 1;
    }
    if (!has) continue;
    sc_haz[s] = 1;
    if (m->name && !anh_has(&haz_names, m->name)) anh_add(&haz_names, m->name);
    const char *un = comp_scope_user_name(m);
    if (un && !anh_has(&haz_names, un)) anh_add(&haz_names, un);
  }
  for (int i = 0; i < c->nver_entries; i++) {
    const struct VerEntry *e = &c->ver_entries[i];
    if (e->scope >= 0 && e->scope < c->nscopes && sc_haz[e->scope] && e->name && !anh_has(&haz_names, e->name))
      anh_add(&haz_names, e->name);
  }
  for (int i = 0; i < c->nver_pins; i++) {
    int ps = c->ver_pins[i].scope, pn = c->ver_pins[i].node;
    if (ps >= 0 && ps < c->nscopes && sc_haz[ps] && pn >= 0 && pn < nt->count && nt_kind(nt, pn) == NK_CallNode) {
      const char *pnm = nt_str(nt, pn, "name");
      if (pnm && !anh_has(&haz_names, pnm)) anh_add(&haz_names, pnm);
    }
  }
  for (int more = 1; more && haz_names.n > 0; ) {
    more = 0;
    if (anh_has(&haz_names, "initialize") && !anh_has(&haz_names, "new")) {
      anh_add(&haz_names, "new");
      more = 1;
    }
    for (int ci = 0; ci < c->nclasses; ci++) {
      const ClassInfo *cl = &c->classes[ci];
      for (int ai = 0; ai < cl->naliases; ai++) {
        const char *anm = cl->alias_new[ai], *onm = cl->alias_old[ai];
        if (anm && onm && anh_has(&haz_names, onm) && !anh_has(&haz_names, anm)) {
          anh_add(&haz_names, anm);
          more = 1;
        }
      }
    }
  }
  if (haz_names.n == 0) {
    free(sc_haz);
    anh_free(&haz_names);
    return;
  }
  const char **qnames = sp_xmalloc(sizeof(*qnames) * (size_t)(haz_names.n + 1));
  for (int i = 0; i < haz_names.n; i++) qnames[i] = haz_names.key[i];
  qnames[haz_names.n] = NULL;
  int *cids = NULL, ncids = an_calls_named_any(c, qnames, nt->count, &cids);
  free(qnames);
  for (int ci_call = 0; ci_call < ncids; ci_call++) {
    int id = cids[ci_call];
    const char *name = nt_str(nt, id, "name");
    if (!name) continue;
    int an; const int *av = nt_call_args(nt, id, &an);
    if (!av || an == 0) continue;
    Scope *asc = comp_scope_of(c, id);
    if (!asc || asc->class_id < 0) continue;
    /* resolve the callee scope */
    int recv = nt_ref(nt, id, "receiver");
    int mi = -1;
    if (recv < 0) mi = comp_self_call_mi(c, id, name);
    else {
      TyKind rt = infer_type(c, recv);
      if (ty_is_object(rt)) mi = call_target(c, id, ty_object_class(rt), name, 0, NULL);
      /* `Held.add(@found)` / `W.new(@found)`: a singleton method (or the
         constructor) shares the ivar's backing storage with its parameter
         exactly like an instance method does, and was the one caller shape
         this resolution missed -- the pushed element was stored as the int
         array's own kind, or dropped (#4213; the same arm #3505 added to
         the nil-marking loop). */
      else if (nt_kind(nt, recv) == NK_ConstantReadNode) {
        int rci = const_node_class_index(c, recv);
        if (rci >= 0)
          mi = is_new_name(name) ? cplan_hook_target(c, id, rci, "initialize", NULL)
                                     : call_target(c, id, rci, name, CT_CMETHOD, NULL);
      }
    }
    if (mi < 0 || mi >= c->nscopes || !sc_haz[mi]) continue;
    Scope *m = &c->scopes[mi];
    ClassInfo *acls = &c->classes[asc->class_id];
    /* each parameter against the argument the call's layout hands it */
    ArgLayout L;
    call_layout(c, m, av, an, &L);
    for (int k = 0; k < m->nparams; k++) {
      int a = layout_plain_arg(c, m, av, &L, k);
      LocalVar *p = a >= 0 && m->pnames[k] ? scope_local(m, m->pnames[k]) : NULL;
      if (!p) continue;
      /* Two ways in. A typed parameter that was push-widened says so directly.
         A BOXED one hid its container from the call site, so it carries the
         element it pushes instead and the comparison happens here, where the
         ivar's own element type is in hand -- widen only when the ivar cannot
         hold what the callee pushes, so an int array stays an int array. */
      int boxed_hazard = 0;
      if (!p->push_widened) {
        if (p->type != TY_POLY || (p->boxed_push_elem == TY_UNKNOWN && !p->store_val_src && !p->store_elems_src && !p->store_splat_src && !p->store_rest_src)) continue;
        boxed_hazard = 1;
      }
      NodeKind ak = nt_kind(nt, a);
      if (ak == NK_NONE) continue;
      const char *ivn = NULL;
      if (ak == NK_InstanceVariableReadNode) {
        ivn = nt_str(nt, a, "name");             /* already "@name" */
      }
      else if (ak == NK_CallNode && nt_ref(nt, a, "receiver") < 0) {
        const char *cn = nt_str(nt, a, "name");  /* a bare attr_reader call */
        if (cn && cn[0] != '@') ivn = ivar_name_of(cn);
      }
      if (!ivn) continue;
      int ivi = comp_ivar_index(acls, ivn);
      if (ivi < 0) continue;
      TyKind ivt = acls->ivar_types[ivi];
      if (!ty_is_array(ivt) || ivt == TY_POLY_ARRAY) continue;
      if (boxed_hazard && (p->boxed_push_elem == TY_UNKNOWN || ty_array_elem(ivt) == p->boxed_push_elem) &&
          !param_src_misfits(c, m, p, ivt, av, &L) && !param_rest_misfits(c, m, p, ivt, av, an)) continue;
      /* what the ivar's writes can hold is the source walk's to say, as
         for every slot a push widens (array_src_walk): one it follows
         widens with its writes, and one it cannot is left, which the call
         then refuses rather than copy the caller's array */
      if (!array_sources_widenable(c, a)) continue;
      widen_arg_array(c, a);
      ivar_set_type(acls, ivi, TY_POLY_ARRAY);
    }
    arg_layout_free(&L);
  }
  free(cids);
  free(sc_haz);
  anh_free(&haz_names);
}

/* A typed Array slot `t` that a general Array bound into it must widen to
   rather than be copy-converted into (not one an object-array narrowing set) */
static int widens_to_general(TyKind t) {
  return ty_is_array(t) && t != TY_POLY_ARRAY && !ty_is_ptr_array(t);
}

/* The scope that holds the local `lv`, its index there in *ix; -1 for a
   global's. Not the scope a read of it sits in: a define_method block's
   reads and writes the locals of its definer's def (Scope.env_host). */
static int bw_local_owner(Compiler *c, const LocalVar *lv, int *ix) {
  int o = lv ? lv->owner : -1;
  if (o < 0 || o >= c->nscopes) return -1;
  const Scope *h = &c->scopes[o];
  if (lv < h->locals || lv >= h->locals + h->nlocals) return -1;
  *ix = (int)(lv - h->locals);
  return o;
}

/* widen_bound_from_general_slots' graph. Every local and ivar is a slot:
   a scope's locals from loff[scope]; an ivar's name, every class's ivar of
   that name together, from nl (gid[ioff[class] + ivar]): a read or write
   names the ivar of whatever object self or the receiver is at run time (a
   subclass's, instance_eval's), which is any class's of the name.
   A binding gives its slot `dst` one source: the general Array (BW_GEN),
   another slot (BW_SLOT, `sid`), an Array built at the binding (BW_FRESH,
   its node) or another typed Array (BW_OTHER). `dst` is -1 for a typed
   Array slot the pass may not move (an RBS signature seeded it, which a
   query graph takes for a slot, or a write no edge models: a global's, a
   constant's, an `||=`). */
enum { BW_GEN, BW_SLOT, BW_FRESH, BW_OTHER };
typedef struct { int dst, kind, sid, node; } BwEdge;
typedef struct {
  Compiler *c;
  int *loff, *ioff, nl, n;
  char *in;            /* 1: the slot is a typed Array the pass may move */
  BwEdge *e;
  int ne, cap;
  int to_param;        /* the binding being recorded is a parameter's */
  char *modeled;       /* [node] a read some binding above hands on */
  int *gid;            /* [ioff[class] + ivar] the ivar name's slot, from nl */
  char *gpoly;         /* [slot - nl] every class's ivar of the name is the general Array */
  char *esc;           /* [node] a read some binding hands to a box no edge follows */
  int gave_up;         /* a value walk gave up (a cycle): nothing moves */
  ANameIndex ivix;     /* an ivar name: its slot's group (v), sorted by name */
  ANameIndex lvix;     /* a local's name: its slot (v, -1 once dropped), of those the pass could move at the first drop */
  int lvix_built;
  int ivset_any;       /* an ivar is written by a name computed at run time */
  int query;           /* built for bw_sites_held_typed (bw_graph_build) */
} BwGraph;

/* The value positions a binding takes a value's Arrays from (bw_bind) and
   a read climbs through to where its value goes (bw_value_safe): the same
   edges both ways, so a read a binding took is the binding's on the way
   up. Every arm of a conditional, a case (when or in), a begin and its
   rescue clauses and else, a rescue modifier, both sides of `&&` and `||`.
   A write is a leaf (its value is a binding of its own), and so is a
   jump (its value leaves by it). */
#define BW_VP (VP_AND_LEFT | VP_BEGIN_BOTH | VPS_ALL)

static void bw_edge(BwGraph *g, int dst, int kind, int sid, int node) {
  if (g->ne == g->cap) {
    g->cap = g->cap ? g->cap * 2 : 256;
    g->e = sp_xrealloc(g->e, sizeof *g->e * (size_t)g->cap);
  }
  g->e[g->ne++] = (BwEdge){ dst, kind, sid, node };
}
/* The slot id of a local (-1 for a global's), of a class's ivar */
static int bw_local_id(BwGraph *g, const LocalVar *lv) {
  int ix, o = bw_local_owner(g->c, lv, &ix);
  return o >= 0 ? g->loff[o] + ix : -1;
}
static int bw_ivar_id(BwGraph *g, int ci, int ivi) { return g->nl + g->gid[g->ioff[ci] + ivi]; }
/* The slots the general Array reaches over the bindings into slots that
   may move (in): rch[slot] = 1. One walk from the BW_GEN edges along each
   slot's BW_SLOT edges out. */
static void bw_gen_reach(const BwGraph *g, char *rch) {
  memset(rch, 0, (size_t)g->n + 1);
  int *head = sp_xmalloc(sizeof(int) * ((size_t)g->n + 1)), *next = sp_xmalloc(sizeof(int) * ((size_t)g->ne + 1));
  int *work = sp_xmalloc(sizeof(int) * ((size_t)g->n + 1)), nw = 0;
  for (int i = 0; i <= g->n; i++) head[i] = -1;
  for (int i = 0; i < g->ne; i++) {
    const BwEdge *e = &g->e[i];
    next[i] = -1;
    if (e->kind == BW_SLOT && e->sid >= 0 && e->sid < g->n) { next[i] = head[e->sid]; head[e->sid] = i; }
  }
  for (int i = 0; i < g->ne; i++) {
    const BwEdge *e = &g->e[i];
    if (e->kind == BW_GEN && e->dst >= 0 && g->in[e->dst] && !rch[e->dst]) { rch[e->dst] = 1; work[nw++] = e->dst; }
  }
  while (nw) {
    int sl = work[--nw];
    for (int i = head[sl]; i >= 0; i = next[i]) {
      int d = g->e[i].dst;
      if (d >= 0 && g->in[d] && !rch[d]) { rch[d] = 1; work[nw++] = d; }
    }
  }
  free(head); free(next); free(work);
}

/* The slot of the ivar `name` (`@x`), -1 when no class has one */
static int bw_ivar_name_id(BwGraph *g, const char *name) {
  if (!name) return -1;
  int q = ani_first(&g->ivix, name);
  return q < g->ivix.n && sp_streq(g->ivix.e[q].name, name) ? g->nl + g->ivix.e[q].v : -1;
}
/* The slot a binding into the ivar slot `id` gives its sources to, as
   bw_dst answers */
static int bw_ivar_dst(BwGraph *g, int id) {
  if (id < 0 || g->gpoly[id - g->nl]) return g->query ? -3 : -2;
  return g->in[id] ? id : -1;
}

/* The slot of the local a node names (a read, a write, a parameter): -1
   for none (a global's, a block-local the scope does not hold); -2 when
   the node's scope has no local of its name (the read is another scope's:
   bw_drop_locals_named) */
static int bw_local_node_id(BwGraph *g, int id) {
  const char *n = nt_str(g->c->nt, id, "name");
  Scope *sc = n ? comp_scope_of(g->c, id) : NULL;
  if (!sc) return -1;
  LocalVar *lv = scope_local(sc, n);
  return lv ? bw_local_id(g, lv) : -2;
}
/* Keeps every scope's local named `n` typed. A slot dropped stays so: each
   name is dropped once, however many reads name it */
static void bw_drop_locals_named(BwGraph *g, const char *n) {
  if (!n) return;
  ANameIndex *x = &g->lvix;
  if (!g->lvix_built) {
    g->lvix_built = 1;
    for (int i = 0; i < g->c->nscopes; i++)
      for (int k = 0; k < g->c->scopes[i].nlocals; k++)
        if (g->in[g->loff[i] + k] && g->c->scopes[i].locals[k].name) ani_add(x, g->c->scopes[i].locals[k].name, g->loff[i] + k);
    ani_sort(x);
  }
  for (int q = ani_first(x, n); q < x->n && x->e[q].v >= 0 && sp_streq(x->e[q].name, n); q++) {
    g->in[x->e[q].v] = 0;
    x->e[q].v = -1;
  }
}
/* Keeps every parameter of the method scope `mi` typed */
static void bw_drop_params(BwGraph *g, int mi) {
  Scope *m = &g->c->scopes[mi];
  for (int k = 0; k < m->nparams; k++) {
    LocalVar *pv = m->pnames[k] ? scope_local(m, m->pnames[k]) : NULL;
    int pid = pv ? bw_local_id(g, pv) : -1;
    if (pid >= 0) g->in[pid] = 0;
  }
}
/* Does the method scope `mi` have a parameter the pass may still move? */
static int bw_has_param_in(BwGraph *g, int mi) {
  Scope *m = &g->c->scopes[mi];
  for (int k = 0; k < m->nparams; k++) {
    LocalVar *pv = m->pnames[k] ? scope_local(m, m->pnames[k]) : NULL;
    int pid = pv ? bw_local_id(g, pv) : -1;
    if (pid >= 0 && g->in[pid]) return 1;
  }
  return 0;
}
/* Does the local read `id` name a block parameter (`&b`) of its method? */
static int bw_reads_block_param(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *n = nt_str(nt, id, "name");
  Scope *sc = n ? comp_scope_of(c, id) : NULL;
  int d = sc ? sc->def_node : -1;
  if (d < 0 || nt_kind(nt, d) != NK_DefNode) return 0;
  int ps = nt_ref(nt, d, "parameters");
  int bp = ps >= 0 ? nt_ref(nt, ps, "block") : -1;
  const char *bn = bp >= 0 ? nt_str(nt, bp, "name") : NULL;
  return bn && sp_streq(bn, n);
}
/* A method the runtime may call with no call of the program's: a protocol
   (method_name_implicitly_invoked), an operator a builtin calls (`+` from
   sum, `===` from case, `<=>` from sort), initialize, a missing-method or
   respond_to? check, a hook, a pattern's deconstruct */
static int bw_implicit_name(const char *n) {
  if (!n || !n[0]) return 1;
  if (!(isalpha((unsigned char)n[0]) || n[0] == '_')) return 1;
  return method_name_implicitly_invoked(n) || is_implicitly_private_name(n) || is_check_funcall_name(n) ||
         is_module_hook_name(n) || is_basic_object_hook_name(n) || is_pattern_protocol_name(n);
}
/* ... of the method `sc`, or one the runtime enters by no name: an
   extension's entry, a proc form, a lowered yield (oa_entered_unseen) */
static int bw_entered_unseen(const Scope *sc) {
  return sc->is_ext_entry || sc->is_ext_method || scope_yields_by_proc(sc) || bw_implicit_name(sc->name);
}
/* May a call the program does not show by this name reach a method of
   it: the program names methods by a computed name or runs code the record
   has not seen (as elab_version_captured asks), or a Symbol or a String
   that may run it spells it (a send, a Method object, an alias, `&:name`;
   not the attribute declaration or the visibility call that names it)? */
static int bw_name_reached_unseen(Compiler *c, const char *n) {
  if (!n) return 1;
  if (!elab_names_method(c, n)) return 0;
  return c->names_by_value || elab_runs_unseen(c) || elab_name_spelled(c, n, -1, 2);
}

/* The slot a binding into a slot of type `t` (id, -1 for a global's)
   gives its sources to (seeded: an RBS signature owns it); -2 for the
   general Array or a value no Array is (no binding to follow), -3 for a
   box, which holds what it gets where no edge follows. A query graph
   follows a typed Array, so a general one is where no edge follows too,
   and a seeded slot is a slot. */
static int bw_dst(BwGraph *g, TyKind t, int seeded, int id) {
  if (ty_is_untyped(t)) return -3;
  if (!widens_to_general(t)) return g->query && ty_is_array(t) ? -3 : -2;
  return (seeded && !g->query) || id < 0 ? -1 : id;
}
/* Could a value of type `t` be a typed Array at run time? */
static int bw_may_hold_array(TyKind t) { return ty_is_array(t) || ty_is_untyped(t); }
/* Can a value of type `t` hold no Array object at all: one that needs no
   GC root (a number, a truth, nil, a Symbol), or a String? */
static int bw_holds_no_array(TyKind t) {
  if (ty_is_untyped(t)) return 0;
  if (ty_is_string(t)) return 1;
  const TyTraits *tr = ty_traits_of(t);
  return tr && !tr->needs_root;
}

/* Does the value `v` (a node) hold no Array object (bw_holds_no_array)? */
static int bw_value_holds_no_array(Compiler *c, int v) {
  return v >= 0 && bw_holds_no_array(infer_type(c, v));
}

/* The ivar the method mi hands back as an attr_reader does, or NULL: an
   instance method of a program class, with no parameters, whose every exit
   hands back that one ivar (getter_exit_ivars: `def get_buf = @buf`,
   `@buf ||= ...`, `return @buf if ...`), its value then */
static const char *bw_getter_ivar(Compiler *c, int mi) {
  const NodeTable *nt = c->nt;
  const Scope *s = mi >= 0 && mi < c->nscopes ? &c->scopes[mi] : NULL;
  if (!s || s->is_cmethod || s->class_id < 0 || s->class_id >= c->nclasses || s->body < 0 || s->def_node < 0 ||
      s->entry != ENTRY_NONE || s->mixin_guarded || s->nparams || s->blk_param ||
      comp_class_is_module(c, &c->classes[s->class_id]) || nt_ref(nt, s->def_node, "parameters") >= 0)
    return NULL;
  const char *ivs[2];
  return getter_exit_ivars(c, mi, ivs, 2) == 1 ? ivs[0] : NULL;
}
/* The method the zero-argument call `v` runs where it reads an ivar the way
   an attr_reader's call does (bw_getter_ivar), with the class and the
   ivar's name in sl and *ivn as ivar_src_slots gives them for that call;
   -1 otherwise. The receiver is an object of one program class (self
   where it has none), and no class below it answers the name by another
   method. */
static int bw_getter_call(Compiler *c, int v, const char **ivn, IvarSlots *sl) {
  const NodeTable *nt = c->nt;
  sl->cls = &sl->one; sl->n = 0;
  if (v < 0 || nt_kind(nt, v) != NK_CallNode || nt_ref(nt, v, "block") >= 0) return -1;
  int an;
  nt_call_args(nt, v, &an);
  const char *nm = nt_str(nt, v, "name");
  Scope *sc = comp_scope_of(c, v);
  if (an || !nm || !sc) return -1;
  int rv = nt_ref(nt, v, "receiver"), cls = -1;
  if (rv < 0) cls = sc->is_cmethod ? -1 : sc->class_id;
  else {
    TyKind rt = infer_type(c, rv);
    if (ty_is_object(rt)) cls = ty_object_class(rt);
  }
  if (cls < 0 || cls >= c->nclasses || class_is_builtin_or_standin(c, cls)) return -1;
  MtabMark mt_was = mtab_push_in(c, v);
  MethodLookup ml = { .def_class = -1 };
  int mi = call_target(c, v, cls, nm, 0, &ml);
  const char *gn = bw_getter_ivar(c, mi);
  for (int k = 0; gn && k < c->nclasses; k++) {
    MethodLookup kl = { .def_class = -1 };
    if (k != cls && is_descendant(c, k, cls) && call_target(c, -1, k, nm, 0, &kl) != mi) gn = NULL;
  }
  mtab_pop(c, mt_was);
  int ix = gn ? comp_ivar_index(&c->classes[cls], gn) : -1;
  if (ix < 0) return -1;
  *ivn = c->classes[cls].ivars[ix];
  sl->one = cls;
  sl->n = 1;
  return mi;
}

static const char *bw_enum_copy_call(Compiler *c, int cl, int n, int *argc, int *hb);
/* The receiver a call of a builtin Enumerable method's copy hands on as its
   value (`__enum_each_with_index__0(@buf) { }`, whose row answers the
   receiver, bop_answers_recv): the receiver's node, or -1 */
static int bw_copy_answered_recv(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  if (v < 0 || nt_kind(nt, v) != NK_CallNode) return -1;
  /* (so does a writer's call, `(ctx.k = a)`, whose value is its argument) */
  const char *wn = nt_str(nt, v, "name");
  size_t wl = wn ? strlen(wn) : 0;
  if (wl > 1 && wn[wl - 1] == '=' && nt_ref(nt, v, "receiver") >= 0 &&
      (wn[0] == '_' || (wn[0] >= 'a' && wn[0] <= 'z') || (wn[0] >= 'A' && wn[0] <= 'Z'))) {
    int wan;
    const int *wav = nt_call_args(nt, v, &wan);
    return wav && wan == 1 && nt_kind(nt, wav[0]) != NK_SplatNode ? wav[0] : -1;
  }
  if (nt_ref(nt, v, "receiver") >= 0) return -1;
  int an, eargc, ehb;
  const int *av = nt_call_args(nt, v, &an);
  const char *enm = av && an >= 1 ? bw_enum_copy_call(c, v, av[0], &eargc, &ehb) : NULL;
  if (!enm) return -1;
  TyKind rt = infer_type(c, av[0]);
  return ty_is_array(rt) && bop_answers_recv(rt, enm, eargc, ehb) ? av[0] : -1;
}

/* Records the source one value position `v` of a bound value gives the
   slot `dst` (bw_dst's): what it reads by reference -- a local, or an ivar
   read directly or through an attribute reader or a getter
   (bw_getter_call), each class's it may be -- else the Array it is */
static void bw_bind_one(BwGraph *g, int dst, int v) {
  Compiler *c = g->c;
  const NodeTable *nt = c->nt;
  NodeKind vk = nt_kind(nt, v);
  /* (a copy's call that answers its receiver binds what the receiver reads) */
  { int rv = dst != -3 ? bw_copy_answered_recv(c, v) : -1;
    if (rv >= 0) { bw_bind_one(g, dst, rv); return; } }
  if (dst == -3) {
    /* into a box: a read handed there goes where no edge follows */
    if (vk == NK_LocalVariableReadNode || vk == NK_InstanceVariableReadNode || vk == NK_CallNode) g->esc[v] = 1;
    return;
  }
  if (vk == NK_LocalVariableReadNode) {
    const char *n = nt_str(nt, v, "name");
    Scope *s = n ? comp_scope_of(c, v) : NULL;
    LocalVar *lv = s ? scope_local(s, n) : NULL;
    if (!lv) return;
    int id = bw_local_id(g, lv);
    if (lv->type == TY_POLY_ARRAY) bw_edge(g, dst, BW_GEN, -1, v);
    else if (id >= 0 && g->in[id]) { bw_edge(g, dst, BW_SLOT, id, v); g->modeled[v] = 1; }
    else if (bw_may_hold_array(lv->type)) bw_edge(g, dst, BW_OTHER, -1, v);
    return;
  }
  const char *ivn = NULL;
  IvarSlots isl;
  int ncl = ivar_src_slots(c, v, &ivn, &isl);
  if (!ncl && bw_getter_call(c, v, &ivn, &isl) >= 0) ncl = isl.n;
  for (int q = 0; q < ncl; q++) {
    int ci = isl.cls[q];
    int ivi = ivn ? comp_ivar_index(&c->classes[ci], ivn) : -1;
    if (ivi < 0) continue;
    TyKind k = c->classes[ci].ivar_types[ivi];
    int id = bw_ivar_id(g, ci, ivi);
    if (g->gpoly[id - g->nl]) bw_edge(g, dst, BW_GEN, -1, v);
    else if (g->in[id]) { bw_edge(g, dst, BW_SLOT, id, v); g->modeled[v] = 1; }
    else if (bw_may_hold_array(k)) bw_edge(g, dst, BW_OTHER, -1, v);
  }
  ivar_slots_free(&isl);
  if (ncl > 0) return;
  TyKind vt = infer_type(c, v);
  if (!widens_to_general(vt)) {
    if (bw_may_hold_array(vt)) bw_edge(g, dst, BW_OTHER, -1, v);   /* (a general Array a call made, a box) */
    return;
  }
  /* an Array built at the binding is built general (widen_arg_array) where
     it is a literal; one a call builds (`Array.new(1, 7.0)`, a `map`) only a
     parameter's binding converts */
  int fresh = ty_is_prim_array(vt) && is_fresh_array(c, v) && (g->to_param || vk == NK_ArrayNode);
  bw_edge(g, dst, fresh ? BW_FRESH : BW_OTHER, -1, v);
}
typedef struct { BwGraph *g; int dst; } BwBindLeaves;
static int bw_bind_leaf(const VpLeaf *lf, void *ud) {
  BwBindLeaves *b = ud;
  if (lf->kind == VPK_GAVE_UP) b->g->gave_up = 1;
  else if (lf->kind == VPK_EXPR) bw_bind_one(b->g, b->dst, lf->node);
  return 0;   /* (nil by absence; a jump's value leaves by the jump) */
}
/* Records the sources the value `val` gives the slot `dst`: one for each
   of its value positions (BW_VP) */
static void bw_bind(BwGraph *g, int dst, int val) {
  if (dst == -2 || val < 0) return;
  BwBindLeaves b = { g, dst };
  for_each_value_position(g->c->nt, val, BW_VP, bw_bind_leaf, &b);
}

/* The arguments `av` of a call into the parameters of the method `mi`. A
   query leaves out the receiver a builtin Enumerable method's copy takes
   into a box (its parameter picked while the receiver was the general
   Array): bw_value_safe judges that receiver by the builtin's rows */
static void bw_bind_params(BwGraph *g, int mi, const int *av, int an) {
  Compiler *c = g->c;
  if (mi < 0 || mi >= c->nscopes) return;
  Scope *m = &c->scopes[mi];
  ArgLayout L;
  call_layout(c, m, av, an, &L);
  g->to_param = 1;
  for (int k = 0; k < m->nparams; k++) {
    int a = layout_plain_arg(c, m, av, &L, k);
    LocalVar *p = m->pnames[k] ? scope_local(m, m->pnames[k]) : NULL;
    if (!p) continue;
    int dst = bw_dst(g, p->type, p->rbs_seeded, bw_local_id(g, p));
    if (dst == -3 && k == 0 && g->query && bw_enum_copy_of(c, mi)) continue;
    if (a >= 0) bw_bind(g, dst, a);
    /* no plain argument: a splat's element, a forwarded one, which may be
       another typed Array */
    else if (dst >= 0) bw_edge(g, dst, BW_OTHER, -1, -1);
  }
  g->to_param = 0;
  arg_layout_free(&L);
}

/* May only the program's methods answer the call `cl`: its receiver (self
   when it has none) holds no builtin's value, by the class facts (`x = use ?
   [] : Bag.new`, or a constant holding such a value, may be the builtin's
   Array, whose push stores its argument as an element), or by its type, an
   object of a program class (the facts keep a builtin part for some reads
   the type proves, an element of an Array of the program's objects)? */
static int bw_recv_user_only(Compiler *c, int cl) {
  int rv = nt_ref(c->nt, cl, "receiver");
  if (rv < 0 || !cls_fact_may_hold_any_builtin(c, rv)) return 1;
  TyKind t = infer_type(c, rv);
  return ty_is_object(t) && !class_is_builtin_or_standin(c, ty_object_class(t));
}
/* Is every method of the program the call `id` may run one the plan
   lists: no user method answers it (a builtin's call)? */
static int bw_builtin_call(Compiler *c, int id) {
  int t[CPT_MAX];
  return cplan_targets(c, id, t, CPT_MAX) == 0;
}
/* The builtin call `cl`'s receiver kind, argument count and block, as
   its rows are looked up (a receiverless call is Kernel's) */
static TyKind bw_call_rt(Compiler *c, int cl, int *argc, int *hb) {
  const NodeTable *nt = c->nt;
  nt_call_args(nt, cl, argc);
  *hb = nt_ref(nt, cl, "block") >= 0;
  int rv = nt_ref(nt, cl, "receiver");
  return rv >= 0 ? infer_type(c, rv) : BOP_KERNEL;
}
/* Does the builtin call of `nm` on a receiver of kind rt, one that does
   not answer its receiver (bop_answers_recv), answer only what its
   elements, its arguments and its block make? With a block, by its
   iterator row: a new container of the block's values (map, and `sum { }`,
   which is a map's) or of some elements (select, sort_by), an element
   (`max { }`), the memo (inject), a value it computes, or the containers
   of elements a walk of every element builds (group_by, partition); not
   the ones that chunk's and slice_when's Enumerators keep the receiver
   for. Without one, by its row and its share: one that
   answers no Enumerator and answers no value it was handed (a count, a
   truth, a String), an element or some of them (first, min), their sum, a
   copy of the receiver or of some elements (dup, take, sort, uniq,
   minmax), or a container of them and its arguments' (`+`, zip). What the
   arguments and the block's values give is read where they are. */
static int bw_answers_of_elems(TyKind rt, const char *nm, int argc, int hb) {
  if (!nm) return 0;
  if (hb) {
    const IterRow *ir = iter_row_of(rt, nm, argc);
    if (!ir) return 0;
    switch (ir->answer) {
    case IA_BLOCKVALS: case IA_SOME: case IA_ONE: case IA_MEMO: case IA_OTHER: return 1;
    /* (containers of the elements a walk of every element builds, group_by's
       and partition's; chunk_while's and slice_when's run when their
       Enumerator is) */
    case IA_GROUPS: case IA_PARTS: return ir->runs == IR_EACH;
    default: return 0;
    }
  }
  /* (its answer as the receiver's kind resolves it: blockless combination's
     tuples on a typed Array are an Enumerator whose source is the receiver) */
  const BuiltinOp *op = bop_find(bop_family_of(rt), nm, argc, 0);
  if (!op || op->result == TY_UNKNOWN || bop_native_result(op, rt) == TY_ENUMERATOR) return 0;
  switch (bop_share(bop_family_of(rt), nm)) {
  case BSH_PURE: case BSH_ELEM: case BSH_ELEM_N: case BSH_SUM: case BSH_SUB: case BSH_MERGE:
  case BSH_ITER_SEL: case BSH_ITER_FIND: case BSH_ITER_SUB:
    return 1;
  default: return 0;
  }
}
/* Is the receiver of the builtin call of `nm` on a receiver of kind rt
   handed to its block: no iterator row has the call, or one of its values
   a step yields is the receiver itself (tap, then)? */
static int bw_row_sees_recv(TyKind rt, const char *nm, int argc, int hb) {
  if (!hb) return 0;
  const IterRow *ir = iter_row_of(rt, nm, argc);
  if (!ir) return 1;
  for (int i = 0; i < ir->nyield && i < 3; i++) if (ir->yield[i] == YS_RECV) return 1;
  return 0;
}
static int bw_block_sees_recv(Compiler *c, int cl) {
  int argc, hb;
  TyKind rt = bw_call_rt(c, cl, &argc, &hb);
  return bw_row_sees_recv(rt, nt_str(c->nt, cl, "name"), argc, hb);
}
/* The builtin Enumerable method whose builtins/ definition the method mi
   is a per-site copy of (desugar_builtins' `__enum_find__0`, enum_bi on
   its def, whose first parameter takes the receiver: arity_recv_slot), else
   NULL: not a copy of the program's own definition of the name (a
   reopening's, enum_own_def; one the program gives Enumerable), nor one
   whose walk raises under another name (enum_walk_as) */
const char *bw_enum_copy_of(Compiler *c, int mi) {
  const NodeTable *nt = c->nt;
  const Scope *m = mi >= 0 && mi < c->nscopes ? &c->scopes[mi] : NULL;
  int d = m ? m->def_node : -1;
  if (d < 0 || m->nparams < 1 || !m->pnames[0] || !is_reopen_self_name(m->pnames[0])) return NULL;
  int bi = (int)nt_int(nt, d, "enum_bi", -1);
  if (bi < 0 || bi >= sp_builtin_enum_names_n || nt_pass_flag(nt, d, NT_PF_ENUM_OWN_DEF) ||
      nt_pass_flag(nt, d, NT_PF_ENUM_PROG_DEF) || nt_str(nt, d, "enum_walk_as"))
    return NULL;
  return sp_builtin_enum_names[bi];
}
/* The builtin Enumerable method the call `cl` runs where it is the call
   desugar_builtins made of one on the receiver `n` (`x.find { }` runs
   `__enum_find__0(x) { }`): its one target is a copy of the builtins/
   definition (bw_enum_copy_of) and `n` its first argument. *argc counts
   the arguments after the receiver; *hb is whether it has a block: a
   literal one, or a Symbol's (`&:abs`). NULL otherwise, and for a block
   passed by value (`&blk`), which may be nil at run time, when the copy
   answers an Enumerator of the receiver. */
static const char *bw_enum_copy_call(Compiler *c, int cl, int n, int *argc, int *hb) {
  const NodeTable *nt = c->nt;
  int an, t[CPT_MAX];
  const int *av = nt_call_args(nt, cl, &an);
  if (nt_ref(nt, cl, "receiver") >= 0 || !av || an < 1 || av[0] != n || cplan_targets(c, cl, t, CPT_MAX) != 1) return NULL;
  int blk = nt_ref(nt, cl, "block");
  if (blk >= 0 && nt_kind(nt, blk) != NK_BlockNode &&
      !(nt_kind(nt, blk) == NK_BlockArgumentNode && nt_kind(nt, nt_ref(nt, blk, "expression")) == NK_SymbolNode))
    return NULL;
  *argc = an - 1;
  *hb = blk >= 0;
  return bw_enum_copy_of(c, t[0]);
}
/* Does the builtin call `cl` throw its block's value away: its iterator
   row answers the receiver (each and its kin), or it is an Enumerator's
   generator? */
static int bw_block_value_dropped(Compiler *c, int cl) {
  if (!bw_builtin_call(c, cl)) return 0;
  if (cplan_core_generator(c, cl)) return 1;
  int argc, hb;
  TyKind rt = bw_call_rt(c, cl, &argc, &hb);
  /* (an Enumerator's walk answers what made it: `map.each_with_index`
     the block's values; iter_row_of's any-receiver rows do not see that) */
  if (!(rt == BOP_ANY_ARRAY || rt == BOP_ANY_HASH || ty_is_array(rt) || ty_is_obj_array(rt) || ty_is_hash(rt) ||
        rt == TY_INT || rt == TY_FLOAT || rt == TY_STRING || rt == TY_RANGE || rt == TY_FLOAT_RANGE))
    return 0;
  const IterRow *ir = iter_row_of(rt, nt_str(c->nt, cl, "name"), argc);
  return ir && ir->answer == IA_RECV;
}
/* The call that takes `n`, a child of `e` (where a climb ended), as one of
   its arguments; -1 for none */
static int bw_arg_call(const NodeTable *nt, const int *par, int e, int n) {
  int cl = nt_kind(nt, e) == NK_ArgumentsNode ? par[e] : e;
  if (cl < 0 || nt_kind(nt, cl) != NK_CallNode) return -1;
  int an; const int *av = nt_call_args(nt, cl, &an);
  for (int i = 0; av && i < an; i++) if (av[i] == n) return cl;
  return -1;
}

typedef struct { int mi, call; } BwCaller;
typedef struct {
  BwGraph *g; const int *parent; char *modeled; char *ret; int any;
  BwCaller *calls; int ncalls;   /* the calls whose value a method's may be; mi -1: the plan cannot list them */
  int lseen[32][2]; int nlseen;  /* the locals (def node, name node) bw_local_elem_safe is following */
  ANameIndex locals, params;      /* bw_index_locals: the local variable and the parameter nodes by name */
  int *yields, nyields, *cwrites, ncwrites, *supers, nsupers, *lroot, indexed;
  char (*lmemo)[2];                /* per local node: bw_local_elem_safe's answer + 1 (by fresh_only), 0 not asked */
  int lcyc;                        /* the lowest lseen entry a revisit leaned on (INT_MAX none) */
  char *mmemo;                     /* per method: bw_method_elem_safe's answer + 1, 3 being asked */
} BwReads;

/* Lists once the local variable nodes by name and the yields, which the
   element follow asks per local and per method */
static void bw_index_locals(BwReads *r) {
  if (r->indexed) return;
  r->indexed = 1;
  Compiler *c = r->g->c;
  const NodeTable *nt = c->nt;
  int cap = 0, wcap = 0, scap = 0;
  for (int id = 0; id < nt->count && id < c->node_cap; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k == NK_SuperNode || k == NK_ForwardingSuperNode) {
      SP_VEC_ENSURE(r->supers, scap, r->nsupers + 1, 16);
      r->supers[r->nsupers++] = id;
      continue;
    }
    if (k == NK_YieldNode) {
      SP_VEC_ENSURE(r->yields, cap, r->nyields + 1, 16);
      r->yields[r->nyields++] = id;
      continue;
    }
    if (k == NK_CallOrWriteNode || k == NK_CallAndWriteNode || k == NK_CallOperatorWriteNode) {
      SP_VEC_ENSURE(r->cwrites, wcap, r->ncwrites + 1, 16);
      r->cwrites[r->ncwrites++] = id;
      continue;
    }
    const char *nm = nt_str(nt, id, "name");
    if (!nm) continue;
    if (nt_is_lvar_kind(k)) ani_add(&r->locals, nm, id);
    else if (k == NK_RequiredParameterNode || k == NK_OptionalParameterNode || k == NK_RestParameterNode ||
             k == NK_RequiredKeywordParameterNode || k == NK_OptionalKeywordParameterNode ||
             k == NK_KeywordRestParameterNode || k == NK_BlockParameterNode || k == NK_BlockLocalVariableNode)
      ani_add(&r->params, nm, id);
  }
  ani_sort(&r->locals);
  ani_sort(&r->params);
  r->lmemo = sp_xcalloc((size_t)r->locals.n + 1, sizeof *r->lmemo);
  r->lroot = sp_xmalloc(sizeof(int) * ((size_t)r->locals.n + 1));
  for (int q = 0; q < r->locals.n; q++) r->lroot[q] = -2;
}

/* The method (DefNode) the node `v` is in; -1 for the program's top level */
static int bw_def_root(const BwReads *r, int v) {
  const NodeTable *nt = r->g->c->nt;
  for (int q = r->parent[v]; q >= 0; q = r->parent[q])
    if (nt_kind(nt, q) == NK_DefNode) return q;
  return -1;
}
/* bw_def_root of the local node at index entry q */
static int bw_lroot(BwReads *r, int q) {
  if (r->lroot[q] == -2) r->lroot[q] = bw_def_root(r, r->locals.e[q].v);
  return r->lroot[q];
}

/* Is the RequiredParameterNode `id` a method's own positional parameter
   (not a block's, a lambda's, a destructured one's)? */
static int bw_def_param(BwReads *r, int id) {
  const NodeTable *nt = r->g->c->nt;
  int ps = r->parent[id];
  if (ps < 0 || nt_kind(nt, ps) != NK_ParametersNode) return 0;
  int d = r->parent[ps];
  return d >= 0 && nt_kind(nt, d) == NK_DefNode && nt_ref(nt, d, "parameters") == ps;
}
static int bw_value_safe(BwReads *r, int x);
static int bw_yield_safe(BwReads *r, int yn, int n, int depth);
static int bw_elem_safe(BwReads *r, int x, int depth);
static int bw_block_value_elem_safe(BwReads *r, int bc, int depth);
static int bw_method_elem_safe(BwReads *r, int mi, int depth);
static int bw_local_elem_safe(BwReads *r, int w, int fresh_only, int depth);
static int bw_yielder_call(Compiler *c, const int *par, int cl);

/* Is a node of the program inside the subtree at `root`? */

/* Does the BlockNode `blk` bind the value a step hands it at position `i`
   only to a plain parameter every read of which bw_elem_safe allows (or to
   none)? A numbered or `it` parameter, an optional, a rest, a destructured
   one or a write of the parameter does not. Default no. */
static int bw_block_param_safe(BwReads *r, int blk, int i, int depth) {
  Compiler *c = r->g->c;
  const NodeTable *nt = c->nt;
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return 0;
  int bp = nt_ref(nt, blk, "parameters"), np = 0;
  if (bp < 0) return 1;
  if (nt_kind(nt, bp) != NK_BlockParametersNode) return 0;
  int ps = nt_ref(nt, bp, "parameters");
  if (ps < 0) return 1;
  int no = 0, nr = 0, nk = 0;
  (void)nt_arr(nt, ps, "optionals", &no); (void)nt_arr(nt, ps, "posts", &nr); (void)nt_arr(nt, ps, "keywords", &nk);
  if (no || nr || nk || nt_ref(nt, ps, "rest") >= 0 || nt_ref(nt, ps, "keyword_rest") >= 0) return 0;
  const int *req = nt_arr(nt, ps, "requireds", &np);
  if (i >= np) return 1;
  if (nt_kind(nt, req[i]) != NK_RequiredParameterNode) return 0;
  const char *pn = nt_str(nt, req[i], "name");
  if (!pn) return 0;
  bw_index_locals(r);
  for (int q = ani_first(&r->locals, pn); q < r->locals.n && sp_streq(r->locals.e[q].name, pn); q++) {
    int v = r->locals.e[q].v;
    if (!nt_within(r->parent, v, blk)) continue;
    if (nt_kind(nt, v) != NK_LocalVariableReadNode || !bw_elem_safe(r, v, depth + 1)) return 0;
  }
  return 1;
}

/* Is the value of the node `x`, an element of a slot's Array or a value
   made from one, used only where the slot's being made the general Array
   re-types no other slot: thrown away, tested, printed, or an operand of a
   builtin that keeps none of its operands (BSH_PURE) and whose value holds
   no Array and is used so in turn? An element of the general Array is a
   boxed value: a slot written from it, or an Array or a Hash built from it
   (`loc = [a[0]]`, `@t += e`), takes the general kind on its next
   derivation, while a parameter already bound from that slot stays typed
   and gets a copy. Default no. */
static int bw_elem_safe(BwReads *r, int x, int depth) {
  Compiler *c = r->g->c;
  const NodeTable *nt = c->nt;
  if (x < 0 || x >= nt->count || depth > 16) return 0;
  if (an_node_dropped(c, x)) return 1;
  VpUp up;
  VpUpKind k = vp_climb(nt, r->parent, x, BW_VP, &up);
  if (k == VPU_DROPPED) return 1;
  if (k != VPU_ENDED) return 0;
  if (vp_up_loop(nt, &up) >= 0 || vp_up_effect_clause(nt, &up)) return 1;
  int d = vp_up_def(nt, &up);
  if (d >= 0) {
    /* the value of its method: wherever each call of it goes */
    for (int mi = 0; mi < c->nscopes; mi++)
      if (c->scopes[mi].def_node == d && !bw_method_elem_safe(r, mi, depth)) return 0;
    return 1;
  }
  int bc = vp_up_block_call(nt, r->parent, &up);
  if (bc >= 0) return bw_block_value_elem_safe(r, bc, depth);
  int e = up.parent, n = up.node;
  NodeKind ek = nt_kind(nt, e);
  if ((ek == NK_IfNode || ek == NK_UnlessNode || ek == NK_WhileNode || ek == NK_UntilNode) && nt_ref(nt, e, "predicate") == n)
    return 1;
  /* spliced into a String, which stays a String */
  if (ek == NK_EmbeddedStatementsNode || ek == NK_InterpolatedStringNode) return 1;
  /* an element of an Array literal: a fresh Array, which goes on as its elements do (`p [x, i]`) */
  if (ek == NK_ArrayNode) return bw_elem_safe(r, e, depth + 1);
  /* written to a local: it goes where the local's reads do; an operator
     write hands it to its operator first, which a builtin's pure one keeps
     nowhere (`t += e` on a Float; a program's own `+` may store it) */
  if ((ek == NK_LocalVariableWriteNode || ek == NK_LocalVariableOperatorWriteNode || ek == NK_LocalVariableOrWriteNode ||
       ek == NK_LocalVariableAndWriteNode) && nt_ref(nt, e, "value") == n) {
    if (ek == NK_LocalVariableOperatorWriteNode) {
      const char *op = nt_str(nt, e, "binary_operator");
      if (!op || bop_share(bop_family_of(infer_type(c, e)), op) != BSH_PURE) return 0;
    }
    return bw_local_elem_safe(r, e, 0, depth);
  }
  /* yielded: to the block of each call of the method */
  if (ek == NK_YieldNode) return bw_yield_safe(r, e, n, depth);
  if (ek == NK_ArgumentsNode && r->parent[e] >= 0 && nt_kind(nt, r->parent[e]) == NK_YieldNode)
    return bw_yield_safe(r, r->parent[e], n, depth);
  int cl = bw_arg_call(nt, r->parent, e, n);
  int asrecv = cl < 0 && ek == NK_CallNode && nt_ref(nt, e, "receiver") == n;
  if (asrecv) cl = e;
  /* handed to a generator's yielder: it goes where the generator does */
  if (cl >= 0 && !asrecv) {
    int gen = bw_yielder_call(c, r->parent, cl);
    if (gen >= 0) return bw_elem_safe(r, gen, depth + 1);
  }
  if (cl < 0 || !bw_builtin_call(c, cl) || nt_ref(nt, cl, "block") >= 0) return 0;
  const char *cn = nt_str(nt, cl, "name");
  if (!cn) return 0;
  if (!asrecv && nt_ref(nt, cl, "receiver") < 0) {
    if (is_text_print(cn)) return 1;
    if (is_inspect_print(cn)) return bw_elem_safe(r, cl, depth + 1);
    return 0;
  }
  int argc, hb;
  TyKind rt = bw_call_rt(c, cl, &argc, &hb);
  int sh = bop_share(bop_family_of(rt), cn);
  /* stored into a container a local holds that every write of it builds
     (`h[i] = e`, `b << e`): the container goes where the local's reads do,
     and the call's value where it goes */
  int crv = nt_ref(nt, cl, "receiver");
  if (!asrecv && crv >= 0 && nt_kind(nt, crv) == NK_LocalVariableReadNode &&
      (sh == BSH_STORE_LAST || sh == BSH_STORE_ALL || sh == BSH_STORE_TAIL))
    return bw_local_elem_safe(r, crv, 1, depth) && bw_elem_safe(r, cl, depth + 1);
  if (sh != BSH_PURE || !bw_holds_no_array(infer_type(c, cl))) return 0;
  return bw_elem_safe(r, cl, depth + 1);
}

/* Is the local the node `w` names (a write or a read of it) used only
   where bw_elem_safe allows, its value being made from an element: every
   read of its name in the method `w` is in (the program's top level when
   none), and every operator write's value? With fresh_only, every write of
   it must also build the value (a literal, a `new`), so that no other
   holder shares it. A local this walk is already following counts as
   allowed: its other uses are asked where it was met. Default no. */
static int bw_local_elem_safe(BwReads *r, int w, int fresh_only, int depth) {
  Compiler *c = r->g->c;
  const NodeTable *nt = c->nt;
  const char *ln = nt_str(nt, w, "name");
  if (!ln || depth > 16) return 0;
  int root = bw_def_root(r, w);
  bw_index_locals(r);
  int first = ani_first(&r->locals, ln), end = first;
  while (end < r->locals.n && sp_streq(r->locals.e[end].name, ln)) end++;
  for (int q = first; q < end; q++)
    if (r->locals.e[q].v == w && r->lmemo[q][fresh_only]) return r->lmemo[q][fresh_only] - 1;
  for (int i = 0; i < r->nlseen; i++)
    if (r->lseen[i][0] == root && sp_streq(nt_str(nt, r->lseen[i][1], "name"), ln)) {
      if (i < r->lcyc) r->lcyc = i;
      return 1;
    }
  /* a container a parameter holds was built by no write of it */
  if (fresh_only) {
    if (is_numbered_param_name(ln) || sp_streq(ln, "it")) return 0;
    for (int q = ani_first(&r->params, ln); q < r->params.n && sp_streq(r->params.e[q].name, ln); q++)
      if (bw_def_root(r, r->params.e[q].v) == root) return 0;
  }
  if (r->nlseen >= 32) return 0;
  int k = r->nlseen, outer = r->lcyc;
  r->lseen[k][0] = root; r->lseen[k][1] = w; r->nlseen++;
  r->lcyc = INT_MAX;
  int ok = 1;
  for (int q = first; ok && q < end; q++) {
    int v = r->locals.e[q].v;
    if (bw_lroot(r, q) != root) continue;
    NodeKind vk = nt_kind(nt, v);
    if (vk == NK_LocalVariableReadNode) {
      /* a container's receiver of a store into it: it only takes more, and
         the store's value (the container, or the stored value) goes on */
      int sc = fresh_only ? r->parent[v] : -1;
      if (sc >= 0 && nt_kind(nt, sc) == NK_CallNode && nt_ref(nt, sc, "receiver") == v && nt_ref(nt, sc, "block") < 0 &&
          bw_builtin_call(c, sc)) {
        int sh = bop_share(bop_family_of(infer_type(c, v)), nt_str(nt, sc, "name"));
        if (sh == BSH_STORE_LAST || sh == BSH_STORE_ALL || sh == BSH_STORE_TAIL) { ok = bw_elem_safe(r, sc, depth + 1); continue; }
      }
      ok = bw_elem_safe(r, v, depth + 1);
      continue;
    }
    if (vk == NK_LocalVariableTargetNode) { ok = !fresh_only; continue; }
    /* a write's own value is the local's value too (`loc = cur = [e]`, a
       method that ends in `x = [e]`) */
    ok = bw_elem_safe(r, v, depth + 1);
    if (ok && fresh_only) {
      int val = vk == NK_LocalVariableWriteNode ? nt_paren_single(nt, nt_ref(nt, v, "value")) : -1;
      NodeKind fk = val >= 0 ? nt_kind(nt, val) : NK_NilNode;
      ok = fk == NK_ArrayNode || fk == NK_HashNode ||
           (fk == NK_CallNode && nt_name_is(nt, val, SYM_NEW) && bw_builtin_call(c, val));
    }
  }
  r->nlseen--;
  /* an answer that leans on no local met further out holds wherever it is
     asked: each node of the local keeps it */
  int inner = r->lcyc;
  r->lcyc = inner < k && inner < outer ? inner : outer;
  if (!ok || inner >= k)
    for (int q = first; q < end; q++)
      if (bw_lroot(r, q) == root) r->lmemo[q][fresh_only] = (char)(ok + 1);
  return ok;
}

/* bw_block_param_safe of the parameter at `i`, or, where a step hands the
   block one value (`one`), of every parameter: an Array value splats over
   them (`each_slice(2) { |x, y| }`, `yield [a, b]` to `|x, y|`) */
static int bw_block_params_safe(BwReads *r, int blk, int i, int one, int depth) {
  const NodeTable *nt = r->g->c->nt;
  if (!one) return bw_block_param_safe(r, blk, i, depth);
  int bp = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode ? nt_ref(nt, blk, "parameters") : -1;
  int ps = bp >= 0 && nt_kind(nt, bp) == NK_BlockParametersNode ? nt_ref(nt, bp, "parameters") : -1, np = 0;
  if (ps >= 0) (void)nt_arr(nt, ps, "requireds", &np);
  for (int k = 0; k < (np > 1 ? np : 1); k++)
    if (!bw_block_param_safe(r, blk, k, depth)) return 0;
  return 1;
}

/* Does the builtin call `cl`, on a slot's Array, hand its block only
   values the slot's being made the general Array re-types nowhere: no
   block, or an iterator row whose values a step yields are each a number,
   an index or a fresh value, or go where bw_block_param_safe allows?
   Default no. */
static int bw_block_elems_safe(BwReads *r, int cl) {
  Compiler *c = r->g->c;
  const NodeTable *nt = c->nt;
  int blk = nt_ref(nt, cl, "block");
  if (blk < 0) return 1;
  int argc, hb;
  TyKind rt = bw_call_rt(c, cl, &argc, &hb);
  const IterRow *ir = iter_row_of(rt, nt_str(nt, cl, "name"), argc);
  if (!ir || nt_kind(nt, blk) != NK_BlockNode) return 0;
  for (int i = 0; i < ir->nyield && i < 3; i++) {
    int y = ir->yield[i];
    if (y == YS_NONE || y == YS_NUM || y == YS_INDEX || y == YS_FRESH) continue;
    /* a run of the elements or a tuple of them is an Array holding them: no element */
    if (y == YS_SUB || y == YS_TUPLE || y == YS_PAIR) return 0;
    if (!bw_block_params_safe(r, blk, i, ir->nyield == 1, 0)) return 0;
  }
  return 1;
}

/* Lists once, for each call and super, the methods whose value is its
   value (cplan_targets; a super's, cplan_entries), and the calls whose
   methods the plan cannot list */
static void bw_index_callers(BwReads *r) {
  if (r->calls) return;
  Compiler *c = r->g->c;
  const NodeTable *nt = c->nt;
  int cap = 256, t[CPT_MAX];
  r->calls = sp_xmalloc(sizeof *r->calls * (size_t)cap);
  r->ncalls = 0;
  for (int id = 0; id < nt->count && id < c->node_cap; id++) {
    NodeKind k = nt_kind(nt, id);
    int n;
    if (k == NK_CallNode) n = cplan_targets(c, id, t, CPT_MAX);
    else if (k == NK_SuperNode || k == NK_ForwardingSuperNode) n = cplan_entries(c, id, t, CPT_MAX);
    else continue;
    for (int q = 0; q < (n == CPT_UNKNOWN ? 1 : n); q++) {
      if (r->ncalls == cap) { cap *= 2; r->calls = sp_xrealloc(r->calls, sizeof *r->calls * (size_t)cap); }
      r->calls[r->ncalls++] = (BwCaller){ n == CPT_UNKNOWN ? -1 : t[q], id };
    }
  }
}
/* May the call `id`, whose methods the plan cannot list, run a method of
   the name `mn` (cplan_entries_bound_names)? */
static int bw_unlisted_reaches(Compiler *c, int id, const char *mn) {
  const char *bn[2];
  int nb = cplan_entries_bound_names(c, id, bn);
  for (int q = 0; q < nb; q++) if (bn[q] && sp_streq(bn[q], mn)) return 1;
  return nb <= 0;
}

/* Was the call `cl` bound as a read of the ivar the getter mi hands back
   (bw_getter_call)? */
static int bw_getter_modeled(Compiler *c, int cl, int mi) {
  const char *ivn = NULL;
  IvarSlots sl;
  int m = bw_getter_call(c, cl, &ivn, &sl);
  ivar_slots_free(&sl);
  return m >= 0 && m == mi;
}

/* Is every call of the method `mi` one whose value bw_value_safe takes?
   The method's value is the read's then. A method a call by a runtime name
   may reach (dynamic) is not. */
static int bw_method_value_safe(BwReads *r, int mi) {
  Compiler *c = r->g->c;
  const NodeTable *nt = c->nt;
  if (r->ret[mi] == 1) return 1;
  if (r->ret[mi] == 2 || r->ret[mi] == 3) return 0;   /* (unsafe, or being asked: a cycle is not proved safe) */
  r->ret[mi] = 3;
  const char *mn = c->scopes[mi].name;
  int ok = mn && !r->any && !bw_entered_unseen(&c->scopes[mi]) && !bw_name_reached_unseen(c, mn);
  bw_index_callers(r);
  for (int q = 0; ok && q < r->ncalls; q++) {
    const BwCaller *k = &r->calls[q];
    if (k->mi == mi || (k->mi < 0 && bw_unlisted_reaches(c, k->call, mn)))
      /* (a call a binding hands on was modeled as a reader's: this method's
         value goes there unseen, but where the call is this getter's, whose
         value its ivar's edge is -- and only there: the call's other uses,
         a box another target takes it into or a builtin's arm beside a
         program method's, still count, as a direct read's do) */
      if ((r->modeled[k->call] && !bw_getter_modeled(c, k->call, mi)) || !bw_value_safe(r, k->call)) ok = 0;
  }
  /* an `x.m ||= v` (and `&&=`, `+=`) calls m for its value too */
  for (int id = 0; ok && id < nt->count && id < c->node_cap; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k != NK_CallOrWriteNode && k != NK_CallAndWriteNode && k != NK_CallOperatorWriteNode) continue;
    const char *rn = nt_str(nt, id, "name");
    if (!rn || sp_streq(rn, mn)) ok = 0;
  }
  r->ret[mi] = ok ? 1 : 2;
  return ok;
}

/* The Enumerator generator call (`Enumerator.new { |y| }`) whose
   yielder the call `cl` hands its argument to (`y << v`, `y.yield(v)`,
   `y.call(v)`, the yielder a local no other write sets), or -1 */
static int bw_yielder_call(Compiler *c, const int *par, int cl) {
  const NodeTable *nt = c->nt;
  const char *cn = nt_str(nt, cl, "name");
  int rv = nt_ref(nt, cl, "receiver");
  if (!cn || rv < 0 || nt_kind(nt, rv) != NK_LocalVariableReadNode || nt_ref(nt, cl, "block") >= 0) return -1;
  if (!sp_streq(cn, "<<") && !sp_streq(cn, "yield") && !sp_streq(cn, "call")) return -1;
  const char *yn = nt_str(nt, rv, "name");
  /* the BlockNode the yielder is the first parameter of */
  for (int q = par[rv]; q >= 0; q = par[q]) {
    if (nt_kind(nt, q) == NK_DefNode) return -1;
    if (nt_kind(nt, q) != NK_BlockNode) continue;
    int bp = nt_ref(nt, q, "parameters"), ps = bp >= 0 && nt_kind(nt, bp) == NK_BlockParametersNode ? nt_ref(nt, bp, "parameters") : -1;
    int np = 0;
    const int *req = ps >= 0 ? nt_arr(nt, ps, "requireds", &np) : NULL;
    if (!req || np < 1 || nt_kind(nt, req[0]) != NK_RequiredParameterNode || !yn || !nt_str(nt, req[0], "name") ||
        !sp_streq(nt_str(nt, req[0], "name"), yn))
      continue;
    int gen = par[q];
    if (gen < 0 || nt_kind(nt, gen) != NK_CallNode || nt_ref(nt, gen, "block") != q) return -1;
    if (!cplan_core_generator(c, gen) || !bw_builtin_call(c, gen)) return -1;
    /* (the yielder written in the block: some other value) */
    for (int v = 0; v < nt->count && v < c->node_cap; v++) {
      NodeKind vk = nt_kind(nt, v);
      if ((vk == NK_LocalVariableWriteNode || vk == NK_LocalVariableTargetNode || vk == NK_LocalVariableOperatorWriteNode ||
           vk == NK_LocalVariableOrWriteNode || vk == NK_LocalVariableAndWriteNode) &&
          nt_str(nt, v, "name") && sp_streq(nt_str(nt, v, "name"), yn) && nt_within(par, v, q))
        return -1;
    }
    return gen;
  }
  return -1;
}

/* Is every call of the method `mi` one whose value bw_elem_safe allows,
   the method's value being made from an element? A method a call the plan
   cannot list may run, or a call by a name the program does not show may
   reach, is not. Default no. */
static int bw_method_elem_safe(BwReads *r, int mi, int depth) {
  Compiler *c = r->g->c;
  const NodeTable *nt = c->nt;
  const char *mn = c->scopes[mi].name;
  if (!mn || r->any || depth > 16 || bw_entered_unseen(&c->scopes[mi]) || bw_name_reached_unseen(c, mn)) return 0;
  if (!r->mmemo) r->mmemo = sp_xcalloc((size_t)c->nscopes + 1, 1);
  if (r->mmemo[mi]) return r->mmemo[mi] == 2;   /* (being asked: a cycle is not proved) */
  r->mmemo[mi] = 3;
  int ok = 1;
  bw_index_callers(r);
  for (int q = 0; ok && q < r->ncalls; q++) {
    const BwCaller *k = &r->calls[q];
    if (k->mi < 0) { if (bw_unlisted_reaches(c, k->call, mn)) ok = 0; continue; }
    if (k->mi == mi && !bw_elem_safe(r, k->call, depth + 1)) ok = 0;
  }
  /* an `x.m ||= v` (and `&&=`, `+=`) calls m for its value too */
  bw_index_locals(r);
  for (int q = 0; ok && q < r->ncwrites; q++) {
    int id = r->cwrites[q];
    const char *rn = nt_str(nt, id, "name");
    if (!rn || sp_streq(rn, mn)) ok = 0;
  }
  r->mmemo[mi] = (char)(ok + 1);
  return ok;
}

/* Is the value of the block of the call `bc`, made from an element, used
   only where bw_elem_safe allows: a builtin iterator throws it away, or it
   is the value of each yield of every method the call may enter, which
   takes the block by no `&` parameter? Default no. */
static int bw_block_value_elem_safe(BwReads *r, int bc, int depth) {
  Compiler *c = r->g->c;
  const NodeTable *nt = c->nt;
  if (bw_builtin_call(c, bc)) return bw_block_value_dropped(c, bc);
  int t[CPT_MAX];
  int nm = cplan_targets(c, bc, t, CPT_MAX);
  if (nm == CPT_UNKNOWN || nm <= 0 || depth > 16) return 0;
  for (int q = 0; q < nm; q++) {
    if (t[q] < 0 || t[q] >= c->nscopes) return 0;
    int d = c->scopes[t[q]].def_node;
    if (d < 0) return 0;
    int ps = nt_ref(nt, d, "parameters");
    if (ps >= 0 && nt_ref(nt, ps, "block") >= 0) return 0;
    bw_index_locals(r);
    /* a super that takes no block of its own hands this one on to the
       parent's method, whose yields this does not ask */
    for (int si = 0; si < r->nsupers; si++)
      if (nt_within(r->parent, r->supers[si], d) &&
          (nt_kind(nt, r->supers[si]) == NK_ForwardingSuperNode || nt_ref(nt, r->supers[si], "block") < 0))
        return 0;
    for (int yi = 0; yi < r->nyields; yi++) {
      int y = r->yields[yi];
      if (!nt_within(r->parent, y, d)) continue;
      Scope *ys = comp_scope_of(c, y);
      if (!ys || ys->idx != t[q]) continue;
      if (!bw_elem_safe(r, y, depth + 1)) return 0;
    }
  }
  return 1;
}

/* Is the value `n`, an argument of the yield `yn`, bound in the block of
   every call of the yield's method only where bw_block_param_safe allows?
   A method a call the plan cannot list may run, or one a call by a name
   the program does not show may reach, is not; nor is a call that hands
   on a block it does not show (`&b`, a bare super's). Default no. */
static int bw_yield_safe(BwReads *r, int yn, int n, int depth) {
  Compiler *c = r->g->c;
  const NodeTable *nt = c->nt;
  int an = 0, pos = -1, ya = nt_ref(nt, yn, "arguments");
  const int *av = ya >= 0 ? nt_arr(nt, ya, "arguments", &an) : NULL;
  for (int q = 0; av && q < an; q++) {
    if (nt_kind(nt, av[q]) == NK_SplatNode) return 0;
    if (av[q] == n) pos = q;
  }
  Scope *s = comp_scope_of(c, yn);
  if (pos < 0 || !s || s->def_node < 0 || depth > 16) return 0;
  int mi = s->idx;
  const char *mn = s->name;
  if (!mn || r->any || bw_entered_unseen(s) || bw_name_reached_unseen(c, mn)) return 0;
  bw_index_callers(r);
  for (int q = 0; q < r->ncalls; q++) {
    const BwCaller *k = &r->calls[q];
    if (k->mi < 0) { if (bw_unlisted_reaches(c, k->call, mn)) return 0; continue; }
    if (k->mi != mi) continue;
    int blk = nt_ref(nt, k->call, "block");
    /* a super with no block of its own hands on its method's block, from
       calls this does not ask */
    if (nt_kind(nt, k->call) == NK_ForwardingSuperNode || (nt_kind(nt, k->call) == NK_SuperNode && blk < 0)) return 0;
    if (blk >= 0 && !bw_block_params_safe(r, blk, pos, an == 1, depth + 1)) return 0;
  }
  return 1;
}

/* Does the value of the node `x`, which is a slot's Array (a read of it, or
   a call answering it), go only where the slot's being made the general
   Array cannot copy it away from a typed holder? It climbs through the
   value positions (BW_VP) to the node that takes the value as an input.
   Default no: only the places named here are. */
static int bw_value_safe(BwReads *r, int x) {
  Compiler *c = r->g->c;
  const NodeTable *nt = c->nt;
  if (x < 0 || x >= nt->count || r->g->esc[x]) return 0;
  if (!r->modeled[x] && an_node_dropped(c, x)) return 1;   /* thrown away */
  VpUp up;
  VpUpKind k = vp_climb(nt, r->parent, x, BW_VP, &up);
  if (k == VPU_DROPPED) return !r->modeled[x];
  if (k != VPU_ENDED) return 0;
  int e = up.parent, n = up.node;
  NodeKind ek = nt_kind(nt, e);
  /* (a query's read as the receiver or an argument of a call in the arm of
     a builtin Enumerable method's copy that never runs, enum_dead_arm: the
     copy serves a call with a literal block, and the arm for none answers
     an Enumerator of the receiver) */
  int dc = ek == NK_ArgumentsNode ? r->parent[e] : e;
  if (dc >= 0 && nt_kind(nt, dc) == NK_CallNode && nt_int(nt, dc, "enum_dead_arm", 0)) return 1;
  /* (the value of a copy's call that answers its receiver, written where
     the write binds the receiver's read, bw_bind_one) */
  if (!r->modeled[x] && (ek == NK_LocalVariableWriteNode || ek == NK_InstanceVariableWriteNode)) {
    int rv = bw_copy_answered_recv(c, x);
    if (rv >= 0) return bw_value_safe(r, e);
  }
  if (r->modeled[x]) {
    /* handed on by a binding the graph follows: the value of a write, which
       is the same Array and goes on, or an argument -- and a writer's
       (`self.k = a`, `x[i] = a`) or instance_variable_set's value is its
       argument */
    if (ek == NK_LocalVariableWriteNode || ek == NK_InstanceVariableWriteNode) return bw_value_safe(r, e);
    int cl = bw_arg_call(nt, r->parent, e, n);
    const char *cn = cl >= 0 ? nt_str(nt, cl, "name") : NULL;
    if (!cn) return 0;
    /* (a query follows the Array only into the user methods the graph
       binds: a receiver that may be a builtin's (`x = use ? [] : Bag.new;
       x.push(@buf)`) may take it where no edge follows, an Array's element) */
    if (r->g->query && !bw_recv_user_only(c, cl)) return 0;
    size_t cnl = strlen(cn);
    if (is_ivar_set_name(cn) || (cnl > 1 && cn[cnl - 1] == '=')) return bw_value_safe(r, cl);
    return 1;
  }
  if (vp_up_loop(nt, &up) >= 0 || vp_up_effect_clause(nt, &up)) return 1;   /* run for its effect */
  int d = vp_up_def(nt, &up);
  if (d >= 0) {
    /* the value of its method: wherever each call of it goes */
    for (int mi = 0; mi < c->nscopes; mi++)
      if (c->scopes[mi].def_node == d && !bw_method_value_safe(r, mi)) return 0;
    return 1;
  }
  int bc = vp_up_block_call(nt, r->parent, &up);
  if (bc >= 0) return bw_block_value_dropped(c, bc);   /* a block's value a builtin iterator throws away */
  /* tested */
  if ((ek == NK_IfNode || ek == NK_UnlessNode || ek == NK_WhileNode || ek == NK_UntilNode) && nt_ref(nt, e, "predicate") == n)
    return 1;
  int cl = bw_arg_call(nt, r->parent, e, n);
  /* (a query's Array whose elements hold no Array, as the receiver of a
     builtin Enumerable method's copy, `__enum_find__0(x) { }`: judged as
     the builtin's receiver, below, by its rows) */
  int eargc, ehb;
  const char *enm = cl >= 0 && r->g->query ? bw_enum_copy_call(c, cl, n, &eargc, &ehb) : NULL;
  if (enm) {
    TyKind rt = infer_type(c, n);
    if (!ty_is_array(rt) || !bw_holds_no_array(ty_array_elem(rt)) || bw_row_sees_recv(rt, enm, eargc, ehb)) return 0;
    if (bop_answers_recv(rt, enm, eargc, ehb)) return bw_value_safe(r, cl);
    return bw_answers_of_elems(rt, enm, eargc, ehb);
  }
  /* (a query's Array whose elements hold no Array, as an argument of a
     builtin on an Array, without a block, that keeps none of its arguments
     (include?, count) or only their elements (`+`, zip, concat), or answers
     some of its receiver's (`-`): no row of those answers a value it was
     handed. One that keeps none compares the argument itself with each
     element (`e == x`, `x === e`): only where those elements are scalars
     or Strings (bw_holds_no_array), whose comparison is the builtin's,
     does it keep none; a program's object's `==` may store it) */
  if (cl >= 0 && r->g->query && nt_ref(nt, cl, "receiver") >= 0 && bw_builtin_call(c, cl)) {
    TyKind at = infer_type(c, n);
    int argc, hb;
    TyKind rt = bw_call_rt(c, cl, &argc, &hb);
    const char *cn = nt_str(nt, cl, "name");
    if (!ty_is_array(at) || !bw_holds_no_array(ty_array_elem(at)) || !ty_is_array(rt) || hb || !cn) return 0;
    const BuiltinOp *op = bop_find(bop_family_of(rt), cn, argc, 0);
    if (!op || op->result == TY_UNKNOWN || bop_native_result(op, rt) == TY_ENUMERATOR) return 0;
    int sh = bop_share(bop_family_of(rt), cn);
    if (sh == BSH_PURE) return bw_holds_no_array(ty_array_elem(rt));
    return sh == BSH_SUB || sh == BSH_MERGE;
  }
  /* an argument of `puts` or `print` (nil), or of `p` (the argument) */
  if (cl >= 0) {
    const char *cn = nt_str(nt, cl, "name");
    if (!cn || nt_ref(nt, cl, "receiver") >= 0 || nt_ref(nt, cl, "block") >= 0 || !bw_builtin_call(c, cl)) return 0;
    if (is_text_print(cn)) return 1;
    if (is_inspect_print(cn)) return bw_value_safe(r, cl);
    return 0;
  }
  /* the receiver of a builtin: one whose value is the receiver (`<<`, each)
     hands it on; one whose value holds no Array (a count, an element of a
     typed Array, a truth, a String) does not. Neither may hand it to its
     block (tap, then, instance_eval) */
  if (ek == NK_CallNode && nt_ref(nt, e, "receiver") == n) {
    if (!bw_builtin_call(c, e) || bw_block_sees_recv(c, e)) return 0;
    int argc, hb;
    TyKind rt = bw_call_rt(c, e, &argc, &hb);
    /* (a query's slot stays typed: an element that holds no Array is no
       holder of its Array, boxed or not) */
    int scalar_elems = r->g->query && ty_is_array(rt) && bw_holds_no_array(ty_array_elem(rt));
    if (!scalar_elems && !bw_block_elems_safe(r, e)) return 0;
    if (bop_answers_recv(rt, nt_str(nt, e, "name"), argc, hb)) return bw_value_safe(r, e);
    /* (a query's receiver whose elements hold no Array: what its elements
       make holds none of its Array, whatever the call's own type, which
       may still be the general one from before the re-narrow -- `sum` on
       the general Array is boxed -- or a copy of it, a new Array) */
    if (scalar_elems && bw_answers_of_elems(rt, nt_str(nt, e, "name"), argc, hb)) return 1;
    if (!bw_holds_no_array(infer_type(c, e))) return 0;
    if (r->g->query) return 1;
    /* a count, a truth, a String it makes; an element is read as the
       general Array's (boxed) once the slot is one, and goes on */
    return bop_share(bop_family_of(rt), nt_str(nt, e, "name")) == BSH_PURE || bw_elem_safe(r, e, 0);
  }
  return 0;
}

static int bw_act_name_add(ANameHash *h, unsigned char **kind, int *cap, const char *nm, unsigned char k) {
  if (!nm || !k) return 0;
  int ix = anh_find(h, nm);
  if (ix < 0) {
    anh_add(h, nm);
    ix = h->n - 1;
    SP_VEC_ENSURE(*kind, *cap, ix + 1, 64);
    (*kind)[ix] = k;
    return 1;
  }
  if (k > (*kind)[ix]) { (*kind)[ix] = k; return 1; }
  return 0;
}

static int bw_is_plain_nonarray_lit(NodeKind k) {
  return k == NK_IntegerNode || k == NK_FloatNode || k == NK_StringNode || k == NK_SymbolNode ||
         k == NK_TrueNode || k == NK_FalseNode || k == NK_NilNode || k == NK_RegularExpressionNode;
}

/* Builds widen_bound_from_general_slots' graph from the types as they
   stand: the slots, the ones that may move (in) and the bindings. query:
   for bw_sites_held_typed, which follows where a typed Array goes rather
   than which slots the general Array may take (bw_dst) */
static void bw_graph_build(Compiler *c, BwGraph *g, int query) {
  const NodeTable *nt = c->nt;
  memset(g, 0, sizeof *g);
  g->c = c;
  g->query = query;
  g->esc = sp_xcalloc((size_t)nt->count + 1, 1);
  g->modeled = sp_xcalloc((size_t)nt->count + 1, 1);
  g->loff = sp_xmalloc(sizeof *g->loff * (size_t)(c->nscopes + 1));
  g->ioff = sp_xmalloc(sizeof *g->ioff * (size_t)(c->nclasses + 1));
  g->loff[0] = 0;
  for (int i = 0; i < c->nscopes; i++) g->loff[i + 1] = g->loff[i] + c->scopes[i].nlocals;
  g->ioff[0] = 0;
  for (int i = 0; i < c->nclasses; i++) g->ioff[i + 1] = g->ioff[i] + c->classes[i].nivars;
  g->nl = g->loff[c->nscopes];
  int ni = g->ioff[c->nclasses], ng = 0;
  g->gid = sp_xmalloc(sizeof *g->gid * (size_t)(ni + 1));
  {
    /* one group per name (one per unnamed ivar) */
    ANameIndex all = { 0 };
    for (int i = 0; i < c->nclasses; i++)
      for (int k = 0; k < c->classes[i].nivars; k++) {
        const char *nm = c->classes[i].ivars[k];
        if (nm) ani_add(&all, nm, g->ioff[i] + k);
        else g->gid[g->ioff[i] + k] = ng++;
      }
    ani_sort(&all);
    for (int q = 0; q < all.n; q++) {
      if (q == 0 || !sp_streq(all.e[q].name, all.e[q - 1].name)) ani_add(&g->ivix, all.e[q].name, ng++);
      g->gid[all.e[q].v] = ng - 1;
    }
    ani_free(&all);
  }
  g->n = g->nl + ng;
  g->in = sp_xmalloc((size_t)g->n + 1);
  g->gpoly = sp_xmalloc((size_t)ng + 1);
  for (int i = 0; i < c->nscopes; i++)
    for (int k = 0; k < c->scopes[i].nlocals; k++) {
      const LocalVar *lv = &c->scopes[i].locals[k];
      g->in[g->loff[i] + k] = widens_to_general(lv->type) && (query || !lv->rbs_seeded);
    }
  /* an ivar's name moves where every class's ivar of it may (not a
     Struct's member, which `s[0]`, to_a and the synthesized each's yield
     read where no edge sees; a query's may be an RBS-pinned one, as a
     local may be seeded) */
  for (int q = 0; q < ng; q++) { g->in[g->nl + q] = 1; g->gpoly[q] = 1; }
  for (int i = 0; i < c->nclasses; i++)
    for (int k = 0; k < c->classes[i].nivars; k++) {
      ClassInfo *ci = &c->classes[i];
      int id = bw_ivar_id(g, i, k);
      if (!widens_to_general(ci->ivar_types[k]) || ci->is_struct || ci->is_data || (!query && class_ivar_pinned(ci, ci->ivars[k])))
        g->in[id] = 0;
      if (ci->ivar_types[k] != TY_POLY_ARRAY) g->gpoly[id - g->nl] = 0;
    }
  /* a method copy sharing its DefNode with another scope: a read or write
     in it names one copy's local only, so none of the copies' locals moves */
  {
    int *own = sp_xmalloc(sizeof *own * (size_t)(c->node_cap + 1));
    for (int i = 0; i < c->nscopes; i++) { int d = c->scopes[i].def_node; if (d >= 0 && d < c->node_cap) own[d] = -1; }
    for (int i = 0; i < c->nscopes; i++) {
      int d = c->scopes[i].def_node;
      if (d < 0 || d >= c->node_cap) continue;
      if (own[d] == -1) own[d] = i;
      else if (own[d] != i) {
        for (int k = 0; k < c->scopes[i].nlocals; k++) g->in[g->loff[i] + k] = 0;
        for (int k = 0; k < c->scopes[own[d]].nlocals; k++) g->in[g->loff[own[d]] + k] = 0;
      }
    }
    free(own);
  }

  /* Pre-classify each scope's parameter activity for bw_bind_params:
     0: all parameters have dst == -2 (bw_bind_params is a no-op)
     1: only dst == -3 parameters (boxed/escaped: plain atomic literals are no-ops)
     2: at least one dst >= 0 or dst == -1 parameter (typed-array slot)
     Any call whose name cannot reach an active scope skips cplan_entries. */
  unsigned char *sc_act = sp_xcalloc((size_t)c->nscopes + 1, 1);
  ANameHash act_names = { 0 };
  unsigned char *act_kind = NULL, mm_act = 0;
  int act_cap = 0;
  for (int s = 0; s < c->nscopes; s++) {
    Scope *m = &c->scopes[s];
    unsigned char k = 0;
    for (int pi = 0; pi < m->nparams && k < 2; pi++) {
      LocalVar *p = m->pnames[pi] ? scope_local(m, m->pnames[pi]) : NULL;
      if (!p) continue;
      int dst = bw_dst(g, p->type, p->rbs_seeded, bw_local_id(g, p));
      if (dst == -2) continue;
      if (dst == -3 && pi == 0 && g->query && bw_enum_copy_of(c, s)) continue;
      unsigned char pk = dst == -3 ? 1 : 2;
      if (pk > k) k = pk;
    }
    sc_act[s] = k;
    if (!k) continue;
    bw_act_name_add(&act_names, &act_kind, &act_cap, m->name, k);
    bw_act_name_add(&act_names, &act_kind, &act_cap, comp_scope_user_name(m), k);
  }
  for (int i = 0; i < c->nver_entries; i++) {
    const struct VerEntry *e = &c->ver_entries[i];
    if (e->scope >= 0 && e->scope < c->nscopes && sc_act[e->scope] && e->name)
      bw_act_name_add(&act_names, &act_kind, &act_cap, e->name, sc_act[e->scope]);
  }
  static const char *const cmp_ops[] = { "==", "<", "<=", ">", ">=", "between?", "clamp", NULL };
  static const char *const eq_ops[] = { "!=", "===", NULL };
  for (int more = 1; more && act_names.n > 0; ) {
    more = 0;
    int ix;
    if ((ix = anh_find(&act_names, "initialize")) >= 0)
      more |= bw_act_name_add(&act_names, &act_kind, &act_cap, "new", act_kind[ix]);
    if ((ix = anh_find(&act_names, "to_s")) >= 0)
      more |= bw_act_name_add(&act_names, &act_kind, &act_cap, "message", act_kind[ix]);
    if ((ix = anh_find(&act_names, "<=>")) >= 0) {
      unsigned char k = act_kind[ix];
      for (int oi = 0; cmp_ops[oi]; oi++)
        more |= bw_act_name_add(&act_names, &act_kind, &act_cap, cmp_ops[oi], k);
    }
    if ((ix = anh_find(&act_names, "==")) >= 0) {
      unsigned char k = act_kind[ix];
      for (int oi = 0; eq_ops[oi]; oi++)
        more |= bw_act_name_add(&act_names, &act_kind, &act_cap, eq_ops[oi], k);
    }
    for (int ci = 0; ci < c->nclasses; ci++) {
      const ClassInfo *cl = &c->classes[ci];
      for (int ai = 0; ai < cl->naliases; ai++) {
        const char *anm = cl->alias_new[ai], *onm = cl->alias_old[ai];
        int oix = anm && onm ? anh_find(&act_names, onm) : -1;
        if (oix >= 0) more |= bw_act_name_add(&act_names, &act_kind, &act_cap, anm, act_kind[oix]);
      }
    }
  }
  {
    int mm_ix = anh_find(&act_names, METHOD_MISSING_NAME);
    if (mm_ix >= 0 && act_kind[mm_ix] > mm_act) mm_act = act_kind[mm_ix];
  }

  /* a call's arguments into each method it may enter; where the plan
     cannot list them, every method of the names that hold them */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int an; const int *av = nt_call_args(nt, id, &an);
    if (!av || an == 0) continue;
    unsigned char ck = mm_act;
    if (ck < 2) {
      if (c->ver_pin_bits && id < c->ver_pin_bits_cap && (c->ver_pin_bits[id >> 3] & (1u << (id & 7)))) ck = 2;
      else {
        const char *nm = nt_str(nt, id, "name"), *on = nt_str(nt, id, "orig_name");
        if ((nm && is_send_family(nm)) || (on && is_send_family(on))) ck = 2;
        else {
          int ix;
          if (nm && (ix = anh_find(&act_names, nm)) >= 0 && act_kind[ix] > ck) ck = act_kind[ix];
          if (on && (ix = anh_find(&act_names, on)) >= 0 && act_kind[ix] > ck) ck = act_kind[ix];
        }
      }
    }
    if (!ck) continue;
    if (ck == 1) {
      int all_lit = 1;
      for (int a = 0; a < an && all_lit; a++) all_lit = bw_is_plain_nonarray_lit(nt_kind(nt, av[a]));
      if (all_lit) continue;
    }
    int ent[CPT_MAX];
    int ne = cplan_entries(c, id, ent, CPT_MAX);
    if (ne != CPT_UNKNOWN) {
      for (int q = 0; q < ne; q++)
        if (ent[q] >= 0 && ent[q] < c->nscopes && sc_act[ent[q]]) bw_bind_params(g, ent[q], av, an);
      continue;
    }
    const char *bn[2];
    int nb = cplan_entries_bound_names(c, id, bn);
    for (int q = 0; q < nb; q++)
      for (int oi = an_scopes_named_first(c, bn[q]); oi >= 0; oi = an_scopes_named_next(c, bn[q], oi))
        if (sc_act[oi]) bw_bind_params(g, oi, av, an);
  }
  free(sc_act);
  free(act_kind);
  anh_free(&act_names);
  /* an ivar's write, direct, by an attribute writer's name on any receiver,
     or by instance_variable_set's literal name, into the name's slot; a
     name computed at run time may be any ivar's */
  NT_FOREACH_KIND(nt, NK_InstanceVariableWriteNode, wn) {
    if (wn >= c->node_cap) break;
    int val = nt_ref(nt, wn, "value");
    if (comp_scope_of(c, wn)->is_cmethod) bw_bind(g, -1, val);   /* a class's own ivar (or another's, instance_eval) */
    bw_bind(g, bw_ivar_dst(g, bw_ivar_name_id(g, nt_str(nt, wn, "name"))), val);
  }
  NT_FOREACH_KIND(nt, NK_CallNode, wn) {
    if (wn >= c->node_cap) break;
    const char *nm = nt_str(nt, wn, "name");
    int an; const int *av = nt_call_args(nt, wn, &an);
    if (!nm || !av) continue;
    if (is_ivar_set_name(nm)) {
      const char *lit = an >= 1 ? an_literal_name(nt, av[0]) : NULL;
      if (!lit || an != 2) { g->ivset_any = 1; continue; }
      bw_bind(g, bw_ivar_dst(g, bw_ivar_name_id(g, lit)), av[1]);
      continue;
    }
    const char *base = NULL;
    const char *ivb = NULL;
    if (an != 1 || is_aref_name(nm) || !name_is_plain_setter(nm) || !(base = setter_base(nm))) continue;
    ivb = ivar_name_of(base);
    int dst = bw_ivar_dst(g, bw_ivar_name_id(g, ivb));
    if (dst == -2) continue;
    /* a call the plan binds to one method of the program's: its parameter
       takes the argument (cplan_entries above), and the ivar writes in its
       body bind it on; any other, an attribute writer among them (no
       method scope), may write @name */
    CallPlan wp = cplan_user_fresh(c, wn);
    if (wp.mi >= 0 && wp.dispatch == CP_DIRECT && !wp.by_name) continue;
    bw_bind(g, dst, av[0]);
  }
  NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, wn) {
    const char *n = nt_str(nt, wn, "name");
    Scope *sc = n ? comp_scope_of(c, wn) : NULL;
    LocalVar *lv = sc ? scope_local(sc, n) : NULL;
    if (lv) bw_bind(g, bw_dst(g, lv->type, lv->rbs_seeded, bw_local_id(g, lv)), nt_ref(nt, wn, "value"));
  }
}

/* The deny scan (widen_bound_from_general_slots): takes out of in each
   slot a read or a write of which the graph does not follow. Then answers
   probe_ok[q], for each of the np nodes probe, whether the node's value
   goes only where bw_value_safe allows. */
static void bw_graph_deny(BwGraph *g, const int *probe, int np, char *probe_ok) {
  Compiler *c = g->c;
  const NodeTable *nt = c->nt;
  /* Deny by default. A slot moves only where every read of it goes where
     its being general cannot copy it away from a typed holder
     (bw_value_safe), every write into it is one the graph follows, and, for
     a parameter, every caller is a call the graph follows (not a super, a
     send by name, a Method object's). Whatever this does not name keeps
     the slot's type, as on master. */
  {
    /* any: a call may reach any method by a name no node shows (a block
       argument that may hold a Symbol, a missing-method handler); evals: a
       frame or code is read where no node shows, so nothing moves */
    int any = elab_names_method(c, METHOD_MISSING_NAME), evals = 0;
    /* an ivar reflection a send or a Method object may call */
    if (c->names_by_value) g->ivset_any = 1;
    for (int pass = 0; pass < 2 && !g->ivset_any; pass++) {
      int n = 0;
      const int *v = nt_nodes_of_kind(nt, pass ? NK_StringNode : NK_SymbolNode, &n);
      for (int i = 0; i < n && !g->ivset_any; i++) {
        const char *s = nt_str(nt, v[i], pass ? "content" : "value");
        if (s && is_ivar_reflection_name(s)) g->ivset_any = 1;
      }
    }
    for (int id = 0; id < nt->count && id < c->node_cap; id++) {
      NodeKind k = nt_kind(nt, id);
      if (k == NK_SuperNode || k == NK_ForwardingSuperNode) {
        /* a bare super hands on its method's own parameters, which no read
           shows: that method keeps them (the method a block's super
           resolves as included, comp_super_site) */
        if (k == NK_ForwardingSuperNode) {
          Scope *ss = comp_scope_of(c, id);
          if (!ss) any = 1;
          else {
            bw_drop_params(g, ss->idx);
            const Scope *sm = comp_super_site(c, ss);
            if (sm) bw_drop_params(g, sm->idx);
          }
        }
        /* a super's arguments, a bare one's too, reach the methods it enters unseen */
        int ent[CPT_MAX];
        int ne = cplan_entries(c, id, ent, CPT_MAX);
        if (ne != CPT_UNKNOWN) {
          for (int q = 0; q < ne; q++) if (ent[q] >= 0 && ent[q] < c->nscopes) bw_drop_params(g, ent[q]);
          continue;
        }
        const char *bn[2];
        int nb = cplan_entries_bound_names(c, id, bn);
        for (int oi = 0; oi < c->nscopes; oi++)
          for (int q = 0; q < nb; q++)
            if (bn[q] && c->scopes[oi].name && sp_streq(c->scopes[oi].name, bn[q])) bw_drop_params(g, oi);
        if (nb <= 0) any = 1;
        continue;
      }
      if (k == NK_CallNode) {
        const char *cn = nt_str(nt, id, "name");
        if (!cn) continue;
        if ((is_ivar_access(cn) && !is_ivar_set_name(cn)) || is_ivar_remove_name(cn)) {
          /* an ivar read by its name keeps its type; any ivar, for a name
             computed at run time */
          int an; const int *av = nt_call_args(nt, id, &an);
          const char *ivn = av && an == 1 ? an_literal_name(nt, av[0]) : NULL;
          if (!ivn) g->ivset_any = 1;
          else { int gi = bw_ivar_name_id(g, ivn); if (gi >= 0) g->in[gi] = 0; }
          continue;
        }
        if (is_local_reflection(cn) || (is_code_eval_name(cn) && nt_ref(nt, id, "arguments") >= 0)) evals = 1;
        continue;
      }
      if (k == NK_BlockArgumentNode) {
        /* `&x` may hold a Symbol, which calls a method of any name; a
           block parameter or a Symbol literal (spelled: the record sees
           it) do not */
        int ex = nt_ref(nt, id, "expression");
        if (ex < 0 || nt_kind(nt, ex) == NK_SymbolNode) continue;
        if (nt_kind(nt, ex) == NK_LocalVariableReadNode && bw_reads_block_param(c, ex)) continue;
        any = 1;
      }
    }
    /* a method a call the program does not show may enter keeps its parameters */
    for (int mi = 0; mi < c->nscopes; mi++) {
      if (!bw_has_param_in(g, mi)) continue;
      const char *mn = c->scopes[mi].name;
      if (any || bw_entered_unseen(&c->scopes[mi]) || bw_name_reached_unseen(c, mn)) bw_drop_params(g, mi);
    }
    /* an attribute reader or writer such a call may enter: its ivar keeps its type */
    for (int ci = 0; ci < c->nclasses; ci++)
      for (int k = 0; k < c->classes[ci].nivars; k++) {
        int id = bw_ivar_id(g, ci, k);
        if (!g->in[id]) continue;
        const char *iv = c->classes[ci].ivars[k];
        int hit = any || g->ivset_any || evals || !iv || iv[0] != '@';
        if (!hit) {
          char wn[300];
          snprintf(wn, sizeof wn, "%s=", iv + 1);
          hit = bw_name_reached_unseen(c, iv + 1) || bw_name_reached_unseen(c, wn);
        }
        if (hit) g->in[id] = 0;
      }
    if (evals) memset(g->in, 0, (size_t)g->nl);
    BwReads rd = {
      .g = g, .parent = comp_parent_map(c), .modeled = g->modeled,
      .ret = sp_xcalloc((size_t)c->nscopes + 1, 1), .any = any, .lcyc = INT_MAX
    };
    for (int id = 0; id < nt->count && id < c->node_cap; id++) {
      NodeKind k = nt_kind(nt, id);
      if (k == NK_LocalVariableReadNode) {
        int lid = bw_local_node_id(g, id);
        if (lid == -2) bw_drop_locals_named(g, nt_str(nt, id, "name"));
        else if (lid >= 0 && g->in[lid] && !bw_value_safe(&rd, id)) g->in[lid] = 0;
        continue;
      }
      /* a write the graph follows: its value is the slot's Array too
         (not one that holds no Array: `@resid = nil`) */
      if (k == NK_LocalVariableWriteNode) {
        int lid = bw_local_node_id(g, id);
        if (lid == -2) bw_drop_locals_named(g, nt_str(nt, id, "name"));
        else if (lid >= 0 && g->in[lid] && !bw_value_holds_no_array(c, nt_ref(nt, id, "value")) && !bw_value_safe(&rd, id)) g->in[lid] = 0;
        continue;
      }
      if (k == NK_InstanceVariableWriteNode) {
        int gi = bw_ivar_name_id(g, nt_str(nt, id, "name"));
        if (gi >= 0 && g->in[gi] && !bw_value_holds_no_array(c, nt_ref(nt, id, "value")) && !bw_value_safe(&rd, id)) g->in[gi] = 0;
        continue;
      }
      if (k == NK_CallNode) {
        const char *cn = nt_str(nt, id, "name");
        int an; const int *av = nt_call_args(nt, id, &an);
        const char *base = NULL;
        const char *wiv = NULL;
        if (cn && av && an == 2 && is_ivar_set_name(cn)) wiv = an_literal_name(nt, av[0]);
        else if (cn && av && an == 1 && !is_aref_name(cn) && name_is_plain_setter(cn) && (base = setter_base(cn)) != NULL)
          wiv = ivar_name_of(base);
        int gi = wiv ? bw_ivar_name_id(g, wiv) : -1;
        if (gi >= 0 && g->in[gi] && !bw_value_holds_no_array(c, av[an - 1]) && !bw_value_safe(&rd, id)) g->in[gi] = 0;
        /* (and on, as a call of a reader's name) */
      }
      /* a write the graph does not follow, into a local: a target, an
         `||=`/operator write, a parameter not a method's own required
         positional one (a default, a keyword, a rest, a block's) */
      if (k == NK_LocalVariableTargetNode || k == NK_LocalVariableOrWriteNode || k == NK_LocalVariableAndWriteNode ||
          k == NK_LocalVariableOperatorWriteNode || k == NK_OptionalParameterNode ||
          k == NK_OptionalKeywordParameterNode || k == NK_RequiredKeywordParameterNode ||
          k == NK_RestParameterNode || k == NK_KeywordRestParameterNode || k == NK_BlockParameterNode ||
          (k == NK_RequiredParameterNode && !bw_def_param(&rd, id))) {
        int lid = bw_local_node_id(g, id);
        if (lid == -2) bw_drop_locals_named(g, nt_str(nt, id, "name"));
        else if (lid >= 0) g->in[lid] = 0;
        continue;
      }
      const char *ivw = NULL;
      if (k == NK_InstanceVariableTargetNode || k == NK_InstanceVariableOrWriteNode ||
          k == NK_InstanceVariableAndWriteNode || k == NK_InstanceVariableOperatorWriteNode)
        ivw = nt_str(nt, id, "name");
      if (k == NK_CallOrWriteNode || k == NK_CallAndWriteNode || k == NK_CallOperatorWriteNode || k == NK_CallTargetNode) {
        /* `x.k ||= v`, `x.k += v`, `x.k, y = ...`: no call node, so no plan,
           names the reader `k` and the writer `k=` it runs; every method of
           the writer's name takes its value unseen */
        const char *rn = nt_str(nt, id, "name");
        if (rn) {
          size_t rl = strlen(rn);
          const char *rb = rl > 0 && rn[rl - 1] == '=' ? name_keep(rn, rl - 1) : rn;
          int gi = bw_ivar_name_id(g, ivar_name_of(rb));
          if (gi >= 0) g->in[gi] = 0;
          char *wn = setter_name_of(rb);
          for (int mi = 0; mi < c->nscopes; mi++)
            if (c->scopes[mi].name && sp_streq(c->scopes[mi].name, wn)) bw_drop_params(g, mi);
          free(wn);
        }
        continue;
      }
      if (ivw) {
        int gi = bw_ivar_name_id(g, ivw);
        if (gi >= 0) g->in[gi] = 0;
        continue;
      }
      /* a read of an ivar: directly, or a call of its reader's name on any
         receiver (a bare one, one of no known class) */
      int gi = -1;
      if (k == NK_InstanceVariableReadNode) gi = bw_ivar_name_id(g, nt_str(nt, id, "name"));
      else if (k == NK_CallNode) {
        const char *cn = nt_str(nt, id, "name");
        if (cn) gi = bw_ivar_name_id(g, ivar_name_of(cn));
      }
      if (gi >= 0 && g->in[gi] && !bw_value_safe(&rd, id)) g->in[gi] = 0;
    }
    for (int q = 0; q < np; q++) probe_ok[q] = !g->gave_up && probe[q] >= 0 && bw_value_safe(&rd, probe[q]);
    free(rd.ret);
    free(rd.calls);
    ani_free(&rd.locals);
    ani_free(&rd.params);
    free(rd.yields); free(rd.cwrites); free(rd.supers); free(rd.lroot); free(rd.lmemo); free(rd.mmemo);
  }
  if (g->gave_up) memset(g->in, 0, (size_t)g->n + 1);
}

static void bw_graph_free(BwGraph *g) {
  free(g->in); free(g->e); free(g->loff); free(g->ioff); free(g->modeled); free(g->gid); free(g->gpoly); free(g->esc);
  ani_free(&g->ivix);
  ani_free(&g->lvix);
}

/* The re-narrow's question (an_phase_infer_fixpoint): may each of the ns
   container sites `sites` (nodes) build its Array typed again? ok[k] = 1
   where the binding graph follows every slot that Array may be held in and
   finds none of them general. The slots are the site's bindings and every
   slot bound from or into one of them (an alias joins the kinds of both
   ways); each must be a typed Array slot the deny scan keeps (every read
   and write of it one the graph follows, nothing the program does not
   show reaching it), and the site's value must go only into them
   (bw_value_safe). An Array bound into one of them from outside must be a
   typed one too: the general Array (or a box, a splat's element) would be
   copied into a slot it was not copied into before. Whatever else keeps
   the site general, as before the re-narrow. */
void bw_sites_held_typed(Compiler *c, const int *sites, int ns, char *ok) {
  memset(ok, 0, (size_t)ns);
  if (ns <= 0) return;
  /* the re-narrow changed types the plan's held answers read */
  cplan_targets_drop();
  BwGraph g;
  bw_graph_build(c, &g, 1);
  /* the bindings of each slot, both ways */
  int *head = sp_xmalloc(sizeof(int) * ((size_t)g.n + 1)), *next = sp_xmalloc(sizeof(int) * ((size_t)g.ne * 2 + 1));
  for (int i = 0; i <= g.n; i++) head[i] = -1;
  for (int i = 0; i < g.ne; i++) {
    const BwEdge *e = &g.e[i];
    next[2 * i] = next[2 * i + 1] = -1;
    if (e->kind == BW_SLOT && e->sid >= 0 && e->sid < g.n) { next[2 * i] = head[e->sid]; head[e->sid] = 2 * i; }
    if (e->dst >= 0 && e->dst < g.n) { next[2 * i + 1] = head[e->dst]; head[e->dst] = 2 * i + 1; }
  }
  char **held = sp_xcalloc((size_t)ns + 1, sizeof(char *)), *bad = sp_xcalloc((size_t)ns + 1, 1);
  char *any = sp_xcalloc((size_t)g.n + 1, 1);
  int *work = sp_xmalloc(sizeof(int) * ((size_t)g.n + 1));
  for (int k = 0; k < ns; k++) {
    held[k] = sp_xcalloc((size_t)g.n + 1, 1);
    int nw = 0, nb = 0;
    for (int i = 0; i < g.ne && !bad[k]; i++) {
      const BwEdge *e = &g.e[i];
      if (sites[k] < 0 || e->node != sites[k] || (e->kind != BW_FRESH && e->kind != BW_OTHER)) continue;
      nb++;
      if (e->dst < 0 || !g.in[e->dst]) bad[k] = 1;
      else if (!held[k][e->dst]) { held[k][e->dst] = 1; work[nw++] = e->dst; }
    }
    /* (a site no binding follows is where its value goes unseen) */
    if (!nb) bad[k] = 1;
    while (nw && !bad[k]) {
      int sl = work[--nw];
      for (int h = head[sl]; h >= 0 && !bad[k]; h = next[h]) {
        const BwEdge *e = &g.e[h / 2];
        if (e->kind != BW_SLOT) continue;
        int o = (h & 1) ? e->sid : e->dst;
        if (o < 0 || o >= g.n || !g.in[o]) bad[k] = 1;
        else if (!held[k][o]) { held[k][o] = 1; work[nw++] = o; }
      }
    }
    if (!bad[k])
      for (int i = 0; i < g.n; i++) if (held[k][i]) any[i] = 1;
    if (!bad[k] && sites[k] >= 0 && sites[k] < g.c->nt->count) g.modeled[sites[k]] = 1;
  }
  /* the scan asks only the slots that hold one */
  for (int i = 0; i < g.n; i++) if (!any[i]) g.in[i] = 0;
  char *vok = sp_xcalloc((size_t)ns + 1, 1);
  bw_graph_deny(&g, sites, ns, vok);
  for (int k = 0; k < ns; k++) {
    if (bad[k] || !vok[k]) continue;
    /* every slot holds the site's own kind of Array, and so does every
       Array bound into one: two kinds would be two Arrays, one a copy of
       the other (`@other = @buf` in a subclass, `@other << "str"` leaving
       `@other` the String Array beside the Float Array `@buf`) */
    TyKind st = infer_type(c, sites[k]);
    int fine = widens_to_general(st);
    for (int i = 0; i < g.n && fine; i++) if (held[k][i] && !g.in[i]) fine = 0;
    for (int s = 0; s < c->nscopes && fine; s++)
      for (int i = 0; i < c->scopes[s].nlocals && fine; i++)
        if (held[k][g.loff[s] + i] && c->scopes[s].locals[i].type != st) fine = 0;
    for (int ci = 0; ci < c->nclasses && fine; ci++)
      for (int i = 0; i < c->classes[ci].nivars && fine; i++)
        if (held[k][bw_ivar_id(&g, ci, i)] && c->classes[ci].ivar_types[i] != st) fine = 0;
    for (int i = 0; i < g.ne && fine; i++) {
      const BwEdge *e = &g.e[i];
      if (e->dst < 0 || !held[k][e->dst]) continue;
      if (e->kind == BW_GEN) fine = 0;
      else if (e->kind == BW_OTHER || e->kind == BW_FRESH) {
        /* (an empty `[]` that infers no kind, a BW_OTHER, is a new Array,
           not another one bound in: it is built as the slot's kind,
           `@fit_r = []` beside `ctx.fit_r = @pr_buf`) */
        TyKind et = e->node >= 0 ? infer_type(c, e->node) : TY_UNKNOWN;
        fine = et == st || (et == TY_UNKNOWN && is_empty_array_literal(c->nt, e->node, c->nt->count));
      }
      else if (e->kind == BW_SLOT) fine = e->sid >= 0 && held[k][e->sid];
    }
    ok[k] = (char)fine;
  }
  for (int k = 0; k < ns; k++) free(held[k]);
  free(held); free(bad); free(any); free(work); free(vok); free(head); free(next);
  bw_graph_free(&g);
}

/* A slot bound from an ivar the passes above widened after the fixpoint
   still holds the typed Array it was bound as: the binding ran while the
   ivar was one. The ivar's general Array is then copy-converted into it, so
   a push through it lands on a copy, or a typed view meets the String an
   alias pushed (`@other = use && @buf; @other << "str"`, then
   `@buf.each_with_index`: Enumerable's per-site copy took `__self` as
   Array[Float]). The bindings followed -- a parameter from its argument, an
   ivar from its write (`@a = @buf`, `ctx.a = @buf`), a local from its
   write -- make a graph of the slots, and a slot takes the general Array
   where every Array bound into it is the general Array, another slot that
   takes it, or one built at the binding (which is then built general,
   widen_arg_array), and one of them is the general Array somewhere up the
   chain. A slot that another typed Array is bound into as well (a caller's
   local, another writer's ivar, a method's value) keeps its type, as on
   master, and so does every slot it is bound from or into: a slot made
   general would otherwise be copied into a typed one, or a typed one into
   it, away from whoever else holds it. A call binds its arguments into
   each method it may enter (cplan_entries).
   It denies by default: a slot moves only where every read of it is a
   binding the graph follows or a place bw_value_safe names, every write
   into it is one the graph follows, and nothing the program does not show
   may reach it: a super, a call by a name the record says may run unseen
   (bw_name_reached_unseen: a send, a Method object, an alias), the
   runtime's own calls (bw_implicit_name), instance_variable_get/set by a
   computed name, binding or eval. A parameter other than a method's own
   required positional one, a Struct's member and every slot of a method
   copy whose nodes another copy shares (a module's method in each
   includer: a node names one copy's locals) keep their types. The types
   are only read until the slots are decided, so one walk of the program
   does. Returns 1 on a change. */
int widen_bound_from_general_slots(Compiler *c) {
  const NodeTable *nt = c->nt;
  /* the late widenings above changed types the plan's held answers read */
  cplan_targets_drop();
  int has_cand = 0;
  for (int i = 0; !has_cand && i < c->nscopes; i++)
    for (int k = 0; k < c->scopes[i].nlocals; k++) {
      const LocalVar *lv = &c->scopes[i].locals[k];
      if (widens_to_general(lv->type) && !lv->rbs_seeded) { has_cand = 1; break; }
    }
  for (int i = 0; !has_cand && i < c->nclasses; i++) {
    ClassInfo *ci = &c->classes[i];
    if (ci->is_struct || ci->is_data) continue;
    for (int k = 0; k < ci->nivars; k++)
      if (widens_to_general(ci->ivar_types[k]) && !class_ivar_pinned(ci, ci->ivars[k])) { has_cand = 1; break; }
  }
  if (!has_cand) return 0;
  BwGraph g;
  bw_graph_build(c, &g, 0);

  /* Only a slot the general Array reaches over the bindings may move (the
     decision below keeps no other, and the scan only takes slots away), so
     the scan asks no other */
  {
    char *rch = sp_xmalloc((size_t)g.n + 1);
    bw_gen_reach(&g, rch);
    for (int i = 0; i < g.n; i++) if (!rch[i]) g.in[i] = 0;
    free(rch);
  }

  bw_graph_deny(&g, NULL, 0, NULL);

  /* Decide: drop each slot one of whose sources is not general (another
     typed Array, or a slot dropped), and each slot bound into one that
     keeps its type; then keep only what the general Array reaches, and
     drop again, until nothing moves. Each round drops a slot or ends. */
  char *gen = sp_xmalloc((size_t)g.n + 1);
  /* an Array built at a binding into several slots (a call reaching several
     methods) is built general for all of them or for none */
  char *fbad = sp_xcalloc((size_t)nt->count + 1, 1);
  for (;;) {
    int ch = 1;
    while (ch) {
      ch = 0;
      for (int i = 0; i < g.ne; i++) {
        const BwEdge *e = &g.e[i];
        int dkeep = e->dst >= 0 && g.in[e->dst];
        if (dkeep && (e->kind == BW_OTHER || (e->kind == BW_SLOT && !g.in[e->sid]))) { g.in[e->dst] = 0; ch = 1; }
        else if (!dkeep && e->kind == BW_SLOT && g.in[e->sid]) { g.in[e->sid] = 0; ch = 1; }
        else if (e->kind == BW_FRESH && !dkeep && !fbad[e->node]) { fbad[e->node] = 1; ch = 1; }
        else if (e->kind == BW_FRESH && dkeep && fbad[e->node]) { g.in[e->dst] = 0; ch = 1; }
      }
    }
    bw_gen_reach(&g, gen);
    int dropped = 0;
    for (int i = 0; i < g.n; i++)
      if (g.in[i] && !gen[i]) { g.in[i] = 0; dropped = 1; }
    if (!dropped) break;
  }

  int any = 0;
  for (int o = 0; o < c->nscopes; o++)
    for (int k = 0; k < c->scopes[o].nlocals; k++)
      if (g.in[g.loff[o] + k]) { lv_set_type(&c->scopes[o].locals[k], TY_POLY_ARRAY); any = 1; }
  for (int ci = 0; ci < c->nclasses; ci++)
    for (int k = 0; k < c->classes[ci].nivars; k++)
      if (g.in[bw_ivar_id(&g, ci, k)]) { ivar_set_type(&c->classes[ci], k, TY_POLY_ARRAY); any = 1; }
  for (int i = 0; i < g.ne; i++)
    if (g.e[i].kind == BW_FRESH && g.e[i].dst >= 0 && g.in[g.e[i].dst]) widen_arg_array(c, g.e[i].node);
  /* the call-target answers read the slots' old types (cplan_targets) */
  if (any) cplan_targets_drop();
  free(gen); free(fbad);
  bw_graph_free(&g);
  return any;
}

/* Narrow an @ivar holding a table of int arrays. An ivar
   is harder than a local in one way that matters: its references are
   spread over every method of the class and can escape through a reader,
   a bare return or an argument, and a missed one here is not a lost
   optimization but an sp_PtrArray * meeting sp_RbVal in the emitted C. So
   the vetting is deliberately absolute -- EVERY reference to the ivar,
   anywhere in the program, must be the receiver of an op this pass models,
   from a method of the owning class itself; anything else leaves the slot
   alone. An attr reader/writer is an escape by definition and disqualifies
   the ivar outright.

   Placement matters as much as the vetting: this runs inside
   narrow_object_arrays, after every pass that re-derives an ivar type by
   unifying it with its writes. Earlier, that re-derivation would unify
   TY_INT_ARRAY_ARRAY with the write's TY_POLY_ARRAY -- two array kinds,
   which unify to the plain poly scalar -- and the slot would come out
   WORSE than it went in. */
static int computed_ivar_set_at_or_under(Compiler *c, int ci) {
  for (int k = 0; k < c->nclasses; k++) {
    if (!c->classes[k].computed_ivar_set) continue;
    for (int x = k; x >= 0; x = c->classes[x].parent)
      if (x == ci) return 1;
  }
  return 0;
}

int narrow_int_table_ivars(Compiler *c, int in_round) {
  int narrowed = 0;
  /* Re-assert first. The slot's own write still reads TY_POLY_ARRAY and ~90
     sites derive an ivar type from one, so something re-derives this one on
     nearly every round -- and TY_INT_ARRAY_ARRAY unified with TY_POLY_ARRAY is
     the plain poly SCALAR, strictly worse than either. Guarding every writer
     is not practical; restoring the pinned type on each round keeps it
     stable across fixpoint passes. */
  for (int ci = 0; ci < c->nclasses; ci++) {
    ClassInfo *cl = &c->classes[ci];
    for (int iv = 0; iv < cl->nivars; iv++) {
      if (!cl->ivar_int_table[iv]) continue;
      if (computed_ivar_set_at_or_under(c, ci)) { cl->ivar_int_table[iv] = 0; cl->ivar_oa_type[iv] = TY_UNKNOWN; comp_touch_class(cl->idx); continue; }
      TyKind want = cl->ivar_oa_type[iv] != TY_UNKNOWN ? cl->ivar_oa_type[iv] : TY_INT_ARRAY_ARRAY;
      if (cl->ivar_types[iv] != want) ivar_set_type(cl, iv, want);
    }
  }
  const NodeTable *nt = c->nt;
  /* The ivar reads and writes, in node order, listed once and grouped by name:
     each candidate slot below walked the whole table for them, and then every
     ivar node of every name. And for a read, the first call it is the
     receiver of -- the only one the check below looks at -- which it found by
     walking the whole table again, per read. */
  int *ivl = NULL, nivl = 0, *ivl_next = NULL, *first_call = NULL;
  const int *parent_of = NULL;
  const char **ivl_name = NULL;
  int ivl_buckets = 0, *ivl_head = NULL;
  for (int ci = 0; ci < c->nclasses; ci++) {
    ClassInfo *cl = &c->classes[ci];
    for (int iv = 0; iv < cl->nivars; iv++) {
      /* A table this pass pinned is vetted again on every round: what it
         was pinned on can change. `@banks[0] = a1` pinned @banks while a1,
         through a chain of methods written below their callees, still
         answered the int array an append on a receiver not typed yet makes;
         a1 then settled boxed, and the boxed row was read back as a bare
         sp_IntArray *. narrow_object_arrays' own pin (ivar_oa_type) is
         decided again by that pass. The call after the fixpoint keeps a
         pinned table: a local that only ever held nil has been declared
         boxed by then, and `x = nil; @t[i] = x` would read as a boxed row,
         with no round left to retype what was read out of the table. */
      int pinned = cl->ivar_int_table[iv];
      if (pinned && (!in_round || cl->ivar_oa_type[iv] != TY_UNKNOWN)) continue;
      if (!pinned && cl->ivar_types[iv] != TY_POLY_ARRAY) continue;
      const char *ivn = cl->ivars[iv];
      if (!ivn || !ivn[0]) continue;
      if (class_ivar_pinned(cl, ivn) || computed_ivar_set_at_or_under(c, ci)) continue;         /* an --rbs seed owns it */
      /* this pass makes int tables only; a slot declared `Array[Array[Float]]`
         is narrow_object_arrays' to decide, where the seed is evidence and
         an int row against it is the contradiction reported after the
         fixpoint rather than a table of the other kind (#4484) */
      if (cl->ivar_oa_seed[iv] == SEED_OA_FLT_TABLE || cl->ivar_oa_seed[iv] == SEED_OA_STR_TABLE) continue;
      const char *bare = ivn[0] == '@' ? ivn + 1 : ivn;
      if (comp_is_reader(cl, bare) || comp_is_writer(cl, bare)) continue;
      if (comp_is_sg_reader(cl, bare) || comp_is_sg_writer(cl, bare)) continue;
      if (!ivl) {
        static const NodeKind iv_kinds[5] = {
          NK_InstanceVariableReadNode, NK_InstanceVariableWriteNode,
          NK_InstanceVariableOperatorWriteNode, NK_InstanceVariableOrWriteNode,
          NK_InstanceVariableAndWriteNode
        };
        const int *ka[5];
        int kn[5], kp[5] = { 0 }, total = 0;
        for (int k = 0; k < 5; k++) { ka[k] = nt_nodes_of_kind(nt, iv_kinds[k], &kn[k]); total += kn[k]; }
        ivl = malloc(sizeof(int) * (size_t)(total + 1));
        if (!ivl) return narrowed;
        /* Merge the 5 ascending per-kind arrays in ascending node-id order. */
        while (nivl < total) {
          int best = -1, best_id = INT_MAX;
          for (int k = 0; k < 5; k++)
            if (kp[k] < kn[k] && ka[k][kp[k]] < best_id) { best = k; best_id = ka[k][kp[k]]; }
          ivl[nivl++] = best_id;
          kp[best]++;
        }
        /* name -> its ivar nodes, ascending (chained in reverse, walked forward) */
        ivl_buckets = nivl > 0 ? nivl : 1;
        ivl_head = sp_xmalloc(sizeof(int) * (size_t)ivl_buckets);
        ivl_next = sp_xmalloc(sizeof(int) * (size_t)(nivl + 1));
        ivl_name = sp_xmalloc(sizeof(char *) * (size_t)(nivl + 1));
        first_call = sp_xmalloc(sizeof(int) * (size_t)(nt->count + 1));
        for (int b = 0; b < ivl_buckets; b++) ivl_head[b] = -1;
        for (int li = nivl - 1; li >= 0; li--) {
          const char *nm = nt_str(nt, ivl[li], "name");
          ivl_name[li] = nm;
          unsigned h = sp_strhash(nm ? nm : "");
          int b = (int)(h % (unsigned)ivl_buckets);
          ivl_next[li] = ivl_head[b]; ivl_head[b] = li;
        }
        for (int u = 0; u < nt->count; u++) first_call[u] = -1;
        int ncalls = 0;
        const int *cids = nt_nodes_of_kind(nt, NK_CallNode, &ncalls);
        for (int j = ncalls - 1; j >= 0; j--) {   /* descending: the lowest call wins */
          int u = cids[j];
          int r = nt_ref(nt, u, "receiver");
          if (r >= 0 && r < nt->count) first_call[r] = u;
        }
      }
      int ok = 1, saw_table = 0;
      unsigned hb = sp_strhash(ivn);
      for (int li = ivl_head[hb % (unsigned)ivl_buckets]; li >= 0 && ok; li = ivl_next[li]) {
        if (!ivl_name[li] || !sp_streq(ivl_name[li], ivn)) continue;
        int id = ivl[li];
        const char *ty = nt_type(nt, id);
        NodeKind ty_k = nt_kind(nt, id);
        if (!ty) continue;
        int is_read  = ty_k == NK_InstanceVariableReadNode;
        int is_write = ty_k == NK_InstanceVariableWriteNode;
        int is_owrite = ty_k == NK_InstanceVariableOperatorWriteNode ||
                        ty_k == NK_InstanceVariableOrWriteNode ||
                        ty_k == NK_InstanceVariableAndWriteNode;
        if (!is_read && !is_write && !is_owrite) continue;
        const char *nm = nt_str(nt, id, "name");
        if (!nm || !sp_streq(nm, ivn)) continue;
        Scope *sc = comp_scope_of(c, id);
        if (!sc) { ok = 0; break; }
        if (sc->class_id != ci) {
          /* An unrelated class with an ivar of the same name is a different
             slot -- ignore it. A subclass (or a module transplanted in) reads
             THIS slot from code this pass does not vet, so that disqualifies;
             so does an ancestor, whose methods the class inherits and runs on
             its own copy of the slot (a subclass rewriting an ancestor's Float
             table as an Integer one was pinned while the ancestor stayed boxed:
             the two layouts disagreed). */
          int related = 0;
          for (int k = sc->class_id; k >= 0; k = c->classes[k].parent)
            if (k == ci) { related = 1; break; }
          for (int k = c->classes[ci].parent; k >= 0 && !related; k = c->classes[k].parent)
            if (k == sc->class_id) related = 1;
          if (!related) continue;
          ok = 0; break;
        }
        if (is_owrite) { ok = 0; break; }   /* `@t ||= ...`: unmodeled */
        if (is_write) {
          int v = nt_ref(nt, id, "value");
          const char *vty = v >= 0 ? nt_type(nt, v) : NULL;
          NodeKind vk = nt_kind(nt, v);
          if (!vty) { ok = 0; break; }
          if (vk == NK_NilNode) continue;                  /* neutral */
          if (vk == NK_ArrayNode) {
            int en = 0; const int *el = nt_arr(nt, v, "elements", &en);
            if (en == 0) continue;                                 /* `@t = []` */
            for (int e = 0; e < en && ok; e++)
              if (infer_type(c, el[e]) != TY_INT_ARRAY) ok = 0;
            if (ok) saw_table = 1;
            continue;
          }
          /* `@t = Array.new(n) { <int array> }` */
          if (vk != NK_CallNode) { ok = 0; break; }
          const char *cn = nt_str(nt, v, "name");
          int crecv = nt_ref(nt, v, "receiver");
          int gb = nt_ref(nt, v, "block");
          if (!cn || !sp_streq(cn, "new") || crecv < 0 || gb < 0 ||
              nt_kind(nt, crecv) != NK_ConstantReadNode ||
              !nt_name_is(nt, crecv, SYM_ARRAY)) { ok = 0; break; }
          int gbody = nt_ref(nt, gb, "body");
          int gn = 0; const int *gs = gbody >= 0 ? nt_arr(nt, gbody, "body", &gn) : NULL;
          if (!gs || gn <= 0 || infer_type(c, gs[gn - 1]) != TY_INT_ARRAY) { ok = 0; break; }
          saw_table = 1;
          continue;
        }
        /* a read: it must BE the receiver of a modeled op, nothing else */
        int used = 0;
        for (int u = first_call[id]; u >= 0; u = -1) {
          const char *un = nt_str(nt, u, "name");
          int ua = nt_ref(nt, u, "arguments"); int uan = 0;
          if (ua >= 0) nt_arr(nt, ua, "arguments", &uan);
          /* sort/min/max need the boxed comparator, which this element kind
             has no arm for, and the removals and the searches are typed
             only for an object array, and the rows unshift and insert
             store are not checked below: leave those tables alone */
          if (un && (sp_streq(un, "sort") || sp_streq(un, "sort!") ||
                     sp_streq(un, "min") || sp_streq(un, "max") ||
                     sp_streq(un, "pop") || sp_streq(un, "shift") ||
                     sp_streq(un, "clear") || sp_streq(un, "delete_at") ||
                     sp_streq(un, "concat") || is_prepend_alias(un) || is_insert_name(un) ||
                     oa_search_name(un))) { used = 0; break; }
          if (!oa_recv_op_ok(un, uan, nt_ref(nt, u, "block") >= 0) ||
              elab_reopen_answers(c, "Array", un)) { used = 0; break; }
          /* what a store puts in the table is a row: a boxed value or another
             kind would be taken as a bare sp_IntArray *. A value not typed
             yet waits for a later round, since a pinned table is not vetted
             again; an empty `[]` is typed by the table it lands in. */
          if (un && (sp_streq(un, "[]=") || sp_streq(un, "push") || sp_streq(un, "<<") ||
                     sp_streq(un, "append"))) {
            const int *uav = nt_arr(nt, ua, "arguments", &uan);
            /* `@t[a..b] = v` splices v's elements in: what it stores is no row */
            int rows_ok = !sp_streq(un, "[]=") || !an_range_index(c, uav[0]);
            for (int a = sp_streq(un, "[]=") ? 1 : 0; a < uan && rows_ok; a++) {
              TyKind at = infer_type(c, uav[a]);
              if (at == TY_UNKNOWN && is_empty_array_literal(nt, uav[a], c->node_cap)) continue;
              if (at != TY_INT_ARRAY && at != TY_NIL) rows_ok = 0;
            }
            if (!rows_ok) break;
            /* an append answers the table: dropped, or it is another
               reference to it that this scan does not follow */
            if (!sp_streq(un, "[]=")) {
              if (!parent_of) parent_of = comp_parent_map(c);
              if (!an_value_dropped(c, parent_of, u)) break;
            }
          }
          used = 1; break;
        }
        if (!used) { ok = 0; break; }
      }
      if (ok && saw_table) {
        ivar_set_type(cl, iv, TY_INT_ARRAY_ARRAY);
        { cl->ivar_int_table[iv] = 1; comp_touch_class(cl->idx); }
        if (!pinned) narrowed = 1;
      }
      else if (pinned) {
        /* back on the poly array its write reads, for the evidence of the
           rounds to come */
        ivar_set_type(cl, iv, TY_POLY_ARRAY);
        { cl->ivar_int_table[iv] = 0; comp_touch_class(cl->idx); }
        narrowed = 1;
      }
    }
  }
  free(ivl); free(ivl_head); free(ivl_next); free(ivl_name); free(first_call);
  return narrowed;
}

/* Does every write of local `nm` in scope s other than a plain `=` leave it
   holding the element type `elem` the plain writes narrow it to? `b ||= v`
   and `b &&= v` store v, an op-assign stores what its operator answers, and
   a multiple-assignment target an element this pass does not see. */
static int lvw_matches_local(Compiler *c, int id, int s, const LocalVar *lv, int by_name) {
  const char *wn = nt_str(c->nt, id, "name");
  if (!wn || !sp_streq(wn, lv->name)) return 0;
  if (!by_name) return c->nscope[id] == s;
  Scope *wsc = comp_scope_of(c, id);
  return wsc && scope_local(wsc, wn) == lv;
}

static int lvw_any_for_local(Compiler *c, int s, const LocalVar *lv) {
  const Scope *sc = &c->scopes[s];
  int by_name = lv->is_cell || sc->env_host > 0 || sc->has_env_child;
  if (!by_name) return comp_lvw_any_sc(c, s, lv->name);
  for (int id = comp_lvw_first(c, lv->name); id >= 0; id = comp_lvw_next(c, id))
    if (lvw_matches_local(c, id, s, lv, 1)) return 1;
  return 0;
}

static int narrowed_local_other_writes_fit(Compiler *c, int s, const LocalVar *lv, int by_name, TyKind elem) {
  const NodeTable *nt = c->nt;
  for (int id = by_name ? comp_lvw_first(c, lv->name) : comp_lvw_first_sc(c, s, lv->name);
       id >= 0;
       id = by_name ? comp_lvw_next(c, id) : comp_lvw_next_sc(c, id)) {
    NodeKind k = nt_kind(nt, id);
    if (k == NK_LocalVariableWriteNode || !lvw_matches_local(c, id, s, lv, by_name)) continue;
    if (k == NK_LocalVariableTargetNode) return 0;
    TyKind vt = infer_type(c, nt_ref(nt, id, "value"));
    if (k == NK_LocalVariableOperatorWriteNode) {
      const char *op = nt_str(nt, id, "binary_operator");
      int fits = elem == TY_FLOAT ? (ty_is_int_or_float(vt))
               : elem == TY_INT ? vt == TY_INT
               : elem == TY_STRING ? vt == TY_STRING && op && sp_streq(op, "+")
               : 0;
      if (!fits) return 0;
    }
    else if (vt != elem && vt != TY_NIL) return 0;
  }
  return 1;
}

/* The parameter of a walk over a narrowed object array -- `xs.each { |x| }`,
   reverse_each, each_entry, each_with_index's first, map, collect, the
   filters, a reduce's or an inject's second, and a zip's first or second
   where that side is such an array -- binds an element, as
   `x = xs[i]` does in
   narrow_locals_from_arrays: it takes the element class, so its reads
   unbox. A block parameter is a local of the enclosing scope, so every
   block or lambda that binds it must be such a walk of the same class, and
   nothing else may write it.

   An each-family walk over a table of Integer, Float or String rows binds a row the
   same way. Typed by the walk's binding alone, the parameter first saw the
   table boxed (a parameter's table narrows a round later) and kept that,
   and only the re-narrow after the fixpoint retyped it: the rewrites of
   the rounds had already passed it by, and `row.each(&h)` stayed in a form
   no emitter takes for a typed row. */
static int walk_row_kind(TyKind t) { return ty_is_prim_array(t); }
static void nwbp_mark_block_bad(Compiler *c, int blk, Scope *bs, int s,
                                const int *off, const char *cand_lv, char *bad) {
  for (int pi = 0; ; pi++) {
    const char *nm = block_param_name(c, blk, pi);
    if (!nm) break;
    LocalVar *lv = scope_local(bs, nm);
    if (!lv || lv->owner != bs->idx) continue;
    int gi = off[s] + (int)(lv - bs->locals);
    if (gi >= off[s] && gi < off[s + 1] && cand_lv[gi]) bad[gi] = 1;
  }
}
static void nwbp_visit_block(Compiler *c, int id, int blk, Scope *bs, int s,
                             const int *off, const char *cand_lv, TyKind *elem, char *bad,
                             char *has_elem_sc, int *any_elem) {
  const NodeTable *nt = c->nt;
  int gis[8];
  int np = 0, any_live = 0;
  for (; ; np++) {
    const char *nm = block_param_name(c, blk, np);
    if (!nm) break;
    LocalVar *lv = scope_local(bs, nm);
    int gi = -1;
    if (lv && lv->owner == bs->idx) {
      int t = off[s] + (int)(lv - bs->locals);
      if (t >= off[s] && t < off[s + 1] && cand_lv[t] && !bad[t]) { gi = t; any_live = 1; }
    }
    if (np < 8) gis[np] = gi;
  }
  if (!any_live) return;
  NodeKind k = nt_kind(nt, id);
  const char *cn = k == NK_CallNode ? nt_str(nt, id, "name") : NULL;
  int is_each = cn && is_each_walk_or_with_index(cn);
  int is_walk_nm = is_each || (cn && (is_map_alias(cn) || oa_filter_call(c, id)));
  int is_fold_nm = cn && is_reduce_alias(cn);
  int is_zip_nm = cn && is_zip_name(cn);
  int walk = 0, fold = 0, zip = 0;
  TyKind rt = TY_UNKNOWN, zt = TY_UNKNOWN;
  if (blk != id && (is_walk_nm || is_fold_nm || is_zip_nm)) {
    int recv = nt_ref(nt, id, "receiver");
    int ca = nt_ref(nt, id, "arguments");
    int cac = 0;
    const int *cav = ca >= 0 ? nt_arr(nt, ca, "arguments", &cac) : NULL;
    int may_walk = is_walk_nm && ca < 0 &&
                   (np == 1 || (np == 2 && sp_streq(cn, "each_with_index"))) &&
                   !block_param_is_multi(c, blk, 0);
    int may_fold = is_fold_nm && cac <= 1 && np == 2 &&
                   !block_param_is_multi(c, blk, 0) && !block_param_is_multi(c, blk, 1);
    int may_zip = is_zip_nm && cac == 1 && cav && np == 2 &&
                  !block_param_is_multi(c, blk, 0) && !block_param_is_multi(c, blk, 1);
    if (recv >= 0 && (may_walk || may_fold || may_zip)) {
      int bp = nt_ref(nt, blk, "parameters"), pn = bp >= 0 ? nt_ref(nt, bp, "parameters") : -1;
      int extra = 0;
      if (pn >= 0) {
        static const char *const more[] = { "optionals", "posts", "keywords", NULL };
        for (int m = 0; more[m]; m++) { int mn = 0; nt_arr(nt, pn, more[m], &mn); extra |= mn > 0; }
        extra |= nt_ref(nt, pn, "rest") >= 0 || nt_ref(nt, pn, "keyword_rest") >= 0 || nt_ref(nt, pn, "block") >= 0;
      }
      if (!extra) {
        rt = infer_type(c, recv);
        int table = is_each && ty_is_row_table(rt);
        walk = may_walk && (ty_is_obj_array(rt) || table);
        fold = may_fold && ty_is_obj_array(rt);
        /* a zip with one operand binds the receiver's element first and the
           operand's second (nil past a shorter operand's end), each pinned
           where its side is an object array. Only Array#zip, on a typed Array
           the program leaves as it is: a zip of the program's own may yield
           anything into either parameter. */
        if (may_zip && (ty_is_array(rt) || ty_is_obj_array(rt)) && !cplan_builtin_overridden(c, "Array", cn)) {
          zt = infer_type(c, cav[0]);
          zip = ty_is_obj_array(rt) || ty_is_obj_array(zt);
        }
      }
    }
  }
  for (int pi = 0; pi < np; pi++) {
    int gi = -1;
    if (pi < 8) gi = gis[pi];
    else {
      const char *nm = block_param_name(c, blk, pi);
      LocalVar *lv = nm ? scope_local(bs, nm) : NULL;
      if (lv && lv->owner == bs->idx) {
        int t = off[s] + (int)(lv - bs->locals);
        if (t >= off[s] && t < off[s + 1] && cand_lv[t] && !bad[t]) gi = t;
      }
    }
    if (gi < 0 || bad[gi]) continue;
    TyKind side = zip ? (pi == 0 ? rt : zt) : rt;
    if (!((walk && pi == 0) || (fold && pi == 1) || (zip && pi < 2 && ty_is_obj_array(side)))) { bad[gi] = 1; continue; }
    TyKind ec = ty_array_elem(side);
    if (elem[gi] == TY_UNKNOWN) {
      elem[gi] = ec;
      if (ty_is_object(ec) || walk_row_kind(ec)) { has_elem_sc[s] = 1; *any_elem = 1; }
    }
    else if (elem[gi] != ec) bad[gi] = 1;
  }
}
static int nwbp_is_cand(const LocalVar *lv) {
  return lv->is_block_param && !lv->rbs_seeded &&
         (lv->type == TY_POLY || ty_is_object(lv->oa_pin) || walk_row_kind(lv->oa_pin));
}
static int narrow_walk_block_params(Compiler *c) {
  const NodeTable *nt = c->nt;
  int ns = c->nscopes, total = 0, any_cand = 0;
  int *off = (int *)sp_xmalloc(sizeof(int) * (size_t)(ns + 1));
  char *cand_sc = (char *)sp_xcalloc((size_t)(ns ? ns : 1), 1);
  for (int s = 0; s < ns; s++) {
    off[s] = total;
    const Scope *sc = &c->scopes[s];
    total += sc->nlocals;
    for (int li = 0; li < sc->nlocals; li++) {
      if (nwbp_is_cand(&sc->locals[li])) {
        cand_sc[s] = 1;
        any_cand = 1;
        break;
      }
    }
  }
  off[ns] = total;
  if (!any_cand) { free(off); free(cand_sc); return 0; }
  TyKind *elem = (TyKind *)sp_xmalloc(sizeof(TyKind) * (size_t)(total ? total : 1));
  char *bad = (char *)sp_xcalloc((size_t)(total ? total : 1), 1);
  char *cand_lv = (char *)sp_xcalloc((size_t)(total ? total : 1), 1);
  char *has_elem_sc = (char *)sp_xcalloc((size_t)(ns ? ns : 1), 1);
  for (int i = 0; i < total; i++) elem[i] = TY_UNKNOWN;
  for (int s = 0; s < ns; s++) {
    if (!cand_sc[s]) continue;
    const Scope *sc = &c->scopes[s];
    for (int li = 0; li < sc->nlocals; li++) {
      if (nwbp_is_cand(&sc->locals[li]))
        cand_lv[off[s] + li] = 1;
    }
  }
  /* Phase 1: only walk/fold/zip calls (the 21 names matching
     is_each_walk_or_with_index, is_map_alias, oa_filter_call,
     is_reduce_alias, is_zip_name) can ever supply an element type. Snapshot
     via an_calls_named_any before calling infer_type. */
  static const char *const nwbp_names[] = {
    "each", "each_entry", "reverse_each", "each_with_index",
    "map", "collect",
    "sort", "sort!", "filter!", "reject!", "select!", "delete_if", "keep_if", "sort_by!",
    "filter", "select", "reject", "sort_by",
    "inject", "reduce", "zip", NULL
  };
  int *calls = NULL;
  int ncalls = an_calls_named_any(c, nwbp_names, nt->count, &calls);
  int *p1_ids = NULL, np1 = 0, cp1 = 0;
  int any_elem = 0;
  for (int i = 0; i < ncalls; i++) {
    int id = calls[i];
    int blk = nt_ref(nt, id, "block");
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
    Scope *bs = comp_scope_of(c, blk);
    if (!bs) continue;
    int s = (int)(bs - c->scopes);
    if (!cand_sc[s]) continue;
    SP_VEC_ENSURE(p1_ids, cp1, np1 + 1, 32);
    p1_ids[np1++] = id;
    nwbp_visit_block(c, id, blk, bs, s, off, cand_lv, elem, bad, has_elem_sc, &any_elem);
  }
  free(calls);
  /* Phase 2: only in scopes where Phase 1 found a qualifying walk/fold/zip
     element type, disqualify parameters also bound by any lambda or non-walk
     block in that scope. */
  if (any_elem) {
    char *p1_call = (char *)sp_xcalloc((size_t)(nt->count ? nt->count : 1), 1);
    for (int i = 0; i < np1; i++)
      if (p1_ids[i] >= 0 && p1_ids[i] < nt->count) p1_call[p1_ids[i]] = 1;
    NT_FOREACH_KIND(nt, NK_LambdaNode, lam) {
      Scope *bs = comp_scope_of(c, lam);
      if (!bs) continue;
      int s = (int)(bs - c->scopes);
      if (!has_elem_sc[s]) continue;
      nwbp_mark_block_bad(c, lam, bs, s, off, cand_lv, bad);
    }
    const int *par = nt_parents((NodeTable *)nt);
    int no_par = !par || !nt->par_nref;
    char *shared = NULL;
    int any_shared = 0;
    if (!no_par) {
      NT_FOREACH_KIND(nt, NK_BlockNode, blk) {
        Scope *bs = comp_scope_of(c, blk);
        if (!bs) continue;
        int s = (int)(bs - c->scopes);
        if (!has_elem_sc[s] || !block_param_name(c, blk, 0)) continue;
        if (blk >= nt->par_cap || nt->par_nref[blk] > 1) {
          if (!shared) shared = (char *)sp_xcalloc((size_t)(nt->count ? nt->count : 1), 1);
          shared[blk] = 1;
          any_shared = 1;
          continue;
        }
        if (nt->par_nref[blk] == 0) continue;
        int id = par[blk];
        if (id < 0 || nt_kind(nt, id) == NK_LambdaNode || nt_ref(nt, id, "block") != blk) continue;
        if (id < nt->count && p1_call[id]) continue;
        nwbp_mark_block_bad(c, blk, bs, s, off, cand_lv, bad);
      }
    }
    if (no_par || any_shared) {
      for (int id = 0; id < nt->count; id++) {
        if (nt_kind(nt, id) == NK_LambdaNode || p1_call[id]) continue;
        int blk = nt_ref(nt, id, "block");
        if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
        if (!no_par && !shared[blk]) continue;
        Scope *bs = comp_scope_of(c, blk);
        if (!bs) continue;
        int s = (int)(bs - c->scopes);
        if (!has_elem_sc[s]) continue;
        nwbp_mark_block_bad(c, blk, bs, s, off, cand_lv, bad);
      }
    }
    free(shared);
    free(p1_call);
  }
  free(p1_ids);
  int any = 0;
  for (int s = 0; s < ns; s++) {
    if (!cand_sc[s]) continue;
    Scope *sc = &c->scopes[s];
    for (int li = 0; li < sc->nlocals; li++) {
      int gi = off[s] + li;
      if (!cand_lv[gi]) continue;
      LocalVar *lv = &sc->locals[li];
      int fits = !bad[gi] && (ty_is_object(elem[gi]) || walk_row_kind(elem[gi])) &&
                 !lvw_any_for_local(c, s, lv);   /* not written in the body */
      /* a pin whose walk no longer qualifies (the array widened, another
         block binds the name) goes, and the parameter is the walk's boxed
         element again */
      if ((ty_is_object(lv->oa_pin) || walk_row_kind(lv->oa_pin)) && (!fits || elem[gi] != lv->oa_pin)) {
        lv->oa_pin = TY_UNKNOWN;
        lv_set_type(lv, TY_POLY);
        any = 1;
      }
      if (!fits || lv->type != TY_POLY) continue;
      lv_set_type(lv, elem[gi]);
      lv->oa_pin = elem[gi];
      any = 1;
    }
  }
  free(off); free(cand_sc); free(cand_lv); free(has_elem_sc); free(elem); free(bad);
  return any;
}

/* Locals read out of an already-narrowed array: `b = arr[i]` makes b the
   element type, so its own reads unbox. Split out of narrow_object_arrays
   so it still runs when that pass has no local candidate slot and returns
   early -- an ivar table narrowed by narrow_int_table_ivars has exactly
   that shape, and without this its rows stayed boxed and the narrowing
   bought nothing. */
int narrow_locals_from_arrays(Compiler *c) {
  const NodeTable *nt = c->nt;
  /* dependent locals: `b = arr[i]` (arr now a narrowed obj array) makes `b`
        the element object type, so its field accesses unbox. Every write of the
        local must be such an index read of one class (nil writes excepted).
        Iterated, because the narrowing chains: `a = rows[0]` narrows a to an
        int array only in this step, and only then can `m = a[1]` see an int
        (#3354). */
  int any = 0;
  for (int prop = 0; prop < 8; prop++) {
  int prop_ch = narrow_walk_block_params(c);
  any |= prop_ch;
  for (int s = 0; s < c->nscopes; s++) {
    Scope *sc = &c->scopes[s];
    for (int li = 0; li < sc->nlocals; li++) {
      LocalVar *lv = &sc->locals[li];
      if (lv->type != TY_POLY || lv->is_param || lv->is_block_param || lv->rbs_seeded) continue;
      TyKind elem = TY_UNKNOWN; int ok = 1, saw = 0, other = 0;
      /* the (scope, name) write chain replaces a full node-table walk that
         ran once per candidate local per propagation round -- quadratic on
         machine-generated programs, where one 52k-line input spent 58% of
         its analyze in this loop. The chain carries hash collisions, so the
         kind/scope/name filters stay. */
      int by_name = lv->is_cell || sc->env_host > 0 || sc->has_env_child;
      /* Check writes in lv's own scope first (O(1) bucket): almost all TY_POLY
         locals are disqualified by their first local write, avoiding a
         whole-program comp_lvw_first(c, lv->name) walk when by_name is set. */
      for (int pass = 0; pass < (by_name ? 2 : 1) && ok; pass++) {
      for (int id = pass ? comp_lvw_first(c, lv->name) : comp_lvw_first_sc(c, s, lv->name);
           id >= 0 && ok;
           id = pass ? comp_lvw_next(c, id) : comp_lvw_next_sc(c, id)) {
        if (pass && comp_scope_of(c, id) == sc) continue;
        NodeKind k = nt_kind(nt, id);
        if (k == NK_NONE || !lvw_matches_local(c, id, s, lv, by_name)) continue;
        /* the local's other writes are checked against the element type
           once it is known; passed over, the pin below held `b ||= 7` in a
           Float slot as 7.0, and a String `||=` into an object one did not
           build */
        if (k != NK_LocalVariableWriteNode) { other = 1; continue; }
        int v = nt_ref(nt, id, "value");
        NodeKind vk = nt_kind(nt, v);
        if (vk == NK_NilNode) continue;
        if (vk != NK_CallNode) { ok = 0; break; }
        const char *cn = nt_str(nt, v, "name");
        int maybe_idx = cn && is_element_at_alias(cn);
        int maybe_end = cn && is_endpoint_query(cn);
        if (!maybe_idx && !maybe_end) { ok = 0; break; }
        int crecv = nt_ref(nt, v, "receiver");
        if (crecv < 0) { ok = 0; break; }
        int can = 0; { int ca = nt_ref(nt, v, "arguments"); if (ca >= 0) nt_arr(nt, ca, "arguments", &can); }
        int idx_op = maybe_idx && can == 1;
        int end_op = maybe_end && can == 0;
        if (!idx_op && !end_op) { ok = 0; break; }
        TyKind rt = infer_type(c, crecv);
        /* element type of a narrowed obj-array OR the new int-array-array */
        /* a scalar-element array yields its element type; an out-of-range
           read is that type's nil (the sp_oint's flag / NULL), which it models */
        TyKind ec = ty_is_obj_array(rt) ? ty_object(ty_obj_array_class(rt))
                  : (ty_is_row_table(rt) || ty_is_prim_array(rt))
                    ? ty_array_elem(rt) : TY_UNKNOWN;
        if (ec == TY_UNKNOWN) { ok = 0; break; }
        /* an index that may be a Range reads a subarray too, boxed
           (infer_array_call) */
        if (idx_op && infer_type(c, v) == TY_POLY) { ok = 0; break; }
        if (elem == TY_UNKNOWN) elem = ec; else if (elem != ec) { ok = 0; break; }
        saw = 1;
      }
      }
      if (ok && saw && other && elem != TY_UNKNOWN)
        ok = narrowed_local_other_writes_fit(c, s, lv, by_name, elem);
      if (ok && saw && elem != TY_UNKNOWN) {
        /* Pin it: the next write pass resets the slot and re-derives the plain
           poly the container read hands back, and this pass would narrow it
           again -- an oscillation that never converged, so the fixpoint ran its
           full round budget and left whatever types the cap happened to catch
           (#3781). Every write of the local is an index read of the same
           element type (the loop above insists), so the pin cannot mask a
           genuine widening. */
        lv_set_type(lv, elem);
        lv->oa_pin = elem;
        prop_ch = 1; any = 1;
      }
    }
  }
  if (!prop_ch) break;
  }
  return any;
}

/* A value position that is no value: a missing or empty arm, a nil written as
   nil or as `(nil)`, a walk that gave up. A return is not one: it hands out
   no nil of its own. */
static int oa_unvalued_leaf(const VpLeaf *leaf, void *ud) {
  const NodeTable *nt = ud;
  return leaf->kind == VPK_NIL || leaf->kind == VPK_GAVE_UP ||
         (leaf->kind == VPK_EXPR && nt_kind(nt, leaf->node) == NK_NilNode);
}

/* Does every branch of `if` value v end in a value other than nil? (A nil one leaves the slot boxed, taking the branch by reference, #4486.)
   The branches are the value positions of an if, an unless, an elsif and an
   else. */
static int oa_branches_all_valued(const NodeTable *nt, int v) {
  return v >= 0 && !for_each_value_position(nt, v, VPS_ALL, oa_unvalued_leaf, (void *)nt);
}

/* Classify one value flowing into slot S: an object or int-array literal is
   element evidence, another slot (or a narrowable call's value) is an alias
   edge, nil is neutral, and anything the pass does not model kills the slot.
   Shared by a local's write sources and by a method's return expressions --
   `t = build_table(n)` names one storage location in two scopes, so the
   caller's local and the callee's value have to agree on one container type
   or the call would hand an unboxed sp_PtrArray* to a boxed reader. */
/* Is `node` a read of a parameter of the method it sits in? */
static int oa_read_is_param(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, node) != NK_LocalVariableReadNode) return 0;
  const char *rn = nt_str(nt, node, "name");
  Scope *sc = comp_scope_of(c, node);
  if (!rn || !sc || sc->def_node < 0) return 0;
  int pn = nt_ref(nt, sc->def_node, "parameters");
  if (pn < 0) return 0;
  static const char *const lists[] = { "requireds", "optionals", "posts", "keywords", NULL };
  for (int l = 0; lists[l]; l++) {
    int k = 0; const int *ps = nt_arr(nt, pn, lists[l], &k);
    for (int i = 0; ps && i < k; i++) {
      const char *nm = nt_str(nt, ps[i], "name");
      if (nm && sp_streq(nm, rn)) return 1;
    }
  }
  int rest = nt_ref(nt, pn, "rest");
  const char *rnm = rest >= 0 ? nt_str(nt, rest, "name") : NULL;
  return rnm && sp_streq(rnm, rn);
}

/* The row kind a map's block answers (OA_CLS_IA / OA_CLS_FA), or -1: its
   tail and every valued next or break are one kind of scalar row, and a
   literal row has every element typed (oa_obj_class_of). An object is
   oa_map_obj_evidence's; a boxed value or an empty `[]` is no evidence.
   Nor is a block that breaks: the map then answers the break's value, not
   a table. */
static int oa_map_row_evidence(Compiler *c, int block, int tail) {
  if (tail < 0 || vp_first_jump(c->nt, nt_ref(c->nt, block, "body"), VJ_BREAK) >= 0) return -1;
  TyKind et = infer_map_block_elem_ty(c, block);
  int ec = oa_obj_class_of(c, tail);
  if (!OA_CLS_IS_NESTED(ec) || et != oa_row_kind(ec)) return -1;
  return ec;
}

/* The class a map's block answers, or -1: its tail is typed as one class
   (oa_elem_evidence, read as an `Array.new(n) { }` generator's tail is),
   and the block has no `next` and does not break. */
static int oa_map_obj_evidence(Compiler *c, OAS *sl, int S, int block, int tail, const int *read_slot) {
  const NodeTable *nt = c->nt;
  int body = nt_ref(nt, block, "body");
  if (tail < 0 || body < 0 || vp_first_jump(nt, body, VJ_BREAK | VJ_NEXT) >= 0 ||
      !ty_is_object(infer_type(c, tail)))
    return -1;
  int ec = oa_elem_evidence(c, sl, S, tail, read_slot);
  return ec >= 0 ? ec : -1;
}

/* Is s `dup` or `clone`, whose answer is a copy of the receiver's own
   class: no class of the program defines either itself? */
static int oa_copy_name(Compiler *c, const char *s) {
  if (!s || !(is_object_copy(s))) return 0;
  for (int k = 0; k < c->nclasses; k++)
    if (call_target(c, -1, k, s, CT_METHODS | CT_SHARED, NULL) >= 0) return 0;
  return 1;
}

/* The last statement of the literal block of `m.synchronize { ... }` on a
   Mutex, which is the call's value (infer_call's rule), or -1: a block with
   a `next` or a `break` has other values. */
static int oa_synchronize_tail(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  if (v < 0 || nt_kind(nt, v) != NK_CallNode || nt_ref(nt, v, "arguments") >= 0) return -1;
  const char *nm = nt_str(nt, v, "name");
  int recv = nt_ref(nt, v, "receiver"), blk = nt_ref(nt, v, "block");
  if (!nm || !sp_streq(nm, "synchronize") || recv < 0 || blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return -1;
  if (infer_type(c, recv) != TY_MUTEX) return -1;
  if (nt_subtree_has_kind(nt, blk, NK_NextNode) || nt_subtree_has_kind(nt, blk, NK_BreakNode)) return -1;
  int bd = nt_ref(nt, blk, "body"), bn = 0;
  const int *bb = bd >= 0 ? nt_arr(nt, bd, "body", &bn) : NULL;
  return bn > 0 ? bb[bn - 1] : -1;
}

static void oa_classify_value(Compiler *c, OAS *sl, int n, const int *read_slot,
                              const int *call_ret, char *claimed, int S, int v) {
  const NodeTable *nt = c->nt;
  const char *vty = v >= 0 ? nt_type(nt, v) : NULL;
  NodeKind vk = nt_kind(nt, v);
  int t;
  if (!vty) { sl[S].alive = 0; return; }
  /* (the value of a Mutex#synchronize block is its last statement's) */
  { int st = oa_synchronize_tail(c, v);
    if (st >= 0) { oa_classify_value(c, sl, n, read_slot, call_ret, claimed, S, st); return; } }
  /* not a kill for a local whose branches all have a value: it died while the branches narrowed, and inference then gave it a pointer array no pass had vetted */
  if (sl[S].lv && (vk == NK_IfNode || vk == NK_UnlessNode || vk == NK_ElseNode ||
                   vk == NK_StatementsNode) && oa_branches_all_valued(nt, v)) {
    if (vk == NK_StatementsNode) {
      int bn = 0; const int *bb = nt_arr(nt, v, "body", &bn);
      if (bn > 0) oa_classify_value(c, sl, n, read_slot, call_ret, claimed, S, bb[bn - 1]);
      return;
    }
    int st = nt_ref(nt, v, "statements");
    if (st >= 0) oa_classify_value(c, sl, n, read_slot, call_ret, claimed, S, st);
    int alt = vk == NK_IfNode ? nt_ref(nt, v, "subsequent")
            : vk == NK_UnlessNode ? nt_ref(nt, v, "else_clause") : -1;
    if (alt >= 0) oa_classify_value(c, sl, n, read_slot, call_ret, claimed, S, alt);
    return;
  }
  if (vk == NK_ArrayNode) {
    int en = 0; const int *el = nt_arr(nt, v, "elements", &en);
    for (int e = 0; e < en; e++) {
      NodeKind ek = nt_kind(nt, el[e]);
      int ec = (ek == NK_SplatNode) ? -2 : oa_elem_evidence(c, sl, S, el[e], read_slot);
      /* OA_CLS_IA / OA_CLS_FA (a nested scalar array) are negative SENTINELS,
         not an "invalid" -1/-2: they are real evidence, so they must not kill
         the slot (an `[[a,b],[c,d]]` array-of-int-array literal narrows like a
         pushed one already does -- the push arm never had this < 0 guard).
         An empty `[]` element is a row with no kind of its own yet: neutral,
         and built at the component's kind if it narrows (oa_note_empty). */
      if (is_empty_array_literal(nt, el[e], c->node_cap) && !OA_CLS_IS_NESTED(ec)) continue;
      /* (a boxed row ends nothing: a foreign row after it is still the conflict) */
      if (ec == -1 && (oa_boxed_row(c, el[e]) || oa_boxed_param(c, el[e]))) continue;
      /* a foreign row is the conflict the seed check reports, whatever rows came before it */
      if (ec < 0 && !OA_CLS_IS_ROW(ec)) { if (ec == -2 && ek != NK_SplatNode) sl[S].cls = -2; sl[S].alive = 0; break; }
      sl[S].cls = oa_cls_join(c, sl[S].cls, ec);
    }
    return;
  }
  if (read_slot[v] >= 0) {   /* a local, an @ivar, or its attr_reader's value */
    claimed[v] = 1; oa_uf_union(sl, S, read_slot[v]);
    return;
  }
  if (vk == NK_NilNode) return;   /* nullable, neutral */
  if (vk == NK_CallNode) {
    /* `b = arr.sort` / `b = arr.sort!`: the sorted array shares arr's
       element class -- an alias edge, like a plain slot-to-slot copy.
       `arr.clear` answers arr itself, the same edge. */
    const char *cn = nt_str(nt, v, "name");
    int crecv = nt_ref(nt, v, "receiver");
    int cargs = nt_ref(nt, v, "arguments");
    int can = 0; if (cargs >= 0) nt_arr(nt, cargs, "arguments", &can);
    if (cn && (is_sort_family(cn) || sp_streq(cn, "clear") || sp_streq(cn, "dup")) && can == 0 &&
        nt_ref(nt, v, "block") < 0 && crecv >= 0 && read_slot[crecv] >= 0) {
      claimed[crecv] = 1;
      oa_uf_union(sl, S, read_slot[crecv]);
    }
    /* `slot << x` / `slot.push(x)` answer the receiver itself: a method whose
       body is `collection << Flag.new` has that array as its value, and
       without this edge its return slot died while its parameter narrowed,
       leaving an sp_PtrArray body under an sp_PolyArray return. The push
       argument is element evidence exactly as in the receiver-op arm: taken
       for the receiver's slot, after the union, so a row read from the
       receiver (`@t << @t[0]` as the method's last statement) is the slot's
       own row, and a row derived from one (`@t << @t[0].map { }`) meets the
       receiver's seed, not the return slot's lack of one. */
    else if (cn && is_push_alias(cn) &&
             can >= 1 && nt_ref(nt, v, "block") < 0 && crecv >= 0 && read_slot[crecv] >= 0) {
      int cargv_n = 0; const int *cargv = nt_arr(nt, cargs, "arguments", &cargv_n);
      int R = read_slot[crecv];
      claimed[crecv] = 1;
      oa_uf_union(sl, S, R);
      for (int a = 0; a < cargv_n; a++) sl[R].cls = oa_cls_join(c, sl[R].cls, oa_elem_evidence(c, sl, R, cargv[a], read_slot));
    }
    /* unshift, prepend and insert answer the receiver as well, with the
       conditions oa_recv_use puts on them: no splat, and an Integer index */
    else if (cn && (is_prepend_alias(cn) || (is_insert_name(cn) && can >= 2)) &&
             can >= 1 && nt_ref(nt, v, "block") < 0 && crecv >= 0 && read_slot[crecv] >= 0) {
      int cargv_n = 0; const int *cargv = nt_arr(nt, cargs, "arguments", &cargv_n);
      int first = is_insert_name(cn) ? 1 : 0;
      int R = read_slot[crecv];
      claimed[crecv] = 1;
      oa_uf_union(sl, S, R);
      for (int a = first; a < cargv_n; a++) sl[R].cls = oa_cls_join(c, sl[R].cls, oa_elem_evidence(c, sl, R, cargv[a], read_slot));
      TyKind it = first ? infer_type(c, cargv[0]) : TY_INT;
      if (nt_argv_has_splat(nt, cargv, cargv_n) || (it != TY_INT && it != TY_POLY)) sl[S].alive = 0;
    }
    /* `slot.each { }` answers the receiver too, unless its block breaks: a
       method ending in one, after an early `return`, kept its return slot
       boxed while the walk, its value unread (walk_disc), let the list
       narrow -- the same sp_PtrArray under an sp_PolyArray return. Where
       the program may redefine that walk on Array (cplan_builtin_overridden,
       which a module put ahead of any class answers too), the walk's value
       is not known to be the receiver: both stay boxed. */
    else if (cn && is_each_walk_or_with_index(cn) && can == 0 && crecv >= 0 && read_slot[crecv] >= 0 &&
             nt_ref(nt, v, "block") >= 0 && nt_kind(nt, nt_ref(nt, v, "block")) == NK_BlockNode &&
             vp_first_jump(nt, nt_ref(nt, nt_ref(nt, v, "block"), "body"), VJ_BREAK) < 0) {
      claimed[crecv] = 1;
      if (cplan_builtin_overridden(c, "Array", cn)) sl[read_slot[crecv]].alive = sl[S].alive = 0;
      else oa_uf_union(sl, S, read_slot[crecv]);
    }
    /* `t = Array.new(n, v)`: every slot holds the one fill value v, so v is
       the same evidence a pushed element gives, as the generator block's
       value is below. */
    else if (crecv >= 0 && nt_kind(nt, crecv) == NK_ConstantReadNode &&
             is_array_new(nt_str(nt, crecv, "name"), cn) && nt_ref(nt, v, "block") < 0 && can == 2) {
      int ec = oa_elem_evidence(c, sl, S, nt_arr(nt, cargs, "arguments", &can)[1], read_slot);
      if (ec < 0 && !OA_CLS_IS_ROW(ec)) sl[S].alive = 0;
      else sl[S].cls = oa_cls_join(c, sl[S].cls, ec);
    }
    /* `t = Array.new(n) { <int array> }`: the generator block's value is the
       element, so its type is the same evidence a pushed element gives. The
       nested int table this builds is the one shape the pass still left on
       the boxed poly path, so every read of it went through sp_poly_arr_get
       and its arithmetic boxed. */
    else if (crecv >= 0 && nt_kind(nt, crecv) == NK_ConstantReadNode &&
             is_array_new(nt_str(nt, crecv, "name"), cn) && nt_ref(nt, v, "block") >= 0) {
      int gb = nt_ref(nt, v, "block");
      int gbody = gb >= 0 ? nt_ref(nt, gb, "body") : -1;
      int gn = 0;
      const int *gs = gbody >= 0 ? nt_arr(nt, gbody, "body", &gn) : NULL;
      int ec = (gs && gn > 0) ? oa_elem_evidence(c, sl, S, gs[gn - 1], read_slot) : -1;
      /* a `next v` is an element too (`Array.new(n) { |i| next a if i.odd?; b }`):
         its value joins the tail's, and one with no class of its own (boxed,
         not typed yet, nil) keeps the Array boxed as such a tail does below,
         the emitted `next` storing it as it is -- and so does such a tail
         beside it, which the join would otherwise give the `next`'s class.
         A bare `next` is a nil element, one with several values or a splat
         an Array element; more than 32 keeps it boxed. */
      int nx[32];
      int nn = gbody >= 0 ? an_block_nexts(nt, gbody, nx, 32) : 0;
      if (nn >= 32) ec = -2;
      for (int q = 0; q < nn && q < 32; q++) {
        int ac; const int *av = nt_call_args(nt, nx[q], &ac);
        if (ac == 0) continue;
        if (ec == -1) ec = -2;
        int nv = ac == 1 && nt_kind(nt, av[0]) != NK_SplatNode ? oa_elem_evidence(c, sl, S, av[0], read_slot) : -2;
        ec = oa_cls_join(c, ec, nv == -1 ? -2 : nv);
      }
      /* `Array.new(n) { [] }`: the row is an empty literal, neutral here and
         built at the table's kind once something else (a pushed row, an
         `Array[Array[Float]]` seed) decides it (#4484) */
      if (nn == 0 && gs && gn > 0 && is_empty_array_literal(nt, gs[gn - 1], c->node_cap) &&
          !ty_is_ptr_array(infer_type(c, gs[gn - 1])) &&
          infer_type(c, gs[gn - 1]) != TY_INT_ARRAY && infer_type(c, gs[gn - 1]) != TY_FLOAT_ARRAY) { }
      else if (ec < 0 && !OA_CLS_IS_ROW(ec)) sl[S].alive = 0;
      else sl[S].cls = oa_cls_join(c, sl[S].cls, ec);
    }
    /* `raw = idx.map { |k| cols[k] }`: the mapped table's rows ARE the other
       table's rows -- the same objects, not copies -- so the two must agree on
       a row kind. That is an EDGE, not element evidence: the source table's
       kind is still being derived this round (every slot is reset at the top
       of the pass), so reading it as evidence answers "no kind yet" and the
       slot dies. The while-loop spelling never needed this because its rows
       come from its own `Array.new(0, 0.0)` generator.

       Beside this edge, a map's block is element evidence only for the
       shapes below: a row of one scalar kind, or one class
       (oa_map_obj_evidence). Every other map source kills the slot.

       The receiver must be an ARRAY. `h.map { |k, v| cols[v] }` answers the
       same rows, but its emitter has no pointer-array container to collect
       them into: the hash-collect path bails on the kind and the fallback it
       drops through does not reach Hash#map at all, so the program stopped
       running. Narrowing a slot whose builder cannot build it at that kind is
       worse than leaving it boxed. */
    else if (cn && (is_map_alias(cn)) && can == 0 &&
             nt_ref(nt, v, "block") >= 0 &&
             nt_kind(nt, nt_ref(nt, v, "block")) == NK_BlockNode &&
             crecv >= 0 && (ty_is_array(infer_type(c, crecv)) || infer_type(c, crecv) == TY_RANGE)) {
      int mb = nt_ref(nt, v, "block");
      int mbody = nt_ref(nt, mb, "body");
      int mn = 0;
      const int *ms = mbody >= 0 ? nt_arr(nt, mbody, "body", &mn) : NULL;
      int mtail = (ms && mn > 0) ? ms[mn - 1] : -1;
      int joined = 0;
      if (mtail >= 0 && nt_kind(nt, mtail) == NK_CallNode) {
        const char *mtn = nt_str(nt, mtail, "name");
        int mtr = nt_ref(nt, mtail, "receiver");
        int mta = nt_ref(nt, mtail, "arguments"); int mtan = 0;
        if (mta >= 0) nt_arr(nt, mta, "arguments", &mtan);
        if (mtn && (is_element_at_alias(mtn)) && mtan == 1 &&
            mtr >= 0 && read_slot[mtr] >= 0 && ty_is_array(infer_type(c, crecv))) {
          claimed[mtr] = 1;
          oa_uf_union(sl, S, read_slot[mtr]);
          /* the map BUILDS the table in place, so the emitter has to build it
             at the kind this component settles on -- recorded as a want, which
             later inference passes re-read (a c->ntype stamp would be
             recomputed away before emission) */
          oa_note_src(S, v);
          joined = 1;
        }
      }
      /* `copies = as.map(&:dup)`, which arrives here as `as.map { |a|
         a.dup }`: each element's copy is of the element's class, so the
         copy table is the slot's kind, built in place by the map as above.
         Not where the program defines its own dup or clone, which may
         answer anything. `as.map { |a| a }` answers the elements
         themselves, of the slot's class all the more. Not a block with a
         rest (`|a, |`), which splats an Array element and takes its first. */
      int ident = mtail >= 0 && nt_kind(nt, mtail) == NK_LocalVariableReadNode;
      if (!joined && mn == 1 && read_slot[crecv] >= 0 && mtail >= 0 && !block_rest_marker(c, mb) &&
          (ident || (nt_kind(nt, mtail) == NK_CallNode && nt_ref(nt, mtail, "block") < 0 &&
                     nt_ref(nt, mtail, "arguments") < 0 && oa_copy_name(c, nt_str(nt, mtail, "name"))))) {
        int pr = ident ? mtail : nt_ref(nt, mtail, "receiver");
        const char *pn = block_param_name(c, mb, 0);
        if (pr >= 0 && nt_kind(nt, pr) == NK_LocalVariableReadNode && pn && !block_param_name(c, mb, 1) &&
            sp_streq(nt_str(nt, pr, "name"), pn)) {
          claimed[crecv] = 1;
          oa_uf_union(sl, S, read_slot[crecv]);
          oa_note_src(S, v);
          joined = 1;
        }
      }
      /* `(0...n).map { |k| [k, k + 1] }`: a block that answers an Integer
         or a Float row builds a table of such rows, the evidence a pushed
         row gives, and the map builds it in place as above */
      int ec = joined ? -1 : oa_map_row_evidence(c, mb, mtail);
      if (OA_CLS_IS_NESTED(ec)) { sl[S].cls = oa_cls_join(c, sl[S].cls, ec); oa_note_src(S, v); }
      /* `(1..n).map { Neuron.new }`: a block that answers one class builds
         an Array of it, the evidence an `Array.new(n) { Neuron.new }`
         generator gives, built in place as above. Only a tail typed as the
         class itself -- not a boxed value, which the build would have to
         unbox -- and no `next` or `break`, whose values would be elements
         (or the map's value) too. */
      else if (!joined && (ec = oa_map_obj_evidence(c, sl, S, mb, mtail, read_slot)) >= 0) {
        sl[S].cls = oa_cls_join(c, sl[S].cls, ec); oa_note_src(S, v);
      }
      else if (!joined) sl[S].alive = 0;   /* every other map source, as before */
    }
    /* a call whose own value is a tracked slot: join the two. */
    else if (call_ret[v] >= 0) {
      claimed[v] = 1; oa_uf_union(sl, S, call_ret[v]);
    }
    /* a builtin's copy inlined at this call with its block (flat_map)
       answers a local of the copy: the slot is that local's */
    else if ((t = oa_enum_copy_value(c, v)) >= 0 && t < c->node_cap && read_slot[t] >= 0) {
      claimed[t] = 1; oa_uf_union(sl, S, read_slot[t]);
    }
    else sl[S].alive = 0;
    return;
  }
  /* `v = yield x` in a builtin's copy for a site with a literal block
     (flat_map): the value is the block's, its tail an Array literal of
     rows, which is built as the table where the slot narrows. A block that
     jumps (`next v`, `break`) answers values of its own: as before. */
  if (vk == NK_YieldNode) {
    int site = enum_copy_site(c, comp_scope_of(c, v));
    int blk = site >= 0 && site < nt->count && nt_kind(nt, site) == NK_CallNode ? nt_ref(nt, site, "block") : -1;
    int body = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode ? nt_ref(nt, blk, "body") : -1;
    int bn = 0; const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
    int tail = bn > 0 ? bb[bn - 1] : -1;
    if (oa_rows_literal(nt, tail) && vp_first_jump(nt, body, VJ_LOOP) < 0) {
      oa_classify_value(c, sl, n, read_slot, call_ret, claimed, S, tail);
      oa_note_src(S, tail);
      return;
    }
  }
  sl[S].alive = 0;
}

/* A want narrow_object_arrays cleared at the top of a round and did NOT
   re-stamp is a decision that went away. Reporting it re-runs write inference
   without it; see the call at the end of the pass for why that matters. Only a
   genuinely dropped one: the ordinary round clears and re-stamps, and a node
   still carrying a stamp is not a drop. */
static int oa_want_dropped(Compiler *c, const int *cleared, int n_cleared) {
  if (!c->arr_want) return 0;
  for (int e = 0; e < n_cleared; e++) {
    int cid = cleared[e];
    if (cid >= 0 && cid < c->node_cap && c->arr_want[cid] == TY_UNKNOWN) return 1;
  }
  return 0;
}

/* The call a per-site copy desugar_builtins made (`__enum_<name>__<k>`) was
   specialized for, which it recorded on the copy's def. */
int enum_copy_site(Compiler *c, const Scope *sc) {
  if (!sc || !sc->name || strncmp(sc->name, "__enum_", 7) != 0 || sc->def_node < 0) return -1;
  return (int)nt_int(c->nt, sc->def_node, "enum_site", -1);
}

/* The local a builtin's copy inlined at call v (one with a literal block)
   answers: the tail of its body, through the `if block_given?` arm the
   block selects. -1 when that is not a plain local read. */
static int oa_enum_copy_value(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, v) != NK_CallNode || nt_ref(nt, v, "block") < 0) return -1;
  int blk = nt_ref(nt, v, "block");
  if (nt_kind(nt, blk) != NK_BlockNode) return -1;
  int copy = (int)nt_int(nt, v, "enum_copy", -1);
  if (copy < 0 || copy >= nt->count || nt_kind(nt, copy) != NK_DefNode) return -1;
  int t = nt_ref(nt, copy, "body");
  for (int depth = 0; t >= 0 && depth < 4; depth++) {
    NodeKind k = nt_kind(nt, t);
    if (k == NK_LocalVariableReadNode) return t;
    if (k == NK_StatementsNode) {
      int bn = 0; const int *bb = nt_arr(nt, t, "body", &bn);
      t = bn > 0 ? bb[bn - 1] : -1;
    }
    else if (k == NK_IfNode) {
      int pred = nt_ref(nt, t, "predicate");
      const char *pn = pred >= 0 && nt_kind(nt, pred) == NK_CallNode && nt_ref(nt, pred, "receiver") < 0 ? nt_str(nt, pred, "name") : NULL;
      if (!pn || !sp_streq(pn, "block_given?")) return -1;
      t = nt_ref(nt, t, "statements");
    }
    else return -1;
  }
  return -1;
}

/* Put back the pin this pass cleared on its way in, for a slot it did not
   narrow this round. A pin the element-narrowing wrote goes back as it was
   (#3781). This pass's OWN narrowing (a pointer-array kind) gets one round
   of grace -- a slot can miss its decision for a round while the slots
   around it catch up -- and is then dropped: the slot was reset to the poly
   array at the top, and handing the withdrawn decision back as a pin had
   infer_write_types re-assert it as the narrowed kind next round, only for
   this pass to reset it again, every round to the cap (#4962). That holds
   for a slot the evidence rejected (a boxed row, a comparator, an iterator)
   as for one it reached no decision on. */
/* Set for the run after the fixpoint: no round follows it to take a graced
   pin back, and infer_return_types makes a return's pin its type while the
   body still reads the poly array. */
static int g_oa_after_fixpoint;
static void oa_restore_pin(Compiler *c, OAS *sl) {
  TyKind back = sl->old_pin;
  unsigned char *grace = sl->lv ? &sl->lv->oa_grace : &c->scopes[sl->sidx].ret_oa_grace;
  if (ty_is_row_table(back) || ty_is_obj_array(back)) {
    if (*grace || g_oa_after_fixpoint) { back = TY_UNKNOWN; *grace = 0; }
    else *grace = 1;
  }
  if (sl->lv) sl->lv->oa_pin = back;
  else c->scopes[sl->sidx].ret_oa_pin = back;
}

/* Whether an instance of class ci, or of a subclass of it, can answer a call
   named `name`: a reader, a method or an alias by the name in its chain or a
   reopened Object's, or a method_missing. An ivar slot is listed under its
   reader's name whether or not the class has that reader, so a `.b` on any
   dynamic receiver, or a Symbol :b (a Struct with a member :b anywhere in the
   program spells one), killed every class's @b. The slot covers the ivar in
   every subclass, so a subclass's own `b` reaches it too. */
static int oa_one_class_may_answer(Compiler *c, int ci, const char *name) {
  MethodLookup ml = { .def_class = -1 };
  if (call_answers(c, -1, ci, name, 0, &ml)) return 1;
  const char *rn = comp_resolve_alias(c, ci, name);
  if (rn && !sp_streq(rn, name) && (call_answers(c, -1, ci, rn, 0, &ml))) return 1;
  return comp_name_responder(c, ci, "method_missing", 0) >= 0;
}
static int oa_class_may_answer(Compiler *c, int ci, const char *name) {
  for (int k = 0; k < c->nclasses; k++)
    if ((k == ci || is_descendant(c, k, ci)) && oa_one_class_may_answer(c, k, name)) return 1;
  int oc = comp_core_class(c, CORE_OBJECT);
  return oc >= 0 && oc != ci && (call_answers(c, -1, oc, name, 0, NULL));
}
/* Can a call on the boxed value recv reach slot s: may the value be an
   instance of the class whose ivar or method s is, or of a class under it?
   oa_dynamic_call's call reaches only the methods of the classes the receiver
   may hold: the class facts rule out a class no instance of which reaches
   recv (cls_fact_excludes), as the call's dispatch leaves out its arm. A
   class they cannot bound, a module's method and a receiverless call stay
   reachable. A class method is reached through the Class object, which the
   facts hold as k + nclasses: the value may be the class or a subclass, or
   a class they cannot bound (a reopened builtin's, whose Class object a
   builtin value's `.class` answers without a bit of its own). */
static int an_recv_may_reach_class(Compiler *c, int recv, int ci, int cm);
static int oa_recv_may_reach(Compiler *c, int recv, const OAS *s) {
  int ci = s->ici >= 0 ? s->ici : s->sidx >= 0 ? c->scopes[s->sidx].class_id : -1;
  return an_recv_may_reach_class(c, recv, ci, s->ici < 0 && s->sidx >= 0 && c->scopes[s->sidx].is_cmethod);
}
/* ...may recv's value be an instance of class ci or of a class under it (cm: the Class object of one)? */
static int an_recv_may_reach_class(Compiler *c, int recv, int ci, int cm) {
  if (recv < 0 || ci < 0 || ci >= c->nclasses || cls_fact_unbounded(c, recv)) return 1;
  const ClsSet *f = cm ? cls_fact_node(c, recv) : NULL;
  /* (a receiver no value reaches excludes nothing, as cls_fact_excludes says) */
  if (cm && (!f || (f->n == 0 && !f->bv && !f->os))) return 1;
  /* ci, then its descendants (comp_descendants, less the unreferenced ones
     is_descendant leaves out), not every class with its parent chain: this
     runs for each slot of the name at each dynamic call */
  int nd = 0;
  const int *ds = comp_descendants(c, ci, &nd);
  for (int i = -1; i < nd; i++) {
    int k = i < 0 ? ci : ds[i];
    if (i >= 0 && c->classes[k].unreferenced) continue;
    if (cm ? !cls_fact_bounded(c, k) || k >= c->cls_fact_ncls || cls_set_has(f, k + c->cls_fact_ncls)
           : !cls_fact_excludes(c, recv, k))
      return 1;
  }
  return 0;
}
/* Does module k reach every object, mixed in at the top level? */
static int an_mixed_at_top(Compiler *c, int k) {
  for (int i = 0; i < c->ntoplevel_includes; i++)
    if (comp_mixes_in(c, c->toplevel_includes[i], k, 1)) return 1;
  return 0;
}
/* The class after j (-1 for the first) that mixes module m in (comp_mixes_in), or -1 */
static int an_mixer_next(Compiler *c, int m, int j) {
  for (j++; j < c->nclasses; j++)
    if (j != m && !comp_class_is_module(c, &c->classes[j]) && comp_mixes_in(c, j, m, 1)) return j;
  return -1;
}
/* May an instance of class or module a, or of a class under it, be one of class or module k: of k or a class under
   it, and for a module, of a class that mixes it in (an_mixer_next), or any where the top level does? */
static int an_instances_meet(Compiler *c, int a, int k) {
  if (a < 0 || a >= c->nclasses || k < 0 || k >= c->nclasses) return 1;
  int am = comp_class_is_module(c, &c->classes[a]), km = comp_class_is_module(c, &c->classes[k]);
  if (!am && !km) return a == k || is_descendant(c, a, k) || is_descendant(c, k, a);
  int m = am ? a : k;
  if (an_mixed_at_top(c, m)) return 1;
  for (int j = an_mixer_next(c, m, -1); j >= 0; j = an_mixer_next(c, m, j))
    if (am ? an_instances_meet(c, j, k) : an_instances_meet(c, a, j)) return 1;
  return 0;
}
/* May recv's value be an instance of class or module k, or of a class under it: an_recv_may_reach_class, for a
   module over the classes that mix it in (and the Class objects of those that extend it; any value where the top
   level mixes it in), and for a class the facts cannot bound under a builtin superclass (an exception's, a
   reopened builtin's), k or a class under it in the facts or a value of that builtin (cls_fact_may_hold_builtin)? */
static int an_recv_may_be_of(Compiler *c, int recv, int k) {
  if (k < 0 || k >= c->nclasses) return 1;
  if (comp_class_is_module(c, &c->classes[k])) {
    if (an_mixed_at_top(c, k)) return 1;
    for (int j = an_mixer_next(c, k, -1); j >= 0; j = an_mixer_next(c, k, j))
      if (an_recv_may_be_of(c, recv, j)) return 1;
    for (int j = 0; j < c->nclasses; j++)
      if (j != k && !comp_class_is_module(c, &c->classes[j]) && comp_class_singleton_has_module(c, j, k) &&
          an_recv_may_reach_class(c, recv, j, 1))
        return 1;
    return 0;
  }
  const ClsSet *f = cls_fact_node(c, recv);
  /* (an empty fact, or one of a literal's builtin seed alone, holds no instance of a class the facts bound: nil is
     no member of a set, and code nothing runs reaches nothing. cls_fact_excludes excludes no class there, so that a
     call nothing runs keeps binding the methods of its name, #9514; this asks what a call that runs may reach) */
  if (f && cls_fact_bounded(c, k) && k < c->cls_fact_ncls && f->n == 0 && !f->bv && !f->os && !f->all &&
      !cls_bk_has(f, CLS_BK_OTHER))
    return 0;
  const char *rn = !cls_fact_bounded(c, k) ? comp_super_builtin_root(c, k, NULL) : NULL;
  int core = rn ? builtin_core_class_slot(rn) : -1;
  if (!f || core < 0 || core == CORE_OBJECT || cls_fact_unbounded(c, recv)) return an_recv_may_reach_class(c, recv, k, 0);
  int nd = 0;
  const int *ds = comp_descendants(c, k, &nd);
  for (int i = -1; i < nd; i++) {
    int j = i < 0 ? k : ds[i];
    if (j >= c->cls_fact_ncls || cls_set_has(f, j)) return 1;
  }
  return cls_fact_may_hold_builtin(c, recv, core);
}
/* See analyze_internal.h. */
int an_call_may_reach_instance(Compiler *c, int call, int k) {
  const Scope *s = comp_scope_of(c, call);
  if (s && s->def_node >= 0 && !s->reachable) return 0;   /* (code nothing runs) */
  int recv = nt_ref(c->nt, call, "receiver");
  if (recv >= 0 && nt_kind(c->nt, recv) != NK_SelfNode) return an_recv_may_be_of(c, recv, k);
  /* self: in a define_method's block the object it runs on, an instance of the block's class (elab_body_self_object);
     in a method of a class an instance of it; in a top-level method any object; main, a class body's self and a
     class method's are no instance */
  if (!s) return 1;
  if (elab_body_self_object(c, call) < 0 && (s->def_node < 0 || s->is_cmethod)) return 0;
  return s->class_id < 0 || an_instances_meet(c, s->class_id, k);
}

/* The slots by the name a call on a dynamic receiver reaches them under: an
   ivar slot by its reader's name, a method's value and parameter slots by
   the method's. The kill such a call makes read every slot, at every such
   call; on a Rails program the lowered sends are such calls, and the scan
   was most of the pass (two fifths of a sampled window). Listed once per
   pass, after the slots are collected; a name's slots chain from first
   through next, newest first. A method's local that is no parameter is not
   on the chain: no call reaches it, and each such call asked the class facts
   of its receiver for every one of them (a tenth of a large application
   program's fixpoint). Its method's name is listed all the same
   (oa_build_call_names). */
typedef struct { ANameHash names; int *first, *next; int cap; } OaByName;
static int oa_lv_is_param(Scope *m, const LocalVar *lv) {
  for (int k = 0; k < m->nparams; k++)
    if (m->pnames[k] && scope_local(m, m->pnames[k]) == lv) return 1;
  return 0;
}
static OaByName oa_byname_build(Compiler *c, const OAS *sl, int n) {
  OaByName b; memset(&b, 0, sizeof b);
  b.next = sp_xmalloc(sizeof(int) * (size_t)(n > 0 ? n : 1));
  if (!b.next) { fprintf(stderr, "oom\n"); exit(1); }
  for (int pi = 0; pi < n; pi++) {
    /* Only ivar, return, and parameter slots can be reached by a call to the
       method name; non-parameter locals are never affected by call sites. */
    if (sl[pi].ici < 0 && sl[pi].lv && !sl[pi].lv->is_param) { b.next[pi] = -1; continue; }
    const char *key = sl[pi].ici >= 0 ? c->classes[sl[pi].ici].ivars[sl[pi].iiv] + 1 :
                      sl[pi].sidx >= 0 ? c->scopes[sl[pi].sidx].name : NULL;
    b.next[pi] = -1;
    if (!key) continue;
    int e = anh_find(&b.names, key);
    if (e < 0) {
      anh_add(&b.names, key); e = anh_find(&b.names, key);
      if (e >= b.cap) {
        b.cap = e + 64;
        b.first = sp_xrealloc(b.first, sizeof(int) * (size_t)b.cap);
        if (!b.first) { fprintf(stderr, "oom\n"); exit(1); }
      }
      b.first[e] = -1;
    }
    if (sl[pi].ici < 0 && sl[pi].lv && !oa_lv_is_param(&c->scopes[sl[pi].sidx], sl[pi].lv)) continue;
    b.next[pi] = b.first[e]; b.first[e] = pi;
  }
  return b;
}
static int oa_byname_first(const OaByName *b, const char *name) {
  int e = name ? anh_find(&b->names, name) : -1;
  return e >= 0 ? b->first[e] : -1;
}
static void oa_byname_free(OaByName *b) { anh_free(&b->names); free(b->first); free(b->next); }

/* A method that the runtime can call with no call node of its own: a
   protocol, pattern matching, method_missing, an operator or a setter
   (`sum` calls `+`, `case` calls `===`), an extension entry, a proc form
   and a lowered yield. sh_settle_reads counts the same methods as read. */
static int oa_entered_unseen(const Scope *sc) {
  const char *nm = sc->name;
  if (sc->is_ext_entry || sc->is_ext_method || scope_yields_by_proc(sc)) return 1;
  if (method_name_implicitly_invoked(nm) || sp_streq(nm, "method_missing") ||
      sp_streq(nm, "deconstruct") || sp_streq(nm, "deconstruct_keys")) return 1;
  if (!(nm[0] == '_' || (nm[0] >= 'a' && nm[0] <= 'z') || (nm[0] >= 'A' && nm[0] <= 'Z'))) return 1;
  return name_is_plain_setter(nm);
}

/* (name, method) pairs, sorted by name: each name a method answers to */
typedef struct { const char *nm; int s; } OaNamed;
static int oa_named_cmp(const void *a, const void *b) {
  return strcmp(((const OaNamed *)a)->nm, ((const OaNamed *)b)->nm);
}

/* Does the call run its block through a builtin walk that ignores the
   block's value? each & co. on an Array, a Hash, a Range or an Integer,
   unless the program redefines that walk on the receiver's class. */
static int oa_no_args(const NodeTable *nt, int call) {
  int argc = 0;
  nt_call_args(nt, call, &argc);
  return argc == 0;
}
/* Single source of truth for method names accepted by oa_ignores_block_value:
   indices 0..2 are the non-walk specials ("loop", "tap", "with_index");
   g_oa_walk_names + 3 are the builtin iterators that ignore their block's value. */
static const char *const g_oa_walk_names[] = {
  "loop", "tap", "with_index",
  "each", "each_with_index", "reverse_each", "each_entry", "times", "upto",
  "downto", "each_key", "each_value", "each_pair", "each_index", "each_slice", "each_cons",
  "combination", "permutation", "repeated_combination", "repeated_permutation", "step", "zip", "scan",
  "each_char", "each_byte", "each_line", "each_codepoint", "each_grapheme_cluster", NULL
};
static int oa_ignores_block_value(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  const char *const *walks = g_oa_walk_names + 3;
  const char *nm = nt_str(nt, call, "name");
  int recv = nt_ref(nt, call, "receiver");
  if (!nm) return 0;
  /* Kernel#loop and #tap answer what the block does not (StopIteration's
     result, the receiver), where the program makes no method of the name */
  if ((sp_streq(nm, "loop") && recv < 0 && oa_no_args(nt, call)) || sp_streq(nm, "tap"))
    return an_name_maker_free(c, nm, NB_MM);
  if (recv < 0) return 0;
  /* `a.each.with_index { }`: the blockless walk's Enumerator runs the walk
     with the block (each_with_index likewise) */
  if ((sp_streq(nm, "with_index") || sp_streq(nm, "each_with_index")) && nt_kind(nt, recv) == NK_CallNode &&
      nt_ref(nt, recv, "block") < 0 && oa_no_args(nt, recv)) {
    const char *in = nt_str(nt, recv, "name");
    if (in && str_in(in, walks) && !sp_streq(in, "each_with_index") && !cplan_builtin_overridden(c, "Enumerator", nm))
      return oa_ignores_block_value(c, recv);
  }
  if (!str_in(nm, walks)) return 0;
  TyKind rt = infer_type(c, recv);
  /* a receiver not typed yet (an early round: `k.times { }` on a parameter)
     or boxed (an Integer in promote mode) reaches a walk only one builtin
     class has, and that walk drops the value, where the program makes no
     method of the name, nor takes it in a method_missing: boxed for a round
     there, the walk's array had a later each_with_index lowered onto its
     copy. Only walks no Enumerator has: an Enumerator's generator may read
     what the block answers (`r = y.yield x`) */
  if (rt == TY_UNKNOWN || rt == TY_POLY) {
    static const char *const typed_walks[] = { "times", "upto", "downto", "each_index", "each_char", "each_byte",
                                               "each_line", "each_codepoint", "each_grapheme_cluster", NULL };
    return str_in(nm, typed_walks) && an_name_maker_free(c, nm, NB_MM);
  }
  const char *cls = ty_is_array(rt) || ty_is_ptr_array(rt) ? "Array" : ty_is_hash(rt) ? "Hash" :
                    rt == TY_RANGE ? "Range" : rt == TY_INT ? "Integer" : rt == TY_STRING ? "String" : NULL;
  return cls && !cplan_builtin_overridden(c, cls, nm);
}

/* an_value_dropped's answer, with the block of an iterator taken to throw
   its value away only when oa_ignores_block_value says the receiver's
   builtin walk does: a program's own `each` may read what its block
   answers (`x = yield; x << "s"`), which an_value_dropped, knowing the
   walk by its name alone, takes as thrown away */
/* A local a `r = yield ...` writes whose reads all throw their value away:
   the yield's answer is dropped too (the same shape an_value_dropped reads,
   with oa_ignores_block_value deciding the inner walk). */
static int oa_yield_write_value_dropped(Compiler *c, int w) {
  const NodeTable *nt = c->nt;
  const char *wn = nt_str(nt, w, "name");
  int si = w >= 0 && w < c->node_cap && c->nscope ? c->nscope[w] : -1;
  if (!wn || si < 0 || si >= c->nscopes) return 0;
  Scope *sc = &c->scopes[si];
  LocalVar *lv = scope_local(sc, wn);
  if (!lv || lv->is_cell || sc->has_env_child || sc->env_host > 0) return 0;   /* (a captured read lives in another scope) */
  for (int wi = comp_lvw_first_sc(c, si, wn); wi >= 0; wi = comp_lvw_next_sc(c, wi)) {
    NodeKind wk = nt_kind(nt, wi);
    if (!nt_is_lvar_write_kind(wk) || c->nscope[wi] != si) continue;
    const char *wni = nt_str(nt, wi, "name");
    if (!wni || !sp_streq(wni, wn)) continue;
    /* an operator or logical assignment reads the old value implicitly */
    if (wk == NK_LocalVariableOperatorWriteNode || wk == NK_LocalVariableOrWriteNode ||
        wk == NK_LocalVariableAndWriteNode) return 0;
  }
  int seen = 0;
  for (int e = comp_vsite_first(c, VS_READ, NK_LocalVariableReadNode, wn, si); e >= 0; e = comp_vsite_next(c, e)) {
    int r = comp_vsite_var(c, e);
    if (r < 0 || r >= c->node_cap || nt_kind(nt, r) != NK_LocalVariableReadNode) continue;
    if (!c->nscope || c->nscope[r] != si) continue;
    const char *rn = nt_str(nt, r, "name");
    if (!rn || !sp_streq(rn, wn)) continue;
    seen = 1;
    if (!oa_value_dropped(c, r)) return 0;
  }
  return seen > 0;
}
int oa_value_dropped(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  VpUp up;
  VpUpKind ended = vp_climb(nt, par, id, AN_DROP_CLIMB, &up);
  if (up.reach) return 0;
  if (ended == VPU_DROPPED || vp_up_loop(nt, &up) >= 0) return 1;
  /* the last statement of the program or of a file it requires: nothing
     reads a file's value */
  if (ended == VPU_ENDED && nt_kind(nt, up.parent) == NK_ProgramNode) return 1;
  if (vp_up_effect_clause(nt, &up)) return 1;
  if (ended == VPU_ENDED && nt_kind(nt, up.parent) == NK_LocalVariableWriteNode &&
      nt_ref(nt, up.parent, "value") == up.node && nt_kind(nt, up.node) == NK_YieldNode &&
      oa_value_dropped(c, up.parent) &&
      oa_yield_write_value_dropped(c, up.parent)) return 1;
  int call = vp_up_block_call(nt, par, &up);
  return call >= 0 && oa_ignores_block_value(c, call);
}

/* walk_disc[id]: a walk's value is thrown away. An object array walk
   narrows only there: `y = a.each { }` or `a.each { break r }` hands the
   array (or the break value) to a consumer typed for the boxed array, which
   the narrowed sp_PtrArray is not (#4879). These statements throw their
   value away: one that another statement follows, a top-level statement,
   the last statement of a loop body, and the last statement of the block
   of a builtin walk that ignores its block's value (oa_ignores_block_value):
   `def walk; @kids.each { |k| k.walk }; end` reads no walk's value. A call
   ending a branch of an if, unless or case whose own value is thrown away
   throws its value away too.

   The last statement of a method is the method's value. This pass finds
   the method names whose value something can read. A call of a name reads
   the value, except a call that walk_disc marks, or a call at the end of a
   method. A call at the end of a method reads the value only when that
   method's own value is read, and so does one whose value is the method's
   answer from further in (ur_value_goes: a branch of a trailing `if`,
   `unless` or `case`, a `return`'s value): `dump!(s) unless off` is
   read only where its method is. Calls are known only by name, so a call of a
   name on any receiver counts. A Symbol, a String given to `send`, a
   `super`, and the getter of `x.m ||= v` also read the value of their
   name. A computed name given to `send` or `method` can read any value.
   A method entered with no call node (oa_entered_unseen) is read too. The
   last statement of each method whose value nothing reads goes into
   walk_disc. */
static int ur_value_goes_ex(Compiler *c, const int *par, int n, int ask_block);
static int oa_at_def_cmp(const void *a, const void *b) {
  int x = ((const OaNamed *)a)->s, y = ((const OaNamed *)b)->s;
  return (x > y) - (x < y);
}
static int oa_walk_disc_all_read(Compiler *c, int nc) {
  const NodeTable *nt = c->nt;
  static const char *const dyn_calls[] = {
    "send", "__send__", "public_send", "method", "public_method", "instance_method" };
  for (size_t di = 0; di < sizeof dyn_calls / sizeof *dyn_calls; di++)
    for (int id = an_calls_named_first(c, dyn_calls[di]); id >= 0; id = an_calls_named_next(id)) {
      if (id >= nc || nt_kind(nt, id) != NK_CallNode) continue;
      int an; const int *av = nt_call_args(nt, id, &an);
      NodeKind ak = an > 0 ? nt_kind(nt, av[0]) : NK_NilNode;
      if (ak != NK_SymbolNode && !(ak == NK_StringNode && nt_str(nt, av[0], "content"))) return 1;
    }
  return 0;
}
static void oa_walk_disc(Compiler *c, unsigned char *flags, int nc) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  NT_FOREACH_KIND(nt, NK_StatementsNode, id) {
    int bn = 0; const int *bl = nt_arr(nt, id, "body", &bn);
    for (int i = 0; i + 1 < bn; i++) if (bl[i] >= 0 && bl[i] < nc) flags[bl[i]] |= OA_WD_YES;
  }
  NT_FOREACH_KIND(nt, NK_ProgramNode, root) {
    int ps = nt_ref(nt, root, "statements");
    int bn = 0; const int *bl = ps >= 0 ? nt_arr(nt, ps, "body", &bn) : NULL;
    for (int i = 0; i < bn; i++) if (bl[i] >= 0 && bl[i] < nc) flags[bl[i]] |= OA_WD_YES;
  }
  { const NodeKind lk[2] = { NK_WhileNode, NK_UntilNode };
    for (int ki = 0; ki < 2; ki++)
      NT_FOREACH_KIND(nt, lk[ki], id) {
        int body = nt_ref(nt, id, "statements");
        if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) continue;
        int bn = 0; const int *bl = nt_arr(nt, body, "body", &bn);
        if (bn > 0 && bl[bn - 1] >= 0 && bl[bn - 1] < nc) flags[bl[bn - 1]] |= OA_WD_YES;
      } }
  { static const char *const walks[] = {
      "each", "each_with_index", "reverse_each", "each_entry", "times", "upto",
      "downto", "each_key", "each_value", "each_pair" };
    for (size_t wi = 0; wi < sizeof walks / sizeof *walks; wi++)
      for (int id = an_calls_named_first(c, walks[wi]); id >= 0; id = an_calls_named_next(id)) {
        if (id >= nc || nt_kind(nt, id) != NK_CallNode) continue;
        int blk = nt_ref(nt, id, "block");
        if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode || !oa_ignores_block_value(c, id)) continue;
        int body = nt_ref(nt, blk, "body");
        if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) continue;
        int bn = 0; const int *bl = nt_arr(nt, body, "body", &bn);
        if (bn > 0 && bl[bn - 1] >= 0 && bl[bn - 1] < nc) flags[bl[bn - 1]] |= OA_WD_YES;
      } }
  /* The lambda desugar_block_capture_wrap wraps a block's body in, called
     at once (`{ |s| ->(__cap_s) { body }.call(s) }`), answers that body's
     last statement as the block's value: where the call's value is thrown
     away, so is the statement's. Wrappers nest, so to a fixpoint over only
     cap_iife lambdas. */
  { int *ci_call = NULL, *ci_last = NULL, nci = 0, cci = 0, fallback = 0;
    NT_FOREACH_KIND(nt, NK_LambdaNode, lam) {
      if (lam >= nc || !nt_int(nt, lam, "cap_iife", 0)) continue;
      int lb = nt_ref(nt, lam, "body");
      if (lb < 0 || nt_kind(nt, lb) != NK_StatementsNode) continue;
      int bn = 0; const int *bl = nt_arr(nt, lb, "body", &bn);
      if (bn <= 0 || bl[bn - 1] < 0 || bl[bn - 1] >= nc) continue;
      if (!par || oa_par_shared(nt, lam)) { fallback = 1; break; }
      int cid = par[lam];
      if (cid >= 0 && cid < nc && nt_kind(nt, cid) == NK_CallNode && nt_ref(nt, cid, "receiver") == lam) {
        if (nci == cci) {
          cci = cci ? cci * 2 : 16;
          ci_call = (int *)sp_xrealloc(ci_call, sizeof(int) * (size_t)cci);
          ci_last = (int *)sp_xrealloc(ci_last, sizeof(int) * (size_t)cci);
        }
        ci_call[nci] = cid; ci_last[nci++] = bl[bn - 1];
      }
    }
    if (fallback) {
      for (int again = 1; again; ) {
        again = 0;
        NT_FOREACH_KIND(nt, NK_CallNode, id) {
          if (id >= nc || !(flags[id] & OA_WD_YES)) continue;
          int lam = nt_ref(nt, id, "receiver");
          if (lam < 0 || nt_kind(nt, lam) != NK_LambdaNode || !nt_int(nt, lam, "cap_iife", 0)) continue;
          int lb = nt_ref(nt, lam, "body");
          if (lb < 0 || nt_kind(nt, lb) != NK_StatementsNode) continue;
          int bn = 0; const int *bl = nt_arr(nt, lb, "body", &bn);
          if (bn > 0 && bl[bn - 1] >= 0 && bl[bn - 1] < nc && !(flags[bl[bn - 1]] & OA_WD_YES)) {
            flags[bl[bn - 1]] |= OA_WD_YES;
            again = 1;
          }
        }
      }
    }
    else if (nci > 0) {
      for (int again = 1; again; ) {
        again = 0;
        for (int i = 0; i < nci; i++) {
          if ((flags[ci_call[i]] & OA_WD_YES) && !(flags[ci_last[i]] & OA_WD_YES)) {
            flags[ci_last[i]] |= OA_WD_YES;
            again = 1;
          }
        }
      }
    }
    free(ci_call); free(ci_last);
  }
  if (oa_walk_disc_all_read(c, nc)) return;
  /* tail[s]: the last statement of method s, or -1 */
  int ns = c->nscopes ? c->nscopes : 1;
  int *tail = (int *)sp_xmalloc(sizeof(int) * (size_t)ns);
  char *is_tail = (char *)sp_xcalloc((size_t)nc, 1);
  for (int s = 0; s < c->nscopes; s++) {
    Scope *sc = &c->scopes[s];
    tail[s] = -1;
    if (sc->def_node < 0 || !sc->name || sc->body < 0) continue;
    int bn = 0; const int *bl = nt_arr(nt, sc->body, "body", &bn);
    if (bn > 0 && bl[bn - 1] >= 0 && bl[bn - 1] < nc) { tail[s] = bl[bn - 1]; is_tail[tail[s]] = 1; }
  }
  ANameHash read; memset(&read, 0, sizeof read);
  /* the calls (and supers) whose value is their method's answer without
     being its last statement: (def node, name), read when a method of that
     def is (OA_READ_METHOD) */
  OaNamed *at_def = NULL; int nat = 0, cat = 0;
  #define OA_READ_OR_DEFER(nm, node) do { \
      const char *_nm = (nm); int _g = par && !nt_safe_nav(nt, (node)) ? ur_value_goes_ex(c, par, (node), 0) : -2; \
      if (_g >= 0 && nt_kind(nt, _g) == NK_DefNode) { \
        SP_VEC_ENSURE(at_def, cat, nat + 1, 16); at_def[nat++] = (OaNamed){ _nm, _g }; \
      } else if (!anh_has(&read, _nm)) anh_add(&read, _nm); } while (0)
  /* (a Symbol that names an attribute an attr_reader / attr_writer /
     attr_accessor declares defines the reader, it reads nothing: counted
     as a read of the name, `attr_reader :amount` kept a class method
     `Fn.amount` read, and the Array its tail walked boxed, #10700; nor does
     one no by-name site runs, an_name_run_spelled: `p :add` and a Hash key
     `add:` kept `add` read, and the declared Array its tail pushed to boxed) */
  NT_FOREACH_KIND(nt, NK_SymbolNode, id) {
    if (id >= nc) break;
    const char *mn = nt_str(nt, id, "value");
    int pa = par ? par[id] : -1;
    int call = pa >= 0 && nt_kind(nt, pa) == NK_ArgumentsNode && par[pa] >= 0 ? par[pa] : -1;
    const char *cn = call >= 0 && nt_kind(nt, call) == NK_CallNode ? nt_str(nt, call, "name") : NULL;
    if (cn && nt_ref(nt, call, "receiver") < 0 && (is_attr_decl_reader(cn) || is_attr_decl_writer(cn))) mn = NULL;
    if (mn && !anh_has(&read, mn) && an_name_run_spelled(c, mn)) anh_add(&read, mn);
  }
  { const NodeKind sk[2] = { NK_SuperNode, NK_ForwardingSuperNode };
    for (int ki = 0; ki < 2; ki++)
      NT_FOREACH_KIND(nt, sk[ki], id) {
        if (id >= nc) break;
        if (!(flags[id] & OA_WD_YES) && !is_tail[id] && !oa_value_dropped(c, id)) {
          Scope *ssc = comp_scope_of(c, id);
          const char *mn = ssc ? ssc->name : NULL;
          if (mn) OA_READ_OR_DEFER(mn, id);
        }
      } }
  { const NodeKind cwk[3] = { NK_CallOrWriteNode, NK_CallAndWriteNode, NK_CallOperatorWriteNode };
    for (int ki = 0; ki < 3; ki++)
      NT_FOREACH_KIND(nt, cwk[ki], id) {
        if (id >= nc) break;
        const char *mn = nt_str(nt, id, "name");
        if (mn && !anh_has(&read, mn)) anh_add(&read, mn);
      } }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    if (id >= nc) break;
    const char *cn = nt_str(nt, id, "name");
    if (cn && (is_send_family(cn) ||
               sp_streq(cn, "method") || sp_streq(cn, "public_method") || sp_streq(cn, "instance_method"))) {
      int an; const int *av = nt_call_args(nt, id, &an);
      NodeKind ak = an > 0 ? nt_kind(nt, av[0]) : NK_NilNode;
      if (ak == NK_StringNode && nt_str(nt, av[0], "content")) {
        const char *sn = nt_str(nt, av[0], "content");
        if (!anh_has(&read, sn)) anh_add(&read, sn);
      }
    }
    if (!(flags[id] & OA_WD_YES) && !is_tail[id] && !oa_value_dropped(c, id) && cn && !anh_has(&read, cn))
      OA_READ_OR_DEFER(cn, id);
  }
  #undef OA_READ_OR_DEFER
  /* (sorted by def node, as OaNamed.s holds it) */
  if (nat > 1) qsort(at_def, (size_t)nat, sizeof *at_def, oa_at_def_cmp);
  /* a method answers to its own name, and to the name of its def: a copy
     (an include's shadow, a proc-form clone) has a name no call spells */
  OaNamed *named = (OaNamed *)sp_xmalloc(sizeof(OaNamed) * (size_t)ns * 2);
  int nnamed = 0;
  for (int s = 0; s < c->nscopes; s++) {
    if (tail[s] < 0) continue;
    named[nnamed++] = (OaNamed){ c->scopes[s].name, s };
    const char *dn = nt_str(nt, c->scopes[s].def_node, "name");
    if (dn && !sp_streq(dn, c->scopes[s].name)) named[nnamed++] = (OaNamed){ dn, s };
  }
  qsort(named, (size_t)nnamed, sizeof *named, oa_named_cmp);
  /* m_read[s]: something reads method s's value. read.key is the worklist:
     a method read through a name adds its tail call's name at the end, and
     a tail `super` the method's own name (the super method answers to it) */
  char *m_read = (char *)calloc((size_t)ns, 1);
  #define OA_READ_METHOD(sx) do { int _s = (sx); if (!m_read[_s]) { m_read[_s] = 1; int _t = tail[_s]; \
      NodeKind _tk = nt_kind(nt, _t); \
      const char *_cn = (flags[_t] & OA_WD_YES) ? NULL : _tk == NK_CallNode ? nt_str(nt, _t, "name") : \
                        nt_is_super_kind(_tk) ? c->scopes[_s].name : NULL; \
      if (_cn && !anh_has(&read, _cn)) anh_add(&read, _cn); \
      int _d = c->scopes[_s].def_node, _lo = 0, _hi = nat; \
      while (_lo < _hi) { int _m = (_lo + _hi) / 2; if (at_def[_m].s < _d) _lo = _m + 1; else _hi = _m; } \
      for (int _j = _lo; _j < nat && at_def[_j].s == _d; _j++) \
        if (!anh_has(&read, at_def[_j].nm)) anh_add(&read, at_def[_j].nm); } } while (0)
  { char *owned = (char *)sp_xcalloc((size_t)nt->count + 1, 1);
    for (int k = 0; k < c->nscopes; k++)
      if (tail[k] >= 0 && c->scopes[k].def_node >= 0 && c->scopes[k].def_node < nt->count) owned[c->scopes[k].def_node] = 1;
    for (int i = 0; i < nat; i++)
      if (!owned[at_def[i].s] && !anh_has(&read, at_def[i].nm)) anh_add(&read, at_def[i].nm);
    free(owned); }
  for (int s = 0; s < c->nscopes; s++)
    if (tail[s] >= 0 && oa_entered_unseen(&c->scopes[s])) OA_READ_METHOD(s);
  for (int i = 0; i < read.n; i++) {
    int lo = 0, hi = nnamed;
    while (lo < hi) { int mid = (lo + hi) / 2; if (strcmp(named[mid].nm, read.key[i]) < 0) lo = mid + 1; else hi = mid; }
    for (int j = lo; j < nnamed && sp_streq(named[j].nm, read.key[i]); j++) OA_READ_METHOD(named[j].s);
  }
  #undef OA_READ_METHOD
  /* a tail node two methods share is read when either method is read */
  char *tail_read = (char *)sp_xcalloc((size_t)nc, 1);
  for (int s = 0; s < c->nscopes; s++) if (tail[s] >= 0 && m_read[s]) tail_read[tail[s]] = 1;
  for (int s = 0; s < c->nscopes; s++)
    if (tail[s] >= 0 && !tail_read[tail[s]]) flags[tail[s]] |= OA_WD_YES;
  anh_free(&read);
  free(named); free(m_read); free(tail_read); free(is_tail); free(tail); free(at_def);
}

/* Where node n's value goes, for an_unread_returns: UR_DROP where it is
   thrown away, a def node where it is that def's answer (the body's value,
   or a `return`'s), UR_READ anywhere else. Climbs only through the nodes
   the C emits as statements whatever their value: a statement, a branch of
   an `if` / `unless` / `case`, a `begin` with no rescue, a loop body, the
   def's body and the program's; and the body of a literal block whose
   answers Ruby throws away (an_block_value_dropped: `n.times { |i| record(i) }`),
   where a C that holds the answer (a proc's slot) takes nil for a void
   call's (emit_tail_value). A parenthesized expression's value and a
   rescue's count as read (an_value_dropped says what Ruby discards, not
   what the C does). */
enum { UR_READ = -2, UR_DROP = -1 };
static int ur_value_goes_ex(Compiler *c, const int *par, int n, int ask_block) {
  const NodeTable *nt = c->nt;
  int jump = 0;   /* (climbing from a `return`: its value is the def's wherever it stands) */
  { int a = par[n], r = a >= 0 ? par[a] : -1, na = 0;
    if (a >= 0 && nt_kind(nt, a) == NK_ArgumentsNode && r >= 0 && nt_kind(nt, r) == NK_ReturnNode &&
        nt_arr(nt, a, "arguments", &na) && na == 1)
      n = r, jump = 1; }
  for (int p = par[n]; p >= 0; n = p, p = par[n]) {
    /* (a node two parents hold: par names one of them, and the other may
       read it; the fixpoint's pass trusts no climb through one) */
    if (!ask_block && oa_par_shared(nt, n)) return UR_READ;
    switch (nt_kind(nt, p)) {
      case NK_StatementsNode: {
        int nb = 0; const int *b = nt_arr(nt, p, "body", &nb);
        if (!jump && (nb < 1 || b[nb - 1] != n)) return UR_DROP;
        break;
      }
      case NK_IfNode: case NK_UnlessNode: case NK_WhileNode: case NK_UntilNode:
        if (nt_ref(nt, p, "predicate") == n) return UR_READ;
        if (!jump && (nt_kind(nt, p) == NK_WhileNode || nt_kind(nt, p) == NK_UntilNode)) return UR_DROP;
        break;
      case NK_ElseNode: break;
      /* (a `case`'s branch: its subject, `when` values and patterns are read) */
      case NK_WhenNode: case NK_InNode:
        if (nt_ref(nt, p, "statements") != n) return UR_READ;
        break;
      case NK_CaseNode: case NK_CaseMatchNode:
        if (nt_ref(nt, p, "else_clause") != n && nt_kind(nt, n) != NK_WhenNode && nt_kind(nt, n) != NK_InNode)
          return UR_READ;
        break;
      case NK_BeginNode:
        if (nt_ref(nt, p, "statements") != n || nt_ref(nt, p, "rescue_clause") >= 0 ||
            nt_ref(nt, p, "else_clause") >= 0 || nt_ref(nt, p, "ensure_clause") >= 0)
          return UR_READ;
        break;
      case NK_DefNode: return nt_ref(nt, p, "body") == n ? p : UR_READ;
      case NK_BlockNode: {
        int bc = par[p];
        if (jump || nt_ref(nt, p, "body") != n || bc < 0 || nt_kind(nt, bc) != NK_CallNode || nt_ref(nt, bc, "block") != p)
          return UR_READ;
        return ask_block && an_block_value_dropped(c, bc) ? UR_DROP : UR_READ;
      }
      case NK_ProgramNode: return jump ? UR_READ : UR_DROP;
      default: return UR_READ;
    }
  }
  return UR_READ;
}
/* (ask_block 0: a block's answers are taken as read, without asking the
   types an_block_value_dropped does, and so is a value climbing through a
   node two parents hold: for a pass inside the fixpoint (oa_walk_disc),
   where a type asked early is kept, and which wants only whether the value
   is its def's) */
static int ur_value_goes(Compiler *c, const int *par, int n) { return ur_value_goes_ex(c, par, n, 1); }
/* The name of the method a `super` at node sup reads: its def's, NULL
   where a block that may run under another self or as another method
   (is_block_self_call: define_method, a class_eval, an instance_eval, a
   class builder) or a lambda stands between. A copy of a method's body a
   pass made (a proc form, make_yield_proc_forms; a type clone) hangs from
   no def: its root is the body of the copy's scope (body_scope: the root's
   scope + 1), whose def names the method the super reads. */
static const char *ur_super_name(Compiler *c, const int *par, const int *body_scope, int sup) {
  const NodeTable *nt = c->nt;
  int root = sup;
  for (int q = par[sup]; q >= 0; root = q, q = par[q]) {
    NodeKind k = nt_kind(nt, q);
    if (k == NK_DefNode) return nt_str(nt, q, "name");
    if (k == NK_BlockNode) {
      int bc = par[q], rv = bc >= 0 && nt_kind(nt, bc) == NK_CallNode ? nt_ref(nt, bc, "receiver") : -1;
      const char *bn = bc >= 0 && nt_kind(nt, bc) == NK_CallNode ? nt_str(nt, bc, "name") : NULL;
      const char *rn = rv >= 0 && nt_kind(nt, rv) == NK_ConstantReadNode ? nt_str(nt, rv, "name") : NULL;
      if (!bn || is_block_self_call(rn, bn)) return NULL;
    }
    else if (k == NK_LambdaNode || nt_is_scope_owner_kind(k)) return NULL;
  }
  int bs = body_scope && root >= 0 && root < nt->count ? body_scope[root] - 1 : -1;
  return bs > 0 && c->scopes[bs].def_node >= 0 && nt_kind(nt, c->scopes[bs].def_node) == NK_DefNode
             ? nt_str(nt, c->scopes[bs].def_node, "name") : NULL;
}
/* May an_unread_returns make method s void: a def the program wrote in its
   own files (not the prelude's, nor one a pass made, which code the passes
   write may enter with no call of its name: a Method of a builtin's
   adapter, the `__mm name` wrapper a Method of a method_missing name
   captures), under the name it gave it, that no version entry, guard or
   hidden copy stands in for? (The versions of a name, Scope.versioned,
   keep the name.) And one only the program's own calls enter: not a
   method of a core class or of a class under one, nor an instance method
   of a module, which a core class may mix in (the C dispatch over a
   builtin value calls it with no call node: a nullable Integer's
   `x.word` runs NilClass#word), nor one named as a core method, which a
   builtin may call on any object (`format("%f", v)` calls v.to_f, `puts`
   to a $stdout of the program's calls its write) -- but a class method of
   such a name (`Runner.run`, named as Thread#run) whose class or module the
   reachability walk sees no code hold as a value (no_class_value): no
   builtin is handed it, so only code that names the method runs it, whose
   reads an_unread_returns sees. (That walk misses the class an exception's
   `receiver` answers, so a name a builtin does call back,
   ic_core_callback, keeps its value all the same.)
   `held` asks less: may no code hold the value, whatever its C is? Then a
   core method's name reads it only where a builtin does call that name back. */
static int ur_voidable(Compiler *c, const Scope *s, int held) {
  const NodeTable *nt = c->nt;
  if (!s->name || s->def_node < 0 || nt_kind(nt, s->def_node) != NK_DefNode) return 0;
  char how = 0; int a = 0, k = 0; unsigned pass = 0;
  if (nt_int(nt, s->def_node, "node_bi", 0) || !an_written_call(c, s->def_node) ||
      nt_origin(nt, s->def_node, &how, &a, &pass, &k) >= 0)
    return 0;
  const ClassInfo *ci = s->class_id >= 0 && s->class_id < c->nclasses ? &c->classes[s->class_id] : NULL;
  if (core_method_name_any(s->name) &&
      !((held || (s->is_cmethod && ci && ci->no_class_value)) && !ic_core_callback(s->name, 0) && !ic_core_callback(s->name, 1)))
    return 0;
  if (ci && ((ci->name && builtin_class_id(ci->name) != 0) || class_builtin_parent(c, s->class_id) != -116 ||
             (!s->is_cmethod && comp_class_is_module(c, ci))))
    return 0;
  /* (a proc form, a lowered yield and an extension's entry are entered
     unseen: oa_entered_unseen). A declared container return that only the
     run time can confirm (ret_rbs_cont) is read by its check: a value that
     breaks the declaration raises TypeError whether or not a caller keeps
     it. */
  return !s->unwritten && s->shadow == SHADOW_NONE && s->entry == ENTRY_NONE && !s->mixin_guarded &&
         !s->ret_rbs_cont && !scope_is_initialize(s);
}
/* Reads the names of the methods CRuby calls with no call node of the
   program's (implicit_calls.h): a syntax row's (an interpolation's to_s, an
   uncaught exception's message) or a builtin's callback (sort's <=>, the
   write of an IO a puts is handed), on an operand that may hold one of the
   program's objects. Answers 1 where a builtin call may call anything. */
static int ur_read_implied(Compiler *c, ANameHash *read) {
  const NodeTable *nt = c->nt;
  IcCall buf[64], *calls = buf;
  for (int id = 0; id < nt->count; id++) {
    int k = ic_node_calls(c, id, buf, 64);
    if (k == 0) continue;
    if (k == IC_ANY) return 1;
    if (k > 64) {
      calls = sp_xmalloc(sizeof *calls * (size_t)k);
      ic_node_calls(c, id, calls, k);
    }
    for (int i = 0; i < k; i++) {
      if (calls[i].name && !anh_has(read, calls[i].name) && ic_operand_may_hold(c, &calls[i])) anh_add(read, calls[i].name);
    }
    if (calls != buf) { free(calls); calls = buf; }
  }
  return 0;
}
/* (def node, node, name): a call or super, node, of that name is the def's
   answer */
typedef struct { int def, id; const char *nm; } UrTail;
static int ur_tail_cmp(const void *a, const void *b) {
  int x = ((const UrTail *)a)->def, y = ((const UrTail *)b)->def;
  return x < y ? -1 : x > y;
}
/* a named entry with a key: its method's class or def node */
typedef struct { const char *nm; int key, s; } UrKeyed;
static int ur_keyed_cmp(const void *a, const void *b) {
  const UrKeyed *x = a, *y = b;
  int d = strcmp(x->nm, y->nm);
  return d ? d : x->key < y->key ? -1 : x->key > y->key;
}
/* the entries [*lo, *hi) of a by name and key (key INT_MIN: the name's) */
static void ur_keyed_range(const UrKeyed *a, int n, const char *nm, int key, int *lo, int *hi) {
  int l = 0, h = n;
  while (l < h) { int m = (l + h) / 2; int d = strcmp(a[m].nm, nm); if (d < 0 || (d == 0 && key != INT_MIN && a[m].key < key)) l = m + 1; else h = m; }
  *lo = l; h = n;
  while (l < h) { int m = (l + h) / 2; int d = strcmp(a[m].nm, nm); if (d < 0 || (d == 0 && (key == INT_MIN || a[m].key <= key))) l = m + 1; else h = m; }
  *hi = l;
}
/* the entries [*lo, *hi) of a sorted OaNamed array with the name nm */
static void ur_named_range(const OaNamed *a, int n, const char *nm, int *lo, int *hi) {
  int l = 0, h = n;
  while (l < h) { int m = (l + h) / 2; if (strcmp(a[m].nm, nm) < 0) l = m + 1; else h = m; }
  *lo = l; h = n;
  while (l < h) { int m = (l + h) / 2; if (strcmp(a[m].nm, nm) <= 0) l = m + 1; else h = m; }
  *hi = l;
}
/* an_unread_returns' reads: the names read, the methods read, and those
   whose own reads (the calls they answer with) are still to follow */
typedef struct {
  Compiler *c;
  ANameHash names;
  const OaNamed *named; int nnamed;   /* each name a method answers to, sorted */
  const UrTail *tl; int ntl;          /* the tails, sorted by def */
  char *m_read;
  int *todo; int ntodo, ctodo;
  /* each named entry by (name, class) and by (name, def node), the entries
     of a class cplan_value_reach_open marks (or of none) by name, and the
     scratch cplan_value_reach_classes marks a call's classes in */
  const UrKeyed *byc, *byd; int nkeyed;
  const OaNamed *open; int nopen;
  unsigned char *rel; int *rlist;
} UrReads;
static void ur_read_method(UrReads *r, int s) {
  if (r->m_read[s]) return;
  r->m_read[s] = 1;
  SP_VEC_ENSURE(r->todo, r->ctodo, r->ntodo + 1, 64);
  r->todo[r->ntodo++] = s;
}
/* every method of the name nm, whatever its class: a read the call plan
   cannot bind */
static void ur_read_name(UrReads *r, const char *nm) {
  if (!nm || anh_has(&r->names, nm)) return;
  anh_add(&r->names, nm);
  int lo = 0, hi = r->nnamed;
  while (lo < hi) { int mid = (lo + hi) / 2; if (strcmp(r->named[mid].nm, nm) < 0) lo = mid + 1; else hi = mid; }
  for (int j = lo; j < r->nnamed && sp_streq(r->named[j].nm, nm); j++) ur_read_method(r, r->named[j].s);
}
/* (the call id may run method s and its value is read) */
static void ur_ask(UrReads *r, int id, int s, CplanValueArms *arms) {
  NT_WORK();
  if (!r->m_read[s] && cplan_value_may_reach(r->c, id, s, arms)) ur_read_method(r, s);
}
/* The methods whose value the call or super `id` is: every method of its
   name (nm) but, for a call, those its receiver's class facts prove it
   cannot run (cplan_value_may_reach), so `outputs = Decision.emit(...)`
   reads Decision.emit and not Columns#emit */
static void ur_read_call(UrReads *r, int id, const char *nm) {
  if (!nm || anh_has(&r->names, nm)) return;
  if (nt_kind(r->c->nt, id) != NK_CallNode) { ur_read_name(r, nm); return; }
  int lo, hi, nl = 0;
  ur_named_range(r->named, r->nnamed, nm, &lo, &hi);
  CplanValueArms arms = { .call = -1 };
  /* (a name many methods answer to: only those of the classes the call's
     receiver relates to, of the classes any call keeps, and its arms are
     asked, cplan_value_reach_classes; one method per call site asked of
     every method of the name grew as their product) */
  if (hi - lo > 8 && cplan_value_reach_classes(r->c, id, r->rel, r->rlist, &nl, &arms)) {
    int a, b;
    for (int i = 0; i < nl; i++) {
      int k = r->rlist[i];
      r->rel[k] = 0;
      ur_keyed_range(r->byc, r->nkeyed, nm, k, &a, &b);
      for (int j = a; j < b; j++) ur_ask(r, id, r->byc[j].s, &arms);
    }
    ur_named_range(r->open, r->nopen, nm, &a, &b);
    for (int j = a; j < b; j++) ur_ask(r, id, r->open[j].s, &arms);
    for (int t = 0; t < arms.n; t++) {
      int s = arms.tg[t];
      if (s <= 0 || s >= r->c->nscopes) continue;
      ur_keyed_range(r->byc, r->nkeyed, nm, r->c->scopes[s].class_id, &a, &b);
      for (int j = a; j < b; j++) if (r->byc[j].s == s) ur_ask(r, id, s, &arms);
    }
    return;
  }
  for (int j = lo; j < hi; j++) ur_ask(r, id, r->named[j].s, &arms);
}/* A read method s: the methods its C stands for, the ones sharing its def
   (an alias's, a copy's) or its names in its class (a version's dispatcher,
   the versions it enters), the one a hidden copy stands for, by name, and
   the calls s answers with. */
static void ur_follow(UrReads *r, int s) {
  Compiler *c = r->c;
  const NodeTable *nt = c->nt;
  const Scope *sc = &c->scopes[s];
  const char *nms[2] = { sc->name, nt_str(nt, sc->def_node, "name") };
  for (int k = 0; k < 2; k++) {
    if (!nms[k] || (k == 1 && nms[0] && sp_streq(nms[0], nms[1]))) continue;
    /* (the methods of the name in s's class, on its side, and those of its
       def: the entries keyed so, not every method of the name) */
    int lo, hi;
    ur_keyed_range(r->byc, r->nkeyed, nms[k], sc->class_id, &lo, &hi);
    for (int j = lo; j < hi; j++)
      if (c->scopes[r->byc[j].s].is_cmethod == sc->is_cmethod) ur_read_method(r, r->byc[j].s);
    ur_keyed_range(r->byd, r->nkeyed, nms[k], sc->def_node, &lo, &hi);
    for (int j = lo; j < hi; j++) ur_read_method(r, r->byd[j].s);
  }
  ur_read_name(r, sc->shadow_user);
  int lo = 0, hi = r->ntl;
  while (lo < hi) { int m = (lo + hi) / 2; if (r->tl[m].def < sc->def_node) lo = m + 1; else hi = m; }
  for (int j = lo; j < r->ntl && r->tl[j].def == sc->def_node; j++) ur_read_call(r, r->tl[j].id, r->tl[j].nm);
}
/* Marks each method whose value nothing reads (Scope.ret_unread), so that it
   is a void C function (repr_method_ret_ty) and a body that ends in a
   conditional, an early `return` or a block call needs no trailing `nil`
   or `0` to keep its return from boxing. On the settled types, after every
   pass that makes calls. A method is read by a call whose value is not
   thrown away where the C throws it away too (ur_value_goes: a statement,
   not a block's answer): every method of its name, as oa_walk_disc reads
   it, but those its receiver's class facts prove it cannot run
   (cplan_value_may_reach). A call that is only the answer of another
   method is read when that method is. A method is read by name, whatever
   the receiver, by a `super`; by the getter of `x.m ||= v`; by a Symbol a
   by-name site may run (an_name_run_spelled); or by the runtime, which
   enters some methods with no call node (an extension's entry, a protocol
   name such as to_s or each, an operator, a setter, a callback of a
   builtin, ur_read_implied). A program that names methods by computed
   names or loads a C extension reads every method. A method this cannot
   make void (ur_voidable) keeps its value, so it counts as read; ahead of
   those that only the C keeps, what is unread so far is a value no code
   holds (Scope.ret_unheld). */
void an_unread_returns(Compiler *c) {
  const NodeTable *nt = c->nt;
  /* (ur_read_implied reads the implied calls of the reach compute_reachable
     settled last, c->ic: none, and nothing is known of them) */
  if (c->names_by_value || elab_runs_unseen(c) || c->n_cext_extensions || !c->ic) return;
  const int *par = comp_parent_map(c);
  if (!par || c->nscopes <= 1) return;
  UrReads r; memset(&r, 0, sizeof r);
  r.c = c;
  ANameHash implied; memset(&implied, 0, sizeof implied);
  int all = ur_read_implied(c, &implied);
  /* the method scopes whose body hangs from no node: a pass's copy */
  int *body_scope = sp_xcalloc((size_t)(nt->count > 0 ? nt->count : 1), sizeof *body_scope);
  for (int s = 1; s < c->nscopes; s++) {
    int b = c->scopes[s].body;
    if (b >= 0 && b < nt->count && par[b] < 0 && c->scopes[s].def_node >= 0) body_scope[b] = s + 1;
  }
  UrTail *tl = NULL; int ntl = 0, ctl = 0;
  int *rc = NULL; int nrc = 0, crc = 0;   /* the calls whose value is kept */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm) continue;
    /* (a `&.` call's C is its nil-or-value wherever it stands) */
    int to = nt_safe_nav(nt, id) ? UR_READ : ur_value_goes(c, par, id);
    if (to == UR_DROP) continue;
    if (to == UR_READ) { SP_VEC_ENSURE(rc, crc, nrc + 1, 64); rc[nrc++] = id; continue; }
    SP_VEC_ENSURE(tl, ctl, ntl + 1, 64);
    tl[ntl++] = (UrTail){ to, id, nm };
  }
  { const NodeKind sk[2] = { NK_SuperNode, NK_ForwardingSuperNode };
    for (int ki = 0; ki < 2 && !all; ki++)
      NT_FOREACH_KIND(nt, sk[ki], id) {
        if (all) break;
        const char *nm = ur_super_name(c, par, body_scope, id);
        if (!nm) { all = 1; break; }
        int to = ur_value_goes(c, par, id);
        if (to == UR_DROP) continue;
        if (to == UR_READ) { SP_VEC_ENSURE(rc, crc, nrc + 1, 64); rc[nrc++] = id; continue; }
        SP_VEC_ENSURE(tl, ctl, ntl + 1, 64);
        tl[ntl++] = (UrTail){ to, id, nm };
      } }
  if (all) { anh_free(&implied); free(tl); free(rc); free(body_scope); return; }
  if (ntl > 1) qsort(tl, (size_t)ntl, sizeof *tl, ur_tail_cmp);
  /* each name a method answers to: its own, its def's, the one a hidden copy stands for */
  int ns = c->nscopes;
  OaNamed *named = (OaNamed *)sp_xmalloc(sizeof(OaNamed) * (size_t)ns * 3);
  int nnamed = 0;
  for (int s = 1; s < ns; s++) {
    const Scope *sc = &c->scopes[s];
    if (!sc->name || sc->def_node < 0) continue;
    named[nnamed++] = (OaNamed){ sc->name, s };
    const char *dn = nt_str(nt, sc->def_node, "name");
    if (dn && !sp_streq(dn, sc->name)) named[nnamed++] = (OaNamed){ dn, s };
    if (sc->shadow_user && !sp_streq(sc->shadow_user, sc->name)) named[nnamed++] = (OaNamed){ sc->shadow_user, s };
  }
  qsort(named, (size_t)nnamed, sizeof *named, oa_named_cmp);
  r.named = named; r.nnamed = nnamed; r.tl = tl; r.ntl = ntl;
  r.m_read = (char *)sp_xcalloc((size_t)ns, 1);
  UrKeyed *byc = sp_xmalloc(sizeof(UrKeyed) * ((size_t)nnamed + 1)), *byd = sp_xmalloc(sizeof(UrKeyed) * ((size_t)nnamed + 1));
  OaNamed *opn = sp_xmalloc(sizeof(OaNamed) * ((size_t)nnamed + 1));
  unsigned char *open = sp_xcalloc((size_t)c->nclasses + 1, 1);
  cplan_value_reach_open(c, open);
  int nopen = 0;
  for (int i = 0; i < nnamed; i++) {
    const Scope *sc = &c->scopes[named[i].s];
    byc[i] = (UrKeyed){ named[i].nm, sc->class_id, named[i].s };
    byd[i] = (UrKeyed){ named[i].nm, sc->def_node, named[i].s };
    if (sc->class_id < 0 || sc->class_id >= c->nclasses || open[sc->class_id]) opn[nopen++] = named[i];
  }
  qsort(byc, (size_t)nnamed, sizeof *byc, ur_keyed_cmp);
  qsort(byd, (size_t)nnamed, sizeof *byd, ur_keyed_cmp);
  r.byc = byc; r.byd = byd; r.nkeyed = nnamed; r.open = opn; r.nopen = nopen;
  r.rel = sp_xcalloc((size_t)c->nclasses + 1, 1);
  r.rlist = sp_xmalloc(sizeof(int) * ((size_t)c->nclasses + 1));
  /* the names the runtime reads: every method of each */
  for (int i = 0; i < implied.n; i++) ur_read_name(&r, implied.key[i]);
  anh_free(&implied);
  { const NodeKind cwk[3] = { NK_CallOrWriteNode, NK_CallAndWriteNode, NK_CallOperatorWriteNode };
    for (int ki = 0; ki < 3; ki++) NT_FOREACH_KIND(nt, cwk[ki], id) ur_read_name(&r, nt_str(nt, id, "name")); }
  for (int i = 0; i < nrc; i++)
    ur_read_call(&r, rc[i], nt_kind(nt, rc[i]) == NK_CallNode ? nt_str(nt, rc[i], "name") : ur_super_name(c, par, body_scope, rc[i]));
  for (int held = 1; held >= 0; held--) {
    for (int s = 1; s < ns; s++) {
      const Scope *sc = &c->scopes[s];
      if (!sc->name || sc->def_node < 0) continue;
      /* (an initialize answers nothing, method_is_void, unless a super reads
         it, Scope.init_value: the calls it ends in are not read through it) */
      int quiet_init = scope_is_initialize(sc) && !sc->init_value;
      if (an_name_run_spelled(c, sc->name) || an_name_run_spelled(c, nt_str(nt, sc->def_node, "name")) ||
          (sc->shadow_user && an_name_run_spelled(c, sc->shadow_user)) ||
          (!quiet_init && (!ur_voidable(c, sc, held) || oa_entered_unseen(sc) || bw_entered_unseen(sc))))
        ur_read_method(&r, s);
    }
    while (r.ntodo > 0) ur_follow(&r, r.todo[--r.ntodo]);
    for (int s = 1; s < ns; s++) {
      if (!c->scopes[s].name || c->scopes[s].def_node < 0 || r.m_read[s]) continue;
      if (held) c->scopes[s].ret_unheld = 1;
      else c->scopes[s].ret_unread = 1;
    }
  }
  anh_free(&r.names);
  free(named); free(r.m_read); free(r.todo); free(tl); free(rc); free(body_scope);
  free(byc); free(byd); free(opn); free(open); free(r.rel); free(r.rlist);
}

/* A table whose row kind comes from a nested Array seed
   builds its empty rows at the seed's kind (narrow_object_arrays, #4484),
   but an element of a `[[], []]` literal may already want a poly array:
   widen_nested_literals takes it boxed when a push into the row comes
   before the row has a kind. The seed is that kind, and the literal is
   built at it (oa_mark_seed_row), as the rows of `Array.new(n) { [] }` are:
   a push into it converts its value (an Integer into a Float row) or is
   refused, and a row held in a local or passed on is the seed's to type.
   A row another producer gave a typed kind of its own keeps the table the
   poly array its rows are, before any row is built, instead of reading a
   row of one kind back as the other. */
static void oa_seeded_literal_rows(Compiler *c, OAS *sl, int n) {
  for (int i = 0; i < n; i++) {
    if (oa_uf_find(sl, i) != i || !OA_CLS_IS_NESTED(sl[i].cls)) continue;
    if (!c->arr_want || !sl[i].seeded) continue;
    /* only a table that narrows builds rows: one the pass keeps boxed (dead,
       or a remove, a comparison or a boxed row, as narrow_object_arrays
       checks) keeps its rows boxed */
    if (!sl[i].alive || sl[i].needs_cmp || sl[i].removes || sl[i].poly_elem) continue;
    TyKind rk = oa_row_kind(sl[i].cls);
    for (const OaInput *e = sl[i].rows; e && sl[i].cls != -1; e = e->next) {
      int lit = e->node;
      if (lit >= c->node_cap) continue;
      TyKind w = c->arr_want[lit];
      if (w != TY_UNKNOWN && w != rk && w != TY_POLY_ARRAY) sl[i].cls = -1;
    }
    for (const OaInput *e = sl[i].rows; e && sl[i].cls != -1; e = e->next) {
      int lit = e->node;
      if (lit < c->node_cap && c->arr_want[lit] == TY_POLY_ARRAY) { comp_set_arr_want(c, lit, rk); oa_mark_seed_row(lit); }
    }
  }
}

/* The kind of rows of a table that the receiver `recv` of a walk taking each
   row apart builds on the spot: a literal (`[[1, 2], [3, 4]].each { |x, y| }`)
   or a map (`(0...n).map { |k| [k, k] }.each { |x, y| }`) of Integer or
   Float rows. Answers OA_CLS_IA / OA_CLS_FA, or -1 for anything else. */
static int oa_walked_table_kind(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, recv) == NK_ArrayNode) {
    int en = 0; const int *el = nt_arr(nt, recv, "elements", &en);
    int cls = -1;
    /* an empty row (`[]`, `Array.new`) has no kind of its own and is built
       boxed, whatever kind it reads as */
    for (int e = 0; e < en; e++)
      cls = oa_cls_join(c, cls, nt_kind(nt, el[e]) == NK_SplatNode || node_is_empty_container(c, el[e])
                             ? -2 : oa_obj_class_of(c, el[e]));
    return OA_CLS_IS_NESTED(cls) ? cls : -1;
  }
  const char *nm = nt_kind(nt, recv) == NK_CallNode ? nt_str(nt, recv, "name") : NULL;
  int blk = nm ? nt_ref(nt, recv, "block") : -1, mrecv = nm ? nt_ref(nt, recv, "receiver") : -1;
  if (!nm || !is_map_alias(nm) || nt_ref(nt, recv, "arguments") >= 0 || blk < 0 ||
      nt_kind(nt, blk) != NK_BlockNode || mrecv < 0) return -1;
  TyKind mt = infer_type(c, mrecv);
  if (!ty_is_array(mt) && mt != TY_RANGE) return -1;
  int body = nt_ref(nt, blk, "body"), bn = 0;
  const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  return oa_map_row_evidence(c, blk, bn > 0 ? bb[bn - 1] : -1);
}

/* Such a table is held by no slot, so the slots never see it. Its one use
   is the walk, which reads each row's elements and hands no row on, so it
   is built in place as the table (arr_want), as the map a narrowed slot
   takes is. An each answers its receiver, so it qualifies only where its
   value is thrown away. The tables stamped last round are kept, so a
   round that stamps the same ones again reports no change; one that stops
   qualifying gets its want back. Answers whether the set changed. */
static int oa_stamp_walked_tables(Compiler *c) {
  const NodeTable *nt = c->nt;
  if (!c->arr_want) return 0;
  int n = 0, cap = 0, changed = 0;
  int *node = NULL; TyKind *kind = NULL;
  /* nested_row_iter_call only returns ROW_WALK_SPLITS for each/map/collect,
     and oa_walked_table_kind only matches ArrayNode or map/collect CallNode. */
  static const char *const wnames[3] = { "each", "map", "collect" };
  for (int wi = 0; wi < 3; wi++)
    for (int id = an_calls_named_first(c, wnames[wi]); id >= 0; id = an_calls_named_next(id)) {
      if (nt_kind(nt, id) != NK_CallNode) continue;
      int recv = nt_ref(nt, id, "receiver");
      if (recv < 0 || recv >= c->node_cap) continue;
      NodeKind rk = nt_kind(nt, recv);
      if (rk != NK_ArrayNode && rk != NK_CallNode) continue;
      if (nested_row_iter_call(c, id) != ROW_WALK_SPLITS) continue;
      if (wi == 0 && !oa_value_dropped(c, id)) continue;
      int rows = oa_walked_table_kind(c, recv);
      if (!OA_CLS_IS_NESTED(rows)) continue;
      TyKind k = oa_table_kind(rows);
      if (c->arr_want[recv] != TY_UNKNOWN && c->arr_want[recv] != k) continue;   /* another producer's */
      if (n == cap) {
        cap = cap ? cap * 2 : 16;
        node = sp_xrealloc(node, sizeof(int) * (size_t)cap);
        kind = sp_xrealloc(kind, sizeof(TyKind) * (size_t)cap);
      }
      node[n] = recv; kind[n++] = k;
    }
  for (int i = 0; i < c->oa_walked_n; i++) {
    int kept = 0;
    for (int j = 0; j < n && !kept; j++) kept = node[j] == c->oa_walked_node[i] && kind[j] == c->oa_walked_kind[i];
    if (kept) continue;
    changed = 1;
    int old = c->oa_walked_node[i];
    if (old < c->node_cap && c->arr_want[old] == c->oa_walked_kind[i]) comp_set_arr_want(c, old, TY_UNKNOWN);
  }
  if (n != c->oa_walked_n) changed = 1;
  for (int j = 0; j < n; j++)
    if (c->arr_want[node[j]] != kind[j]) comp_set_arr_want(c, node[j], kind[j]);
  free(c->oa_walked_node); free(c->oa_walked_kind);
  c->oa_walked_node = node; c->oa_walked_kind = kind; c->oa_walked_n = n;
  return changed;
}

/* The copy of Enumerable#each_with_index (and the other yielding builtins)
   keeps both arms of `if block_given?` in the AST. Codegen folds the test,
   so exactly one arm runs for this site. The other still reads the table
   (`recv = self` in the Enumerator arm) and, unclaimed, killed the pin.
   Mark that arm dead for the rest of this pass. The cell the else arm
   allocates stays in the AST; this only stops it counting as a use.
   Answers the mark per node, or NULL when it cannot be allocated. */
static void oa_mark_dead_isa_arm(Compiler *c, int id, int pred, int nc, unsigned char **dead) {
  const NodeTable *nt = c->nt;
  int alt = nt_ref(nt, id, "subsequent");
  if (alt < 0 || enum_copy_site(c, comp_scope_of(c, id)) < 0) return;
  int pr = nt_ref(nt, pred, "receiver"), pan; const int *pav = nt_call_args(nt, pred, &pan);
  if (pr < 0 || pan != 1 || nt_kind(nt, pr) != NK_LocalVariableReadNode ||
      nt_kind(nt, pav[0]) != NK_ConstantReadNode || !nt_name_is(nt, pav[0], SYM_ARRAY)) return;
  TyKind vt = infer_type(c, pr);
  if (!ty_is_array(vt) && !ty_is_obj_array(vt)) return;
  if (!*dead) *dead = (unsigned char *)sp_xcalloc((size_t)nc, 1);
  nt_subtree_mark(nt, alt, *dead);
}
static void oa_mark_dead_bg_arm(Compiler *c, int id, int nc, unsigned char **dead) {
  const NodeTable *nt = c->nt;
  Scope *sc = comp_scope_of(c, id);
  int site = enum_copy_site(c, sc);
  if (site < 0 || site >= nt->count || nt_kind(nt, site) != NK_CallNode) return;
  int has_block = nt_ref(nt, site, "block") >= 0;
  int sub = nt_ref(nt, id, "subsequent");
  int arm = has_block ? ((sub >= 0 && nt_kind(nt, sub) == NK_ElseNode) ? sub : -1)
                      : nt_ref(nt, id, "statements");
  if (arm >= 0) {
    if (!*dead) *dead = (unsigned char *)sp_xcalloc((size_t)nc, 1);
    nt_subtree_mark(nt, arm, *dead);
  }
}
static unsigned char *oa_dead_block_given_arms(Compiler *c, const int *par, int nc) {
  const NodeTable *nt = c->nt;
  unsigned char *dead = NULL;
  int fallback = !par;
  if (an_calls_named_first(c, "block_given?") < 0) goto isa;
  if (!fallback) {
    for (int pred = an_calls_named_first(c, "block_given?"); pred >= 0; pred = an_calls_named_next(pred)) {
      if (pred >= nc || nt_kind(nt, pred) != NK_CallNode || nt_ref(nt, pred, "receiver") >= 0) continue;
      if (oa_par_shared(nt, pred)) { fallback = 1; break; }
      int id = par[pred];
      if (id < 0 || id >= nc || nt_kind(nt, id) != NK_IfNode || nt_ref(nt, id, "predicate") != pred) continue;
      oa_mark_dead_bg_arm(c, id, nc, &dead);
    }
  }
  if (fallback) {
    NT_FOREACH_KIND(nt, NK_IfNode, id) {
      if (id >= nc) continue;
      int pred = nt_ref(nt, id, "predicate");
      if (pred < 0 || nt_kind(nt, pred) != NK_CallNode || nt_ref(nt, pred, "receiver") >= 0) continue;
      const char *pn = nt_str(nt, pred, "name");
      if (!pn || !sp_streq(pn, "block_given?")) continue;
      oa_mark_dead_bg_arm(c, id, nc, &dead);
    }
  }
isa:
  /* ...and, in such a copy, the arms after `if v.is_a?(Array)` where v is
     typed an Array (flat_map's splice of an Array answer): the test is
     true, and the to_ary and one-element arms never run for this site */
  if (an_calls_named_first(c, "is_a?") >= 0 && !prog_defines_method_named(nt, "is_a?")) {
    int isa_fb = !par;
    if (!isa_fb) {
      for (int pred = an_calls_named_first(c, "is_a?"); pred >= 0; pred = an_calls_named_next(pred)) {
        if (pred >= nc || nt_kind(nt, pred) != NK_CallNode) continue;
        if (oa_par_shared(nt, pred)) { isa_fb = 1; break; }
        int id = par[pred];
        if (id < 0 || id >= nc || nt_kind(nt, id) != NK_IfNode || nt_ref(nt, id, "predicate") != pred) continue;
        oa_mark_dead_isa_arm(c, id, pred, nc, &dead);
      }
    }
    if (isa_fb) {
      NT_FOREACH_KIND(nt, NK_IfNode, id) {
        if (id >= nc) continue;
        int pred = nt_ref(nt, id, "predicate");
        if (pred < 0 || nt_kind(nt, pred) != NK_CallNode) continue;
        const char *pn = nt_str(nt, pred, "name");
        if (!pn || !sp_streq(pn, "is_a?")) continue;
        oa_mark_dead_isa_arm(c, id, pred, nc, &dead);
      }
    }
  }
  return dead;
}

/* Does component root s narrow (narrow_object_arrays step 7)? Alive, with one
   class known, and no use its narrowed kind has no emitter for. */
static int oa_component_narrows(Compiler *c, const OAS *s) {
  if (!s->alive || s->cls == -1 || s->cls == -2 || s->cls == OA_CLS_PIA) return 0;
  /* A block iterator is kept for a numeric row, and for an object element
     only when it is one of the walks (bit 1), a reduce or an inject (bit
     32), or a zip (bit 2): a block that takes the row apart (bit 16), on an
     object array would narrow a table its emitter does not walk. */
  /* ... and only while nothing yet unsupported comes with it: a walk whose
     value is used (bit 8), or an element class that is itself Enumerable,
     whose Enumerable methods have no emitter on a typed receiver. An
     element class with its own `each` but no Enumerable has no such
     methods, and its `each` is an ordinary method call on the element. */
  if (!OA_CLS_IS_NESTED(s->cls) &&
      ((s->row_iter & 24) || (s->row_iter && s->cls >= 0 && an_class_includes_enumerable(c, s->cls))))
    return 0;
  /* a nested scalar array: the codegen supports index/push/[]=/length/
     first/last/clear but not the boxed sort/min/max comparators yet, so a
     component that used those (needs_cmp) stays on the poly path for now,
     and so does one that used pop, shift, delete_at, a search or a filter
     (removes).
     A boxed element stored as a row stays there too: an object element
     is unboxed with a class check, but a row is taken as a bare pointer,
     and a boxed poly array read back through the table as an
     sp_IntArray * printed garbage and crashed. */
  if (OA_CLS_IS_NESTED(s->cls)) return !(s->needs_cmp || s->removes || s->poly_elem);
  /* a component using no-block sort/min/max narrows only when the element
     class can actually compare (has `<=>` in its chain); otherwise it stays
     poly, where the boxed comparator raises the CRuby ArgumentError. */
  return !(s->needs_cmp && comp_name_responder(c, s->cls, "<=>", 0) < 0);
}
/* A class taken from another slot's last decision (oa_note_elem_from) holds
   only if that slot narrows to it again; otherwise the slot that took it
   keeps its elements boxed this round, and the next round decides it again.
   A call's answer (oa_elem_call_evidence) holds besides only where no element
   of the slot is a box its facts leave open: such a box joins as no evidence,
   and narrowed over the call's class it would go in by sp_poly_obj_ptr, a
   builtin value read as an object of that class. Answers whether it kept one
   boxed. */
static int oa_elem_from_undo(Compiler *c, OAS *sl) {
  int undone = 0;
  for (int e = 0; e < g_oa_efrom_n; e++) {
    int ra = oa_uf_find(sl, g_oa_efrom_src[e]), rt = oa_uf_find(sl, g_oa_efrom_tgt[e]);
    if (!sl[rt].alive) continue;
    if (!(g_oa_efrom_call[e] && sl[rt].open_elem) &&
        sl[ra].cls == g_oa_efrom_cls[e] && oa_component_narrows(c, &sl[ra])) continue;
    sl[rt].alive = 0; undone = 1;
  }
  return undone;
}

/* The local nm of the scope node stands in, NULL for none. A node a pass made after the per-node arrays were last
   sized (narrow_object_arrays runs inside the fixpoint) has no nscope entry yet: no local, not scope 0's, which
   could hold an unrelated one of the name. */
static LocalVar *oa_scope_local(Compiler *c, int node, const char *nm) {
  if (!nm || node < 0 || node >= c->node_cap || !c->nscope) return NULL;
  int si = c->nscope[node];
  return si >= 0 && si < c->nscopes ? scope_local(&c->scopes[si], nm) : NULL;
}
static LocalVar *oa_scope_local_node(Compiler *c, int node) {
  if (node < 0 || node >= c->node_cap || !c->nscope) return NULL;
  int si = c->nscope[node];
  return si >= 0 && si < c->nscopes ? scope_local_node(c->nt, &c->scopes[si], node) : NULL;
}
/* Does parameter plv of the method def node `def` go nowhere but the
   method's value: never written, and every read of it the body's last value?
   Answers 0 on any other use, another parameter's default and a block's
   included, on a zsuper (which hands every parameter on), and on a tree
   deeper than the walk follows. */
static int oa_param_use_ok(Compiler *c, const int *par, int def, LocalVar *plv, int id, int depth) {
  const NodeTable *nt = c->nt;
  if (id < 0) return 1;
  if (depth > 400) return 0;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_ForwardingSuperNode) return 0;
  if (nt_is_lvar_kind(k)) {
    if (oa_scope_local_node(c, id) == plv) {
      if (k != NK_LocalVariableReadNode) return 0;
      VpUp up;
      if (vp_climb(nt, par, id, VPS_NONE, &up) != VPU_ENDED || vp_up_def(nt, &up) != def) return 0;
    }
  }
  int nr = nt_num_refs(nt, id);
  for (int i = 0; i < nr; i++)
    if (!oa_param_use_ok(c, par, def, plv, nt_ref_at(nt, id, i), depth + 1)) return 0;
  int na = nt_num_arrs(nt, id);
  for (int i = 0; i < na; i++) {
    int an = 0;
    const int *ids = nt_arr_at(nt, id, i, &an);
    for (int j = 0; j < an; j++)
      if (!oa_param_use_ok(c, par, def, plv, ids[j], depth + 1)) return 0;
  }
  return 1;
}
/* Call id hands a slot to parameter plv of method mi, which no slot models
   (an untyped parameter, `def make_shareable(obj) = obj` called with a
   table and with an Array of Strings): the slot goes nowhere when the
   parameter goes nowhere but mi's value and the call throws that away
   (oa_value_dropped). */
static int oa_arg_dropped(Compiler *c, int id, int mi, LocalVar *plv) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int def = c->scopes[mi].def_node;
  const char *mn = comp_scope_user_name(&c->scopes[mi]);
  /* only an untyped parameter, which takes the table boxed: one of another
     kind (an Array an RBS signature pins, say) asks for a conversion */
  if (def < 0 || !mn || plv->type != TY_POLY) return 0;
  /* the def's own nodes must read this parameter: a method include or
     `extend self` copied into another scope keeps the def, whose reads
     name the original's local, and the walk below would see none of the
     copy's */
  int body = nt_ref(nt, def, "body");
  if (body < 0 || oa_scope_local(c, body, plv->name) != plv) return 0;
  /* the program gives no other method of the name (an override, a class
     method beside it, a define_method, an alias, a name it computes) */
  return oa_value_dropped(c, id) && an_prog_never_gives(mn, 1) &&
         oa_param_use_ok(c, par, def, plv, def, 0);   /* (the parameters' defaults too) */
}
/* Call id on a Class value, where it is a `new` (cplan_as_new): its
   arguments reach the initialize of each class the value may be, as the
   binding gives them (dynamic_new_initialize), and they are no slots the
   pass follows. A parameter of such an initialize does not narrow. Narrowed
   from the static constructions alone (`UA.new([Tok.new])`), the binding
   joined the call's argument into it (`error_type.new("code")`), the write
   pass put the pin back, and the two traded the parameter each round to
   the cap of the fixpoint. */
typedef struct {
  const unsigned char *has_lv_slot;
  int has_any_lv;
  int built;
  int *cands;
  int *only_init;
  int ncands;
  int nstruct;
} OaDynInit;
static int oa_scope_has_alive_param(Compiler *c, OAS *sl, int n, int s) {
  if (s < 0 || s >= c->nscopes) return 0;
  Scope *M = &c->scopes[s];
  for (int pk = 0; pk < M->nparams; pk++) {
    LocalVar *plv = M->pnames[pk] ? scope_local(M, M->pnames[pk]) : NULL;
    int T = plv ? oa_find(sl, n, s, plv) : -1;
    if (T >= 0 && sl[T].alive) return 1;
  }
  return 0;
}
static void oa_dyn_init_build(Compiler *c, OAS *sl, int n, OaDynInit *di) {
  di->built = 1;
  if (!di->has_any_lv || c->nclasses <= 0 || c->nscopes <= 0) return;
  unsigned char *has_param = (unsigned char *)calloc((size_t)c->nscopes, 1);
  if (!has_param) { fprintf(stderr, "oom\n"); exit(1); }
  int any_param = 0;
  for (int s = 0; s < c->nscopes; s++) {
    if (!di->has_lv_slot[s]) continue;
    if (oa_scope_has_alive_param(c, sl, n, s)) { has_param[s] = 1; any_param = 1; }
  }
  if (!any_param) { free(has_param); return; }
  unsigned char *ve_init_cls = NULL;
  int ve_any_global_init = 0;
  if (c->nver_entries > 0) {
    ve_init_cls = (unsigned char *)calloc((size_t)c->nclasses, 1);
    if (!ve_init_cls) { fprintf(stderr, "oom\n"); exit(1); }
    for (int i = 0; i < c->nver_entries; i++) {
      const struct VerEntry *e = &c->ver_entries[i];
      if (!e->sg && e->scope >= 0 && e->scope < c->nscopes && is_initialize_name(e->name)) {
        if (e->cls >= 0 && e->cls < c->nclasses) {
          if (!e->guard && has_param[e->scope]) ve_init_cls[e->cls] |= 1;
          ve_init_cls[e->cls] |= 2;
          if (comp_class_is_module(c, &c->classes[e->cls]) ||
              (c->classes[e->cls].name && is_object_base_name(c->classes[e->cls].name)))
            ve_any_global_init = 1;
        } else {
          ve_any_global_init = 1;
        }
      }
    }
  }
  int cap = 0;
  for (int k = 0; k < c->nclasses; k++) {
    int inits[VER_MAX_ARMS], whole = 0;
    int ni = cplan_new_initializers(c, k, inits, VER_MAX_ARMS, &whole);
    int keep = !whole || (ve_init_cls && (ve_init_cls[k] & 1));
    for (int j = 0; !keep && j < ni; j++)
      if (inits[j] >= 0 && inits[j] < c->nscopes && has_param[inits[j]]) keep = 1;
    if (!keep) continue;
    int only = -1;
    if (whole && ni == 1 && !ve_any_global_init && !c->classes[k].is_struct && !c->classes[k].is_data &&
        inits[0] >= 0 && inits[0] < c->nscopes) {
      int has_ve = 0, hop = 0, a = k;
      for (; ve_init_cls && a >= 0 && a < c->nclasses && hop < 128 && !has_ve; a = c->classes[a].parent, hop++)
        if (ve_init_cls[a] & 2) has_ve = 1;
      if (ve_init_cls && a >= 0) has_ve = 1;
      if (!has_ve) {
        ElabVersion vs[2];
        int cv = elab_chain_versions(c, k, 0, "initialize", vs, 2);
        if (cv == 1 && vs[0].v->kind == LR_DEF && !vs[0].v->unplaced &&
            c->scopes[inits[0]].def_node >= 0 && c->scopes[inits[0]].def_node == vs[0].v->node)
          only = inits[0];
      }
    }
    if (di->ncands >= cap) {
      cap = cap ? cap * 2 : 16;
      di->cands = sp_xrealloc(di->cands, sizeof(int) * (size_t)cap);
      di->only_init = sp_xrealloc(di->only_init, sizeof(int) * (size_t)cap);
    }
    di->cands[di->ncands] = k;
    di->only_init[di->ncands] = only;
    if (c->classes[k].is_struct) di->nstruct++;
    di->ncands++;
  }
  free(ve_init_cls);
  free(has_param);
}
static void oa_dyn_init_drop(const Compiler *c, OaDynInit *di, int i) {
  if (c->classes[di->cands[i]].is_struct) di->nstruct--;
  di->ncands--;
  di->cands[i] = di->cands[di->ncands];
  di->only_init[i] = di->only_init[di->ncands];
}
static void oa_dynamic_new_kill(Compiler *c, OAS *sl, int n, int id, OaDynInit *di) {
  if (!di->has_any_lv) return;
  if (!di->built) oa_dyn_init_build(c, sl, n, di);
  if (!di->ncands) return;
  int is_aref = is_aref_name(nt_str(c->nt, id, "name"));
  if (is_aref && !di->nstruct) return;
  if (!cplan_as_new(c, id, -1)) return;
  for (int i = 0; i < di->ncands; ) {
    if (di->only_init[i] >= 0 && !oa_scope_has_alive_param(c, sl, n, di->only_init[i])) {
      oa_dyn_init_drop(c, di, i);
      continue;
    }
    if (is_aref && !c->classes[di->cands[i]].is_struct) { i++; continue; }
    int imi = dynamic_new_initialize(c, id, di->cands[i]);
    if (imi >= 0) {
      Scope *M = &c->scopes[imi];
      for (int pk = 0; pk < M->nparams; pk++) {
        LocalVar *plv = M->pnames[pk] ? scope_local(M, M->pnames[pk]) : NULL;
        int T = plv ? oa_find(sl, n, imi, plv) : -1;
        if (T >= 0) sl[T].alive = 0;
      }
      if (di->only_init[i] == imi) {
        oa_dyn_init_drop(c, di, i);
        continue;
      }
    }
    i++;
  }
}
/* Interprocedural edges of call id, whose target narrow_object_arrays
   resolved to method oa_tmi (-1: unattributable). A PARAM slot may only
   narrow when EVERY argument reaching it is a same-component candidate
   slot: the callee's C signature and the caller's C locals must agree on
   one container type. A call that resolves to the method but passes a
   non-slot value for that position, or a call to the method we cannot
   attribute at all, kills the param slot (the caller would keep passing a
   boxed poly array into an unboxed sp_PtrArray* -- the #1867 mis-box).
   Instance methods resolve through the class chain now; previously only
   free functions made edges, so an instance method's param narrowed with
   its callers' locals left poly. */
/* Is every way into M a call the pass classifies (oa_call_edges)? Only
   then may a call that leaves a parameter to its default take the default
   as the value it passes. Deny-first: M has a plain identifier name CRuby
   never calls back (`===` from `case`, `<=>` from Comparable:
   ic_core_callback), nothing spells it as a Symbol or a String (`send`,
   `method`, `alias`, `define_method`: an_prog_names_method), the program
   computes no method names, and no `super` runs in a method of its name.
   Each entry left out was a way a Method object, a super, or CRuby itself
   handed the parameter an Array its default alone had narrowed past. */
static int oa_only_seen_calls(Compiler *c, const Scope *M) {
  const char *nm = M->name;
  if (!is_identifier_method_name(nm)) return 0;
  if (c->names_by_value || elab_runs_unseen(c) || an_prog_names_method(nm) || an_prog_string_name(nm) ||
      ic_core_callback(nm, M->is_cmethod ? 1 : 0))
    return 0;
  const NodeKind sk[2] = { NK_SuperNode, NK_ForwardingSuperNode };
  for (int ki = 0; ki < 2; ki++)
    NT_FOREACH_KIND(c->nt, sk[ki], id) {
      Scope *ss = comp_scope_of(c, id);
      if (ss && ss->name && sp_streq(ss->name, nm)) return 0;
    }
  return 1;
}
/* A parameter default a call that leaves the argument out may hand the
   parameter, keeping it narrowed: an Array literal, a block-form
   `Array.new` the pass builds (oa_built_array_arg), or a read of a
   constant, an instance variable or an earlier parameter. A call's value
   joins only one target method's answer (a subclass may override it), and
   a wrapper, a condition or another `Array.new` is not built at the
   narrowed kind, so any other keeps the parameter boxed. */
static int oa_default_modeled(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  switch (nt_kind(nt, v)) {
  case NK_ArrayNode:
  case NK_ConstantReadNode:
  case NK_InstanceVariableReadNode:
  case NK_LocalVariableReadNode:
    return 1;
  case NK_CallNode:
    return oa_built_array_arg(c, v);
  default:
    return 0;
  }
}
/* An Array value a handed whole to slot T, whose elements become T's: a
   parameter's argument (oa_call_edges) or a concat operand (oa_recv_use).
   A slot read joins T's component; an Array built right there
   (`m([])`, `m(Array.new(n) { W.new })`) or a literal of objects, or with
   `rows` of Integer or Float rows, is classified as the same value written
   to a local is, and built at T's kind where that narrows; another call's
   value (`same(same(a))`, `t.concat(made(3))`) answers the slot step 4b
   settles, as step 4 may not have seen it yet. 0 for any other value: T
   does not model it. */
static int oa_array_operand(Compiler *c, OaCtx *ctx, int T, int a, int rows) {
  OAS *sl = ctx->sl;
  if (a >= 0 && a < ctx->nc && ctx->read_slot[a] >= 0) {
    ctx->claimed[a] = 1;
    oa_uf_union(sl, ctx->read_slot[a], T);
  }
  else if (oa_built_array_arg(c, a)) {
    oa_classify_value(c, sl, ctx->n, ctx->read_slot, ctx->call_ret, ctx->claimed, T, a);
    /* (an empty `[]` is built at the slot's kind by the call
       itself, emit_arg_or_default_fill: a stamp would read as a row's) */
    if (nt_kind(c->nt, a) != NK_ArrayNode) oa_note_src(T, a);
  }
  else if (a >= 0 && a < ctx->nc && nt_kind(c->nt, a) == NK_CallNode) {
    ctx->claimed[a] = 1;
    oa_note_call_arg(T, a);
  }
  else if (oa_vetted_literal(c, a, rows)) {
    oa_classify_value(c, sl, ctx->n, ctx->read_slot, ctx->call_ret, ctx->claimed, T, a);
    oa_note_src(T, a);
  }
  else return 0;
  return 1;
}
/* A concat operand that is a call: an Array built right there whose block
   no `break` leaves with another value (`Array.new(n) { break [V.new] }`
   answers the break's Array, which no slot sees), or a call whose value is
   one user method's (cplan_targets answers exactly one), so the slot that
   method's return answers is the operand's own. */
static int oa_concat_call_operand_ok(Compiler *c, int a) {
  if (a < 0 || nt_kind(c->nt, a) != NK_CallNode) return 1;
  if (oa_built_array_arg(c, a)) return !nt_subtree_has_kind(c->nt, nt_ref(c->nt, a, "block"), NK_BreakNode);
  int t[CPT_MAX];
  return cplan_targets(c, a, t, CPT_MAX) == 1;
}
static void oa_call_edges(Compiler *c, OaCtx *ctx, int id, int oa_tmi, const int *argv, int argc) {
  /* (the pp package's pp is the printer it stands for: no method edge, the printer's claim below) */
  if (oa_tmi >= 0 && oa_package_pp(c, oa_tmi) && oa_printer_takes_args(c, ctx, id)) oa_tmi = -1;
  OAS *sl = ctx->sl;
  int n = ctx->n, nc = ctx->nc;
  const int *read_slot = ctx->read_slot;
  char *claimed = ctx->claimed;
  const char *name = nt_str(c->nt, id, "name");
  ArgLayout L;
  memset(&L, 0, sizeof L);
  if (oa_tmi >= 0) {
    int R = ctx->return_slot ? ctx->return_slot[oa_tmi] - 1 : -1;
    if (R >= 0 && id < nc) { oa_set_call_ret(ctx, id, R); sl[R].saw_call = 1; }
    Scope *M = &c->scopes[oa_tmi];
    call_layout(c, M, argv, argc, &L);
    for (int k = 0; k < M->nparams; k++) {
      LocalVar *plv = M->pnames[k] ? scope_local(M, M->pnames[k]) : NULL;
      int T = plv ? oa_find(sl, n, oa_tmi, plv) : -1;
      if (T < 0) continue;
      int a = layout_plain_arg(c, M, argv, &L, k);
      if (a >= 0 && an_setter_empty_read(c, id, oa_tmi)) {
        /* (the value of `o.v = []` is the general Array the writer was handed: narrowed, the parameter took
           another) */
        sl[T].alive = 0;
      }
      /* (not the rows for an Enumerable copy's receiver: the round start
         puts a table there back on the poly array, and narrowed again
         from its literal it traded the parameter every round) */
      else if (oa_array_operand(c, ctx, T, a, !(M->name && strncmp(M->name, "__enum_", 7) == 0))) {
      }
      /* no argument reaches it (`m("d")`): its default does, which
         oa_param_defaults classifies as it does every default. Only where
         every way into the method is such a call (oa_only_seen_calls), and
         only a default whose value the pass models and codegen builds at
         the parameter's kind (oa_default_modeled); any other is an
         unmodeled value, as below */
      else if (a < 0 && k < L.n && L.from[k] == ARG_DEFAULT && M->pdefault[k] >= 0 &&
               oa_default_modeled(c, M->pdefault[k]) && oa_only_seen_calls(c, M)) {
      }
      else {
        sl[T].alive = 0;   /* unmodeled incoming value for this position */
      }
      /* An element the method stores through this parameter from another
         of its own parameters (store_val_src) is this call's argument for
         that one, and its class is evidence as a push of it here would be.
         Read through the parameter it is boxed, which is neutral, so a
         helper pushing objects of two classes narrowed every array it was
         handed to the first class, and an element of the other was read
         as that class. */
      for (int j = 0; plv->store_val_src && j < M->nparams && j < 64; j++) {
        if (!((plv->store_val_src >> j) & 1ULL)) continue;
        int aj = layout_plain_arg(c, M, argv, &L, j);
        if (aj >= 0) sl[T].cls = oa_cls_join(c, sl[T].cls, oa_elem_evidence(c, sl, T, aj, read_slot));
      }
    }
  }
  for (int k = 0; argv && k < argc; k++) {
    int a = argv[k];
    if (read_slot[a] < 0) continue;
    int S = read_slot[a];
    /* zip's other operand is a peer array. A nested table passed there is
       still the table: claiming it lets the literal `[[10],[20]]` narrow
       instead of dying as an unmodeled builtin argument. */
    if (oa_tmi < 0) {
      if (k == 0 && name && sp_streq(name, "zip") && nested_row_iter_call(c, id)) {
        claimed[a] = 1;
        sl[S].row_iter |= 2;   /* a zip's argument, its element bound as the receiver's is */
        continue;
      }
      if (oa_printer_takes_args(c, ctx, id) &&
          (nt_kind(c->nt, a) == NK_LocalVariableReadNode || nt_kind(c->nt, a) == NK_InstanceVariableReadNode)) {
        claimed[a] = 1; sl[S].printed = 1;
        continue;
      }
      sl[S].alive = 0;
      continue;
    }
    /* the parameter the layout funds from argument k; none (the rest
       collects it) kills */
    Scope *M = &c->scopes[oa_tmi];
    int pk = 0;
    while (pk < M->nparams && layout_plain_arg(c, M, argv, &L, pk) != a) pk++;
    LocalVar *plv = pk < M->nparams && M->pnames[pk] ? scope_local(M, M->pnames[pk]) : NULL;
    int T = plv ? oa_find(sl, n, oa_tmi, plv) : -1;
    if (T < 0 && plv && oa_arg_dropped(c, id, oa_tmi, plv)) { claimed[a] = 1; continue; }
    if (T < 0) { sl[S].alive = 0; continue; }
    claimed[a] = 1;
    oa_uf_union(sl, S, T);
  }
  arg_layout_free(&L);
}

/* narrow_object_arrays' calls on an element of a slot, decided in step 5d:
   the call node, the slot, and the class it was decided on (-1: dynamic) */
/* A resolved call records a class and either a method or an attribute
   reader (target < 0). An unresolved call keeps cls == -1. */
typedef struct { int id, slot, cls, target; } OaPend;

static int oa_lv_cmp(const void *a, const void *b) {
  uintptr_t x = (uintptr_t)*(LocalVar *const *)a, y = (uintptr_t)*(LocalVar *const *)b;
  return x < y ? -1 : x > y;
}
/* The locals a write node assigns, sorted (bsearch with oa_lv_cmp). */
static LocalVar **oa_written_locals(Compiler *c, int *nout) {
  const NodeTable *nt = c->nt;
  AnMainCaches *am = an_main_get(c);
  unsigned lgen = comp_locals_gen();
  if (am->oa_wloc.nt != nt || am->oa_wloc.nscopes != c->nscopes ||
      am->oa_wloc.sc_edit != c->scope_edit_gen || am->oa_wloc.lgen != lgen ||
      !nt_stamp_holds(nt, am->oa_wloc.st) || nt->count < am->oa_wloc.count ||
      (nt->edits - am->oa_wloc.edits) != 2u * (unsigned)(nt->count - am->oa_wloc.count)) {
    am->oa_wloc.n = 0;
    const NodeKind wk[5] = {
      NK_LocalVariableWriteNode, NK_LocalVariableTargetNode,
      NK_LocalVariableOperatorWriteNode, NK_LocalVariableOrWriteNode, NK_LocalVariableAndWriteNode
    };
    for (int ki = 0; ki < 5; ki++)
      NT_FOREACH_KIND(nt, wk[ki], id) {
        const char *nm = nt_str(nt, id, "name");
        if (!nm) continue;
        /* (a write past the per-node arrays has no scope yet, and a stamp may give it one this cache does not see:
           every local of its name counts as written) */
        int known = id < c->node_cap && c->nscope && c->nscope[id] >= 0 && c->nscope[id] < c->nscopes;
        for (int si = known ? c->nscope[id] : 0; si < (known ? c->nscope[id] + 1 : c->nscopes); si++) {
          LocalVar *lv = scope_local(&c->scopes[si], nm);
          if (!lv) continue;
          SP_VEC_ENSURE(am->oa_wloc.out, am->oa_wloc.cap, am->oa_wloc.n + 1, 64);
          am->oa_wloc.out[am->oa_wloc.n++] = lv;
        }
      }
    if (am->oa_wloc.n) {
      qsort(am->oa_wloc.out, (size_t)am->oa_wloc.n, sizeof *am->oa_wloc.out, oa_lv_cmp);
      int u = 1;
      for (int i = 1; i < am->oa_wloc.n; i++)
        if (am->oa_wloc.out[i] != am->oa_wloc.out[u - 1]) am->oa_wloc.out[u++] = am->oa_wloc.out[i];
      am->oa_wloc.n = u;
    }
    am->oa_wloc.nt = nt; am->oa_wloc.st = nt_stamp(nt);
    am->oa_wloc.count = nt->count; am->oa_wloc.edits = nt->edits;
    am->oa_wloc.nscopes = c->nscopes; am->oa_wloc.sc_edit = c->scope_edit_gen; am->oa_wloc.lgen = lgen;
  }
  else if (nt->count > am->oa_wloc.count) {
    am->oa_wloc.st = nt_stamp(nt); am->oa_wloc.count = nt->count; am->oa_wloc.edits = nt->edits;
  }
  *nout = am->oa_wloc.n;
  return am->oa_wloc.out;
}

/* The constant slot read id (a ConstantReadNode or ConstantPathNode)
   names, or -1, as infer_type resolves the read: by its leaf, unless the
   name is a class's or the path cannot reach the entry. A path through a
   class VALUE (`klass::X`) reads whichever class's X the value is, so it
   answers that slot with *dyn set: a use nothing vets. */
static int oa_const_slot(Compiler *c, const OaCtx *ctx, int id, int *dyn) {
  const NodeTable *nt = c->nt;
  const char *nm = const_key_at(c, id);
  *dyn = 0;
  if (!nm || !anh_has(&ctx->const_names, nm) || const_node_class_index(c, id) >= 0) return -1;
  if (nt_kind(nt, id) == NK_ConstantPathNode) {
    if (const_path_in_closed_builtin(c, id) || const_path_misses_toplevel(c, id) || const_path_is_private(c, id)) return -1;
    int p = nt_ref(nt, id, "parent");
    NodeKind pk = p >= 0 ? nt_kind(nt, p) : NK_NONE;
    const char *pn = p >= 0 ? nt_str(nt, p, "name") : NULL;
    if (p >= 0 && (!(nt_is_const_ref_kind(pk)) || !pn ||
                   const_node_class_index(c, p) < 0)) *dyn = 1;
  }
  LocalVar *cv = comp_const(c, nm);
  return cv ? oa_find(ctx->sl, ctx->n, OA_CONST, cv) : -1;
}

/* The slot whose element node recv is, or -1: an element read of a slot
   (`as[i]`, or `as.first` / `as.last`, the endpoint queries oa_recv_op_ok
   models, an element or nil as `as[i]` is), or the element parameter of a
   walk over one (`as.each { |a| }`, each_with_index, map) that nothing in
   the block reassigns. Once the slot narrows, either is typed as the slot's
   element class. */
static int oa_elem_recv_slot(Compiler *c, int recv, const int *read_slot, const int *par, int nc,
                             LocalVar **wlv, int nwlv) {
  const NodeTable *nt = c->nt;
  if (recv < 0 || recv >= nc) return -1;
  NodeKind k = nt_kind(nt, recv);
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, recv, "name");
    int r = nt_ref(nt, recv, "receiver"), args = nt_ref(nt, recv, "arguments"), argc = 0;
    const int *argv = args >= 0 ? nt_arr(nt, args, "arguments", &argc) : NULL;
    if (!nm || nt_ref(nt, recv, "block") >= 0 || r < 0 || r >= nc) return -1;
    if (is_element_at_alias(nm) ? argc != 1 || nt_kind(nt, argv[0]) == NK_RangeNode
                                : !is_endpoint_query(nm) || argc != 0) return -1;
    return read_slot[r];
  }
  if (k != NK_LocalVariableReadNode) return -1;
  LocalVar *lv = oa_scope_local_node(c, recv);
  const char *nm = lv ? nt_str(nt, recv, "name") : NULL;
  if (!lv || !nm || !lv->is_block_param || (nwlv && bsearch(&lv, wlv, (size_t)nwlv, sizeof *wlv, oa_lv_cmp))) return -1;
  /* the block that binds the name: the nearest enclosing one declaring it */
  for (int b = par[recv]; b >= 0; b = par[b]) {
    if (nt_kind(nt, b) != NK_BlockNode) continue;
    int idx = -1;
    for (int j = 0; idx < 0 && block_param_name(c, b, j); j++)
      if (sp_streq(block_param_name(c, b, j), nm)) idx = j;
    if (idx < 0) continue;
    int w = par[b];
    if (idx != 0 || w < 0 || nt_kind(nt, w) != NK_CallNode || nt_ref(nt, w, "block") != b) return -1;
    const char *wn = nt_str(nt, w, "name");
    int wr = nt_ref(nt, w, "receiver");
    if (!wn) return -1;
    /* a Ruby-defined builtin's call, rewritten receiverless with the
       receiver as its first argument (desugar_builtin_enum_calls): its
       copy yields the receiver's elements as the builtin does */
    char bn[64];
    if (wr < 0 && pivs_enum_iter(wn, bn, sizeof bn)) {
      int wan; const int *wav = nt_call_args(nt, w, &wan);
      return wan >= 1 && strbuf_elem_first_iterator(bn) && wav[0] < nc ? read_slot[wav[0]] : -1;
    }
    if (nested_row_iter_call(c, w) != ROW_WALK_BINDS || !(is_each_walk_or_with_index(wn) || is_map_alias(wn))) return -1;
    return wr >= 0 && wr < nc ? read_slot[wr] : -1;
  }
  return -1;
}

/* May index node idx of element read `call` take a slice: a Range or an
   ArithmeticSequence? A boxed index may be one too. The emitter reads it
   through the array boxed by reference only where the read answers a boxed
   value and its operands are plain (emit_array_call_arms); a read the slot's
   class types answers an element (infer_enum_chain_call) and takes the index
   as an Integer. So a boxed index the class facts leave a slice open for keeps
   the slot boxed where the operands compute, or where the facts name the
   classes it holds: a Range among them reaches the read. An index the facts
   leave at any builtin (`v, d = queue.shift` off a boxed queue, a breadth-first
   walk's) keeps the slot narrowed, as it did before. */
static int oa_index_may_slice(Compiler *c, int call, int idx) {
  TyKind t = infer_type(c, idx);
  if (an_range_index(c, idx) || t == TY_ENUMERATOR) return 1;
  if (t != TY_POLY) return 0;
  const ClsSet *s = cls_fact_node(c, idx);
  int named = s && !s->all && !s->os && !cls_bk_has(s, CLS_BK_OTHER) && (cls_bk_any(s) || s->n > 0);
  return (!oa_args_plain(c->nt, call) || named) &&
         (cls_fact_may_hold_builtin(c, idx, CORE_RANGE) || cls_fact_may_hold_builtin(c, idx, CORE_ENUMERATOR));
}

/* narrow_object_arrays' step 4 for call id whose receiver recv reads slot S:
   a supported operation claims the read and gives the slot its evidence
   (an element read's row, a push's or a []='s element, a removal, a sort),
   a walk or a filter is an arm the slot keeps, and any other call kills the
   slot. Step 5d asks it again for a reader it decides on an element of a
   table being narrowed (`nodes[0].links[0] = n`), a read of the reader's
   ivar that is known for one only once the table's class is. */
static void oa_recv_use(Compiler *c, OaCtx *ctx, int S, int id, int recv) {
  const NodeTable *nt = c->nt;
  OAS *sl = ctx->sl;
  const int *read_slot = ctx->read_slot;
  char *claimed = ctx->claimed;
  const int *par = ctx->par;
  const char *name = nt_str(nt, id, "name");
  int has_block = nt_ref(nt, id, "block") >= 0;
  int argc; const int *argv = nt_call_args(nt, id, &argc);
  /* Only the builtin has the element and return guarantees below.
     An override can store another kind even when its result is dropped,
     and a filter need not return the receiver or a copy of it. */
  if (elab_reopen_answers(c, "Array", name)) {
    sl[S].alive = 0;
    return;
  }
  if (oa_recv_op_ok(name, argc, has_block)) {
    claimed[recv] = 1;
    /* an element read answers a row: what is done with it (oa_row_use) */
    if (name && ((is_element_at_alias(name) && argc == 1) || (is_endpoint_query(name) && argc == 0)))
      oa_row_use(c, ctx, S, id);
    if (name && (is_push_alias(name) || is_prepend_alias(name) || is_insert_name(name))) {
      int first = is_insert_name(name) ? 1 : 0;
      for (int a = first; a < argc; a++) sl[S].cls = oa_cls_join(c, sl[S].cls, oa_elem_evidence(c, sl, S, argv[a], read_slot));
      /* the emitter reads insert's index as a C integer, as delete_at's */
      if (first && infer_type(c, argv[0]) != TY_INT && infer_type(c, argv[0]) != TY_POLY) sl[S].alive = 0;
      /* a `*splat` spreads elements the slot cannot see, and the
         object-array push takes each argument as one element: the slot
         keeps the poly path, whose push spreads it. (Not `<<`: it takes
         exactly one argument, and the poly path's `<<` spreads a splat
         of two without the ArgumentError, so it keeps master's form.) */
      if (!sp_streq(name, "<<") && nt_argv_has_splat(nt, argv, argc)) sl[S].alive = 0;
      /* an append answers the array: like a sort result it must land
         in a modeled consumer, or a chained `a.push(x).push(y)` pushes
         an element no slot sees */
      /* (`a << x << y`, `(a << x).size`: the value is the slot's array, and the call on it is judged as one on a read of
         the slot, oa_call_value_uses. A push on such a value is no value a method or a write is read to take.) */
      int up = ctx->par && id < ctx->nc && !oa_par_shared(nt, id) ? ctx->par[id] : -1;
      if (up >= 0 && up < ctx->nc && nt_kind(nt, up) == NK_CallNode && nt_ref(nt, up, "receiver") == id) oa_set_call_ret(ctx, id, S);
      else if (!oa_is_value_ok(c, ctx, id) || (read_slot[recv] < 0 && !oa_value_dropped(c, id))) sl[S].alive = 0;
    }
    /* concat(a, ...): each operand is an array whose elements join the
       slot's, as a value written into it is (a literal of rows built as the
       table, a slot read the same component); one that is neither, or a
       splat, keeps the slot boxed. It answers the array, as an append does.
       A concat whose value is thrown away (`out.concat(made(n))` as a
       statement) takes its operands as an argument bound to an Array
       parameter is (oa_array_operand: a method's returned Array, a literal
       of objects). Where its value is read, those keep the slot boxed:
       the value can leave where no slot sees it. So does a method's last
       statement, whose value is the method's (oa_value_dropped: nothing
       there throws it away), even where no caller reads it. */
    else if (name && sp_streq(name, "concat")) {
      int splat = nt_argv_has_splat(nt, argv, argc);
      int dropped = !splat && oa_value_dropped(c, id);
      for (int a = 0; a < argc && sl[S].alive; a++) {
        if (!splat && oa_rows_literal(nt, argv[a])) {
          oa_classify_value(c, sl, ctx->n, read_slot, ctx->call_ret, claimed, S, argv[a]);
          oa_note_src(S, argv[a]);
        }
        else if (argv[a] < ctx->nc && read_slot[argv[a]] >= 0) {
          claimed[argv[a]] = 1;
          oa_uf_union(sl, S, read_slot[argv[a]]);
        }
        /* (an empty `[]` is built at its kind only as a call's argument,
           emit_arg_or_default_fill: as an operand it has none; and a call
           is taken only where its value is the one method's the call plan
           names: one that may reach two overrides stays a boxed operand,
           which the narrowed concat has no form for) */
        else if (!dropped || is_empty_array_literal(nt, argv[a], c->node_cap) ||
                 !oa_concat_call_operand_ok(c, argv[a]) ||
                 !oa_array_operand(c, ctx, S, argv[a], 1)) sl[S].alive = 0;
      }
      if (!oa_is_value_ok(c, ctx, id)) sl[S].alive = 0;
    }
    /* clear hands out no element, so it has an emitter for any slot,
       a table of rows too (sp_PtrArray_clear). It answers the array, so
       like an append it must land in a modeled consumer. */
    else if (name && sp_streq(name, "clear") && argc == 0) {
      if (!oa_is_value_ok(c, ctx, id)) sl[S].alive = 0;
      /* value_ok passes every statement of a sequence, its last one too,
         whose value is the sequence's own: `u = (1; t.clear)`, `begin
         t.clear end`, `[1].map { t.clear }` hand the table on to a value
         the pass does not follow. There clear stays a removal (as before),
         which a table of rows refuses. A method body's tail is the method's
         value, modeled by its return slot when value_ok holds (step 1). */
      else {
        int st = par[id];
        /* `y = t.clear` (value_ok's alias edge) keeps the narrowing only as a
           statement of its own: `x = y = t.clear`, a def ending in it, or
           `acc << (y = t.clear)` hand the table on past y. */
        if (st >= 0 && nt_kind(nt, st) == NK_LocalVariableWriteNode) {
          int ws = par[st];
          if (!(ws >= 0 && nt_kind(nt, ws) == NK_StatementsNode && an_node_dropped(c, st)))
            sl[S].removes = 1;
        }
        else if (st >= 0 && nt_kind(nt, st) == NK_StatementsNode &&
                 !(par[st] >= 0 && nt_kind(nt, par[st]) == NK_DefNode) && !an_node_dropped(c, id))
          sl[S].removes = 1;
      }
    }
    /* the removals, sample and the searches have emitters for an object
       array only (the removes bit, checked at component resolution), and
       the emitter reads delete_at's index as a C integer. */
    else if (name && (sp_streq(name, "pop") || sp_streq(name, "shift") ||
                      sp_streq(name, "delete_at") ||
                      sp_streq(name, "sample") || oa_search_name(name))) {
      sl[S].removes = 1;
      /* (a boxed index too, which the emitter takes as an Integer the way
         every index is taken: --int-overflow=promote boxes the Integer
         locals after the fixpoint and runs the pass again, and a slot
         that fell back to the box there left the removals already typed
         as an element, whose nil then had no check) */
      if (sp_streq(name, "delete_at") && infer_type(c, argv[0]) != TY_INT &&
          infer_type(c, argv[0]) != TY_POLY)
        sl[S].alive = 0;
    }
    /* ... and a Range-keyed read is a slice, which the element read
       took as an Integer index and raised TypeError for (#9932): the
       same slot keeps the poly path; an ArithmeticSequence's read is a
       slice too, and so may a boxed index's be (oa_index_may_slice) */
    else if (name && is_element_at_alias(name) && argc == 1 && oa_index_may_slice(c, id, argv[0]))
      sl[S].alive = 0;
    else if (name && sp_streq(name, "[]=") && argc == 2) {
      /* a range-keyed []= is a splice, which the obj-array representation
         has no emitter for: keep the slot on the poly path */
      if (an_range_index(c, argv[0])) sl[S].alive = 0;
      else sl[S].cls = oa_cls_join(c, sl[S].cls, oa_elem_evidence(c, sl, S, argv[1], read_slot));
    }
    else if (name && (sp_streq(name, "min") || sp_streq(name, "max") ||
                      sp_streq(name, "sort") || sp_streq(name, "sort!"))) {
      sl[S].needs_cmp = 1;
      /* a sort/sort! RESULT must land in a modeled consumer (statement
         position, or a slot-alias write handled in step 5); an escaping
         result keeps the component on the boxed poly path. */
      if ((is_sort_family(name)) &&
          !oa_is_value_ok(c, ctx, id))
        sl[S].alive = 0;
    }
    /* (a copy's elements are the slot's: an escaping copy keeps the boxed
       path, as an escaping sort result does) */
    else if (name && sp_streq(name, "dup") && !oa_is_value_ok(c, ctx, id)) sl[S].alive = 0;
  }
  /* min and max with a comparator answer an element, which the
     comparator loop binds as the class's pointer, for an object array only
     (the removes bit), as sort's does; a program's own min or max on Array
     answers its own value */
  else if (name && is_minmax_query(name) && argc == 0 && has_block &&
           nt_kind(nt, nt_ref(nt, id, "block")) == NK_BlockNode &&
           !nt_pass_flag(nt, nt_ref(nt, id, "block"), NT_PF_BS_LOWERED) &&
           oa_comparator_block(c, nt_ref(nt, id, "block"))) {
    claimed[recv] = 1;
    sl[S].removes = 1;
    sl[S].row_iter |= 1;
  }
  else if (!oa_walk_arm(c, ctx, id, recv, S) &&
           !oa_filter_arm(c, ctx, id, recv, S)) sl[S].alive = 0;
}

/* A subclass's inherited field has no slot of its own. Direct uses,
   attribute readers and deferred calls all refer to the declaring slot. */
static int oa_ivar_slot(Compiler *c, OaCtx *ctx, int ci, const char *ivn) {
  if (!ctx->ivslot) return -1;
  for (int k = ci; k >= 0 && k < c->nclasses; k = c->classes[k].parent) {
    if (!ctx->ivslot[k]) continue;
    int iv = comp_ivar_index(&c->classes[k], ivn);
    if (iv >= 0 && ctx->ivslot[k][iv]) return ctx->ivslot[k][iv] - 1;
  }
  return -1;
}

static void oa_kill_ivar(Compiler *c, OaCtx *ctx, int ci, const char *ivn) {
  int slot = oa_ivar_slot(c, ctx, ci, ivn);
  if (slot >= 0) ctx->sl[slot].alive = 0;
}

/* instance_eval/exec changes self. A use on a foreign receiver escapes
   our checks. If its class list is unknown or possibly truncated, every
   candidate with this name must stay boxed. */
static int oa_foreign_ivar(Compiler *c, OaCtx *ctx, int id, const char *ivn) {
  int ci = ie_class_of(c, id);
  if (ci == -1) return 0;
  if (ci >= 0) {
    Scope *sc = comp_scope_of(c, id);
    if (sc && !sc->is_cmethod && sc->class_id == ci) return 0;
    oa_kill_ivar(c, ctx, ci, ivn);
    return 1;
  }
  enum { limit = 64 };
  int classes[limit], n = ie_poly_classes_at(c, id, classes, limit);
  if (n > 0 && n < limit) {
    for (int i = 0; i < n; i++) oa_kill_ivar(c, ctx, classes[i], ivn);
  } else {
    for (int i = 0; i < ctx->n; i++) {
      OAS *s = &ctx->sl[i];
      if (s->ici >= 0 && sp_streq(c->classes[s->ici].ivars[s->iiv], ivn)) s->alive = 0;
    }
  }
  return 1;
}

static int oa_instance_slot(Compiler *c, OaCtx *ctx, int id) {
  const char *nm = nt_str(c->nt, id, "name");
  if (!nm || nm[0] != '@' || !anh_has(&ctx->ivnames, nm + 1)) return -1;
  Scope *sc = comp_scope_of(c, id);
  if (!sc || oa_foreign_ivar(c, ctx, id, nm)) return -1;
  int slot = oa_ivar_slot(c, ctx, sc->class_id, nm);
  if (sc->is_cmethod && slot >= 0) {
    ctx->sl[slot].alive = 0;
    return -1;
  }
  return slot;
}

static int oa_local_slot(Compiler *c, const OaCtx *ctx, int id) {
  int s = c->nscope[id];
  if (s < 0 || s >= c->nscopes || !ctx->has_lv_slot || !(ctx->has_lv_slot[s] || c->scopes[s].env_host > 0)) return -1;
  LocalVar *lv = scope_local_node(c->nt, &c->scopes[s], id);
  return lv ? oa_find_named(c, ctx->sl, ctx->n, s, lv) : -1;
}

/* Readers share the existing field-name limit with the slot analysis.
   Treating longer accessors as ordinary slot reads changes their layout. */
static int oa_reader_field(const char *name, char *out, size_t cap) {
  if (!name || cap < 2) return 0;
  size_t len = strlen(name);
  if (len >= cap - 1) return 0;
  out[0] = '@';
  memcpy(out + 1, name, len + 1);
  return 1;
}

/* narrow_object_arrays' step 5c: the Symbols (by node, of the nc nodes)
   that define an accessor rather than route to one. The `attr_reader :items`
   declaration names the reader with a symbol; that one is the reader's
   definition, not a dynamic route to it. `attr_accessor`/`attr_writer` name
   it the same way -- their WRITER is what has to be vetted, and step 3a does
   that by its own `:items=` name, so treating the declaration as a dynamic
   route would kill every accessor slot for the bare symbol it is spelled
   with. A member of `Struct.new(:items)` / `Data.define(:items)` is the
   record class's own reader and writer the same way, and so are the keyword
   naming it in a constructor call (`Group.new(items: v)`) and the member
   names the each_pair a Struct is given yields (synth_struct_each): none
   reaches another class's `items`. */
static char *oa_defining_symbols(Compiler *c, int nc) {
  const NodeTable *nt = c->nt;
  char *attr_sym = (char *)calloc(nc, 1);
  if (!attr_sym) { fprintf(stderr, "oom\n"); exit(1); }
  NT_FOREACH_KIND(nt, NK_SymbolNode, id) {
    if (id >= nc) break;
    Scope *ssc = comp_scope_of(c, id);
    if (ssc && scope_is_struct_synth(c, (int)(ssc - c->scopes))) attr_sym[id] = 1;
  }
  const char *cnames[7] = { "new", "[]", "define", "attr", "attr_reader", "attr_writer", "attr_accessor" };
  for (int ni = 0; ni < 7; ni++) {
    const char *cn = cnames[ni];
    int is_sc = ni < 2, is_at = ni >= 3;
    for (int id = an_calls_named_first(c, cn); id >= 0; id = an_calls_named_next(id)) {
      if (id >= nc || nt_kind(nt, id) != NK_CallNode) continue;
      int recv = nt_ref(nt, id, "receiver");
      int aa = nt_ref(nt, id, "arguments"); int aan = 0;
      const int *aav = aa >= 0 ? nt_arr(nt, aa, "arguments", &aan) : NULL;
      if (class_def_is_record_call(nt, id) || (recv < 0 && is_at)) {
        for (int k = 0; k < aan; k++) if (aav[k] >= 0 && aav[k] < nc) attr_sym[aav[k]] = 1;
        continue;
      }
      if (!is_sc || recv < 0) continue;
      NodeKind rk = nt_kind(nt, recv);
      int rc = (nt_is_const_ref_kind(rk)) ? const_node_class_index(c, recv) : -1;
      if (rc < 0 || !c->classes[rc].is_struct) continue;
      for (int k = 0; k < aan; k++) {
        if (nt_kind(nt, aav[k]) != NK_KeywordHashNode) continue;
        int en = 0; const int *el = nt_arr(nt, aav[k], "elements", &en);
        for (int e = 0; e < en; e++) {
          int key = nt_kind(nt, el[e]) == NK_AssocNode ? nt_ref(nt, el[e], "key") : -1;
          if (key >= 0 && key < nc && nt_kind(nt, key) == NK_SymbolNode) attr_sym[key] = 1;
        }
      }
    }
  }
  return attr_sym;
}

/* The one class of the program whose synthesized reader `nm` a call on the
   boxed receiver recv reaches, by the class facts (#8530): a class the facts
   bound and leave in, with the reader; any other member answers no `nm` at
   all (a builtin or a class without the name raises NoMethodError). -1 when
   the facts do not bound recv, or a second class, a class object or a method
   of the name could answer the call `id`. The call then reads that class's
   slot as a reader call on a receiver of the class does. */
static int oa_fact_reader_class(Compiler *c, int id, int recv, const char *nm) {
  const ClsSet *s = recv >= 0 ? cls_fact_node(c, recv) : NULL;
  if (!s || s->all || s->os || (s->bv && builtin_method_known_any(nm))) return -1;
  int k = -1;
  MethodLookup ml = { .def_class = -1 };
  for (int m = cls_set_next(s, -1); m >= 0; m = cls_set_next(s, m)) {
    if (m >= c->nclasses || !cls_fact_bounded(c, m)) return -1;
    if (call_target(c, id, m, nm, 0, &ml) >= 0) return -1;
    if (ml.kind != ML_ATTR) continue;
    if (k >= 0) return -1;
    k = m;
  }
  return k;
}

/* Method s ends in an each-family walk with a block while its return is
   still untyped (nil or unknown): the walk answers the walked array once
   inference reaches it. A list a reader call on a boxed value reads
   (oa_fact_reader_class) can narrow in the round its receiver is first
   typed, before that; with no return slot to join it then, the method's
   value came out a nil and an sp_PtrArray * apart, boxed. */
static int oa_untyped_walk_tail(Compiler *c, int s) {
  const NodeTable *nt = c->nt;
  TyKind r = c->scopes[s].ret;
  int t = r == TY_NIL || r == TY_UNKNOWN ? scope_body_last(c, s) : -1;
  if (t < 0 || nt_kind(nt, t) != NK_CallNode || !nt_name_has(nt, t, BN_EACH_WALK_OR_WITH_INDEX)) return 0;
  int b = nt_ref(nt, t, "block");
  return b >= 0 && nt_kind(nt, b) == NK_BlockNode;
}

/* narrow_object_arrays step 5e: a method's value handed to a printer is
   read there and kept nowhere, as a local or ivar read is (oa_call_edges) */
static void oa_printer_claims(Compiler *c, OaCtx *ctx) {
  if (g_promote_mode || !ctx->nret_nodes) return;
  const NodeTable *nt = c->nt;
  const char *pnames[4] = { "p", "pp", "puts", "print" };
  for (int ni = 0; ni < 4; ni++) {
    for (int id = an_calls_named_first(c, pnames[ni]); id >= 0; id = an_calls_named_next(id)) {
      if (id >= ctx->nc || !oa_printer_takes_args(c, ctx, id)) continue;
      int argc = 0; const int *argv = nt_call_args(nt, id, &argc);
      for (int k = 0; k < argc; k++)
        if (argv[k] >= 0 && argv[k] < ctx->nc && ctx->call_ret[argv[k]] >= 0) {
          ctx->claimed[argv[k]] = 1;
          ctx->sl[ctx->call_ret[argv[k]]].printed = 1;
        }
    }
  }
}

/* The empty rows that flowed into component r, a table of rows of class
   cls (OA_CLS_IA or the Float one): 0 when there are none, 1 when every
   one can be built at the row kind, -1 when one cannot. A row whose want
   another producer already gave (the elements of a `[[], []]` literal, or
   a row pushed into, which widen_nested_literals takes boxed while their
   kind is still open) would be built at that one, a poly array the table
   reads back as an sp_IntArray * -- a length of 8 and the poly array's
   storage as its elements, and a push into it lost. */
static int oa_empty_rows(Compiler *c, const OAS *root, int cls) {
  TyKind rk = oa_row_kind(cls);
  int rows = 0;
  for (const OaInput *e = root->rows; e; e = e->next) {
    int lit = e->node;
    rows = 1;
    if (c->arr_want && lit < c->node_cap && c->arr_want[lit] != TY_UNKNOWN && c->arr_want[lit] != rk) return -1;
  }
  return rows;
}

/* Is slot s a local of a builtin's Enumerable copy? */
static int oa_enum_copy_param(Compiler *c, const OAS *s) {
  const char *mn = s->sidx >= 0 && s->sidx < c->nscopes ? c->scopes[s->sidx].name : NULL;
  return !mn || strncmp(mn, "__enum_", 7) == 0;
}
/* narrow_object_arrays' step 4b: a call on another call's value. Its
   receiver is the slot that call answers (call_ret: a method's return slot,
   a filter's result), so `f(a).size` or `a.select { }.each { }` is a
   receiver use of it as `b = f(a); b.size` is one of b, and a parameter
   funded by such a call (oa_note_call_arg) shares that slot's C type. Again
   until nothing new settles: a chain's link answers the slot the next one
   is called on (`f(a).select { }.size`). Each call is decided once, the
   first round its receiver answers a slot. */
static void oa_call_value_uses(Compiler *c, OaCtx *ctx, const unsigned char *dead) {
  const NodeTable *nt = c->nt;
  int nc = ctx->nc;
  int fallback = !ctx->par;
  if (!fallback) {
    for (int q = 0; q < ctx->nret_nodes; q++) {
      int recv = ctx->ret_nodes[q];
      if (recv < 0 || recv >= nc || ctx->call_ret[recv] < 0 || ctx->claimed[recv] || ctx->read_slot[recv] >= 0) continue;
      if (oa_par_shared(nt, recv)) { fallback = 1; break; }
      int id = ctx->par[recv];
      if (id < 0 || id >= nc || nt_kind(nt, id) != NK_CallNode || nt_ref(nt, id, "receiver") != recv) continue;
      if (dead && dead[id]) continue;
      int rr = nt_ref(nt, recv, "receiver");
      if ((rr < 0 || nt_kind(nt, rr) == NK_SelfNode) && nt_name_has(nt, id, BN_ARRAY_PUSH_FAMILY)) continue;
      oa_recv_use(c, ctx, ctx->call_ret[recv], id, recv);
    }
  }
  if (fallback && ctx->nret_nodes > 0) {
    char *seen = (char *)sp_xcalloc((size_t)nt->count, 1);
    for (int more = 1; more; ) {
      more = 0;
      NT_FOREACH_KIND(nt, NK_CallNode, id) {
        if (seen[id] || (dead && dead[id])) continue;
        int recv = nt_ref(nt, id, "receiver");
        if (recv < 0 || recv >= nc || ctx->call_ret[recv] < 0 || ctx->claimed[recv] || ctx->read_slot[recv] >= 0) continue;
        int rr = nt_ref(nt, recv, "receiver");
        if ((rr < 0 || nt_kind(nt, rr) == NK_SelfNode) && nt_name_has(nt, id, BN_ARRAY_PUSH_FAMILY)) continue;
        seen[id] = 1;
        oa_recv_use(c, ctx, ctx->call_ret[recv], id, recv);
        more = 1;
      }
    }
    free(seen);
  }
  for (int k = 0; k < g_oa_carg_n; k++) {
    int a = g_oa_carg_node[k];
    if (a >= 0 && a < nc && ctx->call_ret[a] >= 0) {
      oa_uf_union(ctx->sl, ctx->call_ret[a], g_oa_carg_slot[k]);
      g_oa_carg_node[k] = -1;
    }
    /* a map with a block builds a new Array, classified as one a local is written is (not an Enumerable copy's
       receiver: oa_call_edges takes no rows there) */
    else if (a >= 0 && is_map_alias(nt_str(nt, a, "name")) && nt_ref(nt, a, "block") >= 0 && !oa_enum_copy_param(c, &ctx->sl[g_oa_carg_slot[k]])) {
      oa_classify_value(c, ctx->sl, ctx->n, ctx->read_slot, ctx->call_ret, ctx->claimed, g_oa_carg_slot[k], a);
      g_oa_carg_node[k] = -1;
    }
    else if (a >= 0) {
      ctx->sl[g_oa_carg_slot[k]].alive = 0;
    }
  }
}
/* A parameter's default is one more value it may hold, classified like a
   local's write and, a literal, built at the narrowed kind as a caller's
   literal argument is (oa_call_edges). Left out, a parameter every caller
   passes `[Info.new]` narrowed to the object array while its `= [Info.new]`
   default stayed the poly array: infer_default_param_types joined the two
   to the poly scalar, the write pass put the pin back, and the fixpoint ran
   to its cap. An empty `[]` default adds no value: a call that leaves it out
   builds it at the parameter's kind (emit_empty_literal_as). */
static void oa_param_defaults(Compiler *c, OAS *sl, int n, const int *read_slot, const int *call_ret,
                              char *claimed, const unsigned char *dead) {
  const NodeTable *nt = c->nt;
  for (int i = 0; i < n; i++) {
    LocalVar *plv = sl[i].lv;
    if (!plv || !plv->is_param || !plv->name) continue;
    Scope *M = &c->scopes[sl[i].sidx];
    int v = -1;
    for (int k = 0; k < M->nparams; k++)
      if (M->pnames[k] && sp_streq(M->pnames[k], plv->name)) { v = M->pdefault[k]; break; }
    if (v < 0 || (dead && dead[v]) || is_empty_array_literal(nt, v, c->node_cap)) continue;
    oa_classify_value(c, sl, n, read_slot, call_ret, claimed, i, v);
    if (nt_kind(nt, v) == NK_ArrayNode || oa_built_array_arg(c, v)) oa_note_src(i, v);
  }
}
/* The multi-write a target is one of, when its value is a call (`x, y =
   m(...)`): step 5f decides such a target, where the call's tuple may hand
   it an element of a slot. Else -1. */
static int oa_masgn_call_of(const NodeTable *nt, const int *par, int tgt) {
  int mw = par[tgt];
  if (mw < 0 || nt_kind(nt, mw) != NK_MultiWriteNode) return -1;
  int v = nt_ref(nt, mw, "value");
  return v >= 0 && nt_kind(nt, v) == NK_CallNode ? mw : -1;
}
/* Multi-write mw takes a tuple of en elements apart and throws its value
   away: en plain targets on the left, no splat and none after it, and a
   value nothing reads (oa_value_dropped). A method's last statement, or a
   block's whose call reads its value, hands the tuple on. */
static int oa_masgn_takes_apart(Compiler *c, int mw, int en) {
  const NodeTable *nt = c->nt;
  int ln = 0, rn = 0;
  nt_arr(nt, mw, "lefts", &ln);
  nt_arr(nt, mw, "rights", &rn);
  if (ln != en || rn != 0 || nt_ref(nt, mw, "rest") >= 0) return 0;
  return oa_value_dropped(c, mw);
}
/* Call id of a method answering a tuple of en elements is taken apart where
   it lands: the value of a multi-write that takes it apart (above). */
static int oa_call_taken_apart(Compiler *c, const int *par, int id, int en) {
  const NodeTable *nt = c->nt;
  int mw = par[id];
  return mw >= 0 && nt_kind(nt, mw) == NK_MultiWriteNode && nt_ref(nt, mw, "value") == id &&
         oa_masgn_takes_apart(c, mw, en);
}
/* The slot a multi-write's local or constant target writes, or -1. */
static int oa_target_slot(Compiler *c, OAS *sl, int n, int t) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, t) == NK_ConstantTargetNode) {
    LocalVar *cv = comp_const_at(c, t);
    return cv ? oa_find(sl, n, OA_CONST, cv) : -1;
  }
  if (nt_kind(nt, t) != NK_LocalVariableTargetNode) return -1;
  LocalVar *lv = oa_scope_local_node(c, t);
  return lv ? oa_find_named(c, sl, n, c->nscope[t], lv) : -1;
}
/* Step 5f: `x, y = m(...)` where m answers a fixed tuple (`[a, b]` last, or
   `return a, b`) and every call of m is taken apart so: target i holds
   element i itself (the tuple boxes the pointer array and the target
   unboxes the same one), so element i is its source as `x = a` would
   be. A table built in m and handed out with another value reached
   its caller only boxed. A method a Symbol, a String or a super names,
   one with a call of its name anywhere else, and one with another def of
   its name (a subclass's override, a class method beside it) may hand
   the tuple on whole, or another method's tuple may reach its targets;
   any other multi-write from a call is unmodeled, as step 3 has it.
   (tup_en[R]: the tuple's size where some multi-write takes m's apart,
   -1 once m is found to hand it on.) */
static void oa_tuple_targets(Compiler *c, OAS *sl, int n, const int *read_slot, const int *call_ret,
                             char *claimed, const int *par, const unsigned char *dead, int nc) {
  const NodeTable *nt = c->nt;
  int *tup_en = (int *)sp_xcalloc((size_t)(n > 0 ? n : 1), sizeof(int));
  ANameHash tup_names; memset(&tup_names, 0, sizeof tup_names);
  NT_FOREACH_KIND(nt, NK_MultiWriteNode, mw) {
    if (mw >= nc) break;
    int v = nt_ref(nt, mw, "value");
    if (v < 0 || v >= nc || nt_kind(nt, v) != NK_CallNode || call_ret[v] < 0) continue;
    int R = call_ret[v];
    const int *els = NULL;
    int en = multi_return_elem_nodes(c, v, &els);
    const char *mn = c->scopes[sl[R].sidx].name;
    if (en > 0 && mn && comp_scope_of(c, els[0]) == &c->scopes[sl[R].sidx] && !tup_en[R]) {
      tup_en[R] = en;
      if (!anh_has(&tup_names, mn)) anh_add(&tup_names, mn);
    }
  }
  /* the candidates of each name, chained (tup_head by the name's index in
     tup_names), so a node of the name visits only its own */
  if (tup_names.n) {
    int *tup_head = (int *)sp_xmalloc(sizeof(int) * (size_t)tup_names.n);
    int *tup_next = (int *)sp_xmalloc(sizeof(int) * (size_t)(n > 0 ? n : 1));
    for (int k = 0; k < tup_names.n; k++) tup_head[k] = -1;
    for (int R = 0; R < n; R++) {
      if (tup_en[R] <= 0) continue;
      int k = anh_find(&tup_names, c->scopes[sl[R].sidx].name);
      tup_next[R] = tup_head[k]; tup_head[k] = R;
    }
    /* one walk over the program vets every such method's ways in */
    const NodeKind tk[6] = {
      NK_SymbolNode, NK_StringNode, NK_CallNode, NK_DefNode, NK_SuperNode, NK_ForwardingSuperNode
    };
    for (int ki = 0; ki < 6; ki++) {
      NodeKind k = tk[ki];
      NT_FOREACH_KIND(nt, k, id) {
        if (id >= nc) break;
        const char *nm = k == NK_SymbolNode ? nt_str(nt, id, "value") :
                         k == NK_StringNode ? nt_str(nt, id, "content") :
                         k == NK_CallNode || k == NK_DefNode ? nt_str(nt, id, "name") : NULL;
        if (nt_is_super_kind(k)) {
          Scope *ss = comp_scope_of(c, id);
          nm = ss ? ss->name : NULL;
        }
        int hk = nm ? anh_find(&tup_names, nm) : -1;
        if (hk < 0) continue;
        for (int R = tup_head[hk]; R >= 0; R = tup_next[R]) {
          if (tup_en[R] <= 0) continue;
          if (k == NK_DefNode) {
            if (id != c->scopes[sl[R].sidx].def_node) tup_en[R] = -1;
            continue;
          }
          if (k != NK_CallNode || call_ret[id] != R || !oa_call_taken_apart(c, par, id, tup_en[R]) ||
              (dead && dead[id])) tup_en[R] = -1;
        }
      }
    }
    free(tup_head); free(tup_next);
  }
  anh_free(&tup_names);
  NT_FOREACH_KIND(nt, NK_MultiWriteNode, mw) {
    if (mw >= nc) break;
    int v = nt_ref(nt, mw, "value");
    if (v < 0 || v >= nc || nt_kind(nt, v) != NK_CallNode) continue;
    int ln = 0, rn = 0;
    const int *lefts = nt_arr(nt, mw, "lefts", &ln);
    const int *rights = nt_arr(nt, mw, "rights", &rn);
    const int *els = NULL;
    int R = call_ret[v];
    int ok = R >= 0 && tup_en[R] > 0 && multi_return_elem_nodes(c, v, &els) == tup_en[R] &&
             comp_scope_of(c, els[0]) == &c->scopes[sl[R].sidx];
    /* taken apart into locals and constants, the call is claimed here, so
       step 6 does not kill its return slot; an ivar target keeps it unclaimed */
    int taken = ok;
    for (int side = 0; side < 2 && taken; side++) {
      const int *ts = side ? rights : lefts;
      int tn = side ? rn : ln;
      for (int i = 0; ts && i < tn && taken; i++) {
        NodeKind tk = nt_kind(nt, ts[i]);
        if (tk != NK_LocalVariableTargetNode && tk != NK_ConstantTargetNode) taken = 0;
      }
    }
    if (taken) claimed[v] = 1;
    for (int side = 0; side < 2; side++) {
      const int *ts = side ? rights : lefts;
      int tn = side ? rn : ln;
      for (int i = 0; ts && i < tn; i++) {
        int X = oa_target_slot(c, sl, n, ts[i]);
        if (X < 0) continue;
        if (ok) oa_classify_value(c, sl, n, read_slot, call_ret, claimed, X, els[i]);
        else sl[X].alive = 0;
      }
    }
  }
  free(tup_en);
}
/* narrow_object_arrays step 6: a return slot no call site reached is killed,
   as a method entered by a route this pass never saw, unless no such route
   can read its value:
   - an --ext-entry or --ext-class method is entered by the host, through the
     header written from the types this pass leaves;
   - a method nothing in the program names (no call, Symbol or String spells
     it) is never entered at all, unless a route this pass does not see
     enters it by a name no call spells (oa_entered_unseen: a pattern's
     deconstruct, a runtime protocol, an operator, a setter), whose caller
     reads the value boxed.
   Killed, the slot took down the component its value joined: an ivar whose
   `select` an exported method answered stayed a poly array, and a call on one
   of its elements went through the boxed dispatch. */
/* Every name a call, a Symbol or a String spells, gathered on the first ask
   of a round. A send, a Method or the like whose name is not a literal may
   reach any method, and then every name counts as spelled. */
typedef struct OaSpelled { ANameHash h; int built, any; } OaSpelled;
static int oa_name_spelled(Compiler *c, OaSpelled *nm, const char *name) {
  const NodeTable *nt = c->nt;
  if (!nm->built) {
    /* Check first whether any computed send/Method/respond_to? marks every name
       as spelled: if so, skip building the full name hash table altogether. */
    NT_FOREACH_KIND(nt, NK_CallNode, k) {
      if (!nt_name_has(nt, k, BN_METHOD_NAME_REFLECTION)) continue;
      const char *v = nt_str(nt, k, "name");
      if (!v || !(is_method_handoff_name(v) || sp_streq(v, "respond_to?"))) continue;
      int an; const int *av = nt_call_args(nt, k, &an);
      NodeKind ak = an > 0 ? nt_kind(nt, av[0]) : NK_CallNode;
      if (!nt_is_str_or_sym_kind(ak)) { nm->any = 1; break; }
    }
    if (!nm->any) {
      NT_FOREACH_KIND(nt, NK_CallNode, k) {
        const char *v = nt_str(nt, k, "name");
        if (v && !anh_has(&nm->h, v)) anh_add(&nm->h, v);
      }
      NT_FOREACH_KIND(nt, NK_SymbolNode, k) { const char *v = nt_str(nt, k, "value"); if (v && !anh_has(&nm->h, v)) anh_add(&nm->h, v); }
      NT_FOREACH_KIND(nt, NK_StringNode, k) { const char *v = nt_str(nt, k, "content"); if (v && !anh_has(&nm->h, v)) anh_add(&nm->h, v); }
    }
    nm->built = 1;
  }
  return nm->any || anh_has(&nm->h, name);
}
static int oa_call_value_dropped(Compiler *c, const int *par, OaSpelled *named, int v, int depth);
/* May call reach a method of class ci (cm: a class method)? A call on
   self in a method of a class no instance of which is one of ci's cannot,
   and nor can one whose receiver's class facts leave ci out
   (an_recv_may_reach_class). A block that may change self (instance_eval,
   define_method, ...) between the call and its method keeps it reachable. */
static int oa_call_may_reach_class(Compiler *c, const int *par, int call, int ci, int cm) {
  const NodeTable *nt = c->nt;
  static const char *const reselfs[] = {
    "instance_eval", "instance_exec", "class_eval", "class_exec", "module_eval", "module_exec",
    "define_method", "define_singleton_method", "new", "define", NULL };
  if (ci < 0) return 1;
  int recv = nt_ref(nt, call, "receiver");
  if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) return an_recv_may_reach_class(c, recv, ci, cm);
  for (int q = par[call]; q >= 0 && nt_kind(nt, q) != NK_DefNode; q = par[q]) {
    if (nt_kind(nt, q) == NK_ProgramNode) return 1;
    if (nt_kind(nt, q) != NK_BlockNode) continue;
    int bc = par[q];
    const char *bn = bc >= 0 && nt_kind(nt, bc) == NK_CallNode ? nt_str(nt, bc, "name") : NULL;
    if (!bn || str_in(bn, reselfs)) return 1;
  }
  int sc = call < c->node_cap && c->nscope ? c->nscope[call] : -1;
  if (sc < 0 || sc >= c->nscopes || c->scopes[sc].class_id < 0 || c->scopes[sc].is_cmethod != cm) return 1;
  return an_instances_meet(c, c->scopes[sc].class_id, ci);
}
/* Whether the name is written only as the name of calls that throw their
   value away (oa_call_value_dropped): no Symbol or String spells it, no
   computed send may reach it (OaSpelled.any), and no super in a method of
   the name reads the one it overrides. Only the calls that may reach a
   method of class ci count (oa_call_may_reach_class). */
static int oa_name_only_dropped_calls(Compiler *c, const int *par, OaSpelled *named, const char *name, int depth,
                                      int ci, int cm) {
  const NodeTable *nt = c->nt;
  oa_name_spelled(c, named, name);
  if (named->any || an_name_run_spelled(c, name)) return 0;
  NodeKind sk[2] = { NK_SuperNode, NK_ForwardingSuperNode };
  for (int j = 0; j < 2; j++) {
    int ns = 0; const int *ss = nt_nodes_of_kind(nt, sk[j], &ns);
    for (int i = 0; i < ns; i++) {
      int q = par[ss[i]];
      while (q >= 0 && nt_kind(nt, q) != NK_DefNode) q = par[q];
      const char *dn = q >= 0 ? nt_str(nt, q, "name") : NULL;
      if (!dn || sp_streq(dn, name)) return 0;
    }
  }
  for (int k = an_calls_named_first(c, name); k >= 0; k = an_calls_named_next(k))
    if (nt_kind(nt, k) == NK_CallNode && oa_call_may_reach_class(c, par, k, ci, cm) &&
        !oa_call_value_dropped(c, par, named, k, depth))
      return 0;
  return 1;
}
static void oa_unreached_returns(Compiler *c, OAS *sl, int n, OaSpelled *named, const int *par) {
  for (int i = 0; i < n; i++) {
    if (sl[i].lv || sl[i].ici >= 0 || sl[i].saw_call) continue;
    Scope *M = &c->scopes[sl[i].sidx];
    if (M->is_ext_entry || M->is_ext_method) continue;
    if (M->name && !oa_entered_unseen(M) && !oa_name_spelled(c, named, M->name)) continue;
    /* (a name only calls throw away: none reads this method's value) */
    if (M->name && !oa_entered_unseen(M) && oa_name_only_dropped_calls(c, par, named, M->name, 0, M->class_id, M->is_cmethod)) continue;
    sl[i].alive = 0;
  }
}
/* Is scope s a method nothing can enter: a def no call, Symbol or String
   names, and none a route this pass does not see enters (oa_entered_unseen:
   an --ext-entry or --ext-class method, a runtime protocol, method_missing,
   a pattern's deconstruct, an operator or a setter)? A
   call in it never runs, so a dynamic receiver there reaches no slot: a
   reader such a method calls on an untyped parameter kept the ivar of every
   class with that reader boxed (oa_unreached_returns asks the same of a
   return slot). A block is its own scope with no name, and stays in. */
static int oa_scope_never_entered(Compiler *c, OaSpelled *named, int s) {
  if (s <= 0 || s >= c->nscopes) return 0;
  Scope *M = &c->scopes[s];
  if (!M->name || M->def_node < 0 || oa_entered_unseen(M) || sp_streq(M->name, "initialize")) return 0;
  return !oa_name_spelled(c, named, M->name);
}
/* A pass that starts each round from the same shape resets the program's
   slots it narrowed last round (constants put back on the poly array) and
   derives them again. Each such write moves the program's version, and a
   move of it ends every answer infer_type's memo keeps, round after round,
   though the slots nearly always come back as they were. As
   infer_write_types does for the scopes it resets (#10325), the version is
   put back when the pass moved it only through those slots' types and
   every constant and global ends as it began; what was derived off the
   reset state goes. */
typedef struct { unsigned long ver, at, moves, slot_moves; LocalVar *consts, *gvars; int nconsts, ngvars; } AnProgramSlots;
static void an_program_slots_note(Compiler *c, AnProgramSlots *ps) {
  ps->ver = comp_global_ver; ps->at = comp_ty_edits;
  ps->moves = comp_global_moves; ps->slot_moves = comp_slot_global_moves;
  ps->nconsts = c->nconsts; ps->ngvars = c->ngvars;
  ps->consts = sp_xmalloc(sizeof(LocalVar) * (size_t)(c->nconsts + 1));
  ps->gvars = sp_xmalloc(sizeof(LocalVar) * (size_t)(c->ngvars + 1));
  if (c->nconsts) memcpy(ps->consts, c->consts, sizeof(LocalVar) * (size_t)c->nconsts);
  if (c->ngvars) memcpy(ps->gvars, c->gvars, sizeof(LocalVar) * (size_t)c->ngvars);
}
static void an_program_slots_settle(Compiler *c, AnProgramSlots *ps) {
  if (comp_global_ver != ps->ver &&
      comp_global_moves - ps->moves == comp_slot_global_moves - ps->slot_moves &&
      c->nconsts == ps->nconsts && c->ngvars == ps->ngvars &&
      (!c->nconsts || memcmp(c->consts, ps->consts, sizeof(LocalVar) * (size_t)c->nconsts) == 0) &&
      (!c->ngvars || memcmp(c->gvars, ps->gvars, sizeof(LocalVar) * (size_t)c->ngvars) == 0)) {
    comp_global_ver = ps->ver;
    infer_memo_forget_since(c, ps->at);
  }
  free(ps->consts); free(ps->gvars);
}
static int oa_bn_has_alive(const OaByName *oa_bn, const OAS *sl, const char *nm) {
  for (int pi = oa_byname_first(oa_bn, nm); pi >= 0; pi = oa_bn->next[pi])
    if (sl[pi].alive) return 1;
  return 0;
}
static void oa_build_call_names(Compiler *c, OAS *sl, int n, const OaByName *oa_bn,
                                OaDynInit *dyn_init,
                                ANameHash *out, ANameHash *cm_out,
                                ANameHash *always_resolve, ANameHash *meth_names,
                                int *aref_is_slot, int *has_init_slot, int *has_aref_ctor) {
  memset(out, 0, sizeof *out);
  memset(cm_out, 0, sizeof *cm_out);
  memset(always_resolve, 0, sizeof *always_resolve);
  memset(meth_names, 0, sizeof *meth_names);
  *has_aref_ctor = 0;
  for (int i = 0; i < oa_bn->names.n; i++)
    if (!anh_has(out, oa_bn->names.key[i])) anh_add(out, oa_bn->names.key[i]);
  for (int i = 0; i < n; i++) {
    if (sl[i].sidx < 0 || (sl[i].lv && !sl[i].lv->is_param)) continue;
    const Scope *sc = &c->scopes[sl[i].sidx];
    if (sc->name) {
      /* Return slots, and param slots carrying store_val_src (whose element
         evidence propagates into ivar_oa_conflict even when dead), must always
         be resolved. Other param slots go into meth_names for arg checks. */
      if (!sl[i].lv || sl[i].lv->store_val_src) {
        if (!anh_has(always_resolve, sc->name)) anh_add(always_resolve, sc->name);
      } else if (!anh_has(meth_names, sc->name)) {
        anh_add(meth_names, sc->name);
      }
    }
    if (sc->shadow_user) {
      if (!anh_has(out, sc->shadow_user)) anh_add(out, sc->shadow_user);
      if (!anh_has(always_resolve, sc->shadow_user)) anh_add(always_resolve, sc->shadow_user);
    }
    if (sc->is_cmethod) {
      if (sc->name && !anh_has(cm_out, sc->name)) anh_add(cm_out, sc->name);
      if (sc->shadow_user && !anh_has(cm_out, sc->shadow_user)) anh_add(cm_out, sc->shadow_user);
    }
  }
  /* Only pull in aliases whose target can reach a candidate slot's method name
     (closed to a fixpoint for chained aliases). Every alias name goes into
     always_resolve because oa_byname indexes slots by scope/ivar name, not alias. */
  for (int added = 1; added; ) {
    added = 0;
    for (int k = 0; k < c->nclasses; k++)
      for (int a = 0; a < c->classes[k].naliases; a++) {
        const char *anew = c->classes[k].alias_new[a], *aold = c->classes[k].alias_old[a];
        if (!anew || !aold) continue;
        if (anh_has(out, aold)) {
          if (!anh_has(out, anew)) { anh_add(out, anew); added = 1; }
          if (!anh_has(always_resolve, anew)) anh_add(always_resolve, anew);
        }
        if (anh_has(cm_out, aold) && !anh_has(cm_out, anew)) { anh_add(cm_out, anew); added = 1; }
      }
  }
  *aref_is_slot = anh_has(out, "[]");
  *has_init_slot = anh_has(out, "initialize");
  /* `new` reaches initialize; `[]` reaches Struct#initialize via cplan_as_new
     only when c->has_record, no class defines a class method `[]`, and at least
     one Struct class can reach an initialize param slot. */
  if (*has_init_slot) {
    if (!anh_has(out, "new")) anh_add(out, "new");
    if (!anh_has(cm_out, "new")) anh_add(cm_out, "new");
    if (c->has_record) {
      int ncc = 0;
      comp_cmethod_candidates(c, "[]", &ncc);
      if (ncc == 0) {
        if (dyn_init && dyn_init->has_any_lv && !dyn_init->built)
          oa_dyn_init_build(c, sl, n, dyn_init);
        if (dyn_init && dyn_init->nstruct > 0) {
          *has_aref_ctor = 1;
          if (!anh_has(out, "[]")) anh_add(out, "[]");
          if (!anh_has(cm_out, "[]")) anh_add(cm_out, "[]");
        }
      }
    }
  }
}
static void oa_build_slot_syms(Compiler *c, const OAS *sl, int n, ANameHash *out) {
  memset(out, 0, sizeof *out);
  for (int i = 0; i < n; i++) {
    if (sl[i].ici >= 0) {
      const char *ivn = c->classes[sl[i].ici].ivars[sl[i].iiv];
      if (!anh_has(out, ivn)) anh_add(out, ivn);
      if (!anh_has(out, ivn + 1)) anh_add(out, ivn + 1);
    }
    else if (sl[i].sidx == OA_CONST) {
      if (!anh_has(out, sl[i].lv->name)) anh_add(out, sl[i].lv->name);
    }
    else if (!sl[i].lv && c->scopes[sl[i].sidx].name) {
      if (!anh_has(out, c->scopes[sl[i].sidx].name)) anh_add(out, c->scopes[sl[i].sidx].name);
    }
  }
}
static void oa_collect_spelled(Compiler *c, const OAS *sl, int n, int nc, ANameHash *spelled, ANameHash *supered) {
  const NodeTable *nt = c->nt;
  ANameHash slot_syms;
  oa_build_slot_syms(c, sl, n, &slot_syms);
  char *attr_sym = slot_syms.n ? oa_defining_symbols(c, nc) : NULL;
  memset(spelled, 0, sizeof *spelled);
  memset(supered, 0, sizeof *supered);
  if (slot_syms.n) {
    NT_FOREACH_KIND(nt, NK_SymbolNode, id) {
      const char *mn = nt_str(nt, id, "value");
      if (!mn || !anh_has(&slot_syms, mn) || (attr_sym && id < nc && attr_sym[id])) continue;
      if (!anh_has(spelled, mn)) anh_add(spelled, mn);
    }
    const NodeKind sk[2] = { NK_SuperNode, NK_ForwardingSuperNode };
    for (int ki = 0; ki < 2; ki++)
      NT_FOREACH_KIND(nt, sk[ki], id) {
        Scope *ssc = comp_scope_of(c, id);
        const char *mn = ssc ? ssc->name : NULL;
        if (!mn || !anh_has(&slot_syms, mn)) continue;
        if (!anh_has(spelled, mn)) anh_add(spelled, mn);
        if (!anh_has(supered, mn)) anh_add(supered, mn);
      }
  }
  anh_free(&slot_syms);
  free(attr_sym);
}
typedef struct { char **wn; int *wcls; int n, cap; } OaIvWriters;
static void oa_iv_writer_add(OaIvWriters *w, int rcls, const char *attr) {
  for (int k = 0; k < w->n; k++)
    if (w->wcls[k] == rcls && sp_streq(w->wn[k], attr)) return;
  if (w->n >= w->cap) {
    w->cap = w->cap ? w->cap * 2 : 16;
    w->wn = (char **)sp_xrealloc(w->wn, sizeof(char *) * (size_t)w->cap);
    w->wcls = (int *)sp_xrealloc(w->wcls, sizeof(int) * (size_t)w->cap);
  }
  w->wcls[w->n] = rcls;
  w->wn[w->n++] = sp_xstrdup(attr);
}
static void oa_kill_iv_writers(Compiler *c, OAS *sl, int n, const ANameHash *ivnames) {
  const NodeTable *nt = c->nt;
  if (!ivnames->n) return;
  OaIvWriters w = {0};
  /* For CallNode, look up each ivar's `<name>=` setter directly in the call
     index instead of scanning every CallNode in the program. */
  for (int ni = 0; ni < ivnames->n; ni++) {
    const char *attr = ivnames->key[ni];
    char sname[302];
    size_t alen = attr ? strlen(attr) : 0;
    if (!alen || alen + 2 > sizeof sname) continue;
    memcpy(sname, attr, alen); sname[alen] = '='; sname[alen + 1] = '\0';
    for (int id = an_calls_named_first(c, sname); id >= 0; id = an_calls_named_next(id)) {
      if (nt_kind(nt, id) != NK_CallNode) continue;
      int recv = nt_ref(nt, id, "receiver");
      TyKind rt = recv >= 0 ? infer_type(c, recv) : TY_UNKNOWN;
      int rcls = ty_is_object(rt) ? ty_object_class(rt) : -1;
      if (rcls >= c->nclasses) rcls = -1;
      oa_iv_writer_add(&w, rcls, attr);
    }
  }
  const NodeKind w_kinds[5] = {
    NK_CallTargetNode, NK_SymbolNode,
    NK_CallOperatorWriteNode, NK_CallAndWriteNode, NK_CallOrWriteNode
  };
  for (int ki = 0; ki < 5; ki++) {
    NodeKind ty_k = w_kinds[ki];
    int trim = ki < 2;
    NT_FOREACH_KIND(nt, ty_k, id) {
      const char *nm = ty_k == NK_SymbolNode ? nt_str(nt, id, "value") : nt_str(nt, id, "name");
      if (!nm) continue;
      const char *attr = trim ? setter_base(nm) : nm;
      if (!attr || !anh_has(ivnames, attr)) continue;
      int rcls = -1;
      if (ty_k != NK_SymbolNode) {
        int recv = nt_ref(nt, id, "receiver");
        TyKind rt = recv >= 0 ? infer_type(c, recv) : TY_UNKNOWN;
        if (ty_is_object(rt)) rcls = ty_object_class(rt);
        if (rcls >= c->nclasses) rcls = -1;
      }
      oa_iv_writer_add(&w, rcls, attr);
    }
  }
  for (int i = 0; w.n && i < n; i++) {
    if (sl[i].ici < 0 || !sl[i].alive) continue;
    const char *bare = c->classes[sl[i].ici].ivars[sl[i].iiv] + 1;
    for (int k = 0; k < w.n && sl[i].alive; k++) {
      if (!sp_streq(w.wn[k], bare)) continue;
      if (w.wcls[k] >= 0 && is_descendant(c, w.wcls[k], sl[i].ici)) { sl[i].alive = 0; break; }
      for (int a = sl[i].ici; a >= 0; a = c->classes[a].parent)
        if (w.wcls[k] < 0 || a == w.wcls[k]) { sl[i].alive = 0; break; }
    }
  }
  for (int k = 0; k < w.n; k++) free(w.wn[k]);
  free(w.wn); free(w.wcls);
}

static void oa_classify_const_writes(Compiler *c, OaCtx *ctx) {
  const NodeTable *nt = c->nt;
  OAS *sl = ctx->sl;
  int n = ctx->n;
  const NodeKind cw_kinds[10] = {
    NK_ConstantPathWriteNode, NK_ConstantPathOrWriteNode, NK_ConstantPathOperatorWriteNode, NK_ConstantPathAndWriteNode,
    NK_ConstantWriteNode, NK_ConstantOrWriteNode, NK_ConstantOperatorWriteNode, NK_ConstantAndWriteNode,
    NK_ConstantTargetNode, NK_ConstantPathTargetNode
  };
  for (int ki = 0; ki < 10; ki++) {
    NodeKind ty_k = cw_kinds[ki];
    int is_path = ki < 4;
    NT_FOREACH_KIND(nt, ty_k, id) {
      int tgt = is_path ? nt_ref(nt, id, "target") : -1;
      LocalVar *cv = tgt >= 0 ? comp_const_at(c, tgt) : comp_const_at(c, id);
      int S = cv ? oa_find(sl, n, OA_CONST, cv) : -1;
      if (S < 0) continue;
      if (ty_k == NK_ConstantTargetNode && oa_masgn_call_of(nt, ctx->par, id) >= 0) continue;   /* (step 5f) */
      int v = nt_ref(nt, id, "value");
      if (!((ty_k == NK_ConstantWriteNode || ty_k == NK_ConstantPathWriteNode) && oa_is_value_ok(c, ctx, id))) {
        sl[S].alive = 0;
        continue;
      }
      int lit = oa_frozen_literal(nt, v);
      oa_classify_value(c, sl, n, ctx->read_slot, ctx->call_ret, ctx->claimed, S, lit);
      if (tgt >= 0) ctx->claimed[tgt] = 1;
      if (nt_kind(nt, lit) == NK_ArrayNode) oa_note_src(S, lit);
    }
  }
}

typedef struct {
  OaByName byname;
  OaSpelled named;
  signed char *answers;
  LocalVar **written;
  int nwritten;
  OaPend *pend;
  int npend, cap;
} OaCalls;

/* The subclass search can be repeated for every dynamic call of a name.
   The reader belongs to the slot, so one answer per round suffices. */
static int oa_reader_reachable(Compiler *c, OaCalls *calls, const OAS *slot, int i) {
  if (calls->answers[i] < 0) {
    const char *name = c->classes[slot->ici].ivars[slot->iiv] + 1;
    calls->answers[i] = (signed char)oa_class_may_answer(c, slot->ici, name);
  }
  return calls->answers[i];
}

/* An unknown receiver can reach any matching method allowed by its class
   facts. The caller passes and expects boxed values. A discarded return
   still counts as reached, without exposing its representation. */
static void oa_dynamic_call(Compiler *c, OaCtx *ctx, OaCalls *calls, int id) {
  int recv = nt_ref(c->nt, id, "receiver"), any = -1;
  const char *name = nt_str(c->nt, id, "name");
  for (int i = oa_byname_first(&calls->byname, name); i >= 0; i = calls->byname.next[i]) {
    OAS *slot = &ctx->sl[i];
    if (!slot->alive) continue;
    if (any < 0) any = recv < 0 || cls_fact_unbounded(c, recv);
    if (!any && !oa_recv_may_reach(c, recv, slot)) continue;
    if (slot->ici >= 0) {
      if (oa_reader_reachable(c, calls, slot, i)) slot->alive = 0;
    } else if (!slot->lv && oa_call_value_dropped(c, ctx->par, &calls->named, id, 0)) {
      slot->saw_call = 1;
    } else {
      slot->alive = 0;
    }
  }
}

static void oa_discarded_walks(Compiler *c, OaCtx *ctx, OaSpelled *named) {
  const NodeTable *nt = c->nt;
  /* a walk whose value is a method's, and every call of the method throws
     it away (`def stop = @jobs.each { ... }`), throws it away too. Only the
     28 names accepted by oa_ignores_block_value can ever match. */
  for (int wi = 0; g_oa_walk_names[wi]; wi++) {
    for (int id = an_calls_named_first(c, g_oa_walk_names[wi]); id >= 0; id = an_calls_named_next(id)) {
      if (id >= ctx->nc || nt_kind(nt, id) != NK_CallNode) continue;
      int blk = nt_ref(nt, id, "block");
      if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode || !oa_ignores_block_value(c, id) ||
          oa_is_walk_disc(c, ctx, id) || !oa_call_value_dropped(c, ctx->par, named, id, 0)) continue;
      /* (a mark the on-demand walk would clear when it builds the table) */
      oa_walk_disc_ensure_built(c, ctx);
      ctx->flags[id] = (unsigned char)((ctx->flags[id] & ~OA_WD_MASK) | OA_WD_YES);
    }
  }
}

typedef struct {
  int *v;
  int n, cap;
} OaCallIds;

static void oa_add_call(OaCallIds *ids, int id) {
  SP_VEC_ENSURE(ids->v, ids->cap, ids->n + 1, 128);
  ids->v[ids->n++] = id;
}

/* The index covers calls that read a slot as receiver or argument, and
   calls of candidate names. A shared node has more than one parent, so
   fall back to all calls if the parent map cannot give a complete set. */
static int oa_collect_calls(Compiler *c, const OaCtx *ctx, const ANameHash *names, OaCallIds *ids) {
  const NodeTable *nt = c->nt;
  if (!ctx->par) return 0;
  for (int i = 0; i < ctx->nrnodes; i++) {
    int r = ctx->rnodes[i];
    if (oa_par_shared(nt, r)) return 0;
    int p = ctx->par[r];
    if (p < 0 || p >= ctx->nc) continue;
    if (nt_kind(nt, p) == NK_ArgumentsNode) {
      if (oa_par_shared(nt, p)) return 0;
      p = ctx->par[p];
    }
    if (p >= 0 && p < ctx->nc && nt_kind(nt, p) == NK_CallNode) oa_add_call(ids, p);
  }
  for (int i = 0; i < names->n; i++) {
    const char *name = names->key[i];
    if (!name) continue;
    for (int id = an_calls_named_first(c, name); id >= 0; id = an_calls_named_next(id))
      if (nt_kind(nt, id) == NK_CallNode) oa_add_call(ids, id);
  }
  if (ids->n > 1) {
    qsort(ids->v, (size_t)ids->n, sizeof(int), cmp_int_asc);
    int n = 1;
    for (int i = 1; i < ids->n; i++)
      if (ids->v[i] != ids->v[n - 1]) ids->v[n++] = ids->v[i];
    ids->n = n;
  }
  return 1;
}

/* Ask the same lookup as emission. A user-defined class method gets
   the arguments itself. The builtin constructor passes them to initialize.
   A bare call must search self before top-level functions (#4130). */
static int oa_named_target(Compiler *c, int id, int recv, int ci, const char *name) {
  if (recv >= 0 && ci < 0) return -1;
  int mi = recv < 0 ? comp_self_call_mi(c, id, name) : cplan_cmethod_target(c, id, ci, name, 0);
  if (mi >= 0 || !is_new_name(name)) return mi;
  if (recv < 0) {
    Scope *sc = comp_scope_of(c, id);
    ci = sc && sc->is_cmethod ? sc->class_id : -1;
  }
  return ci < 0 ? -1 : cplan_hook_target(c, id, ci, "initialize", NULL);
}

/* An element is boxed until the slot narrows. Defer its call to step 5d.
   A class already established by the reader facts needs no dynamic kill. */
static int oa_defer_call(Compiler *c, OaCtx *ctx, OaCalls *calls, int id, int recv, TyKind type) {
  if (type != TY_NIL) {
    int slot = oa_elem_recv_slot(c, recv, ctx->read_slot, ctx->par, ctx->nc, calls->written, calls->nwritten);
    if (slot >= 0) {
      SP_VEC_ENSURE(calls->pend, calls->cap, calls->npend + 1, 16);
      calls->pend[calls->npend++] = (OaPend){ .id = id, .slot = slot, .cls = -1 };
      return 1;
    }
  }
  const char *name = nt_str(c->nt, id, "name");
  if (ctx->read_slot[id] < 0 && oa_bn_has_alive(&calls->byname, ctx->sl, name) &&
      !oa_scope_never_entered(c, &calls->named, c->nscope[id]))
    oa_dynamic_call(c, ctx, calls, id);
  return 0;
}

/* 4. Classify receivers, then connect arguments and results. */
static void oa_classify_calls(Compiler *c, OaCtx *ctx, OaCalls *calls) {
  const NodeTable *nt = c->nt;
  const unsigned char *dead = ctx->dead;
  OAS *sl = ctx->sl;
  int n = ctx->n, nc = ctx->nc;
  const int *read_slot = ctx->read_slot;
  OaDynInit dyn_init = { .has_lv_slot = ctx->has_lv_slot, .has_any_lv = ctx->has_lv_slot != NULL };
  calls->byname = oa_byname_build(c, sl, n);
  calls->answers = (signed char *)sp_xmalloc((size_t)n);
  memset(calls->answers, -1, (size_t)n);
  ANameHash names, cmethods, always_resolve, meth_names;
  int aref_is_slot = 0, has_init_slot = 0, has_aref_ctor = 0;
  oa_build_call_names(c, sl, n, &calls->byname, &dyn_init, &names, &cmethods, &always_resolve, &meth_names,
                      &aref_is_slot, &has_init_slot, &has_aref_ctor);
  oa_discarded_walks(c, ctx, &calls->named);
  ctx->named = &calls->named;
  calls->written = oa_written_locals(c, &calls->nwritten);

  OaCallIds candidates = {0};
  int indexed = oa_collect_calls(c, ctx, &names, &candidates);
  int count = candidates.n;
  const int *ids = indexed ? candidates.v : nt_nodes_of_kind(nt, NK_CallNode, &count);
  for (int i = 0; i < count; i++) {
    int id = ids[i];
    if (dead && dead[id]) continue;
    const char *name = nt_str(nt, id, "name");
    int recv = nt_ref(nt, id, "receiver");
    int args = nt_ref(nt, id, "arguments");
    int argc = 0; const int *argv = args >= 0 ? nt_arr(nt, args, "arguments", &argc) : NULL;
    if (recv >= 0 && read_slot[recv] >= 0) {
      oa_recv_use(c, ctx, read_slot[recv], id, recv);
      /* (a slot's concat took its operands as the slot's own: oa_recv_use) */
      if (name && sp_streq(name, "concat")) continue;
    }
    int any_slot_arg = 0;
    for (int k = 0; k < argc; k++)
      if (argv[k] >= 0 && argv[k] < nc && read_slot[argv[k]] >= 0) { any_slot_arg = 1; break; }
    if (!any_slot_arg && (!name || !anh_has(&names, name))) continue;
    /* When `[]` is only in names for Struct#initialize via cplan_as_new
       (not a slot method name) and carries no slot arg, only oa_dynamic_new_kill
       can apply, and only on a non-literal receiver with no block. */
    if (!any_slot_arg && !aref_is_slot && name && is_aref_name(name)) {
      if (recv >= 0 && nt_ref(nt, id, "block") < 0) {
        NodeKind rk = nt_kind(nt, recv);
        if (rk != NK_ArrayNode && rk != NK_HashNode && rk != NK_StringNode &&
            rk != NK_IntegerNode && rk != NK_FloatNode && rk != NK_SymbolNode &&
            rk != NK_NilNode && rk != NK_TrueNode && rk != NK_FalseNode)
          oa_dynamic_new_kill(c, sl, n, id, &dyn_init);
      }
      continue;
    }
    int target = -1;
    if (name) {
      int is_new = is_new_name(name);
      int is_aref = !is_new && has_aref_ctor && is_aref_name(name);
      int ctor = (has_init_slot && is_new) || is_aref;
      if (recv < 0 || nt_is_const_ref_kind(nt_kind(nt, recv))) {
        if (recv >= 0 && !any_slot_arg && !anh_has(&cmethods, name)) continue;
        int ci = recv < 0 ? -1 : const_node_class_index(c, recv);
        target = oa_named_target(c, id, recv, ci, name);
        if (recv >= 0 && ci < 0 && ctor) oa_dynamic_new_kill(c, sl, n, id, &dyn_init);
      } else {
        if (!any_slot_arg) {
          NodeKind rk = nt_kind(nt, recv);
          if (rk == NK_StringNode || rk == NK_IntegerNode || rk == NK_FloatNode ||
              rk == NK_SymbolNode || rk == NK_TrueNode || rk == NK_FalseNode ||
              rk == NK_RegularExpressionNode || rk == NK_InterpolatedStringNode ||
              rk == NK_InterpolatedSymbolNode || rk == NK_InterpolatedRegularExpressionNode)
            continue;
          /* Fast check for local receivers already typed as a concrete
             non-object builtin: infer_type returns the same non-object/non-poly
             type (or TY_PROC for blk_param), for which nothing below applies.
             Under --int-overflow=promote, TY_RATIONAL demotes to TY_POLY. */
          if (rk == NK_LocalVariableReadNode && infer_memo_usable()) {
            TyKind nn = comp_nilnarrow_of(c, recv);
            TyKind lt = nn;
            if (lt == TY_UNKNOWN) {
              Scope *lsc = comp_scope_of(c, recv);
              LocalVar *llv = lsc ? scope_local_node(nt, lsc, recv) : NULL;
              if (llv) lt = llv->type;
            }
            if (lt != TY_UNKNOWN && lt != TY_POLY && lt != TY_NIL && lt != TY_CLASS &&
                !ty_is_object(lt) && !(g_promote_mode && lt == TY_RATIONAL))
              continue;
          }
          /* When every slot under `name` is already dead and `name` has no
             return slot, alias, shadow_user, or constructor role, skip
             infer_type/call_target if neither oa_elem_recv_slot nor a dead
             param's array/call argument can propagate into another slot. */
          if (!ctor && !anh_has(&always_resolve, name) && !oa_bn_has_alive(&calls->byname, sl, name)) {
            int may_prop_arg = 0;
            if (argc > 0 && anh_has(&meth_names, name)) {
              for (int k = 0; k < argc; k++) {
                NodeKind ak = argv[k] >= 0 ? nt_kind(nt, argv[k]) : NK_NONE;
                if (ak != NK_LocalVariableReadNode && ak != NK_InstanceVariableReadNode &&
                    ak != NK_ConstantReadNode && ak != NK_ConstantPathNode &&
                    ak != NK_IntegerNode && ak != NK_FloatNode && ak != NK_StringNode &&
                    ak != NK_SymbolNode && ak != NK_NilNode && ak != NK_TrueNode &&
                    ak != NK_FalseNode && ak != NK_SelfNode && ak != NK_HashNode) {
                  may_prop_arg = 1;
                  break;
                }
              }
            }
            if (!may_prop_arg &&
                oa_elem_recv_slot(c, recv, read_slot, ctx->par, nc, calls->written, calls->nwritten) < 0)
              continue;
          }
        }
        TyKind ort = infer_type(c, recv);
        if (ctor && (ort == TY_CLASS || (is_new && ort == TY_POLY))) oa_dynamic_new_kill(c, sl, n, id, &dyn_init);
        if (ty_is_object(ort)) {
          MethodLookup ml = { .def_class = -1 };
          target = call_target(c, id, ty_object_class(ort), name, 0, &ml);
          /* An attribute reader is a field read, with no method edge (#10700). */
          if (target < 0 && argc == 0 && ml.kind == ML_ATTR) continue;
        } else if ((ort == TY_POLY || ort == TY_UNKNOWN || ort == TY_NIL) &&
                   oa_defer_call(c, ctx, calls, id, recv, ort)) continue;
      }
    }
    if (any_slot_arg || (target >= 0 && ((ctx->return_slot && ctx->return_slot[target]) ||
                                        (ctx->has_lv_slot && ctx->has_lv_slot[target]))))
      oa_call_edges(c, ctx, id, target, argv, argc);
  }
  free(candidates.v);
  free(dyn_init.cands);
  free(dyn_init.only_init);
  anh_free(&names);
  anh_free(&cmethods);
  anh_free(&always_resolve);
  anh_free(&meth_names);
  oa_call_value_uses(c, ctx, dead);
}

static void oa_reader_calls(Compiler *c, OaCtx *ctx, const ANameHash *ivnames) {
  const NodeTable *nt = c->nt;
  for (int ni = 0; ni < ivnames->n; ni++) {
    const char *nm = ivnames->key[ni];
    char ivn[300];
    if (!oa_reader_field(nm, ivn, sizeof ivn)) continue;
    for (int id = an_calls_named_first(c, nm); id >= 0; id = an_calls_named_next(id)) {
      if (nt_kind(nt, id) != NK_CallNode) continue;
      int recv = nt_ref(nt, id, "receiver");
      int args = nt_ref(nt, id, "arguments"); int an = 0;
      if (args >= 0) nt_arr(nt, args, "arguments", &an);
      if (an != 0 || nt_ref(nt, id, "block") >= 0) continue;
      if (recv < 0 && oa_foreign_ivar(c, ctx, id, ivn)) continue;
      int rci = -1;
      if (recv >= 0) {
        TyKind rt = infer_type(c, recv);
        if (ty_is_object(rt)) rci = ty_object_class(rt);
        else if (ty_is_untyped(rt)) rci = oa_fact_reader_class(c, id, recv, nm);
      } else {
        Scope *sc = comp_scope_of(c, id);
        if (sc && !sc->is_cmethod) rci = sc->class_id;
      }
      MethodLookup ml = { .def_class = -1 };
      if (rci < 0 || !call_attr_target(c, -1, rci, nm, 0, &ml)) continue;
      int i = oa_ivar_slot(c, ctx, rci, ivn);
      if (i >= 0 && call_target(c, id, rci, nm, 0, NULL) < 0) oa_set_read_slot(ctx, id, i);
    }
  }
}

/* 2. Associate each tracked read with its storage. */
static void oa_index_reads(Compiler *c, OaCtx *ctx) {
  const NodeTable *nt = c->nt;
  const unsigned char *dead = ctx->dead;
  if (ctx->has_lv_slot) {
    NT_FOREACH_KIND(nt, NK_LocalVariableReadNode, id) {
      if (dead && dead[id]) continue;
      oa_set_read_slot(ctx, id, oa_local_slot(c, ctx, id));
    }
  }
  if (ctx->has_const_slot) {
    const NodeKind cr_kinds[2] = { NK_ConstantReadNode, NK_ConstantPathNode };
    for (int ki = 0; ki < 2; ki++)
      NT_FOREACH_KIND(nt, cr_kinds[ki], id) {
        if (dead && dead[id]) continue;
        int dyn = 0, i = oa_const_slot(c, ctx, id, &dyn);
        if (i >= 0) { if (dyn) ctx->sl[i].alive = 0; else oa_set_read_slot(ctx, id, i); }
      }
  }
  if (ctx->ivnames.n) {
    NT_FOREACH_KIND(nt, NK_InstanceVariableReadNode, id) {
      oa_set_read_slot(ctx, id, oa_instance_slot(c, ctx, id));
    }
    oa_reader_calls(c, ctx, &ctx->ivnames);
  }
}

static const unsigned char *oa_block_nodes(Compiler *c, const NodeTable *nt, int nc) {
  AnMainCaches *am = an_main_get(c);
  SP_VEC_ENSURE(am->oa_ib.in_blk, am->oa_ib.cap, nc, 1024);
  if (am->oa_ib.nt != nt || !nt_stamp_holds(nt, am->oa_ib.st) ||
      nt->count < am->oa_ib.count ||
      (nt->edits - am->oa_ib.edits) != 2u * (unsigned)(nt->count - am->oa_ib.count)) {
    memset(am->oa_ib.in_blk, 0, (size_t)nc);
    NT_FOREACH_KIND(nt, NK_BlockNode, id) nt_subtree_mark(nt, id, am->oa_ib.in_blk);
    NT_FOREACH_KIND(nt, NK_LambdaNode, id) nt_subtree_mark(nt, id, am->oa_ib.in_blk);
  } else if (nt->count > am->oa_ib.count) {
    memset(am->oa_ib.in_blk + am->oa_ib.count, 0, (size_t)(nc - am->oa_ib.count));
  } else {
    return am->oa_ib.in_blk;
  }
  am->oa_ib.nt = nt;
  am->oa_ib.st = nt_stamp(nt);
  am->oa_ib.count = nt->count;
  am->oa_ib.edits = nt->edits;
  return am->oa_ib.in_blk;
}

/* 3. Compound and multi-target writes can escape the slot proof. */
static void oa_indirect_writes(Compiler *c, OaCtx *ctx) {
  const NodeTable *nt = c->nt;
  if (ctx->ivnames.n) {
    const unsigned char *in_blk = oa_block_nodes(c, nt, ctx->nc);
    ANameHash ivw; memset(&ivw, 0, sizeof ivw);
    const NodeKind ivw_kinds[4] = {
      NK_InstanceVariableOperatorWriteNode, NK_InstanceVariableTargetNode,
      NK_InstanceVariableAndWriteNode, NK_InstanceVariableOrWriteNode
    };
    for (int ki = 0; ki < 4; ki++)
      NT_FOREACH_KIND(nt, ivw_kinds[ki], id) {
        const char *nm = nt_str(nt, id, "name");
        if (!nm) continue;
        Scope *sc = comp_scope_of(c, id);
        int own = (sc && !sc->is_cmethod && !in_blk[id] && sc->class_id >= 0 && sc->class_id < c->nclasses &&
                   c->classes[sc->class_id].def_node >= 0 &&
                   !comp_class_is_module(c, &c->classes[sc->class_id])) ? sc->class_id : -1;
        if (own >= 0) {
          oa_kill_ivar(c, ctx, own, nm);
          continue;
        }
        if (!anh_has(&ivw, nm)) anh_add(&ivw, nm);
      }
    if (ivw.n)
      for (int i = 0; i < ctx->n; i++)
        if (ctx->sl[i].ici >= 0 && anh_has(&ivw, c->classes[ctx->sl[i].ici].ivars[ctx->sl[i].iiv])) ctx->sl[i].alive = 0;
    anh_free(&ivw);
  }
  if (ctx->has_lv_slot) {
    const NodeKind lvw_kinds[4] = {
      NK_LocalVariableOperatorWriteNode, NK_LocalVariableTargetNode,
      NK_LocalVariableAndWriteNode, NK_LocalVariableOrWriteNode
    };
    for (int ki = 0; ki < 4; ki++) {
      NodeKind ty_k = lvw_kinds[ki];
      NT_FOREACH_KIND(nt, ty_k, id) {
        if (ty_k == NK_LocalVariableTargetNode && oa_masgn_call_of(nt, ctx->par, id) >= 0) continue;   /* (step 5f) */
        int si = oa_local_slot(c, ctx, id);
        if (si >= 0) ctx->sl[si].alive = 0;
      }
    }
  }
}

static void oa_write_source(Compiler *c, OaCtx *ctx, int slot, int id) {
  if (slot >= 0)
    oa_classify_value(c, ctx->sl, ctx->n, ctx->read_slot, ctx->call_ret, ctx->claimed,
                      slot, nt_ref(c->nt, id, "value"));
}

/* 5. Classify sources in the same slots as their reads. */
static void oa_classify_writes(Compiler *c, OaCtx *ctx) {
  const NodeTable *nt = c->nt;
  if (ctx->has_lv_slot) {
    NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, id) {
      if (ctx->dead && ctx->dead[id]) continue;
      oa_write_source(c, ctx, oa_local_slot(c, ctx, id), id);
    }
  }
  oa_param_defaults(c, ctx->sl, ctx->n, ctx->read_slot, ctx->call_ret, ctx->claimed, ctx->dead);
  if (ctx->ivnames.n) {
    NT_FOREACH_KIND(nt, NK_InstanceVariableWriteNode, id) {
      oa_write_source(c, ctx, oa_instance_slot(c, ctx, id), id);
    }
  }
  if (ctx->has_const_slot) oa_classify_const_writes(c, ctx);
}

/* 5b. Explicit returns and the method tail feed the same slot. */
static void oa_return_sources(Compiler *c, OaCtx *ctx) {
  if (!ctx->return_slot) return;
  const NodeTable *nt = c->nt;
  OAS *sl = ctx->sl;
  int n = ctx->n;
  for (int i = 0; i < n; i++) {
    if (sl[i].lv || sl[i].ici >= 0) continue;
    Scope *M = &c->scopes[sl[i].sidx];
    int bn = 0; const int *bl = M->body >= 0 ? nt_arr(nt, M->body, "body", &bn) : NULL;
    if (!bl || bn == 0) { sl[i].alive = 0; continue; }
    oa_classify_value(c, sl, n, ctx->read_slot, ctx->call_ret, ctx->claimed, i, bl[bn - 1]);
  }
  NT_FOREACH_KIND(nt, NK_ReturnNode, id) {
    if (ctx->dead && ctx->dead[id]) continue;
    int sidx = c->nscope[id];
    if (sidx < 0 || sidx >= c->nscopes) continue;
    int R = ctx->return_slot[sidx] - 1;
    if (R < 0) continue;
    int rn; const int *rv = nt_call_args(nt, id, &rn);
    if (!rv || rn != 1) { if (rn != 0) sl[R].alive = 0; continue; }   /* a bare `return` is nil: neutral */
    oa_classify_value(c, sl, n, ctx->read_slot, ctx->call_ret, ctx->claimed, R, rv[0]);
  }
}

/* The supers of the program, for oa_reflective_uses: each one's method
   name (NULL: any name), the class it runs in (-1: any class), whether it
   runs in a class method (its lookup climbs the singleton classes), and
   whether it keeps its own class's method of the name too (own), and
   whether it reaches the method in the classes below its class as well
   (down: Class#new run from an inherited `self.new`), and the earliest
   written of its supers (at; -2 when they are written in different files,
   so none is surely the first). `taken`: the modules whose value leaves the
   class bodies that mix them in (oa_modules_taken), NULL where not asked. */
typedef struct { const char **name; int *cls, *at; unsigned char *cm, *own, *down; int n, cap; char *taken; } OaSupers;
static void oa_supers_add(OaSupers *su, const NodeTable *nt, const char *name, int cls, int cm, int own, int down, int at) {
  for (int i = 0; i < su->n; i++)
    if (su->cls[i] == cls && su->cm[i] == cm &&
        (su->name[i] == name || (su->name[i] && name && sp_streq(su->name[i], name)))) {
      su->own[i] |= (unsigned char)own;
      su->down[i] |= (unsigned char)down;
      if (su->at[i] != at && su->at[i] != -2) {
        if (at < 0 || su->at[i] < 0 ||
            nt_int(nt, at, "node_file", 0) != nt_int(nt, su->at[i], "node_file", 0)) su->at[i] = -2;
        else if (qc_written_before(nt, at, su->at[i])) su->at[i] = at;
      }
      return;
    }
  if (su->n == su->cap) {
    su->cap = su->cap ? su->cap * 2 : 8;
    su->name = sp_xrealloc(su->name, sizeof *su->name * (size_t)su->cap);
    su->cls = sp_xrealloc(su->cls, sizeof *su->cls * (size_t)su->cap);
    su->at = sp_xrealloc(su->at, sizeof *su->at * (size_t)su->cap);
    su->cm = sp_xrealloc(su->cm, sizeof *su->cm * (size_t)su->cap);
    su->own = sp_xrealloc(su->own, sizeof *su->own * (size_t)su->cap);
    su->down = sp_xrealloc(su->down, sizeof *su->down * (size_t)su->cap);
  }
  su->name[su->n] = name; su->cls[su->n] = cls; su->at[su->n] = at; su->cm[su->n] = (unsigned char)cm;
  su->own[su->n] = (unsigned char)own; su->down[su->n] = (unsigned char)down; su->n++;
}
/* The name a `super` runs under: its def's, or the Symbol or String of
   the define_method whose block holds it. Where the parent map reaches neither
   (a node a later round put in, or no map), the method scope it sits in
   names it; NULL (any) when nothing does, the define_method's name is
   computed, or the super is in a block while some define_method takes its
   body by value (dm_any). */
static const char *oa_super_method_name(Compiler *c, const int *par, int nc, int id, const Scope *ss, int dm_any) {
  const NodeTable *nt = c->nt;
  const char *fallback = ss && ss->def_node >= 0 ? ss->name : NULL;
  if (!par || id >= nc) return fallback;
  for (int q = par[id]; q >= 0; q = par[q]) {
    NodeKind k = nt_kind(nt, q);
    if (k == NK_DefNode) return nt_str(nt, q, "name");
    /* a block or lambda a define_method may take as its body by value
       (`define_method(:via, &blk)`, `define_method(:via, l)`) runs its
       super under that method's name, not the def it was written in */
    if (dm_any && (k == NK_BlockNode || k == NK_LambdaNode)) return NULL;
    if (k == NK_BlockNode && par[q] >= 0 && nt_kind(nt, par[q]) == NK_CallNode) {
      int call = par[q];
      const char *cn = nt_str(nt, call, "name");
      if (cn && (sp_streq(cn, "define_method") || sp_streq(cn, "define_singleton_method"))) {
        int args = nt_ref(nt, call, "arguments"), argc = 0;
        const int *argv = args >= 0 ? nt_arr(nt, args, "arguments", &argc) : NULL;
        /* a Symbol or a String literal names it, as scope construction
           reads the name */
        NodeKind ak = argc >= 1 ? nt_kind(nt, argv[0]) : NK__COUNT;
        return ak == NK_SymbolNode ? nt_str(nt, argv[0], "value")
             : ak == NK_StringNode ? nt_str(nt, argv[0], "content") : NULL;
      }
    }
  }
  return fallback;
}
/* Does the subtree write anything (an assignment, an operator write, a
   multiple-assignment target)? A value passed through a write
   (`super(ys = xs)`) is no plain read of what it passes. */
static int oa_subtree_writes(const NodeTable *nt, int node) {
  if (node < 0) return 0;
  const char *t = nt_type(nt, node);
  if (t && (strstr(t, "Write") || strstr(t, "Target"))) return 1;
  int ch;
  for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch);)
    if (oa_subtree_writes(nt, ch)) return 1;
  return 0;
}
/* The class or module statement whose body runs node u, with no block, def or
   `class << self` between, or -1 */
static int oa_body_holder(const NodeTable *nt, const int *par, int nc, int u) {
  for (int q = u < nc ? par[u] : -1; q >= 0 && q < nc; q = par[q])
    switch (nt_kind(nt, q)) {
    case NK_ClassNode: case NK_ModuleNode: return q;
    case NK_BlockNode: case NK_LambdaNode: case NK_DefNode: case NK_SingletonClassNode: return -1;
    default: break;
    }
  return -1;
}
/* Which modules does the program name as a value: anywhere but as the operand
   of a bare `include` or `prepend` in a class body, the name a class or module
   statement opens, or the scope of another constant (`M::X`)? `self` in the
   module's own body or its own methods is one too. */
static char *oa_modules_taken(Compiler *c, const int *par, int nc) {
  const NodeTable *nt = c->nt;
  char *taken = (char *)sp_xcalloc((size_t)(c->nclasses > 0 ? c->nclasses : 1), 1);
  const NodeKind rk[2] = { NK_ConstantReadNode, NK_ConstantPathNode };
  for (int ki = 0; ki < 2; ki++)
    NT_FOREACH_KIND(nt, rk[ki], u) {
      int m = const_node_class_index(c, u);
      if (m < 0 || taken[m] || !comp_class_is_module(c, &c->classes[m])) continue;
      int p = u < nc ? par[u] : -1;
      NodeKind pk = p >= 0 ? nt_kind(nt, p) : NK_NONE;
      if (pk == NK_ConstantPathNode || ((pk == NK_ClassNode || pk == NK_ModuleNode) && nt_ref(nt, p, "constant_path") == u))
        continue;
      int call = pk == NK_ArgumentsNode && p < nc ? par[p] : -1;
      const char *cn = call >= 0 && nt_kind(nt, call) == NK_CallNode ? nt_str(nt, call, "name") : NULL;
      if (cn && (sp_streq(cn, "include") || sp_streq(cn, "prepend")) && nt_ref(nt, call, "receiver") < 0 &&
          oa_body_holder(nt, par, nc, call) >= 0) continue;
      taken[m] = 1;
    }
  NT_FOREACH_KIND(nt, NK_SelfNode, u) {
    Scope *sc = comp_scope_of(c, u);
    int h = oa_body_holder(nt, par, nc, u);
    int m = sc && sc->is_cmethod ? sc->class_id : h >= 0 ? elab_header_class(c, h, NULL, NULL) : -1;
    if (m >= 0 && m < c->nclasses) taken[m] = 1;
  }
  return taken;
}
static OaSupers oa_collect_supers(Compiler *c, const int *par, int nc) {
  const NodeTable *nt = c->nt;
  OaSupers su; memset(&su, 0, sizeof su);
  /* does some define_method take its body other than as a literal block? */
  int dm_any = 0;
  const char *dms[2] = { "define_method", "define_singleton_method" };
  for (int di = 0; di < 2 && !dm_any; di++)
    for (int call = an_calls_named_first(c, dms[di]); call >= 0 && !dm_any; call = an_calls_named_next(call)) {
      if (nt_kind(nt, call) != NK_CallNode) continue;
      int args = nt_ref(nt, call, "arguments"), argc = 0, blk = nt_ref(nt, call, "block");
      if (args >= 0) nt_arr(nt, args, "arguments", &argc);
      if (argc >= 2 || (blk >= 0 && nt_kind(nt, blk) != NK_BlockNode)) dm_any = 1;
    }
  const NodeKind sk[2] = { NK_SuperNode, NK_ForwardingSuperNode };
  /* an instance `initialize` only `new` calls: no call names it, and no
     name is computed. Its calls are per class, never one shared by an
     override and the method it overrides. */
  int init_by_new = !c->names_by_value && !elab_runs_unseen(c);
  for (int call = an_calls_named_first(c, "initialize"); call >= 0 && init_by_new; call = an_calls_named_next(call))
    if (nt_kind(nt, call) == NK_CallNode) init_by_new = 0;
  for (int ki = 0; ki < 2; ki++)
    NT_FOREACH_KIND(nt, sk[ki], id) {
      Scope *ss = comp_scope_of(c, id);
      const char *sn = oa_super_method_name(c, par, nc, id, ss, dm_any);
      int cm = ss ? ss->is_cmethod : 0;
      /* The override's own parameters stay boxed with the method it
         overrides: a call on a receiver of either class passes its one
         argument to both, and a bare `super` passes them on. Not for an
         `initialize` that `new` alone calls with `super(...)`: its
         arguments are reads the pass sees, which kill what they read --
         where none of them writes (a value passed through
         `super(ys = xs)` is read by the write, not by the super). */
      int own = !(sk[ki] == NK_SuperNode && init_by_new && !cm && sn && sp_streq(sn, "initialize") &&
                  !oa_subtree_writes(nt, id));
      oa_supers_add(&su, nt, sn, ss ? ss->class_id : -1, cm, own, 0, id);
      /* a class method `new` that supers runs Class#new, which hands its
         arguments on to `initialize` in the receiver's chain: the class's
         own, an ancestor's, or a subclass's that inherits the `new`. A
         class method super of a name the pass cannot tell may be `new`. */
      if (cm && (!sn || sp_streq(sn, "new")))
        oa_supers_add(&su, nt, "initialize", ss ? ss->class_id : -1, 0, 1, 1, id);
    }
  /* An alias's two names are one body. A super in a method an alias
     names looks up the name the alias copies (`alias_method :via, :orig`;
     a subclass's `via` supers into `orig`'s body), and a method holding a
     super that an alias names is the alias's method as well: a call of
     the alias name on a receiver of its class or the parent's passes the
     one argument to both, so the parent's method of that name keeps the
     same representation. Both ways, along chains of aliases. */
  for (int grew = 1; grew;) {
    grew = 0;
    for (int ci = 0; ci < c->nclasses; ci++)
      for (int a = 0; a < c->classes[ci].naliases; a++)
        for (int i = 0, n0 = su.n; i < n0; i++) {
          const char *nw = c->classes[ci].alias_new[a], *old = c->classes[ci].alias_old[a];
          if (!su.name[i] || !nw || !old) continue;
          const char *other = sp_streq(su.name[i], nw) ? old : sp_streq(su.name[i], old) ? nw : NULL;
          if (!other) continue;
          int before = su.n;
          oa_supers_add(&su, nt, other, su.cls[i], su.cm[i], su.own[i], su.down[i], su.at[i]);
          /* a class-method super that an alias of `new` names runs Class#new
             too, so it reaches initialize like a `new` super does */
          if (su.cm[i] && sp_streq(other, "new"))
            oa_supers_add(&su, nt, "initialize", su.cls[i], 0, 1, 1, su.at[i]);
          if (su.n > before) grew = 1;
        }
  }
  for (int i = 0; i < su.n && par && c->names_by_value && !su.taken; i++)
    if (su.name[i] && sp_streq(su.name[i], "initialize") && su.cls[i] >= 0 && comp_class_is_module(c, &c->classes[su.cls[i]]))
      su.taken = oa_modules_taken(c, par, nc);
  return su;
}
/* Is class mc in the ancestry of a class that mixes in module mod, or of
   one mixing in a module that mixes mod in? A super in a module's method
   runs in each of those classes. A module mixed in where the program
   cannot follow (a top-level include, a computed or unseen one) may sit
   in any class's ancestry. A class takes no module the compiler does not
   know, so a computed name mixes one into an object alone (`o.extend(m)`),
   whose `initialize` has run: an `initialize` of a module no value holds
   (taken) is in the classes that name it. */
static int oa_module_super_reaches(Compiler *c, int mod, int mc, const char *sn, const char *taken) {
  if (elab_runs_unseen(c)) return 1;
  if (c->names_by_value && !(taken && !taken[mod] && sn && sp_streq(sn, "initialize"))) return 1;
  for (int t = 0; t < c->ntoplevel_includes; t++)
    if (c->toplevel_includes[t] == mod) return 1;
  int nc = c->nclasses;
  unsigned char *in = sp_xmalloc((size_t)(nc > 0 ? nc : 1));
  memset(in, 0, (size_t)(nc > 0 ? nc : 1));
  in[mod] = 1;
  /* every module and class that mixes mod in, directly or through
     another module */
  for (int grew = 1; grew;) {
    grew = 0;
    for (int k = 0; k < nc; k++) {
      if (in[k]) continue;
      const ClassInfo *ck = &c->classes[k];
      for (int j = 0; j < ck->nincluded_mods && !in[k]; j++)
        if (ck->included_mods[j] >= 0 && ck->included_mods[j] < nc && in[ck->included_mods[j]]) in[k] = 1;
      for (int j = 0; j < ck->nprepended_mods && !in[k]; j++)
        if (ck->prepended_mods[j] >= 0 && ck->prepended_mods[j] < nc && in[ck->prepended_mods[j]]) in[k] = 1;
      if (in[k]) grew = 1;
    }
  }
  int hit = 0;
  for (int k = 0; k < nc && !hit; k++) {
    if (!in[k] || k == mod) continue;
    for (int x = k; x >= 0 && !hit; x = c->classes[x].parent)
      if (x == mc) hit = 1;
  }
  free(in);
  return hit;
}
/* May the program take a method named sn away (remove_method,
   undef_method, `undef`), by that name or a computed one? */
int oa_name_may_be_removed(Compiler *c, const char *sn) {
  const NodeTable *nt = c->nt;
  const char *rm[2] = { "remove_method", "undef_method" };
  for (int ri = 0; ri < 2; ri++)
    for (int call = an_calls_named_first(c, rm[ri]); call >= 0; call = an_calls_named_next(call)) {
      if (nt_kind(nt, call) != NK_CallNode) continue;
      int args = nt_ref(nt, call, "arguments"), argc = 0;
      const int *argv = args >= 0 ? nt_arr(nt, args, "arguments", &argc) : NULL;
      if (argc == 0) return 1;
      for (int k = 0; k < argc; k++) {
        NodeKind ak = nt_kind(nt, argv[k]);
        const char *v = ak == NK_SymbolNode ? nt_str(nt, argv[k], "value")
                      : ak == NK_StringNode ? nt_str(nt, argv[k], "content") : NULL;
        if (!v || sp_streq(v, sn)) return 1;
      }
    }
  NT_FOREACH_KIND(nt, NK_UndefNode, u) {
    int nn = 0;
    const int *names = nt_arr(nt, u, "names", &nn);
    for (int k = 0; k < nn; k++) {
      const char *v = nt_kind(nt, names[k]) == NK_SymbolNode ? nt_str(nt, names[k], "value") : NULL;
      if (!v || sp_streq(v, sn)) return 1;
    }
  }
  return 0;
}
/* Does statement st of a class body define methods and run none of the
   program's code: a def on no receiver or on self, a `class << self` of
   such defs, a bare `private` / `protected` / `public`, or an `attr_*` of
   Symbols? */
static int oa_stmt_defines_only(const NodeTable *nt, int st) {
  NodeKind k = nt_kind(nt, st);
  if (k == NK_DefNode) {
    int r = nt_ref(nt, st, "receiver");
    return r < 0 || nt_kind(nt, r) == NK_SelfNode;
  }
  if (k == NK_SingletonClassNode) {
    int e = nt_ref(nt, st, "expression"), body = nt_ref(nt, st, "body"), n = 0;
    if (e < 0 || nt_kind(nt, e) != NK_SelfNode) return 0;
    if (body < 0) return 1;
    if (nt_kind(nt, body) != NK_StatementsNode) return 0;
    const int *b = nt_arr(nt, body, "body", &n);
    for (int i = 0; i < n; i++)
      if (!oa_stmt_defines_only(nt, b[i])) return 0;
    return 1;
  }
  if (k != NK_CallNode || nt_ref(nt, st, "receiver") >= 0 || nt_ref(nt, st, "block") >= 0) return 0;
  const char *nm = nt_str(nt, st, "name");
  int an = 0; const int *av = nt_call_args(nt, st, &an);
  if (nm && (sp_streq(nm, "private") || sp_streq(nm, "protected") || sp_streq(nm, "public"))) return an == 0;
  if (!nm || !(sp_streq(nm, "attr_reader") || sp_streq(nm, "attr_writer") || sp_streq(nm, "attr_accessor"))) return 0;
  for (int i = 0; i < an; i++)
    if (nt_kind(nt, av[i]) != NK_SymbolNode) return 0;
  return 1;
}
/* Is def d a later statement of the class body that holds node a, with
   only statements that define methods between a's statement and d (so no
   code of the program runs in between)? Not where a method_added hook may
   run code at each def. */
static int oa_defs_only_between(Compiler *c, const int *par, int a, int d) {
  const NodeTable *nt = c->nt;
  for (int si = 0; si < c->nscopes; si++) {
    const char *sn = c->scopes[si].name;
    if (sn && (sp_streq(sn, "method_added") || sp_streq(sn, "singleton_method_added"))) return 0;
  }
  int list = par[d];
  if (list < 0 || nt_kind(nt, list) != NK_StatementsNode) return 0;
  int sa = a;
  while (sa >= 0 && par[sa] != list) sa = par[sa];
  if (sa < 0) return 0;
  int n = 0, ia = -1, id = -1;
  const int *st = nt_arr(nt, list, "body", &n);
  for (int k = 0; k < n; k++) {
    if (st[k] == sa) ia = k;
    if (st[k] == d) id = k;
  }
  if (ia < 0 || id <= ia) return 0;
  for (int k = ia + 1; k < id; k++)
    if (!oa_stmt_defines_only(nt, st[k])) return 0;
  /* the super's own statement: the def of `new`, or a `class << self`
     holding it */
  return oa_stmt_defines_only(nt, sa) && nt_kind(nt, sa) != NK_CallNode;
}
/* Does class x define an instance (cm 0) or class (cm 1) method named sn
   itself, with a def surely in effect wherever the super written at node
   `before` runs: a statement of a class body whose every enclosing node up
   to the file's top level is a class or module body (nothing that may run
   it late or not at all: a method, a block, a condition), written before
   that super in the same file, so it has run by the time the code holding
   the super can -- or written after the statement holding the super in
   the same class body with only defs between them, where no code runs
   before it; and no remove_method or undef in the program may take the
   name away. */
static int oa_class_defines(Compiler *c, int x, const char *sn, int cm, int before) {
  if (!sn || x < 0 || before < 0 || oa_name_may_be_removed(c, sn)) return 0;
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  for (int si = 0; si < c->nscopes; si++) {
    const Scope *sc = &c->scopes[si];
    if (sc->class_id != x || sc->def_node < 0 || !sc->name || (sc->is_cmethod != 0) != (cm != 0) ||
        !sp_streq(sc->name, sn))
      continue;
    int d = sc->def_node;
    if (!par || d >= nt->count || before >= nt->count || nt_int(nt, d, "node_line", 0) <= 0 ||
        nt_int(nt, before, "node_line", 0) <= 0)
      continue;
    if (!qc_written_before(nt, d, before) && !oa_defs_only_between(c, par, before, d)) continue;
    int nested = 0;
    for (int q = par[d]; q >= 0 && par[q] >= 0 && !nested; q = par[q]) {
      NodeKind k = nt_kind(nt, q);
      if (k != NK_StatementsNode && k != NK_ClassNode && k != NK_ModuleNode) nested = 1;
    }
    if (!nested) return 1;
  }
  return 0;
}
/* Can a super named sn in class rc run on up to Object, where a
   top-level def lives? Not when a class above rc defines sn itself: the
   super stops there (a super in that method is a super of its own), a
   class method's at a class method of the name. A
   module mixed in anywhere along the way may define it, and may super on,
   so that chain reaches. */
static int oa_super_may_reach_object(Compiler *c, int rc, const char *sn, int cm, int at) {
  if (!sn || comp_class_is_module(c, &c->classes[rc])) return 1;
  for (int x = rc; x >= 0; x = c->classes[x].parent) {
    const ClassInfo *cx = &c->classes[x];
    if (cx->nincluded_mods || cx->nprepended_mods) return 1;
    if (x != rc && oa_class_defines(c, x, sn, cm, at)) return 0;
  }
  return 1;
}
/* May one of the supers reach method m? Its name (or the name m is an
   alias copy of) is the super's, and m's class is the super's class or an
   ancestor of it. The override's own method too: a call on a receiver of
   either class passes the one argument to both, so their parameters keep
   one representation (and a bare `super` passes the override's on). A
   module's method may be anywhere in an ancestry; a super in a module's
   method reaches the classes mixing it in (oa_module_super_reaches); a
   top-level def, only a super that runs on up to Object
   (oa_super_may_reach_object). */
static int oa_super_may_reach(Compiler *c, const OaSupers *su, const Scope *m) {
  /* (a mixin's copy behind an override, "__inc 0 name", is what a super of the name runs) */
  const char *mn = m->name;
  if (mn && !strncmp(mn, "__inc ", 6) && strchr(mn + 6, ' ')) mn = strchr(mn + 6, ' ') + 1;
  for (int i = 0; i < su->n; i++) {
    const char *sn = su->name[i];
    if (sn && !(mn && sp_streq(mn, sn)) && !(m->alias_of && sp_streq(m->alias_of, sn))) continue;
    int rc = su->cls[i], mc = m->class_id;
    if (rc < 0 || comp_class_is_module(c, &c->classes[mc < 0 ? rc : mc])) return 1;
    if (mc < 0) {
      if (oa_super_may_reach_object(c, rc, sn, su->cm[i], su->at[i])) return 1;
      continue;
    }
    if (comp_class_is_module(c, &c->classes[rc])) {
      if (oa_module_super_reaches(c, rc, mc, sn, su->taken)) return 1;
      continue;
    }
    for (int x = su->own[i] ? rc : c->classes[rc].parent; x >= 0; x = c->classes[x].parent) {
      if (x == mc) return 1;
      /* Class#new runs the first initialize up the receiver's chain; a
         super in that one is a super of its own */
      if (su->down[i] && oa_class_defines(c, x, sn, 0, su->at[i])) break;
    }
    if (su->down[i])
      for (int x = mc; x >= 0; x = c->classes[x].parent)
        if (x == rc) return 1;
  }
  return 0;
}
static void oa_reflective_uses(Compiler *c, OaCtx *ctx, OaCalls *calls) {
  const NodeTable *nt = c->nt;
  OAS *sl = ctx->sl;
  int n = ctx->n;
  /* 5c. a method reachable other than through a call site this pass resolved
         can be entered by a path that still expects the boxed value: a symbol
         anywhere names it for `send`/`method`/`define_method`/`&:m`, and
         `super` reaches it with no call node at all. Retyping its C return
         under either would hand back something the caller cannot read. A
         method's return is entered so only by a Symbol a by-name site may
         run (an_name_run_spelled): ffi's `{ int64: ..., double: ... }` type
         table kept the Arrays boxed that `int64` and `double` push to. */
  ANameHash spelled, supered;
  oa_collect_spelled(c, sl, n, ctx->nc, &spelled, &supered);
  if (spelled.n)
    for (int i = 0; i < n; i++) {
      if (sl[i].ici >= 0) {
        /* `send(:items)`, `instance_variable_get(:@items)`, `method(:items)`,
           a re-declared accessor: any symbol naming the ivar, or naming its
           reader when the class can answer it (a `:b` that only names a
           Struct member elsewhere reaches no `b` of this class) */
        const char *ivn = c->classes[sl[i].ici].ivars[sl[i].iiv];
        if (anh_has(&spelled, ivn) ||
            (anh_has(&spelled, ivn + 1) && oa_reader_reachable(c, calls, &sl[i], i))) sl[i].alive = 0;
        continue;
      }
      if (sl[i].sidx == OA_CONST) {
        if (anh_has(&spelled, sl[i].lv->name)) sl[i].alive = 0;
        continue;
      }
      const char *mn = !sl[i].lv ? c->scopes[sl[i].sidx].name : NULL;
      if (mn && anh_has(&spelled, mn) && (anh_has(&supered, mn) || an_name_run_spelled(c, mn))) sl[i].alive = 0;
    }
  anh_free(&spelled); anh_free(&supered);
  /* 5d. `super` hands the method it overrides arguments no call edge
         carries: `super(ys)` its own values, a bare `super` the override's
         parameters. Narrowed from its direct callers alone, the overridden
         method's parameter was handed another class's Array through
         `super` (TypeError, README 858). So a parameter stays boxed where a
         `super` may reach its method (oa_super_may_reach): one of the name
         the `super` runs under, in its class or an ancestor. */
  {
    OaSupers su = oa_collect_supers(c, ctx->par, ctx->nc);
    if (su.n)
      for (int i = 0; i < n; i++) {
        if (sl[i].ici >= 0 || !sl[i].lv || sl[i].sidx < 0) continue;
        Scope *m = &c->scopes[sl[i].sidx];
        if (oa_lv_is_param(m, sl[i].lv) && oa_super_may_reach(c, &su, m)) sl[i].alive = 0;
      }
    free(su.name); free(su.cls); free(su.at); free(su.cm); free(su.own); free(su.down); free(su.taken);
  }
  /* a constant reached by a name the program computes or spells as a
     String: `const_get("X")` keeps X boxed, `const_get(name)` every one */
  if (ctx->has_const_slot) {
    const char *cg_names[4] = { "const_get", "const_set", "remove_const", "const_source_location" };
    for (int ni = 0; ni < 4; ni++)
      for (int id = an_calls_named_first(c, cg_names[ni]); id >= 0; id = an_calls_named_next(id)) {
        if (nt_kind(nt, id) != NK_CallNode) continue;
        int args = nt_ref(nt, id, "arguments"), argc = 0;
        const int *argv = args >= 0 ? nt_arr(nt, args, "arguments", &argc) : NULL;
        const char *lit = NULL;
        if (argc >= 1 && nt_kind(nt, argv[0]) == NK_SymbolNode) continue;   /* (spelled above) */
        if (argc >= 1 && nt_kind(nt, argv[0]) == NK_StringNode) {
          lit = nt_str(nt, argv[0], "content");
          const char *sep = lit ? strrchr(lit, ':') : NULL;
          if (sep) lit = sep + 1;
        }
        for (int i = 0; i < n; i++)
          if (sl[i].sidx == OA_CONST && (!lit || sp_streq(lit, sl[i].lv->name))) sl[i].alive = 0;
      }
  }

}

static void oa_claim_block_parameters(Compiler *c, OaCtx *ctx) {
  const NodeTable *nt = c->nt;
  int nc = ctx->nc;
  if (!ctx->par) return;
  /* Enumerable#each_with_index answers `self` from the block arm of
     `if block_given?`. That read is the method's value, the same table,
     not an escape. Unclaimed, it killed the table the arm walks, so a
     nested table rewritten onto the Ruby definition went back to a poly
     array. The dead arm is the same shape.
     Only a read of a PARAMETER is claimed so: that storage came from the
     caller, whose own slot vets what the caller does with the answer. A
     local the method built (filter_map's `out`) leaves through the inlined
     call's value, which no slot models, so it stays unclaimed and its
     component dies -- claimed, `a = xs.filter_map { }` narrowed under an
     `a.reject { }` no slot had vetted, and the call was refused. */
  for (int pred = an_calls_named_first(c, "block_given?"); pred >= 0; pred = an_calls_named_next(pred)) {
    if (pred >= nc || nt_kind(nt, pred) != NK_CallNode || nt_ref(nt, pred, "receiver") >= 0) continue;
    int id = ctx->par[pred];
    if (id < 0 || id >= nc || nt_kind(nt, id) != NK_IfNode || nt_ref(nt, id, "predicate") != pred) continue;
    int arms[2];
    arms[0] = nt_ref(nt, id, "statements");
    int sub = nt_ref(nt, id, "subsequent");
    arms[1] = (sub >= 0 && nt_kind(nt, sub) == NK_ElseNode) ? nt_ref(nt, sub, "statements") : -1;
    for (int a = 0; a < 2; a++) {
      int bn = 0; const int *bb = arms[a] >= 0 ? nt_arr(nt, arms[a], "body", &bn) : NULL;
      if (!bb || bn == 0 || bb[bn - 1] < 0 || bb[bn - 1] >= nc) continue;
      if (ctx->read_slot[bb[bn - 1]] >= 0 && oa_read_is_param(c, bb[bn - 1])) ctx->claimed[bb[bn - 1]] = 1;
    }
  }
}

/* 5d. Snapshot ALL receiver classes before applying any call. Each edge
   below can join components and change the root of a later receiver.
   A dead member rules out a class exactly as conflicting evidence does. */
static void oa_resolve_targets(Compiler *c, OaCtx *ctx, OaCalls *calls) {
  int *classes = (int *)sp_xmalloc(sizeof(int) * (size_t)ctx->n);
  for (int i = 0; i < ctx->n; i++) classes[i] = -1;
  for (int i = 0; i < ctx->n; i++) {
    int r = oa_uf_find(ctx->sl, i);
    OAS *slot = &ctx->sl[i];
    classes[r] = slot->alive ? oa_cls_join(c, classes[r], slot->cls) : -2;
  }
  for (int i = 0; i < calls->npend; i++) {
    OaPend *p = &calls->pend[i];
    int k = classes[oa_uf_find(ctx->sl, p->slot)];
    p->target = -1;
    if (k < 0 || k >= c->nclasses) continue;
    MethodLookup ml = { .def_class = -1 };
    const char *name = nt_str(c->nt, p->id, "name");
    p->target = call_target(c, p->id, k, name, 0, &ml);
    if (p->target >= 0 || (ml.kind == ML_ATTR && nt_ref(c->nt, p->id, "arguments") < 0))
      p->cls = k;
  }
  free(classes);
}

/* A reader on an element may itself be the receiver of another call.
   Apply the same receiver rules as the direct call scan. Any other use
   remains unclaimed for the escape check. */
static void oa_element_reader(Compiler *c, OaCtx *ctx, const OaPend *p) {
  const NodeTable *nt = c->nt;
  char ivn[300];
  if (!oa_reader_field(nt_str(nt, p->id, "name"), ivn, sizeof ivn)) return;
  int slot = oa_ivar_slot(c, ctx, p->cls, ivn);
  if (slot < 0) return;
  oa_set_read_slot(ctx, p->id, slot);
  int parent = ctx->par ? ctx->par[p->id] : -1;
  if (parent >= 0 && parent < ctx->nc && nt_kind(nt, parent) == NK_CallNode &&
      nt_ref(nt, parent, "receiver") == p->id && !(ctx->dead && ctx->dead[parent]))
    oa_recv_use(c, ctx, slot, parent, p->id);
}

static void oa_resolve_calls(Compiler *c, OaCtx *ctx, OaCalls *calls) {
  if (!calls->npend) return;
  oa_resolve_targets(c, ctx, calls);
  for (int i = 0; i < calls->npend; i++) {
    const OaPend *p = &calls->pend[i];
    if (p->cls >= 0 && p->target < 0) {
      oa_element_reader(c, ctx, p);
      continue;
    }
    int argc;
    const int *argv = nt_call_args(c->nt, p->id, &argc);
    if (p->cls < 0) oa_dynamic_call(c, ctx, calls, p->id);
    oa_call_edges(c, ctx, p->id, p->target, argv, argc);
  }
}

static void oa_check_escapes(Compiler *c, OaCtx *ctx, OaSpelled *named) {
  OAS *sl = ctx->sl;
  int n = ctx->n;
  const int *read_slot = ctx->read_slot, *call_ret = ctx->call_ret, *par = ctx->par;
  char *claimed = ctx->claimed;
  /* 5f. a tuple taken apart where it lands: element i is target i's source */
  oa_tuple_targets(c, sl, n, read_slot, call_ret, claimed, par, ctx->dead, ctx->nc);

  oa_printer_claims(c, ctx);   /* 5e. */

  /* 6. a slot read left unclaimed escaped into an unmodeled context -> kill.
        A call whose value is a return slot is the same story: unless a slot
        write claimed it above, the value went somewhere unmodeled. And a
        return slot no call site reached at all may be a method entered by
        a route this pass never saw (oa_unreached_returns). Not a call whose
        value each reader throws away (oa_call_value_dropped). */
  for (int i = 0; i < ctx->nret_nodes; i++) {
    int id = ctx->ret_nodes[i];
    if (call_ret[id] >= 0 && !claimed[id] && !oa_is_value_ok(c, ctx, id) &&
        !oa_call_value_dropped(c, par, named, id, 0)) {
      /* (whether the table is nested is known once the components are joined, oa_resolve_components) */
      if (oa_branch_tail(c, ctx, id)) sl[call_ret[id]].branch_out = 1;
      else sl[call_ret[id]].alive = 0;
    }
  }
  for (int i = 0; i < ctx->nrnodes; i++) {
    int id = ctx->rnodes[i];
    if (read_slot[id] >= 0 && !claimed[id]) sl[read_slot[id]].alive = 0;
  }
  /* a write answers the Array it stores: one whose value something reads
     (`$g = (rows = [])`) hands the slot's Array on as a read would, to a
     consumer no slot models. Not the last statement of a block whose every
     answer is thrown away (`bench { c = table(3, 4) }`), as for a call: what
     a method returned, whose C is its return slot's. A literal there is built
     for what reads it, and so are the arms of an `if`, which one C value
     holds. */
  if (ctx->has_lv_slot) {
    NT_FOREACH_KIND(c->nt, NK_LocalVariableWriteNode, id) {
      if (ctx->dead && ctx->dead[id]) continue;
      int i = oa_local_slot(c, ctx, id);
      if (i < 0 || oa_value_dropped(c, id)) continue;
      int v = nt_ref(c->nt, id, "value"), st = par[id], own = st >= 0 && nt_kind(c->nt, st) == NK_StatementsNode ? par[st] : -1;
      int returned = v >= 0 && v < ctx->nc && call_ret[v] >= 0 && own >= 0 &&
                     (nt_kind(c->nt, own) == NK_BlockNode || nt_kind(c->nt, own) == NK_DefNode);
      if (!returned || !oa_call_value_dropped(c, par, named, id, 0)) sl[i].alive = 0;
    }
  }
  oa_unreached_returns(c, sl, n, named, par);
}

static int narrow_object_arrays(Compiler *c);
/* A method that returns a local took the local's table kind for its return.
   Where the pass after the fixpoint gives the local its boxed Array back,
   the return follows it: no inference round is left to do that. */
void settle_returned_tables(Compiler *c) {
  const NodeTable *nt = c->nt;
  for (int s = 1; s < c->nscopes; s++) {
    Scope *sc = &c->scopes[s];
    if (!ty_is_ptr_array(sc->ret) || sc->ret_oa_pin != TY_UNKNOWN || sc->ret_rbs_seeded || sc->body < 0) continue;
    int last = sc->body, bn = 1;
    while (last >= 0 && bn > 0) {
      NodeKind k = nt_kind(nt, last);
      int inner = k == NK_IfNode ? nt_ref(nt, last, "statements") : k == NK_StatementsNode ? last : -1;
      if (inner < 0) break;
      const int *bb = nt_arr(nt, inner, "body", &bn);
      last = bn > 0 ? bb[bn - 1] : -1;
    }
    if (last < 0 || nt_kind(nt, last) != NK_LocalVariableReadNode) continue;
    LocalVar *lv = scope_local(sc, nt_str(nt, last, "name"));
    if (lv && lv->type == TY_POLY_ARRAY) scope_set_ret(sc, TY_POLY_ARRAY);
  }
}
int narrow_object_arrays_framed(Compiler *c) {
  AnProgramSlots ps;
  an_program_slots_note(c, &ps);
  int r = narrow_object_arrays(c);
  an_program_slots_settle(c, &ps);
  return r;
}
int narrow_object_arrays_post_fixpoint(Compiler *c) {
  g_oa_after_fixpoint = 1;
  int r = narrow_object_arrays_framed(c);
  g_oa_after_fixpoint = 0;
  return r;
}
/* oa_value_dropped's answer, and also the last value of a block given to
   a method of the program's, called on self or on an object of one class,
   whose every yield's value is itself thrown away (`def each_session;
   list.each { |s| yield s }; end`), followed a few calls deep. */
static int oa_def_yields_dropped(Compiler *c, const int *par, OaSpelled *named, int mi, int depth);
/* Can no call of the program read a Thread's value? Every `value` call is
   made on an object of one of the program's classes (named, or self in its
   instance method), and no name of the program calls it by name (`:value`
   for send, method or &:value, or a send of a name not written out). */
static int oa_no_thread_value_read_scan(Compiler *c);
static struct { const NodeTable *nt; int round, count, ans; } g_oa_no_thread_val = { NULL, -1, -1, 0 };
static int oa_no_thread_value_read(Compiler *c) {
  /* (asked for each Thread block's tail: one scan a round) */
  if (g_oa_no_thread_val.nt != c->nt || g_oa_no_thread_val.round != g_infer_round ||
      g_oa_no_thread_val.count != c->nt->count) {
    g_oa_no_thread_val.nt = c->nt;
    g_oa_no_thread_val.round = g_infer_round;
    g_oa_no_thread_val.count = c->nt->count;
    g_oa_no_thread_val.ans = oa_no_thread_value_read_scan(c);
  }
  return g_oa_no_thread_val.ans;
}
static int oa_no_thread_value_read_scan(Compiler *c) {
  const NodeTable *nt = c->nt;
  int ns = 0;
  const int *syms = nt_nodes_of_kind(nt, NK_SymbolNode, &ns);
  for (int i = 0; i < ns; i++) { const char *v = nt_str(nt, syms[i], "value"); if (v && sp_streq(v, "value")) return 0; }
  int nc = 0;
  const int *calls = nt_nodes_of_kind(nt, NK_CallNode, &nc);
  for (int i = 0; i < nc; i++) {
    int id = calls[i];
    const char *nm = nt_str(nt, id, "name");
    if (!nm) continue;
    if (sp_streq(nm, "send") || sp_streq(nm, "public_send") || sp_streq(nm, "__send__")) {
      int argc = 0;
      const int *av = nt_call_args(nt, id, &argc);
      if (argc < 1 || nt_kind(nt, av[0]) != NK_SymbolNode) return 0;
      continue;
    }
    if (!sp_streq(nm, "value")) continue;
    int recv = nt_ref(nt, id, "receiver");
    if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) {
      int sc = id < c->node_cap && c->nscope ? c->nscope[id] : -1;
      if (sc < 0 || sc >= c->nscopes || c->scopes[sc].is_cmethod || c->scopes[sc].class_id < 0 ||
          class_is_builtin_or_standin(c, c->scopes[sc].class_id)) return 0;
      continue;
    }
    TyKind rt = infer_type(c, recv);
    if (!ty_is_object(rt) || class_is_builtin_or_standin(c, ty_object_class(rt))) return 0;
  }
  return 1;
}
/* whether the call may reach a method of the program's that yields: such a call has the block's value for its own,
   where a builtin like each answers its receiver. An Array nobody reopened with the name keeps its builtin, whatever
   other class of the program's (any Struct has an each) defines the name too. */
static int oa_program_yields_under(Compiler *c, int call) {
  const char *name = nt_str(c->nt, call, "name");
  int recv = nt_ref(c->nt, call, "receiver");
  TyKind rt = recv >= 0 ? infer_type(c, recv) : TY_UNKNOWN;
  if ((ty_is_array(rt) || ty_is_obj_array(rt)) && !cplan_builtin_overridden(c, "Array", name)) return 0;
  for (int i = 0; name && i < c->nscopes; i++)
    if (c->scopes[i].yields && c->scopes[i].name && sp_streq(c->scopes[i].name, name) && !comp_scope_is_prelude(c, i))
      return 1;
  return 0;
}

static int oa_call_value_dropped(Compiler *c, const int *par, OaSpelled *named, int v, int depth) {
  const NodeTable *nt = c->nt;
  /* the nodes the walk is asking about: one met again is a value that
     only goes round (`def stop = @pool.stop`, a call of its own name), and
     a reader is looked for on the other paths */
  static int on_walk[8];
  if (oa_value_dropped(c, v)) return 1;
  for (int i = 0; i < depth && i < 8; i++) if (on_walk[i] == v) return 1;
  if (depth > 6) return 0;
  on_walk[depth] = v;
  VpUp up;
  if (vp_climb(nt, par, v, AN_DROP_CLIMB, &up) != VPU_ENDED || up.reach) return 0;
  /* the method's own value (`def drain = stop`): dropped where every call
     of the method's name drops it */
  if (nt_kind(nt, up.parent) == NK_DefNode) {
    const char *dn = nt_str(nt, up.parent, "name");
    int ms = -1;
    for (int i = 0; i < c->nscopes && ms < 0; i++) if (c->scopes[i].def_node == up.parent) ms = i;
    /* (a method that answers a yielding call's block value returns the table
       in its own C result, which stays the boxed Array: no return slot
       follows it there) */
    if (ms >= 0 && !c->scopes[ms].yields && c->scopes[ms].ret == TY_POLY_ARRAY && nt_kind(nt, v) == NK_CallNode &&
        nt_kind(nt, nt_ref(nt, v, "block")) == NK_BlockNode && oa_program_yields_under(c, v))
      return 0;
    return dn && ms >= 0 && !oa_entered_unseen(&c->scopes[ms]) &&
           oa_name_only_dropped_calls(c, par, named, dn, depth + 1, c->scopes[ms].class_id, c->scopes[ms].is_cmethod);
  }
  if (nt_kind(nt, up.parent) != NK_BlockNode) return 0;
  int call = vp_up_block_call(nt, par, &up);
  const char *cn = call >= 0 ? nt_str(nt, call, "name") : NULL;
  if (!cn) return 0;
  /* Mutex#synchronize answers its block's value */
  if (sp_streq(cn, "synchronize") && nt_ref(nt, call, "receiver") >= 0 &&
      infer_type(c, nt_ref(nt, call, "receiver")) == TY_MUTEX && !cplan_builtin_overridden(c, "Mutex", cn))
    return oa_call_value_dropped(c, par, named, call, depth + 1);
  /* a Thread's block answers what Thread#value reads, and only that: the
     builtin Thread.new (not a program's `new` that answers a Thread) */
  if (sp_streq(cn, "new") && infer_type(c, call) == TY_THREAD) {
    const char *bn = const_recv_builtin_name(c, nt_ref(nt, call, "receiver"));
    return bn && sp_streq(bn, "Thread") && oa_no_thread_value_read(c);
  }
  /* a builtin iterator moved onto its copy (`__enum_each_with_index__0(recv) { }`,
     desugar_builtin_enum_calls): the copy's yields are the walk's */
  int ecopy = (int)nt_int(nt, call, "enum_copy", -1);
  if (ecopy >= 0 && nt_kind(nt, ecopy) == NK_DefNode) {
    int ms = -1;
    for (int i = 0; i < c->nscopes && ms < 0; i++) if (c->scopes[i].def_node == ecopy) ms = i;
    /* (a copy no call runs, left out of the analysis: its yields are not read) */
    return ms >= 0 && !an_reach_skips(c, ms) && oa_def_yields_dropped(c, par, named, ms, depth);
  }
  int recv = nt_ref(nt, call, "receiver"), cls = -1;
  if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) {
    int s = call < c->node_cap && c->nscope ? c->nscope[call] : -1;
    /* (in a class method the call is the class side's, which this lookup does not read) */
    if (s >= 0 && s < c->nscopes && c->scopes[s].is_cmethod) return 0;
    cls = s >= 0 && s < c->nscopes ? c->scopes[s].class_id : -1;
  }
  else {
    TyKind rt = infer_type(c, recv);
    if (ty_is_object(rt)) cls = ty_object_class(rt);
  }
  if (cls < 0) {
    /* (a method of the program's the call plan names alone: a top-level
       iterator, or a builtin walk lowered onto one, `__strw_chain_walk`) */
    int t[CPT_MAX];
    if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) return 0;
    return cplan_targets(c, call, t, CPT_MAX) == 1 && t[0] >= 0 && t[0] < c->nscopes &&
           !oa_entered_unseen(&c->scopes[t[0]]) && oa_def_yields_dropped(c, par, named, t[0], depth);
  }
  MethodLookup ml = { .def_class = -1 };
  int mi = call_target(c, call, cls, cn, 0, &ml);
  if (mi < 0 || mi >= c->nscopes || c->scopes[mi].def_node < 0 || dispatch_impl_count(c, call, cls, cn) != 1) return 0;
  return oa_def_yields_dropped(c, par, named, mi, depth);
}
/* Does every yield of method scope mi throw its value away (one at least)? */
static int oa_def_yields_dropped(Compiler *c, const int *par, OaSpelled *named, int mi, int depth) {
  const NodeTable *nt = c->nt;
  int def = c->scopes[mi].def_node, ny = 0, seen = 0;
  /* a block the method hands on (&blk, super) may be read by another method's yield */
  if (def < 0 || c->scopes[mi].blk_param || nt_subtree_has_kind(nt, def, NK_SuperNode) ||
      nt_subtree_has_kind(nt, def, NK_ForwardingSuperNode)) return 0;
  const int *ys = nt_nodes_of_kind(nt, NK_YieldNode, &ny);
  for (int i = 0; i < ny; i++) {
    int q = par[ys[i]];
    while (q >= 0 && nt_kind(nt, q) != NK_DefNode) q = par[q];
    if (q != def) continue;
    seen = 1;
    if (!oa_call_value_dropped(c, par, named, ys[i], depth + 1)) return 0;
  }
  return seen;
}
/* Reconsider every candidate on each inference round. Only the pins
   written for pointer arrays belong to this pass (#3781). */
static void oa_reset_arrays(Compiler *c) {
  for (int s = 0; s < c->nscopes; s++) {
    Scope *sc = &c->scopes[s];
    for (int li = 0; li < sc->nlocals; li++) {
      TyKind pn = sc->locals[li].oa_pin;
      if (ty_is_ptr_array(pn)) lv_set_type(&sc->locals[li], TY_POLY_ARRAY);
      /* Enumerable's per-site copy types `__self` from its argument, so a
         nested table arrives here already narrowed and would miss the
         candidate list. The argument loop then reads "param not a candidate"
         as a kill and the caller's table oscillates with the pin reassert.
         Put the copy's receiver back on the poly array and let this round's
         evidence decide it again, the same as a pin this pass wrote itself. */
      if (sc->name && strncmp(sc->name, "__enum_", 7) == 0 &&
          sc->locals[li].name && sp_streq(sc->locals[li].name, "__self") &&
          ty_is_row_table(sc->locals[li].type))
        lv_set_type(&sc->locals[li], TY_POLY_ARRAY);
    }
  }
  for (int i = 0; i < c->nconsts; i++)
    if (ty_is_ptr_array(c->consts[i].oa_pin)) lv_set_type(&c->consts[i], TY_POLY_ARRAY);
}

/* A builder that lost its last candidate no longer appears in this
   round's sources. Remember every cleared request so its disappearance
   still counts as a change, including in rounds with no candidates. */
static int *oa_clear_wants(Compiler *c, int *count) {
  const NodeTable *nt = c->nt;
  int n_cleared = 0, cap_cleared = 0;
  int *cleared = NULL;
  if (c->arr_want) {
    for (int qi = 0; qi < g_oa_empt_mine_n; qi++) {
      int id = g_oa_empt_mine_ids[qi];
      if (id < 0 || id >= g_oa_empt_mine_cap || !g_oa_empt_mine[id]) continue;
      int table_lit = g_oa_empt_mine[id] & OA_TABLE_LIT;
      g_oa_empt_mine[id] = 0;
      if (id >= c->nt->count || id >= c->node_cap) continue;
      if (!table_lit && !ty_is_prim_array(c->arr_want[id])) continue;
      comp_set_arr_want(c, id, TY_UNKNOWN);
      SP_VEC_ENSURE(cleared, cap_cleared, n_cleared + 1, 16);
      cleared[n_cleared++] = id;
    }
    g_oa_empt_mine_n = 0;
    int keep = 0;
    for (int qi = 0; qi < c->arr_want_ptr_n; qi++) {
      int id = c->arr_want_ptr_ids[qi];
      if (id < 0 || id >= c->nt->count || id >= c->node_cap || !ty_is_ptr_array(c->arr_want[id])) continue;
      int drop = 0;
      if (nt_kind(nt, id) == NK_ArrayNode) {
        if (ty_is_obj_array(c->arr_want[id]) && !is_empty_array_literal(nt, id, c->node_cap)) drop = 1;
      }
      else if (nt_kind(nt, id) == NK_CallNode) {
        const char *rn = nt_str(nt, id, "name");
        if (rn && is_map_alias(rn)) drop = 1;
      }
      if (!drop) { c->arr_want_ptr_ids[keep++] = id; continue; }
      comp_set_arr_want(c, id, TY_UNKNOWN);
      SP_VEC_ENSURE(cleared, cap_cleared, n_cleared + 1, 16);
      cleared[n_cleared++] = id;
    }
    c->arr_want_ptr_n = keep;
  }
  *count = n_cleared;
  return cleared;
}

typedef struct { OAS *v; int n, cap; } OaSlots;

/* Each slot starts in its own component, with no row or class evidence.
   Its previous pin is saved for convergence and possible restoration. */
static OAS *oa_add_slot(OaSlots *slots, int scope, LocalVar *lv, TyKind *pin) {
  int i = slots->n;
  SP_VEC_ENSURE(slots->v, slots->cap, i + 1, 16);
  slots->v[i] = (OAS){ .sidx = scope, .lv = lv, .cls = -1, .alive = 1, .uf = i,
                       .old_pin = *pin, .ici = -1, .iiv = -1, .row_cls = -1 };
  *pin = TY_UNKNOWN;
  slots->n++;
  return &slots->v[i];
}

/* An inherited field shares its declaring class's slot. Even a field
   exposed to computed writes participates, so its seed can conflict. */
static void oa_ivar_slots(Compiler *c, OaSlots *slots) {
  for (int ci = 0; ci < c->nclasses; ci++) {
    ClassInfo *cl = &c->classes[ci];
    if (cl->def_node < 0 || comp_class_is_module(c, cl)) continue;
    if (cl->is_struct || cl->is_data || cl->is_native_class || cl->is_value_type) continue;
    int exposed = -1;
    for (int iv = 0; iv < cl->nivars; iv++) {
      const char *ivn = cl->ivars[iv];
      if (!ivn || ivn[0] != '@') continue;
      if (cl->ivar_oa_type[iv] != TY_UNKNOWN) {
        /* this pass's own narrowing from the last round: back on the poly
           array, the evidence decides again (the same reset the locals get) */
        ivar_set_type(cl, iv, TY_POLY_ARRAY); { cl->ivar_int_table[iv] = 0; comp_touch_class(cl->idx); }
      }
      if (cl->ivar_types[iv] != TY_POLY_ARRAY || cl->ivar_int_table[iv]) continue;
      if (class_ivar_pinned(cl, ivn)) continue;
      const char *bare = ivn + 1;
      if (comp_is_sg_writer(cl, bare) || comp_is_sg_reader(cl, bare)) continue;
      int inherited = 0;
      for (int k = cl->parent; k >= 0; k = c->classes[k].parent)
        if (comp_ivar_index(&c->classes[k], ivn) >= 0) { inherited = 1; break; }
      /* a subclass's copy of an ancestor's ivar is that ancestor's slot: the
         decision is applied to every copy, and reset with it above */
      if (inherited) { cl->ivar_oa_type[iv] = TY_UNKNOWN; continue; }
      if (exposed < 0) exposed = computed_ivar_set_at_or_under(c, ci);
      OAS *slot = oa_add_slot(slots, -1, NULL, &cl->ivar_oa_type[iv]);
      slot->ici = ci;
      slot->iiv = iv;
      slot->alive = !exposed;
      /* A nested seed contributes evidence like a row pushed at runtime.
         Its own slot must remain eligible to detect a conflict (#4484). */
      if (cl->ivar_oa_seed[iv] == SEED_OA_INT_TABLE) slot->cls = OA_CLS_IA;
      else if (cl->ivar_oa_seed[iv] == SEED_OA_FLT_TABLE) slot->cls = OA_CLS_FA;
      else if (cl->ivar_oa_seed[iv] == SEED_OA_STR_TABLE) slot->cls = OA_CLS_SA;
      slot->seeded = OA_CLS_IS_NESTED(slot->cls);
    }
  }
}

static OaSlots oa_candidates(Compiler *c) {
  OaSlots slots = {0};
  for (int s = 0; s < c->nscopes; s++) {
    Scope *sc = &c->scopes[s];
    for (int li = 0; li < sc->nlocals; li++) {
      LocalVar *lv = &sc->locals[li];
      /* A block parameter is no candidate, but a desugared one (`B1_9_tb`)
         is marked one only once infer_block_params has run: a first round
         that narrowed it as a plain local left its pointer-array pin, which
         nothing here restores or drops. oa_reset_arrays put it back on the
         poly array each round, infer_write_types re-asserted the pin, and
         the walk's boxed element unpinned the type again, to the cap
         (`[[[1]]].each { |tb| tb << [0] }`). The pin is this pass's own,
         and with no slot it is withdrawn. */
      if (lv->is_block_param && ty_is_ptr_array(lv->oa_pin)) lv->oa_pin = TY_UNKNOWN;
      if (lv->type != TY_POLY_ARRAY || lv->is_block_param || lv->rbs_seeded || cext_scope(c, s)) continue;
      OAS *slot = oa_add_slot(&slots, s, lv, &lv->oa_pin);
      if (lv->oa_seed > 0) slot->cls = lv->oa_seed - 1;
    }
  }
  /* A return connects its callers to the same storage. Enroll only
     methods with one return type we can change and known call sites. */
  for (int s = 0; s < c->nscopes; s++) {
    Scope *sc = &c->scopes[s];
    if (ty_is_ptr_array(sc->ret_oa_pin)) scope_set_ret(sc, TY_POLY_ARRAY);
    if ((sc->ret != TY_POLY_ARRAY && !oa_untyped_walk_tail(c, s)) || !sc->name || sc->def_node < 0) continue;
    if (sc->ret_rbs_seeded || sc->ret_specialized) continue;
    /* `new` answers the object, never initialize's value: a constructor
       ending in `@items << x` has no return slot to keep alive, and one that
       joined the ivar's component through that push would only sink it */
    if (is_initialize_name(sc->name)) continue;
    if (sc->yields || scope_yields_by_proc(sc) ||
        sc->cs_synth || sc->is_transplanted_source) continue;
    /* a runtime protocol enters the method with no call node to vet, and the
       emitted protocol call reads the boxed array back (`5 + money` asks
       Money#coerce for a pair) */
    if (method_name_implicitly_invoked(sc->name)) continue;
    oa_add_slot(&slots, s, NULL, &sc->ret_oa_pin);
  }
  oa_ivar_slots(c, &slots);
  /* A C extension can reach any constant by name with rb_const_get. */
  for (int i = 0; i < c->nconsts && !c->n_cext_extensions; i++) {
    LocalVar *cv = &c->consts[i];
    if (cv->type != TY_POLY_ARRAY || cv->rbs_seeded) continue;
    oa_add_slot(&slots, OA_CONST, cv, &cv->oa_pin);
  }
  return slots;
}

/* A boxed table can still contain typed String arrays. When a walk can
   change the element kind, widen a fresh row (such as split's result)
   as the map places it in the table, before any alias can see it. */
static void oa_widen_string_rows(Compiler *c, const OAS *root) {
  const NodeTable *nt = c->nt;
  for (const OaInput *e = root->sources; e; e = e->next) {
    int src = e->node;
    if (nt_kind(nt, src) != NK_CallNode || !is_map_alias(nt_str(nt, src, "name"))) continue;
    int blk = nt_ref(nt, src, "block");
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
    int body = nt_ref(nt, blk, "body"), n = 0;
    const int *bb = body >= 0 ? nt_arr(nt, body, "body", &n) : NULL;
    if (bb && n && infer_type(c, bb[n - 1]) == TY_STR_ARRAY)
      widen_boxed_arrays_of(c, bb[n - 1]);
  }
}

/* All unions and input appends are complete. Link the now-stable entries
   to their final roots in recording order. No slot has to search other
   components for its rows, builders or seed. */
static void oa_resolve_components(Compiler *c, OAS *sl, int n) {
  for (int i = g_oa_empt.n - 1; i >= 0; i--) {
    OaInput *e = &g_oa_empt.v[i];
    OAS *root = &sl[oa_uf_find(sl, e->slot)];
    e->next = root->rows;
    root->rows = e;
  }
  for (int i = g_oa_src.n - 1; i >= 0; i--) {
    OaInput *e = &g_oa_src.v[i];
    OAS *root = &sl[oa_uf_find(sl, e->slot)];
    e->next = root->sources;
    root->sources = e;
  }
  for (int i = 0; i < n; i++) {
    int r = oa_uf_find(sl, i);
    sl[r].last_member = i;
    if (r == i) continue;
    sl[r].seeded |= sl[i].seeded;
    sl[r].cls = oa_cls_join(c, sl[r].cls, sl[i].cls);
    if (sl[i].needs_cmp) sl[r].needs_cmp = 1;
    if (sl[i].removes) sl[r].removes = 1;
    if (sl[i].poly_elem) sl[r].poly_elem = 1;
    sl[r].open_elem |= sl[i].open_elem;
    sl[r].row_iter |= sl[i].row_iter;
    if (!sl[i].alive) sl[r].alive = 0;
    sl[r].row_cls = oa_cls_join(c, sl[r].row_cls, sl[i].row_cls);
    sl[r].row_escape |= sl[i].row_escape;
    sl[r].row_mut |= sl[i].row_mut;
    sl[r].odd_elem |= sl[i].odd_elem;
    sl[r].printed |= sl[i].printed;
    sl[r].branch_out |= sl[i].branch_out;
  }
  /* A table whose every element is an empty row (`Array.new(n) { [] }`) has
     no element evidence of its own. When every row it hands out is pushed
     only Integers, or only Floats, and goes nowhere else (oa_row_use), the
     pushes are its evidence, as an `Array[Array[Integer]]` seed is (#4484):
     it narrows, and its empty rows are built at that kind below. */
  for (int i = 0; i < n; i++) {
    if (oa_uf_find(sl, i) != i || sl[i].cls != -1 || sl[i].row_escape || sl[i].odd_elem ||
        !OA_CLS_IS_NESTED(sl[i].row_cls))
      continue;
    /* ... and when every empty row can be built at that kind */
    if (oa_empty_rows(c, &sl[i], sl[i].row_cls) > 0) sl[i].cls = sl[i].row_cls;
  }
  /* The same holds for a table with rows of its own (`x = [[1, 2], [], [3, 4]]`).
     A seeded one is left to oa_seeded_literal_rows, which builds such a row
     at the seed's kind. And only a table renders boxed as a printer reads
     it (oa_printer_takes_args). An object array holds no row at all: an
     empty `[]` beside the objects (`[[], P.new]`) keeps it boxed. */
  for (int i = 0; i < n; i++)
    if (oa_uf_find(sl, i) == i &&
        (OA_CLS_IS_NESTED(sl[i].cls) ? oa_empty_rows(c, &sl[i], sl[i].cls) < 0 && !sl[i].seeded
                                     : sl[i].printed || (sl[i].cls >= 0 && sl[i].rows)))
      sl[i].alive = 0;
  /* a table whose rows a walk's block may store another kind of value
     into keeps its rows boxed */
  for (int i = 0; i < n; i++)
    if (oa_uf_find(sl, i) == i && ((sl[i].cls == OA_CLS_IA && (sl[i].row_mut & (sl[i].seeded ? 1 : 5))) ||
                                   (sl[i].cls == OA_CLS_FA && (sl[i].row_mut & (sl[i].seeded ? 2 : 10))) ||
                                   (sl[i].cls == OA_CLS_SA && (sl[i].row_mut & 16)))) {
      if (sl[i].cls == OA_CLS_SA) oa_widen_string_rows(c, &sl[i]);
      sl[i].alive = 0;
    }
  /* a nested scalar table at a method's branch tail is handed on boxed by reference (#4486); any other
     narrowed Array there would meet a boxed or general Array return */
  for (int i = 0; i < n; i++)
    if (oa_uf_find(sl, i) == i && sl[i].branch_out && !OA_CLS_IS_NESTED(sl[i].cls)) sl[i].alive = 0;
  oa_seeded_literal_rows(c, sl, n);
}

/* A builder follows its component, including a return to TY_UNKNOWN when
   it escapes in a later round. infer_type re-reads arr_want on each pass.
   Only stamp empty rows whose existing want permits the new type. */
static void oa_stamp_inputs(Compiler *c, OAS *root, int member, TyKind ty) {
  if (!c->arr_want) return;
  int table = ty_is_row_table(ty);
  /* Aliases all reach the same decision. Preserve slot order for shared
     nodes: the first empty-row stamp wins, the last builder stamp wins. */
  if (table && root->rows) {
    TyKind row = ty_array_elem(ty);
    for (const OaInput *e = root->rows; e; e = e->next) {
      int lit = e->node;
      if (lit >= c->node_cap || c->arr_want[lit] != TY_UNKNOWN) continue;
      comp_set_arr_want(c, lit, row);
      if (root->seeded) oa_mark_seed_row(lit);
      else oa_mark_empty_mine(lit);
    }
    root->rows = NULL;
  }
  if (member != root->last_member) return;
  for (const OaInput *e = root->sources; e; e = e->next) {
    int src = e->node;
    if (src >= c->node_cap) continue;
    /* (a boxed table's empty literal another pass asked for boxed: the request stands, or the two take turns) */
    if (ty == TY_UNKNOWN && c->arr_want[src] == TY_POLY_ARRAY && is_empty_array_literal(c->nt, src, c->node_cap)) continue;
    comp_set_arr_want(c, src, ty);
    if (table && nt_kind(c->nt, src) == NK_ArrayNode) oa_mark_table_literal(src);
  }
}

static void oa_pin_ivar(ClassInfo *cl, int iv, TyKind ty) {
  ivar_set_type(cl, iv, ty);
  cl->ivar_oa_type[iv] = ty;
  cl->ivar_int_table[iv] = 1;
}

static void oa_pin_slot(Compiler *c, OAS *slot, TyKind ty) {
  /* No decision leaves an ivar boxed. Locals and returns can carry a pin
     from element narrowing, which must survive for convergence (#3781). */
  if (ty == TY_UNKNOWN) {
    if (slot->ici < 0) oa_restore_pin(c, slot);
  } else if (slot->ici >= 0) {
    ClassInfo *cl = &c->classes[slot->ici];
    oa_pin_ivar(cl, slot->iiv, ty);
    /* Even an unreferenced subclass shares its ancestor's layout prefix.
       is_descendant would miss those copies (#10592). */
    for (int k = 0; k < c->nclasses; k++) {
      ClassInfo *kc = &c->classes[k];
      for (int x = kc->parent; x >= 0; x = c->classes[x].parent) {
        if (x != slot->ici) continue;
        int iv = comp_ivar_index(kc, cl->ivars[slot->iiv]);
        if (iv >= 0) oa_pin_ivar(kc, iv, ty);
        break;
      }
    }
  } else if (slot->lv) {
    lv_set_type(slot->lv, ty);
    slot->lv->oa_pin = ty;
    slot->lv->oa_grace = 0;
  } else {
    Scope *sc = &c->scopes[slot->sidx];
    scope_set_ret(sc, ty);
    sc->ret_oa_pin = ty;
    sc->ret_oa_grace = 0;
  }
}

static int oa_apply_slots(Compiler *c, OAS *sl, int n) {
  for (int i = 0; i < n; i++) {
    OAS *root = &sl[oa_uf_find(sl, i)];
    if (sl[i].ici >= 0) {
      ClassInfo *cl = &c->classes[sl[i].ici];
      if (cl->ivar_oa_seed[sl[i].iiv] < 0)
        cl->ivar_oa_conflict[sl[i].iiv] = root->cls == -2 ? 1 : root->cls == OA_CLS_PIA ? 2 : 0;
    }
    TyKind ty = TY_UNKNOWN;
    if (oa_component_narrows(c, root))
      ty = OA_CLS_IS_NESTED(root->cls) ? oa_table_kind(root->cls) : ty_obj_array(root->cls);
    oa_pin_slot(c, &sl[i], ty);
    oa_stamp_inputs(c, root, i, ty);
  }
  /* the round changed something exactly when some slot's decision differs from
     the one it carried in -- the fixpoint's convergence test depends on this
     being false once the evidence settles. */
  for (int i = 0; i < n; i++) {
    TyKind now = sl[i].ici >= 0 ? c->classes[sl[i].ici].ivar_oa_type[sl[i].iiv]
               : sl[i].lv ? sl[i].lv->oa_pin : c->scopes[sl[i].sidx].ret_oa_pin;
    if (now != sl[i].old_pin) return 1;
  }
  return 0;
}

/* Build only the indexes this round uses. Field and return indexes store
   slot + 1, leaving zero for an untracked field or method. */
static void oa_index_slots(Compiler *c, OaCtx *ctx) {
  for (int i = 0; i < ctx->n; i++) {
    const OAS *slot = &ctx->sl[i];
    int ci = slot->ici, s = slot->sidx;
    if (ci >= 0) {
      ClassInfo *cl = &c->classes[ci];
      if (!ctx->ivslot) ctx->ivslot = sp_xcalloc((size_t)c->nclasses, sizeof(int *));
      if (!ctx->ivslot[ci]) ctx->ivslot[ci] = sp_xcalloc((size_t)cl->nivars, sizeof(int));
      ctx->ivslot[ci][slot->iiv] = i + 1;
      const char *name = cl->ivars[slot->iiv] + 1;
      if (!anh_has(&ctx->ivnames, name)) anh_add(&ctx->ivnames, name);
    } else if (s == OA_CONST) {
      ctx->has_const_slot = 1;
      if (slot->lv && slot->lv->name && !anh_has(&ctx->const_names, slot->lv->name))
        anh_add(&ctx->const_names, slot->lv->name);
    } else if (slot->lv) {
      if (!ctx->has_lv_slot) ctx->has_lv_slot = sp_xcalloc((size_t)c->nscopes, 1);
      ctx->has_lv_slot[s] = 1;
    } else {
      if (!ctx->return_slot) ctx->return_slot = sp_xcalloc((size_t)c->nscopes, sizeof(int));
      ctx->return_slot[s] = i + 1;
    }
  }
}

static void oa_prepare_nodes(Compiler *c, OaCtx *ctx) {
  const NodeTable *nt = c->nt;
  int nc = ctx->nc;
  if (nc > c->oa_buf.cap) {
    int old_cap = c->oa_buf.cap;
    int ncap = old_cap ? old_cap * 2 : 1024;
    while (ncap < nc) ncap *= 2;
    c->oa_buf.read_slot = (int *)sp_xrealloc(c->oa_buf.read_slot, sizeof(int) * (size_t)ncap);
    c->oa_buf.call_ret = (int *)sp_xrealloc(c->oa_buf.call_ret, sizeof(int) * (size_t)ncap);
    c->oa_buf.claimed = (char *)sp_xrealloc(c->oa_buf.claimed, (size_t)ncap);
    c->oa_buf.flags = (unsigned char *)sp_xrealloc(c->oa_buf.flags, (size_t)ncap);
    for (int id = old_cap; id < ncap; id++) { c->oa_buf.read_slot[id] = -1; c->oa_buf.call_ret[id] = -1; }
    c->oa_buf.cap = ncap;
  }
  ctx->read_slot = c->oa_buf.read_slot;
  ctx->call_ret = c->oa_buf.call_ret;
  ctx->claimed = c->oa_buf.claimed;
  ctx->flags = c->oa_buf.flags;
  memset(ctx->claimed, 0, (size_t)nc);
  memset(ctx->flags, 0, (size_t)nc);
  /* The tail of a method body is the method's value, not a discarded
     statement. When the method has no return slot, mark its tail so
     oa_is_value_ok rejects it (#4490). An initialize run for its effects
     has no C result (repr_method_ret_ty): its tail is a discarded statement
     like any other. (Not every void: a method's own ret moves while the
     fixpoint runs, and the decision must not move with it.) */
  for (int s = 0; s < c->nscopes; s++) {
    Scope *sc = &c->scopes[s];
    if (sc->def_node < 0 || !sc->name || sc->body < 0) continue;
    if (ctx->return_slot && ctx->return_slot[s]) continue;
    if (scope_is_initialize(sc) && !sc->init_value) continue;
    int bn = 0; const int *bl = nt_arr(nt, sc->body, "body", &bn);
    if (bn > 0 && bl[bn - 1] >= 0 && bl[bn - 1] < nc) ctx->flags[bl[bn - 1]] |= OA_VOK_NONRET_TAIL;
  }
  /* When every method tail is read (all == 1, e.g. computed send) and par is
     present, oa_is_walk_disc computes statement/loop/block discardability on
     demand instead of pre-scanning every StatementsNode and iterator call. */
  if (!ctx->par || !oa_walk_disc_all_read(c, nc)) {
    oa_walk_disc(c, ctx->flags, nc);
    ctx->walk_disc_built = 1;
  }
}

/* After the fixpoint no use is checked again (cls_fact_join_verify): an Array of joined classes stays one only where
   the fixpoint left each slot of its component so. */
static void oa_keep_settled_joins(OaCtx *ctx) {
  OAS *sl = ctx->sl;
  if (!g_oa_after_fixpoint) return;
  for (int i = 0; i < ctx->n; i++) {
    OAS *root = &sl[oa_uf_find(sl, i)];
    if (root->cls >= 0 && root->cls < g_oa_joined_cap && g_oa_joined[root->cls] && sl[i].old_pin != ty_obj_array(root->cls))
      root->alive = 0;
  }
}

/* A deferred call is valid only while its receiver narrows to the chosen
   class. An invalidated call may rule out another, so repeat to stability. */
static void oa_recheck_calls(Compiler *c, OaCtx *ctx, OaCalls *calls) {
  OAS *sl = ctx->sl;
  for (;;) {
    int undone = oa_elem_from_undo(c, sl);
    for (int i = 0; i < calls->npend; i++) {
      OaPend *p = &calls->pend[i];
      if (p->cls < 0) continue;
      OAS *root = &sl[oa_uf_find(sl, p->slot)];
      if (root->cls == p->cls && oa_component_narrows(c, root)) continue;
      oa_dynamic_call(c, ctx, calls, p->id);
      int argc;
      const int *argv = nt_call_args(c->nt, p->id, &argc);
      for (int k = 0; k < argc; k++) {
        int arg = argv[k];
        if (arg >= 0 && arg < ctx->nc && ctx->read_slot[arg] >= 0)
          sl[ctx->read_slot[arg]].alive = 0;
      }
      p->cls = -1;
      undone = 1;
    }
    if (!undone) return;
    for (int i = 0; i < ctx->n; i++)
      if (!sl[i].alive) sl[oa_uf_find(sl, i)].alive = 0;
  }
}

static void oa_finish_round(Compiler *c, OaCtx *ctx, OaCalls *calls) {
  free(calls->answers);
  free(calls->pend);
  oa_byname_free(&calls->byname);
  anh_free(&calls->named.h);
  anh_free(&ctx->ivnames);
  anh_free(&ctx->const_names);
  if (ctx->ivslot) {
    for (int k = 0; k < c->nclasses; k++) free(ctx->ivslot[k]);
    free(ctx->ivslot);
  }
  /* The node buffers are reused. Only erase entries touched this round. */
  for (int i = 0; i < ctx->nrnodes; i++) ctx->read_slot[ctx->rnodes[i]] = -1;
  for (int i = 0; i < ctx->nret_nodes; i++) ctx->call_ret[ctx->ret_nodes[i]] = -1;
  free(ctx->rnodes);
  free(ctx->ret_nodes);
  free(ctx->has_lv_slot);
  free(ctx->return_slot);
  free(ctx->dead);
}

static int oa_narrow_slots(Compiler *c, OaSlots slots) {
  OaCtx ctx = { .sl = slots.v, .n = slots.n, .nc = c->nt->count ? c->nt->count : 1 };
  OaCalls calls = {0};
  oa_index_slots(c, &ctx);
  ctx.par = comp_parent_map(c);
  ctx.dead = oa_dead_block_given_arms(c, ctx.par, ctx.nc);
  oa_prepare_nodes(c, &ctx);

  oa_index_reads(c, &ctx);
  oa_indirect_writes(c, &ctx);
  oa_kill_iv_writers(c, ctx.sl, ctx.n, &ctx.ivnames);
  oa_classify_calls(c, &ctx, &calls);
  oa_classify_writes(c, &ctx);
  oa_return_sources(c, &ctx);
  oa_reflective_uses(c, &ctx, &calls);
  oa_claim_block_parameters(c, &ctx);
  oa_resolve_calls(c, &ctx, &calls);
  oa_check_escapes(c, &ctx, &calls.named);

  oa_resolve_components(c, ctx.sl, ctx.n);
  oa_keep_settled_joins(&ctx);
  oa_recheck_calls(c, &ctx, &calls);
  int changed = oa_apply_slots(c, ctx.sl, ctx.n);
  oa_finish_round(c, &ctx, &calls);
  return changed;
}

static int narrow_object_arrays(Compiler *c) {
  oa_reset_arrays(c);
  oa_index_reset();
  g_oa_empt.n = 0;
  g_oa_src.n = 0;
  g_oa_efrom_n = 0;
  g_oa_carg_n = 0;
  if (g_oa_joined_cap) memset(g_oa_joined, 0, (size_t)g_oa_joined_cap);
  int n_cleared;
  int *cleared = oa_clear_wants(c, &n_cleared);
  OaSlots slots = oa_candidates(c);
  int changed = oa_stamp_walked_tables(c);
  if (slots.n) changed |= oa_narrow_slots(c, slots);

  /* Recompute write types when an old builder request disappeared, even
     with no slots left. Clearing and reapplying a request is stable. */
  changed |= oa_want_dropped(c, cleared, n_cleared);
  free(cleared);
  free(slots.v);
  return changed;
}

/* Free all file-static heap caches owned by analyze_obj_array.c (called from
   analyze_caches_free). */
void analyze_obj_array_caches_free(void) {
  free(g_oa_joined); g_oa_joined = NULL; g_oa_joined_cap = 0;
  free(g_oa_ix.tab); g_oa_ix.tab = NULL; g_oa_ix.cap = 0; oa_index_reset();
  g_oa_pkg_pp.at = NULL; g_oa_pkg_pp.nsc = -1; g_oa_pkg_pp.yes = 0;
  g_oa_no_thread_val.nt = NULL; g_oa_no_thread_val.round = -1; g_oa_no_thread_val.count = -1; g_oa_no_thread_val.ans = 0;
  g_oa_after_fixpoint = 0;
  free(g_oa_empt.v); g_oa_empt = (OaInputs){0};
  free(g_oa_empt_mine); g_oa_empt_mine = NULL; g_oa_empt_mine_cap = 0;
  free(g_oa_empt_mine_ids); g_oa_empt_mine_ids = NULL; g_oa_empt_mine_n = 0; g_oa_empt_mine_ids_cap = 0;
  free(g_oa_src.v); g_oa_src = (OaInputs){0};
  free(g_oa_carg_slot); free(g_oa_carg_node);
  g_oa_carg_slot = g_oa_carg_node = NULL; g_oa_carg_n = g_oa_carg_cap = 0;
  free(g_oa_efrom_tgt); free(g_oa_efrom_src); free(g_oa_efrom_cls); free(g_oa_efrom_call);
  g_oa_efrom_tgt = g_oa_efrom_src = g_oa_efrom_cls = g_oa_efrom_call = NULL; g_oa_efrom_n = g_oa_efrom_cap = 0;
}
