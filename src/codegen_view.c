/* codegen_view.c -- Codegen-specific view wrappers and hook registration.
   The Layer 1 view stack, ArmCtx, and argument-hoist table live in
   src/view_state.{h,c}. */
#include "codegen_internal.h"
#include "sp_xalloc.h"
#include <stdlib.h>

void codegen_view_init(void) {
  view_set_codegen_hooks(unsupported_feature, one_face_is);
}

/* Is node in the body of method m, and not under the call being spliced? */
static int node_in_spliced_body(Compiler *c, const Scope *m, int call, int node) {
  const int *par = node >= 0 ? codegen_node_parents(c, node) : NULL;
  for (int p = node; par && p >= 0 && p < c->nt->count && p != call; p = par[p])
    if (p == m->def_node || p == m->body) return 1;
  return 0;
}

int view_bind_park(Compiler *c, const Scope *m, int call) {
  int n = 0;
  for (int i = 0; i < g_argov.n; i++) {
    int node = g_argov.node[i];
    if (!node_in_spliced_body(c, m, call, node)) continue;
    view_park_slot(i, node);
    n++;
  }
  for (int i = 0, open = view_open_count(); i < open; i++) {
    int read = view_const_read_at(i);
    if (read < 0 || !node_in_spliced_body(c, m, call, read)) continue;
    view_hide_const_read(read);
    n++;
  }
  return n;
}

void emit_recv_lvalue(Compiler *c, int node, Buf *b) {
  int slot = view_value_slot(c, node);
  if (slot >= 0) g_argov.flag[slot] |= ARGOV_STORE;
  /* (written, not read: a host's class was asked where the receiver was read, ext_sub_receiver) */
  int tok = view_push_ext_recv(-1, NULL);
  emit_expr(c, node, b);
  view_pop(c, tok);
}

typedef struct {
  IeBody body;
  int node, discard, nil_ivars;
} IeView;

static void ie_view_close(Compiler *c, void *ctx) {
  IeView *v = (IeView *)ctx;
  if (!v) return;
  ie_body_restore(c, v->body);
  g_cg.arm.ie_poly_node = v->node;
  g_cg.self.ie_discard_value = v->discard;
  g_cg.self.ie_nil_ivars = v->nil_ivars;
  free(v);
}

int view_push_ie_body(Compiler *c, int body, int cls, int call, int discard) {
  int tok = view_push_callback(c, body, NULL, ie_view_close, 1);
  IeView *v = sp_xmalloc(sizeof *v);
  v->body = (IeBody){ NULL, c->ie_map.poly_else };
  v->node = g_cg.arm.ie_poly_node;
  v->discard = g_cg.self.ie_discard_value;
  v->nil_ivars = g_cg.self.ie_nil_ivars;
  view_set_callback_ctx(tok, v);
  int fallback = call >= 0 && cls < 0;
  if (call >= 0) {
    g_cg.arm.ie_poly_node = call;
    g_cg.self.ie_discard_value = discard;
    if (fallback) g_cg.self.ie_nil_ivars = call + 1;
  }
  v->body = ie_body_retype(c, body, cls, fallback);
  return tok;
}

OperandResult *view_operand_result(const Buf *value) {
  return view_operand_result_for(g_pre, value);
}
