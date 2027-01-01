/* sp_net.c -- POSIX TCP / poll / process / shell primitives.
 * See sp_net.h. Pure C, no spinel-runtime dependency; no OpenSSL.
 *
 * Extracted from tep's lib/tep/sphttp.c (the POSIX-runtime core that
 * is generic across HTTP-shaped Spinel programs), per matz/spinel#1054
 * and OriPekelman/tep#12. HTTP framing + WebSocket accessors + TLS stay
 * framework-side.
 *
 * sp_net is a POSIX prefork/poll runtime (sockets, poll(2), fork,
 * sigaction). */
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE   /* accept4 */
#endif
#include "sp_net.h"
#include "sp_alloc.h"   /* sp_ffi_bin_len: the binary-safe return contract */


#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <signal.h>
#include <sys/uio.h>  /* struct iovec: recvmsg, sendmsg */
#include <sys/un.h>   /* UNIXSocket / UNIXServer */
/* (Windows, WASI and a bare newlib have no interface headers: an IPv6
   scope is then written as its index, and ip_address_list raises ENOSYS) */
#if !defined(_WIN32) && !defined(__wasi__) && (!defined(__has_include) || __has_include(<net/if.h>))
#include <net/if.h>   /* if_indextoname: an IPv6 address's scope by name */
#define SP_NET_HAVE_IF_NAMES 1
#endif
#if !defined(_WIN32) && !defined(__wasi__) && (!defined(__ANDROID__) || __ANDROID_API__ >= 24) && \
    (!defined(__has_include) || __has_include(<ifaddrs.h>))
#include <ifaddrs.h>  /* getifaddrs: Socket.ip_address_list */
#define SP_NET_HAVE_IFADDRS 1
#endif
#if defined(SP_NET_HAVE_IFADDRS) && defined(__linux__) && (!defined(__has_include) || __has_include(<linux/if_packet.h>))
#include <linux/if_packet.h>  /* sockaddr_ll: Socket.getifaddrs's AF_PACKET entries */
#define SP_NET_HAVE_PACKET 1
#endif
#if defined(SP_NET_HAVE_IFADDRS) && defined(AF_LINK) && (!defined(__has_include) || __has_include(<net/if_dl.h>))
#include <net/if_dl.h>  /* sockaddr_dl: the BSDs' and macOS's AF_LINK entries */
#define SP_NET_HAVE_LINK 1
#endif
#include <stddef.h>   /* offsetof (sockaddr_un packed length) */
#include <stdint.h>   /* SIZE_MAX */
#include <limits.h>   /* INT_MAX */
#include <time.h>     /* clock_gettime: recv_some_timeout's deadline */
#include "sp_sched.h"  /* sp_native_enter / sp_native_leave */
#if defined(SP_THREADS) && !defined(_WIN32)
#include <pthread.h>  /* sp_net_hostent_run's lock */
#endif

#define SP_NET_BUFSIZE 65536

/* Every socket is close-on-exec, as CRuby's are. The flag goes in with the
   call where the platform has it, not by fcntl afterwards: a spawn on another
   worker in between would inherit the descriptor. */
static int sp_net_set_cloexec(int fd) {
    if (fd >= 0) {
        int fl = fcntl(fd, F_GETFD);
        if (fl >= 0) fcntl(fd, F_SETFD, fl | FD_CLOEXEC);
    }
    return fd;
}
static int sp_net_socket_cloexec(int domain, int type, int protocol) {
#ifdef SOCK_CLOEXEC
    return socket(domain, type | SOCK_CLOEXEC, protocol);
#else
    return sp_net_set_cloexec(socket(domain, type, protocol));
#endif
}
static int sp_net_accept_cloexec(int sfd, struct sockaddr *addr, socklen_t *len) {
#if defined(__linux__)
    return SP_SIG_BLOCKING(accept4(sfd, addr, len, SOCK_CLOEXEC));
#else
    return sp_net_set_cloexec(SP_SIG_BLOCKING(accept(sfd, addr, len)));
#endif
}
/* ...on a non-blocking listen descriptor, which does not wait: no signal
   raises inside it, so a caller holding a lock (sp_io_nb_begin) gets it back */
static int sp_net_accept_cloexec_now(int sfd, struct sockaddr *addr, socklen_t *len) {
#if defined(__linux__)
    return accept4(sfd, addr, len, SOCK_CLOEXEC);
#else
    return sp_net_set_cloexec(accept(sfd, addr, len));
#endif
}

/* ---------- graceful shutdown ---------- */

static volatile sig_atomic_t sp_net_term_flag = 0;

/* The EAI_* code of the last lookup on this thread, 0 when it resolved.
   The helpers below answer -1 for a failed lookup and a failed socket call
   alike, so the raiser reads this to tell Socket::ResolutionError from an
   Errno. It is taken (and cleared) by sp_net_take_resolution_error. */
static SP_TLS int sp_net_gai_error = 0;

int sp_net_take_resolution_error(void) {
    int rc = sp_net_gai_error;
    sp_net_gai_error = 0;
    return rc;
}

/* A DNS lookup can take seconds (a resolver that does not answer, an mDNS
   name nobody has), so it runs on an offload thread (sp_offload_call) while
   this thread waits for it as for I/O: the other threads of this worker run
   meanwhile, and a collection does not wait for the lookup. getaddrinfo keeps
   nothing per thread, so it may run on any. The host is copied first, since
   a GC may run meanwhile and nothing may be rooting it; the copy and the
   job live on this thread's stack, which waits for the lookup to finish. */
struct sp_net_resolve_job {
    const char *host, *port;
    const struct addrinfo *hints;
    struct addrinfo **res;
    int rc;
};
static void sp_net_resolve_run(void *p) {
    struct sp_net_resolve_job *j = p;
    j->rc = getaddrinfo(j->host, j->port, j->hints, j->res);
}
/* The host getaddrinfo(3) is asked for a program's, as CRuby's ext/socket
   reads it: "" and "<any>" are the IPv4 wildcard and "<broadcast>" its
   broadcast address. NULL (nil) stays: the loopback, or the wildcard where
   AI_PASSIVE is given. */
const char *sp_net_host_name(const char *host) {
    if (!host || (*host && *host != '<')) return host;
    if (!*host || strcmp(host, "<any>") == 0) return "0.0.0.0";
    return strcmp(host, "<broadcast>") == 0 ? "255.255.255.255" : host;
}

static int sp_net_is_numeric_host(const char *host, int family) {
    if (!host || !*host || strchr(host, '%')) return 0;
    struct in_addr a4;
    struct in6_addr a6;
    if (family == AF_INET)  return inet_pton(AF_INET, host, &a4) == 1;
    if (family == AF_INET6) return inet_pton(AF_INET6, host, &a6) == 1;
    return inet_pton(AF_INET, host, &a4) == 1 || inet_pton(AF_INET6, host, &a6) == 1;
}

static int sp_net_is_numeric_port(const char *port) {
    if (!port) return 1;
    if (!*port) return 0;
    unsigned int val = 0;
    int digits = 0;
    for (const char *p = port; *p; p++) {
        if (*p < '0' || *p > '9') return 0;
        if (++digits > 5) return 0;
        val = val * 10u + (unsigned int)(*p - '0');
    }
    return val <= 65535u;
}

/* Numeric-IP fast path: fill sockaddr_in / sockaddr_in6 directly via inet_pton
   without getaddrinfo, sp_offload_call, or heap allocation. Falls through (-1)
   on scope IDs ('%'), hostnames, out-of-range ports, NULL/empty host, family
   mismatch, or insufficient output buffer capacity. */
static int sp_net_parse_numeric_sockaddr(int family, const char *host, int port,
                                         void *out, int cap) {
    if (!host || !*host || port < 0 || port > 65535 || !out || cap <= 0) return -1;
    if (strchr(host, '%')) return -1;
    if (family == AF_UNSPEC || family == AF_INET) {
        struct in_addr a4;
        if (inet_pton(AF_INET, host, &a4) == 1) {
            if (cap < (int)sizeof(struct sockaddr_in)) return -1;
            struct sockaddr_in sa4;
            memset(&sa4, 0, sizeof sa4);
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
            sa4.sin_len = (unsigned char)sizeof sa4;
#endif
            sa4.sin_family = AF_INET;
            sa4.sin_port   = htons((unsigned short)port);
            sa4.sin_addr   = a4;
            memcpy(out, &sa4, sizeof sa4);
            sp_net_gai_error = 0;
            return (int)sizeof sa4;
        }
    }
    if (family == AF_UNSPEC || family == AF_INET6) {
        struct in6_addr a6;
        if (inet_pton(AF_INET6, host, &a6) == 1) {
            if (cap < (int)sizeof(struct sockaddr_in6)) return -1;
            struct sockaddr_in6 sa6;
            memset(&sa6, 0, sizeof sa6);
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
            sa6.sin6_len = (unsigned char)sizeof sa6;
#endif
            sa6.sin6_family = AF_INET6;
            sa6.sin6_port   = htons((unsigned short)port);
            sa6.sin6_addr   = a6;
            memcpy(out, &sa6, sizeof sa6);
            sp_net_gai_error = 0;
            return (int)sizeof sa6;
        }
    }
    return -1;
}

static int sp_net_resolve(const char *host, const char *port,
                          const struct addrinfo *hints, struct addrinfo **res) {
#if defined(AI_NUMERICHOST) && defined(AI_NUMERICSERV)
    int want_fam = hints ? hints->ai_family : AF_UNSPEC;
    if ((!hints || !(hints->ai_flags & AI_CANONNAME)) &&
        sp_net_is_numeric_host(host, want_fam) && sp_net_is_numeric_port(port)) {
        struct addrinfo nhints;
        if (hints) nhints = *hints;
        else memset(&nhints, 0, sizeof nhints);
        nhints.ai_flags |= AI_NUMERICHOST;
        if (port) nhints.ai_flags |= AI_NUMERICSERV;
        int rc = getaddrinfo(host, port, &nhints, res);
        sp_net_gai_error = rc;
        return rc;
    }
#endif
    char buf[NI_MAXHOST];
    if (host) {
        size_t hlen = strlen(host);
        if (hlen >= sizeof buf) return sp_net_gai_error = EAI_NONAME;   /* longer than any DNS name */
        memcpy(buf, host, hlen + 1);
        host = buf;
    }
    struct sp_net_resolve_job j = { host, port, hints, res, 0 };
#if defined(SP_THREADS) && !defined(_WIN32)
    sp_offload_call(sp_net_resolve_run, &j);
#else
    sp_native_enter();   /* (no offload threads here: leave the world for it) */
    sp_net_resolve_run(&j);
    sp_native_leave();
#endif
    sp_net_gai_error = j.rc;
    return j.rc;
}

/* Self-pipe: the term handler writes a byte here so a blocked accept (via
 * poll) wakes even when the signal lands in the check-then-accept window. */
static int sp_net_sigpipe[2] = {-1, -1};
int sp_fd_up(int fd);   /* lib/sp_io.c */

static void sp_net_term_signal(int sig) {
    (void)sig;
    sp_net_term_flag = 1;
    if (sp_net_sigpipe[1] >= 0) {
        ssize_t w = write(sp_net_sigpipe[1], "x", 1);  /* write() is async-signal-safe */
        (void)w;
    }
}

int sp_net_install_term_handlers(void) {
    if (sp_net_sigpipe[0] < 0 && pipe(sp_net_sigpipe) == 0) {
        for (int i = 0; i < 2; i++) {
            sp_net_sigpipe[i] = sp_fd_up(sp_net_sigpipe[i]);
            int fl = fcntl(sp_net_sigpipe[i], F_GETFL, 0);
            if (fl >= 0) fcntl(sp_net_sigpipe[i], F_SETFL, fl | O_NONBLOCK);
            int fd = fcntl(sp_net_sigpipe[i], F_GETFD, 0);
            if (fd >= 0) fcntl(sp_net_sigpipe[i], F_SETFD, fd | FD_CLOEXEC);
        }
    }
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = sp_net_term_signal;
    sigemptyset(&sa.sa_mask);
    /* No SA_RESETHAND and no SA_RESTART: a repeated term signal must keep
     * hitting this handler (idempotent flag set) rather than the default
     * action -- the latter killed the process with 143 instead of letting
     * the accept loop exit cleanly. Without SA_RESTART, a signal during a
     * blocked accept/poll surfaces as EINTR. */
    sa.sa_flags = 0;
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT,  &sa, NULL);
    return 0;
}

int sp_net_shutdown_requested(void) {
    return (int)sp_net_term_flag;
}

/* Byte count written into the recv buffer by the most recent recv. The FFI
 * `:binstr` return mode reads this to build a binary-safe String of exactly
 * this many bytes (rather than strlen-truncating at the first NUL), so the same
 * recv functions serve both text (`:str`) and binary (`:binstr`) callers.
 * Single-threaded (the Fiber model is cooperative), so no locking is needed. */

/* Disable Nagle on a connection fd. TCP_NODELAY is a per-connection option, so
 * it must be set on each accepted fd, not just the listener -- otherwise small
 * writes (response headers, WebSocket frames) stall against delayed-ACK. */
void sp_net_set_nodelay(int fd) {
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
}

/* ---------- TCP socket lifecycle ---------- */

/* The backlog a server listens with when none is given: SOMAXCONN, as CRuby's
   TCPServer.new and UNIXServer.new pass it (ext/socket/ipsocket.c,
   unixsocket.c). The kernel caps it at its own limit (net.core.somaxconn on
   Linux, kern.ipc.somaxconn on macOS), so this asks for that limit; a smaller
   fixed number left a listener's queue short of what the host allows. */
#ifndef SOMAXCONN
#define SOMAXCONN 128
#endif
static int sp_net_backlog(int backlog) {
    return backlog > 0 ? backlog : SOMAXCONN;
}

/* TCPServer.new(host, port): like sp_net_listen but bound to a specific
   address, resolved through getaddrinfo (so "localhost" works). A NULL host
   is the wildcard address, and so is an empty one (sp_net_host_name). A
   backlog of 0 is SOMAXCONN. The port goes to the resolver as given, as
   CRuby passes it. Returns the listening fd, or -1. (#2922) */
int sp_net_listen_host(const char *host, int port, int backlog) {
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags    = AI_PASSIVE;
    char portbuf[16];
    snprintf(portbuf, sizeof(portbuf), "%d", port);
    if (sp_net_resolve(sp_net_host_name(host), portbuf, &hints, &res) != 0) return -1;
    int fd = -1, err = 0;
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
        fd = sp_net_socket_cloexec(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0) { err = errno; continue; }
        int one = 1;
        setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
        if (bind(fd, ai->ai_addr, ai->ai_addrlen) == 0 &&
            listen(fd, sp_net_backlog(backlog)) == 0) break;
        err = errno;
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    /* errno is what the last bind or listen failed with (EADDRINUSE for a
       port in use), which the caller raises (#11351) */
    if (fd < 0 && err) errno = err;
    return fd;
}

/* Socket.tcp_server_sockets(host, port): one listening fd per address the
   host resolves to, up to `cap`, into fds; returns how many. An IPv6 socket
   is IPv6-only so it can sit beside the IPv4 one on the same port, and port
   0 binds the first address to an ephemeral port that the rest then share.
   An address that cannot be bound is skipped. With none bound it returns 0
   and leaves errno and *op (the step that failed: "socket", "bind(2)" or
   "listen(2)") from the last attempt; -1 when the host does not resolve,
   with *op the resolver's message. The port goes to the resolver as given,
   as CRuby passes it, so the resolver decides what an out-of-range one is. */
int sp_net_listen_all(const char *host, int port, int *fds, int cap, const char **op) {
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags    = AI_PASSIVE;
    char portbuf[16];
    snprintf(portbuf, sizeof(portbuf), "%d", port);
    int rc = sp_net_resolve(sp_net_host_name(host), portbuf, &hints, &res);
    if (rc != 0) { *op = gai_strerror(rc); return -1; }
    int n = 0, e = 0;
    *op = "bind(2)";
    for (struct addrinfo *ai = res; ai && n < cap; ai = ai->ai_next) {
        int fd = sp_net_socket_cloexec(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0) { e = errno; *op = "socket(2)"; continue; }
        int one = 1;
        setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
#ifdef IPV6_V6ONLY
        if (ai->ai_family == AF_INET6)
            setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, &one, sizeof(one));
#endif
        /* port 0: every later address takes the port the first one got */
        if (n > 0 && port == 0) {
            int p0 = sp_net_local_port(fds[0]);
            if (ai->ai_family == AF_INET)
                ((struct sockaddr_in *)ai->ai_addr)->sin_port = htons((unsigned short)p0);
            else if (ai->ai_family == AF_INET6)
                ((struct sockaddr_in6 *)ai->ai_addr)->sin6_port = htons((unsigned short)p0);
        }
        if (bind(fd, ai->ai_addr, ai->ai_addrlen) != 0) { e = errno; *op = "bind(2)"; close(fd); continue; }
        if (listen(fd, SOMAXCONN) != 0) { e = errno; *op = "listen(2)"; close(fd); continue; }
        fds[n++] = fd;
    }
    freeaddrinfo(res);
    if (n == 0) errno = e ? e : EADDRNOTAVAIL;
    return n;
}

/* The local port a bound/listening fd ended up on (port 0 => ephemeral). */
int sp_net_local_port(int fd) {
    struct sockaddr_storage ss;
    socklen_t len = sizeof(ss);
    if (getsockname(fd, (struct sockaddr *)&ss, &len) != 0) return -1;
    if (ss.ss_family == AF_INET)  return (int)ntohs(((struct sockaddr_in *)&ss)->sin_port);
    if (ss.ss_family == AF_INET6) return (int)ntohs(((struct sockaddr_in6 *)&ss)->sin6_port);
    return -1;
}

/* Format an IPv4/IPv6 sockaddr into ipbuf and optional *port_out.
   Returns AF_INET / AF_INET6 on success, -1 otherwise. */
static int sp_net_sa_ip(const struct sockaddr *sa, char *ipbuf, int cap, int *port_out) {
    if (!sa || !ipbuf || cap <= 0) return -1;
    if (sa->sa_family == AF_INET) {
        const struct sockaddr_in *a = (const struct sockaddr_in *)sa;
        if (!inet_ntop(AF_INET, &a->sin_addr, ipbuf, (socklen_t)cap)) { ipbuf[0] = '\0'; return -1; }
        if (port_out) *port_out = (int)ntohs(a->sin_port);
        return AF_INET;
    }
    if (sa->sa_family == AF_INET6) {
        const struct sockaddr_in6 *a = (const struct sockaddr_in6 *)sa;
        if (!inet_ntop(AF_INET6, &a->sin6_addr, ipbuf, (socklen_t)cap)) { ipbuf[0] = '\0'; return -1; }
        /* a scoped address (link-local) keeps its scope, "fe80::1%lo", as
           getnameinfo(3) writes it for CRuby: the interface's name where
           the system has one for the index, else the index */
        if (a->sin6_scope_id) {
            size_t n = strlen(ipbuf);
#ifdef SP_NET_HAVE_IF_NAMES
            char ifn[IF_NAMESIZE];
            if (if_indextoname((unsigned)a->sin6_scope_id, ifn))
                snprintf(ipbuf + n, (size_t)cap - n, "%%%s", ifn);
            else
#endif
                snprintf(ipbuf + n, (size_t)cap - n, "%%%u", (unsigned)a->sin6_scope_id);
        }
        if (port_out) *port_out = (int)ntohs(a->sin6_port);
        return AF_INET6;
    }
    return -1;
}

/* The IP addresses of the host's interfaces, as Socket.ip_address_list
   lists them: each IPv4 and IPv6 address getifaddrs(3) reports, in its
   order, written into rows of `width` bytes. Answers the count, or -1
   (errno set) where the system has no getifaddrs. */
int sp_net_ip_address_list(char *rows, int width, int cap) {
#ifdef SP_NET_HAVE_IFADDRS
    struct ifaddrs *all = NULL;
    if (getifaddrs(&all) != 0) return -1;
    int n = 0;
    for (struct ifaddrs *p = all; p && n < cap; p = p->ifa_next) {
        if (!p->ifa_addr) continue;
        if (p->ifa_addr->sa_family != AF_INET && p->ifa_addr->sa_family != AF_INET6) continue;
        if (sp_net_sa_ip(p->ifa_addr, rows + (size_t)n * (size_t)width, width, NULL) < 0) continue;
        n++;
    }
    freeifaddrs(all);
    return n;
#else
    (void)rows; (void)width; (void)cap;
    errno = ENOSYS;
    return -1;
#endif
}

#ifdef SP_NET_HAVE_IFADDRS
/* the length of the sockaddr sa as CRuby counts it for an interface's
   address (ext/socket/socket.c sockaddr_len) */
static int sp_net_ifa_len(const struct sockaddr *sa) {
#ifdef SP_NET_HAVE_LINK
    if (sa->sa_len != 0) return sa->sa_len;
#endif
    switch (sa->sa_family) {
    case AF_INET: return (int)sizeof(struct sockaddr_in);
    case AF_INET6: return (int)sizeof(struct sockaddr_in6);
#ifdef SP_NET_HAVE_PACKET
    case AF_PACKET: return (int)offsetof(struct sockaddr_ll, sll_addr) + ((const struct sockaddr_ll *)sa)->sll_halen;
#endif
    }
    return (int)(offsetof(struct sockaddr, sa_family) + sizeof sa->sa_family);
}
/* the text and bytes of one of an interface's addresses (sp_net_ifaddr),
   the text as ext/socket/raddrinfo.c's rsock_inspect_sockaddr writes it */
static void sp_net_ifa_addr(const struct sockaddr *sa, sp_net_ifaddr_addr *o) {
    o->family = 0; o->rawlen = 0; o->text[0] = '\0';
    if (!sa) return;
    int fam = sa->sa_family;
    if (fam == AF_INET || fam == AF_INET6) {
        if (sp_net_sa_ip(sa, o->text, (int)sizeof o->text, NULL) >= 0) o->family = fam;
        return;
    }
    int socklen = sp_net_ifa_len(sa);
    int len = socklen < (int)sizeof o->raw ? socklen : (int)sizeof o->raw;
    memcpy(o->raw, sa, (size_t)len);
    o->rawlen = len;
    o->family = fam;
    size_t cap = sizeof o->text, n = 0;
    char *t = o->text;
#define SP_IFA_CAT(...) do { if (n < cap) { int w_ = snprintf(t + n, cap - n, __VA_ARGS__); if (w_ > 0) n += (size_t)w_; } } while (0)
#define SP_IFA_SEP() do { SP_IFA_CAT("%s", sep); sep = " "; } while (0)
    const char *sep = "[";
#ifdef SP_NET_HAVE_PACKET
    if (fam == AF_PACKET) {
        const struct sockaddr_ll *l = (const struct sockaddr_ll *)o->raw;
        size_t sl = (size_t)len;
        SP_IFA_CAT("PACKET");
        if (offsetof(struct sockaddr_ll, sll_protocol) + sizeof l->sll_protocol <= sl) {
            SP_IFA_SEP(); SP_IFA_CAT("protocol=%d", ntohs(l->sll_protocol));
        }
        if (offsetof(struct sockaddr_ll, sll_ifindex) + sizeof l->sll_ifindex <= sl) {
            char ifn[IF_NAMESIZE];
            SP_IFA_SEP();
            if (if_indextoname((unsigned)l->sll_ifindex, ifn) == NULL) SP_IFA_CAT("ifindex=%d", l->sll_ifindex);
            else SP_IFA_CAT("%s", ifn);
        }
        if (offsetof(struct sockaddr_ll, sll_hatype) + sizeof l->sll_hatype <= sl) {
            SP_IFA_SEP(); SP_IFA_CAT("hatype=%d", l->sll_hatype);
        }
        if (offsetof(struct sockaddr_ll, sll_pkttype) + sizeof l->sll_pkttype <= sl) {
            SP_IFA_SEP();
            if (l->sll_pkttype == PACKET_HOST) SP_IFA_CAT("HOST");
            else if (l->sll_pkttype == PACKET_BROADCAST) SP_IFA_CAT("BROADCAST");
            else if (l->sll_pkttype == PACKET_MULTICAST) SP_IFA_CAT("MULTICAST");
            else if (l->sll_pkttype == PACKET_OTHERHOST) SP_IFA_CAT("OTHERHOST");
            else if (l->sll_pkttype == PACKET_OUTGOING) SP_IFA_CAT("OUTGOING");
            else SP_IFA_CAT("pkttype=%d", l->sll_pkttype);
        }
        if (socklen != (int)offsetof(struct sockaddr_ll, sll_addr) + l->sll_halen) {
            SP_IFA_SEP();
            if (offsetof(struct sockaddr_ll, sll_halen) + sizeof l->sll_halen <= sl) SP_IFA_CAT("halen=%d", l->sll_halen);
        }
        if (offsetof(struct sockaddr_ll, sll_addr) < sl) {
            const unsigned char *hw = o->raw + offsetof(struct sockaddr_ll, sll_addr);
            size_t hl = l->sll_halen;
            if (sl < offsetof(struct sockaddr_ll, sll_addr) + hl) hl = sl - offsetof(struct sockaddr_ll, sll_addr);
            SP_IFA_SEP(); SP_IFA_CAT("hwaddr");
            for (size_t i = 0; i < hl; i++) SP_IFA_CAT("%s%02x", i == 0 ? "=" : ":", hw[i]);
        }
        if (sl < offsetof(struct sockaddr_ll, sll_halen) + sizeof l->sll_halen ||
            socklen != (int)offsetof(struct sockaddr_ll, sll_addr) + l->sll_halen) {
            SP_IFA_SEP(); SP_IFA_CAT("(%d bytes for %d bytes sockaddr_ll)", socklen, (int)sizeof(struct sockaddr_ll));
        }
        SP_IFA_CAT("]");
        return;
    }
#endif
#ifdef SP_NET_HAVE_LINK
    if (fam == AF_LINK) {
        /* the name, then the link-level address, as CRuby's (raddrinfo.c, AF_LINK) */
        const struct sockaddr_dl *d = (const struct sockaddr_dl *)sa;
        const char *endp = (const char *)d + socklen, *np = NULL, *ap = NULL;
        int nlen = 0, alen = 0, off;
        SP_IFA_CAT("LINK");
        if (offsetof(struct sockaddr_dl, sdl_data) < (size_t)socklen) {
            np = d->sdl_data;
            nlen = d->sdl_nlen;
            if (endp - np < nlen) nlen = (int)(endp - np);
        }
        off = d->sdl_nlen;
        if (offsetof(struct sockaddr_dl, sdl_data) + (size_t)off < (size_t)socklen) {
            ap = d->sdl_data + off;
            alen = d->sdl_alen;
            if (endp - ap < alen) alen = (int)(endp - ap);
        }
        SP_IFA_SEP();
        if (np) SP_IFA_CAT("%.*s", nlen, np);
        else SP_IFA_CAT("?");
        if (ap && 0 < alen) {
            SP_IFA_SEP();
            for (int i = 0; i < alen; i++) SP_IFA_CAT("%s%02x", i == 0 ? "" : ":", (unsigned char)ap[i]);
        }
        if ((size_t)socklen < offsetof(struct sockaddr_dl, sdl_nlen) + sizeof d->sdl_nlen ||
            (size_t)socklen < offsetof(struct sockaddr_dl, sdl_alen) + sizeof d->sdl_alen ||
            (size_t)socklen < offsetof(struct sockaddr_dl, sdl_slen) + sizeof d->sdl_slen ||
            (size_t)socklen < offsetof(struct sockaddr_dl, sdl_data) + (size_t)d->sdl_nlen + d->sdl_alen + d->sdl_slen) {
            SP_IFA_SEP(); SP_IFA_CAT("(%d bytes for %d bytes sockaddr_dl)", socklen, (int)sizeof(struct sockaddr_dl));
        }
        SP_IFA_CAT("]");
        return;
    }
#endif
    /* (a family with no text of its own: CRuby names the family it knows, which
       the families getifaddrs reports beside these are not) */
    if (fam == AF_UNSPEC) SP_IFA_CAT("UNSPEC");
    else SP_IFA_CAT("unknown address family %d", fam);
    (void)sep;
#undef SP_IFA_SEP
#undef SP_IFA_CAT
}

/* the flags as CRuby's Socket::Ifaddr#inspect writes them (ext/socket/ifaddr.c,
   ifaddr_inspect_flags): each IFF_* name in its list the system has, then
   the bits left in hex */
static void sp_net_ifa_flag_text(unsigned flags, char *t, size_t cap) {
    static const struct { unsigned flag; const char *name; } names[] = {
#ifdef IFF_UP
        { IFF_UP, "UP" },
#endif
#ifdef IFF_BROADCAST
        { IFF_BROADCAST, "BROADCAST" },
#endif
#ifdef IFF_DEBUG
        { IFF_DEBUG, "DEBUG" },
#endif
#ifdef IFF_LOOPBACK
        { IFF_LOOPBACK, "LOOPBACK" },
#endif
#ifdef IFF_POINTOPOINT
        { IFF_POINTOPOINT, "POINTOPOINT" },
#endif
#ifdef IFF_RUNNING
        { IFF_RUNNING, "RUNNING" },
#endif
#ifdef IFF_NOARP
        { IFF_NOARP, "NOARP" },
#endif
#ifdef IFF_PROMISC
        { IFF_PROMISC, "PROMISC" },
#endif
#ifdef IFF_NOTRAILERS
        { IFF_NOTRAILERS, "NOTRAILERS" },
#endif
#ifdef IFF_ALLMULTI
        { IFF_ALLMULTI, "ALLMULTI" },
#endif
#ifdef IFF_SIMPLEX
        { IFF_SIMPLEX, "SIMPLEX" },
#endif
#ifdef IFF_MASTER
        { IFF_MASTER, "MASTER" },
#endif
#ifdef IFF_SLAVE
        { IFF_SLAVE, "SLAVE" },
#endif
#ifdef IFF_MULTICAST
        { IFF_MULTICAST, "MULTICAST" },
#endif
#ifdef IFF_PORTSEL
        { IFF_PORTSEL, "PORTSEL" },
#endif
#ifdef IFF_AUTOMEDIA
        { IFF_AUTOMEDIA, "AUTOMEDIA" },
#endif
#ifdef IFF_DYNAMIC
        { IFF_DYNAMIC, "DYNAMIC" },
#endif
#ifdef IFF_LOWER_UP
        { IFF_LOWER_UP, "LOWER_UP" },
#endif
#ifdef IFF_DORMANT
        { IFF_DORMANT, "DORMANT" },
#endif
#ifdef IFF_ECHO
        { IFF_ECHO, "ECHO" },
#endif
    };
    size_t n = 0;
    const char *sep = " ";
    t[0] = '\0';
    for (size_t k = 0; k < sizeof names / sizeof *names; k++) {
        if (!(flags & names[k].flag)) continue;
        int w = snprintf(t + n, n < cap ? cap - n : 0, "%s%s", sep, names[k].name);
        if (w > 0 && n + (size_t)w < cap) n += (size_t)w;
        flags &= ~names[k].flag;
        sep = ",";
    }
    if (flags && n < cap) snprintf(t + n, cap - n, "%s%#x", sep, flags);
}
#endif

/* Socket.getifaddrs's entries (sp_net_ifaddr), in getifaddrs(3)'s order,
   into *out (malloc'ed; the caller frees it). Answers the count, or -1
   (errno set) where the system has no getifaddrs. An address of a family
   with no text here is no address (nil). */
int sp_net_ifaddrs(sp_net_ifaddr **out) {
    *out = NULL;
#ifdef SP_NET_HAVE_IFADDRS
    struct ifaddrs *all = NULL;
    if (getifaddrs(&all) != 0) return -1;
    int cnt = 0;
    for (struct ifaddrs *p = all; p; p = p->ifa_next) cnt++;
    sp_net_ifaddr *rows = (sp_net_ifaddr *)calloc((size_t)(cnt ? cnt : 1), sizeof *rows);
    if (!rows) { freeifaddrs(all); errno = ENOMEM; return -1; }
    int n = 0;
    for (struct ifaddrs *p = all; p; p = p->ifa_next, n++) {
        sp_net_ifaddr *r = &rows[n];
        snprintf(r->name, sizeof r->name, "%s", p->ifa_name ? p->ifa_name : "");
        r->ifindex = p->ifa_name ? if_nametoindex(p->ifa_name) : 0;
        r->flags = (unsigned)p->ifa_flags;
        sp_net_ifa_flag_text(r->flags, r->flag_text, sizeof r->flag_text);
        sp_net_ifa_addr(p->ifa_addr, &r->a[0]);
        sp_net_ifa_addr(p->ifa_netmask, &r->a[1]);
        sp_net_ifa_addr((p->ifa_flags & IFF_BROADCAST) ? p->ifa_broadaddr : NULL, &r->a[2]);
#ifdef IFF_POINTOPOINT
        sp_net_ifa_addr((p->ifa_flags & IFF_POINTOPOINT) ? p->ifa_dstaddr : NULL, &r->a[3]);
#endif
    }
    freeifaddrs(all);
    *out = rows;
    return n;
#else
    errno = ENOSYS;
    return -1;
#endif
}

/* The local/peer IP of a socket fd as text into ipbuf; returns the port, or
   -1. peer != 0 reads the remote end (getpeername). */
int sp_net_sock_ip(int fd, int peer, char *ipbuf, int cap) {
    struct sockaddr_storage ss;
    socklen_t len = sizeof(ss);
    int r = peer ? getpeername(fd, (struct sockaddr *)&ss, &len)
                 : getsockname(fd, (struct sockaddr *)&ss, &len);
    if (r != 0) return -1;
    int port = -1;
    if (sp_net_sa_ip((const struct sockaddr *)&ss, ipbuf, cap, &port) < 0) return -1;
    return port;
}

/* The peer's IP of a connected socket fd as text ("" when it has none: a
   UNIX socket, or a closed one), for an FFI caller that reads a string back
   (a server's `REMOTE_ADDR`). Per thread, as sp_net_recv_some's buffer. */
static SP_TLS char sp_net_peer_ip_buf[64];
const char *sp_net_peer_ip(int fd) {
    if (sp_net_sock_ip(fd, 1, sp_net_peer_ip_buf, (int)sizeof sp_net_peer_ip_buf) < 0)
        sp_net_peer_ip_buf[0] = '\0';
    return sp_net_peer_ip_buf;
}

/* The local/peer address of a socket fd as the packed sockaddr bytes, into
   out: their length, or -1 with errno set. peer != 0 reads the remote end. */
int sp_net_sock_name(int fd, int peer, void *out, int cap) {
    struct sockaddr_storage ss;
    socklen_t len = sizeof(ss);
    int r = peer ? getpeername(fd, (struct sockaddr *)&ss, &len)
                 : getsockname(fd, (struct sockaddr *)&ss, &len);
    if (r != 0) return -1;
    if (len > (socklen_t)sizeof(ss)) len = sizeof(ss);
    if ((int)len > cap) len = (socklen_t)cap;
    memcpy(out, &ss, len);
    return (int)len;
}

/* The host name the local/peer address of a socket fd reverse-resolves to,
   into hostbuf: 0, or -1 when it has none (the caller then reports the
   numeric address, as CRuby does). A lookup may take seconds, so it runs
   on an offload thread, as getaddrinfo does (sp_net_resolve). */
#ifdef NI_NAMEREQD
struct sp_net_rname_job {
    const struct sockaddr *sa;
    socklen_t len;
    char *host;
    socklen_t cap;
    int rc;
};
static void sp_net_rname_run(void *p) {
    struct sp_net_rname_job *j = p;
    j->rc = getnameinfo(j->sa, j->len, j->host, j->cap, NULL, 0, NI_NAMEREQD);
}
#endif
/* getnameinfo(3) of a sockaddr, host and service into their buffers, for
   Socket.getnameinfo: the gai code. A reverse lookup may take seconds, so
   it runs off the world, as sp_net_sock_host's does. */
struct sp_net_nameinfo_job {
    const struct sockaddr *sa;
    socklen_t len;
    char *host, *serv;
    socklen_t hcap, scap;
    int flags, rc;
};
static void sp_net_nameinfo_run(void *p) {
    struct sp_net_nameinfo_job *j = p;
    j->rc = getnameinfo(j->sa, j->len, j->host, j->hcap, j->serv, j->scap, j->flags);
}
int sp_net_nameinfo(const void *sa, int salen, char *host, int hcap, char *serv, int scap, int flags) {
    struct sp_net_nameinfo_job j = { (const struct sockaddr *)sa, (socklen_t)salen, host, serv,
                                     (socklen_t)hcap, (socklen_t)scap, flags, 0 };
#if defined(SP_THREADS) && !defined(_WIN32)
    sp_offload_call(sp_net_nameinfo_run, &j);
#else
    sp_native_enter();
    sp_net_nameinfo_run(&j);
    sp_native_leave();
#endif
    return j.rc;
}
/* The first sockaddr getaddrinfo(3) answers for host and service with the
   family and socket type given, through sp_net_resolve (off the world),
   into out: its length, or -1 with *gai set to the gai code (or 0 where it
   answered nothing that fits). */
int sp_net_first_sockaddr(const char *host, const char *serv, int family, int socktype,
                          void *out, int cap, int *gai) {
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = family;
    hints.ai_socktype = socktype;
    int rc = sp_net_resolve(host, serv, &hints, &res);
    *gai = rc;
    if (rc != 0) return -1;
    if (!res || (int)res->ai_addrlen > cap) { if (res) freeaddrinfo(res); return -1; }
    int n = (int)res->ai_addrlen;
    memcpy(out, res->ai_addr, (size_t)n);
    freeaddrinfo(res);
    return n;
}
int sp_net_sock_host(int fd, int peer, char *hostbuf, int cap) {
    struct sockaddr_storage ss;
    socklen_t len = sizeof(ss);
    int r = peer ? getpeername(fd, (struct sockaddr *)&ss, &len)
                 : getsockname(fd, (struct sockaddr *)&ss, &len);
    if (r != 0) return -1;
    if (ss.ss_family != AF_INET && ss.ss_family != AF_INET6) return -1;
#ifdef NI_NAMEREQD
    struct sp_net_rname_job j = { (struct sockaddr *)&ss, len, hostbuf, (socklen_t)cap, 0 };
#if defined(SP_THREADS) && !defined(_WIN32)
    sp_offload_call(sp_net_rname_run, &j);
#else
    sp_native_enter();
    sp_net_rname_run(&j);
    sp_native_leave();
#endif
    return j.rc == 0 ? 0 : -1;
#else
    /* no reverse lookup on this platform (wasm32-wasi): the numeric address */
    (void)len; (void)hostbuf; (void)cap;
    return -1;
#endif
}

int sp_net_listen(int port, int reuseport) {
    if (port < 0 || port > 65535) return -1;
    int fd = sp_net_socket_cloexec(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;

    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
#ifdef SO_REUSEPORT
    if (reuseport) {
        setsockopt(fd, SOL_SOCKET, SO_REUSEPORT, &one, sizeof(one));
    }
#endif
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family      = AF_INET;
    addr.sin_port        = htons((unsigned short)port);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) { close(fd); return -1; }
    if (listen(fd, SOMAXCONN) < 0) { close(fd); return -1; }
    return fd;
}

#ifdef SP_THREADS
int sp_sched_wait_io(int fd, short events);   /* lib/sp_sched.c: scheduler-aware I/O wait */
int sp_sched_wait_io_unless(int fd, short events, const unsigned char *cancel);
#endif
int sp_net_accept(int sfd) { return sp_net_accept_unless(sfd, NULL); }
/* `cancel` is the listening handle's closed flag (or NULL): a close from
   another thread ends the wait for a connection, where the retry after
   EAGAIN parked again on a descriptor the close was waiting to release. */
int sp_net_accept_unless(int sfd, const unsigned char *cancel) {
    struct sockaddr_in caddr;
    socklen_t clen = sizeof(caddr);
    int fd;
#ifdef SP_THREADS
    /* Scheduler-aware accept: the listen fd is non-blocking, so accept returns
       EAGAIN when no connection is pending and the green thread parks (freeing
       its worker) until the monitor's poll reports the fd readable. Idempotent. */
    sp_net_set_nonblock(sfd);
    for (;;) {
        if (sp_net_term_flag) return -1;
        if (cancel && SP_ATOMIC_LOAD(cancel, __ATOMIC_RELAXED)) return -1;
        fd = sp_net_accept_cloexec(sfd, (struct sockaddr *)&caddr, &clen);
        /* The connection fd is non-blocking too, so recv/send on it park the
           green thread (scheduler-aware) instead of blocking the OS worker. */
        if (fd >= 0) { sp_net_set_nodelay(fd); sp_net_set_nonblock(fd); return fd; }
        if (errno == EINTR) continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            if (!sp_sched_wait_io_unless(sfd, POLLIN, cancel)) return -1;
            continue;
        }
        return -1;
    }
#else
    for (;;) {
        if (sp_net_term_flag) return -1;
        /* Wait for an incoming connection OR a term signal (which wakes the
         * self-pipe). Polling first closes the check-then-block race: a
         * signal that set the flag/pipe before we block makes poll return
         * immediately, so we never enter a blocking accept with the flag
         * already set. */
        struct pollfd pfds[2];
        pfds[0].fd = sfd;               pfds[0].events = POLLIN; pfds[0].revents = 0;
        nfds_t npfd = 1;
        if (sp_net_sigpipe[0] >= 0) {
            pfds[1].fd = sp_net_sigpipe[0]; pfds[1].events = POLLIN; pfds[1].revents = 0;
            npfd = 2;
        }
        int pr = SP_SIG_BLOCKING(poll(pfds, npfd, -1));
        if (sp_net_term_flag) return -1;
        if (pr < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (!(pfds[0].revents & POLLIN)) continue;  /* woken by the self-pipe alone */
        fd = sp_net_accept_cloexec(sfd, (struct sockaddr *)&caddr, &clen);
        if (fd >= 0) { sp_net_set_nodelay(fd); return fd; }
        if (errno == EINTR) {
            if (sp_net_term_flag) return -1;
            continue;   /* unrelated signal (SIGCHLD, ...) -- retry */
        }
        /* the listen fd is non-blocking (sp_sock_accept): another acceptor
           took the connection, so wait for the next one */
        if (errno == EAGAIN || errno == EWOULDBLOCK) continue;
        return -1;
    }
#endif
}

int sp_net_accept_nb(int sfd) {
    struct sockaddr_in caddr;
    socklen_t clen = sizeof(caddr);
    int fd;
    do {
        fd = sp_net_accept_cloexec_now(sfd, (struct sockaddr *)&caddr, &clen);
    } while (fd < 0 && errno == EINTR);
    if (fd >= 0) sp_net_set_nodelay(fd);
    return fd;
}

/* ---- UDP and UNIX-domain sockets ---- */

/* An unbound UDP socket; #bind attaches it to a local address later. */
int sp_net_udp_open(int family) {
    return sp_net_socket_cloexec(family, SOCK_DGRAM, 0);
}
/* The family the fd was opened with. An address resolved for the other family
   cannot be bound or sent to, so every UDP call resolves within it. */
int sp_net_fd_family(int fd) {
    struct sockaddr_storage ss;
    socklen_t sl = sizeof ss;
    if (fd < 0 || getsockname(fd, (struct sockaddr *)&ss, &sl) != 0) return AF_UNSPEC;
    return (int)ss.ss_family;
}
/* Where a datagram socket's bind, connect or send(mesg, flags, host, port)
   goes: the first address `host` and `port` resolve to within `family`
   (any, when AF_UNSPEC), copied into `to` (of `cap` bytes), and its length;
   -1 when they do not resolve. No host is the loopback, for a bind too, as
   in CRuby. Apart from the call itself because the lookup
   parks: the caller takes its use of the handle for the call alone, as a
   use spans no park (sp_io.c). */
int sp_net_udp_addr(int family, const char *host, int port, void *to, int cap) {SP_GC_ROOT_STR(host);
    host = sp_net_host_name(host);
    int fast = sp_net_parse_numeric_sockaddr(family, host, port, to, cap);
    if (fast >= 0) return fast;
    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = family;
    hints.ai_socktype = SOCK_DGRAM;
    char portbuf[16];
    snprintf(portbuf, sizeof(portbuf), "%d", port);
    struct addrinfo *head = NULL;
    if (sp_net_resolve(host, portbuf, &hints, &head) != 0) return -1;
    if (!head || head->ai_addrlen > (socklen_t)cap) {
        if (head) freeaddrinfo(head);
        errno = EINVAL;
        return -1;
    }
    int len = (int)head->ai_addrlen;
    memcpy(to, head->ai_addr, (size_t)len);
    freeaddrinfo(head);
    return len;
}
/* Reads one datagram into `buf`; fills the sender's IP/port when asked.
   Returns the byte count, or -1. A cap of 0 still takes the datagram (and
   discards it), as recvfrom(2) does. */
int sp_net_udp_recv_from(int fd, char *buf, int cap, char *ipbuf, int ipcap, int *port_out) {
    return sp_net_udp_recv_from_flags(fd, buf, cap, 0, ipbuf, ipcap, port_out);
}
/* The same, with recvfrom(2)'s flags (MSG_PEEK and the rest) */
int sp_net_udp_recv_from_flags(int fd, char *buf, int cap, int flags, char *ipbuf, int ipcap, int *port_out) {
    if (fd < 0 || cap < 0) return -1;
    struct sockaddr_storage ss;
    socklen_t sl = sizeof ss;
    ssize_t n;
    do { n = SP_SIG_BLOCKING(recvfrom(fd, buf, (size_t)cap, flags, (struct sockaddr *)&ss, &sl)); }
    while (n < 0 && errno == EINTR);
    if (n < 0) return -1;
    if (ipbuf && ipcap > 0) {
        ipbuf[0] = '\0';
        if (sp_net_sa_ip((const struct sockaddr *)&ss, ipbuf, ipcap, port_out) < 0 && port_out)
            *port_out = 0;
    }
    return (int)n;
}
/* The sender the kernel wrote into ss, sl bytes of it: see
   sp_net_recv_from_addr. */
static void sp_net_sender_addr(const struct sockaddr_storage *ss, socklen_t sl, char *addrbuf, int addrcap,
                               int *port_out, int *fam_out) {
    if (sl == 0 || sl == sizeof *ss || addrcap <= 0) return;
    int fam = sp_net_sa_ip((const struct sockaddr *)ss, addrbuf, addrcap, port_out);
    if (fam >= 0) {
        *fam_out = fam;
    }
    else if (ss->ss_family == AF_UNIX) {
        int off = (int)offsetof(struct sockaddr_un, sun_path);
        int len = (int)sl > off ? (int)sl - off : 0;
        const char *p = ((const struct sockaddr_un *)ss)->sun_path;
        /* a pathname ends at its NUL; an abstract name runs the length */
        if (len > 0 && p[0] != '\0') len = (int)strnlen(p, (size_t)len);
        if (len >= addrcap) len = addrcap - 1;
        memcpy(addrbuf, p, (size_t)len);
        addrbuf[len] = '\0';
        *port_out = len;
        *fam_out = AF_UNIX;
    }
}
/* recvfrom(2) that tells the sender's family in *fam_out: AF_INET or
   AF_INET6 with the numeric address in addrbuf and the port in *port_out,
   AF_UNIX with the path in addrbuf and its length in *port_out (an
   abstract name keeps its leading NUL, an unbound sender's is empty), or
   AF_UNSPEC when the call reports no sender, as a connected stream does
   (Linux answers a zero length; macOS leaves the length as it was).
   Returns the byte count, or -1. */
int sp_net_recv_from_addr(int fd, char *buf, int cap, int flags, char *addrbuf, int addrcap,
                          int *port_out, int *fam_out) {
    *fam_out = AF_UNSPEC;
    *port_out = 0;
    if (addrcap > 0) addrbuf[0] = '\0';
    if (fd < 0 || cap < 0) return -1;
    struct sockaddr_storage ss;
    memset(&ss, 0, sizeof ss);
    socklen_t sl = sizeof ss;
    ssize_t n;
    do { n = SP_SIG_BLOCKING(recvfrom(fd, buf, (size_t)cap, flags, (struct sockaddr *)&ss, &sl)); }
    while (n < 0 && errno == EINTR);
    if (n < 0) return -1;
    sp_net_sender_addr(&ss, sl, addrbuf, addrcap, port_out, fam_out);
    return (int)n;
}
/* The same, for a call that does not wait (MSG_DONTWAIT in flags, or a
   non-blocking descriptor): no signal raises inside it, so the caller's use
   of the handle, or its lock (sp_io_nb_begin), is always given back */
int sp_net_recv_from_addr_now(int fd, char *buf, int cap, int flags, char *addrbuf, int addrcap,
                              int *port_out, int *fam_out) {
    *fam_out = AF_UNSPEC;
    *port_out = 0;
    if (addrcap > 0) addrbuf[0] = '\0';
    if (fd < 0 || cap < 0) return -1;
    struct sockaddr_storage ss;
    memset(&ss, 0, sizeof ss);
    socklen_t sl;
    ssize_t n;
    do { sl = sizeof ss; n = recvfrom(fd, buf, (size_t)cap, flags, (struct sockaddr *)&ss, &sl); }
    while (n < 0 && errno == EINTR);
    if (n < 0) return -1;
    sp_net_sender_addr(&ss, sl, addrbuf, addrcap, port_out, fam_out);
    return (int)n;
}

/* recvmsg(2) and sendmsg(2), one call that does not wait (flags hold
   MSG_DONTWAIT, or the descriptor is non-blocking; no signal raises inside
   it, as sp_net_recv_from_addr_now). Received descriptors are close-on-exec.
   ctl, of *ctllen bytes and aligned for a cmsghdr, takes the control
   messages, whose length is left in *ctllen; *rflags takes msg_flags.
   Windows and WASI have neither call. */
#if defined(_WIN32) || defined(__wasi__)
ssize_t sp_net_recvmsg_now(int fd, char *buf, size_t cap, int flags, void *ctl, size_t *ctllen, int *rflags,
                           char *addrbuf, int addrcap, int *port_out, int *fam_out) {
    errno = ENOSYS;
    return -1;
}
void sp_net_close_rights(void *ctl, size_t ctllen, int peek) {}
int sp_net_cmsg_next(void *ctl, size_t ctllen, void **at, int *level, int *type, const char **data, size_t *len) { return 0; }
size_t sp_net_cmsg_put(void *at, int level, int type, const char *data, size_t len) { return 0; }
ssize_t sp_net_sendmsg_now(int fd, const char *data, size_t len, int flags, const char *sa, size_t salen,
                           const void *ctl, size_t ctllen) {
    errno = ENOSYS;
    return -1;
}
#else
ssize_t sp_net_recvmsg_now(int fd, char *buf, size_t cap, int flags, void *ctl, size_t *ctllen, int *rflags,
                           char *addrbuf, int addrcap, int *port_out, int *fam_out) {
    *fam_out = AF_UNSPEC;
    *port_out = 0;
    *rflags = 0;
    if (addrcap > 0) addrbuf[0] = '\0';
    struct sockaddr_storage ss;
    memset(&ss, 0, sizeof ss);
    struct iovec iov = { .iov_base = buf, .iov_len = cap };
    struct msghdr mh;
    ssize_t n;
#ifdef MSG_CMSG_CLOEXEC
    flags |= MSG_CMSG_CLOEXEC;
#endif
    do {
        memset(&mh, 0, sizeof mh);
        mh.msg_name = &ss;
        mh.msg_namelen = sizeof ss;
        mh.msg_iov = &iov;
        mh.msg_iovlen = 1;
        if (*ctllen) {
            mh.msg_control = ctl;
            mh.msg_controllen = *ctllen;
        }
        n = recvmsg(fd, &mh, flags);
    } while (n < 0 && errno == EINTR);
    if (n < 0) return -1;
    *ctllen = mh.msg_controllen;
    *rflags = mh.msg_flags;
    sp_net_sender_addr(&ss, mh.msg_namelen, addrbuf, addrcap, port_out, fam_out);
    return n;
}
/* Close the descriptors the control messages of a received message passed
   (SCM_RIGHTS): they are this process's from the call on. A MSG_PEEK on
   Linux installs a set of its own, to be closed too; elsewhere a peeked
   message holds no descriptors of this process, only the sender's bytes. */
void sp_net_close_rights(void *ctl, size_t ctllen, int peek) {
#ifndef SCM_RIGHTS   /* lwIP passes no descriptors: there are none to close */
    (void)ctl; (void)ctllen; (void)peek;
#else
#ifndef __linux__
    if (peek) return;
#else
    (void)peek;
#endif
    if (!ctl || !ctllen) return;
    struct msghdr mh;
    memset(&mh, 0, sizeof mh);
    mh.msg_control = ctl;
    mh.msg_controllen = ctllen;
    const char *end = (const char *)ctl + ctllen;
    for (struct cmsghdr *c = CMSG_FIRSTHDR(&mh); c && c->cmsg_len; c = CMSG_NXTHDR(&mh, c)) {
        if (c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_RIGHTS) continue;
        const char *stop = (const char *)c + c->cmsg_len;
        if (stop > end) stop = end;
        for (const char *p = (const char *)CMSG_DATA(c); p + sizeof(int) <= stop; p += sizeof(int)) {
            int rfd;
            memcpy(&rfd, p, sizeof rfd);
            if (rfd >= 0) close(rfd);
        }
    }
#endif
}
/* The control message after *at (the first for NULL) of the ctllen bytes at
   ctl: 0 when there is none, or a malformed one of no length. Its data is
   what the buffer holds of it. */
int sp_net_cmsg_next(void *ctl, size_t ctllen, void **at, int *level, int *type, const char **data, size_t *len) {
    if (!ctl || !ctllen) return 0;
    struct msghdr mh;
    memset(&mh, 0, sizeof mh);
    mh.msg_control = ctl;
    mh.msg_controllen = ctllen;
    struct cmsghdr *c = *at ? CMSG_NXTHDR(&mh, (struct cmsghdr *)*at) : CMSG_FIRSTHDR(&mh);
    if (!c || !c->cmsg_len) return 0;
    const char *stop = (const char *)c + c->cmsg_len, *end = (const char *)ctl + ctllen;
    if (stop > end) stop = end;
    *at = c;
    *level = c->cmsg_level;
    *type = c->cmsg_type;
    *data = (const char *)CMSG_DATA(c);
    *len = stop > *data ? (size_t)(stop - *data) : 0;
    return 1;
}
/* Lay a control message out at `at`, aligned for a cmsghdr (NULL only asks):
   the bytes it takes, padding included */
size_t sp_net_cmsg_put(void *at, int level, int type, const char *data, size_t len) {
    size_t room = CMSG_SPACE(len);
    if (at) {
        struct cmsghdr *c = at;
        memset(c, 0, room);
        c->cmsg_level = level;
        c->cmsg_type = type;
        c->cmsg_len = CMSG_LEN(len);
        if (len) memcpy(CMSG_DATA(c), data, len);
    }
    return room;
}
/* sa of salen bytes is the destination, or none for salen 0; ctl of ctllen
   bytes the control messages, or none */
ssize_t sp_net_sendmsg_now(int fd, const char *data, size_t len, int flags, const char *sa, size_t salen,
                           const void *ctl, size_t ctllen) {
    struct iovec iov = { .iov_base = (void *)(uintptr_t)data, .iov_len = len };
    struct msghdr mh;
    memset(&mh, 0, sizeof mh);
    if (salen) {
        mh.msg_name = (void *)(uintptr_t)sa;
        mh.msg_namelen = (socklen_t)salen;
    }
    if (ctllen) {
        mh.msg_control = (void *)(uintptr_t)ctl;
        mh.msg_controllen = ctllen;
    }
    mh.msg_iov = &iov;
    mh.msg_iovlen = 1;
    ssize_t n;
    do { n = sendmsg(fd, &mh, flags); } while (n < 0 && errno == EINTR);
    return n;
}
#endif

/* UNIX-domain stream sockets. `path` is a filesystem path; a server unlinks a
   stale socket file first, as CRuby's UNIXServer does not (it raises) -- so we
   do not either, and bind fails on a leftover file. */
/* The longest path a sockaddr_un takes: one that fills sun_path, with no
   NUL after it, as CRuby's UNIXSocket passes the path's own length. */
int sp_net_unix_path_max(void) {
    struct sockaddr_un sa;
    return (int)sizeof sa.sun_path;
}
/* The address's length, or -1 for an empty path or one past the limit. */
static int sp_net_unix_addr(const char *path, struct sockaddr_un *sa) {
    if (!path || !*path) return -1;
    size_t n = strlen(path);
    if (n > sizeof sa->sun_path) return -1;
    memset(sa, 0, sizeof *sa);
    sa->sun_family = AF_UNIX;
    memcpy(sa->sun_path, path, n);
    return (int)(offsetof(struct sockaddr_un, sun_path) + n);
}
int sp_net_unix_listen(const char *path, int backlog) {SP_GC_ROOT_STR(path);
    struct sockaddr_un sa;
    int sl = sp_net_unix_addr(path, &sa);
    if (sl < 0) return -1;
    int fd = sp_net_socket_cloexec(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    if (bind(fd, (struct sockaddr *)&sa, (socklen_t)sl) != 0) { close(fd); return -1; }
    if (listen(fd, sp_net_backlog(backlog)) != 0) { close(fd); return -1; }
    return fd;
}
int sp_net_unix_connect(const char *path) {SP_GC_ROOT_STR(path);
    struct sockaddr_un sa;
    int sl = sp_net_unix_addr(path, &sa);
    if (sl < 0) return -1;
    int fd = sp_net_socket_cloexec(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    if (SP_SIG_BLOCKING(connect(fd, (struct sockaddr *)&sa, (socklen_t)sl)) != 0) { close(fd); return -1; }
#ifdef SP_THREADS
    sp_net_set_nonblock(fd);
#endif
    return fd;
}
/* The bound path of a UNIX socket (empty for an unnamed peer). */
int sp_net_unix_path(int fd, int peer, char *buf, int cap) {
    struct sockaddr_un sa;
    socklen_t sl = sizeof sa;
    memset(&sa, 0, sizeof sa);
    int rc = peer ? getpeername(fd, (struct sockaddr *)&sa, &sl)
                  : getsockname(fd, (struct sockaddr *)&sa, &sl);
    if (rc != 0 || cap <= 0) { if (cap > 0) buf[0] = '\0'; return -1; }
    /* sun_path need not end in a NUL when the path fills it */
    long n = (long)sl - (long)offsetof(struct sockaddr_un, sun_path);
    if (n < 0) n = 0;
    if (n > (long)sizeof sa.sun_path) n = (long)sizeof sa.sun_path;
    n = (long)strnlen(sa.sun_path, (size_t)n);
    if (n >= cap) n = cap - 1;
    memcpy(buf, sa.sun_path, (size_t)n);
    buf[n] = '\0';
    return 0;
}

/* ---- Socket class methods ---- */
int sp_net_gethostname(char *buf, int cap) {
    if (!buf || cap <= 0) return -1;
    buf[0] = '\0';
    return gethostname(buf, (size_t)cap);
}
/* A connected pair of the given domain/type; fds[0]/fds[1] on success. */
int sp_net_socketpair(int domain, int type, int protocol, int fds[2]) {
#ifdef SOCK_CLOEXEC
    return socketpair(domain > 0 ? domain : AF_UNIX,
                      (type > 0 ? type : SOCK_STREAM) | SOCK_CLOEXEC, protocol, fds);
#else
    if (socketpair(domain > 0 ? domain : AF_UNIX,
                   type > 0 ? type : SOCK_STREAM, protocol, fds) != 0) return -1;
    sp_net_set_cloexec(fds[0]);
    sp_net_set_cloexec(fds[1]);
    return 0;
#endif
}
int sp_net_socket(int domain, int type, int protocol) {
    return sp_net_socket_cloexec(domain, type, protocol);
}
/* getaddrinfo, one resolution at a time: `idx` selects the entry so the caller
   can walk them without owning the addrinfo list. Fills family/socktype/
   protocol/ip/port; returns 0 on success, -1 past the end or on failure. */
/* The first address +host+ resolves to, as text into ipbuf; getaddrinfo's
   error text into *err on failure (IPSocket.getaddress). */
int sp_net_getaddress(const char *host, char *ipbuf, int ipcap, const char **err) {
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    int rc = sp_net_resolve(sp_net_host_name(host), NULL, &hints, &res);
    if (rc != 0) { if (err) *err = gai_strerror(rc); return -1; }
    if (ipbuf && ipcap > 0) ipbuf[0] = '\0';
    int ok = (res && sp_net_sa_ip(res->ai_addr, ipbuf, ipcap, NULL) >= 0) ? 0 : -1;
    if (res) freeaddrinfo(res);
    if (ok != 0 && err) *err = "no address";
    return ok;
}

/* getaddrinfo, one lookup returning up to `cap` entries in `rows`.
   Returns the entry count (>= 0) on success, or -1 on failure (with
   sp_net_gai_error set by sp_net_resolve). */
int sp_net_getaddrinfo_all(const char *host, int port, int want_family, int socktype,
                           sp_net_addr_row *rows, int cap) {
    if (!rows || cap <= 0) { sp_net_gai_error = 0; return -1; }
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = want_family > 0 ? want_family : AF_UNSPEC;
    hints.ai_socktype = socktype > 0 ? socktype : 0;
    char portbuf[16];
    snprintf(portbuf, sizeof(portbuf), "%d", port);
    if (sp_net_resolve(sp_net_host_name(host), portbuf, &hints, &res) != 0) return -1;
    int n = 0;
    for (struct addrinfo *ai = res; ai && n < cap; ai = ai->ai_next) {
        rows[n].family   = ai->ai_family;
        rows[n].socktype = ai->ai_socktype;
        rows[n].protocol = ai->ai_protocol;
        rows[n].port     = 0;
        rows[n].ip[0]    = '\0';
        if (sp_net_sa_ip(ai->ai_addr, rows[n].ip, (int)sizeof rows[n].ip, &rows[n].port) < 0)
            rows[n].port = 0;
        n++;
    }
    freeaddrinfo(res);
    return n;
}

int sp_net_getaddrinfo_canon(const char *host, char *canon, int ccap, sp_net_addr_row *rows, int cap) {
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags    = AI_CANONNAME;
    if (sp_net_resolve(host, NULL, &hints, &res) != 0) return -1;
    snprintf(canon, (size_t)ccap, "%s", res && res->ai_canonname ? res->ai_canonname : "");
    int n = 0;
    for (struct addrinfo *ai = res; ai && n < cap; ai = ai->ai_next) {
        memset(&rows[n], 0, sizeof rows[n]);
        rows[n].family = ai->ai_family;
        if (sp_net_sa_ip(ai->ai_addr, rows[n].ip, (int)sizeof rows[n].ip, &rows[n].port) >= 0) n++;
    }
    freeaddrinfo(res);
    return n;
}

/* gethostbyname(3) (no addr) or gethostbyaddr(3), run off the world as
   getaddrinfo is (sp_net_resolve). Both answer in a buffer the process
   shares, so one lookup at a time makes the call and copies its answer. */
struct sp_net_hostent_job {
    const char *name;
    const void *addr;
    int len, family;
    sp_net_hostent *out;
    int rc;
};
#if !defined(__wasi__) && !defined(SP_NEWLIB_NETDB_H)
static int sp_net_hostent_copy(const struct hostent *h, sp_net_hostent *out) {
    const char *name = h->h_name ? h->h_name : "";
    size_t nb = strlen(name) + 2;
    int na = 0;
    for (char **p = h->h_aliases; p && *p; p++) nb += strlen(*p) + 1;
    while (h->h_addr_list && h->h_addr_list[na]) na++;
    char *names = malloc(nb);
    unsigned char *addrs = malloc((size_t)na * (size_t)h->h_length + 1);
    if (!names || !addrs) { free(names); free(addrs); return -1; }
    char *w = names;
    memcpy(w, name, strlen(name) + 1); w += strlen(name) + 1;
    for (char **p = h->h_aliases; p && *p; p++) { memcpy(w, *p, strlen(*p) + 1); w += strlen(*p) + 1; }
    *w = '\0';
    for (int i = 0; i < na; i++) memcpy(addrs + (size_t)i * (size_t)h->h_length, h->h_addr_list[i], (size_t)h->h_length);
    out->family = h->h_addrtype; out->addrlen = h->h_length; out->naddrs = na;
    out->names = names; out->addrs = addrs;
    return 0;
}
#endif
static void sp_net_hostent_run(void *p) {
    struct sp_net_hostent_job *j = p;
#if defined(__wasi__) || defined(SP_NEWLIB_NETDB_H)
    j->rc = -1;   /* (no resolver) */
#else
#if defined(SP_THREADS) && !defined(_WIN32)
    static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&mu);
#endif
    struct hostent *h = j->addr ? gethostbyaddr(j->addr, (socklen_t)j->len, j->family) : gethostbyname(j->name);
    j->rc = h ? sp_net_hostent_copy(h, j->out) : -1;
#if defined(SP_THREADS) && !defined(_WIN32)
    pthread_mutex_unlock(&mu);
#endif
#endif
}
/* A Thread#raise or #kill that comes during the lookup is held back until
   the answer it would leave behind is freed. */
static int sp_net_hostent_lookup(struct sp_net_hostent_job *j) {
#if defined(SP_THREADS) && !defined(_WIN32)
    sp_offload_ask();
    sp_fiber_defer_inject();
    sp_offload_call(sp_net_hostent_run, j);
    sp_fiber_undefer_inject();
    if (sp_fiber_current && sp_fiber_inject_pending(sp_fiber_current)) {
        if (j->rc == 0) { free(j->out->names); free(j->out->addrs); j->out->names = NULL; j->out->addrs = NULL; }
        j->rc = -1;
        sp_fiber_fire_inject_if_pending();
    }
#else
    sp_native_enter();
    sp_net_hostent_run(j);
    sp_native_leave();
#endif
    return j->rc;
}
/* (the caller's name and address are its own copies, off the GC heap) */
int sp_net_host_by_name(const char *name, sp_net_hostent *out) {
    struct sp_net_hostent_job j = { name, NULL, 0, 0, out, -1 };
    return sp_net_hostent_lookup(&j);
}
int sp_net_host_by_addr(const void *addr, int len, int family, sp_net_hostent *out) {
    struct sp_net_hostent_job j = { NULL, addr, len, family, out, -1 };
    return sp_net_hostent_lookup(&j);
}

/* getaddrinfo(3) with every hint CRuby passes: family, socket type,
   protocol and the AI_ flags (AI_PASSIVE for a wildcard, AI_NUMERICHOST
   for an address that must not be looked up). The rows as
   sp_net_getaddrinfo_all's; -1 with the error kept when it fails. */
int sp_net_getaddrinfo_hints(const char *host, int port, int family, int socktype, int protocol,
                             int flags, sp_net_addr_row *rows, int cap) {
    char portbuf[16];
    snprintf(portbuf, sizeof(portbuf), "%d", port);
    return sp_net_getaddrinfo_service(host, portbuf, family, socktype, protocol, flags, rows, cap);
}
/* The service as getaddrinfo(3) takes it, so that a name has the ports of
   the socket types it is listed for. Copied first, as sp_net_service_port
   copies it. */
int sp_net_getaddrinfo_service(const char *host, const char *service, int family, int socktype, int protocol,
                               int flags, sp_net_addr_row *rows, int cap) {
    if (!rows || cap <= 0) { sp_net_gai_error = 0; return -1; }
    char svc[256];
    size_t slen = service ? strlen(service) : 0;
    if (slen >= sizeof svc) { sp_net_gai_error = EAI_SERVICE; return -1; }
    if (service) memcpy(svc, service, slen + 1);
    else memcpy(svc, "0", 2);
    /* (a number, leading zeros and all, 65536 for any past a port, or -1 for a name) */
    int port = 0;
    for (const char *p = svc; *p && port >= 0; p++)
        port = *p < '0' || *p > '9' ? -1 : port > 65535 ? 65536 : port * 10 + (*p - '0');
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = family > 0 ? family : AF_UNSPEC;
    hints.ai_socktype = socktype > 0 ? socktype : 0;
    hints.ai_protocol = protocol > 0 ? protocol : 0;
    hints.ai_flags    = flags;
    const char *h = sp_net_host_name(host);
    /* a socket type with no ports (a protocol such as ICMP, which answers
       SOCK_RAW) refuses any service: looked up without one, the port is
       the one given, as CRuby answers it. No type has a port that is none. */
    int noserv = 0;
    if (sp_net_resolve(h, svc, &hints, &res) != 0) {
        if (sp_net_gai_error != EAI_SERVICE || port < 0 || port > 65535) return -1;
        if (sp_net_resolve(h, NULL, &hints, &res) != 0) return -1;
        noserv = 1;
    }
    int n = 0;
    for (struct addrinfo *ai = res; ai && n < cap; ai = ai->ai_next) {
        rows[n].family   = ai->ai_family;
        rows[n].socktype = ai->ai_socktype;
        rows[n].protocol = ai->ai_protocol;
        rows[n].port     = 0;
        rows[n].ip[0]    = '\0';
        if (sp_net_sa_ip(ai->ai_addr, rows[n].ip, (int)sizeof rows[n].ip, &rows[n].port) < 0)
            rows[n].port = 0;
        if (noserv) rows[n].port = port;
        snprintf(rows[n].canon, sizeof rows[n].canon, "%s", ai->ai_canonname ? ai->ai_canonname : "");
        n++;
    }
    freeaddrinfo(res);
    return n;
}

/* The port a service name ("http", "smtp") or a String of digits stands
   for, as getaddrinfo(3) reads a service for the socket type (0 for any):
   the port, or -1 with the error kept for sp_net_take_resolution_error.
   The name is copied first: the lookup may run on another thread while
   the caller waits, and the caller's String must not be read then. */
int sp_net_service_port(const char *service, int socktype) {
    char svc[256];
    size_t slen = service ? strlen(service) : 0;
    if (!service || slen >= sizeof svc) { sp_net_gai_error = EAI_SERVICE; return -1; }
    memcpy(svc, service, slen + 1);
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = socktype > 0 ? socktype : 0;
    hints.ai_flags = AI_PASSIVE;
    if (sp_net_resolve(NULL, svc, &hints, &res) != 0) return -1;
    int port = -1;
    char ip[INET6_ADDRSTRLEN + 64];
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next)
        if (sp_net_sa_ip(ai->ai_addr, ip, (int)sizeof ip, &port) >= 0) break;
    freeaddrinfo(res);
    return port;
}

/* ---- socket options ---- */
/* getsockopt/setsockopt over the integer-valued options, which is every option
   Ruby programs reach for in practice (SO_REUSEADDR, SO_KEEPALIVE,
   TCP_NODELAY, SO_RCVBUF, ...). Returns -1 on failure. */
int sp_net_setsockopt_int(int fd, int level, int optname, int value) {
    if (fd < 0) return -1;
    return setsockopt(fd, level, optname, &value, (socklen_t)sizeof value);
}
int sp_net_getsockopt_int(int fd, int level, int optname) {
    int value = 0;
    socklen_t len = (socklen_t)sizeof value;
    if (fd < 0 || getsockopt(fd, level, optname, &value, &len) != 0) return -1;
    return value;
}
int sp_net_shutdown(int fd, int how) {
    if (fd < 0) return -1;
    return shutdown(fd, how);
}

static double sp_net_now(void);
static int sp_net_wait_io_until(int fd, short events, double deadline);

/* A connect to a host that doesn't answer can take over a minute. With
   threads we park until it finishes instead of holding the worker. A
   signal doesn't cancel a connect, so on EINTR we wait for it too. */
static int sp_net_connect_wait(int fd, const struct sockaddr *sa, socklen_t len) {
#ifdef SP_THREADS
    sp_net_set_nonblock(fd);
#endif
    if (SP_SIG_BLOCKING(connect(fd, sa, len)) == 0) return 0;
    if (errno != EINPROGRESS && errno != EINTR) return -1;
#ifdef SP_THREADS
    if (!sp_sched_wait_io(fd, POLLOUT)) return -1;
#else
    struct pollfd pf = { fd, POLLOUT, 0 };
    /* (a trap proc runs on the EINTR, and the wait goes on) */
    { extern void sp_sig_after_wait(void);   /* lib/sp_cold.c */
    while (SP_SIG_BLOCKING(poll(&pf, 1, -1)) < 0) { if (errno != EINTR) return -1; sp_sig_after_wait(); } }
#endif
    int err = 0;
    socklen_t elen = sizeof err;
    if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &elen) != 0) return -1;
    if (err) { errno = err; return -1; }
    return 0;
}

/* The address of the last connect sp_net_connect tried and failed, which
   Socket.tcp's error message shows (sp_net_connect_failed_addr). */
static SP_TLS struct sockaddr_storage sp_net_connect_failed_sa;
static SP_TLS socklen_t sp_net_connect_failed_len;
/* Per-worker, like sp_net_recv_timed_out. */
static SP_TLS int sp_net_connect_timed_out;
/* The address the connect that gave up was for, which the caller's error
   names (sp_net_connect_timeout_ip). */
static SP_TLS struct sockaddr_storage sp_net_connect_timed_out_sa;

static void sp_net_connect_gave_up(const struct addrinfo *ai) {
    sp_net_connect_timed_out = 1;
    sp_net_connect_failed_len = 0;
    memset(&sp_net_connect_timed_out_sa, 0, sizeof sp_net_connect_timed_out_sa);
    if (ai->ai_addrlen <= sizeof sp_net_connect_timed_out_sa)
        memcpy(&sp_net_connect_timed_out_sa, ai->ai_addr, ai->ai_addrlen);
}

static int sp_net_connect_until(int fd, const struct sockaddr *sa, socklen_t len, double deadline);

/* Whether this worker's last connect failed at its local address, which the
   caller's error then names (sp_net_take_local_failed). */
static SP_TLS int sp_net_local_failed;
int sp_net_take_local_failed(void) {
    int f = sp_net_local_failed;
    sp_net_local_failed = 0;
    return f;
}

/* Bind a socket about to connect to `to` to the address of its family among
   `local`, as CRuby's TCPSocket.new does with a local host or port. With
   none, the first there is, so bind(2) tells what is wrong. */
static const struct addrinfo *sp_net_local_of(const struct addrinfo *local, int family) {
    while (local && local->ai_family != family) local = local->ai_next;
    return local;
}
static int sp_net_bind_local(int fd, const struct addrinfo *local, const struct addrinfo *to) {
    const struct addrinfo *l = sp_net_local_of(local, to->ai_family);
    if (!l) l = local;
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    return bind(fd, l->ai_addr, l->ai_addrlen);
}

/* `local_port` is the local address's port, or NULL for a connect
   from wherever the system picks, which has no `local_host` either. */
static int sp_net_connect_impl(const char *host, int port, const char *local_host, const int *local_port,
                               int has_timeout, double timeout_s) {
    SP_STACK_ASK(6144);
    sp_net_connect_failed_len = 0;
    if (has_timeout) sp_net_connect_timed_out = 0;

    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    char portbuf[16];
    snprintf(portbuf, sizeof(portbuf), "%d", port);
    sp_net_local_failed = 0;
    if (sp_net_resolve(sp_net_host_name(host), portbuf, &hints, &res) != 0) return -1;

    /* A Thread#raise or #kill wakes a parked connect, but is held back
       until the socket and the address lists are freed. */
    sp_fiber_defer_inject();
    struct addrinfo *local = NULL;
    int at_local = 0;
    if (local_port) {
        snprintf(portbuf, sizeof(portbuf), "%d", *local_port);
        at_local = sp_net_resolve(sp_net_host_name(local_host), portbuf, &hints, &local) != 0;
    }
    /* One deadline for every address the name resolves to, started after
       the lookup, so a host with several addresses still answers in time. */
    double deadline = has_timeout ? sp_net_now() + timeout_s : 0.0;
    int fd = -1, err = 0;
    for (struct addrinfo *ai = at_local ? NULL : res; ai != NULL; ai = ai->ai_next) {
        if (sp_fiber_current && sp_fiber_inject_pending(sp_fiber_current)) break;
        if (has_timeout && sp_net_now() >= deadline) { sp_net_connect_gave_up(ai); break; }
        /* (an address no local one can reach is tried only for want of another, as in CRuby) */
        if (local && !sp_net_local_of(local, ai->ai_family) && (ai->ai_next || err)) continue;
        fd = sp_net_socket_cloexec(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0) { err = errno; at_local = 0; sp_net_connect_failed_len = 0; continue; }
        at_local = local && sp_net_bind_local(fd, local, ai) != 0;
        int rc = at_local ? -1
               : has_timeout ? sp_net_connect_until(fd, ai->ai_addr, ai->ai_addrlen, deadline)
                             : sp_net_connect_wait(fd, ai->ai_addr, ai->ai_addrlen);
        if (rc == 0) break;
        err = errno;
        if (rc != -2 && ai->ai_addrlen <= sizeof sp_net_connect_failed_sa) {
            memcpy(&sp_net_connect_failed_sa, ai->ai_addr, ai->ai_addrlen);
            sp_net_connect_failed_len = ai->ai_addrlen;
        }
        close(fd);
        fd = -1;
        if (rc == -2) { sp_net_connect_gave_up(ai); break; }
    }
    freeaddrinfo(res);
    if (local) freeaddrinfo(local);
    sp_net_local_failed = at_local;
    sp_fiber_undefer_inject();
    if (sp_fiber_current && sp_fiber_inject_pending(sp_fiber_current)) {
        if (fd >= 0) { close(fd); fd = -1; }   /* even if it connected */
        sp_fiber_fire_inject_if_pending();
    }
    /* errno is what the last socket or connect failed with, which the
       caller raises */
    if (fd < 0) { if (err) errno = err; return -1; }
    if (has_timeout) sp_net_connect_timed_out = 0;

    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    return fd;
}

int sp_net_connect(const char *host, int port) {
    return sp_net_connect_impl(host, port, NULL, NULL, 0, 0.0);
}

/* The address of sp_net_connect's last failed connect, packed into out;
   returns its length, 0 when there is none. */
int sp_net_connect_failed_addr(void *out, int cap) {
    if ((int)sp_net_connect_failed_len > cap) return 0;
    memcpy(out, &sp_net_connect_failed_sa, sp_net_connect_failed_len);
    return (int)sp_net_connect_failed_len;
}

/* Socket#connect(sockaddr): an address already packed, connected as
   sp_net_connect connects each one it resolves (parked with threads). */
int sp_net_connect_sa(int fd, const void *sa, int len) {
    return sp_net_connect_wait(fd, (const struct sockaddr *)sa, (socklen_t)len);
}

/* sp_net_connect_wait with a deadline (an sp_net_now() value). Returns 0 when
   connected, -1 on failure, and -2 when the deadline passed first. The fd is
   non-blocking for the connect in every build, since a blocking connect
   would wait in the kernel past the deadline; the unthreaded build puts
   blocking back afterwards, so the fd it returns is the kind sp_net_connect
   returns there. */
static int sp_net_connect_until(int fd, const struct sockaddr *sa, socklen_t len, double deadline) {
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) != 0) return -1;
    int rc = -1;
    if (SP_SIG_BLOCKING(connect(fd, sa, len)) == 0) {
        rc = 0;
    } else if (errno == EINPROGRESS || errno == EINTR) {
        int w = sp_net_wait_io_until(fd, POLLOUT, deadline);
        if (w == 0) {
            rc = -2;
        } else if (w > 0) {
            int err = 0;
            socklen_t elen = sizeof err;
            if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &elen) == 0 && err == 0) rc = 0;
            else if (err) errno = err;
        }
    }
#ifndef SP_THREADS
    if (rc == 0) fcntl(fd, F_SETFL, flags);
#endif
    return rc;
}
int sp_net_connect_sa_timeout(int fd, const void *sa, int len, double timeout_s) {
    return sp_net_connect_until(fd, (const struct sockaddr *)sa, (socklen_t)len, sp_net_now() + timeout_s);
}

/* sp_net_connect with a deadline of timeout_s seconds, from a local address
   (see sp_net.h). */
int sp_net_connect_from(const char *host, int port, const char *local_host, const int *local_port, double timeout_s) {
    sp_net_connect_timed_out = 0;
    return sp_net_connect_impl(host, port, local_host, local_port, timeout_s >= 0, timeout_s);
}
int sp_net_connect_timeout(const char *host, int port, double timeout_s) {
    return sp_net_connect_from(host, port, NULL, NULL, timeout_s);
}

/* Whether this worker's last timed connect gave up on its deadline; clears it. */
int sp_net_take_connect_timeout(void) {
    int t = sp_net_connect_timed_out;
    sp_net_connect_timed_out = 0;
    return t;
}

/* The address that connect gave up on, as sp_net_sock_ip answers a socket's:
   its IP as text into ipbuf; returns the port, or -1. */
int sp_net_connect_timeout_ip(char *ipbuf, int cap) {
    int port = -1;
    if (sp_net_sa_ip((const struct sockaddr *)&sp_net_connect_timed_out_sa, ipbuf, cap, &port) < 0)
        return -1;
    return port;
}

int sp_net_close(int fd) {
    return close(fd);
}

int sp_net_set_nonblock(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) return -1;
    if (flags & O_NONBLOCK) return 0;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

/* ---------- TCP I/O ---------- */

/* Wait until `fd` is ready for `events` (POLLIN for a read, POLLOUT for a
   write) before retrying a syscall that returned EAGAIN/EWOULDBLOCK. The
   accepted client fds are non-blocking, so a recv/send can would-block even
   after the scheduler's poll reported the fd ready (a transient kernel state,
   a partial drain, etc.); treating that as EOF/error wrongly tears down a live
   connection (#1500). Block on the single fd rather than busy-spinning, and
   recheck the term flag on the 1s timeout so a shutdown still breaks the wait.
   Returns 1 to retry the syscall, 0 to give up (term requested or poll error). */
static int sp_net_wait_io(int fd, short events) {
    if (sp_net_term_flag) return 0;
#ifdef SP_THREADS
    /* Scheduler-aware: park this green thread and hand its OS worker to another
       thread until the fd is ready, rather than blocking the worker in poll. */
    return sp_sched_wait_io(fd, events);
#else
    for (;;) {
        if (sp_net_term_flag) return 0;
        struct pollfd pf;
        pf.fd = fd; pf.events = events; pf.revents = 0;
        int pr = SP_SIG_BLOCKING(poll(&pf, 1, 1000));
        if (pr > 0) return 1;
        if (pr == 0) continue;            /* timeout: recheck term, keep waiting */
        if (errno == EINTR) continue;
        return 0;
    }
#endif
}

static int sp_net_send_all(int fd, const char *data, size_t total) {
    size_t off = 0;
    while (off < total) {
        ssize_t w = send(fd, data + off, total - off, 0);
        if (w <= 0) {
            if (w < 0 && errno == EINTR) continue;
            if (w < 0 && (errno == EAGAIN || errno == EWOULDBLOCK) && sp_net_wait_io(fd, POLLOUT)) continue;
            return -1;
        }
        off += (size_t)w;
    }
    return 0;
}

int sp_net_write_str(int fd, const char *s) {
    return sp_net_send_all(fd, s, strlen(s));
}

int sp_net_write_bytes(int fd, const char *data, int n) {
    return sp_net_send_all(fd, data, (n < 0) ? 0 : (size_t)n);
}

/* Write what the socket will take right now and answer how much that was,
 * leaving the rest to the caller. sp_net_write_str / _bytes above keep
 * writing until everything is gone, parking the green thread whenever the
 * peer's buffer is full -- correct for a request/response server, and the
 * wrong shape for fan-out: one slow subscriber holds up delivery to all the
 * others, and nothing at the Ruby level can see that it is happening.
 *
 * Only the caller knows what to do about a peer that cannot keep up -- buffer
 * the frame, drop it, or disconnect -- so this hands the decision back rather
 * than making it. Register the fd for WRITE readiness and call again with the
 * remainder.
 *
 *   >0  bytes accepted (may be fewer than n)
 *    0  nothing could be written now; the peer is alive, its buffer is full
 *   -1  the connection is gone (or shutdown was requested)
 */
int sp_net_write_partial(int fd, const char *data, int n) {
    if (n <= 0) return 0;
    for (;;) {
        ssize_t w = send(fd, data, (size_t)n, 0);
        if (w >= 0) return (int)w;
        /* A signal landing mid-call is not a peer event, so retry -- except
           when it was the shutdown signal, which the caller asked to see.
           Checking the flag before the send instead would fail writes that
           would have succeeded, and a draining server still wants those. */
        if (errno == EINTR) {
            if (sp_net_term_flag) return -1;
            continue;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) return 0;
        return -1;
    }
}

/* Per-worker in the threaded build: Thread runs with real parallelism and no
 * GVL, so two green threads on two OS workers calling this concurrently would
 * otherwise hand back the same buffer and race on its contents. Allocated on
 * first use rather than reserved in every thread's TLS block, so a worker that
 * never touches a socket pays nothing (SP_MAX_WORKERS is 256, and three 64 KB
 * buffers reserved unconditionally would be 48 MB of TLS). */
static char *sp_net_tls_buf(char **slot) {
    if (!*slot && !(*slot = (char *)malloc(SP_NET_BUFSIZE))) {
        sp_ffi_bin_len = 0;
        return NULL;
    }
    return *slot;
}
static SP_TLS char *sp_net_recv_buf;
const char *sp_net_recv_some(int fd, int maxlen) {
    if (!sp_net_tls_buf(&sp_net_recv_buf)) return "";
    if (maxlen <= 0 || maxlen >= SP_NET_BUFSIZE) maxlen = SP_NET_BUFSIZE - 1;
    ssize_t n;
    for (;;) {
        /* Cooperative shutdown: bail rather than retry into the signal. */
        if (sp_net_term_flag) {
            sp_ffi_bin_len = 0;
            sp_net_recv_buf[0] = '\0';
            return sp_net_recv_buf;
        }
        n = SP_SIG_BLOCKING(recv(fd, sp_net_recv_buf, (size_t)maxlen, 0));
        if (n >= 0) break;
        if (errno == EINTR) continue;   /* e.g. SIGCHLD in a prefork server */
        /* Non-blocking fd would-block: wait for readability and retry rather
           than reporting an empty result the caller can't tell from EOF. */
        if ((errno == EAGAIN || errno == EWOULDBLOCK) && sp_net_wait_io(fd, POLLIN)) continue;
        sp_ffi_bin_len = 0;
        sp_net_recv_buf[0] = '\0';
        return sp_net_recv_buf;
    }
    sp_ffi_bin_len = (int)n;            /* exact byte count for the :binstr path */
    sp_net_recv_buf[n] = '\0';
    return sp_net_recv_buf;
}

/* A deadline for sp_net_recv_some_timeout, on a clock that does not jump. */
static double sp_net_now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

#ifdef SP_THREADS
int sp_sched_wait_io_timeout(int fd, short events, double timeout_s);
#endif

/* sp_net_wait_io until `deadline` (an sp_net_now() value). Returns 1 to retry
   the syscall, 0 when the deadline passed first, -1 to give up (term
   requested, poll error, or a deferred Thread#raise/#kill pending). Rechecks
   the clock after every wake, so an early return from the wait only waits
   again for what is left. */
static int sp_net_wait_io_until(int fd, short events, double deadline) {
    for (;;) {
        if (sp_net_term_flag) return -1;
        /* A deferred inject wakes the park without readiness, and the park
           returns at once while one is pending: give up so the caller can
           clean up and let it fire, rather than spin until the deadline. */
        if (sp_fiber_current && sp_fiber_inject_pending(sp_fiber_current)) return -1;
        double left = deadline - sp_net_now();
        if (left <= 0) return 0;
#ifdef SP_THREADS
        /* Park with the deadline, as sp_net_wait_io parks without one. */
        if (sp_sched_wait_io_timeout(fd, events, left)) return 1;
#else
        /* 1s slices, so a shutdown still breaks the wait as in sp_net_wait_io. */
        int ms = left >= 1.0 ? 1000 : (int)(left * 1000.0) + 1;
        struct pollfd pf;
        pf.fd = fd; pf.events = events; pf.revents = 0;
        int pr = SP_SIG_BLOCKING(poll(&pf, 1, ms));
        if (pr > 0) return 1;
        if (pr < 0 && errno != EINTR) return -1;
#endif
    }
}

/* Per-call "do not block" for recv(2); 0 where the flag is missing (WASI has
 * none), and the deadline then holds only through the wait below. */
#ifdef MSG_DONTWAIT
#define SP_NET_MSG_DONTWAIT MSG_DONTWAIT
#else
#define SP_NET_MSG_DONTWAIT 0
#endif
/* Per-worker, like the buffer it describes: a green thread is pinned to its
 * worker, so it reads the flag its own call set. */
static SP_TLS int sp_net_recv_timed_out;
/* sp_net_recv_some with a deadline of timeout_s seconds (see sp_net.h). */
const char *sp_net_recv_some_timeout(int fd, int maxlen, double timeout_s) {
    sp_net_recv_timed_out = 0;
    if (timeout_s < 0) return sp_net_recv_some(fd, maxlen);
    if (!sp_net_tls_buf(&sp_net_recv_buf)) return "";
    if (maxlen <= 0 || maxlen >= SP_NET_BUFSIZE) maxlen = SP_NET_BUFSIZE - 1;
    double deadline = sp_net_now() + timeout_s;
    ssize_t n;
    for (;;) {
        if (sp_net_term_flag) { n = 0; break; }
        /* MSG_DONTWAIT: the deadline holds on a blocking fd too, where a
           plain recv would wait in the kernel with no way out. */
        n = SP_SIG_BLOCKING(recv(fd, sp_net_recv_buf, (size_t)maxlen, SP_NET_MSG_DONTWAIT));
        if (n >= 0) break;
        n = 0;
        /* A signal storm must not outlast the deadline. */
        if (errno == EINTR) {
            if (sp_net_now() < deadline) continue;
            sp_net_recv_timed_out = 1;
            break;
        }
        /* A wait that answers ready (1) retries the recv even if the deadline
           has since passed: the bytes arrived in time, so they are returned. */
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            int w = sp_net_wait_io_until(fd, POLLIN, deadline);
            if (w > 0) continue;
            if (w == 0) sp_net_recv_timed_out = 1;
        }
        break;
    }
    sp_ffi_bin_len = (int)n;
    sp_net_recv_buf[n] = '\0';
    return sp_net_recv_buf;
}

/* Whether this worker's last timed recv gave up on its deadline; clears it. */
int sp_net_take_recv_timeout(void) {
    int t = sp_net_recv_timed_out;
    sp_net_recv_timed_out = 0;
    return t;
}

static SP_TLS char *sp_net_recv_all_buf;   /* per-worker, see sp_net_recv_buf */
const char *sp_net_recv_all(int fd, int max_bytes) {
    if (!sp_net_tls_buf(&sp_net_recv_all_buf)) return "";
    if (max_bytes <= 0 || max_bytes >= SP_NET_BUFSIZE) max_bytes = SP_NET_BUFSIZE - 1;
    int total = 0;
    while (total < max_bytes) {
        if (sp_net_term_flag) break;
        ssize_t n = SP_SIG_BLOCKING(recv(fd, sp_net_recv_all_buf + total, (size_t)(max_bytes - total), 0));
        if (n < 0) {
            if (errno == EINTR) continue;   /* retry rather than truncate */
            if ((errno == EAGAIN || errno == EWOULDBLOCK) && sp_net_wait_io(fd, POLLIN)) continue;
            break;
        }
        if (n == 0) break;                   /* clean EOF */
        total += (int)n;
    }
    sp_ffi_bin_len = total;              /* exact byte count for the :binstr path */
    sp_net_recv_all_buf[total] = '\0';
    return sp_net_recv_all_buf;
}

/* ---------- poll(2) ---------- */

/* The set grows with the caller's connection count rather than sitting at a
 * fixed size. It used to be a 256-entry array whose overflow answered -1, and
 * -1 is also what a caller reads as "this fd is not in the set this round":
 * from the 257th fd on, a connection went deaf with nothing said about it.
 * A server holding one socket per user reaches 256 on its first busy minute.
 *
 * Growth doubles from 64. The only remaining failure is the allocator saying
 * no, which is not something a caller can route around, so it is reported
 * rather than returned quietly. */
#define SP_NET_POLL_INIT 64
/* Per-worker, like the recv buffers: a green thread is pinned to its worker
 * (home_wid, see sp_alloc.h), so a thread that registers fds and then polls
 * them always finds its own set, while two threads running their own accept
 * loops on two workers no longer poll each other's fds. Only the pointers and
 * counts live in TLS -- the sets themselves are malloc'd on first use, so a
 * worker that never polls costs nothing. */
static SP_TLS struct pollfd *sp_net_poll_set;
static SP_TLS int            sp_net_poll_n;
static SP_TLS int            sp_net_poll_cap;

int sp_net_poll_reset(void) {
    sp_net_poll_n = 0;
    return 0;
}

int sp_net_poll_add(int fd, int mode_bits) {
    if (sp_net_poll_n >= sp_net_poll_cap) {
        int cap = sp_net_poll_cap ? (sp_net_poll_cap <= INT_MAX / 2 ? sp_net_poll_cap * 2 : 0)
                                  : SP_NET_POLL_INIT;
        struct pollfd *grown =
            (cap > 0 && (size_t)cap <= SIZE_MAX / sizeof *grown)
                ? (struct pollfd *)realloc(sp_net_poll_set, (size_t)cap * sizeof *grown)
                : NULL;
        if (!grown) {
            fprintf(stderr, "sp_net_poll_add: out of memory growing the poll set "
                            "to %d entries; fd %d is not being watched\n", cap, fd);
            return -1;
        }
        sp_net_poll_set = grown;
        sp_net_poll_cap = cap;
    }
    short ev = 0;
    if (mode_bits & 1) ev |= POLLIN;
    if (mode_bits & 2) ev |= POLLOUT;
    sp_net_poll_set[sp_net_poll_n].fd      = fd;
    sp_net_poll_set[sp_net_poll_n].events  = ev;
    sp_net_poll_set[sp_net_poll_n].revents = 0;
    return sp_net_poll_n++;
}

int sp_net_poll_run(int timeout_ms) {
    int r;
    for (;;) {
        /* Don't retry into a pending shutdown -- surface it as -1 so a
         * blocked scheduler tick can break and run shutdown hooks. */
        if (sp_net_term_flag) return -1;
        r = SP_SIG_BLOCKING(poll(sp_net_poll_set, sp_net_poll_n, timeout_ms));
        if (r >= 0) return r;
        if (errno == EINTR) {
            if (sp_net_term_flag) return -1;
            continue;
        }
        return -1;
    }
}

int sp_net_poll_ready(int slot) {
    if (slot < 0 || slot >= sp_net_poll_n) return 0;
    short rev = sp_net_poll_set[slot].revents;
    int out = 0;
    if (rev & (POLLIN | POLLHUP | POLLERR)) out |= 1;
    if (rev & POLLOUT)                      out |= 2;
    return out;
}

/* ---------- poll(2), persistent registration ---------- */

/* The set above is rebuilt every tick: a caller with N parked fds walks all N,
 * re-registers what has not changed, polls, then walks N again to read the
 * results -- O(connections) per tick, whatever syscall is underneath. Hiding
 * epoll behind that contract would keep the rebuild and only improve the
 * syscall, so the shape is what changes here.
 *
 * Registration is paid once per connection. wait() answers how many fds are
 * ready and event_fd/event_mode read only those, so the caller's work is
 * proportional to EVENTS rather than to connections. poll(2) stays the
 * backend; a caller written to this contract does not have to change again if
 * epoll/kqueue is ever put underneath. (#4103)
 *
 * `slot_of` maps fd -> index into `reg`, direct-indexed because fds are small
 * dense integers the kernel hands out from the bottom; -1 means unregistered.
 * Removal swaps the last entry into the hole and repairs its map entry, so
 * every operation is O(1). Because the ready set is a compacted copy rather
 * than a view, that swap cannot disturb a walk in progress -- which is what
 * a server does on every EOF: unregister the fd while iterating the events.
 *
 * Per-worker for the same reason as the set above. */
static SP_TLS struct pollfd *sp_net_reg;      /* the registered set */
static SP_TLS int            sp_net_reg_n;
static SP_TLS int            sp_net_reg_cap;
static SP_TLS int           *sp_net_slot_of;  /* fd -> index into sp_net_reg */
static SP_TLS int            sp_net_slot_cap;
static SP_TLS struct pollfd *sp_net_ev;       /* the ready ones, compacted */
static SP_TLS int            sp_net_ev_n;

static short sp_net_mode_to_events(int mode_bits) {
    short ev = 0;
    if (mode_bits & 1) ev |= POLLIN;
    if (mode_bits & 2) ev |= POLLOUT;
    return ev;
}

/* Grow the fd map so `fd` can be indexed. Unused entries read -1. */
static int sp_net_slot_reserve(int fd) {
    size_t max_cap = SIZE_MAX / sizeof *sp_net_slot_of;
    if (max_cap > (size_t)INT_MAX) max_cap = (size_t)INT_MAX;
    if (fd < 0 || (size_t)fd >= max_cap) return 0;
    if (fd < sp_net_slot_cap) return 1;
    int cap = sp_net_slot_cap ? sp_net_slot_cap : 64;
    while (cap <= fd) {
        if ((size_t)cap > max_cap / 2) { cap = fd + 1; break; }
        cap *= 2;
    }
    int *grown = (int *)realloc(sp_net_slot_of, (size_t)cap * sizeof *grown);
    if (!grown) return 0;
    for (int i = sp_net_slot_cap; i < cap; i++) grown[i] = -1;
    sp_net_slot_of  = grown;
    sp_net_slot_cap = cap;
    return 1;
}

int sp_net_poll_register(int fd, int mode_bits) {
    if (fd < 0) return -1;
    if (!sp_net_slot_reserve(fd)) {
        fprintf(stderr, "sp_net_poll_register: out of memory indexing fd %d\n", fd);
        return -1;
    }
    if (sp_net_slot_of[fd] >= 0) return sp_net_poll_modify(fd, mode_bits);
    if (sp_net_reg_n >= sp_net_reg_cap) {
        int cap = sp_net_reg_cap ? (sp_net_reg_cap <= INT_MAX / 2 ? sp_net_reg_cap * 2 : 0) : 64;
        int ok_cap = cap > 0 && (size_t)cap <= SIZE_MAX / sizeof *sp_net_reg;
        struct pollfd *grown =
            ok_cap ? (struct pollfd *)realloc(sp_net_reg, (size_t)cap * sizeof *grown) : NULL;
        struct pollfd *evg =
            (ok_cap && grown) ? (struct pollfd *)realloc(sp_net_ev, (size_t)cap * sizeof *evg) : NULL;
        if (grown) sp_net_reg = grown;
        if (evg)   sp_net_ev  = evg;
        if (!grown || !evg) {
            fprintf(stderr, "sp_net_poll_register: out of memory growing the set "
                            "to %d entries; fd %d is not being watched\n", cap, fd);
            return -1;
        }
        sp_net_reg_cap = cap;
    }
    sp_net_reg[sp_net_reg_n].fd      = fd;
    sp_net_reg[sp_net_reg_n].events  = sp_net_mode_to_events(mode_bits);
    sp_net_reg[sp_net_reg_n].revents = 0;
    sp_net_slot_of[fd] = sp_net_reg_n++;
    return 0;
}

int sp_net_poll_modify(int fd, int mode_bits) {
    if (fd < 0 || fd >= sp_net_slot_cap) return -1;
    int i = sp_net_slot_of[fd];
    if (i < 0) return -1;
    sp_net_reg[i].events  = sp_net_mode_to_events(mode_bits);
    sp_net_reg[i].revents = 0;
    return 0;
}

int sp_net_poll_unregister(int fd) {
    if (fd < 0 || fd >= sp_net_slot_cap) return -1;
    int i = sp_net_slot_of[fd];
    if (i < 0) return -1;
    int last = --sp_net_reg_n;
    if (i != last) {
        sp_net_reg[i] = sp_net_reg[last];
        sp_net_slot_of[sp_net_reg[i].fd] = i;
    }
    sp_net_slot_of[fd] = -1;
    return 0;
}

int sp_net_poll_registered(void) { return sp_net_reg_n; }

int sp_net_poll_wait(int timeout_ms) {
    sp_net_ev_n = 0;
    int r;
    for (;;) {
        /* Don't retry into a pending shutdown -- surface it as -1 so a blocked
         * tick can break and run shutdown hooks, as sp_net_poll_run does. */
        if (sp_net_term_flag) return -1;
        r = SP_SIG_BLOCKING(poll(sp_net_reg, (nfds_t)sp_net_reg_n, timeout_ms));
        if (r >= 0) break;
        if (errno == EINTR) {
            if (sp_net_term_flag) return -1;
            continue;
        }
        return -1;
    }
    /* Compact the ready ones so event_fd/event_mode are O(1) and the caller
     * walks events rather than registrations. */
    for (int i = 0; i < sp_net_reg_n && sp_net_ev_n < r; i++) {
        if (sp_net_reg[i].revents) sp_net_ev[sp_net_ev_n++] = sp_net_reg[i];
    }
    return sp_net_ev_n;
}

int sp_net_poll_event_fd(int i) {
    if (i < 0 || i >= sp_net_ev_n) return -1;
    return sp_net_ev[i].fd;
}

int sp_net_poll_event_mode(int i) {
    if (i < 0 || i >= sp_net_ev_n) return 0;
    short rev = sp_net_ev[i].revents;
    int out = 0;
    if (rev & (POLLIN | POLLHUP | POLLERR)) out |= 1;
    if (rev & POLLOUT)                      out |= 2;
    return out;
}

/* ---------- process (prefork) ---------- */

int sp_sched_fork(void);   /* lib/sp_sched.c */

int sp_net_fork(void) {
    return sp_sched_fork();   /* the child's scheduler without the parent's threads */
}

int sp_net_exit(int status) {
    _exit(status);
    return 0;   /* unreachable */
}

int sp_net_getpid(void) {
    return (int)getpid();
}

int sp_net_wait_any(void) {
    int status = 0;
    pid_t p = wait(&status);
    return (int)p;
}

/* ---------- shell ---------- */

static SP_TLS char *sp_net_shell_buf;      /* per-worker, see sp_net_recv_buf */
const char *sp_net_shell_capture(const char *cmd, int max_bytes) {
    if (!sp_net_tls_buf(&sp_net_shell_buf)) return "";
    if (max_bytes <= 0 || max_bytes >= SP_NET_BUFSIZE) max_bytes = SP_NET_BUFSIZE - 1;
    sp_net_shell_buf[0] = '\0';
    FILE *fp = popen(cmd, "r");
    if (!fp) { sp_ffi_bin_len = 0; return sp_net_shell_buf; }
    size_t total = 0;
    while (total < (size_t)max_bytes) {
        size_t n = SP_SIG_BLOCKING(fread(sp_net_shell_buf + total, 1, (size_t)max_bytes - total, fp));
        if (n == 0) break;
        total += n;
    }
    sp_ffi_bin_len = (int)total;        /* exact byte count for the :binstr path */
    sp_net_shell_buf[total] = '\0';
    pclose(fp);
    return sp_net_shell_buf;
}

/* ---- packed sockaddr ----
 * The byte form `connect_nonblock(sockaddr)` and `bind`/`sendto` take: what
 * CRuby's Socket.sockaddr_in and Addrinfo#to_sockaddr return. Built here
 * rather than in emitted C because the layouts and the AF_* values are
 * platform-dependent, and because the resolution is a getaddrinfo call.
 *
 * `out` receives the packed bytes and the return is their length, or -1 if the
 * host does not resolve. The caller supplies the buffer; a sockaddr_un is the
 * largest of the three and fits well inside sizeof(struct sockaddr_storage)
 * plus the AF_UNIX path.
 */
int sp_net_pack_sockaddr_in(const char *host, int port, void *out, int cap) {
    struct addrinfo hints, *res = NULL;
    char portbuf[16];
    if (!out || cap <= 0) return -1;
    host = sp_net_host_name(host);
    int fast = sp_net_parse_numeric_sockaddr(AF_UNSPEC, host, port, out, cap);
    if (fast >= 0) return fast;
    snprintf(portbuf, sizeof portbuf, "%d", port);
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (sp_net_resolve(host, portbuf, &hints, &res) != 0 || !res)
        return -1;
    int len = (int)res->ai_addrlen;
    if (len > cap) { freeaddrinfo(res); return -1; }
    memcpy(out, res->ai_addr, (size_t)len);
    freeaddrinfo(res);
    return len;
}

/* The AF_UNIX form: a path of n bytes rather than a host and port.
 * Separate because getaddrinfo does not resolve one. The length is the
 * one CRuby packs: the whole struct, and on Linux only the family for an
 * empty path (autobind) and the family and the bytes for an abstract name
 * (a leading NUL). -1 for a path longer than sun_path. */
int sp_net_pack_sockaddr_un(const char *path, int n, void *out, int cap) {
    struct sockaddr_un su;
    if (!out || cap <= 0 || n < 0) return -1;
    if ((size_t)n > sizeof su.sun_path) return -1;
    memset(&su, 0, sizeof su);
    su.sun_family = AF_UNIX;
    if (n > 0) memcpy(su.sun_path, path, (size_t)n);
    int len = (int)sizeof su;
#ifdef __linux__
    if (n == 0) len = (int)offsetof(struct sockaddr_un, sun_path);
    else if (path[0] == '\0') len = (int)offsetof(struct sockaddr_un, sun_path) + n;
#endif
    if (len > cap) return -1;
    memcpy(out, &su, (size_t)len);
    return len;
}

/* Read a packed sockaddr back: the port is the return, the numeric address
 * goes into `ipbuf`. -1 when the buffer is not a sockaddr this understands. */
/* The path a packed AF_UNIX sockaddr names, into pathbuf: its length, -1
   when the bytes are not an AF_UNIX sockaddr, -2 when they are longer than a
   struct sockaddr_un. Only trailing NULs are dropped, so an abstract name
   ("\0name") keeps its leading NUL. */
int sp_net_unpack_sockaddr_un(const void *sa, int salen, char *pathbuf, int cap) {
    int off = (int)offsetof(struct sockaddr_un, sun_path);
    if (!sa || salen < off || !pathbuf || cap <= 0) return -1;
    /* the family read out of the bytes, which are a String's and need not
       be aligned for the struct (as in sp_net_unpack_sockaddr_in) */
    sa_family_t fam;
    memcpy(&fam, (const char *)sa + offsetof(struct sockaddr, sa_family), sizeof fam);
    if (fam != AF_UNIX) return -1;
    if (salen > (int)sizeof(struct sockaddr_un)) return -2;
    const char *p = (const char *)sa + off;
    int n = salen - off;
    while (n > 0 && p[n - 1] == 0) n--;
    if (n >= cap) n = cap - 1;
    memcpy(pathbuf, p, (size_t)n);
    pathbuf[n] = 0;
    return n;
}

int sp_net_unpack_sockaddr_in(const void *sa, int salen, char *ipbuf, int cap) {
    if (!sa || salen < (int)sizeof(struct sockaddr) || !ipbuf || cap <= 0) return -1;
    /* The bytes are a String's, at no particular alignment: read as the
       structs only once copied into storage aligned for them. */
    struct sockaddr_storage ss;
    memset(&ss, 0, sizeof ss);
    memcpy(&ss, sa, salen < (int)sizeof ss ? (size_t)salen : sizeof ss);
    const struct sockaddr *s = (const struct sockaddr *)&ss;
    if ((s->sa_family == AF_INET && salen >= (int)sizeof(struct sockaddr_in)) ||
        (s->sa_family == AF_INET6 && salen >= (int)sizeof(struct sockaddr_in6))) {
        int port = -1;
        if (sp_net_sa_ip(s, ipbuf, cap, &port) >= 0) return port;
    }
    return -1;
}
