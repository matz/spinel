#ifndef SP_NEWLIB_SYS_MMAN_H
#define SP_NEWLIB_SYS_MMAN_H
#if __has_include_next(<sys/mman.h>)
#include_next <sys/mman.h>
#endif
#ifndef PROT_READ
#include <sys/types.h>
#include <errno.h>
#define PROT_NONE     0x0
#define PROT_READ     0x1
#define PROT_WRITE    0x2
#define PROT_EXEC     0x4
#define MAP_SHARED    0x01
#define MAP_PRIVATE   0x02
#define MAP_FIXED     0x10
#define MAP_ANONYMOUS 0x20
#define MAP_ANON      MAP_ANONYMOUS
#define MAP_FAILED    ((void *)-1)
#define MADV_NORMAL   0
#define MADV_DONTNEED 4
static inline void *mmap(void *a, size_t n, int p, int f, int fd, off_t o) {
  (void)a; (void)n; (void)p; (void)f; (void)fd; (void)o; errno = ENOSYS; return MAP_FAILED;
}
static inline int munmap(void *a, size_t n) { (void)a; (void)n; errno = ENOSYS; return -1; }
static inline int mprotect(void *a, size_t n, int p) { (void)a; (void)n; (void)p; errno = ENOSYS; return -1; }
static inline int madvise(void *a, size_t n, int f) { (void)a; (void)n; (void)f; errno = ENOSYS; return -1; }
#endif
#endif
