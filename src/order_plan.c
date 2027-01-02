/* order_plan.c -- the operand-order record (#11506). See order_plan.h. */
#include "codegen_internal.h"
#include "analyze.h"
#include "order_plan.h"
#include "implicit_calls.h"
#include "method_table_check.h"
#include "codegen_call_arms.h"
#include "call_plan.h"
#include <limits.h>

/* Is a keyword's key or value one CRuby 4.0 reads without copying the
   call's splat first: a literal or a plain read, or an Array of them? */
static int kw_value_plain(const NodeTable *nt, int x) {
  switch (nt_kind(nt, x)) {
    case NK_IntegerNode: case NK_FloatNode: case NK_RationalNode: case NK_ImaginaryNode:
    case NK_StringNode: case NK_SymbolNode: case NK_RegularExpressionNode: case NK_LambdaNode:
    case NK_NilNode: case NK_TrueNode: case NK_FalseNode: case NK_SelfNode:
    case NK_LocalVariableReadNode: case NK_InstanceVariableReadNode: case NK_GlobalVariableReadNode:
    case NK_ClassVariableReadNode: case NK_ConstantReadNode: case NK_ConstantPathNode:
    case NK_NumberedReferenceReadNode: case NK_BackReferenceReadNode:
      return 1;
    case NK_ArrayNode: {
      int n = 0; const int *el = nt_arr(nt, x, "elements", &n);
      for (int i = 0; i < n; i++) if (!kw_value_plain(nt, el[i])) return 0;
      return 1;
    }
    default: return 0;
  }
}

/* Does a call of argv read its splat after the positionals that follow it: keywords, one splat, and no keyword more
   than a plain read, as CRuby takes such a splat's elements (`m(*b, b.pop, k: 5)` spreads what the pop left)? */
int call_reads_splat_late(Compiler *c, const int *argv, int argc, int kwh) {
  const NodeTable *nt = c->nt;
  if (kwh < 0) return 0;
  int nsplat = 0, kn = 0;
  for (int i = 0; i < argc; i++) nsplat += nt_kind(nt, argv[i]) == NK_SplatNode;
  const int *el = nt_arr(nt, kwh, "elements", &kn);
  for (int j = 0; j < kn; j++) {
    int key = nt_ref(nt, el[j], "key"), v = nt_ref(nt, el[j], "value");
    if ((key >= 0 && !kw_value_plain(nt, key)) || (v >= 0 && !kw_value_plain(nt, v))) return 0;
  }
  return nsplat == 1;
}

/* See order_plan.h. Operands that all answer yes need no ordering and no
   roots: nothing can run between them to collect a value or to move what
   another one reads. A node bound to a temp its value already ran into is
   that temp, whatever its shape, where the walk asks (w->ran). */
static int pure_walk_node(Compiler *c, int id, const OrderWalk *w);
/* Is call id an index read of a typed Array by an Integer (`@ref[addr & 3]`)? */
static int order_typed_index(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  int a = nt_ref(nt, id, "arguments"); int ac = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
  return nm && is_aref_name(nm) && recv >= 0 && ac == 1 && nt_ref(nt, id, "block") < 0 &&
         ty_is_array(repr_as_ty(c, recv)) && repr_as_ty(c, av[0]) == TY_INT &&
         !cplan_builtin_overridden(c, "Array", nm);
}
/* ...or its count (`size`, `length`, `empty?`), or a typed Hash's: the
   builtin reads a field, so where the program gives Array or Hash no method
   of the name (a reopen, or a module put ahead of it) the read runs no code,
   as the index read does. A String's is left out: a shared String slot's
   read can be a copy. */
static int order_typed_len(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (!nm || recv < 0 || nt_ref(nt, id, "arguments") >= 0 || nt_ref(nt, id, "block") >= 0) return 0;
  if (!is_len_alias(nm) && !sp_streq(nm, "empty?")) return 0;
  TyKind rt = repr_as_ty(c, recv);
  const char *cls = ty_is_array(rt) || ty_is_ptr_array(rt) ? "Array" : ty_is_hash(rt) ? "Hash" : NULL;
  return cls && !cplan_builtin_overridden(c, cls, nm);
}
int order_pure_walk(Compiler *c, int id, const OrderWalk *w) {
  if (id < 0 || (w->ran && w->ran(id))) return 1;
  int m = w->memo && id < w->memo_n;
  if (m && w->memo[id]) return w->memo[id] == 1;
  int r = pure_walk_node(c, id, w);
  if (m) w->memo[id] = r ? 1 : 2;
  return r;
}
/* Does `id`, an operand the record asks about (w->code), only read or
   build a value? */
static int walk_value_only(Compiler *c, int id, const OrderWalk *w) {
  switch (nt_kind(c->nt, id)) {
    case NK_GlobalVariableReadNode: case NK_BlockNode: case NK_LambdaNode:
    case NK_RegularExpressionNode:
      return 1;
    case NK_ConstantReadNode: case NK_ConstantPathNode: {
      if (!an_const_effect_runs_nothing(an_const_read_effect(c, id))) return 0;
      /* (a path evaluates its parent before it reads the leaf: `pick::PAT`
         runs `pick`) */
      return nt_kind(c->nt, id) != NK_ConstantPathNode || order_pure_walk(c, nt_ref(c->nt, id, "parent"), w);
    }
    /* (a frozen literal, `"lit"` or `"lit".freeze`; never a statement
       list, whose other statements run) */
    case NK_StringNode: case NK_InterpolatedStringNode: case NK_CallNode:
      return repr_frozen_literal_alone(c, id);
    default:
      return 0;
  }
}
static int pure_walk_node(Compiler *c, int id, const OrderWalk *w) {
  const NodeTable *nt = c->nt;
  if (w->code && walk_value_only(c, id, w)) return 1;
  NodeKind nk = nt_kind(nt, id);
  if ((nt_is_simple_literal_kind(nk) && nk != NK_StringNode) || nk == NK_SelfNode || nt_is_lvar_or_ivar_read_kind(nk))
    return 1;
  switch (nk) {
    /* a class variable reads its slot, as an ivar does; one no write
       declares raises NameError there, as an unset constant does below
       (cvar_read_raises); one that may be unset likewise (cvar_read_may_raise) */
    case NK_ClassVariableReadNode:
      return !cvar_read_may_raise(c, id);
    /* a constant the program defines reads its static (`cst_NAME`, see
       emit_constant_expr), as an ivar or class variable read does; one read
       during its own Class.new init can raise, and any other spelling (a
       class value, an engine constant, an undefined name) is left out, as is
       one that raises while it is unset */
    case NK_ConstantReadNode: {
      const char *cn = const_key_at(c, id);
      LocalVar *cv = cn ? comp_const(c, cn) : NULL;
      return cv && cv->type != TY_UNKNOWN && !cv->init_guarded && !const_has_flag(cv);
    }
    case NK_ParenthesesNode: case NK_StatementsNode: case NK_ArgumentsNode:
      break;
    /* (the record's: an Array literal builds its value from its parts,
       and so do a Range whose ends compare with a builtin's <=> and a
       Hash, or a call's keyword hash, whose keys hash with a builtin's
       #hash, which run nothing of the program's; the parts are asked) */
    case NK_ArrayNode: case NK_HashNode: case NK_KeywordHashNode:
      if (!w->code) return 0;
      break;
    case NK_RangeNode: case NK_AssocNode: {
      int k = nt_kind(nt, id) == NK_RangeNode;
      int lo = nt_ref(nt, id, k ? "left" : "key"), hi = k ? nt_ref(nt, id, "right") : -1;
      if (!w->code || (lo >= 0 && !ty_runs_no_code(repr_as_ty(c, lo))) ||
          (hi >= 0 && !ty_runs_no_code(repr_as_ty(c, hi))))
        return 0;
      break;
    }
    case NK_CallNode: {
      MtabMark mt_was = mtab_push_in(c, id);   /* (the call's question, asked under its parent's frame) */
      int pure = (!w->no_elems && order_typed_index(c, id)) || order_typed_len(c, id) || scalar_op_runs_no_code(c, id) ||
                 call_is_field_read(c, id);
      mtab_pop(c, mt_was);
      if (!pure) return 0;
      break;
    }
    default:
      return 0;
  }
  int nr = nt_num_refs(nt, id);
  for (int i = 0; i < nr; i++)
    if (!order_pure_walk(c, nt_ref_at(nt, id, i), w)) return 0;
  int na = nt_num_arrs(nt, id);
  for (int i = 0; i < na; i++) {
    int n = 0;
    const int *ids = nt_arr_at(nt, id, i, &n);
    for (int j = 0; j < n; j++)
      if (!order_pure_walk(c, ids[j], w)) return 0;
  }
  return 1;
}

/* ---- the list layer ---- */

static void oplist_push(OpList *l, int node) {
  if (node < 0) return;
  SP_VEC_ENSURE(l->node, l->cap, l->n + 1, 8);
  l->node[l->n++] = node;
}
/* the keys and values of a Hash literal's or a keyword hash's elements, in
   order; a `**h` element is one operand (its to_hash) */
static void oplist_assocs(const NodeTable *nt, int hash, OpList *l) {
  int n = 0;
  const int *el = nt_arr(nt, hash, "elements", &n);
  for (int i = 0; i < n; i++) {
    if (nt_kind(nt, el[i]) == NK_AssocNode) {
      oplist_push(l, nt_ref(nt, el[i], "key"));
      oplist_push(l, nt_ref(nt, el[i], "value"));
    }
    else oplist_push(l, el[i]);
  }
}
/* an ArgumentsNode's arguments: a keyword hash flattened, a splat in place */
static void oplist_args(const NodeTable *nt, int args, OpList *l) {
  if (args < 0) return;
  int n = 0;
  const int *av = nt_arr(nt, args, "arguments", &n);
  for (int i = 0; i < n; i++) {
    if (nt_kind(nt, av[i]) == NK_KeywordHashNode) oplist_assocs(nt, av[i], l);
    else oplist_push(l, av[i]);
  }
}
/* the block-pass operand, last: `&expr` (an anonymous `&` forwards a
   parameter and has none) */
static void oplist_block_pass(const NodeTable *nt, int owner, OpList *l) {
  int b = nt_ref(nt, owner, "block");
  if (b >= 0 && nt_kind(nt, b) == NK_BlockArgumentNode && nt_ref(nt, b, "expression") >= 0) oplist_push(l, b);
}
/* See order_plan.h. */
static int oplist_of(const Compiler *c, int owner, OpList *l) {
  const NodeTable *nt = c->nt;
  l->n = 0;
  l->guard = OPG_AT_CALL;
  if (owner < 0) return 0;
  switch (nt_kind(nt, owner)) {
    case NK_CallNode:
      l->kind = OPL_CALL;
      oplist_push(l, nt_ref(nt, owner, "receiver"));
      if (comp_safe_nav(c, owner)) l->guard = OPG_AFTER_RECV;
      oplist_args(nt, nt_ref(nt, owner, "arguments"), l);
      oplist_block_pass(nt, owner, l);
      return 1;
    case NK_IndexOperatorWriteNode:
      l->kind = OPL_INDEX_OP_WRITE;
      oplist_push(l, nt_ref(nt, owner, "receiver"));
      oplist_args(nt, nt_ref(nt, owner, "arguments"), l);
      oplist_push(l, nt_ref(nt, owner, "value"));
      return 1;
    case NK_SuperNode:
      l->kind = OPL_SUPER;
      oplist_args(nt, nt_ref(nt, owner, "arguments"), l);
      oplist_block_pass(nt, owner, l);
      return 1;
    case NK_YieldNode:
      l->kind = OPL_YIELD;
      oplist_args(nt, nt_ref(nt, owner, "arguments"), l);
      return 1;
    case NK_InterpolatedStringNode: case NK_InterpolatedSymbolNode:
    case NK_InterpolatedXStringNode: case NK_InterpolatedRegularExpressionNode: {
      l->kind = OPL_INTERP;
      int n = 0;
      const int *pv = nt_arr(nt, owner, "parts", &n);
      for (int i = 0; i < n; i++)
        if (nt_kind(nt, pv[i]) != NK_StringNode) oplist_push(l, pv[i]);
      return 1;
    }
    case NK_ArrayNode: {
      l->kind = OPL_ARRAY;
      int n = 0;
      const int *ev = nt_arr(nt, owner, "elements", &n);
      for (int i = 0; i < n; i++) oplist_push(l, ev[i]);
      return 1;
    }
    case NK_HashNode:
      l->kind = OPL_HASH;
      oplist_assocs(nt, owner, l);
      return 1;
    default:
      return 0;
  }
}
static void oplist_free(OpList *l) {
  free(l->node);
  memset(l, 0, sizeof *l);
}

/* Is this call a reader on a boxed receiver that every class the receiver
   can hold answers by a public attr_reader or Struct member, with no `def`
   of the name winning over it? The dispatch then reads a field in each arm
   and runs no code of the program's. A builtin value among them (bv, or a
   class of the builtin part bk alone, as a literal's Integer or String
   seeds it) answers with its own method or raises NoMethodError, which
   runs none either when no builtin has the name or every one that has it
   reads a value, the program defines no method of the name a builtin
   could take, and no method_missing. */
static int call_is_poly_field_read(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (!nm || recv < 0 || nt_ref(nt, id, "block") >= 0 || nt_ref(nt, id, "arguments") >= 0) return 0;
  if (repr_as_ty(c, recv) != TY_POLY) return 0;
  const ClsSet *s = cls_fact_node(c, recv);
  if (!s || s->all || s->os || s->n == 0) return 0;
  if (an_user_defines_method(c, "method_missing")) return 0;
  if ((s->bv || cls_bk_any(s)) && (an_user_defines_method(c, nm) ||
                                   (!is_plain_builtin_reader(nm) &&
                                    (builtin_object_method_known(nm) || builtin_instance_name_known(nm)))))
    return 0;
  for (int k = cls_set_next(s, -1); k >= 0; k = cls_set_next(s, k)) {
    if (k >= c->nclasses || c->classes[k].is_native_class) return 0;
    if (!call_attr_target(c, -1, k, nm, 0, NULL)) return 0;
    if (cplan_method_vis(c, id, k, nm, 0, NULL) != SP_VIS_PUBLIC) return 0;
  }
  return 1;
}

/* Is type t an IO::Buffer whose binding `nm` (argc arguments) the call
   reaches -- no method of the program's answering it instead? */
int order_iob_binding(Compiler *c, int id, TyKind t, const char *nm, int argc) {
  if (!ty_is_object(t)) return 0;
  int cid = ty_object_class(t);
  if (cid < 0 || cid >= c->nclasses || !c->classes[cid].is_native_class || !c->classes[cid].c_struct ||
      !sp_streq(c->classes[cid].c_struct, "sp_IOBuffer"))
    return 0;
  return comp_native_method_find(c, cid, nm, argc, 0) >= 0 && call_target(c, id, cid, nm, CT_METHODS, NULL) < 0;
}

/* `buf.get_value(:U8, off)`: checks the receiver, symbol type, and non-boxed
   type; returns 1 with *off_out set to the offset argument node. */
int order_iob_read_base(Compiler *c, int id, int *off_out) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  int ac; const int *av = nt_call_args(nt, id, &ac);
  if (!nm || !sp_streq(nm, "get_value") || recv < 0 || ac != 2 || nt_ref(nt, id, "block") >= 0 ||
      nt_kind(nt, av[0]) != NK_SymbolNode || !order_iob_binding(c, id, repr_of(c, recv).as_ty, nm, 2))
    return 0;
  int it = comp_iob_sym_type(nt_str(nt, av[0], "value"));
  if (it < 0 || comp_iob_ty_reads_boxed(it)) return 0;
  if (off_out) *off_out = av[1];
  return 1;
}

static int order_iob_read_int(Compiler *c, int id) {
  int off = -1;
  return order_iob_read_base(c, id, &off) && repr_of(c, off).as_ty == TY_INT;
}

int builtin_pure_read_shape(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0 || nt_kind(nt, id) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (!nm || recv < 0 || nt_ref(nt, id, "block") >= 0) return 0;
  int ac; const int *av = nt_call_args(nt, id, &ac);
  for (int i = 0; i < ac; i++)
    if (!nt_type(nt, av[i]) || nt_is_nonpos_arg_kind(nt_kind(nt, av[i]))) return 0;
  TyKind rt = repr_of(c, recv).as_ty;
  if (sp_streq(nm, "getbyte") && ac == 1 && rt == TY_STRING && repr_of(c, av[0]).as_ty == TY_INT) return 1;
  if (sp_streq(nm, "bytesize") && ac == 0 && rt == TY_STRING) return 1;
  if (order_iob_read_int(c, id)) return 1;
  if (ac == 0 && ty_is_int_or_float(rt)) {
    static const char *const PURE[] = { "to_i", "to_f", "abs", "floor", "ceil", "round", "truncate",
      "nan?", "zero?", "even?", "odd?", "-@", "infinite?", "finite?", "positive?", "negative?", NULL };
    for (int i = 0; PURE[i]; i++) if (sp_streq(nm, PURE[i])) return 1;
  }
  if (nt_kind(nt, recv) == NK_ConstantReadNode && nt_str(nt, recv, "name") &&
      sp_streq(nt_str(nt, recv, "name"), "Math") && (ac == 1 || ac == 2)) {
    static const char *const MATH[] = { "sqrt", "cbrt", "exp", "log", "log2", "log10", "sin", "cos",
      "tan", "atan", "atan2", "hypot", NULL };
    for (int i = 0; MATH[i]; i++) if (sp_streq(nm, MATH[i])) return 1;
  }
  return 0;
}

int builtin_read_runs_no_code(Compiler *c, int id) {
  if (!builtin_pure_read_shape(c, id)) return 0;
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  /* (nil's NoMethodError for the name can reach a NilClass reopen or a
     method_missing of the program's) */
  if (nt_safe_nav(nt, id) || node_may_be_nil(c, recv)) return 0;
  int ac; const int *av = nt_call_args(nt, id, &ac);
  for (int i = 0; i < ac; i++) {
    if (nt_kind(nt, av[i]) == NK_SymbolNode) continue;   /* (get_value's type) */
    TyKind at = repr_as_ty(c, av[i]);
    if ((at != TY_INT && at != TY_FLOAT) || node_may_be_nil(c, av[i])) return 0;
  }
  if (cplan_user(c, id).mi >= 0) return 0;
  /* Math's module function: Math's singleton answers it ahead of anything
     an `extend` adds (a constant holding an Integer walks its class below) */
  const char *rn = nt_kind(nt, recv) == NK_ConstantReadNode ? nt_str(nt, recv, "name") : NULL;
  if (rn && sp_streq(rn, "Math")) return !cplan_builtin_overridden(c, "Math", nm);
  if (order_iob_read_int(c, id)) return 1;
  /* No def of the name in the receiver's class or an ancestor, nor in a
     module put ahead of one (cplan_builtin_overridden), and one of them
     owns it: a name the class lacks (Integer#nan?, Float#even?) raises
     NoMethodError, which a method_missing of the program's can answer. */
  const char *cls = builtin_class_of_type(repr_as_ty(c, recv)), *a;
  int owned = 0;
  for (int i = 0; cls && (a = builtin_ancestor_at(cls, i)); i++) {
    if (cplan_builtin_overridden(c, a, nm)) return 0;
    owned |= builtin_owns_instance_method(a, nm);
  }
  return owned;
}

/* See order_plan.h. An index read of a boxed value runs Ruby code only
   through a `[]` of the program's, a Hash's default block, or the index's
   own methods (to_int, hash, eql?); with none of them it is a lookup (a
   poly Array of Arrays). A builtin read the call reaches (`x.abs`,
   `s.getbyte(i)`, `buf.get_value(:U8, i)`: builtin_read_runs_no_code) runs
   none either. */
int order_call_runs_no_code(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (scalar_op_runs_no_code(c, id) || order_typed_index(c, id) || order_typed_len(c, id) ||
      builtin_read_runs_no_code(c, id))
    return 1;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  int a = nt_ref(nt, id, "arguments"); int ac = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
  if (nm && is_aref_name(nm) && recv >= 0 && ac == 1 && nt_ref(nt, id, "block") < 0 &&
      repr_of(c, recv).kind == RK_BOXED && ty_runs_no_code(repr_as_ty(c, av[0])) &&
      !any_class_defines(c, "[]") && !prog_has_hash_default_block(c))
    return 1;
  MtabMark mt_was = mtab_push_in(c, id);   /* (the readers the call's name reads are the call's) */
  int field = call_is_field_read(c, id) || call_is_poly_field_read(c, id);
  mtab_pop(c, mt_was);
  return field;
}

/* ---- the record ---- */

/* What the subtree of a code operand may do (order_sum): assign state
   (subtree_may_reassign_state), make an implicit call that may run a
   method of the program's, or write a local. */
enum { OS_KNOWN = 1, OS_REASSIGN = 2, OS_IMPL = 4, OS_LOCAL = 8 };
/* The nearest code operand to the right of the read being decided that
   may change it, by what the read is (facts_rebinder); NONE for none. */
typedef struct { int any, state, ivar; } OrderNext;
enum { ORDER_NONE = INT_MAX };
/* The writes of the program's variables by where they are in the tree:
   each a pre-order place and a names index, sorted by place (bypos) and by
   name then place (byname), with the places that may write any (wild). */
typedef struct { int pos, k; } OrderWrite;
typedef struct {
  OrderWrite *bypos, *byname;
  int n, cap;
  int *wild, nwild, capwild;
} OrderWrites;

typedef struct OrderFacts {
  OpOrder *row;
  int nrow, caprow;
  OpSlot *slot;
  int nslot, capslot;
  int n;                  /* the node count the columns cover */
  int *row_of;            /* [n] the owner's row; -1 visited, nothing bound; -2 not visited */
  int *slot_at;           /* [n] the operand's slot, -1; in the last list of those that share it */
  unsigned char *code;    /* [n] the walk's memo: 1 runs no code, 2 runs code */
  unsigned char *drop;    /* [n] order_may_drop_state's answer: the OS_REASSIGN and OS_IMPL bits of order_sum, kept past the phase */
  /* --dump-order=all: the lists with no row, and why (1 every operand a
     pure read, 2 one code operand last beside immutable values) */
  int *none;
  unsigned char *none_why;
  int nnone, capnone;
  /* while the rows are built: */
  int *par;               /* [n] a node's parent in the tree, -1 a root, -2 out of it */
  unsigned char *inblk;   /* [n] order_in_block's answer, set with par */
  /* [n] order_sum's memo: a list's code operand is often the list below it
     (a chain of calls), so each node is walked once, not once per list
     above it */
  unsigned char *sum;
  /* [n] the tree in pre-order (order_tree_number): a node's place, its
     subtree's size and the node at each place, so a subtree is the range
     [pre, pre + size); -1 out of the tree */
  int *pre, *size, *ord, nord;
  /* the nodes a second parent holds besides its own (a desugar's reuse):
     that parent and the node, pairs */
  int *reuse, nreuse, capreuse;
  OrderWrites lw;         /* every local's write in the tree */
  /* [n] a def's instance-variable writes (order_def_writes): its index
     into iws plus 1, 0 until a list in the def asks */
  int *iwof;
  OrderWrites *iws;
  int niws, capiws;
  ANameHash names;        /* the variables the lists name, interned */
  int *next;              /* [names] the nearest code operand that may write it, ORDER_NONE */
  int capnext;
  int *touched, ntouched, captouched;   /* the next[] entries the list set */
  int *ivk, nivk, capivk; /* the instance variables the list reads in its def (names index) */
  int *lck, nlck, caplck; /* the locals the list reads (names index) */
  unsigned char *listed;  /* [names] in ivk or lck, while the list is decided */
  int ldef;               /* the def whose instance variables the list reads */
} OrderFacts;

int g_dump_order = 0;

static void order_writes_free(OrderWrites *w) {
  free(w->bypos); free(w->byname); free(w->wild);
  memset(w, 0, sizeof *w);
}
static void order_writes_add(OrderWrites *w, int pos, int k) {
  SP_VEC_ENSURE(w->bypos, w->cap, w->n + 1, 16);
  w->bypos[w->n].pos = pos;
  w->bypos[w->n++].k = k;
}
static void order_writes_wild(OrderWrites *w, int pos) {
  SP_VEC_ENSURE(w->wild, w->capwild, w->nwild + 1, 16);
  w->wild[w->nwild++] = pos;
}
static int order_cmp_int(int a, int b) { return (a > b) - (a < b); }
static int order_write_by_pos(const void *a, const void *b) {
  const OrderWrite *x = a, *y = b;
  return x->pos != y->pos ? order_cmp_int(x->pos, y->pos) : order_cmp_int(x->k, y->k);
}
static int order_write_by_name(const void *a, const void *b) {
  const OrderWrite *x = a, *y = b;
  return x->k != y->k ? order_cmp_int(x->k, y->k) : order_cmp_int(x->pos, y->pos);
}
static int order_place_cmp(const void *a, const void *b) {
  return order_cmp_int(*(const int *)a, *(const int *)b);
}
/* Sorts the writes once they are all in, in both orders. */
static void order_writes_seal(OrderWrites *w) {
  if (w->n) qsort(w->bypos, (size_t)w->n, sizeof *w->bypos, order_write_by_pos);
  w->byname = sp_xmalloc(sizeof *w->byname * (size_t)(w->n + 1));
  if (w->n) {
    memcpy(w->byname, w->bypos, sizeof *w->byname * (size_t)w->n);
    qsort(w->byname, (size_t)w->n, sizeof *w->byname, order_write_by_name);
  }
  if (w->nwild) qsort(w->wild, (size_t)w->nwild, sizeof *w->wild, order_place_cmp);
}
/* The first of v[0..n) not before place `pos`, by place (k < 0, bypos) or
   by name k then place (byname). */
static int order_write_lb(const OrderWrite *v, int n, int k, int pos) {
  int lo = 0, hi = n;
  while (lo < hi) {
    int m = lo + (hi - lo) / 2;
    if (k < 0 ? v[m].pos < pos : v[m].k < k || (v[m].k == k && v[m].pos < pos)) lo = m + 1;
    else hi = m;
  }
  return lo;
}
static OrderFacts *order_facts_new(int n) {
  OrderFacts *f = sp_xcalloc(1, sizeof *f);
  f->n = n;
  f->row_of = sp_xmalloc(sizeof *f->row_of * (size_t)(n + 1));
  f->slot_at = sp_xmalloc(sizeof *f->slot_at * (size_t)(n + 1));
  f->code = sp_xcalloc((size_t)n + 1, 1);
  f->drop = sp_xcalloc((size_t)n + 1, 1);
  for (int i = 0; i < n; i++) { f->row_of[i] = -2; f->slot_at[i] = -1; }
  return f;
}
/* the scratch the rows are built with */
static void order_facts_scratch_free(OrderFacts *f) {
  free(f->par); free(f->inblk); free(f->sum); free(f->next); free(f->touched); free(f->ivk);
  free(f->lck); free(f->listed);
  f->inblk = NULL;
  free(f->pre); free(f->size); free(f->ord); free(f->reuse); free(f->iwof);
  f->pre = f->size = f->ord = f->reuse = f->iwof = NULL;
  f->nreuse = f->capreuse = 0;
  order_writes_free(&f->lw);
  for (int i = 0; i < f->niws; i++) order_writes_free(&f->iws[i]);
  free(f->iws);
  f->iws = NULL;
  f->niws = f->capiws = 0;
  anh_free(&f->names);
  memset(&f->names, 0, sizeof f->names);
  f->par = f->next = f->touched = f->ivk = f->lck = NULL;
  f->sum = f->listed = NULL;
  f->capnext = f->captouched = f->capivk = f->caplck = 0;
}
static void order_facts_del(OrderFacts *f) {
  if (!f) return;
  free(f->row); free(f->slot); free(f->row_of); free(f->slot_at); free(f->code); free(f->drop);
  free(f->none); free(f->none_why);
  order_facts_scratch_free(f);
  free(f);
}
void order_facts_free(Compiler *c) {
  order_facts_del(c->order);
  c->order = NULL;
}

static int facts_runs_code(Compiler *c, OrderFacts *f, int node) {
  OrderWalk w = { .memo = f->code, .memo_n = f->n, .code = 1 };
  return !order_pure_walk(c, node, &w);
}
/* See order_plan.h. */
int order_runs_code(Compiler *c, int node) {
  if (c->order && node >= 0 && node < c->order->n) return facts_runs_code(c, c->order, node);
  OrderWalk w = { .code = 1 };
  return !order_pure_walk(c, node, &w);
}

/* The program's tree, top-down from the file roots and from each scope's
   def and body (a proc-form clone is a scope's body and no root's child),
   each node once, into f->par: a node's parent in the tree, -1 for a root,
   -2 for a node out of it, and into f->inblk, order_in_block's answer. A
   desugar leaves the nodes it replaced in the table, out of the tree; a
   node it reused is in it under the node that holds it now. */
static void order_tree_mark(const Compiler *c, OrderFacts *f) {
  const NodeTable *nt = c->nt;
  int n = f->n, sp = 0;
  int *stack = sp_xmalloc(sizeof *stack * (size_t)(n + 1));
  f->par = sp_xmalloc(sizeof *f->par * (size_t)(n + 1));
  f->inblk = sp_xcalloc((size_t)n + 1, 1);
  for (int i = 0; i < n; i++) f->par[i] = -2;
  int nroots = nt_nroots(nt);
  for (int r = 0; r < nroots + 2 * c->nscopes; r++) {
    int x = r < nroots ? nt_root(nt, r)
          : (r - nroots) % 2 ? c->scopes[(r - nroots) / 2].body : c->scopes[(r - nroots) / 2].def_node;
    if (x < 0 || x >= n || f->par[x] != -2) continue;
    f->par[x] = -1;
    stack[sp++] = x;
    while (sp > 0) {
      int p = stack[--sp];
      NodeKind pk = nt_kind(nt, p);
      unsigned char blk = nt_is_block_kind(pk) ? 1 : pk == NK_DefNode ? 0 : f->inblk[p];
      int ch;
      for (NtChildIter ci = nt_children(nt, p); nt_child_next(nt, &ci, &ch); )
        if (ch < n && f->par[ch] == -2) { f->par[ch] = p; f->inblk[ch] = blk; stack[sp++] = ch; }
    }
  }
  free(stack);
}
/* A child `ch` of tree node p: pushed when the tree has it under p, else
   (another parent holds it) noted in f->reuse. */
static void order_tree_child(OrderFacts *f, int p, int ch, int *stack, int *sp) {
  if (ch < 0 || ch >= f->n || f->par[ch] == -2) return;
  if (f->par[ch] == p) {
    if (f->pre[ch] == -1) { f->pre[ch] = -3; stack[(*sp)++] = ch; }
    return;
  }
  SP_VEC_ENSURE(f->reuse, f->capreuse, f->nreuse + 2, 16);
  f->reuse[f->nreuse++] = p;
  f->reuse[f->nreuse++] = ch;
}
/* Numbers the tree (f->par) in pre-order, into f->pre, f->size and f->ord:
   a subtree is a range of places, so whether an operand's subtree writes a
   variable is a search among the writes' places. A node another parent
   also holds (f->reuse) is numbered under its own. */
static void order_tree_number(const Compiler *c, OrderFacts *f) {
  const NodeTable *nt = c->nt;
  int n = f->n, sp = 0;
  int *stack = sp_xmalloc(sizeof *stack * (size_t)(n + 1));
  f->pre = sp_xmalloc(sizeof *f->pre * (size_t)(n + 1));
  f->size = sp_xmalloc(sizeof *f->size * (size_t)(n + 1));
  f->ord = sp_xmalloc(sizeof *f->ord * (size_t)(n + 1));
  for (int i = 0; i < n; i++) { f->pre[i] = -1; f->size[i] = 1; }
  f->nord = 0;
  for (int r = 0; r < n; r++) {
    if (f->par[r] != -1) continue;
    stack[sp++] = r;
    while (sp > 0) {
      int p = stack[--sp];
      f->pre[p] = f->nord;
      f->ord[f->nord++] = p;
      { int _ch; for (NtChildIter _ci = nt_children(nt, p); nt_child_next(nt, &_ci, &_ch); ) order_tree_child(f, p, _ch, stack, &sp); }
    }
  }
  for (int i = f->nord - 1; i >= 0; i--)
    if (f->par[f->ord[i]] >= 0) f->size[f->par[f->ord[i]]] += f->size[f->ord[i]];
  free(stack);
}

/* Is `x` inside a block or lambda of its def (the tree), where self may be
   another object (instance_exec, define_method)? Its nearest block,
   lambda or def above it decides; order_tree_mark sets it for each node. */
static int order_in_block(const OrderFacts *f, int x) {
  return x >= 0 && x < f->n && f->inblk[x];
}
/* The index of variable name `nm` among the interned names, with its
   next[] and listed[] entries. */
static int order_name(OrderFacts *f, const char *nm) {
  int k = anh_find(&f->names, nm);
  if (k >= 0) return k;
  anh_add(&f->names, nm);
  k = f->names.n - 1;
  int cap = f->capnext;
  SP_VEC_ENSURE(f->next, f->capnext, k + 1, 16);
  if (f->capnext != cap) {
    f->listed = sp_xrealloc(f->listed, (size_t)f->capnext);
  }
  f->next[k] = ORDER_NONE;
  f->listed[k] = 0;
  return k;
}
/* Adds names index k to a list's names (ivk or lck), once. */
static void order_list_name(OrderFacts *f, int **v, int *nv, int *cap, int k) {
  if (f->listed[k]) return;
  f->listed[k] = 1;
  SP_VEC_ENSURE(*v, *cap, *nv + 1, 16);
  (*v)[(*nv)++] = k;
}
static void order_next_set(OrderFacts *f, int k, int j) {
  if (f->next[k] == ORDER_NONE) {
    SP_VEC_ENSURE(f->touched, f->captouched, f->ntouched + 1, 16);
    f->touched[f->ntouched++] = k;
  }
  f->next[k] = j;
}
/* The OS_ bits of the subtree at `id`, from each node's own answers
   (node_may_reassign_state; an implicit call that may
   run a method of the program's, ic_node_may_call_program, which a call
   that runs no code itself, order_call_runs_no_code, does not make; a
   local's write), each node once (f->sum). */
static unsigned order_sum(Compiler *c, OrderFacts *f, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0) return 0;
  int m = id < f->n;
  if (m && f->sum[id]) return f->sum[id];
  NodeKind k = nt_kind(nt, id);
  int own[3] = {
    node_may_reassign_state(c, id),
    !(k == NK_CallNode && order_call_runs_no_code(c, id)) && ic_node_may_call_program(c, id) ? 1 : -1,
    comp_is_local_write(k) ? 1 : -1,
  };
  unsigned r = OS_KNOWN, ask = 0;
  for (int b = 0; b < 3; b++) {
    if (own[b] > 0) r |= OS_REASSIGN << b;
    else if (own[b] < 0) ask |= OS_REASSIGN << b;
  }
  if (ask) {
    int ch;
    for (NtChildIter ci = nt_children(nt, id); nt_child_next(nt, &ci, &ch); )
      r |= order_sum(c, f, ch) & ask;
  }
  if (m) f->sum[id] = (unsigned char)r;
  return r;
}
/* See order_plan.h. */
int order_may_drop_state(Compiler *c, int node) {
  if (node < 0) return 0;
  return !c->order || node >= c->order->n || c->order->drop[node] != 0;
}

/* A local's write at `x`, at place pos of the local index. */
static void order_local_write_at(Compiler *c, OrderFacts *f, int x, int pos) {
  const char *wn = comp_is_local_write(nt_kind(c->nt, x)) ? nt_str(c->nt, x, "name") : NULL;
  if (wn) order_writes_add(&f->lw, pos, order_name(f, wn));
}
/* ...each one in the subtree at `id`, by the table's own edges, at one
   place: a reused node's, at its further parent's place. */
static void order_local_walk(Compiler *c, OrderFacts *f, int id, int pos) {
  const NodeTable *nt = c->nt;
  if (id < 0 || !(order_sum(c, f, id) & OS_LOCAL)) return;
  order_local_write_at(c, f, id, pos);
  { int _ch; for (NtChildIter _ci = nt_children(nt, id); nt_child_next(nt, &_ci, &_ch); ) order_local_walk(c, f, _ch, pos); }
}
/* The local index: every local's write in the tree at its place, and a
   reused node's at each further parent's, so a range holds the writes the
   subtree runs whichever parent the tree gave a node. */
static void order_local_writes(Compiler *c, OrderFacts *f) {
  for (int i = 0; i < f->nord; i++) order_local_write_at(c, f, f->ord[i], i);
  for (int r = 0; r < f->nreuse; r += 2) order_local_walk(c, f, f->reuse[r + 1], f->pre[f->reuse[r]]);
  order_writes_seal(&f->lw);
}
typedef struct { OrderFacts *f; OrderWrites *w; int pos; } OrderIvarAt;
static int order_ivar_note(void *ctx, const char *iv) {
  OrderIvarAt *at = ctx;
  order_writes_add(at->w, at->pos, order_name(at->f, iv));
  return 0;
}
/* The instance-variable index of def `def`, built when a list in it first
   asks: each node's own answer for class cls (node_ivar_writes), the names
   it writes at its place and a place that may write any wild, every node
   (an operand below a wild place asks its own range); a reused node's
   subtree is asked whole at each further parent in the def
   (subtree_ivar_writes). */
static const OrderWrites *order_def_writes(Compiler *c, OrderFacts *f, int def, int cls) {
  if (f->iwof[def]) return &f->iws[f->iwof[def] - 1];
  SP_VEC_ENSURE(f->iws, f->capiws, f->niws + 1, 16);
  OrderWrites *w = &f->iws[f->niws];
  memset(w, 0, sizeof *w);
  f->iwof[def] = ++f->niws;
  int a = f->pre[def], b = a + f->size[def];
  OrderIvarAt at = { f, w, 0 };
  for (int i = a; i < b; i++) {
    at.pos = i;
    if (node_ivar_writes(c, f->ord[i], cls, 0, order_ivar_note, &at) > 0) order_writes_wild(w, i);
  }
  for (int r = 0; r < f->nreuse; r += 2) {
    at.pos = f->pre[f->reuse[r]];
    if (at.pos >= a && at.pos < b && subtree_ivar_writes(c, f->reuse[r + 1], cls, 0, order_ivar_note, &at))
      order_writes_wild(w, at.pos);
  }
  order_writes_seal(w);
  return w;
}
/* Code operand j at node x: next[k] = j for each name k of the list's
   (names) that x's subtree writes, by whichever is fewer, the writes in
   its range, each looked up among the list's names (listed), or the
   list's names, each searched for in the range. Each operand costs the
   smaller count and a search, so no list costs its width times its writes. */
static void order_next_writes(OrderFacts *f, const OrderWrites *w, int x, const int *names, int nn, int j) {
  int a = f->pre[x], b = a + f->size[x];
  int lo = order_write_lb(w->bypos, w->n, -1, a), hi = order_write_lb(w->bypos, w->n, -1, b);
  if (hi - lo <= nn) {
    for (int i = lo; i < hi; i++)
      if (f->listed[w->bypos[i].k]) order_next_set(f, w->bypos[i].k, j);
    return;
  }
  for (int i = 0; i < nn; i++) {
    int p = order_write_lb(w->byname, w->n, names[i], a);
    if (p < w->n && w->byname[p].k == names[i] && w->byname[p].pos < b) order_next_set(f, names[i], j);
  }
}
/* Is a place in x's range one that may write any? */
static int order_writes_any(const OrderFacts *f, const OrderWrites *w, int x) {
  int a = f->pre[x], lo = 0, hi = w->nwild;
  while (lo < hi) {
    int m = lo + (hi - lo) / 2;
    if (w->wild[m] < a) lo = m + 1;
    else hi = m;
  }
  return lo < w->nwild && w->wild[lo] < a + f->size[x];
}
/* An instance variable read in a def of its class, outside a block, is
   changed only by a method of self's that may write it
   (subtree_may_write_ivar); its scope's class, or -1 for any other. */
static int order_ivar_class(Compiler *c, const OrderFacts *f, int x) {
  Scope *xs = comp_scope_of(c, x);
  if (!xs || xs->def_node < 0 || xs->is_cmethod || xs->class_id < 0 || order_in_block(f, x)) return -1;
  return xs->class_id;
}
/* Code operand j of list l is now the nearest to the right: what it may
   change. */
static void facts_next_at(Compiler *c, OrderFacts *f, const OpList *l, int j, int cls, OrderNext *nx) {
  int x = l->node[j];
  unsigned s = order_sum(c, f, x);
  nx->any = j;
  if (s & (OS_REASSIGN | OS_IMPL)) nx->state = j;
  /* each local the list reads that it writes */
  if (s & OS_LOCAL) order_next_writes(f, &f->lw, x, f->lck, f->nlck, j);
  /* each instance variable the list reads in its def that it may assign:
     every one for an implicit call or a place that may write any */
  if (!f->nivk || !(s & (OS_IMPL | OS_REASSIGN))) return;
  const OrderWrites *w = s & OS_IMPL ? NULL : order_def_writes(c, f, f->ldef, cls);
  int a = f->pre[f->ldef], in = f->pre[x] >= a && f->pre[x] < a + f->size[f->ldef];
  if (!w || (in && order_writes_any(f, w, x))) nx->ivar = j;
  else if (in) order_next_writes(f, w, x, f->ivk, f->nivk, j);
  else   /* the tree put x outside its list's def: ask its own subtree */
    for (int k = 0; k < f->nivk; k++)
      if (subtree_may_write_ivar(c, x, f->names.key[f->ivk[k]], cls, 0)) order_next_set(f, f->ivk[k], j);
}
static int order_min(int a, int b) { return a < b ? a : b; }
/* The nearest code operand to the right that may change what read `x`
   reads (nx and next[], as facts_next_at left them), or -1. A local: one
   that writes it, or any, when a proc assigns its cell. An instance
   variable: in a def of its class, outside a block, one that may assign
   it (a method of self's that writes it); anywhere else one that may
   assign state (node_may_reassign_state: a write or a target of one,
   `rescue => @@x`, or a call that may run code). A global or a class
   variable: the same. A literal (a frozen String or a Regexp one too), a
   block or a lambda literal: none. Anything else read (a constant, an
   element, a field, arithmetic over reads, an Array, Hash or Range
   literal): any code. An implicit call that may run a method of the
   program's counts as all of these but a local's write. The emission form
   (rebound_walk) asks the same of the variables, with the view's bindings
   and its self, and asks an effect (subtree_has_side_effect) of a
   global's or a class variable's too, but for a proc's cell only of a
   call that may run a proc (subtree_may_run_proc), which misses an
   interpolation's implicit to_s. */
static int facts_rebinder(Compiler *c, OrderFacts *f, int x, int cls, const OrderNext *nx) {
  const NodeTable *nt = c->nt;
  int r = ORDER_NONE;
  if (repr_frozen_literal_alone(c, x)) return -1;
  switch (nt_kind(nt, x)) {
    case NK_LocalVariableReadNode: {
      const char *nm = nt_str(nt, x, "name");
      if (!nm) return -1;
      int k = order_name(f, nm);
      r = f->next[k];
      Scope *xs = comp_scope_of(c, x);
      LocalVar *lv = xs ? scope_local(xs, nm) : NULL;
      /* (any code may call the proc: an implicit to_s or to_str too) */
      if (lv && lv->is_cell && lv->proc_rebinds) r = order_min(r, nx->any);
      break;
    }
    case NK_InstanceVariableReadNode: {
      const char *iv = nt_str(nt, x, "name");
      int k = iv && cls >= 0 && order_ivar_class(c, f, x) == cls ? order_name(f, iv) : -1;
      r = k >= 0 ? order_min(f->next[k], nx->ivar) : nx->state;
      break;
    }
    case NK_GlobalVariableReadNode: case NK_ClassVariableReadNode:
      r = nx->state;
      break;
    case NK_IntegerNode: case NK_FloatNode: case NK_NilNode: case NK_TrueNode:
    case NK_FalseNode: case NK_SymbolNode: case NK_SelfNode: case NK_BlockNode: case NK_LambdaNode:
    case NK_RegularExpressionNode:
      return -1;
    default:
      r = nx->any;
      break;
  }
  return r == ORDER_NONE ? -1 : r;
}
/* Is operand `x`, which runs no code, a value no code to its right can
   change (facts_rebinder): a literal (a frozen String or a Regexp one
   too), or a variable's read of a scalar (rule 1)? An element or a field
   read is not: a later call may store into its container. */
static int order_immutable(Compiler *c, OrderFacts *f, int x, int cls, const OrderNext *nx) {
  if (repr_frozen_literal_alone(c, x)) return 1;
  switch (nt_kind(c->nt, x)) {
    case NK_IntegerNode: case NK_FloatNode: case NK_NilNode: case NK_TrueNode:
    case NK_FalseNode: case NK_SymbolNode: case NK_SelfNode: case NK_RegularExpressionNode:
      return 1;
    case NK_LocalVariableReadNode: case NK_InstanceVariableReadNode:
    case NK_GlobalVariableReadNode: case NK_ClassVariableReadNode: {
      TyKind t = repr_as_ty(c, x);
      return (t == TY_INT || t == TY_FLOAT || t == TY_BOOL || t == TY_SYMBOL || t == TY_NIL) &&
             facts_rebinder(c, f, x, cls, nx) < 0;
    }
    default:
      return 0;
  }
}
static void facts_none(OrderFacts *f, int owner, int why) {
  f->row_of[owner] = -1;
  if (g_dump_order < 2) return;
  if (f->nnone == f->capnone) {
    f->capnone = f->capnone ? f->capnone * 2 : 64;
    f->none = sp_xrealloc(f->none, sizeof *f->none * (size_t)f->capnone);
    f->none_why = sp_xrealloc(f->none_why, (size_t)f->capnone);
  }
  f->none[f->nnone] = owner;
  f->none_why[f->nnone++] = (unsigned char)why;
}
/* The rule (order-plan DESIGN 3.1) over the operands o0..on-1 of one list:
   - code(i): oi runs code (order_runs_code); L is the last such. None: no
     row (rule 0).
   - Rule 1: when every operand before oL runs no code and is immutable
     (order_immutable), and oL may change no read after it
     (facts_rebinder), oL stays inline too: no row.
   - Otherwise every code operand is AHEAD, in its place; a read before L is
     HOLD when an AHEAD operand after it may change what it reads (`by`
     names the nearest), else INLINE, read at the call.
   - OPF_ACROSS: an AHEAD operand runs after it, i.e. it comes before L.
   - The guard point: after the receiver for `&.`, else at the call. EFFECT
     and steps come from rows the record does not read yet.
   One pass from the right, which keeps the nearest code operand that may
   change each kind of read: linear in the list, with each operand's
   subtree walked once for the program (order_sum) and each variable's
   write found by its place in the tree (order_next_writes). */
static void facts_decide(Compiler *c, OrderFacts *f, int owner, const OpList *l) {
  int n = l->n, last = -1, cls = -1;
  for (int i = 0; i < n; i++)
    if (facts_runs_code(c, f, l->node[i])) last = i;
  if (last < 0) { facts_none(f, owner, 1); return; }
  /* the locals the list reads, and the instance variables read in their
     class's def: next[] per name, each name once per list */
  f->nivk = f->nlck = 0;
  for (int i = 0; i < n; i++) {
    int x = l->node[i];
    NodeKind xk = nt_kind(c->nt, x);
    if (xk == NK_LocalVariableReadNode) {
      order_list_name(f, &f->lck, &f->nlck, &f->caplck, order_name(f, nt_str(c->nt, x, "name")));
      continue;
    }
    const char *iv = xk == NK_InstanceVariableReadNode ? nt_str(c->nt, x, "name") : NULL;
    int xc = iv ? order_ivar_class(c, f, x) : -1;
    if (xc < 0 || (cls >= 0 && xc != cls)) continue;
    if (cls < 0) f->ldef = comp_scope_of(c, x)->def_node;
    cls = xc;
    order_list_name(f, &f->ivk, &f->nivk, &f->capivk, order_name(f, iv));
  }
  OrderNext nx = { ORDER_NONE, ORDER_NONE, ORDER_NONE };
  facts_next_at(c, f, l, last, cls, &nx);
  int tail = 1;
  for (int i = 0; i < last && tail; i++)
    if (facts_runs_code(c, f, l->node[i]) || !order_immutable(c, f, l->node[i], cls, &nx)) tail = 0;
  /* ...and nothing read after oL is something oL may change: `m[2] = @s`
     with m appending to @s reads @s after m ran */
  for (int i = last + 1; i < n && tail; i++)
    if (facts_rebinder(c, f, l->node[i], cls, &nx) >= 0) tail = 0;
  if (tail) facts_none(f, owner, 2);
  else {
    SP_VEC_ENSURE(f->row, f->caprow, f->nrow + 1, 16);
    SP_VEC_ENSURE(f->slot, f->capslot, f->nslot + n, 16);
    OpOrder *r = &f->row[f->nrow];
    r->owner = owner; r->kind = l->kind; r->guard = l->guard; r->steps = 0;
    r->first = f->nslot; r->n = n;
    for (int i = n - 1; i >= 0; i--) {
      OpSlot *s = &f->slot[f->nslot + i];
      int x = l->node[i];
      s->node = x; s->by = -1; s->flags = i < last ? OPF_ACROSS : 0;
      if (facts_runs_code(c, f, x)) {
        s->at = OPA_AHEAD; s->flags |= OPF_CODE;
        if (i != last) facts_next_at(c, f, l, i, cls, &nx);
      }
      else {
        s->at = OPA_INLINE;
        if (i < last && (s->by = facts_rebinder(c, f, x, cls, &nx)) >= 0) s->at = OPA_HOLD;
      }
      if (x >= 0 && x < f->n) f->slot_at[x] = f->nslot + i;
    }
    if (owner < f->n) f->row_of[owner] = f->nrow;
    f->nslot += n;
    f->nrow++;
  }
  for (int k = 0; k < f->ntouched; k++) f->next[f->touched[k]] = ORDER_NONE;
  f->ntouched = 0;
  for (int i = 0; i < f->nivk; i++) f->listed[f->ivk[i]] = 0;
  for (int i = 0; i < f->nlck; i++) f->listed[f->lck[i]] = 0;
}
static OrderFacts *order_facts_make(Compiler *c) {
  const NodeTable *nt = c->nt;
  OrderFacts *f = order_facts_new(nt->count);
  order_tree_mark(c, f);
  f->sum = sp_xcalloc((size_t)f->n + 1, 1);
  f->iwof = sp_xcalloc((size_t)f->n + 1, sizeof *f->iwof);
  order_tree_number(c, f);
  order_local_writes(c, f);
  OpList l; memset(&l, 0, sizeof l);
  for (int id = 0; id < nt->count; id++) {
    if (f->par[id] == -2 || !oplist_of(c, id, &l)) continue;
    facts_decide(c, f, id, &l);
  }
  oplist_free(&l);
  for (int id = 0; id < f->n; id++) f->drop[id] = (unsigned char)(order_sum(c, f, id) & (OS_REASSIGN | OS_IMPL));
  order_facts_scratch_free(f);
  return f;
}
/* See order_plan.h. */
void order_facts_build(Compiler *c) {
  order_facts_free(c);
  c->order = order_facts_make(c);
}

/* ---- lookups ---- */

/* See order_plan.h. */
const OpOrder *op_order_of(const Compiler *c, int owner) {
  const OrderFacts *f = c->order;
  if (!f || owner < 0 || owner >= f->n || f->row_of[owner] < 0) return NULL;
  return &f->row[f->row_of[owner]];
}
int op_order_visited(const Compiler *c, int owner) {
  const OrderFacts *f = c->order;
  return f && owner >= 0 && owner < f->n && f->row_of[owner] != -2;
}
const OpSlot *op_slot_of(const Compiler *c, int owner, int node) {
  const OpOrder *r = op_order_of(c, owner);
  const OrderFacts *f = c->order;
  if (!r || node < 0 || node >= f->n) return NULL;
  int s = f->slot_at[node];
  if (s < 0) return NULL;
  if (s >= r->first && s < r->first + r->n) return &f->slot[s];
  /* (an operand several lists share, a send's by a run-time name and its arms': slot_at has the last one's) */
  for (int i = 0; i < r->n; i++) if (f->slot[r->first + i].node == node) return &f->slot[r->first + i];
  return NULL;
}

/* ---- --dump-order ---- */

static const char *order_at_name(int at) {
  switch (at) {
    case OPA_INLINE: return "INLINE";
    case OPA_AHEAD: return "AHEAD";
    case OPA_HOLD: return "HOLD";
    default: return "EFFECT";
  }
}
static const char *order_kind_name(int k) {
  switch (k) {
    case OPL_CALL: return "call";
    case OPL_SUPER: return "super";
    case OPL_YIELD: return "yield";
    case OPL_INTERP: return "interp";
    case OPL_ARRAY: return "array";
    case OPL_INDEX_OP_WRITE: return "index-op-write";
    default: return "hash";
  }
}
/* a short spelling of operand x: a variable's name, a literal, a call's
   receiver and name one level deep, else its node kind */
static void order_operand_text(const Compiler *c, int x, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, x, "name");
  switch (nt_kind(nt, x)) {
    case NK_LocalVariableReadNode: case NK_InstanceVariableReadNode:
    case NK_GlobalVariableReadNode: case NK_ClassVariableReadNode: case NK_ConstantReadNode:
      buf_puts(b, nm ? nm : "?");
      return;
    case NK_IntegerNode:
      buf_printf(b, "%lld", (long long)nt_int(nt, x, "value", 0));
      return;
    case NK_CallNode: {
      int r = nt_ref(nt, x, "receiver");
      if (r >= 0) {
        const char *rn = nt_str(nt, r, "name");
        NodeKind rk = nt_kind(nt, r);
        if (rn && (nt_is_lvar_or_ivar_read_kind(rk) ||
                   rk == NK_GlobalVariableReadNode || rk == NK_ConstantReadNode || rk == NK_CallNode))
          buf_printf(b, "%s.", rn);
        else buf_puts(b, "(..).");
      }
      buf_puts(b, nm ? nm : "?");
      return;
    }
    default: {
      const char *t = nt_type(nt, x);
      size_t n = t ? strlen(t) : 0;
      if (n > 4 && sp_streq(t + n - 4, "Node")) n -= 4;
      buf_printf(b, "%.*s", (int)n, t ? t : "?");
      return;
    }
  }
}
/* the owner's place and name: `f.rb:12 call center` */
static void order_owner_text(const Compiler *c, int owner, int kind, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *fp = nt_file_path(nt, (int)nt_int(nt, owner, "node_file", 0));
  const char *base = fp ? strrchr(fp, '/') : NULL;
  buf_printf(b, "%s:%lld %s", base ? base + 1 : fp ? fp : "?", (long long)nt_int(nt, owner, "node_line", 0),
             order_kind_name(kind));
  const char *nm = kind == OPL_CALL ? nt_str(nt, owner, "name") : NULL;
  if (nm) buf_printf(b, " %s", nm);
}
typedef struct { long long file, line, col; int owner; char *text; } OrderLine;
static int order_line_cmp(const void *pa, const void *pb) {
  const OrderLine *a = pa, *b = pb;
  if (a->file != b->file) return a->file < b->file ? -1 : 1;
  if (a->line != b->line) return a->line < b->line ? -1 : 1;
  if (a->col != b->col) return a->col < b->col ? -1 : 1;
  return a->owner < b->owner ? -1 : a->owner > b->owner;
}
static void order_line_add(const Compiler *c, OrderLine **v, int *n, int *cap, int owner, Buf *b) {
  const NodeTable *nt = c->nt;
  SP_VEC_ENSURE(*v, *cap, *n + 1, 64);
  (*v)[(*n)++] = (OrderLine){ nt_int(nt, owner, "node_file", 0), nt_int(nt, owner, "node_line", 0),
                              nt_int(nt, owner, "node_col", 0), owner, b->p };
  memset(b, 0, sizeof *b);
}
/* See order_plan.h. One line per row, sorted by place:
   `f.rb:12 call center: 0 s HOLD(by 2) across | 1 10 INLINE across | 2 g.call AHEAD code | guard=call steps=0`;
   with =all, a list with no row reads `none (pure)` (every operand a pure
   read) or `none (tail)` (one code operand, last, beside immutable values). */
char *order_dump(Compiler *c) {
  const OrderFacts *f = c->order;
  OrderLine *v = NULL;
  int n = 0, cap = 0;
  Buf b; memset(&b, 0, sizeof b);
  for (int k = 0; f && k < f->nrow; k++) {
    const OpOrder *r = &f->row[k];
    order_owner_text(c, r->owner, r->kind, &b);
    buf_puts(&b, ":");
    for (int i = 0; i < r->n; i++) {
      const OpSlot *s = &f->slot[r->first + i];
      buf_printf(&b, "%s %d ", i ? " |" : "", i);
      order_operand_text(c, s->node, &b);
      buf_printf(&b, " %s", order_at_name(s->at));
      if (s->at == OPA_HOLD) buf_printf(&b, "(by %d)", s->by);
      if (s->flags & OPF_CODE) buf_puts(&b, " code");
      if (s->flags & OPF_ACROSS) buf_puts(&b, " across");
    }
    buf_printf(&b, " | guard=%s steps=%d", r->guard == OPG_AFTER_RECV ? "recv" : "call", r->steps);
    order_line_add(c, &v, &n, &cap, r->owner, &b);
  }
  for (int k = 0; f && k < f->nnone; k++) {
    OpList l; memset(&l, 0, sizeof l);
    oplist_of(c, f->none[k], &l);
    order_owner_text(c, f->none[k], l.kind, &b);
    buf_printf(&b, ": none (%s)", f->none_why[k] == 1 ? "pure" : "tail");
    oplist_free(&l);
    order_line_add(c, &v, &n, &cap, f->none[k], &b);
  }
  qsort(v, (size_t)n, sizeof *v, order_line_cmp);
  Buf out; memset(&out, 0, sizeof out);
  for (int k = 0; k < n; k++) { buf_printf(&out, "%s\n", v[k].text ? v[k].text : ""); free(v[k].text); }
  free(v);
  if (!out.p) buf_puts(&out, "");
  return out.p;
}

/* A value of a kind whose builtin methods run no Ruby code of the
   program's: numbers, Strings, Symbols, their ranges and typed Arrays. A
   Proc, an object, a boxed value or a container of them may call back into
   the program (an element's #==, #to_s, #<=>). */
int ty_runs_no_code(TyKind t) {
  switch (t) {
    case TY_NIL: case TY_INT: case TY_BIGINT: case TY_FLOAT: case TY_STRING:
    case TY_SYMBOL: case TY_BOOL: case TY_RANGE: case TY_FLOAT_RANGE:
    case TY_STR_RANGE: case TY_INT_ARRAY: case TY_FLOAT_ARRAY: case TY_STR_ARRAY:
      return 1;
    default:
      return 0;
  }
}

/* Can evaluating this subtree store a new value into an ivar, a class
   variable or a global? A write to one does, and so can anything that runs
   Ruby code the subtree does not show -- a user method, a yield, a super.
   A call that runs none (order_call_runs_no_code) cannot, recursively;
   every other call counts, conservatively. */
int node_may_reassign_state(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_NONE) return 0;
  if (k == NK_YieldNode || k == NK_SuperNode || k == NK_ForwardingSuperNode) return 1;
  if ((nt_is_var_write_kind(k) && !nt_is_lvar_only_write_kind(k)) ||
      k == NK_InstanceVariableTargetNode || k == NK_ClassVariableTargetNode || k == NK_GlobalVariableTargetNode)
    return 1;
  if (k == NK_CallNode) {
    MtabMark mt_was = mtab_push_in(c, id);   /* (the call's question, asked by a walk of its parent) */
    int runs_code = !order_call_runs_no_code(c, id);
    mtab_pop(c, mt_was);
    if (runs_code) return 1;
  }
  return -1;
}

int subtree_may_reassign_state(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0) return 0;
  int own = node_may_reassign_state(c, id);
  if (own >= 0) return own;
  int nr = nt_num_refs(nt, id);
  for (int i = 0; i < nr; i++)
    if (subtree_may_reassign_state(c, nt_ref_at(nt, id, i))) return 1;
  int na = nt_num_arrs(nt, id);
  for (int i = 0; i < na; i++) {
    int n = 0;
    const int *ids = nt_arr_at(nt, id, i, &n);
    for (int j = 0; j < n; j++)
      if (subtree_may_reassign_state(c, ids[j])) return 1;
  }
  return 0;
}

/* A builtin operator over scalars (`x + i`, `n < 3`) computes a value and
   touches nothing reachable, so no sibling argument can observe when it ran.
   It is a CallNode all the same, and counting it as an effect sequenced
   `cell_get(cells, x + ix, y + iy)` into temps for an ordering nobody can
   see -- 12% on the life benchmark. Gated on both the result and the
   receiver being scalar, so a user class's own `+` and `Array#<<` are
   effects as before. */
int call_is_scalar_op(Compiler *c, int id) {
  const char *nm = nt_str(c->nt, id, "name");
  if (cplan_scalar_op_kind(nm, 1) == CSOP_NONE) return 0;
  if (nt_ref(c->nt, id, "block") >= 0) return 0;
  int recv = nt_ref(c->nt, id, "receiver");
  if (recv < 0) return 0;
  TyKind rt = repr_as_ty(c, recv), vt = repr_as_ty(c, id);
  int scalar_r = (rt == TY_INT || rt == TY_FLOAT || rt == TY_BOOL);
  int scalar_v = (vt == TY_INT || vt == TY_FLOAT || vt == TY_BOOL);
  return scalar_r && scalar_v;
}

/* Can a builtin operator over scalars (call_is_scalar_op) raise? A
   quotient of two Integers and any modulo (a Float one too) raise
   ZeroDivisionError at a divisor that may be zero, which only a nonzero
   literal rules out; an Integer power raises for an exponent too large
   (ArgumentError) and for 0 ** -1; any operator but == and != raises for
   an operand that can be nil. The rest (+, -, * and the comparisons and
   bit operators) answer for every Integer and Float. */
int scalar_op_may_raise(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver"), ac = 0;
  const int *av = call_args(nt, id, &ac);
  int arg = ac == 1 ? av[0] : -1;
  if (!is_eq_or_ne(nm) && (node_may_be_nil(c, recv) || node_may_be_nil(c, arg))) return 1;
  TyKind rt = repr_as_ty(c, recv), at = arg >= 0 ? repr_as_ty(c, arg) : TY_UNKNOWN;
  int fl = rt == TY_FLOAT || at == TY_FLOAT;
  if (is_pow_op(nm)) return !fl;
  if (!is_div_or_mod(nm) || (fl && !is_mod_operator(nm))) return 0;
  NodeKind k = arg >= 0 ? nt_kind(nt, arg) : NK_NilNode;
  if (k == NK_IntegerNode) return !nt_str(nt, arg, "bigval") && nt_int(nt, arg, "value", 0) == 0;
  if (k == NK_FloatNode) return strtod(nt_content(nt, arg) ? nt_content(nt, arg) : "0", NULL) == 0.0;
  return 1;
}

/* Does a subtree hold an operator over scalars that can raise
   (scalar_op_may_raise: `1 / n`, `x % 0.0`, `2 ** e`)? */
static NtWalkAction operand_op_may_raise_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  Compiler *c = (Compiler *)ud;
  if (nt_kind(nt, id) == NK_CallNode && call_is_scalar_op(c, id) && scalar_op_may_raise(c, id))
    return NT_WALK_STOP;
  return NT_WALK_CONTINUE;
}
int operand_op_may_raise(Compiler *c, int id) {
  return nt_walk_preorder(c->nt, id, operand_op_may_raise_cb, c);
}
/* ...or, for an argument of sub and gsub, a class variable, constant or Range literal that may raise too */
static NtWalkAction sub_operand_may_raise_cb(const NodeTable *nt, int id, int depth, void *ud) {
  Compiler *c = (Compiler *)ud;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_ClassVariableReadNode && cvar_read_may_raise(c, id))
    return NT_WALK_STOP;
  if (nt_kind_is_constant(k))
    return an_const_read_may_raise(c, id) ? NT_WALK_STOP : NT_WALK_SKIP;
  if (k == NK_RangeNode && !nt_range_lit_builds(nt, id)) {
    int l = nt_ref(nt, id, "left"), r = nt_ref(nt, id, "right");
    TyKind lt = l >= 0 ? repr_as_ty(c, l) : TY_NIL;
    TyKind rt = r >= 0 ? repr_as_ty(c, r) : TY_NIL;
    if (lt != TY_NIL && rt != TY_NIL && !(lt == TY_INT && rt == TY_INT) && !(ty_is_string(lt) && ty_is_string(rt)))
      return NT_WALK_STOP;
  }
  return operand_op_may_raise_cb(nt, id, depth, ud);
}
int sub_operand_may_raise(Compiler *c, int id) {
  return nt_walk_preorder(c->nt, id, sub_operand_may_raise_cb, c);
}
/* The block of a call to a builtin that leaves it unused (Array#slice), so
   the call is typed and emitted as the one without it: a literal block, or
   a forwarded `&b` whose operand runs nothing. -1 for any other. */
int call_unused_block(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int blk = nt_ref(nt, id, "block");
  if (blk < 0) return -1;
  if (nt_kind(nt, blk) == NK_BlockNode) return blk;
  return nt_kind(nt, blk) == NK_BlockArgumentNode && !subtree_has_side_effect(c, blk) ? blk : -1;
}

/* Does a `case` test its subject against a Regexp (`when /x/`, `when PAT`
   of a Regexp)? The test writes the match state ($~ and its kin), which a
   later sibling reads (`def m(a = (case s when /x/ then 1 end), b = $~)`):
   an effect with no call in the tree. */
static int case_tests_regexp(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int nw = 0; const int *whens = nt_arr(nt, id, "conditions", &nw);
  for (int w = 0; w < nw; w++) {
    int wc = 0; const int *conds = nt_arr(nt, whens[w], "conditions", &wc);
    for (int i = 0; i < wc; i++) {
      NodeKind ck = nt_kind(nt, conds[i]);
      if (ck == NK_RegularExpressionNode || ck == NK_InterpolatedRegularExpressionNode ||
          repr_as_ty(c, conds[i]) == TY_REGEX)
        return 1;
    }
  }
  return 0;
}

/* See codegen_internal.h. */
static int node_has_side_effect(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_NONE) return 0;
  if (view_const_read_done(c, id)) return 0;
  ConstReadEffect ce = an_const_read_effect(c, id);
  if (ce.class_presence || ce.mixin_guard) return 1;
  if (k == NK_ConstantPathNode && an_const_read_effect(c, nt_ref(nt, id, "parent")).presence != NULL) return 1;
  if (nt_is_super_kind(k) ||
      k == NK_YieldNode || nt_is_write_kind(k))
    return 1;
  /* A bare constructor is unobservable only when lookup cannot
     raise for visibility. A builtin operator over
     scalars is none where its operand's implicit call (to_int, coerce)
     reaches no method of the program's (scalar_op_runs_no_code) */
  if (k == NK_CallNode && !scalar_op_runs_no_code(c, id) &&
      (!node_is_empty_container(c, id) || !cplan_builtin_new_fast(c, id, nt_ref(c->nt, id, "receiver")))) return 1;
  if (k == NK_CaseNode && case_tests_regexp(c, id)) return 1;
  return -1;
}
static NtWalkAction subtree_has_side_effect_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)nt; (void)depth;
  int own = node_has_side_effect((Compiler *)ud, id);
  if (own > 0) return NT_WALK_STOP;
  return own == 0 ? NT_WALK_SKIP : NT_WALK_CONTINUE;
}
int subtree_has_side_effect(Compiler *c, int id) {
  return nt_walk_preorder(c->nt, id, subtree_has_side_effect_cb, c);
}
/* A value that is no Array or Hash, and whose methods run no code of the
   program's. */
static int node_is_plain_scalar(Compiler *c, int id) {
  TyKind t = repr_as_ty(c, id);
  return repr_of(c, id).kind != RK_BOXED && ty_runs_no_code(t) && !ty_is_array(t);
}
/* A builtin's method, handed only plain values, that leaves every Array and
   Hash as it is: any on a scalar, a read of an Array of scalars, or a
   lookup in a Hash with such keys and no default block to run. */
static int builtin_call_keeps_objects(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (!nm || recv < 0 || nt_ref(nt, id, "block") >= 0 || is_send_family(nm)) return 0;
  TyKind rt = repr_as_ty(c, recv);
  if (repr_of(c, recv).kind == RK_BOXED) return 0;
  if (ty_is_hash(rt)) {
    static const char *const LOOKUP[] = { "fetch", "key?", "has_key?", "include?", "member?", "size", "length", "empty?", "keys", NULL };
    if (!ty_runs_no_code(ty_hash_key(rt)) ||
        !(is_aref_name(nm) ? !prog_has_hash_default_block(c) : str_in(nm, LOOKUP))) return 0;
  }
  else if (!ty_runs_no_code(rt) || (ty_is_array(rt) && !bop_name_has_reader(nm, BOP_READ_ARRAY_INTACT))) return 0;
  if (cplan_has_method(c, id, -1, nm, CT_TOP) || any_class_defines(c, nm)) return 0;
  int ac;
  const int *av = nt_call_args(nt, id, &ac);
  for (int i = 0; i < ac; i++)
    if (nt_is_nonpos_arg_kind(nt_kind(nt, av[i])) || nt_kind(nt, av[i]) == NK_SplatNode ||
        !ty_runs_no_code(repr_as_ty(c, av[i]))) return 0;
  return 1;
}
static NtWalkAction subtree_may_change_object_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  Compiler *c = ud;
  NodeKind k = nt_kind(nt, id);
  /* (a value that ran ahead runs no more, and a lambda's body not yet) */
  if (k == NK_LambdaNode || view_ran_first(id)) return NT_WALK_SKIP;
  if (ic_node_may_call_program(c, id)) return NT_WALK_STOP;
  int own = node_has_side_effect(c, id);
  if (own <= 0) return own == 0 ? NT_WALK_SKIP : NT_WALK_CONTINUE;
  if (nt_is_var_write_kind(k)) {
    /* `x <<= v` appends to the Array x holds */
    const char *op = nt_str(nt, id, "binary_operator");
    return op && sp_streq(op, "<<") && !node_is_plain_scalar(c, id) ? NT_WALK_STOP : NT_WALK_CONTINUE;
  }
  if (k == NK_CallNode && (order_call_runs_no_code(c, id) || builtin_call_keeps_objects(c, id))) return NT_WALK_CONTINUE;
  return NT_WALK_STOP;
}
/* See codegen_internal.h. */
int subtree_may_change_object(Compiler *c, int id) {
  return nt_walk_preorder(c->nt, id, subtree_may_change_object_cb, c);
}
/* See analyze_internal.h. */
static NtWalkAction subtree_may_raise_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  Compiler *c = (Compiler *)ud;
  NodeKind k = nt_kind(nt, id);
  /* (a constant's own implied call is the const_missing of a miss) */
  if (nt_kind_is_constant(k)) return an_const_read_may_raise(c, id) ? NT_WALK_STOP : NT_WALK_SKIP;
  if (k == NK_ClassVariableReadNode || nt_implied_calls(nt, id, NULL, 0) > 0) return NT_WALK_STOP;
  if (k == NK_CallNode && call_is_scalar_op(c, id) && scalar_op_may_raise(c, id)) return NT_WALK_STOP;
  if (k == NK_RangeNode && !nt_range_lit_builds(nt, id)) return NT_WALK_STOP;
  return NT_WALK_CONTINUE;
}
int subtree_may_raise(Compiler *c, int id) {
  return nt_walk_preorder(c->nt, id, subtree_may_raise_cb, c);
}
/* See compiler.h. A write names the variable; a call on self follows the
   one method the classes from `cls` down define for it, up to a few calls
   deep; anything else that runs code of the program's -- a call on another
   object, a yield, a super, a block, a scalar operator over an operand whose
   to_int or coerce is the program's (scalar_op_runs_no_code) -- may write
   any. */
int node_ivar_writes(Compiler *c, int id, int cls, int depth, IvarWriteFn add, void *ctx) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_NONE) return 0;
  if (nt_is_ivar_assign_kind(k)) {
    const char *wn = nt_str(nt, id, "name");
    if (!wn || add(ctx, wn)) return 1;
  }
  if (k == NK_SuperNode || k == NK_ForwardingSuperNode || k == NK_YieldNode ||
      k == NK_BlockNode || k == NK_LambdaNode || k == NK_BlockArgumentNode)
    return 1;
  if (k == NK_CallNode && !scalar_op_runs_no_code(c, id)) {
    int recv = nt_ref(nt, id, "receiver");
    const char *nm = nt_str(nt, id, "name");
    if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) return 1;
    int mi = cls >= 0 && nm && depth < 3 ? cplan_method_target(c, id, cls, nm, 0, NULL) : -1;
    if (mi < 0 || c->scopes[mi].def_node < 0 || dispatch_impl_count(c, id, cls, nm) != 1) return 1;
    /* the body, and the parameters' defaults, which run in the callee for
       an argument the call leaves out (`def nxt(step = set(6))`) */
    if (subtree_ivar_writes(c, nt_ref(nt, c->scopes[mi].def_node, "parameters"), cls, depth + 1, add, ctx)) return 1;
    if (subtree_ivar_writes(c, nt_ref(nt, c->scopes[mi].def_node, "body"), cls, depth + 1, add, ctx)) return 1;
  }
  return -1;
}
typedef struct { Compiler *c; int cls, depth; IvarWriteFn add; void *ctx; } IvarWriteWalkCtx;
static NtWalkAction subtree_ivar_writes_cb(const NodeTable *nt, int id, int d, void *ud) {
  (void)nt; (void)d;
  IvarWriteWalkCtx *u = (IvarWriteWalkCtx *)ud;
  int own = node_ivar_writes(u->c, id, u->cls, u->depth, u->add, u->ctx);
  if (own > 0) return NT_WALK_STOP;
  return own == 0 ? NT_WALK_SKIP : NT_WALK_CONTINUE;
}
int subtree_ivar_writes(Compiler *c, int id, int cls, int depth, IvarWriteFn add, void *ctx) {
  IvarWriteWalkCtx u = { c, cls, depth, add, ctx };
  return nt_walk_preorder(c->nt, id, subtree_ivar_writes_cb, &u);
}
/* the one name asked: stop at its write */
static int ivar_write_is(void *iv, const char *wn) {
  return sp_streq(wn, (const char *)iv);
}
int subtree_may_write_ivar(Compiler *c, int id, const char *iv, int cls, int depth) {
  return subtree_ivar_writes(c, id, cls, depth, ivar_write_is, (void *)iv);
}

/* Is this call a reader the emitter lowers to a plain field read -- an
   attr_reader or Struct member on a statically typed user object, with no
   `def` of the name winning over it? The same test the reader arm makes, so a
   call this answers for really is `(recv)->iv_x`. */
int call_is_field_read(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (!nm || recv < 0 || nt_ref(nt, id, "block") >= 0 || nt_ref(nt, id, "arguments") >= 0) return 0;
  TyKind rt = repr_as_ty(c, recv);
  if (!ty_is_object(rt)) return 0;
  int cid = ty_object_class(rt);
  if (cid < 0 || cid >= c->nclasses || c->classes[cid].is_native_class) return 0;
  MethodLookup ml = { .def_class = -1 };
  if (!call_attr_target(c, id, cid, nm, 0, &ml)) return 0;
  /* a read that dispatches on the runtime class is a call */
  if (!comp_ty_value_obj(c, rt) && reader_override_ty(c, id, cid, nm) != TY_UNKNOWN) return 0;
  return 1;
}

/* Emission can also read a node from a previously bound temp. */
int subtree_is_pure_read(Compiler *c, int id) {
  OrderWalk w = { .ran = view_ran_first };
  return order_pure_walk(c, id, &w);
}
int subtree_code_is_pure_read(Compiler *c, int id) {
  OrderWalk w = {0};
  return order_pure_walk(c, id, &w);
}

/* Does an operand run nothing and raise nothing, so that a raise after it
   shows the same whether it ran or not: self, a constant receiver the
   load record resolves to a program class, or a pure read none of whose
   operators can raise? */
int order_operand_inert(Compiler *c, int call, int op, int is_recv) {
  NodeKind k = nt_kind(c->nt, op);
  if (k == NK_SelfNode) return 1;
  if (is_recv && (nt_is_const_ref_kind(k)) &&
      cplan_const_recv_class(c, call, op, NULL) >= 0) return 1;
  return subtree_is_pure_read(c, op) && !operand_op_may_raise(c, op);
}

/* call_is_scalar_op asks the receiver and the result, not the operand. An
   Integer's or a Float's operator hands an operand of another class to that
   operand's own coerce, to_int or ==, the program's code, so a reader asks
   one of these too. */
/* ...whose one operand is a number or a boolean: what a plain C value and a
   format argument take, with no conversion that could allocate. */
int scalar_op_over_scalars(Compiler *c, int id) {
  int ac = 0;
  const int *av = nt_call_args(c->nt, id, &ac);
  TyKind t = ac == 1 ? repr_as_ty(c, av[0]) : TY_UNKNOWN;
  return call_is_scalar_op(c, id) && (t == TY_INT || t == TY_FLOAT || t == TY_BOOL);
}

/* ...of Integers and Floats alone, the receiver and every operand: the
   operators the pure-argument walks take (arg_runs_nothing). */
int scalar_op_over_numbers(Compiler *c, int id) {
  if (!call_is_scalar_op(c, id) || repr_as_ty(c, nt_ref(c->nt, id, "receiver")) == TY_BOOL) return 0;
  int ac = 0;
  const int *av = nt_call_args(c->nt, id, &ac);
  for (int i = 0; i < ac; i++)
    if (repr_as_ty(c, av[i]) != TY_INT && repr_as_ty(c, av[i]) != TY_FLOAT) return 0;
  return 1;
}

/* ...whose operand reaches no method of the program's: `1 << obj` runs
   obj.to_int and `1 | obj` obj.coerce, the calls the implicit-call table
   names, when the program defines one and the operand may be its object
   (ic_node_may_call_program). What the operand-order record and the pure
   walk take. */
int scalar_op_runs_no_code(Compiler *c, int id) {
  return call_is_scalar_op(c, id) && !ic_node_may_call_program(c, id);
}

/* See order_plan.h. */
int subtree_may_run_proc(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0) return 0;
  switch (nt_kind(nt, id)) {
    case NK_YieldNode: case NK_SuperNode: case NK_ForwardingSuperNode:
    case NK_BlockNode: case NK_LambdaNode: case NK_BlockArgumentNode:
      return 1;
    case NK_CallNode: {
      if (call_is_scalar_op(c, id)) break;
      const char *nm = nt_str(nt, id, "name");
      int recv = nt_ref(nt, id, "receiver");
      if (!nm || recv < 0 || nt_ref(nt, id, "block") >= 0 ||
          !ty_runs_no_code(repr_as_ty(c, recv)) ||
          call_target(c, id, -1, nm, CT_TOP, NULL) >= 0 || any_class_defines(c, nm)) return 1;
      int a = nt_ref(nt, id, "arguments"); int ac = 0;
      const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
      for (int i = 0; i < ac; i++) {
        NodeKind ak = nt_kind(nt, av[i]);
        if (ak == NK_SplatNode || ak == NK_KeywordHashNode || !ty_runs_no_code(repr_as_ty(c, av[i])))
          return 1;
      }
      break;
    }
    default:
      break;
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, id); nt_child_next(nt, &_ci, &_ch); ) if (subtree_may_run_proc(c, _ch)) return 1; }
  return 0;
}
