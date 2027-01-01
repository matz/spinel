/* codegen_call_lazy.c -- Enumerator::Lazy source and alias handling,
   size and class queries, and fused pipeline emission. */

#define SP_CODEGEN_ALLOW_UNSUPPORTED
#include "codegen_internal.h"
#include "repr.h"
#include "call_plan.h"
#include "value_pos.h"

/* A Lazy has no materialized value. Diagnose the stage that blocked
   fusion, or a chain held somewhere the compiler cannot splice (#9160). */
void refuse_unfused_lazy(Compiler *c, int id, TyKind rt) {
  const NodeTable *nt = c->nt;
  int an = 0;
  nt_call_args(nt, id, &an);
  if (nt_ref(nt, id, "receiver") < 0 || an > 0) return;
  /* (a super in the program's own lazy calls Enumerable's, which takes no notice of the block a bare one hands on) */
  if (!nt_pass_flag(nt, id, NT_PF_ENUM_SUPER) && (nt_ref(nt, id, "block") >= 0 || diag_user_defines(c, id, "lazy"))) return;
  if (!(ty_is_array(rt) || ty_is_hash(rt) || rt == TY_RANGE || rt == TY_FLOAT_RANGE ||
        rt == TY_STR_RANGE || rt == TY_ENUMERATOR)) return;
  if (!g_unsup.probe) lazy_retry_note(g_diag.n, nt_file_path(c->nt, (int)nt_int(c->nt, id, "node_file", 0)), (int)nt_int(c->nt, id, "node_line", 0));
  int made = 0;
  for (int up = id, d = 0; d < 16; d++) {
    int nx = an_lazy_next_call(nt, up);
    if (nx < 0) break;
    const char *xn = nt_str(nt, nx, "name");
    int xwin = is_each_window(xn);
    if (xwin && nt_ref(nt, nx, "block") < 0) {
      if (an_lazy_past_window(nt, nx))
        unsupported(c, nx, "a lazy stage after each_slice or each_cons over a source that may not "
                           "end (an endless Range, an Enumerator) is not supported yet: put the "
                           "stage ahead of each_slice, or take a finite part of the source first "
                           "(see docs/limitations.md)");
      break;
    }
    /* (a chain written in place forced by a call the pipeline does
       not fuse is held nowhere: refused naming that call, past a
       to_a the compiler added) */
    if (xn && (!lazy_stage_name(xn) || xwin) && !(is_with_index_alias(xn) && nt_ref(nt, nx, "block") < 0) &&
        !nt_int(nt, nx, "made_to_a", 0)) {
      char lmsg[320];
      snprintf(lmsg, sizeof lmsg, "a lazy chain forced by `%s` (an Enumerator::Lazy is fused into "
                                  "the call that forces it: first, to_a, force, or each { } or "
                                  "each_with_index { } after a stage such as map or select)", xn);
      unsupported(c, nx, lmsg);
    }
    made |= nt_int(nt, nx, "made_to_a", 0);
    up = nx;
  }
  if (made)
    unsupported(c, id, "a lazy chain forced by a call it is not fused into (an Enumerator::Lazy is "
                       "fused into the call that forces it: first, to_a, force, or each { } or "
                       "each_with_index { } after a stage such as map or select)");
  unsupported(c, id, "a lazy chain held in an instance, class or global variable or a "
                     "constant (an Enumerator::Lazy is fused into the call that forces it; "
                     "keep the chain in a local or force it where it is built)");
}

/* The lazy stages emit_lazy_pipeline_expr fuses, as tables. lazy_stage_name
   (analyze_util.c) is the shared NAME authority -- these tables give each
   name its op kind; `adj_only` marks a stage that only works adjacent to the
   terminal (ops collect terminal-first, so that is nops == 0). */
enum { OP_MAP, OP_FILTER, OP_TAKEWHILE, OP_DROPWHILE, OP_FILTERMAP, OP_FLATMAP,
       OP_TAKE, OP_DROP, OP_EACHSLICE, OP_EACHCONS, OP_WITHINDEX, OP_COMPACT, OP_UNIQ, OP_ZIP };
static const struct { const char *nm; int kind; int negate; int adj_only; }
LAZY_BLOCK_STAGE[] = {
  { "map",            OP_MAP,       0, 0 }, { "collect",        OP_MAP,       0, 0 },
  { "select",         OP_FILTER,    0, 0 }, { "filter",         OP_FILTER,    0, 0 },
  { "find_all",       OP_FILTER,    0, 0 }, { "reject",         OP_FILTER,    1, 0 },
  { "take_while",     OP_TAKEWHILE, 0, 0 }, { "drop_while",     OP_DROPWHILE, 0, 0 },
  { "filter_map",     OP_FILTERMAP, 0, 0 },
  /* flat_map splices its block result into the stream: only where the splice
     can go straight into the result, i.e. adjacent to the terminal. */
  { "flat_map",       OP_FLATMAP,   0, 1 }, { "collect_concat", OP_FLATMAP,   0, 1 },
  { NULL, 0, 0, 0 }
};
static const struct { const char *nm; int kind; int adj_only; }
LAZY_COUNTER_STAGE[] = {
  { "take",       OP_TAKE,      0 }, { "drop",       OP_DROP,      0 },
  { "each_slice", OP_EACHSLICE, 1 }, { "each_cons",  OP_EACHCONS,  0 },
  { NULL, 0, 0 }
};

/* True when WRITE assigns a lazy chain to a local whose every use forces it
   through a fusion-capable terminal (`first(n)` / `to_a` / `force`), so the
   broken assignment can be suppressed and each force site fuses the chain
   directly. (#2932) */
static int lazy_alias_write_suppressible_d(Compiler *c, int write, int depth);
int lazy_alias_write_suppressible(Compiler *c, int write) {
  return lazy_alias_write_suppressible_d(c, write, 0);
}
static int lazy_alias_write_suppressible_d(Compiler *c, int write, int depth) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, write) != NK_LocalVariableWriteNode || depth > 8) return 0;
  const char *vn = nt_str(nt, write, "name");
  if (!vn) return 0;
  Scope *sc = comp_scope_of(c, write);
  if (!chain_is_lazy_valued(c, nt_ref(nt, write, "value"))) return 0;
  /* no other write to the same name in this scope */
  for (int w = 0; w < nt->count; w++) {
    if (w == write) continue;
    NodeKind k = nt_kind(nt, w);
    if (!nt_is_lvar_write_kind(k))
      continue;
    const char *wn = nt_str(nt, w, "name");
    if (wn && sp_streq(wn, vn) && comp_scope_of(c, w) == sc) return 0;
  }
  /* nor a method's last statement: the write's value is what the method answers (`def lz; x = a.lazy;
     end`), and suppressed it answered nil */
  if (sc && sc->def_node >= 0 && sc->body >= 0) {
    int bn = 0; const int *bs = nt_arr(nt, sc->body, "body", &bn);
    if (bs && bn > 0 && bs[bn - 1] == write) return 0;
  }
  /* every read must be the receiver of a fusion-capable forcing terminal */
  NT_FOREACH_KIND(nt, NK_LocalVariableReadNode, r) {
    const char *rn = nt_str(nt, r, "name");
    if (!rn || !sp_streq(rn, vn) || comp_scope_of(c, r) != sc) continue;
    /* Walk outward from the read: further lazy transforms keep the chain
       lazy (`c = arr.lazy; c.map { }.to_a`), so follow them and demand that
       the OUTERMOST call is a fusion-capable terminal (#3012). */
    int forced = 0, node = r;
    for (int depth = 0; depth < 16; depth++) {
      int call = an_lazy_next_call(nt, node);
      if (call < 0) break;
      const char *cn = nt_str(nt, call, "name");
      if (!cn) break;
      int ac = 0; int ar = nt_ref(nt, call, "arguments");
      if (ar >= 0) nt_arr(nt, ar, "arguments", &ac);
      /* bare `first` forces too (it is first(1) unwrapped, #3357) */
      if ((sp_streq(cn, "first") && ac <= 1) || is_lazy_force(cn) || an_lazy_each_fuses(c, call)) {
        forced = 1; break;
      }
      if (!lazy_stage_name(cn)) break;
      node = call;
    }
    /* ...or the chain is held in another such local, whose uses force it
       (`b = a.map { }; b.to_a`): the force fuses the chain through both */
    if (!forced && node != r) {
      for (int w2 = comp_lwrite_of_value(c, node); w2 >= 0 && !forced; w2 = comp_lwrite_next(c, w2))
        if (comp_scope_of(c, w2) == sc && lazy_alias_write_suppressible_d(c, w2, depth + 1)) forced = 1;
    }
    if (!forced) return 0;
  }
  return 1;
}

/* Is n made of literals alone (numbers, Strings, Symbols, nil, true, false,
   constants, and Ranges and Arrays of them)? Evaluated again it answers
   the same. */
static int lazy_src_constant(const NodeTable *nt, int n) {
  if (n < 0) return 1;
  switch (nt_kind(nt, n)) {
    case NK_IntegerNode: case NK_FloatNode: case NK_StringNode: case NK_SymbolNode:
    case NK_NilNode: case NK_TrueNode: case NK_FalseNode:
    case NK_ConstantReadNode: case NK_ConstantPathNode: return 1;
    case NK_RangeNode: return lazy_src_constant(nt, nt_ref(nt, n, "left")) && lazy_src_constant(nt, nt_ref(nt, n, "right"));
    case NK_ParenthesesNode: return lazy_src_constant(nt, nt_ref(nt, n, "body"));
    case NK_ArrayNode: case NK_StatementsNode: {
      int m = 0; const int *el = nt_arr(nt, n, nt_kind(nt, n) == NK_ArrayNode ? "elements" : "body", &m);
      for (int i = 0; i < m; i++) if (!lazy_src_constant(nt, el[i])) return 0;
      return 1;
    }
    default: return 0;
  }
}
/* Is call n a builtin's view of its receiver that a walk reads: an
   Enumerator a builtin makes over it (each_slice, each_with_index), or a
   to_a the compiler routes a walk through (a Hash's pairs, an Enumerator's
   items), which the desugar that makes it marks `made_to_a`, a mark a
   clone of the code keeps? A to_a the program writes is eager in CRuby
   too. */
static int lazy_src_view(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, n) != NK_CallNode || cplan_user(c, n).dispatch != CP_NONE) return 0;
  if (nt_ref(nt, n, "receiver") < 0) return 0;
  return repr_as_ty(c, n) == TY_ENUMERATOR || (nt_name_is2(nt, n, SYM_TO_A, SYM_ENTRIES) && nt_int(nt, n, "made_to_a", 0));
}
/* Is call n a String iterator's Enumerator over a String, or a String
   iterator on a boxed receiver? */
static int lazy_src_str_iter(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  int r = nt_kind(nt, n) == NK_CallNode ? nt_ref(nt, n, "receiver") : -1;
  if (r < 0) return 0;
  TyKind rt = repr_as_ty(c, r);
  return ((ty_is_string(rt)) && repr_as_ty(c, n) == TY_ENUMERATOR) ||
         (rt == TY_POLY && nt_name_has(nt, n, BN_STR_EACH_ITER));
}
/* Is n a read of a local of write's scope that no write of it can rebind
   between `write` and the force: every write of it comes before `write` in
   the code (a later node), and none sits in a loop or block that holds
   `write` too, whose next round runs it after `write`? Read again at the
   force, it reads the same value. */
static int lazy_src_stable_local(Compiler *c, int n, int write) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, n) != NK_LocalVariableReadNode) return 0;
  const char *vn = nt_str(nt, n, "name");
  Scope *sc = comp_scope_of(c, write);
  if (!vn || comp_scope_of(c, n) != sc) return 0;
  for (int w = comp_lvw_first(c, vn); w >= 0; w = comp_lvw_next(c, w))
    if (comp_scope_of(c, w) == sc && w >= write) return 0;
  const int *par = codegen_node_parents(c, write);
  for (int p = par ? par[write] : -1; p >= 0; p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_DefNode || k == NK_LambdaNode) break;
    if ((k == NK_WhileNode || k == NK_UntilNode || k == NK_ForNode || k == NK_BlockNode) &&
        subtree_writes_var(c, p, vn, VW_LOCAL))
      return 0;
  }
  return 1;
}
/* Does every read of write's local in its scope find write's chain
   (lazy_alias_chain), so each force site fuses it and reads the kept
   source, and none reads the local's value? */
static int lazy_alias_reads_fuse(Compiler *c, int write) {
  const NodeTable *nt = c->nt;
  const char *vn = nt_str(nt, write, "name");
  Scope *sc = comp_scope_of(c, write);
  int si = (int)(sc - c->scopes), val = nt_ref(nt, write, "value");
  for (int e = comp_vsite_first(c, VS_READ, NK_LocalVariableReadNode, vn, si); e >= 0; e = comp_vsite_next(c, e)) {
    int r = comp_vsite_var(c, e);
    if (nt_kind(nt, r) != NK_LocalVariableReadNode || comp_scope_of(c, r) != sc || !sp_streq(nt_str(nt, r, "name"), vn))
      continue;
    if (lazy_alias_chain(c, r) != val) return 0;
  }
  return 1;
}
/* The value a lazy chain held in a local is made from, evaluated once
   where the local is written, as in CRuby: when `write` is a write
   lazy_alias_write_suppressible drops and every read of the local fuses
   its chain, the receiver of the chain's `lazy` (its source), or, for a
   builtin's view of a receiver (lazy_src_view), that receiver, the view
   being made again where the chain is forced, so it reads its receiver
   then, as CRuby's walk does; -1 for a value made of literals, a local read
   again to the same value, or none. The write keeps it in the local, boxed,
   and each force site (emit_lazy_pipeline_expr) reads it from there;
   before, the source ran at each force site and never at the write. A
   source held in another such local is that local's. An Enumerator over a
   String copies the String's bytes in the default build, where it stays at
   each force site, reading the String as it is then. it is evaluated once where it holds the handle (str_each_enum_keeps), or
   where the rule does not share the String, whose bytes then change through
   no other name; a view of it keeps that Enumerator. */
static int lazy_alias_src_hoist_1(Compiler *c, int write) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, write) != NK_LocalVariableWriteNode) return -1;
  int src = -1;
  for (int cur = nt_ref(nt, write, "value"), hops = 0; cur >= 0 && hops < 32; hops++) {
    if (nt_kind(nt, cur) != NK_CallNode) return -1;
    const char *nm = nt_str(nt, cur, "name");
    int r = nt_paren_single(c->nt, nt_ref(nt, cur, "receiver"));
    if (is_lazy_name(nm) && nt_ref(nt, cur, "block") < 0 && !chain_is_lazy_valued(c, r)) { src = r; break; }
    cur = r;
  }
  if (src < 0) return -1;
  for (int d = 0; d < 8; d++) {
    if (lazy_src_str_iter(c, src)) {
      int sr = nt_ref(nt, src, "receiver");
      if (repr_as_ty(c, sr) == TY_POLY ||
          (str_each_recv_shares(c, sr) && !str_each_enum_keeps(c, src)))
        return -1;
      break;
    }
    if (!lazy_src_view(c, src)) break;
    src = nt_paren_single(c->nt, nt_ref(nt, src, "receiver"));
  }
  if (lazy_src_constant(nt, src) || lazy_src_stable_local(c, src, write)) return -1;
  Repr st_repr = repr_of(c, src);
  TyKind st = st_repr.as_ty;
  if (st_repr.kind != RK_BOXED && st != TY_RANGE && st != TY_STR_RANGE && st != TY_FLOAT_RANGE && !needs_root(st)) return -1;
  /* a variable read as another kind (a Hash walked as its pairs) is a view
     with no call to make again */
  if (nt_kind(nt, src) == NK_LocalVariableReadNode) {
    LocalVar *sv = scope_local(comp_scope_of(c, src), nt_str(nt, src, "name"));
    if (!sv || sv->type != st) return -1;
  }
  LocalVar *lv = scope_local(comp_scope_of(c, write), nt_str(nt, write, "name"));
  if (!lv || lv->type != TY_POLY || !lazy_alias_write_suppressible(c, write) || !lazy_alias_reads_fuse(c, write))
    return -1;
  return src;
}
/* (asked once per write: the write and each force site of its chain ask,
   and lazy_alias_write_suppressible walks the local's every read) */
int lazy_alias_src_hoist(Compiler *c, int write) {
  if (write < 0) return -1;
  if (write >= c->lazy_hoist_n) {
    int n = c->nt->count > write ? c->nt->count : write + 1;
    int *g = sp_xrealloc(c->lazy_hoist, sizeof *g * (size_t)n);
    memset(g + c->lazy_hoist_n, 0, sizeof *g * (size_t)(n - c->lazy_hoist_n));
    c->lazy_hoist = g;
    c->lazy_hoist_n = n;
  }
  if (!c->lazy_hoist[write]) c->lazy_hoist[write] = lazy_alias_src_hoist_1(c, write) + 2;
  return c->lazy_hoist[write] - 2;
}
/* The local write whose value (lazy_alias_src_hoist) the source src of a
   lazy chain is, or is a view of, or -1: the write of the chain src's
   `lazy` call heads. */
static int lazy_src_hoist_write(Compiler *c, int src) {
  int n = -1;
  for (int k = comp_recv_parent(c, src); k >= 0; k = comp_recv_parent(c, k)) n = k;
  if (n < 0) return -1;
  for (int w = comp_lwrite_of_value(c, n); w >= 0; w = comp_lwrite_next(c, w)) {
    int h = lazy_alias_src_hoist(c, w);
    for (int v = src, d = 0; h >= 0 && v >= 0 && d < 9; v = nt_paren_single(c->nt, nt_ref(c->nt, v, "receiver")), d++) {
      if (v == h) return w;
      if (nt_kind(c->nt, v) != NK_CallNode) break;
    }
  }
  return -1;
}

/* Is src a Range literal with a begin, whose ends a chain reads where they
   are written? One with none (`(..3)`, `(nil..3)`) is read as a Range held in
   a variable is, and a walk of it raises. */
static int lazy_range_literal(const NodeTable *nt, int src) {
  if (nt_kind(nt, src) != NK_RangeNode) return 0;
  int lo = nt_ref(nt, src, "left");
  return lo >= 0 && nt_kind(nt, lo) != NK_NilNode;
}

/* `<source>.lazy.<ops>.size`: the source size propagated through the chain, no
   iteration. Size-preserving stages (map/collect) keep it; take(n)/drop(n)
   transform it (min / max(0,-)); any element-count-changing stage (select,
   reject, filter, filter_map, flat_map, take_while, drop_while) makes it nil. An
   endless source is Float::INFINITY unless a take bounds it. (#2485) */
int emit_lazy_size_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *tname = nt_str(nt, id, "name");
  if (!tname || !sp_streq(tname, "size") || nt_ref(nt, id, "block") >= 0) return 0;
  { int ar = nt_ref(nt, id, "arguments"); int ac = 0; if (ar >= 0) nt_arr(nt, ar, "arguments", &ac); if (ac != 0) return 0; }
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return 0;
  enum { LK_MAP, LK_TAKE, LK_DROP, LK_KILL };
  struct { int kind; int arg; } ops[32]; int nops = 0;
  int cur = recv, lazy_src = -1;
  while (cur >= 0 && nt_kind(nt, cur) == NK_CallNode) {
    const char *nm = nt_str(nt, cur, "name");
    if (!nm) return 0;
    if (is_lazy_name(nm) && nt_ref(nt, cur, "block") < 0) { lazy_src = nt_paren_single(c->nt, nt_ref(nt, cur, "receiver")); break; }
    int blk = nt_ref(nt, cur, "block");
    if (nops >= 32) return 0;
    if (is_take_drop(nm) && blk < 0) {
      int ar = nt_ref(nt, cur, "arguments"); int ac = 0; const int *av = ar >= 0 ? nt_arr(nt, ar, "arguments", &ac) : NULL;
      if (ac != 1 || !av) return 0;
      ops[nops].kind = sp_streq(nm, "take") ? LK_TAKE : LK_DROP; ops[nops].arg = av[0]; nops++;
      cur = nt_ref(nt, cur, "receiver"); continue;
    }
    if (blk < 0) return 0;
    if (is_map_alias(nm)) { ops[nops].kind = LK_MAP; ops[nops].arg = -1; nops++; }
    else if (sp_streq(nm, "select") || sp_streq(nm, "filter") || sp_streq(nm, "find_all") ||
             sp_streq(nm, "reject") || sp_streq(nm, "take_while") || sp_streq(nm, "drop_while") ||
             sp_streq(nm, "filter_map") || sp_streq(nm, "flat_map") || sp_streq(nm, "collect_concat")) {
      ops[nops].kind = LK_KILL; ops[nops].arg = -1; nops++;
    }
    else return 0;
    cur = nt_ref(nt, cur, "receiver");
  }
  if (lazy_src < 0) return 0;
  TyKind st = repr_as_ty(c, lazy_src);
  int src_is_range = (st == TY_RANGE);
  /* an empty `[]` literal source infers UNKNOWN; treat any ArrayNode as an array */
  int src_is_arr = ty_is_array(st) ||
                   (nt_kind(nt, lazy_src) == NK_ArrayNode);
  if (!src_is_range && !src_is_arr) return 0;
  int range_lit = src_is_range && lazy_range_literal(nt, lazy_src);
  /* any element-count-changing stage -> nil (a Range that may have no begin is asked first, below) */
  int kill = 0; for (int i = 0; i < nops; i++) if (ops[i].kind == LK_KILL) kill = 1;
  if (kill && (!src_is_range || range_lit)) { buf_puts(b, "sp_box_nil()"); return 1; }
  int has_take = 0; for (int i = 0; i < nops; i++) if (ops[i].kind == LK_TAKE) has_take = 1;
  int endless = 0, excl = 0, lo = -1, hi = -1, trange = -1;
  if (src_is_range) {
    if (range_lit) {
      excl = nt_range_excl(nt, lazy_src);
      hi = nt_ref(nt, lazy_src, "right"); lo = nt_ref(nt, lazy_src, "left");
      endless = lazy_endpoint_is_infinite(c, hi);
    }
    else {
      int one;
      switch (vp_one(nt, lazy_src, VPS_NONE | VP_PARENS_ONLY, &one)) {
      case VP1_NODE:
        if (lazy_range_literal(nt, one)) endless = lazy_endpoint_is_infinite(c, nt_ref(nt, one, "right"));
        break;
      case VP1_NIL: break;
      case VP1_MANY: break;
      }
      trange = ++g_tmp; Buf sb = expr_buf(c, lazy_src);
      emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_Range _t%d = %s;\n", trange, sb.p ? sb.p : "(sp_Range){0}"); free(sb.p);
    }
  }
  /* endless source with no bounding take -> Float::INFINITY */
  if (endless && !has_take && !kill) { buf_puts(b, "(SP_FLT(1.0)/SP_FLT(0.0))"); return 1; }
  /* compute source length (INTPTR_MAX sentinel for an endless source; a take
     below reduces it to a finite value -- guaranteed here since has_take). */
  /* build the source-length expression into a local buffer first: an array
     literal source boxes with its own g_pre decls, which must precede this line. */
  Buf lenb; memset(&lenb, 0, sizeof lenb);
  if (src_is_range) {
    if (endless) buf_puts(&lenb, "INTPTR_MAX");
    else if (range_lit) { buf_puts(&lenb, "("); emit_int_expr(c, hi, &lenb); buf_puts(&lenb, " - "); emit_int_expr(c, lo, &lenb); buf_printf(&lenb, " + %d)", 1 - excl); }
    else buf_printf(&lenb, "(_t%d.noend || _t%d.nobeg ? (sp_int)INTPTR_MAX : _t%d.last - _t%d.first + 1 - (sp_int)_t%d.excl)", trange, trange, trange, trange, trange);
  }
  else {
    buf_puts(&lenb, "sp_poly_length("); emit_boxed(c, lazy_src, &lenb); buf_puts(&lenb, ")");
  }
  int tsz = ++g_tmp;
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_int _t%d = %s;\n", tsz, lenb.p ? lenb.p : "0");
  free(lenb.p);
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "if (_t%d < 0) _t%d = 0;\n", tsz, tsz);
  /* apply take/drop source->terminal (ops were collected terminal-first) */
  for (int i = nops - 1; i >= 0; i--) {
    if (ops[i].kind == LK_MAP || ops[i].kind == LK_KILL) continue;
    emit_indent(g_pre, g_indent);
    if (ops[i].kind == LK_TAKE) {
      buf_puts(g_pre, "{ sp_int _n = "); emit_int_expr(c, ops[i].arg, g_pre);
      buf_printf(g_pre, "; if (_n < 0) _n = 0; if (_n < _t%d) _t%d = _n; }\n", tsz, tsz);
    }
    else {
      buf_puts(g_pre, "{ sp_int _n = "); emit_int_expr(c, ops[i].arg, g_pre);
      buf_printf(g_pre, "; _t%d = _t%d > _n ? _t%d - _n : 0; }\n", tsz, tsz, tsz);
    }
  }
  /* a Range with no begin has no size, which is known once the counts have run */
  if (trange >= 0) {
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "if (_t%d.nobeg) sp_raise_cls(\"TypeError\", \"can't iterate from NilClass\");\n", trange);
  }
  if (kill) { buf_puts(b, "sp_box_nil()"); return 1; }
  /* (a Range value that may be endless answers Infinity when it is, boxed) */
  if (trange >= 0 && !has_take && repr_of(c, id).kind == RK_BOXED)
    buf_printf(b, "(_t%d.noend ? sp_box_float(SP_FLT(1.0)/SP_FLT(0.0)) : sp_box_int(_t%d))", trange, tsz);
  else buf_printf(b, "_t%d", tsz);
  return 1;
}

/* `<lazy chain>.class` -> Enumerator::Lazy, without forcing the chain. */
int emit_lazy_class_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || !is_class_query(nm) || nt_ref(nt, id, "block") >= 0) return 0;
  { int ar = nt_ref(nt, id, "arguments"); int ac = 0;
    if (ar >= 0) nt_arr(nt, ar, "arguments", &ac);
    if (ac != 0) return 0; }
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || !chain_is_lazy_valued(c, recv)) return 0;
  emit_builtin_class_value(c, "Enumerator::Lazy", b);
  return 1;
}

/* The projected item may still represent several arguments to the stage. */
static void emit_lazy_item_binds(Compiler *c, int block, const char *value, const char *pair, int indent) {
  char yielded[96];
  snprintf(yielded, sizeof yielded, "sp_yielded_args(%s, %s)", pair, value);
  if (emit_boxed_step_binds(c, block, yielded, g_pre, indent, 0)) return;
  const char *name = block_param_name(c, block, 0);
  int np = 0;
  while (block_param_name(c, block, np)) np++;
  if (np > 1 || (name && block_rest_marker(c, block))) {
    int t = ++g_tmp;
    emit_indent(g_pre, indent);
    emit_root_rbval(g_pre, t, value, "\n");
    if (*pair != '0') {
      /* An earlier predicate can shrink a spread Array to one argument. */
      emit_indent(g_pre, indent);
      buf_printf(g_pre, "if (%s && sp_poly_length(_t%d) == 1) _t%d = sp_yielded_first(%s, _t%d);\n",
                 pair, t, t, pair, t);
    }
    emit_autosplat_params(c, block, np, t, indent);
    return;
  }
  Scope *scope = comp_scope_of(c, block);
  LocalVar *local = scope && name ? scope_local(scope, name) : NULL;
  if (!local) return;
  Repr slot = repr_of_slot(c, local);
  TyKind type = slot.as_ty;
  emit_indent(g_pre, indent);
  buf_printf(g_pre, "lv_%s = ", rename_local(name));
  char first[96];
  if (*pair != '0') {
    snprintf(first, sizeof first, "sp_yielded_first(%s, %s)", pair, value);
    value = first;
  }
  if (ty_is_untyped(type)) buf_puts(g_pre, value);
  else if (slot_is_oint(local)) emit_unbox_nilable_text(c, type, value, g_pre);
  else emit_unbox_repr(c, slot, value, g_pre);
  buf_puts(g_pre, ";\n");
}

/* A stage block with a `next` of its own answers the `next`'s value, as
   it answers its tail: the body runs in a do { } while (0), whose
   `continue` leaves the block and not the pipeline's loop, and both values
   land in the boxed carrier _t<carrier> that the stage then reads. */
static void emit_lazy_next_carrier(Compiler *c, int body, int carrier, int indent) {
  int bn = 0; const int *bb = nt_arr(c->nt, body, "body", &bn);
  char nx[24]; snprintf(nx, sizeof nx, "_t%d", carrier);
  CgLoopState sv_loop = cg_loop_enter();
  g_cg.loop.next_var = nx; g_cg.loop.res_poly = 1; g_cg.loop.next_ty = TY_UNKNOWN; g_cg.loop.next_handle = 0; g_cg.loop.next_oint = 0;
  emit_indent(g_pre, indent);
  buf_printf(g_pre, "sp_RbVal %s = sp_box_nil(); SP_GC_ROOT_RBVAL(%s);\n", nx, nx);
  emit_indent(g_pre, indent); buf_puts(g_pre, "do {\n");
  emit_iter_step_lead(c, body, bn - 1, g_pre, indent + 1);
  Buf eb = {0};
  int svind = g_indent; g_indent = indent + 1; emit_boxed(c, bb[bn - 1], &eb); g_indent = svind;
  emit_indent(g_pre, indent + 1);
  buf_printf(g_pre, "%s = %s;\n", nx, eb.p ? eb.p : "sp_box_nil()"); free(eb.p);
  emit_indent(g_pre, indent); buf_puts(g_pre, "} while (0);\n");
  cg_loop_leave(sv_loop);
}

/* The stage block's value at the pipeline's indent: its carrier when it
   has one, else its tail, boxed (lazy_stage_value) or as a C condition
   (lazy_stage_cond). */
static void lazy_stage_value(Compiler *c, int tail, int carrier, int indent, Buf *b) {
  if (carrier) { buf_printf(b, "_t%d", carrier); return; }
  int svind = g_indent; g_indent = indent; emit_boxed(c, tail, b); g_indent = svind;
}
static void lazy_stage_cond(Compiler *c, int tail, int carrier, int indent, Buf *b) {
  if (carrier) { buf_printf(b, "sp_poly_truthy(_t%d)", carrier); return; }
  int svind = g_indent; g_indent = indent; emit_cond(c, tail, b); g_indent = svind;
}

/* One item of a fused chain handed to its terminal `each { }`'s block: the
   parameters bound from it as a stage's are, then the body as statements
   in the pipeline's loop (a `next` is its `continue`). */
static void emit_lazy_each_step(Compiler *c, int block, const char *value, const char *pair, int indent) {
  emit_indent(g_pre, indent); buf_puts(g_pre, "{\n");
  emit_lazy_item_binds(c, block, value, pair, indent + 1);
  emit_iter_step_body(c, block, g_pre, indent + 1);
  emit_indent(g_pre, indent); buf_puts(g_pre, "}\n");
}
/* A count a lazy stage takes (each_slice's, first's, take's, with_index's
   offset) as the sp_int its temp holds: an Integer is its value, and any
   other value (a local that may hold another kind) converts as CRuby's
   NUM2LONG does, a TypeError for one that is no number. */
static Buf lazy_count_buf(Compiler *c, int node) {
  if (repr_as_ty(c, node) == TY_INT) return expr_buf(c, node);
  Buf b; memset(&b, 0, sizeof b);
  emit_int_expr(c, node, &b);
  return b;
}
/* take(n), drop(n) and first(n) raise CRuby's ArgumentError for a negative
   count, whatever the stages ahead of them are: `lazy.take(-1)` */
static void lazy_count_sign_check(int t, const char *verb) {
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "if (_t%d < 0) sp_raise_cls(\"ArgumentError\", \"attempt to %s negative size\");\n", t, verb);
}
/* with_index's offset: an Integer is the first index, and nil is 0. CRuby
   pairs the first element with any other offset as it is (2.7, then 3, 4)
   once the offset converts as NUM2LONG does: that keeps no sp_int, so it
   raises NotImplementedError after the conversion (which raises CRuby's
   TypeError or RangeError for an offset that does not convert). */
static Buf lazy_offset_buf(Compiler *c, int node) {
  TyKind t = repr_as_ty(c, node);
  if (t == TY_INT) return expr_buf(c, node);
  if (t == TY_FLOAT) unsupported(c, node, "a lazy with_index offset that is a Float (CRuby pairs the first element with it as it is)");
  Buf vb = {0}, b = {0};
  emit_boxed(c, node, &vb);
  /* (a Bignum is an Integer: its conversion gives the value, or CRuby's RangeError) */
  buf_printf(&b, "({ sp_RbVal _wo = %s; _wo.tag == SP_TAG_NIL ? (sp_int)0 : _wo.tag == SP_TAG_INT ? _wo.v.i : "
                 "_wo.tag == SP_TAG_BIGINT ? sp_poly_arg_int_chk(_wo) : "
                 "((void)sp_poly_arg_int_chk(_wo), sp_raise_cls(\"NotImplementedError\", "
                 "\"a lazy with_index offset that is not an Integer or nil\"), (sp_int)0); })",
             vb.p ? vb.p : "sp_box_nil()");
  free(vb.p);
  return b;
}
/* (int-range | int-array).lazy.<map/select/reject/filter/take_while...>
   .{first(n) | take(n) | to_a | force}: fuse the whole lazy chain into one int
   loop collecting into an sp_IntArray, short-circuiting at the terminal count.
   Int-typed throughout (source and every stage stay sp_int). Returns 1 if it
   handled the call. */
static int emit_lazy_pipeline_expr_1(Compiler *c, int id, Buf *b);
/* (a source the chain's local keeps is bound to its read for the
   emission, and unbound after it) */
int emit_lazy_pipeline_expr(Compiler *c, int id, Buf *b) {
  int mark = g_argov.n;
  CgSelfState sv_self = g_cg.self;
  int sv_moves = comp_scope_move_depth();
  int r = emit_lazy_pipeline_expr_1(c, id, b);
  g_cg.self = sv_self;
  comp_scope_move_unwind(sv_moves);
  view_unbind(mark);
  return r;
}
typedef struct { int kind; int block; int negate; int arg; int cnt; int lim; } LazyOp;

typedef struct {
  Compiler *c;
  const NodeTable *nt;
  int id;
  int is_each, each_blk, is_first, is_toa, has_count, count_node;
  const char *tname;
  LazyOp ops[16];
  int nops;
  int lazy_src;
  int src_is_range, src_is_intarr, src_is_enum, src_is_poly, src_is_srange, src_is_frange, src_is_arr;
  int excl, endless, right, left_n, src_range_literal, trange;
  int tres, tn, tlo, lo_bind, thi, hi_bind, tsrc, tesrc, src_bind, tloop, tv, tenum, tenum_fib;
  PolyWalkRegion region;   /* (around the loop, where a run is closed however a block leaves it) */
  char vbuf[24];
  char cbuf[64];
  char source_pair[24];
} LazyPipeCtx;
/* Does each pass of the chain only compute on scalars, so that a poll once per SP_SIG_CHUNK passes is soon enough? */
static int lazy_pipe_chunks(const LazyPipeCtx *P) {
  if (P->each_blk >= 0 && P->is_each) return 0;
  for (int i = 0; i < P->nops; i++) {
    const LazyOp *op = &P->ops[i];
    if (op->kind == OP_TAKE || op->kind == OP_DROP) continue;
    if (op->block < 0 || !poll_chunk_body(P->c, nt_ref(P->nt, op->block, "body"))) return 0;
  }
  return 1;
}

/* Walk a lazy call chain backward from recv, populating P->ops (terminal-first)
   and P->lazy_src. Returns 1 if the chain can fuse, 0 otherwise. */
static int lazy_pipe_collect_ops(LazyPipeCtx *P, int recv) {
  Compiler *c = P->c;
  const NodeTable *nt = P->nt;
  /* each_with_index { } is each { } after a with_index stage */
  if (P->is_each && sp_streq(P->tname, "each_with_index"))
    P->ops[P->nops++] = (LazyOp){ .kind = OP_WITHINDEX, .block = -1, .arg = -1, .cnt = -1, .lim = -1 };
  /* The chain may be held in a variable (`b = arr.lazy.map { }; b.first(2)`).
     Resolve a single-plain-write local back to the chain it was assigned so
     the pipeline fuses the same way the inline form does (#3012). */
  int cur = lazy_resolve_chain(c, recv);
  while (cur >= 0 && nt_kind(nt, cur) == NK_CallNode) {
    const char *nm = nt_str(nt, cur, "name");
    if (!nm) return 0;
    if (is_lazy_name(nm) && nt_ref(nt, cur, "block") < 0) {
      int lrcv = nt_paren_single(nt, nt_ref(nt, cur, "receiver"));
      /* re-lazy on an already-lazy chain (`...lazy.each_cons(2).lazy.select`)
         is transparent: keep walking the underlying chain (#3318) */
      if (chain_is_lazy_valued(c, lrcv)) { cur = lrcv; continue; }
      P->lazy_src = lrcv;
      break;
    }
    LazyOp op = { .block = -1, .arg = -1, .cnt = -1, .lim = -1 };
    int matched = 0;
    /* with_index / each_with_index with no block pairs each element with a
       running counter. As a fused stage it indexes a chain over an endless
       source, which materializing cannot do (#3840). */
    if (is_with_index_alias(nm) && nt_ref(nt, cur, "block") < 0) {
      int ar = nt_ref(nt, cur, "arguments");
      int ac = 0; const int *av = ar >= 0 ? nt_arr(nt, ar, "arguments", &ac) : NULL;
      if (ac > 1 || P->nops >= 16) return 0;
      if (ac == 1 && !sp_streq(nm, "with_index")) return 0;   /* no offset form */
      op.kind = OP_WITHINDEX;
      op.arg = (ac == 1 && av) ? av[0] : -1;
      matched = 1;
    }
    /* compact drops nil; uniq passes an element whose key (the element, or
       its block's answer) it has not passed before; zip pairs each element
       with the next of each argument's own walk (arg: the call, its
       arguments read at the emission) */
    else if ((sp_streq(nm, "compact") || sp_streq(nm, "uniq") || is_zip_name(nm)) &&
             (sp_streq(nm, "uniq") || nt_ref(nt, cur, "block") < 0)) {
      int zc; const int *zv = nt_call_args(nt, cur, &zc);
      if (P->nops >= 16 || (!is_zip_name(nm) && zc > 0)) return 0;
      for (int k = 0; k < zc; k++)
        if (!zv || nt_kind(nt, zv[k]) == NK_SplatNode || nt_kind(nt, zv[k]) == NK_BlockArgumentNode) return 0;
      int ub = nt_ref(nt, cur, "block");
      if (ub >= 0 && nt_kind(nt, ub) != NK_BlockNode) return 0;
      op.kind = sp_streq(nm, "compact") ? OP_COMPACT : sp_streq(nm, "uniq") ? OP_UNIQ : OP_ZIP;
      op.block = ub;
      op.arg = op.kind == OP_ZIP ? cur : -1;
      matched = 1;
    }
    if (!matched) {
      int cs = -1;
      for (int i = 0; LAZY_COUNTER_STAGE[i].nm; i++)
        if (sp_streq(nm, LAZY_COUNTER_STAGE[i].nm) &&
            (!LAZY_COUNTER_STAGE[i].adj_only || P->nops == 0)) { cs = i; break; }
      if (cs >= 0 && nt_ref(nt, cur, "block") < 0) {
        int ac; const int *av = nt_call_args(nt, cur, &ac);
        if (ac != 1 || !av || P->nops >= 16) return 0;
        op.kind = LAZY_COUNTER_STAGE[cs].kind;
        op.arg = av[0];
        matched = 1;
      }
    }
    if (!matched) {
      int blk = nt_ref(nt, cur, "block");
      /* (a block handed on that desugar_reduce_proc_arg left has no body to splice) */
      if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode || P->nops >= 16) return 0;
      int bs = -1;
      for (int i = 0; LAZY_BLOCK_STAGE[i].nm; i++)
        if (sp_streq(nm, LAZY_BLOCK_STAGE[i].nm) &&
            (!LAZY_BLOCK_STAGE[i].adj_only || P->nops == 0)) { bs = i; break; }
      if (bs < 0) return 0;
      op.kind = LAZY_BLOCK_STAGE[bs].kind;
      op.negate = LAZY_BLOCK_STAGE[bs].negate;
      op.block = blk;
    }
    P->ops[P->nops++] = op;
    /* the rest of the chain may be held in a variable
       (`s = src.lazy.select{}; s.each_cons(2).first(2)`) */
    cur = lazy_resolve_chain(c, nt_ref(nt, cur, "receiver"));
  }
  /* An ENDLESS range is its own lazy source: there is no array to materialize,
     so `(1..).each_cons(2).first(2)` has nowhere else to go and raised rather
     than answering the leading windows (#3840). A bounded range keeps the
     eager path, which the redispatch already serves. */
  if (P->lazy_src < 0 && P->nops > 0 && cur >= 0) {
    int rr = nt_paren_single(nt, cur);
    if (rr >= 0 && nt_kind(nt, rr) == NK_RangeNode &&
        nt_ref(nt, rr, "right") < 0 && nt_ref(nt, rr, "left") >= 0)
      P->lazy_src = rr;
  }
  if (P->lazy_src < 0) return 0;
  /* An each_slice or each_cons on a Lazy is Enumerable's, whose
     Enumerator's each answers the Lazy: no fused each answers that */
  if (P->is_each) {
    if (P->nops == 0) return 0;
    for (int oi = 0; oi < P->nops; oi++)
      if (P->ops[oi].kind == OP_EACHSLICE || P->ops[oi].kind == OP_EACHCONS) return 0;
  }
  return 1;
}

/* Bind a hoisted source (evaluated where the chain's local was written) to its
   local read for the duration of pipeline emission. */
static void lazy_pipe_bind_hoisted_src(LazyPipeCtx *P) {
  Compiler *c = P->c;
  const NodeTable *nt = P->nt;
  int hw = lazy_src_hoist_write(c, P->lazy_src);
  if (hw < 0) return;
  /* (the source, or the receiver of the view the source is) */
  int hn = lazy_alias_src_hoist(c, hw);
  Buf lr = {0}, ub = {0};
  emit_local_ref(c, hw, nt_str(nt, hw, "name"), &lr);
  Repr hr = repr_of(c, hn);
  if (hr.kind == RK_BOXED) buf_puts(&ub, lr.p);
  else emit_unbox_text(c, hr.as_ty, lr.p, &ub);
  /* (the pipeline walks an Integer Range literal's ends, which the kept Range's are; a String one, or a boxed
     one, whose kind the run decides, it streams whole: lazy_pipe_classify_src) */
  if (hn == P->lazy_src && lazy_range_literal(nt, P->lazy_src) && hr.kind != RK_BOXED && hr.as_ty == TY_RANGE) {
    int rl = nt_ref(nt, P->lazy_src, "left"), rr = nt_ref(nt, P->lazy_src, "right");
    /* (an end the analysis boxed, a promoted Integer, reads boxed) */
    if (rl >= 0)
      view_bind(rl, repr_of(c, rl).kind == RK_BOXED ? "sp_box_int((%s).first)" : "(%s).first", ub.p);
    if (rr >= 0 && !lazy_endpoint_is_infinite(c, rr))
      view_bind(rr, repr_of(c, rr).kind == RK_BOXED ? "sp_box_int((%s).last)" : "(%s).last", ub.p);
  }
  else view_bind(hn, "%s", ub.p);
  free(lr.p); free(ub.p);
}

/* Classify P->lazy_src, materialize non-literal sp_Range values, and reject
   unbounded to_a/force over an endless range. Returns 1 if fusible. */
static int lazy_pipe_classify_src(LazyPipeCtx *P) {
  Compiler *c = P->c;
  const NodeTable *nt = P->nt;
  Repr sr = repr_of(c, P->lazy_src);
  TyKind st = sr.as_ty;
  P->src_is_range = (sr.range == TY_INT);
  P->src_is_intarr = (sr.elem == TY_INT);
  P->src_is_enum = (st == TY_ENUMERATOR);
  /* a boxed source streams as an Enumerator over it (sp_poly_lazy_src) */
  P->src_is_poly = (st == TY_POLY && !(diag_user_defines(c, P->id, "lazy") && an_lazy_user_live_at(c, P->lazy_src)));
  if (P->src_is_poly) P->src_is_enum = 1;
  /* a String Range streams the same way once boxed, an endless one by succ */
  P->src_is_srange = (st == TY_STR_RANGE);
  /* (a Float Range too, whose walk raises for a Float start) */
  P->src_is_frange = (st == TY_FLOAT_RANGE);
  if (P->src_is_srange || P->src_is_frange) P->src_is_enum = 1;
  /* other array kinds iterate a boxed-element snapshot. An empty `[]` literal
     has no element type and so infers UNKNOWN, but it is still an array and
     the pipeline over it yields [] (#2996). */
  P->src_is_arr = (sr.elem == TY_POLY || sr.elem == TY_STRING || sr.elem == TY_FLOAT ||
                   (sr.untyped && nt_kind(nt, P->lazy_src) == NK_ArrayNode));
  if (!P->src_is_range && !P->src_is_intarr && !P->src_is_enum && !P->src_is_arr) return 0;
  if (P->src_is_range) {
    P->src_range_literal = lazy_range_literal(nt, P->lazy_src);
    if (P->src_range_literal) {
      P->excl = nt_range_excl(nt, P->lazy_src);
      P->right = nt_ref(nt, P->lazy_src, "right");
      P->endless = lazy_endpoint_is_infinite(c, P->right);
      P->left_n = nt_ref(nt, P->lazy_src, "left");
    }
    else {
      /* a range held in a variable or returned from a method: materialize it
         once and read the bounds from the runtime sp_Range value. */
      Buf sb = expr_buf(c, P->lazy_src);
      P->trange = ++g_tmp; emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_Range _t%d = %s;\n", P->trange, sb.p ? sb.p : "(sp_Range){0}"); free(sb.p);
    }
  }
  if (P->is_toa && P->src_is_range && P->endless) {
    /* an endless source terminates only through a bounding stage */
    int bounded = 0;
    for (int oi = 0; oi < P->nops; oi++)
      if (P->ops[oi].kind == OP_TAKE || P->ops[oi].kind == OP_TAKEWHILE) bounded = 1;
    if (!bounded) return 0;
  }
  return 1;
}

/* May the Array the chain reads be nil (`c ? [] : nil`), a NULL of its C type? */
static int lazy_src_may_nil(LazyPipeCtx *P) {
  const Repr r = repr_of(P->c, P->lazy_src);
  return r.kind != RK_BOXED && ty_is_array(r.as_ty) && r.may_nil;
}
/* Read the source ahead of the stages, as Ruby does: its expressions run
   before any count is read or checked. A literal range reads its start,
   then its end. An Enumerator source is made here; its walk starts at the
   loop head. */
static void lazy_pipe_read_intarr(LazyPipeCtx *P) {
  const int may_nil = lazy_src_may_nil(P);
  Buf sb = expr_buf(P->c, P->lazy_src);
  P->tsrc = ++g_tmp; emit_indent(g_pre, g_indent);
  emit_root_ptr(g_pre, "sp_IntArray", P->tsrc, sb.p ? sb.p : "0", "\n"); free(sb.p);
  if (may_nil) { emit_indent(g_pre, g_indent); buf_printf(g_pre, "if (SP_UNLIKELY(!_t%d)) sp_nil_recv_raise(\"lazy\");\n", P->tsrc); }
}
/* Can a source call's receiver be held in a temp the call then reads? Not a
   literal, whose emitters read its own nodes (`(1..3).each_slice(2)`). */
static int lazy_recv_bindable(const NodeTable *nt, int r) {
  NodeKind k = nt_kind(nt, r);
  return !nt_is_simple_literal_kind(k) && k != NK_RangeNode && k != NK_ArrayNode && k != NK_HashNode;
}
/* Can turning a range's lo into a C int raise (a nil or a non-Integer)? */
static int lazy_lo_may_fail(Compiler *c, int n) {
  Repr r = repr_of(c, n);
  return r.kind == RK_BOXED || r.kind == RK_OPT;
}
/* Does call n take arguments or a block argument? Those run, and the call
   checks them, where CRuby makes the Enumerator. */
static int lazy_call_has_args(const NodeTable *nt, int n) {
  int na = 0; (void)nt_call_args(nt, n, &na);
  return na > 0 || nt_ref(nt, n, "block") >= 0;
}
/* Run a range end that may be nil or boxed (`"abc".index(s)`) into a rooted
   temp, and bind its node there: it turns into an Integer at the loop head,
   after the counts ran (a nil start raises CRuby's TypeError on the walk; a
   nil end, endless in CRuby, raises it there too). Answers the slot. */
static int lazy_bind_range_end(Compiler *c, int n) {
  Buf rb = {0}, tb = {0}, ub = {0};
  emit_boxed(c, n, &rb);
  int t = ++g_tmp; emit_indent(g_pre, g_indent);
  emit_root_rbvalf(g_pre, t, "\n", "%s", rb.p ? rb.p : "sp_box_nil()"); free(rb.p);
  buf_printf(&tb, "_t%d", t);
  Repr r = repr_of(c, n);
  if (r.kind == RK_BOXED) buf_puts(&ub, tb.p);
  else emit_unbox_text(c, r.as_ty, tb.p, &ub);
  int slot = view_bind(n, "%s", ub.p); free(tb.p); free(ub.p);
  return slot;
}
static void lazy_pipe_emit_src_reads(LazyPipeCtx *P) {
  Compiler *c = P->c;
  if (P->src_is_range && P->src_range_literal && lazy_lo_may_fail(c, P->left_n))
    P->lo_bind = lazy_bind_range_end(c, P->left_n);
  else if (P->src_is_range && P->src_range_literal) {
    Buf lb = {0}; emit_int_expr(c, P->left_n, &lb);
    P->tlo = ++g_tmp; emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_int _t%d = %s;\n", P->tlo, lb.p ? lb.p : "0"); free(lb.p);
  }
  if (P->src_is_range && !P->endless && P->src_range_literal && lazy_lo_may_fail(c, P->right))
    P->hi_bind = lazy_bind_range_end(c, P->right);
  else if (P->src_is_range && !P->endless) {
    P->thi = ++g_tmp; emit_indent(g_pre, g_indent);
    if (P->src_range_literal) {
      Buf hb = {0}; emit_int_expr(c, P->right, &hb);
      buf_printf(g_pre, "sp_int _t%d = %s;\n", P->thi, hb.p ? hb.p : "0"); free(hb.p);
    }
    else buf_printf(g_pre, "sp_int _t%d = _t%d.last;\n", P->thi, P->trange);
  }
  int made_copy = nt_kind(P->nt, P->lazy_src) == NK_CallNode &&
                  (nt_int(P->nt, P->lazy_src, "made_to_a", 0) || sp_streq(nt_str(P->nt, P->lazy_src, "name"), "__enum_to_a"));
  int arr_value = P->src_is_arr && ty_is_array(repr_as_ty(c, P->lazy_src)) && !made_copy;
  if (arr_value || P->src_is_srange || P->src_is_frange || P->src_is_poly) {
    /* the boxed value: the walk reads its items at the loop head, after
       the counts ran (a count can change the source). A source read
       through a to_a the compiler made (a Hash, a Struct) is a copy of its
       items: its receiver runs here, and the to_a runs at the loop head. */
    Buf sb = {0};
    if (P->src_is_srange) { Buf rb = expr_buf(c, P->lazy_src);
      buf_printf(&sb, "sp_box_srange(%s)", rb.p ? rb.p : "(sp_StrRange){0}"); free(rb.p); }
    else emit_boxed(c, P->lazy_src, &sb);
    P->tesrc = ++g_tmp; emit_indent(g_pre, g_indent);
    emit_root_rbvalf(g_pre, P->tesrc, "\n", "%s", sb.p ? sb.p : "sp_box_nil()"); free(sb.p);
    if (arr_value && lazy_src_may_nil(P)) {
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "if (SP_UNLIKELY(_t%d.tag == SP_TAG_NIL)) sp_nil_recv_raise(\"lazy\");\n", P->tesrc);
    }
  }
  else if (P->src_is_intarr && !made_copy) lazy_pipe_read_intarr(P);
  else if (!P->src_is_range && !P->src_is_arr && !P->src_is_intarr) {
    /* an Enumerator a call with no arguments makes (`h.each_value`) can
       copy its receiver's items: its receiver runs here, and the call at
       the loop head. A source already run (a chain held in a local) is read
       as it is. */
    int sr = nt_kind(P->nt, P->lazy_src) == NK_CallNode ? nt_ref(P->nt, P->lazy_src, "receiver") : -1;
    /* a to_a the compiler put in front of a receiver (`nat.to_a.each_slice`)
       is read through by the call's emitter: it never runs on its own */
    if (sr >= 0 && view_value_slot(c, P->lazy_src) < 0 &&
        !(nt_kind(P->nt, sr) == NK_CallNode && nt_int(P->nt, sr, "made_to_a", 0)) &&
        !lazy_call_has_args(P->nt, P->lazy_src) &&
        (ty_is_hash(repr_as_ty(c, sr)) || ty_is_array(repr_as_ty(c, sr)))) made_copy = 1;
    else {
      Buf sb = expr_buf(c, P->lazy_src);
      P->tesrc = ++g_tmp; emit_indent(g_pre, g_indent);
      emit_root_ptr(g_pre, "sp_Enumerator", P->tesrc, sb.p ? sb.p : "0", "\n");
      free(sb.p);
    }
  }
  if (made_copy && nt_ref(P->nt, P->lazy_src, "receiver") >= 0 &&
      lazy_recv_bindable(P->nt, nt_ref(P->nt, P->lazy_src, "receiver"))) {
    /* the receiver runs here, and the to_a or the call reads its value at the loop head */
    int r = nt_ref(P->nt, P->lazy_src, "receiver");
    Buf rb = {0}, ub = {0}, tb = {0};
    emit_boxed(c, r, &rb);
    int t = ++g_tmp; emit_indent(g_pre, g_indent);
    emit_root_rbvalf(g_pre, t, "\n", "%s", rb.p ? rb.p : "sp_box_nil()"); free(rb.p);
    buf_printf(&tb, "_t%d", t);
    Repr rr = repr_of(c, r);
    if (rr.kind == RK_BOXED) buf_puts(&ub, tb.p);
    else emit_unbox_text(c, rr.as_ty, tb.p, &ub);
    P->src_bind = view_bind(r, "%s", ub.p);
    free(tb.p); free(ub.p);
  }
}

/* Emit prelude temporaries: result PolyArray, per-stage counters/sets/zip
   walks and the terminal count limit, each count checked for its sign. */
static void lazy_pipe_emit_stage_inits(LazyPipeCtx *P, int ie_cnt, int ie_sw, int ie_tsw,
                                       const CgSelfState *ie_cnt_self, const CgSelfState *ie_out, int *ie_mv) {
  Compiler *c = P->c;
  const NodeTable *nt = P->nt;
  /* prelude temps. The pipeline is poly-typed: lazy block params infer poly, so
     each stage carries a boxed value and collects into a PolyArray. */
  P->tres = ++g_tmp;
  if (!P->is_each) {
    emit_indent(g_pre, g_indent);
    emit_root_new(g_pre, "sp_PolyArray", P->tres, "\n");
  }
  /* Per-stage state for the blockless counter stages: evaluate the count once
     into a limit temp and start a zeroed counter, both before the loop. The
     stages read their arguments in the chain's order (ops runs from the
     terminal back), and a negative count raises before the next one is read. */
  for (int oi = P->nops - 1; oi >= 0; oi--) {
    LazyOp *op = &P->ops[oi];
    if (op->kind == OP_DROPWHILE) {
      /* 1 while still dropping; cleared at the first false predicate */
      op->cnt = ++g_tmp; emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "int _t%d = 1;\n", op->cnt);
    }
    else if (op->kind == OP_UNIQ) {
      op->cnt = ++g_tmp; emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_EqlSet _t%d = { NULL }; SP_GC_ROOT(_t%d.vals); SP_GC_ROOT(_t%d.tbl); sp_eqlset_init(&_t%d);\n",
                 op->cnt, op->cnt, op->cnt, op->cnt);
    }
    else if (op->kind == OP_ZIP) {
      /* each argument walked as it is read, from a run of its own (an
         endless one too): the walks are temps lim .. lim + 3 * n - 1, an
         Enumerator, its fiber and its cursor for each, cnt a bit per
         argument whose walk has ended */
      int zc; const int *zv = nt_call_args(nt, op->arg, &zc);
      op->lim = g_tmp + 1; g_tmp += 3 * zc;
      op->cnt = ++g_tmp;
      /* (each argument's value here, in the chain's order, in the temps after
         cnt; its walk, which copies an Array's items, starts once every count
         ran) */
      g_tmp += zc;
      for (int k = 0; k < zc; k++) {
        Buf ab = {0}; emit_boxed(c, zv[k], &ab);
        emit_indent(g_pre, g_indent);
        emit_root_rbvalf(g_pre, op->cnt + 1 + k, "\n", "%s", ab.p ? ab.p : "sp_box_nil()");
        free(ab.p);
        /* zip checks each argument as it takes it (`zip(5)` raises its
           TypeError before a later count's check) */
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "if (_t%d.tag != SP_TAG_OBJ || !_t%d.v.p) (void)sp_lazy_zip_src(_t%d);\n",
                   op->cnt + 1 + k, op->cnt + 1 + k, op->cnt + 1 + k);
      }
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "unsigned char _t%d[%d] = {0}; (void)_t%d;\n", op->cnt, zc > 0 ? zc : 1, op->cnt);
    }
    else if (op->kind == OP_WITHINDEX) {
      op->cnt = ++g_tmp; emit_indent(g_pre, g_indent);
      Buf ob = op->arg >= 0 ? lazy_offset_buf(c, op->arg) : (Buf){0};
      buf_printf(g_pre, "sp_int _t%d = %s;\n", op->cnt, ob.p ? ob.p : "0");
      free(ob.p);
    }
    else if (op->kind == OP_EACHSLICE || op->kind == OP_EACHCONS ||
             op->kind == OP_TAKE || op->kind == OP_DROP) {
      Buf ab = lazy_count_buf(c, op->arg);
      op->lim = ++g_tmp; emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_int _t%d = %s;\n", op->lim, ab.p ? ab.p : "0"); free(ab.p);
      op->cnt = ++g_tmp; emit_indent(g_pre, g_indent);
      if (op->kind == OP_EACHSLICE || op->kind == OP_EACHCONS)
        emit_root_new(g_pre, "sp_PolyArray", op->cnt, "\n");
      else {
        buf_printf(g_pre, "sp_int _t%d = 0;\n", op->cnt);
        lazy_count_sign_check(op->lim, op->kind == OP_TAKE ? "take" : "drop");
      }
    }
  }
  if (P->has_count) {
    P->tn = ++g_tmp; emit_indent(g_pre, g_indent);
    if (P->count_node >= 0) {
      if (ie_cnt) {
        g_cg.self = *ie_cnt_self;
        ie_frame_scope(c, ie_sw, 0, ie_mv);
        if (ie_tsw) ie_frame_scope(c, ie_tsw, 1, ie_mv);
      }
      Buf nb = lazy_count_buf(c, P->count_node);
      if (ie_cnt) {
        if (ie_tsw) ie_frame_scope(c, ie_tsw, 0, ie_mv);
        g_cg.self = *ie_out;
        ie_frame_scope(c, ie_sw, 1, ie_mv);
      }
      buf_printf(g_pre, "sp_int _t%d = %s;\n", P->tn, nb.p ? nb.p : "0"); free(nb.p);
    }
    else buf_printf(g_pre, "sp_int _t%d = 1;\n", P->tn);   /* bare first */
  }
  if (P->count_node >= 0) lazy_count_sign_check(P->tn, "take");
  /* the zip walks, over the arguments held in _t<cnt + 1 + k> */
  for (int oi = P->nops - 1; oi >= 0; oi--) {
    LazyOp *op = &P->ops[oi];
    if (op->kind != OP_ZIP) continue;
    int zc; (void)nt_call_args(nt, op->arg, &zc);
    for (int k = 0; k < zc; k++) {
      int te = op->lim + 3 * k, tf = te + 1, ti = te + 2;
      emit_indent(g_pre, g_indent);
      emit_root_ptrf(g_pre, "sp_Enumerator", te, "\n", "sp_lazy_zip_src(_t%d)", op->cnt + 1 + k);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "_t%d = sp_enum_prepare_run(_t%d); sp_Fiber *_t%d = sp_enum_run_fiber(_t%d); SP_GC_ROOT(_t%d); sp_int _t%d = 0;\n",
                 te, te, tf, te, tf, ti);
    }
  }
}

/* See codegen_internal.h. */
int is_lazy_run_region(Compiler *c, int id) {
  return nt_kind(c->nt, id) == NK_CallNode && an_program_sees_close(c) &&
         (an_lazy_terminal_fuses(c->nt, id) || an_lazy_each_fuses(c, id));
}
/* An early exit (`break`, `return`, `raise`, `throw`) from a block of the
   chain leaves an Enumerator source's run suspended: the loop stands in an
   ensure region that closes it. (A zipped run stays open there, in CRuby too.) */
static void lazy_pipe_region_open(LazyPipeCtx *P) {
  P->region.loop = g_cg.loop;
  if (g_exc_abort || g_cg.fn.ensure_depth >= MAX_ENSURE_DEPTH || !is_lazy_run_region(P->c, P->id)) return;
  P->region.eid = ++g_tmp;
  emit_walk_ensure_open(P->c, P->region.eid, g_pre, g_indent);
  /* (an ensure in a block ends its own jumps there, not in this region) */
  g_cg.loop.exc_base = g_cg.fn.exc_frame_depth; g_cg.loop.rescue_base = g_cg.fn.rescue_save_depth;
  g_cg.loop.ensure_base = g_cg.fn.ensure_depth;
}

/* Emit the source loop header, item binding into _t<P->tv>, and (for
   Enumerator sources) pair-projection state. Returns the initial pair expr. */
static const char *lazy_pipe_emit_loop_head(LazyPipeCtx *P) {
  Compiler *c = P->c;
  P->tloop = ++g_tmp; P->tv = ++g_tmp;
  Buf lo_b = {0};
  P->cbuf[0] = 0;
  if (P->has_count) snprintf(P->cbuf, sizeof P->cbuf, " && sp_PolyArray_length(_t%d) < _t%d", P->tres, P->tn);
  /* The last accepted item still passes through downstream stages and
     the tail flush. Only the next read depends on all take limits. */
  Buf source_limit = {0};
  buf_puts(&source_limit, P->cbuf);
  for (int oi = 0; oi < P->nops; oi++)
    if (P->ops[oi].kind == OP_TAKE)
      buf_printf(&source_limit, " && _t%d < _t%d", P->ops[oi].cnt, P->ops[oi].lim);
  const char *limit = source_limit.p ? source_limit.p : "";
  /* the bounds are C ints: a poly endpoint (a lazy block param) unboxes (#3583) */
  if (P->src_is_range && P->lo_bind >= 0) {
    Buf lb = {0};
    if (repr_of(c, P->left_n).kind == RK_BOXED) {
      buf_puts(&lb, "sp_lazy_range_first("); emit_boxed(c, P->left_n, &lb);
      buf_printf(&lb, ", %d, 1%s)", P->right >= 0 && repr_of(c, P->right).kind != RK_BOXED, limit);
    }
    else emit_int_expr(c, P->left_n, &lb);
    P->tlo = ++g_tmp; emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_int _t%d = %s;\n", P->tlo, lb.p ? lb.p : "0"); free(lb.p);
  }
  if (P->src_is_range && P->hi_bind >= 0) {
    Buf hb = {0}; emit_int_expr(c, P->right, &hb);
    P->thi = ++g_tmp; emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_int _t%d = %s;\n", P->thi, hb.p ? hb.p : "0"); free(hb.p);
  }
  /* (view_unbind drops every binding from its slot up: the lower one) */
  if (P->lo_bind >= 0 || P->hi_bind >= 0)
    view_unbind(P->lo_bind >= 0 ? P->lo_bind : P->hi_bind);
  P->lo_bind = P->hi_bind = -1;
  if (P->src_is_range) {
    if (P->src_range_literal) buf_printf(&lo_b, "_t%d", P->tlo);
    else buf_printf(&lo_b, "_t%d.first", P->trange);
  }

  if (P->src_is_range) {
    emit_indent(g_pre, g_indent);
    /* (where nothing is read, as by first(0), a beginless Range is no error) */
    if (P->trange >= 0) {
      buf_printf(g_pre, "if (_t%d.nobeg%s) sp_raise_cls(\"TypeError\", \"can't iterate from NilClass\");\n", P->trange, limit);
      emit_indent(g_pre, g_indent);
    }
    if (P->endless)
      buf_printf(g_pre, "for (sp_int _t%d = %s; 1%s; _t%d++) {\n", P->tloop, lo_b.p ? lo_b.p : "0", limit, P->tloop);
    else if (P->src_range_literal)
      buf_printf(g_pre, "for (sp_int _t%d = %s; _t%d %s _t%d%s; _t%d++) {\n",
                 P->tloop, lo_b.p ? lo_b.p : "0", P->tloop, P->excl ? "<" : "<=", P->thi, limit, P->tloop);
    else
      /* (the limit first: with no member to read, an end at the least Integer is not stepped below) */
      buf_printf(g_pre, "for (sp_int _t%d = %s; 1%s && _t%d <= _t%d - _t%d.excl; _t%d++) {\n",
                 P->tloop, lo_b.p ? lo_b.p : "0", limit, P->tloop, P->thi, P->trange, P->tloop);
    /* a loop that may not end takes the polls `loop` takes */
    if (P->endless) {
      int chunk = lazy_pipe_chunks(P);
      if (chunk) { emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "if ((_t%d & %d) == 0) {\n", P->tloop, SP_SIG_CHUNK - 1); }
      emit_loop_polls(c, -1, g_pre, g_indent + 1 + chunk, 1, g_loop_poll.poll_nest + 1, 0);
      if (chunk) { emit_indent(g_pre, g_indent + 1); buf_puts(g_pre, "}\n"); }
    }
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "sp_RbVal _t%d = sp_box_int(_t%d);", P->tv, P->tloop);
    for (int oi = 0; oi < P->nops; oi++) {
      int kind = P->ops[oi].kind;
      if (kind == OP_MAP || kind == OP_FILTERMAP || kind == OP_WITHINDEX || kind == OP_EACHCONS) {
        buf_printf(g_pre, " SP_GC_ROOT_RBVAL(_t%d);", P->tv);
        break;
      }
    }
    buf_puts(g_pre, "\n");
  }
  else if (P->src_is_intarr) {
    if (P->tsrc < 0) lazy_pipe_read_intarr(P);
    /* a nil element of a nil-carrying Integer array streams as nil, read
       with its nil bit (oget) */
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < sp_IntArray_length(_t%d)%s; _t%d++) {\n",
               P->tloop, P->tloop, P->tsrc, limit, P->tloop);
    emit_indent(g_pre, g_indent + 1);
    emit_root_rbvalf(g_pre, P->tv, "\n", "sp_box_oint(sp_IntArray_oget(_t%d, _t%d))", P->tsrc, P->tloop);
  }
  else if (P->src_is_arr) {
    /* snapshot the source's elements boxed (shared element walker) */
    P->tsrc = ++g_tmp; emit_indent(g_pre, g_indent);
    if (P->tesrc >= 0)
      emit_root_ptrf(g_pre, "sp_PolyArray", P->tsrc, "\n", "sp_enum_items_from(_t%d)", P->tesrc);
    else {
      Buf sb = {0};
      emit_boxed(c, P->lazy_src, &sb);
      emit_root_ptrf(g_pre, "sp_PolyArray", P->tsrc, "\n", "sp_enum_items_from(%s)", sb.p ? sb.p : "0"); free(sb.p);
    }
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < _t%d->len%s; _t%d++) {\n",
               P->tloop, P->tloop, P->tsrc, limit, P->tloop);
    emit_indent(g_pre, g_indent + 1);
    emit_root_rbvalf(g_pre, P->tv, "\n", "_t%d->data[_t%d]", P->tsrc, P->tloop);
  }
  else {
    /* Enumerator source: drive a fresh run one value at a time -- a generator
       via its fiber, a materialized enumerator via a local cursor -- so an
       infinite generator streams through first(n) without materializing. */
    int te = P->tesrc, tf = ++g_tmp, tidx = ++g_tmp;
    if (P->src_is_srange || P->src_is_frange || P->src_is_poly) {
      te = ++g_tmp; emit_indent(g_pre, g_indent);
      emit_root_ptrf(g_pre, "sp_Enumerator", te, "\n", "sp_poly_lazy_src(_t%d)", P->tesrc);
    }
    else if (te < 0) {
      Buf sb = expr_buf(c, P->lazy_src);
      te = ++g_tmp; emit_indent(g_pre, g_indent);
      emit_root_ptr(g_pre, "sp_Enumerator", te, sb.p ? sb.p : "0", "\n");
      free(sb.p);
    }
    P->tenum = te; P->tenum_fib = tf;
    /* the walk starts here, where an Enumerator over a
       String handle lays its items out from the String; the walk reads a
       copy holding them, which a walk nested in it leaves as it is
       (sp_enum_walk) */
    int live_walk = str_enum_h_made(c);
    int tbw = live_walk ? ++g_tmp : 0;
    if (live_walk) {
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "_t%d = sp_enum_walk(_t%d); sp_bool _t%d = _t%d ? _t%d->str_bytewise : 0;\n", te, te, tbw, te, te);
    }
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "_t%d = sp_enum_prepare_run(_t%d); sp_Fiber *_t%d = sp_enum_run_fiber(_t%d); SP_GC_ROOT(_t%d);\n",
               te, te, tf, te, tf);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_int _t%d = 0;\n", tidx);
    lazy_pipe_region_open(P);
    emit_indent(g_pre, g_indent);
    if (*limit) buf_printf(g_pre, "for (; 1%s;) {\n", limit);
    else buf_puts(g_pre, "for (;;) {\n");
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "sp_RbVal _t%d;\n", P->tv);
    emit_indent(g_pre, g_indent + 1);
    /* A bytewise walk reads the String's byte at its cursor. */
    if (live_walk) {
      buf_printf(g_pre, "if (SP_UNLIKELY(_t%d)) { if (!sp_enum_str_byte_at(_t%d, _t%d, &_t%d)) break; _t%d++; }\n",
                 tbw, te, tidx, P->tv, tidx);
      emit_indent(g_pre, g_indent + 1);
      buf_puts(g_pre, "else ");
    }
    buf_printf(g_pre, "if (sp_enum_run_pull(_t%d, &_t%d, &_t%d, sp_box_nil(), &_t%d) != SP_ENUM_RUN_YIELD) break;\n",
               te, tf, tidx, P->tv);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "SP_GC_ROOT_RBVAL(_t%d);\n", P->tv);
  }
  if (P->src_bind >= 0) view_unbind(P->src_bind);
  free(source_limit.p);
  free(lo_b.p);

  snprintf(P->vbuf, sizeof P->vbuf, "_t%d", P->tv);
  if (!P->tenum) return "0";
  snprintf(P->source_pair, sizeof P->source_pair, "_t%d", ++g_tmp);
  /* Predicates and the terminal use the same projected Array. Keep
     spread separately so a later bind observes any changes to it. A
     zero-value yield projects to nil and binds as one argument here, but
     for the block of an any? and its like (desugar_boxed_lazy_search),
     which binds none. */
  const LazyOp *first = P->nops ? &P->ops[P->nops - 1] : NULL;
  int none = first && first->block >= 0 && nt_int(P->nt, first->block, "lazy_quant", 0);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "int %s = !sp_yielded_packed(_t%d->yields_pair, %s) ? 0 : "
                    "sp_poly_is_empty_step(%s) ? %s : SP_PAIR_EACH;\n",
             P->source_pair, P->tenum, P->vbuf, P->vbuf, none ? "SP_PAIR_PACKED" : "0");
  emit_indent(g_pre, g_indent + 1);
  if (none) buf_printf(g_pre, "if (%s != SP_PAIR_PACKED) ", P->source_pair);
  buf_printf(g_pre, "%s = sp_enum_step_item(_t%d->yields_pair, %s);\n", P->vbuf, P->tenum, P->vbuf);
  return P->source_pair;
}

/* Emit a block stage's leading statements (with next-carrier wrapper if the
   block uses `next`). Returns the carrier temp id (0 if none). */
static int lazy_pipe_run_stage_lead(Compiler *c, int blk, int indent, int *out_bn, const int **out_bb) {
  const NodeTable *nt = c->nt;
  int bbody = nt_ref(nt, blk, "body");
  int bn = 0;
  const int *bb = bbody >= 0 ? nt_arr(nt, bbody, "body", &bn) : NULL;
  int carrier = bn >= 1 && vp_first_jump(nt, blk, VJ_NEXT) >= 0 ? ++g_tmp : 0;
  if (carrier) emit_lazy_next_carrier(c, bbody, carrier, indent);
  else emit_iter_step_lead(c, bbody, bn - 1, g_pre, indent);
  *out_bn = bn;
  *out_bb = bb;
  return carrier;
}

/* Emit one fused pipeline stage inside the source loop. Updates *pair when a
   stage replaces the running item with a single value or with_index pair. */
static void lazy_pipe_emit_stage_body(LazyPipeCtx *P, const LazyOp *op, const char **pair) {
  Compiler *c = P->c;
  const NodeTable *nt = P->nt;
  /* Blockless counter/transform stages have no block to bind. */
  if (op->kind == OP_TAKE) {
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "_t%d++;\n", op->cnt);
    return;
  }
  if (op->kind == OP_DROP) {
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (_t%d < _t%d) { _t%d++; continue; }\n", op->cnt, op->lim, op->cnt);
    return;
  }
  if (op->kind == OP_EACHSLICE) {
    /* group the stream into boxed n-element chunks; only ever the
       terminal-adjacent stage (oi == 0), so it owns the result push */
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "sp_PolyArray_push(_t%d, %s);\n", op->cnt, P->vbuf);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (sp_PolyArray_length(_t%d) >= _t%d) {\n", op->cnt, op->lim);
    emit_indent(g_pre, g_indent + 2);
    buf_printf(g_pre, "sp_PolyArray_push(_t%d, sp_box_poly_array(_t%d));\n", P->tres, op->cnt);
    emit_indent(g_pre, g_indent + 2);
    buf_printf(g_pre, "_t%d = sp_PolyArray_new();\n", op->cnt);
    emit_indent(g_pre, g_indent + 1); buf_puts(g_pre, "}\n");
    emit_indent(g_pre, g_indent + 1);
    buf_puts(g_pre, "continue;\n");
    return;
  }
  if (op->kind == OP_COMPACT) {
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (sp_poly_nil_p(%s)) continue;\n", P->vbuf);
    return;
  }
  if (op->kind == OP_UNIQ && op->block < 0) {
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (!sp_eqlset_insert(&_t%d, %s)) continue;\n", op->cnt, P->vbuf);
    return;
  }
  if (op->kind == OP_ZIP) {
    int zc; nt_call_args(nt, op->arg, &zc);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "{ sp_PolyArray *_w = sp_PolyArray_new(); SP_GC_ROOT(_w); sp_PolyArray_push(_w, %s);\n", P->vbuf);
    for (int k = 0; k < zc; k++) {
      int te = op->lim + 3 * k, tf = te + 1, ti = te + 2;
      emit_indent(g_pre, g_indent + 2);
      buf_puts(g_pre, "{ sp_RbVal _z = sp_box_nil(); SP_GC_ROOT_RBVAL(_z);\n");
      emit_indent(g_pre, g_indent + 3);
      buf_printf(g_pre, "if (!_t%d[%d]) { if (sp_enum_run_pull(_t%d, &_t%d, &_t%d, sp_box_nil(), &_z) != SP_ENUM_RUN_YIELD) { _t%d[%d] = 1; _z = sp_box_nil(); } "
                        "else _z = sp_enum_step_item(_t%d->yields_pair, _z); }\n",
                 op->cnt, k, te, tf, ti, op->cnt, k, te);
      emit_indent(g_pre, g_indent + 3);
      buf_puts(g_pre, "sp_PolyArray_push(_w, _z); }\n");
    }
    emit_indent(g_pre, g_indent + 2);
    buf_printf(g_pre, "%s = sp_box_poly_array(_w); }\n", P->vbuf);
    *pair = "0";
    return;
  }
  if (op->kind == OP_WITHINDEX) {
    emit_indent(g_pre, g_indent + 1);
    buf_puts(g_pre, "{ sp_PolyArray *_w = sp_PolyArray_new(); SP_GC_ROOT(_w);\n");
    emit_indent(g_pre, g_indent + 2);
    buf_printf(g_pre, "sp_PolyArray_push(_w, %s); sp_PolyArray_push(_w, sp_box_int(_t%d++));\n", P->vbuf, op->cnt);
    emit_indent(g_pre, g_indent + 2);
    buf_printf(g_pre, "%s = sp_box_poly_array(_w); }\n", P->vbuf);
    *pair = "SP_PAIR_EACH";
    return;
  }
  if (op->kind == OP_EACHCONS) {
    /* sliding n-window of the stream: keep the last n elements rolling;
       an incomplete window skips this element, a full one becomes the
       running value (a boxed COPY -- the window keeps rolling) for the
       later stages / the terminal push. */
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "sp_PolyArray_push(_t%d, %s);\n", op->cnt, P->vbuf);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (sp_PolyArray_length(_t%d) > _t%d) sp_PolyArray_shift(_t%d);\n", op->cnt, op->lim, op->cnt);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (sp_PolyArray_length(_t%d) < _t%d) continue;\n", op->cnt, op->lim);
    emit_indent(g_pre, g_indent + 1);
    buf_puts(g_pre, "{ sp_PolyArray *_w = sp_PolyArray_new(); SP_GC_ROOT(_w);\n");
    emit_indent(g_pre, g_indent + 2);
    buf_printf(g_pre, "for (sp_int _k = 0; _k < _t%d; _k++) sp_PolyArray_push(_w, sp_PolyArray_get(_t%d, _k));\n",
               op->lim, op->cnt);
    emit_indent(g_pre, g_indent + 2);
    buf_printf(g_pre, "%s = sp_box_poly_array(_w); }\n", P->vbuf);
    *pair = "0";
    return;
  }

  int blk = op->block;
  g_cg.loop.ljump_block = blk;
  if (op->kind == OP_DROPWHILE) {
    /* Bind and run the predicate until it first accepts an item. */
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (_t%d) {\n", op->cnt);
    emit_lazy_item_binds(c, blk, P->vbuf, *pair, g_indent + 2);
    int dwn = 0; const int *dwv = NULL;
    int dwc = lazy_pipe_run_stage_lead(c, blk, g_indent + 2, &dwn, &dwv);
    if (dwn >= 1) {
      Buf cb = {0};
      lazy_stage_cond(c, dwv[dwn - 1], dwc, g_indent + 2, &cb);
      emit_indent(g_pre, g_indent + 2);
      buf_printf(g_pre, "if (%s) continue;\n", cb.p ? cb.p : "0");
      free(cb.p);
    }
    emit_indent(g_pre, g_indent + 2);
    buf_printf(g_pre, "_t%d = 0;\n", op->cnt);
    emit_indent(g_pre, g_indent + 1); buf_puts(g_pre, "}\n");
    return;
  }

  /* (a filter's and a uniq's block takes the values of a step as the one Array) */
  emit_lazy_item_binds(c, blk, P->vbuf, op->kind == OP_FILTER || op->kind == OP_UNIQ ? "0" : *pair, g_indent + 1);
  int bn = 0; const int *bb = NULL;
  int carrier = lazy_pipe_run_stage_lead(c, blk, g_indent + 1, &bn, &bb);
  if (bn < 1) return;

  if (op->kind == OP_UNIQ) {
    /* the block's answer is the key; the element passes on as it was */
    Buf eb = {0};
    lazy_stage_value(c, bb[bn - 1], carrier, g_indent + 1, &eb);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (!sp_eqlset_insert(&_t%d, %s)) continue;\n", op->cnt, eb.p ? eb.p : "sp_box_nil()");
    free(eb.p);
  }
  else if (op->kind == OP_MAP || op->kind == OP_FILTERMAP) {
    Buf eb = {0};
    lazy_stage_value(c, bb[bn - 1], carrier, g_indent + 1, &eb);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "%s = %s;\n", P->vbuf, eb.p ? eb.p : "sp_box_nil()");
    free(eb.p);
    *pair = "0";
    if (op->kind == OP_FILTERMAP) {
      /* map, then drop a falsy result */
      emit_indent(g_pre, g_indent + 1);
      buf_printf(g_pre, "if (!sp_poly_truthy(%s)) continue;\n", P->vbuf);
    }
  }
  else if (op->kind == OP_FLATMAP) {
    /* splice an array result element-wise into the result (a non-array
       result pushes as itself), honoring the terminal count, then skip the
       shared tail push. Only ever the last-applied stage (oi == 0). */
    Buf eb = {0};
    lazy_stage_value(c, bb[bn - 1], carrier, g_indent + 1, &eb);
    int tfm = ++g_tmp, tfj = ++g_tmp;
    emit_indent(g_pre, g_indent + 1);
    emit_root_rbval(g_pre, tfm, eb.p, "\n"); free(eb.p);
    /* a program object answering #to_ary splices as that Array, and one
       whose to_ary gives a non-Array is CRuby's TypeError (the eager
       flat_map's rule) */
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "_t%d = sp_poly_ary_operand(_t%d);\n", tfm, tfm);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (_t%d.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_t%d.cls_id)) {\n", tfm, tfm);
    emit_indent(g_pre, g_indent + 2);
    buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < sp_poly_length(_t%d)%s; _t%d++)\n", tfj, tfj, tfm, P->cbuf, tfj);
    if (P->is_each) {
      char item[64]; snprintf(item, sizeof item, "sp_poly_arr_get(_t%d, _t%d)", tfm, tfj);
      emit_lazy_each_step(c, P->each_blk, item, "0", g_indent + 3);
    }
    else {
      emit_indent(g_pre, g_indent + 3);
      buf_printf(g_pre, "sp_PolyArray_push(_t%d, sp_poly_arr_get(_t%d, _t%d));\n", P->tres, tfm, tfj);
    }
    emit_indent(g_pre, g_indent + 1);
    buf_puts(g_pre, "}\n");
    emit_indent(g_pre, g_indent + 1);
    buf_puts(g_pre, "else ");
    if (P->is_each) {
      char item[24]; snprintf(item, sizeof item, "_t%d", tfm);
      buf_puts(g_pre, "\n");
      emit_lazy_each_step(c, P->each_blk, item, "0", g_indent + 2);
    }
    else buf_printf(g_pre, "sp_PolyArray_push(_t%d, _t%d);\n", P->tres, tfm);
    emit_indent(g_pre, g_indent + 1);
    buf_puts(g_pre, "continue;\n");
  }
  else {
    Buf cb = {0};
    lazy_stage_cond(c, bb[bn - 1], carrier, g_indent + 1, &cb);
    emit_indent(g_pre, g_indent + 1);
    if (op->kind == OP_TAKEWHILE)
      buf_printf(g_pre, "if (!(%s)) break;\n", cb.p ? cb.p : "0");
    else if (op->negate)
      buf_printf(g_pre, "if (%s) continue;\n", cb.p ? cb.p : "0");
    else
      buf_printf(g_pre, "if (!(%s)) continue;\n", cb.p ? cb.p : "0");
    free(cb.p);
  }
}

/* Emit the terminal step, close the loop and any Enumerator/zip runs, flush
   any trailing each_slice chunk, and write the result expression into b. */
static void lazy_pipe_emit_epilogue(const LazyPipeCtx *P, Buf *b) {
  /* (each's block takes the item as the Lazy hands it, a with_index pair
     packed in one value; each_with_index's yields the pair as two values,
     a lone |x| taking the item) */
  if (P->is_each)
    emit_lazy_each_step(P->c, P->each_blk, P->vbuf, sp_streq(P->tname, "each_with_index") ? "SP_PAIR_EACH" : "0", g_indent + 1);
  else {
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "sp_PolyArray_push(_t%d, %s);\n", P->tres, P->vbuf);
  }
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
  EnsureCtx completed;
  if (P->region.eid) completed = emit_walk_ensure_cleanup(P->region.eid, g_pre, g_indent);
  if (P->tenum) {
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_enum_run_close(_t%d, _t%d);\n", P->tenum, P->tenum_fib);
  }
  if (P->region.eid) {
    emit_walk_ensure_finish(P->c, &completed, g_pre, g_indent);
    g_cg.loop = P->region.loop;
  }
  for (int oi = 0; oi < P->nops; oi++) {
    if (P->ops[oi].kind != OP_ZIP) continue;
    int zc; nt_call_args(P->nt, P->ops[oi].arg, &zc);
    for (int k = 0; k < zc; k++) {
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_enum_run_close(_t%d, _t%d);\n", P->ops[oi].lim + 3 * k, P->ops[oi].lim + 3 * k + 1);
    }
  }
  for (int oi = 0; oi < P->nops; oi++) {
    if (P->ops[oi].kind != OP_EACHSLICE) continue;
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "if (sp_PolyArray_length(_t%d) > 0%s) sp_PolyArray_push(_t%d, sp_box_poly_array(_t%d));\n",
               P->ops[oi].cnt, P->cbuf, P->tres, P->ops[oi].cnt);
  }
  /* each answers nil */
  if (P->is_each) buf_puts(b, "sp_box_nil()");
  /* bare `first` yields the element itself, nil when the chain ran dry */
  else if (P->is_first && P->count_node < 0)
    buf_printf(b, "(sp_PolyArray_length(_t%d) ? sp_PolyArray_get(_t%d, 0) : sp_box_nil())", P->tres, P->tres);
  /* (a chain over a boxed receiver, `(x..).lazy` with x a block's parameter, is typed boxed) */
  else if (repr_of(P->c, P->id).kind == RK_BOXED) buf_printf(b, "sp_box_poly_array(_t%d)", P->tres);
  else buf_printf(b, "_t%d", P->tres);
}

static int emit_lazy_pipeline_expr_1(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  /* `first(n)` / `to_a` / `force` force the lazy chain; `take(n)` stays lazy in
     CRuby (returns another Lazy) so it is not a forcing terminal here. */
  /* ...and `each { }` runs its block on each item the stages pass */
  int is_each = an_lazy_each_fuses(c, id);
  if (!an_lazy_terminal_fuses(nt, id) && !is_each) return 0;

  LazyPipeCtx P = {
    .c = c, .nt = nt, .id = id,
    .is_each = is_each,
    .each_blk = is_each ? nt_ref(nt, id, "block") : -1,
    .tname = nt_str(nt, id, "name"),
    .count_node = -1, .lazy_src = -1,
    .right = -1, .left_n = -1, .trange = -1,
    .tn = -1, .tlo = -1, .lo_bind = -1, .thi = -1, .hi_bind = -1, .tsrc = -1, .tesrc = -1, .src_bind = -1,
  };
  P.is_first = is_lazy_first(P.tname);
  P.is_toa = is_lazy_force(P.tname);
  P.has_count = P.is_first;

  int recv0 = nt_ref(nt, id, "receiver");
  /* the chain may be held in a variable (`p = src.lazy.select{}; p.first(n)`);
     resolve the alias to its lazy chain and fuse it inline (#2932) */
  int recv = lazy_resolve_chain(c, recv0);
  /* a chain held in a local built outside the instance_eval block this
     terminal is in reads the self it was built under; the count reads the
     self where the terminal is written (ie_self_outside) */
  CgSelfState ie_in = g_cg.self, ie_out = {0}, ie_tout = {0};
  int ie_sw = recv != recv0 ? ie_self_outside(c, recv, &ie_out) : 0, ie_mv = 0;
  int ie_tsw = ie_sw ? ie_self_outside(c, id, &ie_tout) : 0;
  int ie_cnt = ie_sw && ie_tsw != ie_sw;
  CgSelfState ie_cnt_self = ie_tsw ? ie_tout : ie_in;
  if (ie_sw) { g_cg.self = ie_out; ie_frame_scope(c, ie_sw, 1, &ie_mv); }

  /* bare `first` is first(1) unwrapped to the single element (#2994) */
  if (P.is_first) {
    int ar = nt_ref(nt, id, "arguments");
    int ac = 0; const int *av = ar >= 0 ? nt_arr(nt, ar, "arguments", &ac) : NULL;
    if (ac == 1) P.count_node = av[0];
  }

  if (!lazy_pipe_collect_ops(&P, recv)) return 0;
  lazy_pipe_bind_hoisted_src(&P);
  if (!lazy_pipe_classify_src(&P)) return 0;
  lazy_pipe_emit_src_reads(&P);
  lazy_pipe_emit_stage_inits(&P, ie_cnt, ie_sw, ie_tsw, &ie_cnt_self, &ie_out, &ie_mv);

  const char *pair = lazy_pipe_emit_loop_head(&P);
  /* A stage's block runs when the chain is forced, after the call that
     took it returned: its `break` is CRuby's LocalJumpError wherever the
     chain is, not a C break out of the pipeline's loop. */
  int sv_ljump = g_cg.loop.ljump_block;
  /* ops are collected terminal-first; apply them source-first. */
  for (int oi = P.nops - 1; oi >= 0; oi--)
    lazy_pipe_emit_stage_body(&P, &P.ops[oi], &pair);
  g_cg.loop.ljump_block = sv_ljump;

  lazy_pipe_emit_epilogue(&P, b);
  return 1;
}
