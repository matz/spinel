/* analyze_splat.c -- static splat expansion, keyword-splat splitting,
 * and call-operand staging extracted from analyze.c. */
#include "analyze_splat.h"
#include "analyze_method_obj.h"
#include "builtin_names.h"
#include "builtin_ops.h"
#include "call_plan.h"
#include "method_table_check.h"

/* Is it raise on a receiver r typed a Fiber or a Thread? */
static int splat_fiber_raise(Compiler *c, int r, const char *name) {
  if (r < 0 || !sp_streq(name, "raise")) return 0;
  TyKind t = infer_type(c, r);
  return t == TY_FIBER || t == TY_THREAD;
}
/* `&v` of a local that is not the method's unwritten block: the call stays whole, as only that form converts it where
   the count is rejected */
static int splat_blk_other_local(Compiler *c, int id, int blk) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, blk) != NK_BlockArgumentNode) return 0;
  int bx = nt_ref(nt, blk, "expression");
  return bx >= 0 && nt_kind(nt, bx) == NK_LocalVariableReadNode &&
         (!an_call_blk_is_own_param(c, id) || an_block_param_written(c, comp_scope_of(c, id), nt_str(nt, bx, "name")));
}
/* A builtin that takes a written block at each count of arguments it takes: each count's call has a copy of the block.
   (Not a predicate's with a `*rest`, whose lowering refuses the shape in a copy.) */
static int splat_pattern_or_block_name(const char *name) {
  return sp_streq(name, "any?") || sp_streq(name, "all?") || sp_streq(name, "none?") || sp_streq(name, "one?");
}
static int splat_block_each_count(const NodeTable *nt, const char *name, int blk) {
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return 0;
  if (is_sum_name(name) || sp_streq(name, "permutation") || sp_streq(name, "fill")) return 1;
  int bp = nt_ref(nt, blk, "parameters"), ps = bp >= 0 ? nt_ref(nt, bp, "parameters") : -1;
  return splat_pattern_or_block_name(name) && (ps < 0 || nt_ref(nt, ps, "rest") < 0);
}
/* `step(*args, &b)`, `upto(*args, &b)`, `downto(*args, &b)`: a walk by the numbers given, b a local? */
static int splat_counts_block(const NodeTable *nt, const char *name, int blk) {
  int bx = blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -1;
  return bx >= 0 && nt_kind(nt, bx) == NK_LocalVariableReadNode &&
         (sp_streq(name, "step") || sp_streq(name, "upto") || sp_streq(name, "downto"));
}
static int splat_recv_builtin_const(Compiler *c, int id);
/* Is a block written on the call (`m(*a) { }`, never nil as a `&b` may be)? */
static int splat_written_block(const NodeTable *nt, int id) {
  int blk = nt_ref(nt, id, "block");
  return blk >= 0 && nt_kind(nt, blk) == NK_BlockNode;
}
/* `raise(*args, &b)`, `Kernel.loop(*args, &b)`, b the method's own block: a Kernel function that leaves a block unused,
   or loop or catch, takes the same counts with it as without */
static int splat_kernel_fn_block(Compiler *c, int id, int blk) {
  static const char *const names[] = { "raise", "fail", "throw", "exit", "exit!", "abort", "sleep", "putc", "rand",
                                       "srand", "loop", "catch", "Integer", "Float", "Rational", "Complex", "String", "Array", "Hash", NULL };
  const NodeTable *nt = c->nt;
  int r = nt_ref(nt, id, "receiver");
  if (r >= 0 && (!nt_is_const_ref_kind(nt_kind(nt, r)) || !nt_name_is(nt, r, SYM_KERNEL))) return 0;
  return str_in(nt_str(nt, id, "name"), names);
}
/* `File.open(*args, &b)`, b a local, and `File.open(*args) { |f| ... }`: the class method takes its counts with the
   block as without, and each count's call takes a read of b or a copy of the block */
static int splat_class_block(Compiler *c, int id, int blk) {
  if (blk >= 0 && nt_kind(c->nt, blk) == NK_BlockNode) return splat_recv_builtin_const(c, id);
  int bx = blk >= 0 && nt_kind(c->nt, blk) == NK_BlockArgumentNode ? nt_ref(c->nt, blk, "expression") : -1;
  return bx >= 0 && nt_kind(c->nt, bx) == NK_LocalVariableReadNode &&
         (splat_recv_builtin_const(c, id) || splat_kernel_fn_block(c, id, blk));
}
/* Is blk a bound Method wrapper's own `&__bam_b` (bam_blk_fwd), which the
   `if (__bam_b)` arm it rides in on proves given? */
static int splat_bam_block(const NodeTable *nt, int blk) {
  return blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode && nt_int(nt, blk, "fwd_non_nil", 0);
}
/* A copy of a split call's receiver, with the classes the call's own receiver can be */
static int spl_recv_clone(Compiler *c, NodeTable *nt, int recv, int as) {
  int r = nt_clone_subtree(nt, recv);
  if (r >= 0) cls_fact_same(c, r, as);
  return r;
}
static int splat_own_forward(Compiler *c, int id, int ex);
/* `f(*a)` where the splatted array's length is known statically expands to
   `f(a[0], a[1], ...)`, whatever the target. A user-defined method already
   handles the unexpanded form -- codegen reads the array into its declared
   params -- but a builtin's arity is its C function's, so the array arrived as
   a single argument: `h.fetch(*k)` either failed to build or silently ran the
   one-argument overload and answered the wrong thing (#3515, #3516).

   Runs after walk_scope, because deciding whether a local's length is static
   means asking which writes are in ITS scope, and the synthesized nodes need a
   scope of their own for inference to read the right slot. */
static int splat_lit_len(Compiler *c, int ex) {
  NodeTable *nt = (NodeTable *)c->nt;
  NodeKind t_k = nt_kind(nt, ex);
  if (t_k != NK_ArrayNode) return -1;
  int n = 0; const int *el = nt_arr(nt, ex, "elements", &n);
  if (n > 0 && !el) return -1;
  for (int i = 0; i < n; i++) {
    NodeKind ek = nt_kind(nt, el[i]);
    if ((ek == NK_SplatNode || ek == NK_KeywordHashNode ||
               ek == NK_AssocSplatNode)) return -1;
  }
  return n;
}
/* Does w, the one write of local nm, surely run ahead of the read x, its value going nowhere else? It is a
   statement whose name du_read_maybe_unset finds set at x, or the condition of an `if` or `unless` around x
   (`if (a = [1, 2])`), which runs ahead of either branch. The value of `b = (a = [1, 2])` is b's too, and a
   push through b changes the length. */
static int splat_write_sure(Compiler *c, int w, int x, const char *nm) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int top = w, p = par[w];
  /* (the last statement of a parenthesis or a `begin` is its value: `b = begin a = [1, 2] end`) */
  for (; p >= 0; top = p, p = par[p]) {
    NodeKind pk = nt_kind(nt, p);
    if (pk == NK_BeginNode && nt_ref(nt, p, "rescue_clause") >= 0) return 0;   /* (may have left ahead of it) */
    if (pk == NK_ParenthesesNode || pk == NK_BeginNode) continue;
    if (pk != NK_StatementsNode) break;
    int bn = 0; const int *bs = nt_arr(nt, p, "body", &bn);
    if (bn > 0 && bs[bn - 1] != top) return !du_read_maybe_unset(c, x, nm);
  }
  if (p < 0) return 0;
  if ((nt_kind(nt, p) != NK_IfNode && nt_kind(nt, p) != NK_UnlessNode) || nt_ref(nt, p, "predicate") != top) return 0;
  int at = x;
  while (at >= 0 && par[at] != p) at = par[at];
  return (at >= 0 && at != top) || !du_read_maybe_unset(c, x, nm);
}
/* A local qualifies when its scope assigns it an array literal exactly once,
   ahead of the read on every path (splat_write_sure),
   and never touches it again: no second write, no operator write, no use as a
   receiver (any call on it could be a push, which changes the length). Every
   read is an index (`a[i]`) or a splat: a read handed on (`b = a`, `f(a)`,
   `[a]`) is an alias a push through changes the length too. */
static int splat_local_len(Compiler *c, int ex, int callid) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *nm = nt_str(nt, ex, "name");
  if (!nm || callid >= c->node_cap) return -1;
  int sc = c->nscope[callid];
  int len = -1, writes = 0, reads = 0, seen = 0;
  /* (the one write first, from the writes alone: a splatted parameter has
     none, and the scan below answers -1 for it after reading every node) */
  int nw = 0, sole = -1;
  const int *ws = nt_nodes_of_kind(nt, NK_LocalVariableWriteNode, &nw);
  for (int i = 0; i < nw; i++) {
    int w = ws[i];
    if (w >= c->node_cap || c->nscope[w] != sc) continue;
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, nm)) continue;
    if (sole >= 0) return -1;
    sole = w;
  }
  int sv = sole >= 0 ? nt_ref(nt, sole, "value") : -1;
  if (sv < 0 || splat_lit_len(c, sv) < 0 || !splat_write_sure(c, sole, ex, nm)) return -1;
  /* (the calls of one send each have a splat of their own over the one read: a read counts once) */
  char *known = sp_xcalloc((size_t)nt->count, 1);
  /* (the scope first: the scan is of every node of the program, once per
     splat of a local, and reading each node's type was most of it) */
  for (int id = 0; id < nt->count && id < c->node_cap; id++) {
    if (c->nscope[id] != sc) continue;
    NodeKind k = nt_kind(nt, id);
    if (k == NK_NONE) continue;
    if (nt_kind(nt, id) == NK_LocalVariableReadNode) {
      const char *rn = nt_str(nt, id, "name");
      if (rn && sp_streq(rn, nm)) reads++;
      continue;
    }
    if (nt_kind(nt, id) == NK_SplatNode) {
      int e = nt_ref(nt, id, "expression");
      const char *en = e >= 0 && nt_kind(nt, e) == NK_LocalVariableReadNode ? nt_str(nt, e, "name") : NULL;
      if (en && sp_streq(en, nm) && !known[e]) { known[e] = 1; seen++; }
      continue;
    }
    if (k == NK_LocalVariableWriteNode) {
      const char *wn = nt_str(nt, id, "name");
      if (!wn || !sp_streq(wn, nm)) continue;
      if (++writes > 1) break;
      int v = nt_ref(nt, id, "value");
      len = v >= 0 ? splat_lit_len(c, v) : -1;
      if (len < 0) break;
      continue;
    }
    if (k == NK_LocalVariableTargetNode || k == NK_LocalVariableOrWriteNode ||
        k == NK_LocalVariableAndWriteNode ||
        k == NK_LocalVariableOperatorWriteNode) {
      const char *wn = nt_str(nt, id, "name");
      if (wn && sp_streq(wn, nm)) { writes = -1; break; }
    }
    if (k == NK_CallNode) {
      int r = nt_ref(nt, id, "receiver");
      if (r < 0) continue;
      NodeKind rk = nt_kind(nt, r);
      if (rk != NK_LocalVariableReadNode) continue;
      const char *rn = nt_str(nt, r, "name");
      if (!rn || !sp_streq(rn, nm)) continue;
      /* `a[i]` cannot change the length, and excluding it matters beyond
         tidiness: expanding one call synthesizes exactly that shape, so
         without this the first expansion disqualifies every later one in the
         same scope. */
      const char *cn = nt_str(nt, id, "name");
      if (is_aref_name(cn)) {
        if (!known[r]) { known[r] = 1; seen++; }
        continue;
      }
      writes = -1; break;
    }
  }
  free(known);
  return writes == 1 && reads == seen ? len : -1;
}
/* Is the length of splat `sp`, an argument of call id, known here: a
   literal's, or a local's that splat_local_len reads? */
static int splat_static_len_known(Compiler *c, int id, int sp) {
  NodeTable *nt = (NodeTable *)c->nt;
  int ex = nt_ref(nt, sp, "expression");
  if (ex < 0) return 0;
  if (nt_kind(nt, ex) == NK_ArrayNode) return splat_lit_len(c, ex) >= 0;
  return nt_kind(nt, ex) == NK_LocalVariableReadNode && splat_local_len(c, ex, id) >= 0;
}
/* The value of local read x's one write: its scope, a method's body or the
   top level (a block shares its method's scope, so a block's write counts
   too), writes the variable once, as a plain `x = v` statement of the body
   ahead of the statement that holds x, and x is no parameter. That write
   is the only value the read can see: v, else -1. */
int local_sole_write(Compiler *c, int x) {
  const NodeTable *nt = c->nt;
  if (x < 0 || x >= c->node_cap || nt_kind(nt, x) != NK_LocalVariableReadNode) return -1;
  const char *nm = nt_str(nt, x, "name");
  int sc = c->nscope[x];
  Scope *s = sc >= 0 && sc < c->nscopes ? &c->scopes[sc] : NULL;
  if (!nm || !s || s->body < 0 || nt_kind(nt, s->body) != NK_StatementsNode) return -1;
  LocalVar *lv = scope_local(s, nm);
  if (!lv || lv->is_param || lv->is_block_param) return -1;
  int wn = -1;
  for (int w = comp_lvw_first_sc(c, sc, nm); w >= 0; w = comp_lvw_next_sc(c, w)) {
    if (w >= c->node_cap || c->nscope[w] != sc) continue;
    const char *n2 = nt_str(nt, w, "name");
    if (!n2 || !sp_streq(n2, nm)) continue;
    if (wn >= 0 || nt_kind(nt, w) != NK_LocalVariableWriteNode) return -1;
    wn = w;
  }
  if (wn < 0) return -1;
  /* (the write may be the value of a statement's write, in parentheses: `y = (x = v)`, which runs with the
     statement as surely as the statement itself does) */
  int top = wn;
  {
    const int *par = comp_parent_map(c);
    for (int p = par[top]; p >= 0 && p != s->body; top = p, p = par[p]) {
      NodeKind pk = nt_kind(nt, p);
      if (pk == NK_ParenthesesNode || (pk == NK_StatementsNode && nt_kind(nt, par[p]) == NK_ParenthesesNode)) continue;
      if ((pk == NK_LocalVariableWriteNode || pk == NK_InstanceVariableWriteNode || pk == NK_GlobalVariableWriteNode ||
           pk == NK_ClassVariableWriteNode || pk == NK_ConstantWriteNode) && nt_ref(nt, p, "value") == top) continue;
      return -1;
    }
  }
  int bn = 0; const int *bs = nt_arr(nt, s->body, "body", &bn);
  for (int j = 0, wi = -1; j < bn; j++) {
    if (bs[j] == top) wi = j;
    else if (wi >= 0 && nt_subtree_contains(nt, bs[j], x)) return nt_ref(nt, wn, "value");
  }
  return -1;
}
/* The array literal a splat of local `x` spreads, when its length is sure:
   the method's own body assigns it that literal once, in a statement ahead
   of the one holding the splat, and every other mention of it only indexes
   it (`a[i]`) or spreads it again. Anything else -- another write, a call
   on it, handing it to a method or to another local, which could all push
   onto it -- and the length is the run time's. -1 then. Stricter than
   splat_local_len, which takes a write in a nested statement list; the binders
   read the elements without a length test on the strength of this. */
int splat_local_sure_lit(Compiler *c, int x) {
  const NodeTable *nt = c->nt;
  if (x < 0 || x >= c->node_cap || nt_kind(nt, x) != NK_LocalVariableReadNode) return -1;
  /* the method's own body writes it once, in a statement ahead of the splat */
  int sc = c->nscope[x];
  if (sc < 0 || sc >= c->nscopes || c->scopes[sc].def_node < 0) return -1;
  int lit = local_sole_write(c, x);
  if (splat_lit_len(c, lit) < 0) return -1;
  const char *nm = nt_str(nt, x, "name");
  int reads = 0, seen = 0;
  for (int r = comp_kind_first(c, NK_LocalVariableReadNode); r >= 0; r = comp_kind_next(c, r)) {
    if (r >= c->node_cap || c->nscope[r] != sc) continue;
    const char *n2 = nt_str(nt, r, "name");
    if (n2 && sp_streq(n2, nm)) reads++;
  }
  for (int sp = comp_kind_first(c, NK_SplatNode); sp >= 0; sp = comp_kind_next(c, sp)) {
    int e = nt_ref(nt, sp, "expression");
    if (e < 0 || e >= c->node_cap || c->nscope[e] != sc || nt_kind(nt, e) != NK_LocalVariableReadNode) continue;
    const char *n2 = nt_str(nt, e, "name");
    if (n2 && sp_streq(n2, nm)) seen++;
  }
  for (int u = comp_scall_first(c, sc); u >= 0; u = comp_scall_next(c, u)) {
    int r = nt_ref(nt, u, "receiver");
    if (r < 0 || nt_kind(nt, r) != NK_LocalVariableReadNode) continue;
    const char *n2 = nt_str(nt, r, "name"), *cn = nt_str(nt, u, "name");
    if (n2 && sp_streq(n2, nm) && cn && sp_streq(cn, "[]")) seen++;
  }
  return reads == seen ? lit : -1;
}
/* How many arguments the builtin requires, for a splat whose length only the
   run time knows and that splat_dispatch_on_length declined (a block, `&.`, a
   user method of the name that cannot take every count). Only the required
   count: an optional trailing parameter
   (`fetch`'s default, `split`'s limit) cannot be chosen without knowing the
   length, and reading one that the array may not carry would pass nil where
   Ruby passes nothing. -1 for a name with no single answer. */
static int splat_builtin_arity(const char *name) {
  static const struct { const char *name; int arity; } tab[] = {
    /* slice is NOT here: it is the one name in this list whose arity depends
       on the receiver -- Hash#slice is variadic, Array#slice and String#slice
       take one argument or two -- so no single number is right. Expanding to
       1 dropped every Hash key after the first and dropped Array/String's
       length argument (#4164). A slice splat is expanded where the length
       is statically known and dispatched on it otherwise
       (splat_dispatch_on_length). */
    { "fetch", 1 }, { "store", 2 }, { "insert", 2 },
    { "delete", 1 }, { "sub", 2 }, { "sub!", 2 }, { "gsub", 2 },
    { "gsub!", 2 }, { "[]", 1 }, { "[]=", 2 },
    /* the predicate and search families: each takes its argument as a scalar
       in C, so an unexpanded array reached the slot as a pointer and the
       call answered from a comparison against garbage */
    { "key?", 1 }, { "has_key?", 1 }, { "include?", 1 }, { "member?", 1 },
    { "value?", 1 }, { "has_value?", 1 }, { "index", 1 }, { "rindex", 1 },
    { "count", 1 }, { "split", 1 }, { "join", 1 },
    { "start_with?", 1 }, { "end_with?", 1 }, { "tr", 2 }, { "tr_s", 2 }, { "strftime", 1 },
    /* the counts take none (splat_builtin_range) */
    { "size", 0 }, { "length", 0 }, { "empty?", 0 },
    { NULL, 0 }
  };
  for (int i = 0; tab[i].name; i++)
    if (sp_streq(name, tab[i].name)) return tab[i].arity;
  if (is_binary_operator(name)) return 1;
  return -1;
}
/* Whether some user method of this name could not take `n` positional
   arguments, which is what makes expanding unsafe: the call might be that
   method's, and then the elements would not fill its parameters. A negative
   `n` means the count is unknown, so any definition of the name rejects. */
static int splat_user_method_rejects(Compiler *c, const char *name, int n) {
  for (int si = 0; si < c->nscopes; si++) {
    Scope *s = &c->scopes[si];
    if (!s->name || !sp_streq(s->name, name)) continue;
    if (n < 0) return 1;
    if (s->rest_idx >= 0) continue;                    /* takes any count */
    if (n < s->nrequired || n > s->nparams) return 1;
  }
  return 0;
}
/* Positional bounds for a splat passed to a builtin constructor.
   The constructor row distinguishes an optional default from a size
   and optional fill. */
static int splat_constructor_arity(Compiler *c, const NodeTable *nt, int id, const char *name, int *lo) {
  if (lo) *lo = 0;
  if (!is_new_name(name)) return -1;
  int recv = nt_ref(nt, id, "receiver");
  /* Range takes the literal spelling that desugar_class_literal_ctors
     can turn into a RangeNode. */
  if (nt_kind(nt, recv) == NK_ConstantReadNode && is_range_class_name(key_name(c, recv)) &&
      sp_streq(name, "new")) {
    if (lo) *lo = 2;
    return 3;
  }
  const char *cn = cplan_const_builtin(c, id, recv);
  int sh = cn ? bop_share_named(BOP_CLASS_NEW, cn) : 0;
  if (sh == BSH_NEW_DEFAULT) return 1;
  /* A fill constructor consumes size and fill separately. */
  if (sh == BSH_NEW_FILL) return 2;
  return -1;
}
/* Is scope s a class method `new` of a class other than the constructor
   call's receiver class (and other than Object or BasicObject, whose
   singleton methods every class inherits)? Such a method never answers
   that call. */
static int splat_ctor_other_cnew(Compiler *c, const Scope *s, int recv) {
  const char *cn = const_recv_builtin_name(c, recv);
  const char *kn = s->class_id >= 0 ? c->classes[s->class_id].name : NULL;
  return s->is_cmethod && cn && kn && !sp_streq(kn, cn) && !is_object_root(kn);
}
/* Is scope s a class method `new` that the call `id`, a `new` on a builtin
   class the program does not define (`Random.new`, or `::Random.new` in a
   module itself named Random, whose bare read the load record leaves at
   Object's Random), never reaches? Every class or module of the program
   is another than that builtin, so only Object's and BasicObject's own
   `def self.new` could answer it. The receiver is compared by its class
   index, not by name: a nested module's name is its mangled path. */
static int splat_builtin_ctor_other_cnew(Compiler *c, const Scope *s, int id) {
  const NodeTable *nt = c->nt;
  const char *kn = s->class_id >= 0 ? c->classes[s->class_id].name : NULL;
  if (!s->is_cmethod || !kn || is_object_root(kn) || !nt_name_is(nt, id, SYM_NEW)) return 0;
  int r = nt_ref(nt, id, "receiver");
  if (r < 0 || nt_kind(nt, r) != NK_ConstantReadNode) return 0;
  const char *cn = nt_str(nt, r, "name");
  int l, h;
  return cn && const_node_class_index(c, r) < 0 && builtin_cmethod_span(cn, "new", 0, &l, &h);
}
/* A literal receiver is the builtin's own, whatever user classes share the
   method name. */
static int splat_recv_is_builtin_literal(NodeTable *nt, int id) {
  int r = nt_ref(nt, id, "receiver");
  const char *t = r >= 0 ? nt_type(nt, r) : NULL;
  NodeKind k = nt_kind(nt, r);
  if (!t) return 0;
  return k == NK_StringNode || k == NK_InterpolatedStringNode ||
  k == NK_ArrayNode || k == NK_HashNode ||
  k == NK_IntegerNode || k == NK_FloatNode ||
  k == NK_SymbolNode || k == NK_RangeNode;
}
/* So is an instance of a Hash, Array or String subclass whose chain leaves
   the name to the builtin: another class's `def to_h(&block)` is not the
   one a Hash subclass's alias of to_h reaches. */
/* `to_str` or `to_s` of self (or of nothing): the plain String a String subclass's instance gives */
static int splat_recv_is_to_str_of_self(const NodeTable *nt, int r) {
  if (nt_kind(nt, r) != NK_CallNode || nt_ref(nt, r, "arguments") >= 0 || nt_ref(nt, r, "block") >= 0) return 0;
  const char *nm = nt_str(nt, r, "name");
  int rr = nt_ref(nt, r, "receiver");
  return nm && (sp_streq(nm, "to_str") || sp_streq(nm, "to_s")) && (rr < 0 || nt_kind(nt, rr) == NK_SelfNode);
}
/* Is class k a program class under String (a subclass, not String's own reopening)? */
int class_is_string_sub(Compiler *c, int k) {
  const NodeTable *nt = c->nt;
  for (int n = 0; k >= 0 && k < c->nclasses && n < 64; n++) {
    int dn = c->classes[k].def_node, sup = dn >= 0 ? nt_ref(nt, dn, "superclass") : -1;
    if (sup >= 0 && nt_kind(nt, sup) == NK_ConstantReadNode) {
      const char *sn = nt_str(nt, sup, "name");
      if (sn && sp_streq(sn, "String")) return 1;
    }
    k = c->classes[k].parent;
  }
  return 0;
}
/* Does class k, one under Array, Hash or String, leave the name to the builtin, as call id finds it? Asked of the
   superclass written, for the splats spread before the classes' storage is on record. */
static int splat_class_leaves_builtin(Compiler *c, int id, int k, const char *name) {
  const char *root = comp_super_builtin_root(c, k, NULL);
  if (!root || !(sp_streq(root, "Array") || sp_streq(root, "Hash") || sp_streq(root, "String")) ||
      !builtin_answers_ahead_of(root, name, "Object")) return 0;
  MethodLookup ml = { .def_class = -1 };
  return call_target(c, id, k, name, 0, &ml) < 0 && !ml.unsure && !comp_name_reader_any(c, name);
}
static int splat_recv_is_builtin_subclass(Compiler *c, int id, const char *name) {
  int r = nt_ref(c->nt, id, "receiver");
  if (r < 0 || r >= c->node_cap) return 0;
  /* self in an instance method is its class's; another receiver's type is
     the one inferred so far (inferring here would fix types early) */
  int k = -1;
  if (nt_kind(c->nt, r) == NK_SelfNode) {
    Scope *s = comp_scope_of(c, id);
    if (s && !s->is_cmethod) k = s->class_id;
  }
  else if (ty_is_object(comp_ntype(c, r))) k = ty_object_class(comp_ntype(c, r));
  return k >= 0 && (comp_arysub_name_is_array(c, id, k, name) ||
                    (comp_ary_root(c, k) < 0 && splat_class_leaves_builtin(c, id, k, name) && !comp_subclass_answers(c, k, name)));
}
/* The argument counts a builtin takes, over every builtin receiver that has
   the method: `fetch` is Hash's and Array's (key, default), `[]` is Hash's
   one argument and Array's or String's two. A variadic method (String#count,
   #delete, #start_with?) is dispatched up to a cap. 0 for an unlisted name. */
static int splat_builtin_range(const char *name, int *lo, int *hi, int *variadic) {
  /* variadic 2 marks a name some receiver takes any count of while the
     others take lo..hi: Array's and String's slice take one argument or two,
     Hash#slice any number of keys. The receiver is not typed yet, so the
     counts in range get their arms and every other count keeps the original
     splat call, which Hash#slice iterates and the one-or-two-argument forms
     refuse with the arity error (emit_int_expr_ex). */
  static const struct { const char *name; int lo, hi, variadic; } tab[] = {
    { "fetch", 1, 2, 0 }, { "store", 2, 2, 0 }, { "delete", 1, 8, 1 }, { "delete!", 1, 8, 1 }, { "insert", 1, 8, 1 },
    { "sub", 2, 2, 0 }, { "sub!", 2, 2, 0 }, { "gsub", 1, 2, 0 }, { "gsub!", 1, 2, 0 },
    { "[]", 1, 2, 0 }, { "[]=", 2, 3, 0 },
    { "key?", 1, 1, 0 }, { "has_key?", 1, 1, 0 }, { "include?", 1, 1, 0 },
    { "member?", 1, 1, 0 }, { "value?", 1, 1, 0 }, { "has_value?", 1, 1, 0 },
    { "index", 0, 2, 0 }, { "rindex", 0, 2, 0 }, { "count", 0, 8, 1 }, { "squeeze", 0, 8, 1 }, { "squeeze!", 0, 8, 1 },
    { "strip", 0, 8, 2 }, { "lstrip", 0, 8, 2 }, { "rstrip", 0, 8, 2 },
    { "split", 0, 2, 0 }, { "join", 0, 1, 0 }, { "match", 1, 2, 0 }, { "match?", 1, 2, 0 },
    { "start_with?", 0, 8, 2 }, { "end_with?", 0, 8, 2 },
    { "tr", 2, 2, 0 }, { "tr_s", 2, 2, 0 },
    { "first", 0, 1, 0 }, { "last", 0, 1, 0 }, { "sum", 0, 1, 0 },
    { "ljust", 1, 2, 0 }, { "rjust", 1, 2, 0 }, { "center", 1, 2, 0 },
    { "to_s", 0, 1, 0 },
    { "slice", 1, 2, 2 }, { "byteslice", 1, 2, 0 }, { "rotate", 0, 1, 0 },
    /* (CRuby takes 2, 3 or 5: its table records no maximum for the gap) */
    { "bytesplice", 2, 5, 0 },
    { "digits", 0, 1, 0 }, { "pow", 1, 2, 0 }, { "sample", 0, 1, 0 },
    { "pop", 0, 1, 0 }, { "shift", 0, 1, 0 }, { "round", 0, 1, 0 },
    { "floor", 0, 1, 0 }, { "ceil", 0, 1, 0 }, { "truncate", 0, 1, 0 },
    { "max", 0, 1, 0 }, { "min", 0, 1, 0 }, { "tally", 0, 1, 0 }, { "permutation", 0, 1, 0 },
    /* none is the no-pattern form, one the pattern: the Array whole was
       taken as the pattern (`any?(*[])` asked `[] === e`) */
    { "all?", 0, 1, 0 }, { "any?", 0, 1, 0 }, { "none?", 0, 1, 0 }, { "one?", 0, 1, 0 },
    /* the readers a delegator forwards `*args` to, which take none: an
       empty splat is the plain call, any other is the arity error */
    { "size", 0, 0, 0 }, { "length", 0, 0, 0 }, { "empty?", 0, 0, 0 },
    { "keys", 0, 0, 0 }, { "values", 0, 0, 0 }, { "to_a", 0, 0, 0 },
    /* (one with a class to build is the call as written) */
    { "to_set", 0, 0, 2 },
    { NULL, 0, 0, 0 }
  };
  for (int i = 0; tab[i].name; i++)
    if (sp_streq(name, tab[i].name)) {
      if (lo) *lo = tab[i].lo;
      if (hi) *hi = tab[i].hi;
      if (variadic) *variadic = tab[i].variadic;
      return 1;
    }
  if (is_binary_operator(name)) {
    if (lo) *lo = 1;
    if (hi) *hi = 1;
    if (variadic) *variadic = 0;
    return 1;
  }
  return 0;
}
/* Is scope s a forward to the same name (fw_build_def's fw_same) that still
   answers to that name? An alias_method renames the scope, and the renamed
   one hands its arguments to another name. */
static int splat_fw_same_scope(const NodeTable *nt, const Scope *s) {
  if (s->def_node < 0 || !nt_int(nt, s->def_node, "fw_same", 0)) return 0;
  const char *dn = nt_str(nt, s->def_node, "name");
  return dn && s->name && sp_streq(dn, s->name);
}

/* Is scope s the entry of a class's own reader, name or to_s, ahead of a later def? Its else arm is the
   builtin's, and its versions tell the counts it takes. */
static int splat_class_reader_entry(const Scope *s, const char *name) {
  return (s->entry == ENTRY_TABLE || s->entry == ENTRY_DISPATCH) && s->is_cmethod && s->class_id >= 0 && bop_class_answers(name, 0, 0);
}
/* Is `id` a call on Kernel itself, `Kernel.abort(*a)` (the Kernel arm of
   `c.abort(*a)` where c may be the module)? It reaches a def of the name on
   Kernel and no other class's: a Runner#abort(*a) left the splat whole on
   that arm, and the C call took the Array for the message. */
static int splat_call_on_kernel(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int r = nt_ref(nt, id, "receiver");
  /* (Ruby's own: a class of the program's nested under the name has its own methods, and their counts) */
  return r >= 0 && nt_kind(nt, r) == NK_ConstantReadNode && nt_name_is(nt, r, SYM_KERNEL) && const_recv_core_class(c, r) >= 0;
}
static int splat_scope_on_kernel(const Compiler *c, const Scope *s) {
  return s->class_id >= 0 && sp_streq(c->classes[s->class_id].name, "Kernel");
}
/* Is the splat call `id` of `name` one a method of the program's own of
   the name may take with counts other than the builtin's l..h? Its splat
   call reaches such a method as before, rather than the builtin's arms. A
   method of exactly the builtin's counts (Pathname#directory? beside
   File::Stat's) takes the same arms, each count reaching whichever method
   the receiver has, and a delegator's forward of the name to the same name
   (`def_delegators :@stat, :directory?`) hands its list on to what it
   reaches, whose counts decide. */
static int splat_scope_class_tells(Compiler *c, const Scope *s);
static int splat_scope_behind_builtin(Compiler *c, int recv, const Scope *s);
static int splat_program_def_owns(Compiler *c, int id, const char *name, int l, int h) {
  const NodeTable *nt = c->nt;
  int on_kernel = splat_call_on_kernel(c, id);
  for (int si = 0; si < c->nscopes; si++) {
    const Scope *s = &c->scopes[si];
    if (!s->name || !sp_streq(s->name, name) || splat_builtin_ctor_other_cnew(c, s, id)) continue;
    if (on_kernel && !splat_scope_on_kernel(c, s)) continue;
    if (splat_fw_same_scope(nt, s)) continue;
    if (s->rest_idx >= 0 && splat_scope_behind_builtin(c, nt_ref(nt, id, "receiver"), s)) continue;
    /* (nor a method with a rest the test around this copy of the call told apart: splat_rest_owner_split) */
    if (s->rest_idx >= 0 && nt_int(nt, id, "splat_rest_out", 0) && splat_scope_class_tells(c, s)) continue;
    if (splat_class_reader_entry(s, name)) {
      int to[VER_MAX_ARMS + 1], n = ver_entry_targets(c, si, to, NULL), other = 0;
      for (int k = 0; k < n && !other; k++)
        other = to[k] >= 0 && (c->scopes[to[k]].entry != ENTRY_NONE || c->scopes[to[k]].nparams != h || l != h);
      if (!other) continue;
    }
    int pn = s->def_node >= 0 ? nt_ref(nt, s->def_node, "parameters") : -1, nkw = 0;
    if (pn >= 0) nt_arr(nt, pn, "keywords", &nkw);
    if (s->entry != ENTRY_NONE || s->rest_idx >= 0 || s->kwrest_idx >= 0 || nkw > 0) return 1;
    int req = 0;
    for (int p = 0; p < s->nparams; p++) if (s->pdefault && s->pdefault[p] < 0) req++;
    if (req == l && s->nparams == h) continue;
    /* (an instance method of a class of the program's own that takes some of the builtin's counts is reached by their
       arms too, and refuses the others there; a builtin's reopened one is not) */
    const char *kn = s->class_id >= 0 && !s->is_cmethod ? c->classes[s->class_id].name : NULL;
    if (!kn || is_builtin_reopen(kn) || is_builtin_module_name(kn) || req < l || s->nparams > h) return 1;
  }
  return 0;
}
static int splat_find_name(const char *name) {
  return sp_streq(name, "find") || sp_streq(name, "detect") || sp_streq(name, "rfind");
}
/* Is the receiver nil itself, whose method of the name is NilClass's own? The nil arm of a call on an object that may be
   nil (desugar_nilable_object_nil_methods) is so: no class of the program answers it. */
static int splat_recv_nil_own(Compiler *c, int id, const char *name) {
  int r = nt_ref(c->nt, id, "receiver"), nk = comp_core_class(c, CORE_NILCLASS);
  return r >= 0 && nt_kind(c->nt, r) == NK_NilNode && (nk < 0 || call_target(c, id, nk, name, 0, NULL) < 0) &&
         call_target(c, id, -1, name, CT_TOP, NULL) < 0;
}
/* The counts CRuby's tables give every class with a builtin instance
   method of this name, where they are few (find_index, assoc, casecmp,
   divmod), for a blockless call `id` the list above leaves out. 0 for a name no builtin has,
   or one taking any number, which keeps its splat call. */
/* The counts a name taking any number has arms for: a longer list keeps the splat call */
#define SPLAT_OPEN_COUNTS 3
static int splat_builtin_spec_range(Compiler *c, int id, const char *name, int *lo, int *hi) {
  const NodeTable *nt = c->nt;
  int l, h;
  /* nor is a method of the program's own (a class's `add`) a builtin's:
     its splat call reaches it as before (not on a builtin subclass's
     instance that leaves the name to the builtin) */
  /* (a call marked as Kernel's own function, the else of a send's guard that picks a subclass's def of the name
     (desugar_dynamic_send's dsend_kernel_else), reaches no method of the program's whatever it defines) */
  int kfn = nt_ref(nt, id, "receiver") < 0 && nt_int(nt, id, "kernel_recv", 0);
  /* (...nor a call marked as the builtin's own, a bound Method wrapper's
     call of Kernel.instance_method(:respond_to?) beside a module's def of
     the name) */
  int sub = kfn || nt_int(nt, id, "spl_recv_typed", 0) == 2 || cplan_builtin_call(c, id) || splat_recv_is_builtin_subclass(c, id, name) || splat_recv_nil_own(c, id, name);
  /* the tables are instance methods': a class's (`File.unlink(*paths)`)
     is no row of theirs */
  int r = nt_ref(nt, id, "receiver");
  /* ...but a builtin module's or class's own (Math.sqrt(*a), Integer.sqrt):
     its row in the class methods' table, where no class of the program
     takes the constant's name */
  /* a Kernel function of a few counts (throw, raise, rand, sleep), bare or
     on Kernel (a Method's wrapper calls Kernel.throw): its row is Kernel's in the class methods' table, which the
     instance tables below do not hold, so `throw(*a)` kept its splat and
     the C call took the Array for the tag */
  if ((r < 0 || (nt_is_const_ref_kind(nt_kind(nt, r)) && nt_name_is(nt, r, SYM_KERNEL) && const_recv_core_class(c, r) >= 0)) &&
      ((builtin_kernel_fn_span(name, 0, &l, &h) && h >= 0 && h <= l + 3) || kernel_fn_few_counts(name, &l, &h))) {
    if (r < 0 && !kfn && comp_name_reader_any(c, name)) return 0;
    if (!sub && !an_kernel_fn_own_call(c, id, name) && splat_program_def_owns(c, id, name, l, h)) return 0;
    if (lo) *lo = l;
    if (hi) *hi = h;
    return 1;
  }
  /* a Fiber's or a Thread's raise takes what Kernel's does */
  if (splat_fiber_raise(c, r, name)) {
    if (lo) *lo = 0;
    if (hi) *hi = 3;
    return 1;
  }
  if (r >= 0 && nt_is_const_ref_kind(nt_kind(nt, r))) {
    const char *cn = const_recv_builtin_name(c, r);
    /* (a reopening of the builtin takes the name only where it defines it) */
    int ci = cn ? const_node_class_index(c, r) : -1;
    if (ci >= 0 && (!(is_builtin_reopen(c->classes[ci].name) || is_builtin_module_name(c->classes[ci].name)) || is_new_name(name) ||
                  call_target(c, id, ci, name, CT_CMETHOD, NULL) >= 0)) return 0;
    /* (Process.exit, exit! and abort are Kernel's functions, whose counts no class method's row holds) */
    int kfn_too = cn && sp_streq(cn, "Process") && (is_exit_name(name) || sp_streq(name, "abort")) && kernel_fn_few_counts(name, &l, &h);
    if (!cn || (!kfn_too && !builtin_cmethod_span(cn, name, splat_written_block(nt, id), &l, &h)) || h > l + 3) return 0;
    /* (no method of the name the program defines elsewhere, nor a reader of it, is asked: the constant is the builtin,
       and `def open` in some class left `File.open(*a)` its Array for the path) */
    if (lo) *lo = l;
    if (hi) *hi = h;
    return 1;
  }
  /* ...nor is a reader it declares of the name */
  if (!kfn && !splat_recv_nil_own(c, id, name) && comp_name_reader_any(c, name)) return 0;
  /* (a Method wrapper's own `&__bam_b`, given in the arm it rides in: the counts the name takes with a block,
     `m.call { }` of a Method of reduce taking none) */
  int with_block = splat_bam_block(nt, nt_ref(nt, id, "block"));
  /* (a find with no block is an Enumerator the call with its splat makes: an arm of one count has no form for a boxed
     receiver) */
  if (!with_block && splat_find_name(name)) return 0;
  /* (the probe that makes the tables skips Kernel#display, which writes; one the program has may take any count) */
  if (sp_streq(name, "display") && an_name_binder_free(c, name)) l = 0, h = 1;
  /* (fill takes its value from the block, and then a start and a length or a Range) */
  else if (sp_streq(name, "fill") && nt_kind(nt, nt_ref(nt, id, "block")) == NK_BlockNode) l = 0, h = 2;
  else if (!builtin_name_arity_span(name, with_block, &l, &h)) return 0;
  else if (h < 0 || h > l + SPLAT_OPEN_COUNTS) {
    if (!nt_int(nt, id, "splat_rest_out", 0)) return 0;
    h = l + SPLAT_OPEN_COUNTS;
  }
  if (!sub && splat_program_def_owns(c, id, name, l, h)) return 0;
  if (lo) *lo = l;
  if (hi) *hi = h;
  return 1;
}
/* A name whose call takes a value or a block (`find_index(v)`,
   `find_index { |x| .. }`, `count(v)`, `count { |x| .. }`), never both: a
   value beside a block leaves the block unused. */
/* The String methods that build or edit a String from their arguments and leave a block unused at every count.
   (A runtime-name send's arm keeps the dynamic send's own counts.) */
static int string_edit_ignores_block(const NodeTable *nt, int id, const char *name) {
  if (nt_int(nt, id, "dyn_arm", 0)) return 0;
  static const char *const names[] = { "chomp", "chomp!", "chop", "chop!", "delete!", "delete_prefix", "delete_prefix!",
    "delete_suffix", "delete_suffix!", "squeeze", "squeeze!", "strip", "strip!", "lstrip", "lstrip!", "rstrip",
    "rstrip!", "tr", "tr!", "tr_s", "tr_s!", "center", "ljust", "rjust", "capitalize", "capitalize!", "downcase",
    "downcase!", "upcase", "upcase!", "swapcase", "swapcase!", NULL };
  for (int i = 0; names[i]; i++) if (sp_streq(name, names[i])) return 1;
  return 0;
}
static int splat_value_or_block_name(const char *name) {
  return sp_streq(name, "index") || sp_streq(name, "rindex") || sp_streq(name, "find_index") ||
         sp_streq(name, "count");
}
/* Is the receiver of call id a constant naming a builtin class or module? Not Kernel, whose functions a program's
   method of the name may stand before. */
static int splat_recv_builtin_const(Compiler *c, int id) {
  int r = nt_ref(c->nt, id, "receiver");
  return r >= 0 && nt_is_const_ref_kind(nt_kind(c->nt, r)) && !nt_name_is(c->nt, r, SYM_KERNEL) && const_recv_builtin_name(c, r) != NULL;
}
/* Does call id name the module itself (`Kernel.raise(*a)`), which no singleton method of the program's answers? A def of
   the name in some class of the program is not asked: the call kept its splat for one, and the C call took the Array for
   the class. Nor for a bare one in the main program's body, or in a class where each def of the name is in a class
   neither above nor below it: a module's or a singleton's may join an object this code cannot tell yet, and self of a
   top-level def may be an instance of the class that has one. */
static int splat_class_related(Compiler *c, int a, int b) {
  for (int k = a, n = 0; k >= 0 && k < c->nclasses && n < c->nclasses; k = c->classes[k].parent, n++) if (k == b) return 1;
  return 0;
}
int an_kernel_fn_own_call(Compiler *c, int id, const char *name) {
  int r = nt_ref(c->nt, id, "receiver");
  if (r < 0) {
    const Scope *s = comp_scope_of(c, id);
    int k = s ? s->class_id : -1, lo, hi;
    if (!s || !(builtin_kernel_fn_span(name, 0, &lo, &hi) || kernel_fn_few_counts(name, &lo, &hi)) ||
        call_target(c, id, -1, name, CT_TOP, NULL) >= 0) return 0;
    if (s == &c->scopes[0]) return k < 0;
    if (k < 0 || k >= c->nclasses || s->is_cmethod || comp_class_is_module(c, &c->classes[k]) || c->classes[k].core_slot >= 0 ||
        comp_name_reader_any(c, name)) return 0;
    for (int si = 0; si < c->nscopes; si++) {
      const Scope *d = &c->scopes[si];
      if (!d->name || !sp_streq(d->name, name)) continue;
      int dk = d->class_id;
      if (dk < 0 || dk >= c->nclasses || d->is_cmethod || comp_class_is_module(c, &c->classes[dk]) || c->classes[dk].core_slot >= 0 ||
          !c->classes[dk].name || !(c->classes[dk].name[0] >= 'A' && c->classes[dk].name[0] <= 'Z') || splat_class_related(c, dk, k) || splat_class_related(c, k, dk)) return 0;
    }
    MethodLookup ml = { .def_class = -1 };
    return call_target(c, id, k, name, 0, &ml) < 0 && !ml.unsure && !comp_subclass_answers(c, k, name);
  }
  if ( !nt_is_const_ref_kind(nt_kind(c->nt, r)) || !nt_name_is(c->nt, r, SYM_KERNEL)) return 0;
  int k = const_node_class_index(c, r);
  if (k < 0) return 1;
  MethodLookup ml = { .def_class = -1 };
  return call_target(c, id, k, name, CT_CMETHOD, &ml) < 0 && !ml.unsure;
}
/* An arm of a dynamic send (`public_send(*args)`) on a receiver whose class
   only the run time knows takes the rest of the list into whatever builtin
   its name is: the counts come from CRuby's arity tables, over every class
   with the name, so the arm dispatches on the length as the names above do.
   A name taking any number is dispatched up to a cap, and a longer list
   keeps the splat call (variadic 2, as slice's other counts do): `push`
   with five elements reached the builtin that way before these arms. */
static int splat_dyn_arm_range(Compiler *c, int id, const char *name, int with_block,
                               int *lo, int *hi, int *variadic) {
  if (!nt_int((NodeTable *)c->nt, id, "dyn_arm", 0)) return 0;
  int l, h;
  /* (an arm split again for a builtin class the value may be, `File.open(*a)`: the class method's counts are its own,
     splat_builtin_spec_range; by an instance's method of the name its last arm handed the Array over as the path) */
  if (splat_recv_builtin_const(c, id) && builtin_cmethod_span(const_recv_builtin_name(c, nt_ref(c->nt, id, "receiver")), name, splat_written_block(c->nt, id), &l, &h))
    return 0;
  /* (a receiverless arm of a Kernel function that takes no block, `throw`
     or `exit` behind `send(*args, &b)`, ignores the block as CRuby does:
     the blockless counts are its counts. With a receiver so are they for
     `throw` and `abort`, which no builtin class has a method of and which
     the send reaches as Kernel's: not where the program has the name, or
     undefines it) */
  int bare = nt_ref(c->nt, id, "receiver") < 0;
  int kernels = bare ? with_block : is_diverging_call(name) && kernel_private_method(name) && !an_user_defines_or_reads(c, name) &&
                                    !elab_name_has_undef(c, name);
  if (!(name[0] >= 'A' && name[0] <= 'Z' && builtin_kernel_fn_span(name, with_block, &l, &h)) &&
      !builtin_name_arity_span(name, with_block, &l, &h) &&
      !(kernels && (builtin_kernel_fn_span(name, 0, &l, &h) || kernel_fn_few_counts(name, &l, &h)))) return 0;
  int v = 0;
  /* (a find with no block has an arm for each count: its receiver may be an Array, which raises ArgumentError past one
     argument, or have no find, which raises NoMethodError) */
  if (h < 0 || h > l + 3 || (!with_block && splat_find_name(name))) { h = l + 3; v = 2; }
  if (lo) *lo = l;
  if (hi) *hi = h;
  if (variadic) *variadic = v;
  return 1;
}
/* A node that can be copied into each arm of the dispatch without being
   evaluated more than once, or out of order, in the arm that runs. */
static int splat_leaf_node(NodeTable *nt, int id) {
  switch (nt_kind(nt, id)) {
    case NK_LocalVariableReadNode: case NK_InstanceVariableReadNode:
    case NK_ConstantReadNode: case NK_SelfNode: case NK_SymbolNode:
    case NK_IntegerNode: case NK_FloatNode: case NK_StringNode:
    case NK_NilNode: case NK_TrueNode: case NK_FalseNode:
      return 1;
    default:
      return 0;
  }
}
/* A `**h` of locals that hold a Hash (a method's own `**kw`): building the keywords from them runs no code, which
   no to_hash is asked of, so the operands ahead of them need no hold */
static int kwsplat_hash_locals(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_KeywordHashNode) return 0;
  int n = 0;
  const int *el = nt_arr(nt, id, "elements", &n);
  for (int i = 0; i < n; i++) {
    int v = nt_kind(nt, el[i]) == NK_AssocSplatNode ? nt_ref(nt, el[i], "value") : -1;
    if (v < 0 || nt_kind(nt, v) != NK_LocalVariableReadNode || !ty_is_hash(infer_type(c, v))) return 0;
  }
  return n > 0;
}
/* Is `e`, the operand of a `&`, a read CRuby leaves to the send: a local,
   instance, global or class variable (a block or method parameter, a
   block-local and `_1` among the locals), a constant, a constant path
   whose parent is such a read too (or absent, `::T`) or `self`? Beside
   exactly one `**` operand, CRuby passes the Hash itself and reads it
   after converting such a block operand, so a key its to_proc adds is
   passed; beside a call (`call::T` included), a safe-nav call, the
   implicit `it` or a second `**`, it builds the Hash first. An
   observation of CRuby 4.0, not a rule of the language:
   test/kwsplat_split_block_operand_order has one row for each. */
int blockarg_plain_read(const NodeTable *nt, int e) {
  if (e < 0) return 0;
  switch (nt_kind(nt, e)) {
    case NK_LocalVariableReadNode: return !nt_int(nt, e, "implicit_it", 0);
    case NK_InstanceVariableReadNode: case NK_GlobalVariableReadNode: case NK_ClassVariableReadNode:
    case NK_ConstantReadNode: case NK_SelfNode:
      return 1;
    case NK_ConstantPathNode: {
      /* `::T` and `A::B::T` are reads all the way up; `call::T` is the call's */
      int parent = nt_ref(nt, e, "parent");
      return parent < 0 || blockarg_plain_read(nt, parent);
    }
    default:
      return 0;
  }
}
/* Node builders for the length dispatch's per-class arms below. */
static int sd_call(NodeTable *nt, const char *name, int recv, const int *args, int n) {
  int an = -1;
  if (n > 0) {
    an = nt_new_node(nt, "ArgumentsNode");
    nt_node_set_arr(nt, an, "arguments", args, n);
  }
  int cl = ast_call(nt, recv, name, an);
  nt_node_set_ref(nt, cl, "block", -1);
  return cl;
}
/* The same, for a builtin the desugar asks of a value it built or knows (a
   splat's Array, its length): never a reopened class's own method of the
   name */
void sd_builtin(NodeTable *nt, int cl) {
  nt_mark_builtin_call(nt, cl);
  nt_pass_flag_set(nt, cl, NT_PF_DESUGAR_BUILTIN);   /* typed as the builtin alone (infer_call) */
}
int sd_bcall(NodeTable *nt, const char *name, int recv, const int *args, int n) {
  int cl = sd_call(nt, name, recv, args, n);
  sd_builtin(nt, cl);
  return cl;
}
static int sd_if_n(NodeTable *nt, int pred, const int *then_, int nthen, const int *else_, int nelse) {
  int ts = ast_stmts(nt, then_, nthen);
  int es = ast_stmts(nt, else_, nelse);
  int en = nt_new_node(nt, "ElseNode");
  nt_node_set_ref(nt, en, "statements", es);
  int ifn = nt_new_node(nt, "IfNode");
  nt_node_set_ref(nt, ifn, "predicate", pred);
  nt_node_set_ref(nt, ifn, "statements", ts);
  nt_node_set_ref(nt, ifn, "subsequent", en);
  return ifn;
}
int sd_if(NodeTable *nt, int pred, int then_, int else_) {
  return sd_if_n(nt, pred, &then_, 1, &else_, 1);
}
/* Safe navigation tests the held receiver before evaluating any
   arguments. The nil test must bypass a user-defined nil?. */
int sd_safe_nav(NodeTable *nt, int recv, const int *body, int n) {
  int pred = sd_bcall(nt, "nil?", nt_clone_subtree(nt, recv), NULL, 0);
  int nil = nt_new_node(nt, "NilNode");
  return sd_if_n(nt, pred, &nil, 1, body, n);
}
/* `recv.is_a?(String)`, over a copy of the receiver (a leaf or its temp) */
static int sd_is_string(NodeTable *nt, int recv) {
  int k = ast_const_read(nt, "String");
  return sd_call(nt, "is_a?", nt_clone_subtree(nt, recv), &k, 1);
}

const char *const kwb_rows[][3] = {
  { "lines", "chomp", "FalseNode" }, { "each_line", "chomp", "FalseNode" }, { "readlines", "chomp", "FalseNode" },
  { "readline", "chomp", "FalseNode" }, { "gets", "chomp", "FalseNode" }, { "unpack", "offset", "IntegerNode" },
  { "unpack1", "offset", "IntegerNode" }, { "clone", "freeze", "NilNode" },
  { "read_nonblock", "exception", "TrueNode" }, { "write_nonblock", "exception", "TrueNode" },
  { "recv_nonblock", "exception", "TrueNode" }, { "accept_nonblock", "exception", "TrueNode" },
  { "connect_nonblock", "exception", "TrueNode" }, { "recvfrom_nonblock", "exception", "TrueNode" },
  { "sendmsg_nonblock", "exception", "TrueNode" }, { "recvmsg", "scm_rights", "FalseNode" }, { NULL, NULL, NULL } };
static int kwb_is(const char *a, const char *b) { return a && sp_streq(a, b); }
int kwb_row(const char *name) {
  for (int i = 0; name && kwb_rows[i][0]; i++) if (sp_streq(name, kwb_rows[i][0])) return i;
  return -1;
}
const char *an_builtin_one_keyword(const char *name, const char **default_kind) {
  int row = kwb_row(name);
  if (row < 0) return NULL;
  *default_kind = kwb_rows[row][2];
  return kwb_rows[row][1];
}
int kwb_lv(NodeTable *nt, Scope *sc, const char *nm, int value) {
  if (sc) scope_local_intern(sc, nm);
  int n = nt_new_node(nt, value >= 0 ? "LocalVariableWriteNode" : "LocalVariableReadNode");
  nt_node_set_str(nt, n, "name", nm);
  nt_node_set_int(nt, n, "depth", 0);
  if (value >= 0) nt_node_set_ref(nt, n, "value", value);
  return n;
}
/* Hold `value` in a local, written into pre[] in its turn, and answer a
   read of it: the operand a rewritten call evaluates once and in CRuby's
   order. The local is named for the call and the slot (k < 0: the receiver)
   and interned in `sc` (NULL before the scopes exist: register_locals finds
   the write). */
int sd_hold(Compiler *c, NodeTable *nt, Scope *sc, int id, const char *pfx, int k, int value, int *pre, int *npre) {
  char tn[128];
  if (k < 0) snprintf(tn, sizeof tn, "__%s%s", pfx, comp_node_tag(c, id));
  else snprintf(tn, sizeof tn, "__%s%s_%d", pfx, comp_node_tag(c, id), k);
  pre[(*npre)++] = kwb_lv(nt, sc, tn, value);
  int rd = kwb_lv(nt, NULL, tn, -1);
  /* (the value it holds, for a store into the read that widens what the value reads: iwcu_classify_write) */
  if (value >= 0) nt_node_set_int(nt, rd, "hold_of", value + 1);
  return rd;
}
/* Give call id its own argument list, splats, `**`s, keyword pairs and `&`, over the same operands: the arms of a
   send share theirs, and one rewritten to read a local only it writes would leave the others reading it empty */
static void sd_own_operand_nodes(NodeTable *nt, int id) {
  int an = nt_ref(nt, id, "arguments"), blk = nt_ref(nt, id, "block"), n = 0;
  if (an >= 0) nt_arr(nt, an, "arguments", &n);
  if (n > 0) {
    an = nt_clone_node(nt, an);
    nt_node_set_ref(nt, id, "arguments", an);
    int *own = sp_xmalloc(sizeof(int) * (size_t)n);
    memcpy(own, nt_arr(nt, an, "arguments", &n), sizeof(int) * (size_t)n);
    for (int k = 0; k < n; k++) {
      NodeKind ak = nt_kind(nt, own[k]);
      if (ak != NK_SplatNode && ak != NK_KeywordHashNode) continue;
      own[k] = nt_clone_node(nt, own[k]);
      int en = 0;
      if (ak == NK_KeywordHashNode) nt_arr(nt, own[k], "elements", &en);
      if (!en) continue;
      int *el = sp_xmalloc(sizeof(int) * (size_t)en);
      memcpy(el, nt_arr(nt, own[k], "elements", &en), sizeof(int) * (size_t)en);
      for (int j = 0; j < en; j++) el[j] = nt_clone_node(nt, el[j]);
      nt_node_set_arr(nt, own[k], "elements", el, en);
      free(el);
    }
    nt_node_set_arr(nt, an, "arguments", own, n);
    free(own);
  }
  if (blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode) nt_node_set_ref(nt, id, "block", nt_clone_node(nt, blk));
}
/* Hold the operands of call id that run code in locals, in CRuby's order
   (the arguments, a splat's and a `**`'s conversion, `&`'s to_proc: all
   ahead of the lookup), the writes into pre (at most cap) for the caller
   to run ahead of the call, which then reads the locals: a check that
   stands for the lookup (ver_main_undef_guards) goes between. A keyword
   pair's key is an operand of its own, ahead of its value. A local or
   ivar read ahead of an operand that runs code is held too, as that code
   may change it (as split_kwsplat_calls and the splat dispatch hold
   them), and so is every one where the caller runs code of its own after
   the operands and before the call (SD_HOLD_TAIL: a builtin `new`'s defaults with
   an effect, desugar_builtin_new_init_args); the other leaves
   (splat_leaf_node) stay where they are. A splat
   is held as `[*x]`, a `**` as `{**x}`, a `&` that is no Symbol literal
   as its conversion (`__blk_conv`), or, with SD_HOLD_LEAF_BLOCK, left in
   place where it hands on a leaf (a step that only needs what runs code
   held: the method_missing reason). Answers how many writes, in *prep
   (malloc'd, with room for one statement more), -1 for an operand form it
   does not hold (`...`). flags: SD_HOLD_TAIL, SD_HOLD_LEAF_BLOCK */
int sd_hold_call_operands(Compiler *c, int id, int **prep, int flags) {
  NodeTable *nt = (NodeTable *)c->nt;
  Scope *sc = comp_scope_of(c, id);
  int an = nt_ref(nt, id, "arguments"), n = 0, blk = nt_ref(nt, id, "block"), npre = 0, cap = 1;
  const int *av0 = an >= 0 ? nt_arr(nt, an, "arguments", &n) : NULL;
  for (int k = 0; k < n; k++) {
    int en = 0;
    if (nt_kind(nt, av0[k]) == NK_KeywordHashNode) nt_arr(nt, av0[k], "elements", &en);
    cap += en ? en : 1;
  }
  int *slot = sp_xmalloc(sizeof(int) * (size_t)cap), ns = 0, last = -1, *pre = sp_xmalloc(sizeof(int) * (size_t)(2 * cap + 1));   /* (the nodes whose value is held, in order; a pair's key and value) */
  *prep = pre;
  for (int k = 0; k < n; k++) {
    NodeKind ak = nt_kind(nt, av0[k]);
    if (ak == NK_ForwardingArgumentsNode) { free(slot); return -1; }
    if (ak != NK_KeywordHashNode) { slot[ns++] = av0[k]; continue; }
    int en = 0;
    const int *el = nt_arr(nt, av0[k], "elements", &en);
    for (int j = 0; j < en; j++) {
      slot[ns++] = el[j];
    }
  }
  int bexp = blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -1;
  if (bexp >= 0 && nt_kind(nt, bexp) != NK_SymbolNode && !((flags & SD_HOLD_LEAF_BLOCK) && splat_leaf_node(nt, bexp))) slot[ns++] = blk;
  /* (operands in CRuby's order: 2k is slot k's key, 2k+1 its value or itself) */
  for (int k = 0; k < ns; k++) {
    NodeKind sk = nt_kind(nt, slot[k]);
    int v = sk == NK_AssocNode ? nt_ref(nt, slot[k], "value") : slot[k];
    if (sk == NK_AssocNode && !splat_leaf_node(nt, nt_ref(nt, slot[k], "key"))) last = 2 * k;
    if (sk == NK_SplatNode || sk == NK_AssocSplatNode || sk == NK_BlockArgumentNode || !splat_leaf_node(nt, v)) last = 2 * k + 1;
  }
  if (flags & SD_HOLD_TAIL) last = 2 * ns;
  for (int k = 0; k < ns; k++) {
    NodeKind sk = nt_kind(nt, slot[k]);
    if (sk == NK_SplatNode || sk == NK_AssocSplatNode || sk == NK_BlockArgumentNode) {
      const char *f = sk == NK_AssocSplatNode ? "value" : "expression";
      int x = nt_ref(nt, slot[k], f), conv;
      if (x < 0) continue;   /* (an anonymous `*`, `**` or `&`: the method's own, passed on) */
      if (sk == NK_BlockArgumentNode) {
        conv = sd_bcall(nt, "__blk_conv", -1, &x, 1);
        c->uses_blk_conv = 1;
      }
      else {
        int w = nt_new_node(nt, sk == NK_SplatNode ? "SplatNode" : "AssocSplatNode");
        nt_node_set_ref(nt, w, f, x);
        conv = nt_new_node(nt, sk == NK_SplatNode ? "ArrayNode" : "HashNode");
        nt_node_set_arr(nt, conv, "elements", &w, 1);
      }
      nt_node_set_ref(nt, slot[k], f, sd_hold(c, nt, sc, id, "ugo", k, conv, pre, &npre));
      continue;
    }
    if (sk == NK_AssocNode) {
      int key = nt_ref(nt, slot[k], "key");
      NodeKind kk = nt_kind(nt, key);
      if (!splat_leaf_node(nt, key) || (2 * k < last && (nt_is_lvar_or_ivar_read_kind(kk) || nt_is_const_ref_kind(kk))))
        nt_node_set_ref(nt, slot[k], "key", sd_hold(c, nt, sc, id, "ugk", k, key, pre, &npre));
    }
    int v = sk == NK_AssocNode ? nt_ref(nt, slot[k], "value") : slot[k];
    NodeKind vk = nt_kind(nt, v);
    if (splat_leaf_node(nt, v) && !(2 * k + 1 < last && (nt_is_lvar_or_ivar_read_kind(vk) || nt_is_const_ref_kind(vk)))) continue;
    int r = sd_hold(c, nt, sc, id, "ugo", k, v, pre, &npre);
    if (sk == NK_AssocNode) nt_node_set_ref(nt, slot[k], "value", r);
    else nt_replace_child(nt, an, v, r);
  }
  free(slot);
  return npre;
}
/* An operand of a call that runs no code (sd_hold_call_all): a leaf, a keyword pair of leaves, or a splat, a `**` or
   a `&` of one (the method's own `*`, `**`, `&` and `...` too) */
int sd_quiet_operand(NodeTable *nt, int a) {
  NodeKind k = nt_kind(nt, a);
  if (k == NK_ForwardingArgumentsNode) return 1;
  if (k == NK_SplatNode || k == NK_BlockArgumentNode || k == NK_AssocSplatNode) {
    int x = nt_ref(nt, a, k == NK_AssocSplatNode ? "value" : "expression");
    return x < 0 || splat_leaf_node(nt, x);
  }
  if (k == NK_AssocNode) return splat_leaf_node(nt, nt_ref(nt, a, "key")) && splat_leaf_node(nt, nt_ref(nt, a, "value"));
  if (k != NK_KeywordHashNode) return splat_leaf_node(nt, a);
  int en = 0;
  const int *el = nt_arr(nt, a, "elements", &en);
  for (int j = 0; j < en; j++) if (!sd_quiet_operand(nt, el[j])) return 0;
  return 1;
}
/* ...and call id's receiver ahead of them, where the receiver or an operand runs code: for a step that comes after
   all of them and before the lookup, which the caller puts after the writes (the method_missing reason,
   desugar_method_missing_why). 0 where none runs code, with room in *prep for one statement; -1 for `...` */
static int sd_hold_call_prefix(Compiler *c, int id, int **prep, int discard, int own) {
  NodeTable *nt = (NodeTable *)c->nt;
  int r = nt_ref(nt, id, "receiver"), an = nt_ref(nt, id, "arguments"), blk = nt_ref(nt, id, "block"), n = 0;
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &n) : NULL;
  /* (a class the compiler named as the receiver, mm_below_pick: no lookup of the program's) */
  int made = r >= 0 && nt_int(nt, r, "made_class", 0);
  int quiet = !discard && (r < 0 || made || splat_leaf_node(nt, r));
  for (int k = 0; k < n && quiet; k++) quiet = sd_quiet_operand(nt, av[k]);
  if (quiet && blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode) quiet = sd_quiet_operand(nt, blk);
  if (quiet) {
    *prep = sp_xmalloc(sizeof(int));
    return 0;
  }
  if (own) sd_own_operand_nodes(nt, id);
  int np = sd_hold_call_operands(c, id, prep, discard ? SD_HOLD_TAIL : SD_HOLD_LEAF_BLOCK);
  if (np < 0 || r < 0 || made || nt_kind(nt, r) == NK_SelfNode) return np;
  int *pre = sp_xrealloc(*prep, sizeof(int) * (size_t)(np + 2)), one = 0;
  memmove(pre + 1, pre, sizeof(int) * (size_t)np);
  nt_node_set_ref(nt, id, "receiver", sd_hold(c, nt, comp_scope_of(c, id), id, "ugr", -1, r, pre, &one));
  *prep = pre;
  return np + 1;
}
int sd_hold_call_all(Compiler *c, int id, int **prep) {
  return sd_hold_call_prefix(c, id, prep, 0, 0);
}
/* See analyze_internal.h */
int sd_hold_call_own(Compiler *c, int id, int **prep) {
  return sd_hold_call_prefix(c, id, prep, 0, 1);
}
/* When a rewrite removes the call, no later operand read can trigger a
   constant lookup or convert the block. Evaluate both in the prefix. */
int sd_hold_discarded_call(Compiler *c, int id, int **prep) {
  return sd_hold_call_prefix(c, id, prep, 1, 0);
}
static int kwb_const(NodeTable *nt, const char *name) {
  int k = ast_const_read(nt, name);
  return k;
}
static int kwb_seq(NodeTable *nt, const int *st, int n) {
  int s = ast_stmts(nt, st, n);
  int p = ast_paren(nt, s);
  return p;
}
/* Kernel's raise of `cls`, whatever raise the program defines */
static int kwb_raise(NodeTable *nt, const char *cls, int msg) {
  int ra[2] = { kwb_const(nt, cls), msg };
  int r = sd_call(nt, "raise", -1, ra, 2);
  nt_node_set_int(nt, r, "kernel_recv", 1);
  nt_mark_builtin_call(nt, r);
  return r;
}
/* The Hash of the `**` operand in local hn: nil is none, and an answer of
   to_hash that is no Hash is CRuby's TypeError */
static int kwb_conv(NodeTable *nt, Scope *sc, const char *hn) {
  int hc = kwb_const(nt, "Hash"), eh = nt_new_node(nt, "HashNode"), hc2 = kwb_const(nt, "Hash");
  nt_node_set_arr(nt, eh, "elements", NULL, 0);
  char tn[40];
  snprintf(tn, sizeof tn, "%st", hn);
  int cn = sd_bcall(nt, "to_s", sd_bcall(nt, "class", kwb_lv(nt, sc, hn, -1), NULL, 0), NULL, 0);
  /* (CRuby 4.0's wording, as the `{**x}` of a Hash literal words it here) */
  int cn2 = nt_clone_subtree(nt, cn), into = nt_new_frozen_str_like(nt, -1, " to Hash ("), gives = nt_new_frozen_str_like(nt, -1, "#to_hash gives ");
  int got = sd_bcall(nt, "to_s", sd_bcall(nt, "class", kwb_lv(nt, sc, tn, -1), NULL, 0), NULL, 0);
  int end = nt_new_frozen_str_like(nt, -1, ")"), msg = nt_new_frozen_str_like(nt, -1, "can't convert ");
  int parts[6] = { cn, into, cn2, gives, got, end };
  for (int i = 0; i < 6; i++) msg = sd_bcall(nt, "+", msg, &parts[i], 1);
  int st[2] = { kwb_lv(nt, sc, tn, sd_call(nt, "to_hash", kwb_lv(nt, sc, hn, -1), NULL, 0)),
                sd_if(nt, sd_bcall(nt, "is_a?", kwb_lv(nt, sc, tn, -1), &hc2, 1), kwb_lv(nt, sc, tn, -1), kwb_raise(nt, "TypeError", msg)) };
  return sd_if(nt, sd_bcall(nt, "nil?", kwb_lv(nt, sc, hn, -1), NULL, 0), eh,
               sd_if(nt, sd_bcall(nt, "is_a?", kwb_lv(nt, sc, hn, -1), &hc, 1), kwb_lv(nt, sc, hn, -1), kwb_seq(nt, st, 2)));
}
int kwb_reject(NodeTable *nt, Scope *sc, const char *xn) {
  int one = nt_new_node(nt, "IntegerNode");
  nt_node_set_int(nt, one, "value", 1);
  int pl = sd_if(nt, sd_bcall(nt, ">", sd_bcall(nt, "size", kwb_lv(nt, sc, xn, -1), NULL, 0), &one, 1),
                 nt_new_frozen_str_like(nt, -1, "s"), nt_new_frozen_str_like(nt, -1, ""));
  /* (the operands of the message `+` builds and of its trims: read, never handed out) */
  int lb = nt_new_frozen_str_like(nt, -1, "["), rb = nt_new_frozen_str_like(nt, -1, "]"), co = nt_new_frozen_str_like(nt, -1, ": ");
  int ls = sd_bcall(nt, "delete_suffix", sd_bcall(nt, "delete_prefix", sd_bcall(nt, "inspect", kwb_lv(nt, sc, xn, -1),
                                                                                 NULL, 0), &lb, 1), &rb, 1);
  int msg = sd_bcall(nt, "+", sd_bcall(nt, "+", sd_bcall(nt, "+", nt_new_frozen_str_like(nt, -1, "unknown keyword"), &pl, 1), &co, 1),
                     &ls, 1);
  return sd_if(nt, sd_bcall(nt, "empty?", kwb_lv(nt, sc, xn, -1), NULL, 0), nt_new_node(nt, "NilNode"),
               kwb_raise(nt, "ArgumentError", msg));
}
/* The one keyword `key` (`dflt` the node kind of its default) a builtin takes, out of the `**h` that passes it:
   `key: (hn = h; vn = hn's conversion; kn = vn.keys; xn = kn - [key]; xn empty or the unknown keyword raises;
   kn.include?(key) ? vn[key] : default)`, run in the keyword's place. Its calls are the builtin's (sd_bcall): CRuby binds
   the keyword without calling the program's methods, the operand's to_hash alone (`[]` is read only for a key the Hash
   holds, so its default is not; a builtin-only `fetch` on a boxed Hash has no arm). */
int kwb_explicit_split(NodeTable *nt, const char *kname, const char *dflt, int h, Scope *sc, int *pre, int copy) {
  char hn[32], vn[32], xn[32], kn[32];
  snprintf(hn, sizeof hn, "__kwbh%d", nt->count);
  snprintf(vn, sizeof vn, "__kwbv%d", nt->count);
  snprintf(xn, sizeof xn, "__kwbx%d", nt->count);
  snprintf(kn, sizeof kn, "__kwbk%d", nt->count);
  int key = ast_sym(nt, kname);
  int conv = kwb_conv(nt, sc, hn);
  /* A computed block sees a snapshot. Validate to_hash first:
     a nil answer is an error even though a bare **nil is empty. */
  if (copy) {
    int spread = nt_new_node(nt, "AssocSplatNode");
    nt_node_set_ref(nt, spread, "value", conv);
    conv = nt_new_node(nt, "HashNode");
    nt_node_set_arr(nt, conv, "elements", &spread, 1);
  }
  int ka = nt_new_node(nt, "ArrayNode"), kc = nt_clone_subtree(nt, key);
  nt_node_set_arr(nt, ka, "elements", &kc, 1);
  int kk = nt_clone_subtree(nt, key), ki = nt_clone_subtree(nt, key), dv = nt_new_node(nt, dflt);
  if (nt_kind(nt, dv) == NK_IntegerNode) nt_node_set_int(nt, dv, "value", 0);
  int st[6] = { kwb_lv(nt, sc, hn, nt_clone_subtree(nt, h)), kwb_lv(nt, sc, vn, conv),
                kwb_lv(nt, sc, kn, sd_bcall(nt, "keys", kwb_lv(nt, sc, vn, -1), NULL, 0)),
                kwb_lv(nt, sc, xn, sd_bcall(nt, "-", kwb_lv(nt, sc, kn, -1), &ka, 1)),
                kwb_reject(nt, sc, xn),
                sd_if(nt, sd_bcall(nt, "include?", kwb_lv(nt, sc, kn, -1), &kk, 1), sd_bcall(nt, "[]", kwb_lv(nt, sc, vn, -1), &ki, 1), dv) };
  int as = nt_new_node(nt, "AssocNode");
  nt_node_set_ref(nt, as, "key", key);
  if (pre) {
    pre[0] = st[0];
    pre[1] = st[1];
  }
  nt_node_set_ref(nt, as, "value", pre ? kwb_seq(nt, st + 2, 4) : kwb_seq(nt, st, 6));
  int kh = nt_new_node(nt, "KeywordHashNode");
  nt_node_set_arr(nt, kh, "elements", &as, 1);
  return kh;
}
int kwb_explicit(NodeTable *nt, const char *kname, const char *dflt, int h, Scope *sc) {
  return kwb_explicit_split(nt, kname, dflt, h, sc, NULL, 0);
}
/* Kernel's numeric conversions with a keyword other than a literal
   `exception: false`, which their arms read: the operands run in order, and
   the keyword's value picks the arm,

     (a = x; e = v
      e.equal?(true) ? Integer(a) : e.equal?(false) ? Integer(a, exception: false) :
        raise(ArgumentError, "expected true or false as exception: " + e.inspect))

   an unknown keyword raising where v is read (kwb_explicit). A literal
   `exception: true` is the call without it. Two operands of Rational or
   Complex have no nil-answering arm: theirs is the strict form, a failed
   conversion rescued (conv_soft_pair). */
static int conv_soft_pair(NodeTable *nt, int strict, int complex, const int *args) {
  /* (Complex reads its operands as CRuby 4.0 does: a nil operand, or an
     imaginary part that is neither a Numeric nor a String, is its nil, and a
     real part that is no number raises TypeError with exception: false too,
     `Complex(true, 1)`; so the rescue takes ArgumentError alone) */
  int ex[2] = { kwb_const(nt, "ArgumentError"), kwb_const(nt, "TypeError") }, nil = nt_new_node(nt, "NilNode");
  int rs = nt_new_node(nt, "RescueNode"), bg = nt_new_node(nt, "BeginNode");
  nt_node_set_arr(nt, rs, "exceptions", ex, complex ? 1 : 2);
  nt_node_set_ref(nt, rs, "statements", ast_stmts(nt, &nil, 1));
  nt_node_set_ref(nt, bg, "statements", ast_stmts(nt, &strict, 1));
  nt_node_set_ref(nt, bg, "rescue_clause", rs);
  if (!complex) return bg;
  int either = nt_new_node(nt, "OrNode");
  nt_node_set_ref(nt, either, "left", sd_bcall(nt, "nil?", nt_clone_subtree(nt, args[0]), NULL, 0));
  nt_node_set_ref(nt, either, "right", sd_bcall(nt, "nil?", nt_clone_subtree(nt, args[1]), NULL, 0));
  int num = kwb_const(nt, "Numeric"), str = kwb_const(nt, "String");
  int known = nt_new_node(nt, "OrNode");
  nt_node_set_ref(nt, known, "left", sd_bcall(nt, "is_a?", nt_clone_subtree(nt, args[1]), &num, 1));
  nt_node_set_ref(nt, known, "right", sd_bcall(nt, "is_a?", nt_clone_subtree(nt, args[1]), &str, 1));
  int any = nt_new_node(nt, "OrNode");
  nt_node_set_ref(nt, any, "left", either);
  nt_node_set_ref(nt, any, "right", sd_bcall(nt, "!", known, NULL, 0));
  return sd_if(nt, any, nt_new_node(nt, "NilNode"), bg);
}
static int splat_own_block_param(NodeTable *nt, int id);
/* See analyze_internal.h. */
int conv_block_unused(Compiler *c, int id) {
  int blk = nt_ref(c->nt, id, "block");
  return blk < 0 || (splat_own_block_param((NodeTable *)c->nt, id) && !splat_blk_other_local(c, id, blk));
}
int desugar_conv_keywords(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  static const char *const names[] = { "Integer", "Float", "Rational", "Complex", NULL };
  int *calls, ncalls = an_calls_named_any(c, names, nt->count, &calls), changed = 0;
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    if (nt_kind(nt, id) != NK_CallNode || nt_ref(nt, id, "receiver") >= 0) continue;
    /* (a public_send raises for the private method, but not Kernel's own) */
    if (nt_vis_enforce(nt, id) && !nt_int(nt, id, "kernel_recv", 0) && !cplan_builtin_call(c, id)) continue;
    if (!conv_block_unused(c, id)) continue;
    char name[16];
    snprintf(name, sizeof name, "%s", nt_str(nt, id, "name"));
    /* (a program's own conversion binds its own keywords) */
    if (an_scopes_named_first(c, name) >= 1 && cplan_user_fresh(c, id).mi >= 0) continue;
    int an = nt_ref(nt, id, "arguments"), n = 0, en = 0, args[4], kw[4];
    const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &n) : NULL;
    if (n < 2 || n > 3 || nt_kind(nt, av[n - 1]) != NK_KeywordHashNode || nt_argv_has_splat(nt, av, n)) continue;
    nt_node_set_ref(nt, id, "block", -1);   /* (the method's own `&b`: a conversion calls no block) */
    for (int i = 0; i < n; i++) args[i] = av[i];
    const int *el = nt_arr(nt, args[n - 1], "elements", &en);
    int k0 = en == 1 && nt_kind(nt, el[0]) == NK_AssocNode ? nt_ref(nt, el[0], "key") : -1, v = -1;
    if (k0 >= 0 && nt_kind(nt, k0) == NK_SymbolNode && kwb_is(nt_str(nt, k0, "value"), "exception")) {
      v = nt_ref(nt, el[0], "value");
      if (nt_kind(nt, v) == NK_FalseNode && (n == 2 || kwb_is(name, "Integer") || kwb_is(name, "Float"))) continue;
    }
    if (en == 0 || nt_kind(nt, v) == NK_TrueNode) {
      nt_node_set_arr(nt, an, "arguments", args, n - 1);
      changed = 1;
      continue;
    }
    int base = nt->count, pre[8], npre = 0, pos = n - 1;
    Scope *sc = comp_scope_of(c, id);
    if (v < 0) {
      int h = -1;
      if (en == 1 && nt_kind(nt, el[0]) == NK_AssocSplatNode) h = nt_ref(nt, el[0], "value");
      if (h < 0) { h = nt_new_node(nt, "HashNode"); nt_node_set_arr(nt, h, "elements", nt_arr(nt, args[n - 1], "elements", &en), en); }
      int kh = kwb_explicit(nt, "exception", "TrueNode", h, sc);
      v = nt_ref(nt, nt_arr(nt, kh, "elements", &en)[0], "value");
    }
    for (int i = 0; i < pos; i++) args[i] = sd_hold(c, nt, sc, id, "cva", i, args[i], pre, &npre);
    int e = sd_hold(c, nt, sc, id, "cve", -1, v, pre, &npre);
    for (int i = 0; i < pos; i++) kw[i] = nt_clone_subtree(nt, args[i]);
    int as = nt_new_node(nt, "AssocNode"), kh = nt_new_node(nt, "KeywordHashNode");
    nt_node_set_ref(nt, as, "key", ast_sym(nt, "exception"));
    nt_node_set_ref(nt, as, "value", nt_new_node(nt, "FalseNode"));
    nt_node_set_arr(nt, kh, "elements", &as, 1);
    kw[pos] = kh;
    int insp = sd_bcall(nt, "inspect", nt_clone_subtree(nt, e), NULL, 0);
    int bad = kwb_raise(nt, "ArgumentError",
                        sd_bcall(nt, "+", nt_new_frozen_str_like(nt, -1, "expected true or false as exception: "), &insp, 1));
    int pair = pos == 2 && !kwb_is(name, "Integer") && !kwb_is(name, "Float");
    int strict = sd_call(nt, name, -1, args, pos), soft = sd_call(nt, name, -1, kw, pair ? pos : pos + 1);
    if (nt_int(nt, id, "kernel_recv", 0)) { nt_node_set_int(nt, strict, "kernel_recv", 1); nt_node_set_int(nt, soft, "kernel_recv", 1); }
    if (cplan_builtin_call(c, id)) { nt_mark_builtin_call(nt, strict); nt_mark_builtin_call(nt, soft); }   /* (`Kernel.Integer(x, **k)`) */
    if (pair) soft = conv_soft_pair(nt, soft, kwb_is(name, "Complex"), args);
    int tn = nt_new_node(nt, "TrueNode"), fn = nt_new_node(nt, "FalseNode");
    pre[npre++] = sd_if(nt, sd_bcall(nt, "equal?", nt_clone_subtree(nt, e), &tn, 1), strict,
                        sd_if(nt, sd_bcall(nt, "equal?", e, &fn, 1), soft, bad));
    nt_node_set_type(nt, id, "ParenthesesNode");
    nt_node_set_ref(nt, id, "body", ast_stmts(nt, pre, npre));
    nt_node_set_ref(nt, id, "arguments", -1);
    comp_stamp_scope_from(c, base, id);
    changed = 1;
  }
  free(calls);
  return changed;
}
/* The argument of a pinned builtin reached from a versioned fallback.
   Its keyword rest follows the same binding as a written **hash. */
int an_builtin_keyword_hash(NodeTable *nt, const char *name, int hash) {
  const char *dflt, *key = an_builtin_one_keyword(name, &dflt);
  return key ? kwb_explicit(nt, key, dflt, hash, NULL) : -1;
}
/* A literal keyword hash naming a key the builtin does not take, as the Hash
   kwb_explicit checks: its values run in order and the call raises CRuby's
   `unknown keyword(s)`, as a `**` operand holding that key does. Before, the
   arm read the key it knows and the call answered as if the others were not
   there. A hash of the key the method takes, or one with a `**` or a key
   that is no Symbol, stays as it is (-1). So do the line readers: IO's gets,
   each_line and readlines accept a keyword they do not take, and
   File.readlines takes the open options (`encoding:`, `mode:`) too. The
   *_nonblock calls take `exception:` alone. */
static int kwb_unknown_literal(NodeTable *nt, int row, int kh) {
  const char *m = kwb_rows[row][0];
  if (!kwb_is(m, "unpack") && !kwb_is(m, "unpack1") && !kwb_is(m, "lines") && !kwb_is(m, "clone") &&
      !kwb_is(m, "read_nonblock") && !kwb_is(m, "write_nonblock") && !kwb_is(m, "recv_nonblock") &&
      !kwb_is(m, "accept_nonblock") && !kwb_is(m, "connect_nonblock") &&
      !kwb_is(m, "recvfrom_nonblock") && !kwb_is(m, "sendmsg_nonblock") && !kwb_is(m, "recvmsg")) return -1;
  int en = 0;
  const int *el = nt_arr(nt, kh, "elements", &en);
  if (en < 1) return -1;
  int unknown = 0;
  for (int i = 0; i < en; i++) {
    /* (a `**` beside another element: its keys are read with the rest as the call runs) */
    if (en > 1 && nt_kind(nt, el[i]) == NK_AssocSplatNode && nt_ref(nt, el[i], "value") >= 0) { unknown = 1; continue; }
    int key = nt_kind(nt, el[i]) == NK_AssocNode ? nt_ref(nt, el[i], "key") : -1;
    if (key < 0 || nt_kind(nt, key) != NK_SymbolNode) return -1;
    if (!kwb_is(nt_str(nt, key, "value"), kwb_rows[row][1])) unknown = 1;
  }
  if (!unknown) return -1;
  int h = nt_new_node(nt, "HashNode");
  nt_node_set_arr(nt, h, "elements", el, en);
  return h;
}
/* Split `call` (`x.clone(freeze: v)`) into the sequence that checks the keyword. The sequence is
   built of clones and new nodes and swapped into the call's place; the call itself, with every node
   under it, is at the id this answers (-1: not split). */
static int kwb_clone_split(Compiler *c, int call, Scope *sc) {
  NodeTable *nt = (NodeTable *)c->nt;
  int an = nt_ref(nt, call, "arguments"), n = 0, en = 0;
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &n) : NULL;
  if (!kwb_is(nt_str(nt, call, "name"), "clone") || n != 1 || nt_kind(nt, av[0]) != NK_KeywordHashNode) return -1;
  const int *el = nt_arr(nt, av[0], "elements", &en);
  if (en != 1 || nt_kind(nt, el[0]) != NK_AssocNode) return -1;
  int key = nt_ref(nt, el[0], "key"), v = nt_ref(nt, el[0], "value");
  NodeKind vk = nt_kind(nt, v);
  if (nt_kind(nt, key) != NK_SymbolNode || !kwb_is(nt_str(nt, key, "value"), "freeze")) return -1;
  if (vk == NK_TrueNode || vk == NK_FalseNode || vk == NK_NilNode) return -1;
  char rn[32], vn[32];
  snprintf(rn, sizeof rn, "__kwcr%d", nt->count);
  snprintf(vn, sizeof vn, "__kwcv%d", nt->count);
  int rcv = nt_ref(nt, call, "receiver"), st[3], ns = 0;
  NodeKind rk = rcv >= 0 ? nt_kind(nt, rcv) : NK_SelfNode;
  int sn = nt_safe_nav(nt, call);
  int bind = rcv >= 0 && (sn || (rk != NK_SelfNode && rk != NK_ConstantReadNode &&
                                 (subtree_has_side_effect(c, v) ||
                                  (!nt_is_lvar_or_ivar_read_kind(rk)))));
  if (bind) st[ns++] = kwb_lv(nt, sc, rn, nt_clone_subtree(nt, rcv));
  int vs = kwb_lv(nt, sc, vn, nt_clone_subtree(nt, v));
  if (!sn) st[ns++] = vs;
  int bare = nt_clone_subtree(nt, call), arms[2];
  nt_node_set_ref(nt, bare, "arguments", -1);
  if (bind) nt_node_set_ref(nt, bare, "receiver", kwb_lv(nt, sc, rn, -1));
  for (int i = 0; i < 2; i++) {
    arms[i] = nt_clone_subtree(nt, call);
    int m = 0, e2n = 0;
    int kh = nt_call_args(nt, arms[i], &m)[0];
    int as = nt_arr(nt, kh, "elements", &e2n)[0];
    int lit = nt_new_node(nt, i ? "FalseNode" : "TrueNode");
    nt_node_set_ref(nt, as, "value", lit);
    if (bind) nt_node_set_ref(nt, arms[i], "receiver", kwb_lv(nt, sc, rn, -1));
  }
  int v1 = kwb_lv(nt, sc, vn, -1), v2 = kwb_lv(nt, sc, vn, -1);
  int cn = sd_call(nt, "to_s", sd_call(nt, "class", kwb_lv(nt, sc, vn, -1), NULL, 0), NULL, 0);
  int ra[2] = { kwb_const(nt, "ArgumentError"), sd_call(nt, "+", nt_new_frozen_str_like(nt, -1, "unexpected value for freeze: "), &cn, 1) };
  int rz = sd_call(nt, "raise", -1, ra, 2);
  /* (the option is true or false itself: no value's own == is asked) */
  int ch = sd_if(nt, sd_call(nt, "nil?", kwb_lv(nt, sc, vn, -1), NULL, 0), bare,
                 sd_if(nt, sd_bcall(nt, "equal?", nt_new_node(nt, "TrueNode"), &v1, 1), arms[0],
                       sd_if(nt, sd_bcall(nt, "equal?", nt_new_node(nt, "FalseNode"), &v2, 1), arms[1], rz)));
  if (sn) {
    int g[2] = { vs, ch };
    ch = sd_if(nt, sd_call(nt, "nil?", kwb_lv(nt, sc, rn, -1), NULL, 0), nt_new_node(nt, "NilNode"), kwb_seq(nt, g, 2));
  }
  st[ns++] = ch;
  int seq = kwb_seq(nt, st, ns);
  elab_swap_nodes(c, call, seq);
  return seq;
}
/* A super lowered to `self.clone(freeze: v)`, a v that is no literal: the sequence desugar_builtin_kwsplat, which ran
   ahead of the lowering, checks a written call's keyword with */
void super_clone_keyword(Compiler *c, int id) {
  int n0 = c->nt->count, orphan = kwb_clone_split(c, id, comp_scope_of(c, id));
  comp_stamp_scope_from(c, n0, id);
  if (orphan >= 0) nt_subtree_blank((NodeTable *)c->nt, orphan);
}
static const char *const kwo_rows[][3] = {
  { "step", "by", "to" }, { "sample", "random", NULL }, { "shuffle", "random", NULL },
  { "shuffle!", "random", NULL }, { NULL, NULL, NULL } };
static int kwo_row(const char *name) {
  for (int i = 0; name && kwo_rows[i][0]; i++) if (sp_streq(name, kwo_rows[i][0])) return i;
  return -1;
}
static int kwo_sym(NodeTable *nt, const char *s) {
  int k = ast_sym(nt, s);
  return k;
}
static int kwo_tree(NodeTable *nt, int call, const char *const *row, int i, int mask, const char *vn, Scope *sc) {
  if (i < 2 && row[i + 1]) {
    int k = kwo_sym(nt, row[i + 1]);
    /* (the builtin keys, whatever a reopened Hash#key? answers) */
    return sd_if(nt, sd_bcall(nt, "include?", sd_bcall(nt, "keys", kwb_lv(nt, sc, vn, -1), NULL, 0), &k, 1),
                 kwo_tree(nt, call, row, i + 1, mask | 1 << i, vn, sc), kwo_tree(nt, call, row, i + 1, mask, vn, sc));
  }
  int cl = nt_clone_subtree(nt, call), an = nt_ref(nt, cl, "arguments"), n = 0, m = 0, ne = 0, args[16], el[2];
  const int *av = nt_arr(nt, an, "arguments", &n);
  for (int j = 0; j + 1 < n; j++) args[m++] = av[j];
  for (int j = 0; j < 2; j++) {
    if (!(mask & 1 << j)) continue;
    int ix = kwo_sym(nt, row[j + 1]);
    el[ne] = nt_new_node(nt, "AssocNode");
    nt_node_set_ref(nt, el[ne], "key", kwo_sym(nt, row[j + 1]));
    nt_node_set_ref(nt, el[ne++], "value", sd_bcall(nt, "[]", kwb_lv(nt, sc, vn, -1), &ix, 1));
  }
  if (ne) { args[m] = nt_new_node(nt, "KeywordHashNode"); nt_node_set_arr(nt, args[m++], "elements", el, ne); }
  if (m) nt_node_set_arr(nt, an, "arguments", args, m);
  else nt_node_set_ref(nt, cl, "arguments", -1);
  return cl;
}
/* The positional counts a split call takes, CRuby's message's spelling of
   them included (`exp`), which it checks after converting the `**` operand
   and before binding its keys. */
typedef struct { int lo, hi; const char *exp; } KwArity;
/* `raise ArgumentError, "wrong number of arguments (given <given>, expected <exp>)"`;
   `given` is a node, or -1 with the count in `n`. */
int kwo_arity_raise(NodeTable *nt, int given, int n, const char *exp) {
  char msg[96];
  int text;
  if (given < 0) {
    snprintf(msg, sizeof msg, "wrong number of arguments (given %d, expected %s)", n, exp);
    text = nt_new_frozen_str_like(nt, -1, msg);
  }
  else {
    snprintf(msg, sizeof msg, ", expected %s)", exp);
    int gs = sd_call(nt, "to_s", given, NULL, 0), tail = nt_new_frozen_str_like(nt, -1, msg);
    text = sd_bcall(nt, "+", sd_bcall(nt, "+", nt_new_frozen_str_like(nt, -1, "wrong number of arguments (given "), &gs, 1),
                    &tail, 1);
  }
  int ra[2] = { kwb_const(nt, "ArgumentError"), text };
  return sd_call(nt, "raise", -1, ra, 2);
}
/* The same for `x.step(1, **h)` and the builtins that take `by:`, `to:` or
   `random:`, and Time's keyword constructors (`ar`: their counts). */
static int kwb_optional_split(Compiler *c, int call, const char *const *row, const KwArity *ar, Scope *sc) {
  NodeTable *nt = (NodeTable *)c->nt;
  int an = nt_ref(nt, call, "arguments"), n = 0, en = 0;
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &n) : NULL;
  if (n < 1 || n > 16 || nt_argv_kwh(nt, av, n) < 0) return -1;
  const int *el = nt_arr(nt, av[n - 1], "elements", &en);
  int h = en == 1 && nt_kind(nt, el[0]) == NK_AssocSplatNode ? nt_ref(nt, el[0], "value") : -1;
  if (h < 0) return -1;
  int args[16];
  for (int i = 0; i < n; i++) args[i] = av[i];
  char hn[32], vn[32], xn[32], rn[32];
  snprintf(hn, sizeof hn, "__kwoh%d", nt->count);
  snprintf(vn, sizeof vn, "__kwov%d", nt->count);
  snprintf(xn, sizeof xn, "__kwox%d", nt->count);
  snprintf(rn, sizeof rn, "__kwor%d", nt->count);
  int sn = nt_safe_nav(nt, call), rw = -1;
  if (sn) {
    rw = kwb_lv(nt, sc, rn, nt_clone_subtree(nt, nt_ref(nt, call, "receiver")));
    nt_node_set_ref(nt, call, "receiver", kwb_lv(nt, sc, rn, -1));
  }
  /* A `**` operand, or the to_hash its conversion calls, may write a
     variable the receiver or a positional reads (`Time.new(y, **(y = 1;
     {}))`): CRuby read them first, so they are held ahead of it, and the
     arms read the holds. A splat of a local is held as the copy CRuby
     spreads (`[*a]`). Only `**nil` runs nothing. */
  int st[24], ns = 0;
  if (nt_kind(nt, h) != NK_NilNode) {
    int r = nt_ref(nt, call, "receiver");
    for (int i = -1; i + 1 < n; i++) {
      int x = i < 0 ? r : args[i];
      NodeKind xk = x >= 0 ? nt_kind(nt, x) : NK_NONE;
      int spl = i >= 0 && xk == NK_SplatNode;
      if (spl) { x = nt_ref(nt, x, "expression"); xk = x >= 0 ? nt_kind(nt, x) : NK_NONE; }
      /* a positional's constant, global or class variable too; the receiver's
         constant stays, since it names the class the arms call */
      int var = xk == NK_LocalVariableReadNode || xk == NK_InstanceVariableReadNode ||
                (i >= 0 && (xk == NK_ConstantReadNode || xk == NK_GlobalVariableReadNode || xk == NK_ClassVariableReadNode)) ||
                (i >= 0 && !spl && x >= 0 && !splat_leaf_node(nt, x));   /* (a positional that runs code, once, in its turn) */
      if ((i < 0 && sn) || !var) continue;
      char an_[40];
      snprintf(an_, sizeof an_, "__kwoa%d_%d", nt->count, i + 1);
      int v = nt_clone_subtree(nt, spl ? args[i] : x);
      st[ns++] = kwb_lv(nt, sc, an_, spl ? ast_array(nt, &v, 1) : v);
      if (i < 0) nt_node_set_ref(nt, call, "receiver", kwb_lv(nt, sc, an_, -1));
      else if (spl) {
        int sp = nt_new_node(nt, "SplatNode");
        nt_node_set_ref(nt, sp, "expression", kwb_lv(nt, sc, an_, -1));
        args[i] = sp;
      }
      else args[i] = kwb_lv(nt, sc, an_, -1);
    }
    nt_node_set_arr(nt, an, "arguments", args, n);
  }
  int ks[2], nk = 0;
  for (int i = 1; i < 3 && row[i]; i++) ks[nk++] = kwo_sym(nt, row[i]);
  int ka = ast_array(nt, ks, nk);
  st[ns++] = kwb_lv(nt, sc, hn, nt_clone_subtree(nt, h));
  st[ns++] = kwb_lv(nt, sc, vn, kwb_conv(nt, sc, hn));
  /* the count, after the conversion and ahead of the keys: a count known
     here to be wrong raises at once, with no arm to call; one a splat
     spreads is checked as it runs */
  int nfix = 0, given = -1;
  for (int i = 0; ar && i + 1 < n; i++) {
    if (nt_kind(nt, args[i]) != NK_SplatNode) { nfix++; continue; }
    int sz = sd_bcall(nt, "size", nt_clone_subtree(nt, nt_ref(nt, args[i], "expression")), NULL, 0);
    if (given < 0) given = sz;
    else given = sd_bcall(nt, "+", given, &sz, 1);
  }
  if (ar && given < 0 && (nfix < ar->lo || nfix > ar->hi)) {
    st[ns++] = kwo_arity_raise(nt, -1, nfix, ar->exp);
  }
  else {
    if (ar && given >= 0) {
      char gn[32];
      snprintf(gn, sizeof gn, "__kwog%d", nt->count);
      if (nfix) { int fx = nt_new_node(nt, "IntegerNode"); nt_node_set_int(nt, fx, "value", nfix); given = sd_bcall(nt, "+", given, &fx, 1); }
      st[ns++] = kwb_lv(nt, sc, gn, given);
      int lo = nt_new_node(nt, "IntegerNode"), hi = nt_new_node(nt, "IntegerNode");
      nt_node_set_int(nt, lo, "value", ar->lo);
      nt_node_set_int(nt, hi, "value", ar->hi);
      int out = nt_new_node(nt, "OrNode");
      nt_node_set_ref(nt, out, "left", sd_bcall(nt, "<", kwb_lv(nt, sc, gn, -1), &lo, 1));
      nt_node_set_ref(nt, out, "right", sd_bcall(nt, ">", kwb_lv(nt, sc, gn, -1), &hi, 1));
      st[ns++] = sd_if(nt, out, kwo_arity_raise(nt, kwb_lv(nt, sc, gn, -1), 0, ar->exp), nt_new_node(nt, "NilNode"));
    }
    st[ns++] = kwb_lv(nt, sc, xn, sd_bcall(nt, "-", sd_bcall(nt, "keys", kwb_lv(nt, sc, vn, -1), NULL, 0), &ka, 1));
    st[ns++] = kwb_reject(nt, sc, xn);
    st[ns++] = kwo_tree(nt, call, row, 0, 0, vn, sc);
  }
  int seq = kwb_seq(nt, st, ns);
  if (sn) {
    int g[2] = { rw, sd_if(nt, sd_call(nt, "nil?", kwb_lv(nt, sc, rn, -1), NULL, 0), nt_new_node(nt, "NilNode"), seq) };
    seq = kwb_seq(nt, g, 2);
  }
  elab_swap_nodes(c, call, seq);
  return seq;
}
static int kwo_leaves(NodeTable *nt, int call) {
  int an = nt_ref(nt, call, "arguments"), n = 0, r = nt_ref(nt, call, "receiver");
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &n) : NULL;
  if (r < 0 || !splat_leaf_node(nt, r)) return 0;
  for (int i = 0; i + 1 < n; i++) if (!splat_leaf_node(nt, av[i])) return 0;
  return 1;
}
/* The keyword constructors of the core Time class, with the keywords each
   one takes: `Time.new(y, m, d, **h)`, `Time.at(0, **h)` and
   `Time.now(**h)` split as `x.step(1, **h)` does, so an empty `**h` passes
   nothing, a `:in` passes the zone as the literal `in:` does, and any other
   key raises CRuby's `unknown keyword`. Before, the `**` operand was read as
   one more positional field. */
static const char *const kwt_rows[][3] = {
  { "new", "in", "precision" }, { "at", "in", NULL }, { "now", "in", NULL }, { NULL, NULL, NULL } };
static const KwArity kwt_arity[] = { { 0, 7, "0..7" }, { 1, 3, "1..3" }, { 0, 0, "0" } };
/* Does a class or module of the program make a bare `Time` name something
   else than the core class somewhere: a `module Time`, a `class Foo::Time`,
   or a `class Time` inside another class or module? A top-level
   `class Time` reopens the core class and is no shadow. */
static int kwt_time_shadowed(Compiler *c, const int *par, int npar) {
  NodeTable *nt = (NodeTable *)c->nt;
  for (int id = 0; id < npar; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k != NK_ClassNode && k != NK_ModuleNode) continue;
    int cp = nt_ref(nt, id, "constant_path");
    NodeKind ck = cp >= 0 ? nt_kind(nt, cp) : NK_NONE;
    if ((ck != NK_ConstantReadNode && ck != NK_ConstantPathNode) || !kwb_is(nt_str(nt, cp, "name"), "Time")) continue;
    if (k == NK_ModuleNode || (ck == NK_ConstantPathNode && nt_ref(nt, cp, "parent") >= 0)) return 1;
    for (int p = par[id]; p >= 0; p = par[p]) {
      NodeKind pk = nt_kind(nt, p);
      if (pk == NK_ClassNode || pk == NK_ModuleNode || pk == NK_SingletonClassNode) return 1;
    }
  }
  return 0;
}
/* Are call `id`'s arguments a lone `**h` after positionals, or splats of a
   local, which every arm of the split reads again? (kwb_optional_split holds
   the variable reads, and each positional that runs code, ahead of the `**`
   operand and its conversion.) */
static int kwt_leaf_args(NodeTable *nt, int id) {
  int an = nt_ref(nt, id, "arguments"), n = 0, en = 0;
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &n) : NULL;
  if (n < 1 || n > 16 || nt_kind(nt, av[n - 1]) != NK_KeywordHashNode) return 0;
  const int *el = nt_arr(nt, av[n - 1], "elements", &en);
  if (en != 1 || nt_kind(nt, el[0]) != NK_AssocSplatNode || nt_ref(nt, el[0], "value") < 0) return 0;
  for (int i = 0; i + 1 < n; i++) {
    int x = nt_kind(nt, av[i]) == NK_SplatNode ? nt_ref(nt, av[i], "expression") : av[i];
    NodeKind xk = x >= 0 ? nt_kind(nt, x) : NK_NONE;
    /* (a global or a class variable too: a read that an arm can copy) */
    int leaf = x >= 0 && (splat_leaf_node(nt, x) || xk == NK_GlobalVariableReadNode || xk == NK_ClassVariableReadNode);
    /* (a positional that is no leaf is held ahead of the `**` operand, as a variable is) */
    if (x == av[i] ? x < 0 : !leaf || xk != NK_LocalVariableReadNode) return 0;
  }
  return 1;
}
/* Is def `d` a singleton method of Time: `def Time.m`, or `def self.m` or a
   def under `class << self` in a `class Time` (or `class ::Time`) body, or
   under `class << Time`? */
static int kwt_is_time_const(NodeTable *nt, int r) {
  NodeKind k = r >= 0 ? nt_kind(nt, r) : NK_NONE;
  return (k == NK_ConstantReadNode || (k == NK_ConstantPathNode && nt_ref(nt, r, "parent") < 0)) &&
         kwb_is(nt_str(nt, r, "name"), "Time");
}
static int kwt_time_singleton_def(Compiler *c, LowerCtx *lc, int d) {
  NodeTable *nt = (NodeTable *)c->nt;
  int r = nt_ref(nt, d, "receiver"), single = r >= 0;
  if (kwt_is_time_const(nt, r)) return 1;
  if (r >= 0 && nt_kind(nt, r) != NK_SelfNode) return 0;
  const int *par = lower_parents(c, lc);
  for (int p = par[d]; p >= 0; p = par[p]) {
    NodeKind pk = nt_kind(nt, p);
    if (pk == NK_SingletonClassNode) {
      int x = nt_ref(nt, p, "expression");
      if (kwt_is_time_const(nt, x)) return 1;
      if (x < 0 || nt_kind(nt, x) != NK_SelfNode) return 0;
      single = 1;
    }
    else if (pk == NK_ClassNode || pk == NK_ModuleNode)
      return single && pk == NK_ClassNode && kwt_is_time_const(nt, nt_ref(nt, p, "constant_path"));
    else if (pk == NK_DefNode) return 0;
  }
  return 0;
}
/* Call `id`'s keywords written beside a `**h` (`in: z, **h`) gathered into one
   `**{in: z, **h}`, which Ruby reads alike and the split below takes: the
   keyword emitters read the written names alone, and h was never evaluated.
   `any`: a list with no `**`, or with a key that is no Symbol, too, whose
   call raises: a `&blk` runs and converts after the values, as in CRuby,
   and the block, which nothing calls, goes. `sc`: the call's scope, after the
   lowering ran (NULL in it). */
static void kwt_gather_keywords(Compiler *c, int id, int any, Scope *sc) {
  NodeTable *nt = (NodeTable *)c->nt;
  int an = nt_ref(nt, id, "arguments"), n = 0, en = 0, splats = 0;
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &n) : NULL;
  if (n < 1 || nt_kind(nt, av[n - 1]) != NK_KeywordHashNode) return;
  int kh = av[n - 1];
  const int *el = nt_arr(nt, kh, "elements", &en);
  if (en < (any ? 1 : 2)) return;
  for (int i = 0; i < en && !any; i++) {
    if (nt_kind(nt, el[i]) == NK_AssocSplatNode) { splats++; continue; }
    int key = nt_kind(nt, el[i]) == NK_AssocNode ? nt_ref(nt, el[i], "key") : -1;
    if (key < 0 || nt_kind(nt, key) != NK_SymbolNode) return;
  }
  if (!splats && !any) return;
  int *els = sp_xmalloc(sizeof(int) * (size_t)en);
  memcpy(els, el, sizeof(int) * (size_t)en);
  int hash = nt_new_node(nt, "HashNode");
  nt_node_set_arr(nt, hash, "elements", els, en);
  free(els);
  int blk = any ? nt_ref(nt, id, "block") : -1;
  int be = blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -1;
  if (be >= 0 && nt_kind(nt, be) != NK_SymbolNode) {
    char tn[32];
    snprintf(tn, sizeof tn, "__kwtb%d", nt->count);
    be = sd_bcall(nt, "__blk_conv", -1, &be, 1);
    c->uses_blk_conv = 1;
    int st[3] = { kwb_lv(nt, sc, tn, hash), be, kwb_lv(nt, sc, tn, -1) };
    hash = kwb_seq(nt, st, 3);
  }
  if (blk >= 0) nt_node_set_ref(nt, id, "block", -1);
  int sp = nt_new_node(nt, "AssocSplatNode");
  nt_node_set_ref(nt, sp, "value", hash);
  nt_node_set_arr(nt, kh, "elements", &sp, 1);
}
/* Do call `id`'s written keywords, with no `**` among them, hold a key that
   kwt_rows[row] does not take? */
static int kwt_unknown_key(NodeTable *nt, int row, int id) {
  int an = nt_ref(nt, id, "arguments"), n = 0, en = 0, unknown = 0;
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &n) : NULL;
  if (n < 1 || nt_kind(nt, av[n - 1]) != NK_KeywordHashNode) return 0;
  const int *el = nt_arr(nt, av[n - 1], "elements", &en);
  for (int i = 0; i < en; i++) {
    int key = nt_kind(nt, el[i]) == NK_AssocNode ? nt_ref(nt, el[i], "key") : -1;
    if (key < 0) return 0;
    const char *kn = nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
    if (!kn || (!kwb_is(kn, kwt_rows[row][1]) && !(kwt_rows[row][2] && kwb_is(kn, kwt_rows[row][2])))) unknown = 1;
  }
  return unknown;
}
/* Does the program define a singleton method `nm` of Time, or shadow `Time`? */
static int kwt_time_taken(Compiler *c, LowerCtx *lc, const char *nm) {
  NodeTable *nt = (NodeTable *)c->nt;
  for (int i = 0; i < lc->nids; i++)
    if (kwb_is(nt_str(nt, lc->ids[i], "name"), nm) && kwt_time_singleton_def(c, lc, lc->ids[i])) return 1;
  if (lc->prog_memo[0] < 0) {
    const int *par = lower_parents(c, lc);
    lc->prog_memo[0] = kwt_time_shadowed(c, par, lc->parent_n);
  }
  return lc->prog_memo[0] != 0;
}
/* The kwt_rows row of call `id` when it is `Time.<m>(..., **h)` on the core
   Time class, the `**h` its only keyword operand and each positional a
   leaf or a splat of a local (-1: not one). A program that defines a
   singleton method of Time of the name, or shadows `Time`, keeps its call. */
static int kwt_row(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *nm = nt_str(nt, id, "name");
  int row = -1;
  for (int i = 0; nm && kwt_rows[i][0]; i++) if (sp_streq(nm, kwt_rows[i][0])) row = i;
  int r = nt_ref(nt, id, "receiver");
  if (row < 0 || r < 0 || nt_kind(nt, r) != NK_ConstantReadNode || !kwb_is(nt_str(nt, r, "name"), "Time")) return -1;
  /* (a written key it does not take raises as one in a `**h` does: `foo: 1` is read as `**{foo: 1}`) */
  int unknown = kwt_unknown_key(nt, row, id);
  if (unknown && kwt_time_taken(c, lc, nm)) return -1;
  int first = nt->count;
  kwt_gather_keywords(c, id, unknown, NULL);
  comp_grow_node_arrays(c);
  for (int j = first; j < nt->count; j++) {
    c->nscope[j] = c->nscope[id];
  }
  if (!kwt_leaf_args(nt, id)) return -1;
  return kwt_time_taken(c, lc, nm) ? -1 : row;
}
/* The same row for an arm of the splat dispatch, `Time.public_send(:new,
   *args, **opts)` among them, which is made after the lowering ran: the
   receiver names the core Time class, and no method of the program's
   answers the call ahead of the builtin (for `new`, cplan_user_new's; for
   the others, a singleton method of Time of the name). -1: none. */
static int kwt_arm_row(Compiler *c, int id, const char *cnm) {
  NodeTable *nt = (NodeTable *)c->nt;
  int r = nt_ref(nt, id, "receiver"), row = -1;
  if (r < 0 || nt_kind(nt, r) != NK_ConstantReadNode || !kwb_is(key_name(c, r), "Time")) return -1;
  for (int i = 0; cnm && kwt_rows[i][0]; i++) if (sp_streq(cnm, kwt_rows[i][0])) row = i;
  if (row < 0) return -1;
  int core = comp_core_class(c, CORE_TIME);
  if (sp_streq(cnm, "new") && core >= 0 && cplan_user_new(c, id, core) >= 0) return -1;
  /* (only a singleton method of Time's own answers ahead of the builtin:
     another class's `def self.now` does not) */
  for (int si = 0; core >= 0 && si < c->nscopes; si++) {
    const Scope *s = &c->scopes[si];
    if (s->is_cmethod && s->class_id == core && s->name && sp_streq(s->name, cnm)) return -1;
  }
  /* (a class or module of the program's that a bare `Time` names here has
     its own key name, so the receiver test above has refused it: one that
     shadows `Time` somewhere else leaves this call the core class's) */
  return row;
}
/* A `**h` call on the core Time class that a pass writes after the
   lowering ran (the fold of `Time.public_send(:new, *fields, **h)`, or of a
   send on a local that holds Time): split as the lowering splits it, so
   the later passes take each arm with its keywords spelled. 1 when split. */
int an_time_kwsplat_split(Compiler *c, int call) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *nm = nt_str(nt, call, "name");
  if (!kwt_is_time_const(nt, nt_ref(nt, call, "receiver")) || c->nscope[call] < 0) return 0;
  int row = kwt_arm_row(c, call, nm);
  if (row < 0) return 0;
  int unknown = kwt_unknown_key(nt, row, call);   /* (raises: its block goes, as nothing calls it) */
  if (!unknown && nt_ref(nt, call, "block") >= 0) return 0;
  int base = nt->count;
  /* (keywords the lowering left as written, as a `Time` of the program's might take them: a key that the core
     class does not take, or one beside a `**h`) */
  kwt_gather_keywords(c, call, unknown, comp_scope_of(c, call));
  comp_grow_node_arrays(c);
  for (int j = base; j < nt->count; j++) c->nscope[j] = c->nscope[call];
  if (!kwt_leaf_args(nt, call)) return 0;
  long long line = nt_int(nt, call, "node_line", 0), file = nt_int(nt, call, "node_file", 0);
  int orphan = kwb_optional_split(c, call, kwt_rows[row], &kwt_arity[row], comp_scope_of(c, call));
  if (orphan < 0) return 0;
  comp_grow_node_arrays(c);
  for (int j = base; j < nt->count; j++) {
    c->nscope[j] = c->nscope[call];
    nt_node_set_int(nt, j, "node_line", line);
    nt_node_set_int(nt, j, "node_file", file);
  }
  nt_subtree_blank(nt, orphan);
  return 1;
}
/* A literal alias can take different keywords from the builtin of the same name. */
static void kwb_note_alias(LowerCtx *lc, const char *name) {
  int row = kwb_row(name), opt = kwo_row(name);
  if (row < 0 && opt < 0) return;
  name = row >= 0 ? kwb_rows[row][0] : kwo_rows[opt][0];
  for (int i = 0; i < lc->naliases; i++) if (sp_streq(lc->aliases[i], name)) return;
  lc->aliases = sp_xrealloc(lc->aliases, sizeof *lc->aliases * (size_t)(lc->naliases + 1));
  lc->aliases[lc->naliases++] = name;
}
static int kwb_defined(const NodeTable *nt, const LowerCtx *lc, const char *name) {
  for (int i = 0; i < lc->naliases; i++) if (sp_streq(lc->aliases[i], name)) return 1;
  for (int i = 0; i < lc->nids; i++) if (kwb_is(nt_str(nt, lc->ids[i], "name"), name)) return 1;
  return 0;
}
int desugar_builtin_kwsplat_gate(Compiler *c, LowerCtx *lc) {
  const NodeTable *nt = c->nt;
  int nd = 0;
  const int *defs = nt_nodes_of_kind(nt, NK_DefNode, &nd);
  lc->ids = sp_xmalloc(sizeof(int) * (size_t)(nd < 4096 ? (nd > 0 ? nd : 1) : 4096));
  for (int i = 0; i < nd && lc->nids < 4096; i++) lc->ids[lc->nids++] = defs[i];
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, id)
    kwb_note_alias(lc, an_literal_name(nt, nt_ref(nt, id, "new_name")));
  for (int id = an_calls_named_first(c, "alias_method"); id >= 0; id = an_calls_named_next(id)) {
    int n;
    const int *av = nt_call_args(nt, id, &n);
    if (n == 2) kwb_note_alias(lc, an_literal_name(nt, av[0]));
  }
  return 1;
}
/* The call a split replaced is at `orphan` now, no tree's. Nothing under it is
   in the tree either: kwb_clone_split builds the sequence from clones of the
   call (kwb_clone_split's bare and arm calls, the receiver and the value it
   binds) and new nodes, and kwb_optional_split from a clone of the hash, of the
   receiver and, in kwo_tree, of the call; nothing is moved. SPINEL_LOWER_CHECK
   asserts it before the subtree is blanked. */
static void kwb_drop_orphan(Compiler *c, LowerCtx *lc, int orphan) {
  if (orphan < 0) return;
  if (lc->check) lower_check_unreachable(c, lc, "desugar_builtin_kwsplat", orphan);
  nt_subtree_blank((NodeTable *)c->nt, orphan);
}
int desugar_builtin_kwsplat_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int orow = nt_kind(nt, id) == NK_CallNode ? kwo_row(nt_str(nt, id, "name")) : -1;
  if (orow >= 0 && kwb_defined(nt, lc, kwo_rows[orow][0])) orow = -1;
  if (orow >= 0 && kwo_leaves(nt, id)) kwb_drop_orphan(c, lc, kwb_optional_split(c, id, kwo_rows[orow], NULL, NULL));
  int trow = nt_kind(nt, id) == NK_CallNode ? kwt_row(c, lc, id) : -1;
  if (trow >= 0) {
    kwb_drop_orphan(c, lc, kwb_optional_split(c, id, kwt_rows[trow], &kwt_arity[trow], NULL));
    return 1;
  }
  int row = nt_kind(nt, id) == NK_CallNode ? kwb_row(nt_str(nt, id, "name")) : -1;
  /* (`clone(freeze: true)` of self, which the emitters read off a receiver) */
  if (row >= 0 && nt_name_is(nt, id, SYM_CLONE) && nt_ref(nt, id, "receiver") < 0 && nt_ref(nt, id, "arguments") >= 0)
    nt_node_set_ref(nt, id, "receiver", nt_new_node(nt, "SelfNode"));
  if (row >= 0 && kwb_defined(nt, lc, kwb_rows[row][0])) row = -1;
  int an = row >= 0 ? nt_ref(nt, id, "arguments") : -1, n = 0, en = 0, args[16];
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &n) : NULL;
  if (n < 1 || n > 16 || nt_argv_kwh(nt, av, n) < 0) return 0;
  for (int i = 0; i < n; i++) args[i] = av[i];
  const int *el = nt_arr(nt, args[n - 1], "elements", &en);
  int lit = -1;
  if (en == 1 && nt_kind(nt, el[0]) == NK_AssocSplatNode && nt_ref(nt, el[0], "value") >= 0) {
    args[n - 1] = kwb_explicit(nt, kwb_rows[row][1], kwb_rows[row][2], nt_ref(nt, el[0], "value"), NULL);
    nt_node_set_arr(nt, an, "arguments", args, n);
  }
  else if ((lit = kwb_unknown_literal(nt, row, args[n - 1])) >= 0) {
    args[n - 1] = kwb_explicit(nt, kwb_rows[row][1], kwb_rows[row][2], lit, NULL);
    nt_node_set_arr(nt, an, "arguments", args, n);
  }
  kwb_drop_orphan(c, lc, kwb_clone_split(c, id, NULL));
  return 1;
}

void desugar_begin_args(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count;
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    int an = nt_ref(nt, id, "arguments"), n = 0;
    const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &n) : NULL;
    for (int i = 0; i < n; i++) {
      if (nt_kind(nt, av[i]) != NK_BeginNode || (i == 0 && nt_ref(nt, id, "receiver") < 0)) continue;
      int s = nt_new_node(nt, "StatementsNode"), one[1] = { av[i] };
      nt_node_set_arr(nt, s, "body", one, 1);
      int p = ast_paren(nt, s);
      comp_grow_node_arrays(c);
      c->nscope[s] = c->nscope[p] = c->nscope[av[i]];
      int *args = sp_xmalloc(sizeof(int) * (size_t)n);
      for (int j = 0; j < n; j++) args[j] = j == i ? p : av[j];
      nt_node_set_arr(nt, an, "arguments", args, n);
      free(args);
      av = nt_arr(nt, an, "arguments", &n);
    }
  }
}

/* Does an operand whose value is discarded stay as a statement:
   it has an effect, may raise (subtree_may_raise: `p(MISSING, raise "x")`
   raises NameError, not the later raise), may leave by a return, break or
   next (`p((c and return 5), raise "x")` returns 5) or run its begin again
   by a retry, or never finish (a loop), or holds a def, bare or inside
   parentheses, that runs and stays? The value of one that does none of
   these is read by nobody and dropped. (A retry is asked by its kind, as
   the loops are: an_subtree_has_local_jump also picks the ensure lowering,
   where a retry is no jump of the kind it means.) */
int an_operand_must_run(Compiler *c, int a) {
  static const NodeKind kept[] = { NK_RetryNode, NK_WhileNode, NK_UntilNode, NK_DefNode };
  const NodeTable *nt = c->nt;
  return subtree_has_side_effect(c, a) || subtree_may_raise(c, a) || an_subtree_has_local_jump(nt, a) ||
         nt_subtree_has_any_kind(nt, a, kept, 4);
}
void desugar_diverging_args(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, again = 0;
  /* (each rewrite takes away a call and operands that never run: the facts
     the plan's answer to cplan_kernel_diverges reads stand for the pass,
     where gathering them again after each one walked the whole program) */
  cplan_hold_self_only_facts(c, 1);
  /* (a call taken away may itself be the operand of one already passed, `1 + f(throw :t)`, which then never runs either) */
  do {
    again = 0;
    for (int id = 0; id < n0; id++) {
      if (nt_kind(nt, id) != NK_CallNode || nt_safe_nav(nt, id)) continue;
      int an = nt_ref(nt, id, "arguments"), n = 0, k = -1;
      const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &n) : NULL;
      for (int i = 0; i < n && k < 0; i++) {
        if (nt_kind(nt, av[i]) == NK_SplatNode) break;
        if (cplan_kernel_diverges(c, av[i], -1, -1)) k = i;
      }
      if (k < 0) continue;
      int *st = sp_xmalloc(sizeof(int) * (size_t)(n + 2)), ns = 0, recv = nt_ref(nt, id, "receiver");
      if (recv >= 0 && an_operand_must_run(c, recv)) st[ns++] = recv;
      /* (the operands run in order) */
      for (int i = 0; i < k; i++) if (an_operand_must_run(c, av[i])) st[ns++] = av[i];
      st[ns++] = av[k];
      /* (one after it that holds a def, `def m`, `(def m; end)`, is never made, as a def written after a raise: kept as the dead
         statement it is, so the method it would make stays one that no call finds defined) */
      for (int i = k + 1; i < n; i++) if (nt_subtree_has_kind(nt, av[i], NK_DefNode)) st[ns++] = av[i];
      int s = ast_stmts(nt, st, ns);
      free(st);
      nt_node_set_type(nt, id, "ParenthesesNode");
      nt_node_set_ref(nt, id, "body", s);
      nt_node_set_ref(nt, id, "receiver", -1);
      nt_node_set_ref(nt, id, "arguments", -1);
      nt_node_set_ref(nt, id, "block", -1);
      comp_grow_node_arrays(c);
      c->nscope[s] = c->nscope[id];
      again = 1;
    }
  } while (again);
  cplan_hold_self_only_facts(c, 0);
}

/* A read of the splat operand local `anm`. Where the local itself is the
   operand (`view`), the read is marked splat_view: a boxed one is read as
   the Array a splat makes of it (emit_local_ivar_write_expr), where its
   length read raised NoMethodError for a boxed Integer
   (`{5 => 1}.fetch(*s)`). A typed Array reads as it did. */
static int splat_operand_read(Compiler *c, NodeTable *nt, const char *anm, long long depth, int view) {
  int rd = ast_lvar_read(nt, anm);
  nt_node_set_int(nt, rd, "depth", depth);
  if (view) {
    nt_node_set_int(nt, rd, "splat_view", 1);
    c->splat_views = sp_xrealloc(c->splat_views,
                                 sizeof(int) * (size_t)(c->nsplat_views + 1));
    c->splat_views[c->nsplat_views++] = rd;
  }
  return rd;
}

/* The splat_view reads once their local is typed: a builtin scalar spreads
   as itself, so the read becomes the list `[*x]` (`[x]`, nil the empty
   one) the arms measure and index; `h.fetch(*k)` with k an Integer local
   read k's length and its C did not compile. The splat stays in the list:
   a local typed first by one call may widen with another's argument (an
   Array of a Hash's value, `m("s")` typed it first), and its splat then
   spreads it. An Array or a boxed value reads as it is (the box through
   sp_splat_to_array); a Hash spreads as its pairs, `[*h]` too; anything
   else (a Range, an object's to_a) keeps the read. */
int desugar_splat_view_scalars(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  for (int r = 0; r < c->nsplat_views; r++) {
    int id = c->splat_views[r];
    if (id < 0) continue;
    TyKind t = infer_type(c, id);
    if (t == TY_UNKNOWN) continue;
    c->splat_views[r] = -1;
    int scalar = t == TY_INT || t == TY_BIGINT || t == TY_FLOAT || t == TY_STRING || t == TY_SYMBOL ||
                 t == TY_BOOL || t == TY_RATIONAL || t == TY_COMPLEX;
    if (!scalar && t != TY_NIL && !ty_is_hash(t)) continue;
    int rd = nt_new_local_of(nt, "LocalVariableReadNode", id);
    nt_node_set_int(nt, rd, "depth", nt_int(nt, id, "depth", 0));
    int el = nt_new_node(nt, "SplatNode");
    nt_node_set_ref(nt, el, "expression", rd);
    nt_node_set_type(nt, id, "ArrayNode");
    nt_node_set_arr(nt, id, "elements", &el, 1);
    comp_grow_node_arrays(c);
    c->nscope[el] = c->nscope[rd] = c->nscope[id];
    comp_set_ntype(c, id, TY_UNKNOWN);
    changed = 1;
  }
  return changed;
}

/* Does call id hand on its method's own `&b`, written nowhere in the method, that no call of the method gives
   (an_fwd_block_always_nil)? Its arm with the block never runs: the site's copy of an Enumerable method is typed
   by the blockless answer, and the block's arm beside it, a test the run made, spliced the block's form the C
   could not store */
static int an_own_fwd_block_never_given(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int blk = nt_ref(nt, id, "block");
  int bx = blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -1;
  const Scope *s = comp_scope_of(c, id);
  if (bx < 0 || !an_call_blk_is_own_param(c, id) || !an_fwd_block_always_nil(c, id) ||
      an_block_param_written(c, s, nt_str(nt, bx, "name"))) return 0;
  /* (asked ahead of the classes' aliases, whose calls are then counted for no method: one may give it) */
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, a)
    if (s && s->name && sp_streq(sym_or_str_literal(nt, nt_ref(nt, a, "old_name")), s->name)) return 0;
  return 1;
}

/* Does subtree n (a parameter list) name nm, as a parameter of one value (a rest's is an Array whatever binds
   it)? */
static int params_name(const NodeTable *nt, int n, const char *nm, int depth) {
  if (n < 0 || depth > 32) return 0;
  const char *pn = nt_str(nt, n, "name");
  NodeKind k = nt_kind(nt, n);
  if (pn && sp_streq(pn, nm)) return k == NK_RequiredParameterNode || k == NK_OptionalParameterNode;
  int ch;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); )
    if (params_name(nt, ch, nm, depth + 1)) return 1;
  return 0;
}
/* Is local read x a parameter of the block, lambda or method around it that its body also assigns (`|x| ...
   x = nil if c`)? Its writes type it ahead of what the iteration or the caller binds, so its type while the
   analysis runs is no view's to go by. */
static int splat_param_around(Compiler *c, int x, const char *nm) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  for (int p = par[x], d = 0; p >= 0 && d < 4096; p = par[p], d++) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_BlockNode || k == NK_LambdaNode || k == NK_DefNode) {
      if (params_name(nt, nt_ref(nt, p, "parameters"), nm, 0)) return 1;
      if (k == NK_DefNode) return 0;
    }
  }
  return 0;
}
/* Is r a read of a local every write of which is a lambda or a proc written out (`pr = ->(a, b) { }`, `proc { }`)?
   Read before the types are known: its `[]` is the Proc's call. */
static int splat_recv_proc_local(Compiler *c, int r) {
  const NodeTable *nt = c->nt;
  const char *nm = r >= 0 && nt_kind(nt, r) == NK_LocalVariableReadNode ? nt_str(nt, r, "name") : NULL;
  if (!nm || r >= c->node_cap) return 0;
  int writes = 0;
  for (int w = comp_lvw_first_sc(c, c->nscope[r], nm); w >= 0; w = comp_lvw_next_sc(c, w)) {
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, nm)) continue;
    int v = nt_kind(nt, w) == NK_LocalVariableWriteNode ? nt_ref(nt, w, "value") : -1;
    if (v < 0) return 0;
    NodeKind vk = nt_kind(nt, v);
    int lit = vk == NK_LambdaNode ||
              (vk == NK_CallNode && nt_ref(nt, v, "receiver") < 0 && is_proc_constructor(nt_str(nt, v, "name")) &&
               nt_ref(nt, v, "block") >= 0 && nt_kind(nt, nt_ref(nt, v, "block")) == NK_BlockNode &&
               call_target(c, v, -1, nt_str(nt, v, "name"), CT_TOP, NULL) < 0);
    if (!lit) return 0;
    writes++;
  }
  return writes > 0;
}
static int splat_local_written_param(Compiler *c, int x) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, x, "name");
  if (!nm || x >= c->node_cap) return 0;
  int sc = c->nscope[x], writes = 0, from_param = 0;
  for (int w = comp_lvw_first_sc(c, sc, nm); w >= 0; w = comp_lvw_next_sc(c, w)) {
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, nm)) continue;
    writes++;
    /* (a parameter a pass renamed, whose local the body starts from it: `x = P_x`) */
    int v = nt_kind(nt, w) == NK_LocalVariableWriteNode ? nt_ref(nt, w, "value") : -1;
    const char *vn = v >= 0 && nt_kind(nt, v) == NK_LocalVariableReadNode ? nt_str(nt, v, "name") : NULL;
    if (vn && splat_param_around(c, x, vn)) from_param = 1;
  }
  return writes && (from_param || splat_param_around(c, x, nm));
}
/* Can local read x run before any write of it (nil then)? A name the scope never writes is a parameter's. */
static int splat_local_maybe_unset(Compiler *c, int x) {
  const char *nm = nt_str(c->nt, x, "name");
  if (!nm || x >= c->node_cap || splat_param_around(c, x, nm)) return 0;
  for (int w = comp_lvw_first_sc(c, c->nscope[x], nm); w >= 0; w = comp_lvw_next_sc(c, w))
    if (nt_str_is(c->nt, w, "name", nm)) return du_read_maybe_unset(c, x, nm);
  return 0;
}

/* `recv.m(pre, *a, post)` where a's length is only known at run time and m
   is a builtin taking lo..hi arguments. Expanding to the required count
   dropped every optional argument (`h.fetch(*[:k, 0])` ran fetch(:k) and
   raised KeyError), so branch on the length instead:

     (t = recv; a.length == 1 ? t.m(a[0]) : a.length == 2 ? t.m(a[0], a[1])
                                          : raise ArgumentError, "...")

   The receiver, and any fixed argument that is not a leaf, is bound to a
   temporary first so it is evaluated once. The range also covers the
   counts a user method of the name takes; one with a rest parameter takes
   every count, so the arms run up to the cap of 8 arguments. Returns 0,
   leaving the call to the old expansion, when such a method takes a
   keyword rest or more than 8 arguments. A range given (lo, hi) is the
   counts of the builtin the call is (a lowered super's, its plan's), which
   no method of the program's widens. */
typedef struct {
  int id, recv, frecv, blk, bxh, sp_at, argc, fixed, aw_val;
  NodeKind bxk;
  const char *cnm, *anm;
  long long adepth;
  int aview, ex_local, lo, hi, blo, bhi, mhi, variadic;
  int odyn, spec, has_range, ctor, vob, vob_test, bxl, fwd_blk, del_blk, pat_blk, dyn_blk, own_blk;
  int kfn_own, const_own, str_any, nuser, npass, ukw, urest, idx, is_bcall, ctor_convert, beside;
  int krow, orow, trow, arity_marks, given_n, raise_arm;
  char snm[64], knm[64];
} SplatDispPlan;

static int splat_scope_class_tells(Compiler *c, const Scope *s);
/* `t.zip(*a, &b)` beside a method of the name with a rest, in a class a test of the receiver tells apart
   (splat_rest_owner_split): the counts, with the block and without, of a builtin whose one dispatch default reads no
   splat (emit_poly_builtin_default_spread, which serves the names of at most two arguments). A builtin of any count is
   split up to eight. The block is the method's own, handed on to every count's call. */
static int splat_beside_rest(Compiler *c, int id, const char *name, int *lo, int *hi, int *variadic) {
  const NodeTable *nt = c->nt;
  static const char *const unread[] = { "minmax", "times", "slice_before", "slice_after", "each_entry", NULL };
  int recv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block"), l, h, bl, bh, own = 0, inst = 0;
  if (recv < 0 || !nt_is_lvar_or_ivar_read_kind(nt_kind(nt, recv)) || nt_safe_nav(nt, id) || nt_int(nt, id, "dyn_arm", 0) ||
      (blk >= 0 && !an_call_blk_is_own_param(c, id) &&
       !(nt_kind(nt, blk) == NK_BlockNode && nt_pass_flag(nt, blk, NT_PF_FWD_YIELD)))) return 0;
  for (int si = 0; si < c->nscopes; si++) {
    const Scope *s = &c->scopes[si];
    if (!s->name || !sp_streq(s->name, name)) continue;
    if (!s->is_cmethod) inst = 1;
    if (s->rest_idx >= 0 && splat_scope_class_tells(c, s)) own = 1;
  }
  const char *cls[64];
  /* (a Hash's merge gathers whatever the splat holds: emit_poly_merge_default. A Proc's call is counted by the proc.
     A listed name with no block keeps the list's counts: splat_builtin_range) */
  if (is_hash_merge(name) || is_proc_invoke(name) || (blk < 0 && splat_builtin_range(name, NULL, NULL, NULL))) return 0;
  if (!own || comp_name_reader_any(c, name) || builtin_recv_owner_classes(name, cls, 64) <= 0) return 0;
  if (!builtin_name_arity_span(name, 0, &l, &h)) { l = 0; h = -1; }
  /* (that default is the instance methods' dispatch's: beside class methods alone the call has none. With a block, one
     that an arm for each count would write in place holds such a call itself: arms in arms, without end) */
  if ((inst || blk >= 0) && h >= 0 && h <= 2 && !str_in(name, unread)) return 0;
  if (builtin_name_arity_span(name, 1, &bl, &bh)) {
    if (bl < l) l = bl;
    if (h >= 0) h = bh < 0 ? -1 : bh > h ? bh : h;
  }
  else l = 0;   /* (counts the tables do not prove) */
  if (h > 8) return 0;
  if (lo) *lo = l;
  if (hi) *hi = h < 0 ? 8 : h;
  if (variadic) *variadic = h < 0;
  return 1;
}
static int splat_undef_at(Compiler *c, int id, int k, const char *name) {
  if (cplan_undef_proved(c, id, k, name)) return 1;
  for (int a = k, n = 0; a >= 0 && n <= c->nclasses; a = c->classes[a].parent, n++)
    if ((c->classes[a].core_slot >= 0 || class_is_builtin_reopen(c, a)) && cplan_undefined(c, a, 0, name)) return 0;
  return cplan_undef_first(c, id, k, name);
}
/* Does call id hand keywords beside its splat to a method_missing: its receiver an object of the program's whose class
   has no method name, a builtin's neither? That takes them as keywords, where a call per count has them as a Hash. */
static int splat_keywords_missed(Compiler *c, int id, const int *argv, int argc, const char *name) {
  int recv = nt_ref(c->nt, id, "receiver");
  if (nt_argv_kwh(c->nt, argv, argc) < 0 || cplan_builtin_call(c, id)) return 0;
  if (!c->class_structure_done) {
    if (!nt_int(c->nt, id, "spl_recv_typed", 0) &&
        (comp_name_answered(c, METHOD_MISSING_NAME, 0) || elab_names_method(c, METHOD_MISSING_NAME))) {
      if (!nt_int(c->nt, id, "spl_typed_wait", 0))
        nt_node_set_int((NodeTable *)c->nt, id, "spl_typed_wait", SPL_WAIT_KEYWORDS);
      return 1;
    }
    return 0;
  }
  int k = -1;
  if (recv < 0) {
    Scope *s = id < c->node_cap ? comp_scope_of(c, id) : NULL;
    if (s && s->name && !s->is_cmethod && s->class_id >= 0 && !comp_class_is_module(c, &c->classes[s->class_id]))
      k = s->class_id;
  } else {
    TyKind rt = infer_type(c, recv);
    int held = rt == TY_UNKNOWN ? (int)nt_int(c->nt, recv, "held_recv", 0) - 1 : -1;
    if (held >= 0) rt = infer_type(c, held);   /* (a temp not typed yet) */
    if (ty_is_object(rt)) k = ty_object_class(rt);
    else if (rt == TY_UNKNOWN && !nt_int(c->nt, id, "spl_recv_typed", 0) &&
             comp_name_answered(c, METHOD_MISSING_NAME, 0)) {
      if (!nt_int(c->nt, id, "spl_typed_wait", 0))
        nt_node_set_int((NodeTable *)c->nt, id, "spl_typed_wait", SPL_WAIT_KEYWORDS);
      return 1;
    }
  }
  if (k < 0 || call_target(c, id, k, METHOD_MISSING_NAME, CT_METHODS, NULL) < 0 ||
      call_target(c, id, k, name, 0, NULL) >= 0) return 0;
  int missed = 0;
  if (splat_undef_at(c, id, k, name)) missed = 1;
  else {
    const char *root = comp_super_builtin_root(c, k, NULL);
    if (root && !sp_streq(root, "BasicObject") && !comp_chain_core_answers(c, k, name)) {
      int oc = comp_core_class(c, CORE_OBJECT), kc = comp_core_class(c, CORE_KERNEL);
      if ((oc >= 0 && splat_undef_at(c, id, oc, name) && !builtin_answers_ahead_of(root, name, "Object")) ||
          (kc >= 0 && splat_undef_at(c, id, kc, name) && !builtin_answers_ahead_of(root, name, "Kernel")))
        missed = 1;
    }
    if (!missed && !comp_chain_builtin_answers(c, k, name)) {
      int priv_ok = recv < 0 || nt_send_blind(c->nt, id) ||
                    (nt_kind(c->nt, recv) == NK_SelfNode && nt_ignore_visibility(c->nt, id));
      if (!priv_ok || (root && !builtin_answers_ahead_of(root, name, NULL)))
        missed = 1;
    }
  }
  /* If a concrete object receiver widens during or after optimistic rounds,
     let desugar_builtin_splat_forward re-check the keyword dispatch. */
  if (missed && recv >= 0 && g_infer_optimistic && !nt_int(c->nt, id, "spl_typed_wait", 0))
    nt_node_set_int((NodeTable *)c->nt, id, "spl_typed_wait", SPL_WAIT_KEYWORDS);
  return missed;
}
/* Resolve the builtin/constructor/dynamic-send count range, block-forwarding
   mode, splat-operand locality, and receiverless Kernel eligibility for
   `splat_dispatch_on_length`. Returns 0 when the call should stay on the
   existing expansion. */
static int splat_disp_resolve(Compiler *c, int id, const int *argv, int argc,
                              int sp_at, int ex, const int *range, SplatDispPlan *P) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *cnm = nt_str(nt, id, "name");
  if (!cnm || (!range && splat_keywords_missed(c, id, argv, argc, cnm))) return 0;
  memset(P, 0, sizeof *P);
  P->id = id;
  P->cnm = cnm;
  P->sp_at = sp_at;
  P->argc = argc;
  P->mhi = P->given_n = P->raise_arm = P->bxh = P->aw_val = P->krow = P->orow = P->trow = -1;
  P->blk = nt_ref(nt, id, "block");
  int blk = P->blk;
  int ctor_lo = 0;
  P->ctor = range ? -1 : splat_constructor_arity(c, nt, id, cnm, &ctor_lo);
  P->has_range = range != NULL;
  if (range) { P->lo = range[0]; P->hi = range[1]; P->spec = 1; }
  else if (P->ctor >= 0) { P->lo = ctor_lo; P->hi = P->ctor; }
  /* (a builtin's class method by its constant, ahead of the list: `File.split(*a)` is not String#split) */
  else if (splat_recv_builtin_const(c, id) && (blk < 0 || splat_class_block(c, id, blk)) &&
           splat_builtin_spec_range(c, id, cnm, &P->lo, &P->hi)) { P->spec = 1; }
  /* (told apart from a class's method of the name: ahead of the list, whose names take a block by rules of their own) */
  else if (splat_beside_rest(c, id, cnm, &P->lo, &P->hi, &P->variadic)) { P->spec = P->beside = 1; }
  else if (!splat_builtin_range(cnm, &P->lo, &P->hi, &P->variadic)) {
    if (splat_dyn_arm_range(c, id, cnm, blk >= 0, &P->lo, &P->hi, &P->variadic)) P->odyn = 1;
    /* another builtin name the list above leaves out. A block-carrying call
       asks only where its block is a Method wrapper's `&__bam_b`
       (splat_bam_block), which each arm takes (fwd_blk below); another block
       keeps the call whole, for forwards that split it by the block. */
    else if ((blk >= 0 && !splat_value_or_block_name(cnm) && !splat_bam_block(nt, blk) &&
              !splat_block_each_count(nt, cnm, blk) && !splat_counts_block(nt, cnm, blk) && !splat_class_block(c, id, blk) &&
              (!string_edit_ignores_block(nt, id, cnm) || splat_blk_other_local(c, id, blk))) ||
             !splat_builtin_spec_range(c, id, cnm, &P->lo, &P->hi)) return 0;
    else {
      int l, h;
      P->spec = 1;
      /* (a name taking any number, split beside a class's own: a longer list keeps the splat call) */
      if (nt_int(nt, id, "splat_rest_out", 0) && builtin_name_arity_span(cnm, blk >= 0, &l, &h) && (h < 0 || h > P->hi))
        P->variadic = 2;
    }
  }
  /* index, rindex and find_index take a value or a block: the empty splat is
     the block's form and one element the value's. A `&b` of a local may hold
     nil (Enumerator) or false (TypeError); `&` of anything else keeps its splat. */
  P->vob = blk >= 0 && splat_value_or_block_name(cnm);
  if (P->vob && nt_kind(nt, blk) == NK_BlockArgumentNode) {
    int bx = nt_ref(nt, blk, "expression");
    if (bx < 0 || nt_kind(nt, bx) == NK_LocalVariableReadNode) P->vob_test = 1;
    else P->vob = 0;
    P->bxl = bx >= 0 && P->vob_test;
  }
  int subst = sp_streq(cnm, "sub") || sp_streq(cnm, "sub!") || sp_streq(cnm, "gsub") || sp_streq(cnm, "gsub!");
  int none = !P->odyn && !P->spec && P->ctor < 0 && P->hi == 0;
  P->del_blk = sp_streq(cnm, "delete");
  /* (a pattern leaves a written block unused) */
  P->pat_blk = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode && splat_pattern_or_block_name(cnm);
  if (blk >= 0) {
    NodeKind bk = nt_kind(nt, blk);
    int bx = bk == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -1;
    int bx_lvar = bx >= 0 && nt_kind(nt, bx) == NK_LocalVariableReadNode;
    if (!subst && bk == NK_BlockNode && nt_pass_flag(nt, blk, NT_PF_FWD_YIELD)) P->fwd_blk = 1;
    if (!subst && bk == NK_BlockArgumentNode && cplan_builtin_call(c, id)) P->fwd_blk = 1;
    /* (a super into a builtin that takes no argument: one arm makes the call, which takes the block as written) */
    if (!subst && bk == NK_BlockNode && range && P->hi == 0 && cplan_builtin_call(c, id)) P->fwd_blk = 1;
    if (!subst && bx_lvar &&
        (sp_streq(cnm, "[]") || sp_streq(cnm, "[]=") || sp_streq(cnm, "slice") || sp_streq(cnm, "fetch") ||
         none || P->del_blk ||
         (string_edit_ignores_block(nt, id, cnm) && !splat_blk_other_local(c, id, blk)) ||
         builtin_ignores_block_at(c, id, cnm))) P->fwd_blk = 1;
    if (bk == NK_BlockNode &&
        (builtin_read_ignores_block(cnm) || string_edit_ignores_block(nt, id, cnm) || none || P->del_blk ||
         sp_streq(cnm, "fetch"))) P->fwd_blk = 1;   /* (fetch's block answers a miss at each count: a copy for each arm) */
    if (!subst && !P->fwd_blk && bx_lvar) {
      const char *bn = nt_str(nt, bx, "name");
      if (bn && sp_streq(bn, "__bam_b")) P->fwd_blk = 1;
    }
    if (splat_block_each_count(nt, cnm, blk) || splat_counts_block(nt, cnm, blk) || (P->spec && splat_class_block(c, id, blk))) P->fwd_blk = 1;
    if (!subst && !P->vob && !is_binary_operator(cnm) && !P->odyn && !P->fwd_blk && P->ctor < 0) {
      int nfix = argc - 1;
      for (int k = 0; k < argc; k++) if (nt_kind(nt, argv[k]) == NK_KeywordHashNode) nfix--;
      int store_blk = sp_streq(cnm, "store") && !builtin_ignores_block_at(c, id, cnm);
      if (nt_int(nt, id, "dyn_arm", 0) && (!builtin_read_ignores_block(cnm) || store_blk) &&
          !(nfix == 0 && splat_own_forward(c, id, ex))) P->dyn_blk = 1;
      else if (P->beside) P->dyn_blk = 1;
      else return 0;
    }
  }
  P->own_blk = !P->vob && an_call_blk_is_own_param(c, id) &&
               (P->odyn || P->dyn_blk ? !P->fwd_blk : P->fwd_blk && !nt_int(nt, id, "dyn_arm", 0));
  if (blk >= 0 && subst) P->lo = 1;
  /* insert(i, *objs) spreads at run time (emit_array_splat_mutator) */
  if (sp_streq(cnm, "insert") && sp_at > 0) return 0;
  if (nt_safe_nav(nt, id) && (nt_ref(nt, id, "receiver") < 0 || nt_attr_write(nt, id))) return 0;
  int own_rest = P->spec && an_reads_own_rest(c, comp_scope_of(c, id), ex);
  P->ex_local = (!P->spec || own_rest) && nt_kind(nt, ex) == NK_LocalVariableReadNode;
  if (P->ex_local && !own_rest && splat_local_written_param(c, ex)) P->ex_local = 0;
  /* (one whose write may not have run is nil then, which spreads nothing: held as `[*x]`) */
  if (P->ex_local && !own_rest && splat_local_maybe_unset(c, ex)) P->ex_local = 0;
  P->anm = P->ex_local ? nt_str(nt, ex, "name") : NULL;
  P->aview = P->ex_local;
  if (P->ex_local && !P->anm) return 0;
  P->adepth = P->ex_local ? nt_int(nt, ex, "depth", 0) : 0;
  P->recv = nt_ref(nt, id, "receiver");
  int kfn_lo, kfn_hi;
  P->kfn_own = P->recv < 0 && nt_int(nt, id, "kernel_recv", 0);
  if (P->recv < 0 && ((!P->kfn_own && !an_kernel_fn_own_call(c, id, cnm) && (call_target(c, id, -1, cnm, CT_TOP, NULL) >= 0 || an_user_defines_method(c, cnm))) ||
                      (!builtin_kernel_fn_span(cnm, 0, &kfn_lo, &kfn_hi) && !kernel_fn_few_counts(cnm, &kfn_lo, &kfn_hi))))
    return 0;
  /* (Kernel's select takes 1..4 where an Array's of the name takes none: a count the function does not take was an arm
     no code could be written for, and a send dropped the whole name with it) */
  int kfn = P->recv < 0 || (splat_call_on_kernel(c, id) &&
                            (builtin_kernel_fn_span(cnm, 0, &kfn_lo, &kfn_hi) || kernel_fn_few_counts(cnm, &kfn_lo, &kfn_hi)));
  if (kfn && kfn_hi >= 0 && kfn_hi <= 8 && (P->hi < kfn_lo || P->lo > kfn_hi)) { P->lo = kfn_lo; P->hi = kfn_hi; }
  return 1;
}

/* Does the keyword hash `kwh` with a `**` operand always hold a key: a written pair beside it, a `**{k: v}`, or the
   branch split_kwsplat_calls runs for a hash that is not empty? */
int kwh_never_empty(const NodeTable *nt, int kwh) {
  if (nt_int(nt, kwh, "kwsplit_full", 0)) return 1;
  int ne = 0;
  const int *el = nt_arr(nt, kwh, "elements", &ne);
  for (int e = 0; e < ne; e++) {
    if (nt_kind(nt, el[e]) != NK_AssocSplatNode) return 1;
    int v = nt_ref(nt, el[e], "value"), vn = 0;
    if (v >= 0 && nt_kind(nt, v) == NK_HashNode && nt_arr(nt, v, "elements", &vn) && vn > 0 && !nt_hash_has_splat(nt, v)) return 1;
  }
  return 0;
}

static int splat_scope_takes_keywords(const NodeTable *nt, const Scope *s) {
  int pn = s->def_node >= 0 ? nt_ref(nt, s->def_node, "parameters") : -1, kn = 0;
  if (pn >= 0) nt_arr(nt, pn, "keywords", &kn);
  return kn > 0 || s->kwrest_idx >= 0;
}
/* The names a method that call name nm reaches may be written under: nm, and what an alias of nm leads to in the class
   that has it (`alias collect_concat flat_map` makes no def collect_concat). The caller frees out */
static void splat_written_names(Compiler *c, const char *nm, ANameHash *out) {
  anh_add(out, nm);
  for (int k = 0; k < c->nclasses; k++) {
    const ClassInfo *ci = &c->classes[k];
    int side = 0;   /* 1: an instance's alias, 2: the class's */
    for (int i = 0; i < ci->naliases; i++)
      if (sp_streq(ci->alias_new[i], nm)) side |= ci->alias_sg && ci->alias_sg[i] ? 2 : 1;
    const char *to[2] = { side & 1 ? comp_resolve_alias(c, k, nm) : NULL, side & 2 ? comp_resolve_cm_alias_ex(c, k, nm, NULL) : NULL };
    for (int j = 0; j < 2; j++) if (to[j] && !anh_has(out, to[j])) anh_add(out, to[j]);
  }
}
/* Account for one user scope's positional/keyword/rest arity in the dispatch
   range. Returns 0 when the scope cannot be covered by fixed-length arms. */
static int splat_widen_one_scope(Compiler *c, const NodeTable *nt, Scope *s, SplatDispPlan *P) {
  /* (a list that is no plain local stays whole for the method, which binds any count, until the receiver is typed a
     builtin: desugar_builtin_splat_forward) */
  int typed = nt_int(nt, P->id, "spl_recv_typed", 0) && splat_builtin_arity(P->cnm) >= 0;
  if (s->rest_idx >= 0 && (P->odyn || (!P->ex_local && !typed) || (splat_builtin_arity(P->cnm) < 0 && !P->str_any)))
    return 0;
  if (s->rest_idx >= 0) P->urest = 1;
  P->nuser++;
  if (splat_scope_takes_keywords(nt, s)) P->ukw = 1;
  /* (a keyword, required or not, and a `**kw` are no positionals: neither count takes them) */
  int req, npos;
  positional_arity(c, s, &req, &npos);
  if (req < P->lo) P->lo = req;
  if (s->rest_idx >= 0) npos++;
  if (npos > P->hi) P->hi = npos;
  return 1;
}
/* Is s a top-level def a written receiver is asked ahead of? It is Object's, behind every builtin's method of the name:
   a value with none reaches it by the call as written */
static int splat_scope_behind_builtin(Compiler *c, int recv, const Scope *s) {
  return s->class_id < 0 && s->def_node >= 0 && recv >= 0 && nt_kind(c->nt, recv) != NK_SelfNode;
}
/* Is s a method of a class no value of the receiver is of, nor of a class below it (by the class facts)? */
static int splat_scope_never_recv(Compiler *c, int recv, const Scope *s) {
  if (splat_scope_behind_builtin(c, recv, s)) return 1;
  int f = nt_int(c->nt, recv, "fact_like", 0) ? (int)nt_int(c->nt, recv, "fact_like", 0) - 1 : recv;
  if (s->class_id < 0 || comp_class_is_module(c, &c->classes[s->class_id])) return 0;
  for (int k = 0; k < c->nclasses; k++)
    if (is_descendant(c, k, s->class_id) &&
        !(s->is_cmethod ? cls_fact_excludes_class_value(c, f, k) : cls_fact_excludes(c, f, k))) return 0;
  return 1;
}

/* Is s a method, or class method, of a class a test of the receiver can name? */
static int splat_scope_class_tells(Compiler *c, const Scope *s) {
  if (s->class_id < 0) return 0;
  const ClassInfo *ci = &c->classes[s->class_id];
  return ci->name && !ci->is_singleton_of && !comp_class_is_module(c, ci);
}

/* ...the methods of the program's called by one of `names` */
static int splat_widen_named(Compiler *c, SplatDispPlan *P, const ANameHash *names) {
  NodeTable *nt = (NodeTable *)c->nt;
  int id = P->id, recv = P->recv;
  const char *cnm = P->cnm;
  /* (any count reaches a method through the kept splat, so there is no count to widen; its keywords stay keywords) */
  if (P->variadic == 2) {
    for (int si = 0; si < c->nscopes && !P->ukw; si++) {
      const Scope *s = &c->scopes[si];
      P->ukw = s->name && anh_has(names, s->name) && splat_scope_takes_keywords(nt, s);
    }
    return 1;
  }
  int on_kernel = splat_call_on_kernel(c, id);
  for (int si = 0; si < c->nscopes; si++) {
    Scope *s = &c->scopes[si];
    if (!s->name || !anh_has(names, s->name)) continue;
    /* (a method whose rest no fixed count covers, of a class the receiver never is, is not this call's) */
    if (recv >= 0 && s->rest_idx >= 0 && splat_scope_never_recv(c, recv, s)) { P->npass++; continue; }
    /* (nor one the test around this copy of the call told apart: splat_rest_owner_split) */
    if (s->rest_idx >= 0 && nt_int(nt, id, "splat_rest_out", 0) && splat_scope_class_tells(c, s)) { P->npass += !nt_int(nt, id, "splat_rest_cls", 0); continue; }
    /* (a builtin takes no splat whole under its own name for the one written: a receiver that may be one keeps its
       arms, which pass the keywords on) */
    if ((s->rest_idx >= 0 || s->kwrest_idx >= 0) && !sp_streq(s->name, cnm) && !(recv >= 0 && ty_is_object(infer_type(c, recv)))) {
      if (splat_scope_takes_keywords(nt, s)) P->ukw = 1;
      continue;
    }
    if (on_kernel && !splat_scope_on_kernel(c, s)) continue;
    if (recv >= 0 && !s->is_cmethod && class_is_string_sub(c, s->class_id) &&
        (infer_type(c, recv) == TY_STRING || splat_recv_is_to_str_of_self(nt, recv) ||
         (nt_int(nt, recv, "held_recv", 0) > 0 &&
          (infer_type(c, (int)nt_int(nt, recv, "held_recv", 0) - 1) == TY_STRING ||
           splat_recv_is_to_str_of_self(nt, (int)nt_int(nt, recv, "held_recv", 0) - 1)))))
      continue;
    if (P->ctor >= 0 && splat_ctor_other_cnew(c, s, recv)) continue;
    if (splat_builtin_ctor_other_cnew(c, s, id)) continue;
    if (P->spec && splat_fw_same_scope(nt, s)) continue;
    if (splat_fiber_raise(c, recv, cnm) && !an_fiber_raise_scope(c, si)) continue;
    int cdisp = s->def_node >= 0 && nt_pass_flag(nt, s->def_node, NT_PF_COND_DISPATCH) && s->entry == ENTRY_NONE;
    int crd = splat_class_reader_entry(s, s->name);
    if (s->entry == ENTRY_DISPATCH || s->entry == ENTRY_NAMED || cdisp || crd) {
      int to[VER_MAX_ARMS + 1], ntgt = cdisp ? 0 : ver_entry_targets(c, si, to, NULL);
      size_t nl = strlen(s->name);
      for (int sj = 0; cdisp && sj < c->nscopes && ntgt < VER_MAX_ARMS; sj++) {
        const Scope *a = &c->scopes[sj];
        if (a->class_id == s->class_id && a->is_cmethod == s->is_cmethod && a->name && !strncmp(a->name, s->name, nl) &&
            a->name[nl] == '#' && a->def_node >= 0 && nt_pass_flag(nt, a->def_node, NT_PF_COND_ARM))
          to[ntgt++] = sj;
      }
      for (int ti = 0; ti < ntgt; ti++) {
        int tm = to[ti];
        if (tm < 0 || tm == si) continue;
        Scope *ts = &c->scopes[tm];
        if (ts->name && sp_streq(ts->name, s->name)) continue;
        if (ts->entry != ENTRY_NONE || ts->kwrest_idx >= 0) return 0;
        if (!splat_widen_one_scope(c, nt, ts, P)) return 0;
      }
      continue;
    }
    int cond_entry = s->def_node >= 0 && nt_pass_flag(nt, s->def_node, NT_PF_COND_DISPATCH) && s->rest_idx >= 0;
    if (s->kwrest_idx >= 0 && !cond_entry) {
      const Scope *caller = comp_scope_of(c, id);
      if (s->entry == ENTRY_TABLE && s->class_id == comp_core_class(c, CORE_STRING) &&
          is_string_boxed_reader(cnm) && caller && bam_poly_wrapper(c, caller->idx)) {
        P->variadic = 2;
        continue;
      }
      /* (a name of splat_builtin_arity's is read to the builtin's count where the dispatch declines: the
         method would get a nil for an element there is not, or lose one there is. A `**` operand that may be
         empty is left to the `**` split, whose branches come back here.) */
      int cn = 0;
      const int *cv = nt_call_args(nt, id, &cn);
      int kwh = nt_argv_kwh(nt, cv, cn);
      if (!sp_streq(cnm, "[]") &&
          (splat_builtin_arity(cnm) < 0 || P->odyn || (kwh >= 0 && nt_hash_has_splat(nt, kwh) && !kwh_never_empty(nt, kwh)))) return 0;
    }
    if (!splat_widen_one_scope(c, nt, s, P)) return 0;
  }
  if (P->hi > 8) return 0;
  if (P->urest) { P->mhi = P->hi; P->hi = 8; }
  /* (a method of the program's takes the block at every count: a copy of one written out, or the read of a local) */
  if (P->vob && P->nuser > 0) {
    if (nt_kind(nt, P->blk) == NK_BlockNode) P->fwd_blk = 1;
    else if (!P->bxl) return 0;
  }
  return 1;
}

/* Widen P->lo..P->hi to cover any program method of the same name that the
   receiver may reach. Returns 0 when a matching user method forces the call
   to keep its splat. */
static int splat_disp_widen_user_scopes(Compiler *c, SplatDispPlan *P) {
  NodeTable *nt = (NodeTable *)c->nt;
  int id = P->id, recv = P->recv;
  const char *cnm = P->cnm;
  /* A String's builtins take each argument in a slot of its own and only
     start_with? and end_with? spread a splat: past the cap a dynamic send of
     another capped name raises as the listed variadic names do. */
  if (P->variadic == 2 && P->odyn && infer_type(c, recv) == TY_STRING &&
      !sp_streq(cnm, "start_with?") && !sp_streq(cnm, "end_with?")) P->variadic = 1;
  P->blo = P->lo;
  P->bhi = P->hi;
  P->str_any = P->variadic == 1 && recv >= 0 && infer_type(c, recv) == TY_STRING;
  P->const_own = P->spec && !P->has_range && (splat_recv_builtin_const(c, id) || an_kernel_fn_own_call(c, id, cnm));
  /* (2: the receiver is typed a builtin that reaches no method of the program's: desugar_builtin_splat_forward) */
  if (P->kfn_own || P->const_own || nt_int(nt, id, "spl_recv_typed", 0) == 2 || splat_recv_is_builtin_literal(nt, id) ||
      cplan_builtin_call(c, id) || splat_recv_is_builtin_subclass(c, id, cnm) || splat_recv_nil_own(c, id, cnm))
    return 1;
  /* (a method of the program's is reached by the name written: `detect` is find by here, which finds no def detect) */
  const char *written = nt_str(nt, id, "orig_name");
  ANameHash names = {0};
  splat_written_names(c, written ? written : cnm, &names);
  int ok = splat_widen_named(c, P, &names);
  anh_free(&names);
  return ok;
}

/* Hold the receiver, non-leaf / mutation-sensitive arguments, splat operand,
   `&expr` block argument, and keyword hashes into `pre[]` in CRuby's
   evaluation order so each arm reads the held locals. */
static void splat_disp_hold_operands(Compiler *c, SplatDispPlan *P, const int *argv,
                                     int ex, int *fargs, int *pre, int *npre) {
  NodeTable *nt = (NodeTable *)c->nt;
  Scope *sc = comp_scope_of(c, P->id);
  int id = P->id, argc = P->argc, sp_at = P->sp_at;
  /* (the type of the receiver as written, ahead of its hold: asked only where keywords of the builtin's own wait on it) */
  TyKind rt = P->recv >= 0 && P->cnm && builtin_name_takes_keywords(P->cnm) && nt_argv_kwh(nt, argv, argc) >= 0 ? infer_type(c, P->recv) : TY_VOID;
  int last_run = -1;
  for (int k = 0; k < argc; k++)
    if (k == sp_at ? !P->ex_local : !splat_leaf_node(nt, argv[k]) && !kwsplat_hash_locals(c, argv[k])) last_run = k;
  P->bxh = P->blk >= 0 && nt_kind(nt, P->blk) == NK_BlockArgumentNode ? nt_ref(nt, P->blk, "expression") : -1;
  P->bxk = P->bxh >= 0 ? nt_kind(nt, P->bxh) : NK_NilNode;
  if (P->bxk == NK_LocalVariableReadNode || P->bxk == NK_NilNode || P->bxk == NK_SymbolNode) P->bxh = -1;
  if (P->bxh >= 0) last_run = argc;
  NodeKind rk = nt_kind(nt, P->recv);
  P->frecv = nt_int(nt, P->recv, "fact_like", 0) ? (int)nt_int(nt, P->recv, "fact_like", 0) - 1 : P->recv;
  int literal = P->recv < 0 ? -1 : nt_paren_single(nt, P->recv);
  int range_literal = nt_kind(nt, literal) == NK_RangeNode &&
                      nt_kind(nt, nt_ref(nt, literal, "left")) == NK_IntegerNode &&
                      nt_kind(nt, nt_ref(nt, literal, "right")) == NK_IntegerNode;
  if (P->ctor == 1 && rk == NK_ConstantPathNode && blockarg_plain_read(nt, P->recv) &&
      nt_argv_kwh(nt, argv, argc) >= 0) {
    pre[(*npre)++] = P->recv;
  } else if (P->recv >= 0 && ((!range_literal && !splat_leaf_node(nt, P->recv)) ||
                              (last_run >= 0 && nt_is_lvar_or_ivar_read_kind(rk)))) {
    P->recv = sd_hold(c, nt, sc, id, "splr", -1, P->recv, pre, npre);
  }
  P->aw_val = nt_attr_write(nt, id) && sp_at != argc - 1 ? argc - 1 : -1;
  char tn[64];
  for (int k = 0; k < argc; k++) {
    fargs[k] = argv[k];
    NodeKind ak = nt_kind(nt, k == sp_at ? ex : argv[k]);
    int held = (k < last_run || k == P->aw_val) && nt_is_lvar_or_ivar_read_kind(ak);
    if (k == sp_at && (!P->ex_local || held)) {
      snprintf(P->snm, sizeof P->snm, "__spls%s", comp_node_tag(c, id));
      pre[(*npre)++] = kwb_lv(nt, sc, P->snm, ast_array(nt, &argv[k], 1));
      P->anm = P->snm;
      P->aview = 0;
      continue;
    }
    if (k == sp_at || (splat_leaf_node(nt, argv[k]) && !held)) continue;
    /* Hash.new's capacity lowering reads the keyword's key. Hold its value
       once, but keep the explicit pair for that lowering in each arm. */
    if (P->ctor == 1 && nt_kind(nt, argv[k]) == NK_KeywordHashNode) {
      int nk = 0; const int *kv = nt_arr(nt, argv[k], "elements", &nk);
      if (nk == 1 && nt_kind(nt, kv[0]) == NK_AssocNode) {
        fargs[k] = nt_clone_subtree(nt, argv[k]);
        int pair = nt_arr(nt, fargs[k], "elements", &nk)[0];
        snprintf(tn, sizeof tn, "__spla%s_%d", comp_node_tag(c, id), k);
        pre[(*npre)++] = kwb_lv(nt, sc, tn, nt_ref(nt, pair, "value"));
        nt_node_set_ref(nt, pair, "value", kwb_lv(nt, sc, tn, -1));
        continue;
      }
    }
    fargs[k] = sd_hold(c, nt, sc, id, "spla", k, argv[k], pre, npre);
  }
  if (P->bxh >= 0) {
    P->blk = nt_new_node(nt, "BlockArgumentNode");
    nt_node_set_ref(nt, P->blk, "expression", sd_hold(c, nt, sc, id, "splb", -1, P->bxh, pre, npre));
  }
  int has_kwh = nt_argv_kwh(nt, argv, argc) >= 0;
  P->trow = has_kwh ? kwt_arm_row(c, id, P->cnm) : -1;
  /* (File.open's and File.new's keywords stay keywords: a Hash after the path would be the mode) */
  int file_kw = P->const_own && is_open_constructor(P->cnm) && nt_str_is(nt, nt_ref(nt, id, "receiver"), "name", "File");
  /* (nor those of `round(*a, **k)` on a value that may be a builtin, which takes them: a method of the program's gets
     them as the Hash any call hands it) */
  int own_kw = builtin_name_takes_keywords(P->cnm) && !is_new_name(P->cnm) &&
               (nt_int(nt, id, "spl_recv_typed", 0) || rt == TY_POLY || rt == TY_UNKNOWN);
  if (!P->ukw && P->trow < 0 && !file_kw && !own_kw &&
      (P->nuser > 0 || (P->ctor != 1 && !builtin_name_takes_keywords(P->cnm))) && argc > 1 && has_kwh) {
    snprintf(P->knm, sizeof P->knm, "__splk%s", comp_node_tag(c, id));
    int ar = splat_operand_read(c, nt, P->anm, P->adepth, P->aview);
    int kv = nt_clone_subtree(nt, fargs[argc - 1]);
    int one = ast_array(nt, &kv, 1);
    int cat = sd_call(nt, "+", nt_clone_subtree(nt, ar), &one, 1);
    int empty = sd_call(nt, "empty?", nt_clone_subtree(nt, fargs[argc - 1]), NULL, 0);
    pre[(*npre)++] = kwb_lv(nt, sc, P->knm, sd_if(nt, empty, ar, cat));
    P->anm = P->knm;
    P->aview = 0;
    P->adepth = 0;
    argc = --P->argc;
  }
  P->krow = P->nuser ? -1 : kwb_row(P->cnm);
  P->orow = P->nuser ? -1 : kwo_row(P->cnm);
  for (int k = 0; k < argc; k++) {
    if (nt_kind(nt, argv[k]) != NK_KeywordHashNode) continue;
    if (P->ctor == 1 && nt_kind(nt, fargs[k]) == NK_KeywordHashNode) continue;
    if (P->krow >= 0) {
      fargs[k] = kwb_explicit(nt, kwb_rows[P->krow][1], kwb_rows[P->krow][2], fargs[k], sc);
      continue;
    }
    int never_empty = kwh_never_empty(nt, argv[k]);
    int as = nt_new_node(nt, "AssocSplatNode");
    nt_node_set_ref(nt, as, "value", fargs[k]);
    fargs[k] = nt_new_node(nt, "KeywordHashNode");
    if (never_empty) nt_node_set_int(nt, fargs[k], "kwsplit_full", 1);
    nt_node_set_arr(nt, fargs[k], "elements", &as, 1);
  }
}

/* Allocate one CallNode arm carrying the original call's dispatch metadata
   and a cloned receiver. */
static int splat_disp_new_call(Compiler *c, const SplatDispPlan *P, int copy_loc, int copy_dyn) {
  NodeTable *nt = (NodeTable *)c->nt;
  int id = P->id, cl = nt_new_node(nt, "CallNode");
  if (copy_loc) nt_copy_loc(nt, cl, id);
  nt_node_set_str(nt, cl, "name", P->cnm);
  if (copy_dyn && nt_str(nt, id, "orig_name")) nt_node_set_str(nt, cl, "orig_name", nt_str(nt, id, "orig_name"));
  if (nt_send_blind(nt, id)) nt_set_send_blind(nt, cl, 1);
  if (nt_vis_enforce(nt, id)) nt_set_vis_enforce(nt, cl, 1);
  if (nt_int(nt, id, "dyn_arm", 0) && nt_self_receiver_made(nt, id)) nt_node_set_int(nt, cl, "self_made", 1);
  if (copy_dyn) nt_node_set_int(nt, cl, "dyn_arm", nt_int(nt, id, "dyn_arm", 0));
  if (nt_int(nt, id, "splat_rest_cls", 0)) nt_node_set_int(nt, cl, "splat_rest_cls", 1);
  if (P->is_bcall) nt_mark_builtin_call(nt, cl);
  if (cplan_pin_scope(c, id) >= 0) cplan_ver_pin(c, cl, cplan_pin_scope(c, id));
  nt_node_set_ref(nt, cl, "receiver", spl_recv_clone(c, nt, P->recv, P->frecv));
  return cl;
}

/* Is the split one call, tally(*a)'s (splat_dispatch_on_length)? */
static int splat_disp_one_call(const SplatDispPlan *P) { return sp_streq(P->cnm, "tally") && P->nuser == 0 && P->argc == 1; }
/* The else arm of a call that passed a method of the name over (npass), or that has a block at each count: `raise_arm`
   for a builtin value that has the method, and the call as written for any other, whose NoMethodError, method_missing or
   own arity answers. Of tally's one call, which every Enumerable answers, the whole split is raise_arm */
static int splat_disp_else_as_written(Compiler *c, SplatDispPlan *P, const int *fargs, int raise_arm) {
  static const char *const vals[] = { "Integer", "Float", "String", "Symbol", "Array", "Hash", "Range", "Enumerator", NULL };
  static const char *const enums[] = { "Enumerable", NULL };
  const char *const *of = splat_disp_one_call(P) ? enums : vals;
  NodeTable *nt = (NodeTable *)c->nt;
  int args[32], test = -1;
  for (int k = 0; k < P->argc; k++) {
    args[k] = nt_clone_subtree(nt, fargs[k]);
    if (k != P->sp_at) continue;
    args[k] = nt_new_node(nt, "SplatNode");
    nt_node_set_ref(nt, args[k], "expression", splat_operand_read(c, nt, P->anm, P->adepth, P->aview));
  }
  int call = splat_disp_new_call(c, P, 1, 1);
  nt_node_set_ref(nt, call, "arguments", ast_args(nt, args, P->argc));
  nt_node_set_ref(nt, call, "block", P->blk >= 0 ? nt_clone_subtree(nt, P->blk) : -1);
  nt_node_set_int(nt, call, "splat_rest_kept", 1);
  /* (a call desugar_iter_splat_args keeps stays kept, or the two would rewrite each other's without end) */
  if (nt_int(nt, P->id, "isp_kept", 0)) nt_node_set_int(nt, call, "isp_kept", 1);
  for (int k = 0; of[k]; k++) {
    int lo = 0, hi = 0; const char *le = NULL, *he = NULL;
    if (of == vals && !builtin_class_arity_spec(vals[k], P->cnm, &lo, &hi, &le, &he)) continue;
    int one = te_call(nt, spl_recv_clone(c, nt, P->recv, P->frecv), "is_a?", te_args1(nt, te_class_test(nt, of[k])), -1);
    nt_mark_builtin_call(nt, one);
    if (test >= 0) {
      int both = nt_new_node(nt, "OrNode");
      nt_node_set_ref(nt, both, "left", test);
      nt_node_set_ref(nt, both, "right", one);
      one = both;
    }
    test = one;
  }
  return test < 0 ? call : sd_if(nt, test, raise_arm, call);
}
/* Is that call made, so that only a builtin value reaches the raise: for a receiver that may be a program object? */
static int splat_disp_raise_builtin_only(Compiler *c, const SplatDispPlan *P) {
  if ((!P->npass && !splat_block_each_count(c->nt, P->cnm, P->blk) && !splat_disp_one_call(P)) || P->recv < 0 || P->ctor >= 0 || P->variadic == 2) return 0;
  TyKind rt = infer_type(c, P->frecv);
  return rt == TY_POLY || rt == TY_UNKNOWN || ty_is_object(rt);
}
/* The block an arm's call takes: a block argument of the arm's own, which a pass may rewrite for that call alone; a
   written block is the one block, where the arms may share it */
static int splat_disp_arm_block(NodeTable *nt, const SplatDispPlan *P, int own) {
  return own || nt_kind(nt, P->blk) == NK_BlockArgumentNode ? nt_clone_subtree(nt, P->blk) : P->blk;
}
/* Build the fallback (else) arm for lengths outside lo..hi: either a kept
   splat call (variadic == 2) or the ArgumentError / NotImplementedError raise. */
static int splat_disp_build_else_arm(Compiler *c, SplatDispPlan *P, const int *fargs) {
  int tally_raises = splat_disp_one_call(P) && splat_disp_raise_builtin_only(c, P);
  NodeTable *nt = (NodeTable *)c->nt;
  int id = P->id;
  P->is_bcall = cplan_builtin_call(c, id);
  P->ctor_convert = (P->ctor >= 0 || string_edit_ignores_block(nt, id, P->cnm) || (P->spec && splat_class_block(c, id, P->blk))) &&
                    P->bxk != NK_SymbolNode && P->bxk != NK_NilNode && !an_call_blk_is_own_param(c, id);
  if (P->variadic == 2) {
    int args[32];
    for (int k = 0; k < P->argc; k++) {
      if (k != P->sp_at) { args[k] = nt_clone_subtree(nt, fargs[k]); continue; }
      int rd = ast_lvar_read(nt, P->anm);
      nt_node_set_int(nt, rd, "depth", P->adepth);
      int spn = nt_new_node(nt, "SplatNode");
      nt_node_set_ref(nt, spn, "expression", rd);
      if (!P->odyn) {
        nt_node_set_int(nt, spn, "splat_lo", P->blo);
        nt_node_set_int(nt, spn, "splat_hi", P->bhi);
      }
      args[k] = spn;
    }
    int arm = splat_disp_new_call(c, P, 0, 1);
    nt_node_set_ref(nt, arm, "arguments", ast_args(nt, args, P->argc));
    nt_node_set_ref(nt, arm, "block", P->blk >= 0 ? splat_disp_arm_block(nt, P, !P->odyn) : -1);
    if (nt_int(nt, id, "tf_wait", 0) == 1 && nt_ref(nt, arm, "block") >= 0) nt_node_set_int(nt, arm, "tf_wait", 1);
    return arm;
  }
  int vlow = P->variadic == 1 && P->lo > P->fixed;
  int own = splat_disp_raise_builtin_only(c, P) && P->bhi >= P->blo;
  int mlo = own ? P->blo : P->lo, mhi = P->mhi >= 0 ? P->mhi : own ? P->bhi : P->hi;
  char msg[160];
  if (vlow) snprintf(msg, sizeof msg, ", expected %d+)", P->lo);
  else if (P->variadic) snprintf(msg, sizeof msg, "spinel: a splat of more than %d arguments into %s is not supported",
                                 P->hi - P->fixed, P->cnm);
  else if (mlo == mhi) snprintf(msg, sizeof msg, ", expected %d)", mlo);
  else snprintf(msg, sizeof msg, ", expected %d..%d)", mlo, mhi);
  int ecn = od_top_const(nt, P->variadic && !vlow ? "NotImplementedError" : "ArgumentError");
  int emn = nt_new_str_like(nt, -1, msg);
  if (!P->variadic || vlow) nt_str_freeze(nt, emn);
  if (P->idx) {
    int t12 = nt_new_str_like(nt, -1, ", expected 1..2)"), t01 = nt_new_str_like(nt, -1, ", expected 0..1)");
    if (!P->variadic) { nt_str_freeze(nt, t12); nt_str_freeze(nt, t01); }
    emn = sd_if(nt, sd_is_string(nt, P->recv), t12, t01);
  }
  if (!P->variadic || vlow) {
    int alen = sd_bcall(nt, "length", splat_operand_read(c, nt, P->anm, P->adepth, P->aview), NULL, 0);
    int given = alen;
    P->given_n = alen;
    if (P->fixed > 0) {
      int fl = ast_int(nt, P->fixed);
      given = sd_bcall(nt, "+", alen, &fl, 1);
    }
    int ts = sd_bcall(nt, "to_s", given, NULL, 0);
    int head = nt_new_frozen_str_like(nt, -1, "wrong number of arguments (given ");
    int p1 = sd_bcall(nt, "+", head, &ts, 1);
    emn = sd_bcall(nt, "+", p1, &emn, 1);
  }
  if ((P->urest && !P->variadic) || vlow) {
    char cmsg[160];
    snprintf(cmsg, sizeof cmsg, "spinel: a splat of more than %d arguments into %s is not supported",
             P->hi - P->fixed, P->cnm);
    int over[2];
    for (int k = 0; k < 2; k++) {
      int cap = ast_int(nt, P->hi - P->fixed);
      int alen = sd_bcall(nt, "length", splat_operand_read(c, nt, P->anm, P->adepth, P->aview), NULL, 0);
      over[k] = sd_bcall(nt, ">", alen, &cap, 1);
    }
    ecn = sd_if(nt, over[0], ast_const_read(nt, "NotImplementedError"), ecn);
    emn = sd_if(nt, over[1], nt_new_str_like(nt, -1, cmsg), emn);
  }
  int ea[2] = { ecn, emn };
  int arm = ast_call(nt, -1, "raise", ast_args(nt, ea, 2));
  nt_node_set_ref(nt, arm, "block", P->ctor_convert ? nt_clone_subtree(nt, P->blk) : -1);
  nt_node_set_int(nt, arm, "kernel_recv", 1);
  nt_mark_builtin_call(nt, arm);
  P->arity_marks = P->given_n >= 0 && P->recv >= 0 && P->ctor < 0 && P->nuser == 0 && !P->idx &&
                   P->hi - P->fixed >= (P->lo - P->fixed < 0 ? 0 : P->lo - P->fixed);
  if (P->arity_marks) {
    nt_node_set_int(nt, arm, "sdl_raise", 1);
    nt_node_set_int(nt, P->given_n, "sdl_given", 1);
  }
  if (P->given_n >= 0 && P->recv >= 0 && !P->odyn && P->blk < 0 && P->fixed == P->argc - 1 && sp_streq(P->cnm, "[]"))
    P->raise_arm = arm;
  /* past the cap a method of the program's with a rest parameter takes the list whole; a receiver typed a builtin
     that reaches none keeps the raise (desugar_builtin_splat_forward), and so does tally's, which only a builtin value
     reaches: the one copy of the method is the split call's */
  if ((P->urest || (P->npass && !tally_raises)) && P->recv >= 0 && P->ctor < 0 && !P->odyn && !P->is_bcall) {
    int args[32];
    for (int k = 0; k < P->argc; k++) {
      args[k] = k == P->sp_at ? nt_new_node(nt, "SplatNode") : nt_clone_subtree(nt, fargs[k]);
      if (k == P->sp_at) nt_node_set_ref(nt, args[k], "expression", splat_operand_read(c, nt, P->anm, P->adepth, P->aview));
    }
    int whole = splat_disp_new_call(c, P, 1, 1), cap = ast_int(nt, P->hi - P->fixed);
    nt_node_set_ref(nt, whole, "arguments", ast_args(nt, args, P->argc));
    nt_node_set_ref(nt, whole, "block", P->blk >= 0 ? nt_clone_subtree(nt, P->blk) : -1);
    nt_node_set_int(nt, whole, "spl_over", P->hi - P->fixed + 1);
    if (nt_int(nt, P->id, "isp_kept", 0)) nt_node_set_int(nt, whole, "isp_kept", 1);
    int alen = sd_bcall(nt, "length", splat_operand_read(c, nt, P->anm, P->adepth, P->aview), NULL, 0);
    arm = sd_if(nt, sd_bcall(nt, ">", alen, &cap, 1), whole, arm);
  }
  return arm;
}

/* Build one fixed-length arm for splat length `len`, including block
   forwarding, keyword/mapping lowerings, and `&b` / `own_blk` guards. */
static int splat_disp_build_len_arm(Compiler *c, const SplatDispPlan *P, const int *fargs, int len) {
  NodeTable *nt = (NodeTable *)c->nt;
  Scope *sc = comp_scope_of(c, P->id);
  int id = P->id, args[32], m = 0;
  for (int k = 0; k < P->argc; k++) {
    if (k != P->sp_at) { args[m++] = nt_clone_subtree(nt, fargs[k]); continue; }
    for (int i = 0; i < len; i++) {
      int rd = splat_operand_read(c, nt, P->anm, P->adepth, P->aview);
      int ix = ast_int(nt, i);
      args[m++] = sd_bcall(nt, "[]", rd, &ix, 1);
    }
  }
  int cl = splat_disp_new_call(c, P, 1, 1);
  nt_node_set_ref(nt, cl, "block",
                  P->pat_blk && P->fwd_blk && m == 1 && !P->nuser ? -1 :
                  P->fwd_blk && !(P->del_blk && m != 1 && !P->nuser) ? nt_clone_subtree(nt, P->blk) :
                  P->vob ? (m == 0 ? splat_disp_arm_block(nt, P, 0) : P->vob_test && P->bxl ? nt_clone_subtree(nt, P->blk) : -1) :
                  /* (a method of the program's takes the block with any count) */
                  P->blk >= 0 && (m == 1 || P->odyn || P->dyn_blk || P->ctor >= 0 || P->nuser) ?
                  splat_disp_arm_block(nt, P, P->dyn_blk || P->ctor_convert || P->nuser) : -1);
  if (nt_int(nt, id, "tf_wait", 0) == 1 && nt_ref(nt, cl, "block") >= 0) nt_node_set_int(nt, cl, "tf_wait", 1);
  nt_node_set_ref(nt, cl, "arguments", m > 0 ? ast_args(nt, args, m) : -1);
  if (m == 1 && nt_ref(nt, cl, "block") < 0 && !nt_int(nt, cl, "dyn_arm", 0) &&
      (sp_streq(P->cnm, "transform_keys") || sp_streq(P->cnm, "transform_keys!")) &&
      lower_transform_keys_mapping(c, cl, 2) && sp_streq(P->cnm, "transform_keys!"))
    transform_bang_splice(c, cl, 1);
  /* (and so does the one arm of a name of one count, minmax's) */
  if ((((P->vob || P->beside || splat_block_each_count(nt, P->cnm, P->blk)) && m == 0) || (P->spec && P->lo == P->hi)) &&
      nt_int(nt, id, "enum_copy", -1) >= 0) {
    int cp = (int)nt_int(nt, id, "enum_copy", -1);
    nt_node_set_int(nt, cl, "enum_copy", cp);
    if (nt_int(nt, cp, "enum_site", -1) == id) nt_node_set_int(nt, cp, "enum_site", cl);
  }
  enum_send_copy_take(nt, cl);
  if (P->krow >= 0) kwb_clone_split(c, cl, sc);
  if (P->orow >= 0) kwb_optional_split(c, cl, kwo_rows[P->orow], NULL, sc);
  if (P->trow >= 0) kwb_optional_split(c, cl, kwt_rows[P->trow], &kwt_arity[P->trow], sc);
  if (P->vob_test && m == 0) {
    int bx = nt_ref(nt, P->blk, "expression");
    int nil_blk = an_own_fwd_block_never_given(c, id);
    if (nil_blk) bx = -1;
    int test = bx >= 0 ? nt_clone_subtree(nt, bx) : sd_bcall(nt, "block_given?", -1, NULL, 0);
    int bare = splat_disp_new_call(c, P, 0, 0);
    nt_node_set_ref(nt, bare, "arguments", -1);
    nt_node_set_ref(nt, bare, "block", -1);
    if (bx >= 0) {
      int isn = sd_bcall(nt, "nil?", nt_clone_subtree(nt, bx), NULL, 0);
      int rargs[2] = { ast_const_read(nt, "TypeError"),
                       nt_new_str_like(nt, -1, "no implicit conversion of FalseClass into Proc") };
      int chk = sd_if(nt, isn, nt_new_node(nt, "NilNode"), sd_call(nt, "raise", -1, rargs, 2));
      int body[2] = { chk, bare };
      bare = ast_paren(nt, ast_stmts(nt, body, 2));
    }
    cl = nil_blk ? bare : sd_if(nt, test, cl, bare);
  } else if (P->own_blk && nt_ref(nt, cl, "block") >= 0) {
    int bare = nt_clone_subtree(nt, cl);
    nt_node_set_ref(nt, bare, "block", -1);
    an_blockless_arm_name(nt, bare, id);
    cl = an_own_fwd_block_never_given(c, id) ? bare : sd_if(nt, sd_bcall(nt, "block_given?", -1, NULL, 0), cl, bare);
  }
  return cl;
}

/* The hash of the call's one `**kw`, the method's own parameter: where it is not empty the call is made as written too,
   since a method_missing may be what takes its keywords. -1 for other keywords, -2 for none. */
static int splat_sole_kwrest(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int argc = 0, n = 0; const int *argv = call_args(nt, id, &argc);
  int kh = nt_argv_kwh(nt, argv, argc);
  if (kh < 0) return -2;
  const int *el = nt_arr(nt, kh, "elements", &n);
  int v = n == 1 && nt_kind(nt, el[0]) == NK_AssocSplatNode ? nt_ref(nt, el[0], "value") : -1;
  if (v < 0 || nt_kind(nt, v) != NK_LocalVariableReadNode) return -1;
  const Scope *s = comp_scope_of(c, id);
  const char *nm = nt_str(nt, v, "name");
  return s && nm && s->kwrest_idx >= 0 && s->pnames[s->kwrest_idx] && sp_streq(s->pnames[s->kwrest_idx], nm) &&
         !an_block_param_written(c, s, nm) ? v : -1;
}
/* Does a class have nm by an alias? That is a method with no scope of its own: a test for the classes would miss it */
int splat_name_aliased(const Compiler *c, const char *nm) {
  for (int k = 0; k < c->nclasses; k++)
    for (int i = 0; i < c->classes[k].naliases; i++) if (sp_streq(c->classes[k].alias_new[i], nm)) return 1;
  return 0;
}
/* A method of the name with a rest keeps the splat call whole, so a value of any other class had no arm for it: a
   Delegator's `target.__send__(m, *args, &block)`, in a program where one class does `extend Enumerable`. Where the
   receiver is a variable of any class, the classes that have such a method are told apart first, and only they take the
   call as written:

     target.equal?(Own) || target.is_a?(Bag) ? target.any?(*args, &block) : target.any?(*args, &block)

   the second marked to be split by its count (splat_disp_widen_user_scopes), and answered. -1 if not split. */
/* Does call id to nm bring `**` keywords the builtin of the name takes (`round(*a, **k)`), for each count's call to hand
   on? Written ones behind the lone splat are the boxed dispatch's own (spread_written_keywords). */
static int splat_hands_keywords(const NodeTable *nt, int id, const char *nm) {
  return nm && builtin_name_takes_keywords(nm) && spread_written_keywords(nt, id) < 0;
}
#define SPLAT_REST_OWNERS 16
static int splat_rest_owner_split(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int recv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block"), kw = splat_sole_kwrest(c, id);
  const char *nm = nt_str(nt, id, "name");
  if (kw != -2 && splat_hands_keywords(nt, id, nm)) kw = -2;
  if (kw == -1) return -1;
  /* (a dynamic send's arm is met before its receiver is typed) */
  TyKind rt = recv >= 0 ? infer_type(c, recv) : TY_UNKNOWN;
  if (recv < 0 || !nm || !nt_is_lvar_or_ivar_read_kind(nt_kind(nt, recv)) || nt_safe_nav(nt, id) ||
      (rt != TY_POLY && !(rt == TY_UNKNOWN && nt_int(nt, id, "dyn_arm", 0))) ||
      (blk >= 0 && nt_kind(nt, blk) != NK_BlockArgumentNode &&
       !(nt_kind(nt, blk) == NK_BlockNode && nt_pass_flag(nt, blk, NT_PF_FWD_YIELD)))) return -1;
  if (splat_name_aliased(c, nm)) return -1;
  /* the classes to tell apart, each once: by a class method's receiver (cm) or an instance of it */
  int own[SPLAT_REST_OWNERS], cm[SPLAT_REST_OWNERS], n = 0;
  for (int si = 0; si < c->nscopes; si++) {
    const Scope *s = &c->scopes[si];
    if (!s->name || s->rest_idx < 0 || !sp_streq(s->name, nm) || splat_scope_never_recv(c, recv, s)) continue;
    if (!splat_scope_class_tells(c, s)) return -1;
    for (int k = 0; k < c->nclasses; k++) {
      if (s->is_cmethod ? !is_descendant(c, k, s->class_id) || !comp_class_may_be_value(c, k) : k != s->class_id) continue;
      if (!c->classes[k].name || c->classes[k].is_singleton_of) continue;
      int have = 0;
      for (int q = 0; q < n && !have; q++) have = own[q] == k && cm[q] == !!s->is_cmethod;
      if (have) continue;
      if (n == SPLAT_REST_OWNERS) return -1;
      own[n] = k; cm[n++] = !!s->is_cmethod;
    }
  }
  int l = 0, h = -1;
  /* (a builtin with an upper bound: the arms for its counts are all it takes, where `x.push(*a)` takes a longer list whole) */
  int base = nt->count, test = -1, classes = kw < 0 && builtin_name_arity_span(nm, 0, &l, &h) && h >= 0;
  for (int q = 0; q < n; q++) {
    if (!cm[q]) classes = 0;
    int one = te_call(nt, nt_clone_subtree(nt, recv), cm[q] ? "equal?" : "is_a?",
                      te_args1(nt, te_class_test(nt, c->classes[own[q]].name)), -1);
    nt_mark_builtin_call(nt, one);
    if (test >= 0) {
      int both = nt_new_node(nt, "OrNode");
      nt_node_set_ref(nt, both, "left", test);
      nt_node_set_ref(nt, both, "right", one);
      one = both;
    }
    test = one;
  }
  if (kw >= 0) {
    int none = sd_bcall(nt, "empty?", nt_clone_subtree(nt, kw), NULL, 0), some = sd_bcall(nt, "!", none, NULL, 0);
    if (test >= 0) {
      int both = nt_new_node(nt, "OrNode");
      nt_node_set_ref(nt, both, "left", some);
      nt_node_set_ref(nt, both, "right", test);
      some = both;
    }
    test = some;
  }
  if (test < 0) return -1;
  int fl = (int)nt_int(nt, recv, "fact_like", 0), copy[2];
  for (int k = 0; k < 2; k++) {
    copy[k] = nt_clone_subtree(nt, id);
    enum_send_copy_take(nt, copy[k]);
    nt_node_set_int(nt, copy[k], k ? "splat_rest_out" : "splat_rest_kept", 1);
    if (classes) nt_node_set_int(nt, copy[k], "splat_rest_cls", 1);   /* (class methods alone: their classes are the one copy's) */
    nt_node_set_int(nt, nt_ref(nt, copy[k], "receiver"), "fact_like", fl ? fl : recv + 1);
    if (cplan_pin_scope(c, id) >= 0) cplan_ver_pin(c, copy[k], cplan_pin_scope(c, id));
  }
  /* (the call's own copy of an Enumerable definition serves the one to be split) */
  int cp = (int)nt_int(nt, id, "enum_copy", -1);
  if (cp >= 0 && nt_int(nt, cp, "enum_site", -1) == id) nt_node_set_int(nt, cp, "enum_site", copy[1]);
  if (kw >= 0) {
    int argc = 0; const int *argv = call_args(nt, copy[1], &argc);
    int keep[32], m = 0;
    for (int k = 0; k < argc && m < 32; k++) if (nt_kind(nt, argv[k]) != NK_KeywordHashNode) keep[m++] = argv[k];
    nt_node_set_ref(nt, copy[1], "arguments", ast_args(nt, keep, m));
  }
  int body = sd_if(nt, test, copy[0], copy[1]);
  int paren = ast_paren(nt, ast_stmts(nt, &body, 1));
  cplan_ver_unpin(c, id);
  nt_set_itself_call(nt, id);
  nt_node_set_ref(nt, id, "receiver", paren);
  nt_node_set_ref(nt, id, "block", -1);
  nt_node_set_ref(nt, id, "arguments", -1);
  comp_stamp_nodes_from(c, base, id);
  return copy[1];
}

/* A receiver not typed yet: the call is looked at again once it is (desugar_builtin_splat_forward) */
static void splat_typed_wait(Compiler *c, int id) {
  int recv = nt_ref(c->nt, id, "receiver");
  if (recv >= 0 && infer_type(c, recv) == TY_UNKNOWN && !nt_int(c->nt, id, "spl_recv_typed", 0))
    nt_node_set_int((NodeTable *)c->nt, id, "spl_typed_wait", SPL_WAIT_REST_OWNER);
}
static int splat_class_methods_only(Compiler *c, const char *nm) {
  for (int si = an_scopes_named_first(c, nm); si >= 0; si = an_scopes_named_next(c, nm, si))
    if (!c->scopes[si].is_cmethod) return 0;
  return 1;
}
/* The call split by splat_rest_owner_split, and its second copy by its count */
static int splat_rest_owner_apart(Compiler *c, int id, int sp_at, const int *range) {
  if (nt_int(c->nt, id, "cext_struct_alloc", 0)) return 0;   /* (no class's own new: user_new_at) */
  int other = splat_rest_owner_split(c, id), on = 0;
  if (other < 0) {
    /* (beside class methods alone, whose call has no dispatch that spreads the list; one with a block is left as it is) */
    if (nt_ref(c->nt, id, "block") < 0 && splat_class_methods_only(c, nt_str(c->nt, id, "name"))) splat_typed_wait(c, id);
    return 0;
  }
  const int *oa = call_args(c->nt, other, &on);
  splat_dispatch_on_length(c, other, oa, on, sp_at, nt_ref(c->nt, oa[sp_at], "expression"), range);
  return 1;
}
/* ...where a method of the name with a rest is what keeps the call whole: without those it would be split by its count */
static int splat_rest_owner_dispatch(Compiler *c, int id, const int *argv, int argc, int sp_at, int ex, const int *range) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || nt_int(nt, id, "splat_rest_out", 0) || splat_name_aliased(c, nm)) return 0;
  int rest = 0;
  for (int si = an_scopes_named_first(c, nm); si >= 0 && !rest; si = an_scopes_named_next(c, nm, si))
    rest = c->scopes[si].rest_idx >= 0;
  if (!rest) return 0;
  SplatDispPlan Q;
  nt_node_set_int(nt, id, "splat_rest_out", 1);
  int serves = splat_disp_resolve(c, id, argv, argc, sp_at, ex, range, &Q) && splat_disp_widen_user_scopes(c, &Q);
  nt_node_set_int(nt, id, "splat_rest_out", 0);
  if (!serves) return 0;
  if (splat_rest_owner_apart(c, id, sp_at, range)) return 1;
  splat_typed_wait(c, id);
  return 0;
}

/* Length dispatch adds nodes on every rewrite. Check for class values
   in the input once, before those edits invalidate the call plan memo. */
static int splat_has_aref_classes(Compiler *c) {
  static const Compiler *owner;
  static int present;
  if (c->has_arysub) return 1;
  if (owner != c) {
    present = cplan_core_aref_class_valued(c);
    owner = c;
  }
  return present;
}

/* Each count's copy of a block has the splats the block was written with (`a.sum(*i) { |r| r.sum(*i) }`): split those in
   the blocks of the calls of name made since base. (Not every call made: the one kept as written has the splat itself.) */
static void splat_expand_in_copies(Compiler *c, int base, const char *name) {
  NodeTable *nt = (NodeTable *)c->nt;
  for (int k = base, n0 = nt->count; k < n0; k++) {
    const char *kn = nt_kind(nt, k) == NK_CallNode ? nt_str(nt, k, "name") : NULL;
    int blk = kn && sp_streq(kn, name) ? nt_ref(nt, k, "block") : -1, n = 0;
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
    int *ids = nt_subtree_ids(nt, &blk, 1, &n);
    for (int i = 0; ids && i < n; i++) expand_static_splat_args(c, ids[i], ids[i] + 1);
    free(ids);
  }
}

int splat_dispatch_on_length(Compiler *c, int id, const int *argv, int argc,
                             int sp_at, int ex, const int *range) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (nt_int(nt, id, "splat_rest_kept", 0)) return 0;
  SplatDispPlan P;
  if (!splat_disp_resolve(c, id, argv, argc, sp_at, ex, range, &P)) return 0;
  /* `Array[*a]` is Array.[], which takes any count: rewrite to `[*a]`. */
  if (sp_streq(P.cnm, "[]") && P.blk < 0 && nt_kind(nt, P.recv) == NK_ConstantReadNode &&
      nt_name_is(nt, P.recv, SYM_ARRAY) && const_node_class_index(c, P.recv) < 0) {
    int *el = sp_xmalloc(sizeof(int) * (size_t)(argc ? argc : 1));
    memcpy(el, argv, sizeof(int) * (size_t)argc);
    nt_node_reset(nt, id, "ArrayNode");
    nt_node_set_arr(nt, id, "elements", el, argc);
    free(el);
    return 1;
  }
  int whole = !splat_disp_widen_user_scopes(c, &P);
  if (whole || (P.npass && splat_sole_kwrest(c, id) != -2 && !splat_hands_keywords(nt, id, P.cnm))) {
    if (whole) {
      /* (only where the call would then be split) */
      SplatDispPlan Q;
      nt_node_set_int(nt, id, "splat_rest_out", 1);
      int serves = splat_disp_resolve(c, id, argv, argc, sp_at, ex, range, &Q) && splat_disp_widen_user_scopes(c, &Q);
      nt_node_set_int(nt, id, "splat_rest_out", 0);
      if (!serves) return 0;
    }
    if (nt_int(nt, id, "splat_rest_out", 0)) return 0;
    return splat_rest_owner_apart(c, id, sp_at, range);
  }
  /* A send of a name shared by builtin and user methods still needs
     receiver lookup outside the fixed counts. Keep the splat there so
     an object without the method reaches method_missing. */
  if (P.odyn && P.nuser && !P.variadic && P.recv >= 0) P.variadic = 2;
  P.idx = is_string_index(P.cnm) && call_target(c, id, -1, P.cnm, CT_TOP, NULL) < 0;
  for (int si = 0; P.idx && si < c->nscopes; si++)
    if (c->scopes[si].name && sp_streq(c->scopes[si].name, P.cnm)) P.idx = 0;
  P.fixed = argc - 1;
  for (int k = 0; k < argc; k++) if (nt_kind(nt, argv[k]) == NK_KeywordHashNode) P.fixed--;
  int base = nt->count, pre[32], npre = 0, fargs[24];
  int safe = nt_safe_nav(nt, id), trecv = P.recv;
  splat_disp_hold_operands(c, &P, argv, ex, fargs, pre, &npre);
  int head = P.recv != trecv;   /* (the receiver's hold is the first) */
  int arm = splat_disp_build_else_arm(c, &P, fargs);
  int apart = splat_disp_raise_builtin_only(c, &P);
  if (apart && !splat_disp_one_call(&P)) arm = splat_disp_else_as_written(c, &P, fargs, arm);
  /* built from the longest count down, each arm the else of the next */
  int first_len = P.lo - P.fixed < 0 ? 0 : P.lo - P.fixed;
  /* tally(*a) is one call, `tally(a.length == 0 ? {} : a[0])`: the call has one copy of the Enumerable method, which two
     counts' calls would both need */
  int one_call = splat_disp_one_call(&P);
  if (one_call && P.own_blk) P.blk = -1, P.own_blk = P.fwd_blk = 0;   /* (tally takes no notice of a block) */
  for (int len = P.hi - P.fixed; len >= (one_call ? 1 : first_len); len--) {
    int cl = splat_disp_build_len_arm(c, &P, fargs, len);
    if (one_call) {
      int an = nt_ref(nt, cl, "arguments"), n = 0, given = nt_arr(nt, an, "arguments", &n)[0], zero = ast_int(nt, 0);
      int none = nt_new_node(nt, "HashNode");
      nt_node_set_arr(nt, none, "elements", NULL, 0);
      int count = sd_bcall(nt, "length", splat_operand_read(c, nt, P.anm, P.adepth, P.aview), NULL, 0);
      int arg = sd_if(nt, sd_bcall(nt, "==", count, &zero, 1), none, given);
      nt_node_set_arr(nt, an, "arguments", &arg, 1);
      int cp = (int)nt_int(nt, id, "enum_copy", -1);
      if (cp >= 0) {
        nt_node_set_int(nt, cl, "enum_copy", cp);
        if (nt_int(nt, cp, "enum_site", -1) == id) nt_node_set_int(nt, cp, "enum_site", cl);
      }
      int two = ast_int(nt, 2), size = sd_bcall(nt, "length", splat_operand_read(c, nt, P.anm, P.adepth, P.aview), NULL, 0);
      arm = sd_if(nt, sd_bcall(nt, "<", size, &two, 1), cl, arm);
      if (apart) arm = splat_disp_else_as_written(c, &P, fargs, arm);
      break;
    }
    int alen = sd_bcall(nt, "length", splat_operand_read(c, nt, P.anm, P.adepth, P.aview), NULL, 0);
    int lit = ast_int(nt, len);
    arm = sd_if(nt, sd_bcall(nt, "==", alen, &lit, 1), cl, arm);
  }
  if (P.arity_marks) nt_node_set_int(nt, arm, "sdl_disp", P.fixed + 1);
  if (P.raise_arm >= 0) {
    nt_node_set_int(nt, P.raise_arm, "sdl_idx_raise", 1);
    nt_node_set_int(nt, P.given_n, "sdl_idx_given", 1);
    nt_node_set_int(nt, arm, "sdl_idx", sp_at + 1);
    nt_node_set_int(nt, arm, "sdl_idx_fixed", P.fixed);
  }
  /* Class constructors and Dir.[] take a vector, independent of the
     instance index arities. Test the held receiver before the length
     dispatch, leaving records, user methods and instances on that path. */
  if (P.recv >= 0 && is_aref_name(P.cnm) && !nt_is_const_ref_kind(nt_kind(nt, P.frecv)) &&
      splat_has_aref_classes(c)) {
    TyKind rt = infer_type(c, P.frecv);
    if (rt == TY_CLASS || rt == TY_POLY || rt == TY_UNKNOWN) {
      int rc = spl_recv_clone(c, nt, P.recv, P.frecv);
      int test = ast_call(nt, -1, "__class#aref?", ast_args(nt, &rc, 1));
      int items[24];
      for (int k = 0; k < argc; k++) {
        if (k != sp_at) items[k] = nt_clone_subtree(nt, fargs[k]);
        else {
          items[k] = nt_new_node(nt, "SplatNode");
          nt_node_set_ref(nt, items[k], "expression", splat_operand_read(c, nt, P.anm, P.adepth, P.aview));
        }
      }
      int av[] = { spl_recv_clone(c, nt, P.recv, P.frecv), ast_array(nt, items, argc) };
      int build = ast_call(nt, -1, "__class#aref", ast_args(nt, av, 2));
      nt_copy_loc(nt, test, id);
      nt_copy_loc(nt, build, id);
      arm = sd_if(nt, test, build, arm);
    }
  }
  pre[npre++] = arm;
  if (P.aw_val >= 0) pre[npre++] = nt_clone_subtree(nt, fargs[P.aw_val]);
  /* `x&.m(*a)`: nil for a nil x, whose arguments do not run */
  if (safe) {
    pre[head] = sd_safe_nav(nt, P.recv, pre + head, npre - head);
    npre = head + 1;
    nt_set_safe_nav(nt, id, 0);
  }
  int paren = ast_paren(nt, ast_stmts(nt, pre, npre));
  cplan_ver_unpin(c, id);
  nt_set_itself_call(nt, id);
  nt_node_set_ref(nt, id, "receiver", paren);
  nt_node_set_ref(nt, id, "block", -1);
  nt_node_set_ref(nt, id, "arguments", -1);
  comp_stamp_nodes_from(c, base, id);
  if (P.fwd_blk && nt_kind(nt, P.blk) == NK_BlockNode) splat_expand_in_copies(c, base, P.cnm);
  return 1;
}
/* Is the call `recv.m(*rest, &block)` (or with no block), rest the
   enclosing method's own rest parameter and block its own `&block`? */
static int splat_own_forward(Compiler *c, int id, int ex) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (nt_ref(nt, id, "receiver") < 0 || nt_kind(nt, ex) != NK_LocalVariableReadNode) return 0;
  Scope *ms = comp_scope_of(c, id);
  const char *rest = nt_str(nt, ex, "name");
  if (!ms || !rest || !comp_scope_rest_param_is(ms, rest)) return 0;
  return nt_ref(nt, id, "block") < 0 || an_call_blk_is_own_param(c, id);
}
/* A forward expand_static_splat_args left to desugar_builtin_splat_forward
   (spl_fwd_deferred) that the lowering did not take, its receiver no
   program object whose method takes the splat as it is (a value of more
   than one class, a builtin of counts the lowering does not spread): the
   refusal it had before the receiver was typed. */
void refuse_deferred_splat_forwards(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    if (!nt_int(nt, id, "spl_fwd_deferred", 0)) continue;
    int recv = nt_ref(nt, id, "receiver"), argc = 0;
    const int *av = call_args(nt, id, &argc);
    if (recv < 0 || argc < 1 || (argc > 1 && !nt_int(nt, av[1], "kwsplit_full", 0)) || nt_kind(nt, av[0]) != NK_SplatNode) continue;
    if (ty_is_object(infer_type(c, recv))) continue;
    unsupported_feature(c, id, "splat whose length is not known at compile time, into a fixed-arity builtin");
  }
}
/* Kernel#printf or IO#printf with a splat among its arguments (`printf(*args)`, a
   Method's wrapper `printf(*__bam_r)`) takes any count, which its emitter
   reads one by one: the Array went to the format slot as a value. It is
   printf("%s", Kernel.format(*args)), the text Kernel#format makes of the
   same list; a list that may be empty (the splat first) prints nothing,
   where format would raise for the missing format. IO#printf raises for
   it, as format does. */
/* Is r, the receiver of a printf, an IO whose printf is the builtin's (no
   reopening of IO's family defines one)? IO#printf takes the list
   Kernel#printf does, and writes it to the receiver. */
static int splat_printf_io(Compiler *c, int id, int r) {
  return infer_type(c, r) == TY_IO && io_reopen_class(c, id, "printf") < 0;
}
/* Does the class (or its class side) whose method makes the receiverless printf call id define printf, itself, on
   its chain or in a module the chain mixes in? */
static int splat_printf_own(Compiler *c, int id) {
  const Scope *es = comp_scope_of(c, id);
  if (!es || es->class_id < 0) return 0;
  if (es->is_cmethod) return call_target(c, id, es->class_id, "printf", CT_CMETHOD, NULL) >= 0;
  if (call_target(c, id, es->class_id, "printf", 0, NULL) >= 0) return 1;
  for (int cur = es->class_id, d = 0; cur >= 0 && cur < c->nclasses && d < 64; cur = c->classes[cur].parent, d++) {
    int n = 0;
    const LrMixin *mx = elab_class_mixins(c, cur, &n);
    for (int i = 0; i < n; i++) {
      int mod = mx[i].kind == LR_INCLUDE || mx[i].kind == LR_PREPEND ? elab_mixin_module(c, &mx[i]) : -1;
      if (mod >= 0 && call_target(c, id, mod, "printf", 0, NULL) >= 0) return 1;
    }
    if (c->classes[cur].parent == cur) break;
  }
  return 0;
}
/* Does a class below the one whose method makes the receiverless printf call id define printf itself? */
static int splat_printf_below(Compiler *c, int id) {
  const Scope *es = comp_scope_of(c, id);
  if (!es || es->class_id < 0) return 0;
  int nd = 0;
  const int *ds = comp_descendants(c, es->class_id, &nd);
  for (int i = 0; i < nd; i++)
    if (ds[i] != es->class_id && call_target(c, id, ds[i], "printf", CT_OWN | (es->is_cmethod ? CT_CMETHOD : 0), NULL) >= 0) return 1;
  return 0;
}
static void splat_printf_as_format(Compiler *c, int id, const int *argv, int argc, int sp_at) {
  NodeTable *nt = (NodeTable *)c->nt;
  int r = nt_ref(nt, id, "receiver");
  if (nt_ref(nt, id, "block") >= 0) return;
  /* (the builtin's: not a top-level printf of the program's, nor another receiver's) */
  int io = r >= 0 && !(nt_kind(nt, r) == NK_ConstantReadNode && nt_name_is(nt, r, SYM_KERNEL));
  if (r < 0 ? call_target(c, id, -1, "printf", CT_TOP, NULL) >= 0 : io && !splat_printf_io(c, id, r)) return;
  /* (nor the printf of the class whose method makes the call, or of a module its chain mixes in:
     `def go(...) = printf(...)`) */
  if (r < 0 && c->an.printf_wait != PRINTF_REST) {
    /* (nor the printf of a class below, whose instances run the method too: the classes' parents are not known when the
       splats are first spread, so the call waits for them, and then for desugar_bare_kernel_split to part it) */
    if (c->an.printf_wait == PRINTF_EARLY ? an_scopes_named_first(c, "printf") >= 0 || an_user_defines_method(c, "printf")
                                          : splat_printf_below(c, id)) {
      nt_pass_flag_set(nt, id, NT_PF_PRINTF_WAIT);
      return;
    }
  }
  if (r < 0 && splat_printf_own(c, id)) return;
  for (int k = 0; k < argc; k++)
    if (nt_kind(nt, argv[k]) == NK_KeywordHashNode || nt_kind(nt, argv[k]) == NK_BlockArgumentNode) return;
  int ex = nt_ref(nt, argv[sp_at], "expression");
  if (sp_at == 0 && !io && (ex < 0 || !nt_is_lvar_or_ivar_read_kind(nt_kind(nt, ex)))) return;
  int base = nt->count;
  int kr = ast_const_read(nt, "Kernel");
  int fargs = ast_args(nt, argv, argc);
  int fmt = ast_call(nt, kr, "format", fargs);
  nt_mark_builtin_call(nt, fmt);
  int text = fmt;
  if (sp_at == 0 && !io) {
    int empty = ast_call(nt, nt_clone_subtree(nt, ex), "empty?", -1);
    int ifn = nt_new_node(nt, "IfNode"), el = nt_new_node(nt, "ElseNode");
    int blank = ast_str(nt, "");
    nt_node_set_ref(nt, el, "statements", ast_stmts(nt, &fmt, 1));
    nt_node_set_ref(nt, ifn, "predicate", empty);
    nt_node_set_ref(nt, ifn, "statements", ast_stmts(nt, &blank, 1));
    nt_node_set_ref(nt, ifn, "subsequent", el);
    text = ast_paren(nt, ast_stmts(nt, &ifn, 1));
  }
  int pargs[2] = { ast_str(nt, "%s"), text };
  int na = ast_args(nt, pargs, 2);
  nt_node_set_ref(nt, id, "arguments", na);
  comp_grow_node_arrays(c);
  comp_stamp_nodes_from(c, base, id);
  comp_node_set_class(c, kr, comp_class_ref_from_core(c, CORE_KERNEL));
}
/* Does a class call id's receiver may hold answer the name with a method of
   the program's, as the call's lookup meets it at the site (call_target)? */
static int quant_recv_class_answers(Compiler *c, int id, const char *name) {
  int nk = 0;
  const int *ks = poly_recv_classes(c, id, &nk);
  for (int i = 0; i < (ks ? nk : c->nclasses); i++) {
    int k = ks ? ks[i] : i;
    if (k >= 0 && k < c->nclasses && call_target(c, id, k, name, 0, NULL) >= 0) return 1;
  }
  return 0;
}
/* `r.none?(*a) { }` (any?, all?, one?) whose length dispatch declined, a
   method of the program of the name taking a rest: an empty list is the
   block's form and any other the pattern's, where CRuby leaves the block
   unused. The block's form is the call of its own a written one is, so
     (t = r; s = [*a]; s.empty? ? t.none? { } : t.none?(*s) { })
   the second call marked qsplat_nonempty: a builtin value's arm per count
   there is the pattern's (emit_poly_builtin_default_spread), and the
   program's method takes the list and the block as written. Left whole,
   no builtin arm took the block and a Hash's none? raised NoMethodError. */
static int quant_splat_block_split(Compiler *c, int id, const int *argv, int argc, int ex) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *cnm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block");
  if (!cnm || !is_quantifier(cnm) || argc != 1 || nt_kind(nt, argv[0]) != NK_SplatNode || recv < 0 || blk < 0 ||
      nt_safe_nav(nt, id) || nt_int(nt, id, "qsplat_nonempty", 0) || !quant_recv_class_answers(c, id, cnm)) return 0;
  /* (a `&` operand that runs code runs once, after the list: left whole) */
  if (nt_kind(nt, blk) == NK_BlockArgumentNode) {
    int bx = nt_ref(nt, blk, "expression");
    NodeKind bk = bx >= 0 ? nt_kind(nt, bx) : NK_NilNode;
    if (bk != NK_LocalVariableReadNode && bk != NK_NilNode && bk != NK_SymbolNode) return 0;
  }
  else if (nt_kind(nt, blk) != NK_BlockNode) return 0;
  Scope *sc = comp_scope_of(c, id);
  int base = nt->count, encl = c->nscope[id];
  int pre[3], npre = 0;
  int frecv = nt_int(nt, recv, "fact_like", 0) ? (int)nt_int(nt, recv, "fact_like", 0) - 1 : recv;
  if (!splat_leaf_node(nt, recv) || nt_is_lvar_or_ivar_read_kind(nt_kind(nt, recv)))
    recv = sd_hold(c, nt, sc, id, "sqr", -1, recv, pre, &npre);
  int own_rest = an_reads_own_rest(c, sc, ex);
  int lst = own_rest ? ex : sd_hold(c, nt, sc, id, "sqa", -1, ast_array(nt, &argv[0], 1), pre, &npre);
  int empty = sd_bcall(nt, "empty?", nt_clone_subtree(nt, lst), NULL, 0);
  int fwd_own = (nt_kind(nt, blk) == NK_BlockNode && nt_pass_flag(nt, blk, NT_PF_FWD_YIELD)) || an_call_blk_is_own_param(c, id);
  int arms[2];
  for (int k = 0; k < 2; k++) {
    int cl = nt_new_node(nt, "CallNode");
    nt_node_set_str(nt, cl, "name", cnm);
    if (nt_str(nt, id, "orig_name")) nt_node_set_str(nt, cl, "orig_name", nt_str(nt, id, "orig_name"));
    if (nt_send_blind(nt, id)) nt_set_send_blind(nt, cl, 1);
    if (nt_vis_enforce(nt, id)) nt_set_vis_enforce(nt, cl, 1);
    nt_node_set_int(nt, cl, "dyn_arm", nt_int(nt, id, "dyn_arm", 0));
    nt_node_set_ref(nt, cl, "receiver", spl_recv_clone(c, nt, recv, frecv));
    nt_node_set_ref(nt, cl, "block", k == 0 ? blk : nt_clone_subtree(nt, blk));
    if (k == 0) {
      nt_node_set_ref(nt, cl, "arguments", -1);
      /* the block's form is the call the site's copy of the Enumerable
         method serves */
      int cp = (int)nt_int(nt, id, "enum_copy", -1);
      if (cp >= 0) {
        nt_node_set_int(nt, cl, "enum_copy", cp);
        if (nt_int(nt, cp, "enum_site", -1) == id) nt_node_set_int(nt, cp, "enum_site", cl);
      }
      enum_send_copy_take(nt, cl);
    }
    else {
      int spn = nt_new_node(nt, "SplatNode");
      nt_node_set_ref(nt, spn, "expression", nt_clone_subtree(nt, lst));
      int an = nt_new_node(nt, "ArgumentsNode");
      nt_node_set_arr(nt, an, "arguments", &spn, 1);
      nt_node_set_ref(nt, cl, "arguments", an);
      nt_node_set_int(nt, cl, "qsplat_nonempty", 1);
    }
    /* (the method's own block handed on, nil where its caller gave none:
       the call is then the blockless one, as CRuby makes `r.none?(&nil)`,
       where the literal a forward became yielded to no block) */
    if (fwd_own) {
      int bare = nt_clone_subtree(nt, cl);
      nt_node_set_ref(nt, bare, "block", -1);
      an_blockless_arm_name(nt, bare, id);
      cl = an_own_fwd_block_never_given(c, id) ? bare : sd_if(nt, sd_bcall(nt, "block_given?", -1, NULL, 0), cl, bare);
    }
    arms[k] = cl;
  }
  pre[npre++] = sd_if(nt, empty, arms[0], arms[1]);
  int paren = ast_paren(nt, ast_stmts(nt, pre, npre));
  /* the call becomes a transparent alias of the conditional's value */
  nt_set_itself_call(nt, id);
  nt_node_set_ref(nt, id, "receiver", paren);
  nt_node_set_ref(nt, id, "block", -1);
  nt_node_set_ref(nt, id, "arguments", -1);
  comp_stamp_new_scope(c, base, encl);
  /* (the pattern's call spreads its list as any splat call does) */
  expand_static_splat_args(c, base, nt->count);
  return 1;
}
/* A dynamic send's arm `t.m(*args, **kw, &block)` that no lowering takes
   with its `**` operand (desugar_builtin_splat_forward), of a name no
   method of which takes keywords (desugar_dynamic_send's dsend_kwless_args):
   it takes the list kwsplat_hold_kwless_list held instead, `kw.empty? ?
   args : [*args, {**kw}]`, where it had passed the operand as one more
   positional, empty or not. Answers whether it did. */
int dsend_kwless_fallback(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *qn0 = nt_str(nt, id, "dsend_kwless_args");
  int an = nt_ref(nt, id, "arguments"), argc = 0;
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &argc) : NULL;
  if (!qn0 || !qn0[0] || argc != 2 || nt_kind(nt, av[0]) != NK_SplatNode || nt_kind(nt, av[1]) != NK_KeywordHashNode) return 0;
  char qn[128];
  snprintf(qn, sizeof qn, "%s", qn0);
  nt_node_set_str(nt, id, "dsend_kwless_args", "");
  int rd = nt_new_node(nt, "LocalVariableReadNode"), sp = rd >= 0 ? nt_new_node(nt, "SplatNode") : -1;
  if (sp < 0) return 0;
  nt_node_set_str(nt, rd, "name", qn);
  nt_node_set_int(nt, rd, "depth", 0);
  nt_node_set_ref(nt, sp, "expression", rd);
  comp_stamp_nodes_from(c, rd, id);
  /* (the send's operands are every arm's: this arm's list lets go of them) */
  nt_node_set_arr(nt, an, "arguments", &sp, 1);
  return 1;
}
/* Is call id's block argument the `&` of its def's own block parameter: an
   anonymous `&`, or a read of the parameter's name? */
static int splat_own_block_param(NodeTable *nt, int id) {
  int ba = nt_ref(nt, id, "block");
  if (ba < 0 || nt_kind(nt, ba) != NK_BlockArgumentNode) return 0;
  const int *par = nt_parents(nt);
  int d = par[id];
  while (d >= 0 && nt_kind(nt, d) != NK_DefNode) {
    NodeKind k = nt_kind(nt, d);
    if (k == NK_BlockNode || k == NK_LambdaNode || k == NK_ClassNode || k == NK_ModuleNode ||
        k == NK_SingletonClassNode || k == NK_ProgramNode) return 0;
    d = par[d];
  }
  int ps = d >= 0 ? nt_ref(nt, d, "parameters") : -1;
  int bp = ps >= 0 ? nt_ref(nt, ps, "block") : -1;
  if (bp < 0) return 0;
  int ex = nt_ref(nt, ba, "expression");
  const char *bn = nt_str(nt, bp, "name");
  if (ex < 0) return !bn || !*bn;
  return bn && *bn && nt_kind(nt, ex) == NK_LocalVariableReadNode && nt_int(nt, ex, "depth", 0) == 0 &&
         sp_streq(nt_str(nt, ex, "name"), bn);
}
/* A reopened Enumerator may supply new through an alias or extend.
   Keep the arguments intact until those methods are registered. The
   mark follows copies of the call into a mixin's includers. */
int keep_yielder_args(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (nt_pass_flag(nt, id, NT_PF_YIELDER_WAIT)) return 1;
  if (cplan_yielder_call(c, id, NULL) != CY_PUSH) return 0;
  if (comp_class_c_name_exists(c, "Enumerator")) nt_pass_flag_set(nt, id, NT_PF_YIELDER_WAIT);
  return 1;
}

/* May a block around call id, inside its def or class body, run with another object as self: one an instance_eval or
   Class.new runs, or, where the program hands some block on to such a call (`o.instance_exec(&b)`), a proc or lambda or
   one given to a method of the program that takes a block by name? A method that only yields leaves self as it is. */
static int splat_self_may_move(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int hands = 0;
  NT_FOREACH_KIND(nt, NK_BlockArgumentNode, b) {
    const char *to = par[b] >= 0 && nt_kind(nt, par[b]) == NK_CallNode ? nt_str(nt, par[b], "name") : NULL;
    hands |= !to || is_self_rebinding_call(to) || is_new_name(to) || is_send_family(to) || sp_streq(to, "define_method");
  }
  for (int p = par[id]; p >= 0; p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_DefNode || k == NK_SingletonClassNode || nt_is_class_or_mod_kind(k)) return 0;
    if (k != NK_BlockNode && k != NK_LambdaNode) continue;
    int u = par[p];
    const char *cn = k == NK_BlockNode && u >= 0 && nt_kind(nt, u) == NK_CallNode ? nt_str(nt, u, "name") : NULL;
    if (k == NK_LambdaNode || (cn && (sp_streq(cn, "proc") || sp_streq(cn, "lambda")))) {
      if (hands) return 1;
      continue;
    }
    if (!cn || is_self_rebinding_call(cn) || is_new_name(cn) || sp_streq(cn, "define_method") || sp_streq(cn, "define")) return 1;
    if (!hands) continue;
    NT_FOREACH_KIND(nt, NK_DefNode, d) {
      int ps = sp_streq(nt_str(nt, d, "name"), cn) ? nt_ref(nt, d, "parameters") : -1;
      if (ps >= 0 && (nt_ref(nt, ps, "block") >= 0 || nt_kind(nt, nt_ref(nt, ps, "keyword_rest")) == NK_ForwardingParameterNode)) return 1;
    }
  }
  return 0;
}
/* Does self of class k, the class itself with cm, answer call id's name by a method of the program's? 2 for one that
   takes a rest */
static int splat_self_answers(Compiler *c, int id, int k, const char *name, int cm) {
  MethodLookup ml = { .def_class = -1 };
  int mi = call_target(c, id, k, name, cm ? CT_CMETHOD : 0, &ml);
  const char *root = comp_super_builtin_root(c, k, NULL);
  /* (one that may not be there yet leaves a name to the builtin only under a builtin class) */
  if (mi < 0 || (ml.unsure && (cm || (root && !is_object_root(root)))) || ml.def_class < 0 || c->classes[ml.def_class].core_slot >= 0) return 0;
  return c->scopes[mi].rest_idx >= 0 ? 2 : 1;
}
/* Is call id, bare or on self, of a method its self has from the program (`def count(*a)`, `def many(*a) = count(*a)`):
   an instance of the class around it, the class or module itself in a method or a body of its own, or, in a module's
   instance method, one of every class that includes the module? Not in a block whose self may be another
   (splat_self_may_move). The method takes the splat as it is: read into a builtin's counts of the name, a list passed on
   only its first elements, and an empty one a nil. */
static int splat_own_class_method(Compiler *c, int id, const char *name) {
  const NodeTable *nt = c->nt;
  int r = nt_ref(nt, id, "receiver");
  if ((r >= 0 && nt_kind(nt, r) != NK_SelfNode) || id >= c->node_cap) return 0;
  Scope *s = comp_scope_of(c, id);
  int body = s && !s->name ? self_class_body(c, id) : -1;
  int k = body >= 0 ? body : s && s->name ? s->class_id : -1, cm = body >= 0 || (k >= 0 && s->is_cmethod);
  if (k < 0 || splat_self_may_move(c, id)) return 0;
  int own = splat_self_answers(c, id, k, name, cm);
  if (cm || !comp_class_is_module(c, &c->classes[k])) return own == 2;
  int rest = own == 2;
  for (int i = 0; i < c->nclasses; i++) {
    if (i == k || comp_class_is_module(c, &c->classes[i]) || !class_includes_module(c, i, k)) continue;
    int a = splat_self_answers(c, id, i, name, 0);
    /* (the module's own method is ahead of what is above the class, but not of a builtin class's that is reopened) */
    if (!a && (!own || c->classes[i].core_slot >= 0)) return 0;
    rest |= a == 2;
  }
  return rest;
}
/* May the bare call id in method s be of a method of the program's that the class takes from above it, from a class below
   or by a mixin, none of them on record yet, or one of whatever self a block runs with? A name splat_builtin_arity reads
   to a count, which some class or module of the program defines and which is no function of Kernel's, in a program where no class under a
   builtin could be self here. */
static int splat_name_from_above(Compiler *c, const Scope *s, const char *name) {
  if (splat_builtin_arity(name) < 0 || core_method_vis("Kernel", name, 0, NULL) == 4) return 0;
  int some = 0;
  for (int i = 0; i < c->nscopes && !some; i++) {
    const Scope *d = &c->scopes[i];
    some = d->name && d->class_id >= 0 && c->classes[d->class_id].core_slot < 0 && sp_streq(d->name, name);
  }
  if (!some) return 0;
  if (s->is_cmethod) return 1;
  int mod = comp_class_is_module(c, &c->classes[s->class_id]);
  for (int i = 0; i < c->nclasses; i++) {
    if (i != s->class_id && !mod) continue;
    const char *root = comp_class_is_module(c, &c->classes[i]) ? NULL : comp_super_builtin_root(c, i, NULL);
    if (root && !is_object_root(root)) return 0;
  }
  return 1;
}
/* A bare call with a splat in an instance method of a class under Array, Hash or String, of a name the builtin answers
   (`def go(*a, &b) = each_with_index(*a, &b)`): the self it is a call on, written out, so that it is spread into the
   builtin's counts as `self.each_with_index(*a, &b)` is. A Kernel function's name stays a bare call, unless the builtin has a method of
   the name too (`select`), which Ruby finds first. */
static void splat_bare_builtin_self(Compiler *c, int id, const char *name) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (nt_ref(nt, id, "receiver") >= 0 || nt_int(nt, id, "kernel_recv", 0) || id >= c->node_cap) return;
  Scope *s = comp_scope_of(c, id);
  if (!s || !s->name || s->class_id < 0 || call_target(c, id, -1, name, CT_TOP, NULL) >= 0) return;
  if (!splat_name_from_above(c, s, name) && (s->is_cmethod || !splat_class_leaves_builtin(c, id, s->class_id, name))) return;
  int base = nt->count, self = nt_new_node(nt, "SelfNode");
  nt_node_set_ref(nt, id, "receiver", self);
  nt_node_set_int(nt, id, "self_call", 1);
  comp_stamp_nodes_from(c, base, id);
}

#define SPLAT_SPREAD_MAX 24   /* the longest list of a length known here that is spread, one argument per element */

/* The call id keeps its splat for a method of the program's of the name: where its receiver turns out to be a builtin that
   reaches none, it is split by the builtin's counts (desugar_builtin_splat_forward). */
static void splat_wait_typed(Compiler *c, int id, const char *name) {
  NodeTable *nt = (NodeTable *)c->nt;
  int argc = 0; const int *argv = call_args(nt, id, &argc);
  /* (a call whose keywords may be none is parted by them first, but for the names of splat_builtin_arity and a name whose
     builtin takes keywords itself, `round(half: :even)`, which each count's call hands on) */
  int kwh = nt_argv_kwh(nt, argv, argc);
  if (nt_ref(nt, id, "receiver") >= 0 && !nt_int(nt, id, "spl_recv_typed", 0) && !nt_int(nt, id, "spl_typed_wait", 0) &&
      (splat_builtin_arity(name) >= 0 || (an_user_defines_method(c, name) && (kwh < 0 || nt_int(nt, id, "spl_kw_kept", 0) || kwh_never_empty(nt, kwh) ||
                                                                                builtin_name_takes_keywords(name)))))
    nt_node_set_int(nt, id, "spl_typed_wait", splat_builtin_arity(name) >= 0 ? SPL_WAIT_BUILTIN : SPL_WAIT_CONCRETE_BUILTIN);
}

void expand_static_splat_args(Compiler *c, int from, int count) {
  NodeTable *nt = (NodeTable *)c->nt;
  SplatClassVals vals = { .n = -1 };
  MtabMark mt_pass = mtab_mark(c);
  for (int id = from; id < count; id++) {
    mtab_pop(c, mt_pass);
    if (nt_kind(nt, id) != NK_CallNode || nt_int(nt, id, "spl_over", 0)) continue;
    mtab_push_in(c, id);   /* (what the call's name asks of the tables is the call's) */
    int an = nt_ref(nt, id, "arguments");
    if (an < 0) continue;
    int argc = 0; const int *argv0 = nt_arr(nt, an, "arguments", &argc);
    if (!argv0 || argc < 1 || argc > 24) continue;
    /* copied out: synthesizing a node can realloc the table and leave the
       pointer nt_arr returned dangling */
    int argv[24];
    for (int k = 0; k < argc; k++) argv[k] = argv0[k];
    int sp_at = -1, multiple = 0;
    for (int k = 0; k < argc; k++) {
      NodeKind ak = nt_kind(nt, argv[k]);
      if (ak == NK_SplatNode) { if (sp_at >= 0) { multiple = 1; break; } sp_at = k; }
    }
    if (sp_at < 0) continue;
    /* Only the fixed-arity builtins, which is the whole population that needs
       this: a user-defined method reads the array into its declared params
       (and reports the arity error the expansion would hide), and the variadic
       builtins take the array correctly as it stands -- `puts(*a)`,
       `format(*args)`, `Struct.new(*syms)` all rely on that, and expanding
       them types each element separately or loses the compile-time member
       names. They are splat_builtin_arity's names, and slice and fill, which
       expand only where the length is static. */
    const char *cnm = nt_str(nt, id, "name");
    if (!cnm) continue;
    if (multiple) {
      /* File path resolution takes one or two positional arguments. Gather
         them in evaluation order and reuse the single-splat length dispatch. */
      int recv = nt_ref(nt, id, "receiver");
      if (!(sp_streq(cnm, "expand_path") || sp_streq(cnm, "absolute_path")) ||
          !splat_recv_builtin_const(c, id) || !sp_streq(const_recv_builtin_name(c, recv), "File") ||
          !splat_builtin_spec_range(c, id, cnm, NULL, NULL) || nt_argv_kwh(nt, argv, argc) >= 0) continue;
      int base = nt->count, array = ast_array(nt, argv, argc);
      int spread = nt_new_node(nt, "SplatNode");
      nt_node_set_ref(nt, spread, "expression", array);
      argv[0] = spread;
      argc = 1;
      sp_at = 0;
      nt_node_set_arr(nt, an, "arguments", argv, argc);
      comp_stamp_nodes_from(c, base, id);
    }
    if (splat_own_class_method(c, id, cnm)) continue;
    splat_bare_builtin_self(c, id, cnm);
    /* (a name of one count, strftime, has no arm per length that waits for self's class: the method takes the list) */
    if (splat_builtin_arity(cnm) >= 0 && !splat_builtin_range(cnm, NULL, NULL, NULL) && nt_kind(nt, nt_ref(nt, id, "receiver")) == NK_SelfNode &&
        id < c->node_cap) {
      const Scope *in = comp_scope_of(c, id);
      if (in && in->name && in->class_id >= 0 && !is_binary_operator(cnm) && splat_name_from_above(c, in, cnm)) continue;
    }
    if (sp_streq(cnm, "printf")) { splat_printf_as_format(c, id, argv, argc, sp_at); continue; }
    /* A yielder checks its own push count after spreading the arguments.
       The general boxed dispatch falls back to one argument on a miss. */
    if (nt_name_is(nt, id, SYM_LSHIFT) && keep_yielder_args(c, id)) continue;
    /* Kernel's raise takes no block: a `&b` of the method's own block
       parameter (a Proc or nil, which no to_proc converts) or an anonymous
       `&` is dropped, and the splat spreads as it does without one */
    if ((sp_streq(cnm, "raise") || sp_streq(cnm, "fail")) && nt_ref(nt, id, "receiver") < 0 &&
        call_target(c, id, -1, cnm, CT_TOP, NULL) < 0 && splat_own_block_param(nt, id))
      nt_node_set_ref(nt, id, "block", -1);
    /* (nor does a Fiber's or a Thread's raise) */
    if (splat_fiber_raise(c, nt_ref(nt, id, "receiver"), cnm) && splat_own_block_param(nt, id) &&
        !splat_blk_other_local(c, id, nt_ref(nt, id, "block")) && !an_fiber_raise_defined(c))
      nt_node_set_ref(nt, id, "block", -1);
    /* (a Proc's or a Method's `[]` is its call, which spreads a splat of
       any length as `call(*a)` does: an Array's index counts are not its) */
    if (sp_streq(cnm, "[]") && splat_recv_proc_local(c, nt_ref(nt, id, "receiver"))) continue;
    /* (`self.class[*a]` in an Array or Hash subclass builds one, of a list of any length: rewrite_array_subclasses,
       which spreads any other here) */
    if (from == 0 && sp_streq(cnm, "[]") && nt_recv_self_class(nt, nt_ref(nt, id, "receiver"))) {
      nt_node_set_int(nt, id, "spl_self_class", 1);
      continue;
    }
    int listed = splat_builtin_arity(cnm) >= 0 || sp_streq(cnm, "slice") || sp_streq(cnm, "fill");
    /* (a splat of a length known here, `a = [x]; r.find(*a) { }`, is the
       one call it spreads into, the block on it as written: only a length
       the run time decides would need an arm per count, each with the
       block) */
    if (!listed && splat_constructor_arity(c, nt, id, cnm, NULL) < 0 &&
        !splat_builtin_range(cnm, NULL, NULL, NULL) &&
        !splat_dyn_arm_range(c, id, cnm, nt_ref(nt, id, "block") >= 0, NULL, NULL, NULL) &&
        !splat_beside_rest(c, id, cnm, NULL, NULL, NULL) &&
        /* (a Method wrapper's `&__bam_b` is no bar to the spec's counts
           either: splat_bam_block) */
        ((nt_ref(nt, id, "block") >= 0 && !splat_value_or_block_name(cnm) &&
          !splat_static_len_known(c, id, argv[sp_at]) && !string_edit_ignores_block(nt, id, cnm) &&
          !splat_bam_block(nt, nt_ref(nt, id, "block")) && !splat_counts_block(nt, cnm, nt_ref(nt, id, "block")) &&
          !splat_class_block(c, id, nt_ref(nt, id, "block"))) ||
         !splat_builtin_spec_range(c, id, cnm, NULL, NULL))) {
      /* (a class of the program with a method of the name that takes a rest may be all that keeps it whole: a method of
         Enumerable's, as the builtin's generic entry spreads the others' lists itself) */
      int sx = nt_ref(nt, argv[sp_at], "expression");
      if (sx >= 0 && core_method_vis("Enumerable", cnm, 0, NULL) > 0 && nt_ref(nt, id, "receiver") >= 0 && nt_ref(nt, id, "block") < 0 &&
          !splat_static_len_known(c, id, argv[sp_at]) &&
          splat_rest_owner_dispatch(c, id, argv, argc, sp_at, sx, NULL)) continue;
      splat_wait_typed(c, id, cnm);
      continue;
    }
    /* ...but the name has to BE the builtin. A receiverless call to a
       top-level `def count(*args)` is the user's own variadic method, and
       expanding its splat to the builtin's arity handed it one element where
       the program passed none: `count(*[])` answered 1 (#4298). A call with a
       receiver still reaches the builtin, so only the bare form declines. */
    if (nt_ref(nt, id, "receiver") < 0 && call_target(c, id, -1, cnm, CT_TOP, NULL) >= 0) continue;
    /* ...nor the arm a send's guard picks on self for the subclasses that define a Kernel function's name: it
       reaches their def, which binds the splat itself (the function is its other branch, dsend_kernel_else) */
    int kg = nt_ref(nt, id, "dsend_kernel_guard");
    if (kg >= 0 && !nt_int(nt, kg, "dsend_shared_guard", 0)) continue;
    /* Nor is `File.delete(*paths)` the listed `delete` (Hash#delete's): it
       takes any number of paths, and its File arm spreads a lone splat */
    if (argc == 1 && sp_streq(cnm, "delete")) {
      int fr = nt_ref(nt, id, "receiver");
      const char *frn = fr >= 0 && nt_kind(nt, fr) == NK_ConstantReadNode ? nt_str(nt, fr, "name") : NULL;
      if (frn && sp_streq(frn, "File")) continue;
    }
    /* ...and `File.join(*parts)` is not Array#join, which takes one
       separator: a length known only at run time keeps the splat, which the
       File arm flattens (a static length still expands to its parts) */
    int keep_splat = 0;
    /* A builtin's `new` that runs a program initialize ahead of its own, or builds its empty value (cplan_builtin_new_form),
       keeps its splat whole: desugar_builtin_new_init_args evaluates it as CRuby builds the argument list, `[*b]` */
    if (cplan_builtin_new_form(c, id) >= BNF_EMPTY) continue;
    /* A builtin that processes its own keywords also reads a splat at
       run time. Dispatching on length would append the keyword Hash to
       the positionals before String.new can distinguish the two. */
    if (is_new_name(cnm) && nt_argv_kwh(nt, argv, argc) >= 0) {
      int r = nt_ref(nt, id, "receiver");
      const char *name = const_recv_builtin_name(c, r);
      if (name && builtin_keywords_new_own(name)) {
        int ci = const_node_class_index(c, r);
        if (ci < 0 || cplan_user_new(c, id, ci) < 0) continue;
      }
    }
    if (sp_streq(cnm, "join")) {
      int fr = nt_ref(nt, id, "receiver");
      const char *frn = fr >= 0 && nt_kind(nt, fr) == NK_ConstantReadNode ? nt_str(nt, fr, "name") : NULL;
      keep_splat = frn && sp_streq(frn, "File");
    }
    /* Dir[*pats] / Dir.glob(*pats) takes any count: its emitter unions the
       patterns a splat holds, so one whose length is the run time's is
       left whole rather than dispatched over glob's (pattern, flags) */
    if (sp_streq(cnm, "glob") || sp_streq(cnm, "[]")) {
      int fr = nt_ref(nt, id, "receiver");
      const char *frn = fr >= 0 && nt_kind(nt, fr) == NK_ConstantReadNode ? nt_str(nt, fr, "name") : NULL;
      if (frn && sp_streq(frn, "Dir")) keep_splat = 1;
    }
    int ex = nt_ref(nt, argv[sp_at], "expression");
    if (ex < 0) continue;
    NodeKind exk = nt_kind(nt, ex);
    if (exk == NK_NONE) continue;
    /* The program's own calls are spread before a type is known, by the counts of the instance methods of the name. Where
       the program holds a builtin class as a value whose class method has it (`k.at(*a)`, k Time or an Array), the call
       waits for its receiver's type: desugar_builtin_splat_forward spreads it on any but a class, whose arms take the
       class method's counts */
    if (from == 0 && !splat_static_len_known(c, id, argv[sp_at]) &&
        splat_may_be_class_method(c, nt_ref(nt, id, "receiver"), cnm, &vals)) {
      nt_node_set_int(nt, id, "spl_class_wait", 1);
      continue;
    }
    /* (a literal holding a splat, `[*e, 1]`, is of the run time's length too) */
    int is_lit = exk == NK_ArrayNode && splat_lit_len(c, ex) >= 0;
    int lit_n = 0, lit_el[SPLAT_SPREAD_MAX];
    int n;
    if (is_lit) {
      n = splat_lit_len(c, ex);
      if (n < 0 || n > SPLAT_SPREAD_MAX) continue;
      const int *el0 = nt_arr(nt, ex, "elements", &lit_n);
      if ((n > 0 && !el0) || lit_n != n) continue;
      for (int i = 0; i < n; i++) lit_el[i] = el0[i];
    }
    else if (exk == NK_LocalVariableReadNode) n = splat_local_len(c, ex, id);
    else {
      /* any other operand's length is the run time's: dispatch on it, or
         leave the call as it stands */
      if (!keep_splat && !splat_dispatch_on_length(c, id, argv, argc, sp_at, ex, NULL) &&
          !quant_splat_block_split(c, id, argv, argc, ex)) splat_wait_typed(c, id, cnm);
      continue;
    }
    if (keep_splat && n < 0) continue;
    int n_static = n >= 0;
    /* (a send's arm of a builtin's name that a method of the program's takes keywords under: an empty `**` is parted
       first, which each count's call would pass as one more positional) */
    int sbase = nt->count;
    if (n < 0 && sp_at == argc - 2 && spl_part_empty_keywords(c, id)) {
      expand_static_splat_args(c, sbase, nt->count);
      continue;
    }
    if (n < 0 && splat_dispatch_on_length(c, id, argv, argc, sp_at, ex, NULL)) continue;
    if (n < 0 && nt_int(nt, id, "spl_typed_wait", 0) == SPL_WAIT_REST_OWNER) continue;   /* (split by the receiver's class once it is typed) */
    if (n < 0 && splat_keywords_missed(c, id, argv, argc, cnm)) continue;
    if (n < 0 && quant_splat_block_split(c, id, argv, argc, ex)) continue;
    /* (told apart by the receiver's class, once its type is known: desugar_builtin_splat_forward) */
    if (n < 0 && splat_beside_rest(c, id, cnm, NULL, NULL, NULL)) {
      if (!nt_int(nt, id, "spl_recv_typed", 0)) nt_node_set_int(nt, id, "spl_typed_wait", SPL_WAIT_BUILTIN);
      continue;
    }
    /* the optional-argument builtins added for the dispatch keep their old
       unexpanded form where it declines */
    if (n < 0 && !listed) {
      splat_wait_typed(c, id, cnm);
      continue;
    }
    if (n < 0) {
      /* The length is not static -- the usual case being a splat forwarded
         from a parameter, `def f(keys); h.fetch(*keys); end`. The builtin's
         own arity still says how many elements to read, so expand to that
         many `a[i]`: the array reaching a scalar slot is what breaks, not the
         count. Reading past the end yields nil rather than Ruby's
         ArgumentError, and an element beyond the required arity is not
         passed on. */
      /* Array#insert is variadic past its index: a splat there spreads at
         run time (emit_array_splat_mutator), where two reads would drop or
         nil-pad the elements. */
      if (sp_streq(cnm, "insert") && sp_at > 0) continue;
      /* A block moves the required count (`sub(pat) { .. }` takes one
         argument, not two), so leave those alone. */
      /* A method's own forwarded block (`{ |x| yield x }`) only takes what
         the call yields: outside the substitutions it moves nothing. */
      int sblk = nt_ref(nt, id, "block");
      int fwd_sblk = sblk >= 0 && nt_kind(nt, sblk) == NK_BlockNode && nt_pass_flag(nt, sblk, NT_PF_FWD_YIELD) &&
                     !sp_streq(cnm, "sub") && !sp_streq(cnm, "sub!") && !sp_streq(cnm, "gsub") && !sp_streq(cnm, "gsub!");
      /* (nor an index's: `[]` and `[]=` take as many with a block as
         without, one the call never yields to, as an operator's) */
      int idx_op = sp_streq(cnm, "[]") || sp_streq(cnm, "[]=");
      n = sblk >= 0 && !is_binary_operator(cnm) && !idx_op && !fwd_sblk ? -1 : splat_builtin_arity(cnm);
      /* (a dynamic send's arm read to the arity would pass its `**`
         operand as one more positional, empty or not: one of a name that
         takes no keywords spreads its send's held list instead,
         dsend_kwless_fallback, and is looked at again) */
      if (n >= 0 && dsend_kwless_fallback(c, id)) { id--; continue; }
      /* slice has no arity to expand to on purpose (see the table). Leave the
         splat as it stands rather than refusing the program: Hash#slice's
         emitter iterates it, which is what the call means. */
      if (n < 0 && sp_streq(cnm, "slice")) continue;
      /* (a builtin alias's forwarder keeps its splat too: a call whose
         receiver is known names the builtin's method instead,
         desugar_builtin_alias_calls) */
      if (n < 0 && (nt_int(nt, id, "dyn_arm", 0) || nt_int(nt, id, "alias_fwd", 0) ||
                    splat_user_method_rejects(c, cnm, n))) continue;
      /* (a delegator's `t.m(*args, &block)`, the method's own rest and its
         own block: once the receiver is typed, desugar_builtin_splat_forward
         makes one call per args.size, the block on each by block_given?) */
      /* (and with the `**` of a split's branch that holds a key after it, which goes on as a Hash) */
      if (n < 0 && (argc == 1 || (argc == 2 && nt_int(nt, id, "fwd_forwarded", 0) && nt_int(nt, argv[1], "kwsplit_full", 0))) && builtin_splat_forward_bounded(cnm, SPL_MAX_ARITY) && splat_own_forward(c, id, ex)) {
        nt_node_set_int(nt, id, "spl_fwd_deferred", 1);
        continue;
      }
      if (n < 0) {
        /* No arity to expand to (a name we list for its literal-splat form
           only). Say so here rather than letting the C compiler report it
           against generated code the user never wrote. (Variadic builtins
           never get here -- they take the array as it stands and were
           filtered out above.) */
        unsupported_feature(c, id, "splat whose length is not known at compile time, "
                                   "into a fixed-arity builtin");
      }
    }
    /* (left whole, the array would be the builtin's one argument, whose C type it is not) */
    if (n > SPLAT_SPREAD_MAX) continue;
    /* A user method of the same name can own the call, and these names are
       ordinary ones to define (`index`, `count`, `include?`). Expanding is
       still right when that method takes exactly this many positional
       arguments, since the elements land on the same parameters either way;
       when it cannot, leave the call alone -- codegen reads the array into
       the declared params -- unless the receiver is a builtin literal, which
       no user method is reachable from, or the length is static: then the
       expanded call is the call, and a receiver the method's own raises the
       ArgumentError while a builtin one still gets its arm. */
    if (!n_static && splat_user_method_rejects(c, cnm, n) && !splat_recv_is_builtin_literal(nt, id)) continue;
    const char *lnm = is_lit ? NULL : nt_str(nt, ex, "name");
    if (!is_lit && !lnm) continue;
    int nargs[24 + SPLAT_SPREAD_MAX];   /* (the call's other arguments are under 24) */
    int m = 0;
    for (int k = 0; k < sp_at; k++) nargs[m++] = argv[k];
    for (int i = 0; i < n; i++) {
      if (is_lit) { nargs[m++] = lit_el[i]; continue; }
      /* a fresh read per element: the original node is shared by the write
         detection above, and each synthesized node needs its own scope entry */
      int rd = ast_lvar_read(nt, lnm);
      int ix = nt_new_node(nt, "IntegerNode");
      nt_node_set_int(nt, ix, "value", i);
      int ia = ast_args(nt, &ix, 1);
      int cl = ast_call(nt, rd, "[]", ia);
      sd_builtin(nt, cl);   /* (the Array's own element, whatever `[]` the program gives Array) */
      comp_grow_node_arrays(c);
      c->nscope[rd] = c->nscope[id];
      c->nscope[ix] = c->nscope[id];
      c->nscope[ia] = c->nscope[id];
      c->nscope[cl] = c->nscope[id];
      nargs[m++] = cl;
    }
    for (int k = sp_at + 1; k < argc; k++) nargs[m++] = argv[k];
    /* a FRESH ArgumentsNode: the existing one's id array came from the parser
       and is not ours to free, which nt_node_set_arr on it would try to do */
    int na = ast_args(nt, nargs, m);
    nt_node_set_ref(nt, id, "arguments", na);
    comp_grow_node_arrays(c);
    c->nscope[na] = c->nscope[id];
  }
  mtab_pop(c, mt_pass);
}

/* The names the program gives a method taking no keywords by an alias, a
   local of the step built on first use: every `alias new old` and every
   `alias_method :new, :old` whose operands are literal, followed along the
   chains, any class (the gate only bounds the cost, so an over-approximation
   is harmless). An alias spelled any other way is left to the call as it
   stands. */
typedef struct { char **new_, **old_; ANameHash gated; int n, cap, built; } KwAliases;
static void kwsplat_alias_pair(KwAliases *al, const char *nw, const char *od) {
  if (!nw || !od) return;
  if (al->n == al->cap) {
    al->cap = al->cap ? al->cap * 2 : 16;
    al->new_ = sp_xrealloc(al->new_, sizeof(char *) * (size_t)al->cap);
    al->old_ = sp_xrealloc(al->old_, sizeof(char *) * (size_t)al->cap);
  }
  al->new_[al->n] = sp_xstrdup(nw);
  al->old_[al->n++] = sp_xstrdup(od);
}
static void kwsplat_aliases_build(NodeTable *nt, KwAliases *al) {
  al->built = 1;
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, id)
    kwsplat_alias_pair(al, an_literal_name(nt, nt_ref(nt, id, "new_name")), an_literal_name(nt, nt_ref(nt, id, "old_name")));
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    int an = nt_ref(nt, id, "arguments"), n = 0;
    const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &n) : NULL;
    if (nm && n == 2 && nt_ref(nt, id, "receiver") < 0 && is_alias_method_name(nm))
      kwsplat_alias_pair(al, an_literal_name(nt, av[0]), an_literal_name(nt, av[1]));
  }
  /* desugar_inherited_aliases renames the alias node of an alias of a
     builtin's method in a subclass beyond this scan (`name#inherited`) and
     sets alias_of_builtin, the builtin's name, on the forwarder def it adds
     under the alias's name */
  NT_FOREACH_KIND(nt, NK_DefNode, id)
    kwsplat_alias_pair(al, nt_str(nt, id, "name"), nt_str(nt, id, "alias_of_builtin"));
  /* the names reached from a method that takes no keywords, along the
     chains: a worklist over the pairs, each looked up by its original */
  ANameHash by_old;
  memset(&by_old, 0, sizeof by_old);
  for (int i = 0; i < al->n; i++) anh_add(&by_old, al->old_[i]);
  int nw = 0;
  int *work = sp_xmalloc(sizeof(int) * (size_t)(al->n + 1));
  for (int i = 0; i < al->n; i++)
    if (builtin_name_kwless(al->old_[i]) && !anh_has(&al->gated, al->new_[i])) { anh_add(&al->gated, al->new_[i]); work[nw++] = i; }
  for (int w = 0; w < nw; w++) {
    const char *nm = al->new_[work[w]];
    if (!by_old.nb) break;
    for (int i = anh_find(&by_old, nm); i >= 0; i = by_old.next[i])
      if (sp_streq(al->old_[i], nm) && !anh_has(&al->gated, al->new_[i])) { anh_add(&al->gated, al->new_[i]); work[nw++] = i; }
  }
  free(work);
  anh_free(&by_old);
}
static int kwsplat_alias_gated(NodeTable *nt, KwAliases *al, const char *name) {
  if (!al->built) kwsplat_aliases_build(nt, al);
  return anh_has(&al->gated, name);
}
/* Is the call bound to a method that takes no keywords, or to one the
   program's names cannot rule out? The call's own name decides, or for a
   send the literal Symbol it names; a send of a name known only at run time
   may reach any method, so it is split too. A `new` reaches the program's
   own initialize as often as a builtin's, which no fact speaks for: it
   stays whole. *taken is the one keyword a builtin of the name takes where
   it passes a hash with any other key on and the call's positionals reach
   its most (builtin_name_kw_taken), else NULL: below that, both branches
   would be the same call; past it, each branch is refused with its own
   count. */
static int kwsplat_gated(NodeTable *nt, KwAliases *al, int id, const int *args, int n, const char **taken) {
  const char *nm = nt_str(nt, id, "name");
  int npos = n - 1;
  *taken = NULL;
  if (!nm) return 0;
  if (is_send_family(nm)) {
    if (n < 2) return 0;
    nm = call_sent_name(nt, id, NULL);
    if (!nm) return 1;
    npos--;
  }
  /* (a Method's call on the capture it is made by, `@a.method(:push).call(2, **h)`: the captured method's) */
  int r = sp_streq(nm, "call") ? nt_ref(nt, id, "receiver") : -1;
  if (r >= 0 && nt_kind(nt, r) == NK_CallNode && nt_name_is(nt, r, SYM_METHOD) && nt_ref(nt, r, "receiver") >= 0) {
    int ra = 0; const int *rv = call_args(nt, r, &ra);
    const char *cap = ra == 1 && rv && nt_kind(nt, rv[0]) == NK_SymbolNode ? nt_str(nt, rv[0], "value") : NULL;
    if (cap && builtin_name_kwless(cap) && !kwsplat_alias_gated(nt, al, cap)) return 1;
  }
  if (is_new_name(nm)) return 0;
  if (builtin_name_kwless(nm) || kwsplat_alias_gated(nt, al, nm)) return 1;
  return (*taken = builtin_name_kw_taken(nm, npos)) != NULL;
}
/* SPINEL_LOWER_ROWS_CHECK: the call split_kwsplat_calls leaves without its
   `**` operands has the rows of its own shape, which the parse noted as
   lr_rows_drop (none: it matched no row of that shape). A call the parse
   noted nothing for stays unchecked. */
static void kwsplat_drop_rows(NodeTable *nt, int id) {
  if (nt_int(nt, id, "lr_rows", -1) >= 0) nt_node_set_int(nt, id, "lr_rows", nt_int(nt, id, "lr_rows_drop", 0));
}
/* Is `x`, the operand of `holder` (a splat, a `**` or a `&`), a read of the
   rest, `**` or block parameter (`field`, a node of kind `k`) of the method
   it is directly in? An operand left out (`*`, `**`, `&`) is the method's
   anonymous parameter, which CRuby requires the method to have. */
static int kwsplit_own_param(const NodeTable *nt, const int *par, int npar, int holder, int x, const char *field, NodeKind k) {
  int anon = x < 0;
  if (!anon && (x >= npar || nt_kind(nt, x) != NK_LocalVariableReadNode || nt_int(nt, x, "depth", 0) != 0)) return 0;
  if (anon && (holder < 0 || holder >= npar)) return 0;
  const char *nm = anon ? NULL : nt_str(nt, x, "name");
  int d = par[anon ? holder : x];
  while (d >= 0 && d < npar && nt_kind(nt, d) != NK_DefNode) {
    /* (directly in the method, as a named read's depth of 0 is) */
    if (anon && (nt_kind(nt, d) == NK_BlockNode || nt_kind(nt, d) == NK_LambdaNode)) return 0;
    d = par[d];
  }
  if (d < 0 || d >= npar) return 0;
  int ps = nt_ref(nt, d, "parameters"), r = ps >= 0 ? nt_ref(nt, ps, field) : -1;
  if (r < 0 || nt_kind(nt, r) != k) return 0;
  const char *rn = nt_str(nt, r, "name");
  if (anon) return !rn || !rn[0];
  return nm && rn && sp_streq(nm, rn);
}
/* `t.__send__(m, *args, **kw, &block)` of a name the run time gives, args
   and kw the method's own rest and `**` parameters (a delegator's
   method_missing): split, each copy would become a dispatch over every
   name the program spells, built twice. The call stays whole, its `**` operand the
   parameter a method with keywords binds as it is, empty or not; ahead of
   it the list a method that takes no keywords is handed is held,
   `kw.empty? ? args : [*args, {**kw}]`, which an arm of such a name takes
   where its `**` would ride as one more positional (dsend_kwless_args,
   desugar_dynamic_send and expand_static_splat_args). Nothing runs between
   the reads, so the hold reads what the call does. `sl` is the statement
   list the call stands in, -1 where its value is used. */
static void kwsplat_hold_kwless_list(Compiler *c, NodeTable *nt, int id, int sx, int kv, int sl,
                                     long long line, long long file, long long col) {
  int pre[2], npre = 0;
  int as = nt_new_node(nt, "AssocSplatNode");
  nt_node_set_ref(nt, as, "value", nt_clone_subtree(nt, kv));
  int h = nt_new_node(nt, "HashNode");
  nt_node_set_arr(nt, h, "elements", &as, 1);
  int sp = nt_new_node(nt, "SplatNode");
  nt_node_set_ref(nt, sp, "expression", nt_clone_subtree(nt, sx));
  int el2[2] = { sp, h };
  int test = sd_bcall(nt, "empty?", nt_clone_subtree(nt, kv), NULL, 0);
  int q = sd_hold(c, nt, NULL, id, "kwq", -1, sd_if(nt, test, nt_clone_subtree(nt, sx), ast_array(nt, el2, 2)), pre, &npre);
  char qn[128];
  snprintf(qn, sizeof qn, "%s", nt_str(nt, q, "name"));
  nt_subtree_blank(nt, q);
  int call = id;
  if (sl < 0) {
    call = nt_new_node(nt, "CallNode");
    if (call < 0) return;
    elab_swap_nodes(c, id, call);
    nt_node_reset(nt, id, "ParenthesesNode");
    nt_pass_flag_set(nt, call, NT_PF_NODE_IN_PLACE);
  }
  nt_node_set_str(nt, call, "dsend_kwless_args", qn);
  nt_node_set_int(nt, call, "kwsplit", 1);
  if (sl >= 0) {
    int m = 0, k = 0;
    const int *st = nt_arr(nt, sl, "body", &m);
    int *nb = sp_xmalloc(sizeof(int) * (size_t)(m + 1));
    for (int i = 0; i < m; i++) {
      if (st[i] == id) nb[k++] = pre[0];
      nb[k++] = st[i];
    }
    nt_node_set_arr(nt, sl, "body", nb, k);
    free(nb);
    return;
  }
  pre[npre++] = call;
  nt_node_set_ref(nt, id, "body", ast_stmts(nt, pre, npre));
  if (line > 0) { nt_node_set_int(nt, id, "node_line", line); nt_node_set_int(nt, id, "node_file", file); }
  if (col >= 0) nt_node_set_int(nt, id, "node_col", col);
}
/* A `**`-only call to a builtin that takes no keywords: CRuby passes nothing
   for an empty `**` operand and one new Hash for a non-empty one, whatever
   the callee is, so the call becomes the two calls and a test:

     recv.m(a, **kw)  =>  (r = recv; x = a; k = {**kw};
                           k.empty? ? r.m(x) : r.m(x, **k))

   For a name whose builtin takes one keyword and passes a hash with any
   other key on as one more positional (`raise`, cause:), called with its
   most positionals or more, the test is whether the hash holds another key,
   read without building one, and both branches pass it; there the hash may
   mix pairs and `**` operands (`cause: c, **h`), or be pairs alone where a
   key is computed (`k => v`). A hash of pairs and `**{...}` literals whose
   keys are literals is left to the plan, which reads them:

     recv.m(a, b, c, **kw)  =>  (...; k.size == (k.key?(:cause) ? 1 : 0) ?
                                        r.m(x, y, z, **k) : r.m(x, y, z, **k))

   The branches are copies of the call, so its flags, its block and its
   `&.` carry over; the operands are held in CRuby's order (the receiver,
   the positional operands, the `**` conversions, then the `&` operand), and
   only the branch that runs reads them. A `&.` call tests its receiver
   first and runs nothing else when it is nil. The `**nil` and `**{}`
   operands pass nothing and go at once. An anonymous `**` is held as
   `{**}`, which reads the method's keyword rest once the anonymous
   parameters are named; its Hash is built ahead of a `&` operand's
   conversion. A call under `defined?` does not run, and one with a
   pair-only hash (`**{a: 1}`) or with pairs beside its `**` operands is
   never empty: both keep their call, except where the taken keyword's test
   above splits it (that test drops no operand). The name is the gate only
   to bound the cost: the split is exact for any callee, a program's own
   method of the name included. It runs ahead of everything that reads a
   call, so each later step sees the two branches as calls written so, and
   nodes made here are scanned too (a literal block's copy holds its own
   calls). The load graph decides which builtins/ files to load from the
   parse, before this runs, and repeats this rule there (sp_names_lowerings
   in spinel_parse.c). */
/* Is call id `Kernel.puts(...)`, a function of Kernel's on its constant? */
static int kernel_const_call(const NodeTable *nt, int id, const char *name) {
  int r = nt_ref(nt, id, "receiver");
  return r >= 0 && nt_is_const_ref_kind(nt_kind(nt, r)) && nt_name_is(nt, r, SYM_KERNEL) && is_kernel_module_function(name);
}
static void split_kwsplat_run(Compiler *c, int from, int fwd) {
  NodeTable *nt = (NodeTable *)c->nt;
  KwAliases al;
  memset(&al, 0, sizeof al);
  NT_FOREACH_KIND(nt, NK_DefinedNode, d) {
    int dv = nt_ref(nt, d, "value");
    if (dv >= 0 && nt_kind(nt, dv) == NK_CallNode) nt_node_set_int(nt, dv, "kwsplit", 1);
  }
  /* a call of a list whose value is thrown away (an_value_dropped: the value
     edges say so, a last statement under a modifier, a begin, a case, a
     loop body included) becomes statements of that list: spar names it.
     Asked before the first edit, of the parent map as the table stands. */
  /* the names of the program's methods with a `**` parameter, or with a
     keyword where a builtin has the name too (`@list.index(*a, **k)` beside
     a `def index(name:)`): the splat dispatch keeps `r.m(*a, **k)` whole
     for such a name, so the split takes a splat of a local too */
  ANameHash kwrest = {0};
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    const char *dn = nt_str(nt, d, "name");
    int ps = nt_ref(nt, d, "parameters"), kr = ps >= 0 ? nt_ref(nt, ps, "keyword_rest") : -1;
    int kn = 0;
    if (ps >= 0) nt_arr(nt, ps, "keywords", &kn);
    if (dn && ((kr >= 0 && nt_kind(nt, kr) == NK_KeywordRestParameterNode) || (kn > 0 && builtin_name_answered_any(dn))) &&
        !anh_has(&kwrest, dn)) anh_add(&kwrest, dn);
  }
  int n0 = nt->count;
  int *spar = sp_xcalloc((size_t)n0 + 1, sizeof(int));
  const int *par = comp_parent_map(c);
  for (int id = from; id < n0; id++) {
    int an = nt_kind(nt, id) == NK_CallNode ? nt_ref(nt, id, "arguments") : -1, m = 0;
    const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &m) : NULL;
    if (m < 1 || nt_kind(nt, av[m - 1]) != NK_KeywordHashNode || par[id] < 0 || nt_kind(nt, par[id]) != NK_StatementsNode) continue;
    if (an_value_dropped(c, par, id)) spar[id] = par[id] + 1;
  }
  for (int id = from; id < nt->count; id++) {
    if (nt_kind(nt, id) != NK_CallNode || nt_int(nt, id, "kwsplit", 0)) continue;
    if (fwd && (id >= n0 || !nt_int(nt, id, "fwd_forwarded", 0) || !call_sent_name(nt, id, NULL))) continue;
    int base = nt->count;
    /* a run over a scope that exists (from > 0: a wrapper made after the
       scopes were, desugar_builtin_method_obj) interns its holds there: register_locals,
       which finds them for the first run, has run, and an unknown local
       was an undeclared C name */
    Scope *hsc = from > 0 || fwd ? comp_scope_of(c, id) : NULL;
    int an = nt_ref(nt, id, "arguments"), n = 0;
    const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &n) : NULL;
    if (!av || n < 1 || n > 24) continue;
    int args[24], kh = nt_argv_kwh(nt, av, n);
    for (int i = 0; i < n; i++) args[i] = av[i];
    if (kh < 0) continue;
    /* (a spread list is the splat dispatch's, except the method's own rest
       parameter beside a name in kwrest, with the method's own `**` and
       block parameters as the other operands: none runs code, so the splat
       read in the branch has the elements CRuby read ahead of them) */
    int ok = 1, own_splat = 0;
    const char *cnm = nt_str(nt, id, "name");
    /* (or a send's lone splat of a local after the method name, with `**` operands and a `&` operand
       that run no code, as a delegator's `t.__send__(m, *args, **kw,
       &block)`: nothing runs between the reads, and the splat read in the
       branch has the elements CRuby read. Where its length is known the
       splat becomes that many positionals, and a `**` operand left on was
       one more: `h.__send__(:[]=, *a, **kw)` stored into a slice) */
    int nspl0 = 0, lvar_splat = 1, own_rest = 0;
    for (int i = 0; i < n - 1; i++)
      if (nt_kind(nt, args[i]) == NK_SplatNode) {
        nspl0++;
        int x = nt_ref(nt, args[i], "expression");
        own_rest |= kwsplit_own_param(nt, par, n0, args[i], x, "rest", NK_RestParameterNode);
        if (x < 0 ? !kwsplit_own_param(nt, par, n0, args[i], x, "rest", NK_RestParameterNode) : nt_kind(nt, x) != NK_LocalVariableReadNode)
          lvar_splat = 0;
      }
    /* (a send naming its method ahead of the splat: one whose splat
       carries the name, as an alias of send forwards, dispatches on a
       name the split cannot see, and each arm of it was built twice) */
    int send_name = cnm && (sp_streq(cnm, "__send__") || sp_streq(cnm, "send") || sp_streq(cnm, "public_send")) &&
                    n > 1 && nt_kind(nt, args[0]) != NK_SplatNode;
    if (nspl0 == 1 && lvar_splat && send_name) {
      int ken = 0; const int *kev = nt_arr(nt, kh, "elements", &ken);
      for (int i = 0; i < ken && lvar_splat; i++) {
        int v = nt_kind(nt, kev[i]) == NK_AssocSplatNode ? nt_ref(nt, kev[i], "value") : -1;
        NodeKind vk = v >= 0 ? nt_kind(nt, v) : NK_NONE;
        int vn = 0;
        if (vk == NK_HashNode) nt_arr(nt, v, "elements", &vn);
        if (!(vk == NK_LocalVariableReadNode || vk == NK_NilNode || (v < 0 && nt_kind(nt, kev[i]) == NK_AssocSplatNode) || (vk == NK_HashNode && vn == 0))) lvar_splat = 0;
      }
      int bk = nt_ref(nt, id, "block");
      if (bk >= 0 && nt_kind(nt, bk) != NK_BlockNode) {
        int bx = nt_kind(nt, bk) == NK_BlockArgumentNode ? nt_ref(nt, bk, "expression") : -2;
        if (bx == -2 || (bx >= 0 && nt_kind(nt, bx) != NK_LocalVariableReadNode && nt_kind(nt, bx) != NK_SymbolNode))
          lvar_splat = 0;
      }
    }
    else lvar_splat = 0;
    for (int i = 0; i < n - 1; i++) {
      if (nt_kind(nt, args[i]) == NK_SplatNode) {
        if (lvar_splat) continue;
        ok &= cnm && (fwd || anh_has(&kwrest, cnm) || kernel_const_call(nt, id, cnm)) &&
              kwsplit_own_param(nt, par, n0, args[i], nt_ref(nt, args[i], "expression"), "rest", NK_RestParameterNode);
        own_splat = 1;
      }
      else if (nt_kind(nt, args[i]) == NK_ForwardingArgumentsNode) ok = 0;
    }
    if (ok && own_splat) {
      int ken = 0; const int *kev = nt_arr(nt, kh, "elements", &ken);
      for (int i = 0; i < ken; i++)
        ok &= nt_kind(nt, kev[i]) == NK_AssocSplatNode &&
              kwsplit_own_param(nt, par, n0, kev[i], nt_ref(nt, kev[i], "value"), "keyword_rest", NK_KeywordRestParameterNode);
      int bk = nt_ref(nt, id, "block");
      if (bk >= 0)
        ok &= nt_kind(nt, bk) == NK_BlockArgumentNode &&
              kwsplit_own_param(nt, par, n0, bk, nt_ref(nt, bk, "expression"), "block", NK_BlockParameterNode);
    }
    /* (any other list of a name the splat dispatch reads to a builtin's count (splat_builtin_arity), or of a local's of
       any other name a builtin has: held as `[*a]` ahead of the hash, so both branches dispatch on its length. The
       splat is the last positional, as CRuby reads one after the positionals that follow it. The method's own rest is
       left to the splat dispatch, which parts the method's own `**` after it: spl_forward_optional_keywords) */
    int lx = n > 1 && nt_kind(nt, args[n - 2]) == NK_SplatNode ? nt_ref(nt, args[n - 2], "expression") : -1;
    int hold_list = !ok && own_splat && nspl0 == 1 && from == 0 && nt_kind(nt, args[n - 2]) == NK_SplatNode &&
                    (lx >= 0 || !own_rest) && nt_ref(nt, id, "receiver") >= 0 &&   /* (none: a `*` read in a block) */
                    ((anh_has(&kwrest, cnm) && splat_builtin_arity(cnm) >= 0) ||
                     (!own_rest && (lx < 0 || nt_kind(nt, lx) == NK_LocalVariableReadNode) && builtin_name_answered_any(cnm)));
    if (hold_list) ok = 1;
    int ne = 0, el[16], dyn[16], ndyn = 0, full = 0, pairs = 0, splats = 0;
    const int *ev = nt_arr(nt, kh, "elements", &ne);
    if (!ev || ne < 1 || ne > 16) continue;
    for (int i = 0; i < ne; i++) {
      el[i] = ev[i];
      if (nt_kind(nt, el[i]) != NK_AssocSplatNode) pairs = 1;
      else splats = 1;
    }
    const char *taken;
    if (!kwsplat_gated(nt, &al, id, args, n, &taken) || (pairs && !taken)) continue;
    /* (a taken keyword's hash of pairs alone is the plan's to count, unless
       a key is computed: `z => 1` is the run time's) */
    if (!splats && cplan_hash_holds_key_past(c, kh, taken) >= 0) continue;
    for (int i = 0; i < ne; i++) {
      if (nt_kind(nt, el[i]) != NK_AssocSplatNode) {
        dyn[ndyn++] = el[i];   /* (a pair: built into the held hash in its place) */
        continue;
      }
      int v = nt_ref(nt, el[i], "value"), vn = 0;
      NodeKind vk = v >= 0 ? nt_kind(nt, v) : NK_NONE;   /* (an anonymous `**`: the method's, read later) */
      if (vk == NK_HashNode) nt_arr(nt, v, "elements", &vn);
      if (vk == NK_NilNode || (vk == NK_HashNode && vn == 0)) continue;
      if (vk == NK_HashNode && !nt_hash_has_splat(nt, v)) full = 1;
      dyn[ndyn++] = el[i];
    }
    if (full && !taken) continue;
    if (ndyn == 0) {
      /* nothing to pass: the keyword hash goes */
      if (n > 1) nt_node_set_arr(nt, an, "arguments", args, n - 1);
      else nt_node_set_ref(nt, id, "arguments", -1);
      nt_subtree_blank(nt, kh);
      kwsplat_drop_rows(nt, id);
      continue;
    }
    /* (only now: `**nil` and `**{}` beside a splat go as they do alone) */
    if (!ok) continue;
    /* (a taken keyword's hash of pairs and literals whose keys the plan
       reads: it counts the hash; a computed key, `**{k => v}`, is the run
       time's) */
    int rt = 0;
    for (int i = 0; i < ndyn; i++)
      if (nt_kind(nt, dyn[i]) == NK_AssocSplatNode) {
        int v = nt_ref(nt, dyn[i], "value");
        if (v < 0 || nt_kind(nt, v) != NK_HashNode || nt_hash_has_splat(nt, v)) rt = 1;
      }
    if (taken && !rt && cplan_hash_holds_key_past(c, kh, taken) >= 0) continue;
    /* what runs after each operand decides which reads are held */
    int recv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block"), safe = nt_safe_nav(nt, id);
    int bexp = blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -1;
    /* (the operands are `**` operands that are no `nil` or `{}`, and one may
       call to_hash, which can run anything: the receiver and the positional
       operands that are variables are held, whatever else is) */
    long long line = nt_int(nt, id, "node_line", 0), file = nt_int(nt, id, "node_file", 0), col = nt_int(nt, id, "node_col", -1);
    int rhold = -1, head[2], nhead = 0, pre[40], npre = 0;
    /* in a value position the call moves to a new number and `id` becomes
       the conditional: the nodes around it keep their number for what
       stands there. A statement stays where it is, and is replaced in its
       list by the statements that run the branches. */
    int stmt = id < n0 && spar[id] > 0, call = id;
    if (lvar_splat && !safe && ne == 1 && ndyn == 1 && !nt_is_str_or_sym_kind(nt_kind(nt, args[0])) &&
        (recv < 0 || splat_leaf_node(nt, recv)) && splat_leaf_node(nt, args[0])) {
      int sx = -1, kv = nt_ref(nt, el[0], "value");
      for (int i = 0; i < n - 1; i++)
        if (nt_kind(nt, args[i]) == NK_SplatNode &&
            kwsplit_own_param(nt, par, n0, args[i], nt_ref(nt, args[i], "expression"), "rest", NK_RestParameterNode))
          sx = nt_ref(nt, args[i], "expression");
      if (sx >= 0 && kv >= 0 && nt_kind(nt, el[0]) == NK_AssocSplatNode &&
          kwsplit_own_param(nt, par, n0, el[0], kv, "keyword_rest", NK_KeywordRestParameterNode)) {
        kwsplat_hold_kwless_list(c, nt, id, sx, kv, stmt ? spar[id] - 1 : -1, line, file, col);
        continue;
      }
    }
    if (!stmt) {
      call = nt_new_node(nt, "CallNode");
      if (call < 0) continue;
      elab_swap_nodes(c, id, call);
      nt_node_reset(nt, id, "ParenthesesNode");
    }
    if (recv >= 0 && (safe || !splat_leaf_node(nt, recv) || nt_kind(nt, recv) == NK_LocalVariableReadNode ||
                      nt_kind(nt, recv) == NK_InstanceVariableReadNode)) {
      rhold = sd_hold(c, nt, hsc, id, "kwr", -1, recv, safe ? head : pre, safe ? &nhead : &npre);
      nt_node_set_ref(nt, call, "receiver", rhold);
      nt_node_set_int(nt, rhold, "held_recv", recv + 1);   /* (what the hold reads: its receiver's own type and shape) */
    }
    /* (the method's own block parameter beside a splat is a Proc or nil,
       passed as it is) */
    int own_blk = bexp >= 0 && blk >= 0 &&
                  kwsplit_own_param(nt, par, n0, blk, bexp, "block", NK_BlockParameterNode);
    int simple = (hold_list ? !own_blk : !own_splat && !(lvar_splat && own_blk)) && ne == 1 && ndyn == 1 &&
                 nt_kind(nt, dyn[0]) == NK_AssocSplatNode &&
                 nt_ref(nt, dyn[0], "value") >= 0 && blockarg_plain_read(nt, bexp);
    /* (the list too is read after such a block is converted, where it is a variable: `[*a]` is built then) */
    int list_late = hold_list && simple && splat_leaf_node(nt, nt_ref(nt, args[n - 2], "expression"));
    int hargs[24];
    /* (the last positional operand that runs code: with two splats or
       more, a splat of the rest parameter ahead of it is expanded where it
       stands, `[*a]`, as CRuby expands it before that operand runs, which
       may change the Array: `m(*a, a.pop, *a, **)` passes the elements a
       held before the pop) */
    int last_run = -1, nspl = 0;
    for (int i = 0; i < n - 1; i++)
      if (nt_kind(nt, args[i]) == NK_SplatNode) nspl++;
      else if (!splat_leaf_node(nt, args[i])) last_run = i;
    if (hold_list) last_run = n;
    else if (nspl < 2) last_run = -1;   /* (CRuby 4.0 reads a call's one splat beside keywords after the positionals that follow it) */
    for (int i = 0; i < n - 1; i++) {
      NodeKind ak = nt_kind(nt, args[i]);
      /* (the rest parameter, which no code reassigns: LW_REST_PARAM_WRITES) */
      if (ak == NK_SplatNode && i < last_run && !list_late) {
        int ary = nt_new_node(nt, "ArrayNode");
        nt_node_set_arr(nt, ary, "elements", &args[i], 1);
        int sp = nt_new_node(nt, "SplatNode");
        nt_node_set_ref(nt, sp, "expression", sd_hold(c, nt, hsc, id, "kws", i, ary, pre, &npre));
        hargs[i] = sp;
        continue;
      }
      if (ak == NK_SplatNode) { hargs[i] = args[i]; continue; }
      int held = !splat_leaf_node(nt, args[i]) || nt_is_lvar_or_ivar_read_kind(ak);
      hargs[i] = held ? sd_hold(c, nt, hsc, id, "kwa", i, args[i], pre, &npre) : args[i];
    }
    /* With one `**` operand and a `&` operand that is a plain read
       (blockarg_plain_read), CRuby passes the Hash itself (its to_hash
       conversion, no copy) and reads it after converting the block, so a key
       its to_proc adds is passed: the conversion runs, then the copy is built
       and tested. With any other `&` operand, or with two `**`, the Hash is
       built first. */
    /* (the splat converts ahead of the block all the same: only an Array's elements are read after it) */
    int late = -1;
    if (list_late) {
      int src = sd_hold(c, nt, hsc, id, "kwl", -1, nt_ref(nt, args[n - 2], "expression"), pre, &npre);
      int kc = ast_const_read(nt, "Array"), rd = nt_clone_subtree(nt, src);
      int is = sd_bcall(nt, "is_a?", nt_clone_subtree(nt, src), &kc, 1), conv = sd_bcall(nt, "__splat_list", -1, &rd, 1);
      late = sd_hold(c, nt, hsc, id, "kwa", -1, sd_if(nt, is, src, conv), pre, &npre);
    }
    if (simple) {
      int hc = sd_hold(c, nt, hsc, id, "kwh", -1, sd_bcall(nt, "__kw_hash", -1, (int[]){ nt_ref(nt, dyn[0], "value") }, 1), pre, &npre);
      nt_node_set_ref(nt, dyn[0], "value", hc);
      nt_node_set_ref(nt, blk, "expression", sd_hold(c, nt, hsc, id, "kwb", -1,
                      sd_bcall(nt, "__blk_conv", -1, (int[]){ nt_clone_subtree(nt, bexp) }, 1), pre, &npre));
      nt_subtree_blank(nt, bexp);
      c->uses_blk_conv = 1;
    }
    if (list_late) {
      int ary = nt_new_node(nt, "ArrayNode"), sp = nt_new_node(nt, "SplatNode"), el = nt_new_node(nt, "SplatNode");
      nt_node_set_ref(nt, el, "expression", late);
      nt_node_set_arr(nt, ary, "elements", &el, 1);
      nt_node_set_ref(nt, sp, "expression", sd_hold(c, nt, hsc, id, "kws", n - 2, ary, pre, &npre));
      hargs[n - 2] = sp;
    }
    /* `{**e1, **e2}` converts as the call would (nil, to_hash, TypeError) */
    int hash = nt_new_node(nt, "HashNode");
    nt_node_set_arr(nt, hash, "elements", dyn, ndyn);
    if (ndyn == ne) nt_node_set_int(nt, hash, "kw_hash", 1);   /* (`**nil, **h` is a plain Hash in CRuby too) */
    int kread = sd_hold(c, nt, hsc, id, "kwk", -1, hash, pre, &npre);
    if (!simple && bexp >= 0 && !splat_leaf_node(nt, bexp))
      nt_node_set_ref(nt, blk, "expression", sd_hold(c, nt, hsc, id, "kwb", -1, bexp, pre, &npre));
    for (int i = 0; i < ne; i++) {
      int kept = 0;
      for (int j = 0; j < ndyn; j++) if (dyn[j] == el[i]) kept = 1;
      if (!kept) nt_subtree_blank(nt, el[i]);
    }
    int as = nt_new_node(nt, "AssocSplatNode");
    nt_node_set_ref(nt, as, "value", nt_clone_subtree(nt, kread));
    nt_node_set_arr(nt, kh, "elements", &as, 1);
    /* the empty branch is the call without the keyword hash, copied before
       the other one takes it; with a taken keyword, the call with a hash
       that holds no other key (kwsplit_taken) */
    hargs[n - 1] = kh;
    nt_node_set_arr(nt, an, "arguments", hargs, taken ? n : n - 1);
    if (n == 1 && !taken) nt_node_set_ref(nt, call, "arguments", -1);
    nt_set_safe_nav(nt, call, 0);
    nt_node_set_int(nt, call, "kwsplit", 1);
    if (taken) nt_node_set_int(nt, kh, "kwsplit_taken", 1);
    int bare = nt_clone_subtree(nt, call);
    if (taken) nt_node_set_int(nt, kh, "kwsplit_taken", 0);
    else kwsplat_drop_rows(nt, bare);
    if (!taken && ne == 1) nt_node_set_str(nt, bare, "kw_empty", nt_str(nt, kread, "name"));   /* (a `**k` it reaches is a copy all the same) */
    /* each branch runs where the call stood, in its frame, once, and so does
       every node of its copy: node_in_place says so to the load record
       (lr_unplaced), which places them there */
    if (!stmt) nt_pass_flag_set(nt, call, NT_PF_NODE_IN_PLACE);
    for (int j = bare; j < nt->count; j++) nt_pass_flag_set(nt, j, NT_PF_NODE_IN_PLACE);
    nt_node_set_int(nt, kh, "kwsplit_full", 1);   /* (the branch runs for a hash that is not empty, or holds another key) */
    nt_node_set_ref(nt, call, "arguments", an);
    nt_node_set_arr(nt, an, "arguments", hargs, n);
    int test;
    if (taken) {
      int sym = nt_new_node(nt, "SymbolNode"), one = nt_new_node(nt, "IntegerNode"), zero = nt_new_node(nt, "IntegerNode");
      nt_node_set_str(nt, sym, "value", taken);
      nt_node_set_int(nt, one, "value", 1);
      nt_node_set_int(nt, zero, "value", 0);
      int has = sd_bcall(nt, "key?", nt_clone_subtree(nt, kread), &sym, 1);
      int want = sd_if(nt, has, one, zero);
      test = sd_bcall(nt, "==", sd_bcall(nt, "size", kread, NULL, 0), &want, 1);
    }
    else
      test = sd_bcall(nt, "empty?", kread, NULL, 0);
    pre[npre++] = sd_if(nt, test, bare, call);
    if (safe) {
      head[nhead++] = sd_safe_nav(nt, rhold, pre, npre);
      memcpy(pre, head, sizeof(int) * (size_t)nhead);
      npre = nhead;
    }
    if (stmt) {
      int sl = spar[id] - 1, m = 0, k = 0;
      const int *st = nt_arr(nt, sl, "body", &m);
      int *nb = sp_xmalloc(sizeof(int) * (size_t)(m + npre));
      for (int i = 0; i < m; i++) {
        if (st[i] != id) { nb[k++] = st[i]; continue; }
        for (int j = 0; j < npre; j++) nb[k++] = pre[j];
      }
      nt_node_set_arr(nt, sl, "body", nb, k);
      free(nb);
      if (fwd) comp_stamp_nodes_from(c, base, id);
      continue;
    }
    int stmts = ast_stmts(nt, pre, npre);
    nt_node_set_ref(nt, id, "body", stmts);
    if (line > 0) { nt_node_set_int(nt, id, "node_line", line); nt_node_set_int(nt, id, "node_file", file); }
    if (col >= 0) nt_node_set_int(nt, id, "node_col", col);
    if (fwd) comp_stamp_nodes_from(c, base, id);
  }
  for (int i = 0; i < al.n; i++) { free(al.new_[i]); free(al.old_[i]); }
  free(al.new_); free(al.old_); anh_free(&al.gated); anh_free(&kwrest);
  free(spar);
  comp_grow_node_arrays(c);
}

void split_kwsplat_calls(Compiler *c, int from) { split_kwsplat_run(c, from, 0); }
/* ...and the calls of a name as written that `...` was rewritten into, `send(:puts, *, **)`, made after that run */
void split_forwarded_kwsplat_calls(Compiler *c) { split_kwsplat_run(c, 0, 1); }
