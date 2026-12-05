#ifndef SP_NEWLIB_NETDB_H
#define SP_NEWLIB_NETDB_H
#if __has_include_next(<netdb.h>)
#include_next <netdb.h>
#endif
#if !defined(AI_PASSIVE) || (defined(LWIP_HDR_NETDB_H) && !LWIP_NETDB_HAS_GAI_STRERROR)
static inline const char *gai_strerror(int e) { (void)e; return "name resolution failed"; }
#else
_BEGIN_STD_C
const char *gai_strerror(int);
_END_STD_C
#endif
#ifndef AI_PASSIVE
#include <sys/socket.h>
struct addrinfo {
  int ai_flags, ai_family, ai_socktype, ai_protocol;
  socklen_t ai_addrlen;
  struct sockaddr *ai_addr;
  char *ai_canonname;
  struct addrinfo *ai_next;
};
#define AI_PASSIVE     0x01
#define AI_CANONNAME   0x02
#define AI_NUMERICHOST 0x04
#define AI_NUMERICSERV 0x400
#define NI_MAXSERV 32
#define NI_NUMERICHOST 1
#define NI_NUMERICSERV 2
#define EAI_AGAIN    (-3)
#define EAI_FAIL     (-4)
#define EAI_FAMILY   (-6)
#define EAI_NONAME   (-2)
#define EAI_SERVICE  (-8)
#define EAI_SOCKTYPE (-7)
static inline int getaddrinfo(const char *n, const char *s, const struct addrinfo *h, struct addrinfo **r) {
  (void)n; (void)s; (void)h; (void)r; return EAI_FAIL;
}
static inline void freeaddrinfo(struct addrinfo *a) { (void)a; }
static inline int getnameinfo(const struct sockaddr *a, socklen_t al, char *h, socklen_t hl, char *s, socklen_t sl, int f) {
  (void)a; (void)al; (void)h; (void)hl; (void)s; (void)sl; (void)f; return EAI_FAIL;
}
#endif
#ifndef NI_MAXHOST
#define NI_MAXHOST 1025
#endif
#endif
