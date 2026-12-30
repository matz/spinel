/* analyze_empty.c -- empty Array/Hash literal narrowing and key-class
   widening passes, split out of analyze.c. */
#include <dirent.h>
#include "cext_bridge.h"
#include "method_table_check.h"
#include <assert.h>
#include <stdint.h>
#include <limits.h>
#include <ctype.h>
#include "analyze_nullable.h"
#include "analyze_body_desugar.h"
#include "analyze_method_obj.h"
#include "analyze_empty.h"
#include "sp_strtab.h"
#include "implicit_calls.h"
#include "builtin_ops.h"
#include "repr.h"
#include "order_plan.h"
#include "decide.h"
#include "call_plan.h"
#include "timing.h"
#include "value_origin.h"
#include "value_pos.h"
#include "builtin_names.h"
#include "holder.h"
#include "codegen.h"

/* An empty `[]` infers TY_UNKNOWN so `x = []; x << 1` can back-fill from the
   writes. A literal consumed on the spot has no writes to wait for, so it takes
   its kind from the use: a receiver or interpolation is a poly array; an
   argument to a typed-array method is that array's kind when the method
   combines arrays (`+`, `concat`, `==`, ...) and a poly array otherwise.
   Runs after the fixpoint, where receiver kinds are settled. */
static int empty_arr_same_kind_method(const char *nm) {
  static const char *const ok[] = {
    "+", "-", "&", "|", "==", "!=", "<=>", "eql?", "concat", "replace",
    "union", "intersection", "difference", "intersect?", "equal?", NULL };
  return str_in(nm, ok);
}
/* The node of an empty `[]`, or of a bare `Array.new`, which carries no
   element type either and is as much an operand as the literal, or -1. An
   operand in parentheses is the node inside them: that is what the marking
   (empty_arr_recv, arr_want) and the inference of it read. */
static int empty_array_operand(Compiler *c, int id) {
  if (id < 0 || id >= c->node_cap || !node_is_empty_container(c, id) || an_empty_container_kind(c, id) != 1)
    return -1;
  return nt_paren_single(c->nt, id);
}
void mark_empty_array_operands(Compiler *c) {
  if (!c->empty_arr_recv || !c->arr_want) return;
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_EmbeddedStatementsNode, es) {
    int st = nt_ref(nt, es, "statements");
    int bn = 0; const int *bb = st >= 0 ? nt_arr(nt, st, "body", &bn) : NULL;
    int eo = bn == 1 ? empty_array_operand(c, bb[0]) : -1;
    if (eo >= 0) comp_set_empty_arr_recv(c, eo, 1);
  }
  /* `a, b = []` answers its right-hand side, which no write can back-fill */
  NT_FOREACH_KIND(nt, NK_MultiWriteNode, mw) {
    int v = nt_ref(nt, mw, "value");
    int eo = empty_array_operand(c, v);
    if (eo >= 0) comp_set_empty_arr_recv(c, eo, 1);
  }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    int recv = nt_ref(nt, id, "receiver");
    if (recv < 0 || recv >= c->node_cap) continue;
    /* `Array.try_convert([])` / `Hash.try_convert({})` answer the argument, which no use types */
    if (nm && sp_streq(nm, "try_convert") && nt_kind(nt, recv) == NK_ConstantReadNode) {
      int tn; const int *tv = nt_call_args(nt, id, &tn);
      int k = tn == 1 ? an_bare_empty_container(c, tv[0]) ? an_empty_container_kind(c, tv[0]) : 0 : 0;
      int cls = const_recv_core_class(c, recv);
      if (k == 1 && cls == CORE_ARRAY) comp_set_empty_arr_recv(c, nt_paren_single(nt, tv[0]), 1);
      if (k == 2 && cls == CORE_HASH) comp_set_empty_hash_arg(c, nt_paren_single(nt, tv[0]), 1);
    }
    int an; const int *av = nt_call_args(nt, id, &an);
    int recv_n = empty_array_operand(c, recv);
    int recv_empty = recv_n >= 0;
    /* an inject / each_with_object seed is written through the block param
       and back-fills like a local: leave it */
    int seed = nt_ref(nt, id, "block") >= 0 && nm &&
               (sp_streq(nm, "each_with_object") || is_reduce_alias(nm));
    /* `f.call([])` on a Proc: the parameter takes its type from the argument,
       and an empty literal has none of its own, so the parameter defaulted to
       int and the literal was still built as a container -- an sp_IntArray *
       into an sp_int slot, which did not compile (#4295). A plain method's
       parameter already reads it as a container; give the proc parameter the
       same poly layout. `.()` and `f[x]` parse to the same names. */
    /* (a boxed receiver that may be a Proc too: `s = ->(acc) { acc.concat(["x"]) }; s = "s" if c; s.call([])`) */
    if (an > 0 && nm && !recv_empty &&
        is_call_or_yield(nm) &&
        (infer_type(c, recv) == TY_PROC ||
         (recv >= 0 && infer_type(c, recv) == TY_POLY && cls_fact_may_hold_builtin(c, recv, CORE_PROC)))) {
      for (int k = 0; k < an; k++) {
        int ek = empty_array_operand(c, av[k]);
        if (ek >= 0 && c->arr_want[ek] == TY_UNKNOWN)
          comp_set_arr_want(c, ek, TY_POLY_ARRAY);
        /* the same for `{}`: the proc-call argument emitter asks the node's
           type to decide whether the value is storable, and an untyped empty
           literal made it declare an sp_int temp and box nil, while the
           literal itself still built a hash */
        else if (c->hash_want && av[k] < c->node_cap && c->hash_want[av[k]] == TY_UNKNOWN) {
          NodeKind hk = nt_kind(nt, av[k]);
          int hen = 0;
          if (nt_is_hash_kind(hk)) {
            nt_arr(nt, av[k], "elements", &hen);
            if (hen == 0) comp_set_hash_want(c, av[k], TY_STR_POLY_HASH);
          }
        }
      }
    }
    if (an > 0 && nm && !recv_empty) {
      TyKind rt = infer_type(c, recv);
      /* an Array or Hash subclass instance's builtin call that reads its
         arguments as Arrays reads them as its Array's or Hash's own would
         (#7449); one storing an argument as an element (fill) is left */
      { TyKind ak; if (comp_arysub_call(c, id, rt, &ak) && (ty_is_array(ak) || ty_is_hash(ak)) &&
                       comp_arysub_args_viewed(c, id, ak, nm)) rt = ak; }
      if ((ty_is_array(rt) && !seed) || ty_is_hash(rt)) {
        TyKind want = (ty_is_array(rt) && rt != TY_POLY_ARRAY && empty_arr_same_kind_method(nm))
                      ? rt : TY_POLY_ARRAY;
        for (int k = 0; k < an; k++) {
          int ek = empty_array_operand(c, av[k]);
          if (ek >= 0 && c->arr_want[ek] == TY_UNKNOWN) comp_set_arr_want(c, ek, want);
        }
      }
      /* a comparison of a value that is no container (`1.0 < []`), or a number's arithmetic, only reads the operand */
      else if (an == 1 && !ty_is_unknown_or_void(rt) && rt != TY_POLY && !ty_is_object(rt) &&
               (is_cmp_op(nm) || is_eq_op(nm) || sp_streq(nm, "<=>") || (ty_is_numeric(rt) && is_arith_op(nm)))) {
        int ek = empty_array_operand(c, av[0]);
        if (ek >= 0 && c->arr_want[ek] == TY_UNKNOWN) comp_set_arr_want(c, ek, TY_POLY_ARRAY);
        else if (an_bare_empty_container(c, av[0]) && an_empty_container_kind(c, av[0]) == 2)
          comp_set_empty_hash_arg(c, nt_paren_single(nt, av[0]), 1);
      }
    }
    if (!recv_empty) continue;
    /* `[] + a` takes a's kind ... */
    if (an == 1 && nm && empty_arr_same_kind_method(nm) && c->arr_want[recv_n] == TY_UNKNOWN) {
      TyKind at = infer_type(c, av[0]);
      if (ty_is_array(at) && at != TY_POLY_ARRAY) { comp_set_arr_want(c, recv_n, at); continue; }
    }
    /* When both operands are bare `[]`, the receiver becomes a poly array but
       the argument has no independently inferred kind. Give that argument the
       same poly layout before codegen; otherwise `[] == []` / `[] | []` pass
       the default sp_IntArray* into a path expecting sp_PolyArray*. Seeds keep
       their existing back-fill behavior through the block parameter. */
    if (!seed) {
      for (int k = 0; k < an; k++) {
        int ek = empty_array_operand(c, av[k]);
        if (ek >= 0 && c->arr_want[ek] == TY_UNKNOWN) comp_set_arr_want(c, ek, TY_POLY_ARRAY);
      }
    }
    /* ... any other bare `[]` receiver is an empty poly array */
    comp_set_empty_arr_recv(c, recv_n, 1);
    /* The marking gives the receiver an element type, but a block parameter is
       interned only where something reads it. With neither -- `[].map { |x| 1 }`
       -- no slot exists at all, while the element loop binds `lv_x` anyway and
       named an undeclared identifier (#3921). The element of a marked empty
       literal is boxed, so claim the slot here. */
    { int bp = nt_ref(nt, id, "block");
      int pn = bp >= 0 ? nt_ref(nt, bp, "parameters") : -1;
      int pp = pn >= 0 ? nt_ref(nt, pn, "parameters") : -1;
      int rn = 0; const int *reqs = pp >= 0 ? nt_arr(nt, pp, "requireds", &rn) : NULL;
      Scope *bs = reqs ? comp_scope_of(c, bp) : NULL;
      for (int k = 0; bs && k < rn; k++) {
        const char *pnm = nt_str(nt, reqs[k], "name");
        if (!pnm || scope_local(bs, pnm)) continue;
        LocalVar *plv = scope_local_intern(bs, pnm);
        if (plv) { lv_set_type(plv, TY_POLY); plv->is_block_param = 1; }
      }
    }
  }
}
/* A method whose body TAIL is a bare empty `[]` / `{}` literal returns that
   container, but an unmarked empty literal infers TY_UNKNOWN (its element
   type normally back-fills from usage), so the method collapsed to a void C
   function that silently discarded the value. Mark the tail literal so it
   types as the bare-container default (poly array / STR_POLY hash), the same
   thing `x = []; x` returns. Skipped when the method has explicit returns:
   their unification (`return [1]` elsewhere) should keep narrowing. */
void mark_empty_literal_tails(Compiler *c) {
  if (!c->empty_arr_recv || !c->empty_hash_recv) return;
  const NodeTable *nt = c->nt;
  char *has_ret = (char *)calloc((size_t)(c->nscopes > 0 ? c->nscopes : 1), 1);
  if (has_ret) {
    NT_FOREACH_KIND(nt, NK_ReturnNode, id) {
      Scope *rs = comp_scope_of(c, id);
      if (rs) has_ret[(int)(rs - c->scopes)] = 1;
    }
  }
  /* Mark the empty literal that ends `stmts`, the body of something whose
     value that literal is, in parentheses too (`def m = ({})`). A block's
     `{}` is the wide hash: its value goes where the literal's key sites
     cannot follow (a map's element, a fetch default, a yield's value), and
     the String-keyed default refused a later `h[:k] = v`. */
  #define MARK_EMPTY_TAIL(stmts, wide_hash, named_by_symbol) do { \
    int bn_ = 0; const int *bb_ = nt_arr(nt, (stmts), "body", &bn_); \
    if (bn_ > 0) { \
      int last_ = nt_paren_single(nt, bb_[bn_ - 1]); \
      NodeKind lk_ = (last_ >= 0 && last_ < c->node_cap) ? nt_kind(nt, last_) : NK_NONE; \
      int en_ = 0; \
      if (lk_ == NK_ArrayNode) { \
        nt_arr(nt, last_, "elements", &en_); \
        if (en_ == 0) comp_set_empty_arr_recv(c, last_, 1); \
      } \
      else if (nt_is_hash_kind(lk_)) { \
        nt_arr(nt, last_, "elements", &en_); \
        if (en_ == 0) { if ((wide_hash) || (named_by_symbol)) comp_set_empty_hash_arg(c, last_, 1); else comp_set_empty_hash_recv(c, last_, 1); } \
      } \
      else if ((wide_hash) && lk_ == NK_CallNode && an_bare_empty_container(c, last_)) { \
        if (an_empty_container_kind(c, last_) == 1) comp_set_empty_arr_recv(c, last_, 1); else comp_set_empty_hash_arg(c, last_, 1); \
      } \
    } \
  } while (0)
  for (int s = 1; s < c->nscopes; s++) {
    Scope *sc = &c->scopes[s];
    if (sc->body < 0 || (has_ret && has_ret[s])) continue;
    if (nt_kind(nt, sc->body) != NK_StatementsNode) continue;
    /* A Method or computed send can carry the hash past the stores visible at a direct call. */
    MARK_EMPTY_TAIL(sc->body, 0, sc->name && anh_has(&g_symbol_names, sc->name));
  }
  /* A block's value is its tail the same way a method's is, but only a DEF
     scope carries a body, so a block was never reached here: `x.then { [] }`
     takes the block's value as its own and had none to take, which declared
     the C temp `void` (#3930). A block holding a `return` is skipped as such
     a method is; a `return` elsewhere in its method is no value of the block,
     and skipping on it left `fetch(k) { {} }` untyped, boxed as nil. */
  NT_FOREACH_KIND(nt, NK_BlockNode, blk) {
    int bs = nt_ref(nt, blk, "body");
    if (bs < 0 || nt_kind(nt, bs) != NK_StatementsNode) continue;
    if (subtree_has_return(nt, bs, -1)) continue;
    MARK_EMPTY_TAIL(bs, 1, 0);
  }
  /* A block whose tail is `next v` hands back v as its value, so an empty
     `[]` / `{}` there is the value just as a tail one is: left unmarked it
     took another block's type, and `next []` beside `next 1` went into an
     sp_int. A `next []` before some other tail is left alone: it is built at
     the kind that tail gives the block's value (#3978). */
  NT_FOREACH_KIND(nt, NK_BlockNode, nblk) {
    int bs = nt_ref(nt, nblk, "body");
    int bn = 0; const int *bb = bs >= 0 && nt_kind(nt, bs) == NK_StatementsNode ? nt_arr(nt, bs, "body", &bn) : NULL;
    if (bn < 1 || nt_kind(nt, bb[bn - 1]) != NK_NextNode) continue;
    int an; const int *av = nt_call_args(nt, bb[bn - 1], &an);
    int v = an == 1 ? nt_paren_single(c->nt, av[0]) : -1;   /* `next({})` */
    if (v < 0 || v >= c->node_cap) continue;
    int en = 0;
    if (nt_kind(nt, v) == NK_ArrayNode) {
      nt_arr(nt, v, "elements", &en);
      if (en == 0) comp_set_empty_arr_recv(c, v, 1);
    }
    else if (nt_kind(nt, v) == NK_HashNode) {
      nt_arr(nt, v, "elements", &en);
      if (en == 0) comp_set_empty_hash_arg(c, v, 1);
    }
  }
  #undef MARK_EMPTY_TAIL
  free(has_ret);
}
/* An empty `{}` passed as an argument to a USER method (`m({})`) is an
   accumulator seed: the callee builds it up (a yield-wrapper's inject /
   each_with_object), so the param and the method's return settle from it. An
   unmarked empty {} stays UNKNOWN, and if the callee returns it (`acc`) the
   whole call is UNKNOWN -> a void method (#2860). Type it as the widest hash
   (POLY_POLY, so any key/value the callee writes is sound). Only user methods
   (a builtin has its own arg handling). Empty `[]` args are deliberately NOT
   marked: POLY_ARRAY would pessimize the common typed-array-seed case, and the
   observed void-return bug is hash-specific. */
/* True if method scope `mi`'s param `p` is index-assigned (`pname[k] = v`) with
   a non-string key -- an int or symbol key. The precise body-write widening
   (#397) only reads string/symbol keys and skips int keys (array-ambiguous), so
   an int-keyed mutation leaves the param poly, and mutating a poly hash through
   `[]=` widens it -- dropping the change on the caller's empty `{}` (#2871). */
/* Collected once per mark_empty_literal_args run: every `local[k] = v` write
   whose key type cannot be assumed String (#2894), as (scope, local-name)
   pairs. The old form rescanned the whole node table per (call, param) --
   O(calls * nodes) once call names resolve. */
typedef struct { const Scope *sc; const char *nm; } NonstrIdxWrite;
static NonstrIdxWrite *nonstr_idx_writes(Compiler *c, int *out_n) {
  const NodeTable *nt = c->nt;
  NonstrIdxWrite *v = NULL; int n = 0, cap = 0;
  static const char *const aset_nm[] = { "[]=", NULL };
  int *cids = NULL, ncids = an_calls_named_any(c, aset_nm, nt->count, &cids);
  for (int ci = 0; ci < ncids; ci++) {
    int id = cids[ci];
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !sp_streq(nm, "[]=")) continue;
    int recv = nt_ref(nt, id, "receiver");
    if (recv < 0 || nt_kind(nt, recv) != NK_LocalVariableReadNode) continue;
    const char *rn = nt_str(nt, recv, "name");
    if (!rn) continue;
    int args = nt_ref(nt, id, "arguments"); int an = 0;
    const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    if (an < 2) continue;
    TyKind kt = infer_type(c, av[0]);
    /* An unresolved key (typically a parameter whose type arrives from the call
       sites) cannot be assumed String: defaulting the caller's `{}` to the
       string-keyed variant would drop the callee's write (#2894). */
    if (kt != TY_INT && kt != TY_SYMBOL && kt != TY_UNKNOWN && kt != TY_POLY) continue;
    v = an_grow(v, n, &cap, sizeof(*v));
    v[n].sc = comp_scope_of(c, recv);
    v[n].nm = rn;
    n++;
  }
  free(cids);
  *out_n = n;
  return v;
}
static int param_nonstr_index_written(Compiler *c, int mi, int p,
                                      const NonstrIdxWrite *ix, int ixn) {
  if (mi < 0 || p < 0 || p >= c->scopes[mi].nparams) return 0;
  const char *pn = c->scopes[mi].pnames[p];
  if (!pn) return 0;
  for (int i = 0; i < ixn; i++)
    if (ix[i].sc == &c->scopes[mi] && sp_streq(ix[i].nm, pn)) return 1;
  return 0;
}
static void mark_empty_hash_local_writes(Compiler *c, int a) {
  const NodeTable *nt = c->nt;
  const char *ln = nt_str(nt, a, "name");
  Scope *asc = comp_scope_of(c, a);
  if (!ln || !asc || !local_all_writes_empty_hash(c, asc, ln)) return;
  int si = (int)(asc - c->scopes);
  for (int w = comp_lvw_first_valued(c, si, ln); w >= 0; w = comp_lvw_next_valued(c, w, si, ln)) {
    if (nt_kind(nt, w) != NK_LocalVariableWriteNode) continue;
    int wv = nt_ref(nt, w, "value");
    if (wv >= 0 && wv < c->node_cap && nt_kind(nt, wv) == NK_HashNode)
      comp_set_empty_hash_arg(c, wv, 1);
  }
}
typedef struct { const Scope *sc; const char *nm; unsigned char ok; } EmptyHashLocalSlot;
static unsigned ehl_hash(const Scope *sc, const char *nm) {
  return (unsigned)(((uintptr_t)sc >> 4) * 2654435761u) ^ sp_strhash(nm);
}
static int ehl_find(const EmptyHashLocalSlot *ht, int cap, const Scope *sc, const char *nm) {
  if (!ht || !sc || !nm) return -1;
  unsigned mask = (unsigned)(cap - 1);
  for (unsigned p = ehl_hash(sc, nm) & mask; ht[p].nm; p = (p + 1) & mask)
    if (ht[p].sc == sc && sp_streq(ht[p].nm, nm)) return ht[p].ok;
  return -1;
}
static void ehl_put(EmptyHashLocalSlot **htp, int *capp, int *np, const Scope *sc, const char *nm, unsigned char ok) {
  if ((*np + 1) * 2 > *capp) {
    int ocap = *capp, ncap = ocap ? ocap * 2 : 32;
    EmptyHashLocalSlot *oht = *htp, *nht = sp_xcalloc((size_t)ncap, sizeof *nht);
    unsigned mask = (unsigned)(ncap - 1);
    for (int i = 0; i < ocap; i++) {
      if (!oht[i].nm) continue;
      unsigned p = ehl_hash(oht[i].sc, oht[i].nm) & mask;
      while (nht[p].nm) p = (p + 1) & mask;
      nht[p] = oht[i];
    }
    free(oht); *htp = nht; *capp = ncap;
  }
  EmptyHashLocalSlot *ht = *htp;
  unsigned mask = (unsigned)(*capp - 1);
  for (unsigned p = ehl_hash(sc, nm) & mask;; p = (p + 1) & mask) {
    if (!ht[p].nm) { ht[p].sc = sc; ht[p].nm = nm; ht[p].ok = ok; (*np)++; return; }
    if (ht[p].sc == sc && sp_streq(ht[p].nm, nm)) return;
  }
}
void mark_empty_literal_args(Compiler *c) {
  if (!c->empty_hash_arg) return;
  const NodeTable *nt = c->nt;
  /* Fast exit when no unmarked empty hash literal exists anywhere in the AST. */
  int unmarked_empty = 0;
  NT_FOREACH_KIND(nt, NK_HashNode, h) {
    if (h < c->node_cap && !c->empty_hash_arg[h]) {
      int en = 0; nt_arr(nt, h, "elements", &en);
      if (en == 0) { unmarked_empty = 1; break; }
    }
  }
  if (!unmarked_empty) {
    NT_FOREACH_KIND(nt, NK_KeywordHashNode, h) {
      if (h < c->node_cap && !c->empty_hash_arg[h]) {
        int en = 0; nt_arr(nt, h, "elements", &en);
        if (en == 0) { unmarked_empty = 1; break; }
      }
    }
  }
  if (!unmarked_empty) return;
  /* This pass does not create or rename scopes, so the scope-shape index is
     stable across it: freeze so the per-class method lookups below hit the
     O(1) hash index instead of the unfrozen O(nscopes) linear reverse scan.
     The state on entry is put back on exit (#4662). */
  int was_frozen = comp_scope_index_is_frozen();
  comp_scope_index_set_frozen(1);
  /* Pre-collect locals written with an unmarked empty `{}` literal whose every
     write is an empty `{}` (local_all_writes_empty_hash), so the call/yield
     loops below skip the 99.9% of calls carrying no empty-hash argument
     before touching call_target, the scope map, or nonstr_idx_writes. */
  EmptyHashLocalSlot *eloc = NULL;
  int eloc_cap = 0, eloc_n = 0, eloc_any = 0;
  NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, w) {
    int wv = nt_ref(nt, w, "value");
    if (wv < 0 || wv >= c->node_cap || c->empty_hash_arg[wv] || nt_kind(nt, wv) != NK_HashNode) continue;
    int en = 0; nt_arr(nt, wv, "elements", &en);
    if (en != 0) continue;
    Scope *asc = comp_scope_of(c, w);
    const char *wn = nt_str(nt, w, "name");
    if (!asc || !wn) continue;
    if (ehl_find(eloc, eloc_cap, asc, wn) >= 0) continue;
    unsigned char ok = (unsigned char)(local_all_writes_empty_hash(c, asc, wn) ? 1 : 0);
    ehl_put(&eloc, &eloc_cap, &eloc_n, asc, wn, ok);
    if (ok) eloc_any = 1;
  }
  /* Build mm (name -> first-defining-scope) and nix (non-string `[]=` index
     writes) lazily only if a call actually carries a candidate argument.
     Defer empty_hash_arg mutations until after the call scan so lazy nix
     always sees the exact pre-pass c->empty_hash_arg state. */
  struct {
    const char *nm;
    int mi;
  } *mm = NULL;
  int mm_cap = 0;
  NonstrIdxWrite *nix = NULL;
  int nix_n = 0, nix_built = 0;
  typedef struct { int a; unsigned char is_h; } EmptyArgMark;
  EmptyArgMark *marks = NULL;
  int nmarks = 0, cmarks = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int anode = nt_ref(nt, id, "arguments");
    if (anode < 0) continue;
    int an = 0; const int *args = nt_arr(nt, anode, "arguments", &an);
    if (an == 0) continue;
    int has_cand = 0;
    for (int j = 0; j < an; j++) {
      int a = args[j];
      if (a < 0 || a >= c->node_cap) continue;
      NodeKind ak = nt_kind(nt, a);
      if (nt_is_hash_kind(ak)) {
        if (!c->empty_hash_arg[a]) {
          int en = 0; nt_arr(nt, a, "elements", &en);
          if (en == 0) { has_cand = 1; break; }
        }
      } else if (eloc_any && ak == NK_LocalVariableReadNode) {
        if (ehl_find(eloc, eloc_cap, comp_scope_of(c, a), nt_str(nt, a, "name")) == 1) { has_cand = 1; break; }
      }
    }
    if (!has_cand) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm) continue;
    /* Resolve to a user method. Two shapes need the widest hash for an empty
       `{}` arg, because the precise body-write widening (#397) can't reach the
       key/value types: (a) a YIELD-wrapper builds the seed through its block
       (`acc = yield(acc, x)`); (b) the matching param is index-written with a
       non-string key (`p[i]=v`), which #397 skips as array-ambiguous, leaving
       the param poly so a `[]=` widen drops the mutation on the caller's `{}`.
       A string-keyed direct-index wrapper stays with the precise mechanism. */
    int mi = call_target(c, id, -1, nm, CT_TOP, NULL);
    if (mi < 0) {
      if (!mm) {
        mm_cap = 64;
        while (mm_cap < c->nscopes * 2) mm_cap <<= 1;
        mm = sp_xcalloc((size_t)mm_cap, sizeof *mm);
        for (int si = 1; si < c->nscopes; si++) {
          Scope *s = &c->scopes[si];
          if (s->class_id < 0 || !s->name) continue;
          unsigned h = sp_strhash(s->name);
          for (int probe = (int)(h & (mm_cap - 1));; probe = (probe + 1) & (mm_cap - 1)) {
            if (!mm[probe].nm) { mm[probe].nm = s->name; mm[probe].mi = si; break; }
            if (sp_streq(mm[probe].nm, s->name)) {
              /* keep the entry the old class-ascending, methods-before-cmethods
                 probe order would have found first */
              Scope *o = &c->scopes[mm[probe].mi];
              if (s->class_id < o->class_id ||
                  (s->class_id == o->class_id && !s->is_cmethod && o->is_cmethod))
                mm[probe].mi = si;
              break;
            }
          }
        }
      }
      unsigned h = sp_strhash(nm);
      for (int probe = (int)(h & (mm_cap - 1));; probe = (probe + 1) & (mm_cap - 1)) {
        if (!mm[probe].nm) break;
        if (sp_streq(mm[probe].nm, nm)) { mi = mm[probe].mi; break; }
      }
    }
    if (mi < 0) continue;
    int yields = c->scopes[mi].yields;
    for (int j = 0; j < an; j++) {
      int a = args[j];
      if (a < 0 || a >= c->node_cap) continue;
      NodeKind ak = nt_kind(nt, a);
      int is_h = 0, is_l = 0;
      if (nt_is_hash_kind(ak)) {
        if (!c->empty_hash_arg[a]) {
          int en = 0; nt_arr(nt, a, "elements", &en);
          if (en == 0) is_h = 1;
        }
      } else if (eloc_any && ak == NK_LocalVariableReadNode) {
        if (ehl_find(eloc, eloc_cap, comp_scope_of(c, a), nt_str(nt, a, "name")) == 1) is_l = 1;
      }
      if (!is_h && !is_l) continue;
      if (!yields) {
        if (!nix_built) { nix = nonstr_idx_writes(c, &nix_n); nix_built = 1; }
        if (!param_nonstr_index_written(c, mi, j, nix, nix_n)) continue;
      }
      marks = an_grow(marks, nmarks, &cmarks, sizeof *marks);
      marks[nmarks].a = a;
      marks[nmarks].is_h = (unsigned char)is_h;
      nmarks++;
    }
  }
  for (int i = 0; i < nmarks; i++) {
    if (marks[i].is_h) comp_set_empty_hash_arg(c, marks[i].a, 1);
    /* `h = {}; m(h)`: the arg is a local whose value is the empty literal.
       Mark that write's `{}` so the local (and thus the param) is the widest
       hash -- the mutation then lands in place on the caller's hash. */
    else mark_empty_hash_local_writes(c, marks[i].a);
  }
  free(marks);
  /* `h = {}; yield h` hands the hash to a block the method does not see:
     the block fills it (`{ |t| t[:a] = 1 }`) with keys this scope has no
     evidence of, and the String-keyed default then refused the store. Give
     it the widest hash, as an argument to a yielding method gets. */
  NT_FOREACH_KIND(nt, NK_YieldNode, id) {
    int an; const int *args = nt_call_args(nt, id, &an);
    for (int j = 0; j < an; j++) {
      int a = args[j];
      if (a < 0 || a >= c->node_cap) continue;
      NodeKind ak = nt_kind(nt, a);
      if (ak == NK_HashNode) {
        if (!c->empty_hash_arg[a]) {
          int en = 0; nt_arr(nt, a, "elements", &en);
          if (en == 0) comp_set_empty_hash_arg(c, a, 1);
        }
        continue;
      }
      if (eloc_any && ak == NK_LocalVariableReadNode &&
          ehl_find(eloc, eloc_cap, comp_scope_of(c, a), nt_str(nt, a, "name")) == 1)
        mark_empty_hash_local_writes(c, a);
    }
  }
  free(eloc);
  free(mm);
  free(nix);
  comp_scope_index_set_frozen(was_frozen);
}
/* An empty `{}` compared against a hash-typed peer takes that peer's variant,
   so the two sides share a representation and `==` can compare contents
   instead of collapsing to a constant false (#3040). The literal carries no
   keys of its own, so adopting the peer's variant loses nothing. */
void mark_empty_hash_cmp_peers(Compiler *c) {
  if (!c->hash_want) return;
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm || (!sp_streq(nm, "==") && !sp_streq(nm, "!=") && !sp_streq(nm, "eql?"))) continue;
    int recv = nt_ref(nt, id, "receiver");
    int an; const int *av = nt_call_args(nt, id, &an);
    if (recv < 0 || an != 1) continue;
    int arg = av[0];
    for (int side = 0; side < 2; side++) {
      int lit = side ? arg : recv, peer = side ? recv : arg;
      if (lit < 0 || lit >= c->node_cap || peer < 0) continue;
      NodeKind lk = nt_kind(nt, lit);
      if (!nt_is_hash_kind(lk)) continue;
      int en = 0; nt_arr(nt, lit, "elements", &en);
      if (en != 0) continue;
      TyKind pt = infer_type(c, peer);
      if (ty_is_hash(pt)) comp_set_hash_want(c, lit, pt);
    }
  }
}
/* The key class a literal AST node names, as a bit: a hash whose keys are not
   all one class needs the general boxed variant. 0 for anything else, which
   makes the caller decline rather than guess. */
static const MpIx *g_hkb_wix;   /* (name, scope) -> local writes, while set */
static unsigned hash_key_bit(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *t = id >= 0 ? nt_type(nt, id) : NULL;
  NodeKind t_k = nt_kind(nt, id);
  if (!t) return 0;
  if (t_k == NK_StringNode || t_k == NK_InterpolatedStringNode) return 1u;
  if (t_k == NK_SymbolNode) return 2u;
  if (t_k == NK_IntegerNode) return 4u;
  /* `k = "x"; h[k] = 9`: a local key names its class through its writes, and
     only when every one of them agrees. */
  if (t_k == NK_LocalVariableReadNode) {
    const char *kn = nt_str(nt, id, "name");
    const Scope *ks = comp_scope_of(c, id);
    unsigned b = 0;
    if (!kn || !ks) return 0;
    /* the local's own writes from mark_mixed_key_hash_locals' index when it
       is set; the answer does not depend on their order */
    int nwi = 0; const int *wis = NULL;
    if (g_hkb_wix) wis = mp_get(g_hkb_wix, kn, (int)(ks - c->scopes), &nwi);
    for (int wi = 0, w = 0; g_hkb_wix ? wi < nwi : w < nt->count; g_hkb_wix ? wi++ : w++) {
      if (g_hkb_wix) w = wis[wi];
      if (nt_kind(nt, w) != NK_LocalVariableWriteNode) continue;
      const char *wn = nt_str(nt, w, "name");
      if (!wn || !sp_streq(wn, kn) || comp_scope_of(c, w) != ks) continue;
      int wv = nt_ref(nt, w, "value");
      NodeKind wk = nt_kind(nt, wv);
      unsigned wb = 0;
      if (wk == NK_StringNode || wk == NK_InterpolatedStringNode) wb = 1u;
      else if (wk == NK_SymbolNode) wb = 2u;
      else if (wk == NK_IntegerNode) wb = 4u;
      if (!wb) return 0;
      b |= wb;
    }
    return (b && !(b & (b - 1))) ? b : 0;
  }
  return 0;
}
/* A hash literal assigned to a local the program later indexes with a key of
   another class. The variant came from the literal alone, so the write went in
   under the WRONG key type -- a Symbol stored into a String-keyed hash became a
   String, into an Integer-keyed one became its symbol id -- or the two sides
   named different C structs for the same object and the build failed. The
   mixed-key literal already answers with the general boxed hash; give this
   literal the same answer, before the fixpoint so every use agrees (#3927). */
typedef struct { const Scope *sc; const char *nm; unsigned bits; } HashKeyUse;
/* The key classes a call writes into its local receiver, or 0 when the call is
   not such a write or its key class is not settled in the AST. */
static unsigned hash_key_write_bits(Compiler *c, int id, const Scope **sc, const char **nm) {
  const NodeTable *nt = c->nt;
  /* `h[:x] ||= v` and `h[:x] &&= v` store under the key too (#4531) */
  if (nt_kind(nt, id) == NK_IndexOrWriteNode || nt_kind(nt, id) == NK_IndexAndWriteNode ||
      nt_kind(nt, id) == NK_IndexOperatorWriteNode) {
    int wr = nt_ref(nt, id, "receiver");
    if (wr < 0 || nt_kind(nt, wr) != NK_LocalVariableReadNode) return 0;
    int wa = nt_ref(nt, id, "arguments"); int wc = 0;
    const int *wv = wa >= 0 ? nt_arr(nt, wa, "arguments", &wc) : NULL;
    if (!wv || wc != 1) return 0;
    unsigned b = hash_key_bit(c, wv[0]);
    if (!b) return 0;
    *sc = comp_scope_of(c, wr);
    *nm = nt_str(nt, wr, "name");
    return (*sc && *nm) ? b : 0;
  }
  if (nt_kind(nt, id) != NK_CallNode) return 0;
  const char *wn = nt_str(nt, id, "name");
  if (!wn) return 0;
  int set = is_store_alias(wn);
  int upd = is_hash_merge_bang(wn);
  if (!set && !upd) return 0;
  int wr = nt_ref(nt, id, "receiver");
  if (wr < 0 || nt_kind(nt, wr) != NK_LocalVariableReadNode) return 0;
  int wa = nt_ref(nt, id, "arguments"); int wc = 0;
  const int *wv = wa >= 0 ? nt_arr(nt, wa, "arguments", &wc) : NULL;
  if (!wv || wc < 1) return 0;
  unsigned b = 0;
  if (set) { if (wc != 2) return 0; b = hash_key_bit(c, wv[0]); }
  else {
    /* `h.update({ "x" => 9 })`: the merged literal's keys land in h. */
    for (int k = 0; k < wc; k++) {
      if (nt_kind(nt, wv[k]) != NK_HashNode) return 0;
      int hn = 0; const int *hels = nt_arr(nt, wv[k], "elements", &hn);
      for (int e = 0; e < hn; e++) {
        if (nt_kind(nt, hels[e]) != NK_AssocNode) return 0;
        unsigned eb = hash_key_bit(c, nt_ref(nt, hels[e], "key"));
        if (!eb) return 0;
        b |= eb;
      }
    }
  }
  if (!b) return 0;
  *sc = comp_scope_of(c, wr);
  *nm = nt_str(nt, wr, "name");
  return (*sc && *nm) ? b : 0;
}
/* The hash literals a value expression copies its keys from: the literal
   itself, `lit.dup` / `lit.clone`, a local that a write in the same scope
   gave such a literal (`g = {...}; h = g.dup`), or a PARAMETER, which
   stands for the literals passed in its position at every call of the
   method (`def parse(arg) = parse_hash(arg.dup)`). A copy has its source's
   variant, so the widening lands on the source literal; without this a
   Symbol stored into a dup'ed String-keyed hash raised, and into a dup'ed
   Integer-keyed one landed as INT64_MIN (#4540). Fills `out`, up to
   `cap`; answers the count. */
/* The walk fans out -- a parameter to every call of its method, whose
   arguments are parameters in turn -- and meets the same nodes by many
   paths, from one query and from the next: the key sites ask it for every
   local each round. What a node at a depth reaches does not depend on the
   query that got there, so each (node, depth) is answered once while the
   table stands, as a list of at most 32 sources in walk order; a parent
   joins its children's lists in order, dropping repeats, which is the order
   the walk met them in. Taking the first 32 of each list loses nothing a
   parent keeps: a child whose list is full fills the parent's. */
#define HLS_CAP 32
static const NodeTable *hlm_nt;
static unsigned hlm_ver;
static int hlm_cnt, hlm_nsc;
static int *hlm_key, *hlm_off, hlm_hcap, hlm_used;   /* (node * 8 + depth) -> pool offset */
static int *hlm_pool, hlm_pn, hlm_pcap;
static int hls_get(Compiler *c, int val, int depth);
/* The arguments in position pidx of the calls named `name`, in table order,
   kept beside the memo while it stands: a parameter is asked at each depth
   it is reached at, and every parameter of a method of that name asks the
   same calls, so the calls of a name were walked once per ask -- seven
   million call visits a round on a Rails application, for two hundred
   thousand answers. */
typedef struct { char *name; int pidx, off; } HlaSlot;
static HlaSlot *hla_slot; static int hla_hcap, hla_used;
static int *hla_pool, hla_pn, hla_pcap;   /* off: the count, then the argument nodes */
static void hla_reset(void) {
  for (int i = 0; i < hla_hcap; i++) free(hla_slot[i].name), hla_slot[i].name = NULL;
  hla_used = 0; hla_pn = 1;
}
/* Room in the pool for one more entry. The count slot of a new list takes
   one too: reserved past a full pool, it sat one past the end, and the
   pushes after it, testing for a full pool by equality, never grew it --
   the arguments were written beyond the allocation (AddressSanitizer on a
   Rails application). */
static void hla_pool_room(void) {
  if (hla_pn < hla_pcap) return;
  hla_pcap *= 2;
  hla_pool = sp_xrealloc(hla_pool, sizeof(int) * (size_t)hla_pcap);
}
static int hla_args(Compiler *c, const char *name, int pidx) {
  const NodeTable *nt = c->nt;
  if (2 * (hla_used + 1) > hla_hcap) {
    int ocap = hla_hcap; HlaSlot *os = hla_slot;
    hla_hcap = ocap ? ocap * 2 : 1024;
    hla_slot = sp_xcalloc((size_t)hla_hcap, sizeof *hla_slot);
    for (int i = 0; i < ocap; i++) {
      if (!os[i].name) continue;
      unsigned h = (sp_strhash(os[i].name) ^ (unsigned)os[i].pidx * 2654435761u) & (unsigned)(hla_hcap - 1);
      while (hla_slot[h].name) h = (h + 1) & (unsigned)(hla_hcap - 1);
      hla_slot[h] = os[i];
    }
    free(os);
  }
  unsigned h = (sp_strhash(name) ^ (unsigned)pidx * 2654435761u) & (unsigned)(hla_hcap - 1);
  while (hla_slot[h].name && !(hla_slot[h].pidx == pidx && sp_streq(hla_slot[h].name, name))) h = (h + 1) & (unsigned)(hla_hcap - 1);
  if (hla_slot[h].name) return hla_slot[h].off;
  if (!hla_pcap) {
    hla_pcap = 4096; hla_pn = 1;
    hla_pool = sp_xmalloc(sizeof(int) * (size_t)hla_pcap);
  }
  hla_pool_room();
  int off = hla_pn++, n = 0;
  for (int id = an_calls_named_first(c, name); id >= 0; id = an_calls_named_next(id)) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const char *cn = nt_str(nt, id, "name");
    if (!cn || !sp_streq(cn, name)) continue;
    int ca = nt_ref(nt, id, "arguments"); int cc = 0;
    const int *cv = ca >= 0 ? nt_arr(nt, ca, "arguments", &cc) : NULL;
    if (!cv || pidx >= cc) continue;
    hla_pool_room();
    hla_pool[hla_pn++] = cv[pidx]; n++;
  }
  hla_pool[off] = n;
  hla_slot[h].name = sp_xstrdup(name);
  hla_slot[h].pidx = pidx; hla_slot[h].off = off; hla_used++;
  return off;
}
static int hls_join(int *buf, int n, int off) {
  for (int i = 0; i < hlm_pool[off] && n < HLS_CAP; i++) {
    int s = hlm_pool[off + 1 + i], dup = 0;
    for (int j = 0; j < n && !dup; j++) dup = buf[j] == s;
    if (!dup) buf[n++] = s;
  }
  return n;
}
static int hls_compute(Compiler *c, int val, int depth, int *out) {
  const NodeTable *nt = c->nt;
  int n = 0;
  NodeKind vk = nt_kind(nt, val);
  if (vk == NK_NONE) return 0;
  if (vk == NK_HashNode) { out[0] = val; return 1; }
  if (vk == NK_CallNode) {
    const char *cn = nt_str(nt, val, "name");
    int recv = nt_ref(nt, val, "receiver");
    /* an element of an Array literal, by a constant index (`[x, 1][0]`),
       that names a variable: a literal written there directly is boxed by
       its context and takes the general hash already */
    if (cn && sp_streq(cn, "[]") && recv >= 0 && nt_kind(nt, recv) == NK_ArrayNode &&
        nt_ref(nt, val, "block") < 0) {
      int a = nt_ref(nt, val, "arguments"), ac = 0;
      const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
      int en = 0; const int *el = nt_arr(nt, recv, "elements", &en);
      if (ac != 1 || nt_kind(nt, av[0]) != NK_IntegerNode) return 0;
      long long i = nt_int(nt, av[0], "value", -1);
      if (i < 0) i += en;
      if (i < 0 || i >= en) return 0;
      for (int e = 0; e <= i; e++) if (nt_kind(nt, el[e]) == NK_SplatNode) return 0;
      if (nt_kind(nt, el[i]) != NK_LocalVariableReadNode) return 0;
      return hls_join(out, 0, hls_get(c, el[i], depth + 1));
    }
    if (!cn || (!is_object_copy(cn))) return 0;
    if (nt_ref(nt, val, "arguments") >= 0 || nt_ref(nt, val, "block") >= 0) return 0;
    return hls_join(out, 0, hls_get(c, recv, depth + 1));
  }
  if (vk == NK_LocalVariableReadNode) {
    const char *ln = nt_str(nt, val, "name");
    const Scope *ls = comp_scope_of(c, val);
    if (!ln || !ls) return 0;
    int pidx = -1;
    for (int p = 0; p < ls->nparams; p++)
      if (ls->pnames[p] && sp_streq(ls->pnames[p], ln)) { pidx = p; break; }
    if (pidx >= 0 && ls->name) {
      /* a parameter: the arguments in its position at every call by name,
         through the calls-by-name index -- a walk of the whole table for
         each parameter reached made a program with a key operation on a
         copy of a parameter in each of its methods quadratic */
      int off = hla_args(c, ls->name, pidx), cnt = hla_pool[off];
      /* (by index: a child's ask may grow the pool) */
      for (int i = 0; i < cnt && n < HLS_CAP; i++)
        n = hls_join(out, n, hls_get(c, hla_pool[off + 1 + i], depth + 1));
      return n;
    }
    /* the local's writes through the (scope, name) index, not a walk of
       the whole table per read */
    int lsi = (int)(ls - c->scopes);
    for (int w = comp_lvw_first_sc(c, lsi, ln); w >= 0 && n < HLS_CAP; w = comp_lvw_next_sc(c, w)) {
      if (nt_kind(nt, w) != NK_LocalVariableWriteNode) continue;
      const char *wn = nt_str(nt, w, "name");
      if (!wn || !sp_streq(wn, ln) || comp_scope_of(c, w) != ls) continue;
      n = hls_join(out, n, hls_get(c, nt_ref(nt, w, "value"), depth + 1));
    }
    return n;
  }
  return 0;
}
/* the pool offset of (val, depth)'s list; offset 0 is the empty list */
static int hls_get(Compiler *c, int val, int depth) {
  const NodeTable *nt = c->nt;
  if (hlm_nt != nt || hlm_ver != nt->version || hlm_cnt != nt->count || hlm_nsc != c->nscopes) {
    if (hlm_hcap) memset(hlm_key, -1, sizeof(int) * (size_t)hlm_hcap);
    hlm_used = 0;
    if (!hlm_pcap) {
      hlm_pcap = 4096;
      hlm_pool = sp_xmalloc(sizeof(int) * (size_t)hlm_pcap);
    }
    hlm_pool[0] = 0; hlm_pn = 1;
    hla_reset();
    hlm_nt = nt; hlm_ver = nt->version; hlm_cnt = nt->count; hlm_nsc = c->nscopes;
  }
  if (val < 0 || depth > 6) return 0;
  if (2 * (hlm_used + 1) > hlm_hcap) {
    int ocap = hlm_hcap, *okey = hlm_key, *ooff = hlm_off;
    hlm_hcap = ocap ? ocap * 2 : 4096;
    hlm_key = sp_xmalloc(sizeof(int) * (size_t)hlm_hcap);
    hlm_off = sp_xmalloc(sizeof(int) * (size_t)hlm_hcap);
    memset(hlm_key, -1, sizeof(int) * (size_t)hlm_hcap);
    for (int i = 0; i < ocap; i++) {
      if (okey[i] < 0) continue;
      unsigned h = ((unsigned)okey[i] * 2654435761u) & (unsigned)(hlm_hcap - 1);
      while (hlm_key[h] >= 0) h = (h + 1) & (unsigned)(hlm_hcap - 1);
      hlm_key[h] = okey[i]; hlm_off[h] = ooff[i];
    }
    free(okey); free(ooff);
  }
  int key = val * 8 + depth;
  unsigned h = ((unsigned)key * 2654435761u) & (unsigned)(hlm_hcap - 1);
  while (hlm_key[h] >= 0 && hlm_key[h] != key) h = (h + 1) & (unsigned)(hlm_hcap - 1);
  if (hlm_key[h] == key) return hlm_off[h];
  int buf[HLS_CAP], nb = hls_compute(c, val, depth, buf);
  /* the children may have grown the table: find the slot again */
  h = ((unsigned)key * 2654435761u) & (unsigned)(hlm_hcap - 1);
  while (hlm_key[h] >= 0 && hlm_key[h] != key) h = (h + 1) & (unsigned)(hlm_hcap - 1);
  int off = 0;
  if (nb > 0) {
    if (hlm_pn + nb + 1 > hlm_pcap) {
      while (hlm_pn + nb + 1 > hlm_pcap) hlm_pcap *= 2;
      hlm_pool = sp_xrealloc(hlm_pool, sizeof(int) * (size_t)hlm_pcap);
    }
    off = hlm_pn;
    hlm_pool[hlm_pn++] = nb;
    memcpy(hlm_pool + hlm_pn, buf, sizeof(int) * (size_t)nb);
    hlm_pn += nb;
  }
  hlm_key[h] = key; hlm_off[h] = off; hlm_used++;
  return off;
}
static int hash_literal_sources(Compiler *c, int val, int *out, int cap) {
  int off = hls_get(c, val, 0), n = hlm_pool[off];
  if (n > cap) n = cap;
  memcpy(out, hlm_pool + off + 1, sizeof(int) * (size_t)n);
  return n;
}
/* widen `lit` to the boxed variant when the key classes written into it
   (`bits`) and its own keys together name more than one class */
static void hash_literal_widen_if_mixed(Compiler *c, int lit, unsigned bits) {
  const NodeTable *nt = c->nt;
  if (lit < 0 || lit >= c->node_cap || nt_kind(nt, lit) != NK_HashNode) return;
  unsigned mask = bits;
  int en = 0; const int *els = nt_arr(nt, lit, "elements", &en);
  for (int e = 0; e < en; e++) {
    if (nt_kind(nt, els[e]) != NK_AssocNode) return;
    unsigned b = hash_key_bit(c, nt_ref(nt, els[e], "key"));
    if (!b) return;
    mask |= b;
  }
  if (mask && (mask & (mask - 1))) comp_set_hash_want(c, lit, TY_POLY_POLY_HASH);
}
void mark_mixed_key_hash_locals(Compiler *c) {
  if (!c->hash_want) return;
  const NodeTable *nt = c->nt;
  HashKeyUse *uses = NULL; int nu = 0, cap = 0;
  /* (name, scope) -> the use's index, and -> the local's writes: the uses
     were found by a linear search per node, and a key's writes by a walk of
     the table per key (rubys in #5035) */
  MpIx uix = {0}, wix = {0};
  for (int id = comp_kind_first(c, NK_LocalVariableWriteNode); id >= 0; id = comp_kind_next(c, id)) {
    if (nt_kind(nt, id) != NK_LocalVariableWriteNode) continue;
    const char *wn = nt_str(nt, id, "name");
    if (wn) mp_add(&wix, wn, c->nscope[id], id);
  }
  g_hkb_wix = &wix;   /* hash_key_write_bits reads keys through it too */
  for (int id = 0; id < nt->count; id++) {
    const Scope *sc = NULL; const char *nm = NULL;
    unsigned b = hash_key_write_bits(c, id, &sc, &nm);
    if (!b) continue;
    int f = -1;
    { int nf = 0; const int *fs = mp_get(&uix, nm, (int)(sc - c->scopes), &nf);
      if (nf > 0) f = fs[0]; }
    if (f >= 0) { uses[f].bits |= b; continue; }
    uses = an_grow(uses, nu, &cap, sizeof(*uses));
    uses[nu].sc = sc; uses[nu].nm = nm; uses[nu].bits = b;
    mp_add(&uix, nm, (int)(sc - c->scopes), nu);
    nu++;
  }
  if (!nu) { g_hkb_wix = NULL; free(uses); mp_free(&uix); mp_free(&wix); return; }
  NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, id) {
    int val = nt_ref(nt, id, "value");
    { int fb = an_or_empty_hash_fallback(c, val); if (fb >= 0) val = fb; }
    const char *vt = val >= 0 ? nt_type(nt, val) : NULL;
    NodeKind vk = nt_kind(nt, val);
    int hash_new = 0;
    if (vk == NK_CallNode && nt_name_is(nt, val, SYM_NEW)) {
      int hr = nt_ref(nt, val, "receiver");
      hash_new = hr >= 0 && nt_kind(nt, hr) == NK_ConstantReadNode &&
                 key_name(c, hr) && sp_streq(key_name(c, hr), "Hash");
    }
    const char *lname = nt_str(nt, id, "name");
    const Scope *ls = comp_scope_of(c, id);
    if (!lname || !ls) continue;
    unsigned mask = 0;
    { int nf = 0; const int *fs = mp_get(&uix, lname, (int)(ls - c->scopes), &nf);
      if (nf > 0) mask = uses[fs[0]].bits; }
    if (!mask) continue;
    /* a copy of a literal (`{...}.dup`, `g.dup` with g a literal or a
       parameter) takes the literal's variant: widen the literals (#4540) */
    if (!hash_new && !(vk == NK_HashNode)) {
      int srcs[32]; int ns = hash_literal_sources(c, val, srcs, 32);
      for (int q = 0; q < ns; q++) hash_literal_widen_if_mixed(c, srcs[q], mask);
      continue;
    }
    if (!vt || (vk != NK_HashNode && !hash_new) || val >= c->node_cap) continue;
    int en = 0; const int *els = hash_new ? NULL : nt_arr(nt, val, "elements", &en);
    for (int k = 0; k < en; k++) {
      if (nt_kind(nt, els[k]) != NK_AssocNode) { mask = 0; break; }
      unsigned b = hash_key_bit(c, nt_ref(nt, els[k], "key"));
      if (!b) { mask = 0; break; }
      mask |= b;
    }
    /* more than one key class in play: only the boxed variant holds them all */
    if (mask && (mask & (mask - 1))) comp_set_hash_want(c, val, TY_POLY_POLY_HASH);
  }
  /* The same through a PARAMETER: `def f(h) = h[:x] = 1` stores into the
     literal a caller passed, `f({ "x" => 0 })`, and that literal's variant
     came from its own keys alone, so the Symbol went in as a String or was
     dropped (#4531). Each use on a parameter reaches the hash literals in
     that position at every call of a method with that name. */
  for (int k = 0; k < nu; k++) {
    const Scope *ps = uses[k].sc;
    int pidx = -1;
    for (int p = 0; ps && p < ps->nparams; p++)
      if (ps->pnames[p] && sp_streq(ps->pnames[p], uses[k].nm)) { pidx = p; break; }
    if (pidx < 0 || !ps->name) continue;
    for (int id = an_calls_named_first(c, ps->name); id >= 0; id = an_calls_named_next(id)) {
      if (nt_kind(nt, id) != NK_CallNode) continue;
      const char *cn = nt_str(nt, id, "name");
      if (!cn || !sp_streq(cn, ps->name)) continue;
      int ca = nt_ref(nt, id, "arguments"); int cc = 0;
      const int *cv = ca >= 0 ? nt_arr(nt, ca, "arguments", &cc) : NULL;
      if (!cv || pidx >= cc) continue;
      /* the literal in that position, or what a dup/clone/local/parameter
         there copies from (#4540) */
      int srcs[32]; int ns = hash_literal_sources(c, cv[pidx], srcs, 32);
      for (int q = 0; q < ns; q++) hash_literal_widen_if_mixed(c, srcs[q], uses[k].bits);
    }
  }
  g_hkb_wix = NULL;
  free(uses); mp_free(&uix); mp_free(&wix);
}
/* Marks value `v`, a Hash literal or a Hash.new, to be built as the general
   Hash, and each literal it may be a copy of. */
static void hash_value_widen(Compiler *c, int v) {
  v = nt_paren_single(c->nt, v);
  if (v < 0 || v >= c->node_cap) return;
  if (nt_kind(c->nt, v) == NK_CallNode && an_empty_container_kind(c, v) == 2) {
    comp_set_hash_want(c, v, TY_POLY_POLY_HASH);
    return;
  }
  int srcs[32], ns = hash_literal_sources(c, v, srcs, 32);
  for (int q = 0; q < ns; q++)
    if (srcs[q] < c->node_cap) comp_set_hash_want(c, srcs[q], TY_POLY_POLY_HASH);
}
/* A Hash a storing Method is taken on (`h.method(:store)`, `@h.method(:[]=)`)
   may be handed a key or a value of any class wherever that Method goes, and
   the store its wrapper makes names no variable to widen: the general Hash,
   from the start. */
void mark_method_stored_hashes(Compiler *c) {
  if (!c->hash_want) return;
  const NodeTable *nt = c->nt;
  static const char *const stores[] = { "store", "[]=", "merge!", "update", "replace" };
  for (int id = an_calls_named_first(c, "method"); id >= 0; id = an_calls_named_next(id)) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    int r = nt_paren_single(nt, nt_ref(nt, id, "receiver"));
    const char *sym = r >= 0 ? method_sym_arg(c, id) : NULL;
    int hit = 0;
    for (size_t k = 0; sym && k < sizeof stores / sizeof stores[0]; k++) hit |= sp_streq(sym, stores[k]);
    if (!hit) continue;
    NodeKind rk = nt_kind(nt, r);
    hash_value_widen(c, r);
    if (rk != NK_LocalVariableReadNode && rk != NK_InstanceVariableReadNode) continue;
    int iv = rk == NK_InstanceVariableReadNode;
    const char *nm = nt_str(nt, r, "name");
    const Scope *rs = comp_scope_of(c, r);
    if (!nm || !rs) continue;
    NT_FOREACH_KIND(nt, iv ? NK_InstanceVariableWriteNode : NK_LocalVariableWriteNode, w) {
      const Scope *ws = comp_scope_of(c, w);
      if (ws && sp_streq(nt_str(nt, w, "name"), nm) && (iv ? ws->class_id == rs->class_id : ws == rs))
        hash_value_widen(c, nt_ref(nt, w, "value"));
    }
  }
}

/* A bare `{}` indexed or fetched with a statically-typed key takes the variant
   that key selects, instead of the StrPolyHash fallback that would coerce a
   Symbol key to a String (#3028) or emit ill-typed C for an Integer one
   (#3029). Values stay poly: the empty literal says nothing about them. */
/* The empty hash a slot write stores when its value is `{}` itself, the
   nil-guard fallback `x || {}` / `x || Hash.new`, or an attribute write of
   one (`adj = ctx.adjacent = {}`: the write answers its argument), else -1. */
static int empty_hash_write_lit(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  if (v < 0) return -1;
  if (nt_kind(nt, v) == NK_HashNode) {
    int en = 0; nt_arr(nt, v, "elements", &en);
    return en == 0 ? v : -1;
  }
  if (nt_kind(nt, v) == NK_CallNode && nt_ref(nt, v, "receiver") >= 0 && nt_ref(nt, v, "block") < 0) {
    int an; const int *av = nt_call_args(nt, v, &an);
    if (call_is_setter_assign(nt, v) && an == 1 && av)
      return empty_hash_write_lit(c, av[0]);
  }
  return an_or_empty_hash_fallback(c, v);
}

/* The variant an empty literal takes from one more key context: the first
   one wins, unless the two are keyed by different classes among Symbol,
   String and Integer. Then only the
   poly-keyed variant holds both: keeping the first dropped the other key's
   stores (`x = {}; y = x; y[:a] = 1; x["b"] = 2`). */
static TyKind hash_want_join(TyKind cur, TyKind want) {
  if (!ty_is_hash(cur)) return want;
  TyKind ck = ty_hash_key(cur), wk = ty_hash_key(want);
  int ckeyed = ck == TY_SYMBOL || ck == TY_STRING || ck == TY_INT;
  int wkeyed = wk == TY_SYMBOL || wk == TY_STRING || wk == TY_INT;
  if (cur == want || ck == wk) return cur;
  /* a boxed or other-kinded key (a later round typed it) is held only by the
     poly-keyed variant, which the String-keyed one chosen earlier cannot */
  if (want == TY_POLY_POLY_HASH && ckeyed) return want;
  if (!ckeyed || !wkeyed) return cur;
  return TY_POLY_POLY_HASH;
}
/* The empty Hash literal node `n` can only answer: through parentheses, a
   `||=` of a class variable, global or local whose value is `{}`, or a
   zero-argument self call whose method's last statement is such a write.
   -1 for anything else. An ivar's memo is not one: the ivar's slot takes the
   getter's writes as evidence and widens its literals itself (#4902). */
static int ekh_memo_literal(Compiler *c, int n, int depth) {
  const NodeTable *nt = c->nt;
  if (n < 0 || depth > 4) return -1;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_ParenthesesNode || k == NK_StatementsNode) {
    int body = k == NK_ParenthesesNode ? nt_ref(nt, n, "body") : n;
    if (body < 0) return -1;
    if (nt_kind(nt, body) != NK_StatementsNode) return ekh_memo_literal(c, body, depth + 1);
    int bn = 0; const int *bb = nt_arr(nt, body, "body", &bn);
    return bn >= 1 ? ekh_memo_literal(c, bb[bn - 1], depth + 1) : -1;
  }
  if (k == NK_ClassVariableOrWriteNode || k == NK_GlobalVariableOrWriteNode ||
      k == NK_LocalVariableOrWriteNode) {
    int v = nt_ref(nt, n, "value");
    if (v < 0 || nt_kind(nt, v) != NK_HashNode) return -1;
    int en = 0; nt_arr(nt, v, "elements", &en);
    return en == 0 ? v : -1;
  }
  if (k == NK_CallNode && nt_ref(nt, n, "arguments") < 0 && nt_ref(nt, n, "block") < 0) {
    int r = nt_ref(nt, n, "receiver");
    if (r >= 0 && nt_kind(nt, r) != NK_SelfNode) return -1;
    const char *nm = nt_str(nt, n, "name");
    Scope *s = comp_scope_of(c, n);
    if (!nm || !s || s->class_id < 0) return -1;
    int mi = call_target(c, n, s->class_id, nm, s->is_cmethod ? CT_CMETHOD : 0, NULL);
    if (mi < 0 || mi >= c->nscopes || c->scopes[mi].nparams != 0) return -1;
    int body = c->scopes[mi].body;
    return body >= 0 ? ekh_memo_literal(c, body, depth + 1) : -1;
  }
  return -1;
}
/* The empty Hash literals a key operation's receiver takes its value from,
   through a conditional or parentheses (`(c ? {} : {})[k] = v`): each one
   is the receiver the way a bare `{}` is. Answers how many went into lits,
   or 0 when some value comes from anything else. */
typedef struct { const NodeTable *nt; int *lits; int n, cap; } EkhLits;
static int ekh_lit_leaf(const VpLeaf *lf, void *ud) {
  EkhLits *a = ud;
  int en = -1;
  if (lf->kind == VPK_EXPR && nt_kind(a->nt, lf->node) == NK_HashNode) nt_arr(a->nt, lf->node, "elements", &en);
  if (en != 0 || a->n >= a->cap) return 1;
  a->lits[a->n++] = lf->node;
  return 0;
}
static int ekh_value_literals(const NodeTable *nt, int recv, int *lits, int cap) {
  EkhLits a = { nt, lits, 0, cap };
  if (for_each_value_position(nt, recv, VPS_ALL, ekh_lit_leaf, &a)) return 0;
  return a.n;
}
/* The calls with a literal block, by the name of the block's first
   parameter and then by id: the calls ekh_locked_iter_param_elem asks of a
   name, kept while the table's count, version and edits stay. */
typedef struct { const char *name; int call; } EkhCall;
static EkhCall *ekh_ix;
static int ekh_ix_n = -1, ekh_ix_count;
static unsigned ekh_ix_ver;
static unsigned long ekh_ix_edits;
static const NodeTable *ekh_ix_nt;
static int ekh_call_cmp(const void *a, const void *b) {
  const EkhCall *x = a, *y = b;
  int k = strcmp(x->name, y->name);
  return k ? k : (x->call > y->call) - (x->call < y->call);
}
static const EkhCall *ekh_calls_named(Compiler *c, const char *nm, int *n) {
  const NodeTable *nt = c->nt;
  if (ekh_ix_n < 0 || ekh_ix_nt != nt || ekh_ix_count != nt->count || ekh_ix_ver != nt->version || ekh_ix_edits != nt->edits) {
    int cap = 0; ekh_ix_n = 0;
    NT_FOREACH_KIND(nt, NK_CallNode, id) {
      int block = nt_ref(nt, id, "block");
      if (block < 0 || nt_kind(nt, block) != NK_BlockNode) continue;
      const char *pn = block_param_name(c, block, 0);
      if (!pn) continue;
      SP_VEC_ENSURE(ekh_ix, cap, ekh_ix_n + 1, 256);
      ekh_ix[ekh_ix_n++] = (EkhCall){ pn, id };
    }
    if (ekh_ix_n > 1) qsort(ekh_ix, (size_t)ekh_ix_n, sizeof *ekh_ix, ekh_call_cmp);
    ekh_ix_nt = nt; ekh_ix_count = nt->count; ekh_ix_ver = nt->version; ekh_ix_edits = nt->edits;
  }
  int lo = 0, hi = ekh_ix_n;
  while (lo < hi) { int m = lo + (hi - lo) / 2; if (strcmp(ekh_ix[m].name, nm) < 0) lo = m + 1; else hi = m; }
  int e = lo;
  while (e < ekh_ix_n && sp_streq(ekh_ix[e].name, nm)) e++;
  *n = e - lo;
  return *n ? ekh_ix + lo : NULL;
}
/* What a boxed key is when it reads the first parameter of an iteration
   block over an Array -- each, map and the others whose lock
   reset_locked_iter_block_params clears -- that nothing writes: such a
   parameter is poly only because its walk's receiver read poly on some round
   (bp_widen never narrows during the fixpoint), and the re-narrow re-derives
   it from the receiver's element type. The key mark is permanent, so taking
   that stale poly pinned the poly-keyed variant for keys the re-narrow types
   as Strings. Answers the element type of a receiver typed by now, TY_POLY
   while a receiver still reads boxed or untyped, and TY_UNKNOWN when `key`
   is no such read. */
static TyKind ekh_locked_iter_param_elem(Compiler *c, int key) {
  const NodeTable *nt = c->nt;
  if (key < 0 || nt_kind(nt, key) != NK_LocalVariableReadNode) return TY_UNKNOWN;
  const char *nm = nt_str(nt, key, "name");
  Scope *ks = comp_scope_of(c, key);
  LocalVar *kl = nm && ks ? scope_local(ks, nm) : NULL;
  if (!kl || kl->type != TY_POLY || !kl->is_block_param || kl->is_param) return TY_UNKNOWN;
  if (ks->body >= 0 && blkp_name_written(c, ks->body, nm)) return TY_UNKNOWN;
  TyKind elem = TY_UNKNOWN;
  int found = 0, open = 0;
  /* (a scan of every call per key read, each fixpoint round, was a twentieth of a large program's compile) */
  int ncall = 0;
  const EkhCall *calls = ekh_calls_named(c, nm, &ncall);
  for (int ci = 0; ci < ncall; ci++) {
    int id = calls[ci].call, block = nt_ref(nt, id, "block");
    const char *pn = calls[ci].name;
    Scope *bs = comp_scope_of(c, block);
    if (!bs || scope_local(bs, pn) != kl) continue;
    /* every block binding this slot has to be such a walk, over one type */
    const char *cn = nt_str(nt, id, "name");
    int recv = nt_ref(nt, id, "receiver");
    if (!cn || !iter_elem_block_method(cn) || is_reduce_alias(cn) ||
        recv < 0)
      return TY_UNKNOWN;
    if (blkp_name_written(c, nt_ref(nt, block, "body"), nm)) return TY_UNKNOWN;
    TyKind rt = infer_type(c, recv);
    if (rt == TY_POLY || rt == TY_POLY_ARRAY || rt == TY_UNKNOWN) { open = 1; continue; }
    if (!ty_is_array(rt)) return TY_UNKNOWN;
    TyKind e = ty_array_elem(rt);
    if (found && e != elem) return TY_UNKNOWN;
    elem = e; found = 1;
  }
  if (open) return TY_POLY;
  return found ? elem : TY_UNKNOWN;
}
/* (set while the class structure is built, ahead of any inference: a write
   of no type yet says nothing then, and the mark it would pin only widens) */
int g_eh_pre_infer = 0;
enum { EKH_DIRECT = 0, EKH_IVAR = 1, EKH_LOCAL = 2 };
typedef struct {
  int recv;
  int arg0;
  int pdef;
  int tlo;
  int tn;
  unsigned char kind;
  unsigned char merging;
  unsigned char has_or;
} EkhSite;
static struct {
  const Compiler *c;
  const NodeTable *nt;
  int count, nscopes, nclasses, nver_entries, node_cap, nconsts;
  unsigned version, const_ver, scope_edit_gen, nscope_rewrites;
  unsigned mixin_gen, scope_ix_gen, cls_shape_gen, cls_path_gen, table_gen, vis_gen;
  unsigned long edits;
  EkhSite *sites;
  int nsites, csites;
  int *tpool;
  int ntpool, ctpool;
} ekh_sc;

/* Pure syntactic classification of a slot write's RHS for ekh_sites_ensure:
   returns the empty HashNode id for a plain `{}` (unwrapping setter calls),
   sets *is_or = 1 if an `OrNode` right arm could match an_or_empty_hash_fallback
   (which depends on infer_type(left) and must be resolved live), else -1. */
static int empty_hash_write_shape(const NodeTable *nt, int v, int *is_or) {
  if (v < 0) return -1;
  NodeKind k = nt_kind(nt, v);
  if (k == NK_HashNode) {
    int en = 0; nt_arr(nt, v, "elements", &en);
    return en == 0 ? v : -1;
  }
  if (k == NK_CallNode && nt_ref(nt, v, "receiver") >= 0 && nt_ref(nt, v, "block") < 0) {
    int an; const int *av = nt_call_args(nt, v, &an);
    if (call_is_setter_assign(nt, v) && an == 1 && av)
      return empty_hash_write_shape(nt, av[0], is_or);
  }
  if (k == NK_OrNode) {
    int r;
    if (vp_one(nt, nt_ref(nt, v, "right"), VPS_NONE | VP_PARENS_ONLY, &r) == VP1_NODE) {
      NodeKind rk = nt_kind(nt, r);
      if (nt_is_hash_kind(rk)) {
        int en = 0; nt_arr(nt, r, "elements", &en);
        if (en == 0) *is_or = 1;
      }
      else if (rk == NK_CallNode) *is_or = 1;
    }
  }
  return -1;
}

typedef struct {
  const char *name;
  int owner;
  int pdef;
  int tlo;
  int tn;
  unsigned char kind;
  unsigned char has_or;
} EkhSlotMemo;

typedef struct {
  EkhSlotMemo *ents;
  int cap;
  int used;
} EkhSlotTab;

static unsigned ekh_slot_hash(unsigned char kind, int owner, const char *name) {
  return sp_strhash(name) ^ ((unsigned)owner * 2654435761u) ^ ((unsigned)kind * 2246822519u);
}

static const EkhSlotMemo *ekh_slot_find(const EkhSlotTab *t, unsigned char kind, int owner, const char *name) {
  if (!t->cap) return NULL;
  unsigned mask = (unsigned)(t->cap - 1);
  unsigned h = ekh_slot_hash(kind, owner, name) & mask;
  while (t->ents[h].name) {
    if (t->ents[h].kind == kind && t->ents[h].owner == owner &&
        sp_streq(t->ents[h].name, name))
      return &t->ents[h];
    h = (h + 1) & mask;
  }
  return NULL;
}

static void ekh_slot_put(EkhSlotTab *t, unsigned char kind, int owner, const char *name,
                         int pdef, int tlo, int tn, unsigned char has_or) {
  if (2 * (t->used + 1) > t->cap) {
    int ocap = t->cap;
    EkhSlotMemo *oents = t->ents;
    t->cap = ocap ? ocap * 2 : 128;
    t->ents = sp_xcalloc((size_t)t->cap, sizeof(*t->ents));
    unsigned mask = (unsigned)(t->cap - 1);
    for (int i = 0; i < ocap; i++) {
      if (!oents[i].name) continue;
      unsigned h = ekh_slot_hash(oents[i].kind, oents[i].owner, oents[i].name) & mask;
      while (t->ents[h].name) h = (h + 1) & mask;
      t->ents[h] = oents[i];
    }
    free(oents);
  }
  unsigned mask = (unsigned)(t->cap - 1);
  unsigned h = ekh_slot_hash(kind, owner, name) & mask;
  while (t->ents[h].name) h = (h + 1) & mask;
  t->ents[h] = (EkhSlotMemo){ name, owner, pdef, tlo, tn, kind, has_or };
  t->used++;
}

static void ekh_sites_ensure(Compiler *c) {
  const NodeTable *nt = c->nt;
  unsigned six_gen = comp_scope_index_gen(), csh_gen = comp_class_shape_gen();
  unsigned cpa_gen = comp_class_path_gen(), tbl_gen = comp_table_gen, vis_gen = comp_vis_gen;
  if (ekh_sc.c == c && ekh_sc.nt == nt && ekh_sc.count == nt->count &&
      ekh_sc.version == nt->version && ekh_sc.edits == nt->edits &&
      ekh_sc.const_ver == nt->const_ver && ekh_sc.nscopes == c->nscopes &&
      ekh_sc.nclasses == c->nclasses && ekh_sc.nver_entries == c->nver_entries &&
      ekh_sc.node_cap == c->node_cap && ekh_sc.nconsts == c->nconsts &&
      ekh_sc.scope_edit_gen == c->scope_edit_gen &&
      ekh_sc.nscope_rewrites == c->nscope_rewrites && ekh_sc.mixin_gen == c->mixin_gen &&
      ekh_sc.scope_ix_gen == six_gen && ekh_sc.cls_shape_gen == csh_gen &&
      ekh_sc.cls_path_gen == cpa_gen && ekh_sc.table_gen == tbl_gen &&
      ekh_sc.vis_gen == vis_gen)
    return;
  ekh_sc.nsites = 0;
  ekh_sc.ntpool = 0;
  /* The `tap` / `then` / `yield_self` block parameters, collected once in
     ascending id order via the call-name index (first match wins). */
  const char *tap_names[4] = { "tap", "then", "yield_self", NULL };
  const char *key_ops[20] = {
    "fetch", "[]", "[]=", "store", "key?", "has_key?", "include?", "member?",
    "dig", "slice", "except", "values_at", "fetch_values", "assoc", "delete",
    "merge!", "update", "replace", NULL
  };
  ANameHash tp_names = { 0 };
  int *tcalls = NULL, ntcalls = an_calls_named_any(c, tap_names, nt->count, &tcalls);
  int *tp_recv = ntcalls > 0 ? sp_xmalloc(sizeof(*tp_recv) * (size_t)ntcalls) : NULL;
  for (int q = 0; q < ntcalls; q++) {
    int tcid = tcalls[q];
    if (nt_kind(nt, tcid) != NK_CallNode) continue;
    int blk = nt_ref(nt, tcid, "block");
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
    const char *pn = block_param_name(c, blk, 0);
    if (!pn || anh_find(&tp_names, pn) >= 0) continue;
    anh_add(&tp_names, pn);
    tp_recv[tp_names.n - 1] = nt_ref(nt, tcid, "receiver");
  }
  free(tcalls);
  int *cands = NULL;
  int ncands = an_calls_named_any(c, key_ops, nt->count, &cands);
  int ccands = ncands;
  const NodeKind iwk[4] = {
    NK_IndexOrWriteNode, NK_IndexAndWriteNode, NK_IndexOperatorWriteNode, NK_IndexTargetNode
  };
  int added_iw = 0;
  for (int ki = 0; ki < 4; ki++) {
    NT_FOREACH_KIND(nt, iwk[ki], wid) {
      SP_VEC_ENSURE(cands, ccands, ncands + 1, 32);
      cands[ncands++] = wid;
      added_iw = 1;
    }
  }
  if (added_iw && ncands > 1) qsort(cands, (size_t)ncands, sizeof(int), sp_int_cmp);
  /* (a key operation on self in a reopened Hash's instance method is one on
     the receiver of each call of the method: those follow the key
     operations, each with the call's receiver in via_recv) */
  int *via_recv = NULL, cvia = 0, nbase = ncands;
  EkhSlotTab slot_memo = { 0 };
  for (int ci_cand = 0; ci_cand < ncands; ci_cand++) {
    int id = cands[ci_cand];
    NodeKind idk = nt_kind(nt, id);
    int is_idx_write = (idk == NK_IndexOrWriteNode || idk == NK_IndexAndWriteNode ||
                        idk == NK_IndexOperatorWriteNode || idk == NK_IndexTargetNode);
    if (idk != NK_CallNode && !is_idx_write) continue;
    int an; const int *av = nt_call_args(nt, id, &an);
    if (an < 1) continue;
    const char *kon = idk == NK_CallNode ? nt_str(nt, id, "name") : NULL;
    int merging = kon && (is_hash_merge_bang(kon) || sp_streq(kon, "replace"));
    if (merging && (nt_ref(nt, id, "block") >= 0 || an != 1 || nt_kind(nt, av[0]) == NK_SplatNode))
      continue;
    int recv = ci_cand >= nbase ? via_recv[ci_cand - nbase] : nt_ref(nt, id, "receiver");
    if (ci_cand < nbase && (recv < 0 || nt_kind(nt, recv) == NK_SelfNode)) {
      Scope *ms = comp_scope_of(c, id);
      int k = ms ? ms->class_id : -1;
      const char *kn = k >= 0 && k < c->nclasses ? class_ruby_name(c, k) : NULL;
      if (ms && ms->def_node >= 0 && ms->name && !ms->is_cmethod && kn && sp_streq(kn, "Hash"))
        for (int q = an_calls_named_first(c, ms->name); q >= 0; q = an_calls_named_next(q)) {
          int qr = nt_ref(nt, q, "receiver");
          if (qr < 0 || nt_kind(nt, qr) == NK_SelfNode) continue;
          SP_VEC_ENSURE(cands, ccands, ncands + 1, 32);
          SP_VEC_ENSURE(via_recv, cvia, ncands + 1 - nbase, 32);
          cands[ncands] = id;
          via_recv[ncands++ - nbase] = qr;
        }
      continue;
    }
    if (recv < 0 || recv >= c->node_cap) continue;
    /* A `tap` / `then` block parameter is another name for the call's own
       receiver, so a key operation through it says the same thing about the
       literal that one written directly on it does. Without this the literal
       kept the String-keyed default and an Array key went into a `const char *`
       slot (#4026). */
    for (int hop = 0; hop < 8 && recv >= 0 && nt_kind(nt, recv) == NK_LocalVariableReadNode; hop++) {
      const char *rn2 = nt_str(nt, recv, "name");
      int ti = rn2 ? anh_find(&tp_names, rn2) : -1;
      if (ti < 0 || tp_recv[ti] < 0) break;
      recv = tp_recv[ti];
    }
    if (recv < 0 || recv >= c->node_cap) continue;
    /* the empty literal a memo holds: `(@@h ||= {})[k]`, or a reader that
       answers one (`def self.h = (@@h ||= {})`, `h[k] = v`) -- a class
       variable's literal has no slot the key sites reach the way an ivar's
       does, and kept the String-keyed default (railties' Annotation
       registers its extensions under Regexp keys) */
    { int lit = ekh_memo_literal(c, recv, 0);
      if (lit >= 0) recv = lit; }
    NodeKind rk = nt_kind(nt, recv);
    int tlo = ekh_sc.ntpool, tn = 0, pdef = -1, has_or = 0;
    unsigned char kind = EKH_DIRECT;
    if (nt_is_hash_kind(rk)) {
      int en = 0; nt_arr(nt, recv, "elements", &en);
      if (en != 0) continue;
      SP_VEC_ENSURE(ekh_sc.tpool, ekh_sc.ctpool, ekh_sc.ntpool + 1, 256);
      ekh_sc.tpool[ekh_sc.ntpool++] = recv;
      tn = 1;
    }
    else if (!nt_is_lvar_or_ivar_read_kind(rk)) {
      int lits[8], nlits = ekh_value_literals(nt, recv, lits, 8);
      if (nlits == 0) continue;
      SP_VEC_ENSURE(ekh_sc.tpool, ekh_sc.ctpool, ekh_sc.ntpool + nlits, 256);
      for (int l = 0; l < nlits; l++) ekh_sc.tpool[ekh_sc.ntpool++] = lits[l];
      tn = nlits;
    }
    else if (rk == NK_InstanceVariableReadNode) {
      kind = EKH_IVAR;
      const char *ivn = nt_str(nt, recv, "name");
      Scope *rs = comp_scope_of(c, recv);
      int rcid = rs ? rs->class_id : -1;
      if (!ivn || rcid < 0) continue;
      const EkhSlotMemo *me = ekh_slot_find(&slot_memo, EKH_IVAR, rcid, ivn);
      if (me) {
        tlo = me->tlo;
        tn = me->tn;
        has_or = me->has_or;
      }
      else {
        for (int r = ivw_shared_first(c, ivn); r >= 0; r = ivw_shared_next(r)) {
          int w = ivw_shared_node(r);
          if (nt_kind(nt, w) != NK_InstanceVariableWriteNode) continue;
          const char *wn = nt_str(nt, w, "name");
          Scope *ws = comp_scope_of(c, w);
          if (!wn || !sp_streq(wn, ivn) || !ws || ws->class_id != rcid) continue;
          int w_or = 0;
          int wv = empty_hash_write_shape(nt, nt_ref(nt, w, "value"), &w_or);
          if (w_or) { has_or = 1; continue; }
          if (wv < 0 || wv >= c->node_cap) continue;
          SP_VEC_ENSURE(ekh_sc.tpool, ekh_sc.ctpool, ekh_sc.ntpool + 1, 256);
          ekh_sc.tpool[ekh_sc.ntpool++] = wv;
        }
        if (has_or) ekh_sc.ntpool = tlo;
        tn = ekh_sc.ntpool - tlo;
        ekh_slot_put(&slot_memo, EKH_IVAR, rcid, ivn, -1, tlo, tn, (unsigned char)has_or);
      }
      if (!has_or && tn == 0) continue;
    }
    else {
      kind = EKH_LOCAL;
      const char *ln = nt_str(nt, recv, "name");
      Scope *sc = comp_scope_of(c, recv);
      if (!ln || !sc) continue;
      int si = (int)(sc - c->scopes);
      const EkhSlotMemo *me = ekh_slot_find(&slot_memo, EKH_LOCAL, si, ln);
      if (me) {
        pdef = me->pdef;
        tlo = me->tlo;
        tn = me->tn;
        has_or = me->has_or;
      }
      else {
        int is_param = 0;
        for (int pi = 0; pi < sc->nparams; pi++) {
          if (!sc->pnames[pi] || !sp_streq(sc->pnames[pi], ln)) continue;
          is_param = 1;
          int dn = sc->pdefault[pi];
          if (dn >= 0 && dn < c->node_cap && nt_is_hash_kind(nt_kind(nt, dn))) {
            int den = 0; nt_arr(nt, dn, "elements", &den);
            if (den == 0) pdef = dn;
          }
          break;
        }
        int nw_plain = 0, non_empty = 0;
        for (int w = comp_lvw_first_valued(c, si, ln); w >= 0; w = comp_lvw_next_valued(c, w, si, ln)) {
          if (nt_kind(nt, w) != NK_LocalVariableWriteNode) continue;
          int w_or = 0;
          int wv = empty_hash_write_shape(nt, nt_ref(nt, w, "value"), &w_or);
          if (w_or) { has_or = 1; continue; }
          if (wv < 0) { non_empty = 1; break; }
          nw_plain = 1;
          if (wv < c->node_cap) {
            SP_VEC_ENSURE(ekh_sc.tpool, ekh_sc.ctpool, ekh_sc.ntpool + 1, 256);
            ekh_sc.tpool[ekh_sc.ntpool++] = wv;
          }
        }
        if (non_empty) {
          has_or = 0;
          ekh_sc.ntpool = tlo;
          if (!is_param) {
            int srcs[32], ns = hash_literal_sources(c, recv, srcs, 32);
            for (int q = 0; q < ns; q++) {
              int en = 0; nt_arr(nt, srcs[q], "elements", &en);
              if (en != 0 || srcs[q] >= c->node_cap) continue;
              SP_VEC_ENSURE(ekh_sc.tpool, ekh_sc.ctpool, ekh_sc.ntpool + 1, 256);
              ekh_sc.tpool[ekh_sc.ntpool++] = srcs[q];
            }
          }
        }
        else if (has_or) {
          ekh_sc.ntpool = tlo;
        }
        else if (!nw_plain && !is_param) {
          int srcs[32], ns = hash_literal_sources(c, recv, srcs, 32);
          for (int q = 0; q < ns; q++) {
            int en = 0; nt_arr(nt, srcs[q], "elements", &en);
            if (en != 0 || srcs[q] >= c->node_cap) continue;
            SP_VEC_ENSURE(ekh_sc.tpool, ekh_sc.ctpool, ekh_sc.ntpool + 1, 256);
            ekh_sc.tpool[ekh_sc.ntpool++] = srcs[q];
          }
        }
        tn = ekh_sc.ntpool - tlo;
        ekh_slot_put(&slot_memo, EKH_LOCAL, si, ln, pdef, tlo, tn, (unsigned char)has_or);
      }
      if (pdef < 0 && !has_or && tn == 0) continue;
    }
    SP_VEC_ENSURE(ekh_sc.sites, ekh_sc.csites, ekh_sc.nsites + 1, 128);
    ekh_sc.sites[ekh_sc.nsites++] = (EkhSite){
      recv, av[0], pdef, tlo, tn, kind, (unsigned char)merging, (unsigned char)has_or
    };
  }
  free(slot_memo.ents);
  free(cands); free(via_recv);
  anh_free(&tp_names);
  free(tp_recv);
  ekh_sc.c = c; ekh_sc.nt = nt;
  ekh_sc.count = nt->count; ekh_sc.version = nt->version; ekh_sc.edits = nt->edits;
  ekh_sc.const_ver = nt->const_ver; ekh_sc.nscopes = c->nscopes;
  ekh_sc.nclasses = c->nclasses; ekh_sc.nver_entries = c->nver_entries;
  ekh_sc.node_cap = c->node_cap; ekh_sc.nconsts = c->nconsts;
  ekh_sc.scope_edit_gen = c->scope_edit_gen; ekh_sc.nscope_rewrites = c->nscope_rewrites;
  ekh_sc.mixin_gen = c->mixin_gen; ekh_sc.scope_ix_gen = six_gen;
  ekh_sc.cls_shape_gen = csh_gen; ekh_sc.cls_path_gen = comp_class_path_gen();
  ekh_sc.table_gen = tbl_gen; ekh_sc.vis_gen = vis_gen;
}

int mark_empty_hash_key_ctx(Compiler *c) {
  int changed = 0;
  if (!c->hash_want) return 0;
  const NodeTable *nt = c->nt;
  ekh_sites_ensure(c);
  int *dyn_t = NULL, dyn_cap = 0;
  for (int si = 0; si < ekh_sc.nsites; si++) {
    const EkhSite *s = &ekh_sc.sites[si];
    int recv = s->recv, arg0 = s->arg0;
    const int *targs = s->tn ? ekh_sc.tpool + s->tlo : NULL;
    int tn = s->tn;
    if (s->has_or) {
      int dn = 0;
      if (s->kind == EKH_IVAR) {
        const char *ivn = nt_str(nt, recv, "name");
        Scope *rs = comp_scope_of(c, recv);
        int rcid = rs ? rs->class_id : -1;
        if (ivn && rcid >= 0) {
          for (int r = ivw_shared_first(c, ivn); r >= 0; r = ivw_shared_next(r)) {
            int w = ivw_shared_node(r);
            if (nt_kind(nt, w) != NK_InstanceVariableWriteNode) continue;
            const char *wn = nt_str(nt, w, "name");
            Scope *ws = comp_scope_of(c, w);
            if (!wn || !sp_streq(wn, ivn) || !ws || ws->class_id != rcid) continue;
            int wv = empty_hash_write_lit(c, nt_ref(nt, w, "value"));
            if (wv < 0 || wv >= c->node_cap) continue;
            SP_VEC_ENSURE(dyn_t, dyn_cap, dn + 1, 32);
            dyn_t[dn++] = wv;
          }
        }
      }
      else {
        const char *ln = nt_str(nt, recv, "name");
        Scope *sc = comp_scope_of(c, recv);
        if (ln && sc) {
          int lsi = (int)(sc - c->scopes), all_empty = 0;
          for (int w = comp_lvw_first_valued(c, lsi, ln); w >= 0; w = comp_lvw_next_valued(c, w, lsi, ln)) {
            if (nt_kind(nt, w) != NK_LocalVariableWriteNode) continue;
            int wv = empty_hash_write_lit(c, nt_ref(nt, w, "value"));
            if (wv < 0) { all_empty = 0; dn = 0; break; }
            all_empty = 1;
            if (wv < c->node_cap) {
              SP_VEC_ENSURE(dyn_t, dyn_cap, dn + 1, 32);
              dyn_t[dn++] = wv;
            }
          }
          int is_param = 0;
          for (int pi = 0; pi < sc->nparams && !is_param; pi++)
            is_param = sc->pnames[pi] && sp_streq(sc->pnames[pi], ln);
          if (!all_empty && !is_param) {
            int srcs[32], ns = hash_literal_sources(c, recv, srcs, 32);
            for (int q = 0; q < ns; q++) {
              int en = 0; nt_arr(nt, srcs[q], "elements", &en);
              if (en != 0 || srcs[q] >= c->node_cap) continue;
              SP_VEC_ENSURE(dyn_t, dyn_cap, dn + 1, 32);
              dyn_t[dn++] = srcs[q];
            }
          }
        }
      }
      targs = dyn_t;
      tn = dn;
    }
    int any_open = 0, any_nonpoly = 0, any_nonstr = 0, any_nonsym = 0, pdef_open = 0;
    if (s->kind == EKH_DIRECT) {
      for (int l = 0; l < tn; l++) {
        int lit = targs[l];
        if (lit < c->node_cap && !ty_is_hash(c->hash_want[lit])) { any_open = 1; break; }
      }
      if (!any_open) continue;
    }
    else if (s->kind == EKH_IVAR) {
      for (int l = 0; l < tn; l++) {
        int wv = targs[l];
        if (wv >= c->node_cap) continue;
        TyKind cur = c->hash_want[wv];
        if (cur == TY_POLY_POLY_HASH) continue;
        any_nonpoly = 1;
        if (!ty_is_hash(cur)) any_open = 1;
      }
      if (!any_nonpoly) continue;
    }
    else {
      pdef_open = s->pdef >= 0 && s->pdef < c->node_cap && !ty_is_hash(c->hash_want[s->pdef]);
      for (int l = 0; l < tn; l++) {
        int wv = targs[l];
        if (wv >= c->node_cap) continue;
        TyKind cur = c->hash_want[wv];
        if (cur == TY_POLY_POLY_HASH) continue;
        any_nonpoly = 1;
        if (!ty_is_hash(cur)) any_open = any_nonstr = any_nonsym = 1;
        else {
          TyKind ck = ty_hash_key(cur);
          if (ck != TY_STRING) any_nonstr = 1;
          if (ck != TY_SYMBOL) any_nonsym = 1;
        }
      }
      if (!pdef_open && !any_nonpoly) continue;
    }
    TyKind kt = infer_type(c, arg0);
    /* merge! / update / replace of another Hash store its keys and values:
       the key context is its keys' (a boxed Hash's, of any kind, the
       poly-keyed variant's), and its values join the stores' below */
    int merging = s->merging;
    TyKind mval = TY_UNKNOWN;
    if (merging) {
      if (kt == TY_POLY) mval = TY_POLY;
      else if (ty_is_hash(kt)) { mval = ty_hash_val(kt); kt = ty_hash_key(kt); }
      else continue;
    }
    /* (a walk's parameter locked poly by a transient receiver keys the
       element type it re-narrows to; while its receiver is open, wait) */
    if (kt == TY_POLY && !merging) {
      TyKind ek = ekh_locked_iter_param_elem(c, arg0);
      if (ek == TY_POLY) continue;
      if (ek != TY_UNKNOWN) kt = ek;
    }
    TyKind want = TY_UNKNOWN;
    switch (kt) {
    case TY_SYMBOL:
      if (s->kind == EKH_IVAR && !any_open) continue;
      if (s->kind == EKH_LOCAL && !pdef_open && !any_nonsym) continue;
      want = TY_SYM_POLY_HASH;
      break;
    case TY_STRING: {
      if (s->kind == EKH_IVAR && !any_open) continue;
      if (s->kind == EKH_LOCAL && !pdef_open && !any_nonstr) continue;
      /* The key operations this pass keys off (`key?`, `[]`, `fetch`, `dig`)
         say what the KEY is and nothing about the value, so the poly-valued
         variant was the only answer available here. But the slot's own
         `h[k] = v` writes do say, and this mark is permanent -- the variant
         only ever widens afterwards, so pinning poly loses a concrete value
         type that is right there. Read the writes; if they exist but have no
         type yet, wait rather than guess (see g_infer_optimistic). */
      int nw = 0;
      TyKind wv = aset_value_type_ex(c, recv, &nw);
      if (nw > 0 && wv == TY_UNKNOWN && (g_infer_optimistic || g_eh_pre_infer)) continue;
      if (merging) wv = nw > 0 ? ty_unify(wv, mval) : mval;
      /* The default is a value the hash answers, so it is part of the value
         type: `Hash.new("none")` written with Integers widens to a poly value
         that carries the default boxed, instead of casting the string into
         the Integer constructor and stopping the C build. Same rule the global
         and constant slots apply. */
      { int dn = recv_hash_new_default_arg(c, recv);
        if (dn >= 0) wv = ty_unify(wv, hash_default_value_ty(c, dn)); }
      want = (wv == TY_INT || wv == TY_STRING) ? ty_hash_of(TY_STRING, wv)
                                               : TY_STR_POLY_HASH;
      break;
    }
    case TY_INT: {
      /* The same argument the String branch makes: this mark is permanent and
         only ever widens, so pinning the boxed variant throws away a value type
         the slot's own `h[k] = v` writes state right there. `[]=` joined this
         rule's name list in 9309c09f, which is when an Int-keyed literal first
         started reaching it, and every hash built only by writes lost its typed
         representation from then on. There is no Int->poly variant, so a value
         that is neither Int nor String still takes the boxed one. */
      int nw = 0;
      TyKind wv = aset_value_type_ex(c, recv, &nw);
      if (nw > 0 && wv == TY_UNKNOWN && (g_infer_optimistic || g_eh_pre_infer)) continue;
      if (merging) wv = nw > 0 ? ty_unify(wv, mval) : mval;
      /* The default is a value the hash answers, so it is part of the value
         type: `Hash.new("none")` written with Integers widens to a poly value
         that carries the default boxed, instead of casting the string into
         the Integer constructor and stopping the C build. Same rule the global
         and constant slots apply. */
      { int dn = recv_hash_new_default_arg(c, recv);
        if (dn >= 0) wv = ty_unify(wv, hash_default_value_ty(c, dn)); }
      want = (wv == TY_INT || wv == TY_STRING) ? ty_hash_of(TY_INT, wv)
                                               : TY_POLY_POLY_HASH;
      break;
    }
    /* a boxed key (one call site passes a String, another an Integer) is only
       representable by the poly-keyed variant; the StrPolyHash default would
       hand the boxed value to a const char * slot and segfault */
    case TY_POLY: want = TY_POLY_POLY_HASH; break;
    /* Every other KNOWN key kind -- an Array, a Float, a user object -- has no
       keyed variant of its own either, so the poly-keyed one is the only
       representation that holds it. Falling through here left the literal at
       the StrPolyHash default and put the key straight into a const char *
       slot, which the C compiler reported against generated code (#4000).
       TY_UNKNOWN still falls through: the key is not settled yet. */
    default:
      if (!ty_is_unknown_or_void(kt)) want = TY_POLY_POLY_HASH;
      /* An empty container LITERAL as the key infers no kind at all, but it is
         still a pointer at emit time (a bare `[]` lowers to an array), so it
         needs the same widening -- the unresolved kind is what let `{}.fetch []`
         through to the C compiler. */
      else if (kt == TY_UNKNOWN &&
               (nt_kind(nt, arg0) == NK_ArrayNode || nt_kind(nt, arg0) == NK_HashNode))
        want = TY_POLY_POLY_HASH;
      break;
    }
    if (!ty_is_hash(want)) continue;
    if (s->kind == EKH_DIRECT) {
      for (int l = 0; l < tn; l++) {
        int lit = targs[l];
        if (lit >= c->node_cap) continue;
        if (c->hash_want[lit] != want) { comp_set_hash_want(c, lit, want); changed = 1; }
        /* A KEY operation is stronger evidence than the bare-receiver default:
           the literal was marked as one when it reached a block-taking method
           (`{}.tap { |h| h[k] }`), and that mark answers STR_POLY ahead of the
           want below, so an Array key still went into a const char * slot
           (#4026). */
        if (c->empty_hash_recv && c->empty_hash_recv[lit] &&
            want != TY_STR_POLY_HASH) { comp_set_empty_hash_recv(c, lit, 0); changed = 1; }
      }
      continue;
    }
    if (s->kind == EKH_IVAR) {
      for (int l = 0; l < tn; l++) {
        int wv = targs[l];
        if (wv >= c->node_cap) continue;
        /* An earlier context won -- unless THIS one is the poly-keyed variant.
           The key sites can disagree (`@h[k] = v` where k is a block param of
           a poly iteration reads as poly on one round and as the default
           literal's own symbol kind on another), and the poly-keyed hash is
           the only representation that holds both. Taking whichever landed
           first left `@units = {}` symbol-keyed while the writes carried
           String keys, and every one of them was dropped (#4041). */
        if (ty_is_hash(c->hash_want[wv]) &&
            (want != TY_POLY_POLY_HASH || c->hash_want[wv] == TY_POLY_POLY_HASH))
          continue;
        if (c->hash_want[wv] == want) continue;
        comp_set_hash_want(c, wv, want);
        changed = 1;
      }
      continue;
    }
    if (pdef_open) {
      comp_set_hash_want(c, s->pdef, want);
      changed = 1;
    }
    for (int l = 0; l < tn; l++) {
      int wv = targs[l];
      if (wv >= c->node_cap) continue;
      TyKind nw = hash_want_join(c->hash_want[wv], want);
      if (nw != c->hash_want[wv]) { comp_set_hash_want(c, wv, nw); changed = 1; }
    }
  }
  free(dyn_t);
  return changed;
}
/* A container that holds one hash is written with keys of more than one class
   across its sites: `@c = {1 => 2}` in initialize and `@c["x"] = "y"` in
   another method, or `@c = {}` with `put(1, 2)` storing through a parameter
   and `@c[:k] = 2` elsewhere. Each literal took its variant from its own keys
   or from the first key site the key context reached, so the other class's
   store went into a hash that cannot hold it: dropped, stored under a
   mistyped key, or refused at run time. mark_mixed_key_hash_locals answers
   this for locals whose keys are literals, before the fixpoint; this pass
   reads the keys' inferred types, so it runs inside it, and covers ivars,
   class variables and globals too. More than one key class, counting the
   literal's own keys, takes the poly-keyed variant, the only one that holds
   them all. So does a literal typed by its values (`{"a" => "b"}` is
   String-valued) that another site stores a value of another class into.
   The mark only ever widens. */
typedef struct { int kind; int cls; const Scope *sc; const char *nm; unsigned kbits, vbits; } HashKeySlot;
static unsigned hash_key_class_bit(TyKind kt) {
  if (ty_is_unknown_or_void(kt)) return 0;
  if (ty_is_string(kt)) return 1u;
  if (kt == TY_SYMBOL) return 2u;
  if (kt == TY_INT) return 4u;
  return 8u;
}
/* A boxed value is exempt: the typed setter converts it at run time (#651). */
static unsigned hash_value_class_bit(TyKind vt) {
  if (vt == TY_UNKNOWN || vt == TY_VOID || vt == TY_POLY) return 0;
  if (ty_is_string(vt)) return 1u;
  if (vt == TY_INT) return 4u;
  return 8u;
}
/* The container a receiver or write node names: 0 ivar, 1 class variable
   (both by class), 2 global, 3 local (by scope). -1 for anything else. */
static int hash_key_slot_of(Compiler *c, int id, HashKeySlot *out) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, id);
  int kind = -1;
  switch (k) {
    case NK_InstanceVariableReadNode: case NK_InstanceVariableWriteNode:
    case NK_InstanceVariableOrWriteNode: kind = 0; break;
    case NK_ClassVariableReadNode: case NK_ClassVariableWriteNode:
    case NK_ClassVariableOrWriteNode: kind = 1; break;
    case NK_GlobalVariableReadNode: case NK_GlobalVariableWriteNode:
    case NK_GlobalVariableOrWriteNode: kind = 2; break;
    case NK_LocalVariableReadNode: case NK_LocalVariableWriteNode:
    case NK_LocalVariableOrWriteNode: kind = 3; break;
    default: return -1;
  }
  const char *nm = nt_str(nt, id, "name");
  Scope *s = comp_scope_of(c, id);
  if (!nm || !s) return -1;
  out->kind = kind; out->nm = nm; out->kbits = out->vbits = 0; out->cls = -1; out->sc = NULL;
  if (kind == 3) out->sc = s;
  else if (kind == 0) {
    out->cls = s->class_id >= 0 ? s->class_id : c->toplevel_class;
    if (out->cls < 0) return -1;
    if (class_ivar_pinned(&c->classes[out->cls], nm)) return -1;   /* --rbs seed */
  }
  else if (kind == 1) {
    /* A class body's `@@c = {...}` sits in scope 0, outside its class: its
       class is the one the body's code looks it up from, as
       infer_cvar_types registers it (none at main's top level). */
    out->cls = holder_cvar_class_in_body(c, id);
    if (out->cls < 0) return -1;
  }
  return kind;
}
static int hash_key_class_under(Compiler *c, int sub, int sup) {
  for (int d = 0; sub >= 0 && d < 64; d++, sub = c->classes[sub].parent)
    if (sub == sup) return 1;
  return 0;
}
/* The same container; an ivar or class variable is also the one a subclass's
   methods write (`@c = {}` in the parent's initialize, `@c[k] = v` in the
   child). */
static int hash_key_slot_same(Compiler *c, const HashKeySlot *a, const HashKeySlot *b, int related) {
  if (a->kind != b->kind || a->sc != b->sc || !sp_streq(a->nm, b->nm)) return 0;
  if (a->cls == b->cls) return 1;
  return related && (hash_key_class_under(c, a->cls, b->cls) || hash_key_class_under(c, b->cls, a->cls));
}
/* Can the method this call sits in run? Reachability is settled before a
   `send(:m)` is rewritten to the call it is, so a method it leaves out still
   runs when its name is written anywhere: called, or a Symbol or a String.
   One nothing names is not emitted. Call names come from the call-name index;
   `written` holds Symbol and String names, gathered lazily once per pass. */
static int hash_key_call_can_run(Compiler *c, int id, ANameHash *written, int *written_built) {
  const NodeTable *nt = c->nt;
  const Scope *s = comp_scope_of(c, id);
  if (s->reachable || !s->name) return 1;
  if (an_calls_named_first(c, s->name) >= 0) return 1;
  if (!*written_built) {
    *written_built = 1;
    NT_FOREACH_KIND(nt, NK_SymbolNode, q) {
      const char *nm = nt_str(nt, q, "value");
      if (nm && !anh_has(written, nm)) anh_add(written, nm);
    }
    NT_FOREACH_KIND(nt, NK_StringNode, q) {
      const char *nm = nt_str(nt, q, "content");
      if (!nm) nm = nt_str(nt, q, "unescaped");
      if (nm && !anh_has(written, nm)) anh_add(written, nm);
    }
  }
  return anh_has(written, s->name);
}
/* HashKeySlot index keyed by (kind, sc, nm) — the exact prefix required by
   hash_key_slot_same for both exact (related=0) and inheritance-related
   (related=1) matches. */
typedef struct {
  HashKeySlot *v;
  int *next;
  int *head;
  int n, cap, nb;
  unsigned kind_mask;
} HashKeySlotMap;
static unsigned hks_hash(const HashKeySlot *s) {
  unsigned h = (2166136261u ^ (unsigned)s->kind) * 16777619u;
  uint64_t p = (uint64_t)(uintptr_t)s->sc;
  h = (h ^ (unsigned)p ^ (unsigned)(p >> 32)) * 16777619u;
  for (const unsigned char *q = (const unsigned char *)s->nm; *q; q++)
    h = (h ^ *q) * 16777619u;
  return h;
}
static int hks_head(const HashKeySlotMap *m, const HashKeySlot *s) {
  return m->nb ? m->head[hks_hash(s) & (unsigned)(m->nb - 1)] : -1;
}
static void hks_rehash(HashKeySlotMap *m, int nb) {
  free(m->head);
  m->head = sp_xmalloc(sizeof(int) * (size_t)nb);
  for (int i = 0; i < nb; i++) m->head[i] = -1;
  m->nb = nb;
  unsigned mask = (unsigned)(nb - 1);
  for (int i = 0; i < m->n; i++) {
    unsigned b = hks_hash(&m->v[i]) & mask;
    m->next[i] = m->head[b];
    m->head[b] = i;
  }
}
static int hks_has_key(const HashKeySlotMap *m, const HashKeySlot *hs) {
  if (!(m->kind_mask & (1u << (unsigned)hs->kind))) return 0;
  for (int q = hks_head(m, hs); q >= 0; q = m->next[q])
    if (m->v[q].kind == hs->kind && m->v[q].sc == hs->sc && sp_streq(m->v[q].nm, hs->nm))
      return 1;
  return 0;
}
static void hks_add(HashKeySlotMap *m, const HashKeySlot *hs, unsigned kb, unsigned vb) {
  unsigned h = hks_hash(hs);
  if (m->nb) {
    for (int q = m->head[h & (unsigned)(m->nb - 1)]; q >= 0; q = m->next[q]) {
      const HashKeySlot *e = &m->v[q];
      if (e->kind == hs->kind && e->cls == hs->cls && e->sc == hs->sc && sp_streq(e->nm, hs->nm)) {
        m->v[q].kbits |= kb;
        m->v[q].vbits |= vb;
        return;
      }
    }
  }
  if (m->n >= m->cap) {
    int ncap = m->cap ? m->cap * 2 : 32;
    m->v = sp_xrealloc(m->v, sizeof(*m->v) * (size_t)ncap);
    m->next = sp_xrealloc(m->next, sizeof(*m->next) * (size_t)ncap);
    m->cap = ncap;
  }
  int f = m->n++;
  m->v[f] = *hs;
  m->v[f].kbits = kb;
  m->v[f].vbits = vb;
  m->kind_mask |= 1u << (unsigned)hs->kind;
  if (!m->nb || m->n * 2 > m->nb) hks_rehash(m, m->nb ? m->nb * 2 : 64);
  else {
    unsigned b = h & (unsigned)(m->nb - 1);
    m->next[f] = m->head[b];
    m->head[b] = f;
  }
}
static void hks_add_key(HashKeySlotMap *m, const HashKeySlot *hs) {
  HashKeySlot k = *hs;
  k.cls = -1;
  hks_add(m, &k, 0, 0);
}
static void hks_free(HashKeySlotMap *m) {
  free(m->v);
  free(m->next);
  free(m->head);
}
static int is_hash_new_call(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int hr = nt_ref(nt, id, "receiver");
  if (hr < 0 || nt_kind(nt, hr) != NK_ConstantReadNode) return 0;
  const char *cn = nt_str(nt, id, "name");
  if (!cn || !sp_streq(cn, "new")) return 0;
  const char *kn = key_name(c, hr);
  return kn && sp_streq(kn, "Hash");
}
static void hash_key_record_store(Compiler *c, int id, int is_call, int is_upd, int is_dflt,
                                  int is_op_write, const HashKeySlotMap *cand_keys,
                                  HashKeySlotMap *sm, ANameHash *written, int *written_built) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return;
  HashKeySlot hs;
  if (hash_key_slot_of(c, recv, &hs) < 0 || !hks_has_key(cand_keys, &hs)) return;
  int an; const int *av = nt_call_args(nt, id, &an);
  if (!av || (!is_upd && an != (is_call && !is_dflt ? 2 : 1))) return;
  unsigned kb = 0, vb = 0;
  if (is_dflt) {
    /* `h.default = v`: a value the hash answers for a missing key, so
       the value evidence a store is, under the key class it has. A nil
       literal is none: a typed hash keeps it in its values' slot, as
       the nil a missing key already answers. */
    if (nt_kind(nt, av[0]) == NK_NilNode) return;
    kb = hash_key_class_bit(ty_hash_key(infer_type(c, recv)));
    if (!kb) return;
    vb = hash_value_class_bit(infer_type(c, av[0]));
  }
  else if (is_upd) {
    /* `h.update("e" => 1.5)` stores each pair of the merged literals,
       as `h["e"] = 1.5` would */
    for (int q = 0; q < an; q++) {
      NodeKind ak = nt_kind(nt, av[q]);
      if (!nt_is_hash_kind(ak)) {
        /* A Hash that is not written out here (`h.update(opts)`) stores
           its pairs too, and a Symbol-keyed one says so by its variant.
           The other key classes stay with the usage fold, which widens
           a local for them and leaves it as it is for a Symbol key
           (fold_container_evidence). A call in a method that cannot run
           widens nothing. */
        if (ty_hash_key(infer_type(c, av[q])) == TY_SYMBOL &&
            infer_type(c, recv) != TY_POLY_POLY_HASH &&
            hash_key_call_can_run(c, id, written, written_built))
          kb |= hash_key_class_bit(TY_SYMBOL);
        continue;
      }
      int en = 0; const int *els = nt_arr(nt, av[q], "elements", &en);
      for (int e = 0; e < en; e++) {
        if (nt_kind(nt, els[e]) != NK_AssocNode) continue;
        kb |= hash_key_class_bit(infer_type(c, nt_ref(nt, els[e], "key")));
        vb |= hash_value_class_bit(infer_type(c, nt_ref(nt, els[e], "value")));
      }
    }
    if (!kb) return;
    /* and the conflict block's value under a colliding key */
    vb |= hash_value_class_bit(hash_merge_block_value_ty(c, id));
  }
  else {
    kb = hash_key_class_bit(infer_type(c, av[0]));
    if (!kb) return;
    /* `h[k] op= v` stores the operator's result, which the key's own reads
       decide; only a plain store and `||=` / `&&=` name the value. */
    int vnode = is_call ? av[1] : is_op_write ? -1 : nt_ref(nt, id, "value");
    TyKind vt = vnode >= 0 ? infer_type(c, vnode) : TY_UNKNOWN;
    vb = hash_value_class_bit(vt);
    /* A boxed parameter of the storing method is boxed because its
       callers pass values of more than one class: the typed setter cannot
       convert them all. */
    if (!vb && vt == TY_POLY &&
        unassigned_param_read(c, comp_scope_of(c, vnode), vnode) >= 0)
      vb = 8u;
  }
  hks_add(sm, &hs, kb, vb);
}
int widen_mixed_key_hash_slots(Compiler *c) {
  if (!c->hash_want) return 0;
  const NodeTable *nt = c->nt;
  typedef struct { int val; HashKeySlot hs; int is_or; } HashKeyCand;
  HashKeyCand *cands = NULL;
  int nc = 0, ccap = 0;
  typedef struct { int val; HashKeySlot hs; } HashKeyLit;
  HashKeyLit *lits = NULL;
  int nl = 0, lcap = 0;
  HashKeySlotMap cand_keys = { 0 };
  static const NodeKind vkinds[] = {
    NK_InstanceVariableWriteNode, NK_InstanceVariableOrWriteNode,
    NK_ClassVariableWriteNode, NK_ClassVariableOrWriteNode,
    NK_GlobalVariableWriteNode, NK_GlobalVariableOrWriteNode,
    NK_LocalVariableWriteNode, NK_LocalVariableOrWriteNode };
  /* Scan hash-valued writes once to find which (kind, sc, nm) containers hold
     an unwidened hash literal / Hash.new / nil-fallback hash. Stores to any
     other container (arrays, strings, parameters, already-widened hashes)
     cannot widen any candidate and skip all type inference. */
  for (size_t vk = 0; vk < sizeof(vkinds) / sizeof(vkinds[0]); vk++) {
    NT_FOREACH_KIND(nt, vkinds[vk], id) {
      int val = nt_ref(nt, id, "value");
      if (val < 0) continue;
      NodeKind vkd = nt_kind(nt, val);
      if (vkd == NK_HashNode) {
        int en = 0;
        (void)nt_arr(nt, val, "elements", &en);
        int is_cand = val < c->node_cap && c->hash_want[val] != TY_POLY_POLY_HASH;
        if (!is_cand && en <= 0) continue;
        HashKeySlot hs;
        if (hash_key_slot_of(c, id, &hs) < 0) continue;
        if (en > 0) {
          lits = an_grow(lits, nl, &lcap, sizeof(*lits));
          lits[nl++] = (HashKeyLit){ val, hs };
        }
        if (!is_cand) continue;
        cands = an_grow(cands, nc, &ccap, sizeof(*cands));
        cands[nc++] = (HashKeyCand){ val, hs, 0 };
        hks_add_key(&cand_keys, &hs);
        continue;
      }
      if (vkd == NK_CallNode) {
        if (val >= c->node_cap || c->hash_want[val] == TY_POLY_POLY_HASH ||
            !is_hash_new_call(c, val)) continue;
      }
      else if (vkd == NK_OrNode) {
        /* Cheap structural pre-check matching an_or_empty_hash_fallback; the
           type check on the left arm stays in the widening loop below. */
        int r;
        if (vp_one(nt, nt_ref(nt, val, "right"), VPS_NONE | VP_PARENS_ONLY, &r) != VP1_NODE) continue;
        if (r < 0 || r >= c->node_cap || c->hash_want[r] == TY_POLY_POLY_HASH) continue;
        NodeKind rk = nt_kind(nt, r);
        if (rk == NK_HashNode) {
          int en = 0;
          (void)nt_arr(nt, r, "elements", &en);
          if (en != 0) continue;
        }
        else if (rk == NK_CallNode) {
          if (!is_hash_new_call(c, r)) continue;
        }
        else continue;
      }
      else continue;
      HashKeySlot hs;
      if (hash_key_slot_of(c, id, &hs) < 0) continue;
      cands = an_grow(cands, nc, &ccap, sizeof(*cands));
      cands[nc++] = (HashKeyCand){ val, hs, vkd == NK_OrNode };
      hks_add_key(&cand_keys, &hs);
    }
  }
  if (!nc) {
    free(cands);
    free(lits);
    hks_free(&cand_keys);
    return 0;
  }
  HashKeySlotMap sm = { 0 };
  ANameHash written = { 0 };
  int written_built = 0;
  /* Snapshot matching calls before calling infer_type (which may rename
     aliased CallNodes or query an_calls_named_first). Matches is_store_alias /
     is_hash_merge_bang / is_hash_default_setter. */
  static const char *const call_names[] = { "[]=", "store", "merge!", "update", "default=", NULL };
  int *calls = NULL;
  int ncalls = an_calls_named_any(c, call_names, nt->count, &calls);
  for (int i = 0; i < ncalls; i++) {
    int id = calls[i];
    const char *nm = nt_str(nt, id, "name");
    if (!nm) continue;
    int is_upd = is_hash_merge_bang(nm);
    int is_dflt = is_hash_default_setter(nm);
    if (!is_upd && !is_dflt && !is_store_alias(nm)) continue;
    hash_key_record_store(c, id, 1, is_upd, is_dflt, 0, &cand_keys, &sm, &written, &written_built);
  }
  free(calls);
  static const NodeKind wkinds[] = {
    NK_IndexOrWriteNode, NK_IndexAndWriteNode, NK_IndexOperatorWriteNode };
  for (size_t wk = 0; wk < sizeof(wkinds) / sizeof(wkinds[0]); wk++) {
    int is_op_write = wkinds[wk] == NK_IndexOperatorWriteNode;
    NT_FOREACH_KIND(nt, wkinds[wk], id)
      hash_key_record_store(c, id, 0, 0, 0, is_op_write, &cand_keys, &sm, &written, &written_built);
  }
  /* A slot's keys include those of every literal assigned to it: with
     `@c = {1 => 2}`, `@c = {}` and `@c["x"] = 3`, the empty literal has to
     widen too, or the two literals' variants unify to a plain boxed value
     rather than the poly-keyed hash. */
  for (int i = 0; sm.n > 0 && i < nl; i++) {
    const HashKeySlot *hs = &lits[i].hs;
    int first = -1;
    for (int q = hks_head(&sm, hs); q >= 0; q = sm.next[q])
      if (hash_key_slot_same(c, &sm.v[q], hs, 1)) { first = q; break; }
    if (first < 0) continue;
    int en = 0; const int *els = nt_arr(nt, lits[i].val, "elements", &en);
    unsigned lb = 0;
    for (int e = 0; e < en; e++) {
      if (nt_kind(nt, els[e]) != NK_AssocNode) { lb = 0; break; }
      unsigned b = hash_key_class_bit(infer_type(c, nt_ref(nt, els[e], "key")));
      if (!b) { lb = 0; break; }
      lb |= b;
    }
    if (!lb) continue;
    for (int q = first; q >= 0; q = sm.next[q])
      if (hash_key_slot_same(c, &sm.v[q], hs, 1)) sm.v[q].kbits |= lb;
  }
  int changed = 0;
  for (int i = 0; sm.n > 0 && i < nc; i++) {
    int val = cands[i].val;
    if (cands[i].is_or) {
      val = an_or_empty_hash_fallback(c, val);
      if (val < 0 || val >= c->node_cap || c->hash_want[val] == TY_POLY_POLY_HASH) continue;
    }
    else if (c->hash_want[val] == TY_POLY_POLY_HASH) continue;
    HashKeySlot hs = cands[i].hs;
    unsigned kmask = 0, vmask = 0;
    for (int q = hks_head(&sm, &hs); q >= 0; q = sm.next[q])
      if (hash_key_slot_same(c, &sm.v[q], &hs, 1)) { kmask |= sm.v[q].kbits; vmask |= sm.v[q].vbits; }
    if (!kmask) continue;
    NodeKind vkd = nt_kind(nt, val);
    int en = 0; const int *els = vkd == NK_HashNode ? nt_arr(nt, val, "elements", &en) : NULL;
    for (int e = 0; e < en && kmask; e++) {
      if (nt_kind(nt, els[e]) != NK_AssocNode) { kmask = 0; break; }
      unsigned b = hash_key_class_bit(infer_type(c, nt_ref(nt, els[e], "key")));
      if (!b) { kmask = 0; break; }
      kmask |= b;
    }
    if (!kmask) continue;
    int widen = (kmask & (kmask - 1)) != 0;
    /* A non-empty literal's value class is its own; an empty one's variant
       already reads every store's value (aset_value_type_ex), and a local
       converts to the String-keyed poly variant its stores unify to. */
    if (!widen && en > 0 && hs.kind != 3) {
      TyKind lt = infer_type(c, val);
      if (lt == TY_INT_INT_HASH || lt == TY_STR_INT_HASH)
        widen = (vmask & ~4u) != 0;
      else if (lt == TY_INT_STR_HASH || lt == TY_STR_STR_HASH)
        widen = (vmask & ~1u) != 0;
    }
    if (!widen) continue;
    comp_set_hash_want(c, val, TY_POLY_POLY_HASH);
    changed = 1;
    /* The slot may already hold the literal's old variant, and two hash
       variants unify to a plain boxed value: move a typed-hash slot along
       with its literal. A local is re-typed every round. */
    TyRef slot = TY_REF_NULL;
    if (hs.kind == 0) {
      ClassInfo *ci = &c->classes[hs.cls];
      int iv = comp_ivar_index(ci, hs.nm);
      if (iv >= 0) slot = ty_ref_ivar(ci, iv);
    }
    else if (hs.kind == 1) {
      ClassInfo *ci = &c->classes[comp_cvar_owner(c, hs.cls, hs.nm)];
      int cv = comp_cvar_index(ci, hs.nm);
      if (cv >= 0) slot = ty_ref_cvar(ci, cv);
    }
    else if (hs.kind == 2) {
      const char *rn = comp_resolve_gvar(c, hs.nm + 1);
      LocalVar *gv = rn ? comp_gvar(c, rn) : NULL;
      if (gv) slot = ty_ref_lv(gv);
    }
    if (ty_ref_valid(slot) && ty_is_hash(ty_ref_get(slot))) ty_ref_set(slot, TY_POLY_POLY_HASH);
  }
  free(cands);
  free(lits);
  hks_free(&cand_keys);
  hks_free(&sm);
  anh_free(&written);
  return changed;
}
/* `TBL = {}` followed by `TBL[k] = v` elsewhere: an empty literal bound to a
   constant has no type of its own, so the constant got no runtime slot at all
   and every read raised "uninitialized constant". Derive the variant from the
   constant's index-writes and optional-parameter defaults (#2879, #4510) in a
   single pass over constants, optional parameters, and calls. */
void mark_empty_hash_const_writes(Compiler *c) {
  if (!c->hash_want) return;
  const NodeTable *nt = c->nt;
  typedef struct { const char *cn; int v; TyKind kt, vt; } EhConst;
  typedef struct { const char *pnm; Scope *rs; int ci; } EhOpt;
  EhConst *cands = NULL;
  int nc = 0, cc = 0;
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, id) {
    const char *cn = key_name(c, id);
    int v = nt_ref(nt, id, "value");
    if (!cn || v < 0 || v >= c->node_cap) continue;
    /* `EMPTY = {}.freeze` binds the same literal as `EMPTY = {}` (#4510) */
    if (nt_kind(nt, v) == NK_CallNode) {
      const char *fn = nt_str(nt, v, "name");
      int fr = nt_ref(nt, v, "receiver");
      int fa = nt_ref(nt, v, "arguments"); int fan = 0; if (fa >= 0) nt_arr(nt, fa, "arguments", &fan);
      if (fn && fr >= 0 && fan == 0 && nt_ref(nt, v, "block") < 0 &&
          is_self_copy(fn))
        v = fr;
      if (v >= c->node_cap) continue;
    }
    if (!nt_is_hash_kind(nt_kind(nt, v))) continue;
    int en = 0; nt_arr(nt, v, "elements", &en);
    if (en != 0 || ty_is_hash(c->hash_want[v])) continue;
    SP_VEC_ENSURE(cands, cc, nc + 1, 8);
    cands[nc++] = (EhConst){ cn, v, TY_UNKNOWN, TY_UNKNOWN };
  }
  if (nc == 0) return;
  /* A parameter whose default is the constant reads it under its own name:
     `def initialize(attrs = EMPTY)` followed by `attrs[:x]` says the
     constant's keys are Symbols, and the frozen empty hash shared by every
     constructor of an application has no other evidence at all (#4510). */
  EhOpt *opts = NULL;
  int nopt = 0, copt = 0;
  NT_FOREACH_KIND(nt, NK_OptionalParameterNode, op) {
    int dv = nt_ref(nt, op, "value");
    const char *pnm = nt_str(nt, op, "name");
    if (dv < 0 || !pnm || !nt_is_const_ref_kind(nt_kind(nt, dv))) continue;
    const char *dn = nt_str(nt, dv, "name");
    if (!dn) continue;
    Scope *rs = NULL;
    for (int i = 0; i < nc; i++) {
      if (!sp_streq(dn, cands[i].cn)) continue;
      if (!rs) rs = comp_scope_of(c, op);
      SP_VEC_ENSURE(opts, copt, nopt + 1, 8);
      opts[nopt++] = (EhOpt){ pnm, rs, i };
    }
  }
  NT_FOREACH_KIND(nt, NK_CallNode, w) {
    const char *wn = nt_str(nt, w, "name");
    if (!wn) continue;
    int write = is_store_alias(wn);
    if (!write && !sp_streq(wn, "[]") && !sp_streq(wn, "fetch") && !sp_streq(wn, "dig") &&
        !sp_streq(wn, "key?") && !sp_streq(wn, "has_key?") && !sp_streq(wn, "include?") && !sp_streq(wn, "member?"))
      continue;
    int wr = nt_ref(nt, w, "receiver");
    if (wr < 0) continue;
    NodeKind rk = nt_kind(nt, wr);
    if (rk == NK_ConstantReadNode) {
      const char *rn = key_name(c, wr);
      if (!rn) continue;
      int wan = 0; const int *wav = NULL;
      for (int i = 0; i < nc; i++) {
        if (!sp_streq(rn, cands[i].cn)) continue;
        if (!wav) { wav = nt_call_args(nt, w, &wan); if (wan < 1) break; }
        cands[i].kt = ty_unify(cands[i].kt, infer_type(c, wav[0]));
        if (write && wan >= 2) cands[i].vt = ty_unify(cands[i].vt, infer_type(c, wav[1]));
      }
    }
    else if (rk == NK_LocalVariableReadNode && nopt > 0) {
      const char *rn = nt_str(nt, wr, "name");
      if (!rn) continue;
      Scope *ws = comp_scope_of(c, wr);
      int wan = 0; const int *wav = NULL;
      for (int j = 0; j < nopt; j++) {
        if (opts[j].rs != ws || !sp_streq(rn, opts[j].pnm)) continue;
        if (!wav) { wav = nt_call_args(nt, w, &wan); if (wan < 1) break; }
        int i = opts[j].ci;
        cands[i].kt = ty_unify(cands[i].kt, infer_type(c, wav[0]));
        if (write && wan >= 2) cands[i].vt = ty_unify(cands[i].vt, infer_type(c, wav[1]));
      }
    }
  }
  for (int i = 0; i < nc; i++) {
    /* No resolved index-write: the constant still needs a slot, so give it the
       widest variant rather than leaving it typeless (and unreachable). */
    TyKind kt = cands[i].kt, vt = cands[i].vt;
    TyKind want = (kt == TY_SYMBOL) ? TY_SYM_POLY_HASH
                : (kt == TY_UNKNOWN) ? TY_POLY_POLY_HASH : ty_hash_of(kt, vt);
    if (!ty_is_hash(want)) want = (kt == TY_STRING) ? TY_STR_POLY_HASH : TY_POLY_POLY_HASH;
    comp_set_hash_want(c, cands[i].v, want);
  }
  free(opts);
  free(cands);
}
/* An Enumerable method called on a LOCAL that only ever holds a bare `{}`:
   the literal has no key context to pick a variant from, so the local stayed
   typeless and the call found no hash arm at all (#3829). A direct `{}.each {}`
   receiver already takes the bare-hash default; a local holding one is the
   same hash. Skipped when a key operation on the local exists, since that is
   what picks a variant and this mark would pre-empt it. */
static unsigned eh_local_hash(const Scope *rs, const char *name) {
  return sp_strhash(name) ^ (unsigned)((uintptr_t)rs >> 4) * 2654435761u;
}
/* The local read a receiver is, through parentheses whose value is their last statement (`(nil; h).each_entry`),
   or -1 */
static int eh_recv_local(const NodeTable *nt, int r) {
  for (int d = 0; r >= 0 && d < 16 && nt_kind(nt, r) == NK_ParenthesesNode; d++) {
    int b = nt_ref(nt, r, "body"), n = 0;
    const int *st = b >= 0 && nt_kind(nt, b) == NK_StatementsNode ? nt_arr(nt, b, "body", &n) : NULL;
    r = n > 0 ? st[n - 1] : -1;
  }
  return r >= 0 && nt_kind(nt, r) == NK_LocalVariableReadNode ? r : -1;
}

void mark_empty_hash_enum_locals(Compiler *c) {
  if (!c->empty_hash_recv) return;
  const NodeTable *nt = c->nt;
  static const char *const enum_names[] = {
    "each_entry", "each_cons", "each_slice", "cycle", "grep", "grep_v",
    "take_while", "drop_while", "chunk_while", "slice_when", "slice_before",
    "slice_after", "minmax", "minmax_by", "zip", "find_index", "flat_map",
    "collect_concat", "sort", "uniq", NULL
  };
  static const char *const key_names[] = {
    "[]", "[]=", "fetch", "store", "dig", "key?", "has_key?", "include?",
    "member?", "merge", "merge!", "update", "transform_keys", "transform_values",
    "default=", NULL
  };
  typedef struct { Scope *rs; const char *name; int lit; unsigned char bad; } EhLocal;
  EhLocal *cands = NULL;
  int *tab = NULL;
  int nc = 0, cc = 0, tcap = 0;
  /* Pass 1: collect only (scope, local) pairs that actually receive an
     enum_names call, indexed in an open-addressed table for O(1) lookup.
     When no eligible Enumerable call exists, skip write/key scans entirely. */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm) continue;
    int hit = 0;
    for (int k = 0; enum_names[k] && !hit; k++) if (sp_streq(nm, enum_names[k])) hit = 1;
    if (!hit) continue;
    int recv = eh_recv_local(nt, nt_ref(nt, id, "receiver"));
    if (recv < 0) continue;
    const char *lname = nt_str(nt, recv, "name");
    Scope *rs = lname ? comp_scope_of(c, recv) : NULL;
    if (!rs) continue;
    if ((nc + 1) * 2 > tcap) {
      int ncap = tcap ? tcap * 2 : 16;
      int *ntab = sp_xmalloc(sizeof(int) * (size_t)ncap);
      for (int q = 0; q < ncap; q++) ntab[q] = -1;
      for (int i = 0; i < nc; i++) {
        unsigned p = eh_local_hash(cands[i].rs, cands[i].name) & (unsigned)(ncap - 1);
        while (ntab[p] >= 0) p = (p + 1) & (unsigned)(ncap - 1);
        ntab[p] = i;
      }
      free(tab); tab = ntab; tcap = ncap;
    }
    unsigned p = eh_local_hash(rs, lname) & (unsigned)(tcap - 1);
    while (tab[p] >= 0) {
      int i = tab[p];
      if (cands[i].rs == rs && sp_streq(cands[i].name, lname)) { p = (unsigned)-1; break; }
      p = (p + 1) & (unsigned)(tcap - 1);
    }
    if (p == (unsigned)-1) continue;
    SP_VEC_ENSURE(cands, cc, nc + 1, 8);
    tab[p] = nc;
    cands[nc++] = (EhLocal){ rs, lname, -1, 0 };
  }
  if (nc == 0) { free(tab); free(cands); return; }
  unsigned mask = (unsigned)(tcap - 1);
  /* Pass 2: verify every write of a candidate local is an empty `{}` literal. */
  NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, w) {
    const char *wn = nt_str(nt, w, "name");
    if (!wn) continue;
    Scope *rs = comp_scope_of(c, w);
    unsigned p = eh_local_hash(rs, wn) & mask;
    int idx = -1;
    while (tab[p] >= 0) {
      int i = tab[p];
      if (cands[i].rs == rs && sp_streq(cands[i].name, wn)) { idx = i; break; }
      p = (p + 1) & mask;
    }
    if (idx < 0 || cands[idx].bad) continue;
    int v = nt_ref(nt, w, "value");
    int en = 0;
    if (v >= 0 && nt_is_hash_kind(nt_kind(nt, v))) nt_arr(nt, v, "elements", &en);
    else { cands[idx].bad = 1; continue; }
    if (en != 0) { cands[idx].bad = 1; continue; }
    cands[idx].lit = v;
  }
  int any = 0;
  for (int i = 0; i < nc; i++) if (!cands[i].bad && cands[i].lit >= 0) { any = 1; break; }
  if (!any) { free(tab); free(cands); return; }
  /* Pass 3: disqualify candidates that have any key operation. */
  NT_FOREACH_KIND(nt, NK_CallNode, w) {
    int r2 = eh_recv_local(nt, nt_ref(nt, w, "receiver"));
    if (r2 < 0) continue;
    const char *rn = nt_str(nt, r2, "name");
    const char *cn = rn ? nt_str(nt, w, "name") : NULL;
    if (!cn) continue;
    Scope *rs = comp_scope_of(c, r2);
    unsigned p = eh_local_hash(rs, rn) & mask;
    int idx = -1;
    while (tab[p] >= 0) {
      int i = tab[p];
      if (cands[i].rs == rs && sp_streq(cands[i].name, rn)) { idx = i; break; }
      p = (p + 1) & mask;
    }
    if (idx < 0 || cands[idx].bad) continue;
    for (int k = 0; key_names[k]; k++) if (sp_streq(cn, key_names[k])) { cands[idx].bad = 1; break; }
  }
  static const NodeKind idx_kinds[] = { NK_IndexOrWriteNode, NK_IndexAndWriteNode, NK_IndexOperatorWriteNode };
  for (int ki = 0; ki < 3; ki++) {
    NT_FOREACH_KIND(nt, idx_kinds[ki], w) {
      int r2 = eh_recv_local(nt, nt_ref(nt, w, "receiver"));
      if (r2 < 0) continue;
      const char *rn = nt_str(nt, r2, "name");
      if (!rn) continue;
      Scope *rs = comp_scope_of(c, r2);
      unsigned p = eh_local_hash(rs, rn) & mask;
      while (tab[p] >= 0) {
        int i = tab[p];
        if (cands[i].rs == rs && sp_streq(cands[i].name, rn)) { cands[i].bad = 1; break; }
        p = (p + 1) & mask;
      }
    }
  }
  for (int i = 0; i < nc; i++) {
    if (!cands[i].bad && cands[i].lit >= 0 && cands[i].lit < c->node_cap)
      comp_set_empty_hash_recv(c, cands[i].lit, 1);
  }
  free(tab);
  free(cands);
}
static int is_empty_hash_literal(const NodeTable *nt, int id, int cap) {
  if (id < 0 || id >= cap) return 0;
  NodeKind k = nt_kind(nt, id);
  if (!nt_is_hash_kind(k)) return 0;
  int en = 0; nt_arr(nt, id, "elements", &en);
  return en == 0;
}
/* A bare `{}` receiver or interpolation takes the bare-hash default (see
   mark_empty_array_operands); a key operation refines it in mark_empty_hash_key_ctx. */
void mark_empty_hash_receivers(Compiler *c) {
  if (!c->empty_hash_recv) return;
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int recv = nt_ref(nt, id, "receiver");
    if (!is_empty_hash_literal(nt, recv, c->node_cap)) continue;
    /* `{}.freeze` (dup, clone, itself) is the literal itself, wherever the
       call stands: its variant is the call's context's, not a receiver's
       default. Marked here, `EMPTY = {}.freeze` came out String-keyed while
       `EMPTY = {}` did not, and a constructor defaulting to it dropped out
       of every Class#new dispatch whose argument was Symbol-keyed (#4510). */
    const char *cn = nt_str(nt, id, "name");
    int ac = 0; int args = nt_ref(nt, id, "arguments"); if (args >= 0) nt_arr(nt, args, "arguments", &ac);
    if (cn && ac == 0 && nt_ref(nt, id, "block") < 0 &&
        is_self_copy(cn))
      continue;
    comp_set_empty_hash_recv(c, recv, 1);
  }
  NT_FOREACH_KIND(nt, NK_EmbeddedStatementsNode, es) {
    int st = nt_ref(nt, es, "statements");
    int bn = 0; const int *bb = st >= 0 ? nt_arr(nt, st, "body", &bn) : NULL;
    if (bn == 1 && is_empty_hash_literal(nt, bb[0], c->node_cap)) comp_set_empty_hash_recv(c, bb[0], 1);
  }
}

void analyze_empty_caches_free(void) {
  free(hlm_key); free(hlm_off); free(hlm_pool);
  hlm_key = hlm_off = hlm_pool = NULL;
  hlm_hcap = hlm_used = hlm_pn = hlm_pcap = 0;
  hlm_nt = NULL; hlm_ver = 0; hlm_cnt = hlm_nsc = -1;
  hla_reset();
  free(hla_slot); free(hla_pool);
  hla_slot = NULL; hla_pool = NULL;
  hla_hcap = hla_used = hla_pn = hla_pcap = 0;
  free(ekh_ix); ekh_ix = NULL; ekh_ix_n = -1; ekh_ix_count = 0; ekh_ix_nt = NULL;
  free(ekh_sc.sites); free(ekh_sc.tpool);
  memset(&ekh_sc, 0, sizeof ekh_sc);
}
