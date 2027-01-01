/* Internal shared state and declarations for the split code generator.
 * The generator was one 19k-line file; it is now split by emission stage
 * (util / fold / call / expr / stmt / decl+driver). Everything here was
 * file-static in the single file and is shared between the parts. */
#ifndef SPINEL_CODEGEN_INTERNAL_H
#define SPINEL_CODEGEN_INTERNAL_H
#include "ffi_spec.h"
/* M2 code generator: the M1 scalar/control-flow subset plus user-defined
 * methods (required params, inferred param/return types, recursion, tail-
 * position implicit returns). Emits the same runtime ABI as the legacy
 * generator. Unsupported constructs abort loudly.
 */
#include "sp_buf.h"
#include "codegen.h"
#include "compiler.h"
#include "analyze.h"
#include "decide.h"
#include "holder.h"
#include "repr.h"
#include "order_plan.h"
#include "../lib/sp_sym_names.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <stdarg.h>
#include <setjmp.h>

/* ---- output buffer (defined in sp_buf.h / sp_buf.c) ---- */

static inline void emit_indent(Buf *b, int n) {
  static const char sp[64] =
    "                                                                ";
  while (n > 0) {
    int k = n > 32 ? 32 : n;
    buf_putn(b, sp, (size_t)k * 2);
    n -= k;
  }
}

/* The class argument of is_a?/kind_of?/instance_of?/=== may be a bare constant
   (`Integer`) or a top-level scoped constant (`::Integer`); both name the same
   class. Returns the name, or NULL for a nested path or a non-constant. */
/* A String's grapheme_clusters or each_grapheme_cluster, which the analysis
   renames to chars or each_char and marks (demr_rewrite_grapheme): the
   emission is the characters' with the cluster helpers in their place. */
static inline int node_is_grapheme(const NodeTable *nt, int id) {
  if (id < 0) return 0;
  const char *wn = nt_str(nt, id, "written_name"), *nm = nt_str(nt, id, "name");
  return wn && nm && ((sp_streq(wn, "grapheme_clusters") && sp_streq(nm, "chars")) ||
                      (sp_streq(wn, "each_grapheme_cluster") && sp_streq(nm, "each_char")));
}
static inline const char *isa_const_name(const NodeTable *nt, int arg) {
  NodeKind k = nt_kind(nt, arg);
  /* ConstantReadNode (`Integer`) or ConstantPathNode (root-scoped `::Integer`
     or namespace-qualified `Outer::Thing`, #3258): both name the class by
     their leaf segment. */
  if (k == NK_ConstantReadNode || k == NK_ConstantPathNode)
    return nt_key_name(nt, arg);
  return NULL;
}

/* Fully-qualified name of a constant argument ("PG::Error"), built by walking
   a ConstantPathNode's parent chain into buf. Exception-class names are
   registered qualified, so an is_a? compare against the flat leaf name never
   matched a namespaced exception class (#3260). Returns the flat name for a
   bare or root-anchored (`::X`) constant, buf for a nested path, or NULL for
   a non-constant / overlong path. */
static inline const char *isa_const_qualname(const NodeTable *nt, int arg, char *buf, size_t bufsz) {
  NodeKind k = nt_kind(nt, arg);
  if (k == NK_ConstantReadNode) return nt_str(nt, arg, "name");
  if (k != NK_ConstantPathNode) return NULL;
  const char *leaf = nt_key_name(nt, arg);
  if (!leaf) return NULL;
  char segs[8][64]; int nseg = 0; int ok = 1;
  int qpar = nt_ref(nt, arg, "parent");
  while (qpar >= 0 && nseg < 8) {
    NodeKind pk = nt_kind(nt, qpar);
    const char *pn = nt_str(nt, qpar, "name");
    if (!pn) { ok = 0; break; }
    if (pk == NK_ConstantReadNode) { snprintf(segs[nseg++], sizeof segs[0], "%s", pn); break; }
    if (pk == NK_ConstantPathNode) { snprintf(segs[nseg++], sizeof segs[0], "%s", pn); qpar = nt_ref(nt, qpar, "parent"); continue; }
    ok = 0; break;
  }
  if (!ok) return NULL;
  if (nseg == 0) return leaf;   /* root-anchored ::X */
  size_t o = 0;
  for (int si = nseg - 1; si >= 0; si--) {
    int w = snprintf(buf + o, bufsz - o, "%s::", segs[si]);
    if (w < 0 || (size_t)w >= bufsz - o) return NULL;
    o += (size_t)w;
  }
  snprintf(buf + o, bufsz - o, "%s", leaf);
  return buf;
}

/* Statement prelude: some expressions (array/hash literals) lower to
   temp-variable construction that must run before the statement that
   uses them. While a statement line is being built, g_pre collects those
   setup lines at g_indent; the statement wrapper flushes g_pre before the
   line. g_tmp hands out unique temp ids. */
extern Buf *g_pre;
extern int  g_indent;
typedef struct { Buf *pre; int indent; } CgPre;
static inline CgPre cg_pre_enter(Buf *pre, int indent) {
  CgPre s = { g_pre, g_indent };
  g_pre = pre; g_indent = indent;
  return s;
}
static inline void cg_pre_leave(CgPre s) { g_pre = s.pre; g_indent = s.indent; }
/* Redirect g_pre into a fresh empty side buffer `fresh_pre` (never an
   in-progress output buffer, since emit_into_pre_line splices at the last
   newline in g_pre), without altering g_indent. Drain `fresh_pre` into the
   destination buffer after cg_pre_restore. */
static inline Buf *cg_pre_capture(Buf *fresh_pre) { Buf *sv = g_pre; g_pre = fresh_pre; return sv; }
static inline void cg_pre_restore(Buf *sv) { g_pre = sv; }
typedef enum { CE_EXPR, CE_BOXED, CE_INT } CgEmitMode;
void emit_captured_init(Compiler *c, CgEmitMode mode, int node, const char *ctype, int tmp, Buf *b);
extern int  g_tmp;
const char *raise_fn(const char *fn);

/* Inlining a yielding method: method-local names are renamed (to avoid
   clashing with the call site's locals), and yield emits the active
   block's body. g_block_id is the current BlockNode for yield (-1 if
   none). The table grows as entries are pushed (ren_push), so no entry is
   ever refused. MAX_RENAME is no bound of the table's: it is the budget of
   a splice, past which a yielding method's splice (emit_inline_call_x) runs
   the method's written proc form instead; one with no written clone to run
   splices anyway. A construction into a yielding initialize has no other
   code to run and always splices. (The super splice still declines past it,
   to a parent function no yielding method has: a known gap.) */
#define MAX_RENAME 128
/* The most parameters a call binds in order at the call site (emit_args_filled_argv's ordered path); a Method call
   to a method with more whose defaults read earlier parameters is refused (callee_params_past_binder). */
#define ORDERED_BIND_MAX 64
typedef struct {
  Buf *from;
  Buf *to;
  int n, cap;
} CgRenames;
void ren_reserve(int need);
extern CgRenames g_ren;
const char *ren_push(const char *from, const char *to_fmt, ...) __attribute__((format(printf, 2, 3)));
/* Entries copied aside while the table is cut back below them. */
typedef struct { char **f, **t; int n; } RenCopy;
void ren_copy_out(RenCopy *k, int from, int n);
void ren_copy_in(const RenCopy *k, int from);
void ren_copy_free(RenCopy *k);
typedef struct { int sv, from; RenCopy k; int arm; } RenPark;
RenPark ren_park(int from);
void ren_unpark(RenPark *p);
int attr_orw_slot(Compiler *c, int id, HolderRef *out);
const int *codegen_node_parents(Compiler *c, int node);
void emit_native_assign_read(Compiler *c, int id, const char *href, Buf *b);
int writers_change_param(Compiler *c, int id);
/* ivar_set_kind and ivar_order, the analysis's answers read here, are declared in compiler.h */
int *ivar_listing_order_new(Compiler *c, int cid, int *n); /* malloc'd; the caller frees */
void emit_ivar_order_open(Compiler *c, int cid, const char *obj, Buf *b);
int ivar_order_fns_emitted(Compiler *c, int cid);   /* does ranked class cid get sp_X_ivar_order and sp_X_ivar_renumber */
void emit_ivar_order_close(Buf *b);
void emit_ivar_list_fill(Compiler *c, int k, const char *obj, const char *arr, int create, Buf *b);
void emit_ivar_list_fill_declared(Compiler *c, int k, const char *obj, const char *arr, int create, Buf *b);
const char *ivar_set_test(Compiler *c, int cid, const char *ivn, const char *expr, char *buf, size_t cap);
/* ... and the statement that marks one of kind 3 assigned after a store */
const char *ivar_renumber_fn(Compiler *c, int cid);
const char *ivar_set_mark(Compiler *c, int cid, const char *ivn, const char *obj, const char *acc,
                          char *buf, size_t cap);
const char *ivar_write_mark(Compiler *c, int w, char *buf, size_t cap);
int civ_defined_probed(Compiler *c, const char *nm);
int civ_ordered(Compiler *c, int cid);
int civ_mapped(Compiler *c, int cid);
int civ_slot_flagged(Compiler *c, int cid, const char *nm);
int civ_slot_flagged(Compiler *c, int cid, const char *nm);
const char *civ_set_mark(Compiler *c, int cid, const char *nm, char *buf, size_t cap);
void emit_civ_slot_prelude(Buf *b);
int civ_slot_per_builtin(Compiler *c, int cid);   /* a Class or Module reopening: its class-level ivars are a slot per builtin class */
void emit_civ_slot_decl(Compiler *c, int cid, const char *nm, const char *ctype, TyKind t,
                        const char *init, Buf *b);
int ie_class_of(Compiler *c, int node);
int ie_own_class_of(Compiler *c, int node);
/* The handle text of recv's slot appended to b, never declined for its
   length, and whether recv has one at all (nothing emitted) */
int strbuf_slot_text(Compiler *c, int recv, Buf *b);
int strbuf_slot_has(Compiler *c, int recv);
/* The C slot of a holder (holder.h) and of a read or write node of a global,
   a constant or a class variable that holds the shared handle, appended to
   b, whatever their length; with b NULL the answer alone */
int holder_slot_buf(Compiler *c, const HolderRef *h, Buf *b);
int holder_static_handle_buf(Compiler *c, int node, Buf *b);
/* The checked slot for an instance variable operator assignment, used
   both for the store and for the value captured immediately after it. */
void emit_ivar_operator_slot(Compiler *c, int id, HolderRef *h, Buf *b);
void emit_strbuf_param_bind_h(Compiler *c, const LocalVar *pv, TyKind want, int want_h, const char *src, Buf *b);
void emit_strbuf_param_bind(Compiler *c, const LocalVar *pv, TyKind want, const char *src, Buf *b);
/* `REF ||= v` / `REF &&= v` on a shared-handle String slot (codegen_expr.c) */
/* The value a write hands a shared-handle String slot `lv` (codegen_stmt.c) */
void emit_strbuf_value(Compiler *c, int v, Buf *b);
/* The handle such a slot takes from value v: its own, or a new one */
void emit_strbuf_handle_of(Compiler *c, int v, Buf *b);
/* A remaining String source with no byte view to materialize. */
int emit_str_handle_direct(Compiler *c, int v, Buf *b);
int emit_boxed_to_s_handle(Compiler *c, int v, Buf *b);
/* the leaf targets of multiple write (or nested target) node, in Ruby's order, a nested (a, b) where it stands: fills out (when given) and answers the count */
int masgn_flat_targets(const NodeTable *nt, int node, int *out, int n);
/* does the right side of multiple write mw rebind what `part` (a target's receiver or key) reads (read_rebound_by): a write of a local, a call of a proc that assigns it, user code beside an ivar, gvar or cvar read? */
int masgn_value_changes(Compiler *c, int mw, int part);
/* The kind of element i of multiple assignment mw's literal right side, a
   new typed Array its target holds as the general Array, which is built
   as one where it is made, so the target and the assignment's value hold
   one Array: an Array its target's box keeps so (repr_array_box_lift), or one
   a general Array target converts (CF_ARRAY_WIDEN). TY_UNKNOWN for any
   other element. */
TyKind masgn_el_lift_from(Compiler *c, int mw, int i);
/* ...and the kind of element i where it keeps its own (a store the plan
   dispatches, not every arm of which takes the general Array) though it
   is a new Array a lifting arm takes as the general Array: the value of
   an assignment read for it then answers the element from a boxed temp
   (ArmCtx.masgn_back). TY_UNKNOWN for any other element. */
TyKind masgn_el_back_kind(Compiler *c, int mw, int i);
/* Emit a program call in the destination view that takes its native String. */
void emit_native_string_handle(Compiler *c, int id, Buf *b);
void emit_native_string_handle_of(Compiler *c, int expr, int target, Buf *b);
int strbuf_io_outbuf(Compiler *c, int id);
int emit_io_read_nonblock_outbuf(Compiler *c, int id, Buf *b);
const char *io_readpartial_entry(const char *name);
int emit_strbuf_io_read(Compiler *c, int id, Buf *b);
void emit_str_concat_handle(Compiler *c, const char *sref, int argc, const int *argv, Buf *b, int indent);
int sb_block_hoists(Compiler *c, int id);
/* Is call id being emitted on trial by the operand-order rewrite, its
   operands bound to temps the rewrite keeps only if the call reads them
   (codegen_call.c)? */
int operand_order_trial(int id);
int strbuf_seq_nil_tail(Compiler *c, int v);
int strbuf_narrowed_box_mutator(Compiler *c, int id);
void emit_narrowed_box_mutator(Compiler *c, int id, Buf *b);
int strbuf_poly_to_s(Compiler *c, int v);
/* String mutator id's receiver recv as the handle it changes: 1 a slot, 2
   a route (read once, nil raising NoMethodError for id), 0 neither
   (codegen_stmt.c) */
int strbuf_recv_handle(Compiler *c, int id, int recv, Buf *out);
/* Root receiver handle _t<t> when strbuf_recv_handle answered a route (hr
   2) and something can allocate while it is live: the mutator (argv NULL)
   or one of its argc ty operands argv; a slot's needs none (codegen_stmt.c) */
void emit_route_recv_root(Compiler *c, int hr, int t, int argc, const int *argv, TyKind ty, Buf *b);
/* the handle slot a variable's read names, 0 for any
   other node (codegen_stmt.c) */
int strbuf_var_handle(Compiler *c, int n, Buf *b);
/* a route that hands its String on as a box (a proc's
   answer, a spliced call's tails), as that box (codegen_stmt.c) */
/* The selected native String result, as a handle or a box. */
void emit_named_op_write(Compiler *c, int id, int value, Buf *b);
/* A new String for `+=` on a shared handle (codegen_stmt.c). */
void emit_strbuf_slot_plus(Compiler *c, int value, const char *ref, Buf *b);
/* Inner logical node (`a || b` / `a && b`, through parentheses/statements)
   whose value is a String handle when requested via native_handle_wanted, or
   -1. (codegen_expr.c) */
int logic_value_handle_node(Compiler *c, int v);
/* an exception's message argument that reads a variable
   holding the handle, which the exception then holds (exc_msg_handle), or
   is any other String value the plan hands over as a handle, held in a
   temp first (exc_msg_hold, closed by exc_msg_release)
   (codegen_call_exception.c) */
int exc_msg_handle(Compiler *c, int arg, Buf *b);
int exc_msg_holds(Compiler *c, int arg);
int exc_msg_hold(Compiler *c, int arg, Buf *b, Buf *mh, int *mark);
void exc_msg_release(Buf *b, int mark);
void emit_slot_expr(Compiler *c, int id, Buf *b);
/* A `next` value a block's boxed answer slot takes: a shared String as its
   handle's box (codegen_stmt.c) */
/* The value a Struct constructor or an attribute writer stores into a String
   ivar slot (codegen_stmt.c) */
void emit_strbuf_ivar_store(Compiler *c, int v, Buf *b);
/* A barrier-free assignment of nil or an immortal literal. On failure, out is untouched. */
int emit_static_slot_store(Compiler *c, Repr slot, const char *ref, int v, Buf *out);
void emit_strbuf_seq_nil(Compiler *c, int v, Buf *b);
/* A read of a shared-mutable String slot `sref` at node `id` (codegen_expr.c) */
void emit_strbuf_node_read(Compiler *c, int id, const char *sref, Buf *b);
/* A write whose slot holds the shared String handle, where a handle is
   taken: the write, valued as that handle (codegen_expr.c) */
int emit_strbuf_write_handle(Compiler *c, int v, Buf *b);
int operand_may_allocate(Compiler *c, int id);
/* Does boxing a value of type t make a new object (a Range of any kind,
   whose sp_box_* allocates)? */
int range_boxes_new(TyKind t);
/* Can operand `v` allocate where it stands? operand_may_allocate, less
   what builds nothing: a pure read (subtree_is_pure_read: a typed Array's
   element, a plain field). */
int operand_allocates_beside(Compiler *c, int v);
/* Include allocations made by boxing the result itself. */
int boxed_operand_allocates_beside(Compiler *c, int v);
/* Is `v` a String slot's read the renderer can spell (strbuf_slot_has)? */
int string_slot_read(Compiler *c, int v);
int sb_shadowed_reader(const Compiler *c, int node);
int sb_shim_args_first(Compiler *c, int id, Buf *pre, int indent);
int str_bang_frozen_first(const char *n);
int str_bang_args_staged(Compiler *c, int id);
int str_bang_args_then_freeze(Compiler *c, int id, int tsb, int nil_due, Buf *pre, int indent);
int strbuf_recv_handle_due(Compiler *c, int id, int recv, int *nil_due, Buf *out);
int str_mut_var_recv(Compiler *c, int recv);
int emit_strbuf_read_ref(Compiler *c, int recv, Buf *b);
/* Why a box's form can differ from the one repr_of predicts for its node
   (--repr-check, codegen.c): what at the site explains it */
enum {
  RW_NONE,           /* nothing at the site explains a difference */
  RW_YIELD,          /* a yield boxed by the block of this call site */
  RW_TRANSPLANT,     /* a module ivar read boxed by the including class's field */
  RW_RAN_FIRST,      /* an argument that already ran: its temp */
  RW_HANDLE_ROUTE,   /* a conditional boxed through its shared handle route */
  RW_LITERAL         /* an empty literal or Hash.new boxed by its shape */
};
/* The box of a String handle (SP_BUILTIN_STRBUF), written in one place
   (codegen_str.c): of text already written, of a temp, or around text the
   caller emits between the open and the close; `nullable` boxes a NULL
   handle as nil. */
void str_box_handle(Buf *b, const char *h);
void str_box_handle_tmp(Buf *b, int tmp);
void str_box_open(Buf *b, int nullable);
void str_box_close(Buf *b);
/* Borrow bytes from a handle expression or from an already held temp. */
void str_read_named_handle(Buf *b, const char *prefix, const char *name);
void str_read_handle(Buf *b, const char *h);
void str_read_handle_tmp(Buf *b, int tmp);
/* A new handle around the bytes the caller emits between the open and the
   close, and the box of a String Range endpoint temp `t` keeps (handle
   field `h`, String field `e`), written in one place (codegen_str.c) */
void str_new_handle_open(Buf *b);
void str_new_handle_close(Buf *b);
/* The box face of a String value by its representation: sp_strface_box_h or
   sp_box_str_new, into a rooted temp when the value may allocate (codegen_str.c) */
void emit_str_box_rooted(Compiler *c, int v, Buf *b);
/* A write in value position (a local's whose slot is a String buffer, any
   other whose slot holds the shared handle) as the handle it writes, into
   out; 0, writing nothing, for any other node. */
int emit_strbuf_local_write_handle(Compiler *c, int node, Buf *out);
int emit_str_equal(Compiler *c, int id, Buf *b);
/* Node v into a slot that holds a String handle. */
void emit_str_form_handle(Compiler *c, int v, Buf *b);
/* Render the element handle supplied by a typed String container. */
void strh_elem_handle_text(Compiler *c, int v, Buf *b);
/* ...and boxed: the element's own box (a handle box under the mode, which keeps
   the String's identity where a box of its bytes made a second object) */
#define ONE_SA_BOX ("SP_SEBOX(_sa->data[_si])")
/* An element of a typed String Array, boxed: under
   the mode the element's own box (SP_SEBOX of the _e read, a handle box that
   keeps its identity), else the box of its bytes. Spelled
   "%ssp_StrArray_get%s(" with these two. */
#define ONE_SA_BOXO ("SP_SEBOX(")
#define ONE_SA_GE ("_e")
void one_face_mark(int t, int node);   /* temp t holds node's String by face (__auto_type): its bound reads are sp_strbuf_read */
int one_face_is(int t, int node);
/* temp t is declared again in another form: a rewound g_tmp (a trial emission) hands out a number whose mark is stale */
void one_face_clear(int t);
static inline const char *str_handle_face_open(int dst_h) { return dst_h ? "" : "sp_strbuf_read("; }
static inline const char *str_handle_face_close(int dst_h) { return dst_h ? "" : ")"; }
static inline const char *str_bytes_face_open(int dst_h) { return dst_h ? "sp_strface_h_bytes(" : ""; }
static inline const char *str_bytes_face_close(int dst_h) { return dst_h ? ")" : ""; }
static inline const char *str_face_conv_open(int src_h, int dst_h) {
  return src_h == dst_h ? "" : dst_h ? "sp_strface_h_bytes(" : "sp_strbuf_read(";
}
static inline const char *str_face_conv_close(int src_h, int dst_h) { return src_h == dst_h ? "" : ")"; }
/* Return g_cg.fn.poly_new_only only when it applies to this exact call node id,
   so nested calls inside arguments or operand-order hoists never inherit it. */
#define poly_new_only_for(id) ((g_cg.fn.poly_new_only && g_cg.fn.poly_new_only_id == (id)) ? g_cg.fn.poly_new_only : NULL)
/* A set of local names (borrowed pointers into the node table). */
#include "sp_strlist.h"
typedef SpNameList NameSet;

/* Structured emission state, grouped by lifetime/scope so function bodies,
   inlined yield splices, loops, and EMIT_COLLECT_UNIT recovery save/restore
   a whole sub-struct instead of dozens of loose globals. */
typedef struct {
  const char *var;
  int         poly;
  TyKind      ty;
  int         handle;
  int         oint;
} CgResultState;

typedef struct CgLoopState {
  int         exc_base;
  int         rescue_base;
  int         ensure_base;
  int         c_depth;
  int         sig_latch;
  const char *next_var;
  TyKind      next_ty;
  int         next_handle;
  int         next_oint;
  int         res_poly;
  const char *break_var;
  TyKind      break_ty;   /* the C slot break_var names: its kind (TY_UNKNOWN where not known) */
  const char *brk_ser_var;
  int         brk_ensure_base;
  int         brk_exc_base;
  int         brk_rescue_base;
  int         brk_skip_id;
  /* while a break wrapper emits its call: the call, and the loop state
     around it, which a break in the call's receiver or arguments takes */
  int         brk_call;
  const struct CgLoopState *brk_outer;
  /* a block whose own `break` raises LocalJumpError wherever it is (a
     lazy stage's, emit_lazy_pipeline_expr), or -1 */
  int         ljump_block;
  int         enum_item_empty_tmp;
  const char *step_param;   /* a forwarded block's `|v|` bound to a whole step (fwd_step), and the temp that says */
  int         step_tmp;     /* whether the walked receiver's steps pack several values (sp_poly_yields_pair) */
} CgLoopState;

typedef struct {
  int         block_id;
  int         block_nren;
  const char *block_param_name;
  const char *block_owner_param_name;
  int         fallback;
  int         fallback_nren;
  const char *fallback_param_name;
  const char *block_brk_var;
  const char *blk_brk_fallback;
  int         block_brk_ebase;
  int         blk_brk_efallback;
  int         block_brk_exc_base;
  int         block_brk_rescue_base;
  const char *self_fallback;
  const char *self_deref_fallback;
  int         emitting_class_fallback;
  const char *self_fallback2;
  const char *self_deref_fallback2;
  int         emitting_class_fallback2;
  int         ie_class_fallback;     /* beside emitting_class_fallback: the instance_eval class the block was written under */
  int         ie_class_fallback2;
  int         lowered_fallback;
  const char *lowered_blk_fallback;
  const char *proc_ref;
  int         proc_expr;
  const char *proc_expr_ref;
  TyKind      slot_ty;
  int         slot_handle;
  const char *proc_ref_fallback;
  TyKind      slot_ty_fallback;
  int         slot_handle_fallback;
  const char *proc_ref_fallback2;
  TyKind      slot_ty_fallback2;
  int         slot_handle_fallback2;
} CgYieldState;

typedef struct {
  const char *self;
  const char *self_deref;
  int         emitting_class_id;
  int         class_body_id;
  int         ie_class_id;
  int         ie_rself_on;
  int         ie_discard_value;
  int         ie_nil_ivars;
  const char *inline_recv_expr;
  int         inline_recv_class;
  const char *ctor_self;
  const char *ctor_self_deref;
} CgSelfState;

/* A class-value constructor dispatch owns one rooted block. Its call
   and temporary travel together across nested dispatches and rollback. */
typedef struct { int call, tmp; } CgCtorBlock;

/* The token chain outlives C stack frames abandoned by a refusal.
   A frame can replace its own token while preserving the previous one. */
typedef struct CgClassToken {
  struct CgClassToken *outer;
  char text[];
} CgClassToken;
typedef struct { CgClassToken *token; int mi, borrowed; } CgClassArg;

/* A redo or retry returns to the frame depths at its label. */
typedef struct { int label, exc_base, rescue_base, ensure_base; } CgRestart;

typedef struct {
  TyKind        ret_type;
  int           ret_handle;
  int           ret_oint;
  int           ret_seeded;
  int           c_ret_void;
  int           in_proc_body;
  int           fiber_body;
  int           proc_body_kind;
  const char   *proc_brk_home;
  const char   *proc_return_home;
  int           proc_toplevel_return;
  int           proc_as_lambda;   /* the body declares _sp_as_lambda: a define_method may run it as a lambda */
  int           proc_lost_yield_scope;
  int           current_scope_is_lowered;
  const char   *lowered_blk_name;
  const char   *yielder_name;
  CgResultState res;
  const char   *method_pr_label;
  const char   *method_pr_var;
  int           method_pr_exc_depth;
  int           method_pr_rescue_depth;
  int           method_pr_ensure_depth;
  const char   *fn_pr_label;
  const char   *fn_pr_var;
  TyKind        fn_ret_type;
  int           fn_ret_handle;
  int           fn_ret_oint;
  const char   *cap_struct;
  NameSet      *cap_names;
  int           exc_frame_depth;
  int           rescue_save_depth;
  int           ensure_depth;
  int           redo_depth;
  CgRestart     retry;
  const char   *hoist_len_var;
  const char   *hoist_len_recv;
  int           raise_cz;          /* raise's explicit cause temp (codegen_call_exception.c) */
  const unsigned char *poly_new_only; /* classes admitted for boxed `new` arms (emit_call_new_arms) */
  int           poly_new_only_id;
  int           setter_stmt_id;    /* setter call (`obj.x = v`) whose value emit_stmt discards */
  int           cls_tag_skip;
  int           hc_cob_off;
  int           expr_depth;
  int           in_file_top;       /* emitting a required file's top level (emit_file_tops) */
  int           yblk_celled;       /* self-recursive lowered yield method (forwards block param) */
  int           stmt_cur;
  int           stmt_prev;
  CgClassArg    class_arg;
  int           open_defaults;
  int           ivar_nil_guarded_id;
  int           hash_cap_inner;
  int           value_discarded;   /* value emitted only for effects: nil read is no unwrap */
  const char   *native_into;
  CgCtorBlock   ctor_block;
} CgFnState;

/* The empty `**h` of the call being emitted (kw_lone_on), of which a `**k` it binds is a copy still */
typedef struct {
  const char *left;  /* the local that holds the one the call left out (split_kwsplat_calls), or NULL */
  int call;          /* that call */
  int drops;         /* a method CRuby writes in C is between (Method#call, public_send, instance_exec): it drops an empty one */
} CgKwCall;
typedef struct {
  int ie_poly_node;
  int setter_value_inner;
  int cls_value_recv;
  int sn_proc_node;
  int sn_skip;
  CgKwCall kwc;
  int one_elem_raw;
  int poly_new_skip;
  int sock_name;         /* boxed temp of the name of the lookup on Socket whose table has been asked, or 0 (emit_sock_const_lookup) */
  int sock_own;          /* set while that lookup's arms are written: they are Object's constants alone */
  int cget_cls;          /* class temp a shared const_get arm names in its message, or -1 (emit_dynamic_const_get) */
  int cget_miss;         /* label of the current const_get's const_missing fallback, or 0 */
  int prot_guard_id;     /* call whose open protected form is being written, or -1 (codegen_call.c) */
  int case_opts_node;    /* case mapping whose options have run, or -1 (codegen_call.c) */
  int paren_raised_node; /* ParenthesesNode whose emission just ended in a raise helper, or -1 (emit_paren_value) */
  const int *nil_sub_argv; /* arguments of a sub/gsub a nil receiver runs before raising (codegen_stmt.c) */
  int nil_sub_argc;
} CgCallArmState;

typedef struct {
  CgFnState      fn;
  CgSelfState    self;
  CgLoopState    loop;
  CgYieldState   yield;
  CgCallArmState arm;
} CgEmitState;

extern CgEmitState g_cg;

/* A nested argument or Method trampoline can call the very same method
   on another class before the outer call fills its remaining defaults. */
static inline CgClassArg class_arg_enter(void) {
  CgClassArg saved = g_cg.fn.class_arg;
  g_cg.fn.class_arg.borrowed = 1;
  return saved;
}
static inline void class_arg_leave(CgClassArg saved) {
  /* A recovering probe may be several calls above the current one. */
  CgClassToken *p = g_cg.fn.class_arg.token;
  while (p != saved.token) {
    CgClassToken *outer = p->outer;
    free(p);
    p = outer;
  }
  g_cg.fn.class_arg = saved;
}

/* Saving an emitter frame also lends its class argument to the
   nested body. Release only the spelling that body supplied. */
static inline CgEmitState cg_frame_enter(void) {
  CgEmitState saved = g_cg;
  class_arg_enter();
  return saved;
}
/* A separate C function can use its own captured class, but cannot
   spell a default argument using identifiers local to its caller. */
static inline CgEmitState cg_function_enter(void) {
  CgEmitState saved = cg_frame_enter();
  g_cg.fn.class_arg.mi = -1;
  return saved;
}
static inline void cg_frame_leave(const CgEmitState *saved) {
  class_arg_leave(saved->fn.class_arg);
  g_cg = *saved;
}

static inline CgLoopState cg_loop_enter(void) {
  CgLoopState sv = g_cg.loop;
  g_cg.loop.c_depth++;
  g_cg.loop.exc_base = g_cg.fn.exc_frame_depth;
  g_cg.loop.rescue_base = g_cg.fn.rescue_save_depth;
  g_cg.loop.ensure_base = g_cg.fn.ensure_depth;
  return sv;
}
static inline void cg_loop_leave(CgLoopState sv) { g_cg.loop = sv; }

typedef struct { const char *self, *deref; int cls; } CgSelfBind;
static inline CgSelfBind cg_self_bind(const char *self, const char *deref, int cls) {
  CgSelfBind s = { g_cg.self.self, g_cg.self.self_deref, g_cg.self.emitting_class_id };
  g_cg.self.self = self; g_cg.self.self_deref = deref; g_cg.self.emitting_class_id = cls;
  return s;
}
/* The caller's side of the current block: its self, and the class of an instance_eval the block was written under */
typedef struct { CgSelfBind self; int ie; } CgCallerBind;
CgCallerBind cg_caller_bind(void);
void cg_caller_unbind(CgCallerBind s);
static inline void cg_self_unbind(CgSelfBind s) {
  g_cg.self.self = s.self; g_cg.self.self_deref = s.deref; g_cg.self.emitting_class_id = s.cls;
}
typedef struct {
  const char *self, *deref;
  int class_body_id, ie_class_id, ie_nil_ivars, ie_rself_on;
} CgIeGuard;
static inline CgIeGuard cg_ie_enter(const char *self, const char *deref, int ie_cls, int nil_ivars) {
  CgIeGuard s = { g_cg.self.self, g_cg.self.self_deref, g_cg.self.class_body_id, g_cg.self.ie_class_id, g_cg.self.ie_nil_ivars, g_cg.self.ie_rself_on };
  if (self) g_cg.self.self = self;
  if (deref) g_cg.self.self_deref = deref;
  g_cg.self.ie_class_id = ie_cls;
  g_cg.self.ie_nil_ivars = nil_ivars;
  return s;
}
static inline CgIeGuard cg_ie_suspend_for_class_body(int ci) {
  CgIeGuard s = { g_cg.self.self, g_cg.self.self_deref, g_cg.self.class_body_id, g_cg.self.ie_class_id, g_cg.self.ie_nil_ivars, g_cg.self.ie_rself_on };
  g_cg.self.class_body_id = ci;
  g_cg.self.ie_class_id = -1;
  g_cg.self.ie_nil_ivars = 0;
  g_cg.self.ie_rself_on = 0;
  return s;
}
static inline void cg_ie_leave(CgIeGuard s) {
  g_cg.self.self = s.self; g_cg.self.self_deref = s.deref;
  g_cg.self.class_body_id = s.class_body_id;
  g_cg.self.ie_class_id = s.ie_class_id;
  g_cg.self.ie_nil_ivars = s.ie_nil_ivars;
  g_cg.self.ie_rself_on = s.ie_rself_on;
}

/* hide the renames from base up and put them back (codegen_util.c) */
typedef struct { int base, top; RenCopy k; } RenHide;
void ren_hide(RenHide *h, int base);
void ren_unhide(RenHide *h);
int builtin_method_known(const char *cls, const char *m);
int builtin_cmethod_known(const char *cls, const char *name);
int builtin_super_cmethod_known(const char *cls, const char *name);
int builtin_instance_name_known(const char *m);
int node_may_own_to_int(Compiler *c, int node);   /* ...or a boxed value that may be one */
int node_num_own_to_int(Compiler *c, int node);   /* codegen.c: a Rational or Complex whose class the program gives its own #to_int */
int builtin_instance_method_known(const char *cls, const char *m);
int builtin_arity_violation(Compiler *c, int id, int non_nil);   /* non_nil: a `&.` call's non-nil arm */
/* Does every builtin class a boxed receiver of call id can be refuse its
   count, a method_missing of the program aside (which may answer it)? */
int builtin_count_refused_boxed(Compiler *c, int id);
/* Does CRuby refuse the arguments call id gives the method of op, a
   library's IO row (io/console's winsize given one), a keyword hash
   counted as the call plan says? A boxed handle's dispatch raises its
   ArgumentError, and inference types the call by the row's answer. */
int io_library_count_refused(Compiler *c, int id, const BuiltinOp *op, const char *name);
int builtin_object_method_known(const char *m);
int emit_poly_object_methods_reflection(Compiler *c, int id, const char *name, int recv, int argc,
                                        const int *argv, Buf *b);
int emit_object_methods_reflection(Compiler *c, int id, int recv, int cid, const char *name, int all,
                                   int arg, Buf *b);
void emit_callee_name(Compiler *c, int mi, const char *name);
int sp_yield_site_type(const Compiler *c, int id, TyKind *out);
int call_targets_yielding_method(Compiler *c, int id);   /* codegen_iter.c */
/* Argument-hoist overrides (see emit_args_filled): node id -> rooted temp
   name substituted by emit_expr. A site checks for room against
   MAX_ARG_OVERRIDE and falls back when there is none; the table always
   holds that many past its fill (argov_reserve). */
#define MAX_ARG_OVERRIDE 64
/* (room for a text naming two locals of SP_NAME_MAX characters, with their
   prefixes and a call around them) */
#define ARGOV_TEXT_LEN 640
/* Per slot: ARGOV_OINT, the bound text is an oint (view_bind_o); ARGOV_RAN,
   it is a temp the binder assigned before the binding is read
   (view_bind_temp; view_ran_first asks it); ARGOV_HELD, that temp is rooted
   for the binding's life (view_hold); ARGOV_HANDLE, it is a String handle
   (view_hold_handle); ARGOV_RETAINED, an outer emitter still reads that temp
   after the inner call returns (view_retain / view_retained, e.g. a setter
   assignment returning its RHS temp), so the bound node is aliased and not
   fresh single-use storage. ARGOV_STORE marks a write destination. */
#define ARGOV_OINT     1u
#define ARGOV_RAN      2u
#define ARGOV_HELD     4u
#define ARGOV_HANDLE   8u
#define ARGOV_RETAINED 16u
#define ARGOV_STORE    32u
#define ARGOV_COPIED   64u  /* a spread's own copy of its source */
/* Only an unconverted temporary can be reused as a value. A String
   may also carry the handle captured during evaluation. read_handle
   identifies the source of a direct byte read, even for a substitution
   that makes no evaluation-order promise. All three default to -1. */
typedef struct { int value, handle, read_handle; } BoundTemps;
typedef struct {
  int *node;
  BoundTemps *temps;
  char (*text)[ARGOV_TEXT_LEN];
  unsigned char *flag;
  int n;
} CgArgovState;
extern CgArgovState g_argov;
int view_bind_o(int node, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
/* Room for one more override whatever the fill, for a site that must run
   every argument of a call ahead of it, however many there are
   (emit_args_run and its kin): the table grows, keeping
   MAX_ARG_OVERRIDE entries free past the fill for the sites that check. */
void argov_reserve(void);
/* Ask subtree_may_allocate before leaving something unrooted across `id`:
   its "no" is a keyed decision (src/decide.c). subtree_allocates is the
   bare fact, for a caller whose answer licenses no such omission. */
int subtree_may_allocate(Compiler *c, int id);
int subtree_allocates(Compiler *c, int id);
int subtree_has_side_effect(Compiler *c, int id);
/* Each subtree_* walk below as its node's own answer: 1 yes, 0 no for the
   whole subtree, -1 ask the node's operands. The operand-order record
   composes them over a memo, each node once. */
int call_unused_block(Compiler *c, int id);
/* Does the receiver of element write `node` (a store, an index-and/or-write, a slice store) need a root of its own
   while its operands run (store_recv_needs_root, codegen_call.c)? held_ok 0 keeps the older rule the Hash arms use. */
int store_recv_needs_root(Compiler *c, int node, int recv, const int *ops, int nops, int held_ok);
/* A typed ||= or &&= reads and writes through the same captured key.
   A nullable Integer key can miss on read and convert only on write. */
typedef struct {
  const char *suffix;
  char read[96], store[64];
} IndexWriteKey;
void emit_index_write_operands(Compiler *c, int id, int recv, int key, int value, TyKind rt,
                               int ta, int tb, IndexWriteKey *hash_key, Buf *b);
/* The root of that receiver's temp ta, written into b where the answer is yes. */
void emit_index_recv_root(Compiler *c, TyKind irt, int node, int ir, const int *ops, int nops, int ta, int held_ok, Buf *b);
/* the match a gsub or a scan with a block leaves in the registers
   (codegen_iter.c) */
void emit_kept_match(int t, Buf *b);
void emit_scan_kept_match(int t, Buf *b, char *end, size_t n);
/* the String pattern of a scan with a block, held in a temp
   (codegen_call_recv.c) */
int emit_scan_str_pattern(Compiler *c, int pat, Buf *b, int indent);
void emit_scan_begin(int t, int th, Buf *b);   /* the state _t<t> of a scan over the String _t<th> */
/* Does evaluating the subtree run no code, store nothing and allocate nothing
   -- variable and literal reads, scalar arithmetic, typed-array reads and
   plain field reads, all the way down (order_plan.c)? */
int subtree_is_pure_read(Compiler *c, int id);
/* codegen_call.c: a push or an append of several arguments, or an insert
   of several values, a later one of which can see or undo an earlier store */
int push_args_read_before_pushes(Compiler *c, int id);
/* The same question about the node's own code, whether or not it already ran
   into a temp: for a question about what the whole statement runs, not what
   reading the node here runs. */
int subtree_code_is_pure_read(Compiler *c, int id);
/* A pure read, or one of the forms beside that list which run no call of the
   program's and make nothing either: a global's read; a unary minus, `abs`
   or an operator on numbers; `!` on a boolean; `size` or `length` of a
   String, an Array or a Hash; `&&`, `||` and a conditional of such values.
   An index, an operator, a reader or one of those calls counts only while it
   is provably the builtin's (plain_name_is_builtin, codegen_call.c). */
int subtree_is_plain_value(Compiler *c, int id);
/* The uses by which a program can hold a method the node table does not
   show (plain_uses_walk, codegen_call.c), asked of the table as the parser
   wrote it: called ahead of analyze_program, whose desugars may rewrite one. */
void plain_note_parsed(Compiler *c);
/* ...and asked of the table as it is now (an alias, an undef, a visibility
   word or a by-name call with a name that is no def's) */
int program_defines_unseen(Compiler *c);
int operand_is_held_read(Compiler *c, int id);
/* Does this reader lower to a plain field read? */
int call_is_field_read(Compiler *c, int id);
/* Is the receiverless call a class's own attr reader, lowered to a plain
   read of self's slot? codegen_call.c */
int implicit_self_is_field_read(Compiler *c, int id);
/* The class a receiverless call dispatches on when it names an attr reader
   there (and no def overrides it), else -1. codegen_call.c */
int implicit_self_reader_cid(Compiler *c, int id);
/* Typed-array headers cached across an innermost loop (codegen_stmt.c, see
   emit_while). hc_array / hc_string answer 1 and the names of the cached
   header locals when the receiver is cached in the loop being emitted;
   hc_mark is the text a write's or a safepoint's slow path appends, after
   which the cached headers are read again ("" outside such a loop). */
int hc_array(Compiler *c, int recv, int is_float, char *d, char *l, char *w, size_t cap);
void hc_read_len(const char *hd, char *out, size_t cap);
int hc_ptr_array(Compiler *c, int recv, char *d, char *l, size_t cap);
int hc_index_in_range(Compiler *c, int recv, int idx);
/* Joint guards (codegen_stmt.c): how many of the n statements at stmts,
   from the first, form a run of in-place element updates on cached arrays
   that one range test ahead of the run can guard (0 when fewer than two) */
/* `a[i] op= x` folds in place on an array the loop being emitted caches:
   *hd its data, *wl the length an index below it writes in place */
int iow_fused_cached(Compiler *c, int id, char *hd, char *wl, size_t cap);
/* Its right-hand side is held as an optional value (a nilable Integer or
   Float) and unwrapped at the operator, which raises for nil */
int iow_opnd_held(Compiler *c, int id);
/* Co-bounded reads (codegen_stmt.c): a loop proved over the index local
   bi (the C variable bic) in [0, trip) -- a trip that reads trip_node again
   at each pass, or -1 -- reads other arrays at that index in place, behind one
   test ahead of the loop (hcv_begin / hcv_end around the loop's text). A
   reader that hc_cob_entry or hc_cob_entry_of answers emits both forms
   between hc_cob_mark(0), (1) and (2): the element at *d, and the read as
   it was, emitted again with g_hc_cob_off set. */
void *hcv_begin(Compiler *c, int node, int body, int blk, const char *bi, const char *bic,
                const char *trip, int trip_node, int walk, Buf **bp);
void hcv_end(Compiler *c, void *v, int indent);
/* `a.size.times { |i| }` inside another loop's header-cache region: reads
   a[i] in place and leaves its polls to that loop, as a proved while
   (codegen_stmt.c). hc_count_loop_end puts the region's proof back. */
typedef struct { void *r; const char *bi, *ba; char *bic, *bac; int on; } HcCountSave;
int hc_count_loop_begin(Compiler *c, int recv, int body, const char *bi, const char *bic, HcCountSave *sv);
void hc_count_loop_end(HcCountSave *sv);
/* an array's block walk, versioned with a counter it steps (`i = 0` ahead,
   `i += 1` last) as its index where it has one */
void *hcv_begin_walk(Compiler *c, int node, int body, int blk, const char *trip, int trip_node, Buf **bp);
/* a yield's parameters bound from a versioned loop's index (emit_block_invoke) */
int hcv_alias_mark(void);
int hcv_yield_arg_is_index(Compiler *c, int yarg);
void hcv_alias_param(Compiler *c, int blk, int k);
void hcv_alias_drop(int mark);
int hc_cob_entry(Compiler *c, int recv, int idx, char *d, size_t cap);
int hc_cob_entry_of(Compiler *c, int recv, char *d, size_t cap);
/* Does the loop with body `body` and block `blk` (-1 for none) leave the
   variable node `n` reads as it is: a local it neither writes nor binds as a
   block's parameter, or an instance variable it does not write? */
int hcv_node_stable(Compiler *c, int body, int blk, int n);
void hc_cob_mark(Buf *b, int part);
/* ...and that state, saved and put back around a unit a refusal may abandon
   (EmitUnitState, codegen.c) */
typedef struct { void *hc, *hcv; int cob_off, loop_quiet, nalias; } HcState;
void hc_state_save(HcState *s);
void hc_state_restore(const HcState *s);
void *hc_iter_begin(Compiler *c, int id, Buf **bp);   /* an Integer block loop's header cache region */
void hc_iter_end(void *h, Buf **bp, int indent, int keep);
const char *hc_iter_poll_mark(int nest, int close);   /* a block loop's own polls' marks */
int text_has_code(const char *p, size_t beg, size_t end, const char *s);  /* codegen.c: s outside the `#line` lines */
size_t text_code_bytes(const char *p, size_t beg, size_t end);   /* codegen.c: its bytes outside them, line breaks too */
int hc_string(Compiler *c, int recv, char *d, char *l, size_t cap);
/* an IO::Buffer's cached view (sp_iob_view): *d its bytes, *l their count;
   hc_iob_read: the call is a literal-typed get_value the cache reads */
int hc_iobuf(Compiler *c, int recv, char *d, char *l, size_t cap);
int hc_iob_read(Compiler *c, int id);
/* hc_iobuf_w: the view's bytes and how many a write may store into;
   hc_iob_write: the call is a literal-typed set_value the cache writes */
int hc_iobuf_w(Compiler *c, int recv, char *d, char *w, size_t cap);
int hc_iob_write(Compiler *c, int id);
/* A builtin read by its shape alone, what the header cache admits as one
   (hc_builtin_call_ok): an Integer's or Float's own conversion or predicate
   (to_i, abs, zero?, ...), a String's getbyte at an Integer or its bytesize,
   an IO::Buffer's inline get_value (hc_iob_read), a Math function. Its
   builtin runs no code and changes nothing; whether the call reaches that
   builtin is not asked. */
int builtin_pure_read_shape(Compiler *c, int id);
/* ...and the call does reach it, so it runs no code of the program's: no
   method of the program's answers the name (the call's plan, a def in the
   receiver's class or above it, a module put ahead of one), the receiver
   cannot be nil (nil's NoMethodError can reach a method_missing), and every
   operand is a plain Integer or Float, which no to_int or coerce converts.
   It may still raise or build a Bignum. What the operand-order record takes
   as a call that cannot reassign state (order_call_runs_no_code). */
int builtin_read_runs_no_code(Compiler *c, int id);
/* the chunks an Integer#times loop of IO::Buffer elements runs ahead of its
   `for`, which runs from *start to *bound (src/codegen_stmt.c) */
int hv_emit(Compiler *c, int id, const char *count, Buf *b, int indent, char *start, char *bound, size_t cap);
/* hc_array for a Float array whose in-range elements the reader needs to
   be no nil: *n names a length that is 0 while the array may hold one, or
   while `guard` (a Float local the loop does not assign; -1 for none) is
   nil. Answers 2 when it took the guard. */
int hc_array_nilfree(Compiler *c, int recv, int guard, char *d, char *n, size_t cap);
/* under --int-overflow=promote: node is a boxed (or typed) Integer or nil a
   cached loop can see through; always 0 in the other modes */
int hc_promoted_int(Compiler *c, int n);
const char *hc_mark(void);
void hc_after_stmt(Compiler *c, int id, Buf *b, int indent);   /* a push statement in a region reads the headers again */
/* recv is read in the loop being emitted the way hc_array caches it: no
   code runs between two of its reads in one pass, so they agree */
int hc_recv_cached(Compiler *c, int recv);
/* the nil test a cached array read writes in its out-of-range branch for
   a receiver seen as Repr.nil_cold (emit_nil_target_cold, codegen_call.c) */
void emit_nil_cold_test(Compiler *c, int id, int r, Buf *b);
int scalar_op_may_raise(Compiler *c, int id);   /* a builtin scalar operator that can raise (a zero divisor, an Integer power, a nil operand) */
int operand_op_may_raise(Compiler *c, int id);   /* a subtree holding one (`f(1 / n)`, `[x % 0.0]`) */
int sub_operand_may_raise(Compiler *c, int id);   /* ...as an argument of sub or gsub */
/* The operands a value runs before the call in it that finds no method
   where it runs (cplan_missing), each a whole subtree its caller runs for
   its effect; a growable list. */
typedef struct { int *ids; int n, cap; } OrderRun;
int missing_call_in_order(Compiler *c, int v, OrderRun *run);
int missing_call_raised(Compiler *c, int v);
/* Is node a call the tables prove no method answers (`[1].zork`), or a number's operator or a unary sign over one
   (`1 + [1].zork`)? It raises NoMethodError, and nothing reads its value. */
int operand_only_raises(Compiler *c, int node);
/* ...with no `&.` on the way, whose nil receiver would skip the call that raises (`n&.+(a.zork)`) */
int operand_always_raises(Compiler *c, int node);
/* Whether the subtree at `id` assigns the local `nm`: a write, an op-write
   or a multiple-assignment target by that name. */
int iter_recv_bind_once(Compiler *c, int node);
int brk_recv_is_read(Compiler *c, int recv);   /* codegen_call.c */
/* When a yielding method is inlined, g_yield_block_fallback holds the block
   that was active in the CALLER's context so nested `yield`s inside the
   passed block can chain back to the outermost caller's block. */
int yield_block_out(int k);   /* codegen_iter.c */
int yield_target_kept(int block, int saved_block);   /* codegen_iter.c */
int yield_answering_block(const Compiler *c, TyKind *next, int *carried);   /* codegen_util.c */
int yield_target_push(int block, int saved_block, const char *owner, int nren,
                      const char *brk, int brk_ebase);   /* codegen_iter.c */
void yield_target_pop(int pushed, int saved_cur);
int yield_target_cur(void);
/* Where a literal block's `return` goes, recorded while the call holding
   the block is spliced (codegen_iter.c): enter when the splice makes the
   block current, leave with what enter answered when it is done. */
typedef struct { const char *label, *var; TyKind rt; int rh, ro, exc, ens, rsc, set; } BlockRetHome;
BlockRetHome current_return_home(void);
void set_return_home(BlockRetHome home);
BlockRetHome block_ret_home_enter(int block, int saved_block);
/* The whole block context an inline runs its callee's body under: the block
   current and what its splice binds, the one level out, the forwarded proc
   and the lowered context, and the break scope a block's `break` leaves.
   An inliner takes a snapshot of the caller's before it switches to the
   callee's, and puts the caller's back for the call-site code it emits in
   between: an argument's `yield` is the caller's. */
typedef struct {
  CgYieldState yield;
  int ytgt_cur;
  int lowered;
  const char *lowered_blk;
  const char *ser_var;
} InlineBlockCtx;
void inline_block_ctx_save(InlineBlockCtx *s);
void inline_block_ctx_restore(const InlineBlockCtx *s);
void inline_block_brk_bind(int forwarded);
/* The caller's frame around the block a `&blk` handed on, where a builtin's emitter splices it (codegen_iter.c) */
typedef struct { int on, ytgt_cur, hid; CgEmitState cg; RenHide ren; } FwdBlockFrame;
FwdBlockFrame fwd_block_enter(Compiler *c, int call, int blk);
void fwd_block_leave(FwdBlockFrame *f);
const char *fwd_block_local(Compiler *c, int call, int blk, const char *nm);

void block_ret_home_leave(int block, BlockRetHome old);
/* Name of the `&block` parameter of the method currently being inlined, so
   `<blk>.call(args)` inside it expands the active block like `yield args`. */
/* Result temp for a do{}while(0)-wrapped instance_exec splice; a top-level
   `next <v>` captures into it before continuing out. NULL otherwise. */
/* The C type of the slot g_ie_next_var names, when it is a container kind: an
   empty `[]` / `{}` handed to `next` has no kind of its own and would be built
   at its own default, which the destination then reads as the wrong struct
   (#3978). TY_UNKNOWN when unknown or not a container. */
typedef struct EmitUnitState EmitUnitState;
EmitUnitState *emit_state_snapshot(Compiler *c);
void emit_state_release(Compiler *c, EmitUnitState *s, int rollback);
/* The yielding method, spliced into its caller with a block, whose literal
   block this proc body is (-1 for none): a `yield` of that method in here
   cannot reach the caller's block. */
void refuse_yield_lost_block(Compiler *c, int id);
void emit_yield_no_block_key(Compiler *c, int id, Buf *b);
void refuse_conv_hook_at(Compiler *c, int site, int val, const char *hook);   /* analyze_desugar.c: an implicit conversion a reopening's hook would not answer */
const char *conv_hook_owner(const char *cls, const char *hook);   /* the reopened class whose hook a builtin CLS's value answers, or NULL */
/* Entering the body of a proc made from a literal block of scope `bs`, with
   `outer_block` the block the enclosing emission splices for its yields:
   sets g_proc_lost_yield_scope and returns the value to restore. */
int proc_lost_yield_enter(Compiler *c, int outer_block, Scope *bs);
/* Set while the wrapped splice's result temp is poly, so a value-carrying
   break/next boxes a scalar value to match. */
/* The C expression for `self` (a pointer). Overridden while inlining an
   instance method at a call site (where there is no real `self` param). */
void emit_into_pre_line(Compiler *c, void (*fn)(Compiler *, int, Buf *), int node);
/* When emitting class/module body statements, the class index (-1 outside). */
int emit_self_class_body(Compiler *c, int id);
void emit_class_frozen_call(Compiler *c, int id, int recv, int body, int freeze, Buf *b);
/* Class id of the scope currently being emitted (-1 if none). Used to resolve
   implicit self calls in included-module methods to the including class. */
/* g_scopes_settled is declared in compiler.h. */
/* When inside an instance_eval block, the class id of the receiver (-1 outside).
   Used so InstanceVariableReadNode/WriteNode use g_self->iv_X instead of civ_Toplevel_X. */
/* Set while emitting an instance_eval/exec splice in statement position: the
   block's value is discarded, so the last statement emits as a statement
   (not coerced to an expression, which would fail for e.g. a trailing puts). */
/* an instance_eval/exec body run on a receiver without ivars: they read nil
   (the call id + 1, 0 when off) */
/* Does an ivar read run on that non-object arm, so it is nil? Not the
   read of a nested block run on a receiver of its own class (ie_class_of),
   which reads that object's slot. */
int ie_nil_ivar_read(Compiler *c, int node);
/* Redo label stack: each enclosing loop that contains a `redo` pushes a fresh
   C label id; a RedoNode emits `goto _redo_<top>` to re-run the current
   iteration without re-testing the guard or advancing the iterator.
   `pending` is a redo label the next emit_stmts of a block body places after
   its setup (0 when none is pending); `owner` is the body each label serves. */
typedef struct {
  CgRestart stack[64];
  int owner[64];
  int pending;
} CgRedoState;
extern CgRedoState g_redo;
CgRestart restart_target(int label);
int redo_label_push(int owner);
void emit_redo_transfer(Buf *b);
int block_of_body(Compiler *c, int body);

/* When set inside a loop-as-expression, BreakNode assigns its value here. */
/* Valued-break-from-block state (see codegen_util.c). */
/* The boxed receiver and its temp in emit_face_arm. Hash fetches keep
   the original receiver for KeyError. An Array loop that works on the
   box itself sets used to skip writing back the copy. */
typedef struct { int recv, box, used; } CgFaceLive;
extern CgFaceLive g_face_live;
/* When set, tail positions assign to this var instead of `return`ing
   (used to give a begin/rescue a value). */
/* When g_result_var is set, whether that result slot is poly (so a scalar
   tail value must be boxed into it). */
/* Non-lambda proc `return`: a method owning a proc-return frame routes every
   `return` to a single exit (g_method_pr_label) that pops the frame, storing
   the value in g_method_pr_var; a returning proc's body longjmps to the home
   frame named by g_proc_return_home (a C expr reading the proc's capture). */
int cmethod_takes_self_cls(Compiler *c, const Scope *s);
int cmethod_needs_specialization(Compiler *c, int mi, int ci, int def_cls, int *has_new);   /* analyze_scope.c */
int cmethod_copy_for_override_only(Compiler *c, int mi, int ci, int def_cls, int sibling_ok, int new_ok);            /* analyze_scope.c */
int cmethod_copy_for_new_only(Compiler *c, int mi, int ci, int def_cls);                    /* analyze_scope.c */
/* A copy of an inherited class method folded into the original it was made
   from (cm_fold_plan, codegen.c): the original takes the receiving class and,
   at each call the copy binds to another class method, switches on it. */
int cm_fold_host_of(int si);   /* the original copy si folds into, -1 for none */
/* At bare call id of a fold host encl, binding smi: the folded copies' arms
   ahead of the call to smi, `key == k ? <call of k's method> : ` each, into b.
   How many it wrote */
int cm_fold_emit_arms(Compiler *c, int id, Scope *encl, int smi, const char *key, Buf *b,
                      void (*emit_arm)(Compiler *, int, Scope *, int, int, Buf *));
int cm_fold_marks_call(int id);   /* a call the comparison of the two marks */
/* The bare `new` at id of a fold host built class k in an arm of its switch on the receiving class */
void cm_fold_new_arm(int id, int k);
enum { CM_SELF_LIST = 2 };   /* (cmethod_takes_self_cls: for a bare list or query of the instance methods alone) */
/* self, boxed, in method scope s of class s->class_id: a builtin's reopening holds it as the builtin's own value */
void emit_reopen_self_boxed(Compiler *c, Scope *s, Buf *b);
int self_is_vptr(Compiler *c, int cid, const char *selfptr);
int conv_held_class(Compiler *c, int cid, int def);
int emit_arm_self_boxed(Compiler *c, int cid, int defcls, const char *selfptr, int vptr, Buf *b);
void emit_class_self_boxed(Compiler *c, int cls, int mi, const char *self, Buf *b);
/* A receiver value already known at the call site, independent of the static owner. */
const char *emit_cmethod_class_value_arg(Compiler *c, int mi, const char *value, Buf *b);
const char *emit_cmethod_self_cls_arg(Compiler *c, int mi, int recv_cls, const char *recv_val, Buf *b);
const char *emit_bound_cmethod_cls_arg(Compiler *c, int mi, int recv_cls, const char *bm, Buf *b);
/* (cls: the class value the call is on, its receiving class: emit_cmethod_self_cls_arg;
   oint_subj: non-NULL when subj is the payload of an optional numeric sp_oint/sp_ofloat) */
int emit_class_cmethod_eqq(Compiler *c, int ci, const char *subj, const char *oint_subj, TyKind pt, TyKind ety, int node, int boxed, const char *cls, Buf *b);
int emit_when_class_value_eqq(Compiler *c, int cond, TyKind pt, const char *subj, const char *oint_subj, Buf *b);
/* Does the boxed operator hook's arm for user method scope `mi` (an `==`,
   emit_user_op_dispatch) call it with every value a subject of type `pt`
   holds? 0 when the hook has no arm for it or its argument guard turns
   some of them away (an object parameter's exact class id, a parameter
   type with no boxed form, a nil where `may_nil` says the subject may be
   nil). (codegen.c) */
int user_op_arm_takes(Compiler *c, int mi, TyKind pt, int may_nil);
/* Does the `<=>` method mi call == or != in its body? Comparable#== by such a
   `<=>` runs under the recursion guard (sp_cmp_eq_outer), as CRuby's cmp_equal
   does; one that does not compares unguarded. */
int cmp_body_asks_eq(Compiler *c, int mi);
int class_obj_cmp_arm_known(int k);
int user_binop_arm_takes(Compiler *c, int k, const char *op, TyKind at, int may_nil);   /* sp_user_binop_dispatch's arm for k's op takes an argument of type at */
/* May the class value row hold a class with its own self.=== (class_own_cmethod_eqq)? A constant holds its one class. */
int class_value_may_own_eqq(Compiler *c, int row);
/* May the class value row hold a class whose self.=== the boxed call cannot run: a shape it does not bind, a
   yielding one with no clone, or (call >= 0) one the call may not meet for sure where it runs (a def that
   may run after it, a second self.=== of the class or of a class above it)? */
int class_value_eqq_uncalled(Compiler *c, int row, int call);
int class_has_obj_cmp_arm(Compiler *c, int k);   /* sp_obj_cmp_dispatch has class k's arm */
const char *cmethod_default_cls_token(Compiler *c, Scope *encl);
const char *cmethod_cls_token(Compiler *c, Scope *encl);
const char *cmethod_self_cls(Compiler *c, Scope *encl);
Scope *open_default_method(void);
int reopen_self_defaults(Compiler *c, int mi);
int ctor_needs_self_defaults(Compiler *c, int initm, int argc);
int bytesplice_form_ok(Compiler *c, const int *argv, int argc);
void emit_bytesplice_in_place(Compiler *c, const int *argv, int argc, const char *rs, const char *h, Buf *b);
/* (rtid: the class id the construction builds for, as emit_obj_alloc_expr takes it) */
void emit_ctor_alloc_init(Compiler *c, int cid, int initm, int argsNode, int call_id, const char *rtid, Buf *b);
int ctor_needs_self_defaults_argv(Compiler *c, int initm, const int *argv, int argc);
void emit_ctor_alloc_init_argv(Compiler *c, int cid, int initm, const int *argv, int argc, int argsNode,
                               const char *rtid, Buf *b);
/* A bare super reaching Class#new, including the block slot of a yielding constructor (by_pf). */
void emit_super_new_args(Compiler *c, int id, int initm, int by_pf, const char *lead, Buf *b);
void emit_super_class_new(Compiler *c, int id, Buf *b); /* super in `self.new` */
/* Append ` && (<cell_or_expr>)` if class `cls`'s singleton-ancestry membership
   in module `mod` is gated by method-body `extend` link cells. */
void emit_extend_guard_cond(Compiler *c, int cls, int mod, Buf *b);
void emit_mixin_cell_test(Compiler *c, int cell, Buf *b);
typedef struct {
  const char *self, *deref;
  const Scope *scope;
  int depth;
  const char *proc_ref;  /* materialized block, including a known absent block */
} ArmDflt;
extern ArmDflt g_arm_dflt;
static inline ArmDflt arm_dflt_enter_with_deref(const char *self, const char *deref, const Scope *scope) {
  ArmDflt sv = g_arm_dflt;
  g_arm_dflt = (ArmDflt){ self, deref, scope, g_cg.fn.expr_depth, NULL };
  return sv;
}
static inline ArmDflt arm_dflt_enter(const char *self, const Scope *scope) {
  return arm_dflt_enter_with_deref(self, "->", scope);
}
static inline ArmDflt arm_dflt_proc_enter(const char *self, const Scope *scope, const char *ref) {
  ArmDflt sv = arm_dflt_enter(self, scope);
  g_arm_dflt.proc_ref = ref;
  return sv;
}
static inline void arm_dflt_leave(ArmDflt sv) { g_arm_dflt = sv; }
typedef struct { const Scope *scope; int nren, cls, depth; const char *self, *deref; } InlDflt;
extern InlDflt g_inl_dflt;
static inline InlDflt inl_dflt_enter(const Scope *m, int nren, const char *self, const char *deref, int cls) {
  InlDflt sv = g_inl_dflt;
  g_inl_dflt = (InlDflt){ m, nren, cls, g_cg.fn.expr_depth, self, deref };
  return sv;
}
static inline void inl_dflt_leave(InlDflt sv) { g_inl_dflt = sv; }
const char *proc_ret_slot(void);

/* When set (--line-map / --debug), emit `#line N "file"` directives
   at statement boundaries so a C compile error is reported against the
   original Ruby source line. Set once by codegen_program. */
extern int g_line_map;
/* the directives the line map wrote or would have written (codegen_stmt.c) */
extern unsigned long g_lm_moves;
void emit_current_line_directive(Compiler *c, Buf *b);
extern int g_debug;
extern int g_check_stores;
extern int g_gate_raise;  /* codegen has started: the unresolved-call gate
                             raises NoMethodError (codegen_program) */
/* Emit a `#line` directive for node `id` into `b`, deduped against the last
   one emitted. No-op when g_line_map is off or the node has no line stamp. */
void emit_line_directive(Compiler *c, int id, Buf *b);

/* Ensure context stack for deferred `return` inside begin..ensure.
   When `return` appears in the body of a begin..ensure block, the return
   is deferred until after the ensure clause runs.  Each ensure clause
   pushes a context on this stack; emit_return uses the top to emit a
   deferred goto instead of a bare C `return`. */
#define MAX_ENSURE_DEPTH 32
/* retv_ty is the TYPE OF THE FRAME'S OWN SLOT, which is not always the
   enclosing method's return type: an inlined method's ensure frame is
   declared while g_ret_type is the INLINE's, and the block spliced at its
   yield then defers a `return` belonging to the OUTER method into it. Reading
   g_ret_type at the store site therefore asked the wrong function whether to
   box, and a String went into an sp_RbVal slot unboxed. */
typedef struct { int lid; int has_retval; int exc_base; TyKind retv_ty; int retv_h; int rescue_base; int catches;
                 int has_redo, has_retry;
                 int retv_o;   /* the frame's slot holds its nil beside the value (sp_oint) */
                 const char *pr_label;
                 size_t ret_pos;   /* where to declare slots for spliced blocks */
                 struct EnsureTarget *targets; } EnsureCtx;
void emit_restart_region_open(Buf *b, int label, int indent);
void emit_restart_region_close(Buf *b, const EnsureCtx *region, int indent);

typedef struct {
  EnsureCtx ensure[MAX_ENSURE_DEPTH];
} CgEnsureStacks;
extern CgEnsureStacks g_eh;
void emit_jump_handler_save(Buf *b, int indent, int t);
void emit_jump_handler_restore(Buf *b, int indent, int t);
void emit_rescue_pops_to(Buf *b, int rescue_base);
/* Unwind the rescue frames and jump back to the begin that retry restarts. */
void emit_retry_jump(Compiler *c, int id, Buf *b);
/* The pops of a deferred return handed on to an enclosing ensure (codegen_stmt.c) */
void emit_ensure_chain_pops(Buf *b, const EnsureCtx *outer);
void emit_ensure_push(Compiler *c, int eid, int has_retval, Buf *b, int indent);
/* a walk's own ensure region, which closes its generator on every way out (codegen_iter.c) */
void emit_walk_ensure_open(Compiler *c, int eid, Buf *b, int indent);
EnsureCtx emit_walk_ensure_cleanup(int eid, Buf *b, int indent);
void emit_walk_ensure_finish(Compiler *c, const EnsureCtx *completed, Buf *b, int indent);
typedef struct { int eid; CgLoopState loop; } PolyWalkRegion;
PolyWalkRegion emit_poly_walk_open(Compiler *c, int recv, Buf *b, int indent);
void emit_poly_walk_close(Compiler *c, const PolyWalkRegion *r, int walk, Buf *b, int indent);
void emit_ensure_exit(Compiler *c, const EnsureCtx *completed, Buf *b, int indent);
void emit_loop_unwind(Buf *b);
/* Unwind to the target's independent exception and handled depths.
   A deferred return supplies its guard. Returns 1 if any pops were emitted. */
int emit_frame_unwind(Buf *b, int exc_base, int rescue_base, const char *guard);

/* First-class Proc support and out-of-line poly dispatch functions:
   definitions accumulate in g_pbuf.procs / g_pbuf.pd_defs and prototypes in
   g_pbuf.proc_protos / g_pbuf.pd_protos during the main emission pass, then
   are flushed ahead of the method/main bodies that reference them. */
typedef struct {
  Buf procs;
  Buf proc_protos;
  Buf pd_protos;
  Buf pd_defs;
} CgProcBufs;
extern CgProcBufs g_pbuf;
void recv_tables_flush(void);   /* the tables Methods on boxed receivers read, to g_pbuf (emit_recv_table) */
void recv_tables_reset(void);
void pd_emit_used(const char *const *texts, int ntexts, Buf *protos, Buf *defs);
/* The unit a function being emitted belongs to: its temps restart at _t1
   (unit_begin resets g_tmp), and a file-scope symbol a method makes while it
   is emitted (a proc literal's _proc_*, a fiber body's capture struct, a
   Hash default proc's trampoline) is named by the unit and its count there
   (uid_new), so an edit to one method renames nothing in another. The tag
   is the function's own C name; a tag begun twice gets a _dN suffix, so two
   units never share a name. */
#define UNIT_TAG_MAX 192
extern char g_unit_tag[UNIT_TAG_MAX];
void unit_reset(void);                 /* at the start of a program's emission */
void unit_begin(const char *tag);      /* a top-level function starts */
const char *uid_new(void);             /* "<tag>_<n>": a file-scope symbol's name */
/* --incremental: codegen marks where each unit's text starts with a
   `#pragma spinel unit <tag> <group>` line, which survives cc -E for the
   splitter to cut at, and gives up inline hints (a hinted method's callers
   in another unit would need its body). Without the flag nothing is
   written, so the default C stays byte for byte what it was. */
extern int g_incremental;
void unit_incremental_set(int on);     /* the driver, before codegen_program */
/* unit_begin(tag) and, with g_incremental, the unit pragma written to dst
   and to g_procs / g_proc_protos (a method's procs, fiber bodies, capture
   structs and kinds tables are spliced ahead of every body and would
   otherwise lose their unit). group: the key the units are packed by. */
void unit_begin_in(Buf *dst, const char *tag, const char *group);
/* `#pragma spinel unit prog prog`: ends a tagged region, with g_incremental */
void unit_pragma_reset(Buf *dst);
/* The group key of the file node stands in: its base name and a hash of its
   path relative to the main file's directory, so the key does not change
   with how the main file was spelled on the command line. */
void unit_file_key(const NodeTable *nt, int node, char *out, size_t sz);
/* a source path as the C writes it: a leading --file-prefix-map OLD made NEW (buf holds the result when one is) */
const char *codegen_out_path(const char *path, char *buf, size_t sz);

/* Static regex-literal table: each distinct (source, flags) pair compiles
   lazily on first use via a per-literal getter (`g_re.name[i]`), called at
   use sites as `re_pat_name(i)`. `once_nid` lists each `/.../o` node whose
   interpolated pattern shares one TU-scope cache slot (`sp_re_once_<nid>`). */
typedef struct {
  char **src; int *flg; char **name; char **call; int count, cap;
  int *once_nid; int once_count, once_cap;
} CgRegexTable;
extern CgRegexTable g_re;


/* A set of local names (borrowed pointers into the node table). */
/* While emitting a capturing proc's body: the cap struct's C type name and the
   set of captured names, so a read/write of a captured var routes to the cell
   held in `_cap` instead of a (non-existent) local. NULL outside such a body. */
/* Does this statement list leave the function at its tail -- a `return`, or a
   bare `raise` / `throw`? A splice of it into a value position has to supply a
   value of its own, because the C statement expression is then void. */
int stmts_diverge(Compiler *c, int stmts);
/* Does every path of block body `body` leave the block for good, by a break, a return or a call that raises, so that the
   yield running it has no value? (A `next` hands back one.) */
int block_never_answers(Compiler *c, int body);
int begin_diverges(Compiler *c, int id);
/* Distinct out-of-int64 integer literals, shared per TU (see codegen_util.c). */
typedef struct { char **val; int n, cap; } CgBiglTable;
extern CgBiglTable g_bigl;
int bigl_intern(const char *v);
/* the slot of a literal already interned, -1 when none (an emitter asks this
   after the table is written, so it never adds one) */
int bigl_lookup(const char *v);
/* An Integer literal a Bignum operation takes, as the shared slot the program
   scan interned for it: 1 when emitted, 0 (nothing written) otherwise */
int emit_bigint_lit(Compiler *c, int node, Buf *b);
int emit_bigint_shift_lit(Compiler *c, int call, Buf *b);   /* the same for `v << n` */
/* An Integer literal's decimal, for the table (32 bytes holds any sp_int) */
void bigl_int_text(Compiler *c, int lit, char out[32]);
/* The decimal of literal shift `v << n` when it is past sp_int, into out
   (cap bytes); 0 when it is not one, or too long to keep as a literal */
int bigl_shift_text(Compiler *c, int call, char *out, size_t cap);

/* Per-program feature and emission flags, reset once at the start of
   codegen_program() via cg_prog_flags_reset(). Keeps minimal programs free of
   unused runtime machinery (symbol table, class names, object dispatch, regex,
   Marshal, threading, finalizers, signal traps, sp_tu_init). */
typedef struct {
  int uses_symbols, uses_marshal, uses_rtconst, uses_program_name, uses_regex, uses_argv, writes_rs, uses_ors;
  int uses_threads, uses_thread_current, uses_finalizers, uses_traps, uses_ensure;
  int reads_match_regs;
  int match_method;       /* 1 + does the program hold a Method of a builtin that matches (program_has_match_method) */
  int records_re_home;   /* a proc's $~ frame is asked for (rehome_of): blocks record it */
  int emit_sym_rt, tu_poly_values, emit_class_names, emit_obj_dispatch;
  enum { CG_FORMAT_NONE, CG_FORMAT_NO_FLOAT, CG_FORMAT_FULL } format;
  int needs_proc_poly_argslot, needs_at_exit, needs_class_machinery;
  int has_user_global_marks, has_user_cmp, has_user_binop, has_user_aset;
  int has_user_coerce, has_user_to_io, has_user_write, has_native_write, has_user_init_copy, has_user_succ, has_user_infinite, has_user_floor, has_cycle_size;
  int prim_eq_open;   /* the primitives and Range whose == the program reopens, SP_OPEN_EQ_* bits (lib/sp_open_eq.h): containers compare boxed */
  int has_dyn_syms, obj_range_used, iter_collect_emitted, iter_collect_max_emitted, obj_deconstruct_pm_proto;
  int gen_obj_hash, gen_obj_to_json, gen_obj_to_h, gen_obj_struct_values;
  int gen_cls_answers, gen_obj_with, gen_obj_hashkey, gen_obj_valeq;
  int subclass_order;   /* order slots beside the presence flags hold the order classes were made (cplan_subclass_order) */
  int re_init_needed, exc_reinit_hook; /* exc_reinit_hook: builtin exc reopened with initialize (sp_user_exc_reinit) */
  unsigned char *pruned_consts, *pruned_const_nodes;
  int pruned_consts_n, pruned_const_nodes_n, pruned_const_any;
  unsigned char *cycle_sizes;   /* by class, how the size hook answers its objects' (cycle_size_arm), where has_cycle_size */
  unsigned char *dflt_home;     /* per-node mark: lambda/block inside a parameter default (records_re_home) */
  int dflt_home_n;
} CgProgFlags;
extern CgProgFlags g_cgp;
static inline void cg_prog_flags_reset(void) {
  free(g_cgp.pruned_consts);
  free(g_cgp.pruned_const_nodes);
  free(g_cgp.cycle_sizes);
  free(g_cgp.dflt_home);
  memset(&g_cgp, 0, sizeof g_cgp);
  g_cgp.tu_poly_values = 1;
}

/* #9222: the program polls for a delivered signal at its safe points (a
   method on a call cycle, a loop that may not end or that no loop of its
   function encloses): one that sets a trap runs the trap's proc there
   (sp_sig_run_pending), one with no thread raises the default SIGINT or
   SIGTERM there (sp_sig_poll_raise, which returns while sp_sig_default_pending[0] and
   sp_sig_default_pending[1] are 0) */
static inline int sig_polls(void) { return g_cgp.uses_traps || !g_cgp.uses_threads; }
static inline const char *sig_poll_stmt(void) {
  return g_cgp.uses_traps ? "if (SP_UNLIKELY(SP_ATOMIC_LOAD(&sp_sig_pending_flag, __ATOMIC_RELAXED))) sp_sig_run_pending()"
                      : "if (SP_UNLIKELY(SP_ATOMIC_LOAD(&sp_sig_pending_flag, __ATOMIC_RELAXED))) sp_sig_poll_raise()";
}
#include "poll_plan.h"
/* the passes a chunked loop runs between two polls (poll_chunk_loop) */
#define SP_SIG_CHUNK 1024
typedef struct {
  int quiet;          /* next emit_loop_body leaves polls to an enclosing loop */
  int polls_in_cond;  /* next emit_loop_body leaves polls to loop condition */
  int uncounted;
  int poll_nest;
  int pure_region;
} CgLoopPollState;
extern CgLoopPollState g_loop_poll;
/* inside a marked pure loop, or in a pure method's body: no poll */
static inline int poll_in_pure(Compiler *c, int n) {
  if (g_loop_poll.pure_region > 0) return 1;
  Scope *sc = n >= 0 ? comp_scope_of(c, n) : NULL;
  return sc && poll_pure_method(c, (int)(sc - c->scopes));
}
/* How the while or until loop id, inside nest loops of its function, takes a
   delivered signal (#9222):
     WHILE_REGION  a pure loop (poll_pure_loop) outside a pure region: marked
                   around, a signal is raised where it lands, and it carries no
                   poll
     WHILE_RUNS    one that also stores where a rescue can read it, or whose
                   method reads its locals after an Interrupt
                   (loop_rescue_sees_interrupt): it polls once per run of
                   passes. Not a counted loop another loop encloses, which
                   polls nowhere, but for the second kind (loop_body_polls_alone)
     WHILE_STEPS   one that counts by a fixed step to a bound its body leaves
                   as it is, in a region that runs no code (while_run_step): once
                   per run of passes too, whose length the step tells
     WHILE_PASSES  any other: at each pass where loop_pass_polls */
typedef enum { WHILE_PASSES, WHILE_RUNS, WHILE_STEPS, WHILE_REGION } WhilePolls;
WhilePolls while_polls(Compiler *c, int id, int nest);
/* Does loop id count to its bound, so that a loop around it can poll for it? */
int while_counted(Compiler *c, int id);
/* Does a loop of this body, the nest'th from its function's body inward, poll
   for a signal at each pass? uncounted: nothing shows that it ends. */
int loop_pass_polls(Compiler *c, int body, int uncounted, int nest);
/* ...a while or until loop id, inside nest others */
int while_pass_polls(Compiler *c, int id, int nest);
/* How the key of a decision about method s names it (decide.h). */
const char *decide_method_site(Compiler *c, Scope *s);
/* Does method si poll for a signal at its entry? */
int method_entry_polls(Compiler *c, int si);
/* Does method s, an inspect, to_s or message, run as outside a pp that prints
   by the runtime? */
int method_leaves_pp(Compiler *c, const Scope *s);
/* the loop being emitted polls for a delivered signal at its latch: the end
   of its body, and each jump to its next pass (next, redo) */
void emit_loop_latch_poll(Buf *b, const char *end);
/* 1 if class k defines a #coerce this TU emits and can call: one parameter,
   no rest, an array return -- the [other, self] pair, poly or homogeneously
   typed. See analyze_util.c. */
int class_coerce_emittable(Compiler *c, int k);
int class_has_coerce_shape(Compiler *c, int site, int op, int k);
int class_has_to_str_shape(Compiler *c, int site, int op, int k);
int is_numeric_coerce_op(const char *op);
int numeric_coerce_boxed_op(Compiler *c, const char *op, TyKind rt, TyKind at);

const char *rename_local(const char *nm);


void emit_expr(Compiler *c, int id, Buf *b);
void emit_expr_oint(Compiler *c, int id, Buf *b);
void emit_expr_for_effect(Compiler *c, int node, Buf *b);
int const_path_root_call(const NodeTable *nt, int n);
void emit_path_root_effect(Compiler *c, int root, Buf *b);
void emit_boxed_path_parent(Compiler *c, int par, Buf *b);
/* Can evaluating `node` run none of the program's own code (codegen_call_poly.c)?
   It may allocate, but writes no variable and calls no method of the
   program's, implicitly or explicitly. A constant that autoloads, or may be
   unset (a NameError), is not inert. */
int poly_inert(Compiler *c, int node);
int effect_view_open(Compiler *c, int node);
void emit_expr_as_value_of(Compiler *c, int node, int owner, Buf *b);
void effect_view_close(Compiler *c, int v);
/* Does a read of constant (path) node id raise NameError, the constant
   being defined nowhere the program or the runtime can see? A path on a
   Class value (`klass::NM`) whose NM no class defines raises whatever the
   value is. A rescue operand is read so when an exception reaches its
   clause. */
int const_read_raises(Compiler *c, int id);
/* The NameError of constant (path) node id, whose lookup the caller knows
   to fail there: its read where that raises, else (a path whose read
   answers by its last name, though the class or module before it holds no
   such constant) the raise itself, naming that class or module as CRuby
   does, with the build-time warning a read gives. */
void emit_const_lookup_failure(Compiler *c, int id, Buf *b);
/* The constant path as the program wrote it, for a NameError (codegen_expr.c) */
void const_path_written(const NodeTable *nt, int id, char *out, size_t cap);
void emit_constant_slot(Compiler *c, int id, Buf *b);
void emit_expr_slot(Compiler *c, int node, TyKind slot, Buf *b);
void emit_tail_value(Compiler *c, int node, Buf *b);
void emit_typed_sink_text(Compiler *c, int node, TyKind slot, const char *text, Buf *b);
/* The store check (--check-stores): see codegen_util.c. */
TyKind store_value_kind(Compiler *c, int node);
int store_fits(Compiler *c, TyKind from, TyKind to);
void store_check(Compiler *c, int node, TyKind slot, const char *what, Buf *b);
/* How emit_coerce may convert (CO_HOLD, CO_CONVERT in repr.h): see codegen_util.c. */
void emit_coerce(Compiler *c, int node, TyKind slot, int how, const char *what, Buf *b);
void emit_coerce_into(Compiler *c, int node, Repr dest, int how, const char *what, Buf *b);
static inline void emit_coerce_slot(Compiler *c, int node, const LocalVar *lv, int how, const char *what, Buf *b) {
  emit_coerce_into(c, node, repr_of_slot(c, lv), how, what, b);
}
void emit_expr_face(Compiler *c, int node, TyKind t, Buf *b);
void emit_expr_into(Compiler *c, int node, Repr dest, Buf *b);
void emit_coerce_text(Compiler *c, int node, TyKind from, TyKind slot, int how,
                      const char *text, const char *what, Buf *b);
void emit_text_conversion(Compiler *c, int node, Repr source, Repr dest, int how,
                        const char *text, const char *what, Buf *b);

/* ---- forward decls ---- */

int is_builtin_reopen(const char *name);
/* the builtin class a top-level reopening continues the superclass chain of, or 0 */
int reopened_builtin_chain_id(Compiler *c, int ci);
int nested_enumerator_class_super(Compiler *c, int ci);
int is_exc_name(const char *n);
int class_is_exc_subclass(Compiler *c, int ci);
int prim_reopened_eq(Compiler *c, TyKind rt, int id);
int next_value_emitted_boxed(Compiler *c, int id);
int poly_binop_answers_boxed(const char *op);
int emit_poly_reopened_binop(Compiler *c, int id, const char *name, int recv, int arg, Buf *b);
void emit_poly_shl_call(Compiler *c, int id, const int *argv, int t, const char *arg, Buf *b);
int ne_negates_reopened_eq(Compiler *c, int id, int recv, TyKind rt);
const char *const_read_name(Compiler *c, int id, SpName *out);   /* the name CRuby shows for the constant node id reads */
int program_builtin_may_to_str(Compiler *c);   /* a to_str of the program may answer for a builtin value */
int program_rt_may_to_str(Compiler *c);        /* a builtin element of a boxed match may have the program's to_str */
int class_is_builtin_reopen(Compiler *c, int ci);   /* is_builtin_reopen of class ci, kept per class table */
int super_reaches_exc_text(Compiler *c, int id, int reopen);
int exc_message_super_to_s(Compiler *c, int id, int *out, int cap);
char **dsend_candidates(Compiler *c, int *out_n);
void emit_super_respond_to(Compiler *c, int id, Scope *s, Buf *b);
/* the names respond_to? supers' switches case on, interned before the symbol table is written */
void intern_super_respond_names(Compiler *c);
/* a super's forwarded parameter pi, boxed (an oint slot through oint_box) */
void emit_boxed_fwd_param(Compiler *c, Scope *s, int pi, Buf *b);
void emit_member_box(Compiler *c, ClassInfo *sc, int i, const char *fld, Buf *b);   /* codegen_call_recv.c: member i's field text, boxed */
void emit_struct_member_by_key_text(Compiler *c, ClassInfo *sc, const char *rtxt, const char *ktxt, Buf *b);   /* codegen_call_recv.c */
void emit_struct_store_by_key_text(Compiler *c, int cid, const char *rtxt, const char *ktxt, const char *vtxt, Buf *b);   /* codegen_call_recv.c */
/* a super's block argument run for its effect: "(void)(x); " */
void emit_super_blockarg_effect(Compiler *c, int id, Buf *b);
/* What super id in s passes where its builtin arm gathers it (cplan_super_gathered), the arm reading its first nread
   arguments: an Array of it built and rooted into b, inside an open statement expression, then the block argument's
   effect (emit_super_blockarg_effect), which runs after the arguments, and CRuby's ArgumentError for a count the
   builtin cannot take; the Array's temp, -2 where the arm reads its arguments as written and a bare super's rest past
   them is counted with no Array, or -1 where nothing is gathered (the arm runs the block argument itself). */
int emit_super_gathered_args(Compiler *c, int id, Scope *s, int nread, Buf *b);
struct CplanExcArm;
int emit_exc_reopen_pick_head(Compiler *c, const struct CplanExcArm *xr, int xn, const char *cls_expr, Buf *b);
void emit_exc_reopen_arm(Compiler *c, int id, int mi, const char *self, Scope *super_from, int box, int read_bytes, Buf *b);
int class_has_subclass(Compiler *c, int ocid);
int exc_has_user_msg_override(Compiler *c);   /* call_plan.c */
int exc_has_user_inspect(Compiler *c);        /* call_plan.c */
int exc_has_nonstring_msg_override(Compiler *c);   /* call_plan.c */
int exc_has_nonstring_inspect_override(Compiler *c); /* call_plan.c */
int fi_fiber_stack_risk(Compiler *c);
const char *class_ruby_name(Compiler *c, int ci);
/* codegen_call.c: is arg of call id an object whose class has no #coerce? */
int num_arg_cannot_coerce(Compiler *c, int id, int arg);
int visible_cls_id(Compiler *c, int k);
int iof_skip_has(const char *skip, int k);
int visible_as_target(Compiler *c, int k, int target);
/* class_mixes_in, class_mixin_set, and mixin_set_has are declared in compiler.h. */
/* The call id of name on recv, typed as object class rt, dispatched on the class recv has at run time: 1 where only a
   subclass answers the name (cplan_subclass_dispatch); 0, with nothing written, where none does or it is dispatched so
   already */
int emit_subclass_dispatch(Compiler *c, int id, int recv, TyKind rt, const char *name, Buf *b);
int class_is_comparable(Compiler *c, int cid);
void emit_visible_cls_id(Compiler *c, int ci, const char *obj, const char *id, int masq, Buf *b);
int obj_default_name(Compiler *c, int ci, const char *obj, char *name, size_t nn, char *arg, size_t na);
void emit_obj_class_id(Compiler *c, int ci, const char *obj, Buf *b);
void emit_obj_class_value(Compiler *c, int ci, const char *obj, Buf *b);   /* the same, as an sp_Class */
/* Class#subclasses' entry for class k onto the PolyArray arr (codegen.c) */
void emit_subclass_push(Compiler *c, int k, const char *arr, const char *when, Buf *b);
/* Is class k a class builder's write (`K = Class.new(Base) { ... }`) whose
   presence a read asks? Class#subclasses lists it from the start of the
   write (sp_class_listed_N), while a read of K waits for the write's end
   (sp_class_present_N). */
int class_listed_at_builder(Compiler *c, int k);
/* Kernel#to_s or #inspect (want_inspect) of an object of program class cid,
   the builtin's own text whatever the program defines: #<Name:0x...>, and
   for inspect the default ivar walk (sp_obj_kernel_inspect). obj is the C
   expression of the object's pointer, typed as the class's (the address of
   a by-value one), evaluated once or twice. */
void emit_obj_kernel_text(Compiler *c, int cid, int want_inspect, const char *obj, Buf *b);
void emit_obj_default_inspect(Compiler *c, int cid, const char *p, Buf *b);
const char *emit_ctor_rt_arg(Compiler *c, int ci, const char *rtid, Buf *b);   /* a site class's constructor's leading argument */
/* The C id `(cls).cls_id` of the class value text cls, into out (n bytes):
   what a construction that holds a class value builds for (rtid), NULL
   for cls NULL */
const char *ctor_rt_id(const char *cls, char *out, size_t n);
int class_has_ctor(const ClassInfo *ci);   /* does the class get a sp_X_new (an object of it may exist) */
int anon_class_text(Compiler *c, int ci, const char *obj, const char *head, Buf *b);
char *nomethod_instance_head(int vis, const char *name);   /* the head anon_class_text takes; the caller frees it */
void emit_member_names(const ClassInfo *cls, Buf *b);   /* a Struct's or Data's member names, as a C array */
void emit_missing_operand(Compiler *c, int op, int t, Buf *b);
void emit_block_arg_operand(Compiler *c, int id, int fe, Buf *b);   /* the `&expr` ahead of a raise (codegen_call.c) */
void emit_raise_operands(Compiler *c, int m, int staged, int t0, Buf *b);
/* The statements that run the arguments of a call of an attr reader and raise CRuby's ArgumentError where they
   come to any: a `*` or `**` counts what it holds when the call runs. */
void emit_reader_argument_check(Compiler *c, int id, Buf *b);
int emit_reader_count_refusal(Compiler *c, int id, int cid, const char *name, int recv, TyKind rt, int argc, const int *argv, Buf *b);
void emit_operands_for_effect_isolated(Compiler *c, int recv, int argc, const int *argv, Buf *b);
int emit_attr_count_refusal(Compiler *c, int id, int recv, int argc, const int *argv, int takes, Buf *b);   /* call id of an attribute's reader (takes 0) or writer (1) written with another count: its operands (recv -1 where the caller has run it), then the ArgumentError. 0 where the count fits, or only the run tells it */
void emit_held_receiver_nomethod(Compiler *c, int id, const char *name, int send_sym, int tr, Buf *b);
int scope_def_line(Compiler *c, Scope *s);
const char *scope_def_file(Compiler *c, Scope *s);
int display_method_scope(Compiler *c, int site, int cid, int want_inspect, int *defcls);
/* The program's own Object#inspect (to_s unless inspect) that an object of
   program class k answers with, having none on its own chain: CRuby's lookup
   reaches a reopened Object ahead of Kernel. Called on the boxed object;
   -1 for none (or one the display arms cannot call: it yields or takes
   parameters). Asked at node site, the displayed value, or -1 for the
   display dispatcher (emit_display_overrides), which no call stands behind. */
int obj_root_display_scope(Compiler *c, int site, int k, int inspect);
/* obj_root_display_scope, also for a class below a builtin that answers the
   name first: the class's display goes past its own methods to Object's or
   to that builtin's, so only the boxed render gives it */
int obj_root_display_reached(Compiler *c, int site, int k, int inspect);
/* Does a builtin class between class k and Object define inspect (or to_s)
   itself? Struct, Data and Exception do: CRuby's lookup finds their method
   ahead of a reopened Object's. */
int display_builtin_owner_above(Compiler *c, int k, int inspect);
const char *obj_str_cname(Compiler *c, int site, int cid, int want_inspect);
int obj_str_undef(Compiler *c, int site, int cid, int want_inspect);
void emit_nomethod_raise(Compiler *c, int obj, int argc, const int *argv, const char *name, const char *dflt, const char *same, Buf *b);
void emit_nomethod_raise_boxed(Buf *b, const char *name, int tv, const char *dflt);
void emit_nomethod_raise_unless_nil(Compiler *c, int obj, const char *name, const char *dflt, const char *nil_ans, Buf *b);
int emit_delegate_undef_arm(Compiler *c, int id, int recv, int argc, const int *argv, Buf *b);
const char *obj_str_fn(Compiler *c, int site, int cid, int want_inspect);
const char *obj_str_blockarg(Compiler *c, int site, int cid, int want_inspect);
typedef enum { DISPLAY_TO_S, DISPLAY_INSPECT, DISPLAY_INTERP_PART } DisplayUse;
/* A held interpolation part returns one when the emitted value is a
   String handle. Generated record text and immediate displays yield bytes. */
int emit_obj_display(Compiler *c, int site, int cid, DisplayUse use, const char *recv, Buf *b);
/* The arms of the display (to_s) of the boxed value in C variable v, rooted,
   at interpolation part site: for each class whose to_s the plan answers
   there by another method than the run-time display calls
   (cplan_boxed_implied_arms), `if (v is one) _tR = its display String; else `.
   R, the temp the arms write (an sp_String * the caller declares), or 0
   where there is no arm; the caller ends the chain with the run-time
   display. An arm whose method answers no String sets the int temp
   _t<neutral>, as sp_interp_string does: that part leaves the String's
   encoding to the others. */
int emit_boxed_display_arms(Compiler *c, int site, const char *v, int neutral, Buf *b);
/* Does the display, to_s or inspect, at operand node site of an object held
   as class cid switch on the object's own class (the call plan's display
   arms, cplan_display_arms, where the object carries its class id)? */
int obj_display_varies(Compiler *c, int site, int cid, int want_inspect);
void emit_stmt(Compiler *c, int id, Buf *b, int indent);
#ifdef SP_EMIT_TRACE
/* The trace build's node marker (src/emit_trace.c): 'c' a call, 's' a statement, 'l' a method's last one. */
void emit_trace_node(Compiler *c, int id, int kind);
#endif
/* A require, as its value (codegen_stmt.c) */
void emit_load_call(Compiler *c, int id, Buf *b);
int ivar_slot_below(Compiler *c, int k, const char *nm);
void emit_file_feature(const NodeTable *nt, int f, Buf *b);
void emit_load_path_seed(Compiler *c, Buf *b);
void native_load_flag(const NodeTable *nt, int id, char *buf, size_t n);
void native_path_flag(const char *path, char *buf, size_t n);
/* The statements of parentheses v that run before `tail`, the node their
   value comes from (through nested parentheses: vp_one's answer), into b,
   in order (codegen_fold.c). */
void emit_stmts(Compiler *c, int id, Buf *b, int indent);
void emit_stmts_tail(Compiler *c, int id, Buf *b, int indent);
void emit_op_assign(Compiler *c, int id, Buf *b, int indent);
void emit_begin(Compiler *c, int id, Buf *b, int indent, const char *resultvar);
int  emit_array_mutate_stmt(Compiler *c, int id, Buf *b, int indent);
TyKind emit_range_step_array(Compiler *c, int id, Buf *b);
void emit_range_step_stride(Compiler *c, int argc, const int *argv, int as_float, Buf *b);
int  emit_iteration_stmt(Compiler *c, int id, Buf *b, int indent);
void emit_loop_body(Compiler *c, int body, Buf *b, int indent);
int  emit_loop_polls(Compiler *c, int body, Buf *b, int indent, int uncounted, int nest, int latch);
int  next_is_block_value(Compiler *c, int next);
/* subtree_reads_local is declared in node_table.h. */
int  emit_inline_call(Compiler *c, int id, Buf *b, int indent);
int  emit_inline_expr(Compiler *c, int id, Buf *b);
void emit_cond(Compiler *c, int id, Buf *b);
/* Is a value of type t (no by-value object's) a pointer whose NULL is nil, so its truth is `!= 0`: a condition's and
   `!`'s one list */
int cond_ty_null_is_nil(TyKind t);
void emit_fiber_new(Compiler *c, int id, Buf *b, int as_gen, int size_node);
void emit_kw_flag(Compiler *c, int node, Buf *out);
int emit_constructor_refusal(Compiler *c, int id, TyKind slot, Buf *b);
int  emit_vis_refusal(Compiler *c, int id, Buf *b);
int  method_vis_for_caller(Compiler *c, int id, int vcid, const char *vnm);
void emit_poly_vis_precheck(Compiler *c, int id, int tv, const char *stage, Buf *b);
/* The arguments of call id, which a raise refuses, evaluated in order as statements into ops, and the expression
   that lists them for NoMethodError#args into stage. 0, with nothing written, for a forwarded list. */
int  emit_call_args_stage(Compiler *c, int id, Buf *ops, Buf *stage);
/* emit_poly_vis_precheck of a setter, its value held in _t<tval>. */
void emit_setter_vis_precheck(Compiler *c, int id, int tv, TyKind at, int at_h, int tval, Buf *b);
void emit_setter_vis_precheck_splat(Compiler *c, int id, int tv, TyKind at, int at_h, int tval, int ta, Buf *b);
void emit_vis_raise_boxed(int vis, const char *vnm, int tv, Buf *b);
/* The per-class `case` arms that store `src` into each candidate class's
   `base` writer slot through the object pointer text `objp` (codegen_stmt.c).
   box_tv is the boxed receiver's temp (-1 for a typed one), src_tv src's;
   native_answer: a send's native arm stores the binding's answer in src.
   fresh: src is a new typed Array of kind at nothing else holds
   (masgn_el_fresh_array), which an arm whose parameter or field is the
   general Array takes lifted to one; such an arm sets the boxed temp
   _t<back_tv> (-1 for none) to what it stored. */
/* Does a dispatch over the classes of the writer `name` (a computed send's
   `x=` with one value) give the classes with an attr writer `base=` their
   field-write arms (emit_boxed_writer_arms_h)? base is written to wbase. The
   switch's user arms (and the plan's) leave out the classes where
   cplan_boxed_writer_attr_wins. ret is the call's result type, val_ty the
   value's: the result is the value, boxed or of the value's scalar kind. */
TyKind poly_arg_temp_ty(Compiler *c, const char *name, int pos_argc, int v);
int poly_writer_block_to_dispatch(Compiler *c, int id, const char *nm);
int poly_writer_attr_arms(Compiler *c, int id, const char *name, int argc, int pos_argc, int kwh,
                          int splat_a, TyKind ret, TyKind val_ty, int is_setter_val, const char **wbase);
/* empty_lit >= 0 names an empty `[]` / `{}` or bare Array.new / Hash.new
   (an_bare_empty_container): each attr arm whose field is a typed container
   builds it at the field's kind, stores it, and sets _t<src_tv> to it. */
void emit_boxed_writer_arms_h(Compiler *c, const char *base, const char *nm,
                              const char *objp, const char *src, TyKind at, int at_h, int vnode,
                              int box_tv, int src_tv, int native_answer, int fresh, int back_tv,
                              int attr_only, int empty_lit, Buf *b);
/* The default arm of such a switch: the NoMethodError of writer nm on the box recv, whose args hold src, a value of
   type at (at_h: a String's handle). */
void emit_boxed_writer_miss(Compiler *c, const char *nm, const char *recv, TyKind at, int at_h, const char *src, Buf *b);
/* is String value v held as its handle for those arms
   (a field of theirs holds it), -1 when not, else the field's sharing. */
int  boxed_writer_holds_handle(Compiler *c, const char *base, int v);
/* `s[k] op= v`, `s[k] ||= v` or `s[k] &&= v` on a String receiver as an
   expression (its value the stored or kept slot), 0 for any other */
int  emit_index_string_write_expr(Compiler *c, int id, Buf *b);
/* Capture the operator's answer in val_dst in value position, NULL for a statement. */
void emit_index_op_write(Compiler *c, int id, Buf *b, int indent, const char *val_dst);
void emit_index_and_or_write(Compiler *c, int id, Buf *b, int indent, int is_or);
void emit_boxed(Compiler *c, int node, Buf *b);
void emit_int_chr_enc(Compiler *c, int id, Buf *b, int enc, const char *r);
void emit_chown_id(Compiler *c, int node, Buf *b);
int emit_poly_concat_splat(Compiler *c, int t, int splat, Buf *b);   /* `*x` into the PolyArray _t<t> */
void emit_splat_args(Compiler *c, int t, int first, int argc, const int *argv, Buf *b);
void emit_recv_rooted(Compiler *c, int recv, int t, TyKind type, Buf *b);
int  push_recv_in_slot(Compiler *c, int recv, int argc, const int *argv, TyKind art);
void emit_rat_coerce(Compiler *c, int node, Buf *b);
void emit_rat_arith_operand(Compiler *c, int node, Buf *b);   /* codegen_call.c: a Rational arithmetic operand, nil the TypeError of coerce */
void emit_super(Compiler *c, int id, Buf *b);
int  emit_super_inline(Compiler *c, int id, Buf *b, int indent, int as_expr);
void emit_callee_block_arg(Compiler *c, int id, const Scope *m, Buf *b);
void emit_args_filled(Compiler *c, int callee_idx, int argsNode, const char *lead, Buf *out);
/* emit_args_filled over the arguments `argv[0..argc)`, a run of some call's
   arguments (`raise Cls, msg` passes Cls.new the message alone); `argsNode`
   is the node a refusal names, -1 for none. */
void emit_args_filled_argv(Compiler *c, int callee_idx, const int *argv, int argc, int argsNode,
                           const char *lead, Buf *out);
void kw_plan(Compiler *c, Scope *m, int kwh, KwPlan *P);
/* The keyword error a plan finds statically, in CRuby's order, into `msg`;
   0 when it finds none. */
int kw_plan_error(const KwPlan *P, char *msg, size_t n);
void emit_unreached_splat_count(Compiler *c, Scope *m, const int *argv, int argc, int pos_argc,
                                const KwPlan *P);
/* Every argument of a call run ahead of it, in source order, each `**`
   operand converted where it stands (codegen_fold.c): a call planned so
   (KwPlan.args_first) or whose keywords run ahead (kwh_runs_ahead). Only
   the positionals, the keywords' reads went unguarded against a `**` that
   rewrites them, and a nil value, skipped as if it were a raise, ran after
   the keywords, or never when their check raised. */
void emit_args_run(Compiler *c, const int *argv, int argc);
void emit_args_run_raising(Compiler *c, const int *argv, int argc);   /* ...and those that only may raise (arg_may_raise) */
int arg_may_raise(Compiler *c, int v);
/* Only computed keys need a temporary of their own. */
static inline int kw_operand_key(const NodeTable *nt, int elem) {
  int key = nt_ref(nt, elem, "key");
  return key >= 0 && nt_kind(nt, key) != NK_SymbolNode && nt_kind(nt, key) != NK_StringNode ? key : -1;
}
/* A positional list ending in a KeywordHashNode before &expr. The
   initializer can read the operands or the literal itself. */
void emit_kw_arg_first(Compiler *c, int elem, int snapshot);
/* Can evaluating the subtree change an Array or a Hash the program holds?
   A call can, and so can one the program does not write (the to_s of an
   interpolated object); a new value for a variable changes neither, nor
   does a builtin's read. */
int subtree_may_change_object(Compiler *c, int id);
/* Can evaluating this later operand change what an earlier spread holds?
   A `**` converted where it stands may run a to_hash of the program. */
int dispatch_operand_runs(Compiler *c, int node);
void emit_keyword_operands(Compiler *c, int kwh, int followed_by_block);
void emit_held_keyword_hash(Compiler *c, int id, int block);
void emit_args_run_before(Compiler *c, const int *argv, int argc, int block);
/* The bare temp an argument that ran first is held in, -1 when it is not one. */
int ran_first_temp_of(int node);
/* The temp an argument that ran first reads (arg_ran_first) from the
   `from`th override on, when `text` is its slot's rendering of it, the temp
   unconverted; -1 otherwise. */
int view_rendered_temp(int node, int from, const char *text, char *is_o);
/* Has the argument `node` run already, into the temp an override from
   the `from`th on names? */
int arg_ran_first(int node, int from);
/* The handle temp a shared String slot's argument took when it ran first
   (emit_arg_temp), -1 when there is none. */
int ran_first_handle(int node);
/* Substitute a direct temp without marking the operand as run. */
int view_substitute_temp(int node, int t);
/* Substitute the byte read of a handle without claiming the operand ran. */
int view_substitute_str_read(int node, int handle);
/* Bind node v to its value temp _t<t>, with th its handle's temp or -1
   (codegen_view.c) */
void ran_first_bind(int v, int t, int th);
/* Return the binding slot so the binder can record its root. */
int ran_first_bind_o(int v, int t, int th, int to);
void ran_first_bind_read(int v, int th);
int ran_first_read_handle(int node);
/* The temp the nil arm's head (emit_nil_target_head) ran operand `node`
   into, while the call it heads is emitted (Repr.head_held); -1 for any
   other node, or one the head ran for its effect alone (a nil). */
int head_held_temp(Compiler *c, int node);
/* That temp, when `text` (the operand as an arm rendered it) is the temp
   itself, unconverted: the arm reads it in place of a hold of its own. -1
   otherwise. */
int head_held_read(Compiler *c, int node, const char *text);
/* Is operand `node` one the head ran, boxed by a wrap of the head's temp
   (an immediate, or a pointer that temp roots, repr_box_form)? A hold of
   that box needs no root of its own. */
int head_held_box(Compiler *c, int node);
/* An operand an arm holds in a temp of its own ahead of what it runs next
   (its other operands, a box, its raise): `<ctype> _t<t> = <operand>;`
   and, when `root`, its root (sp_RbVal when `boxed` or ty is TY_POLY,
   else ty's C type), then `sep`, into b; t is the temp. An operand the nil arm's head
   ran (head_held_temp) is held by the head's temp already: read
   unconverted it is that temp, and nothing is written; boxed by a wrap of
   it (an immediate, a pointer the head's temp roots), the box is declared
   without a root of its own. Answers the temp the arm reads. */
int hold_operand(Compiler *c, int node, TyKind ty, int boxed, int t, int root, const char *sep, Buf *b);
/* `recv.equal?(arg)` as the builtin identity, whatever the program
   defines: both operands boxed, the receiver first, sp_poly_equal */
void emit_value_identity(Compiler *c, int recv, int arg, Buf *b);
/* The hold of String `node` that a slot or a container keeps, as its
   handle: `sp_String *_t<t> = <handle>;` and, when `root`, its
   root, into b. The bytes are taken where the hold is read (sp_strbuf_read), so
   an operand that runs between the hold and the read and changes the
   String in place is seen, and one that rebinds the slot is not. */
void hold_string_handle_decl(Compiler *c, int node, int t, int root, Buf *b);
/* hold_string_handle_decl of `node` into a new rooted temp, then bound:
   its handle reads are the temp and its value reads sp_strbuf_read of it. The
   binding's mark, for view_unbind; -1, writing nothing, when the override
   table is full. */
int hold_string_handle(Compiler *c, int node, Buf *b);
/* hold_operand as a statement of its own in g_pre, at the current indent. */
int hold_operand_pre(Compiler *c, int node, TyKind ty, int boxed, int t, int root);
/* hold_operand_pre using the node's Repr directly (preserving RK_OPT / RK_BOXED). */
int hold_operand_pre_repr(Compiler *c, int node, Repr r, int t, int root);
/* hold_operand_pre_repr and bind the temp to `node` (optional for RK_OPT). */
int hold_and_bind_pre(Compiler *c, int node, int root);
/* Parameter dependencies or observable effects require ordered bindings. */
int call_defaults_ordered(Compiler *c, Scope *m, const ArgLayout *L);
int emit_splat_gather(Compiler *c, Scope *m, const int *argv, const ArgLayout *L);
/* Does parameter i take the argument written at index i ahead of the first
   splat, however long the splats run? */
int gather_lead_placed(Compiler *c, Scope *m, const int *argv, int argc, int i);
void emit_gather_arity_check(Compiler *c, Scope *m, int ct);
void emit_gathered_param(Compiler *c, Scope *m, int i, int ct, Buf *out);
/* The parameter of s a bare super in s hands pm's parameter j, or -1. */
int zsuper_param_source(Compiler *c, Scope *s, Scope *pm, int j);
int gathered_param_index(Compiler *c, Scope *m, int i, const char *len, char *idx, size_t cap,
                         int *npost_out);
int emit_handle_var_ref(Compiler *c, int a, Buf *b);
/* An inlined call owns its match frame. If an argument can write the
   caller's match registers, push the frame after the arguments run. */
typedef struct { int tag, block, deferred, block_fwd; } InlineMatchFrame;   /* block_fwd: the literal block came through `&b` */
void emit_inline_bind_params(Compiler *c, Scope *m, int id, const int *argv, int argc,
                             const ArgLayout *L, InlineMatchFrame frame, int saved_nren,
                             int din, Buf *b, const InlineBlockCtx *caller_bc);
/* A splat operand whose static type is nil or a scalar: Ruby spreads nil to
   nothing and any of the others to itself. */
int splat_operand_is_scalar(TyKind t);
/* A keyword key the callee has no parameter for: emits the ArgumentError and
   returns 1. Shared by emit_args_filled and the INLINE parameter binding, which
   walks parameters looking for keys and so could not see an unclaimed one
   (#4419). */
int emit_call_arity_check(Compiler *c, Scope *m, int argc, const int *argv);
/* The arity ArgumentError, in CRuby's words, for every binder (codegen_util.c):
   the expected range (max < 0 for no upper bound), the whole message, the
   callee's "; required keyword(s): ..." suffix, and the run-time raise and
   check of a count only the run time knows (sp_raise_arity). */
void arity_expected(char *out, size_t n, int min, int max);
void arity_message(char *out, size_t n, int given, int min, int max, const char *kw);
void arity_kw_suffix(const Compiler *c, int params, char *out, size_t n);
void scope_arity_kw_suffix(Compiler *c, const Scope *m, char *out, size_t n);
void emit_arity_raise(Buf *b, const char *given, int min, int max, const char *kw);
/* Does an instantiated class answer #to_a through sp_obj_to_a_fn? */
int obj_to_a_any(Compiler *c, int host, int op);
int obj_each_elems_text(Compiler *c, int cid, const char *v, char *out, size_t cap);   /* cid's #each walk, boxed */
int enum_hook_skips(Compiler *c, int cid);   /* no arm for cid in the element hooks (sp_obj_to_a, sp_obj_each_a, sp_obj_each_gen) */
void emit_arity_check(Buf *b, const char *given, int min, int max, const char *kw);
/* scope_refuses_keywords is declared in compiler.h. */
int scope_missing_kw_message(Compiler *c, const Scope *m, char *out, size_t n);
void buf_kw_key(Buf *b, const char *kn, size_t len, int is_sym);
/* True when `m`'s `**kwrest` takes a key of any class (TY_POLY_POLY_HASH):
   some call may bring it one that is no Symbol (bind_call_params). */
int kwrest_any_key(Compiler *c, const Scope *m);
/* Collect a call's keywords no declared keyword parameter takes into a fresh
   temp of the hash `m`'s `**kwrest` is (sp_SymPolyHash, or sp_PolyPolyHash
   when kwrest_any_key); returns the temp id. */
int emit_kwrest_collect(Compiler *c, Scope *m, int kwh, int ds_hash_tmp, TyKind ds_hash_type, int argsNode);
char *emit_kw_left_text(Compiler *c);
void emit_kw_left_out(Compiler *c, Scope *m, int any, int dst, Buf *b);
/* The `unknown keyword` raise for a call's keyword hash, the last of its
   arguments `argv`, into `m`, once those have run (emit_call_arity_check). */
int emit_unknown_kwarg_raise(Compiler *c, Scope *m, const int *argv, int argc);
/* The argument of a String append (`<<` / `concat`), rendered for the append.
   An Integer -- typed OR boxed -- is a CODEPOINT, not its decimal digits. Shared
   because the rule was written twice and the second copy only had the typed half
   (#4425). */
void emit_str_append_arg(Compiler *c, int arg, const char *rtext, Buf *b);
/* The bytes are consumed by this append before another operand runs. */
void emit_str_append_arg_immediate(Compiler *c, int arg, const char *rtext, Buf *b);
void emit_str_force_encoding(Compiler *c, const char *name, const char *r, const int *argv, int argc, Buf *b);
/* Emit a hash key, unboxing a poly value to the typed-hash's key type. */
void emit_hash_key(Compiler *c, int key, TyKind kt, Buf *b);
/* The ENV name check's text around a key desugar_env_enum marked. */
const char *env_key_open(const NodeTable *nt, int n);
const char *env_key_close(const NodeTable *nt, int n);
int hash_bigint_key(Compiler *c, int key, TyKind kt);
int hash_key_misses(Compiler *c, int key, TyKind kt);
int hash_key_foreign(Compiler *c, int key, TyKind kt);
int hash_okey_miss(Compiler *c, int key, TyKind kt);
int hash_okey_form(Compiler *c, int key, TyKind kt);
const char *hash_key_ctype(Compiler *c, int key, TyKind kt);
const char *hash_okey_sfx(Compiler *c, int key, TyKind kt);
void emit_hash_key_o(Compiler *c, int key, TyKind kt, Buf *b);
int hash_opw_okey(Compiler *c, int key, TyKind rt);
void emit_opw_okey_read(const char *t, Buf *b);
int hash_nil_key_stored(Compiler *c, int key, TyKind kt);
int num_has_to_str(TyKind t);   /* a Rational or a Complex the program gives a to_str */
/* conv_cls_name_of of a node's settled kind, or the class of an unsettled `[]` / `{}` / `Array.new` / `Hash.new`;
   NULL for a boxed or unsettled value */
const char *conv_cls_name_of_node(Compiler *c, int node);
/* Refuse, at operand op, an object of class cid whose chain has no #to_ary / #to_hash (conv) but the roots' (a top-level
   def's, a reopened Object's), which a direct container conversion cannot call: 1 when refused */
int refuse_root_container_conv(Compiler *c, int op, int cid, const char *conv);
TyKind obj_container_conv(Compiler *c, int op, TyKind t, const char *conv, int *def);   /* the call plan answers it at the call op is passed to */
void emit_obj_container_conv(Compiler *c, int node, int def, const char *conv, Buf *b);   /* the compiled #to_ary / #to_hash of the defining class on the operand */
void emit_ary_conv_checked(Compiler *c, int op, TyKind ak, int call, int def, int zip, Buf *b);
void emit_call_in_frame(Compiler *c, int id, Buf *b);
void emit_conv_call(Compiler *c, int mi, const char *self, int root, Buf *b);
void emit_str_pattern_expr(Compiler *c, int node, Buf *b);
void emit_str_split_limit(Compiler *c, const char *r, int sep, int lim, Buf *b);
int emit_str_split_boxed(Compiler *c, int id, int recv, int argc, const int *argv, const char *r, Buf *b);
void emit_boxed_text(Compiler *c, TyKind t, const char *expr, Buf *b);
int masgn_part_jumps(const NodeTable *nt, int id);
int overridden_below(Compiler *c, int id, int mi, const char *nm);   /* (codegen_util.c) */
void emit_boxed_repr(Compiler *c, Repr source, const char *expr, Buf *b);
/* The test that boxed value _t<tv> has a freeze of its own ahead of a reopened Object#freeze: the runtime's
   sp_poly_freeze_own_p, or an object of a program class under Module (codegen_poly_plan.c) */
void emit_freeze_own_test(Compiler *c, int tv, Buf *b);
/* The new Array of kind t `node` builds (repr_array_box_lift's kinds), as the
   general Array; a nil (`s&.bytes`) stays NULL. */
void emit_array_lifted(Compiler *c, int node, TyKind t, Buf *b);
/* ...of the typed Array of kind t the plain text src (a temp) holds */
void emit_array_lifted_text(TyKind t, const char *src, Buf *b);
/* the form --repr-check records when emit_boxed_text boxes a kind t (RF_*) */
int emit_boxed_text_form(Compiler *c, TyKind t);
/* emit_boxed_text, but a whole Integer or Float array element read boxes
   through its oint (_oget), so a nil element boxes as nil */
void emit_boxed_elem_read(Compiler *c, TyKind et, const char *src, Buf *b);
/* The selected receiver type determines both storage and rooting.
   TY_POLY requests a boxed receiver. Close with "; })" when this opens. */
int hold_recv_open(Compiler *c, int recv, TyKind type, Buf *b, Buf *rb);
int emit_yielder_call(Compiler *c, int id, int value, Buf *b);
int emit_iter_bind_rest(Compiler *c, int block, int np, TyKind elem_t, const char *elem_src, Buf *b, int indent);
/* Does an ivar store on class cid require a runtime frozen check (either cid
   or a descendant has freeze_observed, and cid is not a value-type class)?
   When has_descendants is non-NULL, sets *has_descendants to whether cid has
   any proper descendant. */
int class_ivar_needs_frozen_check(Compiler *c, int cid, int *has_descendants);
void emit_frozen_obj_guard(Compiler *c, int cid, const char *selfexpr, Buf *b);
int emit_write_pre(Compiler *c, int id, NodeKind k, Buf *b);
void emit_attr_store_value(Compiler *c, int id, const HolderRef *h, int owner, int receiver,
                           const char *self, int argc, const int *argv, Buf *b);
int emit_attr_writer_splat_store(Compiler *c, int id, const HolderRef *h, int owner, int rc,
                                 int receiver, const char *self, int arg, Buf *b);
void hold_write_operand(Compiler *c, int v, TyKind slot, Buf *b);
void emit_attr_store_pre(Compiler *c, int cid, const char *self, int v, TyKind slot, int root, Buf *b);
int emit_class_write_guard(Compiler *c, int cid, Buf *b);
void emit_frozen_class_guard(Compiler *c, int cid, Buf *b);
int program_freezes_class(Compiler *c);
/* ty_nullable_builtin_id, ty_null_is_nil, ty_box_fn, ty_box_nil_fn,
   poly_rhs_unbox_fn, poly_sink_unbox_fn, token_unbox_fmt are declared in types.h. */
void ty_traits_dump(Compiler *c);
int ty_traits_check(Compiler *c);
/* A node of such a type may hold NULL: not a literal, not self. */
int node_may_be_null_nil(Compiler *c, int node);
int nil_class_test_asks(Compiler *c, const char *cn, int mod, int exact);
int class_test_null_nil(Compiler *c, int node, TyKind t);
/* `fn(recv)` with recv evaluated once, answering nil_c for a NULL recv. */
void emit_null_guarded_call(Compiler *c, int recv, TyKind rt, const char *fn, const char *nil_c, Buf *b);
void emit_unbox_text(Compiler *c, TyKind t, const char *expr, Buf *b);
void emit_unbox_repr(Compiler *c, Repr dest, const char *expr, Buf *b);
/* emit_unbox_text, but a nil-tagged poly lands on the slot's own nil (an int?
   or float? oint's nil flag) instead of the zero payload under the tag
   (#3412). */
void emit_unbox_nilable_text(Compiler *c, TyKind t, const char *expr, Buf *b);
void emit_unbox_nilable_repr(Compiler *c, Repr dest, const char *expr, Buf *b);
void emit_local_orw(Compiler *c, int id, int value_form, int indent, Buf *b);
void emit_global_orw(Compiler *c, int id, int value_form, Buf *b);
void emit_cvar_orw(Compiler *c, int id, int value_form, Buf *b);
/* niltest is the optional slot's nil flag or the field's nil bit.
   A field also carries its class, index and prefix for the bit update.
   The frozen guard belongs to this store alone, never to a nested RHS. */
void emit_slot_orw_value(Compiler *c, Repr slot, const char *ref, int v, int is_or, int value_form,
                         const char *niltest, int cid, int iv, const char *pfx, const char *mark, const char *frozen, int is_cvar, Buf *b);
void emit_ivar_orw(Compiler *c, int id, int value_form, Buf *b);
void emit_attr_orw_value(Compiler *c, const HolderRef *h, const char *recv, const char *pfx,
                         const char *ref, int v, int is_or, const char *mark, Buf *b);
int emit_empty_literal_as(Compiler *c, int v, TyKind slot, Buf *b);
void emit_attr_logical_write(Compiler *c, int id, int is_or, int want_value, Buf *b);
/* Wrap a boxed expression in the --rbs seed assertion (a no-op macro without
   -DSP_RBS_CHECK) before it narrows into a seeded slot. */
void emit_array_store_value(Compiler *c, TyKind slot, int v, Buf *b);
void emit_rbs_checked_text(Compiler *c, TyKind slot, const char *slotname,
                           const char *expr, Buf *b);
void emit_rbs_checked_text_nil(Compiler *c, TyKind slot, const char *slotname,
                               const char *expr, int nil_ok, Buf *b);
void emit_boxed_param_arg(Compiler *c, const LocalVar *p, Repr param, const char *pname, const char *boxed, Buf *out);
int emit_boxed_param_root(Compiler *c, LocalVar *lv, const char *name, Buf *pb);
void emit_proc_literal(Compiler *c, int create, Buf *b);
const char *proc_rest_name(Compiler *c, int create);
int proc_post_count(Compiler *c, int create);
int proc_opt_count(Compiler *c, int create);
int proc_has_rest(Compiler *c, int create);
void emit_hash_pairs_expr(Compiler *c, int recv, TyKind rt, const char *hn, Buf *b);
void emit_hash_pairs_head_expr(Compiler *c, int recv, TyKind rt, const char *hn, const char *lim, Buf *b);
void emit_hash_val_box_text(Compiler *c, TyKind rt, const char *h, const char *k, Buf *b);
void emit_hash_entry_copy(TyKind rt, int vn, int to, int from, int tk, Buf *b);
void emit_hash_new_with_default(Compiler *c, TyKind ht, int d, Buf *b);
int emit_hash_walk_begin(TyKind rt, int th, int ti, Buf *b, int indent);
void emit_hash_walk_end(int mark, Buf *b, int indent);
void emit_hash_key_boxed(Compiler *c, TyKind kt, const char *key, Buf *b);
/* Push the boxed key of entry _t<ti> of hash _t<th> onto _t<dest>. */
void emit_push_hash_key(Compiler *c, TyKind rt, int dest, int th, int ti, Buf *b);
int is_empty_array_lit(const NodeTable *nt, int id);
int proc_slot_via_poly(Compiler *c, TyKind t);
int cell_is_typed_ptr(Compiler *c, LocalVar *lv);
int ivar_assigned_in_initialize(Compiler *c, int k, const char *ivn);
int recv_may_be_sentinel(Compiler *c, int node);
/* 1 iff node n is a Bignum pointer that can be NULL, a nil. */
int bigint_node_may_nil(Compiler *c, int n);
int emit_nil_object_own(Compiler *c, int id, Buf *b);
int emit_nullable_scalar_nil_only(Compiler *c, int id, Buf *b);
int emit_nil_object_match(Compiler *c, int id, Buf *b);
void emit_sg_activate(Compiler *c, int node, int recv, Buf *b, int indent);
int sg_activates_ci(Compiler *c, int node);
void emit_sg_recv(Compiler *c, int at, int recv, Buf *b);
void emit_sg_mark(Compiler *c, int ci, int at, int recv, Buf *b);
int sg_def_bits(Compiler *c, int ci);
int sg_self_family(Compiler *c, int ci);   /* do objects of a class of ci's hierarchy take accessors of their own (ClassInfo.sg_self)? */
/* The condition that a statement giving the object `obj` (a C expression), of singleton class k, a method `name` of its
   own has run; 0, with nothing written, where the object's class id alone tells */
int emit_sg_name_run(Compiler *c, int k, const char *name, const char *obj, Buf *b);
int emit_sg_vcall_check(Compiler *c, int id, Buf *b);
int sg_body_guards(Compiler *c, const Scope *s);
void emit_sg_not_yet(Compiler *c, const Scope *s, const char *self, Buf *b);
void emit_sg_frozen_check(Compiler *c, int ci, int at, int recv, Buf *b);
int subtree_has_param_named_pub(const Compiler *c, int id, const char *nm);
const char *past_open_parens(const char *s);
int text_diverges(const char *txt);
int inlined_local_needs_volatile(Compiler *c, LocalVar *lv);
void emit_inlined_local_decl(Compiler *c, LocalVar *lv, const char *rn, Buf *b, int din);
/* A parameter a closure captures is a heap cell: the `lv_<uniq>` a call
   binds an argument to, for a later default to read, gets that cell too. */
void emit_pd_cell_alias_into(Compiler *c, LocalVar *plv, const char *uniq, Buf *b, int indent);
InlineMatchFrame emit_inlined_locals(Compiler *c, Scope *m, int tag, Buf *b, int din,
                                     int blk, int blk_fwd, const int *argv, int argc);
void emit_quantifier_test(const char *name, const char *test, int tc, Buf *b);
void emit_quantifier_answer(const char *name, int tc, Buf *b);
void emit_inline_match_frame(Compiler *c, Scope *m, InlineMatchFrame frame, Buf *b, int din);
/* The `$~` frame of the spliced method literal block `blk` was passed to, as
   its tag + 1 (0: the method has none, so the block already runs in its
   caller's registers) */
int inline_block_re_frame(int blk);
int subtree_touches_match_regs(Compiler *c, int id);
int block_may_set_match(Compiler *c, int block);
int subtree_reads_match_regs(Compiler *c, int id);
int scope_is_quantifier_body(Compiler *c, const Scope *m);
const char *pattern_eqq_fn(void);
int scope_match_is_callers(const Compiler *c, const Scope *m);   /* a Method's wrapper of a builtin, whose matches are its caller's `$~` */
int args_perform_match(Compiler *c, const int *argv, int argc);
int ensure_region_has_retval(void);
void emit_retf_return(int eid, int has_retval, Buf *b);
void emit_main_exit(Buf *b);
/* The assignment target for an inlined method's parameter, spelled by the same
   rule that declared it (a cell-promoted one is `(*_cell_x)`). See codegen.c. */
int emit_inlined_param_target(Compiler *c, Scope *m, const char *pname,
                              const char *rn, Buf *b);
void emit_inlined_rbs_box_check(Compiler *c, Scope *m, const char *pname,
                                const char *rn, int din, Buf *b);
/* A Proc local held in a cell or a capture field: its raw int slot as the
   target, opening the `(sp_int)(uintptr_t)(` re-encoding (codegen_stmt.c). */
int emit_proc_cell_lvalue(Compiler *c, int scope_node, const char *nm, Buf *b);
const char *cell_scan_fn(TyKind t);
const char *cell_scan_fn_h(TyKind t, int handle);
const char *cell_value_struct_empty(TyKind t);
const char *cell_value_struct_scan(TyKind t);
void emit_cell_elem_type(Compiler *c, LocalVar *lv, Buf *b);
typedef struct { const char *st; NameSet *names; NameSet caps; char capst[32]; size_t at; Buf *pre; int indent; Buf hoist; } EnvBind;
void env_bind_begin(Compiler *c, Scope *dm, int dflt, Buf *out, EnvBind *sv);   /* the opening of a default spelled in a define_method method's environment */
void env_bind_end(Buf *out, EnvBind *sv);
void emit_env_store(Compiler *c, int id, Buf *b, int indent);   /* a define_method block's environment, stored where its definer runs */
void emit_proc_call_args(Compiler *c, int call, int argc, const int *argv, Buf *b, int force_poly);
/* the rooted holder of a by-value struct's box handed to a Proc, and the box
   written through it (codegen_call.c) */
int proc_arg_box_hold(Compiler *c, TyKind at, Buf *decl, int indent);
void emit_proc_arg_boxed_h(Compiler *c, TyKind at, int at_h, const char *tn, int hold, Buf *b);   /* at_h: a String is the handle */
void emit_proc_arg_boxed(Compiler *c, TyKind at, const char *tn, int hold, Buf *b);
int call_args_need_spread(const NodeTable *nt, const int *argv, int argc);
int emit_spread_args(Compiler *c, const int *argv, int argc);
int emit_spread_args_kw(Compiler *c, const int *argv, int argc, char *kwpos, size_t kwsz);
int emit_spread_args_into(Compiler *c, const int *argv, int argc, const char *kwflag, int none);
void emit_lowered_yield(Compiler *c, int id, Buf *b);
void emit_proc_yield(Compiler *c, const char *ref, int yargc, const int *yargv, Buf *b);
/* Unbox the boxed proc result (_sp_proc_poly_ret) to a call's inferred type. */
void emit_proc_ret_unbox(Compiler *c, TyKind rty, Buf *b);
void emit_case_expr(Compiler *c, int id, Buf *b);


/* ---- cross-part function declarations (generated by the split) ---- */
/* buf_putn / buf_puts / buf_printf are declared earlier (next to Buf),
   so the inline emit_indent can use buf_puts. */
/* Map Prism regex flag bits (nt_regexp_opts: NT_RE_IGNORE_CASE, NT_RE_EXTENDED,
   NT_RE_MULTI_LINE) to the engine's RE_FLAG_* (IGNORECASE=1, MULTILINE=2, DOTALL=4, EXTENDED=8); Ruby's
   /m means dot-matches-newline -> MULTILINE|DOTALL = 6. */
/* Find or add a RegularExpressionNode literal; returns its table index, or
   -1 if the node isn't a static regex literal. */
int re_lit_index(Compiler *c, int nid);
const char *re_pat_name(int i);   /* the C name of regex table entry i */
int re_lit_node(Compiler *c, int nid);
/* Codegen's whole-program lookups, built once and rebuilt when the node or
   scope count changes (#4966). cg_scope_nodes: the node ids whose nscope is
   `si`, ascending. cg_block_owner: the lowest node whose "block" ref is
   `blk`, or -1. A name-keyed int memo for answers fixed by the node table. */
const int *cg_scope_nodes(Compiler *c, int si, int *n);
int cg_block_owner(Compiler *c, int blk);
typedef struct CgMemoEnt CgMemoEnt;
typedef struct {
  CgMemoEnt **tab; const NodeTable *nt; int count; int nscopes;
  int (*touches)(Compiler *c, int id);   /* can an appended node change an answer? */
} CgMemo;
int cg_memo_get(Compiler *c, CgMemo *m, const char *key, int tag, int *val);
void cg_memo_put(CgMemo *m, const char *key, int tag, int val);
/* The unescaped source of a regex literal or a constant bound to one (for
   capture detection). Returns NULL when nid is not a resolvable regex. */
const char *re_lit_src(Compiler *c, int nid);
void emit_interp(Compiler *c, int id, Buf *b);
int emit_interp_append(Compiler *c, int id, const char *open, const char *open_n, Buf *b, int indent);
int emit_regex_pat_to_buf(Compiler *c, int nid, Buf *b);
int nameset_has(NameSet *s, const char *nm);
static inline int cg_is_captured(const char *nm) {
  return g_cg.fn.cap_struct && g_cg.fn.cap_names && nm && nameset_has(g_cg.fn.cap_names, nm);
}
int builtin_display_any(Compiler *c);
/* Write the test that the boxed v is of a builtin class that reaches Object's method mi of the name, no builtin's
   method being ahead of it; 0, writing nothing, where the classes are too many to list. */
int emit_root_builtin_test(Compiler *c, const char *name, int mi, const char *v, Buf *b);
int builtin_display_has_to_s(Compiler *c, const char *cls);
int builtin_display_has(Compiler *c, const char *cls, int inspect);
/* does pp print a record of class cid by its layout, not by the class's
   own #inspect; does a pp print through sp_pp_inspect (codegen.c) */
int record_pp_skips_inspect(Compiler *c, int site, int cid);
int pp_prints_by_rt(Compiler *c);
/* does sp_obj_inspect_sw call class cid's own #inspect (codegen.c) */
int obj_arm_calls_own_inspect(Compiler *c, int cid);
/* a pp that prints through sp_pp_inspect (codegen_stmt.c) */
int pp_leaves_own_inspect(Compiler *c, const char *name);
void emit_param_cell_publish(Compiler *c, int blk, const char *pname, Buf *b, int indent);
void emit_param_cell_fresh(Compiler *c, int blk, const char *pname, Buf *b, int indent);
void emit_symbol_bind_cell_fresh(Compiler *c, LocalVar *lv, const char *name, Buf *b, int indent);
void nameset_add(NameSet *s, const char *nm);
/* Emit the C lvalue for local `name` in the current emission context: a
   captured var inside a proc body -> the cell in _cap; a cell local in its
   enclosing scope -> `(*_cell_x)`; otherwise the plain `lv_x`. Reads and
   writes share this (a cell deref is a valid lvalue). */
void emit_local_ref(Compiler *c, int scope_node, const char *name, Buf *b);
void emit_scope_local_ref(Compiler *c, Scope *s, const char *name, Buf *b);
void emit_typed_elem_value(Compiler *c, int node, TyKind rt, Buf *b);
void emit_typed_elem_hold(Compiler *c, int node, TyKind rt, const char *text, Buf *b);
int emit_typed_elem_coerce(Compiler *c, int node, TyKind rt, const char *what, Buf *b);
void emit_held_boxed_text(Compiler *c, TyKind held, const char *text, Buf *b);
int hash_int_vals_nil(Compiler *c, int recv, TyKind rt);
const char *array_push_sfx(const char *k, const char *sfx);
void emit_elem_entry(Buf *b, int hash, TyKind rt, const char *cname, const char *op, const char *nil_sfx);
void emit_array_entry(Buf *b, const char *k, const char *op);
void emit_hash_entry(Buf *b, TyKind hrt, const char *op);
void emit_kind_push(Compiler *c, Buf *b, const char *k, int t, const char *text);
void emit_array_push_call(Buf *b, ArrayPushPlan p, const char *recv, const char *value);
typedef struct {
  const char *recv_bytes;
  const char *recv_handle;
  const char *arr_cname;
  const char *hash_cname;
  const char *args[2];
} BopPlainArgs;
void bop_emit_plain_template(const BuiltinOp *row, const BopPlainArgs *a,
                             int want_handle, Buf *b);
void bop_emit_zero_template(const BuiltinOp *row, const char *recv_bytes,
                            const char *recv_handle, int want_handle, Buf *b);
void emit_array_push_arg(Compiler *c, Buf *b, TyKind rt, const char *recv, int arg);
int typed_elem_hold_may_make(Compiler *c, int node, TyKind rt);
int typed_elem_read_raw(TyKind rt, int id);
int typed_elem_read_open(TyKind rt, int id, Buf *b);
void typed_elem_getf(char *out, size_t n, TyKind rt, const char *k, const char *argfmt, ...) __attribute__((format(printf, 5, 6)));
void emit_block_locals_reset(Compiler *c, int blk, Buf *b, int indent);
const char *resolve_class_alias(Compiler *c, const char *cname);
const char *resolve_class_alias_chain(Compiler *c, const char *cname);
/* Emit `sp_Proc *` reference to the synthetic __yblk__ param of a lowered
   self-recursive yield method.  If we are inside an inner proc literal that
   captures __yblk__ via a cell, cast back from the sp_int cell slot. */
void emit_yblk_ref(Buf *b);
/* Emit the lead of a tail value: `return ` or `<result> = `. */
void emit_tail_lead(Buf *b);
const char *rename_local(const char *nm);
/* A shim shadow's name, by value so a format takes it as `%s` (sb_held_shadow_cname) */
typedef struct { char s[24]; } ShimShadow;
ShimShadow sb_held_shadow_cname(int tH);
/* `unsupported` never returns: it longjmps to the codegen driver's per-unit
   recovery (see g_unsup_recover) when one is armed, else exits. Marked noreturn so every caller's
   "this construct is unsupported" guard correctly treats the code after it as
   unreachable. */
/* collect_mode is declared in compiler.h. */
int collect_emit_anyway(void);     /* 1 under SP_COLLECT_ERRORS: emit the rest, exit 0 */
int emit_types_on(void);           /* 1 under --emit-types */
int refusals_go_on(void);          /* 1: a check that can go on past a refusal (the seal's) does */
/* What codegen decided at a node (--emit-types only, #4522). A call is
   ND_DIRECT (one statically bound C call or an inline builtin), ND_SWITCH
   (a switch over the classes or tags the receiver can hold) or ND_BOXED
   (a runtime helper over the boxed value, or an unresolved call); a block
   is ND_BLOCK_PROC when it became a function of its own (a proc, a fiber
   or thread body), else it was spliced in place. */
enum { ND_NONE = 0, ND_DIRECT, ND_SWITCH, ND_BOXED, ND_BLOCK_PROC };
typedef struct {
  unsigned char *decide;
  int decide_cap;
  char **target;
  int target_cap;
  int call_id;
} CgNdState;
extern CgNdState g_nd;
void nd_stamp(int id, int kind);
/* --warn-boxed-builtin: note call id if it reaches a builtin on a boxed receiver (codegen.c) */
void bb_note_call(Compiler *c, int id);
void nd_callee(Compiler *c, int id, int mi, int owner_ci, int add);
/* --plan-check: a user-method binding codegen made at node id (nd_callee
   reports every one; the splices and super, which stamp nothing for
   --emit-types, call it directly), and the end-of-compile report comparing
   them with inference's (codegen_util.c) */
void ucall_observe(Compiler *c, int id, int mi, int owner_ci, int add);
/* While the depth is above 0, ucall_observe stamps each observation as an
   arm of a switch (add): a call emitted as a choice between nil's method
   and the receiver's (emit_nil_program_call) */
void ucall_arm_push(void);
void ucall_arm_pop(void);
void ucall_report(Compiler *c);
/* --plan-check: codegen emitted the call node id (whatever it bound) */
void ucall_emitted(int id);
/* --plan-check: save/rollback non-probe ucall_emitted marks across EmitUnitState unwinds */
int ucall_emitted_mark(void);
void ucall_emitted_rollback(int mark);
/* --plan-check: codegen emitted the visibility refusal for node id */
void ucall_refused(int id);
/* how deep emit_inline_call_x is in spliced bodies (codegen_iter.c) */
int inline_splice_depth(void);
/* the call whose body emit_inline_call_x splices innermost, or -1 */
int inline_splice_call(void);
int inline_splice_call_past_dtb(Compiler *c);   /* the innermost spliced call that is no `__dtb ` helper's */
void inline_splice_depth_reset(int d);
/* Refusal/diagnostic state and helpers live in Layer 1 (sp_diag.h). */
void codegen_util_init_refuse_hooks(void);
int time_parse_refusal(Compiler *c, int id, char *msg, size_t cap);
int emit_stmt_or_defer(Compiler *c, int st, Buf *b, int indent);
/* Does mixin call id read, as its argument, a module a header may not have
   made yet (its read asks the class's presence flag)? (codegen_stmt.c) */
int mixin_reads_maybe_absent(Compiler *c, int id);
/* The compiled conversion method a statically-typed user object reaches at a
   typed slot (CRuby's implicit conversion protocol), or -1: `conv` is "to_str"
   or "to_int" and `want` the slot's type, which the method's declared return
   must be. *def_out receives the defining class. Shared by the emitter and the
   native-argument check so both agree on which objects may cross. The call
   plan answers it (cplan_implied_target) at the call the operand op is
   passed to (ic_operand_host). */
/* a copy hook that takes `*` alone, and the Array it is handed the original in */
int init_copy_takes_star(const Scope *m);
void init_copy_star_arg(const char *boxed, char *out, size_t n);
int data_with_by_class(Compiler *c, int k);
void emit_arysub_copy_freeze(Compiler *c, int cid, const char *cond, const char *o, const char *d, Buf *b);
int emit_exc_copy_with_hooks(Compiler *c, int id, int recv, int clone, int freeze, Buf *b);
int clone_freeze_literal(const NodeTable *nt, int id, int *freeze);
int obj_conv_method(Compiler *c, int op, TyKind t, const char *conv, TyKind want, int *def_out);
int obj_tree_has_to_str(Compiler *c, int node, TyKind t);
int pattern_is_str_obj(Compiler *c, int node);
/* A String comparison's operand: the shape test both the type rules and the
   arms ask, the conversion emitted on a spilled temp, and the prologue the
   arms share. See codegen.c. */
int str_cmp_conv_shape(Compiler *c, int node);
int str_cmp_bound_foreign(Compiler *c, int n);
/* Invoke the copy hook. freeze is -1 when omitted, mode is the boxed clone mode if known at runtime. */
int super_passes_copy_original(Compiler *c, int id, const char *param);  /* (analyze_desugar.c) */
int ctor_args_selectable(Compiler *c, int argc, const int *argv);
int emit_native_sub_constructor(Compiler *c, int id, int ci, int argc, const int *argv, Buf *b);
void check_stringio_sub_copy(Compiler *c, int id, int cid, const char *name, int argc);
void emit_native_sub_copy(Compiler *c, int id, int cid, const char *name, int bnm, int ts, int tn, int td, int tz, Buf *b);
void emit_native_sub_copy_hook(Compiler *c, int id, int cid, const char *name, int ts, int td, int tz, Buf *b);
void emit_init_copy_call(Compiler *c, int id, Scope *m, const char *self, int pi, const char *arg0,
                         int freeze, const char *mode, Buf *b);
/* a call on a boxed receiver dispatched by the receiver's class (codegen_call_poly.c) */
int emit_poly_method_dispatch(Compiler *c, int id, Buf *b);
int class_ne_uses_poly_dispatch(Compiler *c, int id);
void emit_str_cmp_conv(Compiler *c, int node, int tmp, Buf *b);
void emit_str_cmp_prologue(Compiler *c, const char *rtxt, int operand,
                           int *tr, int *to, int *ts, const char *nil_op, Buf *b);
/* 1 iff any class defines a usable #to_int / #to_str -- see codegen.c. id and
   op as obj_conv_method's. */
int prog_has_conv_method(Compiler *c, int op, const char *conv, TyKind want);
/* Does the program define #to_int, #to_str or #to_path at the roots (a top-level def, a reopened Object's)? */
int prog_has_root_conv(Compiler *c, const char *conv);

#if !defined(SP_CODEGEN_TU) || defined(SP_CODEGEN_ALLOW_UNSUPPORTED)
__attribute__((noreturn)) void unsupported(Compiler *c, int id, const char *what);
#endif
int scope_dmp_gread(Compiler *c, int mi);
void emit_dmp_proc(Compiler *c, int g, Buf *b);
/* A warn(uplevel:) site records its caller around the call, including
   the prelude when a block's valued break moves the call there. */
int upl_call_site(Compiler *c, int id);
void emit_upl_value(Compiler *c, int id, void (*emit)(Compiler *, int, Buf *), Buf *b);
int fwd_yield_proc_form_block(Compiler *c);
int unsup_message(Compiler *c, int id, const char *what, int self_ci, char *msg, size_t cap);
void refuse_from_plan(Compiler *c, int id, int from, const char *site);
/* --defer-refusals: the plan refusals the passes ahead of emission make
   otherwise, raised where call `id` is emitted */
void refuse_prepass_at_emit(Compiler *c, int id);
void emit_hook_define_method(Compiler *c, int id, Buf *b);   /* (codegen.c) */
/* a `def recv.m` on a receiver that is not one traced object (analyze_scope
   marks it): refused where the def or its body is emitted */
const char *sg_refused_msg(Compiler *c, int def);
void sg_refused_def(Compiler *c, int def);
__attribute__((noreturn)) void unsupported_feature(Compiler *c, int id, const char *msg);
void unsupported_feature_collect(Compiler *c, int id, const char *msg);
/* the file and line a refusal of node id is reported at (codegen_util.c) */
const char *unsup_pos(Compiler *c, int id, int *line);
/* a Range literal only walked from an Integer begin (codegen.c) */
int range_rat_walk(Compiler *c, int rn);

/* sp_re_literal_error is declared in compiler.h (defined in src/re_lit_check.c). */
/* Returns a negative cls_id for well-known builtin class/module names,
   or 0 if the name is not a recognized builtin class. */
/* The boxed side channel's slot count, as lib/sp_proc.h defines it: the
   emitters that publish arguments into it and the arity they decline past
   must agree with the runtime, not carry their own copy of the number. */
#ifndef SP_PROC_ARG_SLOTS
#define SP_PROC_ARG_SLOTS 64
#endif
/* The boxed argument k (a constant) of the call that entered a proc, into
   out: the side channel's slot, or past its SP_PROC_ARG_SLOTS the call's
   wide store (sp_proc_arg) (codegen.c) */
const char *proc_arg_ref(int k, char *out, size_t n);
int builtin_class_id(const char *name);
int builtin_class_parent_id(int id);   /* analyze_util.c */
int is_builtin_class_name(const char *n);
int process_rlimit_const(const char *n);
int process_clock_const(const char *n);
const char *process_platform_const_at(int i);
int is_builtin_module_name(const char *n);
int const_path_in_closed_builtin(Compiler *c, int id);
int const_path_misses_toplevel(Compiler *c, int id);
int const_path_private(Compiler *c, int id, char *msg, size_t msg_n);
int const_path_is_private(Compiler *c, int id);
int const_class_private_at(Compiler *c, int ci, const char *nm, int site, char *msg, size_t msg_n);
int builtin_module_at(int i, const char **name, int *id);
int is_builtin_exception_name(const char *n);
const char *superclass_builtin_exc_name(const Compiler *c, const NodeTable *nt, int sc);   /* analyze_util.c */
const char *errno_canonical_name(const char *n);   /* analyze_util.c */
int errno_const_listed(const char *n);   /* analyze_util.c */
int is_syserr_family_name(const char *n);           /* analyze_util.c */
int class_is_syserr(Compiler *c, int ci);          /* codegen_call.c */
int class_is_sysexit(Compiler *c, int ci);         /* codegen_call.c */
int class_takes_exc_attrs(Compiler *c, int ci);    /* codegen_call.c */
void emit_exc_args_super(Compiler *c, int id, const char *self_text, int attrs, int argc, const int *argv, Buf *b);
int exc_init_takes_own_args(const char *name);
const char *exc_init_own_args_name(int i);   /* those classes by index, NULL past the last */
/* The positional counts initialize initm takes, required [*pmin] to all
   [*pmax]; 1 when that window is the whole of what it takes (no rest, no
   keywords), as the `.new` arity check enforces it */
int class_new_arity_window(Compiler *c, int initm, int *pmin, int *pmax);
int exc_reopen_super_takes_attrs(const char *name);
void emit_exc_attrs_new(Compiler *c, int id, int ci, int argc, const int *argv, Buf *b);
int emit_exc_extra_args(Compiler *c, int id, int ci, int argc, const int *argv, Buf *b);
void emit_sysexit_new(Compiler *c, int id, int ci, int argc, const int *argv, Buf *b);
void emit_syserr_call(Compiler *c, int id, const char *fn, const char *lead,
                      int argc, const int *argv, Buf *b);   /* codegen_call.c */
int class_inherits_builtin_exception(Compiler *c, int ci);  /* analyze_util.c */
/* The class name a runtime match (is_a?/===/when) should test against: the
   QUALIFIED path name when it names a known builtin (exception) class --
   raised exceptions carry their qualified name, so "Errno::ENOENT" must not
   shrink to "ENOENT" -- and the leaf otherwise (user classes register by
   leaf). */
static inline const char *isa_match_name(const NodeTable *nt, int arg, char *buf, size_t bufsz) {
  const char *l = isa_const_name(nt, arg);
  const char *q = isa_const_qualname(nt, arg, buf, bufsz);
  if (q && l && !sp_streq(q, l) &&
      (is_builtin_exception_name(q) || builtin_class_known(q))) return q;
  return l;
}
/* ...the same for a constant naming a class of the program or a builtin
   (including constant aliases such as `Money = Support::Money`, `I = Integer`):
   that class's name via const_node_class_ref / const_node_builtin_name */
static inline const char *isa_match_class_name(Compiler *c, int arg, char *buf, size_t bufsz) {
  NodeKind k = arg >= 0 ? nt_kind(c->nt, arg) : NK_NONE;
  if (k == NK_ConstantReadNode || k == NK_ConstantPathNode) {
    int ref = const_node_class_ref(c, arg);
    if (ref != CLASS_REF_NONE) {
      const char *nm = comp_class_ref_name(c, ref);
      if (nm) return nm;
    }
    const char *bn = const_node_builtin_name(c, arg);
    if (bn) return bn;
  }
  return isa_match_name(c->nt, arg, buf, bufsz);
}
/* ...and the class it names, -1 for none of the program's: the node's,
   or the name's for an argument that is no constant read or path */
static inline const char *isa_match_class(Compiler *c, int arg, char *buf, size_t bufsz, int *ci) {
  NodeKind k = arg >= 0 ? nt_kind(c->nt, arg) : NK_NONE;
  if (k == NK_ConstantReadNode || k == NK_ConstantPathNode) {
    int ref = const_node_class_ref(c, arg);
    if (CLASS_REF_IS_PROG(ref) && c->classes[ref].name) { *ci = ref; return c->classes[ref].name; }
    *ci = -1;
    if (CLASS_REF_IS_CORE(ref)) {
      const char *nm = core_class_name(CLASS_REF_TO_CORE(ref));
      if (nm) return nm;
    }
    const char *bn = const_node_builtin_name(c, arg);
    if (bn) return bn;
    return isa_match_name(c->nt, arg, buf, bufsz);
  }
  *ci = -1;
  return isa_match_name(c->nt, arg, buf, bufsz);
}
/* ...the same by the slot a value constant's entity keys (const_key_at) */
static inline const char *isa_match_key(Compiler *c, int arg, char *buf, size_t bufsz) {
  const char *k = elab_const_node_key(c, arg);
  return k ? k : isa_match_name(c->nt, arg, buf, bufsz);
}
/* The name an exception's is_a? compares with for constant argument `arg`
   (codegen_call_exception.c), or NULL for no constant */
const char *isa_exc_class_name(Compiler *c, int arg, char *buf, size_t bufsz);
/* Typed Hash keys, raw expression results and byte-oriented runtime
   entry points borrow the bytes of a String. Storage uses the trait. */
static inline const char *c_bytes_type_name(TyKind t) {
  return t == TY_STRING ? "const char *" : c_type_name(t);
}
static inline const char *c_repr_type_name(Repr slot) {
  return slot.handle ? c_type_name(slot.as_ty) : c_bytes_type_name(slot.as_ty);
}
/* A constant whose slot has a presence flag, cst_NAME__set (LocalVar.const_early):
   every assignment sets it (emit_const_flag_set) and the reads that see
   whether the constant exists test it. */
void emit_const_flag_set(const LocalVar *lv, const char *key, Buf *b, int indent);
/* The test of a read of node id that raises NameError while the constant is
   unset, as a `(test, ...)` prefix around the read: open before it, close
   after. They emit nothing for a constant with no flag. */
int emit_const_read_stmt(Compiler *c, int id, Buf *b, int indent);
int emit_const_read_prefix(Compiler *c, int id, Buf *b);
int emit_undefined_const_test(Compiler *c, int id, TyKind result, Buf *b);
void emit_class_present(Compiler *c, int ci, Buf *b);
void emit_const_read_open(Compiler *c, int id, const LocalVar *lv, Buf *b);
int emit_scg_receiver_msg(Compiler *c, int id, const char *mn, Buf *b);
void emit_const_read_close(Compiler *c, int id, const LocalVar *lv, Buf *b);
int emit_const_class_call_wrap(Compiler *c, int id, Buf *b, void (*emit)(Compiler *, int, Buf *));
int emit_const_recv_wrap(Compiler *c, int id, Buf *b);
/* a hold const_recv_hold_open made: the receiver view, whether the pointer
   is declared in the prelude (in_pre) or inside a statement expression whose call has a prelude of its own (inl) */
typedef struct { int view, inl, in_pre; size_t at; Buf own; Buf *sv_pre; } ConstHold;
int const_recv_hold_open(Compiler *c, int id, Buf *b, ConstHold *h, int inline_only);
void const_recv_hold_close(Compiler *c, ConstHold *h, Buf *b);
int emit_const_recv_stmt_wrap(Compiler *c, int id, Buf *b, int indent, int tail);
int emit_const_get_mixin(Compiler *c, int id, int k, const char *nm, const LocalVar *lv, Buf *b);
void emit_const_slot_read(Compiler *c, int id, const LocalVar *lv, const char *key, int slot, int own, Buf *b);
int emit_const_cmx_slot_read(Compiler *c, int id, const LocalVar *lv, Buf *b);
const char *ffi_c_type(const char *spec);
/* Map an FFI type spec string to the C type used in extern prototypes.
   Uses standard C types to avoid conflicting with system headers. */
const char *ffi_cb_arg_ctype(const char *spec);
void ffi_extern_name(Compiler *c, int fi, Buf *out);
void ffi_fp_slot_name(Compiler *c, int fi, Buf *out);   /* a via_fp entry's pointer (#11362) */
/* ty_is_struct_valued is declared in types.h. */
const char *native_c_type(const char *spec);
const char *default_value_from_compiler(Compiler *c, TyKind t);
void emit_slot_truthy(TyKind t, const char *ref, Buf *b);
void emit_sentinel_bind(Compiler *c, TyKind t, int node, char *ref, size_t cap, Buf *b);
const char *nil_store_sfx(Compiler *c, const char *k, int node);
#define NIL_STORE_BOXED (-2)   /* nil_store_sfx's node for a boxed element */
const char *nomethod_head(const char *name);
int kernel_private_method(const char *name);
void emit_walk_arity_raise(Compiler *c, int id, int recv, const char *name, int t, int indent, Buf *b);
int typed_array_lit_flag_free(Compiler *c, int node);
/* A builtin type that certainly has no #to_ary, and its class name for the
   "no implicit conversion of X into Array" TypeError (codegen_call_recv.c). */
int conv_to_ary_misfit(Compiler *c, TyKind t);
const char *conv_builtin_class_name(TyKind t);
void ty_traits_render(const char *cell, const char *expr, Buf *b);
const char *raise_tail_value_c(Compiler *c, TyKind t);
const char *raise_tail_value_node(Compiler *c, int id);
const char *array_times_type_error(TyKind at);
void emit_array_repeat_chk(Compiler *c, int node, int tn, int ta, Buf *b);
void emit_bigint_operand_ext(Compiler *c, int node, Buf *b);
int bigint_operand_allocates(Compiler *c, int node, int lit_ok);
void emit_bigint_call_held(Compiler *c, const char *open, const int *nodes, int n,
                           void (*f)(Compiler *, int, Buf *), int lit_ok, const char *close, Buf *b);
void emit_int_big_call_held(Compiler *c, const char *open, const char *r, int arg, const char *close, Buf *b);
int emit_bigint_rational_cmp(Compiler *c, int recv, int arg, const char *op, Buf *b);   /* a Bignum against a Rational, either side */
void emit_bigint_rational_cmp_tail(const char *big, const char *q, int big_left, const char *op, int may_nil, Buf *b);
int bigint_rational_cmp_may_nil(Compiler *c, int recv, int arg);
int cvar_defined_probed(Compiler *c, const char *nm);
void emit_cvar_set_flag(Compiler *c, int cid, const char *nm, int as_expr, Buf *b);
void emit_cvar_set_flag_after(Compiler *c, int cid, const char *nm, Buf *b);
int gvar_defined_probed(Compiler *c, const char *canon);   /* defined?($g) reads a gvdef_<g> flag */
char *gvar_set_flags(Compiler *c, int id);              /* the gvdef_ flags write `id` sets, or NULL */
void emit_cvar_name_error(Compiler *c, int cid, const char *nm, Buf *b);
void emit_cvar_name_error_given(Compiler *c, int cid, const char *nm, int given_string, Buf *b);
int emit_cvar_overtaken_check(Compiler *c, int id, Buf *b);
int cvar_mixin_cells(Compiler *c, int k, int mod, int *out, int cap);   /* (analyze_scope.c) */
int cvar_may_be_unset(Compiler *c, const char *nm);
int cvar_read_checked(Compiler *c, int id, const char *nm);   /* ...and does read id of it check? */
void emit_cvar_undeclared_raise(Compiler *c, int id, const HolderRef *h, Buf *b);   /* NameError for a read of an undeclared class variable, valued as the read's dead tail */
/* Codegen wrapper around cplan_nil_recv_guard that skips calls already
   guarded via g_cg.fn.ivar_nil_guarded_id (codegen_call_nil.c). */
int nil_recv_guard(Compiler *c, int id, int *recv_out);
int nil_guard_reads_once(const NodeTable *nt, int grecv);
int emit_held_nil_guard(Compiler *c, int id, int th, Buf *b);
void emit_ivar_nil_guard(Compiler *c, int id, int recv, Buf *b, int indent);
int emit_fold_recv_hold(Compiler *c, int id, int recv, Buf *b);
int emit_fold_recv_tested(Compiler *c, int id, int recv); /* does emit_fold_recv_hold hold and test the receiver */
int emit_builtin_array_concat(Compiler *c, int id, int recv, TyKind rt, const int *argv, int argc, int bulk, Buf *b);
int emit_ptr_array_concat(Compiler *c, int id, int recv, const char *name, const int *argv, int argc, Buf *b);
void emit_fold_recv_test(Compiler *c, int id, int t, Buf *b);
int emit_nil_logic_open(Compiler *c, int id, Buf *b);
int emit_ivar_nil_guarded(Compiler *c, int id, Buf *b, int indent,
                          int (*fn)(Compiler *, int, Buf *, int));
/* a statement-position call on a builtin receiver that may be nil, behind
   its nil arm (cplan_nil, #7444); 0 when it has none */
int emit_nil_target_stmt(Compiler *c, int id, Buf *b, int indent);
const char *local_init_value(Compiler *c, LocalVar *lv);
int local_nil_test(Compiler *c, LocalVar *lv, const char *ref, Buf *out);
/* Append the C type name for `t` to `b` (objects need the class name). */
const char *class_ctype(Compiler *c, int cid);
void emit_native_rest_args(Compiler *c, const NativeMethod *m, int argc, const int *argv, Buf *b);
int emit_native_value_arg(Compiler *c, const char *spec, int node, Buf *b);
void native_arg_check(Compiler *c, int id, const char *what, NativeMethod *m,
                      int argc, const int *argv);
int emit_native_splat_call(Compiler *c, int id, int cid, const char *name, int recv,
                           int argc, const int *argv, Buf *b);
int emit_native_super_splat_call(Compiler *c, int id, int cid, const char *name, int argc, const int *argv, Buf *b);
int emit_native_count_mismatch(Compiler *c, int id, int cid, const char *name, int kind,
                               int recv, int argc, const int *argv, Buf *b);
void emit_ctype(Compiler *c, TyKind t, Buf *b);
int embedded_box_id(TyKind t, char *out, size_t n);   /* the box id of an Array or Hash kind (SP_BUILTIN_INT_ARRAY, ...) */
void emit_repr_ctype(Compiler *c, Repr slot, Buf *b);
void emit_storage_ctype(Compiler *c, TyKind t, Buf *b);
const char *ptr_array_stamp(Compiler *c, TyKind t);   /* "SP_PTR_ELEM_x, cls" for sp_box_ptr_array_k (#4486) */
const char *ptr_array_new_c(TyKind t);   /* the empty pointer array of kind t */
/* The receiver of an Array mutator, refused when frozen: CRuby's modify
   check runs before the mutator looks at its arguments, so a call that
   changes nothing still raises FrozenError. Answers the receiver. */
void emit_array_frozen_checked(Compiler *c, int recv, TyKind rt, Buf *b);
/* An Array mutator's index or count as an sp_int, for a mutator CRuby
   converts it in only after its modify check (pop(n), shift(n), insert,
   slice!, []=). Anything but a plain Integer (nil, a String, a Float, an
   object's #to_int) is evaluated boxed, the receiver held in _t<t> raises
   FrozenError, and then it converts. A plain Integer, which cannot raise,
   converts as before; `always` checks the receiver after it too, for a
   count whose own checks (a negative count's) come after CRuby's. */
void emit_index_after_frozen(Compiler *c, int arg, int t, TyKind rt, int always, Buf *b);
/* Is arg an index that converts, and so may raise or run a #to_int: anything
   but a plain Integer (codegen_call_poly.c) */
int poly_index_converts(Compiler *c, int node);
void emit_fresh_lift_recv(Compiler *c, int recv, Buf *b);
int call_unanswered_boxed(Compiler *c, int id);
int call_never_returns(Compiler *c, int id);
int boxed_dispatch_no_value(Compiler *c, int id);
/* comp_ntype for a fold seed, with an empty `[]` / `{}` literal resolved to
   its container kind rather than left TY_UNKNOWN (see types.c). */
TyKind fold_seed_ntype(Compiler *c, int node);
/* `sum(seed)` through sp_poly_sum_seed, with both operands boxed into rooted
   temporaries in receiver-then-seed order (see codegen_util.c). A negative
   seed denotes the implicit Integer zero. */
void emit_poly_sum_seed(Compiler *c, int recv, int seed, Buf *b);
void emit_c_escaped_n(Buf *b, const char *s, size_t len);
int emit_str_eq_lit_tmp(Compiler *c, int t, int lit, Buf *b);
void emit_c_escaped(Buf *b, const char *s);
int emit_late_mixin_limit(Compiler *c, int id, Buf *b);
/* s as the text of a C string literal, escaped as emit_c_escaped escapes it:
   s itself when it needs no escape (see codegen_util.c) */
const char *c_lit_text(const char *s);
/* ...inside the format of a sp_sprintf the program runs: a `%` is doubled too */
const char *c_fmt_text(const char *s);
/* A poly RHS assigned into a scalar slot needs an unbox. The statement form
   (emit_assign) and the expression form (`x = v` in value position) share the
   rule; #3303 was the expression form missing it. Returns 1 when it emitted. */
int emit_poly_rhs_coerced(Compiler *c, TyKind slot, int v, Buf *b);
/* A deferred constructor. TY_UNKNOWN uses the ordinary call and a
   container slot uses its layout. Returns 0 when no guard was emitted. */
int emit_guarded_builtin_new(Compiler *c, int id, TyKind slot, Buf *b);
/* Build the empty value after any required visibility check. */
int emit_empty_container_at_slot(Compiler *c, int v, TyKind slot, Buf *b);
/* An empty value builds at the destination's representation (#4054).
   This entry point includes the visibility check for a constructor. */
int emit_empty_container_for_slot(Compiler *c, int v, TyKind slot, Buf *b);
/* A frozen literal from its C-escaped bytes: a reference to the one file-scope
   object for that content, whose definition fzl_emit_defs writes. */
int frozen_literal_id(Compiler *c, int v);
int emit_frozen_literal_handle(Compiler *c, int v, Buf *b);
int fzl_intern_raw(const char *content, size_t len);
void emit_frozen_literal_bytes(Buf *b, int id);
void emit_frozen_literal_object(Buf *b, int id);
int fzl_intern(const char *esc, size_t esc_len, size_t raw_len, uint64_t str_hash, int ascii7);
uint64_t fzl_raw_hash(const char *raw, size_t n, int *ascii7);
void emit_str_append_text(Compiler *c, int source, Buf *b, const char *sref, const char *t);
/* Save literal uses with a speculative emission. Unwind discarded output,
   or publish the uses of an independently retained file-scope body. */
int fzl_mark(void);
void fzl_unwind(int mark);
void fzl_publish(int mark);
void fzl_emit_defs(Buf *out);
void repr_check_frozen_handles(const char *t);
/* Emit a Ruby string literal. len is the true byte count (may exceed strlen
   when the string contains embedded NUL bytes). */
/* What a `round`-family call's trailing keyword hash says, as far as it can
   be read at compile time. `half` is the node the tie-break mode was written
   as; a `**` source's keys are only known at run time and are marked splat;
   `unknown` is the ArgumentError message for the keys that are neither --
   `round` takes no keyword but `half:`, and CRuby names every other one. A
   key spelled some other way leaves the set unreadable, and nothing may be
   called an unknown keyword on the strength of what cannot be read. */
typedef struct {
  int node;                   /* the KeywordHashNode itself */
  int half;                   /* value node of the last literal `half:`, or -1 */
  int nelem;
  int nsplat;                 /* how many `**` sources it carries */
  char unknown[256];          /* the ArgumentError message, or empty */
  int nunknown;
} RoundKw;
/* What one element is: its value node, and which of the three kinds of key it
   was written with. Read from the node each time rather than cached in the
   struct, so a call may carry any number of keywords -- a fixed cap meant a
   hash past it was read as empty, which silently dropped its `half:` and let
   an unknown keyword through. */
void round_kw_read(Compiler *c, int kwh, RoundKw *o);
void emit_round_kw_effects(Compiler *c, const RoundKw *kw, Buf *b);
int emit_round_kw_binds(Compiler *c, const RoundKw *kw, Buf *b);

void emit_str_literal_n(Buf *b, const char *content, size_t len, int frozen);
void emit_str_literal(Buf *b, const char *content);
void emit_str_literal_src(Buf *b, const char *content, size_t len, int frozen);
/* Emit a catch/throw tag (a Symbol or String literal) as a `const char *`.
   The same literal text is produced for both catch and throw sites so the
   runtime's strcmp tag match succeeds. Falls back to a runtime string expr. */
int emit_catch_tag(Compiler *c, int id, Buf *b);
void emit_hash_key(Compiler *c, int key, TyKind kt, Buf *b);
int hoisted_value_is_stmt(Compiler *c, int id);
/* Collect a String `<<` chain's args outermost-first (max 64); *base gets
   the node the chain bottoms out at. Returns the link count. */
int str_append_chain(Compiler *c, int recv, int **chain, int *base);
int emit_string_handle_append(Compiler *c, int id, Buf *b, const char *name, int recv, int argc, const int *argv);
/* kwh_only_spreads is declared in node_table.h. */
int elem_param_is_handle(Compiler *c, const LocalVar *lv, TyKind et);
const char *int_arith_fn(const char *op);
const char *bigint_arith_fn(const char *op);
/* Mangle a Ruby method name into a C identifier: `?`->_p, `!`->_bang,
   `=`->_set, anything else non-identifier -> `_`. Returns a static buffer
   (one live result at a time -- fine since each use is consumed inline). */
const char *mc(const char *name);
void mc_resolve_clashes(Compiler *c);   /* before any method is named (codegen_program) */
void mc_number_versions(Compiler *c);   /* the replaced method versions' numbers, ahead of mc_resolve_clashes */
/* The class stem to compose a REOPENED builtin's method name with: the
   plain c_name, or one with an `_oc` suffix where the runtime already has a
   function of that exact spelling (sp_String_length). */
const char *mc_reopen_cls(Compiler *c, int class_id, const char *mname);
const char *mc_top(Compiler *c, const char *name);
/* A method's C function, spelled from the method (codegen_util.c) */
const char *mc_method(Compiler *c, const Scope *s);
int mc_version_unkept(const Scope *s);
/* The next of the eight names mc_method's answers live in, set to the
   formatted text: valid for the next seven spellings */
const char *mc_ring_setf(Compiler *c, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
/* The scope a #deconstruct call on class cid runs, through an alias
   (codegen.c) */
int comp_deconstruct_method(Compiler *c, int site, int cid, int *defcls);
/* May an instance of class i answer an array pattern's #deconstruct through its method_missing alone? */
int comp_deconstruct_missing(Compiler *c, int i);
int comp_deconstruct_keys_method(Compiler *c, int site, int cid, int *defcls);
int comp_deconstruct_callable(Compiler *c, int mi);
void emit_obj_deconstruct_call(Compiler *c, int mi, int dcls, const char *v, Buf *b);
int comp_obj_deconstruct_pm(Compiler *c);
const char *iv_c(const char *name);  /* ivar/member name -> valid C field id (#3110) */
#define IV_C_MAX 64  /* iv_c's longest result; a longer name is shortened with a hash */
#define MC_MAX 240   /* mc's longest result, the same way */
/* A method scope is shadowed (and must not be emitted) when a later
   scope redefines the same (class, name, is_cmethod) -- a reopened class
   where the last definition wins, matching comp_method_in_class. A top-level
   `def` is shadowed by a later top-level `def` of the same name. */
int scope_is_shadowed(Compiler *c, int s);
int  scope_needs_proc_form(Compiler *c, int s);   /* call_plan.c */
/* scope_proc_form_of is declared in compiler.h. */
int  expr_is_held_ref(Compiler *c, int node);   /* a read of a held object: no root needed */
/* Reads kept by their existing frame slot across later argument evaluation. */
int read_of_fixed_param(Compiler *c, int node);
int read_unbound_in_stmt(Compiler *c, int node);
int read_unbound_by_call(Compiler *c, int node, int call);   /* ...and by the call's own arguments and block */
int  typed_array_src_held(Compiler *c, int node);   /* a typed Array held while it is boxed */
int  proc_form_live(Compiler *c, int s);   /* call_plan.c */
int  scope_unspliced_fn(Compiler *c, int mi);   /* call_plan.c: the scope whose function a hook's call of mi with no block runs: mi, a yielding one's proc-form clone, or -1 */
/* Does boxed operator call id (named name) go by sp_poly_bsub_op: a subclass
   of String, Array or Hash of the program defines the operator, which the
   builtin's helper would pass by? Not a call bound to the builtin's own (a
   super, a builtin arm) (codegen_util.c) */
int  bsub_op_call(Compiler *c, int id, const char *name);
/* pf, an op-assign's sp_poly_<op> for `op`, or its sp_poly_bsub_<op> where a
   subclass of String, Array or Hash defines op (bsub_op_call) */
const char *bsub_op_fn(Compiler *c, const char *op, const char *pf);
int  ctor_init_proc_form(Compiler *c, int cid);
/* codegen_call.c: a Struct's yielding initialize given a proc it splices (see there) */
int  ctor_struct_proc_block(Compiler *c, int id, int ci);
int scope_has_callable_symbol(Compiler *c, int s);   /* call_plan.c */
/* scope_uses_ivars is declared in compiler.h. */
int emit_fwd_step_proc(Compiler *c, int block, Buf *pb);
int emit_forwarded_proc_arg(Compiler *c, int blk_node, Buf *b);
const char *forwarded_real_proc(int blk0, int blk);
int emit_block_arg_proc(Compiler *c, int fe, Buf *b);
void emit_obj_dispatch_key(Compiler *c, int cid, const char *selfptr, Buf *b);
int struct_kwarg_value(Compiler *c, int kwh, const char *name);
/* Value-equality family: operands in the same nonzero family compare by value;
   different nonzero families are never == (Ruby does no cross-type coercion,
   except int/float which share family 1). 0 = not a simple comparable type. */
int eq_family(TyKind t);
/* ty_matches_class, builtin_reopen_includes_module, module_on_class_object_path,
   class_is_builtin_module_reopen, and class_is_builtin_class_reopen are declared
   in compiler.h (defined in analyze_util.c). */
int module_has_guarded_mixin(Compiler *c, int mod);
int main_extends_module(Compiler *c, int mod);
int class_module_guarded(Compiler *c, int k, int mod);
int emit_anc_forms(Compiler *c, int mod, int (*emit)(Compiler *, void *, Buf *), void *ud, Buf *b, int *wrote);
void emit_method_call(Compiler *c, int id, Buf *b);
void emit_method_call_mi(Compiler *c, int id, int mi, Buf *b);
/* Resolve a forwarded `&blk` (a BlockArgumentNode handing on the active block
   param) to the caller's already-inlined block g_block_id (-1 when no block was
   given, so the forward becomes a nil block). Any other block node is returned
   unchanged. Lets a forwarded block be materialized by emit_proc_literal. */
int resolve_forwarded_block(Compiler *c, int block);
int emit_hash_collect_expr(Compiler *c, int id, Buf *b);
int emit_iter_autosplat(Compiler *c, int block, TyKind rt, const char *elem_src, int indent);
int block_tail_is_unresolved(Compiler *c, int node);
int block_tail_leaves(Compiler *c, int node);
int emit_iter_value_expr(Compiler *c, int id, Buf *b);
void set_enum_walk_result(int tmp);
/* Is the walk's result temp set_enum_walk_result named still untaken (no walk recorded into it)? */
int enum_walk_result_pending(void);
int iter_value_answers_recv(Compiler *c, int id);
int iter_fwd_proc_to_driver(Compiler *c, int id);
int fwd_typed_ary_to_driver(Compiler *c, int id);
void emit_fwd_proc_nil_check(int proc, const char *name, Buf *b);
int sn_guard_pending(Compiler *c, int id);
int emit_takewhile_with_index(Compiler *c, int id, Buf *b);
int emit_transform_hash_expr(Compiler *c, int id, Buf *b);
int emit_bsearch_expr(Compiler *c, int id, Buf *b);
int emit_poly_uniq_block(Compiler *c, int id, Buf *b);
/* Is receiver r of a call the members of another value read into an Array for it? */
int recv_holds_members(Compiler *c, int r);
int emit_gsub_block_expr(Compiler *c, int id, Buf *b);
int emit_sum_block_expr(Compiler *c, int id, Buf *b);
int emit_sum_block_poly_expr(Compiler *c, int id, Buf *b);
int emit_sum_of_map_expr(Compiler *c, int id, Buf *b);
int emit_slice_when_chunk_inspect_expr(Compiler *c, int id, Buf *b);
int emit_product_inspect_expr(Compiler *c, int id, Buf *b);
int emit_step_array_expr(Compiler *c, int id, Buf *b);
int emit_num_step_poly(Compiler *c, int node, TyKind want, int block_call, Buf *b);
void emit_boxed_step_head(Buf *b, int tc, int tl, int ts, const char *excl, const char *guard, int numeric_block);
int emit_range_rat_step_for(Compiler *c, int recv, int step, int materialize, Buf *b);
int emit_inject_expr(Compiler *c, int id, Buf *b);
int emit_reduce_block_expr(Compiler *c, int id, Buf *b);
int emit_sortby_expr(Compiler *c, int id, Buf *b);
/* the walk of an endless Range by windows (open_walk_of): the receiver, and the temps of the Range, of the Array and of
   the place in the walk; ints: a typed Range */
typedef struct { int recv, box, arr, at, used, ints; } OpenWalk;
OpenWalk open_range_enter(Compiler *c, int recv, int range, int ta);
int open_range_box(void);
void open_range_leave(OpenWalk sv, const char *rng, Buf *out, int indent);
int open_range_hop(Compiler *c, int id);
int emit_open_range_hop(Compiler *c, int id, Buf *b);
int open_walk_of(int recv);
void emit_open_window(Buf *b, int walk, int ti, const char *step, const char *n);
int emit_sort_cmp_expr(Compiler *c, int id, Buf *b);
int emit_minmax_cmp_expr(Compiler *c, int id, Buf *b);
void refuse_unfused_lazy(Compiler *c, int id, TyKind rt);
int emit_lazy_size_expr(Compiler *c, int id, Buf *b);
int emit_lazy_class_expr(Compiler *c, int id, Buf *b);
int emit_lazy_pipeline_expr(Compiler *c, int id, Buf *b);
int ie_self_outside(Compiler *c, int node, CgSelfState *out);   /* the self around the instance_eval blocks node is outside of */
void ie_frame_scope(Compiler *c, int frame, int outside, int *moved);   /* ...and the class-method scope around them */
int ie_frame_holds(Compiler *c, int node);   /* node is in a literal block an instance_eval being emitted runs in place */
int ie_frame_depth(void);              /* instance_eval splices in flight (EmitUnitState) */
void ie_frame_depth_reset(int d);
int env_read_skip_mark(void);         /* the call emitted past its read through ENV (emit_call_env_box_read), for a refusal to put back */
void env_read_skip_reset(int id);
int lazy_alias_write_suppressible(Compiler *c, int write);  /* lazy-alias write whose uses all force it */
int lazy_alias_src_hoist(Compiler *c, int write);           /* ...the source it evaluates once, or -1 */
int emit_native_ctor(Compiler *c, int id, int ci, int argc, const int *argv, Buf *b);
int emit_native_share_keeps(Compiler *c, int id, int recv, const NativeMethod *m, int argc, const int *argv, Buf *b);
/* Target slot shape for emit_block_value_into: ty == TY_UNKNOWN defaults to
   the block tail's type; handle / oint select the String-handle or
   sp_oint / sp_ofloat representation when want_poly is 0. */
typedef struct {
  TyKind ty;
  int handle;
  int oint;
} BvDest;
#define BV_DEST_DEFAULT ((BvDest){ .ty = TY_UNKNOWN })
void emit_block_value_into(Compiler *c, int block, const char *dest,
                           int want_poly, BvDest bv, int indent);
int emit_block_cond_next(Compiler *c, int block, int indent, Buf *out);
int iter_step_needs_frame(Compiler *c, int block);
int emit_iter_step_stmts(Compiler *c, int body, Buf *b, int indent, const char *sep);
/* Drop a dispatch's builtin-arm reading (g_poly_builtin_arm) for a block
   body emitted inside that arm, and restore it: a user class owns the
   body's own calls' names there as anywhere. */
int step_arm_begin(void);
void step_arm_end(Compiler *c, int tok);
void emit_iter_step_body(Compiler *c, int block, Buf *b, int indent);
void emit_iter_loop_stmts(Compiler *c, int body, Buf *b, int indent);
/* One step of a builtin iterator's block (emit_iter_step_open). */
typedef struct { int block, want_poly, slot; TyKind slot_ty; } IterStep;
void emit_iter_step_open(Compiler *c, int block, int want_poly, int indent, IterStep *st);
TyKind emit_iter_step_tail(Compiler *c, const IterStep *st, Buf *vb);
void emit_iter_step_tail_handle(Compiler *c, const IterStep *st, Buf *vb);
void emit_iter_step_cond(Compiler *c, const IterStep *st, int raw, Buf *cb);
int emit_iter_step_tail_o(Compiler *c, const IterStep *st, TyKind t, Buf *vb);
int emit_collect_expr(Compiler *c, int id, Buf *b);
int emit_with_index_expr(Compiler *c, int id, Buf *b);
/* For `X.each.with_index(off) { }` -- id the with_index call, its receiver a
   blockless each without arguments -- the node X the chain walks; else -1
   (codegen_fold.c) */
int with_index_each_array(Compiler *c, int id);
int emit_enum_with_index_expr(Compiler *c, int id, Buf *b);
int emit_enum_find_expr(Compiler *c, int id, Buf *b);
int emit_each_with_index_chain(Compiler *c, int id, Buf *b);
int emit_each_with_index_terminal(Compiler *c, int id, Buf *b);
int emit_chunk_family_poly_expr(Compiler *c, int id, Buf *b);
int emit_chunk_family_enum_expr(Compiler *c, int id, Buf *b);
int lazy_endpoint_is_infinite(Compiler *c, int right); /* endless / Float::INFINITY literal end */
int emit_chunk_first_class_expr(Compiler *c, int id, Buf *b);
int emit_cycle_bounded_expr(Compiler *c, int id, Buf *b);
int enum_hop_enumerator(Compiler *c, int recv);   /* the Enumerator under an enum_hop `to_a`, or -1 */
int emit_predicate_expr(Compiler *c, int id, Buf *b);
int emit_find_index_poly_expr(Compiler *c, int id, Buf *b);
void bp_elem_read(Compiler *c, int block, const char *orig, const char *k, int ta, int ti, Buf *b);
void emit_autosplat_params(Compiler *c, int block, int np, int elem_temp, int indent);
int emit_table_row_params(Compiler *c, int block, TyKind rt, const char *row, Buf *out, int indent);
int emit_tuple_block_params(Compiler *c, int id, int block, const char *tuple_src, Buf *out);
int poly_block_call_needs_dispatch(Compiler *c, int id);
/* Does this emission split a boxed receiver's `each { }` on the receiver's
   kind (cplan_each_split, outside either of its arms)? (codegen_iter.c) */
int each_split_applies(Compiler *c, int id);
/* The condition the dispatch's enum-proc arm tests `_t<tv>` with: an Array,
   Hash, Range, String Range, Enumerator or an IO's lines (codegen_poly_plan.c) */
void emit_penum_kind_test(Compiler *c, int id, const char *name, Buf *b, int tv);
int poly_struct_walks(Compiler *c, int id, int k, const char *name);
/* the `&& ...` that keeps an Array (or Hash) subclass instance whose class answers
   `name` itself out of a builtin arm's test of `_t<tv>` (codegen_poly_plan.c) */
void emit_arysub_own_name_exclusions(Compiler *c, int id, const char *name, Buf *b, int tv);
void emit_obj_alloc_expr(Compiler *c, int cid, const char *rtid, Buf *b);
void emit_struct_members_ctor_name(Compiler *c, int cid, Buf *b);
void emit_pool_fwd(Compiler *c, int cid);
void emit_pool_fwd_ahead(Compiler *c, int cid);
/* A run-time-name send's switch over the name, from b[start] (`sp_RbVal _r<t>; switch (_t<t>) {`) to
   the end of b, written once as a function that each send of the same switch calls (switch_share). */
void dsend_share(Compiler *c, Buf *b, size_t start, int t);
/* A block's function `body`, about to go at the end of procs after its parameter
   tables and capture struct (procs[meta_at, +meta_n)), read against the ones written before: the id of one reading the
   same but for its id and temps (those then taken out, the body not to be written), else NULL. */
const char *proc_same_body(Buf *procs, size_t meta_at, size_t meta_n, const char *body, const char *pid);
/* a body written to g_procs ahead of the constructors begins and ends (emit_pool_fwd) */
void ahead_body_enter(Compiler *c);
void ahead_body_leave(Compiler *c);
void emit_own_class_alloc(Compiler *c, int id, int base, Buf *b);
void emit_arg_or_default(Compiler *c, Scope *m, int idx, int provided, Buf *out);
void refuse_copied_array_arg(Compiler *c, Scope *m, int idx, int provided, TyKind at);
void refuse_copied_poly_array_arg(Compiler *c, Scope *m, int idx, int provided, TyKind pt);
void refuse_copied_hash_arg(Compiler *c, Scope *m, int idx, int provided);
int declare_default_locals(Compiler *c, Scope *m, int dnode);
int arg_wants_root(Compiler *c, TyKind pt, int provided);
int boxed_arg_wants_root(Compiler *c, int node);   /* codegen_call_class.c */
int emit_nilfree_operand(Compiler *c, int v, const char *op, int left, const char *lhs, Buf *b);
int emit_nilfree_cmp_operand(Compiler *c, int v, const char *op, int left, const char *lhs, Buf *b);
void emit_rooted_operand_h(Compiler *c, TyKind pt, int pt_h, int provided, const char *expr, Buf *out);
void emit_rooted_operand(Compiler *c, TyKind pt, int provided, const char *expr, Buf *out);
int arg_read_converts_h(Compiler *c, TyKind pt, int pt_h, int provided);
int arg_read_converts(Compiler *c, TyKind pt, int provided);
int arg_read_boxes_cell(Compiler *c, TyKind pt, int provided);
void emit_rooted_conversion_h(Compiler *c, TyKind pt, int pt_h, const char *expr, Buf *out);
void emit_rooted_conversion(Compiler *c, TyKind pt, const char *expr, Buf *out);
int prelude_is_held_decls(const char *p);
/* arg_slot_for_param and opt_before_required are declared in compiler.h. */
/* 1 when a parameter default reads an earlier parameter: it must be evaluated
   with that parameter bound (see emit_args_filled). */
int default_refs_earlier_param(Compiler *c, Scope *m);
/* Does parameter i's default read (or write) a parameter before it? */
int default_refs_earlier_param_at(Compiler *c, Scope *m, int i);
int arg_layout_param_node(Compiler *c, Scope *m, int call, int i, int *spread);
void emit_pd_param_bind(Compiler *c, Scope *m, int i, int uid, const char *val, char *name, size_t cap);
void emit_pd_cell_copyback(Compiler *c, Scope *m, int uid, char names[][64]);
/* `(sp_Parent *)` when an object value flows into an ancestor-typed slot; the
   layouts match by construction, but C needs the cast spelled (#3418). */
void emit_obj_upcast_prefix(Compiler *c, TyKind slot, TyKind val, Buf *b);
/* Does a slot of class type take `val` through emit_obj_upcast_prefix: an
   object of a class below the slot's, neither of them a value type?
   (codegen_stmt.c) */
int slot_takes_subclass(Compiler *c, TyKind slot, TyKind val);
/* kwh_lookup and kwh_named_captures_string_keys are declared in node_table.h. */
const char *encode_opt_unread(const NodeTable *nt, const int *els, int en);   /* codegen_call_recv.c */
int enc_const_path(const NodeTable *nt, int n);   /* Encoding::X (codegen_call_recv.c) */
/* callee_has_kwarg, callee_param_is_declared_kwarg, rest_packable_arm,
   cls_switch_rest_arm, and callee_declares_kwargs are declared in compiler.h. */
int is_fresh_array(Compiler *c, int v);
/* True when the keyword hash `kwh` passes keywords from more than one source
   that may carry the same key -- two `**` operands, a literal Symbol key
   ahead of one, or a literal key written twice -- and every literal key is a
   Symbol. Its keywords then bind from one hash merging every source in
   order, a later key winning, as CRuby binds them; a lone `**` with literal
   keys only after it binds each keyword from its own source, since a literal
   after it always wins. */
int kwh_sources_overlap(const NodeTable *nt, int kwh);
/* True when element `e` of the braceless hash `kwh` is dropped from the hash
   it builds: CRuby compiles a hash of Symbol keys alone with each key once,
   at the place it is last written, so an earlier pair's value runs for its
   effect alone (emit_dropped_value). With a `**` or another kind of key the
   hash is built at run time, and a key keeps its first place. */
int kwh_elem_dropped(const NodeTable *nt, int kwh, int e);
/* A mutable key can change during evaluation of later pairs. Share
   the literal's capture and insertion order with merged keyword hashes.
   Flush before a double splat and after the last pair. */
int emit_deferred_hash_pair(Compiler *c, int id, const int *els, int n, int j, Repr hr, int t, Buf *deferred);
void emit_flush_hash_pairs(Buf *deferred);
/* The value `v` of such a pair, evaluated into `b` for its effect. */
void emit_dropped_value(Compiler *c, int v, Buf *b);
/* kwh_sources_overlap, for a call into `m`, which declares keyword params. */
int kwh_merged(Compiler *c, Scope *m, int kwh);
/* The keywords of such a `kwh` merged into one fresh, rooted SymPolyHash in
   source order, a later key replacing an earlier one, the way
   emit_kwrest_collect merges them: each value and `**` operand is evaluated
   once, where it stands, and an operand of another class raises there, as a
   lone one does in emit_ds_hash_materialize. Returns the temp id and sets
   *out_type to TY_SYM_POLY_HASH -- or, with `any_key`, merges into a
   PolyPolyHash that keeps a String or other key, literal or an operand's,
   as a Data or Struct construction and a `**kwrest` of any key
   (kwrest_any_key) need (TY_POLY_POLY_HASH). */
int emit_ds_hash_merge(Compiler *c, int kwh, int any_key, TyKind *out_type);
int emit_merged_keyword_hash(Compiler *c, int kwh);
void emit_super_data_with(Compiler *c, int id, Scope *s, Buf *b);
/* Shared Data#with emitters (codegen_call_recv.c): version-entry copy-update
   and plain-Data poly-hash copy-update; return the allocated result temp id. */
int emit_data_with_entry_body(Compiler *c, int scid, Scope *vm, const char *obj, const char *ov, Buf *b);
int emit_data_with_plain_poly(Compiler *c, int scid, const char *obj, const char *ov, int raw_alloc, Buf *b);
int class_value_new_kw_handles_struct(Compiler *c, int id, int ci);
/* True when emit_ds_hash_materialize evaluates keyword code ahead of the
   call's positionals: a kwh_merged call's merged hash, or a first `**`
   operand that it materializes (which may read state mutated by a preceding
   positional argument). */
int kwh_runs_ahead(Compiler *c, Scope *m, int kwh);
/* True when the literal keys of the keyword hash `kwh` into `m` do not come
   in the order `m` binds them: a key names a keyword parameter ahead of an
   earlier key's, or the one before it again, or a keyword parameter after a
   key the `**kw` rest takes. The bindings run in parameter order, so such a
   call's arguments run first (emit_args_in_source_order). */
int kwh_out_of_order(Compiler *c, Scope *m, int kwh);
/* The arguments of a call that binds them in parameter order -- a
   Method#call, an inlined yielding initialize, or one a static check refuses
   -- evaluated in source order, keywords included and each value of a key
   written twice, into rooted temps written into `b` and pushed onto the
   g_argov overrides, for the caller to pop once it has bound the call. A
   nil value runs for its effect alone and reads as 0. A read of a variable
   a later value can give another value is taken too, as CRuby reads it at
   its place. */
void emit_args_in_source_order(Compiler *c, const int *argv, int argc, Buf *b);
/* The arguments of a call whose binding runs under another self -- an
   instance_exec's, bound where self is already its receiver -- evaluated in
   source order ahead of the switch, as emit_args_in_source_order runs them:
   each one with an effect, each that reads self (an ivar, self, a
   receiverless call), which CRuby reads as the caller's, and each read a
   later argument rebinds (`instance_exec(x, (x = 2))` binds the 1). */
void emit_args_off_self(Compiler *c, const int *argv, int argc, Buf *b);
/* ...and an argument that may raise is run too, for a check that raises once the arguments have. */
void emit_args_off_self_raising(Compiler *c, const int *argv, int argc, Buf *b);
/* emit_args_in_source_order, where the nodes `after` also run ahead of the
   binding reading the values -- a block's defaults -- and so can change what
   a read among them reads. */
void emit_args_before(Compiler *c, const int *argv, int argc, const int *after, int nafter, Buf *b);
void emit_args_before_raising(Compiler *c, const int *argv, int argc, const int *after, int nafter, Buf *b);
/* A yield's values ahead of the block's `$~` frame: where one matches or reads the registers, those that do
   something or read them run first, and so does each ahead of one that does something */
void emit_args_before_match_regs(Compiler *c, const int *argv, int argc, Buf *b);
/* emit_args_before, where a lone Range literal argument runs its ends
   into temps and stays a literal over them, for the arms that read a
   literal's ends: a `&.` call's value arm. Elsewhere, and beside other
   arguments, the Range is built where it stands, ahead of later arguments
   and an arity raise: `s&.slice(at(1)..at("a"), at(4))` raises before
   at(4) runs. */
void emit_args_before_range_ends(Compiler *c, const int *argv, int argc, Buf *b);
/* Would a binding that renders each value in place, in parameter order,
   read one out of CRuby's order? Two values with an effect -- one's setup
   drains ahead of the other's bind -- or a read a later value, or a node of
   `after`, can change. */
int args_order_matters(Compiler *c, const int *argv, int argc, const int *after, int nafter);
/* The arguments of a call into `m` (NULL: none known), run first, in source
   order, into `b` as emit_args_before runs them, when its binding would run
   one out of CRuby's order; 1 when they ran, for the caller to pop the
   overrides once it has bound the call. A binder renders each value, and
   each default it fills at the call site, at its parameter's slot, and
   hoists the ones the slot roots ahead of the call statement, where they
   ran before the arguments left in place. So the arguments run first when
   its keywords are out of the parameters' order (kwh_out_of_order), when a
   read among them is one a later value or such a default can change
   (read_rebound_by: `m(@v, k: f(2))`, `m(v, k: (v = 2))`), when such a
   default reads a variable an argument can change (`g(@y = 2)` into
   `def g(a = @y, b)`), when a value with an effect sits beside a default
   with one (the default runs after every argument), and when a call with
   keywords, bound by name, passes two values with an effect (`m(lg(1),
   k: ls(2))`). Positionals alone are sequenced where emit_args_filled
   hoists them. A call whose keywords run ahead (kwh_runs_ahead) runs its
   arguments first already. */
int emit_args_before_binding(Compiler *c, Scope *m, const int *argv, int argc, Buf *b);
/* Stage supplied arguments and an effectful nil block before defaults. */
int emit_args_before_nil_block(Compiler *c, int id, Scope *m, const int *argv, int argc);
/* Can the node `after` give a variable the value `x` reads another value?
   A local by assigning it, or, when a proc or block assigns its cell
   (LocalVar.proc_rebinds), by anything that may call that proc
   (subtree_may_run_proc); an
   instance, global or class variable by any effect. A value built of reads
   (`[x, 2]`) asks it of each; a block reads when it runs. A node bound to a
   temp the binder marked as run first (view_ran_first) reads that temp: no. */
int read_rebound_by(Compiler *c, int x, int after);
/* ...of the variables x's own code reads, whatever x is bound to: whether
   `after` can give the variable itself another value. A write back to the
   variable asks it (aset_recv_rebinds_only): a receiver read first into a
   temp still has its variable rebound by the key or value. */
int read_code_rebound_by(Compiler *c, int x, int after);
/* Whether the key or value of `x[key] = val` may give the local or instance
   variable `x` reads another value (read_code_rebound_by) and cannot mutate it,
   so a store reads the receiver first and leaves the new binding; 0 for
   any other receiver (codegen_call_recv.c). */
int aset_recv_rebinds_only(Compiler *c, int recv, int key, int val);
/* Whether the key or value of `x[key] = val` may mutate the local or
   instance variable `x` reads, or move its String into a shared handle: it
   reads the variable, an instance variable's makes a call, or a proc that
   captures the local may run. */
int aset_recv_may_mutate(Compiler *c, int recv, int key, int val);
/* The receiver of such a store, read into a rooted temp in g_pre, ahead of
   any prelude its key or value moves there (1); inline without g_pre (0). */
int emit_aset_recv_read(Compiler *c, int recv, Buf *b);
/* The slot a boxed receiver's store-back writes: the variable itself for a
   local or an instance variable held in a temp (the call ran on the held
   value: an argument run first, a class dispatch's receiver), any other
   receiver as it is read. */
void emit_recv_slot(Compiler *c, int recv, Buf *b);
int emit_ds_hash_materialize(Compiler *c, Scope *m, int kwh, TyKind *out_type);
/* The TypeError CRuby raises for a `**` operand that is neither a Hash, nil
   nor convertible with #to_hash, emitted into g_pre ahead of any keyword
   check: a settled kind of another class raises outright, and a boxed one
   (TY_POLY) is checked at run time on `val`, its evaluated value, which a
   user object's #to_hash converts for its effect alone. */
void emit_kw_splat_conv_check(Compiler *c, TyKind t, const char *val);
/* The boxed `**` operand held in the temp named `tmp` converted where it
   stands, the temp then holding what binds: nil, a Hash, or the Hash a user
   object's #to_hash answered; anything else raises the TypeError. */
void emit_kw_splat_conv_temp(Compiler *c, const char *tmp);
/* Can method_missing handle a boxed object with no #to_hash? */
int kw_splat_user_may_convert(Compiler *c);
/* A `**` operand of a kind that is no Hash but can still be nil at run time
   -- a nilable Integer or Float slot's nil, a pointer-backed kind's
   NULL -- or that is true or false, which CRuby's TypeError names by value:
   its conversion is checked on the boxed value, as a boxed one is. */
int kw_splat_checked_boxed(Compiler *c, int node);
/* A `**` operand that raises its TypeError whatever it holds: true or
   false, or a kind that is no Hash and cannot be nil. */
int kw_splat_raises(Compiler *c, int node);
/* The same conversion inline, as a statement of an enclosing `({ ... })`:
   evaluates the `**` operand `node` into `b` and checks it there, for a
   site that evaluates its arguments in its own order. */
void emit_kw_splat_operand_inline(Compiler *c, int node, Buf *b);
/* The `**` element `el` of a keyword hash as the value that binds
   (sp_kw_splat_conv's: nil or a Hash, CRuby's TypeError for anything
   else), into `b`; an anonymous `**` is the enclosing method's kwrest. 0
   with nothing emitted when there is no such kwrest. */
int emit_kw_splat_value(Compiler *c, int el, Buf *b);
void emit_ds_kwarg_check(Compiler *c, Scope *m, int kwh, int ds_hash_tmp, TyKind ds_hash_type);
void emit_kwhash_verify(Compiler *c, Scope *m, int hash_tmp, TyKind hash_type, Buf *out);
void emit_ds_param_extract(Compiler *c, Scope *m, int i, int ds_hash_tmp,
                           TyKind ds_hash_type, Buf *out);
/* analyze-side helpers also called from codegen (defined in analyze_util.c /
   analyze_scope.c; canonical declarations live in analyze_internal.h) */
int is_arith_op(const char *op);
int is_cmp_op(const char *op);
int local_all_writes_empty_array(Compiler *c, Scope *sc, const char *name);
int builtin_read_ignores_block(const char *nm);
int builtin_ignores_block_at(Compiler *c, int id, const char *nm);
int yield_chain_block_unused(Compiler *c, int id);
int boxed_row_has_block(Compiler *c, int id, const char *nm);
int call_block_arg_callable(Compiler *c, int id);
int json_to_json_drops_block(Compiler *c, int id);   /* analyze_infer.c */
int call_ignored_block_drops(Compiler *c, int id);
int call_block_reaches_no_method_missing(Compiler *c, int id);
TyKind infer_builtin_self(Compiler *c, int self_cls);   /* analyze_infer.c: a reopened builtin's self kind */
int builtin_recv_arity_span(const char *name, int *lo, int *hi);
int builtin_recv_owner_classes(const char *name, const char **out, int cap);
int poly_splat_keyed(const char *name);
int an_yield_site_builtin_answer(Compiler *c, int id, TyKind kind, TyKind *out);
int an_bop_facts(Compiler *c, const struct BuiltinOp *op, int id);
const struct BuiltinOp *an_bop_row_for_kind(Compiler *c, int id, TyKind rt);
#ifndef POLY_ROW_KINDS
#define POLY_ROW_KINDS
/* A builtin kind a boxed value answers its own rows for: the class CRuby counts its arguments by, and the run-time
   test of the box (the temp, up to three times) */
typedef struct { TyKind kind; const char *cls, *test; } PolyRowKind;
extern const PolyRowKind poly_row_kinds[];   /* ended by a NULL cls */
int poly_kind_answers(Compiler *c, const PolyRowKind *p, const char *name);
#endif
const struct BuiltinOp *poly_kind_row(Compiler *c, TyKind k, const char *name, int argc, int has_block);   /* analyze_infer.c */
TyKind reduce_empty_seed_kind(Compiler *c, int id);   /* analyze_infer_recv.c: an empty `[]` reduce seed's Array kind */
int an_user_defines_method(Compiler *c, const char *name);
int oa_name_may_be_removed(Compiler *c, const char *sn);
int an_struct_members_of_class_value(Compiler *c, int recv, TyKind rt);
int an_rational_conv_maybe(Compiler *c);   /* the program may give an object a to_r or to_int Kernel#Rational calls (analyze_infer.c) */
int an_rational_operand_own_conv(Compiler *c, TyKind t);   /* a Kernel#Rational operand that converts through its own to_r or to_int (analyze_infer.c) */
int an_rational_operand_conv_free(Compiler *c, TyKind t);   /* a Kernel#Rational operand no number that no program #to_r or #to_int reaches (analyze_infer.c) */
int an_complex_operand_no_number(Compiler *c, TyKind t);   /* a Kernel#Complex operand that is no number (analyze_infer.c) */
int an_complex_operand_object(Compiler *c, TyKind t);      /* a Kernel#Complex operand that is a program object (analyze_infer.c) */
int an_rational_conv_maybe(Compiler *c);   /* the program may give an object a to_r or to_int Kernel#Rational calls (analyze_infer.c) */
int an_rational_operand_no_number(Compiler *c, TyKind t);   /* a Kernel#Rational operand that is no number (analyze_infer.c) */
int an_aliases_name(Compiler *c, const char *a, const char *b);
int an_enum_own_find_index(Compiler *c, int id);
/* Can no method of the program take `name`: no def of it or of method_missing, and no alias, define_method, attr_* or Struct / Data member that names it (or names a method only the run time knows)? */
int an_name_binder_free(Compiler *c, const char *name);
int an_scopes_named_first(Compiler *c, const char *nm);
int an_scopes_named_next(Compiler *c, const char *nm, int s);
int an_scopes_named_top_def(Compiler *c, const char *nm);
int block_given_tail_then_last(Compiler *c, int last);
int call_forwards_own_block(Compiler *c, int cid);
int is_blk_param_call(Compiler *c, int node, int mi);
int is_yield_or_blk_param_call(Compiler *c, int node);
int nt_subtree_yields(const NodeTable *nt, int id, int in_blocks);
int ie_block_body(Compiler *c, int blk);
int sclass_value_call(Compiler *c, int id);
void refuse_sclass_reflect_call(Compiler *c, int id);
int scope_body_last(Compiler *c, int mi);
int yield_in_result_position(Compiler *c, int id);
TyKind an_self_node_type(Compiler *c, int id);
int return_in_lambda(Compiler *c, int rid);
int method_user_override_recv(Compiler *c, int node);
/* arg1's kind and whether a one-argument Range literal's own bound is
   Float-typed -- see the canonical declaration in analyze_internal.h,
   where it is defined (analyze_infer.c). const-safe, so this file's own
   const Compiler* call sites can use it too. */
void ty_recv_call_extra_args(const Compiler *c, const int *av, int argc,
                              TyKind *arg1, int *range_has_float_bound);
int node_is_empty_container(Compiler *c, int node);
int empty_container_copy_recv(Compiler *c, int node, int *frozen_out);
int emit_call_block_arg_stmt(Compiler *c, int id, Buf *b, int indent);   /* codegen_call.c */
int emit_output_block_arg(Compiler *c, int id, Buf *b, int indent);   /* codegen_call.c */
void emit_block_arg_check_staged(Compiler *c, int id, Buf *b);   /* codegen_call.c */
/* The `&` argument of call id to a method that ignores its block (Dir[]), which CRuby still converts after the
   arguments: its conversion (a to_proc, the TypeError) as statements into b, ahead of the call, where the operand
   only reads or the arguments run nothing; 0 where both act. Nothing for one checked ahead already
   (emit_call_non_proc_block). */
int emit_ignored_block_arg(Compiler *c, int id, Buf *b);   /* codegen_call.c */
/* Hold the `&` argument `block` of a call as a rooted Proc temp inside the
   call's expression, and answer the temp. An inlined body can resolve it to a
   literal, a real proc parameter or no block at all (a NULL temp). */
int emit_block_proc_temp(Compiler *c, int block, Buf *b);   /* codegen_call.c */
int call_unchecked_block_arg(Compiler *c, int id);         /* codegen_call.c */
void emit_block_given_test(Compiler *c, int id, Buf *b);   /* block_given?'s answer as a C condition (codegen_call_kernel.c) */
int an_empty_container_kind(Compiler *c, int b);
int an_empty_operand_kind(Compiler *c, int b);
int an_bare_empty_container(Compiler *c, int b);
TyKind ffi_spec_to_ty(const char *spec);
TyKind ffi_ret_to_ty(const char *spec);
int ffi_int64_boxes(const char *spec);
int range_float_begin(Compiler *c, int recv);
void emit_block_param_from_boxed(Compiler *c, const char *pname, TyKind pt, const char *src, const LocalVar *lv, Buf *b);
int emit_rest_pack_kwh(Compiler *c, int from, int pos_argc, const int *argv, int kwh, Buf *b);
void emit_rest_pack_typed(Compiler *c, TyKind at, int from, int pos_argc, const int *argv, Buf *b);
/* Hold a call's fresh rest array `text` in a temp declared and rooted in the
   enclosing frame (g_pre), assigned in place; `boxed` for a poly slot. */
void emit_rest_held(int boxed, const char *text, Buf *out);
int rest_kwh_tail(Compiler *c, Scope *m, int kwh, int pos_argc);
int rest_bind_argc(Compiler *c, Scope *m, int kwh, int pos_argc);
int yield_value_diverges(Compiler *c, int mi);
int yield_boxed_site(Compiler *c, int mi);
int node_is_scope_tail(Compiler *c, int mi, int id);
int kwh_gathers(Compiler *c, Scope *m, int kwh, const int *argv, int pos_argc);
int emit_kwh_spread_arg(Compiler *c, int kwh, Buf *b);
int kwh_positional_slot(Compiler *c, Scope *m, int kwh, int pos_argc);
int kwh_arg_param(Compiler *c, Scope *m, int pos_argc);
/* An anonymous `*` forwarding the enclosing method's rest: its C expression. */
int emit_anon_rest_ref(Compiler *c, int splat, Buf *buf);
int splat_operand_ok(Compiler *c, int node);
void emit_splat_operand_array(Compiler *c, int node, Buf *b);
void emit_one_arg(Compiler *c, int arg, int boxed, Buf *b);
void emit_array_elem_at(TyKind at, int tmp, int elem_idx, Buf *b);
void emit_array_elem_sure(TyKind at, int tmp, int elem_idx, Buf *b);
void emit_rest_from_splat_and_argv(int tmp, TyKind at, int from_idx, Compiler *c, int argv_from, int pos_argc, const int *argv, Buf *b);
int is_descendant(Compiler *c, int k, int anc);
int class_builtin_superclass(Compiler *c, int i);   /* codegen.c */
const char *arysub_array_ctype(Compiler *c, int cid);   /* codegen.c: an Array subclass's Array struct (#7449) */
void arysub_box_id(Compiler *c, TyKind t, Buf *b);   /* the cls_id an object's box carries */
int program_has_arysub(Compiler *c);
int class_puts_to_ary(Compiler *c, int site, int op, int cls);   /* codegen.c: an instance of cls or a class below it answers the to_ary puts node site asks of op */
/* a call of a === or == method of scope ws, tested as `if` tests its answer */
void emit_eqq_answer_cond(Compiler *c, Scope *ws, const char *call, Buf *b);
void emit_obj_switch_key(Compiler *c, int tv, Buf *b);   /* codegen.c: a class switch's key, Array subclasses included */
void emit_attr_switch_key(Compiler *c, int tv, const char *attr, int frz, Buf *b);   /* codegen_call.c: ... and a rescued value's, for a write of attr (frz: a frozen one's raises) */
int user_init_copy_off_at(Compiler *c, int id, int k, int clone);   /* codegen.c: the copy hook the boxed dup runs for k is not the one call id has */
int emit_user_init_copy_at(Compiler *c, int id, int k, int clone, const char *copy, const char *orig_box, const char *orig_ptr, Buf *b);   /* codegen.c: that one's call */
void emit_str_kind_test(Compiler *c, const char *name, StrOwnVis vis, Buf *b, const char *vfmt, ...) __attribute__((format(printf, 5, 6)));   /* codegen.c: the test that the boxed value named by the printf-formatted C text is a String, a String subclass with its own `name` left to the class switch */
/* a call Array answers on an Array subclass instance (#7449), as an
   expression or as a statement (codegen_call_array.c) */
int emit_arysub_call(Compiler *c, int id, Buf *b);
int builtin_reopen_call_closed(Compiler *c, int id);   /* a private or protected method of a builtin class, reopened or below, that call id names with a receiver */
int word_in_sclass_body(Compiler *c, int id);   /* does a word stand in a `class << x` body that is emitted where it stands? */
int emit_arysub_call_stmt(Compiler *c, int id, Buf *b, int indent);
const char *class_builtin_superclass_name(Compiler *c, int i);   /* codegen.c */
int class_builtin_ancestor_public(Compiler *c, int k, const char *qm);   /* codegen_call.c */
int class_builtin_parent(Compiler *c, int cid);      /* codegen.c */
int class_chain_root(Compiler *c, int cid);   /* codegen.c: the topmost program class above cid */
int class_includes_module(Compiler *c, int cid, int mod);   /* call_plan.c */
int an_class_includes_enumerable(Compiler *c, int ci);   /* analyze.c */
int class_is_user_numeric(Compiler *c, int cid);  /* codegen.c */
void emit_numeric_subclass_arms(Compiler *c, const char *v, int exact, Buf *b);  /* codegen_call.c */
void emit_exc_box_isa_arms(Compiler *c, int cid, const char *v, int exact, int *first, Buf *b);  /* codegen_call.c */
int dispatch_impl_count(Compiler *c, int call, int cid, const char *name);   /* call_plan.c */
/* would the shared switch of a dispatch on cid, whose chain has no method of
   name, raise ArgumentError for call's arguments ahead of the switch, where
   self of a class without one raises the plan's miss (cplan_dispatch_miss)?
   Then each arm judges the count for itself: the plan's CP_PER_ARM. Not
   when the plan has no miss to raise, nor when a descendant answers through
   an attr reader or writer, which has no arm of its own: those keep the
   shared switch */
int dispatch_count_misfits(Compiler *c, int call, int cid, const char *name);
/* Do `given` positionals not fit method `m`? Answers 1 with CRuby's
   ArgumentError message in `msg`; 0 when they fit, or when the method's
   arity is not judged (arity_unjudged). The one count rule of the direct
   call and the dispatch arm. (codegen_fold.c) */
/* Does emit_call_arity_check unconditionally raise statically (with no runtime
   splat/spread count or conversion needed) for call arguments `argv[0..argc)`
   into `m`? Writes the CRuby ArgumentError message into `msg` and returns 1,
   or 0 when the call fits or must be checked at run time. (codegen_fold.c) */
int call_static_arity_error(Compiler *c, Scope *m, int argc, const int *argv, char *msg, size_t n);
/* The arguments after self of a dispatch arm's call of user method `mi`,
   each led by ", ", when the C texts argv[0..argc) are its positionals.
   The layout of the call (arg_layout) places them. A parameter it leaves
   empty takes its default, run with `armself` (a pointer to the arm's
   object) as self, and a block slot takes NULL. What a default runs first
   goes to `pre`. `builds`, when not NULL, is 1 if the arm builds anything
   before its call (a default, a rest's Array, a `pre` statement): an arm
   of a function with unrooted operands roots them then. Answers 0, and
   emits no arguments, when argc arguments do not bind: `raise` then holds
   the statement that raises CRuby's ArgumentError in place of the call.
   An arm that cannot place the arguments (a parameter with no name, or a
   placement the layout does not give a positional call) is refused at
   compile time. A rest takes its arguments boxed, as a PolyArray: each
   text in argv must be a boxed value then. (codegen_fold.c) */
int emit_implied_entry_test(Compiler *c, int mi, int undefined, Buf *b);
/* The test, to b, under which a call of method mi, of which only the run
   time tells whether it is there, counts its arguments: a conditional
   dispatcher's selector, by the arms that run a definition
   (cplan_disp_count_arms), or a version entry's cells
   (cplan_count_cells). 0, writing nothing, where the count is always
   taken. (codegen_call.c) */
int emit_count_guard_test(Compiler *c, int mi, Buf *b);
void emit_zero_arg_boxed_call(Compiler *c, int mi, const char *self, Buf *b);
/* Does `given` arguments into m fail its count rule? Then msg holds CRuby's
   ArgumentError message. (codegen_fold.c) */
int arity_count_error(Compiler *c, Scope *m, int given, char *msg, size_t n);
int emit_arm_args_text(Compiler *c, int mi, const char *armself, const char *const *argv, int argc,
                       Buf *pre, Buf *out, int *builds, char *raise, size_t rn);
/* emit_arm_args_text, the rest parameter taking the rooted sp_PolyArray *
   rest_arr (the arguments past the others, which argv does not hold) */
int emit_arm_args_text_rest(Compiler *c, int mi, const char *armself, const char *const *argv, int argc,
                            const char *rest_arr, Buf *pre, Buf *out, int *builds, char *raise, size_t rn);
/* The statements that run reopened initialize im on the exception C expression self
   with the C text msg_c (a const char *) as its one argument; 0: no arm for its
   first parameter's type. (codegen.c) */
int emit_reinit_init_text(Compiler *c, int im, const char *self, const char *msg_c, Buf *out);
/* The same for a native construction (msg_c NULL: no message given; nilable: msg_c may be NULL, a nil given;
   call_id >= 0: the call whose block the initialize takes). (codegen.c) */
int emit_reinit_init_text_ex(Compiler *c, int im, const char *self, const char *msg_c, int nilable, int call_id, Buf *out);
/* Can running the node `id` assign self's instance variable `iv`, self an
   instance of class `cls` (-1: none known) or of one below it? `depth`
   counts the self calls followed into their methods (0 at the call site);
   1 when it cannot tell. */
int subtree_may_write_ivar(Compiler *c, int id, const char *iv, int cls, int depth);
int block_call_takes_class_dispatch(Compiler *c, int id);
void emit_dispatch(Compiler *c, int cid, const char *name, const char *selfptr, int argsNode, int blk_node, Buf *b);
void emit_delegated_dispatch(Compiler *c, int id, int recv, int cid, const char *delegate,
                             const char *selfptr, int argsNode, int blk_node, Buf *b);
TyKind disp_delegated_ret(Compiler *c, int id, int recv, int cid, const char *name,
                          int use_conv, int *oint_out);
/* emit_dispatch for call `id` (mi its method on dispatch_cid), boxed where
   the call is typed boxed and the dispatch answers a narrower type */
void emit_dispatch_for_call(Compiler *c, int id, int dispatch_cid, int mi, const char *selfptr, Buf *b);
int emit_reader_override_dispatch(Compiler *c, int id, int cid, const char *name, const char *selfptr, const char *reader, TyKind reader_ty, int reader_h, int reader_oint, Buf *b);
int reader_override_arms(Compiler *c, int id, int cid, const char *name, TyKind reader_ty);
int reader_override_handle_arms(Compiler *c, int id, int cid, const char *name, int boxed);
int operand_may_change_string(Compiler *c, int n);
/* One class's arm of a dispatch switch, written apart (arm_texts_flush) */
typedef struct { int k; Buf t; } ArmText;
void arm_texts_flush(Compiler *c, ArmText *a, int n, Buf *b);
ArmText *arm_text_next(ArmText *a, int *n, int *cap, int k);
int emit_reader_override_handle(Compiler *c, int id, int cid, const char *name, const char *selfptr,
                                const char *reader, int boxed, Buf *b);
TyKind reader_override_ty(Compiler *c, int id, int cid, const char *name);
int emit_tap_then_expr(Compiler *c, int id, Buf *b);
int recv_is_const(const Compiler *c, const NodeTable *nt, int recv, const char *name);
int emit_ctor_yield_inline(Compiler *c, int id, int ci, const char *rtid, Buf *b);
int emit_env_args_before(Compiler *c, int id);
/* env_delete_block_value is declared in compiler.h (defined in analyze_util.c). */
void emit_call(Compiler *c, int id, Buf *b);
/* The class value of builtin class `name` (codegen_call_class.c): its
   reopening's index when the program reopens it, else its id and name */
void emit_builtin_class_value(Compiler *c, const char *name, Buf *b);
const char *rtconst_prog_fn(Compiler *c);     /* the function answering the program's sp_RtConstProg (lib/sp_rtconst.h) */
const char *cg_boot_name_fn(Compiler *c);     /* ...whether a name is a top-level constant CRuby defines at boot */
void emit_rtconst_list(Compiler *c, int ta, const char *cls, int inherit, Buf *b);
void emit_builtin_class_init(Compiler *c, const char *name, Buf *b);
int  emit_builtin_scoped_const(Compiler *c, int par_id, const char *par_nm, const char *nm, Buf *b);
/* codegen_expr.c: the function, made once, that looks a builtin class's constant up by a name known at run time:
   int f(sp_Class k, const char *name, int inherit, int def, sp_RbVal *out) */
const char *builtin_const_table_fn(Compiler *c);
void emit_const_missing_arms(Compiler *c, int id, const char *cls, int tr, Buf *b);   /* codegen_expr.c: v::X's const_missing arms */   /* codegen_expr.c: Float::INFINITY, Process::WNOHANG */
void emit_cv_canon(Compiler *c, Buf *b, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
/* Does a method of the program's stand behind a record class's own `members` or `keyword_init?` (name)
   for a class value that is no record class (Object's, Kernel's)? Then the sp_cls_* answer is asked of
   a record class alone (sp_cls_record_p), and another class value takes that method. Asked at call id, or
   with id -1 for the program, by the dispatch that defines sp_cls_record_p (codegen.c) */
int  cls_record_obj_fallback(Compiler *c, int id, const char *name);
/* The C test that boxed value _t<tv> is a class value the generated sp_cls_* answer of record-class
   name `name` (members, keyword_init?) answers: any class value, or with cls_record_obj_fallback a
   record class's alone (codegen.c) */
void emit_cls_record_test(Compiler *c, int id, const char *name, int tv, Buf *b);
/* A builtin call the builtin-op table covers (codegen_ops.c): 1 when it
   emitted the call, 0 to keep falling through the chain. */
struct BuiltinOp;
typedef struct {
  int id, recv, argc;
  TyKind rt;
  const char *name;
  const struct BuiltinOp *op;
  const char *rtext;   /* the receiver's C when the caller already rendered it */
  int t0;              /* a temp the caller took for the family ($T), or 0 */
  const int *argv;     /* the operands, when the call node does not hold them (a bare super's parameters); NULL: its own */
} BopCtx;
/* Emit the selected Kernel operation over supplied operands, such as the
   parameters of a forwarding super. */
int emit_builtin_op_operands(Compiler *c, int id, const struct BuiltinOp *op, const int *argv, int argc, Buf *b);
int emit_builtin_handle_call(Compiler *c, int id, Buf *b);
int emit_builtin_boxed_fallback(Compiler *c, int id, int recv, const char *name,
                               const char *rtext, TyKind slot, Buf *b);
int emit_builtin_op(Compiler *c, int id, int recv, TyKind rt, const char *name, Buf *b);
/* The answer of call id's Kernel row (BOP_KERNEL, cplan_dispatch_row) for a
   dispatch's default arm, boxed when the slot is a poly (ret); the operands
   ran ahead, those with a side effect read their natmp temps atmp (NULL: they
   are bound already; an operand past them has not run). 0 and nothing written when the row does not emit. */
int emit_builtin_kernel_dispatch_arm(Compiler *c, int id, const char *name, TyKind slot, Buf *b);
int emit_dispatch_row_answer(Compiler *c, int id, const int *atmp, int natmp, TyKind ret, Buf *b);
int emit_builtin_op_unguarded(Compiler *c, int id, int recv, TyKind rt, const char *name, Buf *b);
/* the same, the receiver already rendered as rtext by a family that renders
   it once before its own arms */
int emit_builtin_op_text(Compiler *c, int id, int recv, TyKind rt, const char *name,
                         const char *rtext, Buf *b);
/* the same, for a row rendered as one arm of a boxed dispatch, which the
   node's --plan-check comparison leaves to the arm's own record; t0 the
   dispatch's temp for the row's $T, or 0 */
int emit_builtin_op_arm_text(Compiler *c, int id, int recv, TyKind rt, const char *name,
                             const char *rtext, int t0, Buf *b);
/* the same, the answer boxed into b by the row's result kind (0: no arm) */
int emit_builtin_op_arm_boxed(Compiler *c, int id, int recv, TyKind rt, const char *name, Buf *b);
/* the same, with the temp t0 the family took before its arms ($T) */
int emit_builtin_op_tmp(Compiler *c, int id, int recv, TyKind rt, const char *name,
                        int t0, Buf *b);
/* emit_builtin_op over the rows of one stage (BuiltinOp.stage): a family
   whose arms sit at several places in the chain looks each place's rows up
   there; every other lookup reads stage 0 */
int emit_builtin_op_stage(Compiler *c, int id, int recv, TyKind rt, const char *name,
                          int stage, Buf *b);
/* Call id, named name, on builtin class cls (a constant receiver's name),
   emitted through its class-side row (cplan_builtin_class_row): 0 when no
   row of the class's singleton chain emits it */
int emit_builtin_class_op(Compiler *c, int id, const char *cls, const char *name, Buf *b);

int view_push_iteration(Compiler *c, int block, TyKind kind, int pair);
/* codegen_view.c: a node's cached type overridden for one nested emission.
   view_push answers a token for the matching view_pop; a recovery point
   saves view_mark() and view_unwind()s back to it after a refusal.
   view_depth() counts the views of nodes open. */
typedef struct { int depth, bindings; } ViewMark;
int view_push(Compiler *c, int id, TyKind t);
/* A block binding, or -1 if the settled binding already applies. */
int view_push_binding(Compiler *c, int block, const ArmBinding *binding, const int *bb, int bn);
/* A borrowed CallPlan, erased here to avoid a circular header dependency.
   *node is in/out; -1 matches any open conversion and receives its node. */
int view_push_conversion(Compiler *c, int node, const void *plan);
const void *view_conversion(Compiler *c, int *node);
/* A mark for view_unwind, including the fallback's later argument bindings. */
ViewMark io_builtin_view_open(Compiler *c, int node);
/* A delegate keeps the dispatch selected for the original call. A
   replacement also asks for the method version live at this site. A swap
   (slice -> []) or index-ctor ([] -> new) stands in for an in-place node
   name rename during re-entry. */
typedef enum { TARGET_DELEGATE, TARGET_REPLACE, TARGET_SWAP, TARGET_INDEX_CTOR } ViewTarget;
int view_push_target(Compiler *c, int node, const char *name, ViewTarget kind);
const char *view_target(Compiler *c, int node, int replacement_only);
const char *view_call_name(Compiler *c, int node);
const char *view_swap_target(Compiler *c, int node, int include_index_ctor);
const char *view_swap_name(Compiler *c, int node);
int view_is_index_ctor(Compiler *c, int node);
static inline int comp_index_ctor(Compiler *c, int id) {
  return nt_int(c->nt, id, "index_ctor", 0) != 0 || view_is_index_ctor(c, id);
}
/* Collector proc parameter-list override (emit_collector_proc), dedit visibility
   opening (emit_dedit_site), and safe-nav suppression (emit_exc_user_method_reenter). */
int view_push_proc_params(Compiler *c, int block, int pn);
int view_proc_params(const Compiler *c, int block);
int view_push_dedit_open(Compiler *c, int id);
int view_push_sn_hide(Compiler *c, int id);
int view_push_ref(Compiler *c, int id, const char *key, int child);
/* A Class-valued receiver that names class ci for this emission; the class,
   or -1 with no such view open (the read marks the entry with what the
   emitter answers from, ELAB_GAIN_*: view_class_is_read) */
int view_push_class_is(Compiler *c, int node, int ci);
int view_class_is(Compiler *c, int node, unsigned reads);
int view_push_core_class_is(Compiler *c, int node, int bid);
const char *view_core_class_is(Compiler *c, int node, unsigned reads);
unsigned view_class_is_read(int tok);
/* A String bang's builtin transform borrows its wrapper's receiver.
   A substitution block publishes its own match temp back to that wrapper.
   match_decl holds the wrapper's declaration when the loop can run
   inside a nested statement expression. */
typedef struct {
  char plain[64];
  int nil_tested, own_match, matched, match_decl;
  int handle, bytes, length;
} StrTransform;
int view_push_str_transform(Compiler *c, int id, StrTransform *t);
StrTransform *view_str_transform(const Compiler *c, int id);
int view_own_match(const Compiler *c, int id);
void emit_str_transform(Compiler *c, int id, const char *bang, StrTransform *t, int boxed, Buf *b);
void emit_str_bang_transform(Compiler *c, int id, const char *bang, StrTransform *t, int mark, Buf *pre, int indent, Buf *b);
/* an element write whose index the header cache's joint guard tested
   (view_range_tested answers RANGE_TESTED_INDEX, or 0), and with
   RANGE_TESTED_OPND its right-hand side's nil too */
enum { RANGE_TESTED_INDEX = 1, RANGE_TESTED_OPND = 2 };
int view_push_range_tested(Compiler *c, int id, int tested);
int view_range_tested(Compiler *c, int id);
void view_nil_test_written(Compiler *c, int recv);   /* the guard of emit_nil_target_own's arm wrote its test */
void emit_as_equality(Compiler *c, int id, int condition, Buf *b);
int emit_delegated_equality(Compiler *c, int id, int negate, Buf *b);
int view_type_top(int node, TyKind *kind);   /* the open type view on node, if any */
void view_pop(Compiler *c, int tok);
int view_depth(void);
/* A transform changes the call itself, not its operands. */
int view_depth_beside(const Compiler *c, int id);
/* node `id`'s type with no view open, asked without recording it (codegen_util.c) */
TyKind cg_natural_type(Compiler *c, int id);
TyKind cg_arm_type(Compiler *c, int id);
ViewMark view_mark(void);
/* The arm context a poly dispatch's builtin arm re-enters the call under,
   pushed and popped like a view (view_push_arm / view_pop) and put back by
   view_unwind: the node whose dispatch declines its own re-entry (the
   method dispatch's g_pd_skip, the block dispatch's g_prbd_skip), and
   g_poly_builtin_arm, under which no user class owns a name. send_split
   prevents a boxed send's class arm from splitting the same call again;
   each_inline and each_dispatch name the call a boxed `each` split is
   emitting the inline and the dispatch arm of (cplan_each_split), so
   neither arm splits it again. gap_watch names the call an arm emits to
   see whether a builtin answers it, and the gap of that call
   (emit_unrouted_gap) sets *gap_hit: the builtin declined it. A gap of
   another call in the arm's text (in a block the arm splices, an operand)
   is that call's own raise, which the arm runs. facts_call is 1 + the id of a call emitted whole
   as the builtin's, by its mark or because the class facts leave it alone
   (cplan_builtin_call): a call in its operands or its block is no part
   of that arm (emit_call_inner). arm_cls names the builtin
   class every value of a builtin arm is (String's pre-arm), NULL where the
   arm takes any builtin's value: the class whose lookup decides whether
   the arm's call reaches the program's Object method
   (cplan_arm_object_target). dsend names the innermost dynamic send being
   emitted (emit_dynamic_send), a frame on its caller's stack that links the
   ones it is emitted inside of: an arm that reaches a yielding method
   expands its body, which may hold the same send, and the send is not
   emitted again inside its own arms. count_arm is set while a count's arm
   of a builtin's generic entry is emitted (bi_generic_fn). rt_switch names
   the innermost class-value `new` switch whose arms are being written
   (emit_class_value_new_switch), linked to the ones it is written inside
   of: a site class's constructor argument that writes one's class id
   (rtclass_arg_text) marks it read, and the switch binds the id only then.
   masgn_back names, for multiple assignment mw read for its value, the
   boxed temp _t<tv[i]> (0 for none) the value answers element i from:
   the writer dispatch of that element's store sets it to what it stored
   (masgn_el_back_kind). root_arm names the class of the dispatch whose default arm is being written when that
   arm runs a top-level def or Object's method (cplan_self_root_override), else -1: such a method takes no self,
   or self boxed; the arm's arguments are written with it cleared (emit_dispatch_arm_text). root_split is one past
   the call whose builtin default follows its root method's (emit_poly_root_split0), 0 for none: every value there is
   of a class with a builtin method of the name, so the arm reaches no Object method. */
typedef struct DsendFrame { int id, depth, via, *copies; const struct DsendFrame *up; } DsendFrame;
typedef struct MasgnBack { int mw, n; const int *tv; } MasgnBack;
struct SwitchRtId;
typedef struct { int pd_skip, prbd_skip, builtin_arm, facts_call, send_split, each_inline, each_dispatch, gap_watch; int *gap_hit; const char *arm_cls;
                 const DsendFrame *dsend; int count_arm; struct SwitchRtId *rt_switch; const MasgnBack *masgn_back; int root_arm;
                 int blank_slate_id; int native_handle_node; int at_checked; int root_split;
                 int ext_recv; const char *ext_name; } ArmCtx;
extern ArmCtx g_arm;
/* Is call `id` the one emitted as the builtin default arm of its own dispatch (ArmCtx: the dispatch's skip node, under
   the builtin-arm reading)? */
static inline int view_builtin_arm_call(int id) { return g_arm.builtin_arm && g_arm.pd_skip == id; }
static inline int native_handle_wanted(const Compiler *c, int id) {
  if (id < 0) return 0;
  return g_arm.native_handle_node == id && repr_of(c, id).kind != RK_BOXED;
}
/* Whether emit_call_lifted wraps call `id`'s handle result in sp_strbuf_read(...). */
static inline int call_lifted_reads_bytes(Compiler *c, int id) {
  return !native_handle_wanted(c, id) && repr_of(c, id).as_ty == TY_STRING && repr_native_call_handle(c, id);
}
int view_push_ie_body(Compiler *c, int body, int cls, int call, int discard);
int view_push_arm(int pd_skip, int prbd_skip, int builtin_arm);
/* the arm context with node's native sp_String * handle requested (ArmCtx.native_handle_node; -1 for none), popped by view_pop */
int view_push_native_handle(int node);
/* The builtin index read already guarded for #at or an endpoint query. */
int view_push_at_checked(int id);
/* the arm context with the boxed receiver of a call of the name asked for a host's own method (sp_ext_sub_recv);
   -1 and NULL for none */
int view_push_ext_recv(int recv, const char *name);
int ext_sub_receiver(Compiler *c, int id, const char **name);
int ext_sub_ahead(Compiler *c, int recv);
int ext_sub_receiver_now(Compiler *c, int recv);
int ext_sub_class_views(Compiler *c, int id, int recv, int *views);
int emit_ext_sub_copy(Compiler *c, int id, int recv, Buf *b);
int kw_lone_on(const Compiler *c);
void emit_kw_lone_copy(Compiler *c, TyKind dt, int dst, TyKind st, const char *src, Buf *b);
void emit_kw_lone_merge(Compiler *c, TyKind dt, int dst, TyKind st, const char *src, Buf *b);
int emit_ext_sub_literal_max(Compiler *c, int id, Buf *b);
static inline int ext_classes_on(void) { return g_ext_classes && *g_ext_classes; }
int emit_ext_param_check(Compiler *c, int ci, int si, const char *name, const char *ex, const char *slot, int p, Buf *b);
void emit_ext_keyword_checks(Compiler *c, int ci, int si, const char *kw, Buf *b);
void emit_ext_param_back(unsigned long long back, const char *const *slots, const char *res, Buf *b);
void emit_ext_sub_asked(Compiler *c, int recv, const char *name, int ahead, Buf *b);
/* the arm context with call id's gap watched into *hit (ArmCtx.gap_watch), popped by view_pop */
void view_push_builtin_probe(int id, int *hit);
int view_push_gap_watch(int id, int *hit);
/* the arm context with frame f the innermost dynamic send (ArmCtx.dsend), popped by view_pop */
int view_push_dsend(const DsendFrame *f);
/* the arm context with switch s the innermost class-value `new` switch (ArmCtx.rt_switch), popped by view_pop */
int view_push_rt_switch(struct SwitchRtId *s);
/* the arm context with b the assignment's boxed element temps (ArmCtx.masgn_back), popped by view_pop */
int view_push_masgn_back(const MasgnBack *mb);
/* the arm context with cid the class of the dispatch whose root arm is being written (ArmCtx.root_arm; -1 for none), popped by view_pop */
int view_push_root_arm(int cid);
/* A node pinned to one face kind for the inference asked under it,
   pushed and popped like a view (view_pop) and put back by view_unwind
   (face_of, analyze.h). */
int view_push_face(int node, TyKind kind);
/* One token for the cached receiver type and its inference pin.
   A retype allows nested faces, as for a Range subclass. */
int view_push_typed_face(Compiler *c, int node, TyKind kind, int retype);
/* the statement whose prelude buffer `pre` is open (emit_with_prelude), and
   the innermost such statement: 0 when none is open. view_push_stmt answers
   -1 (nothing to pop) when the stack is too deep to take one. */
int view_push_stmt(int node, const void *pre);
int view_stmt_top(int *node, const void **pre);
/* Whether anything in statement `stmt` can bind the local `name` that the
   read `read` (inside it) names: 1 also when the statement is unknown (< 0),
   binds a local the walk cannot name, or the read is not in its subtree. */
int stmt_may_rebind_local(Compiler *c, int stmt, int read, const char *name);
/* A node bound to the text emit_expr writes for it instead (g_argov_*):
   view_bind answers the binding's slot; view_unbind(n) drops every binding
   from slot n up. */
int view_bind(int node, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
/* As view_bind, to the temp _t<t> that the binder assigned the node's value
   (or a conversion of it) before any read of the binding: the slot records
   ARGOV_RAN. view_bind_temp_form records whether it carries a nil bit.
   view_bind_temp_read binds `reader(_t<t>)` for a reader that only reads the
   temp (sp_strbuf_read, sp_unbox_class). */
int view_bind_temp(int node, int t);
int bind_poly_arg_temp(Compiler *c, int v, TyKind held, int tn);   /* a dispatch temp, read as its oint where it holds a nilable number boxed */
/* A materialized receiver. Close both binding and type with view_unwind. */
ViewMark view_bind_typed_temp(Compiler *c, int node, int temp, TyKind type);
/* One group per call. Start with NULL and unwind to the call's view_mark. */
typedef struct BoxedTemps BoxedTemps;
void view_hold_boxed_temp(Compiler *c, int node, int temp, BoxedTemps **group);
int view_bind_temp_form(int node, int t, int optional);
int view_bind_temp_read(int node, const char *reader, int t);
/* Bind node, a copy of node `of`, as `of` is bound; nothing where it is not. */
void view_bind_as(int node, int of);
void view_unbind(int n);
/* Newest binding of this exact node, or -1. Valid until the view changes. */
int view_slot_for(int node);
/* Visible binding of an expression or its parenthesized value. */
int view_value_slot(Compiler *c, int v);
/* The bindings of method m's own nodes, out of sight while the copy of m's
   body that `call` splices is emitted: they are an enclosing copy's. A
   yielding method is spliced at each call, and a block given to one call
   may call the method again (`M.f { M.f { 1 } }`), so the second copy is
   emitted inside the first, at the first's `yield`, with the same node
   ids. An argument the first ran ahead into a temp (emit_arg_temp) is still
   bound there, and the second read that temp for its own argument and
   never ran it. The call's own operands are the caller's and stay bound.
   Answers how many it parked, for view_bind_unpark; a refusal's
   view_unwind puts them back with the views. */
int view_bind_park(Compiler *c, const Scope *m, int call);
void view_bind_unpark(Compiler *c, int n);
/* Is node `node`'s latest binding to a temp the binder marked as run first
   (view_bind_temp)? Its read is then that plain temp: it runs nothing,
   allocates nothing and reads no variable a sibling can rebind, whatever the
   node's own shape. */
int view_ran_first(int node);
/* ...and the binder rooted that temp for as long as the binding lives
   (view_hold): emit_args_filled_argv's handle temps and the boxed temps
   hoist_dispatch_args roots. */
int view_held(int node);
/* ...and the temp's text, or NULL when the node's latest binding is not held:
   an argument that renders as it is passed on as that temp. */
const char *view_held_text(int node);
/* The temp the binding at `slot` names is rooted for as long as the binding
   lives. Called by the binder that rooted it, right after view_bind_temp.
   Only a ran-first slot takes it. */
void view_hold(int slot);
/* A call with keywords, one splat and only plain keywords reads the splat after the positionals that follow it. */
int call_reads_splat_late(Compiler *c, const int *argv, int argc, int kwh);
/* The runtime's copy of an Array splat operand of type at, NULL where there is none; and hold that copy of the
   Array operand x ran into, binding x to it from g_argov mark start. */
const char *splat_copy_fn(TyKind at);
void emit_splat_copy(Compiler *c, int x, int start);
/* ...and the temp is a String handle (an sp_String *), not the bytes. */
static inline void emit_argov_handle(int slot, Buf *b) {
  const char *t = g_argov.text[slot];
  if (g_argov.flag[slot] & ARGOV_HANDLE) { buf_puts(b, t); return; }
  int ht = g_argov.temps[slot].read_handle;
  if (ht >= 0) { buf_printf(b, "_t%d", ht); return; }
  if (text_diverges(t)) { buf_printf(b, "((void)(%s), (sp_String *)NULL)", t); return; }
  buf_printf(b, "sp_strface_h_bytes(%s)", t);
}
void view_hold_handle(int slot);
/* The node's latest binding is held, and its temp is a String handle. */
int view_held_handle(int node);
/* Mark the ran-first binding at `slot` as retained by an outer emitter after
   the inner call returns (e.g. emit_setter_assign_value returning its RHS
   temp): the value is aliased rather than single-use fresh storage. */
void view_retain(int slot);
int view_retained(int node);
int view_copied(int node);
void view_mark_copied(int node, int start);
/* A receiver used as an lvalue must not write into a trial operand. */
void emit_recv_lvalue(Compiler *c, int node, Buf *b);
int view_store_since(int first);
/* A constant receiver's read effect already ran for the enclosing emission. */
int view_const_read_done(Compiler *c, int id);
int view_push_const_read(Compiler *c, int id);
/* A constant receiver's held slot is named by _p<temp> for the enclosing emission. */
int view_const_slot(Compiler *c, int id);
int view_push_const_slot(Compiler *c, int id, int temp);
/* A node emitted where its value is thrown away (emit_expr_for_effect). */
int view_push_discarded(Compiler *c, int id);
int view_discarded(const Compiler *c, int id);
/* Whether a site that emits call `id`'s String handle wraps it as the bytes its
   consumer reads: no native handle was asked for, and emit_call_lifted does not
   wrap it itself. */
static inline int call_handle_read_as_bytes(Compiler *c, int id) {
  return !native_handle_wanted(c, id) && !view_discarded(c, id) && !call_lifted_reads_bytes(c, id);
}
/* call_handle_read_as_bytes of a call to the program's method mi, which answers its String as a handle: a call that
   is not boxed (its consumer boxes the method's answer by the method's face, emit_boxed_ret_call). */
static inline int call_reads_ret_bytes(Compiler *c, int id, int mi) {
  return repr_method_ret_is_handle(&c->scopes[mi]) && repr_of(c, id).kind != RK_BOXED && call_handle_read_as_bytes(c, id);
}
/* A String receiver bound to a shadow copy of a handle's bytes (1: boxed
   face receiver; 2: held chain shadow). */
int view_push_str_shadow(Compiler *c, int id, int mode);
int view_str_shadow(const Compiler *c, int id);
/* An operand the nil arm's head already evaluated into a temp ahead of the call. */
int view_push_head_held(Compiler *c, int id);
int view_head_held(const Compiler *c, int id);
/* A rooted slot offered by a producer for one operand. Nested emissions
   can only offer a result to their own prelude and value buffers. */
typedef struct {
  Buf *pre, *value;
  size_t pre_end, value_end;
  int tmp;
} OperandResult;
int view_capture_result(OperandResult *result, Buf *pre, Buf *value);
int view_finish_result(Compiler *c, int tok);
OperandResult *view_operand_result(const Buf *value);
void emit_rooted_pre_result(Buf *b, int tmp);
/* A call receiver whose nil its nil arm has already tested (1: tested,
   2: cold out-of-range test, 3: own-guard pending, 4: own-guard written). */
int view_push_nil_tested(Compiler *c, int id, int mode);
int view_nil_tested_mode(const Compiler *c, int id);
int view_nil_tested(const Compiler *c, int id);
int view_nil_cold(const Compiler *c, int id);
/* One representation flag of node id seen as v for one nested emission,
   restored by view_pop (or view_unwind on a refusal) like a type view. */
/* Override a node's nil-narrowed type on the view stack without mutating
   c->nilnarrow[]. Popped with view_pop. */
int view_push_nilnarrow(Compiler *c, int id, TyKind t);
void view_unwind(ViewMark mark);   /* back to a view_mark(): views, arm contexts and bindings */
int emit_op_ivar_reflection(Compiler *c, const BopCtx *x, Buf *b);
/* CRuby's NameError for `sym`, a literal name that is no instance variable
   name (ivar_name_ok): `sp_raise_cls(...)`, a statement-free expression */
/* the raise alone; with the box text recv, NameError#receiver is it */
void emit_ivar_name_error(Compiler *c, Buf *b, const char *sym, int arg, const char *recv);
/* the object of class cid held in C pointer `ptr`, boxed for an error's #receiver (nil for a by-value one, which has
   no identity to answer) */
void emit_held_obj_box(Compiler *c, int cid, const char *ptr, Buf *b);
/* a call on recv (-1: none written) whose literal name argv[0] is no ivar's: the receiver and the other arguments
   run, then the NameError; tail is the dead value after it */
void emit_ivar_bad_name_call(Compiler *c, int recv, const int *argv, int argc, const char *sym, const char *tail, Buf *b);
const char *ivar_raise_tail(Compiler *c, int id);   /* that raise's dead value, in the call's C form */
int emit_exc_ivar_call(Compiler *c, int id, const char *name, int recv, Buf *b);
/* The concurrency handles' row emitters (codegen_call_concurrency.c) */
void emit_queue_new(Compiler *c, int argc, const int *argv, Buf *b);
int emit_op_thread_raise(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_thread_tls(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_mutex_sleep(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_condvar_wait(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_queue_push(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_queue_pop(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_fiber_resume(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_fiber_transfer(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_fiber_raise(Compiler *c, const BopCtx *x, Buf *b);
/* Numeric row emitters (codegen_call_numeric.c) */
int emit_round_precision_bind(Compiler *c, int node, int temp, Buf *b);
void emit_round_precision_read(int how, int temp, Buf *b);
int emit_op_rational_round(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_int_round(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_int_chr(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_int_aref(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_int_divmod(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_int_div(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_int_gcd_lcm(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_int_modulo(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_int_remainder(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_int_gcdlcm(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_int_clamp(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_int_digits(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_int_bits(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_int_ceildiv(Compiler *c, const BopCtx *x, Buf *b);
int emit_negative_int_power(Compiler *c, int id, int recv, int exp, const char *r, Buf *b);
int emit_op_int_pow(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_int_coerce(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_int_eql(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_float_to_i(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_float_clamp(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_float_fdiv(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_float_eql(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_float_eqq(Compiler *c, const BopCtx *x, Buf *b);
/* Method and Proc row emitters (codegen_call_method.c) */
/* The test of the cells an arm of a version entry runs under (the two tests
   cplan_method_arms gives it, `&&`-joined), a C truth value */
void emit_arm_cells_test(Compiler *c, const int *t, Buf *b);
int emit_op_method_unbind(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_method_super_method(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_method_bind(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_method_to_proc(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_method_name(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_method_original_name(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_method_source_location(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_method_parameters(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_method_owner(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_method_receiver(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_method_arity(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_proc_parameters(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_proc_source_location(Compiler *c, const BopCtx *x, Buf *b);
/* String row emitters (codegen_call_recv.c) */
int emit_op_str_set_n(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_str_affix_any(Compiler *c, const BopCtx *x, Buf *b);
/* Hash row emitters (codegen_call_hash.c) */
int emit_op_hash_pattern(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_pattern_all(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_default_proc(Compiler *c, const BopCtx *x, Buf *b);
const char *hash_proc_callback(TyKind rt);
int emit_op_hash_to_proc(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_aref(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_has_key(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_key(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_default(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_keys(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_dig(Compiler *c, const BopCtx *x, Buf *b);
int emit_boxed_key_list_call(Compiler *c, int id, int recv, int argc, const int *argv, const char *op, Buf *b);
int emit_op_env_values_at(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_values_at(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_subset(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_fetch(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_to_s(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_compact_bang(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_rehash(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_replace(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_set_default(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_merge_sources(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_merge_bang_many(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_shift(Compiler *c, const BopCtx *x, Buf *b);
/* Stage a fetch operand into g_pre, retaining a String key by its handle. */
int fetch_hold_operand(Compiler *c, int node);
int emit_hash_lookup_key_temp(Compiler *c, int key, TyKind kt, int tk, Buf *b);
/* Open a delete expression, binding its key to tk. Return the held receiver. */
int emit_hash_delete_operands(Compiler *c, int recv, int key, TyKind rt, int tk, int *boxed, Buf *b);
int emit_op_hash_delete(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_invert(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_flatten(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_to_a(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_nil_recv(Compiler *c, const BopCtx *x, Buf *b);
int emit_hash_has_value(Compiler *c, int recv, int arg, TyKind rt, const char *hn, int poly,
                        const char *name, Buf *b);
int emit_op_hash_sort(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_first(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_take(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_drop(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_assoc(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_hash_compact(Compiler *c, const BopCtx *x, Buf *b);
/* Range row emitters (codegen_call_numeric.c) */
int emit_op_range_clone(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_range_freeze(Compiler *c, const BopCtx *x, Buf *b);
/* Array row emitters (codegen_call_array.c) */
int emit_op_array_bsearch(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_shift_n(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_cycle_n(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_last(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_join(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_pack_buffer(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_sort_bang(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_slice_bang_range(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_plus(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_setop(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_intersect_p(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_replace(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_minmax(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_sort(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_uniq(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_fill(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_nmin(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_sum0(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_boxed_array_count(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_compact_bang(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_flatten(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_insert_n(Compiler *c, const BopCtx *x, Buf *b);
int emit_scalar_array_transpose(Compiler *c, int id, int recv, TyKind rt,
                                const char *name, int argc, Buf *b);
int emit_op_float_rationalize(Compiler *c, const BopCtx *x, Buf *b);
int rationalize_eps_is_number(TyKind et);
void emit_rationalize_eps_raise(Compiler *c, int arg, Buf *b);
void emit_rationalize_eps_float(Compiler *c, int arg, TyKind et, Buf *b);
int emit_op_string_scan_checked(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_string_aset(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_string_insert(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_string_clear(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_string_slice(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_string_append_as_bytes(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_string_concat_list(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_string_prepend_list(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_string_bytesplice(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_string_dedup(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_string_lines(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_string_casecmp(Compiler *c, const BopCtx *x, Buf *b);
void emit_string_casecmp(Compiler *c, int recv, int arg, int predicate, Buf *b);
void emit_string_lines_array(Compiler *c, int recv, int argc, const int *argv, Buf *b);
int emit_op_string_scrub_block(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_transpose(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_nil_recv(Compiler *c, const BopCtx *x, Buf *b);
int recv_never_nil(Compiler *c, int recv);
int nil_recv_open(Compiler *c, int recv, const char *rtext, const char *ctype, const char *vt, int root, Buf *b);
void nil_recv_check(const char *name, int t, Buf *b);
void nil_recv_close(const char *name, int t, int has_value, Buf *b);
int emit_op_array_assoc(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_combination(Compiler *c, const BopCtx *x, Buf *b);
int combinator_kind(const char *name);
int emit_op_array_product(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_values_at(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_fetch_values(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_fetch_values0(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_pred0(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_dig_n(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_sum1(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_concat(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_block_index(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_delete(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_each_index(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_extreme(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_find(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_prepend(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_index_v(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_cycle_endless(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_slice_groups(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_join_str(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_pred_class(Compiler *c, const BopCtx *x, Buf *b);
/* IO's class-side rows and io/console's writer (codegen_call_io.c) */
int emit_op_kernel_string(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_kernel_conv(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_kernel_numeric(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_kernel_format(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_kernel_rand(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_kernel_input(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_kernel_process(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_kernel_introspect(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_kernel_output(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_kernel_flow(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_kernel_raise(Compiler *c, const BopCtx *x, Buf *b);
/* A raise point's frame as `SP_RS(file, line, label)` (a release build's
   backtrace): label the raising builtin method's, or NULL for the frame the
   code at id runs in; 0 where none is kept (codegen_call_exception.c) */
int emit_raise_site(Compiler *c, int id, const char *label, Buf *b);
int emit_source_site(Compiler *c, int id, const char *label, Buf *b);
void emit_key_not_found_open(Compiler *c, int id, Buf *b);   /* Hash#fetch's KeyError, with its frame */
void emit_int_divmod_open(Compiler *c, int id, const char *op, const char *fn, int divisor, Buf *b);   /* Integer#/, #%, #div, #modulo, #divmod (sp_idiv / sp_imod), with their frame */
int emit_int_div_site(Compiler *c, int id, const char *op, int divisor, Buf *b);
int emit_op_kernel_require(Compiler *c, const BopCtx *x, Buf *b);
/* The emitter of Kernel's function `name` (a row of bop_kernel_fn) that renders at `stage` of the emission chain,
   over call id with receiver recv (-1: none): the row bop_kernel_fn answers for the call's count and block. 0 and nothing written when no row has the call or its
   emitter declines it: the chain goes on. */
int emit_kernel_fn(Compiler *c, int id, int recv, const char *name, int stage, Buf *b);
int emit_op_io_for_fd(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_io_select(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_io_copy_stream(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_io_sysopen(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_class_new(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_io_ioctl_list(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_io_set_winsize(Compiler *c, const BopCtx *x, Buf *b);
/* A typed array receiver of a compare (`ck` "cmp") or a blockless sum (`ck`
   "sum"), wrapped in the runtime's nil check where the array can hold nil
   (codegen_call_recv.c) */
void emit_nil_ck_recv(Compiler *c, int recv, TyKind rt, const char *ck, int float_seed, Buf *b);
void emit_elem_boxed_text(Compiler *c, int recv, TyKind rt, const char *arr, const char *idx, Buf *b); /* a held array's element boxed, a nil slot nil */
/* whether an Integer or Float array receiver can hold nil, and
   whether analyze marked it so (codegen_call_recv.c) */
int elem_nil_sentinel(Compiler *c, int recv, TyKind rt);
int elem_nil_marked(Compiler *c, int recv, TyKind rt);
/* fn(recv, value, count) for Fiber#resume / #transfer, fn(value) for
   Fiber.yield (recv NULL) (codegen_call.c) */
void emit_fiber_pass_call(Compiler *c, const char *fn, const char *recv,
                          int argc, const int *argv, Buf *b);
/* Thread#raise / Fiber#raise on the receiver text rtext (codegen_call.c) */
void emit_concurrency_raise(Compiler *c, const char *rtext, int argc, const int *argv,
                            const char *ctype, char pfx, const char *fn, Buf *b);
/* Decode a CallNode's positional arguments: sets *argc and returns the argv
   array (NULL when the node has no arguments). Shared by the call emitters. */
/* call_args is an inline alias to nt_call_args in node_table.h. */
int require_is_computed_any(Compiler *c);   /* codegen_call.c: any reachable computed require CallNode */
int poly_shl_root_slot(Compiler *c, int recv);   /* the boxed local/ivar a << chain starts at, or -1 */
/* Emit `node` into a fresh buffer and return it (caller reads .p, frees it).
   Collapses the `Buf b; memset(&b,0,sizeof b); emit_expr(c,node,&b);` idiom. */
Buf expr_buf(Compiler *c, int node);
/* Receiver-typed method-call emitters (codegen_call_recv.c). Each returns 1 if
   it handled the call and emitted into `b`, else 0 (emit_call falls through). */
int emit_arg_type_guards(Compiler *c, int id, Buf *b);
int emit_builtin_arity_guard(Compiler *c, int id, Buf *b);
int emit_hash_new_arg_guard(Compiler *c, int id, Buf *b);
int emit_hash_new_arg_guard_boxed(Compiler *c, int id, Buf *b);
int emit_hash_new_capacity_wrap(Compiler *c, int id, Buf *b, int boxed);
void emit_hash_new_capacity_check(Compiler *c, int cap, Buf *b);
int emit_blockless_enumerator(Compiler *c, int id, Buf *b);
int emit_string_line_operands(Compiler *c, int recv, int argc, const int *argv,
                             int *receiver, int *separator, int *keywords, int *count, Buf *b);
int emit_string_line_loop_start(int receiver, int separator, int keywords, int count,
                                const char *method, Buf *b);
void emit_string_line_enum(Compiler *c, int id, int recv, int argc, const int *argv, Buf *b);
int str_each_recv_shares(Compiler *c, int recv);
int str_each_enum_keeps(Compiler *c, int id);   /* a String iterator's Enumerator holds the handle */
int str_enum_h_made(Compiler *c);                   /* ...does the program make one anywhere */
int emit_unresolved_call(Compiler *c, int id, Buf *b);
int class_size_hooked(Compiler *c, int k);   /* codegen.c */
int program_range_sub_each(Compiler *c);   /* has the program a subclass of Range with an #each of its own? */
void emit_range_sub_walk(Compiler *c, int site, int tv, Buf *b);
void refuse_top_def_on_other_self(Compiler *c, int id, const char *name);
/* The raise of a receiverless call on an object self that an undef stops:
   CRuby's NameError for a bare name, NoMethodError otherwise, naming self
   as it runs, after the arguments. */
int emit_self_undef_raise(Compiler *c, int id, Buf *b);
/* the NoMethodError with the call's arguments where a face's accept test rejects a held boxed receiver (codegen_call_recv.c) */
void emit_face_miss_args(Compiler *c, const char *ok, const char *name, int tr, int argc, const int *argv);
/* ...and ahead of a builtin name's route, where a boxed variable holds a bare Object.new or BasicObject.new */
void emit_plain_obj_miss_args(Compiler *c, int id, Buf *to, int indent);
/* An argument whose reading runs nothing and cannot raise: a literal or a variable's read (codegen_call_recv.c) */
int face_arg_plain(Compiler *c, int a);
/* The NoMethodError of call id on a nil receiver, naming its plain arguments (codegen_call_nil.c) */
int emit_nil_recv_args_raise(Compiler *c, int id, const char *name, Buf *b);
int emit_array_call(Compiler *c, int id, Buf *b);
int emit_array_splat_mutator(Compiler *c, int id, Buf *b);
void emit_gather_call_args(Compiler *c, const int *argv, int argc, int ta, Buf *b);
void emit_str_insert_text(Compiler *c, int arg, Buf *b);
/* Shared source list for Hash#merge, merge! and update. A negative
   receiver refers to the boxed self of a method on Hash. */
void emit_hash_merge_held(Compiler *c, const char *name, TyKind rt, int tr, int count,
                          int args, int tp, Buf *b);
int emit_hash_merge_sources(Compiler *c, int id, int recv, TyKind rt, Buf *b);
int emit_hash_call(Compiler *c, int id, Buf *b);
int emit_scalar_call(Compiler *c, int id, Buf *b);
int emit_object_dispatch_call(Compiler *c, int id, Buf *b, int cid, int mi,
                              const char *name, int recv, TyKind rt);
/* Is node id one the parser made, or a copy of one? */
int node_from_source(Compiler *c, int id);
/* A call of a name every object answers (`==`, `!`, `hash`) on an object whose class the record proves has undefined
   it by then: the NoMethodError, ahead of the emitters that answer those names themselves. 0: no such undef. */
int emit_object_undef_ahead(Compiler *c, int id, Buf *b);
int emit_object_call(Compiler *c, int id, Buf *b);
int emit_native_object_protocol(Compiler *c, int id, Buf *b);
/* The C test for "temp _t<tmp> of kind t holds nil" (want_nil) or "holds a
   non-nil value" (!want_nil), spelled per kind: the int/float nil flag, a
   NULL pointer, a poly tag. Shared by the index-or/and-write forms. */
void emit_slot_nil_test(Compiler *c, TyKind t, int tmp, int want_nil, Buf *b);
int emit_native_case_eq(Compiler *c, int cond, TyKind subj_t, const char *subj_ref, Buf *b);
/* exc_um_only_acc is declared in builtin_names.h. */
int exc_own_acc(Compiler *c, const char *name);   /* call_plan.c */
int exc_um_reentered(int id);
int exc_um_state_reader(int id, const char *name);
int emit_value_recv_call(Compiler *c, int id, Buf *b);
int range_redefines(Compiler *c, int id, const char *name);
int range_has_boxed_bound(Compiler *c, int range);
void emit_range_bound_cover(Compiler *c, int range, int arg, const char *held, Buf *b);
int emit_range_call(Compiler *c, int id, Buf *b);
int emit_boxed_class_aref(Compiler *c, int id, Buf *b);
int emit_poly_call(Compiler *c, int id, Buf *b);
int str_pattern_always_wrong(Compiler *c, int node);
int emit_boxed_recv_call(Compiler *c, int id, Buf *b);
int diagnose_eval_call(Compiler *c, int id);
int emit_text_eval_hole(Compiler *c, int id, Buf *b);
int diagnose_unsupported_call(Compiler *c, int id);
int cls_value_owns_name(Compiler *c, int id, const char *name);
int diag_user_defines(Compiler *c, int id, const char *name);
int emit_object_ivar_list(Compiler *c, int recv, int cid, Buf *b);
void emit_exc_user_cls_id(const char *p, Buf *b);
void emit_object_ivar_remove(Compiler *c, int id, int recv, const char *held, TyKind rt, int cid, const char *sym, Buf *b);
/* instance_variable_get with a computed name (#8219, codegen_call_recv.c):
   the name as an sp_sym, its NameError check, the read by name over a
   class's ivars, and the whole call on a receiver of a known class */
void emit_ivar_get_by_name(Compiler *c, int k, const char *objp, const char *syv, const char *out, const char *boxv, Buf *b);
void emit_member_get_by_name(Compiler *c, int k, const char *objp, const char *syv, const char *out, const char *boxv, Buf *b);
int  emit_object_ivar_get_computed(Compiler *c, int id, const char *objp, int recv, int cid, int arg, Buf *b);
void emit_ivar_reflect_answer(Compiler *c, int id, const char *ivn, Buf *b);
void emit_ivar_set_by_name(Compiler *c, int k, const char *obj, const char *syv, const char *val, const char *boxv, Buf *b);
void emit_member_set_by_name(Compiler *c, int k, const char *obj, const char *syv, const char *val, const char *boxv, Buf *b);
void emit_ivar_defined_by_name(Compiler *c, int k, const char *objp, const char *obj, const char *syv,
                               const char *out, Buf *b);
void emit_class_ivar_by_name(Compiler *c, int tv, const char *syv, char op, const char *bst, Buf *b);
/* the body of an attr reader's (w 0) or writer's thunk of class ci for ivar
   ("@x"), after a signature line naming self and argv (codegen.c) */
void emit_attr_ivar_thunk_body(Compiler *c, int ci, int w, const char *ivar, Buf *thunks);
/* The run-time method table of a send by a run-time name (codegen_dsend.c,
   SPINEL_DSEND=table at compile time): whether the program's sends may go
   through it; whether the table answers name for every class (no row of it
   needs its send's own case); a send's note that it called sp_dsend_dyn;
   and the table, its entries, its miss function and its installer
   (sp_dtab_install), written once the sends are. */
int dsend_table_on(Compiler *c);
int dsend_table_ready(Compiler *c);   /* ...on, its rows built (the first send asks) */
int dsend_table_answers(Compiler *c, const char *name);
int dsend_table_has_mm(Compiler *c);   /* ...and a program method_missing the misses reach */
void dsend_table_note_use(Compiler *c);
int dsend_table_used(Compiler *c);
void emit_dsend_table(Compiler *c, Buf *b);
/* the cells the table's guarded rows read, each handed to keep (call_plan.c's settlement) */
void dsend_table_cells(Compiler *c, void (*keep)(Compiler *, const char *));
int dsend_builtin_name(Compiler *c, const char *n);   /* a builtin answers the name, on some value or class value */
int  emit_object_ivar_defined_computed(Compiler *c, int recv, int cid, int arg, Buf *b);
int  emit_object_ivar_remove_computed(Compiler *c, int id, int recv, int cid, int arg, Buf *b);
int  emit_object_ivar_set_computed(Compiler *c, int id, int recv, int cid, int arg, int value, Buf *b);
void emit_computed_ivar_ids(Compiler *c, const char *syv, Buf *b);
void emit_ivar_set_id(Compiler *c, int id, Buf *b);
int emit_object_ivar_call(Compiler *c, int id, const char *name, int recv, TyKind rt,
                          int cid, int argc, const int *argv, Buf *b);
const char *case_map_suffix(Compiler *c, int argc, const int *argv);
int emit_op_poly_case_options(Compiler *c, const BopCtx *x, Buf *b);
int user_defines_or_reads(Compiler *c, const char *name);
int user_answers_call(Compiler *c, int id, const char *name);
/* does an instance method of that name call super? (codegen_call.c) */
int user_defines_calls_super(Compiler *c, const char *name);
int user_plain_class_defines(Compiler *c, const char *name);
int splat_mutator_block_ok(Compiler *c, int id);
int poly_cls_value_owns(Compiler *c, int id, const char *name);
int poly_cls_value_may_arm(Compiler *c, int id, const char *name);
int base_arg_may_gc(Compiler *c, int arg);
void emit_base_arg(Compiler *c, int arg, int t, char *bv, size_t n, Buf *b);
int string_reopen_defines(Compiler *c, int id, const char *name);
int native_class_defines(Compiler *c, const char *name);
const char *array_index_bad_class(Compiler *c, int id);
/* the poly dispatch helpers other files read; the rest of its helpers
   are in codegen_poly.h */
int  poly_redispatch_kind(Compiler *c, int id, const char *name, int argc);
int  face_arg_misfit(Compiler *c, unsigned kind, int arg);
int  face_args_misfit(Compiler *c, int id, unsigned kind);
int poly_ostruct_member_call(Compiler *c, int id);
int poly_name_cmethod_claimed(Compiler *c, const char *name);
/* Does CRuby take argc arguments to cls#name, by the instance arity table
   (sp_builtin_arity_spec_tbl)? 1 for a name the table has no row for. */
int builtin_arity_admits(const char *cls, const char *name, int argc);
void warn_unrouted_call(Compiler *c, int id, const char *what);   /* codegen_util.c */
void refuse_served_in_place(Compiler *c, int id, const char *msg);
int emitted_nomethod_token(const char *txt); /* codegen.c */
int coerce_const_raise(const char *txt, const char *zero, Buf *b, int node); /* codegen.c */
int emitted_no_method(const char *txt);      /* codegen.c */
int comp_has_anon_struct_class(Compiler *c);   /* codegen_call_method.c */
int order_operand_inert(Compiler *c, int call, int op, int is_recv);   /* order_plan.c */
/* ...and the count it expects when it does not (NULL when it admits it) */
const char *builtin_arity_expected(const char *cls, const char *name, int with_block, int argc,
                                   char *exp, size_t n);
/* The arity table's class for a row's receiver kind, or NULL: the kinds the
   table probes a receiver of (a stream's are File's). */
const char *bop_spec_class(TyKind k);
void emit_complex_coerce(Compiler *c, int node, Buf *b);
void emit_brk_wrapped_call(Compiler *c, int id, Buf *b);
/* 1 if a break-carrying call at `id` can skip the serial-addressed setjmp
   scope (every break in its block is a same-function goto); 0 if it needs
   the real sp_brk_push/setjmp/sp_brk_throw wrapper, which -- like a begin/
   rescue's setjmp -- makes a local written before the throw and read after
   indeterminate unless declared volatile (see begin_volatile_names). */
int brk_wrapper_light(Compiler *c, int id);
/* The break scope of one arm of a switch, whose landing hands the value to
   the light wrapper `to` around the switch; t numbers the scope's names. */
void emit_brk_arm_scope(int t, const char *to, Buf *b);
int brk_wrapper_surely_light(Compiler *c, int id);
int is_lazy_run_region(Compiler *c, int id);   /* a fused lazy chain's terminal whose loop may stand in an ensure region (lazy_pipe_region_open) */
int is_enum_stream_walk(Compiler *c, int id);
int is_enum_pull_walk(Compiler *c, int id);
void emit_array_splice(Compiler *c, int id, int recv, TyKind rt, int start_node, int len_node, int range_node, int rhs_node, Buf *b);
/* A held Array or String index in one dispatch arm. Close with view_unwind. */
ViewMark bind_boxed_index_arm(Compiler *c, int node, int temp, TyKind kind);
int aset_range_held(Compiler *c, TyKind rt, const int *argv);
int emit_poly_array_ordered_set(Compiler *c, int recv, const int *argv, int statement, Buf *b);
void emit_aset_range_held(Compiler *c, int id, int recv, TyKind rt, const int *argv, Buf *b);
int frange_index_view(Compiler *c, int id, ViewMark *save);
int splice_to_ary_mi(Compiler *c, int op, TyKind rhs_ty);
TyKind emit_splice_to_ary_src(Compiler *c, int id, int rhs_node, TyKind rhs_ty, int mi, int ta, Buf *b, Buf *out);
void emit_to_ary_dispatch(Compiler *c, int id, int op, int cid, const char *selfptr, Buf *out);
int emit_boxed_to_ary(Compiler *c, int id, int op, int src, Buf *b, int indent);
struct CplanToAry;   /* (call_plan.h) */
/* The conversions of the boxed value v (an lvalue) to the Array the
   classes ks[0..n) answer, each as vs[i] says (cplan_boxed_to_ary_classes),
   every test led by the C condition text guard (empty, or ending in
   " && "); an unrooted v holds the answer through a rooted temp */
void emit_boxed_to_ary_arms(Compiler *c, const int *ks, const struct CplanToAry *vs, int n, const char *guard, const char *v, int rooted, Buf *b, int indent);
/* The boxed answer of to_ary method mi, of class defc's, called on the
   program object the sp_RbVal v holds (sp_obj_to_ary's arm): into b. */
void emit_obj_to_ary_call(Compiler *c, int mi, int defc, const char *v, Buf *b);
int scope_has_return(Compiler *c, int scope_idx);
int emit_inline_call_x(Compiler *c, int id, Buf *b, int indent, int as_expr);
int emit_inline_call(Compiler *c, int id, Buf *b, int indent);
/* The default arm of the switch call id takes between top-level def mi and
   its overrides: mi's body spliced with the call's block, its value in
   _t<rtmp>. 0, with nothing written, where the splice declines. */
int emit_root_arm_splice(Compiler *c, int id, int mi, Repr slot, int rtmp, Buf *b);
int emit_poly_recv_block_dispatch(Compiler *c, int id, Buf *b, int indent);
int emit_poly_recv_block_value(Compiler *c, int id, Buf *b);
int is_block_call(Compiler *c, int id);
int yield_hands_no_value(Compiler *c, int node);
int operand_hands_no_value(Compiler *c, int node);
int is_blockless_block_param_call(Compiler *c, int id);
const char *blockless_block_param_call_name(Compiler *c, int id);
void emit_missing_block_call(Compiler *c, int id, Buf *b);
void emit_block_invoke_h(Compiler *c, int site, Buf *b, int indent, int as_expr, TyKind want_ty, int want_h, int want_oint);
void emit_block_invoke(Compiler *c, int site, Buf *b, int indent, int as_expr, TyKind want_ty);
typedef struct BiRen {
  int cs_nren, bi_nren, cnt, parked, ie_exec;
  RenCopy k;
  int caller;   /* a yield's block: its defaults run on the caller's self */
} BiRen;
void bi_block_side(BiRen *r);
void bi_method_side(BiRen *r);
void emit_block_kw_binds(Compiler *c, int blk, int ykw, Scope *bsc, Buf *b, int indent,
                         int as_expr, BiRen *bi);
void emit_block_binds(Compiler *c, int blk, const int *yargs, int yc,
                      Buf *b, int indent, int as_expr, BiRen *bi);
int block_binds_gathered(Compiler *c, int blk);
int emit_single_yield_binds(Compiler *c, int blk, int value, Buf *b, int indent, int as_expr);
int emit_boxed_step_binds(Compiler *c, int blk, const char *vals, Buf *b, int indent, int as_expr);
void emit_yield_proc_call(Compiler *c, int site, TyKind result_ty, Buf *b, int indent, int as_expr);
void emit_yield_proc_call_h(Compiler *c, int site, TyKind result_ty, int result_h, Buf *b, int indent, int as_expr);
int emit_inline_expr(Compiler *c, int id, Buf *b);
void emit_fresh_str_elem_param(Compiler *c, int block, const char *param, const char *local,
                               const char *bytes, Buf *b);
void emit_str_elem_param(Compiler *c, int block, const char *param, const char *local, const char *element, Buf *b);
/* Bind the one value a builtin yields, C text `value` of the given type, to
   the block's parameters: a first parameter `param` (`orig` as the program
   spells it), a rest, or whatever else the block takes. A numeric walk's
   value is one number even when the slot is boxed (a Rational, a wide
   Integer, or a step with runtime-dependent types). */
void emit_scalar_member(Compiler *c, int block, const char *orig, const char *param,
                        TyKind type, const char *value, Buf *b, int indent);
void emit_iter_param_assign(Compiler *c, int block, const char *p0_orig, const char *p0_ren, TyKind src_type, const char *src_expr, Buf *b, int indent);
void emit_loop_body(Compiler *c, int body, Buf *b, int indent);
int emit_iteration_stmt(Compiler *c, int id, Buf *b, int indent);
int emit_array_filter_loop(Compiler *c, int recv, int block, TyKind rt, const char *name,
                           Buf *b, int indent, int *tr, int *torig, int *twp);
void emit_synth_line_marker(Buf *b);
/* --ext-init / --ext-entry (library emission, docs/internals/ext-design.md):
   when g_ext_init_name is set, codegen emits `void <name>(void)` in place of
   main, entries go non-static, and g_ext_header_text carries the generated
   header for main.c to write beside the C. */
void emit_interp(Compiler *c, int id, Buf *b);
void emit_puts_one(Compiler *c, int arg, Buf *b, int indent);
void emit_print_one(Compiler *c, int arg, Buf *b, int indent);
/* Kernel's output function call id as a statement: recv is its receiver as emitted, -1 for a bare call or a send
   whose target is Kernel's function (emit_kernel_fn, cplan_send_kernel_fn); 0 for any other receiver */
int emit_output_call(Compiler *c, int id, int recv, Buf *b, int indent);
int output_tail_drops_block(Compiler *c, int id);
/* a bare rand, srand or putc, or a require: a call with a value that its statement form does not leave */
int stmt_form_drops_value(Compiler *c, int id);
/* The runtime printer of p's line: the counted one where a class of the program defines inspect, whose text may hold a NUL. */
const char *p_line_fn(Compiler *c);
void refuse_unredirected_output(Compiler *c, int id);   /* a bare print past a reassigned $stdout */
int kernel_loop_body(Compiler *c, int id, int blk);   /* Kernel#loop's block body; refuses a `&x` left as written */
void emit_system_call(Compiler *c, int id, const int *argv, int argc, Buf *b);
int int_value_plain(Compiler *c, int node);   /* an Integer that can never be nil */
int emit_output_spilled(Compiler *c, int id, const char *name, int argc, const int *argv, Buf *b, int indent);
int emit_io_frozen(Compiler *c);   /* the program calls freeze on an IO */
void emit_assign(Compiler *c, int id, Buf *b, int indent);
void emit_op_assign(Compiler *c, int id, Buf *b, int indent);
int emit_array_op_assign(Compiler *c, const char *lval, TyKind t, const char *op, int v, Buf *b);
int emit_scalar_op_assign(Compiler *c, const char *lval, TyKind t, const char *op,
                          int v, int capture, int lhs_nil, int lhs_plain, Buf *b);
const char *poly_pow_fn(TyKind rt);   /* sp_poly_pow, or sp_poly_pow_recv for a receiver that may lack `**` */
int emit_poly_op_assign(Compiler *c, const char *lval, const char *op, int v,
                        int capture, Buf *b);
void emit_poly_unboxed(Compiler *c, int node, TyKind t, const char *conv, Buf *b);
void emit_tail_recv_value(Compiler *c, int id, int rr, Buf *b);
const char *op_assign_int_conv(TyKind slot, const char *op);
void emit_cond(Compiler *c, int id, Buf *b);
int static_isa_cond(Compiler *c, int pred);
int call_on_builtin_class_missing(Compiler *c, int id);
int static_block_given_cond(Compiler *c, int pred);
void emit_if(Compiler *c, int id, Buf *b, int indent, int is_unless, int tail);
void emit_arm_cond(Compiler *c, int pred, int is_unless, Buf *b);
void emit_ladder_arm_head(Compiler *c, int pred, int is_unless, Buf *b, int indent);
void emit_case_match(Compiler *c, int id, Buf *b, int indent, int tail, int value_cr);
void emit_case_expr(Compiler *c, int id, Buf *b);
void emit_control_loop(Compiler *c, int id, Buf *b, int indent, const char *result);
void emit_return(Compiler *c, int id, Buf *b, int indent);
int rescue_chain_catches(Compiler *c, int rc, const char *const *above, int bare);
int loop_body_polls_alone(Compiler *c, int body);
int loop_pass_grows(Compiler *c, int body);   /* codegen_stmt.c */
int loop_keeps_sig_poll(Compiler *c, int body);   /* codegen_stmt.c */
void emit_step_polls(Compiler *c, int body, Buf *b, int indent);   /* codegen_iter.c */
void emit_iter_step_lead(Compiler *c, int body, int n, Buf *b, int indent);   /* codegen_fold.c */
void emit_block_fresh_locals(Compiler *c, int blk, Buf *b, int indent);
void emit_block_lead(Compiler *c, int body, int n, Buf *b, int indent);
void emit_spliced_block_fresh_locals(Compiler *c, int blk, Buf *b, int indent);
void emit_begin(Compiler *c, int id, Buf *b, int indent, const char *resultvar);
void emit_with_prelude(Compiler *c, int id, Buf *b, int indent, void (*inner)(Compiler *, int, Buf *, int));
void emit_stmt(Compiler *c, int id, Buf *b, int indent);
void emit_stmt_tail(Compiler *c, int id, Buf *b, int indent);
int tail_iter_receiver(Compiler *c, int id);
int num_iter_answers_recv(Compiler *c, int id);
void emit_stmt_inner(Compiler *c, int id, Buf *b, int indent);
int emit_ver_cell_cls_write(Compiler *c, int id, Buf *b, int indent);  /* 1 when handled: the write was emitted under its class test, or emits nothing in another class's copy of the method */
void emit_stmt_tail_inner(Compiler *c, int id, Buf *b, int indent);
void emit_stmts(Compiler *c, int id, Buf *b, int indent);
void emit_stmts_tail(Compiler *c, int id, Buf *b, int indent);
int emit_top_stmts(Compiler *c, int id, Buf *b, int indent, size_t *cuts);
/* Whether a variable of an inferred type takes a root, and the root itself,
   picking the rbval macro for boxed poly and the string one for a String. */
int ty_gc_rootable(Compiler *c, TyKind t);
void emit_gc_root_var(Compiler *c, TyKind t, const char *name, Buf *b);
void emit_gc_root_var_h(Compiler *c, TyKind t, int handle, const char *name, Buf *b);
void emit_gc_root_var_pfx_h(Compiler *c, TyKind t, int handle, const char *pfx, const char *name, Buf *b);
void emit_gc_root_tmp(Compiler *c, TyKind t, int tmp, Buf *b);
void emit_gc_root_tmp_h(Compiler *c, TyKind t, int handle, int tmp, Buf *b);
/* Does `txt` mention the temp `_t<n>` as that temp, not as a prefix of a
   longer number? (codegen_call.c) */
int text_uses_tmp(const char *txt, int n);
int ty_gc_holds_refs(Compiler *c, TyKind t);
int emit_operand_root(Compiler *c, TyKind type, int handle, int tmp, Buf *b);
void emit_gc_root_var_refs_h(Compiler *c, TyKind t, int handle, const char *name, Buf *b);
void emit_gc_root_tmp_refs_h(Compiler *c, TyKind t, int handle, int tmp, Buf *b);
void emit_gc_root_tmp_refs(Compiler *c, TyKind t, int tmp, Buf *b);
void emit_gc_root_lv_lines(Compiler *c, TyKind t, int handle, const char *name, const char *indent, Buf *b);
void emit_gc_root_lv_lines_n(Compiler *c, TyKind t, int handle, const char *name, int indent, Buf *b);
void emit_gc_root_tmp_lines_h(Compiler *c, TyKind t, int handle, int tmp, int indent, Buf *b);
/* Atomic declare + initialize + GC-root staging helpers for `_t<t>` temps.
   NULL `init` defaults to NULL (pointer/C-string) or sp_box_nil() (sp_RbVal). */
void emit_root_new(Buf *b, const char *type, int t, const char *term);
void emit_root_new_kind(Buf *b, const char *kind, const char *suffix, int t, const char *term);
void emit_root_ptr(Buf *b, const char *type, int t, const char *init, const char *term);
void emit_root_ptr_kind(Buf *b, const char *kind, const char *suffix, int t, const char *init, const char *term);
void emit_root_ptrf(Buf *b, const char *type, int t, const char *term, const char *init_fmt, ...)
    __attribute__((format(printf, 5, 6)));
void emit_root_rbval(Buf *b, int t, const char *init, const char *term);
void emit_root_rbvalf(Buf *b, int t, const char *term, const char *init_fmt, ...)
    __attribute__((format(printf, 4, 5)));
void emit_root_cstr(Buf *b, int t, const char *init, const char *term);
void emit_root_cstrf(Buf *b, int t, const char *term, const char *init_fmt, ...)
    __attribute__((format(printf, 4, 5)));
void emit_root_boxed_node(Compiler *c, int node, int t, const char *term, Buf *b);
int cg_program_cbi(Compiler *c);
void emit_hash_ident_copy(Compiler *c, TyKind dt, int dst, TyKind st, int src, Buf *b, int ind);
void emit_root_ptr_node(Compiler *c, const char *type, int node, int t, const char *term, Buf *b);
void emit_root_str_node(Compiler *c, int node, int path, int t, const char *term, Buf *b);
/* root a block-value temp where its block body has an `ensure` (codegen_fold.c) */
int emit_bv_root_h(Compiler *c, int body, TyKind t, int handle, int tmp, Buf *b);
int emit_bv_root(Compiler *c, int body, TyKind t, int tmp, Buf *b);
void emit_srange_marks(Compiler *c, const char *ref, Buf *b);
int emit_srange_walk_open(Compiler *c, int recv, int stride, int is_step, char *elem, size_t elemcap, Buf *b, int indent);
int srange_member_hop(Compiler *c, int n);
/* The receiver a blockless Enumerator maker boxes as its source: the Integer Range behind its to_a hop, else the receiver (codegen_call.c) */
void emit_enum_maker_source(Compiler *c, int recv, Buf *b);
int emit_srange_hop_row(Compiler *c, int id, int r, const char *name, Buf *b);
/* `_t<tmp>` when the node was already evaluated into that temp, else the node */
void emit_node_or_tmp(Compiler *c, int node, int tmp, Buf *b);
/* the key of a hash store, as the kind's set takes it (codegen_stmt.c) */
void emit_hash_store_key(Compiler *c, int key, TyKind rt, Buf *b);
int hash_store_hold_boxed_key(Compiler *c, TyKind rt, int key, int value);
int hash_key_removed_cvar(Compiler *c, int key);
int hash_store_must_hold(Compiler *c, TyKind rt, int recv, int key, int value);
int box_copies_struct(Compiler *c, int node);   /* boxing node copies a Rational, Complex or Range into a new cell */
int hash_key_box_beside_alloc(Compiler *c, TyKind kt, int key, int value);
TyKind hold_hash_store_key(Compiler *c, int key, TyKind rt, int temp, Buf *b);
void emit_held_hash_store_key(TyKind rt, TyKind held, int temp, Buf *b);
const char *hash_order_key(TyKind t, int tr, int ti);
const char *hash_order_val(TyKind t, int tr, int ti);
const char *hash_order_oval(TyKind t, int tr, int ti);
int emit_hash_filter_loop(Compiler *c, int recv, int block, TyKind rt, const char *name,
                          const char *rs, Buf *b, int indent, int *tr, int *torig, int *twp);
void emit_unbox_text(Compiler *c, TyKind t, const char *expr, Buf *b);
TyKind yield_site_type(Compiler *c, int node);
void emit_int_expr(Compiler *c, int node, Buf *b);
/* `sp_int _t<tk> = ` an index ahead of a cached bounds compare; `redo` is
   what the compare's out-of-range arm runs first, "" or the checked sum of
   an `x + c` whose check waited (codegen.c) */
void emit_int_index_late(Compiler *c, int node, int tk, char *redo, size_t n, Buf *b);
/* The literal c of an index `x + c` or `x - c` emit_int_index_late sums
   wrapped (no further than 2^20 from 0, not 0), in *lit; else 0. */
int index_sum_lit(Compiler *c, int node, long long *lit);
void emit_str_expr(Compiler *c, int node, Buf *b);
void emit_abort_call(Compiler *c, int msg, Buf *b);
void emit_path_expr(Compiler *c, int node, Buf *b);
void emit_path_expr_slot(Compiler *c, int node, const char *slot, Buf *b);
void emit_io_readlines_args(Compiler *c, const char *r, int path, const int *pos, int np, const char *chomp, Buf *b);
void emit_to_s_expr(Compiler *c, int node, Buf *b);
/* Converted String operands held across the call they enter (codegen.c).
   `guarded` declines the hold: the arm wrapped its body in a nil-receiver
   dispatch check, and a hoisted conversion would run before that check
   raises its NoMethodError -- CRuby never asks #to_str for a call that
   does not dispatch. */
typedef struct { Buf b; int *tmp; int n, cap; int guarded; } ConvHold;
typedef struct {
  ConvHold *hold;
  unsigned emitted;  /* implicit conversions emitted so far; read as a delta */
} CgConvState;
extern CgConvState g_conv;
/* What a refusal deferred under --defer-refusals rolls back: the text
   written since defer_mark, g_pre's, the conversion hold, the unit state.
   The caller arms g_unsup_recover with its own setjmp in between. */
typedef struct { jmp_buf outer; Buf *b; size_t len; Buf *pre; size_t pre_len; ConvHold *hold; EmitUnitState *state; int ndiag0; } DeferMark;
void defer_mark(Compiler *c, DeferMark *m, Buf *b);
void defer_rollback(Compiler *c, DeferMark *m, char *msg, size_t msz);
void defer_done(Compiler *c, DeferMark *m);
/* an arm emitted under a silent probe (codegen_call.c) */
typedef struct { jmp_buf jb; Buf *pre; int probe, open_defaults, moves; ViewMark views; ConvHold *hold; EmitUnitState *state; } ArmProbe;
void arm_probe_begin(Compiler *c, ArmProbe *p, Buf *pre);
void arm_probe_dropped(ArmProbe *p);
void arm_probe_end(Compiler *c, ArmProbe *p, int ok);
Buf *conv_hold_begin(Buf *b, int *tmp);
void conv_hold_end(int tmp);
/* nil-accepting slots ("x".split(nil), StringIO#read(nil)): no strict
   nil/true/false TypeError arm -- see emit_nilbool_conv_raise in codegen.c */
void emit_int_expr_nilable(Compiler *c, int node, Buf *b);
void emit_int_expr_bound(Compiler *c, int node, const char *none, Buf *b);
void emit_int_range_end(Compiler *c, int node, int other, const char *none, Buf *b);
void emit_str_expr_nilable(Compiler *c, int node, Buf *b);
void emit_str_expr_sep(Compiler *c, int node, Buf *b);
/* A String operand held through a later evaluation. */
void emit_str_operand_handle(Compiler *c, int node, int nil_ok, Buf *b);
void emit_str_expr_nil_ok(Compiler *c, int node, Buf *b);
/* strict with CRuby's rb_convert_type wording ("of nil into Integer") */
void emit_int_expr_conv(Compiler *c, int node, Buf *b);
void emit_to_int_expr(Compiler *c, int node, Buf *b);
void emit_seed_expr(Compiler *c, int node, Buf *b);
void emit_int_expr_offt(Compiler *c, int node, Buf *b);
/* a domain or socket type of Socket.new, Socket.pair, UDPSocket.new */
void emit_sock_family_arg(Compiler *c, int arg, int is_family, Buf *b);
void emit_sock_port_arg(Compiler *c, int arg, Buf *b);
/* TCPSocket.new(host, port, connect_timeout: t); 0 without the keyword */
int emit_tcp_connect_timeout(Compiler *c, int argc, const int *argv, Buf *b);
int emit_unresolved_coerced(Compiler *c, int node, TyKind target, Buf *b);
int emit_unresolved_into(Compiler *c, int node, Repr dest, Buf *b);
int emit_unresolved_coerced_text(Compiler *c, int node, TyKind target, const char *txt, Buf *b);
int call_answers_no_value(Compiler *c, int node);
/* `(a; f)` of no type whose tail f answers nothing (call_answers_no_value, boxed_dispatch_no_value) */
int paren_tail_answers_no_value(Compiler *c, int node);
int untyped_cond_node(Compiler *c, int node);   /* an if / unless / `||` / `&&` of no type, held boxed */
void emit_reading_no_value(Compiler *c, int id, void (*emit)(Compiler *, int, Buf *), Buf *b);
void emit_int_divisor(Compiler *c, int node, Buf *b);
int int_divisor_nonzero_const(Compiler *c, int node);   /* a divisor no / or % can raise for */
void emit_float_expr(Compiler *c, int node, Buf *b);
void emit_float_coerce_expr(Compiler *c, int node, Buf *b);
/* Emit `node` as a scalar operand: like a plain emit_expr, except an
   unresolved-constant read (which lowers to a NameError raise valued as an
   sp_Class struct) is voided and replaced by `zero` ("0" / "0.0"), so the
   raise survives but the struct never reaches an int/float slot. */
void emit_scalar_operand(Compiler *c, int node, const char *zero, Buf *b);
int emit_rooted_key_list(Compiler *c, const int *argv, int argc, Buf *b);
void emit_rooted_key_call(Compiler *c, const char *fn, const char *recv,
                          const int *argv, int argc, Buf *b);
/* Each argument form selects its conversion, storage and root together. */
typedef enum { ROOT_ARG_BOXED, ROOT_ARG_PATH, ROOT_ARG_STRING } RootArgForm;
int emit_rooted_arg_list(Compiler *c, const int *argv, int argc,
                         RootArgForm form, int *tmps, Buf *b);
/* Emit `node` with `emit` into `val`, and the setup statements the emission
   spills into g_pre into `pre` instead. A statement expression that binds a
   receiver to a temp and only then evaluates an argument places `pre` right
   before the argument's value: left in g_pre, the setup (an array literal's
   pushes) runs ahead of the whole expression, and so ahead of the receiver
   Ruby evaluates first. */
void emit_split_pre(Compiler *c, int node, void (*emit)(Compiler *, int, Buf *), Buf *pre, Buf *val);
/* The run-time test that boxed value _t<tv>, the receiver recv of a call of
   name, is of a class whose own lookup answers name ahead of Object (the
   classes cplan_send_split_owners gives: a builtin one by its class id, a
   program's by its name), written to b (NULL: counted only); with
   no_class_values, without Module's and Class's, which answer class
   values. The number of classes it tests, 0 for none. */
int emit_owner_class_test(Compiler *c, int recv, const char *name, int tv, int no_class_values, Buf *b);
void declare_local(Compiler *c, Buf *b, LocalVar *lv, int vol);
void declare_local_named(Compiler *c, Buf *b, LocalVar *lv, const char *name, int vol);
void emit_cell_shadow_store(Compiler *c, Scope *encl, const char *name, Buf *b, int indent);
int scope_has_begin(Compiler *c, int si);
/* the C type of a local declared outside emit_scope_decls, volatile when vol */
void emit_local_ctype(Compiler *c, TyKind ty, int vol, Buf *b);
void emit_local_repr_ctype(Compiler *c, Repr slot, int vol, Buf *b);
void emit_scope_decls(Compiler *c, Scope *s, Buf *b);
void emit_scope_decls_ends(Compiler *c, Scope *s, Buf *b, size_t *ends);
void emit_poly_iter_obj_normalize(Compiler *c, int site, int tv, Buf *b);
void emit_poly_iter_obj_walk(Compiler *c, int site, int tv, Buf *b);   /* the each alone, up to 1000000 values */
void emit_poly_iter_obj_reject(Compiler *c, int call, int tv, const char *name, Buf *b);
/* a boxed quantifier's element walk over _t<ta> (codegen_call_operator.c) */
void emit_poly_quantifier_walk(Compiler *c, int id, int ta, int tp, int tn, int tcnt, int ti,
                               const char *name, char *ans, size_t cap, Buf *b);
void emit_poly_iter_obj_reject_as(Compiler *c, int call, int tv, const char *name, const char *shown, Buf *b);
void emit_poly_iter_recv_reject(Compiler *c, int call, const char *name, Buf *rb, Buf *out, int indent);
void emit_method_signature(Compiler *c, Scope *s, Buf *b);
/* the names method s's entry takes its arguments by, as its signature spells them, each after ", " */
void emit_method_entry_args(Compiler *c, Scope *s, Buf *args);
void emit_method_self_ctype(Compiler *c, const Scope *s, Buf *b);   /* instance method s's self type, as its signature spells it before `self` */
/* Prune unread pure constant initializations before feature scans and emission (#10592, codegen_util.c). */
void cg_prune_unread_pure_consts(Compiler *c);
int cg_const_pruned(const Compiler *c, int ci);
int cg_const_node_pruned(int id);
int cg_node_only_pruned_const_val(const Compiler *c, int id);
int cg_has_pruned_consts(void);
int conv_reads_shared_storage(Compiler *c, int node);
int emit_array_into_poly_slot(Compiler *c, TyKind slot, int v, Buf *b);
void proc_collect_used(Compiler *c, int id, NameSet *out);
int proc_params_node(Compiler *c, int create);
const char *proc_param_name(Compiler *c, int create, int idx);
int proc_numbered_params_node(Compiler *c, int create); /* -1 unless numbered */
int proc_body_node(Compiler *c, int create);
int proc_body_has_yield(Compiler *c, int id);
int proc_body_calls_block(Compiler *c, int id);   /* a yield, or a call of the method's own &blk */
int scope_creates_returning_proc(Compiler *c, int si);
int fiber_body_uses_self(Compiler *c, int id);
/* Does the visibility check a call of a guarded name writes read self as the caller's class (dedit_caller)? */
int dedit_site_reads_self(Compiler *c, int id);
void emit_fiber_new(Compiler *c, int id, Buf *b, int as_gen, int size_node);
void emit_proc_literal(Compiler *c, int create, Buf *b);
int is_builtin_reopen(const char *name);
int is_exc_name(const char *n);
int class_is_exc_subclass(Compiler *c, int ci);
const char *class_ruby_name(Compiler *c, int ci);
const char *obj_str_cname(Compiler *c, int site, int cid, int want_inspect);
const char *obj_str_blockarg(Compiler *c, int site, int cid, int want_inspect);
void emit_class_struct(Compiler *c, ClassInfo *ci, Buf *b);
int class_needs_scan(ClassInfo *ci);
int comp_class_is_module(Compiler *c, const ClassInfo *ci);
int hv_value_class(Compiler *c, int recv);   /* analyze_infer.c (#4846) */
void emit_class_new(Compiler *c, ClassInfo *ci, Buf *b);
int emit_super_inline(Compiler *c, int id, Buf *b, int indent, int as_expr);
void emit_super(Compiler *c, int id, Buf *b);
/* ---- nil out of band: sp_oint / sp_ofloat (codegen_util.c) ----
   No bit pattern of an sp_int or an sp_float means nil. A nullable Integer
   or Float is carried as an sp_oint / sp_ofloat (value + nil flag) in a
   local, a parameter, a return, a temp, a static; an instance ivar keeps its
   sp_int field and a byte in the object's iv__nilb. One predicate decides
   a node's C value (node_is_oint); emit_expr always yields the plain scalar
   and emit_oint_expr the oint form. */
/* the C spellings for the Integer (TY_INT) or Float (TY_FLOAT) kind */
const char *oint_ctype(TyKind t);   /* "sp_oint" / "sp_ofloat" */
const char *oint_nil(TyKind t);     /* "sp_oint_nil()" / "sp_ofloat_nil()" */
const char *oint_of(TyKind t);      /* "sp_oint_of" / "sp_ofloat_of" */
const char *oint_val(TyKind t);     /* "sp_oint_val" / "sp_ofloat_val" (NoMethodError for nil) */
const char *oint_arg(TyKind t);     /* "sp_oint_arg" / "sp_ofloat_arg" (TypeError for nil) */
const char *oint_box(TyKind t);     /* "sp_box_oint" / "sp_box_ofloat" */
const char *oint_unbox(TyKind t);   /* "sp_unbox_oint" / "sp_unbox_ofloat" */
/* a local's / parameter's slot is an sp_oint / sp_ofloat */
int slot_is_oint(const LocalVar *lv);
/* Bind a yielded Integer temp or C expression in the block parameter's storage. */
void emit_int_block_local_expr(Buf *b, const LocalVar *slot, const char *local, const char *expr);
void emit_int_block_local(Buf *b, const LocalVar *slot, const char *local, int temp);
/* one zip (or product) block param from an element read `src` of type src_ty */
void emit_zip_block_param(Compiler *c, TyKind slot, TyKind src_ty, const char *src, Buf *b);
/* the C type of a local's slot: the oint type, or emit_ctype's */
void emit_slot_ctype(Compiler *c, const LocalVar *lv, Buf *b);
/* instance ivar iv of class cid has a nil byte in iv__nilb; its index;
   the number of bytes the class's iv__nilb has (0: none), one length for
   its whole class family */
int ivar_has_nilbit(Compiler *c, int cid, int iv);
int ivar_nilbit_index(Compiler *c, int cid, int iv);
int class_nilbyte_count(Compiler *c, int cid);
/* the C text of the nil: the `((o)->iv__nilb[k])` test, and the set
   (`= 1`) / clear (`= 0`) stores, for the receiver text `obj`
   ("self->", "_t3->", "o." ...: the prefix up to the field) */
void ivar_nilbit_test(Compiler *c, int cid, int iv, const char *obj, char *out, size_t cap);
void ivar_nilbit_set(Compiler *c, int cid, int iv, const char *obj, char *out, size_t cap);
void ivar_nilbit_clear(Compiler *c, int cid, int iv, const char *obj, char *out, size_t cap);
void ivar_nilbit_assign(Compiler *c, int cid, int iv, const char *obj, const char *nil, char *out, size_t cap);
/* whether an ivar read's slot is an oint (a field with a nil bit, an oint static) */
int ivar_read_slot_is_oint(Compiler *c, int node);
/* an Integer literal as a C constant (INT64_MIN spelled as an expression) */
void emit_int_lit(Buf *b, long long v);
/* can a `next` (kind VJ_NEXT) or a `break` (VJ_BREAK) that leaves this
   block body hand the slot a nil: a bare one, one of nil, a value that can be
   nil (codegen_call.c) */
int block_jump_may_be_nil(Compiler *c, int body, unsigned kind);
/* Struct.new / Data.new of class ci with call id's arguments: the members,
   and the nil bits of members left nil (codegen_call.c) */
int emit_struct_new_call(Compiler *c, int id, int ci, int argc, const int *argv, Buf *b);
typedef struct { int node; const char *type; } CgNsubCast;
extern CgNsubCast g_nsub_cast;
void emit_native_super_call(Compiler *c, int id, int nm, int argc, const int *argv, Buf *b);
void emit_native_super_keeps_handle(Compiler *c, int id, Buf *b); /* the handle form of a keeps binding a super reaches (#9258) */
/* member i of class ci read as `expr` through `objprefix` ("_t3->"), boxed
   with its nil: an Integer / Float member by its nil bit (codegen.c) */
void emit_member_boxed_text(Compiler *c, ClassInfo *ci, int i, const char *objprefix, const char *expr, Buf *b);
void emit_struct_conv(Compiler *c, ClassInfo *sc, const char *name, const char *recv, Buf *b);
/* Compare rendered member boxes, retaining any newly allocated boxes. */
void emit_member_cmp_text(Compiler *c, ClassInfo *ci, int i, const char *fn,
                          const char *left, const char *right, Buf *b);
/* the head of a Range walk that stops at the ends of sp_int (see codegen_util.c) */
void emit_for_int_range(Compiler *c, int coll, Buf *b);
void emit_range_walk_head(Buf *b, int indent, const char *var, int decl, const char *first,
                          const char *step, const char *last, const char *nonempty);
int emit_range_walk_head_at(Buf *b, int indent, const char *var, int decl, const char *first,
                            const char *step, const char *last, const char *label, const char *nonempty);
/* ...and of one that counts its passes, which a block loop takes in runs */
void emit_int_count_walk_head(Buf *b, int indent, const char *count, const char *from, const char *first,
                              const char *step, char *val, size_t vn);
/* Wrap an sp_oint / sp_ofloat emitter to unwrap when id is not an opt producer
   (oint_open/close) or lift a plain scalar when id is one (oint_lift_open/close). */
static inline void oint_open(Compiler *c, int id, TyKind t, Buf *b) { if (!repr_opt_producer(c, id)) buf_printf(b, "%s(", oint_arg(t)); }
static inline void oint_close(Compiler *c, int id, Buf *b) { if (!repr_opt_producer(c, id)) buf_puts(b, ")"); }
static inline void oint_lift_open(Compiler *c, int id, TyKind t, Buf *b) { if (repr_opt_producer(c, id)) buf_printf(b, "%s(", oint_of(t)); }
static inline void oint_lift_close(Compiler *c, int id, Buf *b) { if (repr_opt_producer(c, id)) buf_puts(b, ")"); }
/* node as an sp_oint / sp_ofloat: the bare producer, a plain value wrapped
   in sp_oint_of, nil as sp_oint_nil(); a slot read as its slot's own oint */
void emit_oint_expr(Compiler *c, int node, TyKind t, Buf *b);
void emit_float_operand_in(Compiler *c, int node, const char *lcls, Buf *b);
void emit_float_pair_in_order(Compiler *c, const char *r, int r_oint, const char *name, int arg, const char *lcls, int tx, int tn, Buf *b);
/* an element read whose oint is unwrapped at once emits the checked plain
   read (codegen_util.c emit_scalar_operand_op, emit_expr's sp_oint_arg) */
/* a boxed field whose writes may store nil starts with the unset mark
   (codegen_util.c); the mark is a nil's cls_id no box carries */
#define SP_IVAR_UNSET_MARK 0x5e70
int poly_ivar_unset_marked(Compiler *c, int cid, int iv);
typedef struct { int node; const char *op; int done; } CgCheckOp;
extern CgCheckOp g_ck;
extern const char g_ck_opnd[];
/* the leaf slot read emit_expr is rendering is wanted as its own oint
   (codegen_expr.c) */
/* the yield in value position wants its oint (codegen_iter.c); the `next`
   slot of the block being spliced is an oint */
/* A slot of kind t known to hold nil, read where a value of that kind is
   wanted: the kind's nil for the kinds that have one (NULL, a boxed nil),
   and for an Integer or Float, whose plain scalar has no nil, the TypeError
   a nil raises where an Integer is wanted (sp_oint_arg(sp_oint_nil())). */
void emit_slot_nil_read(Compiler *c, TyKind t, Buf *b);
/* the method being emitted answers an oint (set beside g_ret_type); the
   result slot a tail fills does (beside g_result_ty) */
/* a conditional's result slot holds its nil (node_is_oint of it): its C
   type and dead value */
int cond_res_oint(Compiler *c, int id, TyKind res);
void emit_res_ctype(Compiler *c, TyKind res, int res_o, Buf *b);
void emit_result_ctype(Compiler *c, Repr slot, Buf *b);
const char *res_zero(Compiler *c, TyKind res, int res_o);
/* a store's right-hand side into an ivar with a nil bit, the bit kept in
   step (codegen_util.c): from node v, or from an sp_oint text */
void emit_ivar_value_nilbit(Compiler *c, int cid, int iv, const char *obj, int v, Buf *b);
void emit_ivar_write_nilbit(Compiler *c, int wid, int cid, int iv, const char *obj, int v, Buf *b);
int ivar_value_carries_nil(Compiler *c, TyKind t, int v);
void emit_ivar_text_nilbit(Compiler *c, int cid, int iv, const char *obj, const char *otext, Buf *b);
/* the right-hand side of `@x = nil` on an Integer / Float ivar */
void emit_ivar_nil_store(Compiler *c, int id, TyKind t, Buf *b);
/* the backstop: a nil into a plain Integer / Float slot is refused at compile time */
__attribute__((noreturn)) void refuse_nil_store(Compiler *c, int node, TyKind t, const char *where);
int node_may_be_nil(Compiler *c, int node);
int call_names_only_void_methods(Compiler *c, int node);   /* codegen_stmt.c */
int call_misses_self_method(Compiler *c, int id);   /* codegen_call.c: a self-call NoMethodError raises */
int call_misses_enum_each(Compiler *c, int id);     /* codegen_call.c: a self-call in an Enumerable class with no each */
/* Self of program class cid, held as selfptr, boxed: a user exception as
   the sp_Exception it is, another object with the class its header carries
   (codegen_fold.c) */
void emit_obj_self_box(Compiler *c, int cid, const char *selfptr, Buf *b);
/* codegen_call.c: the raise of a call open when self is an instance of a protected method's owner, under the run-time
   test of self, as a statement ahead of the open form a path ahead of emit_call writes; 1 when written */
int emit_protected_self_closed_ahead(Compiler *c, int id, Buf *out, int indent);
int emit_protected_self_closed_ahead_staged(Compiler *c, int id, Buf *out, int indent, int *sv_argov);
void emit_call_self_boxed(Compiler *c, int id, Buf *b);   /* codegen_call_class.c: the self call id runs on, boxed */
int runs_before_each_def(Compiler *c, int id, int ci, const char *name);
int ie_arm_self_is_object(Compiler *c);   /* codegen_call_class.c */
/* node as a plain scalar through its oint form: `sp_oint_val(<oint>, op)`
   when the node may be nil (cmp_operand_may_be_nil), else emit_expr */
void emit_oint_unwrap_ck(Compiler *c, int node, TyKind t, const char *op, Buf *b);
/* an Integer operand that may be nil, with its consumer's error (codegen_util.c) */
int emit_int_opnd_maybe_nil(Compiler *c, int node, int shift_count, Buf *b);
int poly_int_key_boxed(Compiler *c, int key);
void emit_scalar_operand_op(Compiler *c, int node, const char *op, Buf *b);
/* the receiver of method `op` as its plain scalar, unwrapped with the
   NoMethodError a nil receiver raises, where it is an Integer or Float that
   may be nil; else 0, nothing emitted (an iterator's receiver, which
   emit_int_expr would unwrap with the argument's TypeError) */
int emit_scalar_recv_maybe_nil(Compiler *c, int node, const char *op, Buf *b);
/* Ruby truthiness of an Integer / Float node as a C condition: `!o.nil`
   for one with an oint form, else always true (the node evaluated) */
void emit_oint_truthy(Compiler *c, int node, TyKind t, Buf *b);
/* the value of a typed Array store as nil_store_sfx's store takes it */
void emit_elem_store_value(Compiler *c, const char *k, int node, Buf *b);
/* an op-assign on an Integer / Float field with a nil bit: the field's
   nil test (NoMethodError for nil at the operator) and the bit's clear
   after the store (codegen_stmt.c emit_scalar_op_assign reads them) */
/* a method's Integer / Float return that can be nil is an sp_oint /
   sp_ofloat (codegen.c): the C return type, the dead value where control
   never arrives, and a C call of it boxed */
void emit_method_ret_ctype(Compiler *c, const Scope *s, Buf *b);
const char *method_ret_zero(Compiler *c, const Scope *s);
void emit_boxed_ret_call(Compiler *c, const Scope *s, const char *call, Buf *b);
/* The value of `call`, a call of the proc-form clone pf a yielding method's unspliced call runs, as call id is read
   (codegen_call_class.c) */
void emit_pf_call_value(Compiler *c, int id, const Scope *pf, const char *call, Buf *b);
const char *bridge_blk_arg(Compiler *c, int mi);
int emit_ptr_array_build(Compiler *c, int v, TyKind want, Buf *b);

void emit_cext_dispatch(Compiler *c, Buf *b);
void emit_cext_to_int_routes(Compiler *c, Buf *b);
typedef struct { int id, got; } CgFaceOint;
extern CgFaceOint g_face_oint;
typedef struct { int recv, cls; } CgTimesubView;
extern CgTimesubView g_timesub_view;
/* codegen_call_poly.c: a helper function made once by key (the dispatch functions' table, sp_pd_*): its name after
   `sp_pd_`; on the first ask make fills its prototype and definition */
const char *pd_helper(Compiler *c, const char *key, void (*make)(Compiler *c, void *ud, const char *fname, Buf *proto, Buf *def), void *ud);
/* Statements an emitter writes over every class for one site, `r`, whose own names all end in the number tv: `_t<tv>`, and
   those the parameters ps[0..np) and the result res name by their stems ("_sy" for `_sy<tv>`). Writes to b the
   declaration of the result (ret its C type, init its value before the statements run; none where ret is NULL) and the
   statements; or, where they are long, a call of a function holding them, one for all sites whose statements read
   alike (codegen_call_poly.c). */
typedef struct { const char *ctype, *stem; } PdParam;
void pd_emit_shared(Compiler *c, const char *name, const char *ret, const char *res, const char *init, const PdParam *ps, int np,
                    int tv, const Buf *r, Buf *b);
/* codegen_call_poly.c: move the switch region b[from..] (see pd_hoist) into a dispatch function shared by every
   site whose region reads the same, its result temp tr declared ret_ctype and its parameters the temps pid,
   declared the C types pct; 1 when moved (the region is now `T _t<tr> = sp_pd_<name>(...);`), 0 when it stays */
int pd_hoist_typed(Compiler *c, int id, const char *name, Buf *b, size_t from, unsigned long lm, int tr,
                   const char *ret_ctype, const int *pid, const char *const *pct, int np);
int proc_literal_is_symbol(const NodeTable *nt, int lit);   /* a Symbol's to_proc literal (codegen_call_method.c) */
int proc_literal_line(const NodeTable *nt, int lit);   /* a Proc literal's #source_location line (codegen_call_method.c) */
void emit_node_file_as_source(Compiler *c, int node, Buf *b);   /* a Proc literal's #source_location path, as __FILE__ is (codegen_call_method.c) */
/* shared by codegen_call.c and codegen_call_ctor.c (the emission of `.new`) */
void emit_native_ctor_head(Compiler *c, const char *csym, int ci, Buf *b);
int ctor_default_reads_self(Compiler *c, Scope *m, int node, int depth);
void emit_ctor_block_value(Compiler *c, int id, Buf *b);
int block_arg_typed_nil(Compiler *c, int id);
int ctor_block_fresh(Compiler *c, int id);
void emit_ctor_block_hold_open(Buf *b); /* root a fresh block, close with ")" */
int np_check_ahead_ok(Compiler *c, int id, int fe);
int kwh_elem_named(Compiler *c, int kwn, const int *kwels, const char *pn);
void emit_fiber_pass_value(Compiler *c, int argc, const int *argv, Buf *b);
void emit_fiber_ctor_spread(Compiler *c, int argc, const int *argv, int ta, int thread, Buf *b);
void emit_fiber_pass_spread(Compiler *c, int argc, const int *argv, int ta, Buf *b);
void emit_sysexit_alloc(Compiler *c, int ci, const char **dim, Buf *b);
int exc_attrs_family_name(const char *cn);
void emit_exc_new_runtime_args(Compiler *c, int id, int ci, const char *builtin, int argc, const int *argv, Buf *b);
int emit_syserr_family_new(Compiler *c, int id, const char *cn, int argc, const int *argv, Buf *b);
void emit_raise_placeholder(Compiler *c, int id, Buf *b);
/* shared by codegen_call.c, codegen_call_poly.c, and codegen_call_nil.c (a call on a receiver that may be nil) */
void nil_recv_raise_text(Compiler *c, int id, char *out, size_t n);
int emit_nil_target_call(Compiler *c, int id, Buf *b);
int later_operand_runs(Compiler *c, const int *ops, int n, int kwh, int k);
int poly_index_key_oint(Compiler *c, int id, int node);
void render_operand(Compiler *c, int node, int handle, int oint, Buf *out, Buf *pre);
void emit_call_held(Compiler *c, int id, Buf *b);
#endif
