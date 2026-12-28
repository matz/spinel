#ifndef SP_NEWLIB_SYS_SOCKET_H
#define SP_NEWLIB_SYS_SOCKET_H
#if __has_include_next(<sys/socket.h>)
#include_next <sys/socket.h>
#endif
#ifndef AF_INET
#include <sys/types.h>
#include <stdint.h>
#include <errno.h>
typedef uint32_t socklen_t;
typedef uint16_t sa_family_t;
struct sockaddr { sa_family_t sa_family; char sa_data[14]; };
struct sockaddr_storage { sa_family_t ss_family; char ss_data[126]; };
#if __has_include_next(<sys/uio.h>)
#include_next <sys/uio.h>
#else
struct iovec { void *iov_base; size_t iov_len; };
#endif
struct msghdr {
  void *msg_name; socklen_t msg_namelen;
  struct iovec *msg_iov; int msg_iovlen;
  void *msg_control; socklen_t msg_controllen;
  int msg_flags;
};
struct cmsghdr { socklen_t cmsg_len; int cmsg_level; int cmsg_type; };
#define SP_CMSG_ALIGN(n) (((n) + sizeof(long) - 1) & ~(sizeof(long) - 1))
#define CMSG_LEN(n)   (SP_CMSG_ALIGN(sizeof(struct cmsghdr)) + (n))
#define CMSG_SPACE(n) (SP_CMSG_ALIGN(sizeof(struct cmsghdr)) + SP_CMSG_ALIGN(n))
#define CMSG_DATA(c)  ((unsigned char *)(c) + SP_CMSG_ALIGN(sizeof(struct cmsghdr)))
/* no call here receives a control message */
#define CMSG_FIRSTHDR(m)  ((struct cmsghdr *)0)
#define CMSG_NXTHDR(m, c) ((struct cmsghdr *)0)
#define AF_UNSPEC 0
#define AF_INET   2
#define AF_INET6  10
#define PF_UNSPEC AF_UNSPEC
#define PF_INET   AF_INET
#define PF_INET6  AF_INET6
#define SOCK_STREAM 1
#define SOCK_DGRAM  2
#define SOCK_RAW    3
#define SOCK_SEQPACKET 5
#define SOL_SOCKET  1
#define SO_DEBUG     1
#define SO_REUSEADDR 2
#define SO_TYPE      3
#define SO_ERROR     4
#define SO_DONTROUTE 5
#define SO_BROADCAST 6
#define SO_SNDBUF    7
#define SO_RCVBUF    8
#define SO_KEEPALIVE 9
#define SO_OOBINLINE 10
#define SO_LINGER    13
#define SO_REUSEPORT 15
#define SO_RCVLOWAT  18
#define SO_SNDLOWAT  19
#define SO_RCVTIMEO  20
#define SO_SNDTIMEO  21
#define SOMAXCONN 128
#define MSG_OOB       0x01
#define MSG_PEEK      0x02
#define MSG_DONTROUTE 0x04
#define MSG_CTRUNC    0x08
#define MSG_TRUNC     0x20
#define MSG_WAITALL   0x100
#define MSG_DONTWAIT  0x40
#define MSG_NOSIGNAL  0x4000
#define SHUT_RD   0
#define SHUT_WR   1
#define SHUT_RDWR 2
struct linger { int l_onoff; int l_linger; };
static inline int socket(int d, int t, int p) { (void)d; (void)t; (void)p; errno = ENOSYS; return -1; }
static inline int bind(int fd, const struct sockaddr *a, socklen_t l) { (void)fd; (void)a; (void)l; errno = ENOSYS; return -1; }
static inline int connect(int fd, const struct sockaddr *a, socklen_t l) { (void)fd; (void)a; (void)l; errno = ENOSYS; return -1; }
static inline int listen(int fd, int b) { (void)fd; (void)b; errno = ENOSYS; return -1; }
static inline int accept(int fd, struct sockaddr *a, socklen_t *l) { (void)fd; (void)a; (void)l; errno = ENOSYS; return -1; }
static inline int shutdown(int fd, int h) { (void)fd; (void)h; errno = ENOSYS; return -1; }
static inline ssize_t send(int fd, const void *b, size_t n, int f) { (void)fd; (void)b; (void)n; (void)f; errno = ENOSYS; return -1; }
static inline ssize_t recv(int fd, void *b, size_t n, int f) { (void)fd; (void)b; (void)n; (void)f; errno = ENOSYS; return -1; }
static inline ssize_t sendto(int fd, const void *b, size_t n, int f, const struct sockaddr *a, socklen_t l) {
  (void)fd; (void)b; (void)n; (void)f; (void)a; (void)l; errno = ENOSYS; return -1;
}
static inline ssize_t recvfrom(int fd, void *b, size_t n, int f, struct sockaddr *a, socklen_t *l) {
  (void)fd; (void)b; (void)n; (void)f; (void)a; (void)l; errno = ENOSYS; return -1;
}
static inline ssize_t sendmsg(int fd, const struct msghdr *m, int f) { (void)fd; (void)m; (void)f; errno = ENOSYS; return -1; }
static inline ssize_t recvmsg(int fd, struct msghdr *m, int f) { (void)fd; (void)m; (void)f; errno = ENOSYS; return -1; }
static inline int getsockopt(int fd, int lv, int o, void *v, socklen_t *l) { (void)fd; (void)lv; (void)o; (void)v; (void)l; errno = ENOSYS; return -1; }
static inline int setsockopt(int fd, int lv, int o, const void *v, socklen_t l) { (void)fd; (void)lv; (void)o; (void)v; (void)l; errno = ENOSYS; return -1; }
static inline int getsockname(int fd, struct sockaddr *a, socklen_t *l) { (void)fd; (void)a; (void)l; errno = ENOSYS; return -1; }
static inline int getpeername(int fd, struct sockaddr *a, socklen_t *l) { (void)fd; (void)a; (void)l; errno = ENOSYS; return -1; }
#endif
/* lwIP passes no descriptors, so it leaves this out */
#ifndef SCM_RIGHTS
#define SCM_RIGHTS 1
#endif
#ifndef AF_UNIX
#define AF_UNIX 1
#endif
#ifndef PF_UNIX
#define PF_UNIX AF_UNIX
#endif
_BEGIN_STD_C
int socketpair(int, int, int, int[2]);
_END_STD_C
#endif
