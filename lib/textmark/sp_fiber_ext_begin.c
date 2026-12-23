/* The low end of the C from outside the program (--link inputs, package
   objects, C extensions): linked right after the generated program. See
   sp_fiber_text_end.c for the layout and its use. */
#include <stdint.h>
extern uintptr_t sp_fiber_text_marks[3];
void sp_fiber_ext_begin(void) {}
__attribute__((constructor)) static void sp_fiber_ext_begin_mark(void) {
  sp_fiber_text_marks[0] = (uintptr_t)(void *)sp_fiber_ext_begin;
}
