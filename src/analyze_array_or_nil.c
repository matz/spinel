/* analyze_array_or_nil.c -- Prove which slots hold only arrays or nil. */
#include "analyze_internal.h"

/* ---- array-or-nil proof (GC root elision) ----

   A poly slot proven to hold only a poly array or nil has an index read that
   takes the runtime's inline array arm: no allocation, and no re-entry into
   Ruby code (the Struct arm calls a generated `to_h`, the String arm allocates
   a character). That is what lets codegen drop the slot's GC root -- the value
   stays reachable from the container it was read out of, and nothing in its
   live range can move it. Conservative in both directions: anything the walk
   does not recognise answers "no". */
static int aon_value(Compiler *c, int v, int depth);

/* What a node on a local's write list means to the scans below: 1 for a
   write that assigns its `value` (`x = v`, `x ||= v`, `x &&= v`), -1 for one
   that assigns what an operator answered (`x += v`), which nothing here
   reads, 0 for a write in a branch that was pruned, which assigns nothing. */
static int aon_write_kind(const NodeTable *nt, int id) {
  switch (nt_kind(nt, id)) {
    case NK_LocalVariableWriteNode: case NK_LocalVariableOrWriteNode:
    case NK_LocalVariableAndWriteNode: return 1;
    case NK_LocalVariableOperatorWriteNode: return -1;
    default: return 0;
  }
}

/* A multiple assignment, a `for`, a rescue or a pattern binds a local
   through a target, to a value the write list does not hold. */
static int aon_local_is_target(Compiler *c, Scope *sc, const char *name) {
  NT_FOREACH_KIND(c->nt, NK_LocalVariableTargetNode, t) {
    const char *tn = nt_str(c->nt, t, "name");
    if (tn && sp_streq(tn, name) && comp_scope_of(c, t) == sc) return 1;
  }
  return 0;
}

/* Is every ELEMENT of the container-valued expression `v` an array or nil? */
static int aon_container(Compiler *c, int v, int depth) {
  const NodeTable *nt = c->nt;
  if (v < 0 || depth > 8) return 0;
  if (nt_kind(nt, v) == NK_ArrayNode) {
    int en = 0; const int *els = nt_arr(nt, v, "elements", &en);
    for (int k = 0; els && k < en; k++) if (!aon_value(c, els[k], depth + 1)) return 0;
    return en > 0;
  }
  if (nt_kind(nt, v) == NK_CallNode) {
    const char *nm = nt_str(nt, v, "name");
    int rc = nt_ref(nt, v, "receiver");
    /* `[nil] * n` and `Array.new(n)` fill with nil; `xs.map { [..] }` fills
       with whatever the block's tail builds. */
    if (nm && rc >= 0 && (sp_streq(nm, "*") || sp_streq(nm, "freeze") ||
                          is_object_copy(nm) ||
                          sp_streq(nm, "to_a")))
      return aon_container(c, rc, depth + 1);
    if (nm && (is_map_alias(nm))) {
      int blk = nt_ref(nt, v, "block");
      int body = blk >= 0 ? nt_ref(nt, blk, "body") : -1;
      if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) return 0;
      int bn = 0; const int *bs = nt_arr(nt, body, "body", &bn);
      return bs && bn > 0 && aon_value(c, bs[bn - 1], depth + 1);
    }
    if (nm && sp_streq(nm, "new") && rc >= 0 && nt_kind(nt, rc) == NK_ConstantReadNode) {
      const char *rn = nt_str(nt, rc, "name");
      int blk = nt_ref(nt, v, "block");
      if (rn && sp_streq(rn, "Array") && blk < 0) {
        int ca = nt_ref(nt, v, "arguments"); int an = 0;
        const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
        return an == 1 || (an >= 2 && aon_value(c, av[1], depth + 1));
      }
    }
    return 0;
  }
  if (nt_kind(nt, v) == NK_InstanceVariableReadNode) {
    ClassInfo *ci = NULL;
    int iv = nullable_elem_ivar(c, v, &ci);
    return iv >= 0 && ci->ivar_arr_elem_arr_or_nil[iv];
  }
  /* a container LOCAL: the same scan as the ivar case, over its own writes and
     over every store into it. `entries[key] ||= [..]` fills a hash this way,
     and an `.map` over it is what the ivar above ends up holding. */
  if (nt_kind(nt, v) == NK_LocalVariableReadNode) {
    Scope *sc = comp_scope_of(c, v);
    const char *nm = nt_str(nt, v, "name");
    if (!sc || !nm) return 0;
    int saw = 0;
    for (int id = comp_lvw_first_valued(c, (int)(sc - c->scopes), nm); id >= 0; id = comp_lvw_next_valued(c, id, (int)(sc - c->scopes), nm)) {
      int wk = aon_write_kind(nt, id);
      if (wk < 0) return 0;
      if (!wk) continue;
      int wv = nt_ref(nt, id, "value");
      /* an empty literal carries no element evidence of its own; the stores
         below are what fill it */
      if (wv >= 0 && (nt_kind(nt, wv) == NK_HashNode || nt_kind(nt, wv) == NK_ArrayNode)) {
        int en = 0; nt_arr(nt, wv, "elements", &en);
        if (en == 0) { saw = 1; continue; }
      }
      if (!aon_container(c, wv, depth + 1)) return 0;
      saw = 1;
    }
    if (!saw || aon_local_is_target(c, sc, nm)) return 0;
    /* every store into it must put an array or nil there */
    NT_FOREACH_KIND(nt, NK_CallNode, w) {
      const char *wn2 = nt_str(nt, w, "name");
      if (!wn2 || (!sp_streq(wn2, "[]=") && !sp_streq(wn2, "push") &&
                   !sp_streq(wn2, "<<") && !sp_streq(wn2, "unshift") &&
                   !sp_streq(wn2, "store"))) continue;
      int wr = nt_ref(nt, w, "receiver");
      if (wr < 0 || nt_kind(nt, wr) != NK_LocalVariableReadNode) continue;
      const char *rn2 = nt_str(nt, wr, "name");
      if (!rn2 || !sp_streq(rn2, nm) || comp_scope_of(c, wr) != sc) continue;
      int ca = nt_ref(nt, w, "arguments"); int an = 0;
      const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
      int val = an >= 1 ? av[an - 1] : -1;
      if (!aon_value(c, val, depth + 1)) return 0;
    }
    NT_FOREACH_KIND(nt, NK_IndexOrWriteNode, w) {
      int wr = nt_ref(nt, w, "receiver");
      if (wr < 0 || nt_kind(nt, wr) != NK_LocalVariableReadNode) continue;
      const char *rn2 = nt_str(nt, wr, "name");
      if (!rn2 || !sp_streq(rn2, nm) || comp_scope_of(c, wr) != sc) continue;
      if (!aon_value(c, nt_ref(nt, w, "value"), depth + 1)) return 0;
    }
    return 1;
  }
  return 0;
}

/* Is the value of `v` an array or nil? */
static int aon_value(Compiler *c, int v, int depth) {
  const NodeTable *nt = c->nt;
  if (v < 0 || depth > 8) return 0;
  switch (nt_kind(nt, v)) {
    case NK_NilNode: case NK_ArrayNode: return 1;
    /* `a[i] = x = <expr>`: an assignment's value is what it assigned */
    case NK_LocalVariableWriteNode:
    case NK_InstanceVariableWriteNode:
      return aon_value(c, nt_ref(nt, v, "value"), depth + 1);
    case NK_LocalVariableReadNode: {
      Scope *sc = comp_scope_of(c, v);
      const char *nm = nt_str(nt, v, "name");
      LocalVar *lv = nm && sc ? scope_local(sc, nm) : NULL;
      return lv && lv->arr_or_nil == 1;
    }
    case NK_CallNode: {
      const char *nm = nt_str(nt, v, "name");
      int rc = nt_ref(nt, v, "receiver");
      if (!nm || rc < 0) return 0;
      /* one element out of a container whose elements are all arrays or nil */
      if (sp_streq(nm, "[]") || sp_streq(nm, "at") || sp_streq(nm, "fetch"))
        return aon_container(c, rc, depth + 1);
      return 0;
    }
    default: return 0;
  }
}

/* Public form of the array-or-nil proof, for codegen to emit an index without
   the poly dispatch. Deliberately narrower than aon_value: only a LOCAL the
   fixpoint marked, not the `container[i]` case aon_value also admits.

   That case is sound for what it was written for -- the root elision asks
   whether a read can allocate or re-enter, and reading a non-array through the
   general helper does neither -- but not for choosing the helper, where being
   wrong about the receiver's kind is a wrong VALUE. A container whose elements
   are "all arrays or nil" by the container proof turned out to include one
   that was neither (test/rbs-seed/nilable_scalar_paths). */
int expr_is_arr_or_nil(Compiler *c, int v) {
  if (v < 0 || nt_kind(c->nt, v) != NK_LocalVariableReadNode) return 0;
  Scope *sc = comp_scope_of(c, v);
  const char *nm = nt_str(c->nt, v, "name");
  LocalVar *lv = nm && sc ? scope_local(sc, nm) : NULL;
  return lv && lv->arr_or_nil == 1 && lv->type == TY_POLY;
}

/* Prove the flags to a fixpoint: a local reads out of an ivar whose elements
   come from another ivar, so one pass is not enough. Monotone (flags only get
   set), bounded by the number of flags. */
void mark_array_or_nil_slots(Compiler *c) {
  const NodeTable *nt = c->nt;
  long rounds = c->nscopes + 2;
  for (int ci = 0; ci < c->nclasses; ci++) rounds += c->classes[ci].nivars;
  for (long round = 0; round < rounds; round++) {
    int changed = 0;
    /* container ivars: every write must fill with arrays or nil */
    NT_FOREACH_KIND(nt, NK_InstanceVariableWriteNode, id) {
      ClassInfo *ci = NULL;
      int iv = nullable_elem_ivar(c, id, &ci);
      if (iv < 0 || ci->ivar_arr_elem_arr_or_nil[iv]) continue;
      if (ci->ivar_types[iv] != TY_POLY_ARRAY) continue;
      int v = nt_ref(nt, id, "value");
      if (v < 0 || !aon_container(c, v, 0)) continue;
      /* every element STORE into it must agree too */
      int ok = 1;
      NT_FOREACH_KIND(nt, NK_CallNode, w) {
        const char *wn = nt_str(nt, w, "name");
        if (!wn || (!sp_streq(wn, "[]=") && !sp_streq(wn, "push") &&
                    !sp_streq(wn, "<<") && !sp_streq(wn, "unshift"))) continue;
        int wr = nt_ref(nt, w, "receiver");
        if (wr < 0 || nt_kind(nt, wr) != NK_InstanceVariableReadNode) continue;
        ClassInfo *wc = NULL;
        int wiv = nullable_elem_ivar(c, wr, &wc);
        if (wc != ci || wiv != iv) continue;
        int ca = nt_ref(nt, w, "arguments"); int an = 0;
        const int *av = ca >= 0 ? nt_arr(nt, ca, "arguments", &an) : NULL;
        int val = sp_streq(wn, "[]=") ? (an >= 2 ? av[an - 1] : -1) : (an >= 1 ? av[0] : -1);
        if (!aon_value(c, val, 0)) { ok = 0; break; }
      }
      if (ok) { ci->ivar_arr_elem_arr_or_nil[iv] = 1; changed = 1; }
    }
    /* locals: every write must be an array, nil, or such an element read */
    for (int s = 0; s < c->nscopes; s++) {
      Scope *sc = &c->scopes[s];
      for (int i = 0; i < sc->nlocals; i++) {
        LocalVar *lv = &sc->locals[i];
        if (lv->arr_or_nil || lv->type != TY_POLY || lv->is_param || lv->is_block_param) continue;
        if (lv->is_cell || lv->rbs_seeded) continue;
        int saw = 0, ok = 1;
        for (int id = comp_lvw_first_valued(c, s, lv->name); id >= 0 && ok; id = comp_lvw_next_valued(c, id, s, lv->name)) {
          int wk = aon_write_kind(nt, id);
          if (wk < 0) { ok = 0; break; }
          if (!wk) continue;
          saw = 1;
          if (!aon_value(c, nt_ref(nt, id, "value"), 0)) ok = 0;
        }
        if (saw && ok && !aon_local_is_target(c, sc, lv->name)) { lv->arr_or_nil = 1; changed = 1; }
      }
    }
    if (!changed) break;
  }
}
