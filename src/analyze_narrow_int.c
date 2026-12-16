/* analyze_narrow_int.c -- late narrowing of integer-only poly locals. */
#include "analyze_internal.h"

/* ===== Post-fixpoint: narrow a poly local that is only ever used as an int =====
   A method-local typed TY_POLY whose every read feeds an int context (an
   arithmetic/comparison operator, or an array/hash index) and whose every write
   is an int or a poly value is narrowed to TY_INT. The poly writes are then
   coerced by emit_assign's existing int-slot-poly-rhs path (sp_poly_to_i), and
   the arithmetic emits natively instead of through the boxed sp_poly_* helpers.
   This removes per-iteration boxing from hot loops where a value picks up the
   poly type from a single poly source (e.g. optcarrot's render_pixel `pixel`,
   which is `sprite[2]` -- a poly-array element -- on one branch but is only ever
   used `% 4`, `==`, and as `@output_color[pixel]`). An index use is not
   proof of an Integer by itself: a Range indexes too and takes the slice
   (range_held), and an object with #to_int, a Float or a Rational index as
   well, so a write that may hold any of those (value_may_be_non_int) keeps
   the local boxed. Strictly conservative: any non-int use, op-assign, or non-int/poly
   write source leaves it TY_POLY. */
/* Arithmetic/bitwise operators only -- NOT comparisons (`==`/`<`/`<=>`...),
   which are polymorphic (a string compares with `==` too), so a comparison
   operand is not evidence the value is an int. These arithmetic ops are also
   overloaded on strings/arrays, but the required array-index use proves the
   value is genuinely an integer, so an int reading of these is then sound. */
static int npi_is_int_op(const char *nm) {
  if (!nm) return 0;
  static const char *const ops[] = {
    "+", "-", "*", "/", "%", "&", "|", "^", "<<", ">>", "**", NULL };
  return str_in(nm, ops);
}
static int npi_candidate(const LocalVar *lv) {
  return lv->type == TY_POLY && !lv->is_param && !lv->is_block_param && !lv->is_cell && !lv->rbs_seeded && !lv->range_held;
}
void narrow_poly_int_locals(Compiler *c) {
  const NodeTable *nt = c->nt;
  int nc = nt->count ? nt->count : 1;
  /* Every check below only cares about nodes in the candidate local's own
     scope (a read's consumer in receiver/argument position shares the read's
     scope -- only a block opens a new one, and blocks are separate refs).
     Bucket node ids by scope once, so each candidate walks its scope's nodes
     instead of the whole table: the old shape was O(poly-locals * nodes) and
     a dominant post-fixpoint cost on large trees. */
  int *sc_cnt = (int *)sp_xcalloc((size_t)(c->nscopes + 1), sizeof(int));
  int *sc_off = (int *)sp_xmalloc(sizeof(int) * (size_t)(c->nscopes + 1));
  int *sc_nodes = (int *)sp_xmalloc(sizeof(int) * (size_t)nc);
  /* Not the scope's every node per candidate: a large top level's candidates made that most of the late widening */
  int *head = (int *)sp_xmalloc(sizeof(int) * (size_t)nc);
  int *ncnt = NULL, *noff = NULL, *nlist = NULL, ncap = 0, *ue = NULL, nue = 0, uecap = 0;
  for (int id = 0; id < nt->count; id++) {
    int s2 = c->nscope[id];
    if (s2 >= 0 && s2 < c->nscopes) sc_cnt[s2]++;
  }
  sc_off[0] = 0;
  for (int s = 0; s < c->nscopes; s++) sc_off[s + 1] = sc_off[s] + sc_cnt[s];
  for (int s = 0; s <= c->nscopes; s++) sc_cnt[s] = 0;
  for (int id = 0; id < nt->count; id++) {
    int s2 = c->nscope[id];
    if (s2 >= 0 && s2 < c->nscopes) sc_nodes[sc_off[s2] + sc_cnt[s2]++] = id;
  }
  for (int s = 0; s < c->nscopes; s++) {
    Scope *sc = &c->scopes[s];
    ANameHash names = { 0 };
    int nn = 0;
    for (int li = 0; li < sc->nlocals; li++)
      if (npi_candidate(&sc->locals[li]) && sc->locals[li].name && !anh_has(&names, sc->locals[li].name)) {
        anh_add(&names, sc->locals[li].name);
        nn++;
      }
    if (!nn) { anh_free(&names); continue; }
    SP_VEC_ENSURE(ncnt, ncap, nn + 1, 64);
    noff = sp_xrealloc(noff, sizeof(int) * (size_t)(nn + 1));
    memset(ncnt, 0, sizeof(int) * (size_t)(nn + 1));
    for (int pass = 0; pass < 2; pass++) {
      if (pass == 1) {
        noff[0] = 0;
        for (int i = 0; i < nn; i++) noff[i + 1] = noff[i] + ncnt[i];
        nlist = sp_xrealloc(nlist, sizeof(int) * (size_t)(noff[nn] ? noff[nn] : 1));
        memset(ncnt, 0, sizeof(int) * (size_t)nn);
      }
      for (int k = sc_off[s]; k < sc_off[s + 1]; k++) {
        int id = sc_nodes[k];
        NodeKind ty_k = nt_kind(nt, id);
        if (ty_k != NK_LocalVariableOperatorWriteNode && ty_k != NK_LocalVariableAndWriteNode &&
            ty_k != NK_LocalVariableOrWriteNode && ty_k != NK_LocalVariableTargetNode &&
            ty_k != NK_LocalVariableWriteNode && ty_k != NK_LocalVariableReadNode) continue;
        const char *wn = nt_str(nt, id, "name");
        int ix = wn ? anh_find(&names, wn) : -1;
        if (ix < 0) continue;
        if (pass == 0) ncnt[ix]++;
        else nlist[noff[ix] + ncnt[ix]++] = id;
      }
    }
    /* (read, call, index use?) entries, chained per read */
    for (int k = sc_off[s]; k < sc_off[s + 1]; k++) head[sc_nodes[k]] = -1;
    nue = 0;
    for (int k = sc_off[s]; k < sc_off[s + 1]; k++) {
      int id = sc_nodes[k];
      if (nt_kind(nt, id) != NK_CallNode) continue;
      const char *cn = nt_str(nt, id, "name");
      int recv = nt_ref(nt, id, "receiver");
      int args = nt_ref(nt, id, "arguments"); int an = 0;
      const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
      int is_idx = cn && (sp_streq(cn, "[]") || sp_streq(cn, "at") || sp_streq(cn, "[]="));
      int int_op = npi_is_int_op(cn), idx_use = !int_op && is_idx && an >= 1;
      int nu = int_op ? an + 1 : idx_use;
      for (int u = 0; u < nu; u++) {
        int r = int_op ? (u == 0 ? recv : av[u - 1]) : av[0];
        if (r < 0 || r >= nt->count || nt_kind(nt, r) != NK_LocalVariableReadNode || c->nscope[r] != s) continue;
        const char *rn = nt_str(nt, r, "name");
        if (!rn || anh_find(&names, rn) < 0) continue;
        SP_VEC_ENSURE(ue, uecap, 3 * (nue + 1), 192);
        ue[3 * nue] = id; ue[3 * nue + 1] = idx_use; ue[3 * nue + 2] = head[r];
        head[r] = nue++;
      }
    }
    for (int li = 0; li < sc->nlocals; li++) {
      LocalVar *lv = &sc->locals[li];
      if (!npi_candidate(lv) || !lv->name) continue;
      const char *nm = lv->name;
      int ix = anh_find(&names, nm), ok = 1, saw_write = 0;
      if (ix < 0) continue;

      /* 1. writes: plain LocalVariableWriteNode with an int/poly value; any
            op/and/or-write or multi-target leaves it poly. */
      for (int q = noff[ix]; q < noff[ix + 1] && ok; q++) {
        int id = nlist[q];
        NodeKind ty_k = nt_kind(nt, id);
        if (!nt_type(nt, id) || ty_k == NK_LocalVariableReadNode) continue;
        if (ty_k != NK_LocalVariableWriteNode) { ok = 0; continue; }
        saw_write = 1;
        int v = nt_ref(nt, id, "value");
        TyKind vt = v >= 0 ? infer_type(c, v) : TY_UNKNOWN;
        if (vt != TY_INT && vt != TY_POLY) ok = 0;
        /* a value that may be a Range indexes too, and takes the slice:
           one whose facts admit a Range (an element of a mixed Array)
           is no Integer, as a range_held slot's is not */
        else if (vt == TY_POLY && index_may_be_range(c, v)) ok = 0;
        /* nor one that may hold another kind: an index converts an
           object through its #to_int, truncates a Float and refuses a
           String, and arithmetic beside it sees the value itself */
        else if (vt == TY_POLY && value_may_be_non_int(c, v)) ok = 0;
      }
      if (!ok || !saw_write) continue;

      /* 2. every read must be in an int context, and at least one must be an
         index (which proves the value is an integer, making a poly-source
         coercion sound): an operand of an arithmetic operator, or arg 0 of
         an ARRAY index (a hash key can be any type; a `[]=` value, arg 1,
         is no index). */
      int has_index = 0;
      for (int q = noff[ix]; q < noff[ix + 1] && ok; q++) {
        int id = nlist[q];
        if (nt_kind(nt, id) != NK_LocalVariableReadNode) continue;
        int claimed = 0;
        for (int e = head[id]; e >= 0; e = ue[3 * e + 2]) {
          if (!ue[3 * e + 1]) { claimed = 1; continue; }
          int recv = nt_ref(nt, ue[3 * e], "receiver");
          TyKind rt = recv >= 0 ? infer_type(c, recv) : TY_UNKNOWN;
          if (ty_is_array(rt) || ty_is_obj_array(rt)) { claimed = 1; has_index = 1; }
        }
        if (!claimed) ok = 0;
      }
      if (ok && has_index) lv_set_type(lv, TY_INT);
    }
    anh_free(&names);
  }
  free(sc_cnt); free(sc_off); free(sc_nodes);
  free(head); free(ncnt); free(noff); free(nlist); free(ue);
}
