#ifndef SP_NEWLIB_UCONTEXT_H
#define SP_NEWLIB_UCONTEXT_H
#if __has_include_next(<ucontext.h>)
#include_next <ucontext.h>
#else
#include <signal.h>
#include <errno.h>
typedef struct ucontext_t {
  struct ucontext_t *uc_link;
  stack_t uc_stack;
  int uc_mcontext;
} ucontext_t;
static inline int getcontext(ucontext_t *u) { (void)u; errno = ENOSYS; return -1; }
static inline int setcontext(const ucontext_t *u) { (void)u; errno = ENOSYS; return -1; }
static inline void makecontext(ucontext_t *u, void (*f)(void), int n, ...) { (void)u; (void)f; (void)n; }
static inline int swapcontext(ucontext_t *o, const ucontext_t *u) { (void)o; (void)u; errno = ENOSYS; return -1; }
#endif
#endif
