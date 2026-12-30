#include "codegen_internal.h"
#undef NDEBUG
#include <assert.h>

/* src/main.c's, which this program is linked without: nothing here compiles a program again. */
void lazy_retry_note(int refused, const char *file, int line) { (void)refused; (void)file; (void)line; }
int lazy_retry_placed(const char *file, int line) { (void)file; (void)line; return 0; }

int main(void) {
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

  /* Ref views override nt_ref and nt_ref_at without mutating NodeTable storage
     or edits, support nested shadowing, and unwind cleanly on refusal. */
  int call = nt_new_kind(nt, NK_CallNode);
  int blk = nt_new_kind(nt, NK_BlockNode);
  int body = nt_new_kind(nt, NK_StatementsNode);
  int args0 = nt_new_kind(nt, NK_ArgumentsNode);
  int args1 = nt_new_kind(nt, NK_ArgumentsNode);
  nt_node_set_ref(nt, call, "arguments", args0);
  nt_node_set_ref(nt, call, "block", blk);
  nt_node_set_ref(nt, blk, "body", body);
  unsigned long edits_before = nt->edits;

  ViewMark rmark = view_mark();
  int t_args = view_push_ref(c, call, "arguments", args1);
  int t_blk = view_push_ref(c, call, "block", -1);
  int t_body = view_push_ref(c, blk, "body", -1);
  assert(nt->edits == edits_before);
  assert(nt_ref(nt, call, "arguments") == args1);
  assert(nt_ref(nt, call, "block") == -1);
  assert(nt_ref(nt, blk, "body") == -1);
  assert(nt_ref_at(nt, call, 0) == args1);
  assert(nt_ref_at(nt, call, 1) == -1);
  assert(nt_ref_at(nt, blk, 0) == -1);

  /* Nested shadow on same (id, key) restores prior override on pop. */
  int t_blk2 = view_push_ref(c, call, "block", body);
  assert(nt_ref(nt, call, "block") == body);
  view_pop(c, t_blk2);
  assert(nt_ref(nt, call, "block") == -1);

  /* Unwind restores all open ref views and leaves edits untouched. */
  (void)t_args; (void)t_blk; (void)t_body;
  view_unwind(rmark);
  assert(view_depth() == 0 && nt->ref_views_n == 0 && nt->edits == edits_before);
  assert(nt_ref(nt, call, "arguments") == args0);
  assert(nt_ref(nt, call, "block") == blk);
  assert(nt_ref(nt, blk, "body") == body);

  comp_free(c);
  nt_free(nt);
  return 0;
}
