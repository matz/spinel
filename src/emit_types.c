/* emit_types.c -- --emit-types, --emit-rbs, --warn-widen, --warn-boxed-builtin,
   and --warn-conditional-def diagnostic/artifact reporters (extracted from
   src/codegen.c). */

#include "emit_types.h"
#include "codegen_internal.h"
#include "call_plan.h"
#include "builtin_names.h"
#include "value_pos.h"
#include "value_origin.h"
#include "sp_xalloc.h"

#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Spliced-scope tracking and why_slice file cache owned by this reporter TU. */
static unsigned char *g_spliced;
static int g_spliced_n, g_spliced_known;
static char *g_why_path, *g_why_text;

void emit_types_spliced_reset(void) {
  g_spliced_known = 0;
  if (g_spliced) memset(g_spliced, 0, (size_t)g_spliced_n);
}

void emit_types_note_spliced(Compiler *c, int si) {
  if (si < 0 || si >= c->nscopes) return;
  if (si >= g_spliced_n) {
    int n = c->nscopes;
    g_spliced = sp_xrealloc(g_spliced, (size_t)n);
    memset(g_spliced + g_spliced_n, 0, (size_t)(n - g_spliced_n));
    g_spliced_n = n;
  }
  g_spliced[si] = 1;
}

void emit_types_spliced_done(void) { g_spliced_known = 1; }

void emit_types_caches_free(void) {
  free(g_why_path); g_why_path = NULL;
  free(g_why_text); g_why_text = NULL;
}

void write_program_report(const char *path, char *text) {
  if (!write_text_file(path, text)) exit(1);
  free(text);
}

static const char *cond_def_when(CdWhen how) {
  switch (how) {
    case CDH_ITER: return "may not run whole, or exactly once, as the program loads";
    case CDH_KEPT: return "runs only if the method given its block calls it";
    case CDH_LATER: return "runs when the body holding it does, not as the program loads";
    default: return "runs only under a condition";
  }
}

void warn_conditional_defs(Compiler *c) {
  for (int i = 0; i < g_ncond_defs; i++) {
    const CdWarn *d = &g_cond_defs[i];
    fprintf(stderr, "spinel: %s:%d:%d: warning: `%s` %s: the run decides what it defines, not the compiler\n",
            emit_file_path(c, d->file), d->line, d->col + 1, d->what, cond_def_when(d->how));
    if (d->why) fprintf(stderr, "spinel: %s:%d:%d: note: %s holds it\n", emit_file_path(c, d->why_file), d->why_line, d->why_col + 1, d->why);
  }
}

/* Append `s` to `b`, escaping it as a JSON string body (no surrounding quotes). */
void json_escape_into(Buf *b, const char *s) {
  if (!s) return;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    unsigned char ch = *p;
    switch (ch) {
      case '"':  buf_puts(b, "\\\""); break;
      case '\\': buf_puts(b, "\\\\"); break;
      case '\n': buf_puts(b, "\\n"); break;
      case '\t': buf_puts(b, "\\t"); break;
      case '\r': buf_puts(b, "\\r"); break;
      default:
        if (ch < 0x20) buf_printf(b, "\\u%04x", (unsigned)ch);
        else buf_printf(b, "%c", (int)ch);
    }
  }
}

static void json_str_field(Buf *b, const char *key, const char *val) {
  buf_printf(b, ",\"%s\":\"", key);
  json_escape_into(b, val ? val : "");
  buf_puts(b, "\"");
}

static void json_span_begin(Buf *b, Compiler *c, const char *indent, int fid,
                            int ln, int col, int eln, int ecol) {
  buf_printf(b, "%s{\"file\":\"", indent);
  json_escape_into(b, emit_file_path(c, fid));
  buf_printf(b, "\",\"line\":%d,\"col\":%d", ln, col);
  if (eln > 0) buf_printf(b, ",\"end_line\":%d,\"end_col\":%d", eln, ecol);
}

static void json_node_span_begin(Buf *b, Compiler *c, const char *indent, int id) {
  const NodeTable *nt = c->nt;
  json_span_begin(b, c, indent,
                  (int)nt_int(nt, id, "node_file", 0),
                  (int)nt_int(nt, id, "node_line", 0),
                  (int)nt_int(nt, id, "node_col", 0),
                  (int)nt_int(nt, id, "node_end_line", 0),
                  (int)nt_int(nt, id, "node_end_col", 0));
}

/* Resolve the source file/line of a method's `def`, falling back gracefully
   when positions weren't stamped (no --debug / --line-map). */
int scope_def_line(Compiler *c, Scope *s) {
  if (s->def_node < 0) return 0;
  return (int)nt_int(c->nt, s->def_node, "node_line", 0);
}
const char *scope_def_file(Compiler *c, Scope *s) {
  int fid = s->def_node >= 0 ? (int)nt_int(c->nt, s->def_node, "node_file", 0) : 0;
  return emit_file_path(c, fid);
}


/* Append the RBS form of `t`. Containers recurse via the type lattice's
   element/key/value accessors; the boxed `poly` family and anything
   unrecognized degrade to `untyped`. */
static int rbs_class_path_ok(const char *rn);

static const char *rbs_class_name(Compiler *c, int ci);
/* Does the program call a or b to a value of kind t? A kind holds a second
   class's values beside its own: a File::Stat (File.stat, IO#stat) is the
   TY_IO of the handles, an UnboundMethod (instance_method, unbind) the
   TY_METHOD of a Method. */
static int rbs_program_makes(Compiler *c, TyKind t, const char *a, const char *b) {
  NT_FOREACH_KIND(c->nt, NK_CallNode, id) {
    const char *nm = nt_str(c->nt, id, "name");
    if ((sp_streq(nm, a) || sp_streq(nm, b)) && repr_as_ty(c, id) == t) return 1;
  }
  return 0;
}
static void ty_to_rbs_into(Compiler *c, TyKind t, Buf *b) {
  if (ty_is_object(t)) {
    int cid = ty_object_class(t);
    /* an anonymous Struct has no name, and build_rbs_text declares no
       class for it: its internal StructAnon_<n> is no type */
    if (cid >= 0 && cid < c->nclasses && c->classes[cid].name && !c->classes[cid].is_anon_struct) {
      const char *rn = rbs_class_name(c, cid);
      buf_puts(b, rbs_class_path_ok(rn) ? rn : "untyped");
    }
    else
      buf_puts(b, "untyped");
    return;
  }
  if (ty_is_array(t)) {
    buf_puts(b, "Array[");
    ty_to_rbs_into(c, ty_array_elem(t), b);
    buf_puts(b, "]");
    return;
  }
  if (ty_is_hash(t)) {
    buf_puts(b, "Hash[");
    ty_to_rbs_into(c, ty_hash_key(t), b);
    buf_puts(b, ", ");
    ty_to_rbs_into(c, ty_hash_val(t), b);
    buf_puts(b, "]");
    return;
  }
  switch (t) {
    case TY_INT: case TY_BIGINT:   buf_puts(b, "Integer"); break;
    case TY_FLOAT:                 buf_puts(b, "Float"); break;
    case TY_STRING: buf_puts(b, "String"); break;
    case TY_SYMBOL:                buf_puts(b, "Symbol"); break;
    case TY_BOOL:                  buf_puts(b, "bool"); break;
    case TY_NIL:                   buf_puts(b, "nil"); break;
    case TY_VOID:                  buf_puts(b, "void"); break;
    case TY_RANGE:                 buf_puts(b, an_rbs_range_may_end_float(c) ? "Range[Integer | Float]" : "Range[Integer]"); break;
    case TY_FLOAT_RANGE:           buf_puts(b, "Range[Float]"); break;
    case TY_STR_RANGE:             buf_puts(b, "Range[String]"); break;
    case TY_TIME_RANGE:            buf_puts(b, "Range[Time]"); break;
    case TY_OBJ_RANGE:             buf_puts(b, "Range[untyped]"); break;
    case TY_TIME:                  buf_puts(b, "Time"); break;
    case TY_REGEX:                 buf_puts(b, "Regexp"); break;
    case TY_MATCHDATA:             buf_puts(b, "MatchData"); break;
    case TY_EXCEPTION:             buf_puts(b, "Exception"); break;
    case TY_COMPLEX:               buf_puts(b, "Complex"); break;
    case TY_RATIONAL:              buf_puts(b, "Rational"); break;
    case TY_PROC: case TY_CURRY:   buf_puts(b, "Proc"); break;
    case TY_FIBER:                 buf_puts(b, "Fiber"); break;
    /* $? starts nil and a nonblocking wait can return no status. */
    case TY_PROCESS_STATUS:        buf_puts(b, "Process::Status?"); break;
    case TY_THREAD:                buf_puts(b, "Thread"); break;
    case TY_QUEUE:                 buf_puts(b, "Thread::Queue"); break;
    case TY_MUTEX:                 buf_puts(b, "Thread::Mutex"); break;
    case TY_CONDVAR:               buf_puts(b, "Thread::ConditionVariable"); break;
    case TY_RANDOM:                buf_puts(b, "Random"); break;
    case TY_DIR:                   buf_puts(b, "Dir"); break;
    case TY_ADDRINFO:              buf_puts(b, "Addrinfo"); break;
    case TY_SOCKOPT:               buf_puts(b, "Socket::Option"); break;
    case TY_TMS:                   buf_puts(b, "Process::Tms"); break;
    case TY_METHOD:                buf_puts(b, rbs_program_makes(c, t, "instance_method", "unbind") ? "(Method | UnboundMethod)" : "Method"); break;
    case TY_IO:                    buf_puts(b, rbs_program_makes(c, t, "stat", "lstat") ? "(IO | File::Stat)" : "IO"); break;
    /* ARGF is a constant, which RBS types by the class the core declares it as */
    case TY_ARGF:                  buf_puts(b, "RBS::Unnamed::ARGFClass"); break;
    /* a module's value as well as a class's: Module covers both */
    case TY_CLASS:                 buf_puts(b, "Module"); break;
    default:                       buf_puts(b, "untyped"); break;
  }
}

/* Did s's return widen where the C holds it? An initialize compiled to
   return nothing (repr_method_ret_ty) holds no value: `new` answers the
   object, whatever its last expression was. */
static int ret_slot_widened(const Scope *s) {
  return ty_degraded(s->ret) && repr_method_ret_ty(s) != TY_VOID;
}

/* The parameters of the block s yields to, `(Integer, String)`: each
   position's type joined over s's yields. `(*untyped)` where they differ in
   count, splat or pass keywords, or where s also takes the block as &blk
   (whose calls are not yields). */
static void rbs_block_params_into(Compiler *c, Buf *b, Scope *s) {
  const NodeTable *nt = c->nt;
  int si = (int)(s - c->scopes), arity = -1;
  TyKind pt[16];
  if (!s->blk_param) {
    NT_FOREACH_KIND(nt, NK_YieldNode, nid) {
      if (c->nscope[nid] != si) continue;
      int ya = nt_ref(nt, nid, "arguments"), yn = 0;
      const int *yav = ya >= 0 ? nt_arr(nt, ya, "arguments", &yn) : NULL;
      if (yn > 16 || (arity >= 0 && yn != arity)) { arity = -2; break; }
      for (int i = 0; i < yn; i++) {
        NodeKind ak = nt_kind(nt, yav[i]);
        if (ak == NK_SplatNode || ak == NK_KeywordHashNode || ak == NK_BlockArgumentNode ||
            ak == NK_ForwardingArgumentsNode) { arity = -2; break; }
        TyKind t = repr_as_ty(c, yav[i]);
        if (t == TY_VOID) t = TY_NIL;
        pt[i] = arity < 0 ? t : ty_unify(pt[i], t);
      }
      if (arity == -2) break;
      arity = yn;
    }
  }
  if (arity < 0) { buf_puts(b, "(*untyped)"); return; }
  buf_puts(b, "(");
  for (int i = 0; i < arity; i++) {
    if (i > 0) buf_puts(b, ", ");
    ty_to_rbs_into(c, pt[i] == TY_UNKNOWN ? TY_POLY : pt[i], b);
  }
  buf_puts(b, ")");
}
/* Is s's tail its block's value: a yield, or a call of its &block (in the
   block arm of an `if block_given?`), which each call site splices with its
   own block (method_call_ret)? */
static int rbs_ret_is_block_value(Compiler *c, Scope *s) {
  int mi = (int)(s - c->scopes);
  int last = scope_body_last(c, mi);
  int tl = block_given_tail_then_last(c, last);
  if (tl >= 0) last = tl;
  return last >= 0 && (nt_kind(c->nt, last) == NK_YieldNode || is_blk_param_call(c, last, mi) ||
                       ie_forwards_block_tail(c, last));
}

/* Emit one `  <defprefix>: (params) -> ret` RBS line for scope `s`, with a
   degrade comment when any param/return widened to untyped. */
/* A method's type as RBS, `(Integer, Integer) -> Array[Integer]`. Answers
   whether any slot widened to untyped. */
static int types_json_nullable(Compiler *c, int id, TyKind t, const LocalVar *slot, int *nullable);
static int types_json_return_nullable(Compiler *c, const Scope *s, int *nullable);
/* t as RBS, an Array's element as `T?` when elem_nil says one may be nil
   (`a = [1.0]; a[2] = 3.0` leaves a nil in the gap) */
static void ty_to_rbs_elem_into(Compiler *c, TyKind t, int elem_nil, Buf *b) {
  TyKind e = ty_is_array(t) ? ty_array_elem(t) : TY_UNKNOWN;
  if (!elem_nil || !(ty_is_int_or_float(e) || nil_fact_tracked(e))) { ty_to_rbs_into(c, t, b); return; }
  buf_puts(b, "Array[");
  ty_to_rbs_into(c, e, b);
  buf_puts(b, "?]");
}
/* May an element of a value the method answers be nil: an Integer or Float
   Array's mark, or a pointer Array's nil fact one level in? */
typedef struct { Compiler *c; int nil; } RbsElemNil;
static int rbs_leaf_elem_nil(const VpLeaf *leaf, void *ud) {
  RbsElemNil *e = ud;
  if (leaf->kind == VPK_EXPR && (repr_elem_nil_reach(e->c, leaf->node) || nil_elem_fact_node(e->c, leaf->node)))
    e->nil = 1;
  return e->nil;
}
static int rbs_ret_elem_nil(Compiler *c, Scope *s) {
  RbsElemNil e = { c, 0 };
  if (s->body >= 0) for_each_value_position(c->nt, s->body, VP_FOLLOW_RETURN | VPS_ALL, rbs_leaf_elem_nil, &e);
  for (int r = comp_ret_first(c, (int)(s - c->scopes)); r >= 0 && !e.nil; r = comp_ret_next(c, r))
    if (comp_scope_of(c, r) == s) for_each_value_position(c->nt, r, VP_FOLLOW_RETURN | VPS_ALL, rbs_leaf_elem_nil, &e);
  return e.nil;
}
int method_value_leaves(Compiler *c, int mi, int *out, int cap);
/* Is every value s answers a `File.open` or `File.new` without a block,
   so a File and not any IO? */
static int rbs_ret_is_file(Compiler *c, Scope *s) {
  int lv[16];
  int n = s->ret == TY_IO ? method_value_leaves(c, (int)(s - c->scopes), lv, 16) : 0;
  for (int i = 0; i < n; i++) {
    int recv = nt_kind(c->nt, lv[i]) == NK_CallNode ? nt_ref(c->nt, lv[i], "receiver") : -1;
    if (recv < 0 || const_recv_core_class(c, recv) != CORE_FILE ||
        !is_open_constructor(nt_str(c->nt, lv[i], "name")) || nt_ref(c->nt, lv[i], "block") >= 0) return 0;
  }
  return n > 0;
}
/* Append the type of s's parameter i (its return, everything after `->`,
   when i < 0), without the parameter's `?`, `*` or name. Answers whether
   the slot widened to untyped. */
static int rbs_slot_into(Compiler *c, Buf *b, Scope *s, int i) {
  int degraded = 0, nullable = 0;
  if (i >= 0) {
    LocalVar *p = scope_local(s, s->pnames[i]);
    TyKind pt = (p && p->type != TY_UNKNOWN) ? p->type : TY_POLY;
    if (ty_degraded(pt)) degraded = 1;
    /* RBS types a rest by its element and a keyword rest by its value */
    if (i == s->rest_idx) pt = ty_is_array(pt) ? ty_array_elem(pt) : TY_POLY;
    else if (i == s->kwrest_idx) pt = ty_is_hash(pt) ? ty_hash_val(pt) : TY_POLY;
    /* an element of the slot's Array that may be nil (a gap a write past
       the end left, a nil stored through any name of it) */
    ty_to_rbs_elem_into(c, pt, p && i != s->rest_idx && i != s->kwrest_idx &&
                        ((p->nullable_int_elem & (NIE_MARKED | NIE_REACH)) || p->obj_elem_may_nil), b);
    /* a slot that may hold nil, as --emit-types' "nullable" says (a rest's
       is the Array's, not its element's) */
    if (p && i != s->rest_idx && i != s->kwrest_idx &&
        types_json_nullable(c, -1, pt, p, &nullable) && nullable) buf_puts(b, "?");
    return degraded;
  }
  /* a yielding method called without a block answers another value
     (ret_noblock: the Enumerator of `return to_enum unless block_given?`,
     or of a builtin iterator given the method's own block), which the
     return holds beside the value with a block */
  TyKind nb = s->ret_noblock;
  int two = nb != TY_UNKNOWN && nb != s->ret;
  /* `new` answers the object, whatever initialize's last expression is */
  if (scope_is_initialize(s)) {
    buf_puts(b, "void");
  }
  else if ((two && ty_is_unknown_or_void(s->ret)) || an_rbs_range_result_uncertain(c, s)) {
    buf_puts(b, "untyped");
  }
  else if (ty_is_unknown_or_void(s->ret)) {
    buf_puts(b, "void");
  }
  /* a method whose tail is its block's value answers each call site's block
     value; ret holds the first site's, so where the sites differ the method
     answers any of them */
  else if (rbs_ret_is_block_value(c, s) && yield_value_diverges(c, (int)(s - c->scopes))) {
    buf_puts(b, "untyped");
  }
  else {
    size_t at = b->len;
    if (two) buf_puts(b, "(");
    if (rbs_ret_is_file(c, s)) buf_puts(b, "File");
    else ty_to_rbs_elem_into(c, s->ret, rbs_ret_elem_nil(c, s), b);
    /* a value that may be nil (`a.index(x)`), as --emit-types'
       "return_nullable" says */
    if (types_json_return_nullable(c, s, &nullable) && nullable) buf_puts(b, "?");
    if (ret_slot_widened(s)) degraded = 1;
    if (two) {
      size_t mid = b->len;
      buf_puts(b, " | ");
      if (nb == TY_ENUMERATOR) buf_puts(b, "Enumerator[untyped, untyped]");
      else ty_to_rbs_into(c, nb, b);
      /* two kinds RBS spells alike (an Enumerator and a boxed value are
         both `untyped`) are one type: written once */
      if (b->len - mid - 3 == mid - at - 1 && !memcmp(b->p + at + 1, b->p + mid + 3, mid - at - 1)) {
        buf_erase(b, mid, b->len - mid);
        buf_erase(b, at, 1);
      }
      else buf_puts(b, ")");
    }
  }
  return degraded;
}
/* Append slot i of s, or untyped where a scope of like (the other bodies
   one def runs as) types it otherwise. */
static int rbs_slot_join_into(Compiler *c, Buf *b, Scope *s, int i, Scope *const *like, int nlike) {
  size_t from = b->len;
  int degraded = rbs_slot_into(c, b, s, i);
  for (int k = 0; k < nlike; k++) {
    Buf o; memset(&o, 0, sizeof o);
    degraded |= rbs_slot_into(c, &o, like[k], i);
    int same = o.p && sp_streq(o.p, b->p + from);
    free(o.p);
    if (!same) { b->len = from; b->p[from] = '\0'; buf_puts(b, "untyped"); return 0; }
  }
  return degraded;
}
/* The method type of s joined with like's, slot by slot. */
static int rbs_method_type_join_into(Compiler *c, Buf *b, Scope *s, Scope *const *like, int nlike) {
  int degraded = 0;
  buf_puts(b, "(");
  for (int i = 0; i < s->nparams; i++) {
    if (i > 0) buf_puts(b, ", ");
    if (i == s->rest_idx) buf_puts(b, "*");
    else if (i == s->kwrest_idx) buf_puts(b, "**");
    else {
      if (s->pdefault && s->pdefault[i] >= 0) buf_puts(b, "?");
      if (callee_param_is_declared_kwarg(c, s, s->pnames[i])) buf_printf(b, "%s: ", s->pnames[i]);
    }
    degraded |= rbs_slot_join_into(c, b, s, i, like, nlike);
  }
  buf_puts(b, ")");
  /* the block's value is per call site, not one slot; its parameters are
     what s yields, joined with like's (untyped where they differ) */
  if (s->yields || s->blk_param) {
    buf_puts(b, " ?{ ");
    size_t from = b->len;
    rbs_block_params_into(c, b, s);
    for (int k = 0; k < nlike; k++) {
      Buf o; memset(&o, 0, sizeof o);
      rbs_block_params_into(c, &o, like[k]);
      int same = o.p && sp_streq(o.p, b->p + from);
      free(o.p);
      if (!same) { b->len = from; b->p[from] = '\0'; buf_puts(b, "(*untyped)"); break; }
    }
    buf_puts(b, " -> untyped }");
  }
  buf_puts(b, " -> ");
  degraded |= rbs_slot_join_into(c, b, s, -1, like, nlike);
  return degraded;
}
static int rbs_method_type_into(Compiler *c, Buf *b, Scope *s) {
  return rbs_method_type_join_into(c, b, s, NULL, 0);
}
/* Is rn a constant path RBS can spell (`A::Item`): each segment a capital
   letter and then letters, digits or underscores? A class the compiler makes
   for itself has none (a singleton class's `Lone::::sg::2`, a reopened
   Class's `Class::::reopen`, an anonymous Struct's `StructAnon::4`). */
static int rbs_class_path_ok(const char *rn) {
  if (!rn || !*rn) return 0;
  const char *p = rn;
  for (;;) {
    if (!(*p >= 'A' && *p <= 'Z')) return 0;
    p++;
    while ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_') p++;
    if (!*p) return 1;
    if (p[0] != ':' || p[1] != ':') return 0;
    p += 2;
  }
}
/* The Ruby path RBS names class ci by, NULL for none. A Class.new class
   (class_new_anonymous) is named by the constant write that holds it
   (`X = Class.new { }`, a literal `M.const_set(:X, ...)` lowered to one):
   with none it stays anonymous, and with two only the run knows which names
   it first. Its internal SpinelAnonClass<n> is no class of the program's. */
static const char *rbs_class_name(Compiler *c, int ci) {
  const NodeTable *nt = c->nt;
  const char *cn = c->classes[ci].name;
  /* A record builder assigned directly to a constant (1) already has its name. */
  if (nt_int(nt, c->classes[ci].def_node, "class_new_anonymous", 0) < 2) return class_ruby_name(c, ci);
  const char *nm = NULL;
  int owner = -1, n = 0;
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w) {
    int v = nt_ref(nt, w, "value");
    if (v < 0 || nt_kind(nt, v) != NK_ConstantReadNode || !sp_streq(nt_str(nt, v, "name"), cn)) continue;
    n++; nm = nt_str(nt, w, "name"); owner = elab_cref_at(c, w);
  }
  NT_FOREACH_KIND(nt, NK_ConstantPathWriteNode, w) {
    int v = nt_ref(nt, w, "value"), t = nt_ref(nt, w, "target");
    if (v < 0 || t < 0 || nt_kind(nt, v) != NK_ConstantReadNode || !sp_streq(nt_str(nt, v, "name"), cn)) continue;
    int recv = nt_ref(nt, t, "parent"), core = -1;
    n++; nm = nt_str(nt, t, "name"); owner = recv < 0 ? -1 : elab_class_ref_at(c, recv, &core);
    if (core == CORE_OBJECT) owner = -1;
  }
  if (n != 1 || !nm || owner < -1 || owner >= c->nclasses) return NULL;
  if (owner < 0 || owner == comp_core_class(c, CORE_OBJECT)) return nm;
  const char *on = rbs_class_name(c, owner);
  if (!on) return NULL;
  size_t len = strlen(on) + strlen(nm) + 3;
  char *p = sp_xmalloc(len);
  snprintf(p, len, "%s::%s", on, nm);
  return p;
}
/* The type parameters the core declares a generic class with
   (`Array[unchecked out E]`): a reopening that leaves them out, or changes
   their count, variance or default, is refused by RBS
   (GenericParameterMismatchError). NULL for a class that takes none. */
static const char *rbs_core_type_params(const char *rn) {
  static const char *const tp[][2] = {
    { "Array", "[unchecked out E]" }, { "Hash", "[unchecked out K, unchecked out V]" },
    { "Set", "[unchecked out A]" }, { "Range", "[out E]" }, { "Struct", "[E]" },
    { "Enumerable", "[unchecked out E]" }, { "Enumerator", "[unchecked out E, out R = void]" },
    { "Enumerator::Lazy", "[out E, out R = void]" }, { "Enumerator::Chain", "[out E]" },
    { "Enumerator::Generator", "[out E]" }, { "Enumerator::Product", "[unchecked out E]" },
    { "Thread::Queue", "[E = untyped]" }, { "Thread::SizedQueue", "[E = untyped]" },
    { "ObjectSpace::WeakMap", "[K, V]" }, { "ObjectSpace::WeakKeyMap", "[K, V]" },
    { "Ractor::Port", "[T = untyped]" }, { "NameError", "[T]" }, { "NoMethodError", "[T]" },
    { "FrozenError", "[T]" }, { "KeyError", "[K, R]" }, { "NoMatchingPatternKeyError", "[M, K]" },
  };
  for (size_t i = 0; i < sizeof tp / sizeof tp[0]; i++)
    if (sp_streq(rn, tp[i][0])) return tp[i][1];
  return NULL;
}
/* The type arguments a core superclass that RBS declares generic is written
   with (`Array[untyped]`): RBS refuses it bare. "" for one that takes none. */
static const char *rbs_core_super_args(const char *rn) {
  static const char *const ta[][2] = {
    { "Array", "[untyped]" }, { "Hash", "[untyped, untyped]" }, { "Range", "[untyped]" },
    { "Struct", "[untyped]" }, { "Enumerator", "[untyped, untyped]" }, { "NameError", "[untyped]" },
    { "NoMethodError", "[untyped]" }, { "FrozenError", "[untyped]" }, { "KeyError", "[untyped, untyped]" },
    { "NoMatchingPatternKeyError", "[untyped, untyped]" },
  };
  for (size_t i = 0; i < sizeof ta / sizeof ta[0]; i++)
    if (sp_streq(rn, ta[i][0])) return ta[i][1];
  return "";
}
/* A method the compiler made for itself (`__enum_any?__0`, the reader
   `__spinel_cg_L` of a constant): no method of the program, and not always a
   name RBS can spell. A helper of the other prefixes comes from the prelude,
   so the program's own `def __int_cents` is the program's. */
static int rbs_internal_name(Compiler *c, int si) {
  static const char *const pre[] = { "__enum", "__int_", "__flt_", "__cmp_", "__mon_", NULL };
  const char *name = c->scopes[si].name;
  if (!name) return 0;
  if (strncmp(name, "__spinel_", 9) == 0) return 1;
  for (int i = 0; pre[i]; i++)
    if (strncmp(name, pre[i], strlen(pre[i])) == 0) return comp_scope_is_prelude(c, si);
  return 0;
}
/* Is name UTF-8? An RBS file is, but a name keeps the bytes of its source,
   and a source with a magic comment (`# encoding: Shift_JIS`) need not be:
   `値段` is 0x92 0x6C 0x92 0x69 there, which neither rbs nor --rbs reads. */
static int rbs_name_utf8(const char *name) {
  for (const unsigned char *p = (const unsigned char *)name; *p; ) {
    int n = *p < 0x80 ? 1 : (*p >= 0xC2 && *p <= 0xDF) ? 2 : (*p >= 0xE0 && *p <= 0xEF) ? 3 : (*p >= 0xF0 && *p <= 0xF4) ? 4 : 0;
    if (!n) return 0;
    for (int i = 1; i < n; i++) if ((p[i] & 0xC0) != 0x80) return 0;
    if ((p[0] == 0xE0 && p[1] < 0xA0) || (p[0] == 0xED && p[1] >= 0xA0) ||
        (p[0] == 0xF0 && p[1] < 0x90) || (p[0] == 0xF4 && p[1] >= 0x90)) return 0;
    p += n;
  }
  return 1;
}
/* Can RBS write the method name, bare or quoted? A quoted name runs to the
   next backquote, with no escape, and cannot lead with a space or a colon,
   so a define_method's `é`x`, ` sp` or `:c` has no spelling. */
static int rbs_name_writable(const char *name) {
  return sp_streq(name, "`") || (!strchr(name, '`') && name[0] != ' ' && name[0] != ':');
}
/* A method --emit-rbs leaves out: one the compiler made for itself, by its
   prefix or as name_is_synth_method knows it (`each#pf`, `__inc 0 say`,
   `__noarg to_s`, `__to_enum#each`, `kind#__cond1`), one whose name or a
   keyword's is not UTF-8, which an RBS file cannot hold, one whose name RBS
   cannot write, and a Struct's iterator (scope_is_struct_synth), which the
   class inherits from Struct. */
static int rbs_left_out(Compiler *c, int si) {
  Scope *s = &c->scopes[si];
  if (rbs_internal_name(c, si) || name_is_synth_method(c, s->name) || !rbs_name_utf8(s->name) ||
      !rbs_name_writable(s->name) || scope_is_struct_synth(c, si)) return 1;
  for (int i = 0; i < s->nparams; i++)
    if (s->pnames[i] && !rbs_name_utf8(s->pnames[i]) && callee_param_is_declared_kwarg(c, s, s->pnames[i])) return 1;
  return 0;
}
/* A name of an alias --emit-rbs leaves out, as rbs_left_out leaves out a
   method of the name: one the compiler made, one not UTF-8, or one RBS
   cannot write. */
static int rbs_name_left_out(Compiler *c, const char *name) {
  return strncmp(name, "__spinel_", 9) == 0 || name_is_synth_method(c, name) || !rbs_name_utf8(name) ||
         !rbs_name_writable(name);
}
/* Per file of the load graph, 1 when it is the program's own: the entry, and
   a file a file of the program's loads, unless `require` found it in lib/,
   builtins/ or a package (nt_file_tier; a `-I` root's file is the
   project's). A file a package's file loads by require_relative
   (packages/date/date/core.rb) is the package's. NULL until
   build_rbs_text marks them. */
static unsigned char *g_rbs_prog_file;
static int g_rbs_prog_nfile;
static void rbs_mark_program_files(Compiler *c) {
  const NodeTable *nt = c->nt;
  int nf = nt_nroots(nt);
  g_rbs_prog_nfile = nf;
  g_rbs_prog_file = sp_xcalloc((size_t)nf, 1);
  g_rbs_prog_file[0] = 1;
  for (int changed = 1; changed; ) {
    changed = 0;
    NT_FOREACH_KIND(nt, NK_LoadNode, ld) {
      long long sf = nt_int(nt, ld, "node_src_file", -1);
      int from = (int)(sf >= 0 ? sf : nt_int(nt, ld, "node_file", 0));
      if (from < 0 || from >= nf || !g_rbs_prog_file[from]) continue;
      int nc = prog_load_ncand(nt, ld);
      for (int k = -1; k < nc; k++) {
        int to = k < 0 ? (int)nt_int(nt, ld, "target_file", -1) : prog_load_cand(nt, ld, k);
        if (to <= 0 || to >= nf || g_rbs_prog_file[to]) continue;
        int tier = nt_file_tier(nt, to);
        if (tier != SP_LIB_NONE && tier != SP_LIB_ROOT) continue;
        g_rbs_prog_file[to] = 1;
        changed = 1;
      }
    }
  }
}
/* Is node `id` of the program's own source: in a file of the program's
   (rbs_mark_program_files), not the builtins/ prelude a parser splice stamps
   (node_bi)? Spinel's own Ruby (`Process.detach`, Set, Date) is no class or
   method of the program, and core RBS already declares the half of it Ruby
   has. */
static int rbs_node_of_program(Compiler *c, int id) {
  if (id < 0 || nt_int(c->nt, id, "node_bi", 0)) return 0;
  long long sf = nt_int(c->nt, id, "node_src_file", -1);
  int f = (int)(sf >= 0 ? sf : nt_int(c->nt, id, "node_file", 0));
  return f >= 0 && f < g_rbs_prog_nfile && g_rbs_prog_file[f];
}
/* Does class ci have a method --emit-rbs writes (rbs_class_methods)? */
static int rbs_class_has_method(Compiler *c, int ci) {
  for (int si = 1; si < c->nscopes; si++) {
    Scope *s = &c->scopes[si];
    if (s->class_id == ci && s->name && *s->name && s->shadow != SHADOW_PREP &&
        !rbs_left_out(c, si) && rbs_node_of_program(c, s->def_node)) return 1;
  }
  return 0;
}
/* Does name hold a byte past ASCII (`café`)? The RBS lexer spells an
   identifier in ASCII letters only, so such a method name is written quoted,
   `def `café`:`, and such an ivar, which RBS cannot quote, is left out. */
static int rbs_name_non_ascii(const char *name) {
  for (const unsigned char *p = (const unsigned char *)name; p && *p; p++)
    if (*p >= 0x80) return 1;
  return 0;
}
/* Can RBS spell the method name bare: an operator, or ASCII letters, digits
   and underscores not led by a digit, with at most a closing `?`, `!` or
   `=`? A define_method can name a method anything (`foo-bar`, `a b`). */
static int rbs_name_bare(const char *name) {
  static const char *const ops[] = { "+", "-", "*", "/", "%", "**", "==", "!=", "===", "=~", "!~",
    "<", "<=", ">", ">=", "<=>", "<<", ">>", "&", "|", "^", "~", "!", "[]", "[]=", "+@", "-@", "`", NULL };
  for (int i = 0; ops[i]; i++) if (sp_streq(name, ops[i])) return 1;
  const char *p = name;
  if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || *p == '_')) return 0;
  while ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_') p++;
  if (*p == '?' || *p == '!' || *p == '=') p++;
  return !*p;
}
/* Append `def <name>` (`def self.<name>` for a singleton method), the name
   quoted when RBS cannot spell it bare. */
static void rbs_def_prefix(Buf *b, int cmeth, const char *name) {
  const char *q = rbs_name_bare(name) ? "" : "`";
  buf_printf(b, "def %s%s%s%s", cmeth ? "self." : "", q, name, q);
}
/* The members the --rbs files declare (the extractor's `decl` lines, which
   it writes under --emit-rbs), one `\nCLASS KIND NAME` line each: the
   emitted file leaves them out, since an RBS member declared in two files
   is a duplicate (DuplicatedMethodDefinitionError), so the generated file
   and the hand-written one can sit in one --rbs directory. The file being
   written is no declaration of the program's, nor is any other file an
   --emit-rbs run wrote (its first line the banner build_rbs_text writes):
   a run that reads the one an earlier run wrote keeps every member it
   had. NULL without --rbs. */
static char *g_rbs_seeded;
static char *rbs_seeded_read(void) {
  FILE *f = g_opt_rbs_seed && *g_opt_rbs_seed ? fopen(g_opt_rbs_seed, "rb") : NULL;
  if (!f) return NULL;
  char *out_real = realpath(g_opt_emit_rbs, NULL);
  Buf b; memset(&b, 0, sizeof b);
  buf_puts(&b, "\n");
  char line[2048], cls[600] = "";
  int skip = 0;
  while (fgets(line, sizeof line, f)) {
    line[strcspn(line, "\r\n")] = '\0';
    if (strncmp(line, "class ", 6) == 0) { snprintf(cls, sizeof cls, "%s", line + 6); continue; }
    if (strncmp(line, "decl ", 5) != 0) continue;
    if (strncmp(line + 5, "file ", 5) == 0) {
      char *r = out_real ? realpath(line + 10, NULL) : NULL;
      skip = r && strcmp(r, out_real) == 0;
      free(r);
      if (!skip) {
        static const char banner[] = "# Generated by spinel --emit-rbs\n";
        char head[sizeof banner] = "";
        FILE *df = fopen(line + 10, "rb");
        if (df) { size_t got = fread(head, 1, sizeof banner - 1, df); head[got] = '\0'; fclose(df); }
        skip = strcmp(head, banner) == 0;
      }
      continue;
    }
    if (!skip) buf_printf(&b, "%s %s\n", cls, line + 5);
  }
  fclose(f);
  free(out_real);
  return b.p;
}
/* Does a --rbs file declare member `name` of kind (meth, cmeth, ivar, civar)
   in the class at Ruby path cls? */
static int rbs_seeded(const char *cls, const char *kind, const char *name) {
  if (!g_rbs_seeded) return 0;
  Buf k; memset(&k, 0, sizeof k);
  buf_printf(&k, "\n%s %s %s\n", cls, kind, name);
  int hit = strstr(g_rbs_seeded, k.p) != NULL;
  free(k.p);
  return hit;
}
/* Is ty one of the ` | `-separated overloads in line? */
static int rbs_line_has_overload(const char *line, const char *ty) {
  size_t n = strlen(ty);
  for (const char *q = line; (q = strstr(q, ty)) != NULL; q++)
    if ((q == line || (q - line >= 3 && strncmp(q - 3, " | ", 3) == 0)) &&
        (!q[n] || strncmp(q + n, " | ", 3) == 0)) return 1;
  return 0;
}
/* The type of s as it runs. A module's instance method runs as the copies
   the classes it is mixed into hold (a Scope of each, sharing the def node),
   which a call on an includer reaches: its own body, typed alone, runs only
   as a module_function, so the module declares what holds for each copy,
   untyped where they type a slot apart. A module's own copy (a module
   including another) is typed alone too and is left out. */
static int rbs_runs_type_into(Compiler *c, Buf *b, Scope *s) {
  if (s->is_cmethod || s->class_id < 0 || s->def_node < 0 || !comp_class_is_module(c, &c->classes[s->class_id]))
    return rbs_method_type_into(c, b, s);
  Scope **runs = sp_xcalloc((size_t)c->nscopes + 1, sizeof *runs);
  int n = 0;
  if (s->is_module_function) runs[n++] = s;
  for (int sj = 1; sj < c->nscopes; sj++) {
    Scope *t = &c->scopes[sj];
    if (t == s || t->def_node != s->def_node || t->is_proc_form ||
        (!t->is_include_copy && !t->is_extend_copy && !t->is_prepend_copy && !t->origin_module_ci) ||
        (!t->is_cmethod && t->class_id >= 0 && comp_class_is_module(c, &c->classes[t->class_id]))) continue;
    runs[n++] = t;
  }
  int degraded = n ? rbs_method_type_join_into(c, b, runs[0], runs + 1, n - 1) : rbs_method_type_into(c, b, s);
  free(runs);
  return degraded;
}
/* Is t a version of s's method: the same class, side and name? A top-level
   def is Object's (obj_ci), as a reopened Object's or Kernel's def is. */
static int rbs_same_method(const Scope *s, const Scope *t, int obj_ci) {
  return (t->class_id < 0 ? obj_ci : t->class_id) == (s->class_id < 0 ? obj_ci : s->class_id) &&
         !!t->is_cmethod == !!s->is_cmethod && t->name && s->name && sp_streq(t->name, s->name) &&
         t->shadow != SHADOW_PREP;
}
/* A version entry (call_plan.c) is the method the compiler writes at the def
   over a method's versions, to call the one the run-time cells name: it
   takes what any version takes (`(*untyped, **untyped)` over a
   define_method's) and answers the join of their returns, so its type is no
   version's, and the method's line is its versions'. The first version of
   entry s's method, -1 for none (s no entry, or one over no version in its
   class: a prepend's guard (ENTRY_TABLE) and hidden copies are none). */
static int rbs_entry_version(Compiler *c, const Scope *s, int obj_ci) {
  if (s->entry != ENTRY_DISPATCH && s->entry != ENTRY_NAMED) return -1;
  for (int sj = 1; sj < c->nscopes; sj++) {
    const Scope *t = &c->scopes[sj];
    if (t->entry == ENTRY_NONE && rbs_same_method(s, t, obj_ci)) return sj;
  }
  return -1;
}
/* Mark done every version entry rbs_entry_version leaves to its versions. */
static void rbs_mark_entries(Compiler *c, char *done, int obj_ci) {
  for (int si = 1; si < c->nscopes; si++)
    if (rbs_entry_version(c, &c->scopes[si], obj_ci) >= 0) done[si] = 1;
}
/* Scope s's type and every other version's of the same method (a def the
   program runs again: rbs_same_method), joined as RBS overloads,
   `(Integer) -> Integer | (Symbol, Symbol) -> String`: a `def` per version
   declared the method twice, which --rbs refuses. done marks the versions
   written. Answers whether a slot widened. */
static int rbs_method_overloads_into(Compiler *c, Buf *b, Scope *s, char *done, int obj_ci) {
  size_t from = b->len;
  int degraded = rbs_runs_type_into(c, b, s);
  for (int sj = 1; done && sj < c->nscopes; sj++) {
    Scope *t = &c->scopes[sj];
    if (done[sj] || !rbs_same_method(s, t, obj_ci)) continue;
    Buf one; memset(&one, 0, sizeof one);
    int d = rbs_runs_type_into(c, &one, t);
    done[sj] = 1;
    /* a version of the same shape as one this line already has adds
       nothing; another method's line of that shape is no reason to drop it */
    if (one.p && !rbs_line_has_overload(b->p + from, one.p)) { buf_puts(b, " | "); buf_puts(b, one.p); degraded |= d; }
    free(one.p);
  }
  return degraded;
}
/* One `def` line for scope s and the other versions of its method. */
static void rbs_method_line(Compiler *c, Buf *b, const char *defprefix, Scope *s, char *done, int obj_ci) {
  buf_printf(b, "  %s: ", defprefix);
  if (rbs_method_overloads_into(c, b, s, done, obj_ci)) buf_puts(b, " # spinel: widened to untyped (slow path)");
  buf_puts(b, "\n");
}

/* Append every method scope of class `ci` (instance methods when cmeth==0,
   singleton methods when cmeth==1) as RBS lines. */
static void rbs_class_methods(Compiler *c, Buf *b, int ci, int cmeth, char *done, int obj_ci) {
  const char *crn = rbs_class_name(c, ci);
  for (int si = 1; si < c->nscopes; si++) {
    Scope *s = &c->scopes[si];
    if (s->class_id != ci || !!s->is_cmethod != !!cmeth || done[si]) continue;
    if (!s->name || !*s->name || s->shadow == SHADOW_PREP || rbs_left_out(c, si) ||
        !rbs_node_of_program(c, s->def_node) || rbs_seeded(crn ? crn : "", cmeth ? "cmeth" : "meth", s->name)) continue;
    done[si] = 1;
    Buf pre; memset(&pre, 0, sizeof pre);
    /* RBS spells private but not protected; initialize is private
       already, and its line stays `def initialize` */
    int vis = cmeth ? comp_cmethod_vis_declared(c, ci, s->name, NULL) : comp_method_vis(&c->classes[ci], s->name);
    if (vis == SP_VIS_PRIVATE && !scope_is_initialize(s)) buf_puts(&pre, "private ");
    rbs_def_prefix(&pre, cmeth, s->name);
    rbs_method_line(c, b, pre.p ? pre.p : "def ?", s, done, obj_ci);
    free(pre.p);
  }
}

/* The `def self.new` line of Struct.new or Data.define class `ci`: its
   members by position or by keyword (keyword_init: true only the keywords,
   false only the positions), each optional for a Struct and required for a
   Data. Without it the RBS class's `new` took no argument. None where the
   class defs its own initialize or new, whose line stands instead. */
static void rbs_struct_new(Compiler *c, Buf *b, int ci) {
  const ClassInfo *cls = &c->classes[ci];
  for (int si = 1; si < c->nscopes; si++) {
    const Scope *s = &c->scopes[si];
    if (s->class_id == ci && s->name && !scope_is_struct_synth(c, si) &&
        sp_streq(s->name, s->is_cmethod ? "new" : "initialize")) return;
  }
  const char *opt = cls->is_data ? "" : "?";
  int pos = cls->is_data || cls->kw_init != 1, kw = cls->is_data || cls->kw_init != -1;
  for (int k = 0; k < cls->nmembers && kw; k++) kw = !rbs_name_non_ascii(cls->ivars[k] + 1);
  buf_puts(b, "  def self.new: ");
  for (int form = 0; form < 2; form++) {
    if (!(form ? kw : pos)) continue;
    if (form && pos) buf_puts(b, " | ");
    buf_puts(b, "(");
    for (int k = 0; k < cls->nmembers; k++) {
      buf_printf(b, "%s%s%s%s", k ? ", " : "", opt, form ? cls->ivars[k] + 1 : "", form ? ": " : "");
      ty_to_rbs_into(c, cls->ivar_types[k], b);
    }
    buf_puts(b, ") -> instance");
    if (!cls->nmembers) break;
  }
  buf_puts(b, "\n");
}

/* Can RBS spell the ivar name: `@` and then ASCII letters, digits and
   underscores not led by a digit? A Struct member (`Struct.new(:ok?)`) or
   an instance_variable_set (`:"@1"`) can name one `@ok?` or `@1`, which RBS
   cannot write, bare or quoted. */
static int rbs_ivar_name_ok(const char *iv) {
  if (!iv || iv[0] != '@') return 0;
  const char *p = iv + 1;
  if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || *p == '_')) return 0;
  while ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_') p++;
  return !*p;
}
/* Is there a top-level def rbs_top_methods writes? */
static int rbs_has_top_method(Compiler *c) {
  for (int si = 1; si < c->nscopes; si++) {
    Scope *s = &c->scopes[si];
    if (s->class_id < 0 && !s->is_cmethod && s->name && *s->name && !rbs_left_out(c, si) && rbs_node_of_program(c, s->def_node) && !rbs_seeded("Object", "meth", s->name)) return 1;
  }
  return 0;
}
/* Append every top-level def as an RBS line of Object's. */
static void rbs_top_methods(Compiler *c, Buf *b, char *done, int obj_ci) {
  for (int si = 1; si < c->nscopes; si++) {
    Scope *s = &c->scopes[si];
    if (s->class_id < 0 && !s->is_cmethod && s->name && *s->name && !rbs_left_out(c, si) && rbs_node_of_program(c, s->def_node) && !done[si] && !rbs_seeded("Object", "meth", s->name)) {
      done[si] = 1;
      Buf pre; memset(&pre, 0, sizeof pre);
      rbs_def_prefix(&pre, 0, s->name);
      rbs_method_line(c, b, pre.p ? pre.p : "def ?", s, done, obj_ci);
      free(pre.p);
    }
  }
}

/* The program's Object class, which a top-level def is a method of; -1
   for none. */
static int rbs_object_ci(Compiler *c) {
  for (int ci = 0; ci < c->nclasses; ci++)
    if (c->classes[ci].name && sp_streq(c->classes[ci].name, "Object") && singleton_visible_ci(c, ci) == ci) return ci;
  return -1;
}

/* Build the inferred-signature dump as RBS, mirroring the legacy backend:
   top-level methods wrapped in `class Object`, then a `class` block per user
   class with its ivars and instance/singleton methods. A program that
   reopens Object (or Kernel, whose defs Object holds) gets one `class
   Object` block, with its top-level methods in it. The first line names
   the file as this dump, which spin reads to leave it out of a project's
   seeds (tools/spin.rb SPINEL_RBS_BANNER). main's own `def self.k` is no
   method of Object's, and RBS has no way to declare it: it is left out. */
char *build_rbs_text(Compiler *c) {
  Buf b; memset(&b, 0, sizeof b);
  buf_puts(&b, "# Generated by spinel --emit-rbs\n\n");
  char *done = sp_xcalloc((size_t)c->nscopes + 1, 1);
  g_rbs_seeded = rbs_seeded_read();
  rbs_mark_program_files(c);
  int obj_ci = rbs_object_ci(c);
  rbs_mark_entries(c, done, obj_ci);
  if (obj_ci < 0) {
    if (rbs_has_top_method(c)) {
      buf_puts(&b, "class Object\n");
      rbs_top_methods(c, &b, done, obj_ci);
      buf_puts(&b, "end\n\n");
    }
  }
  for (int ci = 0; ci < c->nclasses; ci++) {
    ClassInfo *cls = &c->classes[ci];
    if (!cls->name || !*cls->name) continue;
    /* main's ivars (`@count = 1` at the top level) live on the Toplevel
       pseudo-class, no class of the program's; RBS has no way to declare
       ivars of main alone, an instance of Object */
    if (ci == c->toplevel_class) continue;
    /* the class's Ruby path (class_ruby_name): the internal name spells
       its nesting with underscores, and a leaf two modules share
       (`A::Item`, `B::Item`) is keyed apart, which read back as A::::Item */
    /* a class the compiler makes for itself is no class of the program's: a
       singleton class (`def o.tag`), the root an `Object.new`'s singleton
       class stands on (object_standin) and the class a singleton def no
       binding traces is parked on (sg_parked), both answering as Object, an
       anonymous Struct, and the module a `class Class` reopening is
       registered as (Class__reopen). A `__` in the internal name is no sign
       of one: a leaf two modules share is keyed `A__Item`, and a program may
       name a class `Http__Client`. */
    if (cls->is_anon_struct || singleton_visible_ci(c, ci) != ci || ci == c->object_standin - 1 ||
        comp_basic_standin(c, ci) || ci == c->sg_parked - 1 || ci == comp_core_class(c, CORE_CLASS_REOPEN)) continue;
    const char *rn = rbs_class_name(c, ci);
    if (!rbs_class_path_ok(rn)) continue;
    /* a class Spinel's own Ruby defines is the program's where the program
       opens it, or reopens it with a method of its own; its ivars are
       Spinel's */
    int own = rbs_node_of_program(c, cls->def_node);
    if (!own && !rbs_class_has_method(c, ci) && !(ci == obj_ci && rbs_has_top_method(c))) continue;
    int is_mod = comp_class_is_module(c, cls);
    const char *tps = rbs_core_type_params(rn);
    buf_printf(&b, "%s %s%s", is_mod ? "module" : "class", rn, tps ? tps : "");
    if (!is_mod && cls->parent >= 0 && cls->parent < c->nclasses) {
      const char *pn = c->classes[cls->parent].name;
      const char *prn = rbs_class_name(c, cls->parent);
      if (pn && *pn && !sp_streq(pn, "Object") && rbs_class_path_ok(prn)) buf_printf(&b, " < %s", prn);
    }
    else if (!is_mod) {
      /* a core superclass has no class of the program's: without it the RBS
         class was no Exception, which `raise` and `rescue` ask, and had none
         of an Array's or a Struct's methods */
      const char *en = superclass_builtin_exc_name(c, c->nt, class_def_super(c->nt, cls->def_node));
      if (en) en = errno_canonical_name(en);
      else {
        int bid = class_builtin_superclass(c, ci);
        const BuiltinClass *r = NULL;
        for (int i = 0; bid != -116 && (r = builtin_class_at(i)); i++)
          if (r->id == bid) { en = r->name; break; }
      }
      if (en) buf_printf(&b, " < %s%s", en, rbs_core_super_args(en));
    }
    buf_puts(&b, "\n");
    /* the modules its bodies include, extend or prepend, by their Ruby
       path: a program module's (class_ruby_name) or a core one's as
       written (Enumerable takes its element) */
    int nmx = 0;
    const LrMixin *mx = elab_class_mixins(c, ci, &nmx);
    for (int i = 0; i < nmx; i++) {
      const char *kw = mx[i].kind == LR_INCLUDE ? "include" : mx[i].kind == LR_EXTEND ? "extend" :
                       mx[i].kind == LR_PREPEND ? "prepend" : NULL;
      int m = elab_mixin_module(c, &mx[i]);
      char path[256] = "";
      if (m >= 0) snprintf(path, sizeof path, "%s", rbs_class_name(c, m) ? rbs_class_name(c, m) : "");
      else if (mx[i].ref >= 0) const_path_written(c->nt, mx[i].ref, path, sizeof path);
      if (!kw || !rbs_class_path_ok(path)) continue;
      buf_printf(&b, "  %s %s%s\n", kw, path, sp_streq(path, "Enumerable") ? "[untyped]" : "");
    }
    /* an instance's ivar is `@x`, the class object's own (one the class
       body sets) `self.@x`, and a name the program uses on both sides is
       both */
    for (int k = 0; own && k < cls->nivars; k++) {
      const char *iv = cls->ivars[k];
      if (!rbs_ivar_name_ok(iv)) continue;
      for (int side = IVS_INST; side <= IVS_CLASS; side++) {
        if (!comp_ivar_on(cls, k, side) || rbs_seeded(rn, side == IVS_CLASS ? "civar" : "ivar", iv)) continue;
        buf_printf(&b, "  %s%s: ", side == IVS_CLASS ? "self." : "", iv);
        ty_to_rbs_elem_into(c, cls->ivar_types[k], repr_ivar_elem_nil_reach(c, ci, k), &b);
        buf_puts(&b, "\n");
      }
    }
    /* its attr_reader / attr_writer names, an attr_accessor where it has
       both, typed by the instance's ivar of the name; a name it also defs
       is that def's line */
    for (int k = 0; k < cls->nreaders + cls->nwriters; k++) {
      int w = k >= cls->nreaders;
      const char *an = w ? cls->writers[k - cls->nreaders] : cls->readers[k];
      int both = w ? comp_is_reader(cls, an) : comp_is_writer(cls, an);
      if (!an || !*an || (w && both) || rbs_name_non_ascii(an)) continue;
      char wn[256];
      snprintf(wn, sizeof wn, "%s=", an);
      int own = 0;
      for (int si = 1; si < c->nscopes && !own; si++) {
        const Scope *s = &c->scopes[si];
        own = s->class_id == ci && !s->is_cmethod && s->name && (sp_streq(s->name, an) || sp_streq(s->name, wn));
      }
      /* (a side a --rbs file declares is that file's) */
      int rd = (!w || both) && !rbs_seeded(rn, "meth", an), wr = (w || both) && !rbs_seeded(rn, "meth", wn);
      if (own || (!rd && !wr)) continue;
      buf_printf(&b, "  %s %s: ", rd && wr ? "attr_accessor" : wr ? "attr_writer" : "attr_reader", an);
      TyKind at = TY_UNKNOWN;
      int aen = 0;
      HolderRef field;
      if (holder_ivar_attr(c, ci, an, &field) && comp_ivar_on(cls, field.idx, IVS_INST)) {
        at = field.r.as_ty;
        aen = repr_ivar_elem_nil_reach(c, ci, field.idx);
      }
      ty_to_rbs_elem_into(c, at, aen, &b);
      buf_puts(&b, "\n");
    }
    /* its class variables */
    for (int k = 0; k < cls->ncvars; k++) {
      const char *cv = cls->cvars[k];
      if (!cv || !*cv || rbs_name_non_ascii(cv)) continue;
      buf_printf(&b, "  %s: ", cv);
      ty_to_rbs_into(c, cls->cvar_types[k], &b);
      buf_puts(&b, "\n");
    }
    /* the attrs its own `class << self` declares (sg_decl: `x`, `x=`), as
       `attr_accessor self.x:`, typed by the class-level ivar where that is
       their slot (sg_civ) and untyped where a slot of their own is */
    for (int k = 0; k < cls->nsg_decl; k++) {
      const char *dn = cls->sg_decl[k];
      size_t dl = dn ? strlen(dn) : 0;
      if (!dl || dl >= 255 || rbs_name_non_ascii(dn)) continue;
      int w = dn[dl - 1] == '=';
      char an[256], other[256];
      snprintf(an, sizeof an, "%.*s", (int)(dl - w), dn);
      snprintf(other, sizeof other, w ? "%s" : "%s=", an);
      int both = 0, own = 0;
      for (int j = 0; j < cls->nsg_decl && !both; j++) both = sp_streq(cls->sg_decl[j], other);
      if (w && both) continue;
      for (int si = 1; si < c->nscopes && !own; si++) {
        const Scope *s = &c->scopes[si];
        own = s->class_id == ci && s->is_cmethod && s->name && (sp_streq(s->name, an) || sp_streq(s->name, other) || sp_streq(s->name, dn));
      }
      /* (a side a --rbs file declares is that file's) */
      char wn[257];
      snprintf(wn, sizeof wn, "%s=", an);
      int rd = (!w || both) && !rbs_seeded(rn, "cmeth", an), wr = (w || both) && !rbs_seeded(rn, "cmeth", wn);
      if (own || (!rd && !wr)) continue;
      buf_printf(&b, "  %s self.%s: ", rd && wr ? "attr_accessor" : wr ? "attr_writer" : "attr_reader", an);
      TyKind at = TY_POLY;
      const char *ivn = NULL;
      ivn = ivar_name_of(an);
      HolderRef field;
      if (comp_is_sg_civ(cls, an) && holder_ivar_named(c, ci, ivn, IVS_CLASS, &field) &&
          field.r.as_ty != TY_UNKNOWN) at = field.r.as_ty;
      ty_to_rbs_into(c, at, &b);
      buf_puts(&b, "\n");
    }
    rbs_class_methods(c, &b, ci, 0, done, obj_ci);
    if (cls->is_struct && cls->parent < 0) rbs_struct_new(c, &b, ci);
    if (ci == obj_ci) rbs_top_methods(c, &b, done, obj_ci);
    rbs_class_methods(c, &b, ci, 1, done, obj_ci);
    /* its aliases (`alias label name`, `alias_method`): the last of a name
       stands, and a name the class also defs is that def's line */
    for (int k = 0; k < cls->naliases; k++) {
      const char *an = cls->alias_new[k], *ao = cls->alias_old[k];
      int sg = cls->alias_sg[k], later = 0;
      if (!an || !*an || !ao || !*ao || rbs_name_left_out(c, an) || rbs_name_left_out(c, ao)) continue;
      for (int j = k + 1; j < cls->naliases && !later; j++)
        later = !!cls->alias_sg[j] == !!sg && sp_streq(cls->alias_new[j], an);
      for (int si = 1; si < c->nscopes && !later; si++) {
        const Scope *s = &c->scopes[si];
        later = s->class_id == ci && !!s->is_cmethod == !!sg && s->name && sp_streq(s->name, an);
      }
      if (later) continue;
      const char *qn = rbs_name_non_ascii(an) ? "`" : "", *qo = rbs_name_non_ascii(ao) ? "`" : "";
      buf_printf(&b, "  alias %s%s%s%s %s%s%s%s\n", sg ? "self." : "", qn, an, qn, sg ? "self." : "", qo, ao, qo);
    }
    buf_puts(&b, "end\n\n");
  }
  free(done);
  free(g_rbs_prog_file);
  g_rbs_prog_file = NULL;
  free(g_rbs_seeded);
  g_rbs_seeded = NULL;
  return b.p ? b.p : sp_xstrdup("");
}

/* The legacy string tag for `t` (e.g. "int", "int_array", "obj_Foo"). Objects
   aren't in ty_name's switch, so spell them as obj_<ClassName> here. */
static void ty_tag_into(Compiler *c, TyKind t, Buf *b) {
  if (ty_is_object(t)) {
    int cid = ty_object_class(t);
    if (cid >= 0 && cid < c->nclasses && c->classes[cid].name)
      buf_printf(b, "obj_%s", c->classes[cid].name);
    else
      buf_puts(b, "object");
    return;
  }
  buf_puts(b, ty_name(t));
}

/* Resolve `fid` to a source path for the position-keyed exports. */
const char *emit_file_path(Compiler *c, int fid) {
  const char *path = nt_file_path(c->nt, fid);
  if (!path) path = c->nt->source_file;
  if (!path || !*path) path = "source.rb";
  return path;
}

/* The code of the compiler's own methods (rbs_internal_name) is not always in
   the C: a builtin a call answers natively (`a.inject(0.0) { }`) or a helper
   of a branch the arguments rule out has no function and no call site that
   splices it, and its slots widened where nothing runs them. Naming them
   pointed at code the program does not have. One with no function is in the
   C only where a call site splices it, which emission decides (g_spliced);
   before that, only a method that does not yield is known not to be. */
static int scope_splices_decide(Compiler *c, int si) {
  return rbs_internal_name(c, si) && !scope_is_emitted(c, si);
}
static int scope_code_left_out(Compiler *c, int si) {
  if (!scope_splices_decide(c, si) || (si < g_spliced_n && g_spliced[si])) return 0;
  return g_spliced_known || !c->scopes[si].yields;
}
/* Which scopes each_widened_slot walks: all of them, or for --warn-widen
   those it can name before emission (which a refusal can leave) and, once
   emission has run, those the splices decide */
enum { WS_ALL, WS_EARLY, WS_LATE };
static int g_ws_pass = WS_ALL;

/* 1 when node `id` belongs to a method the program did not write
   (Scope.unwritten): a node of its body or parameters, or its def. Such a
   method sits at the position of the def it stands for, so a record of it
   would say a second, different thing about the program's own text. */
static int node_in_unwritten_method(Compiler *c, int id) {
  int si = c->nscope && id < c->node_cap ? c->nscope[id] : -1;
  if (si >= 0 && si < c->nscopes && c->scopes[si].unwritten) return 1;
  if (nt_kind(c->nt, id) != NK_DefNode) return 0;
  for (int k = 1; k < c->nscopes; k++)
    if (c->scopes[k].def_node == id) return c->scopes[k].unwritten;
  return 0;
}

/* 1 when scope `s`'s signature widened to the boxed poly slow path. */
static int scope_sig_degraded(Compiler *c, Scope *s) {
  if (ret_slot_widened(s)) return 1;
  for (int i = 0; i < s->nparams; i++) {
    LocalVar *p = scope_local(s, s->pnames[i]);
    TyKind pt = (p && p->type != TY_UNKNOWN) ? p->type : TY_POLY;
    if (ty_degraded(pt)) return 1;
  }
  return 0;
}

/* One widened slot of a method whose signature degraded: the parameter (or
   the return, `param` NULL) and where its marker sits -- the parameter's own
   node, found by name under the def, or the def for a return. */
typedef struct {
  Scope *s;
  const char *param;   /* the parameter's name, NULL for the return */
  int fid, line, col, end_line, end_col;   /* end_line 0 when the parser stamped no end */
} WidenedSlot;

/* Is s a def the compiler made to call the versions of a method
   (disp_def_build): a version entry of any kind, a conditional def's
   dispatcher? */
static int scope_is_made_entry(Compiler *c, const Scope *s) {
  if (!s) return 0;
  if (s->entry == ENTRY_DISPATCH || s->entry == ENTRY_NAMED) return 1;
  return s->def_node >= 0 && nt_pass_flag(c->nt, s->def_node, NT_PF_DISP_MADE);
}
/* The method's name as the program wrote it: a conditional def's arm is
   `m#__condN` (desugar_conditional_defs), and reads as `m`. */
static const char *ws_method_name(const Scope *s, char *buf, size_t cap) {
  const char *nm = s->name ? s->name : "";
  const char *cut = strstr(nm, "#__cond");
  if (!cut) return nm;
  size_t len = (size_t)(cut - nm);
  if (len >= cap) len = cap - 1;
  memcpy(buf, nm, len); buf[len] = 0;
  return buf;
}
#define WHY_ENTRY_NOTE "by construction: a method with more than one definition takes its arguments through one entry def, untyped"

/* Walk every widened slot, in scope order then parameter order, calling
   `fn` on each. The two readers -- the --emit-types JSON and --warn-widen's
   stderr lines -- see the same slots at the same positions (#4522). */
/* The slots a reader has been given, by position: a module's instance method
   is a scope of its own and a copy in each class that includes it, all at the
   one def, and the program wrote one slot. */
typedef struct { int fid, line, col, slot; const char *name; } WsKey;
typedef struct { WsKey *k; int n, cap; } WsSeen;
static WsSeen g_ws_warned;
static int ws_seen_add(WsSeen *q, int fid, int line, int col, int slot, const char *name) {
  for (int i = 0; i < q->n; i++)
    if (q->k[i].fid == fid && q->k[i].line == line && q->k[i].col == col && q->k[i].slot == slot && sp_streq(q->k[i].name, name)) return 1;
  SP_VEC_ENSURE(q->k, q->cap, q->n + 1, 16);
  q->k[q->n++] = (WsKey){ fid, line, col, slot, name };
  return 0;
}
static void each_widened_slot(Compiler *c, void (*fn)(Compiler *, const WidenedSlot *, void *), void *ud, WsSeen *seen) {
  const NodeTable *nt = c->nt;
  for (int si = 1; si < c->nscopes; si++) {
    Scope *s = &c->scopes[si];
    if (!s->name || !*s->name || s->def_node < 0 || s->unwritten) continue;
    /* (an entry def is the compiler's, `*__condr, **__condk` its
       parameters: the slots of the versions it calls are the program's) */
    if (scope_is_made_entry(c, s)) continue;
    /* (a method no call reaches has no function in the C, and neither has
       one copied into its users: the copies' slots are the program's) */
    if (!scope_written(c, s) || comp_scope_copied_away(c, si)) continue;
    if (!scope_sig_degraded(c, s) || scope_code_left_out(c, si)) continue;
    if (g_ws_pass != WS_ALL && (g_ws_pass == WS_LATE) != scope_splices_decide(c, si)) continue;
    int dln = (int)nt_int(nt, s->def_node, "node_line", 0);
    if (dln <= 0) continue;
    int dcol = (int)nt_int(nt, s->def_node, "node_col", 0);
    int fid = (int)nt_int(nt, s->def_node, "node_file", 0);
    for (int i = 0; i <= s->nparams; i++) {
      WidenedSlot w; memset(&w, 0, sizeof w);
      w.s = s; w.fid = fid;
      int at = s->def_node;
      if (i < s->nparams) {
        LocalVar *p = scope_local(s, s->pnames[i]);
        TyKind pt = (p && p->type != TY_UNKNOWN) ? p->type : TY_POLY;
        if (!ty_degraded(pt) || !s->pnames[i]) continue;
        w.param = s->pnames[i];
        /* the parameter's own node: the one *ParameterNode of this scope
           that carries the name */
        for (int pid = 0; pid < nt->count && pid < c->node_cap; pid++) {
          if (c->nscope[pid] != si) continue;
          if (!nt_is_param_kind(nt_kind(nt, pid))) continue;
          const char *pn = nt_str(nt, pid, "name");
          if (pn && sp_streq(pn, w.param) && nt_int(nt, pid, "node_line", 0) > 0) { at = pid; break; }
        }
      }
      else if (!ret_slot_widened(s)) continue;
      w.line = (int)nt_int(nt, at, "node_line", 0); w.col = (int)nt_int(nt, at, "node_col", 0);
      if (w.line <= 0) { w.line = dln; w.col = dcol; }
      if (seen && ws_seen_add(seen, fid, w.line, w.col, i, s->name)) continue;
      w.end_line = (int)nt_int(nt, at, "node_end_line", 0);
      w.end_col = (int)nt_int(nt, at, "node_end_col", 0);
      fn(c, &w, ud);
    }
  }
}

/* ---- why a slot widened: the chain from the slot to the birth ---- */

/* The text of node `id` from its source file, one line, at most 48 chars. */
static const char *why_slice(Compiler *c, int id, char *out, size_t cap) {
  const NodeTable *nt = c->nt;
  if (cap == 0) return out;
  out[0] = '\0';
  int ln = (int)nt_int(nt, id, "node_line", 0), col = (int)nt_int(nt, id, "node_col", 0);
  int eln = (int)nt_int(nt, id, "node_end_line", 0), ecol = (int)nt_int(nt, id, "node_end_col", 0);
  if (cap < 4 || ln <= 0) return out;
  const char *path = emit_file_path(c, (int)nt_int(nt, id, "node_file", 0));
  if (!g_why_path || !sp_streq(g_why_path, path)) {
    FILE *f = fopen(path, "rb");
    if (!f) return out;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    char *t = malloc((size_t)n + 1);
    if (!t) { fclose(f); return out; }
    size_t got = fread(t, 1, (size_t)n, f); t[got] = '\0'; fclose(f);
    free(g_why_path); free(g_why_text);
    g_why_path = sp_xstrdup(path); g_why_text = t;
  }
  const char *p = g_why_text; int at = 1;
  while (at < ln && *p) { if (*p == '\n') at++; p++; }
  for (int i = 0; i < col && *p && *p != '\n'; i++) p++;
  const char *e = p;
  if (eln == ln && ecol > col) { for (int i = col; i < ecol && *e && *e != '\n'; i++) e++; }
  else if (eln > ln) { while (*e && *e != '\n') e++; }
  else { while (*e && *e != '\n') e++; }
  size_t len = (size_t)(e - p);
  int cut = 0;
  if (len > cap - 4) { len = cap - 4; cut = 1; }
  memcpy(out, p, len); out[len] = '\0';
  if (cut || eln > ln) memcpy(out + len, "…", sizeof("…"));
  return out;
}

static void why_rbs(Compiler *c, TyKind t, char *out, size_t cap) {
  Buf b; memset(&b, 0, sizeof b);
  ty_to_rbs_into(c, t, &b);
  snprintf(out, cap, "%s", b.p ? b.p : "?");
  free(b.p);
}

/* One hop of a why chain, rendered for stderr and for the JSON. */
typedef struct { Compiler *c; Buf *json; int n; } WhyOut;

static void why_hop(WhyOut *o, int id, const char *role, const char *extra) {
  Compiler *c = o->c; const NodeTable *nt = c->nt;
  int ln = (int)nt_int(nt, id, "node_line", 0), col = (int)nt_int(nt, id, "node_col", 0);
  int fid = (int)nt_int(nt, id, "node_file", 0);
  char text[64], rbs[128];
  why_slice(c, id, text, sizeof text);
  if (comp_node_in(c, id) && comp_ntype_settled(c, id) == TY_UNKNOWN) snprintf(rbs, sizeof rbs, "untyped (no type of its own)");
  else why_rbs(c, comp_ntype_settled(c, id), rbs, sizeof rbs);
  if (!o->json) {
    /* a synthesized node (an `__enum_to_a` body, a splice) has no source
       line to point at and nothing to quote */
    if (ln <= 0) fprintf(stderr, "spinel: note: %s a synthesized node (no source) is %s%s\n", role, rbs, extra ? extra : "");
    else fprintf(stderr, "spinel: %s:%d:%d: note: %s `%s` is %s%s\n", emit_file_path(c, fid), ln, col + 1, role, text, rbs, extra ? extra : "");
  }
  else {
    Buf *b = o->json;
    if (o->n > 0) buf_puts(b, ",");
    json_node_span_begin(b, c, "", id);
    json_str_field(b, "role", role);
    json_str_field(b, "rbs", rbs);
    if (extra) json_str_field(b, "note", extra);
    buf_puts(b, "}");
  }
  o->n++;
}

/* The return whose recorded value is node `id`, if a def's is: the chain
   reached a callee's return that met two kinds. */
static const SlotWhy *why_return_of(Compiler *c, int id) {
  for (int si = 1; si < c->nscopes; si++)
    if (c->scopes[si].ret_why.node == id && ty_degraded(c->scopes[si].ret)) return &c->scopes[si].ret_why;
  return NULL;
}

/* For an empty literal written to a local: the class of an object later
   pushed into that local in the same scope (`r = []; ... r << Foo.new`),
   -1 when none is. */
static int why_pushed_object(Compiler *c, int lit) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, lit) != NK_ArrayNode) return -1;
  const char *nm = NULL; Scope *ws = NULL; int wid = -1;
  NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, w) {
    if (nt_ref(nt, w, "value") != lit) continue;
    nm = nt_str(nt, w, "name"); ws = comp_scope_of(c, w); wid = w; break;
  }
  if (!nm || !ws) return -1;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    if (id < wid) continue;   /* a push before the write fills an earlier value of the name */
    const char *cn = nt_str(nt, id, "name");
    if (!cn || !(is_push_operator(cn))) continue;
    int recv = nt_ref(nt, id, "receiver");
    if (recv < 0 || nt_kind(nt, recv) != NK_LocalVariableReadNode) continue;
    const char *rn = nt_str(nt, recv, "name");
    if (!rn || !sp_streq(rn, nm) || comp_scope_of(c, recv) != ws) continue;
    int n; const int *a = nt_call_args(nt, id, &n);
    if (a && n >= 1 && ty_is_object(comp_ntype_settled(c, a[0]))) return ty_object_class(comp_ntype_settled(c, a[0]));
  }
  return -1;
}

/* The end of a chain at a slot whose widening value is not untyped in the
   end: two concrete kinds met, or a transient the fixpoint kept. */
static void why_slot_end(WhyOut *o, const SlotWhy *w, const char *role) {
  Compiler *c = o->c;
  TyKind now = comp_ntype_settled(c, w->node);
  char extra[224], b[64];
  int other_ok = w->other >= 0 && w->other < c->node_cap && w->other != w->node;
  /* two concrete kinds met: the slot held one (prev, from `other`) and this
     value brought another; or, for a return, the tail and a `return`. The
     kind that met is `other`'s when there is one -- `prev` is what the slot
     held, which a return's tail and `return` can both already have given it
     (a String tail, a `return nil`: "String, where the slot was String"). */
  int is_ret = sp_streq(role, "returned") || why_return_of(c, w->node) == w;
  int meet = !ty_degraded(w->then) && ((w->prev != TY_UNKNOWN && w->prev != now) || other_ok);
  if (meet) {
    if (other_ok) why_rbs(c, comp_ntype_settled(c, w->other), b, sizeof b); else why_rbs(c, w->prev, b, sizeof b);
    snprintf(extra, sizeof extra, ", where %s %s (two kinds meet: untyped)", is_ret ? "a `return` gives" : "the slot was", b);
  }
  else if (now == TY_UNKNOWN) {
    /* an empty literal's slot is untyped either because the round guessed
       before a write typed it (pessimistic: a fixpoint imprecision) or
       because what fills it later has no typed form anyway -- an Array of
       objects is Array[untyped] by representation, and the round is not
       to blame. Tell them apart by what is pushed. */
    int pcls = why_pushed_object(c, w->node);
    if (pcls >= 0) snprintf(extra, sizeof extra, " (no type of its own: an empty literal); the %s pushed into it makes an Array of objects, which has no typed form: Array[untyped] by representation", class_ruby_name(c, pcls));
    else snprintf(extra, sizeof extra, " (no type of its own: an empty literal, or nothing typed it); on round %d nothing else had typed the slot and it took untyped (pessimistic)", w->round);
  }
  else snprintf(extra, sizeof extra, "; on round %d of inference it was still untyped and the slot kept that (a transient)", w->round);
  why_hop(o, w->node, role, extra);
  if (meet && other_ok) why_hop(o, w->other, "and", NULL);
}

/* The slot a read names, if the read's type came from one with a why. */
static const LocalVar *why_read_slot(Compiler *c, int id) {
  if (nt_kind(c->nt, id) != NK_LocalVariableReadNode) return NULL;
  const char *nm = nt_str(c->nt, id, "name");
  Scope *s = comp_scope_of(c, id);
  LocalVar *lv = (nm && s) ? scope_local(s, nm) : NULL;
  return (lv && (lv->why.node >= 0 || lv->why.reason)) ? lv : NULL;
}

/* For a read of a block parameter: the call whose block declares it (the
   tightest block span containing the read), and that call's receiver. -1
   when none. Structural, at render time: the block-param inference has too
   many sites to record at each, and the relation is the block's. */
static int why_block_recv(Compiler *c, int read_id, const char *pname) {
  const NodeTable *nt = c->nt;
  int rl = (int)nt_int(nt, read_id, "node_line", 0), rc = (int)nt_int(nt, read_id, "node_col", 0);
  if (rl <= 0) return -1;
  int best = -1; long best_len = -1;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int blk = nt_ref(nt, id, "block");
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
    int bl = (int)nt_int(nt, blk, "node_line", 0), bc = (int)nt_int(nt, blk, "node_col", 0);
    int el = (int)nt_int(nt, blk, "node_end_line", 0), ec = (int)nt_int(nt, blk, "node_end_col", 0);
    if (bl <= 0 || el <= 0) continue;
    if (rl < bl || (rl == bl && rc < bc) || rl > el || (rl == el && rc >= ec)) continue;
    /* declares the name? */
    int params = nt_ref(nt, blk, "parameters");
    int pn = params >= 0 ? nt_ref(nt, params, "parameters") : -1;
    int found = 0;
    if (pn >= 0) {
      int n = 0; const int *req = nt_arr(nt, pn, "requireds", &n);
      for (int i = 0; i < n && !found; i++) { const char *nm = nt_str(nt, req[i], "name"); if (nm && sp_streq(nm, pname)) found = 1; }
    }
    if (!found) continue;
    long len = (long)(el - bl) * 100000 + (ec - bc);
    if (best < 0 || len < best_len) { best = id; best_len = len; }
  }
  return best >= 0 ? nt_ref(nt, best, "receiver") : -1;
}

/* For a send on a poly receiver whose builtin answer is concrete: the scope
   of a user instance method of the name whose return degraded and has a why,
   -1 when none (the receiver hop stands: the builtin answer is untyped too,
   or no candidate's return is). */
static int why_poly_candidate(Compiler *c, int id) {
  const char *name = nt_str(c->nt, id, "name");
  if (!name) return -1;
  int any = -1;
  for (int si = 1; si < c->nscopes; si++) {
    Scope *m = &c->scopes[si];
    if (!m->name || m->def_node < 0 || m->is_cmethod || m->class_id < 0 || !sp_streq(m->name, name)) continue;
    if (!ty_degraded(m->ret) || m->ret_why.node < 0 || m->ret_why.node >= c->node_cap || m->ret_why.node == id) continue;
    any = si; break;
  }
  if (any < 0) return -1;
  return ty_degraded(an_read_builtin_arm(c, id, 0)) ? -1 : any;
}

/* Follow a slot's why to the expression the poly was born at. `first` is
   what the slot's node is to the slot: passed, written, returned. */
/* A note with no position of its own: a rule's words about the slot. */
static void why_plain(WhyOut *o, const char *text) {
  if (!o->json) { fprintf(stderr, "spinel: note: %s\n", text); return; }
  Buf *b = o->json;
  if (o->n > 0) buf_puts(b, ",");
  buf_puts(b, "{\"role\":\"rule\",\"note\":\""); json_escape_into(b, text); buf_puts(b, "\"}");
  o->n++;
}

static void why_chain(WhyOut *o, const SlotWhy *w, const char *first) {
  Compiler *c = o->c;
  const NodeTable *nt = c->nt;
  if (w->reason) {
    /* a rule degraded the slot: its words, at its subject when it has one.
       A subject that is itself untyped (a default that is an untyped
       expression) leads on as any value would. */
    int subj = (w->node >= 0 && w->node < c->node_cap) ? w->node : -1;
    if (subj < 0) { why_plain(o, w->reason); return; }
    char extra[256]; snprintf(extra, sizeof extra, " -- %s", w->reason);
    if (!ty_degraded(comp_ntype_settled(c, subj)) || c->norigin[subj] == subj || c->norigin[subj] < 0) { why_hop(o, subj, "by", extra); return; }
    why_hop(o, subj, "by", extra);
    SlotWhy on = *w; on.reason = NULL;
    why_chain(o, &on, "from");
    return;
  }
  if (w->node < 0 || w->node >= c->node_cap) {
    why_plain(o, "untraced: no record of what widened it");
    return;
  }
  if (!ty_degraded(comp_ntype_settled(c, w->node))) { why_slot_end(o, w, first); return; }
  int id = w->node, depth = 0;
  const char *role = first;
  int seen[16]; int ns = 0;
  int last_ln = -1, last_col = -1;
  for (;;) {
    int next = c->norigin[id];
    int born = (next == id), lost = (next < 0 || next >= c->node_cap);
    int cyc = 0; for (int i = 0; i < ns; i++) if (seen[i] == next) cyc = 1;
    if (ns < 16) seen[ns++] = id;
    int ln = (int)nt_int(nt, id, "node_line", 0), col = (int)nt_int(nt, id, "node_col", 0);
    /* not a hop of its own: a synthesized node, a wrapper (a body, an arm,
       parentheses), or a node whose origin starts at the same place */
    NodeKind k = nt_kind(nt, id);
    int wrapper = k == NK_StatementsNode || k == NK_ElseNode || k == NK_ParenthesesNode || k == NK_BeginNode;
    /* a head wrapper whose tail starts where it does is not a hop either:
       the tail is the hop, and carries what there is to say about it */
    int same_next = !born && !lost && ln == (int)nt_int(nt, next, "node_line", 0) && col == (int)nt_int(nt, next, "node_col", 0);
    int silent = ln <= 0 || (ln == last_ln && col == last_col) || (wrapper && !born && !lost && (depth > 0 || same_next));
    /* a read whose slot's widening value is concrete in the end: the
       slot's own story ends the chain */
    const LocalVar *rl = why_read_slot(c, id);
    const SlotWhy *rs = rl ? &rl->why : NULL;
    if (rs && rs->reason) {
      /* a slot a rule degraded: the rule's words end the chain (an entry
         def's own splat is the compiler's: the entry is what to say) */
      if (!silent) why_hop(o, id, role, NULL);
      if (scope_is_made_entry(c, comp_scope_of(c, id))) why_plain(o, WHY_ENTRY_NOTE);
      else why_chain(o, rs, "by");
      return;
    }
    if (rs && !ty_degraded(comp_ntype_settled(c, rs->node))) {
      if (!silent) why_hop(o, id, role, NULL);
      why_slot_end(o, rs, rl->is_param ? "passed" : "written");
      return;
    }
    if (born && rs == NULL && nt_kind(nt, id) == NK_LocalVariableReadNode) {
      /* a block parameter: it takes the receiver's elements */
      const char *nm = nt_str(nt, id, "name");
      Scope *sc = comp_scope_of(c, id);
      LocalVar *lv = (nm && sc) ? scope_local(sc, nm) : NULL;
      int recv = (lv && lv->is_block_param) ? why_block_recv(c, id, nm) : -1;
      if (ty_degraded(comp_ntype_settled(c, recv)) && recv != id) {
        if (!silent) why_hop(o, id, role, " (a parameter of the block on:)");
        role = "from"; id = recv; last_ln = -1;
        continue;
      }
      why_hop(o, id, role, " -- untraced from here (how the local was typed is not recorded)");
      return;
    }
    if (born && k == NK_InstanceVariableReadNode) { why_hop(o, id, role, " -- untraced from here: no write of it in this class is untyped (its kind is the writes' meeting, or a rule's)"); return; }
    if (born) { why_hop(o, id, role, " -- born here: no untyped input"); return; }
    if (k == NK_CallNode && !lost && next == nt_ref(nt, id, "receiver")) {
      /* a send on a poly receiver: its result is the meeting of every user
         def of the name with the builtin answer. When the builtin answer is
         concrete (`to_s` is a String on anything), the receiver being
         untyped is not why the result is -- a user candidate whose return
         degraded is, and one such makes every `.to_s` on a poly receiver
         untyped, program-wide. Follow that candidate's return. */
      int cand = why_poly_candidate(c, id);
      if (cand >= 0) {
        char cx[160];
        snprintf(cx, sizeof cx, " (a candidate of the send, `%s#%s`, returns untyped)", class_ruby_name(c, c->scopes[cand].class_id), c->scopes[cand].name);
        /* printed even where a wrapper already named this position: the
           candidate is the news */
        why_hop(o, id, role, cx);
        const SlotWhy *rw = &c->scopes[cand].ret_why;
        if (!ty_degraded(comp_ntype_settled(c, rw->node))) { why_slot_end(o, rw, "returned"); return; }
        role = "returned"; id = rw->node; last_ln = -1; depth++;
        continue;
      }
    }
    if (lost && !ty_degraded(comp_ntype_settled(c, id))) {
      /* a concrete value the chain arrived at: a callee's return that met
         two kinds, else a value the fixpoint saw untyped for a while */
      const SlotWhy *rw = why_return_of(c, id);
      if (rw) { why_slot_end(o, rw, role); return; }
    }
    if (lost || cyc || depth > 40) { why_hop(o, id, role, " -- untraced from here"); return; }
    if (!silent) { why_hop(o, id, role, NULL); last_ln = ln; last_col = col; role = "from"; }
    depth++;
    id = next;
  }
}

/* Why slot `w` widened, for both readers. A slot whose signature (--rbs or
   inline) asks for a boxed value (`untyped`, `bool?`, a union) did not widen:
   the program declared it. */
#define WHY_DECLARED_NOTE "declared: the type in the signature is boxed"
static void why_widened_slot(WhyOut *o, const WidenedSlot *w) {
  if (!w->param) {
    if (w->s->ret_rbs_seeded && w->s->ret_rbs_parsed_type == TY_POLY &&
        w->s->ret_rbs_type == TY_POLY && !w->s->ret_why.reason && w->s->ret_why.node < 0)
      why_plain(o, WHY_DECLARED_NOTE);
    else why_chain(o, &w->s->ret_why, "returned");
    return;
  }
  LocalVar *p = scope_local(w->s, w->param);
  int kwrest = w->s->kwrest_idx >= 0 && w->s->pnames[w->s->kwrest_idx] && sp_streq(w->s->pnames[w->s->kwrest_idx], w->param);
  if (kwrest) why_plain(o, "by construction: a splat parameter holds the extra keywords of every call, untyped");
  else if (p && p->type == TY_UNKNOWN) why_plain(o, "never bound: no call site gives it a type");
  /* (rbs_parsed_type: the declaration as written. A container a subclass
     value can reach is taken boxed too, and that is not the program's word.) */
  else if (p && p->rbs_seeded && p->rbs_decl_type == TY_POLY && p->rbs_parsed_type == TY_POLY) why_plain(o, WHY_DECLARED_NOTE);
  else if (p) why_chain(o, &p->why, "passed");
}

/* --warn-widen: the widened slots on stderr as `spinel: file:line:col:
   warning: ...` (the other warnings' form, with the column added, 1-based as
   a compiler's warning is read by an editor), one per slot, at the slot. A
   plain compile said nothing about a signature that degraded to untyped; the
   fact lived only in --emit-types and as a comment in --emit-rbs. */
static void warn_widened_slot(Compiler *c, const WidenedSlot *w, void *ud) {
  (void)ud;
  WhyOut o = { c, NULL, 0 };
  char mn[256];
  const char *mname = ws_method_name(w->s, mn, sizeof mn);
  if (w->param) {
    fprintf(stderr, "spinel: %s:%d:%d: warning: parameter `%s` of `%s` widened to untyped (boxed poly slow path)\n",
            emit_file_path(c, w->fid), w->line, w->col + 1, w->param, mname);
  }
  else {
    fprintf(stderr, "spinel: %s:%d:%d: warning: the return of `%s` widened to untyped (boxed poly slow path)\n",
            emit_file_path(c, w->fid), w->line, w->col + 1, mname);
  }
  why_widened_slot(&o, w);
}

/* ---- --warn-boxed-builtin: a builtin method called on a boxed receiver ----

   A receiver held boxed (an sp_RbVal: two or more kinds can reach it, or a
   kind and nil) does not reach the typed emitter of the builtin it names:
   the call goes through the run-time dispatch over the boxed value (the
   poly arms, the BOP_BOXED_FALLBACK helpers, a re-entered builtin arm), a
   second implementation written apart from the typed one. emit_call notes
   each such call (bb_note_call) as emission meets it; after emission, one
   warning per call site, in source order, at the call: the receiver's
   kinds as far as the analysis traced them, and the why chain of the
   receiver (--warn-widen's) to where it became untyped. */
static const NodeTable *g_bb_cmp_nt;
static int *g_bb_ids;
static int g_bb_n, g_bb_cap;
static unsigned char *g_bb_seen;
static int g_bb_seen_cap;

void bb_note_call(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0 || id >= nt->count) return;
  if (id < g_bb_seen_cap && g_bb_seen[id]) return;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return;
  const char *name = nt_str(nt, id, "name");
  /* a builtin's name, not one every object answers alike (class, nil?,
     is_a?, to_s, ...): those have one boxed answer, the object face's. The
     equalities stay: each class answers its own (Array#==, Range#===). */
  if (!name || !core_method_name(name)) return;
  if (object_public_method_name(name) && !sp_streq(name, "==") && !sp_streq(name, "!=") &&
      !sp_streq(name, "===") && !sp_streq(name, "eql?")) return;
  if (repr_of(c, recv).kind != RK_BOXED) return;
  if ((int)nt_int(nt, id, "node_line", 0) <= 0 || node_in_unwritten_method(c, id)) return;
  /* the program's own files (and its -I roots'), not the compiler's lib/,
     builtins/ or a pre-installed package: what a program's author can
     change */
  { int tier = nt_file_tier(nt, (int)nt_int(nt, id, "node_file", 0));
    if (tier == SP_LIB_LIB || tier == SP_LIB_BUILTIN || tier == SP_LIB_PACKAGE) return; }
  if (id >= g_bb_seen_cap) {
    int ncap = nt->count > id + 1 ? nt->count : id + 1;
    g_bb_seen = sp_xrealloc(g_bb_seen, (size_t)ncap);
    memset(g_bb_seen + g_bb_seen_cap, 0, (size_t)(ncap - g_bb_seen_cap));
    g_bb_seen_cap = ncap;
  }
  g_bb_seen[id] = 1;
  SP_VEC_ENSURE(g_bb_ids, g_bb_cap, g_bb_n + 1, 16);
  g_bb_ids[g_bb_n++] = id;
}

static int bb_add_kind(TyKind *k, int n, int cap, TyKind t) {
  /* (a container of untyped, Array[untyped], is a kind; untyped itself is none) */
  if (t == TY_UNKNOWN || t == TY_VOID || t == TY_POLY || n >= cap) return n;
  for (int i = 0; i < n; i++) if (k[i] == t) return n;
  k[n++] = t;
  return n;
}
/* The kinds the boxed receiver `recv` was traced to hold: the chain of
   origins (Compiler.norigin, the slots' SlotWhy) followed to where two
   concrete kinds met, or to the expression it was born at. Answers how
   many; *born is that node, -1 when the chain is lost. */
static int bb_kinds(Compiler *c, int recv, TyKind *k, int cap, int *born) {
  int n = 0, id = recv;
  *born = -1;
  const NodeTable *nt = c->nt;
  for (int depth = 0; depth < 40 && id >= 0 && id < c->node_cap; depth++) {
    /* an element read out of an Array literal (`[h, :emi][0]`), or the
       literal itself: its elements' kinds, which the origin (the first
       untyped element) does not list */
    int lit = nt_kind(nt, id) == NK_ArrayNode ? id : -1;
    if (lit < 0 && nt_kind(nt, id) == NK_CallNode) {
      int r = nt_ref(nt, id, "receiver");
      if (r >= 0 && nt_kind(nt, r) == NK_ArrayNode) lit = r;
    }
    /* `a || b`, `a && b`: both sides */
    if (nt_kind(nt, id) == NK_OrNode || nt_kind(nt, id) == NK_AndNode) {
      TyKind l = comp_ntype_settled(c, nt_ref(nt, id, "left")), r = comp_ntype_settled(c, nt_ref(nt, id, "right"));
      if (l != TY_POLY && r != TY_POLY) {
        n = bb_add_kind(k, n, cap, l); n = bb_add_kind(k, n, cap, r);
        if (n > 0) { *born = id; return n; }
      }
    }
    if (lit >= 0) {
      int ne = 0; const int *el = nt_arr(nt, lit, "elements", &ne);
      for (int i = 0; i < ne; i++) n = bb_add_kind(k, n, cap, comp_ntype_settled(c, el[i]));
      if (n > 0) { *born = lit; return n; }
    }
    const LocalVar *rl = why_read_slot(c, id);
    if (rl) {
      const SlotWhy *w = &rl->why;
      int wn = w->node >= 0 && w->node < c->node_cap ? w->node : -1;
      if (w->reason) { if (wn < 0 || wn == id) break; id = wn; continue; }
      if (wn >= 0 && !ty_degraded(comp_ntype_settled(c, wn))) {
        n = bb_add_kind(k, n, cap, comp_ntype_settled(c, wn));
        if (w->other >= 0 && w->other < c->node_cap && w->other != wn) n = bb_add_kind(k, n, cap, comp_ntype_settled(c, w->other));
        else n = bb_add_kind(k, n, cap, w->prev);
        *born = wn;
        return n;
      }
    }
    int next = c->norigin[id];
    /* Kernel#Array(x) and its kin answer x itself, boxed, for an untyped
       x: the kinds are x's */
    if (next == id && nt_kind(nt, id) == NK_CallNode && nt_ref(nt, id, "receiver") < 0) {
      const char *cn = nt_str(nt, id, "name");
      int na = 0; const int *av = nt_call_args(nt, id, &na);
      if (cn && na == 1 && (sp_streq(cn, "Array") || sp_streq(cn, "Hash") || sp_streq(cn, "String")) &&
          ty_degraded(comp_ntype_settled(c, av[0]))) { id = av[0]; continue; }
    }
    if (next == id || next < 0 || next >= c->node_cap) {
      TyKind t = comp_ntype_settled(c, id);
      n = bb_add_kind(k, n, cap, t);
      const SlotWhy *rw = why_return_of(c, id);
      if (rw) {
        n = bb_add_kind(k, n, cap, rw->then);
        if (rw->other >= 0 && rw->other < c->node_cap) n = bb_add_kind(k, n, cap, comp_ntype_settled(c, rw->other));
        else n = bb_add_kind(k, n, cap, rw->prev);
      }
      *born = id;
      return n;
    }
    id = next;
  }
  return n;
}
/* "Array[Integer] | nil" -- the traced kinds, or "untyped" */
static void bb_kinds_text(Compiler *c, int recv, Buf *out) {
  TyKind k[8]; int born;
  int n = bb_kinds(c, recv, k, 8, &born);
  if (n == 0) { buf_puts(out, "untyped"); return; }
  for (int i = 0; i < n; i++) {
    char r[128]; why_rbs(c, k[i], r, sizeof r);
    buf_printf(out, "%s%s", i ? " | " : "", r);
  }
  /* one kind and nothing else: the other is nil, or one the chain lost */
  if (n == 1) buf_puts(out, " | ?");
}
static int bb_cmp(const void *a, const void *b) {
  const NodeTable *nt = g_bb_cmp_nt;
  int x = *(const int *)a, y = *(const int *)b;
  long fx = nt_int(nt, x, "node_file", 0), fy = nt_int(nt, y, "node_file", 0);
  if (fx != fy) return fx < fy ? -1 : 1;
  long lx = nt_int(nt, x, "node_line", 0), ly = nt_int(nt, y, "node_line", 0);
  if (lx != ly) return lx < ly ? -1 : 1;
  long cx = nt_int(nt, x, "node_col", 0), cy = nt_int(nt, y, "node_col", 0);
  if (cx != cy) return cx < cy ? -1 : 1;
  return x < y ? -1 : x > y;
}
static void bb_sort(Compiler *c) {
  g_bb_cmp_nt = c->nt;
  qsort(g_bb_ids, (size_t)g_bb_n, sizeof *g_bb_ids, bb_cmp);
}
/* The receiver's why: the chain --warn-widen prints for a slot, from the
   receiver's own node */
static void bb_why(WhyOut *o, int recv) {
  SlotWhy w; memset(&w, 0, sizeof w);
  w.node = recv; w.other = -1; w.prev = TY_UNKNOWN; w.then = TY_UNKNOWN;
  why_chain(o, &w, "receiver");
}
static void warn_boxed_builtins(Compiler *c) {
  const NodeTable *nt = c->nt;
  bb_sort(c);
  for (int i = 0; i < g_bb_n; i++) {
    int id = g_bb_ids[i], recv = nt_ref(nt, id, "receiver");
    Buf kt; memset(&kt, 0, sizeof kt);
    bb_kinds_text(c, recv, &kt);
    fprintf(stderr, "spinel: %s:%d:%d: warning: builtin `%s` called on a boxed receiver (%s): the run-time dispatch answers it, not the typed emitter\n",
            emit_file_path(c, (int)nt_int(nt, id, "node_file", 0)), (int)nt_int(nt, id, "node_line", 0),
            (int)nt_int(nt, id, "node_col", 0) + 1, nt_str(nt, id, "name"), kt.p ? kt.p : "untyped");
    free(kt.p);
    WhyOut o = { c, NULL, 0 };
    bb_why(&o, recv);
  }
}
/* The warnings emission settles: --warn-widen's slots of the compiler's own
   methods whose splices it decided (WS_LATE), and --warn-boxed-builtin's
   calls, which it noted */
void warn_after_emission(Compiler *c) {
  if (g_opt_warn_widen) {
    g_ws_pass = WS_LATE;
    each_widened_slot(c, warn_widened_slot, NULL, &g_ws_warned);
    g_ws_pass = WS_ALL;
  }
  if (g_opt_warn_boxed_builtin) warn_boxed_builtins(c);
}
/* --warn-conditional-def's definitions as --emit-types diagnostics. Answers the running count. */
static int json_conditional_defs(Compiler *c, Buf *b, int dn) {
  static const char *const hows[] = { "condition", "iterator", "kept_block", "later" };
  for (int i = 0; i < g_ncond_defs; i++) {
    const CdWarn *d = &g_cond_defs[i];
    if (dn > 0) buf_puts(b, ",\n");
    json_span_begin(b, c, "    ", d->file, d->line, d->col, d->end_line, d->end_col);
    buf_printf(b, ",\"severity\":\"warning\",\"kind\":\"conditional_def\",\"when\":\"%s\"", hows[d->how]);
    json_str_field(b, "definition", d->what);
    buf_puts(b, ",\"message\":\"Spinel: `");
    json_escape_into(b, d->what);
    buf_printf(b, "` %s\",\"why\":[", cond_def_when(d->how));
    if (d->why) {
      json_span_begin(b, c, "", d->why_file, d->why_line, d->why_col, 0, 0);
      json_str_field(b, "role", d->why);
      buf_puts(b, "}");
    }
    buf_puts(b, "]}");
    dn++;
  }
  return dn;
}
/* The --emit-types records of the same calls, into the diagnostics. Answers
   the running count. */
static int json_boxed_builtins(Compiler *c, Buf *b, int dn) {
  const NodeTable *nt = c->nt;
  bb_sort(c);
  for (int i = 0; i < g_bb_n; i++) {
    int id = g_bb_ids[i], recv = nt_ref(nt, id, "receiver");
    const char *name = nt_str(nt, id, "name");
    if (dn > 0) buf_puts(b, ",\n");
    json_node_span_begin(b, c, "    ", id);
    buf_puts(b, ",\"severity\":\"warning\",\"kind\":\"boxed_builtin\"");
    json_str_field(b, "method", name);
    buf_puts(b, ",\"receiver_kinds\":[");
    { TyKind k[8]; int born;
      int n = bb_kinds(c, recv, k, 8, &born);
      for (int j = 0; j < n; j++) {
        char r[128]; why_rbs(c, k[j], r, sizeof r);
        if (j) buf_puts(b, ",");
        buf_puts(b, "\""); json_escape_into(b, r); buf_puts(b, "\"");
      } }
    buf_puts(b, "],\"message\":\"");
    Buf msg; memset(&msg, 0, sizeof msg);
    buf_printf(&msg, "Spinel: builtin `%s` called on a boxed receiver: the run-time dispatch answers it, not the typed emitter", name);
    json_escape_into(b, msg.p ? msg.p : "");
    free(msg.p);
    buf_puts(b, "\",\"why\":[");
    { WhyOut o = { c, b, 0 }; bb_why(&o, recv); }
    buf_puts(b, "]}");
    dn++;
  }
  return dn;
}

/* The --emit-types record of one widened slot. */
typedef struct { Buf *b; int n; } WidenJson;
static void json_widened_slot(Compiler *c, const WidenedSlot *w, void *ud) {
  WidenJson *j = (WidenJson *)ud;
  Buf *b = j->b;
  if (j->n > 0) buf_puts(b, ",\n");
  json_span_begin(b, c, "    ", w->fid, w->line, w->col, w->end_line, w->end_col);
  char mn[256];
  const char *mname = ws_method_name(w->s, mn, sizeof mn);
  buf_puts(b, ",\"severity\":\"warning\"");
  json_str_field(b, "method", mname);
  if (w->param) { buf_puts(b, ",\"slot\":\"param\""); json_str_field(b, "param", w->param); }
  else buf_puts(b, ",\"slot\":\"return\"");
  buf_puts(b, ",\"message\":\"");
  Buf msg; memset(&msg, 0, sizeof msg);
  if (w->param) buf_printf(&msg, "Spinel: parameter `%s` of `%s` widened to untyped (boxed poly slow path)", w->param, mname);
  else buf_printf(&msg, "Spinel: the return of `%s` widened to untyped (boxed poly slow path)", mname);
  json_escape_into(b, msg.p ? msg.p : "");
  free(msg.p);
  buf_puts(b, "\",\"why\":[");
  { WhyOut o = { c, b, 0 };
    why_widened_slot(&o, w); }
  buf_puts(b, "]}");
  j->n++;
}

/* Whether a value of kind t can be nil, for the JSON's "nullable": the
   analysis already knows, and a consumer that unboxes on the strength of
   the type (a C emitter of its own, a reader of `Integer` as "never nil")
   needs the answer beside the type, because the type alone does not carry
   it: an `Integer?` and an `Integer` are both TY_INT. Two facts answer it.
   A scalar's is the nullable marking (LocalVar.nullable_int, #3505; for a
   node, nullable_int_value); a pointer's is the nil fact (#7444). Both are
   may-be-nil over-approximations: a `false` is a proof, a `true` is not.
   `slot` is the parameter's slot for a parameter record, else NULL and the
   node answers. 0: the kind has no nil form of its own (a Bool, a Symbol,
   nil, a class, untyped), and the record says nothing. */
static int types_json_nullable(Compiler *c, int id, TyKind t, const LocalVar *slot, int *nullable) {
  if (ty_is_int_or_float(t)) {
    *nullable = slot ? slot->nullable_int != 0 : nullable_int_value(c, id);
    return 1;
  }
  if (t != TY_SYMBOL && nil_fact_tracked(t)) {
    /* nil_fact_node answers 1 for may-be-nil, 0 for not nil or for a read a
       guard narrowed: the same answer codegen's own nil guards take */
    *nullable = slot ? repr_of_slot(c, slot).may_nil : nil_fact_node(c, id);
    return 1;
  }
  return 0;
}

/* The same for a method's value: its scope's inferred or seeded nullable
   marking for a scalar, its nil fact for a pointer. */
static int types_json_return_nullable(Compiler *c, const Scope *s, int *nullable) {
  TyKind t = s->ret;
  (void)c;
  if (ty_is_int_or_float(t)) { *nullable = s->ret_nullable_int != 0 || s->ret_rbs_nilable != 0; return 1; }
  if (t != TY_SYMBOL && nil_fact_tracked(t)) { *nullable = s->ret_obj_may_nil != 0; return 1; }
  return 0;
}

/* Build the position-keyed type + diagnostics JSON for the ruby-lsp addon:
   every node with a concrete inferred type keyed by {file,line,col}, plus one
   warning per method whose signature degraded to untyped. Positions come from
   the parser's node_line/node_col/node_file (the --debug machinery), so
   the driver enables it. */
/* Whether --emit-types writes a record for node id, and the type it writes
   in *t (and the parameter's slot in *param_slot for a parameter). */
static int types_json_kept(Compiler *c, int id, TyKind *t, const LocalVar **param_slot) {
  const NodeTable *nt = c->nt;
  *t = comp_ntype_settled(c, id);
  *param_slot = NULL;
  /* A parameter is not an expression the typer stamps, so it had no record
     and a consumer found no declaration to go to, and hover on it answered
     the def's signature. Its type is the slot's, the one the signature
     prints for it: untyped for a widened slot, so the parameter's own
     record says what the warning on it says (#4557). */
  { const char *pn = nt_is_param_kind(nt_kind(nt, id)) ? nt_str(nt, id, "name") : NULL;
    if (pn && *pn && c->nscope && c->nscope[id] >= 0 && c->nscope[id] < c->nscopes) {
      LocalVar *pl = scope_local(&c->scopes[c->nscope[id]], pn);
      *t = (pl && pl->type != TY_UNKNOWN) ? pl->type : TY_POLY;
      *param_slot = pl;
    }
    else if (ty_is_unknown_or_void(*t)) {
      /* `A = v` whose value form codegen leaves out (comp_const_write_valued:
         a `K.new` the write guards) or a class builder's write: the record
         declares the constant, so its type is the constant's */
      if (nt_kind(nt, id) == NK_ConstantWriteNode) {
        HolderRef ch;
        *t = comp_class_of_def(c, id) >= 0 ? TY_CLASS
             : holder_const(c, id, const_key_at(c, id), &ch) ? ch.r.as_ty : TY_UNKNOWN;
      }
      if (ty_is_unknown_or_void(*t)) return 0;
    } }
  if (nt_int(nt, id, "node_line", 0) <= 0) return 0;
  return !node_in_unwritten_method(c, id);
}

/* A record's place: the file's path (two ids can name one path, see
   nt_file_path), the span and the kind. */
typedef struct { const char *path; int ln, col, eln, ecol, id; const char *kind; } TypesJsonPlace;

static int types_json_place_cmp(const void *x, const void *y) {
  const TypesJsonPlace *a = x, *b = y;
  int d = strcmp(a->path, b->path);
  if (d) return d;
  if (a->ln != b->ln) return a->ln < b->ln ? -1 : 1;
  if (a->col != b->col) return a->col < b->col ? -1 : 1;
  if (a->eln != b->eln) return a->eln < b->eln ? -1 : 1;
  if (a->ecol != b->ecol) return a->ecol < b->ecol ? -1 : 1;
  return strcmp(a->kind, b->kind);
}

/* The nodes whose record shares its place with another record: Spinel
   analyzed the body they are in more than once (a module's method for the
   module and for each class that includes it, a class method that calls
   `new` for each subclass), and each analysis has a node there. A malloc'd
   flag per node id, the caller frees. */
static char *types_json_shared_places(Compiler *c) {
  const NodeTable *nt = c->nt;
  int n = nt->count < c->node_cap ? nt->count : c->node_cap;
  char *shared = sp_xcalloc(n > 0 ? n : 1, 1);
  TypesJsonPlace *ps = sp_xcalloc(n > 0 ? n : 1, sizeof *ps);
  int np = 0;
  for (int id = 0; id < n; id++) {
    TyKind t; const LocalVar *slot;
    if (!types_json_kept(c, id, &t, &slot)) continue;
    TypesJsonPlace *p = &ps[np++];
    p->path = emit_file_path(c, (int)nt_int(nt, id, "node_file", 0));
    p->ln = (int)nt_int(nt, id, "node_line", 0);
    p->col = (int)nt_int(nt, id, "node_col", 0);
    p->eln = (int)nt_int(nt, id, "node_end_line", 0);
    p->ecol = (int)nt_int(nt, id, "node_end_col", 0);
    p->kind = nt_type(nt, id) ? nt_type(nt, id) : "";
    p->id = id;
  }
  qsort(ps, np, sizeof *ps, types_json_place_cmp);
  for (int i = 1; i < np; i++)
    if (types_json_place_cmp(&ps[i - 1], &ps[i]) == 0)
      shared[ps[i - 1].id] = shared[ps[i].id] = 1;
  free(ps);
  return shared;
}

char *build_types_json(Compiler *c) {
  const NodeTable *nt = c->nt;
  Buf b; memset(&b, 0, sizeof b);
  buf_puts(&b, g_lazy_values ? "{\n  \"lazy_values\": true,\n  \"types\": [\n" : "{\n  \"types\": [\n");
  int tn = 0;
  char *shared = types_json_shared_places(c);
  int obj_ci = rbs_object_ci(c);
  for (int id = 0; id < nt->count && id < c->node_cap; id++) {
    TyKind t; const LocalVar *param_slot;
    if (!types_json_kept(c, id, &t, &param_slot)) continue;
    int ln = (int)nt_int(nt, id, "node_line", 0);
    int col = (int)nt_int(nt, id, "node_col", 0);
    int fid = (int)nt_int(nt, id, "node_file", 0);
    /* (a conditional def's own nodes, at the def's place: the write of its
       `$__cond_defN` cell, the nodes of its entry def) */
    const char *rnm = nt_str(nt, id, "wname") ? nt_wname(nt, id) : key_name(c, id);   /* a local as the program wrote it */
    /* (but the def of a version entry over versions the program wrote,
       which says what --emit-rbs writes for the method: their overloads,
       below) */
    int entry_def = 0;
    if (nt_kind(nt, id) == NK_DefNode)
      for (int si = 1; si < c->nscopes && !entry_def; si++) {
        int v = c->scopes[si].def_node == id ? rbs_entry_version(c, &c->scopes[si], obj_ci) : -1;
        entry_def = v >= 0 && !scope_is_made_entry(c, &c->scopes[v]);
      }
    if (!entry_def && c->nscope && c->nscope[id] >= 0 && c->nscope[id] < c->nscopes && scope_is_made_entry(c, &c->scopes[c->nscope[id]])) continue;
    if (!entry_def && nt_pass_flag(nt, id, NT_PF_DISP_MADE)) continue;
    if (tn > 0) buf_puts(&b, ",\n");
    json_node_span_begin(&b, c, "    ", id);
    { const char *kind = nt_type(nt, id);
      if (kind) json_str_field(&b, "kind", kind);
      /* (a conditional def's arm `m#__condN` is the program's `m`) */
      char nb[256];
      const char *nm = rnm, *cut = rnm ? strstr(rnm, "#__cond") : NULL;
      if (cut && (size_t)(cut - rnm) < sizeof nb) { memcpy(nb, rnm, (size_t)(cut - rnm)); nb[cut - rnm] = 0; nm = nb; }
      if (nm && *nm) json_str_field(&b, "name", nm); }
    buf_puts(&b, ",\"type\":\"");
    Buf tag; memset(&tag, 0, sizeof tag);
    ty_tag_into(c, t, &tag);
    json_escape_into(&b, tag.p ? tag.p : "");
    free(tag.p);
    buf_puts(&b, "\",\"rbs\":\"");
    Buf rbs; memset(&rbs, 0, sizeof rbs);
    ty_to_rbs_into(c, t, &rbs);
    json_escape_into(&b, rbs.p ? rbs.p : "");
    free(rbs.p);
    buf_puts(&b, "\"");
    /* whether the value can be nil, where the kind has a nil form of its
       own (types_json_nullable) */
    { int nullable = 0;
      if (types_json_nullable(c, id, t, param_slot, &nullable))
        buf_puts(&b, nullable ? ",\"nullable\":true" : ",\"nullable\":false"); }
    /* a record that shares its place with another one says whose analysis
       it is: the class or module of the method it is in, as a def's record
       says it (below) */
    if (shared[id] && nt_kind(nt, id) != NK_DefNode &&
        c->nscope && c->nscope[id] >= 0 && c->nscope[id] < c->nscopes) {
      const Scope *s = &c->scopes[c->nscope[id]];
      buf_puts(&b, ",\"owner\":\"");
      json_escape_into(&b, s->class_id >= 0 ? class_ruby_name(c, s->class_id) : "Object");
      buf_puts(&b, "\"");
      if (s->is_cmethod) buf_puts(&b, ",\"singleton\":true");
    }
    /* a def's `type` is the def expression's value (a Symbol); the method
       type it declares is the `signature`, the same text --emit-rbs writes
       for it, so a consumer needs no second pass for the inferred
       signatures (rubys/spinel-ide) */
    { NodeKind kind_k = nt_kind(nt, id);
      if (kind_k == NK_DefNode) {
        for (int si = 1; si < c->nscopes; si++) {
          Scope *s = &c->scopes[si];
          if (s->def_node != id) continue;
          Buf sig; memset(&sig, 0, sizeof sig);
          /* a version entry's def says what --emit-rbs writes for the
             method: its versions' overloads (rbs_entry_version) */
          int v = rbs_entry_version(c, s, obj_ci), degraded;
          if (v >= 0) {
            char *done = sp_xcalloc((size_t)c->nscopes + 1, 1);
            rbs_mark_entries(c, done, obj_ci);
            done[v] = 1;
            degraded = rbs_method_overloads_into(c, &sig, &c->scopes[v], done, obj_ci);
            free(done);
          }
          else degraded = rbs_method_type_into(c, &sig, s);
          buf_puts(&b, ",\"owner\":\"");
          json_escape_into(&b, s->class_id >= 0 ? class_ruby_name(c, s->class_id) : "Object");
          buf_puts(&b, "\"");
          if (s->is_cmethod) buf_puts(&b, ",\"singleton\":true");
          buf_puts(&b, ",\"signature\":\"");
          json_escape_into(&b, sig.p ? sig.p : "");
          buf_puts(&b, "\"");
          if (degraded) buf_puts(&b, ",\"widened\":true");
          /* (a method no call reaches has no function in the C, so nothing
             below says a word about its calls) */
          if (!scope_written(c, s) && !comp_scope_copied_away(c, si)) buf_puts(&b, ",\"compiled\":false");
          { int nullable = 0;
            if (types_json_return_nullable(c, s, &nullable))
              buf_puts(&b, nullable ? ",\"return_nullable\":true" : ",\"return_nullable\":false"); }
          free(sig.p);
          break;
        }
      } }
    buf_puts(&b, "}");
    tn++;
  }
  free(shared);
  buf_puts(&b, "\n  ],\n  \"diagnostics\": [\n");
  int dn = 0;
  /* the refusals, in the order the compile met them */
  for (int di = 0; di < g_diag.n; di++) {
    if (dn > 0) buf_puts(&b, ",\n");
    buf_puts(&b, "    {\"file\":\"");
    json_escape_into(&b, g_diag.items[di].file ? g_diag.items[di].file : "");
    buf_printf(&b, "\",\"line\":%d,\"col\":0,\"severity\":\"error\",\"message\":\"", g_diag.items[di].line);
    json_escape_into(&b, g_diag.items[di].msg);
    buf_puts(&b, "\"}");
    dn++;
  }
  /* One warning per widened SLOT, at the slot: a parameter's marker sits on
     the parameter (its node, found by name under the def), a return's on the
     def. The marker used to sit on the def and say "a parameter or return",
     and the reader worked out which from the RBS (#4522). */
  { WidenJson j = { &b, dn };
    WsSeen once; memset(&once, 0, sizeof once);
    each_widened_slot(c, json_widened_slot, &j, &once);
    free(once.k);
    dn = j.n; }
  if (g_opt_warn_boxed_builtin) dn = json_boxed_builtins(c, &b, dn);
  if (g_opt_warn_conditional_def) dn = json_conditional_defs(c, &b, dn);
  /* What codegen decided, per node it decided for (#4522): every emitted
     CallNode's dispatch, every BlockNode's fate. A block nothing lowered to a
     function of its own was spliced in place. */
  buf_puts(&b, "\n  ],\n  \"codegen\": [\n");
  int cn = 0;
  for (int id = 0; id < nt->count && id < c->node_cap; id++) {
    const char *kind = nt_type(nt, id);
    NodeKind kind_k = nt_kind(nt, id);
    if (!kind) continue;
    int is_call = kind_k == NK_CallNode, is_blk = kind_k == NK_BlockNode;
    if (!is_call && !is_blk) continue;
    int d = (g_nd.decide && id < g_nd.decide_cap) ? g_nd.decide[id] : ND_NONE;
    if (is_call && d == ND_NONE) continue;   /* never emitted: dead, or folded away */
    int ln = (int)nt_int(nt, id, "node_line", 0);
    if (ln <= 0) continue;
    if (node_in_unwritten_method(c, id)) continue;
    /* An undecided block in a method with no C body was never inlined. */
    int si = c->nscope ? c->nscope[id] : -1;
    if (is_blk && si > 0 && si < c->nscopes && !scope_written(c, &c->scopes[si]) &&
        !comp_scope_copied_away(c, si)) continue;
    int col = (int)nt_int(nt, id, "node_col", 0);
    int fid = (int)nt_int(nt, id, "node_file", 0);
    if (cn > 0) buf_puts(&b, ",\n");
    json_node_span_begin(&b, c, "    ", id);
    buf_printf(&b, ",\"kind\":\"%s\"", kind);
    if (is_call) {
      const char *nm = nt_str(nt, id, "name");
      if (nm && *nm) json_str_field(&b, "name", nm);
      buf_printf(&b, ",\"dispatch\":\"%s\"", d == ND_SWITCH ? "switch" : d == ND_BOXED ? "boxed" : "direct");
      /* the def a direct call bound to, the arms of a switch (#4557): what
         go-to-definition needs, since the first DefNode of the name is wrong
         whenever two classes define it. A builtin emitted in place and a
         boxed send carry neither. */
      const char *tg = (g_nd.target && id < g_nd.target_cap) ? g_nd.target[id] : NULL;
      if (tg && *tg && d == ND_SWITCH) {
        buf_puts(&b, ",\"candidates\":[");
        for (const char *p = tg; p; ) {
          const char *q = strchr(p, ',');
          if (p != tg) buf_puts(&b, ",");
          buf_puts(&b, "\"");
          { Buf one; memset(&one, 0, sizeof one);
            buf_printf(&one, "%.*s", (int)(q ? (size_t)(q - p) : strlen(p)), p);
            json_escape_into(&b, one.p ? one.p : ""); free(one.p); }
          buf_puts(&b, "\"");
          p = q ? q + 1 : NULL;
        }
        buf_puts(&b, "]");
      }
      else if (tg && *tg && d == ND_DIRECT && !strchr(tg, ',')) {
        buf_puts(&b, ",\"callee\":\""); json_escape_into(&b, tg); buf_puts(&b, "\"");
      }
    }
    else buf_printf(&b, ",\"inlined\":%s", d == ND_BLOCK_PROC ? "false" : "true");
    buf_puts(&b, "}");
    cn++;
  }
  buf_puts(&b, "\n  ]\n}\n");
  return b.p ? b.p : sp_xstrdup("{\n  \"types\": [\n\n  ],\n  \"diagnostics\": [\n\n  ],\n  \"codegen\": [\n\n  ]\n}\n");
}

/* Write `text` to `path`; warn (but don't abort) on failure. In pieces,
   each write checked: macOS's fputs of a string past 2 GiB fails and leaves
   zeros in the file where the text was, and of one past 4 GiB writes only
   its length modulo 2^32. Unchecked, either left a large program's C cut
   off or zeroed for the C compiler, with no word of it. */
int write_text_file(const char *path, const char *text) {
  FILE *f = fopen(path, "wb");
  if (!f) {
    fprintf(stderr, "spinel: cannot write '%s'\n", path);
    return 0;
  }
  size_t len = strlen(text), done = 0, piece = (size_t)1 << 28;
  while (done < len) {
    size_t n = len - done < piece ? len - done : piece;
    size_t w = fwrite(text + done, 1, n, f);
    done += w;
    if (w != n) break;
  }
  int ok = done == len && fflush(f) == 0 && !ferror(f);
  if (fclose(f) != 0) ok = 0;
  /* (the part written is no file to keep: a caller that fails here leaves
     before the cleanup it would have set up, -e's temporary source among them) */
  if (!ok) {
    fprintf(stderr, "spinel: cannot write '%s' (%zu of %zu bytes written)\n", path, done, len);
    remove(path);
    return 0;
  }
  return 1;
}


void emit_types_warn_early(Compiler *c) {
  if (!g_opt_warn_widen) return;
  g_ws_pass = g_opt_emit_symbol_map || g_opt_emit_rbs ? WS_ALL : WS_EARLY;
  each_widened_slot(c, warn_widened_slot, NULL, &g_ws_warned);
  g_ws_pass = WS_ALL;
}
