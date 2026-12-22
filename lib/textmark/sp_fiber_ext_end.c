/* The high end of the C from outside the program: linked right ahead of
   the runtime archive. See sp_fiber_text_end.c for the layout and its
   use. */
#include <stdint.h>
extern uintptr_t sp_fiber_text_marks[3];
void sp_fiber_ext_end(void) {}
__attribute__((constructor)) static void sp_fiber_ext_end_mark(void) {
  sp_fiber_text_marks[1] = (uintptr_t)(void *)sp_fiber_ext_end;
}
