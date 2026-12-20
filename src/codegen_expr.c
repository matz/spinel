#include "codegen_internal.h"
#include <ctype.h>

/* Does class k, or a class below it, hold a slot for ivar nm? A method of
   k runs on a subclass's instance too, whose slot it then reads. */
int ivar_slot_below(Compiler *c, int k, const char *nm) {
  for (int j = 0; nm && j < c->nclasses; j++)
    if ((j == k || is_descendant(c, j, k)) && holder_ivar_named(c, j, nm, IVS_INST | IVS_CLASS, NULL)) return 1;
  return 0;
}
#include "repr.h"
#include "holder.h"
#include "call_plan.h"
#include "method_table_check.h"
#include "value_pos.h"
#include "order_plan.h"
#include "codegen_call_arms.h"

/* defined? support: does this subtree reference a constant the compiler
   cannot resolve? Any such reference makes the whole defined? answer nil
   (CRuby checks every reference without evaluating). */
static int subtree_has_unresolved_const(Compiler *c, int id) {
  if (id < 0) return 0;
  NodeKind ty_k = nt_kind(c->nt, id);
  if (ty_k == NK_NONE) return 0;
  if (ty_k == NK_ConstantReadNode) {
    const char *cn = nt_str(c->nt, id, "name");
    if (!cn) return 0;
    HolderRef ch;
    if (holder_of_node_slot(c, id, &ch) || const_node_class_index(c, id) >= 0) return 0;
    if (comp_is_wellknown_const(cn)) return 0;
    return 1;
  }
  int ch;
  for (NtChildIter ci = nt_children(c->nt, id); nt_child_next(c->nt, &ci, &ch); )
    if (subtree_has_unresolved_const(c, ch)) return 1;
  return 0;
}

/* Fold an adjacent tree only when all its parts are literals. */
static void interp_flatten(const NodeTable *nt, int id, int **out, int *n, int *cap) {
  int pn = 0;
  const int *parts = nt_arr(nt, id, "parts", &pn);
  for (int k = 0; k < pn; k++) {
    int part = parts[k];
    if (nt_kind(nt, part) == NK_InterpolatedStringNode) {
      interp_flatten(nt, part, out, n, cap);
      continue;
    }
    if (*n >= *cap) {
      int ncap = *cap ? *cap * 2 : 8;
      *out = sp_xrealloc(*out, (size_t)ncap * sizeof(int));
      *cap = ncap;
    }
    (*out)[(*n)++] = part;
  }
}
static int interp_has_segments(const NodeTable *nt, int id) {
  int n = 0;
  const int *parts = nt_arr(nt, id, "parts", &n);
  for (int k = 0; k < n; k++)
    if (nt_kind(nt, parts[k]) == NK_InterpolatedStringNode) return 1;
  return 0;
}

/* Does the InterpolatedStringNode id fold to one literal: every leaf part of
   its flattened tree a StringNode (`"a" "b"`, a squiggly heredoc whose lines
   indent differently)? That is the condition emit_interp folds on
   (ndyn_or_scalar == 0 below), asked of the node alone. */
int interp_is_literal_fold(const NodeTable *nt, int id) {
  int hint = nt_istr_literal_fold_hint(nt, id);
  if (hint >= 0) return hint;
  int *flat = NULL, n = 0, cap = 0, fold = 1;
  interp_flatten(nt, id, &flat, &n, &cap);
  for (int k = 0; k < n && fold; k++)
    if (nt_kind(nt, flat[k]) != NK_StringNode) fold = 0;
  free(flat);
  return fold;
}

/* Are the bytes literal id spells, a StringNode or a tree interp_is_literal_fold
   folds, all ASCII? Such a literal is read as written in any ASCII-compatible
   encoding, so a text it is appended to keeps its own. */
int str_literal_ascii(const NodeTable *nt, int id) {
  int *flat = &id, n = 1, cap = 0, ok = 1;
  if (nt_kind(nt, id) == NK_InterpolatedStringNode) { flat = NULL; n = 0; interp_flatten(nt, id, &flat, &n, &cap); }
  for (int k = 0; k < n && ok; k++) {
    const unsigned char *s = (const unsigned char *)nt_str(nt, flat[k], "content");
    size_t len = s ? nt_str_len(nt, flat[k], "content") : 0;
    ok = nt_kind(nt, flat[k]) == NK_StringNode;
    for (size_t i = 0; i < len && ok; i++) ok = s[i] < 0x80;
  }
  if (flat != &id) free(flat);
  return ok;
}

/* Single-buffer construction: every part is either an escaped literal
   (compile-time length), a bounded-width scalar (int <= 21 digits, bool
   <= 5), or a dynamic part pre-evaluated -- in part order, preserving
   side-effect order -- into a rooted `const char *` temp whose byte length
   feeds the capacity sum. One sp_str_alloc_raw then serves the whole
   string; sp_w_* writers append each part. (The previous lowering built
   one heap string per part and ran an sp_sprintf pass over them.)
   The plan is shared with the append form (`s << "..#{x}.."`), which
   writes the same parts into the receiver instead of a fresh string. */
enum { WK_LIT, WK_INT, WK_BOOL, WK_NIL, WK_DYN, WK_COMPLETED, WK_REPEAT, WK_SEGMENT };
/* neutral: the temp of a boxed part's flag, set when its value was no
   String, or -1; such a part takes no part in the result's encoding */
typedef struct { int kind; int tmp; int lit_off; int lit_esc_len; long lit_len; int plain; int neutral; } WPart;
typedef struct {
  WPart *wp; int nwp; int ndyn_or_scalar;
  Buf lits;      /* escaped literal texts, concatenated */
  Buf decls;     /* the pre-evaluated temps, as statements */
  long fixed_cap;
  int single_expression;
  uint64_t lits_hash;
  int lits_ascii7;
  int *flat;
} InterpPlan;
static void interp_plan_free(InterpPlan *pl) {
  free(pl->lits.p); free(pl->decls.p); free(pl->wp); free(pl->flat);
}
static void interp_read_held_bytes(Buf *out, int target, int handle) {
  buf_printf(out, "const char *_t%d = sp_str_or_empty(sp_String_cstr_nil(_t%d)); "
                  "SP_GC_ROOT(_t%d); size_t _l%d = sp_str_byte_len(_t%d); ",
             target, handle, target, target, target);
}

static int interp_emit_completed(Compiler *c, int id, Buf *b);

/* The last operand can write a builtin String repeat into the final
   buffer. Its scalar count runs no callbacks and nothing later in
   this segment can change the receiver's bytes. */
static int interp_repeat_piece(Compiler *c, int expr, Buf *decls, WPart *part) {
  const NodeTable *nt = c->nt;
  const char *name = view_call_name(c, expr);
  if (nt_kind(nt, expr) != NK_CallNode || !is_mul_op(name) ||
      nt_safe_nav(nt, expr) || nt_ref(nt, expr, "block") >= 0 || view_ran_first(expr))
    return 0;
  int recv = nt_ref(nt, expr, "receiver"), argc = 0;
  const int *argv = call_args(nt, expr, &argc);
  TyKind rt = recv >= 0 ? comp_recv_type(c, recv) : TY_UNKNOWN;
  if (argc != 1 || (!ty_is_string(rt)) ||
      repr_as_ty(c, argv[0]) != TY_INT ||
      subtree_has_side_effect(c, argv[0]) || cplan_user(c, expr).dispatch != CP_NONE ||
      cplan_pinned_vis(c, expr))
    return 0;
  int cls = comp_core_class(c, CORE_STRING);
  if (cls >= 0 && cplan_method_vis(c, expr, cls, name, 0, NULL) != SP_VIS_PUBLIC)
    return 0;
  int t = ++g_tmp;
  /* Operand preludes splice before their declaration's line. Give each
     declaration a line so a prelude stays after the earlier operands. */
  buf_printf(decls, "\nconst char *_t%d = ", t);
  emit_str_expr(c, recv, decls);
  buf_printf(decls, "; SP_GC_ROOT(_t%d);\nsp_int _n%d = ", t, t);
  emit_int_expr(c, argv[0], decls);
  buf_printf(decls, "; size_t _u%d, _l%d = sp_str_repeat_size(_t%d, _n%d, &_u%d);\n", t, t, t, t, t);
  *part = (WPart){ .kind = WK_REPEAT, .tmp = t, .neutral = -1 };
  return 1;
}

static void interp_plan(Compiler *c, int id, InterpPlan *pl, int tail, int writes_buffer) {
  const NodeTable *nt = c->nt;
  int n = 0, fcap = 0;
  int *flat = NULL;
  if (interp_has_segments(nt, id) && interp_is_literal_fold(nt, id)) {
    interp_flatten(nt, id, &flat, &n, &fcap);
  } else {
    const int *parts = nt_arr(nt, id, "parts", &n);
    flat = sp_xmalloc((size_t)(n ? n : 1) * sizeof(int));
    if (n) memcpy(flat, parts, (size_t)n * sizeof(int));
  }
  const int *parts = flat;
  int last_operand = n - 1;
  while (last_operand >= 0 && nt_kind(nt, parts[last_operand]) == NK_StringNode) last_operand--;
  WPart *wp = sp_xmalloc(sizeof(WPart) * (size_t)(n > 0 ? n : 1));
  int nwp = 0, ndyn_or_scalar = 0;
  Buf lits = {0}, decls = {0};
  /* Borrow the current bytes of held parts when this literal joins them. */
  Buf late; memset(&late, 0, sizeof late);
  long fixed_cap = 0;
  Buf lits_raw = {0};

  Buf *outer_pre = g_pre;
  g_pre = &decls;
  for (int k = 0; k < n; k++) {
    int pid = parts[k];
    NodeKind pk = nt_kind(nt, pid);
    if (pk == NK_InterpolatedStringNode) {
      if (pid == tail) {
        wp[nwp++] = (WPart){ .kind = WK_SEGMENT, .tmp = -1, .neutral = -1 };
        ndyn_or_scalar++;
        continue;
      }
      if (tail >= 0 && k == 0 && !interp_is_literal_fold(nt, pid)) {
        int tv = interp_emit_completed(c, pid, &decls);
        wp[nwp++] = (WPart){ .kind = WK_COMPLETED, .tmp = tv, .neutral = -1 };
        ndyn_or_scalar++;
        continue;
      }
      /* Finish an adjacent segment before evaluating the following one. */
      Buf segment = {0};
      emit_interp(c, pid, &segment);
      int tv = ++g_tmp;
      buf_printf(&decls, "const char *_t%d = %s; SP_GC_ROOT(_t%d); size_t _l%d = sp_str_byte_len(_t%d); ",
                 tv, segment.p, tv, tv, tv);
      free(segment.p);
      wp[nwp++] = (WPart){ .kind = WK_DYN, .tmp = tv, .neutral = -1 };
      ndyn_or_scalar++;
      continue;
    }
    if (pk == NK_StringNode) {
      const char *content = nt_str(nt, pid, "content");
      int off = lits.len;
      long blen = 0;
      /* the node's own byte length, not strlen: an adjacent-literal part
         holding a NUL (`"\0" "1"`) stopped the walk and the byte was
         dropped from the fold (the opportunistic NUL policy) */
      size_t clen = content ? nt_str_len(nt, pid, "content") : 0;
      for (size_t ci = 0; ci < clen; ci++, blen++) {
        unsigned char ch = (unsigned char)content[ci];
        buf_putn(&lits_raw, (const char *)&ch, 1);
        if (ch == '\\') buf_puts(&lits, "\\\\");
        else if (ch == '"') buf_puts(&lits, "\\\"");
        else if (ch == '\n') buf_puts(&lits, "\\n");
        else if (ch == '\t') buf_puts(&lits, "\\t");
        else if (ch == '\r') buf_puts(&lits, "\\r");
        else if (ch >= 0x20 && ch < 0x7f) buf_printf(&lits, "%c", ch);
        else buf_printf(&lits, "\\%03o", ch);
      }
      wp[nwp].kind = WK_LIT; wp[nwp].tmp = -1; wp[nwp].plain = 0; wp[nwp].neutral = -1;
      wp[nwp].lit_off = off; wp[nwp].lit_esc_len = lits.len - off;
      wp[nwp].lit_len = blen;
      nwp++;
      fixed_cap += blen;
    }
    else if (pk == NK_EmbeddedStatementsNode) {
      int st = nt_ref(nt, pid, "statements");
      int bn = 0;
      const int *body = st >= 0 ? nt_arr(nt, st, "body", &bn) : NULL;
      int expr = bn > 0 ? body[bn - 1] : -1;
      /* `#{ s1; s2; ...; sN }` evaluates every statement in order and uses sN's
         value. Run the leading statements for side effects; if sN is itself an
         assignment, perform it and read the assigned variable back as the value. */
      char vexpr[48]; vexpr[0] = 0;
      /* ...into this part's place in `decls`, in order with the parts around
         it: hoisted to g_pre they ran before the whole enclosing expression,
         so `"#{x}" + "#{x = "b"}"` read x after the assignment (#5574) */
      for (int si = 0; si + 1 < bn; si++) emit_stmt(c, body[si], &decls, 0);
      /* an empty `#{}` is nil, whose to_s writes nothing */
      if (expr < 0) continue;
      NodeKind ek = nt_kind(nt, expr);
      /* a part of a class the program reopened with its own to_s is already
         `<part>.to_s` (desugar_interp_reopened_to_s) */
      TyKind t = repr_as_ty(c, expr);
      /* A bare implicit-self call inside an included-module method is analyzed
         generically (self type unknown -> TY_UNKNOWN), but codegen emits the
         method for a concrete class. Re-resolve the call against the class
         being emitted so the interpolation dispatches on the real return type
         (the same self-class lookup codegen uses for implicit-self calls). */
      if (t == TY_UNKNOWN && ek == NK_CallNode &&
          nt_ref(nt, expr, "receiver") < 0) {
        const char *cn = nt_str(nt, expr, "name");
        Scope *cs = comp_scope_of(c, expr);
        int dcid = g_cg.self.ie_class_id >= 0 ? g_cg.self.ie_class_id
                 : g_cg.self.emitting_class_id >= 0 ? g_cg.self.emitting_class_id
                 : cs->class_id;
        if (cn && dcid >= 0) {
          int mi = call_target(c, expr, dcid, cn, 0, NULL);
          if (mi >= 0) t = c->scopes[mi].ret;
        }
      }
      int vexpr_h = 0;
      if ((ek == NK_LocalVariableWriteNode || ek == NK_LocalVariableOperatorWriteNode ||
                  ek == NK_LocalVariableOrWriteNode || ek == NK_LocalVariableAndWriteNode)) {
        emit_stmt(c, expr, &decls, 0);
        const char *vn = nt_str(nt, expr, "name");
        LocalVar *lvp = vn ? scope_local(comp_scope_of(c, expr), vn) : NULL;
        int t_h = 0;
        if (lvp) { Repr lr = repr_of_slot(c, lvp); t = lr.as_ty; t_h = lr.handle; }
        int tv = ++g_tmp;
        emit_repr_ctype(c, repr_rendered(c, t, t_h), &decls);
        buf_printf(&decls, " _t%d = ", tv); emit_local_ref(c, expr, vn, &decls);
        if (lvp && slot_is_oint(lvp)) buf_puts(&decls, ".v");   /* the written value, never nil */
        buf_puts(&decls, "; ");
        snprintf(vexpr, sizeof vexpr, "_t%d", tv);
        vexpr_h = t_h;
      }
      if (writes_buffer && k == last_operand && (ty_is_string(t)) &&
          interp_repeat_piece(c, expr, &decls, &wp[nwp])) {
        nwp++;
        ndyn_or_scalar++;
        continue;
      }
      /* Build this part's conversion expression. Bounded scalars keep their
         native C type (written digit-by-digit later); everything else
         converts to a marker-carrying string whose byte length is summed. */
      Buf conv; memset(&conv, 0, sizeof conv);
      int wkind = WK_DYN, neutral = -1;
      int held_string = ty_is_string(t) && k < last_operand;
      char *iv_pre = NULL;   /* the value's text, emitted once by the probe below */
      #define EMIT_IV() do { if (vexpr[0]) buf_puts(&conv, vexpr); \
                             else if (iv_pre) buf_puts(&conv, iv_pre); \
                             else emit_expr(c, expr, &conv); } while (0)
      /* A part that DIVERGES: the raise emitters close their expression with a
         dead placeholder of whatever type the node had, and the arm chosen
         from that node's type may disagree with it -- an unresolvable constant
         read renders `(sp_raise_cls(...), (sp_Class){-1})` while the node types
         poly, so sp_poly_to_s took an sp_Class (#4092). Discard it and answer
         the empty string; the raise means nothing reads the answer. */
      /* an Integer or Float part that may be nil is rendered from its oint
         (nil writes nothing) */
      int oint_part = oint_kind(t) && !vexpr[0] && repr_has_opt(c, expr);
      { Buf ivp; memset(&ivp, 0, sizeof ivp);
        int ivp_emitted = 0;
        if (vexpr[0]) buf_puts(&ivp, vexpr);
        else { if (oint_part) emit_oint_expr(c, expr, t, &ivp); else if (held_string) emit_strbuf_handle_of(c, expr, &ivp); else emit_expr(c, expr, &ivp); ivp_emitted = 1; }
        const char *ivt = ivp.p ? ivp.p : "";
        /* a call to a method that always raises diverges the same way, and
           its void C form has no arm to take (it was refused) */
        if (strncmp(past_open_parens(ivt), "sp_raise_", 9) == 0 ||
            (!vexpr[0] && call_never_returns(c, expr))) {
          held_string = 0;
          buf_printf(&conv, "((void)(%s), sp_str_empty)", ivt);
          free(ivp.p);
          goto iv_done;
        }
        /* The probe EMITTED the value; emitting it again for the real arm
           would run its g_pre hoists and temp numbering twice. Hand the text
           to EMIT_IV instead, the way a pre-evaluated temp already does. */
        if (ivp_emitted && ivp.p) { free(iv_pre); iv_pre = ivp.p; }
        else free(ivp.p); }
      if (t == TY_INT && oint_part) {
        /* nil-aware: a nullable Integer holding nil writes nothing */
        buf_puts(&conv, "sp_int_opt_to_s("); EMIT_IV(); buf_puts(&conv, ")");
      }
      else if (t == TY_INT) {
        wkind = WK_INT;
        EMIT_IV();
      }
      else if (ty_is_string(t)) {
        /* Take the object before the next part runs and borrow its current
           payload only when the literal joins its parts. A final operand
           has no later code that can change its String. */
        if (held_string) {
          if (vexpr[0] && !vexpr_h) { buf_puts(&conv, "sp_strface_h_bytes("); EMIT_IV(); buf_puts(&conv, ")"); }
          else EMIT_IV();
        }
        else {
          int read_h = vexpr[0] && vexpr_h;
          buf_puts(&conv, read_h ? "sp_str_or_empty(sp_strbuf_read(" : "sp_str_or_empty(");
          EMIT_IV();
          buf_puts(&conv, read_h ? "))" : ")");
        }
      }
      else if (t == TY_FLOAT) {
        /* and a nullable Float holding nil writes nothing too */
        buf_puts(&conv, oint_part ? "sp_float_opt_to_s(" : "sp_float_opt_to_s(sp_ofloat_of(");
        EMIT_IV(); buf_puts(&conv, oint_part ? ")" : "))");
      }
      else if (t == TY_BOOL) {
        wkind = WK_BOOL;
        EMIT_IV();
      }
      else if (t == TY_SYMBOL) {
        buf_puts(&conv, "sp_sym_to_s(");
        EMIT_IV(); buf_puts(&conv, ")");
      }
      else if (t == TY_POLY) {
        /* a boxed value that is no String (an Integer, nil, ...) reads as
           US-ASCII text, which takes no part in the encoding as a String part
           does: "#{1}#{b}" with a binary b is binary */
        neutral = ++g_tmp;
        int tvp = ++g_tmp;
        buf_printf(&decls, "int _t%d = 0; ", neutral);
        buf_printf(&conv, "({ sp_RbVal _t%d = ", tvp);
        EMIT_IV();
        held_string = 1;
        /* (a class whose to_s the plan answers here by another method than the run-time display calls takes an arm
           of its own) */
        char vname[24];
        snprintf(vname, sizeof vname, "_t%d", tvp);
        Buf arms; memset(&arms, 0, sizeof arms);
        int tps = emit_boxed_display_arms(c, expr, vname, neutral, &arms);
        if (tps)
          buf_printf(&conv, "; SP_GC_ROOT_RBVAL(_t%d); sp_String *_t%d; %s_t%d = sp_interp_string(_t%d, &_t%d); _t%d; })",
                     tvp, tps, arms.p, tps, tvp, neutral, tps);
        else buf_printf(&conv, "; sp_interp_string(_t%d, &_t%d); })", tvp, neutral);
        free(arms.p);
      }
      else if (t == TY_EXCEPTION) {
        /* an exception interpolates as its to_s, the same helper e.to_s
           lowers to: the message alone left a user to_s out */
        int user = exc_has_user_msg_override(c);
        if (k < last_operand) {
          held_string = 1;
          if (user) {
            int e = ++g_tmp, r = ++g_tmp;
            buf_printf(&conv, "({ sp_Exception *_t%d = (sp_Exception *)(", e); EMIT_IV();
            buf_printf(&conv, "); SP_GC_ROOT(_t%d); sp_RbVal _t%d = sp_user_exc_to_s_v(_t%d); "
                       "SP_GC_ROOT_RBVAL(_t%d); sp_strface_b_box(_t%d) ? sp_poly_as_strbuf(_t%d)"
                       " : sp_String_new_fresh(sp_exc_to_s_fallback(_t%d)); })", e, r, e, r, r, r, e);
          }
          else {
            buf_puts(&conv, "sp_exc_stored_message_handle((sp_Exception *)(");
            EMIT_IV(); buf_puts(&conv, "))");
          }
        }
        else {
          buf_puts(&conv, user ? "sp_exc_to_s_text((sp_Exception *)(" : "sp_exc_message((sp_Exception *)(");
          EMIT_IV(); buf_puts(&conv, "))");
        }
      }
      else if (t == TY_NIL) {
        wkind = WK_NIL;
        EMIT_IV();
      }
      else if (t == TY_RATIONAL) {
        buf_puts(&conv, "sp_rational_to_s(");
        EMIT_IV(); buf_puts(&conv, ")");
      }
      else if (t == TY_COMPLEX) {
        buf_puts(&conv, "sp_complex_to_s(");
        EMIT_IV(); buf_puts(&conv, ")");
      }
      else if (t == TY_TIME) {
        buf_puts(&conv, "sp_time_to_s_v(");
        EMIT_IV(); buf_puts(&conv, ")");
      }
      /* a Range interpolates as its to_s, the same renderers Range#to_s
         lowers to; with no arm every Range kind was refused (#4824) */
      else if (t == TY_RANGE) {
        buf_puts(&conv, "sp_range_str(");
        EMIT_IV(); buf_puts(&conv, ")");
      }
      else if (t == TY_FLOAT_RANGE) {
        buf_puts(&conv, "sp_frange_inspect(");
        EMIT_IV(); buf_puts(&conv, ")");
      }
      else if (t == TY_STR_RANGE) {
        buf_puts(&conv, "sp_srange_to_s(");
        EMIT_IV(); buf_puts(&conv, ")");
      }
      /* a Regexp, Array or Hash slot's nil is NULL, which interpolates as
         the empty string the way a nullable String's does */
      else if (t == TY_REGEX || t == TY_POLY_ARRAY || (ty_is_array(t) && array_kind(t)) ||
               (ty_is_hash(t) && ty_hash_cname(t))) {
        int ntv = ++g_tmp;
        buf_puts(&conv, "({ "); emit_ctype(c, t, &conv);
        buf_printf(&conv, " _t%d = ", ntv);
        EMIT_IV();
        buf_printf(&conv, "; _t%d ? ", ntv);
        if (t == TY_REGEX) buf_printf(&conv, "sp_re_to_s_str((void *)_t%d)", ntv);
        else if (t == TY_POLY_ARRAY) buf_printf(&conv, "sp_PolyArray_inspect(_t%d)", ntv);
        else if (ty_is_hash(t)) buf_printf(&conv, "sp_%sHash_inspect(_t%d)", ty_hash_cname(t), ntv);
        else buf_printf(&conv, "sp_%sArray_inspect(_t%d)", array_kind(t), ntv);
        buf_puts(&conv, " : sp_str_empty; })");
      }
      else if (ty_is_object(t) && comp_ary_is_str(c, ty_object_class(t))) {
        /* a String subclass instance is a String: its bytes, with no #to_s
           call -- CRuby's rb_obj_as_string takes any T_STRING as it is, so
           a `def to_s` of the subclass does not run here (`"#{sb}"`), while
           its answer, the instance again for a SafeBuffer's `self`, reads
           the same way (`"#{sb.to_s}"`); called through the struct's own
           #to_s, the instance's pointer landed in the const char * and the
           C did not build. A part that may be nil is nil's to_s, the empty
           String. */
        held_string = 1;
        buf_puts(&conv, "(sp_String *)("); EMIT_IV(); buf_puts(&conv, ")");
      }
      else if (ty_is_object(t) && obj_str_undef(c, expr, ty_object_class(t), 0)) {
        emit_nomethod_raise_unless_nil(c, expr, "to_s", "(const char *)\"\"", "sp_str_empty", &conv);   /* (to_s undefined where the record places it: CRuby raises, for nil's own to_s is the empty String) */
      }
      else if (ty_is_object(t) && obj_str_cname(c, expr, ty_object_class(t), 0)) {
        Buf receiver = {0};
        if (vexpr[0]) buf_puts(&receiver, vexpr);
        else if (iv_pre) buf_puts(&receiver, iv_pre);
        else emit_expr(c, expr, &receiver);
        DisplayUse use = k < last_operand ? DISPLAY_INTERP_PART : DISPLAY_TO_S;
        held_string = emit_obj_display(c, expr, ty_object_class(t), use, receiver.p, &conv);
        free(receiver.p);
      }
      else if (ty_is_ptr_array(t) || ty_is_obj_array(t)) {
        Buf ivb; memset(&ivb, 0, sizeof ivb);
        if (vexpr[0]) buf_puts(&ivb, vexpr);
        else if (iv_pre) buf_puts(&ivb, iv_pre);
        else emit_expr(c, expr, &ivb);
        buf_puts(&conv, "sp_poly_inspect(");
        emit_boxed_text(c, t, ivb.p ? ivb.p : "NULL", &conv);
        buf_puts(&conv, ")");
        free(ivb.p);
      }
      else if (t == TY_CLASS) {
        if (prog_has_cls_user_display(c, "to_s")) {
          held_string = 1;
          neutral = ++g_tmp;
          buf_printf(&decls, "int _t%d = 0; ", neutral);
          buf_puts(&conv, "sp_interp_string(sp_box_class(");
          EMIT_IV(); buf_printf(&conv, "), &_t%d)", neutral);
        }
        else {
          buf_printf(&conv, "%s(", comp_class_base_display_fn(c));
          EMIT_IV(); buf_puts(&conv, ")");
        }
      }
      else if (t == TY_BIGINT) {
        /* NULL is this slot's nil, which interpolates as the empty string
           the way a nullable String's does (#4800). */
        int bgv = ++g_tmp;
        buf_printf(&conv, "({ sp_Bigint *_t%d = ", bgv);
        EMIT_IV();
        buf_printf(&conv, "; _t%d ? sp_bigint_to_s(_t%d) : sp_str_empty; })", bgv, bgv);
      }
      else if (t == TY_IO || t == TY_DIR) {
        /* the IO family has Object's to_s (the protocol arm's render) */
        buf_puts(&conv, t == TY_IO ? "sp_io_to_s(" : "sp_Dir_to_s(");
        EMIT_IV(); buf_puts(&conv, ")");
      }
      else if (t == TY_PROCESS_STATUS) {
        /* a Process::Status has a to_s of its own ("pid N exit 3"), which
           CRuby's interpolation shows; the handle arm below would show its
           inspect. NULL is nil, which interpolates as the empty string. */
        buf_puts(&conv, "sp_process_status_str(");
        EMIT_IV(); buf_puts(&conv, ", 0)");
      }
      else if (t == TY_SOCKOPT) {
        /* Socket::Option#to_s is its data */
        buf_puts(&conv, "sp_poly_to_s(sp_box_nullable_obj((void *)(");
        EMIT_IV(); buf_puts(&conv, "), SP_BUILTIN_SOCKOPT))");
      }
      else if (t == TY_ADDRINFO) {
        /* Addrinfo#to_s is its packed sockaddr, which CRuby's interpolation
           shows; the handle arm below would show its inspect. NULL is nil,
           which interpolates as the empty string. */
        buf_puts(&conv, "sp_poly_to_s(sp_box_nullable_obj((void *)(");
        EMIT_IV(); buf_puts(&conv, "), SP_BUILTIN_ADDRINFO))");
      }
      else if (t == TY_MATCHDATA) {
        /* MatchData#to_s is the whole match; the handle arm below would show
           its inspect. NULL is nil, which interpolates as the empty string. */
        buf_puts(&conv, "sp_poly_to_s(sp_box_nullable_obj((void *)(");
        EMIT_IV(); buf_puts(&conv, "), SP_BUILTIN_MATCHDATA))");
      }
      else if (t == TY_ENUMERATOR) {
        /* an arithmetic sequence's to_s is Object's, not its inspect */
        buf_puts(&conv, "sp_enum_to_s((sp_Enumerator *)(");
        EMIT_IV(); buf_puts(&conv, "))");
      }
      else if (ty_nullable_builtin_id(t)) {
        /* a reference-backed builtin handle (Proc, Fiber, Thread, ...):
           renders as its #inspect form rather than refusing the interpolation.
           CRuby's #to_s for these prints the object address, which the
           runtime does not reproduce for them (the IO family above has it);
           the #inspect form is the same shape and actually informative
           (#3539). */
        buf_puts(&conv, "sp_poly_inspect(sp_box_nullable_obj((void *)(");
        EMIT_IV(); buf_printf(&conv, "), %s))", ty_nullable_builtin_id(t));
      }
      else if (ty_is_object(t)) {
        /* user object without to_s: fall back to poly_to_s of boxed value,
           boxed by value for a value-type class (sp_box_obj takes a pointer,
           and the C did not compile) */
        int cid2 = ty_object_class(t);
        if (c->classes[cid2].is_value_type) {
          buf_printf(&conv, "sp_poly_to_s(sp_box_vobj_%s(", c->classes[cid2].c_name);
          EMIT_IV(); buf_puts(&conv, "))");
        }
        /* an object of a class others inherit from carries its own class
           id (repr_dyn_cls): boxed with the id of the class it is held as,
           a subclass's object printed the base's name */
        /* (one whose classes display through methods of their own takes the
           plan's switch, which holds a part's String until the later parts
           have run, as the held class's own to_s does above) */
        else if (obj_display_varies(c, expr, cid2, 0)) {
          Buf receiver = {0};
          if (vexpr[0]) buf_puts(&receiver, vexpr);
          else if (iv_pre) buf_puts(&receiver, iv_pre);
          else emit_expr(c, expr, &receiver);
          DisplayUse use = k < last_operand ? DISPLAY_INTERP_PART : DISPLAY_TO_S;
          held_string = emit_obj_display(c, expr, cid2, use, receiver.p, &conv);
          free(receiver.p);
        }
        else if (repr_dyn_cls(c, t)) {
          buf_puts(&conv, "sp_poly_to_s(sp_box_nullable_obj_dyn((void *)(");
          EMIT_IV(); buf_puts(&conv, "), 0))");
        }
        else {
          buf_printf(&conv, "sp_poly_to_s(sp_box_obj(");
          EMIT_IV(); buf_printf(&conv, ", %d))", cid2);
        }
      }
      else if (t == TY_UNKNOWN && nt_kind(nt, expr) == NK_CallNode && call_names_only_void_methods(c, expr)) {
        /* a call on a method that answers nothing, a C void function (one
           whose value is a call on a constant defined nowhere, which raises
           NameError when it runs): evaluated for its effect, and read as
           nil is, the empty string */
        buf_puts(&conv, "((void)(");
        EMIT_IV(); buf_puts(&conv, "), sp_str_empty)");
      }
      else if (t == TY_UNKNOWN) {
        /* An untyped value (e.g. a method resolved only through an included
           module) is already emitted as a boxed sp_RbVal, so stringify it the
           same way as a poly value rather than rejecting the interpolation. */
        buf_puts(&conv, "sp_poly_to_s(");
        EMIT_IV(); buf_puts(&conv, ")");
      }
      else {
        free(conv.p); free(lits.p); free(lits_raw.p); free(decls.p); free(late.p); free(wp); free(flat);
        g_pre = outer_pre;
        unsupported(c, pid, "interpolation value");
      }
      iv_done:
      free(iv_pre);
      #undef EMIT_IV
      /* Pre-evaluate into an ordered temp. A dynamic part's string is rooted
         (its bytes are copied after later parts may allocate, and the final
         allocation itself can collect); bounded scalars need none.
         Collected into `decls` and emitted as a leading sequence of a
         statement-expression below -- NOT into g_pre, since emit_interp may
         run while g_pre holds a half-written enclosing statement.
         The length is the BYTE length. It used to be strlen, on the reason
         that a string value can be a foreign C literal with no sp_str_hdr
         and no marker byte (lib raise messages, class names, "" fallbacks)
         -- but strlen stops at an embedded NUL, so `"#{bytes}"` silently
         dropped everything past the first one, and interpolation is how a
         program assembles bytes (#4632). sp_str_byte_len answers strlen for
         exactly those foreign strings: it reads the marker byte first and
         only trusts a header behind one of the five it knows. That is the
         same test every other binary-safe path here makes (the write and
         puts operands, String#==, the formatter's %s). */
      int tv2 = ++g_tmp;
      if (wkind == WK_INT) {
        buf_printf(&decls, "sp_int _t%d = %s; ", tv2, conv.p ? conv.p : "0");
        fixed_cap += 21;  /* SP_W_INT_MAX: -9223372036854775808 */
      }
      else if (wkind == WK_BOOL) {
        buf_printf(&decls, "sp_bool _t%d = %s; ", tv2, conv.p ? conv.p : "0");
        fixed_cap += 5;
      }
      else if (wkind == WK_NIL) {
        buf_printf(&decls, "(void)(%s); ", conv.p ? conv.p : "0");
        tv2 = -1;
      }
      else if (held_string) {
        int th = ++g_tmp;
        emit_root_ptr(&decls, "sp_String", th, conv.p, " ");
        interp_read_held_bytes(&late, tv2, th);
      }
      else {
        buf_printf(&decls, "const char *_t%d = %s; SP_GC_ROOT(_t%d); size_t _l%d = sp_str_byte_len(_t%d); ",
                   tv2, conv.p ? conv.p : "sp_str_empty", tv2, tv2, tv2);
      }
      free(conv.p);
      wp[nwp].kind = wkind; wp[nwp].tmp = tv2;
      wp[nwp].plain = wkind == WK_INT && int_value_plain(c, expr);   /* never nil (#7612) */
      wp[nwp].neutral = neutral;
      wp[nwp].lit_off = 0; wp[nwp].lit_esc_len = 0; wp[nwp].lit_len = 0;
      nwp++;
      ndyn_or_scalar++;
    }
    else {
      free(lits.p); free(lits_raw.p); free(decls.p); free(late.p); free(wp); free(flat);
      g_pre = outer_pre;
      unsupported(c, pid, "interpolation part");
    }
  }
  buf_drain_to(&late, &decls);
  g_pre = outer_pre;
  pl->wp = wp; pl->nwp = nwp; pl->ndyn_or_scalar = ndyn_or_scalar;
  pl->lits = lits; pl->decls = decls; pl->fixed_cap = fixed_cap; pl->flat = flat;
  pl->lits_hash = fzl_raw_hash(lits_raw.p ? lits_raw.p : "", lits_raw.len, &pl->lits_ascii7);
  free(lits_raw.p);
  pl->single_expression = n == 1 && nt_kind(nt, parts[0]) == NK_EmbeddedStatementsNode;
}

static void interp_emit_cap(Buf *b, const InterpPlan *pl) {
  buf_printf(b, "%ldUL", pl->fixed_cap);
  for (int k = 0; k < pl->nwp; k++)
    if (pl->wp[k].kind == WK_DYN || pl->wp[k].kind == WK_COMPLETED || pl->wp[k].kind == WK_REPEAT)
      buf_printf(b, " + _l%d", pl->wp[k].tmp);
}

static int interp_emit_parts(Buf *b, const InterpPlan *pl, const InterpPlan *tail, int rid, int wpid) {
  const WPart *wp = pl->wp;
  int nwp = pl->nwp;
  Buf lits = pl->lits;

  /* The result's encoding, part by part as CRuby picks it: the first part's,
     taken over by a later part's high bytes (sp_str_enc_step). Only a String
     part can be binary; without one the result is UTF-8. */
  int eid = -1;
  for (int k = 0; k < nwp && eid < 0; k++)
    if (wp[k].kind == WK_DYN || wp[k].kind == WK_COMPLETED || wp[k].kind == WK_REPEAT || wp[k].kind == WK_SEGMENT)
      eid = ++g_tmp;
  /* A leading literal sets the initial encoding. A literal consisting of
     one interpolation has an implicit empty literal as its first part. */
  int lead = -1;
  for (int k = 0; k < nwp && lead < 0; k++)
    if (wp[k].kind == WK_DYN || wp[k].kind == WK_COMPLETED || wp[k].kind == WK_REPEAT ||
        wp[k].kind == WK_SEGMENT || wp[k].kind == WK_LIT) {
      if (wp[k].kind == WK_LIT && wp[k].lit_len == 0) continue;
      lead = k;
    }
  int lead_lit = lead >= 0 && wp[lead].kind == WK_LIT;
  if (eid >= 0) buf_printf(b, "int _e%d = %d; ", eid, lead_lit || pl->single_expression ? 0 : -1);
  for (int k = 0; k < nwp; k++) {
    if (eid >= 0 && wp[k].kind == WK_LIT && wp[k].lit_len > 0 && !(lead_lit && k == lead))
      buf_printf(b, "_e%d = sp_str_enc_step_i(_e%d, _t%d, (size_t)(_t%d - _t%d), \"%.*s\", %ld, 0); ",
                 eid, eid, rid, wpid, rid, wp[k].lit_esc_len, (lits.p ? lits.p : "") + wp[k].lit_off,
                 wp[k].lit_len);
    else if (eid >= 0 && (wp[k].kind == WK_DYN || wp[k].kind == WK_COMPLETED || wp[k].kind == WK_REPEAT)) {
      if (wp[k].neutral >= 0) buf_printf(b, "if (!_t%d) ", wp[k].neutral);
      int t = wp[k].tmp;
      buf_printf(b, "_e%d = sp_str_enc_step_i(_e%d, _t%d, (size_t)(_t%d - _t%d), _t%d, ",
                 eid, eid, rid, wpid, rid, t);
      if (wp[k].kind == WK_REPEAT) buf_printf(b, "_l%d ? _u%d : 0, ", t, t);
      else buf_printf(b, "_l%d, ", t);
      if (wp[k].kind == WK_COMPLETED) buf_printf(b, "_bin%d); ", wp[k].tmp);
      else buf_printf(b, "sp_str_is_binary(_t%d)); ", wp[k].tmp);
    }
    switch (wp[k].kind) {
      case WK_REPEAT:
        buf_printf(b, "_t%d = sp_str_repeat_write(_t%d, _t%d, _u%d, _l%d); ",
                   wpid, wpid, wp[k].tmp, wp[k].tmp, wp[k].tmp);
        break;
      case WK_LIT:
        if (wp[k].lit_len > 0)
          buf_printf(b, "memcpy(_t%d, \"%.*s\", %ld); _t%d += %ld; ",
                     wpid, wp[k].lit_esc_len, (lits.p ? lits.p : "") + wp[k].lit_off,
                     wp[k].lit_len, wpid, wp[k].lit_len);
        break;
      case WK_INT:
        buf_printf(b, "_t%d = %s(_t%d, _t%d); ", wpid, wp[k].plain ? "sp_w_int_plain" : "sp_w_int", wpid, wp[k].tmp);
        break;
      case WK_BOOL:
        buf_printf(b, "_t%d = sp_w_bool(_t%d, _t%d); ", wpid, wpid, wp[k].tmp);
        break;
      case WK_NIL:
        break;
      case WK_SEGMENT: {
        int segment = ++g_tmp;
        buf_printf(b, "char *_t%d = _t%d; ", segment, wpid);
        int enc = interp_emit_parts(b, tail, NULL, segment, wpid);
        buf_printf(b, "_e%d = sp_str_enc_step_i(_e%d, _t%d, (size_t)(_t%d - _t%d), _t%d, (size_t)(_t%d - _t%d), ",
                   eid, eid, rid, segment, rid, segment, wpid, segment);
        if (enc < 0) buf_puts(b, "0); ");
        else buf_printf(b, "_e%d == 1); ", enc);
        break;
      }
      default:
        buf_printf(b, "memcpy(_t%d, _t%d, _l%d); _t%d += _l%d; ",
                   wpid, wp[k].tmp, wp[k].tmp, wpid, wp[k].tmp);
        break;
    }
  }
  return eid;
}

/* Finish the left segment in a counted buffer before running the right
   segment. These bytes do not leave the interpolation. Small segments
   fit in the enclosing expression's stack storage. Larger ones keep
   a rooted allocation through the rest of the expression. */
static int interp_emit_completed(Compiler *c, int id, Buf *b) {
  InterpPlan segment = {0};
  interp_plan(c, id, &segment, -1, 1);
  int start = ++g_tmp, cursor = ++g_tmp;
  buf_printf(b, "char _small%d[128], *_heap%d = NULL; SP_GC_ROOT(_heap%d); ", start, start, start);
  buf_printf(b, "char *_t%d; size_t _l%d; int _bin%d; { ", start, start, start);
  if (segment.decls.p) buf_puts(b, segment.decls.p);
  buf_printf(b, "size_t _cap%d = ", start);
  interp_emit_cap(b, &segment);
  buf_printf(b, "; _heap%d = _cap%d < sizeof _small%d ? NULL : sp_str_alloc_raw(_cap%d + 1); ",
             start, start, start, start);
  buf_printf(b, "_t%d = _heap%d ? _heap%d : _small%d; ", start, start, start, start);
  buf_printf(b, "char *_t%d = _t%d; ", cursor, start);
  int encoding = interp_emit_parts(b, &segment, NULL, start, cursor);
  buf_printf(b, "_l%d = (size_t)(_t%d - _t%d); _bin%d = ",
             start, cursor, start, start);
  if (encoding >= 0) buf_printf(b, "_e%d == 1; ", encoding);
  else buf_puts(b, "0; ");
  buf_printf(b, "if (_heap%d) { *_t%d = 0; sp_str_set_len(_heap%d, _l%d); } } ",
             start, cursor, start, start);
  interp_plan_free(&segment);
  return start;
}

/* Intern the same folded literal for both byte and handle destinations. */
static int interp_frozen_id(const InterpPlan *pl) {
  Buf e = {0};
  size_t raw = 0;
  for (int k = 0; k < pl->nwp; k++) {
    const WPart *w = &pl->wp[k];
    raw += (size_t)w->lit_len;
    buf_printf(&e, "%.*s", w->lit_esc_len, (pl->lits.p ? pl->lits.p : "") + w->lit_off);
  }
  int id = fzl_intern(e.p, e.len, raw, pl->lits_hash, pl->lits_ascii7);
  free(e.p);
  return id;
}

/* Only the literal itself can bypass evaluation. A sequence ending in a
   frozen literal must still run the statements preceding it. */
int frozen_literal_id(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  v = nt_paren_single(nt, v);
  NodeKind k = nt_kind(nt, v);
  int id;
  if (k == NK_InterpolatedStringNode && repr_frozen_literal(c, v)) {
    InterpPlan pl = {0};
    interp_plan(c, v, &pl, -1, 1);
    id = interp_frozen_id(&pl);
    interp_plan_free(&pl);
  }
  else if ((k == NK_StringNode || k == NK_SourceFileNode) && nt_int(nt, v, "fzl", 0)) {
    const char *s = nt_str(nt, v, "content");
    char mapped[SP_OUT_PATH_MAX];
    if (k == NK_SourceFileNode) s = codegen_out_path(s, mapped, sizeof mapped);
    size_t len = !s ? 0 : k == NK_StringNode ? nt_str_len(nt, v, "content") : strlen(s);
    id = fzl_intern_raw(s ? s : "", len);
  }
  else return -1;
  return id;
}
int emit_frozen_literal_handle(Compiler *c, int v, Buf *b) {
  int id = frozen_literal_id(c, v);
  if (id < 0) return 0;
  emit_frozen_literal_object(b, id);
  return 1;
}

void emit_interp(Compiler *c, int id, Buf *b) {
  /* The left segment is already complete before the right runs. For a
     pair the right's bytes can go straight into the final allocation.
     Its encoding is decided over those bytes before the two encodings
     are combined. */
  const NodeTable *nt = c->nt;
  int n = 0;
  const int *parts = nt_arr(nt, id, "parts", &n);
  int tail_id = n == 2 && nt_kind(nt, parts[1]) == NK_InterpolatedStringNode &&
                !interp_is_literal_fold(nt, parts[1]) ? parts[1] : -1;
  InterpPlan pl = {0}, tail = {0};
  interp_plan(c, id, &pl, tail_id, 1);
  if (tail_id >= 0) interp_plan(c, tail_id, &tail, -1, 1);
  WPart *wp = pl.wp;
  int nwp = pl.nwp, ndyn_or_scalar = pl.ndyn_or_scalar;
  Buf lits = pl.lits;

  if (ndyn_or_scalar == 0) {
    /* adjacent literals ("a" "b") fold to one literal: frozen per the
       InterpolatedStringNode's own file pragma flag. A frozen fold is the
       same object as the literal of its bytes, with the full static header
       -- the bare "\xf1" prefix promises an sp_str_hdr that would not exist
       (#1749 family). */
    if (nt_int(c->nt, id, "fzl", 0)) {
      emit_frozen_literal_bytes(b, interp_frozen_id(&pl));
    }
    else {
      buf_puts(b, "(&(\"\\xff\" \"");
      for (int k = 0; k < nwp; k++)
        buf_printf(b, "%.*s", wp[k].lit_esc_len, (lits.p ? lits.p : "") + wp[k].lit_off);
      buf_puts(b, "\")[1])");
    }
    interp_plan_free(&pl);
    return;
  }

  int rid = ++g_tmp, wpid = ++g_tmp;
  buf_printf(b, "({ %s%s", pl.decls.p ? pl.decls.p : "", tail.decls.p ? tail.decls.p : "");
  buf_printf(b, "size_t _cap%d = ", rid);
  interp_emit_cap(b, &pl);
  if (tail_id >= 0) {
    buf_puts(b, " + ");
    interp_emit_cap(b, &tail);
  }
  buf_puts(b, "; ");
  buf_printf(b, "char *_t%d = sp_str_alloc_raw(_cap%d + 1); ", rid, rid);
  buf_printf(b, "char *_t%d = _t%d; ", wpid, rid);
  int eid = interp_emit_parts(b, &pl, tail_id >= 0 ? &tail : NULL, rid, wpid);
  buf_printf(b, "*_t%d = 0; sp_str_set_len(_t%d, (size_t)(_t%d - _t%d)); ", wpid, rid, wpid, rid);
  if (eid >= 0) buf_printf(b, "if (_e%d == 1) sp_str_mark_binary(_t%d); ", eid, rid);
  buf_printf(b, "(const char *)_t%d; })", rid);
  interp_plan_free(&pl);
  interp_plan_free(&tail);
}

/* `s << "lit #{x} lit"`: the interpolation's parts appended to `s` one by
   one, with no intermediate string. The value form above builds the whole
   string in a fresh buffer and the append then copies it again into `s`; a
   template that appends a page-sized interpolation copied the page once per
   nesting level (campfire's room page moved seven times its size through
   memmove per request). The parts are pre-evaluated into rooted temps first,
   in order, exactly as the value form does, so every side effect and every
   raise happens before the first byte lands in `s`; a part that aliases `s`
   itself (`s << "#{s}"`) is appended by the length taken at evaluation, so an
   earlier append growing `s` in place cannot change what it contributes.
   `open`/`close` bracket each part's append statement: open(receiver text)
   ... part ... close; a NULL length-taking variant is spelled by the caller
   through `open_n`/`close_n` when it has one. Answers 0 when the plan has no
   dynamic part (a literal fold, left to the plain path). */
int emit_interp_append(Compiler *c, int id, const char *open, const char *open_n, Buf *b, int indent) {
  if (interp_has_segments(c->nt, id)) return 0;
  InterpPlan pl; memset(&pl, 0, sizeof pl);
  interp_plan(c, id, &pl, -1, 0);
  if (pl.ndyn_or_scalar == 0) { interp_plan_free(&pl); return 0; }
  emit_indent(b, indent);
  buf_printf(b, "{ %s\n", pl.decls.p ? pl.decls.p : "");
  for (int k = 0; k < pl.nwp; k++) {
    WPart *w = &pl.wp[k];
    if (w->kind == WK_NIL) continue;
    if (w->kind == WK_LIT && w->lit_len == 0) continue;
    emit_indent(b, indent + 1);
    switch (w->kind) {
      case WK_LIT:
        buf_printf(b, "%s(&(\"\\xff\" \"%.*s\")[1]), %ldUL);\n", open_n,
                   w->lit_esc_len, (pl.lits.p ? pl.lits.p : "") + w->lit_off, w->lit_len);
        break;
      case WK_INT: {
        /* the digits go through a stack buffer into the length-taking
           append: sp_int_to_s allocated a String per part only for the
           append to copy it. The byte in front of the digits is a 0, the
           marker no heap String has, so a root the append puts on them
           (SP_GC_ROOT_STR) reads them as foreign memory. A WK_INT part is a
           plain Integer (a nullable one is converted by sp_int_opt_to_s). */
        int dg = ++g_tmp;
        buf_printf(b, "{ char _d%d[24]; _d%d[0] = 0; %s_d%d + 1, (size_t)(sp_w_int(_d%d + 1, _t%d) - (_d%d + 1))); }\n",
                   dg, dg, open_n, dg, dg, w->tmp, dg);
        break;
      }
      case WK_BOOL:
        buf_printf(b, "%s_t%d ? SPL(\"true\") : SPL(\"false\"));\n", open, w->tmp);
        break;
      default:
        buf_printf(b, "%s_t%d, _l%d);\n", open_n, w->tmp, w->tmp);
        break;
    }
  }
  emit_indent(b, indent); buf_puts(b, "}\n");
  interp_plan_free(&pl);
  return 1;
}

/* ---- expression ---- */

static int fold_int_const_name(Compiler *c, const char *name, long long *out, int depth);

/* a << s for s >= 0, or 0 when the result does not fit in int64. */
static int fold_int_shl(long long a, long long s, long long *out) {
  if (a == 0) { *out = 0; return 1; }
  if (s >= 63) return 0;
  long long r = (long long)((unsigned long long)a << s);
  if ((r >> s) != a) return 0;
  *out = r; return 1;
}

/* Fold a compile-time integer-constant expression to its value: integer
   literals, references to other int-literal constants, and binary integer
   arithmetic over folded operands (no `/`/`%` -- Ruby floor semantics differ
   from C for negatives). Returns 1 + *out on success. */
static int fold_int_node(Compiler *c, int id, long long *out, int depth) {
  if (id < 0 || depth > 16) return 0;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_NONE) return 0;
  if (k == NK_IntegerNode) {
    if (nt_str(nt, id, "bigval")) return 0;  /* out-of-int64 literal: not a foldable int */
    *out = nt_int(nt, id, "value", 0); return 1;
  }
  if (k == NK_ConstantReadNode) return fold_int_const_name(c, nt_str(nt, id, "name"), out, depth + 1);
  if (k == NK_ParenthesesNode) {
    int bd = nt_ref(nt, id, "body"); int n = 0; const int *bb = bd >= 0 ? nt_arr(nt, bd, "body", &n) : NULL;
    return (n == 1) ? fold_int_node(c, bb[0], out, depth + 1) : 0;
  }
  if (k == NK_CallNode) {
    int recv = nt_ref(nt, id, "receiver");
    const char *nm = nt_str(nt, id, "name");
    int args = nt_ref(nt, id, "arguments"); int an = 0;
    const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    if (recv < 0 || an != 1 || !nm) return 0;
    long long a, bb2;
    if (!fold_int_node(c, recv, &a, depth + 1) || !fold_int_node(c, av[0], &bb2, depth + 1)) return 0;
    enum { FI_ADD = 1, FI_SUB, FI_MUL, FI_SHL, FI_SHR, FI_AND, FI_OR, FI_XOR };
    static const struct { const char *op; uint8_t kind; } ops[] = {
      {"+", FI_ADD}, {"-", FI_SUB}, {"*", FI_MUL}, {"<<", FI_SHL},
      {">>", FI_SHR}, {"&", FI_AND}, {"|", FI_OR}, {"^", FI_XOR},
    };
    uint8_t ok = 0;
    for (size_t i = 0; i < sizeof(ops) / sizeof(ops[0]); i++)
      if (sp_streq(ops[i].op, nm)) { ok = ops[i].kind; break; }
    /* A result past int64 is not a folded int: Ruby makes it a Bignum, and
       the default --int-overflow raises at run time. Bail and let the
       normal emit do what the mode says instead of folding a wrapped value. */
    switch (ok) {
    case FI_ADD: return !__builtin_add_overflow(a, bb2, out);
    case FI_SUB: return !__builtin_sub_overflow(a, bb2, out);
    case FI_MUL: return !__builtin_mul_overflow(a, bb2, out);
    /* Ruby shifts by a negative count shift the other way; a C shift by a
       negative (or >= width) count is UB. */
    case FI_SHL:
      if (bb2 < 0) { long long s = -bb2; *out = s >= 64 ? (a < 0 ? -1 : 0) : (a >> s); return 1; }
      return fold_int_shl(a, bb2, out);
    case FI_SHR:
      if (bb2 < 0) return bb2 > -64 && fold_int_shl(a, -bb2, out);
      *out = bb2 >= 64 ? (a < 0 ? -1 : 0) : (a >> bb2); return 1;
    case FI_AND: *out = a & bb2; return 1;
    case FI_OR:  *out = a | bb2; return 1;
    case FI_XOR: *out = a ^ bb2; return 1;
    default: return 0;
    }
  }
  return 0;
}

static int fold_int_const_name(Compiler *c, const char *name, long long *out, int depth) {
  if (!name || depth > 16) return 0;
  int wnode = -1;
  for (int i = 0; i < c->nt->count; i++) {
    const char *t = nt_type(c->nt, i);
    NodeKind k = nt_kind(c->nt, i);
    if (!t) continue;
    /* a compound/or/and write mutates the constant slot at runtime -> not a
       stable compile-time value, don't fold. */
    if (k == NK_ConstantOperatorWriteNode || k == NK_ConstantOrWriteNode ||
        k == NK_ConstantAndWriteNode) {
      const char *n = nt_str(c->nt, i, "name");
      if (n && sp_streq(n, name)) return 0;
      continue;
    }
    if (k != NK_ConstantWriteNode) continue;
    const char *n = nt_str(c->nt, i, "name");
    if (!n || !sp_streq(n, name)) continue;
    if (wnode >= 0) return 0;   /* reassigned -> not a stable constant */
    wnode = i;
  }
  if (wnode < 0) return 0;
  return fold_int_node(c, nt_ref(c->nt, wnode, "value"), out, depth);
}

/* Is the divisor node a constant other than 0, which no Integer#/ or #% by
   it can raise for (emit_int_divmod_open keeps no frame for it)? */
int int_divisor_nonzero_const(Compiler *c, int node) {
  long long v;
  return fold_int_node(c, node, &v, 0) && v != 0;
}
/* Emit an integer divisor operand, substituting a compile-time-constant
   value with its literal so the C compiler can strength-reduce `/`/`%` by
   a constant. Falls back to the normal expression emit otherwise. Folding
   is restricted to divisor positions: literalizing arbitrary constants
   (e.g. loop bounds in optcarrot) regresses layout-sensitive hot loops. */
void emit_int_divisor(Compiler *c, int node, Buf *b) {
  long long v;
  if (fold_int_node(c, node, &v, 0)) { emit_int_lit(b, v); return; }
  /* The callers hand this straight to sp_imod, whose divisor is an sp_int.
     A boxed operand is an sp_RbVal struct, so emitting it raw did not
     produce a wrong number -- it produced C that does not compile, and
     `17.modulo(x)` stopped building the moment x was boxed. The strict
     conversion is the one the sibling arms use for the same position
     (Integer#remainder reaches sp_iremainder through it), so a boxed value
     that is not an integer raises CRuby's TypeError rather than being read
     as one. */
  if (repr_of(c, node).kind == RK_BOXED) {
    buf_puts(b, "sp_poly_arg_int_chk("); emit_expr(c, node, b); buf_puts(b, ")");
    return;
  }
  /* a divisor that may be nil raises the coercion TypeError, as the other
     operators' right operand does, not a plain argument's conversion one */
  if (emit_int_opnd_maybe_nil(c, node, 0, b)) return;
  emit_expr(c, node, b);
}


/* Does the value of r end in a jump that leaves (vp_value_jump: `next`,
   `(n += 1; next)`, `(break 7)`): a rescue modifier's fallback that leaves
   before x is written in `x = expr rescue fallback`, a conditional's arm
   that leaves before the conditional answers. The placeholder its
   expression form ends in is no value of the slot's type. A `next` that is
   the block's value (`map { |s| Integer(s) rescue next 0 }`,
   next_is_block_value) is not a jump here: the expression emitter answers
   it as its value, which is the modifier's or the arm's, and so the
   block's. Answers the jump, or -1. */
static int value_jump_away(Compiler *c, int r) {
  int j = vp_value_jump(c->nt, r);
  return j >= 0 && !(nt_kind(c->nt, j) == NK_NextNode && next_is_block_value(c, j)) ? j : -1;
}
/* The value a jump's expression form ends in (emit_next_expr; the break and
   return arm of emit_expr_node): never reached, at the jump's own type, a placeholder
   for the C type of the expression. */
static const char *jump_placeholder(Compiler *c, int j) {
  const NodeTable *nt = c->nt;
  const char *dv = NULL;
  /* (a bare `return` has no value of its own to type the slot by) */
  if (nt_kind(nt, j) == NK_ReturnNode && nt_ref(nt, j, "arguments") < 0) dv = "sp_box_nil()";
  else if (nt_kind(nt, j) == NK_BreakNode || nt_kind(nt, j) == NK_ReturnNode) {
    TyKind bt = repr_as_ty(c, j);
    dv = repr_of(c, j).kind == RK_BOXED || bt == TY_POLY ? "sp_box_nil()" : default_value_from_compiler(c, bt);
  }
  else if (nt_kind(nt, j) == NK_NextNode) {
    int nvc; nt_call_args(nt, j, &nvc);
    dv = nvc == 0 ? "sp_box_nil()" : default_value_from_compiler(c, repr_as_ty(c, j));
  }
  return dv ? dv : "0";
}
/* Kernel's raise, throw, exit or abort never reaches the branch result. Its
   C form may be void or boxed (a throw's is a boxed nil); the result slot has
   its own representation. */
static int node_diverges(Compiler *c, int nd) {
  return nd >= 0 && cplan_diverges(c, nd, g_cg.self.ie_class_id, g_cg.self.emitting_class_id);
}

/* One arm of a value-position if/unless: box a concrete arm into a poly
   result, and give empty []/{} literals the result's container type. */
/* An arm already rendered as TEXT, carried into a BIGINT result temp. The
   poly cases beside each call box; this one wraps, because the temp is an
   sp_Bigint * and a plain Integer arm is otherwise assigned into it as a
   pointer -- the same defect #4794 fixed for the arms that go through
   emit_ternary_arm, in the paths that do not. Answers 1 when it emitted. */
static int emit_arm_text_as_bigint(TyKind res, TyKind at, const char *txt, Buf *out) {
  if (res != TY_BIGINT || at == TY_BIGINT) return 0;
  buf_printf(out, "%s(%s)", at == TY_POLY ? "sp_poly_as_bigint" : "sp_bigint_new_int",
             txt && txt[0] ? txt : "0");
  return 1;
}
/* A comma expression ending in NULL is a void pointer in C. Give the
   conditional its result type so a field can be read directly from it. */
static void emit_arm_default(Compiler *c, TyKind res, const char *expr, const char *value, Buf *b) {
  buf_printf(b, "(%s, ", expr);
  if (value && sp_streq(value, "NULL")) {
    const char *cn = c_bytes_type_name(res);
    if (ty_is_object(res) && !comp_ty_value_obj(c, res)) {
      buf_puts(b, "("); emit_ctype(c, res, b); buf_puts(b, ")");
    } else if (cn && strchr(cn, '*')) buf_printf(b, "(%s)", cn);
  }
  buf_printf(b, "%s)", value);
}

static void emit_ternary_arm_o(Compiler *c, int nd, TyKind res, int res_o, Buf *b);
static int untyped_boxed_call(Compiler *c, int node);
static void emit_ternary_arm(Compiler *c, int nd, TyKind res, Buf *b) {
  emit_ternary_arm_o(c, nd, res, 0, b);
}
/* The value an arm that gives none (a raise, a throw, a return) leaves the
   result: its nil. A pointer's NULL is spelled at the result's type: after a
   comma or as a statement expression's value it is no null pointer constant,
   and beside an object arm it made the whole `?:` a `void *`
   (`(a[0] || throw(:x)).v`). */
static void emit_arm_no_value(Compiler *c, TyKind res, int res_o, Buf *b) {
  const char *nv = res_o && oint_kind(res) ? oint_nil(res) : raise_tail_value_c(c, res);
  if (!sp_streq(nv, "NULL") || (!ty_is_object(res) && !c_type_name(res))) { buf_puts(b, nv); return; }
  buf_puts(b, "(");
  emit_ctype(c, res, b);
  buf_puts(b, ")NULL");
}
/* `res_o`: the result slot is an sp_oint / sp_ofloat (cond_res_oint): the
   arm is its oint form, a nil arm its nil */
static void emit_ternary_arm_o(Compiler *c, int nd, TyKind res, int res_o, Buf *b) {
  const NodeTable *nt = c->nt;
  /* The call can start with cause or message setup before the actual raise;
     a throw or exit is read from the call, not from its text. */
  if (node_diverges(c, nt_paren_single(nt, nd))) {
    buf_puts(b, "((void)(");
    emit_expr_for_effect(c, nd, b);
    buf_puts(b, "), ");
    emit_arm_no_value(c, res, res_o, b);
    buf_puts(b, ")");
    return;
  }
  /* A return or a redo as an arm gives no value either: it is written as
     the statement it is, and the slot takes the value a raise arm leaves
     it (`if c then p e else return e end` as a block's value). A next has
     its own expression form. */
  { NodeKind jk = nt_kind(nt, nt_paren_single(nt, nd));
    if (jk == NK_ReturnNode || jk == NK_RedoNode) {
      buf_puts(b, "({ ");
      emit_stmt(c, nt_paren_single(nt, nd), b, 0);
      buf_puts(b, " ");
      emit_arm_no_value(c, res, res_o, b);
      buf_puts(b, "; })");
      return;
    } }
  if (node_is_empty_container(c, nd)) nd = nt_paren_single(c->nt, nd);   /* `([])` is `[]` */
  NodeKind bk = nt_kind(nt, nd);
  if (res_o && oint_kind(res)) { emit_oint_expr(c, nd, res, b); return; }
  if (res == TY_POLY && repr_of(c, nd).kind != RK_BOXED) { emit_boxed(c, nd, b); return; }
  /* A byte-valued conditional reads a handle arm through its byte face: the
     face macro, which reads a handle and keeps bytes, since an arm the
     representation holds as a handle may render as bytes (a format call, an
     interpolation, each a fresh String): sp_strbuf_read of those did not
     compile. sp_strface_bc_bytes where the read is held across a block the
     program runs, as str_read_face reads one. */
  /* An arm with no C VALUE cannot sit in a C conditional beside a typed
     sibling: a method whose body is `nil` compiles to a void function, and
     `a && a.analyze` put that call straight into one arm of `? :` whose other
     arm is an sp_Att *. Sequence the call and produce the sibling type's nil
     -- NULL for a pointer, which IS nil there -- the same shape as the raise
     coercion below. The poly arm above already handles it by boxing, which is
     why only a TYPED sibling ever saw this (#4163). */
  /* (so has a yield that hands no value at this site, yield_hands_no_value,
     whatever its type) */
  /* (so has a call of a method that never returns, `throw` or `exit` at its
     end: emit_reading_no_value reads it as a String's nil, whatever the
     sibling is) */
  { TyKind at = repr_as_ty(c, nd);
    int nd1 = nt_paren_single(nt, nd);
    int no_val = nd1 >= 0 && nt_kind(nt, nd1) == NK_CallNode && call_answers_no_value(c, nd1) &&
                 (at == TY_STRING || at == TY_UNKNOWN) && res != TY_STRING;
    if ((ty_is_nil_or_void(at) || no_val || yield_hands_no_value(c, nd)) && !ty_is_untyped(res) &&
        !ty_is_nil_or_void(res)) {
      Buf ab; memset(&ab, 0, sizeof ab);
      emit_expr_for_effect(c, nd, &ab);
      const char *nv = nil_value(res);
      if (!nv) nv = default_value_from_compiler(c, res);
      if (!nv) nv = "0";
      /* (one representation: a String arm's nil is typed bytes; an untyped
         NULL made the conditional a void *, which the face macros read as
         the handle) */
      if (res == TY_STRING) nv = "((const char *)0)";
      /* a bare `nil` arm emits nothing at all; only a call needs sequencing */
      if (ab.p && ab.p[0]) emit_arm_default(c, res, ab.p, nv, b);
      else buf_puts(b, nv);
      free(ab.p);
      return;
    }
  }
  /* A BIGINT result with an arm that is not one. The arm is a value, not a
     pointer, and C put it straight into the sp_Bigint * slot the sibling arm
     types: `return c ? 9223372036854775808 : 9223372036854775807` returned
     the second literal AS a pointer, and the first read of it segfaulted.
     The C compiler does say so -- `pointer/integer type mismatch in
     conditional expression` -- but the generated TU is built with -Wall off,
     so it is a warning and the build completes.

     The implicit-tail form never showed it: there each branch returns on its
     own and takes the return path's int->bigint wrap. Only an arm sitting in
     a C conditional beside a bigint sibling reaches here. */
  if (res == TY_BIGINT && !repr_of(c, nd).big) {
    emit_bigint_operand_ext(c, nd, b);
    return;
  }
  if ((ty_is_array(res) || ty_is_hash(res)) && bk == NK_CallNode &&
      repr_of(c, nd).untyped && emit_empty_container_for_slot(c, nd, res, b))
    return;
  if (ty_is_array(res) && bk == NK_ArrayNode) {
    int bn = 0; nt_arr(nt, nd, "elements", &bn);
    if (bn == 0) {
      const char *rk = (res == TY_POLY_ARRAY) ? "Poly" : array_kind(res);
      buf_printf(b, "sp_%sArray_new()", rk ? rk : "Int");
      return;
    }
    emit_expr(c, nd, b);
    return;
  }
  if (ty_is_hash(res) && (nt_is_hash_kind(bk))) {
    int bn = 0; nt_arr(nt, nd, "elements", &bn);
    const char *hc = ty_hash_cname(res);
    if (bn == 0 && hc) { buf_printf(b, "sp_%sHash_new()", hc); return; }
    emit_expr(c, nd, b);
    return;
  }
  {
    Buf ab; memset(&ab, 0, sizeof ab);
    emit_expr(c, nd, &ab);
    int un = nt_value_unwrap(c->nt, nd);
    /* An arm that compiles to a NoMethodError raise (e.g. `u.details` where u is
       unresolvable) evaluates to sp_RbVal but never returns; the sibling arm has
       the concrete result type, so coerce the raise to it -- `(raise, default)`
       -- to keep the C ternary's two arms the same type (#2949). The raise may
       come parenthesized (`(u.details)`) or as a call on a raising receiver,
       `((void)(<raise>), nil)` (`u.a && u.a.b`): both diverge the same way.
       So does an arm that jumps away (value_jump_away: `c ? (break 7) : pr`)
       where its statement expression ends in a placeholder of another C type
       than the result's (jump_placeholder: an int beside a pointer). */
    const char *dv = default_value_from_compiler(c, res);
    int jump = value_jump_away(c, nd);
    if (ab.p && res != TY_POLY && res != TY_UNKNOWN && res != TY_VOID &&
        (text_diverges(ab.p) || (jump >= 0 && dv && !sp_streq(dv, jump_placeholder(c, jump))))) {
      emit_arm_default(c, res, ab.p, dv, b);
    }
    else if (ab.p && repr_as_ty(c, un) == TY_UNKNOWN && !ty_is_untyped(res) &&
             res != TY_VOID && (nt_is_cond_kind(nt_kind(nt, un)) || nt_is_logical_op_kind(nt_kind(nt, un))))
      emit_unbox_text(c, res, ab.p, b);   /* (an untyped if or chain is held boxed, untyped_cond_node) */
    /* a boxed arm in a typed result: a call spliced in place whose method's
       answer is held boxed (a send copy of a builtin in Ruby that two calls
       share), beside a typed sibling or a raise, is unboxed to the result */
    else if (ab.p && repr_of(c, un).kind == RK_BOXED && res != TY_POLY && !ty_is_untyped(res) &&
             res != TY_VOID && (ty_is_array(res) || ty_is_hash(res)))
      emit_unbox_text(c, res, ab.p, b);
    /* ...and so is a call over a boxed receiver the inference left untyped, whose dispatch holds its
       answer boxed (untyped_boxed_call), beside a typed sibling */
    else if (ab.p && untyped_boxed_call(c, un) && res != TY_POLY && !ty_is_untyped(res) && res != TY_VOID &&
             !ty_is_array(res) && !ty_is_hash(res))
      emit_unbox_text(c, res, ab.p, b);
    /* an arm answering an object of a class below the result's: the
       coercion spells the cast C needs */
    else if (ab.p && slot_takes_subclass(c, res, repr_of(c, un).as_ty))
      emit_coerce_text(c, un, repr_of(c, un).as_ty, res, CO_HOLD, ab.p, "a ternary arm's value", b);
    /* a boxed nil standing for a value that is never read (the raise ran in
       the arm's prelude) in a typed result: the slot's own nil, where
       the boxed one does not convert to a C scalar */
    else if (ab.p && sp_streq(ab.p, "sp_box_nil()") && !ty_is_untyped(res) && res != TY_POLY && res != TY_VOID &&
             !(res_o && oint_kind(res)) && (res == TY_INT || res == TY_FLOAT || res == TY_BOOL)) {
      const char *nv = nil_value(res);
      buf_puts(b, nv ? nv : default_value_from_compiler(c, res));
    }
    else buf_puts(b, ab.p ? ab.p : "");
    free(ab.p);
  }
}

/* Effect-free simple read whose re-evaluation is safe (and cheap): gates the
   IndexOperatorWriteNode expression form below, which re-reads receiver and
   key after the mutation. */
static int idx_opw_node_is_cheap(const NodeTable *nt, int node) {
  NodeKind k = nt_kind(nt, node);
  return (k == NK_LocalVariableReadNode ||
               k == NK_InstanceVariableReadNode ||
               k == NK_IntegerNode || k == NK_FloatNode ||
               nt_is_str_or_sym_kind(k));
}

/* Emit a read of recv[key] for the receiver shapes emit_index_op_write
   handles, yielding the slot's static type (which the new infer rule reports
   as the op-write expression's type, so the two always agree). */
static void emit_index_get(Compiler *c, int recv, int key, const IowState *iow, Buf *b) {
  const char *rref = iow ? iow->recv_ref : NULL;
  const char *kref = iow ? iow->key_ref : NULL;
  Repr rr = repr_of(c, recv);
  TyKind rt = rr.as_ty;
  if (ty_is_hash(rt) && ty_hash_cname(rt)) {
    buf_printf(b, "sp_%sHash_get(", ty_hash_cname(rt));
    if (rref) buf_puts(b, rref); else emit_expr(c, recv, b);
    buf_puts(b, ", ");
    /* a key held boxed (hash_opw_okey) was an Integer for the store to take it */
    if (kref && hash_opw_okey(c, key, rt)) buf_printf(b, "sp_poly_hkey_i(%s)", kref);
    else if (kref) buf_puts(b, kref); else emit_hash_key(c, key, rr.key, b);
    buf_puts(b, ")");
    return;
  }
  if (ty_is_array(rt)) {
    const char *k = rr.elem == TY_POLY ? "Poly" : array_kind(rt);
    buf_printf(b, "sp_%sArray_get(", k ? k : "Poly");
    if (rref) buf_puts(b, rref); else emit_expr(c, recv, b);
    buf_puts(b, ", ");
    if (kref) buf_puts(b, kref); else emit_int_expr(c, key, b);
    buf_puts(b, ")");
    return;
  }
  /* TY_POLY receiver: dispatch by key type, mirroring emit_index_op_write */
  TyKind kt = repr_as_ty(c, key);
  if (kt == TY_INT && poly_int_key_boxed(c, key)) kt = TY_POLY;   /* its nil rides boxed */
  /* A receiver proved to hold only a poly array or nil needs none of the
     dispatch: analyze established that for the root elision, and the read is
     hot enough in optcarrot's per-pixel path to be worth spending it on. */
  const char *fn = kt == TY_SYMBOL ? "sp_poly_get_sym" :
                   kt == TY_STRING ? "sp_poly_get_str" :
                   kt == TY_INT    ? (expr_is_arr_or_nil(c, recv) && decide_node(c->nt, recv, "aon-get", NULL)
                                                                  ? "sp_poly_arr_get_aon"
                                                                  : "sp_poly_arr_get_hash")
                                   : "sp_poly_index_poly";
  buf_printf(b, "%s(", fn);
  if (rref) buf_puts(b, rref); else emit_expr(c, recv, b);
  buf_puts(b, ", ");
  if (kref) buf_puts(b, kref);
  else if (kt == TY_SYMBOL || kt == TY_STRING) emit_expr(c, key, b);
  else if (kt == TY_INT) emit_int_expr(c, key, b);
  else emit_boxed(c, key, b);
  buf_puts(b, ")");
}

/* `h[k] ||= v` stores when the slot is nil or false, `&&=` when it is not, and
   that test has to be spelled per slot type. An Integer slot's nil rides beside
   the value (sp_oint), so the test reads its nil flag. A plain `!x` both
   skipped the store on an ABSENT key (whose nil was then a nonzero value) and
   overwrote a legitimately stored 0 (which is truthy in Ruby). The
   typed-array branches spell it correctly; the hash branch did not, and it
   is the expression form that is reached when the result is used (#3421). */
void emit_slot_nil_test(Compiler *c, TyKind t, int tmp, int want_nil, Buf *b) {
  const char *n = want_nil ? "" : "!";
  switch (t) {
    /* an Integer or Float temp is its sp_oint */
    case TY_INT: case TY_FLOAT: buf_printf(b, "%s_t%d.nil", n, tmp); return;
    case TY_SYMBOL: buf_printf(b, "%s(_t%d == (sp_sym)-1)", n, tmp); return;
    case TY_POLY:   buf_printf(b, "%ssp_poly_truthy(_t%d)", want_nil ? "!" : "", tmp); return;
    default: break;
  }
  /* bool, string, and every pointer-backed slot: nil and false are both the
     zero value, which is what Ruby treats as falsy here. */
  buf_printf(b, "%s_t%d", want_nil ? "!" : "", tmp);
  (void)c;
}

/* The zero for a result slot of this type. default_value answers NULL for an
   object, which suits a pointer-backed class and not a by-value one, whose C
   representation is a bare struct -- `sp_Frame _t9 = NULL` is not valid C. */
static const char *slot_zero(Compiler *c, TyKind t) {
  if (comp_ty_value_obj(c, t)) return raise_tail_value_c(c, t);
  return default_value_from_compiler(c, t);
}

/* Is `id` somewhere inside the subtree at `root`? */
static int node_in_subtree(const NodeTable *nt, int root, int id) {
  if (root < 0) return 0;
  if (root == id) return 1;
  int ch;
  for (NtChildIter ci = nt_children(nt, root); nt_child_next(nt, &ci, &ch); )
    if (node_in_subtree(nt, ch, id)) return 1;
  return 0;
}

/* A NameError's class and those above it (rescue_chain_catches) */
static const char *const nameerror_above[] = { "NameError", "StandardError", "Exception", "Object", "BasicObject",
                                               "Kernel", NULL };

/* Is this constant reference written inside something that catches the
   NameError it raises? Referencing a missing constant on purpose, behind a
   `rescue NameError`, is how a program probes for one -- ruby/spec does exactly
   that -- and CRuby says nothing about it at any stage. Warning there reports a
   program whose behaviour is already right (#4062). */
static int const_ref_is_rescued(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  for (int b = 0; b < nt->count; b++) {
    NodeKind k = nt_kind(nt, b);
    if (k == NK_BeginNode) {
      int rc = nt_ref(nt, b, "rescue_clause");
      if (rc < 0 || !rescue_chain_catches(c, rc, nameerror_above, 1)) continue;
      if (node_in_subtree(nt, nt_ref(nt, b, "statements"), id)) return 1;
    }
    /* `X rescue fallback` catches StandardError, so it catches this too */
    else if (k == NK_RescueModifierNode &&
             node_in_subtree(nt, nt_ref(nt, b, "expression"), id)) return 1;
  }
  return 0;
}

/* Is this constant reference on the right of a `&&` whose left arm is a
   statically false defined? guard (comp_defined_guard_false)? That arm never
   runs, so the reference never raises: `defined?(::X) && ::X` is how a
   program reads a constant it may not have, as the `? :` form does, which
   folds its dead arm away before it is emitted. */
static int const_ref_is_guarded(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_AndNode, b) {
    if (!comp_defined_guard_false(c, nt_ref(nt, b, "left"))) continue;
    if (node_in_subtree(nt, nt_ref(nt, b, "right"), id)) return 1;
  }
  return 0;
}

/* The constant path AS WRITTEN, for a message someone has to find in their
   source. The `par_nmc` the arms below key on is deliberately the parent's
   LEAF name (the ffi and platform-constant tables are keyed that way), and
   reusing it for the message named `SSL::VERIFY_NONE` where the source said
   `OpenSSL::SSL::VERIFY_NONE`, and `C::D` for `A::B::C::D`. Neither string
   occurs in the program, which is exactly what a reader greps for. Walk the
   parent chain instead.

   A prefix that is not a written constant (`BLOCK::CODE`, where BLOCK holds a
   class) stops the walk: what is left is the written tail, which is still more
   of the path than the leaf pair was. `Object::X` keeps dropping the Object,
   as CRuby does -- Object's constants are the top-level ones (#3976). */
void const_path_written(const NodeTable *nt, int id, char *out, size_t cap) {
  const char *parts[16];
  int n = 0, cur = id;
  while (cur >= 0 && n < 16) {
    const char *t = nt_type(nt, cur);
    NodeKind k = nt_kind(nt, cur);
    const char *nm = t ? nt_str(nt, cur, "name") : NULL;
    /* a leaf renamed to the builtin class it aliases is shown as written */
    if (nm && nt_str(nt, cur, "written_name")) nm = nt_str(nt, cur, "written_name");
    if (!nm || !*nm) break;
    if (k == NK_ConstantPathNode) { parts[n++] = nm; cur = nt_ref(nt, cur, "parent"); }
    else if (k == NK_ConstantReadNode) { parts[n++] = nm; break; }
    else break;
  }
  if (n > 1 && sp_streq(parts[n - 1], "Object")) n--;
  size_t off = 0;
  out[0] = 0;
  for (int i = n - 1; i >= 0; i--) {
    int w = snprintf(out + off, off < cap ? cap - off : 0, "%s%s",
                     i == n - 1 ? "" : "::", parts[i]);
    if (w < 0) break;
    off += (size_t)w;
    if (off >= cap) { out[cap - 1] = 0; break; }
  }
}

/* One build-time warning per constant that the whole program never defines.
   The reference still emits its runtime NameError (CRuby's behaviour, which
   ruby/spec asserts), but the build no longer says nothing at all about a name
   that can never resolve -- a dropped require reads as a runtime engine bug
   otherwise (#3976). Deduplicated by name so a constant read in a loop body
   warns once. */
static void warn_undefined_constant_why(Compiler *c, int id, const char *nm, const char *why);
static void warn_undefined_constant(Compiler *c, int id, const char *nm) {
  warn_undefined_constant_why(c, id, nm, NULL);
}
/* ...with the reason said, where it is neither of the two a read has */
static void warn_undefined_constant_why(Compiler *c, int id, const char *nm, const char *why) {
  static char seen[64][128];
  static int nseen = 0;
  if (!nm || !*nm) return;
  for (int i = 0; i < nseen; i++) if (sp_streq(seen[i], nm)) return;
  if (nseen < 64) { snprintf(seen[nseen], sizeof seen[0], "%s", nm); nseen++; }
  int ln = (int)nt_int(c->nt, id, "node_line", 0);
  int fid = (int)nt_int(c->nt, id, "node_file", 0);
  const char *file = nt_file_path(c->nt, fid);
  if (!file || !*file) file = c->nt->source_file;
  if (!file || !*file) file = "source.rb";
  /* `Point::LIMIT` with LIMIT written at the top level only: defined, but
     not where the path looks (const_path_misses_toplevel) */
  if (!why) why = const_path_misses_toplevel(c, id)
    ? "only the top level defines it, which a path through a class or module does not reach"
    : "defined nowhere in the program";
  if (ln > 0)
    fprintf(stderr, "spinel: %s:%d: warning: uninitialized constant %s: %s (raises NameError when reached)\n",
            file, ln, nm, why);
  else
    fprintf(stderr, "spinel: warning: uninitialized constant %s: %s (raises NameError when reached)\n", nm, why);
}

/* `recv.attr ||= v` / `&&=` where the reader or the writer is a real `def`.
   The direct-ivar shapes below are a fast path for a generated accessor pair,
   where the ivar IS the attribute; a hand-written reader or writer has to be
   called, and skipping it wrote the ivar and never ran the writer -- silently
   when the ivar happened to share the method's name, and as a C build error
   naming a struct member that does not exist when it did not (#4148).

   CRuby's shape, measured: the receiver is evaluated once, the reader is
   called once, and on the assigning branch the value is the ASSIGNED value --
   not the writer's return and not a re-read (`def v=(x); @v = x * 10; end`
   leaves 70 in the ivar and answers 7). The right-hand side is not evaluated
   at all when the reader's answer decides it.

   Answers 1 when it emitted; 0 leaves the caller's existing shapes alone. */
/* The guarded assignment of an or/and-write, `if (COND) LHS = RHS`, with the
   RHS's setup captured: the statements a composite RHS spills to g_pre (a
   hash literal's fills, a block-taking call's loop) would otherwise run
   ahead of the guard on every evaluation, so `@map ||= { 0 => T.new }` built
   the table each call and threw it away, and a RHS that succeeds once and
   raises afterwards raised where CRuby answered the memo (#4513). The setup
   is spliced inside the conditional. Value form yields the LHS after; the
   statement form ends its line. */
void emit_orw_guard(Compiler *c, int v, TyKind slot, const char *cond, const char *lhs,
                    int value_form, int indent, Buf *b) {
  int boxed = slot == TY_POLY;
  Buf vpre = {0}, vval = {0};
  Buf *saved_pre = g_pre; g_pre = &vpre;
  if (boxed) emit_boxed(c, v, &vval);
  else emit_coerce(c, v, slot, CO_HOLD, "a local variable's `||=` or `&&=`", &vval);
  g_pre = saved_pre;
  if (!value_form) emit_indent(b, indent);
  if (value_form) buf_puts(b, "({ ");
  if (cond) buf_printf(b, "if (%s) { ", cond);
  if (vpre.p) buf_puts(b, vpre.p);
  buf_printf(b, "%s = %s;", lhs, vval.p ? vval.p : (boxed ? "sp_box_nil()" : "0"));
  if (cond) buf_puts(b, " }");
  if (value_form) buf_printf(b, " %s; })", lhs);
  else buf_puts(b, "\n");
  free(vpre.p); free(vval.p);
}

/* The guarded store of `REF ||= v` / `REF &&= v` on a shared-handle String
   slot: the RHS goes in as a handle (an alias by handle, anything else
   freshly wrapped), its setup spliced inside the guard. */
/* What the store of an object's own slot runs first, where the store is taken (the frozen guard `@x = v` takes),
   set by the ivar's value form around the slot's store (emit_ivar_orw_value, the shared-handle forms); NULL for any other slot. */
/* Evaluate a String or boxed RHS before testing whether the object accepts
   the store. The caller has already selected the assigning branch. */
static void emit_conditional_slot_store(const char *ref, const char *value, int fixed, const char *frozen, Buf *b) {
  if (fixed) buf_printf(b, "%s%s;", frozen ? frozen : "", value);
  else if (frozen) {
    int t = ++g_tmp;
    buf_printf(b, "__typeof__(%s) _t%d = %s; %s%s = _t%d;", ref, t, value, frozen, ref, t);
  }
  else buf_printf(b, "%s = %s;", ref, value);
}

void emit_strbuf_orw_guard(Compiler *c, const char *ref, int v, int is_or, const char *frozen, Buf *b) {
  Buf vpre = {0}, vval = {0};
  Buf *saved_pre = g_pre; g_pre = &vpre;
  int fixed = 0;
  if (emit_static_slot_store(c, repr_storage(c, TY_STRING), ref, v, &vval)) fixed = 1;
  else if (strbuf_slot_text(c, v, &vval)) { }
  else if (emit_strbuf_write_handle(c, v, &vval)) { }
  /* Preserve the handle carried by a boxed String. */
  else emit_str_form_handle(c, v, &vval);
  g_pre = saved_pre;
  buf_printf(b, "if (%s%s) { ", is_or ? "!" : "", ref);
  buf_drain_to(&vpre, b);
  emit_conditional_slot_store(ref, vval.p, fixed, frozen, b);
  buf_puts(b, " }");
  free(vval.p);
}

/* A write (through single-statement parentheses) whose slot holds the
   handle handle-backed String representation assigned (repr_write_share), where a
   handle is taken -- a box, a slot that holds a handle: the write under
   the handle mark, whose value is then its slot's handle (each write's
   value form reads the mark), so both hold one String. The value read out
   of the slot, wrapped, forked a copy a later change through the variable
   missed. Answers 0 when `v` is no such write. */
int emit_strbuf_write_handle(Compiler *c, int v, Buf *b) {
  int w = nt_paren_single(c->nt, v);
  if (!repr_write_share(c, w)) return 0;
  /* one a call ran first is the handle emit_arg_temp took then */
  int th = ran_first_handle(v);
  if (th < 0 && w != v) th = ran_first_handle(w);
  if (th >= 0) { buf_printf(b, "_t%d", th); return 1; }
  Repr wr = repr_of(c, w);
  int is_box = wr.kind == RK_BOXED ||
               (nt_kind(c->nt, w) == NK_CallNode && nt_safe_nav(c->nt, w) &&
                ty_is_nil_void_or_unknown(wr.as_ty));
  if (wr.handle && !is_box) { emit_expr(c, w, b); return 1; }
  buf_puts(b, is_box ? "sp_strface_h_box(" : "sp_strface_h_bytes(");
  emit_expr(c, w, b);
  buf_puts(b, ")");
  return 1;
}

static void emit_strbuf_slot_read(int want_handle, const char *sref, Buf *b);

/* `REF ||= v` / `REF &&= v` in value position on a slot that holds the rule's
   handle: the guarded store takes the RHS as a handle, then, for `||=`, a
   class variable's set flag (fcid/fnm, or -1/NULL), and the value is the
   slot's read face. An `&&=` stores only into a slot that holds a String,
   whose flag is already set; flagging it after the guard called an unset class
   variable defined. An ivar's assigned mark (ivar_write_mark, or NULL) is set
   the same way. */
static void emit_strbuf_orw_share_value(Compiler *c, const char *ref, int v, int is_or,
                                        int fcid, const char *fnm, const char *mark, const char *frozen, Buf *b) {
  buf_puts(b, "({ ");
  emit_strbuf_orw_guard(c, ref, v, is_or, frozen, b);
  buf_puts(b, " ");
  if (is_or) emit_cvar_set_flag(c, fcid, fnm, 0, b);
  if (is_or && mark) buf_printf(b, "%s ", mark);
  emit_strbuf_slot_read(0, ref, b);
  buf_puts(b, "; })");
}

/* `REF ||= v` / `REF &&= v` on a typed slot of kind T, as a value: the
   guard tests the slot kind's own nil (NULL for a pointer-backed slot, the
   nil flag or nil byte for an Integer or Float, a sentinel for Symbol) and
   the RHS converts to the slot's kind.
   Shared by an ivar and by a generated attribute read through a typed
   receiver, which had its own partial copy and lost the write (#5428).
   `mark` (or NULL) is the ivar's assigned mark (ivar_set_mark), set after
   an `||=`'s guard: the ivar is assigned whichever way it went. */
/* niltest is the optional slot's nil flag or the field's nil bit.
   A field also carries its class, index and prefix for the bit update. */
void emit_slot_orw_value(Compiler *c, Repr slot, const char *ref, int v, int is_or,
                         const char *niltest, int cid, int iv, const char *pfx, const char *mark, Buf *b) {
  TyKind t = slot.as_ty;
  if (!is_or) mark = NULL;
  /* The RHS is rendered with its setup captured: the statements a composite
     RHS spills to g_pre (a hash literal's fills, a block-taking call's loop)
     would otherwise run unconditionally, ahead of the guard, so
     `@map ||= { 0 => T.new }` built the table on every call and discarded
     it, and a RHS that succeeds once and raises afterwards raised on the
     second call where CRuby answered the memo (#4513). The setup is spliced
     inside the conditional, where it runs only when the assignment is
     taken. The poly arm did this already; every slot kind does now. */
  Buf vpre = {0}, vval = {0};
  const char *cond = NULL;
  char condb[400];
  int unconditional = 0;
  /* A shared-handle string slot takes the RHS as a handle (an alias by
     handle, anything else freshly wrapped), and the expression's value is
     the slot's read face with the handle published, as a plain write's is. */
  if (slot.handle) {
    buf_puts(b, "({ ");
    emit_strbuf_orw_guard(c, ref, v, is_or, g_cg.fn.orw_store_guard, b);
    buf_printf(b, "%s%s ", mark ? " " : "", mark ? mark : "");
    str_read_handle(b, ref);
    buf_puts(b, "; })");
    return;
  }
  int fixed = 0;
  if (t == TY_POLY) {
    Buf *saved_pre = g_pre; g_pre = &vpre;
    fixed = emit_static_slot_store(c, slot, ref, v, &vval);
    if (!fixed) emit_boxed(c, v, &vval);
    g_pre = saved_pre;
    snprintf(condb, sizeof condb, "%ssp_poly_truthy(%s)", is_or ? "!" : "", ref);
    cond = condb;
    if (!vval.p) buf_puts(&vval, "sp_box_nil()");
  }
  else {
    Buf *saved_pre = g_pre; g_pre = &vpre;
    /* an empty `[]`/`{}` takes the slot's variant; its own inferred one
       comes from reads elsewhere, not from this slot (#4111) */
    Repr vr = repr_of(c, v);
    if (t == TY_BIGINT && !vr.big && ty_is_numeric(vr.as_ty)) {
      /* an Integer into a Bignum slot is promoted, as a plain ivar write does */
      if (!emit_bigint_lit(c, v, &vval)) { buf_puts(&vval, "sp_bigint_new_int("); emit_int_expr(c, v, &vval); buf_puts(&vval, ")"); }
    }
    else if (emit_empty_literal_as(c, v, t, &vval)) { }
    /* a typed array into a general Array slot is rebuilt as one, as a plain
       write does */
    else if (emit_array_into_poly_slot(c, t, v, &vval)) { }
    else if (seeded_array_kind_mismatch(t, vr.as_ty))
      emit_array_store_value(c, t, v, &vval);   /* a seed-pinned kind converts */
    /* an Integer or Float slot holding its nil: a field with a bit keeps
       the bit in step, an oint slot takes the oint */
    else if (oint_kind(t) && cid >= 0) emit_ivar_value_nilbit(c, cid, iv, pfx, v, &vval);
    else if (oint_kind(t) && niltest) emit_oint_expr(c, v, t, &vval);
    else emit_coerce(c, v, t, CO_HOLD, "a variable's `||=` or `&&=`", &vval);
    g_pre = saved_pre;
    if (t == TY_BOOL || t == TY_STRING)
      snprintf(condb, sizeof condb, "%s%s", is_or ? "!" : "", ref);
    /* a plain Integer or Float is never nil: `||=` never stores, `&&=` always */
    else if (oint_kind(t) && !niltest)
      snprintf(condb, sizeof condb, "%s", is_or ? "0" : "1");
    else if (oint_kind(t))
      snprintf(condb, sizeof condb, "%s%s", is_or ? "" : "!", niltest);
    else if (t == TY_SYMBOL)   /* nilable symbol: (sp_sym)-1 is the nil sentinel */
      snprintf(condb, sizeof condb, "%s %s= (sp_sym)-1", ref, is_or ? "=" : "!");
    else if (t == TY_CLASS)   /* a Class slot's nil is SP_CLASS_NIL (#5357) */
      snprintf(condb, sizeof condb, "%ssp_class_nil_p(%s)", is_or ? "" : "!", ref);
    /* a pointer-backed slot (object/array/hash/Bignum/fiber/proc/...) reads falsy
       when NULL, so `@x ||= v` is `if (!@x) @x = v` and `@x &&= v` is
       `if (@x) @x = v`. Falling through to a bare read dropped the init when
       this or-write was the RHS of a poly-receiver setter switch (#1447). */
    else if (ty_is_object(t) || ty_is_array(t) || ty_is_hash(t) || t == TY_BIGINT ||
             t == TY_FIBER || t == TY_THREAD || t == TY_QUEUE || t == TY_MUTEX || t == TY_CONDVAR || t == TY_PROC || t == TY_IO ||
             t == TY_MATCHDATA || t == TY_EXCEPTION || t == TY_REGEX) {
      snprintf(condb, sizeof condb, "%s%s", is_or ? "!" : "", ref);
      /* an unresolved-call RHS (`@x ||= recv.map{...}` where recv typed
         poly/unknown) is a raise-all returning sp_RbVal; into a pointer-backed
         slot, keep the raise for effect but yield the slot's typed NULL so the
         assignment compiles -- the raise aborts before the NULL is reached
         (#2457). */
      const char *ivtxt = vval.p ? vval.p : "";
      if (emitted_no_method(ivtxt) ||
          strncmp(ivtxt, "(sp_raise_cls(", 14) == 0) {
        Buf w; memset(&w, 0, sizeof w);
        buf_printf(&w, "(%s, %s)", ivtxt, default_value_from_compiler(c, t));
        free(vval.p); vval = w;
      }
    }
    else if (!is_or) unconditional = 1;
    else { free(vpre.p); free(vval.p); buf_puts(b, ref); return; }
    if (!unconditional) cond = condb;
  }
  if (unconditional) {
    buf_puts(b, "({ ");
    if (vpre.p) buf_puts(b, vpre.p);
    if (g_cg.fn.orw_store_guard) buf_puts(b, g_cg.fn.orw_store_guard);
    buf_printf(b, "%s = %s; %s%s%s; })", ref, vval.p ? vval.p : "", mark ? mark : "", mark ? " " : "", ref);
  }
  else {
    buf_printf(b, "({ if (%s) { ", cond);
    if (vpre.p) buf_puts(b, vpre.p);
    if (t == TY_POLY) emit_conditional_slot_store(ref, vval.p, fixed, g_cg.fn.orw_store_guard, b);
    else {
      if (g_cg.fn.orw_store_guard) buf_puts(b, g_cg.fn.orw_store_guard);
      buf_printf(b, "%s = %s;", ref, vval.p ? vval.p : "");
    }
    buf_printf(b, " } %s%s%s; })", mark ? mark : "", mark ? " " : "", ref);
  }
  free(vpre.p); free(vval.p);
}

/* NoMethodError for a half of an `||=` / `&&=` pair, as an ordinary call
   raises it -- head is the message up to the class name: the receiver
   (recv, of type rt) rides it as NoMethodError#receiver. */
static void emit_orw_raise(Compiler *c, const char *name, const char *head, int cid, TyKind rt,
                           const char *recv, Buf *b) {
  buf_puts(b, "(sp_exc_stage_name("); emit_str_literal(b, name);
  buf_puts(b, "), sp_exc_stage_recv("); emit_boxed_text(c, rt, recv, b);
  buf_puts(b, "), sp_raise_cls(\"NoMethodError\", ");
  if (anon_class_text(c, cid, ty_is_object(rt) ? recv : NULL, head, b)) buf_puts(b, "))");
  else {
    const char *rn = class_ruby_name(c, cid) ? class_ruby_name(c, cid) : c->classes[cid].name;
    buf_printf(b, "(&(\"\\xff\" \"%s%s\")[1])))", head, rn);
  }
}

/* Missing and inaccessible accessors both raise at their call site. */
static void emit_orw_access_error(Compiler *c, int vis, const char *nm, int cid, TyKind rt,
                                  const char *recv, Buf *b) {
  Buf head = {0};
  if (vis == SP_VIS_PUBLIC) buf_printf(&head, "undefined method '%s' for an instance of ", nm);
  else buf_printf(&head, "%s method '%s' called for an instance of ",
                  vis == SP_VIS_PRIVATE ? "private" : "protected", nm);
  emit_orw_raise(c, nm, head.p, cid, rt, recv, b);
  free(head.p);
}

/* Check self only when this half is actually called. Both checks use
   the already evaluated receiver as NoMethodError#receiver. */
static void emit_orw_visibility_guard(Compiler *c, int id, int owner, int cid, TyKind rt,
                                     int tr, const char *attr, int writer, Buf *b) {
  Buf cond = {0};
  char rv[32]; snprintf(rv, sizeof rv, "_t%d", tr);
  if (protected_self_cond(c, id, owner, cid, &cond)) buf_printf(b, "if (%s) ", cond.p);
  char *wn = writer ? setter_name_of(attr) : NULL;
  emit_orw_access_error(c, SP_VIS_PROTECTED, writer ? wn : attr, cid, rt, rv, b);
  buf_puts(b, "; ");
  free(wn);
  free(cond.p);
}

static int emit_call_or_write_via_methods(Compiler *c, int id, int is_or, Buf *b) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  const char *attr = nt_str(nt, id, "name");
  int v = nt_ref(nt, id, "value");
  if (recv < 0 || !attr || v < 0) return 0;
  TyKind rt = repr_as_ty(c, recv);
  if (!ty_is_object(rt)) return 0;
  int cid = ty_object_class(rt);
  int by_value = comp_ty_value_obj(c, rt);
  CplanCondWrite plan;
  if (!cplan_cond_write(c, id, cid, attr, &plan)) return 0;
  int rmi = plan.pair.reader, wmi = plan.pair.writer;
  int rdc = plan.pair.read.def_class, wdc = plan.pair.write.def_class;
  int rvis = plan.read_vis, wvis = plan.write_vis;
  /* a method half takes the class that defines it, an ancestor of the
     receiver's (MethodAttr#block_params= on an AnyMethod) */
  const char *rcn = c->classes[rmi >= 0 && rdc >= 0 ? rdc : cid].c_name;
  const char *wcn = c->classes[wmi >= 0 && wdc >= 0 ? wdc : cid].c_name;
  TyKind want = repr_as_ty(c, id);
  if (ty_is_unknown_or_void(want)) want = TY_POLY;
  if (plan.missing_reader || rvis != SP_VIS_PUBLIC) {
    int trv = ++g_tmp; char rv[32]; snprintf(rv, sizeof rv, "_t%d", trv);
    buf_puts(b, "({ "); emit_ctype(c, rt, b); buf_printf(b, " %s = ", rv); emit_expr(c, recv, b); buf_puts(b, "; ");
    if (!by_value && !recv_never_nil(c, recv)) nil_recv_check(attr, trv, b);
    emit_orw_access_error(c, rvis, attr, cid, rt, rv, b);
    buf_printf(b, "; %s; })", oint_kind(want) && repr_opt_producer(c, id) ? oint_nil(want)
                                                                    : default_value_from_compiler(c, want));
    return 1;
  }
  TyKind rdt = rmi >= 0 ? repr_method_ret_ty(&c->scopes[rmi]) : TY_UNKNOWN;
  int rdt_h = rmi >= 0 && repr_method_ret_is_handle(&c->scopes[rmi]);
  int rnb = -1;   /* a generated reader's ivar that keeps its nil in a nil bit */
  /* A generated reader is the ivar itself, read straight off the struct, so
     the temp takes the ivar's own type. Taking the expression's type put a
     boxed ivar into an sp_int when the def writer had no other call site to
     type its parameter (#4827); the arms below convert to `want`. */
  if (rmi < 0) {
    HolderRef rh;
    int riv = holder_ivar_attr(c, cid, attr, &rh) ? rh.idx : -1;
    TyKind ivt = rh.r.as_ty;
    if (!ty_is_nil_void_or_unknown(ivt)) { rdt = ivt; rdt_h = rh.r.handle; }
    if (riv >= 0 && rdt == ivt && oint_kind(ivt) && ivar_has_nilbit(c, cid, riv)) rnb = riv;
  }
  /* (a reader written out that only answers nil has no value to hold, its
     C function is void: the slot is the poly one, filled with nil) */
  int rnil = rmi >= 0 && (ty_is_nil_or_void(rdt));
  if (ty_is_nil_void_or_unknown(rdt)) rdt = rnil ? TY_POLY : want;
  TyKind vt = repr_as_ty(c, v);
  /* (a TY_UNKNOWN value, such as a call of a method the program defines
     nowhere: emit_unresolved_coerced writes the call's raise for the temp's
     type) */
  int vunk = vt == TY_UNKNOWN;
  /* TY_NIL joins them: emit_ctype spells it `void`, so a literal nil on the
     right declared a void temp. nil is a value here (`u.g ||= nil` is nil in
     CRuby), and the slot that has to hold it is the poly one. */
  if (ty_is_nil_void_or_unknown(vt)) vt = want;
  /* (a TY_UNKNOWN value under a boxed node has the writer parameter's type:
     emit_coerce_text refuses a boxed value for a Float, Symbol or boolean
     parameter) */
  if (vunk && vt == TY_POLY && wmi >= 0 && wvis == SP_VIS_PUBLIC) {
    Scope *ws = &c->scopes[wmi];
    LocalVar *pv = (ws->nparams > 0 && ws->pnames[0]) ? scope_local(ws, ws->pnames[0]) : NULL;
    if (pv && !ty_is_nil_void_or_unknown(pv->type)) vt = pv->type;
  }

  int tr = ++g_tmp, tv = ++g_tmp, tw = ++g_tmp;
  /* a reader written out that answers its nil beside the value: the temp is
     that oint, the test its flag; a plain number reader is never nil */
  int ro = (rmi >= 0 && oint_kind(rdt) && method_ret_is_oint(&c->scopes[rmi])) || rnb >= 0;
  buf_puts(b, "({ ");
  emit_ctype(c, rt, b); buf_printf(b, " _t%d = ", tr); emit_expr(c, recv, b); buf_puts(b, "; ");
  /* a receiver that can be nil raises for the reader first, as CRuby's
     `nil.v ||= 1` does; the reader and the writer take a NULL self */
  if (!by_value && !recv_never_nil(c, recv)) nil_recv_check(attr, tr, b);
  if (!by_value) buf_printf(b, "SP_GC_ROOT(_t%d); ", tr);
  if (plan.read_guard >= 0) emit_orw_visibility_guard(c, id, plan.read_guard, cid, rt, tr, attr, 0, b);
  /* the reader, once */
  if (ro) buf_puts(b, oint_ctype(rdt)); else emit_repr_ctype(c, repr_rendered(c, rdt, rdt_h), b);
  buf_printf(b, " _t%d = ", tv);
  if (rmi >= 0) {
    Buf rb; memset(&rb, 0, sizeof rb);
    buf_puts(&rb, mc_method(c, &c->scopes[rmi]));
    if (by_value) buf_printf(&rb, "(_t%d)", tr);
    else buf_printf(&rb, "((sp_%s *)_t%d)", rcn, tr);
    TyKind got = repr_method_ret_ty(&c->scopes[rmi]);
    int got_h = repr_method_ret_is_handle(&c->scopes[rmi]);
    if (ty_is_unknown_or_void(got)) { got = rdt; got_h = rdt_h; }
    if (rnil && rdt == TY_POLY) buf_printf(b, "(%s, sp_box_nil())", rb.p ? rb.p : "");
    else if (got == rdt && got_h == rdt_h) buf_puts(b, rb.p ? rb.p : "");
    else if (rdt == TY_POLY) emit_boxed_repr(c, repr_rendered(c, got, got_h), rb.p ? rb.p : "", b);
    else emit_unbox_repr(c, repr_rendered(c, rdt, rdt_h), rb.p ? rb.p : "", b);
    free(rb.p);
  }
  /* a number ivar's nil is its nil bit, not the field: read as the oint,
     so `@n = nil` makes `o.n ||= 1` assign */
  else if (rnb >= 0) {
    char pfx[160], bt[200];
    snprintf(pfx, sizeof pfx, "_t%d%s", tr, by_value ? "." : "->");
    ivar_nilbit_test(c, cid, rnb, pfx, bt, sizeof bt);
    buf_printf(b, "((%s){ %siv_%s, %s != 0 })", oint_ctype(rdt), pfx, iv_c(attr), bt);
  }
  else buf_printf(b, "_t%d%siv_%s", tr, by_value ? "." : "->", iv_c(attr));
  buf_puts(b, "; ");
  if (rdt == TY_POLY) buf_printf(b, "SP_GC_ROOT_RBVAL(_t%d); ", tv);
  else if (!is_scalar_ret(rdt) && !comp_ty_value_obj(c, rdt)) buf_printf(b, "SP_GC_ROOT(_t%d); ", tv);
  /* the test, then either the reader's answer or the assignment's value.
     `||=` assigns when the reader is falsy, `&&=` when it is truthy. */
  buf_puts(b, "(");
  if (ro) emit_slot_nil_test(c, rdt, tv, is_or ? 0 : 1, b);
  /* a plain number is never nil: `||=` keeps the reader's value, `&&=` assigns */
  else if (oint_kind(rdt)) buf_puts(b, is_or ? "1" : "0");
  else emit_slot_nil_test(c, rdt, tv, is_or ? 0 : 1, b);
  buf_puts(b, ") ? ");
  /* the expression's own form: the reader's oint where the node answers one
     (`&&=` on a nil attribute is nil), its plain value otherwise */
  int wo = oint_kind(want) && repr_opt_producer(c, id);
  { char sv[48];
    if (ro && !wo) snprintf(sv, sizeof sv, "_t%d.v", tv);
    /* a plain reader under a node that answers the oint: lifted */
    else if (!ro && wo && rdt == want) snprintf(sv, sizeof sv, "%s(_t%d)", oint_of(want), tv);
    else snprintf(sv, sizeof sv, "_t%d", tv);
    /* (a nil-only reader never takes this arm: a value of the node's own type stands in) */
    if (rnil && want != TY_POLY) buf_puts(b, wo ? oint_nil(want) : default_value_from_compiler(c, want));
    /* a boxed answer takes the reader's oint whole: its nil boxes as nil, not 0 */
    else if (ro && !wo && want == TY_POLY && rdt != TY_POLY) buf_printf(b, "%s(_t%d)", oint_box(rdt), tv);
    else if (rdt == want && !rdt_h) buf_puts(b, sv);
    else if (want == TY_POLY) emit_boxed_repr(c, repr_rendered(c, rdt, rdt_h), sv, b);
    /* Read the bytes of the same String. */
    else if (rdt_h && want == TY_STRING) buf_printf(b, "sp_strbuf_read(%s)", sv);
    /* (an object of a class below the node's, through its cast) */
    else if (slot_takes_subclass(c, want, rdt)) emit_coerce_text(c, -1, rdt, want, CO_HOLD, sv, "a reader's value", b);
    /* nil-preserving: the reader can answer nil, and this arm is exactly the
       one taken when it did (`&&=` on a nil attribute). Plain unboxing lands
       on the payload under the tag -- 0 for an int slot, where nil is
       the oint's flag -- so `b.v &&= 7` answered 0 where CRuby answers nil. */
    else emit_unbox_nilable_text(c, want, sv, b);
  }
  buf_puts(b, " : ({ ");
  /* A rejected writer has no argument slot. Run the RHS for its
     effects only, after short-circuiting and before the access error.
     Unwrapping an optional number here would raise on nil. */
  if (plan.missing_writer || wvis != SP_VIS_PUBLIC) {
    Buf pre = {0}, rhs = {0};
    CgPre saved = cg_pre_enter(&pre, 0);
    emit_expr_for_effect(c, v, &rhs);
    cg_pre_leave(saved);
    buf_drain_to(&pre, b);
    buf_printf(b, "(void)(%s); ", rhs.p ? rhs.p : "0");
    free(rhs.p);
    char rv[32]; snprintf(rv, sizeof rv, "_t%d", tr);
    char *wn = setter_name_of(attr);
    emit_orw_access_error(c, wvis, wn, cid, rt, rv, b);
    free(wn);
    buf_printf(b, "; %s; }); })", wo ? oint_nil(want) : default_value_from_compiler(c, want));
    return 1;
  }
  /* An empty container literal has no type of its own: comp_ntype answers
     poly and the emitter picks the concrete container from how the attribute
     is used later, so `_t%d` was declared sp_RbVal and initialized with an
     sp_IntArray * (#4277). Render it into the slot the declaration promises.
     Every other value type answers the same both ways, so this changes only
     the shapes that did not compile. The setup a composite RHS spills to
     g_pre is captured and spliced here, in the branch that assigns, so a
     short-circuited `||=`/`&&=` runs none of it, as emit_slot_orw_value
     does. */
  /* a nilable number on the right of a writer whose parameter can be nil
     stays in its oint form through the call and the answer: unwrapped, a
     nil raised before the writer could take it (`self.n &&= other`) */
  LocalVar *wpv = NULL;
  if (wmi >= 0) {
    Scope *ws = &c->scopes[wmi];
    wpv = (ws->nparams > 0 && ws->pnames[0]) ? scope_local(ws, ws->pnames[0]) : NULL;
  }
  int vo = wpv && slot_is_oint(wpv) && wpv->type == vt && oint_kind(vt) && repr_has_opt(c, v);
  /* A guarded field store has the same nullable representation as a
     plain field store. Carry the bit alongside the held RHS. */
  int field_store = wmi < 0;
  HolderRef wh = { .idx = -1 };
  int wiv = field_store && holder_ivar_attr(c, cid, attr, &wh) ? wh.idx : -1;
  TyKind wivt = wh.r.as_ty;
  int wbit = wiv >= 0 && oint_kind(wivt) && ivar_has_nilbit(c, cid, wiv);
  if (wbit && ivar_value_carries_nil(c, wivt, v)) { vo = 1; vt = wivt; }
  int vt_h = vt == TY_STRING;
  { Buf vpre = {0}, vval = {0};
    Buf *saved_pre = g_pre; g_pre = &vpre;
    if (vo) emit_oint_expr(c, v, vt, &vval);
    else if (vt == TY_POLY && repr_of(c, v).kind != RK_BOXED) emit_boxed(c, v, &vval);
    else if (vunk) emit_unresolved_coerced(c, v, vt, &vval);
    else if (vt_h) emit_strbuf_handle_of(c, v, &vval);
    else emit_expr_face(c, v, vt, &vval);
    g_pre = saved_pre;
    buf_drain_to(&vpre, b);
    if (vo) buf_puts(b, oint_ctype(vt)); else emit_repr_ctype(c, repr_rendered(c, vt, vt_h), b);
    buf_printf(b, " _t%d = %s; ", tw, vval.p ? vval.p : "");
    free(vval.p); }
  if (vt == TY_POLY) buf_printf(b, "SP_GC_ROOT_RBVAL(_t%d); ", tw);
  else if (vt_h || (!is_scalar_ret(vt) && !comp_ty_value_obj(c, vt))) buf_printf(b, "SP_GC_ROOT(_t%d); ", tw);
  if (plan.write_guard >= 0) emit_orw_visibility_guard(c, id, plan.write_guard, cid, rt, tr, attr, 1, b);
  /* an attr writer is the ivar's store, `@x = v`: a frozen receiver refuses it */
  if (field_store) {
    char fobj[64]; snprintf(fobj, sizeof fobj, "((sp_%s *)_t%d)", c->classes[cid].c_name, tr);
    emit_frozen_obj_guard(c, cid, fobj, b);
  }
  buf_puts(b, "(void)(");
  if (wmi >= 0) {
    buf_puts(b, mc_method(c, &c->scopes[wmi]));
    buf_printf(b, "((sp_%s *)_t%d, ", wcn, tr);
    { Scope *ws = &c->scopes[wmi];
      LocalVar *pv = (ws->nparams > 0 && ws->pnames[0]) ? scope_local(ws, ws->pnames[0]) : NULL;
      Repr pvr = pv ? repr_of_slot(c, pv) : (Repr){ .kind = RK_SCALAR, .as_ty = vt };
      TyKind pt = pvr.as_ty;
      char sw[32]; snprintf(sw, sizeof sw, "_t%d", tw);
      /* a writer whose parameter can be nil takes the oint: the plain value
         lifted (`self.count ||= 0` on an Integer? writer) */
      if (vo) buf_puts(b, sw);
      else if (pv && slot_is_oint(pv) && pt == vt && oint_kind(vt)) buf_printf(b, "%s(%s)", oint_of(vt), sw);
      else emit_text_conversion(c, v, repr_rendered(c, vt, vt_h), repr_rendered(c, pt, pvr.handle), CO_HOLD, sw, "a conditional attribute writer's argument", b);
    }
    buf_puts(b, ")");
  }
  else {
    /* the writer is the ivar's store: a boxed field takes the value boxed,
       as a plain attr write does (a reader written out over an
       `attr_accessor`'s writer, `meth.name ||= "unknown"`) */
    int wivt_h = wh.r.handle;
    buf_printf(b, "((sp_%s *)_t%d)->iv_%s = ", c->classes[cid].c_name, tr, iv_c(attr));
    char sw[32]; snprintf(sw, sizeof sw, "_t%d", tw);
    if (wbit) {
      char pfx[32], value[96];
      snprintf(pfx, sizeof pfx, "_t%d->", tr);
      if (vo) snprintf(value, sizeof value, "%s", sw);
      else snprintf(value, sizeof value, "%s(%s)", oint_of(wivt), sw);
      emit_ivar_text_nilbit(c, cid, wiv, pfx, value, b);
    }
    else if ((wivt == TY_POLY && vt != TY_POLY) || wivt_h || vt_h)
      emit_text_conversion(c, v, repr_rendered(c, vt, vt_h), repr_rendered(c, wivt, wivt_h), CO_HOLD, sw, "a conditional attribute writer's argument", b);
    else buf_puts(b, sw);
  }
  buf_puts(b, "); ");
  if (field_store) {
    char obj[64], mk[400];
    snprintf(obj, sizeof obj, "((sp_%s *)_t%d)", c->classes[cid].c_name, tr);
    const char *m = wiv >= 0 ? ivar_set_mark(c, cid, wh.name, obj, "->", mk, sizeof mk) : NULL;
    if (m) buf_printf(b, "%s ", m);
  }
  { char sw[32]; snprintf(sw, sizeof sw, "_t%d", tw);
    if (vo) {
      if (wo && vt == want) buf_puts(b, sw);
      else if (want == TY_POLY) buf_printf(b, "%s(%s)", oint_box(vt), sw);
      else buf_printf(b, "%s(%s)", oint_arg(vt), sw);
      buf_puts(b, "; }); })");
      return 1;
    }
    if (wo) buf_printf(b, "%s(", oint_of(want));
    if (vt == want && !vt_h) buf_puts(b, sw);
    else if (want == TY_POLY) emit_boxed_repr(c, repr_rendered(c, vt, vt_h), sw, b);
    else if (vt_h && want == TY_STRING) buf_printf(b, "sp_strbuf_read(%s)", sw);
    /* (an object of a class below the reader's, through its cast) */
    else if (slot_takes_subclass(c, want, vt)) emit_coerce_text(c, -1, vt, want, CO_HOLD, sw, "a written value", b);
    else emit_unbox_text(c, want, sw, b);
    if (wo) buf_puts(b, ")");
  }
  buf_puts(b, "; }); })");
  return 1;
}

/* The method pair, or the backing field of generated accessors. Both
   statement and value positions run the same read and guarded store. */
void emit_attr_logical_write(Compiler *c, int id, int is_or, int want_value, Buf *b) {
  if (emit_call_or_write_via_methods(c, id, is_or, b)) return;
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver"), v = nt_ref(nt, id, "value");
  const char *attr = nt_str(nt, id, "name");
  if (recv < 0 || !attr) { unsupported(c, id, is_or ? "call-or-write" : "call-and-write"); return; }
  TyKind rt = repr_as_ty(c, recv);
  if (!ty_is_object(rt)) { unsupported(c, id, is_or ? "call-or-write (non-object)" : "call-and-write (non-object)"); return; }

  int cid = ty_object_class(rt), tr = ++g_tmp;
  HolderRef h;
  int iv = holder_ivar_attr(c, cid, attr, &h) ? h.idx : -1;
  char name[24], prefix[32], mark[300], bit[300];
  snprintf(name, sizeof name, "_t%d", tr);
  snprintf(prefix, sizeof prefix, "%s->", name);
  Buf field = {0};
  buf_printf(&field, "%siv_%s", prefix, iv_c(attr));

  buf_puts(b, "({ ");
  emit_ctype(c, rt, b);
  buf_printf(b, " %s = ", name);
  emit_expr(c, recv, b);
  buf_puts(b, "; ");
  /* Safe navigation was lowered to a guard around this operation. */
  if (!recv_never_nil(c, recv)) nil_recv_check(attr, tr, b);
  if (store_recv_needs_root(c, id, recv, &v, 1, 1)) emit_gc_root_tmp(c, rt, tr, b);

  const char *m = iv >= 0 ? ivar_set_mark(c, cid, c->classes[cid].ivars[iv], name, "->", mark, sizeof mark) : NULL;
  TyKind t = h.r.as_ty;
  int has_bit = oint_kind(t) && iv >= 0 && ivar_has_nilbit(c, cid, iv);
  int optional = want_value && has_bit && repr_opt_producer(c, id);
  if (has_bit) ivar_nilbit_test(c, cid, iv, prefix, bit, sizeof bit);
  if (optional) buf_puts(b, "(void)");
  Buf guard = {0};
  emit_frozen_obj_guard(c, cid, name, &guard);
  const char *save = g_cg.fn.orw_store_guard;
  g_cg.fn.orw_store_guard = guard.p;
  emit_slot_orw_value(c, h.r, field.p, v, is_or, has_bit ? bit : NULL,
                      has_bit ? cid : -1, has_bit ? iv : -1, has_bit ? prefix : NULL, m, b);
  g_cg.fn.orw_store_guard = save;
  free(guard.p);
  if (optional) buf_printf(b, "; %s ? %s : %s(%s)", bit, oint_nil(t), oint_of(t), field.p);
  buf_puts(b, "; })");
  free(field.p);
}


/* `$g |= v` / `@@a |= v` (and `&=` `-=` `+=` `*=`) on an array slot as a
   value -- a method's last expression, a block's, an assignment's rhs: the
   statement form's array write, then the updated slot. The value arm emitted
   the raw C operator, `|` between two array pointers, which did not compile
   (#4833 fixed the statement form only). Answers 1 when it emitted. */
static int emit_array_op_assign_value(Compiler *c, const char *ref, TyKind t,
                                      const char *op, int v, Buf *b) {
  if (!(ty_is_array(t) || t == TY_POLY_ARRAY)) return 0;
  Buf ab; memset(&ab, 0, sizeof ab);
  int ok = emit_array_op_assign(c, ref, t, op, v, &ab);
  if (ok) buf_printf(b, "({ %s%s; })", ab.p, ref);
  free(ab.p);
  return ok;
}

/* The scalar twin: the statement form, then the slot, in a statement
   expression, so a global or class variable takes the overflow-checked
   helpers in value position too. */
/* `id`: the op-write node, whose value is the slot's oint where the write
   can be nil and the slot's value where it is plain */
static int emit_scalar_op_assign_value(Compiler *c, const char *ref, TyKind t,
                                       const char *op, int v, int lhs_nil, int id, Buf *b) {
  Buf ab; memset(&ab, 0, sizeof ab);
  int ok = emit_scalar_op_assign(c, ref, t, op, v, 1, lhs_nil, 0, &ab);
  if (ok) buf_printf(b, lhs_nil && oint_kind(t) && !repr_opt_producer(c, id) ? "({ %s%s.v; })" : "({ %s%s; })", ab.p, ref);
  free(ab.p);
  return ok;
}

/* The boxed twin, for a poly slot. */
static int emit_poly_op_assign_value(Compiler *c, const char *ref, TyKind t,
                                     const char *op, int v, Buf *b) {
  if (t != TY_POLY) return 0;
  Buf ab; memset(&ab, 0, sizeof ab);
  int ok = emit_poly_op_assign(c, ref, op, v, 1, &ab);
  if (ok) buf_printf(b, "({ %s%s; })", ab.p, ref);
  free(ab.p);
  return ok;
}

static void emit_expr_node(Compiler *c, int id, Buf *b);

/* `next v` in value position -- the tail of a proc/block body, as in
   `proc { next 5 }`. Leaving the block with a value IS the body's value
   there, so the expression is just v (a bare `next` yields nil). The
   early-exit forms are handled by the statement emitter (#3026).

   A `next` an expression holds anywhere else -- `x = (c ? (next 5) : 7)`,
   `c && (next)` ahead of more statements, an argument, an element -- leaves
   the block from there: the statement emitter's lowering inside a statement
   expression, which a `continue`, a `return` or a `goto` may leave. The
   value after it is never reached and gives the expression the C type it
   had. Answers 0 for a tail `next` with several values, which the caller
   refuses as before. */
static int emit_next_expr(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  int nvc; const int *nv = nt_call_args(nt, id, &nvc);
  if (!next_is_block_value(c, id)) {
    buf_puts(b, "({\n");
    emit_stmt(c, id, b, g_indent + 1);
    emit_indent(b, g_indent + 1);
    buf_printf(b, "%s; })", jump_placeholder(c, id));
    return 1;
  }
  if (nvc == 1) { emit_expr(c, nv[0], b); return 1; }
  if (nvc == 0) { buf_puts(b, "sp_box_nil()"); return 1; }
  return 0;
}

/* How many expressions enclose the one being emitted: a call nested in an
   argument sits deeper than the call that takes the argument. */

/* Does self at `defined?` node `id` answer bare call `cn` with a builtin
   method: one of BasicObject's public ones, which every object has, one of
   Object's, which every object has but one below BasicObject, or in a class
   body or a class method, one of Class's or Module's own? */
static int defined_bare_builtin(Compiler *c, int id, const char *cn) {
  Scope *s = comp_scope_of(c, id);
  if (basicobject_own_method(cn) && !sp_streq(cn, "initialize") && !sp_streq(cn, "method_missing"))
    return 1;
  if (builtin_object_method_known(cn))
    return !(s && !s->is_cmethod && s->class_id >= 0 && class_is_blank_slate(c, s->class_id));
  int cls = !s ? -1 : s->is_cmethod ? s->class_id : s->class_id < 0 && g_cg.self.ie_class_id < 0 ? g_cg.self.class_body_id : -1;
  return cls >= 0 && class_object_answers_builtin(cn, comp_class_is_module(c, &c->classes[cls]));
}

/* A class or module body's own ivar (outside an instance_eval), written by
   ivar write node `id` used as a value: its civ_ slot, the one the statement
   form writes, in `out`. 0 when the write is not one. */
static int ivar_class_body_slot(Compiler *c, int id, Scope *s, char *out, size_t cap) {
  const char *nm = nt_str(c->nt, id, "name");
  int k;
  if (!nm || g_cg.self.class_body_id < 0 || holder_ivar_side(c, id, &k) != IVS_CLASS || k != g_cg.self.class_body_id) return 0;
  snprintf(out, cap, "civ_%s_%s", c->classes[g_cg.self.class_body_id].name, iv_c(nm + 1));
  return 1;
}

/* Emit a variable's slot for assignment. A String Range's slot has the
   same layout as its reads, which take endpoint bytes where needed. */
void emit_slot_expr(Compiler *c, int id, Buf *b) {
  emit_expr_node(c, id, b);
}
/* The receiver of a native class's binding called on an instance of a
   subclass of the class (#9269), and that class's C struct: the pointer is
   the native object's, cast where the receiver is emitted */
CgNsubCast g_nsub_cast = { -1, NULL };
static int g_oint_read = 0;
static int g_rat_box_node = -1;
/* --int-overflow=promote: the conversions whose Rational is exact only as a
   big one when its terms leave sp_int, rendered boxed (lib/spinel_rt.h):
   Float#to_r and Kernel#Rational(String). 0 for any other node. */
static int emit_promote_rat_exact(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  /* (a `&.` call's emitter boxes the answer itself) */
  if (nt_kind(nt, id) != NK_CallNode || nt_ref(nt, id, "block") >= 0 || nt_safe_nav(nt, id)) return 0;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver"), argc = 0;
  const int *argv = call_args(nt, id, &argc);
  if (!nm) return 0;
  if (sp_streq(nm, "to_r") && argc == 0 && recv >= 0 && repr_as_ty(c, recv) == TY_FLOAT &&
      cplan_core_method(c, id, CORE_FLOAT, "to_r") < 0) {
    /* boxed, so a Float that may be nil answers nil's (0/1) */
    buf_puts(b, "sp_poly_to_r_m("); emit_boxed(c, recv, b); buf_puts(b, ")");
    return 1;
  }
  if (sp_streq(nm, "rationalize") && argc <= 1 && recv >= 0 && repr_as_ty(c, recv) == TY_FLOAT &&
      cplan_core_method(c, id, CORE_FLOAT, "rationalize") < 0) {
    buf_puts(b, "sp_poly_rationalize_m("); emit_boxed(c, recv, b);
    buf_printf(b, ", %d, ", argc);
    if (argc) emit_boxed(c, argv[0], b); else buf_puts(b, "sp_box_nil()");
    buf_puts(b, ")");
    return 1;
  }
  if (is_rational_class_name(nm) && argc == 1 && recv < 0 && call_target(c, id, -1, nm, CT_TOP, NULL) < 0 &&
      repr_as_ty(c, argv[0]) == TY_STRING) {
    buf_puts(b, "sp_str_to_r_strict_v("); emit_str_expr(c, argv[0], b); buf_puts(b, ")");
    return 1;
  }
  return 0;
}
static void emit_expr_mode(Compiler *c, int id, int want_o, Buf *b) {
  if (b == g_pre && g_pre) { emit_into_pre_line(c, want_o ? emit_expr_oint : emit_expr, id); return; }
  /* a global write defined? asks of: its value, then the flag it ran */
  { static int gvdef_inside = -1;
    if (id != gvdef_inside) {
      char *fl = gvar_set_flags(c, id);
      if (fl) {
        int sv = gvdef_inside, t = ++g_tmp;
        gvdef_inside = id;
        buf_printf(b, "({ __auto_type _gd%d = ", t);
        emit_expr_mode(c, id, want_o, b);
        buf_printf(b, "; %s_gd%d; })", fl, t);
        gvdef_inside = sv;
        free(fl);
        return;
      }
    } }
  if (emit_const_class_call_wrap(c, id, b, want_o ? emit_expr_oint : emit_expr)) return;
  /* a respond_to? or its kin where a run-time undef may take the name */
  if (emit_dedit_observer(c, id, b, want_o ? emit_expr_oint : emit_expr)) return;
  /* a method-table edit by a name the run gives past an undef or a remove (emit_dedit_undef), ahead of a send's arms */
  if (dedit_edit_call(c, id) >= DEDIT_VIS && emit_dedit_undef(c, id, b)) return;
  /* --defer-refusals: an identity Set's value checked where it arrives */
  if (id == g_nsub_cast.node) {
    g_nsub_cast.node = -1;
    buf_printf(b, "((%s *)(", g_nsub_cast.type);
    emit_expr_mode(c, id, want_o, b);
    buf_puts(b, "))");
    g_nsub_cast.node = id;
    return;
  }
  /* --int-overflow=promote holds a Rational boxed (infer_type); a builtin
     that renders one as an sp_Rational is boxed here, a boxed one passed on.
     A node an emitter has bound to a temp of its own (view_bind) is that
     temp, whatever its C type. */
  int rat_bound = 0;
  for (int i = g_argov.n - 1; i >= 0 && !rat_bound; i--) if (g_argov.node[i] == id) rat_bound = 1;
  if (g_promote_mode && id != g_rat_box_node && an_rat_boxed(id) && !rat_bound && emit_promote_rat_exact(c, id, b))
    return;
  /* (a node first taken for a Rational and settled as a Float, `3.quo(f)`
     with a Float the fixpoint learns late, is a Float: nothing to box) */
  if (g_promote_mode && id != g_rat_box_node && an_rat_boxed(id) && !rat_bound && repr_as_ty(c, id) != TY_FLOAT) {
    int save = g_rat_box_node;
    g_rat_box_node = id;
    buf_puts(b, "sp_promote_rat_box(");
    emit_expr_mode(c, id, want_o, b);
    buf_puts(b, ")");
    g_rat_box_node = save;
    return;
  }
  if (g_repr_check) repr_check_ask(c, id);
  g_cg.fn.expr_depth++;
  /* nil out of band: emit_expr_oint passes want_o = 1 so an oint producer is
     left bare (and a leaf read of an oint slot keeps its sp_oint/sp_ofloat).
     With want_o = 0, an oint producer unwraps through sp_oint_arg (TypeError
     for nil) and a leaf read of an oint slot yields its `.v`. */
  Repr opr = repr_of(c, id);
  TyKind ot = opr.as_ty;
  /* a node bound to a hoisted temp (view_bind) is that plain temp */
  int bound = 0, bound_o = 0;
  for (int i = g_argov.n - 1; i >= 0 && !bound; i--) if (g_argov.node[i] == id) { bound = 1; bound_o = g_argov.flag[i] & ARGOV_OINT; }
  int is_o = bound ? oint_kind(ot) && bound_o : opr.opt_producer;
  NodeKind ok = nt_kind(c->nt, id);
  int leaf_o = !bound && want_o && !is_o && (ok == NK_NilNode || opr.kind == RK_OPT);
  g_oint_read = (is_o || leaf_o) &&
                (nt_is_lvar_or_ivar_read_kind(ok) ||
                 ok == NK_ClassVariableReadNode || ok == NK_GlobalVariableReadNode);
  int wrap_arg = is_o && !want_o, wrap_of = want_o && !is_o && !leaf_o;
  /* a wrapper pending: the node is rendered aside first, since a text that
     diverges (a raise token answering the plain default) takes no wrapper */
  Buf side; memset(&side, 0, sizeof side);
  /* (an oint wanted of an oint producer is rendered aside too: a diverging
     text there carries the plain default, which the oint slot cannot take) */
  int keep_o = want_o && oint_kind(ot) && is_o;
  Buf *ob = (wrap_arg || wrap_of || keep_o) ? &side : b;
  /* an Array subclass instance read where an Array is wanted -- a splat, a
     destructuring, a `for` collection, an element write that is no call --
     is typed as its Array (an_ary_viewed): the same pointer, cast to the
     Array it starts with (#7449) */
  if (an_ary_viewed(c, id) && (array_new_copies(ot) || ty_is_hash(ot))) {
    buf_printf(ob, "((%s)(", c_type_name(ot));
    MtabMark mt_was = mtab_push(c, id);
    emit_expr_node(c, id, ob);
    mtab_pop(c, mt_was);
    buf_puts(ob, "))");
  }
  else {
    /* a plain consumer of an element read: the read may unwrap itself */
    CgCheckOp sv_ck = g_ck;
    if (wrap_arg) g_ck = (CgCheckOp){ id, NULL, 0 };
    MtabMark mt_was = mtab_push(c, id);
    emit_expr_node(c, id, ob);
    mtab_pop(c, mt_was);
    if (wrap_arg && g_ck.done && ob == &side) {
      buf_puts(b, side.p ? side.p : "0"); free(side.p);
      g_ck = sv_ck;
      g_oint_read = 0; g_cg.fn.expr_depth--;
      return;
    }
    if (wrap_arg) g_ck = sv_ck;
  }
  if (ob == &side) {
    /* A diverging text may carry any dead placeholder type (plain scalar,
       sp_oint_nil(), or sp_RbVal); void it and yield the consumer's exact
       scalar/oint placeholder so neither sp_oint_arg nor sp_oint_of sees
       a mismatched type. */
    if (side.p && text_diverges(side.p)) {
      if (keep_o || wrap_of)
        buf_printf(b, "({ (void)(%s); %s; })", side.p, oint_nil(oint_kind(ot) ? ot : TY_INT));
      else
        buf_printf(b, "({ (void)(%s); %s; })", side.p, default_value_from_compiler(c, oint_kind(ot) ? ot : TY_INT));
    }
    else if (keep_o) {
      buf_puts(b, side.p ? side.p : "");
    }
    else {
      if (wrap_arg) buf_printf(b, "%s(", oint_arg(ot));
      else if (wrap_of) buf_printf(b, "%s(", oint_of(oint_kind(ot) ? ot : TY_INT));
      buf_puts(b, side.p ? side.p : "");
      buf_puts(b, ")");
    }
    free(side.p);
  }
  g_oint_read = 0;
  g_cg.fn.expr_depth--;
}
void emit_expr(Compiler *c, int id, Buf *b) { emit_expr_mode(c, id, 0, b); }
void emit_expr_oint(Compiler *c, int id, Buf *b) { emit_expr_mode(c, id, 1, b); }

/* Node `node` emitted where its value is thrown away: inside `((void)(...))`,
   on the left of a comma whose right is the value the position answers, or
   as a statement whose value is dropped. It is seen as discarded there
   (Repr.discarded, a view), and so is each node its value can come from (an
   arm of a conditional, the right of `&&` or `||`: the value-position climb
   from that node reaches it), so an emitter can leave out what only a read
   needs. */
void emit_expr_for_effect(Compiler *c, int node, Buf *b) {
  int v = effect_view_open(c, node);
  /* an Integer or Float that may be nil (node_may_be_nil: not one bound to a
     plain temp) is its own sp_oint here: read as the plain scalar it would be
     unwrapped, and a nil nothing reads would raise */
  Repr r = node >= 0 ? repr_of(c, node) : (Repr){0};
  if (r.opt_producer && oint_kind(r.as_ty) && node_may_be_nil(c, node)) emit_oint_expr(c, node, r.as_ty, b);
  else emit_expr(c, node, b);
  effect_view_close(c, v);
}
/* The view emit_expr_for_effect holds, for a discarding site whose operand
   another emitter renders (emit_str_expr, emit_oint_expr, emit_boxed):
   opened before the operand, closed after it. -1 for no node. */
int effect_view_open(Compiler *c, int node) {
  return node >= 0 ? view_push_discarded(c, nt_paren_single(c->nt, node)) : -1;
}
void effect_view_close(Compiler *c, int v) {
  if (v >= 0) view_pop(c, v);
}

/* The slot read emit_expr is about to render (a local, an ivar, a cvar, a
   global) is wanted as its own sp_oint: set by emit_expr for that one leaf,
   consumed by the leaf's emitter. A plain read of an oint slot is its `.v`. */
/* The read face of local `name`'s slot at node `id`: the slot itself, or its
   `.v` when the slot is an oint read as a plain scalar. */
static void emit_local_read_face(Compiler *c, int id, const char *name, LocalVar *lv, Buf *b) {
  int want = g_oint_read; g_oint_read = 0;
  emit_local_ref(c, id, name, b);
  if (slot_is_oint(lv) && !want) buf_puts(b, ".v");
}

/* `_tN = v` inside the guard of an `a[i] ||= v` / `&&= v` value, with v's
   own prelude emitted in the guard too: hoisted above it, that prelude ran
   even when the guard skipped the write, and before the slot read. */
static void emit_guarded_slot_assign(Compiler *c, int v, int tn, Buf *b) {
  Buf pre = {0}, rvb = {0}, *svp = cg_pre_capture(&pre);
  emit_expr(c, v, &rvb);
  cg_pre_restore(svp);
  buf_drain_to(&pre, b);
  buf_printf(b, "_t%d = %s", tn, (rvb.p && rvb.p[0]) ? rvb.p : "0");
  free(rvb.p);
}

/* `_tN = <v as an sp_oint>`, as emit_guarded_slot_assign, for an Integer or
   Float element slot read with its nil */
static void emit_guarded_oint_slot_assign(Compiler *c, int v, TyKind t, int tn, Buf *b) {
  Buf pre = {0}, rvb = {0}, *svp = cg_pre_capture(&pre);
  emit_oint_expr(c, v, t, &rvb);
  cg_pre_restore(svp);
  buf_drain_to(&pre, b);
  buf_printf(b, "_t%d = %s", tn, (rvb.p && rvb.p[0]) ? rvb.p : oint_nil(t));
  free(rvb.p);
}

static void emit_guarded_poly_slot_assign(Compiler *c, int v, int tn, Buf *b) {
  /* The right-hand side's own prelude belongs INSIDE the guard. Hoisted
     above it, a call there runs even when the key is already present --
     which turned the memoizing `memo[n] ||= f.(n-1) + f.(n-2)` into
     unbounded recursion. */
  Buf pre = {0}, rvb = {0}, *svp = cg_pre_capture(&pre);
  emit_boxed(c, v, &rvb);
  cg_pre_restore(svp);
  buf_drain_to(&pre, b);
  buf_printf(b, "_t%d = %s", tn, (rvb.p && rvb.p[0]) ? rvb.p : "sp_box_nil()");
  free(rvb.p);
}

static void emit_if_arm_value(Compiler *c, int last, TyKind res, int res_o, int tr) {
  Repr lr = repr_of(c, last);
  TyKind lt = lr.as_ty;
  int saved_gi = g_indent; g_indent = g_indent + 2;
  Buf le; memset(&le, 0, sizeof le);
  /* a poly result boxes the arm as the ternary's arm does (emit_boxed): an
     Integer or Float that may be nil boxes its oint, nil included */
  int boxed = !(res_o && oint_kind(res)) && res == TY_POLY && lr.kind != RK_BOXED;
  if (res_o && oint_kind(res)) emit_oint_expr(c, last, res, &le);
  else if (boxed) emit_boxed(c, last, &le);
  else emit_expr(c, last, &le);
  g_indent = saved_gi;
  emit_indent(g_pre, g_indent + 2);
  buf_printf(g_pre, "_t%d = ", tr);
  if (res_o && oint_kind(res)) buf_puts(g_pre, le.p ? le.p : oint_nil(res));
  else if (boxed) buf_puts(g_pre, le.p ? le.p : "sp_box_nil()");
  else if (emit_arm_text_as_bigint(res, lt, le.p ? le.p : default_value_from_compiler(c, lt), g_pre)) { }
  else if (le.p && ty_is_string(res) && lr.kind == RK_BOXED) buf_printf(g_pre, "sp_strface_b_box(%s)", le.p);
  /* an arm answering an object of a class below the result's: the store
     spells the cast C needs (repr_text_conversion's fit) */
  else if (le.p && lr.kind != RK_BOXED && slot_takes_subclass(c, res, lt))
    emit_coerce_text(c, last, lt, res, CO_HOLD, le.p, "an if arm's value", g_pre);
  else buf_puts(g_pre, le.p ? le.p : default_value_from_compiler(c, res));
  buf_puts(g_pre, ";\n");
  free(le.p);
}

/* The last statement of an arm of a multi-statement if used as a value (emit_if_expr):
   assigned to the result temp `tr`. An empty `[]` / `{}` / bare `Array.new` /
   `Hash.new` caches TY_UNKNOWN for a reason that is not "has no value": it has
   no ELEMENT type until something supplies one. Running it for effect leaves
   the slot at its default, which is how `if c then [] end` answered nil where
   CRuby answers []. emit_ternary_arm already builds it against a result type.
   A tail with no value is run for its effect alone. */
static void emit_if_arm_tail(Compiler *c, int last, TyKind res, int res_o, int tr) {
  TyKind lt = repr_as_ty(c, last);
  if (lt == TY_UNKNOWN && node_is_empty_container(c, last)) {
    Buf le; memset(&le, 0, sizeof le);
    emit_ternary_arm(c, last, res, &le);
    emit_indent(g_pre, g_indent + 2);
    buf_printf(g_pre, "_t%d = %s;\n", tr, le.p ? le.p : default_value_from_compiler(c, res));
    free(le.p);
  }
  else if (ty_is_nil_void_or_unknown(lt) || node_diverges(c, last)) emit_stmt(c, last, g_pre, g_indent + 2);
  else emit_if_arm_value(c, last, res, res_o, tr);
}

/* The engine's String constants (RUBY_VERSION, ...) are frozen in CRuby, and
   each is one object however often it is read. Each is a frozen static laid
   out like a frozen literal -- a real sp_str_hdr, then the 0xf1 marker --
   defined once ahead of the bodies at its first read, so `RUBY_VERSION << "x"`
   raises FrozenError and RUBY_VERSION.equal?(RUBY_VERSION) still holds. `lit`
   is the C source of a string literal (RUBY_PLATFORM's is the runtime's
   macros). `var` is named under sp_str_, a prefix the runtime owns, so a
   user `def ruby_version` (sp_ruby_version) cannot take the same C name.
   The header links to a String object of its own, as a frozen literal's
   does (fzl_emit_defs), so the handle a slot takes for the constant is
   that one (sp_String_of_literal), not a new handle each read. */
static void emit_engine_const_str(Compiler *c, const char *var, const char *lit, Buf *b) {
  char key[64];
  snprintf(key, sizeof key, " %s = {", var);
  if (!g_pbuf.proc_protos.p || !strstr(g_pbuf.proc_protos.p, key)) {
    buf_printf(&g_pbuf.proc_protos,
                 "static sp_StringLiteral %s_o;\n"
                 "static struct { sp_str_hdr h; unsigned char m; char d[sizeof(%s)]; } %s = "
                 "{ { (sp_str_hdr *)((char *)&%s_o.s + 1), sizeof(%s) | SP_STR_SIZE_ASCII7, sizeof(%s) - 1, 0 }, 0xf1, %s };\n"
                 "static sp_StringLiteral %s_o = SP_STRING_LITERAL_INIT(%s_o, %s.d, sizeof(%s) - 1);\n",
                 var, lit, var, var, lit, lit, lit, var, var, var, lit);
  }
  buf_printf(b, "((const char *)%s.d)", var);
}

/* A write's nil result uses the expression's representation, not its
   receiver's field representation. In a rebound block these can differ:
   a caller's String slot types the result while the receiver stores an
   Integer field's nil. The store above still uses the receiver's own kind.
   The ivar's assigned mark (ivar_write_mark) goes between the two. */
static void emit_ivar_write_result(Compiler *c, int id, int value, TyKind slot,
                                   const char *ref, Buf *b) {
  Repr result = repr_of(c, id);
  TyKind wt = result.as_ty;
  char mk[300];
  const char *m = ivar_write_mark(c, id, mk, sizeof mk);
  buf_puts(b, "; ");
  if (m) buf_printf(b, "%s ", m);
  /* the slot's oint where the write answers one (node_is_oint): the field
     beside its nil bit, or the oint static as it is */
  if (oint_kind(wt) && repr_opt_producer(c, id)) {
    int wcid, wiv, wk = ivar_node_slot(c, id, &wcid, &wiv);
    if (wk == 1) {
      char pfx[128], bt[160];
      snprintf(pfx, sizeof pfx, "%s%s", g_cg.self.self, g_cg.self.self_deref);
      ivar_nilbit_test(c, wcid, wiv, pfx, bt, sizeof bt);
      buf_printf(b, "((%s){ %s, %s != 0 }); })", oint_ctype(wt), ref, bt);
      return;
    }
  }
  if (nt_kind(c->nt, value) == NK_NilNode && ie_class_of(c, id) >= 0 && nil_value(wt)) {
    buf_printf(b, "%s; })", nil_value(wt));
    return;
  }
  /* A boxed slot can feed a concrete expression, as in a retyped
     instance_exec body whose assignment answers a Symbol. */
  if (slot == TY_POLY && result.kind != RK_BOXED && !ty_is_nil_void_or_unknown(wt) &&
      is_scalar_ret(wt)) {
    emit_unbox_text(c, wt, ref, b);
    buf_puts(b, "; })");
    return;
  }
  if (slot == TY_STRING) {
    buf_printf(b, "sp_strbuf_read(%s); })", ref);
    return;
  }
  buf_printf(b, "%s; })", ref);
}

/* The value of a local's `||=` / `&&=`: its slot. A slot that holds a
   shared String handle is an sp_String *: where the write is typed
   String, emit the slot's read face, as `=`'s value is. */
static void emit_local_orw_result(Compiler *c, int id, LocalVar *lv, const char *ref, Buf *b) {
  Repr r = repr_of(c, id);
  if (r.as_ty == TY_STRING && repr_of_slot(c, lv).handle)
    emit_strbuf_slot_read(0, ref, b);
  else {
    buf_puts(b, ref);
    /* an oint slot answers its value where the expression is plain (an
       expression typed past the slot -- poly -- is boxed from the oint by
       its consumer) */
    if (lv && repr_slot_kind(c, lv) == RK_OPT && !r.opt_producer && oint_kind(r.as_ty)) buf_puts(b, ".v");
  }
}

/* Local-variable reads and writes and instance-variable writes in value position (emit_expr_node's arms, in their order) */
static int emit_local_ivar_write_expr(Compiler *c, int id, Buf *b, const NodeTable *nt, NodeKind ty_k) {
  if (ty_k == NK_LocalVariableReadNode) {
    const char *lrn = nt_str(nt, id, "name");
    /* a splat operand the length dispatch reads (splat_operand_read): a boxed
       one is the Array the splat makes of it, a scalar wrapped in one */
    static int in_splat_view;
    if (!in_splat_view && repr_of(c, id).kind == RK_BOXED && nt_int(nt, id, "splat_view", 0)) {
      in_splat_view = 1;
      buf_puts(b, "sp_splat_to_array("); emit_expr(c, id, b); buf_puts(b, ")");
      in_splat_view = 0;
      return 1;
    }
    /* a `return .. if p.nil?`-guarded param read: unbox the poly slot to the
       non-nil type the narrowing pass proved (#1661) */
    TyKind nn = comp_nilnarrow_of(c, id);
    if (nn != TY_UNKNOWN) {
      Buf rb2; memset(&rb2, 0, sizeof rb2);
      emit_local_ref(c, id, lrn, &rb2);
      /* A `rescue K => e` arm's read of a binding two arms share (#4343). The
         slot is a sp_Exception *, and every user exception subclass's struct
         opens with that header, so the arm's class is a plain pointer cast --
         not the poly unbox the guards below want. */
      {
        LocalVar *elv = lrn ? scope_local(comp_scope_of(c, id), lrn) : NULL;
        if (elv && elv->type == TY_EXCEPTION && ty_is_object(nn)) {
          buf_puts(b, "((");
          emit_ctype(c, nn, b);
          buf_printf(b, ")%s)", rb2.p ? rb2.p : "");
          free(rb2.p);
          return 1;
        }
      }
      /* The narrowing was recorded while the slot was boxed; a slot that
         has since settled on the narrowed type itself (`v = yield x` whose
         every site answers an Array) is read as it is, not unboxed from a
         box it never was. */
      {
        LocalVar *nlv = lrn ? scope_local(comp_scope_of(c, id), lrn) : NULL;
        if (nlv && nlv->type == nn && nlv->type != TY_POLY) {
          free(rb2.p);
          emit_local_read_face(c, id, lrn, nlv, b);
          return 1;
        }
      }
      /* An `is_a?(Array)`-narrowed read: a boxed array can be any element-typed
         representation (Int/Float/Str/Poly array), so normalize to a PolyArray
         at runtime rather than casting the raw .v.p to one kind. */
      if (nn == TY_POLY_ARRAY)
        buf_printf(b, "sp_poly_to_poly_array(%s)", rb2.p ? rb2.p : "");
      else
        emit_unbox_text(c, nn == TY_STRING ? repr_as_ty(c, id) : nn,
                        rb2.p ? rb2.p : "", b);
      free(rb2.p);
      return 1;
    }
    LocalVar *slv = lrn ? scope_local(comp_scope_of(c, id), lrn) : NULL;
    Repr rp = repr_of(c, id);
    /* The node cache can lag a later narrowing of the local itself (a
       map-block hash-key param settling from poly to string): a POLY-typed
       read of a concretely-declared local boxes the declared value so the
       consumer's poly dispatch stays well-typed (#2730). */
    if (slv && !ty_is_untyped(slv->type) &&
        !repr_of_slot(c, slv).handle && rp.kind == RK_BOXED) {
      Buf rb3; memset(&rb3, 0, sizeof rb3);
      emit_local_ref(c, id, lrn, &rb3);
      /* an oint slot boxes with its nil */
      if (slot_is_oint(slv)) buf_printf(b, "%s(%s)", oint_box(slv->type), rb3.p ? rb3.p : "");
      else emit_boxed_text(c, slv->type, rb3.p ? rb3.p : "", b);
      free(rb3.p);
      return 1;
    }
    if (slv && repr_of_slot(c, slv).handle && rp.kind == RK_BOXED) {
      Buf rb3; memset(&rb3, 0, sizeof rb3);
      emit_local_ref(c, id, lrn, &rb3);
      str_box_handle(b, rb3.p);
      free(rb3.p);
      return 1;
    }
    if (slv && repr_of_slot(c, slv).handle) {
      /* Borrow the current contents for a byte consumer. The handle
         remains in the local slot, and a nullable slot reads as NULL. */
      buf_puts(b, "sp_strbuf_read(");
      emit_local_ref(c, id, lrn, b);
      buf_puts(b, ")");
      return 1;
    }
    emit_local_read_face(c, id, lrn, slv, b); return 1;
  }
  if (ty_k == NK_LocalVariableWriteNode) {
    /* assignment used as expression: ({ lv = rhs; lv; }) */
    const char *nm = nt_str(nt, id, "name");
    int v = nt_ref(nt, id, "value");
    LocalVar *lv = scope_local(comp_scope_of(c, id), nm);
    /* `x = k = Struct.new(:a) do ... end`: the statement form, which runs
       the block's statements too, then the local */
    if (v >= 0 && class_def_is_record_call(nt, v) && class_def_body(nt, id) >= 0 && elab_builder_class(c, id) >= 0) {
      buf_puts(b, "({ ");
      emit_stmt_inner(c, id, b, 0);
      emit_local_ref(c, id, nm, b);
      buf_puts(b, "; })");
      return 1;
    }
    /* `x = y = nil` as expression: inner writes become statements inside the
       stmt-expr; this target takes its own typed nil (not the inner slot). */
    {
      int ncb = comp_nil_chain_bottom(nt, v);
      if (ncb >= 0) {
        buf_puts(b, "({ ");
        emit_stmt_inner(c, v, b, 0);
        /* a Proc in a cell or a capture field: the raw slot (the read form
           is a cast, not an lvalue), as the statement form writes it */
        if (emit_proc_cell_lvalue(c, id, nm, b)) {
          buf_puts(b, "NULL); "); emit_local_ref(c, id, nm, b); buf_puts(b, "; })");
          return 1;
        }
        emit_local_ref(c, id, nm, b); buf_puts(b, " = ");
        if (lv && lv->type == TY_RANGE) buf_puts(b, "(sp_Range){0}");
        else if (lv) buf_puts(b, default_value_from_compiler(c, lv->type));
        else buf_puts(b, "sp_box_nil()");
        buf_puts(b, "; "); emit_local_ref(c, id, nm, b); buf_puts(b, "; })");
        return 1;
      }
    }
    if (lv && repr_of_slot(c, lv).handle) {
      /* a shared-handle local: the statement form owns every way a value
         becomes the handle (alias, boxed element, fresh wrap); the raw
         const char * went into the sp_String * slot here (a write inside
         Array.new's block, whose non-tail statements are emitted as
         expressions). The value is the slot's ordinary read face, as the
         ivar twin's is. */
      buf_puts(b, "({ ");
      emit_assign(c, id, b, 0);
      /* a nil write leaves the handle NULL: the value is nil, not a read
         through it (CodeRabbit on #4990) */
      buf_puts(b, " sp_strbuf_read(");
      emit_local_ref(c, id, nm, b);
      buf_puts(b, "); })");
      return 1;
    }
    buf_puts(b, "({ ");
    /* A Proc local in a cell or a capture field holds the pointer as an
       sp_int; emit_local_ref's read form casts it back and is not an lvalue,
       so the target is the raw slot with the value re-encoded, as the
       statement form (emit_assign) writes it: `if (blk = b)` inside a lambda
       whose blk the enclosing method owns, and the `__fwdc` temp a nilable
       `&b` forward tests through (`x.send(m, &b)` in a lambda). */
    if (emit_proc_cell_lvalue(c, id, nm, b)) {
      if (nt_kind(nt, v) == NK_NilNode) buf_puts(b, "NULL");
      else if (repr_of(c, v).kind == RK_BOXED) { buf_puts(b, "("); emit_expr(c, v, b); buf_puts(b, ").v.p"); }
      else emit_expr(c, v, b);
      buf_puts(b, "); "); emit_local_ref(c, id, nm, b); buf_puts(b, "; })");
      return 1;
    }
    emit_local_ref(c, id, nm, b); buf_puts(b, " = ");
    int ven = 0;
    int v_empty_array = nt_kind(nt, v) == NK_ArrayNode && (nt_arr(nt, v, "elements", &ven), ven == 0);
    Repr vr = repr_of(c, v);
    if (lv && lv->type == TY_POLY && vr.kind != RK_BOXED) emit_boxed(c, v, b);
    /* an empty `[]` is built at the slot's representation, as the statement
       form and the ivar twin below build it: its own default, an IntArray,
       went into an sp_PolyArray *, sp_FloatArray * or sp_PtrArray * slot.
       Array.new's block emits its non-tail statements here, so
       `y = [] if i == 0` there stopped the C build. */
    else if (lv && v_empty_array && ty_is_ptr_array(lv->type)) buf_puts(b, ptr_array_new_c(lv->type));
    else if (lv && v_empty_array && emit_empty_container_for_slot(c, v, lv->type, b)) { }
    /* ...and an empty `{}` at the slot's variant, as the statement form and
       the ivar twin build it (emit_empty_literal_as): its own, the variant
       the reads elsewhere suggested, went into a slot of another, the
       inner write of a chain (`@cache = cache = {}`) whose local the ivar's
       poly-keyed reads typed */
    else if (lv && nt_kind(nt, v) == NK_HashNode && (nt_arr(nt, v, "elements", &ven), ven == 0) &&
             ty_is_hash(lv->type) && emit_empty_literal_as(c, v, lv->type, b)) { }
    else if (lv && lv->type == TY_POLY_ARRAY && ty_is_array(vr.as_ty) &&
             vr.elem != TY_POLY) {
      /* a typed array into a poly-array slot: convert, as emit_assign does
         (the statement form; this is its expression twin, #2834) */
      buf_printf(b, "sp_PolyArray_from_%s(",
                 vr.elem == TY_INT ? "int_array"
                 : vr.elem == TY_STRING ? "str_array" : "float_array");
      emit_expr(c, v, b);
      buf_puts(b, ")");
    }
    else if (lv && !ty_is_untyped(lv->type) &&
             vr.untyped) {
      /* `if (x = obj.unresolved(...)) ...`: the gate's raise-all token into a
         typed slot, coerced (mirrors the statement-form emit_assign); into a
         slot that holds its nil, wrapped as one: `Array === e and e =
         e.first` with e a Float put an sp_float in the sp_ofloat */
      int so = slot_is_oint(lv);
      if (so) buf_puts(b, lv->type == TY_FLOAT ? "sp_ofloat_of(" : "sp_oint_of(");
      emit_unresolved_coerced(c, v, lv->type, b);
      if (so) buf_puts(b, ")");
    }
    /* an int or boxed value into a TY_BIGINT slot wraps, exactly as the
       statement form and the return path do. This is the INNER write of a
       chain (`b = a = 0` with `a` promoted to bigint by its loop), which is
       the one write that reaches this expression twin with a bigint target:
       raw, the literal was reinterpreted as an sp_Bigint* and a boxed chain
       value did not compile at all. */
    /* nil into a TY_BIGINT slot is its NULL, as the statement form writes
       it (promoted, it read as the Bignum 0) */
    else if (lv && lv->type == TY_BIGINT && repr_of(c, v).kind != RK_BOXED && repr_as_ty(c, v) == TY_NIL) {
      if (nt_kind(nt, nt_paren_single(nt, v)) == NK_NilNode) buf_puts(b, "(sp_Bigint *)NULL");
      else { buf_puts(b, "({ (void)("); emit_expr(c, v, b); buf_puts(b, "); (sp_Bigint *)NULL; })"); }
    }
    else if (lv && lv->type == TY_BIGINT && !repr_of(c, v).big) {
      if (repr_of(c, v).kind == RK_BOXED) {
        buf_puts(b, "sp_poly_as_bigint("); emit_expr(c, v, b); buf_puts(b, ")");
      }
      /* a nil is the slot's NULL, as the statement form writes it: made a
         Bignum of 0, `x = (if c then v = nil ... end)` answered 0 */
      else if (nt_kind(nt, v) == NK_NilNode) buf_puts(b, "NULL");
      else if (ty_is_nil_or_void(repr_as_ty(c, v))) { buf_puts(b, "((void)("); emit_expr(c, v, b); buf_puts(b, "), (sp_Bigint *)NULL)"); }
      /* ...and an Integer that can be nil carries it through (emit_bigint_operand) */
      else if (repr_as_ty(c, v) == TY_INT && repr_has_opt(c, v)) emit_bigint_operand(c, v, b);
      else if (!emit_bigint_lit(c, v, b)) { buf_puts(b, "sp_bigint_new_int("); emit_expr(c, v, b); buf_puts(b, ")"); }
    }
    /* poly RHS into a scalar/string slot: the same unbox the statement form
       applies (emit_poly_rhs_coerced) */
    else if (lv && slot_is_oint(lv)) emit_oint_expr(c, v, lv->type, b);
    else if (lv && !repr_of_slot(c, lv).handle && emit_poly_rhs_coerced(c, lv->type, v, b)) { }
    else if (lv) emit_coerce_slot(c, v, lv, CO_HOLD, "a local variable write", b);
    else emit_expr(c, v, b);
    buf_puts(b, "; "); emit_local_ref(c, id, nm, b);
    /* the value: the slot's oint where the write answers one, its value
       where the write is plain (`(w = 7).to_s`) */
    if (lv && slot_is_oint(lv) && !repr_opt_producer(c, id)) buf_puts(b, ".v");
    buf_puts(b, "; })");
    return 1;
  }
  if (ty_k == NK_LocalVariableOperatorWriteNode) {
    /* c += 3 used as expression: ({ <op-assign>; <c>; }). The value-yielding
       read goes through emit_local_ref so a celled (captured) local derefs its
       shared cell (*_cell_c) instead of a bare lv_c -- the latter is undeclared
       inside a block that captured c by cell (e.g. `mutex.synchronize { c += 1 }`
       in a thread). */
    const char *nm = nt_str(nt, id, "name");
    LocalVar *olv = nm ? scope_local(comp_scope_of(c, id), nm) : NULL;
    buf_puts(b, "({ ");
    emit_op_assign(c, id, b, 0);
    /* a local holding a shared handle: emit its read face */
    if (olv && repr_of_slot(c, olv).handle) {
      buf_puts(b, "sp_strbuf_read(");
      emit_local_ref(c, id, nm, b);
      buf_puts(b, ")");
    }
    else emit_local_ref(c, id, nm, b);
    if (olv && slot_is_oint(olv) && !repr_opt_producer(c, id)) buf_puts(b, ".v");   /* as the plain write's value */
    buf_puts(b, "; })");
    return 1;
  }
  if (ty_k == NK_InstanceVariableWriteNode) {
    /* @ivar = rhs used as expression: ({ self->iv_x = rhs; self->iv_x; }) */
    const char *nm = nt_str(nt, id, "name");
    int v = nt_ref(nt, id, "value");
    Scope *cws = comp_scope_of(c, id);
    int cid2 = cws ? cws->class_id : -1;
    if (cid2 < 0 && g_cg.self.class_body_id >= 0) cid2 = g_cg.self.class_body_id;
    if (!nm || v < 0) { buf_puts(b, "0"); return 1; }
    /* inside an instance_eval/exec splice the block scope has no class_id, so
       the ivar belongs to the rebound receiver class (g_ie_class_id). */
    int ivcls2 = ie_class_of(c, id) >= 0 ? ie_class_of(c, id) : cid2 >= 0 ? cid2 : g_cg.self.ie_class_id;
    /* a top-level ivar's slot is the Toplevel pseudo-class's, the one the
       store below writes (civ_Toplevel_x): without its kind the value went
       in as it was, and `y = (@a = [])` put an Integer array into a slot
       a later write had made a poly array */
    if (ivcls2 < 0) ivcls2 = c->toplevel_class;
    char ref2e[300];
    int cls_slot = 0;
    int fz_cid = -1;  /* instance-path writes guard the frozen bit */
    if (cws && cws->is_cmethod && cid2 >= 0) {
      cls_slot = 1;
      snprintf(ref2e, sizeof ref2e, "civ_%s_%s", c->classes[cid2].name, iv_c(nm + 1));
    }
    else if (cid2 < 0 && g_cg.self.ie_class_id >= 0) {
      snprintf(ref2e, sizeof ref2e, "%s%siv_%s", g_cg.self.self, g_cg.self.self_deref, iv_c(nm + 1));
      fz_cid = g_cg.self.ie_class_id;
    }
    else if (cid2 < 0 && c->toplevel_class >= 0) {
      cls_slot = 1;
      snprintf(ref2e, sizeof ref2e, "civ_toplevel_%s", iv_c(nm + 1));
    }
    else if (ivar_class_body_slot(c, id, cws, ref2e, sizeof ref2e)) {
      cls_slot = 1;
    }
    else {
      snprintf(ref2e, sizeof ref2e, "%s%siv_%s", g_cg.self.self, g_cg.self.self_deref, iv_c(nm + 1));
      fz_cid = cid2;
    }
    if (ie_class_of(c, id) >= 0) cls_slot = 0;
    TyKind ivt2 = TY_UNKNOWN;
    int ivt2_h = 0;
    if (ivcls2 >= 0) {
      HolderRef ivh2;
      holder_ivar(c, id, ivcls2, cls_slot, &ivh2);
      if (ivh2.idx >= 0) { ivt2 = ivh2.r.as_ty; ivt2_h = ivh2.r.handle; }
    }
    const char *vty2 = nt_type(nt, v);
    NodeKind vty2_k = nt_kind(nt, v);
    int ven2 = 0;
    int v_empty_array2 = vty2_k == NK_ArrayNode && (nt_arr(nt, v, "elements", &ven2), ven2 == 0);
    int v_empty_hash2 = 0;
    if (!v_empty_array2 && vty2) {
      int hen2 = 0;
      if (nt_is_hash_kind(vty2_k))
        v_empty_hash2 = (nt_arr(nt, v, "elements", &hen2), hen2 == 0);
    }
    /* `@a = @b = nil` as expression: inner writes become statements inside the
       stmt-expr; this target takes its own typed nil (not the inner slot). */
    {
      int ncb = comp_nil_chain_bottom(nt, v);
      if (ncb >= 0) {
        buf_puts(b, "({ ");
        if (fz_cid >= 0) emit_frozen_obj_guard(c, fz_cid, g_cg.self.self ? g_cg.self.self : "self", b);
        emit_stmt_inner(c, v, b, 0);
        if (!emit_static_slot_store(c, repr_rendered(c, ivt2, ivt2_h), ref2e, ncb, b)) {
          buf_printf(b, "%s = ", ref2e);
          if (oint_kind(ivt2)) emit_ivar_nil_store(c, id, ivt2, b);
          else buf_puts(b, default_value_from_compiler(c, ivt2));
        }
        char mk2[300];
        const char *m2 = ivar_write_mark(c, id, mk2, sizeof mk2);
        buf_printf(b, "; %s%s%s; })", m2 ? m2 : "", m2 ? " " : "", ref2e);
        return 1;
      }
    }
    buf_puts(b, "({ ");
    if (fz_cid >= 0) emit_frozen_obj_guard(c, fz_cid, g_cg.self.self ? g_cg.self.self : "self", b);
    if (!cls_slot && emit_static_slot_store(c, repr_rendered(c, ivt2, ivt2_h), ref2e, v, b)) {
      emit_ivar_write_result(c, id, v, ivt2, ref2e, b);
      return 1;
    }
    buf_printf(b, "%s = ", ref2e);
    Repr rp = repr_of(c, v);
    int wcid2, wiv2, wk2 = ivar_node_slot(c, id, &wcid2, &wiv2);
    /* an Integer or Float field with a nil bit, or an oint static */
    if (wk2 == 1 && ivar_has_nilbit(c, wcid2, wiv2)) {
      char wpfx2[128]; snprintf(wpfx2, sizeof wpfx2, "%s%s", g_cg.self.self, g_cg.self.self_deref);
      emit_ivar_write_nilbit(c, id, wcid2, wiv2, wpfx2, v, b);
    }
    else if (wk2 == 2 && civ_is_oint(c, wcid2, wiv2)) emit_oint_expr(c, v, ivt2, b);
    else if (oint_kind(ivt2) && node_may_be_nil(c, v)) refuse_nil_store(c, v, ivt2, "an instance variable write");
    else if (v_empty_array2 && ty_is_ptr_array(ivt2)) buf_puts(b, ptr_array_new_c(ivt2));
    /* `def initialize = (@a = [X.new])` into a narrowed pointer-array ivar:
       the literal builds at the slot's kind, as the statement form does */
    else if (ty_is_ptr_array(ivt2) && emit_ptr_array_build(c, v, ivt2, b)) { }
    else if (v_empty_array2 && ivt2 == TY_POLY_ARRAY) buf_puts(b, "sp_PolyArray_new()");
    else if (v_empty_array2 && array_kind(ivt2)) buf_printf(b, "sp_%sArray_new()", array_kind(ivt2));
    else if (v_empty_hash2 && ty_is_hash(ivt2)) {
      const char *hcn = ty_hash_cname(ivt2);
      if (hcn) buf_printf(b, "sp_%sHash_new()", hcn);
      else emit_expr(c, v, b);
    }
    else if (ivt2_h && rp.kind != RK_BOXED) {
      /* a shared-handle slot takes an alias RHS by handle and wraps anything
         else in a fresh handle, exactly as the statement form does; the raw
         const char * went into the sp_String * slot here (a value-position
         write, `def w(v) = (@body = v.to_s)`, #3993 / #4567). The value of the
         expression is the slot's ordinary read face below. */
      Buf srefW2; memset(&srefW2, 0, sizeof srefW2);
      /* nil is the slot's nil, as the statement form stores it; converted,
         it raised TypeError (`def initialize = (@a = nil)`) */
      if (v >= 0 && nt_kind(nt, v) == NK_NilNode) buf_puts(b, "NULL");
      else if (strbuf_seq_nil_tail(c, v)) emit_strbuf_seq_nil(c, v, b);
      else if (strbuf_slot_text(c, v, &srefW2)) {
        buf_puts(b, srefW2.p);
        free(srefW2.p);
      }
      else if (emit_strbuf_write_handle(c, v, b)) { }
      else {
        buf_puts(b, "sp_strface_h_bytes(");
        emit_str_expr(c, v, b);
        buf_puts(b, ")");
      }
      char mk3[300];
      const char *m3 = ivar_write_mark(c, id, mk3, sizeof mk3);
      buf_printf(b, "; %s%ssp_strbuf_read(%s); })", m3 ? m3 : "", m3 ? " " : "", ref2e);
      return 1;
    }
    else if (ivt2 == TY_POLY && rp.kind != RK_BOXED) emit_boxed(c, v, b);
    /* a typed array into the general Array slot the ivar widened to (an
       `o.a << nil` through its reader), rebuilt as the statement form does:
       an endless `def initialize(z) = (@a = [z])` assigned the typed array
       itself and the C did not build */
    else if (emit_array_into_poly_slot(c, ivt2, v, b)) { }
    else if (seeded_array_kind_mismatch(ivt2, rp.as_ty)) {
      /* an array of another kind into a seed-pinned array ivar: converted,
         as the statement form does */
      emit_array_store_value(c, ivt2, v, b);
    }
    else if (!ty_is_untyped(ivt2) && rp.kind == RK_BOXED) {
      /* poly rhs assigned to a typed ivar: unbox to the concrete type */
      Buf _rb; memset(&_rb, 0, sizeof _rb);
      emit_expr(c, v, &_rb);
      Buf _ck; memset(&_ck, 0, sizeof _ck);
      if (ivcls2 >= 0 && class_ivar_pinned(&c->classes[ivcls2], nm))
        emit_rbs_checked_text_nil(c, ivt2, nm, _rb.p ? _rb.p : "sp_box_nil()",
                                  class_ivar_pin_nilable(&c->classes[ivcls2], nm), &_ck);
      else buf_puts(&_ck, _rb.p ? _rb.p : "sp_box_nil()");
      emit_unbox_repr(c, repr_rendered(c, ivt2, ivt2_h), _ck.p ? _ck.p : "sp_box_nil()", b);
      free(_ck.p);
      free(_rb.p);
    }
    else {
      /* a subclass instance stored into an ancestor-typed ivar slot (#3418) */
      emit_obj_upcast_prefix(c, ivt2, repr_of(c, v).as_ty, b);
      emit_coerce_into(c, v, repr_rendered(c, ivt2, ivt2_h), CO_HOLD, "an instance variable write", b);
    }
    emit_ivar_write_result(c, id, v, ivt2, ref2e, b);
    return 1;
  }
  if (ty_k == NK_InstanceVariableOrWriteNode || ty_k == NK_InstanceVariableAndWriteNode) {
    int is_or = ty_k == NK_InstanceVariableOrWriteNode;
    const char *nm = nt_str(nt, id, "name");
    int v = nt_ref(nt, id, "value");
    Scope *cws3 = comp_scope_of(c, id);
    int cid3 = cws3 ? cws3->class_id : -1;
    if (cid3 < 0 && g_cg.self.class_body_id >= 0) cid3 = g_cg.self.class_body_id;
    /* a toplevel method's ivar is the Toplevel pseudo-class global, as in
       the statement form */
    int tl3 = cid3 < 0 && g_cg.self.ie_class_id < 0 && cws3 && !cws3->is_cmethod;
    if (tl3) cid3 = c->toplevel_class;
    HolderRef ivh3 = { .idx = -1, .r.as_ty = TY_UNKNOWN };
    /* inside an instance_eval/exec block the slot is the receiver's, as the
       plain write above reads it: the enclosing method's class has no such
       ivar, or one of another type */
    int tcid3 = ie_class_of(c, id) >= 0 ? ie_class_of(c, id) :
                cws3 && cws3->class_id < 0 && !cws3->is_cmethod && g_cg.self.ie_class_id >= 0 ? g_cg.self.ie_class_id : cid3;
    char ref3[300];
    int cls_slot3 = 0;
    if (cws3 && cws3->is_cmethod && cid3 >= 0) {
      cls_slot3 = 1;
      snprintf(ref3, sizeof ref3, "civ_%s_%s", c->classes[cid3].name, iv_c(nm + 1));
    }
    else if (ivar_class_body_slot(c, id, cws3, ref3, sizeof ref3)) {
      cls_slot3 = 1;
    }
    else if (tl3 && cid3 >= 0) {
      cls_slot3 = 1;
      snprintf(ref3, sizeof ref3, "civ_toplevel_%s", iv_c(nm + 1));
    }
    else
      snprintf(ref3, sizeof ref3, "%s%siv_%s", g_cg.self.self, g_cg.self.self_deref, iv_c(nm + 1));
    if (ie_class_of(c, id) >= 0) cls_slot3 = 0;
    if (tcid3 >= 0) {
      holder_ivar(c, id, tcid3, cls_slot3, &ivh3);
      /* an ivar only nil is written to has no slot, here or in a subclass
         the method can run on: it is nil, so `||=` answers the value it runs
         (the nil it writes, a frozen receiver refusing the write) and `&&=`
         answers nil without running it. Read as a field, the C named a
         member the struct does not have.
         (register_locals now gives `@x ||= v` a slot, so this is mostly the `&&=` form) */
      /* (an instance method's only: a class body's ivar is the class's, its
         storage a civ_ static) */
      if (ivh3.idx < 0 && cws3 && cws3->class_id >= 0 && !cws3->is_cmethod && !tl3 && repr_as_ty(c, v) == TY_NIL &&
               !ivar_slot_below(c, tcid3, nm)) {
        if (!is_or) { emit_slot_nil_read(c, repr_as_ty(c, id), b); return 1; }
        Buf fz; memset(&fz, 0, sizeof fz);
        emit_frozen_obj_guard(c, tcid3, g_cg.self.self ? g_cg.self.self : "self", &fz);
        if (!fz.p) { emit_expr(c, v, b); return 1; }
        int t = ++g_tmp;
        buf_printf(b, "({ __auto_type _t%d = ", t);
        emit_expr(c, v, b);
        buf_printf(b, "; %s_t%d; })", fz.p, t);
        free(fz.p);
        return 1;
      }
    }
    char mk3[300];
    const char *m3 = ivar_write_mark(c, id, mk3, sizeof mk3);
    /* boxed where the slot holds the rule's handle (the handle mark): the
       handle itself */
    /* the store into an object's own slot is a write like `@x = v`'s: a frozen receiver refuses it, where it runs */
    Buf fz; memset(&fz, 0, sizeof fz);
    if (tcid3 >= 0 && strncmp(ref3, "civ_", 4) != 0) emit_frozen_obj_guard(c, tcid3, g_cg.self.self ? g_cg.self.self : "self", &fz);
    const char *sv_guard = g_cg.fn.orw_store_guard;
    g_cg.fn.orw_store_guard = fz.p;
    emit_ivar_orw_value(c, id, ivh3.r, ref3, v, is_or, m3, b);
    g_cg.fn.orw_store_guard = sv_guard;
    free(fz.p);
    return 1;
  }
  if (ty_k == NK_LocalVariableOrWriteNode || ty_k == NK_LocalVariableAndWriteNode) {
    int is_or = ty_k == NK_LocalVariableOrWriteNode;
    const char *nm = nt_str(nt, id, "name");
    int v = nt_ref(nt, id, "value");
    LocalVar *lv = scope_local(comp_scope_of(c, id), nm);
    TyKind t = lv ? lv->type : TY_UNKNOWN;
    /* the local as every other write names it: a captured one lives in its
       cell (`(*_cell_x)`), an inlined one under its renamed C name */
    /* a number local given a boxed value (`u = (v &&= z)`, z boxed) answers
       a boxed value, as its type says: the local's number, or nil when its
       nil flag is set */
    static int orw_boxing_id = -1;
    if ((ty_is_int_or_float(t)) && repr_of(c, id).kind == RK_BOXED && orw_boxing_id != id) {
      int sv = orw_boxing_id; orw_boxing_id = id;
      buf_printf(b, "%s(", slot_is_oint(lv) ? oint_box(t) : ty_box_fn(t));
      emit_expr_node(c, id, b);
      buf_puts(b, ")");
      orw_boxing_id = sv;
      return 1;
    }
    char lhs[300];
    { Buf lr; memset(&lr, 0, sizeof lr); emit_local_ref(c, id, nm, &lr);
      snprintf(lhs, sizeof lhs, "%s", lr.p ? lr.p : ""); free(lr.p); }
    char cond[400];
    if (t == TY_POLY) {
      snprintf(cond, sizeof cond, "%ssp_poly_truthy(%s)", is_or ? "!" : "", lhs);
      emit_orw_guard(c, v, t, cond, lhs, 1, 0, b);
    }
    else if (t == TY_BOOL) {
      snprintf(cond, sizeof cond, "%s%s", is_or ? "!" : "", lhs);
      emit_orw_guard(c, v, t, cond, lhs, 1, 0, b);
    }
    else if (t == TY_SYMBOL) {
      /* nilable symbol: (sp_sym)-1 is the nil sentinel */
      snprintf(cond, sizeof cond, "%s %s= (sp_sym)-1", lhs, is_or ? "=" : "!");
      emit_orw_guard(c, v, t, cond, lhs, 1, 0, b);
    }
    else if (!is_or) {
      /* `x &&= v` assigns only when x is not nil, as the statement form
         tests (a slot with no nil representation always assigns) */
      Buf nb; memset(&nb, 0, sizeof nb);
      if (local_nil_test(c, lv, lhs, &nb)) {
        /* through emit_assign, as `||=` below: a nil or boxed value takes
           the coercion the plain `x = v` does (nil, not 0) */
        Buf apre, abody;
        memset(&apre, 0, sizeof apre); memset(&abody, 0, sizeof abody);
        CgPre sv_pre = cg_pre_enter(&apre, 0);
        emit_assign(c, id, &abody, 0);
        cg_pre_leave(sv_pre);
        buf_printf(b, "({ if (!(%s)) { ", nb.p);
        buf_drain_to(&apre, b);
        buf_drain_to(&abody, b);
        buf_puts(b, " } ");
        emit_local_orw_result(c, id, lv, lhs, b);
        buf_puts(b, "; })");
      }
      else emit_orw_guard(c, v, t, NULL, lhs, 1, 0, b);
      free(nb.p);
    }
    else {
      /* `x ||= v` in value position on a slot that can hold nil (see
         local_nil_test): the old bare read assumed every non-poly local was
         already truthy and dropped the assignment entirely (#3388). */
      Buf rb; memset(&rb, 0, sizeof rb); emit_local_ref(c, id, nm, &rb);
      Buf nb; memset(&nb, 0, sizeof nb);
      if (rb.p && local_nil_test(c, lv, rb.p, &nb)) {
        Buf apre, abody;
        memset(&apre, 0, sizeof apre); memset(&abody, 0, sizeof abody);
        CgPre sv_pre = cg_pre_enter(&apre, 0);
        emit_assign(c, id, &abody, 0);
        cg_pre_leave(sv_pre);
        buf_printf(b, "({ if (%s) { ", nb.p);
        buf_drain_to(&apre, b);
        buf_drain_to(&abody, b);
        buf_puts(b, " } ");
        emit_local_orw_result(c, id, lv, rb.p, b);
        buf_puts(b, "; })");
      }
      else buf_puts(b, lhs);
      free(nb.p); free(rb.p);
    }
    return 1;
  }
  return 0;
}

/* Instance-variable reads, class- and global-variable reads and writes, and the $1 / $& references (emit_expr_node's arms, in their order) */
/* A read of a shared-mutable String slot (an ivar's or a global's, `sref`):
   yields the handle when `want_handle` is set, else borrows its bytes. */
static void emit_strbuf_slot_read(int want_handle, const char *sref, Buf *b) {
  if (want_handle) buf_puts(b, sref);
  else str_read_handle(b, sref);
}

/* The same for a slot read at node `id` that is not a variable's (a Struct
   member's `s[:a]`), keeping the handle when a native consumer asks for it. */
void emit_strbuf_node_read(Compiler *c, int id, const char *sref, Buf *b) {
  emit_strbuf_slot_read(native_handle_wanted(c, id), sref, b);
}

/* A read of a class variable that neither the class it is looked up from
   nor an ancestor or mixin declares (no write anywhere registers it there):
   CRuby raises NameError when the read runs, its receiver the class and its
   name the variable's, or RuntimeError at main's top level, where every
   class variable access raises (emit_cvar_name_error). Valued as the
   read's dead tail. */
void emit_cvar_undeclared_raise(Compiler *c, int id, const HolderRef *h, Buf *b) {
  if (h->cid == c->toplevel_class)
    buf_puts(b, "(sp_raise_cls(\"RuntimeError\", \"class variable access from toplevel\"), ");
  else {
    buf_puts(b, "(");
    emit_cvar_name_error(c, h->cid, h->name, b);
    buf_puts(b, ", ");
  }
  buf_printf(b, "%s)", raise_tail_value(repr_as_ty(c, id)));
}

/* Table-driven emission for builtin scoped constants and predefined globals. */
enum {
  SC_RAW = 0,     /* buf_puts(b, val) */
  SC_STR,         /* emit_str_literal(b, val) */
  SC_FROZEN_STR,  /* emit_str_literal_src(b, val, strlen(val), 1) */
  SC_ORS,         /* g_uses_ors ? "sp_ors" : "((const char *)NULL)" */
  SC_RS,          /* g_writes_rs ? "sp_rs_default()" : emit_str_literal(b, "\n") */
};

typedef struct {
  const char *key;
  const char *val;
  uint8_t kind;
} BuiltinScopedConstRow;

static int emit_scoped_const_table(const BuiltinScopedConstRow *tbl, size_t n, const char *s, Buf *b) {
  if (!s) return 0;
  for (size_t i = 0; i < n; i++) {
    if (!sp_streq(s, tbl[i].key)) continue;
    switch (tbl[i].kind) {
    case SC_RAW:        buf_puts(b, tbl[i].val); break;
    case SC_STR:        emit_str_literal(b, tbl[i].val); break;
    case SC_FROZEN_STR: emit_str_literal_src(b, tbl[i].val, strlen(tbl[i].val), 1); break;
    case SC_ORS:        buf_puts(b, g_cgp.uses_ors ? "sp_ors" : "((const char *)NULL)"); break;
    case SC_RS:
      if (g_cgp.writes_rs) buf_puts(b, "sp_rs_default()");
      else emit_str_literal(b, "\n");
      break;
    }
    return 1;
  }
  return 0;
}

#define EMIT_SCOPED_CONST(tbl, s, b) emit_scoped_const_table((tbl), sizeof(tbl) / sizeof((tbl)[0]), (s), (b))

static int emit_backref_gvar(const char *s, Buf *b) {
  static const BuiltinScopedConstRow rows[] = {
    {"$~", "sp_re_last_matchdata()", SC_RAW},
    {"$&", "sp_re_match_str",        SC_RAW},
    {"$`", "sp_re_pre_match()",      SC_RAW},
    {"$'", "sp_re_post_match()",     SC_RAW},
    /* last group that participated: scan captures[] backwards */
    {"$+", "({ int _bri = 9; while (_bri > 0 && !sp_re_captures[_bri-1]) _bri--; _bri > 0 ? sp_re_captures[_bri-1] : NULL; })", SC_RAW},
  };
  return EMIT_SCOPED_CONST(rows, s, b);
}

static int emit_math_const(const char *s, Buf *b) {
  static const BuiltinScopedConstRow rows[] = {
    {"PI", "SP_FLT_PI", SC_RAW},
    {"E",  "SP_FLT_E",  SC_RAW},
  };
  return EMIT_SCOPED_CONST(rows, s, b);
}

static int emit_ivar_cvar_gvar_expr(Compiler *c, int id, Buf *b, const NodeTable *nt, NodeKind ty_k) {
  if (ty_k == NK_InstanceVariableReadNode) {
    const char *nm = nt_str(nt, id, "name");  /* "@x" */
    if (ie_nil_ivar_read(c, id)) {
      TyKind it = repr_as_ty(c, id);
      /* the read's form: its oint where the dispatcher takes one */
      int want_ni = g_oint_read; g_oint_read = 0;
      if ((want_ni || repr_opt_producer(c, id)) && oint_kind(it)) buf_puts(b, oint_nil(it));
      else emit_slot_nil_read(c, it, b);
      return 1;
    }
    /* a shared-mutable string slot: borrows its current contents (NULL stays nil) */
    { Buf srefI; memset(&srefI, 0, sizeof srefI);
      int is_sb = strbuf_slot_text(c, id, &srefI);
      if (is_sb) {
        emit_strbuf_slot_read(0, srefI.p, b);
        free(srefI.p);
        return 1;
      } }
    /* the slot: an object field through the receiver prefix (`self->`,
       `_t3.`), or a class-level / top-level static. A field with a nil bit
       read as its sp_oint pairs the value with its bit; an oint static read
       as a plain scalar is its `.v`. */
    int want_o = g_oint_read; g_oint_read = 0;
    char pfx[128]; pfx[0] = 0;
    int is_static = 0, is_nil = 0;
    Buf ref; memset(&ref, 0, sizeof ref);
    /* which object the read names is holder_ivar_side's answer: the class's
       own static (a class method, a class or module body with the blocks
       written there, main), nil when the class holds no such ivar; or a
       field of the instance (an instance method, an instance_eval splice's
       receiver), nil when neither the class nor an ancestor lays one out
       (the struct has no field for it, and the class's own ivar of that
       name is not the object's) */
    HolderRef h;
    if (!holder_of_node_slot(c, id, &h)) {
      snprintf(pfx, sizeof pfx, "%s%s", g_cg.self.self, g_cg.self.self_deref);
      buf_printf(&ref, "%siv_%s", pfx, iv_c(nm + 1));
    }
    else if (h.cls_slot) {
      if (h.idx >= 0) { holder_slot_buf(c, &h, &ref); is_static = 1; }
      else is_nil = 1;
    }
    else {
      int has = 0;
      for (int k = h.cid; k >= 0 && !has; k = c->classes[k].parent)
        has = holder_ivar_slot(c, k, nm, IVS_INST, NULL);
      if (!has) is_nil = 1;
      else { snprintf(pfx, sizeof pfx, "%s%s", g_cg.self.self, g_cg.self.self_deref); holder_slot_buf(c, &h, &ref); }
    }
    if (is_nil) {
      TyKind it = repr_as_ty(c, id);
      /* the read's form: its oint where the dispatcher takes one (the
         node answers oint, or the leaf was asked for it) */
      if ((want_o || repr_opt_producer(c, id)) && oint_kind(it)) buf_puts(b, oint_nil(it));
      else emit_slot_nil_read(c, it, b);
    }
    else {
      int icid, iiv;
      int sk = ivar_node_slot(c, id, &icid, &iiv);
      TyKind it = sk > 0 ? c->classes[icid].ivar_types[iiv] : TY_UNKNOWN;
      if (sk == 1 && ivar_has_nilbit(c, icid, iiv) && want_o) {
        char bt[160];
        ivar_nilbit_test(c, icid, iiv, pfx, bt, sizeof bt);
        buf_printf(b, "((%s){ %s, %s != 0 })", oint_ctype(it), ref.p ? ref.p : "", bt);
      }
      else if (is_static && sk == 2 && civ_is_oint(c, icid, iiv) && !want_o)
        buf_printf(b, "%s.v", ref.p ? ref.p : "");
      /* a class-level static the slot lookup did not place (an inherited
         class method reading its class's ivar): the static is the oint */
      else if (is_static && sk != 2 && oint_kind(repr_as_ty(c, id)) && !want_o)
        buf_printf(b, "%s.v", ref.p ? ref.p : "");
      /* a field with no nil bit read where its oint is wanted (an
         instance_eval tail typed for any receiver): the value, never nil */
      else if (want_o && !is_static && sk == 1 && oint_kind(it))
        buf_printf(b, "%s(%s)", oint_of(it), ref.p ? ref.p : "");
      else buf_puts(b, ref.p ? ref.p : "");
    }
    free(ref.p);
    return 1;
  }
  if (ty_k == NK_ClassVariableReadNode) {
    HolderRef h;
    int held = holder_of_node_in(c, id, g_cg.self.class_body_id, &h);
    if (held && cvar_holder_unset(c, &h)) {
      emit_cvar_undeclared_raise(c, id, &h, b);
      return 1;
    }
    if (held && h.idx >= 0) {
      /* a class variable holding the shared handle */
      Buf sref; memset(&sref, 0, sizeof sref);
      /* a variable the program removes may be unset where it is read:
         CRuby's NameError then (remove_class_variable) */
      const char *rnm = nt_str(nt, id, "name");
      int chk = h.cid >= 0 && cvar_removed_somewhere(c, rnm);
      if (holder_static_handle_buf(c, id, &sref)) {
        if (chk) {
          buf_printf(b, "((cvar_%s_%s__set ? (void)0 : ", c->classes[h.cid].name, rnm + 2);
          emit_cvar_name_error(c, h.cid, rnm, b);
          buf_puts(b, "), ");
        }
        emit_strbuf_slot_read(0, sref.p, b);
        if (chk) buf_puts(b, ")");
        free(sref.p);
        return 1;
      }
      holder_slot_buf(c, &h, &sref);
      if (chk) {
        buf_printf(b, "((cvar_%s_%s__set ? (void)0 : ", c->classes[h.cid].name, rnm + 2);
        emit_cvar_name_error(c, h.cid, rnm, b);
        buf_puts(b, "), ");
      }
      buf_puts(b, sref.p);
      if (chk) buf_puts(b, ")");
      free(sref.p);
      /* an oint static read as a plain scalar is its value */
      { int want = g_oint_read; g_oint_read = 0;
        if (cvar_is_oint(c, h.cid, h.idx) && !want) buf_puts(b, ".v"); }
      return 1;
    }
    unsupported(c, id, held ? "class variable read beside a class_variable_set Spinel cannot place"
                            : "class variable read (no class scope)");
  }
  if (ty_k == NK_ClassVariableWriteNode) {  /* in value position: yields the assigned value */
    const char *nm = nt_str(nt, id, "name");
    int v = nt_ref(nt, id, "value");
    HolderRef h;
    if (!holder_of_node_in(c, id, g_cg.self.class_body_id, &h)) { unsupported(c, id, "class variable write (no class scope)"); return 1; }
    int cid = h.cid, idx = h.idx;
    TyKind ct = idx >= 0 ? c->classes[cid].cvar_types[idx] : TY_INT;
    Buf sref; memset(&sref, 0, sizeof sref);
    holder_slot_buf(c, &h, &sref);
    buf_printf(b, "(%s = ", sref.p);
    /* a class variable holding the shared handle; the
       value is its read */
    if (h.r.handle) {
      if (nt_kind(nt, v) == NK_NilNode) buf_puts(b, "NULL");
      else emit_strbuf_value(c, v, b);
      emit_cvar_set_flag_after(c, cid, nm, b);
      buf_puts(b, ", ");
      emit_strbuf_slot_read(0, sref.p, b);
      buf_puts(b, ")");
      free(sref.p);
      return 1;
    }
    /* an Integer or Float class variable some write leaves nil in: its oint;
       the write's value is the slot's oint where the write can be nil, its
       value otherwise */
    if (cvar_is_oint(c, cid, idx)) {
      emit_oint_expr(c, v, ct, b);
      emit_cvar_set_flag_after(c, cid, nm, b);
      buf_printf(b, repr_opt_producer(c, id) ? ", %s)" : ", %s.v)", sref.p);
      free(sref.p);
      return 1;
    }
    if (oint_kind(ct) && node_may_be_nil(c, v)) refuse_nil_store(c, v, ct, "a class variable write");
    if (emit_empty_container_for_slot(c, v, ct, b)) { /* emitted at the slot's type */ }
    else if (ct == TY_POLY) emit_boxed(c, v, b);
    else if (emit_array_into_poly_slot(c, ct, v, b)) { }
    /* the slot's nil, as the statement form writes it: an endless `def
       self.b = (@@x = nil)` stored the numeric 0 a bare NilNode renders as */
    else if (nt_kind(nt, v) == NK_NilNode && nil_value(ct)) buf_puts(b, nil_value(ct));
    /* a boxed value into a slot typed by its other writes (a writer's
       parameter reached through a `self.class.x =` dispatch, which boxes
       what it passes) is unboxed into the slot, as an ivar's is */
    else if (repr_of(c, v).kind == RK_BOXED && ct != TY_UNKNOWN) {
      Buf vb = expr_buf(c, v); emit_unbox_text(c, ct, vb.p ? vb.p : "sp_box_nil()", b); free(vb.p);
    }
    else emit_coerce(c, v, ct, CO_HOLD, "a class variable write", b);
    emit_cvar_set_flag_after(c, cid, nm, b);
    buf_puts(b, ")");
    free(sref.p);
    return 1;
  }
  if (ty_k == NK_GlobalVariableOperatorWriteNode) {
    /* `$g += v` as a value: parenthesized assignment yielding the updated
       slot, the same shapes as the statement form (string + concatenates). */
    HolderRef gh;
    if (!holder_of_node_in(c, id, g_cg.self.class_body_id, &gh)) { unsupported(c, id, "global variable op-write (unregistered global)"); return 1; }
    LocalVar *lv = gh.lv;
    const char *rn = lv->name;
    const char *op = nt_str(nt, id, "binary_operator");
    int v = nt_ref(nt, id, "value");
    char gref[256]; snprintf(gref, sizeof gref, "gv_%s", rn);
    /* a global holding the shared handle: `+=` makes a new String, and the
       value is its read */
    if (gh.r.handle && op && is_plus_op(op)) {
      buf_printf(b, "({ gv_%s = sp_String_new_shared(sp_str_concat(sp_String_cstr(gv_%s), ", rn, rn);
      emit_str_expr(c, v, b);
      buf_printf(b, ")); sp_String_cstr(gv_%s); })", rn);
    }
    else if (emit_array_op_assign_value(c, gref, lv->type, op, v, b)) { }
    else if (emit_poly_op_assign_value(c, gref, lv->type, op, v, b)) { }
    else if (emit_scalar_op_assign_value(c, gref, lv->type, op, v, gh.r.kind == RK_OPT, id, b)) { }
    else {
      buf_printf(b, "(gv_%s %s= ", rn, op ? op : "+");
      emit_coerce_slot(c, v, lv, CO_HOLD, "the operand of an `op=`", b); buf_puts(b, ")");
    }
    return 1;
  }
  if (ty_k == NK_GlobalVariableWriteNode) {
    /* `$g = v` as a value: ({ <the write>; gv_g; }) -- the statement form
       builds the slot's value, and the slot is the expression's value */
    const char *nm = nt_str(nt, id, "name");
    /* a version cell no emitted code reads is not declared, nor written
       (ver_cells_settle): the write in a value position (`(attr_reader :a)
       if c`) is its value, as the statement form is nothing */
    if (cplan_cell_write_dropped(c, id)) {
      int rv = nt_ref(nt, id, "value");
      HolderRef gh;
      if (rv >= 0 && nm && nm[0] && holder_gvar(c, nm + 1, &gh))
        emit_coerce(c, rv, gh.lv->type, CO_HOLD, "a version cell's write", b);
      else buf_puts(b, "0");
      return 1;
    }
    /* `$/ = s` as a value: the String, which $/ holds a frozen copy of */
    if (nm && sp_streq(nm, "$/")) {
      int rv = nt_ref(nt, id, "value");
      if (rv >= 0 && repr_as_ty(c, rv) == TY_STRING) {
        int rt = ++g_tmp;
        buf_printf(b, "({ const char *_t%d = ", rt); emit_expr(c, rv, b);
        buf_printf(b, "; SP_GC_ROOT_STR(_t%d); sp_rs_store(_t%d); _t%d; })", rt, rt, rt);
        return 1;
      }
    }
    /* `$0 = v` as a value: the program name after the write */
    if (nm && is_program_name_global(nm)) {
      /* a String value is the expression's value; $0 holds a frozen copy */
      int pv = nt_ref(nt, id, "value");
      if (pv >= 0 && repr_as_ty(c, pv) == TY_STRING) {
        int pt = ++g_tmp;
        buf_printf(b, "({ const char *_t%d = ", pt); emit_expr(c, pv, b);
        buf_printf(b, "; SP_GC_ROOT_STR(_t%d); sp_program_name = sp_program_name_of(_t%d); _t%d; })", pt, pt, pt);
        return 1;
      }
      buf_puts(b, "({ ");
      emit_stmt_inner(c, id, b, 0);
      buf_puts(b, "sp_program_name; })");
      return 1;
    }
    HolderRef gh;
    if (!holder_of_node_in(c, id, g_cg.self.class_body_id, &gh)) { unsupported(c, id, "global variable write (unregistered global)"); return 1; }
    LocalVar *lv = gh.lv;
    const char *rn = lv->name;
    buf_puts(b, "({ ");
    /* (a version cell's write for one class: under its test, emit_ver_cell_cls_write, where the definer call it
       follows runs no code and ends a branch whose value is the method's) */
    if (!emit_ver_cell_cls_write(c, id, b, 0)) emit_stmt_inner(c, id, b, 0);
    if (gh.r.handle) {
      /* a global holding the shared handle: the handle where a handle is
         asked for, else its read face */
      char sref[256]; snprintf(sref, sizeof sref, "gv_%s", rn);
      emit_strbuf_slot_read(0, sref, b);
      buf_puts(b, "; })");
    }
    /* the write's value: an oint global's oint where the write can be nil,
       its value otherwise */
    else buf_printf(b, gh.r.kind == RK_OPT && !repr_opt_producer(c, id) ? "gv_%s.v; })" : "gv_%s; })", rn);
    return 1;
  }
  if (ty_k == NK_ConstantWriteNode) {
    /* `m(A = v)` / `(A = v) + 1`: ({ <the write>; cst_A; }) -- the statement
       form sets the constant, and the constant is the expression's value */
    HolderRef ch;
    int has_ch = holder_of_node_in(c, id, g_cg.self.class_body_id, &ch);
    LocalVar *cv = has_ch ? ch.lv : NULL;
    const char *nm = cv ? cv->name : const_key_at(c, id);
    /* a class builder's write (`K = Class.new do ... end`, one the record
       opens its class at: elab_header_class) is emitted where it stands,
       once (emit_builder_write); its value, the class, is not made where a
       run of the write would make a new one */
    if (elab_header_class(c, id, NULL, NULL) >= 0) {
      unsupported_feature(c, id, "a constant's Class.new or Module.new used as a value (the value of a "
                                 "block, a lambda or an expression) is not supported: assign it on a line of its own");
      return 1;
    }
    if (!comp_const_write_valued(cv)) {
      char msg[400];
      snprintf(msg, sizeof msg, "`%s = ...` used as a value is not supported for a constant holding this kind of "
               "value; assign %s on a line of its own and use %s", nm ? nm : "?", nm ? nm : "it", nm ? nm : "it");
      unsupported_feature(c, id, msg);
      return 1;
    }
    buf_puts(b, "({ ");
    emit_stmt_inner(c, id, b, 0);
    if (ch.r.handle) {
      Buf ref = {0};
      buf_printf(&ref, "cst_%s", nm);
      emit_strbuf_slot_read(0, ref.p, b);
      free(ref.p);
    } else buf_printf(b, "cst_%s", nm);
    buf_puts(b, "; })");
    return 1;
  }
  if (ty_k == NK_GlobalVariableOrWriteNode || ty_k == NK_GlobalVariableAndWriteNode) {
    HolderRef gh;
    if (!holder_of_node_in(c, id, g_cg.self.class_body_id, &gh)) { unsupported(c, id, "global variable or/and-write (unregistered global)"); return 1; }
    LocalVar *lv = gh.lv;
    const char *rn = lv->name;
    char gref[256]; snprintf(gref, sizeof gref, "gv_%s", rn);
    int is_or = nt_kind(nt, id) == NK_GlobalVariableOrWriteNode;
    char gnt[300];
    int optional = gh.r.kind == RK_OPT;
    if (optional) snprintf(gnt, sizeof gnt, "%s.nil", gref);
    emit_slot_orw_value(c, gh.r, gref, nt_ref(nt, id, "value"), is_or,
                        optional ? gnt : NULL, -1, -1, NULL, NULL, b);
    return 1;
  }
  if (ty_k == NK_ClassVariableOperatorWriteNode) {
    const char *op = nt_str(nt, id, "binary_operator");
    int v = nt_ref(nt, id, "value");
    HolderRef h;
    if (!holder_of_node_in(c, id, g_cg.self.class_body_id, &h)) { unsupported(c, id, "class variable op-write (no class scope)"); return 1; }
    /* (the read an op-write starts with, of a variable no write declares) */
    if (cvar_holder_unset(c, &h)) { emit_cvar_undeclared_raise(c, id, &h, b); return 1; }
    TyKind ct = h.idx >= 0 ? h.r.as_ty : TY_INT;
    Buf ref; memset(&ref, 0, sizeof ref);
    holder_slot_buf(c, &h, &ref);
    /* (one representation: a handle slot takes the new String in its face) */
    if (h.r.handle && op && sp_streq(op, "+")) {
      buf_printf(b, "({ %s = sp_String_plus_cstr(%s, ", ref.p, ref.p);
      emit_str_expr(c, v, b); buf_puts(b, "); ");
      emit_strbuf_node_read(c, id, ref.p, b);
      buf_puts(b, "; })");
    }
    else if (emit_array_op_assign_value(c, ref.p, ct, op, v, b)) { }
    else if (emit_poly_op_assign_value(c, ref.p, ct, op, v, b)) { }
    else if (emit_scalar_op_assign_value(c, ref.p, ct, op, v, h.r.kind == RK_OPT, id, b)) { }
    else {
      buf_printf(b, "(%s %s= ", ref.p, op ? op : "+");
      emit_coerce(c, v, ct, CO_HOLD, "the operand of an `op=`", b); buf_puts(b, ")");
    }
    free(ref.p);
    return 1;
  }
  if (ty_k == NK_ClassVariableOrWriteNode) {
    const char *nm = nt_str(nt, id, "name");
    int v = nt_ref(nt, id, "value");
    HolderRef h;
    if (!holder_of_node_in(c, id, g_cg.self.class_body_id, &h)) { unsupported(c, id, "class variable or-write (no class scope)"); return 1; }
    int cid = h.cid;
    Buf ref; memset(&ref, 0, sizeof ref);
    holder_slot_buf(c, &h, &ref);
    TyKind ot = h.idx >= 0 ? c->classes[cid].cvar_types[h.idx] : TY_UNKNOWN;
    /* a class variable holding the shared handle, as the
       statement form (the raw String went into its sp_String * slot) */
    if (h.idx >= 0 && repr_of_cvar(c, cid, h.idx).handle) {
      emit_strbuf_orw_share_value(c, ref.p, v, 1, cid, nm, NULL, NULL, b);
      free(ref.p);
      return 1;
    }
    int oo = oint_kind(ot) && h.idx >= 0 && cvar_is_oint(c, cid, h.idx);
    buf_puts(b, "(");
    if (oint_kind(ot) && !oo) buf_puts(b, "1");   /* a plain number is never nil: `||=` never stores */
    else emit_slot_truthy(ot, ref.p, b);
    buf_printf(b, " ? %s : (%s = ", ref.p, ref.p);
    if (ot == TY_POLY) emit_boxed(c, v, b);
    else if (oo) emit_oint_expr(c, v, ot, b);
    /* (an object of a class below the variable's: the slot's store spells the cast) */
    else if (repr_of(c, v).kind != RK_BOXED && slot_takes_subclass(c, ot, repr_as_ty(c, v))) emit_expr_slot(c, v, ot, b);
    else emit_expr(c, v, b);
    emit_cvar_set_flag_after(c, cid, nm, b);
    buf_puts(b, "))");
    free(ref.p);
    return 1;
  }
  if (ty_k == NK_ClassVariableAndWriteNode) {
    int v = nt_ref(nt, id, "value");
    const char *nm = nt_str(nt, id, "name");
    HolderRef h;
    if (!holder_of_node_in(c, id, g_cg.self.class_body_id, &h)) { unsupported(c, id, "class variable and-write (no class scope)"); return 1; }
    if (cvar_holder_unset(c, &h)) { emit_cvar_undeclared_raise(c, id, &h, b); return 1; }
    Buf ref; memset(&ref, 0, sizeof ref);
    holder_slot_buf(c, &h, &ref);
    TyKind at = h.idx >= 0 ? c->classes[h.cid].cvar_types[h.idx] : TY_UNKNOWN;
    if (h.idx >= 0 && repr_of_cvar(c, h.cid, h.idx).handle) {   /* as `||=` */
      emit_strbuf_orw_share_value(c, ref.p, v, 0, h.cid, nm, NULL, NULL, b);
      free(ref.p);
      return 1;
    }
    int ao = oint_kind(at) && h.idx >= 0 && cvar_is_oint(c, h.cid, h.idx);
    buf_puts(b, "(");
    if (oint_kind(at) && !ao) buf_puts(b, "1");   /* a plain number is never nil: `&&=` always stores */
    else emit_slot_truthy(at, ref.p, b);
    buf_printf(b, " ? (%s = ", ref.p);
    if (at == TY_POLY) emit_boxed(c, v, b);
    else if (ao) emit_oint_expr(c, v, at, b);
    else if (repr_of(c, v).kind != RK_BOXED && slot_takes_subclass(c, at, repr_as_ty(c, v))) emit_expr_slot(c, v, at, b);
    else emit_expr(c, v, b);
    buf_printf(b, ") : %s)", ref.p);
    free(ref.p);
    return 1;
  }
  if (ty_k == NK_GlobalVariableReadNode) {
    const char *nm = nt_str(nt, id, "name");
    /* predefined punctuation globals: $/ is the record separator "\n"; $! / $; /
       $, read nil (spinel doesn't honor the split/print-sep defaults) */
    /* A program that REASSIGNS $stdout / $stderr gets a real global for it
       (gv_stdout / gv_stderr, NULL until the assignment runs). Reading the
       stream has to consult that global, or `$stderr = $stdout` writes to the
       real stderr anyway and `$stderr == $stdout` answers false (#3406).
       A program that never assigns has no such global and emits as before. */
    if (nm && (is_standard_output_global(nm))) {
      const char *base = sp_streq(nm, "$stdout") ? "sp_io_stdout()" : "sp_io_stderr()";
      HolderRef sh;
      LocalVar *sv = holder_of_node_slot(c, id, &sh) ? sh.lv : NULL;
      if (sv && sv->type == TY_IO)
        buf_printf(b, "(gv_%s ? gv_%s : %s)", sv->name, sv->name, base);
      /* a slot that can hold a non-IO (`$stdout = StringIO.new`) is boxed;
         nil there means never assigned, which reads as the stream itself
         (assigning nil raises TypeError in Ruby) */
      else if (std_stream_boxed(c, nm)) {
        const char *rn = sv && sv->type == TY_POLY ? sv->name : nm + 1;
        buf_printf(b, "(sp_poly_nil_p(gv_%s) ? sp_box_nullable_obj((void *)(%s), SP_BUILTIN_IO) : gv_%s)", rn, base, rn);
      }
      else buf_puts(b, base);
      return 1;
    }
    static const BuiltinScopedConstRow gvar_rows[] = {
      {"$stdin", "sp_io_stdin()",            SC_RAW},
      {"$-i",    "sp_argf_inplace",          SC_RAW},
      {"$\\",    NULL,                       SC_ORS},
      {"$/",     NULL,                       SC_RS},
      {"$?",     "sp_last_process_status()", SC_RAW},
      {"$$",     "((sp_int)getpid())",       SC_RAW},
      {"$;",     "0",                        SC_RAW},
      {"$,",     "0",                        SC_RAW},
    };
    if (EMIT_SCOPED_CONST(gvar_rows, nm, b)) return 1;
    if (nm && (is_program_name_global(nm))) { buf_puts(b, "sp_program_name"); return 1; }
    if (is_loaded_features_global(nm)) { buf_puts(b, "sp_get_loaded_features()"); return 1; }
    if (is_load_path_global(nm)) { buf_puts(b, "sp_get_load_path()"); return 1; }
    if (is_errinfo_gvar_name(nm)) { buf_puts(b, "((sp_Exception *)sp_errinfo())"); return 1; }
    /* regex match globals that Prism may emit as GlobalVariableReadNode */
    if (emit_backref_gvar(nm, b)) return 1;
    HolderRef gh;
    if (holder_of_node(c, id, &gh)) {
      LocalVar *gv = gh.lv;
      const char *rn = gv->name;
      /* a global holding the shared handle (#6765) */
      if (gh.r.handle) {
        char sref[256]; snprintf(sref, sizeof sref, "gv_%s", rn);
        emit_strbuf_slot_read(0, sref, b);
        return 1;
      }
      /* an oint global read as a plain scalar is its value */
      int want = g_oint_read; g_oint_read = 0;
      buf_printf(b, gh.r.kind == RK_OPT && !want ? "gv_%s.v" : "gv_%s", rn);
      return 1;
    }
    unsupported(c, id, "global variable read");
  }
  if (ty_k == NK_NumberedReferenceReadNode) {
    /* $1..$9 -> the n-th capture of the last match (NULL when absent) */
    long long n = nt_int(nt, id, "number", 0);
    if (n >= 1 && n <= 9) buf_printf(b, "sp_re_captures[%lld]", n);
    else buf_puts(b, "NULL");
    return 1;
  }
  if (ty_k == NK_BackReferenceReadNode) {
    const char *nm = nt_str(nt, id, "name");
    if (!emit_backref_gvar(nm, b)) buf_puts(b, "NULL");
    return 1;
  }
  return 0;
}

/* The name CRuby's NameError gives constant nm a bare read at node id does not
   find: under the class whose body is the read's lexical scope, a method's
   being its def's (elab_cvar_cref_at: a builder's or an eval form's block
   pushes none), and nm alone at the top level or for Object. */
static const char *const_missing_name(Compiler *c, int id, const char *nm, char *buf, size_t cap) {
  int k = elab_cvar_cref_at(c, id);
  const char *rn = k >= 0 && k < c->nclasses ? class_ruby_name(c, k) : NULL;
  if (!rn || is_object_root(rn)) return nm;
  snprintf(buf, cap, "%s::%s", rn, nm);
  return buf;
}

/* Does constant path seg name nothing because the scope its parent names, a
   class or module of the program, holds no such constant (the record's
   answer)? Then CRuby's NameError names that scope by its Ruby name
   (Item::Outer::Inner for Outer::Inner read in Item), written to out. */
static int const_path_scope_lacks(Compiler *c, int seg, char *out, size_t cap) {
  int scope = -1;
  const char *nm = nt_kind(c->nt, seg) == NK_ConstantPathNode ? nt_str(c->nt, seg, "name") : NULL;
  if (!nm || !elab_path_names_none(c, seg, &scope) || scope < 0 || scope >= c->nclasses) return 0;
  /* (the leaf as written, not the name a pass renamed it to) */
  if (nt_str(c->nt, seg, "written_name")) nm = nt_str(c->nt, seg, "written_name");
  else if (nt_str(c->nt, seg, "qc_orig_name")) nm = nt_str(c->nt, seg, "qc_orig_name");
  const char *rn = class_ruby_name(c, scope);
  if (!rn || is_object_root(rn)) return 0;
  snprintf(out, cap, "%s::%s", rn, nm);
  return 1;
}

/* The NameError raise of a read of a constant defined nowhere, valued as a
   Class placeholder: const_raise_open, the message operand, const_raise_close.
   Whatever the message evaluates first (a parent's presence checks, the Class
   value a path is read on) C evaluates before the raise, so the raise stays at
   the head of the text: a typed slot takes the read for the raise it is
   (emit_unresolved_coerced_text), and const_read_raises recognizes it by
   const_raise_head. */
static const char const_raise_head[] = "(sp_raise_cls(\"NameError\", ";
static void const_raise_open(Buf *b) { buf_puts(b, const_raise_head); }
static void const_raise_close(Buf *b) { buf_puts(b, "), ((sp_Class){-1}))"); }

/* `checks` is the text of the parents' presence checks (it opens a comma
   expression and ends with ", "), or empty: they go into the message operand,
   so an unset parent's NameError still comes first. */
static void emit_const_undefined_raise(Buf *b, const char *checks, const char *name) {
  const_raise_open(b);
  if (checks && checks[0]) buf_printf(b, "%s\"uninitialized constant %s\")", checks, name);
  else buf_printf(b, "\"uninitialized constant %s\"", name);
  const_raise_close(b);
}

/* The value of NM read as a constant of the builtin class or module PAR_NM,
   PAR_ID the parent node (builtin_scoped_const_type gives its type); 0 for
   a name the compiler does not read there. */
int emit_builtin_scoped_const(Compiler *c, int par_id, const char *par_nm, const char *nm, Buf *b) {
  if (!nm) return 0;
  if (par_id >= 0) {
    const char *bn = const_node_builtin_name(c, par_id);
    if (bn) par_nm = bn;
    else if (const_node_class_index(c, par_id) >= 0) par_nm = NULL;
  }
  if (par_nm && sp_streq(par_nm, "Float")) {
    static const BuiltinScopedConstRow rows[] = {
      {"MAX",        "SP_FLT_MAX",                 SC_RAW},
      {"MIN",        "SP_FLT_MIN",                 SC_RAW},
      {"EPSILON",    "SP_FLT_EPSILON",             SC_RAW},
      {"INFINITY",   "SP_FLT_INFINITY",       SC_RAW},
      {"NAN",        "((sp_float)NAN)",         SC_RAW}, /* the quiet NaN, sign bit clear (0.0/0.0 sets it on x86) */
      /* DIG/MANT_DIG/RADIX and the exponent limits are Integer constants */
      {"DIG",        "((sp_int)SP_FLT_DIG)",       SC_RAW},
      {"MANT_DIG",   "((sp_int)SP_FLT_MANT_DIG)",  SC_RAW},
      {"RADIX",      "((sp_int)FLT_RADIX)",     SC_RAW},
      {"MAX_EXP",    "((sp_int)SP_FLT_MAX_EXP)",   SC_RAW},
      {"MIN_EXP",    "((sp_int)SP_FLT_MIN_EXP)",   SC_RAW},
      {"MAX_10_EXP", "((sp_int)SP_FLT_MAX_10_EXP)", SC_RAW},
      {"MIN_10_EXP", "((sp_int)SP_FLT_MIN_10_EXP)", SC_RAW},
    };
    if (EMIT_SCOPED_CONST(rows, nm, b)) return 1;
  }
  if (comp_const_path_on_math(c, par_id)) {
    if (emit_math_const(nm, b)) return 1;
  }
  /* Complex::I is Complex(0, 1), both components Integer-classed */
  if (par_nm && sp_streq(par_nm, "Complex")) {
    static const BuiltinScopedConstRow rows[] = {
      {"I", "((sp_Complex){SP_FLT(0.0), SP_FLT(1.0), 0})", SC_RAW},
    };
    if (EMIT_SCOPED_CONST(rows, nm, b)) return 1;
  }
  /* Regexp option constants: CRuby's public bits (IGNORECASE=1, EXTENDED=2,
     MULTILINE=4) the same integers Regexp.new's option arg accepts, and the
     encoding bits Regexp#options reports (FIXEDENCODING=16, NOENCODING=32). */
  if (par_nm && sp_streq(par_nm, "Regexp")) {
    static const BuiltinScopedConstRow rows[] = {
      {"IGNORECASE",    "((sp_int)1)",  SC_RAW},
      {"EXTENDED",      "((sp_int)2)",  SC_RAW},
      {"MULTILINE",     "((sp_int)4)",  SC_RAW},
      {"FIXEDENCODING", "((sp_int)16)", SC_RAW},
      {"NOENCODING",    "((sp_int)32)", SC_RAW},
    };
    if (EMIT_SCOPED_CONST(rows, nm, b)) return 1;
  }
  /* well-known Encoding constants -> the matching boxed encoding value.
     Spinel has one internal representation (UTF-8 / ASCII-8BIT), so the
     many aliases map onto those two; enough for the pervasive
     `str.encoding == Encoding::UTF_8` comparison. */
  if (par_nm && sp_streq(par_nm, "Encoding")) {
    static const BuiltinScopedConstRow rows[] = {
      {"UTF_8",           "sp_box_encoding(sp_encoding_utf8())",     SC_RAW},
      {"UTF8",            "sp_box_encoding(sp_encoding_utf8())",     SC_RAW},
      {"US_ASCII",        "sp_box_encoding(sp_encoding_us_ascii())", SC_RAW},
      {"ASCII",           "sp_box_encoding(sp_encoding_us_ascii())", SC_RAW},
      {"ANSI_X3_4_1968",  "sp_box_encoding(sp_encoding_us_ascii())", SC_RAW},
      {"BINARY",          "sp_box_encoding(sp_encoding_binary())",   SC_RAW},
      {"ASCII_8BIT",      "sp_box_encoding(sp_encoding_binary())",   SC_RAW},
      /* The Unicode version the runtime's tables follow (lib/regexp/unicase.h
         is generated from Unicode 17.0.0), a String as in CRuby */
      {"UNICODE_VERSION", "17.0.0",                                  SC_STR},
    };
    if (EMIT_SCOPED_CONST(rows, nm, b)) return 1;
    /* Every other Encoding constant is a named Encoding value the runtime
       does not transcode to or from (String#encode leaves the bytes alone
       for it), under the name CRuby gives the encoding the constant names.
       A name that is no encoding's is left undefined, as in CRuby. */
    const char *ename = encoding_const_name(nm);
    if (ename) {
      buf_puts(b, "sp_box_encoding((sp_Encoding){");
      emit_str_literal(b, ename);   /* marker-framed, like every literal */
      buf_puts(b, "})");
      return 1;
    }
  }
  int io_par = par_nm && is_io_class_name(par_nm) && builtin_io_par(c, par_id);
  if (io_par && sp_streq(par_nm, "File")) {
    /* Frozen Strings, as CRuby's are: framed as a frozen literal is
       (emit_str_literal_src), whose header frozen? reads. A bare literal
       answered false. */
    static const BuiltinScopedConstRow rows[] = {
      {"SEPARATOR",      "/",                 SC_FROZEN_STR},
      {"PATH_SEPARATOR", ":",                 SC_FROZEN_STR},
      {"ALT_SEPARATOR",  "((const char *)0)", SC_RAW}, /* nil off Windows (#2781) */
    };
    if (EMIT_SCOPED_CONST(rows, nm, b)) return 1;
  }
  /* File::Constants' names (which IO includes and File inherits) and IO's
     own seek/wait/NULL constants. */
  if (io_par) {
    static const BuiltinScopedConstRow rows[] = {
      /* the open(2) flag constants, via the C macros (#2788) */
      {"RDONLY",        "((sp_int)O_RDONLY)",         SC_RAW},
      {"WRONLY",        "((sp_int)O_WRONLY)",         SC_RAW},
      {"RDWR",          "((sp_int)O_RDWR)",           SC_RAW},
      {"CREAT",         "((sp_int)O_CREAT)",          SC_RAW},
      {"EXCL",          "((sp_int)O_EXCL)",           SC_RAW},
      {"TRUNC",         "((sp_int)O_TRUNC)",          SC_RAW},
      {"APPEND",        "((sp_int)O_APPEND)",         SC_RAW},
      {"NONBLOCK",      "((sp_int)O_NONBLOCK)",       SC_RAW},
      {"NOFOLLOW",      "((sp_int)O_NOFOLLOW)",       SC_RAW},
      {"NOCTTY",        "((sp_int)O_NOCTTY)",         SC_RAW},
      {"SYNC",          "((sp_int)O_SYNC)",           SC_RAW},
      {"DSYNC",         "((sp_int)O_DSYNC)",          SC_RAW},
      {"BINARY",        "((sp_int)0)",                SC_RAW},
      {"SHARE_DELETE",  "((sp_int)0)",                SC_RAW}, /* 0 off Windows, as in CRuby */
      /* the flock(2) operation constants (#2808) */
      {"LOCK_SH",       "((sp_int)LOCK_SH)",          SC_RAW},
      {"LOCK_EX",       "((sp_int)LOCK_EX)",          SC_RAW},
      {"LOCK_UN",       "((sp_int)LOCK_UN)",          SC_RAW},
      {"LOCK_NB",       "((sp_int)LOCK_NB)",          SC_RAW},
      /* File.fnmatch's flags: CRuby's own values (SP_FNM_*, which
         sp_file_fnmatch reads), not the system <fnmatch.h> macros.
         SYSCASE and SHORTNAME are 0 off Windows, as in CRuby. */
      {"FNM_NOESCAPE",  "((sp_int)SP_FNM_NOESCAPE)",  SC_RAW},
      {"FNM_PATHNAME",  "((sp_int)SP_FNM_PATHNAME)",  SC_RAW},
      {"FNM_DOTMATCH",  "((sp_int)SP_FNM_DOTMATCH)",  SC_RAW},
      {"FNM_CASEFOLD",  "((sp_int)SP_FNM_CASEFOLD)",  SC_RAW},
      {"FNM_EXTGLOB",   "((sp_int)SP_FNM_EXTGLOB)",   SC_RAW},
      {"FNM_SYSCASE",   "((sp_int)0)",                SC_RAW},
      {"FNM_SHORTNAME", "((sp_int)0)",                SC_RAW},
      /* IO#seek whence constants (File inherits them from IO); the Ruby
         values 0/1/2 are what sp_File_seek expects. */
      {"SEEK_SET",      "((sp_int)0)",                SC_RAW},
      {"SEEK_CUR",      "((sp_int)1)",                SC_RAW},
      {"SEEK_END",      "((sp_int)2)",                SC_RAW},
      /* IO#wait's event masks, CRuby's RUBY_IO_* values */
      {"READABLE",      "((sp_int)1)",                SC_RAW},
      {"PRIORITY",      "((sp_int)2)",                SC_RAW},
      {"WRITABLE",      "((sp_int)4)",                SC_RAW},
      /* the null device, the name Process.spawn/File.open take to discard a
         stream: IO's, and File's through it, a frozen String as CRuby's is.
         Windows is not a target, so it is /dev/null (#4284). */
      {"NULL",          "/dev/null",                  SC_FROZEN_STR},
    };
    if (EMIT_SCOPED_CONST(rows, nm, b)) return 1;
  }
  if (par_nm && sp_streq(par_nm, "Process")) {
    static const BuiltinScopedConstRow rows[] = {
      {"CLOCK_MONOTONIC",          "((sp_int)CLOCK_MONOTONIC)",          SC_RAW},
      {"CLOCK_REALTIME",           "((sp_int)CLOCK_REALTIME)",           SC_RAW},
      /* the CPU-time clocks are POSIX and present on Linux and macOS; emit the
         C macro so the value is the platform's own clock id, as CRuby's is. */
      {"CLOCK_PROCESS_CPUTIME_ID", "((sp_int)CLOCK_PROCESS_CPUTIME_ID)", SC_RAW},
      {"CLOCK_THREAD_CPUTIME_ID",  "((sp_int)CLOCK_THREAD_CPUTIME_ID)",  SC_RAW},
      /* getpriority/setpriority `which` selectors (#3046) */
      {"PRIO_PROCESS",             "((sp_int)PRIO_PROCESS)",             SC_RAW},
      {"PRIO_PGRP",                "((sp_int)PRIO_PGRP)",                SC_RAW},
      {"PRIO_USER",                "((sp_int)PRIO_USER)",                SC_RAW},
      /* the flags of a wait (Process.wait2(pid, Process::WNOHANG)); sys/wait.h
         comes with spinel_rt.h */
      {"WNOHANG",                  "((sp_int)WNOHANG)",                  SC_RAW},
      {"WUNTRACED",                "((sp_int)WUNTRACED)",                SC_RAW},
      {"RLIM_INFINITY",            "sp_process_rlim_const(0)",           SC_RAW},
      {"RLIM_SAVED_MAX",           "sp_process_rlim_const(1)",           SC_RAW},
      {"RLIM_SAVED_CUR",           "sp_process_rlim_const(2)",           SC_RAW},
    };
    if (EMIT_SCOPED_CONST(rows, nm, b)) return 1;
    /* the clocks and rlimits a platform may lack, by name from the run time */
    if (process_clock_const(nm)) { buf_printf(b, "sp_process_clock_id(\"%s\")", nm + 6); return 1; }
    if (process_rlimit_const(nm)) { buf_printf(b, "sp_process_rlimit_id(\"%s\")", nm + 7); return 1; }
  }
  return 0;
}

/* Returns 1 when par resolves to a program class whose Ruby name differs
   from pn, such as App::IO, and path id resolves to the class whose Ruby
   name is the parent's Ruby name followed by ::nm, such as
   App::IO::WaitReadable. */
static int const_path_program_member(Compiler *c, int id, int par, const char *pn, const char *nm) {
  int pk = const_node_class_index(c, par);
  const char *prn = pk >= 0 ? class_ruby_name(c, pk) : NULL;
  if (!prn || sp_streq(prn, pn)) return 0;
  int k = const_node_class_index(c, id);
  const char *rn = k >= 0 ? class_ruby_name(c, k) : NULL;
  char want[256];
  return rn && snprintf(want, sizeof want, "%s::%s", prn, nm) < (int)sizeof want && sp_streq(rn, want);
}

/* Returns 1 when par resolves to a program module whose body writes the
   constant nm, such as `module Errno; X = 1; end` for Errno::X. */
static int const_path_program_const(Compiler *c, int par, const char *nm) {
  int pk = const_node_class_index(c, par);
  return pk >= 0 && program_writes_const_in(c, c->classes[pk].name, nm);
}

static int emit_builtin_bare_const(Compiler *c, const char *s, Buf *b) {
  if (!s) return 0;
  enum { BC_RAW = 0, BC_ENGINE_STR, BC_RUBY_DESC, BC_ARGV };
  static const struct { const char *key; const char *var; const char *val; uint8_t kind; } rows[] = {
    {"RUBY_DESCRIPTION",    "sp_str_ruby_description",    NULL,                                                      BC_RUBY_DESC},
    {"RUBY_VERSION",        "sp_str_ruby_version",        "\"" SP_RUBY_VERSION "\"",                                 BC_ENGINE_STR},
    {"RUBY_ENGINE",         "sp_str_ruby_engine",         "\"spinel\"",                                              BC_ENGINE_STR},
    {"RUBY_ENGINE_VERSION", "sp_str_ruby_engine_version", "\"" SP_RUBY_VERSION "\"",                                 BC_ENGINE_STR},
    {"RUBY_PLATFORM",       "sp_str_ruby_platform",       "SP_RUBY_ARCH \"-\" SP_RUBY_OS",                           BC_ENGINE_STR},
    {"RUBY_RELEASE_DATE",   "sp_str_ruby_release_date",   "\"2026-11-19\"",                                          BC_ENGINE_STR},
    {"RUBY_REVISION",       "sp_str_ruby_revision",       "\"a704b7cd95a42cc0cf5f307137bf3aac0285b915\"",            BC_ENGINE_STR},
    {"RUBY_PATCHLEVEL",     NULL,                         "((sp_int)0)",                                             BC_RAW},
    {"RUBY_COPYRIGHT",      "sp_str_ruby_copyright",      "\"ruby - Copyright (C) 1993-2026 Yukihiro Matsumoto\"",   BC_ENGINE_STR},
    {"ARGV",                NULL,                         NULL,                                                      BC_ARGV},
    {"ARGF",                NULL,                         "(&sp_argf_obj)",                                          BC_RAW},
    {"STDOUT",              NULL,                         "sp_io_stdout()",                                          BC_RAW},
    {"STDERR",              NULL,                         "sp_io_stderr()",                                          BC_RAW},
    {"STDIN",               NULL,                         "sp_io_stdin()",                                           BC_RAW},
  };
  for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); i++) {
    if (!sp_streq(s, rows[i].key)) continue;
    switch (rows[i].kind) {
    case BC_RAW:        buf_puts(b, rows[i].val); break;
    case BC_ENGINE_STR: emit_engine_const_str(c, rows[i].var, rows[i].val, b); break;
    case BC_RUBY_DESC: {
      /* The `ruby -v` shape -- engine, version, release and revision,
         platform -- so a harness that records RUBY_DESCRIPTION can tell two spinel builds
         apart. The platform comes from the runtime header at C compile
         time, the same way RUBY_PLATFORM does, so a cross-build names its
         target rather than the host. */
      char lit[256];
      snprintf(lit, sizeof lit, "\"%s [\" SP_RUBY_ARCH \"-\" SP_RUBY_OS \"]\"",
               g_ruby_description ? g_ruby_description : "spinel " SP_RUBY_VERSION);
      emit_engine_const_str(c, rows[i].var, lit, b);
      break;
    }
    case BC_ARGV:
      buf_puts(b, c->argv_type == TY_POLY_ARRAY ? "sp_get_ARGV_poly()" : "sp_get_ARGV()");
      break;
    }
    return 1;
  }
  return 0;
}

/* A builtin spelled under a scope needs that scope to resolve. Check
   the parent of the builtin name, so Root::Errno works for Root = Object
   even when the class has no numeric builtin id. */
static int builtin_path_has_scope(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_ConstantPathNode) return 1;
  int par = nt_ref(nt, id, "parent");
  return par < 0 || (!const_path_misses_member(c, id) && !const_read_raises(c, par));
}

/* A constant read: ConstantReadNode and ConstantPathNode (A::B) (emit_expr_node's arms, in their order).
   `checks` holds the parents' presence checks of a path: the raise of an
   undefined path takes them and empties the buffer, any other form leaves
   them to the caller. */
static int emit_constant_value(Compiler *c, int id, Buf *b, Buf *checks, const NodeTable *nt, NodeKind ty_k, int slot) {
  if (ty_k == NK_ConstantReadNode) {
    const char *nm = const_key_at(c, id);
    HolderRef ch;
    LocalVar *raw_cv = holder_of_node(c, id, &ch) ? ch.lv : NULL;
    LocalVar *cv = raw_cv;
    if (cv && const_alias_reads_as_class(c, id)) cv = NULL;
    /* a constant holding the shared handle (#6765) */
    if (cv && !slot && ch.r.handle) {
      Buf ref = {0};
      /* (a read during the const's own Class.new init raises, as below) */
      if (cv->init_guarded)
        buf_printf(&ref, "(sp_init_in_progress_%s ? (sp_raise_cls(\"NameError\", \"uninitialized constant %s\"), cst_%s) : cst_%s)",
                   nm, nm, nm, nm);
      else buf_printf(&ref, "cst_%s", nm);
      emit_const_read_open(c, id, cv, b);
      emit_strbuf_slot_read(0, ref.p, b);
      emit_const_read_close(c, id, cv, b);
      free(ref.p);
      return 1;
    }
    if (cv && cv->type != TY_UNKNOWN) {
      if (cv->init_guarded) {
        /* a read during the const's own Class.new init raises NameError */
        emit_const_read_open(c, id, cv, b);
        buf_printf(b, "(sp_init_in_progress_%s ? (sp_raise_cls(\"NameError\","
                      " \"uninitialized constant %s\"), %scst_%s) : %scst_%s)",
                   nm, nm, slot ? "&" : "", nm, slot ? "&" : "", nm);
        emit_const_read_close(c, id, cv, b);
      }
      else emit_const_slot_read(c, id, cv, nm, slot, 1, b);
      return 1;
    }
    /* `include Math` exposes the module's bare constants (#2600) */
    if (c->has_include_math && !raw_cv && emit_math_const(nm, b)) return 1;
    if (emit_builtin_bare_const(c, nm, b)) return 1;
    if (nm && is_env_const(nm) && repr_as_ty(c, id) == TY_ENV) { buf_puts(b, "(&sp_env_obj)"); return 1; }
    if (nm) {
      int _cidx = const_node_class_index(c, id);
      emit_const_read_open(c, id, NULL, b);
      if (_cidx >= 0) {
        buf_printf(b, "((sp_Class){%d})", _cidx);  /* user class as value: TY_CLASS unboxed */
      }
      else {
        const char *bn = const_node_builtin_name(c, id);
        const char *cnm = bn ? bn : nm;
        int _bcid = builtin_class_id(cnm);
        if (_bcid != 0)
          buf_printf(b, "((sp_Class){%d})", _bcid);  /* builtin class as value */
        else if (is_builtin_exception_name(cnm) || is_builtin_class_name(cnm) ||
                 is_builtin_module_name(cnm)) {
          /* a builtin class, module or exception class with no cls_id of its
             own (SystemCallError, LoadError, Process, GC, Method, Random,
             OpenStruct): a name-backed Class value -- sp_class_eq and the
             boxed form both compare by name, and an instance's #class
             answers the same (`Random.new.class`) */
          emit_builtin_class_value(c, cnm, b);
        }
        else {
          /* A constant defined NOWHERE in the program: spinel is closed-world
             and `const_set` only stores into a constant the program already
             defines, so no definition can arrive later. Say so at build time --
             a dropped `require` otherwise reads as an engine bug, since the
             build succeeds and the first request crashes (#3976). It stays a
             warning, not an error: referencing a missing constant to test the
             NameError is legal Ruby, and ruby/spec does exactly that. */
          if (!const_ref_is_rescued(c, id) && !const_ref_is_guarded(c, id))
            warn_undefined_constant(c, id, nm);
          char mname[512];
          emit_const_undefined_raise(b, NULL, const_missing_name(c, id, nm, mname, sizeof mname));
        }
      }
      emit_const_read_close(c, id, NULL, b);
    }
    else unsupported(c, id, "constant read");
    return 1;
  }
  if (ty_k == NK_ConstantPathNode) {
    /* a private constant read through its scope: CRuby's NameError */
    {
      char pmsg[512];
      if (const_path_private(c, id, pmsg, sizeof pmsg)) {
        const_raise_open(b);
        buf_puts(b, "\"");
        emit_c_escaped_n(b, pmsg, strlen(pmsg));
        buf_puts(b, "\"");
        const_raise_close(b);
        return 1;
      }
    }
    /* M::CONST -> the flat constant named by the final path component */
    const char *nm = const_key_at(c, id);
    int par_idc = nt_ref(nt, id, "parent");
    NodeKind par_tyc_k = nt_kind(nt, par_idc);
    /* the parent's LEAF name also qualifies through a nested path
       (Outer::CSql::TEXT) -- the ffi decl registers under its module's
       unqualified name */
    const char *par_nmc = ((nt_is_const_ref_kind(par_tyc_k)))
                          ? nt_str(nt, par_idc, "name") : NULL;
    /* A constant naming a CLASS is a written path (Probe::Block::CODE). A
       constant HOLDING one (BLOCK = Probe::Block; BLOCK::CODE) is a receiver
       whose class only the value knows, so it takes the run-time read below --
       treating it as a path looked the leaf up and answered a top-level
       constant of that name (#4259). */
    if (par_nmc && par_tyc_k == NK_ConstantReadNode && an_const_read_is_value(c, par_idc))
      par_nmc = NULL;
    /* An ffi_const is parent-qualified; resolve it BEFORE the leaf-keyed
       plain-constant table, or a same-leaf plain constant in another module
       silently claims the reference (and its type). */
    if (par_nmc && nm) {
      for (int fci = 0; fci < c->n_ffi_consts; fci++) {
        if (sp_streq(c->ffi_consts[fci].mod, par_nmc) &&
            sp_streq(c->ffi_consts[fci].name, nm)) {
          buf_printf(b, "((sp_int)%d)", c->ffi_consts[fci].val);
          return 1;
        }
      }
    }
    /* Errno::ENOENT::Errno: the class's number, from the runtime table
       (the numbers differ by platform) (#4560). Checked before the ::-scoped
       builtin class path below, which would otherwise match `Errno::*::*` as
       an Errno exception class value. */
    if (nm && sp_streq(nm, "Errno") && par_idc >= 0) {
      char pq[160];
      const char *pqn = const_node_builtin_name(c, par_idc);
      if (!pqn) pqn = isa_const_qualname(nt, par_idc, pq, sizeof pq);
      if (pqn && !strncmp(pqn, "Errno::", 7) && is_builtin_exception_name(pqn)) {
        buf_printf(b, "sp_errno_num(\"%s\")", pqn);
        return 1;
      }
    }
    /* a ::-scoped BUILTIN class is a first-class Class value (#2840) */
    {
      const char *pbn = par_idc >= 0 ? const_node_builtin_name(c, par_idc) : NULL;
      const char *qpar = pbn ? pbn : par_nmc;
      if (qpar && nm) {
        char qbuf[160];
        snprintf(qbuf, sizeof qbuf, "%s::%s", qpar, nm);
        int qid = builtin_class_id(qbuf);
        /* App::IO::WaitReadable and App::Errno::ENOENT resolve to the program's
           class (const_path_program_member) */
        int pcore = const_node_core_class(c, par_idc);
        int pslot = builtin_core_class_slot(qpar);
        /* Errno exceptions are name-backed classes without numeric ids.
           An explicit alias (Foo::Thread = ::Thread) already resolved
           the parent. Otherwise its spelling alone is insufficient. */
        int builtin = qid != 0 || is_builtin_exception_name(qbuf);
        if (builtin && !const_path_program_member(c, id, par_idc, qpar, nm) &&
            !const_path_program_const(c, par_idc, nm) &&
            !(pcore >= 0 && pslot >= 0 && pcore != pslot) && (pbn || builtin_path_has_scope(c, par_idc))) {
          emit_builtin_class_value(c, qbuf, b);
          return 1;
        }
      }
    }
    int cptr = view_const_slot(c, id);
    /* `klass::CODE` where the receiver is a VALUE rather than a written path:
       which constant it names is a run-time question, and answering it with
       the leaf-named one made two different receivers answer the same thing --
       the top-level CODE for both Probe::Block and Probe::Region (#4257). The
       constants themselves are already stored per owner (cst_Probe__Block__CODE
       and cst_Probe__Region__CODE both exist), so switch on the class the
       value carries and read the one that class owns. */
    { Repr prtr = repr_of(c, par_idc >= 0 ? par_idc : -1);
      TyKind prt = par_idc >= 0 ? prtr.as_ty : TY_UNKNOWN;
    /* (a slot emit_const_recv_wrap already holds is read below: the switch
       ran there, and the receiver runs once) */
    /* (nor is a leaf bound to one member's slot, const_leaf_bound: that
       constant is read below) */
    if (!cptr && const_path_on_class_value(c, id, prt)) {
      /* A constant is stored under its OWNER's qualified spelling
         (Probe__Block__CODE) while the class's c_name is its leaf (Block), so
         the owner is found by asking each class whether a constant keyed
         "<...>__<c_name>__<nm>" or "<c_name>__<nm>" exists. */
      /* every class that owns one: a fixed 64 left the rest to the default
         arm, which raised NameError for a class that defines the constant */
      /* Each class answers the constant its own chain holds: the class, the
         modules it includes, its superclass (const_path_value_const), so a
         subclass or an includer reads its ancestor's and a class with none
         is CRuby's NameError. Object alone reads a top-level one. */
      int *ccls = sp_xmalloc(sizeof(int) * (size_t)(c->nclasses + 2));
      const char **ckey = sp_xmalloc(sizeof(char *) * (size_t)(c->nclasses + 2));
      TyKind *cty = sp_xmalloc(sizeof(TyKind) * (size_t)(c->nclasses + 2));
      const LocalVar **clv = sp_xmalloc(sizeof(const LocalVar *) * (size_t)(c->nclasses + 2));
      int nc = 0;
      TyKind ct = TY_UNKNOWN; int uniform = 1, mixed = 0, boxable = 1;
      int *cands, ncands = comp_const_tail_cands(c, nm, &cands);
      int obj_k = comp_core_class(c, CORE_OBJECT);
      /* (a constant a value's path writes is read as before: by the classes
         that hold it themselves, then by its name) */
      int through = const_written_through_value(c, nm), nval = 0;
      int *cnest = sp_xmalloc(sizeof(int) * (size_t)(c->nclasses + 2));
      for (int k = 0; k < c->nclasses; k++) {
        if (k == obj_k) continue;
        int is_cls = 0;
        int ci2 = through ? comp_class_owned_const(c, k, nm, cands, ncands)
                          : const_path_value_or_class(c, k, nm, cands, ncands, &is_cls);
        if (ci2 < 0) continue;
        /* (a class nested under NM in the chain: that class, as analyze_infer.c types it) */
        const char *found = is_cls ? NULL : c->consts[ci2].name;
        TyKind ft = is_cls ? TY_CLASS : c->consts[ci2].type;
        nval += !is_cls;
        if (nc == 0) ct = ft;
        else if (ft != ct) uniform = 0, mixed = 1;
        if (!ty_boxable(ft)) boxable = 0;
        cnest[nc] = is_cls ? ci2 : -1;
        ccls[nc] = k; ckey[nc] = found; cty[nc] = ft; clv[nc] = is_cls ? NULL : &c->consts[ci2]; nc++;
      }
      if (!nval) nc = 0, ct = TY_UNKNOWN, uniform = 1, mixed = 0, boxable = 1;
      free(cands);
      /* `self::NM` in the body of the one class that holds NM, no descendant
         writing it as its own: self is that class, and the read is the plain
         one below, not a switch of one arm (#10787) */
      if (nc == 1 && par_idc >= 0 && nt_kind(nt, par_idc) == NK_SelfNode && self_class_body(c, par_idc) == ccls[0] &&
          !elab_const_descendant_writes(c, ccls[0], nm)) nc = 0;
      const LocalVar *topc = through ? NULL : const_value_path_top(c, nm);
      if (topc) {
        if (nc == 0) ct = topc->type;
        else if (topc->type != ct) uniform = 0, mixed = 1;
        if (!ty_boxable(topc->type)) boxable = 0;
        /* (Object's class value: the builtin's, or the program's reopening) */
        cnest[nc] = -1; ccls[nc] = builtin_class_id("Object"); ckey[nc] = topc->name; cty[nc] = topc->type; clv[nc] = topc; nc++;
        if (obj_k >= 0) { cnest[nc] = -1; ccls[nc] = obj_k; ckey[nc] = topc->name; cty[nc] = topc->type; clv[nc] = topc; nc++; }
      }
      /* Constants of different kinds (a holder's Float LIMIT beside a
         subclass's Integer one) are read as their box, each arm boxing its
         own, as the inference typed the read (TY_POLY, analyze_infer.c).
         (A read of the slot itself has no box to give.) */
      int boxed = mixed && boxable && !slot;
      /* (a nested class's arm has no slot to give) */
      for (int i = 0; i < nc && slot; i++) if (cnest[i] >= 0) nc = 0;
      /* String slots that hold the handle (one String mode) are read through
         it after the switch, as a plain read of one is (emit_strbuf_slot_read) */
      int strbuf = 0;
      for (int i = 0; i < nc && !boxed; i++) {
        int sb = clv[i] ? repr_of_slot(c, clv[i]).handle : 0;
        if (i == 0) strbuf = sb;
        else if (sb != strbuf) uniform = 0;
      }
      if (nc > 0 && ((uniform && ct != TY_UNKNOWN) || boxed)) {
        int tk = ++g_tmp, tr = ++g_tmp;
        buf_printf(b, "({ sp_Class _t%d = ", tk);
        /* a poly slot carries the class boxed; unwrap it to the same key */
        if (prtr.kind == RK_BOXED) { buf_puts(b, "sp_unbox_class("); emit_boxed(c, par_idc, b); buf_puts(b, ")"); }
        else emit_expr(c, par_idc, b);
        buf_puts(b, "; ");
        if (boxed) buf_puts(b, "sp_RbVal");
        else if (strbuf) buf_puts(b, "sp_String");
        else emit_ctype(c, ct, b);
        char tkn[24]; snprintf(tkn, sizeof tkn, "_t%d", tk);
        buf_printf(b, " %s%s_t%d = %s; switch (", strbuf ? "*" : "", slot ? "*" : "", tr,
                   boxed ? default_value_from_compiler(c, TY_POLY) : slot || strbuf ? "NULL" : default_value_from_compiler(c, ct));
        emit_class_value_key(c, par_idc, tkn, b); buf_puts(b, ") {");
        for (int i = 0; i < nc; i++) {
          /* a class whose chain holds the name privately: the read is
             through a scope, CRuby's NameError */
          char pmsg[512];
          if (ccls[i] >= 0 && ccls[i] < c->nclasses && const_class_private(c, ccls[i], nm, pmsg, sizeof pmsg)) {
            buf_printf(b, " case %d: sp_raise_cls(\"NameError\", \"", ccls[i]);
            emit_c_escaped_n(b, pmsg, strlen(pmsg));
            buf_puts(b, "\"); break;");
            continue;
          }
          /* the arm's value: the slot, its address, or its box */
          Buf rhs; memset(&rhs, 0, sizeof rhs);
          if (cnest[i] >= 0) {
            buf_printf(&rhs, boxed ? "sp_box_class(((sp_Class){%d}))" : "((sp_Class){%d})", cnest[i]);
            buf_printf(b, " case %d: _t%d = %s; break;", ccls[i], tr, rhs.p);
            free(rhs.p);
            continue;
          }
          if (boxed) {
            char ex[256]; snprintf(ex, sizeof ex, "cst_%s", ckey[i]);
            emit_boxed_repr(c, repr_rendered(c, cty[i], repr_of_slot(c, clv[i]).handle), ex, &rhs);
          }
          else buf_printf(&rhs, "%scst_%s", slot ? "&" : "", ckey[i]);
          /* a constant not assigned yet is as missing as one the class lacks */
          if (const_has_flag(clv[i]) && topc && i >= nc - (obj_k >= 0 ? 2 : 1))
            /* (Object's own: CRuby's message names the constant alone) */
            buf_printf(b, " case %d: if (!cst_%s__set) sp_raise_cls(\"NameError\", \"uninitialized constant %s\");"
                          " _t%d = %s; break;", ccls[i], ckey[i], nm, tr, rhs.p);
          else if (const_has_flag(clv[i]))
            buf_printf(b, " case %d: if (!cst_%s__set) sp_raise_cls(\"NameError\", sp_sprintf("
                          "\"uninitialized constant %%s::%s\", %s(_t%d)));"
                          " _t%d = %s; break;", ccls[i], ckey[i], nm, comp_class_display_fn(c), tk, tr, rhs.p);
          else
            buf_printf(b, " case %d: _t%d = %s; break;", ccls[i], tr, rhs.p);
          free(rhs.p);
        }
        /* A class with no such constant is CRuby's NameError, not the
           leaf-named constant of some unrelated scope. */
        /* (Object's names the constant alone) */
        buf_printf(b, " default: sp_raise_cls(\"NameError\", _t%d.cls_id == %d || _t%d.cls_id == %d ? \"uninitialized constant %s\" : sp_sprintf("
                      "\"uninitialized constant %%s::%s\", sp_class_to_s(_t%d))); break;",
                   tk, builtin_class_id("Object"), tk, obj_k >= 0 ? obj_k : builtin_class_id("Object"), nm, nm, tk);
        if (strbuf && !slot) {
          char sref[40]; snprintf(sref, sizeof sref, "_t%d", tr);
          buf_puts(b, " } ");
          emit_strbuf_slot_read(0, sref, b);
          buf_puts(b, "; })");
        }
        else buf_printf(b, " } _t%d; })", tr);
        free(ccls); free(ckey); free(cty); free(clv); free(cnest);
        return 1;
      }
      free(ccls); free(ckey); free(cty); free(clv); free(cnest);
    } }
    HolderRef cph;
    LocalVar *cpcv = holder_const(c, id, nm, &cph) ? cph.lv : NULL;
    if (cpcv && !const_path_reaches_leaf_const(c, id)) cpcv = NULL;
    if (cpcv && const_alias_reads_as_class(c, id)) cpcv = NULL;
    /* the slot of a flagged constant already read through its receiver (emit_const_recv_wrap) */
    if (cptr && (cpcv || const_path_on_class_value(c, id, par_idc >= 0 ? repr_as_ty(c, par_idc) : TY_UNKNOWN))) {
      char sref[40]; snprintf(sref, sizeof sref, "(*_p%d)", cptr);
      if (slot) buf_printf(b, "_p%d", cptr);
      else if (cpcv ? cph.r.handle : repr_is_strbuf(repr_of(c, id))) emit_strbuf_slot_read(0, sref, b);
      else buf_puts(b, sref);
      return 1;
    }
    /* a constant holding the shared handle (#6765) */
    if (cpcv && !slot && cph.r.handle) {
      char sref[256]; snprintf(sref, sizeof sref, "cst_%s", nm);
      emit_const_read_open(c, id, cpcv, b);
      emit_strbuf_slot_read(0, sref, b);
      emit_const_read_close(c, id, cpcv, b);
      return 1;
    }
    if (cpcv && cpcv->type != TY_UNKNOWN) { emit_const_slot_read(c, id, cpcv, nm, slot, 1, b); return 1; }
    if (nm && sp_streq(nm, "ARGV")) { buf_puts(b, c->argv_type == TY_POLY_ARRAY ? "sp_get_ARGV_poly()" : "sp_get_ARGV()"); return 1; }
    if (nm && sp_streq(nm, "ARGF")) { buf_puts(b, "(&sp_argf_obj)"); return 1; }
    if (nm && is_env_const(nm) && repr_as_ty(c, id) == TY_ENV) { buf_puts(b, "(&sp_env_obj)"); return 1; }
    /* well-known module constants */
    if (emit_builtin_scoped_const(c, par_idc, par_nmc, nm, b)) return 1;
    if (par_nmc && sp_streq(par_nmc, "Integer") && nm &&
        (sp_streq(nm, "MAX") || sp_streq(nm, "MIN"))) {
      /* Integer::MAX/MIN do not exist in Ruby -- raise NameError at runtime */
      buf_printf(b, "(sp_raise_cls(\"NameError\", \"uninitialized constant Integer::%s\"), 0)", nm);
      return 1;
    }
    /* Socket::<CONST>: the value is platform-dependent, so the runtime (where
       the system headers are in scope) resolves it by name. */
    if (par_nmc && nm && sp_streq(par_nmc, "Socket") && sp_feature_required("socket") &&
        !is_socket_option_const(c->nt, id) && const_node_class_index(c, id) < 0) {
      buf_printf(b, "sp_sock_const_get(\"%s\")", nm);
      return 1;
    }
    /* class/module constant as value: one its parent holds (a top-level
       class is no member of another class or module, #10577) */
    if (nm) {
      int _cpidx = const_node_class_index(c, id);
      if (_cpidx >= 0) {
        /* (a parent that is an expression, `own(x)::Inner`, runs first) */
        int runs = par_idc >= 0 && !nt_kind_is_constant(par_tyc_k) && par_tyc_k != NK_SelfNode;
        if (runs) { buf_puts(b, "((void)("); emit_expr_for_effect(c, par_idc, b); buf_puts(b, "), "); }
        emit_const_read_open(c, id, NULL, b);
        buf_printf(b, "((sp_Class){%d})", _cpidx);
        emit_const_read_close(c, id, NULL, b);
        if (runs) buf_puts(b, ")");
        return 1;
      }
      int _bcpid = builtin_class_id(nm);
      /* A builtin leaf cannot hide an unresolved parent. Let the path
         diagnostic below name the first missing segment. */
      if (_bcpid != 0 && builtin_path_has_scope(c, id)) {
        buf_printf(b, "((sp_Class){%d})", _bcpid);
        return 1;
      }
    }
    /* A qualified constant defined nowhere: the same build-time answer as the
       bare form above (#3976). */
    {
      char fullname[512];
      /* CRuby qualifies the name by a NAMED module (`M::Missing`) but not by
         Object, whose constants are the top-level ones (#3976). The written
         path is what goes in the message; see const_path_written. */
      const_path_written(nt, id, fullname, sizeof fullname);
      if (!fullname[0]) {
        if (par_nmc && nm && !sp_streq(par_nmc, "Object"))
          snprintf(fullname, sizeof fullname, "%s::%s", par_nmc, nm);
        else if (nm) snprintf(fullname, sizeof fullname, "%s", nm);
        else snprintf(fullname, sizeof fullname, "?");
      }
      /* a builtin class with no cls_id that only a path names
         (Enumerator::Chain): the name-backed value the bare form above
         gives Random or Process */
      if (is_builtin_class_name(fullname) || is_builtin_module_name(fullname)) {
        emit_builtin_class_value(c, fullname, b);
        return 1;
      }
      if (par_idc >= 0 && nm) {
        /* (a module of the program that includes Errno or Math: the runtime's
           exception class it reaches, Errno::ENOENT for MyErrno::ENOENT) */
        int pk = nt_kind_is_constant(nt_kind(nt, par_idc)) ? const_node_class_index(c, par_idc) : -1;
        char rbuf[256];
        if (pk >= 0 && !c->classes[pk].is_builtin_const && !holder_const(c, -1, nm, NULL) && class_lacks_const(c, pk, nm) &&
            class_reaches_runtime_exc_named(c, pk, nm, rbuf, sizeof rbuf)) {
          emit_builtin_class_value(c, rbuf, b);
          return 1;
        }
        const char *pbn = const_node_builtin_name(c, par_idc);
        if (pbn) {
          char cbuf[160];
          snprintf(cbuf, sizeof cbuf, "%s::%s", pbn, nm);
          if (is_builtin_class_name(cbuf) || is_builtin_module_name(cbuf)) {
            emit_builtin_class_value(c, cbuf, b);
            return 1;
          }
        }
      }
      if (!const_ref_is_rescued(c, id) && !const_ref_is_guarded(c, id))
        warn_undefined_constant(c, id, fullname);
      /* `klass::NM` on a Class value no class's NM answers: the value's class
         names it, Object's the constant alone, as the switch's default does.
         The value is read in the message operand, so the raise leads the
         text as it does for a read defined nowhere (const_raise_open). */
      if (nm && par_idc >= 0 && !par_nmc && !nt_kind_is_constant(par_tyc_k)) {
        Repr dr = repr_of(c, par_idc);
        if (dr.as_ty == TY_CLASS || dr.as_ty == TY_POLY) {
          int tk = ++g_tmp, obj_k = comp_core_class(c, CORE_OBJECT), oid = builtin_class_id("Object");
          const_raise_open(b);
          buf_printf(b, "({ sp_Class _t%d = ", tk);
          if (dr.kind == RK_BOXED) { buf_puts(b, "sp_unbox_class("); emit_boxed(c, par_idc, b); buf_puts(b, ")"); }
          else emit_expr(c, par_idc, b);
          buf_printf(b, "; _t%d.cls_id == %d || _t%d.cls_id == %d ? \"uninitialized constant %s\" : sp_sprintf("
                        "\"uninitialized constant %%s::%s\", sp_class_to_s(_t%d)); })",
                     tk, oid, tk, obj_k >= 0 ? obj_k : oid, nm, nm, tk);
          const_raise_close(b);
          return 1;
        }
      }
      /* CRuby resolves the path left to right and names the first segment
         it does not find: `Mylib::VERSION` with no Mylib raises
         "uninitialized constant Mylib" */
      { int segs[32], ns = 0;
        for (int s = nt_ref(nt, id, "parent"); s >= 0 && ns < 32 &&
             (nt_kind_is_constant(nt_kind(nt, s)));
             s = nt_kind(nt, s) == NK_ConstantPathNode ? nt_ref(nt, s, "parent") : -1)
          segs[ns++] = s;
        int named = 0;
        for (int i = ns - 1; i >= 0 && !named; i--) {
          if (const_path_scope_lacks(c, segs[i], fullname, sizeof fullname)) named = 1;
          else if (!const_seg_resolves(c, segs[i])) {
            char miss[512];
            const_path_written(nt, segs[i], miss, sizeof miss);
            /* (the path's head is a bare read, under its lexical scope) */
            char mname[600];
            if (miss[0]) snprintf(fullname, sizeof fullname, "%s",
                                  nt_kind(nt, segs[i]) == NK_ConstantReadNode ? const_missing_name(c, segs[i], miss, mname, sizeof mname) : miss);
            named = 1;
          }
        }
        if (!named) (void)const_path_scope_lacks(c, id, fullname, sizeof fullname); }
      emit_const_undefined_raise(b, checks->p, fullname);
      checks->len = 0;
    }
    return 1;
  }
  return 0;
}

/* Select the persistent slot with the same lookup and guards as a read. */
/* The value constant path `id` is read on (the `m` of `m::NM`, the `(yield)`
   of `(yield)::A::NM`), or -1 for a path of constants alone. */
static int const_path_value_root(const NodeTable *nt, int id) {
  int p = nt_kind(nt, id) == NK_ConstantPathNode ? nt_ref(nt, id, "parent") : -1;
  while (p >= 0 && nt_kind(nt, p) == NK_ConstantPathNode) p = nt_ref(nt, p, "parent");
  return p >= 0 && !nt_kind_is_constant(nt_kind(nt, p)) ? p : -1;
}

/* See codegen_internal.h. The read is emitted aside and dropped: only
   whether it is the NameError's raise is kept (a read that resolves
   leaves no trace, its temporaries' numbers put back). Every such raise,
   `klass::NM` on a Class value included, is written by const_raise_open,
   so its head is the one this reads. The value a path is read on is bound
   to a stand-in for that emission (const_path_value_root): its own code (a
   yield, a call) is no part of the head, and emitted again here it would
   run its emitters a second time, where the read does not sit. */
int const_read_raises(Compiler *c, int id) {
  NodeKind k = nt_kind(c->nt, id);
  if (!nt_kind_is_constant(k)) return 0;
  if (!comp_const_undefined(c, id)) {
    /* a private constant read through its scope raises the same way */
    char pmsg[512];
    if (k != NK_ConstantPathNode || !const_path_private(c, id, pmsg, sizeof pmsg)) return 0;
  }
  Buf t, pre;
  memset(&t, 0, sizeof t); memset(&pre, 0, sizeof pre);
  Buf *saved_pre = g_pre; int saved_tmp = g_tmp;
  g_pre = &pre;
  int root = const_path_value_root(c->nt, id);
  int vmark = root >= 0 ? view_bind(root, "0") : -1;
  emit_expr(c, id, &t);
  if (vmark >= 0) view_unbind(vmark);
  g_pre = saved_pre; g_tmp = saved_tmp;
  int r = !pre.p && t.p && !strncmp(t.p, const_raise_head, sizeof const_raise_head - 1);
  free(t.p); free(pre.p);
  return r;
}

/* See codegen_internal.h. */
void emit_const_lookup_failure(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  int par = nt_kind(nt, id) == NK_ConstantPathNode ? nt_ref(nt, id, "parent") : -1;
  if (par < 0 || const_read_raises(c, id)) { emit_expr(c, id, b); return; }
  int pk = const_node_class_index(c, par);
  const char *own = pk >= 0 ? class_ruby_name(c, pk) : NULL, *nm = nt_str(nt, id, "written_name");
  char full[512];
  if (!nm) nm = nt_str(nt, id, "name");
  if (own && nm) snprintf(full, sizeof full, "%s::%s", own, nm);
  else const_path_written(nt, id, full, sizeof full);
  if (!const_ref_is_rescued(c, id) && !const_ref_is_guarded(c, id))
    warn_undefined_constant_why(c, id, full, "the class or module the path names it in holds no such constant");
  Buf pre = {0};
  emit_const_read_prefix(c, par, &pre);
  emit_const_undefined_raise(b, pre.p, full);
  free(pre.p);
}

static int emit_constant_expr_plain(Compiler *c, int id, Buf *b, const NodeTable *nt, NodeKind ty_k, int slot);
static int emit_constant_expr(Compiler *c, int id, Buf *b, const NodeTable *nt, NodeKind ty_k, int slot) {
  if (!nt_kind_is_constant(nt_kind(nt, id))) return 0;
  /* A constant a conditional include or prepend brings (`include M if
     flag`, elab_const_keys's cmx_mod): read where the run made the class
     hold the module, CRuby's NameError where it did not */
  int cmod = (int)nt_int(nt, id, "cmx_mod", 0) - 1, ccls = (int)nt_int(nt, id, "cmx_cls", 0) - 1;
  if (!slot && cmod >= 0 && ccls >= 0 && cmod < c->nclasses && ccls < c->nclasses) {
    const char *cn = class_ruby_name(c, ccls), *nm = nt_str(nt, id, "name");
    buf_printf(b, "((sp_class_le((sp_Class){%d}, (sp_Class){%d}) || (sp_raise_cls(\"NameError\", \"uninitialized constant ", ccls, cmod);
    emit_c_escaped(b, cn ? cn : "");
    buf_puts(b, "::");
    emit_c_escaped(b, nm ? nm : "");
    buf_puts(b, "\"), 0)), ");
    Buf v = {0};
    int r = emit_constant_expr_plain(c, id, &v, nt, ty_k, slot);
    buf_puts(b, v.p ? v.p : "0");
    buf_puts(b, ")");
    free(v.p);
    return r;
  }
  return emit_constant_expr_plain(c, id, b, nt, ty_k, slot);
}
static int emit_constant_expr_plain(Compiler *c, int id, Buf *b, const NodeTable *nt, NodeKind ty_k, int slot) {
  int par = nt_kind(nt, id) == NK_ConstantPathNode ? nt_ref(nt, id, "parent") : -1;
  int dynamic = nt_kind(nt, par) == NK_ConstantReadNode && an_const_read_is_value(c, par);
  Buf pre = {0};
  int effect = !dynamic && !view_const_read_done(c, id) ? emit_const_read_prefix(c, par, &pre) : 0;
  if (!effect) return emit_constant_value(c, id, b, &pre, nt, ty_k, slot);
  Buf v = {0};
  int result = emit_constant_value(c, id, &v, &pre, nt, ty_k, slot);
  /* checks no raise took lead the value; a raise that took them is the value */
  if (pre.len) buf_printf(b, "%s%s)", pre.p, v.p ? v.p : "");
  else buf_puts(b, v.p ? v.p : "");
  free(pre.p); free(v.p);
  return result;
}

void emit_constant_slot(Compiler *c, int id, Buf *b) {
  emit_constant_expr(c, id, b, c->nt, nt_kind(c->nt, id), 1);
}

/* defined?(super): 1 where the super of its method reaches a method, 0
   where none does, -1 where the answer is not known here. The program's
   methods are looked up as emit_super looks; a builtin's from CRuby's table
   of the core classes (refl_builtin_vis), a class method's from Class's or
   Module's, which answer for every class or module whose singleton class has
   no builtin method of its own above it. */
static int defined_super_reaches(Compiler *c, int sup) {
  Scope *s = comp_scope_of(c, sup);
  if (!s || !s->name) return 0;
  if (s->class_id < 0) return -1;
  const ClassInfo *ci = &c->classes[s->class_id];
  int mod = comp_class_is_module(c, (ClassInfo *)ci);
  if (mod && !s->is_cmethod) return -1;   /* its includer's chain decides */
  const Scope *st = comp_super_site(c, s);
  MethodLookup ml = { .def_class = -1 };
  int mi = cplan_super_target(c, sup, s, &ml);
  if (comp_super_shadow(c, st)) return 1;
  const int p = ml.from;
  const char *u = comp_super_name(c, p, st);
  if (!u) return -1;
  if (s->is_cmethod) {
    if (mi >= 0) return 1;
    if (core_method_vis(mod ? "Module" : "Class", u, 1, NULL) > 0) return 1;
    int root = s->class_id;
    while (c->classes[root].parent >= 0) root = c->classes[root].parent;
    const ClassInfo *ri = &c->classes[root];
    int plain = mod || (!ri->is_struct && !ri->is_builtin_const &&
                        class_def_super(c->nt, ri->def_node) < 0);
    return plain ? 0 : -1;
  }
  char base[256];
  int setter = setter_base_name(u, base, sizeof base);
  /* an ancestor that undefs the name ahead of any definition: the super
     reaches nothing (`undef :test` in the superclass) */
  if (p >= 0 && cplan_undefined(c, p, 0, u)) return 0;
  if (mi >= 0 || (p >= 0 && (call_attr_target(c, -1, p, u, CT_ATTR, NULL) ||
                             (setter && call_attr_target(c, -1, p, base, CT_ATTR | CT_WRITER, NULL)))))
    return 1;
  int v = refl_builtin_vis(c, s->class_id, u, 2, 1, NULL);
  return v < 0 ? -1 : v > 0;
}

/* One segment's test in a defined? path whose reads have a flag: its
   presence flag. */
static void emit_defined_seg_test(Compiler *c, int seg, Buf *b) {
  ConstReadEffect ce = an_const_read_effect(c, seg);
  buf_puts(b, "(");
  if (ce.presence) buf_printf(b, "cst_%s__set", ce.presence->name);
  else if (ce.class_presence) buf_printf(b, "sp_class_present_%d", ce.class_presence - 1);
  else buf_puts(b, "0");
  buf_puts(b, ")");
}

/* A defined?(...) expression (emit_expr_node's arms, in their order) */
static int emit_defined_value(Compiler *c, int id, Buf *b, const NodeTable *nt, NodeKind ty_k);
/* Whether the program makes NM private anywhere (`private_constant :NM`):
   defined? is nil for such a name read through a path */
static int defined_path_privatized(Compiler *c, const char *nm) {
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *cn = nt_str(nt, id, "name");
    if (!cn || !sp_streq(cn, "private_constant")) continue;
    int a = nt_ref(nt, id, "arguments"), an = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
    for (int i = 0; i < an; i++) {
      NodeKind ak = nt_kind(nt, av[i]);
      const char *s = ak == NK_SymbolNode ? nt_str(nt, av[i], "value") : ak == NK_StringNode ? nt_str(nt, av[i], "content") : NULL;
      if (!s || sp_streq(s, nm)) return 1;   /* (a computed name may be NM) */
    }
  }
  return 0;
}
/* A parent the switch may run as it is: a local, an instance variable,
   self, or a call with no arguments on one of them (or on no receiver).
   Any other one (a constant, a call on a constant that may be missing)
   is defined? only if it is itself, which the path below asks. */
/* A constant (path) every segment of which names a class the program has:
   `M` or `M::N`, never `Undefined::M` (a segment's type alone is not enough:
   `Undefined::M` is typed by its last name). */
static int defined_const_known(Compiler *c, const NodeTable *nt, int r) {
  for (int n = 0; r >= 0 && n < 16; n++) {
    NodeKind k = nt_kind(nt, r);
    if (k != NK_ConstantReadNode && k != NK_ConstantPathNode) return 0;
    if (repr_as_ty(c, r) != TY_CLASS) return 0;
    if (k == NK_ConstantReadNode) return 1;
    int p = nt_ref(nt, r, "parent");
    if (p < 0) return 1;   /* ::M */
    r = p;
  }
  return 0;
}
static int defined_value_parent(Compiler *c, const NodeTable *nt, int par) {
  for (int n = 0; par >= 0 && n < 16; n++) {
    switch (nt_kind(nt, par)) {
      case NK_LocalVariableReadNode: case NK_InstanceVariableReadNode: case NK_SelfNode:
        return 1;
      case NK_CallNode: {
        int r = nt_ref(nt, par, "receiver");
        if (nt_ref(nt, par, "arguments") >= 0 || nt_ref(nt, par, "block") >= 0) return 0;
        if (r < 0) return 1;
        /* a call on a constant the program defines (`M.m::B`): the call answers
           the scope. A constant that may be missing (`Undefined::M.m::B`) is not
           run: the path below makes the whole defined? nil. */
        if (nt_kind(nt, r) == NK_ConstantReadNode || nt_kind(nt, r) == NK_ConstantPathNode)
          return defined_const_known(c, nt, r);
        par = r;
        break;
      }
      default:
        return 0;
    }
  }
  return 0;
}
/* CRuby freezes every defined? answer string (G476). */
static void emit_defined_label(Buf *b, const char *s) {
  emit_str_literal_n(b, s, strlen(s), 1);
}
/* (see the ConstantPathNode arm of emit_defined_expr) */
static int defined_value_path(Compiler *c, int v, Buf *b) {
  const NodeTable *nt = c->nt;
  int par = nt_ref(nt, v, "parent");
  const char *nm = key_name(c, v);
  if (par < 0 || !nm) return 0;
  if (!defined_value_parent(c, nt, par)) return 0;
  Repr pr = repr_of(c, par);
  if (pr.as_ty != TY_CLASS && pr.as_ty != TY_POLY) return 0;
  if (const_written_through_value(c, nm) || defined_path_privatized(c, nm)) return 0;
  int *cands, ncands = comp_const_tail_cands(c, nm, &cands);
  int obj_k = comp_core_class(c, CORE_OBJECT), tk = ++g_tmp;
  /* (a constant without a presence flag whose assignment can come after
     this point: when it is set is not known here, so the name is left to
     the path below, as before) */
  const LocalVar *topc = const_value_path_top(c, nm);
  /* (a pointer constant is NULL until its assignment runs: that answers when it is set, as the flag would; a
     version_gem hook's `defined?(base::VERSION)` reads one assigned after the hook's def) */
#define DVP_PTR(ci) ty_is_builtin_ptr(c->consts[ci].type)
  for (int k = 0; k < c->nclasses; k++) {
    if (k == obj_k) continue;
    int ci2 = const_path_value_const(c, k, nm, cands, ncands);
    if (ci2 >= 0 && !const_has_flag(&c->consts[ci2]) && !DVP_PTR(ci2) && !an_const_read_finds(c, v, c->consts[ci2].name)) {
      free(cands);
      return 0;
    }
  }
  if (topc && !const_has_flag(topc) && !an_const_read_finds(c, v, topc->name)) { free(cands); return 0; }
  buf_printf(b, "({ sp_Class _t%d = ", tk);
  /* (a poly slot carries the class boxed, as the read unwraps it) */
  if (pr.kind == RK_BOXED) { buf_puts(b, "sp_unbox_class("); emit_boxed(c, par, b); buf_puts(b, ")"); }
  else emit_expr(c, par, b);
  char tkn[24]; snprintf(tkn, sizeof tkn, "_t%d", tk);
  buf_printf(b, "; const char *_t%d_r = NULL; switch (", tk);
  emit_class_value_key(c, par, tkn, b); buf_puts(b, ") {");
  for (int k = 0; k < c->nclasses; k++) {
    if (k == obj_k) continue;
    int ci2 = const_path_value_const(c, k, nm, cands, ncands), vc = -1;
    if (ci2 >= 0 && const_has_flag(&c->consts[ci2])) {
      buf_printf(b, " case %d: if (cst_%s__set) _t%d_r = ", k, c->consts[ci2].name, tk);
      emit_defined_label(b, "constant"); buf_puts(b, "; break;");
    }
    else if (ci2 >= 0 && DVP_PTR(ci2) && !an_const_read_finds(c, v, c->consts[ci2].name)) {
      buf_printf(b, " case %d: if (cst_%s) _t%d_r = ", k, c->consts[ci2].name, tk);
      emit_defined_label(b, "constant"); buf_puts(b, "; break;");
    }
    else if (ci2 < 0 && (vc = const_path_value_class(c, k, nm)) >= 0 && an_class_presence_is_read(c, vc)) {
      /* (a class opened where the run decides: its presence flag) */
      buf_printf(b, " case %d: if (sp_class_present_%d) _t%d_r = ", k, vc, tk);
      emit_defined_label(b, "constant"); buf_puts(b, "; break;");
    }
    else if (ci2 >= 0 || vc >= 0) {
      buf_printf(b, " case %d: _t%d_r = ", k, tk);
      emit_defined_label(b, "constant"); buf_puts(b, "; break;");
    }
  }
  free(cands);
  /* (Object: a top-level constant or class) */
  int tck = comp_class_at_ruby_path(c, nm), topcls = tck >= 0 && c->classes[tck].enclosing_class < 0;
  if (topc || topcls || comp_is_wellknown_const(nm)) {
    int ob = builtin_class_id("Object");
    buf_printf(b, " case %d:", ob);
    if (obj_k >= 0 && obj_k != ob) buf_printf(b, " case %d:", obj_k);
    if (topc && const_has_flag(topc)) {
      buf_printf(b, " if (cst_%s__set) _t%d_r = ", topc->name, tk);
      emit_defined_label(b, "constant"); buf_puts(b, "; break;");
    }
    else {
      buf_printf(b, " _t%d_r = ", tk);
      emit_defined_label(b, "constant"); buf_puts(b, "; break;");
    }
  }
  buf_printf(b, " default: break; } _t%d_r; })", tk);
  return 1;
}
static int emit_defined_expr(Compiler *c, int id, Buf *b, const NodeTable *nt, NodeKind ty_k) {
  return emit_defined_value(c, id, b, nt, ty_k);
}
static int emit_defined_value_core(Compiler *c, int id, Buf *b, const NodeTable *nt, NodeKind ty_k);
/* The answer, nil when an operand the call or the literal asks of is not
   defined ("operand_guards", desugar_defined_operands): each guard is its
   own defined?, asked in order, and one known nil at compile time makes the
   whole answer nil */
static int emit_defined_value(Compiler *c, int id, Buf *b, const NodeTable *nt, NodeKind ty_k) {
  if (ty_k != NK_DefinedNode) return 0;
  int ng = 0; const int *gs = nt_arr(nt, id, "operand_guards", &ng);
  if (ng == 0) return emit_defined_value_core(c, id, b, nt, ty_k);
  Buf g; memset(&g, 0, sizeof g);
  for (int gi = 0; gi < ng; gi++) {
    Buf gb; memset(&gb, 0, sizeof gb);
    emit_expr(c, gs[gi], &gb);
    if (sp_streq(gb.p, "NULL")) { free(gb.p); free(g.p); buf_puts(b, "NULL"); return 1; }
    buf_printf(&g, "(%s) && ", gb.p);
    free(gb.p);
  }
  Buf in; memset(&in, 0, sizeof in);
  int r = emit_defined_value_core(c, id, &in, nt, ty_k);
  if (!g.p) buf_puts(b, in.p ? in.p : "NULL");
  else buf_printf(b, "(%s1 ? %s : NULL)", g.p, in.p ? in.p : "NULL");
  free(g.p); free(in.p);
  return r;
}
static int emit_defined_value_core(Compiler *c, int id, Buf *b, const NodeTable *nt, NodeKind ty_k) {
  if (ty_k != NK_DefinedNode) return 0;
  /* defined? examines its argument recursively without evaluating: any
     unresolvable constant anywhere in the subtree makes the whole answer
     nil (CRuby re-checks each reference). */
  /* compile-time defined? -> a label string, or nil (NULL) when undefined */
  int v = nt_ref(nt, id, "value");
  const char *vt = v >= 0 ? nt_type(nt, v) : NULL;
  NodeKind vk = nt_kind(nt, v);
  ConstReadEffect effect = an_const_read_effect(c, v);
  const char *res = NULL;
  if (vt) {
    if (vk == NK_LocalVariableReadNode ||
        (vk == NK_GlobalVariableReadNode && nt_int(nt, v, "was_local", 0))) res = "local-variable";
    else if (vk == NK_InstanceVariableReadNode) {
      /* Return "instance-variable" only when the ivar is known to be assigned. */
      const char *inm = nt_str(nt, v, "name");
      /* an attr_writer or attr_accessor of self's class or a superclass
         writes it too (a Struct member is no ivar) */
      Scope *ws = comp_scope_of(c, v);
      for (int k = ws && !ws->is_cmethod ? ws->class_id : -1; k >= 0 && inm && !res; k = c->classes[k].parent) {
        ClassInfo *wi = &c->classes[k];
        if (!comp_is_writer(wi, inm + 1)) continue;
        HolderRef mh;
        if (!((wi->is_struct || wi->is_data) &&
              holder_ivar_slot(c, k, inm, IVS_INST | IVS_CLASS, &mh) && mh.idx < wi->nmembers))
          res = "instance-variable";
      }
      /* `@x ||= v` writes it on its first run, as a plain write does */
      if (inm && !res) {
        static const NodeKind ivwk[] = { NK_InstanceVariableWriteNode, NK_InstanceVariableOrWriteNode };
        for (int ki = 0; ki < 2 && !res; ki++) {
          NT_FOREACH_KIND(nt, ivwk[ki], kk) {
            const char *kn = nt_str(nt, kk, "name");
            if (kn && sp_streq(kn, inm)) { res = "instance-variable"; break; }
          }
        }
      }
      /* a reflective `instance_variable_set(:@x, v)` writes it too */
      if (inm && !res) {
        NT_FOREACH_KIND(nt, NK_CallNode, kk) {
          const char *kn = nt_str(nt, kk, "name");
          if (!kn || !sp_streq(kn, "instance_variable_set")) continue;
          int san; const int *sav = nt_call_args(nt, kk, &san);
          const char *sn = NULL;
          if (san == 2 && nt_kind(nt, sav[0]) == NK_SymbolNode) sn = nt_str(nt, sav[0], "value");
          else if (san == 2 && nt_kind(nt, sav[0]) == NK_StringNode) sn = nt_str(nt, sav[0], "content");
          if (sn && sp_streq(sn, inm)) { res = "instance-variable"; break; }
        }
      }
      /* a class-level ivar (a class method's, a class body's, the top
         level's) is its civ_ slot, which starts nil and can be stored nil:
         assigned or not is its set flag, asked at run time */
      int gcid;
      if (holder_ivar_side(c, v, &gcid) != IVS_CLASS) gcid = -1;
      if (gcid >= 0 && inm && holder_ivar_slot(c, gcid, inm, IVS_CLASS, NULL) && civ_defined_probed(c, inm)) {
        buf_printf(b, "(civ_%s_%s__set ? ", c->classes[gcid].name, iv_c(inm + 1));
        emit_defined_label(b, "instance-variable"); buf_puts(b, " : NULL)");
        return 1;
      }
      /* in an instance method, a slot nothing has set yet is not defined
         (ivar_set_kind): asked of self at run time */
      Scope *ds = comp_scope_of(c, v);
      int dcid = ds && !ds->is_cmethod && ds->class_id >= 0 && g_cg.self.ie_class_id < 0 ? ds->class_id : -1;
      HolderRef dh;
      if (res && dcid >= 0 && holder_ivar_slot(c, dcid, inm, IVS_INST, &dh) &&
          ((ivar_set_kind(c, dcid, inm) & 1) || poly_ivar_unset_marked(c, dcid, dh.idx))) {
        char ex[200], tb[300];
        snprintf(ex, sizeof ex, "%s%siv_%s", g_cg.self.self, g_cg.self.self_deref, iv_c(inm + 1));
        buf_printf(b, "(%s ? ", ivar_set_test(c, dcid, inm, ex, tb, sizeof tb));
        emit_defined_label(b, "instance-variable"); buf_puts(b, " : NULL)");
        return 1;
      }
    }
    else if (vk == NK_ClassVariableReadNode) {
      /* set or not is a run-time question: the cvar's __set flag */
      HolderRef h;
      Buf ref; memset(&ref, 0, sizeof ref);
      if (holder_of_node_in(c, v, g_cg.self.class_body_id, &h) && h.idx >= 0 && holder_slot_buf(c, &h, &ref)) {
        buf_printf(b, "(%s__set ? ", ref.p);
        emit_defined_label(b, "class variable"); buf_puts(b, " : NULL)");
      }
      else buf_puts(b, "NULL");
      free(ref.p);
      return 1;
    }
    else if (vk == NK_SelfNode) res = "self";
    else if (vk == NK_NilNode) res = "nil";
    else if (vk == NK_TrueNode) res = "true";
    else if (vk == NK_FalseNode) res = "false";
    else if (vk == NK_IntegerNode || vk == NK_FloatNode ||
             vk == NK_StringNode || vk == NK_SymbolNode || vk == NK_ArrayNode ||
             /* a backtick literal, also as the call desugar_user_backtick made of it */
             vk == NK_XStringNode || vk == NK_InterpolatedXStringNode ||
             (vk == NK_CallNode && nt_int(nt, v, "xstr_call", 0))) res = "expression";
    else if (vk == NK_GlobalVariableReadNode) {
      const char *gn = nt_str(nt, v, "name");
      /* a name `alias $a $b` gave is asked as the global it names */
      char rgn[256];
      if (gn && gn[0] == '$' && gn[1] && !sp_streq(comp_resolve_gvar(c, gn + 1), gn + 1)) {
        snprintf(rgn, sizeof rgn, "$%s", comp_resolve_gvar(c, gn + 1));
        gn = rgn;
      }
      /* runtime-provided special globals exist regardless of writes */
      if (gn && gn[0] == '$' && gn[1] && (!gn[2] || sp_streq(gn + 1, "stdin") ||
          sp_streq(gn + 1, "stdout") || sp_streq(gn + 1, "stderr") ||
          sp_streq(gn + 1, "PROGRAM_NAME"))) {
        const char sg = gn[1];
        if (!gn[2] && (sg == '!' || sg == '~' || sg == '0' || sg == '$' ||
                       sg == '?' || sg == ';' || sg == ',' || sg == '/' ||
                       sg == '\\' || sg == '*' || sg == '&' ||
                       sg == '\'' || sg == '`' || sg == '+'))
          res = "global-variable";
        else if (gn[2]) res = "global-variable";
      }
      if (is_load_path_global(gn) || is_loaded_features_global(gn)) res = "global-variable";
      if (gn && gn[0] == '$' && (comp_gvar_is_interp_flag(gn + 1) || sp_streq(gn, "$FILENAME")))
        res = "global-variable";
      /* a global of the program whose writes mark that they ran: whether
         one has (CRuby's is nil before the first write) */
      if (gn && !res && gvar_defined_probed(c, gn)) {
        HolderRef gh;
        if (holder_of_node_in(c, v, g_cg.self.class_body_id, &gh) && gh.lv && is_scalar_ret(gh.lv->type)) {
          buf_printf(b, "(gvdef_%s ? ", gh.lv->name);
          emit_defined_label(b, "global-variable"); buf_puts(b, " : NULL)");
          return 1;
        }
      }
      if (gn && !res) {
        static const NodeKind gvwk[] = { NK_GlobalVariableWriteNode, NK_GlobalVariableOperatorWriteNode };
        for (int ki = 0; ki < 2 && !res; ki++) {
          NT_FOREACH_KIND(nt, gvwk[ki], kk) {
            const char *kn = nt_str(nt, kk, "name");
            if (kn && kn[0] == '$' && kn[1] && sp_streq(comp_resolve_gvar(c, kn + 1), gn + 1)) { res = "global-variable"; break; }
          }
        }
      }
    }
    else if (nt_kind_is_constant(vk) &&
             effect.class_presence) {
      int reads[16], n = comp_defined_reads(c, id, reads, 16);
      /* (a path through a value, `M.m::B`: the value's class picks the answer) */
      if (n < 1 && vk == NK_ConstantPathNode && defined_value_path(c, v, b)) return 1;
      buf_puts(b, "(");
      for (int k = 0; k < n; k++) {
        if (k) buf_puts(b, " && ");
        emit_defined_seg_test(c, reads[k], b);
      }
      if (n < 1) buf_puts(b, "0");
      buf_puts(b, " ? "); emit_defined_label(b, "constant"); buf_puts(b, " : NULL)");
      return 1;
    }
    else if (nt_kind_is_constant(vk) && effect.mixin_guard && !effect.presence) {
      /* (a constant only an include that may not run brings: found where it ran) */
      buf_printf(b, "(sp_class_le((sp_Class){%d}, (sp_Class){%d}) ? ", effect.mixin_guard - 1, effect.mixin_mod);
      emit_defined_label(b, "constant"); buf_puts(b, " : NULL)");
      return 1;
    }
    else if (vk == NK_ConstantReadNode) {
      const char *cn = const_key_at(c, v);
      HolderRef ch;
      LocalVar *cv = holder_of_node_slot(c, v, &ch) ? ch.lv : NULL;
      /* a constant not assigned yet is not defined: asked at run time */
      if (cn && const_has_flag(cv)) {
        buf_printf(b, "(cst_%s__set ? ", cn);
        emit_defined_label(b, "constant"); buf_puts(b, " : NULL)");
        return 1;
      }
      if (cn) {
        if (cv || const_node_class_index(c, v) >= 0) res = "constant";
        if (!res && comp_is_wellknown_const(cn)) res = "constant";
        /* exception classes are constants too (#2767) */
        if (!res && (is_builtin_exception_name(cn) || is_builtin_class_name(cn)))
          res = "constant";
      }
    }
    else if (vk == NK_ConstantPathNode && const_path_is_private(c, v)) {
      /* a private constant is not defined to a read through its scope: nil */
    }
    else if (socket_table_path(c, v) && an_const_read_may_raise(c, v)) {
      /* Socket's constants are the system's: the run time asks its table
         (for one not every platform defines: an_const_read_may_raise; one
         every platform defines is "constant" below) */
      buf_printf(b, "(sp_sock_const_defined(\"%s\") ? ", nt_str(nt, v, "name"));
      emit_defined_label(b, "constant"); buf_puts(b, " : NULL)");
      return 1;
    }
    else if (vk == NK_ConstantPathNode && process_platform_path(c, v)) {
      /* the platform's <time.h> decides which of these clocks exist, and
         its sys/resource.h which RLIMIT_* and RLIM_SAVED_* */
      const char *pn = nt_str(nt, v, "name");
      switch (process_platform_path(c, v)) {
        case SP_PPATH_CLOCK: buf_printf(b, "(sp_process_clock_defined(\"%s\") ? ", pn + 6); break;
        case SP_PPATH_RLIMIT: buf_printf(b, "(sp_process_rlimit_defined(\"%s\") ? ", pn + 7); break;
        default:
          buf_printf(b, "(sp_process_rlim_defined(%d) ? ",
                     process_platform_path(c, v) == SP_PPATH_RLIM_SAVED_MAX ? 1 : 2);
          break;
      }
      emit_defined_label(b, "constant"); buf_puts(b, " : NULL)");
      return 1;
    }
    /* `defined?(m::Foo)` with m a class value: "constant" when m's own
       chain holds Foo (a value constant or a nested class), as the read
       finds it (const_path_value_const), Object's top-level ones only
       for Object itself; nil for any other class */
    /* `defined?(own(x)::Inner::VALUE)`: CRuby runs the call under the path twice (the parent's check and its
       read) and asks the class the parent path names */
    else if (vk == NK_ConstantPathNode && const_path_root_call(nt, v) >= 0 &&
             nt_kind(nt, nt_ref(nt, v, "parent")) == NK_ConstantPathNode) {
      int root = const_path_root_call(nt, v), pk = const_node_class_index(c, nt_ref(nt, v, "parent"));
      const char *vn = key_name(c, v);
      int *cands, ncands = vn && pk >= 0 ? comp_const_tail_cands(c, vn, &cands) : 0;
      int ci2 = vn && pk >= 0 ? const_path_value_const(c, pk, vn, cands, ncands) : -1;
      int vc = ci2 < 0 && vn && pk >= 0 ? const_path_value_class(c, pk, vn) : -1;
      if (vn && pk >= 0) free(cands);
      /* (the name is there when its flag or pointer is set, or its class opened: as the value path tests it) */
      char pres[300]; pres[0] = 0;
      if (ci2 >= 0 && const_has_flag(&c->consts[ci2])) snprintf(pres, sizeof pres, "cst_%s__set", c->consts[ci2].name);
      else if (ci2 >= 0 && ty_is_builtin_ptr(c->consts[ci2].type) && !an_const_read_finds(c, v, c->consts[ci2].name))
        snprintf(pres, sizeof pres, "cst_%s", c->consts[ci2].name);
      else if (ci2 < 0 && vc >= 0 && an_class_presence_is_read(c, vc)) snprintf(pres, sizeof pres, "sp_class_present_%d", vc);
      int found = ci2 >= 0 || vc >= 0;
      /* (a root call that raises answers nil after that one call, as the definedness test does) */
      int t = ++g_tmp, boxed = repr_as_ty(c, root) != TY_CLASS;
      buf_printf(b, "({ const char *_dv%d = NULL; ", t);
      if (boxed) buf_printf(b, "sp_RbVal _dr%d; ", t);
      buf_printf(b, "int _dk%d = 0; ", t);
      buf_printf(b, "sp_exc_check_depth(); sp_exc_rootmark[sp_exc_top] = sp_gc_nroots; sp_rescue_mark[sp_exc_top] = sp_rescue_sp; "
                    "sp_exc_msg[sp_exc_top] = 0; sp_exc_obj[sp_exc_top] = 0; sp_exc_top++; "
                    "if (setjmp(sp_exc_stack[sp_exc_top-1]) == 0) { ");
      if (boxed) { buf_printf(b, "_dr%d = ", t); emit_boxed(c, root, b); buf_printf(b, "; _dk%d = _dr%d.tag == SP_TAG_CLASS; ", t, t); }
      else { buf_puts(b, "(void)("); emit_expr_for_effect(c, root, b); buf_printf(b, "); _dk%d = 1; ", t); }
      if (pk >= 0) { buf_printf(b, "if (_dk%d) { (void)(", t); emit_expr_for_effect(c, root, b); buf_puts(b, "); } "); }
      buf_printf(b, "sp_exc_top--; } else { sp_exc_top--; sp_gc_nroots = sp_exc_rootmark[sp_exc_top]; sp_rescue_sp = sp_rescue_mark[sp_exc_top]; if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume(); _dk%d = 0; } ", t);
      buf_printf(b, "if (_dk%d%s%s) _dv%d = ", t, found && pres[0] ? " && " : "", found ? pres : "", t);
      if (found) emit_defined_label(b, "constant"); else buf_puts(b, "NULL");
      buf_printf(b, "; _dv%d; })", t);
      return 1;
    }
    else if (vk == NK_ConstantPathNode && defined_value_path(c, v, b)) return 1;
    else if (vk == NK_ConstantPathNode) {
      /* a fully-resolved qualified path answers "constant"; any unresolved
         segment leaves nil (the segment walk lives in the guard helpers). A
         segment not assigned yet is not defined: asked at run time */
      const char *early[8];
      int ne = comp_defined_early(c, id, early, 8), nf = 0, flagged[8];
      for (int k = 0; k < ne; k++) {
        HolderRef ch;
        flagged[k] = holder_const_slot(c, -1, early[k], &ch) && const_has_flag(ch.lv);
        if (flagged[k]) nf++;
      }
      if (nf > 0) {
        buf_puts(b, "(");
        for (int k = 0; k < ne; k++)
          if (flagged[k]) buf_printf(b, "cst_%s__set && ", early[k]);
        buf_puts(b, "1 ? "); emit_defined_label(b, "constant"); buf_puts(b, " : NULL)");
        return 1;
      }
      if (ne >= 0) res = "constant";
    }
    /* `sym.to_proc` was lowered to a lambda before this point (the
       "stp_arity" mark): it is still the Symbol's method, not an iterator */
    else if (vk == NK_CallNode && nt_int(nt, v, "stp_arity", 0))
      res = "method";
    /* an iterator is an expression, whatever it calls */
    else if (vk == NK_CallNode && nt_kind(nt, nt_ref(nt, v, "block")) == NK_BlockNode)
      res = "expression";
    /* see desugar_defined_method_call; a guard known nil at compile time
       leaves the receiver unevaluated. A respond_to? left untyped (an IO
       handle's, which spinel refuses to answer) keeps the answer nil. */
    else if (vk == NK_CallNode && nt_ref(nt, id, "method_cond") >= 0 &&
             repr_as_ty(c, nt_ref(nt, id, "method_cond")) == TY_BOOL) {
      int ng = 0; const int *gs = nt_arr(nt, id, "method_guards", &ng);
      Buf g; memset(&g, 0, sizeof g);
      for (int gi = 0; gi < ng; gi++) {
        Buf gb; memset(&gb, 0, sizeof gb);
        emit_expr(c, gs[gi], &gb);
        if (sp_streq(gb.p, "NULL")) { free(gb.p); free(g.p); buf_puts(b, "NULL"); return 1; }
        buf_printf(&g, "(%s) && ", gb.p);
        free(gb.p);
      }
      buf_printf(b, "(%s(", g.p ? g.p : "");
      emit_cond(c, nt_ref(nt, id, "method_cond"), b);
      buf_puts(b, ") ? "); emit_defined_label(b, "method"); buf_puts(b, " : NULL)");
      free(g.p);
      return 1;
    }
    else if (vk == NK_CallNode && nt_ref(nt, v, "receiver") < 0) {
      const char *cn = nt_str(nt, v, "name");
      /* (self's class picks the answer, where the version cells give one: the plan's list) */
      CplanPresList pl;
      if (cplan_presence_list(c, id, TY_UNKNOWN, &pl)) {
        buf_puts(b, "(");
        emit_presence_object(c, &pl, -1, b);
        buf_puts(b, " ? "); emit_defined_label(b, "method"); buf_puts(b, " : NULL)");
        cplan_presence_list_free(&pl);
        return 1;
      }
      if (cn && call_target(c, v, -1, cn, CT_TOP, NULL) >= 0) res = "method";
      /* an implicit-self call inside a class resolves through the
         enclosing class's method chain (readers included) */
      else if (cn && comp_scope_of(c, id) && comp_scope_of(c, id)->class_id >= 0 &&
               (call_answers(c, v, comp_scope_of(c, id)->class_id, cn, 0, NULL)))
        res = "method";
      else if (cn && defined_bare_builtin(c, id, cn)) res = "method";
      /* builtin kernel functions the compiler always resolves */
      else if (cn) {
        static const char *const kfns[] = {
          "puts", "print", "p", "pp", "require", "require_relative", "raise",
          "loop", "lambda", "proc", "rand", "srand", "gets", "sleep", "exit",
          "format", "sprintf", "printf", "at_exit", "catch", "throw",
          "warn", "putc", "open", "readline", "readlines", "trap", "iterator?", "global_variables", NULL };
        for (int bi = 0; kfns[bi]; bi++)
          if (sp_streq(cn, kfns[bi])) { res = "method"; break; }
        /* Kernel's other module functions (Integer(), caller, __method__, ...) */
        if (!res && (is_kernel_module_function(cn) || is_frame_reading_function(cn))) res = "method";
      }
    }
    /* An assignment of any kind (local/ivar/gvar/cvar/constant/index/attr,
       plain or operator) answers "assignment" without evaluating. */
    else if (nt_is_write_kind(vk))
      res = "assignment";
    /* `defined?(())`: the empty parentheses are nil's own word */
    else if (vk == NK_ParenthesesNode && nt_ref(nt, v, "body") < 0)
      res = "nil";
    /* A composite expression answers "expression" even when its OPERANDS
       are undefined -- defined? never evaluates its argument. */
    else if (nt_is_logical_op_kind(vk) ||
             vk == NK_RangeNode ||
             nt_is_hash_kind(vk) ||
             vk == NK_InterpolatedStringNode ||
             vk == NK_RegularExpressionNode ||
             vk == NK_LambdaNode || vk == NK_IfNode ||
             vk == NK_UnlessNode || vk == NK_CaseNode ||
             vk == NK_DefinedNode || vk == NK_BeginNode ||
             vk == NK_ParenthesesNode ||
             vk == NK_InterpolatedRegularExpressionNode ||
             vk == NK_SourceFileNode || vk == NK_SourceLineNode ||
             vk == NK_SourceEncodingNode || vk == NK_ForNode ||
             nt_is_while_or_until_kind(vk))
      res = "expression";
  }
  /* a CONTAINER literal builds its elements, so an unresolvable constant
     anywhere inside nils the answer; short-circuiting forms (&&/||) do
     not examine their operands (CRuby). */
  if (res && v >= 0 &&
      (vk == NK_ArrayNode || vk == NK_HashNode ||
       vk == NK_KeywordHashNode) &&
      subtree_has_unresolved_const(c, v)) res = NULL;
  /* dynamic cases: the answer depends on runtime state, so emit a
     conditional instead of a compile-time label. */
  if (!res && vk == NK_BackReferenceReadNode) {
    /* $& / $~ / $` / $' / $+ are defined only after a successful match;
       the backing slot is NULL before one. */
    buf_puts(b, "(sp_re_match_str ? "); emit_defined_label(b, "global-variable"); buf_puts(b, " : NULL)");
    return 1;
  }
  if (!res && vk == NK_NumberedReferenceReadNode) {
    int refn = (int)nt_int(nt, v, "number", 0);
    if (refn >= 1 && refn <= 9) {
      /* value reads use sp_re_captures[n] directly ($N = captures[N]) */
      buf_printf(b, "(sp_re_captures[%d] ? ", refn);
      emit_defined_label(b, "global-variable"); buf_puts(b, " : NULL)");
      return 1;
    }
  }
  /* defined?(yield) answers "yield" only when the current method actually
     received a block, else nil -- the same runtime question as block_given?.
     An inlined yielding scope statically has a block; a lowered scope tests
     its runtime __yblk__ parameter; any other scope has no block. */
  if (!res && nt_is_super_kind(vk)) {
    /* (a super through a guard entry: "super" under the test of each arm that finds a method, the plan's arms) */
    int to[2 * (VER_MAX_ARMS + 1)], tests[4 * (VER_MAX_ARMS + 1)], n = cplan_super_defined_arms(c, v, to, tests);
    if (n > 0) {
      buf_puts(b, "(");
      for (int i = 0; i < n; i++) {
        const int *t = &tests[2 * i];
        int is_none = to[i] == CPLAN_ARM_NONE;
        if (t[0] < 0 && t[1] < 0) {
          if (is_none) buf_puts(b, "NULL"); else emit_defined_label(b, "super");
          n = -1; break;
        }
        buf_puts(b, "(");
        emit_arm_cells_test(c, t, b);
        buf_puts(b, ") ? ");
        if (is_none) buf_puts(b, "NULL"); else emit_defined_label(b, "super");
        buf_puts(b, " : ");
      }
      if (n >= 0) buf_puts(b, "NULL");
      buf_puts(b, ")");
      return 1;
    }
    int r = defined_super_reaches(c, v);
    if (r < 0) unsupported(c, id, "defined?(super) where the method super reaches is not known at compile time");
    if (r > 0) emit_defined_label(b, "super"); else buf_puts(b, "NULL");
    return 1;
  }
  if (!res && vk == NK_YieldNode) {
    if (g_cg.yield.block_id >= 0) { emit_defined_label(b, "yield"); return 1; }
    if (g_cg.fn.current_scope_is_lowered) {
      buf_puts(b, "(");
      emit_yblk_ref(b);
      buf_puts(b, " != NULL ? "); emit_defined_label(b, "yield"); buf_puts(b, " : NULL)");
      return 1;
    }
    buf_puts(b, "NULL");
    return 1;
  }
  if (res) emit_defined_label(b, res);
  else buf_puts(b, "NULL");
  return 1;
  return 0;
}

/* does element v of a literal carry the handle of a String
   the rule shares: a variable's that holds it, or a call's whose every
   target publishes it? */
static int lit_elem_carries_handle(Compiler *c, int v) {
  v = nt_paren_single(c->nt, v);
  if (v < 0) return 0;
  if (nt_kind(c->nt, v) == NK_CallNode) return repr_call_returns_handle(c, v);
  return strbuf_var_handle(c, v, NULL);
}
/* is String Array literal els[0..n) one whose elements
   are read only once all of them ran: an element carrying a handle
   (lit_elem_carries_handle) before one that can change that String in place
   (operand_may_change_string) before anything reads the Array? Its bytes taken
   at the element, the Array kept the String as it was then. */
static int str_lit_reads_late(Compiler *c, const int *els, int n) {
  int carried = 0;
  for (int j = 0; j < n; j++) {
    if (nt_kind(c->nt, els[j]) == NK_SplatNode || nil_store_sfx(c, "Str", els[j])[0]) return 0;
    if (carried && operand_may_change_string(c, els[j])) return 1;
    carried |= lit_elem_carries_handle(c, els[j]);
  }
  return 0;
}
/* The pushes of such a literal into String Array _t<t>: each element in
   its order into a rooted temp, a handle-carrying one as its handle, then
   each pushed once all ran. */
static void emit_str_lit_late(Compiler *c, const int *els, int n, int t) {
  int *tmp = sp_xmalloc(sizeof(int) * (size_t)(n > 0 ? n : 1));
  char *hnd = sp_xmalloc((size_t)(n > 0 ? n : 1));
  for (int j = 0; j < n; j++) {
    Buf el; memset(&el, 0, sizeof el);
    tmp[j] = ++g_tmp;
    hnd[j] = (char)lit_elem_carries_handle(c, els[j]);
    /* (one representation: the element's text may be bytes whatever
       carries the handle, so the handle is taken through its face) */
    if (hnd[j]) emit_expr_into(c, els[j], repr_rendered(c, TY_STRING, 1), &el);
    else emit_coerce(c, els[j], TY_STRING, CO_HOLD, "an Array literal's element", &el);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "%s _t%d = %s; SP_GC_ROOT%s(_t%d);\n", hnd[j] ? "sp_String *" : "const char *", tmp[j],
               el.p ? el.p : "NULL", hnd[j] ? "" : "_STR", tmp[j]);
    free(el.p);
  }
  /* each as the Array holds it: a handle as itself, bytes as their handle
     (emit_typed_elem_hold), taken at the push */
  for (int j = 0; j < n; j++) {
    char tx[32];
    snprintf(tx, sizeof tx, "_t%d", tmp[j]);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_StrArray_push%s(_t%d, ", typed_elem_store_sfx(TY_STR_ARRAY), t);
    if (hnd[j]) buf_puts(g_pre, tx);
    else emit_typed_elem_hold(c, -1, TY_STR_ARRAY, tx, g_pre);
    buf_puts(g_pre, ");\n");
  }
  free(tmp);
  free(hnd);
}

/* (a large literal of literals is a static table, not a push or set per element: cc's time grows with their square in one function) */
enum { LIT_TABLE_MIN_ROWS = 64 };

/* Only literal nodes with a static initializer may skip evaluation. The
   destination picks the form: a boxed row, a String key's bytes, or the
   typed element (including a String handle). Conversions, substitutions
   and allocations stay on the ordinary store path. */
static int lit_scalar(Compiler *c, int id, Repr slot, Buf *rows) {
  const NodeTable *nt = c->nt;
  if (id < 0 || arg_ran_first(id, 0)) return 0;
  const char *form;
  int boxed = slot.as_ty == TY_POLY;
  switch (nt_kind(nt, id)) {
    case NK_IntegerNode:
      if (nt_str(nt, id, "bigval")) return 0;
      form = "SP_LIT_INT"; break;
    case NK_FloatNode: form = "SP_LIT_FLT"; break;
    case NK_TrueNode: case NK_FalseNode: form = "SP_LIT_BOOL"; break;
    case NK_SymbolNode: form = "SP_LIT_SYM"; break;
    case NK_StringNode:
      if (!repr_frozen_literal(c, id)) return 0;
      form = "SP_LIT_STR"; break;
    case NK_NilNode:
      if (!boxed) return 0;
      buf_puts(rows, "SP_LIT_NIL,");
      return 1;
    default: return 0;
  }
  if (!boxed && repr_as_ty(c, id) != slot.as_ty) return 0;
  if (boxed) buf_printf(rows, "%s(", form);
  if (nt_kind(nt, id) == NK_StringNode && (boxed || slot.handle)) {
    if (!emit_frozen_literal_handle(c, id, rows)) return 0;
  }
  else emit_expr(c, id, rows);
  buf_puts(rows, boxed ? ")," : ",");
  return 1;
}

static int lit_table_elem(Compiler *c, int id, Buf *rows) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_ArrayNode) {
    if (arg_ran_first(id, 0) || repr_as_ty(c, id) != TY_POLY_ARRAY) return 0;
    int n = 0;
    const int *els = nt_arr(nt, id, "elements", &n);
    buf_printf(rows, "SP_LIT_ARRAY(%d),", n);
    for (int e = 0; e < n; e++)
      if (!lit_table_elem(c, els[e], rows)) return 0;
    return 1;
  }
  return lit_scalar(c, id, repr_rendered(c, TY_POLY, 0), rows);
}

static int lit_rows_at_least(const NodeTable *nt, int id, int want) {
  NodeKind k = id >= 0 ? nt_kind(nt, id) : NK_NilNode;
  if (k == NK_AssocNode)
    return lit_rows_at_least(nt, nt_ref(nt, id, "key"), want) + lit_rows_at_least(nt, nt_ref(nt, id, "value"), want);
  if (k != NK_ArrayNode && k != NK_HashNode) return 1;
  int n = 0, rows = 1;
  const int *els = nt_arr(nt, id, "elements", &n);
  for (int j = 0; j < n && rows < want; j++) rows += lit_rows_at_least(nt, els[j], want);
  return rows;
}

static int lit_table(Compiler *c, int id, int is_hash) {
  const NodeTable *nt = c->nt;
  int n = 0;
  const int *els = nt_arr(nt, id, "elements", &n);
  if (lit_rows_at_least(nt, id, LIT_TABLE_MIN_ROWS) < LIT_TABLE_MIN_ROWS) return -1;
  Buf rows; memset(&rows, 0, sizeof rows);
  int ok = 1;
  buf_printf(&rows, "%s(%d),", is_hash ? "SP_LIT_HASH" : "SP_LIT_ARRAY", n);
  for (int j = 0; j < n && ok; j++) {
    if (!is_hash) { ok = lit_table_elem(c, els[j], &rows); continue; }
    if (nt_kind(nt, els[j]) != NK_AssocNode || kwh_elem_dropped(nt, id, j)) { ok = 0; break; }
    ok = lit_table_elem(c, nt_ref(nt, els[j], "key"), &rows) &&
         lit_table_elem(c, nt_ref(nt, els[j], "value"), &rows);
  }
  if (!ok) { free(rows.p); return -1; }
  int lt = ++g_tmp;
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "static const sp_RbVal _lt%d[] = { %s };\n", lt, rows.p);
  free(rows.p);
  return lt;
}

/* A typed literal pays for the loop past a few hundred rows. Build the
   columns off to the side so one nonconstant leaves the whole literal to
   the ordinary emitter, including its evaluation order and nil stores. */
enum { LIT_LOOP_MIN_ROWS = 256 };

static int emit_lit_loop(Compiler *c, int id, TyKind rt, int t, const int *els, int n) {
  const NodeTable *nt = c->nt;
  if (lit_rows_at_least(nt, id, LIT_LOOP_MIN_ROWS) < LIT_LOOP_MIN_ROWS) return 0;
  int hash = ty_is_hash(rt), ncols = hash ? 2 : 1;
  Repr elem = repr_rendered(c, typed_elem_kind(rt), typed_elem_is_handle(rt));
  Repr col[2] = { hash ? repr_rendered(c, ty_hash_key(rt), 0) : elem, elem };
  Buf rows[2] = {0};
  int ok = 0;
  for (int j = 0; j < n; j++) {
    int e = els[j];
    if (hash) {
      if (nt_kind(nt, e) != NK_AssocNode || kwh_elem_dropped(nt, id, j)) goto done;
      if (!lit_scalar(c, nt_ref(nt, e, "key"), col[0], &rows[0])) goto done;
      e = nt_ref(nt, e, "value");
    }
    if (!lit_scalar(c, e, elem, &rows[ncols - 1])) goto done;
  }
  int lc = ++g_tmp;
  for (int i = 0; i < ncols; i++) {
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "static %s const _lc%d_%d[] = { %s };\n", c_repr_type_name(col[i]), lc, i, rows[i].p);
  }
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "for (sp_int _li%d = 0; _li%d < %d; _li%d++) ", lc, lc, n, lc);
  if (hash) emit_hash_entry(g_pre, rt, "set");
  else emit_array_entry(g_pre, array_kind(rt), "push");
  buf_printf(g_pre, "(_t%d", t);
  for (int i = 0; i < ncols; i++) buf_printf(g_pre, ", _lc%d_%d[_li%d]", lc, i, lc);
  buf_puts(g_pre, ");\n");
  ok = 1;
done:
  free(rows[0].p);
  free(rows[1].p);
  return ok;
}

/* See codegen_internal.h. */
int emit_deferred_hash_pair(Compiler *c, int id, const int *els, int n, int j, Repr hr, int t, Buf *deferred) {
  const NodeTable *nt = c->nt;
  int key = nt_ref(nt, els[j], "key"), val = nt_ref(nt, els[j], "value");
  TyKind ht = hr.as_ty;
  int poly_poly = repr_hash_is(hr, TY_POLY, TY_POLY);
  int sym_poly = repr_hash_is(hr, TY_SYMBOL, TY_POLY) || repr_hash_is(hr, TY_STRING, TY_POLY);
  const char *hn = ty_hash_cname(ht);
  int defer_active = deferred->len != 0;
  /* In CRuby, contiguous plain assoc pairs evaluate all keys and values before
     inserting into the Hash (flushed ahead of any `**` splat). When a pair has
     a potentially mutable String key and a later pair in the same run can run
     code (`{s => 1, "z" => change(s)}`), capture each pair's key (as its live
     sp_String * handle or boxed sp_RbVal) and value into rooted temps in Ruby
     order, then emit the Hash_set calls once the run finishes so in-place key
     mutations from later pairs are visible at insertion time while preserving
     insertion order and last-wins key overwrite. */
  TyKind kty = repr_as_ty(c, key);
  int key_immut = repr_frozen_literal(c, key) ||
                  (poly_poly && (kty == TY_INT || kty == TY_FLOAT || kty == TY_BIGINT ||
                                 kty == TY_RATIONAL || kty == TY_COMPLEX ||
                                 kty == TY_SYMBOL || kty == TY_BOOL || kty == TY_NIL));
  if (!defer_active && ty_is_hash(ht) && (ty_hash_key(ht) == TY_STRING || poly_poly) && !key_immut) {
    for (int m = j + 1; m < n; m++) {
      if (nt_kind(nt, els[m]) == NK_AssocSplatNode) break;
      if (kwh_elem_dropped(nt, id, m)) {
        if (order_runs_code(c, nt_ref(nt, els[m], "value"))) { defer_active = 1; break; }
        continue;
      }
      if (order_runs_code(c, nt_ref(nt, els[m], "key")) ||
          order_runs_code(c, nt_ref(nt, els[m], "value"))) {
        defer_active = 1;
        break;
      }
    }
  }
  if (defer_active) {
    int key_u = nt_paren_single(nt, key);
    int tk = ++g_tmp;
    int tk_is_handle = 0;
    Buf kb = {0};
    if (poly_poly) {
      emit_boxed(c, key, &kb);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_RbVal _t%d = %s; ", tk, kb.p ? kb.p : "sp_box_nil()");
      emit_gc_root_tmp_h(c, TY_POLY, 0, tk, g_pre);
      buf_puts(g_pre, "\n");
    }
    else if (ty_hash_key(ht) == TY_STRING && !view_head_held(c, key) && string_slot_read(c, key)) {
      emit_strbuf_handle_of(c, key_u, &kb);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_String *_t%d = %s; ", tk, kb.p ? kb.p : "NULL");
      emit_gc_root_tmp_h(c, TY_STRING, 1, tk, g_pre);
      buf_puts(g_pre, "\n");
      tk_is_handle = 1;
    }
    else if (ty_hash_key(ht) == TY_STRING && repr_as_ty(c, key) == TY_STRING && repr_of(c, key).kind != RK_BOXED) {
      emit_str_form_handle(c, key, &kb);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_String *_t%d = %s; ", tk, kb.p ? kb.p : "NULL");
      emit_gc_root_tmp_h(c, TY_STRING, 1, tk, g_pre);
      buf_puts(g_pre, "\n");
      tk_is_handle = 1;
    }
    else {
      TyKind kt = ty_hash_key(ht);
      emit_coerce(c, key, kt, CO_HOLD, "a Hash literal's key", &kb);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "%s _t%d = %s; ", c_bytes_type_name(kt), tk, kb.p ? kb.p : "");
      if (needs_root(kt)) emit_gc_root_tmp(c, kt, tk, g_pre);
      buf_puts(g_pre, "\n");
    }
    free(kb.p);

    Buf vb = {0};
    if (sym_poly || poly_poly) {
      emit_boxed(c, val, &vb);
    }
    else if (typed_elem_is_handle(ht)) {
      Buf ev = {0};
      if (emit_typed_elem_coerce(c, val, ht, "a Hash literal's value", &ev)) buf_puts(&vb, ev.p ? ev.p : "");
      else emit_typed_elem_hold(c, val, ht, ev.p ? ev.p : "", &vb);
      free(ev.p);
    }
    else emit_coerce(c, val, ty_hash_val(ht), CO_HOLD, "a Hash literal's value", &vb);
    int vheld = typed_elem_is_handle(ht);
    TyKind vt = (sym_poly || poly_poly) ? TY_POLY : vheld ? TY_STRING : ty_hash_val(ht);
    int vt_h = !(sym_poly || poly_poly) && vheld;
    int tv = ++g_tmp;
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "%s _t%d = %s; ",
               vt == TY_POLY ? "sp_RbVal" : c_repr_type_name(repr_rendered(c, vt, vt_h)),
               tv, vb.p ? vb.p : "");
    emit_gc_root_tmp_h(c, vt, vt_h, tv, g_pre);
    buf_puts(g_pre, "\n");
    free(vb.p);

    emit_indent(deferred, g_indent);
    emit_elem_entry(deferred, 1, ht, hn, "set", typed_elem_store_sfx(ht));
    buf_printf(deferred, "(_t%d, ", t);
    if (tk_is_handle) buf_printf(deferred, "sp_strbuf_read(_t%d)", tk);
    else buf_printf(deferred, "_t%d", tk);
    buf_printf(deferred, ", _t%d);\n", tv);
    return 1;
  }
  return 0;
}

void emit_flush_hash_pairs(Buf *deferred) {
  if (!deferred->len) return;
  buf_puts(g_pre, deferred->p);
  free(deferred->p);
  *deferred = (Buf){0};
}

/* An Array or Hash literal ([...], {...}, a keyword hash) (emit_expr_node's arms, in their order) */
static int emit_array_hash_literal_expr(Compiler *c, int id, Buf *b, const NodeTable *nt, NodeKind ty_k, int block) {
  if (ty_k == NK_ArrayNode) {
    int n = 0;
    const int *els = nt_arr(nt, id, "elements", &n);
    Repr atr = repr_of(c, id);
    TyKind at = atr.as_ty;
    /* an empty `[]` literal carries no element type of its own; it is
       emitted via the target's type in emit_assign. If we reach here for
       an empty literal, use g_cg.fn.ret_type context (e.g. tail position in a
       poly_array-returning method) before falling back to int array. */
    if (n == 0 && atr.untyped && ty_is_array(g_cg.fn.ret_type)) at = g_cg.fn.ret_type;
    /* a table of Integer rows the analysis builds in place (a literal an
       iterator walks row by row, block_elem_ty) */
    if (n > 0 && ty_is_ptr_array(at) && emit_ptr_array_build(c, id, at, b)) return 1;
    const char *k = array_kind(at);
    if (n == 0 && !k && at != TY_POLY_ARRAY) { buf_puts(b, "sp_IntArray_new()"); return 1; }
    /* poly (mixed-element) array: build an sp_PolyArray of boxed elements */
    if (at == TY_POLY_ARRAY) {
      int lt = lit_table(c, id, 0);
      if (lt >= 0) {
        int t = ++g_tmp;
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "sp_PolyArray *_t%d = sp_lit_poly_array(_lt%d);\n", t, lt);
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", t);
        buf_printf(b, "_t%d", t);
        return 1;
      }
      int t = ++g_tmp;
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_PolyArray *_t%d = sp_PolyArray_new();\n", t);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", t);
      for (int j = 0; j < n; j++) {
        NodeKind ek = nt_kind(nt, els[j]);
        if (ek == NK_SplatNode) {
          /* [*arr] or [*range] -- expand into poly */
          int inner = nt_ref(nt, els[j], "expression");
          if (is_empty_array_lit(nt, inner)) continue;
          Repr ir = repr_of(c, inner);
          TyKind it = ir.as_ty;
          Buf el; memset(&el, 0, sizeof el); emit_expr(c, inner, &el);
          const char *ep = el.p ? el.p : "NULL";
          emit_indent(g_pre, g_indent);
          if (ir.range == TY_FLOAT)
            buf_printf(g_pre, "sp_frange_iter_raise(%s, 1);\n", ep);
          else if (ir.range == TY_INT || ir.range == TY_STRING) {
            /* check if it's a string range (bounds are TY_STRING) */
            int rn = nt_kind(nt, inner) == NK_RangeNode ? inner : -1;
            int rlo = rn >= 0 ? nt_ref(nt, rn, "left") : -1;
            int rhi = rn >= 0 ? nt_ref(nt, rn, "right") : -1;
            /* the runtime tests the argument for truth; it has always been given Prism's bit */
            int rexcl = nt_range_excl(nt, rn) ? NT_RANGE_EXCLUDE_END : 0;
            if (rlo >= 0 && repr_as_ty(c, rlo) == TY_STRING) {
              Buf lo_b; memset(&lo_b, 0, sizeof lo_b); emit_expr(c, rlo, &lo_b);
              Buf hi_b; memset(&hi_b, 0, sizeof hi_b); emit_expr(c, rhi, &hi_b);
              buf_printf(g_pre, "{ sp_StrArray *_sa = sp_StrArray_from_string_range(%s, %s, %d); if (_sa) for (sp_int _si = 0; _si < _sa->len; _si++) sp_PolyArray_push(_t%d, %s); }\n",
                         lo_b.p ? lo_b.p : "NULL", hi_b.p ? hi_b.p : "NULL", rexcl, t, ONE_SA_BOX);
              free(lo_b.p); free(hi_b.p);
            }
            else if (ir.range == TY_STRING)
              /* a String Range held in a variable: its bounds are in the value */
              buf_printf(g_pre, "{ sp_StrArray *_sa = sp_srange_to_a(%s); if (_sa) for (sp_int _si = 0; _si < _sa->len; _si++) sp_PolyArray_push(_t%d, %s); }\n", ep, t, ONE_SA_BOX);
            else {
              buf_printf(g_pre, "{ sp_Range _sr = %s; sp_range_to_a_check(_sr); sp_int _e = _sr.last+(_sr.excl?0:1); for (sp_int _si = _sr.first; _si < _e; _si++) sp_PolyArray_push(_t%d, sp_box_int(_si)); }\n", ep, t);
            }
          }
          else if (ir.elem == TY_INT) {
            /* an element that is nil (the array's nil bit) streams as nil */
            buf_printf(g_pre, "{ sp_IntArray *_sa = %s; if (_sa) for (sp_int _si = 0; _si < _sa->len; _si++) sp_PolyArray_push(_t%d, sp_box_oint(sp_IntArray_oget(_sa, _si))); }\n",
                       ep, t);
          }
          else if (ir.elem == TY_STRING)
            buf_printf(g_pre, "{ sp_StrArray *_sa = %s; if (_sa) for (sp_int _si = 0; _si < _sa->len; _si++) sp_PolyArray_push(_t%d, %s); }\n", ep, t, ONE_SA_BOX);
          else if (ir.elem == TY_FLOAT) {
            buf_printf(g_pre, "{ sp_FloatArray *_sa = %s; if (_sa) for (sp_int _si = 0; _si < _sa->len; _si++) sp_PolyArray_push(_t%d, sp_box_ofloat(sp_FloatArray_oget(_sa, _si))); }\n",
                       ep, t);
          }
          else if (ir.elem == TY_POLY)
            buf_printf(g_pre, "{ sp_PolyArray *_sa = %s; if (_sa) for (sp_int _si = 0; _si < _sa->len; _si++) sp_PolyArray_push(_t%d, _sa->data[_si]); }\n", ep, t);
          else if (ir.kind == RK_BOXED)
            /* `*poly`: whether it holds an array is only known at runtime, so
               splice one level if it is an array, drop nil, else push as-is
               (CRuby splat semantics). A Hash, a Range and an Enumerator go
               through sp_splat_to_array for their pairs, members or items, and
               so does a program object when a class defines #to_a. */
            buf_printf(g_pre, "{ sp_RbVal _sv = %s; if (_sv.tag == SP_TAG_OBJ && (sp_poly_is_hash_kind(_sv.cls_id) || _sv.cls_id == SP_BUILTIN_RANGE || _sv.cls_id == SP_BUILTIN_STR_RANGE || _sv.cls_id == SP_BUILTIN_ENUMERATOR || _sv.cls_id == SP_BUILTIN_MATCHDATA%s || ((_sv.cls_id == SP_BUILTIN_OBJECT || _sv.cls_id == SP_BUILTIN_BASIC_OBJECT) && _sv.v.p && ((sp_Object *)_sv.v.p)->singleton_to_a))) _sv = sp_splat_to_array(_sv); if (!sp_poly_nil_p(_sv)) sp_PolyArray_flatten_into_n(_t%d, _sv, 1); }\n",
                       ep, obj_to_a_any(c, els[j], inner) ? " || _sv.cls_id >= 0" : "", t);
          /* (not pushed whole: `*md` is md.to_a, its match and its groups) */
          else if (it == TY_MATCHDATA) {
            Buf bx; memset(&bx, 0, sizeof bx); emit_boxed(c, inner, &bx);
            buf_printf(g_pre, "sp_PolyArray_flatten_into_n(_t%d, sp_splat_to_array(%s), 1);\n", t, bx.p ? bx.p : "sp_box_nil()");
            free(bx.p);
          }
          else if (it == TY_ENUMERATOR) {
            /* an Enumerator spreads the items it yields */
            Buf bx; memset(&bx, 0, sizeof bx); emit_boxed(c, inner, &bx);
            buf_printf(g_pre, "sp_PolyArray_flatten_into_n(_t%d, sp_splat_to_array(%s), 1);\n", t, bx.p ? bx.p : "sp_box_nil()");
            free(bx.p);
          }
          else if (it == TY_NIL)
            /* a statically-nil splat contributes nothing (`[*nil]` == []);
               a call answering it still runs */
            buf_printf(g_pre, "(void)(%s);\n", ep);
          /* a nullable Integer or Float holding nil is that nil */
          else if ((ty_is_int_or_float(it)) && repr_has_opt(c, inner)) {
            Buf bx; memset(&bx, 0, sizeof bx); emit_boxed(c, inner, &bx);
            buf_printf(g_pre, "{ sp_RbVal _sv = %s; if (_sv.tag != SP_TAG_NIL) sp_PolyArray_push(_t%d, _sv); }\n",
                       bx.p ? bx.p : "sp_box_nil()", t);
            free(bx.p);
          }
          else { Buf bx; memset(&bx, 0, sizeof bx); emit_boxed(c, inner, &bx); buf_printf(g_pre, "sp_PolyArray_push(_t%d, %s);\n", t, bx.p ? bx.p : "sp_box_nil()"); free(bx.p); }
          free(el.p);
        }
        else if (kwh_only_spreads(nt, els[j])) {
          /* `[1, **h]`: CRuby leaves the keyword hash out when every spread
             is empty. The hash is its own rooted temp, and only
             sp_poly_length runs before the push, so the box needs no root. */
          int th = hold_operand_pre(c, els[j], TY_POLY, 1, ++g_tmp, 0);
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "if (sp_poly_length(_t%d) > 0) sp_PolyArray_push(_t%d, _t%d);\n", th, t, th);
        }
        else {
          Buf el; memset(&el, 0, sizeof el);
          emit_boxed(c, els[j], &el);
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "sp_PolyArray_push(_t%d, ", t);
          buf_puts(g_pre, el.p ? el.p : "");
          buf_puts(g_pre, ");\n");
          free(el.p);
        }
      }
      buf_printf(b, "_t%d", t);
      return 1;
    }
    if (!k) unsupported(c, id, "array literal (element type)");
    int t = ++g_tmp;
    emit_indent(g_pre, g_indent);
    /* a literal of n elements and no splat takes its buffer at n */
    int lit_n = array_has_new_cap(k) && !nt_array_has_splat(nt, id) ? n : 0;
    if (lit_n) buf_printf(g_pre, "sp_%sArray *_t%d = sp_%sArray_new_cap(%d);\n", k, t, k, lit_n);
    else buf_printf(g_pre, "sp_%sArray *_t%d = sp_%sArray_new();\n", k, t, k);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", t);
    if (emit_lit_loop(c, id, at, t, els, n)) {
      buf_printf(b, "_t%d", t);
      return 1;
    }
    if (sp_streq(k, "Str") && str_lit_reads_late(c, els, n)) {
      emit_str_lit_late(c, els, n, t);
      buf_printf(b, "_t%d", t);
      return 1;
    }
    for (int j = 0; j < n; j++) {
      NodeKind ek = nt_kind(nt, els[j]);
      if (ek == NK_SplatNode) {
        /* [*range] or [*arr] inside a typed array literal */
        int inner = nt_ref(nt, els[j], "expression");
        if (is_empty_array_lit(nt, inner)) continue;
        Repr ir = repr_of(c, inner);
        TyKind it = ir.as_ty;
        Buf el; memset(&el, 0, sizeof el); emit_expr(c, inner, &el);
        const char *ep = el.p ? el.p : "NULL";
        emit_indent(g_pre, g_indent);
        if (ir.range == TY_FLOAT)
          buf_printf(g_pre, "sp_frange_iter_raise(%s, 1);\n", ep);
        else if (ir.range == TY_INT || ir.range == TY_STRING) {
          int rn2 = nt_kind(nt, inner) == NK_RangeNode ? inner : -1;
          int rlo2 = rn2 >= 0 ? nt_ref(nt, rn2, "left") : -1;
          /* the argument is Prism's bit, as above */
          int rexcl2 = nt_range_excl(nt, rn2) ? NT_RANGE_EXCLUDE_END : 0;
          if (rlo2 >= 0 && repr_as_ty(c, rlo2) == TY_STRING) {
            int rhi2 = nt_ref(nt, rn2, "right");
            Buf lo2; memset(&lo2, 0, sizeof lo2); emit_expr(c, rlo2, &lo2);
            Buf hi2; memset(&hi2, 0, sizeof hi2); emit_expr(c, rhi2, &hi2);
            buf_printf(g_pre, "{ sp_StrArray *_sa = sp_StrArray_from_string_range(%s, %s, %d); if (_sa) for (sp_int _si = 0; _si < _sa->len; _si++) ",
                       lo2.p ? lo2.p : "NULL", hi2.p ? hi2.p : "NULL", rexcl2);
            emit_array_entry(g_pre, "Str", "push"); buf_printf(g_pre, "(_t%d, _sa->data[_si]); }\n", t);
            free(lo2.p); free(hi2.p);
          }
          else {
            buf_printf(g_pre, "{ sp_Range _sr = %s; sp_range_to_a_check(_sr); sp_int _e = _sr.last+(_sr.excl?0:1); for (sp_int _si = _sr.first; _si < _e; _si++) sp_%sArray_push(_t%d, _si); }\n", ep, k, t);
          }
        }
        else if (ir.elem == TY_INT && sp_streq(k, "Int"))
          /* not the slot itself: a nil lives in the bitmap, and the slot alone reads 0 */
          buf_printf(g_pre, "{ sp_IntArray *_sa = %s; if (_sa) for (sp_int _si = 0; _si < _sa->len; _si++) sp_%sArray_push_o(_t%d, sp_IntArray_oget(_sa, _si)); }\n", ep, k, t);
        else if (ir.elem == TY_STRING && sp_streq(k, "Str"))
        { buf_printf(g_pre, "{ sp_StrArray *_sa = %s; if (_sa) for (sp_int _si = 0; _si < _sa->len; _si++) ", ep);
          emit_array_entry(g_pre, "Str", "push"); buf_printf(g_pre, "(_t%d, _sa->data[_si]); }\n", t); }
        else if (ir.elem == TY_FLOAT && sp_streq(k, "Float"))
          buf_printf(g_pre, "{ sp_FloatArray *_sa = %s; if (_sa) for (sp_int _si = 0; _si < _sa->len; _si++) sp_FloatArray_push_o(_t%d, sp_FloatArray_oget(_sa, _si)); }\n", ep, t);
        else if (it == TY_NIL)
          /* a statically-nil splat contributes nothing (`[*nil]` == []);
             a call answering it still runs */
          buf_printf(g_pre, "(void)(%s);\n", ep);
        /* nor does a nullable Integer or Float holding nil */
        else if (((it == TY_INT && sp_streq(k, "Int")) || (it == TY_FLOAT && sp_streq(k, "Float"))) &&
                 repr_has_opt(c, inner)) {
          Buf ov; memset(&ov, 0, sizeof ov);
          emit_oint_expr(c, inner, it, &ov);
          buf_printf(g_pre, "{ %s _sv = %s; if (!_sv.nil) sp_%sArray_push(_t%d, _sv.v); }\n",
                     oint_ctype(it), ov.p ? ov.p : "", k, t);
          free(ov.p);
        }
        else {
          /* Mismatched or unknown element type: emit_expr fallback */
          const char *ns = nil_store_sfx(c, k, inner);
          if (ns[0]) { emit_elem_entry(g_pre, 0, array_kind_ty(k), k, "push", ns); buf_printf(g_pre, "(_t%d, %s);\n", t, ep); }
          else { emit_kind_push(c, g_pre, k, t, ep); buf_puts(g_pre, ";\n"); }
        }
        free(el.p);
      }
else {
        Buf el; memset(&el, 0, sizeof el);
        int is_held = 0;
        /* element preludes flow to g_pre first; an untyped element (a raise
           token, a void call) is coerced to the element type */
        /* an element that can be nil stores with it (the array's own nil) */
        const char *esfx = nil_store_sfx(c, k, els[j]);
        if (esfx[0] && (sp_streq(k, "Int") || sp_streq(k, "Float"))) emit_elem_store_value(c, k, els[j], &el);
        else if (repr_of(c, els[j]).untyped) emit_unresolved_coerced(c, els[j], ty_array_elem(at), &el);
        else is_held = emit_typed_elem_coerce(c, els[j], at, "an Array literal's element", &el);
        emit_indent(g_pre, g_indent);
        /* each element as the Array holds it (emit_typed_elem_hold) */
        buf_printf(g_pre, "sp_%sArray_push%s(_t%d, ", k, esfx[0] ? esfx : typed_elem_store_sfx(at), t);
        if (esfx[0] || is_held) buf_puts(g_pre, el.p ? el.p : "");
        else emit_typed_elem_hold(c, els[j], at, el.p ? el.p : "", g_pre);
        buf_puts(g_pre, ");\n");
        free(el.p);
      }
    }
    buf_printf(b, "_t%d", t);
    return 1;
  }
  if (nt_is_hash_kind(ty_k)) {
    Repr hr = repr_of(c, id);
    TyKind ht = hr.as_ty;
    const char *hn = ty_hash_cname(ht);
    if (!hn) {
      /* Empty `{}` with unknown type: fall back to StrPolyHash */
      int ne2 = 0; nt_arr(nt, id, "elements", &ne2);
      if (ne2 == 0) hn = "StrPoly";
      else unsupported(c, id, "hash literal (key/value type)");
    }
    int lt = repr_hash_is(hr, TY_POLY, TY_POLY) && ty_k == NK_HashNode ? lit_table(c, id, 1) : -1;
    if (lt >= 0) {
      int t = ++g_tmp;
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_PolyPolyHash *_t%d = sp_lit_poly_hash(_lt%d);\n", t, lt);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", t);
      buf_printf(b, "_t%d", t);
      return 1;
    }
    int n = 0;
    const int *els = nt_arr(nt, id, "elements", &n);
    int t = ++g_tmp;
    emit_indent(g_pre, g_indent);
    /* a literal of n pairs and no `**` takes its tables at n (sp_hash_cap_for) */
    int lit_n = n;
    for (int j = 0; j < n && lit_n; j++) if (nt_kind(nt, els[j]) == NK_AssocSplatNode) lit_n = 0;
    if (lit_n) buf_printf(g_pre, "sp_%sHash *_t%d = sp_%sHash_new_cap(%d);\n", hn, t, hn, lit_n);
    else buf_printf(g_pre, "sp_%sHash *_t%d = sp_%sHash_new();\n", hn, t, hn);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", t);
    if (block < 0 && emit_lit_loop(c, id, ht, t, els, n)) {
      buf_printf(b, "_t%d", t);
      return 1;
    }
    int sym_poly = (repr_hash_is(hr, TY_SYMBOL, TY_POLY) || repr_hash_is(hr, TY_STRING, TY_POLY));
    int poly_poly = (repr_hash_is(hr, TY_POLY, TY_POLY));
    Buf deferred = {0};
    for (int j = 0; j < n; j++) {
      NodeKind ek = nt_kind(nt, els[j]);
      if (kwh_elem_dropped(nt, id, j)) { emit_dropped_value(c, nt_ref(nt, els[j], "value"), g_pre); continue; }
      if (ek == NK_AssocSplatNode) {
        emit_flush_hash_pairs(&deferred);
        if (block >= 0) emit_kw_arg_first(c, els[j], j + 1 < n || subtree_has_side_effect(c, block));
        /* `**h`: merge the spread hash into the fresh literal. In `{ **h, k: v }`
           the splat is emitted before the explicit assocs, so a following key
           overrides the merged one (Ruby's last-wins). Only a same-variant
           source merges directly; a differently-typed spread is rejected loudly
           rather than emitting a layout-mismatching update. */
        int src = nt_ref(nt, els[j], "value");
        Repr shr = repr_of(c, src);
        TyKind sh = shr.as_ty;
        const char *shn = ty_hash_cname(sh);
        int nsrc = -1;
        if (shr.untyped && src >= 0 && nt_kind(nt, src) == NK_HashNode) nt_arr(nt, src, "elements", &nsrc);
        /* `**{}` adds nothing */
        if (nsrc == 0) continue;
        if (src >= 0 && (sh == TY_NIL || kw_splat_checked_boxed(c, src) || kw_splat_raises(c, src))) {
          /* `**nil`, `**true`, `**1`, which inference takes for a spread of
             nothing: the operand runs where it stands and converts, raising
             CRuby's TypeError unless it is nil -- or it already has, ahead of
             the call's keywords (emit_ds_hash_materialize), and reads as
             nothing here */
          int ran = nt_kind(nt, src) == NK_NilNode;
          for (int i = 0; i < g_argov.n && !ran; i++) ran = g_argov.node[i] == src;
          if (!ran) {
            Buf sb; memset(&sb, 0, sizeof sb); emit_kw_splat_operand_inline(c, src, &sb);
            emit_indent(g_pre, g_indent);
            buf_printf(g_pre, "%s\n", sb.p ? sb.p : "");
            free(sb.p);
          }
          continue;
        }
        if (shn && sp_streq(shn, hn)) {
          /* same-variant source: a direct typed merge. */
          Buf sb; memset(&sb, 0, sizeof sb); emit_expr(c, src, &sb);
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "sp_%sHash_update(_t%d, %s);\n", hn, t, sb.p ? sb.p : "");
          free(sb.p);
        }
        else if ((shr.kind == RK_BOXED || shn) && poly_poly) {
          /* a poly spread source, or a hash of another variant, into a
             poly-poly literal: its boxed (key,value) pairs set at run time
             (any hash variant). nil spreads nothing, and anything else
             converts through its #to_hash or raises CRuby's TypeError
             (sp_kw_merge_any): the walk alone took a user object or an
             Integer for no pairs at all. */
          int st = ++g_tmp;
          st = hold_operand_pre(c, src, TY_POLY, 1, st, 1);
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "sp_kw_merge_any(_t%d, _t%d);\n", t, st);
        }
        else {
          unsupported(c, id, "hash double-splat of an unmergeable source"); return 1;
        }
        continue;
      }
      if (block >= 0) emit_kw_arg_first(c, els[j], 0);
      int key = nt_ref(nt, els[j], "key");
      int val = nt_ref(nt, els[j], "value");
      if (emit_deferred_hash_pair(c, id, els, n, j, hr, t, &deferred)) continue;
      Buf kb; memset(&kb, 0, sizeof kb);
      if (poly_poly) emit_boxed(c, key, &kb);
      else if (ty_is_hash(ht)) emit_coerce(c, key, ty_hash_key(ht), CO_HOLD, "a Hash literal's key", &kb);
      else emit_expr(c, key, &kb);
      /* A pair's key and value are the set's sibling arguments, as a store's
         are: a key that can allocate goes into a rooted temp ahead of the
         value's build, as the store arm's does. So does a key whose
         variable the value assigns (`{x => (x = 5)}`, `{x => [x = 2]}`):
         CRuby reads the key first, so the temp goes ahead of what the
         value's build puts in the prelude too. Its block closes after the
         set. */
      int tk = -1;
      int key_u = nt_paren_single(nt, key);
      int k_cvar_rm = hash_key_removed_cvar(c, key);
      int krb = ty_is_hash(ht) && read_rebound_by(c, key, val);
      const OpSlot *ks = op_slot_of(c, id, key);
      int korder = (ks && (ks->at == OPA_AHEAD || ks->at == OPA_HOLD)) || order_runs_code(c, key);
      /* (a key that is a shared String slot's read is held as its handle:
         the value may change that String in place before it rebinds the
         variable, and the set takes the String as it is then; a removed cvar
         key must also be read before val so its NameError fires first) */
      if ((krb || korder || (k_cvar_rm && order_runs_code(c, val))) && ty_hash_key(ht) == TY_STRING &&
          !view_head_held(c, key) && string_slot_read(c, key)) {
        int th = ++g_tmp;
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "sp_String *_t%d = ", th);
        emit_strbuf_handle_of(c, key_u, g_pre);
        buf_printf(g_pre, "; "); emit_gc_root_tmp_h(c, TY_STRING, 1, th, g_pre); buf_puts(g_pre, "\n");
        free(kb.p); memset(&kb, 0, sizeof kb);
        buf_printf(&kb, "sp_strbuf_read(_t%d)", th);
        krb = 0; korder = 0; k_cvar_rm = 0;
      }
      if (ty_is_hash(ht) && (subtree_may_allocate(c, key) || krb || korder || (k_cvar_rm && order_runs_code(c, val)) ||
                             (poly_poly && hash_key_box_beside_alloc(c, ty_hash_key(ht), key, val)))) {
        TyKind kt = ty_hash_key(ht);
        tk = ++g_tmp;
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "{ %s _t%d = %s; ", c_bytes_type_name(kt), tk, kb.p ? kb.p : "");
        if (needs_root(kt)) { emit_gc_root_tmp(c, kt, tk, g_pre); buf_puts(g_pre, " "); }
        buf_puts(g_pre, "\n");
      }
      Buf vb; memset(&vb, 0, sizeof vb);
      if (sym_poly || poly_poly) {
        emit_boxed(c, val, &vb);
      }
      /* a String value is held as its handle (elem_held), as an Array
         literal's element is */
      else if (typed_elem_is_handle(ht)) {
        Buf ev; memset(&ev, 0, sizeof ev);
        if (emit_typed_elem_coerce(c, val, ht, "a Hash literal's value", &ev)) buf_puts(&vb, ev.p ? ev.p : "");
        else emit_typed_elem_hold(c, val, ht, ev.p ? ev.p : "", &vb);
        free(ev.p);
      }
      else if (ty_is_hash(ht)) emit_coerce(c, val, ty_hash_val(ht), CO_HOLD, "a Hash literal's value", &vb);
      else emit_expr(c, val, &vb);
      int vheld = typed_elem_is_handle(ht);
      emit_indent(g_pre, g_indent);
      /* a key that is a String slot read borrows the handle's live buffer:
         beside a value that can run code (and mutate the String in place),
         evaluate the value first so the key's bytes are read after it */
      int tv = -1;
      if (tk < 0 && ty_is_hash(ht) && !view_head_held(c, key) && string_slot_read(c, key) &&
          order_runs_code(c, val)) {
        TyKind vt = (sym_poly || poly_poly) ? TY_POLY : vheld ? TY_STRING : ty_hash_val(ht);
        int vt_h = !(sym_poly || poly_poly) && vheld;
        tv = ++g_tmp;
        buf_printf(g_pre, "{ %s _t%d = %s; ", vt == TY_POLY ? "sp_RbVal" : c_repr_type_name(repr_rendered(c, vt, vt_h)), tv, vb.p ? vb.p : "");
        emit_gc_root_tmp_h(c, vt, vt_h, tv, g_pre); buf_puts(g_pre, " ");
      }
      buf_printf(g_pre, "sp_%sHash_set%s(_t%d, ", hn, typed_elem_store_sfx(ht), t);
      if (tk >= 0) buf_printf(g_pre, "_t%d", tk); else buf_puts(g_pre, kb.p ? kb.p : "");
      buf_puts(g_pre, ", ");
      if (tv >= 0) buf_printf(g_pre, "_t%d", tv); else buf_puts(g_pre, vb.p ? vb.p : "");
      buf_puts(g_pre, (tk >= 0 || tv >= 0) ? "); }\n" : ");\n");
      free(kb.p); free(vb.p);
    }
    emit_flush_hash_pairs(&deferred);
    if (block >= 0) view_hold(view_bind_temp(id, t));
    else buf_printf(b, "_t%d", t);
    return 1;
  }
  return 0;
}

/* Bind the literal and its operands in one pass so each spread lands
   before later keyword expressions and before &expr. */
void emit_held_keyword_hash(Compiler *c, int id, int block) {
  emit_array_hash_literal_expr(c, id, NULL, c->nt, NK_KeywordHashNode, block);
}

/* The static answer of an arm's predicate in value position: 1 or 0 for a
   guard the compiler decides (a defined? of a constant, an is_a? or a
   respond_to? it settles, and, for a `block_given? ? a : b` pair, `paired`,
   that), -1 for a run-time one. */
static int if_expr_arm_known(Compiler *c, int pred, int paired) {
  if (pred >= 0 && nt_pass_flag(c->nt, pred, NT_PF_ENGINE_CHECK) > 0)
    return nt_kind(c->nt, pred) == NK_TrueNode ? 1 : 0;
  int df = comp_defined_guard_false(c, pred);
  int dt = df ? 0 : comp_defined_guard_true(c, pred);
  int known = df ? 0 : (dt ? 1 : static_isa_cond(c, pred));
  if (known < 0 && !df && !dt) known = cplan_static_respond_to_cond(c, pred);
  if (known < 0 && !df && !dt && paired) known = static_block_given_cond(c, pred);
  return known;
}

/* The next arm of the ladder headed by `head`, when the C can carry it in the
   same chain: the conditional it holds answers the head's type and form
   (`res`, `res_o`). A nested conditional of another type was converted to the
   outer one as a whole, its arms in its own type first (a splat's length
   dispatch, a Hash beside a boxed nil: the inner raise arm is a boxed nil
   there, and the outer converts the lot), so it stays its own nested
   conditional and the chain ends before it. A ladder's suffixes widen toward
   its head, so a chain breaks at few places however long it is. */
static int ladder_next_same(Compiler *c, int head, int arm, TyKind res, int res_o) {
  int nx = nt_ladder_next(c->nt, arm);
  if (nx < 0) return -1;
  return repr_as_ty(c, nx) == repr_as_ty(c, head) && cond_res_oint(c, nx, res) == res_o ? nx : -1;
}

/* One branch of a value ladder: its leading statements, then its last
   statement assigned into the ladder's one result temp `tr`. */
static void emit_if_branch_value(Compiler *c, const int *stmts, int n, TyKind res, int res_o, int tr) {
  for (int i = 0; i < n - 1; i++) emit_stmt(c, stmts[i], g_pre, g_indent + 2);
  if (n > 0) emit_if_arm_tail(c, stmts[n - 1], res, res_o, tr);
}

/* The `else { ... }` that ends a value ladder: one branch's value. */
static void emit_if_else_value(Compiler *c, const int *stmts, int n, TyKind res, int res_o, int tr) {
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "else {\n");
  emit_if_branch_value(c, stmts, n, res, res_o, tr);
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
}

/* The arms of a value ladder whose branches are statements, or that has no
   else, from `id` on: one loop over the arms (nt_ladder_next), every arm's
   tail assigned into the one result temp `tr` by the conversion the first
   arm's already uses, so the C is `if ... else if ... else` with one temp
   however many arms there are. A later arm whose condition hoists setup
   carries it (emit_ladder_arm_head). A later arm the compiler decides is
   the last one (always true) or is left out (always false), as when it was
   an if of its own; the first arm was decided by the caller. */
static void emit_if_value_arms(Compiler *c, int id, int is_unless, TyKind res, int res_o, int tr) {
  const NodeTable *nt = c->nt;
  for (int arm = id; arm >= 0; ) {
    int sub = nt_ref(nt, arm, is_unless ? "else_clause" : "subsequent");
    int next = ladder_next_same(c, id, arm, res, res_o);
    int tn = 0, en = 0;
    int then_b = nt_ref(nt, arm, "statements");
    const int *tb = then_b >= 0 ? nt_arr(nt, then_b, "body", &tn) : NULL;
    int else_stmts = sub >= 0 && nt_kind(nt, sub) == NK_ElseNode ? nt_ref(nt, sub, "statements") : -1;
    const int *eb = else_stmts >= 0 ? nt_arr(nt, else_stmts, "body", &en) : NULL;
    /* an `elsif` of another type ends the chain: it is the else arm's value */
    int cut_elsif = next < 0 && sub >= 0 && nt_kind(nt, sub) == NK_IfNode;
    if (cut_elsif) { eb = &sub; en = 1; }
    int pred = nt_ref(nt, arm, "predicate");
    if (arm != id) {
      int known = if_expr_arm_known(c, pred, tn == 1 && en == 1);
      if (known >= 0) {
        if (is_unless ? !known : known) {
          emit_if_else_value(c, tb, tn, res, res_o, tr);
          return;
        }
        if (next < 0) {
          if (en > 0) emit_if_else_value(c, eb, en, res, res_o, tr);
          return;
        }
        is_unless = nt_kind(nt, next) == NK_UnlessNode;
        arm = next;
        continue;
      }
      emit_ladder_arm_head(c, pred, is_unless, g_pre, g_indent);
    }
    else {
      /* Emit the condition into its own buffer: any prolog it hoists is a
         statement, and writing it to g_pre after "if (" had been written left
         the declaration in the middle of the expression. */
      Buf cnd; memset(&cnd, 0, sizeof cnd);
      emit_arm_cond(c, pred, is_unless, &cnd);
      emit_indent(g_pre, g_indent);
      buf_puts(g_pre, "if (");
      buf_puts(g_pre, cnd.p ? cnd.p : "0");
      buf_puts(g_pre, ") {\n");
      free(cnd.p);
    }
    /* Then branch: side-effect stmts, then assign last expr to temp. */
    emit_if_branch_value(c, tb, tn, res, res_o, tr);
    emit_indent(g_pre, g_indent);
    buf_puts(g_pre, "}\n");
    if (next < 0) {
      if (cut_elsif || (sub >= 0 && nt_kind(nt, sub) == NK_ElseNode)) emit_if_else_value(c, eb, en, res, res_o, tr);
      return;
    }
    is_unless = nt_kind(nt, next) == NK_UnlessNode;
    arm = next;
  }
}

/* One arm of a ternary ladder (emit_ternary_ladder): its condition and its
   branch's value, each with the setup it hoisted. */
typedef struct {
  int unless, pred, then_node;
  Buf cond, cond_pre;   /* (the first arm's condition is emitted last, by the caller's buffer) */
  Buf val, val_pre;
} TernaryArm;

static int buf_nonempty(const Buf *b) { return b->p && b->p[0]; }

/* Is `arm` a ternary: an if or unless of one value in each branch that no
   static guard decides? That is the shape emit_if_expr gives the flat C
   conditional, or the branch form with a result temp. */
static int ternary_ladder_link(Compiler *c, int head, int arm, TyKind res, int res_o) {
  const NodeTable *nt = c->nt;
  int tn = 0, en = 0;
  int then_b = nt_ref(nt, arm, "statements");
  if (then_b >= 0) nt_arr(nt, then_b, "body", &tn);
  int sub = nt_ref(nt, arm, nt_kind(nt, arm) == NK_UnlessNode ? "else_clause" : "subsequent");
  int else_stmts = sub >= 0 && nt_kind(nt, sub) == NK_ElseNode ? nt_ref(nt, sub, "statements") : -1;
  if (else_stmts >= 0) nt_arr(nt, else_stmts, "body", &en);
  return tn == 1 && en == 1 && if_expr_arm_known(c, nt_ref(nt, arm, "predicate"), 1) < 0 &&
         repr_as_ty(c, arm) == repr_as_ty(c, head) && cond_res_oint(c, arm, res) == res_o;
}

/* A ternary and the ternaries its else arm holds in turn, `a ? x : b ? y : z`,
   from `id` on, written into `b`. Every arm's value is converted to the
   ladder's result `res` directly. With no setup hoisted by any arm and no
   `raise` arm the result is one flat C conditional, `(c1 ? a1 : c2 ? a2 : e)`.
   Otherwise the arms become real branches, `if ... else if ... else`, with
   their setup scoped inside (a flat conditional would run the setup of every
   arm); a later arm's condition that hoists setup carries it inside its
   `else if (({ ... }))` as emit_ladder_arm_head does for a statement ladder,
   and the C stays as deep as one arm. */
static void emit_ternary_ladder(Compiler *c, int id, TyKind res, int res_o, Buf *b) {
  const NodeTable *nt = c->nt;
  int n = 1;
  for (int arm = id, nx; (nx = nt_ladder_next(nt, arm)) >= 0 && ternary_ladder_link(c, id, nx, res, res_o); arm = nx) n++;
  TernaryArm *a = sp_xcalloc((size_t)n, sizeof *a);
  Buf last_val, last_pre;   /* the final else arm */
  memset(&last_val, 0, sizeof last_val); memset(&last_pre, 0, sizeof last_pre);
  int last_node = -1;
  int hoists = 0;
  Buf *sv_pre = g_pre;
  int arm = id;
  for (int k = 0; k < n; k++) {
    int tn = 0, en = 0;
    a[k].unless = nt_kind(nt, arm) == NK_UnlessNode;
    a[k].pred = nt_ref(nt, arm, "predicate");
    a[k].then_node = nt_arr(nt, nt_ref(nt, arm, "statements"), "body", &tn)[0];
    int sub = nt_ref(nt, arm, a[k].unless ? "else_clause" : "subsequent");
    const int *eb = nt_arr(nt, nt_ref(nt, sub, "statements"), "body", &en);
    g_pre = &a[k].val_pre; emit_ternary_arm_o(c, a[k].then_node, res, res_o, &a[k].val);
    if (k) {
      g_pre = &a[k].cond_pre;
      emit_arm_cond(c, a[k].pred, a[k].unless, &a[k].cond);
    }
    if (k == n - 1) { last_node = eb[0]; g_pre = &last_pre; emit_ternary_arm_o(c, last_node, res, res_o, &last_val); }
    else arm = nt_ladder_next(nt, arm);
  }
  g_pre = sv_pre;
  /* a raise, throw, exit or abort arm diverges: it produces no value to assign, so it
     cannot ride the flat C ternary (which needs both arms to be values of
     the result type) -- force the branch form and emit it as a statement. */
  hoists = buf_nonempty(&last_pre) || node_diverges(c, last_node);
  for (int k = 0; k < n; k++)
    hoists = hoists || buf_nonempty(&a[k].val_pre) || buf_nonempty(&a[k].cond_pre) || node_diverges(c, a[k].then_node);
  if (!hoists) {
    buf_puts(b, "(");
    for (int k = 0; k < n; k++) {
      if (k) buf_puts(b, a[k].cond.p ? a[k].cond.p : "0");
      else emit_arm_cond(c, a[k].pred, a[k].unless, b);
      buf_puts(b, " ? ");
      buf_puts(b, a[k].val.p ? a[k].val.p : "0");
      buf_puts(b, " : ");
    }
    buf_printf(b, "%s)", last_val.p ? last_val.p : "0");
  }
  else {
    int tr = ++g_tmp;
    buf_puts(b, "({ ");
    emit_res_ctype(c, res, res_o, b);
    /* braced zero: valid for scalars, pointers, AND by-value structs
       (value-class objects, sp_Range); every branch assigns over it */
    buf_printf(b, " _t%d = {0}; ", tr);
    for (int k = 0; k < n; k++) {
      if (k == 0) {
        buf_puts(b, "if (");
        emit_arm_cond(c, a[k].pred, a[k].unless, b);
        buf_puts(b, ") {\n");
      }
      else if (buf_nonempty(&a[k].cond_pre))
        buf_printf(b, "}\nelse if (({ %s%s; })) {\n", a[k].cond_pre.p, a[k].cond.p ? a[k].cond.p : "0");
      else buf_printf(b, "}\nelse if (%s) {\n", a[k].cond.p ? a[k].cond.p : "0");
      buf_puts(b, a[k].val_pre.p ? a[k].val_pre.p : "");
      /* a diverging arm (raise, throw, exit, abort) is emitted as a statement; the result
         temp keeps its default (never read, since the arm never returns) */
      if (node_diverges(c, a[k].then_node)) buf_printf(b, " %s;\n", a[k].val.p ? a[k].val.p : "0");
      else buf_printf(b, " _t%d = %s;\n", tr, a[k].val.p ? a[k].val.p : "0");
    }
    buf_puts(b, "}\nelse {\n");
    buf_puts(b, last_pre.p ? last_pre.p : "");
    if (node_diverges(c, last_node)) buf_printf(b, " %s;\n", last_val.p ? last_val.p : "0");
    else buf_printf(b, " _t%d = %s;\n", tr, last_val.p ? last_val.p : "0");
    buf_printf(b, "} _t%d; })", tr);
  }
  for (int k = 0; k < n; k++) { free(a[k].cond.p); free(a[k].cond_pre.p); free(a[k].val.p); free(a[k].val_pre.p); }
  free(a); free(last_val.p); free(last_pre.p);
}

/* An if or unless in value position (and the ternary) (emit_expr_node's arms, in their order) */
/* The type a value-position conditional's result slot holds: its own, or boxed
   where it has no C storage type (a void or nil-typed if, an untyped one whose
   every arm diverges). */
static TyKind cond_value_ty(Compiler *c, int id) {
  TyKind res = repr_as_ty(c, id);
  return ty_is_nil_void_or_unknown(res) ? TY_POLY : res;
}
static int emit_if_expr(Compiler *c, int id, Buf *b, const NodeTable *nt, NodeKind ty_k) {
  if (!(ty_k == NK_IfNode || ty_k == NK_UnlessNode)) return 0;
  /* if/unless as a value: a ternary when both branches are single
     value-expressions. Arm emission (boxing / empty-literal typing) lives
     in emit_ternary_arm below the switch. */
  int pred = nt_ref(nt, id, "predicate");
  int then_b = nt_ref(nt, id, "statements");
  int is_unless = ty_k == NK_UnlessNode;
  int sub = nt_ref(nt, id, is_unless ? "else_clause" : "subsequent");
  int tn = 0;
  const int *tb = then_b >= 0 ? nt_arr(nt, then_b, "body", &tn) : NULL;
  int else_stmts = -1;
  if (sub >= 0 && nt_kind(nt, sub) == NK_ElseNode)
    else_stmts = nt_ref(nt, sub, "statements");
  int en = 0;
  const int *eb = else_stmts >= 0 ? nt_arr(nt, else_stmts, "body", &en) : NULL;
  /* A statically-answered defined?, is_a? or block_given? predicate folds to
     its live arm: the dead arm may not even type-check against the
     receiver's storage type (a blockless yield has no type of its own).
     Mirrors emit_if's statement-form fold and the inference fold. */
  {
    int known = if_expr_arm_known(c, pred, 0);
    /* a `block_given? ? a : b` pair: the live arm alone, rendered at the
       result type as the unfolded pair renders each arm */
    if (known < 0 && tn == 1 && en == 1) {
      int bg = static_block_given_cond(c, pred);
      if (bg >= 0) {
        TyKind res = cond_value_ty(c, id);
        emit_ternary_arm_o(c, (is_unless ? !bg : bg) ? tb[0] : eb[0], res, cond_res_oint(c, id, res), b);
        return 1;
      }
    }
    if (known >= 0) {
      int take_then = is_unless ? !known : known;
      if (!take_then && !is_unless && sub >= 0 &&
          nt_kind(nt, sub) == NK_IfNode) {
        emit_expr(c, sub, b);  /* the elsif chain continues as the value */
        return 1;
      }
      int live = take_then ? then_b : else_stmts;
      int ln = 0;
      const int *lb = live >= 0 ? nt_arr(nt, live, "body", &ln) : NULL;
      if (ln == 0) {
        /* no arm is left: the nil, in the form the slot takes, as the
           unfolded pair's absent arm (res_zero) */
        TyKind nres = cond_value_ty(c, id);
        buf_puts(b, res_zero(c, nres, cond_res_oint(c, id, nres)));
        return 1;
      }
      /* The live arm still has to be rendered at the WHOLE expression's
         type, the way the unfolded pair below is: the slot receiving this
         was declared from that type, and the arm's own may be narrower.
         Emitting the arm raw put a `const char *` into an sp_RbVal local
         whenever an is_a? predicate folded (#4280's tmpdir package could
         not compile at its simplest call). */
      TyKind fres = cond_value_ty(c, id);
      /* Only the WIDENING conversion, into a poly result. Forcing a narrower
         one would convert rather than carry -- and where the result type is
         narrower than the arm the analysis has already gone wrong, so the C
         type error that raises is the honest answer, not a silent value. */
      int fbox = fres == TY_POLY && repr_of(c, lb[ln - 1]).kind != RK_BOXED;
      /* ...and an empty `[]` (or `{}`), which has no element kind of its own, takes
         the result's array (or hash) kind as the unfolded pair gives it: emitted raw
         it was the default Integer array, stored into a poly array slot (or
         the Float or String array the analysis gives it beside such an arm) */
      int fempty = 0;
      if ((ty_is_array(fres) || ty_is_hash(fres)) && node_is_empty_container(c, lb[ln - 1]))
        fempty = an_empty_container_kind(c, lb[ln - 1]) == (ty_is_array(fres) ? 1 : 2);
      /* ...and an Integer / Float slot that holds its nil (an sp_oint, as the
         analysis gives `x.is_a?(Integer) ? x : raise` while the dead arm is
         still counted) takes the arm in its oint form, as the unfolded pair
         renders each arm: emitted raw, a plain sp_int went into the sp_oint */
      int fo = cond_res_oint(c, id, fres);
      /* The leading statements go into the PRELUDE, not inside a statement
         expression around the value. The last element is emitted with
         emit_expr, and an arm that is itself a conditional hoists its own
         branches into the prelude -- which is emitted before this whole
         expression. Holding the leading statements here instead put them
         AFTER the code that reads what they assign: `range = H[expected]`
         landed below the `if range.nil?` testing it, so the nil arm always
         won and a branch reached its tail without running its own first
         line (#4139). The prelude keeps them in source order. */
      for (int j = 0; j < ln - 1; j++) emit_stmt(c, lb[j], g_pre, g_indent);
      int tail = lb[ln - 1];
      if (fo || fbox || fempty || node_diverges(c, nt_paren_single(nt, tail)))
        emit_ternary_arm_o(c, tail, fres, fo, b);
      else emit_expr(c, tail, b);
      return 1;
    }
  }
  if (tn == 1 && en == 1) {
    TyKind res = cond_value_ty(c, id);
    /* A void/nil-typed if (e.g. an arm that is a writer call, doom's
       `self.fullscreen = value if respond_to?(...)`), or an untyped one
       whose every arm diverges, has no C storage type -- emit_ctype would
       declare `void _tN` -- so hold the result boxed; void arms degrade
       to nil (cond_value_ty). */
    /* Each arm is emitted with a CAPTURED prelude: an arm whose sub-expressions
       hoist statements (a rooted call argument, a constructed receiver, ...)
       cannot ride a flat C ternary -- a shared prelude would evaluate BOTH
       arms eagerly (`File.exist?(f) ? File.read(f) : x` raised on the
       untaken read). Preludeless arms keep the flat form; otherwise the
       arms become real branches with their preludes scoped inside. A
       ternary in the else arm continues the same conditional. */
    emit_ternary_ladder(c, id, res, cond_res_oint(c, id, res), b);
    return 1;
  }
  /* Multi-stmt branches or no-else: emit as if/else block with a result temp.
     Preludes and the if structure go into g_pre; `b` receives only _t<N>. */
  {
    /* void/nil result: no C storage type (see the ternary form above). */
    TyKind res = cond_value_ty(c, id);
    int res_o = cond_res_oint(c, id, res);
    int tr = ++g_tmp;
    /* Declare the temp and default-initialize it (an absent arm is nil). */
    emit_indent(g_pre, g_indent);
    emit_res_ctype(c, res, res_o, g_pre);
    buf_printf(g_pre, " _t%d = %s;\n", tr, res_zero(c, res, res_o));
    /* The temp is set here, in the statement's prelude, and read where the
       `if` stands in the statement, after what is written ahead of it
       there has run: the receiver, in `src(i).merge(note: ("n#{i}" if
       i > 0))`. A value the branch allocated has no other holder in
       between, and a collection there freed it. Root it, as the case/in
       value's temp is rooted. */
    if (ty_gc_holds_refs(c, res)) {
      emit_indent(g_pre, g_indent);
      emit_gc_root_tmp_refs(c, res, tr, g_pre);
      buf_puts(g_pre, "\n");
    }
    emit_if_value_arms(c, id, is_unless, res, res_o, tr);
    buf_printf(b, "_t%d", tr);
    return 1;
  }
  return 0;
}
/* See codegen_internal.h. */
int logic_value_handle_node(Compiler *c, int v) {
  int u = -1;
  if (vp_one(c->nt, v, VPS_NONE | VP_PARENS_ONLY, &u) != VP1_NODE) return -1;
  NodeKind k = u >= 0 ? nt_kind(c->nt, u) : NK_NONE;
  if (!nt_is_logical_op_kind(k)) return -1;
  int left = nt_ref(c->nt, u, "left"), right = nt_ref(c->nt, u, "right");
  int jump = right >= 0 ? nt_paren_single(c->nt, right) : -1;
  if (jump >= 0 && jump != right && nt_kind(c->nt, jump) == NK_NextNode) jump = right;
  if (jump >= 0 && (nt_kind(c->nt, jump) == NK_ReturnNode ||
                    nt_kind(c->nt, jump) == NK_BreakNode ||
                    nt_kind(c->nt, jump) == NK_NextNode))
    return -1;
  Repr lr = repr_of(c, left);
  return ((lr.as_ty == TY_STRING && lr.strbuf_src == RS_HANDLE) &&
          repr_as_ty(c, u) == TY_STRING) ? u : -1;
}

/* Is `node` a call over a boxed receiver that the inference left untyped?
   Its emission is the poly dispatch, which holds the answer of a call typed
   as no value boxed (emit_poly_method_dispatch), or the boxed unresolved
   token: an sp_RbVal either way. */
static int untyped_boxed_call(Compiler *c, int node) {
  node = nt_paren_single(c->nt, node);
  if (node < 0 || nt_kind(c->nt, node) != NK_CallNode || repr_as_ty(c, node) != TY_UNKNOWN) return 0;
  int recv = nt_ref(c->nt, node, "receiver");
  return recv >= 0 && repr_of(c, recv).kind == RK_BOXED;
}

/* And/or, a rescue modifier and a begin block in value position (emit_expr_node's arms, in their order) */
/* Classify a rescue-modifier expression `e` against target slot `rt` (`id` is
   the enclosing RescueModifierNode): sets *e_nil_out and *hdem_out, and
   returns 1 when `e` diverges and must be emitted for effect alone. */
static int rescue_mod_expr_diverges(Compiler *c, int id, int e, TyKind rt, Repr er,
                                    int *e_nil_out, int *hdem_out) {
  const NodeTable *nt = c->nt;
  TyKind et = er.as_ty;
  int one, e_yields = 0, e_nil = 0, e_val = e;
  switch (vp_one(nt, e, VPS_BEGIN_PLAIN | VP_PARENS_ONLY, &one)) {
  case VP1_NODE:
    e_yields = is_yield_or_blk_param_call(c, one);
    e_nil = nt_kind(nt, one) == NK_NilNode || loop_answers_nil(c, one);   /* a loop runs, then answers nil */
    /* a conditional answering nil (`(x if c)` beside a nil-answering x, a
       missing else) is one too, as its inference judged it, and so is a
       begin with clauses whose body, rescue or else answers nil */
    if (!e_nil && (nt_kind(nt, one) == NK_IfNode || nt_kind(nt, one) == NK_UnlessNode || nt_kind(nt, one) == NK_CaseNode ||
                   nt_kind(nt, one) == NK_BeginNode))
      e_nil = rescue_try_answers_nil(c, one);
    e_val = one;
    break;
  case VP1_NIL: e_nil = 1; break;
  case VP1_MANY: break;
  }
  /* (a call whose value never comes, cplan_diverges, the try's inference skipped too) */
  int e_diverges = (er.untyped || et == TY_VOID || (et == TY_NIL && rt != TY_POLY && e_yields) ||
                    cplan_diverges(c, e, g_cg.self.ie_class_id, g_cg.self.emitting_class_id)) &&
                   !an_empty_container_kind(c, e);
  int hdem = 0;
  /* (an object of a class below the result's is a value it holds, the
     cast spelled: emit_expr_slot) */
  if (!e_diverges && e >= 0 && rt != TY_POLY && et != rt && !(hdem && et == TY_STRING) &&
      !ty_is_numeric(rt) && !(ty_is_object(et) && ty_is_object(rt) && repr_store_fits(c, et, rt)) &&
      nt_kind(nt, e_val) == NK_CallNode)
    e_diverges = 1;
  *e_nil_out = e_nil;
  *hdem_out = hdem;
  return e_diverges;
}

static void emit_rescue_mod_expr_val(Compiler *c, int e, TyKind rt, Repr er, int res_o,
                                     int hdem, int e_nil, Buf *b) {
  if (rt == TY_POLY && er.kind != RK_BOXED) emit_boxed(c, e, b);
  else if (res_o) emit_oint_expr(c, e, rt, b);
  else if (hdem) emit_strbuf_handle_of(c, e, b);
  /* (a nil other than the bare literal -- a loop answering nil, a plain
     begin ending in one -- renders as a boxed nil where it stands: the arm
     runs it and writes the slot's own nil, as for a typed `if` arm) */
  else if (er.as_ty == TY_NIL && e_nil && (nil_value(rt) || nt_kind(c->nt, nt_paren_single(c->nt, e)) != NK_NilNode))
    emit_ternary_arm_o(c, e, rt, res_o, b);
  else emit_expr_slot(c, e, rt, b);
}

/* Emit an rvalue `expr rescue fallback` whose expression provably cannot raise
   (an_rescue_mod_elides_setjmp): skip setjmp and coerce `e` to the modifier's
   result representation. */
static int emit_rescue_modifier_elided(Compiler *c, int id, int e, Buf *b) {
  TyKind rt = repr_as_ty(c, id);
  if (ty_is_nil_void_or_unknown(rt)) rt = TY_POLY;
  int res_o = cond_res_oint(c, id, rt);
  if (e < 0) {
    buf_puts(b, res_o ? oint_nil(rt) : slot_zero(c, rt));
    return 1;
  }
  Repr er = repr_of(c, e);
  int e_nil = 0, hdem = 0;
  int e_diverges = rescue_mod_expr_diverges(c, id, e, rt, er, &e_nil, &hdem);
  if (!e_diverges) {
    buf_puts(b, "(");
    emit_rescue_mod_expr_val(c, e, rt, er, res_o, hdem, e_nil, b);
    buf_puts(b, ")");
    return 1;
  }
  int t = ++g_tmp;
  buf_puts(b, "({ ");
  emit_res_ctype(c, rt, res_o, b);
  buf_printf(b, " _t%d = %s;\n  ", t, res_o ? oint_nil(rt) : slot_zero(c, rt));
  Buf epre; memset(&epre, 0, sizeof epre);
  CgPre sv_pre = cg_pre_enter(&epre, 1);
  Buf ev; memset(&ev, 0, sizeof ev);
  emit_expr_for_effect(c, e, &ev);
  cg_pre_leave(sv_pre);
  buf_drain_to(&epre, b);
  buf_printf(b, "%s; _t%d; })", ev.p ? ev.p : "", t);
  free(ev.p);
  return 1;
}

static int emit_and_or_begin_expr(Compiler *c, int id, Buf *b, const NodeTable *nt, NodeKind ty_k) {
  if (nt_is_logical_op_kind(ty_k)) {
    int is_and = ty_k == NK_AndNode;
    int left = nt_ref(nt, id, "left"), right = nt_ref(nt, id, "right");
    TyKind lt = repr_as_ty(c, left), res = repr_as_ty(c, id);
    /* `v = lookup or return`: the right operand diverges, so it has no value
       for an arm to assign. Run it as a statement inside the short-circuit and
       answer the left, which is the only value the chain can produce (#3777).
       A return or a break in parentheses is the same jump:
       `(v = h[k]) || (return "none")`. A `next` in parentheses is an
       expression that leaves the block by itself (emit_next_expr). */
    int jump = right >= 0 ? nt_paren_single(nt, right) : -1;
    if (jump >= 0 && jump != right && nt_kind(nt, jump) == NK_NextNode) jump = right;
    if (jump >= 0 &&
        (nt_kind(nt, jump) == NK_ReturnNode ||
         nt_kind(nt, jump) == NK_BreakNode ||
         nt_kind(nt, jump) == NK_NextNode)) {
      TyKind vt = lt;
      if (ty_is_nil_void_or_unknown(vt)) vt = TY_POLY;
      int t2 = ++g_tmp;
      Buf lb; memset(&lb, 0, sizeof lb);
      /* an Integer / Float left that can be nil is held as its oint; the
         expression's value is the left's (its oint where the chain can be
         nil, else its value) */
      int lo2 = oint_kind(vt) && repr_has_opt(c, left);
      int ro2 = cond_res_oint(c, id, vt);
      if (vt == TY_POLY && lt != TY_POLY) emit_boxed(c, left, &lb);
      else if (lo2) emit_oint_expr(c, left, vt, &lb);
      else emit_expr(c, left, &lb);
      Buf tc2; memset(&tc2, 0, sizeof tc2);
      if (vt == TY_POLY)       buf_printf(&tc2, "sp_poly_truthy(_t%d)", t2);
      else if (vt == TY_BOOL)  buf_printf(&tc2, "_t%d", t2);
      else if (oint_kind(vt))  buf_printf(&tc2, lo2 ? "(!_t%d.nil)" : "(1)", t2);
      else if (vt == TY_SYMBOL) buf_printf(&tc2, "(_t%d != (sp_sym)-1)", t2);
      else if (vt == TY_CLASS) buf_printf(&tc2, "(!sp_class_nil_p(_t%d))", t2);
      else if (vt == TY_STRING || ty_is_array(vt) || ty_is_hash(vt) || ty_is_object(vt) ||
               vt == TY_PROC || vt == TY_MATCHDATA || vt == TY_EXCEPTION ||
               ty_nullable_builtin_id(vt))
        buf_printf(&tc2, "(_t%d != 0)", t2);
      else buf_puts(&tc2, "1");
      buf_puts(b, "({ ");
      emit_res_ctype(c, vt, lo2, b);
      buf_printf(b, " _t%d = %s; if (%s%s) {\n", t2, lb.p ? lb.p : "0",
                 is_and ? "" : "!", tc2.p ? tc2.p : "1");
      emit_stmt(c, jump, b, g_indent + 1);
      if (lo2 && !ro2) buf_printf(b, "}\n _t%d.v; })", t2);
      else if (!lo2 && ro2) buf_printf(b, "}\n %s(_t%d); })", oint_of(vt), t2);
      else buf_printf(b, "}\n _t%d; })", t2);
      free(lb.p); free(tc2.p);
      return 1;
    }
    /* (both operands Booleans at this site and the chain's own type is a Boolean too: another site's block
       value, which the cached type unifies, makes it boxed, and the flat C `&&` answers an int) */
    if (lt == TY_BOOL && repr_as_ty(c, right) == TY_BOOL && res == TY_BOOL) {
      /* Capture the right operand's prelude: an object subexpression there
         (`a && b.c == x`) hoists a GC-rooted temp that must run inside the
         short-circuit, not above the whole chain (issue #1773). No prelude ->
         the flat C `&&`/`||`; otherwise a real branch scopes it. */
      Buf rarm = {0}, rpre = {0};
      { Buf *sv_pre2 = g_pre; g_pre = &rpre; emit_expr(c, right, &rarm); g_pre = sv_pre2; }
      if (!(rpre.p && rpre.p[0])) {
        buf_puts(b, "(");
        emit_expr(c, left, b);
        buf_puts(b, is_and ? " && " : " || ");
        buf_puts(b, rarm.p ? rarm.p : "0");
        buf_puts(b, ")");
      }
      else {
        int tr = ++g_tmp;
        buf_printf(b, "({ sp_bool _t%d; if (", tr);
        emit_expr(c, left, b);
        if (is_and) buf_printf(b, ") {\n%s_t%d = %s;\n}\nelse { _t%d = 0; } _t%d; })",
                               rpre.p, tr, rarm.p ? rarm.p : "0", tr, tr);
        else        buf_printf(b, ") { _t%d = 1; }\nelse {\n%s_t%d = %s;\n} _t%d; })",
                               tr, rpre.p, tr, rarm.p ? rarm.p : "0", tr);
      }
      free(rarm.p); free(rpre.p);
      return 1;
    }
    /* value form: a || b  ->  truthy(a) ? a : b ;  a && b -> truthy(a) ? b : a.
       Evaluate the left once into a temp; results widen to the unified type.
       The result is always a real value (a nil left boxes to sp_box_nil), never
       void -- a VOID/UNKNOWN unified type (`() && true`, an empty-parens operand
       whose cached type settled void) becomes poly so the temp is not `void`. */
    if (ty_is_nil_void_or_unknown(res)) res = TY_POLY;
    /* A boxed result keeps the same String as any other boxed operand.
       Evaluate it once before testing truthiness or entering the right arm. */
    int lt_hbox = res == TY_POLY && (ty_is_string(lt));
    if (lt_hbox) lt = TY_POLY;
    int t = ++g_tmp;
    int lt_falsy_const = (ty_is_nil_or_void(lt));  /* a nil/void left has no C-typed value */
    /* one representation: a String left that is a handle (a slot's read, an
       element) is held as the handle, so the chain's value keeps its identity
       (`v = h[k] || "d"` answers the Hash's own String); the right arm is
       made a handle too (a literal's is its site's). So is a left typed as
       the handle, and a chain whose value is (`[(s || nil)]` of a String
       parameter s): an arm left as it was, nil's `(0, NULL)` or a literal's
       bytes, made the chain a void * that sp_strbuf_read read the handle
       through as bytes. */
    int lhandle = (lt == TY_STRING && repr_of(c, left).strbuf_src == RS_HANDLE);
    /* An unresolved left emits a poly fallback. One that diverges -- a bare
       name nothing defines raises NameError -- makes the whole chain diverge:
       keep the raise and answer the result's own placeholder, so the slot
       around the chain type-checks, and a chain nested in another reads as
       diverging too (#7164). */
    Buf lunk; memset(&lunk, 0, sizeof lunk);
    /* the untyped left is a call over a boxed receiver: its text is boxed */
    int lboxed = 0;
    /* an empty `[]` / `{}` left (or a freeze / dup / clone / itself of one)
       is built at the result's kind, or at its bare kind for a boxed result,
       which the kept-left arm boxes */
    int lempty = 0;
    if (lt == TY_UNKNOWN) {
      int ek = an_empty_operand_kind(c, left);
      if (ek && res == TY_POLY) { lt = ek == 1 ? TY_POLY_ARRAY : TY_STR_POLY_HASH; lempty = 1; }
      else if (ek == 1 ? ty_is_array(res) : ek == 2 && ty_is_hash(res)) { lt = res; lempty = 1; }
    }
    if (lt == TY_UNKNOWN) {
      emit_expr(c, left, &lunk);
      if (text_diverges(lunk.p ? lunk.p : "")) {
        buf_printf(b, "((void)(%s), %s)", lunk.p,
                   res == TY_POLY ? "sp_box_nil()" : default_value_from_compiler(c, res));
        free(lunk.p);
        return 1;
      }
      /* A call over a boxed receiver the inference left untyped is the poly
         dispatch, whose answer is boxed when its type is no value (every
         candidate for the name unsettled: a method in a module nothing
         includes, whose body is a deferred refusal), as the unresolved
         token is: hold the left boxed and test its truth. Declared at the
         result's type, `request.cookies_digest || "SHA1"` put the sp_RbVal
         in a `const char *` and read it as always truthy. */
      if (untyped_boxed_call(c, left)) { lt = TY_POLY; lboxed = 1; }
      /* so is an untyped if or chain (untyped_cond_node): its value is held
         boxed, and its truth is the box's, not a constant */
      else if (untyped_cond_node(c, left)) { lt = TY_POLY; lboxed = 1; }
    }
    const char *ltxt = lunk.p ? lunk.p : "";
    /* an Integer or Float left that can be nil is held as its oint (lo);
       the chain's value is an oint when either side can be nil (ro) */
    int lo = oint_kind(lt) && !lt_falsy_const && repr_has_opt(c, left);
    int ro = cond_res_oint(c, id, res);
    buf_puts(b, "({ ");
    if (lo) buf_puts(b, oint_ctype(lt));
    else if (lhandle) buf_puts(b, "sp_String *");
    else emit_ctype(c, (lt == TY_UNKNOWN || lt_falsy_const) ? res : lt, b);
    buf_printf(b, " _t%d = ", t);
    if (lt_falsy_const) {
      buf_puts(b, "("); emit_expr_for_effect(c, left, b); buf_puts(b, ", ");
      buf_puts(b, res == TY_POLY ? "sp_box_nil()" : default_value_from_compiler(c, res == TY_UNKNOWN ? TY_INT : res));
      buf_puts(b, ")");
    }
    /* an unresolved (TY_UNKNOWN) left emits a poly fallback (sp_box_nil); coerce
       it to the unified scalar result so the temp's declared type matches. */
    else if (lt == TY_UNKNOWN && res == TY_INT) buf_printf(b, "sp_poly_to_i(%s)", ltxt);
    else if (lt == TY_UNKNOWN && res == TY_FLOAT) buf_printf(b, "sp_poly_to_f(%s)", ltxt);
    /* a bool-unified chain with an unresolved left (a poly dispatch whose
       node type stayed unknown, e.g. alias-to-reader through a poly element):
       take its truthiness, mirroring the int/float coercions (#3276) */
    else if (lt == TY_UNKNOWN && res == TY_BOOL) buf_printf(b, "sp_poly_truthy(%s)", ltxt);
    /* The left may be an unresolved call emitting an sp_RbVal raise token
       (`x.details || "~"`, where details is typed String from the `||` but
       lowers to sp_raise_nomethod); coerce it to the temp's DECLARED type (res
       when the left itself is unknown) rather than assigning the raw token. A
       normal left emits unchanged. */
    else if (lt == TY_UNKNOWN) emit_unresolved_coerced_text(c, left, res, ltxt, b);
    else if (lboxed) buf_puts(b, ltxt);   /* the boxed dispatch, emitted above */
    else if (lempty && emit_empty_literal_as(c, left, lt, b)) { }
    else if (lo) emit_oint_expr(c, left, lt, b);
    else if (lt_hbox) emit_boxed(c, left, b);
    else if (lhandle) emit_strbuf_handle_of(c, left, b);
    else emit_unresolved_coerced(c, left, lt, b);
    free(lunk.p);
    buf_puts(b, "; ");
    /* Truthiness of the left, built into its own buffer so the arms can be
       captured before it is committed to `b`. */
    Buf tcond; memset(&tcond, 0, sizeof tcond);
    if (lt == TY_POLY)      buf_printf(&tcond, "sp_poly_truthy(_t%d)", t);
    else if (lt == TY_BOOL) buf_printf(&tcond, "_t%d", t);
    else if (lt_falsy_const) buf_puts(&tcond, "0");
    else if (oint_kind(lt)) buf_printf(&tcond, lo ? "(!_t%d.nil)" : "(1)", t);  /* a nullable scalar reads falsy at nil; a plain one is always truthy */
    else if (lt == TY_STRING || ty_is_array(lt) || ty_is_hash(lt) || ty_is_object(lt) ||
             lt == TY_PROC || lt == TY_MATCHDATA || lt == TY_EXCEPTION ||
             lt == TY_BIGINT || ty_nullable_builtin_id(lt))
      buf_printf(&tcond, "(_t%d != 0)", t);  /* nullable pointer: NULL reads falsy */
    else if (lt == TY_SYMBOL) buf_printf(&tcond, "(_t%d != (sp_sym)-1)", t);  /* nilable symbol sentinel */
    else if (lt == TY_UNKNOWN && res == TY_BOOL) buf_printf(&tcond, "_t%d", t);  /* temp holds sp_poly_truthy(left) (#3276) */
    else if (lt == TY_CLASS) buf_printf(&tcond, "(!sp_class_nil_p(_t%d))", t);
    else                    buf_puts(&tcond, "1");  /* concrete value: always truthy */
    /* Capture each arm (widened to res). The RIGHT arm's prelude is captured
       separately: an object subexpression there (`a && b.c`) hoists a GC-rooted
       temp, which must be evaluated INSIDE the short-circuit -- after the left,
       and only when the left is truthy -- not lifted above the whole chain
       (issue #1773). The kept-left arm is pure temp/box and never hoists. */
    Buf larm = {0}, rarm = {0};
    Buf rpre; memset(&rpre, 0, sizeof rpre);
    #define EMIT_ARM(IS_RIGHT, TB) do { \
      if (IS_RIGHT) { \
        if (lhandle && (ty_is_string(res))) emit_strbuf_handle_of(c, right, (TB)); \
        else emit_ternary_arm_o(c, right, res, ro, (TB)); \
      } \
      else { if (res == TY_POLY && lt != TY_POLY) { /* box the temp by left type */ \
               /* In `a && b` the kept-left arm is reached only when the left is
                  FALSY, and for a scalar slot that means it holds nil:
                  box it as nil, or the result answers nil? with
                  false and survives compact. `a || b` keeps a truthy left, so
                  there the plain box is right. */ \
               if (oint_kind(lt) && lo) buf_printf((TB), "%s(_t%d)", oint_box(lt), t); \
               else if (lt==TY_INT) { if (is_and) buf_puts((TB), "sp_box_nil()"); \
                                 else buf_printf((TB), "sp_box_int(_t%d)", t); } \
               else if (lt==TY_FLOAT) { if (is_and) buf_puts((TB), "sp_box_nil()"); \
                                        else buf_printf((TB), "sp_box_float(_t%d)", t); } \
               else if (lt==TY_BOOL) buf_printf((TB), "sp_box_bool(_t%d)", t); \
               else if (lt==TY_SYMBOL) buf_printf((TB), "(_t%d != (sp_sym)-1 ? sp_box_sym(_t%d) : sp_box_nil())", t, t); \
               /* An Array subclass instance is boxed as its Array
                  (arysub_box_id), as emit_boxed / emit_boxed_text do: with
                  the class id the poly empty?/length path treated it as a
                  plain user object and raised NoMethodError (#7449). */ \
               /* (and one of a class with subclasses by the id it carries, \
                  as emit_boxed_text boxes it: `(w || 1).tag` on a Gold \
                  held as a Coin ran Coin's method) */ \
               else if (ty_is_object(lt)) { buf_printf((TB), "sp_box_nullable_obj%s((void *)_t%d, ", \
                                                       repr_dyn_cls(c, lt) ? "_dyn" : "", t); \
                                            arysub_box_id(c, lt, (TB)); buf_puts((TB), ")"); } \
               else if (ty_is_hash(lt) && hash_box_cls(lt)) buf_printf((TB), "sp_box_nullable_obj((void *)_t%d, %s)", t, hash_box_cls(lt)); \
               else if (ty_is_array(lt)) buf_printf((TB), "sp_box_nullable_obj((void *)_t%d, %s)", t, \
                        lt==TY_INT_ARRAY ? "SP_BUILTIN_INT_ARRAY" : lt==TY_FLOAT_ARRAY ? "SP_BUILTIN_FLT_ARRAY" : \
                        lt==TY_STR_ARRAY ? "SP_BUILTIN_STR_ARRAY" : "SP_BUILTIN_POLY_ARRAY"); \
               else if (lt == TY_MATCHDATA && is_and) buf_puts((TB), "sp_box_nil()"); /* MatchData has no poly box; in `m && x` the kept-left arm is reached only when m is NULL, i.e. nil (#2896) */ \
               /* every remaining nullable builtin handle -- a Mutex, Queue,
                  Fiber, Thread, ConditionVariable -- boxes like the object and
                  container arms above. Without this the arm assigned a raw
                  sp_mutex * where the sibling arm is an sp_RbVal, and the C
                  compiler rejected the ternary outright (#3484). */ \
               else if (ty_nullable_builtin_id(lt)) buf_printf((TB), "sp_box_nullable_obj((void *)_t%d, %s)", t, ty_nullable_builtin_id(lt)); \
               else if (lt == TY_CLASS) buf_printf((TB), "sp_box_class(_t%d)", t); \
               /* any other kind with a box of its own (a Time, a Range, a \
                  Rational): boxed by it, where the raw temp met the boxed \
                  arm in one C conditional (#10078) */ \
               else if (!lt_falsy_const && lt != TY_UNKNOWN && ty_traits_of(lt) && ty_traits_of(lt)->box_text) { \
                 char kept_[32]; snprintf(kept_, sizeof kept_, "_t%d", t); emit_boxed_text(c, lt, kept_, (TB)); } \
               else buf_printf((TB), "_t%d", t); } \
             /* the kept left in an Integer / Float result: its oint where
                the result is one, its value where it is plain */ \
             else if (oint_kind(lt) && ro && !lo) buf_printf((TB), "%s(_t%d)", oint_of(lt), t); \
             else if (oint_kind(lt) && !ro && lo) buf_printf((TB), "_t%d.v", t); \
             /* an untyped or falsy-constant left was declared at the result's
                plain type: wrapped where the result is an oint */ \
             else if (lt_falsy_const && oint_kind(res) && ro) buf_puts((TB), oint_nil(res)); /* a nil left's value is nil */ \
             else if (lt == TY_UNKNOWN && oint_kind(res) && ro) buf_printf((TB), "%s(_t%d)", oint_of(res), t); \
             /* a boxed left kept in a typed result (a Hash's; the boxed
                dispatch of an untyped left beside a String right) is
                unboxed to it, as its oint where the result is one */ \
             else if (lt == TY_POLY && res != TY_POLY && ro && oint_kind(res)) { \
               char kept[32]; snprintf(kept, sizeof kept, "_t%d", t); \
               emit_unbox_nilable_text(c, res, kept, (TB)); } \
             else if (lt == TY_POLY && res != TY_POLY) { \
               char kept[32]; snprintf(kept, sizeof kept, "_t%d", t); \
               emit_unbox_text(c, res, kept, (TB)); } \
             /* (a subclass's object kept in a result typed as the class \
                both sides share: cast up, as the right arm is) */ \
             else if (slot_takes_subclass(c, res, lt)) { \
               char kept[32]; snprintf(kept, sizeof kept, "_t%d", t); \
               emit_coerce_text(c, -1, lt, res, CO_HOLD, kept, "an and/or arm's value", (TB)); } \
             else buf_printf((TB), "_t%d", t); } \
    } while (0)
    EMIT_ARM(0, &larm);
    { Buf *sv_pre2 = g_pre; g_pre = &rpre; EMIT_ARM(1, &rarm); g_pre = sv_pre2; }
    #undef EMIT_ARM
    int read_h = lhandle && ty_is_string(res) && !native_handle_wanted(c, id);
    int rhoists = rpre.p && rpre.p[0];
    if (!rhoists) {
      buf_printf(b, "%s%s ? %s : %s%s; })",
                 read_h ? "sp_strbuf_read(" : "",
                 tcond.p ? tcond.p : "1",
                 is_and ? (rarm.p ? rarm.p : "0") : (larm.p ? larm.p : "0"),
                 is_and ? (larm.p ? larm.p : "0") : (rarm.p ? rarm.p : "0"),
                 read_h ? ")" : "");
    }
    else {
      /* Right arm hoists: run it inside a real branch so its prelude is scoped
         and short-circuited. `res` may be void/nil (a writer arm) -- hold poly. */
      TyKind rres = (ty_is_nil_or_void(res)) ? TY_POLY : res;
      int tr = ++g_tmp;
      /* a handle left makes the String result a handle (the right arm is
         wrapped to one above), so the temp holds the handle, not bytes */
      if (lhandle && rres == TY_STRING) buf_puts(b, "sp_String *");
      else emit_res_ctype(c, rres, ro, b);
      buf_printf(b, " _t%d = {0}; if (%s) {\n", tr, tcond.p ? tcond.p : "1");
      if (is_and) buf_printf(b, "%s_t%d = %s;\n}\nelse { _t%d = %s; } %s_t%d%s; })",
                             rpre.p ? rpre.p : "", tr, rarm.p ? rarm.p : "0", tr, larm.p ? larm.p : "0",
                             read_h ? "sp_strbuf_read(" : "", tr, read_h ? ")" : "");
      else        buf_printf(b, "_t%d = %s;\n}\nelse { %s_t%d = %s; } %s_t%d%s; })",
                             tr, larm.p ? larm.p : "0", rpre.p ? rpre.p : "", tr, rarm.p ? rarm.p : "0",
                             read_h ? "sp_strbuf_read(" : "", tr, read_h ? ")" : "");
    }
    free(tcond.p); free(larm.p); free(rarm.p); free(rpre.p);
    return 1;
  }

  if (ty_k == NK_RescueModifierNode) {
    /* `expr rescue fallback` as an rvalue: evaluate expr under setjmp;
       on exception, evaluate fallback instead. */
    int e  = nt_ref(nt, id, "expression");
    int r  = nt_ref(nt, id, "rescue_expression");
    if (an_rescue_mod_elides_setjmp(c, id))
      return emit_rescue_modifier_elided(c, id, e, b);
    TyKind rt = repr_as_ty(c, id);
    /* a value-less modifier (`(raise "x" rescue (return :a if c))`) still
       answers one, nil when the fallback falls through: held boxed */
    if (ty_is_nil_void_or_unknown(rt)) rt = TY_POLY;
    int res_o = cond_res_oint(c, id, rt);
    int t = ++g_tmp;
    buf_puts(b, "({ ");
    emit_res_ctype(c, rt, res_o, b);
    buf_printf(b, " _t%d = %s; sp_exc_check_depth(); sp_exc_rootmark[sp_exc_top] = sp_gc_nroots; sp_rescue_mark[sp_exc_top] = sp_rescue_sp; sp_exc_msg[sp_exc_top] = 0; sp_exc_obj[sp_exc_top] = 0; sp_exc_top++;\n", t, res_o ? oint_nil(rt) : slot_zero(c, rt));
    buf_puts(b, "if (setjmp(sp_exc_stack[sp_exc_top-1]) == 0) {\n");
    /* expression arm -- assign result to temp (skip diverging exprs like raise) */
    Repr er = repr_of(c, e);
    /* An empty container's type reads UNKNOWN for want of an element type (a
       `Hash.new(default)` too, an_empty_container_kind); it still produces a
       value, so it must be assigned rather than emitted for effect and
       discarded (#3495). A call folded to an unconditional raise diverges and
       is emitted for effect alone (#3021). */
    int e_nil = 0, hdem = 0;
    int e_diverges = rescue_mod_expr_diverges(c, id, e, rt, er, &e_nil, &hdem);
    buf_puts(b, "  ");
    /* the expression arm's own preludes (an inline-spliced body, a rooted
       temp) must land INSIDE the protected region -- with the enclosing
       statement's g_pre they would run before the setjmp, unprotected
       (#2723). Same swap the rescue arm below has always done. */
    /* the guard is an exception frame: a return, break or next out of the
       expression pops it, and an ensure region inside it sees a handler
       between itself and an enclosing ensure (`g_exc_frame_depth >
       outer->exc_base + 1`) */
    g_cg.fn.exc_frame_depth++;
    if (e >= 0 && !e_diverges) {
      Buf epre; memset(&epre, 0, sizeof epre);
      CgPre sv_pre0 = cg_pre_enter(&epre, 1);
      Buf ev; memset(&ev, 0, sizeof ev);
      emit_rescue_mod_expr_val(c, e, rt, er, res_o, hdem, e_nil, &ev);
      cg_pre_leave(sv_pre0);
      buf_drain_to(&epre, b);
      buf_printf(b, "_t%d = %s;", t, ev.p ? ev.p : "");
      free(ev.p);
    }
    else if (e >= 0) {
      /* diverging expression like raise: emit as stmt (no assignment) */
      Buf epre; memset(&epre, 0, sizeof epre);
      CgPre sv_pre0 = cg_pre_enter(&epre, 1);
      Buf ev; memset(&ev, 0, sizeof ev);
      emit_expr_for_effect(c, e, &ev);
      cg_pre_leave(sv_pre0);
      buf_drain_to(&epre, b);
      buf_printf(b, "%s;", ev.p ? ev.p : "");
      free(ev.p);
    }
    g_cg.fn.exc_frame_depth--;
    /* restore the handled-exception depth too: a body that exits by raising
       out of its own rescue leaves its push behind, and `$!` would keep
       reading it long after the handler is gone (#3726) */
    buf_puts(b, " sp_exc_top--;\n}\nelse {\n  sp_exc_top--;\n  sp_gc_nroots = sp_exc_rootmark[sp_exc_top];\n  "
                "sp_rescue_sp = sp_rescue_mark[sp_exc_top];\n  "
                "if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();\n  "
                /* a bare rescue catches StandardError and its descendants only:
                   this arm caught everything, so a subclass of Exception was
                   swallowed (#3725) */
                "if (!sp_exc_is_standard_error((const char *)sp_last_exc_cls)) {\n    "
                "  sp_pending_exc_obj = sp_exc_obj[sp_exc_top]; sp_bt_keep = 1;\n    "
                "  sp_raise_cls((const char *)sp_last_exc_cls, sp_exc_msg[sp_exc_top]);\n  "
                "}\n  ");
    /* materialize the handled exception and push it so `$!` (and #cause
       threading for a nested raise) see it inside the fallback, exactly like
       a full rescue arm; popped when the arm value settles. */
    int tce = ++g_tmp;
    buf_printf(b, "sp_Exception *_t%d = sp_exc_obj[sp_exc_top] ? (sp_Exception *)sp_exc_obj[sp_exc_top]"
                  " : sp_exc_new_for_catch(sp_exc_cls[sp_exc_top], sp_exc_msg[sp_exc_top]);\n  ", tce);
    /* an exception never loses a cause it already carries, as in
       emit_rescue (#3745); an explicit `cause:` was set by the raise */
    buf_printf(b, "if (!_t%d->cause) { sp_gc_wb((void *)_t%d); _t%d->cause = (sp_Exception *)sp_pending_cause; } sp_pending_cause = NULL;\n  ", tce, tce, tce);
    buf_printf(b, "sp_rescue_push((void *)_t%d);\n  ", tce);
    buf_printf(b, "sp_exc_take_backtrace(_t%d);\n  ", tce);
    /* rescue arm: its preludes (e.g. a hoisted `$!` read) must land INSIDE
       this else block, after the push -- swap g_pre to a local buffer. */
    if (r >= 0) {
      Buf rpre; memset(&rpre, 0, sizeof rpre);
      CgPre sv_pre = cg_pre_enter(&rpre, 1);
      Buf rv; memset(&rv, 0, sizeof rv);
      /* a return or retry out of the fallback pops the exception pushed
         above, as one out of a rescue clause does (#8273) */
      g_eh.rescue_save[g_cg.fn.rescue_save_depth++] = (RescueSave){ g_cg.fn.exc_frame_depth };
      /* a jump out of the fallback (`stat = File.stat(f) rescue next`)
         leaves before the temp is written, and the placeholder its
         expression form ends in is no value of the temp's type */
      int r_jumps = value_jump_away(c, r) >= 0;
      /* a return has no expression form: the fallback `x = e rescue return`
         runs it as a statement, as `v = lookup || return` does */
      int rs = nt_paren_single(nt, r);
      int r_ret = rs >= 0 && nt_kind(nt, rs) == NK_ReturnNode;
      if (r_ret) emit_stmt(c, rs, &rv, g_indent + 1);
      else if (r_jumps) emit_expr(c, r, &rv);
      else if (rt == TY_POLY && repr_of(c, r).kind != RK_BOXED) emit_boxed(c, r, &rv);
      else if (res_o) emit_oint_expr(c, r, rt, &rv);
      else if (hdem) emit_strbuf_handle_of(c, r, &rv);
      /* an empty `[]` or `{}` has no element type of its own and takes
         the other arm's, as a ternary arm does; emitted bare it is an
         IntArray in a StrArray slot (`s.split(".") rescue []`) */
      /* A sequence ending in nil runs its statements and writes the
         result slot's nil, as a ternary arm does. */
      else if ((node_is_empty_container(c, r) && (ty_is_array(rt) || ty_is_hash(rt))) ||
               (repr_of(c, r).as_ty == TY_NIL && rs >= 0 && nt_kind(nt, rs) != NK_NilNode))
        emit_ternary_arm_o(c, r, rt, res_o, &rv);
      else emit_expr_slot(c, r, rt, &rv);
      g_cg.fn.rescue_save_depth--;
      cg_pre_leave(sv_pre);
      buf_drain_to(&rpre, b);
      if (r_ret) buf_puts(b, rv.p ? rv.p : "");
      else if (r_jumps) buf_printf(b, "(void)(%s);", rv.p ? rv.p : "0");
      else buf_printf(b, "_t%d = %s;", t, rv.p ? rv.p : "");
      free(rv.p);
    }
    buf_puts(b, "\n  sp_rescue_sp--;");
    buf_printf(b, "\n}\n_t%d; })", t);
    return 1;
  }

  if (ty_k == NK_BeginNode) {
    /* begin/rescue as an rvalue: hoist the block into g_pre so the temp
       is assigned before the surrounding expression reads it. */
    TyKind rt = repr_as_ty(c, id);
    /* A nil or void begin also uses the boxed result slot. A tail that
       leaves without a value keeps the slot's initial nil. */
    if (ty_is_nil_or_void(rt)) rt = TY_POLY;
    int res_o = cond_res_oint(c, id, rt);
    int t = ++g_tmp;
    char rv[32]; snprintf(rv, sizeof rv, "_t%d", t);
    int sp = g_cg.fn.res.poly; g_cg.fn.res.poly = (rt == TY_POLY);
    TyKind srt = g_cg.fn.res.ty; g_cg.fn.res.ty = rt;
    int srh = g_cg.fn.res.handle; g_cg.fn.res.handle = 0;
    int sro = g_cg.fn.res.oint; g_cg.fn.res.oint = res_o;
    /* the value sits in the temp while the ensure body runs, which may
       allocate; the root goes in front of the region so the landing's
       watermark restore keeps it. An empty ensure clause runs nothing between
       the write and the read, so it gets no root. */
    int ec = nt_ref(c->nt, id, "ensure_clause");
    int hold = ec >= 0 && nt_ref(c->nt, ec, "statements") >= 0 && ty_gc_rootable(c, rt);
    if (g_pre) {
      /* Hoisted, the temp holds the value past the begin as well, until the
         surrounding expression reads it, and what an operand after this one
         hoists runs in between: in `(begin; a; rescue; b; end) + (begin; c;
         ensure; d; end)` the second begin runs with the first one's value in
         a temp nothing else knows. So here the temp is rooted with or
         without an ensure body, and so are the Strings a by-value kind
         carries. Not where the begin is its statement, all that a write
         stores or a return's one value (hoisted_value_is_stmt): the temp is
         read at once, and it keeps the root it had. */
      emit_indent(g_pre, g_indent); emit_res_ctype(c, rt, res_o, g_pre);
      buf_printf(g_pre, " _t%d = %s;", t, res_o ? oint_nil(rt) : slot_zero(c, rt));
      if (hoisted_value_is_stmt(c, id)) { if (hold) { buf_puts(g_pre, " "); emit_gc_root_tmp(c, rt, t, g_pre); } }
      else if (ty_gc_holds_refs(c, rt)) { buf_puts(g_pre, " "); emit_gc_root_tmp_refs(c, rt, t, g_pre); }
      buf_puts(g_pre, "\n");
      emit_begin(c, id, g_pre, g_indent, rv);
    }
    else {
      /* No prelude available (e.g. inside another expression's prelude):
         fall back to a GCC statement expression. */
      buf_puts(b, "({ ");
      emit_res_ctype(c, rt, res_o, b); buf_printf(b, " _t%d = %s;", t, res_o ? oint_nil(rt) : slot_zero(c, rt));
      if (hold) { buf_puts(b, " "); emit_gc_root_tmp(c, rt, t, b); }
      buf_puts(b, "\n");
      emit_begin(c, id, b, 0, rv);
      buf_printf(b, "_t%d; })", t);
      g_cg.fn.res.poly = sp; g_cg.fn.res.ty = srt; g_cg.fn.res.handle = srh; g_cg.fn.res.oint = sro;
      return 1;
    }
    g_cg.fn.res.poly = sp; g_cg.fn.res.ty = srt; g_cg.fn.res.handle = srh; g_cg.fn.res.oint = sro;
    buf_printf(b, "_t%d", t);
    return 1;
  }
  return 0;
}

/* A Range takes the endpoint values. Keep each endpoint's prelude with
   its value so the begin is held before the end can rebind it. */
static int emit_range_endpoint(Compiler *c, int end, Buf *b) {
  int t = ++g_tmp;
  if (end < 0) return -1;
  Buf pre = {0}, bind = {0};
  Buf *outer = cg_pre_capture(&pre);
  t = hold_operand(c, end, TY_POLY, 1, t, 1, " ", &bind);
  cg_pre_restore(outer);
  buf_drain_to(&pre, b);
  buf_drain_to(&bind, b);
  return t;
}

static void emit_range_boxed_ends(Compiler *c, const char *ctor, int left, int right, int excl, Buf *b) {
  buf_puts(b, "({ ");
  int first = emit_range_endpoint(c, left, b);
  int last = emit_range_endpoint(c, right, b);
  buf_printf(b, "%s(", ctor);
  if (first >= 0) buf_printf(b, "_t%d", first); else buf_puts(b, "sp_box_nil()");
  buf_puts(b, ", ");
  if (last >= 0) buf_printf(b, "_t%d", last); else buf_puts(b, "sp_box_nil()");
  buf_printf(b, ", %d); })", excl);
}

/* A walk can reject a Float begin and round a Rational end after both
   bounds have run. A stored Integer Range cannot hold either one. */
void emit_for_int_range(Compiler *c, int coll, Buf *b) {
  const NodeTable *nt = c->nt;
  int left = nt_kind(nt, coll) == NK_RangeNode ? nt_ref(nt, coll, "left") : -1;
  int right = nt_kind(nt, coll) == NK_RangeNode ? nt_ref(nt, coll, "right") : -1;
  if ((left >= 0 && repr_of(c, left).kind == RK_BOXED) ||
      (right >= 0 && (repr_of(c, right).kind == RK_BOXED || repr_opt_kind(c, right) == TY_FLOAT)))
    emit_range_boxed_ends(c, "sp_for_range", left, right, nt_range_excl(nt, coll), b);
  else emit_expr(c, coll, b);
}

/* A literal end reads the same whenever it runs: the other end's order
   against it does not show. */
static int range_end_literal(const NodeTable *nt, int n) {
  switch (nt_kind(nt, n)) {
    case NK_IntegerNode: case NK_FloatNode: case NK_NilNode: case NK_TrueNode:
    case NK_FalseNode: case NK_SymbolNode: case NK_StringNode:
      return 1;
    default:
      return 0;
  }
}

/* fn(lo, hi, excl), the Range's builder over its two ends' C. in_order (or
   either end's captured prelude): the ends go to temps first, the begin
   before the end, as Ruby runs them. */
static void emit_range_build(Buf *b, const char *fn, const char *lty, const char *rty,
                             Buf *lpre, Buf *lo, Buf *rpre, Buf *hi, int excl, int in_order) {
  if (in_order || lpre->p || rpre->p) {
    int tl = ++g_tmp, th = ++g_tmp;
    buf_puts(b, "({ ");
    buf_drain_to(lpre, b);
    buf_printf(b, "%s _t%d = %s; ", lty, tl, lo->p);
    buf_drain_to(rpre, b);
    buf_printf(b, "%s _t%d = %s; %s(_t%d, _t%d, %d); })",
               rty, th, hi->p, fn, tl, th, excl);
  }
  else buf_printf(b, "%s(%s, %s, %d)", fn, lo->p, hi->p, excl);
  free(lpre->p); free(lo->p); free(rpre->p); free(hi->p);
}

/* The Rational end of a Range that is only walked (range_rat_walk): the
   walk stops at the last Integer <= the end, its floor. A conversion to
   sp_int truncated it, so (-3..-5r/2) walked -3, -2. */
static int range_rat_walk_end(Compiler *c, int id, int right, Buf *hi, int oint) {
  if (repr_as_ty(c, right) != TY_RATIONAL || !range_rat_walk(c, id)) return 0;
  buf_puts(hi, oint ? "sp_oint_of(sp_rational_floor_i(" : "sp_rational_floor_i(");
  emit_expr(c, right, hi); buf_puts(hi, oint ? "))" : ")");
  return 1;
}

/* A Range literal in value position (a..b, a...b, endless and beginless) */
static int emit_range_literal(Compiler *c, int id, Buf *b, const NodeTable *nt) {
  int left = nt_ref(nt, id, "left");
  int right = nt_ref(nt, id, "right");
  int excl = nt_range_excl(nt, id);
  Repr r = repr_of(c, id);
  /* (t1..t2): a Range of Times; the begin is rooted while the end is made */
  if (r.as_ty == TY_TIME_RANGE) {
    int tl = ++g_tmp, tr = ++g_tmp;
    buf_puts(b, "({ ");
    if (left >= 0 && repr_as_ty(c, left) == TY_TIME)
      emit_captured_init(c, CE_EXPR, left, "sp_Time *", tl, b);
    else if (left >= 0) {
      Buf pre = {0}, ev = {0}, *sv = cg_pre_capture(&pre);
      emit_expr_for_effect(c, left, &ev);
      cg_pre_restore(sv);
      buf_drain_to(&pre, b);
      buf_printf(b, "(void)(%s); sp_Time *_t%d = NULL; ", (ev.p && ev.p[0]) ? ev.p : "0", tl);
      free(ev.p);
    }
    else buf_printf(b, "sp_Time *_t%d = NULL; ", tl);
    buf_printf(b, "SP_GC_ROOT(_t%d); ", tl);
    if (right >= 0 && repr_as_ty(c, right) == TY_TIME)
      emit_captured_init(c, CE_EXPR, right, "sp_Time *", tr, b);
    else if (right >= 0) {
      Buf pre = {0}, ev = {0}, *sv = cg_pre_capture(&pre);
      emit_expr_for_effect(c, right, &ev);
      cg_pre_restore(sv);
      buf_drain_to(&pre, b);
      buf_printf(b, "(void)(%s); sp_Time *_t%d = NULL; ", (ev.p && ev.p[0]) ? ev.p : "0", tr);
      free(ev.p);
    }
    else buf_printf(b, "sp_Time *_t%d = NULL; ", tr);
    buf_printf(b, "SP_GC_ROOT(_t%d); sp_trange_new(_t%d, _t%d, %d); })", tr, tl, tr, excl);
    return 1;
  }
  /* (d1..d2): a Range of objects, its ends boxed; the begin is rooted while the end is made */
  if (r.as_ty == TY_OBJ_RANGE) {
    int tl = ++g_tmp, tr = ++g_tmp;
    buf_puts(b, "({ ");
    if (left >= 0) emit_captured_init(c, CE_BOXED, left, "sp_RbVal", tl, b);
    else buf_printf(b, "sp_RbVal _t%d = sp_box_nil(); ", tl);
    buf_printf(b, "SP_GC_ROOT_RBVAL(_t%d); ", tl);
    if (right >= 0) emit_captured_init(c, CE_BOXED, right, "sp_RbVal", tr, b);
    else buf_printf(b, "sp_RbVal _t%d = sp_box_nil(); ", tr);
    buf_printf(b, "SP_GC_ROOT_RBVAL(_t%d); sp_orange_new_typed(_t%d, _t%d, %d); })", tr, tl, tr, excl);
    return 1;
  }
  /* ends decided at run time (`a[0]..a[1]` over a mixed Array) */
  if (r.kind == RK_BOXED || r.range == TY_STRING) {
    emit_range_boxed_ends(c, r.kind == RK_BOXED ? "sp_range_new_box" : "sp_srange_new_box", left, right, excl, b);
    return 1;
  }
  /* (1.0..3.0): the distinct float range, endpoints kept as sp_float.
     A missing bound uses -/+HUGE_VAL as the beginless/endless sentinel. */
  if (r.range == TY_FLOAT) {
    /* A bound written as absent and one written as Float::INFINITY are the
       same value; record which it was so #inspect can tell them apart. */
    /* A bound written as nil is the absent one, and a boxed bound is
       decided at run time: nil leaves that side open, an Integer renders
       as one (sp_poly_frange_bound and the run-time bits below). */
    Repr lr = left >= 0 ? repr_of(c, left) : (Repr){ .as_ty = TY_UNKNOWN };
    Repr rr = right >= 0 ? repr_of(c, right) : (Repr){ .as_ty = TY_UNKNOWN };
    int lnil = left < 0 || lr.as_ty == TY_NIL;
    int rnil = right < 0 || rr.as_ty == TY_NIL;
    int lpoly = !lnil && lr.kind == RK_BOXED;
    int rpoly = !rnil && rr.kind == RK_BOXED;
    int om = (lnil ? 1 : 0) | (rnil ? 2 : 0);
    /* Each endpoint renders as the user wrote it, so record which one was an
       Integer: a mixed literal (1.5..5) inspects as "1.5..5" (#3896). */
    if (!lnil && lr.as_ty == TY_INT) om |= 4;
    if (!rnil && rr.as_ty == TY_INT) om |= 8;
    Buf lpre = {0}, lb = {0}, rpre = {0}, rb = {0};
    if (left >= 0) {
      Buf *sv = cg_pre_capture(&lpre);
      if (lpoly) emit_expr(c, left, &lb);
      else if (lnil) emit_expr_for_effect(c, left, &lb);
      else emit_float_expr(c, left, &lb);
      cg_pre_restore(sv);
    }
    if (right >= 0) {
      Buf *sv = cg_pre_capture(&rpre);
      if (rpoly) emit_expr(c, right, &rb);
      else if (rnil) emit_expr_for_effect(c, right, &rb);
      else emit_float_expr(c, right, &rb);
      cg_pre_restore(sv);
    }
    int in_order = (left >= 0 && right >= 0 &&
                    ((subtree_has_side_effect(c, left) && !range_end_literal(nt, right)) ||
                     (subtree_has_side_effect(c, right) && !range_end_literal(nt, left)))) ||
                   (lnil && left >= 0 && subtree_has_side_effect(c, left)) ||
                   (rnil && right >= 0 && subtree_has_side_effect(c, right));
    int seq = lpoly || rpoly || in_order || lpre.p != NULL || rpre.p != NULL;
    int tl = seq && left >= 0 && !lnil ? ++g_tmp : 0;
    int tr = seq && right >= 0 && !rnil ? ++g_tmp : 0;
    if (seq) {
      buf_puts(b, "({ ");
      buf_drain_to(&lpre, b);
      if (lpoly) {
        buf_printf(b, "sp_RbVal _t%d = %s; ", tl, (lb.p && lb.p[0]) ? lb.p : "sp_box_nil()");
        buf_printf(b, "SP_GC_ROOT_RBVAL(_t%d); ", tl);
      }
      else if (left >= 0 && lnil) buf_printf(b, "(void)(%s); ", (lb.p && lb.p[0]) ? lb.p : "0");
      else if (left >= 0) buf_printf(b, "sp_float _t%d = %s; ", tl, (lb.p && lb.p[0]) ? lb.p : "SP_FLT(0.0)");
      buf_drain_to(&rpre, b);
      if (rpoly) {
        buf_printf(b, "sp_RbVal _t%d = %s; ", tr, (rb.p && rb.p[0]) ? rb.p : "sp_box_nil()");
        if (lpoly) buf_printf(b, "SP_GC_ROOT_RBVAL(_t%d); ", tr);
      }
      else if (right >= 0 && rnil) buf_printf(b, "(void)(%s); ", (rb.p && rb.p[0]) ? rb.p : "0");
      else if (right >= 0) buf_printf(b, "sp_float _t%d = %s; ", tr, (rb.p && rb.p[0]) ? rb.p : "SP_FLT(0.0)");
    }
    buf_printf(b, "sp_frange_new%s(", (om || lpoly || rpoly) ? "_o" : "");
    if (lpoly) buf_printf(b, "sp_poly_frange_bound(_t%d, -HUGE_VAL)", tl);
    else if (left >= 0 && lnil) {
      if (seq) buf_puts(b, "-HUGE_VAL");
      else buf_printf(b, "((void)(%s), -HUGE_VAL)", (lb.p && lb.p[0]) ? lb.p : "0");
    }
    else if (left >= 0) {
      if (seq) buf_printf(b, "_t%d", tl);
      else buf_puts(b, (lb.p && lb.p[0]) ? lb.p : "SP_FLT(0.0)");
    }
    else buf_puts(b, "(-HUGE_VAL)");
    buf_puts(b, ", ");
    if (rpoly) buf_printf(b, "sp_poly_frange_bound(_t%d, HUGE_VAL)", tr);
    else if (right >= 0 && rnil) {
      if (seq) buf_puts(b, "HUGE_VAL");
      else buf_printf(b, "((void)(%s), HUGE_VAL)", (rb.p && rb.p[0]) ? rb.p : "0");
    }
    else if (right >= 0) {
      if (seq) buf_printf(b, "_t%d", tr);
      else buf_puts(b, (rb.p && rb.p[0]) ? rb.p : "SP_FLT(0.0)");
    }
    else buf_puts(b, "HUGE_VAL");
    buf_printf(b, ", %d", excl);
    if (om || lpoly || rpoly) {
      buf_printf(b, ", %d", om);
      if (lpoly) buf_printf(b, " | sp_poly_frange_bits(_t%d, 1, 4)", tl);
      if (rpoly) buf_printf(b, " | sp_poly_frange_bits(_t%d, 2, 8)", tr);
    }
    buf_puts(b, ")");
    if (seq) buf_puts(b, "; })");
    free(lpre.p); free(lb.p); free(rpre.p); free(rb.p);
    return 1;
  }
  /* sp_Range holds sp_int bounds, so a Range OBJECT over user objects has
     nowhere to live; emit_int_expr below would hand a pointer to an sp_int
     parameter and the C compiler would reject it. Comparable#clamp with such
     a range still works INLINE (`x.clamp(lo..hi)`, and the one-sided forms):
     there the bounds are folded straight into the comparison and no Range is
     ever built. Only materializing one is out. #2558 */
  {
    Repr lr = repr_of(c, left);
    TyKind lt = lr.as_ty;
    Repr rr2 = repr_of(c, right);
    TyKind rt2 = rr2.as_ty;
    /* sp_Range's bounds are sp_int, so a Bignum bound has nowhere to live;
       emit_int_expr below would hand a pointer to an sp_int parameter and
       the C compiler would reject it with a warning-shaped diagnostic far
       from the cause. Name the limitation instead. (#3058) */
    if (lr.big || rr2.big) {
      unsupported_feature(c, id,
        "a Range with a Bignum bound cannot be built: a Range is an unboxed "
        "value with sp_int bounds, so it has nowhere to hold one. Comparing "
        "against the bounds directly (`x >= lo && x < hi`) needs no Range and "
        "does work (see docs/limitations.md)");
      return 1;
    }
    /* a Time beside an end of another class: CRuby's "bad value for range";
       the Integer builder below would take the Time as an sp_int */
    if (lt == TY_TIME || rt2 == TY_TIME) {
      unsupported_feature(c, id, "a Range of a Time and an end of another class: CRuby raises ArgumentError (bad value for range)");
      return 1;
    }
    if (ty_is_object(lt) || ty_is_object(rt2)) {
      const char *ocn = NULL;
      int oci = ty_is_object(lt) ? ty_object_class(lt) : ty_object_class(rt2);
      if (oci >= 0 && oci < c->nclasses) ocn = class_ruby_name(c, oci);
      static char rbuf[400];
      snprintf(rbuf, sizeof rbuf,
               "a Range of %s objects cannot be built: a Range is an unboxed value "
               "with sp_int bounds, so it has nowhere to hold them. Passing the "
               "bounds directly (`x.clamp(lo..hi)`, `x.clamp(lo, hi)`, or a one-sided "
               "`lo..` / `..hi`) needs no Range and does work (see docs/limitations.md)",
               ocn ? ocn : "user");
      unsupported_feature(c, id, rbuf);
    }
  }
  /* A missing or nil side is open. An infinite begin cannot be
     represented as an Integer and uses the open walk bound (#3670). */
  int left_unbounded = left < 0 ||
      (nt_kind(nt, left) == NK_NilNode) ||
      lazy_endpoint_is_infinite(c, left);
  /* `-Float::INFINITY` is the negation call around the constant */
  if (!left_unbounded && left >= 0 && nt_kind(nt, left) == NK_CallNode &&
      nt_name_is(nt, left, SYM_UMINUS) &&
      lazy_endpoint_is_infinite(c, nt_ref(nt, left, "receiver")))
    left_unbounded = 1;
  /* An explicit Float::INFINITY still has a value. The Float-end
     constructor keeps it while making the Integer walk unbounded. */
  int right_unbounded = right < 0 || nt_kind(nt, right) == NK_NilNode;
  /* A Float end over an Integer begin, (1..2.5), or a boxed end that may be
     one: the Range walks from the Integer as CRuby does and keeps the end
     as written for the readers that answer it (sp_range_new_fend / _pend);
     the end was truncated, so (1...2.5) walked only 1 and #end read 2. */
  Repr rt_endr = repr_of(c, !right_unbounded && right >= 0 ? right : -1);
  TyKind rt_end = (!right_unbounded && right >= 0) ? rt_endr.as_ty : TY_UNKNOWN;
  int fend = rt_end == TY_FLOAT, pend = rt_endr.kind == RK_BOXED;
  /* an open side, written or arriving at run time (a boxed bound, an Integer
     that may be nil), is the Range's nobeg / noend flag: sp_range_new_o takes
     each bound as an sp_oint. A bound known present is the plain one. */
  /* an end held as nil that is no written nil (an ivar nothing sets, a
     method answering nil) is the open bound too; it still runs, in its
     turn, for what it does. Converted as a number it raised TypeError. */
  Repr lr = left >= 0 ? repr_of(c, left) : (Repr){ .as_ty = TY_UNKNOWN };
  int left_nil = !left_unbounded && left >= 0 && lr.as_ty == TY_NIL;
  int right_nil = !right_unbounded && right >= 0 && rt_end == TY_NIL;
  int lo_o = left_unbounded || left_nil || (left >= 0 && (lr.kind == RK_BOXED || (lr.as_ty == TY_INT && repr_has_opt(c, left))));
  int hi_o = right_unbounded || right_nil || (right >= 0 && !fend && !pend && rt_end == TY_INT && repr_has_opt(c, right));
  /* Ruby runs the begin before the end; C does not order a call's
     arguments (gcc ran `at(3)` before `at(1)` in `x&.slice(at(1)..at(3))`
     on a boxed x). Where an end can do something, the two go to temps in
     their order first. */
  int in_order = (!left_unbounded && !right_unbounded &&
                  ((subtree_has_side_effect(c, left) && !range_end_literal(nt, right)) ||
                   (subtree_has_side_effect(c, right) && !range_end_literal(nt, left)))) ||
                 (left_nil && subtree_has_side_effect(c, left)) ||
                 (right_nil && subtree_has_side_effect(c, right));
  Buf lpre = {0}, lo = {0}, rpre = {0}, hi = {0};
  const char *fn;
  if (!fend && !pend && (lo_o || hi_o)) {
    fn = "sp_range_new_o";
    { Buf *sv = cg_pre_capture(&lpre);
      if (left_unbounded) buf_puts(&lo, "sp_oint_nil()");
      else if (left_nil) { buf_puts(&lo, "({ (void)("); emit_expr(c, left, &lo); buf_puts(&lo, "); sp_oint_nil(); })"); }
      else if (lr.kind == RK_BOXED) { buf_puts(&lo, "sp_range_lo_bound("); emit_expr(c, left, &lo); buf_puts(&lo, ")"); }
      else emit_oint_expr(c, left, TY_INT, &lo);
      cg_pre_restore(sv); }
    { Buf *sv = cg_pre_capture(&rpre);
      if (right_unbounded) buf_puts(&hi, "sp_oint_nil()");
      else if (right_nil) { buf_puts(&hi, "({ (void)("); emit_expr(c, right, &hi); buf_puts(&hi, "); sp_oint_nil(); })"); }
      else if (range_rat_walk_end(c, id, right, &hi, 1)) ;
      else emit_oint_expr(c, right, TY_INT, &hi);
      cg_pre_restore(sv); }
    emit_range_build(b, fn, "sp_oint", "sp_oint", &lpre, &lo, &rpre, &hi, excl, in_order);
    return 1;
  }
  int fend_o = fend && (left_unbounded || left_nil || lr.kind == RK_BOXED || (left >= 0 && lr.as_ty == TY_INT && repr_has_opt(c, left)));
  fn = fend ? (fend_o ? "sp_range_new_fend_o" : "sp_range_new_fend")
            : pend ? (range_rat_walk(c, id) ? "sp_range_new_pend_walk" : "sp_range_new_pend")
            : "sp_range_new";
  /* a nil that arrives at run time -- boxed, or an Integer slot's nil --
     is the absent bound too; read as a number, `lo..x` with x nil was the
     empty `lo..0` */
  { Buf *sv = cg_pre_capture(&lpre);
    /* a boxed begin holding a Float cannot be an Integer range's: it says so
       (sp_range_lo_bound), where the conversion truncated it */
    if (!left_unbounded && lr.kind == RK_BOXED) {
      buf_puts(&lo, "sp_range_lo_bound("); emit_expr(c, left, &lo); buf_puts(&lo, ")");
    }
    /* (a Float or boxed end: the begin as an sp_oint, nil for an open one) */
    else if (left_unbounded) buf_puts(&lo, (pend || fend_o) ? "sp_oint_nil()" : "SP_RANGE_NO_BEGIN");
    else if (fend_o && left_nil) {
      buf_puts(&lo, "({ (void)("); emit_expr(c, left, &lo); buf_puts(&lo, "); sp_oint_nil(); })");
    }
    else if (pend || fend_o) emit_oint_expr(c, left, TY_INT, &lo);
    else emit_int_expr(c, left, &lo);
    cg_pre_restore(sv); }
  { Buf *sv = cg_pre_capture(&rpre);
    if (fend) emit_float_expr(c, right, &hi);
    else if (pend) emit_expr(c, right, &hi);
    else if (range_rat_walk_end(c, id, right, &hi, 0)) ;
    else emit_int_expr(c, right, &hi);
    cg_pre_restore(sv); }
  emit_range_build(b, fn, (pend || fend_o) ? "sp_oint" : "sp_int",
                   fend ? "sp_float" : pend ? "sp_RbVal" : "sp_int",
                   &lpre, &lo, &rpre, &hi, excl, in_order);
  return 1;
  return 0;
}
/* ...the arm (emit_expr_node's arms, in their order): the Range `s.upto(t)`
   walks (desugar_string_upto) tests an s that can be nil, or is boxed, once
   both ends have run (sp_srange_upto_recv) */
static int emit_range_expr(Compiler *c, int id, Buf *b, const NodeTable *nt, NodeKind ty_k) {
  if (ty_k != NK_RangeNode) return 0;
  int left = nt_ref(nt, id, "left");
  Repr r = repr_of(c, id);
  if (!nt_int(nt, id, "made_upto", 0) || left < 0 || r.kind == RK_BOXED || r.range != TY_STRING ||
      (repr_of(c, left).kind != RK_BOXED && recv_never_nil(c, left)))
    return emit_range_literal(c, id, b, nt);
  buf_puts(b, "sp_srange_upto_recv(");
  emit_range_literal(c, id, b, nt);
  buf_puts(b, ")");
  return 1;
}

/* Whether emitting `tail` under the active native-handle request yields an
   sp_String * handle (walking through nested parenthesized tails the same
   way logic_value_handle_node does). */
static int paren_tail_wants_handle(Compiler *c, int tail) {
  int u = tail;
  while (u >= 0) {
    NodeKind uk = nt_kind(c->nt, u);
    if (uk == NK_ParenthesesNode) { u = nt_ref(c->nt, u, "body"); continue; }
    if (uk == NK_StatementsNode) {
      int bn = 0; const int *bb = nt_arr(c->nt, u, "body", &bn);
      if (bn <= 0) return 0;
      u = bb[bn - 1];
      continue;
    }
    break;
  }
  return u >= 0 && native_handle_wanted(c, u);
}

/* The tail of a multi-statement `(a; b)`, and the type its C value has. An
   empty `[]` / `{}` tail of a sequence the analysis typed poly is built
   boxed: its own type reads UNKNOWN, and the raw IntArray / StrPolyHash it
   emits for that was dropped by the consumer's box. */
static TyKind emit_paren_tail(Compiler *c, int paren, int tail, Buf *b) {
  TyKind tt = repr_as_ty(c, tail);
  if (tt == TY_UNKNOWN && repr_of(c, paren).kind == RK_BOXED && an_empty_container_kind(c, tail)) {
    emit_boxed(c, tail, b);
    return TY_POLY;
  }
  if (oint_kind(tt) && repr_opt_producer(c, paren)) emit_oint_expr(c, tail, tt, b);
  else emit_expr(c, tail, b);
  return tt;
}
static int g_ie_rself_raw;
static void emit_self_expr(Compiler *c, int id, Buf *b) {
  if (!g_ie_rself_raw && nt_int(c->nt, id, "ie_rself", 0)) {
    /* A lifted Proc has a boxed invocation slot. An inlined class
       forward already has the class receiver in its native form. */
    TyKind want = repr_as_ty(c, id);
    if (g_cg.self.ie_rself_on) { emit_unbox_text(c, want, "_sp_rself", b); return; }
    if (want == TY_POLY) {
      Buf tb = {0};
      g_ie_rself_raw = 1; emit_self_expr(c, id, &tb); g_ie_rself_raw = 0;
      emit_boxed_text(c, an_self_node_type(c, id), tb.p ? tb.p : "", b);
      free(tb.p);
      return;
    }
  }
  /* in a `class << X` body: X's singleton class */
  { int sc = sclass_self_target(c, id);
    if (sc >= 0) { buf_printf(b, "((sp_Class){sp_sclass_id(%d)})", sc); return; } }
  /* a statement of a class or module body: the class object itself */
  { int cb = self_class_body(c, id);
    /* (a `class Class` reopening's body is Class's, whose methods the module Class__reopen holds: its self is
       Class itself) */
    if (cb >= 0 && cb == comp_core_class(c, CORE_CLASS_REOPEN)) { buf_printf(b, "((sp_Class){%d})", builtin_class_id("Class")); return; }
    if (cb >= 0) { buf_printf(b, "((sp_Class){%d})", cb); return; } }
  /* top-level self is main, which no C scope holds (#4926) */
  if (self_is_main_raw(c, id)) { buf_puts(b, "sp_main_self()"); return; }
  /* self inside a method added to Array (desugar_builtin_reopen_self_calls
     marks it): the method holds self boxed, read here as the poly array */
  if (nt_int(c->nt, id, "ary_self", 0) && g_cg.self.self && sp_streq(g_cg.self.self, "self") &&
      repr_as_ty(c, id) == TY_POLY_ARRAY) {
    buf_puts(b, "sp_poly_to_poly_array(self)");
    return;
  }
  if (repr_self_shared(c, id)) {
    emit_strbuf_slot_read(0, g_cg.self.self, b);
    return;
  }
  /* An inherited method inlined at a call site (a yielding one, say) binds
     self to the receiver temp, typed as the receiver's class, while the
     body's own typing reads self as the defining class: the standalone
     function takes `sp_Parent *self`. A value use of self (a temp, a local,
     an argument) is a Parent slot, so spell the upcast C needs (#6769). */
  if (g_cg.self.emitting_class_id >= 0 && g_cg.self.self_deref && sp_streq(g_cg.self.self_deref, "->")) {
    /* a method of Object (or another class whose self is boxed) emitted for
       a class below it, the node typed boxed: self there is the class's
       pointer, boxed where the node is a boxed value */
    const Scope *hs = comp_scope_of(c, id);
    const ClassInfo *ec = &c->classes[g_cg.self.emitting_class_id];
    Repr sr = repr_of(c, id);
    if (hs && hs->class_id >= 0 && hs->class_id != g_cg.self.emitting_class_id && !hs->is_cmethod &&
        repr_self_boxed(c, (int)(hs - c->scopes)) && !comp_class_is_module(c, ec) &&
        !is_builtin_reopen(ec->name) && !is_object_root(ec->name) &&
        sr.kind == RK_BOXED && sr.as_ty == TY_POLY) {
      emit_boxed_text(c, ty_object(g_cg.self.emitting_class_id), g_cg.self.self, b);
      return;
    }
    emit_obj_upcast_prefix(c, repr_as_ty(c, id), ty_object(g_cg.self.emitting_class_id), b);
  }
  buf_puts(b, g_cg.self.self); return;   /* self is the object reference (pointer) */
}

/* A multiple assignment's targets' receivers and indexes that run code, or
   that read what the right side changes, go first, as Ruby evaluates them
   before the values: all the targets', in Ruby's order (the splat's, the
   rights' and those nested in a `(a, b)` too). Each is held in a rooted temp
   that its node reads through the override table. */
static void masgn_hold_target_parts(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int nf = masgn_flat_targets(nt, id, NULL, 0);
  int *flat = nf > 0 ? alloca(sizeof(int) * (size_t)nf) : NULL;
  masgn_flat_targets(nt, id, flat, 0);
  for (int i = 0; i < nf; i++) {
    NodeKind tk = nt_kind(nt, flat[i]);
    if (tk != NK_IndexTargetNode && tk != NK_CallTargetNode) continue;
    int args = tk == NK_IndexTargetNode ? nt_ref(nt, flat[i], "arguments") : -1, an = 0;
    const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    int parts[2] = { nt_ref(nt, flat[i], "receiver"), an == 1 ? av[0] : -1 };
    for (int p = 0; p < 2; p++) {
      int v = parts[p];
      if (v < 0 || g_argov.n >= MAX_ARG_OVERRIDE ||
          !(subtree_has_side_effect(c, v) || masgn_value_changes(c, id, v))) continue;
      Repr rp = repr_of(c, v);
      TyKind vt = rp.as_ty;
      if (ty_is_nil_void_or_unknown(vt) ||
          rp.kind == RK_STRUCT || rp.kind == RK_VOBJ) continue;
      Buf vb; memset(&vb, 0, sizeof vb);
      emit_expr(c, v, &vb);
      int t = ++g_tmp;
      emit_indent(g_pre, g_indent);
      emit_ctype(c, vt, g_pre);
      buf_printf(g_pre, " _t%d = %s; ", t, vb.p ? vb.p : "");
      emit_gc_root_tmp(c, vt, t, g_pre);
      buf_puts(g_pre, "\n");
      free(vb.p);
      view_bind_temp(v, t);
    }
  }
}
/* A forwarded block call has the node's representation, including its nil
   bit. The proc ABI returns a box; the optional conversion preserves nil
   until the consuming operation unwraps the value. */
static void emit_forwarded_block_value(Compiler *c, int id, Buf *b) {
  TyKind ty = repr_as_ty(c, id);
  int optional = oint_kind(ty) && repr_opt_producer(c, id);
  if (optional) buf_printf(b, "%s(", oint_unbox(ty));
  emit_yield_proc_call_h(c, id,
                         optional ? TY_POLY : ty != TY_UNKNOWN ? ty : g_cg.yield.slot_ty,
                         optional ? 0 : ty != TY_UNKNOWN ? 0 : g_cg.yield.slot_handle,
                         b, 0, 1);
  if (optional) buf_puts(b, ")");
}

/* `a[i] ||= v` / `a[i] &&= v` on a String Array: the slot is read as the handle the Array
   holds, a write takes the value's handle (the row's hold) and stores that one, and the
   expression answers its bytes: the String the Array holds, so a consumer that takes the
   bytes face reaches the stored String, as the Hash's form below does */
static void emit_index_or_str_array(Compiler *c, int id, int ir, int idx, int iv, TyKind irt, int is_or, int ta, int tb, int tc, Buf *b) {
  buf_puts(b, "({ ");
  emit_captured_init(c, CE_EXPR, ir, "sp_StrArray *", ta, b);
  { int ops[2] = { idx, iv }; emit_index_recv_root(c, irt, id, ir, ops, 2, ta, 1, b); }
  emit_captured_init(c, CE_INT, idx, "sp_int", tb, b);
  buf_printf(b, "sp_String *_t%d = sp_StrArray_get_e(_t%d, _t%d);", tc, ta, tb);
  buf_printf(b, " if (%s_t%d) { ", is_or ? "!" : "", tc);
  Buf pre = {0}, rvb = {0}, *svp = cg_pre_capture(&pre);
  emit_typed_elem_value(c, iv, irt, &rvb);
  cg_pre_restore(svp);
  buf_drain_to(&pre, b);
  buf_printf(b, "_t%d = %s", tc, rvb.p ? rvb.p : "(sp_String *)NULL");
  free(rvb.p);
  buf_puts(b, "; "); emit_array_entry(b, "Str", "set"); buf_printf(b, "(_t%d, _t%d, _t%d); } sp_strbuf_read(_t%d); })", ta, tb, tc, tc);
}

/* MultiWriteNode as expression: execute the destructuring (side effect),
   then return the RHS value (Ruby semantics: value of `a, b = arr` is arr). */
static void emit_masgn_value(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  int value = nt_ref(nt, id, "value");
  /* The right-hand side runs once: a tuple's elements one by one, or any
     other right-hand side whole, are held in temps that the statement and
     the result both read through the override table. Literals are read
     again in place. */
  int en = 0;
  const int *els = nt_kind(nt, value) == NK_ArrayNode && !nt_array_has_splat(nt, value)
      ? nt_arr(nt, value, "elements", &en) : NULL;
  int one = els ? -1 : value;
  int nback = 0;
  int *back = en > 0 ? alloca(sizeof(int) * (size_t)en) : NULL;
  for (int i = 0; i < en; i++) back[i] = 0;
  ViewMark mark = view_mark();
  masgn_hold_target_parts(c, id);
  for (int i = els ? 0 : -1; i < en; i++) {
    int v = i < 0 ? one : els[i];
    if (v < 0 || g_argov.n >= MAX_ARG_OVERRIDE) continue;
    NodeKind vk = nt_kind(nt, v);
    int vn = 0;
    if (vk == NK_NilNode || vk == NK_IntegerNode || vk == NK_FloatNode || vk == NK_SymbolNode ||
        vk == NK_TrueNode || vk == NK_FalseNode || vk == NK_StringNode ||
        ((vk == NK_ArrayNode || vk == NK_HashNode) && (nt_arr(nt, v, "elements", &vn), vn == 0)))
      continue;
    TyKind vt = vk == NK_SplatNode ? TY_POLY_ARRAY : repr_as_ty(c, v);
    if (vt == TY_UNKNOWN) continue;
    /* Both the assignment and its result use the held String object. */
    if (i >= 0 && (ty_is_string(vt))) {
      Buf hw; memset(&hw, 0, sizeof hw);
      emit_str_form_handle(c, v, &hw);
      int th = ++g_tmp;
      emit_indent(g_pre, g_indent);
      emit_root_ptr(g_pre, "sp_String", th, hw.p, "\n");
      free(hw.p);
      ran_first_bind_read(v, th);
      continue;
    }
    /* a new Array its target holds as the general Array is held as one,
       which the target and the value both take (masgn_el_lift_from) */
    TyKind lift = i >= 0 ? masgn_el_lift_from(c, id, i) : TY_UNKNOWN;
    Buf vb; memset(&vb, 0, sizeof vb);
    /* an Integer or Float that can be nil is held with its nil (its
       oint), which its reads take as they take the value itself: read
       plain, a nil raised TypeError where the statement form stores it */
    if (lift == TY_UNKNOWN && oint_kind(vt) && repr_has_opt(c, v)) {
      emit_oint_expr(c, v, vt, &vb);
      int t = ++g_tmp;
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "%s _t%d = %s;\n", oint_ctype(vt), t, vb.p ? vb.p : "");
      view_bind_temp_o(v, t);
      free(vb.p);
      continue;
    }
    if (lift != TY_UNKNOWN) emit_array_lifted(c, v, lift, &vb);
    else emit_expr_face(c, v, vt, &vb);   /* (one representation: in the temp's face) */
    if (lift != TY_UNKNOWN) vt = TY_POLY_ARRAY;
    emit_indent(g_pre, g_indent);
    if (ty_is_nil_or_void(vt)) {
      buf_printf(g_pre, "(void)(%s);\n", vb.p ? vb.p : "0");
      view_bind(v, "sp_box_nil()");
    }
    else {
      int t = ++g_tmp;
      emit_ctype(c, vt, g_pre);
      buf_printf(g_pre, " _t%d = %s; ", t, vb.p ? vb.p : "");
      emit_gc_root_tmp(c, vt, t, g_pre);
      buf_puts(g_pre, "\n");
      if (lift != TY_UNKNOWN) view_bind_typed_temp(c, v, t, TY_POLY_ARRAY);
      else view_bind_temp(v, t);
      /* (an element some arms of its store's dispatch lift: held boxed
         too, set by the arm to what it stored, and answered from there,
         masgn_el_back_kind) */
      if (i >= 0 && lift == TY_UNKNOWN && masgn_el_back_kind(c, id, i) == vt) {
        char tn[24]; snprintf(tn, sizeof tn, "_t%d", t);
        back[i] = ++g_tmp; nback++;
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "sp_RbVal _t%d = ", back[i]);
        emit_boxed_text(c, vt, tn, g_pre);
        buf_puts(g_pre, "; ");
        emit_gc_root_tmp(c, TY_POLY, back[i], g_pre);
        buf_puts(g_pre, "\n");
      }
    }
    free(vb.p);
  }
  MasgnBack mb = { id, en, back };
  int bv = nback ? view_push_masgn_back(&mb) : -1;
  emit_stmt(c, id, g_pre, g_indent);
  if (bv >= 0) view_pop(c, bv);
  for (int i = 0; i < en && nback; i++)
    if (back[i] && g_argov.n < MAX_ARG_OVERRIDE)
      view_bind_typed_temp(c, els[i], back[i], TY_POLY);
  emit_expr(c, value, b);
  view_unwind(mark);
}

/* A class-level variable write, where the program freezes a class: the
   frozen check ahead of the write, which is emitted as it was. 1 when it
   emitted the guarded write. */
static int emit_expr_class_freeze_guarded(Compiler *c, int id, Buf *b) {
  static int fz_skip = -1;
  if (fz_skip == id) return 0;
  Buf g; memset(&g, 0, sizeof g);
  if (emit_class_freeze_guard(c, id, &g)) {
    int sv = fz_skip; fz_skip = id;
    buf_printf(b, "({ %s", g.p);
    emit_expr_node(c, id, b);
    buf_puts(b, "; })");
    fz_skip = sv;
    free(g.p);
    return 1;
  }
  free(g.p);
  return 0;
}

static void emit_imaginary_lit(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  int num = nt_ref(nt, id, "numeric");
  NodeKind numk = nt_kind(nt, num);
  /* a Rational part (3ri) computes as a Float, as Rational#i's does; a
     Bignum part is the double nearest it */
  int rat = numk == NK_RationalNode;
  Repr nr = num >= 0 ? repr_of(c, num) : (Repr){0};
  buf_puts(b, "sp_complex_new(SP_FLT(0.0), ");
  buf_puts(b, num >= 0 && nr.kind == RK_BOXED ? "sp_poly_to_f(" :
              nr.as_ty == TY_RATIONAL ? "sp_rational_to_f(" :
              nr.as_ty == TY_BIGINT ? "sp_bigint_to_double(" : "(sp_float)(");
  if (num >= 0) emit_expr(c, num, b);
  else buf_puts(b, "0");
  /* 3.5i marks the imaginary component Float-classed; 4i stays Integer */
  buf_printf(b, "), %d)", numk == NK_FloatNode || rat ? 2 : 0);
}

static void emit_expr_node(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  NodeKind ty_k = nt_kind(nt, id);
  if (ty_k == NK_NONE) unsupported(c, id, "expression (no type)");

  if (emit_expr_class_freeze_guarded(c, id, b)) return;

  /* Hoisted call argument: substitute the rooted temp (see emit_args_filled). */
  for (int i = g_argov.n - 1; i >= 0; i--)
    if (g_argov.node[i] == id) {
      buf_puts(b, g_argov.text[i]);
      return;
    }

  if (ty_k == NK_IntegerNode) {
    const char *bigval = nt_str(nt, id, "bigval");
    if (bigval) {
      /* An Integer is immutable, so one slot per distinct literal serves
         every use: the string was re-parsed and a Bignum re-allocated at
         each one, every time the line ran (#4637). */
      buf_printf(b, "sp_bigl_get(%d)", bigl_intern(bigval));
      return;
    }
    emit_int_lit(b, nt_int(nt, id, "value", 0)); return;
  }
  if (ty_k == NK_FloatNode) {
    /* SP_FLT(x): the runtime decides the type of a Float literal, as it does sp_float's
       (INFINITY and NAN, which the parser gives for those, are left as they are) */
    const char *v = nt_content(nt, id);
    if (!v) v = "SP_FLT(0.0)";
    if (isdigit((unsigned char)v[0]) || (v[0] == '-' && isdigit((unsigned char)v[1]))) buf_printf(b, "SP_FLT(%s)", v);
    else buf_puts(b, v);
    return;
  }
  if (ty_k == NK_ImaginaryNode) { emit_imaginary_lit(c, id, b); return; }
  if (ty_k == NK_RationalNode) {
    const char *rn = nt_str(nt, id, "rat_num");
    const char *rd = nt_str(nt, id, "rat_den");
    int big = (int)nt_int(nt, id, "rat_big", 0);
    if (big) {
      /* A part past sp_int: the big Rational, as Rational(10**30, 3) builds
         it, each big part from its shared literal slot */
      buf_puts(b, "sp_box_brat(");
      for (int k = 0; k < 2; k++) {
        const char *part = k ? rd : rn;
        if (k) buf_puts(b, ", ");
        if (big & (1 << k)) buf_printf(b, "sp_bigl_get(%d)", bigl_intern(part));
        else buf_printf(b, "sp_bigint_new_int(%sLL)", part);
      }
      buf_puts(b, ")");
      return;
    }
    buf_printf(b, "((sp_Rational){%sLL, %sLL})", rn ? rn : "0", rd ? rd : "1");
    return;
  }
  if (ty_k == NK_StringNode) {
    const char *sc = nt_str(nt, id, "content");
    emit_str_literal_src(b, sc ? sc : "", sc ? nt_str_len(nt, id, "content") : 0,
                         (int)nt_int(nt, id, "fzl", 0));
    return;
  }
  if (ty_k == NK_SourceFileNode) {
    /* __FILE__ is a literal of its file: frozen under that file's pragma. */
    char mapped[SP_OUT_PATH_MAX];
    const char *sc = codegen_out_path(nt_str(nt, id, "content"), mapped, sizeof mapped);
    emit_str_literal_n(b, sc ? sc : "", sc ? strlen(sc) : 0,
                       (int)nt_int(nt, id, "fzl", 0));
    return;
  }
  if (ty_k == NK_SourceLineNode) {
    buf_printf(b, "%lld", (long long)nt_int(nt, id, "start_line", 0));
    return;
  }
  if (ty_k == NK_SourceEncodingNode) {
    buf_puts(b, "sp_box_encoding(sp_encoding_utf8())"); return;
  }
  if (ty_k == NK_RegularExpressionNode) {
    int ri = re_lit_index(c, id);
    if (ri >= 0) buf_printf(b, "%s", re_pat_name(ri));
    else buf_puts(b, "NULL");
    return;
  }
  if (ty_k == NK_InterpolatedStringNode) { emit_interp(c, id, b); return; }
  if (ty_k == NK_XStringNode) {
    /* backtick content is a command argument, never a user-visible string */
    const char *sc = nt_str(nt, id, "content");
    buf_puts(b, "sp_backtick(");
    emit_str_literal_n(b, sc ? sc : "", sc ? nt_str_len(nt, id, "content") : 0, 0);
    buf_puts(b, ")");
    return;
  }
  if (ty_k == NK_InterpolatedXStringNode) {
    buf_puts(b, "sp_backtick(");
    emit_interp(c, id, b);
    buf_puts(b, ")");
    return;
  }
  if (ty_k == NK_InterpolatedSymbolNode) {
    buf_puts(b, "sp_sym_intern("); emit_interp(c, id, b); buf_puts(b, ")");
    return;
  }
  if (ty_k == NK_TrueNode)  { buf_puts(b, "1"); return; }
  if (ty_k == NK_LoadNode)  { emit_load_call(c, id, b); return; }
  if (ty_k == NK_FalseNode) { buf_puts(b, "0"); return; }
  if (ty_k == NK_NilNode)   { buf_puts(b, "0"); return; }  /* default in numeric/bool context */
  if (ty_k == NK_SymbolNode) {
    /* the node's own byte length: a symbol literal may hold a NUL (#nul) */
    const char *svl = nt_str(nt, id, "value");
    int sid = comp_sym_intern_n(c, svl ? svl : "", svl ? nt_str_len(nt, id, "value") : 0);
    buf_printf(b, "((sp_sym)%d)", sid);
    return;
  }
  if (ty_k == NK_LambdaNode) { emit_proc_literal(c, id, b); return; }
  if (ty_k == NK_CaseNode) { emit_case_expr(c, id, b); return; }
  if (ty_k == NK_CaseMatchNode) {
    /* case/in as a value: declare a result temp, emit the match into g_pre
       with each arm assigning its body value to it, then yield the temp. */
    TyKind rt = repr_as_ty(c, id);
    if (ty_is_nil_void_or_unknown(rt)) rt = TY_POLY;
    int cr = ++g_tmp;
    int ro = cond_res_oint(c, id, rt);
    emit_indent(g_pre, g_indent);
    emit_res_ctype(c, rt, ro, g_pre);
    buf_printf(g_pre, " _t%d = %s;\n", cr, rt == TY_RANGE ? "(sp_Range){0}" : res_zero(c, rt, ro));
    if (ty_gc_holds_refs(c, rt)) { emit_indent(g_pre, g_indent); emit_gc_root_tmp_refs(c, rt, cr, g_pre); buf_puts(g_pre, "\n"); }
    emit_case_match(c, id, g_pre, g_indent, 0, cr);
    buf_printf(b, "_t%d", cr);
    return;
  }

  if (ty_k == NK_MatchWriteNode) {
    /* `/(?<n>..)/ =~ str`: run the match (setting the match registers), bind
       each named group to its local (NULL = nil when it did not participate),
       and yield the `=~` result (match index, or nil). */
    int call = nt_ref(nt, id, "call");
    int recv = call >= 0 ? nt_ref(nt, call, "receiver") : -1;
    int reidx = re_lit_index(c, recv);
    int args = call >= 0 ? nt_ref(nt, call, "arguments") : -1;
    int ac = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &ac) : NULL;
    if (reidx < 0 || ac < 1) { unsupported(c, id, "named-capture =~ (non-literal regexp)"); return; }
    int tcount = 0; const int *tv = nt_arr(nt, id, "targets", &tcount);
    int t = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = sp_re_match_poly(%s, ", t, re_pat_name(reidx));
    emit_str_expr_nilable(c, av[0], b);   /* nil subject: no match, as =~ */
    buf_puts(b, "); ");
    for (int ti = 0; ti < tcount; ti++) {
      const char *tnm = nt_str(nt, tv[ti], "name");
      if (!tnm) continue;
      /* (one representation: the capture, new bytes, into the variable's face;
         the scope holds the local by the name the program wrote, rename_local
         gives its C name in a yield-inlined copy) */
      Scope *nsc = comp_scope_of(c, tv[ti]);
      LocalVar *nlv = nsc ? scope_local(nsc, tnm) : NULL;
      int one_to = nlv && (ty_is_string(nlv->type));
      /* (a local that also holds another kind is boxed: the capture, or nil) */
      int boxed = nlv && nlv->type == TY_POLY;
      if (nlv && !one_to && !boxed && nlv->type != TY_UNKNOWN) {
        Buf tb; memset(&tb, 0, sizeof tb);
        emit_ctype(c, nlv->type, &tb);
        char msg[256];
        snprintf(msg, sizeof msg,
                 "a named capture write given a String, which no conversion keeps in its %s slot",
                 tb.p ? tb.p : "C");
        free(tb.p);
        unsupported_feature(c, tv[ti], msg);
        continue;
      }
      int one_h = one_to && repr_of_slot(c, nlv).handle;
      /* (through the local's own lvalue: a cell where a lambda or a block
         captures it) */
      emit_scope_local_ref(c, nsc, tnm, b);
      if (one_h) buf_printf(b, " = sp_strface_h_bytes(sp_re_named_capture(%s, ", re_pat_name(reidx));
      else if (boxed) buf_printf(b, " = sp_box_nullable_str_new(sp_re_named_capture(%s, ", re_pat_name(reidx));
      else buf_printf(b, " = sp_re_named_capture(%s, ", re_pat_name(reidx));
      emit_str_literal(b, nt_wname(nt, tv[ti]));   /* the group is named as the program wrote it */
      buf_puts(b, one_h || boxed ? ")); " : "); ");
    }
    buf_printf(b, "_t%d; })", t);
    return;
  }
  if (emit_range_expr(c, id, b, nt, ty_k)) return;
  if (emit_local_ivar_write_expr(c, id, b, nt, ty_k)) return;
  if (nt_is_while_or_until_kind(ty_k)) {
    /* A loop in value position evaluates to nil, unless a valued `break`
       supplies a value. When it can, declare a poly result temp defaulting to
       nil, point the break-value target at it while emitting the loop, and yield
       the temp. */
    if (loop_has_valued_break(c, nt_ref(nt, id, "statements"))) {
      int tr = ++g_tmp;
      char bvbuf[24]; snprintf(bvbuf, sizeof bvbuf, "_t%d", tr);
      if (g_pre) {
        emit_indent(g_pre, g_indent);
        emit_root_rbval(g_pre, tr, NULL, "\n");
        emit_control_loop(c, id, g_pre, g_indent, bvbuf);
        buf_printf(b, "_t%d", tr);
      }
      else {
        /* No prelude available (e.g. inside another expression's prelude): fall
           back to a GCC statement expression, mirroring BeginNode. */
        buf_puts(b, "({ ");
        emit_root_rbval(b, tr, NULL, "\n");
        emit_control_loop(c, id, b, 0, bvbuf);
        buf_printf(b, "_t%d; })", tr);
      }
      return;
    }
    /* No valued break: run for side effects inside a statement-expression and
       yield the boxed nil. */
    buf_puts(b, "({ ");
    emit_control_loop(c, id, b, 0, NULL);
    buf_puts(b, "sp_box_nil(); })");
    return;
  }
  if (ty_k == NK_ForNode) {
    /* A for loop in value position evaluates to its collection, or to a
       `break`'s value (nil for a bare one). The collection -- for a range
       literal, its endpoints -- is evaluated once into temps that the loop
       then reads through the argument overrides. */
    int coll = nt_paren_single(c->nt, nt_ref(nt, id, "collection"));
    int subs[2] = { -1, -1 }, ns = 0;
    if (coll >= 0 && nt_kind(nt, coll) == NK_RangeNode && repr_of(c, coll).range == TY_INT) {
      subs[ns++] = nt_ref(nt, coll, "left");
      subs[ns++] = nt_ref(nt, coll, "right");
    }
    else subs[ns++] = coll;
    if (g_argov.n + ns > MAX_ARG_OVERRIDE) unsupported(c, id, "for loop value nested too deep");
    Buf lb; memset(&lb, 0, sizeof lb);
    int ind = g_pre ? g_indent : 0;
    int sv_argov = g_argov.n;
    for (int i = 0; i < ns; i++) {
      if (subs[i] < 0) continue;
      TyKind st = repr_as_ty(c, subs[i]);
      int ts = ++g_tmp;
      Buf eb; memset(&eb, 0, sizeof eb);
      emit_expr(c, subs[i], &eb);
      emit_indent(&lb, ind);
      buf_printf(&lb, "%s _t%d = %s; ", c_bytes_type_name(st), ts, eb.p ? eb.p : "0");
      emit_gc_root_tmp(c, st, ts, &lb);
      buf_puts(&lb, "\n");
      free(eb.p);
      view_bind_temp(subs[i], ts);
    }
    int tr = ++g_tmp;
    Buf rb; memset(&rb, 0, sizeof rb);
    if (coll >= 0) emit_boxed(c, coll, &rb);
    emit_indent(&lb, ind);
    emit_root_rbval(&lb, tr, rb.p, "\n");
    free(rb.p);
    char bvbuf[24]; snprintf(bvbuf, sizeof bvbuf, "_t%d", tr);
    emit_control_loop(c, id, &lb, ind, bvbuf);
    view_unbind(sv_argov);
    if (g_pre) {
      if (lb.p) buf_puts(g_pre, lb.p);
      buf_printf(b, "_t%d", tr);
    }
    else buf_printf(b, "({ %s_t%d; })", lb.p ? lb.p : "", tr);
    free(lb.p);
    return;
  }
  if ((ty_k == NK_IndexOrWriteNode || ty_k == NK_IndexAndWriteNode ||
       ty_k == NK_IndexOperatorWriteNode) && emit_index_string_write_expr(c, id, b))
    return;
  if (ty_k == NK_IndexOrWriteNode || ty_k == NK_IndexAndWriteNode) {
    int is_or2 = ty_k == NK_IndexOrWriteNode;
    int ir = nt_ref(nt, id, "receiver");
    int ia = nt_ref(nt, id, "arguments");
    int iv = nt_ref(nt, id, "value");
    int iac = 0; const int *iav = ia >= 0 ? nt_arr(nt, ia, "arguments", &iac) : NULL;
    if (iac != 1 || ir < 0 || iv < 0) { unsupported(c, id, "index-or/and-write (expr)"); return; }
    Repr irr = repr_of(c, ir);
    TyKind irt = irr.as_ty;
    int ta2 = ++g_tmp, tb2 = ++g_tmp, tc2 = ++g_tmp;
    if (irr.elem == TY_POLY) {
      buf_puts(b, "({ ");
      emit_captured_init(c, CE_EXPR, ir, "sp_PolyArray *", ta2, b);
      { int ops[2] = { iav[0], iv }; emit_index_recv_root(c, irt, id, ir, ops, 2, ta2, 1, b); }
      emit_captured_init(c, CE_INT, iav[0], "sp_int", tb2, b);
      buf_printf(b, "sp_RbVal _t%d = sp_PolyArray_get(_t%d, _t%d);", tc2, ta2, tb2);
      buf_printf(b, " if (%ssp_poly_truthy(_t%d)) { ", is_or2 ? "!" : "", tc2);
      emit_guarded_poly_slot_assign(c, iv, tc2, b);
      buf_printf(b, "; sp_PolyArray_set(_t%d, _t%d, _t%d); } _t%d; })", ta2, tb2, tc2, tc2);
    }
    else if (ty_is_int_or_float(irr.elem)) {
      /* the element is read with its nil; the value written is its oint
         (a nil value sets the element's bit) and the expression's value is
         the element's plain scalar */
      const char *k = irr.elem == TY_INT ? "Int" : "Float";
      TyKind et = irr.elem;
      buf_puts(b, "({ ");
      emit_captured_init(c, CE_EXPR, ir, irr.elem == TY_INT ? "sp_IntArray *" : "sp_FloatArray *", ta2, b);
      { int ops[2] = { iav[0], iv }; emit_index_recv_root(c, irt, id, ir, ops, 2, ta2, 1, b); }
      emit_captured_init(c, CE_INT, iav[0], "sp_int", tb2, b);
      buf_printf(b, "%s _t%d = sp_%sArray_oget(_t%d, _t%d);", oint_ctype(et), tc2, k, ta2, tb2);
      buf_printf(b, " if (%s_t%d.nil) { ", is_or2 ? "" : "!", tc2);
      emit_guarded_oint_slot_assign(c, iv, et, tc2, b);
      buf_printf(b, "; sp_%sArray_oset(_t%d, _t%d, _t%d); } _t%d%s; })", k, ta2, tb2, tc2, tc2, repr_opt_producer(c, id) ? "" : ".v");
    }
    else if (irr.elem == TY_STRING) emit_index_or_str_array(c, id, ir, iav[0], iv, irt, is_or2, ta2, tb2, tc2, b);
    else if (ty_is_hash(irt)) {
      const char *hn = ty_hash_cname(irt);
      TyKind kt = ty_hash_key(irt);
      TyKind vt = ty_hash_val(irt);
      if (!hn) { unsupported(c, id, "index-or/and-write (expr, unknown hash)"); return; }
      /* (the key, when it can allocate, is rooted below, as the statement form does) */
      buf_puts(b, "({ ");
      emit_captured_init(c, CE_EXPR, ir, c_type_name(irt), ta2, b);
      { int ops[2] = { iav[0], iv }; emit_index_recv_root(c, irt, id, ir, ops, 2, ta2, 0, b); }
      /* a key that may be nil or of another class: held boxed, the read
         misses on it and the store converts it (hash_opw_okey) */
      int ok = hash_opw_okey(c, iav[0], irt);
      char rk[96], sk[64], tbn[24];
      snprintf(tbn, sizeof tbn, "_t%d", tb2);
      if (ok) {
        emit_captured_init(c, CE_BOXED, iav[0], "sp_RbVal", tb2, b);
        if (operand_may_allocate(c, iav[0]) || hash_key_box_beside_alloc(c, TY_POLY, iav[0], iv)) { emit_gc_root_tmp(c, TY_POLY, tb2, b); buf_puts(b, " "); }
        Buf okb; memset(&okb, 0, sizeof okb); emit_opw_okey_read(tbn, &okb);
        snprintf(rk, sizeof rk, "%s", okb.p ? okb.p : "sp_oint_nil()"); free(okb.p);
        snprintf(sk, sizeof sk, "sp_poly_hkey_i(_t%d)", tb2);
      }
      else {
        Buf kpre = {0}, kv = {0}, *svp = cg_pre_capture(&kpre);
        emit_hash_key(c, iav[0], kt, &kv);
        cg_pre_restore(svp);
        buf_drain_to(&kpre, b);
        buf_printf(b, "%s _t%d = %s; ", c_bytes_type_name(kt), tb2, (kv.p && kv.p[0]) ? kv.p : (kt == TY_POLY ? "sp_box_nil()" : "0"));
        free(kv.p);
        if ((operand_may_allocate(c, iav[0]) || hash_key_box_beside_alloc(c, kt, iav[0], iv)) && needs_root(kt)) { emit_gc_root_tmp(c, kt, tb2, b); buf_puts(b, " "); }
        snprintf(rk, sizeof rk, "_t%d", tb2); snprintf(sk, sizeof sk, "_t%d", tb2);
      }
      const char *rs = ok ? "_okey" : "";
      if (vt == TY_POLY) {
        buf_printf(b, "sp_RbVal _t%d = sp_%sHash_get(_t%d, _t%d);", tc2, hn, ta2, tb2);
        buf_printf(b, " if (%ssp_poly_truthy(_t%d)) { ", is_or2 ? "!" : "", tc2);
        emit_guarded_poly_slot_assign(c, iv, tc2, b);
        buf_printf(b, "; if (sp_gc_is_frozen(_t%d)) sp_raise_frozen_hash_at(_t%d, %s);", ta2, ta2, hash_box_cls(irt));
        buf_printf(b, " sp_%sHash_set(_t%d, _t%d, _t%d); } _t%d; })", hn, ta2, tb2, tc2, tc2);
      }
      else if (oint_kind(vt)) {
        /* an Integer or Float slot is read with its nil (a miss, a nil
           default) and tested on it; the store takes the plain value (a nil
           value widened the hash to poly), and the expression answers the
           slot: its oint where the consumer takes one, else the value */
        buf_printf(b, "%s _t%d = sp_%sHash_oget%s(_t%d, %s);", oint_ctype(vt), tc2, hn, rs, ta2, rk);
        buf_printf(b, " if (%s_t%d.nil) { ", is_or2 ? "" : "!", tc2);
        { Buf vpre = {0}, rvb = {0}, *svp = cg_pre_capture(&vpre);
          emit_expr(c, iv, &rvb);
          cg_pre_restore(svp);
          buf_drain_to(&vpre, b);
          buf_printf(b, "_t%d = %s(%s);", tc2, oint_of(vt), (rvb.p && rvb.p[0]) ? rvb.p : "0");
          free(rvb.p); }
        buf_printf(b, " if (sp_gc_is_frozen(_t%d)) sp_raise_frozen_hash_at(_t%d, %s);", ta2, ta2, hash_box_cls(irt));
        buf_printf(b, " sp_%sHash_set(_t%d, %s, _t%d.v); } ", hn, ta2, sk, tc2);
        if (repr_opt_producer(c, id)) buf_printf(b, "_t%d; })", tc2);
        else buf_printf(b, "%s(_t%d); })", oint_arg(vt), tc2);
      }
      else if (typed_elem_is_handle(irt)) {
        /* a String value is the handle the Hash holds (elem_held): the slot
           is read as that handle, a miss takes the value's (emit_typed_elem_hold),
           which the Hash stores, and the expression answers its bytes */
        buf_printf(b, "sp_String *_t%d = sp_%sHash_get%s%s(_t%d, %s);", tc2, hn, rs, typed_elem_store_sfx(irt), ta2, rk);
        buf_printf(b, " if (%s_t%d) { ", is_or2 ? "!" : "", tc2);
        Buf vpre = {0}, rvb = {0}, *svp = cg_pre_capture(&vpre);
        emit_typed_elem_value(c, iv, irt, &rvb);
        cg_pre_restore(svp);
        buf_drain_to(&vpre, b);
        buf_printf(b, "_t%d = %s", tc2, rvb.p ? rvb.p : "(sp_String *)NULL");
        free(rvb.p);
        buf_printf(b, "; if (sp_gc_is_frozen(_t%d)) sp_raise_frozen_hash_at(_t%d, %s);", ta2, ta2, hash_box_cls(irt));
        buf_printf(b, " sp_%sHash_set%s(_t%d, %s, _t%d); } sp_strbuf_read(_t%d); })", hn, typed_elem_store_sfx(irt), ta2, sk, tc2, tc2);
      }
      else {
        buf_printf(b, "%s _t%d = sp_%sHash_get%s(_t%d, %s);", c_bytes_type_name(vt), tc2, hn, rs, ta2, rk);
        buf_puts(b, " if (");
        emit_slot_nil_test(c, vt, tc2, is_or2, b);
        buf_puts(b, ") { ");
        emit_guarded_slot_assign(c, iv, tc2, b);
        buf_printf(b, "; if (sp_gc_is_frozen(_t%d)) sp_raise_frozen_hash_at(_t%d, %s);", ta2, ta2, hash_box_cls(irt));
        buf_printf(b, " sp_%sHash_set(_t%d, %s, _t%d); } _t%d; })", hn, ta2, sk, tc2, tc2);
      }
    }
    else if (irt == TY_POLY) {
      /* TY_POLY receiver: dispatch via sp_poly_get/set based on key type */
      TyKind kt2 = repr_as_ty(c, iav[0]);
      if (kt2 == TY_INT && poly_int_key_boxed(c, iav[0])) kt2 = TY_POLY;   /* its nil rides boxed */
      buf_puts(b, "({ ");
      emit_captured_init(c, CE_BOXED, ir, "sp_RbVal", ta2, b);
      buf_printf(b, "SP_GC_ROOT_RBVAL(_t%d); ", ta2);
      if (kt2 == TY_INT) {
        emit_captured_init(c, CE_INT, iav[0], "sp_int", tb2, b);
        buf_printf(b, "sp_RbVal _t%d = sp_poly_arr_get_hash(_t%d, _t%d);", tc2, ta2, tb2);
        buf_printf(b, " if (%ssp_poly_truthy(_t%d)) { ", is_or2 ? "!" : "", tc2);
        emit_guarded_poly_slot_assign(c, iv, tc2, b);
        buf_printf(b, "; sp_poly_arr_set_hash(_t%d, _t%d, _t%d); } _t%d; })", ta2, tb2, tc2, tc2);
      }
      else if (kt2 == TY_STRING) {
        emit_captured_init(c, CE_EXPR, iav[0], "const char *", tb2, b);
        buf_printf(b, "SP_GC_ROOT_STR(_t%d); ", tb2);
        buf_printf(b, "sp_RbVal _t%d = sp_poly_get_str(_t%d, _t%d);", tc2, ta2, tb2);
        buf_printf(b, " if (%ssp_poly_truthy(_t%d)) { ", is_or2 ? "!" : "", tc2);
        emit_guarded_poly_slot_assign(c, iv, tc2, b);
        buf_printf(b, "; sp_poly_set_str(_t%d, _t%d, _t%d); } _t%d; })", ta2, tb2, tc2, tc2);
      }
      else {
        /* poly key fallback: box the key, look up polymorphically, set via poly */
        emit_captured_init(c, CE_BOXED, iav[0], "sp_RbVal", tb2, b);
        buf_printf(b, "SP_GC_ROOT_RBVAL(_t%d); ", tb2);
        buf_printf(b, "sp_RbVal _t%d = sp_poly_index_poly(_t%d, _t%d);", tc2, ta2, tb2);
        buf_printf(b, " if (%ssp_poly_truthy(_t%d)) { ", is_or2 ? "!" : "", tc2);
        emit_guarded_poly_slot_assign(c, iv, tc2, b);
        buf_printf(b, "; sp_poly_set_poly(_t%d, _t%d, _t%d); } _t%d; })", ta2, tb2, tc2, tc2);
      }
    }
    else {
      unsupported(c, id, "index-or/and-write (expr, unsupported recv type)");
    }
    return;
  }
  if (ty_k == NK_YieldNode) {
    /* Lowered self-recursive yield method: `yield` calls the synthetic __yblk__ proc. */
    if (g_cg.fn.current_scope_is_lowered) {
      int yargc; const int *yargv = nt_call_args(nt, id, &yargc);
      /* The __yblk__ proc publishes its result through the universal boxed
         return channel (_sp_proc_poly_ret); call it for effect, then take the
         raw carrier bits from the slot (v.i aliases the pointer/int value),
         matching this lowered method's sp_int raw-carrier ABI -- the call site
         casts back to the yield's inferred type, exactly as before. */
      buf_puts(b, "((void)");
      { Buf rb; memset(&rb, 0, sizeof rb); emit_yblk_ref(&rb);
        emit_proc_yield(c, rb.p ? rb.p : "NULL", yargc, yargv, b); free(rb.p); }
      /* `.v.i` is the raw carrier the lowered method's own sp_int ABI wants,
         and the call site casts it back. A consumer whose slot is the BOXED
         value -- a Thread body's yielded_value, which is an sp_RbVal -- needs
         the whole struct instead, so take the yield's own inferred type as the
         answer to which (#3383). */
      { Repr ytr = repr_of(c, id);
        TyKind yt = ytr.as_ty;
        if (ytr.kind == RK_BOXED) buf_puts(b, ", _sp_proc_poly_ret)");
        /* a nil answer is the Integer slot's nil, where the yield can answer one (its oint form) */
        else if (yt == TY_INT) buf_puts(b, repr_opt_producer(c, id) ? ", sp_poly_as_int_or_nil(_sp_proc_poly_ret))" : ", sp_poly_to_i(_sp_proc_poly_ret))");
        else if (ty_is_nil_void_or_unknown(yt)) buf_puts(b, ", _sp_proc_poly_ret.v.i)");
        else {
          /* a typed slot other than an Integer's reads the boxed answer by
             its own kind: an array answer landed its raw carrier bits in an
             sp_PolyArray * (the flat_map of a boxed receiver whose class
             list has a Ruby `each`, so the definition was lowered) */
          buf_puts(b, ", ");
          emit_unbox_text(c, yt, "_sp_proc_poly_ret", b);
          buf_puts(b, ")");
        } }
      return;
    }
    if (g_cg.yield.proc_ref) {
      /* Forwarded real-proc block (caller nil-checks its &block): call the proc.
         Unbox to the inline's return-slot type (g_yield_slot_ty), which the
         analyzer may have typed concretely even though sp_proc_call is poly. */
      /* In a proc form the code AROUND the yield was typed from the inlined
         view -- `yield(1) + yield(2)` compiled its operands as sp_int -- so
         unbox to this node's own type. A tail/boxed position goes through the
         boxing helper instead, which asks for the poly form. */
      { /* the node's OWN type is what this expression position wants -- the
           inline's return slot is only the right answer when the yield IS the
           tail (a yield nested in a literal wants the element type, #3688).
           A yield the analyzer typed boxed that is NOT the tail keeps the
           boxed answer: unboxing it to the return slot read the key of
           `h[yield(x)] ||= []` as the hash the method returns. */
        Repr yr = repr_of(c, id);
        TyKind yt = yr.as_ty;
        int _ytail = 1;
        if (yr.kind == RK_BOXED || yt == TY_UNKNOWN) {
          Scope *_ys = comp_scope_of(c, id);
          int _last = _ys ? scope_body_last(c, (int)(_ys - c->scopes)) : -1;
          /* (a def with a rescue of its own: the tail is its begin's last statement) */
          if (_last < 0 && _ys && _ys->body >= 0 && nt_kind(nt, _ys->body) == NK_BeginNode) {
            int _bs = nt_ref(nt, _ys->body, "statements");
            int _bn = 0; const int *_bb = _bs >= 0 ? nt_arr(nt, _bs, "body", &_bn) : NULL;
            _last = _bn > 0 ? _bb[_bn - 1] : -1;
          }
          if (_last >= 0 && _last != id) {
            /* the tail may be an `if block_given?` whose block arm ends here */
            int _tl = -1;
            if (nt_kind(nt, _last) == NK_IfNode) {
              int _ts = nt_ref(nt, _last, "statements");
              int _tn = 0; const int *_tb = _ts >= 0 ? nt_arr(nt, _ts, "body", &_tn) : NULL;
              if (_tn > 0) _tl = _tb[_tn - 1];
            }
            if (_tl != id && block_given_tail_then_last(c, _last) != id) _ytail = 0;
          }
        }
        /* a yield that can answer nil is its oint, as a forwarded
           block's call is (emit_forwarded_block_value): the proc's box is
           unboxed with its nil, which the consumer unwraps */
        int yo = yr.kind != RK_BOXED && oint_kind(yt) && repr_opt_producer(c, id);
        if (yo) buf_printf(b, "%s(", oint_unbox(yt));
        int use_slot = !yo && !((yt != TY_UNKNOWN && yr.kind != RK_BOXED) || !_ytail);
        emit_yield_proc_call_h(c, id,
                               yo ? TY_POLY : use_slot ? g_cg.yield.slot_ty : yt,
                               use_slot ? g_cg.yield.slot_handle : 0,
                               b, 0, 1);
        if (yo) buf_puts(b, ")"); }
      return;
    }
    if (g_cg.yield.block_id < 0) {
      /* An unguarded yield with no block raises LocalJumpError. A guarded yield
         (`block_given? ? yield : x`) folds its guard to a compile-time false and
         sits inside an `if (0)`, so the raise never executes there. The trailing
         sentinel keeps the comma expression well-typed for the value position. */
      refuse_yield_lost_block(c, id);
      buf_puts(b, "(");
      emit_yield_no_block_key(c, id, b);
      buf_puts(b, ", sp_raise_cls(\"LocalJumpError\", \"no block given (yield)\"), ");
      /* the sentinel in the slot's own C type: this dead arm still has to
         assign to whatever the yield's value was typed as (a String local
         took an sp_int and the C build stopped) */
      { Repr yt_repr = repr_of(c, id);
        /* a yield no block reaches has no type of its own: the sentinel
           takes the one of the write its value goes to, which the write
           does not convert (`@r = yield` into an Integer slot) */
        if (yt_repr.as_ty == TY_UNKNOWN && yt_repr.kind != RK_BOXED) {
          VpUp up;
          vp_climb(nt, codegen_node_parents(c, id), id, VPS_ALL & ~VP_WRITES, &up);
          if (up.kind == VPU_ENDED && up.parent >= 0 && vp_is_value_edge(nt, up.parent, up.node, VP_WRITES))
            yt_repr = repr_of(c, up.parent);
        }
        TyKind yt = yt_repr.as_ty;
        /* (a yield that can answer nil is read as its oint, as the block's
           value is where a block reaches it) */
        if (yt_repr.kind != RK_BOXED && oint_kind(yt) && repr_opt_producer(c, id)) {
          buf_puts(b, oint_nil(yt)); buf_puts(b, ")");
        }
        else if (yt_repr.kind == RK_BOXED || ty_is_nil_void_or_unknown(yt)) buf_puts(b, "sp_box_nil())");
        else if (yt == TY_INT) buf_puts(b, "(sp_int)0)");
        else { buf_puts(b, default_value_from_compiler(c, yt)); buf_puts(b, ")"); } }
      return;
    }
    TyKind yt = repr_as_ty(c, id);
    emit_block_invoke_h(c, id, b, 0, 1, yt, native_handle_wanted(c, id), oint_kind(yt) && repr_opt_producer(c, id));
    return;
  }
  if (is_block_call(c, id)) {           /* block.call used for its value */
    TyKind yt = repr_as_ty(c, id);
    emit_block_invoke_h(c, id, b, 0, 1, yt, native_handle_wanted(c, id), oint_kind(yt) && repr_opt_producer(c, id));
    return;
  }
  /* `blk.nil?` / `!blk` on an inlined method's own block parameter: the
     block is spliced, not a value, so the answer is whether this site has
     one (a forwarded real proc answers by its pointer). The read itself
     would name lv_<blk>, which no inline site declares (#4477). */
  {
    const char *pn = key_name(c, id);
    int pr = nt_ref(nt, id, "receiver");
    if (pn && (sp_streq(pn, "nil?") || sp_streq(pn, "!")) && pr >= 0 &&
        nt_kind(nt, pr) == NK_LocalVariableReadNode) {
      int pan = 0; int paa = nt_ref(nt, id, "arguments");
      if (paa >= 0) nt_arr(nt, paa, "arguments", &pan);
      const char *rn = nt_str(nt, pr, "name");
      Scope *ps = rn ? comp_scope_of(c, pr) : NULL;
      if (pan == 0 && ps && ps->yields && ps->blk_param && rn && sp_streq(ps->blk_param, rn)) {
        if (g_cg.yield.block_id >= 0) buf_puts(b, "0");
        else if (g_cg.yield.proc_ref) buf_printf(b, "((%s) == NULL)", g_cg.yield.proc_ref);
        else buf_puts(b, "1");
        return;
      }
    }
  }
  if (is_blockless_block_param_call(c, id)) {
    /* A forwarded real proc (caller nil-checks its &block): <blk>.call(args)
       invokes the proc. Otherwise this site passed no block, so the parameter
       is nil and the call raises NoMethodError, as CRuby's does. It is not a
       dead path: `def m(&b) = b.call(1)` called bare reaches it, and emitting
       only the result's default value made the call silently do nothing. */
    if (g_cg.yield.proc_ref)
      /* In a proc form the code AROUND the yield was typed from the inlined
         view -- `yield(1) + yield(2)` compiled its operands as sp_int -- so
         unbox to this node's own type. A tail/boxed position goes through the
         boxing helper instead, which asks for the poly form. */
      { /* the node's OWN type is what this expression position wants -- the
           inline's return slot is only the right answer when the yield IS the
           tail (a yield nested in a literal wants the element type, #3688) */
        /* A POLY node type is an answer, not an absence: the inline's return
           slot is only right when the call IS the tail, and a `&blk` forwarded
           into a map wants the element (boxed) form -- unboxing to the
           method's array type did not build (#3886). */
        emit_forwarded_block_value(c, id, b); }
    else if (nt_safe_nav(nt, id)) {
      /* `blk&.call`: the nil parameter answers nil instead of raising (an
         Integer / Float answer is the node's oint, as `&.` always is) */
      TyKind at = repr_as_ty(c, id);
      const char *nv = nil_value(at);
      if (oint_kind(at) && repr_opt_producer(c, id)) buf_puts(b, oint_nil(at));
      else buf_puts(b, nv ? nv : default_value_from_compiler(c, at));
    }
    else {
      Repr br = repr_of(c, id);
      TyKind bt = br.as_ty;
      buf_printf(b, "((void)sp_nil_recv_raise(\"%s\"), %s)",
                 blockless_block_param_call_name(c, id),
                 (br.kind == RK_BOXED || ty_is_nil_void_or_unknown(bt))
                   ? "sp_box_nil()" : oint_kind(bt) && repr_opt_producer(c, id) ? oint_nil(bt) : default_value_from_compiler(c, bt));
    }
    return;
  }
  if (nt_kind(c->nt, id) == NK_SelfNode) { emit_self_expr(c, id, b); return; }
  if (emit_ivar_cvar_gvar_expr(c, id, b, nt, ty_k)) return;
  if (emit_constant_expr(c, id, b, nt, ty_k, 0)) return;
  if (emit_defined_expr(c, id, b, nt, ty_k)) return;
  if (ty_k == NK_ParenthesesNode) {
    int body = nt_ref(nt, id, "body");
    int n = 0;
    const int *bd = body >= 0 ? nt_arr(nt, body, "body", &n) : NULL;
    if (n == 0) { buf_puts(b, "sp_box_nil()"); return; }
    /* The paren's value is its tail's, and a consumer that sees this node
       typed POLY (the union of what several inline copies of the same
       parenthesized body answer) is handed the tail's own C value: a
       `const char *` went into an sp_RbVal slot unboxed and the C build
       stopped (Dir.chdir's block splice, one copy per call site). Box the
       tail where the node's own type says the consumer expects a box. */
    if (repr_of(c, id).kind == RK_BOXED) {
      Repr pttr = repr_of(c, bd[n - 1]);
      TyKind ptt = pttr.as_ty;
      /* (a tail typed nil here, a `blk.call` whose block at this site
         answers nil, is run for its effect and the box is nil's: its C
         value is a bare 0) */
      if (pttr.kind != RK_BOXED && !ty_is_unknown_or_void(ptt)) {
        Buf inner; memset(&inner, 0, sizeof inner);
        if (n == 1) { buf_puts(&inner, "("); emit_expr(c, bd[0], &inner); buf_puts(&inner, ")"); }
        else {
          buf_puts(&inner, "({ ");
          for (int j = 0; j < n - 1; j++) emit_stmt(c, bd[j], &inner, 0);
          emit_expr(c, bd[n - 1], &inner);
          buf_puts(&inner, "; })");
        }
        if (ptt == TY_NIL) buf_printf(b, "((void)%s, sp_box_nil())", inner.p ? inner.p : "0");
        else emit_boxed_text(c, ptt, inner.p ? inner.p : "0", b);
        free(inner.p);
        return;
      }
    }
    if (n == 1) {
      /* the paren's value is its tail's, oint and all */
      Repr r = repr_of(c, id);
      buf_puts(b, "(");
      if (r.opt_producer) emit_oint_expr(c, bd[0], r.as_ty, b); else emit_expr(c, bd[0], b);
      buf_puts(b, ")");
      return;
    }
    /* Multi-stmt parens: `(s1; s2; expr)` -- run leading stmts, then the
       value. The tail's emission may hoist statements into g_pre (an
       instance_exec splice, a constructed receiver): the shared prelude is
       flushed BEFORE the statement containing this paren, which would run
       the tail's hoisted code ahead of the leading statements. When the tail
       hoists, hoist the leading statements ahead of it too, preserving
       intra-paren order. */
    {
      Buf cap = {0}, vb = {0};
      Buf *sv_pre = g_pre; g_pre = &cap;
      TyKind pvt = emit_paren_tail(c, id, bd[n - 1], &vb);
      g_pre = sv_pre;
      /* A prelude of nothing but held temps, declared NULL and rooted and
         assigned where the value is built, runs no code of the tail: it
         goes ahead as it is and the sequence stays in place. */
      int held_only = prelude_is_held_decls(cap.p);
      if (held_only) buf_puts(g_pre, cap.p);
      if (!(cap.p && cap.p[0]) || held_only) {
        buf_puts(b, "({ ");
        for (int j = 0; j < n - 1; j++) {
          emit_stmt(c, bd[j], b, 0);
        }
        buf_puts(b, vb.p ? vb.p : "0");
        buf_puts(b, "; })");
      }
      else {
        for (int j = 0; j < n - 1; j++) emit_stmt(c, bd[j], g_pre, g_indent);
        buf_puts(g_pre, cap.p);
        if (is_scalar_ret(pvt) && !ty_is_nil_void_or_unknown(pvt)) {
          int tpv = ++g_tmp;
          int pvh = (pvt == TY_STRING) && paren_tail_wants_handle(c, bd[n - 1]);
          emit_indent(g_pre, g_indent);
          /* the tail answered its oint (emit_paren_tail): the temp holds it */
          if (oint_kind(pvt) && repr_opt_producer(c, id)) buf_puts(g_pre, oint_ctype(pvt));
          else emit_repr_ctype(c, repr_rendered(c, pvt, pvh), g_pre);
          buf_printf(g_pre, " _t%d = %s;\n", tpv, vb.p ? vb.p : "0");
          /* (a heap value in the temp is held by nothing else while the
             operands beside the parentheses run, and one that allocates
             collected it: `[(f; Q.new), Q.new]`) */
          if (!(oint_kind(pvt) && repr_opt_producer(c, id)) && (pvt == TY_POLY || ty_gc_holds_refs(c, pvt))) {
            char tnm[32]; snprintf(tnm, sizeof tnm, "_t%d", tpv);
            emit_indent(g_pre, g_indent);
            emit_gc_root_var_refs_h(c, pvt, pvh, tnm, g_pre);
            buf_puts(g_pre, "\n");
            emit_rooted_pre_result(b, tpv);
          }
          else buf_printf(b, "_t%d", tpv);
        }
        else {
          /* no usable scalar value: run the tail for effect, yield nil */
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "(void)(%s);\n", vb.p ? vb.p : "0");
          buf_puts(b, "sp_box_nil()");
        }
      }
      free(cap.p); free(vb.p);
    }
    return;
  }
  if (emit_array_hash_literal_expr(c, id, b, nt, ty_k, -1)) return;
  if (emit_if_expr(c, id, b, nt, ty_k)) return;
  if (ty_k == NK_CallNode) { emit_call(c, id, b); return; }
  if (nt_is_super_kind(ty_k) && upl_call_site(c, id)) {
    int sv = g_upl_wrapped;
    g_upl_wrapped = id;
    buf_puts(b, "({ "); emit_upl_call(c, id, b); buf_puts(b, " ");
    emit_expr(c, id, b);
    buf_puts(b, "; })");
    g_upl_wrapped = sv;
    return;
  }
  if (nt_is_super_kind(ty_k)) {
    if (id != g_cg.loop.brk_skip_id && call_breaks(c, id)) emit_brk_wrapped_call(c, id, b);
    else if (!emit_super_inline(c, id, b, 0, 1)) emit_reading_no_value(c, id, emit_super, b);
    return;
  }
  if (emit_and_or_begin_expr(c, id, b, nt, ty_k)) return;

  /* MultiWriteNode as expression (emit_masgn_value) */
  if (ty_k == NK_MultiWriteNode) { emit_masgn_value(c, id, b); return; }

  /* ivar OP= as expression: emit the mutation then read back the ivar. */
  if (ty_k == NK_InstanceVariableOperatorWriteNode) {
    const char *nm = nt_str(nt, id, "name");
    /* an instance_eval body's slot is its receiver's (see the statement form) */
    int sc = g_cg.self.ie_class_id >= 0 ? g_cg.self.ie_class_id : comp_scope_of(c, id)->class_id;
    char ref[300];
    Scope *cs = comp_scope_of(c, id);
    /* the slot is read back as the read of the ivar finds it: a top-level
       ivar is the Toplevel pseudo-class's file-scope global, where `self`
       names nothing (`x = (@i += 1)` at the top level, or a min/max block) */
    int tl = cs && cs->class_id < 0 && g_cg.self.ie_class_id < 0 ? c->toplevel_class : -1;
    int cls_slot = 0;
    if (cs && cs->is_cmethod && cs->class_id >= 0) {
      cls_slot = 1;
      snprintf(ref, sizeof ref, "civ_%s_%s", c->classes[cs->class_id].name, iv_c(nm + 1));
    }
    else if (ivar_class_body_slot(c, id, cs, ref, sizeof ref)) { cls_slot = 1; sc = g_cg.self.class_body_id; }
    else if (tl >= 0) {
      cls_slot = 1;
      snprintf(ref, sizeof ref, "civ_toplevel_%s", iv_c(nm + 1));
      sc = tl;
    }
    else
      snprintf(ref, sizeof ref, "%s%siv_%s", g_cg.self.self, g_cg.self.self_deref, iv_c(nm + 1));
    TyKind svt = TY_UNKNOWN;
    int svt_h = 0;
    if (sc >= 0) {
      HolderRef ivh;
      holder_ivar(c, id, sc, cls_slot, &ivh);
      if (ivh.idx >= 0) { svt = ivh.r.as_ty; svt_h = ivh.r.handle; }
    }
    const char *sop = nt_str(nt, id, "binary_operator");
    /* a `+=` on an ivar the rule holds as the shared handle answers the
       String it built, read from the handle as the ivar's own read is */
    if (svt_h && sop && is_plus_op(sop)) {
      if (g_pre) {
        emit_stmt(c, id, g_pre, g_indent);
        buf_printf(b, "sp_strbuf_read(%s)", ref);
      }
      else {
        char mk[300];
        const char *m = ivar_write_mark(c, id, mk, sizeof mk);
        buf_printf(b, "({ %s = ", ref);
        emit_strbuf_ivar_plus(c, nt_ref(nt, id, "value"), ref, b);
        buf_printf(b, "; %s%ssp_strbuf_read(%s); })", m ? m : "", m ? " " : "", ref);
      }
      return;
    }
    if (g_pre) {
      emit_stmt(c, id, g_pre, g_indent);
      buf_puts(b, ref);
      /* an oint static answers its value: an `op=` that returned is never nil */
      { int ocid, oiv; if (ivar_node_slot(c, id, &ocid, &oiv) == 2 && civ_is_oint(c, ocid, oiv)) buf_puts(b, ".v"); }
    }
    else {
      TyKind vt = svt;
      int t = ++g_tmp;
      buf_printf(b, "({ ");
      emit_storage_ctype(c, vt, b);
      buf_printf(b, " _t%d; ", t);
      /* inline the write */
      const char *op = nt_str(nt, id, "binary_operator");
      buf_printf(b, "%s %s= ", ref, op ? op : "+");
      /* a Float slot's operator converts its operand as Float's does, as
         the statement form (emit_scalar_op_assign) takes it */
      emit_coerce_into(c, nt_ref(nt, id, "value"), repr_rendered(c, vt, repr_storage_is_handle(vt)), vt == TY_FLOAT ? CO_CONVERT : CO_HOLD,
                          "the operand of an `op=`", b);
      char mk[300];
      const char *m = ivar_write_mark(c, id, mk, sizeof mk);
      buf_printf(b, "; %s%s_t%d = %s; _t%d; })", m ? m : "", m ? " " : "", t, ref, t);
    }
    return;
  }

  if (ty_k == NK_InterpolatedRegularExpressionNode) {
    /* a dynamic regexp in general value position: the shared pattern emitter
       builds the interpolated source and re_compiles into a prelude temp. */
    if (emit_regex_pat_to_buf(c, id, b)) return;
  }
  if (ty_k == NK_DefNode) {
    /* a def in value position: the definition emits separately; the
       expression's value is the method-name symbol. A `def obj.m` is also
       where obj's singleton method starts (emit_sg_activate). */
    const char *dn = nt_str(nt, id, "name");
    int sgci = sg_activates_ci(c, id), dr = nt_ref(nt, id, "receiver");
    sg_refused_def(c, id);
    if (sgci >= 0 && dr >= 0) {
      buf_puts(b, "((void)"); emit_sg_frozen_check(c, sgci, id, dr, b);
      buf_puts(b, ", ((void)(("); emit_sg_recv(c, id, dr, b);
      buf_printf(b, ")->cls_id = %d)), (sp_sym)%d)", sgci, comp_sym_intern(c, dn ? dn : ""));
      return;
    }
    buf_printf(b, "(sp_sym)%d", comp_sym_intern(c, dn ? dn : ""));
    return;
  }
  if (ty_k == NK_CallOrWriteNode || ty_k == NK_CallAndWriteNode) {
    emit_attr_logical_write(c, id, ty_k == NK_CallOrWriteNode, 1, b);
    return;
  }
  if (ty_k == NK_SplatNode) {
    /* `*x` in unboxed value position (a next/break value flowing into a
       typed PolyArray slot): splat-to-array, then unwrap the pointer. */
    int sp_inner = nt_ref(nt, id, "expression");
    /* splat semantics first (nil -> [], scalar -> [v], array kept), then
       normalize the KIND: the slot is sp_PolyArray*, and a kept IntArray
       must be rebuilt, not pointer-cast (different layout). */
    buf_puts(b, "sp_poly_to_poly_array(sp_splat_to_array(");
    if (sp_inner >= 0) emit_boxed(c, sp_inner, b); else buf_puts(b, "sp_box_nil()");
    buf_puts(b, "))");
    return;
  }

  /* a[i] op= v as an expression (e.g. the tail of a block whose proc result
     is consumed): emit the mutation via the statement form, then read the
     slot back as the value -- Ruby yields the stored (post-op) value. The
     read-back re-evaluates receiver and key, so this path is gated on both
     being effect-free simple reads; anything else keeps the clean reject. */
  if (ty_k == NK_IndexOperatorWriteNode) {
    int ir = nt_ref(nt, id, "receiver");
    int iac; const int *iav = nt_call_args(nt, id, &iac);
    if (ir >= 0 && iac == 1) {
      /* A variable or a literal can simply be re-emitted for the read-back; a
         method-call receiver or key cannot, because CRuby evaluates each once
         and re-emitting would run it twice. Hoist those into temps that both
         the write and the read then share. Without this the value form
         declined outright, which is what `v[s.tag] += 1` as a block's last
         expression hit (#3417). */
      /* (and a right-hand side that runs code can rebind the variable the
         receiver or the key reads, `p(a[2] += (a = [7]; 2))`: the read-back
         then read the new object's slot, so the two are held as for a call
         receiver, #11506) */
      int ov = nt_ref(nt, id, "value");
      int cheap = idx_opw_node_is_cheap(nt, ir) && idx_opw_node_is_cheap(nt, iav[0]) &&
                  !(ov >= 0 && subtree_has_side_effect(c, ov));
      /* a boxed receiver's store answers the stored value into a temp of its
         own (iow.val_dst): a String's slot read back after the splice is one
         character of it */
      int tv = repr_of(c, ir).kind == RK_BOXED && repr_of(c, id).kind == RK_BOXED ? ++g_tmp : 0;
      char tvn[24]; snprintf(tvn, sizeof tvn, "_t%d", tv);
      if (g_pre) {
        IowState iow = {0};
        int hoisted = cheap ? 0 : emit_index_opw_hoist(c, id, g_pre, g_indent, &iow);
        if (cheap || hoisted) {
          /* The mutation cannot be emitted straight into g_pre: an RHS that
             wants a prelude of its own (a user method call hoists its receiver
             and spills each argument into a temp) drains into g_pre too, and
             appending to the buffer mid-statement dropped the declaration
             INSIDE the sp_..._set(...) argument list -- structurally invalid C,
             an unbalanced paren and a _tN used before its declaration. Collect
             the RHS's prelude and the statement separately, then splice them in
             prelude-first, as the no-g_pre branch below already does. */
          Buf *sv_pre = g_pre;
          Buf pre = {0}, stmt = {0};
          if (tv) {
            emit_indent(g_pre, g_indent);
            buf_printf(g_pre, "sp_RbVal %s = sp_box_nil(); SP_GC_ROOT_RBVAL(%s);\n", tvn, tvn);
            iow.val_dst = tvn;
          }
          g_pre = &pre;
          emit_index_op_write(c, id, &stmt, g_indent, &iow);
          g_pre = sv_pre;
          buf_drain_to(&pre, sv_pre);
          buf_drain_to(&stmt, sv_pre);
          /* the read-back runs after the mutation, so its own prelude (if any)
             belongs at the end of g_pre -- where it now lands naturally. */
          if (tv && iow.val_taken) buf_puts(b, tvn);
          else emit_index_get(c, ir, iav[0], &iow, b);
          return;
        }
      }
      else {
        /* No prelude buffer: statement-expression fallback. The RHS inside
           the mutation may itself need a prelude, so redirect g_pre into a
           local buffer and splice it in front, mirroring emit_with_prelude
           (writing into a NULL g_pre would crash the compiler). */
        Buf pre = {0}, stmt = {0};
        int sv_ind = g_indent;
        g_pre = &pre; g_indent = 0;
        IowState iow = {0};
        int hoisted = cheap ? 0 : emit_index_opw_hoist(c, id, &pre, 0, &iow);
        if (cheap || hoisted) {
          if (tv) {
            buf_printf(&stmt, "sp_RbVal %s = sp_box_nil(); SP_GC_ROOT_RBVAL(%s);\n", tvn, tvn);
            iow.val_dst = tvn;
          }
          emit_index_op_write(c, id, &stmt, 0, &iow);
          g_pre = NULL; g_indent = sv_ind;
          buf_puts(b, "({ ");
          if (pre.p) buf_puts(b, pre.p);
          if (stmt.p) buf_puts(b, stmt.p);
          if (tv && iow.val_taken) buf_puts(b, tvn);
          else emit_index_get(c, ir, iav[0], &iow, b);
          buf_puts(b, "; })");
          free(pre.p); free(stmt.p);
          return;
        }
        g_pre = NULL; g_indent = sv_ind;
        free(pre.p); free(stmt.p);
      }
    }
  }

  /* retry in value position (e.g. the tail of a parenthesized group): the
     jump back to its begin makes the value dead -- emit the goto as a
     prelude statement, exactly like the statement form. */
  if (ty_k == NK_RetryNode) {
    if (g_cg.fn.retry_label) {
      /* inline, not a g_pre prelude: statements sequenced before the retry in
         the same group (e.g. `(c = false; retry)`) must run first. GCC/clang
         permit a goto out of a statement expression; the dead 0 satisfies the
         value slot. */
      buf_puts(b, "({ ");
      emit_retry_unwind(b);
      buf_printf(b, "goto %s; 0; })", g_cg.fn.retry_label);
    }
    else unsupported(c, id, "retry (outside rescue)");
    return;
  }
  if (ty_k == NK_NextNode && emit_next_expr(c, id, b)) return;
  /* a `break` an expression holds -- the arm of a value-position if, as in
     `a.map { |x| if c then break 0 else x end }` -- leaves the iteration
     from there, by the statement emitter's lowering inside a statement
     expression (as emit_next_expr does for `next`). The value after it is
     never reached and gives the expression the C type it had. A `return`
     there (a comparator block's tail) leaves the method the same way. */
  if (ty_k == NK_BreakNode || ty_k == NK_ReturnNode) {
    buf_puts(b, "({\n");
    emit_stmt(c, id, b, g_indent + 1);
    emit_indent(b, g_indent + 1);
    buf_printf(b, "%s; })", jump_placeholder(c, id));
    return;
  }
  if (ty_k == NK_UndefNode) {
    if (!emit_body_remove_undef(c, id, b, 0, 1)) {
      Repr r = repr_of(c, id);
      buf_puts(b, r.kind == RK_BOXED ? "sp_box_nil()" : "0");
    }
    return;
  }

  unsupported(c, id, "expression");
}

/* ---- output statements (puts/print/p) ---- */
