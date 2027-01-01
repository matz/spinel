#ifndef SPINEL_RUBY_THREAD_H
#define SPINEL_RUBY_THREAD_H
#include <ruby.h>
#include <sys/time.h>
typedef struct { unsigned char *bits; int maxfd; } rb_fdset_t;
static inline int rb_fd_max(const rb_fdset_t *set) { return set->maxfd; }
#define rb_fd_max rb_fd_max
void rb_fd_init(rb_fdset_t *);
void rb_fd_term(rb_fdset_t *);
void rb_fd_set(int, rb_fdset_t *);
int rb_fd_isset(int, const rb_fdset_t *);
int rb_thread_fd_select(int, rb_fdset_t *, rb_fdset_t *, rb_fdset_t *, struct timeval *);
typedef void rb_unblock_function_t(void *);
#define RUBY_UBF_IO ((rb_unblock_function_t *)(intptr_t)-1)
#define RUBY_UBF_PROCESS RUBY_UBF_IO
void *rb_thread_call_with_gvl(void *(*)(void *), void *);
#define RB_NOGVL_INTR_FAIL 0x1
#define RB_NOGVL_UBF_ASYNC_SAFE 0x2
#define RB_NOGVL_OFFLOAD_SAFE 0x4
void *rb_nogvl(void *(*)(void *), void *, rb_unblock_function_t *, void *, int);
void *rb_thread_call_without_gvl(void *(*)(void *), void *, rb_unblock_function_t *, void *);
#endif
