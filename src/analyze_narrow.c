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

static int nng_has_write(Compiler *c, int root, const char *pn) {
  return an_guard_writes_local(c->nt, root, pn, 0);
}

/* Defaults can install a callable that writes the guarded local. Check
   them alongside the body for both whole-method and captured writes. */
static int guard_scope_writes(Compiler *c, int body, Scope *s, const char *pn, int captured_only) {
  int params = s->def_node >= 0 ? nt_ref(c->nt, s->def_node, "parameters") : -1;
  return an_guard_writes_local(c->nt, params, pn, captured_only) ||
         an_guard_writes_local(c->nt, body, pn, captured_only);
}

/* `return <expr> if/unless <pred>` (modifier or block form, no else):
   extracts `pred` into *out_pred and the truthiness that falls through into
   *out_want_truthy (0 for `if`, 1 for `unless`). Returns 1 on match. */
static int nng_guard_cond(const NodeTable *nt, int st, int *out_pred, int *out_want_truthy) {
  NodeKind k = nt_kind(nt, st);
  if (!nt_is_cond_kind(k)) return 0;
  int els = nt_ref(nt, st, k == NK_IfNode ? "subsequent" : "else_clause");
  if (els >= 0) return 0;
  int pred = nt_ref(nt, st, "predicate");
  if (pred < 0) return 0;
  int thb = nt_ref(nt, st, "statements");
  int n = 0;
  const int *a = thb >= 0 ? nt_arr(nt, thb, "body", &n) : NULL;
  if (!a || n != 1 || nt_kind(nt, a[0]) != NK_ReturnNode) return 0;
  *out_pred = pred;
  *out_want_truthy = (k == NK_UnlessNode);
  return 1;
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
  int split = (int)nt_int(nt, pred, "bam_split_cls", 0) - 1;   /* (a Method capture's split, exact: bam_split_test) */
  if (!cn || (split < 0 && !sp_streq(cn, "is_a?") && !sp_streq(cn, "kind_of?"))) return NULL;
  int recv = nt_ref(nt, pred, "receiver");
  if (recv < 0 || nt_kind(nt, recv) != NK_LocalVariableReadNode) return NULL;
  const char *pn = nt_str(nt, recv, "name");
  if (!pn || comp_scope_of(c, recv) != s) return NULL;
  LocalVar *lv = scope_local(s, pn);
  if (!lv || lv->type != TY_POLY) return NULL;   /* only a poly local narrows */
  if (split >= 0) { *out_t = ty_object(split); return pn; }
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

/* String methods that neither change the receiver nor answer it. */
static int isa_string_read_only(const char *nm) {
  static const char *const R[] = {
    "length", "size", "bytesize", "empty?", "[]", "slice", "byteslice", "getbyte", "ord", "chr", "+", "*", "%",
    "=~", "match", "match?", "scan", "split", "index", "rindex", "byteindex", "include?", "start_with?",
    "end_with?", "count", "sub", "gsub", "tr", "tr_s", "delete", "squeeze", "delete_prefix", "delete_suffix",
    "upcase", "downcase", "capitalize", "swapcase", "casecmp", "casecmp?", "strip", "lstrip", "rstrip", "chomp",
    "chop", "chars", "bytes", "lines", "codepoints", "reverse", "center", "ljust", "rjust", "partition",
    "rpartition", "succ", "next", "to_i", "to_f", "to_r", "to_c", "to_sym", "intern", "hex", "oct", "unpack",
    "unpack1", "encoding", "valid_encoding?", "ascii_only?", "sum", "crypt", "unicode_normalize", NULL };
  if (!nm) return 0;
  return str_in(nm, R);
}

/* A value that passes `is_a?(String)` may be an instance of a String subclass
   of the program's, and the bytes a String-narrowed read is unboxed to have
   no class: `x.is_a?(Tag)` was false, `f(x)` handed on a plain String, and a
   method of the subclass's own never ran. An Array-narrowed copy has none
   either. Can the value `read` holds be an instance of such a class? With
   call >= 0, of one on which the call is not the builtin's own method. */
static int isa_subclass_reaches(Compiler *c, int read, int call, TyKind t) {
  if (t != TY_STRING && t != TY_POLY_ARRAY) return 0;
  const char *cn = call >= 0 ? nt_str(c->nt, call, "name") : NULL;
  for (int k = 0; k < c->nclasses; k++) {
    if (comp_ary_root(c, k) < 0 || comp_ary_is_str(c, k) != (t == TY_STRING)) continue;
    if (t == TY_POLY_ARRAY && !comp_ary_is_array_proper(c, k)) continue;
    if (cls_fact_excludes(c, read, k)) continue;
    if (call < 0 || !comp_arysub_name_is_array(c, call, k, cn)) return 1;
  }
  return 0;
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
   the copy away. Those keep the poly box, which dispatches on the original.

   Where the value may be a String subclass's instance (isa_subclass_reaches),
   a String-narrowed read keeps to the same rule: the receiver of a read-only
   method that is String's own on each such class. */
static void isa_mark_reads(Compiler *c, int root, Scope *s, const char *pn, TyKind t) {
  if (root < 0) return;
  const NodeTable *nt = c->nt;
  const char *ty = nt_type(nt, root);
  NodeKind k = nt_kind(nt, root);
  if (k == NK_LocalVariableReadNode) {
    const char *nm = nt_str(nt, root, "name");
    if (nm && sp_streq(nm, pn) && comp_scope_of(c, root) == s && t != TY_POLY_ARRAY &&
        !isa_subclass_reaches(c, root, -1, t))
      comp_set_nilnarrow(c, root, t);
    return;
  }
  if ((t == TY_POLY_ARRAY || t == TY_STRING) && ty && nt_kind(nt, root) == NK_CallNode) {
    int recv = nt_ref(nt, root, "receiver");
    const char *cn = nt_str(nt, root, "name");
    const char *rn = recv >= 0 && nt_kind(nt, recv) == NK_LocalVariableReadNode
                     ? nt_str(nt, recv, "name") : NULL;
    if (rn && sp_streq(rn, pn) && comp_scope_of(c, recv) == s &&
        (t == TY_STRING ? isa_string_read_only(cn) : isa_array_read_only(cn)) && !isa_subclass_reaches(c, recv, root, t))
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
        if (branch >= 0 && !nng_has_write(c, branch, pn) && !guard_scope_writes(c, s->body, s, pn, 1))
          isa_mark_reads(c, branch, s, pn, t);
      }
    }
  }
  if (k == NK_IfNode) {
    TyKind t = TY_UNKNOWN;
    const char *pn = isa_guard_local(c, nt_ref(nt, root, "predicate"), s, &t);
    if (pn) {
      int branch = nt_ref(nt, root, "statements");  /* the then-arm: v IS K */
      if (branch >= 0 && !nng_has_write(c, branch, pn) && !guard_scope_writes(c, s->body, s, pn, 1))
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
      if (!pn || !isa_node_diverges(c, nt_ref(nt, bb[i], "statements")) || guard_scope_writes(c, s->body, s, pn, 1)) continue;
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

static void spnb_mark_guards(Compiler *c, int root, Scope *s, const char *nm, TyKind base) {
  if (root < 0) return;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, root);
  if (nt_is_cond_kind(k)) {
    int is_unless = k == NK_UnlessNode;
    int pred = nt_ref(nt, root, "predicate");
    int then_b = nt_ref(nt, root, "statements");
    int else_b = nt_ref(nt, root, is_unless ? "else_clause" : "subsequent");
    if (then_b >= 0 && an_pred_implies_nonnil(c, pred, s, nm, !is_unless, 1) &&
        !nng_has_write(c, then_b, nm))
      nng_mark_reads(c, then_b, s, nm, base);
    if (else_b >= 0 && an_pred_implies_nonnil(c, pred, s, nm, is_unless, 1) &&
        !nng_has_write(c, else_b, nm))
      nng_mark_reads(c, else_b, s, nm, base);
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
      int pred = -1, want_truthy = 0;
      if (!nng_guard_cond(nt, bb[g], &pred, &want_truthy)) break;  /* leading guards only */
      int matched = 0;
      int lim = s->rest_idx >= 0 ? s->rest_idx : s->nparams;
      for (int k = 0; k < lim; k++) {
        const char *pn = s->pnames[k];
        LocalVar *lv = pn ? scope_local(s, pn) : NULL;
        if (!lv || !lv->is_param || lv->is_block_param || lv->type != TY_POLY) continue;
        if (!an_pred_implies_nonnil(c, pred, s, pn, want_truthy, 0)) continue;
        matched = 1;
        if (guard_scope_writes(c, body, s, pn, 0)) continue;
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
      if (!matched) break;
    }
  }
  anh_free(&dupn);
}

/* ---- IO#write_nonblock / Socket#connect_nonblock guard narrowing ----------
   `written = io.write_nonblock(buf, exception: false)` (and `connect_nonblock`
   on a typed IO/Socket handle) returns either an Integer fitting in `sp_int`
   or the `:wait_writable` Symbol. Because the call types `written` as TY_POLY,
   a subsequent `return 0 if written == :wait_writable || written == :wait_readable`
   left `written` boxed in `count += written` and widened both `count` and the
   method's return. Once the `:wait_writable` arm is ruled out (or `Integer` is
   proved) after the single assignment to `written`, reads of `written` in the
   narrowed region are provably `TY_INT` and unbox via `c->nilnarrow`. */

static int nb_local_read_matches(Compiler *c, int node, Scope *s, const char *nm) {
  const NodeTable *nt = c->nt;
  node = nt_paren_single(nt, node);
  if (node < 0 || nt_kind(nt, node) != NK_LocalVariableReadNode) return 0;
  const char *rn = nt_str(nt, node, "name");
  return rn && sp_streq(rn, nm) && comp_scope_of(c, node) == s;
}

/* The marker symbols a write_nonblock result may be: 1 :wait_writable, 2 :wait_readable */
enum { NB_WAITW = 1, NB_WAITR = 2, NB_WAIT_ANY = 3 };
static int nb_sym_bits(const NodeTable *nt, int node) {
  node = nt_paren_single(nt, node);
  if (node < 0 || nt_kind(nt, node) != NK_SymbolNode) return 0;
  const char *v = nt_str(nt, node, "value");
  return v && sp_streq(v, "wait_writable") ? NB_WAITW : v && sp_streq(v, "wait_readable") ? NB_WAITR : 0;
}

static int nb_cmp_reopened(Compiler *c, int call_id, const char *op, int lhs) {
  if (an_builtin_reopen_answers(c, call_id, op, lhs, TY_SYMBOL, 0) ||
      an_builtin_reopen_answers(c, call_id, op, lhs, TY_INT, 0))
    return 1;
  if (sp_streq(op, "!=") &&
      (an_builtin_reopen_answers(c, call_id, "==", lhs, TY_SYMBOL, 0) ||
       an_builtin_reopen_answers(c, call_id, "==", lhs, TY_INT, 0)))
    return 1;
  return 0;
}

static int nb_const_is_builtin(Compiler *c, int node, const char *want) {
  const NodeTable *nt = c->nt;
  node = nt_paren_single(nt, node);
  if (node < 0 || !nt_is_const_ref_kind(nt_kind(nt, node))) return 0;
  const char *cn = key_name(c, node);
  int ci = const_node_class_index(c, node);
  if (ci >= 0) {
    if (comp_class_in_namespace(c, ci)) return 0;
    cn = c->classes[ci].name;
  }
  else {
    const char *bn = const_node_builtin_name(c, node);
    if (bn) cn = bn;
  }
  return cn && sp_streq(cn, want);
}

/* Does the program give the class test `K === v` (K the constant node kn, node the call or case holding it) another answer:
   Module#=== or a Class one (class_case_eq_defined), or K's own singleton === (`class << Symbol`, `def Symbol.===`) */
static int nb_case_eq_reopened(Compiler *c, int node, int kn) {
  if (class_case_eq_defined(c, node)) return 1;
  int ci = kn >= 0 && nt_is_const_ref_kind(nt_kind(c->nt, kn)) ? const_node_class_index(c, kn) : -1;
  return ci >= 0 && call_target(c, node, ci, "===", CT_CMETHOD, NULL) >= 0;
}

/* The marker symbols `nm` can be where `pred` is truthy: the pred is truthy whenever nm is one of them. */
static int nb_pred_wait_bits(Compiler *c, int pred, Scope *s, const char *nm) {
  const NodeTable *nt = c->nt;
  pred = nt_paren_single(nt, pred);
  if (pred < 0) return 0;
  NodeKind k = nt_kind(nt, pred);
  if (k == NK_OrNode)
    return nb_pred_wait_bits(c, nt_ref(nt, pred, "left"), s, nm) | nb_pred_wait_bits(c, nt_ref(nt, pred, "right"), s, nm);
  if (k != NK_CallNode || nt_ref(nt, pred, "block") >= 0) return 0;
  const char *cn = nt_str(nt, pred, "name");
  int recv = nt_ref(nt, pred, "receiver");
  int an = 0; const int *av = nt_call_args(nt, pred, &an);
  if (!cn || recv < 0 || an != 1 || !av) return 0;
  NodeKind ak = nt_kind(nt, av[0]);
  if (ak == NK_SplatNode || ak == NK_KeywordHashNode || ak == NK_BlockArgumentNode) return 0;
  if (sp_streq(cn, "==") || sp_streq(cn, "eql?") || sp_streq(cn, "equal?")) {
    if (nb_cmp_reopened(c, pred, cn, recv)) return 0;
    if (nb_local_read_matches(c, recv, s, nm)) return nb_sym_bits(nt, av[0]);
    if (nb_local_read_matches(c, av[0], s, nm)) return nb_sym_bits(nt, recv);
    return 0;
  }
  if (sp_streq(cn, "===")) {
    if (nb_sym_bits(nt, recv) && nb_local_read_matches(c, av[0], s, nm))
      return nb_cmp_reopened(c, pred, "===", recv) ? 0 : nb_sym_bits(nt, recv);
    if (nb_const_is_builtin(c, recv, "Symbol") && nb_local_read_matches(c, av[0], s, nm))
      return nb_case_eq_reopened(c, pred, recv) ? 0 : NB_WAIT_ANY;
    return 0;
  }
  if ((sp_streq(cn, "is_a?") || sp_streq(cn, "kind_of?") || sp_streq(cn, "instance_of?")) &&
      nb_local_read_matches(c, recv, s, nm) && nb_const_is_builtin(c, av[0], "Symbol"))
    return an_user_defines_or_reads(c, cn) ? 0 : NB_WAIT_ANY;
  return 0;
}
static int nb_pred_matches_wait(Compiler *c, int pred, Scope *s, const char *nm, int need) {
  return need && (nb_pred_wait_bits(c, pred, s, nm) & need) == need;
}

/* The marker symbols `nm` cannot be where `pred` is truthy (it is the Integer there). */
static int nb_pred_int_bits(Compiler *c, int pred, Scope *s, const char *nm) {
  const NodeTable *nt = c->nt;
  pred = nt_paren_single(nt, pred);
  if (pred < 0) return 0;
  NodeKind k = nt_kind(nt, pred);
  if (k == NK_AndNode)
    return nb_pred_int_bits(c, nt_ref(nt, pred, "left"), s, nm) | nb_pred_int_bits(c, nt_ref(nt, pred, "right"), s, nm);
  if (k != NK_CallNode || nt_ref(nt, pred, "block") >= 0) return 0;
  const char *cn = nt_str(nt, pred, "name");
  int recv = nt_ref(nt, pred, "receiver");
  int an = 0; const int *av = nt_call_args(nt, pred, &an);
  if (!cn || recv < 0 || an != 1 || !av) return 0;
  NodeKind ak = nt_kind(nt, av[0]);
  if (ak == NK_SplatNode || ak == NK_KeywordHashNode || ak == NK_BlockArgumentNode) return 0;
  if (sp_streq(cn, "!=")) {
    if (nb_cmp_reopened(c, pred, "!=", recv)) return 0;
    if (nb_local_read_matches(c, recv, s, nm)) return nb_sym_bits(nt, av[0]);
    if (nb_local_read_matches(c, av[0], s, nm)) return nb_sym_bits(nt, recv);
    return 0;
  }
  if ((sp_streq(cn, "is_a?") || sp_streq(cn, "kind_of?") || sp_streq(cn, "instance_of?")) &&
      nb_local_read_matches(c, recv, s, nm) && nb_const_is_builtin(c, av[0], "Integer"))
    return an_user_defines_or_reads(c, cn) ? 0 : NB_WAIT_ANY;
  if (sp_streq(cn, "===") && nb_const_is_builtin(c, recv, "Integer") &&
      nb_local_read_matches(c, av[0], s, nm))
    return nb_case_eq_reopened(c, pred, recv) ? 0 : NB_WAIT_ANY;
  return 0;
}
static int nb_pred_matches_int(Compiler *c, int pred, Scope *s, const char *nm, int need) {
  return need && (nb_pred_int_bits(c, pred, s, nm) & need) == need;
}

static int nb_else_diverges(Compiler *c, int node) {
  if (node < 0) return 0;
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, node) == NK_ElseNode)
    return isa_node_diverges(c, nt_ref(nt, node, "statements"));
  return isa_node_diverges(c, node);
}

/* The reads this pass has marked Integer. Each run clears them and marks again from the types as they
   stand, so a mark made on a round before a receiver settled does not outlive it; the run after the
   fixpoint decides. */
static int *g_nb_marks, g_nb_nmarks, g_nb_cap;
static const NodeTable *g_nb_nt;
static void nb_note_mark(int id) {
  if (g_nb_nmarks == g_nb_cap) {
    g_nb_cap = g_nb_cap ? g_nb_cap * 2 : 64;
    g_nb_marks = realloc(g_nb_marks, sizeof(int) * (size_t)g_nb_cap);
  }
  g_nb_marks[g_nb_nmarks++] = id;
}

/* Mark reads of `nm` in `root` with `TY_INT` and record whether any read changed. */
static void nb_mark_reads(Compiler *c, int root, Scope *s, const char *nm, int *marked) {
  if (root < 0) return;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, root);
  if (k == NK_LocalVariableReadNode) {
    const char *rn = nt_str(nt, root, "name");
    if (rn && sp_streq(rn, nm) && comp_scope_of(c, root) == s) {
      (void)marked;
      nb_note_mark(root);
      comp_set_nilnarrow(c, root, TY_INT);
    }
    return;
  }
  int is_container = (k == NK_ArrayNode || k == NK_HashNode);
  int nr = nt_num_refs(nt, root);
  for (int i = 0; i < nr; i++) nb_mark_reads(c, nt_ref_at(nt, root, i), s, nm, marked);
  int na = nt_num_arrs(nt, root);
  for (int i = 0; i < na; i++) {
    int n2 = 0;
    const int *a = nt_arr_at(nt, root, i, &n2);
    for (int j = 0; j < n2; j++) {
      if (is_container && a[j] >= 0 && nt_kind(nt, a[j]) == NK_LocalVariableReadNode) {
        const char *enm = nt_str(nt, a[j], "name");
        if (enm && sp_streq(enm, nm)) continue;
      }
      nb_mark_reads(c, a[j], s, nm, marked);
    }
  }
}

/* Walk statements strictly after the single write `w_id` (starting at `start_i`
   in a StatementsNode) and narrow guarded reads of `nm` to `TY_INT`. */
static void nb_mark_guards(Compiler *c, int root, Scope *s, const char *nm, int need, int start_i, int *marked) {
  if (root < 0) return;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, root);
  if (k == NK_NONE || nt_is_class_mod_def_kind(k)) return;
  if (k == NK_CaseNode) {
    int subj = nt_ref(nt, root, "predicate");
    if (nb_local_read_matches(c, subj, s, nm)) {
      int nw = 0; const int *wv = nt_arr(nt, root, "conditions", &nw);
      int wait_covered = 0;
      for (int w = 0; wv && w < nw; w++) {
        if (nt_kind(nt, wv[w]) != NK_WhenNode) continue;
        int nc = 0; const int *cv = nt_arr(nt, wv[w], "conditions", &nc);
        int all_int = nc > 0;
        for (int j = 0; j < nc; j++) {
          if (nb_sym_bits(nt, cv[j]) && !nb_cmp_reopened(c, wv[w], "===", cv[j]))
            wait_covered |= nb_sym_bits(nt, cv[j]);
          if (nb_const_is_builtin(c, cv[j], "Symbol") && !nb_case_eq_reopened(c, root, cv[j]))
            wait_covered |= NB_WAIT_ANY;
          if (!(nb_const_is_builtin(c, cv[j], "Integer") && !nb_case_eq_reopened(c, root, cv[j])))
            all_int = 0;
        }
        if (all_int) nb_mark_reads(c, nt_ref(nt, wv[w], "statements"), s, nm, marked);
      }
      if (need && (wait_covered & need) == need) {
        int ec = nt_ref(nt, root, "else_clause");
        if (ec >= 0) nb_mark_reads(c, ec, s, nm, marked);
      }
    }
  }
  if (k == NK_IfNode) {
    int pred = nt_ref(nt, root, "predicate");
    int then_b = nt_ref(nt, root, "statements");
    int else_b = nt_ref(nt, root, "subsequent");
    if (nb_pred_matches_wait(c, pred, s, nm, need) && else_b >= 0)
      nb_mark_reads(c, else_b, s, nm, marked);
    else if (nb_pred_matches_int(c, pred, s, nm, need) && then_b >= 0)
      nb_mark_reads(c, then_b, s, nm, marked);
  }
  if (k == NK_UnlessNode) {
    int pred = nt_ref(nt, root, "predicate");
    int then_b = nt_ref(nt, root, "statements");
    int else_b = nt_ref(nt, root, "else_clause");
    if (nb_pred_matches_wait(c, pred, s, nm, need) && then_b >= 0)
      nb_mark_reads(c, then_b, s, nm, marked);
    else if (nb_pred_matches_int(c, pred, s, nm, need) && else_b >= 0)
      nb_mark_reads(c, else_b, s, nm, marked);
  }
  if (k == NK_StatementsNode) {
    int n = 0; const int *bb = nt_arr(nt, root, "body", &n);
    for (int i = start_i; i < n; i++) {
      NodeKind ck = nt_kind(nt, bb[i]);
      int narrows_after = 0;
      if (ck == NK_IfNode) {
        int pred = nt_ref(nt, bb[i], "predicate");
        int then_b = nt_ref(nt, bb[i], "statements");
        int else_b = nt_ref(nt, bb[i], "subsequent");
        if (nb_pred_matches_wait(c, pred, s, nm, need) && isa_node_diverges(c, then_b))
          narrows_after = 1;
        else if (nb_pred_matches_int(c, pred, s, nm, need) && nb_else_diverges(c, else_b))
          narrows_after = 1;
      }
      else if (ck == NK_UnlessNode) {
        int pred = nt_ref(nt, bb[i], "predicate");
        int then_b = nt_ref(nt, bb[i], "statements");
        int else_b = nt_ref(nt, bb[i], "else_clause");
        if (nb_pred_matches_int(c, pred, s, nm, need) && isa_node_diverges(c, then_b))
          narrows_after = 1;
        else if (nb_pred_matches_wait(c, pred, s, nm, need) && nb_else_diverges(c, else_b))
          narrows_after = 1;
      }
      else if (ck == NK_CaseNode && nb_local_read_matches(c, nt_ref(nt, bb[i], "predicate"), s, nm)) {
        int nw = 0; const int *wv = nt_arr(nt, bb[i], "conditions", &nw);
        int covered = 0;
        for (int w = 0; wv && w < nw && !narrows_after; w++) {
          if (nt_kind(nt, wv[w]) != NK_WhenNode) break;
          int nc = 0; const int *cv = nt_arr(nt, wv[w], "conditions", &nc);
          int hit = 0;
          for (int j = 0; j < nc; j++) {
            if (nb_sym_bits(nt, cv[j]) && !nb_cmp_reopened(c, wv[w], "===", cv[j])) hit |= nb_sym_bits(nt, cv[j]);
            if (nb_const_is_builtin(c, cv[j], "Symbol") && !nb_case_eq_reopened(c, bb[i], cv[j])) hit |= NB_WAIT_ANY;
          }
          if (!isa_node_diverges(c, nt_ref(nt, wv[w], "statements"))) break;
          covered |= hit;
          if (need && (covered & need) == need) narrows_after = 1;
        }
      }
      if (narrows_after) {
        for (int j = i + 1; j < n; j++) nb_mark_reads(c, bb[j], s, nm, marked);
      }
      nb_mark_guards(c, bb[i], s, nm, need, 0, marked);
    }
    return;
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, root); nt_child_next(nt, &_ci, &_ch); ) nb_mark_guards(c, _ch, s, nm, need, 0, marked); }
}

/* Locate the StatementsNode directly containing `w_id` and its index, so only
   statements strictly following the write are narrowed (guards before a write
   or after a conditional write could still observe nil). */
static int nb_find_write_stmt(const NodeTable *nt, int root, int w_id, int *out_stmt, int *out_idx) {
  if (root < 0) return 0;
  NodeKind k = nt_kind(nt, root);
  if (k == NK_NONE || nt_is_class_mod_def_kind(k)) return 0;
  if (k == NK_StatementsNode) {
    int n = 0; const int *bb = nt_arr(nt, root, "body", &n);
    for (int i = 0; i < n; i++) {
      if (bb[i] == w_id) { *out_stmt = root; *out_idx = i; return 1; }
      if (nb_find_write_stmt(nt, bb[i], w_id, out_stmt, out_idx)) return 1;
    }
    return 0;
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, root); nt_child_next(nt, &_ci, &_ch); )
      if (nb_find_write_stmt(nt, _ch, w_id, out_stmt, out_idx)) return 1; }
  return 0;
}

static int nb_value_markers(Compiler *c, int val, int depth);
static int nb_local_markers(Compiler *c, int val, int depth);
static int nb_call_int_nonnil(Compiler *c, int val);

/* The names an attr_*, a Struct or Data member, an alias or a define_method may define, read in one walk
   of the program; `any` when one of them has a name the source does not show. They are read from kinds,
   names, refs and argument lists alone, so they stand until one of those is edited (every edit but an int
   field's: NodeTable.int_edits). */
static struct {
  ANameHash names;
  int any;
  const NodeTable *nt;
  int count;
  unsigned version;
  unsigned long edits;
} g_nb_other;
static void nb_other_names_fill(const NodeTable *nt) {
  if (g_nb_other.nt == nt && g_nb_other.count == nt->count && g_nb_other.version == nt->version &&
      g_nb_other.edits == nt->edits - nt->int_edits)
    return;
  anh_free(&g_nb_other.names);
  memset(&g_nb_other, 0, sizeof g_nb_other);
  g_nb_other.nt = nt; g_nb_other.count = nt->count; g_nb_other.version = nt->version;
  g_nb_other.edits = nt->edits - nt->int_edits;
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, id) {
    int nn = nt_ref(nt, id, "new_name");
    const char *v = nn >= 0 ? nt_str(nt, nn, "value") : NULL;
    if (!v) { g_nb_other.any = 1; return; }
    anh_add(&g_nb_other.names, v);
  }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *cn = nt_str(nt, id, "name");
    if (!cn) continue;
    int member_form = sp_streq(cn, "new") || sp_streq(cn, "define") || sp_streq(cn, "alias_method") ||
      sp_streq(cn, "define_method") || strncmp(cn, "attr", 4) == 0;
    if (!member_form) continue;
    int an = 0; const int *av = nt_call_args(nt, id, &an);
    for (int a = 0; av && a < an; a++) {
      NodeKind ak = nt_kind(nt, av[a]);
      if (ak != NK_SymbolNode && ak != NK_StringNode) continue;
      const char *v = nt_str(nt, av[a], "value");
      if (!v) v = nt_str(nt, av[a], "unescaped");
      if (v) anh_add(&g_nb_other.names, v);
      else if (ak == NK_SymbolNode) { g_nb_other.any = 1; return; }
    }
  }
}

/* The first scope from s on, of those named `name`, that a def makes, or -1. */
static int nb_def_scope_from(Compiler *c, const char *name, int s) {
  while (s >= 0 && c->scopes[s].def_node < 0) s = an_scopes_named_next(c, name, s);
  return s;
}

/* Is `name` a method the program defines with `def` alone? An attr_*, a Struct or Data member, an alias,
   a define_method or a method_missing can answer the call with a value no def's leaf shows. The defs are
   asked first: most calls are of a name the program defines nowhere (`e = method(:m)`). */
static int nb_name_def_only(Compiler *c, const char *name) {
  if (nb_def_scope_from(c, "method_missing", an_scopes_named_first(c, "method_missing")) >= 0) return 0;
  if (nb_def_scope_from(c, name, an_scopes_named_first(c, name)) < 0) return 0;
  nb_other_names_fill(c->nt);
  return !g_nb_other.any && !anh_has(&g_nb_other.names, name);
}

typedef struct { const NodeTable *nt; int *out, n, cap, bad; } NbLeaves;
static int nb_leaf_collect(const VpLeaf *leaf, void *ud) {
  NbLeaves *a = ud;
  if (leaf->kind != VPK_EXPR || a->n >= a->cap) { a->bad = 1; return 1; }
  /* (a leaf that is the value only when falsy, the left operand of an `&&` however it is nested in a
     conditional or parentheses: an Integer-typed read can be nil there, so only a literal Integer or
     marker symbol, which is never falsy, is a value) */
  if (leaf->reach & VPR_FALSY) {
    NodeKind k = nt_kind(a->nt, leaf->node);
    if (k != NK_IntegerNode && k != NK_SymbolNode) { a->bad = 1; return 1; }
  }
  a->out[a->n++] = leaf->node;
  return 0;
}

/* The values method scope `mi` answers, as method_value_leaves lists them and also the left operand of
   an `&&` (`flag && :wait_writable` answers flag when it is falsy). A path that answers nil (an `if`
   with no else) or a walk that gives up answers -1. */
static int nb_method_leaves(Compiler *c, int mi, int *out, int cap) {
  const Scope *m = &c->scopes[mi];
  NbLeaves a = { c->nt, out, 0, cap, 0 };
  const unsigned fl = VP_FOLLOW_RETURN | VP_AND_LEFT | VPS_ALL;
  if (m->body < 0) return -1;
  for_each_value_position(c->nt, m->body, fl, nb_leaf_collect, &a);
  if (comp_scope_index_is_frozen()) {
    for (int r = comp_ret_first(c, mi); r >= 0 && !a.bad; r = comp_ret_next(c, r))
      for_each_value_position(c->nt, r, fl, nb_leaf_collect, &a);
  } else {
    NT_FOREACH_KIND(c->nt, NK_ReturnNode, r) {
      if (a.bad) break;
      if (comp_scope_of(c, r) == m) for_each_value_position(c->nt, r, fl, nb_leaf_collect, &a);
    }
  }
  return a.bad ? -1 : a.n;
}

/* A call of the program's own method: the markers its values may be, -1 where one value is none of an
   Integer and the marker symbols. The call's receiver may be typed by what has reached it so far, so a name only def defines,
   on a receiver of a class of the program, and every method of the name must qualify. A wrapper
   `def write_piece(b) = @io.write_nonblock(b, exception: false)`, or the OpenSSL package's
   SSLSocket#write_nonblock, qualifies. */
static int nb_wrapper_markers(Compiler *c, int val, int depth) {
  enum { NB_LEAVES = 16 };
  if (depth >= 6) return -1;
  const char *name = nt_str(c->nt, val, "name");
  /* (the call is not resolved here, which would type it before its receiver settles: the methods of
     the name stand for it, and a call on self inside a module is in the classes that include it) */
  int recv = nt_ref(c->nt, val, "receiver");
  int on_self = recv < 0 || nt_kind(c->nt, recv) == NK_SelfNode;
  if (!name) return -1;
  if (!nb_name_def_only(c, name)) return -1;
  if (!on_self && !ty_is_object(infer_type(c, recv))) return -1;
  int bits = 0, found = 0;
  for (int i = nb_def_scope_from(c, name, an_scopes_named_first(c, name));
       i >= 0;
       i = nb_def_scope_from(c, name, an_scopes_named_next(c, name, i))) {
    int lv[NB_LEAVES], nl = nb_method_leaves(c, i, lv, NB_LEAVES);
    if (nl <= 0) return -1;
    found = 1;
    for (int j = 0; j < nl; j++) {
      int m = nb_value_markers(c, lv[j], depth + 1);
      if (m < 0) return -1;
      bits |= m;
    }
  }
  return found ? bits : -1;
}

/* An Integer-typed value can be nil (`xs[i]` past the end, a Hash lookup), so a call is an Integer only
   where its kind says so: an operator of Integer on an Integer, or a function the program binds to a C
   function that returns an int (an ffi_func or a native_func). */
static int nb_call_int_nonnil(Compiler *c, int val) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, val, "name");
  int recv = nt_ref(nt, val, "receiver");
  if (!name || recv < 0 || nt_safe_nav(nt, val) || nt_attr_write(nt, val) || nt_ref(nt, val, "block") >= 0) return 0;
  static const char *const ops[] = { "+", "-", "*", "/", "%", "**", "&", "|", "^", "<<", ">>", "-@", "abs", "succ",
                                     "pred", NULL };
  for (int i = 0; ops[i]; i++)
    if (sp_streq(name, ops[i]) && infer_type(c, recv) == TY_INT && infer_type(c, val) == TY_INT) return 1;
  NodeKind rk = nt_kind(nt, recv);
  if ((rk != NK_ConstantReadNode && rk != NK_ConstantPathNode) || infer_type(c, val) != TY_INT) return 0;
  const char *mod = const_key_at(c, recv);
  if (!mod) return 0;
  int nv = comp_native_find(c, mod, name);
  if (nv >= 0) return c->native_funcs[nv].ret && sp_streq(c->native_funcs[nv].ret, "int");
  int f = ffi_find_func(c, mod, name);
  return f >= 0 && c->ffi_funcs[f].ret && sp_streq(c->ffi_funcs[f].ret, "int");
}

/* What nb_local_writes_markers answered for a local (its scope, name and depth) in this pass of
   narrow_nonblock_guards. Every read of a local asks the same of its writes, so without it a local
   written N times from reads of y, itself written N times from z (`x = y`, `y = z`), asked y's writes
   once per read and z's once per read of each, and scanned every write of the program each time: N^3.
   The answer also reads types (infer_type), which a guard marked in the pass may change, so the pass
   drops what it holds whenever it marks one; and so may any other change of a type or of the tree in
   the pass (a call inferred for the first time), which moves what infer_type's own memo is keyed by
   (infer_memo_edits), so a lookup drops what it holds when that has moved since. */
static struct { ANameHash keys; char **own; int *val, n, cap; unsigned long edits; } g_nb_lm;
static void nb_lm_clear(void) {
  for (int i = 0; i < g_nb_lm.n; i++) free(g_nb_lm.own[i]);
  anh_free(&g_nb_lm.keys);
  memset(&g_nb_lm.keys, 0, sizeof g_nb_lm.keys);
  g_nb_lm.n = 0;
}

static int nb_local_writes_markers(Compiler *c, Scope *sc, const char *nm, int depth);
/* A read of a local the method writes: its writes' values (all of them plain `n = v`) decide, when a
   write has run before the read on each path; a parameter, a block parameter or a local nothing writes is
   not proven. */
static int nb_local_markers(Compiler *c, int val, int depth) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, val, "name");
  Scope *sc = comp_scope_of(c, val);
  if (!nm || !sc || depth >= 6) return -1;
  const LocalVar *lv = scope_local(sc, nm);
  if (!lv || lv->is_param || lv->is_block_param) return -1;
  /* (a write that may not have run before the read leaves nil: `v = 2 if set`, a write in a loop or block) */
  if (du_read_maybe_unset(c, val, nm)) return -1;
  char key[64];
  snprintf(key, sizeof key, "%p:%d:", (void *)sc, depth);
  size_t kl = strlen(key), nl = strlen(nm);
  char *k = sp_xmalloc(kl + nl + 1);
  memcpy(k, key, kl); memcpy(k + kl, nm, nl + 1);
  unsigned long ed = infer_memo_edits(c);
  if (ed != g_nb_lm.edits) { nb_lm_clear(); g_nb_lm.edits = ed; }
  int ix = anh_find(&g_nb_lm.keys, k);
  if (ix >= 0) { free(k); return g_nb_lm.val[ix]; }
  int r = nb_local_writes_markers(c, sc, nm, depth);
  /* (an answer worked out across such a change is not kept: a fresh walk would read the new types) */
  if (infer_memo_edits(c) != ed) { free(k); return r; }
  if (g_nb_lm.n == g_nb_lm.cap) {
    g_nb_lm.cap = g_nb_lm.cap ? g_nb_lm.cap * 2 : 64;
    g_nb_lm.own = sp_xrealloc(g_nb_lm.own, sizeof(char *) * (size_t)g_nb_lm.cap);
    g_nb_lm.val = sp_xrealloc(g_nb_lm.val, sizeof(int) * (size_t)g_nb_lm.cap);
  }
  anh_add(&g_nb_lm.keys, k);
  g_nb_lm.own[g_nb_lm.n] = k;
  g_nb_lm.val[g_nb_lm.n++] = r;
  return r;
}

/* The markers of the values the writes of local nm of scope sc store, -1 where one is not proven. */
static int nb_local_writes_markers(Compiler *c, Scope *sc, const char *nm, int depth) {
  const NodeTable *nt = c->nt;
  int si = (int)(sc - c->scopes);
  int bits = 0, found = 0;
  for (int w = comp_lvw_first_sc(c, si, nm); w >= 0; w = comp_lvw_next_sc(c, w)) {
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, nm) || comp_scope_of(c, w) != sc) continue;
    NodeKind wk = nt_kind(nt, w);
    if (wk != NK_LocalVariableWriteNode) {
      if (comp_is_local_write(wk)) return -1;
      continue;
    }
    int m = nb_value_markers(c, nt_ref(nt, w, "value"), depth + 1);
    if (m < 0) return -1;
    bits |= m;
    found = 1;
  }
  return found ? bits : -1;
}

/* The marker symbols the value of `val` may be where it is an Integer (one word) or a marker symbol
   (:wait_writable, :wait_readable) and nothing else: a bit set of NB_WAITW and NB_WAITR, or -1. */
static int nb_value_markers(Compiler *c, int val, int depth) {
  const NodeTable *nt = c->nt;
  val = nt_paren_single(nt, val);
  if (val < 0) return -1;
  /* (a `return v` among a method's values) */
  if (nt_kind(nt, val) == NK_ReturnNode) {
    int ra = nt_ref(nt, val, "arguments"), rn = 0;
    const int *rv = ra >= 0 ? nt_arr(nt, ra, "arguments", &rn) : NULL;
    return rn == 1 ? nb_value_markers(c, rv[0], depth) : -1;
  }
  NodeKind vk = nt_kind(nt, val);
  if (vk == NK_SymbolNode) return nb_sym_bits(nt, val) ? nb_sym_bits(nt, val) : -1;
  if (vk == NK_IntegerNode) return 0;
  if (vk == NK_LocalVariableReadNode) return nb_local_markers(c, val, depth);
  if (vk != NK_CallNode) return -1;
  if (nt_ref(nt, val, "block") >= 0) return -1;
  const char *name = nt_str(nt, val, "name");
  int is_write = name && sp_streq(name, "write_nonblock");
  int is_conn = name && !is_write && sp_streq(name, "connect_nonblock");
  /* At depth == 0, narrow_nonblock_guards only proceeds when the return value
     is > 0 (a nonzero marker bitmask). A call that is neither write_nonblock /
     connect_nonblock nor a def-only wrapper can only return 0 (diverging /
     non-nil int) or -1, so skip the expensive cplan_kernel_diverges and
     nb_call_int_nonnil checks. */
  if (depth == 0) {
    if (!name || nt_safe_nav(nt, val) || nt_attr_write(nt, val)) return -1;
    if (!is_write && !is_conn && !nb_name_def_only(c, name)) return -1;
  }
  /* (a raise or exit leaves no value) */
  if (cplan_kernel_diverges(c, val, -1, -1)) return 0;
  if (nb_call_int_nonnil(c, val)) return 0;
  if (!name) return -1;
  /* (`io&.write_nonblock(..)` answers nil for a nil io, which passes the guard and is no Integer) */
  if (nt_safe_nav(nt, val)) return -1;
  /* (`w.piece = v` and `w[k] = v` are worth the assigned value, not what the setter returns) */
  if (nt_attr_write(nt, val)) return -1;
  int recv = nt_ref(nt, val, "receiver");
  if ((!is_write && !is_conn) || recv < 0 || infer_type(c, recv) != TY_IO) return nb_wrapper_markers(c, val, depth);
  int an = 0; const int *av = nt_call_args(nt, val, &an);
  if (!av || an < 1 || nt_argv_has_splat(nt, av, an)) return -1;
  if (is_conn) {
    int kwh = nt_argv_kwh(nt, av, an);
    int pos = kwh >= 0 ? an - 1 : an;
    if (pos < 1 || pos > 2 || an > 3) return -1;
  }
  if (io_reopen_class(c, val, name) >= 0 ||
      an_builtin_reopen_answers(c, val, name, recv, TY_IO, 0))
    return -1;
  return NB_WAITW;
}

static int nb_count_writes_in_scope(Compiler *c, int root, Scope *s, const char *nm) {
  if (root < 0) return 0;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, root);
  if (k == NK_NONE || nt_is_class_mod_def_kind(k)) return 0;
  int count = 0;
  if (k == NK_LocalVariableWriteNode || k == NK_LocalVariableTargetNode ||
      k == NK_LocalVariableOperatorWriteNode || k == NK_LocalVariableOrWriteNode ||
      k == NK_LocalVariableAndWriteNode) {
    const char *wn = nt_str(nt, root, "name");
    if (wn && sp_streq(wn, nm) && comp_scope_of(c, root) == s)
      count += (k == NK_LocalVariableWriteNode) ? 1 : 2;
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, root); nt_child_next(nt, &_ci, &_ch); ) {
      count += nb_count_writes_in_scope(c, _ch, s, nm);
      if (count > 1) return count;
    } }
  return count;
}

static void nb_widen_params_of_dropped(Compiler *c, const int *prev, int np, const int *now, int nnew) {
  const NodeTable *nt = c->nt;
  int any = 0;
  for (int i = 0; i < np && !any; i++) {
    int found = 0;
    for (int j = 0; j < nnew && !found; j++) if (now[j] == prev[i]) found = 1;
    if (!found) any = 1;
  }
  if (!any) return;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int an = 0; const int *av = nt_call_args(nt, id, &an);
    if (!av || an <= 0) continue;
    int hit = 0;
    for (int a = 0; a < an && !hit; a++) {
      int dropped = 0;
      for (int i = 0; i < np && !dropped; i++) if (prev[i] == av[a]) {
        int found = 0;
        for (int j = 0; j < nnew && !found; j++) if (now[j] == prev[i]) found = 1;
        dropped = !found;
      }
      hit = dropped;
    }
    if (!hit) continue;
    int tg[CPT_MAX], n = cplan_targets(c, id, tg, CPT_MAX);
      for (int t = 0; t < n; t++) {
      Scope *ts = &c->scopes[tg[t]];
      for (int k = 0; k < ts->nparams; k++) {
        int a = call_param_arg(c, ts, av, an, k);
        if (a < 0) continue;
        int dropped = 0;
        for (int i = 0; i < np && !dropped; i++) if (prev[i] == a) {
          int found = 0;
          for (int j = 0; j < nnew && !found; j++) if (now[j] == prev[i]) found = 1;
          dropped = !found;
        }
        if (!dropped) continue;
        LocalVar *lp = scope_local(ts, ts->pnames[k]);
        if (lp && !lp->rbs_seeded) lv_set_type(lp, ty_unify(lp->type, TY_POLY));
      }
    }
  }
}

int narrow_nonblock_guards(Compiler *c) {
  const NodeTable *nt = c->nt;
  int marked = 0;
  if (g_nb_nt != nt) { g_nb_nt = nt; g_nb_nmarks = 0; }
  /* Only :wait_writable / :wait_readable symbols or write_nonblock /
     connect_nonblock calls can produce nonzero nb_value_markers; skip the
     full LocalVariableWriteNode scan when none exist and nothing was marked. */
  if (g_nb_nmarks == 0 &&
      an_calls_named_first(c, "write_nonblock") < 0 &&
      an_calls_named_first(c, "connect_nonblock") < 0 &&
      !nt_sym_lookup(nt, "wait_writable", 13) &&
      !nt_sym_lookup(nt, "wait_readable", 13))
    return 0;
  int nprev = g_nb_nmarks;
  int *prev = nprev ? malloc(sizeof(int) * (size_t)nprev) : NULL;
  if (prev) memcpy(prev, g_nb_marks, sizeof(int) * (size_t)nprev);
  for (int i = 0; i < nprev; i++)
    if (prev[i] < nt->count && comp_nilnarrow_stored(c, prev[i]) == TY_INT) comp_set_nilnarrow(c, prev[i], TY_UNKNOWN);
  g_nb_nmarks = 0;
  nb_lm_clear();
  int lm_marks = 0;
  NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, id) {
    Scope *s = comp_scope_of(c, id);
    if (!s || s->cs_synth) continue;
    SpSymId sym = nt_name_sym(nt, id);
    const char *nm = nt_sym_cstr(nt, sym);
    int val = nt_ref(nt, id, "value");
    if (!nm || val < 0) continue;
    LocalVar *lv = scope_local_sym(nt, s, sym);
    if (!lv || lv->type != TY_POLY || lv->is_param || lv->is_block_param ||
        lv->is_cell || lv->rbs_seeded) continue;
    /* (a guard marked since may change what infer_type answers, which the held answers read) */
    if (g_nb_nmarks != lm_marks) { nb_lm_clear(); lm_marks = g_nb_nmarks; }
    int need = nb_value_markers(c, val, 0);
    if (need <= 0) continue;
    int body = s->body >= 0 ? s->body : (s->def_node >= 0 ? nt_ref(nt, s->def_node, "body") : -1);
    if (body < 0) continue;
    if (guard_scope_writes(c, body, s, nm, 1)) continue;
    if (nb_count_writes_in_scope(c, body, s, nm) != 1) continue;
    int st_node = -1, st_idx = -1;
    if (!nb_find_write_stmt(nt, body, id, &st_node, &st_idx)) continue;
    nb_mark_guards(c, st_node, s, nm, need, st_idx + 1, &marked);
  }
  /* a change: a read marked now that was not before, or the reverse */
  qsort(g_nb_marks, (size_t)g_nb_nmarks, sizeof(int), sp_int_cmp);
  if (prev) qsort(prev, (size_t)nprev, sizeof(int), sp_int_cmp);
  int nnew = 0;
  for (int i = 0; i < g_nb_nmarks; i++) if (i == 0 || g_nb_marks[i] != g_nb_marks[i - 1]) g_nb_marks[nnew++] = g_nb_marks[i];
  g_nb_nmarks = nnew;
  int np = 0;
  for (int i = 0; i < nprev; i++) if (i == 0 || prev[i] != prev[i - 1]) prev[np++] = prev[i];
  if (np != nnew) marked = 1;
  else for (int i = 0; i < np; i++) if (prev[i] != g_nb_marks[i]) { marked = 1; break; }
  /* A read marked on an earlier round and not now (its receiver was widened after the round) was
     an Integer argument that typed its callee's parameter, which only widens: the parameter takes
     the boxed value, as the read does. */
  if (marked) nb_widen_params_of_dropped(c, prev, np, g_nb_marks, nnew);
  free(prev);
  return marked;
}
