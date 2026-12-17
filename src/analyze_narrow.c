/* analyze_narrow.c -- post-fixpoint narrowing of individual reads in
   rescue arms, after nil checks and under class guards. */
#include "analyze_internal.h"
#include "call_plan.h"

/* ---- `rescue K => e`: an arm's reads take that arm's class (#4343) --------
   A name bound by two rescue arms interns to ONE LocalVar, so the slot cannot
   take either arm's class and lands on plain TY_EXCEPTION -- and a call naming
   a method only the user class owns then had no route at all and stopped the
   build. A read inside an arm still knows which class it is: the arm names it.
   Every user exception subclass's struct opens with the sp_Exception header,
   so reading the binding as that class there is a pointer cast, not a guess.

   Marked in c->nilnarrow, the same read-site table the nil and is_a? guards
   use, for every call on the binding inside the arm, the builtin exception
   surface's (#message, #backtrace) too: the arm's class is what the object
   is there, whatever answers the name. A slot already specialized to one
   class needs nothing. */
static int nng_has_write(Compiler *c, int root, const char *pn);

static void nrar_mark_calls(Compiler *c, int root, Scope *s, const char *nm, TyKind t) {
  if (root < 0) return;
  const NodeTable *nt = c->nt;
  NodeKind ty_k = nt_kind(nt, root);
  if (ty_k == NK_NONE) return;
  /* a nested def has its own scope and its own `e`; the walk stops there */
  if (nt_is_class_mod_def_kind(ty_k))
    return;
  if (ty_k == NK_CallNode) {
    int recv = nt_ref(nt, root, "receiver");
    NodeKind rk = nt_kind(nt, recv);
    const char *mn = nt_str(nt, root, "name");
    if (rk == NK_LocalVariableReadNode && mn) {
      const char *rn = nt_str(nt, recv, "name");
      if (rn && sp_streq(rn, nm) && comp_scope_of(c, recv) == s)
        comp_set_nilnarrow(c, recv, t);
    }
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, root); nt_child_next(nt, &_ci, &_ch); ) nrar_mark_calls(c, _ch, s, nm, t); }
}

void narrow_rescue_arm_reads(Compiler *c) {
  const NodeTable *nt = c->nt;
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k != NK_RescueNode) continue;
    int ref = nt_ref(nt, id, "reference");
    if (ref < 0 ||
        nt_kind(nt, ref) != NK_LocalVariableTargetNode) continue;
    const char *nm = nt_str(nt, ref, "name");
    if (!nm) continue;
    /* exactly one named class, and a user exception subclass */
    int nexc = 0;
    const int *exc = nt_arr(nt, id, "exceptions", &nexc);
    if (nexc != 1) continue;
    NodeKind en_k = nt_kind(nt, exc[0]);
    if (!nt_is_const_ref_kind(en_k))
      continue;
    int cid = const_node_match_class(c, exc[0]);
    if (cid < 0 || !class_is_exc_subclass(c, cid)) continue;
    Scope *vsc = comp_scope_of(c, ref);
    LocalVar *lv = vsc ? scope_local(vsc, nm) : NULL;
    /* only the slot the arms could not agree on: a specialized one already
       reads as its class, and a builtin-typed one is what this repairs */
    if (!lv || lv->type != TY_EXCEPTION) continue;
    int body = nt_ref(nt, id, "statements");
    /* an arm that reassigns the name is no longer holding what it caught:
       the cast would be reading a class the value never was */
    if (nng_has_write(c, body, nm)) continue;
    nrar_mark_calls(c, body, vsc, nm, ty_object(cid));
  }
}

/* ---- `return <expr> if p.nil?` guard narrowing (#1661) --------------------
   A method whose call sites pass `T | nil` types its parameter poly (T has no
   first-class nullable slot: String, Time, ...). When the body OPENS with
   early-return nil guards on that parameter and never reassigns it, every
   read after the guard is provably non-nil: mark those read nodes with the
   non-nil type in c->nilnarrow. infer_type returns the narrowed type for the
   marked reads and codegen unboxes the poly slot at each read site, so the
   rest of the body (and the method's return) type as T. */

static void nng_mark_reads(Compiler *c, int root, Scope *s, const char *pn, TyKind t) {
  if (root < 0) return;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, root);
  if (k == NK_LocalVariableReadNode) {
    const char *nm = nt_str(nt, root, "name");
    /* only reads owned by the method scope itself: a block-interior read goes
       through capture plumbing and keeps the poly slot (sound, just unnarrowed) */
    if (nm && sp_streq(nm, pn) && comp_scope_of(c, root) == s)
      comp_set_nilnarrow(c, root, t);
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, root); nt_child_next(nt, &_ci, &_ch); ) nng_mark_reads(c, _ch, s, pn, t); }
}

/* Any write/target of `pn` anywhere in the method disables narrowing (it
   could re-store nil, or another type, after the guard). */
static int nng_has_write(Compiler *c, int root, const char *pn) {
  if (root < 0) return 0;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, root);
  if ((k == NK_LocalVariableWriteNode || k == NK_LocalVariableTargetNode ||
             k == NK_LocalVariableOperatorWriteNode || k == NK_LocalVariableOrWriteNode ||
             k == NK_LocalVariableAndWriteNode)) {
    const char *nm = nt_str(nt, root, "name");
    if (nm && sp_streq(nm, pn)) return 1;
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, root); nt_child_next(nt, &_ci, &_ch); ) if (nng_has_write(c, _ch, pn)) return 1; }
  return 0;
}

/* Does a block or lambda in the body `root` write the local pn? Such a
   write can run anywhere a call of it does -- after an is_a? guard or a
   `when` test and before a read in its arm -- so no arm narrows pn. Told
   lexically: a lambda's body can share its method's scope. */
static int isa_captured_write_in(Compiler *c, int root, const char *pn, int nested) {
  if (root < 0) return 0;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, root);
  if (k == NK_BlockNode || k == NK_LambdaNode) nested = 1;
  if (nested && (k == NK_LocalVariableWriteNode || k == NK_LocalVariableTargetNode ||
                 k == NK_LocalVariableOperatorWriteNode || k == NK_LocalVariableOrWriteNode ||
                 k == NK_LocalVariableAndWriteNode)) {
    const char *nm = nt_str(nt, root, "name");
    if (nm && sp_streq(nm, pn)) return 1;
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, root); nt_child_next(nt, &_ci, &_ch); ) if (isa_captured_write_in(c, _ch, pn, nested)) return 1; }
  return 0;
}
static int isa_captured_write(Compiler *c, int root, Scope *s, const char *pn) {
  (void)s;
  return isa_captured_write_in(c, root, pn, 0);
}

/* `return <expr> if p.nil?` (modifier or block form, no else) on a poly
   param of scope `s`: returns the param name, else NULL. */
static const char *nng_guard_param(Compiler *c, Scope *s, int st) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, st);
  if (k != NK_IfNode) return NULL;
  if (nt_ref(nt, st, "subsequent") >= 0) return NULL;
  int pred = nt_ref(nt, st, "predicate");
  if (pred < 0 || nt_kind(nt, pred) != NK_CallNode) return NULL;
  const char *cn = nt_str(nt, pred, "name");
  if (!cn || !sp_streq(cn, "nil?")) return NULL;
  if (nt_ref(nt, pred, "arguments") >= 0) return NULL;
  int recv = nt_ref(nt, pred, "receiver");
  if (recv < 0 || nt_kind(nt, recv) != NK_LocalVariableReadNode) return NULL;
  const char *pn = nt_str(nt, recv, "name");
  if (!pn) return NULL;
  LocalVar *lv = scope_local(s, pn);
  if (!lv || !lv->is_param || lv->is_block_param || lv->type != TY_POLY) return NULL;
  int thb = nt_ref(nt, st, "statements");
  int n = 0;
  const int *a = thb >= 0 ? nt_arr(nt, thb, "body", &n) : NULL;
  if (!a || n != 1) return NULL;
  NodeKind rt2_k = nt_kind(nt, a[0]);
  if (rt2_k != NK_ReturnNode) return NULL;
  return pn;
}

/* ---- `if v.is_a?(K)` occurrence typing ------------------------------------
   A poly local/param unioned across several concrete types cannot dispatch a
   method that only SOME members define -- `v.to_a` where v is Array | String
   aborts at runtime "undefined method 'to_a' for poly". An `is_a?(K)` guard
   proves the runtime type inside its then-branch, so reads of v there can be
   narrowed to K's concrete type (unboxed at the read site, the same machinery
   `return .. if p.nil?` uses). The runtime is_a? check makes the unbox sound. */

/* Map a guard class name to the concrete narrowed type, or TY_UNKNOWN.
   is_a?(Integer) holds for a Bignum too, which TY_INT (one machine word)
   cannot carry: a narrowed read unboxed a Bignum's pointer for its value.
   An Integer method's body (builtins/integer.rb, desugared under the
   "__int_" prefix) is written for both representations and narrows to
   TY_BIGINT, which holds every Integer, so gcd's and lcm's arithmetic stays
   exact; elsewhere the reads stay boxed, where the boxed dispatch answers
   for both. */
static TyKind isa_narrow_type(Compiler *c, int arg, const Scope *s) {
  const NodeTable *nt = c->nt;
  const char *cn = key_name(c, arg);
  NodeKind ak = nt_kind(nt, arg);
  if (!cn) return TY_UNKNOWN;
  /* A user class with no subclass: is_a?(K) proves the exact class, so the
     read unboxes to K and its calls bind statically. A subclass instance
     would also pass, and K's static dispatch would skip its overrides. */
  int ci = nt_is_const_ref_kind(ak) ? const_node_class_index(c, arg) : -1;
  if (ci >= 0 && !comp_class_in_namespace(c, ci) &&
      (is_builtin_class_name(c->classes[ci].name) || is_builtin_module_name(c->classes[ci].name))) {
    cn = c->classes[ci].name;
    ci = -1;
  }
  if (ci < 0 && nt_is_const_ref_kind(ak)) {
    const char *bn = const_node_builtin_name(c, arg);
    if (bn) cn = bn;
  }
  if (ci >= 0) {
    const ClassInfo *k = &c->classes[ci];
    if (!(class_def_is_class(c->nt, k->def_node) &&
          !k->is_builtin_const && !k->is_native_class && k->ary_root <= 0 &&
          !class_has_subclass(c, ci)))
      return TY_UNKNOWN;
    /* Not when a user is_a?/kind_of? can answer true for another class. */
    if (an_user_defines_or_reads(c, "is_a?") || an_user_defines_or_reads(c, "kind_of?"))
      return TY_UNKNOWN;
    /* Not one with a mixin on its chain: narrowing runs after the fixpoint,
       too late to bring in a module's methods (Enumerable#min) for the
       narrowed call, which then has no method to bind. */
    for (int a = ci; a >= 0; a = c->classes[a].parent) {
      const ClassInfo *ak = &c->classes[a];
      if (ak->nincluded_mods || ak->nincluded_mod_names ||
          ak->enum_inc_at || ak->cmp_inc_at ||
          ak->cmp_prepended || ak->enum_prepended)
        return TY_UNKNOWN;
    }
    return ty_object(ci);
  }
  if (sp_streq(cn, "Array")) return TY_POLY_ARRAY;
  if (sp_streq(cn, "String")) return TY_STRING;
  if (is_integer_class_name(cn))
    return s->name && strncmp(s->name, "__int_", 6) == 0 ? TY_BIGINT : TY_UNKNOWN;
  if (sp_streq(cn, "Float")) return TY_FLOAT;
  if (sp_streq(cn, "Symbol")) return TY_SYMBOL;
  return TY_UNKNOWN;
}

/* predicate `v.is_a?(K)` / `v.kind_of?(K)` on a poly local v of scope s:
   returns v's name and sets *out_t to the narrowed type, else NULL. */
static const char *isa_guard_local(Compiler *c, int pred, Scope *s, TyKind *out_t) {
  const NodeTable *nt = c->nt;
  if (pred < 0 || nt_kind(nt, pred) != NK_CallNode) return NULL;
  const char *cn = nt_str(nt, pred, "name");
  if (!cn || (!sp_streq(cn, "is_a?") && !sp_streq(cn, "kind_of?"))) return NULL;
  int recv = nt_ref(nt, pred, "receiver");
  if (recv < 0 || nt_kind(nt, recv) != NK_LocalVariableReadNode) return NULL;
  const char *pn = nt_str(nt, recv, "name");
  if (!pn || comp_scope_of(c, recv) != s) return NULL;
  LocalVar *lv = scope_local(s, pn);
  if (!lv || lv->type != TY_POLY) return NULL;   /* only a poly local narrows */
  int an; const int *av = nt_call_args(nt, pred, &an);
  if (an != 1 || !av || nt_kind(nt, av[0]) != NK_ConstantReadNode) return NULL;
  TyKind t = isa_narrow_type(c, av[0], s);
  if (t == TY_UNKNOWN) return NULL;
  *out_t = t;
  return pn;
}

/* Array methods that neither change the receiver nor hand it on: the result
   is a new object or a plain value, and a block sees elements, never the
   receiver. (each, each_with_index, each_slice, each_cons, product,
   combination and permutation return the receiver when given a block.) */
static int isa_array_read_only(const char *nm) {
  static const char *const R[] = {
    "length", "size", "count", "empty?", "any?", "all?", "none?", "one?",
    "first", "last", "[]", "at", "dig", "fetch", "slice", "take", "drop",
    "take_while", "drop_while", "include?", "member?", "index", "find_index",
    "rindex", "sum", "min", "max", "minmax", "min_by", "max_by", "sort",
    "sort_by", "map", "collect", "flat_map", "collect_concat", "select",
    "filter", "find_all", "reject", "filter_map", "find", "detect",
    "partition", "group_by", "chunk_while", "slice_when", "zip",
    "join", "inspect", "to_s", "hash", "==", "!=", "eql?", "<=>", "+", "-",
    "*", "&", "|", "uniq", "compact", "flatten", "reverse", "rotate",
    "values_at", "assoc", "rassoc", "pack", "tally", "inject", "reduce",
    "each_with_object", "to_h", "transpose", "grep", "grep_v", "bsearch",
    "sample", "shuffle", NULL };
  if (!nm) return 0;
  return str_in(nm, R);
}

/* Like nng_mark_reads, but a bare read that is a direct ELEMENT of an array
   or hash literal stays unnarrowed: narrowing it retypes the container literal
   (`[v]` becomes a typed array), which cascades into the container's consumers
   and is layout-hostile on hot programs (optcarrot's add_mappings ternary cost
   ~2-3%% fps) -- the array-typing lesson. Dispatch on v itself still narrows.

   An Array-narrowed read is a poly-array COPY of whatever typed array the box
   holds, so it narrows only as the receiver of a method that reads the array
   without handing the receiver on (isa_array_read_only). A mutator
   (`v.push(x)`, `v[i] += 1`) grew the copy and left the array the box points
   at unchanged; a read handed on (an argument, an assignment, a return, a
   `tap` / `then` block, `itself`, `to_a`) or asked for its identity carried
   the copy away. Those keep the poly box, which dispatches on the original. */
static void isa_mark_reads(Compiler *c, int root, Scope *s, const char *pn, TyKind t) {
  if (root < 0) return;
  const NodeTable *nt = c->nt;
  const char *ty = nt_type(nt, root);
  NodeKind k = nt_kind(nt, root);
  if (k == NK_LocalVariableReadNode) {
    const char *nm = nt_str(nt, root, "name");
    if (nm && sp_streq(nm, pn) && comp_scope_of(c, root) == s && t != TY_POLY_ARRAY)
      comp_set_nilnarrow(c, root, t);
    return;
  }
  if (t == TY_POLY_ARRAY && ty && nt_kind(nt, root) == NK_CallNode) {
    int recv = nt_ref(nt, root, "receiver");
    const char *cn = nt_str(nt, root, "name");
    const char *rn = recv >= 0 && nt_kind(nt, recv) == NK_LocalVariableReadNode
                     ? nt_str(nt, recv, "name") : NULL;
    if (rn && sp_streq(rn, pn) && comp_scope_of(c, recv) == s && isa_array_read_only(cn))
      comp_set_nilnarrow(c, recv, t);
  }
  int is_container = (k == NK_ArrayNode || k == NK_HashNode);
  int nr = nt_num_refs(nt, root);
  for (int i = 0; i < nr; i++) isa_mark_reads(c, nt_ref_at(nt, root, i), s, pn, t);
  int na = nt_num_arrs(nt, root);
  for (int i = 0; i < na; i++) {
    int n2 = 0;
    const int *a = nt_arr_at(nt, root, i, &n2);
    for (int j = 0; j < n2; j++) {
      if (is_container && a[j] >= 0 &&
          nt_kind(nt, a[j]) == NK_LocalVariableReadNode) {
        const char *enm = nt_str(nt, a[j], "name");
        if (enm && sp_streq(enm, pn)) continue;  /* bare element read: keep poly */
      }
      isa_mark_reads(c, a[j], s, pn, t);
    }
  }
}

/* A node that always exits the current control flow (block iteration / method):
   reaching a statement AFTER `<exit> unless cond` proves cond held. */
static int isa_node_diverges(Compiler *c, int node) {
  if (node < 0) return 0;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_NONE) return 0;
  if (k == NK_NextNode || k == NK_BreakNode ||
      k == NK_ReturnNode || k == NK_RedoNode) return 1;
  /* a bare `raise` / `raise E` (or exit/abort/throw) also diverges, so a
     `raise unless v.is_a?(K)` guard proves K for the fall-through (#3150). */
  if (cplan_kernel_diverges(c, node, -1, -1)) return 1;
  if (k == NK_StatementsNode) {
    int n = 0; const int *bb = nt_arr(nt, node, "body", &n);
    return n > 0 && isa_node_diverges(c, bb[n - 1]);
  }
  return 0;
}

/* `case v` on a poly local v of scope s, at the WhenNode wn: the type v is
   narrowed to in the arm, or TY_UNKNOWN. Each test of the `when` is a bare
   class constant (CRuby runs `K === v`, which for a class is v.is_a?(K)) and
   all narrow to one type, as isa_narrow_type gives it for an is_a? guard. A
   `===` the program defines on Class or Module, or on K itself, answers as
   it says, so its arm is left boxed. */
static TyKind isa_when_type(Compiler *c, int cs, int wn, Scope *s) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, wn) != NK_WhenNode) return TY_UNKNOWN;
  int nc = 0; const int *cv = nt_arr(nt, wn, "conditions", &nc);
  if (!cv || nc <= 0) return TY_UNKNOWN;
  TyKind t = TY_UNKNOWN;
  for (int j = 0; j < nc; j++) {
    if (nt_kind(nt, cv[j]) != NK_ConstantReadNode) return TY_UNKNOWN;
    int kci = const_node_class_index(c, cv[j]);
    if (kci >= 0 && call_target(c, wn, kci, "===", CT_CMETHOD, NULL) >= 0) return TY_UNKNOWN;
    TyKind tj = isa_narrow_type(c, cv[j], s);
    if (tj == TY_UNKNOWN || (j > 0 && tj != t)) return TY_UNKNOWN;
    t = tj;
  }
  if (class_case_eq_defined(c, cs)) return TY_UNKNOWN;
  return t;
}

/* Walk statements; for each `if v.is_a?(K)` narrow reads of v in the then-arm
   (v provably IS K there) unless the arm rewrites v. Recurses so nested and
   `elsif v.is_a?(K2)` chains each narrow their own arm. A `case v` narrows
   each `when K` arm the same way (isa_when_type): the arm runs only where
   `K === v` held. */
static void isa_mark_guards(Compiler *c, int root, Scope *s) {
  if (root < 0) return;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, root);
  if (k == NK_CaseNode) {
    int subj = nt_ref(nt, root, "predicate");
    const char *pn = subj >= 0 && nt_kind(nt, subj) == NK_LocalVariableReadNode ? nt_str(nt, subj, "name") : NULL;
    LocalVar *lv = pn && comp_scope_of(c, subj) == s ? scope_local(s, pn) : NULL;
    if (lv && lv->type == TY_POLY) {   /* only a poly local narrows */
      int nw = 0; const int *wv = nt_arr(nt, root, "conditions", &nw);
      for (int w = 0; wv && w < nw; w++) {
        TyKind t = isa_when_type(c, root, wv[w], s);
        int branch = t != TY_UNKNOWN ? nt_ref(nt, wv[w], "statements") : -1;
        if (branch >= 0 && !nng_has_write(c, branch, pn) && !isa_captured_write(c, s->body, s, pn))
          isa_mark_reads(c, branch, s, pn, t);
      }
    }
  }
  if (k == NK_IfNode) {
    TyKind t = TY_UNKNOWN;
    const char *pn = isa_guard_local(c, nt_ref(nt, root, "predicate"), s, &t);
    if (pn) {
      int branch = nt_ref(nt, root, "statements");  /* the then-arm: v IS K */
      if (branch >= 0 && !nng_has_write(c, branch, pn) && !isa_captured_write(c, s->body, s, pn))
        isa_mark_reads(c, branch, s, pn, t);
    }
  }
  /* guard-continue: `<exit> unless v.is_a?(K)` gates the fall-through, so every
     SUBSEQUENT sibling statement provably sees v as K (#3142). Scan a
     StatementsNode for such a guard and narrow the reads that follow it, up to
     a write of v. */
  if (k == NK_StatementsNode) {
    int n = 0; const int *bb = nt_arr(nt, root, "body", &n);
    for (int i = 0; i < n; i++) {
      NodeKind ck = nt_kind(nt, bb[i]);
      if (ck != NK_UnlessNode) continue;
      if (nt_ref(nt, bb[i], "else_clause") >= 0) continue;   /* a plain guard only */
      TyKind t = TY_UNKNOWN;
      const char *pn = isa_guard_local(c, nt_ref(nt, bb[i], "predicate"), s, &t);
      if (!pn || !isa_node_diverges(c, nt_ref(nt, bb[i], "statements")) || isa_captured_write(c, s->body, s, pn)) continue;
      for (int j = i + 1; j < n; j++) {
        if (nng_has_write(c, bb[j], pn)) break;
        isa_mark_reads(c, bb[j], s, pn, t);
      }
    }
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, root); nt_child_next(nt, &_ci, &_ch); ) isa_mark_guards(c, _ch, s); }
}

void narrow_isa_guards(Compiler *c) {
  for (int mi = 0; mi < c->nscopes; mi++) {
    Scope *s = &c->scopes[mi];
    if (s->body < 0 || s->cs_synth) continue;
    isa_mark_guards(c, s->body, s);
  }
}

/* ---- caller-side narrowing of a nil-guarded poly LOCAL (#1675) ------------
   `a = m()` where m's value is `nil | Time` types `a` poly (Time has no
   first-class nullable slot). When a branch is guarded by `a.nil?` or `a`
   truthiness and the local is never reassigned, reads inside the non-nil arm
   are provably Time: mark them in c->nilnarrow, the same read-site unbox
   #1661 uses for parameters -- no global type mutates, so nothing cascades. */

/* returns-walk: every explicit return owned by scope mi is either nil or the
   single base type; blocks' returns belong to their block scope and are NOT
   collected, which can only lose a nil witness and disable the narrowing. */
static void spnb_ret_walk(Compiler *c, int root, Scope *s, TyKind *base, int *saw_nil, int *ok) {
  if (root < 0 || !*ok) return;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, root);
  if (k == NK_ReturnNode && comp_scope_of(c, root) == s) {
    int a = nt_ref(nt, root, "arguments");
    int an = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
    if (an == 0 || (nt_kind(nt, av[0]) == NK_NilNode)) {
      *saw_nil = 1;
    }
    else {
      TyKind t = infer_type(c, av[0]);
      if (t == TY_TIME && (*base == TY_UNKNOWN || *base == TY_TIME)) *base = TY_TIME;
      else { *ok = 0; return; }
    }
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, root); nt_child_next(nt, &_ci, &_ch); ) spnb_ret_walk(c, _ch, s, base, saw_nil, ok); }
}

/* tail-value contribution: the body's falling-off value. Each value position of
   the body, by every shape and with the left side of `&&` (a sequence's value is
   its last statement), is a nil (a nil literal, or an arm that is missing or
   empty; not one on the left of an `||`, which is the value only when truthy,
   and a position below both an `||` and an `&&` is never the value), a return
   (counted by the returns walk), a Time, or anything else, which ends the walk
   with ok = 0. */
typedef struct { Compiler *c; TyKind *base; int *saw_nil, *ok; } SpnbTail;
static int spnb_tail_leaf(const VpLeaf *leaf, void *ud) {
  SpnbTail *t = ud;
  Compiler *c = t->c;
  /* The left of an `||` is the value only when truthy and the left of an `&&` only when falsy: a
     nil there, written or not, is never the walk's nil, and below both a position is never the value. */
  if ((leaf->reach & (VPR_TRUTHY | VPR_FALSY)) == (VPR_TRUTHY | VPR_FALSY)) return 0;
  int may_be_nil = !(leaf->reach & VPR_TRUTHY);
  if (leaf->kind == VPK_NIL) {
    if (may_be_nil) *t->saw_nil = 1;
    return 0;
  }
  if (leaf->kind == VPK_JUMP && nt_kind(c->nt, leaf->node) == NK_ReturnNode) return 0;
  if (leaf->kind == VPK_EXPR) {
    if (nt_kind(c->nt, leaf->node) == NK_NilNode) {
      if (may_be_nil) *t->saw_nil = 1;
      return 0;
    }
    if (infer_type(c, leaf->node) == TY_TIME && (*t->base == TY_UNKNOWN || *t->base == TY_TIME)) {
      *t->base = TY_TIME;
      return 0;
    }
  }
  *t->ok = 0;
  return 1;
}
static void spnb_tail(Compiler *c, int node, TyKind *base, int *saw_nil, int *ok) {
  if (node < 0 || !*ok) return;
  SpnbTail t = { c, base, saw_nil, ok };
  for_each_value_position(c->nt, node, VP_AND_LEFT | VPS_ALL, spnb_tail_leaf, &t);
}

/* the single non-nil type scope mi's poly return decomposes to, or UNKNOWN */
static TyKind scope_poly_nil_base(Compiler *c, int mi) {
  Scope *s = &c->scopes[mi];
  if (s->ret != TY_POLY || s->body < 0 || s->cs_synth || s->is_lowered_yield) return TY_UNKNOWN;
  TyKind base = TY_UNKNOWN;
  int saw_nil = 0, ok = 1;
  spnb_ret_walk(c, s->body, s, &base, &saw_nil, &ok);
  spnb_tail(c, s->body, &base, &saw_nil, &ok);
  return (ok && saw_nil && base == TY_TIME) ? base : TY_UNKNOWN;
}

/* predicate shape: `A.nil?` (returns 1) or bare `A` truthiness (returns 2) */
static int spnb_pred_shape(Compiler *c, int pred, Scope *s, const char *nm) {
  const NodeTable *nt = c->nt;
  const char *ty = pred >= 0 ? nt_type(nt, pred) : NULL;
  NodeKind k = nt_kind(nt, pred);
  if (!ty) return 0;
  if (k == NK_LocalVariableReadNode) {
    const char *pn = nt_str(nt, pred, "name");
    return pn && sp_streq(pn, nm) && comp_scope_of(c, pred) == s ? 2 : 0;
  }
  if (k == NK_CallNode) {
    const char *cn = nt_str(nt, pred, "name");
    if (!cn || !sp_streq(cn, "nil?")) return 0;
    int recv = nt_ref(nt, pred, "receiver");
    NodeKind rk = nt_kind(nt, recv);
    if (rk != NK_LocalVariableReadNode) return 0;
    const char *pn = nt_str(nt, recv, "name");
    return pn && sp_streq(pn, nm) && comp_scope_of(c, recv) == s ? 1 : 0;
  }
  return 0;
}

static void spnb_mark_guards(Compiler *c, int root, Scope *s, const char *nm, TyKind base) {
  if (root < 0) return;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, root);
  if (nt_is_cond_kind(k)) {
    int is_unless = k == NK_UnlessNode;
    int shape = spnb_pred_shape(c, nt_ref(nt, root, "predicate"), s, nm);
    int branch = -1;
    if (shape == 1)       /* A.nil?  -> the falsy arm is non-nil */
      branch = nt_ref(nt, root, is_unless ? "statements" : "subsequent");
    else if (shape == 2)  /* bare A  -> the truthy arm is non-nil */
      branch = nt_ref(nt, root, is_unless ? "else_clause" : "statements");
    if (branch >= 0 && !nng_has_write(c, branch, nm))
      nng_mark_reads(c, branch, s, nm, base);
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, root); nt_child_next(nt, &_ci, &_ch); ) spnb_mark_guards(c, _ch, s, nm, base); }
}

void narrow_nil_guard_locals(Compiler *c) {
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, id) {
    Scope *s = comp_scope_of(c, id);
    if (!s) continue;
    const char *nm = nt_str(nt, id, "name");
    int val = nt_ref(nt, id, "value");
    if (!nm || val < 0 || nt_kind(nt, val) != NK_CallNode) continue;
    LocalVar *lv = scope_local(s, nm);
    if (!lv || lv->type != TY_POLY || lv->is_param || lv->is_block_param || lv->is_cell) continue;
    int mi = backprop_call_target(c, val);
    if (mi < 0) continue;
    TyKind base = scope_poly_nil_base(c, mi);
    if (base == TY_UNKNOWN) continue;
    /* the assignment above must be the local's ONLY write in its scope:
       nng_has_write counts every write form, so probe the scope body with
       this node's own write discounted by name-match count */
    int writes = 0;
    {
      for (int w2 = an_local_writes_named_first(c, nm); w2 >= 0; w2 = an_local_writes_named_next(w2)) {
        const char *n2 = nt_str(nt, w2, "name");
        if (n2 && sp_streq(n2, nm) && comp_scope_of(c, w2) == s) writes++;
      }
      NT_FOREACH_KIND(nt, NK_LocalVariableTargetNode, w3) {
        const char *n3 = nt_str(nt, w3, "name");
        if (n3 && sp_streq(n3, nm) && comp_scope_of(c, w3) == s) writes += 2;  /* massign etc: bail */
      }
      NT_FOREACH_KIND(nt, NK_LocalVariableOperatorWriteNode, w4) {
        const char *n4 = nt_str(nt, w4, "name");
        if (n4 && sp_streq(n4, nm) && comp_scope_of(c, w4) == s) writes += 2;
      }
      NT_FOREACH_KIND(nt, NK_LocalVariableOrWriteNode, w5) {
        const char *n5 = nt_str(nt, w5, "name");
        if (n5 && sp_streq(n5, nm) && comp_scope_of(c, w5) == s) writes += 2;
      }
      NT_FOREACH_KIND(nt, NK_LocalVariableAndWriteNode, w6) {
        const char *n6 = nt_str(nt, w6, "name");
        if (n6 && sp_streq(n6, nm) && comp_scope_of(c, w6) == s) writes += 2;
      }
    }
    if (writes != 1) continue;
    int body = s->body >= 0 ? s->body : (s->def_node >= 0 ? nt_ref(nt, s->def_node, "body") : -1);
    if (body < 0) continue;
    spnb_mark_guards(c, body, s, nm, base);
  }
}

void narrow_nil_guard_params(Compiler *c) {
  const NodeTable *nt = c->nt;
  /* the names more than one definition of the program carries, read once:
     asked per method by a walk of every method, this was a square of the
     method count (the post-fixpoint phase of a Rails program, 119k scopes
     after lowering, spent its minutes here) */
  ANameHash seen, dupn; memset(&seen, 0, sizeof seen); memset(&dupn, 0, sizeof dupn);
  for (int sj = 0; sj < c->nscopes; sj++) {
    const char *nm = c->scopes[sj].name;
    if (c->scopes[sj].def_node < 0 || !nm) continue;
    if (anh_has(&seen, nm)) { if (!anh_has(&dupn, nm)) anh_add(&dupn, nm); }
    else anh_add(&seen, nm);
  }
  anh_free(&seen);
  for (int si = 0; si < c->nscopes; si++) {
    Scope *s = &c->scopes[si];
    if (s->def_node < 0 || s->nparams <= 0 || !s->name) continue;
    /* one definition of this name program-wide: the argument collection below
       is name-matched (like param inference itself), so a same-named sibling
       method would blend unrelated call sites */
    if (anh_has(&dupn, s->name)) continue;
    int body = nt_ref(nt, s->def_node, "body");
    int bn = 0;
    const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
    if (!bb || bn < 2) continue;
    for (int g = 0; g < bn - 1; g++) {
      const char *pn = nng_guard_param(c, s, bb[g]);
      if (!pn) break;               /* leading guards only */
      int k = -1;
      for (int i = 0; i < s->nparams; i++) if (sp_streq(s->pnames[i], pn)) { k = i; break; }
      if (k < 0 || (s->rest_idx >= 0 && k >= s->rest_idx)) continue;
      if (nng_has_write(c, body, pn)) continue;
      /* non-nil unify over every name-matched plain call's argument for
         parameter k, as the call's layout hands it; any caller shape this
         cannot see through (super, a splat, the gather or a keyword hash
         funding it, no argument) bails */
      TyKind t = TY_UNKNOWN;
      int ok = 1;
      for (int id = 0; id < nt->count && ok; id++) {
        NodeKind ty2_k = nt_kind(nt, id);
        if (ty2_k == NK_NONE) continue;
        if (nt_is_super_kind(ty2_k)) {
          Scope *cs = comp_scope_of(c, id);
          if (cs && cs->name && sp_streq(cs->name, s->name)) ok = 0;
          continue;
        }
        if (ty2_k != NK_CallNode) continue;
        const char *cn2 = nt_str(nt, id, "name");
        if (!cn2 || !sp_streq(cn2, s->name)) continue;
        int an; const int *av = nt_call_args(nt, id, &an);
        int a = call_param_arg(c, s, av, an, k);
        if (a < 0) { ok = 0; break; }
        if (nt_kind(nt, a) == NK_NilNode) continue;
        TyKind at = infer_type(c, a);
        if (at == TY_NIL) continue;
        if (at == TY_UNKNOWN || at == TY_POLY || at == TY_VOID) { ok = 0; break; }
        t = (t == TY_UNKNOWN) ? at : ty_unify(t, at);
      }
      if (!ok || t == TY_UNKNOWN || t == TY_POLY || t == TY_NIL) continue;
      /* the read-site unbox must be expressible for T */
      if (!(t == TY_INT || t == TY_FLOAT || t == TY_BOOL || t == TY_SYMBOL ||
            t == TY_STRING || t == TY_TIME || ty_is_object(t) ||
            ty_is_array(t) || ty_is_hash(t))) continue;
      for (int j = g + 1; j < bn; j++) nng_mark_reads(c, bb[j], s, pn, t);
    }
  }
  anh_free(&dupn);
}

/* ---- `w = io.write_nonblock(s, exception: false)` then an early exit on
   both wait markers -------------------------------------------------------
   The call answers an Integer or :wait_writable / :wait_readable, so its
   local is poly. After `return x if w == :wait_writable || w == :wait_readable`
   (or one such guard per marker) every later read of w is the Integer, and
   `count += w` types Integer. Only the reads are narrowed: the slot stays
   boxed. The local has this one write in its scope, and a read inside a
   block or lambda keeps the box (it can run when the write ran again). */
static int nbw_count_writes(Compiler *c, int root, const char *pn) {
  if (root < 0) return 0;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, root);
  int n = 0;
  if (k == NK_LocalVariableWriteNode || k == NK_LocalVariableTargetNode ||
      k == NK_LocalVariableOperatorWriteNode || k == NK_LocalVariableOrWriteNode ||
      k == NK_LocalVariableAndWriteNode) {
    const char *nm = nt_str(nt, root, "name");
    if (nm && sp_streq(nm, pn)) n++;
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, root); nt_child_next(nt, &_ci, &_ch); ) n += nbw_count_writes(c, _ch, pn); }
  return n;
}

/* `x.write_nonblock(..., exception: false)` with a literal false */
static int nbw_call_p(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, call) != NK_CallNode) return 0;
  const char *cn = nt_str(nt, call, "name");
  if (!cn || !sp_streq(cn, "write_nonblock") || nt_ref(nt, call, "receiver") < 0) return 0;
  /* (`io&.write_nonblock(...)` answers nil for a nil io, which passes both marker tests) */
  if (nt_safe_nav(nt, call)) return 0;
  /* (a receiver the inference holds as a builtin IO handle, a File, pipe end or socket: another class's
     write_nonblock, a class method of a program class included, answers what its def returns) */
  if (infer_type(c, nt_ref(nt, call, "receiver")) != TY_IO) return 0;
  int an; const int *av = nt_call_args(nt, call, &an);
  if (!av || an < 2 || nt_kind(nt, av[an - 1]) != NK_KeywordHashNode) return 0;
  int e = kwh_lookup(nt, av[an - 1], "exception");
  return e >= 0 && nt_kind(nt, e) == NK_FalseNode;
}

/* the markers an `||` chain of `w == :marker` tests names: bit 1 for
   :wait_writable, bit 2 for :wait_readable; 0 when a part is anything else */
static int nbw_markers(Compiler *c, int p, const char *pn, Scope *s) {
  const NodeTable *nt = c->nt;
  p = nt_paren_single(nt, p);
  if (p < 0) return 0;
  NodeKind k = nt_kind(nt, p);
  if (k == NK_OrNode) {
    int l = nbw_markers(c, nt_ref(nt, p, "left"), pn, s);
    int r = l ? nbw_markers(c, nt_ref(nt, p, "right"), pn, s) : 0;
    return l && r ? (l | r) : 0;
  }
  if (k != NK_CallNode) return 0;
  const char *cn = nt_str(nt, p, "name");
  int recv = nt_ref(nt, p, "receiver");
  int an; const int *av = nt_call_args(nt, p, &an);
  if (!cn || !sp_streq(cn, "==") || recv < 0 || an != 1) return 0;
  int rd = recv, sy = av[0];
  if (nt_kind(nt, rd) != NK_LocalVariableReadNode) { rd = av[0]; sy = recv; }
  if (nt_kind(nt, rd) != NK_LocalVariableReadNode || nt_kind(nt, sy) != NK_SymbolNode) return 0;
  const char *nm = nt_str(nt, rd, "name");
  const char *sv = nt_str(nt, sy, "value");
  if (!nm || !sv || !sp_streq(nm, pn) || comp_scope_of(c, rd) != s) return 0;
  if (sp_streq(sv, "wait_writable")) return 1;
  if (sp_streq(sv, "wait_readable")) return 2;
  return 0;
}

static void nbw_mark_reads(Compiler *c, int root, Scope *s, const char *pn) {
  if (root < 0) return;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, root);
  if (k == NK_BlockNode || k == NK_LambdaNode || nt_is_class_mod_def_kind(k)) return;
  if (k == NK_LocalVariableReadNode) {
    const char *nm = nt_str(nt, root, "name");
    if (nm && sp_streq(nm, pn) && comp_scope_of(c, root) == s) comp_set_nilnarrow(c, root, TY_INT);
    return;
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, root); nt_child_next(nt, &_ci, &_ch); ) nbw_mark_reads(c, _ch, s, pn); }
}

static void nbw_scan(Compiler *c, int root, Scope *s) {
  if (root < 0) return;
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, root) == NK_StatementsNode) {
    int n = 0; const int *bb = nt_arr(nt, root, "body", &n);
    for (int i = 0; i < n; i++) {
      if (nt_kind(nt, bb[i]) != NK_LocalVariableWriteNode) continue;
      const char *pn = nt_str(nt, bb[i], "name");
      if (!pn || comp_scope_of(c, bb[i]) != s || !nbw_call_p(c, nt_ref(nt, bb[i], "value"))) continue;
      LocalVar *lv = scope_local(s, pn);
      if (!lv || lv->type != TY_POLY || lv->is_param || lv->is_block_param) continue;
      if (nbw_count_writes(c, s->body, pn) != 1) continue;
      int seen = 0;
      for (int j = i + 1; j < n; j++) {
        if (seen == 3) { nbw_mark_reads(c, bb[j], s, pn); continue; }
        if (nt_kind(nt, bb[j]) != NK_IfNode || nt_ref(nt, bb[j], "subsequent") >= 0) continue;
        int m = nbw_markers(c, nt_ref(nt, bb[j], "predicate"), pn, s);
        if (m && isa_node_diverges(c, nt_ref(nt, bb[j], "statements"))) seen |= m;
      }
    }
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, root); nt_child_next(nt, &_ci, &_ch); ) nbw_scan(c, _ch, s); }
}

/* Does the program give Symbol, Integer, Numeric or Comparable an `==` (a
   def, an alias, a define_method or a prepended module's)? The guard's test
   of a marker may then answer false for one. */
static int nbw_eq_reopened(Compiler *c) {
  for (int k = 0; k < c->nclasses; k++) {
    const char *n = c->classes[k].name;
    if (!n || !is_builtin_reopen(n)) continue;
    if (!sp_streq(n, "Symbol") && !sp_streq(n, "Integer") && !sp_streq(n, "Numeric") && !sp_streq(n, "Comparable")) continue;
    if (cplan_implied_target(c, -1, -1, k, "==", 0, NULL) >= 0) return 1;
  }
  return 0;
}

void narrow_nonblock_write_guards(Compiler *c) {
  /* a program method named write_nonblock may answer anything */
  if (an_user_defines_or_reads(c, "write_nonblock") || nbw_eq_reopened(c)) return;
  for (int mi = 0; mi < c->nscopes; mi++) {
    Scope *s = &c->scopes[mi];
    if (s->body < 0 || s->cs_synth) continue;
    nbw_scan(c, s->body, s);
  }
}
