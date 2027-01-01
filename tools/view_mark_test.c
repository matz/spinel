#include "codegen_internal.h"
#undef NDEBUG
#include <assert.h>

/* src/main.c's, which this program is linked without: nothing here compiles a program again. */
void lazy_retry_note(int refused, const char *file, int line) { (void)refused; (void)file; (void)line; }
int lazy_retry_placed(const char *file, int line) { (void)file; (void)line; return 0; }

int main(void) {
  codegen_view_init();
  enum { N = 65536 };
  NodeTable *nt = nt_new_table();
  for (int i = 0; i < N; i++) nt_new_node(nt, "IntegerNode");
  Compiler *c = comp_new(nt);
  ViewMark outer = view_mark();
  BoxedTemps *held = NULL, *nested = NULL;
  for (int i = 0; i < N; i++) view_hold_boxed_temp(c, i, 1 + i, &held);
  ViewMark inner = view_mark();
  view_hold_boxed_temp(c, 0, N + 1, &nested);
  assert(ran_first_temp_of(0) == N + 1);
  view_unwind(inner);
  assert(g_argov.n == N);
  /* Every argument must still read its evaluated temp. Pop each after
     checking it so the reverse lookup stays linear over the whole test. */
  for (int i = N - 1; i >= 0; i--) {
    assert(ran_first_temp_of(i) == 1 + i);
    view_unbind(i);
  }
  view_unwind(outer);
  assert(view_depth() == 0 && !g_argov.n);

  /* Ref views override nt_ref, nt_ref_at, and preorder walks without mutating
     NodeTable storage or edits, support nested shadowing, and unwind cleanly
     on refusal. */
  int call = nt_new_kind(nt, NK_CallNode);
  int blk = nt_new_kind(nt, NK_BlockNode);
  int body = nt_new_kind(nt, NK_StatementsNode);
  int brk = nt_new_kind(nt, NK_BreakNode);
  int args0 = nt_new_kind(nt, NK_ArgumentsNode);
  int args1 = nt_new_kind(nt, NK_ArgumentsNode);
  int bare_call = nt_new_kind(nt, NK_CallNode);
  nt_node_set_arr(nt, body, "body", &brk, 1);
  nt_node_set_ref(nt, call, "arguments", args0);
  nt_node_set_ref(nt, call, "block", blk);
  nt_node_set_ref(nt, blk, "body", body);
  unsigned long edits_before = nt->edits;

  assert(nt_subtree_has_kind(nt, call, NK_BreakNode));
  assert(nt_subtree_contains(nt, call, brk));
  assert(!nt_ref_views_active());

  ViewMark rmark = view_mark();
  int t_args = view_push_ref(c, call, "arguments", args1);
  int t_blk = view_push_ref(c, call, "block", -1);
  int t_body = view_push_ref(c, blk, "body", -1);
  assert(nt->edits == edits_before);
  assert(nt_ref_views_active());
  assert(nt_ref(nt, call, "arguments") == args1);
  assert(nt_ref(nt, call, "block") == -1);
  assert(nt_ref(nt, blk, "body") == -1);
  assert(nt_ref_at(nt, call, 0) == args1);
  assert(nt_ref_at(nt, call, 1) == -1);
  assert(nt_ref_at(nt, blk, 0) == -1);
  assert(!nt_subtree_has_kind(nt, call, NK_BreakNode));
  assert(!nt_subtree_contains(nt, call, brk));

  /* Nested shadow on same (id, key) restores prior override on pop, and
     preorder walk observes both the shadowed ref and restored hidden ref. */
  int t_blk2 = view_push_ref(c, call, "block", body);
  assert(nt_ref(nt, call, "block") == body);
  assert(nt_subtree_has_kind(nt, call, NK_BreakNode));
  assert(nt_subtree_contains(nt, call, brk));
  view_pop(c, t_blk2);
  assert(nt_ref(nt, call, "block") == -1);
  assert(!nt_subtree_has_kind(nt, call, NK_BreakNode));

  /* Ref view on a hot slot not originally present in nd->rmask is walked by
     both nt_walk_preorder and nt_children, and inner -1 shadows outer view. */
  assert(!nt_subtree_has_kind(nt, bare_call, NK_BreakNode));
  int t_bare = view_push_ref(c, bare_call, "block", body);
  assert(nt_subtree_has_kind(nt, bare_call, NK_BreakNode));
  {
    int ch = -1, nch = 0, saw_body = 0;
    for (NtChildIter it = nt_children(nt, bare_call); nt_child_next(nt, &it, &ch); ) {
      nch++;
      if (ch == body) saw_body = 1;
    }
    assert(nch == 1 && saw_body == 1);
  }
  int t_bare_hide = view_push_ref(c, bare_call, "block", -1);
  assert(!nt_subtree_has_kind(nt, bare_call, NK_BreakNode));
  {
    int ch = -1, nch = 0;
    for (NtChildIter it = nt_children(nt, bare_call); nt_child_next(nt, &it, &ch); ) nch++;
    assert(nch == 0);
  }
  view_pop(c, t_bare_hide);
  assert(nt_subtree_has_kind(nt, bare_call, NK_BreakNode));
  view_pop(c, t_bare);
  assert(!nt_subtree_has_kind(nt, bare_call, NK_BreakNode));

  /* Unwind restores all open ref views and leaves edits untouched. */
  (void)t_args; (void)t_blk; (void)t_body;
  view_unwind(rmark);
  assert(view_depth() == 0 && nt->ref_views_n == 0 && !nt_ref_views_active() && nt->edits == edits_before);
  assert(nt_ref(nt, call, "arguments") == args0);
  assert(nt_ref(nt, call, "block") == blk);
  assert(nt_ref(nt, blk, "body") == body);
  assert(nt_subtree_has_kind(nt, call, NK_BreakNode));

  /* A write under a view goes to what is stored: the view still answers, and
     the write is there when it is popped. A parent map built meanwhile and a
     copy of the subtree are of the stored tree. */
  int t_w = view_push_ref(c, call, "block", -1);
  int t_abs = view_push_ref(c, bare_call, "block", blk);
  nt_node_set_ref(nt, call, "arguments", args1);
  assert(nt_ref(nt, call, "arguments") == args1);
  int blk2 = nt_new_kind(nt, NK_BlockNode);
  nt_node_set_ref(nt, call, "block", blk2);
  assert(nt_ref(nt, call, "block") == -1);
  assert(nt_parents(nt)[blk2] == call);
  int twin = nt_clone_subtree(nt, call);
  assert(nt_kind(nt, nt_ref(nt, twin, "block")) == NK_BlockNode);
  view_pop(c, t_abs);
  view_pop(c, t_w);
  assert(nt_ref(nt, call, "block") == blk2);
  assert(nt_ref(nt, bare_call, "block") == -1);
  nt_node_set_ref(nt, call, "arguments", args0);
  nt_node_set_ref(nt, call, "block", blk);

  /* Inference under a ref view must neither read stale pre-view memo entries
     nor pollute the memo for subsequent post-pop lookups. */
  int int_lit = nt_new_kind(nt, NK_IntegerNode);
  int str_lit = nt_new_kind(nt, NK_StringNode);
  int st_int = nt_new_kind(nt, NK_StatementsNode);
  int st_str = nt_new_kind(nt, NK_StatementsNode);
  int par_warm = nt_new_kind(nt, NK_ParenthesesNode);
  int par_cold = nt_new_kind(nt, NK_ParenthesesNode);
  nt_node_set_arr(nt, st_int, "body", &int_lit, 1);
  nt_node_set_arr(nt, st_str, "body", &str_lit, 1);
  nt_node_set_ref(nt, par_warm, "body", st_int);
  nt_node_set_ref(nt, par_cold, "body", st_int);
  assert(infer_type(c, par_warm) == TY_INT);
  int t_warm = view_push_ref(c, par_warm, "body", st_str);
  int t_cold = view_push_ref(c, par_cold, "body", st_str);
  assert(infer_type(c, par_warm) == TY_STRING);
  assert(infer_type(c, par_cold) == TY_STRING);
  view_pop(c, t_cold);
  view_pop(c, t_warm);
  assert(!nt_ref_views_active());
  assert(infer_type(c, par_warm) == TY_INT);
  assert(infer_type(c, par_cold) == TY_INT);

  /* Capacity exhaustion on view_push_ref during a recovering refusal must not
     leak an unowned ref_views entry or abort view_unwind. */
  ViewMark cap_mark = view_mark();
  view_push_ref(c, call, "block", -1);
  while (view_depth() < 256) view_push_sn_hide(c, call);
  assert(nt->ref_views_n == 1);
  int recovered = 0;
  g_unsup.probe = 1;
  if (setjmp(g_unsup.recover) == 0) {
    view_push_ref(c, call, "arguments", args1);
  } else {
    recovered = 1;
  }
  g_unsup.probe = 0;
  assert(recovered == 1);
  assert(nt->ref_views_n == 1);
  view_unwind(cap_mark);
  assert(view_depth() == 0 && nt->ref_views_n == 0);
  assert(nt_ref(nt, call, "block") == blk);

  comp_free(c);
  nt_free(nt);
  return 0;
}
