/* view_state.h -- Layer 1 scoped emission view stack, argument-hoist
   bindings, and arm context (extracted from codegen_view.c for #20000). */
#ifndef SPINEL_VIEW_STATE_H
#define SPINEL_VIEW_STATE_H

#include "compiler.h"
#include "analyze.h"
#include "sp_buf.h"

#include <stddef.h>

#define MAX_ARG_OVERRIDE 64
#define ARGOV_TEXT_LEN 640

#define ARGOV_OINT     1u
#define ARGOV_RAN      2u
#define ARGOV_HELD     4u
#define ARGOV_HANDLE   8u
#define ARGOV_RETAINED 16u
#define ARGOV_STORE    32u
#define ARGOV_COPIED   64u

typedef struct { int value, handle, read_handle; } BoundTemps;
typedef struct {
  int *node;
  BoundTemps *temps;
  char (*text)[ARGOV_TEXT_LEN];
  unsigned char *flag;
  int n;
} CgArgovState;
extern CgArgovState g_argov;

typedef struct { int depth, bindings; } ViewMark;

typedef enum { TARGET_DELEGATE, TARGET_REPLACE, TARGET_SWAP, TARGET_INDEX_CTOR } ViewTarget;

/* A String bang's builtin transform borrows its wrapper's receiver.
   A substitution block publishes its own match temp back to that wrapper.
   match_decl holds the wrapper's declaration when the loop can run
   inside a nested statement expression. */
typedef struct {
  char plain[64];
  int nil_tested, own_match, matched, match_decl;
  int handle, bytes, length;
} StrTransform;

enum { RANGE_TESTED_INDEX = 1, RANGE_TESTED_OPND = 2 };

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
typedef struct {
  int pd_skip, prbd_skip, builtin_arm, facts_call, send_split, each_inline, each_dispatch, gap_watch;
  int *gap_hit;
  const char *arm_cls;
  const DsendFrame *dsend;
  int count_arm;
  struct SwitchRtId *rt_switch;
  const MasgnBack *masgn_back;
  int root_arm;
  int blank_slate_id;
  int native_handle_node;
  int at_checked;
  int effect_id;
  int root_split;
  int ext_recv;
  const char *ext_name;
} ArmCtx;
extern ArmCtx g_arm;

typedef struct BoxedTemps BoxedTemps;

typedef struct {
  Buf *pre, *value;
  size_t pre_end, value_end;
  int tmp;
} OperandResult;

static inline int view_builtin_arm_call(int id) { return g_arm.builtin_arm && g_arm.pd_skip == id; }

/* Codegen hook registration (refusal on stack overflow + one-face temp check). */
void view_set_codegen_hooks(void (*refuse_fn)(Compiler *, int, const char *),
                            int (*one_face_fn)(int, int));

/* Generic callback and slot-parking primitives for codegen-specific views. */
int view_push_callback(Compiler *c, int node, void *ctx, void (*on_close)(Compiler *, void *),
                       int counts_as_node);
void view_set_callback_ctx(int tok, void *ctx);
void view_park_slot(int slot, int node);
void view_bind_unpark(Compiler *c, int n);

/* Argument-hoist binding stack. */
void argov_reserve(void);
int view_bind(int node, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
int view_bind_o(int node, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
int view_substitute_str_read(int node, int handle);
int view_substitute_temp(int node, int t);
int view_bind_temp(int node, int t);
int view_bind_temp_form(int node, int t, int optional);
int view_bind_temp_read(int node, const char *reader, int t);
int view_rendered_temp(int node, int from, const char *text, char *is_o);
int ran_first_temp_of(int node);
int ran_first_handle(int node);
int ran_first_read_handle(int node);
void ran_first_bind(int v, int t, int th);
int ran_first_bind_o(int v, int t, int th, int to);
void ran_first_bind_read(int v, int th);
ViewMark view_bind_typed_temp(Compiler *c, int node, int temp, TyKind type);
void view_unbind(int n);
void view_bind_as(int node, int of);
int view_slot_for(int node);
int view_value_slot(Compiler *c, int v);
int view_ran_first(int node);
const char *view_held_text(int node);
int view_held(int node);
void view_hold(int slot);
void view_hold_handle(int slot);
int view_copied(int node);
void view_mark_copied(int node, int start);
int view_held_handle(int node);
int view_store_since(int first);
void view_retain(int slot);
int view_retained(int node);

/* View stack push / pop / unwind / depth. */
int view_push(Compiler *c, int id, TyKind t);
void view_pop(Compiler *c, int tok);
int view_depth(void);
int view_depth_beside(const Compiler *c, int id);
ViewMark view_mark(void);
void view_unwind(ViewMark mark);

/* Arm context views. */
int view_push_arm(int pd_skip, int prbd_skip, int builtin_arm);
void view_push_builtin_probe(int id, int *hit);
int view_push_gap_watch(int id, int *hit);
int view_push_dsend(const DsendFrame *f);
int view_push_rt_switch(struct SwitchRtId *s);
int view_push_masgn_back(const MasgnBack *mb);
int view_push_root_arm(int cid);
int view_push_at_checked(int id);
/* The setter call id emitted for its effect: nothing reads what its writer returns, which may not fit the call's
   type (emit_setter_call_for_effect). */
int view_push_effect(int id);
int view_push_ext_recv(int recv, const char *name);
int view_push_native_handle(int node);

/* Face, boxed temp, statement, conversion, and node-attribute views. */
int view_push_face(int node, TyKind kind);
int view_push_typed_face(Compiler *c, int node, TyKind kind, int retype);
int view_in_typed_face(void);
int view_face_top_is_retype(void);
void view_hold_boxed_temp(Compiler *c, int node, int temp, BoxedTemps **group);
int view_type_top(int node, TyKind *kind);
int view_face_top(int *node, TyKind *kind);
int view_push_stmt(int node, const void *pre);
int view_stmt_top(int *node, const void **pre);
int view_push_conversion(Compiler *c, int node, const void *plan);
const void *view_conversion(Compiler *c, int *node);
ViewMark io_builtin_view_open(Compiler *c, int node);

int view_push_target(Compiler *c, int node, const char *name, ViewTarget kind);
const char *view_target(Compiler *c, int node, int replacement_only);
const char *view_swap_target(Compiler *c, int node, int include_index_ctor);
const char *view_call_name(Compiler *c, int node);
const char *view_swap_name(Compiler *c, int node);
int view_is_index_ctor(Compiler *c, int node);
static inline int comp_index_ctor(Compiler *c, int id) {
  return nt_int(c->nt, id, "index_ctor", 0) != 0 || view_is_index_ctor(c, id);
}

int view_push_proc_params(Compiler *c, int block, int pn);
int view_proc_params(const Compiler *c, int block);
int view_push_dedit_open(Compiler *c, int id);
int view_push_sn_hide(Compiler *c, int id);
int view_push_ref(Compiler *c, int id, const char *key, int child);

int view_push_class_is(Compiler *c, int node, int ci);
int view_class_is(Compiler *c, int node, unsigned reads);
int view_push_core_class_is(Compiler *c, int node, int bid);
const char *view_core_class_is(Compiler *c, int node, unsigned reads);
unsigned view_class_is_read(int tok);

int view_push_str_transform(Compiler *c, int id, StrTransform *t);
StrTransform *view_str_transform(const Compiler *c, int id);
int view_own_match(const Compiler *c, int id);

int view_push_range_tested(Compiler *c, int id, int tested);
int view_range_tested(Compiler *c, int id);

int view_push_discarded(Compiler *c, int id);
int view_discarded(const Compiler *c, int id);

int view_push_str_shadow(Compiler *c, int id, int mode);
int view_str_shadow(const Compiler *c, int id);

int view_capture_result(OperandResult *result, Buf *pre, Buf *value);
OperandResult *view_operand_result_for(const Buf *pre, const Buf *value);
int view_finish_result(Compiler *c, int tok);

int view_push_head_held(Compiler *c, int id);
int view_head_held(const Compiler *c, int id);

int view_push_nil_tested(Compiler *c, int id, int mode);
int view_nil_tested_mode(const Compiler *c, int id);
int view_nil_tested(const Compiler *c, int id);
int view_nil_cold(const Compiler *c, int id);
void view_nil_test_written(Compiler *c, int recv);

int view_push_nilnarrow(Compiler *c, int id, TyKind t);
int view_nilnarrow_override(const Compiler *c, int id, TyKind *out);

int view_push_binding(Compiler *c, int block, const ArmBinding *b, const int *bb, int bn);
int view_push_iteration(Compiler *c, int block, TyKind kind, int pair);

int view_const_read_done(Compiler *c, int id);
int view_const_slot(Compiler *c, int id);
int view_push_const_slot(Compiler *c, int id, int temp);
int view_push_const_read(Compiler *c, int id);
/* The open views, the constant read view i is of (-1 for another kind), and a mark under which that read has not run:
   a method spliced into its own block has the same nodes (view_bind_park). */
int view_open_count(void);
int view_const_read_at(int i);
void view_hide_const_read(int id);

#endif /* SPINEL_VIEW_STATE_H */
