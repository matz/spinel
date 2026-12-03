/* wasm32-emscripten: <ucontext.h> is declared but there is no stack switching
   to implement it with (asyncify is not used for it), so, as on wasm32-wasi
   (lib/wasi/ucontext.h), the context calls fail: Fiber.new raises when a fiber
   is started, and the program body runs on the loader's stack
   (sp_main_stack_run). */
#include <errno.h>
#include <ucontext.h>

int getcontext(ucontext_t *u) { (void)u; errno = ENOSYS; return -1; }
int setcontext(const ucontext_t *u) { (void)u; errno = ENOSYS; return -1; }
void makecontext(ucontext_t *u, void (*f)(void), int n, ...) { (void)u; (void)f; (void)n; }
int swapcontext(ucontext_t *o, const ucontext_t *u) { (void)o; (void)u; errno = ENOSYS; return -1; }
