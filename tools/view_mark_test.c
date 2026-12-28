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
  comp_free(c);
  nt_free(nt);
  return 0;
}
