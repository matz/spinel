/* The high end of spinel's own code in a statically linked program.

   The driver (src/main.c) links this object right after the runtime
   archive and ahead of libm, libc and every -l library. A linker places
   the input sections of each kind in the order of its inputs, so in the
   main text this function comes after the program's code and the
   runtime's and before any of libc's. The fault handler (sp_fiber.c)
   takes [_start, here) as the code a fault on nil may be raised out of
   when libc is in the same executable: libc's malloc, stdio and locks lie
   above it, and libc's cold, startup and hot sections, which the linker
   gathers ahead of the main text, below _start.

   It sits under lib/textmark/, out of the lib/*.c globs that build the
   runtime archive: inside the archive it would land among the runtime's
   members, wherever the linker happened to pull it. */
void sp_fiber_text_end(void) {}
