/* analyze_desugar_masgn.c -- multiple assignment: evidence for indexed
   and attribute stores, to_ary conversion, and class setter targets. */
#include "analyze_internal.h"
#include "call_plan.h"
#include <limits.h>

/* `h[k], o.x = v, w` stores through `[]=` and `x=` just as `h[k] = v` and
   `o.x = w` do, but the passes that widen a container's key and element
   types, or an attribute's slot, from those stores only look at CallNodes:
   an index or attribute target of a multiple assignment was no evidence at
   all, so `h[cnt[0]], h[:k] = 1, "x"` built a symbol-keyed hash that dropped
   the integer key, and `a[0], a[2] = 1, "x"` stored a string into an int
   array. Each such target gets a detached `recv[k] = v` / `recv.x = v`
   CallNode, never in a statement list and so never emitted, whose value is
   the element the target receives: the tuple's element, nil past its end, or
   `rhs[i]` for a run-time array. The multiple assignment itself still does
   the store. A run-time right side waits until its type is known. */
static int masgn_ev_value(NodeTable *nt, int value, int tuple, int en, const int *els,
                          int scalar, long long pos) {
  if (tuple) {
    if (pos >= 0 && pos < en) return els[pos];
    return nt_new_node(nt, "NilNode");
  }
  if (scalar) return pos == 0 ? value : nt_new_node(nt, "NilNode");
  int ix = nt_new_node(nt, "IntegerNode");
  int ia = nt_new_node(nt, "ArgumentsNode");
  int rd = nt_new_node(nt, "CallNode");
  if (ix < 0 || ia < 0 || rd < 0) return -1;
  nt_node_set_int(nt, ix, "value", pos);
  nt_node_set_arr(nt, ia, "arguments", &ix, 1);
  nt_node_set_ref(nt, rd, "receiver", value);
  nt_node_set_str(nt, rd, "name", "[]");
  nt_node_set_ref(nt, rd, "arguments", ia);
  nt_node_set_ref(nt, rd, "block", -1);
  nt_node_set_int(nt, rd, "masgn_elem", pos);
  return rd;
}
static int masgn_ev_store(Compiler *c, int id, int tgt, int val) {
  NodeTable *nt = (NodeTable *)c->nt;
  NodeKind k = nt_kind(nt, tgt);
  if ((k != NK_IndexTargetNode && k != NK_CallTargetNode) || val < 0) return 0;
  int recv = nt_ref(nt, tgt, "receiver");
  if (recv < 0) return 0;
  int an = 0;
  int anode = k == NK_IndexTargetNode ? nt_ref(nt, tgt, "arguments") : -1;
  const int *av = anode >= 0 ? nt_arr(nt, anode, "arguments", &an) : NULL;
  if (k == NK_IndexTargetNode && an < 1) return 0;
  const char *nm = k == NK_IndexTargetNode ? "[]=" : nt_str(nt, tgt, "name");
  if (!nm) return 0;
  int nargs = nt_new_node(nt, "ArgumentsNode");
  int call = nt_new_node(nt, "CallNode");
  int *na = sp_xmalloc(sizeof(int) * (size_t)(an + 1));
  if (nargs < 0 || call < 0 || !na) { free(na); return 0; }
  for (int j = 0; j < an; j++) na[j] = av[j];
  na[an] = val;
  nt_node_set_arr(nt, nargs, "arguments", na, an + 1);
  free(na);
  nt_node_set_ref(nt, call, "receiver", recv);
  nt_set_ignore_visibility(nt, call, nt_ignore_visibility(nt, tgt));
  nt_node_set_str(nt, call, "name", nm);
  /* the element read learns whose writer it feeds (elem_miss_call) */
  if (nt_int(nt, val, "masgn_elem", LLONG_MIN) != LLONG_MIN) nt_node_set_int(nt, val, "masgn_recv", recv);
  nt_set_attr_write(nt, call, 1);   /* the store the target stands for */
  nt_node_set_ref(nt, call, "arguments", nargs);
  nt_node_set_ref(nt, call, "block", -1);
  int line = (int)nt_int(nt, id, "node_line", 0);
  if (line) nt_node_set_int(nt, call, "node_line", line);
  /* the store a Struct's `[]=` makes is this call (masgn_struct_store) */
  nt_node_set_int(nt, tgt, "aset_ev", call + 1);
  return 1;
}
int desugar_masgn_store_evidence(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  NT_FOREACH_KIND(nt, NK_MultiWriteNode, id) {
    if (id >= c->node_cap) continue;
    if (nt_pass_flag(nt, id, NT_PF_MASGN_EV)) continue;
    int ln = 0; const int *ls = nt_arr(nt, id, "lefts", &ln);
    int rn = 0; const int *rs = nt_arr(nt, id, "rights", &rn);
    int want = 0;
    for (int j = 0; j < ln; j++)
      want |= nt_kind(nt, ls[j]) == NK_IndexTargetNode || nt_kind(nt, ls[j]) == NK_CallTargetNode;
    for (int j = 0; j < rn; j++)
      want |= nt_kind(nt, rs[j]) == NK_IndexTargetNode || nt_kind(nt, rs[j]) == NK_CallTargetNode;
    int rest = nt_ref(nt, id, "rest");
    int rtgt = rest >= 0 && nt_kind(nt, rest) == NK_SplatNode ? nt_ref(nt, rest, "expression") : -1;
    if (rtgt >= 0 && nt_kind(nt, rtgt) != NK_IndexTargetNode && nt_kind(nt, rtgt) != NK_CallTargetNode) rtgt = -1;
    want |= rtgt >= 0;
    if (!want) continue;
    int value = nt_ref(nt, id, "value");
    if (value < 0) continue;
    int tuple = masgn_tuple_rhs(nt, value), en = 0, scalar = 0;
    if (!tuple) {
      TyKind st = infer_type(c, value);
      if (st == TY_UNKNOWN) continue;
      if (ty_is_object(st)) { nt_pass_flag_set(nt, id, NT_PF_MASGN_EV); continue; }
      scalar = st != TY_POLY && !ty_is_array(st) && !ty_is_obj_array(st);
    }
    nt_pass_flag_set(nt, id, NT_PF_MASGN_EV);
    int n_before = nt->count;
    /* the arrays are reread: every new node may move the table */
    for (int j = 0; j < ln; j++) {
      ls = nt_arr(nt, id, "lefts", &ln);
      const int *els = tuple ? nt_arr(nt, value, "elements", &en) : NULL;
      int tgt = ls[j];
      NodeKind tk = nt_kind(nt, tgt);
      if (tk != NK_IndexTargetNode && tk != NK_CallTargetNode) continue;
      changed |= masgn_ev_store(c, id, tgt, masgn_ev_value(nt, value, tuple, en, els, scalar, j));
    }
    for (int j = 0; j < rn; j++) {
      rs = nt_arr(nt, id, "rights", &rn);
      const int *els = tuple ? nt_arr(nt, value, "elements", &en) : NULL;
      int tgt = rs[j];
      NodeKind tk = nt_kind(nt, tgt);
      if (tk != NK_IndexTargetNode && tk != NK_CallTargetNode) continue;
      /* a right target takes the element counted from the end, never one a
         left target already took */
      long long pos = tuple ? (en - rn + j < ln ? -1 : en - rn + j)
                    : scalar ? (j == 0 && ln == 0 ? 0 : -1) : j - rn;
      int ev = masgn_ev_value(nt, value, tuple, en, els, scalar, pos);
      /* the lefts that take elements first, and the rights, for a run-time array counted from the end */
      if (ev >= 0 && !tuple && !scalar) { nt_node_set_int(nt, ev, "masgn_left", ln); nt_node_set_int(nt, ev, "masgn_right", rn); }
      changed |= masgn_ev_store(c, id, tgt, ev);
    }
    /* a splat target takes the array of what the fixed targets leave: the
       tuple's middle, the scalar alone, or a run-time array's slice, typed
       as the array itself */
    if (rtgt >= 0) {
      int rv = -1;
      if (tuple || scalar) {
        if (tuple) nt_arr(nt, value, "elements", &en);
        int from = tuple ? ln : 0;
        int to = tuple ? en - rn : ln == 0 && rn == 0 ? 1 : 0;
        if (to > from) {
          int *ra = sp_xmalloc(sizeof(int) * (size_t)(to - from));
          const int *els = tuple ? nt_arr(nt, value, "elements", &en) : NULL;
          for (int k = from; ra && k < to; k++) ra[k - from] = tuple ? els[k] : value;
          rv = ra ? nt_new_node(nt, "ArrayNode") : -1;
          if (rv >= 0) nt_node_set_arr(nt, rv, "elements", ra, to - from);
          /* the assignment's position, so a diagnostic about this Array
             names the line that wrote it */
          if (rv >= 0 && nt_int(nt, id, "node_line", 0) > 0) {
            nt_node_set_int(nt, rv, "node_line", nt_int(nt, id, "node_line", 0));
            nt_node_set_int(nt, rv, "node_file", nt_int(nt, id, "node_file", 0));
          }
          free(ra);
        }
      }
      else rv = value;
      changed |= masgn_ev_store(c, id, rtgt, rv);
    }
    comp_stamp_nodes_from(c, n_before, id);
  }
  return changed;
}

/* (analyze_internal.h) */
static int masgn_nests(const NodeTable *nt, int id) {
  static const char *const arrs[] = { "lefts", "rights" };
  for (int a = 0; a < 2; a++) {
    int n = 0;
    const int *v = nt_arr(nt, id, arrs[a], &n);
    for (int j = 0; j < n; j++) if (nt_kind(nt, v[j]) == NK_MultiTargetNode) return 1;
  }
  return 0;
}
/* `v&.to_ary`, private or not, as CRuby calls it; nil answers no to_ary
   and destructures as nil */
static int masgn_to_ary_call(NodeTable *nt, int v) {
  int tp = nt_new_node(nt, "CallNode");
  if (tp < 0) return -1;
  nt_node_set_ref(nt, tp, "receiver", v);
  nt_node_set_str(nt, tp, "name", "to_ary");
  /* (the row's implied call: with no to_ary yet, none made, ct_call_face; a nil answer keeps the value, which the
     destructure reads, NTM_KEEP) */
  nt_pass_flag_set(nt, tp, NT_PF_IMPLIED_CONV);
  nt_set_ignore_visibility(nt, tp, 1);
  nt_set_safe_nav(nt, tp, 1);
  nt_node_set_ref(nt, tp, "arguments", -1);
  nt_node_set_ref(nt, tp, "block", -1);
  return tp;
}
/* Masgn id becomes `(<the assignment> = v; tail)`, the assignment moved
   to a new node with its targets and value v; its targets' receivers and
   index arguments still run before the value */
static int masgn_to_ary_move(NodeTable *nt, int id, int v, int tail) {
  int mw = nt_new_node(nt, "MultiWriteNode"), stmts = nt_new_node(nt, "StatementsNode");
  if (mw < 0 || stmts < 0) return 0;
  static const char *const arrs[] = { "lefts", "rights" };
  for (int a = 0; a < 2; a++) {
    int n = 0;
    const int *t = nt_arr(nt, id, arrs[a], &n);
    nt_node_set_arr(nt, mw, arrs[a], t, n);
    nt_node_set_arr(nt, id, arrs[a], NULL, 0);
  }
  nt_node_set_ref(nt, mw, "rest", nt_ref(nt, id, "rest"));
  nt_node_set_ref(nt, mw, "value", v);
  nt_node_set_int(nt, mw, "node_line", nt_int(nt, id, "node_line", 0));
  int body[2] = { mw, tail };
  nt_node_set_arr(nt, stmts, "body", body, 2);
  nt_node_set_type(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", stmts);
  nt_node_set_ref(nt, id, "rest", -1);
  nt_node_set_ref(nt, id, "value", -1);
  return 1;
}
/* `(<name> = v)`, a temp of masgn id's scope */
static int masgn_to_ary_temp(Compiler *c, NodeTable *nt, int id, const char *name, int v) {
  int tw = nt_new_node(nt, "LocalVariableWriteNode"), ts = nt_new_node(nt, "StatementsNode");
  int tpar = nt_new_node(nt, "ParenthesesNode");
  if (tw < 0 || ts < 0 || tpar < 0) return -1;
  nt_node_set_str(nt, tw, "name", name); nt_node_set_ref(nt, tw, "value", v);
  nt_node_set_arr(nt, ts, "body", &tw, 1);
  nt_node_set_ref(nt, tpar, "body", ts);
  scope_local_intern(comp_scope_of(c, id), name);
  return tpar;
}
static int masgn_to_ary_read(NodeTable *nt, const char *name) {
  int r = nt_new_node(nt, "LocalVariableReadNode");
  if (r >= 0) nt_node_set_str(nt, r, "name", name);
  return r;
}
/* ...where the assignment's own value is read: it answers the object, not
   the Array, so masgn id becomes `(<the assignment> = (t = obj)&.to_ary;
   t)` on a temp (masgn_to_ary_move) */
/* `(t = v; t&.to_ary)`: the value held in the temp once, the conversion read
   from it, so the destructure that keeps the value where to_ary answers nil
   reads the temp, never runs the value's code again */
static int masgn_to_ary_held(Compiler *c, NodeTable *nt, int id, const char *name, int v) {
  int tw = nt_new_node(nt, "LocalVariableWriteNode"), rd = masgn_to_ary_read(nt, name);
  int ts = nt_new_node(nt, "StatementsNode"), tpar = nt_new_node(nt, "ParenthesesNode");
  int call = rd >= 0 ? masgn_to_ary_call(nt, rd) : -1;
  if (tw < 0 || ts < 0 || tpar < 0 || call < 0) return -1;
  nt_node_set_str(nt, tw, "name", name);
  nt_node_set_ref(nt, tw, "value", v);
  int both[2] = { tw, call };
  nt_node_set_arr(nt, ts, "body", both, 2);
  nt_node_set_ref(nt, tpar, "body", ts);
  scope_local_intern(comp_scope_of(c, id), name);
  return tpar;
}
static int masgn_to_ary_kept(Compiler *c, NodeTable *nt, int id, int value, int hold) {
  char tname[48];
  snprintf(tname, sizeof tname, "__mta_%s", comp_node_tag(c, id));
  int tr2 = masgn_to_ary_read(nt, tname), tp;
  if (hold) tp = masgn_to_ary_held(c, nt, id, tname, value);
  else {
    int tpar = masgn_to_ary_temp(c, nt, id, tname, value);
    tp = tpar >= 0 ? masgn_to_ary_call(nt, tpar) : -1;
  }
  return tr2 >= 0 && tp >= 0 && masgn_to_ary_move(nt, id, tp, tr2);
}
/* May an element of the Array a to_ary answers be an object that
   converts in turn? A nested target would destructure it, and the
   desugar converts only what it can name, so such a value is left whole. */
static int masgn_element_may_convert(Compiler *c, int id, TyKind e) {
  return ty_is_untyped(e) ||
         (ty_is_object(e) && cplan_to_ary_table_method(c, id, -1, ty_object_class(e)) >= 0);
}
/* ...and the elements of a literal value a nested target destructures
   (`a, (b, c) = 1, obj`): a left target takes the element at its index, a
   right one (after a rest) the element counted from the end, where that
   is past the left targets' elements (fewer elements leave it nil). An
   element whose to_ary may answer nil (*hold of cplan_typed_to_ary_held)
   is left whole: the nested target converts it boxed at its own level
   (emit_massign_poly_target), which keeps the element where the answer is
   nil, as CRuby does. */
static int masgn_to_ary_nested(Compiler *c, NodeTable *nt, int id, int value) {
  int changed = 0, ln = 0, rn = 0, en = 0;
  const int *els = nt_arr(nt, value, "elements", &en);
  int rest = nt_ref(nt, id, "rest") >= 0;
  for (int side = 0; side < 2; side++) {
    const int *ts = nt_arr(nt, id, side ? "rights" : "lefts", side ? &rn : &ln);
    for (int j = 0, n = side ? rn : ln; j < n; j++) {
      int e = side ? (rest ? (en - rn > ln ? en - rn : ln) + j : -1) : j;
      int tp, hold = 0, boxed = 0;
      els = nt_arr(nt, value, "elements", &en);
      int mi = e < 0 || e >= en || nt_kind(nt, ts[j]) != NK_MultiTargetNode ? -1
             : cplan_typed_to_ary_held(c, infer_type(c, els[e]), ts[j], NTI_YIELDED, &boxed, &hold);
      /* Converting one element here would run before later expressions
         and before earlier stores, including the rest target. Leave
         conversion to the targets. A kept result still needs its temps. */
      if ((en > 1 || side) && (mi >= 0 || boxed)) return !an_node_dropped(c, id);
      if (mi < 0 || hold || (masgn_nests(nt, ts[j]) && masgn_element_may_convert(c, id, ty_array_elem(c->scopes[mi].ret))) ||
          (tp = masgn_to_ary_call(nt, els[e])) < 0) continue;
      int *nels = sp_xmalloc(sizeof(int) * (size_t)en);
      memcpy(nels, els, sizeof(int) * (size_t)en);
      nels[e] = tp;
      nt_node_set_arr(nt, value, "elements", nels, en);
      free(nels);
      ts = nt_arr(nt, id, side ? "rights" : "lefts", side ? &rn : &ln);
      changed = 1;
    }
  }
  return changed;
}
/* ...where such an assignment's own value is read: it answers the
   literal's elements as they were, not the converted ones (orig, before
   masgn_to_ary_nested), so each element is kept in a temp as the value
   evaluates it and the assignment answers the temps: `a, (b, c) = 1, obj`
   becomes `(<the assignment> = (t0 = 1), (t1 = obj)&.to_ary; [t0, t1])` */
static int masgn_to_ary_nested_kept(Compiler *c, NodeTable *nt, int id, int value, const int *orig, int en) {
  int n = 0, arr = nt_new_node(nt, "ArrayNode");
  const int *cur = nt_arr(nt, value, "elements", &n);
  if (arr < 0 || n != en) return 0;
  int *nels = sp_xmalloc(sizeof(int) * (size_t)(2 * en + 1));
  int *reads = nels + en;
  memcpy(nels, cur, sizeof(int) * (size_t)en);
  int ok = 1;
  for (int i = 0; i < en && ok; i++) {
    char tname[64];
    snprintf(tname, sizeof tname, "__mtv_%s_%d", comp_node_tag(c, id), i);
    int t = masgn_to_ary_temp(c, nt, id, tname, orig[i]);
    reads[i] = masgn_to_ary_read(nt, tname);
    ok = t >= 0 && reads[i] >= 0;
    /* a converted element is `orig&.to_ary` (masgn_to_ary_call): the
       call now takes the temp */
    if (ok && nels[i] != orig[i]) nt_node_set_ref(nt, nels[i], "receiver", t);
    else if (ok) nels[i] = t;
  }
  if (ok) {
    nt_node_set_arr(nt, value, "elements", nels, en);
    nt_node_set_arr(nt, arr, "elements", reads, en);
    ok = masgn_to_ary_move(nt, id, value, arr);
  }
  free(nels);
  return ok;
}
/* A multiple assignment CRuby destructures through a to_ary of the
   program's (cplan_typed_to_ary) took the object as the one element: `a, b =
   obj` now reads `obj&.to_ary`, where the assignment's value is thrown away
   (an_node_dropped), or the temp form where it is read
   (masgn_to_ary_kept); a nested target, the element of a literal value
   (masgn_to_ary_nested), with temps where the value is read
   (masgn_to_ary_nested_kept). A value whose Array may hold an object a nested
   target would have to convert in turn is left whole
   (masgn_element_may_convert). The store evidence of the targets is made
   again from the Array (desugar_masgn_store_evidence passes an object
   value by). */
int desugar_masgn_to_ary(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0, n0 = nt->count;
  for (int id = comp_kind_first(c, NK_MultiWriteNode); id >= 0 && id < n0; id = comp_kind_next(c, id)) {
    if (nt_kind(nt, id) != NK_MultiWriteNode) continue;
    int value = nt_ref(nt, id, "value"), base = nt->count, did = 0, tp, mi, hold = 0;
    if (value < 0) continue;
    if (masgn_tuple_rhs(nt, value)) {
      int en = 0;
      const int *els = nt_arr(nt, value, "elements", &en);
      int *orig = sp_xmalloc(sizeof(int) * (size_t)(en + 1));
      memcpy(orig, els, sizeof(int) * (size_t)en);
      did = masgn_to_ary_nested(c, nt, id, value);
      if (did && !an_node_dropped(c, id)) did = masgn_to_ary_nested_kept(c, nt, id, value, orig, en);
      free(orig);
    }
    else if (nt_kind(nt, value) != NK_ArrayNode && (mi = cplan_typed_to_ary_held(c, infer_type(c, value), id, value, NULL, &hold)) >= 0 &&
             !(masgn_nests(nt, id) && masgn_element_may_convert(c, id, ty_array_elem(c->scopes[mi].ret)))) {
      char hname[48];
      snprintf(hname, sizeof hname, "__mth_%s", comp_node_tag(c, id));
      if (!an_node_dropped(c, id)) did = masgn_to_ary_kept(c, nt, id, value, hold);
      else if ((tp = hold ? masgn_to_ary_held(c, nt, id, hname, value) : masgn_to_ary_call(nt, value)) >= 0) { nt_node_set_ref(nt, id, "value", tp); did = 1; }
    }
    if (!did) continue;
    if (nt_kind(nt, id) == NK_MultiWriteNode) nt_pass_flag_clear(nt, id, NT_PF_MASGN_EV);
    comp_stamp_scope_from(c, base, id);
    changed = 1;
  }
  return changed;
}

/* A multiple assignment with a setter on a class or module among its
   targets (`old, I18n.config = I18n.config, I18nProxy.new(...)`, which
   Rails' ActionView::Rendering#process writes): the emitters store into an
   object's writer only, and refused the Class receiver. The setter's
   element goes to a temp the assignment writes in its place, and the
   setter runs on the temp right after: `old, t = a, b; I18n.config = t`.
   Every element is still read before any target is written. CRuby reads
   every target's receiver and key first, left to right, then the values,
   then writes the targets left to right, and a class's setter can see a
   global, an ivar or another setter's effect (`K.a, $g = 1, :new`: the
   setter reads the old $g). So where every target can be written from a
   temp (masgn_late_target), they all are, in their order, and each
   receiver or key that is not self, a constant or a literal is read into a
   temp ahead of the values. When a target cannot move (a nested group, a
   splat or block argument operand), only the class setters move, as
   before, and only where the assignment's value is dropped. Where it is
   read, the right side is held in a temp the assignment destructures and
   read again as the answer. */
static int masgn_class_setter_target(const NodeTable *nt, int t) {
  if (nt_kind(nt, t) != NK_CallTargetNode) return 0;
  int r = nt_ref(nt, t, "receiver");
  NodeKind rk = r >= 0 ? nt_kind(nt, r) : NK_NONE;
  return (nt_is_const_ref_kind(rk)) && name_is_plain_setter(nt_str(nt, t, "name"));
}
/* Is target t a read-only global (ro_raise, desugar_readonly_gvar_write), or a nested list that holds one? */
static int masgn_holds_readonly(const NodeTable *nt, int t) {
  if (t < 0) return 0;
  NodeKind k = nt_kind(nt, t);
  if (k == NK_GlobalVariableTargetNode) return nt_ref(nt, t, "ro_raise") >= 0;
  if (k == NK_SplatNode) return masgn_holds_readonly(nt, nt_ref(nt, t, "expression"));
  if (k != NK_MultiTargetNode) return 0;
  int n = 0, m = 0;
  const int *l = nt_arr(nt, t, "lefts", &n), *r = nt_arr(nt, t, "rights", &m);
  for (int i = 0; i < n + m; i++) if (masgn_holds_readonly(nt, i < n ? l[i] : r[i - n])) return 1;
  return masgn_holds_readonly(nt, nt_ref(nt, t, "rest"));
}
/* ...or a plain setter on a builtin value the store of a multiple
   assignment takes no route for (a Thread's or a Fiber's attr_accessor
   the program adds: `old, t.state = t.state, :b`): written after the
   values as a single setter call, as a class setter is. So is a global the
   runtime keeps (`old, $stdout = $stdout, io`), whose write is its own */
static int masgn_moved_target(Compiler *c, int t) {
  const NodeTable *nt = c->nt;
  if (masgn_holds_readonly(nt, t)) return 1;
  if (masgn_class_setter_target(nt, t)) return 1;
  if (nt_kind(nt, t) == NK_GlobalVariableTargetNode) return nt_str(nt, t, "name") && is_checked_gvar_name(nt_str(nt, t, "name"));
  if (nt_kind(nt, t) != NK_CallTargetNode || !name_is_plain_setter(nt_str(nt, t, "name"))) return 0;
  int r = nt_ref(nt, t, "receiver");
  if (r < 0 || nt_kind(nt, r) == NK_SelfNode) return 0;
  TyKind rt = infer_type(c, r);
  const char *nm = nt_str(nt, t, "name");
  /* (a value typed as the reopened builtin class itself, or a boxed one it
     may be, `scope.current` of `Thread` or `Fiber`: the boxed store's arm
     for it names a struct the program does not have) */
  if (ty_is_object(rt)) {
    int k = ty_object_class(rt);
    return k >= 0 && k < c->nclasses && c->classes[k].name && is_builtin_reopen(c->classes[k].name);
  }
  if (rt == TY_POLY) {
    for (int k = 0; k < c->nclasses; k++)
      if (c->classes[k].name && is_builtin_reopen(c->classes[k].name) && !cls_fact_excludes(c, r, k) &&
          call_target(c, -1, k, nm, 0, NULL) >= 0) return 1;
    return 0;
  }
  return !ty_is_untyped(rt) && rt != TY_NIL;
}
/* A receiver or index argument a late target can keep: any expression but
   a splat, keyword hash or block argument. self, a constant and a literal
   read the same at any time; anything else masgn_pre_read reads ahead of
   the values */
static int masgn_late_operand(Compiler *c, int mwid, int r) {
  (void)mwid;
  const NodeTable *nt = c->nt;
  switch (r >= 0 ? nt_kind(nt, r) : NK_NONE) {
  case NK_NONE: case NK_SplatNode: case NK_KeywordHashNode: case NK_BlockArgumentNode:
    return 0;
  default: return 1;
  }
}
/* The operand r of a late target as the target will read it: anything but
   self, a constant or a literal goes to a temp written ahead of the values
   (`__mwr_ = o`, put on pre), and its read of the temp stands in its place;
   those three read the same later. -1 when the table is full. */
static int masgn_pre_read(Compiler *c, int id, int r, int **pre, int *npre) {
  NodeTable *nt = (NodeTable *)c->nt;
  switch (nt_kind(nt, r)) {
  case NK_SelfNode: case NK_ConstantReadNode: case NK_ConstantPathNode: case NK_IntegerNode:
  case NK_SymbolNode: case NK_StringNode: case NK_NilNode: case NK_TrueNode: case NK_FalseNode:
    return r;
  default: break;
  }
  char tname[64];
  snprintf(tname, sizeof tname, "__mwr_%s_%d", comp_node_tag(c, id), *npre);
  int w = nt_new_node(nt, "LocalVariableWriteNode"), rd = nt_new_node(nt, "LocalVariableReadNode");
  if (w < 0 || rd < 0) return -1;
  nt_node_set_str(nt, w, "name", tname);
  nt_node_set_ref(nt, w, "value", r);
  nt_node_set_int(nt, w, "node_line", nt_int(nt, id, "node_line", 0));
  nt_node_set_str(nt, rd, "name", tname);
  scope_local_intern(comp_scope_of(c, id), tname);
  *pre = sp_xrealloc(*pre, sizeof(int) * (size_t)(*npre + 1));
  (*pre)[(*npre)++] = w;
  return rd;
}
/* A nested target group of variables alone (`(a, *b)`): it is written late as an assignment of its own */
static int masgn_late_group(const NodeTable *nt, int t) {
  static const char *const arrs[] = { "lefts", "rights" };
  for (int a = 0; a < 2; a++) {
    int n = 0; const int *l = nt_arr(nt, t, arrs[a], &n);
    for (int i = 0; i < n; i++) {
      NodeKind k = nt_kind(nt, l[i]);
      if (k != NK_LocalVariableTargetNode && k != NK_InstanceVariableTargetNode && k != NK_GlobalVariableTargetNode &&
          k != NK_ClassVariableTargetNode && !(k == NK_MultiTargetNode && masgn_late_group(nt, l[i]))) return 0;
    }
  }
  int r = nt_ref(nt, t, "rest"), e = r >= 0 && nt_kind(nt, r) == NK_SplatNode ? nt_ref(nt, r, "expression") : -1;
  NodeKind k = e >= 0 ? nt_kind(nt, e) : NK_NONE;
  return e < 0 || k == NK_LocalVariableTargetNode || k == NK_InstanceVariableTargetNode ||
         k == NK_GlobalVariableTargetNode || k == NK_ClassVariableTargetNode;
}
/* A target after the first class setter that can be written from a temp
   after the assignment, with the same result: a variable, a plain setter
   on a constant or on an operand above, or an index on such operands */
static int masgn_late_target(Compiler *c, int mwid, int t) {
  const NodeTable *nt = c->nt;
  switch (nt_kind(nt, t)) {
  case NK_LocalVariableTargetNode: case NK_InstanceVariableTargetNode:
  case NK_GlobalVariableTargetNode: case NK_ClassVariableTargetNode:
    return 1;
  case NK_MultiTargetNode: return masgn_late_group(nt, t);
  case NK_CallTargetNode: {
    if (masgn_class_setter_target(nt, t)) return 1;
    return name_is_plain_setter(nt_str(nt, t, "name")) && masgn_late_operand(c, mwid, nt_ref(nt, t, "receiver"));
  }
  case NK_IndexTargetNode: {
    if (!masgn_late_operand(c, mwid, nt_ref(nt, t, "receiver"))) return 0;
    int n; const int *av = nt_call_args(nt, t, &n);
    for (int i = 0; i < n; i++) if (!masgn_late_operand(c, mwid, av[i])) return 0;
    return n > 0;
  }
  default: return 0;
  }
}
/* The statement that writes target `t` from the temp read `rd`: the
   setter call, or the variable target turned into its write */
static int masgn_late_write(Compiler *c, int id, int t, int rd, int **pre, int *npre) {
  NodeTable *nt = (NodeTable *)c->nt;
  NodeKind k = nt_kind(nt, t);
  if (k == NK_CallTargetNode || k == NK_IndexTargetNode) {
    int recv = nt_ref(nt, t, "receiver");
    if (recv >= 0 && (recv = masgn_pre_read(c, id, recv, pre, npre)) < 0) return -1;
    int ia = k == NK_IndexTargetNode ? nt_ref(nt, t, "arguments") : -1, n = 0;
    const int *iv = ia >= 0 ? nt_arr(nt, ia, "arguments", &n) : NULL;
    int *av = sp_xmalloc(sizeof(int) * (size_t)(n + 1));
    for (int i = 0; i < n; i++) av[i] = iv[i];   /* copy before the table grows */
    for (int i = 0; i < n; i++)
      if ((av[i] = masgn_pre_read(c, id, av[i], pre, npre)) < 0) { free(av); return -1; }
    av[n] = rd;
    int args = nt_new_node(nt, "ArgumentsNode"), call = nt_new_node(nt, "CallNode");
    if (args < 0 || call < 0) { free(av); return -1; }
    nt_node_set_arr(nt, args, "arguments", av, n + 1);
    free(av);
    nt_node_set_str(nt, call, "name", k == NK_IndexTargetNode ? "[]=" : nt_str(nt, t, "name"));
    nt_node_set_ref(nt, call, "receiver", recv);
    nt_node_set_ref(nt, call, "arguments", args);
    nt_node_set_int(nt, call, "node_line", nt_int(nt, id, "node_line", 0));
    /* `self.c = v` reaches a private writer, as the target did */
    nt_set_ignore_visibility(nt, call, nt_ignore_visibility(nt, t));
    return call;
  }
  /* (a read-only global: the raise that stands for its store, desugar_readonly_gvar_write) */
  if (k == NK_GlobalVariableTargetNode && nt_ref(nt, t, "ro_raise") >= 0) return nt_ref(nt, t, "ro_raise");
  nt_node_set_type(nt, t, k == NK_MultiTargetNode ? "MultiWriteNode"
                        : k == NK_LocalVariableTargetNode ? "LocalVariableWriteNode"
                        : k == NK_InstanceVariableTargetNode ? "InstanceVariableWriteNode"
                        : k == NK_GlobalVariableTargetNode ? "GlobalVariableWriteNode" : "ClassVariableWriteNode");
  nt_node_set_ref(nt, t, "value", rd);
  return t;
}
/* 0 when the assignment has no class setter; 2 when every target can move
   after the values (masgn_late_target); 1 otherwise, where only the class
   setters move */
static int masgn_class_setters_movable(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int n = 0, m = 0, seen = 0, all = 1;
  const int *l = nt_arr(nt, id, "lefts", &n), *r = nt_arr(nt, id, "rights", &m);
  int rest = nt_ref(nt, id, "rest");
  for (int i = 0; i < n + 1 + m; i++) {
    int t = i < n ? l[i] : i == n ? rest : r[i - n - 1];
    if (t < 0) continue;
    if (i == n) {   /* `*r`: its target moves; a bare `*` or `a, =` has none */
      if (nt_kind(nt, t) != NK_SplatNode) continue;
      int e = nt_ref(nt, t, "expression");
      if (e >= 0 && !masgn_late_target(c, id, e)) all = 0;
      if (e >= 0 && !masgn_class_setter_target(nt, e) && masgn_moved_target(c, e)) seen = 1;
      continue;
    }
    if (masgn_moved_target(c, t)) seen = 1;
    if (!masgn_late_target(c, id, t)) all = 0;
  }
  return !seen ? 0 : all ? 2 : 1;
}
int desugar_masgn_class_setters(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0, n0 = nt->count;
  static const char *const arrs[] = { "lefts", "rights" };
  for (int id = comp_kind_first(c, NK_MultiWriteNode); id >= 0 && id < n0; id = comp_kind_next(c, id)) {
    if (nt_kind(nt, id) != NK_MultiWriteNode || nt_ref(nt, id, "value") < 0) continue;
    int mv = masgn_class_setters_movable(c, id), full = mv == 2, used = !an_node_dropped(c, id);
    if (!mv || (used && !full)) continue;
    int base = nt->count, nset = 0, ok = 1, seen = full, npre = 0;
    int *sets = NULL, *pre = NULL;
    int mw = nt_new_node(nt, "MultiWriteNode"), stmts = nt_new_node(nt, "StatementsNode");
    if (mw < 0 || stmts < 0) continue;
    int rest = nt_ref(nt, id, "rest");
    for (int a = 0; a < 2 && ok; a++) {
      int n = 0; const int *t0 = nt_arr(nt, id, arrs[a], &n);
      int *t = sp_xmalloc(sizeof(int) * (size_t)(n + 1));
      memcpy(t, t0, sizeof(int) * (size_t)n);   /* copy before the table grows */
      /* the rest sits between the lefts and the rights */
      int nslot = a == 0 ? n + 1 : n;
      for (int i = 0; i < nslot && ok; i++) {
        int slot = a == 0 && i == n ? -2 : i;
        int tg = slot == -2 ? (rest >= 0 && nt_kind(nt, rest) == NK_SplatNode ? nt_ref(nt, rest, "expression") : -1) : t[i];
        if (tg < 0) continue;
        int move_tg = slot == -2 ? (!masgn_class_setter_target(nt, tg) && masgn_moved_target(c, tg)) : masgn_moved_target(c, tg);
        if (!seen && move_tg) seen = 1;
        if (!seen || (!full && !move_tg)) continue;
        char tname[128];
        snprintf(tname, sizeof tname, "__mwc_%s_%d_%d", comp_node_tag(c, id), a, slot == -2 ? n : i);
        int lt = nt_new_node(nt, "LocalVariableTargetNode"), rd = nt_new_node(nt, "LocalVariableReadNode");
        if (lt < 0 || rd < 0) { ok = 0; break; }
        nt_node_set_str(nt, lt, "name", tname);
        nt_node_set_str(nt, rd, "name", tname);
        int w = masgn_late_write(c, id, tg, rd, &pre, &npre);
        if (w < 0) { ok = 0; break; }
        scope_local_intern(comp_scope_of(c, id), tname);
        if (slot == -2) nt_node_set_ref(nt, rest, "expression", lt);
        else t[i] = lt;
        sets = sp_xrealloc(sets, sizeof(int) * (size_t)(nset + 2));
        sets[1 + nset++] = w;
      }
      nt_node_set_arr(nt, mw, arrs[a], t, n);
      free(t);
    }
    if (!ok || !nset) { free(sets); free(pre); continue; }
    nt_node_set_ref(nt, mw, "rest", rest);
    nt_node_set_ref(nt, mw, "value", nt_ref(nt, id, "value"));
    nt_node_set_int(nt, mw, "node_line", nt_int(nt, id, "node_line", 0));
    /* A read assignment answers its right side: that value is held in a
       temp the assignment destructures, and read again as the answer. */
    int vw = -1, vtail = -1;
    if (used) {
      char vname[64];
      snprintf(vname, sizeof vname, "__mwv_%s", comp_node_tag(c, id));
      int vrd = nt_new_node(nt, "LocalVariableReadNode");
      vw = nt_new_node(nt, "LocalVariableWriteNode");
      vtail = nt_new_node(nt, "LocalVariableReadNode");
      if (vrd < 0 || vw < 0 || vtail < 0) { free(sets); free(pre); continue; }
      nt_node_set_str(nt, vw, "name", vname);
      nt_node_set_ref(nt, vw, "value", nt_ref(nt, id, "value"));
      nt_node_set_int(nt, vw, "node_line", nt_int(nt, id, "node_line", 0));
      nt_node_set_str(nt, vrd, "name", vname);
      nt_node_set_str(nt, vtail, "name", vname);
      nt_node_set_ref(nt, mw, "value", vrd);
      scope_local_intern(comp_scope_of(c, id), vname);
    }
    /* (a dropped one that ends in such a global's write answers nil, not the write, which is a statement alone) */
    if (vtail < 0 && nset && nt_kind(nt, sets[nset]) == NK_GlobalVariableWriteNode &&
        is_checked_gvar_name(nt_str(nt, sets[nset], "name")) && (vtail = nt_new_node(nt, "NilNode")) < 0) {
      free(sets); free(pre);
      continue;
    }
    sets[0] = mw;
    int nbody = npre + (vw >= 0) + nset + 1 + (vtail >= 0), nb = 0;
    int *body = sp_xmalloc(sizeof(int) * (size_t)nbody);
    for (int i = 0; i < npre; i++) body[nb++] = pre[i];
    if (vw >= 0) body[nb++] = vw;
    for (int i = 0; i <= nset; i++) body[nb++] = sets[i];
    if (vtail >= 0) body[nb++] = vtail;
    nt_node_set_arr(nt, stmts, "body", body, nbody);
    free(body);
    free(sets);
    free(pre);
    for (int a = 0; a < 2; a++) nt_node_set_arr(nt, id, arrs[a], NULL, 0);
    nt_node_set_type(nt, id, "ParenthesesNode");
    nt_node_set_ref(nt, id, "body", stmts);
    nt_node_set_ref(nt, id, "rest", -1);
    nt_node_set_ref(nt, id, "value", -1);
    comp_stamp_scope_from(c, base, id);
    changed = 1;
  }
  return changed;
}
