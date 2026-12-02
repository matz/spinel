#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#ifndef __APPLE__
#include <dlfcn.h>
#endif

/* fork(2) fails with errno SPINEL_TEST_FORK_ERRNO for the first
   SPINEL_TEST_FORK_FAILS calls (-1: each call), then forks. */
static int fork_calls;
static pid_t test_fork(void) {
  const char *e = getenv("SPINEL_TEST_FORK_ERRNO");
  const char *n = getenv("SPINEL_TEST_FORK_FAILS");
  long fails = n ? strtol(n, NULL, 10) : -1;
  if (e && (fails < 0 || fork_calls < fails)) {
    fork_calls++;
    errno = (int)strtol(e, NULL, 10);
    return -1;
  }
#ifdef __APPLE__
  return fork();
#else
  pid_t (*real_fork)(void) = dlsym(RTLD_NEXT, "fork");
  return real_fork();
#endif
}
#ifdef __APPLE__
__attribute__((used)) static struct { const void *replacement, *original; }
interpose __attribute__((section("__DATA,__interpose"))) = {
  (const void *)(uintptr_t)&test_fork, (const void *)(uintptr_t)&fork
};
#else
pid_t fork(void) { return test_fork(); }
#endif
