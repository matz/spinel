/* The high end of spinel's own code.

   A linker places the main text's input sections in the order of its
   inputs, and the driver (src/main.c) and the test harness link

     generated program, sp_fiber_ext_begin.o, --link inputs and package
     objects (C extensions among them), sp_fiber_ext_end.o, runtime archive,
     this object, libm, libc and every -l library.

   The fault handler (sp_fiber.c) raises a fault on nil only out of
   [_start, here) less [sp_fiber_ext_begin, sp_fiber_ext_end): the
   program's code and the runtime's. C from outside (an extension, a
   --link object) lies between the ext markers, and a static link's libc
   above this one; every input's cold, startup and hot sections, which the
   linker gathers ahead of the main text, lie below _start. A link without
   the three markers, or with them out of that order, converts nothing.

   The markers sit under lib/textmark/, out of the lib/*.c globs that build
   the runtime archive: inside the archive they would land among the
   runtime's members, wherever the linker happened to pull them. Each
   records its own address from a constructor, which also keeps it through
   --gc-sections and -dead_strip; the runtime refers to none of them, so a
   link without them (a host of an --ext library, a hand-made link) still
   links, and converts nothing. */
#include <stdint.h>
extern uintptr_t sp_fiber_text_marks[3];
void sp_fiber_text_end(void) {}
__attribute__((constructor)) static void sp_fiber_text_end_mark(void) {
  sp_fiber_text_marks[2] = (uintptr_t)(void *)sp_fiber_text_end;
}
