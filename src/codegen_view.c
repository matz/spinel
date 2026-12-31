/* codegen_view.c -- a node seen as another kind for one nested emission.

   Codegen re-enters an emitter with a node's cached type overridden: a
   Range receiver materialized to an IntArray temp, a poly receiver inside
   one dispatch arm, a call typed boxed for the arm that asks so. The
   override holds for that emission only and the node's own type comes
   back after it.

   view_push / view_pop make each such episode one bracketed pair on one
   stack, so the overrides are visible in one place (#7100). While the
   stack is not empty, what codegen reads for those nodes is a view, not
   the analysis's answer: anything that caches a decision per node must
   cache only at view depth 0, or key it on view_epoch().

   view_push_repr does the same for one of the representation flags beside
   the type (repr.h): a String-handle mark or demand, a poly-to-handle lift,
   a read's nil narrowing, a receiver whose nil a call's nil arm tested. The emitters that re-enter with a flag lifted or
   forced push it as a view, so a refusal's view_unwind puts it back with
   the rest. repr_of reads the flags live and memoizes nothing.

   view_bind binds a node to the text emit_expr writes for it instead (a
   hoisted argument's or receiver's temp, g_argov_*): the bindings are a
   stack beside the views, popped by view_unbind, and a refusal's
   view_unwind drops the ones bound since its mark with the rest.

   view_bind_park takes the bindings of one method's own nodes out of sight
   for a copy of its body spliced inside another copy (the same nodes, the
   enclosing copy's temps). Each parked binding is an entry on the view
   stack, so view_bind_unpark or a refusal's view_unwind puts it back.

   view_push_target gives a call its effective method name for one emission.
   The node stays intact; cache depth, epochs and refusal unwinding include it.

   view_push_face pins a node to one face kind (the face table, types.h)
   for the inference asked under it: face_of (analyze_infer.c) reads the
   innermost pin, here or inference's own. Like the arm context it is no
   view of a node's cached type.

   view_push_stmt marks the statement whose prelude (g_pre) is open, with
   that prelude's buffer, for the emission of the statement
   (emit_with_prelude); view_stmt_top reads the innermost one. Like a face it
   is no view of a node's cached type.

   view_push_class_is says a Class-valued receiver names one class for
   the emission (a class-tag arm's), for the Class emitters that answer
   from a statically known class; like a target it views no cached type.

   view_push_range_tested says an element write's index was tested against
   the array's cached write length ahead of it (the header cache's joint
   guard), so the write stores in place with no test of its own, and with
   RANGE_TESTED_OPND that its right-hand side, held as an optional value,
   was tested for nil there too; like a call's nil test it views no cached
   type.

   view_push_arm does the same for the arm context a poly dispatch's
   builtin arm re-enters the call under (g_arm: the node whose dispatch
   declines its own re-entry, g_pd_skip and g_prbd_skip, and
   g_poly_builtin_arm, under which no user class owns a name), and
   view_push_gap_watch for the call whose own gap an arm reads as the
   builtin declining (ArmCtx.gap_watch), view_push_dsend for the
   dynamic send whose arms are being emitted (ArmCtx.dsend), and
   view_push_rt_switch for the class-value `new` switch whose arms are
   being written (ArmCtx.rt_switch), view_push_masgn_back for the boxed
   element temps of an assignment read for its value (ArmCtx.masgn_back).
   None is a view
   of a node: they count toward neither view_depth nor view_epoch. */

#define SP_CODEGEN_ALLOW_SETTLED
#define SP_NODE_FACT_OWNER 1
#include "codegen_internal.h"
#include <stdarg.h>

#define VIEW_MAX 256

/* what an entry overrides: the node's type, one representation flag, or
   the arm context */
enum { VK_REF = -29, VK_SN_HIDE = -28, VK_DEDIT_OPEN = -27, VK_PROC_PARAMS = -26, VK_CORE_CLASS_IS = -25, VK_PRE_RESULT = -24, VK_IO_BUILTIN = -23, VK_RETYPE_FACE = -21, VK_IE_BODY = -20, VK_TYPE = -1, VK_ARM = -2, VK_FACE = -3, VK_STMT = -4, VK_TARGET = -7, VK_CONVERSION = -8,
       VK_CONST_READ = -9, VK_CLASS_IS = -10, VK_STR_TRANSFORM = -11, VK_BIND_PARKED = -12,
       VK_RANGE_TESTED = -13, VK_DISCARDED = -14, VK_STR_SHADOW = -15, VK_HEAD_HELD = -16,
       VK_NIL_TESTED = -17, VK_NILNARROW = -18, VK_BINDING = -19, VK_BOXED_TEMPS = -22 };
static struct { Compiler *c; int id; int kind; int saved; int val; NodeTypeView prior; ArmCtx arm_saved; const void *pre; } view_stack[VIEW_MAX];
static int view_face = -1;   /* the innermost face entry, or -1 */
static int view_stmt = -1;   /* the innermost statement entry, or -1 */
static int view_sp;
static int view_nodes;   /* the entries that view a node (all but VK_ARM) */
static int view_proc_params_depth;

ArmCtx g_arm = { -1, -1, 0, 0, -1, -1, -1, -1, NULL, NULL, NULL, 0, NULL, NULL, -1, -1, -1, -1, -1, 0, -1, NULL };

/* Argument-hoist overrides: emit_args_filled pre-evaluates GC-hazardous
   call arguments into rooted temps; emit_expr then substitutes the temp
   name when it reaches the overridden node. Twice MAX_ARG_OVERRIDE to start
   with, so only a call of more arguments than that grows it. */
static int  argov_node0[2 * MAX_ARG_OVERRIDE];
static char argov_text0[2 * MAX_ARG_OVERRIDE][ARGOV_TEXT_LEN];
static unsigned char argov_flag0[2 * MAX_ARG_OVERRIDE];
static BoundTemps argov_temps0[2 * MAX_ARG_OVERRIDE];
CgArgovState g_argov = { argov_node0, argov_temps0, argov_text0, argov_flag0, 0 };
static int g_argov_cap = 2 * MAX_ARG_OVERRIDE;
/* See codegen_internal.h. */
void argov_reserve(void) {
  if (g_argov.n + 1 + MAX_ARG_OVERRIDE <= g_argov_cap) return;
  int cap = 2 * (g_argov.n + 1 + MAX_ARG_OVERRIDE);
  int *nodes = sp_xmalloc(sizeof *nodes * (size_t)cap);
  char (*texts)[ARGOV_TEXT_LEN] = sp_xmalloc(sizeof *texts * (size_t)cap);
  if (!nodes || !texts) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  memcpy(nodes, g_argov.node, sizeof *nodes * (size_t)g_argov.n);
  memcpy(texts, g_argov.text, sizeof *texts * (size_t)g_argov.n);
  unsigned char *flags = sp_xcalloc((size_t)cap, 1);
  memcpy(flags, g_argov.flag, (size_t)g_argov.n);
  BoundTemps *temps = sp_xmalloc(sizeof *temps * (size_t)cap);
  memcpy(temps, g_argov.temps, sizeof *temps * (size_t)g_argov.n);
  if (g_argov.node != argov_node0) {
    free(g_argov.temps); free(g_argov.node); free(g_argov.text); free(g_argov.flag);
  }
  g_argov.temps = temps;
  g_argov.node = nodes; g_argov.text = texts; g_argov.flag = flags; g_argov_cap = cap;
}

/* A bound text is what the emitters compare and print: --share-check's
   marks in it would be neither, and could outgrow the slot. `oint`: the
   temp holds an Integer / Float with its nil beside the value. */
static int view_bind_v(int node, int oint, const char *fmt, va_list ap) {
  if (g_argov.n + 1 > g_argov_cap) argov_reserve();
  int slot = g_argov.n++;
  g_argov.node[slot] = node;
  g_argov.temps[slot] = (BoundTemps){ -1, -1, -1 };
  g_argov.flag[slot] = (unsigned char)(oint ? ARGOV_OINT : 0);
  int n = vsnprintf(g_argov.text[slot], sizeof g_argov.text[0], fmt, ap);
  if (n < 0 || (size_t)n >= sizeof g_argov.text[0]) {
    fprintf(stderr, "spinel: internal error: a bound node's text is %d bytes, over the %d a slot holds (ARGOV_TEXT_LEN): %.40s...\n",
            n, ARGOV_TEXT_LEN - 1, g_argov.text[slot]);
    abort();
  }
  return slot;
}
int view_bind(int node, const char *fmt, ...) {
  va_list ap; va_start(ap, fmt);
  int slot = view_bind_v(node, 0, fmt, ap);
  va_end(ap);
  return slot;
}
/* As view_bind, for a temp holding an Integer / Float with its nil beside
   the value: the node reads as that oint (the dispatcher wraps it as any
   oint producer). */
int view_bind_o(int node, const char *fmt, ...) {
  va_list ap; va_start(ap, fmt);
  int slot = view_bind_v(node, 1, fmt, ap);
  va_end(ap);
  return slot;
}

/* See codegen_internal.h. */
static int view_ran(int slot) {
  g_argov.flag[slot] |= ARGOV_RAN;
  return slot;
}
int view_substitute_str_read(int node, int handle) {
  int slot = view_bind(node, "sp_strbuf_read(_t%d)", handle);
  g_argov.temps[slot].read_handle = handle;
  return slot;
}
int view_substitute_temp(int node, int t) {
  if (one_face_is(t, node)) return view_substitute_str_read(node, t);
  int slot = view_bind(node, "_t%d", t);
  g_argov.temps[slot].value = t;
  return slot;
}
int view_bind_temp(int node, int t) { return view_ran(view_substitute_temp(node, t)); }
int view_bind_temp_form(int node, int t, int optional) {
  int slot = view_bind_temp(node, t);
  if (optional) g_argov.flag[slot] |= ARGOV_OINT;
  return slot;
}
int view_bind_temp_read(int node, const char *reader, int t) {
  return view_ran(view_bind(node, "%s(_t%d)", reader, t));
}

/* Keep the handle on the live override itself. A shadowing expression
   must hide the outer handle even when it has none of its own. */
static BoundTemps bound_temps(int node) {
  int slot = view_slot_for(node);
  return slot >= 0 ? g_argov.temps[slot] : (BoundTemps){ -1, -1, -1 };
}
int view_rendered_temp(int node, int from, const char *text, char *is_o) {
  for (int i = g_argov.n - 1; text && i >= from; i--) {
    if (g_argov.node[i] != node) continue;
    if (!sp_streq(g_argov.text[i], text)) return -1;
    if (is_o) *is_o = (char)(g_argov.flag[i] & ARGOV_OINT);
    return g_argov.temps[i].value;
  }
  return -1;
}

int ran_first_temp_of(int node) { return bound_temps(node).value; }
int ran_first_handle(int node) { return bound_temps(node).handle; }
int ran_first_read_handle(int node) {
  BoundTemps t = bound_temps(node);
  return t.read_handle == t.handle ? t.handle : -1;
}

void ran_first_bind(int v, int t, int th) { ran_first_bind_o(v, t, th, 0); }
int ran_first_bind_o(int v, int t, int th, int to) {
  argov_reserve();
  int slot = view_bind_temp_form(v, t, to);
  g_argov.temps[slot].handle = th;
  return slot;
}
void ran_first_bind_read(int v, int th) {
  argov_reserve();
  int slot = view_ran(view_substitute_str_read(v, th));
  g_argov.temps[slot].handle = th;
}

ViewMark view_bind_typed_temp(Compiler *c, int node, int temp, TyKind type) {
  ViewMark mark = view_mark();
  view_bind_temp(node, temp);
  view_push(c, node, type);
  return mark;
}

void view_unbind(int n) {
  /* Each pushed binding initializes its own metadata, so popping or
     shadowing a slot also hides its temporary and String handle. */
  g_argov.n = n;
}

/* See codegen_internal.h. */
void view_bind_as(int node, int of) {
  int slot = view_slot_for(of);
  if (slot < 0) return;
  argov_reserve();
  int s = view_bind(node, "%s", g_argov.text[slot]);
  g_argov.temps[s] = g_argov.temps[slot];
  g_argov.flag[s] = g_argov.flag[slot];
}

/* See codegen_internal.h. A parked binding keeps its slot and its text; its
   node reads as none any lookup asks for (-1 is one they do ask for: a call
   with no receiver), until the entry that parked it is closed. */
#define BIND_PARKED(node) (-2 - (node))
static int view_open_mark(int kind, int node, int v, const void *p);
int view_bind_park(Compiler *c, const Scope *m, int call) {
  int n = 0;
  for (int i = 0; i < g_argov.n; i++) {
    int node = g_argov.node[i], in = 0;
    const int *par = node >= 0 ? codegen_node_parents(c, node) : NULL;
    for (int p = node; par && p >= 0 && p < c->nt->count && p != call && !in; p = par[p])
      in = p == m->def_node || p == m->body;
    if (!in) continue;
    view_open_mark(VK_BIND_PARKED, i, node, NULL);
    g_argov.node[i] = BIND_PARKED(node);
    n++;
  }
  return n;
}
void view_bind_unpark(Compiler *c, int n) {
  while (n-- > 0) view_pop(c, view_sp - 1);
}

int view_slot_for(int node) {
  if (node < 0) return -1;
  for (int i = g_argov.n - 1; i >= 0; i--)
    if (g_argov.node[i] == node) return i;
  return -1;
}

/* The expression's own substitution wins over any binding of its
   parenthesized value. A binding without a handle still shadows one. */
int view_value_slot(Compiler *c, int v) {
  if (!g_argov.n || v < 0) return -1;
  int slot = view_slot_for(v);
  if (slot >= 0) return slot;
  int inner = nt_paren_single(c->nt, v);
  return inner == v ? -1 : view_slot_for(inner);
}

static int view_latest_has(int node, unsigned char bit) {
  int slot = view_slot_for(node);
  return slot >= 0 && (g_argov.flag[slot] & bit) != 0;
}
/* See codegen_internal.h. */
int view_ran_first(int node) { return view_latest_has(node, ARGOV_RAN); }
const char *view_held_text(int node) {
  int slot = view_slot_for(node);
  return slot >= 0 && (g_argov.flag[slot] & ARGOV_HELD) ? g_argov.text[slot] : NULL;
}
int view_held(int node) { return view_held_text(node) != NULL; }
void view_hold(int slot) {
  if (slot >= 0 && slot < g_argov.n && (g_argov.flag[slot] & ARGOV_RAN)) g_argov.flag[slot] |= ARGOV_HELD;
}
void view_hold_handle(int slot) {
  view_hold(slot);
  if (slot >= 0 && slot < g_argov.n && (g_argov.flag[slot] & ARGOV_HELD)) g_argov.flag[slot] |= ARGOV_HANDLE;
}
int view_copied(int node) { return view_latest_has(node, ARGOV_COPIED); }
void view_mark_copied(int node, int start) {
  /* An arm must not change what a sibling knows about a temporary
     from outside the dispatch. Only mark a binding made here. */
  int slot = view_slot_for(node);
  if (slot >= start) g_argov.flag[slot] |= ARGOV_COPIED;
}
int view_held_handle(int node) { return view_held(node) && view_latest_has(node, ARGOV_HANDLE); }
/* Mark only the visible binding. A writer that resolved a variable's
   own slot directly never comes through this fallback. */
void emit_recv_lvalue(Compiler *c, int node, Buf *b) {
  int slot = view_value_slot(c, node);
  if (slot >= 0) g_argov.flag[slot] |= ARGOV_STORE;
  /* (written, not read: a host's class was asked where the receiver was read, ext_sub_receiver) */
  int tok = view_push_ext_recv(-1, NULL);
  emit_expr(c, node, b);
  view_pop(c, tok);
}
int view_store_since(int first) {
  for (int i = first; i < g_argov.n; i++)
    if (g_argov.flag[i] & ARGOV_STORE) return 1;
  return 0;
}
void view_retain(int slot) {
  if (slot >= 0 && slot < g_argov.n && (g_argov.flag[slot] & ARGOV_RAN))
    g_argov.flag[slot] |= ARGOV_RETAINED;
}
int view_retained(int node) {
  if (node < 0) return 0;
  for (int i = g_argov.n - 1; i >= 0; i--)
    if (g_argov.node[i] == node && (g_argov.flag[i] & ARGOV_RETAINED)) return 1;
  return 0;
}


/* The stack is full: the program nests more conditionals, rescue modifiers
   or blocks than it holds. A refusal at the innermost open view that names a
   node, as any other construct the compiler does not take; with none, the
   plain error. */
static __attribute__((noreturn)) void view_too_deep(void) {
  static const char msg[] = "this expression nests more levels of conditionals, rescue modifiers or blocks than "
                            "the compiler's emission stack holds; bind an inner part to a local or a method";
  for (int i = view_sp - 1; i >= 0; i--)
    if (view_stack[i].c && view_stack[i].id >= 0) unsupported_feature(view_stack[i].c, view_stack[i].id, msg);
  fprintf(stderr, "spinel: %s\n", msg);
  exit(1);
}

/* The stack saves the previous view, never the inferred slot. Repr
   and CallPlan caches still need the same invalidation on a change. */
static NodeTypeView exchange_type_view(Compiler *c, int id, NodeTypeView next) {
  NodeTypeView prev = c->ntype_view[id];
  TyKind was = comp_ntype_settled(c, id);
  c->ntype_view[id] = next;
  if (was != comp_ntype_settled(c, id)) comp_touch_node(c, id);
  return prev;
}

static int view_open(Compiler *c, int id, int kind, int v) {
  if (view_sp >= VIEW_MAX) {
    view_too_deep();
  }
  int tok = view_sp++;
  view_stack[tok].c = c;
  view_stack[tok].id = id;
  view_stack[tok].kind = kind;
  view_stack[tok].val = v;
  unsigned long e0 = comp_ty_edits;
  view_stack[tok].prior = exchange_type_view(c, id, (NodeTypeView){ (TyKind)v, 1 });
  comp_view_ty_edits += comp_ty_edits - e0;
  view_nodes++;
  return tok;
}

/* a VK_ARM entry holding the arm context to put back at its pop */
static int view_save_arm(void) {
  if (view_sp >= VIEW_MAX) {
    view_too_deep();
  }
  int tok = view_sp++;
  view_stack[tok].c = NULL;
  view_stack[tok].id = -1;
  view_stack[tok].kind = VK_ARM;
  view_stack[tok].arm_saved = g_arm;
  return tok;
}

int view_push_arm(int pd_skip, int prbd_skip, int builtin_arm) {
  int tok = view_save_arm();
  g_arm.pd_skip = pd_skip;
  g_arm.prbd_skip = prbd_skip;
  g_arm.builtin_arm = builtin_arm;
  g_arm.facts_call = 0;
  g_arm.arm_cls = NULL;
  return tok;
}

/* The builtin arm and its own gap watch have one lifetime. */
void view_push_builtin_probe(int id, int *hit) {
  view_push_arm(id, g_arm.prbd_skip, 1);
  g_arm.gap_watch = id;
  g_arm.gap_hit = hit;
}

int view_push_gap_watch(int id, int *hit) {
  int tok = view_save_arm();
  g_arm.gap_watch = id;
  g_arm.gap_hit = hit;
  return tok;
}

int view_push_dsend(const DsendFrame *f) {
  int tok = view_save_arm();
  g_arm.dsend = f;
  return tok;
}

int view_push_rt_switch(struct SwitchRtId *s) {
  int tok = view_save_arm();
  g_arm.rt_switch = s;
  return tok;
}

int view_push_masgn_back(const MasgnBack *mb) {
  int tok = view_save_arm();
  g_arm.masgn_back = mb;
  return tok;
}

int view_push_root_arm(int cid) {
  int tok = view_save_arm();
  g_arm.root_arm = cid;
  return tok;
}

int view_push_at_checked(int id) {
  int tok = view_save_arm();
  g_arm.at_checked = id;
  return tok;
}

int view_push_effect(int id) {
  int tok = view_save_arm();
  g_arm.effect_id = id;
  return tok;
}

int view_push_ext_recv(int recv, const char *name) {
  int tok = view_save_arm();
  g_arm.ext_recv = recv;
  g_arm.ext_name = name;
  return tok;
}

int view_push_native_handle(int node) {
  int tok = view_save_arm();
  g_arm.native_handle_node = node;
  return tok;
}

int view_push_face(int node, TyKind kind) {
  if (view_sp >= VIEW_MAX) {
    view_too_deep();
  }
  int tok = view_sp++;
  view_stack[tok].c = NULL;
  view_stack[tok].id = node;
  view_stack[tok].kind = VK_FACE;
  view_stack[tok].val = (int)kind;
  view_stack[tok].arm_saved.pd_skip = view_face;   /* the face it hides */
  view_face = tok;
  return tok;
}
/* A receiver seen through a concrete face needs both the type read by
   Repr and the pin read by inference. Open and unwind them as one
   entry. A face-only query above leaves the cached type untouched. */
int view_push_typed_face(Compiler *c, int node, TyKind kind, int retype) {
  int tok = view_open(c, node, retype ? VK_RETYPE_FACE : VK_TYPE, (int)kind);
  view_stack[tok].arm_saved.pd_skip = view_face;
  view_face = tok;
  return tok;
}

int view_in_typed_face(void) { return view_face >= 0; }

int view_face_top_is_retype(void) {
  return view_face >= 0 && view_stack[view_face].kind == VK_RETYPE_FACE;
}

/* Like a BindingView, one view covers a whole set of nodes. Install
   each override as its argument runs so the following arguments see it.
   The view owns the saved types even if a refusal abandons the call. */
struct BoxedTemps {
  int n, cap;
  struct { int node; NodeTypeView prior; } *items;
};

void view_hold_boxed_temp(Compiler *c, int node, int temp, BoxedTemps **group) {
  if (!*group) {
    int tok = view_open_mark(VK_BOXED_TEMPS, node, 0, NULL);
    view_stack[tok].c = c;
    view_stack[tok].pre = *group = sp_xcalloc(1, sizeof **group);
    view_nodes++;
  }
  BoxedTemps *v = *group;
  SP_VEC_ENSURE(v->items, v->cap, v->n + 1, 4);
  view_hold(view_bind_temp(node, temp));
  v->items[v->n].node = node;
  unsigned long e0 = comp_ty_edits;
  v->items[v->n++].prior = exchange_type_view(c, node, (NodeTypeView){ TY_POLY, 1 });
  comp_view_ty_edits += comp_ty_edits - e0;
}

/* The innermost type view on `node`, if one is open. A view
   overrides the node's cached type for the emission it covers, so a per-site
   answer for that node (yield_site_type) must yield to it too: a redispatched
   receiver is a yield whose site type is the block's own, not the view's. */
int view_type_top(int node, TyKind *kind) {
  for (int i = view_sp - 1; i >= 0; i--) {
    if (view_stack[i].kind == VK_BOXED_TEMPS) {
      const BoxedTemps *v = view_stack[i].pre;
      for (int j = v->n - 1; j >= 0; j--)
        if (v->items[j].node == node) { *kind = TY_POLY; return 1; }
    } else if (view_stack[i].id == node && (view_stack[i].kind == VK_TYPE || view_stack[i].kind == VK_RETYPE_FACE)) {
      *kind = (TyKind)view_stack[i].val;
      return 1;
    }
  }
  return 0;
}

int view_face_top(int *node, TyKind *kind) {
  if (view_face < 0) return 0;
  *node = view_stack[view_face].id;
  *kind = (TyKind)view_stack[view_face].val;
  return 1;
}

/* A statement's entry. Past the stack's last few slots the statement goes
   unmarked (-1, no entry): view_stmt_top then names an enclosing statement
   whose prelude is not the open one, which its caller reads as "unknown". */
int view_push_stmt(int node, const void *pre) {
  if (view_sp >= VIEW_MAX - 8) return -1;
  int tok = view_sp++;
  view_stack[tok].c = NULL;
  view_stack[tok].id = node;
  view_stack[tok].kind = VK_STMT;
  view_stack[tok].saved = view_stmt;   /* the statement it hides */
  view_stack[tok].pre = pre;
  view_stmt = tok;
  return tok;
}

int view_stmt_top(int *node, const void **pre) {
  if (view_stmt < 0) return 0;
  *node = view_stack[view_stmt].id;
  *pre = view_stack[view_stmt].pre;
  return 1;
}

static int view_open_mark(int kind, int node, int v, const void *p) {
  if (view_sp >= VIEW_MAX) {
    view_too_deep();
  }
  int tok = view_sp++;
  view_stack[tok].c = NULL;
  view_stack[tok].id = node;
  view_stack[tok].kind = kind;
  view_stack[tok].saved = v;
  view_stack[tok].pre = p;
  return tok;
}
/* A dispatch arm and its nested value splices must restore the same
   self mapping on refusal as on normal return. Only the outer arm
   installs the dispatch flags. */
typedef struct {
  IeBody body;
  int node, discard, nil_ivars;
} IeView;

int view_push_ie_body(Compiler *c, int body, int cls, int call, int discard) {
  int tok = view_open_mark(VK_IE_BODY, body, 0, NULL);
  IeView *v = sp_xmalloc(sizeof *v);
  view_stack[tok].c = c;
  view_stack[tok].pre = v;
  view_nodes++;
  v->node = g_cg.arm.ie_poly_node;
  v->discard = g_cg.self.ie_discard_value;
  v->nil_ivars = g_cg.self.ie_nil_ivars;
  int fallback = call >= 0 && cls < 0;
  if (call >= 0) {
    g_cg.arm.ie_poly_node = call;
    g_cg.self.ie_discard_value = discard;
    if (fallback) g_cg.self.ie_nil_ivars = call + 1;
  }
  v->body = ie_body_retype(c, body, cls, fallback);
  return tok;
}

/* The helper's own target record is scoped to its conversion emission. */
int view_push_conversion(Compiler *c, int node, const void *plan) {
  int tok = view_open_mark(VK_CONVERSION, node, 0, plan);
  view_stack[tok].c = c;
  view_nodes++;
  return tok;
}
const void *view_conversion(Compiler *c, int *node) {
  for (int i = view_sp - 1; i >= 0; i--)
    if (view_stack[i].kind == VK_CONVERSION && view_stack[i].c == c &&
        (*node < 0 || view_stack[i].id == *node)) {
      *node = view_stack[i].id;
      return view_stack[i].pre;
    }
  return NULL;
}

/* The fallback is a view of one call. A nested arm or a refused probe
   must restore the enclosing fallback along with its type and bindings. */
ViewMark io_builtin_view_open(Compiler *c, int node) {
  ViewMark mark = view_mark();
  int tok = view_open_mark(VK_IO_BUILTIN, node, c->io_builtin_node, NULL);
  view_stack[tok].c = c;
  c->io_builtin_node = node;
  view_nodes++;
  return mark;
}

int view_push_target(Compiler *c, int node, const char *name, ViewTarget kind) {
  int tok = view_open_mark(VK_TARGET, node, kind, name);
  view_stack[tok].c = c;
  view_nodes++;
  return tok;
}
const char *view_target(Compiler *c, int node, int replacement_only) {
  if (!view_nodes || node < 0) return NULL;
  for (int i = view_sp - 1; i >= 0; i--) {
    if (view_stack[i].c != c || view_stack[i].id != node) continue;
    if (view_stack[i].kind == VK_STR_TRANSFORM) {
      if (replacement_only) continue;
      return ((const StrTransform *)view_stack[i].pre)->plain;
    }
    if (view_stack[i].kind == VK_TARGET) {
      if (replacement_only &&
          view_stack[i].saved != TARGET_REPLACE && view_stack[i].saved != TARGET_SWAP)
        continue;
      return (const char *)view_stack[i].pre;
    }
  }
  return NULL;
}
const char *view_swap_target(Compiler *c, int node, int include_index_ctor) {
  if (!view_nodes || node < 0) return NULL;
  for (int i = view_sp - 1; i >= 0; i--) {
    if (view_stack[i].c != c || view_stack[i].id != node || view_stack[i].kind != VK_TARGET) continue;
    if (view_stack[i].saved == TARGET_SWAP ||
        (include_index_ctor && view_stack[i].saved == TARGET_INDEX_CTOR))
      return (const char *)view_stack[i].pre;
  }
  return NULL;
}
const char *view_call_name(Compiler *c, int node) {
  const char *target = view_target(c, node, 0);
  return target ? target : nt_str(c->nt, node, "name");
}
const char *view_swap_name(Compiler *c, int node) {
  const char *target = view_swap_target(c, node, 1);
  return target ? target : nt_str(c->nt, node, "name");
}
int view_is_index_ctor(Compiler *c, int node) {
  if (!view_nodes || node < 0) return 0;
  for (int i = view_sp - 1; i >= 0; i--)
    if (view_stack[i].c == c && view_stack[i].id == node &&
        view_stack[i].kind == VK_TARGET && view_stack[i].saved == TARGET_INDEX_CTOR)
      return 1;
  return 0;
}

int view_push_proc_params(Compiler *c, int block, int pn) {
  int tok = view_open_mark(VK_PROC_PARAMS, block, pn, NULL);
  view_stack[tok].c = c;
  view_proc_params_depth++;
  return tok;
}
int view_proc_params(const Compiler *c, int block) {
  if (!view_proc_params_depth || block < 0) return -1;
  for (int i = view_sp - 1; i >= 0; i--)
    if (view_stack[i].kind == VK_PROC_PARAMS && view_stack[i].c == c && view_stack[i].id == block)
      return view_stack[i].saved;
  return -1;
}

int view_push_dedit_open(Compiler *c, int id) {
  int tok = view_open_mark(VK_DEDIT_OPEN, id, c->dedit_open_node, NULL);
  view_stack[tok].c = c;
  c->dedit_open_node = id;
  return tok;
}

int view_push_sn_hide(Compiler *c, int id) {
  int tok = view_open_mark(VK_SN_HIDE, id, c->sn_hide_node, NULL);
  view_stack[tok].c = c;
  c->sn_hide_node = id;
  view_nodes++;
  return tok;
}

/* Override one hot ref field (arguments, block, body, ...) on node `id` for
   one nested emission without mutating NodeTable storage, edits, or parent
   maps. Unwound automatically on refusal via view_unwind. */
int view_push_ref(Compiler *c, int id, const char *key, int child) {
  int tok = view_open_mark(VK_REF, id, -1, key);
  view_stack[tok].saved = nt_ref_view_push((NodeTable *)c->nt, id, key, child);
  view_stack[tok].c = c;
  view_nodes++;
  return tok;
}

/* A Class-valued receiver known to name class ci for this emission (a
   class-tag arm's value of one class); view_class_is reads it and marks
   the entry with what the emitter answers from (ELAB_GAIN_*: the class's
   methods, constants or class variables), which view_class_is_read
   reports for the arm's guard. */
int view_push_class_is(Compiler *c, int node, int ci) {
  int tok = view_open_mark(VK_CLASS_IS, node, ci, NULL);
  view_stack[tok].c = c;
  view_stack[tok].val = 0;
  view_nodes++;
  return tok;
}
int view_class_is(Compiler *c, int node, unsigned reads) {
  for (int i = view_sp - 1; i >= 0; i--)
    if (view_stack[i].kind == VK_CLASS_IS && view_stack[i].c == c && view_stack[i].id == node) {
      view_stack[i].val |= (int)reads;
      return view_stack[i].saved;
    }
  return -1;
}
/* A Class-valued receiver known to be builtin class bid's value (builtin_class_id) for this emission, as
   view_push_class_is says for a class of the program: view_core_class_is reads its name and marks the entry read */
int view_push_core_class_is(Compiler *c, int node, int bid) {
  int tok = view_open_mark(VK_CORE_CLASS_IS, node, bid, NULL);
  view_stack[tok].c = c;
  view_stack[tok].val = 0;
  view_nodes++;
  return tok;
}
const char *view_core_class_is(Compiler *c, int node, unsigned reads) {
  for (int i = view_sp - 1; i >= 0; i--)
    if (view_stack[i].kind == VK_CORE_CLASS_IS && view_stack[i].c == c && view_stack[i].id == node) {
      view_stack[i].val |= (int)reads;
      return builtin_class_name_of_id(view_stack[i].saved);
    }
  return NULL;
}
unsigned view_class_is_read(int tok) { return tok >= 0 && tok < view_sp ? (unsigned)view_stack[tok].val : 0; }

int view_push_str_transform(Compiler *c, int id, StrTransform *t) {
  int tok = view_open_mark(VK_STR_TRANSFORM, id, 0, t);
  view_stack[tok].c = c;
  view_nodes++;
  return tok;
}

StrTransform *view_str_transform(const Compiler *c, int id) {
  if (!view_nodes) return NULL;
  for (int i = view_sp - 1; i >= 0; i--)
    if (view_stack[i].kind == VK_STR_TRANSFORM && view_stack[i].c == c && view_stack[i].id == id)
      return (StrTransform *)view_stack[i].pre;
  return NULL;
}
int view_own_match(const Compiler *c, int id) {
  const StrTransform *t = view_str_transform(c, id);
  return t && t->own_match;
}

/* An element write whose index the enclosing joint guard tested, and with
   RANGE_TESTED_OPND its right-hand side's nil too. */
int view_push_range_tested(Compiler *c, int id, int tested) {
  int tok = view_open_mark(VK_RANGE_TESTED, id, tested | RANGE_TESTED_INDEX, NULL);
  view_stack[tok].c = c;
  view_nodes++;
  return tok;
}
int view_range_tested(Compiler *c, int id) {
  for (int i = view_sp - 1; i >= 0; i--)
    if (view_stack[i].kind == VK_RANGE_TESTED && view_stack[i].c == c && view_stack[i].id == id)
      return view_stack[i].saved;
  return 0;
}

/* A node emitted where its value is thrown away (emit_expr_for_effect). */
int view_push_discarded(Compiler *c, int id) {
  int tok = view_open_mark(VK_DISCARDED, id, 1, NULL);
  view_stack[tok].c = c;
  view_nodes++;
  return tok;
}
int view_discarded(const Compiler *c, int id) {
  if (id < 0) return 0;
  for (int i = view_sp - 1; i >= 0; i--)
    if (view_stack[i].kind == VK_DISCARDED && view_stack[i].c == c && view_stack[i].id == id) return 1;
  return 0;
}

/* A String receiver bound to a shadow copy of a handle's bytes. */
int view_push_str_shadow(Compiler *c, int id, int mode) {
  int tok = view_open_mark(VK_STR_SHADOW, id, mode, NULL);
  view_stack[tok].c = c;
  view_nodes++;
  return tok;
}
int view_str_shadow(const Compiler *c, int id) {
  if (id < 0) return 0;
  for (int i = view_sp - 1; i >= 0; i--)
    if (view_stack[i].kind == VK_STR_SHADOW && view_stack[i].c == c && view_stack[i].id == id)
      return view_stack[i].saved;
  return 0;
}

/* A result capture follows the existing unwind path on an arm refusal.
   It leaves type views and the method plan unchanged. */
int view_capture_result(OperandResult *result, Buf *pre, Buf *value) {
  *result = (OperandResult){ .pre = pre, .value = value, .tmp = -1 };
  return view_open_mark(VK_PRE_RESULT, -1, 0, result);
}

OperandResult *view_operand_result(const Buf *value) {
  for (int i = view_sp - 1; i >= 0; i--) {
    if (view_stack[i].kind != VK_PRE_RESULT) continue;
    OperandResult *r = (OperandResult *)view_stack[i].pre;
    return r->pre == g_pre && r->value == value ? r : NULL;
  }
  return NULL;
}

/* A wrapper around the returned slot or a retracted prelude cancels reuse. */
int view_finish_result(Compiler *c, int tok) {
  const OperandResult *r = view_stack[tok].pre;
  view_pop(c, tok);
  return r->value->len == r->value_end && r->pre->len >= r->pre_end ? r->tmp : -1;
}

/* An operand the nil arm's head already evaluated into a temp ahead of the call. */
int view_push_head_held(Compiler *c, int id) {
  int tok = view_open_mark(VK_HEAD_HELD, id, 1, NULL);
  view_stack[tok].c = c;
  view_nodes++;
  return tok;
}
int view_head_held(const Compiler *c, int id) {
  if (id < 0) return 0;
  for (int i = view_sp - 1; i >= 0; i--)
    if (view_stack[i].kind == VK_HEAD_HELD && view_stack[i].c == c && view_stack[i].id == id) return 1;
  return 0;
}

/* A call receiver whose nil its nil arm has already tested (1: tested,
   2: cold out-of-range test, 3: own-guard pending, 4: own-guard written). */
int view_push_nil_tested(Compiler *c, int id, int mode) {
  int tok = view_open_mark(VK_NIL_TESTED, id, mode, NULL);
  view_stack[tok].c = c;
  view_nodes++;
  return tok;
}
int view_nil_tested_mode(const Compiler *c, int id) {
  if (id < 0) return 0;
  for (int i = view_sp - 1; i >= 0; i--)
    if (view_stack[i].kind == VK_NIL_TESTED && view_stack[i].c == c && view_stack[i].id == id)
      return view_stack[i].saved;
  return 0;
}
int view_nil_tested(const Compiler *c, int id) { return view_nil_tested_mode(c, id) != 0; }
int view_nil_cold(const Compiler *c, int id) { return view_nil_tested_mode(c, id) == 2; }

/* A nil arm that leaves the receiver's test to the call's own guard opens
   VK_NIL_TESTED at 3 (emit_nil_target_own); the guard that writes the test
   says so here, and the arm reads the 4 before it pops. */
void view_nil_test_written(Compiler *c, int recv) {
  if (recv < 0) return;
  for (int i = view_sp - 1; i >= 0; i--) {
    if (view_stack[i].kind == VK_NIL_TESTED && view_stack[i].c == c && view_stack[i].id == recv) {
      if (view_stack[i].saved == 3) view_stack[i].saved = 4;
      return;
    }
  }
}

int view_push_nilnarrow(Compiler *c, int id, TyKind t) {
  int tok = view_open_mark(VK_NILNARROW, id, (int)t, NULL);
  view_stack[tok].c = c;
  unsigned long e0 = comp_ty_edits;
  comp_touch_node(c, id);
  comp_view_ty_edits += comp_ty_edits - e0;
  view_nodes++;
  return tok;
}
int view_nilnarrow_override(const Compiler *c, int id, TyKind *out) {
  if (!view_nodes || id < 0) return 0;
  for (int i = view_sp - 1; i >= 0; i--)
    if (view_stack[i].kind == VK_NILNARROW && view_stack[i].c == c && view_stack[i].id == id) {
      if (out) *out = (TyKind)view_stack[i].saved;
      return 1;
    }
  return 0;
}

/* One view for a whole body. A node per entry would make VIEW_MAX a
   limit on block size. The saved types belong to this particular use of
   the fact, so an inner block restores the outer view even on refusal. */
typedef struct {
  ArmBinding binding;
  ArmRead read;
  NodeTypeView saved[];
} BindingView;

static void binding_view_restore(Compiler *c, BindingView *v) {
  unsigned long e0 = comp_ty_edits;
  arm_bind_slots(&v->binding, 1);
  const ArmFact *f = &v->read.fact;
  for (int i = f->n - 1; i >= 0; i--)
    if (comp_node_in(c, f->nodes[i])) exchange_type_view(c, f->nodes[i], v->saved[i]);
  arm_read_release(&v->read);
  comp_view_ty_edits += comp_ty_edits - e0;
}

static int binding_open(Compiler *c, int block, const ArmBinding *b, ArmRead read) {
  int tok = view_open_mark(VK_BINDING, block, 0, NULL);
  view_stack[tok].c = c;
  view_nodes++;
  const ArmFact *f = &read.fact;
  BindingView *v = sp_xmalloc(sizeof *v + (size_t)f->n * sizeof *v->saved);
  *v = (BindingView){ *b, read };
  view_stack[tok].pre = v;
  for (int i = 0; i < f->n; i++)
    if (comp_node_in(c, f->nodes[i]))
      v->saved[i] = exchange_type_view(c, f->nodes[i], (NodeTypeView){ f->types[i], 1 });
  return tok;
}

int view_push_binding(Compiler *c, int block, const ArmBinding *b, const int *bb, int bn) {
  /* Only a changed binding has an arm fact to check. Opening a view
     for the settled body would hide its calls from --plan-check. */
  if (!b->changed) return -1;
  if (view_sp >= VIEW_MAX) view_too_deep();
  unsigned long e0 = comp_ty_edits;
  view_nodes++;
  ArmRead read = arm_read(c, block, b->type[0], b, bb, bn);
  arm_bind_slots(b, 0);
  view_nodes--;
  int tok = binding_open(c, block, b, read);
  comp_view_ty_edits += comp_ty_edits - e0;
  return tok;
}

/* A single-parameter dispatch arm uses its statement fact. The
   symbol-proc pair has its own fact and inherits the active binding. */
int view_push_iteration(Compiler *c, int block, TyKind kind, int pair) {
  if (view_sp >= VIEW_MAX) view_too_deep();
  unsigned long e0 = comp_ty_edits;
  view_nodes++;
  ArmBinding b = pair < 0 ? iteration_binding(c, block, kind) : (ArmBinding){0};
  arm_bind_slots(&b, 0);
  ArmRead read = iteration_read(c, block, kind, pair);
  view_nodes--;
  int tok = binding_open(c, block, &b, read);
  comp_view_ty_edits += comp_ty_edits - e0;
  return tok;
}

/* the entry on top, put back */
static void view_close(int tok) {
  if (view_stack[tok].kind == VK_PRE_RESULT) return;
  if (view_stack[tok].kind == VK_IE_BODY) {
    IeView *v = (IeView *)view_stack[tok].pre;
    ie_body_restore(view_stack[tok].c, v->body);
    g_cg.arm.ie_poly_node = v->node;
    g_cg.self.ie_discard_value = v->discard;
    g_cg.self.ie_nil_ivars = v->nil_ivars;
    free(v);
    view_nodes--;
    return;
  }
  if (view_stack[tok].kind == VK_ARM) { g_arm = view_stack[tok].arm_saved; return; }
  /* A typed face continues to VK_TYPE to restore the previous view. */
  if (tok == view_face) {
    view_face = view_stack[tok].arm_saved.pd_skip;
    if (view_stack[tok].kind == VK_FACE) return;
    view_stack[tok].kind = VK_TYPE;
  }
  if (view_stack[tok].kind == VK_STMT) { view_stmt = view_stack[tok].saved; return; }
  if (view_stack[tok].kind == VK_PROC_PARAMS) { view_proc_params_depth--; return; }
  if (view_stack[tok].kind == VK_DEDIT_OPEN) { view_stack[tok].c->dedit_open_node = view_stack[tok].saved; return; }
  if (view_stack[tok].kind == VK_BIND_PARKED) {
    /* (a refusal may have dropped the binding itself: its slot is then free, or another's) */
    if (g_argov.node[view_stack[tok].id] == BIND_PARKED(view_stack[tok].saved)) g_argov.node[view_stack[tok].id] = view_stack[tok].saved;
    return;
  }
  if (view_stack[tok].kind == VK_IO_BUILTIN) {
    view_stack[tok].c->io_builtin_node = view_stack[tok].saved;
  } else if (view_stack[tok].kind == VK_SN_HIDE) {
    view_stack[tok].c->sn_hide_node = view_stack[tok].saved;
  } else if (view_stack[tok].kind == VK_REF) {
    nt_ref_view_pop((NodeTable *)view_stack[tok].c->nt, view_stack[tok].saved);
  } else if (view_stack[tok].kind == VK_BINDING) {
    BindingView *v = (BindingView *)view_stack[tok].pre;
    binding_view_restore(view_stack[tok].c, v);
    free(v);
  } else if (view_stack[tok].kind == VK_BOXED_TEMPS) {
    BoxedTemps *v = (BoxedTemps *)view_stack[tok].pre;
    unsigned long e0 = comp_ty_edits;
    for (int i = v->n - 1; i >= 0; i--)
      exchange_type_view(view_stack[tok].c, v->items[i].node, v->items[i].prior);
    comp_view_ty_edits += comp_ty_edits - e0;
    free(v->items);
    free(v);
  } else if (view_stack[tok].kind == VK_TYPE) {
    unsigned long e0 = comp_ty_edits;
    exchange_type_view(view_stack[tok].c, view_stack[tok].id, view_stack[tok].prior);
    comp_view_ty_edits += comp_ty_edits - e0;
  } else if (view_stack[tok].kind == VK_NILNARROW) {
    unsigned long e0 = comp_ty_edits;
    comp_touch_node(view_stack[tok].c, view_stack[tok].id);
    comp_view_ty_edits += comp_ty_edits - e0;
  }
  view_nodes--;
}

int view_push(Compiler *c, int id, TyKind t) { return view_open(c, id, VK_TYPE, (int)t); }

void view_pop(Compiler *c, int tok) {
  if (tok != view_sp - 1) {
    fprintf(stderr, "spinel: internal error: codegen view popped out of order\n");
    exit(1);
  }
  (void)c;
  view_sp--;
  view_close(tok);
}

int view_depth(void) { return view_nodes; }
int view_depth_beside(const Compiler *c, int id) {
  int n = view_nodes;
  for (int i = view_sp - 1; i >= 0 && n > 0; i--)
    if (view_stack[i].kind == VK_STR_TRANSFORM && view_stack[i].c == c && view_stack[i].id != id) n--;
  return n;
}

/* the stack's position and the bindings' fill, for view_unwind: every
   entry opened since, the arm context's too, and every binding */
ViewMark view_mark(void) { return (ViewMark){ view_sp, g_argov.n }; }

/* A refusal longjmps out of an emission past its view_pop. The recovery
   point saved the depth before it and puts back every view opened since,
   the latest first, so a dropped arm leaves no node seen as another kind. */
void view_unwind(ViewMark mark) {
  while (view_sp > mark.depth) {
    view_sp--;
    view_close(view_sp);
  }
  if (g_argov.n > mark.bindings) view_unbind(mark.bindings);
}

/* A constant receiver whose read effect already ran (saved is zero), or
   whose slot address the enclosing call held in _p<saved>. */
static int view_const_read_find(Compiler *c, int id, int slot) {
  for (int i = view_sp - 1; i >= 0; i--)
    if (view_stack[i].kind == VK_CONST_READ && view_stack[i].c == c && view_stack[i].id == id &&
        (view_stack[i].saved != 0) == slot) return view_stack[i].saved;
  return -1;
}

int view_const_read_done(Compiler *c, int id) { return view_const_read_find(c, id, 0) == 0; }

int view_const_slot(Compiler *c, int id) {
  int temp = view_const_read_find(c, id, 1);
  return temp < 0 ? 0 : temp;
}

int view_push_const_slot(Compiler *c, int id, int temp) {
  int tok = view_open_mark(VK_CONST_READ, id, temp, NULL);
  view_stack[tok].c = c;
  view_nodes++;
  return tok;
}

int view_push_const_read(Compiler *c, int id) { return view_push_const_slot(c, id, 0); }
