#ifndef SP_NEWLIB_ARPA_INET_H
#define SP_NEWLIB_ARPA_INET_H
#if __has_include_next(<arpa/inet.h>)
#include_next <arpa/inet.h>
#endif
#if !__has_include_next(<arpa/inet.h>) || (defined(__PICOLIBC__) && defined(__ARPA_INET_H__))
#include <netinet/in.h>
#include <errno.h>
static inline const char *inet_ntop(int af, const void *src, char *dst, socklen_t n) {
  (void)af; (void)src; (void)dst; (void)n; errno = ENOSYS; return 0;
}
static inline int inet_pton(int af, const char *src, void *dst) { (void)af; (void)src; (void)dst; errno = ENOSYS; return -1; }
#endif
#endif
